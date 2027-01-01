#include "World/LDChapterTrigger.h"
#include "Components/BoxComponent.h"
#include "LDPlayerCharacter.h"
#include "Systems/LDStoryComponent.h"

ALDChapterTrigger::ALDChapterTrigger()
{
	PrimaryActorTick.bCanEverTick = false; // 手机架构：overlap 事件驱动，不开 Tick

	TriggerBox = CreateDefaultSubobject<UBoxComponent>(TEXT("TriggerBox"));
	TriggerBox->InitBoxExtent(BoxExtent);
	// Trigger 配置：QueryOnly、与 Pawn 重叠、不挡移动不做物理模拟
	// （与 ALDFinaleTrigger 一致）
	TriggerBox->SetCollisionProfileName(TEXT("Trigger"));
	TriggerBox->SetGenerateOverlapEvents(true);
	TriggerBox->SetCastShadow(false);
	RootComponent = TriggerBox;
}

void ALDChapterTrigger::OnConstruction(const FTransform& Transform)
{
	Super::OnConstruction(Transform);
	// 编辑器里改 BoxExtent 后同步碰撞盒（运行时改属性不走这里，
	// 运行时请直接调 TriggerBox->SetBoxExtent）
	if (TriggerBox)
	{
		TriggerBox->SetBoxExtent(BoxExtent);
	}
}

void ALDChapterTrigger::BeginPlay()
{
	Super::BeginPlay();
	if (TriggerBox)
	{
		TriggerBox->OnComponentBeginOverlap.AddDynamic(
			this, &ALDChapterTrigger::HandleTriggerBeginOverlap);
		// 玩家开局/读档就站在区内时不会有新的 BeginOverlap，一次性补查
		TArray<AActor*> Overlapping;
		TriggerBox->GetOverlappingActors(Overlapping,
			ALDPlayerCharacter::StaticClass());
		if (Overlapping.Num() > 0)
		{
			TryCheckAdvance(Overlapping[0]);
		}
	}
}

void ALDChapterTrigger::ResetTrigger()
{
	if (TriggerBox)
	{
		TriggerBox->SetCollisionEnabled(ECollisionEnabled::QueryOnly);
	}
}

void ALDChapterTrigger::HandleTriggerBeginOverlap(
	UPrimitiveComponent* /*OverlappedComponent*/, AActor* OtherActor,
	UPrimitiveComponent* /*OtherComp*/, int32 /*OtherBodyIndex*/,
	bool /*bFromSweep*/, const FHitResult& /*SweepResult*/)
{
	TryCheckAdvance(OtherActor);
}

bool ALDChapterTrigger::TryCheckAdvance(AActor* PlayerActor)
{
	ALDPlayerCharacter* Player = Cast<ALDPlayerCharacter>(PlayerActor);
	if (!Player) return false; // 只认主角，感染者/NPC 进区不触发
	ULDStoryComponent* Story = Player->Story
		? Player->Story
		: Player->FindComponentByClass<ULDStoryComponent>();
	if (!Story) return false;

	if (TargetChapter == 1) return false; // 配置无效：开局即 CH1（见头文件）
	const int32 FromChapter = Story->GetCurrentChapter();
	if (TargetChapter >= 2 && FromChapter >= TargetChapter)
	{
		// 已达成（含读档回来）：不重弹、不广播；关碰撞省 overlap 开销
		if (TriggerBox)
		{
			TriggerBox->SetCollisionEnabled(ECollisionEnabled::NoCollision);
		}
		return false;
	}

	// 条件判定全在 TryAdvanceChapter 内（本章主线全完成 +
	// RequiredCounters）；固定目标且落后多章时逐章连推，每章单独过判定，
	// 任一章条件未满足即停在该章，不跳章。
	bool bAdvanced = false;
	if (TargetChapter == 0)
	{
		bAdvanced = Story->TryAdvanceChapter();
	}
	else
	{
		while (Story->GetCurrentChapter() < TargetChapter
			&& Story->TryAdvanceChapter())
		{
			bAdvanced = true;
		}
	}

	if (bAdvanced)
	{
		const int32 ToChapter = Story->GetCurrentChapter();
		OnChapterAdvanced.Broadcast(FromChapter, ToChapter); // 蓝图接演出/提示
		if (TargetChapter >= 2 && ToChapter >= TargetChapter && TriggerBox)
		{
			// 固定目标已达成：关碰撞，不再产生 overlap
			TriggerBox->SetCollisionEnabled(ECollisionEnabled::NoCollision);
		}
		return true;
	}

	// 条件未满足：不锁死，补完主线后再进区（或手动复查）仍可推进
	OnAdvanceCheckFailed.Broadcast(FromChapter, TargetChapter);
	return false;
}

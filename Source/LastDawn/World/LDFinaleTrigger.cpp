#include "World/LDFinaleTrigger.h"
#include "Components/SphereComponent.h"
#include "GameFramework/PlayerController.h"
#include "LDPlayerCharacter.h"
#include "Systems/LDSaveSubsystem.h"
#include "UI/LDEndingChoiceWidget.h"

ALDFinaleTrigger::ALDFinaleTrigger()
{
	PrimaryActorTick.bCanEverTick = false; // 手机架构：overlap 事件驱动，不开 Tick

	TriggerSphere = CreateDefaultSubobject<USphereComponent>(TEXT("TriggerSphere"));
	TriggerSphere->InitSphereRadius(TriggerRadius);
	// Trigger 配置：QueryOnly、与 Pawn 重叠、不挡移动不做物理模拟
	TriggerSphere->SetCollisionProfileName(TEXT("Trigger"));
	TriggerSphere->SetGenerateOverlapEvents(true);
	TriggerSphere->SetCastShadow(false);
	RootComponent = TriggerSphere;
}

void ALDFinaleTrigger::OnConstruction(const FTransform& Transform)
{
	Super::OnConstruction(Transform);
	// 编辑器里改 TriggerRadius 后同步碰撞球（运行时改属性不走这里，
	// 运行时请直接调 TriggerSphere->SetSphereRadius）
	if (TriggerSphere)
	{
		TriggerSphere->SetSphereRadius(FMath::Max(50.f, TriggerRadius));
	}
}

void ALDFinaleTrigger::BeginPlay()
{
	Super::BeginPlay();
	if (TriggerSphere)
	{
		TriggerSphere->OnComponentBeginOverlap.AddDynamic(
			this, &ALDFinaleTrigger::HandleTriggerBeginOverlap);
		// 玩家开局/读档就站在区内时不会有新的 BeginOverlap，一次性补查
		TArray<AActor*> Overlapping;
		TriggerSphere->GetOverlappingActors(Overlapping,
			ALDPlayerCharacter::StaticClass());
		if (Overlapping.Num() > 0)
		{
			TryTriggerFinale(Overlapping[0]);
		}
	}
}

void ALDFinaleTrigger::EndPlay(const EEndPlayReason::Type EndPlayReason)
{
	// 面板还开着就切关卡/销毁：收掉面板，别留一个没人监听的抉择 UI
	CloseChoicePanel();
	Super::EndPlay(EndPlayReason);
}

void ALDFinaleTrigger::ResetTrigger()
{
	bFinaleResolved = false;
	bChoicePanelOpen = false;
	CloseChoicePanel();
	if (TriggerSphere)
	{
		TriggerSphere->SetCollisionEnabled(ECollisionEnabled::QueryOnly);
	}
}

void ALDFinaleTrigger::HandleTriggerBeginOverlap(
	UPrimitiveComponent* /*OverlappedComponent*/, AActor* OtherActor,
	UPrimitiveComponent* /*OtherComp*/, int32 /*OtherBodyIndex*/,
	bool /*bFromSweep*/, const FHitResult& /*SweepResult*/)
{
	TryTriggerFinale(OtherActor);
}

void ALDFinaleTrigger::TryTriggerFinale(AActor* PlayerActor)
{
	if (bFinaleResolved || bChoicePanelOpen) return; // 防重复触发/重弹

	ALDPlayerCharacter* Player = Cast<ALDPlayerCharacter>(PlayerActor);
	if (!Player) return; // 只认主角，感染者/NPC 进区不触发
	ULDStoryComponent* Story = Player->Story
		? Player->Story
		: Player->FindComponentByClass<ULDStoryComponent>();
	if (!Story) return;

	// 已达成任一结局（含读档回来）不再弹面板、不再判定
	if (Story->GetAchievedEndings().Num() > 0)
	{
		bFinaleResolved = true;
		return;
	}
	if (RequiredChapter > 0 && Story->GetCurrentChapter() < RequiredChapter)
	{
		return; // 章节未到：不触发也不锁死，之后再进区仍可触发
	}

	// 已选过抉择但结局未达成（选完即崩溃/中间档）：抉择不可逆，
	// 不重弹面板，直接按已选抉择判定
	const ELDMotherChoice ExistingChoice = Story->GetMotherChoice();
	if (ExistingChoice != ELDMotherChoice::None)
	{
		ResolveAndBroadcast(Story, ExistingChoice, Player);
		return;
	}

	APlayerController* PC = Cast<APlayerController>(Player->GetController());
	if (!PC) return; // 无本地控制器（不应发生）：不建控件，等下次进区

	// 控件只在触发时创建（未指定 WBP 用 C++ 类兜底，同 ALDHUD 惯例）
	const TSubclassOf<ULDEndingChoiceWidget> WidgetClass = EndingChoiceWidgetClass
		? EndingChoiceWidgetClass
		: TSubclassOf<ULDEndingChoiceWidget>(ULDEndingChoiceWidget::StaticClass());
	ChoiceWidget = CreateWidget<ULDEndingChoiceWidget>(PC, WidgetClass);
	if (!ChoiceWidget) return;

	BoundStory = Story;
	ChoiceWidget->BindStoryComponent(Story);
	ChoiceWidget->OnChoiceMade.AddUniqueDynamic(
		this, &ALDFinaleTrigger::HandleChoiceMade);
	ChoiceWidget->AddToViewport(20); // 压在触屏 HUD（ZOrder 10）之上
	bChoicePanelOpen = true;
	ChoiceWidget->Show();
}

void ALDFinaleTrigger::HandleChoiceMade(ELDMotherChoice Choice)
{
	// 面板内部已 Hide 并写好 mother_choice；这里做权威判定。
	// bCampfireFell 读当前值：面板打开期间篝火陷落置 true 也算数。
	if (!BoundStory)
	{
		CloseChoicePanel();
		bChoicePanelOpen = false;
		return;
	}
	if (!ResolveAndBroadcast(BoundStory, Choice, nullptr))
	{
		// 未达成结局（理论上选完必有结局，此为兜底）：面板恢复可再选，
		// 不锁死触发器
		if (ChoiceWidget)
		{
			ChoiceWidget->ResetChoice();
			ChoiceWidget->Show();
		}
	}
}

bool ALDFinaleTrigger::ResolveAndBroadcast(ULDStoryComponent* Story,
	ELDMotherChoice Choice, AActor* PlayerActor)
{
	const FName EndingId = Story->ResolveFinaleEnding(bCampfireFell);
	if (EndingId.IsNone()) return false;

	bFinaleResolved = true;
	if (TriggerSphere)
	{
		// 判定后关碰撞，不再产生 overlap（防重复触发的最后一道）
		TriggerSphere->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	}
	// 结局标记立即落盘（不等 5 秒标脏合并）：防判定后崩溃/杀进程
	// 导致读档重弹终局面板；AchieveEnding 已标脏，这里直接异步写自动槽
	if (ULDSaveSubsystem* SaveSub = ULDSaveSubsystem::Get(this))
	{
		SaveSub->SaveAutoAsync();
	}

	// 结局结算页：复用抉择面板切页；直接判定路径（读档已有抉择）尚无
	// 面板时现建一个。建不出（无本地控制器）也不影响判定/存档/广播。
	if (!ChoiceWidget && PlayerActor)
	{
		if (ALDPlayerCharacter* Player = Cast<ALDPlayerCharacter>(PlayerActor))
		{
			if (APlayerController* PC =
				Cast<APlayerController>(Player->GetController()))
			{
				const TSubclassOf<ULDEndingChoiceWidget> WidgetClass =
					EndingChoiceWidgetClass ? EndingChoiceWidgetClass
					: TSubclassOf<ULDEndingChoiceWidget>(
						ULDEndingChoiceWidget::StaticClass());
				ChoiceWidget = CreateWidget<ULDEndingChoiceWidget>(PC, WidgetClass);
				if (ChoiceWidget)
				{
					ChoiceWidget->BindStoryComponent(Story);
					ChoiceWidget->AddToViewport(20);
				}
			}
		}
	}
	if (ChoiceWidget)
	{
		BoundStory = Story;
		ChoiceWidget->OnEndingResultConfirmed.AddUniqueDynamic(
			this, &ALDFinaleTrigger::HandleEndingResultConfirmed);
		bChoicePanelOpen = true; // 结算页打开期间同样防重弹
		ChoiceWidget->ShowEndingResult(EndingId, Choice);
	}
	else
	{
		bChoicePanelOpen = false;
		CloseChoicePanel();
	}
	OnFinaleEndingResolved.Broadcast(EndingId, Choice); // 蓝图可接更完整演出
	return true;
}

void ALDFinaleTrigger::HandleEndingResultConfirmed()
{
	bChoicePanelOpen = false;
	CloseChoicePanel(); // 移除结算控件，不常驻
}

void ALDFinaleTrigger::CloseChoicePanel()
{
	if (ChoiceWidget)
	{
		ChoiceWidget->OnChoiceMade.RemoveDynamic(
			this, &ALDFinaleTrigger::HandleChoiceMade);
		ChoiceWidget->OnEndingResultConfirmed.RemoveDynamic(
			this, &ALDFinaleTrigger::HandleEndingResultConfirmed);
		ChoiceWidget->Hide();
		ChoiceWidget->RemoveFromParent();
		ChoiceWidget = nullptr;
	}
	BoundStory = nullptr;
}

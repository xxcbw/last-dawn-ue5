#include "World/LDAntibodyTrigger.h"
#include "Components/SphereComponent.h"
#include "GameFramework/PlayerController.h"
#include "LDPlayerCharacter.h"
#include "UI/LDAntibodyChoiceWidget.h"

ALDAntibodyTrigger::ALDAntibodyTrigger()
{
	PrimaryActorTick.bCanEverTick = false; // 手机架构：overlap 事件驱动，不开 Tick

	TriggerSphere = CreateDefaultSubobject<USphereComponent>(TEXT("TriggerSphere"));
	TriggerSphere->InitSphereRadius(TriggerRadius);
	// Trigger 配置：QueryOnly、与 Pawn 重叠、不挡移动不做物理模拟
	// （与 ALDFinaleTrigger 一致）
	TriggerSphere->SetCollisionProfileName(TEXT("Trigger"));
	TriggerSphere->SetGenerateOverlapEvents(true);
	TriggerSphere->SetCastShadow(false);
	RootComponent = TriggerSphere;
}

void ALDAntibodyTrigger::OnConstruction(const FTransform& Transform)
{
	Super::OnConstruction(Transform);
	// 编辑器里改 TriggerRadius 后同步碰撞球（运行时改属性不走这里，
	// 运行时请直接调 TriggerSphere->SetSphereRadius）
	if (TriggerSphere)
	{
		TriggerSphere->SetSphereRadius(FMath::Max(50.f, TriggerRadius));
	}
}

void ALDAntibodyTrigger::BeginPlay()
{
	Super::BeginPlay();
	if (TriggerSphere)
	{
		TriggerSphere->OnComponentBeginOverlap.AddDynamic(
			this, &ALDAntibodyTrigger::HandleTriggerBeginOverlap);
		// 玩家开局/读档就站在区内时不会有新的 BeginOverlap，一次性补查
		TArray<AActor*> Overlapping;
		TriggerSphere->GetOverlappingActors(Overlapping,
			ALDPlayerCharacter::StaticClass());
		if (Overlapping.Num() > 0)
		{
			TryTriggerAntibody(Overlapping[0]);
		}
	}
}

void ALDAntibodyTrigger::EndPlay(const EEndPlayReason::Type EndPlayReason)
{
	// 面板还开着就切关卡/销毁：收掉面板，别留一个没人监听的抉择 UI
	CloseChoicePanel();
	Super::EndPlay(EndPlayReason);
}

void ALDAntibodyTrigger::ResetTrigger()
{
	bChoicePanelOpen = false;
	bChoiceResolvedBroadcast = false;
	CloseChoicePanel();
	if (TriggerSphere)
	{
		TriggerSphere->SetCollisionEnabled(ECollisionEnabled::QueryOnly);
	}
}

void ALDAntibodyTrigger::HandleTriggerBeginOverlap(
	UPrimitiveComponent* /*OverlappedComponent*/, AActor* OtherActor,
	UPrimitiveComponent* /*OtherComp*/, int32 /*OtherBodyIndex*/,
	bool /*bFromSweep*/, const FHitResult& /*SweepResult*/)
{
	TryTriggerAntibody(OtherActor);
}

void ALDAntibodyTrigger::TryTriggerAntibody(AActor* PlayerActor)
{
	if (bChoicePanelOpen) return; // 防重复触发/重弹

	ALDPlayerCharacter* Player = Cast<ALDPlayerCharacter>(PlayerActor);
	if (!Player) return; // 只认主角，感染者/NPC 进区不触发
	ULDStoryComponent* Story = Player->Story
		? Player->Story
		: Player->FindComponentByClass<ULDStoryComponent>();
	if (!Story) return;

	if (RequiredChapter > 0 && Story->GetCurrentChapter() < RequiredChapter)
	{
		return; // 章节未到：不触发也不锁死，之后再进区仍可触发
	}

	// 已做抉择（读档回来也一样）：抉择不可逆，不重弹面板；
	// 静默做章节推进检查（抉择时 CH4 主线未完成、补完后再回冷库
	// 仍能推进），OnAntibodyResolved 只补广播一次。
	const ELDAntibodyChoice ExistingChoice = Story->GetAntibodyChoice();
	if (ExistingChoice != ELDAntibodyChoice::None)
	{
		OnChoiceSettled(Story, ExistingChoice);
		return;
	}

	APlayerController* PC = Cast<APlayerController>(Player->GetController());
	if (!PC) return; // 无本地控制器（不应发生）：不建控件，等下次进区

	// 控件只在触发时创建（未指定 WBP 用 C++ 类兜底，同 ALDFinaleTrigger 惯例）
	const TSubclassOf<ULDAntibodyChoiceWidget> WidgetClass =
		AntibodyChoiceWidgetClass
		? AntibodyChoiceWidgetClass
		: TSubclassOf<ULDAntibodyChoiceWidget>(
			ULDAntibodyChoiceWidget::StaticClass());
	ChoiceWidget = CreateWidget<ULDAntibodyChoiceWidget>(PC, WidgetClass);
	if (!ChoiceWidget) return;

	BoundStory = Story;
	ChoiceWidget->BindStoryComponent(Story);
	ChoiceWidget->OnChoiceMade.AddUniqueDynamic(
		this, &ALDAntibodyTrigger::HandleChoiceMade);
	ChoiceWidget->AddToViewport(20); // 压在触屏 HUD（ZOrder 10）之上
	bChoicePanelOpen = true;
	ChoiceWidget->Show();
}

void ALDAntibodyTrigger::HandleChoiceMade(ELDAntibodyChoice Choice)
{
	// 面板内部已 Hide 并写好 antibody_choice/antibody_sample；
	// 这里做章节推进检查并收尾移除面板。
	ULDStoryComponent* Story = BoundStory;
	bChoicePanelOpen = false;
	CloseChoicePanel(); // 隐藏并移除面板，释放控件（BoundStory 一并置空）
	if (Story)
	{
		OnChoiceSettled(Story, Choice);
	}
}

void ALDAntibodyTrigger::OnChoiceSettled(ULDStoryComponent* Story,
	ELDAntibodyChoice Choice)
{
	// 章节推进检查：CH4 主线（MAIN_CH4_01）已完成才推到 CH5，
	// 条件判定在 TryAdvanceChapter 内；未完成返回 false 不锁死，
	// 之后补完主线再进本区或进 ALDChapterTrigger 区仍可推进。
	Story->TryAdvanceChapter();
	if (!bChoiceResolvedBroadcast)
	{
		bChoiceResolvedBroadcast = true;
		OnAntibodyResolved.Broadcast(Choice); // 蓝图接冷库后续流程
	}
}

void ALDAntibodyTrigger::CloseChoicePanel()
{
	if (ChoiceWidget)
	{
		ChoiceWidget->OnChoiceMade.RemoveDynamic(
			this, &ALDAntibodyTrigger::HandleChoiceMade);
		ChoiceWidget->Hide();
		ChoiceWidget->RemoveFromParent();
		ChoiceWidget = nullptr;
	}
	BoundStory = nullptr;
}

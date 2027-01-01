#include "UI/LDTutorialHintWidget.h"
#include "LDPlayerCharacter.h"
#include "LDSettings.h"
#include "Combat/LDCombatComponent.h"
#include "Systems/LDInventoryComponent.h"
#include "Systems/LDSaveSubsystem.h"
#include "World/LDCampfire.h"
#include "Blueprint/WidgetTree.h"
#include "Components/Border.h"
#include "Components/Button.h"
#include "Components/HorizontalBox.h"
#include "Components/HorizontalBoxSlot.h"
#include "Components/TextBlock.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "Kismet/GameplayStatics.h"
#include "Misc/ConfigCacheIni.h"
#include "Styling/SlateColor.h"
#include "Styling/SlateTypes.h"
#include "TimerManager.h"

namespace
{
	constexpr int32 TutorialStepCount = 6;

	FText StepHintText(ELDTutorialStep Step)
	{
		switch (Step)
		{
		case ELDTutorialStep::Move:
			return NSLOCTEXT("LastDawnUI", "TutorialMove",
				"拖动左下摇杆移动，先走几步");
		case ELDTutorialStep::Look:
			return NSLOCTEXT("LastDawnUI", "TutorialLook",
				"滑动右半屏转动视角，看看四周");
		case ELDTutorialStep::Gather:
			return NSLOCTEXT("LastDawnUI", "TutorialGather",
				"靠近树木或废墟，点右侧「交互」采集物资");
		case ELDTutorialStep::Hotbar:
			return NSLOCTEXT("LastDawnUI", "TutorialHotbar",
				"点选屏幕下方物品栏的另一格，切换选中物品");
		case ELDTutorialStep::Attack:
			return NSLOCTEXT("LastDawnUI", "TutorialAttack",
				"点右下「攻击」挥击武器，感染者靠近时就靠它");
		case ELDTutorialStep::ReturnToCamp:
			return NSLOCTEXT("LastDawnUI", "TutorialCamp",
				"回到营地篝火旁——取暖、烹饪，夜里更安全");
		default:
			return FText::GetEmpty();
		}
	}

	void ApplyFontSize(UTextBlock* Text, float Size)
	{
		if (!Text || Size <= 0.f) return;
		FSlateFontInfo Font = Text->GetFont();
		Font.Size = Size;
		Text->SetFont(Font);
	}
}

void ULDTutorialHintWidget::NativeConstruct()
{
	Super::NativeConstruct();
	BuildFallbackIfNeeded();
	if (BtnSkipTutorial)
	{
		BtnSkipTutorial->OnClicked.AddUniqueDynamic(
			this, &ULDTutorialHintWidget::HandleSkipClicked);
	}
	// BindToPlayer 可能在构造前已判定并开引导（文本控件当时不
	// 存在），此处把当前步文案与显隐真正落到控件上，并补起
	// 可能因当时无 World 没起成的检查定时器。
	UpdateHintText();
	ApplyVisibility();
	EnsureCheckTimer();
}

void ULDTutorialHintWidget::NativeDestruct()
{
	ClearTimers();
	UnbindInventory();
	UnbindCombat();
	Super::NativeDestruct();
}

void ULDTutorialHintWidget::BuildFallbackIfNeeded()
{
	if (HintText && BtnSkipTutorial) return; // WBP 已绑，设计器布局优先
	if (!WidgetTree) return;

	// C++ 兜底：半透明炭黑褐小条 + 纸黄字 + 右侧「跳过」小钮。
	// 总尺寸由 HUD 落位给（1080x84，见头文件），末世配色沿
	// LDUIColors，脏污纸质贴图在 WBP 里换 Brush。
	HintBorder = WidgetTree->ConstructWidget<UBorder>(
		UBorder::StaticClass(), TEXT("HintBorder"));
	HintBorder->SetBrushColor(LDUIColors::PanelDarkStrong);
	HintBorder->SetPadding(FMargin(28.f, 10.f, 16.f, 10.f));
	// SelfHitTestInvisible（非 HitTestInvisible，后者连子控件
	// 一起不吃触摸）：条身穿透、仅「跳过」钮可点。
	HintBorder->SetVisibility(ESlateVisibility::SelfHitTestInvisible);

	UHorizontalBox* Box = WidgetTree->ConstructWidget<UHorizontalBox>(
		UHorizontalBox::StaticClass(), TEXT("HintBox"));
	Box->SetVisibility(ESlateVisibility::SelfHitTestInvisible);
	HintBorder->SetContent(Box);

	HintText = WidgetTree->ConstructWidget<UTextBlock>(
		UTextBlock::StaticClass(), TEXT("HintText"));
	HintText->SetColorAndOpacity(FSlateColor(LDUIColors::PaperText));
	HintText->SetJustification(ETextJustify::Left);
	HintText->SetVisibility(ESlateVisibility::HitTestInvisible);
	ApplyFontSize(HintText, HintFontSize);
	if (UHorizontalBoxSlot* S = Box->AddChildToHorizontalBox(HintText))
	{
		S->SetSize(FSlateChildSize(ESlateSizeRule::Fill));
		S->SetVerticalAlignment(VAlign_Center);
		S->SetPadding(FMargin(0.f));
	}

	BtnSkipTutorial = WidgetTree->ConstructWidget<UButton>(
		UButton::StaticClass(), TEXT("BtnSkipTutorial"));
	BtnSkipTutorial->SetBackgroundColor(LDUIColors::ButtonNormal);
	UTextBlock* SkipLabel = WidgetTree->ConstructWidget<UTextBlock>(
		UTextBlock::StaticClass(), TEXT("SkipLabel"));
	SkipLabel->SetText(NSLOCTEXT("LastDawnUI", "TutorialSkip", "跳过"));
	SkipLabel->SetColorAndOpacity(FSlateColor(LDUIColors::MutedText));
	SkipLabel->SetJustification(ETextJustify::Center);
	SkipLabel->SetVisibility(ESlateVisibility::HitTestInvisible);
	ApplyFontSize(SkipLabel, HintFontSize - 4.f);
	BtnSkipTutorial->SetContent(SkipLabel);
	if (UHorizontalBoxSlot* S = Box->AddChildToHorizontalBox(BtnSkipTutorial))
	{
		S->SetSize(FSlateChildSize(ESlateSizeRule::Automatic));
		S->SetVerticalAlignment(VAlign_Center);
		S->SetPadding(FMargin(20.f, 0.f, 0.f, 0.f));
	}

	WidgetTree->RootWidget = HintBorder;
}

void ULDTutorialHintWidget::BindToPlayer(ALDPlayerCharacter* InPlayer)
{
	Player = InPlayer;
	BindInventory(InPlayer ? InPlayer->InventoryComp : nullptr);
	BindCombat(InPlayer ? InPlayer->Combat : nullptr);
	if (!InPlayer) return; // 解绑不做会话判定，等真玩家绑定
	if (bSessionDecided)
	{
		// 同一 HUD 会话只判定一次：换绑玩家不重启、不重弹。
		return;
	}
	bSessionDecided = true;
	if (IsPersistedCompleted())
	{
		if (HasAnySave())
		{
			// 已完成且有存档（继续/读档）：隐藏，不起定时器。
			bActive = false;
			ApplyVisibility();
			return;
		}
		// 已完成但无存档：新游戏删档重开（或清档后首启），
		// 清标记按新开局重跑引导。
		PersistCompleted(false);
	}
	StartTutorial();
}

void ULDTutorialHintWidget::StartTutorial()
{
	CurrentStep = ELDTutorialStep::Move;
	bActive = true;
	bShowingDone = false;
	bItemAdded = false;
	bHotbarSelected = false;
	bAttackPressed = false;
	bHasLastPose = false;
	AccumulatedMove = 0.f;
	AccumulatedYaw = 0.f;
	StepStartTime = GetWorld() ? GetWorld()->GetTimeSeconds() : 0.0;
	if (BtnSkipTutorial)
	{
		BtnSkipTutorial->SetVisibility(ESlateVisibility::Visible);
	}
	UpdateHintText();
	ApplyVisibility();
	EnsureCheckTimer();
}

void ULDTutorialHintWidget::RestartTutorial()
{
	PersistCompleted(false);
	bSessionDecided = true;
	// 完成/跳过时已解绑背包与战斗组件，重跑前按当前玩家补绑。
	if (ALDPlayerCharacter* P = Player.Get())
	{
		BindInventory(P->InventoryComp);
		BindCombat(P->Combat);
	}
	StartTutorial();
}

void ULDTutorialHintWidget::SkipTutorial()
{
	if (bActive)
	{
		FinishTutorial(/*bSkipped=*/true);
	}
}

void ULDTutorialHintWidget::FinishTutorial(bool bSkipped)
{
	bActive = false;
	CurrentStep = ELDTutorialStep::Done;
	PersistCompleted(true);
	if (UWorld* World = GetWorld())
	{
		World->GetTimerManager().ClearTimer(CheckTimer);
	}
	UnbindInventory();
	UnbindCombat();
	if (!bSkipped && DoneDisplaySeconds > 0.f && HintText)
	{
		// 完成短暂提示后整条隐藏；跳过则立即隐藏不打扰。
		bShowingDone = true;
		HintText->SetText(NSLOCTEXT("LastDawnUI", "TutorialDone",
			"引导完成——天黑前回营地，活下去"));
		if (BtnSkipTutorial)
		{
			BtnSkipTutorial->SetVisibility(ESlateVisibility::Collapsed);
		}
		ApplyVisibility();
		if (UWorld* World = GetWorld())
		{
			World->GetTimerManager().SetTimer(DoneTimer, this,
				&ULDTutorialHintWidget::HandleDoneExpired,
				DoneDisplaySeconds, false);
		}
	}
	else
	{
		bShowingDone = false;
		ApplyVisibility();
	}
}

void ULDTutorialHintWidget::HandleDoneExpired()
{
	bShowingDone = false;
	ApplyVisibility();
}

void ULDTutorialHintWidget::SetSuspended(bool bInSuspended)
{
	if (bSuspended == bInSuspended) return;
	bSuspended = bInSuspended;
	if (!bSuspended)
	{
		// 恢复时重置采样基线：挂起期间的传送（死亡回营等）
		// 不计入移动/转角累计。
		bHasLastPose = false;
	}
	ApplyVisibility();
}

void ULDTutorialHintWidget::ApplyVisibility()
{
	const bool bShow = (bActive || bShowingDone) && !bSuspended;
	// 根 SelfHitTestInvisible：提示条不吃触摸，只有「跳过」钮
	// 可点，其余触摸穿透到视角区；隐藏时整条不占屏。
	SetVisibility(bShow ? ESlateVisibility::SelfHitTestInvisible
						: ESlateVisibility::Collapsed);
}

void ULDTutorialHintWidget::UpdateHintText()
{
	if (!HintText || bShowingDone) return;
	if (!bActive) return;
	const int32 StepIndex = static_cast<int32>(CurrentStep) + 1;
	HintText->SetText(FText::Format(
		NSLOCTEXT("LastDawnUI", "TutorialStepFormat", "引导 {0}/{1} · {2}"),
		FText::AsNumber(StepIndex),
		FText::AsNumber(TutorialStepCount),
		StepHintText(CurrentStep)));
}

void ULDTutorialHintWidget::EnsureCheckTimer()
{
	if (!bActive) return;
	UWorld* World = GetWorld();
	if (!World) return;
	if (!World->GetTimerManager().IsTimerActive(CheckTimer))
	{
		World->GetTimerManager().SetTimer(CheckTimer, this,
			&ULDTutorialHintWidget::HandleCheckTimer,
			FMath::Max(CheckIntervalSeconds, 0.1f), true);
	}
}

void ULDTutorialHintWidget::ClearTimers()
{
	if (UWorld* World = GetWorld())
	{
		World->GetTimerManager().ClearTimer(CheckTimer);
		World->GetTimerManager().ClearTimer(DoneTimer);
	}
}

void ULDTutorialHintWidget::HandleCheckTimer()
{
	if (!bActive) return;
	ALDPlayerCharacter* P = Player.Get();
	if (P && !bSuspended)
	{
		const FVector Location = P->GetActorLocation();
		const float Yaw = P->GetControlRotation().Yaw;
		if (bHasLastPose)
		{
			if (CurrentStep == ELDTutorialStep::Move)
			{
				const float Delta = FVector::Dist2D(Location, LastPlayerLocation);
				// 单拍位移异常大（传送/重生）不计，防假完成。
				if (Delta < 1000.f)
				{
					AccumulatedMove += Delta;
				}
			}
			else if (CurrentStep == ELDTutorialStep::Look)
			{
				AccumulatedYaw += FMath::Abs(
					FMath::FindDeltaAngleDegrees(LastYaw, Yaw));
			}
		}
		LastPlayerLocation = Location;
		LastYaw = Yaw;
		bHasLastPose = true;
	}
	TryAdvance();
}

void ULDTutorialHintWidget::TryAdvance()
{
	if (!bActive || bSuspended) return;
	UWorld* World = GetWorld();
	const double Now = World ? World->GetTimeSeconds() : 0.0;
	if (Now - StepStartTime < MinStepDisplaySeconds) return;
	if (!IsCurrentStepSatisfied()) return;

	if (CurrentStep == ELDTutorialStep::ReturnToCamp)
	{
		FinishTutorial(/*bSkipped=*/false);
		return;
	}
	CurrentStep = static_cast<ELDTutorialStep>(
		static_cast<int32>(CurrentStep) + 1);
	StepStartTime = Now;
	bHasLastPose = false; // 新步采样基线重建
	UpdateHintText();
}

bool ULDTutorialHintWidget::IsCurrentStepSatisfied()
{
	switch (CurrentStep)
	{
	case ELDTutorialStep::Move:         return AccumulatedMove >= MoveDistanceRequired;
	case ELDTutorialStep::Look:         return AccumulatedYaw >= LookYawRequired;
	case ELDTutorialStep::Gather:       return bItemAdded;
	case ELDTutorialStep::Hotbar:       return bHotbarSelected;
	case ELDTutorialStep::Attack:       return bAttackPressed;
	case ELDTutorialStep::ReturnToCamp: return IsNearCampfire();
	default:                            return false;
	}
}

bool ULDTutorialHintWidget::IsNearCampfire()
{
	ALDPlayerCharacter* P = Player.Get();
	if (!P) return false;
	const FVector Location = P->GetActorLocation();
	if (ALDCampfire* Fire = FindCampfire())
	{
		const float Radius = FMath::Max(Fire->WarmRadius, 300.f);
		return FVector::Dist2D(Location, Fire->GetActorLocation()) <= Radius;
	}
	// 关卡无篝火 Actor 时退回原点（营地篝火摆位口径）。
	return FVector::Dist2D(Location, FVector::ZeroVector) <= FallbackCampRadius;
}

ALDCampfire* ULDTutorialHintWidget::FindCampfire()
{
	if (ALDCampfire* Cached = Campfire.Get())
	{
		return Cached;
	}
	UWorld* World = GetWorld();
	if (!World) return nullptr;
	// 仅回营步的 2Hz 检查里找一次并缓存，不常驻扫描。
	for (TActorIterator<ALDCampfire> It(World); It; ++It)
	{
		Campfire = *It;
		return *It;
	}
	return nullptr;
}

void ULDTutorialHintWidget::NotifyHotbarSelected()
{
	if (!bActive) return;
	bHotbarSelected = true;
	TryAdvance();
}

void ULDTutorialHintWidget::NotifyAttackPressed()
{
	if (!bActive) return;
	bAttackPressed = true;
	TryAdvance();
}

void ULDTutorialHintWidget::BindInventory(ULDInventoryComponent* InInventory)
{
	if (BoundInventory.Get() == InInventory) return;
	UnbindInventory();
	BoundInventory = InInventory;
	// 不以 bActive 为条件：BindToPlayer 先绑背包后判定开引导，
	// 处理函数内以 bActive 守卫，未开/已完成时事件无副作用。
	if (InInventory)
	{
		InInventory->OnItemAdded.AddUniqueDynamic(
			this, &ULDTutorialHintWidget::HandleItemAdded);
		InInventory->OnHotbarChanged.AddUniqueDynamic(
			this, &ULDTutorialHintWidget::HandleHotbarChanged);
	}
}

void ULDTutorialHintWidget::UnbindInventory()
{
	if (ULDInventoryComponent* Inventory = BoundInventory.Get())
	{
		Inventory->OnItemAdded.RemoveDynamic(
			this, &ULDTutorialHintWidget::HandleItemAdded);
		Inventory->OnHotbarChanged.RemoveDynamic(
			this, &ULDTutorialHintWidget::HandleHotbarChanged);
	}
	BoundInventory.Reset();
}

void ULDTutorialHintWidget::BindCombat(ULDCombatComponent* InCombat)
{
	if (BoundCombat.Get() == InCombat) return;
	UnbindCombat();
	BoundCombat = InCombat;
	// 同背包口径：不以 bActive 为条件，处理函数内守卫。
	if (InCombat)
	{
		InCombat->OnAttackPerformed.AddUniqueDynamic(
			this, &ULDTutorialHintWidget::HandleAttackPerformed);
	}
}

void ULDTutorialHintWidget::UnbindCombat()
{
	if (ULDCombatComponent* Combat = BoundCombat.Get())
	{
		Combat->OnAttackPerformed.RemoveDynamic(
			this, &ULDTutorialHintWidget::HandleAttackPerformed);
	}
	BoundCombat.Reset();
}

void ULDTutorialHintWidget::HandleAttackPerformed(ALDWeaponBase* /*Weapon*/)
{
	// 成功挥击/开火（键鼠与触屏同路）；与 HUD 按下转发共用标记。
	NotifyAttackPressed();
}

void ULDTutorialHintWidget::HandleItemAdded(FName ItemId, int32 Delta)
{
	if (!bActive || Delta <= 0) return;
	bItemAdded = true;
	TryAdvance();
}

void ULDTutorialHintWidget::HandleHotbarChanged(int32 SelectedIndex)
{
	NotifyHotbarSelected();
}

void ULDTutorialHintWidget::HandleSkipClicked()
{
	SkipTutorial();
}

bool ULDTutorialHintWidget::IsPersistedCompleted()
{
	bool bCompleted = false;
	if (GConfig)
	{
		GConfig->GetBool(LDSettings::QualityConfigSection,
			LDSettings::TutorialCompletedKey, bCompleted,
			GGameUserSettingsIni);
	}
	return bCompleted;
}

void ULDTutorialHintWidget::PersistCompleted(bool bCompleted)
{
	if (!GConfig) return;
	GConfig->SetBool(LDSettings::QualityConfigSection,
		LDSettings::TutorialCompletedKey, bCompleted,
		GGameUserSettingsIni);
	GConfig->Flush(false, GGameUserSettingsIni);
}

bool ULDTutorialHintWidget::HasAnySave()
{
	// 与 LDGameFlowWidget 的 HasSave 同口径：自动槽或 0 号槽
	// 任一存在即有存档；新游戏删的正是这两槽。
	return UGameplayStatics::DoesSaveGameExist(
			ULDSaveSubsystem::AutoSaveSlotName(), LDSettings::SaveUserIndex)
		|| UGameplayStatics::DoesSaveGameExist(
			LDSettings::SaveSlotName, LDSettings::SaveUserIndex);
}

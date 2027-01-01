#include "UI/LDQuestTrackerWidget.h"
#include "Systems/LDQuestComponent.h"
#include "Styling/SlateColor.h"
#include "Styling/SlateTypes.h"
#include "Blueprint/WidgetTree.h"
#include "Components/Border.h"
#include "Components/TextBlock.h"
#include "Components/VerticalBox.h"
#include "Components/VerticalBoxSlot.h"
#include "Engine/World.h"
#include "TimerManager.h"

namespace
{
	// 追踪优先级：数值越小越优先。主线 > 委托 > 每日，
	// 同类 Active > ReadyToTurnIn；同分保持接取顺序（先到先得）。
	int32 TrackPriority(ELDQuestType Type, ELDQuestStatus Status)
	{
		int32 TypeRank = 2;
		switch (Type)
		{
		case ELDQuestType::Main:       TypeRank = 0; break;
		case ELDQuestType::Commission: TypeRank = 1; break;
		case ELDQuestType::Daily:      TypeRank = 2; break;
		}
		const int32 StatusRank = (Status == ELDQuestStatus::Active) ? 0 : 1;
		return TypeRank * 2 + StatusRank;
	}

	FText TypePrefix(ELDQuestType Type)
	{
		switch (Type)
		{
		case ELDQuestType::Main:
			return NSLOCTEXT("LastDawnUI", "QuestTypeMain", "【主线】");
		case ELDQuestType::Commission:
			return NSLOCTEXT("LastDawnUI", "QuestTypeCommission", "【委托】");
		case ELDQuestType::Daily:
			return NSLOCTEXT("LastDawnUI", "QuestTypeDaily", "【每日】");
		}
		return FText::GetEmpty();
	}

	// 目标描述为空时的兜底文案（任务表未填 Description 也能看懂在做什么）
	FText ObjectiveFallbackLabel(ELDObjectiveType Type)
	{
		switch (Type)
		{
		case ELDObjectiveType::Gather:
			return NSLOCTEXT("LastDawnUI", "ObjectiveGather", "采集物资");
		case ELDObjectiveType::Craft:
			return NSLOCTEXT("LastDawnUI", "ObjectiveCraft", "制作物品");
		case ELDObjectiveType::Kill:
			return NSLOCTEXT("LastDawnUI", "ObjectiveKill", "清剿感染者");
		case ELDObjectiveType::Build:
			return NSLOCTEXT("LastDawnUI", "ObjectiveBuild", "建造构件");
		case ELDObjectiveType::Reach:
			return NSLOCTEXT("LastDawnUI", "ObjectiveReach", "前往目标地点");
		case ELDObjectiveType::ReturnToCamp:
			return NSLOCTEXT("LastDawnUI", "ObjectiveReturn", "回营");
		}
		return FText::GetEmpty();
	}

	// 曙光一日当前阶段目标行：四阶段顺序目标只显示当前这一个
	// 未完成目标 + 本阶段进度 x/y + 总阶段 n/4。NotStarted/
	// Settled 返回空文本（调用方据此不显示）。进度钳到目标值，
	// 读档数据不一致（超额/目标为 0）也不显示 x>y 或除零式文案。
	FText DawnDayObjectiveText(const FLDDawnDayState& Dawn)
	{
		auto StageProgress = [](const FText& Format, int32 Progress,
			int32 Target, int32 Stage)
		{
			const int32 SafeTarget = FMath::Max(Target, 1);
			const int32 SafeProgress = FMath::Clamp(Progress, 0, SafeTarget);
			return FText::Format(Format,
				FText::AsNumber(SafeProgress), FText::AsNumber(SafeTarget),
				FText::AsNumber(Stage));
		};
		switch (Dawn.Phase)
		{
		case ELDDawnDayPhase::Gather:
			return StageProgress(
				NSLOCTEXT("LastDawnUI", "DawnDayGatherObjective",
					"采集物资（{0}/{1}）· 阶段 {2}/4"),
				Dawn.Gathered, Dawn.GatherTarget, 1);
		case ELDDawnDayPhase::Craft:
			return StageProgress(
				NSLOCTEXT("LastDawnUI", "DawnDayCraftObjective",
					"制作物品（{0}/{1}）· 阶段 {2}/4"),
				Dawn.Crafted, Dawn.CraftTarget, 2);
		case ELDDawnDayPhase::Clear:
			return StageProgress(
				NSLOCTEXT("LastDawnUI", "DawnDayClearObjective",
					"清剿感染者（{0}/{1}）· 阶段 {2}/4"),
				Dawn.Killed, Dawn.KillTarget, 3);
		case ELDDawnDayPhase::Return:
			return NSLOCTEXT("LastDawnUI", "DawnDayReturnObjective",
				"回营结算 · 阶段 4/4");
		case ELDDawnDayPhase::NotStarted:
		case ELDDawnDayPhase::Settled:
			break;
		}
		return FText::GetEmpty();
	}

	void ApplyFontSize(UTextBlock* Text, float Size)
	{
		if (!Text || Size <= 0.f) return;
		FSlateFontInfo Font = Text->GetFont();
		Font.Size = Size;
		Text->SetFont(Font);
	}
}

void ULDQuestTrackerWidget::NativeConstruct()
{
	Super::NativeConstruct();
	// 纯展示：永不吃触摸，不挡右半屏视角滑动与战斗按钮。
	SetVisibility(ESlateVisibility::Collapsed);
	BuildFallbackIfNeeded();
	// 构造前若已绑定并刷过一次，文本控件当时还不存在、SetText 被
	// 跳过但脏缓存已更新；此处清缓存强制把文本真正落到控件上。
	CachedTitle = FText::GetEmpty();
	CachedObjective = FText::GetEmpty();
	bCachedShown = false;
	// 可能已在构造前 BindToQuestComponent（HUD 先绑玩家后上屏等
	// 顺序），按当前状态刷一次；未绑则保持隐藏不占屏。
	RefreshNow();
}

void ULDQuestTrackerWidget::NativeDestruct()
{
	if (UWorld* World = GetWorld())
	{
		World->GetTimerManager().ClearTimer(ToastTimer);
	}
	bToastActive = false;
	bShowingDawnDay = false;
	UnbindQuest();
	Super::NativeDestruct();
}

void ULDQuestTrackerWidget::BuildFallbackIfNeeded()
{
	if (TitleText && ObjectiveText) return; // WBP 已绑，设计器布局优先
	if (!WidgetTree) return;

	// C++ 兜底：半透明炭黑褐面板 + 任务名/目标两行纸黄字。
	// 总尺寸由 HUD 按 LDUILayout 给（520×148，紧凑档 440×132），
	// 目标行自动换行，长描述不溢出面板。
	TrackerBorder = WidgetTree->ConstructWidget<UBorder>(
		UBorder::StaticClass(), TEXT("TrackerBorder"));
	TrackerBorder->SetBrushColor(LDUIColors::PanelDark);
	TrackerBorder->SetPadding(FMargin(20.f, 14.f, 20.f, 14.f));

	UVerticalBox* Box = WidgetTree->ConstructWidget<UVerticalBox>(
		UVerticalBox::StaticClass(), TEXT("TrackerBox"));
	TrackerBorder->SetContent(Box);

	TitleText = WidgetTree->ConstructWidget<UTextBlock>(
		UTextBlock::StaticClass(), TEXT("TitleText"));
	TitleText->SetColorAndOpacity(FSlateColor(LDUIColors::PaperText));
	ApplyFontSize(TitleText, TitleFontSize);
	if (UVerticalBoxSlot* S = Box->AddChildToVerticalBox(TitleText))
	{
		S->SetPadding(FMargin(0.f));
	}

	ObjectiveText = WidgetTree->ConstructWidget<UTextBlock>(
		UTextBlock::StaticClass(), TEXT("ObjectiveText"));
	ObjectiveText->SetColorAndOpacity(FSlateColor(LDUIColors::AshYellow));
	ObjectiveText->SetAutoWrapText(true);
	ApplyFontSize(ObjectiveText, ObjectiveFontSize);
	if (UVerticalBoxSlot* S = Box->AddChildToVerticalBox(ObjectiveText))
	{
		S->SetPadding(FMargin(0.f, 6.f, 0.f, 0.f));
	}

	WidgetTree->RootWidget = TrackerBorder;
}

void ULDQuestTrackerWidget::BindToQuestComponent(ULDQuestComponent* InQuest)
{
	if (Quest.Get() == InQuest)
	{
		Refresh();
		return;
	}
	UnbindQuest();
	Quest = InQuest;
	if (InQuest)
	{
		InQuest->OnQuestUpdated.AddUniqueDynamic(
			this, &ULDQuestTrackerWidget::HandleQuestUpdated);
		InQuest->OnQuestCompleted.AddUniqueDynamic(
			this, &ULDQuestTrackerWidget::HandleQuestCompleted);
		InQuest->OnDawnDayPhaseChanged.AddUniqueDynamic(
			this, &ULDQuestTrackerWidget::HandleDawnDayPhaseChanged);
		InQuest->OnDawnDaySettled.AddUniqueDynamic(
			this, &ULDQuestTrackerWidget::HandleDawnDaySettled);
		InQuest->OnDawnDayProgressChanged.AddUniqueDynamic(
			this, &ULDQuestTrackerWidget::HandleDawnDayProgressChanged);
	}
	// 完成提示属于旧绑定，换绑/解绑直接结束提示按新状态刷。
	if (bToastActive)
	{
		if (UWorld* World = GetWorld())
		{
			World->GetTimerManager().ClearTimer(ToastTimer);
		}
		bToastActive = false;
	}
	RefreshNow();
}

void ULDQuestTrackerWidget::UnbindQuest()
{
	if (ULDQuestComponent* Q = Quest.Get())
	{
		Q->OnQuestUpdated.RemoveDynamic(
			this, &ULDQuestTrackerWidget::HandleQuestUpdated);
		Q->OnQuestCompleted.RemoveDynamic(
			this, &ULDQuestTrackerWidget::HandleQuestCompleted);
		Q->OnDawnDayPhaseChanged.RemoveDynamic(
			this, &ULDQuestTrackerWidget::HandleDawnDayPhaseChanged);
		Q->OnDawnDaySettled.RemoveDynamic(
			this, &ULDQuestTrackerWidget::HandleDawnDaySettled);
		Q->OnDawnDayProgressChanged.RemoveDynamic(
			this, &ULDQuestTrackerWidget::HandleDawnDayProgressChanged);
	}
	Quest.Reset();
}

void ULDQuestTrackerWidget::Refresh()
{
	// 提示期间不打断：到时 HandleToastExpired 统一 RefreshNow，
	// 期间的接取/进度变化都会在那一次刷新里反映。
	if (bToastActive) return;
	RefreshNow();
}

void ULDQuestTrackerWidget::HandleQuestUpdated(FName /*QuestId*/)
{
	// 不只刷广播的那个任务：接取/完成会改变「追踪谁」，统一重算。
	Refresh();
}

void ULDQuestTrackerWidget::HandleQuestCompleted(FName QuestId)
{
	ULDQuestComponent* Q = Quest.Get();
	const FLDQuestDef* Def = Q ? Q->FindDef(QuestId) : nullptr;
	if (CompletionToastSeconds <= 0.f || !Def)
	{
		RefreshNow();
		return;
	}
	// 短暂提示后切下一个。注意广播顺序：同一次推进里 Updated
	// 先于 Completed 到达（见 LDQuestComponent::AdvanceObjectives），
	// 中间那次 Refresh 与本次提示在同一帧同步完成、渲染前已被
	// 提示覆盖，玩家看不到闪切；随后的 Updated（自动接下一段
	// 主线）被 bToastActive 挡下，到时统一刷到新任务。
	const FText Title = Def->Title.IsEmpty()
		? FText::FromName(QuestId) : Def->Title;
	ShowCompletionToast(
		FText::Format(NSLOCTEXT("LastDawnUI", "QuestCompletedToast",
			"任务完成：{0}"), Title),
		QuestId, /*bIsDawnDay=*/false);
}

void ULDQuestTrackerWidget::HandleDawnDayPhaseChanged(
	ELDDawnDayPhase /*Phase*/)
{
	// 开启/阶段切换都统一重算（不只看广播的阶段：追踪谁由
	// 优先级决定，主线在场时曙光一日不显示）。结算时组件先
	// 广播 Settled 阶段、紧接着 OnDawnDaySettled，本次 Refresh
	// 与结算提示同帧完成、渲染前被提示覆盖，不闪切；提示期间
	// 的新一天开启被 bToastActive 挡下，到时统一刷新。
	Refresh();
}

void ULDQuestTrackerWidget::HandleDawnDayProgressChanged(
	ELDDawnDayPhase /*Phase*/, int32 /*Current*/, int32 /*Target*/)
{
	// 参数是增量快照，显示统一读组件当前状态重算（跨阶段时紧跟
	// PhaseChanged 再刷一次，脏比较保证不重复 SetText）；完成
	// 提示期间 Refresh 只登记待刷新，不打断提示。
	Refresh();
}

void ULDQuestTrackerWidget::HandleDawnDaySettled(int32 DayCount, int32 Score)
{
	if (CompletionToastSeconds <= 0.f)
	{
		RefreshNow();
		return;
	}
	// 与任务完成同一套 3 秒提示：全部阶段完成先显示完成态，
	// 到时切回追踪对象，无任务且新一天未开启则隐藏。
	const FText ToastTitle = DayCount > 0
		? FText::Format(NSLOCTEXT("LastDawnUI", "DawnDaySettledToast",
			"第{0}天曙光一日完成 · 评分 {1}"),
			FText::AsNumber(DayCount), FText::AsNumber(Score))
		: FText::Format(NSLOCTEXT("LastDawnUI", "DawnDaySettledToastNoDay",
			"曙光一日完成 · 评分 {0}"), FText::AsNumber(Score));
	ShowCompletionToast(ToastTitle, NAME_None, /*bIsDawnDay=*/true);
}

void ULDQuestTrackerWidget::ShowCompletionToast(const FText& ToastTitle,
	FName ToastQuestId, bool bIsDawnDay)
{
	TrackedQuestId = ToastQuestId;
	bShowingDawnDay = bIsDawnDay;
	ApplyDisplay(ToastTitle, FText::GetEmpty(), /*bShow=*/true);
	if (ObjectiveText)
	{
		ObjectiveText->SetVisibility(ESlateVisibility::Collapsed);
	}
	bToastActive = true;
	if (UWorld* World = GetWorld())
	{
		// 连环完成时重设定时器，提示以最后一个完成为准。
		World->GetTimerManager().SetTimer(ToastTimer, this,
			&ULDQuestTrackerWidget::HandleToastExpired,
			CompletionToastSeconds, /*bLoop=*/false);
	}
	else
	{
		// 无 World（理论上不应发生）：不卡在提示态，直接切下一个。
		bToastActive = false;
		RefreshNow();
	}
}

void ULDQuestTrackerWidget::HandleToastExpired()
{
	bToastActive = false;
	RefreshNow();
}

void ULDQuestTrackerWidget::RefreshNow()
{
	ULDQuestComponent* Q = Quest.Get();
	if (!Q)
	{
		TrackedQuestId = NAME_None;
		bShowingDawnDay = false;
		ApplyDisplay(FText::GetEmpty(), FText::GetEmpty(), /*bShow=*/false);
		return;
	}

	// 挑追踪对象。状态/定义都按值快照使用，不持有组件内部引用。
	const TArray<FLDQuestState> States = Q->GetQuestStates();
	const FLDQuestState* BestState = nullptr;
	FLDQuestDef BestDef;
	int32 BestPriority = MAX_int32;
	for (const FLDQuestState& State : States)
	{
		if (State.Status != ELDQuestStatus::Active
			&& State.Status != ELDQuestStatus::ReadyToTurnIn)
		{
			continue;
		}
		const FLDQuestDef* Def = Q->FindDef(State.QuestId);
		if (!Def) continue;
		const int32 Priority = TrackPriority(Def->Type, State.Status);
		if (Priority < BestPriority)
		{
			BestPriority = Priority;
			BestState = &State;
			BestDef = *Def;
		}
	}

	if (!BestState)
	{
		// 无进行中任务：曙光一日作每日层兜底显示（不抢主线/
		// 委托/每日任务的位置）。只读 GetDawnDay 按值快照；
		// NotStarted/Settled 时目标行为空，整控件隐藏不占屏。
		const FLDDawnDayState Dawn = Q->GetDawnDay();
		const FText DawnObjective = DawnDayObjectiveText(Dawn);
		TrackedQuestId = NAME_None;
		if (DawnObjective.IsEmpty())
		{
			bShowingDawnDay = false;
			ApplyDisplay(FText::GetEmpty(), FText::GetEmpty(),
				/*bShow=*/false);
			return;
		}
		bShowingDawnDay = true;
		const FText DawnTitle = Dawn.DayCount > 0
			? FText::Format(NSLOCTEXT("LastDawnUI", "DawnDayTrackerTitle",
				"【每日】曙光一日（第{0}天）"),
				FText::AsNumber(Dawn.DayCount))
			: NSLOCTEXT("LastDawnUI", "DawnDayTrackerTitleNoDay",
				"【每日】曙光一日");
		ApplyDisplay(DawnTitle, DawnObjective, /*bShow=*/true);
		return;
	}

	TrackedQuestId = BestState->QuestId;
	bShowingDawnDay = false;
	const FText QuestTitle = BestDef.Title.IsEmpty()
		? FText::FromName(BestState->QuestId) : BestDef.Title;
	const FText Title = FText::Format(
		NSLOCTEXT("LastDawnUI", "QuestTrackerTitle", "{0} {1}"),
		TypePrefix(BestDef.Type), QuestTitle);

	FText Objective;
	if (BestState->Status == ELDQuestStatus::ReadyToTurnIn)
	{
		Objective = NSLOCTEXT("LastDawnUI", "QuestReadyToTurnIn",
			"目标已完成，等待交付");
	}
	else
	{
		// 当前目标 = 第一个未完成目标（与组件顺序推进口径一致）。
		// 定义与状态目标数不一致时按较小者走，越界部分不显示。
		const int32 NumObjectives = FMath::Min(
			BestDef.Objectives.Num(), BestState->Objectives.Num());
		bool bFoundCurrent = false;
		for (int32 i = 0; i < NumObjectives; ++i)
		{
			if (BestState->Objectives[i].bDone) continue;
			const FLDQuestObjectiveDef& ObjDef = BestDef.Objectives[i];
			const FText Desc = ObjDef.Description.IsEmpty()
				? ObjectiveFallbackLabel(ObjDef.Type) : ObjDef.Description;
			const int32 Required = FMath::Max(ObjDef.RequiredCount, 1);
			const int32 Progress = FMath::Clamp(
				BestState->Objectives[i].Progress, 0, Required);
			Objective = FText::Format(
				NSLOCTEXT("LastDawnUI", "QuestTrackerObjective",
					"{0}（{1}/{2}）"),
				Desc, FText::AsNumber(Progress), FText::AsNumber(Required));
			bFoundCurrent = true;
			break;
		}
		if (!bFoundCurrent)
		{
			// Active 但目标全完成（瞬态/数据不一致）：按待交付显示，
			// 不显示空目标行误导玩家。
			Objective = NSLOCTEXT("LastDawnUI", "QuestReadyToTurnIn",
				"目标已完成，等待交付");
		}
	}

	ApplyDisplay(Title, Objective, /*bShow=*/true);
}

void ULDQuestTrackerWidget::ApplyDisplay(const FText& InTitle,
	const FText& InObjective, bool bShow)
{
	if (ObjectiveText)
	{
		// 完成提示时目标行收起（HandleQuestCompleted 在 ApplyDisplay
		// 后再 Collapsed）；正常显示时目标行恒可见（空文本也占位，
		// 避免面板高度跳动）。
		ObjectiveText->SetVisibility(bShow
			? ESlateVisibility::HitTestInvisible
			: ESlateVisibility::Collapsed);
	}
	if (!bShow)
	{
		if (bCachedShown)
		{
			SetVisibility(ESlateVisibility::Collapsed);
			bCachedShown = false;
			CachedTitle = FText::GetEmpty();
			CachedObjective = FText::GetEmpty();
		}
		return;
	}

	// 脏比较：标题/目标都没变且已显示则不 SetText、不 Invalidate。
	if (!bCachedShown || !CachedTitle.EqualTo(InTitle))
	{
		if (TitleText) TitleText->SetText(InTitle);
		CachedTitle = InTitle;
	}
	if (!bCachedShown || !CachedObjective.EqualTo(InObjective))
	{
		if (ObjectiveText) ObjectiveText->SetText(InObjective);
		CachedObjective = InObjective;
	}
	if (!bCachedShown)
	{
		SetVisibility(ESlateVisibility::HitTestInvisible);
		bCachedShown = true;
	}
}

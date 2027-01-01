#include "UI/LDQuestLogWidget.h"
#include "Audio/LDAudioManager.h"
#include "LDPlayerCharacter.h"
#include "Styling/SlateColor.h"
#include "Styling/SlateTypes.h"
#include "Systems/LDInventoryComponent.h"
#include "Systems/LDItemTypes.h"
#include "Systems/LDQuestComponent.h"
#include "UI/LDUICommon.h"
#include "Blueprint/WidgetTree.h"
#include "Components/Border.h"
#include "Components/Button.h"
#include "Components/CanvasPanel.h"
#include "Components/CanvasPanelSlot.h"
#include "Components/HorizontalBox.h"
#include "Components/HorizontalBoxSlot.h"
#include "Components/ScrollBox.h"
#include "Components/ScrollBoxSlot.h"
#include "Components/SizeBox.h"
#include "Components/TextBlock.h"
#include "Components/VerticalBox.h"
#include "Components/VerticalBoxSlot.h"

namespace
{
// 尺寸（设计单位，横屏手指口径；面板 1400×880 由 HUD 落位）。
constexpr float HeaderButtonHeight = 104.f;

void SetFontSize(UTextBlock* Label, float Size)
{
	if (!Label) return;
	FSlateFontInfo Font = Label->GetFont();
	Font.Size = Size;
	Label->SetFont(Font);
}

UTextBlock* MakeText(UWidgetTree* Tree, const FString& Text,
	const FLinearColor& Color, float FontSize = 34.f,
	ETextJustify::Type Justify = ETextJustify::Left)
{
	UTextBlock* Label = Tree->ConstructWidget<UTextBlock>(UTextBlock::StaticClass());
	Label->SetText(FText::FromString(Text));
	Label->SetJustification(Justify);
	Label->SetColorAndOpacity(FSlateColor(Color));
	SetFontSize(Label, FontSize);
	Label->SetAutoWrapText(true);
	Label->SetVisibility(ESlateVisibility::HitTestInvisible);
	return Label;
}

UButton* MakeButton(UWidgetTree* Tree, const FName& Name, const FString& Text,
	float FontSize = 36.f)
{
	UButton* Btn = Tree->ConstructWidget<UButton>(UButton::StaticClass(), Name);
	Btn->SetBackgroundColor(LDUIColors::ButtonNormal);
	Btn->SetContent(MakeText(Tree, Text, LDUIColors::PaperText, FontSize,
		ETextJustify::Center));
	return Btn;
}

USizeBox* WrapSize(UWidgetTree* Tree, UWidget* Inner, float Width, float Height)
{
	USizeBox* Box = Tree->ConstructWidget<USizeBox>(USizeBox::StaticClass());
	if (Width > 0.f) Box->SetWidthOverride(Width);
	if (Height > 0.f) Box->SetHeightOverride(Height);
	Box->SetContent(Inner);
	return Box;
}

FString StatusText(ELDQuestStatus Status)
{
	switch (Status)
	{
	case ELDQuestStatus::Active:        return TEXT("进行中");
	case ELDQuestStatus::ReadyToTurnIn: return TEXT("可交付");
	case ELDQuestStatus::Completed:     return TEXT("已完成");
	case ELDQuestStatus::Available:     return TEXT("可接取");
	case ELDQuestStatus::Failed:        return TEXT("已失败");
	case ELDQuestStatus::Locked:        return TEXT("未解锁");
	}
	return TEXT("未解锁");
}

// 状态色：可交付锈橙提亮（该回营地/找 NPC 了），已完成灰黄压暗，
// 其余纸黄/灰黄，不用鲜艳网游色。
FLinearColor StatusColor(ELDQuestStatus Status)
{
	switch (Status)
	{
	case ELDQuestStatus::ReadyToTurnIn: return LDUIColors::RustAccent;
	case ELDQuestStatus::Active:        return LDUIColors::PaperText;
	case ELDQuestStatus::Available:     return LDUIColors::AshYellow;
	case ELDQuestStatus::Failed:        return LDUIColors::LowWarning;
	default:                            return LDUIColors::MutedText;
	}
}

// 「曙光一日」顶部行：阶段 + 当前阶段进度（与任务追踪每日层同口径，
// 只显示当前第一个未完成阶段；回营阶段无计数）。
FString DawnDayLine(const FLDDawnDayState& Day)
{
	switch (Day.Phase)
	{
	case ELDDawnDayPhase::NotStarted:
		return TEXT("曙光一日：尚未开启（黎明后开启当日闭环）");
	case ELDDawnDayPhase::Gather:
		return FString::Printf(TEXT("曙光一日（第 %d 天）· 采集阶段 %d/%d"),
			Day.DayCount, Day.Gathered, Day.GatherTarget);
	case ELDDawnDayPhase::Craft:
		return FString::Printf(TEXT("曙光一日（第 %d 天）· 制作阶段 %d/%d"),
			Day.DayCount, Day.Crafted, Day.CraftTarget);
	case ELDDawnDayPhase::Clear:
		return FString::Printf(TEXT("曙光一日（第 %d 天）· 清剿阶段 %d/%d"),
			Day.DayCount, Day.Killed, Day.KillTarget);
	case ELDDawnDayPhase::Return:
		return FString::Printf(TEXT("曙光一日（第 %d 天）· 回营结算"),
			Day.DayCount);
	case ELDDawnDayPhase::Settled:
		return FString::Printf(TEXT("曙光一日（第 %d 天）· 已结算，评分 %d"),
			Day.DayCount, Day.Score);
	}
	return TEXT("曙光一日：尚未开启");
}

// 一条任务的正文（标题行单独着色，正文含目标与奖励）。
FString QuestBodyText(const FLDQuestDef& Def, const FLDQuestState* State,
	const UDataTable* ItemTable)
{
	FString Body;
	for (int32 i = 0; i < Def.Objectives.Num(); ++i)
	{
		const FLDQuestObjectiveDef& Obj = Def.Objectives[i];
		const int32 Progress = (State && State->Objectives.IsValidIndex(i))
			? FMath::Min(State->Objectives[i].Progress, Obj.RequiredCount) : 0;
		const bool bDone = State && State->Objectives.IsValidIndex(i)
			&& State->Objectives[i].bDone;
		const FString Desc = Obj.Description.IsEmpty()
			? Obj.TargetId.ToString() : Obj.Description.ToString();
		Body += FString::Printf(TEXT("%s %s（%d/%d）\n"),
			bDone ? TEXT("✓") : TEXT("·"), *Desc, Progress, Obj.RequiredCount);
	}
	if (!Def.TurnInCosts.IsEmpty())
	{
		FString Costs;
		for (const FLDItemAmount& Cost : Def.TurnInCosts)
		{
			const FLDItemDef* ItemDef = LDItems::FindDef(Cost.ItemId, ItemTable);
			const FString Name = (ItemDef && !ItemDef->DisplayName.IsEmpty())
				? ItemDef->DisplayName.ToString() : Cost.ItemId.ToString();
			if (!Costs.IsEmpty()) Costs += TEXT("、");
			Costs += FString::Printf(TEXT("%s ×%d"), *Name, Cost.Count);
		}
		Body += FString::Printf(TEXT("上交：%s（交付时扣除）\n"), *Costs);
	}
	if (!Def.Rewards.IsEmpty())
	{
		FString Rewards;
		for (const FLDItemAmount& Reward : Def.Rewards)
		{
			const FLDItemDef* ItemDef = LDItems::FindDef(Reward.ItemId, ItemTable);
			const FString Name = (ItemDef && !ItemDef->DisplayName.IsEmpty())
				? ItemDef->DisplayName.ToString() : Reward.ItemId.ToString();
			if (!Rewards.IsEmpty()) Rewards += TEXT("、");
			Rewards += FString::Printf(TEXT("%s ×%d"), *Name, Reward.Count);
		}
		Body += FString::Printf(TEXT("奖励：%s"), *Rewards);
	}
	return Body;
}
} // namespace

void ULDQuestLogWidget::NativeConstruct()
{
	Super::NativeConstruct();
	// 根不吃触摸：面板吃，空白穿透到摇杆/视角（不暂停游戏，
	// 跟随背包/制作/设置面板惯例）。
	SetVisibility(ESlateVisibility::SelfHitTestInvisible);
	BuildFallbackIfNeeded();
	if (BtnClose) BtnClose->OnClicked.AddUniqueDynamic(this, &ULDQuestLogWidget::HandleCloseClicked);
	ResolveComponents(); // BindToPlayer 可能早于构造，这里补接委托
	RefreshAll();
}

void ULDQuestLogWidget::NativeDestruct()
{
	UnbindDelegates();
	Super::NativeDestruct();
}

void ULDQuestLogWidget::BuildFallbackIfNeeded()
{
	if (!WidgetTree)
	{
		return;
	}
	const bool bAllBound = PanelBorder && DawnDayText && BtnClose && QuestScroll;
	if (bAllBound)
	{
		return;
	}

	UCanvasPanel* Root = WidgetTree->ConstructWidget<UCanvasPanel>(
		UCanvasPanel::StaticClass(), TEXT("QuestLogRoot"));
	WidgetTree->RootWidget = Root;

	// 面板占满 HUD 给的矩形（建议 1400×880 居中，见头文件注释）。
	PanelBorder = WidgetTree->ConstructWidget<UBorder>(UBorder::StaticClass(), TEXT("PanelBorder"));
	PanelBorder->SetBrushColor(LDUIColors::PanelDarkStrong);
	PanelBorder->SetPadding(FMargin(24.f));
	UVerticalBox* Content = WidgetTree->ConstructWidget<UVerticalBox>(
		UVerticalBox::StaticClass(), TEXT("ContentBox"));
	PanelBorder->SetContent(Content);
	if (UCanvasPanelSlot* S = Root->AddChildToCanvas(PanelBorder))
	{
		S->SetAnchors(FAnchors(0.f, 0.f, 1.f, 1.f));
		S->SetOffsets(FMargin(0.f));
	}

	auto AddContentRow = [Content](UWidget* Row, bool bFill, float TopPad)
	{
		if (UVerticalBoxSlot* S = Content->AddChildToVerticalBox(Row))
		{
			S->SetSize(FSlateChildSize(bFill ? ESlateSizeRule::Fill : ESlateSizeRule::Automatic));
			S->SetPadding(FMargin(0.f, TopPad, 0.f, 0.f));
		}
	};

	// 标题行：任务 + 曙光一日 + 关闭
	UHorizontalBox* Header = WidgetTree->ConstructWidget<UHorizontalBox>(UHorizontalBox::StaticClass());
	UTextBlock* Title = MakeText(WidgetTree, TEXT("任务"), LDUIColors::PaperText, 44.f);
	if (UHorizontalBoxSlot* S = Header->AddChildToHorizontalBox(Title))
	{
		S->SetSize(FSlateChildSize(ESlateSizeRule::Automatic));
		S->SetVerticalAlignment(VAlign_Center);
		S->SetPadding(FMargin(0.f, 0.f, 32.f, 0.f));
	}
	DawnDayText = MakeText(WidgetTree, TEXT(""), LDUIColors::AshYellow, 34.f);
	if (UHorizontalBoxSlot* S = Header->AddChildToHorizontalBox(DawnDayText.Get()))
	{
		S->SetSize(FSlateChildSize(ESlateSizeRule::Fill));
		S->SetVerticalAlignment(VAlign_Center);
	}
	BtnClose = MakeButton(WidgetTree, TEXT("BtnClose"), TEXT("关闭"));
	if (UHorizontalBoxSlot* S = Header->AddChildToHorizontalBox(
		WrapSize(WidgetTree, BtnClose.Get(), 220.f, HeaderButtonHeight)))
	{
		S->SetSize(FSlateChildSize(ESlateSizeRule::Automatic));
		S->SetPadding(FMargin(12.f, 0.f, 0.f, 0.f));
	}
	AddContentRow(Header, false, 0.f);

	// 分组任务列表（滚动；行由 RefreshAll 生成）
	QuestScroll = WidgetTree->ConstructWidget<UScrollBox>(
		UScrollBox::StaticClass(), TEXT("QuestScroll"));
	AddContentRow(QuestScroll.Get(), true, 12.f);
}

void ULDQuestLogWidget::BindToPlayer(ALDPlayerCharacter* InPlayer)
{
	if (Player.Get() != InPlayer)
	{
		UnbindDelegates();
		Player = InPlayer;
		Quest.Reset();
	}
	ResolveComponents();
	RefreshAll();
}

void ULDQuestLogWidget::ResolveComponents()
{
	ALDPlayerCharacter* P = Player.Get();
	if (!P)
	{
		return;
	}
	if (!Quest.IsValid())
	{
		Quest = P->Quest ? P->Quest : P->FindComponentByClass<ULDQuestComponent>();
	}
	// 事件驱动刷新（AddUnique 防重复绑定；无 Tick 轮询）
	if (ULDQuestComponent* Q = Quest.Get())
	{
		Q->OnQuestUpdated.AddUniqueDynamic(this, &ULDQuestLogWidget::HandleQuestUpdated);
		Q->OnQuestCompleted.AddUniqueDynamic(this, &ULDQuestLogWidget::HandleQuestCompleted);
		Q->OnDawnDayPhaseChanged.AddUniqueDynamic(this, &ULDQuestLogWidget::HandleDawnDayPhaseChanged);
		Q->OnDawnDayProgressChanged.AddUniqueDynamic(this, &ULDQuestLogWidget::HandleDawnDayProgressChanged);
	}
}

void ULDQuestLogWidget::UnbindDelegates()
{
	if (ULDQuestComponent* Q = Quest.Get())
	{
		Q->OnQuestUpdated.RemoveDynamic(this, &ULDQuestLogWidget::HandleQuestUpdated);
		Q->OnQuestCompleted.RemoveDynamic(this, &ULDQuestLogWidget::HandleQuestCompleted);
		Q->OnDawnDayPhaseChanged.RemoveDynamic(this, &ULDQuestLogWidget::HandleDawnDayPhaseChanged);
		Q->OnDawnDayProgressChanged.RemoveDynamic(this, &ULDQuestLogWidget::HandleDawnDayProgressChanged);
	}
}

void ULDQuestLogWidget::RefreshAll()
{
	if (!QuestScroll || !WidgetTree)
	{
		return;
	}
	ULDQuestComponent* Q = Quest.Get();
	if (DawnDayText)
	{
		DawnDayText->SetText(FText::FromString(Q
			? DawnDayLine(Q->GetDawnDay())
			: FString(TEXT("未绑定玩家任务"))));
	}
	QuestScroll->ClearChildren();
	RowActionButtons.Reset();
	RowActionQuestIds.Reset();
	if (!Q)
	{
		QuestScroll->AddChild(MakeText(WidgetTree,
			TEXT("未绑定玩家任务，打开游戏后重试。"), LDUIColors::MutedText, 34.f));
		return;
	}

	// 状态快照按 QuestId 索引（目标进度与 Def 同序对齐）。
	TMap<FName, FLDQuestState> States;
	for (const FLDQuestState& State : Q->GetQuestStates())
	{
		States.Add(State.QuestId, State);
	}
	ALDPlayerCharacter* P = Player.Get();
	const UDataTable* ItemTable = (P && P->InventoryComp)
		? P->InventoryComp->ItemTable : nullptr;

	// 分组收集：主线 / NPC 委托 / 营地委托。GetAllQuestIds 顺序
	// 不保证（默认表走 TMap），组内按章节、链、Id 排序稳定显示。
	struct FQuestRow
	{
		FName QuestId;
		const FLDQuestDef* Def = nullptr;
		ELDQuestStatus Status = ELDQuestStatus::Locked;
	};
	TArray<FQuestRow> MainRows, NpcRows, CommissionRows;
	bool bLockedMainShown = false;
	TArray<FName> AllIds = Q->GetAllQuestIds();
	AllIds.Sort([](const FName& A, const FName& B)
	{
		return A.ToString() < B.ToString();
	});
	for (const FName QuestId : AllIds)
	{
		const FLDQuestDef* Def = Q->FindDef(QuestId);
		if (!Def)
		{
			continue;
		}
		const ELDQuestStatus Status = Q->GetQuestStatus(QuestId);
		const bool bIsMain = Def->Type == ELDQuestType::Main;
		if (Status == ELDQuestStatus::Locked)
		{
			// Locked 主线只留下一章一条剪影提示（AllIds 已排序，
			// 主线 Id 按章节递增，第一条 Locked 即下一章）；
			// Locked 委托后续环不显示，不剧透。
			if (bIsMain && !bLockedMainShown)
			{
				bLockedMainShown = true;
				MainRows.Add({ QuestId, Def, Status });
			}
			continue;
		}
		FQuestRow Row{ QuestId, Def, Status };
		if (bIsMain) MainRows.Add(Row);
		else if (!Def->NpcChainId.IsNone()) NpcRows.Add(Row);
		else CommissionRows.Add(Row);
	}
	auto SortRows = [](TArray<FQuestRow>& Rows)
	{
		Rows.Sort([](const FQuestRow& A, const FQuestRow& B)
		{
			if (A.Def->ChapterIndex != B.Def->ChapterIndex)
			{
				return A.Def->ChapterIndex < B.Def->ChapterIndex;
			}
			if (A.Def->NpcChainId != B.Def->NpcChainId)
			{
				return A.Def->NpcChainId.ToString() < B.Def->NpcChainId.ToString();
			}
			return A.QuestId.ToString() < B.QuestId.ToString();
		});
	};
	SortRows(MainRows);
	SortRows(NpcRows);
	SortRows(CommissionRows);

	auto AddGroup = [this, &States, ItemTable](const FString& GroupTitle,
		const TArray<FQuestRow>& Rows)
	{
		UTextBlock* GroupLabel = MakeText(WidgetTree, GroupTitle,
			LDUIColors::AshYellow, 38.f);
		if (UScrollBoxSlot* S = Cast<UScrollBoxSlot>(QuestScroll->AddChild(GroupLabel)))
		{
			S->SetPadding(FMargin(0.f, 16.f, 0.f, 8.f));
		}
		if (Rows.IsEmpty())
		{
			QuestScroll->AddChild(MakeText(WidgetTree, TEXT("（暂无）"),
				LDUIColors::MutedText, 32.f));
			return;
		}
		for (const FQuestRow& Row : Rows)
		{
			UBorder* RowBorder = WidgetTree->ConstructWidget<UBorder>(UBorder::StaticClass());
			RowBorder->SetBrushColor(LDUIColors::PanelDark);
			RowBorder->SetPadding(FMargin(20.f, 14.f));
			// SelfHitTestInvisible：边框本身不吃触摸，行内接取/
			// 交付按钮可点（文本标签各自 HitTestInvisible）
			RowBorder->SetVisibility(ESlateVisibility::SelfHitTestInvisible);
			UVerticalBox* RowBox = WidgetTree->ConstructWidget<UVerticalBox>(UVerticalBox::StaticClass());
			RowBorder->SetContent(RowBox);

			const bool bSilhouette = Row.Status == ELDQuestStatus::Locked;
			const FString Title = bSilhouette
				? FString::Printf(TEXT("下一章 · %s"), *StatusText(Row.Status))
				: FString::Printf(TEXT("%s【%s】"),
					Row.Def->Title.IsEmpty() ? *Row.QuestId.ToString()
						: *Row.Def->Title.ToString(),
					*StatusText(Row.Status));
			UTextBlock* TitleLabel = MakeText(WidgetTree, Title,
				StatusColor(Row.Status), 38.f);
			RowBox->AddChildToVerticalBox(TitleLabel);

			const FString Body = bSilhouette
				? FString(TEXT("完成当前主线后开启。"))
				: QuestBodyText(*Row.Def, States.Find(Row.QuestId), ItemTable);
			if (!Body.IsEmpty())
			{
				UTextBlock* BodyLabel = MakeText(WidgetTree, Body,
					LDUIColors::MutedText, 32.f);
				if (UVerticalBoxSlot* S = RowBox->AddChildToVerticalBox(BodyLabel))
				{
					S->SetPadding(FMargin(0.f, 6.f, 0.f, 0.f));
				}
			}
			if (UScrollBoxSlot* S = Cast<UScrollBoxSlot>(QuestScroll->AddChild(RowBorder)))
			{
				S->SetPadding(FMargin(0.f, 0.f, 0.f, 10.f));
			}
		}
	};
	AddGroup(TEXT("主线"), MainRows);
	AddGroup(TEXT("NPC 委托"), NpcRows);
	AddGroup(TEXT("营地/每日委托"), CommissionRows);
}

void ULDQuestLogWidget::PlayError()
{
	if (ULDAudioManager* Audio = ULDAudioManager::Get(this)) Audio->PlayUIError();
}

void ULDQuestLogWidget::PlayClick()
{
	if (ULDAudioManager* Audio = ULDAudioManager::Get(this)) Audio->PlayUIClick();
}

void ULDQuestLogWidget::HandleCloseClicked()
{
	PlayClick();
	OnClosed.Broadcast(); // HUD 收起面板（同背包/制作面板口径）
}

void ULDQuestLogWidget::HandleQuestActionClicked()
{
	ULDQuestComponent* Q = Quest.Get();
	if (!Q) return;
	for (int32 i = 0; i < RowActionButtons.Num()
		&& i < RowActionQuestIds.Num(); ++i)
	{
		if (!RowActionButtons[i] || !RowActionButtons[i]->IsPressed())
		{
			continue;
		}
		const FName QuestId = RowActionQuestIds[i];
		const ELDQuestStatus Status = Q->GetQuestStatus(QuestId);
		bool bOk = false;
		if (Status == ELDQuestStatus::Available)
		{
			bOk = Q->AcceptQuest(QuestId);
		}
		else if (Status == ELDQuestStatus::ReadyToTurnIn)
		{
			// 上交类物资不齐时 TurnInQuest 返回 false 停在可交付
			bOk = Q->TurnInQuest(QuestId);
		}
		if (bOk) PlayClick(); else PlayError();
		// 成功路径的 OnQuestUpdated/Completed 已同步 RefreshAll
		// 重建行（本按钮随之销毁，此后不再碰 RowAction* 数组）；
		// 失败无广播，手动刷一次让状态/计数与真值对齐
		if (!bOk) RefreshAll();
		return;
	}
}

void ULDQuestLogWidget::HandleQuestUpdated(FName /*QuestId*/)
{
	RefreshAll();
}

void ULDQuestLogWidget::HandleQuestCompleted(FName /*QuestId*/)
{
	RefreshAll();
}

void ULDQuestLogWidget::HandleDawnDayPhaseChanged(ELDDawnDayPhase /*Phase*/)
{
	RefreshAll();
}

void ULDQuestLogWidget::HandleDawnDayProgressChanged(ELDDawnDayPhase /*Phase*/,
	int32 /*Current*/, int32 /*Target*/)
{
	// 只刷顶部曙光一日行即可，但整表重建同为事件驱动小开销，
	// 与任务更新走同一路径防两处口径漂移。
	RefreshAll();
}

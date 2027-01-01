#include "UI/LDRadioLogWidget.h"
#include "Audio/LDAudioManager.h"
#include "LDPlayerCharacter.h"
#include "Styling/SlateColor.h"
#include "Styling/SlateTypes.h"
#include "Systems/LDQuestComponent.h"
#include "Systems/LDStoryComponent.h"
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

// 5 名核心 NPC（Docs/Story.md §4 定稿名；显示名优先查剧情定义，
// 这里是定义缺失时的回退，不另编名字）。
struct FNpcInfo
{
	const TCHAR* NpcId;
	const TCHAR* FallbackName;
};
const FNpcInfo Npcs[] = {
	{ TEXT("NPC_SHEN"),  TEXT("沈伯") },
	{ TEXT("NPC_TANG"),  TEXT("阿棠") },
	{ TEXT("NPC_CHUI"),  TEXT("老锤") },
	{ TEXT("NPC_LIN"),   TEXT("林晚") },
	{ TEXT("NPC_MAN"),   TEXT("小满") },
};

FString DawnDayPhaseText(ELDDawnDayPhase Phase)
{
	switch (Phase)
	{
	case ELDDawnDayPhase::NotStarted: return TEXT("尚未开启");
	case ELDDawnDayPhase::Gather:     return TEXT("采集阶段");
	case ELDDawnDayPhase::Craft:      return TEXT("制作阶段");
	case ELDDawnDayPhase::Clear:      return TEXT("清剿阶段");
	case ELDDawnDayPhase::Return:     return TEXT("回营结算");
	case ELDDawnDayPhase::Settled:    return TEXT("已结算");
	}
	return TEXT("尚未开启");
}
} // namespace

void ULDRadioLogWidget::NativeConstruct()
{
	Super::NativeConstruct();
	// 根不吃触摸：面板吃，空白穿透到摇杆/视角（不暂停游戏，
	// 跟随背包/制作/设置面板惯例）。
	SetVisibility(ESlateVisibility::SelfHitTestInvisible);
	BuildFallbackIfNeeded();
	if (BtnClose) BtnClose->OnClicked.AddUniqueDynamic(this, &ULDRadioLogWidget::HandleCloseClicked);
	RefreshAll();
}

void ULDRadioLogWidget::BuildFallbackIfNeeded()
{
	if (!WidgetTree)
	{
		return;
	}
	const bool bAllBound = PanelBorder && LogScroll && FooterText && BtnClose;
	if (bAllBound)
	{
		return;
	}

	UCanvasPanel* Root = WidgetTree->ConstructWidget<UCanvasPanel>(
		UCanvasPanel::StaticClass(), TEXT("RadioLogRoot"));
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

	// 标题行：营地电台 + 关闭（无输入框/发送钮：单机无聊天后端）
	UHorizontalBox* Header = WidgetTree->ConstructWidget<UHorizontalBox>(UHorizontalBox::StaticClass());
	UTextBlock* Title = MakeText(WidgetTree, TEXT("营地电台"), LDUIColors::PaperText, 44.f);
	if (UHorizontalBoxSlot* S = Header->AddChildToHorizontalBox(Title))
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

	// 日志列表（滚动；行由 RefreshAll 按真实状态生成）
	LogScroll = WidgetTree->ConstructWidget<UScrollBox>(
		UScrollBox::StaticClass(), TEXT("LogScroll"));
	AddContentRow(LogScroll.Get(), true, 12.f);

	// 底部小字：如实注明非联机聊天
	FooterText = MakeText(WidgetTree,
		TEXT("联机聊天未接入，此处为营地电台日志"),
		LDUIColors::MutedText, 28.f, ETextJustify::Center);
	AddContentRow(FooterText.Get(), false, 12.f);
}

void ULDRadioLogWidget::BindToPlayer(ALDPlayerCharacter* InPlayer)
{
	Player = InPlayer;
	RefreshAll();
}

void ULDRadioLogWidget::RefreshAll()
{
	if (!LogScroll || !WidgetTree)
	{
		return;
	}
	LogScroll->ClearChildren();

	auto AddLogLine = [this](const FString& Text, const FLinearColor& Color)
	{
		UBorder* RowBorder = WidgetTree->ConstructWidget<UBorder>(UBorder::StaticClass());
		RowBorder->SetBrushColor(LDUIColors::PanelDark);
		RowBorder->SetPadding(FMargin(20.f, 14.f));
		RowBorder->SetVisibility(ESlateVisibility::HitTestInvisible);
		RowBorder->SetContent(MakeText(WidgetTree, Text, Color, 34.f));
		if (UScrollBoxSlot* S = Cast<UScrollBoxSlot>(LogScroll->AddChild(RowBorder)))
		{
			S->SetPadding(FMargin(0.f, 0.f, 0.f, 10.f));
		}
	};

	ALDPlayerCharacter* P = Player.Get();
	ULDStoryComponent* Story = P ? P->Story : nullptr;
	ULDQuestComponent* Quest = P ? P->Quest : nullptr;
	if (!Story && !Quest)
	{
		// 未绑定时现生成行只有这一句，但追加日志行仍要在
		// 下方显示（求救行不因面板未绑玩家被吞），故不 return
		AddLogLine(TEXT("[营地电台] 未绑定玩家状态，打开游戏后重试。"),
			LDUIColors::MutedText);
	}

	if (Story)
	{
		const int32 Chapter = Story->GetCurrentChapter();
		const FLDChapterDef* ChapterDef = Story->FindChapter(
			FName(*FString::Printf(TEXT("CH%d"), Chapter)));
		AddLogLine((ChapterDef && !ChapterDef->Title.IsEmpty())
			? FString::Printf(TEXT("[营地电台] 当前章节：第 %d 章「%s」"),
				Chapter, *ChapterDef->Title.ToString())
			: FString::Printf(TEXT("[营地电台] 当前章节：第 %d 章"), Chapter),
			LDUIColors::PaperText);
	}

	if (Quest)
	{
		const FLDDawnDayState Day = Quest->GetDawnDay();
		AddLogLine(FString::Printf(TEXT("[营地电台] 曙光第 %d 天，曙光一日%s。"),
			Day.DayCount, *DawnDayPhaseText(Day.Phase)),
			LDUIColors::PaperText);
		AddLogLine(Day.bNightRaidSurvived
			? FString(TEXT("[营地电台] 上一夜夜袭已熬过，篝火还在。"))
			: FString(TEXT("[营地电台] 尚无夜袭存活记录，入夜守好篝火。")),
			LDUIColors::PaperText);
	}

	if (Story)
	{
		AddLogLine(FString::Printf(TEXT("[营地电台] 已清剿区域 %d/7。"),
			Story->GetCounter(TEXT("zones_cleared"))),
			LDUIColors::PaperText);

		// NPC 委托链当前环（阶段下标查链状态，标题查任务定义）
		TMap<FName, FLDNpcChainState> ChainStates;
		for (const FLDNpcChainState& State : Story->GetNpcChainStates())
		{
			ChainStates.Add(State.NpcId, State);
		}
		for (const FNpcInfo& Npc : Npcs)
		{
			const FName NpcId(Npc.NpcId);
			const FLDNpcChainDef* ChainDef = Story->FindNpcChain(NpcId);
			const FString Name = (ChainDef && !ChainDef->DisplayName.IsEmpty())
				? ChainDef->DisplayName.ToString() : FString(Npc.FallbackName);
			const FName CurrentQuest = Story->GetNpcChainCurrentQuest(NpcId);
			if (CurrentQuest.IsNone())
			{
				AddLogLine(FString::Printf(TEXT("[营地电台] %s的委托链已完成。"), *Name),
					LDUIColors::MutedText);
				continue;
			}
			const FLDQuestDef* QuestDef = Quest ? Quest->FindDef(CurrentQuest) : nullptr;
			const FString QuestTitle = (QuestDef && !QuestDef->Title.IsEmpty())
				? QuestDef->Title.ToString() : CurrentQuest.ToString();
			const FLDNpcChainState* ChainState = ChainStates.Find(NpcId);
			const int32 Stage = ChainState ? ChainState->StageIndex + 1 : 1;
			AddLogLine(FString::Printf(TEXT("[营地电台] %s委托第 %d 环：「%s」"),
				*Name, Stage, *QuestTitle),
				LDUIColors::PaperText);
		}
	}

	// 外部追加日志行（求救信号等事件行，见 AppendLogEntry）：
	// 现生成状态行之后按追加顺序显示，灰黄字与状态行区分；
	// 现生成口径不变，追加行不冒充状态行
	for (const FText& Entry : AppendedLogEntries)
	{
		AddLogLine(Entry.ToString(), LDUIColors::AshYellow);
	}
}

void ULDRadioLogWidget::AppendLogEntry(const FText& LogLine)
{
	if (LogLine.IsEmpty()) return;
	AppendedLogEntries.Add(LogLine);
	while (AppendedLogEntries.Num() > MaxAppendedLogEntries)
	{
		AppendedLogEntries.RemoveAt(0); // 滚动淘汰最旧行
	}
	// 面板已构造时立即重建显示（打开中也能看到新行）；
	// 未构造时 RefreshAll 因 LogScroll 为空空转，行已存入
	// 清单，NativeConstruct/打开 RefreshAll 时显示
	RefreshAll();
}

void ULDRadioLogWidget::PlayError()
{
	if (ULDAudioManager* Audio = ULDAudioManager::Get(this)) Audio->PlayUIError();
}

void ULDRadioLogWidget::PlayClick()
{
	if (ULDAudioManager* Audio = ULDAudioManager::Get(this)) Audio->PlayUIClick();
}

void ULDRadioLogWidget::HandleCloseClicked()
{
	PlayClick();
	OnClosed.Broadcast(); // HUD 收起面板（同背包/制作面板口径）
}

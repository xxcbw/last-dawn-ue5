#include "UI/LDSideDrawerWidget.h"
#include "Audio/LDAudioManager.h"
#include "Styling/SlateColor.h"
#include "Styling/SlateTypes.h" // FSlateFontInfo（条目标签字号）
#include "Blueprint/WidgetTree.h"
#include "Components/Border.h"
#include "Components/Button.h"
#include "Components/CanvasPanel.h"
#include "Components/CanvasPanelSlot.h"
#include "Components/HorizontalBox.h"
#include "Components/HorizontalBoxSlot.h"
#include "Components/ScrollBox.h"
#include "Components/SizeBox.h"
#include "Components/TextBlock.h"
#include "Components/VerticalBox.h"
#include "Components/VerticalBoxSlot.h"

namespace
{
// 条目布局常量（设计单位，横屏 2772×1280）：
// - 参考可用高取紧凑档面板内高（DrawerSize 高 596 - 面板上下
//   Padding 各 10 = 576，见 LDUILayout CompactSpec）；标准档内高
//   620，比参考高 44，条目按参考高排布后底部留一点呼吸空间，
//   不为填满把条目再拉高。实际面板比参考矮（WBP 改尺寸）时
//   靠 EntryScroll 滚动兜底，不压扁条目。
// - 条高均分后钳 [Min,Max]：最小 96 与 LDUILayout 名义条高
//   DrawerEntryHeight（96/97）对齐，手指命中不小于旧单列
//   （现 12 条目两列 6 行，均分约 89 跌破最小高、条高钳 96，
//   每条约 132×96、总高 616：标准档内高 620 刚好容纳，紧凑
//   档靠 EntryScroll 滚动）；
//   最大 160 防条目少时单条过高发空。
// - 条目 >4 两列、<=4 单列（少条目时单列宽条更好点）。
constexpr float ReferenceAvailableHeight = 576.f;
constexpr float MinEntryHeight = 96.f;
constexpr float MaxEntryHeight = 160.f;
constexpr float EntryGap = 8.f;
constexpr float EntryLabelFontSize = 34.f;
} // namespace

FText ULDSideDrawerWidget::EntryLabel(ELDDrawerEntry Entry)
{
	switch (Entry)
	{
	case ELDDrawerEntry::Map:      return FText::FromString(TEXT("地图"));
	case ELDDrawerEntry::Chat:     return FText::FromString(TEXT("聊天"));
	case ELDDrawerEntry::Settings: return FText::FromString(TEXT("设置"));
	case ELDDrawerEntry::Quests:   return FText::FromString(TEXT("任务"));
	case ELDDrawerEntry::Backpack: return FText::FromString(TEXT("背包"));
	case ELDDrawerEntry::CraftBuild: return FText::FromString(TEXT("制作/建造"));
	case ELDDrawerEntry::Achievements: return FText::FromString(TEXT("成就"));
	case ELDDrawerEntry::Codex:    return FText::FromString(TEXT("图鉴"));
	case ELDDrawerEntry::Skills:   return FText::FromString(TEXT("技能"));
	case ELDDrawerEntry::Forecast: return FText::FromString(TEXT("预报"));
	case ELDDrawerEntry::Camp:     return FText::FromString(TEXT("营地"));
	case ELDDrawerEntry::Pause:    return FText::FromString(TEXT("暂停"));
	}
	return FText::GetEmpty();
}

void ULDSideDrawerWidget::NativeConstruct()
{
	Super::NativeConstruct();
	// 根不吃触摸，只有标签与面板内按钮吃：收起时摇杆区完全不受影响。
	SetVisibility(ESlateVisibility::SelfHitTestInvisible);
	BuildFallbackIfNeeded();
	BuildEntries();
	if (ToggleButton)
	{
		ToggleButton->OnClicked.AddUniqueDynamic(this, &ULDSideDrawerWidget::HandleToggleClicked);
	}
	SetOpen(false);
}

void ULDSideDrawerWidget::BuildFallbackIfNeeded()
{
	if (ToggleButton && PanelBorder && EntryBox) return;
	if (!WidgetTree) return;

	// C++ 兜底布局（控件总尺寸由 HUD 按 LDUILayout 给：384×640）：
	// 左侧 84 宽标签竖条 + 右侧面板（收起时 Collapsed）。
	UCanvasPanel* Root = WidgetTree->ConstructWidget<UCanvasPanel>(UCanvasPanel::StaticClass(), TEXT("DrawerRoot"));
	WidgetTree->RootWidget = Root;

	ToggleButton = WidgetTree->ConstructWidget<UButton>(UButton::StaticClass(), TEXT("ToggleButton"));
	ToggleButton->SetBackgroundColor(LDUIColors::PanelDarkStrong);
	UTextBlock* ToggleLabel = WidgetTree->ConstructWidget<UTextBlock>(UTextBlock::StaticClass(), TEXT("ToggleLabel"));
	ToggleLabel->SetText(FText::FromString(TEXT("菜单")));
	ToggleLabel->SetJustification(ETextJustify::Center);
	ToggleLabel->SetColorAndOpacity(FSlateColor(LDUIColors::PaperText));
	ToggleLabel->SetVisibility(ESlateVisibility::HitTestInvisible);
	ToggleButton->SetContent(ToggleLabel);
	if (UCanvasPanelSlot* S = Root->AddChildToCanvas(ToggleButton))
	{
		S->SetAnchors(FAnchors(0.f, 0.5f, 0.f, 0.5f));
		S->SetAlignment(FVector2D(0.f, 0.5f));
		S->SetPosition(FVector2D(0.f, 0.f));
		S->SetSize(FVector2D(84.f, 192.f));
	}

	PanelBorder = WidgetTree->ConstructWidget<UBorder>(UBorder::StaticClass(), TEXT("PanelBorder"));
	PanelBorder->SetBrushColor(LDUIColors::PanelDarkStrong);
	PanelBorder->SetPadding(FMargin(10.f));
	EntryBox = WidgetTree->ConstructWidget<UVerticalBox>(UVerticalBox::StaticClass(), TEXT("EntryBox"));
	// 条目滚动容器：条目增多、总高超过面板时盒内滑动（触摸拖动
	// 滚动、轻点仍触发按钮，同成就/背包列表口径），不压扁条高、
	// 不放大面板去挡战斗按钮/物品栏。
	EntryScroll = WidgetTree->ConstructWidget<UScrollBox>(UScrollBox::StaticClass(), TEXT("EntryScroll"));
	EntryScroll->AddChild(EntryBox.Get());
	PanelBorder->SetContent(EntryScroll.Get());
	if (UCanvasPanelSlot* S = Root->AddChildToCanvas(PanelBorder))
	{
		S->SetAnchors(FAnchors(0.f, 0.f, 1.f, 1.f));
		S->SetOffsets(FMargin(92.f, 0.f, 0.f, 0.f)); // 标签右侧展开
	}
}

void ULDSideDrawerWidget::BuildEntries()
{
	if (bEntriesBuilt || !EntryBox || !WidgetTree) return;
	bEntriesBuilt = true;

	const int32 Count = Entries.Num();
	if (Count <= 0) return;
	// 两列排布（条目少时单列）：行数减半、条高近翻倍；条高按
	// 参考可用高均分后钳 [MinEntryHeight, MaxEntryHeight]，均分
	// 跌破最小高时保持最小高、总高溢出由 EntryScroll 滚动。
	const int32 Columns = (Count > 4) ? 2 : 1;
	const int32 Rows = (Count + Columns - 1) / Columns;
	const float EntryHeight = FMath::Clamp(
		(ReferenceAvailableHeight - EntryGap * (Rows - 1)) / Rows,
		MinEntryHeight, MaxEntryHeight);

	// 行优先填充：EntryButtons 顺序与 Entries 一致、按钮名仍为
	// EntryButton_<序号>（HUD 补成就条目文案按名回查，勿改名）。
	for (int32 Row = 0; Row < Rows; ++Row)
	{
		UHorizontalBox* RowBox = WidgetTree->ConstructWidget<UHorizontalBox>(
			UHorizontalBox::StaticClass());
		for (int32 Col = 0; Col < Columns; ++Col)
		{
			const int32 i = Row * Columns + Col;
			if (i >= Count) break; // 奇数条目末行单条占满行宽
			UButton* Btn = WidgetTree->ConstructWidget<UButton>(
				UButton::StaticClass(), *FString::Printf(TEXT("EntryButton_%d"), i));
			Btn->SetBackgroundColor(LDUIColors::ButtonNormal);

			UTextBlock* Label = WidgetTree->ConstructWidget<UTextBlock>(UTextBlock::StaticClass());
			Label->SetText(EntryLabel(Entries[i]));
			Label->SetJustification(ETextJustify::Center);
			Label->SetColorAndOpacity(FSlateColor(LDUIColors::PaperText));
			// 两列后条宽约 132（标准档），「制作/建造」一类长标签
			// 允许换行两行显示，条高约 109 容得下，不截断不缩小命中区。
			Label->SetAutoWrapText(true);
			FSlateFontInfo Font = Label->GetFont();
			Font.Size = EntryLabelFontSize;
			Label->SetFont(Font);
			Label->SetVisibility(ESlateVisibility::HitTestInvisible);
			Btn->SetContent(Label);

			Btn->OnClicked.AddUniqueDynamic(this, &ULDSideDrawerWidget::HandleEntryClicked);
			// SizeBox 钉条高（自适应均分+钳制的结果），行内等宽 Fill。
			USizeBox* Size = WidgetTree->ConstructWidget<USizeBox>(USizeBox::StaticClass());
			Size->SetHeightOverride(EntryHeight);
			Size->SetContent(Btn);
			if (UHorizontalBoxSlot* S = RowBox->AddChildToHorizontalBox(Size))
			{
				S->SetSize(FSlateChildSize(ESlateSizeRule::Fill));
				S->SetPadding(FMargin(Col == 0 ? 0.f : EntryGap, 0.f, 0.f, 0.f));
			}
			EntryButtons.Add(Btn);
		}
		if (UVerticalBoxSlot* S = EntryBox->AddChildToVerticalBox(RowBox))
		{
			S->SetSize(FSlateChildSize(ESlateSizeRule::Automatic));
			S->SetPadding(FMargin(0.f, Row == 0 ? 0.f : EntryGap, 0.f, 0.f));
		}
	}
}

void ULDSideDrawerWidget::SetOpen(bool bInOpen)
{
	const bool bChanged = (bOpen != bInOpen);
	bOpen = bInOpen;
	if (PanelBorder)
	{
		PanelBorder->SetVisibility(bOpen ? ESlateVisibility::Visible
										 : ESlateVisibility::Collapsed);
	}
	if (bChanged)
	{
		OnDrawerToggled.Broadcast(bOpen);
	}
}

void ULDSideDrawerWidget::HandleToggleClicked()
{
	if (ULDAudioManager* Audio = ULDAudioManager::Get(this))
	{
		Audio->PlayUIClick();
	}
	ToggleOpen();
}

void ULDSideDrawerWidget::HandleEntryClicked()
{
	// 找出当前被按下的条目按钮（UButton::IsPressed）。
	for (int32 i = 0; i < EntryButtons.Num() && i < Entries.Num(); ++i)
	{
		if (EntryButtons[i] && EntryButtons[i]->IsPressed())
		{
			const ELDDrawerEntry Entry = Entries[i];
			if (ULDAudioManager* Audio = ULDAudioManager::Get(this))
			{
				Audio->PlayUIClick();
			}
			if (bAutoCollapseOnEntry)
			{
				SetOpen(false);
			}
			OnEntryClicked.Broadcast(Entry);
			return;
		}
	}
}

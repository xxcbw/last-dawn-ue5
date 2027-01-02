#include "UI/LDSeedPickerWidget.h"
#include "Audio/LDAudioManager.h"
#include "Styling/SlateColor.h"
#include "Styling/SlateTypes.h" // FSlateFontInfo（字号）
#include "Systems/LDItemTypes.h"
#include "UI/LDUICommon.h"
#include "Blueprint/WidgetTree.h"
#include "Components/Border.h"
#include "Components/Button.h"
#include "Components/CanvasPanel.h"
#include "Components/CanvasPanelSlot.h"
#include "Components/ScrollBox.h"
#include "Components/SizeBox.h"
#include "Components/TextBlock.h"
#include "Components/VerticalBox.h"
#include "Components/VerticalBoxSlot.h"

namespace
{
// 尺寸（设计单位，横屏手指口径；布局避让见头文件类注释）：
// 面板宽 780 居中，右缘距屏右远超战斗簇宽 624；纵向偏移
// -150 使面板底缘在 2 选项时约落屏高中部偏下，离底部中央
// 物品栏（高约 156）留足间隔；选项再多面板高封顶 820 并
// 滚动，底缘仍不压物品栏（1280 设计高下底缘约 900）。
constexpr float PanelWidth = 780.f;
constexpr float PanelMaxHeight = 820.f;
constexpr float PanelCenterOffsetY = -150.f;
constexpr float OptionButtonHeight = 112.f;
constexpr float CancelButtonHeight = 100.f;
constexpr float RowGap = 12.f;
constexpr float PanelPaddingX = 28.f;
constexpr float PanelPaddingY = 24.f;
constexpr float TitleHeight = 60.f;

void SetFontSize(UTextBlock* Label, float Size)
{
	if (!Label) return;
	FSlateFontInfo Font = Label->Font;
	Font.Size = Size;
	Label->SetFont(Font);
}

UTextBlock* MakeLabel(UWidgetTree* Tree, const FString& Text,
	const FLinearColor& Color, float FontSize)
{
	UTextBlock* Label = Tree->ConstructWidget<UTextBlock>(
		UTextBlock::StaticClass());
	Label->SetText(FText::FromString(Text));
	Label->SetJustification(ETextJustify::Center);
	Label->SetColorAndOpacity(FSlateColor(Color));
	SetFontSize(Label, FontSize);
	Label->SetVisibility(ESlateVisibility::HitTestInvisible);
	return Label;
}

// 定高包裹（同 LDFastTravelWidget WrapSize 口径）：按钮行高
// 不随内容浮动，触屏命中区恒定。
USizeBox* WrapHeight(UWidgetTree* Tree, UWidget* Child, float Height)
{
	USizeBox* Size = Tree->ConstructWidget<USizeBox>(USizeBox::StaticClass());
	Size->SetHeightOverride(Height);
	Size->SetContent(Child);
	return Size;
}

// 选项显示名：集成方填了用填的；留空查物品表（内置默认表，
// 与背包格同源），再查不到回退 Id 文本，绝不显示空名。
FString ResolveDisplayName(const FLDSeedPickerOption& Option)
{
	if (!Option.DisplayName.IsEmpty())
	{
		return Option.DisplayName.ToString();
	}
	if (const FLDItemDef* Def = LDItems::FindDef(Option.SeedItemId, nullptr))
	{
		if (!Def->DisplayName.IsEmpty())
		{
			return Def->DisplayName.ToString();
		}
	}
	return Option.SeedItemId.ToString();
}
} // namespace

void ULDSeedPickerWidget::NativeConstruct()
{
	Super::NativeConstruct();
	BuildLayoutIfNeeded();
	if (bIsOpen)
	{
		// ShowPicker 在构造前调过：补建选项行并保持显示
		RebuildOptionButtons();
	}
	SetVisibility(bIsOpen ? ESlateVisibility::Visible
		: ESlateVisibility::Collapsed);
}

bool ULDSeedPickerWidget::ShowPicker(
	const TArray<FLDSeedPickerOption>& Options)
{
	// 过滤无效/重复条目（口径见头文件）：无有效选项不显示、
	// 不广播，集成方按 0 种分支发 Toast。
	TArray<FLDSeedPickerOption> Filtered;
	for (const FLDSeedPickerOption& Option : Options)
	{
		if (Option.SeedItemId.IsNone() || Option.Count <= 0) continue;
		const bool bDuplicate = Filtered.ContainsByPredicate(
			[&Option](const FLDSeedPickerOption& Kept)
			{
				return Kept.SeedItemId == Option.SeedItemId;
			});
		if (!bDuplicate)
		{
			Filtered.Add(Option);
		}
	}
	if (Filtered.Num() == 0)
	{
		return false;
	}
	CurrentOptions = MoveTemp(Filtered);
	PendingPressedIndex = -1;
	bIsOpen = true;
	BuildLayoutIfNeeded();
	RebuildOptionButtons();
	SetVisibility(ESlateVisibility::Visible);
	return true;
}

void ULDSeedPickerWidget::ClosePicker()
{
	if (!bIsOpen) return;
	HidePanel(); // 静默关闭：不广播 OnCancelled、不扣种子
}

void ULDSeedPickerWidget::CancelPicker()
{
	if (!bIsOpen) return;
	HidePanel();
	if (ULDAudioManager* Audio = ULDAudioManager::Get(this))
	{
		Audio->PlayUIClick();
	}
	OnCancelled.Broadcast(); // 取消不扣种子，集成方无动作即可
}

FText ULDSeedPickerWidget::GetNoSeedToastText()
{
	// 沿既有 HandleCropPlantRequested 无种 Toast 逐字不变
	return FText::FromString(TEXT(
		"没有种子（游商/补给箱可得小麦种子，草药育种得作物种子）"));
}

void ULDSeedPickerWidget::HidePanel()
{
	bIsOpen = false;
	PendingPressedIndex = -1;
	SetVisibility(ESlateVisibility::Collapsed);
}

void ULDSeedPickerWidget::ChooseSeed(FName SeedItemId)
{
	if (!bIsOpen || SeedItemId.IsNone()) return;
	// 先关面板再广播：防连点重复广播，集成方在委托里扣种/
	// 播种/发 Toast 甚至再开面板都不与本面板状态打架。
	HidePanel();
	if (ULDAudioManager* Audio = ULDAudioManager::Get(this))
	{
		Audio->PlayUIConfirm();
	}
	OnSeedChosen.Broadcast(SeedItemId);
}

void ULDSeedPickerWidget::BuildLayoutIfNeeded()
{
	if (PanelBorder || !WidgetTree) return;

	// 根画布不吃触摸（SelfHitTestInvisible：自身透传、子级
	// 照常命中），只有面板本体与按钮拦截，面板外战斗钮/
	// 物品栏/视角区不受影响（见头文件布局避让）。
	UCanvasPanel* Root = WidgetTree->ConstructWidget<UCanvasPanel>(
		UCanvasPanel::StaticClass(), TEXT("SeedPickerRoot"));
	Root->SetVisibility(ESlateVisibility::SelfHitTestInvisible);
	WidgetTree->RootWidget = Root;

	PanelBorder = WidgetTree->ConstructWidget<UBorder>(
		UBorder::StaticClass(), TEXT("SeedPickerPanel"));
	PanelBorder->SetBrushColor(LDUIColors::PanelDarkStrong);
	PanelBorder->SetPadding(FMargin(PanelPaddingX, PanelPaddingY));
	if (UCanvasPanelSlot* S = Root->AddChildToCanvas(PanelBorder))
	{
		S->SetAnchors(FAnchors(0.5f, 0.5f, 0.5f, 0.5f));
		S->SetAlignment(FVector2D(0.5f, 0.5f));
		S->SetPosition(FVector2D(0.f, PanelCenterOffsetY));
		S->SetSize(FVector2D(PanelWidth, PanelMaxHeight));
	}

	UVerticalBox* Box = WidgetTree->ConstructWidget<UVerticalBox>(
		UVerticalBox::StaticClass(), TEXT("SeedPickerBox"));
	PanelBorder->SetContent(Box);

	if (UVerticalBoxSlot* S = Box->AddChildToVerticalBox(WrapHeight(
		WidgetTree, MakeLabel(WidgetTree, TEXT("选择要播种的种子"),
			LDUIColors::PaperText, 40.f), TitleHeight)))
	{
		S->SetPadding(FMargin(0.f, 0.f, 0.f, RowGap));
	}

	// 选项区滚动：种子种类以后变多也只在面板内滚，不撑高
	// 面板去压物品栏；当前 2 种时无滚动条干扰。
	OptionScroll = WidgetTree->ConstructWidget<UScrollBox>(
		UScrollBox::StaticClass(), TEXT("SeedOptionScroll"));
	OptionBox = WidgetTree->ConstructWidget<UVerticalBox>(
		UVerticalBox::StaticClass(), TEXT("SeedOptionBox"));
	OptionScroll->AddChild(OptionBox);
	if (UVerticalBoxSlot* S = Box->AddChildToVerticalBox(OptionScroll))
	{
		S->SetSize(FSlateChildSize(ESlateSizeRule::Fill));
		S->SetPadding(FMargin(0.f, 0.f, 0.f, RowGap));
	}

	CancelButton = WidgetTree->ConstructWidget<UButton>(
		UButton::StaticClass(), TEXT("SeedPickerCancelButton"));
	CancelButton->SetBackgroundColor(LDUIColors::ButtonNormal);
	CancelButton->SetContent(MakeLabel(WidgetTree, TEXT("取消"),
		LDUIColors::MutedText, 36.f));
	CancelButton->OnClicked.AddUniqueDynamic(
		this, &ULDSeedPickerWidget::HandleCancelClicked);
	Box->AddChildToVerticalBox(
		WrapHeight(WidgetTree, CancelButton, CancelButtonHeight));
}

void ULDSeedPickerWidget::RebuildOptionButtons()
{
	if (!WidgetTree || !OptionBox) return;
	OptionBox->ClearChildren();
	OptionButtons.Reset();
	PendingPressedIndex = -1;

	for (int32 i = 0; i < CurrentOptions.Num(); ++i)
	{
		const FLDSeedPickerOption& Option = CurrentOptions[i];
		UButton* Btn = WidgetTree->ConstructWidget<UButton>(
			UButton::StaticClass(),
			FName(*FString::Printf(TEXT("SeedOptionButton_%d"), i)));
		Btn->SetBackgroundColor(LDUIColors::ButtonNormal);

		// 主行「种子名 ×数量」，DetailText 非空加第二行小字
		UVerticalBox* LabelBox = WidgetTree->ConstructWidget<UVerticalBox>(
			UVerticalBox::StaticClass());
		LabelBox->SetVisibility(ESlateVisibility::HitTestInvisible);
		LabelBox->AddChildToVerticalBox(MakeLabel(WidgetTree,
			FString::Printf(TEXT("%s ×%d"),
				*ResolveDisplayName(Option), Option.Count),
			LDUIColors::PaperText, 40.f));
		if (!Option.DetailText.IsEmpty())
		{
			LabelBox->AddChildToVerticalBox(MakeLabel(WidgetTree,
				Option.DetailText.ToString(),
				LDUIColors::MutedText, 28.f));
		}
		Btn->SetContent(LabelBox);
		Btn->OnPressed.AddUniqueDynamic(
			this, &ULDSeedPickerWidget::HandleOptionPressed);
		Btn->OnClicked.AddUniqueDynamic(
			this, &ULDSeedPickerWidget::HandleOptionClicked);
		OptionButtons.Add(Btn);

		if (UVerticalBoxSlot* S = OptionBox->AddChildToVerticalBox(
			WrapHeight(WidgetTree, Btn, OptionButtonHeight)))
		{
			S->SetPadding(FMargin(0.f, i == 0 ? 0.f : RowGap, 0.f, 0.f));
		}
	}

	// 面板高随选项数自适应（封顶后选项区滚动）：标题 + 选项
	// 行 + 取消钮 + 内边距/行距，与 BuildLayoutIfNeeded 结构
	// 一一对应；宽度恒定不随内容跳动。
	if (PanelBorder)
	{
		if (UCanvasPanelSlot* S = Cast<UCanvasPanelSlot>(
			PanelBorder->Slot))
		{
			const float OptionsHeight = CurrentOptions.Num()
				* OptionButtonHeight
				+ FMath::Max(CurrentOptions.Num() - 1, 0) * RowGap;
			const float DesiredHeight = PanelPaddingY * 2.f
				+ TitleHeight + RowGap + OptionsHeight
				+ RowGap + CancelButtonHeight;
			S->SetSize(FVector2D(PanelWidth,
				FMath::Min(DesiredHeight, PanelMaxHeight)));
		}
	}
}

void ULDSeedPickerWidget::HandleOptionPressed()
{
	PendingPressedIndex = -1;
	for (int32 i = 0; i < OptionButtons.Num(); ++i)
	{
		if (OptionButtons[i] && OptionButtons[i]->IsPressed())
		{
			PendingPressedIndex = i;
			return;
		}
	}
}

void ULDSeedPickerWidget::HandleOptionClicked()
{
	const int32 Index = PendingPressedIndex;
	PendingPressedIndex = -1;
	if (!bIsOpen || !CurrentOptions.IsValidIndex(Index)) return;
	ChooseSeed(CurrentOptions[Index].SeedItemId);
}

void ULDSeedPickerWidget::HandleCancelClicked()
{
	CancelPicker();
}

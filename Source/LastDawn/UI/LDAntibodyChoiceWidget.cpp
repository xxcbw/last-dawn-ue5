#include "UI/LDAntibodyChoiceWidget.h"
#include "Audio/LDAudioManager.h"
#include "Styling/SlateColor.h"
#include "Blueprint/WidgetTree.h"
#include "Components/Border.h"
#include "Components/Button.h"
#include "Components/CanvasPanel.h"
#include "Components/CanvasPanelSlot.h"
#include "Components/TextBlock.h"
#include "Components/VerticalBox.h"
#include "Components/VerticalBoxSlot.h"

namespace
{
	// 文案口径（Story.md §3.2 CH4 抉择）：只交代抉择本身，不剧透
	// 结局判定条件与血样补齐后路（§3.3/§4.4 一字不提）。
	UTextBlock* MakeLabel(UWidgetTree* Tree, const TCHAR* Text,
		const FLinearColor& Color)
	{
		UTextBlock* Label = Tree->ConstructWidget<UTextBlock>(
			UTextBlock::StaticClass());
		Label->SetText(FText::FromString(Text));
		Label->SetJustification(ETextJustify::Center);
		Label->SetColorAndOpacity(FSlateColor(Color));
		Label->SetVisibility(ESlateVisibility::HitTestInvisible);
		return Label;
	}

	UButton* MakeChoiceButton(UWidgetTree* Tree, const TCHAR* Name,
		const TCHAR* Title, const TCHAR* Desc)
	{
		UButton* Btn = Tree->ConstructWidget<UButton>(UButton::StaticClass(), Name);
		Btn->SetBackgroundColor(LDUIColors::ButtonNormal);
		UVerticalBox* Box = Tree->ConstructWidget<UVerticalBox>(
			UVerticalBox::StaticClass());
		Box->SetVisibility(ESlateVisibility::HitTestInvisible);
		Box->AddChildToVerticalBox(
			MakeLabel(Tree, Title, LDUIColors::PaperText));
		Box->AddChildToVerticalBox(
			MakeLabel(Tree, Desc, LDUIColors::MutedText));
		Btn->SetContent(Box);
		return Btn;
	}
}

void ULDAntibodyChoiceWidget::NativeConstruct()
{
	Super::NativeConstruct();
	BuildFallbackIfNeeded();
	BindButtons();
	// 默认隐藏（冷库触发点调 Show 才出现）；Show 若已在构造前调过则保持显示
	SetVisibility(bIsShown ? ESlateVisibility::Visible : ESlateVisibility::Collapsed);
}

void ULDAntibodyChoiceWidget::BindStoryComponent(ULDStoryComponent* InStoryComponent)
{
	BoundStoryComponent = InStoryComponent;
	SyncChosenFromStory();
}

void ULDAntibodyChoiceWidget::Show()
{
	SyncChosenFromStory(); // 读档恢复的已选状态不重开抉择
	bIsShown = true;
	BuildFallbackIfNeeded();
	BindButtons();
	SetVisibility(ESlateVisibility::Visible);
}

void ULDAntibodyChoiceWidget::Hide()
{
	bIsShown = false;
	SetVisibility(ESlateVisibility::Collapsed);
}

void ULDAntibodyChoiceWidget::SyncChosenFromStory()
{
	if (BoundStoryComponent
		&& BoundStoryComponent->GetAntibodyChoice() != ELDAntibodyChoice::None)
	{
		bHasChosen = true;
	}
}

void ULDAntibodyChoiceWidget::BuildFallbackIfNeeded()
{
	if (TakeSampleButton && DestroyStrainButton) return; // WBP 已绑
	if (!WidgetTree) return;

	// C++ 兜底布局：全屏根 + 居中面板（横屏手机，面板不铺满、四周留画面）。
	UCanvasPanel* Root = WidgetTree->ConstructWidget<UCanvasPanel>(
		UCanvasPanel::StaticClass(), TEXT("AntibodyChoiceRoot"));
	WidgetTree->RootWidget = Root;

	PanelBorder = WidgetTree->ConstructWidget<UBorder>(
		UBorder::StaticClass(), TEXT("PanelBorder"));
	PanelBorder->SetBrushColor(LDUIColors::PanelDarkStrong);
	PanelBorder->SetPadding(FMargin(28.f, 22.f));
	if (UCanvasPanelSlot* S = Root->AddChildToCanvas(PanelBorder))
	{
		S->SetAnchors(FAnchors(0.5f, 0.5f, 0.5f, 0.5f));
		S->SetAlignment(FVector2D(0.5f, 0.5f));
		S->SetPosition(FVector2D(0.f, 0.f));
		S->SetSize(FVector2D(920.f, 520.f));
	}

	UVerticalBox* Box = WidgetTree->ConstructWidget<UVerticalBox>(
		UVerticalBox::StaticClass(), TEXT("ChoiceBox"));
	PanelBorder->SetContent(Box);

	Box->AddChildToVerticalBox(MakeLabel(WidgetTree,
		TEXT("静默病房"), LDUIColors::PaperText));
	if (UVerticalBoxSlot* S = Box->AddChildToVerticalBox(MakeLabel(
		WidgetTree,
		TEXT("地下冷库还封着一份完整的抗体样本，旁边就是孢子原株。二者只能留其一。"),
		LDUIColors::MutedText)))
	{
		S->SetPadding(FMargin(0.f, 6.f, 0.f, 18.f));
	}

	TakeSampleButton = MakeChoiceButton(WidgetTree, TEXT("TakeSampleButton"),
		TEXT("带走抗体样本"), TEXT("把样本带回营地。原株留在冷库里。"));
	DestroyStrainButton = MakeChoiceButton(WidgetTree, TEXT("DestroyStrainButton"),
		TEXT("销毁孢子原株"), TEXT("毁掉原株。样本也一并失去。"));

	TObjectPtr<UButton> Buttons[] = { TakeSampleButton, DestroyStrainButton };
	for (int32 i = 0; i < UE_ARRAY_COUNT(Buttons); ++i)
	{
		if (UVerticalBoxSlot* S = Box->AddChildToVerticalBox(Buttons[i]))
		{
			S->SetSize(FSlateChildSize(ESlateSizeRule::Fill));
			S->SetPadding(FMargin(0.f, i == 0 ? 0.f : 12.f, 0.f, 0.f));
		}
	}
}

void ULDAntibodyChoiceWidget::BindButtons()
{
	if (bButtonsBound) return;
	if (TakeSampleButton)
		TakeSampleButton->OnClicked.AddUniqueDynamic(
			this, &ULDAntibodyChoiceWidget::HandleTakeSampleClicked);
	if (DestroyStrainButton)
		DestroyStrainButton->OnClicked.AddUniqueDynamic(
			this, &ULDAntibodyChoiceWidget::HandleDestroyStrainClicked);
	bButtonsBound = TakeSampleButton != nullptr
		&& DestroyStrainButton != nullptr;
}

void ULDAntibodyChoiceWidget::Choose(ELDAntibodyChoice Choice)
{
	if (bHasChosen)
	{
		// 抉择不可逆，防连点/重复触发；重复点击明确无效，播错误音
		// （正常路径选完即 Hide，此分支主要兜 WBP 未及时隐藏的连点）。
		if (ULDAudioManager* Audio = ULDAudioManager::Get(this))
		{
			Audio->PlayUIError();
		}
		return;
	}
	bHasChosen = true;
	// 抗体抉择确认音：只在真正落定抉择时播一次（上方已挡连点）。
	if (ULDAudioManager* Audio = ULDAudioManager::Get(this))
	{
		Audio->PlayUIConfirm();
	}
	if (BoundStoryComponent)
	{
		// 写 antibody_choice 并联动 antibody_sample；组件侧同样
		// 不可逆兜底（已选返回 false，不覆盖）
		BoundStoryComponent->SetAntibodyChoice(Choice);
	}
	Hide();
	OnChoiceMade.Broadcast(Choice); // CH4 流程监听后继续主线
}

void ULDAntibodyChoiceWidget::HandleTakeSampleClicked()
{
	Choose(ELDAntibodyChoice::TakeSample);
}
void ULDAntibodyChoiceWidget::HandleDestroyStrainClicked()
{
	Choose(ELDAntibodyChoice::DestroyStrain);
}

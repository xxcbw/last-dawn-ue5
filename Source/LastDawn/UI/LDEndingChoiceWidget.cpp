#include "UI/LDEndingChoiceWidget.h"
#include "Audio/LDAudioManager.h"
#include "Styling/SlateColor.h"
#include "Blueprint/WidgetTree.h"
#include "Components/Border.h"
#include "Components/Button.h"
#include "Components/CanvasPanel.h"
#include "Components/CanvasPanelSlot.h"
#include "Components/PanelWidget.h"
#include "Components/TextBlock.h"
#include "Components/VerticalBox.h"
#include "Components/VerticalBoxSlot.h"

namespace
{
	// 文案口径（Story.md §3.1 CH6 / §3.3）：只交代抉择本身，不剧透
	// 结局判定条件（抗体样本/列车/防御/人口等门槛一字不提）。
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

void ULDEndingChoiceWidget::NativeConstruct()
{
	Super::NativeConstruct();
	BuildFallbackIfNeeded();
	BindButtons();
	// 默认隐藏（终局触发点调 Show 才出现）；Show 若已在构造前调过则保持显示
	SetVisibility(bIsShown ? ESlateVisibility::Visible : ESlateVisibility::Collapsed);
}

void ULDEndingChoiceWidget::BindStoryComponent(ULDStoryComponent* InStoryComponent)
{
	BoundStoryComponent = InStoryComponent;
}

void ULDEndingChoiceWidget::Show()
{
	bIsShown = true;
	BuildFallbackIfNeeded();
	BindButtons();
	SetVisibility(ESlateVisibility::Visible);
}

void ULDEndingChoiceWidget::NativeDestruct()
{
	CancelPendingCutscene(); // 别留没人接结算页的黑幕
	Super::NativeDestruct();
}

void ULDEndingChoiceWidget::Hide()
{
	// 过场播放中被外部 Hide（关卡切换/触发器收面板）：取消过场且
	// 不接结算页，并释放结算占用，之后可重新 ShowEndingResult。
	if (CutsceneWidget)
	{
		CancelPendingCutscene();
		bResultShown = false;
	}
	bIsShown = false;
	SetVisibility(ESlateVisibility::Collapsed);
}

void ULDEndingChoiceWidget::ResetChoice()
{
	CancelPendingCutscene();
	bHasChosen = false;
	bResultShown = false;
}

void ULDEndingChoiceWidget::CancelPendingCutscene()
{
	if (!CutsceneWidget) return;
	CutsceneWidget->OnCutsceneFinished.RemoveDynamic(
		this, &ULDEndingChoiceWidget::HandleCutsceneFinished);
	CutsceneWidget->CancelCutscene(); // 清定时器+自移除，不广播
	CutsceneWidget = nullptr;
}

void ULDEndingChoiceWidget::HandleCutsceneFinished(FName EndingId,
	ELDMotherChoice Choice, bool /*bSkipped*/)
{
	if (CutsceneWidget)
	{
		CutsceneWidget->OnCutsceneFinished.RemoveDynamic(
			this, &ULDEndingChoiceWidget::HandleCutsceneFinished);
		CutsceneWidget = nullptr; // 过场已自移除
	}
	ShowEndingResultPanel(EndingId, Choice); // 播完/跳过接原结算页
}

void ULDEndingChoiceWidget::BuildFallbackIfNeeded()
{
	if (DestroyButton && SealButton && LeaveButton) return; // WBP 已绑
	if (!WidgetTree) return;

	// C++ 兜底布局：全屏根 + 居中面板（横屏手机，面板不铺满、四周留画面）。
	UCanvasPanel* Root = WidgetTree->ConstructWidget<UCanvasPanel>(
		UCanvasPanel::StaticClass(), TEXT("EndingChoiceRoot"));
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
		S->SetSize(FVector2D(920.f, 600.f));
	}

	UVerticalBox* Box = WidgetTree->ConstructWidget<UVerticalBox>(
		UVerticalBox::StaticClass(), TEXT("ChoiceBox"));
	PanelBorder->SetContent(Box);

	Box->AddChildToVerticalBox(MakeLabel(WidgetTree,
		TEXT("最后曙光"), LDUIColors::PaperText));
	if (UVerticalBoxSlot* S = Box->AddChildToVerticalBox(MakeLabel(
		WidgetTree,
		TEXT("母体就在观测站深处。营地的人还在等你——这一步，没有回头路。"),
		LDUIColors::MutedText)))
	{
		S->SetPadding(FMargin(0.f, 6.f, 0.f, 18.f));
	}

	DestroyButton = MakeChoiceButton(WidgetTree, TEXT("DestroyButton"),
		TEXT("摧毁母体"), TEXT("与母体决一死战。尘幕的源头，或许能就此断绝。"));
	SealButton = MakeChoiceButton(WidgetTree, TEXT("SealButton"),
		TEXT("封印母体"), TEXT("把母体封回深处，守住营地，继续守下去。"));
	LeaveButton = MakeChoiceButton(WidgetTree, TEXT("LeaveButton"),
		TEXT("放弃营地撤离"), TEXT("放弃晨光营地，带上能带走的人，离开这里。"));

	TObjectPtr<UButton> Buttons[] = { DestroyButton, SealButton, LeaveButton };
	for (int32 i = 0; i < UE_ARRAY_COUNT(Buttons); ++i)
	{
		if (UVerticalBoxSlot* S = Box->AddChildToVerticalBox(Buttons[i]))
		{
			S->SetSize(FSlateChildSize(ESlateSizeRule::Fill));
			S->SetPadding(FMargin(0.f, i == 0 ? 0.f : 12.f, 0.f, 0.f));
		}
	}
}

void ULDEndingChoiceWidget::BindButtons()
{
	if (bButtonsBound) return;
	if (DestroyButton)
		DestroyButton->OnClicked.AddUniqueDynamic(
			this, &ULDEndingChoiceWidget::HandleDestroyClicked);
	if (SealButton)
		SealButton->OnClicked.AddUniqueDynamic(
			this, &ULDEndingChoiceWidget::HandleSealClicked);
	if (LeaveButton)
		LeaveButton->OnClicked.AddUniqueDynamic(
			this, &ULDEndingChoiceWidget::HandleLeaveClicked);
	bButtonsBound = DestroyButton != nullptr && SealButton != nullptr
		&& LeaveButton != nullptr;
}

void ULDEndingChoiceWidget::Choose(ELDMotherChoice Choice)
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
	// 终局抉择确认音：只在真正落定抉择时播一次（上方已挡连点）。
	if (ULDAudioManager* Audio = ULDAudioManager::Get(this))
	{
		Audio->PlayUIConfirm();
	}
	if (BoundStoryComponent)
	{
		BoundStoryComponent->SetMotherChoice(Choice); // 写 mother_choice
	}
	Hide();
	OnChoiceMade.Broadcast(Choice); // 终局流程监听后调 ResolveFinaleEnding
}

void ULDEndingChoiceWidget::ShowEndingResult(FName EndingId, ELDMotherChoice Choice)
{
	if (bResultShown) return; // 防重复弹过场/结算页（过场期间也占位）
	bResultShown = true;

	// 先播轻量字幕过场，播完经 HandleCutsceneFinished 切结算页；
	// 过场起不来（暂停/死亡界面中、创建失败、开关关闭）直接结算兜底。
	if (bPlayCutsceneBeforeResult)
	{
		const TSubclassOf<ULDEndingCutsceneWidget> WidgetClass =
			EndingCutsceneWidgetClass
			? EndingCutsceneWidgetClass
			: TSubclassOf<ULDEndingCutsceneWidget>(
				ULDEndingCutsceneWidget::StaticClass());
		// CreateWidget 无 UObject* 重载，保留具体类型（同 TouchHUD 口径）
		CutsceneWidget = GetOwningPlayer()
			? CreateWidget<ULDEndingCutsceneWidget>(GetOwningPlayer(), WidgetClass)
			: CreateWidget<ULDEndingCutsceneWidget>(GetWorld(), WidgetClass);
		if (CutsceneWidget)
		{
			CutsceneWidget->OnCutsceneFinished.AddUniqueDynamic(
				this, &ULDEndingChoiceWidget::HandleCutsceneFinished);
			CutsceneWidget->AddToViewport(30); // 压在抉择面板（ZOrder 20）之上
			if (CutsceneWidget->PlayCutscene(EndingId, Choice))
			{
				// 过场期间本控件隐藏，播完切结算页再显示
				bIsShown = false;
				SetVisibility(ESlateVisibility::Collapsed);
				return;
			}
			CancelPendingCutscene(); // 未播成：收掉黑幕，走结算兜底
		}
	}
	ShowEndingResultPanel(EndingId, Choice);
}

void ULDEndingChoiceWidget::ShowEndingResultPanel(FName EndingId, ELDMotherChoice Choice)
{
	BuildFallbackIfNeeded();
	BuildResultPanelIfNeeded();
	if (!ResultBorder) return; // 控件树不可用：判定/存档已完成，只缺展示

	// 结局标题优先取剧情表定义（与判定同源），无表/未绑按 Id 兜底
	FText Title;
	if (BoundStoryComponent)
	{
		if (const FLDEndingDef* Def = BoundStoryComponent->FindEnding(EndingId))
		{
			Title = Def->Title;
		}
	}
	if (Title.IsEmpty())
	{
		Title = FText::FromString(
			EndingId == TEXT("ENDING_C") ? TEXT("光传出去了") :
			EndingId == TEXT("ENDING_B") ? TEXT("光守住了") : TEXT("光熄了"));
	}
	// 一句收束（B 有封印/撤离/带伤三种来路，按抉择区分文案）
	const TCHAR* Body =
		EndingId == TEXT("ENDING_C")
			? TEXT("信号越过尘幕，传向远方。长夜里，终于有人听见了这里。")
		: EndingId == TEXT("ENDING_B") && Choice == ELDMotherChoice::Leave
			? TEXT("列车带走了活下来的人。营地的光留在身后，尘幕未散。")
		: EndingId == TEXT("ENDING_B") && Choice == ELDMotherChoice::Destroy
			? TEXT("母体死了，营地也伤痕累累。光没有传出去，但人还在。")
		: EndingId == TEXT("ENDING_B")
			? TEXT("母体沉回深处。篝火还在，日子还要一天天守下去。")
			: TEXT("尘幕合拢。营地的火，熄在了长夜里。");
	if (ResultTitleLabel) ResultTitleLabel->SetText(Title);
	if (ResultBodyLabel)
	{
		ResultBodyLabel->SetText(FText::FromString(FString::Printf(
			TEXT("%s\n\n结局已记录进存档。"), Body)));
	}
	if (PanelBorder) PanelBorder->SetVisibility(ESlateVisibility::Collapsed);
	// WBP 布局三按钮未必在 PanelBorder 内，一并收起防结算页下还能点
	if (DestroyButton) DestroyButton->SetVisibility(ESlateVisibility::Collapsed);
	if (SealButton) SealButton->SetVisibility(ESlateVisibility::Collapsed);
	if (LeaveButton) LeaveButton->SetVisibility(ESlateVisibility::Collapsed);
	ResultBorder->SetVisibility(ESlateVisibility::Visible);
	bIsShown = true;
	SetVisibility(ESlateVisibility::Visible);
}

void ULDEndingChoiceWidget::BuildResultPanelIfNeeded()
{
	if (ResultBorder || !WidgetTree) return;
	UPanelWidget* Root = Cast<UPanelWidget>(WidgetTree->RootWidget);
	if (!Root) return; // WBP 根不是面板容器时无法叠加结算页，判定不受影响

	ResultBorder = WidgetTree->ConstructWidget<UBorder>(
		UBorder::StaticClass(), TEXT("EndingResultBorder"));
	ResultBorder->SetBrushColor(LDUIColors::PanelDarkStrong);
	ResultBorder->SetPadding(FMargin(28.f, 22.f));
	ResultBorder->SetVisibility(ESlateVisibility::Collapsed);
	if (UCanvasPanel* Canvas = Cast<UCanvasPanel>(Root))
	{
		if (UCanvasPanelSlot* S = Canvas->AddChildToCanvas(ResultBorder))
		{
			S->SetAnchors(FAnchors(0.5f, 0.5f, 0.5f, 0.5f));
			S->SetAlignment(FVector2D(0.5f, 0.5f));
			S->SetPosition(FVector2D(0.f, 0.f));
			S->SetSize(FVector2D(920.f, 460.f));
		}
	}
	else
	{
		Root->AddChild(ResultBorder);
	}

	UVerticalBox* Box = WidgetTree->ConstructWidget<UVerticalBox>(
		UVerticalBox::StaticClass(), TEXT("EndingResultBox"));
	ResultBorder->SetContent(Box);
	ResultTitleLabel = MakeLabel(WidgetTree, TEXT(""), LDUIColors::PaperText);
	Box->AddChildToVerticalBox(ResultTitleLabel);
	ResultBodyLabel = MakeLabel(WidgetTree, TEXT(""), LDUIColors::MutedText);
	if (UVerticalBoxSlot* S = Box->AddChildToVerticalBox(ResultBodyLabel))
	{
		S->SetPadding(FMargin(0.f, 14.f, 0.f, 20.f));
	}
	ResultConfirmButton = MakeChoiceButton(WidgetTree,
		TEXT("EndingResultConfirmButton"), TEXT("继续"), TEXT("回到长夜之中"));
	ResultConfirmButton->OnClicked.AddUniqueDynamic(
		this, &ULDEndingChoiceWidget::HandleResultConfirmClicked);
	if (UVerticalBoxSlot* S = Box->AddChildToVerticalBox(ResultConfirmButton))
	{
		S->SetSize(FSlateChildSize(ESlateSizeRule::Fill));
	}
}

void ULDEndingChoiceWidget::HandleResultConfirmClicked()
{
	if (!bResultShown) return;
	bResultShown = false;
	Hide();
	OnEndingResultConfirmed.Broadcast(); // 终局流程监听后移除控件
}

void ULDEndingChoiceWidget::HandleDestroyClicked() { Choose(ELDMotherChoice::Destroy); }
void ULDEndingChoiceWidget::HandleSealClicked()    { Choose(ELDMotherChoice::Seal); }
void ULDEndingChoiceWidget::HandleLeaveClicked()   { Choose(ELDMotherChoice::Leave); }

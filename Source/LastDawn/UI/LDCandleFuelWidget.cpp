#include "UI/LDCandleFuelWidget.h"
#include "Styling/SlateColor.h"
#include "Styling/SlateTypes.h" // FSlateFontInfo（字号）
#include "Blueprint/WidgetTree.h"
#include "Components/Border.h"
#include "Components/Button.h"
#include "Components/CanvasPanel.h"
#include "Components/CanvasPanelSlot.h"
#include "Components/HorizontalBox.h"
#include "Components/HorizontalBoxSlot.h"
#include "Components/SizeBox.h"
#include "Components/TextBlock.h"
#include "Components/VerticalBox.h"
#include "Components/VerticalBoxSlot.h"

namespace
{
// 面板尺寸（设计单位 2772x1280 横屏；落位理由见头文件注释：
// 锚 0.5,0.41 不压底中物品栏与右下战斗常驻簇）。
constexpr float PanelWidth = 1000.f;
constexpr float PanelHeight = 720.f; // 含取料行后加高，下缘仍不压物品栏
constexpr float AddButtonHeight = 140.f;    // 加料大钮，触屏好点
constexpr float RetrieveButtonHeight = 120.f; // 取料钮行
constexpr float ActionButtonHeight = 112.f; // 点燃/熄灭 + 关闭行

void SetFontSize(UTextBlock* Label, float Size)
{
	if (!Label) return;
	FSlateFontInfo Font = Label->Font;
	Font.Size = Size;
	Label->SetFont(Font);
}

UTextBlock* MakeLabel(UWidgetTree* Tree, const FName& Name,
	const TCHAR* Text, const FLinearColor& Color, float FontSize,
	ETextJustify::Type Justify = ETextJustify::Center)
{
	UTextBlock* Label = Name.IsNone()
		? Tree->ConstructWidget<UTextBlock>(UTextBlock::StaticClass())
		: Tree->ConstructWidget<UTextBlock>(
			UTextBlock::StaticClass(), Name);
	Label->SetText(FText::FromString(Text));
	Label->SetJustification(Justify);
	Label->SetColorAndOpacity(FSlateColor(Color));
	SetFontSize(Label, FontSize);
	Label->SetAutoWrapText(true);
	Label->SetVisibility(ESlateVisibility::HitTestInvisible);
	return Label;
}

// 大按钮：标题一行 + 说明小字一行（说明随快照刷新，标签
// 经 OutLabel 回给面板持有；OutTitle 非空时标题标签也回传
// 供动态改文案。两行都 HitTestInvisible 不抢点击）。
UButton* MakeBigButton(UWidgetTree* Tree, const FName& Name,
	const TCHAR* Title, TObjectPtr<UTextBlock>* OutLabel,
	TObjectPtr<UTextBlock>* OutTitle = nullptr)
{
	UButton* Btn = Tree->ConstructWidget<UButton>(UButton::StaticClass(), Name);
	Btn->SetBackgroundColor(LDUIColors::ButtonNormal);
	UVerticalBox* Box = Tree->ConstructWidget<UVerticalBox>(
		UVerticalBox::StaticClass());
	Box->SetVisibility(ESlateVisibility::HitTestInvisible);
	UTextBlock* TitleLabel = MakeLabel(Tree, NAME_None, Title,
		LDUIColors::PaperText, 42.f);
	Box->AddChildToVerticalBox(TitleLabel);
	if (OutTitle) *OutTitle = TitleLabel;
	UTextBlock* Sub = MakeLabel(Tree, NAME_None, TEXT(""),
		LDUIColors::MutedText, 30.f);
	Box->AddChildToVerticalBox(Sub);
	Btn->SetContent(Box);
	if (OutLabel) *OutLabel = Sub;
	return Btn;
}

USizeBox* WrapHeight(UWidgetTree* Tree, UWidget* Inner, float Height)
{
	USizeBox* Box = Tree->ConstructWidget<USizeBox>(USizeBox::StaticClass());
	Box->SetHeightOverride(Height);
	Box->SetContent(Inner);
	return Box;
}

// 时长口径：90 秒以上报约 X 分钟，以下报约 X 秒（当前份
// 快烧完时分钟取整会报 0 分钟误导）。
FString FormatDuration(float Seconds)
{
	const float Safe = FMath::Max(Seconds, 0.f);
	if (Safe >= 90.f)
	{
		return FString::Printf(TEXT("约 %d 分钟"),
			FMath::RoundToInt(Safe / 60.f));
	}
	return FString::Printf(TEXT("约 %d 秒"), FMath::RoundToInt(Safe));
}

const TCHAR* FuelTypeName(ELDCandleFuelType Type)
{
	return Type == ELDCandleFuelType::CookingOil
		? TEXT("食用油") : TEXT("蜂蜡");
}
} // namespace

void ULDCandleFuelWidget::NativeConstruct()
{
	Super::NativeConstruct();
	BuildFallbackIfNeeded();
	BindButtons();
	ApplySnapshotToUI();
	// 默认隐藏（集成方 ShowPanel 才出现）；ShowPanel 若已在
	// 构造前调过则保持显示。显示时根 SelfHitTestInvisible：
	// 面板吃触摸、空白穿透到摇杆/视角/战斗钮，不暂停游戏。
	SetVisibility(bIsShown
		? ESlateVisibility::SelfHitTestInvisible
		: ESlateVisibility::Collapsed);
}

void ULDCandleFuelWidget::ShowPanel(const FLDCandleFuelSnapshot& Snapshot,
	int32 WaxInBag, int32 OilInBag)
{
	bIsShown = true;
	BuildFallbackIfNeeded();
	BindButtons();
	SetFeedbackText(FText::GetEmpty()); // 新会话不清旧结果文案会误导
	Refresh(Snapshot, WaxInBag, OilInBag);
	SetVisibility(ESlateVisibility::SelfHitTestInvisible);
}

void ULDCandleFuelWidget::Refresh(const FLDCandleFuelSnapshot& Snapshot,
	int32 WaxInBag, int32 OilInBag)
{
	LastSnapshot = Snapshot;
	LastWaxInBag = FMath::Max(WaxInBag, 0);
	LastOilInBag = FMath::Max(OilInBag, 0);
	BuildFallbackIfNeeded();
	BindButtons();
	ApplySnapshotToUI();
}

void ULDCandleFuelWidget::HidePanel()
{
	bIsShown = false;
	SetVisibility(ESlateVisibility::Collapsed);
}

void ULDCandleFuelWidget::SetFeedbackText(const FText& Text)
{
	BuildFallbackIfNeeded();
	if (FeedbackText) FeedbackText->SetText(Text);
}

void ULDCandleFuelWidget::BuildFallbackIfNeeded()
{
	if (PanelBorder && AddWaxButton && AddOilButton
		&& RetrieveWaxButton && RetrieveOilButton
		&& ToggleLitButton && CloseButton)
	{
		return; // WBP 已绑（含取料钮；旧 WBP 缺取料钮走兜底）
	}
	if (!WidgetTree) return;

	UCanvasPanel* Root = WidgetTree->ConstructWidget<UCanvasPanel>(
		UCanvasPanel::StaticClass(), TEXT("CandleFuelRoot"));
	WidgetTree->RootWidget = Root;

	PanelBorder = WidgetTree->ConstructWidget<UBorder>(
		UBorder::StaticClass(), TEXT("PanelBorder"));
	PanelBorder->SetBrushColor(LDUIColors::PanelDarkStrong);
	PanelBorder->SetPadding(FMargin(28.f, 24.f));
	if (UCanvasPanelSlot* S = Root->AddChildToCanvas(PanelBorder))
	{
		S->SetAnchors(FAnchors(0.5f, 0.41f, 0.5f, 0.41f));
		S->SetAlignment(FVector2D(0.5f, 0.5f));
		S->SetPosition(FVector2D(0.f, 0.f));
		S->SetSize(FVector2D(PanelWidth, PanelHeight));
	}

	UVerticalBox* Box = WidgetTree->ConstructWidget<UVerticalBox>(
		UVerticalBox::StaticClass(), TEXT("CandleFuelBox"));
	PanelBorder->SetContent(Box);

	Box->AddChildToVerticalBox(MakeLabel(WidgetTree, NAME_None,
		TEXT("烛台燃料"), LDUIColors::PaperText, 46.f));
	StatusText = MakeLabel(WidgetTree, TEXT("StatusText"), TEXT(""),
		LDUIColors::PaperText, 36.f);
	if (UVerticalBoxSlot* S = Box->AddChildToVerticalBox(StatusText))
	{
		S->SetPadding(FMargin(0.f, 10.f, 0.f, 0.f));
	}
	DetailText = MakeLabel(WidgetTree, TEXT("DetailText"), TEXT(""),
		LDUIColors::MutedText, 32.f);
	if (UVerticalBoxSlot* S = Box->AddChildToVerticalBox(DetailText))
	{
		S->SetPadding(FMargin(0.f, 4.f, 0.f, 0.f));
	}
	// 反馈行固定占位（空文本也留高），出结果文案时面板不跳动
	FeedbackText = MakeLabel(WidgetTree, TEXT("FeedbackText"), TEXT(""),
		LDUIColors::RustAccent, 32.f);
	if (UVerticalBoxSlot* S = Box->AddChildToVerticalBox(
		WrapHeight(WidgetTree, FeedbackText, 44.f)))
	{
		S->SetPadding(FMargin(0.f, 6.f, 0.f, 10.f));
	}

	// 加料行：加蜂蜡 / 加食用油两大钮均分整行
	UHorizontalBox* AddRow = WidgetTree->ConstructWidget<UHorizontalBox>(
		UHorizontalBox::StaticClass(), TEXT("AddFuelRow"));
	AddWaxButton = MakeBigButton(WidgetTree, TEXT("AddWaxButton"),
		TEXT("加蜂蜡 x1"), &AddWaxLabel);
	AddOilButton = MakeBigButton(WidgetTree, TEXT("AddOilButton"),
		TEXT("加食用油 x1"), &AddOilLabel);
	if (UHorizontalBoxSlot* S = AddRow->AddChildToHorizontalBox(AddWaxButton))
	{
		S->SetSize(FSlateChildSize(ESlateSizeRule::Fill));
		S->SetPadding(FMargin(0.f, 0.f, 8.f, 0.f));
	}
	if (UHorizontalBoxSlot* S = AddRow->AddChildToHorizontalBox(AddOilButton))
	{
		S->SetSize(FSlateChildSize(ESlateSizeRule::Fill));
		S->SetPadding(FMargin(8.f, 0.f, 0.f, 0.f));
	}
	Box->AddChildToVerticalBox(
		WrapHeight(WidgetTree, AddRow, AddButtonHeight));

	// 取料行：取回蜂蜡 / 取回食用油（每点取 1 整份回背包；
	// 无整份可取时置灰并在说明行明说原因，见 ApplySnapshotToUI）
	UHorizontalBox* RetrieveRow = WidgetTree->ConstructWidget<UHorizontalBox>(
		UHorizontalBox::StaticClass(), TEXT("RetrieveFuelRow"));
	RetrieveWaxButton = MakeBigButton(WidgetTree, TEXT("RetrieveWaxButton"),
		TEXT("取回蜂蜡 x1"), &RetrieveWaxLabel);
	RetrieveOilButton = MakeBigButton(WidgetTree, TEXT("RetrieveOilButton"),
		TEXT("取回食用油 x1"), &RetrieveOilLabel);
	if (UHorizontalBoxSlot* S = RetrieveRow->AddChildToHorizontalBox(RetrieveWaxButton))
	{
		S->SetSize(FSlateChildSize(ESlateSizeRule::Fill));
		S->SetPadding(FMargin(0.f, 0.f, 8.f, 0.f));
	}
	if (UHorizontalBoxSlot* S = RetrieveRow->AddChildToHorizontalBox(RetrieveOilButton))
	{
		S->SetSize(FSlateChildSize(ESlateSizeRule::Fill));
		S->SetPadding(FMargin(8.f, 0.f, 0.f, 0.f));
	}
	if (UVerticalBoxSlot* S = Box->AddChildToVerticalBox(
		WrapHeight(WidgetTree, RetrieveRow, RetrieveButtonHeight)))
	{
		S->SetPadding(FMargin(0.f, 12.f, 0.f, 0.f));
	}

	// 动作行：点燃/熄灭 + 关闭
	UHorizontalBox* ActionRow = WidgetTree->ConstructWidget<UHorizontalBox>(
		UHorizontalBox::StaticClass(), TEXT("ActionRow"));
	ToggleLitButton = MakeBigButton(WidgetTree, TEXT("ToggleLitButton"),
		TEXT("点燃烛台"), &ToggleLitLabel, &ToggleLitTitleLabel);
	CloseButton = MakeBigButton(WidgetTree, TEXT("CloseButton"),
		TEXT("关闭"), nullptr);
	if (UHorizontalBoxSlot* S = ActionRow->AddChildToHorizontalBox(ToggleLitButton))
	{
		S->SetSize(FSlateChildSize(ESlateSizeRule::Fill));
		S->SetPadding(FMargin(0.f, 0.f, 8.f, 0.f));
	}
	if (UHorizontalBoxSlot* S = ActionRow->AddChildToHorizontalBox(CloseButton))
	{
		S->SetSize(FSlateChildSize(ESlateSizeRule::Fill));
		S->SetPadding(FMargin(8.f, 0.f, 0.f, 0.f));
	}
	if (UVerticalBoxSlot* S = Box->AddChildToVerticalBox(
		WrapHeight(WidgetTree, ActionRow, ActionButtonHeight)))
	{
		S->SetPadding(FMargin(0.f, 16.f, 0.f, 0.f));
	}
}

void ULDCandleFuelWidget::BindButtons()
{
	if (bButtonsBound) return;
	if (AddWaxButton)
		AddWaxButton->OnClicked.AddUniqueDynamic(
			this, &ULDCandleFuelWidget::HandleAddWaxClicked);
	if (AddOilButton)
		AddOilButton->OnClicked.AddUniqueDynamic(
			this, &ULDCandleFuelWidget::HandleAddOilClicked);
	if (RetrieveWaxButton)
		RetrieveWaxButton->OnClicked.AddUniqueDynamic(
			this, &ULDCandleFuelWidget::HandleRetrieveWaxClicked);
	if (RetrieveOilButton)
		RetrieveOilButton->OnClicked.AddUniqueDynamic(
			this, &ULDCandleFuelWidget::HandleRetrieveOilClicked);
	if (ToggleLitButton)
		ToggleLitButton->OnClicked.AddUniqueDynamic(
			this, &ULDCandleFuelWidget::HandleToggleLitClicked);
	if (CloseButton)
		CloseButton->OnClicked.AddUniqueDynamic(
			this, &ULDCandleFuelWidget::HandleCloseClicked);
	bButtonsBound = AddWaxButton != nullptr && AddOilButton != nullptr
		&& RetrieveWaxButton != nullptr && RetrieveOilButton != nullptr
		&& ToggleLitButton != nullptr && CloseButton != nullptr;
}

void ULDCandleFuelWidget::ApplySnapshotToUI()
{
	const FLDCandleFuelSnapshot& S = LastSnapshot;
	const int32 Total = S.GetTotalFuelCount();
	const bool bFull = S.IsFull();

	if (StatusText)
	{
		FString Status;
		if (S.bBroken)
		{
			Status = TEXT("烛台破损（修理后才能点燃，可先加料）");
		}
		else if (S.bLit)
		{
			Status = FString::Printf(
				TEXT("燃烧中 · 烧%s（当前份还可燃%s）"),
				FuelTypeName(S.CurrentFuelType),
				*FormatDuration(S.CurrentUnitRemainingSeconds));
		}
		else if (Total > 0)
		{
			Status = FString::Printf(TEXT("未点燃 · 下一份烧%s"),
				FuelTypeName(S.CurrentFuelType));
		}
		else
		{
			Status = TEXT("未点燃 · 燃料仓是空的");
		}
		StatusText->SetText(FText::FromString(Status));
	}
	if (DetailText)
	{
		DetailText->SetText(FText::FromString(FString::Printf(
			TEXT("燃料仓 蜂蜡 x%d · 食用油 x%d（共 %d/%d 份，%s）· 全部还可燃%s"),
			S.WaxBlocks, S.OilPortions, Total,
			FMath::Max(S.CapacityBlocks, 1),
			bFull ? TEXT("已满") : *FString::Printf(
				TEXT("还可加 %d 份"), S.FreeCapacity),
			*FormatDuration(S.TotalBurnSecondsRemaining))));
	}

	// 满仓置灰（状态行已明说已满）；背包没料不置灰，点击
	// 广播后集成方 Toast 说明去哪弄料，钮面先标背包 x0。
	auto ApplyAddButton = [bFull](UButton* Btn, UTextBlock* SubLabel,
		int32 InBag, float BurnSeconds)
	{
		if (!Btn) return;
		Btn->SetIsEnabled(!bFull);
		Btn->SetBackgroundColor(bFull
			? LDUIColors::ButtonDisabled : LDUIColors::ButtonNormal);
		if (SubLabel)
		{
			SubLabel->SetText(FText::FromString(bFull
				? FString(TEXT("燃料仓已满"))
				: FString::Printf(TEXT("背包 x%d · 每份可燃%s"),
					InBag, *FormatDuration(BurnSeconds))));
			SubLabel->SetColorAndOpacity(FSlateColor(bFull
				? LDUIColors::MutedText : LDUIColors::PaperText));
		}
	};
	ApplyAddButton(AddWaxButton, AddWaxLabel, LastWaxInBag,
		S.BurnSecondsPerWaxBlock);
	ApplyAddButton(AddOilButton, AddOilLabel, LastOilInBag,
		S.BurnSecondsPerOilPortion);

	// 取料钮：有整份可取才可点；无料/只剩燃烧中或部分
	// 烧过的当前份时置灰，说明行明说原因（不靠点击试错，
	// 与满仓加料钮置灰同口径；背包满面板不知，由集成方
	// 点击后 Toast 说明且不扣仓）。
	auto ApplyRetrieveButton = [&S](UButton* Btn, UTextBlock* SubLabel,
		ELDCandleFuelType Type, int32 InStand, int32 Removable)
	{
		if (!Btn) return;
		const bool bCanRetrieve = Removable > 0;
		Btn->SetIsEnabled(bCanRetrieve);
		Btn->SetBackgroundColor(bCanRetrieve
			? LDUIColors::ButtonNormal : LDUIColors::ButtonDisabled);
		if (!SubLabel) return;
		FString Sub;
		if (bCanRetrieve)
		{
			Sub = FString::Printf(TEXT("仓内可取 x%d · 取回 1 份到背包"),
				Removable);
		}
		else if (InStand <= 0)
		{
			Sub = FString::Printf(TEXT("仓内没有%s"), FuelTypeName(Type));
		}
		else if (S.bCurrentUnitPartial)
		{
			// 只剩部分烧过的当前份：熄灭也取不回，明说不误导
			Sub = TEXT("当前份已烧过一部分，取不回");
		}
		else
		{
			// 只剩正在燃烧的整份当前份：先熄灭才可取
			Sub = TEXT("正在燃烧，先熄灭再取回");
		}
		SubLabel->SetText(FText::FromString(Sub));
		SubLabel->SetColorAndOpacity(FSlateColor(bCanRetrieve
			? LDUIColors::PaperText : LDUIColors::MutedText));
	};
	ApplyRetrieveButton(RetrieveWaxButton, RetrieveWaxLabel,
		ELDCandleFuelType::Beeswax, S.WaxBlocks, S.RemovableWaxBlocks);
	ApplyRetrieveButton(RetrieveOilButton, RetrieveOilLabel,
		ELDCandleFuelType::CookingOil, S.OilPortions,
		S.RemovableOilPortions);

	if (ToggleLitButton)
	{
		// 破损不能点、空仓未点燃无料可点：置灰并在钮面说明，
		// 修理/加料入口不被本钮冒充；已点燃恒可熄灭。
		const bool bCanToggle = S.bLit || (!S.bBroken && Total > 0);
		ToggleLitButton->SetIsEnabled(bCanToggle);
		ToggleLitButton->SetBackgroundColor(bCanToggle
			? LDUIColors::ButtonNormal : LDUIColors::ButtonDisabled);
		if (ToggleLitTitleLabel)
		{
			ToggleLitTitleLabel->SetText(FText::FromString(
				S.bLit ? TEXT("熄灭烛台") : TEXT("点燃烛台")));
		}
		if (ToggleLitLabel)
		{
			ToggleLitLabel->SetText(FText::FromString(S.bLit
				? TEXT("熄灭后保留当前份余量")
				: (S.bBroken ? TEXT("破损需修理")
					: (Total > 0 ? TEXT("点燃后开始燃烧")
						: TEXT("先加蜂蜡或食用油")))));
		}
	}
}

void ULDCandleFuelWidget::HandleAddWaxClicked()
{
	if (LastSnapshot.IsFull()) return; // 满仓钮已置灰，此为兜底不广播
	OnAddFuelRequested.Broadcast(ELDCandleFuelType::Beeswax);
}

void ULDCandleFuelWidget::HandleAddOilClicked()
{
	if (LastSnapshot.IsFull()) return;
	OnAddFuelRequested.Broadcast(ELDCandleFuelType::CookingOil);
}

void ULDCandleFuelWidget::HandleRetrieveWaxClicked()
{
	if (LastSnapshot.RemovableWaxBlocks <= 0) return; // 置灰兜底不广播
	OnRetrieveFuelRequested.Broadcast(ELDCandleFuelType::Beeswax);
}

void ULDCandleFuelWidget::HandleRetrieveOilClicked()
{
	if (LastSnapshot.RemovableOilPortions <= 0) return;
	OnRetrieveFuelRequested.Broadcast(ELDCandleFuelType::CookingOil);
}

void ULDCandleFuelWidget::HandleToggleLitClicked()
{
	// 置灰时 UButton 不发 OnClicked，此处再守一层防 WBP 误绑
	if (!LastSnapshot.bLit
		&& (LastSnapshot.bBroken || LastSnapshot.GetTotalFuelCount() <= 0))
	{
		return;
	}
	OnToggleLitRequested.Broadcast();
}

void ULDCandleFuelWidget::HandleCloseClicked()
{
	HidePanel();
	OnClosed.Broadcast(); // 集成方清当前烛台引用/收尾
}

#include "UI/LDHotbarSlotWidget.h"
#include "Audio/LDAudioManager.h"
#include "Styling/SlateColor.h"
#include "Styling/SlateTypes.h" // FSlateFontInfo（腐败小字字号）
#include "Blueprint/WidgetTree.h"
#include "Blueprint/DragDropOperation.h"
#include "Components/Border.h"
#include "Components/Button.h"
#include "Components/Image.h"
#include "Components/Overlay.h"
#include "Components/OverlaySlot.h"
#include "Components/TextBlock.h"
#include "InputCoreTypes.h"

void ULDHotbarSlotWidget::NativeConstruct()
{
	Super::NativeConstruct();

	if (!SlotButton && WidgetTree)
	{
		// C++ 兜底结构：Button(点选/拖拽) > Border(格底+边框) >
		// Overlay(CountText 右上数量角标 + FreshnessText 左下腐败
		// 小字，两者 HitTestInvisible 不挡点选/拖拽)
		SlotButton = WidgetTree->ConstructWidget<UButton>(UButton::StaticClass(), TEXT("SlotButton"));
		SlotButton->SetBackgroundColor(FLinearColor(0.f, 0.f, 0.f, 0.f));

		SlotBorder = WidgetTree->ConstructWidget<UBorder>(UBorder::StaticClass(), TEXT("SlotBorder"));
		SlotBorder->SetBrushColor(LDUIColors::PanelDark);
		SlotBorder->SetPadding(FMargin(4.f));

		UOverlay* Overlay = WidgetTree->ConstructWidget<UOverlay>(UOverlay::StaticClass(), TEXT("SlotOverlay"));

		CountText = WidgetTree->ConstructWidget<UTextBlock>(UTextBlock::StaticClass(), TEXT("CountText"));
		CountText->SetJustification(ETextJustify::Right);
		CountText->SetColorAndOpacity(FSlateColor(LDUIColors::PaperText));
		CountText->SetVisibility(ESlateVisibility::HitTestInvisible);
		if (UOverlaySlot* S = Overlay->AddChildToOverlay(CountText))
		{
			S->SetHorizontalAlignment(HAlign_Fill);
			S->SetVerticalAlignment(VAlign_Top);
		}

		FreshnessText = WidgetTree->ConstructWidget<UTextBlock>(UTextBlock::StaticClass(), TEXT("FreshnessText"));
		FreshnessText->SetJustification(ETextJustify::Left);
		// 格宽 116（窄屏 96）：20 号「不新鲜」三字约 60 宽放得下，
		// 不压右上数量角标。
		FSlateFontInfo FreshnessFont = FreshnessText->GetFont();
		FreshnessFont.Size = 20.f;
		FreshnessText->SetFont(FreshnessFont);
		FreshnessText->SetVisibility(ESlateVisibility::Collapsed);
		if (UOverlaySlot* S = Overlay->AddChildToOverlay(FreshnessText))
		{
			S->SetHorizontalAlignment(HAlign_Left);
			S->SetVerticalAlignment(VAlign_Bottom);
		}

		SlotBorder->SetContent(Overlay);
		SlotButton->SetContent(SlotBorder);
		WidgetTree->RootWidget = SlotButton;
	}

	if (SlotButton)
	{
		SlotButton->OnClicked.AddUniqueDynamic(this, &ULDHotbarSlotWidget::HandleClicked);
	}
	RefreshVisuals(true);
}

void ULDHotbarSlotWidget::InitSlot(int32 InIndex)
{
	SlotIndex = InIndex;
}

void ULDHotbarSlotWidget::SetSlotData(const FLDHotbarSlotData& InData, bool bForce)
{
	if (!bForce && bHasData && Data.Equals(InData))
	{
		return; // 脏刷新
	}
	Data = InData;
	bHasData = true;
	RefreshVisuals(bForce);
}

void ULDHotbarSlotWidget::SetSelected(bool bInSelected)
{
	if (bSelected == bInSelected) return;
	bSelected = bInSelected;
	RefreshVisuals(false);
}

void ULDHotbarSlotWidget::RefreshVisuals(bool /*bForce*/)
{
	if (SlotBorder)
	{
		// 选中：锈橙加亮底；未选：炭黑半透明。正式版 WBP 用脏污边框贴图
		// 区分选中框粗细/颜色，这里只保证无贴图时也一眼可辨。
		SlotBorder->SetBrushColor(bSelected
			? FLinearColor(LDUIColors::RustAccent.R, LDUIColors::RustAccent.G,
						   LDUIColors::RustAccent.B, 0.55f)
			: LDUIColors::PanelDark);
	}
	if (IconImage)
	{
		if (Data.Icon)
		{
			IconImage->SetBrushFromTexture(Data.Icon);
			IconImage->SetVisibility(ESlateVisibility::HitTestInvisible);
		}
		else
		{
			IconImage->SetVisibility(ESlateVisibility::Collapsed);
		}
	}
	if (CountText)
	{
		const bool bShowCount = !Data.IsEmpty() && Data.Count > 1;
		CountText->SetVisibility(bShowCount ? ESlateVisibility::HitTestInvisible
											: ESlateVisibility::Collapsed);
		if (bShowCount)
		{
			CountText->SetText(FText::AsNumber(Data.Count));
		}
	}
	if (NameText)
	{
		NameText->SetText(Data.DisplayName);
		NameText->SetColorAndOpacity(FSlateColor(LDUIColors::MutedText));
	}
	if (FreshnessText)
	{
		// 腐败小字：标签为空（新鲜/非易腐/无新鲜度数据）整行
		// 收起不标色；有标签才显示 HUD 填的文案与颜色。
		const bool bShowFreshness = !Data.IsEmpty() && !Data.FreshnessLabel.IsEmpty();
		FreshnessText->SetVisibility(bShowFreshness
			? ESlateVisibility::HitTestInvisible : ESlateVisibility::Collapsed);
		if (bShowFreshness)
		{
			FreshnessText->SetText(Data.FreshnessLabel);
			FreshnessText->SetColorAndOpacity(FSlateColor(Data.FreshnessColor));
		}
	}
}

void ULDHotbarSlotWidget::HandleClicked()
{
	// 物品栏格子点选音（拖拽交换不走此路、不播）：空格点选仍广播
	// 选中（切空手是合法选择），但播错误音而非点击音，让玩家听出
	// 这格没东西、别指望按使用键有效果；有物品才播点击音。
	if (ULDAudioManager* Audio = ULDAudioManager::Get(this))
	{
		if (Data.IsEmpty())
		{
			Audio->PlayUIError();
		}
		else
		{
			Audio->PlayUIClick();
		}
	}
	OnSlotClicked.Broadcast(SlotIndex);
}

void ULDHotbarSlotWidget::RequestDragFromLongPress()
{
	if (!Data.IsEmpty())
	{
		OnSlotDragStarted.Broadcast(SlotIndex);
	}
	else if (ULDAudioManager* Audio = ULDAudioManager::Get(this))
	{
		// 空格长按拖拽无物可拖：此前静默无反应像触摸没生效，
		// 播错误音明确这是无效操作。
		Audio->PlayUIError();
	}
}

FReply ULDHotbarSlotWidget::NativeOnMouseButtonDown(const FGeometry& InGeometry, const FPointerEvent& InMouseEvent)
{
	// 左键/触摸按下即登记拖拽检测；移动超阈值才真正起拖，
	// 单击仍走 SlotButton::OnClicked 点选。
	if (!Data.IsEmpty() && InMouseEvent.GetEffectingButton() == EKeys::LeftMouseButton)
	{
		return FReply::Handled().DetectDrag(TakeWidget(), EKeys::LeftMouseButton);
	}
	return Super::NativeOnMouseButtonDown(InGeometry, InMouseEvent);
}

void ULDHotbarSlotWidget::NativeOnDragDetected(const FGeometry& /*InGeometry*/,
	const FPointerEvent& /*InPointerEvent*/, UDragDropOperation*& OutOperation)
{
	OutOperation = NewObject<UDragDropOperation>(this);
	OutOperation->Payload = this; // 拖拽源格，OnDrop 时读其 SlotIndex
	OutOperation->DefaultDragVisual = this;
	OutOperation->Pivot = EDragPivot::CenterCenter;
	OnSlotDragStarted.Broadcast(SlotIndex);
}

bool ULDHotbarSlotWidget::NativeOnDrop(const FGeometry& /*InGeometry*/,
	const FDragDropEvent& /*InDragDropEvent*/, UDragDropOperation* InOperation)
{
	if (InOperation)
	{
		if (ULDHotbarSlotWidget* From = Cast<ULDHotbarSlotWidget>(InOperation->Payload))
		{
			if (From->GetSlotIndex() != SlotIndex && From->GetSlotIndex() >= 0)
			{
				OnSwapRequested.Broadcast(From->GetSlotIndex(), SlotIndex);
				return true;
			}
		}
	}
	// 无效落点（拖回原格/来源格下标无效/载荷不是快捷栏格）：
	// 交换没发生，播错误音；成功交换不播（与点选音分工，见上）。
	// 将来若有背包等其他拖拽载荷落到本格，须先在本函数处理，
	// 不要让合法拖放走到这里误报。
	if (ULDAudioManager* Audio = ULDAudioManager::Get(this))
	{
		Audio->PlayUIError();
	}
	return false;
}

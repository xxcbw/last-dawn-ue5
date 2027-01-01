#include "UI/LDHotbarWidget.h"
#include "UI/LDHotbarSlotWidget.h"
#include "Blueprint/WidgetTree.h"
#include "Components/HorizontalBox.h"
#include "Components/HorizontalBoxSlot.h"

void ULDHotbarWidget::NativeConstruct()
{
	Super::NativeConstruct();
	EnsureSlots();
	// 构造时只同步选中框视觉、不广播 OnSelectionChanged：广播会被
	// HUD 当成玩家点选调 Inventory.SelectHotbar，可能把读档/键鼠
	// 已选好的格冲回默认格。选中格真值由 HUD 事件回刷同步进来。
	for (int32 i = 0; i < Slots.Num(); ++i)
	{
		Slots[i]->SetSelected(i == SelectedIndex);
	}
}

void ULDHotbarWidget::EnsureSlots()
{
	if (!SlotBox && WidgetTree)
	{
		SlotBox = WidgetTree->ConstructWidget<UHorizontalBox>(UHorizontalBox::StaticClass(), TEXT("SlotBox"));
		WidgetTree->RootWidget = SlotBox;
	}
	if (!SlotBox) return;

	// 收集设计器预放的格子；不够则补建，多了则隐藏多余的。
	Slots.Reset();
	for (UWidget* Child : SlotBox->GetAllChildren())
	{
		if (ULDHotbarSlotWidget* Slot = Cast<ULDHotbarSlotWidget>(Child))
		{
			Slots.Add(Slot);
		}
	}
	while (Slots.Num() < SlotCount)
	{
		// CreateWidget 无 UObject* 重载，保留具体类型（同 TouchHUD 口径）
		ULDHotbarSlotWidget* Slot = GetOwningPlayer()
			? (SlotWidgetClass
				? CreateWidget<ULDHotbarSlotWidget>(GetOwningPlayer(), SlotWidgetClass)
				: CreateWidget<ULDHotbarSlotWidget>(GetOwningPlayer()))
			: (SlotWidgetClass
				? CreateWidget<ULDHotbarSlotWidget>(GetWorld(), SlotWidgetClass)
				: CreateWidget<ULDHotbarSlotWidget>(GetWorld()));
		if (!Slot) break;
		SlotBox->AddChildToHorizontalBox(Slot);
		Slots.Add(Slot);
	}

	for (int32 i = 0; i < Slots.Num(); ++i)
	{
		ULDHotbarSlotWidget* Slot = Slots[i];
		const bool bUsed = i < SlotCount;
		Slot->SetVisibility(bUsed ? ESlateVisibility::Visible : ESlateVisibility::Collapsed);
		if (!bUsed) continue;
		Slot->InitSlot(i);
		Slot->OnSlotClicked.AddUniqueDynamic(this, &ULDHotbarWidget::HandleSlotClicked);
		Slot->OnSwapRequested.AddUniqueDynamic(this, &ULDHotbarWidget::HandleSwapRequested);
	}
	ApplySlotSize(CurrentSlotSize, CurrentSlotGap);
}

void ULDHotbarWidget::ApplySlotSize(float SlotSize, float SlotGap)
{
	CurrentSlotSize = SlotSize;
	CurrentSlotGap = SlotGap;
	for (int32 i = 0; i < Slots.Num(); ++i)
	{
		if (UHorizontalBoxSlot* BoxSlot = Cast<UHorizontalBoxSlot>(Slots[i]->Slot.Get()))
		{
			BoxSlot->SetSize(FSlateChildSize(ESlateSizeRule::Fill));
			// 首格无左距，其余格左距=间隙，总宽与 LDUILayout::HotbarWidth 对齐。
			BoxSlot->SetPadding(FMargin(i == 0 ? 0.f : SlotGap, 0.f, 0.f, 0.f));
		}
	}
	// 注：格子实际像素由 HUD 给本控件的 Canvas 尺寸均分决定，
	// SlotSize 在此只作规格记录与间隙计算（见 README 布局表）。
}

void ULDHotbarWidget::SetSlots(const TArray<FLDHotbarSlotData>& InSlots)
{
	EnsureSlots();
	for (int32 i = 0; i < Slots.Num() && i < SlotCount; ++i)
	{
		Slots[i]->SetSlotData(InSlots.IsValidIndex(i) ? InSlots[i] : FLDHotbarSlotData{});
	}
}

void ULDHotbarWidget::SetSlot(int32 Index, const FLDHotbarSlotData& InData)
{
	if (Slots.IsValidIndex(Index))
	{
		Slots[Index]->SetSlotData(InData);
	}
}

void ULDHotbarWidget::SelectSlot(int32 Index)
{
	if (SlotCount <= 0) return;
	Index = FMath::Clamp(Index, 0, SlotCount - 1);
	if (Index == SelectedIndex && Slots.IsValidIndex(Index) && Slots[Index]->IsSelected())
	{
		return;
	}
	if (Slots.IsValidIndex(SelectedIndex))
	{
		Slots[SelectedIndex]->SetSelected(false);
	}
	SelectedIndex = Index;
	if (Slots.IsValidIndex(SelectedIndex))
	{
		Slots[SelectedIndex]->SetSelected(true);
	}
	OnSelectionChanged.Broadcast(SelectedIndex);
}

void ULDHotbarWidget::CycleSelection(int32 Direction)
{
	if (SlotCount <= 0 || Direction == 0) return;
	const int32 Next = (SelectedIndex + Direction % SlotCount + SlotCount) % SlotCount;
	SelectSlot(Next);
}

FLDHotbarSlotData ULDHotbarWidget::GetSelectedSlotData() const
{
	return Slots.IsValidIndex(SelectedIndex) ? Slots[SelectedIndex]->GetSlotData()
											 : FLDHotbarSlotData{};
}

void ULDHotbarWidget::HandleSlotClicked(int32 Index)
{
	SelectSlot(Index);
}

void ULDHotbarWidget::HandleSwapRequested(int32 FromIndex, int32 ToIndex)
{
	// 本控件不持有背包数据，只转发；背包系统交换后 SetSlots 回刷。
	OnSwapRequested.Broadcast(FromIndex, ToIndex);
}

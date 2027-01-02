#include "UI/LDTradeWidget.h"
#include "Audio/LDAudioManager.h"
#include "LDPlayerCharacter.h"
#include "Styling/SlateColor.h"
#include "Styling/SlateTypes.h"
#include "Systems/LDInventoryComponent.h"
#include "Systems/LDTraderReputationComponent.h" // 声望行/稀有专属货灰显（档位名/解锁判定）
#include "Systems/LDItemTypes.h"
#include "UI/LDUICommon.h"
#include "World/LDWanderingTrader.h"
#include "Blueprint/WidgetTree.h"
#include "Components/Border.h"
#include "Components/Button.h"
#include "Components/CanvasPanel.h"
#include "Components/CanvasPanelSlot.h"
#include "Components/HorizontalBox.h"
#include "Components/HorizontalBoxSlot.h"
#include "Components/Image.h"
#include "Engine/Texture2D.h" // UTexture2D（物品图标）
#include "Components/Overlay.h"
#include "Components/OverlaySlot.h"
#include "Components/ScrollBox.h"
#include "Components/SizeBox.h"
#include "Components/TextBlock.h"
#include "Components/UniformGridPanel.h"
#include "Components/UniformGridSlot.h"
#include "Components/VerticalBox.h"
#include "Components/VerticalBoxSlot.h"

namespace
{
// 尺寸（设计单位，横屏手指口径；面板 1400×880 由 HUD 落位）。
constexpr float HeaderButtonHeight = 104.f;
constexpr float CellWidth = 200.f;
constexpr float CellHeight = 168.f;

void SetFontSize(UTextBlock* Label, float Size)
{
	if (!Label) return;
	FSlateFontInfo Font = Label->Font;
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
	float FontSize = 36.f, UTextBlock** OutLabel = nullptr)
{
	UButton* Btn = Tree->ConstructWidget<UButton>(UButton::StaticClass(), Name);
	Btn->SetBackgroundColor(LDUIColors::ButtonNormal);
	UTextBlock* Label = MakeText(Tree, Text, LDUIColors::PaperText, FontSize,
		ETextJustify::Center);
	Btn->SetContent(Label);
	if (OutLabel) *OutLabel = Label;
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

// 分类色块（图标底衬/未导入图标时回退，与背包/储物格同色值；
// 此处复制小逻辑，不动其他面板文件）：全部压饱和的末世色。
FLinearColor CategoryColor(ELDItemCategory Category)
{
	switch (Category)
	{
	case ELDItemCategory::Resource:   return FLinearColor(0.420f, 0.350f, 0.220f, 0.90f); // 土黄
	case ELDItemCategory::Consumable: return FLinearColor(0.400f, 0.480f, 0.280f, 0.90f); // 苔绿
	case ELDItemCategory::Tool:       return FLinearColor(0.380f, 0.380f, 0.400f, 0.90f); // 冷灰铁
	case ELDItemCategory::BuildKit:   return FLinearColor(0.500f, 0.320f, 0.200f, 0.90f); // 锈橙褐
	case ELDItemCategory::QuestItem:  return FLinearColor(0.550f, 0.460f, 0.240f, 0.90f); // 旧金
	case ELDItemCategory::Misc:       return FLinearColor(0.360f, 0.330f, 0.280f, 0.90f); // 灰褐
	}
	return LDUIColors::PanelDark;
}
} // namespace

void ULDTradeWidget::NativeConstruct()
{
	Super::NativeConstruct();
	// 根不吃触摸：面板吃，空白穿透到摇杆/视角（不暂停游戏，
	// 跟随背包/储物面板惯例）。
	SetVisibility(ESlateVisibility::SelfHitTestInvisible);
	BuildFallbackIfNeeded();
	if (BtnClose) BtnClose->OnClicked.AddUniqueDynamic(this, &ULDTradeWidget::HandleCloseClicked);
	if (BtnSellMode) BtnSellMode->OnClicked.AddUniqueDynamic(this, &ULDTradeWidget::HandleSellModeClicked);
	RefreshAll();
}

void ULDTradeWidget::NativeDestruct()
{
	// HUD 销毁时解绑，不留悬空委托。
	CloseTradeSession();
	UnbindDelegates();
	Super::NativeDestruct();
}

void ULDTradeWidget::BuildFallbackIfNeeded()
{
	if (!WidgetTree || PanelBorder)
	{
		return;
	}

	UCanvasPanel* Root = WidgetTree->ConstructWidget<UCanvasPanel>(
		UCanvasPanel::StaticClass(), TEXT("TradeRoot"));
	WidgetTree->RootWidget = Root;

	// 面板占满 HUD 给的矩形（1400×880 居中，见头文件注释）。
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

	// 标题行：游商交易 + 旧世币余额 + 卖出模式开关 + 关闭
	UHorizontalBox* Header = WidgetTree->ConstructWidget<UHorizontalBox>(UHorizontalBox::StaticClass());
	TitleText = MakeText(WidgetTree, TEXT("游商交易"), LDUIColors::PaperText, 44.f);
	if (UHorizontalBoxSlot* S = Header->AddChildToHorizontalBox(TitleText))
	{
		S->SetSize(FSlateChildSize(ESlateSizeRule::Fill));
		S->SetVerticalAlignment(VAlign_Center);
	}
	BalanceText = MakeText(WidgetTree, TEXT("旧世币 ×0"), LDUIColors::AshYellow, 38.f,
		ETextJustify::Center);
	if (UHorizontalBoxSlot* S = Header->AddChildToHorizontalBox(BalanceText))
	{
		S->SetSize(FSlateChildSize(ESlateSizeRule::Automatic));
		S->SetVerticalAlignment(VAlign_Center);
		S->SetPadding(FMargin(12.f, 0.f, 0.f, 0.f));
	}
	UTextBlock* SellModeLabelRaw = nullptr;
	BtnSellMode = MakeButton(WidgetTree, TEXT("BtnSellMode"),
		TEXT("卖出：1件"), 34.f, &SellModeLabelRaw);
	SellModeLabel = SellModeLabelRaw;
	if (UHorizontalBoxSlot* S = Header->AddChildToHorizontalBox(
		WrapSize(WidgetTree, BtnSellMode.Get(), 260.f, HeaderButtonHeight)))
	{
		S->SetSize(FSlateChildSize(ESlateSizeRule::Automatic));
		S->SetPadding(FMargin(12.f, 0.f, 0.f, 0.f));
	}
	BtnClose = MakeButton(WidgetTree, TEXT("BtnClose"), TEXT("关闭"));
	if (UHorizontalBoxSlot* S = Header->AddChildToHorizontalBox(
		WrapSize(WidgetTree, BtnClose.Get(), 220.f, HeaderButtonHeight)))
	{
		S->SetSize(FSlateChildSize(ESlateSizeRule::Automatic));
		S->SetPadding(FMargin(12.f, 0.f, 0.f, 0.f));
	}
	AddContentRow(Header, false, 0.f);

	// 声望行：档位/点数/距下一档/买卖倍率（RefreshAll 填充）
	ReputationText = MakeText(WidgetTree, TEXT(""), LDUIColors::AshYellow, 30.f,
		ETextJustify::Center);
	AddContentRow(ReputationText.Get(), false, 6.f);

	// 主体两栏：左游商货物、右可卖物品，各自标题 + 滚动网格。
	UHorizontalBox* Body = WidgetTree->ConstructWidget<UHorizontalBox>(UHorizontalBox::StaticClass());
	auto MakeColumn = [this](const FString& HeaderLabel,
		UTextBlock*& OutHeader, UUniformGridPanel*& OutGrid,
		const TCHAR* GridName)
	{
		UVerticalBox* Column = WidgetTree->ConstructWidget<UVerticalBox>(UVerticalBox::StaticClass());
		OutHeader = MakeText(WidgetTree, HeaderLabel, LDUIColors::AshYellow, 36.f,
			ETextJustify::Center);
		if (UVerticalBoxSlot* S = Column->AddChildToVerticalBox(OutHeader))
		{
			S->SetSize(FSlateChildSize(ESlateSizeRule::Automatic));
			S->SetPadding(FMargin(0.f, 0.f, 0.f, 10.f));
		}
		OutGrid = WidgetTree->ConstructWidget<UUniformGridPanel>(
			UUniformGridPanel::StaticClass(), GridName);
		UScrollBox* Scroll = WidgetTree->ConstructWidget<UScrollBox>(UScrollBox::StaticClass());
		Scroll->AddChild(OutGrid);
		if (UVerticalBoxSlot* S = Column->AddChildToVerticalBox(Scroll))
		{
			S->SetSize(FSlateChildSize(ESlateSizeRule::Fill));
		}
		return Column;
	};
	UTextBlock* BuyHeader = nullptr;
	UUniformGridPanel* BuyGridRaw = nullptr;
	UVerticalBox* BuyColumn = MakeColumn(TEXT("游商货物（点格买 1 件）"),
		BuyHeader, BuyGridRaw, TEXT("BuyGrid"));
	BuyHeaderText = BuyHeader;
	BuyGrid = BuyGridRaw;
	if (UHorizontalBoxSlot* S = Body->AddChildToHorizontalBox(BuyColumn))
	{
		S->SetSize(FSlateChildSize(ESlateSizeRule::Fill));
		S->SetPadding(FMargin(0.f, 0.f, 12.f, 0.f));
	}
	UTextBlock* SellHeader = nullptr;
	UUniformGridPanel* SellGridRaw = nullptr;
	UVerticalBox* SellColumn = MakeColumn(TEXT("可卖物品（点格卖出）"),
		SellHeader, SellGridRaw, TEXT("SellGrid"));
	SellHeaderText = SellHeader;
	SellGrid = SellGridRaw;
	if (UHorizontalBoxSlot* S = Body->AddChildToHorizontalBox(SellColumn))
	{
		S->SetSize(FSlateChildSize(ESlateSizeRule::Fill));
		S->SetPadding(FMargin(12.f, 0.f, 0.f, 0.f));
	}
	AddContentRow(Body, true, 12.f);

	// 状态行：操作说明 / 成交与失败原因（静默口径，不弹窗）
	StatusText = MakeText(WidgetTree,
		TEXT("左栏点格买 1 件，右栏点格卖出；没币先卖材料换币。"),
		LDUIColors::MutedText, 30.f, ETextJustify::Center);
	AddContentRow(StatusText.Get(), false, 12.f);
}

void ULDTradeWidget::BindToPlayer(ALDPlayerCharacter* InPlayer)
{
	Player = InPlayer;
	ULDInventoryComponent* NewInventory = InPlayer ? InPlayer->InventoryComp : nullptr;
	if (BoundInventory.Get() != NewInventory)
	{
		if (ULDInventoryComponent* Old = BoundInventory.Get())
		{
			Old->OnInventoryChanged.RemoveDynamic(this, &ULDTradeWidget::HandleInventoryChanged);
		}
		if (NewInventory)
		{
			NewInventory->OnInventoryChanged.AddUniqueDynamic(this, &ULDTradeWidget::HandleInventoryChanged);
		}
		BoundInventory = NewInventory;
	}
	ULDTraderReputationComponent* NewReputation =
		InPlayer ? InPlayer->TraderReputation : nullptr;
	if (BoundReputation.Get() != NewReputation)
	{
		if (ULDTraderReputationComponent* Old = BoundReputation.Get())
		{
			Old->OnReputationChanged.RemoveDynamic(this, &ULDTradeWidget::HandleReputationChanged);
		}
		if (NewReputation)
		{
			NewReputation->OnReputationChanged.AddUniqueDynamic(this, &ULDTradeWidget::HandleReputationChanged);
		}
		BoundReputation = NewReputation;
	}
	RefreshAll();
}

void ULDTradeWidget::SetTrader(ALDWanderingTrader* InTrader)
{
	if (Trader.Get() != InTrader)
	{
		if (ALDWanderingTrader* Old = Trader.Get())
		{
			Old->OnStockChanged.RemoveDynamic(this, &ULDTradeWidget::HandleStockChanged);
			Old->OnPresenceChanged.RemoveDynamic(this, &ULDTradeWidget::HandlePresenceChanged);
		}
		Trader = InTrader;
		if (InTrader)
		{
			InTrader->OnStockChanged.AddUniqueDynamic(this, &ULDTradeWidget::HandleStockChanged);
			InTrader->OnPresenceChanged.AddUniqueDynamic(this, &ULDTradeWidget::HandlePresenceChanged);
		}
	}
	bSellAllMode = false; // 每次开面板回到卖 1 件，防误卖全部
	SetStatus(TEXT("左栏点格买 1 件，右栏点格卖出；没币先卖材料换币。"), false);
	RefreshAll();
}

void ULDTradeWidget::CloseTradeSession()
{
	if (ALDWanderingTrader* BoundTrader = Trader.Get())
	{
		BoundTrader->OnStockChanged.RemoveDynamic(this, &ULDTradeWidget::HandleStockChanged);
		BoundTrader->OnPresenceChanged.RemoveDynamic(this, &ULDTradeWidget::HandlePresenceChanged);
	}
	Trader.Reset();
	PendingBuyIndex = -1;
	PendingSellIndex = -1;
	bSellAllMode = false;
}

void ULDTradeWidget::UnbindDelegates()
{
	if (ULDInventoryComponent* Old = BoundInventory.Get())
	{
		Old->OnInventoryChanged.RemoveDynamic(this, &ULDTradeWidget::HandleInventoryChanged);
	}
	BoundInventory.Reset();
	if (ULDTraderReputationComponent* Old = BoundReputation.Get())
	{
		Old->OnReputationChanged.RemoveDynamic(this, &ULDTradeWidget::HandleReputationChanged);
	}
	BoundReputation.Reset();
}

void ULDTradeWidget::RebuildCellsIfNeeded(bool bBuySide, int32 CellCount)
{
	UUniformGridPanel* Grid = bBuySide ? BuyGrid.Get() : SellGrid.Get();
	TArray<TObjectPtr<UButton>>& Buttons = bBuySide ? BuyCellButtons : SellCellButtons;
	TArray<TObjectPtr<UBorder>>& Swatches = bBuySide ? BuyCellSwatches : SellCellSwatches;
	TArray<TObjectPtr<UImage>>& Icons = bBuySide ? BuyCellIcons : SellCellIcons;
	TArray<TObjectPtr<UTextBlock>>& Glyphs = bBuySide ? BuyCellGlyphLabels : SellCellGlyphLabels;
	TArray<TObjectPtr<UTextBlock>>& Labels = bBuySide ? BuyCellLabels : SellCellLabels;
	if (!Grid || !WidgetTree || Buttons.Num() == CellCount)
	{
		return;
	}
	Grid->ClearChildren();
	Buttons.Reset();
	Swatches.Reset();
	Icons.Reset();
	Glyphs.Reset();
	Labels.Reset();

	const int32 Columns = FMath::Max(1, GridColumns);
	for (int32 i = 0; i < CellCount; ++i)
	{
		UButton* Btn = WidgetTree->ConstructWidget<UButton>(
			UButton::StaticClass(),
			*FString::Printf(bBuySide ? TEXT("BuyCell_%d") : TEXT("SellCell_%d"), i));
		Btn->SetBackgroundColor(LDUIColors::ButtonNormal);
		// 格内：分类色块上方叠物品图标（Overlay 三层：色块/图标/
		// 首字）+ 中文名/量/价文字，与储物格同范式。图标资产未
		// 导入时 RefreshCells 隐藏图标层、显示首字回退。
		UVerticalBox* Cell = WidgetTree->ConstructWidget<UVerticalBox>(UVerticalBox::StaticClass());
		UOverlay* IconArea = WidgetTree->ConstructWidget<UOverlay>(UOverlay::StaticClass());
		UBorder* Swatch = WidgetTree->ConstructWidget<UBorder>(UBorder::StaticClass());
		Swatch->SetBrushColor(LDUIColors::PanelDark);
		Swatch->SetVisibility(ESlateVisibility::HitTestInvisible);
		IconArea->AddChildToOverlay(Swatch);
		UImage* Icon = WidgetTree->ConstructWidget<UImage>(UImage::StaticClass());
		Icon->SetVisibility(ESlateVisibility::Collapsed);
		if (UOverlaySlot* S = IconArea->AddChildToOverlay(
			WrapSize(WidgetTree, Icon, 44.f, 44.f)))
		{
			S->SetHorizontalAlignment(HAlign_Center);
			S->SetVerticalAlignment(VAlign_Center);
		}
		UTextBlock* Glyph = MakeText(WidgetTree, TEXT(""), LDUIColors::PaperText, 34.f,
			ETextJustify::Center);
		Glyph->SetVisibility(ESlateVisibility::Collapsed);
		if (UOverlaySlot* S = IconArea->AddChildToOverlay(Glyph))
		{
			S->SetHorizontalAlignment(HAlign_Center);
			S->SetVerticalAlignment(VAlign_Center);
		}
		if (UVerticalBoxSlot* S = Cell->AddChildToVerticalBox(
			WrapSize(WidgetTree, IconArea, 0.f, 48.f)))
		{
			S->SetSize(FSlateChildSize(ESlateSizeRule::Automatic));
		}
		UTextBlock* Label = MakeText(WidgetTree, TEXT(""), LDUIColors::PaperText, 27.f,
			ETextJustify::Center);
		if (UVerticalBoxSlot* S = Cell->AddChildToVerticalBox(Label))
		{
			S->SetSize(FSlateChildSize(ESlateSizeRule::Fill));
			S->SetVerticalAlignment(VAlign_Center);
		}
		Btn->SetContent(Cell);
		if (bBuySide)
		{
			Btn->OnPressed.AddUniqueDynamic(this, &ULDTradeWidget::HandleBuyCellPressed);
			Btn->OnClicked.AddUniqueDynamic(this, &ULDTradeWidget::HandleBuyCellClicked);
		}
		else
		{
			Btn->OnPressed.AddUniqueDynamic(this, &ULDTradeWidget::HandleSellCellPressed);
			Btn->OnClicked.AddUniqueDynamic(this, &ULDTradeWidget::HandleSellCellClicked);
		}
		if (UUniformGridSlot* S = Grid->AddChildToUniformGrid(
			WrapSize(WidgetTree, Btn, CellWidth, CellHeight), i / Columns, i % Columns))
		{
			S->SetHorizontalAlignment(HAlign_Fill);
			S->SetVerticalAlignment(VAlign_Fill);
			S->SetPadding(FMargin(4.f));
		}
		Buttons.Add(Btn);
		Swatches.Add(Swatch);
		Icons.Add(Icon);
		Glyphs.Add(Glyph);
		Labels.Add(Label);
	}
}

TArray<ULDTradeWidget::FSellEntry> ULDTradeWidget::BuildSellEntries() const
{
	TArray<FSellEntry> Entries;
	ALDWanderingTrader* BoundTrader = Trader.Get();
	ULDInventoryComponent* Inventory = BoundInventory.Get();
	if (!BoundTrader || !Inventory) return Entries;
	// 按背包格出现顺序聚合可卖物（任务物品/旧世币/带耐久单件
	// 由游商 IsSellable + CountSellableInBackpack 口径排除）
	for (const FLDItemStack& Slot : Inventory->GetSlots())
	{
		if (Slot.IsEmpty()) continue;
		if (Entries.ContainsByPredicate(
			[&Slot](const FSellEntry& E) { return E.ItemId == Slot.ItemId; }))
		{
			continue;
		}
		const int32 Sellable = BoundTrader->CountSellableInBackpack(Inventory, Slot.ItemId);
		const int32 Spoiled = BoundTrader->CountSpoiledInBackpack(Inventory, Slot.ItemId);
		// 只有腐败件也保留一格明说拒收（点下去 TrySell 给分因
		// 失败提示），不让玩家以为物品凭空消失
		if (Sellable <= 0 && Spoiled <= 0) continue;
		FSellEntry Entry;
		Entry.ItemId = Slot.ItemId;
		Entry.Count = Sellable;
		Entry.SellPrice = BoundTrader->GetEffectiveSellPrice(Inventory, Slot.ItemId);
		Entry.SellAllValue = BoundTrader->GetSellAllValue(Inventory, Slot.ItemId);
		Entry.SpoiledCount = Spoiled;
		Entries.Add(Entry);
	}
	return Entries;
}

void ULDTradeWidget::RefreshCells(bool bBuySide)
{
	ALDWanderingTrader* BoundTrader = Trader.Get();
	ULDInventoryComponent* Inventory = BoundInventory.Get();
	const UDataTable* Table = Inventory ? Inventory->ItemTable
		: (BoundTrader ? BoundTrader->ItemTable : nullptr);
	const int32 CoinBalance = Inventory
		? Inventory->CountItem(LDItems::OldCoinItemId()) : 0;
	const TArray<FLDTraderStockEntry> Stock = BoundTrader
		? BoundTrader->GetStock() : TArray<FLDTraderStockEntry>();
	const TArray<FSellEntry> SellEntries = bBuySide
		? TArray<FSellEntry>() : BuildSellEntries();
	TArray<TObjectPtr<UButton>>& Buttons = bBuySide ? BuyCellButtons : SellCellButtons;
	TArray<TObjectPtr<UBorder>>& Swatches = bBuySide ? BuyCellSwatches : SellCellSwatches;
	TArray<TObjectPtr<UImage>>& Icons = bBuySide ? BuyCellIcons : SellCellIcons;
	TArray<TObjectPtr<UTextBlock>>& Glyphs = bBuySide ? BuyCellGlyphLabels : SellCellGlyphLabels;
	TArray<TObjectPtr<UTextBlock>>& Labels = bBuySide ? BuyCellLabels : SellCellLabels;

	for (int32 i = 0; i < Buttons.Num(); ++i)
	{
		FName ItemId = NAME_None;
		FString Detail;
		bool bDimmed = false;
		if (bBuySide)
		{
			if (!Stock.IsValidIndex(i)) continue;
			const FLDTraderStockEntry& Row = Stock[i];
			ItemId = Row.ItemId;
			// 显示价与 TryBuy 实扣同源（繁荣度×声望折扣后实付价）；
			// 有折扣时附原价，让玩家看见声望/繁荣度省了多少
			const int32 EffectiveBuyPrice = BoundTrader
				? BoundTrader->GetEffectiveBuyPrice(Inventory, i) : Row.BuyPrice;
			const FString PriceText = EffectiveBuyPrice < Row.BuyPrice
				? FString::Printf(TEXT("买价 %d 币（原 %d）"), EffectiveBuyPrice, Row.BuyPrice)
				: FString::Printf(TEXT("买价 %d 币"), EffectiveBuyPrice);
			// 稀有/专属货未达声望档：灰显标解锁档不隐藏（有奔头），
			// 点下去 TryBuy 同样拒绝并给原因（不禁用，同卖完口径）
			const ULDTraderReputationComponent* Reputation = BoundReputation.Get();
			const bool bLocked = Row.RequiredTier != ELDTraderReputationTier::Stranger
				&& (!Reputation || !Reputation->IsStockTierUnlocked(Row.RequiredTier));
			if (bLocked)
			{
				Detail = FString::Printf(TEXT("%s解锁\n%s"),
					*ULDTraderReputationComponent::GetTierName(Row.RequiredTier).ToString(),
					*PriceText);
			}
			else
			{
				Detail = Row.StockCount > 0
					? FString::Printf(TEXT("库存×%d\n%s"), Row.StockCount, *PriceText)
					: FString::Printf(TEXT("卖完了\n%s"), *PriceText);
			}
			// 锁定/卖完/买不起只压暗不禁用：点下去给明确失败反馈
			bDimmed = bLocked || Row.StockCount <= 0 || CoinBalance < EffectiveBuyPrice;
		}
		else
		{
			if (!SellEntries.IsValidIndex(i)) continue;
			const FSellEntry& Entry = SellEntries[i];
			ItemId = Entry.ItemId;
			if (Entry.Count <= 0)
			{
				Detail = FString::Printf(TEXT("腐败×%d\n游商拒收"),
					Entry.SpoiledCount);
				bDimmed = true; // 只压暗不禁用：点下去给拒收原因
			}
			else
			{
				Detail = bSellAllMode
					? FString::Printf(TEXT("持有×%d\n全卖得 %d 币"),
						Entry.Count, Entry.SellAllValue)
					: FString::Printf(TEXT("持有×%d\n实收 %d 币/件"),
						Entry.Count, Entry.SellPrice);
				if (Entry.SpoiledCount > 0)
				{
					Detail += FString::Printf(TEXT("\n腐败×%d 拒收"),
						Entry.SpoiledCount);
				}
			}
		}
		const FLDItemDef* Def = LDItems::FindDef(ItemId, Table);
		const FString Name = (Def && !Def->DisplayName.IsEmpty())
			? Def->DisplayName.ToString() : ItemId.ToString();
		if (Buttons[i])
		{
			Buttons[i]->SetIsEnabled(true);
			Buttons[i]->SetBackgroundColor(bDimmed
				? LDUIColors::ButtonDisabled : LDUIColors::ButtonNormal);
		}
		if (Swatches.IsValidIndex(i) && Swatches[i])
		{
			Swatches[i]->SetBrushColor(Def ? CategoryColor(Def->Category)
				: LDUIColors::PanelDark);
		}
		// 正式图标（ResolveIcon 同步解析，与储物格同范式）；资产
		// 未导入返回 nullptr，隐藏图标层、色块上显中文名首字。
		UTexture2D* IconTex = LDItems::ResolveIcon(ItemId, Table);
		if (Icons.IsValidIndex(i) && Icons[i])
		{
			if (IconTex)
			{
				Icons[i]->SetBrushFromTexture(IconTex);
				Icons[i]->SetVisibility(ESlateVisibility::HitTestInvisible);
			}
			else
			{
				Icons[i]->SetVisibility(ESlateVisibility::Collapsed);
			}
		}
		if (Glyphs.IsValidIndex(i) && Glyphs[i])
		{
			const bool bShowGlyph = !IconTex && !Name.IsEmpty();
			Glyphs[i]->SetText(bShowGlyph
				? FText::FromString(Name.Left(1)) : FText::GetEmpty());
			Glyphs[i]->SetVisibility(bShowGlyph
				? ESlateVisibility::HitTestInvisible : ESlateVisibility::Collapsed);
		}
		if (Labels.IsValidIndex(i) && Labels[i])
		{
			Labels[i]->SetText(FText::FromString(
				FString::Printf(TEXT("%s\n%s"), *Name, *Detail)));
		}
	}
}

void ULDTradeWidget::RefreshAll()
{
	if (!PanelBorder)
	{
		return; // 尚未构造（BindToPlayer/SetTrader 早于构造）：构造时再刷
	}
	ALDWanderingTrader* BoundTrader = Trader.Get();
	ULDInventoryComponent* Inventory = BoundInventory.Get();
	RebuildCellsIfNeeded(true, BoundTrader ? BoundTrader->GetStock().Num() : 0);
	RebuildCellsIfNeeded(false, BuildSellEntries().Num());
	RefreshCells(true);
	RefreshCells(false);
	if (TitleText)
	{
		TitleText->SetText(FText::FromString(BoundTrader
			&& !BoundTrader->DisplayName.IsEmpty()
			? FString::Printf(TEXT("%s交易"), *BoundTrader->DisplayName.ToString())
			: FString(TEXT("游商交易"))));
	}
	if (BalanceText)
	{
		BalanceText->SetText(FText::FromString(FString::Printf(TEXT("旧世币 ×%d"),
			Inventory ? Inventory->CountItem(LDItems::OldCoinItemId()) : 0)));
	}
	if (ReputationText)
	{
		// 声望行：档位+点数+距下一档+买卖倍率（格内价已是乘
		// 倍率后的实付/实收价，本行只报档位口径防玩家对不上账）
		if (const ULDTraderReputationComponent* Reputation = BoundReputation.Get())
		{
			const ELDTraderReputationTier Tier = Reputation->GetTier();
			const int32 ToNext = Reputation->GetPointsToNextTier();
			const FString Progress = ToNext > 0
				? FString::Printf(TEXT("距「%s」还差 %d 点"),
					*ULDTraderReputationComponent::GetTierName(
						static_cast<ELDTraderReputationTier>(
							static_cast<uint8>(Tier) + 1)).ToString(),
					ToNext)
				: FString(TEXT("已满档"));
			ReputationText->SetText(FText::FromString(FString::Printf(
				TEXT("游商声望：「%s」%d 点（%s）· 买价 %d%% · 收购 %d%%"),
				*ULDTraderReputationComponent::GetTierName(Tier).ToString(),
				Reputation->GetReputationPoints(), *Progress,
				FMath::RoundToInt(Reputation->GetBuyPriceMultiplier() * 100.f),
				FMath::RoundToInt(Reputation->GetSellPriceMultiplier() * 100.f))));
		}
		else
		{
			ReputationText->SetText(FText::GetEmpty());
		}
	}
	if (SellModeLabel)
	{
		SellModeLabel->SetText(FText::FromString(
			bSellAllMode ? TEXT("卖出：全部") : TEXT("卖出：1件")));
	}
	if (BuyHeaderText)
	{
		BuyHeaderText->SetText(FText::FromString(
			BoundTrader && !BoundTrader->IsPresent()
				? TEXT("游商夜里不在营地") : TEXT("游商货物（点格买 1 件）")));
	}
	if (SellHeaderText)
	{
		SellHeaderText->SetText(FText::FromString(bSellAllMode
			? TEXT("可卖物品（点格卖全部）") : TEXT("可卖物品（点格卖 1 件）")));
	}
}

void ULDTradeWidget::SetStatus(const FString& Text, bool bError)
{
	if (StatusText)
	{
		StatusText->SetText(FText::FromString(Text));
		StatusText->SetColorAndOpacity(FSlateColor(
			bError ? LDUIColors::LowWarning : LDUIColors::MutedText));
	}
}

void ULDTradeWidget::PlayError()
{
	if (ULDAudioManager* Audio = ULDAudioManager::Get(this)) Audio->PlayUIError();
}

void ULDTradeWidget::PlayClick()
{
	if (ULDAudioManager* Audio = ULDAudioManager::Get(this)) Audio->PlayUIClick();
}

void ULDTradeWidget::HandleCloseClicked()
{
	PlayClick();
	OnClosed.Broadcast(); // HUD 收起面板并解绑（同储物面板口径）
}

void ULDTradeWidget::HandleSellModeClicked()
{
	bSellAllMode = !bSellAllMode;
	PlayClick();
	SetStatus(bSellAllMode
		? TEXT("卖出模式：点右栏格子卖全部。")
		: TEXT("卖出模式：点右栏格子卖 1 件。"), false);
	RefreshAll();
}

void ULDTradeWidget::HandleBuyCellPressed()
{
	PendingBuyIndex = -1;
	for (int32 i = 0; i < BuyCellButtons.Num(); ++i)
	{
		if (BuyCellButtons[i] && BuyCellButtons[i]->IsPressed())
		{
			PendingBuyIndex = i;
			return;
		}
	}
}

void ULDTradeWidget::HandleBuyCellClicked()
{
	const int32 Index = PendingBuyIndex;
	PendingBuyIndex = -1;
	ALDWanderingTrader* BoundTrader = Trader.Get();
	ULDInventoryComponent* Inventory = BoundInventory.Get();
	if (!BoundTrader || !Inventory || !BuyCellButtons.IsValidIndex(Index))
	{
		PlayError();
		SetStatus(TEXT("游商或背包未就绪，买入失败。"), true);
		return;
	}
	// 失败不扣钱不吞物由游商 TryBuy 原子保证，本面板只反馈
	FString Reason;
	if (!BoundTrader->TryBuy(Inventory, Index, Reason))
	{
		PlayError();
		SetStatus(Reason, true);
		RefreshAll();
		return;
	}
	PlayClick();
	SetStatus(Reason, false);
	RefreshAll(); // 事件回刷之外再刷一次，保证状态行与格子同步
}

void ULDTradeWidget::HandleSellCellPressed()
{
	PendingSellIndex = -1;
	for (int32 i = 0; i < SellCellButtons.Num(); ++i)
	{
		if (SellCellButtons[i] && SellCellButtons[i]->IsPressed())
		{
			PendingSellIndex = i;
			return;
		}
	}
}

void ULDTradeWidget::HandleSellCellClicked()
{
	const int32 Index = PendingSellIndex;
	PendingSellIndex = -1;
	ALDWanderingTrader* BoundTrader = Trader.Get();
	ULDInventoryComponent* Inventory = BoundInventory.Get();
	const TArray<FSellEntry> Entries = BuildSellEntries();
	if (!BoundTrader || !Inventory || !Entries.IsValidIndex(Index))
	{
		PlayError();
		SetStatus(TEXT("游商或背包未就绪，卖出失败。"), true);
		return;
	}
	// 卖 1 件或卖全部（开关）；失败不扣物不吞币由游商保证
	int32 SoldCount = 0;
	FString Reason;
	if (!BoundTrader->TrySell(Inventory, Entries[Index].ItemId,
		bSellAllMode ? 0 : 1, SoldCount, Reason))
	{
		PlayError();
		SetStatus(Reason, true);
		RefreshAll();
		return;
	}
	PlayClick();
	SetStatus(Reason, false);
	RefreshAll();
}

void ULDTradeWidget::HandleStockChanged(ALDWanderingTrader* /*ChangedTrader*/)
{
	RefreshAll();
}

void ULDTradeWidget::HandlePresenceChanged(ALDWanderingTrader* ChangedTrader, bool bPresent)
{
	RefreshAll();
	// 面板打开期间游商入夜离场：请求 HUD 关闭（面板已收起时
	// 不广播，防误关其他面板）
	if (!bPresent && Trader.Get() == ChangedTrader
		&& GetVisibility() != ESlateVisibility::Collapsed
		&& GetVisibility() != ESlateVisibility::Hidden)
	{
		SetStatus(TEXT("游商夜里离开了营地，天亮再来。"), true);
		OnClosed.Broadcast();
	}
}

void ULDTradeWidget::HandleInventoryChanged()
{
	RefreshAll();
}

void ULDTradeWidget::HandleReputationChanged(int32 /*NewPoints*/, int32 /*Delta*/)
{
	// 成交涨点/升档/衰减后声望行、锁定灰显与实付实收价一起回刷
	RefreshAll();
}

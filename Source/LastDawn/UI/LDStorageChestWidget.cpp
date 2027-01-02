#include "UI/LDStorageChestWidget.h"
#include "Audio/LDAudioManager.h"
#include "LDPlayerCharacter.h"
#include "Styling/SlateColor.h"
#include "Styling/SlateTypes.h"
#include "Systems/LDFoodSpoilageComponent.h" // 腐败标色档位查询/委托
#include "Systems/LDInventoryComponent.h"
#include "Systems/LDItemTypes.h"
#include "UI/LDUICommon.h"
#include "World/LDStorageChest.h"
#include "World/LDRootCellar.h" // 地窖模式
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
constexpr float CellSize = 152.f;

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

// 分类色块（图标底衬/未导入图标时回退，与背包格同色值；此处
// 复制小逻辑，不动背包文件）：全部压饱和的末世色。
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

void ULDStorageChestWidget::NativeConstruct()
{
	Super::NativeConstruct();
	// 根不吃触摸：面板吃，空白穿透到摇杆/视角（不暂停游戏，
	// 跟随背包/制作/设置面板惯例）。
	SetVisibility(ESlateVisibility::SelfHitTestInvisible);
	BuildFallbackIfNeeded();
	if (BtnClose) BtnClose->OnClicked.AddUniqueDynamic(this, &ULDStorageChestWidget::HandleCloseClicked);
	RefreshAll();
}

void ULDStorageChestWidget::NativeDestruct()
{
	// HUD 销毁时合盖解绑，不留盖开着的箱子与悬空委托。
	CloseChestSession();
	UnbindDelegates();
	Super::NativeDestruct();
}

void ULDStorageChestWidget::BuildFallbackIfNeeded()
{
	if (!WidgetTree || PanelBorder)
	{
		return;
	}

	UCanvasPanel* Root = WidgetTree->ConstructWidget<UCanvasPanel>(
		UCanvasPanel::StaticClass(), TEXT("StorageChestRoot"));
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

	// 标题行：储物箱（已用 x/24 格，RefreshAll 回填）+ 关闭
	UHorizontalBox* Header = WidgetTree->ConstructWidget<UHorizontalBox>(UHorizontalBox::StaticClass());
	TitleText = MakeText(WidgetTree, TEXT("储物箱"), LDUIColors::PaperText, 44.f);
	if (UHorizontalBoxSlot* S = Header->AddChildToHorizontalBox(TitleText))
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

	// 主体两栏：左箱格、右背包格，各自标题 + 滚动网格
	// （背包 40 格排不下整屏高，滚动查看；箱格 24 格同口径）。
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
	UTextBlock* ChestHeader = nullptr;
	UUniformGridPanel* ChestGridRaw = nullptr;
	UVerticalBox* ChestColumn = MakeColumn(TEXT("储物箱（点格取出）"),
		ChestHeader, ChestGridRaw, TEXT("ChestGrid"));
	ChestHeaderText = ChestHeader;
	ChestGrid = ChestGridRaw;
	if (UHorizontalBoxSlot* S = Body->AddChildToHorizontalBox(ChestColumn))
	{
		S->SetSize(FSlateChildSize(ESlateSizeRule::Fill));
		S->SetPadding(FMargin(0.f, 0.f, 12.f, 0.f));
	}
	UTextBlock* BackpackHeader = nullptr;
	UUniformGridPanel* BackpackGridRaw = nullptr;
	UVerticalBox* BackpackColumn = MakeColumn(TEXT("背包（点格存入）"),
		BackpackHeader, BackpackGridRaw, TEXT("BackpackGrid"));
	BackpackHeaderText = BackpackHeader;
	BackpackGrid = BackpackGridRaw;
	if (UHorizontalBoxSlot* S = Body->AddChildToHorizontalBox(BackpackColumn))
	{
		S->SetSize(FSlateChildSize(ESlateSizeRule::Fill));
		S->SetPadding(FMargin(12.f, 0.f, 0.f, 0.f));
	}
	AddContentRow(Body, true, 12.f);

	// 状态行：操作说明 / 失败原因（静默口径，不弹窗）
	StatusText = MakeText(WidgetTree,
		TEXT("点背包格存入整格，点箱格取出整格。"),
		LDUIColors::MutedText, 30.f, ETextJustify::Center);
	AddContentRow(StatusText.Get(), false, 12.f);
}

void ULDStorageChestWidget::BindToPlayer(ALDPlayerCharacter* InPlayer)
{
	Player = InPlayer;
	ULDInventoryComponent* NewInventory = InPlayer ? InPlayer->InventoryComp : nullptr;
	if (BoundInventory.Get() != NewInventory)
	{
		if (ULDInventoryComponent* Old = BoundInventory.Get())
		{
			Old->OnInventoryChanged.RemoveDynamic(this, &ULDStorageChestWidget::HandleInventoryChanged);
		}
		if (NewInventory)
		{
			NewInventory->OnInventoryChanged.AddUniqueDynamic(this, &ULDStorageChestWidget::HandleInventoryChanged);
		}
		BoundInventory = NewInventory;
	}
	// 腐败标色接线：绑主角腐败组件档位委托（换玩家先解旧；
	// 重复绑同一玩家 AddUnique 防重复）。
	ULDFoodSpoilageComponent* NewSpoilage = InPlayer
		? (InPlayer->FoodSpoilage
			? InPlayer->FoodSpoilage
			: InPlayer->FindComponentByClass<ULDFoodSpoilageComponent>())
		: nullptr;
	if (BoundFoodSpoilage.Get() != NewSpoilage)
	{
		if (ULDFoodSpoilageComponent* Old = BoundFoodSpoilage.Get())
		{
			Old->OnFreshnessBandChanged.RemoveDynamic(
				this, &ULDStorageChestWidget::HandleFreshnessBandChanged);
		}
		BoundFoodSpoilage = NewSpoilage;
	}
	if (NewSpoilage)
	{
		NewSpoilage->OnFreshnessBandChanged.AddUniqueDynamic(
			this, &ULDStorageChestWidget::HandleFreshnessBandChanged);
	}
	RefreshAll();
}

void ULDStorageChestWidget::SetChest(ALDStorageChest* InChest)
{
	// 换回储物箱模式：先解地窖委托并合窖盖（两模式互斥）
	if (ALDRootCellar* OldCellar = Cellar.Get())
	{
		UnbindCellarDelegates();
		OldCellar->CloseCellar();
		Cellar.Reset();
	}
	if (Chest.Get() != InChest)
	{
		if (ALDStorageChest* Old = Chest.Get())
		{
			Old->OnChestContentsChanged.RemoveDynamic(this, &ULDStorageChestWidget::HandleChestContentsChanged);
		}
		Chest = InChest;
		if (InChest)
		{
			InChest->OnChestContentsChanged.AddUniqueDynamic(this, &ULDStorageChestWidget::HandleChestContentsChanged);
		}
	}
	SetStatus(TEXT("点背包格存入整格，点箱格取出整格。"), false);
	RefreshAll();
}

void ULDStorageChestWidget::UnbindCellarDelegates()
{
	if (ALDRootCellar* BoundCellar = Cellar.Get())
	{
		BoundCellar->OnCellarContentsChanged.RemoveDynamic(
			this, &ULDStorageChestWidget::HandleCellarContentsChanged);
		BoundCellar->OnFreshnessBandChanged.RemoveDynamic(
			this, &ULDStorageChestWidget::HandleCellarFreshnessBandChanged);
	}
}

void ULDStorageChestWidget::SetCellar(ALDRootCellar* InCellar)
{
	// 换到地窖模式：先解储物箱委托并合箱盖（两模式互斥）
	if (ALDStorageChest* OldChest = Chest.Get())
	{
		OldChest->OnChestContentsChanged.RemoveDynamic(
			this, &ULDStorageChestWidget::HandleChestContentsChanged);
		OldChest->CloseChest();
		Chest.Reset();
	}
	if (Cellar.Get() != InCellar)
	{
		UnbindCellarDelegates();
		Cellar = InCellar;
		if (InCellar)
		{
			InCellar->OnCellarContentsChanged.AddUniqueDynamic(
				this, &ULDStorageChestWidget::HandleCellarContentsChanged);
			InCellar->OnFreshnessBandChanged.AddUniqueDynamic(
				this, &ULDStorageChestWidget::HandleCellarFreshnessBandChanged);
		}
	}
	SetStatus(TEXT("点背包格存入整格，点窖格取出整格。窖内食物腐败大幅减速。"), false);
	RefreshAll();
}

void ULDStorageChestWidget::CloseChestSession()
{
	if (ALDStorageChest* BoundChest = Chest.Get())
	{
		BoundChest->OnChestContentsChanged.RemoveDynamic(this, &ULDStorageChestWidget::HandleChestContentsChanged);
		BoundChest->CloseChest(); // 合盖（重复调用无副作用）
	}
	Chest.Reset();
	if (ALDRootCellar* BoundCellar = Cellar.Get())
	{
		UnbindCellarDelegates();
		BoundCellar->CloseCellar(); // 合窖盖（重复调用无副作用）
	}
	Cellar.Reset();
	PendingChestSlot = -1;
	PendingBackpackSlot = -1;
}

void ULDStorageChestWidget::UnbindDelegates()
{
	if (ULDInventoryComponent* Old = BoundInventory.Get())
	{
		Old->OnInventoryChanged.RemoveDynamic(this, &ULDStorageChestWidget::HandleInventoryChanged);
	}
	BoundInventory.Reset();
	if (ULDFoodSpoilageComponent* Old = BoundFoodSpoilage.Get())
	{
		Old->OnFreshnessBandChanged.RemoveDynamic(
			this, &ULDStorageChestWidget::HandleFreshnessBandChanged);
	}
	BoundFoodSpoilage.Reset();
}

void ULDStorageChestWidget::RebuildCellsIfNeeded(bool bChestSide, int32 SlotCount)
{
	UUniformGridPanel* Grid = bChestSide ? ChestGrid.Get() : BackpackGrid.Get();
	TArray<TObjectPtr<UButton>>& Buttons = bChestSide ? ChestCellButtons : BackpackCellButtons;
	TArray<TObjectPtr<UBorder>>& Swatches = bChestSide ? ChestCellSwatches : BackpackCellSwatches;
	TArray<TObjectPtr<UImage>>& Icons = bChestSide ? ChestCellIcons : BackpackCellIcons;
	TArray<TObjectPtr<UTextBlock>>& Glyphs = bChestSide ? ChestCellGlyphLabels : BackpackCellGlyphLabels;
	TArray<TObjectPtr<UTextBlock>>& Labels = bChestSide ? ChestCellLabels : BackpackCellLabels;
	TArray<TObjectPtr<UTextBlock>>& FreshnessLabels = bChestSide
		? ChestCellFreshnessLabels : BackpackCellFreshnessLabels;
	if (!Grid || !WidgetTree || Buttons.Num() == SlotCount)
	{
		return;
	}
	Grid->ClearChildren();
	Buttons.Reset();
	Swatches.Reset();
	Icons.Reset();
	Glyphs.Reset();
	Labels.Reset();
	FreshnessLabels.Reset();

	const int32 Columns = FMath::Max(1, GridColumns);
	for (int32 i = 0; i < SlotCount; ++i)
	{
		UButton* Btn = WidgetTree->ConstructWidget<UButton>(
			UButton::StaticClass(),
			*FString::Printf(bChestSide ? TEXT("ChestCell_%d") : TEXT("BackpackCell_%d"), i));
		Btn->SetBackgroundColor(LDUIColors::ButtonNormal);
		// 格内：分类色块上方叠物品图标（Overlay 三层：色块/图标/
		// 首字）+ 中文名/数量/耐久文字，与背包格同范式。图标资产
		// 未导入时 RefreshCells 隐藏图标层、显示首字回退。格高
		// 152：图标区 48 + 文字三行（26 号）刚好排下。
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
		UTextBlock* Label = MakeText(WidgetTree, TEXT(""), LDUIColors::PaperText, 26.f,
			ETextJustify::Center);
		if (UVerticalBoxSlot* S = Cell->AddChildToVerticalBox(Label))
		{
			S->SetSize(FSlateChildSize(ESlateSizeRule::Fill));
			S->SetVerticalAlignment(VAlign_Center);
		}
		// 腐败小字行（格底，口径同背包格）：无标记时 Collapsed
		// 不占高，食物格本无耐久行，显示时总高仍在格高内。
		UTextBlock* FreshnessLabel = MakeText(WidgetTree, TEXT(""),
			LDUIColors::MutedText, 22.f, ETextJustify::Center);
		FreshnessLabel->SetVisibility(ESlateVisibility::Collapsed);
		if (UVerticalBoxSlot* S = Cell->AddChildToVerticalBox(FreshnessLabel))
		{
			S->SetSize(FSlateChildSize(ESlateSizeRule::Automatic));
		}
		Btn->SetContent(Cell);
		if (bChestSide)
		{
			Btn->OnPressed.AddUniqueDynamic(this, &ULDStorageChestWidget::HandleChestCellPressed);
			Btn->OnClicked.AddUniqueDynamic(this, &ULDStorageChestWidget::HandleChestCellClicked);
		}
		else
		{
			Btn->OnPressed.AddUniqueDynamic(this, &ULDStorageChestWidget::HandleBackpackCellPressed);
			Btn->OnClicked.AddUniqueDynamic(this, &ULDStorageChestWidget::HandleBackpackCellClicked);
		}
		if (UUniformGridSlot* S = Grid->AddChildToUniformGrid(
			WrapSize(WidgetTree, Btn, CellSize, CellSize), i / Columns, i % Columns))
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
		FreshnessLabels.Add(FreshnessLabel);
	}
}

void ULDStorageChestWidget::RefreshCells(bool bChestSide)
{
	ALDStorageChest* BoundChest = Chest.Get();
	ALDRootCellar* BoundCellar = Cellar.Get();
	ULDInventoryComponent* Inventory = BoundInventory.Get();
	const TArray<FLDItemStack> Slots = bChestSide
		? (BoundCellar ? BoundCellar->GetSlots()
			: (BoundChest ? BoundChest->GetSlots() : TArray<FLDItemStack>()))
		: (Inventory ? Inventory->GetSlots() : TArray<FLDItemStack>());
	const UDataTable* Table = Inventory ? Inventory->ItemTable
		: (BoundCellar ? BoundCellar->ItemTable
			: (BoundChest ? BoundChest->ItemTable : nullptr));
	TArray<TObjectPtr<UButton>>& Buttons = bChestSide ? ChestCellButtons : BackpackCellButtons;
	TArray<TObjectPtr<UBorder>>& Swatches = bChestSide ? ChestCellSwatches : BackpackCellSwatches;
	TArray<TObjectPtr<UImage>>& Icons = bChestSide ? ChestCellIcons : BackpackCellIcons;
	TArray<TObjectPtr<UTextBlock>>& Glyphs = bChestSide ? ChestCellGlyphLabels : BackpackCellGlyphLabels;
	TArray<TObjectPtr<UTextBlock>>& Labels = bChestSide ? ChestCellLabels : BackpackCellLabels;
	TArray<TObjectPtr<UTextBlock>>& FreshnessLabels = bChestSide
		? ChestCellFreshnessLabels : BackpackCellFreshnessLabels;
	ULDFoodSpoilageComponent* Spoilage = BoundFoodSpoilage.Get();

	for (int32 i = 0; i < Buttons.Num(); ++i)
	{
		const FLDItemStack Stack = Slots.IsValidIndex(i) ? Slots[i] : FLDItemStack();
		const bool bEmpty = Stack.IsEmpty();
		const FLDItemDef* Def = bEmpty ? nullptr : LDItems::FindDef(Stack.ItemId, Table);
		const FString Name = bEmpty ? FString()
			: ((Def && !Def->DisplayName.IsEmpty())
				? Def->DisplayName.ToString() : Stack.ItemId.ToString());
		if (Buttons[i])
		{
			Buttons[i]->SetIsEnabled(!bEmpty);
			Buttons[i]->SetBackgroundColor(bEmpty
				? LDUIColors::ButtonDisabled : LDUIColors::ButtonNormal);
		}
		if (Swatches.IsValidIndex(i) && Swatches[i])
		{
			Swatches[i]->SetBrushColor(Def ? CategoryColor(Def->Category)
				: LDUIColors::PanelDark);
		}
		// 正式图标（ResolveIcon 同步解析，与背包同范式）；资产未
		// 导入/空格返回 nullptr，隐藏图标层、色块上显中文名首字。
		UTexture2D* IconTex = bEmpty ? nullptr
			: LDItems::ResolveIcon(Stack.ItemId, Table);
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
			const bool bShowGlyph = !bEmpty && !IconTex && !Name.IsEmpty();
			Glyphs[i]->SetText(bShowGlyph
				? FText::FromString(Name.Left(1)) : FText::GetEmpty());
			Glyphs[i]->SetVisibility(bShowGlyph
				? ESlateVisibility::HitTestInvisible : ESlateVisibility::Collapsed);
		}
		if (Labels.IsValidIndex(i) && Labels[i])
		{
			if (bEmpty)
			{
				Labels[i]->SetText(FText::GetEmpty());
			}
			else
			{
				FString Text = FString::Printf(TEXT("%s\n×%d"), *Name, Stack.Count);
				if (Stack.HasDurability())
				{
					Text += FString::Printf(TEXT("\n耐久 %.0f"), Stack.Durability);
				}
				Labels[i]->SetText(FText::FromString(Text));
			}
		}
		if (FreshnessLabels.IsValidIndex(i) && FreshnessLabels[i])
		{
			// 食物腐败小字（口径同背包格标色）：箱格查箱内新鲜度、
			// 背包格查背包档位；不新鲜病黄、腐败锈橙，新鲜/非
			// 易腐/无新鲜度数据（未登记箱、组件缺席）不标色。
			ELDFoodFreshnessBand Band = ELDFoodFreshnessBand::NotPerishable;
			if (!bEmpty && bChestSide && BoundCellar)
			{
				// 地窖格新鲜度住地窖平行数组（腐败组件未登记
				// 地窖），查地窖 GetSlotBand（内部惰性结算）
				Band = BoundCellar->GetSlotBand(i);
			}
			else if (!bEmpty && Spoilage)
			{
				Band = bChestSide
					? (BoundChest
						? Spoilage->BandForFreshness(
							Spoilage->GetChestSlotFreshness(BoundChest, i))
						: ELDFoodFreshnessBand::NotPerishable)
					: Spoilage->GetSlotBand(i);
			}
			if (Band == ELDFoodFreshnessBand::Stale)
			{
				FreshnessLabels[i]->SetText(FText::FromString(TEXT("不新鲜")));
				FreshnessLabels[i]->SetColorAndOpacity(
					FSlateColor(LDUIColors::InfectionMild));
				FreshnessLabels[i]->SetVisibility(ESlateVisibility::HitTestInvisible);
			}
			else if (Band == ELDFoodFreshnessBand::Spoiled)
			{
				FreshnessLabels[i]->SetText(FText::FromString(TEXT("腐败")));
				FreshnessLabels[i]->SetColorAndOpacity(
					FSlateColor(LDUIColors::RustAccent));
				FreshnessLabels[i]->SetVisibility(ESlateVisibility::HitTestInvisible);
			}
			else
			{
				FreshnessLabels[i]->SetText(FText::GetEmpty());
				FreshnessLabels[i]->SetVisibility(ESlateVisibility::Collapsed);
			}
		}
	}
}

void ULDStorageChestWidget::RefreshAll()
{
	if (!PanelBorder)
	{
		return; // 尚未构造（BindToPlayer/SetChest 早于构造）：构造时再刷
	}
	ALDStorageChest* BoundChest = Chest.Get();
	ALDRootCellar* BoundCellar = Cellar.Get();
	ULDInventoryComponent* Inventory = BoundInventory.Get();
	RebuildCellsIfNeeded(true, BoundCellar ? BoundCellar->GetSlots().Num()
		: (BoundChest ? BoundChest->GetSlots().Num() : 0));
	RebuildCellsIfNeeded(false, Inventory ? Inventory->GetSlots().Num() : 0);
	RefreshCells(true);
	RefreshCells(false);
	if (BoundCellar)
	{
		// 地窖标题/头行：保鲜倍率+最快腐败估算；破损红字
		// 保鲜失效（物品不丢、照常存取，修理恢复保鲜）
		const bool bBroken = BoundCellar->IsBroken();
		int32 FastestSlot = -1;
		const float FastestHours =
			BoundCellar->GetFastestSpoilingRemainingGameHours(FastestSlot);
		FString Header = FString::Printf(
			TEXT("地窖 %d/%d（点格取出）"),
			BoundCellar->GetUsedSlotCount(),
			FMath::Max(BoundCellar->SlotCount, 1));
		if (bBroken)
		{
			Header += TEXT(" · 地窖破损，保鲜失效（先修理）");
		}
		else
		{
			Header += FString::Printf(TEXT(" · 保鲜 ×%.2f"),
				BoundCellar->GetSpoilageRateMultiplier());
			if (FastestHours >= 0.f)
			{
				Header += FString::Printf(
					TEXT(" · 最快约 %.0f 游戏小时后腐败"), FastestHours);
			}
		}
		if (TitleText)
		{
			TitleText->SetText(FText::FromString(FString::Printf(
				TEXT("地窖（已用 %d/%d 格）"),
				BoundCellar->GetUsedSlotCount(),
				FMath::Max(BoundCellar->SlotCount, 1))));
			TitleText->SetColorAndOpacity(FSlateColor(bBroken
				? LDUIColors::RustAccent : LDUIColors::PaperText));
		}
		if (ChestHeaderText)
		{
			ChestHeaderText->SetText(FText::FromString(Header));
			ChestHeaderText->SetColorAndOpacity(FSlateColor(bBroken
				? LDUIColors::RustAccent : LDUIColors::AshYellow));
		}
	}
	else
	{
		if (TitleText)
		{
			TitleText->SetText(FText::FromString(BoundChest
				? FString::Printf(TEXT("储物箱（已用 %d/%d 格）"),
					BoundChest->GetUsedSlotCount(), FMath::Max(BoundChest->SlotCount, 1))
				: FString(TEXT("储物箱"))));
			TitleText->SetColorAndOpacity(FSlateColor(LDUIColors::PaperText));
		}
		if (ChestHeaderText)
		{
			ChestHeaderText->SetText(FText::FromString(BoundChest
				? FString::Printf(TEXT("储物箱 %d/%d（点格取出）"),
					BoundChest->GetUsedSlotCount(), FMath::Max(BoundChest->SlotCount, 1))
				: FString(TEXT("储物箱（点格取出）"))));
			ChestHeaderText->SetColorAndOpacity(FSlateColor(LDUIColors::AshYellow));
		}
	}
	if (BackpackHeaderText)
	{
		BackpackHeaderText->SetText(FText::FromString(Inventory
			? FString::Printf(TEXT("背包 %.1f/%.1f kg（点格存入）"),
				Inventory->CurrentWeight(), Inventory->MaxWeight)
			: FString(TEXT("背包（点格存入）"))));
	}
}

void ULDStorageChestWidget::SetStatus(const FString& Text, bool bError)
{
	if (StatusText)
	{
		StatusText->SetText(FText::FromString(Text));
		StatusText->SetColorAndOpacity(FSlateColor(
			bError ? LDUIColors::LowWarning : LDUIColors::MutedText));
	}
}

void ULDStorageChestWidget::PlayError()
{
	if (ULDAudioManager* Audio = ULDAudioManager::Get(this)) Audio->PlayUIError();
}

void ULDStorageChestWidget::PlayClick()
{
	if (ULDAudioManager* Audio = ULDAudioManager::Get(this)) Audio->PlayUIClick();
}

void ULDStorageChestWidget::HandleCloseClicked()
{
	PlayClick();
	OnClosed.Broadcast(); // HUD 收起面板并合盖（同背包/制作面板口径）
}

void ULDStorageChestWidget::HandleChestCellPressed()
{
	PendingChestSlot = -1;
	for (int32 i = 0; i < ChestCellButtons.Num(); ++i)
	{
		if (ChestCellButtons[i] && ChestCellButtons[i]->IsPressed())
		{
			PendingChestSlot = i;
			return;
		}
	}
}

void ULDStorageChestWidget::HandleChestCellClicked()
{
	const int32 Slot = PendingChestSlot;
	PendingChestSlot = -1;
	ALDStorageChest* BoundChest = Chest.Get();
	ALDRootCellar* BoundCellar = Cellar.Get();
	ULDInventoryComponent* Inventory = BoundInventory.Get();
	if ((!BoundChest && !BoundCellar) || !Inventory
		|| !ChestCellButtons.IsValidIndex(Slot))
	{
		PlayError();
		SetStatus(BoundCellar ? TEXT("地窖或背包未就绪，取出失败。")
			: TEXT("储物箱或背包未就绪，取出失败。"), true);
		return;
	}
	// 整格取出（Count=0）：满包/超重转 0 件且源格不动（不吞物）
	const int32 Moved = BoundCellar
		? BoundCellar->TransferToBackpack(Inventory, Slot, 0)
		: BoundChest->TransferToBackpack(Inventory, Slot, 0);
	if (Moved <= 0)
	{
		PlayError();
		SetStatus(BoundCellar ? TEXT("背包已满或超重，物品留在窖里。")
			: TEXT("背包已满或超重，物品留在箱里。"), true);
		return;
	}
	PlayClick();
	SetStatus(FString::Printf(TEXT("已取出 %d 件到背包。"), Moved), false);
	RefreshAll(); // 事件回刷之外再刷一次，保证状态行与格子同步
}

void ULDStorageChestWidget::HandleBackpackCellPressed()
{
	PendingBackpackSlot = -1;
	for (int32 i = 0; i < BackpackCellButtons.Num(); ++i)
	{
		if (BackpackCellButtons[i] && BackpackCellButtons[i]->IsPressed())
		{
			PendingBackpackSlot = i;
			return;
		}
	}
}

void ULDStorageChestWidget::HandleBackpackCellClicked()
{
	const int32 Slot = PendingBackpackSlot;
	PendingBackpackSlot = -1;
	ALDStorageChest* BoundChest = Chest.Get();
	ALDRootCellar* BoundCellar = Cellar.Get();
	ULDInventoryComponent* Inventory = BoundInventory.Get();
	if ((!BoundChest && !BoundCellar) || !Inventory
		|| !BackpackCellButtons.IsValidIndex(Slot))
	{
		PlayError();
		SetStatus(BoundCellar ? TEXT("地窖或背包未就绪，存入失败。")
			: TEXT("储物箱或背包未就绪，存入失败。"), true);
		return;
	}
	// 整格存入（Count=0）：满仓转 0 件且背包格不动（不吞物）；
	// 部分可容纳只转可容纳部分，余量留背包格（仓储侧保证）
	const int32 Moved = BoundCellar
		? BoundCellar->TransferToCellar(Inventory, Slot, 0)
		: BoundChest->TransferToChest(Inventory, Slot, 0);
	if (Moved <= 0)
	{
		PlayError();
		SetStatus(BoundCellar ? TEXT("地窖已满，物品留在背包里。")
			: TEXT("储物箱已满，物品留在背包里。"), true);
		return;
	}
	PlayClick();
	SetStatus(FString::Printf(BoundCellar
		? TEXT("已存入 %d 件到地窖。") : TEXT("已存入 %d 件到储物箱。"),
		Moved), false);
	RefreshAll();
}

void ULDStorageChestWidget::HandleChestContentsChanged(ALDStorageChest* /*ChangedChest*/)
{
	RefreshAll();
}

void ULDStorageChestWidget::HandleCellarContentsChanged(ALDRootCellar* /*ChangedCellar*/)
{
	RefreshAll();
}

void ULDStorageChestWidget::HandleCellarFreshnessBandChanged(
	ALDRootCellar* /*ChangedCellar*/, int32 /*SlotIndex*/, FName /*ItemId*/,
	ELDFoodFreshnessBand /*OldBand*/, ELDFoodFreshnessBand /*NewBand*/)
{
	RefreshAll(); // 窖格档位跨越回刷标色（静默，不弹窗）
}

void ULDStorageChestWidget::HandleInventoryChanged()
{
	RefreshAll();
}

void ULDStorageChestWidget::HandleFreshnessBandChanged(AActor* Container,
	int32 /*SlotIndex*/, FName /*ItemId*/,
	ELDFoodFreshnessBand /*OldBand*/, ELDFoodFreshnessBand /*NewBand*/)
{
	// 背包档位变化刷右栏、本箱变化刷左栏；他箱变化不刷。
	if (Container && Container != Chest.Get()) return;
	RefreshAll();
}

#include "UI/LDDogSaddlebagWidget.h"
#include "Audio/LDAudioManager.h"
#include "LDPlayerCharacter.h"
#include "Styling/SlateColor.h"
#include "Styling/SlateTypes.h"
#include "Systems/LDFoodSpoilageComponent.h" // 腐败标色档位查询/委托
#include "Systems/LDInventoryComponent.h"
#include "Systems/LDItemTypes.h"
#include "UI/LDUICommon.h"
#include "Kismet/GameplayStatics.h"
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
// 尺寸（设计单位，横屏手指口径；面板 1400×880 由 HUD 落位，
// 与储物箱面板同规格）。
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

// 分类色块（图标底衬/未导入图标时回退，与背包/储物箱格同色值；
// 此处复制小逻辑，不动既有面板文件）：全部压饱和的末世色。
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

FString ItemDisplayName(FName ItemId, const UDataTable* Table)
{
	const FLDItemDef* Def = LDItems::FindDef(ItemId, Table);
	return (Def && !Def->DisplayName.IsEmpty())
		? Def->DisplayName.ToString() : ItemId.ToString();
}
} // namespace

ELDDogSaddlebagAccess ULDDogSaddlebagWidget::CheckAccess(
	ALDPlayerCharacter* Player, ALDCompanionDog*& OutDog, FString& OutReason)
{
	OutDog = nullptr;
	OutReason.Reset();
	if (!Player)
	{
		OutReason = TEXT("未找到伙伴犬");
		return ELDDogSaddlebagAccess::NoDog;
	}
	// 全图一只犬：打开/点格时查一次（不轮询），同背包面板口径
	TArray<AActor*> Dogs;
	UGameplayStatics::GetAllActorsOfClass(Player,
		ALDCompanionDog::StaticClass(), Dogs);
	for (AActor* Actor : Dogs)
	{
		ALDCompanionDog* Dog = Cast<ALDCompanionDog>(Actor);
		if (Dog && !Dog->IsActorBeingDestroyed() && Dog->Gear)
		{
			OutDog = Dog;
			break;
		}
	}
	if (!OutDog)
	{
		OutReason = TEXT("未找到伙伴犬");
		return ELDDogSaddlebagAccess::NoDog;
	}
	if (!OutDog->IsAdopted())
	{
		OutReason = TEXT("还没收服伙伴犬，先喂食收服它");
		return ELDDogSaddlebagAccess::NotAdopted;
	}
	if (OutDog->IsDowned())
	{
		OutReason = TEXT("伙伴犬倒地了，先喂食救起它再开鞍袋");
		return ELDDogSaddlebagAccess::Downed;
	}
	const FLDEquippedDogGear Bag =
		OutDog->Gear->GetEquippedGear(ELDDogGearSlot::Saddlebag);
	if (Bag.IsEmpty())
	{
		OutReason = TEXT("伙伴犬还没装鞍袋，在背包里选中鞍袋「给犬装备」");
		return ELDDogSaddlebagAccess::NoSaddlebag;
	}
	// 超距判定在损坏判定之前：犬不在身边时连取出也够不着
	const float DistanceCm = FVector::Dist(
		Player->GetActorLocation(), OutDog->GetActorLocation());
	if (DistanceCm > MaxAccessDistanceCm)
	{
		OutReason = OutDog->GetMode() == ELDCompanionDogMode::Stay
			? TEXT("伙伴犬在营地待命，离得太远够不着鞍袋")
			: TEXT("伙伴犬不在身边，靠近它再开鞍袋");
		return ELDDogSaddlebagAccess::TooFar;
	}
	if (Bag.IsBroken())
	{
		if (OutDog->Gear->GetStorageUsedSlots() <= 0)
		{
			OutReason = TEXT("鞍袋已损坏且是空的，修理或换一个再用");
			return ELDDogSaddlebagAccess::BrokenEmpty;
		}
		OutReason = TEXT("鞍袋已损坏：只能取出、不能存入");
		return ELDDogSaddlebagAccess::WithdrawOnly;
	}
	return ELDDogSaddlebagAccess::Ok;
}

void ULDDogSaddlebagWidget::NativeConstruct()
{
	Super::NativeConstruct();
	// 根不吃触摸：面板吃，空白穿透到摇杆/视角（不暂停游戏，
	// 跟随背包/储物箱面板惯例）。
	SetVisibility(ESlateVisibility::SelfHitTestInvisible);
	BuildFallbackIfNeeded();
	if (BtnClose) BtnClose->OnClicked.AddUniqueDynamic(this, &ULDDogSaddlebagWidget::HandleCloseClicked);
	RefreshAll();
}

void ULDDogSaddlebagWidget::NativeDestruct()
{
	// HUD 销毁时解绑，不留悬空委托。
	CloseSession();
	UnbindDelegates();
	Super::NativeDestruct();
}

void ULDDogSaddlebagWidget::BuildFallbackIfNeeded()
{
	if (!WidgetTree || PanelBorder)
	{
		return;
	}

	UCanvasPanel* Root = WidgetTree->ConstructWidget<UCanvasPanel>(
		UCanvasPanel::StaticClass(), TEXT("DogSaddlebagRoot"));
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

	// 标题行：伙伴犬鞍袋（已用 x/8 格，RefreshAll 回填）+ 关闭
	UHorizontalBox* Header = WidgetTree->ConstructWidget<UHorizontalBox>(UHorizontalBox::StaticClass());
	TitleText = MakeText(WidgetTree, TEXT("伙伴犬鞍袋"), LDUIColors::PaperText, 44.f);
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

	// 主体两栏：左鞍袋格、右背包格，各自标题 + 滚动网格
	// （鞍袋 8/14 格、背包 40 格，同储物箱面板口径）。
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
	UTextBlock* SaddlebagHeader = nullptr;
	UUniformGridPanel* SaddlebagGridRaw = nullptr;
	UVerticalBox* SaddlebagColumn = MakeColumn(TEXT("鞍袋（点格取出）"),
		SaddlebagHeader, SaddlebagGridRaw, TEXT("SaddlebagGrid"));
	SaddlebagHeaderText = SaddlebagHeader;
	SaddlebagGrid = SaddlebagGridRaw;
	if (UHorizontalBoxSlot* S = Body->AddChildToHorizontalBox(SaddlebagColumn))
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
		TEXT("点背包格存入整格，点鞍袋格取出整格。"),
		LDUIColors::MutedText, 30.f, ETextJustify::Center);
	AddContentRow(StatusText.Get(), false, 12.f);
}

void ULDDogSaddlebagWidget::BindToPlayer(ALDPlayerCharacter* InPlayer)
{
	Player = InPlayer;
	ULDInventoryComponent* NewInventory = InPlayer ? InPlayer->InventoryComp : nullptr;
	if (BoundInventory.Get() != NewInventory)
	{
		if (ULDInventoryComponent* Old = BoundInventory.Get())
		{
			Old->OnInventoryChanged.RemoveDynamic(this, &ULDDogSaddlebagWidget::HandleInventoryChanged);
		}
		if (NewInventory)
		{
			NewInventory->OnInventoryChanged.AddUniqueDynamic(this, &ULDDogSaddlebagWidget::HandleInventoryChanged);
		}
		BoundInventory = NewInventory;
	}
	// 腐败标色接线：绑主角腐败组件档位委托（换玩家先解旧；
	// 重复绑同一玩家 AddUnique 防重复，同储物箱面板口径）。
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
				this, &ULDDogSaddlebagWidget::HandleFreshnessBandChanged);
		}
		BoundFoodSpoilage = NewSpoilage;
	}
	if (NewSpoilage)
	{
		NewSpoilage->OnFreshnessBandChanged.AddUniqueDynamic(
			this, &ULDDogSaddlebagWidget::HandleFreshnessBandChanged);
	}
	RefreshAll();
}

void ULDDogSaddlebagWidget::SetDog(ALDCompanionDog* InDog)
{
	if (Dog.Get() != InDog)
	{
		UnbindDogDelegates();
		Dog = InDog;
		if (InDog && InDog->Gear)
		{
			// 打开面板即登记鞍袋进腐败组件（兜底 BeginPlay/
			// 存档登记漏登，归一化+结算启表，幂等）
			if (ULDFoodSpoilageComponent* Spoilage = BoundFoodSpoilage.Get())
			{
				Spoilage->RegisterSaddlebag(InDog->Gear);
			}
			InDog->Gear->OnDogStorageChanged.AddUniqueDynamic(
				this, &ULDDogSaddlebagWidget::HandleDogStorageChanged);
			InDog->Gear->OnDogGearChanged.AddUniqueDynamic(
				this, &ULDDogSaddlebagWidget::HandleDogGearChanged);
			InDog->OnStateChanged.AddUniqueDynamic(
				this, &ULDDogSaddlebagWidget::HandleDogStateChanged);
		}
	}
	// 打开时状态行按可用性给说明（损坏仅取出先说清）
	ALDCompanionDog* FoundDog = nullptr;
	FString Reason;
	const ELDDogSaddlebagAccess Access = CheckAccess(Player.Get(), FoundDog, Reason);
	SetStatus(Access == ELDDogSaddlebagAccess::WithdrawOnly
		? Reason
		: FString(TEXT("点背包格存入整格，点鞍袋格取出整格。")),
		Access == ELDDogSaddlebagAccess::WithdrawOnly);
	RefreshAll();
}

void ULDDogSaddlebagWidget::CloseSession()
{
	UnbindDogDelegates();
	Dog.Reset();
	PendingSaddlebagSlot = -1;
	PendingBackpackSlot = -1;
}

void ULDDogSaddlebagWidget::UnbindDogDelegates()
{
	if (ALDCompanionDog* OldDog = Dog.Get())
	{
		if (OldDog->Gear)
		{
			OldDog->Gear->OnDogStorageChanged.RemoveDynamic(
				this, &ULDDogSaddlebagWidget::HandleDogStorageChanged);
			OldDog->Gear->OnDogGearChanged.RemoveDynamic(
				this, &ULDDogSaddlebagWidget::HandleDogGearChanged);
		}
		OldDog->OnStateChanged.RemoveDynamic(
			this, &ULDDogSaddlebagWidget::HandleDogStateChanged);
	}
}

void ULDDogSaddlebagWidget::UnbindDelegates()
{
	if (ULDInventoryComponent* Old = BoundInventory.Get())
	{
		Old->OnInventoryChanged.RemoveDynamic(this, &ULDDogSaddlebagWidget::HandleInventoryChanged);
	}
	BoundInventory.Reset();
	if (ULDFoodSpoilageComponent* Old = BoundFoodSpoilage.Get())
	{
		Old->OnFreshnessBandChanged.RemoveDynamic(
			this, &ULDDogSaddlebagWidget::HandleFreshnessBandChanged);
	}
	BoundFoodSpoilage.Reset();
}

void ULDDogSaddlebagWidget::RebuildCellsIfNeeded(bool bSaddlebagSide, int32 SlotCount)
{
	UUniformGridPanel* Grid = bSaddlebagSide ? SaddlebagGrid.Get() : BackpackGrid.Get();
	TArray<TObjectPtr<UButton>>& Buttons = bSaddlebagSide ? SaddlebagCellButtons : BackpackCellButtons;
	TArray<TObjectPtr<UBorder>>& Swatches = bSaddlebagSide ? SaddlebagCellSwatches : BackpackCellSwatches;
	TArray<TObjectPtr<UImage>>& Icons = bSaddlebagSide ? SaddlebagCellIcons : BackpackCellIcons;
	TArray<TObjectPtr<UTextBlock>>& Glyphs = bSaddlebagSide ? SaddlebagCellGlyphLabels : BackpackCellGlyphLabels;
	TArray<TObjectPtr<UTextBlock>>& Labels = bSaddlebagSide ? SaddlebagCellLabels : BackpackCellLabels;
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
	if (bSaddlebagSide)
	{
		SaddlebagCellFreshnessLabels.Reset();
	}
	else
	{
		BackpackCellFreshnessLabels.Reset();
	}

	const int32 Columns = FMath::Max(1, GridColumns);
	for (int32 i = 0; i < SlotCount; ++i)
	{
		UButton* Btn = WidgetTree->ConstructWidget<UButton>(
			UButton::StaticClass(),
			*FString::Printf(bSaddlebagSide ? TEXT("SaddlebagCell_%d") : TEXT("BackpackCell_%d"), i));
		Btn->SetBackgroundColor(LDUIColors::ButtonNormal);
		// 格内：分类色块上方叠物品图标（Overlay 三层：色块/图标/
		// 首字）+ 中文名/数量/耐久文字，与储物箱格同范式。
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
		{
			// 腐败小字行（格底，两栏同口径）：无标记时
			// Collapsed 不占高；鞍袋格 v31 起有新鲜度数据，
			// 与背包格同建此行同标色。
			UTextBlock* FreshnessLabel = MakeText(WidgetTree, TEXT(""),
				LDUIColors::MutedText, 22.f, ETextJustify::Center);
			FreshnessLabel->SetVisibility(ESlateVisibility::Collapsed);
			if (UVerticalBoxSlot* S = Cell->AddChildToVerticalBox(FreshnessLabel))
			{
				S->SetSize(FSlateChildSize(ESlateSizeRule::Automatic));
			}
			(bSaddlebagSide ? SaddlebagCellFreshnessLabels
				: BackpackCellFreshnessLabels).Add(FreshnessLabel);
		}
		Btn->SetContent(Cell);
		if (bSaddlebagSide)
		{
			Btn->OnPressed.AddUniqueDynamic(this, &ULDDogSaddlebagWidget::HandleSaddlebagCellPressed);
			Btn->OnClicked.AddUniqueDynamic(this, &ULDDogSaddlebagWidget::HandleSaddlebagCellClicked);
		}
		else
		{
			Btn->OnPressed.AddUniqueDynamic(this, &ULDDogSaddlebagWidget::HandleBackpackCellPressed);
			Btn->OnClicked.AddUniqueDynamic(this, &ULDDogSaddlebagWidget::HandleBackpackCellClicked);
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
	}
}

void ULDDogSaddlebagWidget::RefreshCells(bool bSaddlebagSide)
{
	ALDCompanionDog* BoundDog = Dog.Get();
	ULDDogGearComponent* Gear = BoundDog ? BoundDog->Gear : nullptr;
	ULDInventoryComponent* Inventory = BoundInventory.Get();
	const TArray<FLDItemStack> Slots = bSaddlebagSide
		? (Gear ? Gear->GetStorageSlots() : TArray<FLDItemStack>())
		: (Inventory ? Inventory->GetSlots() : TArray<FLDItemStack>());
	const UDataTable* Table = Inventory ? Inventory->ItemTable : nullptr;
	TArray<TObjectPtr<UButton>>& Buttons = bSaddlebagSide ? SaddlebagCellButtons : BackpackCellButtons;
	TArray<TObjectPtr<UBorder>>& Swatches = bSaddlebagSide ? SaddlebagCellSwatches : BackpackCellSwatches;
	TArray<TObjectPtr<UImage>>& Icons = bSaddlebagSide ? SaddlebagCellIcons : BackpackCellIcons;
	TArray<TObjectPtr<UTextBlock>>& Glyphs = bSaddlebagSide ? SaddlebagCellGlyphLabels : BackpackCellGlyphLabels;
	TArray<TObjectPtr<UTextBlock>>& Labels = bSaddlebagSide ? SaddlebagCellLabels : BackpackCellLabels;
	ULDFoodSpoilageComponent* Spoilage = BoundFoodSpoilage.Get();

	for (int32 i = 0; i < Buttons.Num(); ++i)
	{
		const FLDItemStack Stack = Slots.IsValidIndex(i) ? Slots[i] : FLDItemStack();
		const bool bEmpty = Stack.IsEmpty();
		const FLDItemDef* Def = bEmpty ? nullptr : LDItems::FindDef(Stack.ItemId, Table);
		const FString Name = bEmpty ? FString()
			: ItemDisplayName(Stack.ItemId, Table);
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
		{
			// 食物腐败小字（两栏同口径）：背包格查背包档位、
			// 鞍袋格查鞍袋档位；不新鲜病黄、腐败锈橙，新鲜/
			// 非易腐不标色。事件驱动刷新，无 Tick 轮询。
			TArray<TObjectPtr<UTextBlock>>& FreshnessLabels =
				bSaddlebagSide ? SaddlebagCellFreshnessLabels
					: BackpackCellFreshnessLabels;
			if (FreshnessLabels.IsValidIndex(i) && FreshnessLabels[i])
			{
				const ELDFoodFreshnessBand Band = (!bEmpty && Spoilage)
					? (bSaddlebagSide
						? Spoilage->GetSaddlebagSlotBand(Gear, i)
						: Spoilage->GetSlotBand(i))
					: ELDFoodFreshnessBand::NotPerishable;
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
}

void ULDDogSaddlebagWidget::RefreshAll()
{
	if (!PanelBorder)
	{
		return; // 尚未构造（BindToPlayer/SetDog 早于构造）：构造时再刷
	}
	ALDCompanionDog* BoundDog = Dog.Get();
	ULDDogGearComponent* Gear = BoundDog ? BoundDog->Gear : nullptr;
	ULDInventoryComponent* Inventory = BoundInventory.Get();
	// 鞍袋显示格数：容量随档位（8/14）；损坏时容量为 0，
	// 显示滞留格数（GetStorageSlots 长度），取出照常可见。
	const int32 Capacity = Gear ? Gear->GetStorageCapacity() : 0;
	const int32 DisplaySlots = Gear
		? FMath::Max(Capacity, Gear->GetStorageSlots().Num()) : 0;
	RebuildCellsIfNeeded(true, DisplaySlots);
	RebuildCellsIfNeeded(false, Inventory ? Inventory->GetSlots().Num() : 0);
	RefreshCells(true);
	RefreshCells(false);
	const FLDEquippedDogGear Bag = Gear
		? Gear->GetEquippedGear(ELDDogGearSlot::Saddlebag)
		: FLDEquippedDogGear();
	const int32 Used = Gear ? Gear->GetStorageUsedSlots() : 0;
	if (TitleText)
	{
		TitleText->SetText(FText::FromString(Gear && !Bag.IsEmpty()
			? FString::Printf(TEXT("伙伴犬鞍袋（%s，已用 %d/%d 格%s）"),
				*ItemDisplayName(Bag.ItemId,
					Inventory ? Inventory->ItemTable : nullptr),
				Used, FMath::Max(Capacity, DisplaySlots),
				Bag.IsBroken() ? TEXT("，已损坏·仅取出") : TEXT(""))
			: FString(TEXT("伙伴犬鞍袋"))));
	}
	if (SaddlebagHeaderText)
	{
		SaddlebagHeaderText->SetText(FText::FromString(Gear
			? FString::Printf(TEXT("鞍袋 %d/%d（点格取出）"),
				Used, FMath::Max(Capacity, DisplaySlots))
			: FString(TEXT("鞍袋（点格取出）"))));
	}
	if (BackpackHeaderText)
	{
		BackpackHeaderText->SetText(FText::FromString(Inventory
			? FString::Printf(TEXT("背包 %.1f/%.1f kg（点格存入）"),
				Inventory->CurrentWeight(), Inventory->MaxWeight)
			: FString(TEXT("背包（点格存入）"))));
	}
}

void ULDDogSaddlebagWidget::SetStatus(const FString& Text, bool bError)
{
	if (StatusText)
	{
		StatusText->SetText(FText::FromString(Text));
		StatusText->SetColorAndOpacity(FSlateColor(
			bError ? LDUIColors::LowWarning : LDUIColors::MutedText));
	}
}

void ULDDogSaddlebagWidget::PlayError()
{
	if (ULDAudioManager* Audio = ULDAudioManager::Get(this)) Audio->PlayUIError();
}

void ULDDogSaddlebagWidget::PlayClick()
{
	if (ULDAudioManager* Audio = ULDAudioManager::Get(this)) Audio->PlayUIClick();
}

bool ULDDogSaddlebagWidget::EnsureAccessForAction(bool bForDeposit)
{
	ALDCompanionDog* FoundDog = nullptr;
	FString Reason;
	const ELDDogSaddlebagAccess Access =
		CheckAccess(Player.Get(), FoundDog, Reason);
	if (Access == ELDDogSaddlebagAccess::Ok)
	{
		return true;
	}
	if (Access == ELDDogSaddlebagAccess::WithdrawOnly && !bForDeposit)
	{
		return true; // 损坏仅取出：取出照常
	}
	PlayError();
	switch (Access)
	{
	case ELDDogSaddlebagAccess::NoDog:
	case ELDDogSaddlebagAccess::NotAdopted:
	case ELDDogSaddlebagAccess::Downed:
	case ELDDogSaddlebagAccess::TooFar:
		// 犬不在身边/倒地：面板失去对象，HUD 关面板+Toast 分因
		OnAccessLost.Broadcast(FText::FromString(Reason));
		break;
	default:
		// 未装鞍袋/损坏取空/损坏存入：面板不关，状态行说明
		SetStatus(Reason, true);
		RefreshAll();
		break;
	}
	return false;
}

void ULDDogSaddlebagWidget::HandleCloseClicked()
{
	PlayClick();
	OnClosed.Broadcast(); // HUD 收起面板并解绑（同储物箱口径）
}

void ULDDogSaddlebagWidget::HandleSaddlebagCellPressed()
{
	PendingSaddlebagSlot = -1;
	for (int32 i = 0; i < SaddlebagCellButtons.Num(); ++i)
	{
		if (SaddlebagCellButtons[i] && SaddlebagCellButtons[i]->IsPressed())
		{
			PendingSaddlebagSlot = i;
			return;
		}
	}
}

void ULDDogSaddlebagWidget::HandleSaddlebagCellClicked()
{
	const int32 Slot = PendingSaddlebagSlot;
	PendingSaddlebagSlot = -1;
	ALDCompanionDog* BoundDog = Dog.Get();
	ULDDogGearComponent* Gear = BoundDog ? BoundDog->Gear : nullptr;
	ULDInventoryComponent* Inventory = BoundInventory.Get();
	if (!Gear || !Inventory || !SaddlebagCellButtons.IsValidIndex(Slot))
	{
		PlayError();
		SetStatus(TEXT("鞍袋或背包未就绪，取出失败。"), true);
		return;
	}
	if (!EnsureAccessForAction(false))
	{
		return;
	}
	const FLDItemStack Stack = Gear->GetStorageSlot(Slot);
	if (Stack.IsEmpty())
	{
		RefreshAll();
		return;
	}
	const FString Name = ItemDisplayName(Stack.ItemId, Inventory->ItemTable);
	if (Stack.HasDurability() && Stack.Count == 1)
	{
		// 带耐久单件整件取出：先入包成功再清鞍袋格（鞍袋损坏
		// 时无法把物品塞回去，先清格有吞物风险）；满包/超重
		// 入包失败则鞍袋格不动（不吞物）。
		if (Stack.Durability <= 0.f)
		{
			PlayError();
			SetStatus(FString::Printf(TEXT("%s 已损坏，取不回背包。"), *Name), true);
			return;
		}
		if (!Inventory->AddItemWithDurability(Stack.ItemId, Stack.Durability))
		{
			PlayError();
			SetStatus(TEXT("背包已满或超重，物品留在鞍袋里。"), true);
			return;
		}
		FName TakenId = NAME_None;
		int32 TakenCount = 0;
		float TakenDurability = -1.f;
		Gear->TakeFromStorageSlot(Slot, 0, TakenId, TakenCount, TakenDurability);
		PlayClick();
		SetStatus(FString::Printf(TEXT("已取出 %s 到背包。"), *Name), false);
		RefreshAll();
		return;
	}
	// 普通堆整格取出：只转背包可容纳部分，余量留鞍袋格
	// （满包转 0 件且鞍袋格不动，不吞物、不进溢出暂存）。
	// 容量预检/合并按源格新鲜度档（跨档堆余量不计，取出
	// 不洗白、不污染背包新鲜堆，同储物箱互转口径）。
	ULDFoodSpoilageComponent* Spoilage = BoundFoodSpoilage.Get();
	const float SourceFreshness = Gear->GetStorageSlotFreshness(Slot);
	const bool bPerishableHandoff = SourceFreshness >= 0.f
		&& ULDFoodSpoilageComponent::IsPerishable(Stack.ItemId);
	const int32 Movable = FMath::Min(Stack.Count,
		Inventory->CapacityForWithFreshness(Stack.ItemId,
			bPerishableHandoff ? SourceFreshness : 100.f));
	if (Movable <= 0)
	{
		PlayError();
		SetStatus(TEXT("背包已满或超重，物品留在鞍袋里。"), true);
		return;
	}
	// 落格前快照背包格与旧新鲜度，落格后 diff 加权交接
	// （并入已有堆按旧/新件数加权，新开格即源新鲜度，
	// 同储物箱 TransferToBackpack 口径）
	TArray<FLDItemStack> BackpackBefore;
	TArray<float> BackpackFreshBefore;
	if (bPerishableHandoff && Spoilage)
	{
		BackpackBefore = Inventory->GetSlots();
		for (int32 i = 0; i < BackpackBefore.Num(); ++i)
		{
			BackpackFreshBefore.Add(Spoilage->GetSlotFreshness(i));
		}
	}
	FName TakenId = NAME_None;
	int32 TakenCount = 0;
	float TakenDurability = -1.f;
	float TakenFreshness = -1.f;
	if (!Gear->TakeFromStorageSlotWithFreshness(Slot, Movable,
		TakenId, TakenCount, TakenDurability, TakenFreshness)
		|| TakenCount <= 0)
	{
		PlayError();
		SetStatus(TEXT("取出失败，物品留在鞍袋里。"), true);
		RefreshAll();
		return;
	}
	const int32 Remaining = bPerishableHandoff
		? Inventory->AddItemWithFreshness(TakenId, TakenCount, TakenFreshness)
		: Inventory->AddItem(TakenId, TakenCount);
	if (bPerishableHandoff && Spoilage)
	{
		const TArray<FLDItemStack> BackpackAfter = Inventory->GetSlots();
		for (int32 i = 0; i < BackpackAfter.Num() && i < BackpackBefore.Num(); ++i)
		{
			if (BackpackAfter[i].ItemId != TakenId
				|| BackpackAfter[i].IsEmpty()) continue;
			const int32 OldCount = (BackpackBefore[i].ItemId == TakenId
				&& !BackpackBefore[i].IsEmpty()) ? BackpackBefore[i].Count : 0;
			const int32 Added = BackpackAfter[i].Count - OldCount;
			if (Added <= 0) continue;
			const float OldFresh = BackpackFreshBefore[i] >= 0.f
				? BackpackFreshBefore[i] : TakenFreshness;
			Spoilage->SetSlotFreshness(i,
				(OldFresh * OldCount + TakenFreshness * Added)
					/ FMath::Max(1, BackpackAfter[i].Count));
		}
	}
	if (Remaining > 0)
	{
		// 容量预检与入包之间状态被事件改动（异常路径）：余量
		// 带原新鲜度先试塞回鞍袋，塞不回（损坏）进溢出暂存，
		// 绝不丢物、不洗白。
		const int32 PutBack = Gear->AddToStorageWithFreshness(
			TakenId, Remaining, TakenFreshness);
		if (PutBack < Remaining)
		{
			Inventory->GrantItems(
				{ FLDItemAmount(TakenId, Remaining - PutBack) });
		}
	}
	const int32 Moved = TakenCount - Remaining;
	PlayClick();
	SetStatus(Moved < Stack.Count
		? FString::Printf(TEXT("已取出 %s ×%d，背包装不下的留在鞍袋里。"),
			*Name, Moved)
		: FString::Printf(TEXT("已取出 %s ×%d 到背包。"), *Name, Moved),
		false);
	RefreshAll();
}

void ULDDogSaddlebagWidget::HandleBackpackCellPressed()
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

void ULDDogSaddlebagWidget::HandleBackpackCellClicked()
{
	const int32 Slot = PendingBackpackSlot;
	PendingBackpackSlot = -1;
	ALDCompanionDog* BoundDog = Dog.Get();
	ULDDogGearComponent* Gear = BoundDog ? BoundDog->Gear : nullptr;
	ULDInventoryComponent* Inventory = BoundInventory.Get();
	if (!Gear || !Inventory || !BackpackCellButtons.IsValidIndex(Slot))
	{
		PlayError();
		SetStatus(TEXT("鞍袋或背包未就绪，存入失败。"), true);
		return;
	}
	if (!EnsureAccessForAction(true))
	{
		return;
	}
	const TArray<FLDItemStack> Slots = Inventory->GetSlots();
	if (!Slots.IsValidIndex(Slot) || Slots[Slot].IsEmpty())
	{
		RefreshAll();
		return;
	}
	const FLDItemStack Stack = Slots[Slot];
	const FString Name = ItemDisplayName(Stack.ItemId, Inventory->ItemTable);
	if (Stack.HasDurability() && Stack.Count == 1)
	{
		// 带耐久单件整件存入：先确认鞍袋有空格才动背包格，
		// 满袋返回且背包不动（不吞物，同储物箱口径）。
		const int32 Capacity = Gear->GetStorageCapacity();
		bool bHasEmptySlot = false;
		for (int32 i = 0; i < Capacity; ++i)
		{
			if (Gear->GetStorageSlot(i).IsEmpty())
			{
				bHasEmptySlot = true;
				break;
			}
		}
		if (!bHasEmptySlot)
		{
			PlayError();
			SetStatus(TEXT("鞍袋已满，物品留在背包里。"), true);
			return;
		}
		FName TakenId = NAME_None;
		float TakenDurability = -1.f;
		if (!Inventory->TakeOneFromSlot(Slot, TakenId, TakenDurability))
		{
			PlayError();
			SetStatus(TEXT("存入失败，物品留在背包里。"), true);
			RefreshAll();
			return;
		}
		if (!Gear->AddDurableItemToStorage(TakenId, TakenDurability))
		{
			// 空格在取出期间被事件占用（异常路径）：原样还回
			// 背包（装不下进溢出暂存），不丢物。脏数据下耐久
			// 输出 -1 时按无耐久单件返还（GrantItemWithDurability
			// 对 <=0 不返还不暂存，同储物箱互转口径）。
			if (TakenDurability > 0.f)
			{
				Inventory->GrantItemWithDurability(TakenId, TakenDurability);
			}
			else
			{
				Inventory->GrantItems({ FLDItemAmount(TakenId, 1) });
			}
			PlayError();
			SetStatus(TEXT("鞍袋已满，物品留在背包里。"), true);
			RefreshAll();
			return;
		}
		PlayClick();
		SetStatus(FString::Printf(TEXT("已存入 %s 到鞍袋。"), *Name), false);
		RefreshAll();
		return;
	}
	// 普通堆整格存入：只转鞍袋可容纳部分，余量留背包格
	// （满袋转 0 件且背包格不动，不吞物）。扣除只动点的这
	// 一格（RemoveFromSlot），不跨堆误扣快捷栏堆叠。存入
	// 带源格新鲜度精确交接（同档才合并、跨档另开格，存入
	// 不洗白，同储物箱互转口径）。
	ULDFoodSpoilageComponent* Spoilage = BoundFoodSpoilage.Get();
	const float SourceFreshness = Spoilage
		? Spoilage->GetSlotFreshness(Slot) : -1.f;
	const int32 Moved = Gear->AddToStorageWithFreshness(
		Stack.ItemId, Stack.Count, SourceFreshness);
	if (Moved <= 0)
	{
		PlayError();
		SetStatus(TEXT("鞍袋已满，物品留在背包里。"), true);
		return;
	}
	const int32 Removed = Inventory->RemoveFromSlot(Slot, Moved);
	if (Removed < Moved)
	{
		// 扣除不足（异常路径：格内容被事件改动）：多存的
		// 部分从鞍袋扣回，守恒不复制。
		Gear->TakeFromStorage(Stack.ItemId, Moved - Removed);
	}
	PlayClick();
	SetStatus(Removed < Stack.Count
		? FString::Printf(TEXT("已存入 %s ×%d，鞍袋装不下的留在背包里。"),
			*Name, Removed)
		: FString::Printf(TEXT("已存入 %s ×%d 到鞍袋。"), *Name, Removed),
		false);
	RefreshAll();
}

void ULDDogSaddlebagWidget::HandleDogStorageChanged()
{
	RefreshAll();
}

void ULDDogSaddlebagWidget::HandleDogGearChanged(ELDDogGearSlot /*Slot*/,
	FName /*OldItemId*/, FName /*NewItemId*/)
{
	RefreshAll();
}

void ULDDogSaddlebagWidget::HandleInventoryChanged()
{
	RefreshAll();
}

void ULDDogSaddlebagWidget::HandleFreshnessBandChanged(AActor* Container,
	int32 /*SlotIndex*/, FName /*ItemId*/,
	ELDFoodFreshnessBand /*OldBand*/, ELDFoodFreshnessBand /*NewBand*/)
{
	// 背包（Container 空）与鞍袋（Container = 绑定的犬）
	// 档位变化刷标色；储物箱变化与本面板无关不刷。
	if (Container && Container != Dog.Get()) return;
	RefreshAll();
}

void ULDDogSaddlebagWidget::HandleDogStateChanged(
	ELDCompanionDogState /*OldState*/, ELDCompanionDogState NewState)
{
	if (NewState == ELDCompanionDogState::Downed)
	{
		// 打开期间犬倒地：广播分因，HUD 关面板+Toast
		OnAccessLost.Broadcast(FText::FromString(
			TEXT("伙伴犬倒地了，先喂食救起它再开鞍袋")));
		return;
	}
	RefreshAll();
}

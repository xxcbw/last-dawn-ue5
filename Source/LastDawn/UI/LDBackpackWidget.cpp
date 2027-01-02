#include "UI/LDBackpackWidget.h"
#include "Audio/LDAudioManager.h"
#include "Combat/LDCombatComponent.h"
#include "Combat/LDWeaponBase.h"
#include "LDPlayerCharacter.h"
#include "Styling/SlateColor.h"
#include "Styling/SlateTypes.h"
#include "Systems/LDEquipmentComponent.h"
#include "Systems/LDFoodSpoilageComponent.h"
#include "Systems/LDInventoryComponent.h"
#include "Systems/LDItemTypes.h"
#include "Systems/LDDogGearComponent.h" // 犬装备条/给犬装备/鞍袋存取
#include "World/LDCompanionDog.h"
#include "Kismet/GameplayStatics.h"
#include "UI/LDUICommon.h"
#include "UI/LDWeaponModWidget.h"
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
#include "Components/PanelWidget.h"
#include "Components/ScrollBox.h"
#include "Components/Slider.h"
#include "Components/SizeBox.h"
#include "Components/TextBlock.h"
#include "Components/UniformGridPanel.h"
#include "Components/UniformGridSlot.h"
#include "Components/VerticalBox.h"
#include "Components/VerticalBoxSlot.h"

namespace
{
// 尺寸（设计单位，横屏手指口径；面板 1400×880 由 HUD 落位）。
constexpr float CellSize = 168.f;
constexpr float HeaderButtonHeight = 104.f;
constexpr float DetailWidth = 400.f;
constexpr float TargetButtonHeight = 88.f;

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

// 分类色块（图标底衬/未导入图标时回退）：全部压饱和的末世色。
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

FString CategoryText(ELDItemCategory Category)
{
	switch (Category)
	{
	case ELDItemCategory::Resource:   return TEXT("原材料");
	case ELDItemCategory::Consumable: return TEXT("消耗品");
	case ELDItemCategory::Tool:       return TEXT("工具/武器");
	case ELDItemCategory::BuildKit:   return TEXT("建造套件");
	case ELDItemCategory::QuestItem:  return TEXT("任务物品");
	case ELDItemCategory::Misc:       return TEXT("杂项");
	}
	return TEXT("杂项");
}

FString ArmorSlotText(int32 SlotIndex)
{
	switch (SlotIndex)
	{
	case 0: return TEXT("头");
	case 1: return TEXT("身");
	case 2: return TEXT("腿");
	}
	return TEXT("?");
}

// 物品显示名：定义表中文名优先，缺定义回退 Id（同详情口径）。
FString ItemDisplayName(FName ItemId, const UDataTable* Table)
{
	const FLDItemDef* Def = LDItems::FindDef(ItemId, Table);
	return (Def && !Def->DisplayName.IsEmpty())
		? Def->DisplayName.ToString() : ItemId.ToString();
}

FString QualityText(ELDItemQuality Quality)
{
	switch (Quality)
	{
	case ELDItemQuality::Common:    return TEXT("普通");
	case ELDItemQuality::Uncommon:  return TEXT("优良");
	case ELDItemQuality::Rare:      return TEXT("稀有");
	case ELDItemQuality::Epic:      return TEXT("史诗");
	case ELDItemQuality::Legendary: return TEXT("传说");
	}
	return TEXT("普通");
}

// ---- 分类筛选（只影响显示，不动背包数据）----
// 筛选下标：0 全部 / 1 食物水 / 2 医疗 / 3 材料 / 4 武器弹药 / 5 其他。
// 按 LDItemTypes 现有分类（ELDItemCategory 六类）映射，现有分类
// 没有食物/医疗、武器/弹药的细分，故在控件内按定义字段与 Id 前缀
// 二分（不改 LDItemTypes）：
// - 食物水：Consumable 且 RestoreFood>0 或 RestoreWater>0
//   （食料/烤食/净水/生熟肉鱼/草药茶/炖肉/鱼汤；炖肉鱼汤兼回血
//   也归这里，不在医疗重复出现）。
// - 医疗：Consumable 且不回饱食/水分（绷带/消毒绷带回血、
//   抗感染药剂/抗辐射片效果在各自系统、定义表回复字段为 0）。
// - 材料：Resource（木石废铁纤维草药等）+ BuildKit（建造套件）。
// - 武器弹药：Tool（现有分类即「工具/武器」，含石斧木棍火把、
//   护甲与武器配件，未细分前全归这里）+ Misc 中 Id 以 Ammo_
//   开头者（四种弹药在默认表为 Misc，Id 前缀是其唯一标记）。
// - 其他：QuestItem（任务物品）+ Misc 非弹药（旧世币/汽油桶）
//   + 未知定义（Def 为空的脏数据也归这里，保证筛选下仍找得到、
//   能选中丢弃清理，不会凭空消失）。
// 空格不属于任何分类，只在「全部」下显示（容量一眼可见）。
constexpr int32 FilterCount = 6;

FString FilterLabel(int32 FilterIndex)
{
	switch (FilterIndex)
	{
	case 1: return TEXT("食物水");
	case 2: return TEXT("医疗");
	case 3: return TEXT("材料");
	case 4: return TEXT("武器弹药");
	case 5: return TEXT("其他");
	default: return TEXT("全部");
	}
}

bool MatchesFilter(int32 FilterIndex, const FLDItemStack& Stack,
	const UDataTable* Table)
{
	if (FilterIndex == 0) return true; // 全部：含空格
	if (Stack.IsEmpty()) return false;
	const FLDItemDef* Def = LDItems::FindDef(Stack.ItemId, Table);
	if (!Def) return FilterIndex == 5; // 未知定义归「其他」
	switch (FilterIndex)
	{
	case 1: // 食物水
		return Def->Category == ELDItemCategory::Consumable
			&& (Def->RestoreFood > 0.f || Def->RestoreWater > 0.f);
	case 2: // 医疗
		return Def->Category == ELDItemCategory::Consumable
			&& Def->RestoreFood <= 0.f && Def->RestoreWater <= 0.f;
	case 3: // 材料
		return Def->Category == ELDItemCategory::Resource
			|| Def->Category == ELDItemCategory::BuildKit;
	case 4: // 武器弹药
		return Def->Category == ELDItemCategory::Tool
			|| (Def->Category == ELDItemCategory::Misc
				&& Stack.ItemId.ToString().StartsWith(TEXT("Ammo_")));
	case 5: // 其他
		return Def->Category == ELDItemCategory::QuestItem
			|| (Def->Category == ELDItemCategory::Misc
				&& !Stack.ItemId.ToString().StartsWith(TEXT("Ammo_")));
	default:
		return true;
	}
}
} // namespace

void ULDBackpackWidget::NativeConstruct()
{
	Super::NativeConstruct();
	// 根不吃触摸：面板吃，空白穿透到摇杆/视角（不暂停游戏，
	// 跟随制作/建造、设置面板惯例）。
	SetVisibility(ESlateVisibility::SelfHitTestInvisible);
	BuildFallbackIfNeeded();
	if (BtnClose) BtnClose->OnClicked.AddUniqueDynamic(this, &ULDBackpackWidget::HandleCloseClicked);
	if (BtnUse)   BtnUse->OnClicked.AddUniqueDynamic(this, &ULDBackpackWidget::HandleUseClicked);
	if (BtnEquip) BtnEquip->OnClicked.AddUniqueDynamic(this, &ULDBackpackWidget::HandleEquipClicked);
	if (BtnDiscardOne) BtnDiscardOne->OnClicked.AddUniqueDynamic(this, &ULDBackpackWidget::HandleDiscardOneClicked);
	if (BtnDiscardAll) BtnDiscardAll->OnClicked.AddUniqueDynamic(this, &ULDBackpackWidget::HandleDiscardAllClicked);
	if (BtnSplitHalf) BtnSplitHalf->OnClicked.AddUniqueDynamic(this, &ULDBackpackWidget::HandleSplitHalfClicked);
	if (BtnSplitMinus) BtnSplitMinus->OnClicked.AddUniqueDynamic(this, &ULDBackpackWidget::HandleSplitMinusClicked);
	if (BtnSplitPlus) BtnSplitPlus->OnClicked.AddUniqueDynamic(this, &ULDBackpackWidget::HandleSplitPlusClicked);
	if (SliderSplitAmount) SliderSplitAmount->OnValueChanged.AddUniqueDynamic(this, &ULDBackpackWidget::HandleSplitSliderChanged);
	if (BtnSplitConfirm) BtnSplitConfirm->OnClicked.AddUniqueDynamic(this, &ULDBackpackWidget::HandleSplitConfirmClicked);
	if (BtnSplitCancel) BtnSplitCancel->OnClicked.AddUniqueDynamic(this, &ULDBackpackWidget::HandleSplitCancelClicked);
	if (BtnWearArmor) BtnWearArmor->OnClicked.AddUniqueDynamic(this, &ULDBackpackWidget::HandleWearArmorClicked);
	if (BtnDogGearEquip) BtnDogGearEquip->OnClicked.AddUniqueDynamic(this, &ULDBackpackWidget::HandleDogGearEquipClicked);
	if (BtnDogStorageDeposit) BtnDogStorageDeposit->OnClicked.AddUniqueDynamic(this, &ULDBackpackWidget::HandleDogStorageDepositClicked);
	if (BtnDogStorageWithdraw) BtnDogStorageWithdraw->OnClicked.AddUniqueDynamic(this, &ULDBackpackWidget::HandleDogStorageWithdrawClicked);
	if (BtnEquipWeapon) BtnEquipWeapon->OnClicked.AddUniqueDynamic(this, &ULDBackpackWidget::HandleEquipWeaponClicked);
	if (BtnUnequipWeapon) BtnUnequipWeapon->OnClicked.AddUniqueDynamic(this, &ULDBackpackWidget::HandleUnequipWeaponClicked);
	if (BtnSort) BtnSort->OnClicked.AddUniqueDynamic(this, &ULDBackpackWidget::HandleSortClicked);
	if (BtnWeaponMod)
	{
		BtnWeaponMod->OnClicked.AddUniqueDynamic(this, &ULDBackpackWidget::HandleWeaponModClicked);
		EnsureWeaponModPanel(); // 内嵌改装面板预创建收起，点开即显
	}
	ResolveComponents(); // BindToPlayer 可能早于构造，这里补接委托
	RefreshAll();
}

void ULDBackpackWidget::NativeDestruct()
{
	UnbindDelegates();
	Super::NativeDestruct();
}

void ULDBackpackWidget::BuildFallbackIfNeeded()
{
	if (!WidgetTree)
	{
		return;
	}
	const bool bAllBound = PanelBorder && WeightText && BtnClose && SlotGrid
		&& DetailName && DetailBody && HotbarTargetBox && BtnUse && BtnEquip
		&& BtnDiscardOne && BtnDiscardAll && BtnSplitHalf && StatusText;
	if (bAllBound)
	{
		return;
	}

	UCanvasPanel* Root = WidgetTree->ConstructWidget<UCanvasPanel>(
		UCanvasPanel::StaticClass(), TEXT("BackpackRoot"));
	WidgetTree->RootWidget = Root;

	// 面板占满 HUD 给的矩形（建议 1400×880 居中，见头文件注释）。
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

	// 标题行：背包 + 负重 + 关闭
	UHorizontalBox* Header = WidgetTree->ConstructWidget<UHorizontalBox>(UHorizontalBox::StaticClass());
	UTextBlock* Title = MakeText(WidgetTree, TEXT("背包"), LDUIColors::PaperText, 44.f);
	if (UHorizontalBoxSlot* S = Header->AddChildToHorizontalBox(Title))
	{
		S->SetSize(FSlateChildSize(ESlateSizeRule::Automatic));
		S->SetVerticalAlignment(VAlign_Center);
		S->SetPadding(FMargin(0.f, 0.f, 32.f, 0.f));
	}
	WeightText = MakeText(WidgetTree, TEXT(""), LDUIColors::MutedText, 36.f);
	if (UHorizontalBoxSlot* S = Header->AddChildToHorizontalBox(WeightText))
	{
		S->SetSize(FSlateChildSize(ESlateSizeRule::Fill));
		S->SetVerticalAlignment(VAlign_Center);
	}
	// 改装入口：标题行内、关闭钮左侧（面板内部，不占 HUD 布局；
	// 打开内嵌改装面板全覆盖本面板，返回即回背包）
	BtnWeaponMod = MakeButton(WidgetTree, TEXT("BtnWeaponMod"), TEXT("改装"));
	if (UHorizontalBoxSlot* S = Header->AddChildToHorizontalBox(
		WrapSize(WidgetTree, BtnWeaponMod.Get(), 220.f, HeaderButtonHeight)))
	{
		S->SetSize(FSlateChildSize(ESlateSizeRule::Automatic));
		S->SetPadding(FMargin(12.f, 0.f, 0.f, 0.f));
	}
	// 整理入口：标题行内、改装钮与关闭钮之间（面板内部，
	// 一键整理全包，筛选状态下也整理全包，见 HandleSortClicked）
	BtnSort = MakeButton(WidgetTree, TEXT("BtnSort"), TEXT("整理"));
	if (UHorizontalBoxSlot* S = Header->AddChildToHorizontalBox(
		WrapSize(WidgetTree, BtnSort.Get(), 220.f, HeaderButtonHeight)))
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

	// 护甲条：头/身/腿三槽按钮（点已装备槽卸下）+ 总防御/减伤。
	// 面板内部一行（高 88 触屏口径），主体行 Fill 收缩让位，
	// 面板总高/落位不变，不挡右下战斗按钮与中间下方物品栏。
	UHorizontalBox* ArmorRow = WidgetTree->ConstructWidget<UHorizontalBox>(UHorizontalBox::StaticClass());
	UTextBlock* ArmorTitle = MakeText(WidgetTree, TEXT("护甲"), LDUIColors::PaperText, 36.f);
	if (UHorizontalBoxSlot* S = ArmorRow->AddChildToHorizontalBox(ArmorTitle))
	{
		S->SetSize(FSlateChildSize(ESlateSizeRule::Automatic));
		S->SetVerticalAlignment(VAlign_Center);
		S->SetPadding(FMargin(0.f, 0.f, 20.f, 0.f));
	}
	ArmorSlotBox = WidgetTree->ConstructWidget<UHorizontalBox>(
		UHorizontalBox::StaticClass(), TEXT("ArmorSlotBox"));
	if (UHorizontalBoxSlot* S = ArmorRow->AddChildToHorizontalBox(ArmorSlotBox.Get()))
	{
		S->SetSize(FSlateChildSize(ESlateSizeRule::Fill));
	}
	DefenseText = MakeText(WidgetTree, TEXT(""), LDUIColors::MutedText, 34.f);
	if (UHorizontalBoxSlot* S = ArmorRow->AddChildToHorizontalBox(DefenseText.Get()))
	{
		S->SetSize(FSlateChildSize(ESlateSizeRule::Automatic));
		S->SetVerticalAlignment(VAlign_Center);
		S->SetPadding(FMargin(24.f, 0.f, 0.f, 0.f));
	}
	AddContentRow(WrapSize(WidgetTree, ArmorRow, 0.f, TargetButtonHeight), false, 12.f);

	// 犬装备条：护甲条下，项圈/鞍袋/背心三槽（点已装备槽
	// 卸下）+ 打开鞍袋钮；主体行 Fill 收缩让位，面板总高/
	// 落位不变，不挡右下战斗按钮与中间下方物品栏。
	UHorizontalBox* DogGearRow = WidgetTree->ConstructWidget<UHorizontalBox>(UHorizontalBox::StaticClass());
	UTextBlock* DogGearTitle = MakeText(WidgetTree, TEXT("犬装备"), LDUIColors::PaperText, 36.f);
	if (UHorizontalBoxSlot* S = DogGearRow->AddChildToHorizontalBox(DogGearTitle))
	{
		S->SetSize(FSlateChildSize(ESlateSizeRule::Automatic));
		S->SetVerticalAlignment(VAlign_Center);
		S->SetPadding(FMargin(0.f, 0.f, 20.f, 0.f));
	}
	DogGearSlotBox = WidgetTree->ConstructWidget<UHorizontalBox>(
		UHorizontalBox::StaticClass(), TEXT("DogGearSlotBox"));
	if (UHorizontalBoxSlot* S = DogGearRow->AddChildToHorizontalBox(DogGearSlotBox.Get()))
	{
		S->SetSize(FSlateChildSize(ESlateSizeRule::Fill));
	}
	BtnDogStorageWithdraw = MakeButton(WidgetTree, TEXT("BtnDogStorageWithdraw"), TEXT("打开鞍袋"), 30.f);
	DogStorageWithdrawLabel = Cast<UTextBlock>(BtnDogStorageWithdraw->GetContent());
	if (UHorizontalBoxSlot* S = DogGearRow->AddChildToHorizontalBox(
		WrapSize(WidgetTree, BtnDogStorageWithdraw.Get(), 0.f, TargetButtonHeight)))
	{
		S->SetSize(FSlateChildSize(ESlateSizeRule::Fill));
		S->SetPadding(FMargin(12.f, 0.f, 0.f, 0.f));
	}
	AddContentRow(WrapSize(WidgetTree, DogGearRow, 0.f, TargetButtonHeight), false, 12.f);

	// 分类筛选行：护甲条下、主体行上，6 个分类钮由 C++ 生成进
	// FilterBox（RebuildFilterButtonsIfNeeded，触屏高 88 同护甲条）；
	// 主体行 Fill 收缩让位，面板总高/落位不变，不挡右下战斗按钮
	// 与屏幕中间正下方物品栏。筛选只切显示、不动数据。
	FilterBox = WidgetTree->ConstructWidget<UHorizontalBox>(
		UHorizontalBox::StaticClass(), TEXT("FilterBox"));
	AddContentRow(WrapSize(WidgetTree, FilterBox.Get(), 0.f, TargetButtonHeight),
		false, 12.f);

	// 主体行：左网格（滚动） + 右详情
	UHorizontalBox* Body = WidgetTree->ConstructWidget<UHorizontalBox>(UHorizontalBox::StaticClass());
	UScrollBox* GridScroll = WidgetTree->ConstructWidget<UScrollBox>(
		UScrollBox::StaticClass(), TEXT("GridScroll"));
	SlotGrid = WidgetTree->ConstructWidget<UUniformGridPanel>(
		UUniformGridPanel::StaticClass(), TEXT("SlotGrid"));
	SlotGrid->SetSlotPadding(FMargin(4.f));
	GridScroll->AddChild(SlotGrid);
	if (UHorizontalBoxSlot* S = Body->AddChildToHorizontalBox(GridScroll))
	{
		S->SetSize(FSlateChildSize(ESlateSizeRule::Fill));
	}

	UBorder* DetailBorder = WidgetTree->ConstructWidget<UBorder>(UBorder::StaticClass());
	DetailBorder->SetBrushColor(LDUIColors::PanelDark);
	DetailBorder->SetPadding(FMargin(20.f));
	UVerticalBox* Detail = WidgetTree->ConstructWidget<UVerticalBox>(UVerticalBox::StaticClass());
	DetailBorder->SetContent(Detail);
	auto AddDetailRow = [Detail](UWidget* Row, bool bFill, float TopPad)
	{
		if (UVerticalBoxSlot* S = Detail->AddChildToVerticalBox(Row))
		{
			S->SetSize(FSlateChildSize(bFill ? ESlateSizeRule::Fill : ESlateSizeRule::Automatic));
			S->SetPadding(FMargin(0.f, TopPad, 0.f, 0.f));
		}
	};
	DetailName = MakeText(WidgetTree, TEXT("未选中物品"), LDUIColors::PaperText, 42.f);
	AddDetailRow(DetailName.Get(), false, 0.f);
	DetailBody = MakeText(WidgetTree, TEXT("点选左侧格子查看详情。"),
		LDUIColors::MutedText, 32.f);
	AddDetailRow(DetailBody.Get(), true, 12.f);
	AddDetailRow(MakeText(WidgetTree, TEXT("装备到快捷栏格："),
		LDUIColors::MutedText, 30.f), false, 12.f);
	HotbarTargetBox = WidgetTree->ConstructWidget<UHorizontalBox>(
		UHorizontalBox::StaticClass(), TEXT("HotbarTargetBox"));
	AddDetailRow(WrapSize(WidgetTree, HotbarTargetBox.Get(), 0.f, TargetButtonHeight),
		false, 8.f);
	BtnUse = MakeButton(WidgetTree, TEXT("BtnUse"), TEXT("使用"));
	UseRow = WrapSize(WidgetTree, BtnUse.Get(), 0.f, HeaderButtonHeight);
	AddDetailRow(UseRow.Get(), false, 16.f);
	BtnEquip = MakeButton(WidgetTree, TEXT("BtnEquip"), TEXT("装备到快捷栏"));
	EquipRow = WrapSize(WidgetTree, BtnEquip.Get(), 0.f, HeaderButtonHeight);
	AddDetailRow(EquipRow.Get(), false, 12.f);
	// 穿戴护甲行：仅选中护甲物品时可用（RefreshDetail 控启用），
	// 与使用/装备行同高，详情正文 Fill 收缩，面板落位不变。
	BtnWearArmor = MakeButton(WidgetTree, TEXT("BtnWearArmor"), TEXT("穿戴护甲"));
	WearArmorRow = WrapSize(WidgetTree, BtnWearArmor.Get(), 0.f, HeaderButtonHeight);
	AddDetailRow(WearArmorRow.Get(), false, 12.f);
	// 给犬装备/存入鞍袋行：两钮各占半宽（同武器行口径），
	// 可用性由 RefreshDetail 按选中物品/犬鞍袋状态控。
	UHorizontalBox* DogGearButtonRow =
		WidgetTree->ConstructWidget<UHorizontalBox>(UHorizontalBox::StaticClass());
	BtnDogGearEquip = MakeButton(WidgetTree, TEXT("BtnDogGearEquip"), TEXT("给犬装备"), 32.f);
	BtnDogStorageDeposit = MakeButton(WidgetTree, TEXT("BtnDogStorageDeposit"), TEXT("存入鞍袋"), 32.f);
	if (UHorizontalBoxSlot* S = DogGearButtonRow->AddChildToHorizontalBox(
		WrapSize(WidgetTree, BtnDogGearEquip.Get(), 0.f, TargetButtonHeight)))
	{
		S->SetSize(FSlateChildSize(ESlateSizeRule::Fill));
	}
	if (UHorizontalBoxSlot* S = DogGearButtonRow->AddChildToHorizontalBox(
		WrapSize(WidgetTree, BtnDogStorageDeposit.Get(), 0.f, TargetButtonHeight)))
	{
		S->SetSize(FSlateChildSize(ESlateSizeRule::Fill));
		S->SetPadding(FMargin(12.f, 0.f, 0.f, 0.f));
	}
	DogGearActionRow = DogGearButtonRow;
	AddDetailRow(DogGearActionRow.Get(), false, 12.f);
	// 装备/卸下武器行：两钮各占半宽（同丢弃行口径），详情
	// 正文 Fill 收缩、面板落位不变；可用性由 RefreshDetail
	// 按选中物品是否已映射武器/当前槽是否物品装备武器控。
	UHorizontalBox* WeaponButtonRow =
		WidgetTree->ConstructWidget<UHorizontalBox>(UHorizontalBox::StaticClass());
	BtnEquipWeapon = MakeButton(WidgetTree, TEXT("BtnEquipWeapon"), TEXT("装备武器"), 32.f);
	BtnUnequipWeapon = MakeButton(WidgetTree, TEXT("BtnUnequipWeapon"), TEXT("卸下当前武器"), 32.f);
	if (UHorizontalBoxSlot* S = WeaponButtonRow->AddChildToHorizontalBox(
		WrapSize(WidgetTree, BtnEquipWeapon.Get(), 0.f, TargetButtonHeight)))
	{
		S->SetSize(FSlateChildSize(ESlateSizeRule::Fill));
	}
	if (UHorizontalBoxSlot* S = WeaponButtonRow->AddChildToHorizontalBox(
		WrapSize(WidgetTree, BtnUnequipWeapon.Get(), 0.f, TargetButtonHeight)))
	{
		S->SetSize(FSlateChildSize(ESlateSizeRule::Fill));
		S->SetPadding(FMargin(12.f, 0.f, 0.f, 0.f));
	}
	WeaponRow = WeaponButtonRow;
	AddDetailRow(WeaponRow.Get(), false, 12.f);
	// 丢弃行：两钮并排各占半宽（详情宽 400、单钮约 194，触屏够大；
	// 仍在面板中部，不压右下战斗区与底部物品栏）
	UHorizontalBox* DiscardRowBox = WidgetTree->ConstructWidget<UHorizontalBox>(UHorizontalBox::StaticClass());
	BtnDiscardOne = MakeButton(WidgetTree, TEXT("BtnDiscardOne"), TEXT("丢弃1个"), 32.f);
	BtnDiscardAll = MakeButton(WidgetTree, TEXT("BtnDiscardAll"), TEXT("丢弃全部"), 32.f);
	if (UHorizontalBoxSlot* S = DiscardRowBox->AddChildToHorizontalBox(
		WrapSize(WidgetTree, BtnDiscardOne.Get(), 0.f, TargetButtonHeight)))
	{
		S->SetSize(FSlateChildSize(ESlateSizeRule::Fill));
	}
	if (UHorizontalBoxSlot* S = DiscardRowBox->AddChildToHorizontalBox(
		WrapSize(WidgetTree, BtnDiscardAll.Get(), 0.f, TargetButtonHeight)))
	{
		S->SetSize(FSlateChildSize(ESlateSizeRule::Fill));
		S->SetPadding(FMargin(12.f, 0.f, 0.f, 0.f));
	}
	DiscardRow = DiscardRowBox;
	AddDetailRow(DiscardRowBox, false, 12.f);
	// 拆分行：与丢弃行同高（88），详情正文区为 Fill 自行收缩，
	// 面板总高与落位不变，不压右下战斗区与底部物品栏。点按打开
	// 数量选择器（默认一半），不再直接拆。
	BtnSplitHalf = MakeButton(WidgetTree, TEXT("BtnSplitHalf"), TEXT("拆分…"), 32.f);
	SplitRow = WrapSize(WidgetTree, BtnSplitHalf.Get(), 0.f, TargetButtonHeight);
	AddDetailRow(SplitRow.Get(), false, 12.f);

	// 拆分数量选择器（默认 Collapsed）：打开时与使用/装备/丢弃/
	// 拆分四行互换显隐，详情列总高不增、面板落位不变，仍在背包
	// 面板内，不挡右下战斗按钮与屏幕中间正下方物品栏。
	// 布局：数量文字 / [-][+] 步进 / 滑杆 / [确认拆分][取消]，
	// 触屏目标高 88（滑杆套 64 高 SizeBox，同设置面板口径）。
	SplitSelectorBox = WidgetTree->ConstructWidget<UVerticalBox>(
		UVerticalBox::StaticClass(), TEXT("SplitSelectorBox"));
	auto AddSelectorRow = [this](UWidget* Row, float TopPad)
	{
		if (UVerticalBoxSlot* S = SplitSelectorBox->AddChildToVerticalBox(Row))
		{
			S->SetSize(FSlateChildSize(ESlateSizeRule::Automatic));
			S->SetPadding(FMargin(0.f, TopPad, 0.f, 0.f));
		}
	};
	SplitAmountText = MakeText(WidgetTree, TEXT(""), LDUIColors::PaperText, 36.f,
		ETextJustify::Center);
	AddSelectorRow(WrapSize(WidgetTree, SplitAmountText.Get(), 0.f, 56.f), 0.f);
	UHorizontalBox* StepRow = WidgetTree->ConstructWidget<UHorizontalBox>(
		UHorizontalBox::StaticClass());
	BtnSplitMinus = MakeButton(WidgetTree, TEXT("BtnSplitMinus"), TEXT("-"), 44.f);
	BtnSplitPlus = MakeButton(WidgetTree, TEXT("BtnSplitPlus"), TEXT("+"), 44.f);
	if (UHorizontalBoxSlot* S = StepRow->AddChildToHorizontalBox(
		WrapSize(WidgetTree, BtnSplitMinus.Get(), 0.f, TargetButtonHeight)))
	{
		S->SetSize(FSlateChildSize(ESlateSizeRule::Fill));
	}
	if (UHorizontalBoxSlot* S = StepRow->AddChildToHorizontalBox(
		WrapSize(WidgetTree, BtnSplitPlus.Get(), 0.f, TargetButtonHeight)))
	{
		S->SetSize(FSlateChildSize(ESlateSizeRule::Fill));
		S->SetPadding(FMargin(12.f, 0.f, 0.f, 0.f));
	}
	AddSelectorRow(StepRow, 8.f);
	SliderSplitAmount = WidgetTree->ConstructWidget<USlider>(
		USlider::StaticClass(), TEXT("SliderSplitAmount"));
	SliderSplitAmount->SetMinValue(1.f);
	SliderSplitAmount->SetMaxValue(1.f); // 打开时按数量-1 重设
	SliderSplitAmount->SetStepSize(1.f);
	SliderSplitAmount->SetValue(1.f);
	AddSelectorRow(WrapSize(WidgetTree, SliderSplitAmount.Get(), 0.f, 64.f), 8.f);
	UHorizontalBox* ConfirmRow = WidgetTree->ConstructWidget<UHorizontalBox>(
		UHorizontalBox::StaticClass());
	BtnSplitConfirm = MakeButton(WidgetTree, TEXT("BtnSplitConfirm"),
		TEXT("确认拆分"), 32.f);
	BtnSplitCancel = MakeButton(WidgetTree, TEXT("BtnSplitCancel"),
		TEXT("取消"), 32.f);
	if (UHorizontalBoxSlot* S = ConfirmRow->AddChildToHorizontalBox(
		WrapSize(WidgetTree, BtnSplitConfirm.Get(), 0.f, TargetButtonHeight)))
	{
		S->SetSize(FSlateChildSize(ESlateSizeRule::Fill));
	}
	if (UHorizontalBoxSlot* S = ConfirmRow->AddChildToHorizontalBox(
		WrapSize(WidgetTree, BtnSplitCancel.Get(), 0.f, TargetButtonHeight)))
	{
		S->SetSize(FSlateChildSize(ESlateSizeRule::Fill));
		S->SetPadding(FMargin(12.f, 0.f, 0.f, 0.f));
	}
	AddSelectorRow(ConfirmRow, 8.f);
	SplitSelectorBox->SetVisibility(ESlateVisibility::Collapsed);
	AddDetailRow(SplitSelectorBox.Get(), false, 12.f);
	if (UHorizontalBoxSlot* S = Body->AddChildToHorizontalBox(
		WrapSize(WidgetTree, DetailBorder, DetailWidth, 0.f)))
	{
		S->SetSize(FSlateChildSize(ESlateSizeRule::Automatic));
		S->SetPadding(FMargin(16.f, 0.f, 0.f, 0.f));
	}
	AddContentRow(Body, true, 12.f);

	StatusText = MakeText(WidgetTree, TEXT(""), LDUIColors::PaperText, 32.f);
	AddContentRow(WrapSize(WidgetTree, StatusText.Get(), 0.f, 56.f), false, 8.f);
}

void ULDBackpackWidget::BindToPlayer(ALDPlayerCharacter* InPlayer)
{
	if (Player.Get() != InPlayer)
	{
		UnbindDelegates();
		Player = InPlayer;
		Inventory.Reset();
		Equipment.Reset();
		Combat.Reset();
		SelectedSlot = -1;
		ActiveFilter = 0; // 换玩家回「全部」，不残留上个玩家的筛选
		CloseSplitSelector();
		bWeaponModOpen = false;
		if (WeaponModPanel)
		{
			WeaponModPanel->SetVisibility(ESlateVisibility::Collapsed);
		}
	}
	ResolveComponents();
	if (WeaponModPanel)
	{
		WeaponModPanel->BindToPlayer(InPlayer);
	}
	RefreshAll();
}

void ULDBackpackWidget::ResolveComponents()
{
	ALDPlayerCharacter* P = Player.Get();
	if (!P)
	{
		return;
	}
	if (!Inventory.IsValid())
	{
		Inventory = P->InventoryComp ? P->InventoryComp
			: P->FindComponentByClass<ULDInventoryComponent>();
	}
	// 事件驱动刷新（AddUnique 防重复绑定；无 Tick 轮询）
	if (ULDInventoryComponent* I = Inventory.Get())
	{
		I->OnInventoryChanged.AddUniqueDynamic(this, &ULDBackpackWidget::HandleInventoryChanged);
		I->OnWeightChanged.AddUniqueDynamic(this, &ULDBackpackWidget::HandleWeightChanged);
		I->OnHotbarChanged.AddUniqueDynamic(this, &ULDBackpackWidget::HandleHotbarChanged);
		TargetHotbar = I->GetSelectedHotbar();
	}
	if (!Equipment.IsValid())
	{
		Equipment = P->Equipment ? P->Equipment
			: P->FindComponentByClass<ULDEquipmentComponent>();
	}
	if (ULDEquipmentComponent* E = Equipment.Get())
	{
		E->OnEquipmentChanged.AddUniqueDynamic(this, &ULDBackpackWidget::HandleEquipmentChanged);
		E->OnArmorDurabilityChanged.AddUniqueDynamic(this, &ULDBackpackWidget::HandleArmorDurabilityChanged);
		E->OnArmorBroken.AddUniqueDynamic(this, &ULDBackpackWidget::HandleArmorBroken);
	}
	if (!Combat.IsValid())
	{
		Combat = P->Combat ? P->Combat
			: P->FindComponentByClass<ULDCombatComponent>();
	}
	if (ULDCombatComponent* C = Combat.Get())
	{
		C->OnWeaponEquipped.AddUniqueDynamic(
			this, &ULDBackpackWidget::HandleWeaponEquipped);
	}
	if (!FoodSpoilage.IsValid())
	{
		FoodSpoilage = P->FoodSpoilage ? P->FoodSpoilage
			: P->FindComponentByClass<ULDFoodSpoilageComponent>();
	}
	if (ULDFoodSpoilageComponent* S = FoodSpoilage.Get())
	{
		S->OnFreshnessBandChanged.AddUniqueDynamic(
			this, &ULDBackpackWidget::HandleFreshnessBandChanged);
	}
}

void ULDBackpackWidget::HandleFreshnessBandChanged(AActor* Container,
	int32 /*SlotIndex*/, FName /*ItemId*/,
	ELDFoodFreshnessBand /*OldBand*/, ELDFoodFreshnessBand /*NewBand*/)
{
	if (Container) return; // 储物箱档位变化不刷背包面板
	RefreshCells();
	RefreshDetail();
}

void ULDBackpackWidget::UnbindDelegates()
{
	if (ULDInventoryComponent* I = Inventory.Get())
	{
		I->OnInventoryChanged.RemoveDynamic(this, &ULDBackpackWidget::HandleInventoryChanged);
		I->OnWeightChanged.RemoveDynamic(this, &ULDBackpackWidget::HandleWeightChanged);
		I->OnHotbarChanged.RemoveDynamic(this, &ULDBackpackWidget::HandleHotbarChanged);
	}
	if (ULDEquipmentComponent* E = Equipment.Get())
	{
		E->OnEquipmentChanged.RemoveDynamic(this, &ULDBackpackWidget::HandleEquipmentChanged);
		E->OnArmorDurabilityChanged.RemoveDynamic(this, &ULDBackpackWidget::HandleArmorDurabilityChanged);
		E->OnArmorBroken.RemoveDynamic(this, &ULDBackpackWidget::HandleArmorBroken);
	}
	if (ULDCombatComponent* C = Combat.Get())
	{
		C->OnWeaponEquipped.RemoveDynamic(
			this, &ULDBackpackWidget::HandleWeaponEquipped);
	}
	if (ULDFoodSpoilageComponent* S = FoodSpoilage.Get())
	{
		S->OnFreshnessBandChanged.RemoveDynamic(
			this, &ULDBackpackWidget::HandleFreshnessBandChanged);
	}
	if (ULDDogGearComponent* G = DogGear.Get())
	{
		G->OnDogGearChanged.RemoveDynamic(this, &ULDBackpackWidget::HandleDogGearChanged);
		G->OnDogStorageChanged.RemoveDynamic(this, &ULDBackpackWidget::HandleDogStorageChanged);
	}
}

void ULDBackpackWidget::RefreshAll()
{
	ULDInventoryComponent* I = Inventory.Get();
	const int32 SlotCount = I ? I->GetSlots().Num() : 0;
	const int32 HotbarCount = I ? FMath::Max(1, I->HotbarCount) : 8;
	RebuildCellsIfNeeded(SlotCount);
	RebuildTargetButtonsIfNeeded(HotbarCount);
	RefreshCells();
	RefreshDetail();
	RefreshTargetButtons();
	RebuildArmorButtonsIfNeeded();
	RefreshArmorStrip();
	RebuildDogGearButtonsIfNeeded();
	RefreshDogGearStrip();
	RebuildFilterButtonsIfNeeded();
	RefreshFilterButtons();
	// 内嵌改装面板显隐以 bWeaponModOpen 为真值：未打开时兜底
	// 收起（防子控件构造时序顶出），打开时同步刷新当前武器方案。
	if (WeaponModPanel)
	{
		if (bWeaponModOpen)
		{
			WeaponModPanel->RefreshAll();
		}
		else if (WeaponModPanel->GetVisibility() != ESlateVisibility::Collapsed)
		{
			WeaponModPanel->SetVisibility(ESlateVisibility::Collapsed);
		}
	}
}

void ULDBackpackWidget::RebuildCellsIfNeeded(int32 SlotCount)
{
	if (!SlotGrid || !WidgetTree || CellButtons.Num() == SlotCount)
	{
		return;
	}
	SlotGrid->ClearChildren();
	CellButtons.Reset();
	CellSwatches.Reset();
	CellIcons.Reset();
	CellNameLabels.Reset();
	CellCountLabels.Reset();
	CellBadgeLabels.Reset();
	CellDurabilityLabels.Reset();
	CellWrappers.Reset();

	const int32 Columns = FMath::Max(1, GridColumns);
	for (int32 i = 0; i < SlotCount; ++i)
	{
		UButton* Btn = WidgetTree->ConstructWidget<UButton>(
			UButton::StaticClass(), *FString::Printf(TEXT("SlotButton_%d"), i));
		Btn->SetBackgroundColor(LDUIColors::ButtonNormal);

		// 格内：分类色块上方叠物品图标（Overlay 两层）+ 中文名 + 数量。
		// 图标资产未导入时 RefreshCells 把图标层 Collapsed，只剩色块。
		UVerticalBox* Cell = WidgetTree->ConstructWidget<UVerticalBox>(UVerticalBox::StaticClass());
		UOverlay* IconArea = WidgetTree->ConstructWidget<UOverlay>(UOverlay::StaticClass());
		UBorder* Swatch = WidgetTree->ConstructWidget<UBorder>(UBorder::StaticClass());
		Swatch->SetBrushColor(LDUIColors::PanelDark);
		Swatch->SetVisibility(ESlateVisibility::HitTestInvisible);
		IconArea->AddChildToOverlay(Swatch);
		UImage* Icon = WidgetTree->ConstructWidget<UImage>(UImage::StaticClass());
		Icon->SetVisibility(ESlateVisibility::Collapsed);
		if (UOverlaySlot* S = IconArea->AddChildToOverlay(
			WrapSize(WidgetTree, Icon, 56.f, 56.f)))
		{
			S->SetHorizontalAlignment(HAlign_Center);
			S->SetVerticalAlignment(VAlign_Center);
		}
		if (UVerticalBoxSlot* S = Cell->AddChildToVerticalBox(
			WrapSize(WidgetTree, IconArea, 0.f, 60.f)))
		{
			S->SetSize(FSlateChildSize(ESlateSizeRule::Automatic));
		}
		UTextBlock* Name = MakeText(WidgetTree, TEXT(""), LDUIColors::PaperText, 30.f,
			ETextJustify::Center);
		if (UVerticalBoxSlot* S = Cell->AddChildToVerticalBox(Name))
		{
			S->SetSize(FSlateChildSize(ESlateSizeRule::Fill));
			S->SetVerticalAlignment(VAlign_Center);
		}
		UTextBlock* Count = MakeText(WidgetTree, TEXT(""), LDUIColors::MutedText, 30.f,
			ETextJustify::Right);
		if (UVerticalBoxSlot* S = Cell->AddChildToVerticalBox(Count))
		{
			S->SetSize(FSlateChildSize(ESlateSizeRule::Automatic));
		}
		// 护甲耐久小字（非护甲格恒空、只占一行高，格高不变）：
		// RefreshCells 按格耐久/上限填字，低耐久变色警示
		UTextBlock* Durability = MakeText(WidgetTree, TEXT(""), LDUIColors::MutedText, 24.f,
			ETextJustify::Center);
		if (UVerticalBoxSlot* S = Cell->AddChildToVerticalBox(Durability))
		{
			S->SetSize(FSlateChildSize(ESlateSizeRule::Automatic));
		}
		UTextBlock* Badge = MakeText(WidgetTree, TEXT(""), LDUIColors::RustAccent, 26.f,
			ETextJustify::Center);
		if (UVerticalBoxSlot* S = Cell->AddChildToVerticalBox(Badge))
		{
			S->SetSize(FSlateChildSize(ESlateSizeRule::Automatic));
		}
		Btn->SetContent(Cell);
		Btn->OnPressed.AddUniqueDynamic(this, &ULDBackpackWidget::HandleSlotPressed);
		Btn->OnClicked.AddUniqueDynamic(this, &ULDBackpackWidget::HandleSlotClicked);

		// 外层 SizeBox 单独持有：筛选时整格 Collapsed 让位
		// （只收按钮会留空洞占位），不重建控件。
		UWidget* Wrapper = WrapSize(WidgetTree, Btn, CellSize, CellSize);
		if (UUniformGridSlot* S = SlotGrid->AddChildToUniformGrid(
			Wrapper, i / Columns, i % Columns))
		{
			S->SetHorizontalAlignment(HAlign_Fill);
			S->SetVerticalAlignment(VAlign_Fill);
		}
		CellWrappers.Add(Wrapper);
		CellButtons.Add(Btn);
		CellSwatches.Add(Swatch);
		CellIcons.Add(Icon);
		CellNameLabels.Add(Name);
		CellCountLabels.Add(Count);
		CellBadgeLabels.Add(Badge);
		CellDurabilityLabels.Add(Durability);
	}
}

void ULDBackpackWidget::RebuildTargetButtonsIfNeeded(int32 HotbarCount)
{
	if (!HotbarTargetBox || !WidgetTree || TargetButtons.Num() == HotbarCount)
	{
		return;
	}
	HotbarTargetBox->ClearChildren();
	TargetButtons.Reset();
	for (int32 i = 0; i < HotbarCount; ++i)
	{
		UButton* Btn = MakeButton(WidgetTree,
			*FString::Printf(TEXT("BtnHotbarTarget_%d"), i),
			FString::Printf(TEXT("%d"), i + 1), 32.f);
		Btn->OnPressed.AddUniqueDynamic(this, &ULDBackpackWidget::HandleTargetPressed);
		Btn->OnClicked.AddUniqueDynamic(this, &ULDBackpackWidget::HandleTargetClicked);
		if (UHorizontalBoxSlot* S = HotbarTargetBox->AddChildToHorizontalBox(Btn))
		{
			S->SetSize(FSlateChildSize(ESlateSizeRule::Fill));
			S->SetPadding(FMargin(i == 0 ? 0.f : 6.f, 0.f, 0.f, 0.f));
		}
		TargetButtons.Add(Btn);
	}
}

void ULDBackpackWidget::RefreshCells()
{
	ULDInventoryComponent* I = Inventory.Get();
	const TArray<FLDItemStack> Slots = I ? I->GetSlots() : TArray<FLDItemStack>();
	const UDataTable* Table = I ? I->ItemTable : nullptr;

	// 显示映射（筛选只影响显示、不动数据）：全部时每格都显示
	// （含空格），筛选时只显示匹配的非空格、按原格序紧凑排列。
	VisibleSlotIndices.Reset();
	for (int32 i = 0; i < Slots.Num(); ++i)
	{
		if (MatchesFilter(ActiveFilter, Slots[i], Table))
		{
			VisibleSlotIndices.Add(i);
		}
	}

	// 选中格已被用光/清空、或被当前筛选筛掉则取消选中，
	// 详情不留悬空物品。
	if (!Slots.IsValidIndex(SelectedSlot) || Slots[SelectedSlot].IsEmpty()
		|| !VisibleSlotIndices.Contains(SelectedSlot))
	{
		SelectedSlot = -1;
	}

	for (int32 i = 0; i < CellButtons.Num(); ++i)
	{
		// 第 i 个格子控件显示 VisibleSlotIndices[i] 号背包格；
		// 超出显示数（筛选后）的格子控件整格收起、不重建。
		const int32 SlotIndex = VisibleSlotIndices.IsValidIndex(i)
			? VisibleSlotIndices[i] : -1;
		if (CellWrappers.IsValidIndex(i) && CellWrappers[i])
		{
			CellWrappers[i]->SetVisibility(SlotIndex >= 0
				? ESlateVisibility::Visible : ESlateVisibility::Collapsed);
		}
		const FLDItemStack Stack = Slots.IsValidIndex(SlotIndex)
			? Slots[SlotIndex] : FLDItemStack();
		const bool bEmpty = Stack.IsEmpty();
		const FLDItemDef* Def = bEmpty ? nullptr : LDItems::FindDef(Stack.ItemId, Table);

		if (CellButtons[i])
		{
			CellButtons[i]->SetIsEnabled(!bEmpty);
			CellButtons[i]->SetBackgroundColor(
				SlotIndex >= 0 && SlotIndex == SelectedSlot
				? LDUIColors::ButtonPressed
				: (bEmpty ? LDUIColors::ButtonDisabled : LDUIColors::ButtonNormal));
		}
		if (CellSwatches[i])
		{
			CellSwatches[i]->SetBrushColor(Def ? CategoryColor(Def->Category)
				: LDUIColors::PanelDark);
		}
		if (CellIcons.IsValidIndex(i) && CellIcons[i])
		{
			// 正式图标（自制 18 件，导入后 /Game/UI/Icons/T_Icon_*）；
			// 资产未导入/空格返回 nullptr，隐藏图标层回退分类色块。
			UTexture2D* IconTex = bEmpty ? nullptr
				: LDItems::ResolveIcon(Stack.ItemId, Table);
			if (IconTex)
			{
				CellIcons[i]->SetBrushFromTexture(IconTex);
				CellIcons[i]->SetVisibility(ESlateVisibility::HitTestInvisible);
			}
			else
			{
				CellIcons[i]->SetVisibility(ESlateVisibility::Collapsed);
			}
		}
		if (CellNameLabels[i])
		{
			const FString Name = bEmpty ? FString()
				: (Def && !Def->DisplayName.IsEmpty() ? Def->DisplayName.ToString()
					: Stack.ItemId.ToString());
			CellNameLabels[i]->SetText(FText::FromString(Name));
		}
		if (CellCountLabels[i])
		{
			CellCountLabels[i]->SetText(FText::FromString(
				bEmpty ? FString() : FString::Printf(TEXT("×%d"), Stack.Count)));
		}
		if (CellDurabilityLabels.IsValidIndex(i) && CellDurabilityLabels[i])
		{
			// 护甲格显示耐久小字：格耐久 >=0 为该件实际耐久，-1 为
			// 无耐久概念（新制作/旧档）按满耐久显示；<=25% 低耐久
			// 警示色、<=50% 锈橙、其余弱化色。非护甲/空格不显示。
			FString DurabilityText;
			FLinearColor DurabilityColor = LDUIColors::MutedText;
			ULDEquipmentComponent* E = Equipment.Get();
			FLDArmorDef ArmorDef;
			if (!bEmpty && E && E->FindArmorDef(Stack.ItemId, ArmorDef))
			{
				const float Current = Stack.Durability >= 0.f
					? Stack.Durability : ArmorDef.MaxDurability;
				DurabilityText = FString::Printf(TEXT("耐久 %.0f/%.0f"),
					Current, ArmorDef.MaxDurability);
				const float Fraction = ArmorDef.MaxDurability > 0.f
					? Current / ArmorDef.MaxDurability : 0.f;
				if (Fraction <= 0.25f) DurabilityColor = LDUIColors::LowWarning;
				else if (Fraction <= 0.5f) DurabilityColor = LDUIColors::RustAccent;
			}
			else if (!bEmpty && SlotIndex >= 0)
			{
				// 食物腐败标记（集成批最小版）：复用耐久小字行
				//（护甲与食物不重叠，不改格高/选中底色）；不新鲜
				// 病黄、腐败锈橙小字，新鲜/非易腐不显示。
				if (ULDFoodSpoilageComponent* S = FoodSpoilage.Get())
				{
					const ELDFoodFreshnessBand Band = S->GetSlotBand(SlotIndex);
					if (Band == ELDFoodFreshnessBand::Stale)
					{
						DurabilityText = TEXT("不新鲜");
						DurabilityColor = LDUIColors::InfectionMild;
					}
					else if (Band == ELDFoodFreshnessBand::Spoiled)
					{
						DurabilityText = TEXT("腐败");
						DurabilityColor = LDUIColors::RustAccent;
					}
				}
			}
			CellDurabilityLabels[i]->SetText(FText::FromString(DurabilityText));
			CellDurabilityLabels[i]->SetColorAndOpacity(FSlateColor(DurabilityColor));
		}
		if (CellBadgeLabels.IsValidIndex(i) && CellBadgeLabels[i])
		{
			const int32 BoundHotbar = (I && !bEmpty)
				? I->FindHotbarIndexForSlot(SlotIndex) : -1;
			CellBadgeLabels[i]->SetText(FText::FromString(BoundHotbar < 0
				? FString()
				: (BoundHotbar == I->GetSelectedHotbar()
					? FString::Printf(TEXT("已装备·%d"), BoundHotbar + 1)
					: FString::Printf(TEXT("快捷栏%d"), BoundHotbar + 1))));
		}
	}

	if (WeightText)
	{
		if (I)
		{
			WeightText->SetText(FText::FromString(FString::Printf(
				TEXT("负重 %.1f / %.1f kg%s"), I->CurrentWeight(), I->MaxWeight,
				I->IsOverweight() ? TEXT("（超重）") : TEXT(""))));
			WeightText->SetColorAndOpacity(FSlateColor(
				I->IsOverweight() ? LDUIColors::LowWarning : LDUIColors::MutedText));
		}
		else
		{
			WeightText->SetText(FText::FromString(TEXT("未绑定玩家背包")));
			WeightText->SetColorAndOpacity(FSlateColor(LDUIColors::MutedText));
		}
	}
}

void ULDBackpackWidget::RefreshDetail()
{
	ULDInventoryComponent* I = Inventory.Get();
	const TArray<FLDItemStack> Slots = I ? I->GetSlots() : TArray<FLDItemStack>();
	const bool bHasSelection = Slots.IsValidIndex(SelectedSlot)
		&& !Slots[SelectedSlot].IsEmpty();
	const FLDItemDef* Def = nullptr;
	if (bHasSelection)
	{
		Def = LDItems::FindDef(Slots[SelectedSlot].ItemId, I ? I->ItemTable : nullptr);
	}

	if (DetailName)
	{
		DetailName->SetText(FText::FromString(!bHasSelection ? TEXT("未选中物品")
			: (Def && !Def->DisplayName.IsEmpty() ? Def->DisplayName.ToString()
				: Slots[SelectedSlot].ItemId.ToString())));
	}
	if (DetailBody)
	{
		if (!bHasSelection)
		{
			DetailBody->SetText(FText::FromString(TEXT("点选左侧格子查看详情。")));
		}
		else
		{
			const FLDItemStack& Stack = Slots[SelectedSlot];
			FString Body;
			if (Def)
			{
				Body += FString::Printf(TEXT("%s · %s\n"), *CategoryText(Def->Category),
					*QualityText(Def->Quality));
				if (!Def->Description.IsEmpty())
				{
					Body += Def->Description.ToString() + TEXT("\n");
				}
			}
			Body += FString::Printf(TEXT("数量 ×%d"), Stack.Count);
			if (Def)
			{
				Body += FString::Printf(TEXT("（单格上限 %d）\n负重 %.2f kg/件，共 %.1f kg"),
					Def->MaxStack, Def->Weight, Def->Weight * Stack.Count);
				if (Def->RestoreHealth > 0.f)
					Body += FString::Printf(TEXT("\n使用：生命 +%g"), Def->RestoreHealth);
				if (Def->RestoreFood > 0.f)
					Body += FString::Printf(TEXT("\n使用：饱食 +%g"), Def->RestoreFood);
				if (Def->RestoreWater > 0.f)
					Body += FString::Printf(TEXT("\n使用：水分 +%g"), Def->RestoreWater);
				if (!Def->bUsableFromHotbar)
					Body += TEXT("\n该物品不能直接使用，可装备到快捷栏。");
				if (Def->Category == ELDItemCategory::QuestItem)
					Body += TEXT("\n任务物品，不可丢弃。");
				else if (!Def->bDroppable)
					Body += TEXT("\n该物品不可丢弃。");
			}
			if (ULDEquipmentComponent* E = Equipment.Get())
			{
				FLDArmorDef ArmorDef;
				if (E->FindArmorDef(Stack.ItemId, ArmorDef))
				{
					Body += FString::Printf(TEXT("\n护甲（%s）：防御 %.0f，耐久上限 %.0f"),
						*ArmorSlotText(static_cast<int32>(ArmorDef.Slot)),
						ArmorDef.Defense, ArmorDef.MaxDurability);
					// 本件耐久：格耐久 -1（新制作/旧档）按满耐久，
					// 穿戴即按此值传入 EquipArmorWithDurability
					Body += FString::Printf(TEXT("\n本件耐久 %.0f/%.0f"),
						Stack.Durability >= 0.f ? Stack.Durability : ArmorDef.MaxDurability,
						ArmorDef.MaxDurability);
					const FLDEquippedArmor Worn = E->GetEquippedArmor(ArmorDef.Slot);
					Body += Worn.IsEmpty()
						? FString(TEXT("\n该槽位未装备，点「穿戴护甲」穿上。"))
						: FString::Printf(TEXT("\n该槽位已装备：%s（耐久 %.0f/%.0f），穿戴将替换。"),
							*ItemDisplayName(Worn.ItemId, I ? I->ItemTable : nullptr),
							Worn.CurrentDurability, Worn.MaxDurability);
				}
			}
			if (ULDCombatComponent* C = Combat.Get())
			{
				const int32 WeaponSlot = C->GetWeaponSlotForItem(Stack.ItemId);
				if (WeaponSlot >= 0)
				{
					static const TCHAR* WeaponSlotNames[] =
						{ TEXT("近战"), TEXT("弓"), TEXT("枪械") };
					Body += FString::Printf(TEXT("\n武器（%s槽）：本件耐久 %s"),
						WeaponSlotNames[FMath::Clamp(WeaponSlot, 0, 2)],
						Stack.Durability >= 0.f
							? *FString::Printf(TEXT("%.0f"), Stack.Durability)
							: TEXT("满（新制作）"));
					const FName EquippedId = C->GetEquippedItemId(WeaponSlot);
					Body += !EquippedId.IsNone()
						? FString::Printf(TEXT("\n该槽已装备：%s，装备将替换并返还旧武器。"),
							*ItemDisplayName(EquippedId, I ? I->ItemTable : nullptr))
						: TEXT("\n点「装备武器」取出入武器栏并手持。");
				}
			}
			if (ULDFoodSpoilageComponent* S = FoodSpoilage.Get())
			{
				const ELDFoodFreshnessBand Band = S->GetSlotBand(SelectedSlot);
				if (Band != ELDFoodFreshnessBand::NotPerishable)
				{
					Body += FString::Printf(TEXT("\n新鲜度：%s"),
						*ULDFoodSpoilageComponent::GetBandDisplayName(Band).ToString());
					if (Band == ELDFoodFreshnessBand::Spoiled)
					{
						Body += TEXT("（饱食打折，吃了可能感染）");
					}
					else if (Band == ELDFoodFreshnessBand::Stale)
					{
						Body += TEXT("（饱食略打折）");
					}
				}
			}
			if (I)
			{
				const int32 BoundHotbar = I->FindHotbarIndexForSlot(SelectedSlot);
				if (BoundHotbar >= 0)
				{
					Body += BoundHotbar == I->GetSelectedHotbar()
						? FString::Printf(TEXT("\n已装备（快捷栏第 %d 格）"), BoundHotbar + 1)
						: FString::Printf(TEXT("\n已在快捷栏第 %d 格"), BoundHotbar + 1);
				}
			}
			DetailBody->SetText(FText::FromString(Body));
		}
	}
	if (BtnUse)
	{
		BtnUse->SetIsEnabled(bHasSelection && Def && Def->bUsableFromHotbar);
	}
	if (BtnEquip)
	{
		BtnEquip->SetIsEnabled(bHasSelection);
	}
	if (BtnWearArmor)
	{
		ULDEquipmentComponent* E = Equipment.Get();
		BtnWearArmor->SetIsEnabled(bHasSelection && E
			&& E->IsArmorItem(Slots[SelectedSlot].ItemId));
	}
	if (BtnDogGearEquip || BtnDogStorageDeposit)
	{
		ULDDogGearComponent* G = ResolveDogGear();
		if (BtnDogGearEquip)
		{
			BtnDogGearEquip->SetIsEnabled(bHasSelection && G
				&& G->IsDogGearItem(Slots[SelectedSlot].ItemId));
		}
		if (BtnDogStorageDeposit)
		{
			BtnDogStorageDeposit->SetIsEnabled(bHasSelection && G
				&& G->GetStorageCapacity() > 0);
		}
	}
	if (BtnEquipWeapon)
	{
		ULDCombatComponent* C = Combat.Get();
		BtnEquipWeapon->SetIsEnabled(bHasSelection && C
			&& C->IsWeaponItem(Slots[SelectedSlot].ItemId));
	}
	if (BtnUnequipWeapon)
	{
		ULDCombatComponent* C = Combat.Get();
		BtnUnequipWeapon->SetIsEnabled(C
			&& C->IsItemEquippedWeapon(C->CurrentSlot));
	}
	// 未知定义（Def 空）允许丢弃清脏数据，与 DiscardFromSlot 口径一致
	const bool bCanDiscard = bHasSelection && (!Def || Def->bDroppable);
	if (BtnDiscardOne) BtnDiscardOne->SetIsEnabled(bCanDiscard);
	if (BtnDiscardAll) BtnDiscardAll->SetIsEnabled(bCanDiscard);
	// 拆分：数量>1（拆后源格至少留 1）且有空格才可用；
	// 与 SplitStack 校验同口径，按钮禁用即不给点，失败兜底见点击处理。
	bool bHasEmptySlot = false;
	for (const FLDItemStack& S : Slots)
	{
		if (S.IsEmpty()) { bHasEmptySlot = true; break; }
	}
	const bool bCanSplit = bHasSelection
		&& Slots[SelectedSlot].Count > 1 && bHasEmptySlot
		&& !Slots[SelectedSlot].HasDurability(); // 带耐久单件不可拆
	if (BtnSplitHalf)
	{
		BtnSplitHalf->SetIsEnabled(bCanSplit);
	}
	// 选择器开着时外部变化（用掉/丢弃/拆分广播）走这里：仍可拆
	// 就钳制选定量刷新，不可拆（数量≤1/无空格/失选）自动收起，
	// 不留对着悬空数量的确认钮。
	if (bSplitSelectorOpen)
	{
		if (bCanSplit)
		{
			RefreshSplitSelector();
		}
		else
		{
			CloseSplitSelector();
		}
	}
}

void ULDBackpackWidget::RefreshTargetButtons()
{
	for (int32 i = 0; i < TargetButtons.Num(); ++i)
	{
		if (TargetButtons[i])
		{
			TargetButtons[i]->SetBackgroundColor(i == TargetHotbar
				? LDUIColors::ButtonPressed : LDUIColors::ButtonNormal);
		}
	}
}

void ULDBackpackWidget::RebuildFilterButtonsIfNeeded()
{
	if (!FilterBox || !WidgetTree || FilterButtons.Num() == FilterCount)
	{
		return;
	}
	FilterBox->ClearChildren();
	FilterButtons.Reset();
	for (int32 i = 0; i < FilterCount; ++i)
	{
		UButton* Btn = MakeButton(WidgetTree,
			*FString::Printf(TEXT("BtnFilter_%d"), i), FilterLabel(i), 32.f);
		Btn->OnPressed.AddUniqueDynamic(this, &ULDBackpackWidget::HandleFilterPressed);
		Btn->OnClicked.AddUniqueDynamic(this, &ULDBackpackWidget::HandleFilterClicked);
		if (UHorizontalBoxSlot* S = FilterBox->AddChildToHorizontalBox(Btn))
		{
			S->SetSize(FSlateChildSize(ESlateSizeRule::Fill));
			S->SetPadding(FMargin(i == 0 ? 0.f : 8.f, 0.f, 0.f, 0.f));
		}
		FilterButtons.Add(Btn);
	}
}

void ULDBackpackWidget::RefreshFilterButtons()
{
	for (int32 i = 0; i < FilterButtons.Num(); ++i)
	{
		if (FilterButtons[i])
		{
			FilterButtons[i]->SetBackgroundColor(i == ActiveFilter
				? LDUIColors::ButtonPressed : LDUIColors::ButtonNormal);
		}
	}
}

void ULDBackpackWidget::SetStatus(const FString& Text, bool bError)
{
	if (StatusText)
	{
		StatusText->SetText(FText::FromString(Text));
		StatusText->SetColorAndOpacity(FSlateColor(
			bError ? LDUIColors::LowWarning : LDUIColors::PaperText));
	}
}

void ULDBackpackWidget::PlayError()
{
	if (ULDAudioManager* Audio = ULDAudioManager::Get(this)) Audio->PlayUIError();
}

void ULDBackpackWidget::PlayConfirm()
{
	if (ULDAudioManager* Audio = ULDAudioManager::Get(this)) Audio->PlayUIConfirm();
}

void ULDBackpackWidget::PlayClick()
{
	if (ULDAudioManager* Audio = ULDAudioManager::Get(this)) Audio->PlayUIClick();
}

void ULDBackpackWidget::NotifyClosed()
{
	CloseSplitSelector(); // 下次打开不残留半截选择
	ActiveFilter = 0; // 筛选重置为「全部」，下次打开看全包、不误以为丢物
	bWeaponModOpen = false; // 改装面板一并收起，下次打开仍是背包
	if (WeaponModPanel)
	{
		WeaponModPanel->SetVisibility(ESlateVisibility::Collapsed);
	}
}

void ULDBackpackWidget::HandleCloseClicked()
{
	NotifyClosed();
	PlayClick();
	OnClosed.Broadcast(); // HUD 收起面板（同设置/制作面板口径）
}

void ULDBackpackWidget::HandleSlotPressed()
{
	PendingPressedSlot = -1;
	for (int32 i = 0; i < CellButtons.Num(); ++i)
	{
		if (CellButtons[i] && CellButtons[i]->IsPressed())
		{
			// 记真实背包格（经筛选显示映射），不是格子控件序：
			// 筛选下第 0 个显示格可能是背包第 17 格。
			PendingPressedSlot = VisibleSlotIndices.IsValidIndex(i)
				? VisibleSlotIndices[i] : -1;
			return;
		}
	}
}

void ULDBackpackWidget::HandleSlotClicked()
{
	const int32 Slot = PendingPressedSlot;
	PendingPressedSlot = -1;
	if (Slot < 0 || !VisibleSlotIndices.Contains(Slot))
	{
		return;
	}
	SelectedSlot = Slot;
	CloseSplitSelector(); // 换选格即收起，数量选择不串格
	PlayClick();
	RefreshCells();
	RefreshDetail();
}

void ULDBackpackWidget::HandleTargetPressed()
{
	PendingPressedTarget = -1;
	for (int32 i = 0; i < TargetButtons.Num(); ++i)
	{
		if (TargetButtons[i] && TargetButtons[i]->IsPressed())
		{
			PendingPressedTarget = i;
			return;
		}
	}
}

void ULDBackpackWidget::HandleTargetClicked()
{
	const int32 Target = PendingPressedTarget;
	PendingPressedTarget = -1;
	if (!TargetButtons.IsValidIndex(Target))
	{
		return;
	}
	TargetHotbar = Target;
	PlayClick();
	RefreshTargetButtons();
}

void ULDBackpackWidget::HandleUseClicked()
{
	ULDInventoryComponent* I = Inventory.Get();
	if (!I || SelectedSlot < 0)
	{
		PlayError();
		SetStatus(TEXT("使用失败：未选中物品"), true);
		return;
	}
	// 按格使用：只扣选中格，不改快捷栏绑定（装备走「装备到快捷栏」）。
	if (!I->UseItemInSlot(SelectedSlot))
	{
		PlayError();
		// 伤势预判拦截带具体原因（骨折需夹板/已恢复期），
		// 优先显示；其余失败保留通用文案。
		const FString Reason = I->GetLastUseFailureMessage();
		SetStatus(Reason.IsEmpty()
			? FString(TEXT("使用失败：该物品当前不可使用"))
			: FString::Printf(TEXT("使用失败：%s"), *Reason), true);
		return;
	}
	PlayConfirm();
	// 涂层剂等带成功文案的使用显示具体结果（如「已涂毒
	// 涂层（12 击）」），普通消耗品保持「已使用」。
	SetStatus(I->GetLastUseSuccessMessage().IsEmpty()
		? FString(TEXT("已使用")) : I->GetLastUseSuccessMessage(), false);
	RefreshAll(); // 委托也会刷；这里保证状态行与选中格即时一致
}

void ULDBackpackWidget::HandleEquipClicked()
{
	ULDInventoryComponent* I = Inventory.Get();
	if (!I || SelectedSlot < 0)
	{
		PlayError();
		SetStatus(TEXT("装备失败：未选中物品"), true);
		return;
	}
	const int32 Target = TargetHotbar;
	bApplyingHotbarAction = true;
	const bool bBound = I->BindHotbar(Target, SelectedSlot);
	if (bBound)
	{
		I->SelectHotbar(Target); // 立即切到手边（同格时组件内无操作）
	}
	bApplyingHotbarAction = false;
	if (!bBound)
	{
		PlayError();
		SetStatus(TEXT("装备失败：快捷栏格无效"), true);
		return;
	}
	PlayConfirm();
	SetStatus(FString::Printf(TEXT("已装备到快捷栏第 %d 格"), Target + 1), false);
	RefreshAll();
}

void ULDBackpackWidget::HandleDiscardOneClicked() { HandleDiscard(false); }
void ULDBackpackWidget::HandleDiscardAllClicked() { HandleDiscard(true); }

void ULDBackpackWidget::HandleDiscard(bool bAll)
{
	ULDInventoryComponent* I = Inventory.Get();
	const TArray<FLDItemStack> Slots = I ? I->GetSlots() : TArray<FLDItemStack>();
	if (!I || !Slots.IsValidIndex(SelectedSlot) || Slots[SelectedSlot].IsEmpty())
	{
		PlayError();
		SetStatus(TEXT("丢弃失败：未选中物品"), true);
		return;
	}
	const int32 Want = bAll ? Slots[SelectedSlot].Count : 1;
	const int32 Removed = I->DiscardFromSlot(SelectedSlot, Want);
	if (Removed <= 0)
	{
		PlayError();
		SetStatus(TEXT("丢弃失败：该物品不可丢弃"), true);
		return;
	}
	PlayConfirm();
	SetStatus(FString::Printf(TEXT("已丢弃 ×%d"), Removed), false);
	RefreshAll(); // 格子用空时 RefreshCells 会取消选中
}

void ULDBackpackWidget::HandleSplitHalfClicked()
{
	ULDInventoryComponent* I = Inventory.Get();
	const TArray<FLDItemStack> Slots = I ? I->GetSlots() : TArray<FLDItemStack>();
	if (!I || !Slots.IsValidIndex(SelectedSlot) || Slots[SelectedSlot].IsEmpty()
		|| Slots[SelectedSlot].Count <= 1)
	{
		PlayError();
		SetStatus(TEXT("拆分失败：数量不足"), true);
		return;
	}
	// 默认一半向下取整：×3 默认拆 1 留 2，×2 拆 1 留 1。
	SplitAmount = FMath::Max(1, Slots[SelectedSlot].Count / 2);
	if (!SplitSelectorBox)
	{
		// 旧 WBP 无选择器控件：退回直接拆一半，不留死按钮。
		SplitSelected(SplitAmount);
		return;
	}
	PlayClick();
	OpenSplitSelector();
}

void ULDBackpackWidget::OpenSplitSelector()
{
	bSplitSelectorOpen = true;
	// 与操作行互换显隐：选择器在详情列内，面板总高/落位不变。
	auto SetRowVisible = [](UWidget* Row, UWidget* Fallback, bool bVisible)
	{
		UWidget* Target = Row ? Row : Fallback;
		if (Target)
		{
			Target->SetVisibility(bVisible
				? ESlateVisibility::Visible : ESlateVisibility::Collapsed);
		}
	};
	SetRowVisible(UseRow.Get(), BtnUse.Get(), false);
	SetRowVisible(EquipRow.Get(), BtnEquip.Get(), false);
	SetRowVisible(WearArmorRow.Get(), BtnWearArmor.Get(), false);
	SetRowVisible(DogGearActionRow.Get(), BtnDogGearEquip.Get(), false);
	SetRowVisible(WeaponRow.Get(), BtnEquipWeapon.Get(), false);
	SetRowVisible(DiscardRow.Get(), BtnDiscardOne.Get(), false);
	if (!DiscardRow && BtnDiscardAll)
	{
		BtnDiscardAll->SetVisibility(ESlateVisibility::Collapsed);
	}
	SetRowVisible(SplitRow.Get(), BtnSplitHalf.Get(), false);
	if (SplitSelectorBox)
	{
		SplitSelectorBox->SetVisibility(ESlateVisibility::Visible);
	}
	RefreshSplitSelector();
}

void ULDBackpackWidget::CloseSplitSelector()
{
	if (!bSplitSelectorOpen && !SplitSelectorBox)
	{
		return;
	}
	bSplitSelectorOpen = false;
	auto SetRowVisible = [](UWidget* Row, UWidget* Fallback)
	{
		UWidget* Target = Row ? Row : Fallback;
		if (Target)
		{
			Target->SetVisibility(ESlateVisibility::Visible);
		}
	};
	SetRowVisible(UseRow.Get(), BtnUse.Get());
	SetRowVisible(EquipRow.Get(), BtnEquip.Get());
	SetRowVisible(WearArmorRow.Get(), BtnWearArmor.Get());
	SetRowVisible(DogGearActionRow.Get(), BtnDogGearEquip.Get());
	SetRowVisible(WeaponRow.Get(), BtnEquipWeapon.Get());
	SetRowVisible(DiscardRow.Get(), BtnDiscardOne.Get());
	if (!DiscardRow && BtnDiscardAll)
	{
		BtnDiscardAll->SetVisibility(ESlateVisibility::Visible);
	}
	SetRowVisible(SplitRow.Get(), BtnSplitHalf.Get());
	if (SplitSelectorBox)
	{
		SplitSelectorBox->SetVisibility(ESlateVisibility::Collapsed);
	}
}

void ULDBackpackWidget::RefreshSplitSelector()
{
	ULDInventoryComponent* I = Inventory.Get();
	const TArray<FLDItemStack> Slots = I ? I->GetSlots() : TArray<FLDItemStack>();
	if (!Slots.IsValidIndex(SelectedSlot) || Slots[SelectedSlot].IsEmpty())
	{
		return; // 收起由 RefreshDetail 的 bCanSplit 判定负责
	}
	const int32 Count = Slots[SelectedSlot].Count;
	const int32 MaxAmount = FMath::Max(1, Count - 1); // 源格至少留 1
	SplitAmount = FMath::Clamp(SplitAmount, 1, MaxAmount);
	if (SplitAmountText)
	{
		SplitAmountText->SetText(FText::FromString(FString::Printf(
			TEXT("拆出 ×%d（源格留 ×%d）"), SplitAmount, Count - SplitAmount)));
	}
	if (BtnSplitMinus) BtnSplitMinus->SetIsEnabled(SplitAmount > 1);
	if (BtnSplitPlus) BtnSplitPlus->SetIsEnabled(SplitAmount < MaxAmount);
	if (SliderSplitAmount)
	{
		// 程序同步滑杆量程/位置不回写（防 OnValueChanged 递归刷新）
		bRefreshingSplitSlider = true;
		SliderSplitAmount->SetMinValue(1.f);
		SliderSplitAmount->SetMaxValue(static_cast<float>(MaxAmount));
		SliderSplitAmount->SetValue(static_cast<float>(SplitAmount));
		bRefreshingSplitSlider = false;
	}
}

void ULDBackpackWidget::SetSplitAmount(int32 Amount)
{
	SplitAmount = Amount;
	RefreshSplitSelector(); // 内含钳制 1..数量-1
}

void ULDBackpackWidget::HandleSplitMinusClicked()
{
	PlayClick();
	SetSplitAmount(SplitAmount - 1);
}

void ULDBackpackWidget::HandleSplitPlusClicked()
{
	PlayClick();
	SetSplitAmount(SplitAmount + 1);
}

void ULDBackpackWidget::HandleSplitSliderChanged(float Value)
{
	if (bRefreshingSplitSlider)
	{
		return; // 程序同步触发的回调不回写（同设置面板滑杆口径）
	}
	SetSplitAmount(FMath::RoundToInt(Value)); // 步进 1，拖动即整数
}

void ULDBackpackWidget::HandleSplitConfirmClicked()
{
	SplitSelected(SplitAmount);
}

void ULDBackpackWidget::HandleSplitCancelClicked()
{
	PlayClick();
	CloseSplitSelector();
	SetStatus(TEXT("已取消拆分"), false);
}

void ULDBackpackWidget::SplitSelected(int32 Amount)
{
	ULDInventoryComponent* I = Inventory.Get();
	const TArray<FLDItemStack> Slots = I ? I->GetSlots() : TArray<FLDItemStack>();
	if (!I || !Slots.IsValidIndex(SelectedSlot) || Slots[SelectedSlot].IsEmpty())
	{
		PlayError();
		SetStatus(TEXT("拆分失败：未选中物品"), true);
		return;
	}
	// 任意数量走现成 SplitStack(格, 数量)：其内校验
	// 1<=Amount<数量、单格上限、须有空格，源格索引不变故快捷栏
	// 绑定不串格，成功广播 OnInventoryChanged（Delta 0）；
	// 失败返回 -1 且不改数据。UI 钳制只是前置，组件校验兜底。
	const int32 DestSlot = I->SplitStack(SelectedSlot, Amount);
	if (DestSlot < 0)
	{
		PlayError();
		SetStatus(TEXT("拆分失败：数量不足或背包已满"), true);
		return; // 选择器保持打开，可改数量或取消
	}
	CloseSplitSelector();
	PlayConfirm();
	SetStatus(FString::Printf(TEXT("已拆分 ×%d 到第 %d 格"), Amount, DestSlot + 1), false);
	RefreshAll(); // 选中格不变（源格仍有物），快捷栏绑定不串格
}

void ULDBackpackWidget::HandleInventoryChanged()
{
	RefreshAll();
}

void ULDBackpackWidget::HandleWeightChanged(float /*CurrentWeight*/, float /*MaxWeight*/)
{
	RefreshCells(); // 负重行在 RefreshCells 内（读组件当前值）
}

void ULDBackpackWidget::HandleHotbarChanged(int32 SelectedIndex)
{
	// 快捷栏选中格变化（物品栏点选）时目标格跟随；本面板自己
	// BindHotbar 也会广播此委托（带的是旧选中格），操作期间抑制，
	// 防目标格被冲回旧值。面板内点选目标格不经此委托。
	if (!bApplyingHotbarAction)
	{
		TargetHotbar = SelectedIndex;
	}
	RefreshTargetButtons();
	RefreshCells(); // 「已装备」徽标随当前手边格移动（事件驱动，无 Tick）
}

// ---- 护甲条 / 穿戴 / 卸下（2026-12-31）----

void ULDBackpackWidget::RebuildArmorButtonsIfNeeded()
{
	if (!ArmorSlotBox || !WidgetTree || ArmorSlotButtons.Num() == 3)
	{
		return; // 旧 WBP 无 ArmorSlotBox 时无护甲条（同拆分选择器口径）
	}
	ArmorSlotBox->ClearChildren();
	ArmorSlotButtons.Reset();
	ArmorSlotLabels.Reset();
	for (int32 i = 0; i < 3; ++i)
	{
		UButton* Btn = MakeButton(WidgetTree,
			FName(*FString::Printf(TEXT("BtnArmorSlot%d"), i)), TEXT(""), 30.f);
		// MakeButton 已塞文字控件，取出持有以便只刷文字不重建
		ArmorSlotLabels.Add(Cast<UTextBlock>(Btn->GetContent()));
		Btn->OnPressed.AddUniqueDynamic(this, &ULDBackpackWidget::HandleArmorSlotPressed);
		Btn->OnClicked.AddUniqueDynamic(this, &ULDBackpackWidget::HandleArmorSlotClicked);
		ArmorSlotButtons.Add(Btn);
		if (UHorizontalBoxSlot* S = ArmorSlotBox->AddChildToHorizontalBox(
			WrapSize(WidgetTree, Btn, 0.f, TargetButtonHeight)))
		{
			S->SetSize(FSlateChildSize(ESlateSizeRule::Fill));
			if (i > 0) S->SetPadding(FMargin(12.f, 0.f, 0.f, 0.f));
		}
	}
}

void ULDBackpackWidget::RefreshArmorStrip()
{
	ULDEquipmentComponent* E = Equipment.Get();
	ULDInventoryComponent* I = Inventory.Get();
	for (int32 i = 0; i < ArmorSlotButtons.Num(); ++i)
	{
		const FLDEquippedArmor Worn = E
			? E->GetEquippedArmor(static_cast<ELDArmorSlot>(i))
			: FLDEquippedArmor();
		if (ArmorSlotLabels.IsValidIndex(i) && ArmorSlotLabels[i])
		{
			ArmorSlotLabels[i]->SetText(FText::FromString(Worn.IsEmpty()
				? FString::Printf(TEXT("%s：未装备"), *ArmorSlotText(i))
				: FString::Printf(TEXT("%s：%s 耐久%.0f/%.0f"), *ArmorSlotText(i),
					*ItemDisplayName(Worn.ItemId, I ? I->ItemTable : nullptr),
					Worn.CurrentDurability, Worn.MaxDurability)));
		}
		if (ArmorSlotButtons[i])
		{
			// 空槽禁用（无可卸）；已装备可点卸下，触屏目标整钮 88 高
			ArmorSlotButtons[i]->SetIsEnabled(!Worn.IsEmpty());
		}
	}
	if (DefenseText)
	{
		DefenseText->SetText(FText::FromString(E
			? FString::Printf(TEXT("总防御 %.0f · 减伤 %.0f%%"),
				E->GetTotalDefense(), E->GetDamageReductionFraction() * 100.f)
			: FString(TEXT("总防御 —"))));
	}
}

// ---- 犬装备条 / 给犬装备 / 鞍袋存取（2027-01-01 集成批）----
// 入口选背包详情+犬装备条，与护甲装备流一致（Docs/DogGear.md
// §5）。鞍袋逐格存取走 ULDDogSaddlebagWidget（犬装备条「打开
// 鞍袋」广播请求、HUD 开面板）；详情「存入鞍袋」保留作快捷
// 存入。所有返还走 GrantItemWithDurability/GrantItems（满包
// 进溢出暂存，不丢不刷满）。

ULDDogGearComponent* ULDBackpackWidget::ResolveDogGear()
{
	if (ULDDogGearComponent* G = DogGear.Get())
	{
		return G;
	}
	// 全图一只犬：面板刷新/点击时查一次（不轮询），绑委托
	// 事件驱动刷新犬装备条
	TArray<AActor*> Dogs;
	UGameplayStatics::GetAllActorsOfClass(this, ALDCompanionDog::StaticClass(), Dogs);
	for (AActor* Actor : Dogs)
	{
		ALDCompanionDog* Dog = Cast<ALDCompanionDog>(Actor);
		if (Dog && !Dog->IsActorBeingDestroyed() && Dog->Gear)
		{
			DogGear = Dog->Gear;
			Dog->Gear->OnDogGearChanged.AddUniqueDynamic(
				this, &ULDBackpackWidget::HandleDogGearChanged);
			Dog->Gear->OnDogStorageChanged.AddUniqueDynamic(
				this, &ULDBackpackWidget::HandleDogStorageChanged);
			return Dog->Gear;
		}
	}
	return nullptr;
}

void ULDBackpackWidget::RebuildDogGearButtonsIfNeeded()
{
	if (!DogGearSlotBox || !WidgetTree || DogGearSlotButtons.Num() == 3)
	{
		return;
	}
	DogGearSlotBox->ClearChildren();
	DogGearSlotButtons.Reset();
	DogGearSlotLabels.Reset();
	for (int32 i = 0; i < 3; ++i)
	{
		UButton* Btn = MakeButton(WidgetTree,
			FName(*FString::Printf(TEXT("BtnDogGearSlot%d"), i)), TEXT(""), 30.f);
		DogGearSlotLabels.Add(Cast<UTextBlock>(Btn->GetContent()));
		Btn->OnPressed.AddUniqueDynamic(this, &ULDBackpackWidget::HandleDogGearSlotPressed);
		Btn->OnClicked.AddUniqueDynamic(this, &ULDBackpackWidget::HandleDogGearSlotClicked);
		DogGearSlotButtons.Add(Btn);
		if (UHorizontalBoxSlot* S = DogGearSlotBox->AddChildToHorizontalBox(
			WrapSize(WidgetTree, Btn, 0.f, TargetButtonHeight)))
		{
			S->SetSize(FSlateChildSize(ESlateSizeRule::Fill));
			if (i > 0) S->SetPadding(FMargin(12.f, 0.f, 0.f, 0.f));
		}
	}
}

void ULDBackpackWidget::RefreshDogGearStrip()
{
	ULDDogGearComponent* G = ResolveDogGear();
	ULDInventoryComponent* I = Inventory.Get();
	static const TCHAR* SlotNames[] = { TEXT("项圈"), TEXT("鞍袋"), TEXT("背心") };
	for (int32 i = 0; i < DogGearSlotButtons.Num(); ++i)
	{
		const FLDEquippedDogGear Worn = G
			? G->GetEquippedGear(static_cast<ELDDogGearSlot>(i))
			: FLDEquippedDogGear();
		if (DogGearSlotLabels.IsValidIndex(i) && DogGearSlotLabels[i])
		{
			DogGearSlotLabels[i]->SetText(FText::FromString(!G
				? FString::Printf(TEXT("%s：无犬"), SlotNames[i])
				: Worn.IsEmpty()
					? FString::Printf(TEXT("%s：未装备"), SlotNames[i])
					: FString::Printf(TEXT("%s：%s 耐久%.0f/%.0f"), SlotNames[i],
						*ItemDisplayName(Worn.ItemId, I ? I->ItemTable : nullptr),
						Worn.CurrentDurability, Worn.MaxDurability)));
		}
		if (DogGearSlotButtons[i])
		{
			DogGearSlotButtons[i]->SetIsEnabled(G && !Worn.IsEmpty());
		}
	}
	if (BtnDogStorageWithdraw)
	{
		// 「打开鞍袋」入口（逐格面板批）：装了鞍袋才可点
		// （损坏但有滞留物可开仅取出）；未装/无犬灰显且钮面
		// 说明原因。倒地/超距不在此拦——点开时 HUD 分因 Toast。
		const FLDEquippedDogGear Bag = G
			? G->GetEquippedGear(ELDDogGearSlot::Saddlebag)
			: FLDEquippedDogGear();
		const int32 Capacity = G ? G->GetStorageCapacity() : 0;
		const int32 Used = G ? G->GetStorageUsedSlots() : 0;
		const bool bCanOpen = G && !Bag.IsEmpty()
			&& (!Bag.IsBroken() || Used > 0);
		BtnDogStorageWithdraw->SetIsEnabled(bCanOpen);
		if (DogStorageWithdrawLabel)
		{
			DogStorageWithdrawLabel->SetText(FText::FromString(!G
				? FString(TEXT("打开鞍袋（无犬）"))
				: Bag.IsEmpty()
					? FString(TEXT("打开鞍袋（未装）"))
					: Bag.IsBroken()
						? (Used > 0
							? FString::Printf(TEXT("打开鞍袋（损坏·仅取出 %d 格）"), Used)
							: FString(TEXT("打开鞍袋（已损坏）")))
						: FString::Printf(TEXT("打开鞍袋 %d/%d"), Used, Capacity)));
		}
	}
}

void ULDBackpackWidget::HandleDogGearChanged(ELDDogGearSlot /*Slot*/,
	FName /*OldItemId*/, FName /*NewItemId*/)
{
	RefreshDogGearStrip();
	RefreshDetail();
}

void ULDBackpackWidget::HandleDogStorageChanged()
{
	RefreshDogGearStrip();
	RefreshDetail();
}

void ULDBackpackWidget::HandleDogGearSlotPressed()
{
	PendingPressedDogGearSlot = -1;
	for (int32 i = 0; i < DogGearSlotButtons.Num(); ++i)
	{
		if (DogGearSlotButtons[i] && DogGearSlotButtons[i]->IsPressed())
		{
			PendingPressedDogGearSlot = i;
			return;
		}
	}
}

void ULDBackpackWidget::HandleDogGearSlotClicked()
{
	const int32 SlotIndex = PendingPressedDogGearSlot;
	PendingPressedDogGearSlot = -1;
	ULDDogGearComponent* G = ResolveDogGear();
	ULDInventoryComponent* I = Inventory.Get();
	if (!G || !I || SlotIndex < 0 || SlotIndex > 2)
	{
		PlayError();
		SetStatus(TEXT("卸下失败：未找到伙伴犬"), true);
		return;
	}
	const ELDDogGearSlot Slot = static_cast<ELDDogGearSlot>(SlotIndex);
	const FLDEquippedDogGear Worn = G->GetEquippedGear(Slot);
	if (Worn.IsEmpty() || !G->UnequipGear(Slot))
	{
		PlayError();
		SetStatus(Slot == ELDDogGearSlot::Saddlebag
			? TEXT("卸下失败：鞍袋里还有东西，先取空再卸")
			: TEXT("卸下失败：该槽未装备"), true);
		return;
	}
	I->GrantItemWithDurability(Worn.ItemId, Worn.CurrentDurability);
	PlayConfirm();
	SetStatus(FString::Printf(TEXT("已卸下犬装备：%s"),
		*ItemDisplayName(Worn.ItemId, I->ItemTable)), false);
	RefreshAll();
}

void ULDBackpackWidget::HandleDogGearEquipClicked()
{
	ULDDogGearComponent* G = ResolveDogGear();
	ULDInventoryComponent* I = Inventory.Get();
	if (!G || !I || SelectedSlot < 0)
	{
		PlayError();
		SetStatus(TEXT("给犬装备失败：未找到伙伴犬或未选中物品"), true);
		return;
	}
	FName ItemId;
	float Durability = -1.f;
	if (!I->TakeOneFromSlot(SelectedSlot, ItemId, Durability))
	{
		PlayError();
		SetStatus(TEXT("给犬装备失败：选中格已空"), true);
		return;
	}
	if (!G->IsDogGearItem(ItemId))
	{
		I->GrantItemWithDurability(ItemId, Durability);
		PlayError();
		SetStatus(TEXT("该物品不是犬装备（项圈/鞍袋/背心）"), true);
		return;
	}
	ELDDogGearSlot Slot = ELDDogGearSlot::None;
	G->GetGearSlotForItem(ItemId, Slot);
	const FLDEquippedDogGear Old = G->GetEquippedGear(Slot);
	if (!G->EquipGearWithDurability(ItemId, Durability))
	{
		// 装备被拒（如换鞍袋时旧鞍袋非空）：取出的原样还回，不吞物
		I->GrantItemWithDurability(ItemId, Durability);
		PlayError();
		SetStatus(Slot == ELDDogGearSlot::Saddlebag && !Old.IsEmpty()
			? TEXT("换鞍袋失败：旧鞍袋里还有东西，先取空再换")
			: TEXT("给犬装备失败"), true);
		return;
	}
	if (!Old.IsEmpty())
	{
		I->GrantItemWithDurability(Old.ItemId, Old.CurrentDurability);
	}
	PlayConfirm();
	SetStatus(FString::Printf(TEXT("已给伙伴犬装备：%s"),
		*ItemDisplayName(ItemId, I->ItemTable)), false);
	RefreshAll();
}

void ULDBackpackWidget::HandleDogStorageDepositClicked()
{
	ULDDogGearComponent* G = ResolveDogGear();
	ULDInventoryComponent* I = Inventory.Get();
	if (!G || !I || SelectedSlot < 0)
	{
		PlayError();
		SetStatus(TEXT("存入失败：未找到伙伴犬或未选中物品"), true);
		return;
	}
	const TArray<FLDItemStack> Slots = I->GetSlots();
	if (!Slots.IsValidIndex(SelectedSlot) || Slots[SelectedSlot].IsEmpty())
	{
		PlayError();
		SetStatus(TEXT("存入失败：选中格已空"), true);
		return;
	}
	const FLDItemStack Stack = Slots[SelectedSlot];
	if (Stack.HasDurability())
	{
		// 带耐久单件：先取单件再存，存失败原样还回
		FName ItemId;
		float Durability = -1.f;
		if (!I->TakeOneFromSlot(SelectedSlot, ItemId, Durability))
		{
			PlayError();
			SetStatus(TEXT("存入失败：选中格已空"), true);
			return;
		}
		if (!G->AddDurableItemToStorage(ItemId, Durability))
		{
			// 原样还回；脏数据耐久 -1 按无耐久单件返还
			// （GrantItemWithDurability 对 <=0 不返还不暂存）
			if (Durability > 0.f)
			{
				I->GrantItemWithDurability(ItemId, Durability);
			}
			else
			{
				I->GrantItems({ FLDItemAmount(ItemId, 1) });
			}
			PlayError();
			SetStatus(TEXT("存入失败：鞍袋已满或已损坏"), true);
			return;
		}
	}
	else
	{
		// 快捷存入同样带源格新鲜度精确交接（同档才合并、
		// 存入不洗白，与鞍袋面板存入口径一致）
		ULDFoodSpoilageComponent* Spoilage = FoodSpoilage.Get();
		const float SourceFreshness = Spoilage
			? Spoilage->GetSlotFreshness(SelectedSlot) : -1.f;
		if (Spoilage) Spoilage->RegisterSaddlebag(G);
		const int32 Moved = G->AddToStorageWithFreshness(
			Stack.ItemId, Stack.Count, SourceFreshness);
		if (Moved <= 0)
		{
			PlayError();
			SetStatus(TEXT("存入失败：鞍袋已满或已损坏"), true);
			return;
		}
		I->RemoveFromSlot(SelectedSlot, Moved); // 只扣选中格，不跨堆误扣
	}
	PlayConfirm();
	SetStatus(FString::Printf(TEXT("已存入鞍袋：%s"),
		*ItemDisplayName(Stack.ItemId, I->ItemTable)), false);
	RefreshAll();
}

void ULDBackpackWidget::HandleDogStorageWithdrawClicked()
{
	// 「打开鞍袋」入口（成员名保留旧名兼容 WBP）：广播请求
	// 由 HUD 开逐格面板并管互斥/分因 Toast（倒地/超距/未装
	// 鞍袋在 HUD 侧判定，本面板不重复判）。无 HUD 绑定时
	// （WBP 独立预览等）状态行说明，不留死按钮。
	if (!OnDogSaddlebagRequested.IsBound())
	{
		PlayError();
		SetStatus(TEXT("鞍袋面板未就绪"), true);
		return;
	}
	PlayClick();
	OnDogSaddlebagRequested.Broadcast();
}

void ULDBackpackWidget::HandleArmorSlotPressed()
{
	PendingPressedArmorSlot = -1;
	for (int32 i = 0; i < ArmorSlotButtons.Num(); ++i)
	{
		if (ArmorSlotButtons[i] && ArmorSlotButtons[i]->IsPressed())
		{
			PendingPressedArmorSlot = i;
			return;
		}
	}
}

void ULDBackpackWidget::HandleArmorSlotClicked()
{
	const int32 SlotIndex = PendingPressedArmorSlot;
	PendingPressedArmorSlot = -1;
	ULDEquipmentComponent* E = Equipment.Get();
	ULDInventoryComponent* I = Inventory.Get();
	if (!E || !I || SlotIndex < 0 || SlotIndex > 2)
	{
		PlayError();
		SetStatus(TEXT("卸下失败：装备系统未就绪"), true);
		return;
	}
	const ELDArmorSlot Slot = static_cast<ELDArmorSlot>(SlotIndex);
	const FLDEquippedArmor Worn = E->GetEquippedArmor(Slot);
	if (Worn.IsEmpty() || !E->UnequipArmor(Slot))
	{
		PlayError();
		SetStatus(TEXT("卸下失败：该槽位未装备护甲"), true);
		RefreshArmorStrip();
		return;
	}
	// 返还背包：带当前耐久独占一格，背包满/超重进带耐久溢出
	// 暂存、腾空自动补发，不丢护甲、耐久不刷满（再穿按原耐久）。
	const bool bReturnedToBag =
		I->GrantItemWithDurability(Worn.ItemId, Worn.CurrentDurability);
	PlayConfirm();
	SetStatus(!bReturnedToBag
		? FString::Printf(TEXT("已卸下%s，背包已满、腾空后自动补发"),
			*ItemDisplayName(Worn.ItemId, I->ItemTable))
		: FString::Printf(TEXT("已卸下%s"), *ItemDisplayName(Worn.ItemId, I->ItemTable)),
		false);
	RefreshAll();
}

void ULDBackpackWidget::HandleWearArmorClicked()
{
	ULDEquipmentComponent* E = Equipment.Get();
	ULDInventoryComponent* I = Inventory.Get();
	const TArray<FLDItemStack> Slots = I ? I->GetSlots() : TArray<FLDItemStack>();
	if (!E || !I || !Slots.IsValidIndex(SelectedSlot) || Slots[SelectedSlot].IsEmpty())
	{
		PlayError();
		SetStatus(TEXT("穿戴失败：未选中物品"), true);
		return;
	}
	const FName ItemId = Slots[SelectedSlot].ItemId;
	ELDArmorSlot Slot = ELDArmorSlot::None;
	FLDArmorDef ArmorDef;
	if (!E->GetArmorSlotForItem(ItemId, Slot) || !E->FindArmorDef(ItemId, ArmorDef))
	{
		PlayError();
		SetStatus(TEXT("穿戴失败：该物品不是护甲"), true);
		return;
	}
	const FLDEquippedArmor Old = E->GetEquippedArmor(Slot);
	// 从选中格取出这一件及其耐久（防同 Id 重复穿免费刷耐久，
	// 且穿上的正是选中那件、不跨堆叠拿别的同 Id 护甲）；
	// 取出失败不改装备状态。格耐久 -1（新制作/旧档）按满耐久。
	FName TakenId = NAME_None;
	float TakenDurability = -1.f;
	if (!I->TakeOneFromSlot(SelectedSlot, TakenId, TakenDurability)
		|| TakenId != ItemId)
	{
		PlayError();
		SetStatus(TEXT("穿戴失败：背包里没有这件护甲"), true);
		RefreshAll();
		return;
	}
	const float WearDurability = TakenDurability >= 0.f
		? TakenDurability : ArmorDef.MaxDurability;
	if (!E->EquipArmorWithDurability(ItemId, WearDurability))
	{
		// 理论不可达（上方已校验护甲定义；耐久 0 的损坏件会走到）；
		// 兜底把取出的还回背包（带原耐久），不吞物品、不留半截状态。
		if (TakenDurability > 0.f)
		{
			I->GrantItemWithDurability(ItemId, TakenDurability);
		}
		else if (TakenDurability < 0.f)
		{
			I->GrantItems({ FLDItemAmount(ItemId, 1) });
		}
		// TakenDurability==0 为已损坏件：不返还（损坏即消失口径）
		PlayError();
		SetStatus(TEXT("穿戴失败：护甲已损坏或定义无效"), true);
		RefreshAll();
		return;
	}
	// 同槽旧件带当前耐久返还（满/超重进带耐久溢出暂存，不刷满）。
	bool bOldQueued = false;
	if (!Old.IsEmpty())
	{
		bOldQueued = !I->GrantItemWithDurability(Old.ItemId, Old.CurrentDurability);
	}
	PlayConfirm();
	SetStatus(bOldQueued
		? FString::Printf(TEXT("已穿戴%s，换下的%s背包已满、腾空后补发"),
			*ItemDisplayName(ItemId, I->ItemTable),
			*ItemDisplayName(Old.ItemId, I->ItemTable))
		: FString::Printf(TEXT("已穿戴%s（%s）"),
			*ItemDisplayName(ItemId, I->ItemTable), *ArmorSlotText(static_cast<int32>(Slot))),
		false);
	RefreshAll();
}

void ULDBackpackWidget::HandleEquipWeaponClicked()
{
	ULDCombatComponent* C = Combat.Get();
	ULDInventoryComponent* I = Inventory.Get();
	const TArray<FLDItemStack> Slots = I ? I->GetSlots() : TArray<FLDItemStack>();
	if (!C || !I || !Slots.IsValidIndex(SelectedSlot) || Slots[SelectedSlot].IsEmpty())
	{
		PlayError();
		SetStatus(TEXT("装备失败：未选中物品"), true);
		return;
	}
	const FName ItemId = Slots[SelectedSlot].ItemId;
	if (!C->IsWeaponItem(ItemId))
	{
		PlayError();
		SetStatus(TEXT("装备失败：该物品不是可装备武器"), true);
		return;
	}
	if (Slots[SelectedSlot].Durability == 0.f)
	{
		PlayError();
		SetStatus(TEXT("装备失败：武器已损坏"), true);
		return;
	}
	// 取出单件/生成 Actor/同槽旧武器返还全在战斗组件内
	// 原子完成，失败不扣物品（见 EquipWeaponFromInventorySlot）
	if (!C->EquipWeaponFromInventorySlot(SelectedSlot))
	{
		PlayError();
		SetStatus(TEXT("装备失败：武器槽被占用或生成失败"), true);
		RefreshAll();
		return;
	}
	PlayConfirm();
	SetStatus(FString::Printf(TEXT("已装备%s到手持"),
		*ItemDisplayName(ItemId, I->ItemTable)), false);
	RefreshAll();
}

void ULDBackpackWidget::HandleUnequipWeaponClicked()
{
	ULDCombatComponent* C = Combat.Get();
	ULDInventoryComponent* I = Inventory.Get();
	if (!C || !C->IsItemEquippedWeapon(C->CurrentSlot))
	{
		PlayError();
		SetStatus(TEXT("卸下失败：当前手持不是背包装备的武器"), true);
		return;
	}
	const FName ItemId = C->GetEquippedItemId(C->CurrentSlot);
	if (!C->UnequipWeaponSlot(C->CurrentSlot))
	{
		PlayError();
		SetStatus(TEXT("卸下失败"), true);
		RefreshAll();
		return;
	}
	PlayConfirm();
	SetStatus(FString::Printf(TEXT("已卸下%s，带耐久返还背包"),
		*ItemDisplayName(ItemId, I ? I->ItemTable : nullptr)), false);
	RefreshAll();
}

void ULDBackpackWidget::HandleWeaponEquipped(ALDWeaponBase* /*Weapon*/)
{
	// 装备/切枪/卸下都走这里：详情（装备/卸下钮可用性与
	// 当前槽信息）回刷；本面板操作时委托先于 RefreshAll
	// 触发，重复刷无副作用（同护甲口径）
	RefreshDetail();
}

void ULDBackpackWidget::HandleEquipmentChanged(ELDArmorSlot /*Slot*/,
	FName /*OldItemId*/, FName /*NewItemId*/)
{
	// 穿/卸/损坏/读档恢复都走这里：护甲条 + 详情（穿戴钮可用性）回刷。
	// 本面板穿/卸时委托先于 RefreshAll 触发，重复刷无副作用。
	RefreshArmorStrip();
	RefreshDetail();
}

void ULDBackpackWidget::HandleArmorDurabilityChanged(ELDArmorSlot /*Slot*/,
	float /*CurrentDurability*/, float /*MaxDurability*/)
{
	RefreshArmorStrip(); // 受击损耗事件驱动刷耐久，不轮询
}

void ULDBackpackWidget::HandleArmorBroken(ELDArmorSlot Slot, FName ItemId)
{
	// 损坏通知入口：状态行警示色写明哪件护甲已损坏自动卸下
	// （物品不返还背包）。损坏多发生在战斗中、面板关着时，
	// 状态行文字保留到下次打开面板可见（RefreshAll 不清状态行）；
	// 随后 OnEquipmentChanged 还会再刷护甲条，这里先刷一次无害。
	ULDInventoryComponent* I = Inventory.Get();
	SetStatus(FString::Printf(TEXT("护甲已损坏：%s（%s）耐久耗尽，已自动卸下"),
		*ItemDisplayName(ItemId, I ? I->ItemTable : nullptr),
		*ArmorSlotText(static_cast<int32>(Slot))), true);
	RefreshArmorStrip();
}

// ---- 武器改装入口（内嵌 ULDWeaponModWidget，不经 HUD）----

bool ULDBackpackWidget::EnsureWeaponModPanel()
{
	if (WeaponModPanel)
	{
		return true;
	}
	if (!WidgetTree || !WidgetTree->RootWidget)
	{
		return false;
	}
	// 创建方式同 HUD 子控件（CreateWidget 无 UObject* 重载，保留具体类型）
	ULDWeaponModWidget* Panel = GetOwningPlayer()
		? CreateWidget<ULDWeaponModWidget>(GetOwningPlayer())
		: CreateWidget<ULDWeaponModWidget>(GetWorld());
	if (!Panel)
	{
		return false;
	}
	// 挂到根控件全覆盖本面板矩形：C++ 兜底根是 Canvas（全锚点），
	// WBP 根建议 Canvas/Overlay；其他 PanelWidget 直接加子兜底
	// （布局随 WBP，仍可开关，不留死入口）。
	bool bAttached = false;
	if (UCanvasPanel* Canvas = Cast<UCanvasPanel>(WidgetTree->RootWidget))
	{
		if (UCanvasPanelSlot* S = Canvas->AddChildToCanvas(Panel))
		{
			S->SetAnchors(FAnchors(0.f, 0.f, 1.f, 1.f));
			S->SetOffsets(FMargin(0.f));
			bAttached = true;
		}
	}
	else if (UOverlay* Overlay = Cast<UOverlay>(WidgetTree->RootWidget))
	{
		if (UOverlaySlot* S = Overlay->AddChildToOverlay(Panel))
		{
			S->SetHorizontalAlignment(HAlign_Fill);
			S->SetVerticalAlignment(VAlign_Fill);
			bAttached = true;
		}
	}
	else if (UPanelWidget* PanelRoot = Cast<UPanelWidget>(WidgetTree->RootWidget))
	{
		bAttached = PanelRoot->AddChild(Panel) != nullptr;
	}
	if (!bAttached)
	{
		return false;
	}
	WeaponModPanel = Panel;
	Panel->OnClosed.AddUniqueDynamic(this, &ULDBackpackWidget::HandleWeaponModClosed);
	Panel->SetVisibility(ESlateVisibility::Collapsed); // 默认收起，点「改装」打开
	if (Player.IsValid())
	{
		Panel->BindToPlayer(Player.Get());
	}
	return true;
}

void ULDBackpackWidget::HandleWeaponModClicked()
{
	CloseSplitSelector(); // 进改装不残留半截拆分选择
	if (!EnsureWeaponModPanel())
	{
		PlayError();
		SetStatus(TEXT("改装面板打开失败：界面未就绪"), true);
		return;
	}
	if (Player.IsValid())
	{
		WeaponModPanel->BindToPlayer(Player.Get());
	}
	bWeaponModOpen = true;
	WeaponModPanel->SetVisibility(ESlateVisibility::SelfHitTestInvisible);
	WeaponModPanel->RefreshAll(); // 当前武器方案/背包配件即时一致
	PlayClick();
}

void ULDBackpackWidget::HandleWeaponModClosed()
{
	// 改装面板「返回」：收起回背包格子（返回音已由改装面板播，
	// 这里不重复播）；装/卸改动经背包委托已刷新，仍整刷一次对齐。
	bWeaponModOpen = false;
	if (WeaponModPanel)
	{
		WeaponModPanel->SetVisibility(ESlateVisibility::Collapsed);
	}
	RefreshAll();
}

// ---- 一键整理 + 分类筛选 ----

void ULDBackpackWidget::HandleSortClicked()
{
	ULDInventoryComponent* I = Inventory.Get();
	if (!I)
	{
		PlayError();
		SetStatus(TEXT("整理失败：背包未就绪"), true);
		return;
	}
	// 整理会挪格：先收起拆分选择器防数量串格，并记下选中物品
	// 身份，整理后把选中跟随到它整理后所在格（合并后即主堆；
	// 带耐久件按耐久认件，不串到同 Id 的另一件）。
	const TArray<FLDItemStack> Before = I->GetSlots();
	const bool bHadSelection = Before.IsValidIndex(SelectedSlot)
		&& !Before[SelectedSlot].IsEmpty();
	const FName SelectedItemId = bHadSelection
		? Before[SelectedSlot].ItemId : NAME_None;
	const float SelectedDurability = bHadSelection
		? Before[SelectedSlot].Durability : -1.f;
	CloseSplitSelector();
	// 注意：筛选只影响显示，整理永远整理全包（不是只整理当前
	// 分类），否则被筛掉的物品顺序/合并永远轮不到。
	if (!I->SortInventory())
	{
		// 空包/单格/已整齐：组件未广播，UI 无需刷新。
		PlayError();
		SetStatus(TEXT("背包已整齐，无需整理"), true);
		return;
	}
	if (bHadSelection)
	{
		SelectedSlot = -1;
		const TArray<FLDItemStack> After = I->GetSlots();
		for (int32 i = 0; i < After.Num(); ++i)
		{
			if (After[i].ItemId != SelectedItemId || After[i].IsEmpty())
			{
				continue;
			}
			const bool bSamePiece = SelectedDurability >= 0.f
				? After[i].Durability == SelectedDurability
				: !After[i].HasDurability();
			if (bSamePiece)
			{
				SelectedSlot = i;
				break;
			}
		}
	}
	PlayConfirm();
	SetStatus(ActiveFilter != 0
		? TEXT("已整理全包（筛选只影响显示）")
		: TEXT("已整理背包"), false);
	RefreshAll(); // 委托已刷；这里对齐选中跟随后的高亮与详情
}

void ULDBackpackWidget::HandleFilterPressed()
{
	PendingPressedFilter = -1;
	for (int32 i = 0; i < FilterButtons.Num(); ++i)
	{
		if (FilterButtons[i] && FilterButtons[i]->IsPressed())
		{
			PendingPressedFilter = i;
			return;
		}
	}
}

void ULDBackpackWidget::HandleFilterClicked()
{
	const int32 FilterIndex = PendingPressedFilter;
	PendingPressedFilter = -1;
	if (FilterIndex < 0 || FilterIndex >= FilterCount)
	{
		return;
	}
	ActiveFilter = FilterIndex;
	ULDInventoryComponent* I = Inventory.Get();
	const TArray<FLDItemStack> Slots = I ? I->GetSlots() : TArray<FLDItemStack>();
	const UDataTable* Table = I ? I->ItemTable : nullptr;
	// 选中格被新筛选筛掉：取消选中并收起拆分选择器，
	// 详情不指向看不见的格子。
	if (Slots.IsValidIndex(SelectedSlot)
		&& !MatchesFilter(ActiveFilter, Slots[SelectedSlot], Table))
	{
		SelectedSlot = -1;
		CloseSplitSelector();
	}
	int32 MatchCount = 0;
	for (const FLDItemStack& Stack : Slots)
	{
		if (!Stack.IsEmpty() && MatchesFilter(ActiveFilter, Stack, Table))
		{
			++MatchCount;
		}
	}
	PlayClick();
	RefreshAll(); // 只切显示映射与格子显隐，不动背包数据
	SetStatus(FString::Printf(TEXT("筛选：%s（%d格）"),
		*FilterLabel(ActiveFilter), MatchCount), false);
}

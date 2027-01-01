#include "UI/LDWeaponModWidget.h"
#include "Audio/LDAudioManager.h"
#include "Combat/LDCombatComponent.h"
#include "Combat/LDCombatData.h"
#include "Combat/LDWeaponBase.h"
#include "LDPlayerCharacter.h"
#include "Styling/SlateColor.h"
#include "Styling/SlateTypes.h"
#include "Systems/LDCraftingComponent.h" // OnNearbyStationsChanged（进出台旁刷修理行）
#include "Systems/LDInventoryComponent.h"
#include "Systems/LDItemTypes.h"
#include "World/LDWorkbench.h" // WorkbenchStationTag（修理行台旁判定）
#include "UI/LDUICommon.h"
#include "Blueprint/WidgetTree.h"
#include "Components/Border.h"
#include "Components/Button.h"
#include "Components/CanvasPanel.h"
#include "Components/CanvasPanelSlot.h"
#include "Components/HorizontalBox.h"
#include "Components/HorizontalBoxSlot.h"
#include "Components/ScrollBox.h"
#include "Components/SizeBox.h"
#include "Components/TextBlock.h"
#include "Components/VerticalBox.h"
#include "Components/VerticalBoxSlot.h"

namespace
{
// 尺寸（设计单位，横屏手指口径；面板占背包矩形 1400×880）。
constexpr float HeaderButtonHeight = 104.f;
constexpr float SlotButtonHeight = 140.f;
constexpr float ModRowHeight = 104.f;

void SetFontSize(UTextBlock* Label, float Size)
{
	if (!Label) return;
	FSlateFontInfo Font = Label->GetFont();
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

FString SlotText(int32 SlotIndex)
{
	switch (SlotIndex)
	{
	case 0: return TEXT("瞄具");
	case 1: return TEXT("枪口");
	case 2: return TEXT("弹匣");
	case 3: return TEXT("握把");
	}
	return TEXT("配件");
}

FString WeaponTypeText(ELDWeaponType WeaponType)
{
	switch (WeaponType)
	{
	case ELDWeaponType::Gun:   return TEXT("枪械");
	case ELDWeaponType::Bow:   return TEXT("弓");
	case ELDWeaponType::Melee: return TEXT("近战");
	}
	return TEXT("武器");
}

// 单件配件修正短文（只写非恒等字段，与 Docs/WeaponMods.md 配件表
// 同口径）；全恒等返回「无数值修正」不留空串。
FString ModifiersShortText(const FLDWeaponModModifiers& M)
{
	TArray<FString> Parts;
	if (M.DamageMultiplier != 1.f)
		Parts.Add(FString::Printf(TEXT("伤害×%.2f"), M.DamageMultiplier));
	if (M.HeadshotMultiplierAdd != 0.f)
		Parts.Add(FString::Printf(TEXT("爆头%+.2f"), M.HeadshotMultiplierAdd));
	if (M.FireIntervalMultiplier != 1.f)
		Parts.Add(FString::Printf(TEXT("间隔×%.2f"), M.FireIntervalMultiplier));
	if (M.ReloadSecondsMultiplier != 1.f)
		Parts.Add(FString::Printf(TEXT("换弹×%.2f"), M.ReloadSecondsMultiplier));
	if (M.MagazineSizeAdd != 0)
		Parts.Add(FString::Printf(TEXT("弹匣%+d"), M.MagazineSizeAdd));
	if (M.MagazineSizeMultiplier != 1.f)
		Parts.Add(FString::Printf(TEXT("弹匣×%.1f"), M.MagazineSizeMultiplier));
	if (M.SpreadDegreesMultiplier != 1.f)
		Parts.Add(FString::Printf(TEXT("散布×%.2f"), M.SpreadDegreesMultiplier));
	if (M.RangeMultiplier != 1.f)
		Parts.Add(FString::Printf(TEXT("射程×%.2f"), M.RangeMultiplier));
	if (M.StaggerPowerMultiplier != 1.f)
		Parts.Add(FString::Printf(TEXT("硬直×%.2f"), M.StaggerPowerMultiplier));
	if (M.KnockbackMultiplier != 1.f)
		Parts.Add(FString::Printf(TEXT("击退×%.2f"), M.KnockbackMultiplier));
	if (M.StaminaCostMultiplier != 1.f)
		Parts.Add(FString::Printf(TEXT("体力×%.2f"), M.StaminaCostMultiplier));
	if (M.DurabilityPerUseMultiplier != 1.f)
		Parts.Add(FString::Printf(TEXT("耐久消耗×%.2f"), M.DurabilityPerUseMultiplier));
	if (M.MeleeArcHalfAngleAdd != 0.f)
		Parts.Add(FString::Printf(TEXT("扇形%+.0f°"), M.MeleeArcHalfAngleAdd));
	return Parts.IsEmpty() ? FString(TEXT("无数值修正"))
		: FString::Join(Parts, TEXT(" · "));
}
} // namespace

void ULDWeaponModWidget::NativeConstruct()
{
	Super::NativeConstruct();
	// 根不吃触摸：面板吃，空白穿透到摇杆/视角（不暂停游戏，
	// 跟随背包/制作面板惯例；内嵌背包时宿主收起本面板回背包）。
	SetVisibility(ESlateVisibility::SelfHitTestInvisible);
	BuildFallbackIfNeeded();
	if (BtnClose) BtnClose->OnClicked.AddUniqueDynamic(this, &ULDWeaponModWidget::HandleCloseClicked);
	if (BtnRepair) BtnRepair->OnClicked.AddUniqueDynamic(this, &ULDWeaponModWidget::HandleRepairClicked);
	ResolveComponents(); // BindToPlayer 可能早于构造，这里补接委托
	RefreshAll();
}

void ULDWeaponModWidget::NativeDestruct()
{
	UnbindDelegates();
	Super::NativeDestruct();
}

void ULDWeaponModWidget::BuildFallbackIfNeeded()
{
	if (!WidgetTree)
	{
		return;
	}
	const bool bAllBound = PanelBorder && WeaponNameText && BtnClose && SlotBox
		&& SummaryText && RepairText && BtnRepair && ModListBox && StatusText;
	if (bAllBound)
	{
		return;
	}

	UCanvasPanel* Root = WidgetTree->ConstructWidget<UCanvasPanel>(
		UCanvasPanel::StaticClass(), TEXT("WeaponModRoot"));
	WidgetTree->RootWidget = Root;

	// 面板占满宿主给的矩形（背包内嵌时即背包 1400×880，见头文件）。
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

	// 标题行：武器改装 + 当前武器 + 返回（回背包/宿主收起）
	UHorizontalBox* Header = WidgetTree->ConstructWidget<UHorizontalBox>(UHorizontalBox::StaticClass());
	UTextBlock* Title = MakeText(WidgetTree, TEXT("武器改装"), LDUIColors::PaperText, 44.f);
	if (UHorizontalBoxSlot* S = Header->AddChildToHorizontalBox(Title))
	{
		S->SetSize(FSlateChildSize(ESlateSizeRule::Automatic));
		S->SetVerticalAlignment(VAlign_Center);
		S->SetPadding(FMargin(0.f, 0.f, 32.f, 0.f));
	}
	WeaponNameText = MakeText(WidgetTree, TEXT(""), LDUIColors::MutedText, 36.f);
	if (UHorizontalBoxSlot* S = Header->AddChildToHorizontalBox(WeaponNameText.Get()))
	{
		S->SetSize(FSlateChildSize(ESlateSizeRule::Fill));
		S->SetVerticalAlignment(VAlign_Center);
	}
	BtnClose = MakeButton(WidgetTree, TEXT("BtnClose"), TEXT("返回"));
	if (UHorizontalBoxSlot* S = Header->AddChildToHorizontalBox(
		WrapSize(WidgetTree, BtnClose.Get(), 220.f, HeaderButtonHeight)))
	{
		S->SetSize(FSlateChildSize(ESlateSizeRule::Automatic));
		S->SetPadding(FMargin(12.f, 0.f, 0.f, 0.f));
	}
	AddContentRow(Header, false, 0.f);

	// 四槽条：瞄具/枪口/弹匣/握把，点已装槽卸下（钮由
	// RebuildSlotButtonsIfNeeded 生成进 SlotBox，恒 4 个）。
	SlotBox = WidgetTree->ConstructWidget<UHorizontalBox>(
		UHorizontalBox::StaticClass(), TEXT("SlotBox"));
	AddContentRow(WrapSize(WidgetTree, SlotBox.Get(), 0.f, SlotButtonHeight), false, 12.f);

	// 修正汇总（原值→有效值对照，自动换行两三行）
	SummaryText = MakeText(WidgetTree, TEXT(""), LDUIColors::PaperText, 32.f);
	AddContentRow(SummaryText.Get(), false, 12.f);

	// 修理行：耐久/造价文本（Fill）+「修理」钮（触屏大钮，
	// 与标题行返回钮同高；恒可点，失败原因走状态行）
	UHorizontalBox* RepairRow = WidgetTree->ConstructWidget<UHorizontalBox>(UHorizontalBox::StaticClass());
	RepairText = MakeText(WidgetTree, TEXT(""), LDUIColors::PaperText, 32.f);
	if (UHorizontalBoxSlot* S = RepairRow->AddChildToHorizontalBox(RepairText.Get()))
	{
		S->SetSize(FSlateChildSize(ESlateSizeRule::Fill));
		S->SetVerticalAlignment(VAlign_Center);
	}
	BtnRepair = MakeButton(WidgetTree, TEXT("BtnRepair"), TEXT("修理（回满）"));
	if (UHorizontalBoxSlot* S = RepairRow->AddChildToHorizontalBox(
		WrapSize(WidgetTree, BtnRepair.Get(), 300.f, HeaderButtonHeight)))
	{
		S->SetSize(FSlateChildSize(ESlateSizeRule::Automatic));
		S->SetPadding(FMargin(12.f, 0.f, 0.f, 0.f));
	}
	AddContentRow(RepairRow, false, 12.f);

	AddContentRow(MakeText(WidgetTree, TEXT("背包配件（点选安装到当前武器）"),
		LDUIColors::MutedText, 30.f), false, 16.f);
	EmptyText = MakeText(WidgetTree,
		TEXT("背包里没有配件。配件可在工作台制作，或向游商购买。"),
		LDUIColors::MutedText, 32.f);
	AddContentRow(EmptyText.Get(), false, 8.f);

	// 配件列表滚动区（行由 C++ 生成进 ModListBox）
	UScrollBox* ListScroll = WidgetTree->ConstructWidget<UScrollBox>(
		UScrollBox::StaticClass(), TEXT("ModListScroll"));
	ModListBox = WidgetTree->ConstructWidget<UVerticalBox>(
		UVerticalBox::StaticClass(), TEXT("ModListBox"));
	ListScroll->AddChild(ModListBox);
	AddContentRow(ListScroll, true, 8.f);

	StatusText = MakeText(WidgetTree, TEXT(""), LDUIColors::PaperText, 32.f);
	AddContentRow(WrapSize(WidgetTree, StatusText.Get(), 0.f, 56.f), false, 8.f);
}

void ULDWeaponModWidget::BindToPlayer(ALDPlayerCharacter* InPlayer)
{
	if (Player.Get() != InPlayer)
	{
		UnbindDelegates();
		Player = InPlayer;
		WeaponMods.Reset();
		Inventory.Reset();
		Combat.Reset();
		Crafting.Reset();
	}
	ResolveComponents();
	RefreshAll();
}

void ULDWeaponModWidget::ResolveComponents()
{
	ALDPlayerCharacter* P = Player.Get();
	if (!P)
	{
		return;
	}
	if (!WeaponMods.IsValid())
	{
		WeaponMods = P->WeaponMods ? P->WeaponMods
			: P->FindComponentByClass<ULDWeaponModComponent>();
	}
	if (!Inventory.IsValid())
	{
		Inventory = P->InventoryComp ? P->InventoryComp
			: P->FindComponentByClass<ULDInventoryComponent>();
	}
	if (!Combat.IsValid())
	{
		Combat = P->Combat ? P->Combat
			: P->FindComponentByClass<ULDCombatComponent>();
	}
	if (!Crafting.IsValid())
	{
		Crafting = P->Crafting ? P->Crafting
			: P->FindComponentByClass<ULDCraftingComponent>();
	}
	// 事件驱动刷新（AddUnique 防重复绑定；无 Tick 轮询）
	if (ULDWeaponModComponent* M = WeaponMods.Get())
	{
		M->OnModsChanged.AddUniqueDynamic(this, &ULDWeaponModWidget::HandleModsChanged);
		M->OnWeaponRepaired.AddUniqueDynamic(this, &ULDWeaponModWidget::HandleWeaponRepaired);
	}
	if (ULDInventoryComponent* I = Inventory.Get())
	{
		I->OnInventoryChanged.AddUniqueDynamic(this, &ULDWeaponModWidget::HandleInventoryChanged);
	}
	if (ULDCombatComponent* C = Combat.Get())
	{
		C->OnWeaponEquipped.AddUniqueDynamic(this, &ULDWeaponModWidget::HandleWeaponEquipped);
	}
	if (ULDCraftingComponent* Cr = Crafting.Get())
	{
		Cr->OnNearbyStationsChanged.AddUniqueDynamic(this, &ULDWeaponModWidget::HandleNearbyStationsChanged);
	}
}

void ULDWeaponModWidget::UnbindDelegates()
{
	if (ULDWeaponModComponent* M = WeaponMods.Get())
	{
		M->OnModsChanged.RemoveDynamic(this, &ULDWeaponModWidget::HandleModsChanged);
		M->OnWeaponRepaired.RemoveDynamic(this, &ULDWeaponModWidget::HandleWeaponRepaired);
	}
	if (ULDInventoryComponent* I = Inventory.Get())
	{
		I->OnInventoryChanged.RemoveDynamic(this, &ULDWeaponModWidget::HandleInventoryChanged);
	}
	if (ULDCombatComponent* C = Combat.Get())
	{
		C->OnWeaponEquipped.RemoveDynamic(this, &ULDWeaponModWidget::HandleWeaponEquipped);
	}
	if (ULDCraftingComponent* Cr = Crafting.Get())
	{
		Cr->OnNearbyStationsChanged.RemoveDynamic(this, &ULDWeaponModWidget::HandleNearbyStationsChanged);
	}
}

ALDWeaponBase* ULDWeaponModWidget::CurrentWeapon(FName& OutWeaponId,
	ELDWeaponType& OutWeaponType) const
{
	OutWeaponId = NAME_None;
	OutWeaponType = ELDWeaponType::Gun;
	ULDCombatComponent* C = Combat.Get();
	ALDWeaponBase* Weapon = C ? C->GetCurrentWeapon() : nullptr;
	if (!Weapon || !Weapon->Data || Weapon->Data->WeaponId.IsNone())
	{
		return nullptr;
	}
	OutWeaponId = Weapon->Data->WeaponId;
	OutWeaponType = Weapon->Data->WeaponType;
	return Weapon;
}

FString ULDWeaponModWidget::ModDisplayName(FName ItemId) const
{
	// 配件定义中文名优先，其次物品表，最后 Id（同背包详情口径）。
	ULDWeaponModComponent* M = WeaponMods.Get();
	FLDWeaponModDef Def;
	if (M && M->FindModDef(ItemId, Def) && !Def.DisplayName.IsEmpty())
	{
		return Def.DisplayName.ToString();
	}
	ULDInventoryComponent* I = Inventory.Get();
	const FLDItemDef* ItemDef = LDItems::FindDef(ItemId, I ? I->ItemTable : nullptr);
	return (ItemDef && !ItemDef->DisplayName.IsEmpty())
		? ItemDef->DisplayName.ToString() : ItemId.ToString();
}

bool ULDWeaponModWidget::IsInOverflow(FName ItemId) const
{
	ULDInventoryComponent* I = Inventory.Get();
	if (!I || ItemId.IsNone())
	{
		return false;
	}
	for (const FLDItemAmount& Pending : I->GetPendingOverflow())
	{
		if (Pending.ItemId == ItemId && Pending.Count > 0)
		{
			return true;
		}
	}
	return false;
}

void ULDWeaponModWidget::RefreshAll()
{
	FName WeaponId;
	ELDWeaponType WeaponType;
	ALDWeaponBase* Weapon = CurrentWeapon(WeaponId, WeaponType);
	if (WeaponNameText)
	{
		WeaponNameText->SetText(FText::FromString(Weapon
			? FString::Printf(TEXT("当前武器：%s（%s）"),
				Weapon->Data->DisplayName.IsEmpty()
					? *WeaponId.ToString() : *Weapon->Data->DisplayName.ToString(),
				*WeaponTypeText(WeaponType))
			: FString(TEXT("当前未持有武器——切到武器后再改装（方案按武器保存）"))));
	}
	RebuildSlotButtonsIfNeeded();
	RefreshSlots();
	RefreshSummary();
	RefreshRepair();
	TArray<FName> ModIds;
	TArray<int32> ModCounts;
	CollectBackpackMods(ModIds, ModCounts);
	RebuildModRowsIfNeeded(ModIds);
	RefreshModRows();
	if (EmptyText)
	{
		EmptyText->SetVisibility(ModIds.IsEmpty()
			? ESlateVisibility::HitTestInvisible : ESlateVisibility::Collapsed);
	}
}

void ULDWeaponModWidget::RebuildSlotButtonsIfNeeded()
{
	if (!SlotBox || !WidgetTree || SlotButtons.Num() == 4)
	{
		return;
	}
	SlotBox->ClearChildren();
	SlotButtons.Reset();
	SlotLabels.Reset();
	for (int32 i = 0; i < 4; ++i)
	{
		UButton* Btn = MakeButton(WidgetTree,
			FName(*FString::Printf(TEXT("BtnModSlot%d"), i)), TEXT(""), 32.f);
		// MakeButton 已塞文字控件，取出持有以便只刷文字不重建
		SlotLabels.Add(Cast<UTextBlock>(Btn->GetContent()));
		Btn->OnPressed.AddUniqueDynamic(this, &ULDWeaponModWidget::HandleSlotPressed);
		Btn->OnClicked.AddUniqueDynamic(this, &ULDWeaponModWidget::HandleSlotClicked);
		SlotButtons.Add(Btn);
		if (UHorizontalBoxSlot* S = SlotBox->AddChildToHorizontalBox(
			WrapSize(WidgetTree, Btn, 0.f, SlotButtonHeight)))
		{
			S->SetSize(FSlateChildSize(ESlateSizeRule::Fill));
			if (i > 0) S->SetPadding(FMargin(12.f, 0.f, 0.f, 0.f));
		}
	}
}

void ULDWeaponModWidget::RefreshSlots()
{
	FName WeaponId;
	ELDWeaponType WeaponType;
	ALDWeaponBase* Weapon = CurrentWeapon(WeaponId, WeaponType);
	ULDWeaponModComponent* M = WeaponMods.Get();
	for (int32 i = 0; i < SlotButtons.Num(); ++i)
	{
		const ELDWeaponModSlot Slot = static_cast<ELDWeaponModSlot>(i);
		const FName Installed = (Weapon && M)
			? M->GetInstalledMod(WeaponId, Slot) : NAME_None;
		// 弓/近战只有握把槽开放（组件适用性口径，这里只做展示）：
		// 其余槽显示「不适用」禁用，不出现石斧装 4 倍镜的入口。
		const bool bSlotOpen = WeaponType == ELDWeaponType::Gun
			|| Slot == ELDWeaponModSlot::Grip;
		if (SlotLabels.IsValidIndex(i) && SlotLabels[i])
		{
			FString Label;
			if (!Weapon)
			{
				Label = FString::Printf(TEXT("%s\n—"), *SlotText(i));
			}
			else if (!bSlotOpen)
			{
				Label = FString::Printf(TEXT("%s\n不适用"), *SlotText(i));
			}
			else if (Installed.IsNone())
			{
				Label = FString::Printf(TEXT("%s\n空槽"), *SlotText(i));
			}
			else
			{
				Label = FString::Printf(TEXT("%s\n%s\n点按卸下"),
					*SlotText(i), *ModDisplayName(Installed));
			}
			SlotLabels[i]->SetText(FText::FromString(Label));
		}
		if (SlotButtons[i])
		{
			// 只有已装槽可点（卸下）；空槽/不适用/无武器禁用，
			// 安装走下方背包配件列表点选。
			SlotButtons[i]->SetIsEnabled(Weapon && bSlotOpen && !Installed.IsNone());
			SlotButtons[i]->SetBackgroundColor(!Installed.IsNone()
				? LDUIColors::ButtonPressed : LDUIColors::ButtonNormal);
		}
	}
}

void ULDWeaponModWidget::RefreshSummary()
{
	if (!SummaryText)
	{
		return;
	}
	FName WeaponId;
	ELDWeaponType WeaponType;
	ALDWeaponBase* Weapon = CurrentWeapon(WeaponId, WeaponType);
	ULDWeaponModComponent* M = WeaponMods.Get();
	if (!Weapon || !M)
	{
		SummaryText->SetText(FText::FromString(
			TEXT("修正汇总：—（无当前武器或改装系统未就绪）")));
		return;
	}
	const ULDWeaponData* Data = Weapon->Data;
	const FLDWeaponModModifiers Mods = M->GetModModifiers(WeaponId);
	TArray<FString> Parts;
	// 主属性恒显示（原值→有效值对照；无修正只显示原值），
	// 换算走组件 ApplyTo* 纯函数，与武器实际注入同公式。
	const float EffDamage = ULDWeaponModComponent::ApplyToDamage(Data->BaseDamage, Mods);
	Parts.Add(Mods.DamageMultiplier == 1.f
		? FString::Printf(TEXT("伤害 %.1f"), Data->BaseDamage)
		: FString::Printf(TEXT("伤害 %.1f→%.1f"), Data->BaseDamage, EffDamage));
	if (Data->HeadshotMultiplier > 1.f || Mods.HeadshotMultiplierAdd != 0.f)
	{
		const float EffHeadshot = ULDWeaponModComponent::ApplyToHeadshotMultiplier(
			Data->HeadshotMultiplier, Mods);
		Parts.Add(Mods.HeadshotMultiplierAdd == 0.f
			? FString::Printf(TEXT("爆头 ×%.2f"), Data->HeadshotMultiplier)
			: FString::Printf(TEXT("爆头 ×%.2f→×%.2f"),
				Data->HeadshotMultiplier, EffHeadshot));
	}
	const float EffInterval = ULDWeaponModComponent::ApplyToFireInterval(
		Data->FireInterval, Mods);
	Parts.Add(Mods.FireIntervalMultiplier == 1.f
		? FString::Printf(TEXT("间隔 %gs"), Data->FireInterval)
		: FString::Printf(TEXT("间隔 %g→%gs"), Data->FireInterval, EffInterval));
	if (Data->MagazineSize > 0)
	{
		const int32 EffMagazine = ULDWeaponModComponent::ApplyToMagazineSize(
			Data->MagazineSize, Mods);
		Parts.Add(EffMagazine == Data->MagazineSize
			? FString::Printf(TEXT("弹匣 %d"), Data->MagazineSize)
			: FString::Printf(TEXT("弹匣 %d→%d"), Data->MagazineSize, EffMagazine));
		const float EffReload = ULDWeaponModComponent::ApplyToReloadSeconds(
			Data->ReloadSeconds, Mods);
		Parts.Add(Mods.ReloadSecondsMultiplier == 1.f
			? FString::Printf(TEXT("换弹 %.2fs"), Data->ReloadSeconds)
			: FString::Printf(TEXT("换弹 %.2f→%.2fs"),
				Data->ReloadSeconds, EffReload));
	}
	// 次属性只在有修正时显示（散布只对枪械生效，弓不读散布字段，
	// 不在弓汇总里冒充生效；射程枪/弓以米显示）。
	if (WeaponType == ELDWeaponType::Gun && Mods.SpreadDegreesMultiplier != 1.f)
	{
		Parts.Add(FString::Printf(TEXT("散布 %.2f°→%.2f°"), Data->SpreadDegrees,
			ULDWeaponModComponent::ApplyToSpreadDegrees(Data->SpreadDegrees, Mods)));
	}
	if (WeaponType != ELDWeaponType::Melee && Mods.RangeMultiplier != 1.f)
	{
		Parts.Add(FString::Printf(TEXT("射程 %.0f→%.0fm"), Data->Range / 100.f,
			ULDWeaponModComponent::ApplyToRange(Data->Range, Mods) / 100.f));
	}
	if (Mods.StaggerPowerMultiplier != 1.f)
		Parts.Add(FString::Printf(TEXT("硬直×%.2f"), Mods.StaggerPowerMultiplier));
	if (Mods.KnockbackMultiplier != 1.f)
		Parts.Add(FString::Printf(TEXT("击退×%.2f"), Mods.KnockbackMultiplier));
	if (Mods.StaminaCostMultiplier != 1.f)
		Parts.Add(FString::Printf(TEXT("体力×%.2f"), Mods.StaminaCostMultiplier));
	if (Mods.DurabilityPerUseMultiplier != 1.f)
		Parts.Add(FString::Printf(TEXT("耐久消耗×%.2f"), Mods.DurabilityPerUseMultiplier));
	if (Mods.MeleeArcHalfAngleAdd != 0.f)
		Parts.Add(FString::Printf(TEXT("扇形 %+.0f°"), Mods.MeleeArcHalfAngleAdd));
	SummaryText->SetText(FText::FromString(FString::Printf(TEXT("修正汇总%s：%s"),
		Mods.IsIdentity() ? TEXT("（未装配件）") : TEXT(""),
		*FString::Join(Parts, TEXT(" · ")))));
}

void ULDWeaponModWidget::RefreshRepair()
{
	if (!RepairText)
	{
		return;
	}
	FName WeaponId;
	ELDWeaponType WeaponType;
	ALDWeaponBase* Weapon = CurrentWeapon(WeaponId, WeaponType);
	ULDWeaponModComponent* M = WeaponMods.Get();
	if (!Weapon || !M)
	{
		RepairText->SetText(FText::FromString(
			TEXT("武器修理：—（在工作台旁修当前手持武器）")));
		RepairText->SetColorAndOpacity(FSlateColor(LDUIColors::MutedText));
		return;
	}
	const ULDWeaponData* Data = Weapon->Data;
	if (Data->MaxDurability <= 0.f)
	{
		RepairText->SetText(FText::FromString(TEXT("武器耐久：不损坏，无需修理")));
		RepairText->SetColorAndOpacity(FSlateColor(LDUIColors::MutedText));
		return;
	}
	// 造价/可修判定走组件预检（与实际扣除同公式）；这里只拼展示：
	// 耐久现状（损坏/钝刃标注与武器侧判定同口径）+ 每项材料
	// 需/有 + 台旁状态，材料不够时该项仍显示、点修理给差额原因。
	TArray<FLDItemAmount> Costs;
	FString Reason;
	M->CanRepairWeapon(Weapon, Costs, Reason);
	FString State;
	if (Weapon->IsBroken())
	{
		State = TEXT("（已损坏，无法攻击）");
	}
	else if (Data->WornThresholdFraction > 0.f
		&& Weapon->GetDurabilityFraction() < Data->WornThresholdFraction)
	{
		State = TEXT("（钝刃，伤害打折）");
	}
	ULDInventoryComponent* I = Inventory.Get();
	TArray<FString> CostParts;
	for (const FLDItemAmount& Cost : Costs)
	{
		const FLDItemDef* Def = LDItems::FindDef(Cost.ItemId,
			I ? I->ItemTable : nullptr);
		const FString Name = (Def && !Def->DisplayName.IsEmpty())
			? Def->DisplayName.ToString() : Cost.ItemId.ToString();
		CostParts.Add(FString::Printf(TEXT("%s ×%d（有 %d）"),
			*Name, Cost.Count, I ? I->CountItem(Cost.ItemId) : 0));
	}
	const ULDCraftingComponent* Cr = Crafting.Get();
	const bool bNearWorkbench = Cr
		&& Cr->IsNearStation(ALDWorkbench::WorkbenchStationTag());
	RepairText->SetText(FText::FromString(Costs.IsEmpty()
		? FString::Printf(TEXT("武器耐久 %.0f/%.0f%s"),
			Weapon->Durability, Data->MaxDurability, *State)
		: FString::Printf(TEXT("武器耐久 %.0f/%.0f%s · 修理回满需 %s · %s"),
			Weapon->Durability, Data->MaxDurability, *State,
			*FString::Join(CostParts, TEXT(" + ")),
			bNearWorkbench ? TEXT("已在工作台旁") : TEXT("需在工作台旁"))));
	RepairText->SetColorAndOpacity(FSlateColor(Weapon->IsBroken()
		? LDUIColors::LowWarning : LDUIColors::PaperText));
	// 钮恒可点（失败走 PlayUIError+状态行原因）；可修时高亮提示
	if (BtnRepair)
	{
		BtnRepair->SetBackgroundColor(Reason.IsEmpty()
			? LDUIColors::ButtonPressed : LDUIColors::ButtonNormal);
	}
}

void ULDWeaponModWidget::CollectBackpackMods(TArray<FName>& OutIds,
	TArray<int32>& OutCounts) const
{
	OutIds.Reset();
	OutCounts.Reset();
	ULDInventoryComponent* I = Inventory.Get();
	ULDWeaponModComponent* M = WeaponMods.Get();
	if (!I || !M)
	{
		return;
	}
	// 聚合背包全部配件物品（首见顺序稳定，行不跳位）；不适用
	// 当前武器的也列出并注明原因，点选走失败反馈，不藏不吞。
	for (const FLDItemStack& Stack : I->GetSlots())
	{
		if (Stack.IsEmpty() || !M->IsModItem(Stack.ItemId))
		{
			continue;
		}
		const int32 Index = OutIds.IndexOfByKey(Stack.ItemId);
		if (Index == INDEX_NONE)
		{
			OutIds.Add(Stack.ItemId);
			OutCounts.Add(Stack.Count);
		}
		else
		{
			OutCounts[Index] += Stack.Count;
		}
	}
}

void ULDWeaponModWidget::RebuildModRowsIfNeeded(const TArray<FName>& ModIds)
{
	if (!ModListBox || !WidgetTree || RowItemIds == ModIds || bInModRowAction)
	{
		return; // 行动作执行中延迟重建（见头文件 bInModRowAction）
	}
	ModListBox->ClearChildren();
	ModRowButtons.Reset();
	ModRowLabels.Reset();
	RowItemIds = ModIds;
	for (int32 i = 0; i < ModIds.Num(); ++i)
	{
		UButton* Btn = MakeButton(WidgetTree,
			FName(*FString::Printf(TEXT("BtnModRow_%d"), i)), TEXT(""), 32.f);
		ModRowLabels.Add(Cast<UTextBlock>(Btn->GetContent()));
		Btn->OnPressed.AddUniqueDynamic(this, &ULDWeaponModWidget::HandleModRowPressed);
		Btn->OnClicked.AddUniqueDynamic(this, &ULDWeaponModWidget::HandleModRowClicked);
		ModRowButtons.Add(Btn);
		if (UVerticalBoxSlot* S = ModListBox->AddChildToVerticalBox(
			WrapSize(WidgetTree, Btn, 0.f, ModRowHeight)))
		{
			S->SetSize(FSlateChildSize(ESlateSizeRule::Automatic));
			if (i > 0) S->SetPadding(FMargin(0.f, 8.f, 0.f, 0.f));
		}
	}
}

void ULDWeaponModWidget::RefreshModRows()
{
	FName WeaponId;
	ELDWeaponType WeaponType;
	ALDWeaponBase* Weapon = CurrentWeapon(WeaponId, WeaponType);
	ULDWeaponModComponent* M = WeaponMods.Get();
	TArray<FName> ModIds;
	TArray<int32> ModCounts;
	CollectBackpackMods(ModIds, ModCounts);
	for (int32 i = 0; i < ModRowButtons.Num(); ++i)
	{
		if (!RowItemIds.IsValidIndex(i))
		{
			continue;
		}
		const FName ItemId = RowItemIds[i];
		const int32 CountIndex = ModIds.IndexOfByKey(ItemId);
		const int32 Count = CountIndex == INDEX_NONE ? 0 : ModCounts[CountIndex];
		FLDWeaponModDef Def;
		const bool bHasDef = M && M->FindModDef(ItemId, Def);
		FString State;
		if (!Weapon)
		{
			State = TEXT("未持有武器");
		}
		else if (!bHasDef)
		{
			State = TEXT("定义无效");
		}
		else if (M->GetInstalledMod(WeaponId, Def.Slot) == ItemId)
		{
			State = TEXT("已装在这把武器上");
		}
		else if (!Def.AllowsWeaponType(WeaponType))
		{
			State = TEXT("不适用当前武器");
		}
		else
		{
			const FName Occupant = M->GetInstalledMod(WeaponId, Def.Slot);
			State = Occupant.IsNone() ? FString(TEXT("点选安装"))
				: FString::Printf(TEXT("替换%s（旧件返还背包）"),
					*ModDisplayName(Occupant));
		}
		if (ModRowLabels.IsValidIndex(i) && ModRowLabels[i])
		{
			ModRowLabels[i]->SetText(FText::FromString(bHasDef
				? FString::Printf(TEXT("%s ×%d · %s槽 · %s · %s"),
					*ModDisplayName(ItemId), Count,
					*SlotText(static_cast<int32>(Def.Slot)),
					*ModifiersShortText(Def.Modifiers), *State)
				: FString::Printf(TEXT("%s ×%d · %s"),
					*ModDisplayName(ItemId), Count, *State)));
		}
		if (ModRowButtons[i])
		{
			// 行恒可点：不适用/已装/无武器点选走 CanInstallMod
			// 失败反馈（PlayUIError+原因），不做无响应死按钮。
			ModRowButtons[i]->SetIsEnabled(Count > 0);
		}
	}
}

void ULDWeaponModWidget::SetStatus(const FString& Text, bool bError)
{
	if (StatusText)
	{
		StatusText->SetText(FText::FromString(Text));
		StatusText->SetColorAndOpacity(FSlateColor(
			bError ? LDUIColors::LowWarning : LDUIColors::PaperText));
	}
}

void ULDWeaponModWidget::PlayError()
{
	if (ULDAudioManager* Audio = ULDAudioManager::Get(this)) Audio->PlayUIError();
}

void ULDWeaponModWidget::PlayConfirm()
{
	if (ULDAudioManager* Audio = ULDAudioManager::Get(this)) Audio->PlayUIConfirm();
}

void ULDWeaponModWidget::PlayClick()
{
	if (ULDAudioManager* Audio = ULDAudioManager::Get(this)) Audio->PlayUIClick();
}

void ULDWeaponModWidget::HandleCloseClicked()
{
	PlayClick();
	OnClosed.Broadcast(); // 宿主收起（背包内嵌时回背包格子）
}

void ULDWeaponModWidget::HandleSlotPressed()
{
	PendingPressedSlot = -1;
	for (int32 i = 0; i < SlotButtons.Num(); ++i)
	{
		if (SlotButtons[i] && SlotButtons[i]->IsPressed())
		{
			PendingPressedSlot = i;
			return;
		}
	}
}

void ULDWeaponModWidget::HandleSlotClicked()
{
	const int32 SlotIndex = PendingPressedSlot;
	PendingPressedSlot = -1;
	FName WeaponId;
	ELDWeaponType WeaponType;
	ALDWeaponBase* Weapon = CurrentWeapon(WeaponId, WeaponType);
	ULDWeaponModComponent* M = WeaponMods.Get();
	if (!Weapon || !M || SlotIndex < 0 || SlotIndex > 3)
	{
		PlayError();
		SetStatus(TEXT("卸下失败：没有当前武器或改装系统未就绪"), true);
		return;
	}
	const ELDWeaponModSlot Slot = static_cast<ELDWeaponModSlot>(SlotIndex);
	const FName Installed = M->GetInstalledMod(WeaponId, Slot);
	if (Installed.IsNone() || !M->UninstallMod(WeaponId, Slot))
	{
		PlayError();
		SetStatus(TEXT("卸下失败：该槽位没有配件或背包不可用"), true);
		RefreshAll();
		return;
	}
	PlayConfirm();
	SetStatus(IsInOverflow(Installed)
		? FString::Printf(TEXT("已卸下%s，背包已满、腾空后自动补发"),
			*ModDisplayName(Installed))
		: FString::Printf(TEXT("已卸下%s"), *ModDisplayName(Installed)), false);
	RefreshAll(); // 委托也会刷；这里保证状态行与四槽即时一致
}

void ULDWeaponModWidget::HandleModRowPressed()
{
	PendingPressedRow = -1;
	for (int32 i = 0; i < ModRowButtons.Num(); ++i)
	{
		if (ModRowButtons[i] && ModRowButtons[i]->IsPressed())
		{
			PendingPressedRow = i;
			return;
		}
	}
}

void ULDWeaponModWidget::HandleModRowClicked()
{
	const int32 Row = PendingPressedRow;
	PendingPressedRow = -1;
	ULDWeaponModComponent* M = WeaponMods.Get();
	if (!M || !RowItemIds.IsValidIndex(Row))
	{
		PlayError();
		SetStatus(TEXT("安装失败：改装系统未就绪"), true);
		return;
	}
	const FName ItemId = RowItemIds[Row];
	FName WeaponId;
	ELDWeaponType WeaponType;
	CurrentWeapon(WeaponId, WeaponType); // 无武器时 WeaponId=None，预检给原因
	FString Reason;
	if (!M->CanInstallMod(WeaponId, WeaponType, ItemId, Reason))
	{
		PlayError();
		SetStatus(FString::Printf(TEXT("安装失败：%s"),
			Reason.IsEmpty() ? TEXT("当前不可安装") : *Reason), true);
		return;
	}
	FLDWeaponModDef Def;
	M->FindModDef(ItemId, Def); // 预检已过，定义必存在
	const FName OldMod = M->GetInstalledMod(WeaponId, Def.Slot);
	bInModRowAction = true; // InstallMod 内委托回刷期间不重建行
	const bool bInstalled = M->InstallMod(WeaponId, WeaponType, ItemId);
	bInModRowAction = false;
	if (!bInstalled)
	{
		// 预检与执行之间状态变化（背包被外部改动等）：重跑预检
		// 取当前原因，不报含糊失败。
		PlayError();
		SetStatus(FString::Printf(TEXT("安装失败：%s"),
			M->CanInstallMod(WeaponId, WeaponType, ItemId, Reason) || Reason.IsEmpty()
				? TEXT("当前不可安装") : *Reason), true);
		RefreshAll();
		return;
	}
	PlayConfirm();
	if (!OldMod.IsNone() && IsInOverflow(OldMod))
	{
		SetStatus(FString::Printf(TEXT("已安装%s，换下的%s背包已满、腾空后补发"),
			*ModDisplayName(ItemId), *ModDisplayName(OldMod)), false);
	}
	else if (!OldMod.IsNone())
	{
		SetStatus(FString::Printf(TEXT("已安装%s（%s槽，换下的%s已返还背包）"),
			*ModDisplayName(ItemId), *SlotText(static_cast<int32>(Def.Slot)),
			*ModDisplayName(OldMod)), false);
	}
	else
	{
		SetStatus(FString::Printf(TEXT("已安装%s（%s槽）"),
			*ModDisplayName(ItemId), *SlotText(static_cast<int32>(Def.Slot))), false);
	}
	RefreshAll();
}

void ULDWeaponModWidget::HandleModsChanged(FName /*WeaponId*/,
	ELDWeaponModSlot /*Slot*/, FName /*OldModItemId*/, FName /*NewModItemId*/)
{
	RefreshAll(); // 装/卸/替换/读档恢复都走这里，事件驱动不轮询
}

void ULDWeaponModWidget::HandleInventoryChanged()
{
	RefreshAll(); // 背包配件增减（制作/购买/丢弃）即时反映到列表
}

void ULDWeaponModWidget::HandleWeaponEquipped(ALDWeaponBase* /*Weapon*/)
{
	RefreshAll(); // 切武器换该武器的方案展示（方案跟 WeaponId 走）
}

void ULDWeaponModWidget::HandleRepairClicked()
{
	FName WeaponId;
	ELDWeaponType WeaponType;
	ALDWeaponBase* Weapon = CurrentWeapon(WeaponId, WeaponType);
	ULDWeaponModComponent* M = WeaponMods.Get();
	if (!Weapon || !M)
	{
		PlayError();
		SetStatus(TEXT("修理失败：没有当前武器或改装系统未就绪"), true);
		return;
	}
	// 先取造价拼成功文案（TryRepairWeapon 内扣料会触发背包委托
	// 回刷本面板，修理钮是常驻控件不重建，无销毁中执行问题）
	TArray<FLDItemAmount> Costs;
	FString Reason;
	M->CanRepairWeapon(Weapon, Costs, Reason);
	if (!M->TryRepairWeapon(Weapon, Reason))
	{
		PlayError();
		SetStatus(FString::Printf(TEXT("修理失败：%s"),
			Reason.IsEmpty() ? TEXT("当前不可修理") : *Reason), true);
		RefreshAll();
		return;
	}
	ULDInventoryComponent* I = Inventory.Get();
	TArray<FString> CostParts;
	for (const FLDItemAmount& Cost : Costs)
	{
		const FLDItemDef* Def = LDItems::FindDef(Cost.ItemId,
			I ? I->ItemTable : nullptr);
		const FString Name = (Def && !Def->DisplayName.IsEmpty())
			? Def->DisplayName.ToString() : Cost.ItemId.ToString();
		CostParts.Add(FString::Printf(TEXT("%s ×%d"), *Name, Cost.Count));
	}
	PlayConfirm();
	SetStatus(FString::Printf(TEXT("已修理，耐久回满 %.0f/%.0f（消耗 %s）"),
		Weapon->Durability, Weapon->Data->MaxDurability,
		*FString::Join(CostParts, TEXT(" + "))), false);
	RefreshAll(); // 委托也会刷；这里保证状态行与修理行即时一致
}

void ULDWeaponModWidget::HandleWeaponRepaired(FName /*WeaponId*/,
	float /*RestoredDurability*/)
{
	RefreshAll(); // 外部入口修理（如蓝图/HUD）后修理行即时跟上
}

void ULDWeaponModWidget::HandleNearbyStationsChanged()
{
	RefreshRepair(); // 进出工作台半径只影响修理行，不重建配件列表
}

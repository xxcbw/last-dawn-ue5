#pragma once
#include "CoreMinimal.h"
#include "Blueprint/UserWidget.h"
#include "Systems/LDEquipmentComponent.h" // ELDArmorSlot（装备委托参数）
#include "Systems/LDFoodSpoilageComponent.h" // ELDFoodFreshnessBand（腐败标色委托参数）
#include "Systems/LDDogGearComponent.h" // ELDDogGearSlot（犬装备委托参数）
#include "LDBackpackWidget.generated.h"

class UBorder;
class UButton;
class UHorizontalBox;
class UImage;
class USlider;
class UVerticalBox;
class UWidget;
class UTextBlock;
class UUniformGridPanel;
class ALDPlayerCharacter;
class ALDWeaponBase;
class ULDCombatComponent;
class ULDInventoryComponent;
class ULDWeaponModWidget;

DECLARE_DYNAMIC_MULTICAST_DELEGATE(FLDOnBackpackClosed);
// 犬装备条「打开鞍袋」请求：HUD 绑它开鞍袋逐格面板
// （ULDDogSaddlebagWidget，与本面板互斥由 HUD 管）；本面板
// 不直接持有鞍袋面板，避免两面板互相引用。
DECLARE_DYNAMIC_MULTICAST_DELEGATE(FLDOnDogSaddlebagRequested);

// 背包面板（C++ UMG，无 WBP 依赖，写法仿 ULDCraftBuildWidget）：
// 收纳盒「背包」条目开关（非战斗功能进收纳盒；战斗按钮常驻、物品栏
// 屏幕中间正下方布局均不动）。建议 HUD 懒创建复用、居中 1400×880
// 落位（与制作/建造面板同规格：右缘不进右下战斗区、下缘不压物品栏），
// 两面板互斥由 HUD 管。打开不暂停游戏（跟随制作/建造、设置面板惯例：
// 根 SelfHitTestInvisible，空白触摸穿透到摇杆/视角，面板内真 Button 可点）。
//
// 内容：左侧格子网格显示全部背包格（含空格，容量一眼可见），格内
// 分类色块上方叠物品图标（LDItems::ResolveIcon 解析自制图标
// /Game/UI/Icons/T_Icon_<ItemId>，资产未导入时图标隐藏、回退
// 分类色块）+ 中文名 + 数量；右侧详情（名称/分类/
// 品质/描述/数量/单件与总负重/消耗效果）+ 操作：
// - 「使用」：UseItemInSlot(选中格) 直接扣该格 1 并加生存效果，
//   不再借道快捷栏绑定；非 bUsableFromHotbar 物品按钮禁用并注明。
// - 「装备到快捷栏」：详情内 1..N 号目标格点选（默认当前选中格），
//   BindHotbar(目标, 选中格) 后 SelectHotbar(目标) 立即切到手边。
// - 「丢弃1个」/「丢弃全部」：DiscardFromSlot(选中格, 1/整格数量)，
//   成功后背包广播 OnItemDiscarded、主角在身前生成地面掉落物
//   （ALDPlayerCharacter::SpawnDiscardedDrop）；bDroppable=false
//   （任务物品）按钮禁用。
// - 「拆分…」：打开数量选择器（-/+ 步进 + 滑杆，默认一半向下取整，
//   范围 1..数量-1，确认/取消），确认调 SplitStack(选中格, 选定数量)
//   拆到第一个空格，源格至少留 1、选中格不变；数量≤1 或无空格时
//   按钮禁用，确认失败 PlayUIError 且选择器保持打开。选择器在详情
//   列内与使用/装备/丢弃/拆分行互换显隐（面板总高不变，仍在背包
//   面板内，不挡右下战斗按钮与底部物品栏）；换选格/关面板即收起。
//   格子徽标经 FindHotbarIndexForSlot 标「已装备·N」（当前手边格）
//   或「快捷栏N」（已绑未选中）。
// 整理+筛选：标题行「整理」钮调 SortInventory() 一键整理全包
// （筛选状态下也整理全包、不是只整理当前分类，状态行注明），
// 无变化 PlayError+状态行提示，已选中物品跟随到整理后所在格。
// 护甲条下分类筛选行（全部/食物水/医疗/材料/武器弹药/其他，
// 映射见 cpp MatchesFilter 注释）：只影响格子显示（匹配格紧凑
// 排到前面、其余格控件 Collapsed，不重建控件、不动背包数据），
// 选中格被筛掉时取消选中；关面板重置为「全部」，下次打开看全包。
// 顶部负重 CurrentWeight/MaxWeight，超重锈橙警示（静默、不弹窗）。
// 护甲（2026-12-31 接入）：标题行下护甲条显示头/身/腿三槽已装备
// 护甲（名称+耐久）与总防御/减伤%，点已装备槽位卸下返还背包
// （GrantItemWithDurability 带当前耐久返还，背包满进带耐久溢出
// 暂存、不丢不刷满，状态行注明）；详情选中护甲物品时「穿戴护甲」
// 可用（TakeOneFromSlot 取选中格及其耐久、EquipArmorWithDurability
// 穿上，格耐久 -1 按满耐久；同槽旧件带耐久返还），失败
// PlayUIError+状态行。背包格内护甲显示小字耐久（当前/上限，
// 低耐久变色警示），随 OnInventoryChanged 事件刷新、无 Tick。
// 护甲条在面板内部、主体行上方，不挡右下战斗按钮与中间下方
// 物品栏；详情多一行穿戴钮、详情正文 Fill 自行收缩，面板落位不变。
// 事件驱动：绑 OnInventoryChanged/OnWeightChanged/OnHotbarChanged
// 与装备组件 OnEquipmentChanged/OnArmorDurabilityChanged 刷新，
// 无 Tick、无轮询（手机省电口径）。
// 武器改装入口：标题行「改装」钮打开内嵌 ULDWeaponModWidget
// （全覆盖本面板矩形，返回广播 OnClosed 收起回背包；不经 HUD、
// 不改 HUD 面板互斥，战斗按钮与中间正下方物品栏布局不动）。
// 改装面板懒创建复用，关背包时一并收起，下次打开仍是背包格子。
// 武器装备（2027-01-01 接通）：详情「装备武器」仅选中已映射
// 武器物品时可用（ULDCombatComponent::IsWeaponItem，现含
// 石斧/木棍/木弓/长夜狙击步枪），调 EquipWeaponFromInventorySlot 取出单件
// 入武器栏并切为手持；「卸下当前武器」仅当前槽为物品装备
// 武器时可用，UnequipWeaponSlot 带耐久返还背包。战斗按钮
// 常驻与物品栏中间正下方布局不动，本面板只加一行操作钮。
//
//
// 两种用法同其他面板：①纯 C++ CreateWidget 后挂 HUD Canvas，
// NativeConstruct 代码拼控件；②WBP 子类绑同名子控件换贴图字体
// （格子与目标格按钮仍由 C++ 生成进 SlotGrid/HotbarTargetBox）。
// ⚠️ 未编译验证（本机无 UE 环境）。
UCLASS(Blueprintable)
class LASTDAWN_API ULDBackpackWidget : public UUserWidget
{
	GENERATED_BODY()
public:
	UPROPERTY(BlueprintAssignable, Category = "LastDawn|UI")
	FLDOnBackpackClosed OnClosed;
	UPROPERTY(BlueprintAssignable, Category = "LastDawn|UI")
	FLDOnDogSaddlebagRequested OnDogSaddlebagRequested;

	// 网格列数（1400 宽面板、详情占 400 时 5 列格 168 正好排满）。
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "LastDawn|UI",
		meta = (ClampMin = "3", ClampMax = "10"))
	int32 GridColumns = 5;

	// 绑定玩家并接其背包组件委托；HUD 创建面板与 BindToPlayer 时调用。
	// 重复绑定同一玩家无副作用（AddUniqueDynamic）。
	UFUNCTION(BlueprintCallable, Category = "LastDawn|UI")
	void BindToPlayer(ALDPlayerCharacter* InPlayer);

	// 按背包当前状态刷新网格/负重/详情（格子控件只在格数变化时重建，
	// 常规刷新只改文字与底色）。HUD 每次打开面板时调用。
	UFUNCTION(BlueprintCallable, Category = "LastDawn|UI")
	void RefreshAll();

	UFUNCTION(BlueprintPure, Category = "LastDawn|UI")
	int32 GetSelectedSlot() const { return SelectedSlot; }

	// HUD 收起背包时调用（CloseAllPanels/暂停/死亡/开其他面板）：
	// 内嵌改装面板与拆分选择器一并收起并重置打开状态，下次打开
	// 仍是背包格子。只切本面板 Collapsed 不够——改装面板的
	// bWeaponModOpen 不重置，RefreshAll 会把它重新顶出来。
	UFUNCTION(BlueprintCallable, Category = "LastDawn|UI")
	void NotifyClosed();

protected:
	virtual void NativeConstruct() override;
	virtual void NativeDestruct() override;

	// WBP 可选绑定（同名，缺任一则整面板走 C++ 兜底生成，
	// 与制作/建造面板 all-or-nothing 口径一致）。
	UPROPERTY(meta = (BindWidgetOptional)) TObjectPtr<UBorder> PanelBorder;
	UPROPERTY(meta = (BindWidgetOptional)) TObjectPtr<UTextBlock> WeightText;
	UPROPERTY(meta = (BindWidgetOptional)) TObjectPtr<UButton> BtnClose;
	UPROPERTY(meta = (BindWidgetOptional)) TObjectPtr<UUniformGridPanel> SlotGrid;
	UPROPERTY(meta = (BindWidgetOptional)) TObjectPtr<UTextBlock> DetailName;
	UPROPERTY(meta = (BindWidgetOptional)) TObjectPtr<UTextBlock> DetailBody;
	UPROPERTY(meta = (BindWidgetOptional)) TObjectPtr<UHorizontalBox> HotbarTargetBox;
	UPROPERTY(meta = (BindWidgetOptional)) TObjectPtr<UButton> BtnUse;
	UPROPERTY(meta = (BindWidgetOptional)) TObjectPtr<UButton> BtnEquip;
	UPROPERTY(meta = (BindWidgetOptional)) TObjectPtr<UButton> BtnDiscardOne;
	UPROPERTY(meta = (BindWidgetOptional)) TObjectPtr<UButton> BtnDiscardAll;
	UPROPERTY(meta = (BindWidgetOptional)) TObjectPtr<UButton> BtnSplitHalf;
	UPROPERTY(meta = (BindWidgetOptional)) TObjectPtr<UTextBlock> StatusText;
	// 拆分数量选择器（WBP 同名可选绑定；不绑不强制整块兜底，旧 WBP
	// 无选择器时点「拆分…」退回旧行为直接拆一半，不留死按钮）。
	UPROPERTY(meta = (BindWidgetOptional)) TObjectPtr<UVerticalBox> SplitSelectorBox;
	UPROPERTY(meta = (BindWidgetOptional)) TObjectPtr<UTextBlock> SplitAmountText;
	UPROPERTY(meta = (BindWidgetOptional)) TObjectPtr<UButton> BtnSplitMinus;
	UPROPERTY(meta = (BindWidgetOptional)) TObjectPtr<UButton> BtnSplitPlus;
	UPROPERTY(meta = (BindWidgetOptional)) TObjectPtr<USlider> SliderSplitAmount;
	UPROPERTY(meta = (BindWidgetOptional)) TObjectPtr<UButton> BtnSplitConfirm;
	UPROPERTY(meta = (BindWidgetOptional)) TObjectPtr<UButton> BtnSplitCancel;
	// 护甲条 + 穿戴钮（WBP 同名可选绑定；不绑不强制整块兜底，
	// 旧 WBP 无此三控件时无护甲入口，C++ 兜底面板自带）。
	// ArmorSlotBox 内三槽按钮仍由 C++ 生成（同 SlotGrid 口径）。
	UPROPERTY(meta = (BindWidgetOptional)) TObjectPtr<UHorizontalBox> ArmorSlotBox;
	UPROPERTY(meta = (BindWidgetOptional)) TObjectPtr<UTextBlock> DefenseText;
	UPROPERTY(meta = (BindWidgetOptional)) TObjectPtr<UButton> BtnWearArmor;
	// 装备/卸下武器钮（WBP 同名可选绑定；不绑不强制整块
	// 兜底，旧 WBP 无此二钮时无武器装备入口，C++ 兜底自带）
	UPROPERTY(meta = (BindWidgetOptional)) TObjectPtr<UButton> BtnEquipWeapon;
	UPROPERTY(meta = (BindWidgetOptional)) TObjectPtr<UButton> BtnUnequipWeapon;
	// 改装入口钮（WBP 同名可选绑定；不绑不强制整块兜底，旧 WBP
	// 无此钮时无改装入口，C++ 兜底面板自带。内嵌改装面板由 C++
	// 懒创建挂到根控件，WBP 根建议 Canvas/Overlay 全覆盖落位）。
	UPROPERTY(meta = (BindWidgetOptional)) TObjectPtr<UButton> BtnWeaponMod;
	// 整理钮 + 筛选行容器（WBP 同名可选绑定；不绑不强制整块
	// 兜底，旧 WBP 无此二控件时无整理/筛选入口，C++ 兜底面板
	// 自带。FilterBox 内 6 个分类钮仍由 C++ 生成，同护甲条口径）。
	UPROPERTY(meta = (BindWidgetOptional)) TObjectPtr<UButton> BtnSort;
	UPROPERTY(meta = (BindWidgetOptional)) TObjectPtr<UHorizontalBox> FilterBox;
	// 犬装备条 + 详情操作钮（2027-01-01 集成批，WBP 同名可选
	// 绑定；不绑不强制整块兜底，旧 WBP 无此四控件时无犬装备
	// 入口，C++ 兜底面板自带）。DogGearSlotBox 内项圈/鞍袋/
	// 背心三槽按钮仍由 C++ 生成（同护甲条口径），点已装备槽
	// 卸下返还背包；BtnDogStorageWithdraw 为「打开鞍袋」入口
	// （成员名保留旧名兼容 WBP 绑定，鞍袋逐格面板批起广播
	// OnDogSaddlebagRequested 由 HUD 开面板；未装鞍袋灰显并
	// 在钮面说明，损坏有滞留物时可开仅取出，见
	// Docs/DogGear.md）；详情「给犬装备」选中犬装备物品时
	// 可用、「存入鞍袋」选中任意物品且犬有鞍袋时可用。
	UPROPERTY(meta = (BindWidgetOptional)) TObjectPtr<UHorizontalBox> DogGearSlotBox;
	UPROPERTY(meta = (BindWidgetOptional)) TObjectPtr<UButton> BtnDogStorageWithdraw;
	UPROPERTY(meta = (BindWidgetOptional)) TObjectPtr<UButton> BtnDogGearEquip;
	UPROPERTY(meta = (BindWidgetOptional)) TObjectPtr<UButton> BtnDogStorageDeposit;

private:
	void BuildFallbackIfNeeded();
	void ResolveComponents();
	void UnbindDelegates();
	void RebuildCellsIfNeeded(int32 SlotCount);
	void RebuildTargetButtonsIfNeeded(int32 HotbarCount);
	void RefreshCells();
	void RefreshDetail();
	void RefreshTargetButtons();
	// 护甲条：三槽按钮按需生成一次（恒 3 个），刷新只改文字/可用性；
	// DefenseText 显示总防御与减伤%。无装备组件时整条禁用显示「—」。
	void RebuildArmorButtonsIfNeeded();
	void RefreshArmorStrip();
	// 犬装备条：三槽按钮按需生成一次（恒 3 个），刷新只改
	// 文字/可用性；鞍袋取出钮文字带已用/容量。场上无犬时
	// 整条显示未找到伙伴犬并禁用（面板打开时查一次，不轮询）。
	void RebuildDogGearButtonsIfNeeded();
	void RefreshDogGearStrip();
	ULDDogGearComponent* ResolveDogGear();
	// 分类筛选钮按需生成一次（恒 6 个），刷新只改底色高亮；
	// 筛选只切格子控件显隐与显示映射（VisibleSlotIndices：
	// 显示序 -> 背包格索引），不重建格子、不动背包数据。
	void RebuildFilterButtonsIfNeeded();
	void RefreshFilterButtons();
	void SetStatus(const FString& Text, bool bError);
	// 拆分选择器开关与刷新（事件驱动，无 Tick）：打开时隐藏详情列
	// 操作行、显示选择器，关闭反之；RefreshSplitSelector 按选中格
	// 当前数量钳制选定量并同步步进钮/滑杆/文字，数量或空格变化到
	// 不可拆时自动收起（RefreshDetail 内调用）。
	void OpenSplitSelector();
	void CloseSplitSelector();
	void RefreshSplitSelector();
	void SetSplitAmount(int32 Amount); // 钳到 1..数量-1 后刷新
	void SplitSelected(int32 Amount);  // 确认/旧 WBP 直拆共用的执行路
	// 内嵌改装面板懒创建：挂根控件（Canvas 全锚点/Overlay 填充/
	// 其他 PanelWidget 直接加子），绑 OnClosed 收起、BindToPlayer
	// 同步当前玩家；创建/挂载失败返回 false，入口点击走失败反馈。
	bool EnsureWeaponModPanel();
	void PlayError();
	void PlayConfirm();
	void PlayClick();

	UFUNCTION() void HandleCloseClicked();
	// 动态委托无参数：OnPressed 先记下标，OnClicked 再执行
	// （不依赖 OnClicked 时刻 IsPressed 是否仍为真，滚动网格也不误选）。
	UFUNCTION() void HandleSlotPressed();
	UFUNCTION() void HandleSlotClicked();
	UFUNCTION() void HandleTargetPressed();
	UFUNCTION() void HandleTargetClicked();
	UFUNCTION() void HandleUseClicked();
	UFUNCTION() void HandleEquipClicked();
	UFUNCTION() void HandleDiscardOneClicked();
	UFUNCTION() void HandleDiscardAllClicked();
	UFUNCTION() void HandleSplitHalfClicked();
	UFUNCTION() void HandleSplitMinusClicked();
	UFUNCTION() void HandleSplitPlusClicked();
	UFUNCTION() void HandleSplitSliderChanged(float Value);
	UFUNCTION() void HandleSplitConfirmClicked();
	UFUNCTION() void HandleSplitCancelClicked();
	// 护甲槽按钮同格子口径：OnPressed 记槽下标，OnClicked 执行卸下。
	UFUNCTION() void HandleArmorSlotPressed();
	UFUNCTION() void HandleArmorSlotClicked();
	UFUNCTION() void HandleWearArmorClicked();
	// 犬装备槽按钮同护甲槽口径：OnPressed 记槽下标，OnClicked 卸下。
	UFUNCTION() void HandleDogGearSlotPressed();
	UFUNCTION() void HandleDogGearSlotClicked();
	UFUNCTION() void HandleDogGearEquipClicked();
	UFUNCTION() void HandleDogStorageDepositClicked();
	UFUNCTION() void HandleDogStorageWithdrawClicked();
	UFUNCTION() void HandleDogGearChanged(ELDDogGearSlot Slot, FName OldItemId, FName NewItemId);
	UFUNCTION() void HandleDogStorageChanged();
	UFUNCTION() void HandleEquipWeaponClicked();
	UFUNCTION() void HandleUnequipWeaponClicked();
	// 武器装备/切换/卸下后回刷详情（装备钮可用性与当前
	// 手持信息），事件驱动无轮询
	UFUNCTION() void HandleWeaponEquipped(ALDWeaponBase* Weapon);
	UFUNCTION() void HandleEquipmentChanged(ELDArmorSlot Slot, FName OldItemId, FName NewItemId);
	UFUNCTION() void HandleArmorDurabilityChanged(ELDArmorSlot Slot, float CurrentDurability, float MaxDurability);
	// 护甲损坏自动卸下：状态行警示提示（面板关着时损坏也先记下，
	// 下次打开可见；损坏音由主角侧播，本面板不重复播）。
	UFUNCTION() void HandleArmorBroken(ELDArmorSlot Slot, FName ItemId);
	UFUNCTION() void HandleWeaponModClicked();
	UFUNCTION() void HandleWeaponModClosed();
	UFUNCTION() void HandleSortClicked();
	// 筛选钮同格子口径：OnPressed 记分类下标，OnClicked 执行切换。
	UFUNCTION() void HandleFilterPressed();
	UFUNCTION() void HandleFilterClicked();
	void HandleDiscard(bool bAll);
	UFUNCTION() void HandleInventoryChanged();
	UFUNCTION() void HandleWeightChanged(float CurrentWeight, float MaxWeight);
	UFUNCTION() void HandleHotbarChanged(int32 SelectedIndex);
	// 食物新鲜度档位变化（仅背包 Container==nullptr 时刷格；
	// 箱子档位变化不刷背包面板，事件驱动无轮询）。
	UFUNCTION() void HandleFreshnessBandChanged(AActor* Container,
		int32 SlotIndex, FName ItemId,
		ELDFoodFreshnessBand OldBand, ELDFoodFreshnessBand NewBand);

	TWeakObjectPtr<ALDPlayerCharacter> Player;
	TWeakObjectPtr<ULDInventoryComponent> Inventory;
	TWeakObjectPtr<ULDEquipmentComponent> Equipment;
	TWeakObjectPtr<ULDCombatComponent> Combat;
	TWeakObjectPtr<ULDFoodSpoilageComponent> FoodSpoilage;
	TWeakObjectPtr<ULDDogGearComponent> DogGear; // 面板打开时解析（全图一只犬）

	// 格子控件与背包格同序；色块/图标/名称/数量单独持有以便只刷内容不重建。
	UPROPERTY() TArray<TObjectPtr<UButton>> CellButtons;
	UPROPERTY() TArray<TObjectPtr<UBorder>> CellSwatches;
	UPROPERTY() TArray<TObjectPtr<UImage>> CellIcons; // 色块上方叠加，空=回退色块
	UPROPERTY() TArray<TObjectPtr<UTextBlock>> CellNameLabels;
	UPROPERTY() TArray<TObjectPtr<UTextBlock>> CellCountLabels;
	UPROPERTY() TArray<TObjectPtr<UTextBlock>> CellBadgeLabels; // 已装备/快捷栏徽标
	UPROPERTY() TArray<TObjectPtr<UTextBlock>> CellDurabilityLabels; // 护甲耐久小字（非护甲为空）
	UPROPERTY() TArray<TObjectPtr<UButton>> TargetButtons;
	UPROPERTY() TArray<TObjectPtr<UButton>> ArmorSlotButtons; // 头/身/腿，恒 3
	UPROPERTY() TArray<TObjectPtr<UTextBlock>> ArmorSlotLabels;
	UPROPERTY() TArray<TObjectPtr<UButton>> DogGearSlotButtons; // 项圈/鞍袋/背心，恒 3
	UPROPERTY() TArray<TObjectPtr<UTextBlock>> DogGearSlotLabels;
	UPROPERTY() TObjectPtr<UTextBlock> DogStorageWithdrawLabel;
	// 格子外层 SizeBox（与 CellButtons 同序）：筛选时整格
	// Collapsed 让位，匹配格紧凑显示，不重建控件。
	UPROPERTY() TArray<TObjectPtr<UWidget>> CellWrappers;
	UPROPERTY() TArray<TObjectPtr<UButton>> FilterButtons; // 6 个分类，恒定

	// 详情列操作行外层控件（C++ 兜底生成时登记；选择器打开时整行
	// Collapsed 让位，WBP 路径为空则直接切按钮自身显隐）。
	UPROPERTY() TObjectPtr<UWidget> UseRow;
	UPROPERTY() TObjectPtr<UWidget> EquipRow;
	UPROPERTY() TObjectPtr<UWidget> DiscardRow;
	UPROPERTY() TObjectPtr<UWidget> SplitRow;
	UPROPERTY() TObjectPtr<UWidget> WearArmorRow; // 选择器打开时同互换隐藏
	UPROPERTY() TObjectPtr<UWidget> WeaponRow; // 选择器打开时同互换隐藏
	UPROPERTY() TObjectPtr<UWidget> DogGearActionRow; // 选择器打开时同互换隐藏
	// 内嵌改装面板（懒创建复用；bWeaponModOpen 为显隐真值，
	// RefreshAll 据此兜底收起，防子控件构造时序把面板顶出来）
	UPROPERTY() TObjectPtr<ULDWeaponModWidget> WeaponModPanel;
	bool bWeaponModOpen = false;

	int32 SelectedSlot = -1;    // -1 = 未选（背包格索引，非显示序）
	// 当前筛选分类下标（0 全部/1 食物水/2 医疗/3 材料/
	// 4 武器弹药/5 其他，映射见 cpp MatchesFilter）；只影响
	// 显示，关面板/BindToPlayer 换玩家时重置为 0。
	int32 ActiveFilter = 0;
	// 显示序 -> 背包格索引（RefreshCells 按筛选重算）：全部时
	// 为 0..格数-1（含空格），筛选时为匹配的非空格紧凑排列；
	// 格子点击经它映射回真实格，详情/操作永远作用真实格。
	TArray<int32> VisibleSlotIndices;
	int32 PendingPressedFilter = -1;
	bool bSplitSelectorOpen = false;
	int32 SplitAmount = 1;      // 选择器当前选定拆出量（默认一半）
	bool bRefreshingSplitSlider = false; // 程序同步滑杆时不回写
	int32 TargetHotbar = 0;     // 「装备到快捷栏」的目标格
	int32 PendingPressedSlot = -1;
	int32 PendingPressedTarget = -1;
	int32 PendingPressedArmorSlot = -1;
	int32 PendingPressedDogGearSlot = -1;
	bool bApplyingHotbarAction = false; // 本面板 Bind/Select 期间抑制目标格跟随
};

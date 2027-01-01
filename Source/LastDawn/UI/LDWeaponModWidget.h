#pragma once
#include "CoreMinimal.h"
#include "Blueprint/UserWidget.h"
#include "Systems/LDWeaponModComponent.h" // ELDWeaponModSlot（改装委托参数）
#include "LDWeaponModWidget.generated.h"

class UBorder;
class UButton;
class UHorizontalBox;
class UTextBlock;
class UVerticalBox;
class ALDPlayerCharacter;
class ALDWeaponBase;
class ULDCombatComponent;
class ULDCraftingComponent;
class ULDInventoryComponent;

DECLARE_DYNAMIC_MULTICAST_DELEGATE(FLDOnWeaponModClosed);

// 武器改装面板（C++ UMG，无 WBP 依赖，写法仿 ULDBackpackWidget /
// ULDCraftBuildWidget）：入口在背包面板标题行「改装」钮，背包内嵌
// 本面板全覆盖背包矩形（1400×880 同规格），点「返回」广播 OnClosed
// 由背包收起、回到背包格子；也可由 HUD 独立懒创建复用（OnClosed
// 收起、面板互斥由 HUD 管，本面板不假设宿主）。打开不暂停游戏：
// 根 SelfHitTestInvisible，空白触摸穿透，面板内真 Button 可点。
// 战斗按钮常驻、物品栏屏幕中间正下方布局均不动，本面板只占背包
// 矩形、不进收纳盒、不加常驻 HUD 钮。
//
// 内容（对象 = 当前手持武器，ULDCombatComponent::GetCurrentWeapon
// 的 Data->WeaponId/WeaponType，方案按 WeaponId 跟武器走）：
// - 四槽条：瞄具/枪口/弹匣/握把已装配件名或「空槽」，点已装槽
//   卸下（UninstallMod 返还背包，满包进 PendingOverflow 暂存、
//   状态行注明腾空自动补发，不吞物）；空槽禁用。弓/近战只有
//   握把槽可用，其余槽显示「不适用」并禁用（适用性以组件
//   CanInstallMod/定义为准，UI 不另判规则）。
// - 修正汇总：GetModModifiers(WeaponId) 汇总经组件 ApplyTo*
//   纯函数换算成有效值与武器原值对照（伤害/爆头/间隔/换弹/
//   弹匣/散布/射程等非恒等项），无配件显示原值口径。
// - 背包配件列表：背包中全部配件物品（IsModItem）聚合数量点选
//   安装，同槽已有配件时行内注明「替换：旧件返还背包」，不适用
//   当前武器/已装同件的行注明原因；点选先 CanInstallMod 预检，
//   失败 PlayUIError + 状态行直显 OutReason，成功 InstallMod
//   （扣背包 1 件、旧件返还）PlayUIConfirm。无手持武器时四槽与
//   汇总显示提示，列表仍可点、走同一失败反馈，不留死按钮。
// - 修理行（汇总下方）：当前武器耐久（损坏/钝刃标注）+ 修理回满
//   材料消耗与持有量 + 是否在工作台旁，点「修理」走组件
//   TryRepairWeapon（计价/扣料/回满口径见 Docs/WeaponRepair.md）；
//   钮恒可点，不可修时 PlayUIError + 状态行直显原因（满耐久/不
//   在台旁/材料不足差几件），不做无响应死按钮。修理对象只限当前
//   手持武器（武器耐久在武器 Actor 上、不在背包格里，背包选中
//   武器无耐久可修，见文档）。
// 事件驱动刷新：绑改装组件 OnModsChanged/OnWeaponRepaired、背包
// OnInventoryChanged、战斗组件 OnWeaponEquipped（切武器换方案
// 展示）、制作组件 OnNearbyStationsChanged（进出台旁刷新修理行），
// 无 Tick、无轮询（手机省电口径；默认均衡档不为本面板加常驻开销）。
//
// 两种用法同其他面板：①纯 C++ CreateWidget 后挂宿主，
// NativeConstruct 代码拼控件（四槽钮与配件行仍由 C++ 生成进
// SlotBox/ModListBox）；②WBP 子类绑同名子控件换贴图字体。
// ⚠️ 未编译验证（本机无 UE 环境）。
UCLASS(Blueprintable)
class LASTDAWN_API ULDWeaponModWidget : public UUserWidget
{
	GENERATED_BODY()
public:
	UPROPERTY(BlueprintAssignable, Category = "LastDawn|UI")
	FLDOnWeaponModClosed OnClosed;

	// 绑定玩家并接其改装/背包/战斗组件委托；宿主创建面板与
	// BindToPlayer 时调用。重复绑定同一玩家无副作用（AddUniqueDynamic）。
	UFUNCTION(BlueprintCallable, Category = "LastDawn|UI")
	void BindToPlayer(ALDPlayerCharacter* InPlayer);

	// 按当前手持武器与背包状态刷新四槽/汇总/配件列表（槽钮恒 4 个
	// 只生成一次，配件行只在背包配件集合变化时重建，常规刷新只改
	// 文字与底色）。宿主每次打开面板时调用。
	UFUNCTION(BlueprintCallable, Category = "LastDawn|UI")
	void RefreshAll();

protected:
	virtual void NativeConstruct() override;
	virtual void NativeDestruct() override;

	// WBP 可选绑定（同名，缺任一则整面板走 C++ 兜底生成，
	// 与背包/制作面板 all-or-nothing 口径一致）。
	UPROPERTY(meta = (BindWidgetOptional)) TObjectPtr<UBorder> PanelBorder;
	UPROPERTY(meta = (BindWidgetOptional)) TObjectPtr<UTextBlock> WeaponNameText;
	UPROPERTY(meta = (BindWidgetOptional)) TObjectPtr<UButton> BtnClose;
	UPROPERTY(meta = (BindWidgetOptional)) TObjectPtr<UHorizontalBox> SlotBox;
	UPROPERTY(meta = (BindWidgetOptional)) TObjectPtr<UTextBlock> SummaryText;
	// 修理行（WBP 同名绑定；纳入 all-or-nothing：旧 WBP 缺这两件
	// 则整面板走 C++ 兜底，修理入口不因旧布局缺失而消失）
	UPROPERTY(meta = (BindWidgetOptional)) TObjectPtr<UTextBlock> RepairText;
	UPROPERTY(meta = (BindWidgetOptional)) TObjectPtr<UButton> BtnRepair;
	UPROPERTY(meta = (BindWidgetOptional)) TObjectPtr<UVerticalBox> ModListBox;
	UPROPERTY(meta = (BindWidgetOptional)) TObjectPtr<UTextBlock> StatusText;
	// 背包无配件时的空态行（WBP 同名可选绑定；不绑不强制整块兜底，
	// 无此控件时空态只体现在列表为空 + 状态行提示）。
	UPROPERTY(meta = (BindWidgetOptional)) TObjectPtr<UTextBlock> EmptyText;

private:
	void BuildFallbackIfNeeded();
	void ResolveComponents();
	void UnbindDelegates();
	// 当前手持武器（无武器/无 Data 返回 nullptr）；WeaponId/Type
	// 经 Out 参数带出，无武器时 WeaponId=None、Type=Gun 占位
	// （只用于 CanInstallMod 失败原因，不落任何状态）。
	ALDWeaponBase* CurrentWeapon(FName& OutWeaponId, ELDWeaponType& OutWeaponType) const;
	void RebuildSlotButtonsIfNeeded();
	void RefreshSlots();
	void RefreshSummary();
	// 修理行刷新：耐久/造价与持有量/台旁状态（造价走组件
	// CanRepairWeapon 预检，与实际扣除同公式）。
	void RefreshRepair();
	// 背包配件聚合（ItemId -> 数量，首见顺序）；行集合变化才重建。
	void CollectBackpackMods(TArray<FName>& OutIds, TArray<int32>& OutCounts) const;
	void RebuildModRowsIfNeeded(const TArray<FName>& ModIds);
	void RefreshModRows();
	FString ModDisplayName(FName ItemId) const;
	void SetStatus(const FString& Text, bool bError);
	void PlayError();
	void PlayConfirm();
	void PlayClick();
	// 旧件/卸下件是否进了背包溢出暂存（状态行注明腾空自动补发）。
	bool IsInOverflow(FName ItemId) const;

	UFUNCTION() void HandleCloseClicked();
	// 动态委托无参数：OnPressed 先记下标，OnClicked 再执行
	// （同背包格子口径，不依赖 OnClicked 时刻 IsPressed 是否仍为真）。
	UFUNCTION() void HandleSlotPressed();
	UFUNCTION() void HandleSlotClicked();
	UFUNCTION() void HandleModRowPressed();
	UFUNCTION() void HandleModRowClicked();
	UFUNCTION() void HandleRepairClicked();
	UFUNCTION() void HandleModsChanged(FName WeaponId, ELDWeaponModSlot Slot, FName OldModItemId, FName NewModItemId);
	UFUNCTION() void HandleWeaponRepaired(FName WeaponId, float RestoredDurability);
	UFUNCTION() void HandleInventoryChanged();
	UFUNCTION() void HandleWeaponEquipped(ALDWeaponBase* Weapon);
	UFUNCTION() void HandleNearbyStationsChanged();

	TWeakObjectPtr<ALDPlayerCharacter> Player;
	TWeakObjectPtr<ULDWeaponModComponent> WeaponMods;
	TWeakObjectPtr<ULDInventoryComponent> Inventory;
	TWeakObjectPtr<ULDCombatComponent> Combat;
	TWeakObjectPtr<ULDCraftingComponent> Crafting;

	// 四槽钮恒 4 个（下标 = ELDWeaponModSlot）；配件行与 RowItemIds
	// 同序，标签单独持有以便只刷文字不重建。
	UPROPERTY() TArray<TObjectPtr<UButton>> SlotButtons;
	UPROPERTY() TArray<TObjectPtr<UTextBlock>> SlotLabels;
	UPROPERTY() TArray<TObjectPtr<UButton>> ModRowButtons;
	UPROPERTY() TArray<TObjectPtr<UTextBlock>> ModRowLabels;
	TArray<FName> RowItemIds;

	int32 PendingPressedSlot = -1;
	int32 PendingPressedRow = -1;
	// 行点选安装执行中（InstallMod 内委托会回刷）：期间不重建行，
	// 防销毁正在执行 OnClicked 的行按钮；执行后 RefreshAll 再重建。
	bool bInModRowAction = false;
};

#pragma once
#include "CoreMinimal.h"
#include "Blueprint/UserWidget.h"
#include "Systems/LDFoodSpoilageComponent.h" // ELDFoodFreshnessBand（腐败标色委托参数）
#include "LDStorageChestWidget.generated.h"

class UBorder;
class UButton;
class UImage;
class UTextBlock;
class UUniformGridPanel;
class ALDPlayerCharacter;
class ALDStorageChest;
class ALDRootCellar;
class ULDInventoryComponent;
class ULDFoodSpoilageComponent;

DECLARE_DYNAMIC_MULTICAST_DELEGATE(FLDOnStorageChestClosed);

// 储物箱开箱面板（最小可用，C++ UMG，无 WBP 依赖，写法仿
// ULDBackpackWidget/ULDRadioLogWidget）：主角 Interact 命中箱子
// 经 HUD 懒创建开关（居中 1400×880，与背包/制作面板同规格：
// 不压右下战斗常驻区、不压底中物品栏），与背包/设置/制作等
// 面板互斥、暂停/死亡自动关均由 HUD 管。打开不暂停游戏（根
// SelfHitTestInvisible，空白触摸穿透到摇杆/视角，面板内真
// Button 可点）。
//
// 内容两栏：左「储物箱」箱格、右「背包」背包格，格内分类色块
// 上叠物品图标（LDItems::ResolveIcon 同步解析，与背包同范式；
// 图标未导入时色块+中文名首字回退）+ 中文名+数量角标（带耐久
// 单件加耐久小字；易腐食物加腐败小字，口径同背包格：不新鲜
// 病黄、腐败锈橙，新鲜/非易腐/无新鲜度数据不标色，箱格查
// GetChestSlotFreshness、背包格查 GetSlotBand）。点箱格整格转入背包、点背包
// 格整格转入箱子（TransferToBackpack/TransferToChest 传
// Count=0 整格口径）；满箱/满包超重转 0 件时源格不动（箱子
// 侧不吞物保证），本面板播 PlayUIError 并在状态行注明原因。
// 关面板（关闭钮/HUD 互斥/暂停/死亡）调箱子 CloseChest 合盖
// 并解绑事件。
//
// 事件驱动、无 Tick、无轮询：绑箱子 OnChestContentsChanged 与
// 背包 OnInventoryChanged 回刷（互转成功两侧各广播一次，重复
// 刷无副作用），另绑腐败组件 OnFreshnessBandChanged（背包或
// 本箱档位跨越时回刷标色，他箱变化不刷）；格子控件只在格数
// 变化时重建，常规刷新只改文字与底色。默认均衡档零常驻负载
// （面板未打开时不创建，打开后也只在点格/事件时刷新）。
// ⚠️ 未编译验证（本机无 UE 环境），格子尺寸/滚动手感待真机调。
UCLASS(Blueprintable)
class LASTDAWN_API ULDStorageChestWidget : public UUserWidget
{
	GENERATED_BODY()
public:
	UPROPERTY(BlueprintAssignable, Category = "LastDawn|UI")
	FLDOnStorageChestClosed OnClosed;

	// 每栏网格列数（面板 1400 宽、两栏各约 660，4 列格约 150）。
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "LastDawn|UI",
		meta = (ClampMin = "2", ClampMax = "8"))
	int32 GridColumns = 4;

	// 绑定玩家并接其背包组件委托；HUD 创建面板与 BindToPlayer
	// 时调用。重复绑定同一玩家无副作用（AddUniqueDynamic）。
	UFUNCTION(BlueprintCallable, Category = "LastDawn|UI")
	void BindToPlayer(ALDPlayerCharacter* InPlayer);

	// 绑定要打开的箱子并接其内容变化委托、刷新两栏；换箱先解
	// 旧箱委托。传空等同解绑（不合盖，合盖走 CloseChestSession）。
	UFUNCTION(BlueprintCallable, Category = "LastDawn|UI")
	void SetChest(ALDStorageChest* InChest);

	// 地窖模式（2027-01-01 集成批，Docs/RootCellar.md §6）：
	// 复用本面板两栏格子，左栏换地窖格。差异：标题/头行显
	// 保鲜倍率+最快腐败估算（破损红字保鲜失效）、左格新鲜
	// 度查地窖 GetSlotBand、点格走 TransferToCellar/
	// TransferToBackpack、委托绑 OnCellarContentsChanged+
	// 地窖 OnFreshnessBandChanged。传空等同解绑（合盖走
	// CloseChestSession，两种模式统一收尾）。
	UFUNCTION(BlueprintCallable, Category = "LastDawn|UI")
	void SetCellar(ALDRootCellar* InCellar);

	// 结束本次开箱会话：合盖（CloseChest）+ 解绑箱子委托。
	// HUD 关面板（互斥/暂停/死亡/关闭钮回路）统一走这里；
	// 不广播 OnClosed，避免与 HUD 关闭回路互相递归。
	UFUNCTION(BlueprintCallable, Category = "LastDawn|UI")
	void CloseChestSession();

	// 按箱子/背包当前状态刷新两栏与标题（HUD 每次打开时调用；
	// 事件驱动回刷也走这里）。
	UFUNCTION(BlueprintCallable, Category = "LastDawn|UI")
	void RefreshAll();

	UFUNCTION(BlueprintPure, Category = "LastDawn|UI")
	bool IsChestBound() const { return Chest.IsValid(); }
	// 是否正绑着这台箱子（HUD 同箱重复交互时只刷新不合盖重开）
	bool IsBoundTo(const ALDStorageChest* InChest) const
	{
		return InChest && Chest.Get() == InChest;
	}
	// 是否正绑着这座地窖（HUD 同窖重复交互只刷新不重开）
	bool IsBoundToCellar(const ALDRootCellar* InCellar) const
	{
		return InCellar && Cellar.Get() == InCellar;
	}

protected:
	virtual void NativeConstruct() override;
	virtual void NativeDestruct() override;

private:
	void BuildFallbackIfNeeded();
	void UnbindDelegates();
	void RebuildCellsIfNeeded(bool bChestSide, int32 SlotCount);
	void RefreshCells(bool bChestSide);
	void SetStatus(const FString& Text, bool bError);
	void PlayError();
	void PlayClick();

	UFUNCTION() void HandleCloseClicked();
	// 动态委托无参数：OnPressed 先记下标，OnClicked 再执行
	// （与背包格同口径，不依赖 OnClicked 时刻 IsPressed）。
	UFUNCTION() void HandleChestCellPressed();
	UFUNCTION() void HandleChestCellClicked();
	UFUNCTION() void HandleBackpackCellPressed();
	UFUNCTION() void HandleBackpackCellClicked();
	UFUNCTION() void HandleChestContentsChanged(ALDStorageChest* ChangedChest);
	UFUNCTION() void HandleCellarContentsChanged(ALDRootCellar* ChangedCellar);
	UFUNCTION() void HandleCellarFreshnessBandChanged(ALDRootCellar* ChangedCellar,
		int32 SlotIndex, FName ItemId,
		ELDFoodFreshnessBand OldBand, ELDFoodFreshnessBand NewBand);
	// 解绑当前地窖委托（不合盖）；SetChest/SetCellar 换绑与
	// CloseChestSession 共用
	void UnbindCellarDelegates();
	UFUNCTION() void HandleInventoryChanged();
	// 新鲜度档位跨越：背包（Container 空）或本箱变化才回刷，
	// 他箱变化与本面板无关不刷。
	UFUNCTION() void HandleFreshnessBandChanged(AActor* Container,
		int32 SlotIndex, FName ItemId,
		ELDFoodFreshnessBand OldBand, ELDFoodFreshnessBand NewBand);

	TWeakObjectPtr<ALDPlayerCharacter> Player;
	TWeakObjectPtr<ALDStorageChest> Chest;
	TWeakObjectPtr<ALDRootCellar> Cellar; // 地窖模式左栏来源（与 Chest 互斥）
	// 已绑委托的背包组件（换绑/销毁时解绑，防旧 Pawn 事件误刷）
	TWeakObjectPtr<ULDInventoryComponent> BoundInventory;
	// 已绑档位委托的腐败组件（换绑/销毁时解绑，腐败标色用）
	TWeakObjectPtr<ULDFoodSpoilageComponent> BoundFoodSpoilage;

	UPROPERTY() TObjectPtr<UBorder> PanelBorder;
	UPROPERTY() TObjectPtr<UTextBlock> TitleText;
	UPROPERTY() TObjectPtr<UButton> BtnClose;
	UPROPERTY() TObjectPtr<UTextBlock> ChestHeaderText;
	UPROPERTY() TObjectPtr<UTextBlock> BackpackHeaderText;
	UPROPERTY() TObjectPtr<UUniformGridPanel> ChestGrid;
	UPROPERTY() TObjectPtr<UUniformGridPanel> BackpackGrid;
	UPROPERTY() TObjectPtr<UTextBlock> StatusText;
	// 格子控件与格同序；色块/图标/首字/文字单独持有以便只刷
	// 内容不重建（图标层空=色块+首字回退，同背包格口径）。
	UPROPERTY() TArray<TObjectPtr<UButton>> ChestCellButtons;
	UPROPERTY() TArray<TObjectPtr<UBorder>> ChestCellSwatches;
	UPROPERTY() TArray<TObjectPtr<UImage>> ChestCellIcons;
	UPROPERTY() TArray<TObjectPtr<UTextBlock>> ChestCellGlyphLabels;
	UPROPERTY() TArray<TObjectPtr<UTextBlock>> ChestCellLabels;
	UPROPERTY() TArray<TObjectPtr<UTextBlock>> ChestCellFreshnessLabels;
	UPROPERTY() TArray<TObjectPtr<UButton>> BackpackCellButtons;
	UPROPERTY() TArray<TObjectPtr<UBorder>> BackpackCellSwatches;
	UPROPERTY() TArray<TObjectPtr<UImage>> BackpackCellIcons;
	UPROPERTY() TArray<TObjectPtr<UTextBlock>> BackpackCellGlyphLabels;
	UPROPERTY() TArray<TObjectPtr<UTextBlock>> BackpackCellLabels;
	UPROPERTY() TArray<TObjectPtr<UTextBlock>> BackpackCellFreshnessLabels;

	int32 PendingChestSlot = -1;
	int32 PendingBackpackSlot = -1;
};

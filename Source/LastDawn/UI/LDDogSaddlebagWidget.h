#pragma once
#include "CoreMinimal.h"
#include "Blueprint/UserWidget.h"
#include "Systems/LDFoodSpoilageComponent.h" // ELDFoodFreshnessBand（腐败标色委托参数）
#include "Systems/LDDogGearComponent.h" // ELDDogGearSlot（犬装备委托参数）
#include "World/LDCompanionDog.h" // ELDCompanionDogState（犬状态委托参数）
#include "LDDogSaddlebagWidget.generated.h"

class UBorder;
class UButton;
class UImage;
class UTextBlock;
class UUniformGridPanel;
class ALDPlayerCharacter;
class ULDInventoryComponent;
class ULDFoodSpoilageComponent;

DECLARE_DYNAMIC_MULTICAST_DELEGATE(FLDOnDogSaddlebagClosed);
// 面板打开期间可用性丢失（犬倒地/走远/犬消失）：带分因文案
// 广播，HUD 收起面板并转既有单槽 Toast（不弹窗）。
DECLARE_DYNAMIC_MULTICAST_DELEGATE_OneParam(FLDOnDogSaddlebagAccessLost, FText, Reason);

// 鞍袋可用性判定结果（HUD 打开前与面板点格时共用同一口径，
// 分因文案由 CheckAccess 一并给出，Toast/状态行直接用）。
enum class ELDDogSaddlebagAccess : uint8
{
	Ok,           // 可存可取
	WithdrawOnly, // 鞍袋损坏但有滞留物：只能取出、不能存入
	NoDog,        // 场上未找到伙伴犬
	NotAdopted,   // 犬未收服
	Downed,       // 犬倒地
	NoSaddlebag,  // 未装鞍袋
	BrokenEmpty,  // 鞍袋损坏且已取空
	TooFar        // 犬不在身边（待命守营地/走远）
};

// 伙伴犬鞍袋逐格面板（C++ UMG，无 WBP 依赖，写法仿
// ULDStorageChestWidget）：背包犬装备条「打开鞍袋」经 HUD
// 懒创建开关（居中 1400×880，与背包/储物箱同规格：不压右下
// 战斗常驻区、不压底中物品栏），与十一面板及储物/交易等互斥、
// 暂停/死亡自动关均由 HUD 管。打开不暂停游戏（根
// SelfHitTestInvisible，空白触摸穿透，面板内真 Button 可点）。
//
// 内容两栏：左「鞍袋」鞍袋格（格数随装备档位：兽皮鞍袋 8 格、
// 加固鞍袋 14 格；损坏时显示滞留格、只能取出）、右「背包」
// 背包格。格内分类色块上叠物品图标（LDItems::ResolveIcon，
// 与背包/储物箱同范式，未导入时色块+中文名首字回退）+ 中文名
// + 数量（带耐久单件加耐久小字）。腐败标色：背包格查腐败组件
// GetSlotBand、鞍袋格查 GetSaddlebagSlotBand（不新鲜病黄、
// 腐败锈橙，两栏同口径；鞍袋新鲜度 v31 起平行数组追踪、
// 存档落盘，存入/取出精确交接不洗白，见 Docs/DogGear.md
// 第 7 节）。
//
// 点鞍袋格整格取出、点背包格整格存入，与储物箱同为整格口径，
// 但满包/满袋只转可容纳部分、余量留源格（部分取出/存入），
// 转 0 件源格不动（不吞物），状态行注明原因、播 PlayUIError。
// 带耐久单件整件转、耐久原样保留；鞍袋损坏时存入被拒、取出
// 照常（不锁死玩家物品，与组件口径一致）。
//
// 可用性：打开前 HUD 调 CheckAccess 分因拦截（无犬/未收服/
// 倒地/未装鞍袋/损坏取空/犬不在身边）并 Toast 说明，不开空
// 面板；面板打开期间犬倒地经 OnStateChanged 事件广播
// OnAccessLost 由 HUD 关面板+Toast，点格时再复检一次距离/
// 状态（走远后点格同样关面板+Toast）。无常驻 Tick、无轮询：
// 绑鞍袋 OnDogStorageChanged/OnDogGearChanged、背包
// OnInventoryChanged、腐败 OnFreshnessBandChanged（背包侧与
// 鞍袋侧，储物箱侧忽略）与犬 OnStateChanged 事件驱动刷新；
// 格子控件只在格数变化时
// 重建。默认均衡档零常驻负载（未打开不创建）。
// ⚠️ 未编译验证（本机无 UE 环境），格子尺寸/滚动手感待真机调。
UCLASS(Blueprintable)
class LASTDAWN_API ULDDogSaddlebagWidget : public UUserWidget
{
	GENERATED_BODY()
public:
	UPROPERTY(BlueprintAssignable, Category = "LastDawn|UI")
	FLDOnDogSaddlebagClosed OnClosed;
	UPROPERTY(BlueprintAssignable, Category = "LastDawn|UI")
	FLDOnDogSaddlebagAccessLost OnAccessLost;

	// 每栏网格列数（面板 1400 宽、两栏各约 660，4 列格约 150，
	// 与储物箱面板同口径）。
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "LastDawn|UI",
		meta = (ClampMin = "2", ClampMax = "8"))
	int32 GridColumns = 4;

	// 可用距离（cm）：犬在身边才开得了鞍袋。跟随犬通常贴身、
	// 待命犬守营地时玩家走远即超距。骨架值（交互距离 350 的
	// 约两倍，容跟随犬小跑跟上时的身位差），待真机手玩调。
	static constexpr float MaxAccessDistanceCm = 800.f;

	// 可用性判定（打开前/点格时共用）：全图找犬（同背包面板
	// ResolveDogGear 口径），按无犬→未收服→倒地→未装鞍袋→
	// 损坏取空→超距顺序分因，OutReason 为可直接 Toast/上状态
	// 行的中文短句（Ok/WithdrawOnly 时为空/仅取出说明）。
	// OutDog 在找到犬时输出（无论可用与否），无犬输出空。
	static ELDDogSaddlebagAccess CheckAccess(ALDPlayerCharacter* Player,
		ALDCompanionDog*& OutDog, FString& OutReason);

	// 绑定玩家并接其背包/腐败组件委托；HUD 创建面板与
	// BindToPlayer 时调用。重复绑定同一玩家无副作用。
	UFUNCTION(BlueprintCallable, Category = "LastDawn|UI")
	void BindToPlayer(ALDPlayerCharacter* InPlayer);

	// 绑定要打开的犬并接其装备/状态委托、刷新两栏；换犬先解
	// 旧犬委托。传空等同解绑（关面板走 CloseSession）。
	UFUNCTION(BlueprintCallable, Category = "LastDawn|UI")
	void SetDog(ALDCompanionDog* InDog);

	// 结束本次会话：解绑犬侧委托（装备/状态）。HUD 关面板
	// （互斥/暂停/死亡/关闭钮回路）统一走这里；不广播
	// OnClosed，避免与 HUD 关闭回路互相递归。
	UFUNCTION(BlueprintCallable, Category = "LastDawn|UI")
	void CloseSession();

	// 按鞍袋/背包当前状态刷新两栏与标题（HUD 每次打开时
	// 调用；事件驱动回刷也走这里）。
	UFUNCTION(BlueprintCallable, Category = "LastDawn|UI")
	void RefreshAll();

	UFUNCTION(BlueprintPure, Category = "LastDawn|UI")
	bool IsDogBound() const { return Dog.IsValid(); }
	// 是否正绑着这只犬（HUD 重复打开时只刷新不重开）
	bool IsBoundTo(const ALDCompanionDog* InDog) const
	{
		return InDog && Dog.Get() == InDog;
	}

protected:
	virtual void NativeConstruct() override;
	virtual void NativeDestruct() override;

private:
	void BuildFallbackIfNeeded();
	void UnbindDelegates();
	void UnbindDogDelegates();
	void RebuildCellsIfNeeded(bool bSaddlebagSide, int32 SlotCount);
	void RefreshCells(bool bSaddlebagSide);
	void SetStatus(const FString& Text, bool bError);
	void PlayError();
	void PlayClick();
	// 点格前复检：可用返回 true；不可用时按分因处理——
	// 倒地/超距/无犬广播 OnAccessLost（HUD 关面板+Toast），
	// 其余（损坏仅取出等）只上状态行。bForDeposit 时
	// WithdrawOnly 也算不可用（存入被拒、面板不关）。
	bool EnsureAccessForAction(bool bForDeposit);

	UFUNCTION() void HandleCloseClicked();
	// 动态委托无参数：OnPressed 先记下标，OnClicked 再执行
	// （与储物箱/背包格同口径）。
	UFUNCTION() void HandleSaddlebagCellPressed();
	UFUNCTION() void HandleSaddlebagCellClicked();
	UFUNCTION() void HandleBackpackCellPressed();
	UFUNCTION() void HandleBackpackCellClicked();
	UFUNCTION() void HandleDogStorageChanged();
	UFUNCTION() void HandleDogGearChanged(ELDDogGearSlot Slot,
		FName OldItemId, FName NewItemId);
	UFUNCTION() void HandleInventoryChanged();
	// 新鲜度档位跨越：背包（Container 空）与鞍袋（Container
	// = 本面板绑定的犬）变化回刷标色；储物箱变化不刷。
	UFUNCTION() void HandleFreshnessBandChanged(AActor* Container,
		int32 SlotIndex, FName ItemId,
		ELDFoodFreshnessBand OldBand, ELDFoodFreshnessBand NewBand);
	// 犬状态变化：倒地即广播 OnAccessLost（HUD 关面板+Toast）；
	// 其余状态只刷新标题（跟随/待命文案）。
	UFUNCTION() void HandleDogStateChanged(ELDCompanionDogState OldState,
		ELDCompanionDogState NewState);

	TWeakObjectPtr<ALDPlayerCharacter> Player;
	TWeakObjectPtr<ALDCompanionDog> Dog;
	// 已绑委托的背包/腐败组件（换绑/销毁时解绑）
	TWeakObjectPtr<ULDInventoryComponent> BoundInventory;
	TWeakObjectPtr<ULDFoodSpoilageComponent> BoundFoodSpoilage;

	UPROPERTY() TObjectPtr<UBorder> PanelBorder;
	UPROPERTY() TObjectPtr<UTextBlock> TitleText;
	UPROPERTY() TObjectPtr<UButton> BtnClose;
	UPROPERTY() TObjectPtr<UTextBlock> SaddlebagHeaderText;
	UPROPERTY() TObjectPtr<UTextBlock> BackpackHeaderText;
	UPROPERTY() TObjectPtr<UUniformGridPanel> SaddlebagGrid;
	UPROPERTY() TObjectPtr<UUniformGridPanel> BackpackGrid;
	UPROPERTY() TObjectPtr<UTextBlock> StatusText;
	// 格子控件与格同序（同储物箱面板口径：只刷内容不重建）。
	UPROPERTY() TArray<TObjectPtr<UButton>> SaddlebagCellButtons;
	UPROPERTY() TArray<TObjectPtr<UBorder>> SaddlebagCellSwatches;
	UPROPERTY() TArray<TObjectPtr<UImage>> SaddlebagCellIcons;
	UPROPERTY() TArray<TObjectPtr<UTextBlock>> SaddlebagCellGlyphLabels;
	UPROPERTY() TArray<TObjectPtr<UTextBlock>> SaddlebagCellLabels;
	UPROPERTY() TArray<TObjectPtr<UTextBlock>> SaddlebagCellFreshnessLabels;
	UPROPERTY() TArray<TObjectPtr<UButton>> BackpackCellButtons;
	UPROPERTY() TArray<TObjectPtr<UBorder>> BackpackCellSwatches;
	UPROPERTY() TArray<TObjectPtr<UImage>> BackpackCellIcons;
	UPROPERTY() TArray<TObjectPtr<UTextBlock>> BackpackCellGlyphLabels;
	UPROPERTY() TArray<TObjectPtr<UTextBlock>> BackpackCellLabels;
	UPROPERTY() TArray<TObjectPtr<UTextBlock>> BackpackCellFreshnessLabels;

	int32 PendingSaddlebagSlot = -1;
	int32 PendingBackpackSlot = -1;
};

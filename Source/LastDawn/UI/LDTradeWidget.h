#pragma once
#include "CoreMinimal.h"
#include "Blueprint/UserWidget.h"
#include "LDTradeWidget.generated.h"

class UBorder;
class UButton;
class UImage;
class UTextBlock;
class UUniformGridPanel;
class ALDPlayerCharacter;
class ALDWanderingTrader;
class ULDInventoryComponent;
class ULDTraderReputationComponent;

DECLARE_DYNAMIC_MULTICAST_DELEGATE(FLDOnTradeClosed);

// 游商交易面板（最小可用，C++ UMG，无 WBP 依赖，写法仿
// ULDStorageChestWidget）：主角 Interact 命中游商经 HUD 懒创建
// 开关（居中 1400×880，与背包/储物面板同规格：不压右下战斗
// 常驻区、不压底中物品栏），与背包/设置/制作等面板互斥、
// 暂停/死亡自动关均由 HUD 管。打开不暂停游戏（根
// SelfHitTestInvisible，空白触摸穿透到摇杆/视角，面板内真
// Button 可点）。HUD 已接通：ULDTouchHUDWidget::OpenTrade
// 懒创建本面板、BindToPlayer+SetTrader、绑 OnClosed 收起并调
// CloseTradeSession，与十一面板及储物箱互斥（见
// World/LDWanderingTrader.h 集成接线点 1）。
//
// 标题行下声望行：当前档位/点数/距下一档/买价与收购倍率
// （实收价口径，格内价与 TryBuy/TrySell 结算同源）；稀有/
// 专属货未达档灰显标「老友解锁/生死之交解锁」不隐藏。
// 内容两栏：左「游商货物」库存格（中文名+库存量+买价，点格买
// 1 件），右「可卖物品」背包内可卖物按种聚合（中文名+持有量+
// 收购价，点格卖 1 件；标题行「卖出：1件/全部」开关切卖全部）。
// 标题行显旧世币余额。格内分类色块上叠物品图标
// （LDItems::ResolveIcon 同步解析，与背包/储物格同范式；图标
// 未导入时色块+中文名首字回退，旧世币图标未单独生成走此回退）。
// 交易失败（钱不够/库存空/背包满/游商离场）游商侧保证不扣钱
// 不吞物（TryBuy/TrySell 原子口径），本面板播 PlayUIError 并
// 在状态行注明原因；格子不因买不起而禁用，点下去有明确反馈。
// 任务物品/旧世币/带耐久单件不进右栏（游商 IsSellable 口径）。
// 关面板（关闭钮/HUD 互斥/暂停/死亡）调 CloseTradeSession
// 解绑事件；游商入夜离场时面板自动请求关闭（OnClosed）。
//
// 事件驱动、无 Tick、无轮询：绑游商 OnStockChanged/
// OnPresenceChanged 与背包 OnInventoryChanged 回刷；格子控件
// 只在格数变化时重建，常规刷新只改文字与底色。默认均衡档零
// 常驻负载（面板未打开时不创建，打开后也只在点格/事件时刷新）。
// ⚠️ 未编译验证（本机无 UE 环境），格子尺寸/滚动手感待真机调。
UCLASS(Blueprintable)
class LASTDAWN_API ULDTradeWidget : public UUserWidget
{
	GENERATED_BODY()
public:
	UPROPERTY(BlueprintAssignable, Category = "LastDawn|UI")
	FLDOnTradeClosed OnClosed;

	// 每栏网格列数（面板 1400 宽、两栏各约 660，3 列格约 200，
	// 容纳名/量/价三行字）
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "LastDawn|UI",
		meta = (ClampMin = "2", ClampMax = "6"))
	int32 GridColumns = 3;

	// 绑定玩家并接其背包组件委托；HUD 创建面板与 BindToPlayer
	// 时调用。重复绑定同一玩家无副作用（AddUniqueDynamic）。
	UFUNCTION(BlueprintCallable, Category = "LastDawn|UI")
	void BindToPlayer(ALDPlayerCharacter* InPlayer);

	// 绑定要交易的游商并接其库存/到场委托、刷新两栏；换游商先
	// 解旧委托。传空等同解绑。
	UFUNCTION(BlueprintCallable, Category = "LastDawn|UI")
	void SetTrader(ALDWanderingTrader* InTrader);

	// 结束本次交易会话：解绑游商委托（不广播 OnClosed，避免与
	// HUD 关闭回路互相递归）。HUD 关面板统一走这里。
	UFUNCTION(BlueprintCallable, Category = "LastDawn|UI")
	void CloseTradeSession();

	// 按游商/背包当前状态刷新两栏、余额与标题（HUD 每次打开时
	// 调用；事件驱动回刷也走这里）。
	UFUNCTION(BlueprintCallable, Category = "LastDawn|UI")
	void RefreshAll();

	UFUNCTION(BlueprintPure, Category = "LastDawn|UI")
	bool IsTraderBound() const { return Trader.IsValid(); }
	// 是否正绑着这名游商（HUD 同游商重复交互时只刷新不重开）
	bool IsBoundTo(const ALDWanderingTrader* InTrader) const
	{
		return InTrader && Trader.Get() == InTrader;
	}

protected:
	virtual void NativeConstruct() override;
	virtual void NativeDestruct() override;

private:
	// 右栏聚合一行（按 ItemId 合并可卖量，刷新时重算）
	struct FSellEntry
	{
		FName ItemId = NAME_None;
		int32 Count = 0;
		// 下一件实际收购价（不新鲜半价口径，GetEffectiveSellPrice）
		int32 SellPrice = 0;
		// 卖全部总价（逐件按档求和，GetSellAllValue）
		int32 SellAllValue = 0;
		// 腐败拒收件数（CountSpoiledInBackpack；Count=0 且此值>0
		// 时整格只报拒收、点下去给失败原因，不假装可卖）
		int32 SpoiledCount = 0;
	};

	void BuildFallbackIfNeeded();
	void UnbindDelegates();
	void RebuildCellsIfNeeded(bool bBuySide, int32 CellCount);
	void RefreshCells(bool bBuySide);
	TArray<FSellEntry> BuildSellEntries() const;
	void SetStatus(const FString& Text, bool bError);
	void PlayError();
	void PlayClick();

	UFUNCTION() void HandleCloseClicked();
	UFUNCTION() void HandleSellModeClicked();
	// 动态委托无参数：OnPressed 先记下标，OnClicked 再执行
	// （与储物格同口径，不依赖 OnClicked 时刻 IsPressed）。
	UFUNCTION() void HandleBuyCellPressed();
	UFUNCTION() void HandleBuyCellClicked();
	UFUNCTION() void HandleSellCellPressed();
	UFUNCTION() void HandleSellCellClicked();
	UFUNCTION() void HandleStockChanged(ALDWanderingTrader* ChangedTrader);
	UFUNCTION() void HandlePresenceChanged(ALDWanderingTrader* ChangedTrader, bool bPresent);
	UFUNCTION() void HandleInventoryChanged();
	// 声望点数变化（成交涨点/衰减）事件驱动回刷声望行与价格
	UFUNCTION() void HandleReputationChanged(int32 NewPoints, int32 Delta);

	TWeakObjectPtr<ALDPlayerCharacter> Player;
	TWeakObjectPtr<ALDWanderingTrader> Trader;
	// 已绑委托的背包组件（换绑/销毁时解绑，防旧 Pawn 事件误刷）
	TWeakObjectPtr<ULDInventoryComponent> BoundInventory;
	// 已绑委托的声望组件（换绑/销毁时解绑，同 BoundInventory）
	TWeakObjectPtr<ULDTraderReputationComponent> BoundReputation;

	UPROPERTY() TObjectPtr<UBorder> PanelBorder;
	UPROPERTY() TObjectPtr<UTextBlock> TitleText;
	UPROPERTY() TObjectPtr<UTextBlock> BalanceText;
	UPROPERTY() TObjectPtr<UTextBlock> ReputationText;
	UPROPERTY() TObjectPtr<UButton> BtnSellMode;
	UPROPERTY() TObjectPtr<UTextBlock> SellModeLabel;
	UPROPERTY() TObjectPtr<UButton> BtnClose;
	UPROPERTY() TObjectPtr<UTextBlock> BuyHeaderText;
	UPROPERTY() TObjectPtr<UTextBlock> SellHeaderText;
	UPROPERTY() TObjectPtr<UUniformGridPanel> BuyGrid;
	UPROPERTY() TObjectPtr<UUniformGridPanel> SellGrid;
	UPROPERTY() TObjectPtr<UTextBlock> StatusText;
	// 格子控件与格同序；色块/图标/首字/文字单独持有以便只刷
	// 内容不重建（图标层空=色块+首字回退，同储物格口径）。
	UPROPERTY() TArray<TObjectPtr<UButton>> BuyCellButtons;
	UPROPERTY() TArray<TObjectPtr<UBorder>> BuyCellSwatches;
	UPROPERTY() TArray<TObjectPtr<UImage>> BuyCellIcons;
	UPROPERTY() TArray<TObjectPtr<UTextBlock>> BuyCellGlyphLabels;
	UPROPERTY() TArray<TObjectPtr<UTextBlock>> BuyCellLabels;
	UPROPERTY() TArray<TObjectPtr<UButton>> SellCellButtons;
	UPROPERTY() TArray<TObjectPtr<UBorder>> SellCellSwatches;
	UPROPERTY() TArray<TObjectPtr<UImage>> SellCellIcons;
	UPROPERTY() TArray<TObjectPtr<UTextBlock>> SellCellGlyphLabels;
	UPROPERTY() TArray<TObjectPtr<UTextBlock>> SellCellLabels;

	int32 PendingBuyIndex = -1;
	int32 PendingSellIndex = -1;
	bool bSellAllMode = false; // 右栏点格卖全部（标题行开关切）
};

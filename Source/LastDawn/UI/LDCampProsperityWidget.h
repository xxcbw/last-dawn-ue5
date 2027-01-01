#pragma once
#include "CoreMinimal.h"
#include "Blueprint/UserWidget.h"
#include "LDCampProsperityWidget.generated.h"

class UBorder;
class UButton;
class UProgressBar;
class UScrollBox;
class UTextBlock;
class ALDPlayerCharacter;
class ULDCampProsperityComponent;

DECLARE_DYNAMIC_MULTICAST_DELEGATE(FLDOnCampProsperityClosed);

// 营地繁荣度面板（C++ UMG，无 WBP 依赖，写法仿
// ULDAchievementListWidget）：让玩家看见当前等级/评分、距下一级
// 进度、评分构成明细与当前生效增益的实际数值。建议 HUD 居中
// 1400×880 落位（与任务/背包/制作/成就面板同规格，不压右下
// 战斗区、不压中间正下方物品栏），入口为收纳盒「营地」条目、
// 已纳入 HUD 十一面板互斥（CloseAllPanels，暂停/死亡自动关）。
// 打开不暂停游戏（根
// SelfHitTestInvisible，空白触摸穿透到摇杆/视角，面板内滚动
// 列表与按钮可点；战斗按钮常驻不动）。
//
// 数据全部来自玩家 ULDCampProsperityComponent（ALDPlayerCharacter::
// CampProsperity）的只读查询，本面板不存评分状态、不改等级/增益：
// GetCurrentLevel/GetHighestLevel/GetScore/GetBreakdown、
// GetScoreToNextLevel/GetNextLevelThreshold/GetLevelName/
// GetLevelThreshold、IsOwnerInCamp、四项已注入增益
// GetCampHealthRegenPerSec/GetCampStaminaRegenMultiplier/
// GetTraderBuyPriceMultiplier/GetCropBonusYieldChance、
// GetClaimableRewardLevels（仅提示待领，不在本面板发放——发放走
// 升级回调两阶段流程，见 Docs/CampProsperity.md）。夜袭奖励倍率
// 无结算函数、属预留，未接的增益不在 UI 里宣传，故不列。
// 评分构成行尾的「上限」是 Docs/CampProsperity.md 公式表的封顶值
// （组件未暴露上限查询），改公式时须同步本文件 kScoreCaps。
//
// 事件驱动、无 Tick、无轮询（手机省电口径）：绑
// OnProsperityLevelChanged（升/掉级）与 OnProsperityLevelUp
// （升级）刷新，面板收起（Collapsed）时不重建、打开 RefreshAll
// 覆盖。注意组件只有等级变化委托、没有评分变化委托：同级内
// 评分涨跌（建一件构件 +1 分）不会自动刷新，靠 HUD 打开时
// RefreshAll 先 RecalculateNow() 一次（文档集成清单第 7 条）+
// 面板内「刷新」按钮手动复算。NativeConstruct/BindToPlayer 只
// 按缓存重建、不复算，避免 HUD 预创建面板时抢在组件首次静默
// 复算（BeginPlay 后 2s）之前广播升级 Toast。NativeDestruct 解绑。
//
// 两种用法同其他面板：①纯 C++ CreateWidget 后挂 HUD Canvas，
// NativeConstruct 代码拼控件；②WBP 子类绑同名子控件换贴图字体
// （明细/增益行仍由 C++ 生成进 DetailScroll）。
// ⚠️ 未编译验证（本机无 UE 环境）。
UCLASS(Blueprintable)
class LASTDAWN_API ULDCampProsperityWidget : public UUserWidget
{
	GENERATED_BODY()
public:
	UPROPERTY(BlueprintAssignable, Category = "LastDawn|UI")
	FLDOnCampProsperityClosed OnClosed;

	// 绑定玩家并接其繁荣度组件委托；HUD 创建面板与 BindToPlayer
	// 时调用。重复绑定同一玩家无副作用（AddUniqueDynamic）；换
	// 玩家清去重快照。只按缓存重建、不复算（见头文件注释）。
	UFUNCTION(BlueprintCallable, Category = "LastDawn|UI")
	void BindToPlayer(ALDPlayerCharacter* InPlayer);

	// 复算一次后按当前状态重建整面板。HUD 每次打开时调用
	// （含读档 ImportState 静默校准、同级评分变化的即时性）。
	UFUNCTION(BlueprintCallable, Category = "LastDawn|UI")
	void RefreshAll();

protected:
	virtual void NativeConstruct() override;
	virtual void NativeDestruct() override;

	// WBP 可选绑定（同名，缺任一则整面板走 C++ 兜底生成，
	// 与成就面板 all-or-nothing 口径一致）。
	UPROPERTY(meta = (BindWidgetOptional)) TObjectPtr<UBorder> PanelBorder;
	UPROPERTY(meta = (BindWidgetOptional)) TObjectPtr<UTextBlock> LevelSummaryText;
	UPROPERTY(meta = (BindWidgetOptional)) TObjectPtr<UTextBlock> ProgressText;
	UPROPERTY(meta = (BindWidgetOptional)) TObjectPtr<UProgressBar> LevelProgressBar;
	UPROPERTY(meta = (BindWidgetOptional)) TObjectPtr<UButton> BtnRefresh;
	UPROPERTY(meta = (BindWidgetOptional)) TObjectPtr<UButton> BtnClose;
	UPROPERTY(meta = (BindWidgetOptional)) TObjectPtr<UScrollBox> DetailScroll;

private:
	void BuildFallbackIfNeeded();
	void ResolveComponents();
	void UnbindDelegates();
	void PlayClick();
	// 按组件缓存重建显示（不复算）。bForce=false 时与上次显示
	// 的等级+评分相同则跳过（升级时 Changed/LevelUp 两委托连
	// 发，第二次重建是浪费）；打开/手动刷新走 RefreshAll 强制。
	void Rebuild(bool bForce);

	UFUNCTION() void HandleCloseClicked();
	UFUNCTION() void HandleRefreshClicked();
	UFUNCTION() void HandleLevelChanged(int32 OldLevel, int32 NewLevel);
	UFUNCTION() void HandleLevelUp(int32 NewLevel, FText LevelName, bool bFirstTime);

	TWeakObjectPtr<ALDPlayerCharacter> Player;
	TWeakObjectPtr<ULDCampProsperityComponent> Prosperity;
	// RefreshAll 复算中标记：RecalculateNow 广播等级委托时
	// 处理函数跳过，RefreshAll 随后统一强制重建一次。
	bool bRecalculating = false;
	// 上次已显示的等级/评分（-1=未显示过），委托去重用。
	int32 LastShownLevel = -1;
	int32 LastShownScore = -1;
};

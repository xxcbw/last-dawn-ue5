#pragma once
#include "CoreMinimal.h"
#include "Blueprint/UserWidget.h"
#include "TimerManager.h"
#include "LDWorldMapWidget.generated.h"

class UBorder;
class UButton;
class UTextBlock;
class UVerticalBox;
class ALDPlayerCharacter;
class ULDMinimapWidget;

DECLARE_DYNAMIC_MULTICAST_DELEGATE(FLDOnWorldMapClosed);

// 大地图面板（C++ UMG，无 WBP 依赖，写法仿 ULDBackpackWidget）：
// 收纳盒「地图」条目开关。此前该条目只广播 OnDrawerEntryClicked、
// 无任何监听方，点击等于死按钮；本面板补上真实界面，HUD 内懒创建
// 复用、居中 1400×880（与背包/制作面板同规格，不压右下战斗区、
// 不压中间正下方物品栏），六面板互斥由 HUD 管。打开不暂停游戏
// （根 SelfHitTestInvisible，空白触摸穿透到摇杆/视角；战斗按钮
// 常驻不动）。
//
// 地图迷雾探索（2027-01-01，Docs/MapExploration.md）：内嵌
// 地图开迷雾遮罩（未探索压暗/已探索亮显）且 MapExtent 对齐
// 探索边界 ±96m（旧默认 ±400m 占位覆盖面会让七区挤在图心、
// 迷雾只占中央一小块）；右侧名单上方显示探索率百分比与格数
//（ExplorationText，打开刷新+打开期间 1Hz 位姿定时器顺带
// 更新，关着零开销）。未绑探索组件时百分比行显示「未探明」
// 不编造数字、迷雾不画（旧行为兜底）。
// 内容：左侧内嵌一个 ULDMinimapWidget 放大显示，复用其真实标记
// （篝火点燃/熄灭/陷落、七区据点未清剿/已清剿、已解锁快速
// 旅行路牌赭黄标记、已发现搜刮点补给箱标记（档位分色、
// 冷却压暗）、玩家箭头，
// 标记来源与小地图同一套缓存，不另画一份假地图）；右侧八区名单
// 与状态：晨光营地 + 七区据点，区名按 Docs/Story.md §2 八大区域，
// 清剿状态从关卡 ALDZoneStronghold Actor 实读（ZoneId 匹配、
// !ShouldSpawnInfected() 为已清剿，与小地图标记同一判定）；
// 关卡里查不到对应据点的区显示「未探明」，不编造状态。下方图例
// 说明标记颜色含义（颜色口径与 LDMinimapWidget.cpp 一致）。
//
// 刷新模型（手机口径）：无 Tick。HUD 打开时调 NotifyOpened——
// RefreshAll（RefreshMarkers + 玩家位姿 + 八区名单）并起 1Hz
// 定时器只更新玩家位姿（SetPlayerPose 内部节流刷新标记缓存）；
// HUD 关闭时调 NotifyClosed 停表，NativeDestruct 同样停表。
// 定时器只在面板打开期间存在，关着零开销。
//
// 两种用法同其他面板：①纯 C++ CreateWidget 后挂 HUD Canvas，
// NativeConstruct 代码拼控件（内嵌小地图同样 C++ 创建）；
// ②WBP 子类绑同名子控件换贴图字体（MapView 须绑一个
// ULDMinimapWidget 子类实例，八区行仍由 C++ 生成进 ZoneList）。
// ⚠️ 未编译验证（本机无 UE 环境）。
UCLASS(Blueprintable)
class LASTDAWN_API ULDWorldMapWidget : public UUserWidget
{
	GENERATED_BODY()
public:
	UPROPERTY(BlueprintAssignable, Category = "LastDawn|UI")
	FLDOnWorldMapClosed OnClosed;

	// 绑定玩家（位姿来源）；HUD 创建面板与 BindToPlayer 时调用。
	UFUNCTION(BlueprintCallable, Category = "LastDawn|UI")
	void BindToPlayer(ALDPlayerCharacter* InPlayer);

	// 全量刷新：标记缓存 + 玩家位姿 + 八区名单。HUD 打开时经
	// NotifyOpened 调用，也可单独调。
	UFUNCTION(BlueprintCallable, Category = "LastDawn|UI")
	void RefreshAll();

	// HUD 打开/关闭面板时调用：打开全量刷新并起 1Hz 位姿定时器，
	// 关闭停表。重复调用安全（定时器重设/清表幂等）。
	UFUNCTION(BlueprintCallable, Category = "LastDawn|UI")
	void NotifyOpened();

	UFUNCTION(BlueprintCallable, Category = "LastDawn|UI")
	void NotifyClosed();

protected:
	virtual void NativeConstruct() override;
	virtual void NativeDestruct() override;

	// WBP 可选绑定（同名，缺任一则整面板走 C++ 兜底生成，
	// 与背包面板 all-or-nothing 口径一致）。
	UPROPERTY(meta = (BindWidgetOptional)) TObjectPtr<UBorder> PanelBorder;
	UPROPERTY(meta = (BindWidgetOptional)) TObjectPtr<ULDMinimapWidget> MapView;
	UPROPERTY(meta = (BindWidgetOptional)) TObjectPtr<UVerticalBox> ZoneList;
	// 探索率行（WBP 可选绑定；不绑则百分比改拼进 ZoneList
	// 首行，见 RefreshZoneList，不丢显示）。
	UPROPERTY(meta = (BindWidgetOptional)) TObjectPtr<UTextBlock> ExplorationText;
	UPROPERTY(meta = (BindWidgetOptional)) TObjectPtr<UTextBlock> LegendText;
	UPROPERTY(meta = (BindWidgetOptional)) TObjectPtr<UButton> BtnClose;

private:
	void BuildFallbackIfNeeded();
	void RefreshZoneList();
	void UpdateExplorationText();
	void UpdatePlayerPose();
	void StopPoseTimer();
	void PlayError();
	void PlayClick();

	UFUNCTION() void HandleCloseClicked();
	UFUNCTION() void HandlePoseTimer();

	TWeakObjectPtr<ALDPlayerCharacter> Player;
	FTimerHandle PoseTimer;
};

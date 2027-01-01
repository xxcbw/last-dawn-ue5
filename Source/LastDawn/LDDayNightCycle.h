#pragma once
#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "LDDayNightCycle.generated.h"

class ADirectionalLight;
class ASkyLight;
class ULDSeasonComponent;

// 昼夜循环：驱动太阳光角度/强度，夜晚通知感染者增强感知。
// 默认档用烘焙全局光 + 动态太阳光；极致档才实验性开 Lumen（见 LDQualitySettings）。
// 跨天口径：DayCount 在午夜（24:00）递增；「曙光一日」在黎明
// （夜->昼边沿，DawnHour）开启——调任务组件 StartDawnDay(DayCount)
// 并推进剧情计数器 dawn_day（只升不降、随存档落盘，作跨天幂等锚点）。
// 读档/调试直接改写 DayCount/TimeOfDay 会被识别为外部跳变：只按落点
// 同步一次（落白天尝试开当日、落夜里不开），不逐天连推、也不误重启
// 已开启/已结算的当日闭环（守卫见 .cpp HandleDawnDayAdvance）。
// 太阳光色温（2027-01-01 四季集成批）：本类既有 0.5s Tick
// 白天把 Sun 光色写为白色向四季组件 GetSeasonSunTintColor
// 混 GetSeasonSunTintBlend01（换季过渡插值随之跟随，脏比较
// 没变不重写）；夜里不写——血月管理器是夜里光色写入方、
// 黎明恢复到同一季节色（见 LDBloodMoonManager），非血月夜
// 保持入夜前季节色作月光色温。找不到四季组件时不写光色，
// 行为与接线前一致。SkyLight 不染（避免与血月环境光双写）。
// 夜袭存活结算（ULDQuestComponent::NotifyNightRaidSurvived，内部无
// 幂等、每次调用剧情计数器 NightRaidsSurvived +1）与采集节点黎明
// 再生也挂在同一黎明边沿上，守卫见 .cpp SettleNightRaidSurvival /
// RespawnGatherablesAtDawn：只有自然入夜真正开过夜袭的夜晚才结算，
// 读档落夜里/调试跳时/未开夜袭都不误报，一夜只结算一次。
UCLASS()
class LASTDAWN_API ALDDayNightCycle : public AActor
{
	GENERATED_BODY()
public:
	ALDDayNightCycle();
	virtual void Tick(float DeltaSeconds) override;
	// 黎明/入夜时刻（小时）：IsNight 与跨天判定共用，避免两处口径漂移
	static constexpr float DawnHour = 6.f;
	static constexpr float DuskHour = 19.f;
	UPROPERTY(EditAnywhere, Category="DayNight") ADirectionalLight* Sun;
	UPROPERTY(EditAnywhere, Category="DayNight") ASkyLight* Sky;
	UPROPERTY(EditAnywhere, Category="DayNight") float DayLengthSeconds = 1200.f;
	UPROPERTY(BlueprintReadOnly, Category="DayNight") float TimeOfDay = 9.5f; // 0-24，晨光营地开局
	UPROPERTY(BlueprintReadOnly, Category="DayNight") int32 DayCount = 1;
	UFUNCTION(BlueprintPure, Category="DayNight") bool IsNight() const { return TimeOfDay < DawnHour || TimeOfDay >= DuskHour; }
	// 睡眠跳时（床铺 ALDBedroll 专用）：夜晚跳到黎明 DawnHour 并
	// 按自然黎明边沿同一套结算（退夜袭/曙光一日/夜袭存活/采集
	// 再生，顺序与 Tick 黎明分支一致），返回跳过的游戏小时数；
	// 白天调用返回 0 且不改任何状态。与外部跳变（读档/调试直接
	// 改字段）不同：睡眠是真实熬过这一夜，故结算不走跳变分支
	// 的「不清算」口径；本函数同步更新外部跳变识别锚点，下一
	// Tick 不会把这次跳时误判为读档跳变再清一遍武装状态。
	UFUNCTION(BlueprintCallable, Category="DayNight") float SkipToDawn();
	// 入夜自动 StartRaid(DayCount)、天亮 EndRaid()（关卡里放 ALDNightRaidManager 即可）
	UPROPERTY(EditAnywhere, Category="DayNight") bool bAutoNightRaid = true;
	// 黎明自动开「曙光一日」（StartDawnDay + dawn_day 推进，见类注释）
	UPROPERTY(EditAnywhere, Category="DayNight") bool bAutoDawnDay = true;
private:
	bool bWasNight = false;
	bool bNightStateInit = false;
	// 上一 Tick 结束时本系统留下的天数/时刻：与当前字段不一致即外部
	// 跳变（存档恢复直接写字段，见 LDSaveSubsystem；或调试改时间）
	float LastObservedTimeOfDay = 0.f;
	int32 LastObservedDayCount = 0;
	bool bTimeObservedInit = false;
	// 黎明时玩家任务组件尚不存在（Pawn 未生成/被替换）则挂起，
	// 后续 Tick 以既有 0.5s 节奏重试，只推最新一天、不补推中间天
	int32 PendingDawnDay = 0;
	// 夜袭存活结算状态（事件驱动，无新增 Tick 轮询）：
	// bRaidNightArmed 只在自然入夜边沿、且夜袭确实开启（bAutoNightRaid
	// 开 + 关卡里有夜袭管理器）时置位；黎明边沿结算时消费清零，外部
	// 跳变（读档/调试改时间）直接清零不结算——落夜里同步开的夜袭不
	// 计存活（没经历入夜就不算熬过整夜，宁可少报不误报）。
	bool bRaidNightArmed = false;
	// 当夜玩家死过（入夜时绑定生存组件 OnDeath 记录）：死亡后会在
	// 营地重生、黎明时 IsAlive 可能已恢复，但死过就不算 survived
	bool bPlayerDiedThisRaidNight = false;
	// 上次已结算的黎明天数（DayCount 口径）：同日重复边沿/重入的
	// 第二道防重守卫，与 bRaidNightArmed 消费清零双保险
	int32 LastRaidSurvivedSettledDay = 0;
	// 按当前昼夜落点同步夜袭（入夜开、天亮退；管理器自身幂等）。
	// 返回夜袭是否处于开启口径（自动夜袭开且管理器存在），供入夜
	// 边沿决定是否武装存活结算；天亮调用忽略返回值
	bool SyncNightRaid(bool bNightNow);
	// 自然入夜边沿武装存活结算：绑定当前玩家生存组件 OnDeath
	// （AddUniqueDynamic，同一 Pawn 跨夜不重复绑；Pawn 被替换时旧
	// 组件随旧 Pawn 销毁、绑定自动失效，下一夜重新绑新 Pawn）
	void ArmNightRaidSurvival();
	UFUNCTION() void HandlePlayerDeathDuringRaidNight();
	// 黎明边沿结算昨夜存活：未武装/当夜死过/黎明时仍死亡/找不到
	// 玩家或任务组件都静默跳过不崩，且无论是否上报都消费武装状态
	// （一夜只结算一次，不挂起重试——与 PendingDawnDay 不同口径：
	// 任务组件黎明缺席说明这一夜的存活无处记账，补报反而会把
	// 计数记到错误的 DawnDay 上）
	void SettleNightRaidSurvival();
	// 黎明边沿全图采集节点再生（ALDGatherable::ForceRespawnAtDawn，
	// 只恢复已采空的）。一天一次 GetAllActorsOfClass：O(全图 Actor)
	// 扫描每天至多一次，手机可接受（本类既有感染者感知同步每
	// 0.5s 就全图查一次控制器，比这频繁得多）；只挂自然黎明边沿，
	// 读档/调试跳变落白天不触发，防跳变刷资源
	void RespawnGatherablesAtDawn();
	// 黎明边沿批量推进建筑内搜刮点刷新（ALDLootRefreshPoint::
	// AdvanceAllToDay，到期点刷新新一批；注册表弱引用、一天
	// 一次，与采集再生同边沿同口径，睡眠跳黎明同样走）。
	// 不接也能靠交互惰性刷新，接了地图/提示同步准确。
	void AdvanceLootRefreshAtDawn();
	// 白天太阳光季节色温（见类注释）：弱引用缓存主角四季
	// 组件（失效自动重找），目标色与上次写入差超阈值才
	// SetLightColor，不逐拍脏渲染状态
	void ApplySeasonSunTint();
	TWeakObjectPtr<ULDSeasonComponent> CachedSeason;
	FLinearColor LastAppliedSunTint = FLinearColor::White;
	bool bSunTintApplied = false;
	// 尝试开启 TargetDay 的「曙光一日」：一天只开一次，重复边沿/读档
	// 落白天/已结算都不重启（守卫细节见 .cpp）
	void HandleDawnDayAdvance(int32 TargetDay);
};

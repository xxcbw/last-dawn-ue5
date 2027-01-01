#pragma once
#include "CoreMinimal.h"
#include "Components/ActorComponent.h"
#include "TimerManager.h"
#include "LDColdSnapComponent.generated.h"

class ALDBloodMoonManager;
class ALDCampfire;
class ALDDayNightCycle;
class ULDAcidRainComponent;
class ULDSurvivalComponent;
class ULDWetnessComponent;

// ============================================================================
// 寒潮事件（2027-01-01，只挂主角；手机架构，无 Tick）
//
// 定位：低频白天天气事件（与酸雨同级、互斥）。与酸雨不同，本组件
// 自调度触发：黎明后掷骰（默认约 12%/天、两场之间至少隔 2 个完整
// 天、血月日与酸雨同日互斥），命中后先 60s 预告 Toast，再持续约
// 300s、保证入夜前结束。集成方也可手动 StartColdSnap/StopColdSnap
// （调试/剧情），手动触发不走掷骰守卫。
//
// 实查既有实现后新增（不重复造）：
// - ALDDayNightCycle：DayCount/TimeOfDay/IsNight() + DawnHour=6 /
//   DuskHour=19 常量，无黎明委托（血月管理器同因用 2s 轮询边沿）。
//   本组件用 10s 低频心跳读它判黎明边沿（见下手机架构），不改昼夜
//   文件。DayLengthSeconds 默认 1200s，白天 13 游戏小时约 650 真实
//   秒，300s 寒潮约占半个白天，故只在黎明后不久开场（见调度）。
// - ALDBloodMoonManager：IsBloodMoonDay(Day) 查询（酸雨调度同口径
//   避让）。本组件弱引用缓存、节流发现，找不到按非血月日处理不崩。
// - ULDAcidRainComponent：同挂主角，IsAcidRaining() 查询。掷骰日
//   若酸雨已在下则当天不触发；预告结束开场前与进行中每拍复查，
//   酸雨一旦同现寒潮让位提前结束（同日互斥的本侧守卫）。反向守卫
//   （寒潮日天气系统不再掷酸雨）须主线在 LDWeatherSystem::
//   MaybeScheduleAcidRain 加一行查 HasColdSnapOnDay，见
//   Docs/ColdSnap.md 接线点——本组件不改天气文件。
// - ULDSurvivalComponent：体温 0~100、中性 50、<=20 失温扣血；夜降
//   0.03/s、淋雨降 0.04/s（不分室内外）、白天低于中性回升 0.02/s。
//   寒潮降温经其既有 AddBodyTemperature 入口结算，不改生存文件、
//   不直接扣血（冻伤走既有失温阈值链，死因口径不变）。
// - ULDWetnessComponent：GetWetness01()/IsGettingWetFromRain() 只读
//   联动（湿透加重寒潮降温，见下统一口径），不写湿身值。避风判定
//   复用其口径：头顶 +220~+1500cm、ECC_WorldStatic 射线；另加篝火
//   取暖半径（ALDCampfire::GetWarmth01>0，篝火列表 4s 缓存刷新同
//   湿身口径）。无屋顶的纯避风（墙后/山坳）射线检不出，集成方有
//   建筑体积等更准判定可用 SetSheltered 注入覆盖。
// - ALDWeatherVisuals：雾的唯一写入方（血月 SetBloodMoonFogTint01 /
//   酸雨自查 IsAcidRaining 染黄绿灰，密度/颜色协调都在它内部）。
//   本组件绝不写雾，只暴露 GetVisualTint01() 强度供其 SlowPoll
//   自查混色（冷灰蓝建议值见 Docs/ColdSnap.md），与酸雨/血月同
//   口径、无双写；三者调度互斥（寒潮白天、血月夜、酸雨同日互斥），
//   万一同现的混色优先序由 WeatherVisuals 决定（建议血月>酸雨>
//   寒潮，同其现有酸雨先混血月后混口径）。
// - 移速：感染/伤势/蹲伏均以 GetMoveSpeedMultiplier() 倍率接口供
//   主角 Tick 合成 MaxWalkSpeed，本组件同口径只给倍率不写速度。
//
// 玩法与降温统一口径（防双重叠加，核心）：
// 寒潮目标降温率 = (BaseCoolingPerSec + Wetness01 *
// WetAggravationPerSec) * Intensity01（强度 0~1 平滑爬升/收尾）。
// 本组件每拍只补差额：实际施加 = max(0, 目标值 - 其它系统本拍已
// 施加的同类降温)，其中其它降温按镜像值估算 = max(露天淋雨 ?
// AssumedRainCoolingPerSec : 0, Wetness01 *
// AssumedWetCoolingMaxPerSec)（湿身组件自身也是只补差额，故雨+湿
// 合计 = max(0.04, 0.03*Wetness01)，与湿身头文件口径一致）。即
// 总降温 = max(既有降温, 寒潮目标)，永不叠加翻倍；湿透的加重已
// 含在目标值里。镜像值须与生存/湿身默认值同步，改那边同步改这里。
// 避风（屋檐/室内注入）或篝火取暖半径内：寒潮降温与移速惩罚全停
// （湿衣服自身失温仍由湿身组件结算，不归寒潮管）。露天移速倍率
// 按强度在 1 与 ExposedMoveSpeedMultiplier（0.92）间插值。
//
// 手机架构：无 Tick。平时 10s 心跳（只读昼夜两字段 + 弱引用有效性，
// 零射线零扫描；昼夜/血月发现失败时节流重试）；预告+进行中切 1Hz
// 结算（1 次避风射线 + 篝火缓存 4s 刷新 + 一次体温增减），结束降
// 回心跳。无粒子/材质/光源（视觉由 WeatherVisuals 绑强度做），
// GetVisualTint01 已按画质档/热降级静默缩放（流畅 x0.6、极致
// x1.15 钳 1，热步 1/2/3 再乘 0.85/0.7/0.55，与酸雨视觉同口径），
// 不弹窗。默认均衡档（1920x864~2218x1024 动态、60 帧不烫）新增
// 负载可忽略；战斗按钮/HUD 布局本组件不碰，只给委托与查询。
//
// 存档：不进存档、不升存档版本（同酸雨）。寒潮是分钟级事件态，
// 掷骰锚点（LastRolledDay/LastColdSnapDay）只在内存：读档/重生当
// 无寒潮，且当天可能重新掷骰、间隔守卫随读档重置——低频事件可
// 接受，如实标注见 Docs/ColdSnap.md 未验项。体温既有存档照常落盘。
//
// 集成（主线做，本组件不自挂载）：主角 CreateDefaultSubobject 挂载
// + HUD 小字/Toast + 移速倍率合成 + WeatherVisuals 雾混色 + 风声音
// 量，精确接线点见 Docs/ColdSnap.md。
// ⚠️ 未编译验证（本机无 UE 环境），数值待真机手玩回校。
// ============================================================================

// 寒潮预告开始（距开场秒数）：HUD/视觉可提前淡入，Toast 文案另走
// OnColdSnapMessage，本委托不重复发文案。
DECLARE_DYNAMIC_MULTICAST_DELEGATE_OneParam(FOnLDColdSnapApproaching,
	float, LeadSeconds);
// 寒潮正式开始（本次总时长秒）：HUD/视觉/音效集成订阅。
DECLARE_DYNAMIC_MULTICAST_DELEGATE_OneParam(FOnLDColdSnapStarted,
	float, DurationSeconds);
// 寒潮结束（实际持续秒 + 是否自然结束；被 StopColdSnap/酸雨让位/
// 入夜截断为 false）。
DECLARE_DYNAMIC_MULTICAST_DELEGATE_TwoParams(FOnLDColdSnapEnded,
	float, ActualDurationSeconds, bool, bEndedNaturally);
// 露天暴露状态翻转（寒潮中 true=正在挨冻、false=已避风/篝火旁）：
// HUD 小字事件驱动刷新，不轮询；开始/结束时也按当前状态补发一次。
DECLARE_DYNAMIC_MULTICAST_DELEGATE_OneParam(FOnLDColdSnapExposureChanged,
	bool, bExposed);
// Toast 文案（寒潮将至/开始/挨冻警告/结束，带节流）：集成层转既有
// ULDToastWidget::ShowToast（Normal，不弹窗），本组件不拼 UI 风格。
DECLARE_DYNAMIC_MULTICAST_DELEGATE_OneParam(FOnLDColdSnapMessage, FText, Message);

UCLASS(ClassGroup = (LastDawn), meta = (BlueprintSpawnableComponent))
class LASTDAWN_API ULDColdSnapComponent : public UActorComponent
{
	GENERATED_BODY()
public:
	ULDColdSnapComponent();
	virtual void BeginPlay() override;
	virtual void EndPlay(const EEndPlayReason::Type EndPlayReason) override;

	// ---- 调度参数（蓝图可调，待真机手玩校准）----
	// 是否自调度（黎明掷骰）：关掉后只剩手动 StartColdSnap，
	// 供主线将来把调度收归天气系统时切换，不改代码
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "ColdSnap")
	bool bAutoSchedule = true;
	// 每日掷骰概率：0.12 约每 8 天一场（再受间隔/互斥守卫，
	// 实际更稀）；低频事件不刷屏
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "ColdSnap",
		meta = (ClampMin = "0.0", ClampMax = "1.0"))
	float DailyChance01 = 0.12f;
	// 两场间隔：DayCount 差须 >= 本值。默认 3 = 中间至少隔 2 个
	// 完整天（第 D 天一场，下一次最早 D+3）
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "ColdSnap",
		meta = (ClampMin = "1"))
	int32 MinDayGap = 3;
	// 首个可掷骰天数：开局前两天不来寒潮（新手先站稳营地；
	// 主线想第 1 天就能来改 1）
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "ColdSnap",
		meta = (ClampMin = "1"))
	int32 FirstEligibleDay = 3;
	// 预告时长（秒）：Toast「寒潮将至」后给玩家回营/找篝火的时间
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "ColdSnap",
		meta = (ClampMin = "0.0"))
	float WarningSeconds = 60.f;
	// 持续时长（秒）：300 约占半个白天（白天约 650 真实秒），
	// 黎明后开场约正午结束；开场前按距入夜剩余时长钳制，
	// 保证入夜前结束（手动触发同样钳，见 StartColdSnap）
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "ColdSnap",
		meta = (ClampMin = "1.0"))
	float DurationSeconds = 300.f;
	// 单次时长硬上限（防集成方误传超长值把玩家冻一整天）
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "ColdSnap",
		meta = (ClampMin = "1.0"))
	float MaxDurationSeconds = 600.f;
	// 黎明后掷骰窗口（游戏小时）：TimeOfDay 在 [DawnHour,
	// DawnHour+本值] 内才掷，睡过头/读档落正午不补掷（防中午
	// 突然预告+300s 压到入夜）。默认 2 = 6:00~8:00 掷骰
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "ColdSnap",
		meta = (ClampMin = "0.0"))
	float DawnRollWindowHours = 2.f;

	// ---- 降温数值（统一口径见类注释）----
	// 露天干身寒潮目标降温率（点/秒，满强度）：0.05 略高于淋雨
	// 0.04；扣白天回升 0.02 后净 -0.03/s，全程露天 300s 约降
	// 9 点（50->41），逼避风不逼死人
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "ColdSnap|Cooling",
		meta = (ClampMin = "0.0"))
	float BaseCoolingPerSec = 0.05f;
	// 湿透加重（点/秒，乘 Wetness01）：浑身湿透目标升到 0.075，
	// 扣回升净 -0.055/s，全程露天约降 16 点（50->34），仍高于
	// 失温阈值 20，但叠夜里/淋雨后续就危险——湿着别硬扛寒潮
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "ColdSnap|Cooling",
		meta = (ClampMin = "0.0"))
	float WetAggravationPerSec = 0.025f;
	// 镜像值：生存组件 RainCoolingPerSec 默认 0.04，改那边同步改这里
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "ColdSnap|Cooling",
		meta = (ClampMin = "0.0"))
	float AssumedRainCoolingPerSec = 0.04f;
	// 镜像值：湿身组件 MaxWetCoolingPerSec 默认 0.03，改那边同步改这里
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "ColdSnap|Cooling",
		meta = (ClampMin = "0.0"))
	float AssumedWetCoolingMaxPerSec = 0.03f;
	// 露天满强度移速倍率（寒风顶人、冻僵手脚）：0.92 轻微下降，
	// 与感染重度 0.85/骨折 0.55 连乘口径一致（主角合成处相乘）
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "ColdSnap",
		meta = (ClampMin = "0.1", ClampMax = "1.0"))
	float ExposedMoveSpeedMultiplier = 0.92f;
	// 强度爬升/收尾时间常数（秒，指数趋近）：开场约 20s 冻透、
	// 结束前自动收尾淡出，视觉与降温共用同一强度不跳变
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "ColdSnap",
		meta = (ClampMin = "0.1"))
	float IntensityTauSeconds = 8.f;
	// 结束前收尾时长（秒）：剩余时长小于本值时强度目标转 0，
	// 寒潮「散去」而非戛然而止；降温/移速随强度同步回落
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "ColdSnap",
		meta = (ClampMin = "0.0"))
	float FadeOutSeconds = 30.f;

	// 避风射线高度（cm，与湿身/酸雨同参数）：头顶上方此范围内有
	// WorldStatic 遮挡视为屋檐/室内。桥下/树冠误判只影响本事件
	// 结算，代价低；玩家自建屋顶默认 WorldStatic 碰撞即可检出
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "ColdSnap",
		meta = (ClampMin = "100.0"))
	float ShelterTraceHeightCm = 1500.f;

	UPROPERTY(BlueprintAssignable, Category = "ColdSnap")
	FOnLDColdSnapApproaching OnColdSnapApproaching;
	UPROPERTY(BlueprintAssignable, Category = "ColdSnap")
	FOnLDColdSnapStarted OnColdSnapStarted;
	UPROPERTY(BlueprintAssignable, Category = "ColdSnap")
	FOnLDColdSnapEnded OnColdSnapEnded;
	UPROPERTY(BlueprintAssignable, Category = "ColdSnap")
	FOnLDColdSnapExposureChanged OnExposureChanged;
	UPROPERTY(BlueprintAssignable, Category = "ColdSnap")
	FOnLDColdSnapMessage OnColdSnapMessage;

	// ---- 事件入口 ----
	// 手动开始（调试/剧情/主线接管调度）：InDurationSeconds<=0 用
	// DurationSeconds，钳到 MaxDurationSeconds 且按距入夜剩余
	// 时长再钳（无昼夜系统时不钳入夜）；已在预告/进行中返回
	// false 不重启。手动触发同样记 LastColdSnapDay，自动掷骰的
	// 间隔守卫照常生效，防手动一场后次日又自动来一场。
	UFUNCTION(BlueprintCallable, Category = "ColdSnap")
	bool StartColdSnap(float InDurationSeconds);
	// 提前结束（预告中调用则取消本场）：广播 OnColdSnapEnded
	// (bEndedNaturally=false，预告期取消实际持续记 0)；无事件
	// 时无动作返回 false。
	UFUNCTION(BlueprintCallable, Category = "ColdSnap")
	bool StopColdSnap();

	// ---- 查询（读缓存，HUD 每帧读也零成本）----
	// 是否处于预告期（已掷中、尚未开场）
	UFUNCTION(BlueprintPure, Category = "ColdSnap")
	bool IsColdSnapApproaching() const { return bWarning; }
	// 是否正在进行（不含预告期）
	UFUNCTION(BlueprintPure, Category = "ColdSnap")
	bool IsColdSnapActive() const { return bActive; }
	// 预告剩余秒数（非预告期返回 0）
	UFUNCTION(BlueprintPure, Category = "ColdSnap")
	float GetWarningRemainingSeconds() const;
	// 本场剩余/已持续秒数（未进行返回 0）
	UFUNCTION(BlueprintPure, Category = "ColdSnap")
	float GetColdSnapRemainingSeconds() const;
	UFUNCTION(BlueprintPure, Category = "ColdSnap")
	float GetColdSnapElapsedSeconds() const;
	// 当前强度 0~1（预告期向 0.25 预爬升给视觉预热、开场后向 1、
	// 收尾向 0；降温与移速都乘它）
	UFUNCTION(BlueprintPure, Category = "ColdSnap")
	float GetIntensity01() const { return Intensity01; }
	// 视觉强度：Intensity01 已乘画质档/热降级静默缩放（见类注释），
	// WeatherVisuals 混雾色直接用它、不要再缩放一遍防双重减弱
	UFUNCTION(BlueprintPure, Category = "ColdSnap")
	float GetVisualTint01() const;
	// 当前是否露天挨冻（进行中且未避风/不在篝火旁；最近一拍判定）
	UFUNCTION(BlueprintPure, Category = "ColdSnap")
	bool IsExposedToColdSnap() const { return bActive && !bSheltered; }
	// 当前是否判定为避风/篝火旁（非寒潮期间为最近一次判定或注入
	// 值，不保证实时，HUD 只在寒潮期间读它）
	UFUNCTION(BlueprintPure, Category = "ColdSnap")
	bool IsSheltered() const { return bSheltered; }
	// 移速倍率（主角 Tick 合成 MaxWalkSpeed 时与感染/伤势/蹲伏/
	// 涉水倍率连乘）：露天按强度插值到 0.92，避风/篝火/非寒潮恒 1
	UFUNCTION(BlueprintPure, Category = "ColdSnap")
	float GetMoveSpeedMultiplier() const;
	// 最近一场寒潮的 DayCount（0=从未；供天气系统反向互斥守卫：
	// MaybeScheduleAcidRain 里查 HasColdSnapOnDay(DayCount) 跳过）
	UFUNCTION(BlueprintPure, Category = "ColdSnap")
	int32 GetLastColdSnapDay() const { return LastColdSnapDay; }
	UFUNCTION(BlueprintPure, Category = "ColdSnap")
	bool HasColdSnapOnDay(int32 Day) const
	{
		return Day > 0 && Day == LastColdSnapDay;
	}
	// HUD 小字提示整句（无预告/寒潮返回空文本，HUD 据此隐藏小字）：
	// 如「寒潮将至 · 找避风处或篝火」「寒潮 · 露天挨冻，找避风处」
	UFUNCTION(BlueprintPure, Category = "ColdSnap")
	FText GetStatusHintText() const;

	// ---- 避风判定注入（可选，集成方有更准室内/避风判定才用）----
	// 注入后覆盖头顶射线+篝火判定，直到 ClearShelteredOverride；
	// 寒潮中注入立即刷新暴露状态并广播翻转。默认不注入走射线+篝火。
	UFUNCTION(BlueprintCallable, Category = "ColdSnap")
	void SetSheltered(bool bInSheltered);
	UFUNCTION(BlueprintCallable, Category = "ColdSnap")
	void ClearShelteredOverride();

private:
	// 定时器拍：平时 IdleIntervalSeconds 心跳判黎明掷骰，
	// 预告/进行中 ActiveIntervalSeconds 结算（见类注释）
	void Step();
	void EnsureTimerInterval(float IntervalSeconds);
	// 黎明掷骰（心跳内调用）：窗口/间隔/血月/酸雨守卫全过才掷，
	// 一天至多掷一次（掷没掷中都记 LastRolledDay，防窗口内反复掷）
	void MaybeRollAtDawn();
	// 命中后进入预告期：广播委托 + Toast，预告倒计时在 Step 里走
	void BeginWarning();
	// 预告结束正式开场（酸雨同现/已入夜则取消本场，见 .cpp）
	void BeginActive();
	// 统一收尾：停结算、强度清零、广播、降回心跳
	void FinishColdSnap(bool bEndedNaturally);
	// 避风判定：注入优先，否则头顶射线或篝火取暖半径内
	bool ResolveSheltered();
	bool TraceSheltered() const;
	void RefreshCampfireCache();
	bool CheckNearLitCampfire() const;
	// 刷新 bSheltered 并在寒潮中广播暴露翻转
	void UpdateSheltered(bool bNewSheltered);
	// 露天一拍降温结算（只补差额口径见类注释）
	void ApplyCooling(float DeltaSeconds);
	void MaybeSendMessage(const FText& Message, bool bForce = false);
	// 懒缓存同体组件与关卡 Actor（找不到对应结算/守卫跳过不崩；
	// 昼夜/血月发现节流，防关卡未放时每拍全图扫描）
	void EnsureComponentsCached();
	ALDDayNightCycle* ResolveDayNight();
	ALDBloodMoonManager* ResolveBloodMoon();
	// 距入夜剩余真实秒数（无昼夜/已入夜返回 -1 表示不钳/不可开场，
	// 区分见 .cpp 调用处注释）
	float SecondsUntilDusk() const;

	bool bWarning = false;
	bool bActive = false;
	bool bSheltered = false;
	bool bHasShelterOverride = false;
	bool bShelterOverrideValue = false;
	// 本场挨冻警告 Toast 是否已发（每场至多一次，防刷屏）
	bool bExposureWarnedThisEvent = false;
	float WarningRemainingSeconds = 0.f;
	float RemainingSeconds = 0.f;
	float ElapsedSeconds = 0.f;
	float Intensity01 = 0.f;
	int32 LastRolledDay = 0;
	int32 LastColdSnapDay = 0;
	double LastStepTimeSeconds = -1.0;
	double LastMessageTimeSeconds = -100.0;
	float EnvLookupCooldown = 0.f;
	float CampfireCacheAgeSeconds = 100.f; // 首拍即刷新
	float CurrentTimerInterval = 0.f;

	TWeakObjectPtr<ULDSurvivalComponent> CachedSurvival;
	TWeakObjectPtr<ULDWetnessComponent> CachedWetness;
	TWeakObjectPtr<ULDAcidRainComponent> CachedAcidRain;
	TWeakObjectPtr<ALDDayNightCycle> CachedDayNight;
	TWeakObjectPtr<ALDBloodMoonManager> CachedBloodMoon;
	TArray<TWeakObjectPtr<ALDCampfire>> CachedCampfires;
	FTimerHandle StepTimer;

	static constexpr float ActiveIntervalSeconds = 1.f;
	static constexpr float IdleIntervalSeconds = 10.f;
	static constexpr float MessageCooldownSeconds = 20.f;
	// 预告期强度预爬升目标（雾先冷下来、降温不开，见 Step）
	static constexpr float WarningIntensityTarget = 0.25f;
};

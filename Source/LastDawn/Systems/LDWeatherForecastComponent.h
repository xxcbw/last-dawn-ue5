#pragma once
#include "CoreMinimal.h"
#include "Components/ActorComponent.h"
#include "TimerManager.h"
#include "Systems/LDSeasonComponent.h" // ELDSeason（委托参数，UHT 需完整定义）
#include "World/LDWeatherSystem.h" // ELDWeather（同上）
#include "World/LDHordeMigrationManager.h" // ELDHordeMigrationPhase（同上）
#include "World/LDDistressSignal.h" // ELDDistressPhase（同上）
#include "LDWeatherForecastComponent.generated.h"

class ULDAcidRainComponent;
class ULDColdSnapComponent;
class ULDSeasonComponent;
class ALDDayNightCycle;
class ALDWeatherSystem;
class ALDBloodMoonManager;
class ALDHordeMigrationManager;
class ALDDistressSignal;

// ============================================================================
// 天气预报电台（2027-01-01，只挂主角；手机架构，无 Tick）
//
// 定位：把已有事件（酸雨/寒潮/血月/尸潮迁徙/无线电求救）的「今日状态 +
// 明日风险」汇成一条可查预报，让玩家提前备战（备篝火燃料/修墙/留弹药），
// 而不是事件临头 45~60s 预告才知道。本组件只读各事件的真实查询口与
// 公开调度参数推导，不触发、不取消、不改任何事件的排期，也不自带一套
// 平行概率表——公式直接读各事件组件上的概率字段（寒潮 DailyChance01、
// 天气 AcidRainChancePerRain、尸潮/求救 TriggerChancePerCheck 等），
// 主线调参后预报自动跟随，推导细节与数值表见 Docs/WeatherForecast.md。
//
// 挂载点选主角（不选 GameMode）：酸雨/寒潮/四季三个组件同挂主角，
// FindComponentByClass 同体直取零扫描；血月/尸潮/求救/天气/昼夜是关卡
// Actor，用 GetActorOfClass 发现并弱引用缓存（同寒潮组件找昼夜/血月
// 口径，失败 30s 节流重试）。挂 GameMode 反而要先找 Pawn 再找同体组件，
// 且 Pawn 被替换时预报状态要迁移；挂主角则 HUD 绑主角组件一条线走完，
// 重生新 Pawn 时新组件 BeginPlay 静默重算（预报不进存档，见下）。
//
// 预报不是全知（准确率机制）：各事件的明日掷骰都还没发生（寒潮黎明
// 掷、酸雨转雨时掷、尸潮/求救白天窗口逐拍掷），本组件给的是按真实
// 调度参数算出的概率估计，文案只给概率区间（「约 0%~30%」）不给
// 精确点值；只有血月是 7 天周期确定事件，文案才写「已排定」。
// 「气象站」建造件提升准确率只留接口：SetForecastAccuracyTier 由主线
// 按营地是否有气象站注入（本组件不实现建造件本体、不查建筑），档位
// 只收窄区间宽度与措辞，不改概率本身——概率是调度参数决定的，
// 气象站不能让寒潮更可能来，只能让预报说得更准。
//
// 刷新（事件驱动，无 Tick）：
// - 订阅既有委托：酸雨开始/结束、寒潮预告/开始/结束、血月预警/开始/
//   结束、尸潮/求救阶段变化、四季更替、天气变化——今日状态一变立刻
//   重算，HUD 小字经 OnForecastUpdated 跟随，不轮询。
// - 黎明/黄昏边界一次性定时器：按昼夜 DayLengthSeconds 换算距下一
//   边界（DawnHour=6 / DuskHour=19）的真实秒数排表，到点重算并排
//   下一边界。每日至多 2 次的 Toast/电台播报只在这两个边界发出
//   （黎明报今日+明日、黄昏报今晚+明日），防刷屏。
// - 60s 安全网只查天数/昼夜相位是否被外部跳变（睡眠 SkipToDawn、
//   读档直接改 DayCount/TimeOfDay 都不发委托）：跳变才重算并重排
//   边界表，平时一拍只读两个字段。主线也可在读档/睡眠后调
//   RefreshForecast(false) 立即静默重算，不等安全网。
//
// 与各事件自身 Toast 的防重复口径（主线集成须守，见 Docs）：
// 预报是「提前量」（明日风险 + 今日概览），各事件 Toast 是「临场
// 预告」（45~60s 后开场）。预报 Toast 只在黎明/黄昏边界发、只讲
// 明日/今晚风险，绝不在事件预告期重复播报同一事件；事件驱动的
// 中途重算只更新 HUD 小字（OnForecastUpdated）不发 Toast。主线把
// OnForecastMessage 转既有 ULDToastWidget::ShowToast（Normal 级、
// 不弹窗），与各事件 Message 委托同通道排队即可，不需额外去重；
// 若边界播报与某事件临场 Toast 同秒相撞，单槽 Toast 后到覆盖
// 先到属可接受（预报全文在电台日志里可回查）。
//
// 存档：不进存档、不升存档版本。预报全部由天数/季节/各事件当前
// 状态推导，读档后静默重算（播报计数按 DayCount 记内存，读档回
// 退天数时计数随天数重置口径见 .cpp，不会把旧档的播报额度带过来
// 刷屏，也不会因读档多弹一次——重算默认静默，边界到点才播报）。
//
// 手机架构：无 Tick、无粒子/材质/光源；常驻开销只有 60s 安全网
// 一拍读字段 + 边界定时器，事件委托回调里做一次 O(5 事件) 纯算术
// 重算。默认均衡档（1920x864~2218x1024 动态、60 帧不烫）新增负载
// 可忽略，热降级无需处理（静默降级不弹窗口径本组件不涉及表现）。
// 战斗按钮/HUD 布局本组件不碰，只给文本与委托。
// ⚠️ 未编译验证（本机无 UE 环境），数值待真机手玩回校。
// ============================================================================

// 预报覆盖的事件（顺序即全文行序：天气类在前、尸潮/求救在后）
UENUM(BlueprintType)
enum class ELDForecastEvent : uint8
{
	AcidRain UMETA(DisplayName = "酸雨"),
	ColdSnap UMETA(DisplayName = "寒潮"),
	BloodMoon UMETA(DisplayName = "血月"),
	HordeMigration UMETA(DisplayName = "尸潮迁徙"),
	DistressSignal UMETA(DisplayName = "无线电求救")
};

// 今日状态（汇聚各事件真实状态；DoneToday=今日已发生过/已占名额，
// ExpectedToday=按排期今日大概率还会来但尚未发出临场预告）
UENUM(BlueprintType)
enum class ELDForecastTodayState : uint8
{
	None UMETA(DisplayName = "无"),
	ExpectedToday UMETA(DisplayName = "今日预计"),
	Warning UMETA(DisplayName = "预告中"),
	Active UMETA(DisplayName = "进行中"),
	DoneToday UMETA(DisplayName = "今日已过"),
	Unknown UMETA(DisplayName = "来源缺失")
};

// 明日风险等级（概率阈值见 Docs：<8% 低、8%~20% 中、>=20% 高；
// Unknown=事件来源不在关卡/主角身上，预报不猜、全文不报该行）
UENUM(BlueprintType)
enum class ELDForecastRisk : uint8
{
	Low UMETA(DisplayName = "低"),
	Medium UMETA(DisplayName = "中"),
	High UMETA(DisplayName = "高"),
	Unknown UMETA(DisplayName = "未知")
};

// 预报准确率档（气象站接口）：只收窄概率区间措辞，不改概率本身。
// Rough=无气象站默认（区间 ±15 个百分点）；Standard=有气象站
// （±8）；Precise=气象站+信号塔双完好（±4，见 Docs/RadioTower.md）。
UENUM(BlueprintType)
enum class ELDForecastAccuracyTier : uint8
{
	Rough UMETA(DisplayName = "粗略"),
	Standard UMETA(DisplayName = "标准"),
	Precise UMETA(DisplayName = "精确")
};

// 单事件预报行（HUD/电台/调试共用；Probability01 是内部估计值，
// 对外文案只露区间，见 RangeText——蓝图调试可读原值核对公式）
USTRUCT(BlueprintType)
struct LASTDAWN_API FLDWeatherForecastEntry
{
	GENERATED_BODY()

	UPROPERTY(BlueprintReadOnly, Category = "Forecast")
	ELDForecastEvent Event = ELDForecastEvent::AcidRain;
	UPROPERTY(BlueprintReadOnly, Category = "Forecast")
	ELDForecastTodayState TodayState = ELDForecastTodayState::Unknown;
	UPROPERTY(BlueprintReadOnly, Category = "Forecast")
	ELDForecastRisk TomorrowRisk = ELDForecastRisk::Unknown;
	// 明日发生概率估计 0~1（按真实调度参数推导；来源缺失为 -1）
	UPROPERTY(BlueprintReadOnly, Category = "Forecast")
	float TomorrowProbability01 = -1.f;
	// true=周期确定事件（血月）：文案写「已排定」不给区间
	UPROPERTY(BlueprintReadOnly, Category = "Forecast")
	bool bDeterministic = false;
	// true=明日被间隔/避让守卫挡住（排期上不会来，概率记 0；
	// 手动/剧情触发仍可越过，文案如实写「排期上」不写死）
	UPROPERTY(BlueprintReadOnly, Category = "Forecast")
	bool bBlockedByGuard = false;
	// 概率区间文案（如「约 0%~30%」；确定/被挡/来源缺失为空）
	UPROPERTY(BlueprintReadOnly, Category = "Forecast")
	FText RangeText;
	// 整行中文（如「明日：寒潮风险高（约 5%~40%），备好篝火燃料」；
	// 今日进行中/预告中时行首换「今日：…」；来源缺失为空文本）
	UPROPERTY(BlueprintReadOnly, Category = "Forecast")
	FText LineText;
};

// 预报内容变化（标题行 + 全文）：HUD 小字订阅刷新，不轮询。
// 中途事件驱动重算也发本委托（只更新显示、不弹 Toast）。
DECLARE_DYNAMIC_MULTICAST_DELEGATE_TwoParams(FOnLDWeatherForecastUpdated,
	FText, HeadlineText, FText, FullText);
// Toast 文案（黎明/黄昏边界播报，每日至多 2 次，Normal 不弹窗）：
// 集成层转既有 ULDToastWidget::ShowToast，本组件不拼 UI 风格。
DECLARE_DYNAMIC_MULTICAST_DELEGATE_OneParam(FOnLDWeatherForecastMessage,
	FText, Message);
// 电台日志行（与 Toast 同边界、同节流，内容为全文多行拼一条）：
// 集成层转 ULDRadioLogWidget::AppendLogEntry（或 TouchHUD 的
// AppendRadioLogEntry 入口），未接时无副作用。
DECLARE_DYNAMIC_MULTICAST_DELEGATE_OneParam(FOnLDWeatherForecastRadioLog,
	FText, LogLine);

UCLASS(ClassGroup = (LastDawn), meta = (BlueprintSpawnableComponent))
class LASTDAWN_API ULDWeatherForecastComponent : public UActorComponent
{
	GENERATED_BODY()
public:
	ULDWeatherForecastComponent();
	virtual void BeginPlay() override;
	virtual void EndPlay(const EEndPlayReason::Type EndPlayReason) override;

	// ---- 风险阈值（蓝图可调；概率估计落哪档，见 Docs 公式表）----
	// 明日概率 < 本值记低风险（默认 8%：夏季寒潮 3%、酸雨约 5% 落低）
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Forecast",
		meta = (ClampMin = "0.0", ClampMax = "1.0"))
	float MediumRiskThreshold01 = 0.08f;
	// 明日概率 >= 本值记高风险（默认 20%：冬季寒潮 24%、尸潮约
	// 21%~29%、求救保底约 70%+ 落高；春/秋寒潮 12% 落中）
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Forecast",
		meta = (ClampMin = "0.0", ClampMax = "1.0"))
	float HighRiskThreshold01 = 0.20f;
	// 每日 Toast/电台播报上限（黎明+黄昏各一次；调 0=只更新 HUD
	// 小字与查询口、不主动播报，电台日志仍可由主线手动取全文）
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Forecast",
		meta = (ClampMin = "0"))
	int32 MaxBroadcastsPerDay = 2;

	UPROPERTY(BlueprintAssignable, Category = "Forecast")
	FOnLDWeatherForecastUpdated OnForecastUpdated;
	UPROPERTY(BlueprintAssignable, Category = "Forecast")
	FOnLDWeatherForecastMessage OnForecastMessage;
	UPROPERTY(BlueprintAssignable, Category = "Forecast")
	FOnLDWeatherForecastRadioLog OnForecastRadioLog;

	// ---- 查询（读缓存，HUD 每帧读也零成本；缓存由刷新路径维护）----
	// HUD 小字标题行（恒有文本：优先今晚/明日最高风险一句，
	// 全低风险时「明日：暂无高风险事件」；无昼夜系统时兜底句）
	UFUNCTION(BlueprintPure, Category = "Forecast")
	FText GetHeadlineText() const { return CachedHeadline; }
	// 电台全文（多行：首行日期季节 + 每事件一行；来源缺失的行
	// 不出现，不编造「无风险」冒充查过）
	UFUNCTION(BlueprintPure, Category = "Forecast")
	FText GetFullForecastText() const { return CachedFullText; }
	// 五事件结构化预报（顺序同 ELDForecastEvent；调试/蓝图拼 UI 用）
	UFUNCTION(BlueprintPure, Category = "Forecast")
	TArray<FLDWeatherForecastEntry> GetForecastEntries() const
	{
		return CachedEntries;
	}
	// 单事件明日风险（查不到/来源缺失返回 Unknown）
	UFUNCTION(BlueprintPure, Category = "Forecast")
	ELDForecastRisk GetTomorrowRisk(ELDForecastEvent Event) const;
	// 最近一次重算时的 DayCount（0=尚未重算/无昼夜系统）
	UFUNCTION(BlueprintPure, Category = "Forecast")
	int32 GetForecastDayCount() const { return CachedDayCount; }

	// ---- 气象站准确率接口（建造件本体不在本组件）----
	// 主线在营地气象站建成/拆除/读档恢复时注入档位；改档立即
	// 静默重算区间文案（不补发 Toast，防建个建筑刷屏）。
	// 默认 Rough；建议映射：无气象站 Rough、有气象站 Standard、
	// 气象站+信号塔双完好 Precise（映射归 ALDRadioTower::ResolveCampAccuracyTier，本组件只收档位）。
	UFUNCTION(BlueprintCallable, Category = "Forecast")
	void SetForecastAccuracyTier(ELDForecastAccuracyTier InTier);
	UFUNCTION(BlueprintPure, Category = "Forecast")
	ELDForecastAccuracyTier GetForecastAccuracyTier() const
	{
		return AccuracyTier;
	}

	// ---- 集成入口 ----
	// 立即重算（读档恢复天数后、睡眠跳时后主线可调，不等边界/
	// 安全网）。bAllowBroadcast=true 且当日播报额度未满时才发
	// Toast/电台行；默认静默只更新缓存与 OnForecastUpdated。
	UFUNCTION(BlueprintCallable, Category = "Forecast")
	void RefreshForecast(bool bAllowBroadcast);

private:
	// 重算核心：汇聚五事件今日状态与明日概率，拼标题/全文，
	// 内容签名变化才广播 OnForecastUpdated；bAllowBroadcast 时
	// 再按每日额度发 Toast/电台行（边界路径传 true）。
	void RecomputeForecast(bool bAllowBroadcast);
	// 黎明/黄昏边界到点：重算（允许播报）+ 排下一边界
	void HandleBoundary();
	// 按当前时刻排下一次边界一次性定时器（无昼夜系统时不排，
	// 靠安全网发现昼夜出现后再排）
	void ScheduleNextBoundary();
	// 60s 安全网：只查天数/昼夜相位跳变（睡眠/读档）与来源
	// 后生成，跳变或新来源出现才重算（静默）并重排边界
	void HandleSafetyCheck();
	// 发现并缓存各事件来源 + 绑定其委托（每实例只绑一次；
	// 返回本拍是否有新来源接上，供安全网决定是否重算）
	bool EnsureSourcesBound();
	// 同体组件（酸雨/寒潮/四季）懒缓存
	void EnsureOwnerComponentsCached();

	// 各事件预报行推导（Today/Tomorrow 口径见 .cpp 与 Docs；
	// 来源缺失返回 TodayState=Unknown 的空行）
	FLDWeatherForecastEntry BuildAcidRainEntry(int32 Today) const;
	FLDWeatherForecastEntry BuildColdSnapEntry(int32 Today) const;
	FLDWeatherForecastEntry BuildBloodMoonEntry(int32 Today) const;
	FLDWeatherForecastEntry BuildHordeEntry(int32 Today) const;
	// 求救明日概率依赖尸潮明日概率（尸潮占名额则求救保底让位），
	// 故入参带尸潮条目；调用顺序在 RecomputeForecast 里固定
	FLDWeatherForecastEntry BuildDistressEntry(int32 Today,
		const FLDWeatherForecastEntry& HordeEntry) const;
	// 明日季节（四季组件 GetSeasonForDay(Today+1)；无四季组件
	// 返回 false，调用方按无季节修正处理，不猜季节）
	bool ResolveTomorrowSeason(int32 Today, ELDSeason& OutSeason) const;
	// 概率 -> 风险档（阈值字段；负概率=来源缺失记 Unknown）
	ELDForecastRisk RiskFromProbability(float Probability01) const;
	// 概率区间文案（按准确率档收窄；确定/被挡返回空）
	FText MakeRangeText(float Probability01, bool bDeterministic,
		bool bBlockedByGuard) const;
	// 事件中文名与备战提示（文案表见 Docs）
	static FText EventDisplayName(ELDForecastEvent Event);
	static FText EventPrepHint(ELDForecastEvent Event);
	static FText RiskDisplayName(ELDForecastRisk Risk);
	// 给条目拼 LineText（今日进行中/预告中优先讲今日，否则讲
	// 明日风险；低风险且今日无事的行在全文里保留、标题不选它）
	void FillLineText(FLDWeatherForecastEntry& Entry) const;

	// 既有委托回调（只触发静默重算，不发 Toast——临场预告归
	// 各事件自身 Message，预报不双弹，见类注释防重复口径）
	UFUNCTION() void HandleAcidRainStarted(float DurationSeconds);
	UFUNCTION() void HandleAcidRainEnded(float ActualDurationSeconds,
		bool bEndedNaturally);
	UFUNCTION() void HandleColdSnapApproaching(float LeadSeconds);
	UFUNCTION() void HandleColdSnapStarted(float DurationSeconds);
	UFUNCTION() void HandleColdSnapEnded(float ActualDurationSeconds,
		bool bEndedNaturally);
	UFUNCTION() void HandleBloodMoonEdge(ALDBloodMoonManager* Manager,
		int32 BloodMoonDay);
	UFUNCTION() void HandleHordePhaseChanged(
		ALDHordeMigrationManager* Event, ELDHordeMigrationPhase Phase);
	UFUNCTION() void HandleDistressPhaseChanged(ALDDistressSignal* Event,
		ELDDistressPhase Phase);
	UFUNCTION() void HandleSeasonChanged(ELDSeason OldSeason,
		ELDSeason NewSeason, int32 DayCount);
	UFUNCTION() void HandleWeatherChanged(ELDWeather OldWeather,
		ELDWeather NewWeather);

	// 来源弱引用（失效自动重找；同体组件随主角生灭）
	TWeakObjectPtr<ULDAcidRainComponent> CachedAcidRain;
	TWeakObjectPtr<ULDColdSnapComponent> CachedColdSnap;
	TWeakObjectPtr<ULDSeasonComponent> CachedSeason;
	TWeakObjectPtr<ALDDayNightCycle> CachedDayNight;
	TWeakObjectPtr<ALDWeatherSystem> CachedWeather;
	TWeakObjectPtr<ALDBloodMoonManager> CachedBloodMoon;
	TWeakObjectPtr<ALDHordeMigrationManager> CachedHorde;
	TWeakObjectPtr<ALDDistressSignal> CachedDistress;
	// 已绑委托的关卡 Actor 实例（换实例才重绑，防重复绑定；
	// 用裸指针仅作身份比对，不解引用，失效比对靠弱引用先判）
	const void* BoundWeatherPtr = nullptr;
	const void* BoundBloodMoonPtr = nullptr;
	const void* BoundHordePtr = nullptr;
	const void* BoundDistressPtr = nullptr;
	// 求救今日已发生过的内存锚点（求救无 HasDistressOnDay 公开
	// 查询口，见 Docs 缺口清单；靠阶段委托记当日，读档后靠
	// 安全网重算时本锚点可能为旧天数——只认 == 今日才生效）
	int32 LastDistressSeenDay = 0;
	// 关卡 Actor 发现失败节流（同寒潮组件 30s 口径，防每拍全图扫）
	double EnvLookupCooldownUntil = 0.0;

	ELDForecastAccuracyTier AccuracyTier = ELDForecastAccuracyTier::Rough;
	TArray<FLDWeatherForecastEntry> CachedEntries;
	FText CachedHeadline;
	FText CachedFullText;
	FString CachedSignature;
	int32 CachedDayCount = 0;
	bool bCachedIsNight = false;
	bool bHasComputed = false;
	// 每日播报计数（按 DayCount 记；天数变化/回退即重置，
	// 读档不带旧额度，见类注释存档口径）
	int32 BroadcastDayCount = 0;
	int32 BroadcastsUsedToday = 0;

	FTimerHandle BoundaryTimer;
	FTimerHandle SafetyTimer;

	static constexpr float SafetyIntervalSeconds = 60.f;
	static constexpr float EnvLookupRetrySeconds = 30.f;
};

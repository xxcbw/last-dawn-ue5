#pragma once
#include "CoreMinimal.h"
#include "Components/ActorComponent.h"
#include "TimerManager.h"
#include "LDSeasonComponent.generated.h"

class ALDDayNightCycle;

// ============================================================================
// 四季系统（2027-01-01，只挂主角；手机架构，无 Tick）
//
// 定位：由游戏天数推导的常驻底色系统，不是事件。季节是雾色/光照
// 色温的底色、环境温度基线与刷怪倍率的来源；血月/酸雨/寒潮等事件
// 在其之上覆盖（雾色优先序见下）。本组件只提供查询口与更替委托，
// 不写雾、不写光、不改体温组件、不改刷怪导演——集成由主线按
// Docs/SeasonSystem.md 接线清单做，本组件不自挂载。
//
// 推导口径：每季 DaysPerSeason 个游戏日（默认 7），春/夏/秋/冬
// 循环。开局（DayCount=1）定在秋季：灰黄低饱和的末世基调本就是
// 深秋色，开局画面与既有尘霾基线一致不跳变；且第 7 天夜晚是首个
// 血月（ALDBloodMoonManager::CycleDays=7），熬过首个血月次日入冬，
// 季节更替与血月节奏咬合（之后每季更替前夜都是血月夜），给玩家
// 「血月之后天更冷」的明确预期与 7 天备柴囤粮的准备期。开局若定
// 春季则暖意与末世感相悖、冬季要等第 22 天才第一次出现，四季在
// 一局里存在感太弱。季节只由 DayCount 推导：不进存档、不升存档
// 版本，读档后按恢复的天数自动一致（同酸雨/寒潮不进存档口径，
// 但本系统连掷骰锚点都没有，读档零偏差）。
//
// 实查既有实现后新增（不重复造）：
// - ALDDayNightCycle：DayCount（午夜递增、开局 1）/TimeOfDay/
//   IsNight() + DawnHour=6/DuskHour=19，无跨天委托（寒潮同因用
//   低频心跳读字段）。本组件 10s 心跳读它判季节更替，不改昼夜
//   文件。找不到昼夜时按 DayCount=1（秋季）兜底查询不崩，发现
//   失败 30s 节流重试（同寒潮口径）。
// - ALDWeatherVisuals：雾的唯一写入方。既有混色优先序写死为
//   天气色 -> 寒潮 -> 酸雨 -> 血月（后混优先）。季节是底色，
//   插在最前面：季节雾色先染晴天基线/天气目标色（非晴天只染
//   一部分，见 Docs/SeasonSystem.md），再依次被寒潮/酸雨/血月
//   覆盖。本组件绝不写雾，只给 GetSeasonFogColor() +
//   GetSeasonFogBlend01()（已含画质档/热降级静默缩放，同寒潮
//   GetVisualTint01 口径，视觉侧不要再缩放一遍）+
//   GetSeasonFogDensityScale()（只缩放晴天基线密度，恶劣天气
//   绝对值与事件密度地板不动）供其 SlowPoll 自查。
// - 光照色温：昼夜系统只写太阳光强度不写颜色，血月管理器是夜里
//   光色的写入方。本组件只给 GetSeasonSunTintColor() +
//   GetSeasonSunTintBlend01() 倾向值，集成方白天把太阳光色向它
//   混合、血月夜由血月覆盖、黎明恢复到季节色而非纯白（接线点
//   见文档，本组件不碰光源）。
// - ULDSurvivalComponent：体温 0~100、中性 50、<=20 失温、>=85
//   过热；夜降 0.03/s、淋雨降 0.04/s、白天低于中性回升 0.02/s、
//   高于舒适上限 70 散热 0.04/s。本组件不直接改体温（不同于寒
//   潮经 AddBodyTemperature 只补差额结算——季节是基线不是事件
//   增量），只给两个二选一查询口：
//   GetSeasonNeutralTemperatureOffset()（推荐：平移中性点，
//   白天回升目标与散热下限同步平移，平衡点有界不会无限漂移）
//   或 GetAmbientTemperatureOffsetPerSec()（速率式：每秒直接
//   增减的等效值）。两者只能接一个、禁止双接（防双重叠加，
//   同寒潮差额口径）。数值推导见 Docs/SeasonSystem.md。
// - ALDSpawnDirector：感染者同屏上限按画质档写死（均衡白天 12/
//   夜 20），野生动物上限均衡 6。本组件只给倍率口不改导演：
//   GetWildlifeSpawnMultiplier() 为动物上限倍率（集成方乘上限
//   后钳到 [2,8]，8 为极致档上限不超预算）；
//   GetInfectedSpawnMultiplier() 为感染者补员速率倍率（集成方
//   缩放补员节奏，禁止拿它抬高同屏上限超画质档预算——手机
//   架构下季节只改压力节奏、不改同屏实体预算）。
//
// 季节更替表现（默认档打开就能看出来）：换季后第一个游戏日内
// 雾色/光照倾向/温度基线/刷怪倍率从旧季向新季平滑过渡
// （TransitionDurationDays，查询口返回插值后数值，集成方零
// 额外平滑）；更替在午夜发生时 Toast/电台日志延到黎明再发
// （夜里不刷屏，状态本身午夜即切换）。每季最后一天白天发一句
// 「明日入冬」式预告 Toast。HUD 小字查询口 GetStatusHintText()
// 恒有文本（季节常驻），建议拼到既有天数行而非新增常驻行
// （主界面清爽口径，见文档）。
//
// 手机架构：无 Tick。10s 心跳只读昼夜两字段（零射线零扫描，
// 昼夜发现失败 30s 节流重试）；全部查询读缓存/做常数次插值，
// HUD/视觉每帧读也零成本。无粒子/材质/光源新增；雾色混合比
// 已按画质档/热降级静默缩放（流畅 x0.6、极致 x1.15 钳 1，
// 热步 1/2/3 再乘 0.85/0.7/0.55，与寒潮/酸雨视觉同口径），
// 不弹窗。默认均衡档（1920x864~2218x1024 动态、60 帧不烫）
// 新增负载可忽略；战斗按钮/HUD 布局本组件不碰。
//
// 存档：不进存档、不升存档版本（季节由 DayCount 纯推导）。
// 读档天数回退时静默同步季节不发 Toast；天数跳变跨季只报
// 落点一季、不逐季连报。
//
// 集成（2027-01-01 集成批已接通）：主角挂载 + HUD 天数行
// 短标/Toast/电台日志 + WeatherVisuals 季节底色 + 太阳光
// 色温（昼夜白天写/血月黎明恢复季节色）+ 体温中性点平移
// （只接中性点一条）+ 刷怪倍率 + 冬季寒潮更频，落点见
// Docs/SeasonSystem.md。
// ⚠️ 未编译验证（本机无 UE 环境），数值待真机手玩回校。
// ============================================================================

// 季节（顺序即循环顺序：春->夏->秋->冬->春；数值勿改，
// 推导公式按此序取模，存档不存本枚举但蓝图/日志可能引用）
UENUM(BlueprintType)
enum class ELDSeason : uint8
{
	Spring UMETA(DisplayName = "春季"),
	Summer UMETA(DisplayName = "夏季"),
	Autumn UMETA(DisplayName = "秋季"),
	Winter UMETA(DisplayName = "冬季")
};

// 单季参数表（四季各一份 EditAnywhere，默认值在构造里按
// Docs/SeasonSystem.md 数值表写入；查询口返回的是换季过渡
// 插值后的 FLDSeasonProfile，集成方一般只读各分量查询口）
USTRUCT(BlueprintType)
struct LASTDAWN_API FLDSeasonProfile
{
	GENERATED_BODY()

	// 季节雾色（底色，灰黄低饱和基调上偏色，不做鲜艳网游色；
	// 与事件雾色区分：寒潮冷灰蓝更深、酸雨黄绿灰、血月暗红）
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Season")
	FLinearColor FogColor = FLinearColor(0.48f, 0.40f, 0.30f, 1.f);
	// 雾色混合比（满季时天气目标色向季节雾色混的比例；
	// GetSeasonFogBlend01 在此基础上乘画质档/热缩放）
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Season",
		meta = (ClampMin = "0.0", ClampMax = "1.0"))
	float FogBlend01 = 0.35f;
	// 晴天基线雾密度倍率（只缩放捕获的关卡基线密度，
	// 恶劣天气绝对值与寒潮/酸雨密度地板不乘它）
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Season",
		meta = (ClampMin = "0.1"))
	float FogDensityScale = 1.f;
	// 太阳光色温倾向（白天光色向它混合的目标色；血月夜由
	// 血月管理器覆盖，黎明恢复到本色而非纯白）
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Season")
	FLinearColor SunTintColor = FLinearColor(1.f, 0.88f, 0.72f, 1.f);
	// 光色混合比（0=纯白光，1=全季节色；不随画质档缩放，
	// 改光色零渲染成本）
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Season",
		meta = (ClampMin = "0.0", ClampMax = "1.0"))
	float SunTintBlend01 = 0.35f;
	// 体温中性点偏移（点，推荐接法）：生存组件白天回升目标
	// 与散热下限 = NeutralBodyTemperature + 本值。冬 -12 使
	// 白天平衡点降到 38、整夜无火黎明约 21.5 逼近失温阈值
	// 20（逼生火不逼死）；夏 +6 平衡点 56、距过热 85 尚远
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Season")
	float NeutralTemperatureOffset = 0.f;
	// 环境温度速率偏移（点/秒，备选接法，与中性点偏移二选一
	// 禁止双接）：集成方在体温结算里每秒直接加本值*DeltaTime
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Season")
	float AmbientTemperatureOffsetPerSec = 0.f;
	// 野生动物上限倍率（集成方乘 GetWildlifeCap 后钳 [2,8]）：
	// 春 1.3 繁殖季猎物多、冬 0.55 猎物稀少囤粮压力
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Season",
		meta = (ClampMin = "0.0"))
	float WildlifeSpawnMultiplier = 1.f;
	// 感染者补员速率倍率（只缩放补员节奏、不抬同屏上限）：
	// 夏 1.15 酷热躁动补员快、冬 0.8 迟缓补员慢
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Season",
		meta = (ClampMin = "0.0"))
	float InfectedSpawnMultiplier = 1.f;
};

// 季节更替（旧季 -> 新季 + 生效 DayCount）：HUD/视觉/音效
// 集成订阅；午夜更替延到黎明广播（状态午夜已切换，见类注释），
// 读档天数回退静默同步不广播本委托。
DECLARE_DYNAMIC_MULTICAST_DELEGATE_ThreeParams(FOnLDSeasonChanged,
	ELDSeason, OldSeason, ELDSeason, NewSeason, int32, DayCount);
// Toast 文案（换季一句 + 每季最后一天预告一句，Normal 不弹窗）：
// 集成层转既有 ULDToastWidget::ShowToast，本组件不拼 UI 风格。
DECLARE_DYNAMIC_MULTICAST_DELEGATE_OneParam(FOnLDSeasonMessage, FText, Message);
// 电台日志行（仅换季时发，仿无线电求救 OnRadioLogEntry 口径）：
// 集成层转 ULDRadioLogWidget::AppendLogEntry，未接时无副作用。
DECLARE_DYNAMIC_MULTICAST_DELEGATE_OneParam(FOnLDSeasonRadioLog, FText, LogLine);

UCLASS(ClassGroup = (LastDawn), meta = (BlueprintSpawnableComponent))
class LASTDAWN_API ULDSeasonComponent : public UActorComponent
{
	GENERATED_BODY()
public:
	ULDSeasonComponent();
	virtual void BeginPlay() override;
	virtual void EndPlay(const EEndPlayReason::Type EndPlayReason) override;

	// ---- 推导参数（蓝图可调，改后季节按新参数重新推导）----
	// 每季游戏日数：7 = 一周一季、28 天一年（游戏日 1200s，
	// 一年约 9.3 小时游玩）；与血月 7 天周期咬合（见类注释）
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Season",
		meta = (ClampMin = "1"))
	int32 DaysPerSeason = 7;
	// 开局季节（DayCount=1 所属季）：秋季理由见类注释
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Season")
	ELDSeason StartingSeason = ELDSeason::Autumn;
	// 换季过渡时长（游戏日）：新季头本时长内各参数从旧季
	// 线性插值到新季（雾色/光色/温度/倍率共用同一进度，
	// 不跳变）；0 = 午夜瞬间切换
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Season",
		meta = (ClampMin = "0.0"))
	float TransitionDurationDays = 1.f;

	// ---- 四季参数表（默认值见构造与 Docs/SeasonSystem.md）----
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Season|Profile")
	FLDSeasonProfile SpringProfile;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Season|Profile")
	FLDSeasonProfile SummerProfile;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Season|Profile")
	FLDSeasonProfile AutumnProfile;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Season|Profile")
	FLDSeasonProfile WinterProfile;

	UPROPERTY(BlueprintAssignable, Category = "Season")
	FOnLDSeasonChanged OnSeasonChanged;
	UPROPERTY(BlueprintAssignable, Category = "Season")
	FOnLDSeasonMessage OnSeasonMessage;
	UPROPERTY(BlueprintAssignable, Category = "Season")
	FOnLDSeasonRadioLog OnSeasonRadioLog;

	// ---- 纯推导（无状态，集成方/调试可直接算任意天）----
	// 任意 DayCount 所属季节（DayCount<=0 按第 1 天算）
	UFUNCTION(BlueprintPure, Category = "Season")
	ELDSeason GetSeasonForDay(int32 DayCount) const;
	// 任意 DayCount 是当季第几天（1..DaysPerSeason）
	UFUNCTION(BlueprintPure, Category = "Season")
	int32 GetDayInSeasonForDay(int32 DayCount) const;
	// 某季原始参数表（未做换季过渡插值）
	UFUNCTION(BlueprintPure, Category = "Season")
	FLDSeasonProfile GetProfileForSeason(ELDSeason Season) const;
	// 季节中文名（春季/夏季/秋季/冬季）
	UFUNCTION(BlueprintPure, Category = "Season")
	static FText GetSeasonDisplayName(ELDSeason Season);
	// 下一季（春->夏->秋->冬->春）
	UFUNCTION(BlueprintPure, Category = "Season")
	static ELDSeason GetNextSeason(ELDSeason Season);

	// ---- 当前状态查询（读缓存，HUD/视觉每帧读也零成本）----
	// 当前季节（心跳缓存；无昼夜系统时按 DayCount=1 兜底）
	UFUNCTION(BlueprintPure, Category = "Season")
	ELDSeason GetCurrentSeason() const { return CurrentSeason; }
	// 最近一次心跳读到的 DayCount（无昼夜时为 1）
	UFUNCTION(BlueprintPure, Category = "Season")
	int32 GetCurrentDayCount() const { return CachedDayCount; }
	// 当季第几天（1..DaysPerSeason）/ 本季还剩几天
	// （最后一天返回 0，明日换季）
	UFUNCTION(BlueprintPure, Category = "Season")
	int32 GetDayInSeason() const;
	UFUNCTION(BlueprintPure, Category = "Season")
	int32 GetDaysRemainingInSeason() const;
	// 换季过渡进度 0~1（1=已完全进入当前季；换季头
	// TransitionDurationDays 内由 0 线性升到 1）
	UFUNCTION(BlueprintPure, Category = "Season")
	float GetTransitionProgress01() const;
	// 当前生效参数表（换季过渡插值后；FogBlend01 为原始值，
	// 视觉侧请用 GetSeasonFogBlend01 的已缩放值）
	UFUNCTION(BlueprintPure, Category = "Season")
	FLDSeasonProfile GetCurrentSeasonProfile() const;

	// ---- 视觉底色查询（WeatherVisuals/光照集成读）----
	// 季节雾色（过渡插值后）
	UFUNCTION(BlueprintPure, Category = "Season|Visual")
	FLinearColor GetSeasonFogColor() const;
	// 雾色混合比：已乘画质档/热降级静默缩放（同寒潮
	// GetVisualTint01 口径），视觉侧直接用、不要再缩放一遍
	UFUNCTION(BlueprintPure, Category = "Season|Visual")
	float GetSeasonFogBlend01() const;
	// 晴天基线雾密度倍率（过渡插值后；只乘基线密度）
	UFUNCTION(BlueprintPure, Category = "Season|Visual")
	float GetSeasonFogDensityScale() const;
	// 太阳光色温倾向色 + 混合比（过渡插值后；血月夜覆盖）
	UFUNCTION(BlueprintPure, Category = "Season|Visual")
	FLinearColor GetSeasonSunTintColor() const;
	UFUNCTION(BlueprintPure, Category = "Season|Visual")
	float GetSeasonSunTintBlend01() const;

	// ---- 体温基线查询（二选一，禁止双接，见类注释）----
	// 推荐：中性点偏移（点），生存组件回升目标/散热下限平移
	UFUNCTION(BlueprintPure, Category = "Season|Temperature")
	float GetSeasonNeutralTemperatureOffset() const;
	// 备选：环境温度速率偏移（点/秒），体温结算每秒直接加
	UFUNCTION(BlueprintPure, Category = "Season|Temperature")
	float GetAmbientTemperatureOffsetPerSec() const;

	// ---- 刷怪倍率查询（只给倍率，不改刷怪导演）----
	// 野生动物上限倍率（乘上限后钳 [2,8]，见类注释）
	UFUNCTION(BlueprintPure, Category = "Season|Spawn")
	float GetWildlifeSpawnMultiplier() const;
	// 感染者补员速率倍率（只缩放补员节奏，不抬同屏上限）
	UFUNCTION(BlueprintPure, Category = "Season|Spawn")
	float GetInfectedSpawnMultiplier() const;

	// ---- HUD 查询 ----
	// HUD 小字整句（恒有文本，如「秋季 · 第 3/7 天 · 4 天后入冬」
	// 「冬季 · 第 2/7 天 · 夜里生火保暖」）；建议拼到既有天数行
	UFUNCTION(BlueprintPure, Category = "Season")
	FText GetStatusHintText() const;
	// 紧凑短标（如「秋 3/7」），天数行空间紧时用
	UFUNCTION(BlueprintPure, Category = "Season")
	FText GetSeasonShortText() const;

	// ---- 集成入口 ----
	// 立即重读昼夜并同步季节（读档恢复天数后集成方可调，
	// 不等心跳；bAnnounceIfChanged=true 且季节变化时照常
	// 广播更替委托/Toast/电台日志，false 静默同步）
	UFUNCTION(BlueprintCallable, Category = "Season")
	void RefreshSeason(bool bAnnounceIfChanged);

private:
	// 10s 心跳：读昼夜判更替/预告/延后广播（见类注释）
	void Step();
	// 按 DayCount/TimeOfDay 同步缓存并处理更替广播口径：
	// 首次同步静默、天数回退静默、午夜更替延到黎明、
	// 跳变跨季只报落点（bAllowAnnounce=false 全程静默）
	void SyncFromDayNight(int32 DayCount, float TimeOfDay,
		bool bAllowAnnounce);
	// 广播一次换季（委托 + Toast + 电台日志）
	void AnnounceSeasonChange(ELDSeason OldSeason, ELDSeason NewSeason,
		int32 DayCount);
	// 每季最后一天白天的预告 Toast（一天至多一次）
	void MaybeSendLastDayWarning(int32 DayCount);
	ALDDayNightCycle* ResolveDayNight();
	// 两季参数表按 Alpha 线性插值（颜色/数值共用）
	static FLDSeasonProfile LerpProfile(const FLDSeasonProfile& A,
		const FLDSeasonProfile& B, float Alpha);
	static FText SeasonChangeToast(ELDSeason NewSeason);
	static FText SeasonChangeRadioLog(ELDSeason NewSeason);
	static FText LastDayWarningToast(ELDSeason NextSeason);

	ELDSeason CurrentSeason = ELDSeason::Autumn;
	int32 CachedDayCount = 1;
	float CachedTimeOfDay = 9.5f; // 与昼夜开局时刻一致的兜底
	bool bInitialized = false;
	// 午夜更替延到黎明的待广播（夜里不刷屏）
	bool bHasPendingAnnouncement = false;
	ELDSeason PendingOldSeason = ELDSeason::Autumn;
	ELDSeason PendingNewSeason = ELDSeason::Winter;
	int32 PendingDayCount = 0;
	// 已发过最后一天预告的 DayCount（防心跳重复发）
	int32 LastWarningDay = 0;
	float EnvLookupCooldown = 0.f;

	TWeakObjectPtr<ALDDayNightCycle> CachedDayNight;
	FTimerHandle StepTimer;

	static constexpr float HeartbeatIntervalSeconds = 10.f;
};

#pragma once
#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "TimerManager.h"
#include "LDBloodMoonManager.generated.h"

class ALDDayNightCycle;
class ALDBloodMoonManager;
class ALDWeatherVisuals;
class ADirectionalLight;
class ASkyLight;

// 血月存档（纯数据，无 UObject 引用，与 FLDRainCollectorSaveData
// 等 World 系统同口径）。已接入存档 v22（FLDWorldSaveData 的
// BloodMoonData 字段，存档调 ExportState 收集、读档 ImportState
// 后 EvaluateNow 同步边沿，旧档 <v22 跳过恢复），见
// Docs/BloodMoon.md「存档」节。
// 为什么需要存：血月是否进行中可由天数+时刻推导（见类注释），
// 但「哪一轮已预警/已结算存活」推导不出来——不存的话，血月夜
// 中途存档、熬到黎明领了奖励、再读回中途存档熬一次，会重复
// 发奖；预警同理会重复弹。三个天数字段就是防重复的幂等锚点。
USTRUCT(BlueprintType)
struct LASTDAWN_API FLDBloodMoonSaveData
{
	GENERATED_BODY()

	// 最近一轮已广播预警的血月天数（0 = 从未预警）
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "BloodMoon|Save")
	int32 LastWarnedBloodMoonDay = 0;
	// 最近一轮已结算存活（已广播 OnBloodMoonSurvived）的血月天数
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "BloodMoon|Save")
	int32 LastSurvivedBloodMoonDay = 0;
	// 累计熬过血月轮数（成就/统计用，与 LastSurvived 互为校验）
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "BloodMoon|Save")
	int32 TotalBloodMoonsSurvived = 0;
};

// 血月事件委托（集成层订阅，本类不直接碰材质/HUD/刷怪导演）：
// - OnBloodMoonWarning：血月前一天入夜广播，HUD 订阅转 Toast。
// - OnBloodMoonStarted：血月夜开始（或读档落入血月夜中途时补发
//   一次，让视觉/刷怪层同步到进行中状态）。雾色/环境光染红已由
//   本类自驱（见类注释「视觉」），不需视觉层订阅；刷怪层订阅后
//   按 GetCapBonus() 调
//   ALDSpawnDirector::TriggerSurge(ExtraCap, DurationSeconds)
//   抬同屏上限，或在自有调度里乘 GetSpawnRateMultiplier()。
// - OnBloodMoonEnded：血月夜结束（黎明），无论玩家死活都广播；
//   雾色/环境光由本类在黎明渐变中恢复基线，订阅方只做自有表现。
// - OnBloodMoonSurvived：黎明结算且当夜玩家未死时广播（参数为
//   血月天数），奖励发放由集成层监听本委托完成，本类不发奖。
//   当夜死过（集成层调 NotifyPlayerDiedDuringBloodMoon）则只
//   广播 Ended、不广播 Survived。
DECLARE_DYNAMIC_MULTICAST_DELEGATE_TwoParams(FOnLDBloodMoonWarning,
	ALDBloodMoonManager*, Manager, int32, BloodMoonDay);
DECLARE_DYNAMIC_MULTICAST_DELEGATE_TwoParams(FOnLDBloodMoonStarted,
	ALDBloodMoonManager*, Manager, int32, BloodMoonDay);
DECLARE_DYNAMIC_MULTICAST_DELEGATE_TwoParams(FOnLDBloodMoonEnded,
	ALDBloodMoonManager*, Manager, int32, BloodMoonDay);
DECLARE_DYNAMIC_MULTICAST_DELEGATE_TwoParams(FOnLDBloodMoonSurvived,
	ALDBloodMoonManager*, Manager, int32, BloodMoonDay);

// ============================================================================
// 血月尸潮（每 7 天一次的周期性高压夜，末世生存对标玩法，只借
// 玩法不抄素材）
// - 周期：第 7/14/21… 天的夜晚为血月夜。夜晚窗口与昼夜系统
//   同口径：ALDDayNightCycle::DuskHour（19:00）入夜、DawnHour
//   （6:00）黎明，DayCount 在午夜递增——所以第 D 天的血月夜
//   横跨「DayCount==D 的傍晚」到「DayCount==D+1 的凌晨」，
//   判定必须两段都算（见 IsInBloodMoonWindow），只看
//   DayCount%7==0 会在午夜后误判血月结束。
// - 天数来源：优先读关卡里的 ALDDayNightCycle（DayCount /
//   TimeOfDay / IsNight()，BeginPlay 自动查找，与
//   ALDSpawnDirector 找昼夜同口径；也可编辑器里手动指定
//   DayNight）。昼夜系统没有入夜/黎明委托可订阅（已核实
//   LDDayNightCycle.h 无 DECLARE 委托），故本类用 2s 低频
//   定时器轮询边沿——不开 Tick，手机架构口径同刷怪导演的
//   分级调度。没有昼夜 Actor 的测试关卡可用
//   SetDayTimeProvider 注入天数/时刻来源（C++ 委托，见下）。
// - 强度随轮次成长但有硬上限（手机性能红线）：刷怪倍率、精英
//   概率逐轮小幅上涨并封顶；同屏上限只暴露「建议额外名额」
//   GetCapBonus()，实际抬多少由集成层结合画质档/热状态决定
//   （均衡档夜晚上限 20 见 LDSpawnDirector，热降级静默、不
//   弹窗，本类不感知温度也不改画质设置）。
// - 本类做判定、广播与血月视觉驱动：不刷怪（对象池/上限归
//   SpawnDirector 与 NightRaidManager；精英选种在刷怪方掷骰读
//   GetEliteChance01，精英本体归 ALDInfectedCharacter）、不发奖
//   （集成层听 OnBloodMoonSurvived）、不碰存档文件（只提供
//   Export/Import 结构体）。关卡里摆一个即可；误摆两个会各自
//   广播并重复写视觉（同值写入无副作用），集成层只摆一个。
// - 视觉（2027-01-01 接通，此前只有委托无人听）：2s 边沿节拍
//   里按 GetBloodMoonVisualIntensity01 自驱两处，只改颜色参数、
//   不加光源/粒子/材质，流畅档与热降级零新增负载：
//   ①雾色经 ALDWeatherVisuals::SetBloodMoonFogTint01 写入——
//   WeatherVisuals 仍是雾唯一写入方，密度/不透明度/起始距离
//   恒归天气，血月只混雾颜色（权威划分见其头文件）；
//   ②环境光颜色：DayNight 的 Sun（夜里即月光）/Sky 两盏灯的
//   LightColor 向暗红混合——昼夜系统 Tick 只写光强与太阳角度、
//   从不写颜色，故不打架；基线色在首次染红前捕获、强度回 0
//   精确恢复，EndPlay 兜底恢复。关卡无月亮 Actor/月面材质，
//   「月亮染红」以月光（DirectionalLight）颜色 + 雾色呈现，
//   不假装有月面贴图可换。WeatherVisuals/灯找不到时静默跳过
//   该路、下一拍重试发现（流式/后生成也能接上）。
// ============================================================================
UCLASS()
class LASTDAWN_API ALDBloodMoonManager : public AActor
{
	GENERATED_BODY()
public:
	ALDBloodMoonManager();
	virtual void BeginPlay() override;
	virtual void EndPlay(const EEndPlayReason::Type EndPlayReason) override;

	// 可选：不填则 BeginPlay 时自动找关卡里的昼夜系统
	UPROPERTY(EditAnywhere, Category = "BloodMoon") ALDDayNightCycle* DayNight = nullptr;

	// 血月周期（天）：第 CycleDays、2*CycleDays… 天夜晚
	UPROPERTY(EditAnywhere, Category = "BloodMoon", meta = (ClampMin = "1"))
	int32 CycleDays = 7;
	// 提前预警天数：血月前 WarningLeadDays 天入夜时广播预警。
	// 默认 1 = 前一天黄昏，给玩家一整天备战/修墙
	UPROPERTY(EditAnywhere, Category = "BloodMoon", meta = (ClampMin = "0"))
	int32 WarningLeadDays = 1;
	// 边沿检查间隔（秒）：2s 足够（入夜/黎明边沿误差 ≤2s，
	// 视觉渐变另走 GetBloodMoonVisualIntensity01 按需计算）
	UPROPERTY(EditAnywhere, Category = "BloodMoon", meta = (ClampMin = "0.1"))
	float CheckIntervalSeconds = 2.f;

	// —— 强度数值（骨架值，待真机手玩调；全部有封顶保帧率）——
	// 第一轮血月刷怪倍率（供 SpawnDirector/NightRaid 集成层乘
	// 刷怪频率或波次预算；本类不直接刷怪）
	UPROPERTY(EditAnywhere, Category = "BloodMoon|Intensity", meta = (ClampMin = "1.0"))
	float BaseSpawnRateMultiplier = 2.f;
	// 每多一轮血月，刷怪倍率增加量
	UPROPERTY(EditAnywhere, Category = "BloodMoon|Intensity", meta = (ClampMin = "0.0"))
	float SpawnRateMultiplierPerCycle = 0.15f;
	// 刷怪倍率硬上限（再往后靠精英概率与波次构成加压，不无限堆量）
	UPROPERTY(EditAnywhere, Category = "BloodMoon|Intensity", meta = (ClampMin = "1.0"))
	float MaxSpawnRateMultiplier = 3.f;
	// 血月夜建议额外同屏名额（集成层调 TriggerSurge 时参考；
	// 均衡档夜晚上限 20，默认 +6 到 26 仅血月夜、且集成层应
	// 按画质档缩放：流畅档建议减半，热降级时可不抬）
	UPROPERTY(EditAnywhere, Category = "BloodMoon|Intensity", meta = (ClampMin = "0"))
	int32 CapBonus = 6;
	// 非血月夜精英概率：0 = 精英只在血月夜新刷出的感染者里出
	// （2027-01-01 定版口径；刷怪方掷骰前仍须先判
	// IsBloodMoonActive，不靠本值兜底，见 LDSpawnDirector）
	UPROPERTY(EditAnywhere, Category = "BloodMoon|Intensity",
		meta = (ClampMin = "0.0", ClampMax = "1.0"))
	float BaseEliteChance01 = 0.f;
	// 第一轮血月夜精英概率（新刷出感染者 25% 为精英，逐轮
	// +2% 封顶 35%，见下两项；精英倍率归 ALDInfectedCharacter）
	UPROPERTY(EditAnywhere, Category = "BloodMoon|Intensity",
		meta = (ClampMin = "0.0", ClampMax = "1.0"))
	float BloodMoonEliteChance01 = 0.25f;
	// 每多一轮血月，精英概率增加量
	UPROPERTY(EditAnywhere, Category = "BloodMoon|Intensity", meta = (ClampMin = "0.0"))
	float EliteChancePerCycle01 = 0.02f;
	// 血月精英概率硬上限
	UPROPERTY(EditAnywhere, Category = "BloodMoon|Intensity",
		meta = (ClampMin = "0.0", ClampMax = "1.0"))
	float MaxEliteChance01 = 0.35f;

	UPROPERTY(BlueprintAssignable, Category = "BloodMoon") FOnLDBloodMoonWarning OnBloodMoonWarning;
	UPROPERTY(BlueprintAssignable, Category = "BloodMoon") FOnLDBloodMoonStarted OnBloodMoonStarted;
	UPROPERTY(BlueprintAssignable, Category = "BloodMoon") FOnLDBloodMoonEnded OnBloodMoonEnded;
	UPROPERTY(BlueprintAssignable, Category = "BloodMoon") FOnLDBloodMoonSurvived OnBloodMoonSurvived;

	// —— 状态查询（全部按当前天数/时刻现算，不依赖轮询缓存）——
	// 当前是否血月夜进行中
	UFUNCTION(BlueprintPure, Category = "BloodMoon") bool IsBloodMoonActive() const;
	// 某天是否为血月日（其夜晚为血月夜）
	UFUNCTION(BlueprintPure, Category = "BloodMoon") bool IsBloodMoonDay(int32 Day) const;
	// 进行中的血月天数（非血月夜返回 0）
	UFUNCTION(BlueprintPure, Category = "BloodMoon") int32 GetCurrentBloodMoonDay() const;
	// 下一轮血月天数（血月夜进行中返回本轮天数）
	UFUNCTION(BlueprintPure, Category = "BloodMoon") int32 GetNextBloodMoonDay() const;
	// 距下一轮血月还有几天（血月日当天白天返回 0，血月夜中返回 0）
	UFUNCTION(BlueprintPure, Category = "BloodMoon") int32 GetDaysUntilNextBloodMoon() const;
	// 当前轮次序号（第 7 天=1、第 14 天=2…；非血月夜按下一轮计）
	UFUNCTION(BlueprintPure, Category = "BloodMoon") int32 GetCurrentCycleIndex() const;
	// 累计已熬过轮数（存档字段的只读视图，成就/HUD 用）
	UFUNCTION(BlueprintPure, Category = "BloodMoon") int32 GetTotalBloodMoonsSurvived() const
	{
		return SaveData.TotalBloodMoonsSurvived;
	}

	// —— 强度接口（非血月夜返回基准值，集成层可无条件读）——
	UFUNCTION(BlueprintPure, Category = "BloodMoon|Intensity") float GetSpawnRateMultiplier() const;
	UFUNCTION(BlueprintPure, Category = "BloodMoon|Intensity") int32 GetCapBonus() const;
	UFUNCTION(BlueprintPure, Category = "BloodMoon|Intensity") float GetEliteChance01() const;
	// 血月视觉强度 0~1（雾色/环境光染红的插值权重）：入夜后
	// VisualRampHours 内渐入、黎明前同样时长渐出，非血月夜恒
	// 0。按需现算，本类 2s 节拍自驱写入（见类注释「视觉」）
	UFUNCTION(BlueprintPure, Category = "BloodMoon|Intensity") float GetBloodMoonVisualIntensity01() const;
	UPROPERTY(EditAnywhere, Category = "BloodMoon|Intensity", meta = (ClampMin = "0.0"))
	float VisualRampHours = 0.5f;
	// 满强度时月光（Sun）目标颜色：暗红、量级与关卡惨白阳光
	// 基线（约 0.90/0.84/0.75 线性）同级，只换色相不增亮——
	// 夜里光强仍由昼夜系统压到 0.05，染红不等于变亮
	UPROPERTY(EditAnywhere, Category = "BloodMoon|Visual")
	FLinearColor BloodMoonMoonlightColor = FLinearColor(0.85f, 0.20f, 0.15f, 1.f);
	// 满强度时环境光（Sky）目标颜色：量级对齐关卡灰蒙基线
	// （约 0.45/0.47/0.43 线性）的暗红版
	UPROPERTY(EditAnywhere, Category = "BloodMoon|Visual")
	FLinearColor BloodMoonAmbientColor = FLinearColor(0.42f, 0.12f, 0.09f, 1.f);

	// 预警文案（HUD Toast 直接用；含血月天数，如「血月将至：
	// 第 7 天夜晚尸潮来袭，提前加固营地」）
	UFUNCTION(BlueprintPure, Category = "BloodMoon") FText GetWarningMessageText() const;

	// 集成层在玩家死亡时调用（绑生存组件 OnDeath）：当夜死过
	// 则黎明只广播 Ended、不结算存活奖励。非血月夜调用无副作用
	UFUNCTION(BlueprintCallable, Category = "BloodMoon") void NotifyPlayerDiedDuringBloodMoon();

	// 立即按当前天数/时刻重新评估边沿（读档 ImportState 后、
	// 调试跳时后由集成层调；平时靠 2s 定时器，不必手动调）
	UFUNCTION(BlueprintCallable, Category = "BloodMoon") void EvaluateNow();

	// 注入天数/时刻来源（无昼夜 Actor 的测试关卡/自动化用）：
	// Provider 返回当前 DayCount 与 TimeOfDay（0~24）。注入后
	// 优先于 DayNight；传空 TFunction 恢复读昼夜系统。
	// 集成点：正常关卡不调本函数，摆 ALDDayNightCycle 即可。
	void SetDayTimeProvider(TFunction<void(int32& OutDay, float& OutTimeOfDay)> InProvider);

	// —— 存档（结构口径见 FLDBloodMoonSaveData 注释）——
	FLDBloodMoonSaveData ExportState() const { return SaveData; }
	// 读档恢复：只回填幂等锚点，不广播任何事件；恢复后集成层
	// 调 EvaluateNow()，若落点在血月夜中途会补发 Started 让
	// 视觉/刷怪层同步（已结算过的轮次不会重复结算）
	void ImportState(const FLDBloodMoonSaveData& Data);

private:
	// 当前天数/时刻（Provider 优先，其次 DayNight；都没有时
	// 返回 false，本拍不评估、不误触发）
	bool ResolveDayTime(int32& OutDay, float& OutTimeOfDay) const;
	// 给定天数/时刻是否落在某轮血月夜窗口内，是则 OutBloodMoonDay
	// 为该轮血月天数（窗口跨午夜，见类注释两段判定）
	bool IsInBloodMoonWindow(int32 Day, float TimeOfDay, int32& OutBloodMoonDay) const;
	// 预警窗口：血月前 WarningLeadDays 天的入夜后（当夜整夜都
	// 算窗口，读档落入该夜也会补发一次预警；靠 LastWarned 锚点
	// 防重复）。返回应预警的血月天数，0 = 不在预警窗口
	int32 ResolveWarningBloodMoonDay(int32 Day, float TimeOfDay) const;

	void CheckEdges();
	// 血月视觉驱动（CheckEdges 2s 节拍调；渐变段另起 0.25s
	// 定时器平滑，满强度/白天停表，无常驻 Tick）：雾色经
	// WeatherVisuals 接口、环境光颜色直写 Sun/Sky。显示强度
	// 向目标强度指数趋近，避免 2s 步进跳变
	void ApplyBloodMoonVisuals();
	// 恢复环境光基线色 + 雾色强度清零（EndPlay 兜底；正常黎明
	// 由强度渐变到 0 精确恢复，不走这里）
	void RestoreVisualBaselines();
	// Sun 恢复目标色（2027-01-01 四季集成批）：主角四季
	// 组件在场时返回当前季节色（白色向倾向色混混合比，
	// 与昼夜系统白天写光色同公式），使血月黎明渐变回 0
	// 落到当季色而非纯白/捕获时旧季色（血月夜正是换季
	// 前夜、午夜已换季）；无组件回退捕获基线色。SkyLight
	// 不走本口（昼夜不染 Sky，恢复仍用捕获基线）。
	FLinearColor ResolveSunRestoreColor() const;

	FTimerHandle CheckTimer;
	// 视觉目标缓存（弱指针：流式卸载/销毁自动失效，失效且仍需
	// 染红时下一拍重新发现）
	TWeakObjectPtr<ALDWeatherVisuals> WeatherVisuals;
	TWeakObjectPtr<ADirectionalLight> MoonLight;
	TWeakObjectPtr<ASkyLight> AmbientLight;
	// 环境光基线色（各自首次染红前捕获、捕获后不再重捕，防把
	// 已染红的颜色当基线存下来回不去；两盏灯分开记，晚发现的
	// 那盏也能在它第一次被染前捕获真基线）
	FLinearColor MoonLightBaselineColor = FLinearColor::White;
	FLinearColor AmbientLightBaselineColor = FLinearColor::White;
	bool bMoonBaselineCaptured = false;
	bool bAmbientBaselineCaptured = false;
	// 当前显示强度（向 GetBloodMoonVisualIntensity01 目标
	// 指数趋近的平滑值，实际写入雾/灯光的就是它）
	float DisplayedVisualIntensity = 0.f;
	double LastVisualApplyTime = -1.0;
	// 渐变段平滑定时器（仅显示强度未追上目标时运行）
	FTimerHandle VisualTimer;
	TFunction<void(int32&, float&)> DayTimeProvider;

	FLDBloodMoonSaveData SaveData;
	// 上一拍观察到的进行中血月天数（0 = 非血月夜）：边沿判定
	// 锚点。初始 -1 = 尚未评估，首拍只同步状态（落血月夜中途
	// 补发 Started、落白天不补发 Ended/Survived，防读档误报）
	int32 LastObservedBloodMoonDay = -1;
	// 当夜玩家是否死过（每轮血月 Started 时清零）
	bool bPlayerDiedThisBloodMoon = false;
};

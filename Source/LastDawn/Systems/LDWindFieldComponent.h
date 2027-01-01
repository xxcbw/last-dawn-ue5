#pragma once
#include "CoreMinimal.h"
#include "Components/ActorComponent.h"
#include "TimerManager.h"
#include "LDWindFieldComponent.generated.h"

class ALDWindTurbine;
class ULDColdSnapComponent;
class ULDSeasonComponent;

// ============================================================================
// 风场倍率（清上批待办：给风力发电机注入 ExternalWindMultiplier）
//
// 背景：ALDWindTurbine 只按天气查表出力（晴 60W/雾 75W/雨·沙尘暴
// 110W，昼夜不打折），并预留 SetExternalWindMultiplier（钳 0~2）
// 作为高度/季节/地形风场修正的注入点，风机本类不自行编造风场
// 模型。本组件就是那个注入方：挂主角（集成方挂，本组件不自挂
// 载），5 秒一拍（0.2Hz）扫描全图风机，逐台算倍率注入。
//
// 倍率公式（乘积后钳 0.5~1.6，风机侧再钳 0~2 兜底）：
//   倍率 = 季节因子 × 高度因子 × 寒潮因子
// - 季节因子：春 1.10 / 夏 0.90 / 秋 1.00 / 冬 1.20（冬季风大、
//   夏季闷热无风，与太阳能的季节曲线互补：冬天太阳能弱但风机
//   强）。读同体 ULDSeasonComponent::GetCurrentSeason()（季节
//   组件挂主角，实查 LDPlayerCharacter::Season）；拿不到季节
//   组件时按秋季 1.00，不编造季节。
// - 高度因子：以风机 Actor Z 为准，Z<=0 时 0.95，Z 每 +1000cm
//   +0.10（连续线性，非阶梯），上限 1.30（Z>=3500cm 封顶）。
//   建在高处/瞭望塔旁风大，鼓励选址；关卡预置机 Z=0 得
//   0.95×季节因子。注意 Z 是世界坐标绝对高度：关卡地面若不
//   在 Z=0（如营地台地整体抬高），预置机也会吃到高度加成，
//   关卡摆放时留意（见 Docs/WindField.md）。
// - 寒潮因子：同体 ULDColdSnapComponent 公开口
//   IsColdSnapActive() 为真（寒潮进行中）时 ×1.15，预告期
//   （IsColdSnapApproaching）不加——风还没到。查不到寒潮组件
//   时本因子恒 1，不编造。
// 极值：最低夏·地面 0.90×0.95=0.855；最高冬·高处·寒潮
// 1.20×1.30×1.15=1.794 被钳到 1.6（钳制实际只在这一组合
// 咬合）；下钳 0.5 以现行因子永远够不到，纯作安全地板
// （防日后调参调出负出力）。晴天地面秋 60W×0.95=57W、冬
// 高处寒潮晴天 60W×1.6=96W、雨天封顶 110W×1.6=176W——雨天
// 高倍率会盖过烧油发电机容量 100W，但须冬+高处+寒潮+雨四
// 条件叠满且持续时间短，定位上可接受，数值待真机回校。
//
// 手机架构：无 Tick。5s 定时器一拍做全图风机扫描——风机数量
// 少（营地个位数到十几台量级，造价即上限），TActorIterator
// 全图扫描可接受，不维护注册表（注册表要改风机文件加注册/
// 注销钩子，本线不改现有文件；且扫描天然覆盖关卡预置、自建、
// 读档重生的全部风机，无漏注）。首拍延迟 2.3s 错峰：避开
// BeginPlay 扎堆，也与风机自身 0.2Hz 功率检查拍错开相位
// （同为 5s 周期，注入后风机立即现算推账，不必同拍对齐）。
// 倍率变化 <0.01 不重复注入（本侧先挡，风机侧注入即现算
// 推账，省掉无意义的电力账重分配）；记录的是上次注入值而非
// 上次算出值，缓慢漂移累积过 0.01 仍会注入，不会永久卡住。
// 无粒子/材质/光源新增，默认均衡档常驻负载可忽略；战斗按钮/
// HUD 布局本组件不碰，只给 GetWindFieldSummary() 文案口。
//
// 存档：不进存档、不升存档版本。倍率由季节+风机位置+寒潮状态
// 现算，读档后下一拍（<=5s）自动恢复注入；读档瞬间风机按
// 默认倍率 1 出力一拍，量级可忽略（同风机倍率不存档口径）。
//
// 集成（主线做，本组件不自挂载）：主角构造加一行
// CreateDefaultSubobject<ULDWindFieldComponent>(TEXT("WindField"))
// 即可，无需绑委托；HUD/Toast 可选读 GetWindFieldSummary()。
// 细节见 Docs/WindField.md。
// ⚠️ 未编译验证（本机无 UE 环境），数值均为骨架值待真机手玩调。
// ============================================================================
UCLASS(ClassGroup = (LastDawn), meta = (BlueprintSpawnableComponent))
class LASTDAWN_API ULDWindFieldComponent : public UActorComponent
{
	GENERATED_BODY()
public:
	ULDWindFieldComponent();
	virtual void BeginPlay() override;
	virtual void EndPlay(const EEndPlayReason::Type EndPlayReason) override;

	// ---- 季节因子（蓝图可调，默认值即公式表；冬大夏小）----
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "WindField|Season",
		meta = (ClampMin = "0.0"))
	float SpringFactor = 1.10f;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "WindField|Season",
		meta = (ClampMin = "0.0"))
	float SummerFactor = 0.90f;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "WindField|Season",
		meta = (ClampMin = "0.0"))
	float AutumnFactor = 1.00f;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "WindField|Season",
		meta = (ClampMin = "0.0"))
	float WinterFactor = 1.20f;

	// ---- 高度因子：Ground + max(Z,0)/1000 * Per1000Cm，钳上限 ----
	// 地面（Z<=0）因子：略低于 1，地面风被建筑/地形挡
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "WindField|Height",
		meta = (ClampMin = "0.0"))
	float GroundHeightFactor = 0.95f;
	// 每升高 1000cm 的因子增量（连续线性）
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "WindField|Height",
		meta = (ClampMin = "0.0"))
	float HeightFactorPer1000Cm = 0.10f;
	// 高度因子上限（默认 1.30 在 Z>=3500cm 封顶，防塔上叠塔刷倍率）
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "WindField|Height",
		meta = (ClampMin = "0.0"))
	float MaxHeightFactor = 1.30f;

	// ---- 寒潮因子：进行中才乘，预告期不乘 ----
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "WindField|ColdSnap",
		meta = (ClampMin = "0.0"))
	float ColdSnapFactor = 1.15f;

	// ---- 乘积钳制（风机侧另钳 0~2 兜底）----
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "WindField|Clamp",
		meta = (ClampMin = "0.0"))
	float MinMultiplier = 0.5f;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "WindField|Clamp",
		meta = (ClampMin = "0.0"))
	float MaxMultiplier = 1.6f;

	// ---- 查询口（读缓存，HUD 每帧读也零成本）----
	// 某台风机上次注入的倍率；无记录（未扫到/已拆除/首拍前）
	// 返回 1（与风机默认倍率一致，不编造）
	UFUNCTION(BlueprintPure, Category = "WindField")
	float GetLastMultiplierFor(const ALDWindTurbine* Turbine) const;
	// 一句话中文摘要（当前季节因子/寒潮状态/风机台数），供
	// HUD 小字或 Toast 集成，如「风场：冬季风大（季节×1.20），
	// 寒潮进行中再×1.15，共 3 台风机」；拿不到季节组件时明说
	// 按秋季估算，不假装知道季节。文案暂为中文直写，未接本地化表。
	UFUNCTION(BlueprintPure, Category = "WindField")
	FText GetWindFieldSummary() const;
	// 最近一拍扫到的风机台数（首拍前为 0）
	UFUNCTION(BlueprintPure, Category = "WindField")
	int32 GetTrackedTurbineCount() const { return LastMultipliers.Num(); }

	// ---- 集成入口 ----
	// 立即扫一遍全图风机注入（读档恢复/新建风机后集成方可调，
	// 不等下一拍；不调也无妨，<=5s 自动跟上）
	UFUNCTION(BlueprintCallable, Category = "WindField")
	void RefreshWindFieldNow();

private:
	// 5s 一拍：算季节/寒潮因子，扫描全图风机逐台注入（见类注释）
	void Step();
	// 同体组件惰性缓存（季节/寒潮都挂主角，与本组件同体；
	// 后挂载也能在下一拍接上，同天气预报组件口径）
	void EnsureComponentsCached();
	// 当前季节因子；bOutSeasonKnown 回报是否真读到了季节组件
	// （false = 按秋季兜底，摘要文案据此明说）
	float ComputeSeasonFactor(bool* bOutSeasonKnown) const;
	// 寒潮是否进行中（查不到寒潮组件恒 false）
	bool IsColdSnapActiveNow() const;
	// 单台风机倍率：季节×高度(Z)×寒潮，乘积钳 Min~Max
	float ComputeMultiplierFor(const ALDWindTurbine* Turbine,
		float SeasonFactor, bool bColdSnapActive) const;

	// 上次注入值记录（键只作指针比对、从不解引用；每拍按当拍
	// 扫描结果重建，拆除的风机自动出表，无悬空引用问题）
	TMap<const ALDWindTurbine*, float> LastMultipliers;

	TWeakObjectPtr<ULDSeasonComponent> CachedSeason;
	TWeakObjectPtr<ULDColdSnapComponent> CachedColdSnap;
	FTimerHandle StepTimer;

	static constexpr float StepIntervalSeconds = 5.f;
	// 首拍错峰延迟（避 BeginPlay 扎堆、与风机功率检查拍错相位）
	static constexpr float FirstStepDelaySeconds = 2.3f;
	// 变化小于此值不重复注入（防无意义推账；记录注入值防漂移卡死）
	static constexpr float InjectEpsilon = 0.01f;
};

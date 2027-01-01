#pragma once
#include "CoreMinimal.h"
#include "Components/ActorComponent.h"
#include "TimerManager.h"
#include "Systems/LDSystemSerializable.h"
#include "LDInfectionComponent.generated.h"

class ULDSurvivalComponent;

// ============================================================================
// 感染值系统（对标《明日之后》健康/感染机制，原创数值与文案）
// - 感染值 0~100：被感染者命中、喝浑水、吃生肉、毒雾区累积；自然衰减慢，
//   篝火边休息衰减加快；抗感染药剂/消毒绷带直接降低。
// - 阶段：<30 无症状；30~60 轻度（体力恢复减慢）；60~85 中度（周期掉血）；
//   >85 重度（掉血加快 + 移速惩罚）。惩罚以倍率接口暴露，由生存/移动
//   集成层查询，本组件不直接改 MaxWalkSpeed / StaminaRegenPerSec，
//   避免与装备、热降级等其他倍率互相覆盖（集成时相乘）。
// - 手机架构：无常驻 Tick。仅在感染值 >0 或身处毒雾区时跑一个低频
//   定时器（默认 2s 一拍）结算衰减/毒雾累积/周期掉血；归零且离开
//   毒雾后自动停表，零轮询。篝火加速不查篝火位置，复用 ALDCampfire
//   既有 1Hz ProximityCheck 主动调用 ApplyCampfireRest（与体温
//   ApplyCampfireWarmth 同口径）。全程静默：不弹窗、不播提示音，
//   HUD 只绑委托刷新感染条。
// - 只挂主角（玩家）：感染者/NPC 不挂本组件（它们本身就是感染源）。
// - 未编译验证：本机无 UE5 工具链，代码按 UE5.5 API 编写，
//   首次编译/真机手感（累积/衰减速率）待构建机与真机确认。
// ============================================================================

// 感染阶段。数值顺序即严重程度，勿重排（HUD 按序着色/存档兼容）。
UENUM(BlueprintType)
enum class ELDInfectionStage : uint8
{
	None     UMETA(DisplayName = "无症状"), // < MildThreshold
	Mild     UMETA(DisplayName = "轻度"),   // 体力恢复减慢
	Moderate UMETA(DisplayName = "中度"),   // 周期掉血
	Severe   UMETA(DisplayName = "重度")    // 掉血加快 + 移速惩罚
};

// 感染来源（AddInfection 入参；供日志/HUD 提示/后续抗性区分，
// 当前不影响数值，倍率由调用方在 Amount 里体现）。
UENUM(BlueprintType)
enum class ELDInfectionSource : uint8
{
	Unknown        UMETA(DisplayName = "未知"),
	InfectedAttack UMETA(DisplayName = "感染者攻击"),
	DirtyWater     UMETA(DisplayName = "浑水"),
	RawMeat        UMETA(DisplayName = "生肉"),
	ToxicFog       UMETA(DisplayName = "毒雾"),
	Environment    UMETA(DisplayName = "环境"),
	// 吃不新鲜/腐败食物（尾部追加，不动既有值；食物腐败
	// 组件 ApplyEatingInfection 走此来源，与环境感染区分）
	SpoiledFood    UMETA(DisplayName = "腐败食物")
};

// 存档结构：主线集成时在 ULDSaveGameEx 加字段
//   UPROPERTY() FLDInfectionSaveData InfectionData;
// 并在存档子系统收集/分发时调 ExportState/ImportState（或让本组件
// 实现 ILDSystemSerializable 后自动收集，与装备组件同口径）。
// 旧档无此字段时反序列化保留默认（感染值 0），天然兼容，不必升
// SaveVersion 也可；若主线惯例升版，升一版并在迁移里保持默认即可。
USTRUCT(BlueprintType)
struct LASTDAWN_API FLDInfectionSaveData
{
	GENERATED_BODY()
	UPROPERTY(EditAnywhere, BlueprintReadWrite) float InfectionValue = 0.f;
	// 结构版本，预留字段演进（当前恒 1，Import 对未知高版本只读已知字段）。
	UPROPERTY(EditAnywhere, BlueprintReadWrite) int32 SaveVersion = 1;
};

// 感染值变化：当前值 + 阶段。低频定时器结算时做了节流（累计变化
// >= BroadcastMinDelta 才广播，阶段变化必广播），HUD 不会被刷屏。
DECLARE_DYNAMIC_MULTICAST_DELEGATE_TwoParams(FOnLDInfectionChanged, float, InfectionValue, ELDInfectionStage, Stage);
// 阶段跨越：旧阶段 -> 新阶段。HUD 变色/图标、音效层可绑它；
// 本组件自身不弹窗、不播音（静默口径）。
DECLARE_DYNAMIC_MULTICAST_DELEGATE_TwoParams(FOnLDInfectionStageChanged, ELDInfectionStage, OldStage, ELDInfectionStage, NewStage);

UCLASS(ClassGroup = (LastDawn), meta = (BlueprintSpawnableComponent))
class LASTDAWN_API ULDInfectionComponent : public UActorComponent, public ILDSystemSerializable
{
	GENERATED_BODY()
public:
	ULDInfectionComponent();

	// ---- 阈值（骨架数值，真机手玩后调）----
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Infection", meta = (ClampMin = "0", ClampMax = "100"))
	float MaxInfection = 100.f;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Infection", meta = (ClampMin = "0", ClampMax = "100"))
	float MildThreshold = 30.f;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Infection", meta = (ClampMin = "0", ClampMax = "100"))
	float ModerateThreshold = 60.f;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Infection", meta = (ClampMin = "0", ClampMax = "100"))
	float SevereThreshold = 85.f;

	// ---- 累积（每次事件的默认增量，调用方也可直接 AddInfection 自定）----
	// 感染者命中一次的默认增量：约 7~8 次命中进轻度（无治疗时）。
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Infection|Gain", meta = (ClampMin = "0"))
	float InfectedHitGain = 4.f;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Infection|Gain", meta = (ClampMin = "0"))
	float DirtyWaterGain = 6.f;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Infection|Gain", meta = (ClampMin = "0"))
	float RawMeatGain = 5.f;
	// 毒雾区默认每秒累积（EnterToxicZone 传 <=0 时用它）。
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Infection|Gain", meta = (ClampMin = "0"))
	float ToxicFogGainPerSec = 0.8f;

	// ---- 衰减 ----
	// 自然衰减：0.008/s ≈ 0.48/分钟，30 点约 1 小时自然消退——
	// 逼玩家用药/回营，而不是等它自己好。
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Infection|Decay", meta = (ClampMin = "0"))
	float NaturalDecayPerSec = 0.008f;
	// 篝火中心（Warmth01=1）额外衰减；边缘按 0.25+0.75*Warmth01 折算
	// （与体温取暖同口径），中心合计约 3.5/分钟，营地休息十来分钟
	// 能把轻度压回无症状。
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Infection|Decay", meta = (ClampMin = "0"))
	float CampfireDecayPerSec = 0.05f;

	// ---- 阶段惩罚 ----
	// 体力恢复倍率（集成层在生存 Tick 里乘 StaminaRegenPerSec）。
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Infection|Penalty", meta = (ClampMin = "0", ClampMax = "1"))
	float MildStaminaRegenMultiplier = 0.7f;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Infection|Penalty", meta = (ClampMin = "0", ClampMax = "1"))
	float ModerateStaminaRegenMultiplier = 0.5f;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Infection|Penalty", meta = (ClampMin = "0", ClampMax = "1"))
	float SevereStaminaRegenMultiplier = 0.35f;
	// 中度/重度周期掉血（每秒，由低频定时器按拍结算，静默扣血
	// 不播受伤音效/不震屏，与饥饿衰减同口径）。
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Infection|Penalty", meta = (ClampMin = "0"))
	float ModerateHealthDrainPerSec = 0.15f;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Infection|Penalty", meta = (ClampMin = "0"))
	float SevereHealthDrainPerSec = 0.45f;
	// 重度移速倍率（集成层与基础移速相乘；仅重度生效）。
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Infection|Penalty", meta = (ClampMin = "0", ClampMax = "1"))
	float SevereMoveSpeedMultiplier = 0.85f;

	// ---- 药物（物品 Id 已登记 LDItemTypes 内置默认表）----
	// 抗感染药剂 AntiInfectionSerum 一次降低量。
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Infection|Medicine", meta = (ClampMin = "0"))
	float SerumReduction = 45.f;
	// 消毒绷带 DisinfectantBandage 一次降低量（回血走物品表
	// RestoreHealth，由既有 UseItemInSlot 结算，不在此重复）。
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Infection|Medicine", meta = (ClampMin = "0"))
	float DisinfectantBandageReduction = 18.f;

	// ---- 定时器 ----
	// 低频结算间隔（秒）。2s 一拍：衰减/毒雾/掉血都按拍乘间隔结算，
	// HUD 感染条 2s 刷新一次足够，手机零常驻 Tick。
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Infection|Timer", meta = (ClampMin = "0.25"))
	float UpdateIntervalSeconds = 2.f;
	// 定时器结算时广播节流：距上次广播累计变化小于此值且阶段未变
	// 则不广播（事件驱动的增减/用药/重置恒广播，不受节流）。
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Infection|Timer", meta = (ClampMin = "0"))
	float BroadcastMinDelta = 0.25f;

	UPROPERTY(BlueprintAssignable, Category = "Infection") FOnLDInfectionChanged OnInfectionChanged;
	UPROPERTY(BlueprintAssignable, Category = "Infection") FOnLDInfectionStageChanged OnStageChanged;

	// ---- 查询 ----
	UFUNCTION(BlueprintPure, Category = "Infection") float GetInfectionValue() const { return InfectionValue; }
	UFUNCTION(BlueprintPure, Category = "Infection")
	float GetInfection01() const
	{
		return MaxInfection > 0.f ? FMath::Clamp(InfectionValue / MaxInfection, 0.f, 1.f) : 0.f;
	}
	UFUNCTION(BlueprintPure, Category = "Infection") ELDInfectionStage GetStage() const;
	// 阶段中文名（HUD 文案直接用，避免各处再写一遍映射）。
	UFUNCTION(BlueprintPure, Category = "Infection") FText GetStageDisplayName() const;
	UFUNCTION(BlueprintPure, Category = "Infection") bool IsInToxicZone() const { return ToxicZoneRefCount > 0; }
	// 最近一次累积来源（HUD 小提示/日志用；衰减与用药不改它，
	// 重置清回 Unknown）。
	UFUNCTION(BlueprintPure, Category = "Infection")
	ELDInfectionSource GetLastGainSource() const { return LastGainSource; }

	// ---- 阶段惩罚接口（集成层查询相乘，本组件不直接改移动/体力）----
	UFUNCTION(BlueprintPure, Category = "Infection") float GetStaminaRegenMultiplier() const;
	UFUNCTION(BlueprintPure, Category = "Infection") float GetMoveSpeedMultiplier() const;

	// ---- 累积入口 ----
	// 通用累积：伤害系统在感染者命中结算后调用
	// AddInfection(增量, ELDInfectionSource::InfectedAttack)。
	// Amount<=0 或已满时无操作；返回实际增加量（钳制后）。
	UFUNCTION(BlueprintCallable, Category = "Infection")
	float AddInfection(float Amount, ELDInfectionSource Source);
	// 感染者命中便捷入口：增量 = InfectedHitGain * Scale
	// （Boss/喷吐者可传 >1，普通感染者传 1）。
	UFUNCTION(BlueprintCallable, Category = "Infection")
	float NotifyInfectedHit(float Scale = 1.f);
	// 饮用浑水（DirtyWater 直接喝时集成层调用；净水不调）。
	UFUNCTION(BlueprintCallable, Category = "Infection") float DrinkDirtyWater();
	// 食用生肉/生鱼（RawMeat/RawFish 使用时集成层调用；烤熟不调）。
	UFUNCTION(BlueprintCallable, Category = "Infection") float EatRawFood();
	// 进入毒雾区（区域 Actor BeginOverlap 调）：可重叠计数，
	// GainPerSec<=0 用 ToxicFogGainPerSec；多区重叠取各区最大值，
	// 全部退出（Exit 计数归零）才停止累积。退出顺序不影响结果的
	// 近似口径：最大值在全部退出前不回落，防进出边界抖动。
	UFUNCTION(BlueprintCallable, Category = "Infection")
	void EnterToxicZone(float GainPerSec = 0.f);
	UFUNCTION(BlueprintCallable, Category = "Infection") void ExitToxicZone();

	// ---- 降低 / 治疗 ----
	// 通用降低（技能/事件用）；返回实际降低量。
	UFUNCTION(BlueprintCallable, Category = "Infection") float ReduceInfection(float Amount);
	// 使用抗感染物品：按 ItemId 查内置药效表
	// （AntiInfectionSerum / DisinfectantBandage）。
	// 返回 true 表示确有疗效（集成层据此决定是否消耗物品）；
	// 未知 Id 或感染值已为 0 返回 false，不浪费药品。
	// 注意：本函数只降感染值，不扣背包——扣除由集成层在
	// ULDInventoryComponent::UseItemInSlot 里按既有流程做，
	// 建议顺序：先查本函数返回值，false 则不消耗、提示无症状。
	UFUNCTION(BlueprintCallable, Category = "Infection")
	bool UseAntiInfectionItem(FName ItemId);
	// 该物品是否为抗感染药（UI 详情/快捷栏判定用）。
	UFUNCTION(BlueprintPure, Category = "Infection") bool IsAntiInfectionItem(FName ItemId) const;
	// 篝火边休息：由 ALDCampfire 既有 1Hz ProximityCheck 调用，
	// Warmth01 为其 GetWarmth01(玩家位置)，DeltaSeconds 为检查间隔
	// （与 ULDSurvivalComponent::ApplyCampfireWarmth 并列调用即可）。
	UFUNCTION(BlueprintCallable, Category = "Infection")
	void ApplyCampfireRest(float Warmth01, float DeltaSeconds);

	// ---- 死亡 / 重生 ----
	// 死亡重置：感染清零、毒雾计数清零、停表并广播。
	// 集成层在重生流程与 ULDSurvivalComponent::RestoreFull 并列调用
	// （本组件不自动绑 OnDeath，避免死亡界面上感染条先于死因清空；
	// 幂等，重复调用无副作用）。
	UFUNCTION(BlueprintCallable, Category = "Infection") void ResetForRespawn();

	// ---- 存档 ----
	FLDInfectionSaveData ExportState() const;
	// 导入：钳制到 0..MaxInfection 后广播一次并按需启表；
	// 不标存档脏（读档本身不是状态变更，与装备组件同口径）。
	void ImportState(const FLDInfectionSaveData& Data);
	// ILDSystemSerializable：存档子系统统一收集/分发（v10 InfectionData）
	virtual void ExportToSave(ULDSaveGameEx* Save) const override;
	virtual void ImportFromSave(const ULDSaveGameEx* Save) override;

protected:
	virtual void BeginPlay() override;
	virtual void EndPlay(const EEndPlayReason::Type EndPlayReason) override;

private:
	// 当前感染值。外部只读（走 GetInfectionValue），改值走本组件接口。
	float InfectionValue = 0.f;
	ELDInfectionStage CachedStage = ELDInfectionStage::None;
	ELDInfectionSource LastGainSource = ELDInfectionSource::Unknown;
	int32 ToxicZoneRefCount = 0;
	float ToxicGainPerSec = 0.f;
	// 上次广播时的感染值（定时器广播节流基准）。
	float LastBroadcastValue = 0.f;
	FTimerHandle UpdateTimerHandle;
	// 生存组件弱引用缓存（周期掉血用；拥有者身上没有则只衰减不掉血）。
	TWeakObjectPtr<ULDSurvivalComponent> CachedSurvival;

	ELDInfectionStage ComputeStage(float Value) const;
	// 统一改值入口：钳制、阶段判定、广播、启停定时器。
	// bForceBroadcast=false 时按 BroadcastMinDelta 节流（定时器结算用）。
	void SetInfectionValue(float NewValue, bool bForceBroadcast);
	// 低频定时器一拍：毒雾累积 / 自然衰减 / 中重度周期掉血。
	void InfectionUpdateTick();
	void EnsureTimerRunning();
	void StopTimerIfIdle();
	ULDSurvivalComponent* ResolveSurvival();
};

// ============================================================================
// 集成接线点（主线做，本文件不改其他文件）：
// 1. 主角 ALDPlayerCharacter 构造里挂 ULDInfectionComponent（与生存/
//    背包/装备并列，CreateDefaultSubobject），只挂玩家。
// 2. 伤害接线：ULDDamageReceiverComponent 结算感染者/Boss 命中、
//    以及感染者直扣路径（ApplyDamageWithoutReceiver）扣血后，若
//    拥有者有本组件调 NotifyInfectedHit(Scale)（Boss 传 1.5~2）。
//    护甲是否减感染增量由集成决定，建议与减伤比例同乘。
// 3. 饮食接线：ULDInventoryComponent::UseItemInSlot 里，ItemId 为
//    RawMeat/RawFish 调 EatRawFood()；DirtyWater 若改为可直接饮用
//    调 DrinkDirtyWater()（当前 DirtyWater 是 Resource 类、不可直接
//    使用，需集成层决定是否放开饮用）。AntiInfectionSerum /
//    DisinfectantBandage 调 UseAntiInfectionItem(ItemId)，返回
//    false（无症状）时不消耗物品。
// 4. 毒雾区：毒雾区域 Actor（新建或复用环境体积）BeginOverlap 调
//    EnterToxicZone()、EndOverlap 调 ExitToxicZone()；区域销毁时
//    若玩家仍在内须补调 Exit（或重生 ResetForRespawn 兜底清零）。
// 5. 篝火：ALDCampfire::ProximityCheck 里与 ApplyCampfireWarmth
//    并列调 ApplyCampfireRest(GetWarmth01(玩家位置), CheckInterval)。
// 6. 惩罚落地：生存 Tick 体力恢复乘 GetStaminaRegenMultiplier()；
//    主角移速（MaxWalkSpeed 计算处）乘 GetMoveSpeedMultiplier()，
//    并绑 OnStageChanged 在阶段变化时重算移速（不要每帧查）。
// 7. HUD：感染条绑 OnInfectionChanged 刷新填充/颜色，阶段文案用
//    GetStageDisplayName()；无症状时可隐藏整条（静默口径，不弹窗）。
// 8. 存档：ULDSaveGameEx 加 FLDInfectionSaveData InfectionData 字段，
//    收集时 ExportState、读档分发时 ImportState；旧档默认 0 兼容。
//    另建议给 ELDDamageSource 尾部追加 Infection 一项，本组件周期
//    掉血当前借 Poison 来源 + 明细「感染」生成死因文本，追加后
//    改走专属来源（见 .cpp InfectionUpdateTick 注释）。
// 9. 重生：与 RestoreFull 并列调 ResetForRespawn()。
// 10. 物品来源：AntiInfectionSerum / DisinfectantBandage 已登记
//     物品表，但制作配方/掉落/搜刮来源待补，否则玩家拿不到药；
//     图标按 T_Icon_<ItemId> 约定待制作（缺图 UI 回退色块）。
// ============================================================================

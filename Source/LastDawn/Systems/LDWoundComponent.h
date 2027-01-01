#pragma once
#include "CoreMinimal.h"
#include "Components/ActorComponent.h"
#include "TimerManager.h"
#include "Combat/LDCombatTypes.h" // ELDDamageType / ELDHitZone（受击触发入参）
#include "LDWoundComponent.generated.h"

class ULDSurvivalComponent;
class ULDEquipmentComponent;

// ============================================================================
// 伤势系统（出血 + 骨折，对标《明日之后》伤势机制，原创数值与文案）
// - 出血：受击概率触发（轻度/重度两级），持续掉血；绷带止轻度、
//   重度降为轻度，消毒绷带一次止住任意出血。轻度可自然凝血自停，
//   重度不处理一直流——逼玩家随身带绷带，而不是硬扛。
// - 骨折：高处坠落或重击概率触发，未处理时移速大降 + 禁疾跑；
//   简易夹板（SimpleSplint 已登记，见文件末尾接线点）固定后进入恢复期，
//   移速随恢复进度回升，期满自愈。未固定不自愈。
// - 惩罚以倍率接口暴露（GetMoveSpeedMultiplier /
//   GetStaminaRegenMultiplier / CanSprint），与感染组件同形态：
//   集成层查询相乘，本组件不直接改 MaxWalkSpeed / StaminaRegenPerSec，
//   避免与感染、潜行、涉水、热降级等倍率互相覆盖。
// - 概率修正：难度在组件内接（读 ULDDifficultySettings::GetDifficulty
//   映射本组件概率倍率表，标准档 1.0 恒等）；护甲在组件内接（读拥有者
//   ULDEquipmentComponent::GetDamageReductionFraction 折算，护甲越厚
//   越不容易破皮/骨折，但不完全免疫）；技能/增益等外部修正走
//   SetExternalChanceMultiplier setter（默认 1.0）。
// - 手机架构：无常驻 Tick。仅在有出血或骨折（未处理/恢复期）时跑
//   一个低频定时器（默认 2s 一拍）结算掉血/凝血/恢复进度；无伤势
//   自动停表，零轮询。流畅档/热降级不涉及表现，无需处理。全程静默：
//   不弹窗、不播提示音，HUD 只绑委托刷新伤势图标，Toast 由集成层
//   按委托发 Normal 轻提示（不打断操作）。
// - 只挂主角（玩家）：感染者/NPC 不挂本组件（它们挨打走既有血量/
//   硬直结算，不叠伤势，避免 AI 行为被移速惩罚打乱）。
// - 存档：本组件暂不实现 ILDSystemSerializable——ULDSaveGameEx 尚无
//   WoundData 字段，实现接口会引用不存在的字段。主线加字段后按感染
//   组件同口径补 ExportToSave/ImportFromSave 两个转发即可（见末尾）。
// - 未编译验证：本机无 UE5 工具链，代码按 UE5.5 API 编写，
//   首次编译/真机手感（触发概率/掉血速率/恢复时长）待构建机与真机确认。
// ============================================================================

// 出血等级。数值顺序即严重程度，勿重排（HUD 按序着色/存档兼容）。
UENUM(BlueprintType)
enum class ELDBleedingLevel : uint8
{
	None  UMETA(DisplayName = "无出血"),
	Light UMETA(DisplayName = "轻度出血"), // 掉血慢，可自然凝血，绷带一次止住
	Heavy UMETA(DisplayName = "重度出血")  // 掉血快，不自停，绷带只降为轻度
};

// 骨折状态。数值顺序勿重排（存档兼容）。
UENUM(BlueprintType)
enum class ELDFractureState : uint8
{
	None       UMETA(DisplayName = "无骨折"),
	Fractured  UMETA(DisplayName = "骨折未处理"), // 移速大降+禁疾跑，不自愈
	Recovering UMETA(DisplayName = "骨折恢复期")  // 已固定，进度满自愈
};

// 治疗结果（TryTreat / PreviewTreat 返回；集成层据此决定是否消耗物品）。
// 只有 Treated* 三项表示确有疗效、应消耗；其余一律不消耗，
// UI 可按结果给对应 Toast 文案（Normal 轻提示，不弹窗）。
UENUM(BlueprintType)
enum class ELDWoundTreatResult : uint8
{
	TreatedBleeding    UMETA(DisplayName = "已止血"),       // 消耗
	TreatedFracture    UMETA(DisplayName = "已固定骨折"),   // 消耗
	TreatedBoth        UMETA(DisplayName = "止血并固定"),   // 消耗（预留：复合医疗包类物品）
	NoWound            UMETA(DisplayName = "无伤势"),       // 不消耗
	WrongItem          UMETA(DisplayName = "物品不对症"),   // 不消耗（非医疗物品）
	NeedsSplint        UMETA(DisplayName = "需要夹板"),     // 不消耗（只有骨折却用绷带类）
	AlreadyRecovering  UMETA(DisplayName = "已在恢复期")    // 不消耗（重复上夹板）
};

// 存档结构：ULDSaveGameEx 已加字段 WoundData（存档 v27，
// 显式收集/恢复不走通用分发，见 ULDSaveSubsystem）；旧档无此字段时
// 反序列化保留默认（无伤势），且读档按读入版本 <27 跳过 ImportState，
// 不清当前会话伤势（与 v13 伙伴犬起的守卫口径一致，防默认空值
// 覆盖活状态）。凝血剩余/触发冷却不落盘：读档后轻度出血重新计
// 凝血时长、冷却清零，无实质影响。
USTRUCT(BlueprintType)
struct LASTDAWN_API FLDWoundSaveData
{
	GENERATED_BODY()
	UPROPERTY(EditAnywhere, BlueprintReadWrite) ELDBleedingLevel BleedingLevel = ELDBleedingLevel::None;
	UPROPERTY(EditAnywhere, BlueprintReadWrite) ELDFractureState FractureState = ELDFractureState::None;
	// 骨折恢复进度 0~1（仅 Recovering 时有意义，其余状态恒 0）。
	UPROPERTY(EditAnywhere, BlueprintReadWrite) float FractureRecovery01 = 0.f;
	// 结构版本，预留字段演进（当前恒 1，Import 对未知高版本只读已知字段）。
	UPROPERTY(EditAnywhere, BlueprintReadWrite) int32 SaveVersion = 1;
};

// 出血等级变化：旧 -> 新。HUD 出血图标显隐/着色、Toast 提示绑它；
// 本组件自身不弹窗、不播音（静默口径）。
DECLARE_DYNAMIC_MULTICAST_DELEGATE_TwoParams(FOnLDBleedingChanged, ELDBleedingLevel, OldLevel, ELDBleedingLevel, NewLevel);
// 骨折状态变化：旧 -> 新。HUD 骨折图标、Toast、移速重算绑它。
DECLARE_DYNAMIC_MULTICAST_DELEGATE_TwoParams(FOnLDFractureChanged, ELDFractureState, OldState, ELDFractureState, NewState);
// 骨折恢复进度（0~1，仅 Recovering 期间低频定时器每拍广播，
// 无伤势时不广播，HUD 进度环/百分比用）。
DECLARE_DYNAMIC_MULTICAST_DELEGATE_OneParam(FOnLDFractureRecoveryProgress, float, Recovery01);

UCLASS(ClassGroup = (LastDawn), meta = (BlueprintSpawnableComponent))
class LASTDAWN_API ULDWoundComponent : public UActorComponent
{
	GENERATED_BODY()
public:
	ULDWoundComponent();

	// ---- 出血触发概率（骨架数值，真机手玩后调）----
	// 按伤害类型的基础概率（最终概率 = 基础 × 伤害量系数 × 难度倍率
	// × 护甲折算 × 外部倍率，再钳到 MaxTriggerChance）。
	// 喷吐毒液/电击不破皮不出血（毒走感染/DoT、电走灼伤口径），恒 0。
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Wound|BleedingChance", meta = (ClampMin = "0", ClampMax = "1"))
	float MeleeBleedChance = 0.12f;      // 感染者爪击：约 8 下出一次血
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Wound|BleedingChance", meta = (ClampMin = "0", ClampMax = "1"))
	float BulletBleedChance = 0.35f;     // 子弹穿透伤最易出血
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Wound|BleedingChance", meta = (ClampMin = "0", ClampMax = "1"))
	float ArrowBleedChance = 0.25f;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Wound|BleedingChance", meta = (ClampMin = "0", ClampMax = "1"))
	float ExplosiveBleedChance = 0.30f;  // 破片伤
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Wound|BleedingChance", meta = (ClampMin = "0", ClampMax = "1"))
	float FireBleedChance = 0.05f;       // 烧伤偶尔渗血
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Wound|BleedingChance", meta = (ClampMin = "0", ClampMax = "1"))
	float EnvironmentBleedChance = 0.15f; // 摔落/陷阱等环境伤
	// 伤害量系数 = Clamp(FinalDamage / BleedChanceDamageReference,
	// Min, Max)：轻伤不易出血、重伤几乎必出血。
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Wound|BleedingChance", meta = (ClampMin = "1"))
	float BleedChanceDamageReference = 20.f;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Wound|BleedingChance", meta = (ClampMin = "0"))
	float BleedChanceDamageFactorMin = 0.5f;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Wound|BleedingChance", meta = (ClampMin = "0"))
	float BleedChanceDamageFactorMax = 2.f;
	// 出血触发后判定重度的比例（其余为轻度）；已轻度时再次触发
	// 出血则按此比例升级重度、否则维持轻度并刷新凝血计时。
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Wound|BleedingChance", meta = (ClampMin = "0", ClampMax = "1"))
	float HeavyBleedFraction = 0.30f;
	// 四肢命中出血概率倍率（四肢血管/伤口更显眼；头部不额外加，
	// 头部重击走骨折线）。
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Wound|BleedingChance", meta = (ClampMin = "0"))
	float LimbBleedChanceMultiplier = 1.3f;

	// ---- 骨折触发（骨架数值，真机手玩后调）----
	// 重击骨折：单次最终伤害达到此值才掷骨折骰，概率随超出量线性
	// 增长（每超出 FractureChancePerDamage 点 +1 份概率基数）。
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Wound|FractureChance", meta = (ClampMin = "0"))
	float FractureHeavyHitDamageThreshold = 25.f;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Wound|FractureChance", meta = (ClampMin = "0", ClampMax = "1"))
	float FractureHeavyHitBaseChance = 0.15f;
	// 坠落骨折：落差（cm）低于安全高度不掷骰；达到致命参考高度时
	// 概率取上限，中间线性插值。主角落地结算
	// （ALDPlayerCharacter::Landed）已接本入口，伤害安全高度
	// 与此对齐（FallSafeHeightCm 两处默认同为 350）；数值
	// 待真机手玩校准。
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Wound|FractureChance", meta = (ClampMin = "0"))
	float FallSafeHeightCm = 350.f;        // 约一层楼内落地安全
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Wound|FractureChance", meta = (ClampMin = "0"))
	float FallFractureFullHeightCm = 800.f; // 约三层楼落差概率拉满
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Wound|FractureChance", meta = (ClampMin = "0", ClampMax = "1"))
	float FallFractureMaxChance = 0.85f;    // 拉满也不必骨折，留一线运气

	// ---- 概率修正 ----
	// 难度概率倍率（读 ULDDifficultySettings 当前档映射；标准档 1.0
	// 恒等，剧情档伤势明显更少、末世档明显更多，与感染累积同方向）。
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Wound|ChanceModifier", meta = (ClampMin = "0"))
	float StoryChanceMultiplier = 0.6f;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Wound|ChanceModifier", meta = (ClampMin = "0"))
	float ApocalypseChanceMultiplier = 1.4f;
	// 护甲折算：概率 ×= (1 - 减伤比例 × ArmorChanceReductionWeight)。
	// 满减伤（0.75）时概率约降 52%，不完全免疫——护甲防得住伤害
	// 防不住全部伤口，逼玩家仍带绷带。
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Wound|ChanceModifier", meta = (ClampMin = "0", ClampMax = "1"))
	float ArmorChanceReductionWeight = 0.7f;
	// 最终概率硬上限（任何修正叠加后钳制，防必触发挫败感）。
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Wound|ChanceModifier", meta = (ClampMin = "0", ClampMax = "1"))
	float MaxTriggerChance = 0.9f;
	// 触发冷却（秒）：一次伤势判定（无论中没中）后短暂免疫新判定，
	// 防霰弹多丸/连环命中同一瞬间反复掷骰刷出伤势。
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Wound|ChanceModifier", meta = (ClampMin = "0"))
	float TriggerCooldownSeconds = 3.f;

	// ---- 出血结算 ----
	// 持续掉血（每秒，由低频定时器按拍结算，静默扣血不播受伤音效/
	// 不震屏，与感染中重度掉血同口径）。轻度约 18/分钟、重度约
	// 48/分钟：重度不处理两分钟掉近百血，必须立刻止血。
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Wound|Bleeding", meta = (ClampMin = "0"))
	float LightBleedDrainPerSec = 0.30f;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Wound|Bleeding", meta = (ClampMin = "0"))
	float HeavyBleedDrainPerSec = 0.80f;
	// 轻度自然凝血时长（秒）：到期自动止血（广播等级变化）。
	// 重度不凝血。再次触发轻度出血刷新计时。
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Wound|Bleeding", meta = (ClampMin = "0"))
	float LightBleedClotSeconds = 90.f;

	// ---- 骨折结算 ----
	// 固定后恢复期总时长（秒）：约 5 分钟，期间移速随进度回升。
	// 未固定（Fractured）不推进进度——不处理就一直瘸。
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Wound|Fracture", meta = (ClampMin = "1"))
	float FractureRecoverySeconds = 300.f;

	// ---- 惩罚倍率（集成层查询相乘）----
	// 移速：出血本身不拖慢脚步（靠掉血施压），骨折未处理大降、
	// 恢复期由 RecoveringStart 线性回升到 RecoveringEnd。
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Wound|Penalty", meta = (ClampMin = "0", ClampMax = "1"))
	float FracturedMoveSpeedMultiplier = 0.55f;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Wound|Penalty", meta = (ClampMin = "0", ClampMax = "1"))
	float RecoveringMoveSpeedMultiplierStart = 0.70f;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Wound|Penalty", meta = (ClampMin = "0", ClampMax = "1"))
	float RecoveringMoveSpeedMultiplierEnd = 0.95f;
	// 体力恢复：失血/疼痛都拖慢回气，与感染倍率连乘。
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Wound|Penalty", meta = (ClampMin = "0", ClampMax = "1"))
	float LightBleedStaminaRegenMultiplier = 0.85f;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Wound|Penalty", meta = (ClampMin = "0", ClampMax = "1"))
	float HeavyBleedStaminaRegenMultiplier = 0.65f;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Wound|Penalty", meta = (ClampMin = "0", ClampMax = "1"))
	float FracturedStaminaRegenMultiplier = 0.70f;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Wound|Penalty", meta = (ClampMin = "0", ClampMax = "1"))
	float RecoveringStaminaRegenMultiplier = 0.85f;
	// 骨折恢复期进度达到此值后恢复疾跑（此前禁疾跑）。
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Wound|Penalty", meta = (ClampMin = "0", ClampMax = "1"))
	float SprintAllowedRecovery01 = 0.5f;

	// ---- 定时器 ----
	// 低频结算间隔（秒）。2s 一拍：掉血/凝血/恢复都按拍乘间隔结算，
	// HUD 伤势图标 2s 刷新足够，手机零常驻 Tick。
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Wound|Timer", meta = (ClampMin = "0.25"))
	float UpdateIntervalSeconds = 2.f;

	UPROPERTY(BlueprintAssignable, Category = "Wound") FOnLDBleedingChanged OnBleedingChanged;
	UPROPERTY(BlueprintAssignable, Category = "Wound") FOnLDFractureChanged OnFractureChanged;
	UPROPERTY(BlueprintAssignable, Category = "Wound") FOnLDFractureRecoveryProgress OnFractureRecoveryProgress;

	// ---- 查询 ----
	UFUNCTION(BlueprintPure, Category = "Wound") ELDBleedingLevel GetBleedingLevel() const { return BleedingLevel; }
	UFUNCTION(BlueprintPure, Category = "Wound") ELDFractureState GetFractureState() const { return FractureState; }
	UFUNCTION(BlueprintPure, Category = "Wound") bool IsBleeding() const { return BleedingLevel != ELDBleedingLevel::None; }
	UFUNCTION(BlueprintPure, Category = "Wound") bool HasFracture() const { return FractureState != ELDFractureState::None; }
	UFUNCTION(BlueprintPure, Category = "Wound") bool HasAnyWound() const { return IsBleeding() || HasFracture(); }
	// 骨折恢复进度 0~1（非恢复期返回 0；恢复期满自愈后状态回 None）。
	UFUNCTION(BlueprintPure, Category = "Wound") float GetFractureRecovery01() const { return FractureRecovery01; }
	// 伤势中文名（HUD 文案直接用；无伤势返回空文本，HUD 据此隐藏图标）。
	// 两伤并存时拼「重度出血 · 骨折未处理」。
	UFUNCTION(BlueprintPure, Category = "Wound") FText GetWoundDisplayName() const;

	// ---- 惩罚接口（集成层查询相乘，本组件不直接改移动/体力）----
	UFUNCTION(BlueprintPure, Category = "Wound") float GetMoveSpeedMultiplier() const;
	UFUNCTION(BlueprintPure, Category = "Wound") float GetStaminaRegenMultiplier() const;
	// 是否允许疾跑：骨折未处理与恢复期前段（进度 <50%）禁疾跑，
	// 恢复过半可疾跑（移速倍率仍在回升）。集成层在 StartSprint/
	// SetSprinting 守卫与疾跑维持判定处查它。
	UFUNCTION(BlueprintPure, Category = "Wound") bool CanSprint() const;

	// ---- 外部概率修正（技能/增益/事件用；默认 1.0）----
	// 例：医疗技能熟练度降低伤势概率、虚弱状态提高。钳到 0~2，
	// 0 = 完全免疫新伤势（已有伤势不受影响）。
	UFUNCTION(BlueprintCallable, Category = "Wound") void SetExternalChanceMultiplier(float Multiplier);
	UFUNCTION(BlueprintPure, Category = "Wound") float GetExternalChanceMultiplier() const { return ExternalChanceMultiplier; }

	// ---- 触发入口（集成层在伤害结算后调用）----
	// 受击判定：FinalDamage 为护甲/难度结算后的实际扣血量（与
	// ULDDamageReceiverComponent::OnDamaged 广播的 FinalDamage 同口径），
	// DamageType/HitZone 取自 FLDDamageInfo。内部依次掷出血骰与
	// 重击骨折骰（共用触发冷却，DoT 跳伤不要调——集成层按
	// Info.bIsDotTick 跳过，与感染累积同口径）。已死亡/伤害<=0/
	// 冷却中直接返回。返回本次是否新触发或升级了任一伤势。
	UFUNCTION(BlueprintCallable, Category = "Wound")
	bool NotifyHitTaken(float FinalDamage, ELDDamageType DamageType, ELDHitZone HitZone);
	// 坠落判定：FallHeightCm 为本次落地有效落差。主角 Landed
	// 结算先经受击组件扣坠落伤（ELDDamageType::Fall，内部
	// NotifyHitTaken 只掷出血骰、不掷重击骨折骰），存活再调
	// 本函数按落差掷骨折骰；本函数不查触发冷却（坠落是
	// 一次性事件，不被刚挨打的冷却吞掉骨折判定）。涉水/
	// 攀爬脱离的减伤已在主角侧折进有效落差再传入。已骨折
	// （含恢复期）时不再重复判定。返回是否触发骨折。
	UFUNCTION(BlueprintCallable, Category = "Wound")
	bool NotifyFallLanding(float FallHeightCm);
	// 直接施加伤势（事件/剧情/陷阱脚本用，绕过概率与冷却）：
	// 出血只升不降（传 None 无操作，止血走治疗）；骨折仅在无骨折
	// 时施加（恢复期不被打回未处理，防脚本误伤进度）。
	UFUNCTION(BlueprintCallable, Category = "Wound") void ApplyBleeding(ELDBleedingLevel Level);
	UFUNCTION(BlueprintCallable, Category = "Wound") void ApplyFracture();

	// ---- 治疗 ----
	// 该物品是否为伤势医疗物品（绷带/消毒绷带/简易夹板，UI 详情/
	// 快捷栏判定用）。简易夹板 SimpleSplint 尚未登记物品表，
	// 登记前背包里不会有此 Id，判定逻辑先行就位。
	UFUNCTION(BlueprintPure, Category = "Wound") bool IsWoundTreatmentItem(FName ItemId) const;
	// 预判治疗结果（不改状态）：集成层在扣物品前调用，结果为
	// Treated* 才消耗；无伤势/不对症/需要夹板/已在恢复期均不消耗。
	// 注意绷带类物品同时有回血效果（物品表 RestoreHealth）：无出血
	// 但掉血时玩家可能只想回血——是否因 NoWound 拦截整次使用由
	// 集成层决定（建议：仅当满血且无伤势才拦截，与抗感染药
	// 无症状不消耗同口径但多一层回血考量，见文件末尾接线点）。
	UFUNCTION(BlueprintPure, Category = "Wound") ELDWoundTreatResult PreviewTreat(FName ItemId) const;
	// 执行治疗：按物品 Id 判定并施加效果，返回结果枚举。
	// - Bandage（绷带）：轻度出血 -> 止血；重度 -> 降为轻度（刷新凝血）。
	// - DisinfectantBandage（消毒绷带）：任意出血 -> 止血
	//   （降感染/回血走既有物品结算，不在此重复）。
	// - SimpleSplint（简易夹板）：骨折未处理 -> 恢复期。
	// 本函数只改伤势状态，不扣背包——扣除由集成层在
	// ULDInventoryComponent::UseItemInSlot 里按既有流程做，
	// 顺序：先 PreviewTreat 预判，Treated* 才扣格并调本函数。
	UFUNCTION(BlueprintCallable, Category = "Wound") ELDWoundTreatResult TryTreat(FName ItemId);

	// ---- 死亡 / 重生 ----
	// 死亡重置：出血/骨折清零、停表并广播。集成层在重生流程与
	// ULDSurvivalComponent::RestoreFull、感染 ResetForRespawn 并列
	// 调用（不自动绑 OnDeath，避免死亡界面上伤势图标先于死因清空；
	// 幂等，重复调用无副作用）。
	UFUNCTION(BlueprintCallable, Category = "Wound") void ResetForRespawn();

	// ---- 存档 ----
	FLDWoundSaveData ExportState() const;
	// 导入：钳制/归一化后广播并按需启表；不标存档脏（读档本身
	// 不是状态变更，与感染/装备组件同口径）。
	void ImportState(const FLDWoundSaveData& Data);

protected:
	virtual void BeginPlay() override;
	virtual void EndPlay(const EEndPlayReason::Type EndPlayReason) override;

private:
	ELDBleedingLevel BleedingLevel = ELDBleedingLevel::None;
	ELDFractureState FractureState = ELDFractureState::None;
	float FractureRecovery01 = 0.f;
	// 轻度出血凝血剩余秒数（仅 Light 时递减；重度/无出血恒 0）。
	float LightBleedClotRemaining = 0.f;
	// 触发冷却剩余秒数（由低频定时器递减；无伤势停表时冷却可能
	// 残留，下次判定前按真实时间差校正，见 NotifyHitTaken）。
	float TriggerCooldownRemaining = 0.f;
	double LastTriggerCheckTime = -1.0;
	float ExternalChanceMultiplier = 1.f;
	FTimerHandle UpdateTimerHandle;
	// 生存/装备组件弱引用缓存（掉血/护甲折算用；拥有者身上没有
	// 则出血只挂状态不掉血、护甲折算按无护甲）。
	TWeakObjectPtr<ULDSurvivalComponent> CachedSurvival;
	TWeakObjectPtr<ULDEquipmentComponent> CachedEquipment;
	// 读档 ImportState/重生 ResetForRespawn/新游戏清状态期间
	// 抑制标脏：状态变化本身要标脏落盘（存档 v27），但恢复/
	// 清理不是新状态变更，标脏会触发自动存把旧状态写回
	// （新游戏删档后尤其危险），故三处入口临时置位。
	bool bSuppressSaveDirty = false;
public:
	// 读档导入/重生重置/新游戏清状态进行中（HUD 据此抑制
	// 「血止住了/骨折痊愈」类好转 Toast，恢复不是新疗效）。
	bool IsRestoringState() const { return bSuppressSaveDirty; }
private:

	// 按伤害类型查出血基础概率（Spit/Electric 恒 0）。
	float BaseBleedChanceFor(ELDDamageType DamageType) const;
	// 难度倍率（读 ULDDifficultySettings 当前档映射本组件表）。
	float DifficultyChanceMultiplier() const;
	// 护甲折算因子 0~1（无装备组件返回 1）。
	float ArmorChanceFactor();
	// 概率掷骰：Chance 钳到 [0, MaxTriggerChance] 后与随机数比较。
	bool RollChance(float Chance) const;
	// 统一改状态入口：广播变化、启停定时器（与感染 SetInfectionValue 同形态）。
	void SetBleedingLevel(ELDBleedingLevel NewLevel);
	void SetFractureState(ELDFractureState NewState);
	// 低频定时器一拍：出血掉血/凝血、骨折恢复、冷却递减。
	void WoundUpdateTick();
	void EnsureTimerRunning();
	void StopTimerIfIdle();
	ULDSurvivalComponent* ResolveSurvival();
	ULDEquipmentComponent* ResolveEquipment();
};

// ============================================================================
// 集成接线点（2027-01-01 集成批已逐条落地；坠落接线已于
// 同日补齐，见第 3 条）：
// 1. 主角 ALDPlayerCharacter 构造里挂 ULDWoundComponent（与生存/
//    背包/装备/感染并列，CreateDefaultSubobject），只挂玩家；
//    头文件加成员指针 Wound（VisibleAnywhere, BlueprintReadOnly，
//    Category="Systems"，与 Infection 同口径）。
// 2. 受伤接线：ULDDamageReceiverComponent::ApplyDamageInfo 扣血后、
//    感染累积判定旁并列调 Wound->NotifyHitTaken(FinalDamage,
//    Info.DamageType, Info.HitZone)（!Info.bIsDotTick 且拥有者是
//    玩家时；感染者直扣路径 ApplyDamageWithoutReceiver 若目标是
//    玩家同理补调，DamageType 按攻击种类填 Melee/Spit）。护甲完全
//    挡下（FinalDamage<=0 已提前返回）不判定，与感染同口径。
// 3. 坠落接线（已落地）：主角 ALDPlayerCharacter::Landed 按
//    顶点落差/落地速度等效高度结算，先经受击组件扣坠落伤
//    （ELDDamageType::Fall，NotifyHitTaken 只掷出血骰），
//    存活再调 NotifyFallLanding(有效落差) 掷骨折骰；本函数
//    本就不查触发冷却，坠落骨折不被刚挨打的冷却吞掉。
// 4. 移速落地：主角 Tick 的 MaxWalkSpeed 合成处在感染倍率旁再乘
//    Wound->GetMoveSpeedMultiplier()（含蹲伏合成值）；疾跑守卫
//    StartSprint/SetSprinting 加 Wound->CanSprint() 判定，疾跑
//    维持处（bSprinting 分支）骨折触发后也要能停跑——绑
//    OnFractureChanged 在变为 Fractured 时 StopSprint，或在
//    Tick 合成处顺带判 !CanSprint() 清 bSprinting（二选一，
//    后者更稳，防其他路径漏停）。
// 5. 体力落地：ULDSurvivalComponent 降频 Tick 体力恢复合成处在
//    感染倍率旁再乘 Wound->GetStaminaRegenMultiplier()
//    （FindComponentByClass 取，与感染同写法；感染者/NPC 无
//    本组件跳过，行为不变）。
// 6. 用药接线：ULDInventoryComponent::UseItemInSlot 里——扣格前
//    先 Wound->PreviewTreat(ItemId) 预判：Treated* 正常扣格并在
//    扣格后调 Wound->TryTreat(ItemId)；NeedsSplint/AlreadyRecovering
//    不消耗并返回 false（UI 播错误音+Toast「骨折需要夹板固定」/
//    「骨折已固定，正在恢复」）；NoWound 时绷带类仍有回血价值，
//    建议仅满血时拦截（与抗感染无症状拦截并列判断），不满血
//    放行只回血。消毒绷带同时降感染：两个组件各判各的，任一
//    有疗效即消耗（PreviewTreat 与 IsAntiInfectionItem+感染值
//    联合预判，避免消毒绷带在只有感染无出血时被伤势侧误拦）。
// 7. HUD：伤势图标绑 OnBleedingChanged/OnFractureChanged 显隐与
//    着色（轻度黄/重度红/骨折橙），文案用 GetWoundDisplayName()，
//    恢复进度环绑 OnFractureRecoveryProgress；无伤势隐藏整组
//    （静默口径，不弹窗）。状态变化 Toast 走 Normal 轻提示
//    （「你开始流血了，用绷带止血」「骨折了，需要夹板固定」/
//    「血止住了」「骨折痊愈了」），不打断操作、不进战斗按钮区。
// 8. 存档：ULDSaveGameEx 加 FLDWoundSaveData WoundData 字段 +
//    include 本头文件，CurrentSaveVersion 26->27 并登记版本注释；
//    本组件补 ILDSystemSerializable 继承与 ExportToSave/
//    ImportFromSave 转发（照感染组件两行写法）；读档分发按读入
//    版本 <27 跳过 ImportState（旧档默认无伤势，不清活状态）。
// 9. 死因枚举：建议给 ELDDamageSource（LDSurvivalComponent.h）
//    尾部追加 Bleeding（DisplayName="失血"），GetDeathCauseText
//    加文案（如「血一点点流干了，你倒在了长夜里。」）；追加后
//    本组件掉血改走该来源（见 .cpp WoundUpdateTick 注释），
//    当前暂借 Environment + 明细「失血」。
// 10. 新物品「简易夹板」：建议 Id=SimpleSplint 登记 LDItemTypes
//     内置默认表（Consumable、堆叠 5、0.4kg、快捷栏可用、
//     RestoreHealth=0），配方绑随身制作：Plank x1 + Fiber x2、
//     5s（木板做夹、纤维绑带，材料现成）；图标按 T_Icon_SimpleSplint
//     约定待制作（缺图 UI 回退色块）。登记前骨折只能靠恢复期
//     入口缺失而无法处理——集成时物品与组件同批上线，或先只开
//     出血线、骨折触发概率临时置 0。
// 11. 重生：与 RestoreFull / 感染 ResetForRespawn 并列调
//     ResetForRespawn()。
// ============================================================================

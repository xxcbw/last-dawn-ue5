#pragma once
#include "CoreMinimal.h"
#include "Components/ActorComponent.h"
#include "TimerManager.h"
#include "LDLightAttractionComponent.generated.h"

class ALDCampfire;
class ALDCandleStand;
class ALDKiln;
class ALDSmokehouse;
class ALDGlassworks;
class ALDOilPress;
class ALDPottery;
class ALDStill;
class ALDDayNightCycle;

// ============================================================================
// 夜间光源吸引感染者（2027-01-01，只挂主角）
// - 玩法：夜间（或黄昏/黎明低光照时段）主角开手电、或站在点燃的
//   篝火旁，都会扩大感染者对主角的感知半径——亮光在夜里就是
//   路标。关手电、离开篝火、白天则无任何加成。逼玩家在「看得见」
//   与「不被看见」之间取舍，蹲伏潜行（ULDStealthComponent）与
//   本系统是同一套感知模型的正反两面。
// - 光源倍率（乘感染者昼/夜视距，ALDInfectedAIController 既有
//   0.2s 降频 Tick 里读 GetLightPerceptionMultiplier 缓存值）：
//     手电开（夜间）        +0.45 -> 1.45（夜视距 3200 -> 4640）
//     篝火旁（夜间，贴身）  +0.30 -> 1.30（夜视距 3200 -> 4160）
//       篝火加成按距离衰减：CampfireFullRadius(400cm) 内满额，
//       CampfireOuterRadius(1200cm) 处归零，中间线性。
//     烛光旁（夜间，贴身）  +0.10 -> 1.10（烛台
//       ALDCandleStand::GetLightAttractionBonusAt 自带
//       150..500cm 距离衰减，多台取 max 不叠加；与篝火
//       加成取 max 后再加手电，摆一排烛台不比篝火扎眼）
//     窑火旁（夜间，贴身）  +0.15（v41 土窑闷烧中，
//       ALDKiln::GetLightAttractionBonusAt 自带 200..700cm
//       衰减，多座取 max；雨天暂停期间窑火未熄照常）
//     熏肉烟火旁（夜间）    +0.20（v41 熏肉架熏制中，
//       ALDSmokehouse::GetSmokeAttractionBonusAt 自带
//       300..1400cm 衰减，烟香飘远；多座取 max）
//     玻璃工坊炉火旁（夜间）+0.18（v44 烧制中，
//       ALDGlassworks::GetLightAttractionBonusAt 自带
//       200..750cm 衰减，多座取 max；雨天半速/酸雨暂停
//       炉火未熄照常）
//     篝火/烛光/窑火/烟火/炉火五者取 max 不叠加，再加手电
//     手电+篝火/烛光叠加   1.75 封顶（MaxLightMultiplier）
//     黄昏/黎明低光照时段   加成减半（ShoulderFactor 0.5：
//       入夜前 1 游戏小时、黎明后 1 游戏小时，光还没全暗/已
//       渐亮，亮光没那么扎眼）；白天恒 1.0 无加成。
//   昼夜口径与 ALDDayNightCycle::IsNight/DawnHour/DuskHour 共用
//   同一常量，不另定一套时刻。关卡无昼夜 Actor 时默认无加成
//   （bAssumeNightWhenNoDayNight 可改，仿 ALDFlare 同名口径）。
// - 与潜行叠加口径（核心，防双系统打架）：
//     有效视距 = 昼/夜视距 x Clamp(潜行倍率 x 光源倍率,
//                                   0.25, 1.90)
//   潜行减免、光源加成，连乘后在 AIController 侧钳制上下限
//   （Min/MaxCombinedPerceptionMultiplier）。例（夜间）：
//     蹲伏静止+手电 0.35x1.45=0.51（仍比站立步行无光 1.0
//       隐蔽一半，但蹲伏的优势被手电吃掉大半——想潜行就关灯）
//     蹲行+篝火     0.50x1.30=0.65
//     站立步行+手电 1.00x1.45=1.45
//     疾跑+手电+篝火 1.35x1.75=2.36 -> 钳到 1.90（夜视距
//       6080 封顶，不无限放大）
//   下限 0.25 当前组合够不到（潜行最低 0.35x光源最低 1.0），
//   是给将来更强潜行/伪装留的防穿底。追击脱战滞回 1.2 倍
//   （控制器侧）在钳制之后再乘，开灯不会让已追击者当场脱战、
//   关灯也不会——要拉开距离。攻击距离不吃任何倍率（同潜行）。
// - 照明弹不在本组件重复实现：ALDFlare 燃烧期间已有引怪脉冲
//   （每 3s 把半径内巡逻态感染者 AttractToLocation 引向弹下
//   地面点，夜间半径 4000cm，见 Combat/LDFlare.h），那是
//   「把感染者引开」的 diversion 语义，与本组件「主角自身
//   暴露」方向相反，再叠一层感知倍率会让照明弹自相矛盾。
//   本组件只管主角身上的光（手电）与主角站的光里（篝火）。
// - 不新增同屏感染者：只影响已有个体的感知半径，不刷怪、
//   不改 LDSpawnDirector 名额/安全区口径（篝火安全区抑制
//   刷怪照旧，只是已在附近的感染者更容易发现站在火光里的
//   主角）。不占用 AttractToLocation 吸引槽，不与发电机/
//   噪音诱饵/照明弹的吸引互相覆盖。
// - 手机架构：无常驻 Tick。1Hz 定时器评估（手电开关另有
//   ALDPlayerCharacter::SetFlashlightOn 即时 RefreshExposure，
//   开灯当拍生效不等定时器；篝火点燃/熄灭、昼夜翻转最多
//   延迟一拍）。篝火列表带位移门缓存：主角位移超 400cm 或
//   距上次扫描超 10s 才 GetAllActorsOfClass 重扫，静止时
//   只读缓存弱引用查 IsLit/距离。流畅档或热降级步数 >0 时
//   评估降频到 2s（静默，不弹窗，仿热降级口径）。AI 侧只读
//   缓存倍率，零新增扫描。默认均衡档新增负载可忽略。
// - 玩家反馈：暴露状态上升沿（无光->有光）弹中文 Toast
//   （OnLightAttractionMessage 转 HUD 既有单槽 ShowToast
//   Normal，不弹窗），同类提示冷却 ToastCooldownSeconds
//   防刷屏；持续暴露不重复弹，关灯再开也要等冷却。组件
//   BeginPlay 首拍不弹（HUD 可能还没绑上）；读档恢复手电
//   为开时经 SetFlashlightOn 即时刷新，夜间可弹一次（受
//   同一冷却），算恢复状态的知情提示。
// - 存档：不实现 ILDSystemSerializable、不进存档、不升存档
//   版本。暴露倍率是瞬时状态，读档后首拍按当时手电/篝火/
//   昼夜重算（手电开关本身随既有存档恢复）。
// - 只挂主角（玩家）：感染者/NPC 不挂。手电状态读 Owner 的
//   ALDPlayerCharacter::IsFlashlightOn，Owner 非主角时手电
//   项恒无加成（篝火项仍按位置算，蓝图实验可挂 NPC）。
// ⚠️ 未编译验证（本机无 UE 环境），数值均为骨架值待真机手玩调。
// ============================================================================

// 当前暴露来源（HUD/调试显示 + Toast 文案分流用）。
UENUM(BlueprintType)
enum class ELDLightExposureSource : uint8
{
	None              UMETA(DisplayName = "无光源暴露"),
	Flashlight        UMETA(DisplayName = "手电"),
	Campfire          UMETA(DisplayName = "篝火"),
	FlashlightAndCampfire UMETA(DisplayName = "手电+篝火"),
	Candle            UMETA(DisplayName = "烛光"),
	FlashlightAndCandle UMETA(DisplayName = "手电+烛光"),
	Kiln              UMETA(DisplayName = "窑火"),
	FlashlightAndKiln UMETA(DisplayName = "手电+窑火"),
	Smokehouse        UMETA(DisplayName = "熏肉烟火"),
	FlashlightAndSmokehouse UMETA(DisplayName = "手电+熏肉烟火"),
	Glassworks        UMETA(DisplayName = "玻璃工坊炉火"),
	FlashlightAndGlassworks UMETA(DisplayName = "手电+玻璃工坊炉火"),
	OilPressScent     UMETA(DisplayName = "榨油坊油脂气味"),
	FlashlightAndOilPressScent UMETA(DisplayName = "手电+榨油坊油脂气味"),
	Pottery           UMETA(DisplayName = "陶器坊窑火"),
	FlashlightAndPottery UMETA(DisplayName = "手电+陶器坊窑火"),
	Still             UMETA(DisplayName = "蒸馏器炉火"),
	FlashlightAndStill UMETA(DisplayName = "手电+蒸馏器炉火")
};

// Toast 文案（首次暴露/冷却后再次暴露，组件侧已节流）：
// 集成层转既有 ULDToastWidget::ShowToast（Normal，不弹窗），
// 本组件不拼 UI 风格（仿 OnWetnessMessage 口径）。
DECLARE_DYNAMIC_MULTICAST_DELEGATE_OneParam(FOnLDLightAttractionMessage, FText, Message);
// 光源感知倍率变化（变化量超 0.01 才广播，防逐拍抖动刷屏）：
// HUD 将来做暴露指示图标时绑它，不轮询。
DECLARE_DYNAMIC_MULTICAST_DELEGATE_OneParam(FOnLDLightExposureChanged, float, LightMultiplier);

UCLASS(ClassGroup = (LastDawn), meta = (BlueprintSpawnableComponent))
class LASTDAWN_API ULDLightAttractionComponent : public UActorComponent
{
	GENERATED_BODY()
public:
	ULDLightAttractionComponent();
	virtual void BeginPlay() override;
	virtual void EndPlay(const EEndPlayReason::Type EndPlayReason) override;

	// ---- 光源加成（骨架数值，真机手玩后调；见文件头表）----
	// 手电开（夜间）加成：倍率 = 1 + 此值。
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "LightAttraction",
		meta = (ClampMin = "0", ClampMax = "1"))
	float FlashlightBonus = 0.45f;
	// 篝火旁（夜间、满额距离内）加成：倍率 = 1 + 此值 x 距离衰减。
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "LightAttraction",
		meta = (ClampMin = "0", ClampMax = "1"))
	float CampfireBonus = 0.30f;
	// 光源倍率总封顶（手电+篝火叠加不超过此值）。
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "LightAttraction",
		meta = (ClampMin = "1", ClampMax = "2.5"))
	float MaxLightMultiplier = 1.75f;
	// 篝火满额半径（cm）：此内篝火加成满额（约取暖半径
	// WarmRadius 700 的内圈，贴着火烤才最显眼）。
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "LightAttraction|Campfire",
		meta = (ClampMin = "0"))
	float CampfireFullRadius = 400.f;
	// 篝火衰减外半径（cm）：此外篝火加成为 0（火光照不到
	// 的地方不暴露；须大于 FullRadius，填反时按满额处理防除零）。
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "LightAttraction|Campfire",
		meta = (ClampMin = "0"))
	float CampfireOuterRadius = 1200.f;
	// 黄昏/黎明低光照时段加成系数（入夜前/黎明后各 1 游戏
	// 小时）：0=只认全夜，1=低光照与全夜同等暴露。
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "LightAttraction",
		meta = (ClampMin = "0", ClampMax = "1"))
	float ShoulderFactor = 0.5f;
	// 关卡无昼夜 Actor 时是否按夜间算（测试关卡验证用；
	// 正式关卡有昼夜系统，此开关不生效，仿 ALDFlare 口径）。
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "LightAttraction")
	bool bAssumeNightWhenNoDayNight = false;

	// ---- 评估节奏（手机架构）----
	// 常规评估间隔（秒）：1Hz。手电开关有即时刷新通道，
	// 本定时器主要管篝火/昼夜变化与位移后的篝火重扫。
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "LightAttraction|Perf",
		meta = (ClampMin = "0.2", ClampMax = "5"))
	float EvaluateIntervalSeconds = 1.f;
	// 流畅档/热降级时评估间隔（秒）：降频静默执行，
	// 暴露判定最多晚一拍，不弹窗。
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "LightAttraction|Perf",
		meta = (ClampMin = "0.2", ClampMax = "10"))
	float ReducedEvaluateIntervalSeconds = 2.f;
	// 篝火列表重扫位移门（cm）：主角自上次扫描位移超此值
	// 才重扫全图篝火；静止/小范围活动只读缓存。
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "LightAttraction|Perf",
		meta = (ClampMin = "0"))
	float CampfireRescanMoveDistance = 400.f;
	// 篝火列表重扫最长间隔（秒）：静止时新点燃的既有篝火
	// 靠缓存 IsLit 即时感知，此值只兜底新生成/销毁的篝火。
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "LightAttraction|Perf",
		meta = (ClampMin = "1"))
	float CampfireRescanIntervalSeconds = 10.f;
	// Toast 冷却（秒）：暴露上升沿提示的最小间隔，防
	// 反复开关手电刷屏；首次触发不受冷却限制。
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "LightAttraction",
		meta = (ClampMin = "0"))
	float ToastCooldownSeconds = 240.f;

	UPROPERTY(BlueprintAssignable, Category = "LightAttraction")
	FOnLDLightAttractionMessage OnLightAttractionMessage;
	UPROPERTY(BlueprintAssignable, Category = "LightAttraction")
	FOnLDLightExposureChanged OnLightExposureChanged;

	// 当前光源感知倍率（感染者 AI 乘视距用，读缓存纯查询；
	// 无暴露恒 1.0，见文件头叠加口径）。
	UFUNCTION(BlueprintPure, Category = "LightAttraction")
	float GetLightPerceptionMultiplier() const { return CachedLightMultiplier; }
	// 是否正处于光源暴露（倍率超 1.02，篝火衰减边缘的
	// 微小加成不算暴露、不弹 Toast）。
	UFUNCTION(BlueprintPure, Category = "LightAttraction")
	bool IsLightExposed() const { return bExposed; }
	UFUNCTION(BlueprintPure, Category = "LightAttraction")
	ELDLightExposureSource GetExposureSource() const { return ExposureSource; }
	// 立即重算一次暴露（手电开关时主角调用，开灯当拍
	// 生效；也可供蓝图在点燃篝火等事件后主动刷新）。
	UFUNCTION(BlueprintCallable, Category = "LightAttraction")
	void RefreshExposure();

private:
	// 评估一拍：昼夜系数 x (手电加成 + 篝火加成) -> 缓存
	// 倍率/暴露状态，上升沿按冷却弹 Toast，末尾按画质档/
	// 热降级对齐定时器间隔。bSuppressToast 供 BeginPlay
	// 首拍用（开局手电已开不弹，见文件头）。
	void Evaluate(bool bSuppressToast);
	// 当前应使用的评估间隔：流畅档或热降级步数 >0 时降频。
	float DesiredEvaluateInterval() const;
	// 定时器间隔对齐（仿 ULDWetnessComponent::EnsureTimerInterval：
	// 间隔没变且定时器有效则不动，防每拍重置相位）。
	void EnsureTimerInterval(float IntervalSeconds);
	// 篝火加成衰减系数 0~1（取最近点燃篝火的衰减最大值；
	// 位移门/间隔门决定是否先重扫篝火列表）。
	float ComputeCampfireFalloff01(const FVector& OwnerLocation, double NowSeconds);
	// 烛光原始加成 0..0.10（多台点燃烛台取 max 不叠加；
	// 与篝火共用同一位移门/间隔门重扫时机，不新增扫描
	// 频率，Docs/CandleStand.md §3 最小接法）。
	float ComputeCandleBonus(const FVector& OwnerLocation, double NowSeconds);
	// 窑火原始加成 0..0.15（v41，多座闷烧土窑取 max 不叠
	// 加；ALDKiln::GetLightAttractionBonusAt 自带距离衰减，
	// 与篝火共用同一重扫门，Docs/Kiln.md 光源吸引节）。
	float ComputeKilnBonus(const FVector& OwnerLocation, double NowSeconds);
	// 熏肉烟火原始加成 0..0.20（v41，多座熏制中熏肉架取
	// max 不叠加；ALDSmokehouse::GetSmokeAttractionBonusAt
	// 自带距离衰减，与篝火共用同一重扫门，
	// Docs/Smokehouse.md §5.7）。
	float ComputeSmokehouseBonus(const FVector& OwnerLocation, double NowSeconds);
	// 玻璃工坊炉火原始加成 0..0.18（v44，多座烧制中工坊
	// 取 max 不叠加；ALDGlassworks::GetLightAttractionBonusAt
	// 自带 200..750cm 距离衰减，雨天半速/酸雨破损暂停炉
	// 火未熄加成照常，与篝火共用同一重扫门，
	// Docs/Glassworks.md 集成清单第 5 项）。
	float ComputeGlassworksBonus(const FVector& OwnerLocation, double NowSeconds);
	// 榨油坊油脂气味原始加成 0..0.06（v45，多座压榨中
	// 榨油坊取 max 不叠加；ALDOilPress::
	// GetScentAttractionBonusAt 自带 150..500cm 距离衰
	// 减，酸雨/破损暂停油料在槽气味照常，与篝火共用同
	// 一重扫门；与光源各列取 max 不叠加，0.06 恒弱于明
	// 火、只在无火夜里贴坊压榨时成立，Docs/OilPress.md
	// 气味吸引节）。
	float ComputeOilPressScentBonus(const FVector& OwnerLocation, double NowSeconds);
	// 陶器坊窑火原始加成 0..0.15（v46，多座烧制中陶器
	// 坊取 max 不叠加；ALDPottery::GetLightAttractionBonusAt
	// 自带距离衰减，雨天半速/酸雨破损暂停窑火未熄加成
	// 照常，与篝火共用同一重扫门，Docs/Pottery.md）。
	float ComputePotteryBonus(const FVector& OwnerLocation, double NowSeconds);
	// 蒸馏器炉火原始加成 0..0.16（v51，多座蒸馏中蒸馏器
	// 取 max 不叠加；ALDStill::GetLightAttractionBonusAt
	// 自带距离衰减，酸雨/破损暂停炉火未熄加成照常，与
	// 篝火共用同一重扫门，Docs/Still.md）。
	float ComputeStillBonus(const FVector& OwnerLocation, double NowSeconds);
	// 昼夜暴露系数：全夜 1 / 低光照时段 ShoulderFactor / 白天 0。
	float ComputeNightFactor01();

	float CachedLightMultiplier = 1.f;
	bool bExposed = false;
	ELDLightExposureSource ExposureSource = ELDLightExposureSource::None;
	// 上次 Toast 的世界时间（秒；初值远古，首次触发必弹）。
	double LastToastTimeSeconds = -100000.0;
	// 昼夜系统弱引用缓存（失效自动重找，仿 ALDFlare 口径，
	// 不每拍 GetActorOfClass 全场扫描）。
	TWeakObjectPtr<ALDDayNightCycle> CachedDayNight;
	// 篝火弱引用缓存 + 上次扫描位置/时间（位移门判定）。
	TArray<TWeakObjectPtr<ALDCampfire>> CachedCampfires;
	// 烛台弱引用缓存（与篝火同一重扫门，见 ComputeCandleBonus）。
	TArray<TWeakObjectPtr<ALDCandleStand>> CachedCandleStands;
	// 土窑/熏肉架弱引用缓存（v41，与篝火同一重扫门）。
	TArray<TWeakObjectPtr<ALDKiln>> CachedKilns;
	TArray<TWeakObjectPtr<ALDSmokehouse>> CachedSmokehouses;
	// 玻璃工坊弱引用缓存（v44，与篝火同一重扫门）。
	TArray<TWeakObjectPtr<ALDGlassworks>> CachedGlassworks;
	// 榨油坊弱引用缓存（v45，与篝火同一重扫门）。
	TArray<TWeakObjectPtr<ALDOilPress>> CachedOilPresses;
	// 陶器坊弱引用缓存（v46，与篝火同一重扫门）。
	TArray<TWeakObjectPtr<ALDPottery>> CachedPotteries;
	// 蒸馏器弱引用缓存（v51，与篝火同一重扫门）。
	TArray<TWeakObjectPtr<ALDStill>> CachedStills;
	FVector LastCampfireScanLocation = FVector::ZeroVector;
	double LastCampfireScanTimeSeconds = -100000.0;
	bool bHasCampfireScan = false;
	FTimerHandle EvaluateTimer;
	float CurrentTimerInterval = 0.f;
};

#pragma once
#include "CoreMinimal.h"
#include "Components/ActorComponent.h"
#include "GameFramework/Actor.h" // AActor（命中钩子目标参数）
#include "TimerManager.h"
#include "Systems/LDItemTypes.h" // FLDItemAmount（涂覆造价返回）
#include "LDAmmoCoatingComponent.generated.h"

// ============================================================================
// 弹药/武器涂层（2027-01-01 涂层线）：毒 / 燃烧 / 麻痹三选一限时附着。
// - 玩法：出门前给当前武器抹一层涂层剂，接下来一段时间内命中感染者
//   附带持续伤害或控制，把「带什么药出门」变成备战决策（对标《明日
//   之后》武器涂层/特殊弹药，只借玩法、数值文案原创）：
//     毒涂层 Venom       —— 命中挂毒 DoT，长时效多次数，清群/磨血；
//     燃烧涂层 Incendiary —— 命中挂更高 DoT，短时效少次数，爆发；
//     麻痹涂层 Paralyzing —— 命中累积硬直 + 减速，控场保命。
// - 绑武器槽不绑武器本体：状态按武器栏槽位存三份（0 近战 / 1 弓 /
//   2 枪，与 ULDCombatComponent::WeaponSlots 同序）。切枪不转移、
//   切回仍在；同槽换另一把武器涂层跟槽走（取舍见 Docs/AmmoCoating.md
//   ——涂层时效最长 3 分钟，为它追踪武器 Actor 生命周期不划算）。
//   每槽同时只一种涂层：同槽再涂新种类直接覆盖旧的（不返还），
//   同种再涂把剩余时间/次数刷新到满（取较大值不累加，防囤积）。
// - 双上限先到为准：持续时间与剩余命中次数任一耗尽即失效。
//   次数只在涂层效果真正结算到存活感染者身上时扣（打空、打尸体、
//   打野生动物/NPC 不扣），霰弹一发多弹丸由主线按「一次攻击动作
//   调一次钩子」口径防一发耗光（见 Docs 集成清单）。
// - 效果走现成接口、无新状态系统：感染者无中毒/燃烧/麻痹状态接口
//   （已 grep 确认），毒/燃烧组装 FLDDamageInfo 交目标
//   ULDDamageReceiverComponent::ApplyDamageInfo 的 DoT 字段结算
//   （DamageType 分别 Spit/Fire 吃对应抗性；DoT 跳伤类型在受击
//   组件内写死 Spit，燃烧跳伤同样按 Spit 抗性结算——已知局限见
//   Docs）；麻痹走 StaggerPower 硬直累积 + 直接改
//   CharacterMovement MaxWalkSpeed 减速（与尖刺陷阱 ALDSpikeTrap
//   同口径：恢复只在当前速度仍约等于本组件设下值时执行，外部改速
//   不覆盖）。Boss 折算：DoT 每秒伤害打折且持续封顶、麻痹只减速
//   不给硬直值（Boss 硬直阈值 400 本就难触发，涂层不做硬直捷径）。
// - 涂覆不扣物：本组件只报造价（GetCoatingCost）与接受「已扣确认」
//   （ApplyCoatingAfterConsume），扣背包归主线（与物品表/制作配方
//   同批集成）；涂层剂物品 VenomCoating / IncendiaryCoating /
//   ParalyzingCoating 尚未登记物品表，为建议新增（见 Docs）。
// - 手机架构：无 Tick。仅在有涂层生效或有减速未恢复时跑 1Hz 定时器
//   （到期清理 + 减速恢复 + 死亡清涂层），全清即停表零轮询；
//   DoT 跳伤复用受击组件既有 0.5s 定时器，本组件不另开持续结算；
//   同时减速目标上限 MaxSlowedTargets，池友好、并发有界。
// - 存档：涂层最长 3 分钟，不进存档、不升存档版本——读档/重生后
//   涂层清零（药效过了），与餐食增益同口径；主线读档/重生调
//   ClearAllCoatings 兜底，死亡由 1Hz 拍检测生存组件自动清。
// - 只挂主角（玩家）：感染者/NPC 不挂本组件。
// ⚠️ 未编译验证（本机无 UE 环境），数值均为骨架值待真机手玩调。
// ============================================================================

// 涂层种类。None 仅作无涂层/查询失败返回值。
UENUM(BlueprintType)
enum class ELDAmmoCoatingKind : uint8
{
	None       UMETA(DisplayName = "无"),
	Venom      UMETA(DisplayName = "毒涂层"),   // 毒 DoT：长时效、多次数
	Incendiary UMETA(DisplayName = "燃烧涂层"), // 燃烧 DoT：短时效、少次数、高每秒
	Paralyzing UMETA(DisplayName = "麻痹涂层")  // 硬直累积 + 减速
};

// 一种涂层的静态数值（骨架值，真机手玩后调；推导见 Docs/AmmoCoating.md）。
// 武器基础伤害现为 20~45、普通感染者硬直阈值 30 / Boss 400
// （LDCombatData），涂层单次总收益控制在约半发~一发武器伤害量级。
USTRUCT(BlueprintType)
struct LASTDAWN_API FLDAmmoCoatingDef
{
	GENERATED_BODY()
	// 涂层剂物品 Id（涂覆造价，尚未登记物品表、建议新增，见 Docs）
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "AmmoCoating")
	FName CoatingItemId = NAME_None;
	// 持续时间（秒）与剩余命中次数上限，双上限先到为准
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "AmmoCoating", meta = (ClampMin = "1"))
	float DurationSeconds = 120.f;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "AmmoCoating", meta = (ClampMin = "1"))
	int32 MaxCharges = 8;
	// 命中即时伤害（>0 必须：受击组件 BaseDamage<=0 直接返回、
	// DoT 不登记；麻痹取 1 只作结算载体，收益在硬直/减速）
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "AmmoCoating", meta = (ClampMin = "0.1"))
	float InstantDamage = 2.f;
	// 持续伤害（毒/燃烧）：每秒伤害与持续秒数；0 = 无 DoT（麻痹）。
	// 受击组件只保留最强一份 DoT，同 DPS 刷新时长、更弱不覆盖。
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "AmmoCoating", meta = (ClampMin = "0"))
	float DamagePerSecond = 0.f;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "AmmoCoating", meta = (ClampMin = "0"))
	float DotDurationSeconds = 0.f;
	// Boss 折算：DoT 每秒倍率与持续封顶（秒）；封顶 <=0 表示不封顶
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "AmmoCoating", meta = (ClampMin = "0", ClampMax = "1"))
	float BossDamagePerSecondMultiplier = 0.5f;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "AmmoCoating", meta = (ClampMin = "0"))
	float BossDotDurationCapSeconds = 0.f;
	// 麻痹：单次硬直值（普通感染者阈值 30，两击触发硬直；Boss
	// 恒不给硬直值，见文件头）与减速倍率/时长（Boss 另档更弱更短）
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "AmmoCoating", meta = (ClampMin = "0"))
	float StaggerPower = 0.f;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "AmmoCoating", meta = (ClampMin = "0.05", ClampMax = "1"))
	float SlowMultiplier = 1.f;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "AmmoCoating", meta = (ClampMin = "0"))
	float SlowDurationSeconds = 0.f;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "AmmoCoating", meta = (ClampMin = "0.05", ClampMax = "1"))
	float BossSlowMultiplier = 1.f;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "AmmoCoating", meta = (ClampMin = "0"))
	float BossSlowDurationSeconds = 0.f;
};

// 一槽涂层的当前状态（HUD 小字/图标用，按值返回无开销顾虑）。
// Kind=None 表示该槽无涂层（或已过期，查询时惰性判定）。
USTRUCT(BlueprintType)
struct LASTDAWN_API FLDAmmoCoatingState
{
	GENERATED_BODY()
	UPROPERTY(BlueprintReadOnly, Category = "AmmoCoating") int32 WeaponSlot = -1;
	UPROPERTY(BlueprintReadOnly, Category = "AmmoCoating") ELDAmmoCoatingKind Kind = ELDAmmoCoatingKind::None;
	UPROPERTY(BlueprintReadOnly, Category = "AmmoCoating") float RemainingSeconds = 0.f;
	UPROPERTY(BlueprintReadOnly, Category = "AmmoCoating") float TotalSeconds = 0.f;
	UPROPERTY(BlueprintReadOnly, Category = "AmmoCoating") int32 RemainingCharges = 0;
	UPROPERTY(BlueprintReadOnly, Category = "AmmoCoating") int32 TotalCharges = 0;
};

// 涂层状态变化（涂覆/覆盖/命中扣次数/次数耗尽/清空都发）：
// HUD 事件驱动刷新小字与图标，不轮询、不弹窗。
DECLARE_DYNAMIC_MULTICAST_DELEGATE_ThreeParams(FOnLDAmmoCoatingChanged, int32, WeaponSlot, ELDAmmoCoatingKind, Kind, int32, RemainingCharges);
// 涂层自然到期（时间耗尽才广播；次数耗尽/覆盖/死亡清走 Changed）。
DECLARE_DYNAMIC_MULTICAST_DELEGATE_TwoParams(FOnLDAmmoCoatingExpired, int32, WeaponSlot, ELDAmmoCoatingKind, Kind);

UCLASS(ClassGroup = (LastDawn), meta = (BlueprintSpawnableComponent))
class LASTDAWN_API ULDAmmoCoatingComponent : public UActorComponent
{
	GENERATED_BODY()
public:
	ULDAmmoCoatingComponent();
	virtual void EndPlay(const EEndPlayReason::Type EndPlayReason) override;

	// 武器栏槽位数（0 近战 / 1 弓 / 2 枪，与战斗组件 WeaponSlots
	// 同序；战斗组件蓝图改槽数时主线须同步改此常量并知会本线）
	static constexpr int32 MaxWeaponSlots = 3;
	// 同时被麻痹减速的目标上限（并发有界、池友好；超限时新命中
	// 仍给硬直值，只是不再新增减速登记）
	static constexpr int32 MaxSlowedTargets = 8;

	// ---- 三种涂层数值（默认骨架值见构造，推导见 Docs）----
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "AmmoCoating|Def")
	FLDAmmoCoatingDef VenomDef;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "AmmoCoating|Def")
	FLDAmmoCoatingDef IncendiaryDef;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "AmmoCoating|Def")
	FLDAmmoCoatingDef ParalyzingDef;

	UPROPERTY(BlueprintAssignable, Category = "AmmoCoating") FOnLDAmmoCoatingChanged OnCoatingChanged;
	UPROPERTY(BlueprintAssignable, Category = "AmmoCoating") FOnLDAmmoCoatingExpired OnCoatingExpired;

	// ---- 涂覆（不扣物，口径见文件头）----
	// 该涂层的定义；Kind=None 返回 false，OutDef 不保证有效。
	UFUNCTION(BlueprintPure, Category = "AmmoCoating")
	bool GetCoatingDef(ELDAmmoCoatingKind Kind, FLDAmmoCoatingDef& OutDef) const;
	// 涂覆造价（主线先查背包、ConsumeItems 原子扣，扣成再调
	// ApplyCoatingAfterConsume）；Kind=None 返回空数组。
	UFUNCTION(BlueprintPure, Category = "AmmoCoating")
	TArray<FLDItemAmount> GetCoatingCost(ELDAmmoCoatingKind Kind) const;
	// 涂层剂物品 -> 涂层种类（背包选中涂层剂判定用）；非涂层剂
	// 返回 None。与餐食增益 IsMealItem 同口径。
	UFUNCTION(BlueprintPure, Category = "AmmoCoating")
	ELDAmmoCoatingKind CoatingKindForItem(FName ItemId) const;
	// 涂覆预检（不改状态）：种类有效、槽位合法、拥有者存活。
	// OutReason 为中文失败原因（UI 状态行直显），成功时为空。
	// 骑乘/拉弓等守卫归主线入口（与既有攻击守卫对齐，见 Docs），
	// 本组件不判——它不知道主角骑乘状态。
	UFUNCTION(BlueprintPure, Category = "AmmoCoating")
	bool CanApplyCoating(ELDAmmoCoatingKind Kind, int32 WeaponSlot, FString& OutReason) const;
	// 已扣确认后涂覆：主线扣物成功后调用。同槽同种刷新到满（取
	// 较大值不累加），同槽异种覆盖（旧涂层不返还）。预检不过
	// 返回 false 且不改状态——主线须先 CanApplyCoating 再扣物，
	// 避免扣了涂不上（两调用之间状态不变则不会走到这里失败）。
	UFUNCTION(BlueprintCallable, Category = "AmmoCoating")
	bool ApplyCoatingAfterConsume(ELDAmmoCoatingKind Kind, int32 WeaponSlot);
	// 清一槽涂层（卸武器/换武器时主线可选调用；不返还涂层剂）。
	UFUNCTION(BlueprintCallable, Category = "AmmoCoating")
	void ClearCoating(int32 WeaponSlot);
	// 清全部涂层并恢复全部减速（死亡/读档/重生/重置用；
	// 不逐槽广播到期，只逐槽广播 Changed）。
	UFUNCTION(BlueprintCallable, Category = "AmmoCoating")
	void ClearAllCoatings();

	// ---- 命中结算钩子（主线在武器命中感染者时调用）----
	// 一次攻击动作命中调一次（霰弹多弹丸只调一次，见 Docs）；
	// WeaponSlot 为出手武器所在槽。目标非存活感染者（含 Boss）
	// 或该槽无涂层/已过期时返回 false 且不扣次数；效果结算成功
	// 扣 1 次并返回 true，次数耗尽即清该槽涂层。
	UFUNCTION(BlueprintCallable, Category = "AmmoCoating")
	bool OnWeaponHit(AActor* Target, int32 WeaponSlot);
	// 带命中点/方向的版本（击退方向与命中音定位用；涂层本身
	// 不击退，HitDirection 仅透传给受击结算保持口径一致）。
	UFUNCTION(BlueprintCallable, Category = "AmmoCoating")
	bool OnWeaponHitAt(AActor* Target, int32 WeaponSlot,
		const FVector& HitLocation, const FVector& HitDirection);

	// ---- HUD 查询（纯函数，过期惰性判定，不依赖定时器拍）----
	UFUNCTION(BlueprintPure, Category = "AmmoCoating")
	FLDAmmoCoatingState GetCoatingState(int32 WeaponSlot) const;
	// 全部槽状态（恒 MaxWeaponSlots 项，含空槽，下标即槽位）。
	UFUNCTION(BlueprintPure, Category = "AmmoCoating")
	TArray<FLDAmmoCoatingState> GetAllCoatingStates() const;
	UFUNCTION(BlueprintPure, Category = "AmmoCoating")
	bool HasCoating(int32 WeaponSlot) const;
	// 涂层中文名（HUD 小字/Toast 文案用，未知种类返回空）。
	UFUNCTION(BlueprintPure, Category = "AmmoCoating")
	static FText GetCoatingDisplayName(ELDAmmoCoatingKind Kind);

private:
	// 一槽运行时状态。EndTime 用世界时间（秒）存，剩余秒查询时
	// 惰性算，不逐拍递减（与尸体搜刮窗口同口径）。
	struct FSlotState
	{
		ELDAmmoCoatingKind Kind = ELDAmmoCoatingKind::None;
		double EndTime = 0.0;
		float TotalSeconds = 0.f;
		int32 RemainingCharges = 0;
		int32 TotalCharges = 0;
	};
	// 一个被麻痹减速的目标登记（弱引用防目标先销毁；恢复口径
	// 见文件头，与尖刺陷阱同款）。
	struct FSlowEntry
	{
		TWeakObjectPtr<AActor> Target;
		float BaseSpeed = 0.f;
		float AppliedSpeed = 0.f;
		double ExpireTime = 0.0;
	};

	const FLDAmmoCoatingDef* FindDef(ELDAmmoCoatingKind Kind) const;
	bool IsValidSlot(int32 WeaponSlot) const
	{
		return WeaponSlot >= 0 && WeaponSlot < MaxWeaponSlots;
	}
	double NowSeconds() const;
	// 该槽涂层是否仍生效（种类非空、次数>0、未过期）；过期时
	// 顺手清槽并广播（非 const，供命中/定时器路径调用）。
	bool PruneSlotIfExpired(int32 WeaponSlot);
	// 麻痹减速登记/刷新与恢复（目标已登记则只延时不重复打折）。
	void ApplySlow(AActor* Target, float SlowMultiplier, float SlowDurationSeconds);
	void RestoreSlow(const FSlowEntry& Entry);
	// 1Hz 结算拍：到期清理、减速恢复、死亡清涂层。
	void CoatingTimerTick();
	// 按生效集合启停 1Hz 定时器（无涂层且无减速时零轮询）。
	void RefreshTimer();
	bool HasAnyActiveWork() const;

	FSlotState Slots[MaxWeaponSlots];
	TArray<FSlowEntry> SlowedTargets;
	FTimerHandle CoatingTimer;
	static constexpr float CoatingTickInterval = 1.f;
};

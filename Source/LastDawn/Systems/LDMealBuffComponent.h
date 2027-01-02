#pragma once
#include "CoreMinimal.h"
#include "Components/ActorComponent.h"
#include "TimerManager.h"
#include "LDMealBuffComponent.generated.h"

// ============================================================================
// 篝火餐食增益（营地烹饪食谱扩展，2027-01-01）
// - 玩法：在篝火做三道「热乎菜」，吃下给一段限时增益，把篝火从
//   「烤熟就走」变成出门前的备餐决策（对标《明日之后》烹饪增益，
//   只借玩法、数值文案原创）：
//     草药茶 HerbTea    —— 暖胃：持续升体温，夜里/淋雨出门抗寒；
//     营地炖肉 HeartyStew —— 饱腹：饱食/水分衰减减半，长途探索；
//     鱼汤 FishSoup     —— 振奋：体力恢复加快，赶路/连续战斗；
//     发酵酿 FermentedBrew —— 壮行：同振奋倍率、时长更长
//     （发酵桶 World/LDFermentBarrel 480 秒一批酿出，不走
//     篝火配方；与鱼汤振奋共用体力倍率查询、不叠乘）；
//     烈酒 Spirits —— 烈酒暖身：体力恢复 x1.8、300 秒并
//     持续回暖体温（蒸馏器 World/LDStill 精馏产出，不走
//     篝火配方；与壮行/振奋取 max 不叠乘，Docs/Still.md）；
//     奶酪炖肉 CheeseStew —— 饱腹：与营地炖肉同种类同数值
//     （奶酪压制架成品的篝火出口，Docs/CheeseRecipes.md；
//     同种连吃只刷新不叠乘，不另起增益种类）。
//   配方在 ULDCraftingComponent 内置默认表（均绑 Campfire 站），
//   物品在 LDItemTypes 内置默认表（即时回复走物品表 Restore*
//   字段、由既有 UseItemInSlot 结算，本组件只管限时增益部分）。
// - 增益规则：同种增益不叠加层数，再吃同类只把剩余时间刷新到
//   满时长（取较大值，不累加，防囤积刷时长）；不同种可共存
//   （茶+炖肉+鱼汤三增益齐开是出远门前的满配备餐）。
// - 手机架构：无 Tick。仅在有增益生效时跑 1Hz 定时器结算
//   （倒计时 + 暖胃升温），无增益时定时器停、零轮询；饱腹/振奋
//   是纯倍率查询，由 ULDSurvivalComponent 既有 0.25s 降频 Tick
//   在衰减/体力恢复处相乘（与感染值体力倍率同口径），不另开
//   轮询、不持有场景引用，默认均衡档不涨负载。
// - 存档：增益最长 5 分钟，不进存档、不升存档版本——读档/重生
//   后增益消失（热乎劲儿过了），与「现做现吃」语义一致；死亡时
//   1Hz 结算拍检测到生存组件已死即清全部增益。
// - 只挂主角（玩家）：感染者/NPC 不挂本组件。
// ⚠️ 未编译验证（本机无 UE 环境），数值均为骨架值待真机手玩调。
// ============================================================================

// 餐食增益种类。None 仅作查询失败返回值，不入生效列表。
UENUM(BlueprintType)
enum class ELDMealBuffKind : uint8
{
	None        UMETA(DisplayName = "无"),
	Warming     UMETA(DisplayName = "暖胃"), // 草药茶：持续升体温
	Satiating   UMETA(DisplayName = "饱腹"), // 营地炖肉/奶酪炖肉：饱食/水分衰减减半
	Invigorating UMETA(DisplayName = "振奋"), // 鱼汤：体力恢复加快
	Bracing     UMETA(DisplayName = "壮行"), // 发酵酿：同振奋倍率、时长更长
	Fiery       UMETA(DisplayName = "烈酒暖身") // 烈酒：体力恢复 x1.8+回暖体温
};

// 一条生效中的增益（HUD 显示剩余时间用；按值返回小数组无开销顾虑）。
USTRUCT(BlueprintType)
struct LASTDAWN_API FLDActiveMealBuff
{
	GENERATED_BODY()
	UPROPERTY(BlueprintReadOnly) ELDMealBuffKind Kind = ELDMealBuffKind::None;
	UPROPERTY(BlueprintReadOnly) float RemainingSeconds = 0.f;
	UPROPERTY(BlueprintReadOnly) float TotalSeconds = 0.f;
};

// 增益开始/刷新：种类 + 本次满时长。HUD/Toast 绑它提示，不轮询。
DECLARE_DYNAMIC_MULTICAST_DELEGATE_TwoParams(FOnLDMealBuffStarted, ELDMealBuffKind, Kind, float, DurationSeconds);
// 增益到期（自然结束才广播；死亡清增益走 OnMealBuffsChanged 统一刷新）。
DECLARE_DYNAMIC_MULTICAST_DELEGATE_OneParam(FOnLDMealBuffExpired, ELDMealBuffKind, Kind);
// 生效集合变化（开始/到期/清空都发）：HUD 增益条事件驱动刷新。
DECLARE_DYNAMIC_MULTICAST_DELEGATE(FOnLDMealBuffsChanged);

UCLASS(ClassGroup = (LastDawn), meta = (BlueprintSpawnableComponent))
class LASTDAWN_API ULDMealBuffComponent : public UActorComponent
{
	GENERATED_BODY()
public:
	ULDMealBuffComponent();
	virtual void EndPlay(const EEndPlayReason::Type EndPlayReason) override;

	// ---- 增益强度（骨架数值，真机手玩后调）----
	// 暖胃每秒升体温：0.02/s 约抵夜里降温（0.03/s）的三分之二，
	// 淋雨（夜+雨 0.07/s）仍净降温——茶是抗寒不是免疫失温；
	// 体温高于舒适上限时不再升（防喝茶喝到过热，与篝火升温同口径）。
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "MealBuff", meta = (ClampMin = "0"))
	float WarmingPerSecond = 0.02f;
	// 饱腹：饱食/水分衰减倍率（0.5 = 衰减减半）。
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "MealBuff", meta = (ClampMin = "0.05", ClampMax = "1"))
	float SatiatingDecayMultiplier = 0.5f;
	// 振奋：体力恢复倍率（与感染值体力倍率相乘，轻度感染 0.7
	// 时喝鱼汤约回到 1.12，病中赶路仍有代价）。
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "MealBuff", meta = (ClampMin = "1"))
	float InvigoratingStaminaMultiplier = 1.6f;
	// 烈酒暖身：体力恢复倍率（强于振奋/壮行 1.6；与振奋/
	// 壮行共存时取 max 不叠乘，见 GetStaminaRegenMultiplier）。
	// 回暖体温复用 WarmingPerSecond（同暖胃口径，舒适上限封顶）。
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "MealBuff", meta = (ClampMin = "1"))
	float SpiritsStaminaMultiplier = 1.8f;

	// ---- 三道菜时长（秒；配方/物品登记见文件头）----
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "MealBuff|Duration", meta = (ClampMin = "1"))
	float HerbTeaDurationSeconds = 180.f;    // 草药茶 3 分钟
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "MealBuff|Duration", meta = (ClampMin = "1"))
	float HeartyStewDurationSeconds = 300.f; // 营地炖肉 5 分钟
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "MealBuff|Duration", meta = (ClampMin = "1"))
	float FishSoupDurationSeconds = 240.f;   // 鱼汤 4 分钟
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "MealBuff|Duration", meta = (ClampMin = "1"))
	float FermentedBrewDurationSeconds = 360.f; // 发酵酿 6 分钟（酿造耗时换长效）
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "MealBuff|Duration", meta = (ClampMin = "1"))
	float CheeseStewDurationSeconds = 300.f; // 奶酪炖肉 5 分钟（饱腹，与营地炖肉同长不超模）
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "MealBuff|Duration", meta = (ClampMin = "1"))
	float SpiritsDurationSeconds = 300.f; // 烈酒 5 分钟（烈酒暖身，蒸馏耗时换强效）

	UPROPERTY(BlueprintAssignable, Category = "MealBuff") FOnLDMealBuffStarted OnMealBuffStarted;
	UPROPERTY(BlueprintAssignable, Category = "MealBuff") FOnLDMealBuffExpired OnMealBuffExpired;
	UPROPERTY(BlueprintAssignable, Category = "MealBuff") FOnLDMealBuffsChanged OnMealBuffsChanged;

	// 该物品是否为带增益的餐食（背包 UseItemInSlot 判定用，
	// 与感染组件 IsAntiInfectionItem 同口径）。
	UFUNCTION(BlueprintPure, Category = "MealBuff")
	bool IsMealItem(FName ItemId) const;
	// 餐食被吃下时调用（UseItemInSlot 扣格、结算即时回复后并列
	// 调用）：非餐食返回 false 且不改状态；餐食返回 true 并
	// 开始/刷新对应增益。
	UFUNCTION(BlueprintCallable, Category = "MealBuff")
	bool NotifyItemConsumed(FName ItemId);
	// 直接给一种增益（蓝图/任务奖励用）；DurationSeconds<=0 用
	// 该种类默认时长。Kind=None 无动作。
	UFUNCTION(BlueprintCallable, Category = "MealBuff")
	void ApplyBuff(ELDMealBuffKind Kind, float DurationSeconds = 0.f);
	// 清全部增益并停定时器（死亡/重置用；不逐条广播到期）。
	UFUNCTION(BlueprintCallable, Category = "MealBuff")
	void ClearAllBuffs();

	UFUNCTION(BlueprintPure, Category = "MealBuff")
	bool HasBuff(ELDMealBuffKind Kind) const;
	// 剩余秒数；未生效返回 0。
	UFUNCTION(BlueprintPure, Category = "MealBuff")
	float GetRemainingSeconds(ELDMealBuffKind Kind) const;
	UFUNCTION(BlueprintPure, Category = "MealBuff")
	TArray<FLDActiveMealBuff> GetActiveBuffs() const { return ActiveBuffs; }
	// 增益中文名（Toast/HUD 文案用，未知种类返回空）。
	UFUNCTION(BlueprintPure, Category = "MealBuff")
	static FText GetBuffDisplayName(ELDMealBuffKind Kind);
	// 来源餐食中文名（Toast 文案「草药茶·暖胃」用，与
	// GetBuffDisplayName 同口径由组件出名，HUD 不另编映射；
	// 未知种类返回空）。
	UFUNCTION(BlueprintPure, Category = "MealBuff")
	static FText GetMealDisplayName(ELDMealBuffKind Kind);

	// ---- 倍率查询（生存组件既有降频 Tick 相乘，纯函数无副作用）----
	UFUNCTION(BlueprintPure, Category = "MealBuff")
	float GetFoodWaterDecayMultiplier() const
	{
		return HasBuff(ELDMealBuffKind::Satiating) ? SatiatingDecayMultiplier : 1.f;
	}
	UFUNCTION(BlueprintPure, Category = "MealBuff")
	float GetStaminaRegenMultiplier() const
	{
		// 烈酒暖身 x1.8 优先（与振奋/壮行取 max 不叠乘）
		if (HasBuff(ELDMealBuffKind::Fiery))
		{
			return SpiritsStaminaMultiplier;
		}
		return (HasBuff(ELDMealBuffKind::Invigorating)
			|| HasBuff(ELDMealBuffKind::Bracing))
			? InvigoratingStaminaMultiplier : 1.f;
	}

private:
	// 物品 Id -> 增益种类/默认时长（未知物品返回 None）。
	ELDMealBuffKind MealKindForItem(FName ItemId, float& OutDurationSeconds) const;
	float DefaultDurationForKind(ELDMealBuffKind Kind) const;
	// 1Hz 结算拍：倒计时、暖胃升温、到期移除、死亡清增益。
	void BuffTimerTick();
	// 按生效集合启停 1Hz 定时器（无增益零轮询）。
	void RefreshTimer();

	TArray<FLDActiveMealBuff> ActiveBuffs;
	FTimerHandle BuffTimer;
	static constexpr float BuffTickInterval = 1.f;
};

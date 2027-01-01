#pragma once
#include "CoreMinimal.h"
#include "Components/ActorComponent.h"
#include "Combat/LDCombatTypes.h"
#include "LDSurvivalComponent.h" // ELDDamageSource（伤害来源分类）
#include "GameFramework/Actor.h"
#include "TimerManager.h"
#include "LDDamageReceiverComponent.generated.h"

class ULDSurvivalComponent;
class ALDObjectPool;
class ALDLootDrop;

// 受击结算：弱点倍率、类型抗性、硬直累积、击退、DoT、死亡掉落。
// 挂在感染者/Boss/玩家身上；最终扣血转发给现有 ULDSurvivalComponent（不重复造血条）。
// 无生存组件时用自带血量（可破坏建筑件等）。
// 手机口径：无 Tick（DoT/硬直恢复走定时器），受击表现节流（霰弹多发只播一次反应）。
// const 结构体引用参数：与引擎 FComponentHitSignature 的 const FHitResult& 同类用法，保留不改（改按值会动所有绑定签名）
DECLARE_DYNAMIC_MULTICAST_DELEGATE_TwoParams(FOnLDCombatDamaged, float, FinalDamage, const FLDDamageInfo&, Info);
DECLARE_DYNAMIC_MULTICAST_DELEGATE(FOnLDCombatStagger);
DECLARE_DYNAMIC_MULTICAST_DELEGATE_OneParam(FOnLDCombatDeath, AActor*, Killer);

UCLASS(ClassGroup = (LastDawn), meta = (BlueprintSpawnableComponent))
class LASTDAWN_API ULDDamageReceiverComponent : public UActorComponent
{
	GENERATED_BODY()
public:
	ULDDamageReceiverComponent();

	// 弱点/部位倍率（感染者由 ULDInfectedData 灌入；玩家默认 1 不吃爆头加成）
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Combat|Hit") float HeadWeaknessMultiplier = 2.5f;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Combat|Hit") float LimbMultiplier = 0.6f;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Combat|Hit") TMap<ELDDamageType, float> Resistances;
	// 硬直：累积 StaggerPower 达阈值触发，期间 IsStaggered() 为真（AI/攻击应被打断）
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Combat|Hit") float StaggerThreshold = 30.f;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Combat|Hit") float StaggerDuration = 0.8f;
	// 硬直累积衰减（每秒），避免隔很久的几下凑出硬直
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Combat|Hit") float StaggerDecayPerSec = 6.f;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Combat|Hit", meta = (ClampMin = "0.0", ClampMax = "1.0")) float KnockbackResistance = 0.f;
	// 受击表现节流：两次 OnDamaged 广播最小间隔（秒），扣血不受影响
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Combat|Hit") float HitReactionMinInterval = 0.08f;

	// 无生存组件时的自带血量
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Combat|Health") float FallbackMaxHealth = 100.f;
	UPROPERTY(BlueprintReadOnly, Category = "Combat|Health") float FallbackHealth = 100.f;

	// 死亡掉落（走对象池生成 ALDLootDrop；Pool 为空则直接 Spawn，骨架期可用）
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Combat|Loot") TArray<FLDLootEntry> LootTable;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Combat|Loot") TSubclassOf<ALDLootDrop> LootDropClass;
	UPROPERTY(BlueprintReadWrite, Category = "Combat|Loot") ALDObjectPool* ObjectPool = nullptr;

	UPROPERTY(BlueprintAssignable, Category = "Combat") FOnLDCombatDamaged OnDamaged;
	UPROPERTY(BlueprintAssignable, Category = "Combat") FOnLDCombatStagger OnStagger;
	UPROPERTY(BlueprintAssignable, Category = "Combat") FOnLDCombatDeath OnCombatDeath;

	// 结算一次伤害，返回实际扣血量（0 = 已死/免疫）
	UFUNCTION(BlueprintCallable, Category = "Combat") float ApplyDamageInfo(const FLDDamageInfo& Info);

	// 按 Instigator + DamageType 分类伤害来源（死亡死因用），只认
	// 现有数据真能区分的：Boss/感染者种类（夜里加「夜里的」前缀，
	// 夜袭与野外夜行无标记可分、不冒充夜袭）/毒液/武器种类/环境；
	// Instigator 为空且非环境类型记 Unknown，不编造。
	static void ClassifyDamageSource(const FLDDamageInfo& Info,
		ELDDamageSource& OutSource, FString& OutDetail);
	// 感染者显示名（种类名，夜里带前缀）；非感染者返回空串。
	// 感染者/Boss 直扣路径与 ClassifyDamageSource 共用一份命名。
	static FString InfectedDisplayName(AActor* Instigator);

	// 无受击组件旧目标的直扣兜底（武器/投射物/种类技能/Boss 技能
	// 共用）：保持旧直扣口径（不吃弱点/抗性/硬直），但补齐两件
	// 旧分支缺的：①带来源扣血（死因可追溯）；②武器命中音效
	// PlayCombatHit（目标是玩家时不播——玩家挨打走 PlayPlayerHurt，
	// 与 ApplyDamageInfo 同口径；DoT 跳伤不播）。目标已死/伤害
	// <=0/无生存组件时静默返回 false，不误播。无音频资产时
	// 管理器内部静默。
	static bool ApplyDamageWithoutReceiver(AActor* Target,
		const FLDDamageInfo& Info);
	UFUNCTION(BlueprintPure, Category = "Combat") bool IsAlive() const;
	UFUNCTION(BlueprintPure, Category = "Combat") bool IsStaggered() const { return bStaggered; }
	UFUNCTION(BlueprintPure, Category = "Combat") float GetHealthFraction() const;
	// 对象池复用前重置（清硬直/DoT/死亡标记，血量由调用方 RestoreFull）
	UFUNCTION(BlueprintCallable, Category = "Combat") void ResetForPool();

protected:
	virtual void BeginPlay() override;

private:
	ULDSurvivalComponent* Survival = nullptr;
	bool bDead = false;
	bool bStaggered = false;
	float StaggerAccumulated = 0.f;
	float LastStaggerHitTime = -100.f;
	float LastReactionTime = -100.f;
	AActor* LastInstigator = nullptr;

	// DoT 状态（只保留最强一份，避免叠毒刷屏扣血；新毒更强则覆盖）
	float DotPerSecond = 0.f;
	float DotRemaining = 0.f;
	FTimerHandle DotTimer;
	FTimerHandle StaggerTimer;

	void HandleDeath(AActor* Killer);
	void SpawnLoot();
	void DotTick();
	void EndStagger();
};

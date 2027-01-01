#pragma once
#include "CoreMinimal.h"
#include "LDInfectedCharacter.h"
#include "Combat/LDCombatTypes.h"
#include "TimerManager.h"
#include "LDBossCharacter.generated.h"

class ULDBossData;
class ULDInfectedData;
class ALDObjectPool;
class ALDProjectile;
class ULDDamageReceiverComponent;
class ALDBloodMoonManager;

// Boss 骨架：继承现有 ALDInfectedCharacter（复用生存组件/AI 控制器），
// 数据驱动阶段切换（血量阈值）+ 技能模式（冲锋/重击/召唤/喷吐弹幕，带前摇预警）。
// 技能名与 FLDBossPhaseConfig::UnlockedSkills 对应：Charge / Slam / Summon / SpitBarrage。
// 手机口径：0.2s 降频 Tick 只查阶段与技能冷却；召唤小怪走对象池且有同屏上限意识
// （召唤数由配置控制，夜袭管理器 MaxAlive 之外额外召唤需谨慎，见 README）。
DECLARE_DYNAMIC_MULTICAST_DELEGATE_TwoParams(FOnLDBossPhaseChanged, int32, PhaseIndex, int32, TotalPhases);
DECLARE_DYNAMIC_MULTICAST_DELEGATE_OneParam(FOnLDBossSkillTelegraph, FName, SkillName);
DECLARE_DYNAMIC_MULTICAST_DELEGATE(FOnLDBossDefeated);
// 血量变化（Boss 血条 HUD 用）：扣血结算在 ULDDamageReceiverComponent/
// ULDSurvivalComponent，本类没有结算入口，故在既有 0.2s 降频 Tick 里
// 脏比较后广播（变化才发、防重复，见 BroadcastHealthIfChanged）；
// ResetForRaid 回满与死亡归零强制广播一次。最迟延迟一个 Tick 间隔
// （0.2s），血条表现可接受，不为此新增 Tick/轮询。
DECLARE_DYNAMIC_MULTICAST_DELEGATE_TwoParams(FOnLDBossHealthChanged, float, Health, float, MaxHealth);

UCLASS(Blueprintable)
class LASTDAWN_API ALDBossCharacter : public ALDInfectedCharacter
{
	GENERATED_BODY()
public:
	ALDBossCharacter();

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Boss") ULDBossData* Data = nullptr;
	UPROPERTY(BlueprintReadWrite, Category = "Boss") ALDObjectPool* ObjectPool = nullptr;
	// 召唤小怪的种类数据与类（走对象池）
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Boss|Summon") ULDInfectedData* SummonSpeciesData = nullptr;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Boss|Summon") TSubclassOf<ALDInfectedCharacter> SummonClass;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Boss|Skills") TSubclassOf<ALDProjectile> SpitProjectileClass;

	UPROPERTY(BlueprintReadOnly, Category = "Boss") int32 CurrentPhaseIndex = 0;

	UPROPERTY(BlueprintAssignable, Category = "Boss") FOnLDBossPhaseChanged OnPhaseChanged;
	// 技能前摇开始（播预警圈/音效/动画，给玩家躲避窗口）
	UPROPERTY(BlueprintAssignable, Category = "Boss") FOnLDBossSkillTelegraph OnSkillTelegraph;
	UPROPERTY(BlueprintAssignable, Category = "Boss") FOnLDBossDefeated OnBossDefeated;
	UPROPERTY(BlueprintAssignable, Category = "Boss") FOnLDBossHealthChanged OnHealthChanged;

	// 血条 HUD 只读口（初始拉取/刷新用；增量走 OnHealthChanged）。
	// 血量真值在继承来的 Survival 组件，这里只转发不另存一份。
	UFUNCTION(BlueprintPure, Category = "Boss") float GetBossHealth() const;
	UFUNCTION(BlueprintPure, Category = "Boss") float GetBossMaxHealth() const;
	UFUNCTION(BlueprintPure, Category = "Boss") float GetBossHealthFraction() const;
	// 显示名：Data->DisplayName，未配数据/空名时回退「首领级感染者」。
	UFUNCTION(BlueprintPure, Category = "Boss") FText GetBossDisplayName() const;
	UFUNCTION(BlueprintPure, Category = "Boss") int32 GetTotalPhases() const;

	// 夜袭刷出/池复用时调用：灌数值、回满血、回第一阶段
	UFUNCTION(BlueprintCallable, Category = "Boss") void ResetForRaid();
	virtual void Tick(float DeltaSeconds) override;
	virtual void BeginPlay() override;

private:
	ULDDamageReceiverComponent* Receiver = nullptr;
	float NextSkillTime = 0.f;
	FName PendingSkill = NAME_None;
	FTimerHandle SkillTimer;
	bool bDefeatedFired = false;
	bool bCharging = false;
	float ChargeEndTime = 0.f;
	bool bChargeHitDone = false;
	// 血月管理器缓存（召唤小怪精英选种用，口径同刷怪导演/
	// 夜袭管理器）：弱指针 + 失效后 5s 节流重发现，只在召唤
	// 施法时查，不新增 Tick/轮询；找不到恒非精英、不崩。
	TWeakObjectPtr<ALDBloodMoonManager> BloodMoon;
	double LastBloodMoonSearchTime = -100.0;
	// 上次已广播的血量（防重复广播的脏比较基准，-1=从未广播）
	float LastBroadcastHealth = -1.f;
	float LastBroadcastMaxHealth = -1.f;

	// 血量与上次广播不同（或 bForce）才广播 OnHealthChanged 并更新基准。
	void BroadcastHealthIfChanged(bool bForce = false);
	void ApplyPhase(int32 PhaseIndex, bool bSummonOnEnter);
	void TryCastSkill();
	void ExecuteSkill(FName SkillName);
	void SkillCharge();
	void SkillSlam();
	void SkillSummon();
	void SkillSpitBarrage();
	void UpdateCharge();
};

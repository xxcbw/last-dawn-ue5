#pragma once
#include "CoreMinimal.h"
#include "Components/ActorComponent.h"
#include "Combat/LDCombatTypes.h"
#include "GameFramework/Actor.h"
#include "LDInfectedSpeciesComponent.generated.h"

class ULDInfectedData;
class ALDObjectPool;
class ALDProjectile;

// 感染者种类组件：把 ULDInfectedData 灌进现有 ALDInfectedCharacter /
// ALDInfectedAIController / ULDDamageReceiverComponent（不改现有类），
// 并实现五种特殊行为：
// - 普通：无特殊，靠数量压迫
// - 疾跑者：中距扑击（加速冲刺+扑咬）
// - 坦克：高抗性/难硬直 + 冲锋撞击 + 近身地面重击
// - 喷吐者：保持距离，远程喷吐毒液（池化投射物+DoT+溅射）
// - 夜行者：夜晚攻速/伤害大涨，白天迟缓（昼伏夜出）
// 手机口径：Tick 分级——近处 0.15s、远处 0.6s、超远停 Tick（只剩 AI 巡逻降频）；
// 特殊技能全走冷却时间戳，不逐帧判定。
UCLASS(ClassGroup = (LastDawn), meta = (BlueprintSpawnableComponent))
class LASTDAWN_API ULDInfectedSpeciesComponent : public UActorComponent
{
	GENERATED_BODY()
public:
	ULDInfectedSpeciesComponent();

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Infected") ULDInfectedData* Data = nullptr;
	UPROPERTY(BlueprintReadWrite, Category = "Infected") ALDObjectPool* ObjectPool = nullptr;
	// 喷吐投射物类（喷吐者/Boss 弹幕共用，走对象池）
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Infected") TSubclassOf<ALDProjectile> SpitProjectileClass;
	// 昼夜状态：由昼夜系统/夜袭管理器写入（与 AIController::bIsNight 同步）
	UPROPERTY(BlueprintReadWrite, Category = "Infected") bool bIsNight = false;

	// 应用种类数据（池复用/刷怪时调用）：灌数值 + 重置血量/硬直/冷却
	UFUNCTION(BlueprintCallable, Category = "Infected") void ApplySpecies(ULDInfectedData* InData, bool bNight);
	UFUNCTION(BlueprintCallable, Category = "Infected") void SetNight(bool bNight);
	UFUNCTION(BlueprintPure, Category = "Infected") ELDInfectedSpecies GetSpecies() const;

protected:
	virtual void TickComponent(float DeltaTime, ELevelTick TickType, FActorComponentTickFunction* ThisTickFunction) override;

private:
	float LastSpecialTime = -100.f;
	bool bCharging = false;      // 坦克冲锋中
	float ChargeEndTime = 0.f;
	bool bChargeHitDone = false; // 本次冲锋是否已撞到人（只撞一次）

	void RefreshStats();         // 按昼夜刷新速度/伤害（灌进现有字段）
	void TickRunner(float DistToPlayer);
	void TickTank(float DistToPlayer);
	void TickSpitter(float DistToPlayer);
	void DoSpit(AActor* Player);
	void DoSlam();
};

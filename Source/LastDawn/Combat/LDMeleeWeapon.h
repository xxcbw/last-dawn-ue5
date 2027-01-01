#pragma once
#include "CoreMinimal.h"
#include "Combat/LDWeaponBase.h"
#include "TimerManager.h"
#include "LDMeleeWeapon.generated.h"

// 近战武器（斧/矛/棒球棍等）：挥砍瞬间一次扇形判定，命中检测节流到"一挥一次"，
// 不做逐帧武器碰撞扫掠（手机便宜、手感可控）。判定延迟与动画对齐走 SwingHitDelay。
UCLASS(Blueprintable)
class LASTDAWN_API ALDMeleeWeapon : public ALDWeaponBase
{
	GENERATED_BODY()
public:
	// 按下到判定命中的延迟（秒），对齐挥砍动画的发力点
	UPROPERTY(EditAnywhere, Category = "Weapon|Melee") float SwingHitDelay = 0.18f;

protected:
	virtual void DoFire(const FVector& AimOrigin, const FVector& AimDirection) override;

private:
	FVector PendingAimDirection = FVector::ForwardVector;
	FTimerHandle SwingTimer;
	void PerformSwingHit();
};

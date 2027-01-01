#pragma once
#include "CoreMinimal.h"
#include "Combat/LDWeaponBase.h"
#include "TimerManager.h"
#include "LDBowWeapon.generated.h"

// 弓：按住拉弓蓄力、松开放箭。箭矢走池化投射物（抛物线、可回收）。
// 蓄力比例影响伤害与箭速；拉弓持续耗体力，体力耗尽自动放箭（防无限瞄准）。
// HUD 蓄力条读 GetChargeFraction()。
UCLASS(Blueprintable)
class LASTDAWN_API ALDBowWeapon : public ALDWeaponBase
{
	GENERATED_BODY()
public:
	// 拉弓时每秒体力消耗
	UPROPERTY(EditAnywhere, Category = "Weapon|Bow") float DrawStaminaPerSec = 10.f;

	virtual bool TryFire(const FVector& AimOrigin, const FVector& AimDirection) override; // 按下=开始拉弓
	virtual void StopFire(const FVector& AimOrigin, const FVector& AimDirection) override; // 松开=放箭

	UFUNCTION(BlueprintPure, Category = "Weapon|Bow") bool IsDrawing() const { return bDrawing; }
	// 取消拉弓（切枪/收起时）：不放箭、不扣箭/耐久，清体力定时器，防隐藏弓继续耗体力或自动放箭。
	void CancelDraw();
	UFUNCTION(BlueprintPure, Category = "Weapon|Bow") float GetChargeFraction() const;

private:
	bool bDrawing = false;
	float DrawStartTime = 0.f;
	FTimerHandle DrawStaminaTimer;
	void DrawStaminaTick();
	void ReleaseArrow(const FVector& AimOrigin, const FVector& AimDirection, float ChargeFraction);
};

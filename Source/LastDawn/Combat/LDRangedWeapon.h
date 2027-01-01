#pragma once
#include "CoreMinimal.h"
#include "Combat/LDWeaponBase.h"
#include "LDRangedWeapon.generated.h"

// 枪械：即时命中（hitscan）+ 距离衰减 + 散布 + 霰弹多弹丸。
// 子弹不做投射物 Actor（手机上几十发子弹 Actor 纯浪费），只播池化枪口焰/命中特效；
// 曳光表现可在蓝图里用池化特效拉伸实现。连发由 ULDCombatComponent 按住时反复 TryFire 驱动，
// 射速由 Data->FireInterval 节流。
UCLASS(Blueprintable)
class LASTDAWN_API ALDRangedWeapon : public ALDWeaponBase
{
	GENERATED_BODY()
protected:
	virtual void DoFire(const FVector& AimOrigin, const FVector& AimDirection) override;

private:
	void FireOnePellet(const FVector& AimOrigin, const FVector& AimDirection);
	// 本发涂层钩子是否已调用（霰弹多弹丸去重：DoFire 开头
	// 复位，首个命中感染者的弹丸调一次后置位）
	bool bCoatingNotifiedThisShot = false;
};

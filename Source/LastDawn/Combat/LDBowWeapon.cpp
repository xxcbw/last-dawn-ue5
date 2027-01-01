#include "Combat/LDBowWeapon.h"
#include "Combat/LDCameraShake.h"
#include "Combat/LDCombatData.h"
#include "Combat/LDProjectile.h"
#include "LDPlayerCharacter.h"
#include "LDSurvivalComponent.h"
#include "LDObjectPool.h"
#include "Engine/World.h"
#include "TimerManager.h"

float ALDBowWeapon::GetChargeFraction() const
{
	if (!bDrawing || !Data || !GetWorld()) return 0.f;
	const float Drawn = GetWorld()->GetTimeSeconds() - DrawStartTime;
	return FMath::Clamp(Drawn / FMath::Max(Data->BowDrawSeconds, 0.05f), 0.f, 1.f);
}

bool ALDBowWeapon::TryFire(const FVector& AimOrigin, const FVector& AimDirection)
{
	// 按下 = 开始拉弓（不走基类即时出手流程）
	if (!Data || bDrawing || IsBroken() || !CheckCooldown()) return false;
	if (GetReserveAmmo() <= 0) return false; // 没箭拉不了弓
	bDrawing = true;
	DrawStartTime = GetWorld()->GetTimeSeconds();
	// 拉弓持续耗体力（0.25s 跳一次，降频）
	GetWorldTimerManager().SetTimer(DrawStaminaTimer, this, &ALDBowWeapon::DrawStaminaTick, 0.25f, true);
	return true;
}

void ALDBowWeapon::DrawStaminaTick()
{
	AActor* OwnerActor = GetOwner();
	if (!OwnerActor) return;
	if (ULDSurvivalComponent* Survival = OwnerActor->FindComponentByClass<ULDSurvivalComponent>())
	{
		if (!Survival->DrainStamina(DrawStaminaPerSec * CachedMods.StaminaCostMultiplier * 0.25f))
		{
			// 体力耗尽自动放箭（方向取持有者朝向，骨架期近似；正式版由战斗组件传当前瞄准方向）
			StopFire(OwnerActor->GetActorLocation(), OwnerActor->GetActorForwardVector());
		}
	}
}

void ALDBowWeapon::CancelDraw()
{
	if (!bDrawing) return;
	bDrawing = false;
	GetWorldTimerManager().ClearTimer(DrawStaminaTimer);
}

void ALDBowWeapon::StopFire(const FVector& AimOrigin, const FVector& AimDirection)
{
	if (!bDrawing) return;
	const float Charge = GetChargeFraction();
	bDrawing = false;
	GetWorldTimerManager().ClearTimer(DrawStaminaTimer);
	ReleaseArrow(AimOrigin, AimDirection, Charge);
}

void ALDBowWeapon::ReleaseArrow(const FVector& AimOrigin, const FVector& AimDirection, float ChargeFraction)
{
	if (!Data) return;
	// 扣一支箭（背包优先，内部备弹兜底）
	if (ALDPlayerCharacter* Player = Cast<ALDPlayerCharacter>(GetOwner()))
	{
		if (!Player->SpendResource(LDCombatStatics::AmmoResourceName(Data->AmmoType), 1)) return;
	}
	else if (InternalReserveAmmo > 0)
	{
		--InternalReserveAmmo;
	}
	else
	{
		return;
	}

	LastFireTime = GetWorld()->GetTimeSeconds();
	ConsumeDurability();

	// 蓄力比例 -> 伤害/箭速（未拉满有下限，贴脸速射也能用）
	const float Power = FMath::Lerp(Data->BowMinChargeFraction, 1.f, ChargeFraction);
	FLDProjectileConfig Config;
	Config.Damage = MakeDamageInfo();
	Config.Damage.BaseDamage *= Power;
	Config.Speed = Data->ArrowSpeed * FMath::Lerp(0.6f, 1.f, ChargeFraction);
	Config.GravityScale = 0.55f;
	Config.LifetimeSeconds = 5.f;
	Config.RecoverChance = Data->ArrowRecoverChance;

	// 箭矢走对象池；无池/未配投射物类时直接 Spawn 兜底（骨架期），正式版必须配池
	const FVector SpawnLocation = AimOrigin + AimDirection.GetSafeNormal() * 60.f;
	const FTransform Transform(AimDirection.Rotation(), SpawnLocation);
	AActor* Actor = nullptr;
	if (ObjectPool && Data->ProjectileClass)
	{
		Actor = ObjectPool->Acquire(Data->ProjectileClass, Transform);
	}
	else if (Data->ProjectileClass)
	{
		Actor = GetWorld()->SpawnActor<AActor>(Data->ProjectileClass, Transform);
	}
	if (ALDProjectile* Arrow = Cast<ALDProjectile>(Actor))
	{
		Arrow->Launch(AimDirection, Config, GetOwner(), ObjectPool);
	}
	OnFired.Broadcast();
	// 放箭震屏（拉弓阶段不震，箭真正离弦才震；体力耗尽自动
	// 放箭同走此处）。幅度弱于枪械，开关口径见 LDCameraShake。
	ULDCameraShakeStatics::PlayWeaponFireShake(GetOwner(), ELDWeaponType::Bow);
	BroadcastAmmoChanged();
}

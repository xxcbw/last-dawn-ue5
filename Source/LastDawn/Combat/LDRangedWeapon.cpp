#include "Combat/LDRangedWeapon.h"
#include "Combat/LDCombatData.h"
#include "Combat/LDDamageReceiverComponent.h"
#include "LDSurvivalComponent.h"
#include "Systems/LDWeaponModComponent.h"
#include "Combat/LDCombatComponent.h" // 涂层命中钩子
#include "Engine/World.h"

void ALDRangedWeapon::DoFire(const FVector& AimOrigin, const FVector& AimDirection)
{
	if (!Data) return;
	bCoatingNotifiedThisShot = false; // 一发只调一次涂层钩子
	PlayPooledEffect(MuzzleEffectClass, GetActorLocation(), AimDirection.Rotation());
	const int32 Pellets = FMath::Max(Data->PelletsPerShot, 1);
	for (int32 i = 0; i < Pellets; ++i)
	{
		FireOnePellet(AimOrigin, AimDirection);
	}
}

void ALDRangedWeapon::FireOnePellet(const FVector& AimOrigin, const FVector& AimDirection)
{
	// 散布：锥形随机偏转（霰弹大、步枪小，数值在 Data 里）
	FVector Direction = AimDirection.GetSafeNormal();
	const float EffectiveSpread = ULDWeaponModComponent::ApplyToSpreadDegrees(Data->SpreadDegrees, CachedMods);
	if (EffectiveSpread > 0.f)
	{
		Direction = FMath::VRandCone(Direction, FMath::DegreesToRadians(EffectiveSpread));
	}
	const float EffectiveRange = ULDWeaponModComponent::ApplyToRange(Data->Range, CachedMods);
	const FVector End = AimOrigin + Direction * EffectiveRange;

	// 即时命中：一条线段 Trace（先 Pawn 通道判人，再 Visibility 判墙，取近者防穿墙打人）
	FHitResult PawnHit, WorldHit;
	FCollisionQueryParams Params;
	Params.AddIgnoredActor(this);
	if (GetOwner()) Params.AddIgnoredActor(GetOwner());
	const bool bHitPawn = GetWorld()->LineTraceSingleByChannel(PawnHit, AimOrigin, End, ECC_Pawn, Params);
	const bool bHitWorld = GetWorld()->LineTraceSingleByChannel(WorldHit, AimOrigin, End, ECC_Visibility, Params);

	const FHitResult* BestHit = nullptr;
	if (bHitPawn && bHitWorld) BestHit = (PawnHit.Distance <= WorldHit.Distance) ? &PawnHit : &WorldHit;
	else if (bHitPawn) BestHit = &PawnHit;
	else if (bHitWorld) BestHit = &WorldHit;
	if (!BestHit) return;

	PlayPooledEffect(ImpactEffectClass, BestHit->ImpactPoint, Direction.Rotation());
	AActor* Target = BestHit->GetActor();
	if (!Target || Target == GetOwner()) return;

	FLDDamageInfo Info = MakeDamageInfo();
	// 距离衰减：远距离枪伤打折，逼玩家拉近或用步枪
	Info.BaseDamage *= LDCombatStatics::DamageFalloff(BestHit->Distance,
		ULDWeaponModComponent::ApplyToRange(Data->FullDamageRange, CachedMods),
		EffectiveRange, Data->FalloffMinFraction);
	Info.HitLocation = BestHit->ImpactPoint;
	Info.HitDirection = Direction;
	Info.HitZone = LDCombatStatics::HitZoneFromBone(BestHit->BoneName);
	if (ULDDamageReceiverComponent* Receiver = Target->FindComponentByClass<ULDDamageReceiverComponent>())
	{
		Receiver->ApplyDamageInfo(Info);
	}
	else
	{
		// 未挂受击组件的旧目标：直扣兜底（带来源+命中音效，见受击组件）
		ULDDamageReceiverComponent::ApplyDamageWithoutReceiver(Target, Info);
	}
	// 涂层钩子：本发首个命中感染者的弹丸调一次（霰弹多
	// 弹丸去重防一发耗光次数），槽位按武器反查（2 枪）
	if (!bCoatingNotifiedThisShot && GetOwner())
	{
		if (ULDCombatComponent* Combat = GetOwner()->FindComponentByClass<ULDCombatComponent>())
		{
			bCoatingNotifiedThisShot = Combat->NotifyCoatingHitForWeapon(
				this, Target, BestHit->ImpactPoint, Direction);
		}
	}
}

#include "Combat/LDMeleeWeapon.h"
#include "Combat/LDCombatData.h"
#include "Combat/LDDamageReceiverComponent.h"
#include "LDSurvivalComponent.h"
#include "Systems/LDWeaponModComponent.h"
#include "Combat/LDCombatComponent.h" // 涂层命中钩子
#include "Engine/World.h"
#include "TimerManager.h"

void ALDMeleeWeapon::DoFire(const FVector& AimOrigin, const FVector& AimDirection)
{
	PendingAimDirection = AimDirection.GetSafeNormal();
	if (SwingHitDelay > 0.f)
	{
		GetWorldTimerManager().SetTimer(SwingTimer, this, &ALDMeleeWeapon::PerformSwingHit, SwingHitDelay, false);
	}
	else
	{
		PerformSwingHit();
	}
}

void ALDMeleeWeapon::PerformSwingHit()
{
	AActor* OwnerActor = GetOwner();
	if (!OwnerActor || !Data) return;

	// 扇形判定：身前球形扫掠 + 角度过滤，一挥只扫一次（命中检测节流）
	const FVector Origin = OwnerActor->GetActorLocation();
	FVector Forward = PendingAimDirection;
	Forward.Z = 0.f;
	Forward = Forward.IsNearlyZero() ? OwnerActor->GetActorForwardVector() : Forward.GetSafeNormal();
	const float EffectiveRange = ULDWeaponModComponent::ApplyToRange(Data->Range, CachedMods);
	const float EffectiveArcHalfAngle = Data->MeleeArcHalfAngle + CachedMods.MeleeArcHalfAngleAdd;
	const FVector Center = Origin + Forward * (EffectiveRange * 0.55f);

	TArray<FHitResult> Hits;
	FCollisionShape Sphere = FCollisionShape::MakeSphere(EffectiveRange * 0.6f);
	FCollisionQueryParams Params;
	Params.AddIgnoredActor(this);
	Params.AddIgnoredActor(OwnerActor);
	if (!GetWorld()->SweepMultiByChannel(Hits, Center, Center, FQuat::Identity, ECC_Pawn, Sphere, Params)) return;

	// 按距离排序，近的先结算，最多命中 MeleeMaxTargets 个
	Hits.Sort([&Origin](const FHitResult& A, const FHitResult& B)
	{
		return FVector::DistSquared(A.ImpactPoint, Origin) < FVector::DistSquared(B.ImpactPoint, Origin);
	});

	TSet<AActor*> Damaged;
	int32 HitCount = 0;
	bool bCoatingNotified = false; // 一挥只调一次涂层钩子
	for (const FHitResult& Hit : Hits)
	{
		AActor* Target = Hit.GetActor();
		if (!Target || Damaged.Contains(Target)) continue;
		FVector ToTarget = Target->GetActorLocation() - Origin;
		ToTarget.Z = 0.f;
		if (ToTarget.Size() > EffectiveRange) continue;
		const float CosAngle = FVector::DotProduct(Forward, ToTarget.GetSafeNormal());
		if (CosAngle < FMath::Cos(FMath::DegreesToRadians(EffectiveArcHalfAngle))) continue; // 扇形外

		Damaged.Add(Target);
		FLDDamageInfo Info = MakeDamageInfo();
		Info.HitLocation = Hit.ImpactPoint;
		Info.HitDirection = ToTarget.GetSafeNormal();
		Info.HitZone = LDCombatStatics::HitZoneFromBone(Hit.BoneName);
		if (ULDDamageReceiverComponent* Receiver = Target->FindComponentByClass<ULDDamageReceiverComponent>())
		{
			Receiver->ApplyDamageInfo(Info);
		}
		else
		{
			// 未挂受击组件的旧目标：直扣兜底（带来源+命中音效，见受击组件）
			ULDDamageReceiverComponent::ApplyDamageWithoutReceiver(Target, Info);
		}
		// 涂层钩子：本挥首个命中感染者调一次（多目标不
		// 重复扣次数），槽位由战斗组件按武器反查（0 近战）
		if (!bCoatingNotified)
		{
			if (ULDCombatComponent* Combat = OwnerActor->FindComponentByClass<ULDCombatComponent>())
			{
				bCoatingNotified = Combat->NotifyCoatingHitForWeapon(
					this, Target, Hit.ImpactPoint, Info.HitDirection);
			}
		}
		PlayPooledEffect(ImpactEffectClass, Hit.ImpactPoint, Info.HitDirection.Rotation());
		if (++HitCount >= FMath::Max(Data->MeleeMaxTargets, 1)) break;
	}
}

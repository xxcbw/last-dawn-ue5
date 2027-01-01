#include "Systems/LDAmmoCoatingComponent.h"
#include "Engine/World.h"
#include "GameFramework/Actor.h"
#include "GameFramework/Character.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "TimerManager.h"
#include "Combat/LDCombatTypes.h" // FLDDamageInfo / ELDDamageType
#include "Combat/LDDamageReceiverComponent.h"
#include "Combat/LDBossCharacter.h" // Boss 折算判定
#include "LDInfectedCharacter.h"
#include "LDSurvivalComponent.h"

ULDAmmoCoatingComponent::ULDAmmoCoatingComponent()
{
	PrimaryComponentTick.bCanEverTick = false; // 无 Tick，有涂层/减速时才跑 1Hz 定时器

	// 毒涂层：180s / 12 击，即时 2 + 毒 4/s×6s（单次总约 26，
	// 刷新不叠层，持续打同一目标时 DoT 收益被刷新吃掉一部分，
	// 定位清群磨血与打带跑）。Boss：2/s×封顶 4s。
	VenomDef.CoatingItemId = TEXT("VenomCoating");
	VenomDef.DurationSeconds = 180.f;
	VenomDef.MaxCharges = 12;
	VenomDef.InstantDamage = 2.f;
	VenomDef.DamagePerSecond = 4.f;
	VenomDef.DotDurationSeconds = 6.f;
	VenomDef.BossDamagePerSecondMultiplier = 0.5f;
	VenomDef.BossDotDurationCapSeconds = 4.f;

	// 燃烧涂层：120s / 8 击，即时 4 + 燃 7/s×4s（单次总约 32，
	// 每秒更高、总时长更短，定位爆发与补刀）。Boss：3.5/s×封顶 3s。
	IncendiaryDef.CoatingItemId = TEXT("IncendiaryCoating");
	IncendiaryDef.DurationSeconds = 120.f;
	IncendiaryDef.MaxCharges = 8;
	IncendiaryDef.InstantDamage = 4.f;
	IncendiaryDef.DamagePerSecond = 7.f;
	IncendiaryDef.DotDurationSeconds = 4.f;
	IncendiaryDef.BossDamagePerSecondMultiplier = 0.5f;
	IncendiaryDef.BossDotDurationCapSeconds = 3.f;

	// 麻痹涂层：150s / 6 击，即时 1（结算载体）+ 硬直 18/击
	// （普通感染者阈值 30，两击触发 0.8s 硬直；硬直累积每秒衰减
	// 6，隔太久打第二下凑不满）+ 减速至 55% 持续 3.5s。
	// Boss：不给硬直值，只减速至 80% 持续 2s。
	ParalyzingDef.CoatingItemId = TEXT("ParalyzingCoating");
	ParalyzingDef.DurationSeconds = 150.f;
	ParalyzingDef.MaxCharges = 6;
	ParalyzingDef.InstantDamage = 1.f;
	ParalyzingDef.StaggerPower = 18.f;
	ParalyzingDef.SlowMultiplier = 0.55f;
	ParalyzingDef.SlowDurationSeconds = 3.5f;
	ParalyzingDef.BossSlowMultiplier = 0.8f;
	ParalyzingDef.BossSlowDurationSeconds = 2.f;
}

void ULDAmmoCoatingComponent::EndPlay(const EEndPlayReason::Type EndPlayReason)
{
	if (UWorld* World = GetWorld())
	{
		World->GetTimerManager().ClearTimer(CoatingTimer);
	}
	// 组件销毁（换 Pawn/关卡卸载）不把减速留在感染者身上
	for (const FSlowEntry& Entry : SlowedTargets)
	{
		RestoreSlow(Entry);
	}
	SlowedTargets.Reset();
	Super::EndPlay(EndPlayReason);
}

const FLDAmmoCoatingDef* ULDAmmoCoatingComponent::FindDef(ELDAmmoCoatingKind Kind) const
{
	switch (Kind)
	{
	case ELDAmmoCoatingKind::Venom:      return &VenomDef;
	case ELDAmmoCoatingKind::Incendiary: return &IncendiaryDef;
	case ELDAmmoCoatingKind::Paralyzing: return &ParalyzingDef;
	default:                             return nullptr;
	}
}

bool ULDAmmoCoatingComponent::GetCoatingDef(ELDAmmoCoatingKind Kind, FLDAmmoCoatingDef& OutDef) const
{
	const FLDAmmoCoatingDef* Def = FindDef(Kind);
	if (!Def) return false;
	OutDef = *Def;
	return true;
}

TArray<FLDItemAmount> ULDAmmoCoatingComponent::GetCoatingCost(ELDAmmoCoatingKind Kind) const
{
	TArray<FLDItemAmount> Costs;
	const FLDAmmoCoatingDef* Def = FindDef(Kind);
	if (Def && !Def->CoatingItemId.IsNone())
	{
		Costs.Add(FLDItemAmount(Def->CoatingItemId, 1));
	}
	return Costs;
}

ELDAmmoCoatingKind ULDAmmoCoatingComponent::CoatingKindForItem(FName ItemId) const
{
	if (ItemId.IsNone()) return ELDAmmoCoatingKind::None;
	if (ItemId == VenomDef.CoatingItemId)      return ELDAmmoCoatingKind::Venom;
	if (ItemId == IncendiaryDef.CoatingItemId) return ELDAmmoCoatingKind::Incendiary;
	if (ItemId == ParalyzingDef.CoatingItemId) return ELDAmmoCoatingKind::Paralyzing;
	return ELDAmmoCoatingKind::None;
}

bool ULDAmmoCoatingComponent::CanApplyCoating(ELDAmmoCoatingKind Kind, int32 WeaponSlot, FString& OutReason) const
{
	OutReason.Empty();
	const FLDAmmoCoatingDef* Def = FindDef(Kind);
	if (!Def)
	{
		OutReason = TEXT("没有这种涂层");
		return false;
	}
	if (!IsValidSlot(WeaponSlot))
	{
		OutReason = TEXT("先拿起一把武器再涂");
		return false;
	}
	if (Def->DurationSeconds <= 0.f || Def->MaxCharges <= 0)
	{
		OutReason = TEXT("涂层配置无效");
		return false;
	}
	if (const AActor* Owner = GetOwner())
	{
		if (const ULDSurvivalComponent* Survival =
			Owner->FindComponentByClass<ULDSurvivalComponent>())
		{
			if (!Survival->IsAlive())
			{
				OutReason = TEXT("现在没法涂");
				return false;
			}
		}
	}
	return true;
}

bool ULDAmmoCoatingComponent::ApplyCoatingAfterConsume(ELDAmmoCoatingKind Kind, int32 WeaponSlot)
{
	FString Reason;
	if (!CanApplyCoating(Kind, WeaponSlot, Reason)) return false;
	const FLDAmmoCoatingDef& Def = *FindDef(Kind);
	FSlotState& Slot = Slots[WeaponSlot];
	const double Now = NowSeconds();
	if (Slot.Kind == Kind && Slot.RemainingCharges > 0 && Now < Slot.EndTime)
	{
		// 同种刷新：剩余时间/次数取较大值不累加（连涂两剂不把
		// 12 击刷成 24 击，与餐食增益同种刷新同口径）
		Slot.EndTime = FMath::Max(Slot.EndTime, Now + Def.DurationSeconds);
		Slot.TotalSeconds = FMath::Max(Slot.TotalSeconds, Def.DurationSeconds);
		Slot.RemainingCharges = FMath::Max(Slot.RemainingCharges, Def.MaxCharges);
		Slot.TotalCharges = FMath::Max(Slot.TotalCharges, Def.MaxCharges);
	}
	else
	{
		// 新涂/异种覆盖：旧涂层直接失效不返还（三选一语义）
		Slot.Kind = Kind;
		Slot.EndTime = Now + Def.DurationSeconds;
		Slot.TotalSeconds = Def.DurationSeconds;
		Slot.RemainingCharges = Def.MaxCharges;
		Slot.TotalCharges = Def.MaxCharges;
	}
	OnCoatingChanged.Broadcast(WeaponSlot, Slot.Kind, Slot.RemainingCharges);
	RefreshTimer();
	return true;
}

void ULDAmmoCoatingComponent::ClearCoating(int32 WeaponSlot)
{
	if (!IsValidSlot(WeaponSlot)) return;
	FSlotState& Slot = Slots[WeaponSlot];
	if (Slot.Kind == ELDAmmoCoatingKind::None) return;
	Slot = FSlotState();
	OnCoatingChanged.Broadcast(WeaponSlot, ELDAmmoCoatingKind::None, 0);
	RefreshTimer();
}

void ULDAmmoCoatingComponent::ClearAllCoatings()
{
	for (int32 i = 0; i < MaxWeaponSlots; ++i)
	{
		if (Slots[i].Kind != ELDAmmoCoatingKind::None)
		{
			Slots[i] = FSlotState();
			OnCoatingChanged.Broadcast(i, ELDAmmoCoatingKind::None, 0);
		}
	}
	for (const FSlowEntry& Entry : SlowedTargets)
	{
		RestoreSlow(Entry);
	}
	SlowedTargets.Reset();
	RefreshTimer();
}

double ULDAmmoCoatingComponent::NowSeconds() const
{
	return GetWorld() ? GetWorld()->GetTimeSeconds() : 0.0;
}

bool ULDAmmoCoatingComponent::PruneSlotIfExpired(int32 WeaponSlot)
{
	FSlotState& Slot = Slots[WeaponSlot];
	if (Slot.Kind == ELDAmmoCoatingKind::None) return false;
	if (Slot.RemainingCharges > 0 && NowSeconds() < Slot.EndTime) return true;
	const ELDAmmoCoatingKind ExpiredKind = Slot.Kind;
	const bool bTimeExpired = NowSeconds() >= Slot.EndTime;
	Slot = FSlotState();
	if (bTimeExpired)
	{
		OnCoatingExpired.Broadcast(WeaponSlot, ExpiredKind);
	}
	OnCoatingChanged.Broadcast(WeaponSlot, ELDAmmoCoatingKind::None, 0);
	return false;
}

bool ULDAmmoCoatingComponent::OnWeaponHit(AActor* Target, int32 WeaponSlot)
{
	return OnWeaponHitAt(Target, WeaponSlot,
		Target ? Target->GetActorLocation() : FVector::ZeroVector,
		FVector::ForwardVector);
}

bool ULDAmmoCoatingComponent::OnWeaponHitAt(AActor* Target, int32 WeaponSlot,
	const FVector& HitLocation, const FVector& HitDirection)
{
	if (!Target || !IsValidSlot(WeaponSlot)) return false;
	if (!PruneSlotIfExpired(WeaponSlot)) return false;
	// 只对感染者（含 Boss 子类）结算：打野生动物/NPC/建筑不扣
	// 次数，涂层是备战资源不该被误打浪费
	ALDInfectedCharacter* Infected = Cast<ALDInfectedCharacter>(Target);
	if (!Infected) return false;
	ULDDamageReceiverComponent* Receiver =
		Target->FindComponentByClass<ULDDamageReceiverComponent>();
	if (Receiver && !Receiver->IsAlive()) return false;
	if (!Receiver)
	{
		// 感染者构造里恒挂受击组件，走到这里说明蓝图/刷怪路径
		// 异常；无受击组件则 DoT/硬直无处登记，不扣次数不假成功
		return false;
	}

	FSlotState& Slot = Slots[WeaponSlot];
	const ELDAmmoCoatingKind Kind = Slot.Kind;
	const FLDAmmoCoatingDef& Def = *FindDef(Kind);
	const bool bIsBoss = Cast<ALDBossCharacter>(Target) != nullptr;

	FLDDamageInfo Info;
	Info.BaseDamage = FMath::Max(Def.InstantDamage, 0.1f);
	Info.HitZone = ELDHitZone::Body; // 涂层不吃部位弱点，恒躯干口径
	Info.HitLocation = HitLocation;
	Info.HitDirection = HitDirection;
	Info.Instigator = GetOwner(); // 玩家参与击杀判定认这个
	switch (Kind)
	{
	case ELDAmmoCoatingKind::Venom:
		Info.DamageType = ELDDamageType::Spit; // 吃毒液抗性（如喷吐者）
		break;
	case ELDAmmoCoatingKind::Incendiary:
		Info.DamageType = ELDDamageType::Fire; // 吃火焰抗性
		break;
	case ELDAmmoCoatingKind::Paralyzing:
	default:
		Info.DamageType = ELDDamageType::Melee;
		break;
	}
	if (Def.DamagePerSecond > 0.f && Def.DotDurationSeconds > 0.f)
	{
		Info.DamagePerSecond = Def.DamagePerSecond;
		Info.DamageDuration = Def.DotDurationSeconds;
		if (bIsBoss)
		{
			// Boss 折算：每秒打折 + 持续封顶，涂层是辅助不是
			// Boss 主输出（封顶 <=0 不封顶，见定义注释）
			Info.DamagePerSecond *= FMath::Clamp(
				Def.BossDamagePerSecondMultiplier, 0.f, 1.f);
			if (Def.BossDotDurationCapSeconds > 0.f)
			{
				Info.DamageDuration = FMath::Min(Info.DamageDuration,
					Def.BossDotDurationCapSeconds);
			}
		}
	}
	// 麻痹硬直：Boss 恒不给（只减速，见文件头）
	Info.StaggerPower = bIsBoss ? 0.f : FMath::Max(Def.StaggerPower, 0.f);

	const float Dealt = Receiver->ApplyDamageInfo(Info);
	if (Dealt <= 0.f)
	{
		// 完全抗性（如喷吐者免疫毒液）或目标刚死：效果没落上，
		// 不扣次数——玩家换涂层再打，不被抗性白吃一剂
		return false;
	}

	// 麻痹减速（伤害结算成功后才挂，目标若被即时伤害打死则
	// 不登记——尸体减速无意义且占并发名额）
	const float SlowMultiplier = bIsBoss ? Def.BossSlowMultiplier : Def.SlowMultiplier;
	const float SlowDuration = bIsBoss ? Def.BossSlowDurationSeconds : Def.SlowDurationSeconds;
	if (SlowMultiplier < 1.f && SlowDuration > 0.f && Receiver->IsAlive())
	{
		ApplySlow(Target, SlowMultiplier, SlowDuration);
	}

	--Slot.RemainingCharges;
	if (Slot.RemainingCharges <= 0)
	{
		Slot = FSlotState();
		OnCoatingChanged.Broadcast(WeaponSlot, ELDAmmoCoatingKind::None, 0);
	}
	else
	{
		OnCoatingChanged.Broadcast(WeaponSlot, Kind, Slot.RemainingCharges);
	}
	RefreshTimer();
	return true;
}

void ULDAmmoCoatingComponent::ApplySlow(AActor* Target, float SlowMultiplier, float SlowDurationSeconds)
{
	ACharacter* Character = Cast<ACharacter>(Target);
	UCharacterMovementComponent* Move = Character
		? Character->GetCharacterMovement() : nullptr;
	if (!Move) return;
	const double ExpireTime = NowSeconds() + SlowDurationSeconds;

	for (FSlowEntry& Entry : SlowedTargets)
	{
		if (Entry.Target.Get() == Target)
		{
			// 已登记：只延时不重复打折（当前速度仍是减速值时）；
			// 外部改过速度（种类狂暴/Boss 阶段）则以当前速度为
			// 新基数重新打折，与尖刺陷阱同口径
			if (!FMath::IsNearlyEqual(Move->MaxWalkSpeed, Entry.AppliedSpeed, 1.f))
			{
				Entry.BaseSpeed = Move->MaxWalkSpeed;
				Entry.AppliedSpeed = Move->MaxWalkSpeed
					* FMath::Clamp(SlowMultiplier, 0.05f, 1.f);
				Move->MaxWalkSpeed = Entry.AppliedSpeed;
			}
			Entry.ExpireTime = FMath::Max(Entry.ExpireTime, ExpireTime);
			return;
		}
	}
	if (SlowedTargets.Num() >= MaxSlowedTargets)
	{
		return; // 并发上限：硬直已给，减速不再新增登记
	}
	FSlowEntry Entry;
	Entry.Target = Target;
	Entry.BaseSpeed = Move->MaxWalkSpeed;
	Entry.AppliedSpeed = Move->MaxWalkSpeed
		* FMath::Clamp(SlowMultiplier, 0.05f, 1.f);
	Entry.ExpireTime = ExpireTime;
	Move->MaxWalkSpeed = Entry.AppliedSpeed;
	SlowedTargets.Add(Entry);
}

void ULDAmmoCoatingComponent::RestoreSlow(const FSlowEntry& Entry)
{
	ACharacter* Character = Cast<ACharacter>(Entry.Target.Get());
	UCharacterMovementComponent* Move = Character
		? Character->GetCharacterMovement() : nullptr;
	if (!Move) return;
	// 只在当前速度仍约等于本组件设下的减速值时恢复；外部已改速
	// （狂暴/阶段/池复用灌种类速度）则以外部为准，不覆盖
	if (FMath::IsNearlyEqual(Move->MaxWalkSpeed, Entry.AppliedSpeed, 1.f))
	{
		Move->MaxWalkSpeed = Entry.BaseSpeed;
	}
}

FLDAmmoCoatingState ULDAmmoCoatingComponent::GetCoatingState(int32 WeaponSlot) const
{
	FLDAmmoCoatingState State;
	State.WeaponSlot = WeaponSlot;
	if (!IsValidSlot(WeaponSlot)) return State;
	const FSlotState& Slot = Slots[WeaponSlot];
	const double Remaining = Slot.EndTime - NowSeconds();
	if (Slot.Kind == ELDAmmoCoatingKind::None
		|| Slot.RemainingCharges <= 0 || Remaining <= 0.0)
	{
		return State; // 过期惰性判定：定时器拍未到也报无涂层
	}
	State.Kind = Slot.Kind;
	State.RemainingSeconds = static_cast<float>(Remaining);
	State.TotalSeconds = Slot.TotalSeconds;
	State.RemainingCharges = Slot.RemainingCharges;
	State.TotalCharges = Slot.TotalCharges;
	return State;
}

TArray<FLDAmmoCoatingState> ULDAmmoCoatingComponent::GetAllCoatingStates() const
{
	TArray<FLDAmmoCoatingState> States;
	States.Reserve(MaxWeaponSlots);
	for (int32 i = 0; i < MaxWeaponSlots; ++i)
	{
		States.Add(GetCoatingState(i));
	}
	return States;
}

bool ULDAmmoCoatingComponent::HasCoating(int32 WeaponSlot) const
{
	return GetCoatingState(WeaponSlot).Kind != ELDAmmoCoatingKind::None;
}

FText ULDAmmoCoatingComponent::GetCoatingDisplayName(ELDAmmoCoatingKind Kind)
{
	switch (Kind)
	{
	case ELDAmmoCoatingKind::Venom:      return FText::FromString(TEXT("毒涂层"));
	case ELDAmmoCoatingKind::Incendiary: return FText::FromString(TEXT("燃烧涂层"));
	case ELDAmmoCoatingKind::Paralyzing: return FText::FromString(TEXT("麻痹涂层"));
	default:                             return FText::GetEmpty();
	}
}

bool ULDAmmoCoatingComponent::HasAnyActiveWork() const
{
	if (!SlowedTargets.IsEmpty()) return true;
	for (int32 i = 0; i < MaxWeaponSlots; ++i)
	{
		if (Slots[i].Kind != ELDAmmoCoatingKind::None) return true;
	}
	return false;
}

void ULDAmmoCoatingComponent::RefreshTimer()
{
	UWorld* World = GetWorld();
	if (!World) return;
	FTimerManager& Timers = World->GetTimerManager();
	if (!HasAnyActiveWork())
	{
		Timers.ClearTimer(CoatingTimer);
	}
	else if (!Timers.IsTimerActive(CoatingTimer))
	{
		Timers.SetTimer(CoatingTimer, this,
			&ULDAmmoCoatingComponent::CoatingTimerTick,
			CoatingTickInterval, /*bLoop=*/true);
	}
}

void ULDAmmoCoatingComponent::CoatingTimerTick()
{
	// 死亡即清涂层+恢复减速（重生同 Pawn，涂层不带进下一条命，
	// 与餐食增益同口径）；无生存组件时只做到期清理，不崩。
	if (AActor* Owner = GetOwner())
	{
		if (const ULDSurvivalComponent* Survival =
			Owner->FindComponentByClass<ULDSurvivalComponent>())
		{
			if (!Survival->IsAlive())
			{
				ClearAllCoatings();
				return;
			}
		}
	}

	for (int32 i = 0; i < MaxWeaponSlots; ++i)
	{
		PruneSlotIfExpired(i);
	}

	// 减速到期/目标死亡/失效即恢复并摘除登记（池复用前恢复，
	// 防减速残留到下一条命；种类灌入覆写速度时 RestoreSlow
	// 的等值检查保证不覆盖新速度）
	const double Now = NowSeconds();
	for (int32 i = SlowedTargets.Num() - 1; i >= 0; --i)
	{
		const FSlowEntry& Entry = SlowedTargets[i];
		AActor* Target = Entry.Target.Get();
		bool bTargetDead = false;
		if (Target)
		{
			if (const ULDDamageReceiverComponent* Receiver =
				Target->FindComponentByClass<ULDDamageReceiverComponent>())
			{
				bTargetDead = !Receiver->IsAlive();
			}
		}
		if (!Target || bTargetDead || Now >= Entry.ExpireTime)
		{
			RestoreSlow(Entry);
			SlowedTargets.RemoveAt(i);
		}
	}
	RefreshTimer(); // 全部到期即停表，回到零轮询
}

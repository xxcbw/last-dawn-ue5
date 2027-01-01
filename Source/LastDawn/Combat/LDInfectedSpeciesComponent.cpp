#include "Combat/LDInfectedSpeciesComponent.h"
#include "Combat/LDCombatData.h"
#include "Combat/LDDamageReceiverComponent.h"
#include "Combat/LDProjectile.h"
#include "LDInfectedCharacter.h"
#include "LDInfectedAIController.h"
#include "LDSurvivalComponent.h"
#include "LDObjectPool.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "Kismet/GameplayStatics.h"
#include "Engine/World.h"

ULDInfectedSpeciesComponent::ULDInfectedSpeciesComponent()
{
	PrimaryComponentTick.bCanEverTick = true;
	PrimaryComponentTick.TickInterval = 0.15f; // 近处基准频率，Tick 内按距离再降频
}

ELDInfectedSpecies ULDInfectedSpeciesComponent::GetSpecies() const
{
	return Data ? Data->Species : ELDInfectedSpecies::Common;
}

void ULDInfectedSpeciesComponent::ApplySpecies(ULDInfectedData* InData, bool bNight)
{
	Data = InData;
	bIsNight = bNight;
	bCharging = false;
	bChargeHitDone = false;
	LastSpecialTime = -100.f;
	if (!Data) return;

	ALDInfectedCharacter* Infected = Cast<ALDInfectedCharacter>(GetOwner());
	if (!Infected) return;

	// 灌数值进现有字段（不改现有类）：血量/攻击/体型
	if (Infected->Survival)
	{
		// 难度血量倍率注入点：以数据表值为未缩放基准重定
		// MaxHealth（基准 × 当前难度倍率，标准档 1.0 恒等）
		// 并回满；池复用换种类每次重定基准，不叠乘、不串
		// 上一条命血量。难度中途切换只影响之后灌入的个体。
		Infected->ApplyBaseMaxHealthForNewLife(Data->MaxHealth);
		// 感染者不吃饱食/水分衰减（现有生存组件默认会扣，归零后掉血）：
		// 把衰减关掉，血量只由战斗决定
		Infected->Survival->FoodDecayPerSec = 0.f;
		Infected->Survival->WaterDecayPerSec = 0.f;
		Infected->Survival->Food = Infected->Survival->MaxFood;
		Infected->Survival->Water = Infected->Survival->MaxWater;
	}
	Infected->AttackRange = Data->AttackRange;
	Infected->AttackCooldown = Data->AttackCooldown;
	Infected->SetActorScale3D(FVector(Data->ModelScale));

	// AI 感知距离
	if (ALDInfectedAIController* AI = Cast<ALDInfectedAIController>(Infected->GetController()))
	{
		AI->SightRangeDay = Data->SightRangeDay;
		AI->SightRangeNight = Data->SightRangeNight;
		AI->bIsNight = bIsNight;
	}

	// 受击参数（弱点/抗性/硬直/掉落）
	if (ULDDamageReceiverComponent* Receiver = Infected->FindComponentByClass<ULDDamageReceiverComponent>())
	{
		Receiver->HeadWeaknessMultiplier = Data->HeadWeaknessMultiplier;
		Receiver->LimbMultiplier = Data->LimbMultiplier;
		Receiver->Resistances = Data->Resistances;
		Receiver->StaggerThreshold = Data->StaggerThreshold;
		Receiver->StaggerDuration = Data->StaggerDuration;
		Receiver->KnockbackResistance = Data->KnockbackResistance;
		Receiver->LootTable = Data->LootTable;
		Receiver->ObjectPool = ObjectPool;
		Receiver->ResetForPool();
	}
	// 新一条命：清任务击杀参与记录，防上一条命的玩家参与带到这一条
	Infected->ResetKillTrackingForPool();
	// 血月精英重挂：上方刚覆写体型（ModelScale）与掉落表为种类
	// 基准，若本条命已被选为精英（setter 在灌入前调），按新基准
	// 重算精英体型/掉落加成；非精英只刷新基准快照。setter 在
	// 灌入后调的路径不依赖此处（见 ALDInfectedCharacter 契约）
	Infected->ReapplyEliteAfterSpeciesData();

	RefreshStats();
	SetComponentTickEnabled(true);
}

void ULDInfectedSpeciesComponent::SetNight(bool bNight)
{
	if (bIsNight == bNight) return;
	bIsNight = bNight;
	RefreshStats();
}

void ULDInfectedSpeciesComponent::RefreshStats()
{
	ALDInfectedCharacter* Infected = Cast<ALDInfectedCharacter>(GetOwner());
	if (!Infected || !Data) return;

	float Speed = bIsNight ? Data->MoveSpeedNight : Data->MoveSpeedDay;
	float Damage = Data->AttackDamage;
	if (Data->Species == ELDInfectedSpecies::NightStalker)
	{
		if (bIsNight)
		{
			Damage *= Data->NightDamageMultiplier; // 夜行者夜晚才是真威胁
		}
		else
		{
			Speed *= Data->DaySpeedMultiplier; // 白天迟缓，玩家白天能清理
		}
	}
	if (!bCharging)
	{
		Infected->GetCharacterMovement()->MaxWalkSpeed = Speed;
	}
	// 只写种类基础伤害：血月精英倍率不在此叠（昼夜切换会重跑
	// 本函数，叠在这里会被抹掉/重复），结算点读
	// GetEliteDamageMultiplier 后乘（见 ALDInfectedCharacter）
	Infected->AttackDamage = Damage;
}

void ULDInfectedSpeciesComponent::TickComponent(float DeltaTime, ELevelTick TickType, FActorComponentTickFunction* ThisTickFunction)
{
	Super::TickComponent(DeltaTime, TickType, ThisTickFunction);
	if (!Data || Data->Species == ELDInfectedSpecies::Common) return; // 普通种无特殊行为，零开销

	ALDInfectedCharacter* Infected = Cast<ALDInfectedCharacter>(GetOwner());
	ACharacter* Player = UGameplayStatics::GetPlayerCharacter(this, 0);
	if (!Infected || !Player) return;
	if (Infected->Survival && !Infected->Survival->IsAlive()) return;

	// 硬直中不放技能（被打断）
	if (ULDDamageReceiverComponent* Receiver = Infected->FindComponentByClass<ULDDamageReceiverComponent>())
	{
		if (Receiver->IsStaggered())
		{
			bCharging = false;
			return;
		}
	}

	const float Dist = FVector::Dist(Infected->GetActorLocation(), Player->GetActorLocation());
	// Tick 分级：远处敌人降频，超远停特殊行为（AI 巡逻本身已 0.2s 降频）
	PrimaryComponentTick.TickInterval = (Dist > 3500.f) ? 0.6f : 0.15f;
	if (Dist > 6000.f) return;

	switch (Data->Species)
	{
	case ELDInfectedSpecies::Runner:  TickRunner(Dist); break;
	case ELDInfectedSpecies::Tank:    TickTank(Dist); break;
	case ELDInfectedSpecies::Spitter: TickSpitter(Dist); break;
	default: break; // 夜行者特殊在数值（RefreshStats），无主动技能
	}
}

void ULDInfectedSpeciesComponent::TickRunner(float DistToPlayer)
{
	// 疾跑者扑击：进入扑击距离且冷却好 -> 短暂爆发加速扑向玩家
	ALDInfectedCharacter* Infected = Cast<ALDInfectedCharacter>(GetOwner());
	const float Now = GetWorld()->GetTimeSeconds();
	if (DistToPlayer <= Data->LungeRange && DistToPlayer > Data->AttackRange &&
		Now - LastSpecialTime >= Data->SpecialCooldown)
	{
		LastSpecialTime = Now;
		ACharacter* Player = UGameplayStatics::GetPlayerCharacter(this, 0);
		if (!Player) return;
		const FVector Dir = (Player->GetActorLocation() - Infected->GetActorLocation()).GetSafeNormal();
		// 扑击用 LaunchCharacter 一次性冲量，不改 MaxWalkSpeed（避免状态残留）
		Infected->LaunchCharacter(Dir * Data->MoveSpeedNight * Data->LungeSpeedMultiplier + FVector(0.f, 0.f, 260.f), true, false);
	}
}

void ULDInfectedSpeciesComponent::TickTank(float DistToPlayer)
{
	ALDInfectedCharacter* Infected = Cast<ALDInfectedCharacter>(GetOwner());
	ACharacter* Player = UGameplayStatics::GetPlayerCharacter(this, 0);
	const float Now = GetWorld()->GetTimeSeconds();

	if (bCharging)
	{
		// 冲锋撞击：贴身瞬间结算一次大伤害+击退玩家
		if (!bChargeHitDone && DistToPlayer <= Data->AttackRange * 1.3f)
		{
			bChargeHitDone = true;
			if (ULDDamageReceiverComponent* Receiver = Player->FindComponentByClass<ULDDamageReceiverComponent>())
			{
				FLDDamageInfo Info;
				// 精英倍率 ×1.4（乘序：种类基础 × 精英 × 难度，难度在受击组件后乘）
				Info.BaseDamage = Data->ChargeImpactDamage * Infected->GetEliteDamageMultiplier();
				Info.DamageType = ELDDamageType::Melee;
				Info.KnockbackImpulse = 700.f;
				Info.HitDirection = (Player->GetActorLocation() - Infected->GetActorLocation()).GetSafeNormal();
				Info.Instigator = Infected;
				Receiver->ApplyDamageInfo(Info);
			}
			else
			{
				// 玩家无受击组件时直扣兜底（带来源，死因可追溯）
				FLDDamageInfo Info;
				// 精英倍率 ×1.4（乘序：种类基础 × 精英 × 难度，难度在受击组件后乘）
				Info.BaseDamage = Data->ChargeImpactDamage * Infected->GetEliteDamageMultiplier();
				Info.DamageType = ELDDamageType::Melee;
				Info.Instigator = Infected;
				ULDDamageReceiverComponent::ApplyDamageWithoutReceiver(Player, Info);
			}
		}
		if (Now >= ChargeEndTime || bChargeHitDone)
		{
			bCharging = false;
			RefreshStats(); // 恢复正常移速
		}
		return;
	}

	// 中距离发起冲锋；贴身则地面重击（范围伤害，逼玩家走位）
	if (Now - LastSpecialTime < Data->SpecialCooldown) return;
	if (DistToPlayer > 500.f && DistToPlayer <= 1600.f)
	{
		LastSpecialTime = Now;
		bCharging = true;
		bChargeHitDone = false;
		ChargeEndTime = Now + 2.2f;
		Infected->GetCharacterMovement()->MaxWalkSpeed =
			(bIsNight ? Data->MoveSpeedNight : Data->MoveSpeedDay) * Data->ChargeSpeedMultiplier;
	}
	else if (DistToPlayer <= Data->SlamRadius * 0.8f)
	{
		LastSpecialTime = Now;
		DoSlam();
	}
}

void ULDInfectedSpeciesComponent::DoSlam()
{
	ALDInfectedCharacter* Infected = Cast<ALDInfectedCharacter>(GetOwner());
	ACharacter* Player = UGameplayStatics::GetPlayerCharacter(this, 0);
	if (!Infected || !Player) return;
	if (FVector::Dist(Infected->GetActorLocation(), Player->GetActorLocation()) > Data->SlamRadius) return;
	// 重击前摇/尘土特效在蓝图监听或后续表现线接；此处只结算伤害。
	// 命中震屏已由生存组件受伤入口统一触发（伤害大、幅度自动封顶），
	// 本处不要再单独震，避免双震叠加。
	if (ULDDamageReceiverComponent* Receiver = Player->FindComponentByClass<ULDDamageReceiverComponent>())
	{
		FLDDamageInfo Info;
		Info.BaseDamage = Data->AttackDamage * 1.8f * Infected->GetEliteDamageMultiplier();
		Info.DamageType = ELDDamageType::Melee;
		Info.KnockbackImpulse = 500.f;
		Info.HitDirection = (Player->GetActorLocation() - Infected->GetActorLocation()).GetSafeNormal();
		Info.Instigator = Infected;
		Receiver->ApplyDamageInfo(Info);
	}
	else
	{
		// 玩家无受击组件时直扣兜底（带来源，死因可追溯）
		FLDDamageInfo Info;
		Info.BaseDamage = Data->AttackDamage * 1.8f * Infected->GetEliteDamageMultiplier();
		Info.DamageType = ELDDamageType::Melee;
		Info.Instigator = Infected;
		ULDDamageReceiverComponent::ApplyDamageWithoutReceiver(Player, Info);
	}
}

void ULDInfectedSpeciesComponent::TickSpitter(float DistToPlayer)
{
	// 喷吐者：太近后撤拉开距离（改 AI 移动目标），射程内冷却好就喷吐
	ALDInfectedCharacter* Infected = Cast<ALDInfectedCharacter>(GetOwner());
	ACharacter* Player = UGameplayStatics::GetPlayerCharacter(this, 0);
	if (!Infected || !Player) return;
	const float Now = GetWorld()->GetTimeSeconds();

	if (DistToPlayer < Data->PreferredRange * 0.55f)
	{
		if (ALDInfectedAIController* AI = Cast<ALDInfectedAIController>(Infected->GetController()))
		{
			const FVector Away = Infected->GetActorLocation() +
				(Infected->GetActorLocation() - Player->GetActorLocation()).GetSafeNormal() * Data->PreferredRange;
			AI->MoveToLocation(Away, 80.f);
		}
		return;
	}
	if (DistToPlayer <= Data->PreferredRange * 1.6f && Now - LastSpecialTime >= Data->SpecialCooldown)
	{
		LastSpecialTime = Now;
		DoSpit(Player);
	}
}

void ULDInfectedSpeciesComponent::DoSpit(AActor* Player)
{
	ALDInfectedCharacter* Infected = Cast<ALDInfectedCharacter>(GetOwner());
	if (!Infected || !Player || !SpitProjectileClass) return;

	// 抛物线瞄准：按距离估飞行时间，抬高落点补偿下坠（毒液重力倍率 1.0）
	const FVector Start = Infected->GetActorLocation() + FVector(0.f, 0.f, 70.f);
	const FVector Target = Player->GetActorLocation();
	const float Dist = FVector::Dist(Start, Target);
	const float FlightTime = FMath::Max(Dist / FMath::Max(Data->SpitSpeed, 100.f), 0.1f);
	FVector AimPoint = Target + FVector(0.f, 0.f, 0.5f * 980.f * FlightTime * FlightTime);
	const FVector Direction = (AimPoint - Start).GetSafeNormal();

	FLDProjectileConfig Config;
	Config.Damage.BaseDamage = Data->SpitDamage * Infected->GetEliteDamageMultiplier();
	Config.Damage.DamageType = ELDDamageType::Spit;
	Config.Damage.DamagePerSecond = Data->SpitDamagePerSecond * Infected->GetEliteDamageMultiplier();
	Config.Damage.DamageDuration = Data->SpitDuration;
	Config.Damage.Instigator = Infected;
	Config.Speed = Data->SpitSpeed;
	Config.GravityScale = 1.f;
	Config.LifetimeSeconds = 4.f;
	Config.SplashRadius = 220.f; // 落地溅射，站毒里持续掉血靠 DoT

	const FTransform Transform(Direction.Rotation(), Start);
	AActor* Actor = ObjectPool ? ObjectPool->Acquire(SpitProjectileClass, Transform)
	                           : GetWorld()->SpawnActor<AActor>(SpitProjectileClass, Transform);
	if (ALDProjectile* Spit = Cast<ALDProjectile>(Actor))
	{
		Spit->Launch(Direction, Config, Infected, ObjectPool);
	}
}

#include "LDInfectedAIController.h"
#include "LDInfectedCharacter.h"
#include "LDSurvivalComponent.h" // Survival->IsAlive() 守卫须完整类型
#include "Systems/LDStealthComponent.h" // 玩家潜行感知倍率
#include "Systems/LDLightAttractionComponent.h" // 夜间光源感知倍率
#include "Kismet/GameplayStatics.h"
#include "GameFramework/Character.h"
#include "NavigationSystem.h"
#include "Engine/World.h"

ALDInfectedAIController::ALDInfectedAIController()
{
	PrimaryActorTick.bCanEverTick = true;
	PrimaryActorTick.TickInterval = 0.2f; // AI 降频，省手机功耗
}

void ALDInfectedAIController::ResetForPoolReuse(const FVector& NewHome)
{
	HomeLocation = NewHome;
	NextPatrolTime = 0.f;
	AttractionEndTime = -1.f;
	State = ELDInfectedState::Patrol;
	LastChaseDestination = FVector::ZeroVector;
	LastChaseMoveTime = -10.f;
	StopMovement();
}

void ALDInfectedAIController::AttractToLocation(const FVector& Location, float DurationSeconds)
{
	AttractionLocation = Location;
	AttractionEndTime = (GetWorld() ? GetWorld()->GetTimeSeconds() : 0.f)
		+ FMath::Max(DurationSeconds, 0.f);
}

bool ALDInfectedAIController::IsAttracted() const
{
	return GetWorld() && GetWorld()->GetTimeSeconds() < AttractionEndTime;
}

void ALDInfectedAIController::PickPatrolPoint()
{
	if (UNavigationSystemV1* Nav = FNavigationSystem::GetCurrent<UNavigationSystemV1>(GetWorld()))
	{
		FNavLocation Result;
		if (Nav->GetRandomReachablePointInRadius(HomeLocation, PatrolRadius, Result))
		{
			MoveToLocation(Result.Location, 60.f);
		}
	}
}

void ALDInfectedAIController::Tick(float DeltaSeconds)
{
	Super::Tick(DeltaSeconds);
	ALDInfectedCharacter* Self = Cast<ALDInfectedCharacter>(GetPawn());
	ACharacter* Player = UGameplayStatics::GetPlayerCharacter(this, 0);
	// 池中隐藏/已死不跑 AI（对象池已关控制器 Tick，此为兜底守卫，
	// 防回收路径漏关时隐形怪追击攻击）。
	if (!Self || !Player || Self->IsHidden()
		|| (Self->Survival && !Self->Survival->IsAlive())) return;
	if (HomeLocation.IsNearlyZero()) HomeLocation = Self->GetActorLocation();

	const float Dist = FVector::Dist(Self->GetActorLocation(), Player->GetActorLocation());
	// 感知叠加：潜行减免 x 光源加成，连乘后钳制上下限
	// （蹲伏静止 0.35 最低、站立疾跑 1.35；夜间手电 1.45、
	// 篝火最高 1.30、白天/无光 1.0；例蹲伏静止+手电
	// 0.51、疾跑+手电+篝火钳到 1.90，见光源组件头表）。
	// 玩家未挂对应组件时该项倍率 1.0。每 0.2s 既有降频
	// Tick 查一次组件（FindComponentByClass 只在玩家身上
	// 找，同屏感染者个位数~十余只，开销可忽略；不缓存
	// 指针防玩家 Pawn 更换后悬空；光源倍率是组件 1Hz
	// 评估的缓存值，此处只读不触发扫描）。
	float PerceptionScale = 1.f;
	if (ULDStealthComponent* Stealth =
		Player->FindComponentByClass<ULDStealthComponent>())
	{
		PerceptionScale *= Stealth->GetPerceptionMultiplier();
	}
	if (ULDLightAttractionComponent* LightAttraction =
		Player->FindComponentByClass<ULDLightAttractionComponent>())
	{
		PerceptionScale *= LightAttraction->GetLightPerceptionMultiplier();
	}
	PerceptionScale = FMath::Clamp(PerceptionScale,
		MinCombinedPerceptionMultiplier,
		MaxCombinedPerceptionMultiplier);
	float Sight = (bIsNight ? SightRangeNight : SightRangeDay)
		* PerceptionScale;
	// 追击滞回：已在追击/攻击时脱战距离放宽，蹲下缩小
	// 视距不立即脱战，拉开到滞回外才回巡逻。
	if (State == ELDInfectedState::Chase
		|| State == ELDInfectedState::Attack)
	{
		Sight *= ChaseRetentionMultiplier;
	}

	if (Dist <= Self->AttackRange)
	{
		State = ELDInfectedState::Attack;
		StopMovement();
		Self->TryAttack(Player);
	}
	else if (Dist <= Sight)
	{
		State = ELDInfectedState::Chase;
		const float Now = GetWorld()->GetTimeSeconds();
		const FVector PlayerLoc = Player->GetActorLocation();
		if (Now - LastChaseMoveTime >= 0.6f
			|| FVector::DistSquared(PlayerLoc, LastChaseDestination)
				> 200.f * 200.f)
		{
			LastChaseMoveTime = Now;
			LastChaseDestination = PlayerLoc;
			MoveToActor(Player, Self->AttackRange * 0.8f);
		}
	}
	else if (IsAttracted())
	{
		// 噪音吸引：只改巡逻目标点走向噪音源（发电机），
		// 不直接仇恨玩家；到点附近停步等脉冲续期/过期回巡逻
		State = ELDInfectedState::Patrol;
		if (FVector::Dist2D(Self->GetActorLocation(), AttractionLocation) > 150.f)
		{
			MoveToLocation(AttractionLocation, 80.f);
		}
	}
	else
	{
		State = ELDInfectedState::Patrol;
		const float Now = GetWorld()->GetTimeSeconds();
		if (Now >= NextPatrolTime)
		{
			NextPatrolTime = Now + FMath::FRandRange(4.f, 8.f);
			PickPatrolPoint();
		}
	}
}

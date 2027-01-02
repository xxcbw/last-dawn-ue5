#include "Systems/LDStealthComponent.h"
#include "Components/CapsuleComponent.h"
#include "Engine/World.h"
#include "GameFramework/Character.h"
#include "GameFramework/CharacterMovementComponent.h"

ULDStealthComponent::ULDStealthComponent()
{
	PrimaryComponentTick.bCanEverTick = false; // 无 Tick，事件驱动+纯查询
}

void ULDStealthComponent::BeginPlay()
{
	Super::BeginPlay();
	EnsureMovementConfigured();
}

ACharacter* ULDStealthComponent::GetOwnerCharacter() const
{
	return Cast<ACharacter>(GetOwner());
}

void ULDStealthComponent::EnsureMovementConfigured()
{
	ACharacter* OwnerChar = GetOwnerCharacter();
	if (!OwnerChar)
	{
		return;
	}
	UCharacterMovementComponent* Move = OwnerChar->GetCharacterMovement();
	UCapsuleComponent* Capsule = OwnerChar->GetCapsuleComponent();
	if (!Move || !Capsule)
	{
		return;
	}
	// 站立半高只在未蹲伏时缓存：蹲伏中胶囊已缩，读到的
	// 是蹲伏半高，拿它当站立目标会让净空检查永远通过。
	if (!bCrouching && StandingHalfHeight <= 0.f)
	{
		StandingHalfHeight = Capsule->GetUnscaledCapsuleHalfHeight();
	}
	// 原生蹲伏三件套：允许蹲、蹲伏半高、蹲行速度初值。
	// MaxWalkSpeedCrouched 之后由主角 Tick 每帧按感染/涉水
	// 倍率连乘重写（见 ALDPlayerCharacter::Tick），这里的
	// 初值只覆盖构造到首帧 Tick 之间的窗口。
	Move->NavAgentProps.bCanCrouch = true;
	Move->CrouchedHalfHeight = CrouchHalfHeight;
	Move->MaxWalkSpeedCrouched = Move->MaxWalkSpeed * CrouchSpeedMultiplier;
}

bool ULDStealthComponent::CanStandUp() const
{
	if (!bCrouching)
	{
		return true;
	}
	ACharacter* OwnerChar = GetOwnerCharacter();
	UWorld* World = GetWorld();
	if (!OwnerChar || !World)
	{
		return false;
	}
	UCapsuleComponent* Capsule = OwnerChar->GetCapsuleComponent();
	if (!Capsule)
	{
		return false;
	}
	const float StandHalf = StandingHalfHeight > 0.f
		? StandingHalfHeight
		: Capsule->GetUnscaledCapsuleHalfHeight();
	const float CrouchHalf = Capsule->GetScaledCapsuleHalfHeight();
	// 脚底不动、胶囊中心上移半高差即站立中心；测试胶囊
	// 半径/半高各略缩并整体抬 2cm，防脚底贴地把地面误报
	// 成头顶遮挡（宁可边缘情况放行站起，也不把人锁死在
	// 蹲伏——引擎 UnCrouch 自身还有一层碰撞调整兜底）。
	const FVector StandCenter = OwnerChar->GetActorLocation()
		+ FVector(0.f, 0.f, (StandHalf - CrouchHalf) + 2.f);
	const float TestRadius = FMath::Max(
		Capsule->GetScaledCapsuleRadius() - 4.f, 8.f);
	const float TestHalfHeight = FMath::Max(StandHalf - 4.f, TestRadius);
	FCollisionQueryParams QueryParams(
		SCENE_QUERY_STAT(LDStealthStandUp), false, OwnerChar);
	// ECC_Pawn 通道：与角色胶囊同口径，只测会挡住角色的
	// 阻挡物（墙/天花板/建筑构件），不测只触发重叠的
	// 拾取物/触发器。
	const bool bBlocked = World->OverlapBlockingTestByChannel(
		StandCenter, FQuat::Identity, ECC_Pawn,
		FCollisionShape::MakeCapsule(TestRadius, TestHalfHeight),
		QueryParams);
	return !bBlocked;
}

bool ULDStealthComponent::SetCrouching(bool bWantCrouch)
{
	if (bWantCrouch == bCrouching)
	{
		return true;
	}
	ACharacter* OwnerChar = GetOwnerCharacter();
	if (!OwnerChar)
	{
		return false;
	}
	EnsureMovementConfigured();
	if (bWantCrouch)
	{
		// 原生 Crouch 只登记意图，胶囊收缩在移动组件下一次
		// 更新执行；本组件状态先行，HUD 钮面与感知倍率
		// 立即跟随，不等一帧。
		OwnerChar->Crouch();
	}
	else
	{
		if (!CanStandUp())
		{
			return false; // 头顶有遮挡，保持蹲伏，HUD 弹 Toast
		}
		OwnerChar->UnCrouch();
	}
	bCrouching = bWantCrouch;
	OnCrouchChanged.Broadcast(bCrouching);
	return true;
}

bool ULDStealthComponent::ToggleCrouch()
{
	return SetCrouching(!bCrouching);
}

void ULDStealthComponent::ResetToStanding()
{
	if (!bCrouching)
	{
		return;
	}
	// 死亡/读档强制站立：落点是营地/存档位置，站立空间
	// 由关卡保证，不做净空检查防把人卡在蹲伏读档。
	if (ACharacter* OwnerChar = GetOwnerCharacter())
	{
		OwnerChar->UnCrouch();
	}
	bCrouching = false;
	OnCrouchChanged.Broadcast(false);
}

ELDStealthPosture ULDStealthComponent::GetPosture() const
{
	const AActor* Owner = GetOwner();
	const float Speed2D = Owner ? Owner->GetVelocity().Size2D() : 0.f;
	if (bCrouching)
	{
		return Speed2D <= StillSpeedThreshold
			? ELDStealthPosture::CrouchedStill
			: ELDStealthPosture::CrouchedMoving;
	}
	if (Speed2D <= StillSpeedThreshold)
	{
		return ELDStealthPosture::StandingStill;
	}
	return Speed2D > SprintSpeedThreshold
		? ELDStealthPosture::Sprinting
		: ELDStealthPosture::StandingWalking;
}

float ULDStealthComponent::GetPerceptionMultiplier() const
{
	float PostureMultiplier = PerceptionStandingWalking;
	switch (GetPosture())
	{
	case ELDStealthPosture::CrouchedStill:   PostureMultiplier = PerceptionCrouchedStill; break;
	case ELDStealthPosture::CrouchedMoving:  PostureMultiplier = PerceptionCrouchedMoving; break;
	case ELDStealthPosture::StandingStill:   PostureMultiplier = PerceptionStandingStill; break;
	case ELDStealthPosture::Sprinting:       PostureMultiplier = PerceptionSprinting; break;
	case ELDStealthPosture::StandingWalking:
	default:                                 PostureMultiplier = PerceptionStandingWalking; break;
	}
	// 装备修正连乘（迷彩套整套约 0.727、主角侧钳下限
	// 0.65，setter 硬守卫钳 0.5~1.0，见 Docs/CamoSet.md）
	return PostureMultiplier
		* FMath::Clamp(EquipmentPerceptionMultiplier, 0.5f, 1.0f);
}

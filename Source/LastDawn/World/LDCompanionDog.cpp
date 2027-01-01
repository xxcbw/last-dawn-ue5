#include "World/LDCompanionDog.h"
#include "Animation/AnimSequence.h"
#include "Components/CapsuleComponent.h"
#include "Components/SkeletalMeshComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/SkeletalMesh.h"
#include "Engine/StaticMesh.h"
#include "Engine/World.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "Kismet/GameplayStatics.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "Math/NumericLimits.h"
#include "UObject/ConstructorHelpers.h"
#include "Combat/LDDamageReceiverComponent.h"
#include "Combat/LDCombatTypes.h"      // FLDDamageInfo（扑咬组装）
#include "LDInfectedAIController.h"    // 感染者追击状态（索敌判定）
#include "LDInfectedCharacter.h"       // 助攻目标类型过滤
#include "LDSurvivalComponent.h"
#include "World/LDWildlifeAnimal.h"   // LDAnimalWastelandTint 共用罩色 helper
#include "Systems/LDInventoryComponent.h" // 喂食扣物品
#include "Systems/LDSaveSubsystem.h"     // MarkDirty（关键状态变化标脏）
#include "Systems/LDDogGearComponent.h" // 犬装备三槽（构造自带/警戒倍率）

DEFINE_LOG_CATEGORY_STATIC(LogLDCompanionDog, Log, All);

namespace
{
	// 水平方向归一化（移动不看 Z，坡度交给 CharacterMovement）
	FVector FlatNormal(const FVector& V, const FVector& Fallback)
	{
		FVector Flat(V.X, V.Y, 0.f);
		return Flat.Normalize() ? Flat : Fallback;
	}

	// 喂食食物表（优先序 = 数组序）：先扣便宜的生肉/生鱼/食料，
	// 烤鱼/烤食留给玩家自己吃，最后才动。ItemId 与 LDItemTypes
	// 内置默认表对齐（RawMeat/RawFish/Food/CookedFish/CookedFood
	// 均已登记）。恢复量骨架值：烤的回得多，符合加工价值。
	struct FFoodEntry { const TCHAR* ItemId; float Hunger; float Heal; };
	const FFoodEntry FoodTable[] = {
		{ TEXT("RawMeat"),    35.f, 15.f },
		{ TEXT("RawFish"),    30.f, 12.f },
		{ TEXT("Food"),       30.f, 10.f },
		{ TEXT("CookedFish"), 55.f, 25.f },
		{ TEXT("CookedFood"), 60.f, 30.f },
	};

	// 狗网格约定路径（与野生动物 SpeciesMeshRef 同规则：
	// 源 Models/FBX format/animal-dog.fbx 消毒后落此路径）。
	// animal-dog.fbx 已于 2027-01-01 从 Kenney Cube Pets 3.0
	// 官方整包补入（CC0，见 AssetManifest 第 13 节）；跑
	// import_cc0_assets.py 导入后生效，未导入时加载失败走占位盒。
	TSoftObjectPtr<USkeletalMesh> DogMeshRef()
	{
		return TSoftObjectPtr<USkeletalMesh>(FSoftObjectPath(
			TEXT("/Game/Wildlife/Imported/Kenney_CubePets/Models/FBX_format/animal_dog.animal_dog")));
	}

	// 末世罩色：基准灰黄 (0.72,0.68,0.58) 按黄褐毛色微调偏暖，
	// 饱和 0.6 与母材质默认同档（压饱和约 40%）；与五物种罩色
	// 表同口径（LDWildlifeAnimal.cpp SpeciesWastelandTint），
	// 生效条件见 LDAnimalWastelandTint 三条路径注释
	const FLinearColor DogWastelandTint(0.76f, 0.66f, 0.52f);
	constexpr float DogWastelandSaturation = 0.6f;

	// 胶囊尺寸：中型犬（半径 34 / 半高 45，总高 90cm，头顶约 70cm）
	constexpr float DogCapsuleRadius = 34.f;
	constexpr float DogCapsuleHalfHeight = 45.f;
	// 占位盒尺寸（身长/宽/高、头边长 cm）
	const FVector BodySize(95.f, 42.f, 60.f);
	constexpr float HeadSize = 38.f;
}

ALDCompanionDog::ALDCompanionDog()
{
	// 行为走 4Hz 定时器；Actor Tick 只作距离门控的视觉更新
	PrimaryActorTick.bCanEverTick = true;
	PrimaryActorTick.bStartWithTickEnabled = false;
	PrimaryActorTick.TickInterval = 1.f / 30.f;
	BreathingPhaseOffset = FMath::FRandRange(0.f, 2.f * PI);
	CachedAnims.SetNum(3); // Idle/Walk/Run，空=未解析或无资产
	AIControllerClass = nullptr;
	AutoPossessAI = EAutoPossessAI::Disabled;
	bUseControllerRotationPitch = false;
	bUseControllerRotationYaw = false;
	bUseControllerRotationRoll = false;

	DogMesh = DogMeshRef();

	if (UCapsuleComponent* Capsule = GetCapsuleComponent())
	{
		Capsule->InitCapsuleSize(DogCapsuleRadius, DogCapsuleHalfHeight);
	}
	UCharacterMovementComponent* Move = GetCharacterMovement();
	Move->bOrientRotationToMovement = false; // 朝向由步进平滑转 Yaw
	Move->JumpZVelocity = 0.f;              // 犬不跳（扑咬走 Launch）
	Move->MaxWalkSpeed = FollowRunSpeed;
	// 步进 0.25s 覆写水平速度，步进间靠移动组件积分；关步行
	// 刹车防速度在两次覆写间被刹掉（与野生动物同口径）
	Move->BrakingDecelerationWalking = 0.f;
	Move->GroundFriction = 2.f;
	Move->MaxAcceleration = 2600.f;

	// 占位盒身+头（引擎 Cube，无碰撞不投阴影，纯视觉兜底）
	static ConstructorHelpers::FObjectFinder<UStaticMesh> CubeMesh(
		TEXT("/Engine/BasicShapes/Cube.Cube"));
	PlaceholderBody = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("PlaceholderBody"));
	PlaceholderBody->SetupAttachment(RootComponent);
	PlaceholderBody->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	PlaceholderBody->SetCastShadow(false);
	PlaceholderBody->SetReceivesDecals(false);
	if (CubeMesh.Succeeded()) { PlaceholderBody->SetStaticMesh(CubeMesh.Object); }
	PlaceholderHead = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("PlaceholderHead"));
	PlaceholderHead->SetupAttachment(RootComponent);
	PlaceholderHead->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	PlaceholderHead->SetCastShadow(false);
	PlaceholderHead->SetReceivesDecals(false);
	if (CubeMesh.Succeeded()) { PlaceholderHead->SetStaticMesh(CubeMesh.Object); }
	// 骨骼网格不吃碰撞（命中认胶囊 ECC_Pawn，与感染者/动物一致）
	if (GetMesh())
	{
		GetMesh()->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	}

	Survival = CreateDefaultSubobject<ULDSurvivalComponent>(TEXT("Survival"));
	// 只当血量载体：衰减清零 + 关 Tick，饥饿走本类 Hunger 字段
	// （太饿不助攻、不饿死，与野生动物/NPC 同口径）
	Survival->MaxHealth = MaxHealth;
	Survival->Health = MaxHealth * UnadoptedHealthFraction;
	Survival->FoodDecayPerSec = 0.f;
	Survival->WaterDecayPerSec = 0.f;
	Survival->StarveDamagePerSec = 0.f;
	Survival->PrimaryComponentTick.bCanEverTick = false;

	DamageReceiver = CreateDefaultSubobject<ULDDamageReceiverComponent>(TEXT("DamageReceiver"));
	// LootTable 保持空：犬不掉落。硬直阈值偏高，助攻中不易被
	// 小怪一下打断；击退抗性中等。
	DamageReceiver->HeadWeaknessMultiplier = 1.5f;
	DamageReceiver->StaggerThreshold = 35.f;
	DamageReceiver->StaggerDuration = 0.5f;
	DamageReceiver->KnockbackResistance = 0.4f;
	DamageReceiver->FallbackMaxHealth = MaxHealth;

	Gear = CreateDefaultSubobject<ULDDogGearComponent>(TEXT("Gear"));

	RefreshPlaceholderVisual(/*bApplyMaterial=*/false);
	ApplyPose();
}

void ALDCompanionDog::BeginPlay()
{
	Super::BeginPlay();
	StayLocation = GetActorLocation();
	if (Survival && !bDeathBound)
	{
		Survival->OnDeath.AddDynamic(this, &ALDCompanionDog::HandleSurvivalDeath);
		bDeathBound = true;
	}
	if (DamageReceiver)
	{
		DamageReceiver->OnDamaged.AddUniqueDynamic(this, &ALDCompanionDog::HandleDamaged);
	}
	if (Survival)
	{
		Survival->MaxHealth = MaxHealth;
		if (!bAdopted)
		{
			// 未收服预置态：受伤低血量（读档 ImportState 会覆写）
			Survival->Health = MaxHealth * UnadoptedHealthFraction;
		}
	}
	ApplyDogMesh();
	ApplyPose();
	LastStepAt = NowSeconds();
	if (!IsHidden())
	{
		ScheduleNextStep(FMath::FRandRange(0.05f, 0.25f));
	}
	RefreshVisualGate();
}

void ALDCompanionDog::EndPlay(const EEndPlayReason::Type EndPlayReason)
{
	if (UWorld* World = GetWorld())
	{
		World->GetTimerManager().ClearTimer(StepTimer);
	}
	RestoreBiteSlow(); // 不把减速残留在目标身上
	if (ULDDamageReceiverComponent* Receiver = BoundPlayerReceiver.Get())
	{
		Receiver->OnDamaged.RemoveDynamic(this, &ALDCompanionDog::HandlePlayerDamaged);
	}
	if (Survival)
	{
		Survival->OnDeath.RemoveDynamic(this, &ALDCompanionDog::HandleSurvivalDeath);
	}
	if (DamageReceiver)
	{
		DamageReceiver->OnDamaged.RemoveDynamic(this, &ALDCompanionDog::HandleDamaged);
	}
	Super::EndPlay(EndPlayReason);
}

float ALDCompanionDog::NowSeconds() const
{
	return GetWorld() ? GetWorld()->GetTimeSeconds() : 0.f;
}

AActor* ALDCompanionDog::ResolvePlayer()
{
	if (AActor* Cached = CachedPlayer.Get())
	{
		return Cached;
	}
	ACharacter* Player = UGameplayStatics::GetPlayerCharacter(this, 0);
	CachedPlayer = Player;
	if (Player)
	{
		BindPlayerReceiver(Player);
	}
	return Player;
}

void ALDCompanionDog::BindPlayerReceiver(AActor* Player)
{
	ULDDamageReceiverComponent* Receiver = Player
		? Player->FindComponentByClass<ULDDamageReceiverComponent>() : nullptr;
	if (BoundPlayerReceiver.Get() == Receiver)
	{
		return;
	}
	if (ULDDamageReceiverComponent* Old = BoundPlayerReceiver.Get())
	{
		Old->OnDamaged.RemoveDynamic(this, &ALDCompanionDog::HandlePlayerDamaged);
	}
	BoundPlayerReceiver = Receiver;
	if (Receiver)
	{
		Receiver->OnDamaged.AddUniqueDynamic(this, &ALDCompanionDog::HandlePlayerDamaged);
	}
}

void ALDCompanionDog::SetState(ELDCompanionDogState NewState)
{
	if (State == NewState)
	{
		return;
	}
	const ELDCompanionDogState OldState = State;
	State = NewState;
	OnStateChanged.Broadcast(OldState, NewState);
	RefreshVisualGate();
}

void ALDCompanionDog::EnterModeState()
{
	AssistTarget.Reset();
	SetState(Mode == ELDCompanionDogMode::Stay
		? ELDCompanionDogState::Stay : ELDCompanionDogState::Follow);
}

void ALDCompanionDog::StopMoving()
{
	if (UCharacterMovementComponent* Move = GetCharacterMovement())
	{
		Move->Velocity.X = 0.f;
		Move->Velocity.Y = 0.f;
	}
}

void ALDCompanionDog::FaceToward(const FVector& WorldPoint,
	float DeltaSeconds, float TurnInterpSpeed)
{
	const FVector To = WorldPoint - GetActorLocation();
	if (To.SizeSquared2D() < 1.f)
	{
		return;
	}
	const FRotator TargetRot(0.f, To.Rotation().Yaw, 0.f);
	SetActorRotation(FMath::RInterpTo(GetActorRotation(), TargetRot,
		DeltaSeconds, TurnInterpSpeed));
}

void ALDCompanionDog::SteerToward(const FVector& Direction, float Speed,
	float DeltaSeconds)
{
	UCharacterMovementComponent* Move = GetCharacterMovement();
	if (!Move)
	{
		return;
	}
	// 击退/扑咬后摇、硬直、坠落期间不覆写速度
	if (NowSeconds() < SteeringPauseUntil
		|| (DamageReceiver && DamageReceiver->IsStaggered())
		|| Move->MovementMode == MOVE_Falling)
	{
		return;
	}
	const FVector Dir = FlatNormal(Direction, GetActorForwardVector());
	Move->Velocity.X = Dir.X * Speed;
	Move->Velocity.Y = Dir.Y * Speed;
	FaceToward(GetActorLocation() + Dir * 100.f, DeltaSeconds, 10.f);
}

void ALDCompanionDog::ScheduleNextStep(float Interval)
{
	if (!GetWorld() || IsHidden())
	{
		return;
	}
	// ±15% 抖动：与其它低频 AI 错峰，不与感染者步进同帧齐发
	LastStepInterval = FMath::Max(Interval, 0.02f)
		* FMath::FRandRange(0.85f, 1.15f);
	GetWorld()->GetTimerManager().SetTimer(StepTimer, this,
		&ALDCompanionDog::StepBehavior, LastStepInterval, /*bLoop=*/false);
}

// ============================================================================
// 低频决策步进（4Hz；休眠 2s 只查距离；倒地 1s 查复起）
// ============================================================================
void ALDCompanionDog::StepBehavior()
{
	if (IsHidden())
	{
		StopMoving();
		RefreshVisualGate();
		return; // 不重排：显形后集成方/读档路径重启（BeginPlay 口径）
	}
	const float Now = NowSeconds();
	const float Dt = FMath::Clamp(Now - LastStepAt, 0.f, 5.f);
	LastStepAt = Now;
	AActor* Player = ResolvePlayer();
	const float PlayerDist = Player
		? FVector::Dist(GetActorLocation(), Player->GetActorLocation())
		: TNumericLimits<float>::Max();

	CheckSlowExpiry();

	// 饥饿衰减只在已收服且未倒地时走（未收服/倒地不饿死）
	if (bAdopted && State != ELDCompanionDogState::Downed)
	{
		Hunger = FMath::Max(0.f, Hunger - HungerDecayPerSec * Dt);
	}

	// —— 倒地：等喂食或自动复起，1s 一拍 ——
	if (State == ELDCompanionDogState::Downed)
	{
		StopMoving();
		if (Now - DownedSince >= AutoReviveSeconds)
		{
			Revive(ReviveHealthFraction, /*bFed=*/false);
		}
		ScheduleNextStep(1.0f);
		return;
	}

	// —— 未收服：侧卧待在营地，玩家远距休眠 ——
	if (!bAdopted)
	{
		StopMoving();
		const bool bWantDormant = PlayerDist > 6000.f;
		if (bWantDormant != bDormant)
		{
			bDormant = bWantDormant;
			if (UCharacterMovementComponent* Move = GetCharacterMovement())
			{
				Move->SetComponentTickEnabled(!bDormant);
			}
			RefreshVisualGate();
		}
		ScheduleNextStep(bDormant ? 2.0f : 0.5f);
		return;
	}

	// —— 已收服 ——
	// 待命且玩家远距：休眠（守卫扫描也停，玩家不在附近没人看；
	// 玩家回来 54m 内唤醒。跟随模式不休眠，传送保证在玩家身边）
	if (Mode == ELDCompanionDogMode::Stay && State != ELDCompanionDogState::Assist)
	{
		const bool bWantDormant = PlayerDist > 6000.f;
		if (bWantDormant)
		{
			if (!bDormant)
			{
				bDormant = true;
				StopMoving();
				if (UCharacterMovementComponent* Move = GetCharacterMovement())
				{
					Move->SetComponentTickEnabled(false);
				}
				RefreshVisualGate();
			}
			ScheduleNextStep(2.0f);
			return;
		}
		if (bDormant && PlayerDist <= 5400.f)
		{
			bDormant = false;
			if (UCharacterMovementComponent* Move = GetCharacterMovement())
			{
				Move->SetComponentTickEnabled(true);
			}
			RefreshVisualGate();
		}
	}

	// 助攻目标维护：太饿不助攻；目标失效/太远收手回模式行为
	if (State == ELDCompanionDogState::Assist)
	{
		if (IsTooHungryToAssist()
			|| !IsValidAssistTarget(AssistTarget.Get(), Player))
		{
			EnterModeState();
		}
		else
		{
			StepAssist(LastStepInterval, Player);
			ScheduleNextStep(0.25f);
			return;
		}
	}
	// 无目标时索敌（太饿跳过；玩家不在场跳过）
	if (!IsTooHungryToAssist() && Player && PlayerDist <= 6000.f)
	{
		ScanForAssistTarget(Player);
		if (State == ELDCompanionDogState::Assist)
		{
			StepAssist(LastStepInterval, Player);
			ScheduleNextStep(0.25f);
			return;
		}
	}

	if (Mode == ELDCompanionDogMode::Stay)
	{
		// 待命：回待命点附近站好，面向玩家（有则）或保持朝向
		const float ToStay = FVector::Dist2D(GetActorLocation(), StayLocation);
		if (ToStay > 150.f)
		{
			SteerToward(StayLocation - GetActorLocation(),
				FollowWalkSpeed, LastStepInterval);
		}
		else
		{
			StopMoving();
			if (Player && PlayerDist < 1500.f)
			{
				FaceToward(Player->GetActorLocation(), LastStepInterval, 3.f);
			}
		}
	}
	else // Follow
	{
		if (!Player)
		{
			StopMoving(); // 玩家 Pawn 未就绪/换 Pawn 中，原地等
		}
		else if (PlayerDist > TeleportDistance
			&& Now - LastTeleportAt > 2.f)
		{
			TeleportBehindPlayer(Player);
		}
		else if (PlayerDist > FollowStartDistance)
		{
			// 距离越远跑越快：5~10m 小跑，>10m 全速追赶
			const float Speed = FMath::GetMappedRangeValueClamped(
				FVector2D(FollowStartDistance, 1200.f),
				FVector2D(FollowWalkSpeed, FollowRunSpeed), PlayerDist);
			SteerToward(Player->GetActorLocation() - GetActorLocation(),
				Speed, LastStepInterval);
		}
		else if (PlayerDist <= FollowStopDistance)
		{
			StopMoving();
			// 贴近时面向玩家移动方向（并排感），玩家静止则看玩家
			const FVector PlayerVel = Player->GetVelocity();
			if (PlayerVel.SizeSquared2D() > 10000.f)
			{
				FaceToward(GetActorLocation() + PlayerVel,
					LastStepInterval, 4.f);
			}
			else
			{
				FaceToward(Player->GetActorLocation(), LastStepInterval, 3.f);
			}
		}
		// 3~5m 带内保持当前速度滑行/静止（迟滞，不抖）
	}
	ScheduleNextStep(0.25f);
}

void ALDCompanionDog::TeleportBehindPlayer(AActor* Player)
{
	if (!Player)
	{
		return;
	}
	LastTeleportAt = NowSeconds();
	// 玩家身后 3.5m、侧偏 1m（不与玩家重叠、不挡镜头正后方）
	const FVector Behind = Player->GetActorLocation()
		- Player->GetActorForwardVector() * 350.f
		+ Player->GetActorRightVector() * 100.f;
	FVector Dest = Behind;
	// 地面吸附：从上方 3m 向下射线找地面，失败用玩家高度
	if (UWorld* World = GetWorld())
	{
		FHitResult Hit;
		FCollisionQueryParams Params;
		Params.AddIgnoredActor(this);
		Params.AddIgnoredActor(Player);
		if (World->LineTraceSingleByChannel(Hit,
			Behind + FVector(0.f, 0.f, 300.f),
			Behind - FVector(0.f, 0.f, 600.f),
			ECC_WorldStatic, Params))
		{
			Dest = Hit.Location + FVector(0.f, 0.f, DogCapsuleHalfHeight + 2.f);
		}
	}
	SetActorLocation(Dest, /*bSweep=*/false, nullptr,
		ETeleportType::TeleportPhysics);
	StopMoving();
	FaceToward(Player->GetActorLocation(), 1.f, 100.f);
	UE_LOG(LogLDCompanionDog, Log, TEXT("伙伴犬距玩家太远，传送到身后防丢"));
}

bool ALDCompanionDog::TeleportForFastTravel(AActor* Player)
{
	// 资格（见头文件）：已收服+跟随模式+未倒地才随传；待命守
	// 营地、倒地走不了赶路这段、未收服都留在原地。
	if (!Player || IsHidden() || !bAdopted
		|| Mode != ELDCompanionDogMode::Follow
		|| State == ELDCompanionDogState::Downed)
	{
		return false;
	}
	UWorld* World = GetWorld();
	if (!World)
	{
		return false;
	}
	// 落点候选（玩家落点旁，口径同摩托车下车：逐个探地面+
	// 胶囊重叠清障防卡墙，全卡用首选兜底）：右/左 1.8m 优先
	// （并排感、不挡镜头），再右后/左后/正后。
	const FVector PlayerLoc = Player->GetActorLocation();
	const FVector Fwd = FlatNormal(Player->GetActorForwardVector(),
		FVector::ForwardVector);
	const FVector Right = FlatNormal(Player->GetActorRightVector(),
		FVector::RightVector);
	const FVector Candidates[] = {
		PlayerLoc + Right * 180.f,
		PlayerLoc - Right * 180.f,
		PlayerLoc - Fwd * 220.f + Right * 140.f,
		PlayerLoc - Fwd * 220.f - Right * 140.f,
		PlayerLoc - Fwd * 300.f };
	FVector Chosen = Candidates[0];
	bool bFoundClear = false;
	for (const FVector& Candidate : Candidates)
	{
		// 地面吸附（同 TeleportBehindPlayer：上方 3m 向下射线；
		// 探不到用玩家脚底对齐高度，不扔进地下）
		FVector Spot = Candidate;
		Spot.Z = PlayerLoc.Z - (96.f - DogCapsuleHalfHeight);
		FHitResult Hit;
		FCollisionQueryParams TraceParams;
		TraceParams.AddIgnoredActor(this);
		TraceParams.AddIgnoredActor(Player);
		if (World->LineTraceSingleByChannel(Hit,
			Candidate + FVector(0.f, 0.f, 300.f),
			Candidate - FVector(0.f, 0.f, 600.f),
			ECC_WorldStatic, TraceParams))
		{
			Spot.Z = Hit.Location.Z + DogCapsuleHalfHeight + 2.f;
		}
		if (!bFoundClear)
		{
			Chosen = Spot; // 先记首选，全卡时用它兜底
		}
		// 胶囊清障：按犬胶囊略缩一圈（半径 34->30、半高 45->40，
		// 同摩托车下车缩圈口径），贴墙但站得下的位置不误判。
		FCollisionQueryParams OverlapParams;
		OverlapParams.AddIgnoredActor(this);
		OverlapParams.AddIgnoredActor(Player);
		if (!World->OverlapBlockingTestByChannel(Spot, FQuat::Identity,
			ECC_Pawn, FCollisionShape::MakeCapsule(30.f, 40.f),
			OverlapParams))
		{
			Chosen = Spot;
			bFoundClear = true;
			break;
		}
	}
	// 清助攻/减速记账回跟随：不把旧区的战斗带到新落点
	RestoreBiteSlow();
	AssistTarget.Reset();
	AssistTargetPriorityUntil = 0.f;
	EnterModeState(); // Follow（模式已校验）
	if (bDormant)
	{
		bDormant = false;
		if (UCharacterMovementComponent* Move = GetCharacterMovement())
		{
			Move->SetComponentTickEnabled(true);
		}
	}
	LastTeleportAt = NowSeconds();
	SetActorLocation(Chosen, /*bSweep=*/false, nullptr,
		ETeleportType::TeleportPhysics);
	StopMoving();
	FaceToward(PlayerLoc, 1.f, 100.f);
	RefreshVisualGate();
	ULDSaveSubsystem::MarkDirty(this); // 犬位置随存档落盘（v13 字段，不升版）
	UE_LOG(LogLDCompanionDog, Log, TEXT("伙伴犬随快速旅行传送到玩家落点旁"));
	return true;
}

// ============================================================================
// 战斗助攻
// ============================================================================
bool ALDCompanionDog::IsValidAssistTarget(AActor* Target, const AActor* Player) const
{
	ALDInfectedCharacter* Infected = Cast<ALDInfectedCharacter>(Target);
	if (!Infected || !Infected->Survival || !Infected->Survival->IsAlive())
	{
		return false;
	}
	// 目标离玩家太远收手（玩家已脱战/跑远，犬不恋战）；
	// 待命模式另加守卫半径（不追出营地）
	if (Player && FVector::Dist(Target->GetActorLocation(),
		Player->GetActorLocation()) > AssistLeashDistance)
	{
		return false;
	}
	if (Mode == ELDCompanionDogMode::Stay
		&& FVector::Dist2D(Target->GetActorLocation(), StayLocation)
			> (Gear ? Gear->ApplyAlertRadius(StayGuardRadius) : StayGuardRadius) + 600.f)
	{
		return false;
	}
	return true;
}

void ALDCompanionDog::ScanForAssistTarget(AActor* Player)
{
	if (!Player || !GetWorld())
	{
		return;
	}
	// 玩家指定目标优先窗口内不扫描覆盖
	if (NowSeconds() < AssistTargetPriorityUntil
		&& IsValidAssistTarget(AssistTarget.Get(), Player))
	{
		return;
	}
	// 小半径 Overlap（4Hz、单只犬）：找玩家身边正在追击/攻击的
	// 感染者。感染者普攻直扣生存组件抓不到事件，扫描是主通道。
	TArray<FOverlapResult> Overlaps;
	FCollisionQueryParams Params;
	Params.AddIgnoredActor(this);
	Params.AddIgnoredActor(Player);
	if (!GetWorld()->OverlapMultiByChannel(Overlaps,
		Player->GetActorLocation(), FQuat::Identity, ECC_Pawn,
		FCollisionShape::MakeSphere(
			Gear ? Gear->ApplyAlertRadius(AssistScanRadius) : AssistScanRadius), Params))
	{
		return;
	}
	AActor* Best = nullptr;
	float BestDistSq = TNumericLimits<float>::Max();
	for (const FOverlapResult& Overlap : Overlaps)
	{
		ALDInfectedCharacter* Infected =
			Cast<ALDInfectedCharacter>(Overlap.GetActor());
		if (!Infected || !Infected->Survival || !Infected->Survival->IsAlive())
		{
			continue;
		}
		// 待命守卫：只管待命点附近的
		if (Mode == ELDCompanionDogMode::Stay
			&& FVector::Dist2D(Infected->GetActorLocation(), StayLocation)
				> (Gear ? Gear->ApplyAlertRadius(StayGuardRadius) : StayGuardRadius))
		{
			continue;
		}
		// 判定「正在打玩家」：AI 处于追击/攻击，或已贴到玩家 6.5m 内
		// （巡逻路过的不主动招惹，避免犬无故开怪）
		bool bThreatening = FVector::DistSquared(
			Infected->GetActorLocation(), Player->GetActorLocation())
			< FMath::Square(650.f);
		if (!bThreatening)
		{
			if (ALDInfectedAIController* AI =
				Cast<ALDInfectedAIController>(Infected->GetController()))
			{
				bThreatening = AI->State != ELDInfectedState::Patrol;
			}
		}
		if (!bThreatening)
		{
			continue;
		}
		const float DistSq = FVector::DistSquared(
			Infected->GetActorLocation(), Player->GetActorLocation());
		if (DistSq < BestDistSq)
		{
			BestDistSq = DistSq;
			Best = Infected;
		}
	}
	if (Best)
	{
		// 项圈提前预警：新威胁进入警戒半径即示警（30s 节流
		// 防刷屏；预警秒数是设计目标，时机以进入半径为准）
		if (Gear && Gear->GetEarlyWarningSeconds() > 0.f
			&& Best != AssistTarget.Get()
			&& NowSeconds() - LastEarlyWarningAt >= 30.f)
		{
			LastEarlyWarningAt = NowSeconds();
			OnDogMessage.Broadcast(FText::FromString(
				TEXT("伙伴犬在示警：感染者接近")));
		}
		SetAssistTarget(Best, /*bPlayerDesignated=*/false);
	}
}

void ALDCompanionDog::SetAssistTarget(AActor* Target, bool bPlayerDesignated)
{
	if (!bAdopted || State == ELDCompanionDogState::Downed
		|| IsTooHungryToAssist() || !Target)
	{
		return;
	}
	AssistTarget = Target;
	if (bPlayerDesignated)
	{
		AssistTargetPriorityUntil = NowSeconds() + 6.f;
	}
	SetState(ELDCompanionDogState::Assist);
	// 立即步进一拍，不等下一决策周期（助攻要跟手）
	ScheduleNextStep(0.05f);
}

void ALDCompanionDog::NotifyPlayerAttackedTarget(AActor* Target)
{
	// 只助攻感染者（含 Boss 子类）；打动物/建筑犬不掺和
	if (Cast<ALDInfectedCharacter>(Target))
	{
		SetAssistTarget(Target, /*bPlayerDesignated=*/true);
	}
}

void ALDCompanionDog::NotifyPlayerDamagedBy(AActor* Attacker)
{
	if (Cast<ALDInfectedCharacter>(Attacker))
	{
		SetAssistTarget(Attacker, /*bPlayerDesignated=*/true);
	}
}

void ALDCompanionDog::HandlePlayerDamaged(float FinalDamage, const FLDDamageInfo& Info)
{
	// 经受击组件的伤害（喷吐/技能等）抓攻击者；普攻直扣走扫描
	if (FinalDamage > 0.f && Info.Instigator)
	{
		NotifyPlayerDamagedBy(Info.Instigator);
	}
}

void ALDCompanionDog::StepAssist(float DeltaSeconds, AActor* Player)
{
	AActor* Target = AssistTarget.Get();
	if (!Target)
	{
		EnterModeState();
		return;
	}
	const float Dist = FVector::Dist(GetActorLocation(), Target->GetActorLocation());
	const float Now = NowSeconds();
	if (Dist <= BiteRange)
	{
		StopMoving();
		FaceToward(Target->GetActorLocation(), DeltaSeconds, 12.f);
		if (Now - LastBiteAt >= BiteCooldown)
		{
			BiteTarget(Target);
		}
	}
	else
	{
		SteerToward(Target->GetActorLocation() - GetActorLocation(),
			AssistChaseSpeed, DeltaSeconds);
		// 扑咬：3.2m 内冷却就绪则跃扑贴身（打击感），落地后摇
		// 期间不覆写速度；扑空也进冷却，防连续无敌扑
		if (Dist <= 320.f && Now - LastBiteAt >= BiteCooldown
			&& GetCharacterMovement()
			&& GetCharacterMovement()->MovementMode != MOVE_Falling)
		{
			const FVector Dir = FlatNormal(
				Target->GetActorLocation() - GetActorLocation(),
				GetActorForwardVector());
			LaunchCharacter(Dir * 560.f + FVector(0.f, 0.f, 140.f),
				/*bXYOverride=*/true, /*bZOverride=*/true);
			SteeringPauseUntil = Now + 0.35f;
			// 扑到即咬：伤害在贴身判定距离内才结算（扑空不隔空咬）
			if (Dist <= BiteRange + 80.f)
			{
				BiteTarget(Target);
			}
			else
			{
				LastBiteAt = Now; // 扑空进冷却
			}
		}
	}
	(void)Player;
}

void ALDCompanionDog::BiteTarget(AActor* Target)
{
	LastBiteAt = NowSeconds();
	SteeringPauseUntil = LastBiteAt + 0.3f; // 咬后后摇
	FLDDamageInfo Info;
	Info.BaseDamage = BiteDamage;
	Info.DamageType = ELDDamageType::Melee;
	Info.HitZone = ELDHitZone::Limb; // 咬腿，不吃爆头倍率
	Info.StaggerPower = 6.f;
	Info.KnockbackImpulse = 120.f;
	Info.HitLocation = Target->GetActorLocation();
	Info.HitDirection = FlatNormal(
		Target->GetActorLocation() - GetActorLocation(),
		GetActorForwardVector());
	Info.Instigator = this;
	float Dealt = 0.f;
	if (ULDDamageReceiverComponent* Receiver =
		Target->FindComponentByClass<ULDDamageReceiverComponent>())
	{
		Dealt = Receiver->ApplyDamageInfo(Info);
	}
	else
	{
		Dealt = ULDDamageReceiverComponent::ApplyDamageWithoutReceiver(Target, Info)
			? BiteDamage : 0.f;
	}
	// 咬中才减速（目标已死/免疫不挂减速残留）。注：Instigator
	// 是犬，任务击杀只计玩家参与——犬单独咬死的感染者不计
	// 任务数，玩家打过再被犬补刀仍计（参与窗口口径不变）。
	if (Dealt > 0.f)
	{
		ApplyBiteSlow(Target);
	}
}

void ALDCompanionDog::ApplyBiteSlow(AActor* Target)
{
	ACharacter* Character = Cast<ACharacter>(Target);
	UCharacterMovementComponent* Move = Character
		? Character->GetCharacterMovement() : nullptr;
	if (!Move)
	{
		return;
	}
	// 换目标先恢复旧目标的减速，不叠两份
	if (SlowedTarget.Get() && SlowedTarget.Get() != Target)
	{
		RestoreBiteSlow();
	}
	const float Current = Move->MaxWalkSpeed;
	if (SlowedTarget.Get() == Target
		&& FMath::IsNearlyEqual(Current, SlowAppliedSpeed, 1.f))
	{
		SlowUntil = NowSeconds() + BiteSlowSeconds; // 只续期不重复打折
		return;
	}
	// 首次减速或外部改过速度（种类灌入/Boss 阶段）：以当前为基数
	SlowedTarget = Target;
	SlowBaseSpeed = Current;
	SlowAppliedSpeed = Current * FMath::Clamp(BiteSlowMultiplier, 0.05f, 1.f);
	SlowUntil = NowSeconds() + BiteSlowSeconds;
	Move->MaxWalkSpeed = SlowAppliedSpeed;
}

void ALDCompanionDog::RestoreBiteSlow()
{
	if (ACharacter* Character = Cast<ACharacter>(SlowedTarget.Get()))
	{
		if (UCharacterMovementComponent* Move = Character->GetCharacterMovement())
		{
			// 只恢复自己设下的值；外部已改速则以外部为准
			if (FMath::IsNearlyEqual(Move->MaxWalkSpeed, SlowAppliedSpeed, 1.f))
			{
				Move->MaxWalkSpeed = SlowBaseSpeed;
			}
		}
	}
	SlowedTarget.Reset();
	SlowUntil = 0.f;
}

void ALDCompanionDog::CheckSlowExpiry()
{
	if (SlowedTarget.IsValid() && NowSeconds() >= SlowUntil)
	{
		RestoreBiteSlow();
	}
}

// ============================================================================
// 受伤 / 倒地 / 复起 / 收服
// ============================================================================
void ALDCompanionDog::HandleDamaged(float /*FinalDamage*/, const FLDDamageInfo& /*Info*/)
{
	// 受击只让击退先播一小段；犬不逃跑、不反击打它的人
	// （助攻目标只认打玩家的/玩家打的，防被野怪引走）
	SteeringPauseUntil = NowSeconds() + 0.22f;
	if (bDormant)
	{
		bDormant = false;
		if (UCharacterMovementComponent* Move = GetCharacterMovement())
		{
			Move->SetComponentTickEnabled(true);
		}
		ScheduleNextStep(0.05f);
	}
}

void ALDCompanionDog::HandleSurvivalDeath()
{
	if (State == ELDCompanionDogState::Downed)
	{
		return;
	}
	if (!bAdopted)
	{
		// 未收服的受伤犬被打到 0 血也不真死：血量钳回 1 点，
		// 保持侧卧等喂食（防玩家误杀营地犬、收服线断掉）。
		// 注：生存组件 bDeathFired 已置位，后续收服时 Adopt
		// 走 RestoreFull 清除，不影响之后倒地判定。
		if (Survival)
		{
			Survival->Health = 1.f;
		}
		return;
	}
	EnterDowned();
}

void ALDCompanionDog::EnterDowned(bool bAnnounce)
{
	DownedSince = NowSeconds();
	AssistTarget.Reset();
	RestoreBiteSlow();
	StopMoving();
	SetState(ELDCompanionDogState::Downed);
	// 胶囊切 QueryOnly + 忽略 ECC_Pawn：不挡路、不吃子弹/近战
	// 扫描，但保留 Visibility 阻挡供 Interact 射线命中喂食
	if (UCapsuleComponent* Capsule = GetCapsuleComponent())
	{
		Capsule->SetCollisionEnabled(ECollisionEnabled::QueryOnly);
		Capsule->SetCollisionResponseToChannel(ECC_Pawn, ECR_Ignore);
		Capsule->SetCollisionResponseToChannel(ECC_Visibility, ECR_Block);
	}
	ApplyPose();
	RefreshVisualGate();
	ReceiveDowned();
	if (bAnnounce)
	{
		OnDogMessage.Broadcast(FText::FromString(
			TEXT("伙伴犬倒下了！喂它吃东西，或等它自己爬起来")));
		ULDSaveSubsystem::MarkDirty(this);
	}
	ScheduleNextStep(0.5f);
}

void ALDCompanionDog::Revive(float HealthFraction, bool bFed)
{
	if (!Survival)
	{
		return;
	}
	// RestoreFull 清 bDeathFired（否则下次 HP 归零 OnDeath 不再
	// 广播、犬会真死）；再把血量压到复起比例，饥饿单独字段不受影响
	Survival->RestoreFull();
	Survival->Health = FMath::Max(1.f, MaxHealth
		* FMath::Clamp(HealthFraction, 0.05f, 1.f));
	if (!bFed)
	{
		Hunger = FMath::Max(0.f, Hunger - 10.f); // 自己爬起来更饿
	}
	if (UCapsuleComponent* Capsule = GetCapsuleComponent())
	{
		Capsule->SetCollisionProfileName(TEXT("Pawn"));
		Capsule->SetCollisionEnabled(ECollisionEnabled::QueryAndPhysics);
	}
	if (DamageReceiver)
	{
		DamageReceiver->ResetForPool(); // 清硬直/DoT/死亡标记
	}
	bDormant = false;
	if (UCharacterMovementComponent* Move = GetCharacterMovement())
	{
		Move->SetComponentTickEnabled(true);
		Move->Velocity = FVector::ZeroVector;
	}
	EnterModeState();
	ApplyPose();
	RefreshVisualGate();
	ReceiveRevived();
	OnDogMessage.Broadcast(FText::FromString(bFed
		? TEXT("伙伴犬吃完东西，站起来了")
		: TEXT("伙伴犬自己爬起来了，看起来很饿")));
	ULDSaveSubsystem::MarkDirty(this);
	ScheduleNextStep(0.1f);
}

void ALDCompanionDog::Adopt()
{
	bAdopted = true;
	Mode = ELDCompanionDogMode::Follow;
	// 清 bDeathFired（未收服时可能被打到 0 血置位过）并回血：
	// 收服后血量至少半血，喂食的回血已在 Feed 里另加
	if (Survival)
	{
		const float KeptHealth = Survival->Health;
		Survival->RestoreFull();
		Survival->Health = FMath::Clamp(
			FMath::Max(KeptHealth, MaxHealth * 0.5f), 1.f, MaxHealth);
	}
	if (DamageReceiver)
	{
		DamageReceiver->ResetForPool();
	}
	EnterModeState();
	ApplyPose();
	RefreshVisualGate();
	ReceiveAdopted();
	OnAdopted.Broadcast(this);
	ULDSaveSubsystem::MarkDirty(this);
	ScheduleNextStep(0.1f);
}

// ============================================================================
// 交互 / 喂食
// ============================================================================
ULDInventoryComponent* ALDCompanionDog::FindInventory(AActor* Interactor) const
{
	AActor* Who = Interactor ? Interactor : CachedPlayer.Get();
	return Who ? Who->FindComponentByClass<ULDInventoryComponent>() : nullptr;
}

bool ALDCompanionDog::HasAnyFood(AActor* Interactor) const
{
	ULDInventoryComponent* Inventory = FindInventory(Interactor);
	if (!Inventory)
	{
		return false;
	}
	for (const FFoodEntry& Food : FoodTable)
	{
		if (Inventory->CountItem(FName(Food.ItemId)) > 0)
		{
			return true;
		}
	}
	return false;
}

bool ALDCompanionDog::ConsumeFoodFrom(AActor* Interactor, FName& OutFoodId,
	ELDFoodFreshnessBand& OutBand, bool& OutOnlySpoiledFood,
	float& OutHungerRestore, float& OutHeal)
{
	OutBand = ELDFoodFreshnessBand::NotPerishable;
	OutOnlySpoiledFood = false;
	ULDInventoryComponent* Inventory = FindInventory(Interactor);
	if (!Inventory)
	{
		return false;
	}
	// 档位判据只认腐败组件 GetSlotBand（与背包标色同一套）；
	// 交互者无腐败组件时全部按不腐处理，旧口径照常喂食
	AActor* Who = Interactor ? Interactor : CachedPlayer.Get();
	const ULDFoodSpoilageComponent* Spoilage = Who
		? Who->FindComponentByClass<ULDFoodSpoilageComponent>() : nullptr;
	const TArray<FLDItemStack> Slots = Inventory->GetSlots();
	bool bSawSpoiledFood = false;
	for (const FFoodEntry& Food : FoodTable)
	{
		const FName FoodId(Food.ItemId);
		// 同种两趟挑格：先新鲜/不腐，后不新鲜；腐败档跳过
		// （拒食口径）。跨种仍按食物表优先序（便宜的先喂），
		// 故腐败生肉不会挡住后面的新鲜烤食被选中
		for (int32 Pass = 0; Pass < 2; ++Pass)
		{
			for (int32 i = 0; i < Slots.Num(); ++i)
			{
				if (Slots[i].IsEmpty() || Slots[i].ItemId != FoodId
					|| Slots[i].HasDurability())
				{
					continue;
				}
				const ELDFoodFreshnessBand Band = Spoilage
					? Spoilage->GetSlotBand(i)
					: ELDFoodFreshnessBand::NotPerishable;
				if (Band == ELDFoodFreshnessBand::Spoiled)
				{
					bSawSpoiledFood = true;
					continue;
				}
				const bool bStale = Band == ELDFoodFreshnessBand::Stale;
				if ((Pass == 0) == bStale)
				{
					continue;
				}
				// 精准扣选中的那格（TakeOneFromSlot 只动指定
				// 格、广播变化+溢出补入，不生成地面掉落）；
				// RemoveItem 从后扣可能扣到同种腐败堆，不用。
				// 扣前复核格内容，防溢出补入等事件改动串格
				const TArray<FLDItemStack> NowSlots = Inventory->GetSlots();
				if (!NowSlots.IsValidIndex(i) || NowSlots[i].IsEmpty()
					|| NowSlots[i].ItemId != FoodId)
				{
					return false; // 背包刚被改动：不扣，提示重试
				}
				FName TakenId;
				float TakenDurability = -1.f;
				if (!Inventory->TakeOneFromSlot(i, TakenId, TakenDurability)
					|| TakenId != FoodId)
				{
					return false;
				}
				OutFoodId = FoodId;
				OutBand = Band;
				const float Multiplier = bStale
					? FMath::Clamp(StaleFoodRestoreMultiplier, 0.f, 1.f)
					: 1.f;
				OutHungerRestore = Food.Hunger * Multiplier;
				OutHeal = Food.Heal * Multiplier;
				return true;
			}
		}
	}
	// 一件能吃的都没挑到：区分「只有腐败食物」与「没食物」
	OutOnlySpoiledFood = bSawSpoiledFood;
	return false;
}

bool ALDCompanionDog::Feed(AActor* Interactor)
{
	// 距离校验（Interactor 空按玩家算，与地块/NPC 同口径）
	AActor* Who = Interactor ? Interactor : ResolvePlayer();
	if (Who && FVector::Dist(GetActorLocation(), Who->GetActorLocation())
		> InteractRange + 100.f)
	{
		return false;
	}
	FName FoodId;
	ELDFoodFreshnessBand FoodBand = ELDFoodFreshnessBand::NotPerishable;
	bool bOnlySpoiledFood = false;
	float HungerRestore = 0.f, HealAmount = 0.f;
	if (!ConsumeFoodFrom(Who, FoodId, FoodBand, bOnlySpoiledFood,
		HungerRestore, HealAmount))
	{
		// 分因提示、不假成功：腐败拒食不扣物、不收服不复起，
		// 并给腐败食物的正经去处（陷阱诱饵加成）
		OnDogMessage.Broadcast(FText::FromString(bOnlySpoiledFood
			? TEXT("它闻了闻腐败的食物，扭头不吃（换新鲜的喂，腐败肉可作捕兽陷阱诱饵）")
			: TEXT("没有能喂它的食物（生肉/生鱼/食料/烤食）")));
		return false;
	}
	const bool bStaleFood = FoodBand == ELDFoodFreshnessBand::Stale;
	Hunger = FMath::Clamp(Hunger + HungerRestore, 0.f, 100.f);
	OnFed.Broadcast(this, FoodId);

	if (!bAdopted)
	{
		// 首次喂食即收服（任务口径：喂 1 次成为伙伴）
		if (Survival)
		{
			Survival->Heal(HealAmount);
		}
		Adopt();
		OnDogMessage.Broadcast(FText::FromString(bStaleFood
			? TEXT("它勉强吃下不新鲜的食物，摇着尾巴跟上来了")
			: TEXT("它吃完东西，摇着尾巴跟上来了")));
		return true;
	}
	if (State == ELDCompanionDogState::Downed)
	{
		// 喂食复起：复起血量 + 食物回血（Revive 内钳制）
		Revive(ReviveHealthFraction, /*bFed=*/true);
		if (Survival)
		{
			Survival->Heal(HealAmount);
		}
		return true;
	}
	if (Survival)
	{
		Survival->Heal(HealAmount);
	}
	OnDogMessage.Broadcast(FText::FromString(bStaleFood
		? TEXT("伙伴犬吃下不新鲜的食物，没什么精神")
		: TEXT("伙伴犬吃得很香")));
	ULDSaveSubsystem::MarkDirty(this);
	return true;
}

bool ALDCompanionDog::ToggleFollowMode()
{
	if (!bAdopted || State == ELDCompanionDogState::Downed)
	{
		return false;
	}
	SetFollowMode(Mode == ELDCompanionDogMode::Follow
		? ELDCompanionDogMode::Stay : ELDCompanionDogMode::Follow);
	return true;
}

void ALDCompanionDog::SetFollowMode(ELDCompanionDogMode NewMode)
{
	if (!bAdopted || Mode == NewMode)
	{
		return;
	}
	Mode = NewMode;
	if (Mode == ELDCompanionDogMode::Stay)
	{
		StayLocation = GetActorLocation(); // 以当前位置为待命点
	}
	bDormant = false;
	if (UCharacterMovementComponent* Move = GetCharacterMovement())
	{
		Move->SetComponentTickEnabled(true);
	}
	if (State != ELDCompanionDogState::Downed)
	{
		EnterModeState();
	}
	OnDogMessage.Broadcast(FText::FromString(
		Mode == ELDCompanionDogMode::Stay
			? TEXT("伙伴犬在这里待命") : TEXT("伙伴犬跟上来了")));
	ULDSaveSubsystem::MarkDirty(this);
	ScheduleNextStep(0.05f);
}

bool ALDCompanionDog::Interact(AActor* Interactor)
{
	AActor* Who = Interactor ? Interactor : ResolvePlayer();
	if (Who && FVector::Dist(GetActorLocation(), Who->GetActorLocation())
		> InteractRange + 100.f)
	{
		return false;
	}
	// 未收服/倒地：只能喂食（无食物时 Feed 内已发提示）
	if (!bAdopted || State == ELDCompanionDogState::Downed)
	{
		return Feed(Who);
	}
	// 已收服：饥饿（<70）或受伤（<70% 血）且有食物时优先喂食，
	// 否则切换跟随/待命。想强制切换的集成方可直调 ToggleFollowMode。
	const bool bWantsFood = Hunger < 70.f
		|| (Survival && Survival->Health < MaxHealth * 0.7f);
	if (bWantsFood && HasAnyFood(Who))
	{
		return Feed(Who);
	}
	return ToggleFollowMode();
}

FText ALDCompanionDog::GetInteractPrompt() const
{
	if (!bAdopted)
	{
		return FText::FromString(TEXT("受伤的犬：喂它吃东西"));
	}
	if (State == ELDCompanionDogState::Downed)
	{
		return FText::FromString(TEXT("伙伴犬倒下了：喂食扶起它"));
	}
	if (IsTooHungryToAssist())
	{
		return FText::FromString(TEXT("伙伴犬太饿了：喂它吃东西"));
	}
	return FText::FromString(Mode == ELDCompanionDogMode::Follow
		? TEXT("伙伴犬：让它待命") : TEXT("伙伴犬：让它跟随"));
}

// ============================================================================
// 存档（接线见头文件类注释；本批不改 CurrentSaveVersion）
// ============================================================================
FLDCompanionDogSaveData ALDCompanionDog::ExportState() const
{
	FLDCompanionDogSaveData Data;
	Data.bHasCompanion = bAdopted;
	Data.Health = Survival ? Survival->Health : 0.f;
	Data.Hunger = Hunger;
	Data.Mode = Mode;
	Data.bDowned = IsDowned();
	Data.Location = GetActorLocation();
	return Data;
}

void ALDCompanionDog::ImportState(const FLDCompanionDogSaveData& Data)
{
	Hunger = FMath::Clamp(Data.Hunger, 0.f, 100.f);
	if (!Data.bHasCompanion)
	{
		// 旧档/未收服：保持营地受伤预置态（位置以关卡摆放为准，
		// 不用存档位置，避免旧档把犬挪到怪地方）
		bAdopted = false;
		if (Survival)
		{
			Survival->Health = MaxHealth * UnadoptedHealthFraction;
		}
		SetState(ELDCompanionDogState::Unadopted);
		ApplyPose();
		RefreshVisualGate();
		return;
	}
	bAdopted = true;
	Mode = Data.Mode;
	if (!Data.Location.IsNearlyZero())
	{
		SetActorLocation(Data.Location, /*bSweep=*/false, nullptr,
			ETeleportType::TeleportPhysics);
	}
	StayLocation = GetActorLocation();
	if (Survival)
	{
		// RestoreFull 清 bDeathFired 后再写存档血量（同 Revive 口径）
		Survival->RestoreFull();
		Survival->Health = FMath::Clamp(Data.Health, 0.f, MaxHealth);
	}
	if (DamageReceiver)
	{
		DamageReceiver->ResetForPool();
	}
	if (Data.bDowned || Data.Health <= 0.f)
	{
		if (Survival)
		{
			Survival->Health = 0.f;
		}
		EnterDowned(/*bAnnounce=*/false); // 自动复起计时从读档起算
	}
	else
	{
		if (UCapsuleComponent* Capsule = GetCapsuleComponent())
		{
			Capsule->SetCollisionProfileName(TEXT("Pawn"));
			Capsule->SetCollisionEnabled(ECollisionEnabled::QueryAndPhysics);
		}
		EnterModeState();
		ApplyPose();
		RefreshVisualGate();
	}
	ScheduleNextStep(0.1f);
}

// ============================================================================
// 外观：软引用网格 / 占位盒 / 姿态 / 程序化走动
// ============================================================================
void ALDCompanionDog::ApplyMeshWastelandTint(bool bMeshChanged)
{
	LDAnimalWastelandTint::Apply(GetMesh(), DogWastelandTint,
		DogWastelandSaturation, MeshTintMaterials, bMeshChanged);
}

void ALDCompanionDog::ApplyDogMesh()
{
	USkeletalMeshComponent* MeshComp = GetMesh();
	if (!MeshComp || !GetWorld() || HasAnyFlags(RF_ClassDefaultObject))
	{
		return;
	}
	// 蓝图自带网格以蓝图为准不覆盖，占位盒自动隐藏。蓝图挂了
	// AnimBP 则动画归蓝图（不接管单节点、程序化淡出），没挂
	// AnimBP 仍可按约定路径试单节点（候选以该网格名为前缀）。
	if (MeshComp->GetSkeletalMeshAsset() && AppliedMeshPath.IsNull())
	{
		MeshBaseLocation = MeshComp->GetRelativeLocation();
		MeshBaseRotation = MeshComp->GetRelativeRotation();
		bExternalAnimBP = MeshComp->GetAnimClass() != nullptr;
		// 末世罩色：尊重蓝图覆写材质只建 MID（缓存已有则只写参数）
		ApplyMeshWastelandTint(/*bMeshChanged=*/false);
		InvalidateAnimCache();
		RefreshPlaceholderVisual(/*bApplyMaterial=*/true);
		ApplyPose();
		RefreshVisualGate();
		return;
	}
	const FSoftObjectPath WantedPath = DogMesh.ToSoftObjectPath();
	USkeletalMesh* LoadedMesh = WantedPath.IsNull()
		? nullptr : DogMesh.LoadSynchronous();
	if (!LoadedMesh)
	{
		// 资产未导入/路径失效：回退毛色占位盒，打一条日志提醒
		// 先跑导入脚本，不静默假装有网格
		if (!WantedPath.IsNull())
		{
			UE_LOG(LogLDCompanionDog, Warning,
				TEXT("伙伴犬网格加载失败，回退占位盒: %s（先跑 import_cc0_assets.py 导入 Kenney_CubePets 的 animal-dog.fbx）"),
				*WantedPath.ToString());
		}
		StopSingleNodeAnim();
		MeshComp->SetSkeletalMeshAsset(nullptr);
		// 清罩色 MID 覆写与缓存：占位盒路径不变，下次装网格
		// 从网格自带材质重建（与野生动物同口径）
		for (int32 i = 0; i < MeshComp->GetNumMaterials(); ++i)
		{
			MeshComp->SetMaterial(i, nullptr);
		}
		MeshTintMaterials.Reset();
		AppliedMeshPath.Reset();
		bExternalAnimBP = false;
		InvalidateAnimCache();
		RefreshPlaceholderVisual(/*bApplyMaterial=*/true);
		ApplyPose();
		RefreshVisualGate();
		return;
	}
	// 换网格前停旧单节点（旧序列骨骼与新网格不匹配）
	StopSingleNodeAnim();
	MeshComp->SetSkeletalMeshAsset(LoadedMesh);
	AppliedMeshPath = WantedPath;
	// 包围盒归一化：按导入包围盒 Z 高缩放贴地（与野生动物同口径）
	const FBoxSphereBounds ImportedBounds = LoadedMesh->GetImportedBounds();
	const float BoundsHeight = FMath::Max(ImportedBounds.BoxExtent.Z * 2.f, 1.f);
	const float UniformScale = FMath::Clamp(
		MeshTargetHeight / BoundsHeight, 0.05f, 20.f);
	MeshComp->SetRelativeScale3D(FVector(UniformScale));
	const float BoundsMinZ = ImportedBounds.Origin.Z - ImportedBounds.BoxExtent.Z;
	MeshComp->SetRelativeLocation(FVector(0.f, 0.f,
		-DogCapsuleHalfHeight - BoundsMinZ * UniformScale));
	MeshComp->SetRelativeRotation(FRotator(0.f, -90.f, 0.f));
	MeshComp->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	MeshComp->SetCastShadow(true);
	MeshComp->VisibilityBasedAnimTickOption =
		EVisibilityBasedAnimTickOption::OnlyTickPoseWhenRendered;
	// 末世罩色压饱和+灰黄（此前已对别的网格建过 MID 时清旧
	// 覆写重建；首次装尊重组件上已有覆写材质，见 helper 注释）
	ApplyMeshWastelandTint(MeshTintMaterials.Num() > 0);
	MeshBaseLocation = MeshComp->GetRelativeLocation();
	MeshBaseRotation = MeshComp->GetRelativeRotation();
	// 动画缓存失效（新网格重新解析序列）；蓝图挂了 AnimBP 时
	// 动画归蓝图，不接管单节点。Mesh 组件 Tick 不在此无条件
	// 开关：真有动画在播才开（ApplyAnimSlot/RefreshVisualGate），
	// 无动画资产走程序化偏移、Mesh Tick 保持关。
	bExternalAnimBP = MeshComp->GetAnimClass() != nullptr;
	InvalidateAnimCache();
	RefreshPlaceholderVisual(/*bApplyMaterial=*/true);
	ApplyPose();
	RefreshVisualGate();
}

// ============================================================================
// 走动动画：单节点尝试 + 程序化兜底（2027-01-01 新增，与野生动物同范式）
// ============================================================================

void ALDCompanionDog::InvalidateAnimCache()
{
	for (int32 i = 0; i < 3; ++i)
	{
		if (CachedAnims.IsValidIndex(i))
		{
			CachedAnims[i] = nullptr;
		}
		bAnimResolveTried[i] = false;
	}
	CurrentAnimSlot = EDogAnimSlot::None;
	LastAnimPlayRate = 1.f;
}

UAnimSequence* ALDCompanionDog::ResolveAnimSequence(EDogAnimSlot Slot)
{
	if (Slot == EDogAnimSlot::None)
	{
		return nullptr;
	}
	const int32 Index = (Slot == EDogAnimSlot::Idle) ? 0
		: (Slot == EDogAnimSlot::Walk) ? 1 : 2;
	if (bAnimResolveTried[Index])
	{
		return CachedAnims.IsValidIndex(Index) ? CachedAnims[Index] : nullptr;
	}
	bAnimResolveTried[Index] = true; // 负缓存：载不到只试这一次
	USkeletalMeshComponent* MeshComp = GetMesh();
	USkeletalMesh* MeshAsset = MeshComp ? MeshComp->GetSkeletalMeshAsset() : nullptr;
	if (!MeshAsset || !CachedAnims.IsValidIndex(Index))
	{
		return nullptr;
	}
	// 约定路径（资产名须编辑器核对，不假装已存在）：animal-dog.fbx
	// 内含 idle/walk/run 等动画名（strings 实测，AssetManifest
	// 第 13 节），但 UE 导入后生成的 AnimSequence 资产名未实测。
	// 按网格资产所在目录依次尝试：
	//   1. animal_dog_walk   （<网格名>_<小写状态>，FBX 导入常见）
	//   2. animal_dog_Walk   （<网格名>_<首字母大写状态>）
	//   3. walk / 4. Walk     （裸状态名；靠下方骨骼校验防串物种）
	// 全部载不到则静默回退程序化兜底；编辑器核对到真实资产名后，
	// 若不在候选内，改这里的候选表。
	const TCHAR* LowerName = (Slot == EDogAnimSlot::Idle) ? TEXT("idle")
		: (Slot == EDogAnimSlot::Walk) ? TEXT("walk") : TEXT("run");
	const TCHAR* UpperName = (Slot == EDogAnimSlot::Idle) ? TEXT("Idle")
		: (Slot == EDogAnimSlot::Walk) ? TEXT("Walk") : TEXT("Run");
	const FString MeshName = MeshAsset->GetName();
	// 包路径去尾段即所在目录（不用 FPackageName，少一个头依赖）
	const FString PackagePath = MeshAsset->GetOutermost()->GetName();
	const int32 LastSlash = PackagePath.Find(
		TEXT("/"), ESearchCase::IgnoreCase, ESearchDir::FromEnd);
	const FString Dir = (LastSlash > 0) ? PackagePath.Left(LastSlash) : PackagePath;
	const FString Candidates[4] = {
		FString::Printf(TEXT("%s/%s_%s.%s_%s"), *Dir, *MeshName, LowerName, *MeshName, LowerName),
		FString::Printf(TEXT("%s/%s_%s.%s_%s"), *Dir, *MeshName, UpperName, *MeshName, UpperName),
		FString::Printf(TEXT("%s/%s.%s"), *Dir, LowerName, LowerName),
		FString::Printf(TEXT("%s/%s.%s"), *Dir, UpperName, UpperName),
	};
	USkeleton* MeshSkeleton = MeshAsset->GetSkeleton();
	for (const FString& Candidate : Candidates)
	{
		UAnimSequence* Seq = Cast<UAnimSequence>(
			FSoftObjectPath(Candidate).TryLoad());
		// 骨骼必须与本网格一致才采用：裸状态名可能是别的物种
		// 先导入占的名字，串骨骼播会扭曲/报错，宁可程序化。
		if (Seq && MeshSkeleton && Seq->GetSkeleton() == MeshSkeleton)
		{
			CachedAnims[Index] = Seq;
			UE_LOG(LogLDCompanionDog, Log,
				TEXT("伙伴犬动画已接线: %s -> %s"), *MeshName, *Candidate);
			return Seq;
		}
	}
	// 每状态只打一条（静态集跨实例去重），供编辑器核对资产名；
	// 游戏内静默走程序化，不弹窗不刷屏。
	static TSet<FString> LoggedMisses;
	const FString MissKey = MeshName + TEXT("_") + LowerName;
	if (!LoggedMisses.Contains(MissKey))
	{
		LoggedMisses.Add(MissKey);
		UE_LOG(LogLDCompanionDog, Log,
			TEXT("伙伴犬动画未找到（约定首选 %s），%s 走程序化兜底；导入后请在编辑器核对 AnimSequence 资产名"),
			*Candidates[0], *MissKey);
	}
	return nullptr;
}

void ALDCompanionDog::ApplyAnimSlot(EDogAnimSlot Slot)
{
	CurrentAnimSlot = Slot;
	USkeletalMeshComponent* MeshComp = GetMesh();
	if (!MeshComp || !MeshComp->GetSkeletalMeshAsset()
		|| bExternalAnimBP || !bEnableSingleNodeAnim)
	{
		StopSingleNodeAnim(); // 蓝图 AnimBP/占位盒/开关关：不接管
		return;
	}
	UAnimSequence* Seq = ResolveAnimSequence(Slot);
	if (!Seq)
	{
		// 该状态无动画资产：停单节点，程序化权重自动淡入接管
		StopSingleNodeAnim();
		return;
	}
	MeshComp->SetAnimationMode(EAnimationMode::AnimationSingleNode);
	MeshComp->PlayAnimation(Seq, /*bLooping=*/true);
	bSingleNodeAnimActive = true;
	LastAnimPlayRate = -1.f; // 强制下一拍按速度写播放速率
	// 动画在播才开 Mesh Tick；休眠/倒地/隐藏时保持关，
	// RefreshVisualGate 在唤醒/复起时再开。
	MeshComp->SetComponentTickEnabled(
		bAdopted && State != ELDCompanionDogState::Downed
		&& !bDormant && !IsHidden());
}

void ALDCompanionDog::StopSingleNodeAnim()
{
	if (bSingleNodeAnimActive && GetMesh())
	{
		GetMesh()->Stop();
	}
	bSingleNodeAnimActive = false;
	// 无动画在播关 Mesh Tick 省预算；蓝图 AnimBP 的 Tick 不动
	if (GetMesh() && !bExternalAnimBP)
	{
		GetMesh()->SetComponentTickEnabled(false);
	}
}

void ALDCompanionDog::RefreshPlaceholderVisual(bool bApplyMaterial)
{
	const bool bHasSkeletalMesh = GetMesh()
		&& GetMesh()->GetSkeletalMeshAsset() != nullptr;
	const bool bShow = !bHasSkeletalMesh;
	if (PlaceholderBody) { PlaceholderBody->SetVisibility(bShow); }
	if (PlaceholderHead) { PlaceholderHead->SetVisibility(bShow); }
	if (!bShow)
	{
		return;
	}
	// 站立基准：身盒贴地、头盒在身前上方（姿态切换在 ApplyPose）
	BodyBaseLocation = FVector(0.f, 0.f,
		-DogCapsuleHalfHeight + BodySize.Z * 0.5f);
	HeadBaseLocation = FVector(BodySize.X * 0.55f, 0.f,
		-DogCapsuleHalfHeight + BodySize.Z + HeadSize * 0.25f);
	if (PlaceholderBody)
	{
		PlaceholderBody->SetRelativeScale3D(BodySize / 100.f);
		PlaceholderBody->SetRelativeLocation(BodyBaseLocation);
		PlaceholderBody->SetRelativeRotation(FRotator::ZeroRotator);
	}
	if (PlaceholderHead)
	{
		PlaceholderHead->SetRelativeScale3D(FVector(HeadSize / 100.f));
		PlaceholderHead->SetRelativeLocation(HeadBaseLocation);
		PlaceholderHead->SetRelativeRotation(FRotator::ZeroRotator);
	}
	if (bApplyMaterial && PlaceholderBody)
	{
		if (!PlaceholderMaterial)
		{
			PlaceholderMaterial = PlaceholderBody->CreateDynamicMaterialInstance(0);
			if (PlaceholderHead && PlaceholderMaterial)
			{
				PlaceholderHead->SetMaterial(0, PlaceholderMaterial);
			}
		}
		if (PlaceholderMaterial)
		{
			// 占位材质参数名不统一，三名同写（与野生动物同口径）
			PlaceholderMaterial->SetVectorParameterValue(TEXT("Color"), PlaceholderColor);
			PlaceholderMaterial->SetVectorParameterValue(TEXT("BaseColor"), PlaceholderColor);
			PlaceholderMaterial->SetVectorParameterValue(TEXT("Tint"), PlaceholderColor);
		}
	}
}

void ALDCompanionDog::ApplyPose()
{
	// 未收服/倒地侧卧，其余站立。只动网格/占位盒子组件，
	// 不动胶囊（交互射线位置稳定）。
	const bool bLying = !bAdopted
		|| State == ELDCompanionDogState::Downed;
	bProceduralPoseApplied = false;
	ProceduralWeight = 0.f;
	if (GetMesh() && GetMesh()->GetSkeletalMeshAsset())
	{
		if (bLying)
		{
			// 侧卧静止：停单节点动画并复位槽位（复起/收服后
			// 视觉 Tick 重新选槽位），不让 walk 动画侧着播
			StopSingleNodeAnim();
			CurrentAnimSlot = EDogAnimSlot::None;
		}
		GetMesh()->SetRelativeLocation(MeshBaseLocation);
		GetMesh()->SetRelativeRotation(bLying
			? FRotator(0.f, -90.f, 90.f) : MeshBaseRotation);
		return;
	}
	if (PlaceholderBody && PlaceholderBody->IsVisible())
	{
		if (bLying)
		{
			PlaceholderBody->SetRelativeRotation(FRotator(0.f, 0.f, 90.f));
			PlaceholderBody->SetRelativeLocation(FVector(0.f, 0.f,
				-DogCapsuleHalfHeight + BodySize.Y * 0.5f));
			if (PlaceholderHead)
			{
				PlaceholderHead->SetRelativeRotation(FRotator(0.f, 0.f, 90.f));
				PlaceholderHead->SetRelativeLocation(FVector(
					BodySize.X * 0.55f, 0.f,
					-DogCapsuleHalfHeight + HeadSize * 0.5f));
			}
		}
		else
		{
			PlaceholderBody->SetRelativeRotation(FRotator::ZeroRotator);
			PlaceholderBody->SetRelativeLocation(BodyBaseLocation);
			if (PlaceholderHead)
			{
				PlaceholderHead->SetRelativeRotation(FRotator::ZeroRotator);
				PlaceholderHead->SetRelativeLocation(HeadBaseLocation);
			}
		}
	}
}

void ALDCompanionDog::RefreshVisualGate()
{
	const bool bWantVisual = bAdopted
		&& State != ELDCompanionDogState::Downed
		&& !bDormant && !IsHidden();
	// 未收服侧卧静止：不开视觉 Tick（呼吸微动不值得常驻开销，
	// 玩家靠近喂食的反馈靠收服状态切换）
	SetActorTickEnabled(bWantVisual);
	// Mesh 组件 Tick 只在真有动画在播时开（单节点或蓝图
	// AnimBP）；纯程序化/参考姿势时关，均衡档不涨负载。
	// 蓝图 AnimBP 不受收服/倒地门控（蓝图作者自选侧卧动画），
	// 只受休眠/隐藏门控。
	if (USkeletalMeshComponent* MeshComp = GetMesh())
	{
		const bool bWantMeshTick = !bDormant && !IsHidden()
			&& ((bWantVisual && bSingleNodeAnimActive) || bExternalAnimBP);
		if (MeshComp->IsComponentTickEnabled() != bWantMeshTick)
		{
			MeshComp->SetComponentTickEnabled(bWantMeshTick);
		}
	}
}

void ALDCompanionDog::ResetProceduralPose()
{
	ProceduralWeight = 0.f;
	if (!bProceduralPoseApplied)
	{
		return;
	}
	bProceduralPoseApplied = false;
	ApplyPose();
}

void ALDCompanionDog::Tick(float DeltaSeconds)
{
	Super::Tick(DeltaSeconds);
	UpdateVisualMotion(DeltaSeconds);
}

void ALDCompanionDog::UpdateVisualMotion(float DeltaSeconds)
{
	// 自门控兜底 + 距离分级 TickInterval（28m 外降 15Hz）
	if (!bAdopted || State == ELDCompanionDogState::Downed
		|| bDormant || IsHidden())
	{
		RefreshVisualGate();
		return;
	}
	if (AActor* Player = CachedPlayer.Get())
	{
		const float DistSq = FVector::DistSquared(
			GetActorLocation(), Player->GetActorLocation());
		PrimaryActorTick.TickInterval = DistSq > FMath::Square(2800.f)
			? 1.f / 15.f : 1.f / 30.f;
	}
	const float Dt = FMath::Clamp(DeltaSeconds, 0.f, 0.1f);
	if (Dt <= 0.f)
	{
		return;
	}
	// 速度平滑 -> 单节点动画槽位切换 -> 程序化防滑行兜底
	// （参考野生动物做法，犬版简化）：步态相位 -> 身体起伏/
	// 前倾/侧倾；静止呼吸微动。无动画资产时程序化全权重，
	// 真动画在播时淡出，不叠双份起伏。
	const float ActualSpeed = GetVelocity().Size2D();
	SmoothedSpeed = FMath::FInterpTo(SmoothedSpeed, ActualSpeed, Dt, 6.f);
	if (bSingleNodeAnimActive && !bEnableSingleNodeAnim)
	{
		StopSingleNodeAnim(); // 面板运行时关开关也立即生效
		CurrentAnimSlot = EDogAnimSlot::None;
	}
	// 动画槽位（速度阈值带迟滞，防临界速度反复切换）：
	// 跟随小跑 340 / 全速 720 / 助攻追咬 680，Run 门槛取
	// FollowWalkSpeed 的 1.35 倍约 460
	const float RunEnter = FollowWalkSpeed * 1.35f;
	EDogAnimSlot DesiredSlot;
	if ((CurrentAnimSlot == EDogAnimSlot::Run && SmoothedSpeed > RunEnter * 0.72f)
		|| SmoothedSpeed > RunEnter)
	{
		DesiredSlot = EDogAnimSlot::Run;
	}
	else if ((CurrentAnimSlot == EDogAnimSlot::Walk && SmoothedSpeed > 14.f)
		|| SmoothedSpeed > 30.f)
	{
		DesiredSlot = EDogAnimSlot::Walk;
	}
	else
	{
		DesiredSlot = EDogAnimSlot::Idle;
	}
	if (DesiredSlot != CurrentAnimSlot)
	{
		ApplyAnimSlot(DesiredSlot);
	}
	// 单节点播放速率随实际速度缩放，防脚步与位移脱节（滑步）
	if (bSingleNodeAnimActive && GetMesh())
	{
		const float Rate = (CurrentAnimSlot == EDogAnimSlot::Walk)
			? FMath::Clamp(SmoothedSpeed / FMath::Max(FollowWalkSpeed, 1.f), 0.6f, 1.8f)
			: (CurrentAnimSlot == EDogAnimSlot::Run)
			? FMath::Clamp(SmoothedSpeed / FMath::Max(FollowRunSpeed, 1.f), 0.7f, 1.3f)
			: 1.f;
		if (FMath::Abs(Rate - LastAnimPlayRate) > 0.03f)
		{
			GetMesh()->SetPlayRate(Rate);
			LastAnimPlayRate = Rate;
		}
	}
	const float WeightTarget = (bEnableProceduralMotion
		&& !bSingleNodeAnimActive && !bExternalAnimBP) ? 1.f : 0.f;
	ProceduralWeight = FMath::FInterpTo(ProceduralWeight, WeightTarget, Dt, 5.f);
	if (ProceduralWeight < 0.002f)
	{
		ResetProceduralPose();
		return;
	}
	const float RunBlend = FMath::Clamp(
		(SmoothedSpeed - FollowWalkSpeed)
			/ FMath::Max(FollowRunSpeed - FollowWalkSpeed, 1.f), 0.f, 1.f);
	const float MoveBlend = FMath::Clamp(SmoothedSpeed / 45.f, 0.f, 1.f);
	if (SmoothedSpeed > 5.f)
	{
		// 步幅按身高估（走 ~1.15 倍、跑 ~2.25 倍），频率钳制
		const float StrideLength = MeshTargetHeight * (1.15f + 1.1f * RunBlend);
		const float FreqHz = FMath::Clamp(
			SmoothedSpeed / FMath::Max(StrideLength, 1.f), 0.8f, 3.2f);
		MovePhase = FMath::Fmod(MovePhase + 2.f * PI * FreqHz * Dt, 4.f * PI);
	}
	const float SinPhase = FMath::Sin(MovePhase);
	const float BobAmp = 2.8f * (1.f + 0.9f * RunBlend);
	const float MoveBob = BobAmp * (0.65f * SinPhase + 0.35f);
	const float MovePitch = -(1.5f + 4.5f * RunBlend)
		+ FMath::Sin(MovePhase + 0.6f) * 1.6f;
	const float MoveRoll = FMath::Sin(MovePhase * 0.5f) * 2.2f;
	const float IdleBob = FMath::Sin(NowSeconds() * 1.7f
		+ BreathingPhaseOffset) * 0.35f;
	// 待命/跟随静止时偶尔低头嗅地（俯仰摆动）
	const float IdlePitch = -2.f + 2.f * FMath::Sin(
		NowSeconds() * 0.55f + BreathingPhaseOffset);

	const float BobZ = (MoveBob * MoveBlend
		+ IdleBob * (1.f - MoveBlend)) * ProceduralWeight;
	const float Pitch = (MovePitch * MoveBlend
		+ IdlePitch * (1.f - MoveBlend)) * ProceduralWeight;
	const float Roll = MoveRoll * MoveBlend * ProceduralWeight;

	if (GetMesh() && GetMesh()->GetSkeletalMeshAsset())
	{
		GetMesh()->SetRelativeLocation(
			MeshBaseLocation + FVector(0.f, 0.f, BobZ));
		const FQuat OffsetQuat = FRotator(Pitch, 0.f, Roll).Quaternion();
		GetMesh()->SetRelativeRotation(
			(OffsetQuat * MeshBaseRotation.Quaternion()).Rotator());
	}
	else if (PlaceholderBody && PlaceholderBody->IsVisible())
	{
		PlaceholderBody->SetRelativeLocation(
			BodyBaseLocation + FVector(0.f, 0.f, BobZ));
		PlaceholderBody->SetRelativeRotation(FRotator(Pitch, 0.f, Roll));
		if (PlaceholderHead)
		{
			// 头跟随身体起伏并多一点点头（嗅闻/奔跑点头）
			PlaceholderHead->SetRelativeLocation(
				HeadBaseLocation + FVector(0.f, 0.f, BobZ * 1.15f));
			PlaceholderHead->SetRelativeRotation(
				FRotator(Pitch * 1.3f, 0.f, Roll));
		}
	}
	bProceduralPoseApplied = true;
}

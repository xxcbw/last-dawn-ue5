#include "NPC/LDCampNpcCharacter.h"
#include "Components/CapsuleComponent.h"
#include "Components/SkeletalMeshComponent.h"
#include "Engine/World.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "Kismet/GameplayStatics.h"
#include "TimerManager.h"
#include "LDSurvivalComponent.h"
#include "LDDayNightCycle.h"
#include "Combat/LDDamageReceiverComponent.h"
#include "Combat/LDNightRaidManager.h"
#include "World/LDWatchtower.h" // 驻守职责读塔位置/GarrisonRange
#include "Systems/LDCampPopulationComponent.h"
#include "Systems/LDQuestComponent.h"
#include "Systems/LDStoryComponent.h"

DEFINE_LOG_CATEGORY_STATIC(LogLDCampNpc, Log, All);

ALDCampNpcCharacter::ALDCampNpcCharacter()
{
	PrimaryActorTick.bCanEverTick = false; // 无 Tick：转向走低频定时器
	// 成人胶囊（与 ACharacter 默认一致，骨骼网格 -88 偏移正好对齐；
	// 主角 42/96 偏壮，NPC 用标准成人尺寸）
	GetCapsuleComponent()->InitCapsuleSize(34.f, 88.f);
	bUseControllerRotationPitch = false;
	bUseControllerRotationYaw = false;
	bUseControllerRotationRoll = false;
	// 无 AI 控制器、不自动附身：作息行走由低频定时器覆写水平速度、
	// 移动组件积分（与伙伴犬同口径），朝向由步进平滑转 Yaw。
	// 关刹车防速度在两次覆写间被刹掉；停走时显式清水平速度。
	// bEnableSchedule=false 时 BeginPlay 清零 MaxWalkSpeed 回站桩
	AIControllerClass = nullptr;
	AutoPossessAI = EAutoPossessAI::Disabled;
	UCharacterMovementComponent* Move = GetCharacterMovement();
	Move->MaxWalkSpeed = ScheduleWalkSpeed;
	Move->BrakingDecelerationWalking = 0.f;
	Move->bOrientRotationToMovement = false;
	Move->JumpZVelocity = 0.f;
	// 骨骼网格留空：蓝图子类指定 Quaternius 幸存者模型（见头文件），
	// C++ 不硬引用资产路径，模型换代不用改代码重编

	CampNpc = CreateDefaultSubobject<ULDCampNpcComponent>(TEXT("CampNpc"));

	Survival = CreateDefaultSubobject<ULDSurvivalComponent>(TEXT("Survival"));
	Survival->MaxHealth = MaxHealth;
	Survival->Health = MaxHealth;
	// NPC 不模拟饥渴：衰减清零 + 关生存 Tick（默认 0.25s 降频 Tick 是
	// 给主角的），只保留血量与 OnDeath；否则 NPC 会自己饿死掉人口
	Survival->FoodDecayPerSec = 0.f;
	Survival->WaterDecayPerSec = 0.f;
	Survival->StarveDamagePerSec = 0.f;
	Survival->PrimaryComponentTick.bCanEverTick = false;

	DamageReceiver = CreateDefaultSubobject<ULDDamageReceiverComponent>(TEXT("DamageReceiver"));
	// NPC 口径：不吃爆头/肢体倍率（与主角一致），不击退、不硬直，
	// 站桩挨打只掉血；OnDamaged 广播保留给蓝图受击反应
	DamageReceiver->HeadWeaknessMultiplier = 1.f;
	DamageReceiver->LimbMultiplier = 1.f;
	DamageReceiver->KnockbackResistance = 1.f;
	DamageReceiver->StaggerThreshold = 100000.f;
}

void ALDCampNpcCharacter::SyncNpcIdToComponent()
{
	if (!CampNpc) return;
	if (NpcId.IsNone() && !CampNpc->NpcId.IsNone())
	{
		NpcId = CampNpc->NpcId; // 旧蓝图只填了组件：反向认领，不清掉
		return;
	}
	CampNpc->NpcId = NpcId;
}

void ALDCampNpcCharacter::OnConstruction(const FTransform& Transform)
{
	Super::OnConstruction(Transform);
	SyncNpcIdToComponent(); // 编辑器里改 NpcId 即同步，组件面板可见
}

void ALDCampNpcCharacter::PreInitializeComponents()
{
	// 时序关键点：组件 BeginPlay 在 Actor 的 Super::BeginPlay() 内触发，
	// CampNpc 组件一 BeginPlay 就拿 NpcId 注册——必须在此（组件初始化
	// 前、蓝图/实例属性已加载）同步，等 Actor BeginPlay 再同步太晚
	SyncNpcIdToComponent();
	if (Survival)
	{
		// 蓝图改的 MaxHealth 在此灌入并回满（构造时还读不到蓝图值）
		Survival->MaxHealth = MaxHealth;
		Survival->Health = MaxHealth;
	}
	Super::PreInitializeComponents();
}

void ALDCampNpcCharacter::BeginPlay()
{
	Super::BeginPlay(); // CampNpc 组件在此期间完成人口注册
	if (Survival)
	{
		Survival->OnDeath.AddDynamic(this, &ALDCampNpcCharacter::HandleSurvivalDeath);
	}
	if (NpcId.IsNone())
	{
		UE_LOG(LogLDCampNpc, Warning,
			TEXT("NPC %s 未填 NpcId，不计入营地人口（核心五人填 NPC_SHEN/TANG/CHUI/LIN/MAN）。"),
			*GetName());
	}
	if (bFacePlayerWhenNear && IsAlive())
	{
		// 低频定时器查玩家方位（钳 ≥0.5s 即 ≤2Hz），不 Tick
		if (UWorld* World = GetWorld())
		{
			World->GetTimerManager().SetTimer(FacePlayerTimer, this,
				&ALDCampNpcCharacter::HandleFacePlayerCheck,
				FMath::Max(FaceCheckInterval, 0.5f), true);
		}
	}
	// 日夜作息：记摆放点作招募者环线锚点；先按当前昼夜落点决策
	// 一次（夜里开局直接回篝火，不等第一拍），再起 0.5Hz 决策表，
	// 首拍按 NpcId 哈希错峰，五人不同帧齐发
	HomeLocation = GetActorLocation();
	if (DamageReceiver)
	{
		DamageReceiver->OnDamaged.AddUniqueDynamic(this,
			&ALDCampNpcCharacter::HandleScheduleDamaged);
	}
	if (!bEnableSchedule && !bGarrisonDuty)
	{
		GetCharacterMovement()->MaxWalkSpeed = 0.f; // 站桩口径（驻守职责优先）
	}
	else if (IsAlive())
	{
		GetCharacterMovement()->MaxWalkSpeed =
			FMath::Max(ScheduleWalkSpeed, 10.f);
		HandleScheduleDecision();
		EnsureScheduleDecisionTimer();
	}
}

void ALDCampNpcCharacter::EndPlay(const EEndPlayReason::Type EndPlayReason)
{
	if (UWorld* World = GetWorld())
	{
		World->GetTimerManager().ClearTimer(FacePlayerTimer);
		World->GetTimerManager().ClearTimer(ScheduleDecisionTimer);
		World->GetTimerManager().ClearTimer(ScheduleMoveTimer);
	}
	if (Survival)
	{
		Survival->OnDeath.RemoveDynamic(this, &ALDCampNpcCharacter::HandleSurvivalDeath);
	}
	if (DamageReceiver)
	{
		DamageReceiver->OnDamaged.RemoveDynamic(this,
			&ALDCampNpcCharacter::HandleScheduleDamaged);
	}
	Super::EndPlay(EndPlayReason);
}

void ALDCampNpcCharacter::SetNpcId(FName NewNpcId)
{
	if (NpcId == NewNpcId) return;
	const FName OldNpcId = NpcId;
	NpcId = NewNpcId;
	SyncNpcIdToComponent();
	if (!HasActorBegunPlay() || !CampNpc) return; // 注册前改：组件 BeginPlay 自会用新 Id
	// 已开始游戏：组件无公开的改 Id 重注册接口，走登记簿公开接口
	// 先注销旧 Id（注销不写死标记）再注册新 Id
	if (ULDCampPopulationComponent* Registry =
			ULDCampPopulationComponent::GetActiveRegistry())
	{
		if (!OldNpcId.IsNone()) Registry->UnregisterNpc(OldNpcId);
		if (!NewNpcId.IsNone()) Registry->RegisterNpc(NewNpcId, this);
	}
	// 注：登记簿尚未就位（玩家未生成）时组件的 0.5s 重试会读到
	// 已同步的新 Id 注册，不用在这里补
}

bool ALDCampNpcCharacter::Interact(AActor* Interactor)
{
	if (!IsAlive()) return false;
	AActor* Who = Interactor;
	if (!Who)
	{
		Who = UGameplayStatics::GetPlayerPawn(this, 0);
	}
	if (!Who) return false;
	if (FVector::Dist(GetActorLocation(), Who->GetActorLocation()) > InteractRange)
	{
		return false; // 太远不触发，防隔墙对话
	}
	// 委托链 C++ 兜底接线（此前只靠蓝图接、蓝图未装配时点 NPC
	// 什么都不发生，26 个委托永远接不到）：查当前环，未接则接、
	// 待交付则交付（发奖/好感链推进在任务组件内）。蓝图仍可经
	// OnInteract/ReceiveInteract 播对话，不要重复 Accept/TurnIn
	if (!NpcId.IsNone())
	{
		ULDQuestComponent* Quest =
			Who->FindComponentByClass<ULDQuestComponent>();
		ULDStoryComponent* Story =
			Who->FindComponentByClass<ULDStoryComponent>();
		if (Quest && Story)
		{
			const FName CurrentQuest =
				Story->GetNpcChainCurrentQuest(NpcId);
			if (!CurrentQuest.IsNone())
			{
				const ELDQuestStatus Status =
					Quest->GetQuestStatus(CurrentQuest);
				if (Status == ELDQuestStatus::Available)
				{
					Quest->AcceptQuest(CurrentQuest);
				}
				else if (Status == ELDQuestStatus::ReadyToTurnIn)
				{
					Quest->TurnInQuest(CurrentQuest);
				}
			}
		}
	}
	// 对话暂停作息：停步原地面向玩家（转向表在静止态生效），
	// 蓝图对话结束调 EndTalking 立即恢复，不调超时自动恢复
	if (bEnableSchedule && GetWorld())
	{
		StopScheduleMovement();
		StateUntilSeconds = GetWorld()->GetTimeSeconds()
			+ FMath::Max(TalkPauseSeconds, 1.f);
		SetScheduleState(ELDCampNpcScheduleState::Talking);
	}
	OnInteract.Broadcast(NpcId, Who);
	ReceiveInteract(Who);
	return true;
}

void ALDCampNpcCharacter::EndTalking()
{
	if (ScheduleState != ELDCampNpcScheduleState::Talking) return;
	StateUntilSeconds = 0.f;
	HandleScheduleDecision(); // 立即按当前昼夜恢复，不等下一拍
}

float ALDCampNpcCharacter::ApplyNpcDamage(float Amount, AActor* /*Instigator*/)
{
	if (!IsAlive() || Amount <= 0.f) return 0.f;
	const float Before = Survival->Health;
	Survival->ApplyDamage(Amount); // 归零时 OnDeath -> HandleSurvivalDeath
	// 直扣路径不经 DamageReceiver::OnDamaged，警戒在此补触发
	if (IsAlive() && GetWorld())
	{
		EnterAlert(GetWorld()->GetTimeSeconds());
	}
	return Before - Survival->Health;
}

void ALDCampNpcCharacter::HandleSurvivalDeath()
{
	if (bDead) return;
	bDead = true;
	// 驻守职责随死亡清除（塔侧指派由塔 1Hz 扫描清并广播失效；
	// 本处只清 NPC 侧，防尸体被对账误判仍在驻守）
	bGarrisonDuty = false;
	GarrisonTower.Reset();
	if (UWorld* World = GetWorld())
	{
		World->GetTimerManager().ClearTimer(FacePlayerTimer);
		World->GetTimerManager().ClearTimer(ScheduleDecisionTimer);
		World->GetTimerManager().ClearTimer(ScheduleMoveTimer);
	}
	// 上报人口登记簿：写死标记（Story 计数器 npc_dead_<NpcId>，随存档
	// 落盘）并重算 camp_population。登记簿同时绑了 Survival::OnDeath
	// 做重算，NotifyDied 内部对重复标记幂等，两条路不冲突
	if (CampNpc) CampNpc->NotifyDied();
	// 尸体不挡路、不再承伤判定：关碰撞与移动，网格留给蓝图倒地动画；
	// 不直接 Destroy（蓝图决定收尸时机；读档已死抑制由登记簿处理）
	SetActorEnableCollision(false);
	if (USkeletalMeshComponent* Mesh = GetMesh())
	{
		Mesh->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	}
	GetCharacterMovement()->DisableMovement();
	OnDied.Broadcast(NpcId);
	ReceiveDeath();
	UE_LOG(LogLDCampNpc, Log, TEXT("NPC %s 死亡，已上报人口登记簿。"),
		*NpcId.ToString());
}

void ALDCampNpcCharacter::HandleFacePlayerCheck()
{
	if (!IsAlive()) return;
	if (IsScheduleMoving()) return; // 行走朝向归步进表，不与转向表打架
	APawn* Player = UGameplayStatics::GetPlayerPawn(this, 0);
	if (!Player) return;
	const FVector ToPlayer = Player->GetActorLocation() - GetActorLocation();
	if (ToPlayer.Size2D() > FacePlayerRange) return; // 距离裁剪：远处不转
	const float TargetYaw = ToPlayer.Rotation().Yaw;
	const float CurrentYaw = GetActorRotation().Yaw;
	if (FMath::Abs(FMath::FindDeltaAngleDegrees(CurrentYaw, TargetYaw)) < 5.f)
	{
		return; // 已大致面朝玩家，不做无谓旋转
	}
	// 每检查周期最多转 60°：0.5s 一步的缓转，不瞬间 snap 到玩家
	const float NewYaw = FMath::FixedTurn(CurrentYaw, TargetYaw, 60.f);
	SetActorRotation(FRotator(0.f, NewYaw, 0.f));
}

// ============================================================================
// 日夜作息（Docs/CampNpcSchedule.md）
// 白天：各自职能区小环线巡逻、到点停留；夜里（19:00-06:00，
// ALDDayNightCycle::IsNight 口径）回篝火围坐休息；黎明恢复巡逻。
// 夜袭/受击：退到篝火休息位原地警戒（不迎战、不乱跑，简单可靠）；
// 对话：暂停移动，结束/超时恢复。无 NavMesh 依赖：营地内开阔地
// 直线行走 + 移动组件碰撞滑动，卡住跳点/就地休息兜底；将来刷
// NavMesh 后可换寻路，路线表与状态机不用动。
// 性能：决策 0.5Hz 错峰（五人合计 2.5 次/秒查昼夜/夜袭/距离），
// 行走步进 4Hz 仅行走时起表；玩家 >60m 停移动只保位置。
// ============================================================================
namespace
{
	// 到点判定半径（cm）：步进 0.25s × 140cm/s = 35cm/步，70 留余量
	constexpr float ScheduleArrivalRadius = 70.f;

	// 静止态缓转朝向某 XY 点（每决策拍最多转 MaxStepDegrees，不 snap）
	void TurnYawTowardXY(AActor* Actor, const FVector2D& PointXY,
		float MaxStepDegrees)
	{
		const FVector Loc = Actor->GetActorLocation();
		const FVector2D To = PointXY - FVector2D(Loc.X, Loc.Y);
		if (To.SizeSquared() < 100.f) return;
		const float TargetYaw = FMath::RadiansToDegrees(
			FMath::Atan2(To.Y, To.X));
		const float NewYaw = FMath::FixedTurn(
			Actor->GetActorRotation().Yaw, TargetYaw, MaxStepDegrees);
		Actor->SetActorRotation(FRotator(0.f, NewYaw, 0.f));
	}
}

void ALDCampNpcCharacter::SetScheduleState(ELDCampNpcScheduleState NewState)
{
	if (ScheduleState == NewState) return;
	ScheduleState = NewState;
	OnScheduleStateChanged.Broadcast(NpcId, NewState);
}

void ALDCampNpcCharacter::StopScheduleMovement()
{
	if (UWorld* World = GetWorld())
	{
		World->GetTimerManager().ClearTimer(ScheduleMoveTimer);
	}
	if (UCharacterMovementComponent* Move = GetCharacterMovement())
	{
		Move->Velocity.X = 0.f;
		Move->Velocity.Y = 0.f;
	}
}

void ALDCampNpcCharacter::StartScheduleMoveTimer()
{
	UWorld* World = GetWorld();
	if (!World || World->GetTimerManager().IsTimerActive(ScheduleMoveTimer))
	{
		return;
	}
	World->GetTimerManager().SetTimer(ScheduleMoveTimer, this,
		&ALDCampNpcCharacter::HandleScheduleMoveStep,
		FMath::Max(ScheduleMoveStepInterval, 0.05f), true);
	HandleScheduleMoveStep(); // 立即迈第一步，不等 0.25s
}

void ALDCampNpcCharacter::EnsureScheduleDecisionTimer()
{
	UWorld* World = GetWorld();
	if (!World || World->GetTimerManager().IsTimerActive(ScheduleDecisionTimer))
	{
		return;
	}
	const float Interval = FMath::Max(ScheduleDecisionInterval, 0.5f);
	const float Stagger =
		static_cast<float>(GetTypeHash(NpcId) % 5) * 0.4f;
	World->GetTimerManager().SetTimer(ScheduleDecisionTimer,
		this, &ALDCampNpcCharacter::HandleScheduleDecision,
		Interval, true, Interval + Stagger);
}

// ============================================================================
// 瞭望塔驻守职责：复用作息的行走机制（决策 0.5Hz + 步进 4Hz 覆写
// 水平速度，无 NavMesh 直线行走+碰撞滑动+卡住兜底，与巡逻同口径）。
// 驻守位取塔基朝营地中心一侧 260cm（塔在营地中心时取 +X）：不站
// 塔腿正中、不堵塔下通道，且在塔 GarrisonRange（默认 900）内；
// 蓝图把 GarrisonRange 改到 <260 时钳到其一半，保证到点必生效。
// ============================================================================
ALDWatchtower* ALDCampNpcCharacter::GetGarrisonTower() const
{
	return GarrisonTower.Get();
}

bool ALDCampNpcCharacter::SetGarrisonDuty(ALDWatchtower* Tower)
{
	if (!Tower || !IsAlive()) return false;
	GarrisonTower = Tower;
	bGarrisonDuty = true;
	GarrisonEffectiveRange = FMath::Max(Tower->GarrisonRange, 0.f);
	const FVector TowerLoc = Tower->GetActorLocation();
	FVector2D ToCamp(CampCenter.X - TowerLoc.X, CampCenter.Y - TowerLoc.Y);
	if (ToCamp.SizeSquared() < 100.f)
	{
		ToCamp = FVector2D(1.f, 0.f); // 塔在营地中心：朝 +X 站
	}
	const float PostOffset = FMath::Min(260.f,
		FMath::Max(GarrisonEffectiveRange * 0.5f, 0.f));
	GarrisonPostXY = FVector2D(TowerLoc.X, TowerLoc.Y)
		+ ToCamp.GetSafeNormal() * PostOffset;
	// 站桩配置（bEnableSchedule=false）被指派也要能走：恢复步速
	// 并确保决策表在跑（BeginPlay 站桩时没起表）
	GetCharacterMovement()->MaxWalkSpeed =
		FMath::Max(ScheduleWalkSpeed, 10.f);
	EnsureScheduleDecisionTimer();
	// 对话/受击警戒中只记职责不抢人：决策表在对话结束/警戒
	// 到期后自动转驻守（见 HandleScheduleDecision 优先级）
	if (ScheduleState == ELDCampNpcScheduleState::Talking
		|| ScheduleState == ELDCampNpcScheduleState::Alert)
	{
		return true;
	}
	// 立即裁决一拍起行/到点停留，不等下一决策拍（玩家刚点
	// 指派就要看见 NPC 动身）
	if (GetWorld())
	{
		HandleGarrisonDecision(GetWorld()->GetTimeSeconds());
	}
	return true;
}

void ALDCampNpcCharacter::ClearGarrisonDuty()
{
	if (!bGarrisonDuty) return;
	bGarrisonDuty = false;
	GarrisonTower.Reset();
	GarrisonEffectiveRange = 0.f;
	const bool bWasGarrisonState =
		ScheduleState == ELDCampNpcScheduleState::GarrisonDuty
		|| ScheduleState == ELDCampNpcScheduleState::GarrisonHold;
	if (!bWasGarrisonState)
	{
		return; // 对话/警戒中只清职责，不打断当前状态
	}
	StopScheduleMovement();
	if (bEnableSchedule)
	{
		// 立即按当前昼夜恢复作息（白天巡逻/夜里回篝火），
		// 不等下一决策拍；先切停留态让决策走出发分支
		StateUntilSeconds = 0.f;
		SetScheduleState(ELDCampNpcScheduleState::DayDwell);
		HandleScheduleDecision();
	}
	else
	{
		// 回站桩：清步速与决策表（驻守期间临时起的表一并停，
		// 零常驻开销；再次被指派时 SetGarrisonDuty 重起）
		GetCharacterMovement()->MaxWalkSpeed = 0.f;
		SetScheduleState(ELDCampNpcScheduleState::DayDwell);
		if (UWorld* World = GetWorld())
		{
			World->GetTimerManager().ClearTimer(ScheduleDecisionTimer);
		}
	}
}

bool ALDCampNpcCharacter::HandleGarrisonDecision(float NowSeconds)
{
	if (!bGarrisonDuty || !IsAlive()) return false;
	// 塔被拆除/流式卸载：职责失去对象，自行清除并回作息
	// （塔侧指派随塔销毁消失，存档按 WatchtowerId 对号，
	// 塔重生后 HUD 对账会按塔侧指派重新派职责）
	if (!GarrisonTower.IsValid())
	{
		ClearGarrisonDuty();
		return true;
	}
	const FVector Loc = GetActorLocation();
	const FVector2D PosXY(Loc.X, Loc.Y);
	const float ToPost = (GarrisonPostXY - PosXY).Size();
	if (ToPost <= ScheduleArrivalRadius)
	{
		// 到点停留：面朝营地外（背对营地中心看塔外，驻守
		// 警戒朝向；玩家贴近时面向玩家转向表优先，同夜休）
		if (ScheduleState != ELDCampNpcScheduleState::GarrisonHold)
		{
			StopScheduleMovement();
			StateUntilSeconds = 0.f;
			SetScheduleState(ELDCampNpcScheduleState::GarrisonHold);
		}
		APawn* Player = UGameplayStatics::GetPlayerPawn(this, 0);
		const bool bPlayerNear = Player && bFacePlayerWhenNear
			&& FVector::Dist2D(Loc, Player->GetActorLocation())
				<= FacePlayerRange;
		if (!bPlayerNear)
		{
			TurnYawTowardXY(this,
				PosXY + (PosXY - FVector2D(CampCenter.X, CampCenter.Y)),
				45.f);
		}
		return true;
	}
	// 卡住等待未到期（见决策表卡住分支）：原地等一会再重试，
	// 不每拍硬顶同一面墙
	if (ScheduleState == ELDCampNpcScheduleState::GarrisonHold
		&& NowSeconds < StateUntilSeconds)
	{
		return true;
	}
	// 走向驻守位（已在走则只确保步进表在跑，防裁剪/暂停后
	// 步进表被停而状态还停在行走；卡住基线只在起行时记，
	// 每拍重置会让卡住检测永远不触发）
	MoveTargetXY = GarrisonPostXY;
	if (ScheduleState != ELDCampNpcScheduleState::GarrisonDuty)
	{
		LastDecisionPosCheckAt = NowSeconds;
		LastDecisionPosXY = PosXY;
	}
	SetScheduleState(ELDCampNpcScheduleState::GarrisonDuty);
	StartScheduleMoveTimer();
	return true;
}

TArray<FVector2D> ALDCampNpcCharacter::ResolvePatrolRoute() const
{
	const FVector2D CenterXY(CampCenter.X, CampCenter.Y);
	if (!CustomPatrolOffsets.IsEmpty())
	{
		TArray<FVector2D> Route;
		for (const FVector2D& Offset : CustomPatrolOffsets)
		{
			Route.Add(CenterXY + Offset);
		}
		return Route;
	}
	// 内置路线：相对篝火（原点）的偏移，每人绕自己职能站位小环线，
	// 五条线分居不同象限不重叠（站位坐标见 create_main_level.py
	// NPC_PLACEMENTS；帐篷/木屋/房车/瞭望塔/工作台/床铺坐标同表）。
	// 待编辑器核对：道具实际占地未实测，直线段可能擦边，靠碰撞
	// 滑动 + 卡住跳点兜底，核对后微调本表或填 CustomPatrolOffsets
	static const TMap<FName, TArray<FVector2D>> BuiltinRoutes = {
		// 沈伯守篝火：西南象限小环
		{ TEXT("NPC_SHEN"), { FVector2D(-320.f, -260.f),
			FVector2D(-620.f, -420.f), FVector2D(-180.f, -620.f) } },
		// 阿棠靠水箱：南侧东西向
		{ TEXT("NPC_TANG"), { FVector2D(950.f, -1150.f),
			FVector2D(600.f, -1050.f), FVector2D(1250.f, -1000.f) } },
		// 老锤靠工坊料堆：南墙内侧
		{ TEXT("NPC_CHUI"), { FVector2D(150.f, -1250.f),
			FVector2D(-250.f, -1050.f), FVector2D(520.f, -1280.f) } },
		// 林晚帐篷区：东北象限
		{ TEXT("NPC_LIN"), { FVector2D(850.f, 620.f),
			FVector2D(1150.f, 760.f), FVector2D(700.f, 300.f) } },
		// 小满靠瞭望塔（电台）：北侧
		{ TEXT("NPC_MAN"), { FVector2D(1000.f, 1080.f),
			FVector2D(700.f, 1250.f), FVector2D(1250.f, 900.f) } },
	};
	if (const TArray<FVector2D>* Found = BuiltinRoutes.Find(NpcId))
	{
		TArray<FVector2D> Route;
		for (const FVector2D& Offset : *Found)
		{
			Route.Add(CenterXY + Offset);
		}
		return Route;
	}
	// 招募者/未知 Id：出生点周边小环线（角度按 Id 哈希错开）
	const FVector2D HomeXY(HomeLocation.X, HomeLocation.Y);
	const float BaseAngle = static_cast<float>(GetTypeHash(NpcId) % 360);
	TArray<FVector2D> Route;
	Route.Add(HomeXY);
	for (const float Delta : { 0.f, 140.f })
	{
		const float Rad = FMath::DegreesToRadians(BaseAngle + Delta);
		Route.Add(HomeXY + FVector2D(FMath::Cos(Rad), FMath::Sin(Rad))
			* 380.f);
	}
	return Route;
}

FVector2D ALDCampNpcCharacter::ResolveNightRestSpot() const
{
	// 五人分角度围篝火（避开工作台 315°/床铺 45° 方位与出生通道
	// 正西 180°），招募者按 Id 哈希取角；半径 NightRestRadius
	static const TMap<FName, float> RestAngles = {
		{ TEXT("NPC_SHEN"), 160.f }, { TEXT("NPC_TANG"), 250.f },
		{ TEXT("NPC_CHUI"), 300.f }, { TEXT("NPC_LIN"), 30.f },
		{ TEXT("NPC_MAN"), 95.f },
	};
	float AngleDegrees = static_cast<float>(GetTypeHash(NpcId) % 360);
	if (const float* Found = RestAngles.Find(NpcId))
	{
		AngleDegrees = *Found;
	}
	const float Rad = FMath::DegreesToRadians(AngleDegrees);
	return FVector2D(CampCenter.X, CampCenter.Y)
		+ FVector2D(FMath::Cos(Rad), FMath::Sin(Rad))
			* FMath::Max(NightRestRadius, 100.f);
}

ALDDayNightCycle* ALDCampNpcCharacter::ResolveDayNight()
{
	if (ALDDayNightCycle* Cached = CachedDayNight.Get()) return Cached;
	ALDDayNightCycle* Found = Cast<ALDDayNightCycle>(
		UGameplayStatics::GetActorOfClass(this,
			ALDDayNightCycle::StaticClass()));
	CachedDayNight = Found;
	return Found;
}

ALDNightRaidManager* ALDCampNpcCharacter::ResolveNightRaid()
{
	if (ALDNightRaidManager* Cached = CachedNightRaid.Get()) return Cached;
	ALDNightRaidManager* Found = Cast<ALDNightRaidManager>(
		UGameplayStatics::GetActorOfClass(this,
			ALDNightRaidManager::StaticClass()));
	CachedNightRaid = Found;
	return Found;
}

void ALDCampNpcCharacter::EnterAlert(float NowSeconds)
{
	// 站桩但在驻守的 NPC 受击同样退篝火（驻守不等于站着挨打），
	// 警戒结束后决策表自动送回塔基
	if ((!bEnableSchedule && !bGarrisonDuty) || !IsAlive()) return;
	AlertUntilSeconds = FMath::Max(AlertUntilSeconds,
		NowSeconds + FMath::Max(AlertHoldSeconds, 0.f));
	MoveTargetXY = ResolveNightRestSpot();
	const FVector Loc = GetActorLocation();
	const float Dist = (MoveTargetXY - FVector2D(Loc.X, Loc.Y)).Size();
	bAlertMoving = Dist > ScheduleArrivalRadius;
	SetScheduleState(ELDCampNpcScheduleState::Alert);
	if (bAlertMoving && !bScheduleCulled)
	{
		StartScheduleMoveTimer();
	}
	else if (!bAlertMoving)
	{
		StopScheduleMovement(); // 已在篝火边：原地警戒不乱跑
	}
}

void ALDCampNpcCharacter::HandleScheduleDamaged(float /*FinalDamage*/,
	const FLDDamageInfo& /*Info*/)
{
	if (GetWorld())
	{
		EnterAlert(GetWorld()->GetTimeSeconds());
	}
}

void ALDCampNpcCharacter::HandleScheduleDecision()
{
	if ((!bEnableSchedule && !bGarrisonDuty) || !IsAlive() || !GetWorld()) return;
	const float Now = GetWorld()->GetTimeSeconds();
	const FVector Loc = GetActorLocation();
	const FVector2D PosXY(Loc.X, Loc.Y);

	// 距离裁剪：玩家 >60m 停移动只保位置/状态；回到范围内续走
	// （不瞬移补位，玩家会看到 NPC 走回篝火/继续巡逻）。
	// 驻守职责豁免裁剪：玩家在塔边指派、NPC 还在营地另一头
	// 时玩家与 NPC 本就可能 >60m，裁剪会让指派永远不生效；
	// 驻守者至多每塔一人，4Hz 步进开销可忽略（均衡档口径）
	if (!bGarrisonDuty)
	if (APawn* Player = UGameplayStatics::GetPlayerPawn(this, 0))
	{
		const float PlayerDist = FVector::Dist2D(Loc,
			Player->GetActorLocation());
		if (PlayerDist > FMath::Max(ScheduleCullDistance, 0.f))
		{
			if (!bScheduleCulled)
			{
				bScheduleCulled = true;
				StopScheduleMovement();
			}
			return;
		}
	}
	bScheduleCulled = false;

	// 夜袭/受击警戒优先于一切作息（含对话：挨打先退篝火）。
	// 例外：驻守者夜袭进行中本人未受击时不离塔——驻守的意义
	// 就是夜里给塔满警戒半径，夜袭一来就跑等于白派；本人受击
	// （AlertUntilSeconds 未到期）照常退篝火，警戒结束回塔
	ALDNightRaidManager* Raid = ResolveNightRaid();
	const bool bRaidActive = Raid && Raid->bRaidActive;
	if ((bRaidActive && !bGarrisonDuty) || Now < AlertUntilSeconds)
	{
		if (ScheduleState != ELDCampNpcScheduleState::Alert)
		{
			EnterAlert(Now);
		}
		else if (bAlertMoving)
		{
			StartScheduleMoveTimer(); // 裁剪恢复后续退
		}
		else
		{
			// 篝火边警戒：面朝外（背对篝火看围墙方向）
			TurnYawTowardXY(this,
				PosXY + (PosXY - FVector2D(CampCenter.X, CampCenter.Y)),
				45.f);
		}
		return;
	}

	// 对话暂停未到期：保持站立（面向玩家归转向表）
	if (ScheduleState == ELDCampNpcScheduleState::Talking
		&& Now < StateUntilSeconds)
	{
		return;
	}

	ALDDayNightCycle* DayNight = ResolveDayNight();
	const bool bNight = DayNight && DayNight->IsNight();
	// 无昼夜系统按白天巡逻（骨架关卡可测，与游商同口径）

	// 行走中卡住检测：一个决策周期几乎没挪动且离目标还远 =
	// 撞上道具/墙，巡逻跳点、回篝火就地休息、警戒就地站，不硬顶
	if (IsScheduleMoving())
	{
		const float SinceCheck = Now - LastDecisionPosCheckAt;
		const float Moved = (PosXY - LastDecisionPosXY).Size();
		const float ToTarget = (MoveTargetXY - PosXY).Size();
		LastDecisionPosCheckAt = Now;
		LastDecisionPosXY = PosXY;
		if (SinceCheck >= FMath::Max(ScheduleDecisionInterval, 0.5f) * 0.9f
			&& Moved < 15.f && ToTarget > ScheduleArrivalRadius)
		{
			StopScheduleMovement();
			bAlertMoving = false;
			if (bGarrisonDuty
				&& ScheduleState == ELDCampNpcScheduleState::GarrisonDuty)
			{
				// 驻守途中卡住：已在塔生效范围内就地驻守
				// （驻守位改记当前位置，半径照样满额）；
				// 还在范围外则等 3 秒重试起行（碰撞滑动
				// 可能已把人挤出卡点），不放弃职责
				const float ToTower = GarrisonTower.IsValid()
					? FVector::Dist2D(Loc,
						GarrisonTower->GetActorLocation())
					: FLT_MAX;
				if (ToTower <= FMath::Max(GarrisonEffectiveRange - 50.f, 0.f))
				{
					GarrisonPostXY = PosXY;
					StateUntilSeconds = 0.f;
				}
				else
				{
					StateUntilSeconds = Now + 3.f;
				}
				SetScheduleState(ELDCampNpcScheduleState::GarrisonHold);
			}
			else if (bNight)
			{
				SetScheduleState(ELDCampNpcScheduleState::NightRest);
			}
			else
			{
				StateUntilSeconds = Now + 2.f; // 短停后决策自动跳下一点
				SetScheduleState(ELDCampNpcScheduleState::DayDwell);
			}
			UE_LOG(LogLDCampNpc, Log,
				TEXT("NPC %s 作息行走卡住，已跳过当前目标点。"),
				*NpcId.ToString());
		}
		return; // 行走中其余裁决归步进表（到点切换）
	}

	// 瞭望塔驻守优先于日夜作息（夜里不回篝火、白天不巡逻，
	// 否则走出 GarrisonRange 驻守自动失效）；对话/受击警戒
	// 已在上方先行裁决，结束后自动汇回这里回塔
	if (bGarrisonDuty && HandleGarrisonDecision(Now))
	{
		return;
	}

	if (bNight)
	{
		if (ScheduleState == ELDCampNpcScheduleState::NightRest)
		{
			// 休息面朝篝火（玩家贴近时转向表优先面朝玩家：
			// 转向表 0.5s 一拍转 60°，本处 2s 一拍转 45°，
			// 玩家在 FacePlayerRange 内时不抢朝向）
			APawn* Player = UGameplayStatics::GetPlayerPawn(this, 0);
			const bool bPlayerNear = Player && bFacePlayerWhenNear
				&& FVector::Dist2D(Loc, Player->GetActorLocation())
					<= FacePlayerRange;
			if (!bPlayerNear)
			{
				TurnYawTowardXY(this,
					FVector2D(CampCenter.X, CampCenter.Y), 45.f);
			}
			return;
		}
		// 入夜/黎明前恢复：走向篝火休息位（已在位直接休息）
		MoveTargetXY = ResolveNightRestSpot();
		if ((MoveTargetXY - PosXY).Size() <= ScheduleArrivalRadius)
		{
			StopScheduleMovement();
			SetScheduleState(ELDCampNpcScheduleState::NightRest);
			return;
		}
		LastDecisionPosCheckAt = Now;
		LastDecisionPosXY = PosXY;
		SetScheduleState(ELDCampNpcScheduleState::NightGather);
		StartScheduleMoveTimer();
		return;
	}

	// 白天：停留未到期保持站立（面朝营地中心缓转）
	if (ScheduleState == ELDCampNpcScheduleState::DayDwell
		&& Now < StateUntilSeconds)
	{
		TurnYawTowardXY(this, FVector2D(CampCenter.X, CampCenter.Y),
			30.f);
		return;
	}
	// 出发下一巡逻点（停留到期/黎明/警戒结束/对话结束都汇到这）
	const TArray<FVector2D> Route = ResolvePatrolRoute();
	if (Route.IsEmpty()) return;
	PatrolIndex = (PatrolIndex + 1) % Route.Num();
	MoveTargetXY = Route[PatrolIndex];
	LastDecisionPosCheckAt = Now;
	LastDecisionPosXY = PosXY;
	SetScheduleState(ELDCampNpcScheduleState::DayPatrol);
	StartScheduleMoveTimer();
}

void ALDCampNpcCharacter::HandleScheduleMoveStep()
{
	if ((!bEnableSchedule && !bGarrisonDuty) || !IsAlive()
		|| bScheduleCulled || !IsScheduleMoving())
	{
		StopScheduleMovement();
		return;
	}
	UCharacterMovementComponent* Move = GetCharacterMovement();
	if (!Move || Move->MovementMode == MOVE_Falling) return;
	const FVector Loc = GetActorLocation();
	const FVector2D ToTarget = MoveTargetXY - FVector2D(Loc.X, Loc.Y);
	const float Dist = ToTarget.Size();
	if (Dist <= ScheduleArrivalRadius)
	{
		StopScheduleMovement();
		const float Now = GetWorld() ? GetWorld()->GetTimeSeconds() : 0.f;
		switch (ScheduleState)
		{
		case ELDCampNpcScheduleState::DayPatrol:
			StateUntilSeconds = Now + FMath::FRandRange(
				FMath::Min(PatrolDwellMinSeconds, PatrolDwellMaxSeconds),
				FMath::Max(PatrolDwellMinSeconds, PatrolDwellMaxSeconds));
			SetScheduleState(ELDCampNpcScheduleState::DayDwell);
			break;
		case ELDCampNpcScheduleState::NightGather:
			SetScheduleState(ELDCampNpcScheduleState::NightRest);
			break;
		case ELDCampNpcScheduleState::Alert:
			bAlertMoving = false; // 到篝火边，原地警戒
			break;
		case ELDCampNpcScheduleState::GarrisonDuty:
			// 到塔基驻守位：停留面朝外（朝向由决策表缓转，
			// 塔侧 IsGarrisoned 实时判定、1Hz 扫描广播生效）
			StateUntilSeconds = 0.f;
			SetScheduleState(ELDCampNpcScheduleState::GarrisonHold);
			break;
		default:
			break;
		}
		return;
	}
	// 覆写水平速度（移动组件积分+碰撞滑动+重力贴地，与伙伴犬
	// 同口径）；近目标减速防过冲绕圈；朝向平滑转 Yaw
	const float Speed = FMath::Max(ScheduleWalkSpeed, 10.f)
		* FMath::Clamp(Dist / 200.f, 0.35f, 1.f);
	const FVector2D Dir = ToTarget / Dist;
	Move->Velocity.X = Dir.X * Speed;
	Move->Velocity.Y = Dir.Y * Speed;
	const float TargetYaw = FMath::RadiansToDegrees(
		FMath::Atan2(Dir.Y, Dir.X));
	const FRotator TargetRot(0.f, TargetYaw, 0.f);
	SetActorRotation(FMath::RInterpTo(GetActorRotation(), TargetRot,
		FMath::Max(ScheduleMoveStepInterval, 0.05f), 6.f));
}

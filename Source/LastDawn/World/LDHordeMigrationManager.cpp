#include "World/LDHordeMigrationManager.h"
#include "Engine/World.h"
#include "EngineUtils.h" // TActorIterator（解析昼夜/血月/导演）
#include "GameFramework/Pawn.h"
#include "Kismet/GameplayStatics.h"
#include "LDInfectedAIController.h" // 巡逻态判定 + AttractToLocation
#include "LDDayNightCycle.h"
#include "LDPlayerCharacter.h" // 主角委托绑定（消息/电台/奖励）
#include "LDSurvivalComponent.h" // 成员存活/血量下降判定
#include "Systems/LDAcidRainComponent.h" // 同日互斥：酸雨进行中
#include "Systems/LDColdSnapComponent.h" // 同日互斥：寒潮日
#include "Systems/LDSeasonComponent.h" // 触发概率季节修正
#include "Systems/LDStoryComponent.h" // horde_last_day 防刷计数器
#include "TimerManager.h"
#include "World/LDBloodMoonManager.h"
#include "World/LDSpawnDirector.h" // 指定点刷怪/保护期/回收公开口
#include "World/LDWeatherSystem.h" // 同日互斥：酸雨当日锚点

DEFINE_LOG_CATEGORY_STATIC(LogLDHordeMigration, Log, All);

namespace
{
// 事件拍间隔：成员结算/激怒判定/吸引续期 1s 一拍足够
// （手机架构口径；AI 自身 0.2s 降频 Tick 做移动/追击）
constexpr float EventStepSeconds = 1.f;
// 防读档刷计数器键（随 FLDStorySaveData.Counters 落盘，
// 不升存档版本；与 distress_last_day 同套路）
const FName HordeLastDayCounter(TEXT("horde_last_day"));
// 累计清剿/穿过计数器（统计/成就事件源的持久化载体）
const FName HordeClearedTotalCounter(TEXT("horde_cleared_total"));
const FName HordePassedTotalCounter(TEXT("horde_passed_total"));
// 求救当日锚点键（同日互斥查它，与 LDDistressSignal 内部
// 同名常量同值；改那边同步改这里）
const FName DistressLastDayCounter(TEXT("distress_last_day"));

// 同世界单例守卫：已认领调度权的实例（弱指针，销毁自动
// 失效）。误摆第二个时它认领失败停用，保证同一时间至多
// 一股；主实例被删后副实例不会自动接管（同求救口径）
TWeakObjectPtr<ALDHordeMigrationManager> GPrimaryHorde;
} // namespace

ALDHordeMigrationManager::ALDHordeMigrationManager()
{
	PrimaryActorTick.bCanEverTick = false; // 手机架构：定时器驱动，不开 Tick
}

void ALDHordeMigrationManager::BeginPlay()
{
	Super::BeginPlay();
	// 无可见本体（尸群本体就是感染者）：摆放位置只是编辑器
	// 锚点，隐藏不占空间（GameMode 自动生成的在原点同理）
	SetActorHiddenInGame(true);
	SetActorEnableCollision(false);

	if (ALDHordeMigrationManager* Existing = GPrimaryHorde.Get())
	{
		if (Existing != this && Existing->GetWorld() == GetWorld())
		{
			UE_LOG(LogLDHordeMigration, Warning,
				TEXT("尸潮迁徙事件 %s 与已认领的 %s 重复，只保留先认领的一个调度（同一时间至多一股）；请在关卡里删掉多余的 ALDHordeMigrationManager"),
				*GetName(), *Existing->GetName());
			return; // 副实例停用：不排期、ForceStartEventNow 亦拒绝
		}
	}
	GPrimaryHorde = this;
	bIsPrimaryInstance = true;

	EnsurePlayerBinding();
	if (bEnabled)
	{
		// 排期检查常驻低频循环（30s 一拍）；首拍延迟一个
		// 间隔，开局先让玩家站稳
		GetWorldTimerManager().SetTimer(ScheduleTimer, this,
			&ALDHordeMigrationManager::HandleScheduleCheck,
			FMath::Max(ScheduleCheckSeconds, 5.f), /*bLoop=*/true);
	}
}

void ALDHordeMigrationManager::EndPlay(const EEndPlayReason::Type EndPlayReason)
{
	GetWorldTimerManager().ClearAllTimersForObject(this);
	Super::EndPlay(EndPlayReason);
}

bool ALDHordeMigrationManager::GetActiveMigrationInfo(
	FVector& OutMarkerLocation, FVector& OutHeading, int32& OutAliveCount)
{
	ALDHordeMigrationManager* Primary = GPrimaryHorde.Get();
	if (!Primary || !Primary->IsActive())
	{
		return false;
	}
	OutHeading = Primary->Heading;
	if (Primary->Phase == ELDHordeMigrationPhase::Warning)
	{
		OutMarkerLocation = Primary->EntryLocation;
		OutAliveCount = Primary->PlannedCount;
		return true;
	}
	// 穿行期标记指存活成员质心（尸群当前位置）；全员已结算
	// 的收尾瞬间退回入口点，下一拍事件结束标记消失
	FVector Sum = FVector::ZeroVector;
	int32 Count = 0;
	for (const FMember& Member : Primary->Members)
	{
		if (!Member.bResolved)
		{
			if (AActor* Actor = Member.Actor.Get())
			{
				Sum += Actor->GetActorLocation();
				++Count;
			}
		}
	}
	OutMarkerLocation = Count > 0 ? Sum / static_cast<float>(Count)
		: Primary->EntryLocation;
	OutAliveCount = Count;
	return true;
}

bool ALDHordeMigrationManager::HasMigrationOnDay(int32 Day)
{
	ALDHordeMigrationManager* Primary = GPrimaryHorde.Get();
	return Primary && Day > 0 && Primary->ReadLastMigrationDay() == Day;
}

TArray<FLDItemAmount> ALDHordeMigrationManager::DefaultRewardTableForCount(
	int32 Spawned)
{
	// 旧世币+材料按只数缩放（骨架值）：均衡档 8 只 = 旧世币
	// 64/废铁 8/木板 4，量级对标求救一轮（旧世币 60+材料包），
	// 尸潮要整股清剿风险更高、略高一线。ItemId 均已在物品表
	// 登记（Systems/LDItemTypes.cpp），不新增物品
	const int32 Count = FMath::Max(Spawned, 0);
	if (Count <= 0)
	{
		return TArray<FLDItemAmount>();
	}
	return {
		FLDItemAmount(LDItems::OldCoinItemId(), 8 * Count),
		FLDItemAmount(LDItems::ScrapItemId(), Count),
		FLDItemAmount(LDItems::PlankItemId(), FMath::Max(Count / 2, 1)),
	};
}

FText ALDHordeMigrationManager::CompassName(const FVector& FromCamp)
{
	// +X 北 +Y 东（关卡坐标约定）：方位角自北顺时针，
	// 45 度一扇区。零向量（入口压营地，正常不会）回退「远处」
	if (FromCamp.SizeSquared2D() < 1.f)
	{
		return NSLOCTEXT("LastDawn", "HordeCompassFar", "远处");
	}
	float Bearing = FMath::RadiansToDegrees(
		FMath::Atan2(FromCamp.Y, FromCamp.X)); // 0=北 90=东
	if (Bearing < 0.f)
	{
		Bearing += 360.f;
	}
	const int32 Sector = FMath::FloorToInt((Bearing + 22.5f) / 45.f) % 8;
	switch (Sector)
	{
	case 0: return NSLOCTEXT("LastDawn", "HordeCompassN", "北边");
	case 1: return NSLOCTEXT("LastDawn", "HordeCompassNE", "东北边");
	case 2: return NSLOCTEXT("LastDawn", "HordeCompassE", "东边");
	case 3: return NSLOCTEXT("LastDawn", "HordeCompassSE", "东南边");
	case 4: return NSLOCTEXT("LastDawn", "HordeCompassS", "南边");
	case 5: return NSLOCTEXT("LastDawn", "HordeCompassSW", "西南边");
	case 6: return NSLOCTEXT("LastDawn", "HordeCompassW", "西边");
	default: return NSLOCTEXT("LastDawn", "HordeCompassNW", "西北边");
	}
}

void ALDHordeMigrationManager::HandleScheduleCheck()
{
	EnsurePlayerBinding(); // 换 Pawn 补绑（30s 一拍顺带，不另开定时器）
	if (!bEnabled || Phase != ELDHordeMigrationPhase::Idle)
	{
		return; // 预警/穿行进行中不排新股（同一时间至多一股）
	}
	ALDDayNightCycle* Cycle = ResolveDayNight();
	if (!Cycle)
	{
		if (!bDayNightMissingWarned)
		{
			bDayNightMissingWarned = true;
			UE_LOG(LogLDHordeMigration, Warning,
				TEXT("关卡里找不到 ALDDayNightCycle，尸潮迁徙不猜白天、顺延检查（摆上昼夜系统后自动恢复）"));
		}
		return;
	}
	// 白天窗口（游戏时）；窗口外静默等下一拍
	const float Hour = Cycle->TimeOfDay;
	if (Hour < WindowStartHour || Hour >= WindowEndHour || Cycle->IsNight())
	{
		return;
	}
	const int32 Day = Cycle->DayCount;
	if (Day < FMath::Max(FirstEligibleDay, 1))
	{
		return;
	}
	// 每日至多一次 + 两股最小间隔（剧情计数器锚点，读档后
	// 当日不重刷、间隔守卫同以计数器为准）
	if (Day - ReadLastMigrationDay() < FMath::Max(MinDayGap, 1))
	{
		return;
	}
	// 血月日不触发（当晚要守营地，白天不另开尸潮线；无管理
	// 器按非血月处理，见类注释）
	if (ALDBloodMoonManager* Manager = ResolveBloodMoon())
	{
		if (Manager->IsBloodMoonDay(Day))
		{
			return;
		}
	}
	else if (!bBloodMoonMissingWarned)
	{
		bBloodMoonMissingWarned = true;
		UE_LOG(LogLDHordeMigration, Warning,
			TEXT("关卡里找不到 ALDBloodMoonManager，尸潮迁徙按非血月日处理（血月日排除不生效）"));
	}
	// 同日互斥：寒潮/求救/酸雨当日已占名额则让位
	if (IsDayClaimedByOtherEvent(Day))
	{
		return;
	}
	// 季节概率修正：复用四季感染者倍率（夏 1.15/冬 0.8），
	// 只缩放概率不抬上限；无四季组件倍率按 1
	float SeasonScale = 1.f;
	if (APawn* Pawn = UGameplayStatics::GetPlayerPawn(this, 0))
	{
		if (ULDSeasonComponent* Season =
				Pawn->FindComponentByClass<ULDSeasonComponent>())
		{
			SeasonScale = FMath::Clamp(
				Season->GetInfectedSpawnMultiplier(), 0.1f, 4.f);
		}
	}
	const float Chance = FMath::Clamp(
		TriggerChancePerCheck * SeasonScale, 0.f, 1.f);
	if (FMath::FRand() >= Chance)
	{
		return;
	}
	BeginWarning();
}

bool ALDHordeMigrationManager::IsDayClaimedByOtherEvent(int32 DayCount)
{
	APawn* Pawn = UGameplayStatics::GetPlayerPawn(this, 0);
	if (Pawn)
	{
		// 寒潮：黎明掷骰先于本窗口决定，查当日锚点即可
		if (ULDColdSnapComponent* ColdSnap =
				Pawn->FindComponentByClass<ULDColdSnapComponent>())
		{
			if (ColdSnap->HasColdSnapOnDay(DayCount))
			{
				return true;
			}
		}
		// 求救：当日锚点在剧情计数器（触发即写，含进行中）
		if (ULDStoryComponent* Story =
				Pawn->FindComponentByClass<ULDStoryComponent>())
		{
			if (Story->GetCounter(DistressLastDayCounter) == DayCount)
			{
				return true;
			}
		}
		// 酸雨进行中（预告期由下方天气系统当日锚点覆盖）
		if (ULDAcidRainComponent* AcidRain =
				Pawn->FindComponentByClass<ULDAcidRainComponent>())
		{
			if (AcidRain->IsAcidRaining())
			{
				return true;
			}
		}
	}
	// 酸雨当日已调度/已下过（天气系统锚点，含 45s 预告期）
	if (ALDWeatherSystem* Weather = Cast<ALDWeatherSystem>(
			UGameplayStatics::GetActorOfClass(this,
				ALDWeatherSystem::StaticClass())))
	{
		if (Weather->HasAcidRainOnDay(DayCount))
		{
			return true;
		}
	}
	return false;
}

bool ALDHordeMigrationManager::ForceStartEventNow()
{
	if (!bEnabled || !bIsPrimaryInstance
		|| Phase != ELDHordeMigrationPhase::Idle)
	{
		return false;
	}
	return BeginWarning();
}

bool ALDHordeMigrationManager::BeginWarning()
{
	EnsurePlayerBinding(); // 预警消息发出前先确保主角已绑委托

	int32 DayCount = 0;
	if (ALDDayNightCycle* Cycle = ResolveDayNight())
	{
		DayCount = Cycle->DayCount;
	}
	MigrationDayCount = DayCount;
	// 当日锚点先写（触发即占用当日名额：失败/读档都不重刷，
	// 同日互斥反向守卫也以此为准）。无昼夜系统时天数记 0，
	// 锚点只靠内存守卫
	if (DayCount > 0)
	{
		WriteLastMigrationDay(DayCount);
	}
	LastMigrationDayMemory = FMath::Max(LastMigrationDayMemory, DayCount);

	PickRoute();
	PlannedCount = PlannedHordeCount(DayCount);
	SpawnedCount = 0;
	KilledCount = 0;
	Members.Reset();
	ProvokedUntilTime = -1.0;
	MigratingElapsedSeconds = 0.f;
	StepsSinceProtectionRenew = 0;
	SetPhase(ELDHordeMigrationPhase::Warning);

	GetWorldTimerManager().SetTimer(WarningTimer, this,
		&ALDHordeMigrationManager::SpawnHorde,
		FMath::Max(WarningSeconds, 0.f), /*bLoop=*/false);

	const FText Compass = CompassName(EntryLocation - CampCenter);
	BroadcastMessage(FText::Format(
		NSLOCTEXT("LastDawn", "HordeWarning",
			"尸潮预警：一股尸群正从{0}穿过地图，已标在地图上，可避可打"),
		Compass));
	BroadcastRadioLog(FText::Format(
		NSLOCTEXT("LastDawn", "HordeRadioLogWarning",
			"[无线电] 第{0}天：{1}发现一股尸群（约{2}只）正穿过地图，不招惹它会自行穿过；整股清剿有旧世币和材料。"),
		FText::AsNumber(DayCount), Compass, FText::AsNumber(PlannedCount)));
	return true;
}

void ALDHordeMigrationManager::SpawnHorde()
{
	if (Phase != ELDHordeMigrationPhase::Warning)
	{
		return;
	}
	TArray<AActor*> Spawned;
	if (ALDSpawnDirector* Director = ResolveSpawnDirector())
	{
		// 走导演公开口：对象池 + Active 名额（满员先回收环境
		// 怪腾位、不突破同屏上限）+ 不注册据点。保护期覆盖
		// 穿行上限 + 余量，穿行期再续期（见 EventStep）
		Director->SpawnInfectedAtLocation(EntryLocation, PlannedCount,
			Spawned, FMath::Max(MaxMigrationSeconds, 60.f) + 120.f);
	}
	else
	{
		UE_LOG(LogLDHordeMigration, Warning,
			TEXT("关卡里找不到 ALDSpawnDirector，尸群无从生成（本股按生成失败收尾，当日名额已占用）"));
	}
	Members.Reset();
	for (int32 i = 0; i < Spawned.Num(); ++i)
	{
		AActor* Actor = Spawned[i];
		if (!Actor || Actor == this)
		{
			continue;
		}
		FMember Member;
		Member.Actor = Actor;
		Member.WaypointIndex = 1;
		// 横向散布：以路线为轴左右摊开（间距 1.8m、钳 +-7m），
		// 尸群成股穿行而非排成一列
		Member.LateralOffset = FMath::Clamp(
			(static_cast<float>(i)
				- static_cast<float>(Spawned.Num() - 1) * 0.5f) * 180.f,
			-700.f, 700.f);
		if (ULDSurvivalComponent* Survival =
				Actor->FindComponentByClass<ULDSurvivalComponent>())
		{
			Member.LastHealth = Survival->Health;
		}
		Member.StuckAnchor = Actor->GetActorLocation();
		Members.Add(Member);
	}
	SpawnedCount = Members.Num();
	if (SpawnedCount <= 0)
	{
		FinishEvent(ELDHordeMigrationResult::SpawnFailed);
		return;
	}
	SetPhase(ELDHordeMigrationPhase::Migrating);
	GetWorldTimerManager().SetTimer(EventStepTimer, this,
		&ALDHordeMigrationManager::EventStep,
		EventStepSeconds, /*bLoop=*/true);
	// 入图即给第一拍吸引（不等 EventStep 首拍，尸群立刻动身）
	EventStep();
}

void ALDHordeMigrationManager::EventStep()
{
	if (Phase != ELDHordeMigrationPhase::Migrating)
	{
		return;
	}
	EnsurePlayerBinding();
	MigratingElapsedSeconds += EventStepSeconds;
	const double Now = GetWorld() ? GetWorld()->GetTimeSeconds() : 0.0;
	const bool bProvoked = Now < ProvokedUntilTime;
	APawn* PlayerPawn = UGameplayStatics::GetPlayerPawn(this, 0);
	const FVector PlayerLocation = PlayerPawn
		? PlayerPawn->GetActorLocation() : CampCenter;
	ALDSpawnDirector* Director = ResolveSpawnDirector();

	int32 ResolvedCount = 0;
	for (FMember& Member : Members)
	{
		if (Member.bResolved)
		{
			++ResolvedCount;
			continue;
		}
		AActor* Actor = Member.Actor.Get();
		if (!Actor)
		{
			// 弱指针失效：已被回收/Destroy（保护期续期下正常
			// 不该发生），按逃出结算不计击杀，防整股奖励误发
			Member.bResolved = true;
			++ResolvedCount;
			continue;
		}
		const FVector Location = Actor->GetActorLocation();
		ULDSurvivalComponent* Survival =
			Actor->FindComponentByClass<ULDSurvivalComponent>();
		if (Survival && !Survival->IsAlive())
		{
			Member.bResolved = true;
			Member.bKilled = true;
			++KilledCount;
			++ResolvedCount;
			// 同伴倒下激怒整股（枪声/打斗动静）：剩余成员朝
			// 玩家靠拢，不继续埋头穿行挨个被点名
			ProvokedUntilTime = Now + FMath::Max(ProvokeSeconds, 0.f);
			continue;
		}
		// 掉血 = 被开火/陷阱打伤：激怒整股（见类注释）。无
		// 生存组件的成员不参与掉血判定（刷怪口径下感染者
		// 必有生存组件，此为兜底）
		if (Survival)
		{
			if (Member.LastHealth >= 0.f
				&& Survival->Health < Member.LastHealth - 0.5f)
			{
				ProvokedUntilTime = Now + FMath::Max(ProvokeSeconds, 0.f);
			}
			Member.LastHealth = Survival->Health;
		}

		ALDInfectedAIController* AI = nullptr;
		if (APawn* Pawn = Cast<APawn>(Actor))
		{
			AI = Cast<ALDInfectedAIController>(Pawn->GetController());
		}
		const bool bPatrolling = !AI
			|| AI->State == ELDInfectedState::Patrol;
		if (!bPatrolling)
		{
			// 追击/攻击中：AI 自行索敌，本类不干预；卡住计时
			// 清零（战斗停滞不算卡地形）
			Member.StuckSeconds = 0.f;
			Member.StuckAnchor = Location;
			continue;
		}

		// 途经点推进：到达当前点（12m 内）进下一点；到达出口
		// 点 = 穿过消散，回收进池腾名额（不惩罚）
		const int32 LastIndex = RoutePoints.Num() - 1;
		Member.WaypointIndex = FMath::Clamp(Member.WaypointIndex, 1,
			FMath::Max(LastIndex, 1));
		FVector Waypoint = RoutePoints.IsValidIndex(Member.WaypointIndex)
			? RoutePoints[Member.WaypointIndex]
				+ LateralDir * Member.LateralOffset
			: ExitLocation;
		if (FVector::Dist2D(Location, Waypoint) <= 1200.f)
		{
			if (Member.WaypointIndex >= LastIndex)
			{
				Member.bResolved = true;
				++ResolvedCount;
				if (Director)
				{
					Director->RecycleEventInfected(Actor);
				}
				continue;
			}
			++Member.WaypointIndex;
			Member.bStuckWarned = false; // 推进成功，卡住警告重置
			Waypoint = RoutePoints[Member.WaypointIndex]
				+ LateralDir * Member.LateralOffset;
		}

		// 卡住兜底：玩家 40m 外、巡逻态 25s 几乎没挪动先重
		// 吸引下一点，再卡住按掉队消散回收（防占名额泄漏）。
		// 玩家近身时不判卡住（可能在绕障碍接近玩家）
		if (FVector::Dist2D(Location, PlayerLocation) > 4000.f)
		{
			if (FVector::Dist2D(Location, Member.StuckAnchor) > 200.f)
			{
				if (FVector::Dist2D(Location, Member.StuckAnchor) > 1000.f)
				{
					Member.bStuckWarned = false;
				}
				Member.StuckAnchor = Location;
				Member.StuckSeconds = 0.f;
			}
			else
			{
				Member.StuckSeconds += EventStepSeconds;
				if (Member.StuckSeconds >= 25.f)
				{
					if (!Member.bStuckWarned)
					{
						Member.bStuckWarned = true;
						Member.StuckSeconds = 0.f;
						Member.StuckAnchor = Location;
						Member.WaypointIndex = FMath::Min(
							Member.WaypointIndex + 1,
							FMath::Max(LastIndex, 1));
						Waypoint = RoutePoints[Member.WaypointIndex]
							+ LateralDir * Member.LateralOffset;
					}
					else
					{
						Member.bResolved = true;
						++ResolvedCount;
						if (Director)
						{
							Director->RecycleEventInfected(Actor);
						}
						continue;
					}
				}
			}
		}

		// 巡逻吸引续期：被激怒且玩家在靠拢半径内朝玩家位置，
		// 否则朝当前途经点。进既有昼间视距后 AI 自行转追击
		if (AI)
		{
			const bool bChasePlayer = bProvoked
				&& FVector::Dist2D(Location, PlayerLocation)
					<= FMath::Max(ProvokeAttractRadius, 0.f);
			AI->AttractToLocation(
				bChasePlayer ? PlayerLocation : Waypoint, 3.f);
		}
	}

	// 保护期续期（每 30 拍）：防长时战斗/绕路时保护期先到、
	// 成员被距离回收进池复用导致结算失效
	if (++StepsSinceProtectionRenew >= 30)
	{
		StepsSinceProtectionRenew = 0;
		if (Director)
		{
			for (const FMember& Member : Members)
			{
				if (!Member.bResolved)
				{
					if (AActor* Actor = Member.Actor.Get())
					{
						Director->RenewEventProtection(Actor, 180.f);
					}
				}
			}
		}
	}

	if (SpawnedCount > 0 && KilledCount >= SpawnedCount)
	{
		FinishEvent(ELDHordeMigrationResult::Cleared);
		return;
	}
	if (SpawnedCount > 0 && ResolvedCount >= SpawnedCount)
	{
		FinishEvent(ELDHordeMigrationResult::Passed);
		return;
	}
	if (MigratingElapsedSeconds >= FMath::Max(MaxMigrationSeconds, 60.f))
	{
		// 超时收尾：远处成员回收腾名额，近身成员（玩家正在
		// 打）不凭空消失，留作环境压力、保护期停续后导演按
		// 距离/尸体口径回收，不泄漏池名额
		if (Director)
		{
			for (FMember& Member : Members)
			{
				if (Member.bResolved)
				{
					continue;
				}
				if (AActor* Actor = Member.Actor.Get())
				{
					if (FVector::Dist2D(Actor->GetActorLocation(),
							PlayerLocation) > 6000.f)
					{
						Director->RecycleEventInfected(Actor);
					}
				}
				Member.bResolved = true;
			}
		}
		FinishEvent(ELDHordeMigrationResult::TimedOut);
	}
}

void ALDHordeMigrationManager::FinishEvent(ELDHordeMigrationResult Result)
{
	GetWorldTimerManager().ClearTimer(WarningTimer);
	GetWorldTimerManager().ClearTimer(EventStepTimer);
	SetPhase(ELDHordeMigrationPhase::Idle); // 地图标记随阶段撤下

	// 累计计数器（随剧情计数器落盘，成就/统计事件源）
	if (APawn* Pawn = UGameplayStatics::GetPlayerPawn(this, 0))
	{
		if (ULDStoryComponent* Story =
				Pawn->FindComponentByClass<ULDStoryComponent>())
		{
			if (Result == ELDHordeMigrationResult::Cleared)
			{
				Story->AddCounter(HordeClearedTotalCounter, 1);
			}
			else if (Result == ELDHordeMigrationResult::Passed)
			{
				Story->AddCounter(HordePassedTotalCounter, 1);
			}
		}
	}

	switch (Result)
	{
	case ELDHordeMigrationResult::Cleared:
		BroadcastMessage(NSLOCTEXT("LastDawn", "HordeCleared",
			"尸群已整股清剿，奖励发放中"));
		BroadcastRadioLog(FText::Format(
			NSLOCTEXT("LastDawn", "HordeRadioLogCleared",
				"[无线电] 穿行尸群已被整股清剿（{0}只），旧世币与材料已发放。"),
			FText::AsNumber(SpawnedCount)));
		break;
	case ELDHordeMigrationResult::Passed:
		if (KilledCount > 0)
		{
			BroadcastMessage(FText::Format(
				NSLOCTEXT("LastDawn", "HordePassedPartial",
					"尸群余部已穿过地图消散（击杀{0}/{1}）"),
				FText::AsNumber(KilledCount),
				FText::AsNumber(SpawnedCount)));
		}
		else
		{
			BroadcastMessage(NSLOCTEXT("LastDawn", "HordePassed",
				"尸群已穿过地图消散，未与你交锋"));
		}
		BroadcastRadioLog(FText::Format(
			NSLOCTEXT("LastDawn", "HordeRadioLogPassed",
				"[无线电] 尸群已穿过地图（击杀{0}/{1}），周边暂时安静。"),
			FText::AsNumber(KilledCount), FText::AsNumber(SpawnedCount)));
		break;
	case ELDHordeMigrationResult::TimedOut:
		BroadcastMessage(NSLOCTEXT("LastDawn", "HordeTimedOut",
			"尸群已散入荒野，迁徙结束"));
		BroadcastRadioLog(NSLOCTEXT("LastDawn", "HordeRadioLogTimedOut",
			"[无线电] 穿行尸群已散入荒野，不再成股。"));
		break;
	case ELDHordeMigrationResult::SpawnFailed:
		BroadcastMessage(NSLOCTEXT("LastDawn", "HordeSpawnFailed",
			"尸群在地图外散开了"));
		BroadcastRadioLog(NSLOCTEXT("LastDawn", "HordeRadioLogSpawnFailed",
			"[无线电] 预警的尸群未进入地图，已在外围散开。"));
		break;
	}
	OnMigrationFinished.Broadcast(this, Result, SpawnedCount, KilledCount);
	Members.Reset();
	ProvokedUntilTime = -1.0;

	if (Result != ELDHordeMigrationResult::Cleared)
	{
		return;
	}
	// 待发奖励生成（自定义表优先；同 Id 合并防重复行，与
	// 上一股未领完的待发合并，不覆盖不吞）
	const TArray<FLDItemAmount> Table = RewardTable.IsEmpty()
		? DefaultRewardTableForCount(SpawnedCount) : RewardTable;
	for (const FLDItemAmount& Row : Table)
	{
		if (Row.ItemId == NAME_None || Row.Count <= 0)
		{
			continue;
		}
		bool bMerged = false;
		for (FLDItemAmount& Pending : PendingReward)
		{
			if (Pending.ItemId == Row.ItemId)
			{
				Pending.Count += Row.Count;
				bMerged = true;
				break;
			}
		}
		if (!bMerged)
		{
			PendingReward.Add(Row);
		}
	}
	if (PendingReward.IsEmpty())
	{
		return;
	}
	EnsurePlayerBinding();
	if (OnRewardRequested.IsBound())
	{
		OnRewardRequested.Broadcast(this,
			UGameplayStatics::GetPlayerPawn(this, 0), /*bIsRetry=*/false);
	}
	else
	{
		UE_LOG(LogLDHordeMigration, Warning,
			TEXT("尸潮清剿奖励无监听方（OnRewardRequested 未绑定）：%d 项物资留在待发清单，接线后静默重试补发"),
			PendingReward.Num());
	}
	// 满包剩余静默重试（领完由 ConsumeReward 停表）
	if (!PendingReward.IsEmpty())
	{
		GetWorldTimerManager().SetTimer(RewardRetryTimer, this,
			&ALDHordeMigrationManager::HandleRewardRetry,
			FMath::Max(RewardRetrySeconds, 5.f), /*bLoop=*/true);
	}
}

void ALDHordeMigrationManager::HandleRewardRetry()
{
	if (PendingReward.IsEmpty())
	{
		GetWorldTimerManager().ClearTimer(RewardRetryTimer);
		return;
	}
	EnsurePlayerBinding();
	if (OnRewardRequested.IsBound())
	{
		OnRewardRequested.Broadcast(this,
			UGameplayStatics::GetPlayerPawn(this, 0), /*bIsRetry=*/true);
	}
	if (PendingReward.IsEmpty())
	{
		GetWorldTimerManager().ClearTimer(RewardRetryTimer);
	}
}

int32 ALDHordeMigrationManager::ConsumeReward(FName ItemId, int32 Count)
{
	if (Count <= 0)
	{
		return 0;
	}
	for (int32 i = 0; i < PendingReward.Num(); ++i)
	{
		if (PendingReward[i].ItemId != ItemId)
		{
			continue;
		}
		const int32 Taken = FMath::Min(Count, PendingReward[i].Count);
		PendingReward[i].Count -= Taken;
		if (PendingReward[i].Count <= 0)
		{
			PendingReward.RemoveAt(i);
		}
		if (PendingReward.IsEmpty())
		{
			GetWorldTimerManager().ClearTimer(RewardRetryTimer);
		}
		return Taken;
	}
	return 0;
}

int32 ALDHordeMigrationManager::GetAliveCount() const
{
	int32 Count = 0;
	for (const FMember& Member : Members)
	{
		if (!Member.bResolved && Member.Actor.IsValid())
		{
			++Count;
		}
	}
	return Count;
}

void ALDHordeMigrationManager::PickRoute()
{
	// 随机行进方向 + 营地偏置直线，与可玩区方形边界求交取
	// 入口/出口（真·一侧穿到另一侧）；穿行长度不足 100m 的
	// 角部短线重掷（至多 8 次，兜底用最后一次结果）
	const float HalfExtent = FMath::Max(MapHalfExtent, 1000.f);
	const float ClearMin = FMath::Max(RouteCampClearanceMin, 0.f);
	const float ClearMax = FMath::Max(RouteCampClearanceMax, ClearMin);
	FVector BestEntry = CampCenter;
	FVector BestExit = CampCenter;
	float BestLength = -1.f;
	for (int32 Attempt = 0; Attempt < 8; ++Attempt)
	{
		const float Angle = FMath::FRandRange(0.f, 2.f * PI);
		const FVector Dir(FMath::Cos(Angle), FMath::Sin(Angle), 0.f);
		const FVector Lateral(-Dir.Y, Dir.X, 0.f);
		const float Offset = FMath::FRandRange(ClearMin, ClearMax)
			* (FMath::FRand() < 0.5f ? -1.f : 1.f);
		const FVector Mid = CampCenter + Lateral * Offset;
		// P(t) = Mid + Dir*t 与方形 [CampCenter +- HalfExtent]
		// 求交：逐轴算 t 区间取交集
		float TMin = -FMath::Max(RouteHalfLength, 1000.f);
		float TMax = FMath::Max(RouteHalfLength, 1000.f);
		bool bValid = true;
		for (int32 Axis = 0; Axis < 2; ++Axis)
		{
			const float Origin = Axis == 0 ? Mid.X : Mid.Y;
			const float Delta = Axis == 0 ? Dir.X : Dir.Y;
			const float Center = Axis == 0 ? CampCenter.X : CampCenter.Y;
			if (FMath::Abs(Delta) < KINDA_SMALL_NUMBER)
			{
				if (FMath::Abs(Origin - Center) > HalfExtent)
				{
					bValid = false;
				}
				continue;
			}
			float T0 = (Center - HalfExtent - Origin) / Delta;
			float T1 = (Center + HalfExtent - Origin) / Delta;
			if (T0 > T1)
			{
				Swap(T0, T1);
			}
			TMin = FMath::Max(TMin, T0);
			TMax = FMath::Min(TMax, T1);
		}
		if (!bValid || TMax <= TMin)
		{
			continue;
		}
		const float Length = TMax - TMin;
		if (Length > BestLength)
		{
			BestLength = Length;
			BestEntry = Mid + Dir * TMin;
			BestExit = Mid + Dir * TMax;
			Heading = Dir;
			LateralDir = Lateral;
		}
		if (Length >= 10000.f) // 100m 以上够穿行，不再重掷
		{
			break;
		}
	}
	EntryLocation = GroundPoint(BestEntry);
	ExitLocation = GroundPoint(BestExit);
	// 途经点：入口/出口四等分（中间 2 点），逐点贴地
	RoutePoints.Reset();
	for (int32 i = 0; i <= 3; ++i)
	{
		const FVector Point = FMath::Lerp(BestEntry, BestExit,
			static_cast<float>(i) / 3.f);
		RoutePoints.Add(i == 0 ? EntryLocation
			: (i == 3 ? ExitLocation : GroundPoint(Point)));
	}
}

FVector ALDHordeMigrationManager::GroundPoint(const FVector& XY) const
{
	UWorld* World = GetWorld();
	if (!World)
	{
		return FVector(XY.X, XY.Y, CampCenter.Z);
	}
	const FVector TraceStart(XY.X, XY.Y, CampCenter.Z + 6000.f);
	const FVector TraceEnd(XY.X, XY.Y, CampCenter.Z - 6000.f);
	FHitResult Hit;
	FCollisionQueryParams Params;
	Params.AddIgnoredActor(this);
	if (World->LineTraceSingleByChannel(Hit, TraceStart, TraceEnd,
			ECC_Visibility, Params)
		&& Hit.ImpactNormal.Z >= 0.55f
		&& FMath::Abs(Hit.Location.Z - CampCenter.Z) <= 1500.f)
	{
		return Hit.Location;
	}
	return FVector(XY.X, XY.Y, CampCenter.Z);
}

int32 ALDHordeMigrationManager::PlannedHordeCount(int32 DayCount) const
{
	// 按同屏上限封顶（见类注释）：无导演按均衡档白天上限 12
	// 估算预警文案，实际刷怪仍以导演名额为准
	int32 Cap = 12;
	if (ALDSpawnDirector* Director =
			const_cast<ALDHordeMigrationManager*>(this)
				->ResolveSpawnDirector())
	{
		Cap = FMath::Max(Director->GetCurrentCap(), 4);
	}
	const int32 DayBonus = FMath::Clamp(
		FMath::Max(DayCount - 1, 0) / 7, 0, 2);
	const int32 Desired = FMath::RoundToInt(
		static_cast<float>(Cap) * 2.f / 3.f) + DayBonus;
	return FMath::Clamp(Desired, 4, FMath::Max(Cap - 2, 4));
}

int32 ALDHordeMigrationManager::ReadLastMigrationDay()
{
	APawn* Pawn = UGameplayStatics::GetPlayerPawn(this, 0);
	if (ULDStoryComponent* Story = Pawn
			? Pawn->FindComponentByClass<ULDStoryComponent>() : nullptr)
	{
		// 计数器为准（读档回退到旧档时锚点随档走，不被本
		// 会话内存锚点的未来天数误挡；触发时计数器即时写入，
		// 同会话防重复不依赖内存值）
		return Story->GetCounter(HordeLastDayCounter);
	}
	return LastMigrationDayMemory;
}

void ALDHordeMigrationManager::WriteLastMigrationDay(int32 DayCount)
{
	APawn* Pawn = UGameplayStatics::GetPlayerPawn(this, 0);
	ULDStoryComponent* Story = Pawn
		? Pawn->FindComponentByClass<ULDStoryComponent>() : nullptr;
	if (Story)
	{
		Story->SetCounter(HordeLastDayCounter, DayCount);
	}
	else if (!bStoryMissingWarned)
	{
		bStoryMissingWarned = true;
		UE_LOG(LogLDHordeMigration, Warning,
			TEXT("玩家身上找不到 ULDStoryComponent，尸潮当日锚点只靠内存守卫（读档防刷失效）"));
	}
}

void ALDHordeMigrationManager::EnsurePlayerBinding()
{
	ALDPlayerCharacter* Player = Cast<ALDPlayerCharacter>(
		UGameplayStatics::GetPlayerCharacter(this, 0));
	if (!Player || BoundPlayer.Get() == Player)
	{
		return;
	}
	Player->BindHordeMigrationDelegates(this);
	BoundPlayer = Player;
}

void ALDHordeMigrationManager::SetPhase(ELDHordeMigrationPhase NewPhase)
{
	if (Phase == NewPhase)
	{
		return;
	}
	Phase = NewPhase;
	OnPhaseChanged.Broadcast(this, Phase);
}

void ALDHordeMigrationManager::BroadcastMessage(const FText& Message)
{
	if (OnHordeMessage.IsBound())
	{
		OnHordeMessage.Broadcast(this, Message);
	}
	else
	{
		UE_LOG(LogLDHordeMigration, Log, TEXT("[尸潮迁徙] %s"),
			*Message.ToString());
	}
}

void ALDHordeMigrationManager::BroadcastRadioLog(const FText& LogLine)
{
	if (OnRadioLogEntry.IsBound())
	{
		OnRadioLogEntry.Broadcast(this, LogLine);
	}
	else
	{
		UE_LOG(LogLDHordeMigration, Log, TEXT("%s"), *LogLine.ToString());
	}
}

ALDDayNightCycle* ALDHordeMigrationManager::ResolveDayNight()
{
	if (ALDDayNightCycle* Cached = DayNight.Get())
	{
		return Cached;
	}
	if (UWorld* World = GetWorld())
	{
		for (TActorIterator<ALDDayNightCycle> It(World); It; ++It)
		{
			DayNight = *It;
			return *It;
		}
	}
	return nullptr;
}

ALDBloodMoonManager* ALDHordeMigrationManager::ResolveBloodMoon()
{
	if (ALDBloodMoonManager* Cached = BloodMoon.Get())
	{
		return Cached;
	}
	if (UWorld* World = GetWorld())
	{
		for (TActorIterator<ALDBloodMoonManager> It(World); It; ++It)
		{
			BloodMoon = *It;
			return *It;
		}
	}
	return nullptr;
}

ALDSpawnDirector* ALDHordeMigrationManager::ResolveSpawnDirector()
{
	if (ALDSpawnDirector* Cached = SpawnDirector.Get())
	{
		return Cached;
	}
	if (UWorld* World = GetWorld())
	{
		for (TActorIterator<ALDSpawnDirector> It(World); It; ++It)
		{
			SpawnDirector = *It;
			return *It;
		}
	}
	return nullptr;
}

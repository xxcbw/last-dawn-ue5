#include "Combat/LDNightRaidManager.h"
#include "Combat/LDCombatData.h"
#include "Combat/LDInfectedSpeciesComponent.h"
#include "Combat/LDDamageReceiverComponent.h"
#include "LDBuildPiece.h" // 战报建筑快照（入夜/结算各扫一次）
#include "LDInfectedCharacter.h"
#include "LDInfectedAIController.h"
#include "LDSurvivalComponent.h"
#include "LDObjectPool.h"
#include "NavigationSystem.h"
#include "Kismet/GameplayStatics.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "World/LDBloodMoonManager.h"

ALDNightRaidManager::ALDNightRaidManager()
{
	PrimaryActorTick.bCanEverTick = true;
	PrimaryActorTick.TickInterval = 0.5f; // 降频：只管队列/计数，不逐帧
}

void ALDNightRaidManager::PrewarmPool(int32 Count)
{
	if (!ObjectPool || !InfectedClass) return;
	// 白天预热：先 Spawn 一批立刻回池，夜里 Acquire 全是复用，零 Spawn 尖峰
	TArray<AActor*> Warmed;
	for (int32 i = 0; i < Count; ++i)
	{
		if (AActor* Actor = ObjectPool->Acquire(InfectedClass, FTransform(FVector(0.f, 0.f, -5000.f))))
		{
			Warmed.Add(Actor);
		}
	}
	for (AActor* Actor : Warmed)
	{
		ObjectPool->Release(Actor);
	}
}

void ALDNightRaidManager::StartRaid(int32 DayCount)
{
	if (bRaidActive) return;
	CurrentDay = FMath::Max(DayCount, 1);
	BuildWavesForDay(CurrentDay);
	bRaidActive = true;
	ResetReportCollectors(); // 战报采集器入夜重置（血月标注/建筑快照/血量基线）
	CurrentWaveIndex = -1;
	NextWaveTime = GetWorld()->GetTimeSeconds() + 3.f; // 入夜 3 秒后第一波（给预警表现留时间）
}

void ALDNightRaidManager::EndRaid()
{
	if (!bRaidActive) return;
	bRaidActive = false;
	// 战报先于退潮回池结算（RemainingAlive/建筑现状要现读）；
	// 只统计不发奖，存活奖仍走昼夜->任务组件既有线（见头文件）
	SettleReport(ELDNightRaidOutcome::DawnEnd);
	SpawnQueue.Empty();
	// 天亮退潮：存活感染者直接回池（逃散动画后续表现线接，先保证不残留刷怪）
	for (AActor* Actor : AliveInfected)
	{
		ReleaseCorpse(Actor);
	}
	AliveInfected.Empty();
	CorpseDeathTimes.Empty();
	AliveCount = 0;
	OnRaidEnded.Broadcast();
}

void ALDNightRaidManager::BuildWavesForDay(int32 DayCount)
{
	if (WaveTable.Num() > 0)
	{
		ActiveWaves = WaveTable; // 手工波次表优先（关卡设计）
		return;
	}
	// 自动生成：预算随天数成长，波数 2~MaxWaves，后波预算更高
	ActiveWaves.Empty();
	const int32 TotalBudget = BaseBudget + BudgetPerDay * (DayCount - 1);
	const int32 WaveCount = FMath::Clamp(1 + DayCount / 2, 2, MaxWaves);
	for (int32 i = 0; i < WaveCount; ++i)
	{
		FLDWaveDefinition Wave;
		// 前轻后重：权重 1,2,3… 分配总预算
		const float WeightSum = WaveCount * (WaveCount + 1) * 0.5f;
		Wave.Budget = FMath::Max(FMath::RoundToInt(TotalBudget * (i + 1) / WeightSum), 3);
		Wave.DelayBeforeWave = (i == 0) ? 3.f : 10.f;
		// 每 7 天最后一波带 Boss（BossClass 未配则自动跳过）
		Wave.bSpawnBoss = (i == WaveCount - 1) && (DayCount % 7 == 0);
		ActiveWaves.Add(Wave);
	}
}

void ALDNightRaidManager::Tick(float DeltaSeconds)
{
	Super::Tick(DeltaSeconds);
	if (!bRaidActive) return;
	const float Now = GetWorld()->GetTimeSeconds();

	CheckAliveAndCorpses();
	SamplePlayerHealth(); // 战报受伤约计：搭现有 0.5s 节拍，不新增 Tick

	// 刷怪队列：错峰 + 同屏上限（超上限排队等空位，保帧率优先于刷怪速度）
	if (SpawnQueue.Num() > 0 && AliveCount < MaxAlive && Now >= NextSpawnTime)
	{
		NextSpawnTime = Now + SpawnInterval;
		SpawnOne(SpawnQueue[0]);
		SpawnQueue.RemoveAt(0);
	}

	// 波次推进：本波刷完且清完 -> 下一波；全部清完 -> 夜袭胜利
	if (SpawnQueue.Num() == 0 && AliveCount == 0 && Now >= NextWaveTime)
	{
		if (CurrentWaveIndex + 1 < ActiveWaves.Num())
		{
			StartNextWave();
		}
		else if (CurrentWaveIndex >= 0)
		{
			bRaidActive = false;
			// 战报先广播、清剿委托后广播（一夜一次，守卫在 SettleReport）；
			// 本类仍不发奖，奖励由游戏模式/任务线监听既有委托
			SettleReport(ELDNightRaidOutcome::ClearedAllWaves);
			OnRaidCleared.Broadcast();
		}
	}
}

void ALDNightRaidManager::StartNextWave()
{
	++CurrentWaveIndex;
	const FLDWaveDefinition& Wave = ActiveWaves[CurrentWaveIndex];
	FillSpawnQueue(Wave);
	bBossSpawnedThisWave = false;
	if (Wave.bSpawnBoss && BossClass)
	{
		SpawnBoss();
		bBossSpawnedThisWave = true;
	}
	OnWaveStarted.Broadcast(CurrentWaveIndex, ActiveWaves.Num());
}

void ALDNightRaidManager::FillSpawnQueue(const FLDWaveDefinition& Wave)
{
	int32 Remaining = Wave.Budget;
	// 预算制选怪：反复按权重抽一种买得起的，直到预算花完或无怪可买
	while (Remaining > 0)
	{
		ULDInfectedData* Picked = PickSpecies(Remaining, Wave);
		if (!Picked) break;
		SpawnQueue.Add(Picked);
		Remaining -= FMath::Max(Picked->SpawnBudgetCost, 1);
	}
}

ULDInfectedData* ALDNightRaidManager::PickSpecies(int32 RemainingBudget, const FLDWaveDefinition& Wave) const
{
	float TotalWeight = 0.f;
	for (ULDInfectedData* Data : SpeciesData)
	{
		if (!Data) continue;
		if (Data->MinRaidDay > CurrentDay) continue;              // 未解锁种类
		if (Data->SpawnBudgetCost > RemainingBudget) continue;    // 买不起
		if (Wave.AllowedSpecies.Num() > 0 && !Wave.AllowedSpecies.Contains(Data->Species)) continue;
		TotalWeight += FMath::Max(Data->SpawnWeight, 0.f);
	}
	if (TotalWeight <= 0.f) return nullptr;

	float Roll = FMath::FRand() * TotalWeight;
	for (ULDInfectedData* Data : SpeciesData)
	{
		if (!Data || Data->MinRaidDay > CurrentDay || Data->SpawnBudgetCost > RemainingBudget) continue;
		if (Wave.AllowedSpecies.Num() > 0 && !Wave.AllowedSpecies.Contains(Data->Species)) continue;
		Roll -= FMath::Max(Data->SpawnWeight, 0.f);
		if (Roll <= 0.f) return Data;
	}
	return nullptr;
}

FVector ALDNightRaidManager::PickSpawnLocation() const
{
	ACharacter* Player = UGameplayStatics::GetPlayerCharacter(this, 0);
	const FVector Center = Player ? Player->GetActorLocation() : GetActorLocation();
	const float Angle = FMath::FRand() * 2.f * PI;
	const float Radius = FMath::RandRange(SpawnRingMinRadius, SpawnRingMaxRadius);
	FVector Candidate = Center + FVector(FMath::Cos(Angle) * Radius, FMath::Sin(Angle) * Radius, 100.f);
	// 投影到导航网格，保证刷在可走地面（刷进墙里/水里是夜袭大忌）
	if (UNavigationSystemV1* Nav = FNavigationSystem::GetCurrent<UNavigationSystemV1>(GetWorld()))
	{
		FNavLocation Projected;
		if (Nav->ProjectPointToNavigation(Candidate, Projected, FVector(600.f, 600.f, 600.f)))
		{
			return Projected.Location + FVector(0.f, 0.f, 50.f);
		}
	}
	return Candidate;
}

void ALDNightRaidManager::SpawnOne(ULDInfectedData* Data)
{
	if (!Data || !InfectedClass) return;
	const FTransform Transform(FRotator::ZeroRotator, PickSpawnLocation());
	AActor* Actor = ObjectPool ? ObjectPool->Acquire(InfectedClass, Transform)
	                           : GetWorld()->SpawnActor<AActor>(InfectedClass, Transform);
	ALDInfectedCharacter* Infected = Cast<ALDInfectedCharacter>(Actor);
	if (!Infected) return;

	// 血月精英选种（集成补接，口径同 LDSpawnDirector）：血月夜
	// 夜袭波次同样出精英；setter 在种类灌入前调，灌入末尾重挂
	// 精英体型/掉落、基准血量含精英倍率。每条命必调（哪怕否），
	// 防池中上一条命精英残留。无管理器/非血月夜恒非精英。
	bool bElite = false;
	if (ALDBloodMoonManager* Manager = ResolveBloodMoonManager())
	{
		bElite = Manager->IsBloodMoonActive()
			&& FMath::FRand() < Manager->GetEliteChance01();
	}
	Infected->SetEliteForNewLife(bElite);

	// 池复用重置：种类组件灌数值+满血+清硬直；AI 夜晚感知打开
	if (ULDInfectedSpeciesComponent* Species = Infected->FindComponentByClass<ULDInfectedSpeciesComponent>())
	{
		Species->ObjectPool = ObjectPool;
		Species->ApplySpecies(Data, true);
	}
	else if (Infected->Survival)
	{
		// 无种类组件兜底：按未缩放基准 × 当前难度倍率重定
		// MaxHealth 并回满（池复用不叠乘，标准档 1.0 恒等，
		// 见 ALDInfectedCharacter::ResetHealthForNewLife）。
		Infected->ResetHealthForNewLife();
	}
	if (ALDInfectedAIController* AI = Cast<ALDInfectedAIController>(Infected->GetController()))
	{
		AI->bIsNight = true;
	}
	AliveInfected.Add(Infected);
	++AliveCount;
	++SpawnedTotalThisRaid; // 战报：实际刷出才计（队列里没刷出的不算）
}

void ALDNightRaidManager::SpawnBoss()
{
	const FTransform Transform(FRotator::ZeroRotator, PickSpawnLocation());
	AActor* Actor = ObjectPool ? ObjectPool->Acquire(BossClass, Transform)
	                           : GetWorld()->SpawnActor<AActor>(BossClass, Transform);
	if (Actor)
	{
		AliveInfected.Add(Actor);
		++AliveCount;
		++SpawnedTotalThisRaid;
		SpawnedBossesThisRaid.Add(TWeakObjectPtr<AActor>(Actor)); // 战报 Boss 击杀判定
		// Boss 数值/阶段重置由 ALDBossCharacter::ResetForRaid 负责（蓝图或游戏模式调用）
	}
}

void ALDNightRaidManager::CheckAliveAndCorpses()
{
	const float Now = GetWorld()->GetTimeSeconds();
	// 先迭代清理失效弱键（尸体被其它路径销毁/GC）：失效键哈希已变，
	// 不能靠 Contains/Remove(Actor) 找到，只能遍历 RemoveCurrent。
	for (auto It = CorpseDeathTimes.CreateIterator(); It; ++It)
	{
		if (!It.Key().IsValid())
		{
			It.RemoveCurrent();
		}
	}
	for (int32 i = AliveInfected.Num() - 1; i >= 0; --i)
	{
		AActor* Actor = AliveInfected[i];
		// IsValid 同时挡 nullptr 与 PendingKill（已被 Destroy 但未 GC 的裸指针）
		if (!IsValid(Actor))
		{
			AliveInfected.RemoveAt(i);
			continue;
		}
		ULDSurvivalComponent* Survival = Actor->FindComponentByClass<ULDSurvivalComponent>();
		const bool bAlive = Survival ? Survival->IsAlive() : true;
		if (bAlive) continue;

		// 刚死：记时间、从存活计数扣除（波次推进不等尸体消失）
		const TWeakObjectPtr<AActor> CorpseKey(Actor);
		if (!CorpseDeathTimes.Contains(CorpseKey))
		{
			CorpseDeathTimes.Add(CorpseKey, Now);
			AliveCount = FMath::Max(AliveCount - 1, 0);
			// 战报击杀：首次检出死亡时记一次（尸体停留期间不重复计）。
			// 含陷阱/建筑等非玩家击杀，口径是「本夜清剿数」；死亡前
			// 已被其它路径 Destroy 的个体在上方 IsValid 分支被移除，
			// 检不出死亡、不计（宁可少计不虚报）。
			++KillCountThisRaid;
			if (const ALDInfectedCharacter* Dead = Cast<ALDInfectedCharacter>(Actor))
			{
				if (Dead->bIsElite) ++EliteKillCountThisRaid;
			}
			if (SpawnedBossesThisRaid.Contains(CorpseKey))
			{
				++BossKillCountThisRaid;
			}
		}
		// 停留够久回池复用。尸体搜刮窗口 45 秒远长于
		// CorpseLingerSeconds（默认 4 秒）：还可搜刮的尸体
		// 推迟回收到窗口结束/搜空（下拍 0.5s 巡检再查），
		// 否则窗口形同虚设；已搜空/掷空/超时的尸体按原
		// 停留回收，池名额占用最小。波次计数死亡时已扣除，
		// 推迟不软锁推进，只占池名额（见 Docs/CorpseLoot.md）。
		// EndRaid 全量回池不变（天亮退潮尸体一并清，属预期）。
		if (Now - CorpseDeathTimes[CorpseKey] >= CorpseLingerSeconds
			&& !(Cast<ALDInfectedCharacter>(Actor)
				&& Cast<ALDInfectedCharacter>(Actor)->IsCorpseLootable()))
		{
			CorpseDeathTimes.Remove(CorpseKey);
			AliveInfected.RemoveAt(i);
			ReleaseCorpse(Actor);
		}
	}
}

void ALDNightRaidManager::ReleaseCorpse(AActor* Corpse)
{
	if (!IsValid(Corpse)) return; // 已 PendingKill 的不回池、不重复 Destroy
	if (ObjectPool)
	{
		ObjectPool->Release(Corpse);
	}
	else
	{
		Corpse->Destroy();
	}
}

// ============================================================================
// 夜袭战报（只统计不发奖；口径与集成说明见 Docs/NightRaidReport.md）
// ============================================================================

ALDBloodMoonManager* ALDNightRaidManager::ResolveBloodMoonManager()
{
	if (!BloodMoon.IsValid())
	{
		const double Now = GetWorld()->GetTimeSeconds();
		if (Now - LastBloodMoonSearchTime >= 5.0)
		{
			LastBloodMoonSearchTime = Now;
			for (TActorIterator<ALDBloodMoonManager> It(GetWorld()); It; ++It)
			{
				BloodMoon = *It;
				break;
			}
		}
	}
	return BloodMoon.Get();
}

void ALDNightRaidManager::ResetReportCollectors()
{
	RaidStartTimeSeconds = GetWorld()->GetTimeSeconds();
	bReportSettledThisRaid = false;
	SpawnedTotalThisRaid = 0;
	KillCountThisRaid = 0;
	EliteKillCountThisRaid = 0;
	BossKillCountThisRaid = 0;
	SpawnedBossesThisRaid.Empty();
	PlayerDamageTakenThisRaid = 0.f;
	PlayerMaxHealthThisRaid = 0.f;
	bHasPlayerHealthSample = false;
	PlayerDeathCountThisRaid = 0;

	// 血月标注：入夜这一刻判定并冻结整夜。血月夜横跨午夜，
	// 结算时（黎明）再读 IsBloodMoonActive 已是 false，故必须
	// 入夜记下；只标注不结算，血月存活奖仍走其 OnBloodMoonSurvived。
	bBloodMoonNightThisRaid = false;
	BloodMoonDayThisRaid = 0;
	if (ALDBloodMoonManager* Manager = ResolveBloodMoonManager())
	{
		BloodMoonDayThisRaid = Manager->GetCurrentBloodMoonDay();
		bBloodMoonNightThisRaid = BloodMoonDayThisRaid > 0;
	}

	// 玩家生存组件：绑死亡事件（AddUniqueDynamic 跨夜只绑一次，
	// 回调内按 bRaidActive 过滤白天死亡）+ 采血量基线
	PlayerSurvivalForReport.Reset();
	if (ACharacter* Player = UGameplayStatics::GetPlayerCharacter(this, 0))
	{
		if (ULDSurvivalComponent* Survival =
			Player->FindComponentByClass<ULDSurvivalComponent>())
		{
			PlayerSurvivalForReport = Survival;
			Survival->OnDeath.AddUniqueDynamic(
				this, &ALDNightRaidManager::HandlePlayerDeathForReport);
		}
	}
	SamplePlayerHealth();

	// 建筑快照：一夜只扫这一次（入夜）+ 结算对比一次，不进 Tick。
	// 跳过隐藏构件：建造 ghost 预览件同为 ALDBuildPiece 且
	// SetActorHiddenInGame(true)，不能算进营地建筑。
	BuildingHealthSnapshot.Empty();
	BuildingHealthAtStartThisRaid = 0.f;
	TArray<AActor*> Pieces;
	UGameplayStatics::GetAllActorsOfClass(
		this, ALDBuildPiece::StaticClass(), Pieces);
	for (AActor* Actor : Pieces)
	{
		const ALDBuildPiece* Piece = Cast<ALDBuildPiece>(Actor);
		if (!Piece || Piece->IsHidden()) continue;
		const float HealthAtStart = FMath::Max(Piece->Health, 0.f);
		BuildingHealthSnapshot.Add(TWeakObjectPtr<AActor>(Actor), HealthAtStart);
		BuildingHealthAtStartThisRaid += HealthAtStart;
	}
}

void ALDNightRaidManager::SamplePlayerHealth()
{
	ULDSurvivalComponent* Survival = PlayerSurvivalForReport.Get();
	if (!Survival)
	{
		// 入夜时玩家未生成/组件缺席：采样时补找一次（搭现有节拍，
		// 找到后缓存；一直找不到则受伤记 0，不虚报）
		if (ACharacter* Player = UGameplayStatics::GetPlayerCharacter(this, 0))
		{
			Survival = Player->FindComponentByClass<ULDSurvivalComponent>();
			if (Survival)
			{
				PlayerSurvivalForReport = Survival;
				Survival->OnDeath.AddUniqueDynamic(
					this, &ALDNightRaidManager::HandlePlayerDeathForReport);
			}
		}
		if (!Survival) return;
	}
	PlayerMaxHealthThisRaid = FMath::Max(PlayerMaxHealthThisRaid, Survival->MaxHealth);
	const float HealthNow = FMath::Max(Survival->Health, 0.f);
	if (bHasPlayerHealthSample && HealthNow < PlayerLastSampledHealth)
	{
		// 只累加落差：回血/重生满血是上升段不抵扣已记受伤；
		// 同一 0.5s 窗口内先掉后回的部分互相抵消，约计略低估
		PlayerDamageTakenThisRaid += PlayerLastSampledHealth - HealthNow;
	}
	PlayerLastSampledHealth = HealthNow;
	bHasPlayerHealthSample = true;
}

void ALDNightRaidManager::HandlePlayerDeathForReport()
{
	// 绑定跨夜保留：只记夜袭进行中的死亡，白天死亡不污染战报
	if (bRaidActive)
	{
		++PlayerDeathCountThisRaid;
	}
}

namespace
{
// 评级字母（不用 UEnum 反射拼字符串：全限定名格式随引擎版本
// 细节变化，switch 写死最稳，HUD 文案与日志共用）
FString GradeToString(ELDNightRaidGrade Grade)
{
	switch (Grade)
	{
	case ELDNightRaidGrade::S: return TEXT("S");
	case ELDNightRaidGrade::A: return TEXT("A");
	case ELDNightRaidGrade::B: return TEXT("B");
	default: return TEXT("C");
	}
}
} // namespace

void ALDNightRaidManager::SettleReport(ELDNightRaidOutcome Outcome)
{
	if (bReportSettledThisRaid) return; // 一夜只结算一次（清剿/退潮互斥兜底）
	bReportSettledThisRaid = true;
	SamplePlayerHealth(); // 结算前最后一采，补上最近 0.5s 的掉血

	FLDNightRaidReport Report;
	Report.DayCount = CurrentDay;
	Report.bBloodMoonNight = bBloodMoonNightThisRaid;
	Report.BloodMoonDay = BloodMoonDayThisRaid;
	Report.Outcome = Outcome;
	Report.DurationSeconds = FMath::Max(
		GetWorld()->GetTimeSeconds() - RaidStartTimeSeconds, 0.f);
	Report.WavesTotal = ActiveWaves.Num();
	Report.WavesCompleted = (Outcome == ELDNightRaidOutcome::ClearedAllWaves)
		? Report.WavesTotal
		: FMath::Clamp(CurrentWaveIndex, 0, Report.WavesTotal);
	Report.SpawnedTotal = SpawnedTotalThisRaid;
	Report.KillCount = KillCountThisRaid;
	Report.EliteKillCount = EliteKillCountThisRaid;
	Report.BossKillCount = BossKillCountThisRaid;
	Report.RemainingAlive = FMath::Max(AliveCount, 0);
	Report.PlayerDamageTaken = PlayerDamageTakenThisRaid;
	Report.PlayerMaxHealth = PlayerMaxHealthThisRaid;
	Report.PlayerDeathCount = PlayerDeathCountThisRaid;
	Report.bPlayerDied = PlayerDeathCountThisRaid > 0;
	Report.BuildingCountAtStart = BuildingHealthSnapshot.Num();
	Report.BuildingHealthAtStart = BuildingHealthAtStartThisRaid;

	// 建筑对比：弱键失效 = 构件已被销毁（倒塌）；血量 <=0 未销毁
	// 同样按倒塌计。夜里新建构件不在快照内，不统计（见头文件）。
	for (const TPair<TWeakObjectPtr<AActor>, float>& Pair : BuildingHealthSnapshot)
	{
		const float HealthAtStart = Pair.Value;
		const ALDBuildPiece* Piece = Cast<ALDBuildPiece>(Pair.Key.Get());
		if (!Piece || Piece->Health <= 0.f)
		{
			++Report.BuildingsCollapsed;
			++Report.BuildingsDamaged;
			Report.BuildingDamageTaken += HealthAtStart;
		}
		else if (Piece->Health < HealthAtStart)
		{
			++Report.BuildingsDamaged;
			Report.BuildingDamageTaken += HealthAtStart - Piece->Health;
		}
	}

	// 评级打分（口径见 Docs/NightRaidReport.md）：
	// 波次进度 40 + 击杀占比 30 + 玩家状态 20 + 建筑完好 10
	const float WaveScore = (Report.WavesTotal > 0)
		? 40.f * static_cast<float>(Report.WavesCompleted)
			/ static_cast<float>(Report.WavesTotal)
		: 40.f;
	const float KillScore = (Report.SpawnedTotal > 0)
		? 30.f * FMath::Clamp(static_cast<float>(Report.KillCount)
			/ static_cast<float>(Report.SpawnedTotal), 0.f, 1.f)
		: 30.f; // 整夜没刷出怪（配置异常）不因无怪可杀扣分
	const float PlayerScore = (Report.PlayerMaxHealth > 0.f)
		? 20.f * (1.f - FMath::Clamp(
			Report.PlayerDamageTaken / Report.PlayerMaxHealth, 0.f, 1.f))
		: 20.f; // 没采到玩家不扣分（不虚报受伤也不冤枉评级）
	const float BuildingScore = (Report.BuildingHealthAtStart > 0.f)
		? 10.f * (1.f - FMath::Clamp(
			Report.BuildingDamageTaken / Report.BuildingHealthAtStart, 0.f, 1.f))
		: 10.f; // 无建筑不扣分
	float Score = WaveScore + KillScore + PlayerScore + BuildingScore;
	if (Report.bPlayerDied)
	{
		// 死过封顶 C：分数同步钳到 54，文案分数与评级不自相矛盾。
		// 存活奖励发不发仍由既有两条线各自判定，本处只压评级。
		Score = FMath::Min(Score, 54.f);
	}
	Report.Score = FMath::RoundToInt(FMath::Clamp(Score, 0.f, 100.f));
	Report.Grade = (Score >= 90.f) ? ELDNightRaidGrade::S
		: (Score >= 75.f) ? ELDNightRaidGrade::A
		: (Score >= 55.f) ? ELDNightRaidGrade::B
		: ELDNightRaidGrade::C;

	LastReport = Report;
	bHasLastReport = true;
	UE_LOG(LogTemp, Log,
		TEXT("[LastDawn][NightRaid] 战报：第%d夜%s 击杀%d（精英%d/Boss%d）波次%d/%d 受伤%.0f 建筑受损%d倒塌%d 评级%s（%d分）"),
		Report.DayCount,
		Report.bBloodMoonNight ? TEXT("（血月）") : TEXT(""),
		Report.KillCount, Report.EliteKillCount, Report.BossKillCount,
		Report.WavesCompleted, Report.WavesTotal,
		Report.PlayerDamageTaken,
		Report.BuildingsDamaged, Report.BuildingsCollapsed,
		*GradeToString(Report.Grade), Report.Score);
	OnReportReady.Broadcast(Report);
}

FText ALDNightRaidManager::FormatReportText(const FLDNightRaidReport& Report)
{
	// 时长 mm:ss（整夜约 550s 量级，清剿提前结束更短）
	const int32 TotalSeconds = FMath::Max(FMath::RoundToInt(Report.DurationSeconds), 0);
	const FString DurationText = FString::Printf(
		TEXT("%d:%02d"), TotalSeconds / 60, TotalSeconds % 60);
	const FString GradeText = GradeToString(Report.Grade);

	TArray<FString> Lines;
	// 标题：血月夜单独标注（与普通夜袭分开），普通夜不提血月
	if (Report.bBloodMoonNight)
	{
		Lines.Add(FString::Printf(TEXT("血月战报 · 第 %d 夜"), Report.DayCount));
	}
	else
	{
		Lines.Add(FString::Printf(TEXT("夜袭战报 · 第 %d 夜"), Report.DayCount));
	}
	Lines.Add(FString::Printf(TEXT("评级 %s（%d 分）· %s"),
		*GradeText, Report.Score,
		Report.Outcome == ELDNightRaidOutcome::ClearedAllWaves
			? TEXT("清剿全部波次") : TEXT("夜袭结束")));
	Lines.Add(FString::Printf(TEXT("击杀 %d / 刷出 %d（精英 %d · Boss %d）"),
		Report.KillCount, Report.SpawnedTotal,
		Report.EliteKillCount, Report.BossKillCount));
	Lines.Add(FString::Printf(TEXT("波次 %d / %d · 持续 %s"),
		Report.WavesCompleted, Report.WavesTotal, *DurationText));
	if (Report.bPlayerDied)
	{
		Lines.Add(FString::Printf(TEXT("玩家受伤 %.0f · 阵亡 %d 次"),
			Report.PlayerDamageTaken, Report.PlayerDeathCount));
	}
	else
	{
		Lines.Add(FString::Printf(TEXT("玩家受伤 %.0f"),
			Report.PlayerDamageTaken));
	}
	if (Report.BuildingCountAtStart > 0)
	{
		Lines.Add(FString::Printf(TEXT("建筑受损 %d 件 · 倒塌 %d 件"),
			Report.BuildingsDamaged, Report.BuildingsCollapsed));
	}
	if (Report.RemainingAlive > 0)
	{
		Lines.Add(FString::Printf(TEXT("天亮时仍有 %d 只感染者退散"),
			Report.RemainingAlive));
	}
	return FText::FromString(FString::Join(Lines, TEXT("\n")));
}

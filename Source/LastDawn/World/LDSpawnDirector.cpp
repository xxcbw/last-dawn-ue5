#include "World/LDSpawnDirector.h"
#include "Engine/World.h"
#include "LDInfectedCharacter.h"
#include "LDInfectedAIController.h"
#include "LDSurvivalComponent.h"
#include "LDObjectPool.h"
#include "LDDayNightCycle.h"
#include "World/LDZoneStronghold.h"
#include "World/LDBloodMoonManager.h"
#include "World/LDGenerator.h"
#include "Combat/LDDamageReceiverComponent.h"
#include "Combat/LDLootDrop.h"
#include "EngineUtils.h"
#include "GameFramework/PlayerController.h"
#include "Kismet/GameplayStatics.h"
#include "LDPlayerCharacter.h"
#include "Systems/LDCodexComponent.h"
#include "Systems/LDSeasonComponent.h" // 四季刷怪倍率（动物上限/感染者补员节奏）
#include "TimerManager.h"
#include "LDQualitySettings.h" // 刷怪上限跟随当前画质档/热降级

ALDSpawnDirector::ALDSpawnDirector()
{
	PrimaryActorTick.bCanEverTick = false; // 手机架构：定时器分级，不开 Tick
	InfectedClass = ALDInfectedCharacter::StaticClass();
	// 野生动物/掉落物默认基类：关卡只摆本导演就能狩猎+掉落，
	// 正式网格蓝图子类在面板覆写这两个类即可
	WildlifeClass = ALDWildlifeAnimal::StaticClass();
	WildlifeLootDropClass = ALDLootDrop::StaticClass();
}

void ALDSpawnDirector::BeginPlay()
{
	Super::BeginPlay();
	if (!DayNight)
	{
		for (TActorIterator<ALDDayNightCycle> It(GetWorld()); It; ++It)
		{
			DayNight = *It;
			break;
		}
	}
	RefreshStrongholdCache();
	// 预置发电机噪音绑定（一次性扫描；自建机生成时建造组件补绑）
	{
		TArray<AActor*> GeneratorActors;
		UGameplayStatics::GetAllActorsOfClass(this, ALDGenerator::StaticClass(), GeneratorActors);
		for (AActor* Actor : GeneratorActors)
		{
			BindGeneratorNoise(Cast<ALDGenerator>(Actor));
		}
	}
	GetWorldTimerManager().SetTimer(ScheduleTimer, this, &ALDSpawnDirector::ScheduleTick,
		ScheduleInterval, /*bLoop=*/true, /*FirstDelay=*/1.f);
	// 野生动物独立低频定时器（与感染者 2Hz 错开首拍，不同帧抢）；
	// bEnableWildlife 关时 WildlifeTick 直接返回，定时器开销可忽略
	GetWorldTimerManager().SetTimer(WildlifeTimer, this, &ALDSpawnDirector::WildlifeTick,
		FMath::Max(1.f, WildlifeScheduleInterval), /*bLoop=*/true, /*FirstDelay=*/3.f);
}

void ALDSpawnDirector::RefreshStrongholdCache()
{
	Strongholds.Reset();
	// 只在 BeginPlay/流式加载完成时遍历一次全关卡，调度里只查缓存
	for (TActorIterator<ALDZoneStronghold> It(GetWorld()); It; ++It)
	{
		Strongholds.Add(*It);
	}
}

bool ALDSpawnDirector::IsSuppressedByClearedStronghold(const FVector& Location)
{
	// 无据点时循环零次，行为与接据点前完全一致（向后兼容）
	for (int32 i = Strongholds.Num() - 1; i >= 0; --i)
	{
		ALDZoneStronghold* Stronghold = Strongholds[i].Get();
		if (!Stronghold)
		{
			Strongholds.RemoveAtSwap(i); // 据点已被销毁/卸载，清缓存项
			continue;
		}
		if (!Stronghold->ShouldSpawnInfected() &&
			Stronghold->IsLocationInSuppressionArea(Location))
		{
			return true; // 已清剿区内不刷（读档清剿与本轮清完都算）
		}
	}
	return false;
}

void ALDSpawnDirector::EndPlay(const EEndPlayReason::Type EndPlayReason)
{
	GetWorldTimerManager().ClearTimer(ScheduleTimer);
	GetWorldTimerManager().ClearTimer(SurgeTimer);
	GetWorldTimerManager().ClearTimer(WildlifeTimer);
	// 解绑在册动物的死亡委托：导演先于动物销毁时防委托指向已
	// 销毁对象（关卡卸载顺序不保证），动物本体由关卡回收
	for (const TWeakObjectPtr<ALDWildlifeAnimal>& WeakAnimal : ActiveWildlife)
	{
		if (ALDWildlifeAnimal* Animal = WeakAnimal.Get())
		{
			Animal->OnWildlifeDied.RemoveDynamic(this, &ALDSpawnDirector::HandleWildlifeDied);
		}
	}
	ActiveWildlife.Reset();
	WildlifeDeadSince.Reset();
	// 关卡卸载/导演被销毁前把注册过的感染者全部解注册：活怪解注册只会
	// 让据点重开待补员，不会把卸载回收误判成清剿上报 zones_cleared
	UnregisterAllFromStrongholds();
	Super::EndPlay(EndPlayReason);
}

int32 ALDSpawnDirector::GetCurrentCap() const
{
	const bool bNight = DayNight && DayNight->IsNight();
	int32 Cap = 12;
	// 有效档 = 关卡属性与当前画质档取低：低端机自动落流畅档/
	// 玩家手动切流畅时不再按均衡刷怪；热降级 2/3 级再压上限
	// （只停补员、不杀活怪），降级不能只降像素不降实体。
	const ELDQualityTier EffectiveTier = static_cast<ELDQualityTier>(
		FMath::Min(static_cast<int32>(QualityTier),
			static_cast<int32>(ULDQualitySettings::GetCurrentTier())));
	switch (EffectiveTier)
	{
	case ELDQualityTier::Smooth:  Cap = bNight ? 12 : 8;  break;
	case ELDQualityTier::Balanced: Cap = bNight ? 20 : 12; break; // 默认档
	case ELDQualityTier::Extreme: Cap = bNight ? 28 : 16; break; // 手动极致档
	}
	const int32 ThermalStep = ULDQualitySettings::GetThermalStep();
	if (ThermalStep >= 3) Cap = FMath::Max(4, Cap * 3 / 5);
	else if (ThermalStep >= 2) Cap = FMath::Max(4, Cap * 3 / 4);
	return Cap + SurgeExtraCap;
}

void ALDSpawnDirector::TriggerSurge(int32 ExtraCap, float DurationSeconds)
{
	SurgeExtraCap = FMath::Max(0, ExtraCap);
	GetWorldTimerManager().SetTimer(SurgeTimer, [this]() { SurgeExtraCap = 0; },
		FMath::Max(1.f, DurationSeconds), /*bLoop=*/false);
}

void ALDSpawnDirector::BindGeneratorNoise(ALDGenerator* Generator)
{
	if (Generator)
	{
		Generator->OnNoisePulse.AddUniqueDynamic(this, &ALDSpawnDirector::HandleGeneratorNoisePulse);
	}
}

void ALDSpawnDirector::HandleGeneratorNoisePulse(ALDGenerator* /*Generator*/, FVector Location, float Radius)
{
	// 轻量噪音引怪（v17）：只遍历本导演 Active 列表（同屏上限
	// 内，均衡档白天 12/夜晚 20），半径内巡逻态感染者引向发电
	// 机方向 6 秒（脉冲 5 秒续期，停机后自动失效）；追击/攻击
	// 态不打断，夜袭波次不额外加量。骨架值待真机回校。
	for (const TWeakObjectPtr<AActor>& Weak : Active)
	{
		ALDInfectedCharacter* Infected = Cast<ALDInfectedCharacter>(Weak.Get());
		if (!Infected) continue;
		if (FVector::Dist2D(Infected->GetActorLocation(), Location) > Radius) continue;
		if (ALDInfectedAIController* AI = Cast<ALDInfectedAIController>(Infected->GetController()))
		{
			if (AI->State == ELDInfectedState::Patrol)
			{
				AI->AttractToLocation(Location, 6.f);
			}
		}
	}
}

void ALDSpawnDirector::ScheduleTick()
{
	APlayerController* PC = UGameplayStatics::GetPlayerController(this, 0);
	APawn* Pawn = PC ? PC->GetPawn() : nullptr;
	if (!Pawn)
	{
		return;
	}
	const FVector PlayerLocation = Pawn->GetActorLocation();
	PruneAndRecycle(PlayerLocation);

	// 四季补员速率倍率（只改补员节奏、不抬同屏上限，见头
	// 文件）：每拍额度 += 基线 2 只 × 倍率，额度累积器把
	// 小数倍率摊到多拍（冬 0.8 平均 1.6 只/拍、夏 1.15
	// 平均 2.3 只/拍偶尔一拍 3 只）；倍率 1/无组件时与
	// 接线前逐拍一致（每拍至多 2 只）。同屏已满时额度
	// 钳回 2 防积压爆发，单拍硬上限 3 防手机尖峰。定向
	// 波次与环境环带共用这条额度/上限（TrySpawnOne 内
	// 定向优先），定向不另开通道突破同屏上限（均衡档
	// 白天 12/夜晚 20，TriggerSurge 口径不变）。
	ULDSeasonComponent* Season = ResolveSeasonComponent();
	const float InfectedRate = Season
		? FMath::Clamp(Season->GetInfectedSpawnMultiplier(), 0.1f, 4.f)
		: 1.f;
	if (Active.Num() < GetCurrentCap())
	{
		InfectedSpawnCredit = FMath::Min(
			InfectedSpawnCredit + 2.f * InfectedRate, 3.5f);
	}
	else
	{
		InfectedSpawnCredit = FMath::Min(InfectedSpawnCredit, 2.f);
	}
	const int32 MaxThisTick = FMath::Clamp(
		FMath::FloorToInt(InfectedSpawnCredit), 0, 3);
	int32 SpawnedThisTick = 0;
	while (Active.Num() < GetCurrentCap() && SpawnedThisTick < MaxThisTick)
	{
		if (!TrySpawnOne(PlayerLocation))
		{
			break;
		}
		++SpawnedThisTick;
	}
	InfectedSpawnCredit = FMath::Max(
		InfectedSpawnCredit - static_cast<float>(SpawnedThisTick), 0.f);
}

ULDSeasonComponent* ALDSpawnDirector::ResolveSeasonComponent() const
{
	// 调度低频现查（感染者 2Hz/动物 0.25Hz），不缓存：
	// 主角重生换组件自动跟上，找不到返回 nullptr 倍率按 1
	if (APawn* Pawn = UGameplayStatics::GetPlayerPawn(this, 0))
	{
		return Pawn->FindComponentByClass<ULDSeasonComponent>();
	}
	return nullptr;
}

bool ALDSpawnDirector::TrySpawnOne(const FVector& PlayerLocation)
{
	if (!InfectedClass)
	{
		return false;
	}
	// 定向波次优先（修「波次几何」缺陷，策略见头文件类注释）：玩家在
	// 未清剿波次据点触发范围内且据点尚有配额缺口时，先在据点圆心环带
	// 定向刷并注册。无目标时直接落到下方环境环带，行为与定向波次
	// 加入前完全一致。定向与环境共用 ScheduleTick 的同屏上限与每拍
	// 2 只节流，这里只决定这一只刷在哪、注册给谁。
	if (ALDZoneStronghold* WaveTarget = ResolveDirectedWaveTarget(PlayerLocation))
	{
		bool bBlockedByCollision = false;
		if (TrySpawnDirectedWaveOne(PlayerLocation, WaveTarget, bBlockedByCollision))
		{
			return true;
		}
		if (bBlockedByCollision)
		{
			// 点合法但碰撞刷不出：等下一拍换角度重试，不降级刷环境怪
			// 占同屏名额（名额被环境怪占满会反过来堵住波次补员）
			return false;
		}
		// 环带多次重试无合法点（被营地安全区/已清剿抑制全覆盖等摆放
		// 问题）：降级环境环带，本拍不空转；摆放改对后定向自动恢复
	}
	// 环境环带随机点；落在营地安全区内则重试几次，仍不行本拍放弃
	for (int32 Attempt = 0; Attempt < 6; ++Attempt)
	{
		const float Angle = FMath::FRandRange(0.f, 2.f * PI);
		const float Radius = FMath::FRandRange(SpawnRingMin, SpawnRingMax);
		FVector Location = PlayerLocation + FVector(FMath::Cos(Angle) * Radius, FMath::Sin(Angle) * Radius, 100.f);
		if (FVector::Dist2D(Location, CampCenter) < CampSafeRadius)
		{
			continue;
		}
		// 已清剿据点抑制范围内不刷：换角度重试，6 次都落抑制区则本拍放弃
		//（玩家站在清剿区边缘时环带大半被抑制是预期行为，清剿的回报）
		if (IsSuppressedByClearedStronghold(Location))
		{
			continue;
		}
		// 碰撞刷不出返回 false 等下一拍，不连环重试（SpawnInfectedAt 内）
		return SpawnInfectedAt(Location, /*RegisterTarget=*/nullptr);
	}
	return false;
}

bool ALDSpawnDirector::SpawnInfectedAt(const FVector& Location, ALDZoneStronghold* RegisterTarget)
{
	return SpawnInfectedAtInternal(Location, RegisterTarget,
		/*bRegisterWithStronghold=*/true, /*OutSpawned=*/nullptr);
}

bool ALDSpawnDirector::SpawnInfectedAtInternal(const FVector& Location,
	ALDZoneStronghold* RegisterTarget, bool bRegisterWithStronghold,
	AActor** OutSpawned)
{
	if (OutSpawned) *OutSpawned = nullptr;
	const FRotator Rotation(0.f, FMath::FRandRange(0.f, 360.f), 0.f);
	AActor* Spawned = nullptr;
	if (Pool)
	{
		Spawned = Pool->Acquire(InfectedClass, FTransform(Rotation, Location));
	}
	else
	{
		FActorSpawnParameters Params;
		Params.SpawnCollisionHandlingOverride =
			ESpawnActorCollisionHandlingMethod::AdjustIfPossibleButDontSpawnIfColliding;
		Spawned = GetWorld()->SpawnActor<AActor>(InfectedClass, Location, Rotation, Params);
	}
	if (!Spawned)
	{
		return false; // 碰撞刷不出就等下一拍，不连环重试
	}
	// 池复用的感染者要满血+清 AI 旧状态，新刷的同样无害
	if (ALDInfectedCharacter* Infected = Cast<ALDInfectedCharacter>(Spawned))
	{
		// 血月精英选种（口径见头文件）：只在血月夜进行中对
		// 新刷出的这一只掷骰，非血月夜/无管理器恒非精英。
		// 每条命必调 setter（哪怕结果为否），池中上一条命的
		// 精英标记/体型/染色/掉落加成在此卸掉；setter 必须在
		// 下方健康重置之前，血量才含精英倍率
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
		bool bElite = false;
		if (ALDBloodMoonManager* Manager = BloodMoon.Get())
		{
			bElite = Manager->IsBloodMoonActive()
				&& FMath::FRand() < Manager->GetEliteChance01();
		}
		Infected->SetEliteForNewLife(bElite);
		if (Infected->Survival)
		{
			// 难度血量倍率注入点：按未缩放基准 × 当前难度
			// 倍率绝对赋值 MaxHealth 并回满（替代直接
			// RestoreFull）。池复用每次按基准重算不叠乘；
			// 难度中途切换只影响之后刷出的个体，已存活
			// 个体不回溯。标准档倍率 1.0 与此前逐值相等。
			Infected->ResetHealthForNewLife();
		}
		// 受击组件死亡标记与任务击杀参与记录同批清：池复用若不清
		// bDead，复活的感染者 IsAlive 恒假、武器伤害恒 0（打不死），
		// 且会被尸体超时回收逻辑误判为尸体再次回收。
		if (Infected->DamageReceiver)
		{
			Infected->DamageReceiver->ResetForPool();
		}
		Infected->ResetKillTrackingForPool();
		if (ALDInfectedAIController* AI = Cast<ALDInfectedAIController>(Infected->GetController()))
		{
			AI->ResetForPoolReuse(Location);
		}
	}
	Active.Add(Spawned);
	if (OutSpawned) *OutSpawned = Spawned;
	if (!bRegisterWithStronghold)
	{
		// 指定点事件怪（求救围困怪）：绝不注册据点，不影响
		// 清剿判定（见 SpawnInfectedAtLocation 头文件注释）
	}
	else if (RegisterTarget)
	{
		// 定向波次：直接注册进选定的据点。环带外圈（默认 15~18m）已在
		// 据点抑制半径之外，走环境怪的位置判定会漏注册、波次又封不了
		// 口，所以这里不判刷怪点位置（目标资格已在选定时校验）
		RegisterSpawnedWithStronghold(Spawned, RegisterTarget);
	}
	else
	{
		// 环境怪：刷怪点落在未封口波次据点范围内则注册计入清剿（策略与
		// 防软锁理由见头文件类注释）；已封口预置怪据点不注册
		TryRegisterSpawnedWithStronghold(Spawned, Location);
	}
	return true;
}

bool ALDSpawnDirector::IsEventProtected(AActor* Infected) const
{
	if (!Infected || !GetWorld()) return false;
	const double Now = GetWorld()->GetTimeSeconds();
	for (const FEventProtection& Entry : EventProtections)
	{
		if (Entry.Infected.Get() == Infected)
		{
			return Now < Entry.UntilSeconds;
		}
	}
	return false;
}

void ALDSpawnDirector::ProtectEventSpawn(AActor* Infected, float ProtectionSeconds)
{
	if (!Infected || ProtectionSeconds <= 0.f || !GetWorld()) return;
	const double Until = GetWorld()->GetTimeSeconds()
		+ static_cast<double>(ProtectionSeconds);
	for (FEventProtection& Entry : EventProtections)
	{
		if (Entry.Infected.Get() == Infected)
		{
			Entry.UntilSeconds = FMath::Max(Entry.UntilSeconds, Until);
			return;
		}
	}
	EventProtections.Add({Infected, Until});
}

void ALDSpawnDirector::RecycleActiveInfected(AActor* Infected)
{
	if (!Infected) return;
	// 口径同 PruneAndRecycle 回收分支：回池/Destroy 前先解
	// 注册（活怪离开不算清剿、据点重开待补员；死怪只清
	// 记录），再移出 Active/尸体计时/保护表
	UnregisterFromStronghold(Infected);
	for (int32 i = Active.Num() - 1; i >= 0; --i)
	{
		if (Active[i].Get() == Infected) Active.RemoveAtSwap(i);
	}
	for (int32 i = DeadSince.Num() - 1; i >= 0; --i)
	{
		if (DeadSince[i].Infected.Get() == Infected) DeadSince.RemoveAtSwap(i);
	}
	for (int32 i = EventProtections.Num() - 1; i >= 0; --i)
	{
		if (EventProtections[i].Infected.Get() == Infected)
		{
			EventProtections.RemoveAtSwap(i);
		}
	}
	if (Pool) { Pool->Release(Infected); }
	else { Infected->Destroy(); }
}

bool ALDSpawnDirector::MakeRoomForEventSpawn(const FVector& PlayerLocation)
{
	// 候选评分：尸体优先回收（占名额无压力），其次非据点
	// 注册（回收注册怪会让据点重开补员、之后再占名额），
	// 同档取距玩家最远者（环境环带外圈，回收不易被看见）。
	// 保护期事件怪与还可搜刮的尸体绝不回收。
	AActor* Best = nullptr;
	int32 BestRank = -1; // 2=尸体 1=非注册活怪 0=注册活怪
	float BestDistSq = -1.f;
	for (const TWeakObjectPtr<AActor>& Weak : Active)
	{
		AActor* Actor = Weak.Get();
		if (!Actor || IsEventProtected(Actor)) continue;
		const ALDInfectedCharacter* Infected = Cast<ALDInfectedCharacter>(Actor);
		if (Infected && Infected->IsCorpseLootable()) continue;
		const ULDDamageReceiverComponent* Receiver =
			Actor->FindComponentByClass<ULDDamageReceiverComponent>();
		const bool bDead = Receiver && !Receiver->IsAlive();
		bool bRegistered = false;
		for (const FStrongholdRegistration& Entry : StrongholdRegistrations)
		{
			if (Entry.Infected.Get() == Actor) { bRegistered = true; break; }
		}
		const int32 Rank = bDead ? 2 : (bRegistered ? 0 : 1);
		const float DistSq = FVector::DistSquared2D(
			Actor->GetActorLocation(), PlayerLocation);
		if (Rank > BestRank || (Rank == BestRank && DistSq > BestDistSq))
		{
			Best = Actor;
			BestRank = Rank;
			BestDistSq = DistSq;
		}
	}
	if (!Best) return false;
	RecycleActiveInfected(Best);
	return true;
}

int32 ALDSpawnDirector::SpawnInfectedAtLocation(const FVector& Center,
	int32 Count, TArray<AActor*>& OutSpawned, float ProtectionSeconds)
{
	if (!InfectedClass || Count <= 0 || !GetWorld()) return 0;
	// 玩家位置只用于腾名额挑回收对象；拿不到玩家时按
	// Center 挑（仍不突破同屏上限）
	FVector PlayerLocation = Center;
	if (APawn* Pawn = UGameplayStatics::GetPlayerPawn(this, 0))
	{
		PlayerLocation = Pawn->GetActorLocation();
	}
	int32 SpawnedCount = 0;
	for (int32 i = 0; i < Count; ++i)
	{
		// 同屏上限照常：满了先回收环境怪腾名额，腾不出少刷
		while (Active.Num() >= GetCurrentCap())
		{
			if (!MakeRoomForEventSpawn(PlayerLocation)) break;
		}
		if (Active.Num() >= GetCurrentCap()) break;
		// Center 周围 6~10m 环带（围住幸存者不贴身刷脸上），
		// Z 取信号点高度 +100cm 同环境环带口径；落营地安全
		// 区换角度重试，碰撞刷不出换角度重试（至多 8 次）
		bool bSpawned = false;
		for (int32 Attempt = 0; Attempt < 8 && !bSpawned; ++Attempt)
		{
			const float Angle = FMath::FRandRange(0.f, 2.f * PI);
			const float Radius = FMath::FRandRange(600.f, 1000.f);
			const FVector Location(Center.X + FMath::Cos(Angle) * Radius,
				Center.Y + FMath::Sin(Angle) * Radius, Center.Z + 100.f);
			if (FVector::Dist2D(Location, CampCenter) < CampSafeRadius)
			{
				continue;
			}
			AActor* Spawned = nullptr;
			if (SpawnInfectedAtInternal(Location, /*RegisterTarget=*/nullptr,
					/*bRegisterWithStronghold=*/false, &Spawned)
				&& Spawned)
			{
				ProtectEventSpawn(Spawned, ProtectionSeconds);
				OutSpawned.Add(Spawned);
				++SpawnedCount;
				bSpawned = true;
			}
		}
		if (!bSpawned) break; // 本只刷不出（地形/碰撞），不连环硬刷
	}
	return SpawnedCount;
}

void ALDSpawnDirector::RecycleEventInfected(AActor* Infected)
{
	if (!Infected) return;
	// 只回收本导演 Active 名单内的（事件方误传/重复回收
	// 无动作，防把别人家的 Actor 回收进本池）
	for (const TWeakObjectPtr<AActor>& Weak : Active)
	{
		if (Weak.Get() == Infected)
		{
			RecycleActiveInfected(Infected);
			return;
		}
	}
}

void ALDSpawnDirector::RenewEventProtection(AActor* Infected, float ProtectionSeconds)
{
	ProtectEventSpawn(Infected, ProtectionSeconds);
}

ALDZoneStronghold* ALDSpawnDirector::ResolveDirectedWaveTarget(const FVector& PlayerLocation)
{
	// 无据点时循环零次返回 nullptr，行为与接据点前完全一致（向后兼容）
	ALDZoneStronghold* Best = nullptr;
	float BestDistSq = TNumericLimits<float>::Max();
	for (int32 i = Strongholds.Num() - 1; i >= 0; --i)
	{
		ALDZoneStronghold* Stronghold = Strongholds[i].Get();
		if (!Stronghold)
		{
			Strongholds.RemoveAtSwap(i); // 据点已被销毁/卸载，清缓存项
			continue;
		}
		// 只认波次据点（防软锁策略见头文件）：未封口 + 关自动封口 +
		// Expected>0 + 未清剿。已封口的预置怪据点不定向补员，否则杀一
		// 只补一只永远清不完；已清剿据点 ShouldSpawnInfected 为 false，
		// 定向与环境刷怪一并抑制。
		if (Stronghold->bAutoSealOnBeginPlay || Stronghold->IsSealed()
			|| Stronghold->ExpectedInfectedCount <= 0
			|| !Stronghold->ShouldSpawnInfected())
		{
			continue;
		}
		// 触发范围：抑制半径 + 余量（默认 15m+10m=25m）。玩家离开该
		// 范围本函数不再返回它，定向补员自动停止（已刷出的保留）；玩家
		// 回来且仍有缺口则继续补，不需要额外状态机。
		const float TriggerRadius = Stronghold->GetSpawnSuppressionRadius()
			+ FMath::Max(0.f, WaveTriggerMargin);
		const float DistSq = FVector::DistSquared2D(PlayerLocation, Stronghold->GetActorLocation());
		if (DistSq > TriggerRadius * TriggerRadius)
		{
			continue;
		}
		// 配额缺口：注册数未达 Expected，或有活怪被回收解注册留下的
		// 待填补名额。后者单独判是因为注册数可能已达 Expected（如
		// 13/12 时一只活怪被回收剩 12/12），只看注册数会漏补、据点
		// 重开后永远封不回去；每次定向注册使待填补名额 -1，补完即止，
		// 不会无限刷。
		const bool bHasQuotaGap = Stronghold->GetTotalCount() < Stronghold->ExpectedInfectedCount
			|| Stronghold->GetUnregisteredAliveCount() > 0;
		if (!bHasQuotaGap)
		{
			// 配额已满却未封口（预置怪已达 Expected、关自动封口又没人调
			// Seal）：玩家已到场，直接封口武装清剿判定，否则杀完预置怪
			// 也永远不触发清剿。SealStronghold 在配额达标且无待填补
			// 名额时立即封口，重复调用无副作用。
			Stronghold->SealStronghold();
			continue;
		}
		// 多个波次据点触发范围重叠：取圆心距玩家最近者先补满封口，
		// 下一拍再补下一个，不把同屏名额拆到两个据点各半
		if (DistSq < BestDistSq)
		{
			BestDistSq = DistSq;
			Best = Stronghold;
		}
	}
	return Best;
}

bool ALDSpawnDirector::TrySpawnDirectedWaveOne(const FVector& PlayerLocation,
	ALDZoneStronghold* Target, bool& bOutBlockedByCollision)
{
	bOutBlockedByCollision = false;
	if (!Target)
	{
		return false;
	}
	const FVector Center = Target->GetActorLocation();
	// 参数兜底：关卡里填反/填负数时钳到合法环带，不让 FRandRange 拿到
	// 倒置区间刷出怪点
	const float RingMin = FMath::Max(0.f, FMath::Min(WaveSpawnRingMin, WaveSpawnRingMax));
	const float RingMax = FMath::Max(RingMin, WaveSpawnRingMax);
	const float MinPlayerDistance = FMath::Max(0.f, WaveMinPlayerDistance);
	// 圆心环带随机点（默认 10~18m，据点内或边缘）；筛掉营地安全区、
	// 已清剿据点抑制（目标本身未清剿，只可能被别的已清剿据点重叠
	// 抑制）、玩家近身的点，换角度重试。玩家站圆心时环带距玩家
	// >=10m 天然过近身筛；玩家站边缘时靠玩家一侧的点被筛掉、怪从
	// 据点内侧与远侧合围。8 次都无合法点则返回 false 由调用方降级
	// 环境环带（环带被营地/清剿区全覆盖是摆放问题，不空转整拍）。
	for (int32 Attempt = 0; Attempt < 8; ++Attempt)
	{
		const float Angle = FMath::FRandRange(0.f, 2.f * PI);
		const float Radius = FMath::FRandRange(RingMin, RingMax);
		// Z 用玩家高度 +100cm 与环境环带同口径：据点 Actor 的 Z 可能是
		// Bounds 盒中心而非地面，玩家就在附近、其脚下高度更可信
		FVector Location(Center.X + FMath::Cos(Angle) * Radius,
			Center.Y + FMath::Sin(Angle) * Radius, PlayerLocation.Z + 100.f);
		if (FVector::Dist2D(Location, PlayerLocation) < MinPlayerDistance)
		{
			continue;
		}
		if (FVector::Dist2D(Location, CampCenter) < CampSafeRadius)
		{
			continue;
		}
		if (IsSuppressedByClearedStronghold(Location))
		{
			continue;
		}
		if (SpawnInfectedAt(Location, Target))
		{
			return true;
		}
		// 点合法但碰撞刷不出：报给调用方本拍放弃、下一拍换角度重试，
		// 不降级环境怪（理由见 TrySpawnOne）
		bOutBlockedByCollision = true;
		return false;
	}
	return false;
}

void ALDSpawnDirector::TryRegisterSpawnedWithStronghold(AActor* Spawned, const FVector& SpawnLocation)
{
	if (!Spawned)
	{
		return;
	}
	// 只挑波次据点（防软锁策略见头文件）：未封口 + 关自动封口 +
	// Expected>0 + 未清剿 + 刷怪点在抑制范围内；重叠多个取圆心最近者。
	// 已封口的预置怪据点一律不注册环境怪，避免无限补员清不完。
	ALDZoneStronghold* Best = nullptr;
	float BestDistSq = TNumericLimits<float>::Max();
	for (int32 i = Strongholds.Num() - 1; i >= 0; --i)
	{
		ALDZoneStronghold* Stronghold = Strongholds[i].Get();
		if (!Stronghold)
		{
			Strongholds.RemoveAtSwap(i); // 据点已被销毁/卸载，清缓存项
			continue;
		}
		if (Stronghold->bAutoSealOnBeginPlay || Stronghold->IsSealed()
			|| Stronghold->ExpectedInfectedCount <= 0
			|| !Stronghold->ShouldSpawnInfected()
			|| !Stronghold->IsLocationInSuppressionArea(SpawnLocation))
		{
			continue;
		}
		const float DistSq = FVector::DistSquared2D(SpawnLocation, Stronghold->GetActorLocation());
		if (DistSq < BestDistSq)
		{
			BestDistSq = DistSq;
			Best = Stronghold;
		}
	}
	if (Best)
	{
		RegisterSpawnedWithStronghold(Spawned, Best);
	}
}

bool ALDSpawnDirector::RegisterSpawnedWithStronghold(AActor* Spawned, ALDZoneStronghold* Stronghold)
{
	if (!Spawned || !Stronghold)
	{
		return false;
	}
	// 已有映射说明这只怪还挂在某据点名下（正常流程回收前已解注册，
	// 走到这里多半是外部手动注册后又被本类刷出）：不重复注册
	for (const FStrongholdRegistration& Entry : StrongholdRegistrations)
	{
		if (Entry.Infected.Get() == Spawned)
		{
			return false;
		}
	}
	if (!Stronghold->RegisterInfected(Spawned))
	{
		// 据点拒绝（已清剿/重复注册）：怪保留为环境压力，定向目标的
		// 配额缺口仍在，下一拍继续补；累积受同屏上限约束不无限刷
		return false;
	}
	FStrongholdRegistration Entry;
	Entry.Infected = Spawned;
	Entry.Stronghold = Stronghold;
	StrongholdRegistrations.Add(Entry);
	// 武装待封口：注册总数达 Expected 时据点自动封口，此后本类
	// 不再往里注册，补员被配额截断（总量有限、杀得完）
	Stronghold->SealStronghold();
	return true;
}

void ALDSpawnDirector::UnregisterFromStronghold(AActor* Infected)
{
	if (!Infected)
	{
		return;
	}
	for (int32 i = StrongholdRegistrations.Num() - 1; i >= 0; --i)
	{
		if (StrongholdRegistrations[i].Infected.Get() == Infected)
		{
			if (ALDZoneStronghold* Stronghold = StrongholdRegistrations[i].Stronghold.Get())
			{
				// 必须在回池/Destroy 之前解注册：池化怪复用时会
				// RestoreFull 复活，仍挂名会让原据点永远清不完；
				// 解注册活怪只让据点重开待补员，不误判清剿
				Stronghold->UnregisterInfected(Infected);
			}
			StrongholdRegistrations.RemoveAtSwap(i);
			return;
		}
		if (!StrongholdRegistrations[i].Infected.IsValid())
		{
			StrongholdRegistrations.RemoveAtSwap(i); // 顺带清失效映射
		}
	}
}

void ALDSpawnDirector::UnregisterAllFromStrongholds()
{
	// 先摘空映射再逐个解注册：解注册会触发据点重算/广播，防回调重入
	TArray<FStrongholdRegistration> Pending = StrongholdRegistrations;
	StrongholdRegistrations.Reset();
	for (const FStrongholdRegistration& Entry : Pending)
	{
		AActor* Infected = Entry.Infected.Get();
		ALDZoneStronghold* Stronghold = Entry.Stronghold.Get();
		if (Infected && Stronghold)
		{
			Stronghold->UnregisterInfected(Infected);
		}
	}
}

void ALDSpawnDirector::PruneAndRecycle(const FVector& PlayerLocation)
{
	for (int32 j = DeadSince.Num() - 1; j >= 0; --j)
	{
		if (!DeadSince[j].Infected.IsValid()) { DeadSince.RemoveAtSwap(j); }
	}
	// 事件保护表顺带清失效/过期项（保护判定另查时间，
	// 这里只防表累积；过期后怪恢复环境回收口径）
	{
		const double Now = GetWorld() ? GetWorld()->GetTimeSeconds() : 0.0;
		for (int32 j = EventProtections.Num() - 1; j >= 0; --j)
		{
			if (!EventProtections[j].Infected.IsValid()
				|| Now >= EventProtections[j].UntilSeconds)
			{
				EventProtections.RemoveAtSwap(j);
			}
		}
	}
	for (int32 i = Active.Num() - 1; i >= 0; --i)
	{
		AActor* Actor = Active[i].Get();
		if (!Actor)
		{
			// 已被销毁：指针已失效，无法再调据点 UnregisterInfected
			// （据点侧弱指针会把该怪算作非存活，销毁语义本就按死亡计），
			// 这里只删本类的注册映射，防映射表累积失效项。正常回收
			// 路径走下面分支，回收前会先正式解注册，不靠这条兜底。
			for (int32 j = StrongholdRegistrations.Num() - 1; j >= 0; --j)
			{
				if (StrongholdRegistrations[j].Infected == Active[i])
				{
					StrongholdRegistrations.RemoveAtSwap(j);
				}
			}
			Active.RemoveAtSwap(i); // 已死亡销毁/被别处回收
			continue;
		}
		// 指定点事件怪保护期内免回收（求救围困怪常在玩家
		// 90m 外：距离回收会立刻把活怪回池复用、尸体回收
		// 会让死怪被复活成环境怪，两者都毁事件清围判定；
		// 保护期覆盖整轮事件，过期恢复下方环境回收口径）
		if (IsEventProtected(Actor)) continue;
		// 尸体超时回收：死亡组件只广播不销毁（防与对象池冲突），若
		// 这里不清，尸体会长期占 Active 同屏名额，定向波次补员被堵。
		// 死怪解注册只清记录、不重开据点（清剿语义不变）。
		if (ULDDamageReceiverComponent* Receiver =
				Actor->FindComponentByClass<ULDDamageReceiverComponent>())
		{
			const double Now = GetWorld()->GetTimeSeconds();
			int32 DeadIdx = INDEX_NONE;
			for (int32 j = 0; j < DeadSince.Num(); ++j)
			{
				if (DeadSince[j].Infected == Active[i]) { DeadIdx = j; break; }
			}
			if (!Receiver->IsAlive())
			{
				if (DeadIdx == INDEX_NONE)
				{
					DeadSince.Add({Active[i], Now});
				}
				else if (Now - DeadSince[DeadIdx].SinceSeconds >= CorpseLingerSeconds
					&& !(Cast<ALDInfectedCharacter>(Actor)
						&& Cast<ALDInfectedCharacter>(Actor)->IsCorpseLootable()))
				{
					// 尸体搜刮窗口 45 秒长于 CorpseLingerSeconds
					// （默认 20 秒）：还可搜刮的尸体推迟回收到
					// 窗口结束/搜空（下拍再查），已搜空/掷空/
					// 超时按原停留回收，占 Active 名额最长
					// 45 秒不无限占池（见 Docs/CorpseLoot.md）。
					UnregisterFromStronghold(Actor);
					if (Pool) { Pool->Release(Actor); }
					else { Actor->Destroy(); }
					DeadSince.RemoveAtSwap(DeadIdx);
					Active.RemoveAtSwap(i);
					continue;
				}
			}
			else if (DeadIdx != INDEX_NONE)
			{
				DeadSince.RemoveAtSwap(DeadIdx); // 池复用复活，清旧记录
			}
		}
		// 距离回收同样让尸体搜刮窗口：还可搜刮的尸体不因
		// 玩家暂时走远被回收，保留「回去还能搜」（窗口最长
		// 45 秒，不会长期占名额；活怪 IsCorpseLootable 恒
		// false，距离回收口径不变）。
		if (FVector::Dist2D(Actor->GetActorLocation(), PlayerLocation) > DespawnDistance
			&& !(Cast<ALDInfectedCharacter>(Actor)
				&& Cast<ALDInfectedCharacter>(Actor)->IsCorpseLootable()))
		{
			// 回池/Destroy 前先解注册（活怪离开不算清剿、据点重开待
			// 补员；死怪只是清记录），否则池复用复活后仍挂原据点名下
			UnregisterFromStronghold(Actor);
			if (Pool)
			{
				Pool->Release(Actor);
			}
			else
			{
				Actor->Destroy();
			}
			Active.RemoveAtSwap(i);
		}
	}
}

// ============================================================================
// 野生动物调度（狩猎线）：独立低频定时器补员/回收 + 死亡掉落绑定。
// 与感染者调度完全分开计名额：动物不占感染者同屏上限、不注册
// 据点、不被已清剿据点抑制（口径见头文件类注释）。
// ============================================================================

int32 ALDSpawnDirector::GetWildlifeCap() const
{
	int32 Cap = 6;
	const ELDQualityTier EffectiveTier = static_cast<ELDQualityTier>(
		FMath::Min(static_cast<int32>(QualityTier),
			static_cast<int32>(ULDQualitySettings::GetCurrentTier())));
	switch (EffectiveTier)
	{
	case ELDQualityTier::Smooth:   Cap = 4; break;
	case ELDQualityTier::Balanced: Cap = 6; break; // 默认档：6 只低频步进不烫
	case ELDQualityTier::Extreme:  Cap = 8; break; // 手动极致档
	}
	// 四季上限倍率（春 1.3 猎物多/冬 0.55 猎物稀少）：先乘
	// 后钳 [2,8]（8 为极致档上限不超实体预算），夜减最后
	// 且不低于 2；无组件倍率 1，结果与接线前逐值一致。
	ULDSeasonComponent* Season = ResolveSeasonComponent();
	const float WildlifeRate = Season
		? FMath::Max(Season->GetWildlifeSpawnMultiplier(), 0.f) : 1.f;
	Cap = FMath::Clamp(
		FMath::RoundToInt(static_cast<float>(Cap) * WildlifeRate), 2, 8);
	// 夜晚动物活动少：只降补员上限，不强制回收已刷出的
	if (DayNight && DayNight->IsNight())
	{
		Cap = FMath::Max(2, Cap - 2);
	}
	return Cap;
}

void ALDSpawnDirector::WildlifeTick()
{
	if (!bEnableWildlife || !WildlifeClass)
	{
		return;
	}
	APlayerController* PC = UGameplayStatics::GetPlayerController(this, 0);
	APawn* Pawn = PC ? PC->GetPawn() : nullptr;
	if (!Pawn)
	{
		return;
	}
	const FVector PlayerLocation = Pawn->GetActorLocation();
	PruneAndRecycleWildlife(PlayerLocation);
	// 每拍至多补 1 只（4s 一拍）：动物是生态点缀不是波次，
	// 补员速度慢于感染者，手机帧耗时不叠尖峰
	if (ActiveWildlife.Num() < GetWildlifeCap())
	{
		TrySpawnWildlifeOne(PlayerLocation);
	}
}

ELDWildlifeSpecies ALDSpawnDirector::PickWildlifeSpecies() const
{
	// 权重表长度不对/总和<=0 时回退内置默认（兔多野猪少）
	static const float DefaultWeights[5] = { 30.f, 25.f, 20.f, 15.f, 10.f };
	const bool bUseCustom = WildlifeSpeciesWeights.Num() == 5;
	float Total = 0.f;
	for (int32 i = 0; i < 5; ++i)
	{
		Total += FMath::Max(0.f, bUseCustom ? WildlifeSpeciesWeights[i] : DefaultWeights[i]);
	}
	if (Total <= 0.f)
	{
		return ELDWildlifeSpecies::Deer;
	}
	float Roll = FMath::FRandRange(0.f, Total);
	for (int32 i = 0; i < 5; ++i)
	{
		Roll -= FMath::Max(0.f, bUseCustom ? WildlifeSpeciesWeights[i] : DefaultWeights[i]);
		if (Roll <= 0.f)
		{
			return static_cast<ELDWildlifeSpecies>(i);
		}
	}
	return ELDWildlifeSpecies::Deer;
}

bool ALDSpawnDirector::TrySpawnWildlifeOne(const FVector& PlayerLocation)
{
	// 环带参数兜底：面板填反/填负数时钳到合法区间
	const float RingMin = FMath::Max(0.f, FMath::Min(WildlifeSpawnRingMin, WildlifeSpawnRingMax));
	const float RingMax = FMath::Max(RingMin, WildlifeSpawnRingMax);
	for (int32 Attempt = 0; Attempt < 6; ++Attempt)
	{
		const float Angle = FMath::FRandRange(0.f, 2.f * PI);
		const float Radius = FMath::FRandRange(RingMin, RingMax);
		// Z 用玩家高度 +100cm 与环境感染者同口径，落地交给移动组件
		const FVector Location = PlayerLocation
			+ FVector(FMath::Cos(Angle) * Radius, FMath::Sin(Angle) * Radius, 100.f);
		// 营地安全区内不刷（动物不进营地）；已清剿据点不抑制，
		// 清剿后的区域能狩猎是回报，与感染者口径不同是故意的
		if (FVector::Dist2D(Location, CampCenter) < CampSafeRadius)
		{
			continue;
		}
		const FRotator Rotation(0.f, FMath::FRandRange(0.f, 360.f), 0.f);
		AActor* Spawned = nullptr;
		if (Pool)
		{
			Spawned = Pool->Acquire(WildlifeClass, FTransform(Rotation, Location));
		}
		else
		{
			FActorSpawnParameters Params;
			Params.SpawnCollisionHandlingOverride =
				ESpawnActorCollisionHandlingMethod::AdjustIfPossibleButDontSpawnIfColliding;
			Spawned = GetWorld()->SpawnActor<AActor>(WildlifeClass, Location, Rotation, Params);
		}
		if (!Spawned)
		{
			return false; // 碰撞刷不出等下一拍（4s 后换角度），不连环重试
		}
		ALDWildlifeAnimal* Animal = Cast<ALDWildlifeAnimal>(Spawned);
		if (!Animal)
		{
			// WildlifeClass 配错类（类型约束下不该发生）：回收不留野 Actor
			if (Pool) { Pool->Release(Spawned); }
			else { Spawned->Destroy(); }
			return false;
		}
		// 先绑死亡委托再启用：AddUniqueDynamic 防池复用重复绑导致
		// 一次死亡生成两份掉落（回收时也会解绑，双保险）
		Animal->OnWildlifeDied.AddUniqueDynamic(this, &ALDSpawnDirector::HandleWildlifeDied);
		// 池复用/新刷统一走 ResetForPool：换物种档案、回满血、
		// 清受击/威胁状态、设活动中心为刷怪点、重启低频步进
		Animal->ResetForPool(PickWildlifeSpecies(), Location);
		ActiveWildlife.Add(Animal);
		return true;
	}
	return false;
}

void ALDSpawnDirector::PruneAndRecycleWildlife(const FVector& PlayerLocation)
{
	for (int32 j = WildlifeDeadSince.Num() - 1; j >= 0; --j)
	{
		if (!WildlifeDeadSince[j].Infected.IsValid()) { WildlifeDeadSince.RemoveAtSwap(j); }
	}
	const double Now = GetWorld()->GetTimeSeconds();
	for (int32 i = ActiveWildlife.Num() - 1; i >= 0; --i)
	{
		ALDWildlifeAnimal* Animal = ActiveWildlife[i].Get();
		if (!Animal)
		{
			ActiveWildlife.RemoveAtSwap(i); // 已被销毁/别处回收
			continue;
		}
		int32 DeadIdx = INDEX_NONE;
		for (int32 j = 0; j < WildlifeDeadSince.Num(); ++j)
		{
			if (WildlifeDeadSince[j].Infected.Get() == Animal) { DeadIdx = j; break; }
		}
		if (!Animal->IsAlive())
		{
			// 尸体停留与感染者同口径（CorpseLingerSeconds）：留给
			// 玩家看倒地/拾掉落，超时回收腾名额，尸体不长期占上限
			if (DeadIdx == INDEX_NONE)
			{
				FDeadSince Entry;
				Entry.Infected = Animal;
				Entry.SinceSeconds = Now;
				WildlifeDeadSince.Add(Entry);
			}
			else if (Now - WildlifeDeadSince[DeadIdx].SinceSeconds >= CorpseLingerSeconds)
			{
				WildlifeDeadSince.RemoveAtSwap(DeadIdx);
				ActiveWildlife.RemoveAtSwap(i);
				RecycleWildlife(Animal);
			}
			continue;
		}
		if (DeadIdx != INDEX_NONE)
		{
			WildlifeDeadSince.RemoveAtSwap(DeadIdx); // 复活清旧记录
		}
		// 距离裁剪：跑远/玩家走远的活动物回收进池（85m 外于休眠
		// 距离 60m，玩家回头也看不见，不常驻全图）
		if (FVector::Dist2D(Animal->GetActorLocation(), PlayerLocation) > WildlifeDespawnDistance)
		{
			ActiveWildlife.RemoveAtSwap(i);
			RecycleWildlife(Animal);
		}
	}
}

void ALDSpawnDirector::RecycleWildlife(ALDWildlifeAnimal* Animal)
{
	if (!Animal)
	{
		return;
	}
	// 先解绑再回池：池中动物被别处 Acquire 时不带本导演的旧绑定
	Animal->OnWildlifeDied.RemoveDynamic(this, &ALDSpawnDirector::HandleWildlifeDied);
	Animal->DeactivateForPool(); // 停步进定时器、清速度、关移动 Tick
	if (Pool) { Pool->Release(Animal); }
	else { Animal->Destroy(); }
}

void ALDSpawnDirector::HandleWildlifeDied(ALDWildlifeAnimal* Animal,
	ELDWildlifeSpecies Species, TArray<FLDItemAmount> Loot, AActor* Killer)
{
	// 图鉴动物条目（v22 集成）：只认击杀者为玩家（Killer 是
	// 最后一次伤害来源，环境/NPC/感染者杀的不解锁）；按物种
	// 枚举显式映射 SourceId。放在掉落空判断之前——无掉落的
	// 动物被玩家击杀同样解锁。伙伴犬不在此列（收服解锁，
	// 见主角 HandleDogAdopted）。
	if (ALDPlayerCharacter* KillerPlayer = Cast<ALDPlayerCharacter>(Killer))
	{
		if (KillerPlayer->Codex)
		{
			FName CodexSourceId = NAME_None;
			switch (Species)
			{
			case ELDWildlifeSpecies::Rabbit:  CodexSourceId = TEXT("Rabbit"); break;
			case ELDWildlifeSpecies::Chicken: CodexSourceId = TEXT("Chicken"); break;
			case ELDWildlifeSpecies::Deer:    CodexSourceId = TEXT("Deer"); break;
			case ELDWildlifeSpecies::Goat:    CodexSourceId = TEXT("Goat"); break;
			case ELDWildlifeSpecies::Boar:    CodexSourceId = TEXT("Boar"); break;
			}
			if (!CodexSourceId.IsNone())
			{
				KillerPlayer->Codex->UnlockBySource(ELDCodexCategory::Animal, CodexSourceId);
			}
		}
	}
	// 产出逐件生成地面掉落（与感染者 SpawnLoot 同口径）：散布在
	// 尸体周围、InitDrop 带吸附；满包只拾装得下的部分、剩余留
	// 地上不吞物，口径在 LDLootDrop 内，这里不直接改背包。
	if (!Animal || Loot.IsEmpty())
	{
		return;
	}
	TSubclassOf<ALDLootDrop> DropClass = WildlifeLootDropClass
		? WildlifeLootDropClass
		: TSubclassOf<ALDLootDrop>(ALDLootDrop::StaticClass());
	const FVector Origin = Animal->GetActorLocation();
	for (const FLDItemAmount& Item : Loot)
	{
		if (Item.ItemId.IsNone() || Item.Count <= 0)
		{
			continue;
		}
		const FVector Offset(FMath::FRandRange(-70.f, 70.f),
			FMath::FRandRange(-70.f, 70.f), 40.f);
		const FTransform Transform(FRotator::ZeroRotator, Origin + Offset);
		AActor* Spawned = Pool ? Pool->Acquire(DropClass, Transform)
			: GetWorld()->SpawnActor<AActor>(DropClass, Transform);
		if (ALDLootDrop* Drop = Cast<ALDLootDrop>(Spawned))
		{
			Drop->InitDrop(Item.ItemId, Item.Count, Pool);
		}
		else
		{
			// 生成失败不静默吞产出：日志留痕，集成时查掉落类配置
			UE_LOG(LogTemp, Warning,
				TEXT("[LastDawn][Wildlife] 死亡掉落生成失败 ItemId=%s Count=%d（查 WildlifeLootDropClass/对象池）"),
				*Item.ItemId.ToString(), Item.Count);
			if (Spawned)
			{
				if (Pool) { Pool->Release(Spawned); }
				else { Spawned->Destroy(); }
			}
		}
	}
}

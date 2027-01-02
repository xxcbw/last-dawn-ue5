#include "Combat/LDBossCharacter.h"
#include "Combat/LDCombatData.h"
#include "Combat/LDDamageReceiverComponent.h"
#include "Combat/LDInfectedSpeciesComponent.h"
#include "Combat/LDProjectile.h"
#include "LDSurvivalComponent.h"
#include "LDObjectPool.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "Kismet/GameplayStatics.h"
#include "Engine/World.h"
#include "TimerManager.h"
#include "EngineUtils.h"
#include "World/LDBloodMoonManager.h"

ALDBossCharacter::ALDBossCharacter()
{
	PrimaryActorTick.bCanEverTick = true;
	PrimaryActorTick.TickInterval = 0.2f; // 降频：阶段/技能冷却不需要逐帧
	Receiver = CreateDefaultSubobject<ULDDamageReceiverComponent>(TEXT("DamageReceiver"));
}

void ALDBossCharacter::BeginPlay()
{
	Super::BeginPlay();
	if (Data) ResetForRaid();
}

void ALDBossCharacter::ResetForRaid()
{
	if (!Data) return;
	bDefeatedFired = false;
	bCharging = false;
	PendingSkill = NAME_None;
	GetWorldTimerManager().ClearTimer(SkillTimer);

	if (Survival)
	{
		// 难度血量倍率注入点（Boss 同吃倍率，与伤害倍率含
		// Boss 口径一致）：数据表值为未缩放基准，MaxHealth =
		// 基准 × 当前难度倍率（标准档 1.0 恒等）并回满；
		// ResetForRaid 重跑只按基准重算，不叠乘。血条广播读
		// Survival->MaxHealth，自动显示缩放后上限。
		ApplyBaseMaxHealthForNewLife(Data->MaxHealth);
		Survival->FoodDecayPerSec = 0.f; // Boss 不吃生存衰减，血量只由战斗决定
		Survival->WaterDecayPerSec = 0.f;
	}
	AttackRange = Data->AttackRange;
	AttackCooldown = Data->AttackCooldown;
	SetActorScale3D(FVector(Data->ModelScale));

	if (Receiver)
	{
		Receiver->HeadWeaknessMultiplier = Data->HeadWeaknessMultiplier;
		Receiver->Resistances = Data->Resistances;
		Receiver->StaggerThreshold = Data->StaggerThreshold;
		Receiver->KnockbackResistance = Data->KnockbackResistance;
		Receiver->LootTable = Data->LootTable;
		Receiver->ObjectPool = ObjectPool;
		Receiver->ResetForPool();
	}
	ResetKillTrackingForPool(); // 新一条命清任务击杀参与记录

	CurrentPhaseIndex = 0;
	ApplyPhase(0, false);
	BroadcastHealthIfChanged(true); // 回满血强制广播，血条 HUD 立即拉满
	NextSkillTime = GetWorld()->GetTimeSeconds() + 4.f; // 出场 4 秒后才放第一个技能
}

float ALDBossCharacter::GetBossHealth() const
{
	return Survival ? FMath::Max(Survival->Health, 0.f) : 0.f;
}

float ALDBossCharacter::GetBossMaxHealth() const
{
	return Survival ? FMath::Max(Survival->MaxHealth, 0.f) : 0.f;
}

float ALDBossCharacter::GetBossHealthFraction() const
{
	const float Max = GetBossMaxHealth();
	return Max > 0.f ? FMath::Clamp(GetBossHealth() / Max, 0.f, 1.f) : 0.f;
}

FText ALDBossCharacter::GetBossDisplayName() const
{
	if (Data && !Data->DisplayName.IsEmpty())
	{
		return Data->DisplayName;
	}
	return FText::FromString(TEXT("首领级感染者"));
}

int32 ALDBossCharacter::GetTotalPhases() const
{
	return Data ? Data->Phases.Num() : 0;
}

void ALDBossCharacter::BroadcastHealthIfChanged(bool bForce)
{
	const float Health = GetBossHealth();
	const float MaxHealth = GetBossMaxHealth();
	// 脏比较防重复：血量/上限都没动（0.01 内视为没动，挡浮点毛刺）
	// 且非强制时不广播，Tick 每 0.2s 查一次也零噪音。
	if (!bForce
		&& FMath::Abs(Health - LastBroadcastHealth) <= 0.01f
		&& FMath::Abs(MaxHealth - LastBroadcastMaxHealth) <= 0.01f)
	{
		return;
	}
	LastBroadcastHealth = Health;
	LastBroadcastMaxHealth = MaxHealth;
	OnHealthChanged.Broadcast(Health, MaxHealth);
}

void ALDBossCharacter::ApplyPhase(int32 PhaseIndex, bool bSummonOnEnter)
{
	if (!Data || !Data->Phases.IsValidIndex(PhaseIndex)) return;
	const FLDBossPhaseConfig& Phase = Data->Phases[PhaseIndex];
	GetCharacterMovement()->MaxWalkSpeed = Data->MoveSpeed * Phase.MoveSpeedMultiplier;
	AttackDamage = Data->AttackDamage * Phase.DamageMultiplier;
	OnPhaseChanged.Broadcast(PhaseIndex, Data->Phases.Num());
	if (bSummonOnEnter && Phase.SummonOnEnter > 0)
	{
		// 阶段切换召唤（数量在配置里，防同屏爆炸）
		const int32 SavedCount = Data->SummonCountPerCast;
		Data->SummonCountPerCast = Phase.SummonOnEnter;
		SkillSummon();
		Data->SummonCountPerCast = SavedCount;
	}
}

void ALDBossCharacter::Tick(float DeltaSeconds)
{
	Super::Tick(DeltaSeconds);
	if (!Data || !Survival) return;

	// 血量增量广播（扣血结算在受击/生存组件，本类 Tick 脏比较转发；
	// 含死亡归零这一拍，血条先见 0 再见 OnBossDefeated 隐藏）。
	BroadcastHealthIfChanged();

	if (!Survival->IsAlive())
	{
		if (!bDefeatedFired)
		{
			bDefeatedFired = true;
			GetWorldTimerManager().ClearTimer(SkillTimer);
			OnBossDefeated.Broadcast(); // 奖励/剧情由游戏模式监听；尸体回池归夜袭管理器
		}
		return;
	}
	if (Receiver && Receiver->IsStaggered()) return; // 硬直打断技能节奏

	// 阶段切换：血量比例跌破下一阶段阈值（可连跳，逐段触发召唤）
	const float Fraction = Survival->MaxHealth > 0.f ? Survival->Health / Survival->MaxHealth : 0.f;
	while (CurrentPhaseIndex + 1 < Data->Phases.Num() &&
	       Fraction <= Data->Phases[CurrentPhaseIndex + 1].HealthFractionThreshold)
	{
		++CurrentPhaseIndex;
		ApplyPhase(CurrentPhaseIndex, true);
	}

	if (bCharging)
	{
		UpdateCharge();
		return;
	}

	const float Now = GetWorld()->GetTimeSeconds();
	if (PendingSkill.IsNone() && Now >= NextSkillTime)
	{
		TryCastSkill();
	}
}

void ALDBossCharacter::TryCastSkill()
{
	if (!Data->Phases.IsValidIndex(CurrentPhaseIndex)) return;
	const FLDBossPhaseConfig& Phase = Data->Phases[CurrentPhaseIndex];
	ACharacter* Player = UGameplayStatics::GetPlayerCharacter(this, 0);
	if (!Player || Phase.UnlockedSkills.Num() == 0) return;

	const float Dist = FVector::Dist(GetActorLocation(), Player->GetActorLocation());
	// 按距离选技能：贴身重击、中距冲锋/召唤、远距弹幕/召唤；无合适技能则随机一个已解锁的
	FName Chosen = NAME_None;
	auto Has = [&Phase](const TCHAR* Name) { return Phase.UnlockedSkills.Contains(FName(Name)); };
	if (Dist <= Data->SlamRadius && Has(TEXT("Slam"))) Chosen = TEXT("Slam");
	else if (Dist > 700.f && Dist <= 2200.f && Has(TEXT("Charge"))) Chosen = TEXT("Charge");
	else if (Dist > 1600.f && Has(TEXT("SpitBarrage"))) Chosen = TEXT("SpitBarrage");
	else if (Has(TEXT("Summon"))) Chosen = TEXT("Summon");
	if (Chosen.IsNone())
	{
		Chosen = Phase.UnlockedSkills[FMath::RandRange(0, Phase.UnlockedSkills.Num() - 1)];
	}

	// 前摇预警：先广播给表现层（预警圈/音效），延迟后真正结算，给玩家走位窗口
	PendingSkill = Chosen;
	OnSkillTelegraph.Broadcast(Chosen);
	FTimerDelegate Delegate;
	Delegate.BindUObject(this, &ALDBossCharacter::ExecuteSkill, Chosen);
	GetWorldTimerManager().SetTimer(SkillTimer, Delegate, FMath::Max(Data->SkillTelegraphSeconds, 0.05f), false);

	const float Interval = Phase.SkillInterval * FMath::FRandRange(0.75f, 1.25f);
	NextSkillTime = GetWorld()->GetTimeSeconds() + Interval;
}

void ALDBossCharacter::ExecuteSkill(FName SkillName)
{
	PendingSkill = NAME_None;
	if (!Survival || !Survival->IsAlive()) return;
	if (SkillName == TEXT("Charge")) SkillCharge();
	else if (SkillName == TEXT("Slam")) SkillSlam();
	else if (SkillName == TEXT("Summon")) SkillSummon();
	else if (SkillName == TEXT("SpitBarrage")) SkillSpitBarrage();
}

void ALDBossCharacter::SkillCharge()
{
	bCharging = true;
	bChargeHitDone = false;
	ChargeEndTime = GetWorld()->GetTimeSeconds() + 2.4f;
	const FLDBossPhaseConfig& Phase = Data->Phases[CurrentPhaseIndex];
	GetCharacterMovement()->MaxWalkSpeed = Data->MoveSpeed * Phase.MoveSpeedMultiplier * Data->ChargeSpeedMultiplier;
	// 朝向由现有 AI 追击驱动（冲锋期间 AI 仍 MoveTo 玩家），此处只加速+撞击判定
}

void ALDBossCharacter::UpdateCharge()
{
	ACharacter* Player = UGameplayStatics::GetPlayerCharacter(this, 0);
	const float Now = GetWorld()->GetTimeSeconds();
	if (Player && !bChargeHitDone &&
		FVector::Dist(GetActorLocation(), Player->GetActorLocation()) <= AttackRange * 1.4f)
	{
		bChargeHitDone = true;
		if (ULDDamageReceiverComponent* PlayerReceiver = Player->FindComponentByClass<ULDDamageReceiverComponent>())
		{
			FLDDamageInfo Info;
			Info.BaseDamage = Data->ChargeDamage;
			Info.DamageType = ELDDamageType::Melee;
			Info.KnockbackImpulse = 900.f;
			Info.HitDirection = (Player->GetActorLocation() - GetActorLocation()).GetSafeNormal();
			Info.Instigator = this;
			PlayerReceiver->ApplyDamageInfo(Info);
		}
		else
		{
			// 玩家无受击组件时直扣兜底（带来源，死因写首领级感染者）
			FLDDamageInfo Info;
			Info.BaseDamage = Data->ChargeDamage;
			Info.DamageType = ELDDamageType::Melee;
			Info.Instigator = this;
			ULDDamageReceiverComponent::ApplyDamageWithoutReceiver(Player, Info);
		}
	}
	if (Now >= ChargeEndTime || bChargeHitDone)
	{
		bCharging = false;
		ApplyPhase(CurrentPhaseIndex, false); // 恢复阶段移速
	}
}

void ALDBossCharacter::SkillSlam()
{
	ACharacter* Player = UGameplayStatics::GetPlayerCharacter(this, 0);
	if (!Player) return;
	if (FVector::Dist(GetActorLocation(), Player->GetActorLocation()) > Data->SlamRadius) return; // 躲开了
	if (ULDDamageReceiverComponent* PlayerReceiver = Player->FindComponentByClass<ULDDamageReceiverComponent>())
	{
		FLDDamageInfo Info;
		Info.BaseDamage = Data->SlamDamage;
		Info.DamageType = ELDDamageType::Melee;
		Info.KnockbackImpulse = 650.f;
		Info.HitDirection = (Player->GetActorLocation() - GetActorLocation()).GetSafeNormal();
		Info.Instigator = this;
		PlayerReceiver->ApplyDamageInfo(Info);
	}
	else
	{
		// 玩家无受击组件时直扣兜底（带来源，死因写首领级感染者）
		FLDDamageInfo Info;
		Info.BaseDamage = Data->SlamDamage;
		Info.DamageType = ELDDamageType::Melee;
		Info.Instigator = this;
		ULDDamageReceiverComponent::ApplyDamageWithoutReceiver(Player, Info);
	}
}

void ALDBossCharacter::SkillSummon()
{
	if (!SummonClass || !SummonSpeciesData) return;
	// 血月管理器只在施法时解析一次（弱指针缓存、失效 5s 节流
	// 重发现，口径同刷怪导演/夜袭管理器）；拿不到（关卡无
	// 管理器/尚未生成）时下方恒非精英、安全跳过不崩。Boss
	// 本体永不精英由 SetEliteForNewLife 内强制，此处只给召唤
	// 小怪掷骰，Boss 自身不参与。
	if (!BloodMoon.IsValid() && GetWorld())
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
	ALDBloodMoonManager* BloodMoonManager = BloodMoon.Get();
	for (int32 i = 0; i < Data->SummonCountPerCast; ++i)
	{
		const float Angle = (2.f * PI * i) / FMath::Max(Data->SummonCountPerCast, 1);
		const FVector Location = GetActorLocation() +
			FVector(FMath::Cos(Angle), FMath::Sin(Angle), 0.f) * 420.f + FVector(0.f, 0.f, 50.f);
		const FTransform Transform(FRotator::ZeroRotator, Location);
		AActor* Actor = ObjectPool ? ObjectPool->Acquire(SummonClass, Transform)
		                           : GetWorld()->SpawnActor<AActor>(SummonClass, Transform);
		if (ALDInfectedCharacter* Minion = Cast<ALDInfectedCharacter>(Actor))
		{
			if (ULDInfectedSpeciesComponent* Species = Minion->FindComponentByClass<ULDInfectedSpeciesComponent>())
			{
				Species->ObjectPool = ObjectPool;
				Species->ApplySpecies(SummonSpeciesData, true);
			}
			// 血月精英选种（插入点口径见 Docs/BloodMoon.md）：
			// ApplySpecies 之后、ResetHealthForNewLife 之前，与
			// 刷怪导演同掷骰率（第 1 轮 25%、逐轮 +2%、封顶
			// 35%，GetEliteChance01 内封顶），仅血月夜进行中
			// 掷骰，非血月夜/无管理器恒非精英。每只小怪每条命
			// 必调 setter（哪怕结果为否），防池中上一条命精英
			// 残留；召唤类误填 Boss 蓝图时 setter 内强制非精英。
			const bool bElite = BloodMoonManager
				&& BloodMoonManager->IsBloodMoonActive()
				&& FMath::FRand() < BloodMoonManager->GetEliteChance01();
			Minion->SetEliteForNewLife(bElite);
			if (Minion->Survival)
			{
				// 健康重置统一在选种后：种类路径 ApplySpecies 内
				// 已按种类基准回满一次，此处按「种类基准 × 难度
				// × 精英倍率」绝对赋值再回满，精英血量才生效
				// （池复用不叠乘）；无种类组件兜底同走此路。
				Minion->ResetHealthForNewLife();
			}
		}
	}
	// 注：召唤小怪不计入夜袭管理器 AliveCount（管理器巡检不到），
	// 同屏上限靠 SummonCountPerCast 配置控制；正式版建议管理器提供 RegisterExternal 接口，见 README。
}

void ALDBossCharacter::SkillSpitBarrage()
{
	ACharacter* Player = UGameplayStatics::GetPlayerCharacter(this, 0);
	if (!Player || !SpitProjectileClass) return;
	const FVector Start = GetActorLocation() + FVector(0.f, 0.f, 120.f);
	for (int32 i = 0; i < Data->SpitBarrageCount; ++i)
	{
		// 扇形散布覆盖玩家走位空间（单发全瞄准太容易躲）
		const float SpreadAngle = FMath::DegreesToRadians(FMath::FRandRange(-14.f, 14.f));
		FVector Direction = (Player->GetActorLocation() - Start).GetSafeNormal();
		Direction = Direction.RotateAngleAxis(FMath::RadiansToDegrees(SpreadAngle), FVector::UpVector);
		Direction.Z += FMath::FRandRange(0.18f, 0.34f); // 抛物线抬升
		Direction = Direction.GetSafeNormal();

		FLDProjectileConfig Config;
		Config.Damage.BaseDamage = Data->SpitDamage;
		Config.Damage.DamageType = ELDDamageType::Spit;
		Config.Damage.DamagePerSecond = 4.f;
		Config.Damage.DamageDuration = 4.f;
		Config.Damage.Instigator = this;
		Config.Speed = 1500.f;
		Config.GravityScale = 1.f;
		Config.LifetimeSeconds = 4.f;
		Config.SplashRadius = 240.f;

		const FTransform Transform(Direction.Rotation(), Start);
		AActor* Actor = ObjectPool ? ObjectPool->Acquire(SpitProjectileClass, Transform)
		                           : GetWorld()->SpawnActor<AActor>(SpitProjectileClass, Transform);
		if (ALDProjectile* Spit = Cast<ALDProjectile>(Actor))
		{
			Spit->Launch(Direction, Config, this, ObjectPool);
		}
	}
}

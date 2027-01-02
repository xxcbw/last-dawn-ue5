#include "Combat/LDDamageReceiverComponent.h"
#include "Audio/LDAudioManager.h"
#include "Combat/LDLootDrop.h"
#include "Combat/LDBossCharacter.h"
#include "Combat/LDInfectedSpeciesComponent.h"
#include "LDInfectedCharacter.h"
#include "LDPlayerCharacter.h"
#include "LDSurvivalComponent.h"
#include "LDObjectPool.h"
#include "Systems/LDEquipmentComponent.h"
#include "Systems/LDDogGearComponent.h" // 犬背心减伤（拥有者带犬装备组件时）
#include "Systems/LDInfectionComponent.h"
#include "Systems/LDWoundComponent.h"
#include "Systems/LDDifficultySettings.h"
#include "World/LDMotorcycle.h" // 车祸死因分类（仅 cpp 引用防循环）
#include "GameFramework/Character.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "Engine/World.h"
#include "TimerManager.h"

ULDDamageReceiverComponent::ULDDamageReceiverComponent()
{
	PrimaryComponentTick.bCanEverTick = false; // 无 Tick：DoT/硬直全走定时器，省手机功耗
}

void ULDDamageReceiverComponent::BeginPlay()
{
	Super::BeginPlay();
	if (AActor* Owner = GetOwner())
	{
		Survival = Owner->FindComponentByClass<ULDSurvivalComponent>();
	}
	FallbackHealth = FallbackMaxHealth;
}

bool ULDDamageReceiverComponent::IsAlive() const
{
	if (bDead) return false;
	return Survival ? Survival->IsAlive() : FallbackHealth > 0.f;
}

float ULDDamageReceiverComponent::GetHealthFraction() const
{
	if (Survival && Survival->MaxHealth > 0.f)
	{
		return FMath::Clamp(Survival->Health / Survival->MaxHealth, 0.f, 1.f);
	}
	return FallbackMaxHealth > 0.f ? FMath::Clamp(FallbackHealth / FallbackMaxHealth, 0.f, 1.f) : 0.f;
}

float ULDDamageReceiverComponent::ApplyDamageInfo(const FLDDamageInfo& Info)
{
	if (!IsAlive() || Info.BaseDamage <= 0.f) return 0.f;
	const float Now = GetWorld() ? GetWorld()->GetTimeSeconds() : 0.f;
	LastInstigator = Info.Instigator;

	// 1) 倍率结算：部位弱点 × 武器爆头 × 类型抗性
	float Multiplier = 1.f;
	if (Info.HitZone == ELDHitZone::Head)
	{
		Multiplier *= HeadWeaknessMultiplier * FMath::Max(Info.HeadshotMultiplier, 0.f);
	}
	else if (Info.HitZone == ELDHitZone::Limb)
	{
		Multiplier *= LimbMultiplier;
	}
	if (const float* Resistance = Resistances.Find(Info.DamageType))
	{
		Multiplier *= FMath::Max(*Resistance, 0.f);
	}
	float FinalDamage = Info.BaseDamage * Multiplier;
	// 难度倍率：只缩放感染者（含 Boss 子类）打玩家这一向——玩家
	// 武器打感染者、感染者互殴、陷阱/环境伤害都不吃难度。标准档
	// 倍率 1.0 恒等，行为与接入前一致。DoT 跳伤 Instigator 为
	// LastInstigator（感染者），同样经此缩放，切档对进行中的
	// 毒液下一次跳伤即生效（切换即时生效口径）。
	if (Cast<ALDPlayerCharacter>(GetOwner())
		&& Cast<ALDInfectedCharacter>(Info.Instigator))
	{
		FinalDamage *= ULDDifficultySettings::GetInfectedDamageMultiplier();
	}
	// 护甲减伤（2026-12-31 装备线）：只对带装备组件的受击者（主角）
	// 生效，DoT 跳伤不吃护甲；耐久按减伤前伤害在扣血后损耗。
	// 电击（ELDDamageType::Electric，电网围栏）同样吃护甲：此前围栏
	// 暂用 Environment 时即如此，本次只加类型标记不改数值，不引入
	// 穿甲/部分穿甲；将来要调电击强度走 Resistances[Electric] 抗性
	// 条目（当前无任何默认条目，倍率 1.0），或在此处显式加穿甲分支。
	// 坠落伤不吃护甲减伤、也不损耗护甲耐久：板甲垫不住落差，
	// 致命高度口径不随装备漂移（骨折概率的护甲折算在伤势
	// 组件内另算，减半口径不变）。部位倍率照常——主角落地
	// 结算填 Body（倍率 1），不借 Limb 的 0.6 打折。
	const bool bFallDamage = Info.DamageType == ELDDamageType::Fall;
	ULDEquipmentComponent* Armor = (!Info.bIsDotTick && !bFallDamage && GetOwner())
		? GetOwner()->FindComponentByClass<ULDEquipmentComponent>() : nullptr;
	const float PreArmorDamage = FinalDamage;
	if (Armor)
	{
		FinalDamage = Armor->MitigateDamage(FinalDamage);
	}
	// 犬背心减伤（2027-01-01 集成批）：拥有者带犬装备组件
	// （伙伴犬）时折算，DoT 跳伤/坠落不吃（同护甲口径）；
	// 耐久按入射伤害在扣血后损耗（见下方 Armor 并列处）。
	ULDDogGearComponent* DogGear = (!Info.bIsDotTick && !bFallDamage && GetOwner())
		? GetOwner()->FindComponentByClass<ULDDogGearComponent>() : nullptr;
	const float PreVestDamage = FinalDamage;
	if (DogGear)
	{
		FinalDamage = DogGear->MitigateDogDamage(FinalDamage);
	}
	if (FinalDamage <= 0.f) return 0.f; // 完全抗性（如喷吐者免疫毒液）

	// 任务击杀参与记录：必须在扣血前记——致命一击会在下方扣血时
	// 同步广播生存组件 OnDeath，感染者在那一刻就要判定是不是玩家
	// 参与的击杀。完全抗性（FinalDamage=0）不算参与，已在上方返回。
	// DoT 跳伤的 Instigator 是 LastInstigator，同样经此刷新参与窗口。
	if (ALDInfectedCharacter* Infected = Cast<ALDInfectedCharacter>(GetOwner()))
	{
		Infected->NoteDamageInstigator(Info.Instigator);
	}

	// 2) 扣血：优先转发给现有生存组件（血条/死亡广播口径不变）。
	// DoT 跳伤静默扣血：玩家受伤音效只在初次命中时播（见 FLDDamageInfo）。
	// 带来源扣血：致命一击同步广播 OnDeath 前来源已落账，死亡界面
	// 读到的死因就是这一击（DoT 跳伤 Instigator 为 LastInstigator，
	// 毒液跳死同样归因到喷吐者/Boss）。
	if (Survival)
	{
		ELDDamageSource Source;
		FString SourceDetail;
		ClassifyDamageSource(Info, Source, SourceDetail);
		Survival->ApplyDamageFromSource(FinalDamage,
			/*bAudibleHurt=*/!Info.bIsDotTick, Source, SourceDetail);
	}
	else
	{
		FallbackHealth = FMath::Clamp(FallbackHealth - FinalDamage, 0.f, FallbackMaxHealth);
	}
	if (Armor)
	{
		Armor->ApplyHitDurabilityLoss(PreArmorDamage);
	}
	if (DogGear)
	{
		DogGear->ApplyHitDurabilityLoss(PreVestDamage);
	}
	// 感染累积：感染者（含 Boss 子类）非 DoT 命中玩家才累积，
	// DoT 跳伤不重复累积；护甲完全挡下（FinalDamage<=0）已在上方返回
	if (!Info.bIsDotTick && GetOwner()
		&& Cast<ALDPlayerCharacter>(GetOwner())
		&& Cast<ALDInfectedCharacter>(Info.Instigator))
	{
		if (ULDInfectionComponent* Infection =
				GetOwner()->FindComponentByClass<ULDInfectionComponent>())
		{
			Infection->NotifyInfectedHit();
		}
	}
	// 伤势判定（出血/重击骨折）：与感染累积并列，非 DoT 跳伤
	// 且拥有者是玩家才掷骰；不要求攻击者是感染者（陷阱/爆炸/
	// 环境伤同样可致出血骨折，概率表按 DamageType 区分）。
	// 护甲完全挡下已在上方 FinalDamage<=0 返回，不判定。
	if (!Info.bIsDotTick && GetOwner()
		&& Cast<ALDPlayerCharacter>(GetOwner()))
	{
		if (ULDWoundComponent* Wound =
				GetOwner()->FindComponentByClass<ULDWoundComponent>())
		{
			Wound->NotifyHitTaken(FinalDamage, Info.DamageType, Info.HitZone);
		}
	}

	// 3) 受击表现节流广播（霰弹/连发时不刷爆动画与音效）
	if (Now - LastReactionTime >= HitReactionMinInterval)
	{
		LastReactionTime = Now;
		OnDamaged.Broadcast(FinalDamage, Info);

		// 战斗命中音效的唯一权威落点：近战/远程/投射物/Boss/种类技能
		// 全部汇到 ApplyDamageInfo 结算，在这里播一次即覆盖全部路径，
		// 不在各武器处重复接（防近战+远程双播）。与受击广播共用同一
		// 节流窗，管理器侧另有 80ms 节流/40m 距离裁剪/并发上限。
		// 例外：目标是玩家时不播命中声——玩家挨打走生存组件的
		// PlayPlayerHurt，两声叠一起只会糊；DoT 跳伤同样不播（初次
		// 命中已播）。完全抗性/已死在上方已返回，不会误播。
		if (!Info.bIsDotTick && GetOwner()
			&& !Cast<ALDPlayerCharacter>(GetOwner()))
		{
			if (ULDAudioManager* Audio = ULDAudioManager::Get(this))
			{
				// 武器路径填了命中点就用命中点定位；Boss/种类技能
				// 未填（零向量）时退回目标位置。
				const FVector HitLoc = Info.HitLocation.IsNearlyZero()
					? GetOwner()->GetActorLocation() : Info.HitLocation;
				Audio->PlayCombatHit(HitLoc);
			}
		}
	}

	// 4) 击退：水平推出 + 少量上抛；抗性高（坦克/Boss）几乎推不动
	if (Info.KnockbackImpulse > 0.f && KnockbackResistance < 1.f)
	{
		if (ACharacter* Character = Cast<ACharacter>(GetOwner()))
		{
			FVector Dir = Info.HitDirection;
			Dir.Z = 0.f;
			if (!Dir.IsNearlyZero())
			{
				const float Impulse = Info.KnockbackImpulse * (1.f - KnockbackResistance);
				Character->LaunchCharacter(Dir.GetSafeNormal() * Impulse + FVector(0.f, 0.f, Impulse * 0.25f), true, false);
			}
		}
	}

	// 5) 硬直累积（带衰减）：达阈值触发硬直，打断攻击/冲锋由 AI 侧查 IsStaggered()
	if (Info.StaggerPower > 0.f && !bStaggered)
	{
		const float Elapsed = FMath::Max(Now - LastStaggerHitTime, 0.f);
		StaggerAccumulated = FMath::Max(StaggerAccumulated - StaggerDecayPerSec * Elapsed, 0.f);
		LastStaggerHitTime = Now;
		StaggerAccumulated += Info.StaggerPower;
		if (StaggerAccumulated >= StaggerThreshold)
		{
			StaggerAccumulated = 0.f;
			bStaggered = true;
			OnStagger.Broadcast();
			if (ACharacter* Character = Cast<ACharacter>(GetOwner()))
			{
				Character->GetCharacterMovement()->StopMovementImmediately();
			}
			GetWorld()->GetTimerManager().SetTimer(StaggerTimer, this, &ULDDamageReceiverComponent::EndStagger, StaggerDuration, false);
		}
	}

	// 6) DoT（喷吐毒液等）：只留最强一份，0.5s 跳一次
	if (Info.DamagePerSecond > 0.f && Info.DamageDuration > 0.f && Info.DamagePerSecond >= DotPerSecond)
	{
		DotPerSecond = Info.DamagePerSecond;
		DotRemaining = Info.DamageDuration;
		GetWorld()->GetTimerManager().SetTimer(DotTimer, this, &ULDDamageReceiverComponent::DotTick, 0.5f, true);
	}

	// 7) 死亡判定（生存组件的 OnDeath 照常广播，本组件补掉落与战斗死亡广播）
	if (!IsAlive())
	{
		HandleDeath(Info.Instigator);
	}
	return FinalDamage;
}

FString ULDDamageReceiverComponent::InfectedDisplayName(AActor* Instigator)
{
	if (Cast<ALDBossCharacter>(Instigator))
	{
		return TEXT("首领级感染者");
	}
	const ALDInfectedCharacter* Infected = Cast<ALDInfectedCharacter>(Instigator);
	if (!Infected)
	{
		return FString();
	}
	// 血月精英前缀（bIsElite 标记，Boss 已在上方返回、永不精英）：
	// 死因/毒液明细据此与普通感染者区分，如「血月精英疾跑者」。
	const TCHAR* ElitePrefix = Infected->IsElite() ? TEXT("血月精英") : TEXT("");
	// 无种类组件的普通感染者只写「感染者」；有种类写种类名，
	// 种类组件标记夜里时加前缀。夜袭刷出个体与野外夜行感染者
	// 无标记可区分，故不写「夜袭」冒充（见 LDSurvivalComponent.h）。
	const ULDInfectedSpeciesComponent* Species =
		Instigator->FindComponentByClass<ULDInfectedSpeciesComponent>();
	if (!Species)
	{
		return FString::Printf(TEXT("%s感染者"), ElitePrefix);
	}
	const TCHAR* SpeciesName = TEXT("感染者");
	switch (Species->GetSpecies())
	{
	case ELDInfectedSpecies::Runner:       SpeciesName = TEXT("疾跑者"); break;
	case ELDInfectedSpecies::Tank:         SpeciesName = TEXT("坦克感染者"); break;
	case ELDInfectedSpecies::Spitter:      SpeciesName = TEXT("喷吐者"); break;
	case ELDInfectedSpecies::NightStalker: SpeciesName = TEXT("夜行者"); break;
	case ELDInfectedSpecies::Common:
	default:                               SpeciesName = TEXT("感染者"); break;
	}
	// 精英只在血月夜刷出，不再叠「夜里的」前缀，避免文案冗长；
	// 非精英夜行个体保持原「夜里的…」口径不变。
	if (Infected->IsElite())
	{
		return FString::Printf(TEXT("%s%s"), ElitePrefix, SpeciesName);
	}
	return Species->bIsNight
		? FString::Printf(TEXT("夜里的%s"), SpeciesName)
		: FString(SpeciesName);
}

void ULDDamageReceiverComponent::ClassifyDamageSource(
	const FLDDamageInfo& Info, ELDDamageSource& OutSource, FString& OutDetail)
{
	OutSource = ELDDamageSource::Unknown;
	OutDetail.Empty();
	const FString InfectedName = InfectedDisplayName(Info.Instigator);
	const bool bFromBoss = Cast<ALDBossCharacter>(Info.Instigator) != nullptr;

	// 毒液优先于攻击者身份：喷吐/毒液 DoT 跳死，死因写毒液
	// （明细带攻击者，如「夜里的喷吐者的毒液」）。
	if (Info.DamageType == ELDDamageType::Spit)
	{
		OutSource = ELDDamageSource::Poison;
		OutDetail = InfectedName.IsEmpty()
			? FString(TEXT("毒液"))
			: FString::Printf(TEXT("%s的毒液"), *InfectedName);
		return;
	}
	if (bFromBoss)
	{
		OutSource = ELDDamageSource::Boss;
		OutDetail = InfectedName;
		return;
	}
	// 血月精英单设来源（明细已带「血月精英」前缀，见
	// InfectedDisplayName）；精英喷吐者毒液已在上方归 Poison，
	// 明细同样带精英前缀。Boss 永不精英，与上一分支不重叠。
	const ALDInfectedCharacter* Infected =
		Cast<ALDInfectedCharacter>(Info.Instigator);
	if (Infected && Infected->IsElite())
	{
		OutSource = ELDDamageSource::EliteInfected;
		OutDetail = InfectedName;
		return;
	}
	if (!InfectedName.IsEmpty())
	{
		OutSource = ELDDamageSource::Infected;
		OutDetail = InfectedName;
		return;
	}
	// 坠落单设来源（Instigator 为空，须在下方无攻击者
	// Unknown 判定之前）：死因写坠落，不与陷阱等环境伤混。
	if (Info.DamageType == ELDDamageType::Fall)
	{
		OutSource = ELDDamageSource::Fall;
		OutDetail = TEXT("坠落");
		return;
	}
	if (Info.DamageType == ELDDamageType::Environment)
	{
		// 骑乘碰撞 Instigator 记摩托本体：死因单设车祸，不与
		// 陷阱等环境伤混（摩托坠落走 Fall 类型不进此分支）
		if (Cast<ALDMotorcycle>(Info.Instigator))
		{
			OutSource = ELDDamageSource::MotorcycleCrash;
			OutDetail = TEXT("摩托车祸");
			return;
		}
		OutSource = ELDDamageSource::Environment;
		return;
	}
	if (!Info.Instigator)
	{
		return; // 无攻击者又非环境：如实 Unknown，不编造
	}
	OutSource = ELDDamageSource::Weapon;
	switch (Info.DamageType)
	{
	case ELDDamageType::Bullet:    OutDetail = TEXT("子弹"); break;
	case ELDDamageType::Arrow:     OutDetail = TEXT("箭矢"); break;
	case ELDDamageType::Explosive: OutDetail = TEXT("爆炸"); break;
	case ELDDamageType::Fire:      OutDetail = TEXT("火焰"); break;
	// 电网围栏电击（Instigator 为围栏本体）：死因写「电击夺走了
	// 你的命」，不落 default 误报近战武器
	case ELDDamageType::Electric:  OutDetail = TEXT("电击"); break;
	case ELDDamageType::Melee:
	default:                       OutDetail = TEXT("近战武器"); break;
	}
}

bool ULDDamageReceiverComponent::ApplyDamageWithoutReceiver(
	AActor* Target, const FLDDamageInfo& Info)
{
	if (!Target || Info.BaseDamage <= 0.f) return false;
	ULDSurvivalComponent* TargetSurvival =
		Target->FindComponentByClass<ULDSurvivalComponent>();
	if (!TargetSurvival || !TargetSurvival->IsAlive()) return false;

	ELDDamageSource Source;
	FString SourceDetail;
	ClassifyDamageSource(Info, Source, SourceDetail);
	// 难度倍率与 ApplyDamageInfo 同口径：只缩放感染者（含 Boss）
	// 打玩家，标准档 1.0 恒等。无受击组件直扣路径（种类/Boss
	// 技能兜底）不漏缩放。
	float FinalDamage = Info.BaseDamage;
	if (Cast<ALDPlayerCharacter>(Target)
		&& Cast<ALDInfectedCharacter>(Info.Instigator))
	{
		FinalDamage *= ULDDifficultySettings::GetInfectedDamageMultiplier();
	}
	// 犬背心减伤同 ApplyDamageInfo 口径（直扣兜底路径不漏）
	ULDDogGearComponent* DogGear = (!Info.bIsDotTick
		&& Info.DamageType != ELDDamageType::Fall)
		? Target->FindComponentByClass<ULDDogGearComponent>() : nullptr;
	const float PreVestDamage = FinalDamage;
	if (DogGear)
	{
		FinalDamage = DogGear->MitigateDogDamage(FinalDamage);
	}
	TargetSurvival->ApplyDamageFromSource(FinalDamage,
		/*bAudibleHurt=*/!Info.bIsDotTick, Source, SourceDetail);

	if (DogGear)
	{
		DogGear->ApplyHitDurabilityLoss(PreVestDamage);
	}
	// 伤势判定同 ApplyDamageInfo 口径：直扣路径目标是玩家
	// 且非 DoT 跳伤才掷出血/骨折骰，防种类/Boss 技能兜底
	// 绕过伤势系统。
	if (!Info.bIsDotTick && Cast<ALDPlayerCharacter>(Target))
	{
		if (ULDWoundComponent* Wound =
				Target->FindComponentByClass<ULDWoundComponent>())
		{
			Wound->NotifyHitTaken(FinalDamage, Info.DamageType, Info.HitZone);
		}
	}

	// 武器命中音效补齐旧直扣分支（此前未接，见 Audio/README）：
	// 与 ApplyDamageInfo 同口径——目标是玩家不播（走 PlayPlayerHurt）、
	// DoT 跳伤不播；节流/距离裁剪/无资产静默由音频管理器负责。
	if (!Info.bIsDotTick && !Cast<ALDPlayerCharacter>(Target))
	{
		if (ULDAudioManager* Audio = ULDAudioManager::Get(Target))
		{
			const FVector HitLoc = Info.HitLocation.IsNearlyZero()
				? Target->GetActorLocation() : Info.HitLocation;
			Audio->PlayCombatHit(HitLoc);
		}
	}
	return true;
}

void ULDDamageReceiverComponent::DotTick()
{
	if (!IsAlive() || DotRemaining <= 0.f)
	{
		DotPerSecond = 0.f;
		GetWorld()->GetTimerManager().ClearTimer(DotTimer);
		return;
	}
	DotRemaining -= 0.5f;
	FLDDamageInfo DotInfo;
	DotInfo.BaseDamage = DotPerSecond * 0.5f;
	DotInfo.DamageType = ELDDamageType::Spit;
	DotInfo.Instigator = LastInstigator;
	DotInfo.bIsDotTick = true; // 跳伤不播命中/受伤音效（见 FLDDamageInfo）
	ApplyDamageInfo(DotInfo); // 注：DoT 的 DamagePerSecond 为 0，不会递归续毒
}

void ULDDamageReceiverComponent::EndStagger()
{
	bStaggered = false;
}

void ULDDamageReceiverComponent::HandleDeath(AActor* Killer)
{
	if (bDead) return;
	bDead = true;
	GetWorld()->GetTimerManager().ClearTimer(DotTimer);
	GetWorld()->GetTimerManager().ClearTimer(StaggerTimer);
	bStaggered = false;
	SpawnLoot();
	OnCombatDeath.Broadcast(Killer);
	// 尸体处理（倒地动画/延迟回池）由夜袭管理器或蓝图监听 OnCombatDeath 决定，
	// 本组件不直接销毁 Actor，避免与对象池复用冲突。
}

void ULDDamageReceiverComponent::SpawnLoot()
{
	if (!LootDropClass || LootTable.Num() == 0 || !GetOwner()) return;
	const FVector Origin = GetOwner()->GetActorLocation();
	for (const FLDLootEntry& Entry : LootTable)
	{
		if (Entry.ResourceName.IsNone() || FMath::FRand() > Entry.Chance) continue;
		const int32 Rolled = FMath::RandRange(Entry.MinAmount, FMath::Max(Entry.MaxAmount, Entry.MinAmount));
		// 难度产量倍率（采集/掉落共用）：整数四舍五入，原量 >0
		// 保底 1（末世档 0.75 也不掉空手）；标准档 1.0 恒等。
		const int32 Amount = Rolled > 0
			? FMath::Max(1, FMath::RoundToInt(
				Rolled * ULDDifficultySettings::GetYieldMultiplier()))
			: Rolled;
		if (Amount <= 0) continue;
		// 掉落散布在尸体周围小范围，避免叠成一坨
		const FVector Offset(FMath::FRandRange(-70.f, 70.f), FMath::FRandRange(-70.f, 70.f), 40.f);
		const FTransform Transform(FRotator::ZeroRotator, Origin + Offset);
		AActor* Actor = ObjectPool ? ObjectPool->Acquire(LootDropClass, Transform)
		                           : GetWorld()->SpawnActor<AActor>(LootDropClass, Transform);
		if (ALDLootDrop* Drop = Cast<ALDLootDrop>(Actor))
		{
			Drop->InitDrop(Entry.ResourceName, Amount, ObjectPool);
		}
	}
}

void ULDDamageReceiverComponent::ResetForPool()
{
	bDead = false;
	bStaggered = false;
	StaggerAccumulated = 0.f;
	DotPerSecond = 0.f;
	DotRemaining = 0.f;
	LastInstigator = nullptr;
	FallbackHealth = FallbackMaxHealth;
	if (GetWorld())
	{
		GetWorld()->GetTimerManager().ClearTimer(DotTimer);
		GetWorld()->GetTimerManager().ClearTimer(StaggerTimer);
	}
	// 血量恢复由调用方对生存组件 RestoreFull()（池复用流程见 README）
}

#include "Systems/LDWoundComponent.h"
#include "GameFramework/Actor.h"
#include "LDSurvivalComponent.h"
#include "Systems/LDEquipmentComponent.h"
#include "Systems/LDDifficultySettings.h"
#include "Systems/LDSaveSubsystem.h" // 状态变化标脏（存档 v27）
#include "TimerManager.h"
#include "Engine/World.h"

// 伤势系统实现。手机口径：无 Tick，低频定时器（默认 2s）仅在有
// 出血/骨折时运行，空闲自动停表；全程静默无弹窗。
// 未编译验证（本机无 UE5 工具链），按 UE5.5 API 编写。

namespace
{
	// 医疗物品 Id（与 LDItemTypes 内置默认表一致，简易夹板
	// SimpleSplint 已于 2027-01-01 集成批登记）。
	const FName BandageItemId(TEXT("Bandage"));
	const FName DisinfectantBandageItemId(TEXT("DisinfectantBandage"));
	const FName SimpleSplintItemId(TEXT("SimpleSplint"));
}

ULDWoundComponent::ULDWoundComponent()
{
	// 纯事件 + 低频定时器驱动，永不 Tick。
	PrimaryComponentTick.bCanEverTick = false;
}

void ULDWoundComponent::BeginPlay()
{
	Super::BeginPlay();
	// 读档 ImportState 可能先于 BeginPlay（无 World 时启不了表），
	// 这里补一次启表判定；正常新局无伤势，EnsureTimerRunning
	// 内部判空闲不启表，零开销。
	EnsureTimerRunning();
}

void ULDWoundComponent::EndPlay(const EEndPlayReason::Type EndPlayReason)
{
	if (UWorld* World = GetWorld())
	{
		World->GetTimerManager().ClearTimer(UpdateTimerHandle);
	}
	Super::EndPlay(EndPlayReason);
}

FText ULDWoundComponent::GetWoundDisplayName() const
{
	FString Text;
	if (BleedingLevel == ELDBleedingLevel::Light)
	{
		Text = TEXT("轻度出血");
	}
	else if (BleedingLevel == ELDBleedingLevel::Heavy)
	{
		Text = TEXT("重度出血");
	}
	FString FractureText;
	if (FractureState == ELDFractureState::Fractured)
	{
		FractureText = TEXT("骨折未处理");
	}
	else if (FractureState == ELDFractureState::Recovering)
	{
		FractureText = FString::Printf(TEXT("骨折恢复中 %d%%"),
			FMath::RoundToInt(FMath::Clamp(FractureRecovery01, 0.f, 1.f) * 100.f));
	}
	if (!Text.IsEmpty() && !FractureText.IsEmpty())
	{
		Text += TEXT(" · ");
	}
	Text += FractureText;
	return FText::FromString(Text);
}

float ULDWoundComponent::GetMoveSpeedMultiplier() const
{
	switch (FractureState)
	{
	case ELDFractureState::Fractured:
		return FMath::Clamp(FracturedMoveSpeedMultiplier, 0.f, 1.f);
	case ELDFractureState::Recovering:
		return FMath::Clamp(FMath::Lerp(RecoveringMoveSpeedMultiplierStart,
			RecoveringMoveSpeedMultiplierEnd,
			FMath::Clamp(FractureRecovery01, 0.f, 1.f)), 0.f, 1.f);
	case ELDFractureState::None:
	default:
		return 1.f;
	}
}

float ULDWoundComponent::GetStaminaRegenMultiplier() const
{
	float Multiplier = 1.f;
	if (BleedingLevel == ELDBleedingLevel::Light)
	{
		Multiplier *= FMath::Clamp(LightBleedStaminaRegenMultiplier, 0.f, 1.f);
	}
	else if (BleedingLevel == ELDBleedingLevel::Heavy)
	{
		Multiplier *= FMath::Clamp(HeavyBleedStaminaRegenMultiplier, 0.f, 1.f);
	}
	if (FractureState == ELDFractureState::Fractured)
	{
		Multiplier *= FMath::Clamp(FracturedStaminaRegenMultiplier, 0.f, 1.f);
	}
	else if (FractureState == ELDFractureState::Recovering)
	{
		Multiplier *= FMath::Clamp(RecoveringStaminaRegenMultiplier, 0.f, 1.f);
	}
	return Multiplier;
}

bool ULDWoundComponent::CanSprint() const
{
	if (FractureState == ELDFractureState::Fractured)
	{
		return false;
	}
	if (FractureState == ELDFractureState::Recovering)
	{
		return FractureRecovery01 >= SprintAllowedRecovery01;
	}
	return true;
}

void ULDWoundComponent::SetExternalChanceMultiplier(float Multiplier)
{
	ExternalChanceMultiplier = FMath::Clamp(Multiplier, 0.f, 2.f);
}

float ULDWoundComponent::BaseBleedChanceFor(ELDDamageType DamageType) const
{
	switch (DamageType)
	{
	case ELDDamageType::Melee:       return MeleeBleedChance;
	case ELDDamageType::Bullet:      return BulletBleedChance;
	case ELDDamageType::Arrow:       return ArrowBleedChance;
	case ELDDamageType::Explosive:   return ExplosiveBleedChance;
	case ELDDamageType::Fire:        return FireBleedChance;
	case ELDDamageType::Environment: // 陷阱等环境伤
	case ELDDamageType::Fall:        // 坠落擦伤/内出血与环境伤同口径
		return EnvironmentBleedChance;
	case ELDDamageType::Spit:        // 毒液不破皮（走感染/DoT）
	case ELDDamageType::Electric:    // 电击灼伤不出血
	default:                         return 0.f;
	}
}

float ULDWoundComponent::DifficultyChanceMultiplier() const
{
	switch (ULDDifficultySettings::GetDifficulty())
	{
	case ELDDifficulty::Story:      return FMath::Max(StoryChanceMultiplier, 0.f);
	case ELDDifficulty::Apocalypse: return FMath::Max(ApocalypseChanceMultiplier, 0.f);
	case ELDDifficulty::Standard:
	default:                        return 1.f;
	}
}

float ULDWoundComponent::ArmorChanceFactor()
{
	if (ULDEquipmentComponent* Equipment = ResolveEquipment())
	{
		const float Reduction = FMath::Clamp(
			Equipment->GetDamageReductionFraction(), 0.f, 1.f);
		return FMath::Clamp(1.f - Reduction
			* FMath::Clamp(ArmorChanceReductionWeight, 0.f, 1.f), 0.f, 1.f);
	}
	return 1.f;
}

bool ULDWoundComponent::RollChance(float Chance) const
{
	const float Clamped = FMath::Clamp(Chance, 0.f,
		FMath::Clamp(MaxTriggerChance, 0.f, 1.f));
	return Clamped > 0.f && FMath::FRand() < Clamped;
}

bool ULDWoundComponent::NotifyHitTaken(float FinalDamage,
	ELDDamageType DamageType, ELDHitZone HitZone)
{
	if (FinalDamage <= 0.f)
	{
		return false;
	}
	// 已死亡不判定（致命一击不该再挂伤势到死亡界面上）。
	if (ULDSurvivalComponent* Survival = ResolveSurvival())
	{
		if (!Survival->IsAlive())
		{
			return false;
		}
	}
	// 触发冷却：无伤势时定时器停表、冷却不递减，这里按真实时间差
	// 校正残留冷却，防停表期间冷却被冻结成永久免疫。
	const UWorld* World = GetWorld();
	const double Now = World ? World->GetTimeSeconds() : 0.0;
	if (LastTriggerCheckTime >= 0.0 && TriggerCooldownRemaining > 0.f)
	{
		TriggerCooldownRemaining = FMath::Max(TriggerCooldownRemaining
			- static_cast<float>(Now - LastTriggerCheckTime), 0.f);
	}
	LastTriggerCheckTime = Now;
	if (TriggerCooldownRemaining > 0.f)
	{
		return false;
	}
	TriggerCooldownRemaining = FMath::Max(TriggerCooldownSeconds, 0.f);

	const float CommonFactor = DifficultyChanceMultiplier()
		* ArmorChanceFactor() * ExternalChanceMultiplier;
	bool bTriggered = false;

	// 出血骰：已重度出血不再掷（无可升级，省一次随机）。
	if (BleedingLevel != ELDBleedingLevel::Heavy)
	{
		const float DamageFactor = FMath::Clamp(
			FinalDamage / FMath::Max(BleedChanceDamageReference, 1.f),
			FMath::Max(BleedChanceDamageFactorMin, 0.f),
			FMath::Max(BleedChanceDamageFactorMax, 0.f));
		float Chance = BaseBleedChanceFor(DamageType)
			* DamageFactor * CommonFactor;
		if (HitZone == ELDHitZone::Limb)
		{
			Chance *= FMath::Max(LimbBleedChanceMultiplier, 0.f);
		}
		if (RollChance(Chance))
		{
			const bool bHeavy = FMath::FRand()
				< FMath::Clamp(HeavyBleedFraction, 0.f, 1.f);
			if (BleedingLevel == ELDBleedingLevel::None)
			{
				SetBleedingLevel(bHeavy ? ELDBleedingLevel::Heavy
					: ELDBleedingLevel::Light);
				bTriggered = true;
			}
			else if (bHeavy)
			{
				// 轻度升级重度。
				SetBleedingLevel(ELDBleedingLevel::Heavy);
				bTriggered = true;
			}
			else
			{
				// 维持轻度，刷新凝血计时（伤口被再次撕开）。
				LightBleedClotRemaining = FMath::Max(LightBleedClotSeconds, 0.f);
			}
		}
	}

	// 重击骨折骰：无骨折且单次伤害达阈值才掷，概率随超出量增长
	// （超出每 10 点约 +0.15，30 点伤害约 0.225、50 点约 0.525，
	// 再吃难度/护甲/外部修正并钳到 MaxTriggerChance）。
	// 坠落伤害不在此掷重击骨折骰：骨折由主角落地结算按落差
	// 调 NotifyFallLanding 单独掷（概率随高度），两处都掷会
	// 把同一跤的骨折概率叠高一截；本函数对坠落只掷出血骰。
	if (DamageType != ELDDamageType::Fall
		&& FractureState == ELDFractureState::None
		&& FinalDamage >= FractureHeavyHitDamageThreshold)
	{
		const float Over = FinalDamage - FractureHeavyHitDamageThreshold;
		const float Chance = (FractureHeavyHitBaseChance + Over * 0.015f)
			* CommonFactor;
		if (RollChance(Chance))
		{
			SetFractureState(ELDFractureState::Fractured);
			bTriggered = true;
		}
	}

	EnsureTimerRunning();
	return bTriggered;
}

bool ULDWoundComponent::NotifyFallLanding(float FallHeightCm)
{
	if (FractureState != ELDFractureState::None
		|| FallHeightCm < FallSafeHeightCm)
	{
		return false;
	}
	if (ULDSurvivalComponent* Survival = ResolveSurvival())
	{
		if (!Survival->IsAlive())
		{
			return false;
		}
	}
	// 安全高度到参考高度之间线性插值到上限概率；护甲对坠落骨折
	// 折算减半（护腿垫一层，骨头该断还是断），难度/外部修正照常。
	const float Alpha = FMath::Clamp(
		(FallHeightCm - FallSafeHeightCm)
			/ FMath::Max(FallFractureFullHeightCm - FallSafeHeightCm, 1.f),
		0.f, 1.f);
	const float ArmorFactor = FMath::Lerp(1.f, ArmorChanceFactor(), 0.5f);
	const float Chance = FallFractureMaxChance * Alpha
		* DifficultyChanceMultiplier() * ArmorFactor
		* ExternalChanceMultiplier;
	if (!RollChance(Chance))
	{
		return false;
	}
	SetFractureState(ELDFractureState::Fractured);
	EnsureTimerRunning();
	return true;
}

void ULDWoundComponent::ApplyBleeding(ELDBleedingLevel Level)
{
	// 只升不降：脚本施加不能顺带止血（止血走治疗），传 None 无操作。
	if (Level == ELDBleedingLevel::None
		|| static_cast<uint8>(Level) <= static_cast<uint8>(BleedingLevel))
	{
		if (Level == ELDBleedingLevel::Light
			&& BleedingLevel == ELDBleedingLevel::Light)
		{
			LightBleedClotRemaining = FMath::Max(LightBleedClotSeconds, 0.f);
		}
		return;
	}
	SetBleedingLevel(Level);
	EnsureTimerRunning();
}

void ULDWoundComponent::ApplyFracture()
{
	if (FractureState != ELDFractureState::None)
	{
		return;
	}
	SetFractureState(ELDFractureState::Fractured);
	EnsureTimerRunning();
}

bool ULDWoundComponent::IsWoundTreatmentItem(FName ItemId) const
{
	return ItemId == BandageItemId
		|| ItemId == DisinfectantBandageItemId
		|| ItemId == SimpleSplintItemId;
}

ELDWoundTreatResult ULDWoundComponent::PreviewTreat(FName ItemId) const
{
	if (ItemId == SimpleSplintItemId)
	{
		if (FractureState == ELDFractureState::Fractured)
		{
			return ELDWoundTreatResult::TreatedFracture;
		}
		if (FractureState == ELDFractureState::Recovering)
		{
			return ELDWoundTreatResult::AlreadyRecovering;
		}
		return ELDWoundTreatResult::NoWound;
	}
	if (ItemId == BandageItemId || ItemId == DisinfectantBandageItemId)
	{
		if (IsBleeding())
		{
			return ELDWoundTreatResult::TreatedBleeding;
		}
		if (FractureState == ELDFractureState::Fractured)
		{
			// 只有骨折却想用绷带：不对症，提示需要夹板，不消耗。
			return ELDWoundTreatResult::NeedsSplint;
		}
		return ELDWoundTreatResult::NoWound;
	}
	return ELDWoundTreatResult::WrongItem;
}

ELDWoundTreatResult ULDWoundComponent::TryTreat(FName ItemId)
{
	const ELDWoundTreatResult Result = PreviewTreat(ItemId);
	if (Result != ELDWoundTreatResult::TreatedBleeding
		&& Result != ELDWoundTreatResult::TreatedFracture)
	{
		return Result; // 无疗效不改状态，集成层据此不消耗
	}
	if (Result == ELDWoundTreatResult::TreatedFracture)
	{
		FractureRecovery01 = 0.f;
		SetFractureState(ELDFractureState::Recovering);
	}
	else if (ItemId == DisinfectantBandageItemId)
	{
		// 消毒绷带一次止住任意出血。
		SetBleedingLevel(ELDBleedingLevel::None);
	}
	else if (BleedingLevel == ELDBleedingLevel::Heavy)
	{
		// 普通绷带压不住重度出血：降为轻度并刷新凝血，
		// 还需要第二条绷带或消毒绷带收尾。
		SetBleedingLevel(ELDBleedingLevel::Light);
	}
	else
	{
		SetBleedingLevel(ELDBleedingLevel::None);
	}
	EnsureTimerRunning();
	StopTimerIfIdle();
	return Result;
}

void ULDWoundComponent::ResetForRespawn()
{
	TriggerCooldownRemaining = 0.f;
	LastTriggerCheckTime = -1.0;
	FractureRecovery01 = 0.f;
	// 恒广播（状态确有变化时）：HUD 伤势图标立即隐藏，不等节流。
	// 抑制标脏：重生流程随后整档落盘（GameMode SaveGameNow），
	// 新游戏清状态更不能标脏触发自动存把旧状态写回删掉的槽。
	bSuppressSaveDirty = true;
	SetBleedingLevel(ELDBleedingLevel::None);
	SetFractureState(ELDFractureState::None);
	bSuppressSaveDirty = false;
	StopTimerIfIdle();
}

FLDWoundSaveData ULDWoundComponent::ExportState() const
{
	FLDWoundSaveData Data;
	Data.BleedingLevel = BleedingLevel;
	Data.FractureState = FractureState;
	Data.FractureRecovery01 = FractureState == ELDFractureState::Recovering
		? FMath::Clamp(FractureRecovery01, 0.f, 1.f) : 0.f;
	Data.SaveVersion = 1;
	return Data;
}

void ULDWoundComponent::ImportState(const FLDWoundSaveData& Data)
{
	// 坏档防御：枚举越界值（未来版本/手改档）归一化为无伤势，
	// 进度钳制；冷却/凝血不落盘，读档后重新计（见头文件存档注释）。
	TriggerCooldownRemaining = 0.f;
	LastTriggerCheckTime = -1.0;
	const ELDBleedingLevel NewBleeding =
		(Data.BleedingLevel == ELDBleedingLevel::Light
			|| Data.BleedingLevel == ELDBleedingLevel::Heavy)
		? Data.BleedingLevel : ELDBleedingLevel::None;
	const ELDFractureState NewFracture =
		(Data.FractureState == ELDFractureState::Fractured
			|| Data.FractureState == ELDFractureState::Recovering)
		? Data.FractureState : ELDFractureState::None;
	FractureRecovery01 = NewFracture == ELDFractureState::Recovering
		? FMath::Clamp(Data.FractureRecovery01, 0.f, 1.f) : 0.f;
	bSuppressSaveDirty = true; // 读档恢复不标脏（同感染口径）
	SetBleedingLevel(NewBleeding);
	SetFractureState(NewFracture);
	bSuppressSaveDirty = false;
	EnsureTimerRunning();
	StopTimerIfIdle();
}

void ULDWoundComponent::SetBleedingLevel(ELDBleedingLevel NewLevel)
{
	const ELDBleedingLevel OldLevel = BleedingLevel;
	BleedingLevel = NewLevel;
	// 进入轻度（新触发/重度降级/读档）统一刷新凝血计时；
	// 重度与无出血清零，防旧计时串到下一次轻度。
	LightBleedClotRemaining = NewLevel == ELDBleedingLevel::Light
		? FMath::Max(LightBleedClotSeconds, 0.f) : 0.f;
	if (NewLevel != OldLevel)
	{
		OnBleedingChanged.Broadcast(OldLevel, NewLevel);
		// 状态变化标脏落盘（存档 v27 WoundData）；恢复进度
		// 滑动不标（同腐败档位口径，下一次任意标脏带上）。
		if (!bSuppressSaveDirty)
		{
			ULDSaveSubsystem::MarkDirty(GetWorld());
		}
	}
}

void ULDWoundComponent::SetFractureState(ELDFractureState NewState)
{
	const ELDFractureState OldState = FractureState;
	FractureState = NewState;
	if (NewState != ELDFractureState::Recovering)
	{
		FractureRecovery01 = 0.f;
	}
	if (NewState != OldState)
	{
		OnFractureChanged.Broadcast(OldState, NewState);
		if (!bSuppressSaveDirty)
		{
			ULDSaveSubsystem::MarkDirty(GetWorld());
		}
	}
}

void ULDWoundComponent::WoundUpdateTick()
{
	const float Delta = FMath::Max(UpdateIntervalSeconds, 0.25f);
	TriggerCooldownRemaining = FMath::Max(
		TriggerCooldownRemaining - Delta, 0.f);
	if (const UWorld* World = GetWorld())
	{
		LastTriggerCheckTime = World->GetTimeSeconds();
	}

	// 出血持续掉血：静默扣血（不播受伤音效/不震屏），与感染
	// 中重度掉血同口径。死因走专属 ELDDamageSource::Bleeding
	// （2027-01-01 集成批尾部追加，文案「血一点点流干了…」）。
	if (IsBleeding())
	{
		const float DrainPerSec = BleedingLevel == ELDBleedingLevel::Heavy
			? HeavyBleedDrainPerSec : LightBleedDrainPerSec;
		if (DrainPerSec > 0.f)
		{
			if (ULDSurvivalComponent* Survival = ResolveSurvival())
			{
				Survival->ApplyDamageFromSource(DrainPerSec * Delta,
					/*bAudibleHurt=*/false, ELDDamageSource::Bleeding,
					TEXT("失血"));
			}
		}
		// 轻度自然凝血（重度不凝血）；扣血致死当拍也照常推进，
		// 重生 ResetForRespawn 兜底清零，不在此判生死。
		if (BleedingLevel == ELDBleedingLevel::Light)
		{
			LightBleedClotRemaining -= Delta;
			if (LightBleedClotRemaining <= 0.f)
			{
				SetBleedingLevel(ELDBleedingLevel::None);
			}
		}
	}

	// 骨折恢复期推进：进度广播每拍一次（2s），HUD 进度环足够；
	// 期满自愈广播状态变化。未处理（Fractured）不推进。
	if (FractureState == ELDFractureState::Recovering)
	{
		FractureRecovery01 = FMath::Clamp(FractureRecovery01
			+ Delta / FMath::Max(FractureRecoverySeconds, 1.f), 0.f, 1.f);
		OnFractureRecoveryProgress.Broadcast(FractureRecovery01);
		if (FractureRecovery01 >= 1.f)
		{
			SetFractureState(ELDFractureState::None);
		}
	}

	StopTimerIfIdle();
}

void ULDWoundComponent::EnsureTimerRunning()
{
	if (!HasAnyWound())
	{
		return; // 空闲不启表，零轮询
	}
	UWorld* World = GetWorld();
	if (!World || World->GetTimerManager().IsTimerActive(UpdateTimerHandle))
	{
		return;
	}
	World->GetTimerManager().SetTimer(UpdateTimerHandle, this,
		&ULDWoundComponent::WoundUpdateTick,
		FMath::Max(UpdateIntervalSeconds, 0.25f), /*bLoop=*/true);
}

void ULDWoundComponent::StopTimerIfIdle()
{
	if (HasAnyWound())
	{
		return;
	}
	if (UWorld* World = GetWorld())
	{
		World->GetTimerManager().ClearTimer(UpdateTimerHandle);
	}
}

ULDSurvivalComponent* ULDWoundComponent::ResolveSurvival()
{
	if (!CachedSurvival.IsValid())
	{
		if (AActor* Owner = GetOwner())
		{
			CachedSurvival = Owner->FindComponentByClass<ULDSurvivalComponent>();
		}
	}
	return CachedSurvival.Get();
}

ULDEquipmentComponent* ULDWoundComponent::ResolveEquipment()
{
	if (!CachedEquipment.IsValid())
	{
		if (AActor* Owner = GetOwner())
		{
			CachedEquipment = Owner->FindComponentByClass<ULDEquipmentComponent>();
		}
	}
	return CachedEquipment.Get();
}

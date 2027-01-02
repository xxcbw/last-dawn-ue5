#include "Systems/LDInfectionComponent.h"
#include "GameFramework/Actor.h"
#include "LDSurvivalComponent.h"
#include "TimerManager.h"
#include "Engine/World.h"
#include "Systems/LDSaveGameEx.h"
#include "Systems/LDDifficultySettings.h"

// 感染值系统实现。手机口径：无 Tick，低频定时器（默认 2s）仅在
// 感染值 >0 或身处毒雾区时运行，空闲自动停表；全程静默无弹窗。
// 未编译验证（本机无 UE5 工具链），按 UE5.5 API 编写。

ULDInfectionComponent::ULDInfectionComponent()
{
	// 纯事件 + 低频定时器驱动，永不 Tick。
	PrimaryComponentTick.bCanEverTick = false;
}

void ULDInfectionComponent::BeginPlay()
{
	Super::BeginPlay();
	// 读档 ImportState 可能先于 BeginPlay（无 World 时启不了表），
	// 这里补一次启表判定；正常新局感染为 0，EnsureTimerRunning
	// 内部判空闲不启表，零开销。
	CachedStage = ComputeStage(InfectionValue);
	LastBroadcastValue = InfectionValue;
	EnsureTimerRunning();
}

void ULDInfectionComponent::EndPlay(const EEndPlayReason::Type EndPlayReason)
{
	if (UWorld* World = GetWorld())
	{
		World->GetTimerManager().ClearTimer(UpdateTimerHandle);
	}
	Super::EndPlay(EndPlayReason);
}

ELDInfectionStage ULDInfectionComponent::ComputeStage(float Value) const
{
	// 阈值被蓝图改乱顺序时仍按高到低判定，不崩、不出现跳档。
	if (Value > SevereThreshold) return ELDInfectionStage::Severe;
	if (Value >= ModerateThreshold) return ELDInfectionStage::Moderate;
	if (Value >= MildThreshold) return ELDInfectionStage::Mild;
	return ELDInfectionStage::None;
}

ELDInfectionStage ULDInfectionComponent::GetStage() const
{
	return ComputeStage(InfectionValue);
}

FText ULDInfectionComponent::GetStageDisplayName() const
{
	switch (GetStage())
	{
	case ELDInfectionStage::Mild:     return FText::FromString(TEXT("轻度感染"));
	case ELDInfectionStage::Moderate: return FText::FromString(TEXT("中度感染"));
	case ELDInfectionStage::Severe:   return FText::FromString(TEXT("重度感染"));
	case ELDInfectionStage::None:
	default:                          return FText::FromString(TEXT("无症状"));
	}
}

float ULDInfectionComponent::GetStaminaRegenMultiplier() const
{
	switch (GetStage())
	{
	case ELDInfectionStage::Mild:     return FMath::Clamp(MildStaminaRegenMultiplier, 0.f, 1.f);
	case ELDInfectionStage::Moderate: return FMath::Clamp(ModerateStaminaRegenMultiplier, 0.f, 1.f);
	case ELDInfectionStage::Severe:   return FMath::Clamp(SevereStaminaRegenMultiplier, 0.f, 1.f);
	case ELDInfectionStage::None:
	default:                          return 1.f;
	}
}

float ULDInfectionComponent::GetMoveSpeedMultiplier() const
{
	return GetStage() == ELDInfectionStage::Severe
		? FMath::Clamp(SevereMoveSpeedMultiplier, 0.f, 1.f) : 1.f;
}

void ULDInfectionComponent::SetInfectionValue(float NewValue, bool bForceBroadcast)
{
	const float Clamped = FMath::Clamp(NewValue, 0.f, FMath::Max(MaxInfection, 0.f));
	const ELDInfectionStage OldStage = CachedStage;
	const ELDInfectionStage NewStage = ComputeStage(Clamped);
	InfectionValue = Clamped;
	CachedStage = NewStage;

	if (NewStage != OldStage)
	{
		OnStageChanged.Broadcast(OldStage, NewStage);
	}
	// 广播节流：事件驱动改值恒广播；定时器结算的微小衰减累计到
	// BroadcastMinDelta 才广播，阶段变化必广播（上方已判）。
	if (bForceBroadcast || NewStage != OldStage
		|| FMath::Abs(InfectionValue - LastBroadcastValue) >= BroadcastMinDelta)
	{
		LastBroadcastValue = InfectionValue;
		OnInfectionChanged.Broadcast(InfectionValue, NewStage);
	}
	EnsureTimerRunning();
	StopTimerIfIdle();
}

float ULDInfectionComponent::AddInfection(float Amount, ELDInfectionSource Source)
{
	if (Amount <= 0.f || InfectionValue >= MaxInfection)
	{
		return 0.f;
	}
	const float Before = InfectionValue;
	LastGainSource = Source;
	SetInfectionValue(InfectionValue + Amount, /*bForceBroadcast=*/true);
	return InfectionValue - Before;
}

float ULDInfectionComponent::NotifyInfectedHit(float Scale)
{
	// 难度感染累积倍率：只缩放感染者命中这一来源；脏水/生肉/
	// 毒雾走各自入口不吃难度。标准档 1.0 恒等。
	return AddInfection(InfectedHitGain * FMath::Max(Scale, 0.f)
		* ULDDifficultySettings::GetInfectionGainMultiplier(),
		ELDInfectionSource::InfectedAttack);
}

float ULDInfectionComponent::DrinkDirtyWater()
{
	return AddInfection(DirtyWaterGain, ELDInfectionSource::DirtyWater);
}

float ULDInfectionComponent::EatRawFood()
{
	return AddInfection(RawMeatGain, ELDInfectionSource::RawMeat);
}

void ULDInfectionComponent::EnterToxicZone(float GainPerSec)
{
	++ToxicZoneRefCount;
	const float Rate = GainPerSec > 0.f ? GainPerSec : ToxicFogGainPerSec;
	// 多区重叠取最大值；全部退出前不回落（见头文件口径说明）。
	ToxicGainPerSec = FMath::Max(ToxicGainPerSec, FMath::Max(Rate, 0.f));
	LastGainSource = ELDInfectionSource::ToxicFog;
	// 感染为 0 时也要启表，否则毒雾永远累积不起来。
	EnsureTimerRunning();
}

void ULDInfectionComponent::ExitToxicZone()
{
	ToxicZoneRefCount = FMath::Max(ToxicZoneRefCount - 1, 0);
	if (ToxicZoneRefCount == 0)
	{
		ToxicGainPerSec = 0.f;
	}
	StopTimerIfIdle();
}

float ULDInfectionComponent::ReduceInfection(float Amount)
{
	if (Amount <= 0.f || InfectionValue <= 0.f)
	{
		return 0.f;
	}
	const float Before = InfectionValue;
	SetInfectionValue(InfectionValue - Amount, /*bForceBroadcast=*/true);
	return Before - InfectionValue;
}

bool ULDInfectionComponent::IsAntiInfectionItem(FName ItemId) const
{
	return ItemId == FName(TEXT("AntiInfectionSerum"))
		|| ItemId == FName(TEXT("DisinfectantBandage"));
}

bool ULDInfectionComponent::UseAntiInfectionItem(FName ItemId)
{
	if (InfectionValue <= 0.f)
	{
		return false; // 无症状不浪费药品，集成层据此不消耗
	}
	float Reduction = 0.f;
	if (ItemId == FName(TEXT("AntiInfectionSerum")))
	{
		Reduction = SerumReduction;
	}
	else if (ItemId == FName(TEXT("DisinfectantBandage")))
	{
		Reduction = DisinfectantBandageReduction;
	}
	else
	{
		return false; // 非抗感染物品
	}
	return ReduceInfection(Reduction) > 0.f;
}

void ULDInfectionComponent::ApplyCampfireRest(float Warmth01, float DeltaSeconds)
{
	if (InfectionValue <= 0.f || DeltaSeconds <= 0.f)
	{
		return;
	}
	// 与体温取暖同折算：边缘保留基础休息效果，中心全额。
	// 篝火 1Hz 调用，变化量小，走节流广播防 HUD 刷屏；
	// 自然衰减仍由低频定时器结算，这里只算篝火额外部分。
	const float Rate = CampfireDecayPerSec
		* (0.25f + 0.75f * FMath::Clamp(Warmth01, 0.f, 1.f));
	SetInfectionValue(InfectionValue - Rate * DeltaSeconds,
		/*bForceBroadcast=*/false);
}

void ULDInfectionComponent::ResetForRespawn()
{
	ToxicZoneRefCount = 0;
	ToxicGainPerSec = 0.f;
	LastGainSource = ELDInfectionSource::Unknown;
	// 恒广播：HUD 感染条立即清零/隐藏，不等节流。
	SetInfectionValue(0.f, /*bForceBroadcast=*/true);
}

FLDInfectionSaveData ULDInfectionComponent::ExportState() const
{
	FLDInfectionSaveData Data;
	Data.InfectionValue = InfectionValue;
	Data.SaveVersion = 1;
	return Data;
}

void ULDInfectionComponent::ImportState(const FLDInfectionSaveData& Data)
{
	// 坏档防御：钳制由 SetInfectionValue 统一做；毒雾计数不落盘
	// （读档位置不在毒雾区，区域 Overlap 会重新 Enter）。
	ToxicZoneRefCount = 0;
	ToxicGainPerSec = 0.f;
	SetInfectionValue(Data.InfectionValue, /*bForceBroadcast=*/true);
}

void ULDInfectionComponent::InfectionUpdateTick()
{
	const float Delta = FMath::Max(UpdateIntervalSeconds, 0.25f);
	float NewValue = InfectionValue;
	if (ToxicZoneRefCount > 0)
	{
		// 毒雾中只累积不衰减（净增 = 毒雾速率，口径简单可预期）。
		NewValue += ToxicGainPerSec * Delta;
	}
	else
	{
		NewValue -= NaturalDecayPerSec * Delta;
	}
	SetInfectionValue(NewValue, /*bForceBroadcast=*/false);

	// 中度/重度周期掉血：静默扣血（不播受伤音效/不震屏），
	// 与饥饿/口渴衰减同口径。死因来源 Infection（枚举尾部追加）
	// （死因文本拼为「感染在血管里烧完了最后一口气…」语义成立）；
	// 主线给 ELDDamageSource 尾部追加 Infection 后改走专属来源。
	const ELDInfectionStage Stage = GetStage();
	float DrainPerSec = 0.f;
	if (Stage == ELDInfectionStage::Moderate)
	{
		DrainPerSec = ModerateHealthDrainPerSec;
	}
	else if (Stage == ELDInfectionStage::Severe)
	{
		DrainPerSec = SevereHealthDrainPerSec;
	}
	if (DrainPerSec > 0.f)
	{
		if (ULDSurvivalComponent* Survival = ResolveSurvival())
		{
			Survival->ApplyDamageFromSource(DrainPerSec * Delta,
				/*bAudibleHurt=*/false, ELDDamageSource::Infection,
				TEXT("感染"));
		}
	}
}

void ULDInfectionComponent::EnsureTimerRunning()
{
	if (InfectionValue <= 0.f && ToxicZoneRefCount <= 0)
	{
		return; // 空闲不启表，零轮询
	}
	UWorld* World = GetWorld();
	if (!World || World->GetTimerManager().IsTimerActive(UpdateTimerHandle))
	{
		return;
	}
	World->GetTimerManager().SetTimer(UpdateTimerHandle, this,
		&ULDInfectionComponent::InfectionUpdateTick,
		FMath::Max(UpdateIntervalSeconds, 0.25f), /*bLoop=*/true);
}

void ULDInfectionComponent::StopTimerIfIdle()
{
	if (InfectionValue > 0.f || ToxicZoneRefCount > 0)
	{
		return;
	}
	if (UWorld* World = GetWorld())
	{
		World->GetTimerManager().ClearTimer(UpdateTimerHandle);
	}
}

ULDSurvivalComponent* ULDInfectionComponent::ResolveSurvival()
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

void ULDInfectionComponent::ExportToSave(ULDSaveGameEx* Save) const
{
	if (Save) Save->InfectionData = ExportState();
}

void ULDInfectionComponent::ImportFromSave(const ULDSaveGameEx* Save)
{
	// 旧档（v9 及以前）InfectionData 默认感染值 0，与旧档无感染系统一致
	if (Save) ImportState(Save->InfectionData);
}

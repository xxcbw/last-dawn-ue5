#include "Systems/LDAcidRainComponent.h"
#include "CollisionQueryParams.h"
#include "Engine/World.h"
#include "GameFramework/Actor.h"
#include "TimerManager.h"
#include "LDSurvivalComponent.h"
#include "Systems/LDEquipmentComponent.h"
#include "Systems/LDWetnessComponent.h"

ULDAcidRainComponent::ULDAcidRainComponent()
{
	PrimaryComponentTick.bCanEverTick = false; // 无 Tick，酸雨中才跑 1Hz 定时器
}

void ULDAcidRainComponent::BeginPlay()
{
	Super::BeginPlay();
	// 非酸雨期间不设定时器：零常驻负载，StartAcidRain 才起表
	EnsureComponentsCached();
}

void ULDAcidRainComponent::EndPlay(const EEndPlayReason::Type EndPlayReason)
{
	if (UWorld* World = GetWorld())
	{
		World->GetTimerManager().ClearTimer(StepTimer);
	}
	Super::EndPlay(EndPlayReason);
}

void ULDAcidRainComponent::EnsureComponentsCached()
{
	AActor* Owner = GetOwner();
	if (!Owner)
	{
		return;
	}
	if (!CachedSurvival.IsValid())
	{
		CachedSurvival = Owner->FindComponentByClass<ULDSurvivalComponent>();
	}
	if (!CachedEquipment.IsValid())
	{
		CachedEquipment = Owner->FindComponentByClass<ULDEquipmentComponent>();
	}
	if (!CachedWetness.IsValid())
	{
		CachedWetness = Owner->FindComponentByClass<ULDWetnessComponent>();
	}
}

bool ULDAcidRainComponent::StartAcidRain(float DurationSeconds)
{
	const float Duration = FMath::Clamp(
		DurationSeconds > 0.f ? DurationSeconds : DefaultDurationSeconds,
		1.f, FMath::Max(MaxDurationSeconds, 1.f));
	if (bAcidRaining)
	{
		// 已在下：只延长不重启（不重复广播、不重置暴露计时），
		// 防集成方重复触发把宽限期刷回来
		RemainingSeconds = FMath::Max(RemainingSeconds, Duration);
		return false;
	}
	UWorld* World = GetWorld();
	if (!World)
	{
		return false;
	}
	bAcidRaining = true;
	bAcidRainPending = false; // 已落下，不再是待落
	bCorrosionWarnedThisEvent = false;
	RemainingSeconds = Duration;
	ElapsedSeconds = 0.f;
	ExposureSeconds = 0.f;
	LastStepTimeSeconds = World->GetTimeSeconds();
	EnsureComponentsCached();
	// 先判一次避雨再广播，HUD 收到开始事件时暴露状态已是真值
	bSheltered = ResolveSheltered();
	World->GetTimerManager().SetTimer(StepTimer, this,
		&ULDAcidRainComponent::Step, StepIntervalSeconds, /*bLoop=*/true,
		StepIntervalSeconds);
	OnAcidRainStarted.Broadcast(Duration);
	OnExposureChanged.Broadcast(!bSheltered);
	MaybeSendMessage(FText::FromString(bSheltered
		? TEXT("酸雨来了——躲在屋檐下别出去")
		: TEXT("酸雨来了——找屋檐避雨，露天会腐蚀护甲和皮肤")),
		/*bForce=*/true);
	return true;
}

bool ULDAcidRainComponent::StopAcidRain()
{
	if (!bAcidRaining)
	{
		return false;
	}
	FinishAcidRain(/*bEndedNaturally=*/false);
	return true;
}

void ULDAcidRainComponent::NotifyAcidRainApproaching(float LeadSeconds)
{
	// 广播预告文案并置待落标记（IsAcidRainPending 供预报
	// 区分 Warning/DoneToday）；已在下时预告无意义
	if (bAcidRaining)
	{
		return;
	}
	bAcidRainPending = true;
	MaybeSendMessage(LeadSeconds > 0.f
		? FText::Format(
			FText::FromString(TEXT("天色发黄，酸雨将至——约 {0} 秒后落下，找屋檐")),
			FText::AsNumber(FMath::RoundToInt(LeadSeconds)))
		: FText::FromString(TEXT("天色发黄，酸雨将至——找屋檐避雨")),
		/*bForce=*/true);
}

void ULDAcidRainComponent::FinishAcidRain(bool bEndedNaturally)
{
	const float ActualDuration = ElapsedSeconds;
	bAcidRaining = false;
	bAcidRainPending = false;
	RemainingSeconds = 0.f;
	ElapsedSeconds = 0.f;
	ExposureSeconds = 0.f;
	if (UWorld* World = GetWorld())
	{
		World->GetTimerManager().ClearTimer(StepTimer);
		// 雨停后径流冲刷期：雨水仍变酸，截止时间惰性推导不开表
		RainWaterUnsafeUntilTimeSeconds =
			World->GetTimeSeconds() + FMath::Max(RainWaterUnsafeAfterSeconds, 0.f);
	}
	OnExposureChanged.Broadcast(false);
	OnAcidRainEnded.Broadcast(ActualDuration, bEndedNaturally);
	MaybeSendMessage(FText::FromString(
		TEXT("酸雨停了——雨水还带酸，稍等再收集饮用")), /*bForce=*/true);
}

void ULDAcidRainComponent::Step()
{
	UWorld* World = GetWorld();
	if (!World || !bAcidRaining)
	{
		return;
	}
	const double NowSeconds = World->GetTimeSeconds();
	// 实际间隔结算（暂停恢复不漂移）；钳上限防切后台回来一拍
	// 把护甲蚀穿/血扣穿（同湿身口径）
	const float DeltaSeconds = LastStepTimeSeconds >= 0.0
		? FMath::Clamp(static_cast<float>(NowSeconds - LastStepTimeSeconds),
			0.f, 5.f)
		: StepIntervalSeconds;
	LastStepTimeSeconds = NowSeconds;
	if (DeltaSeconds <= 0.f)
	{
		return;
	}

	ElapsedSeconds += DeltaSeconds;
	RemainingSeconds -= DeltaSeconds;
	if (RemainingSeconds <= 0.f)
	{
		FinishAcidRain(/*bEndedNaturally=*/true);
		return;
	}

	EnsureComponentsCached();
	// 死亡不结算腐蚀/扣血（重生当新事件，暴露计时清零），
	// 酸雨本身继续倒计时（世界事件不因玩家死亡暂停）
	if (const ULDSurvivalComponent* Survival = CachedSurvival.Get())
	{
		if (!Survival->IsAlive())
		{
			ExposureSeconds = 0.f;
			return;
		}
	}

	UpdateSheltered(ResolveSheltered());
	if (bSheltered)
	{
		// 避雨：腐蚀与扣血全停，暴露计时快速衰减（见头文件）
		ExposureSeconds = FMath::Max(0.f,
			ExposureSeconds - DeltaSeconds * FMath::Max(ExposureDecayMultiplier, 0.f));
		return;
	}
	ExposureSeconds += DeltaSeconds;
	ApplyExposure(DeltaSeconds);
}

void ULDAcidRainComponent::ApplyExposure(float DeltaSeconds)
{
	// ---- 护甲腐蚀（宽限期内照常，酸先咬装备）----
	int32 EquippedCount = 0;
	float BestSealedProtection01 = 0.f;
	if (ULDEquipmentComponent* Equipment = CachedEquipment.Get())
	{
		const ELDArmorSlot Slots[3] = {
			ELDArmorSlot::Head, ELDArmorSlot::Body, ELDArmorSlot::Legs };
		const float SlotFactors[3] = {
			HeadExposureFactor, BodyExposureFactor, LegsExposureFactor };
		for (int32 Index = 0; Index < 3; ++Index)
		{
			if (!Equipment->IsSlotOccupied(Slots[Index]))
			{
				continue;
			}
			++EquippedCount;
			// 密封防护借护甲定义的 RadiationProtection 折算
			// （防辐射服 0.65，其余 0）；查不到定义按无密封算
			float Sealed01 = 0.f;
			FLDArmorDef Def;
			if (Equipment->FindArmorDef(
				Equipment->GetEquippedItemId(Slots[Index]), Def))
			{
				Sealed01 = FMath::Clamp(Def.RadiationProtection, 0.f, 1.f);
			}
			BestSealedProtection01 = FMath::Max(BestSealedProtection01, Sealed01);
			const float Corrosion = ArmorCorrosionPerSec
				* FMath::Clamp(SlotFactors[Index], 0.f, 1.f)
				* (1.f - FMath::Clamp(SealedArmorCorrosionReduction, 0.f, 1.f)
					* Sealed01)
				* DeltaSeconds;
			if (Corrosion > 0.f)
			{
				// 耗尽自动卸下 + OnArmorBroken 由装备组件广播，
				// 本组件不另发损坏提示
				Equipment->DamageArmorSlot(Slots[Index], Corrosion);
			}
		}
	}

	// ---- 皮肤腐蚀（过宽限期才扣，给找屋檐的反应时间）----
	if (ExposureSeconds <= ExposureGraceSeconds)
	{
		return;
	}
	ULDSurvivalComponent* Survival = CachedSurvival.Get();
	if (!Survival || !Survival->IsAlive())
	{
		return;
	}
	// 覆盖减免：已装备槽数线性折算到上限，再乘密封折算；
	// 湿身联动只读查询（酸液附着湿衣服，见头文件）
	const float CoverageReduction = FMath::Clamp(ArmorSkinProtectionMax, 0.f, 1.f)
		* (static_cast<float>(EquippedCount) / 3.f);
	float Wetness01 = 0.f;
	if (const ULDWetnessComponent* Wetness = CachedWetness.Get())
	{
		Wetness01 = FMath::Clamp(Wetness->GetWetness01(), 0.f, 1.f);
	}
	const float DamagePerSec = FMath::Max(SkinDamagePerSec, 0.f)
		* (1.f - CoverageReduction)
		* (1.f - BestSealedProtection01)
		* (1.f + FMath::Max(WetnessDamageBonusMax, 0.f) * Wetness01);
	if (DamagePerSec <= 0.f)
	{
		return;
	}
	if (!bCorrosionWarnedThisEvent)
	{
		bCorrosionWarnedThisEvent = true;
		MaybeSendMessage(FText::FromString(
			TEXT("酸雨正在腐蚀皮肤——立刻找屋檐避雨")), /*bForce=*/true);
	}
	// 非冲击性持续扣血：不播受伤音/不震屏，死因记环境「酸雨腐蚀」
	Survival->ApplyDamageFromSource(DamagePerSec * DeltaSeconds,
		/*bAudibleHurt=*/false, ELDDamageSource::Environment,
		TEXT("酸雨腐蚀"));
}

bool ULDAcidRainComponent::ResolveSheltered() const
{
	return bHasShelterOverride ? bShelterOverrideValue : TraceSheltered();
}

bool ULDAcidRainComponent::TraceSheltered() const
{
	const AActor* Owner = GetOwner();
	const UWorld* World = GetWorld();
	if (!Owner || !World)
	{
		return false;
	}
	// 与 LDWetnessComponent::TraceSheltered 同参数：头顶上方有
	// 静态遮挡视为屋檐/室内。只在酸雨结算拍调用（见 Step）。
	const FVector Location = Owner->GetActorLocation();
	FHitResult Hit;
	FCollisionQueryParams Params(SCENE_QUERY_STAT(LDAcidRainShelter), false);
	Params.AddIgnoredActor(Owner);
	return World->LineTraceSingleByChannel(Hit,
		Location + FVector(0.f, 0.f, 220.f),
		Location + FVector(0.f, 0.f, FMath::Max(ShelterTraceHeightCm, 300.f)),
		ECC_WorldStatic, Params);
}

void ULDAcidRainComponent::UpdateSheltered(bool bNewSheltered)
{
	if (bNewSheltered == bSheltered)
	{
		return;
	}
	bSheltered = bNewSheltered;
	if (bAcidRaining)
	{
		OnExposureChanged.Broadcast(!bSheltered);
	}
}

void ULDAcidRainComponent::SetSheltered(bool bInSheltered)
{
	bHasShelterOverride = true;
	bShelterOverrideValue = bInSheltered;
	// 注入立即生效（不等下一拍），暴露翻转照常广播
	UpdateSheltered(bInSheltered);
}

void ULDAcidRainComponent::ClearShelteredOverride()
{
	bHasShelterOverride = false;
	if (bAcidRaining)
	{
		UpdateSheltered(TraceSheltered());
	}
}

float ULDAcidRainComponent::GetAcidRainRemainingSeconds() const
{
	return bAcidRaining ? FMath::Max(RemainingSeconds, 0.f) : 0.f;
}

float ULDAcidRainComponent::GetAcidRainElapsedSeconds() const
{
	return bAcidRaining ? ElapsedSeconds : 0.f;
}

bool ULDAcidRainComponent::IsRainWaterSafe() const
{
	return GetRainWaterUnsafeSecondsRemaining() <= 0.f;
}

float ULDAcidRainComponent::GetRainWaterUnsafeSecondsRemaining() const
{
	if (bAcidRaining)
	{
		// 酸雨中：剩余雨程 + 雨停后冲刷期
		return FMath::Max(RemainingSeconds, 0.f)
			+ FMath::Max(RainWaterUnsafeAfterSeconds, 0.f);
	}
	const UWorld* World = GetWorld();
	if (!World || RainWaterUnsafeUntilTimeSeconds < 0.0)
	{
		return 0.f;
	}
	return FMath::Max(0.f, static_cast<float>(
		RainWaterUnsafeUntilTimeSeconds - World->GetTimeSeconds()));
}

FText ULDAcidRainComponent::GetStatusHintText() const
{
	if (!bAcidRaining)
	{
		return FText::GetEmpty();
	}
	if (bSheltered)
	{
		return FText::FromString(TEXT("酸雨 · 避雨中，别出去"));
	}
	if (IsTakingSkinDamage())
	{
		return FText::FromString(TEXT("酸雨 · 皮肤腐蚀中，立刻找屋檐"));
	}
	return FText::FromString(TEXT("酸雨 · 露天腐蚀中，找屋檐避雨"));
}

void ULDAcidRainComponent::MaybeSendMessage(const FText& Message, bool bForce)
{
	const double NowSeconds = GetWorld() ? GetWorld()->GetTimeSeconds() : 0.0;
	if (!bForce && NowSeconds - LastMessageTimeSeconds < MessageCooldownSeconds)
	{
		return;
	}
	LastMessageTimeSeconds = NowSeconds;
	OnAcidRainMessage.Broadcast(Message);
}

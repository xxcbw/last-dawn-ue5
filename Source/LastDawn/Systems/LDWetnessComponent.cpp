#include "Systems/LDWetnessComponent.h"
#include "CollisionQueryParams.h"
#include "Engine/World.h"
#include "GameFramework/Actor.h"
#include "Kismet/GameplayStatics.h"
#include "TimerManager.h"
#include "LDSurvivalComponent.h"
#include "World/LDCampfire.h"
#include "World/LDWaterVolume.h"
#include "World/LDWeatherSystem.h"

ULDWetnessComponent::ULDWetnessComponent()
{
	PrimaryComponentTick.bCanEverTick = false; // 无 Tick，低频定时器结算
}

void ULDWetnessComponent::BeginPlay()
{
	Super::BeginPlay();
	EnsureWeatherBound();
	LastStepTimeSeconds = GetWorld() ? GetWorld()->GetTimeSeconds() : 0.0;
	EnsureTimerInterval(IdleIntervalSeconds);
}

void ULDWetnessComponent::EndPlay(const EEndPlayReason::Type EndPlayReason)
{
	if (UWorld* World = GetWorld())
	{
		World->GetTimerManager().ClearTimer(StepTimer);
	}
	if (ALDWeatherSystem* Weather = CachedWeather.Get())
	{
		Weather->OnWeatherChanged.RemoveDynamic(
			this, &ULDWetnessComponent::HandleWeatherChanged);
	}
	Super::EndPlay(EndPlayReason);
}

void ULDWetnessComponent::EnsureTimerInterval(float IntervalSeconds)
{
	if (FMath::IsNearlyEqual(CurrentTimerInterval, IntervalSeconds)
		&& StepTimer.IsValid())
	{
		return;
	}
	UWorld* World = GetWorld();
	if (!World)
	{
		return;
	}
	CurrentTimerInterval = IntervalSeconds;
	World->GetTimerManager().SetTimer(StepTimer, this,
		&ULDWetnessComponent::Step, IntervalSeconds, /*bLoop=*/true,
		IntervalSeconds);
}

void ULDWetnessComponent::EnsureWeatherBound()
{
	if (CachedWeather.IsValid())
	{
		return;
	}
	if (ALDWeatherSystem* Weather = Cast<ALDWeatherSystem>(
		UGameplayStatics::GetActorOfClass(this, ALDWeatherSystem::StaticClass())))
	{
		CachedWeather = Weather;
		Weather->OnWeatherChanged.AddUniqueDynamic(
			this, &ULDWetnessComponent::HandleWeatherChanged);
		bRaining = Weather->CurrentWeather == ELDWeather::Rain;
	}
}

void ULDWetnessComponent::HandleWeatherChanged(
	ELDWeather /*OldWeather*/, ELDWeather NewWeather)
{
	bRaining = NewWeather == ELDWeather::Rain;
	// 下雨立即切活跃节拍，不等心跳；雨停后由 Step 在变干完成时降回
	if (bRaining)
	{
		EnsureTimerInterval(ActiveIntervalSeconds);
	}
}

bool ULDWetnessComponent::TraceSheltered() const
{
	const AActor* Owner = GetOwner();
	const UWorld* World = GetWorld();
	if (!Owner || !World)
	{
		return false;
	}
	// 与 LDWeatherVisuals::IsSheltered 同参数：头顶上方有静态遮挡
	// 视为室内/棚下。只在下雨或湿身的结算拍调用（见 Step）。
	const FVector Location = Owner->GetActorLocation();
	FHitResult Hit;
	FCollisionQueryParams Params(SCENE_QUERY_STAT(LDWetnessShelter), false);
	Params.AddIgnoredActor(Owner);
	return World->LineTraceSingleByChannel(Hit,
		Location + FVector(0.f, 0.f, 220.f),
		Location + FVector(0.f, 0.f, FMath::Max(ShelterTraceHeightCm, 300.f)),
		ECC_WorldStatic, Params);
}

void ULDWetnessComponent::RefreshCampfireCache()
{
	CampfireCacheAgeSeconds = 0.f;
	CachedCampfires.Reset();
	TArray<AActor*> Campfires;
	UGameplayStatics::GetAllActorsOfClass(GetWorld(),
		ALDCampfire::StaticClass(), Campfires);
	for (AActor* Actor : Campfires)
	{
		if (ALDCampfire* Campfire = Cast<ALDCampfire>(Actor))
		{
			CachedCampfires.Add(TWeakObjectPtr<ALDCampfire>(Campfire));
		}
	}
}

bool ULDWetnessComponent::CheckNearLitCampfire() const
{
	const AActor* Owner = GetOwner();
	if (!Owner)
	{
		return false;
	}
	for (const TWeakObjectPtr<ALDCampfire>& Weak : CachedCampfires)
	{
		// GetWarmth01 熄灭/陷落恒 0，>0 即点燃取暖半径内（同涉水口径）
		if (const ALDCampfire* Campfire = Weak.Get())
		{
			if (Campfire->GetWarmth01(Owner->GetActorLocation()) > 0.f)
			{
				return true;
			}
		}
	}
	return false;
}

void ULDWetnessComponent::Step()
{
	UWorld* World = GetWorld();
	AActor* Owner = GetOwner();
	if (!World || !Owner)
	{
		return;
	}
	const double NowSeconds = World->GetTimeSeconds();
	// 实际间隔结算（活跃/心跳切换、暂停恢复都不漂移）；钳上限防
	// 切后台回来一拍把人打湿透/干透
	const float DeltaSeconds = LastStepTimeSeconds >= 0.0
		? FMath::Clamp(static_cast<float>(NowSeconds - LastStepTimeSeconds),
			0.f, 5.f)
		: ActiveIntervalSeconds;
	LastStepTimeSeconds = NowSeconds;
	if (DeltaSeconds <= 0.f)
	{
		return;
	}

	// 天气引用节流重试（关卡后生成/流式加载）；已绑定零查找
	if (!CachedWeather.IsValid())
	{
		WeatherLookupCooldown -= DeltaSeconds;
		if (WeatherLookupCooldown <= 0.f)
		{
			WeatherLookupCooldown = 5.f;
			EnsureWeatherBound();
		}
	}
	if (const ALDWeatherSystem* Weather = CachedWeather.Get())
	{
		// 委托为主、轮询兜底（绑定前天气已变等情况），读一个枚举零开销
		bRaining = Weather->CurrentWeather == ELDWeather::Rain;
	}

	if (!CachedSurvival.IsValid())
	{
		CachedSurvival = Owner->FindComponentByClass<ULDSurvivalComponent>();
	}
	ULDSurvivalComponent* Survival = CachedSurvival.Get();
	// 死亡清零不结算（重生当干身，见类注释存档口径）
	if (Survival && !Survival->IsAlive())
	{
		if (Wetness01 > 0.f)
		{
			Wetness01 = 0.f;
			LastNetRatePerSec = 0.f;
			UpdateLevel();
		}
		EnsureTimerInterval(IdleIntervalSeconds);
		return;
	}

	// 涉水状态走水域静态查询（共享状态，绑任意实例口径的无实例版）
	const ELDWadingDepth WadingDepth =
		ALDWaterVolume::GetPlayerWadingDepth(Owner);
	const bool bWading = WadingDepth != ELDWadingDepth::None;
	const bool bWadingWetTimerActive =
		ALDWaterVolume::GetPlayerWetRemainingSeconds(Owner) > 0.f;

	const bool bActive = bRaining || Wetness01 > 0.f || bWading
		|| bWadingWetTimerActive;
	EnsureTimerInterval(bActive ? ActiveIntervalSeconds : IdleIntervalSeconds);
	if (!bActive)
	{
		// 干爽晴天心跳：只到这里，零射线零扫描
		bSheltered = false;
		bNearLitCampfire = false;
		LastNetRatePerSec = 0.f;
		return;
	}

	// 处境判定：避雨射线与篝火缓存只在活跃拍跑
	bSheltered = TraceSheltered();
	CampfireCacheAgeSeconds += DeltaSeconds;
	if (CampfireCacheAgeSeconds >= 4.f)
	{
		RefreshCampfireCache();
	}
	bNearLitCampfire = CheckNearLitCampfire();

	// ---- 湿身值增减 ----
	float NetRatePerSec = 0.f;
	if (bWading)
	{
		// 涉水趋近水深目标（只升不降：湿透后退到浅水不立刻变干）
		const float Target = WadingDepth == ELDWadingDepth::Deep
			? 1.f : FMath::Clamp(ShallowWadingWetTarget, 0.f, 1.f);
		if (Wetness01 < Target)
		{
			NetRatePerSec = WadingWetRatePerSec;
			Wetness01 = FMath::Min(Target,
				Wetness01 + WadingWetRatePerSec * DeltaSeconds);
		}
	}
	else
	{
		// 变干速率取处境较快者（篝火 > 避雨 > 自然），不叠乘；
		// 露天淋雨的打湿与变干相减（雨中篝火旁净变干，见类注释）
		float DryRatePerSec = NaturalDryRatePerSec;
		if (bSheltered)
		{
			DryRatePerSec = FMath::Max(DryRatePerSec, ShelteredDryRatePerSec);
		}
		if (bNearLitCampfire)
		{
			DryRatePerSec = FMath::Max(DryRatePerSec, CampfireDryRatePerSec);
		}
		const float WetRatePerSec = (bRaining && !bSheltered)
			? RainWetRatePerSec : 0.f;
		NetRatePerSec = WetRatePerSec - DryRatePerSec;
		// 干爽时不做负累积；已湿透时打湿不再涨（钳制统一处理）
		Wetness01 = FMath::Clamp(
			Wetness01 + NetRatePerSec * DeltaSeconds, 0.f, 1.f);
		if (Wetness01 <= 0.f && NetRatePerSec < 0.f)
		{
			NetRatePerSec = 0.f;
		}
	}
	LastNetRatePerSec = NetRatePerSec;
	UpdateLevel();

	// ---- 体温结算（统一口径：只补差额，见类注释）----
	if (!Survival)
	{
		return;
	}
	const float DesiredWetCoolingPerSec = Wetness01 * MaxWetCoolingPerSec;
	float AlreadyAppliedPerSec = 0.f;
	if (bWading || bWadingWetTimerActive)
	{
		// 水域涉水降温（0.06/0.12）与出水湿身降温（0.03）都 >=
		// 目标上限，按镜像值记账；雨淋湿身与涉水湿身不叠加
		AlreadyAppliedPerSec = FMath::Max(AlreadyAppliedPerSec,
			AssumedWadingWetCoolingPerSec);
	}
	if (bRaining && !bSheltered)
	{
		// 露天淋雨生存组件已施加 0.04/s，覆盖湿身目标上限
		AlreadyAppliedPerSec = FMath::Max(AlreadyAppliedPerSec,
			AssumedSurvivalRainCoolingPerSec);
	}
	const float IncrementalCoolingPerSec = FMath::Max(0.f,
		DesiredWetCoolingPerSec - AlreadyAppliedPerSec);
	float TemperatureDelta = -IncrementalCoolingPerSec * DeltaSeconds;
	if (bRaining && bSheltered
		&& bOffsetSurvivalRainCoolingWhenSheltered)
	{
		// 抵消生存组件避雨时仍无差别施加的淋雨降温（见类注释）
		TemperatureDelta += AssumedSurvivalRainCoolingPerSec * DeltaSeconds;
	}
	if (TemperatureDelta != 0.f)
	{
		Survival->AddBodyTemperature(TemperatureDelta);
	}
}

void ULDWetnessComponent::UpdateLevel()
{
	// 滞回阈值：升档 0.25/0.60/0.95，降档 0.18/0.52/0.88，
	// 防在阈值边来回蹭时 HUD/Toast 抖动
	ELDWetnessLevel NewLevel = Level;
	switch (Level)
	{
	case ELDWetnessLevel::Dry:
		if (Wetness01 >= 0.95f)      NewLevel = ELDWetnessLevel::Soaked;
		else if (Wetness01 >= 0.60f) NewLevel = ELDWetnessLevel::Wet;
		else if (Wetness01 >= 0.25f) NewLevel = ELDWetnessLevel::Damp;
		break;
	case ELDWetnessLevel::Damp:
		if (Wetness01 >= 0.95f)      NewLevel = ELDWetnessLevel::Soaked;
		else if (Wetness01 >= 0.60f) NewLevel = ELDWetnessLevel::Wet;
		else if (Wetness01 < 0.18f)  NewLevel = ELDWetnessLevel::Dry;
		break;
	case ELDWetnessLevel::Wet:
		if (Wetness01 >= 0.95f)      NewLevel = ELDWetnessLevel::Soaked;
		else if (Wetness01 < 0.18f)  NewLevel = ELDWetnessLevel::Dry;
		else if (Wetness01 < 0.52f)  NewLevel = ELDWetnessLevel::Damp;
		break;
	case ELDWetnessLevel::Soaked:
		if (Wetness01 < 0.18f)       NewLevel = ELDWetnessLevel::Dry;
		else if (Wetness01 < 0.52f)  NewLevel = ELDWetnessLevel::Damp;
		else if (Wetness01 < 0.88f)  NewLevel = ELDWetnessLevel::Wet;
		break;
	}
	if (NewLevel == Level)
	{
		return;
	}
	const ELDWetnessLevel OldLevel = Level;
	Level = NewLevel;
	OnWetnessLevelChanged.Broadcast(OldLevel, NewLevel, Wetness01);
	if (NewLevel == ELDWetnessLevel::Soaked)
	{
		MaybeSendMessage(FText::FromString(
			TEXT("浑身湿透——找篝火或避雨处烤干")));
	}
	else if (NewLevel == ELDWetnessLevel::Damp
		&& OldLevel == ELDWetnessLevel::Dry)
	{
		MaybeSendMessage(FText::FromString(
			TEXT("衣服湿了，体温流失加快")));
	}
	else if (NewLevel == ELDWetnessLevel::Dry)
	{
		MaybeSendMessage(FText::FromString(TEXT("衣服干了")));
	}
}

void ULDWetnessComponent::MaybeSendMessage(const FText& Message)
{
	const double NowSeconds = GetWorld() ? GetWorld()->GetTimeSeconds() : 0.0;
	if (NowSeconds - LastMessageTimeSeconds < MessageCooldownSeconds)
	{
		return;
	}
	LastMessageTimeSeconds = NowSeconds;
	OnWetnessMessage.Broadcast(Message);
}

float ULDWetnessComponent::GetEstimatedDrySecondsRemaining() const
{
	if (Wetness01 <= 0.f || LastNetRatePerSec >= -KINDA_SMALL_NUMBER)
	{
		return -1.f;
	}
	return Wetness01 / -LastNetRatePerSec;
}

FText ULDWetnessComponent::GetLevelDisplayName(ELDWetnessLevel InLevel)
{
	switch (InLevel)
	{
	case ELDWetnessLevel::Damp:   return FText::FromString(TEXT("微湿"));
	case ELDWetnessLevel::Wet:    return FText::FromString(TEXT("湿透"));
	case ELDWetnessLevel::Soaked: return FText::FromString(TEXT("浑身湿透"));
	default:                      return FText::FromString(TEXT("干爽"));
	}
}

FText ULDWetnessComponent::GetStatusHintText() const
{
	if (Level == ELDWetnessLevel::Dry)
	{
		return FText::GetEmpty();
	}
	if (IsDryingByCampfire())
	{
		return FText::FromString(TEXT("篝火烘烤中 · 衣服快速变干"));
	}
	if (bRaining && bSheltered)
	{
		return FText::FromString(TEXT("避雨中 · 衣服渐干"));
	}
	if (bRaining && !bSheltered)
	{
		return Level == ELDWetnessLevel::Soaked
			? FText::FromString(TEXT("浑身湿透 · 体温流失加快，找地方避雨"))
			: FText::FromString(TEXT("淋雨中 · 衣服越来越湿"));
	}
	return FText::Format(
		FText::FromString(TEXT("衣服{0} · 体温流失加快，找篝火烤干")),
		GetLevelDisplayName(Level));
}

void ULDWetnessComponent::AddWetness01(float Delta)
{
	SetWetness01(Wetness01 + Delta);
}

void ULDWetnessComponent::SetWetness01(float NewWetness01)
{
	Wetness01 = FMath::Clamp(NewWetness01, 0.f, 1.f);
	UpdateLevel();
	if (Wetness01 > 0.f)
	{
		EnsureTimerInterval(ActiveIntervalSeconds);
	}
}

void ULDWetnessComponent::ClearWetness()
{
	Wetness01 = 0.f;
	LastNetRatePerSec = 0.f;
	UpdateLevel(); // 分档广播照常；「衣服干了」Toast 受节流约束
}

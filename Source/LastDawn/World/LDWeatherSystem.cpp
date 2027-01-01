#include "World/LDWeatherSystem.h"
#include "TimerManager.h"
#include "Kismet/GameplayStatics.h"
#include "LDPlayerCharacter.h"
#include "LDDayNightCycle.h"
#include "Systems/LDAcidRainComponent.h" // 酸雨调度触发
#include "Systems/LDColdSnapComponent.h" // 寒潮日反向互斥守卫
#include "World/LDBloodMoonManager.h" // 血月日避让
#include "World/LDHordeMigrationManager.h" // 尸潮日反向互斥守卫

ALDWeatherSystem::ALDWeatherSystem()
{
	PrimaryActorTick.bCanEverTick = false; // 手机架构：30s 定时器，不开 Tick
}

void ALDWeatherSystem::BeginPlay()
{
	Super::BeginPlay();
	SetWeather(ELDWeather::Clear,
		FMath::FRandRange(ClearMinSeconds, ClearMaxSeconds));
	GetWorldTimerManager().SetTimer(CheckTimer, this, &ALDWeatherSystem::AdvanceWeather,
		CheckIntervalSeconds, /*bLoop=*/true, CheckIntervalSeconds);
}

void ALDWeatherSystem::EndPlay(const EEndPlayReason::Type EndPlayReason)
{
	GetWorldTimerManager().ClearTimer(CheckTimer);
	GetWorldTimerManager().ClearTimer(AcidRainTimer);
	Super::EndPlay(EndPlayReason);
}

void ALDWeatherSystem::ForceWeather(ELDWeather NewWeather, float DurationSeconds)
{
	SetWeather(NewWeather, FMath::Max(10.f, DurationSeconds));
}

void ALDWeatherSystem::AdvanceWeather()
{
	if (GetWorld()->GetTimeSeconds() < WeatherEndsAt)
	{
		return;
	}
	const ELDWeather Next = RollNextWeather();
	const float Duration = (Next == ELDWeather::Clear)
		? FMath::FRandRange(ClearMinSeconds, ClearMaxSeconds)
		: FMath::FRandRange(BadMinSeconds, BadMaxSeconds);
	SetWeather(Next, Duration);
	if (Next == ELDWeather::Rain)
	{
		MaybeScheduleAcidRain();
	}
}

void ALDWeatherSystem::MaybeScheduleAcidRain()
{
	if (bAcidRainPending || AcidRainChancePerRain <= 0.f) return;
	// 昼夜守卫：只在白天且离入夜足够远（预告+全程在
	// DuskHour 前结束）才触发，避开夜袭/血月夜同晚叠加；
	// 无昼夜系统时不猜时刻、不触发（同搜刮刷新不猜天数口径）
	ALDDayNightCycle* DayNight = Cast<ALDDayNightCycle>(
		UGameplayStatics::GetActorOfClass(this, ALDDayNightCycle::StaticClass()));
	if (!DayNight || DayNight->IsNight()) return;
	const float GameHoursPerRealSecond = 24.f / FMath::Max(DayNight->DayLengthSeconds, 1.f);
	const float AcidEndHour = DayNight->TimeOfDay
		+ (AcidRainWarningSeconds + AcidRainDurationSeconds) * GameHoursPerRealSecond;
	if (AcidEndHour >= ALDDayNightCycle::DuskHour - 0.5f) return;
	if (DayNight->DayCount <= LastAcidRainDay) return; // 每日至多一场
	// 血月日当天不触发（当晚血月夜袭已够压迫，不叠酸雨）
	if (ALDBloodMoonManager* BloodMoon = Cast<ALDBloodMoonManager>(
		UGameplayStatics::GetActorOfClass(this, ALDBloodMoonManager::StaticClass())))
	{
		if (BloodMoon->IsBloodMoonDay(DayNight->DayCount)) return;
	}
	ALDPlayerCharacter* Player = Cast<ALDPlayerCharacter>(
		UGameplayStatics::GetPlayerCharacter(this, 0));
	// 寒潮日反向互斥（Docs/ColdSnap.md 接线点 4）：寒潮预告
	// 开始即记 LastColdSnapDay，当天不再掷酸雨（寒潮侧另有
	// 单侧让位兜底，双向守卫保证同日不叠两场白天事件）
	if (Player && Player->ColdSnap
		&& Player->ColdSnap->HasColdSnapOnDay(DayNight->DayCount)) return;
	// 尸潮日反向互斥（Docs/HordeMigration.md）：尸潮先触发
	// 占当日名额时当天不再掷酸雨（尸潮侧另查 HasAcidRainOnDay，
	// 双向守卫保证同日不叠两场白天大事件）
	if (ALDHordeMigrationManager::HasMigrationOnDay(DayNight->DayCount)) return;
	ULDAcidRainComponent* AcidRain = Player ? Player->AcidRain : nullptr;
	if (!AcidRain || AcidRain->IsAcidRaining()) return;
	if (FMath::FRand() >= AcidRainChancePerRain) return;
	LastAcidRainDay = DayNight->DayCount;
	bAcidRainPending = true;
	AcidRain->NotifyAcidRainApproaching(AcidRainWarningSeconds);
	GetWorldTimerManager().SetTimer(AcidRainTimer, this,
		&ALDWeatherSystem::StartScheduledAcidRain,
		FMath::Max(AcidRainWarningSeconds, 0.1f), /*bLoop=*/false);
}

void ALDWeatherSystem::StartScheduledAcidRain()
{
	bAcidRainPending = false;
	ALDPlayerCharacter* Player = Cast<ALDPlayerCharacter>(
		UGameplayStatics::GetPlayerCharacter(this, 0));
	if (ULDAcidRainComponent* AcidRain = Player ? Player->AcidRain : nullptr)
	{
		AcidRain->StartAcidRain(AcidRainDurationSeconds);
	}
}

ELDWeather ALDWeatherSystem::RollNextWeather() const
{
	// 权重：晴 55 / 雨 20 / 雾 15 / 沙尘暴 10；不与当前相同（沙尘暴不连刷）
	for (int32 Attempt = 0; Attempt < 8; ++Attempt)
	{
		const float Roll = FMath::FRandRange(0.f, 100.f);
		ELDWeather Candidate = ELDWeather::Clear;
		if (Roll >= 90.f)      Candidate = ELDWeather::DustStorm;
		else if (Roll >= 75.f) Candidate = ELDWeather::Fog;
		else if (Roll >= 55.f) Candidate = ELDWeather::Rain;
		if (Candidate != CurrentWeather)
		{
			return Candidate;
		}
	}
	return ELDWeather::Clear;
}

void ALDWeatherSystem::SetWeather(ELDWeather NewWeather, float DurationSeconds)
{
	const ELDWeather Old = CurrentWeather;
	CurrentWeather = NewWeather;
	WeatherEndsAt = GetWorld()->GetTimeSeconds() + DurationSeconds;
	if (Old != NewWeather)
	{
		OnWeatherChanged.Broadcast(Old, NewWeather);
	}
}

float ALDWeatherSystem::GetSurvivalDrainMultiplier() const
{
	switch (CurrentWeather)
	{
	case ELDWeather::DustStorm: return 1.35f;
	case ELDWeather::Rain:      return 1.1f;  // 失温
	default:                    return 1.f;
	}
}

float ALDWeatherSystem::GetWaterDrainMultiplier() const
{
	// 雨天可接水、水分压力低；沙尘暴口渴加剧
	switch (CurrentWeather)
	{
	case ELDWeather::Rain:      return 0.6f;
	case ELDWeather::DustStorm: return 1.4f;
	default:                    return 1.f;
	}
}

float ALDWeatherSystem::GetInfectedSenseMultiplier() const
{
	switch (CurrentWeather)
	{
	case ELDWeather::Rain:      return 0.85f;
	case ELDWeather::Fog:       return 0.7f;
	case ELDWeather::DustStorm: return 1.15f;
	default:                    return 1.f;
	}
}

float ALDWeatherSystem::GetVisibilityMeters() const
{
	switch (CurrentWeather)
	{
	case ELDWeather::Rain:      return 120.f;
	case ELDWeather::Fog:       return 45.f;
	case ELDWeather::DustStorm: return 30.f;
	default:                    return 300.f;
	}
}

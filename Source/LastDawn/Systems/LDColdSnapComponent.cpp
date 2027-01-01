#include "Systems/LDColdSnapComponent.h"
#include "Audio/LDAudioManager.h"
#include "CollisionQueryParams.h"
#include "Engine/World.h"
#include "GameFramework/Actor.h"
#include "Kismet/GameplayStatics.h"
#include "TimerManager.h"
#include "LDDayNightCycle.h"
#include "LDQualitySettings.h"
#include "LDSurvivalComponent.h"
#include "Systems/LDAcidRainComponent.h"
#include "Systems/LDSeasonComponent.h" // 冬季寒潮更频（掷骰读当前季节）
#include "Systems/LDWetnessComponent.h"
#include "World/LDBloodMoonManager.h"
#include "World/LDCampfire.h"

namespace
{
// 寒潮专属风声开关（Catalog 第 27 槽 ColdSnapWindLoop，见
// Docs/ColdSnap.md 音频节）：开场边沿开、结束/销毁边沿关，
// 预告期不开（与 GameMode 节拍 SetWindIntensity(1.0) 拉满
// 同时机；本开关只换风声资产、风强只调音量，两者正交）。
// 音频管理器不存在/资产缺失时静默（管理器内部口径）。
void SyncColdSnapWindAudio(const UObject* WorldContext, bool bActive)
{
	if (ULDAudioManager* Audio = ULDAudioManager::Get(WorldContext))
	{
		Audio->SetColdSnapAmbient(bActive);
	}
}
} // namespace

ULDColdSnapComponent::ULDColdSnapComponent()
{
	PrimaryComponentTick.bCanEverTick = false; // 无 Tick，定时器分级（见头文件）
}

void ULDColdSnapComponent::BeginPlay()
{
	Super::BeginPlay();
	EnsureComponentsCached();
	LastStepTimeSeconds = GetWorld() ? GetWorld()->GetTimeSeconds() : 0.0;
	// 平时 10s 心跳判黎明掷骰（只读昼夜字段，零射线零扫描）
	EnsureTimerInterval(IdleIntervalSeconds);
}

void ULDColdSnapComponent::EndPlay(const EEndPlayReason::Type EndPlayReason)
{
	// 进行中被销毁/切关卡：关寒潮风声层切回普通风声（事件态
	// 不进存档，读档/新关卡按无寒潮处理，见 Docs/ColdSnap.md）
	SyncColdSnapWindAudio(this, /*bActive=*/false);
	if (UWorld* World = GetWorld())
	{
		World->GetTimerManager().ClearTimer(StepTimer);
	}
	Super::EndPlay(EndPlayReason);
}

void ULDColdSnapComponent::EnsureTimerInterval(float IntervalSeconds)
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
		&ULDColdSnapComponent::Step, IntervalSeconds, /*bLoop=*/true,
		IntervalSeconds);
}

void ULDColdSnapComponent::EnsureComponentsCached()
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
	if (!CachedWetness.IsValid())
	{
		CachedWetness = Owner->FindComponentByClass<ULDWetnessComponent>();
	}
	if (!CachedAcidRain.IsValid())
	{
		CachedAcidRain = Owner->FindComponentByClass<ULDAcidRainComponent>();
	}
}

ALDDayNightCycle* ULDColdSnapComponent::ResolveDayNight()
{
	if (CachedDayNight.IsValid())
	{
		return CachedDayNight.Get();
	}
	// 发现失败节流重试（关卡未放昼夜时不每拍全图扫描，同生存组件口径）
	const double NowSeconds = GetWorld() ? GetWorld()->GetTimeSeconds() : 0.0;
	if (NowSeconds < EnvLookupCooldown)
	{
		return nullptr;
	}
	EnvLookupCooldown = static_cast<float>(NowSeconds) + 30.f;
	CachedDayNight = Cast<ALDDayNightCycle>(
		UGameplayStatics::GetActorOfClass(this, ALDDayNightCycle::StaticClass()));
	return CachedDayNight.Get();
}

ALDBloodMoonManager* ULDColdSnapComponent::ResolveBloodMoon()
{
	if (CachedBloodMoon.IsValid())
	{
		return CachedBloodMoon.Get();
	}
	// 与昼夜共用节流时钟：任一发现失败都等 30s 再扫，防双扫描
	const double NowSeconds = GetWorld() ? GetWorld()->GetTimeSeconds() : 0.0;
	if (NowSeconds < EnvLookupCooldown)
	{
		return nullptr;
	}
	EnvLookupCooldown = static_cast<float>(NowSeconds) + 30.f;
	CachedBloodMoon = Cast<ALDBloodMoonManager>(
		UGameplayStatics::GetActorOfClass(this, ALDBloodMoonManager::StaticClass()));
	return CachedBloodMoon.Get();
}

float ULDColdSnapComponent::SecondsUntilDusk() const
{
	// -1 = 无昼夜系统（不钳）；0 = 已入夜（不可开场）；>0 = 距入夜秒数
	const ALDDayNightCycle* DayNight = CachedDayNight.Get();
	if (!DayNight)
	{
		return -1.f;
	}
	if (DayNight->IsNight())
	{
		return 0.f;
	}
	const float GameHoursLeft = ALDDayNightCycle::DuskHour - DayNight->TimeOfDay;
	return FMath::Max(GameHoursLeft, 0.f) / 24.f
		* FMath::Max(DayNight->DayLengthSeconds, 1.f);
}

void ULDColdSnapComponent::MaybeRollAtDawn()
{
	if (!bAutoSchedule || bWarning || bActive)
	{
		return;
	}
	ALDDayNightCycle* DayNight = ResolveDayNight();
	if (!DayNight || DayNight->IsNight())
	{
		return; // 无昼夜不猜时刻、不触发（同酸雨调度口径）
	}
	const int32 Today = DayNight->DayCount;
	if (Today < FMath::Max(FirstEligibleDay, 1) || Today == LastRolledDay)
	{
		return;
	}
	// 黎明窗口外不补掷：睡过头/读档落正午当天直接跳过（不记
	// LastRolledDay 也无妨，窗口只会越走越远；次日黎明照常掷）
	if (DayNight->TimeOfDay < ALDDayNightCycle::DawnHour
		|| DayNight->TimeOfDay
			> ALDDayNightCycle::DawnHour + FMath::Max(DawnRollWindowHours, 0.f))
	{
		return;
	}
	// 一天至多掷一次：守卫拦截/没掷中都记账，防窗口内心跳反复掷
	LastRolledDay = Today;
	// 间隔守卫：两场之间至少隔 2 个完整天（差 >= MinDayGap）
	if (LastColdSnapDay > 0 && Today - LastColdSnapDay < FMath::Max(MinDayGap, 1))
	{
		return;
	}
	// 血月日不触发（当晚血月夜袭已够压迫，不叠寒潮，同酸雨口径）
	if (ALDBloodMoonManager* BloodMoon = ResolveBloodMoon())
	{
		if (BloodMoon->IsBloodMoonDay(Today))
		{
			return;
		}
	}
	// 酸雨同日互斥（本侧）：酸雨已在下当天不来寒潮
	EnsureComponentsCached();
	if (const ULDAcidRainComponent* AcidRain = CachedAcidRain.Get())
	{
		if (AcidRain->IsAcidRaining())
		{
			return;
		}
	}
	// 保证预告+全程入夜前结束，装不下当天不触发（DayLength 被
	// 调短时兜底；正常 1200s 一天黎明窗口内必然装得下）
	const float UntilDusk = SecondsUntilDusk();
	if (UntilDusk >= 0.f
		&& UntilDusk < FMath::Max(WarningSeconds, 0.f)
			+ FMath::Clamp(DurationSeconds, 1.f, FMath::Max(MaxDurationSeconds, 1.f)))
	{
		return;
	}
	// 四季概率修正（2027-01-01 集成批，数值见
	// Docs/SeasonSystem.md「冬季寒潮更频」）：冬季 x2
	// （0.12 -> 0.24，严冬寒潮更频）、夏季 x0.25
	// （0.12 -> 0.03，盛夏近乎不来）、春/秋不变；同体
	// 现查四季组件，找不到按基础概率。血月日/酸雨同日
	// 互斥与间隔守卫在上方已判，口径不变。只读
	// GetCurrentSeason 缓存不调 RefreshSeason（防清掉
	// 换季待广播 Toast）。
	float SeasonChanceScale = 1.f;
	if (const ULDSeasonComponent* Season = GetOwner()
		? GetOwner()->FindComponentByClass<ULDSeasonComponent>() : nullptr)
	{
		switch (Season->GetCurrentSeason())
		{
		case ELDSeason::Winter: SeasonChanceScale = 2.f;   break;
		case ELDSeason::Summer: SeasonChanceScale = 0.25f; break;
		default: break; // 春/秋基础概率
		}
	}
	if (FMath::FRand() >= FMath::Clamp(
		DailyChance01 * SeasonChanceScale, 0.f, 1.f))
	{
		return;
	}
	// 预告开始即记账：天气系统反向互斥（HasColdSnapOnDay）从
	// 预告期起生效，防预告 60s 内酸雨被掷出来同日叠加
	LastColdSnapDay = Today;
	BeginWarning();
}

void ULDColdSnapComponent::BeginWarning()
{
	bWarning = true;
	bExposureWarnedThisEvent = false;
	WarningRemainingSeconds = FMath::Max(WarningSeconds, 0.f);
	EnsureComponentsCached();
	EnsureTimerInterval(ActiveIntervalSeconds);
	OnColdSnapApproaching.Broadcast(WarningRemainingSeconds);
	MaybeSendMessage(FText::Format(
		FText::FromString(TEXT("寒潮将至——约 {0} 秒后寒风压境，找避风处或篝火")),
		FText::AsNumber(FMath::RoundToInt(WarningRemainingSeconds))),
		/*bForce=*/true);
	if (WarningRemainingSeconds <= 0.f)
	{
		BeginActive();
	}
}

void ULDColdSnapComponent::BeginActive()
{
	bWarning = false;
	WarningRemainingSeconds = 0.f;
	// 开场前复查互斥/入夜：预告期内酸雨开下或时刻被跳到夜里，
	// 本场取消（LastColdSnapDay 已记账，当天不再补掷/补开）
	EnsureComponentsCached();
	const ULDAcidRainComponent* AcidRain = CachedAcidRain.Get();
	const float UntilDusk = SecondsUntilDusk();
	if ((AcidRain && AcidRain->IsAcidRaining()) || UntilDusk == 0.f)
	{
		Intensity01 = 0.f;
		EnsureTimerInterval(IdleIntervalSeconds);
		OnColdSnapEnded.Broadcast(0.f, /*bEndedNaturally=*/false);
		MaybeSendMessage(FText::FromString(TEXT("寒潮散了——虚惊一场")),
			/*bForce=*/true);
		return;
	}
	float Duration = FMath::Clamp(DurationSeconds, 1.f,
		FMath::Max(MaxDurationSeconds, 1.f));
	if (UntilDusk > 0.f)
	{
		Duration = FMath::Min(Duration, UntilDusk); // 入夜前结束
	}
	bActive = true;
	RemainingSeconds = Duration;
	ElapsedSeconds = 0.f;
	SyncColdSnapWindAudio(this, /*bActive=*/true);
	// 先判一次避风再广播，HUD 收到开始事件时暴露状态已是真值
	bSheltered = ResolveSheltered();
	OnColdSnapStarted.Broadcast(Duration);
	OnExposureChanged.Broadcast(!bSheltered);
	MaybeSendMessage(FText::FromString(bSheltered
		? TEXT("寒潮到了——躲在避风处别出去")
		: TEXT("寒潮到了——寒风刺骨，找避风处或篝火")),
		/*bForce=*/true);
}

bool ULDColdSnapComponent::StartColdSnap(float InDurationSeconds)
{
	if (bWarning || bActive)
	{
		return false;
	}
	if (!GetWorld())
	{
		return false;
	}
	ResolveDayNight();
	const float UntilDusk = SecondsUntilDusk();
	if (UntilDusk == 0.f)
	{
		return false; // 已入夜不开场（寒潮是白天事件，夜里已有夜袭/血月）
	}
	// 手动触发同样记账，自动掷骰间隔守卫照常生效（见头文件）
	if (const ALDDayNightCycle* DayNight = CachedDayNight.Get())
	{
		LastColdSnapDay = DayNight->DayCount;
		LastRolledDay = DayNight->DayCount;
	}
	bExposureWarnedThisEvent = false;
	EnsureComponentsCached();
	EnsureTimerInterval(ActiveIntervalSeconds);
	// 手动触发跳过预告直接开场；时长钳制走 BeginActive 同口径，
	// 传入时长先写入 DurationSeconds 的临时覆盖不合适（会改配置），
	// 故此处按传入值直接开场、与 BeginActive 逻辑保持一致
	float Duration = FMath::Clamp(
		InDurationSeconds > 0.f ? InDurationSeconds : DurationSeconds,
		1.f, FMath::Max(MaxDurationSeconds, 1.f));
	if (UntilDusk > 0.f)
	{
		Duration = FMath::Min(Duration, UntilDusk);
	}
	bActive = true;
	RemainingSeconds = Duration;
	ElapsedSeconds = 0.f;
	SyncColdSnapWindAudio(this, /*bActive=*/true);
	bSheltered = ResolveSheltered();
	OnColdSnapStarted.Broadcast(Duration);
	OnExposureChanged.Broadcast(!bSheltered);
	MaybeSendMessage(FText::FromString(bSheltered
		? TEXT("寒潮到了——躲在避风处别出去")
		: TEXT("寒潮到了——寒风刺骨，找避风处或篝火")),
		/*bForce=*/true);
	return true;
}

bool ULDColdSnapComponent::StopColdSnap()
{
	if (bWarning)
	{
		bWarning = false;
		WarningRemainingSeconds = 0.f;
		Intensity01 = 0.f;
		EnsureTimerInterval(IdleIntervalSeconds);
		OnColdSnapEnded.Broadcast(0.f, /*bEndedNaturally=*/false);
		return true;
	}
	if (!bActive)
	{
		return false;
	}
	FinishColdSnap(/*bEndedNaturally=*/false);
	return true;
}

void ULDColdSnapComponent::FinishColdSnap(bool bEndedNaturally)
{
	const float ActualDuration = ElapsedSeconds;
	SyncColdSnapWindAudio(this, /*bActive=*/false);
	bActive = false;
	RemainingSeconds = 0.f;
	ElapsedSeconds = 0.f;
	Intensity01 = 0.f; // 自然结束已提前收尾淡出；提前结束视觉侧平滑收尾
	EnsureTimerInterval(IdleIntervalSeconds);
	OnExposureChanged.Broadcast(false);
	OnColdSnapEnded.Broadcast(ActualDuration, bEndedNaturally);
	if (bEndedNaturally)
	{
		MaybeSendMessage(FText::FromString(TEXT("寒潮过去了——风停了")),
			/*bForce=*/true);
	}
}

void ULDColdSnapComponent::Step()
{
	UWorld* World = GetWorld();
	if (!World)
	{
		return;
	}
	const double NowSeconds = World->GetTimeSeconds();
	// 实际间隔结算（心跳/活跃切换、暂停恢复都不漂移）；钳上限防
	// 切后台回来一拍把体温降穿（同湿身/酸雨口径）
	const float DeltaSeconds = LastStepTimeSeconds >= 0.0
		? FMath::Clamp(static_cast<float>(NowSeconds - LastStepTimeSeconds),
			0.f, 5.f)
		: ActiveIntervalSeconds;
	LastStepTimeSeconds = NowSeconds;
	if (DeltaSeconds <= 0.f)
	{
		return;
	}
	CampfireCacheAgeSeconds += DeltaSeconds;

	if (!bWarning && !bActive)
	{
		MaybeRollAtDawn();
		return;
	}

	// 强度指数趋近（预告预爬升/开场爬满/收尾淡出共用）
	const float Tau = FMath::Max(IntensityTauSeconds, 0.1f);
	const float Alpha = 1.f - FMath::Exp(-DeltaSeconds / Tau);

	if (bWarning)
	{
		Intensity01 += (WarningIntensityTarget - Intensity01) * Alpha;
		WarningRemainingSeconds -= DeltaSeconds;
		if (WarningRemainingSeconds <= 0.f)
		{
			BeginActive();
		}
		return;
	}

	// ---- 进行中 ----
	ElapsedSeconds += DeltaSeconds;
	RemainingSeconds -= DeltaSeconds;
	if (RemainingSeconds <= 0.f)
	{
		FinishColdSnap(/*bEndedNaturally=*/true);
		return;
	}
	EnsureComponentsCached();
	// 酸雨同现让位（同日互斥兜底：反向守卫未接时也不双叠）
	if (const ULDAcidRainComponent* AcidRain = CachedAcidRain.Get())
	{
		if (AcidRain->IsAcidRaining())
		{
			MaybeSendMessage(FText::FromString(TEXT("寒潮被酸雨压过去了")),
				/*bForce=*/true);
			FinishColdSnap(/*bEndedNaturally=*/false);
			return;
		}
	}
	// 入夜截断（睡眠跳时/调试改时间把寒潮拖进夜里时兜底，
	// 正常调度已保证入夜前结束）
	if (SecondsUntilDusk() == 0.f)
	{
		FinishColdSnap(/*bEndedNaturally=*/false);
		return;
	}

	const float IntensityTarget =
		RemainingSeconds <= FMath::Max(FadeOutSeconds, 0.f) ? 0.f : 1.f;
	Intensity01 = FMath::Clamp(
		Intensity01 + (IntensityTarget - Intensity01) * Alpha, 0.f, 1.f);

	UpdateSheltered(ResolveSheltered());
	if (bSheltered)
	{
		return; // 避风/篝火旁：寒潮降温与移速惩罚全停
	}
	// 死亡不结算降温（寒潮本身继续倒计时，世界事件不因死亡暂停）
	if (const ULDSurvivalComponent* Survival = CachedSurvival.Get())
	{
		if (!Survival->IsAlive())
		{
			return;
		}
	}
	if (!bExposureWarnedThisEvent && Intensity01 > 0.5f)
	{
		bExposureWarnedThisEvent = true;
		MaybeSendMessage(FText::FromString(
			TEXT("寒风刺骨，体温在掉——立刻找避风处或篝火")), /*bForce=*/true);
	}
	ApplyCooling(DeltaSeconds);
}

void ULDColdSnapComponent::ApplyCooling(float DeltaSeconds)
{
	ULDSurvivalComponent* Survival = CachedSurvival.Get();
	if (!Survival || !Survival->IsAlive())
	{
		return;
	}
	float Wetness01 = 0.f;
	bool bRainingExposed = false;
	if (const ULDWetnessComponent* Wetness = CachedWetness.Get())
	{
		Wetness01 = FMath::Clamp(Wetness->GetWetness01(), 0.f, 1.f);
		bRainingExposed = Wetness->IsGettingWetFromRain();
	}
	// 只补差额（统一口径见头文件）：总降温 = max(既有, 寒潮目标)，
	// 湿透加重含在目标值里，不与淋雨/湿身降温叠加翻倍
	const float TargetPerSec = (FMath::Max(BaseCoolingPerSec, 0.f)
		+ FMath::Max(WetAggravationPerSec, 0.f) * Wetness01) * Intensity01;
	const float OtherPerSec = FMath::Max(
		bRainingExposed ? FMath::Max(AssumedRainCoolingPerSec, 0.f) : 0.f,
		FMath::Max(AssumedWetCoolingMaxPerSec, 0.f) * Wetness01);
	const float SupplementPerSec = FMath::Max(0.f, TargetPerSec - OtherPerSec);
	if (SupplementPerSec > 0.f)
	{
		Survival->AddBodyTemperature(-SupplementPerSec * DeltaSeconds);
	}
}

bool ULDColdSnapComponent::ResolveSheltered()
{
	if (bHasShelterOverride)
	{
		return bShelterOverrideValue;
	}
	if (TraceSheltered())
	{
		return true;
	}
	// 篝火取暖半径内全停（列表 4s 缓存刷新，同湿身口径）
	if (CampfireCacheAgeSeconds >= 4.f)
	{
		RefreshCampfireCache();
	}
	return CheckNearLitCampfire();
}

bool ULDColdSnapComponent::TraceSheltered() const
{
	const AActor* Owner = GetOwner();
	const UWorld* World = GetWorld();
	if (!Owner || !World)
	{
		return false;
	}
	// 与 LDWetnessComponent::TraceSheltered 同参数：头顶上方有
	// 静态遮挡视为屋檐/室内。只在寒潮结算拍调用（见 Step）。
	const FVector Location = Owner->GetActorLocation();
	FHitResult Hit;
	FCollisionQueryParams Params(SCENE_QUERY_STAT(LDColdSnapShelter), false);
	Params.AddIgnoredActor(Owner);
	return World->LineTraceSingleByChannel(Hit,
		Location + FVector(0.f, 0.f, 220.f),
		Location + FVector(0.f, 0.f, FMath::Max(ShelterTraceHeightCm, 300.f)),
		ECC_WorldStatic, Params);
}

void ULDColdSnapComponent::RefreshCampfireCache()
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

bool ULDColdSnapComponent::CheckNearLitCampfire() const
{
	const AActor* Owner = GetOwner();
	if (!Owner)
	{
		return false;
	}
	for (const TWeakObjectPtr<ALDCampfire>& Weak : CachedCampfires)
	{
		// GetWarmth01 熄灭/陷落恒 0，>0 即点燃取暖半径内（同湿身口径）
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

void ULDColdSnapComponent::UpdateSheltered(bool bNewSheltered)
{
	if (bNewSheltered == bSheltered)
	{
		return;
	}
	bSheltered = bNewSheltered;
	if (bActive)
	{
		OnExposureChanged.Broadcast(!bSheltered);
	}
}

void ULDColdSnapComponent::SetSheltered(bool bInSheltered)
{
	bHasShelterOverride = true;
	bShelterOverrideValue = bInSheltered;
	// 注入立即生效（不等下一拍），暴露翻转照常广播
	UpdateSheltered(bInSheltered);
}

void ULDColdSnapComponent::ClearShelteredOverride()
{
	bHasShelterOverride = false;
	if (bActive)
	{
		UpdateSheltered(ResolveSheltered());
	}
}

float ULDColdSnapComponent::GetWarningRemainingSeconds() const
{
	return bWarning ? FMath::Max(WarningRemainingSeconds, 0.f) : 0.f;
}

float ULDColdSnapComponent::GetColdSnapRemainingSeconds() const
{
	return bActive ? FMath::Max(RemainingSeconds, 0.f) : 0.f;
}

float ULDColdSnapComponent::GetColdSnapElapsedSeconds() const
{
	return bActive ? ElapsedSeconds : 0.f;
}

float ULDColdSnapComponent::GetVisualTint01() const
{
	// 画质档/热降级静默缩放，与酸雨视觉同口径（见头文件）；
	// WeatherVisuals 直接用本值混雾色、不要再缩放一遍
	float Scale = 1.f;
	switch (ULDQualitySettings::GetCurrentTier())
	{
	case ELDQualityTier::Smooth:  Scale = 0.6f;  break;
	case ELDQualityTier::Extreme: Scale = 1.15f; break;
	default: break; // Balanced 均衡档 x1
	}
	const int32 ThermalStep = ULDQualitySettings::GetThermalStep();
	if (ThermalStep == 1)      Scale *= 0.85f;
	else if (ThermalStep == 2) Scale *= 0.7f;
	else if (ThermalStep >= 3) Scale *= 0.55f;
	return FMath::Clamp(Intensity01 * Scale, 0.f, 1.f);
}

float ULDColdSnapComponent::GetMoveSpeedMultiplier() const
{
	if (!IsExposedToColdSnap())
	{
		return 1.f;
	}
	return FMath::Lerp(1.f,
		FMath::Clamp(ExposedMoveSpeedMultiplier, 0.1f, 1.f), Intensity01);
}

FText ULDColdSnapComponent::GetStatusHintText() const
{
	if (bWarning)
	{
		return FText::FromString(TEXT("寒潮将至 · 找避风处或篝火"));
	}
	if (!bActive)
	{
		return FText::GetEmpty();
	}
	if (bSheltered)
	{
		return FText::FromString(TEXT("寒潮 · 避风中，别出去"));
	}
	// 湿透时提示加重（湿衣服+寒风降温最快，见头文件数值）
	if (const ULDWetnessComponent* Wetness = CachedWetness.Get())
	{
		if (Wetness->IsSoaked())
		{
			return FText::FromString(TEXT("寒潮 · 浑身湿透挨冻，立刻找篝火烤干"));
		}
	}
	return FText::FromString(TEXT("寒潮 · 露天挨冻，找避风处或篝火"));
}

void ULDColdSnapComponent::MaybeSendMessage(const FText& Message, bool bForce)
{
	const double NowSeconds = GetWorld() ? GetWorld()->GetTimeSeconds() : 0.0;
	if (!bForce && NowSeconds - LastMessageTimeSeconds < MessageCooldownSeconds)
	{
		return;
	}
	LastMessageTimeSeconds = NowSeconds;
	OnColdSnapMessage.Broadcast(Message);
}

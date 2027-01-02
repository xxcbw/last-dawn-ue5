#include "Systems/LDWeatherForecastComponent.h"
#include "Engine/World.h"
#include "GameFramework/Actor.h"
#include "Kismet/GameplayStatics.h"
#include "TimerManager.h"
#include "LDDayNightCycle.h"
#include "Systems/LDAcidRainComponent.h"
#include "Systems/LDColdSnapComponent.h"
#include "Systems/LDSeasonComponent.h"
#include "World/LDBloodMoonManager.h"
#include "World/LDDistressSignal.h"
#include "World/LDHordeMigrationManager.h"
#include "World/LDWeatherSystem.h"

// 公式总览（数值表与推导见 Docs/WeatherForecast.md）：
// - 寒潮明日概率 = DailyChance01 * 明日季节修正（冬 x2 / 夏 x0.25 /
//   春秋 x1，与寒潮黎明掷骰同一修正表），间隔/首日/血月日守卫命中
//   记 0（bBlockedByGuard）。实际掷骰在明日黎明，本值是估计。
// - 酸雨明日概率 = 1-(1-AcidRainChancePerRain)^E，E=明日白天期望
//   转入普通雨次数，由天气时长参数与白天真实秒数估算（见
//   BuildAcidRainEntry）；血月日记 0。天气系统无季节修正，不编造。
// - 血月明日 = IsBloodMoonDay(Today+1) 周期确定，概率 1/0。
// - 尸潮明日概率 = 1-(1-TriggerChancePerCheck*明日季节感染倍率)^N，
//   N=窗口游戏时换算的排期检查拍数；间隔/首日/血月日/总开关守卫
//   命中记 0。同日互斥（寒潮/酸雨/求救先占）未扣——本值是上界估计。
// - 求救明日概率 = 保底触发（GuaranteedHour 必发）扣除尸潮占名额
//   让位：(1-尸潮明日概率) * 0.95（0.05 留给选区失败等尾部情况）；
//   血月日/总开关关记 0。求救近乎每日必发，标题行不拿它当头条
//   （日常事件，见 RecomputeForecast 头条选取），全文行如实报。

ULDWeatherForecastComponent::ULDWeatherForecastComponent()
{
	PrimaryComponentTick.bCanEverTick = false; // 无 Tick，委托+定时器
}

void ULDWeatherForecastComponent::BeginPlay()
{
	Super::BeginPlay();
	EnsureSourcesBound();
	// 首算静默（进游戏/重生不弹预报 Toast，HUD 小字与电台全文
	// 先备好；播报等黎明/黄昏边界，见类注释防刷屏口径）
	RecomputeForecast(/*bAllowBroadcast=*/false);
	ScheduleNextBoundary();
	if (UWorld* World = GetWorld())
	{
		World->GetTimerManager().SetTimer(SafetyTimer, this,
			&ULDWeatherForecastComponent::HandleSafetyCheck,
			SafetyIntervalSeconds, /*bLoop=*/true, SafetyIntervalSeconds);
	}
}

void ULDWeatherForecastComponent::EndPlay(
	const EEndPlayReason::Type EndPlayReason)
{
	if (UWorld* World = GetWorld())
	{
		World->GetTimerManager().ClearTimer(BoundaryTimer);
		World->GetTimerManager().ClearTimer(SafetyTimer);
	}
	Super::EndPlay(EndPlayReason);
}

void ULDWeatherForecastComponent::RefreshForecast(bool bAllowBroadcast)
{
	EnsureSourcesBound();
	RecomputeForecast(bAllowBroadcast);
	ScheduleNextBoundary();
}

void ULDWeatherForecastComponent::SetForecastAccuracyTier(
	ELDForecastAccuracyTier InTier)
{
	if (AccuracyTier == InTier)
	{
		return;
	}
	AccuracyTier = InTier;
	// 只收窄区间措辞，静默重算不补发 Toast（建气象站不刷屏）
	RecomputeForecast(/*bAllowBroadcast=*/false);
}

ELDForecastRisk ULDWeatherForecastComponent::GetTomorrowRisk(
	ELDForecastEvent Event) const
{
	for (const FLDWeatherForecastEntry& Entry : CachedEntries)
	{
		if (Entry.Event == Event)
		{
			return Entry.TomorrowRisk;
		}
	}
	return ELDForecastRisk::Unknown;
}

void ULDWeatherForecastComponent::HandleBoundary()
{
	EnsureSourcesBound();
	RecomputeForecast(/*bAllowBroadcast=*/true);
	ScheduleNextBoundary();
}

void ULDWeatherForecastComponent::ScheduleNextBoundary()
{
	UWorld* World = GetWorld();
	ALDDayNightCycle* DayNight = CachedDayNight.Get();
	if (!World || !DayNight)
	{
		return; // 无昼夜不排表，安全网发现昼夜后再排
	}
	// 距下一黎明/黄昏边界的游戏小时数 -> 真实秒数
	// （DayLengthSeconds 是一整天 24 游戏时的真实秒数）
	const float Hour = FMath::Fmod(
		FMath::Max(DayNight->TimeOfDay, 0.f), 24.f);
	float HoursUntilBoundary = 0.f;
	if (Hour < ALDDayNightCycle::DawnHour)
	{
		HoursUntilBoundary = ALDDayNightCycle::DawnHour - Hour;
	}
	else if (Hour < ALDDayNightCycle::DuskHour)
	{
		HoursUntilBoundary = ALDDayNightCycle::DuskHour - Hour;
	}
	else
	{
		HoursUntilBoundary = (24.f - Hour) + ALDDayNightCycle::DawnHour;
	}
	const float RealSecondsPerGameHour =
		FMath::Max(DayNight->DayLengthSeconds, 1.f) / 24.f;
	// +2s 缓冲：等昼夜边沿结算（曙光一日/夜袭开关）先落地，
	// 预报读到的天数/相位是边界之后的新值
	const float DelaySeconds =
		FMath::Max(HoursUntilBoundary * RealSecondsPerGameHour, 0.f) + 2.f;
	World->GetTimerManager().SetTimer(BoundaryTimer, this,
		&ULDWeatherForecastComponent::HandleBoundary, DelaySeconds,
		/*bLoop=*/false);
}

void ULDWeatherForecastComponent::HandleSafetyCheck()
{
	const bool bNewSource = EnsureSourcesBound();
	ALDDayNightCycle* DayNight = CachedDayNight.Get();
	if (!DayNight)
	{
		if (bNewSource)
		{
			RecomputeForecast(/*bAllowBroadcast=*/false);
		}
		return;
	}
	// 睡眠跳时/读档改天数不发委托：天数或昼夜相位与缓存不一致
	// 即外部跳变，静默重算并重排边界（不补发播报，防读档刷屏）
	const bool bJumped = !bHasComputed
		|| DayNight->DayCount != CachedDayCount
		|| DayNight->IsNight() != bCachedIsNight;
	if (bJumped || bNewSource)
	{
		RecomputeForecast(/*bAllowBroadcast=*/false);
		ScheduleNextBoundary();
	}
}

void ULDWeatherForecastComponent::EnsureOwnerComponentsCached()
{
	AActor* Owner = GetOwner();
	if (!Owner)
	{
		return;
	}
	if (!CachedAcidRain.IsValid())
	{
		CachedAcidRain = Owner->FindComponentByClass<ULDAcidRainComponent>();
	}
	if (!CachedColdSnap.IsValid())
	{
		CachedColdSnap = Owner->FindComponentByClass<ULDColdSnapComponent>();
	}
	if (!CachedSeason.IsValid())
	{
		CachedSeason = Owner->FindComponentByClass<ULDSeasonComponent>();
	}
}

bool ULDWeatherForecastComponent::EnsureSourcesBound()
{
	bool bNewSource = false;
	EnsureOwnerComponentsCached();

	// 同体组件委托：AddUniqueDynamic 天然防重复绑，每拍调用无害；
	// 组件后挂载（蓝图动态添加）也能在安全网一拍内接上
	if (ULDAcidRainComponent* AcidRain = CachedAcidRain.Get())
	{
		AcidRain->OnAcidRainStarted.AddUniqueDynamic(
			this, &ULDWeatherForecastComponent::HandleAcidRainStarted);
		AcidRain->OnAcidRainEnded.AddUniqueDynamic(
			this, &ULDWeatherForecastComponent::HandleAcidRainEnded);
	}
	if (ULDColdSnapComponent* ColdSnap = CachedColdSnap.Get())
	{
		ColdSnap->OnColdSnapApproaching.AddUniqueDynamic(
			this, &ULDWeatherForecastComponent::HandleColdSnapApproaching);
		ColdSnap->OnColdSnapStarted.AddUniqueDynamic(
			this, &ULDWeatherForecastComponent::HandleColdSnapStarted);
		ColdSnap->OnColdSnapEnded.AddUniqueDynamic(
			this, &ULDWeatherForecastComponent::HandleColdSnapEnded);
	}
	if (ULDSeasonComponent* Season = CachedSeason.Get())
	{
		Season->OnSeasonChanged.AddUniqueDynamic(
			this, &ULDWeatherForecastComponent::HandleSeasonChanged);
	}

	// 关卡 Actor：全已缓存且已绑则零扫描；缺任一才扫，失败节流
	const bool bAllWorldSources = CachedDayNight.IsValid()
		&& CachedWeather.IsValid() && CachedBloodMoon.IsValid()
		&& CachedHorde.IsValid() && CachedDistress.IsValid();
	if (!bAllWorldSources)
	{
		const double NowSeconds =
			GetWorld() ? GetWorld()->GetTimeSeconds() : 0.0;
		if (NowSeconds >= EnvLookupCooldownUntil)
		{
			EnvLookupCooldownUntil = NowSeconds + EnvLookupRetrySeconds;
			if (!CachedDayNight.IsValid())
			{
				CachedDayNight = Cast<ALDDayNightCycle>(
					UGameplayStatics::GetActorOfClass(
						this, ALDDayNightCycle::StaticClass()));
				bNewSource = bNewSource || CachedDayNight.IsValid();
			}
			if (!CachedWeather.IsValid())
			{
				CachedWeather = Cast<ALDWeatherSystem>(
					UGameplayStatics::GetActorOfClass(
						this, ALDWeatherSystem::StaticClass()));
				bNewSource = bNewSource || CachedWeather.IsValid();
			}
			if (!CachedBloodMoon.IsValid())
			{
				CachedBloodMoon = Cast<ALDBloodMoonManager>(
					UGameplayStatics::GetActorOfClass(
						this, ALDBloodMoonManager::StaticClass()));
				bNewSource = bNewSource || CachedBloodMoon.IsValid();
			}
			if (!CachedHorde.IsValid())
			{
				CachedHorde = Cast<ALDHordeMigrationManager>(
					UGameplayStatics::GetActorOfClass(
						this, ALDHordeMigrationManager::StaticClass()));
				bNewSource = bNewSource || CachedHorde.IsValid();
			}
			if (!CachedDistress.IsValid())
			{
				CachedDistress = Cast<ALDDistressSignal>(
					UGameplayStatics::GetActorOfClass(
						this, ALDDistressSignal::StaticClass()));
				bNewSource = bNewSource || CachedDistress.IsValid();
			}
		}
	}

	// 关卡 Actor 委托：实例身份变化才绑（AddUniqueDynamic 防重复，
	// 身份比对省掉每拍重复注册开销；旧实例销毁后其委托随之失效）
	if (ALDWeatherSystem* Weather = CachedWeather.Get())
	{
		if (BoundWeatherPtr != Weather)
		{
			BoundWeatherPtr = Weather;
			Weather->OnWeatherChanged.AddUniqueDynamic(
				this, &ULDWeatherForecastComponent::HandleWeatherChanged);
			bNewSource = true;
		}
	}
	if (ALDBloodMoonManager* BloodMoon = CachedBloodMoon.Get())
	{
		if (BoundBloodMoonPtr != BloodMoon)
		{
			BoundBloodMoonPtr = BloodMoon;
			BloodMoon->OnBloodMoonWarning.AddUniqueDynamic(
				this, &ULDWeatherForecastComponent::HandleBloodMoonEdge);
			BloodMoon->OnBloodMoonStarted.AddUniqueDynamic(
				this, &ULDWeatherForecastComponent::HandleBloodMoonEdge);
			BloodMoon->OnBloodMoonEnded.AddUniqueDynamic(
				this, &ULDWeatherForecastComponent::HandleBloodMoonEdge);
			bNewSource = true;
		}
	}
	if (ALDHordeMigrationManager* Horde = CachedHorde.Get())
	{
		if (BoundHordePtr != Horde)
		{
			BoundHordePtr = Horde;
			Horde->OnPhaseChanged.AddUniqueDynamic(
				this, &ULDWeatherForecastComponent::HandleHordePhaseChanged);
			bNewSource = true;
		}
	}
	if (ALDDistressSignal* Distress = CachedDistress.Get())
	{
		if (BoundDistressPtr != Distress)
		{
			BoundDistressPtr = Distress;
			Distress->OnPhaseChanged.AddUniqueDynamic(
				this,
				&ULDWeatherForecastComponent::HandleDistressPhaseChanged);
			bNewSource = true;
		}
	}
	return bNewSource;
}

bool ULDWeatherForecastComponent::ResolveTomorrowSeason(int32 Today,
	ELDSeason& OutSeason) const
{
	const ULDSeasonComponent* Season = CachedSeason.Get();
	if (!Season || Today <= 0)
	{
		return false;
	}
	OutSeason = Season->GetSeasonForDay(Today + 1);
	return true;
}

ELDForecastRisk ULDWeatherForecastComponent::RiskFromProbability(
	float Probability01) const
{
	if (Probability01 < 0.f)
	{
		return ELDForecastRisk::Unknown;
	}
	if (Probability01 >= FMath::Clamp(HighRiskThreshold01, 0.f, 1.f))
	{
		return ELDForecastRisk::High;
	}
	if (Probability01 >= FMath::Clamp(MediumRiskThreshold01, 0.f, 1.f))
	{
		return ELDForecastRisk::Medium;
	}
	return ELDForecastRisk::Low;
}

FText ULDWeatherForecastComponent::MakeRangeText(float Probability01,
	bool bDeterministic, bool bBlockedByGuard) const
{
	if (Probability01 < 0.f || bDeterministic || bBlockedByGuard)
	{
		return FText::GetEmpty();
	}
	// 区间半宽按准确率档（百分点）：粗略 ±15 / 标准 ±8 / 精确 ±4（气象站+信号塔双完好）。
	// 上下限取整到 5 的倍数，文案不装精确（预报不是全知）
	float HalfWidth = 0.15f;
	if (AccuracyTier == ELDForecastAccuracyTier::Standard)
	{
		HalfWidth = 0.08f;
	}
	else if (AccuracyTier == ELDForecastAccuracyTier::Precise)
	{
		HalfWidth = 0.04f;
	}
	const int32 LowPercent = FMath::Clamp(
		FMath::FloorToInt((Probability01 - HalfWidth) * 20.f) * 5, 0, 100);
	const int32 HighPercent = FMath::Clamp(
		FMath::CeilToInt((Probability01 + HalfWidth) * 20.f) * 5, 0, 100);
	if (LowPercent >= HighPercent)
	{
		return FText::Format(FText::FromString(TEXT("约 {0}%")),
			FText::AsNumber(FMath::Clamp(
				FMath::RoundToInt(Probability01 * 20.f) * 5, 0, 100)));
	}
	return FText::Format(FText::FromString(TEXT("约 {0}%~{1}%")),
		FText::AsNumber(LowPercent), FText::AsNumber(HighPercent));
}

FText ULDWeatherForecastComponent::EventDisplayName(ELDForecastEvent Event)
{
	switch (Event)
	{
	case ELDForecastEvent::AcidRain:
		return FText::FromString(TEXT("酸雨"));
	case ELDForecastEvent::ColdSnap:
		return FText::FromString(TEXT("寒潮"));
	case ELDForecastEvent::BloodMoon:
		return FText::FromString(TEXT("血月"));
	case ELDForecastEvent::HordeMigration:
		return FText::FromString(TEXT("尸潮迁徙"));
	case ELDForecastEvent::DistressSignal:
		return FText::FromString(TEXT("无线电求救"));
	default:
		return FText::GetEmpty();
	}
}

FText ULDWeatherForecastComponent::EventPrepHint(ELDForecastEvent Event)
{
	switch (Event)
	{
	case ELDForecastEvent::AcidRain:
		return FText::FromString(TEXT("备好屋檐路线，雨水先别直饮"));
	case ELDForecastEvent::ColdSnap:
		return FText::FromString(TEXT("备好篝火燃料，别湿着出门"));
	case ELDForecastEvent::BloodMoon:
		return FText::FromString(TEXT("提前加固营地，备足弹药"));
	case ELDForecastEvent::HordeMigration:
		return FText::FromString(TEXT("留意地图标记，可避可打"));
	case ELDForecastEvent::DistressSignal:
		return FText::FromString(TEXT("留好体力与弹药，随时出发救援"));
	default:
		return FText::GetEmpty();
	}
}

FText ULDWeatherForecastComponent::RiskDisplayName(ELDForecastRisk Risk)
{
	switch (Risk)
	{
	case ELDForecastRisk::High:
		return FText::FromString(TEXT("高"));
	case ELDForecastRisk::Medium:
		return FText::FromString(TEXT("中"));
	case ELDForecastRisk::Low:
		return FText::FromString(TEXT("低"));
	default:
		return FText::FromString(TEXT("未知"));
	}
}

void ULDWeatherForecastComponent::FillLineText(
	FLDWeatherForecastEntry& Entry) const
{
	if (Entry.TodayState == ELDForecastTodayState::Unknown)
	{
		Entry.LineText = FText::GetEmpty();
		Entry.RangeText = FText::GetEmpty();
		return;
	}
	Entry.RangeText = MakeRangeText(Entry.TomorrowProbability01,
		Entry.bDeterministic, Entry.bBlockedByGuard);
	const FText Name = EventDisplayName(Entry.Event);
	// 今日进行中/预告中优先讲今日（临场信息归各事件 Toast，
	// 预报行只作概览，不重复播报细节）
	if (Entry.TodayState == ELDForecastTodayState::Active)
	{
		Entry.LineText = FText::Format(
			FText::FromString(TEXT("今日：{0}进行中，{1}")),
			Name, EventPrepHint(Entry.Event));
		return;
	}
	if (Entry.TodayState == ELDForecastTodayState::Warning)
	{
		Entry.LineText = FText::Format(
			FText::FromString(TEXT("今日：{0}已发预告，{1}")),
			Name, EventPrepHint(Entry.Event));
		return;
	}
	if (Entry.bDeterministic && Entry.TomorrowProbability01 >= 1.f)
	{
		Entry.LineText = FText::Format(
			FText::FromString(TEXT("明日：{0}已排定，{1}")),
			Name, EventPrepHint(Entry.Event));
		return;
	}
	if (Entry.bBlockedByGuard)
	{
		Entry.LineText = FText::Format(
			FText::FromString(TEXT("明日：{0}排期上不会来（间隔/避让期）")),
			Name);
		return;
	}
	const FText RiskName = RiskDisplayName(Entry.TomorrowRisk);
	if (Entry.TomorrowRisk == ELDForecastRisk::Low)
	{
		Entry.LineText = FText::Format(
			FText::FromString(TEXT("明日：{0}风险低（{1}）")),
			Name, Entry.RangeText);
		return;
	}
	Entry.LineText = FText::Format(
		FText::FromString(TEXT("明日：{0}风险{1}（{2}），{3}")),
		Name, RiskName, Entry.RangeText, EventPrepHint(Entry.Event));
}

FLDWeatherForecastEntry ULDWeatherForecastComponent::BuildAcidRainEntry(
	int32 Today) const
{
	FLDWeatherForecastEntry Entry;
	Entry.Event = ELDForecastEvent::AcidRain;
	const ULDAcidRainComponent* AcidRain = CachedAcidRain.Get();
	const ALDWeatherSystem* Weather = CachedWeather.Get();
	if (!AcidRain || !Weather || Today <= 0)
	{
		return Entry; // 来源缺失：Unknown 空行，全文不报
	}
	if (AcidRain->IsAcidRaining())
	{
		Entry.TodayState = ELDForecastTodayState::Active;
	}
	else if (AcidRain->IsAcidRainPending())
	{
		// 已排定待落（预告期）：真口 IsAcidRainPending 区分
		Entry.TodayState = ELDForecastTodayState::Warning;
	}
	else if (Weather->HasAcidRainOnDay(Today))
	{
		Entry.TodayState = ELDForecastTodayState::DoneToday;
	}
	else
	{
		Entry.TodayState = ELDForecastTodayState::None;
	}

	// 明日：血月日天气系统不掷酸雨（MaybeScheduleAcidRain 守卫）
	if (const ALDBloodMoonManager* BloodMoon = CachedBloodMoon.Get())
	{
		if (BloodMoon->IsBloodMoonDay(Today + 1))
		{
			Entry.TomorrowProbability01 = 0.f;
			Entry.bBlockedByGuard = true;
			Entry.TomorrowRisk = ELDForecastRisk::Low;
			FillLineText(Entry);
			return Entry;
		}
	}
	// 期望转入普通雨次数 E：白天真实秒数 / 平均天气段长 * 转雨
	// 权重占比。权重晴55/雨20/雾15/沙尘10（RollNextWeather），
	// 平均段长按权重混合晴段与恶劣段均值；转雨占比取 20/80
	// （排除当前天气后的近似）。均为估计，Docs 写明假设。
	float DaytimeSeconds = 650.f; // DayLength 1200 * 13/24 兜底
	if (const ALDDayNightCycle* DayNight = CachedDayNight.Get())
	{
		DaytimeSeconds = FMath::Max(DayNight->DayLengthSeconds, 1.f)
			* (ALDDayNightCycle::DuskHour - ALDDayNightCycle::DawnHour)
			/ 24.f;
	}
	const float ClearMean = 0.5f
		* (Weather->ClearMinSeconds + Weather->ClearMaxSeconds);
	const float BadMean = 0.5f
		* (Weather->BadMinSeconds + Weather->BadMaxSeconds);
	const float MeanSegmentSeconds = FMath::Max(
		0.55f * ClearMean + 0.45f * BadMean, 1.f);
	const float ExpectedRainEntries =
		(DaytimeSeconds / MeanSegmentSeconds) * 0.25f;
	const float ChancePerRain =
		FMath::Clamp(Weather->AcidRainChancePerRain, 0.f, 1.f);
	Entry.TomorrowProbability01 = FMath::Clamp(
		1.f - FMath::Pow(1.f - ChancePerRain, ExpectedRainEntries),
		0.f, 1.f);
	Entry.TomorrowRisk = RiskFromProbability(Entry.TomorrowProbability01);
	FillLineText(Entry);
	return Entry;
}

FLDWeatherForecastEntry ULDWeatherForecastComponent::BuildColdSnapEntry(
	int32 Today) const
{
	FLDWeatherForecastEntry Entry;
	Entry.Event = ELDForecastEvent::ColdSnap;
	const ULDColdSnapComponent* ColdSnap = CachedColdSnap.Get();
	if (!ColdSnap || Today <= 0)
	{
		return Entry;
	}
	if (ColdSnap->IsColdSnapActive())
	{
		Entry.TodayState = ELDForecastTodayState::Active;
	}
	else if (ColdSnap->IsColdSnapApproaching())
	{
		Entry.TodayState = ELDForecastTodayState::Warning;
	}
	else if (ColdSnap->HasColdSnapOnDay(Today))
	{
		Entry.TodayState = ELDForecastTodayState::DoneToday;
	}
	else
	{
		Entry.TodayState = ELDForecastTodayState::None;
	}

	const int32 Tomorrow = Today + 1;
	// 守卫镜像寒潮黎明掷骰（MaybeRollAtDawn）：总开关/首日/
	// 间隔/血月日任一命中，明日排期上不会来
	bool bBlocked = !ColdSnap->bAutoSchedule
		|| Tomorrow < FMath::Max(ColdSnap->FirstEligibleDay, 1);
	const int32 LastDay = ColdSnap->GetLastColdSnapDay();
	if (LastDay > 0
		&& Tomorrow - LastDay < FMath::Max(ColdSnap->MinDayGap, 1))
	{
		bBlocked = true;
	}
	if (const ALDBloodMoonManager* BloodMoon = CachedBloodMoon.Get())
	{
		if (BloodMoon->IsBloodMoonDay(Tomorrow))
		{
			bBlocked = true;
		}
	}
	if (bBlocked)
	{
		Entry.TomorrowProbability01 = 0.f;
		Entry.bBlockedByGuard = true;
		Entry.TomorrowRisk = ELDForecastRisk::Low;
		FillLineText(Entry);
		return Entry;
	}
	// 季节修正与掷骰处同一张表（冬 x2 / 夏 x0.25 / 春秋 x1）；
	// 掷骰读明日黎明的当前季节，此处用 GetSeasonForDay(Tomorrow)
	// 预判同一值。无四季组件按 x1（同掷骰处兜底）。
	float SeasonScale = 1.f;
	ELDSeason TomorrowSeason = ELDSeason::Autumn;
	if (ResolveTomorrowSeason(Today, TomorrowSeason))
	{
		if (TomorrowSeason == ELDSeason::Winter)
		{
			SeasonScale = 2.f;
		}
		else if (TomorrowSeason == ELDSeason::Summer)
		{
			SeasonScale = 0.25f;
		}
	}
	Entry.TomorrowProbability01 = FMath::Clamp(
		ColdSnap->DailyChance01 * SeasonScale, 0.f, 1.f);
	Entry.TomorrowRisk = RiskFromProbability(Entry.TomorrowProbability01);
	FillLineText(Entry);
	return Entry;
}

FLDWeatherForecastEntry ULDWeatherForecastComponent::BuildBloodMoonEntry(
	int32 Today) const
{
	FLDWeatherForecastEntry Entry;
	Entry.Event = ELDForecastEvent::BloodMoon;
	const ALDBloodMoonManager* BloodMoon = CachedBloodMoon.Get();
	const ALDDayNightCycle* DayNight = CachedDayNight.Get();
	if (!BloodMoon || Today <= 0)
	{
		return Entry;
	}
	Entry.bDeterministic = true;
	if (BloodMoon->IsBloodMoonActive())
	{
		Entry.TodayState = ELDForecastTodayState::Active;
	}
	else if (BloodMoon->IsBloodMoonDay(Today))
	{
		// 血月日白天：今晚即血月夜，属今日预告（头条优先讲今晚）
		Entry.TodayState = ELDForecastTodayState::Warning;
	}
	else if (BloodMoon->IsBloodMoonDay(Today + 1) && DayNight
		&& DayNight->IsNight())
	{
		// 血月前夜：官方预警已在入夜广播（OnBloodMoonWarning）
		Entry.TodayState = ELDForecastTodayState::Warning;
	}
	else
	{
		Entry.TodayState = ELDForecastTodayState::None;
	}
	// 明日是否血月日是周期确定值（CycleDays 默认 7）
	const bool bTomorrowBloodMoon = BloodMoon->IsBloodMoonDay(Today + 1);
	Entry.TomorrowProbability01 = bTomorrowBloodMoon ? 1.f : 0.f;
	Entry.TomorrowRisk = bTomorrowBloodMoon
		? ELDForecastRisk::High : ELDForecastRisk::Low;
	FillLineText(Entry);
	if (Entry.TodayState == ELDForecastTodayState::Warning
		&& BloodMoon->IsBloodMoonDay(Today))
	{
		Entry.LineText = FText::FromString(
			TEXT("今晚：血月尸潮来袭，提前加固营地，备足弹药"));
	}
	else if (Entry.TodayState == ELDForecastTodayState::Warning)
	{
		Entry.LineText = FText::FromString(
			TEXT("明日夜：血月已排定，提前加固营地，备足弹药"));
	}
	else if (!bTomorrowBloodMoon
		&& Entry.TodayState == ELDForecastTodayState::None)
	{
		// 非明日血月时报距下一轮天数，比「风险低」更有备战价值
		Entry.LineText = FText::Format(
			FText::FromString(TEXT("血月：距下一轮还有 {0} 天")),
			FText::AsNumber(
				FMath::Max(BloodMoon->GetDaysUntilNextBloodMoon(), 0)));
	}
	return Entry;
}

FLDWeatherForecastEntry ULDWeatherForecastComponent::BuildHordeEntry(
	int32 Today) const
{
	FLDWeatherForecastEntry Entry;
	Entry.Event = ELDForecastEvent::HordeMigration;
	const ALDHordeMigrationManager* Horde = CachedHorde.Get();
	if (!Horde || Today <= 0)
	{
		return Entry;
	}
	switch (Horde->GetPhase())
	{
	case ELDHordeMigrationPhase::Warning:
		Entry.TodayState = ELDForecastTodayState::Warning;
		break;
	case ELDHordeMigrationPhase::Migrating:
		Entry.TodayState = ELDForecastTodayState::Active;
		break;
	default:
		Entry.TodayState = ALDHordeMigrationManager::HasMigrationOnDay(Today)
			? ELDForecastTodayState::DoneToday
			: ELDForecastTodayState::None;
		break;
	}

	const int32 Tomorrow = Today + 1;
	bool bBlocked = !Horde->bEnabled
		|| Tomorrow < FMath::Max(Horde->FirstEligibleDay, 1);
	// 间隔守卫：HasMigrationOnDay 只认最近一股的天数，逐日回查
	// MinDayGap-1 天即可判定明日是否落在间隔内
	for (int32 Back = 1; Back < FMath::Max(Horde->MinDayGap, 1); ++Back)
	{
		if (ALDHordeMigrationManager::HasMigrationOnDay(Tomorrow - Back))
		{
			bBlocked = true;
			break;
		}
	}
	if (const ALDBloodMoonManager* BloodMoon = CachedBloodMoon.Get())
	{
		if (BloodMoon->IsBloodMoonDay(Tomorrow))
		{
			bBlocked = true;
		}
	}
	if (bBlocked)
	{
		Entry.TomorrowProbability01 = 0.f;
		Entry.bBlockedByGuard = true;
		Entry.TomorrowRisk = ELDForecastRisk::Low;
		FillLineText(Entry);
		return Entry;
	}
	// 季节修正镜像排期处：乘四季感染者倍率（夏1.15/秋1.05/
	// 春1.0/冬0.8），读明日季节原始参数表；无四季组件按 1
	float SeasonScale = 1.f;
	ELDSeason TomorrowSeason = ELDSeason::Autumn;
	if (const ULDSeasonComponent* Season = CachedSeason.Get())
	{
		if (ResolveTomorrowSeason(Today, TomorrowSeason))
		{
			SeasonScale = FMath::Clamp(
				Season->GetProfileForSeason(TomorrowSeason)
					.InfectedSpawnMultiplier,
				0.1f, 4.f);
		}
	}
	// 窗口内排期检查拍数 N：窗口游戏时 -> 真实秒 -> 除检查间隔
	float RealSecondsPerGameHour = 50.f; // DayLength 1200 兜底
	if (const ALDDayNightCycle* DayNight = CachedDayNight.Get())
	{
		RealSecondsPerGameHour =
			FMath::Max(DayNight->DayLengthSeconds, 1.f) / 24.f;
	}
	const float WindowHours = FMath::Max(
		Horde->WindowEndHour - Horde->WindowStartHour, 0.f);
	const float Checks = WindowHours * RealSecondsPerGameHour
		/ FMath::Max(Horde->ScheduleCheckSeconds, 1.f);
	const float ChancePerCheck = FMath::Clamp(
		Horde->TriggerChancePerCheck * SeasonScale, 0.f, 1.f);
	Entry.TomorrowProbability01 = FMath::Clamp(
		1.f - FMath::Pow(1.f - ChancePerCheck, Checks), 0.f, 1.f);
	Entry.TomorrowRisk = RiskFromProbability(Entry.TomorrowProbability01);
	FillLineText(Entry);
	return Entry;
}

FLDWeatherForecastEntry ULDWeatherForecastComponent::BuildDistressEntry(
	int32 Today, const FLDWeatherForecastEntry& HordeEntry) const
{
	FLDWeatherForecastEntry Entry;
	Entry.Event = ELDForecastEvent::DistressSignal;
	const ALDDistressSignal* Distress = CachedDistress.Get();
	const ALDDayNightCycle* DayNight = CachedDayNight.Get();
	if (!Distress || Today <= 0)
	{
		return Entry;
	}
	if (Distress->IsActive())
	{
		Entry.TodayState = ELDForecastTodayState::Active;
	}
	else if (ALDDistressSignal::HasDistressOnDay(Today)
		|| LastDistressSeenDay == Today)
	{
		// 真口 HasDistressOnDay（计数器+内存锚点，读档后仍
		// 准）为主；阶段委托内存锚点保留为兜底（主实例未
		// 认领等边缘时仍能判今日已发，见 Docs §7）。
		Entry.TodayState = ELDForecastTodayState::DoneToday;
	}
	else if (Distress->bEnabled && DayNight && !DayNight->IsNight()
		&& DayNight->TimeOfDay < Distress->WindowEndHour)
	{
		// 保底时刻前：今日大概率还会发信号（血月日除外）
		const ALDBloodMoonManager* BloodMoon = CachedBloodMoon.Get();
		Entry.TodayState = (BloodMoon && BloodMoon->IsBloodMoonDay(Today))
			? ELDForecastTodayState::None
			: ELDForecastTodayState::ExpectedToday;
	}
	else
	{
		Entry.TodayState = ELDForecastTodayState::None;
	}

	const int32 Tomorrow = Today + 1;
	bool bBlocked = !Distress->bEnabled;
	if (const ALDBloodMoonManager* BloodMoon = CachedBloodMoon.Get())
	{
		if (BloodMoon->IsBloodMoonDay(Tomorrow))
		{
			bBlocked = true;
		}
	}
	if (bBlocked)
	{
		Entry.TomorrowProbability01 = 0.f;
		Entry.bBlockedByGuard = true;
		Entry.TomorrowRisk = ELDForecastRisk::Low;
		FillLineText(Entry);
		return Entry;
	}
	// 保底必发，唯一系统性让位是尸潮先占当日名额（求救排期查
	// HasMigrationOnDay）；0.95 留选区失败等尾部。尸潮来源缺失
	// 时概率未知，按无让位估并在 Docs 标注上界口径。
	const float HordeProbability =
		FMath::Max(HordeEntry.TomorrowProbability01, 0.f);
	Entry.TomorrowProbability01 = FMath::Clamp(
		(1.f - HordeProbability) * 0.95f, 0.f, 1.f);
	Entry.TomorrowRisk = RiskFromProbability(Entry.TomorrowProbability01);
	FillLineText(Entry);
	if (Entry.TodayState == ELDForecastTodayState::ExpectedToday)
	{
		// 今日预计优先讲今日（保底时刻取真实参数，不写死 15 时）
		Entry.LineText = FText::Format(
			FText::FromString(
				TEXT("今日：大概率有求救信号（{0} 时前后保底），留好体力与弹药")),
			FText::AsNumber(FMath::RoundToInt(Distress->GuaranteedHour)));
	}
	return Entry;
}

void ULDWeatherForecastComponent::RecomputeForecast(bool bAllowBroadcast)
{
	ALDDayNightCycle* DayNight = CachedDayNight.Get();
	const int32 Today = DayNight ? DayNight->DayCount : 0;
	const bool bIsNight = DayNight ? DayNight->IsNight() : false;
	CachedDayCount = Today;
	bCachedIsNight = bIsNight;

	TArray<FLDWeatherForecastEntry> Entries;
	Entries.Reserve(5);
	Entries.Add(BuildAcidRainEntry(Today));
	Entries.Add(BuildColdSnapEntry(Today));
	Entries.Add(BuildBloodMoonEntry(Today));
	Entries.Add(BuildHordeEntry(Today));
	Entries.Add(BuildDistressEntry(Today, Entries.Last()));
	CachedEntries = Entries;

	// 头条选取：今晚血月（血月日白天/进行中）> 明日高风险
	// （血月已排定优先，其次概率最高者）> 明日中风险最高者 >
	// 全低一句。求救近乎每日高风险，作日常事件不抢头条——
	// 除非其余全低且求救是唯一高风险，头条才报它（防每日同句）。
	const FLDWeatherForecastEntry* HeadlineEntry = nullptr;
	for (const FLDWeatherForecastEntry& Entry : Entries)
	{
		if (Entry.Event == ELDForecastEvent::BloodMoon
			&& (Entry.TodayState == ELDForecastTodayState::Warning
				|| Entry.TodayState == ELDForecastTodayState::Active))
		{
			HeadlineEntry = &Entry;
			break;
		}
	}
	if (!HeadlineEntry)
	{
		float BestProbability = -1.f;
		for (const FLDWeatherForecastEntry& Entry : Entries)
		{
			if (Entry.TomorrowRisk != ELDForecastRisk::High
				|| Entry.Event == ELDForecastEvent::DistressSignal)
			{
				continue;
			}
			if (Entry.TomorrowProbability01 > BestProbability)
			{
				BestProbability = Entry.TomorrowProbability01;
				HeadlineEntry = &Entry;
			}
		}
	}
	if (!HeadlineEntry)
	{
		float BestProbability = -1.f;
		for (const FLDWeatherForecastEntry& Entry : Entries)
		{
			if (Entry.TomorrowRisk != ELDForecastRisk::Medium)
			{
				continue;
			}
			if (Entry.TomorrowProbability01 > BestProbability)
			{
				BestProbability = Entry.TomorrowProbability01;
				HeadlineEntry = &Entry;
			}
		}
	}

	FText Headline;
	if (Today <= 0)
	{
		Headline = FText::FromString(TEXT("预报电台：信号不稳，暂无预报"));
	}
	else if (HeadlineEntry)
	{
		Headline = HeadlineEntry->LineText;
	}
	else
	{
		Headline = FText::FromString(
			TEXT("明日：暂无高风险事件，可安心远行"));
	}
	CachedHeadline = Headline;

	// 全文：首行日期+明日季节（换季预告并入首行，不另占一行；
	// 四季自身有换季 Toast，预报只在电台全文里提一句不双弹）
	FString Full;
	if (Today > 0)
	{
		Full = FString::Printf(TEXT("第 %d 天预报"), Today);
		ELDSeason TomorrowSeason = ELDSeason::Autumn;
		if (ResolveTomorrowSeason(Today, TomorrowSeason))
		{
			Full += TEXT(" · 明日");
			Full += ULDSeasonComponent::GetSeasonDisplayName(
				TomorrowSeason).ToString();
		}
	}
	else
	{
		Full = TEXT("预报电台：信号不稳");
	}
	for (const FLDWeatherForecastEntry& Entry : Entries)
	{
		if (!Entry.LineText.IsEmpty())
		{
			Full += TEXT("\n");
			Full += Entry.LineText.ToString();
		}
	}
	CachedFullText = FText::FromString(Full);

	// 签名去重：内容没变不重复广播 Updated（委托连发/安全网
	// 重算不刷 HUD）；播报额度按天记，天数变化即重置
	const bool bSignatureChanged = !bHasComputed
		|| CachedSignature != Full;
	CachedSignature = Full;
	bHasComputed = true;
	if (BroadcastDayCount != Today)
	{
		BroadcastDayCount = Today;
		BroadcastsUsedToday = 0;
	}
	if (bSignatureChanged)
	{
		OnForecastUpdated.Broadcast(CachedHeadline, CachedFullText);
	}
	if (bAllowBroadcast && Today > 0
		&& BroadcastsUsedToday < FMath::Max(MaxBroadcastsPerDay, 0))
	{
		++BroadcastsUsedToday;
		OnForecastMessage.Broadcast(Headline);
		OnForecastRadioLog.Broadcast(CachedFullText);
	}
}

// ---- 既有委托回调：只静默重算（临场 Toast 归各事件自身）----

void ULDWeatherForecastComponent::HandleAcidRainStarted(
	float /*DurationSeconds*/)
{
	RecomputeForecast(/*bAllowBroadcast=*/false);
}

void ULDWeatherForecastComponent::HandleAcidRainEnded(
	float /*ActualDurationSeconds*/, bool /*bEndedNaturally*/)
{
	RecomputeForecast(/*bAllowBroadcast=*/false);
}

void ULDWeatherForecastComponent::HandleColdSnapApproaching(
	float /*LeadSeconds*/)
{
	RecomputeForecast(/*bAllowBroadcast=*/false);
}

void ULDWeatherForecastComponent::HandleColdSnapStarted(
	float /*DurationSeconds*/)
{
	RecomputeForecast(/*bAllowBroadcast=*/false);
}

void ULDWeatherForecastComponent::HandleColdSnapEnded(
	float /*ActualDurationSeconds*/, bool /*bEndedNaturally*/)
{
	RecomputeForecast(/*bAllowBroadcast=*/false);
}

void ULDWeatherForecastComponent::HandleBloodMoonEdge(
	ALDBloodMoonManager* /*Manager*/, int32 /*BloodMoonDay*/)
{
	RecomputeForecast(/*bAllowBroadcast=*/false);
}

void ULDWeatherForecastComponent::HandleHordePhaseChanged(
	ALDHordeMigrationManager* /*Event*/, ELDHordeMigrationPhase /*Phase*/)
{
	RecomputeForecast(/*bAllowBroadcast=*/false);
}

void ULDWeatherForecastComponent::HandleDistressPhaseChanged(
	ALDDistressSignal* /*Event*/, ELDDistressPhase Phase)
{
	if (Phase == ELDDistressPhase::Active)
	{
		if (const ALDDayNightCycle* DayNight = CachedDayNight.Get())
		{
			LastDistressSeenDay = DayNight->DayCount;
		}
	}
	RecomputeForecast(/*bAllowBroadcast=*/false);
}

void ULDWeatherForecastComponent::HandleSeasonChanged(
	ELDSeason /*OldSeason*/, ELDSeason /*NewSeason*/, int32 /*DayCount*/)
{
	RecomputeForecast(/*bAllowBroadcast=*/false);
}

void ULDWeatherForecastComponent::HandleWeatherChanged(
	ELDWeather /*OldWeather*/, ELDWeather /*NewWeather*/)
{
	RecomputeForecast(/*bAllowBroadcast=*/false);
}

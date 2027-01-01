#include "Systems/LDSeasonComponent.h"
#include "Engine/World.h"
#include "Kismet/GameplayStatics.h"
#include "TimerManager.h"
#include "LDDayNightCycle.h"
#include "LDQualitySettings.h"

ULDSeasonComponent::ULDSeasonComponent()
{
	PrimaryComponentTick.bCanEverTick = false; // 无 Tick，10s 心跳（见头文件）

	// 四季参数表默认值（推导见 Docs/SeasonSystem.md 数值表）：
	// 雾色全在灰黄低饱和基调上偏色；温度以中性点偏移为主口径；
	// 动物春多冬少、感染者夏快冬慢。
	SpringProfile.FogColor = FLinearColor(0.42f, 0.46f, 0.38f, 1.f);
	SpringProfile.FogBlend01 = 0.35f;
	SpringProfile.FogDensityScale = 1.15f;
	SpringProfile.SunTintColor = FLinearColor(1.f, 0.98f, 0.92f, 1.f);
	SpringProfile.SunTintBlend01 = 0.25f;
	SpringProfile.NeutralTemperatureOffset = -2.f;
	SpringProfile.AmbientTemperatureOffsetPerSec = -0.002f;
	SpringProfile.WildlifeSpawnMultiplier = 1.3f;
	SpringProfile.InfectedSpawnMultiplier = 1.f;

	SummerProfile.FogColor = FLinearColor(0.52f, 0.46f, 0.34f, 1.f);
	SummerProfile.FogBlend01 = 0.30f;
	SummerProfile.FogDensityScale = 0.85f;
	SummerProfile.SunTintColor = FLinearColor(1.f, 0.95f, 0.82f, 1.f);
	SummerProfile.SunTintBlend01 = 0.35f;
	SummerProfile.NeutralTemperatureOffset = 6.f;
	SummerProfile.AmbientTemperatureOffsetPerSec = 0.006f;
	SummerProfile.WildlifeSpawnMultiplier = 1.15f;
	SummerProfile.InfectedSpawnMultiplier = 1.15f;

	AutumnProfile.FogColor = FLinearColor(0.48f, 0.40f, 0.30f, 1.f);
	AutumnProfile.FogBlend01 = 0.35f;
	AutumnProfile.FogDensityScale = 1.f;
	AutumnProfile.SunTintColor = FLinearColor(1.f, 0.88f, 0.72f, 1.f);
	AutumnProfile.SunTintBlend01 = 0.35f;
	AutumnProfile.NeutralTemperatureOffset = -5.f;
	AutumnProfile.AmbientTemperatureOffsetPerSec = -0.005f;
	AutumnProfile.WildlifeSpawnMultiplier = 1.f;
	AutumnProfile.InfectedSpawnMultiplier = 1.05f;

	WinterProfile.FogColor = FLinearColor(0.40f, 0.44f, 0.50f, 1.f);
	WinterProfile.FogBlend01 = 0.45f;
	WinterProfile.FogDensityScale = 1.25f;
	WinterProfile.SunTintColor = FLinearColor(0.82f, 0.88f, 1.f, 1.f);
	WinterProfile.SunTintBlend01 = 0.40f;
	WinterProfile.NeutralTemperatureOffset = -12.f;
	WinterProfile.AmbientTemperatureOffsetPerSec = -0.012f;
	WinterProfile.WildlifeSpawnMultiplier = 0.55f;
	WinterProfile.InfectedSpawnMultiplier = 0.8f;
}

void ULDSeasonComponent::BeginPlay()
{
	Super::BeginPlay();
	// 立即同步一次（首次同步静默，不在开局刷换季 Toast）
	RefreshSeason(/*bAnnounceIfChanged=*/false);
	if (UWorld* World = GetWorld())
	{
		World->GetTimerManager().SetTimer(StepTimer, this,
			&ULDSeasonComponent::Step, HeartbeatIntervalSeconds,
			/*bLoop=*/true, HeartbeatIntervalSeconds);
	}
}

void ULDSeasonComponent::EndPlay(const EEndPlayReason::Type EndPlayReason)
{
	if (UWorld* World = GetWorld())
	{
		World->GetTimerManager().ClearTimer(StepTimer);
	}
	Super::EndPlay(EndPlayReason);
}

ALDDayNightCycle* ULDSeasonComponent::ResolveDayNight()
{
	if (CachedDayNight.IsValid())
	{
		return CachedDayNight.Get();
	}
	// 发现失败节流重试（关卡未放昼夜时不每拍全图扫描，同寒潮口径）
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

void ULDSeasonComponent::RefreshSeason(bool bAnnounceIfChanged)
{
	if (ALDDayNightCycle* DayNight = ResolveDayNight())
	{
		SyncFromDayNight(DayNight->DayCount, DayNight->TimeOfDay,
			bAnnounceIfChanged);
	}
	else if (!bInitialized)
	{
		// 无昼夜兜底：按开局第 1 天同步，查询口照常可用；
		// 昼夜出现后心跳自动接管（首次真实同步仍静默，
		// 见 SyncFromDayNight 的 bInitialized 口径——此处不
		// 置位，故昼夜迟到时不会误报换季）
		CurrentSeason = GetSeasonForDay(CachedDayCount);
	}
}

void ULDSeasonComponent::Step()
{
	ALDDayNightCycle* DayNight = ResolveDayNight();
	if (!DayNight)
	{
		return; // 无昼夜不猜天数，维持兜底季节（同寒潮口径）
	}
	SyncFromDayNight(DayNight->DayCount, DayNight->TimeOfDay,
		/*bAllowAnnounce=*/true);
}

void ULDSeasonComponent::SyncFromDayNight(int32 DayCount, float TimeOfDay,
	bool bAllowAnnounce)
{
	const int32 SafeDay = FMath::Max(DayCount, 1);
	const ELDSeason NewSeason = GetSeasonForDay(SafeDay);
	const bool bIsNight = TimeOfDay < ALDDayNightCycle::DawnHour
		|| TimeOfDay >= ALDDayNightCycle::DuskHour;

	if (!bInitialized)
	{
		// 首次真实同步静默落点（开局/读档进游戏不刷换季 Toast）
		bInitialized = true;
		CurrentSeason = NewSeason;
		CachedDayCount = SafeDay;
		CachedTimeOfDay = TimeOfDay;
		return;
	}

	const bool bDayWentBackwards = SafeDay < CachedDayCount;
	const ELDSeason OldSeason = CurrentSeason;
	CurrentSeason = NewSeason;
	CachedDayCount = SafeDay;
	CachedTimeOfDay = TimeOfDay;

	if (bDayWentBackwards)
	{
		// 读档天数回退：静默同步、清待广播（防旧档换季误报）
		bHasPendingAnnouncement = false;
		return;
	}

	if (NewSeason != OldSeason && bAllowAnnounce)
	{
		if (bIsNight)
		{
			// 午夜更替延到黎明广播（状态已切换，夜里不刷屏）；
			// 跳变跨多季只记落点一季，不逐季连报
			bHasPendingAnnouncement = true;
			PendingOldSeason = OldSeason;
			PendingNewSeason = NewSeason;
			PendingDayCount = SafeDay;
		}
		else
		{
			bHasPendingAnnouncement = false;
			AnnounceSeasonChange(OldSeason, NewSeason, SafeDay);
		}
	}
	else if (NewSeason != OldSeason)
	{
		// 静默同步（RefreshSeason(false)）：待广播一并清掉，
		// 防黎明补报一条已被静默吸收的换季
		bHasPendingAnnouncement = false;
	}

	// 延后广播到点：黎明后补发（睡眠跳黎明同样走这里）
	if (bHasPendingAnnouncement && !bIsNight && bAllowAnnounce)
	{
		bHasPendingAnnouncement = false;
		// 待广播期间季节又变（调试跳时）则以当前落点为准
		AnnounceSeasonChange(PendingOldSeason, CurrentSeason,
			PendingDayCount);
	}

	if (bAllowAnnounce && !bIsNight)
	{
		MaybeSendLastDayWarning(SafeDay);
	}
}

void ULDSeasonComponent::AnnounceSeasonChange(ELDSeason OldSeason,
	ELDSeason NewSeason, int32 DayCount)
{
	if (OldSeason == NewSeason)
	{
		return;
	}
	OnSeasonChanged.Broadcast(OldSeason, NewSeason, DayCount);
	OnSeasonMessage.Broadcast(SeasonChangeToast(NewSeason));
	OnSeasonRadioLog.Broadcast(SeasonChangeRadioLog(NewSeason));
}

void ULDSeasonComponent::MaybeSendLastDayWarning(int32 DayCount)
{
	if (LastWarningDay == DayCount
		|| GetDayInSeasonForDay(DayCount) != FMath::Max(DaysPerSeason, 1))
	{
		return;
	}
	LastWarningDay = DayCount;
	OnSeasonMessage.Broadcast(
		LastDayWarningToast(GetNextSeason(CurrentSeason)));
}

// ---- 纯推导 ----

ELDSeason ULDSeasonComponent::GetSeasonForDay(int32 DayCount) const
{
	const int32 SafeDay = FMath::Max(DayCount, 1);
	const int32 SeasonLength = FMath::Max(DaysPerSeason, 1);
	const int32 SeasonsElapsed = (SafeDay - 1) / SeasonLength;
	const int32 Index = (static_cast<int32>(StartingSeason) + SeasonsElapsed) % 4;
	return static_cast<ELDSeason>(Index);
}

int32 ULDSeasonComponent::GetDayInSeasonForDay(int32 DayCount) const
{
	const int32 SafeDay = FMath::Max(DayCount, 1);
	return (SafeDay - 1) % FMath::Max(DaysPerSeason, 1) + 1;
}

FLDSeasonProfile ULDSeasonComponent::GetProfileForSeason(
	ELDSeason Season) const
{
	switch (Season)
	{
	case ELDSeason::Spring: return SpringProfile;
	case ELDSeason::Summer: return SummerProfile;
	case ELDSeason::Winter: return WinterProfile;
	default:                return AutumnProfile;
	}
}

FText ULDSeasonComponent::GetSeasonDisplayName(ELDSeason Season)
{
	switch (Season)
	{
	case ELDSeason::Spring: return FText::FromString(TEXT("春季"));
	case ELDSeason::Summer: return FText::FromString(TEXT("夏季"));
	case ELDSeason::Winter: return FText::FromString(TEXT("冬季"));
	default:                return FText::FromString(TEXT("秋季"));
	}
}

ELDSeason ULDSeasonComponent::GetNextSeason(ELDSeason Season)
{
	return static_cast<ELDSeason>((static_cast<int32>(Season) + 1) % 4);
}

// ---- 当前状态 ----

int32 ULDSeasonComponent::GetDayInSeason() const
{
	return GetDayInSeasonForDay(CachedDayCount);
}

int32 ULDSeasonComponent::GetDaysRemainingInSeason() const
{
	return FMath::Max(DaysPerSeason, 1) - GetDayInSeason();
}

float ULDSeasonComponent::GetTransitionProgress01() const
{
	const float Duration = FMath::Max(TransitionDurationDays, 0.f);
	if (Duration <= 0.f)
	{
		return 1.f;
	}
	// 开局第一季不做过渡（没有「上一季」可混，开局画面即秋季）
	if (CachedDayCount <= FMath::Max(DaysPerSeason, 1))
	{
		return 1.f;
	}
	const float ElapsedDays = static_cast<float>(GetDayInSeason() - 1)
		+ FMath::Clamp(CachedTimeOfDay, 0.f, 24.f) / 24.f;
	return FMath::Clamp(ElapsedDays / Duration, 0.f, 1.f);
}

FLDSeasonProfile ULDSeasonComponent::LerpProfile(
	const FLDSeasonProfile& A, const FLDSeasonProfile& B, float Alpha)
{
	const float T = FMath::Clamp(Alpha, 0.f, 1.f);
	FLDSeasonProfile Out;
	Out.FogColor = FLinearColor::LerpUsingHSV(A.FogColor, B.FogColor, T);
	Out.FogBlend01 = FMath::Lerp(A.FogBlend01, B.FogBlend01, T);
	Out.FogDensityScale = FMath::Lerp(A.FogDensityScale, B.FogDensityScale, T);
	Out.SunTintColor = FLinearColor::LerpUsingHSV(A.SunTintColor,
		B.SunTintColor, T);
	Out.SunTintBlend01 = FMath::Lerp(A.SunTintBlend01, B.SunTintBlend01, T);
	Out.NeutralTemperatureOffset = FMath::Lerp(A.NeutralTemperatureOffset,
		B.NeutralTemperatureOffset, T);
	Out.AmbientTemperatureOffsetPerSec = FMath::Lerp(
		A.AmbientTemperatureOffsetPerSec,
		B.AmbientTemperatureOffsetPerSec, T);
	Out.WildlifeSpawnMultiplier = FMath::Lerp(A.WildlifeSpawnMultiplier,
		B.WildlifeSpawnMultiplier, T);
	Out.InfectedSpawnMultiplier = FMath::Lerp(A.InfectedSpawnMultiplier,
		B.InfectedSpawnMultiplier, T);
	return Out;
}

FLDSeasonProfile ULDSeasonComponent::GetCurrentSeasonProfile() const
{
	const float Progress = GetTransitionProgress01();
	if (Progress >= 1.f)
	{
		return GetProfileForSeason(CurrentSeason);
	}
	// 换季过渡：上一季 -> 当前季（上一季为循环序前一位）
	const ELDSeason PreviousSeason = static_cast<ELDSeason>(
		(static_cast<int32>(CurrentSeason) + 3) % 4);
	return LerpProfile(GetProfileForSeason(PreviousSeason),
		GetProfileForSeason(CurrentSeason), Progress);
}

// ---- 视觉 / 体温 / 刷怪查询 ----

FLinearColor ULDSeasonComponent::GetSeasonFogColor() const
{
	return GetCurrentSeasonProfile().FogColor;
}

float ULDSeasonComponent::GetSeasonFogBlend01() const
{
	// 画质档/热降级静默缩放，与寒潮 GetVisualTint01 同口径；
	// WeatherVisuals 直接用本值、不要再缩放一遍防双重减弱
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
	return FMath::Clamp(GetCurrentSeasonProfile().FogBlend01 * Scale,
		0.f, 1.f);
}

float ULDSeasonComponent::GetSeasonFogDensityScale() const
{
	return FMath::Max(GetCurrentSeasonProfile().FogDensityScale, 0.1f);
}

FLinearColor ULDSeasonComponent::GetSeasonSunTintColor() const
{
	return GetCurrentSeasonProfile().SunTintColor;
}

float ULDSeasonComponent::GetSeasonSunTintBlend01() const
{
	return FMath::Clamp(GetCurrentSeasonProfile().SunTintBlend01, 0.f, 1.f);
}

float ULDSeasonComponent::GetSeasonNeutralTemperatureOffset() const
{
	return GetCurrentSeasonProfile().NeutralTemperatureOffset;
}

float ULDSeasonComponent::GetAmbientTemperatureOffsetPerSec() const
{
	return GetCurrentSeasonProfile().AmbientTemperatureOffsetPerSec;
}

float ULDSeasonComponent::GetWildlifeSpawnMultiplier() const
{
	return FMath::Max(GetCurrentSeasonProfile().WildlifeSpawnMultiplier,
		0.f);
}

float ULDSeasonComponent::GetInfectedSpawnMultiplier() const
{
	return FMath::Max(GetCurrentSeasonProfile().InfectedSpawnMultiplier,
		0.f);
}

// ---- HUD 文案 ----

FText ULDSeasonComponent::GetStatusHintText() const
{
	const int32 Remaining = GetDaysRemainingInSeason();
	// 临近换季优先报倒计时（给备柴囤粮/避暑的行动信息），
	// 其余时间报本季生存倾向
	if (Remaining <= 2)
	{
		const ELDSeason Next = GetNextSeason(CurrentSeason);
		return FText::Format(
			FText::FromString(TEXT("{0} · 第 {1}/{2} 天 · {3} 天后入{4}")),
			GetSeasonDisplayName(CurrentSeason),
			FText::AsNumber(GetDayInSeason()),
			FText::AsNumber(FMath::Max(DaysPerSeason, 1)),
			FText::AsNumber(Remaining + 1),
			FText::FromString(Next == ELDSeason::Spring ? TEXT("春")
				: Next == ELDSeason::Summer ? TEXT("夏")
				: Next == ELDSeason::Winter ? TEXT("冬") : TEXT("秋")));
	}
	const TCHAR* Tendency = TEXT("猎物肥壮，储备过冬");
	switch (CurrentSeason)
	{
	case ELDSeason::Spring: Tendency = TEXT("荒野回暖，野兽活跃"); break;
	case ELDSeason::Summer: Tendency = TEXT("酷热难耐，注意饮水"); break;
	case ELDSeason::Winter: Tendency = TEXT("严寒刺骨，夜里生火"); break;
	default: break; // Autumn
	}
	return FText::Format(
		FText::FromString(TEXT("{0} · 第 {1}/{2} 天 · {3}")),
		GetSeasonDisplayName(CurrentSeason),
		FText::AsNumber(GetDayInSeason()),
		FText::AsNumber(FMath::Max(DaysPerSeason, 1)),
		FText::FromString(Tendency));
}

FText ULDSeasonComponent::GetSeasonShortText() const
{
	const TCHAR* ShortName = TEXT("秋");
	switch (CurrentSeason)
	{
	case ELDSeason::Spring: ShortName = TEXT("春"); break;
	case ELDSeason::Summer: ShortName = TEXT("夏"); break;
	case ELDSeason::Winter: ShortName = TEXT("冬"); break;
	default: break; // Autumn
	}
	return FText::Format(FText::FromString(TEXT("{0} {1}/{2}")),
		FText::FromString(ShortName),
		FText::AsNumber(GetDayInSeason()),
		FText::AsNumber(FMath::Max(DaysPerSeason, 1)));
}

// ---- 更替文案（末世电台口吻，不弹窗）----

FText ULDSeasonComponent::SeasonChangeToast(ELDSeason NewSeason)
{
	switch (NewSeason)
	{
	case ELDSeason::Spring:
		return FText::FromString(TEXT("入春了——荒野开始回暖，野兽也活跃起来"));
	case ELDSeason::Summer:
		return FText::FromString(TEXT("入夏了——酷热难耐，注意体温与饮水"));
	case ELDSeason::Winter:
		return FText::FromString(TEXT("入冬了——长夜更冷，夜里务必生火"));
	default:
		return FText::FromString(TEXT("入秋了——猎物肥壮，趁现在储备过冬"));
	}
}

FText ULDSeasonComponent::SeasonChangeRadioLog(ELDSeason NewSeason)
{
	switch (NewSeason)
	{
	case ELDSeason::Spring:
		return FText::FromString(TEXT(
			"【电台】……气温回升，春季已至。野兽活动频繁，外出狩猎的注意脚下……"));
	case ELDSeason::Summer:
		return FText::FromString(TEXT(
			"【电台】……热浪压境，夏季已至。重复，夏季已至，备足饮水，正午减少外出……"));
	case ELDSeason::Winter:
		return FText::FromString(TEXT(
			"【电台】……气温持续走低，冬季已至。重复，冬季已至，储备柴火，夜里不要露宿……"));
	default:
		return FText::FromString(TEXT(
			"【电台】……秋风起，秋季已至。猎物肥壮，这是入冬前最后的储备窗口……"));
	}
}

FText ULDSeasonComponent::LastDayWarningToast(ELDSeason NextSeason)
{
	switch (NextSeason)
	{
	case ELDSeason::Spring:
		return FText::FromString(TEXT("明日入春——熬过今晚，荒野就要回暖了"));
	case ELDSeason::Summer:
		return FText::FromString(TEXT("明日入夏——备好饮水，酷热要来了"));
	case ELDSeason::Winter:
		return FText::FromString(TEXT("明日入冬——备好柴火与食物，今晚是最后的秋夜"));
	default:
		return FText::FromString(TEXT("明日入秋——猎季将至，检查装备"));
	}
}

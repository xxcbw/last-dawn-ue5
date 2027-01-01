#include "World/LDBloodMoonManager.h"
#include "Components/DirectionalLightComponent.h" // Sun 灯组件 LightColor/SetLightColor
#include "Components/SkyLightComponent.h"         // Sky 灯组件同上
#include "Engine/DirectionalLight.h"
#include "Engine/SkyLight.h"
#include "Engine/World.h"
#include "EngineUtils.h" // TActorIterator（找昼夜系统，与 LDSpawnDirector 同口径）
#include "LDDayNightCycle.h"
#include "TimerManager.h"
#include "World/LDWeatherVisuals.h"
#include "GameFramework/Pawn.h"
#include "Kismet/GameplayStatics.h"
#include "Systems/LDSeasonComponent.h" // 血月黎明恢复到季节色

DEFINE_LOG_CATEGORY_STATIC(LogLDBloodMoon, Log, All);

ALDBloodMoonManager::ALDBloodMoonManager()
{
	PrimaryActorTick.bCanEverTick = false; // 手机架构：2s 定时器查边沿，不开 Tick
}

void ALDBloodMoonManager::BeginPlay()
{
	Super::BeginPlay();
	if (!DayNight && !DayTimeProvider)
	{
		for (TActorIterator<ALDDayNightCycle> It(GetWorld()); It; ++It)
		{
			DayNight = *It;
			break;
		}
	}
	if (!DayNight && !DayTimeProvider)
	{
		// 没摆昼夜系统：不崩、不误触发，只警告（集成层摆好后
		// 重开或调 SetDayTimeProvider；定时器照常跑，ResolveDayTime
		// 每拍返回 false 直到来源可用）
		UE_LOG(LogLDBloodMoon, Warning,
			TEXT("关卡里没有 ALDDayNightCycle，血月判定暂停（摆昼夜 Actor 或注入 DayTimeProvider）"));
	}
	// 先评估一拍同步初始状态（读档落血月夜中途补发 Started），
	// 再起低频定时器查边沿
	CheckEdges();
	GetWorldTimerManager().SetTimer(CheckTimer, this,
		&ALDBloodMoonManager::CheckEdges,
		FMath::Max(CheckIntervalSeconds, 0.1f), true);
}

void ALDBloodMoonManager::EndPlay(const EEndPlayReason::Type EndPlayReason)
{
	GetWorldTimerManager().ClearTimer(CheckTimer);
	// 兜底恢复雾色/环境光基线：管理器被销毁/切关时不把血月
	// 染红留在关卡上（正常黎明走强度渐变恢复，不靠这里）
	RestoreVisualBaselines();
	Super::EndPlay(EndPlayReason);
}

void ALDBloodMoonManager::SetDayTimeProvider(
	TFunction<void(int32& OutDay, float& OutTimeOfDay)> InProvider)
{
	DayTimeProvider = MoveTemp(InProvider);
}

void ALDBloodMoonManager::ImportState(const FLDBloodMoonSaveData& Data)
{
	SaveData = Data;
	// 不在此广播：集成层读档流程结束后调 EvaluateNow 同步边沿，
	// 避免监听方（视觉/HUD）尚未就绪时事件丢失
}

void ALDBloodMoonManager::EvaluateNow()
{
	CheckEdges();
}

void ALDBloodMoonManager::NotifyPlayerDiedDuringBloodMoon()
{
	if (IsBloodMoonActive())
	{
		bPlayerDiedThisBloodMoon = true;
	}
}

bool ALDBloodMoonManager::ResolveDayTime(int32& OutDay, float& OutTimeOfDay) const
{
	if (DayTimeProvider)
	{
		DayTimeProvider(OutDay, OutTimeOfDay);
		return OutDay >= 1;
	}
	if (DayNight)
	{
		OutDay = DayNight->DayCount;
		OutTimeOfDay = DayNight->TimeOfDay;
		return true;
	}
	return false;
}

bool ALDBloodMoonManager::IsBloodMoonDay(int32 Day) const
{
	return Day >= CycleDays && (Day % FMath::Max(CycleDays, 1)) == 0;
}

bool ALDBloodMoonManager::IsInBloodMoonWindow(int32 Day, float TimeOfDay,
	int32& OutBloodMoonDay) const
{
	OutBloodMoonDay = 0;
	// 前半夜：血月日当天傍晚入夜后（DayCount 尚未过午夜）
	if (TimeOfDay >= ALDDayNightCycle::DuskHour && IsBloodMoonDay(Day))
	{
		OutBloodMoonDay = Day;
		return true;
	}
	// 后半夜：已过午夜 DayCount 已是血月日+1，黎明前仍属昨夜
	if (TimeOfDay < ALDDayNightCycle::DawnHour && IsBloodMoonDay(Day - 1))
	{
		OutBloodMoonDay = Day - 1;
		return true;
	}
	return false;
}

int32 ALDBloodMoonManager::ResolveWarningBloodMoonDay(int32 Day, float TimeOfDay) const
{
	if (WarningLeadDays <= 0)
	{
		return 0;
	}
	// 预警夜 = 血月日前 WarningLeadDays 天的夜晚（入夜后整夜
	// 都算窗口，读档落入该夜补发一次；与血月窗口同两段判定：
	// 前半夜 DayCount==预警日，后半夜 DayCount==预警日+1）
	const bool bInWarningNight =
		(TimeOfDay >= ALDDayNightCycle::DuskHour)
		|| (TimeOfDay < ALDDayNightCycle::DawnHour);
	if (!bInWarningNight)
	{
		return 0;
	}
	const int32 NightOwnerDay = (TimeOfDay >= ALDDayNightCycle::DuskHour) ? Day : Day - 1;
	const int32 CandidateBloodMoonDay = NightOwnerDay + WarningLeadDays;
	return IsBloodMoonDay(CandidateBloodMoonDay) ? CandidateBloodMoonDay : 0;
}

void ALDBloodMoonManager::CheckEdges()
{
	// 视觉先行：强度按天数/时刻现算（无天数来源时为 0，染红
	// 随之恢复，不悬在半途）；入夜/黎明边沿判定在下方
	ApplyBloodMoonVisuals();

	int32 Day = 0;
	float TimeOfDay = 0.f;
	if (!ResolveDayTime(Day, TimeOfDay))
	{
		return; // 无天数来源：静默等待，不误触发
	}

	// 预警边沿：进入预警窗口且本轮未预警过才广播（一轮一次，
	// 锚点随存档落盘防读档重复弹）
	const int32 WarningDay = ResolveWarningBloodMoonDay(Day, TimeOfDay);
	if (WarningDay > 0 && SaveData.LastWarnedBloodMoonDay < WarningDay)
	{
		SaveData.LastWarnedBloodMoonDay = WarningDay;
		UE_LOG(LogLDBloodMoon, Log, TEXT("血月预警：第 %d 天夜晚尸潮将至"), WarningDay);
		OnBloodMoonWarning.Broadcast(this, WarningDay);
	}

	int32 ActiveDay = 0;
	IsInBloodMoonWindow(Day, TimeOfDay, ActiveDay);

	if (LastObservedBloodMoonDay < 0)
	{
		// 首拍（BeginPlay/读档后）：只同步状态。落血月夜中途补发
		// Started 让视觉/刷怪层进入血月状态；落白天不补发
		// Ended/Survived（没亲历整夜不结算，与昼夜系统夜袭存活
		// 「宁可少报不误报」同口径）
		LastObservedBloodMoonDay = ActiveDay;
		if (ActiveDay > 0)
		{
			bPlayerDiedThisBloodMoon = false;
			UE_LOG(LogLDBloodMoon, Log, TEXT("血月夜进行中（第 %d 天，初始同步）"), ActiveDay);
			OnBloodMoonStarted.Broadcast(this, ActiveDay);
		}
		return;
	}

	if (ActiveDay > 0 && ActiveDay != LastObservedBloodMoonDay)
	{
		// 入夜边沿（或调试跳时直接落入另一轮血月夜）
		bPlayerDiedThisBloodMoon = false;
		UE_LOG(LogLDBloodMoon, Log, TEXT("血月夜开始：第 %d 天"), ActiveDay);
		OnBloodMoonStarted.Broadcast(this, ActiveDay);
	}
	else if (ActiveDay == 0 && LastObservedBloodMoonDay > 0)
	{
		// 黎明边沿：先 Ended（视觉恢复）再结算存活（发奖）。
		// 睡眠跳时（ALDDayNightCycle::SkipToDawn）也会走到这里
		// 并结算——血月夜能否睡觉由集成层决定（建议血月夜禁用
		// 床铺或睡觉视为放弃奖励，见 Docs/BloodMoon.md）
		const int32 EndedDay = LastObservedBloodMoonDay;
		UE_LOG(LogLDBloodMoon, Log, TEXT("血月夜结束：第 %d 天"), EndedDay);
		OnBloodMoonEnded.Broadcast(this, EndedDay);
		if (!bPlayerDiedThisBloodMoon
			&& SaveData.LastSurvivedBloodMoonDay < EndedDay)
		{
			SaveData.LastSurvivedBloodMoonDay = EndedDay;
			++SaveData.TotalBloodMoonsSurvived;
			OnBloodMoonSurvived.Broadcast(this, EndedDay);
		}
		bPlayerDiedThisBloodMoon = false;
	}
	LastObservedBloodMoonDay = ActiveDay;
}

void ALDBloodMoonManager::ApplyBloodMoonVisuals()
{
	const float TargetIntensity = GetBloodMoonVisualIntensity01();
	// 显示强度向目标指数趋近（时间常数 4s）：目标本身随游戏
	// 时钟在入夜/黎明各 0.5 游戏小时渐变，2s 边沿节拍直接写
	// 目标会步进跳变；平滑后读档落血月夜中途也是渐入而非
	// 瞬红，调试跳时到黎明同样渐出恢复
	const double Now = GetWorld() ? GetWorld()->GetTimeSeconds() : 0.0;
	const float DeltaSeconds = (LastVisualApplyTime >= 0.0)
		? FMath::Clamp(static_cast<float>(Now - LastVisualApplyTime), 0.f, 2.f)
		: 0.25f;
	LastVisualApplyTime = Now;
	const float PreviousDisplayed = DisplayedVisualIntensity;
	if (FMath::Abs(TargetIntensity - DisplayedVisualIntensity) < 0.002f)
	{
		DisplayedVisualIntensity = TargetIntensity;
	}
	else
	{
		const float Alpha = 1.f - FMath::Exp(-DeltaSeconds / 4.f);
		DisplayedVisualIntensity = FMath::Lerp(
			DisplayedVisualIntensity, TargetIntensity, Alpha);
		if (FMath::Abs(TargetIntensity - DisplayedVisualIntensity) < 0.002f)
		{
			DisplayedVisualIntensity = TargetIntensity;
		}
	}
	const float Intensity = DisplayedVisualIntensity;
	const bool bIntensityChanged =
		!FMath::IsNearlyEqual(Intensity, PreviousDisplayed, 0.001f);
	// 非血月且未染过：不发现、不写入，零开销（白天常态）
	const bool bNeedsVisual = TargetIntensity > 0.f || Intensity > 0.001f;
	if (!bNeedsVisual)
	{
		return;
	}
	// 渐变段起 0.25s 平滑定时器，追上目标即停表（血月整夜
	// 满强度、白天恒 0 时都不运行，不常驻）
	FTimerManager& Timers = GetWorldTimerManager();
	if (DisplayedVisualIntensity != TargetIntensity)
	{
		if (!Timers.IsTimerActive(VisualTimer))
		{
			Timers.SetTimer(VisualTimer, this,
				&ALDBloodMoonManager::ApplyBloodMoonVisuals,
				0.25f, /*bLoop=*/true);
		}
	}
	else if (Timers.IsTimerActive(VisualTimer))
	{
		Timers.ClearTimer(VisualTimer);
	}

	// ① 雾色：经 WeatherVisuals 唯一雾写入方（密度归天气、
	// 血月只混颜色，见其头文件）。找不到时静默，下一拍重试
	// 发现（后生成/流式加载也能接上）；新发现时即使强度没变
	// 也补写一次当前强度，防它停在无染红状态
	bool bFogJustDiscovered = false;
	if (!WeatherVisuals.IsValid())
	{
		for (TActorIterator<ALDWeatherVisuals> It(GetWorld()); It; ++It)
		{
			WeatherVisuals = *It;
			bFogJustDiscovered = true;
			break;
		}
	}
	if (ALDWeatherVisuals* Visuals = WeatherVisuals.Get())
	{
		if (bIntensityChanged || bFogJustDiscovered)
		{
			Visuals->SetBloodMoonFogTint01(Intensity);
		}
	}

	// ② 环境光颜色：优先 DayNight 指定的 Sun/Sky（关卡脚本
	// 已接线），未指定时发现关卡第一盏同类灯。昼夜 Tick 只写
	// 光强/角度不写颜色，本处写颜色不与之打架
	bool bLightJustDiscovered = false;
	if (DayNight && DayNight->Sun && MoonLight.Get() != DayNight->Sun)
	{
		MoonLight = DayNight->Sun;
		bLightJustDiscovered = true;
	}
	if (DayNight && DayNight->Sky && AmbientLight.Get() != DayNight->Sky)
	{
		AmbientLight = DayNight->Sky;
		bLightJustDiscovered = true;
	}
	if (!MoonLight.IsValid())
	{
		for (TActorIterator<ADirectionalLight> It(GetWorld()); It; ++It)
		{
			MoonLight = *It;
			bLightJustDiscovered = true;
			break;
		}
	}
	if (!AmbientLight.IsValid())
	{
		for (TActorIterator<ASkyLight> It(GetWorld()); It; ++It)
		{
			AmbientLight = *It;
			bLightJustDiscovered = true;
			break;
		}
	}

	if (bIntensityChanged || bLightJustDiscovered)
	{
		// 基线在各自第一次被染前捕获（此刻灯色还是关卡原值）；
		// Sun 混色起点走 ResolveSunRestoreColor：四季组件在场
		// 时为当前季节色，强度回 0 黎明恢复落到当季色而非
		// 纯白/捕获时旧季色（血月夜午夜已换季），无组件回退
		// 捕获基线、恢复精确无残留红。Sky 仍用捕获基线。
		if (ADirectionalLight* Sun = MoonLight.Get())
		{
			if (auto* Comp = Sun->GetLightComponent())
			{
				if (!bMoonBaselineCaptured)
				{
					MoonLightBaselineColor = FLinearColor(Comp->LightColor);
					bMoonBaselineCaptured = true;
				}
				Comp->SetLightColor(FMath::Lerp(
					ResolveSunRestoreColor(), BloodMoonMoonlightColor, Intensity));
			}
		}
		if (ASkyLight* Sky = AmbientLight.Get())
		{
			if (auto* Comp = Sky->GetLightComponent())
			{
				if (!bAmbientBaselineCaptured)
				{
					AmbientLightBaselineColor = FLinearColor(Comp->LightColor);
					bAmbientBaselineCaptured = true;
				}
				Comp->SetLightColor(FMath::Lerp(
					AmbientLightBaselineColor, BloodMoonAmbientColor, Intensity));
			}
		}
	}
}

void ALDBloodMoonManager::RestoreVisualBaselines()
{
	GetWorldTimerManager().ClearTimer(VisualTimer);
	if (ALDWeatherVisuals* Visuals = WeatherVisuals.Get())
	{
		Visuals->SetBloodMoonFogTint01(0.f);
	}
	if (bMoonBaselineCaptured)
	{
		if (ADirectionalLight* Sun = MoonLight.Get())
		{
			if (auto* Comp = Sun->GetLightComponent())
			{
				// EndPlay 兜底恢复同样落季节色（无组件回退基线）
				Comp->SetLightColor(ResolveSunRestoreColor());
			}
		}
	}
	if (bAmbientBaselineCaptured)
	{
		if (ASkyLight* Sky = AmbientLight.Get())
		{
			if (auto* Comp = Sky->GetLightComponent())
			{
				Comp->SetLightColor(AmbientLightBaselineColor);
			}
		}
	}
	DisplayedVisualIntensity = 0.f;
}

FLinearColor ALDBloodMoonManager::ResolveSunRestoreColor() const
{
	// 与昼夜系统白天写光色同公式（白色向季节倾向色混混合
	// 比，见 ALDDayNightCycle::ApplySeasonSunTint）；每次
	// 写入时现查主角组件（血月视觉节拍低频、只在染红/
	// 恢复期调用，不常驻扫描），重生换组件自动跟上。
	if (APawn* Pawn = UGameplayStatics::GetPlayerPawn(this, 0))
	{
		if (ULDSeasonComponent* Season =
			Pawn->FindComponentByClass<ULDSeasonComponent>())
		{
			return FMath::Lerp(FLinearColor::White,
				Season->GetSeasonSunTintColor(),
				FMath::Clamp(Season->GetSeasonSunTintBlend01(), 0.f, 1.f));
		}
	}
	return MoonLightBaselineColor;
}

bool ALDBloodMoonManager::IsBloodMoonActive() const
{
	return GetCurrentBloodMoonDay() > 0;
}

int32 ALDBloodMoonManager::GetCurrentBloodMoonDay() const
{
	int32 Day = 0;
	float TimeOfDay = 0.f;
	if (!ResolveDayTime(Day, TimeOfDay))
	{
		return 0;
	}
	int32 ActiveDay = 0;
	IsInBloodMoonWindow(Day, TimeOfDay, ActiveDay);
	return ActiveDay;
}

int32 ALDBloodMoonManager::GetNextBloodMoonDay() const
{
	const int32 ActiveDay = GetCurrentBloodMoonDay();
	if (ActiveDay > 0)
	{
		return ActiveDay;
	}
	int32 Day = 0;
	float TimeOfDay = 0.f;
	if (!ResolveDayTime(Day, TimeOfDay))
	{
		return CycleDays;
	}
	// 凌晨（黎明前）所属夜晚是昨天：下一轮从昨夜之后算，
	// 避免血月刚结束的凌晨把「今天」误报成下一轮
	const int32 EffectiveDay = (TimeOfDay < ALDDayNightCycle::DawnHour) ? Day - 1 : Day;
	const int32 Cycle = FMath::Max(CycleDays, 1);
	// 血月日当天白天 EffectiveDay 本身就是下一轮（今晚），
	// 故先减 1 再向上取整到周期倍数
	return ((FMath::Max(EffectiveDay, 1) - 1) / Cycle + 1) * Cycle;
}

int32 ALDBloodMoonManager::GetDaysUntilNextBloodMoon() const
{
	if (IsBloodMoonActive())
	{
		return 0;
	}
	int32 Day = 0;
	float TimeOfDay = 0.f;
	if (!ResolveDayTime(Day, TimeOfDay))
	{
		return CycleDays;
	}
	const int32 EffectiveDay = (TimeOfDay < ALDDayNightCycle::DawnHour) ? Day - 1 : Day;
	return FMath::Max(GetNextBloodMoonDay() - EffectiveDay, 0);
}

int32 ALDBloodMoonManager::GetCurrentCycleIndex() const
{
	const int32 BloodMoonDay = GetNextBloodMoonDay();
	return FMath::Max(BloodMoonDay / FMath::Max(CycleDays, 1), 1);
}

float ALDBloodMoonManager::GetSpawnRateMultiplier() const
{
	if (!IsBloodMoonActive())
	{
		return 1.f;
	}
	const float Grown = BaseSpawnRateMultiplier
		+ SpawnRateMultiplierPerCycle * (GetCurrentCycleIndex() - 1);
	return FMath::Clamp(Grown, 1.f, FMath::Max(MaxSpawnRateMultiplier, 1.f));
}

int32 ALDBloodMoonManager::GetCapBonus() const
{
	return IsBloodMoonActive() ? FMath::Max(CapBonus, 0) : 0;
}

float ALDBloodMoonManager::GetEliteChance01() const
{
	if (!IsBloodMoonActive())
	{
		return FMath::Clamp(BaseEliteChance01, 0.f, 1.f);
	}
	const float Grown = BloodMoonEliteChance01
		+ EliteChancePerCycle01 * (GetCurrentCycleIndex() - 1);
	return FMath::Clamp(Grown, 0.f, FMath::Clamp(MaxEliteChance01, 0.f, 1.f));
}

float ALDBloodMoonManager::GetBloodMoonVisualIntensity01() const
{
	int32 Day = 0;
	float TimeOfDay = 0.f;
	int32 ActiveDay = 0;
	if (!ResolveDayTime(Day, TimeOfDay)
		|| !IsInBloodMoonWindow(Day, TimeOfDay, ActiveDay))
	{
		return 0.f;
	}
	if (VisualRampHours <= 0.f)
	{
		return 1.f;
	}
	// 距入夜/黎明的游戏小时数：前半夜看离 DuskHour 多远，
	// 后半夜看离 DawnHour 多远，取较小者做渐变权重
	float EdgeDistanceHours = 0.f;
	if (TimeOfDay >= ALDDayNightCycle::DuskHour)
	{
		EdgeDistanceHours = TimeOfDay - ALDDayNightCycle::DuskHour;
	}
	else
	{
		EdgeDistanceHours = ALDDayNightCycle::DawnHour - TimeOfDay;
	}
	return FMath::Clamp(EdgeDistanceHours / VisualRampHours, 0.f, 1.f);
}

FText ALDBloodMoonManager::GetWarningMessageText() const
{
	return FText::Format(
		NSLOCTEXT("LastDawn", "BloodMoonWarning",
			"血月将至：第 {0} 天夜晚尸潮来袭，提前加固营地、备好弹药"),
		FText::AsNumber(GetNextBloodMoonDay()));
}

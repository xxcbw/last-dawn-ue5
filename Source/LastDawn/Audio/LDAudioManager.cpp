#include "Audio/LDAudioManager.h"
#include "Components/AudioComponent.h"
#include "Engine/AssetManager.h"
#include "Engine/GameInstance.h"
#include "Engine/StreamableManager.h"
#include "Engine/World.h"
#include "GameFramework/Actor.h"
#include "GameFramework/Pawn.h"
#include "HAL/PlatformTime.h"
#include "Kismet/GameplayStatics.h"
#include "LDSettings.h"
#include "Misc/ConfigCacheIni.h"
#include "Misc/CoreDelegates.h"

DEFINE_LOG_CATEGORY_STATIC(LogLDAudio, Log, All);

namespace
{
// 类别预算表：节流间隔（秒）/ 并发上限 / 抢占优先级（大者优先）。
// 数值口径：战斗声最密但可丢，受伤/UI 是玩家反馈不能被战斗声淹没。
struct FKindBudget
{
	float ThrottleSeconds;
	int32 MaxConcurrent;
	int32 Priority;
};

FKindBudget BudgetFor(ELDOneShotKind Kind)
{
	switch (Kind)
	{
	case ELDOneShotKind::Combat:  return { 0.08f, 6, 1 };
	case ELDOneShotKind::Gather:  return { 0.15f, 3, 1 };
	case ELDOneShotKind::Hurt:    return { 0.35f, 2, 3 };
	case ELDOneShotKind::UI:      return { 0.05f, 2, 3 };
	case ELDOneShotKind::Generic: return { 0.10f, 4, 2 };
	// 盖革：单声道并发 1 防叠声，节流 50ms << 最短间隔 250ms 不吃正常拍，
	// 优先级 2（高于战斗、可被受伤/UI 抢占——危险提示不能被战斗声淹没，
	// 但玩家受伤反馈更优先）。
	case ELDOneShotKind::Geiger:  return { 0.05f, 1, 2 };
	// 爆炸：并发 2 防多雷叠爆糊成一片，节流 150ms（投掷冷却 0.9s
	// 下正常连投不吃），优先级 3 同受伤/UI——关键反馈可抢占战斗声。
	case ELDOneShotKind::Explosion: return { 0.15f, 2, 3 };
	// 水声：并发 2（水花+划水可短暂叠，更多纯糊）、节流 200ms
	// （涉水广播间隔 0.45s 不吃正常拍，只拦重复广播）、优先级 1
	// 同战斗——声道满时先丢水声、可被受伤/UI/爆炸抢占，涉水反馈
	// 不能挤掉关键反馈。
	case ELDOneShotKind::Water:   return { 0.20f, 2, 1 };
	// 警钟：节流 4s 按塔节流键生效（资产三声约 4.6s，威胁数
	// 逐秒递增重发 RaiseAlert 时同塔不重敲防刷屏；30s 重播
	// 间隔与边沿升起不受影响），并发 2 防多塔齐鸣，优先级 3
	// 同受伤/UI/爆炸——营地防御关键反馈可抢占战斗/水声。
	case ELDOneShotKind::Alarm:   return { 4.0f, 2, 3 };
	// 稻草人：节流 0.9s（撕扯用全局键、多座同撕全图至多约
	// 每 0.9s 一声；撕烂/修好用每座键防同座翻转重复触发），
	// 并发 2（撕扯+撕烂可短暂叠，更多纯糊），优先级 2
	// （防御承伤反馈高于战斗/水声、可抢占之，但低于受伤/
	// UI/爆炸/警钟，不盖玩家自身反馈）。
	case ELDOneShotKind::Scarecrow: return { 0.9f, 2, 2 };
	}
	return { 0.10f, 4, 2 };
}

FName DefaultThrottleKey(ELDOneShotKind Kind)
{
	switch (Kind)
	{
	case ELDOneShotKind::Combat:  return TEXT("LD_Combat");
	case ELDOneShotKind::Gather:  return TEXT("LD_Gather");
	case ELDOneShotKind::Hurt:    return TEXT("LD_Hurt");
	case ELDOneShotKind::UI:      return TEXT("LD_UI");
	case ELDOneShotKind::Generic: return TEXT("LD_Generic");
	case ELDOneShotKind::Geiger:  return TEXT("LD_Geiger");
	case ELDOneShotKind::Explosion: return TEXT("LD_Explosion");
	case ELDOneShotKind::Water:   return TEXT("LD_Water");
	case ELDOneShotKind::Alarm:   return TEXT("LD_Alarm");
	case ELDOneShotKind::Scarecrow: return TEXT("LD_Scarecrow");
	}
	return TEXT("LD_Generic");
}

// 篝火距离口径（cm）：18m 内起播、22m 外停（迟滞防边界抖动启停），
// 6m 内满音量、之后线性衰减；同时最多播最近 2 堆（营地通常 1 堆，
// 野外临时篝火+营地篝火同屏时 2 堆足够，再多纯耗声道）。
constexpr float CampfireStartDistance = 1800.f;
constexpr float CampfireStopDistance = 2200.f;
constexpr float CampfireFullVolumeDistance = 600.f;
constexpr int32 MaxActiveCampfireLoops = 2;
// 发电机距离口径（cm）：28m 内起播、32m 外停（迟滞防边界抖动；
// 略超发电机 25m 噪音引怪半径，玩家先听见再决定躲不躲），
// 7m 内满音量、之后线性衰减；同时最多播最近 2 台（营地通常
// 1 台，多台同开时最近两台足够定位，再多纯耗声道且糊成一片）。
constexpr float GeneratorStartDistance = 2800.f;
constexpr float GeneratorStopDistance = 3200.f;
constexpr float GeneratorFullVolumeDistance = 700.f;
constexpr int32 MaxActiveGeneratorLoops = 2;
// 火焰区距离口径（cm）：20m 内起播、24m 外停（迟滞防边界抖动；
// 燃烧瓶是玩家自己扔的、落点通常在视野内，20m 已覆盖投掷距离
// 12~18m 全程可闻，再远纯耗声道），5m 内满音量（火焰区半径
// 2.6m，站边缘即满）、之后线性衰减；同时最多播最近 2 处。
constexpr float BurnStartDistance = 2000.f;
constexpr float BurnStopDistance = 2400.f;
constexpr float BurnFullVolumeDistance = 500.f;
constexpr int32 MaxActiveBurnLoops = 2;
// 资产未载完的补播窗口：超过 0.5s 的战斗声补出来反而出戏，直接丢
constexpr double PendingOneShotMaxAgeSeconds = 0.5;
constexpr int32 MaxPendingOneShots = 8;
constexpr float WatchdogIntervalSeconds = 0.5f;

// 音量持久化键（与画质档同文件 GameUserSettings.ini、同 [LastDawn] 节）
const TCHAR* MasterVolumeKey = TEXT("AudioMasterVolume");
const TCHAR* AmbientVolumeKey = TEXT("AudioAmbientVolume");
const TCHAR* SFXVolumeKey = TEXT("AudioSFXVolume");

TSoftObjectPtr<USoundBase> MakeSoftSound(const TCHAR* Path)
{
	return TSoftObjectPtr<USoundBase>(FSoftObjectPath(Path));
}
} // namespace

ULDAudioManager::ULDAudioManager()
{
	// 约定路径预填：素材按 Audio/README.md 的清单导入 Content/Audio
	// 对应目录即自动生效；资产不存在时异步加载失败后静默（见 FailedPaths
	// 口径在 ResolveOrRequestLoad），不崩、不刷日志、不反复重试。
	Catalog.WindDayLoop   = MakeSoftSound(TEXT("/Game/Audio/Ambient/SC_WindDay.SC_WindDay"));
	Catalog.WindNightLoop = MakeSoftSound(TEXT("/Game/Audio/Ambient/SC_WindNight.SC_WindNight"));
	Catalog.RainLoop      = MakeSoftSound(TEXT("/Game/Audio/Ambient/SC_Rain.SC_Rain"));
	Catalog.DustStormLoop = MakeSoftSound(TEXT("/Game/Audio/Ambient/SC_DustStorm.SC_DustStorm"));
	Catalog.CampfireLoop  = MakeSoftSound(TEXT("/Game/Audio/Ambient/SC_Campfire.SC_Campfire"));
	Catalog.GeneratorLoop = MakeSoftSound(TEXT("/Game/Audio/Ambient/SC_GeneratorLoop.SC_GeneratorLoop"));
	Catalog.MolotovBurnLoop = MakeSoftSound(TEXT("/Game/Audio/Ambient/SC_MolotovBurnLoop.SC_MolotovBurnLoop"));
	Catalog.NoiseDecoyRingLoop = MakeSoftSound(TEXT("/Game/Audio/Ambient/SC_NoiseDecoyRingLoop.SC_NoiseDecoyRingLoop"));
	Catalog.AcidRainLoop  = MakeSoftSound(TEXT("/Game/Audio/Ambient/SC_AcidRainLoop.SC_AcidRainLoop"));
	Catalog.ColdSnapWindLoop = MakeSoftSound(TEXT("/Game/Audio/Ambient/SC_ColdSnapWindLoop.SC_ColdSnapWindLoop"));
	Catalog.CombatHit     = MakeSoftSound(TEXT("/Game/Audio/SFX/SC_CombatHit.SC_CombatHit"));
	Catalog.Gather        = MakeSoftSound(TEXT("/Game/Audio/SFX/SC_Gather.SC_Gather"));
	Catalog.PlayerHurt    = MakeSoftSound(TEXT("/Game/Audio/SFX/SC_PlayerHurt.SC_PlayerHurt"));
	Catalog.GeigerClick   = MakeSoftSound(TEXT("/Game/Audio/SFX/SC_GeigerClick.SC_GeigerClick"));
	Catalog.ThrowWhoosh   = MakeSoftSound(TEXT("/Game/Audio/SFX/SC_ThrowWhoosh.SC_ThrowWhoosh"));
	Catalog.MolotovBreak  = MakeSoftSound(TEXT("/Game/Audio/SFX/SC_MolotovBreak.SC_MolotovBreak"));
	Catalog.PipeBombExplosion = MakeSoftSound(TEXT("/Game/Audio/SFX/SC_PipeBombExplosion.SC_PipeBombExplosion"));
	Catalog.FlareLaunch   = MakeSoftSound(TEXT("/Game/Audio/SFX/SC_FlareLaunch.SC_FlareLaunch"));
	Catalog.FlareDeploy   = MakeSoftSound(TEXT("/Game/Audio/SFX/SC_FlareDeploy.SC_FlareDeploy"));
	Catalog.FlareExtinguish = MakeSoftSound(TEXT("/Game/Audio/SFX/SC_FlareExtinguish.SC_FlareExtinguish"));
	Catalog.WaterSplash   = MakeSoftSound(TEXT("/Game/Audio/SFX/SC_WaterSplash.SC_WaterSplash"));
	Catalog.WaterWade     = MakeSoftSound(TEXT("/Game/Audio/SFX/SC_WaterWade.SC_WaterWade"));
	Catalog.NoiseDecoyClatter = MakeSoftSound(TEXT("/Game/Audio/SFX/SC_NoiseDecoyClatter.SC_NoiseDecoyClatter"));
	Catalog.WatchtowerAlarmBell = MakeSoftSound(TEXT("/Game/Audio/SFX/SC_WatchtowerAlarmBell.SC_WatchtowerAlarmBell"));
	// 稻草人三件：约定路径先行，资产待配（清单见 Audio/README.md
	// 「稻草人三件待配资产」），未落盘时异步加载失败记失败集静默
	Catalog.ScarecrowTearing  = MakeSoftSound(TEXT("/Game/Audio/SFX/SC_ScarecrowTearing.SC_ScarecrowTearing"));
	Catalog.ScarecrowTornDown = MakeSoftSound(TEXT("/Game/Audio/SFX/SC_ScarecrowTornDown.SC_ScarecrowTornDown"));
	Catalog.ScarecrowRepaired = MakeSoftSound(TEXT("/Game/Audio/SFX/SC_ScarecrowRepaired.SC_ScarecrowRepaired"));
	Catalog.UIClick       = MakeSoftSound(TEXT("/Game/Audio/UI/SC_UIClick.SC_UIClick"));
	Catalog.UIConfirm     = MakeSoftSound(TEXT("/Game/Audio/UI/SC_UIConfirm.SC_UIConfirm"));
	Catalog.UIError       = MakeSoftSound(TEXT("/Game/Audio/UI/SC_UIError.SC_UIError"));
}

ULDAudioManager* ULDAudioManager::Get(const UObject* WorldContext)
{
	if (!WorldContext) return nullptr;
	if (const UWorld* World = WorldContext->GetWorld())
	{
		if (UGameInstance* GI = World->GetGameInstance())
		{
			return GI->GetSubsystem<ULDAudioManager>();
		}
	}
	return nullptr;
}

void ULDAudioManager::Initialize(FSubsystemCollectionBase& Collection)
{
	Super::Initialize(Collection);
	LoadVolumes();
	// 切后台静音/回前台恢复（与 GameMode 切后台存档同一对委托，各管各的）
	BackgroundDelegateHandle = FCoreDelegates::ApplicationWillEnterBackgroundDelegate
		.AddUObject(this, &ULDAudioManager::OnApplicationWillEnterBackground);
	ForegroundDelegateHandle = FCoreDelegates::ApplicationHasEnteredForegroundDelegate
		.AddUObject(this, &ULDAudioManager::OnApplicationHasEnteredForeground);
}

void ULDAudioManager::Deinitialize()
{
	FCoreDelegates::ApplicationWillEnterBackgroundDelegate.Remove(BackgroundDelegateHandle);
	FCoreDelegates::ApplicationHasEnteredForegroundDelegate.Remove(ForegroundDelegateHandle);
	if (UWorld* World = GetWorld())
	{
		World->GetTimerManager().ClearTimer(WatchdogTimer);
	}
	StopLoop(WindLoop, 0.f);
	StopLoop(WeatherLoop, 0.f);
	StopLoop(AcidRainLoopState, 0.f);
	for (TPair<FName, FCampfireLoopState>& Pair : CampfireLoops)
	{
		StopLoop(Pair.Value.Loop, 0.f);
	}
	for (TPair<FName, FGeneratorLoopState>& Pair : GeneratorLoops)
	{
		StopLoop(Pair.Value.Loop, 0.f);
	}
	for (TPair<FName, FBurnLoopState>& Pair : BurnLoops)
	{
		StopLoop(Pair.Value.Loop, 0.f);
	}
	PendingOneShots.Reset();
	Super::Deinitialize();
}

// ---------------------------------------------------------------------------
// 目录与异步加载
// ---------------------------------------------------------------------------

void ULDAudioManager::SetCatalog(const FLDAudioCatalog& NewCatalog)
{
	StopLoop(WindLoop, 0.2f);
	StopLoop(WeatherLoop, 0.2f);
	StopLoop(AcidRainLoopState, 0.2f);
	for (TPair<FName, FCampfireLoopState>& Pair : CampfireLoops)
	{
		StopLoop(Pair.Value.Loop, 0.2f);
	}
	for (TPair<FName, FGeneratorLoopState>& Pair : GeneratorLoops)
	{
		StopLoop(Pair.Value.Loop, 0.2f);
	}
	for (TPair<FName, FBurnLoopState>& Pair : BurnLoops)
	{
		StopLoop(Pair.Value.Loop, 0.2f);
	}
	Catalog = NewCatalog;
	LoadedSoundCache.Reset();
	FailedPaths.Reset();
	PendingOneShots.Reset();
	// 环境还开着就按新目录重启（资产未载完时载完回调会再 Refresh）
	RefreshAmbientLoops();
	UpdateCampfireLoops();
	UpdateGeneratorLoops();
	UpdateBurnLoops();
}

void ULDAudioManager::PreloadCatalogAsync()
{
	const TSoftObjectPtr<USoundBase>* All[] = {
		&Catalog.WindDayLoop, &Catalog.WindNightLoop, &Catalog.RainLoop,
		&Catalog.DustStormLoop, &Catalog.CampfireLoop, &Catalog.GeneratorLoop,
		&Catalog.MolotovBurnLoop, &Catalog.NoiseDecoyRingLoop,
		&Catalog.AcidRainLoop, &Catalog.ColdSnapWindLoop,
		&Catalog.CombatHit,
		&Catalog.Gather, &Catalog.PlayerHurt, &Catalog.GeigerClick,
		&Catalog.ThrowWhoosh, &Catalog.MolotovBreak, &Catalog.PipeBombExplosion,
		&Catalog.FlareLaunch, &Catalog.FlareDeploy,
		&Catalog.FlareExtinguish, &Catalog.WaterSplash, &Catalog.WaterWade,
		&Catalog.NoiseDecoyClatter, &Catalog.WatchtowerAlarmBell,
		&Catalog.ScarecrowTearing, &Catalog.ScarecrowTornDown,
		&Catalog.ScarecrowRepaired,
		&Catalog.UIClick,
		&Catalog.UIConfirm, &Catalog.UIError,
	};
	for (const TSoftObjectPtr<USoundBase>* Sound : All)
	{
		ResolveOrRequestLoad(*Sound);
	}
}

USoundBase* ULDAudioManager::ResolveSoundAsync(const TSoftObjectPtr<USoundBase>& Sound)
{
	// 公开包装：与内部解析同一口径（已载返回、未载异步加载返回
	// nullptr、确认不存在记失败集不再重试），供自带音频组件的
	// 系统在既有低频拍内重试取资产，不同步加载卡帧。
	return ResolveOrRequestLoad(Sound);
}

USoundBase* ULDAudioManager::ResolveOrRequestLoad(const TSoftObjectPtr<USoundBase>& Sound)
{
	const FSoftObjectPath Path = Sound.ToSoftObjectPath();
	if (!Path.IsValid())
	{
		return nullptr; // 目录槽位没填资产：静默
	}
	const FString PathKey = Path.ToString();
	if (TObjectPtr<USoundBase>* Cached = LoadedSoundCache.Find(PathKey))
	{
		return Cached->Get();
	}
	if (USoundBase* AlreadyLoaded = Sound.Get())
	{
		// 被别的系统载进内存了：收进缓存防 GC 卸载后反复重载
		LoadedSoundCache.Add(PathKey, AlreadyLoaded);
		return AlreadyLoaded;
	}
	if (FailedPaths.Contains(PathKey))
	{
		// 已确认资产不存在（Content/Audio 未交付阶段的常态）：
		// 不再反复发起加载请求刷日志/耗 IO，换目录时清掉重判。
		return nullptr;
	}
	RequestLoad(Path);
	return nullptr;
}

void ULDAudioManager::RequestLoad(const FSoftObjectPath& Path)
{
	const FString PathKey = Path.ToString();
	if (LoadingPaths.Contains(PathKey))
	{
		return;
	}
	LoadingPaths.Add(PathKey);
	FStreamableManager& Streamable = UAssetManager::Get().GetStreamableManager();
	TSharedPtr<FStreamableHandle> Handle = Streamable.RequestAsyncLoad(
		Path, FStreamableDelegate::CreateUObject(this, &ULDAudioManager::OnSoundLoaded, PathKey));
	if (Handle.IsValid())
	{
		// 句柄必须持有到加载完成，否则请求可能被取消
		ActiveLoadHandles.Add(Handle);
	}
	else
	{
		LoadingPaths.Remove(PathKey);
	}
}

void ULDAudioManager::OnSoundLoaded(FString PathKey)
{
	LoadingPaths.Remove(PathKey);
	ActiveLoadHandles.RemoveAll([](const TSharedPtr<FStreamableHandle>& Handle)
	{
		return !Handle.IsValid() || Handle->HasLoadCompleted();
	});

	USoundBase* Loaded = Cast<USoundBase>(FSoftObjectPath(PathKey).ResolveObject());
	if (!Loaded)
	{
		// 资产不存在/路径写错：记失败、丢掉等它的排队声，之后静默跳过
		FailedPaths.Add(PathKey);
		PendingOneShots.RemoveAll([&PathKey](const FPendingOneShot& Pending)
		{
			return Pending.PathKey == PathKey;
		});
		UE_LOG(LogLDAudio, Verbose, TEXT("音频资产不存在，静默跳过: %s"), *PathKey);
		return;
	}
	LoadedSoundCache.Add(PathKey, Loaded);

	// 补播排队的一次性音效（未过期、未切后台、声道预算仍过）
	const double Now = FPlatformTime::Seconds();
	for (int32 i = PendingOneShots.Num() - 1; i >= 0; --i)
	{
		const FPendingOneShot Pending = PendingOneShots[i];
		if (Pending.PathKey != PathKey)
		{
			continue;
		}
		PendingOneShots.RemoveAt(i);
		if (bSuspended || Now - Pending.RequestSeconds > PendingOneShotMaxAgeSeconds)
		{
			continue;
		}
		if (AcquireVoiceSlot(Pending.Kind))
		{
			PlayResolvedOneShot(Loaded, Pending.bIs2D, Pending.Location,
				Pending.Kind, Pending.VolumeMultiplier, Pending.PitchMultiplier);
		}
	}

	// 循环类资产载完：环境/篝火/发电机/火焰区按期望状态补启
	RefreshAmbientLoops();
	UpdateCampfireLoops();
	UpdateGeneratorLoops();
	UpdateBurnLoops();
}

// ---------------------------------------------------------------------------
// 环境氛围与篝火循环
// ---------------------------------------------------------------------------

void ULDAudioManager::StartAmbient(bool bNight)
{
	bAmbientDesired = true;
	bAmbientNight = bNight;
	RefreshAmbientLoops();
	EnsureWatchdog();
}

void ULDAudioManager::StopAmbient()
{
	bAmbientDesired = false;
	StopLoop(WindLoop, AmbientFadeSeconds);
	StopLoop(WeatherLoop, AmbientFadeSeconds);
	// 酸雨/寒潮期望状态保留：StartAmbient 恢复时事件未停则自动续播
	StopLoop(AcidRainLoopState, AmbientFadeSeconds);
	StopWatchdogIfIdle();
}

void ULDAudioManager::SetAmbientNight(bool bNight)
{
	bAmbientNight = bNight;
	RefreshAmbientLoops();
}

void ULDAudioManager::SetWeatherAmbient(ELDAudioWeather Weather)
{
	CurrentWeather = Weather;
	RefreshAmbientLoops();
}

void ULDAudioManager::SetAcidRainAmbient(bool bActive)
{
	if (bAcidRainDesired == bActive)
	{
		return; // 同值重复调（驱动方节拍）不重启淡入淡出
	}
	bAcidRainDesired = bActive;
	// 淡入/淡出与天气层顶替恢复都在 RefreshAmbientLoops 内
	// （AmbientFadeSeconds 交叉）；环境未启动/切后台时只记期望
	// 状态，StartAmbient/回前台统一补启。看门狗保活防资产未
	// 载完时无人重试（OnSoundLoaded 也会 Refresh，双保险）。
	RefreshAmbientLoops();
	EnsureWatchdog();
	StopWatchdogIfIdle();
}

void ULDAudioManager::SetColdSnapAmbient(bool bActive)
{
	if (bColdSnapDesired == bActive)
	{
		return; // 同值重复调（驱动方边沿）不重启交叉淡变
	}
	bColdSnapDesired = bActive;
	// 资产顶替/切回都在 RefreshAmbientLoops 的风声选择处
	// （StartLoop2D 换资产走 AmbientFadeSeconds 交叉淡变）；
	// 环境未启动/切后台时只记期望状态，StartAmbient/回前台
	// 统一补启。看门狗保活同酸雨口径（资产未载完时重试）。
	RefreshAmbientLoops();
	EnsureWatchdog();
	StopWatchdogIfIdle();
}

void ULDAudioManager::SetWindIntensity(float Intensity01)
{
	WindIntensity = FMath::Clamp(Intensity01, 0.f, 1.f);
	RefreshAmbientLoops(); // 同资产只更新音量，不重启循环
}

void ULDAudioManager::RefreshAmbientLoops()
{
	if (!bAmbientDesired || bSuspended)
	{
		return; // 切后台时循环是暂停态，不在这里启停，回前台统一恢复
	}
	// 风声基准音量：强度 0 也保留 0.3 底噪（完全无声像 bug），夜里略收
	float WindBase = 0.3f + 0.7f * WindIntensity;
	if (bAmbientNight)
	{
		WindBase *= 0.85f;
	}
	// 寒潮进行中顶替普通昼/夜风声资产（同一 WindLoop 声道交叉
	// 淡变，不双叠两层风声）；寒潮是白天事件，夜里误开也以
	// 寒潮资产优先、音量仍吃上方夜里 0.85 收缩。资产缺失时
	// ResolveOrRequestLoad 静默、风声暂缺不崩（同其它槽口径）。
	StartLoop2D(WindLoop,
		bColdSnapDesired ? Catalog.ColdSnapWindLoop
			: (bAmbientNight ? Catalog.WindNightLoop : Catalog.WindDayLoop),
		WindBase);

	if (bAcidRainDesired)
	{
		// 酸雨层顶替天气层：酸雨循环淡入、普通雨/沙尘层淡出，
		// 不双层叠雨声（声道数不变）；基准 0.85 略高于普通雨
		// 0.8，补偿腐蚀滋滋层被雨幕掩蔽。看门狗每拍走到这里时
		// StartLoop2D 同资产只更新音量、StopLoop 已停无副作用。
		StartLoop2D(AcidRainLoopState, Catalog.AcidRainLoop, 0.85f);
		StopLoop(WeatherLoop, AmbientFadeSeconds);
		return;
	}
	StopLoop(AcidRainLoopState, AmbientFadeSeconds);
	switch (CurrentWeather)
	{
	case ELDAudioWeather::Rain:
		StartLoop2D(WeatherLoop, Catalog.RainLoop, 0.8f);
		break;
	case ELDAudioWeather::DustStorm:
		StartLoop2D(WeatherLoop, Catalog.DustStormLoop, 0.9f);
		break;
	case ELDAudioWeather::Clear:
	case ELDAudioWeather::Fog: // 雾无专属声层，靠风声变闷的资产差异表达即可
	default:
		StopLoop(WeatherLoop, AmbientFadeSeconds);
		break;
	}
}

void ULDAudioManager::StartLoop2D(FLoopState& Loop,
	const TSoftObjectPtr<USoundBase>& Sound, float BaseVolume)
{
	Loop.BaseVolume = BaseVolume;
	const FString PathKey = Sound.ToSoftObjectPath().ToString();
	UAudioComponent* Existing = Loop.Component.Get();
	if (Existing && Existing->IsPlaying())
	{
		if (Loop.CurrentPathKey == PathKey)
		{
			// 同资产已在播：只更新音量（风强/分组变化走这里）
			Existing->SetVolumeMultiplier(
				EffectiveVolume(ELDAudioVolumeGroup::Ambient, BaseVolume));
			return;
		}
		// 换资产（昼夜切换）：旧的淡出、新的淡入，短暂重叠即交叉淡变
		StopLoop(Loop, AmbientFadeSeconds);
	}
	USoundBase* Resolved = ResolveOrRequestLoad(Sound);
	if (!Resolved || !GetWorld())
	{
		return; // 资产未载完：期望状态已记，OnSoundLoaded 会再 Refresh
	}
	// bPersistAcrossLevelTransition=true：跨关卡风声不中断重启
	UAudioComponent* Component = UGameplayStatics::SpawnSound2D(
		this, Resolved, 0.f, 1.f, 0.f, nullptr, true, true);
	if (!Component)
	{
		return;
	}
	Loop.Component = Component;
	Loop.CurrentPathKey = PathKey;
	Loop.StartSeconds = FPlatformTime::Seconds();
	const float Target = EffectiveVolume(ELDAudioVolumeGroup::Ambient, BaseVolume);
	if (AmbientFadeSeconds > 0.f)
	{
		Component->FadeIn(AmbientFadeSeconds, Target);
	}
	else
	{
		Component->SetVolumeMultiplier(Target);
	}
}

void ULDAudioManager::StopLoop(FLoopState& Loop, float FadeSeconds)
{
	if (UAudioComponent* Component = Loop.Component.Get())
	{
		if (FadeSeconds > 0.f && Component->IsPlaying())
		{
			Component->FadeOut(FadeSeconds, 0.f); // 淡完自动停+销毁
		}
		else
		{
			Component->Stop();
		}
	}
	Loop.Component.Reset();
	Loop.CurrentPathKey.Reset();
}

void ULDAudioManager::RegisterCampfireLoop(AActor* CampfireActor)
{
	if (!CampfireActor)
	{
		return;
	}
	FCampfireLoopState& State = CampfireLoops.FindOrAdd(CampfireActor->GetFName());
	State.Actor = CampfireActor;
	UpdateCampfireLoops();
	EnsureWatchdog();
}

void ULDAudioManager::UnregisterCampfireLoop(AActor* CampfireActor)
{
	if (!CampfireActor)
	{
		return;
	}
	if (FCampfireLoopState* State = CampfireLoops.Find(CampfireActor->GetFName()))
	{
		StopLoop(State->Loop, CampfireFadeSeconds);
		CampfireLoops.Remove(CampfireActor->GetFName());
	}
	StopWatchdogIfIdle();
}

void ULDAudioManager::UpdateCampfireLoops()
{
	if (bSuspended)
	{
		return;
	}
	FVector Listener;
	const bool bHasListener = GetListenerLocation(Listener);

	// 清理已销毁篝火的登记，顺带算距离排序（篝火数量少，0.5s 一次无压力）
	struct FCandidate { FName Key; float Distance; };
	TArray<FCandidate> Candidates;
	for (auto It = CampfireLoops.CreateIterator(); It; ++It)
	{
		AActor* Actor = It.Value().Actor.Get();
		if (!Actor)
		{
			StopLoop(It.Value().Loop, 0.f);
			It.RemoveCurrent();
			continue;
		}
		const float Distance = bHasListener
			? FVector::Dist(Listener, Actor->GetActorLocation())
			: TNumericLimits<float>::Max();
		Candidates.Add({ It.Key(), Distance });
	}
	Candidates.Sort([](const FCandidate& A, const FCandidate& B)
	{
		return A.Distance < B.Distance;
	});

	const double Now = FPlatformTime::Seconds();
	for (int32 i = 0; i < Candidates.Num(); ++i)
	{
		FCampfireLoopState& State = CampfireLoops[Candidates[i].Key];
		const bool bPlaying = State.Loop.Component.IsValid()
			&& State.Loop.Component->IsPlaying();
		// 迟滞：未播的 18m 内才起，已播的 22m 外才停；且只播最近 2 堆
		const float DistanceLimit = bPlaying ? CampfireStopDistance : CampfireStartDistance;
		const bool bShouldPlay = i < MaxActiveCampfireLoops
			&& Candidates[i].Distance <= DistanceLimit;

		if (!bShouldPlay)
		{
			if (bPlaying)
			{
				StopLoop(State.Loop, CampfireFadeSeconds);
			}
			continue;
		}
		// 距离衰减基准音量：6m 内满、18m 处降到约 0.15
		const float Falloff = FMath::Clamp(
			1.f - (Candidates[i].Distance - CampfireFullVolumeDistance)
				/ (CampfireStartDistance - CampfireFullVolumeDistance),
			0.15f, 1.f);
		State.Loop.BaseVolume = 0.9f * Falloff;

		if (bPlaying)
		{
			// 淡入未结束时不抢音量控制，免得淡入被打断跳变
			if (Now - State.Loop.StartSeconds >= CampfireFadeSeconds)
			{
				State.Loop.Component->SetVolumeMultiplier(EffectiveVolume(
					ELDAudioVolumeGroup::Ambient, State.Loop.BaseVolume));
			}
			continue;
		}
		USoundBase* Resolved = ResolveOrRequestLoad(Catalog.CampfireLoop);
		if (!Resolved || !GetWorld())
		{
			continue; // 资产未到/未载完，静默，看门狗下拍再试
		}
		AActor* Actor = State.Actor.Get();
		UAudioComponent* Component = UGameplayStatics::SpawnSoundAtLocation(
			this, Resolved, Actor->GetActorLocation(), FRotator::ZeroRotator,
			0.f, 1.f, 0.f, nullptr, nullptr, Actor);
		if (!Component)
		{
			continue;
		}
		State.Loop.Component = Component;
		State.Loop.CurrentPathKey = Catalog.CampfireLoop.ToSoftObjectPath().ToString();
		State.Loop.StartSeconds = Now;
		Component->FadeIn(CampfireFadeSeconds, EffectiveVolume(
			ELDAudioVolumeGroup::Ambient, State.Loop.BaseVolume));
	}
}

void ULDAudioManager::RegisterGeneratorLoop(AActor* GeneratorActor, float Load01)
{
	if (!GeneratorActor)
	{
		return;
	}
	FGeneratorLoopState& State = GeneratorLoops.FindOrAdd(GeneratorActor->GetFName());
	State.Actor = GeneratorActor;
	State.Load01 = FMath::Clamp(Load01, 0.f, 1.f);
	UpdateGeneratorLoops();
	EnsureWatchdog();
}

void ULDAudioManager::UnregisterGeneratorLoop(AActor* GeneratorActor)
{
	if (!GeneratorActor)
	{
		return;
	}
	if (FGeneratorLoopState* State = GeneratorLoops.Find(GeneratorActor->GetFName()))
	{
		StopLoop(State->Loop, GeneratorFadeSeconds);
		GeneratorLoops.Remove(GeneratorActor->GetFName());
	}
	StopWatchdogIfIdle();
}

void ULDAudioManager::SetGeneratorLoopLoad(AActor* GeneratorActor, float Load01)
{
	if (!GeneratorActor)
	{
		return;
	}
	if (FGeneratorLoopState* State = GeneratorLoops.Find(GeneratorActor->GetFName()))
	{
		State->Load01 = FMath::Clamp(Load01, 0.f, 1.f);
		// 不立即刷音量/音高：0.5s 看门狗 UpdateGeneratorLoops 统一
		// 应用，负载抖动（设备频繁注册/注销）不逐次改声道参数。
	}
}

void ULDAudioManager::UpdateGeneratorLoops()
{
	if (bSuspended)
	{
		return;
	}
	FVector Listener;
	const bool bHasListener = GetListenerLocation(Listener);

	// 清理已销毁发电机的登记，顺带算距离排序（数量少，0.5s 一次无压力）
	struct FCandidate { FName Key; float Distance; };
	TArray<FCandidate> Candidates;
	for (auto It = GeneratorLoops.CreateIterator(); It; ++It)
	{
		AActor* Actor = It.Value().Actor.Get();
		if (!Actor)
		{
			StopLoop(It.Value().Loop, 0.f);
			It.RemoveCurrent();
			continue;
		}
		const float Distance = bHasListener
			? FVector::Dist(Listener, Actor->GetActorLocation())
			: TNumericLimits<float>::Max();
		Candidates.Add({ It.Key(), Distance });
	}
	Candidates.Sort([](const FCandidate& A, const FCandidate& B)
	{
		return A.Distance < B.Distance;
	});

	const double Now = FPlatformTime::Seconds();
	for (int32 i = 0; i < Candidates.Num(); ++i)
	{
		FGeneratorLoopState& State = GeneratorLoops[Candidates[i].Key];
		const bool bPlaying = State.Loop.Component.IsValid()
			&& State.Loop.Component->IsPlaying();
		// 迟滞：未播的 28m 内才起，已播的 32m 外才停；且只播最近 2 台
		const float DistanceLimit = bPlaying ? GeneratorStopDistance : GeneratorStartDistance;
		const bool bShouldPlay = i < MaxActiveGeneratorLoops
			&& Candidates[i].Distance <= DistanceLimit;

		if (!bShouldPlay)
		{
			if (bPlaying)
			{
				StopLoop(State.Loop, GeneratorFadeSeconds);
			}
			continue;
		}
		// 距离衰减：7m 内满、28m 处降到约 0.12；负载再乘 0.85~1.2
		// （满载更吵），音高 0.92~1.08（满载转速感略升，不夸张）。
		const float Falloff = FMath::Clamp(
			1.f - (Candidates[i].Distance - GeneratorFullVolumeDistance)
				/ (GeneratorStartDistance - GeneratorFullVolumeDistance),
			0.12f, 1.f);
		State.Loop.BaseVolume = Falloff * (0.85f + 0.35f * State.Load01);
		const float Pitch = 0.92f + 0.16f * State.Load01;

		if (bPlaying)
		{
			// 淡入未结束时不抢音量控制，免得淡入被打断跳变
			if (Now - State.Loop.StartSeconds >= GeneratorFadeSeconds)
			{
				State.Loop.Component->SetVolumeMultiplier(EffectiveVolume(
					ELDAudioVolumeGroup::Ambient, State.Loop.BaseVolume));
				State.Loop.Component->SetPitchMultiplier(Pitch);
			}
			continue;
		}
		USoundBase* Resolved = ResolveOrRequestLoad(Catalog.GeneratorLoop);
		if (!Resolved || !GetWorld())
		{
			continue; // 资产未到/未载完，静默，看门狗下拍再试
		}
		AActor* Actor = State.Actor.Get();
		UAudioComponent* Component = UGameplayStatics::SpawnSoundAtLocation(
			this, Resolved, Actor->GetActorLocation(), FRotator::ZeroRotator,
			0.f, Pitch, 0.f, nullptr, nullptr, Actor);
		if (!Component)
		{
			continue;
		}
		State.Loop.Component = Component;
		State.Loop.CurrentPathKey = Catalog.GeneratorLoop.ToSoftObjectPath().ToString();
		State.Loop.StartSeconds = Now;
		Component->FadeIn(GeneratorFadeSeconds, EffectiveVolume(
			ELDAudioVolumeGroup::Ambient, State.Loop.BaseVolume));
	}
}

void ULDAudioManager::RegisterBurnLoop(AActor* BurnActor)
{
	if (!BurnActor)
	{
		return;
	}
	FBurnLoopState& State = BurnLoops.FindOrAdd(BurnActor->GetFName());
	State.Actor = BurnActor;
	// 每处火焰随机音高：两处同烧时错开循环相位感（资产 4s 短循环，
	// 同音高同相位叠播会听出机械合唱）；池复用再点燃重新随机。
	State.Pitch = FMath::FRandRange(0.94f, 1.06f);
	UpdateBurnLoops();
	EnsureWatchdog();
}

void ULDAudioManager::UnregisterBurnLoop(AActor* BurnActor)
{
	if (!BurnActor)
	{
		return;
	}
	if (FBurnLoopState* State = BurnLoops.Find(BurnActor->GetFName()))
	{
		StopLoop(State->Loop, BurnLoopFadeSeconds);
		BurnLoops.Remove(BurnActor->GetFName());
	}
	StopWatchdogIfIdle();
}

void ULDAudioManager::UpdateBurnLoops()
{
	if (bSuspended)
	{
		return;
	}
	FVector Listener;
	const bool bHasListener = GetListenerLocation(Listener);

	// 清理已销毁火焰区的登记，顺带算距离排序（数量少，0.5s 一次无压力；
	// 池复用 Actor 不销毁，靠 ALDThrowable 熄火/回池时主动注销）
	struct FCandidate { FName Key; float Distance; };
	TArray<FCandidate> Candidates;
	for (auto It = BurnLoops.CreateIterator(); It; ++It)
	{
		AActor* Actor = It.Value().Actor.Get();
		if (!Actor)
		{
			StopLoop(It.Value().Loop, 0.f);
			It.RemoveCurrent();
			continue;
		}
		const float Distance = bHasListener
			? FVector::Dist(Listener, Actor->GetActorLocation())
			: TNumericLimits<float>::Max();
		Candidates.Add({ It.Key(), Distance });
	}
	Candidates.Sort([](const FCandidate& A, const FCandidate& B)
	{
		return A.Distance < B.Distance;
	});

	const double Now = FPlatformTime::Seconds();
	for (int32 i = 0; i < Candidates.Num(); ++i)
	{
		FBurnLoopState& State = BurnLoops[Candidates[i].Key];
		const bool bPlaying = State.Loop.Component.IsValid()
			&& State.Loop.Component->IsPlaying();
		// 迟滞：未播的 20m 内才起，已播的 24m 外才停；且只播最近 2 处
		const float DistanceLimit = bPlaying ? BurnStopDistance : BurnStartDistance;
		const bool bShouldPlay = i < MaxActiveBurnLoops
			&& Candidates[i].Distance <= DistanceLimit;

		if (!bShouldPlay)
		{
			if (bPlaying)
			{
				StopLoop(State.Loop, BurnLoopFadeSeconds);
			}
			continue;
		}
		// 距离衰减：5m 内满、20m 处降到约 0.12；基准 0.75 略低于
		// 篝火 0.9（资产均值与篝火同档，汽油火不盖战斗声）
		const float Falloff = FMath::Clamp(
			1.f - (Candidates[i].Distance - BurnFullVolumeDistance)
				/ (BurnStartDistance - BurnFullVolumeDistance),
			0.12f, 1.f);
		State.Loop.BaseVolume = 0.75f * Falloff;

		if (bPlaying)
		{
			// 淡入未结束时不抢音量控制，免得淡入被打断跳变
			if (Now - State.Loop.StartSeconds >= BurnLoopFadeSeconds)
			{
				State.Loop.Component->SetVolumeMultiplier(EffectiveVolume(
					ELDAudioVolumeGroup::Ambient, State.Loop.BaseVolume));
				State.Loop.Component->SetPitchMultiplier(State.Pitch);
			}
			continue;
		}
		USoundBase* Resolved = ResolveOrRequestLoad(Catalog.MolotovBurnLoop);
		if (!Resolved || !GetWorld())
		{
			continue; // 资产未到/未载完，静默，看门狗下拍再试
		}
		AActor* Actor = State.Actor.Get();
		UAudioComponent* Component = UGameplayStatics::SpawnSoundAtLocation(
			this, Resolved, Actor->GetActorLocation(), FRotator::ZeroRotator,
			0.f, State.Pitch, 0.f, nullptr, nullptr, Actor);
		if (!Component)
		{
			continue;
		}
		State.Loop.Component = Component;
		State.Loop.CurrentPathKey = Catalog.MolotovBurnLoop.ToSoftObjectPath().ToString();
		State.Loop.StartSeconds = Now;
		Component->FadeIn(BurnLoopFadeSeconds, EffectiveVolume(
			ELDAudioVolumeGroup::Ambient, State.Loop.BaseVolume));
	}
}

// ---------------------------------------------------------------------------
// 一次性音效
// ---------------------------------------------------------------------------

bool ULDAudioManager::PlayOneShotAtLocation(const TSoftObjectPtr<USoundBase>& Sound,
	FVector Location, ELDOneShotKind Kind, FName ThrottleKey,
	float VolumeMultiplier, float PitchMultiplier)
{
	return PlayOneShotInternal(Sound, false, Location, Kind, ThrottleKey,
		VolumeMultiplier, PitchMultiplier);
}

bool ULDAudioManager::PlayOneShot2D(const TSoftObjectPtr<USoundBase>& Sound,
	ELDOneShotKind Kind, FName ThrottleKey,
	float VolumeMultiplier, float PitchMultiplier)
{
	return PlayOneShotInternal(Sound, true, FVector::ZeroVector, Kind,
		ThrottleKey, VolumeMultiplier, PitchMultiplier);
}

bool ULDAudioManager::PlayOneShotInternal(const TSoftObjectPtr<USoundBase>& Sound,
	bool bIs2D, FVector Location, ELDOneShotKind Kind, FName ThrottleKey,
	float VolumeMultiplier, float PitchMultiplier)
{
	if (bSuspended || !Sound.ToSoftObjectPath().IsValid())
	{
		return false;
	}
	// 整组静音时连解码都省了（玩家把音效关到 0 就不该耗电）
	if (EffectiveVolume(ELDAudioVolumeGroup::SFX, 1.f) <= 0.f)
	{
		return false;
	}

	float FinalVolume = VolumeMultiplier;
	if (!bIs2D)
	{
		// 距离裁剪：超距直接不播；无玩家（主菜单等）时不裁剪
		FVector Listener;
		if (GetListenerLocation(Listener))
		{
			const float MaxDistance = MaxAudibleDistanceFor(Kind);
			const float Distance = FVector::Dist(Listener, Location);
			if (MaxDistance > 0.f && Distance > MaxDistance)
			{
				return false;
			}
			if (bManualDistanceFalloff && MaxDistance > 0.f)
			{
				// 平方衰减更接近听感；近身不衰减（下限距离内满音量）
				const float Ratio = FMath::Clamp(Distance / MaxDistance, 0.f, 1.f);
				FinalVolume *= 1.f - Ratio * Ratio;
			}
		}
	}

	// 同类节流（先查后记：被声道预算丢掉的不占节流窗口）
	const FName Key = ThrottleKey.IsNone() ? DefaultThrottleKey(Kind) : ThrottleKey;
	const double Now = FPlatformTime::Seconds();
	if (const double* Last = LastPlaySecondsByKey.Find(Key))
	{
		if (Now - *Last < BudgetFor(Kind).ThrottleSeconds)
		{
			return false;
		}
	}

	// 战斗/采集/盖革/水声轻微随机音高，防同一采样连播的机械感
	// （盖革真实计数本就随机、涉水约 0.45s 一声连播，音高微扰更自然）
	float FinalPitch = PitchMultiplier;
	if (Kind == ELDOneShotKind::Combat || Kind == ELDOneShotKind::Gather
		|| Kind == ELDOneShotKind::Geiger || Kind == ELDOneShotKind::Explosion
		|| Kind == ELDOneShotKind::Water)
	{
		FinalPitch *= FMath::FRandRange(0.94f, 1.06f);
	}
	else if (Kind == ELDOneShotKind::Alarm)
	{
		// 警钟只微扰 ±2%（多塔同敲错开相位感；±6% 会把钟音高
		// 挪近半音、听着像另一口钟）
		FinalPitch *= FMath::FRandRange(0.98f, 1.02f);
	}

	USoundBase* Resolved = ResolveOrRequestLoad(Sound);
	if (!Resolved)
	{
		if (FailedPaths.Contains(Sound.ToSoftObjectPath().ToString()))
		{
			return false; // 资产确认不存在，不排队
		}
		// 资产在异步加载：排队等载完补播（0.5s 内），先记节流防连点刷队
		if (PendingOneShots.Num() >= MaxPendingOneShots)
		{
			PendingOneShots.RemoveAt(0);
		}
		FPendingOneShot Pending;
		Pending.PathKey = Sound.ToSoftObjectPath().ToString();
		Pending.bIs2D = bIs2D;
		Pending.Location = Location;
		Pending.Kind = Kind;
		Pending.VolumeMultiplier = FinalVolume;
		Pending.PitchMultiplier = FinalPitch;
		Pending.RequestSeconds = Now;
		PendingOneShots.Add(Pending);
		LastPlaySecondsByKey.Add(Key, Now);
		return true;
	}

	if (!AcquireVoiceSlot(Kind))
	{
		return false;
	}
	LastPlaySecondsByKey.Add(Key, Now);
	return PlayResolvedOneShot(Resolved, bIs2D, Location, Kind,
		FinalVolume, FinalPitch);
}

bool ULDAudioManager::PlayResolvedOneShot(USoundBase* Sound, bool bIs2D,
	FVector Location, ELDOneShotKind Kind,
	float VolumeMultiplier, float PitchMultiplier)
{
	if (!Sound || !GetWorld())
	{
		return false;
	}
	const float Volume = EffectiveVolume(ELDAudioVolumeGroup::SFX, VolumeMultiplier);
	UAudioComponent* Component = bIs2D
		? UGameplayStatics::SpawnSound2D(this, Sound, Volume, PitchMultiplier)
		: UGameplayStatics::SpawnSoundAtLocation(this, Sound, Location,
			FRotator::ZeroRotator, Volume, PitchMultiplier);
	if (!Component)
	{
		return false;
	}
	FActiveOneShot Active;
	Active.Component = Component;
	Active.Kind = Kind;
	Active.StartSeconds = FPlatformTime::Seconds();
	ActiveOneShots.Add(Active);
	return true;
}

bool ULDAudioManager::AcquireVoiceSlot(ELDOneShotKind Kind)
{
	PruneActiveOneShots();
	const FKindBudget Budget = BudgetFor(Kind);
	int32 SameKind = 0;
	for (const FActiveOneShot& Active : ActiveOneShots)
	{
		if (Active.Kind == Kind)
		{
			++SameKind;
		}
	}
	if (SameKind >= Budget.MaxConcurrent)
	{
		return false;
	}
	if (ActiveOneShots.Num() < MaxConcurrentOneShots)
	{
		return true;
	}
	// 总声道满：高优先级（受伤/UI）可抢占最旧的低优先级声道，
	// 低优先级直接丢新声——宁可少一声战斗声，不能丢受伤反馈。
	int32 StealIndex = INDEX_NONE;
	double OldestStart = TNumericLimits<double>::Max();
	for (int32 i = 0; i < ActiveOneShots.Num(); ++i)
	{
		if (BudgetFor(ActiveOneShots[i].Kind).Priority < Budget.Priority
			&& ActiveOneShots[i].StartSeconds < OldestStart)
		{
			OldestStart = ActiveOneShots[i].StartSeconds;
			StealIndex = i;
		}
	}
	if (StealIndex == INDEX_NONE)
	{
		return false;
	}
	if (UAudioComponent* Stolen = ActiveOneShots[StealIndex].Component.Get())
	{
		Stolen->Stop();
	}
	ActiveOneShots.RemoveAt(StealIndex);
	return true;
}

void ULDAudioManager::PruneActiveOneShots()
{
	ActiveOneShots.RemoveAll([](const FActiveOneShot& Active)
	{
		const UAudioComponent* Component = Active.Component.Get();
		return !Component || !Component->IsPlaying();
	});
}

bool ULDAudioManager::PlayCombatHit(FVector Location)
{
	return PlayOneShotAtLocation(Catalog.CombatHit, Location, ELDOneShotKind::Combat);
}

bool ULDAudioManager::PlayGather(FVector Location)
{
	return PlayOneShotAtLocation(Catalog.Gather, Location, ELDOneShotKind::Gather);
}

bool ULDAudioManager::PlayPlayerHurt()
{
	return PlayOneShot2D(Catalog.PlayerHurt, ELDOneShotKind::Hurt);
}

bool ULDAudioManager::PlayGeigerClick(int32 IntensityLevel)
{
	// 强度只调音量档，频率在辐射区定时器（见头文件）；2D 播放
	// （计数器在玩家身上，不做空间定位/距离裁剪）。
	const float Volume = IntensityLevel >= 3 ? 0.95f
		: IntensityLevel == 2 ? 0.75f : 0.55f;
	return PlayOneShot2D(Catalog.GeigerClick, ELDOneShotKind::Geiger,
		TEXT("LD_Geiger"), Volume);
}

bool ULDAudioManager::PlayThrowWhoosh(FVector Location)
{
	return PlayOneShotAtLocation(Catalog.ThrowWhoosh, Location,
		ELDOneShotKind::Combat, TEXT("LD_ThrowWhoosh"), 0.4f);
}

bool ULDAudioManager::PlayMolotovBreak(FVector Location)
{
	return PlayOneShotAtLocation(Catalog.MolotovBreak, Location,
		ELDOneShotKind::Combat, TEXT("LD_MolotovBreak"), 0.95f);
}

bool ULDAudioManager::PlayPipeBombExplosion(FVector Location)
{
	return PlayOneShotAtLocation(Catalog.PipeBombExplosion, Location,
		ELDOneShotKind::Explosion, TEXT("LD_PipeBombExplosion"), 1.f);
}

bool ULDAudioManager::PlayFlareLaunch(FVector Location)
{
	return PlayOneShotAtLocation(Catalog.FlareLaunch, Location,
		ELDOneShotKind::Combat, TEXT("LD_FlareLaunch"), 0.9f);
}

bool ULDAudioManager::PlayFlareDeploy(FVector Location)
{
	return PlayOneShotAtLocation(Catalog.FlareDeploy, Location,
		ELDOneShotKind::Combat, TEXT("LD_FlareDeploy"), 0.8f);
}

bool ULDAudioManager::PlayFlareExtinguish(FVector Location)
{
	return PlayOneShotAtLocation(Catalog.FlareExtinguish, Location,
		ELDOneShotKind::Combat, TEXT("LD_FlareExtinguish"), 0.7f);
}

bool ULDAudioManager::PlayWaterSplash(FVector Location, bool bDeep,
	float VolumeScale)
{
	const float Volume = (bDeep ? 0.85f : 0.6f)
		* FMath::Clamp(VolumeScale, 0.f, 1.f);
	return PlayOneShotAtLocation(Catalog.WaterSplash, Location,
		ELDOneShotKind::Water, TEXT("LD_WaterSplash"), Volume);
}

bool ULDAudioManager::PlayWaterWade(FVector Location, bool bDeep)
{
	// 深水更闷：音量略高但音高压到 0.92（Water 类别 ±6% 随机
	// 叠加其上）；浅水轻快。资产本身峰值 -6 dBFS，连播不刺耳。
	return PlayOneShotAtLocation(Catalog.WaterWade, Location,
		ELDOneShotKind::Water, TEXT("LD_WaterWade"),
		bDeep ? 0.5f : 0.35f, bDeep ? 0.92f : 1.f);
}

bool ULDAudioManager::PlayNoiseDecoyClatter(FVector Location)
{
	return PlayOneShotAtLocation(Catalog.NoiseDecoyClatter, Location,
		ELDOneShotKind::Generic, TEXT("LD_NoiseDecoyClatter"), 0.9f);
}

bool ULDAudioManager::PlayWatchtowerAlarmBell(FVector Location, FName TowerKey)
{
	// 节流键按塔：TowerKey 为空时退回类别默认键（多塔共用一把
	// 锁、4s 内只响一座，仍防刷屏）；音量 0.95，距离衰减由
	// Alarm 类别 90m 裁剪+平方衰减统一算。
	return PlayOneShotAtLocation(Catalog.WatchtowerAlarmBell, Location,
		ELDOneShotKind::Alarm, TowerKey, 0.95f);
}

bool ULDAudioManager::PlayScarecrowTearing(FVector Location,
	int32 TearingCount)
{
	// 全局节流键：多座同时被撕共用一把锁，类别 0.9s 节流
	// 保证全图撕扯声至多约每 0.9s 一声；单座另有调用方
	// 2.5s 节流（见头文件）。撕扯只数只调音量不叠声道，
	// 音高随机微调防连播机械感（类别本身不带随机音高，
	// 在此显式传 PitchMultiplier）。
	const float Volume = 0.55f
		+ 0.08f * static_cast<float>(FMath::Clamp(TearingCount, 1, 4) - 1);
	return PlayOneShotAtLocation(Catalog.ScarecrowTearing, Location,
		ELDOneShotKind::Scarecrow, TEXT("LD_ScarecrowTearing"), Volume,
		FMath::FRandRange(0.92f, 1.08f));
}

bool ULDAudioManager::PlayScarecrowTornDown(FVector Location,
	FName ScarecrowKey)
{
	// 节流键按座：ScarecrowKey 为空时退回固定键（多座共用
	// 一把锁、0.9s 内只响一座，仍防刷屏）；音高微扰 ±4%
	// 让多座先后撕烂不完全同声。距离衰减由 Scarecrow 类别
	// 40m 裁剪+平方衰减统一算。
	return PlayOneShotAtLocation(Catalog.ScarecrowTornDown, Location,
		ELDOneShotKind::Scarecrow,
		ScarecrowKey.IsNone() ? FName(TEXT("LD_ScarecrowTornDown"))
			: ScarecrowKey,
		0.95f, FMath::FRandRange(0.96f, 1.04f));
}

bool ULDAudioManager::PlayScarecrowRepaired(FVector Location,
	FName ScarecrowKey)
{
	// 确认音音高不随机（同 UIConfirm 口径，玩家要认得这是
	// 「修好了」）；节流键按座同撕烂，空键退回固定键。
	return PlayOneShotAtLocation(Catalog.ScarecrowRepaired, Location,
		ELDOneShotKind::Scarecrow,
		ScarecrowKey.IsNone() ? FName(TEXT("LD_ScarecrowRepaired"))
			: ScarecrowKey,
		0.8f);
}

bool ULDAudioManager::PlayUIClick()
{
	return PlayOneShot2D(Catalog.UIClick, ELDOneShotKind::UI);
}

bool ULDAudioManager::PlayUIConfirm()
{
	return PlayOneShot2D(Catalog.UIConfirm, ELDOneShotKind::UI,
		TEXT("LD_UIConfirm"));
}

bool ULDAudioManager::PlayUIError()
{
	return PlayOneShot2D(Catalog.UIError, ELDOneShotKind::UI,
		TEXT("LD_UIError"));
}

float ULDAudioManager::MaxAudibleDistanceFor(ELDOneShotKind Kind) const
{
	switch (Kind)
	{
	case ELDOneShotKind::Combat:  return CombatMaxAudibleDistance;
	case ELDOneShotKind::Gather:  return GatherMaxAudibleDistance;
	case ELDOneShotKind::Generic: return GenericMaxAudibleDistance;
	case ELDOneShotKind::Explosion: return ExplosionMaxAudibleDistance;
	case ELDOneShotKind::Water:   return WaterMaxAudibleDistance;
	case ELDOneShotKind::Alarm:   return AlarmMaxAudibleDistance;
	case ELDOneShotKind::Scarecrow: return ScarecrowMaxAudibleDistance;
	case ELDOneShotKind::Hurt:
	case ELDOneShotKind::UI:
	case ELDOneShotKind::Geiger:
	default:                      return 0.f; // 2D 反馈声不裁剪
	}
}

bool ULDAudioManager::GetListenerLocation(FVector& OutLocation) const
{
	// 用玩家 Pawn 位置近似听者（第三人称相机离主角不远，裁剪口径足够；
	// 真正的空间化仍由引擎 AudioListener 按相机算）
	if (APawn* Pawn = UGameplayStatics::GetPlayerPawn(this, 0))
	{
		OutLocation = Pawn->GetActorLocation();
		return true;
	}
	return false;
}

// ---------------------------------------------------------------------------
// 音量分组与持久化
// ---------------------------------------------------------------------------

float ULDAudioManager::EffectiveVolume(ELDAudioVolumeGroup Group, float BaseVolume) const
{
	float GroupVolume = 1.f;
	switch (Group)
	{
	case ELDAudioVolumeGroup::Master:  GroupVolume = 1.f; break;
	case ELDAudioVolumeGroup::Ambient: GroupVolume = AmbientVolume; break;
	case ELDAudioVolumeGroup::SFX:     GroupVolume = SFXVolume; break;
	}
	return FMath::Max(0.f, MasterVolume * GroupVolume * BaseVolume);
}

void ULDAudioManager::SetGroupVolume(ELDAudioVolumeGroup Group, float Value, bool bPersist)
{
	const float Clamped = FMath::Clamp(Value, 0.f, 1.f);
	switch (Group)
	{
	case ELDAudioVolumeGroup::Master:  MasterVolume = Clamped; break;
	case ELDAudioVolumeGroup::Ambient: AmbientVolume = Clamped; break;
	case ELDAudioVolumeGroup::SFX:     SFXVolume = Clamped; break;
	}
	ApplyLoopVolumes(); // 正在播的循环立即跟随，一次性新声自然用新值
	if (bPersist)
	{
		SaveVolumes();
	}
}

float ULDAudioManager::GetGroupVolume(ELDAudioVolumeGroup Group) const
{
	switch (Group)
	{
	case ELDAudioVolumeGroup::Master:  return MasterVolume;
	case ELDAudioVolumeGroup::Ambient: return AmbientVolume;
	case ELDAudioVolumeGroup::SFX:     return SFXVolume;
	}
	return 1.f;
}

void ULDAudioManager::ApplyLoopVolumes()
{
	if (UAudioComponent* Component = WindLoop.Component.Get())
	{
		Component->SetVolumeMultiplier(EffectiveVolume(
			ELDAudioVolumeGroup::Ambient, WindLoop.BaseVolume));
	}
	if (UAudioComponent* Component = WeatherLoop.Component.Get())
	{
		Component->SetVolumeMultiplier(EffectiveVolume(
			ELDAudioVolumeGroup::Ambient, WeatherLoop.BaseVolume));
	}
	if (UAudioComponent* Component = AcidRainLoopState.Component.Get())
	{
		Component->SetVolumeMultiplier(EffectiveVolume(
			ELDAudioVolumeGroup::Ambient, AcidRainLoopState.BaseVolume));
	}
	for (TPair<FName, FCampfireLoopState>& Pair : CampfireLoops)
	{
		if (UAudioComponent* Component = Pair.Value.Loop.Component.Get())
		{
			Component->SetVolumeMultiplier(EffectiveVolume(
				ELDAudioVolumeGroup::Ambient, Pair.Value.Loop.BaseVolume));
		}
	}
	for (TPair<FName, FGeneratorLoopState>& Pair : GeneratorLoops)
	{
		if (UAudioComponent* Component = Pair.Value.Loop.Component.Get())
		{
			Component->SetVolumeMultiplier(EffectiveVolume(
				ELDAudioVolumeGroup::Ambient, Pair.Value.Loop.BaseVolume));
		}
	}
	for (TPair<FName, FBurnLoopState>& Pair : BurnLoops)
	{
		if (UAudioComponent* Component = Pair.Value.Loop.Component.Get())
		{
			Component->SetVolumeMultiplier(EffectiveVolume(
				ELDAudioVolumeGroup::Ambient, Pair.Value.Loop.BaseVolume));
		}
	}
}

void ULDAudioManager::LoadVolumes()
{
	if (!GConfig)
	{
		return;
	}
	float Value = 0.f;
	if (GConfig->GetFloat(LDSettings::QualityConfigSection, MasterVolumeKey,
		Value, GGameUserSettingsIni))
	{
		MasterVolume = FMath::Clamp(Value, 0.f, 1.f);
	}
	if (GConfig->GetFloat(LDSettings::QualityConfigSection, AmbientVolumeKey,
		Value, GGameUserSettingsIni))
	{
		AmbientVolume = FMath::Clamp(Value, 0.f, 1.f);
	}
	if (GConfig->GetFloat(LDSettings::QualityConfigSection, SFXVolumeKey,
		Value, GGameUserSettingsIni))
	{
		SFXVolume = FMath::Clamp(Value, 0.f, 1.f);
	}
}

void ULDAudioManager::SaveVolumes()
{
	if (!GConfig)
	{
		return;
	}
	// 值没变不写盘（滑杆松手/重复调用不磨损闪存，与画质档持久化同口径）
	const struct { const TCHAR* Key; float Value; } Entries[] = {
		{ MasterVolumeKey, MasterVolume },
		{ AmbientVolumeKey, AmbientVolume },
		{ SFXVolumeKey, SFXVolume },
	};
	bool bChanged = false;
	for (const auto& Entry : Entries)
	{
		float Existing = -1.f;
		const bool bHas = GConfig->GetFloat(LDSettings::QualityConfigSection,
			Entry.Key, Existing, GGameUserSettingsIni);
		if (!bHas || !FMath::IsNearlyEqual(Existing, Entry.Value))
		{
			GConfig->SetFloat(LDSettings::QualityConfigSection, Entry.Key,
				Entry.Value, GGameUserSettingsIni);
			bChanged = true;
		}
	}
	if (bChanged)
	{
		GConfig->Flush(false, GGameUserSettingsIni);
	}
}

void ULDAudioManager::ResetVolumesToDefault()
{
	MasterVolume = 1.f;
	AmbientVolume = 0.8f;
	SFXVolume = 1.f;
	ApplyLoopVolumes();
	SaveVolumes();
}

// ---------------------------------------------------------------------------
// 切后台与看门狗
// ---------------------------------------------------------------------------

void ULDAudioManager::OnApplicationWillEnterBackground()
{
	bSuspended = true;
	// 一次性声直接停（回前台补播旧战斗声很出戏），循环暂停保留进度
	PruneActiveOneShots();
	for (FActiveOneShot& Active : ActiveOneShots)
	{
		if (UAudioComponent* Component = Active.Component.Get())
		{
			Component->Stop();
		}
	}
	ActiveOneShots.Reset();
	PendingOneShots.Reset();
	auto PauseLoop = [](FLoopState& Loop)
	{
		if (UAudioComponent* Component = Loop.Component.Get())
		{
			Component->SetPaused(true);
		}
	};
	PauseLoop(WindLoop);
	PauseLoop(WeatherLoop);
	PauseLoop(AcidRainLoopState);
	for (TPair<FName, FCampfireLoopState>& Pair : CampfireLoops)
	{
		PauseLoop(Pair.Value.Loop);
	}
	for (TPair<FName, FGeneratorLoopState>& Pair : GeneratorLoops)
	{
		PauseLoop(Pair.Value.Loop);
	}
	for (TPair<FName, FBurnLoopState>& Pair : BurnLoops)
	{
		PauseLoop(Pair.Value.Loop);
	}
}

void ULDAudioManager::OnApplicationHasEnteredForeground()
{
	bSuspended = false;
	auto ResumeLoop = [](FLoopState& Loop)
	{
		if (UAudioComponent* Component = Loop.Component.Get())
		{
			Component->SetPaused(false);
		}
	};
	ResumeLoop(WindLoop);
	ResumeLoop(WeatherLoop);
	ResumeLoop(AcidRainLoopState);
	for (TPair<FName, FCampfireLoopState>& Pair : CampfireLoops)
	{
		ResumeLoop(Pair.Value.Loop);
	}
	for (TPair<FName, FGeneratorLoopState>& Pair : GeneratorLoops)
	{
		ResumeLoop(Pair.Value.Loop);
	}
	for (TPair<FName, FBurnLoopState>& Pair : BurnLoops)
	{
		ResumeLoop(Pair.Value.Loop);
	}
	// 后台期间组件可能已被系统回收/播完：按期望状态补启，静默不弹窗
	RefreshAmbientLoops();
	UpdateCampfireLoops();
	UpdateGeneratorLoops();
	UpdateBurnLoops();
	EnsureWatchdog();
}

void ULDAudioManager::EnsureWatchdog()
{
	if (!bAmbientDesired && !bAcidRainDesired && !bColdSnapDesired
		&& CampfireLoops.IsEmpty()
		&& GeneratorLoops.IsEmpty() && BurnLoops.IsEmpty())
	{
		return;
	}
	UWorld* World = GetWorld();
	if (!World)
	{
		return; // 世界未就绪：期望状态已记，下次调用/回前台再挂
	}
	FTimerManager& Timers = World->GetTimerManager();
	if (!Timers.IsTimerActive(WatchdogTimer))
	{
		Timers.SetTimer(WatchdogTimer, this, &ULDAudioManager::OnWatchdog,
			WatchdogIntervalSeconds, true);
	}
}

void ULDAudioManager::StopWatchdogIfIdle()
{
	if (bAmbientDesired || bAcidRainDesired || bColdSnapDesired
		|| !CampfireLoops.IsEmpty()
		|| !GeneratorLoops.IsEmpty() || !BurnLoops.IsEmpty())
	{
		return;
	}
	if (UWorld* World = GetWorld())
	{
		World->GetTimerManager().ClearTimer(WatchdogTimer);
	}
}

void ULDAudioManager::OnWatchdog()
{
	if (bSuspended)
	{
		return;
	}
	PruneActiveOneShots();
	// 循环资产没开 Loop 时播完自动重播（兜底）；开了 Loop 时
	// StartLoop2D 发现同资产在播只更新音量，近乎零开销。
	RefreshAmbientLoops();
	UpdateCampfireLoops();
	UpdateGeneratorLoops();
	UpdateBurnLoops();
	StopWatchdogIfIdle();
}

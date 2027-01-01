#include "LDGameMode.h"
#include "Engine/World.h"
#include "LDPlayerCharacter.h"
#include "LDHUD.h"
#include "LDSaveGame.h"
#include "LDSurvivalComponent.h"
#include "GameFramework/PlayerController.h"
#include "Kismet/GameplayStatics.h"
#include "LDQualitySettings.h"
#include "LDThermalMonitor.h"
#include "Systems/LDSaveSubsystem.h"
#include "Combat/LDDamageReceiverComponent.h"
#include "Systems/LDAcidRainComponent.h"
#include "Systems/LDColdSnapComponent.h" // 寒潮风强同步（SetWindIntensity）
#include "Systems/LDQuestComponent.h"
#include "Systems/LDWoundComponent.h"
#include "LDDayNightCycle.h"
#include "Audio/LDAudioManager.h"
#include "World/LDWeatherSystem.h"
#include "World/LDWeatherVisuals.h"
#include "World/LDBloodMoonManager.h"
#include "World/LDHordeMigrationManager.h" // 尸潮迁徙事件自动生成
#include "World/LDRadiationZone.h"
#include "World/LDFishTrap.h" // 捕鱼笼酸雨注入（v43）
#include "World/LDSaltPan.h" // 制盐盘雨天/昼夜注入（v43）
#include "World/LDCheesePress.h" // 奶酪压制架酸雨注入（v44，只注入酸雨）
#include "World/LDMill.h" // 石磨磨坊酸雨注入（v45，只注入酸雨）
#include "World/LDMotorcycle.h"
#include "LDSettings.h"
#include "LDInfectedAIController.h"
#include "EngineUtils.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "GameFramework/PlayerStart.h"
#include "Misc/CoreDelegates.h"
#include "TimerManager.h"
#include "HAL/PlatformTime.h"

ALDGameMode::ALDGameMode()
{
	DefaultPawnClass = ALDPlayerCharacter::StaticClass();
	HUDClass = ALDHUD::StaticClass();
}

void ALDGameMode::BeginPlay()
{
	Super::BeginPlay();

	// 开机选档：玩家手动档（GameUserSettings.ini 已持久化）优先且
	// 永不被覆盖；无手动记录按设备能力自动分档（Low 机型落流畅档、
	// Mid/High 落均衡档、极致永不自动选），无设备信号才用
	// DefaultGame.ini DefaultQualityTier（封顶均衡）兜底；
	// 热降级步数开机清零回基线。判定细节见 LDQualitySettings。
	ULDQualitySettings::ApplyStartupTier();

	// 手机生命周期：切后台自动存档、回前台静默（不弹锁帧/热提示）。
	// 桌面/编辑器同样绑定，委托不触发或触发存一次都无害。
	BackgroundDelegateHandle = FCoreDelegates::ApplicationWillEnterBackgroundDelegate
		.AddUObject(this, &ALDGameMode::OnApplicationWillEnterBackground);
	ForegroundDelegateHandle = FCoreDelegates::ApplicationHasEnteredForegroundDelegate
		.AddUObject(this, &ALDGameMode::OnApplicationHasEnteredForeground);

	// 热监控自动生成（关卡已手动放置则不重复）：读安卓热状态静默降级，
	// 不弹提示。没有它 ApplyThermalStepDown 永远不会被调用。
	bool bHasThermalMonitor = false;
	for (TActorIterator<ALDThermalMonitor> It(GetWorld()); It; ++It)
	{
		bHasThermalMonitor = true;
		break;
	}
	if (!bHasThermalMonitor)
	{
		// 显式三参重载：无参 SpawnActor<T>() 模板是否存在把握低，此写法为标准用法
		GetWorld()->SpawnActor<ALDThermalMonitor>(ALDThermalMonitor::StaticClass(), FVector::ZeroVector, FRotator::ZeroRotator);
	}

	// 天气视觉自动生成（关卡已手动放置则不重复）：须在关卡
	// 开始/晴天时生成，雾基线在首次找到雾时捕获，恶劣天气
	// 中途生成会污染基线（见 LDWeatherVisuals.h）。无 Niagara，
	// 雨丝/尘线 ISM + 雾参数过渡，均衡档预算封顶、热降级
	// 静默减量；材质/资产缺失只调雾、不崩。
	bool bHasWeatherVisuals = false;
	for (TActorIterator<ALDWeatherVisuals> It(GetWorld()); It; ++It)
	{
		bHasWeatherVisuals = true;
		break;
	}
	if (!bHasWeatherVisuals)
	{
		GetWorld()->SpawnActor<ALDWeatherVisuals>(ALDWeatherVisuals::StaticClass(), FVector::ZeroVector, FRotator::ZeroRotator);
	}

	// 血月管理器自动生成（关卡已手动放置则不重复，口径同天气
	// 视觉）：每 7 天血月夜判定/预警/结算广播的唯一来源，HUD
	// 订阅其委托转 Toast/刷怪加压/存活发奖，存档 v22 收集其
	// 防重复锚点。须在读档（LoadGameNow）之前生成——读档恢复
	// 血月锚点后调 EvaluateNow 同步边沿，管理器不在场会漏补
	// 发 Started。误摆两个时本处不再生成，HUD/存档只认查到的
	// 第一个（关卡摆放须保证至多一个，见 Docs/BloodMoon.md）。
	bool bHasBloodMoonManager = false;
	for (TActorIterator<ALDBloodMoonManager> It(GetWorld()); It; ++It)
	{
		bHasBloodMoonManager = true;
		break;
	}
	if (!bHasBloodMoonManager)
	{
		GetWorld()->SpawnActor<ALDBloodMoonManager>(ALDBloodMoonManager::StaticClass(), FVector::ZeroVector, FRotator::ZeroRotator);
	}

	// 尸潮迁徙管理器自动生成（关卡已手动放置则不重复，口径
	// 同血月管理器）：白天尸群穿图事件的调度器，无可见本体。
	// 生成后其 BeginPlay 自行绑主角委托（消息/电台/奖励），
	// 主角 BeginPlay 扫描为另一路补绑；误摆两个时运行时单例
	// 守卫只让先认领的调度，见 Docs/HordeMigration.md。
	bool bHasHordeMigrationManager = false;
	for (TActorIterator<ALDHordeMigrationManager> It(GetWorld()); It; ++It)
	{
		bHasHordeMigrationManager = true;
		break;
	}
	if (!bHasHordeMigrationManager)
	{
		GetWorld()->SpawnActor<ALDHordeMigrationManager>(ALDHordeMigrationManager::StaticClass(), FVector::ZeroVector, FRotator::ZeroRotator);
	}

	// 辐射掉血绑定：先绑全部在册区再读档（读档恢复辐射值后
	// 中/重度掉血立即有人落地）；流式后生成的区靠 1s 节拍补绑。
	BindRadiationZones();

	// 死亡闭环 + 读档尸体兜底：先绑再读档，防异步读档先完成
	BindPlayerDeath();
	if (ULDSaveSubsystem* SaveSub = ULDSaveSubsystem::Get(this))
	{
		SaveSub->OnLoadFinished.AddDynamic(this, &ALDGameMode::OnLoadFinishedForRespawn);
	}

	// 音频：预加载约定路径资产 + 启动环境氛围（昼夜/天气初始值同步），
	// 之后 1s 轮询跟随昼夜/天气变化。无资产时管理器静默不崩；
	// 读档恢复的时刻/天气若与初始值不同，轮询下一拍自动纠正。
	SyncAudioAmbient();
	GetWorld()->GetTimerManager().SetTimer(AudioSyncTimer, this,
		&ALDGameMode::SyncAudioAmbient, 1.f, /*bLoop=*/true);

	// 有存档则读档；无存档新开局。存档槽位与网页版/v58 隔离。
	LoadGameNow();
}

void ALDGameMode::EndPlay(const EEndPlayReason::Type EndPlayReason)
{
	// 解绑全部委托/计时器，防关卡卸载后野指针回调
	FCoreDelegates::ApplicationWillEnterBackgroundDelegate.Remove(BackgroundDelegateHandle);
	FCoreDelegates::ApplicationHasEnteredForegroundDelegate.Remove(ForegroundDelegateHandle);
	if (ULDSurvivalComponent* Survival = BoundSurvival.Get())
	{
		Survival->OnDeath.RemoveDynamic(this, &ALDGameMode::OnPlayerDeath);
	}
	BoundSurvival.Reset();
	if (ULDSaveSubsystem* SaveSub = ULDSaveSubsystem::Get(this))
	{
		SaveSub->OnLoadFinished.RemoveDynamic(this, &ALDGameMode::OnLoadFinishedForRespawn);
	}
	for (const TWeakObjectPtr<ALDRadiationZone>& WeakZone : BoundRadiationZones)
	{
		if (ALDRadiationZone* Zone = WeakZone.Get())
		{
			Zone->OnRadiationDamage.RemoveDynamic(
				this, &ALDGameMode::HandleRadiationDamage);
			Zone->OnGeigerTick.RemoveDynamic(
				this, &ALDGameMode::HandleGeigerTick);
		}
	}
	BoundRadiationZones.Reset();
	if (UWorld* World = GetWorld())
	{
		World->GetTimerManager().ClearTimer(RespawnTimer);
		World->GetTimerManager().ClearTimer(AudioSyncTimer);
	}
	// 不 StopAmbient：音频管理器是 GameInstance 子系统跨关卡存活，
	// 环境循环跨关卡不重启是其设计口径；进程结束由子系统 Deinitialize 收尾。
	Super::EndPlay(EndPlayReason);
}

void ALDGameMode::RestartPlayer(AController* NewPlayer)
{
	Super::RestartPlayer(NewPlayer);
	// Pawn 被替换（重生/换关卡）后新生存组件也要绑死亡
	BindPlayerDeath();
}

void ALDGameMode::OnApplicationWillEnterBackground()
{
	// 切后台立刻同步存：移动/生存衰减不走 MarkDirty，只靠标脏延迟存会丢；
	// 安卓进后台后进程随时被系统杀/挂起，异步写可能没落盘就被冻结，
	// 必须同步写完才返回。此前节流窗口内直接 return 会把最新进度
	// 丢在后台被杀的那一次——节流只记录时刻、不再拦截落盘
	// （进后台是用户级低频事件，同步写一份小存档的闪存开销可接受）。
	LastBackgroundSaveSeconds = FPlatformTime::Seconds();
	if (ULDSaveSubsystem* SaveSub = ULDSaveSubsystem::Get(this))
	{
		SaveSub->SaveAutoSync();
	}
	else
	{
		SaveGameNow(); // 子系统不可用时旧同步路径兜底
	}
}

void ALDGameMode::OnApplicationHasEnteredForeground()
{
	// 回前台静默：不弹锁帧/热降级/已恢复之类提示（用户定版默认关），
	// 也不重读档（进程没死状态还在；被杀重启走 BeginPlay 读档）。
}

void ALDGameMode::BindPlayerDeath()
{
	ALDPlayerCharacter* Player = Cast<ALDPlayerCharacter>(
		UGameplayStatics::GetPlayerCharacter(this, 0));
	if (!Player || !Player->Survival) return;
	if (BoundSurvival.Get() == Player->Survival) return; // 已绑，不重复
	if (ULDSurvivalComponent* Old = BoundSurvival.Get())
	{
		Old->OnDeath.RemoveDynamic(this, &ALDGameMode::OnPlayerDeath);
	}
	Player->Survival->OnDeath.AddDynamic(this, &ALDGameMode::OnPlayerDeath);
	BoundSurvival = Player->Survival;
}

void ALDGameMode::OnPlayerDeath()
{
	// 延迟重生留死亡表现时间；重复死亡广播不叠计时器
	if (RespawnTimer.IsValid()) return;
	GetWorld()->GetTimerManager().SetTimer(RespawnTimer, this,
		&ALDGameMode::RespawnPlayerAfterDeath,
		LDSettings::RespawnDelaySeconds, false);
}

void ALDGameMode::RespawnPlayerAfterDeath()
{
	RespawnTimer.Invalidate();
	// 延迟期间被救活（治疗/蓝图）则不重生
	ALDPlayerCharacter* Player = Cast<ALDPlayerCharacter>(
		UGameplayStatics::GetPlayerCharacter(this, 0));
	if (Player && Player->Survival && Player->Survival->IsAlive()) return;
	RespawnAtCamp(GetWorld()->GetFirstPlayerController());
}

void ALDGameMode::OnLoadFinishedForRespawn(FString SlotName, bool bSuccess)
{
	ALDPlayerCharacter* Player = Cast<ALDPlayerCharacter>(
		UGameplayStatics::GetPlayerCharacter(this, 0));
	if (!Player) return;
	if (bSuccess && Player->Survival && !Player->Survival->IsAlive())
	{
		// 存档是尸体（死亡瞬间切后台/被杀）：直接营地重生防软锁
		RespawnAtCamp(GetWorld()->GetFirstPlayerController());
	}
	// 数值/剧情已由存档子系统恢复完毕，此时才做任务判定：
	// 新开局（无存档 bSuccess=false）与读档后都要接上可用主线，
	// 否则任务恒 Available、采集/击杀事件推进不了任何目标；
	// 曙光一日未开启时按当前天数开启（已开启/已结算不重置，见
	// StartDawnDay 内部同日守卫，跨天推进仍待昼夜系统调用）。
	if (Player->Quest)
	{
		Player->Quest->AutoAcceptMainQuests();
		if (Player->Quest->GetDawnDay().Phase == ELDDawnDayPhase::NotStarted)
		{
			int32 Day = 1;
			if (ALDDayNightCycle* DayNight = Cast<ALDDayNightCycle>(
				UGameplayStatics::GetActorOfClass(this, ALDDayNightCycle::StaticClass())))
			{
				Day = FMath::Max(1, DayNight->DayCount);
			}
			Player->Quest->StartDawnDay(Day);
		}
		// 每日委托补刷：旧档（<v23 无刷新锚点）或曙光一日已开启
		// 未走 StartDawnDay 的存档，在此按当日补齐 3 条；锚点已是
		// 当日则 Ensure 内部守卫直接返回，不重刷不重播 Toast
		if (Player->Quest->GetDawnDay().DayCount >= 1)
		{
			Player->Quest->EnsureDailyCommissions(
				Player->Quest->GetDawnDay().DayCount);
		}
	}
}

bool ALDGameMode::SaveGameNow()
{
	// 优先异步存档子系统（不卡帧）；子系统不可用时走下方旧同步路径兜底
	if (ULDSaveSubsystem* SaveSub = ULDSaveSubsystem::Get(this))
	{
		SaveSub->SaveAutoAsync();
		return true;
	}
	ALDPlayerCharacter* Player = Cast<ALDPlayerCharacter>(UGameplayStatics::GetPlayerCharacter(this, 0));
	if (!Player) return false;
	ULDSaveGame* Save = Cast<ULDSaveGame>(UGameplayStatics::CreateSaveGameObject(ULDSaveGame::StaticClass()));
	if (!Save) return false;
	Save->CaptureFromPlayer(Player);
	return ULDSaveGame::SaveToSlot(Save);
}

bool ALDGameMode::LoadGameNow()
{
	if (ULDSaveSubsystem* SaveSub = ULDSaveSubsystem::Get(this))
	{
		SaveSub->LoadAutoAsync();
		return true;
	}
	ULDSaveGame* Save = ULDSaveGame::LoadFromSlot();
	if (!Save) return false;
	ALDPlayerCharacter* Player = Cast<ALDPlayerCharacter>(UGameplayStatics::GetPlayerCharacter(this, 0));
	if (!Player) return false;
	Save->ApplyToPlayer(Player);
	return true;
}

FVector ALDGameMode::ResolveCampRespawnLocation() const
{
	// 口径见头文件 CampRespawnLocation 注释：默认 (-1250,0,130) 与营地
	// PlayerStart 一致；显式设 ZeroVector 表示跟随关卡 PlayerStart。
	if (!CampRespawnLocation.IsNearlyZero())
	{
		return CampRespawnLocation;
	}
	// 兜底一：带 LD_PlayerStart tag 的 PlayerStart（生成脚本打的 tag）。
	// 只在重生这一刻遍历一次，不进 Tick，手机开销可忽略。
	for (TActorIterator<APlayerStart> It(GetWorld()); It; ++It)
	{
		if (It->ActorHasTag(FName(TEXT("LD_PlayerStart"))))
		{
			return It->GetActorLocation();
		}
	}
	// 兜底二：关卡没放带 tag 的 PlayerStart，退回原点（篝火）上方；
	// Z=130 与默认重生点同高（胶囊半高 96，不埋地、落地小坠）。
	return FVector(0.f, 0.f, 130.f);
}

void ALDGameMode::RespawnAtCamp(APlayerController* PC)
{
	if (!PC) return;
	ALDPlayerCharacter* Player = Cast<ALDPlayerCharacter>(PC->GetPawn());
	if (!Player) return;
	// 骑乘死亡兜底：正常路径主角死亡当刻已下车瞬切相机
	// （ALDPlayerCharacter::HandleSurvivalDeathForMotorcycle），
	// 这里再扫一遍防尸体存档读入/死亡委托漏绑时人还
	// Attach 在车上被传送拉扯、车被带回营地。瞬切相机：
	// 下一刻就传送回营地，混合会让相机从车位扫到营地。
	for (TActorIterator<ALDMotorcycle> It(GetWorld()); It; ++It)
	{
		if (*It && (*It)->GetRider() == Player)
		{
			(*It)->TryDismount(Player, /*bInstantCamera=*/true);
		}
	}
	// 传送回营地并清速度，防带着坠落/冲刺速度落地
	Player->SetActorLocation(ResolveCampRespawnLocation(), false, nullptr,
		ETeleportType::TeleportPhysics);
	if (UCharacterMovementComponent* Move = Player->GetCharacterMovement())
	{
		Move->StopMovementImmediately();
	}
	// 生存数值全满 + 清死亡标记（RestoreFull 内含），下次死亡能再触发；
	// 受击组件 bDead 同步复位，否则重生后 IsAlive 恒假、战斗伤害
	// 永远结算不了（变无敌且营地人口误判死亡）
	if (Player->Survival) Player->Survival->RestoreFull();
	if (Player->Infection) Player->Infection->ResetForRespawn(); // 重生清感染，不带病复活
	if (Player->Wound) Player->Wound->ResetForRespawn(); // 重生清伤势，不带伤复活（出血/骨折全清）
	// 重生清辐射（静态口：无区在册也清共享值；防护贡献一并清，
	// 随后装备组件重报仍穿着的防辐射服防护）
	ALDRadiationZone::ResetSharedForRespawn();
	if (Player->Equipment) Player->Equipment->RefreshRadiationProtection();
	if (Player->DamageReceiver) Player->DamageReceiver->ResetForPool();
	// 清感染者仇恨：停追击回巡逻，玩家已传送走，下一 tick 按距离重新判定；
	// 营地附近的感染者若仍在感知内会正常再索敌，不做无敌保护
	for (TActorIterator<ALDInfectedAIController> It(GetWorld()); It; ++It)
	{
		It->StopMovement();
		It->State = ELDInfectedState::Patrol;
	}
	// 重生状态立刻落盘：防重生后切后台被杀、重启又读回尸体存档
	SaveGameNow();
}

void ALDGameMode::BindRadiationZones()
{
	// 清理失效条目后扫描补绑（流式加载后生成的区在此补上；
	// 已绑区 AddUnique 去重，不重复扣血）。
	BoundRadiationZones.RemoveAll(
		[](const TWeakObjectPtr<ALDRadiationZone>& WeakZone)
		{
			return !WeakZone.IsValid();
		});
	for (TActorIterator<ALDRadiationZone> It(GetWorld()); It; ++It)
	{
		ALDRadiationZone* Zone = *It;
		if (!Zone) continue;
		bool bAlreadyBound = false;
		for (const TWeakObjectPtr<ALDRadiationZone>& WeakZone : BoundRadiationZones)
		{
			if (WeakZone.Get() == Zone) { bAlreadyBound = true; break; }
		}
		if (bAlreadyBound) continue;
		Zone->OnRadiationDamage.AddUniqueDynamic(
			this, &ALDGameMode::HandleRadiationDamage);
		Zone->OnGeigerTick.AddUniqueDynamic(
			this, &ALDGameMode::HandleGeigerTick);
		BoundRadiationZones.Add(Zone);
	}
}

void ALDGameMode::HandleRadiationDamage(AActor* Player,
	float DamageAmount, ELDDamageSource SuggestedSource)
{
	// 只认主角本人（辐射区本身也只认主角，此处再兜一层）；
	// 非冲击扣血：不播受伤音、不震屏（同感染 DoT 口径）。
	ALDPlayerCharacter* PlayerCharacter = Cast<ALDPlayerCharacter>(Player);
	if (!PlayerCharacter || !PlayerCharacter->Survival) return;
	PlayerCharacter->Survival->ApplyDamageFromSource(DamageAmount,
		/*bAudibleHurt=*/false, SuggestedSource, TEXT("辐射污染"));
}

void ALDGameMode::HandleGeigerTick(int32 IntensityLevel,
	float /*ClickIntervalSeconds*/)
{
	// 无资产/切后台/同拍重复广播均由管理器静默处理（见头文件）。
	if (ULDAudioManager* Audio = ULDAudioManager::Get(this))
	{
		Audio->PlayGeigerClick(IntensityLevel);
	}
}

void ALDGameMode::SyncFacilityEnvironment()
{
	// 昼夜/天气 Actor 懒查找并缓存弱引用（与音频同步共
	// 用 CachedDayNight/CachedWeather）：关卡没摆则对应
	// 维度按白天/晴天注入，后摆入下一拍自动接上。
	if (!CachedDayNight.IsValid())
	{
		CachedDayNight = Cast<ALDDayNightCycle>(
			UGameplayStatics::GetActorOfClass(this, ALDDayNightCycle::StaticClass()));
	}
	if (!CachedWeather.IsValid())
	{
		CachedWeather = Cast<ALDWeatherSystem>(
			UGameplayStatics::GetActorOfClass(this, ALDWeatherSystem::StaticClass()));
	}
	const bool bNight = CachedDayNight.IsValid() && CachedDayNight->IsNight();
	const bool bRaining = CachedWeather.IsValid()
		&& CachedWeather->CurrentWeather == ELDWeather::Rain;
	// 酸雨状态读主角组件（同音频酸雨层口径）；主角/组
	// 件缺失时酸雨未知，跳过酸雨相关注入不误关，昼夜
	// 倍率照常注入。
	bool bAcidKnown = false;
	bool bAcidRaining = false;
	if (ALDPlayerCharacter* Player = Cast<ALDPlayerCharacter>(
		UGameplayStatics::GetPlayerPawn(this, 0)))
	{
		if (ULDAcidRainComponent* AcidRain = Player->AcidRain)
		{
			bAcidKnown = true;
			bAcidRaining = AcidRain->IsAcidRaining();
		}
	}
	// 捕鱼笼：酸雨期间到轮渔获作废（饵效照常消耗，本
	// 类只注入开关，判定在捕鱼笼侧）
	if (bAcidKnown)
	{
		for (TActorIterator<ALDFishTrap> It(GetWorld()); It; ++It)
		{
			ALDFishTrap* Trap = *It;
			if (Trap && !Trap->IsActorBeingDestroyed()
				&& Trap->IsAcidRainActive() != bAcidRaining)
			{
				Trap->SetAcidRainActive(bAcidRaining);
			}
		}
	}
	// 制盐盘：普通雨或酸雨任一成立暂停晒制（进度保留
	// 不吞水）；昼夜倍率白天 1.0/夜 0.5
	const float DayNightRate = bNight ? 0.5f : 1.0f;
	for (TActorIterator<ALDSaltPan> It(GetWorld()); It; ++It)
	{
		ALDSaltPan* Pan = *It;
		if (!Pan || Pan->IsActorBeingDestroyed()) continue;
		if (bAcidKnown)
		{
			const bool bRainPaused = bRaining || bAcidRaining;
			if (Pan->IsRainPaused() != bRainPaused)
			{
				Pan->SetRainPaused(bRainPaused);
			}
		}
		if (!FMath::IsNearlyEqual(Pan->GetDayNightRateMultiplier(), DayNightRate))
		{
			Pan->SetDayNightRateMultiplier(DayNightRate);
		}
	}
	// 奶酪压制架：只注入酸雨暂停（自带棚顶、普通雨棚下
	// 照常压，绝不把普通雨注入 true，与制盐盘区分）；本
	// 类另自查主角酸雨组件，两路取或，注入是冗余保险。
	// 比较注入开关本身（bAcidRainPaused）不比合并态，防
	// 自查态与注入态互相翻转抖动。玻璃工坊自查天气系统
	// +主角酸雨组件（普通雨半速/酸雨暂停），不注入。
	if (bAcidKnown)
	{
		for (TActorIterator<ALDCheesePress> It(GetWorld()); It; ++It)
		{
			ALDCheesePress* Press = *It;
			if (Press && !Press->IsActorBeingDestroyed()
				&& Press->bAcidRainPaused != bAcidRaining)
			{
				Press->SetAcidRainPaused(bAcidRaining);
			}
		}
	}
	// 石磨磨坊：只注入酸雨暂停（自带棚顶、普通雨棚下照
	// 常磨，绝不把普通雨注入 true，同奶酪压制架口径）；本
	// 类另自查主角酸雨组件，两路取或，注入是冗余保险。比
	// 较注入开关本身（bAcidRainPaused）不比合并态。榨油坊
	// 无注入开关、自查主角酸雨组件（普通雨不减速/酸雨暂
	// 停），不注入，同玻璃工坊口径。
	if (bAcidKnown)
	{
		for (TActorIterator<ALDMill> It(GetWorld()); It; ++It)
		{
			ALDMill* Mill = *It;
			if (Mill && !Mill->IsActorBeingDestroyed()
				&& Mill->bAcidRainPaused != bAcidRaining)
			{
				Mill->SetAcidRainPaused(bAcidRaining);
			}
		}
	}
}

void ALDGameMode::SyncAudioAmbient()
{
	// 顺带补绑流式加载后生成的辐射区（1s 节拍、实例个位数，
	// 不新增定时器/Tick；已绑去重见 BindRadiationZones）。
	BindRadiationZones();
	// 设施环境注入同节拍（音频子系统不可用时也要注入，
	// 故在下方 Audio 空判之前）
	SyncFacilityEnvironment();
	ULDAudioManager* Audio = ULDAudioManager::Get(this);
	if (!Audio)
	{
		return; // 子系统不可用（极早期/关卡卸载中）：下一拍重试，静默
	}

	// 昼夜/天气 Actor 懒查找并缓存弱引用：关卡里没摆则对应维度不驱动
	// （环境保持默认白天/晴），后摆入/重生后下一拍自动接上。
	if (!CachedDayNight.IsValid())
	{
		CachedDayNight = Cast<ALDDayNightCycle>(
			UGameplayStatics::GetActorOfClass(this, ALDDayNightCycle::StaticClass()));
	}
	if (!CachedWeather.IsValid())
	{
		CachedWeather = Cast<ALDWeatherSystem>(
			UGameplayStatics::GetActorOfClass(this, ALDWeatherSystem::StaticClass()));
	}

	const bool bNight = CachedDayNight.IsValid() && CachedDayNight->IsNight();
	if (!bAudioAmbientStarted)
	{
		// 首次：异步预加载整个约定目录（首声不延迟）+ 按当前昼夜启动
		// 风声循环；天气层在下方变化检测里一并同步（LastAudioWeather=-1）。
		Audio->PreloadCatalogAsync();
		Audio->StartAmbient(bNight);
		bAudioAmbientStarted = true;
		bAudioNightInit = CachedDayNight.IsValid();
		bLastAudioNight = bNight;
	}
	else if (CachedDayNight.IsValid() && (!bAudioNightInit || bNight != bLastAudioNight))
	{
		// 入夜/天亮（或昼夜 Actor 后到首次同步）：风声交叉淡变，不停播
		Audio->SetAmbientNight(bNight);
		bAudioNightInit = true;
		bLastAudioNight = bNight;
	}

	if (ALDWeatherSystem* Weather = CachedWeather.Get())
	{
		const int32 WeatherValue = static_cast<int32>(Weather->CurrentWeather);
		if (WeatherValue != LastAudioWeather)
		{
			// ELDWeather -> ELDAudioWeather 一一对应映射（两枚举同序，
			// 仍显式 switch 防将来改序静默错位）；雾无专属声层。
			ELDAudioWeather AudioWeather = ELDAudioWeather::Clear;
			switch (Weather->CurrentWeather)
			{
			case ELDWeather::Rain:      AudioWeather = ELDAudioWeather::Rain; break;
			case ELDWeather::Fog:       AudioWeather = ELDAudioWeather::Fog; break;
			case ELDWeather::DustStorm: AudioWeather = ELDAudioWeather::DustStorm; break;
			case ELDWeather::Clear:
			default:                    AudioWeather = ELDAudioWeather::Clear; break;
			}
			Audio->SetWeatherAmbient(AudioWeather);
			LastAudioWeather = WeatherValue;
		}
	}

	// 酸雨音效层（2027-01-01 酸雨视觉/音效批）：同 1s 节拍读主角
	// 酸雨组件状态，变化才调 SetAcidRainAmbient（淡入淡出/顶替
	// 天气层在管理器内）。主角未生成/组件缺失时跳过不误关，
	// 下一拍再同步；酸雨视觉由 LDWeatherVisuals 自查同一组件。
	if (ALDPlayerCharacter* Player = Cast<ALDPlayerCharacter>(
		UGameplayStatics::GetPlayerPawn(this, 0)))
	{
		if (ULDAcidRainComponent* AcidRain = Player->AcidRain)
		{
			const bool bAcidRaining = AcidRain->IsAcidRaining();
			if (bAcidRaining != bLastAcidRainAudio)
			{
				Audio->SetAcidRainAmbient(bAcidRaining);
				bLastAcidRainAudio = bAcidRaining;
			}
		}
		// 寒潮风声（2027-01-01 集成批，Docs/ColdSnap.md
		// 接线点 6）：复用既有风声槽 WindDayLoop/
		// WindNightLoop，不新增音效槽。仲裁口径写死：
		// SetWindIntensity 全工程只有本节拍一个写入方（沙尘
		// 暴走天气层 SetWeatherAmbient、酸雨走酸雨层，都不
		// 调风强），故寒潮进行中拉满 1.0、结束恢复管理器
		// 默认 0.7，不与既有风声打架；将来若有系统也要调
		// 风强，须先在本节拍合并仲裁、不得各写各的。预告
		// 期不拉风（风起与寒潮正式开始同步）；主角/组件
		// 缺失时跳过不误恢复，下一拍再同步（同酸雨口径）。
		if (ULDColdSnapComponent* ColdSnap = Player->ColdSnap)
		{
			const bool bColdSnapActive = ColdSnap->IsColdSnapActive();
			if (bColdSnapActive != bLastColdSnapWindAudio)
			{
				Audio->SetWindIntensity(bColdSnapActive ? 1.0f : 0.7f);
				bLastColdSnapWindAudio = bColdSnapActive;
			}
		}
	}
}

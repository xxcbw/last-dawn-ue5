#include "LDDayNightCycle.h"
#include "Engine/DirectionalLight.h"
#include "Engine/SkyLight.h"
#include "Components/DirectionalLightComponent.h"
#include "Components/SkyLightComponent.h"
#include "GameFramework/Character.h"
#include "Kismet/GameplayStatics.h"
#include "LDGatherable.h"
#include "LDInfectedAIController.h"
#include "LDSurvivalComponent.h"
#include "Combat/LDNightRaidManager.h"
#include "Systems/LDQuestComponent.h"
#include "Systems/LDAchievementComponent.h"
#include "Systems/LDStoryComponent.h"
#include "World/LDLootRefreshPoint.h" // 黎明批量推进搜刮刷新
#include "Systems/LDSeasonComponent.h" // 四季太阳光色温（白天写光色）

ALDDayNightCycle::ALDDayNightCycle()
{
	PrimaryActorTick.bCanEverTick = true;
	PrimaryActorTick.TickInterval = 0.5f; // 昼夜变化慢，降频省电
}

bool ALDDayNightCycle::SyncNightRaid(bool bNightNow)
{
	if (!bAutoNightRaid) return false;
	if (ALDNightRaidManager* Raid = Cast<ALDNightRaidManager>(
		UGameplayStatics::GetActorOfClass(this, ALDNightRaidManager::StaticClass())))
	{
		// StartRaid/EndRaid 自身幂等（已在袭/未在袭直接返回），
		// 故边沿与外部跳变落点共用同一同步入口不会重复开袭/退潮。
		// 夜袭已在进行（别处先开）时 StartRaid 无操作，但这一夜
		// 确有夜袭，仍返回 true 供存活结算武装
		if (bNightNow) Raid->StartRaid(DayCount);
		else Raid->EndRaid();
		return true;
	}
	return false; // 关卡没放夜袭管理器：这一夜没有夜袭，不武装结算
}

void ALDDayNightCycle::ArmNightRaidSurvival()
{
	bRaidNightArmed = true;
	bPlayerDiedThisRaidNight = false;
	// 绑定当前玩家死亡事件：当夜死过即使黎明前已营地重生也不算
	// survived（见头文件）。入夜时找不到玩家/生存组件则不绑，
	// 黎明结算时还有 IsAlive 复查兜底（仍死亡不报）；中途生成
	// 又死亡又重生的极端情况可能漏记，宁可少报不误报的反面，
	// 概率极低且不值得为此加 Tick 轮询找 Pawn
	if (ACharacter* Player = UGameplayStatics::GetPlayerCharacter(this, 0))
	{
		if (ULDSurvivalComponent* Survival =
			Player->FindComponentByClass<ULDSurvivalComponent>())
		{
			Survival->OnDeath.AddUniqueDynamic(
				this, &ALDDayNightCycle::HandlePlayerDeathDuringRaidNight);
		}
	}
}

void ALDDayNightCycle::HandlePlayerDeathDuringRaidNight()
{
	// 只记武装中的夜晚：白天死亡（绑定跨夜保留）不污染下一夜，
	// 下一夜武装时也会重置该标记，双保险
	if (bRaidNightArmed) bPlayerDiedThisRaidNight = true;
}

void ALDDayNightCycle::SettleNightRaidSurvival()
{
	if (!bRaidNightArmed) return; // 没经历夜袭的夜晚不结算
	// 先消费武装状态再判定：无论下面报不报，这一夜只结算这一次
	// （NotifyNightRaidSurvived 内部无幂等，重复调用计数器会多加）
	bRaidNightArmed = false;
	const bool bDied = bPlayerDiedThisRaidNight;
	bPlayerDiedThisRaidNight = false;
	if (DayCount <= LastRaidSurvivedSettledDay) return; // 同日防重
	LastRaidSurvivedSettledDay = DayCount;
	if (bDied) return; // 当夜死过：重生不算熬过夜袭，不上报
	ACharacter* Player = UGameplayStatics::GetPlayerCharacter(this, 0);
	ULDQuestComponent* Quest = Player
		? Player->FindComponentByClass<ULDQuestComponent>() : nullptr;
	ULDAchievementComponent* Achievement = Player
		? Player->FindComponentByClass<ULDAchievementComponent>() : nullptr;
	if (!Quest && !Achievement) return; // 玩家/任务/成就组件缺席：静默跳过，不挂起补报
	if (ULDSurvivalComponent* Survival =
		Player->FindComponentByClass<ULDSurvivalComponent>())
	{
		// 黎明此刻仍死亡（死亡重生延迟中、OnDeath 未绑上等）不报；
		// 无生存组件的特殊 Pawn 不因此拦上报（任务组件在即可记账）
		if (!Survival->IsAlive()) return;
	}
	if (Quest) Quest->NotifyNightRaidSurvived();
	// 成就「熬过夜袭」与任务夜袭存活同结算点并列（一夜只报
	// 一次、当夜死过不报的守卫在上方共用，不重复做幂等）
	if (Achievement) Achievement->NotifyNightSurvived();
}

void ALDDayNightCycle::RespawnGatherablesAtDawn()
{
	// 一天一次全图扫描（成本口径见头文件）；节点自身守卫未采空
	// 不动、清冷却计时器防双重，这里只负责黎明边沿统一触发
	TArray<AActor*> Gatherables;
	UGameplayStatics::GetAllActorsOfClass(
		this, ALDGatherable::StaticClass(), Gatherables);
	for (AActor* Actor : Gatherables)
	{
		if (ALDGatherable* Node = Cast<ALDGatherable>(Actor))
		{
			Node->ForceRespawnAtDawn();
		}
	}
}

void ALDDayNightCycle::AdvanceLootRefreshAtDawn()
{
	ALDLootRefreshPoint::AdvanceAllToDay(DayCount);
}

void ALDDayNightCycle::HandleDawnDayAdvance(int32 TargetDay)
{
	if (!bAutoDawnDay || TargetDay < 1)
	{
		PendingDawnDay = 0;
		return;
	}
	ACharacter* Player = UGameplayStatics::GetPlayerCharacter(this, 0);
	ULDQuestComponent* Quest = Player
		? Player->FindComponentByClass<ULDQuestComponent>() : nullptr;
	ULDStoryComponent* Story = Player
		? Player->FindComponentByClass<ULDStoryComponent>() : nullptr;

	if (Quest && Quest->GetDawnDay().DayCount >= TargetDay)
	{
		// 当日闭环已开启或已结算（正常跨天后重复边沿、读档落白天、
		// 或无 dawn_day 的旧存档）：绝不重启，只把剧情锚点对齐到
		// TargetDay（TryAdvanceDawnDay 只升不降，已对齐则无事发生）
		if (Story) Story->TryAdvanceDawnDay(TargetDay);
		PendingDawnDay = 0;
		return;
	}
	// 先推剧情计数器 dawn_day（只升不降、随 Counters 落盘）：它已
	// >= TargetDay 而任务闭环还停在更早一天时（组件缺席期间错过
	// 黎明等不一致状态），不拿它拦任务开启——下方照样补开当日，
	// 锚点与闭环最终对齐到同一天
	if (Story) Story->TryAdvanceDawnDay(TargetDay);
	if (!Quest)
	{
		// Pawn/任务组件尚不存在：挂起重试（见 Tick），不丢这一天；
		// 期间再跨黎明只更新到最新天，不逐天补推
		PendingDawnDay = FMath::Max(PendingDawnDay, TargetDay);
		return;
	}
	PendingDawnDay = 0;
	Quest->StartDawnDay(TargetDay); // 内部另有同日守卫，双保险
}

void ALDDayNightCycle::ApplySeasonSunTint()
{
	if (!Sun)
	{
		return; // 关卡未指定 Sun：不猜灯，行为与接线前一致
	}
	if (!CachedSeason.IsValid())
	{
		if (ACharacter* Player = UGameplayStatics::GetPlayerCharacter(this, 0))
		{
			CachedSeason =
				Player->FindComponentByClass<ULDSeasonComponent>();
		}
	}
	ULDSeasonComponent* Season = CachedSeason.Get();
	if (!Season)
	{
		return; // 无四季组件不写光色（下一拍重试发现）
	}
	// 白天光色 = 白色向季节倾向色混混合比（换季过渡已在
	// 组件内插值，本类 0.5s Tick 跟随；Docs/SeasonSystem.md
	// 接线点 4）。血月黎明恢复用同一公式（LDBloodMoonManager）。
	const FLinearColor Target = FMath::Lerp(FLinearColor::White,
		Season->GetSeasonSunTintColor(),
		FMath::Clamp(Season->GetSeasonSunTintBlend01(), 0.f, 1.f));
	const float Delta = FMath::Max3(
		FMath::Abs(Target.R - LastAppliedSunTint.R),
		FMath::Abs(Target.G - LastAppliedSunTint.G),
		FMath::Abs(Target.B - LastAppliedSunTint.B));
	if (bSunTintApplied && Delta < 0.002f)
	{
		return; // 没变不重写，不脏渲染状态
	}
	if (UDirectionalLightComponent* Comp =
		Cast<UDirectionalLightComponent>(Sun->GetLightComponent()))
	{
		Comp->SetLightColor(Target);
		LastAppliedSunTint = Target;
		bSunTintApplied = true;
	}
}

float ALDDayNightCycle::SkipToDawn()
{
	if (!IsNight()) return 0.f; // 白天不跳时（床铺侧已先提示）
	float HoursSkipped = 0.f;
	if (TimeOfDay >= DuskHour)
	{
		// 傍晚入睡：跨午夜，DayCount 递增到醒来那天（与自然
		// 推进 while 跨天口径一致，只跨一夜不连推）
		HoursSkipped = (24.f - TimeOfDay) + DawnHour;
		++DayCount;
	}
	else
	{
		HoursSkipped = DawnHour - TimeOfDay; // 午夜后入睡：当日黎明
	}
	TimeOfDay = DawnHour;
	// 与 Tick 自然黎明边沿完全同序结算：退夜袭 -> 曙光一日 ->
	// 夜袭存活（排 StartDawnDay 之后理由见 Tick）-> 采集再生。
	// 睡眠时夜袭进行中已被床铺拦下，武装状态通常未置位；
	// 若夜袭提前结束但武装仍在，睡到黎明同样算熬过这一夜。
	SyncNightRaid(false);
	HandleDawnDayAdvance(DayCount);
	SettleNightRaidSurvival();
	RespawnGatherablesAtDawn();
	AdvanceLootRefreshAtDawn();
	// 同步边沿/跳变锚点：已是白天，下一 Tick 不重走黎明边沿，
	// 也不把本次跳时误判为外部跳变（见头文件）
	bWasNight = false;
	bNightStateInit = true;
	LastObservedTimeOfDay = TimeOfDay;
	LastObservedDayCount = DayCount;
	bTimeObservedInit = true;
	return HoursSkipped;
}

void ALDDayNightCycle::Tick(float DeltaSeconds)
{
	Super::Tick(DeltaSeconds);

	// 外部跳变识别：存档恢复/调试是直接改写 DayCount/TimeOfDay 字段
	// （见 LDSaveSubsystem::ApplyPlayerAndWorldState），不经本 Tick
	// 推进；与上一 Tick 留下的值对不上即跳变。O(1) 比较，复用既有
	// 0.5s Tick 节奏，不新增轮询
	const bool bExternalJump = bTimeObservedInit
		&& (DayCount != LastObservedDayCount
			|| !FMath::IsNearlyEqual(TimeOfDay, LastObservedTimeOfDay, 0.001f));

	TimeOfDay += DeltaSeconds * 24.f / FMath::Max(DayLengthSeconds, 1.f);
	// 一帧跨多天（长卡顿/极短 DayLength 调试）也只落到最终天数：
	// 下方边沿/跳变处理只按最终 DayCount 推一次，不连推中间天
	while (TimeOfDay >= 24.f) { TimeOfDay -= 24.f; ++DayCount; }
	if (TimeOfDay < 0.f) TimeOfDay = 0.f; // 调试写负时刻兜底，不倒推天数

	// 太阳高度角：6 点日出、18 点日落
	const float SunAngle = (TimeOfDay - 6.f) / 12.f * 180.f;
	if (Sun)
	{
		Sun->SetActorRotation(FRotator(-FMath::Clamp(SunAngle, -10.f, 80.f), -40.f, 0.f));
		const float DayFactor = FMath::Clamp(FMath::Sin(FMath::DegreesToRadians(SunAngle)), 0.f, 1.f);
		if (UDirectionalLightComponent* Comp = Cast<UDirectionalLightComponent>(Sun->GetLightComponent()))
		{
			Comp->SetIntensity(3.f * DayFactor + 0.05f);
		}
	}
	if (Sky && Sky->GetLightComponent())
	{
		Sky->GetLightComponent()->SetIntensity(IsNight() ? 0.15f : 0.8f);
	}
	// 四季太阳光色温：只在白天写（夜里光色归血月管理器，
	// 黎明恢复季节色与本处同公式，见类注释）
	if (!IsNight())
	{
		ApplySeasonSunTint();
	}

	// 入夜/天亮边沿与外部跳变落点（只在翻转/跳变那一 Tick 找管理器
	// 与玩家组件，不逐帧查；挂起的跨天重试除外，见下）
	const bool bNightNow = IsNight();
	if (!bNightStateInit)
	{
		// 首帧只记状态不同步：开局当日闭环由 GameMode 读档完成回调
		// 开启，异步读档未完成前在此开天会标脏存档、与恢复竞态；
		// 读档改写字段后走下方跳变分支按落点同步
		bWasNight = bNightNow;
		bNightStateInit = true;
	}
	else if (bExternalJump)
	{
		// 读档/调试跳变：不按「跨过黎明」连推，只按落点同步一次——
		// 落夜里开夜袭、不开曙光日（等真正黎明边沿再开新一天）；
		// 落白天退潮并尝试开落点当日（守卫挡住已开启/已结算的
		// 当日，读档恢复到白天不误推；跳过黎明的调试快进则补开
		// 落点这一天，中间跳过的天不逐天补）
		bWasNight = bNightNow;
		PendingDawnDay = 0; // 跳变前的挂起作废，以落点为准
		// 跳变不结算也不武装夜袭存活：落夜里同步开的夜袭没经历
		// 入夜、落白天跳过了黎明，都不算熬过一夜（读档落夜里
		// 玩到天亮也不报，口径见头文件）；采集节点黎明再生同样
		// 不在此触发，防调试跳时/反复读档刷资源
		bRaidNightArmed = false;
		bPlayerDiedThisRaidNight = false;
		SyncNightRaid(bNightNow);
		if (!bNightNow) HandleDawnDayAdvance(DayCount);
	}
	else if (bNightNow != bWasNight)
	{
		bWasNight = bNightNow;
		const bool bRaidEnabled = SyncNightRaid(bNightNow);
		if (bNightNow)
		{
			// 自然入夜且夜袭确实开启才武装黎明存活结算；自动
			// 夜袭关/关卡无管理器时这一夜无夜袭，黎明不误报
			if (bRaidEnabled) ArmNightRaidSurvival();
		}
		else
		{
			// 黎明跨天点：夜->昼边沿（DawnHour）。此时 DayCount 已在
			// 午夜递增到新的一天，一天只进这里一次（边沿本身去重，
			// HandleDawnDayAdvance 内另有任务/剧情双守卫）
			HandleDawnDayAdvance(DayCount);
			// 夜袭存活结算排在 StartDawnDay 之后：StartDawnDay 会
			// 重置 DawnDay 结构体，先报会把 bNightRaidSurvived 当场
			// 抹掉；后报则标记落在新一天的 DawnDay 上、白天可读
			// （「昨夜活下来了」），剧情计数器两种顺序都只加一次。
			// 与 bAutoDawnDay 无关：关掉曙光一日自动开启不影响
			// 夜袭存活记账
			SettleNightRaidSurvival();
			// 采集节点黎明再生与 StartDawnDay 同边沿（同样不受
			// bAutoDawnDay 影响，属世界模拟而非任务开关）
			RespawnGatherablesAtDawn();
	AdvanceLootRefreshAtDawn();
		}
	}

	// 挂起的跨天（黎明时任务组件缺席）以既有 Tick 节奏重试；
	// 目标取最新天数 coalesce，不补推中间天。无挂起时零开销
	if (PendingDawnDay > 0)
	{
		HandleDawnDayAdvance(FMath::Max(PendingDawnDay, DayCount));
	}

	LastObservedTimeOfDay = TimeOfDay;
	LastObservedDayCount = DayCount;
	bTimeObservedInit = true;

	// 夜晚感染者感知增强
	TArray<AActor*> Controllers;
	UGameplayStatics::GetAllActorsOfClass(this, ALDInfectedAIController::StaticClass(), Controllers);
	for (AActor* Actor : Controllers)
	{
		if (ALDInfectedAIController* AI = Cast<ALDInfectedAIController>(Actor))
		{
			AI->bIsNight = IsNight();
		}
	}
}

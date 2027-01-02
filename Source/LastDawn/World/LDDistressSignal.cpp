#include "World/LDDistressSignal.h"
#include "Components/BoxComponent.h"
#include "Components/SceneComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/StaticMesh.h"
#include "Engine/World.h"
#include "EngineUtils.h" // TActorIterator（选区/解析昼夜血月）
#include "GameFramework/Pawn.h"
#include "Kismet/GameplayStatics.h"
#include "LDDayNightCycle.h"
#include "LDSurvivalComponent.h" // 围困怪存活判定 IsAlive
#include "Materials/MaterialInstanceDynamic.h"
#include "Systems/LDCampPopulationComponent.h" // 居民注册（人口+1）
#include "Systems/LDStoryComponent.h" // distress_last_day 防刷计数器
#include "TimerManager.h"
#include "World/LDBloodMoonManager.h"
#include "World/LDHordeMigrationManager.h" // 尸潮日反向互斥守卫
#include "World/LDZoneStronghold.h"
#include "World/LDRadioTower.h" // 信号塔完好时求救奖励 +50%（v50）

DEFINE_LOG_CATEGORY_STATIC(LogLDDistressSignal, Log, All);

namespace
{
// 拼装件下标（构造期按此挂组，EnsureVisuals/EventStep 按此
// 定形/脉动）：0~5 幸存者组，6~7 标记组
constexpr int32 PartTorso = 0;
constexpr int32 PartHead = 1;
constexpr int32 PartArmRaised = 2; // 上举求救臂（脉动摆动）
constexpr int32 PartArmDown = 3;
constexpr int32 PartLegLeft = 4;
constexpr int32 PartLegRight = 5;
constexpr int32 PartMarkerFirst = 6; // 6~7 地面标记环
constexpr int32 PartTotal = 8;

// 事件拍间隔：掉血/清围判定/挥手脉动 1s 一拍足够（手机
// 架构口径；限时超时走独立定时器，不靠本拍精度）
constexpr float EventStepSeconds = 1.f;
// 防读档刷计数器键（随 FLDStorySaveData.Counters 落盘，
// 不升存档版本；与 npc_dead_<Id> 同套路）
const FName DistressLastDayCounter(TEXT("distress_last_day"));
// 累计救援计数器（统计/成就事件源的持久化载体；居民
// 本体另随 v32 WorldData.CampResidents 落盘，见
// Docs/CampResidents.md）
const FName DistressRescuedTotalCounter(TEXT("distress_rescued_total"));

// 占位拼装色（灰黄低饱和末世色；幸存者是正常人类——暖色
// 夹克+肤色，与感染者明显区分，不做僵尸样；信号橙是唯一
// 高饱和色、专供远距离辨识。FColor 为 sRGB，构造
// FLinearColor 时转线性，与空投占位色同口径）
FLinearColor JacketColor() { return FLinearColor(FColor(150, 96, 56)); }   // 暖赭夹克
FLinearColor SkinColor() { return FLinearColor(FColor(196, 152, 120)); }   // 肤色
FLinearColor PantsColor() { return FLinearColor(FColor(74, 70, 66)); }     // 深灰裤腿
FLinearColor SignalColor() { return FLinearColor(FColor(196, 96, 40)); }   // 信号橙标记
FLinearColor SignalInnerColor() { return FLinearColor(FColor(190, 150, 70)); } // 标记内圈土黄

// 同世界单例守卫：已认领调度权的实例（弱指针，销毁自动
// 失效）。误摆第二个时它认领失败停用，保证同一时间至多
// 一个事件；主实例被删后副实例不会自动接管（同空投口径）
TWeakObjectPtr<ALDDistressSignal> GPrimaryDistress;
} // namespace

ALDDistressSignal::ALDDistressSignal()
{
	PrimaryActorTick.bCanEverTick = false; // 手机架构：定时器驱动，不开 Tick

	Root = CreateDefaultSubobject<USceneComponent>(TEXT("Root"));
	RootComponent = Root;
	SurvivorGroup = CreateDefaultSubobject<USceneComponent>(TEXT("SurvivorGroup"));
	SurvivorGroup->SetupAttachment(Root);
	MarkerGroup = CreateDefaultSubobject<USceneComponent>(TEXT("MarkerGroup"));
	MarkerGroup->SetupAttachment(Root);

	// 拼装件池：8 件（幸存者 6 + 标记 2），BeginPlay 定形
	// 染色。无碰撞不投阴影，交互靠 HitBox
	for (int32 i = 0; i < PartTotal; ++i)
	{
		UStaticMeshComponent* Part = CreateDefaultSubobject<UStaticMeshComponent>(
			*FString::Printf(TEXT("Part%d"), i));
		Part->SetupAttachment(i >= PartMarkerFirst ? MarkerGroup : SurvivorGroup);
		Part->SetCollisionEnabled(ECollisionEnabled::NoCollision);
		Part->SetCastShadow(false); // 默认均衡档阴影预算留给建筑/角色
		Part->SetMobility(EComponentMobility::Movable); // 上举臂脉动需 Movable
		Parts.Add(Part);
	}
	PartTintMaterials.SetNum(Parts.Num());

	HitBox = CreateDefaultSubobject<UBoxComponent>(TEXT("HitBox"));
	HitBox->SetupAttachment(SurvivorGroup); // 罩住幸存者全身
	HitBox->InitBoxExtent(FVector(45.f, 45.f, 95.f));
	HitBox->SetRelativeLocation(FVector(0.f, 0.f, 95.f));
	// 待机期关碰撞（RefreshPhaseVisuals 按阶段开关）；响应
	// 口径同空投箱：Visibility 供射线命中、Pawn 防穿，不挡
	// 感染者/战斗射线（不是掩体）
	HitBox->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	HitBox->SetCollisionObjectType(ECC_WorldStatic);
	HitBox->SetCollisionResponseToAllChannels(ECR_Ignore);
	HitBox->SetCollisionResponseToChannel(ECC_Visibility, ECR_Block);
	HitBox->SetCollisionResponseToChannel(ECC_Pawn, ECR_Block);
}

void ALDDistressSignal::BeginPlay()
{
	Super::BeginPlay();
	EnsureVisuals();
	if (Parts.IsValidIndex(PartArmRaised) && Parts[PartArmRaised])
	{
		RaisedArmRestRotation = Parts[PartArmRaised]->GetRelativeRotation();
	}
	// 待机隐藏：摆放位置只是编辑器锚点，事件触发时瞬移到
	// 信号点，不占用关卡空间
	SetActorHiddenInGame(true);
	RefreshPhaseVisuals();

	if (ALDDistressSignal* Existing = GPrimaryDistress.Get())
	{
		if (Existing != this && Existing->GetWorld() == GetWorld())
		{
			UE_LOG(LogLDDistressSignal, Warning,
				TEXT("无线电求救事件 %s 与已认领的 %s 重复，只保留先认领的一个调度（同一时间至多一个事件）；请在关卡里删掉多余的 ALDDistressSignal"),
				*GetName(), *Existing->GetName());
			return; // 副实例停用：不排期、ForceStartEventNow 亦拒绝
		}
	}
	GPrimaryDistress = this;
	bIsPrimaryInstance = true;

	if (bEnabled)
	{
		// 排期检查常驻低频循环（30s 一拍）；首拍延迟一个
		// 间隔，开局先让玩家站稳，不一进游戏就刷信号
		GetWorldTimerManager().SetTimer(ScheduleTimer, this,
			&ALDDistressSignal::HandleScheduleCheck,
			FMath::Max(ScheduleCheckSeconds, 5.f), /*bLoop=*/true);
	}
}

void ALDDistressSignal::EndPlay(const EEndPlayReason::Type EndPlayReason)
{
	GetWorldTimerManager().ClearAllTimersForObject(this);
	Super::EndPlay(EndPlayReason);
}

bool ALDDistressSignal::GetActiveSignalInfo(FVector& OutLocation, FName& OutZoneId)
{
	ALDDistressSignal* Primary = GPrimaryDistress.Get();
	if (!Primary || !Primary->IsActive())
	{
		return false;
	}
	OutLocation = Primary->GetActorLocation();
	OutZoneId = Primary->SignalZoneId;
	return true;
}

TArray<FLDItemAmount> ALDDistressSignal::DefaultRewardTable()
{
	// 旧世币+材料包（骨架值）：量级对标每日委托一轮、略
	// 高于空投单箱（救援要赶路+清围，风险更高）。ItemId
	// 均已在物品表登记（Systems/LDItemTypes.cpp）
	return {
		FLDItemAmount(LDItems::OldCoinItemId(), 60),
		FLDItemAmount(LDItems::ScrapItemId(), 12),
		FLDItemAmount(LDItems::PlankItemId(), 8),
		FLDItemAmount(FName(TEXT("Bandage")), 2),
		FLDItemAmount(FName(TEXT("CookedFood")), 2),
	};
}

FText ALDDistressSignal::ZoneDisplayName(FName ZoneId)
{
	// 与关卡脚本七区名单一致（create_main_level.py
	// ZONE_PLACEMENTS）；未知 Id 回退 Id 本身不编造
	if (ZoneId == TEXT("ZONE_RUIN"))     return FText::FromString(TEXT("沉陷街区"));
	if (ZoneId == TEXT("ZONE_FOREST"))   return FText::FromString(TEXT("灰杉林"));
	if (ZoneId == TEXT("ZONE_RIVER"))    return FText::FromString(TEXT("浊水河滩"));
	if (ZoneId == TEXT("ZONE_FACTORY"))  return FText::FromString(TEXT("熔炉工业区"));
	if (ZoneId == TEXT("ZONE_HOSPITAL")) return FText::FromString(TEXT("静默医院"));
	if (ZoneId == TEXT("ZONE_STATION"))  return FText::FromString(TEXT("终点车站"));
	if (ZoneId == TEXT("ZONE_CORE"))     return FText::FromString(TEXT("尘幕之心"));
	return FText::FromName(ZoneId);
}

void ALDDistressSignal::HandleScheduleCheck()
{
	if (!bEnabled || Phase != ELDDistressPhase::Idle || bRewardClaimOpen)
	{
		return; // 事件/补领进行中不排新信号（同一时间至多一个）
	}
	ALDDayNightCycle* Cycle = ResolveDayNight();
	if (!Cycle)
	{
		if (!bDayNightMissingWarned)
		{
			bDayNightMissingWarned = true;
			UE_LOG(LogLDDistressSignal, Warning,
				TEXT("关卡里找不到 ALDDayNightCycle，求救事件不猜白天、顺延检查（摆上昼夜系统后自动恢复）"));
		}
		return;
	}
	// 白天随机时段窗口（游戏时）；窗口外静默等下一拍
	const float Hour = Cycle->TimeOfDay;
	if (Hour < WindowStartHour || Hour >= WindowEndHour || Cycle->IsNight())
	{
		return;
	}
	// 每日至多一次（剧情计数器锚点，读档后当日不重刷）
	if (ReadLastDistressDay() >= Cycle->DayCount)
	{
		return;
	}
	// 血月日不触发（血月夜当晚要守营地，白天不另开救援线；
	// 无管理器按非血月处理，见类注释）
	if (ALDBloodMoonManager* Manager = ResolveBloodMoon())
	{
		if (Manager->IsBloodMoonDay(Cycle->DayCount))
		{
			return;
		}
	}
	else if (!bBloodMoonMissingWarned)
	{
		bBloodMoonMissingWarned = true;
		UE_LOG(LogLDDistressSignal, Warning,
			TEXT("关卡里找不到 ALDBloodMoonManager，求救事件按非血月日处理（血月日排除不生效）"));
	}
	// 尸潮日反向互斥（Docs/HordeMigration.md）：尸潮先触发
	// 占当日名额时当天不再发求救信号（保底触发同日让位，
	// 属白天大事件一天至多一场的预期代价；尸潮侧另查
	// distress_last_day，双向守卫）
	if (ALDHordeMigrationManager::HasMigrationOnDay(Cycle->DayCount))
	{
		return;
	}
	// 随机时段掷骰；到保底时刻当日必触发
	const bool bGuaranteed = Hour >= GuaranteedHour;
	if (!bGuaranteed && FMath::FRand() >= FMath::Clamp(TriggerChancePerCheck, 0.f, 1.f))
	{
		return;
	}
	BeginEvent(); // 选区失败不写锚点，下一拍重试（见 BeginEvent）
}

bool ALDDistressSignal::ForceStartEventNow()
{
	if (!bEnabled || !bIsPrimaryInstance || Phase != ELDDistressPhase::Idle
		|| bRewardClaimOpen)
	{
		return false;
	}
	return BeginEvent();
}

bool ALDDistressSignal::BeginEvent()
{
	FName ZoneId = NAME_None;
	FVector SignalLocation = FVector::ZeroVector;
	if (!PickSignalLocation(ZoneId, SignalLocation))
	{
		return false; // 无据点可选：不写锚点、不改状态
	}

	// 当日锚点先写（触发即占用当日名额：事件失败/读档都
	// 不重刷）。无昼夜系统时天数记 0，锚点只靠内存守卫
	int32 DayCount = 0;
	if (ALDDayNightCycle* Cycle = ResolveDayNight())
	{
		DayCount = Cycle->DayCount;
	}
	SignalZoneId = ZoneId;
	SignalDayCount = DayCount;
	if (DayCount > 0)
	{
		WriteLastDistressDay(DayCount);
	}
	LastDistressDayMemory = FMath::Max(LastDistressDayMemory, DayCount);

	SetActorLocation(SignalLocation);
	// 幸存者面向营地方向（求救姿态朝来人方向的大致朝向；
	// 营地与信号点重合时保持原朝向）
	const FVector ToCamp = CampCenter - SignalLocation;
	if (ToCamp.SizeSquared2D() > 1.f)
	{
		SetActorRotation(FRotator(0.f, ToCamp.Rotation().Yaw, 0.f));
	}
	SurvivorHealth = FMath::Max(SurvivorMaxHealth, 1.f);
	PendingReward.Reset();
	VisualPhaseSeconds = 0.f;
	SetActorHiddenInGame(false);
	SetPhase(ELDDistressPhase::Active);
	RefreshPhaseVisuals();

	// 围困怪：走集成方生成回调（SpawnDirector/对象池），
	// 本类不自己 Spawn 绕过池。数量随天数微涨：每 3 天 +1
	const int32 CountMin = FMath::Max(BesiegerCountMin, 1);
	const int32 CountMax = FMath::Max(BesiegerCountMax, CountMin);
	const int32 Count = FMath::Clamp(
		CountMin + FMath::Max(DayCount - 1, 0) / 3, CountMin, CountMax);
	Besiegers.Reset();
	BesiegerInitialCount = 0;
	if (BesiegerSpawnCallback)
	{
		for (AActor* Besieger : BesiegerSpawnCallback(SignalLocation, Count))
		{
			if (Besieger && Besieger != this)
			{
				Besiegers.Add(Besieger);
			}
		}
		BesiegerInitialCount = Besiegers.Num();
		if (BesiegerInitialCount == 0)
		{
			UE_LOG(LogLDDistressSignal, Warning,
				TEXT("围困怪生成回调返回 0 只（信号点 %s）：事件照常进行，救援靠到场交互，清围判定不生效"),
				*SignalLocation.ToString());
		}
	}
	else if (!bNoSpawnCallbackWarned)
	{
		bNoSpawnCallbackWarned = true;
		UE_LOG(LogLDDistressSignal, Warning,
			TEXT("围困怪生成回调未接线（SetBesiegerSpawnCallback）：求救事件无围困怪，救援靠到场交互；集成点见 Docs/DistressSignal.md"));
	}

	// 限时与事件拍（都只在事件期跑）
	GetWorldTimerManager().SetTimer(ExpiryTimer, this,
		&ALDDistressSignal::HandleRescueExpired,
		FMath::Max(RescueSeconds, 10.f), /*bLoop=*/false);
	GetWorldTimerManager().SetTimer(EventStepTimer, this,
		&ALDDistressSignal::EventStep,
		EventStepSeconds, /*bLoop=*/true);

	const FText ZoneName = ZoneDisplayName(ZoneId);
	BroadcastMessage(FText::Format(
		NSLOCTEXT("LastDawn", "DistressSignalReceived",
			"收到求救信号：{0}方向有幸存者被围困"),
		ZoneName));
	BroadcastRadioLog(FText::Format(
		NSLOCTEXT("LastDawn", "DistressRadioLogReceived",
			"[无线电] 第{0}天：收到求救信号，{1}有幸存者被感染者围困，信号已标在地图上。"),
		FText::AsNumber(DayCount), ZoneName));
	return true;
}

bool ALDDistressSignal::PickSignalLocation(FName& OutZoneId, FVector& OutLocation)
{
	UWorld* World = GetWorld();
	if (!World)
	{
		return false;
	}
	// 七区据点收集（ZoneId 非空才算区；触发那一拍才遍历，
	// 至多七个，开销可忽略）
	TArray<ALDZoneStronghold*> Zones;
	for (TActorIterator<ALDZoneStronghold> It(World); It; ++It)
	{
		if (ALDZoneStronghold* Zone = *It)
		{
			if (Zone->ZoneId != NAME_None)
			{
				Zones.Add(Zone);
			}
		}
	}
	if (Zones.IsEmpty())
	{
		if (!bNoStrongholdWarned)
		{
			bNoStrongholdWarned = true;
			UE_LOG(LogLDDistressSignal, Warning,
				TEXT("关卡里没有带 ZoneId 的 ALDZoneStronghold，求救事件无区可选、顺延检查（七区据点摆好后自动恢复）"));
		}
		return false;
	}
	ALDZoneStronghold* Zone = Zones[FMath::RandRange(0, Zones.Num() - 1)];
	OutZoneId = Zone->ZoneId;

	// 圆心附近偏移落点 + 地面射线贴地（口径同空投选点：
	// 陡坡/高差过大换角度重试，无命中退回据点高度）
	const FVector Center = Zone->GetActorLocation();
	const float OffsetRadius = FMath::Max(SignalOffsetRadius, 0.f);
	for (int32 Attempt = 0; Attempt < 8; ++Attempt)
	{
		const float Angle = FMath::FRandRange(0.f, 2.f * PI);
		const float Radius = FMath::FRandRange(0.f, OffsetRadius);
		const FVector CandidateXY = Center + FVector(
			FMath::Cos(Angle) * Radius, FMath::Sin(Angle) * Radius, 0.f);
		const FVector TraceStart(CandidateXY.X, CandidateXY.Y, Center.Z + 6000.f);
		const FVector TraceEnd(CandidateXY.X, CandidateXY.Y, Center.Z - 6000.f);
		FHitResult Hit;
		FCollisionQueryParams Params;
		Params.AddIgnoredActor(this);
		if (World->LineTraceSingleByChannel(Hit, TraceStart, TraceEnd,
				ECC_Visibility, Params))
		{
			if (Hit.ImpactNormal.Z < 0.55f
				|| FMath::Abs(Hit.Location.Z - Center.Z) > 1500.f)
			{
				continue;
			}
			OutLocation = Hit.Location;
		}
		else
		{
			OutLocation = FVector(CandidateXY.X, CandidateXY.Y, Center.Z);
		}
		return true;
	}
	// 8 次都落在陡坡：退回据点圆心（区已选定，不因地形
	// 把当日名额吞掉；圆心高度为据点摆放高度）
	OutLocation = Center;
	return true;
}

void ALDDistressSignal::EventStep()
{
	if (Phase != ELDDistressPhase::Active)
	{
		return;
	}
	VisualPhaseSeconds += EventStepSeconds;

	// 围困怪存活数（弱指针失效=已回收/销毁，按已清计；
	// 有生存组件查 IsAlive，无组件按 Actor 有效算存活）
	int32 AliveBesiegers = 0;
	for (const TWeakObjectPtr<AActor>& Weak : Besiegers)
	{
		AActor* Besieger = Weak.Get();
		if (!Besieger)
		{
			continue;
		}
		if (const ULDSurvivalComponent* Survival =
				Besieger->FindComponentByClass<ULDSurvivalComponent>())
		{
			if (Survival->IsAlive())
			{
				++AliveBesiegers;
			}
		}
		else
		{
			++AliveBesiegers;
		}
	}

	// 清围判定：刷出过且全清、且玩家已到场（防环境击杀
	// 隔空判成功）。回调未接（初始 0 只）不走此路，靠交互
	if (BesiegerInitialCount > 0 && AliveBesiegers == 0)
	{
		APawn* PlayerPawn = UGameplayStatics::GetPlayerPawn(this, 0);
		if (PlayerPawn && FVector::Dist2D(PlayerPawn->GetActorLocation(),
				GetActorLocation()) <= FMath::Max(ClearCheckRadius, 0.f))
		{
			HandleRescued(PlayerPawn);
			return;
		}
		// 怪已清完但玩家未到场：幸存者不再掉血（下方比例
		// 为 0），等玩家到场交互/进判定半径，限时照走
	}

	// 幸存者掉血：按围困怪存活比例（清掉一部分即减速）。
	// 无围困怪（回调未接）时按满额掉血——信号发出即在
	// 险境，限时压力不因接线缺失消失
	const float AliveRatio = (BesiegerInitialCount > 0)
		? (float)AliveBesiegers / (float)BesiegerInitialCount : 1.f;
	SurvivorHealth -= FMath::Max(SurvivorDrainPerSecond, 0.f)
		* AliveRatio * EventStepSeconds;
	if (SurvivorHealth <= 0.f)
	{
		SurvivorHealth = 0.f;
		HandleFailed(ELDDistressResult::SurvivorDied);
		return;
	}

	// 上举臂挥手脉动（1s 一拍的粗摆动，远看是求救信号；
	// 不追求动画平滑，正式人物模型批次换动画）
	if (Parts.IsValidIndex(PartArmRaised) && Parts[PartArmRaised])
	{
		const float Swing = FMath::Sin(VisualPhaseSeconds * 2.2f) * 14.f;
		Parts[PartArmRaised]->SetRelativeRotation(
			RaisedArmRestRotation + FRotator(0.f, 0.f, Swing));
	}
}

void ALDDistressSignal::HandleRescueExpired()
{
	if (Phase != ELDDistressPhase::Active)
	{
		return;
	}
	HandleFailed(ELDDistressResult::TimedOut);
}

bool ALDDistressSignal::Interact(AActor* Interactor)
{
	AActor* Who = Interactor;
	if (!Who)
	{
		Who = UGameplayStatics::GetPlayerPawn(this, 0);
	}
	if (!Who)
	{
		return false;
	}
	if (FVector::Dist(Who->GetActorLocation(), GetActorLocation())
		> FMath::Max(InteractRange, 0.f) + 100.f)
	{
		return false; // 超距无动作（+100cm 容差同搜刮点口径）
	}
	if (Phase == ELDDistressPhase::Active)
	{
		HandleRescued(Who); // 到场交互即救援成功（围困怪未清也算）
		return true;
	}
	if (bRewardClaimOpen && !PendingReward.IsEmpty())
	{
		// 补领：再广播奖励请求，集成方查容量入包后回调
		// ConsumeReward；无监听时返回 false 不假装已发
		if (!OnRewardRequested.IsBound())
		{
			return false;
		}
		OnRewardRequested.Broadcast(this, Who);
		return true;
	}
	return false;
}

FText ALDDistressSignal::GetInteractPrompt() const
{
	if (Phase == ELDDistressPhase::Active)
	{
		return NSLOCTEXT("LastDawn", "DistressPromptRescue", "救援幸存者");
	}
	if (bRewardClaimOpen && !PendingReward.IsEmpty())
	{
		return NSLOCTEXT("LastDawn", "DistressPromptClaim", "领取剩余物资");
	}
	return FText::GetEmpty();
}

void ALDDistressSignal::HandleRescued(AActor* Interactor)
{
	if (Phase != ELDDistressPhase::Active)
	{
		return;
	}
	GetWorldTimerManager().ClearTimer(ExpiryTimer);
	GetWorldTimerManager().ClearTimer(EventStepTimer);
	SetPhase(ELDDistressPhase::Idle); // 地图标记随阶段撤下

	// 待发奖励生成（自定义表优先；同 Id 合并防重复行）。
	// 信号塔完好开机通电时奖励 +50%（旧世币与材料全行，
	// Docs/RadioTower.md）：只在待发清单生成这一刻一次性
	// 放大（四舍五入，默认表 60/12/8/2/2 -> 90/18/12/3/3），
	// 满包剩余留待发补领口径不变、补领不重复加成；塔破损/
	// 关机/未通电/不存在时与旧奖励逐值恒等。判定惰性复查
	// 并网（无 Tick）。
	const bool bRadioTowerBonus =
		ALDRadioTower::IsCampRadioTowerOperational(this);
	PendingReward.Reset();
	const TArray<FLDItemAmount> Table = RewardTable.IsEmpty()
		? DefaultRewardTable() : RewardTable;
	for (const FLDItemAmount& RowIn : Table)
	{
		if (RowIn.ItemId == NAME_None || RowIn.Count <= 0)
		{
			continue;
		}
		FLDItemAmount Row = RowIn;
		if (bRadioTowerBonus)
		{
			Row.Count = FMath::Max(Row.Count,
				FMath::RoundToInt(Row.Count * 1.5f));
		}
		bool bMerged = false;
		for (FLDItemAmount& Pending : PendingReward)
		{
			if (Pending.ItemId == Row.ItemId)
			{
				Pending.Count += Row.Count;
				bMerged = true;
				break;
			}
		}
		if (!bMerged)
		{
			PendingReward.Add(Row);
		}
	}

	// 人口+1：营地居民生成+注册（与奖励发放相互独立，
	// 满包不影响人口）
	SpawnCampResident(SignalDayCount);
	if (ULDStoryComponent* Story = [&]() -> ULDStoryComponent*
	{
		APawn* Pawn = UGameplayStatics::GetPlayerPawn(this, 0);
		return Pawn ? Pawn->FindComponentByClass<ULDStoryComponent>() : nullptr;
	}())
	{
		Story->AddCounter(DistressRescuedTotalCounter, 1);
	}

	const FText ZoneName = ZoneDisplayName(SignalZoneId);
	BroadcastMessage(FText::Format(
		NSLOCTEXT("LastDawn", "DistressRescued",
			"救援成功：幸存者将前往营地，营地人口+1"),
		ZoneName));
	BroadcastRadioLog(FText::Format(
		NSLOCTEXT("LastDawn", "DistressRadioLogRescued",
			"[无线电] {0}的幸存者已获救，正前往营地。"),
		ZoneName));
	OnDistressFinished.Broadcast(this, ELDDistressResult::Rescued, SignalZoneId);

	// 奖励发放：广播请求，集成方入包后回调 ConsumeReward。
	// 广播可能同步扣空并触发 FinishEvent（见 ConsumeReward），
	// 广播后先查状态再决定是否开补领窗口
	if (!PendingReward.IsEmpty())
	{
		if (OnRewardRequested.IsBound())
		{
			OnRewardRequested.Broadcast(this, Interactor);
		}
		else
		{
			UE_LOG(LogLDDistressSignal, Warning,
				TEXT("救援奖励无监听方（OnRewardRequested 未绑定）：%d 项物资留在待发清单，补领窗口内接线后交互可领"),
				PendingReward.Num());
		}
	}
	if (PendingReward.IsEmpty())
	{
		FinishEvent(); // 已领完（或奖励表为空）：立即收尾
		return;
	}
	// 满包剩余：幸存者留原地开补领窗口（标记已撤、限时
	// 已停；窗口结束未领部分随收尾消失）
	bRewardClaimOpen = true;
	RefreshPhaseVisuals();
	GetWorldTimerManager().SetTimer(ClaimTimer, this,
		&ALDDistressSignal::FinishEvent,
		FMath::Max(RewardClaimSeconds, 0.f), /*bLoop=*/false);
}

void ALDDistressSignal::HandleFailed(ELDDistressResult Result)
{
	if (Phase != ELDDistressPhase::Active)
	{
		return;
	}
	const FText ZoneName = ZoneDisplayName(SignalZoneId);
	if (Result == ELDDistressResult::SurvivorDied)
	{
		BroadcastMessage(FText::Format(
			NSLOCTEXT("LastDawn", "DistressSurvivorDied",
				"求救信号已中断：{0}的幸存者没能撑住"),
			ZoneName));
		BroadcastRadioLog(FText::Format(
			NSLOCTEXT("LastDawn", "DistressRadioLogDied",
				"[无线电] {0}的求救信号中断，幸存者已遇难。"),
			ZoneName));
	}
	else
	{
		BroadcastMessage(FText::Format(
			NSLOCTEXT("LastDawn", "DistressTimedOut",
				"求救信号已中断：未能及时赶到{0}"),
			ZoneName));
		BroadcastRadioLog(FText::Format(
			NSLOCTEXT("LastDawn", "DistressRadioLogTimedOut",
				"[无线电] {0}的求救信号中断，未能及时赶到。"),
			ZoneName));
	}
	OnDistressFinished.Broadcast(this, Result, SignalZoneId);
	// 无惩罚；围困怪留在原地成环境压力（生命周期归生成方）
	FinishEvent();
}

void ALDDistressSignal::FinishEvent()
{
	GetWorldTimerManager().ClearTimer(ExpiryTimer);
	GetWorldTimerManager().ClearTimer(EventStepTimer);
	GetWorldTimerManager().ClearTimer(ClaimTimer);
	bRewardClaimOpen = false;
	Besiegers.Reset();
	BesiegerInitialCount = 0;
	PendingReward.Reset();
	if (Parts.IsValidIndex(PartArmRaised) && Parts[PartArmRaised])
	{
		Parts[PartArmRaised]->SetRelativeRotation(RaisedArmRestRotation);
	}
	SetActorHiddenInGame(true);
	if (Phase != ELDDistressPhase::Idle)
	{
		SetPhase(ELDDistressPhase::Idle);
	}
	RefreshPhaseVisuals();
	// 排期检查定时器常驻待机（BeginPlay 起），不在此重启；
	// 当日锚点已占用，次日窗口内才可能再触发
}

int32 ALDDistressSignal::ConsumeReward(FName ItemId, int32 Count)
{
	if (Count <= 0)
	{
		return 0;
	}
	for (int32 i = 0; i < PendingReward.Num(); ++i)
	{
		if (PendingReward[i].ItemId != ItemId)
		{
			continue;
		}
		const int32 Taken = FMath::Min(Count, PendingReward[i].Count);
		PendingReward[i].Count -= Taken;
		if (PendingReward[i].Count <= 0)
		{
			PendingReward.RemoveAt(i);
		}
		if (PendingReward.IsEmpty() && bRewardClaimOpen)
		{
			FinishEvent(); // 补领领完：幸存者离开收尾
		}
		return Taken;
	}
	return 0;
}

float ALDDistressSignal::GetRescueRemainingSeconds() const
{
	if (Phase != ELDDistressPhase::Active)
	{
		return 0.f;
	}
	return GetWorldTimerManager().GetTimerRemaining(ExpiryTimer);
}

float ALDDistressSignal::GetSurvivorHealth01() const
{
	if (Phase != ELDDistressPhase::Active)
	{
		return 1.f;
	}
	return FMath::Clamp(SurvivorHealth / FMath::Max(SurvivorMaxHealth, 1.f),
		0.f, 1.f);
}

void ALDDistressSignal::SpawnCampResident(int32 DayCount)
{
	UWorld* World = GetWorld();
	if (!World)
	{
		return;
	}
	// 居民落点：营地中心附近随机偏移（避开篝火本体，落在
	// 安全区内）；地面高度取 CampCenter.Z（营地平地口径）
	const float Angle = FMath::FRandRange(0.f, 2.f * PI);
	const float Radius = FMath::FRandRange(400.f, 900.f);
	const FVector ResidentLocation = CampCenter + FVector(
		FMath::Cos(Angle) * Radius, FMath::Sin(Angle) * Radius, 0.f);
	// NpcId 唯一性：天数+本会话序号。读档重建的居民可能已占
	// 同日同序号（序号是会话内计数、重启归零），生成前查登记
	// 簿在场/死标记，撞名就递增序号跳过——同 Id 重复注册会
	// 覆盖登记、人口少涨一人且存档去重丢人（v32 居民落盘后
	// 此防撞为必需）。登记簿未就绪时无法查，退回纯序号
	// （组件注册重试、生成口跟踪表仍防同 Id 双生成）。
	ULDCampPopulationComponent* Registry =
		ULDCampPopulationComponent::GetActiveRegistry();
	FName ResidentId;
	do
	{
		++ResidentSerial;
		ResidentId = FName(*FString::Printf(TEXT("NPC_RESCUED_D%d_%d"),
			FMath::Max(DayCount, 0), ResidentSerial));
	} while (Registry && (Registry->HasCampResident(ResidentId)
		|| Registry->HasNpcDeathFlag(ResidentId)));
	// 居民本体生成收拢在登记簿（与读档重建共用拼装/注册口径，
	// 见 ULDCampPopulationComponent::SpawnRescuedResidentActor）；
	// 生成后随 WorldData.CampResidents 落盘（v32），读档重建
	AActor* Resident = ULDCampPopulationComponent::SpawnRescuedResidentActor(
		World, ResidentId, ResidentLocation, 0.f);
	if (!Resident)
	{
		UE_LOG(LogLDDistressSignal, Warning,
			TEXT("营地居民生成失败，人口+1 未落地（救援奖励不受影响）"));
		return;
	}
	UE_LOG(LogLDDistressSignal, Log,
		TEXT("救援幸存者已抵营地登记为居民 %s（营地人口+1，登记簿重算写入；居民随存档落盘）"),
		*ResidentId.ToString());
}

bool ALDDistressSignal::HasDistressOnDay(int32 Day)
{
	ALDDistressSignal* Primary = GPrimaryDistress.Get();
	return Primary && Day > 0 && Primary->ReadLastDistressDay() == Day;
}

int32 ALDDistressSignal::ReadLastDistressDay()
{
	APawn* Pawn = UGameplayStatics::GetPlayerPawn(this, 0);
	if (ULDStoryComponent* Story = Pawn
			? Pawn->FindComponentByClass<ULDStoryComponent>() : nullptr)
	{
		return FMath::Max(Story->GetCounter(DistressLastDayCounter),
			LastDistressDayMemory);
	}
	return LastDistressDayMemory;
}

void ALDDistressSignal::WriteLastDistressDay(int32 DayCount)
{
	APawn* Pawn = UGameplayStatics::GetPlayerPawn(this, 0);
	ULDStoryComponent* Story = Pawn
		? Pawn->FindComponentByClass<ULDStoryComponent>() : nullptr;
	if (Story)
	{
		// 随 FLDStorySaveData.Counters 落盘：读档后当日
		// 锚点仍在，防读档重刷（不升存档版本）
		Story->SetCounter(DistressLastDayCounter, DayCount);
	}
	else if (!bStoryMissingWarned)
	{
		bStoryMissingWarned = true;
		UE_LOG(LogLDDistressSignal, Warning,
			TEXT("玩家身上找不到 ULDStoryComponent，求救当日锚点只靠内存守卫（读档防刷失效）"));
	}
}

void ALDDistressSignal::SetPhase(ELDDistressPhase NewPhase)
{
	if (Phase == NewPhase)
	{
		return;
	}
	Phase = NewPhase;
	OnPhaseChanged.Broadcast(this, Phase);
}

void ALDDistressSignal::BroadcastMessage(const FText& Message)
{
	if (OnDistressMessage.IsBound())
	{
		OnDistressMessage.Broadcast(this, Message);
	}
	else
	{
		UE_LOG(LogLDDistressSignal, Log, TEXT("[求救事件] %s"),
			*Message.ToString());
	}
}

void ALDDistressSignal::BroadcastRadioLog(const FText& LogLine)
{
	if (OnRadioLogEntry.IsBound())
	{
		OnRadioLogEntry.Broadcast(this, LogLine);
	}
	else
	{
		UE_LOG(LogLDDistressSignal, Log, TEXT("%s"), *LogLine.ToString());
	}
}

ALDDayNightCycle* ALDDistressSignal::ResolveDayNight()
{
	if (ALDDayNightCycle* Cached = DayNight.Get())
	{
		return Cached;
	}
	if (UWorld* World = GetWorld())
	{
		for (TActorIterator<ALDDayNightCycle> It(World); It; ++It)
		{
			DayNight = *It;
			return *It;
		}
	}
	return nullptr;
}

ALDBloodMoonManager* ALDDistressSignal::ResolveBloodMoon()
{
	if (ALDBloodMoonManager* Cached = BloodMoon.Get())
	{
		return Cached;
	}
	if (UWorld* World = GetWorld())
	{
		for (TActorIterator<ALDBloodMoonManager> It(World); It; ++It)
		{
			BloodMoon = *It;
			return *It;
		}
	}
	return nullptr;
}

void ALDDistressSignal::RefreshPhaseVisuals()
{
	const bool bShowSurvivor = Phase == ELDDistressPhase::Active
		|| bRewardClaimOpen;
	if (SurvivorGroup)
	{
		SurvivorGroup->SetVisibility(bShowSurvivor, /*bPropagateToChildren=*/true);
	}
	if (MarkerGroup)
	{
		// 地面标记只在救援进行中显示（补领期撤下，与地图
		// 标记同口径：事件已结束不再指引）
		MarkerGroup->SetVisibility(Phase == ELDDistressPhase::Active,
			/*bPropagateToChildren=*/true);
	}
	if (HitBox)
	{
		HitBox->SetCollisionEnabled(bShowSurvivor
			? ECollisionEnabled::QueryOnly : ECollisionEnabled::NoCollision);
	}
}

void ALDDistressSignal::EnsureVisuals()
{
	// 引擎基础形拼装（Cube/Cylinder/Sphere 100cm 边长）。
	// 蓝图已给拼装件指定网格时不覆盖该件（只补缺失的）；
	// 加载失败静默（数值照常运转，HitBox 仍可交互）
	UStaticMesh* Cube = LoadObject<UStaticMesh>(
		nullptr, TEXT("/Engine/BasicShapes/Cube.Cube"));
	UStaticMesh* Cylinder = LoadObject<UStaticMesh>(
		nullptr, TEXT("/Engine/BasicShapes/Cylinder.Cylinder"));
	UStaticMesh* Sphere = LoadObject<UStaticMesh>(
		nullptr, TEXT("/Engine/BasicShapes/Sphere.Sphere"));

	auto SetupPart = [this](int32 Index, UStaticMesh* Mesh,
		const FVector& Scale, const FVector& Location,
		const FRotator& Rotation, const FLinearColor& Color)
	{
		if (!Parts.IsValidIndex(Index) || !Parts[Index])
		{
			return;
		}
		UStaticMeshComponent* Part = Parts[Index];
		if (Part->GetStaticMesh())
		{
			return; // 蓝图/关卡已指定正式网格：以其为准
		}
		if (!Mesh)
		{
			Part->SetVisibility(false);
			return;
		}
		Part->SetStaticMesh(Mesh);
		Part->SetRelativeScale3D(Scale);
		Part->SetRelativeLocation(Location);
		Part->SetRelativeRotation(Rotation);
		Part->SetVisibility(true);
		ApplyPlaceholderTint(PartTintMaterials[Index], Part, Color);
	};

	// 幸存者（正常人类，与感染者明显区分）：暖赭夹克躯干+
	// 肤色头+深灰裤腿；右臂上举求救（斜举过头）、左臂垂下。
	// 本地 +X 为正面（BeginEvent 时朝向营地）
	SetupPart(PartTorso, Cube, FVector(0.42f, 0.30f, 0.72f),
		FVector(0.f, 0.f, 118.f), FRotator::ZeroRotator, JacketColor());
	SetupPart(PartHead, Sphere, FVector(0.26f, 0.26f, 0.30f),
		FVector(0.f, 0.f, 168.f), FRotator::ZeroRotator, SkinColor());
	SetupPart(PartArmRaised, Cylinder, FVector(0.11f, 0.11f, 0.62f),
		FVector(0.f, 34.f, 172.f), FRotator(0.f, 0.f, -38.f), JacketColor());
	SetupPart(PartArmDown, Cylinder, FVector(0.11f, 0.11f, 0.58f),
		FVector(0.f, -26.f, 112.f), FRotator(0.f, 0.f, 10.f), JacketColor());
	SetupPart(PartLegLeft, Cylinder, FVector(0.15f, 0.15f, 0.82f),
		FVector(0.f, 11.f, 41.f), FRotator::ZeroRotator, PantsColor());
	SetupPart(PartLegRight, Cylinder, FVector(0.15f, 0.15f, 0.82f),
		FVector(0.f, -11.f, 41.f), FRotator::ZeroRotator, PantsColor());
	// 地面标记：信号橙圆盘+土黄内圈（压扁圆柱，贴地不挡路）
	SetupPart(PartMarkerFirst, Cylinder, FVector(2.6f, 2.6f, 0.04f),
		FVector(0.f, 0.f, 3.f), FRotator::ZeroRotator, SignalColor());
	SetupPart(PartMarkerFirst + 1, Cylinder, FVector(1.5f, 1.5f, 0.05f),
		FVector(0.f, 0.f, 4.f), FRotator::ZeroRotator, SignalInnerColor());
}

void ALDDistressSignal::ApplyPlaceholderTint(
	UMaterialInstanceDynamic*& Mid, UStaticMeshComponent* MeshComp,
	const FLinearColor& Color)
{
	if (!MeshComp)
	{
		return;
	}
	if (!Mid)
	{
		// 基础形自带 BasicShapeMaterial（Color 参数）；MID 只建
		// 一次缓存复用，不每拍新建材质（手机内存）
		Mid = MeshComp->CreateDynamicMaterialInstance(0);
	}
	if (Mid)
	{
		// 同名参数全写：BasicShapeMaterial 认 Color，带
		// BaseColor/Tint 参数的母材质也生效，无同名参数则无-op
		// （与空投占位色同口径）
		Mid->SetVectorParameterValue(TEXT("Color"), Color);
		Mid->SetVectorParameterValue(TEXT("BaseColor"), Color);
		Mid->SetVectorParameterValue(TEXT("Tint"), Color);
	}
}

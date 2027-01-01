#include "World/LDAutoTurret.h"
#include "Combat/LDCombatTypes.h"
#include "Combat/LDDamageReceiverComponent.h"
#include "Components/BoxComponent.h"
#include "Components/SceneComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/StaticMesh.h"
#include "Engine/World.h"
#include "Kismet/GameplayStatics.h"
#include "LDInfectedCharacter.h"
#include "LDQualitySettings.h" // 曳光按画质档/热降级减弱（只读查询）
#include "LDSurvivalComponent.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "Systems/LDSaveSubsystem.h"
#include "TimerManager.h"

DEFINE_LOG_CATEGORY_STATIC(LogLDAutoTurret, Log, All);

namespace
{
// 占位色（灰黄低饱和末世色，绝不白膜；与 LDElectricFence 同口径）。
// 指示灯颜色是状态信号：通电有箭绿灯、通电没箭黄灯、断电/损坏暗红。
FLinearColor BaseColor() { return FLinearColor(FColor(96, 90, 80)); }        // 灰混凝土底座
FLinearColor PedestalColor() { return FLinearColor(FColor(110, 84, 64)); }   // 锈铁支柱
FLinearColor WoodColor() { return FLinearColor(FColor(122, 96, 70)); }       // 旧木弩身/弹药箱
FLinearColor ArmColor() { return FLinearColor(FColor(88, 76, 66)); }         // 暗铁弩臂
FLinearColor BoltColor() { return FLinearColor(FColor(150, 128, 92)); }      // 待发箭杆
FLinearColor LampOnColor() { return FLinearColor(FColor(120, 180, 90)); }    // 通电有箭绿灯
FLinearColor LampEmptyColor() { return FLinearColor(FColor(196, 150, 70)); } // 通电没箭黄灯
FLinearColor LampOffColor() { return FLinearColor(FColor(110, 52, 44)); }    // 断电/损坏暗红灯
FLinearColor TracerColor() { return FLinearColor(FColor(232, 196, 128)); }   // 曳光暖黄（弩箭木杆反光感，不做霓虹）
// 曳光组件池固定上限（格/塔）：射速 1.2 秒一箭、存活约 0.1
// 秒，正常只用 1 格；4 格封顶防极端射速配置下无界增长，池
// 满轮转覆盖最旧一格。构造期预建，运行时零新建 Actor/组件。
constexpr int32 MaxTracerCount = 4;
// 曳光存活（秒）与粗细（圆柱直径 cm，基础圆柱径 100cm 故
// 缩放=直径/100）：均衡档低负载基线，流畅档更短更细、极致
// 档略放宽；热降级在 ShowTracer 里再乘减弱系数、3 级关闭。
constexpr float TracerLifetimeSmoothSeconds = 0.06f;
constexpr float TracerLifetimeBalancedSeconds = 0.10f;
constexpr float TracerLifetimeExtremeSeconds = 0.14f;
constexpr float TracerThicknessSmoothCm = 1.6f;
constexpr float TracerThicknessBalancedCm = 2.2f;
constexpr float TracerThicknessExtremeCm = 2.8f;
// 未连发电机时的重连间隔（秒）：0.2Hz 低频扫描，连上即停
constexpr float LinkRetryIntervalSeconds = 5.f;
// 瞄准定时器间隔（秒）：10Hz 仅有目标时跑，转头步进=转向速度×此值
constexpr float AimIntervalSeconds = 0.1f;
// 对准容差（度）：剩余角度差在此内才射，防转头途中乱射浪费箭
constexpr float AimYawToleranceDeg = 6.f;
constexpr float AimPitchToleranceDeg = 8.f;

// 在册弩塔登记表（多塔降频用）：弱引用，EndPlay 注销、扫描时
// 顺手清失效项。只计数不持有，不影响 GC/对象池回收。
TArray<TWeakObjectPtr<ALDAutoTurret>>& TurretRegistry()
{
	static TArray<TWeakObjectPtr<ALDAutoTurret>> Registry;
	return Registry;
}
} // namespace

ALDAutoTurret::ALDAutoTurret()
{
	PrimaryActorTick.bCanEverTick = false; // 手机架构：扫描/瞄准/重连定时器，不开 Tick

	// 旧单资源放置路径造价兜底；正式造价在建造构件表
	// AutoTurret 行（木板 6+废铁 8+纤维 2）。耐久即 Health，
	// 与构件表 MaxHealth 220 一致。
	CostResource = TEXT("Scrap");
	CostAmount = 8;
	MaxHealth = 220.f;
	Health = MaxHealth;

	// 底座走继承 Mesh：无碰撞不挡路（阻挡靠 HitBox），不投阴影
	// （默认均衡档阴影预算留给建筑/角色）
	if (Mesh)
	{
		Mesh->SetCollisionEnabled(ECollisionEnabled::NoCollision);
		Mesh->SetCastShadow(false);
	}

	// 转头两轴先建：弩身部件挂 PitchPivot，瞄准时只转两轴
	YawPivot = CreateDefaultSubobject<USceneComponent>(TEXT("YawPivot"));
	YawPivot->SetupAttachment(RootComponent);
	YawPivot->SetRelativeLocation(FVector(0.f, 0.f, 155.f));
	YawPivot->SetMobility(EComponentMobility::Movable);
	PitchPivot = CreateDefaultSubobject<USceneComponent>(TEXT("PitchPivot"));
	PitchPivot->SetupAttachment(YawPivot);
	PitchPivot->SetRelativeLocation(FVector(0.f, 0.f, 10.f));
	PitchPivot->SetMobility(EComponentMobility::Movable);

	auto MakeAssemblyMesh = [this](const TCHAR* Name,
		USceneComponent* Parent) -> UStaticMeshComponent*
	{
		UStaticMeshComponent* Comp =
			CreateDefaultSubobject<UStaticMeshComponent>(Name);
		Comp->SetupAttachment(Parent);
		Comp->SetCollisionEnabled(ECollisionEnabled::NoCollision);
		Comp->SetCastShadow(false);
		Comp->SetMobility(EComponentMobility::Movable);
		return Comp;
	};
	PedestalMesh = MakeAssemblyMesh(TEXT("PedestalMesh"), RootComponent);
	AmmoCrateMesh = MakeAssemblyMesh(TEXT("AmmoCrateMesh"), RootComponent);
	BodyMesh = MakeAssemblyMesh(TEXT("BodyMesh"), PitchPivot);
	ArmMeshL = MakeAssemblyMesh(TEXT("ArmMeshL"), PitchPivot);
	ArmMeshR = MakeAssemblyMesh(TEXT("ArmMeshR"), PitchPivot);
	BoltMesh = MakeAssemblyMesh(TEXT("BoltMesh"), PitchPivot);
	LampMesh = MakeAssemblyMesh(TEXT("LampMesh"), YawPivot);

	// 曳光组件池：预建固定格数细圆柱（网格/染色在
	// EnsureVisuals 补，同其他占位部件），平时隐藏。挂
	// RootComponent 不随转头动——开火时按枪口->命中点设世界
	// 变换，显示的约 0.1 秒内塔头微转不影响已射出的曳光。
	// MakeAssemblyMesh 已设无碰撞/不投阴影；再关 Tick 与贴花
	// 接收，均衡档常驻开销为零（隐藏不渲染）。
	TracerMeshes.Reserve(MaxTracerCount);
	TracerTintMaterials.Init(nullptr, MaxTracerCount);
	TracerTimers.Init(FTimerHandle(), MaxTracerCount);
	for (int32 Index = 0; Index < MaxTracerCount; ++Index)
	{
		UStaticMeshComponent* Tracer = MakeAssemblyMesh(
			*FString::Printf(TEXT("TracerMesh%d"), Index), RootComponent);
		Tracer->SetVisibility(false);
		Tracer->SetComponentTickEnabled(false);
		Tracer->SetReceivesDecals(false);
		TracerMeshes.Add(Tracer);
	}

	HitBox = CreateDefaultSubobject<UBoxComponent>(TEXT("HitBox"));
	HitBox->SetupAttachment(RootComponent);
	// 约 90x90x160cm：Visibility 供交互射线、Pawn 防穿塔身；
	// 不挡战斗射线（塔不是掩体，同围栏口径）。视线射线忽略
	// 本 Actor，不会被自己的 HitBox 挡住（见 HasLineOfSight）
	HitBox->InitBoxExtent(FVector(45.f, 45.f, 80.f));
	HitBox->SetRelativeLocation(FVector(0.f, 0.f, 80.f));
	HitBox->SetCollisionEnabled(ECollisionEnabled::QueryOnly);
	HitBox->SetCollisionObjectType(ECC_WorldStatic);
	HitBox->SetCollisionResponseToAllChannels(ECR_Ignore);
	HitBox->SetCollisionResponseToChannel(ECC_Visibility, ECR_Block);
	HitBox->SetCollisionResponseToChannel(ECC_Pawn, ECR_Block);
}

void ALDAutoTurret::BeginPlay()
{
	Super::BeginPlay();
	if (TurretId.IsNone())
	{
		const FVector Loc = GetActorLocation();
		TurretId = FName(*FString::Printf(TEXT("AutoTurret_Built_%d_%d"),
			FMath::RoundToInt(Loc.X / 10.f), FMath::RoundToInt(Loc.Y / 10.f)));
	}
	// 弹仓开局落账（读档 ImportState 会覆盖；存档未接入前重建
	// 回此值，见头文件存档注释）
	Ammo = FMath::Clamp(InitialAmmo, 0, FMath::Max(MaxAmmo, 0));
	TurretRegistry().AddUnique(this);
	EnsureVisuals();
	RefreshVisual();
	// 向最近发电机注册功率占用（损坏状态不注册，见
	// TryLinkToNearestGenerator）；没连上则低频重试（先建塔后
	// 建发电机的顺序也能自动接上）。通电回调里启索敌。
	TryLinkToNearestGenerator();
	RefreshLinkRetryTimer();
	RefreshCombatTimers();
}

void ALDAutoTurret::EndPlay(const EEndPlayReason::Type EndPlayReason)
{
	bEndingPlay = true;
	GetWorldTimerManager().ClearTimer(ScanTimer);
	GetWorldTimerManager().ClearTimer(AimTimer);
	GetWorldTimerManager().ClearTimer(LinkRetryTimer);
	HideAllTracers(); // 清曳光回收定时器，防销毁后回调
	CurrentTarget.Reset();
	TurretRegistry().RemoveAll(
		[this](const TWeakObjectPtr<ALDAutoTurret>& Entry)
		{
			return !Entry.IsValid() || Entry.Get() == this;
		});
	// 主动注销电力释放功率（发电机重新分配给其他设备）；先落账
	// bPowered=false，注销触发的断电回调见同状态直接返回，不在
	// 销毁期对外广播
	bPowered = false;
	if (ALDGenerator* Generator = LinkedGenerator.Get())
	{
		LinkedGenerator.Reset();
		Generator->UnregisterConsumer(this);
	}
	Super::EndPlay(EndPlayReason);
}

bool ALDAutoTurret::Interact(AActor* Interactor)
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
	if (FVector::Dist2D(Who->GetActorLocation(), GetActorLocation()) > InteractRange)
	{
		return false;
	}
	// 单一交互键分发：损坏先修、没箭先装、耐久未满修、弹仓未满
	// 装。对应委托无监听时返回 false 不做免费修理/装填（本类
	// 不碰背包，同围栏口径）
	if (IsBroken() || (Ammo > 0 && Health < MaxHealth))
	{
		if (!OnRepairRequested.IsBound())
		{
			return false;
		}
		OnRepairRequested.Broadcast(this, Who);
		return true;
	}
	if (GetAmmoSpace() > 0)
	{
		if (!OnReloadRequested.IsBound())
		{
			return false;
		}
		OnReloadRequested.Broadcast(this, Who);
		return true;
	}
	return false; // 满耐久满弹仓，无事可做
}

FText ALDAutoTurret::GetInteractPrompt() const
{
	const int32 Durability = FMath::CeilToInt(FMath::Max(Health, 0.f));
	const int32 MaxDurability = FMath::FloorToInt(FMath::Max(MaxHealth, 1.f));
	if (IsBroken())
	{
		return FText::Format(
			FText::FromString(TEXT("修理自动弩塔（已损坏，耐久 0/{0}）")),
			FText::AsNumber(MaxDurability));
	}
	if (Ammo <= 0)
	{
		return FText::Format(
			FText::FromString(TEXT("装填自动弩塔（没箭了，弹仓 0/{0}，耐久 {1}/{2}）")),
			FText::AsNumber(MaxAmmo), FText::AsNumber(Durability),
			FText::AsNumber(MaxDurability));
	}
	if (bPowered)
	{
		return FText::Format(
			FText::FromString(TEXT("自动弩塔（警戒中，弹仓 {0}/{1}，耐久 {2}/{3}）")),
			FText::AsNumber(Ammo), FText::AsNumber(MaxAmmo),
			FText::AsNumber(Durability), FText::AsNumber(MaxDurability));
	}
	if (const ALDGenerator* Generator = LinkedGenerator.Get())
	{
		// 已连发电机但没电：明说原因，不假装在警戒
		return FText::Format(
			FText::FromString(Generator->GetTotalSupplyWatts() > 0.5f
				? TEXT("自动弩塔（超载断电，弹仓 {0}/{1}，耐久 {2}/{3}）")
				: TEXT("自动弩塔（发电机未启动，弹仓 {0}/{1}，耐久 {2}/{3}）")),
			FText::AsNumber(Ammo), FText::AsNumber(MaxAmmo),
			FText::AsNumber(Durability), FText::AsNumber(MaxDurability));
	}
	return FText::Format(
		FText::FromString(TEXT("自动弩塔（未连接发电机，弹仓 {0}/{1}，耐久 {2}/{3}）")),
		FText::AsNumber(Ammo), FText::AsNumber(MaxAmmo),
		FText::AsNumber(Durability), FText::AsNumber(MaxDurability));
}

float ALDAutoTurret::RepairTurret(float Amount)
{
	if (Amount <= 0.f)
	{
		return Health;
	}
	const bool bWasBroken = IsBroken();
	// 修理上限即抬升后的 MaxHealth；存量 Health 若已超上限
	// （旧路径直写增益耐久）先把上限抬到存量，修理不反扣。
	if (FMath::IsFinite(Health) && Health > MaxHealth)
	{
		MaxHealth = Health;
	}
	Health = FMath::Clamp(Health + Amount, 0.f, FMath::Max(MaxHealth, 1.f));
	if (bWasBroken && !IsBroken())
	{
		// 修好重新注册电力（损坏时已注销释放功率）；能否通电由
		// 发电机分配决定（超载/停机仍断电，不假成功）
		TryLinkToNearestGenerator();
		RefreshLinkRetryTimer();
		RefreshCombatTimers();
		RefreshVisual();
	}
	// 修理动了材料与耐久，标脏合并自动存（逐箭损耗不标脏，
	// 口径同电网围栏）
	ULDSaveSubsystem::MarkDirty(this);
	return Health;
}

void ALDAutoTurret::SyncDurability(float NewDurability, float DurabilityCeiling)
{
	const bool bWasBroken = IsBroken();
	// 上限只升不降：含增益的上限/耐久绝对值抬升 MaxHealth，
	// 不钳回构造上限；绝对值重复同步幂等，不叠乘。非有限
	// 入参不参与抬升，耐久按 0 处理（建造侧入参已按熟练度
	// 上限钳过）。
	if (FMath::IsFinite(DurabilityCeiling) && DurabilityCeiling > MaxHealth)
	{
		MaxHealth = DurabilityCeiling;
	}
	const float SafeDurability = FMath::IsFinite(NewDurability)
		? FMath::Max(NewDurability, 0.f) : 0.f;
	if (SafeDurability > MaxHealth)
	{
		MaxHealth = SafeDurability;
	}
	Health = FMath::Clamp(SafeDurability, 0.f, FMath::Max(MaxHealth, 1.f));
	if (!bWasBroken && IsBroken())
	{
		HandleBroken(/*bBroadcast=*/false);
	}
	else if (bWasBroken && !IsBroken())
	{
		TryLinkToNearestGenerator();
		RefreshLinkRetryTimer();
		RefreshCombatTimers();
		RefreshVisual();
	}
}

int32 ALDAutoTurret::LoadAmmo(int32 Amount)
{
	if (Amount <= 0)
	{
		return 0;
	}
	const int32 Loaded = FMath::Min(Amount, GetAmmoSpace());
	if (Loaded <= 0)
	{
		return 0; // 满仓：集成方据此不扣/退箭，不吞物
	}
	Ammo += Loaded;
	// 装填动了背包与弹仓，标脏合并自动存（逐箭消耗不标脏）
	ULDSaveSubsystem::MarkDirty(this);
	RefreshCombatTimers(); // 没箭停转状态解除（通电时恢复索敌）
	RefreshVisual();
	return Loaded;
}

void ALDAutoTurret::ResetTurretState()
{
	bSuppressPowerBroadcast = true;
	GetWorldTimerManager().ClearTimer(ScanTimer);
	GetWorldTimerManager().ClearTimer(AimTimer);
	HideAllTracers(); // 回收复用不带上一轮残留曳光
	CurrentTarget.Reset();
	MaxHealth = 220.f; // 回构造标准上限，增益不随池复用残留/叠乘
	Health = MaxHealth;
	Ammo = FMath::Clamp(InitialAmmo, 0, FMath::Max(MaxAmmo, 0));
	if (ALDGenerator* Generator = LinkedGenerator.Get())
	{
		LinkedGenerator.Reset();
		Generator->UnregisterConsumer(this);
	}
	bPowered = false;
	TryLinkToNearestGenerator();
	RefreshLinkRetryTimer();
	RefreshCombatTimers();
	RefreshVisual();
	bSuppressPowerBroadcast = false;
}

bool ALDAutoTurret::LinkToGenerator(ALDGenerator* Generator)
{
	if (!Generator || IsBroken() || bEndingPlay)
	{
		return false; // 损坏弩塔不占功率，修理后走 TryLink 重新注册
	}
	if (LinkedGenerator.Get() == Generator
		&& Generator->IsConsumerRegistered(this))
	{
		return true; // 已连同一台，幂等
	}
	if (ALDGenerator* OldGenerator = LinkedGenerator.Get())
	{
		LinkedGenerator.Reset();
		OldGenerator->UnregisterConsumer(this); // 断电回调在此发生
	}
	// 先落账连接再注册：注册触发的通电回调里查
	// IsLinkedToGenerator 已为 true；注册失败再清账
	LinkedGenerator = Generator;
	if (!Generator->RegisterConsumer(this))
	{
		LinkedGenerator.Reset();
		RefreshLinkRetryTimer();
		return false; // 超距等原因未连上，不假装
	}
	GetWorldTimerManager().ClearTimer(LinkRetryTimer);
	return true;
}

bool ALDAutoTurret::TryLinkToNearestGenerator()
{
	if (IsBroken() || bEndingPlay)
	{
		return false;
	}
	if (ALDGenerator* Current = LinkedGenerator.Get())
	{
		if (Current->IsConsumerRegistered(this))
		{
			return true;
		}
		LinkedGenerator.Reset(); // 账面连接已失效，清账重找
	}
	TArray<AActor*> GeneratorActors;
	UGameplayStatics::GetAllActorsOfClass(this,
		ALDGenerator::StaticClass(), GeneratorActors);
	ALDGenerator* Nearest = nullptr;
	float NearestDistSq = FMath::Square(FMath::Max(LinkSearchRadius, 0.f));
	for (AActor* Actor : GeneratorActors)
	{
		ALDGenerator* Candidate = Cast<ALDGenerator>(Actor);
		if (!Candidate)
		{
			continue;
		}
		const float DistSq = FVector::DistSquared2D(
			Candidate->GetActorLocation(), GetActorLocation());
		if (DistSq <= NearestDistSq)
		{
			NearestDistSq = DistSq;
			Nearest = Candidate;
		}
	}
	if (!Nearest)
	{
		return false; // 半径内无发电机：保持未连，靠重试/放置钩子
	}
	return LinkToGenerator(Nearest);
}

void ALDAutoTurret::OnPowerSupplyChanged(bool bNewPowered)
{
	if (bPowered == bNewPowered)
	{
		return; // 只在真翻转时动作（发电机保证，本地再兜底）
	}
	bPowered = bNewPowered;
	RefreshVisual();
	if (!bSuppressPowerBroadcast)
	{
		OnPowerChanged.Broadcast(this, bPowered);
	}
	// 通电恢复索敌（首拍错峰，见 RefreshCombatTimers）；断电停
	// 索敌瞄准、清目标（超载断电停转，不假装还在警戒）
	RefreshCombatTimers();
}

void ALDAutoTurret::OnPowerSourceLost()
{
	// 发电机被拆/销毁：清连接并低频重试找其他发电机（本塔也在
	// 销毁中时不启动定时器，见 RefreshLinkRetryTimer 守卫）
	LinkedGenerator.Reset();
	RefreshLinkRetryTimer();
}

FLDAutoTurretState ALDAutoTurret::ExportState() const
{
	FLDAutoTurretState Data;
	Data.TurretId = TurretId;
	Data.Durability = Health;
	Data.MaxDurability = FMath::IsFinite(MaxHealth) ? MaxHealth : 0.f;
	Data.Ammo = Ammo;
	return Data;
}

void ALDAutoTurret::ImportState(const FLDAutoTurretState& Data)
{
	// TurretId 以本塔配置/派生为准不被存档覆盖；读档恢复不广播
	// 事件（电力注册/注销照常，通电状态由发电机分配决定）
	bSuppressPowerBroadcast = true;
	// 先抬上限再恢复耐久（同电网围栏 ImportState 口径）：
	// 上限取存档 MaxDurability 与剩余耐久的较大者、只升
	// 不降，增益塔受损后读档不丢上限、旧档增益值不被钳掉、
	// 重复读档不叠乘；电力/索敌启停由 SyncDurability 按
	// 损坏状态翻转处理，标准塔上限恒等。
	SyncDurability(Data.Durability, Data.MaxDurability);
	Ammo = FMath::Clamp(Data.Ammo, 0, FMath::Max(MaxAmmo, 0));
	CurrentTarget.Reset();
	RefreshCombatTimers();
	RefreshVisual();
	bSuppressPowerBroadcast = false;
}

void ALDAutoTurret::RefreshCombatTimers()
{
	UWorld* World = GetWorld();
	if (!World || bEndingPlay || IsActorBeingDestroyed())
	{
		return;
	}
	FTimerManager& Timers = World->GetTimerManager();
	if (IsActive())
	{
		if (!Timers.IsTimerActive(ScanTimer))
		{
			// 首拍错峰：按 TurretId 哈希把各塔首扫摊开在一个扫描
			// 周期内，避免多塔同帧全图扫描（均衡档保帧）；之后
			// ScanTick 单拍自重排维持各自相位
			const float StaggerFrac =
				static_cast<float>(GetTypeHash(TurretId) % 100) / 100.f;
			const float FirstDelay = 0.1f + StaggerFrac * EffectiveScanInterval();
			Timers.SetTimer(ScanTimer, this, &ALDAutoTurret::ScanTick,
				FirstDelay, /*bLoop=*/false);
		}
	}
	else
	{
		Timers.ClearTimer(ScanTimer);
		Timers.ClearTimer(AimTimer);
		CurrentTarget.Reset();
	}
}

float ALDAutoTurret::EffectiveScanInterval() const
{
	// 多塔降频：在册塔 <=4 座用基础间隔，之后每多 4 座拉长一档
	// （封顶 3 倍）。扫描是全图 GetAllActorsOfClass，塔越多每塔
	// 扫得越稀，总扫描量近似恒定，均衡档不因堆塔掉帧。
	TArray<TWeakObjectPtr<ALDAutoTurret>>& Registry = TurretRegistry();
	Registry.RemoveAll(
		[](const TWeakObjectPtr<ALDAutoTurret>& Entry)
		{
			return !Entry.IsValid();
		});
	const int32 TurretCount = FMath::Max(Registry.Num(), 1);
	const float Scale = FMath::Clamp(
		1.f + static_cast<float>(TurretCount - 4) / 4.f, 1.f, 3.f);
	return FMath::Max(ScanIntervalSeconds, 0.5f) * Scale;
}

void ALDAutoTurret::ScanTick()
{
	if (!IsActive())
	{
		RefreshCombatTimers(); // 状态已变（断电/没箭/损坏）：停表
		return;
	}
	// 现目标仍可打就继续打（不每拍换目标抖动转头）
	if (!IsTargetValid(CurrentTarget.Get()))
	{
		CurrentTarget.Reset();
		// 全图扫感染者选目标：只认 ALDInfectedCharacter（含 Boss
		// 子类），玩家/NPC/动物/犬/游商天然不在此类内，不误伤。
		// 1Hz 低频扫描，候选数以刷怪上限计，手机可承受。
		TArray<AActor*> InfectedActors;
		UGameplayStatics::GetAllActorsOfClass(this,
			ALDInfectedCharacter::StaticClass(), InfectedActors);
		struct FTurretCandidate
		{
			AActor* Actor = nullptr;
			float Score = 0.f;
		};
		TArray<FTurretCandidate> Candidates;
		const FVector HeadLoc = GetHeadLocation();
		for (AActor* Actor : InfectedActors)
		{
			ALDInfectedCharacter* Infected = Cast<ALDInfectedCharacter>(Actor);
			if (!Infected || !Infected->Survival
				|| !Infected->Survival->IsAlive())
			{
				continue; // 已死/对象池回收待命体不打
			}
			const float Dist = FVector::Dist2D(
				Infected->GetActorLocation(), HeadLoc);
			if (Dist > RangeCm)
			{
				continue;
			}
			// 评分：以最近为主、残血略优先（满血系数 1.0、残血
			// 趋近 0.7），先补刀快死的防其贴脸，不为远处残血
			// 放过近处满血贴防线的
			FTurretCandidate Candidate;
			Candidate.Actor = Infected;
			Candidate.Score = Dist
				* (0.7f + 0.3f * TargetHealthFraction(Infected));
			Candidates.Add(Candidate);
		}
		Candidates.Sort(
			[](const FTurretCandidate& A, const FTurretCandidate& B)
			{
				return A.Score < B.Score;
			});
		// 按评分顺序验视线（墙后目标跳过），最多验 5 个防射线
		// 数量失控；全被挡则本拍无目标，下拍再扫
		const int32 CheckCount = FMath::Min(Candidates.Num(), 5);
		for (int32 Index = 0; Index < CheckCount; ++Index)
		{
			if (HasLineOfSight(Candidates[Index].Actor))
			{
				CurrentTarget = Candidates[Index].Actor;
				break;
			}
		}
	}
	// 有目标启动瞄准定时器（10Hz 转头+射击）；无目标只留扫描
	if (CurrentTarget.IsValid())
	{
		if (UWorld* World = GetWorld())
		{
			if (!World->GetTimerManager().IsTimerActive(AimTimer))
			{
				World->GetTimerManager().SetTimer(AimTimer, this,
					&ALDAutoTurret::AimTick, AimIntervalSeconds,
					/*bLoop=*/true);
			}
		}
	}
	// 单拍自重排下一扫（间隔随多塔降频动态算）
	if (UWorld* World = GetWorld())
	{
		World->GetTimerManager().SetTimer(ScanTimer, this,
			&ALDAutoTurret::ScanTick, EffectiveScanInterval(),
			/*bLoop=*/false);
	}
}

void ALDAutoTurret::AimTick()
{
	AActor* Target = CurrentTarget.Get();
	if (!IsActive() || !IsTargetValid(Target))
	{
		// 目标失效（死/回收/出射程/躲墙后）或塔停转：停瞄准，
		// 扫描定时器下一拍换目标（IsActive 为假时扫描也已停）
		CurrentTarget.Reset();
		GetWorldTimerManager().ClearTimer(AimTimer);
		return;
	}
	// 限速转头：期望朝向（塔头->目标胸口）与当前头朝向的角度
	// 差按 TurnRate 步进，不瞬间锁头
	const FVector HeadLoc = GetHeadLocation();
	const FVector AimPoint = Target->GetActorLocation() + FVector(0.f, 0.f, 40.f);
	const FRotator Desired = (AimPoint - HeadLoc).Rotation();
	const float CurrentYaw = GetActorRotation().Yaw
		+ (YawPivot ? YawPivot->GetRelativeRotation().Yaw : 0.f);
	const float CurrentPitch = PitchPivot
		? PitchPivot->GetRelativeRotation().Pitch : 0.f;
	const float DeltaYaw = FMath::FindDeltaAngleDegrees(CurrentYaw, Desired.Yaw);
	const float DeltaPitch = FMath::FindDeltaAngleDegrees(CurrentPitch, Desired.Pitch);
	const float MaxStep = FMath::Max(TurnRateDegPerSec, 1.f) * AimIntervalSeconds;
	if (YawPivot)
	{
		FRotator YawRot = YawPivot->GetRelativeRotation();
		YawRot.Yaw += FMath::Clamp(DeltaYaw, -MaxStep, MaxStep);
		YawPivot->SetRelativeRotation(YawRot);
	}
	if (PitchPivot)
	{
		FRotator PitchRot = PitchPivot->GetRelativeRotation();
		PitchRot.Pitch = FMath::Clamp(
			PitchRot.Pitch + FMath::Clamp(DeltaPitch, -MaxStep, MaxStep),
			-30.f, 45.f); // 俯仰限位，防弩身穿支柱/翻过头
		PitchPivot->SetRelativeRotation(PitchRot);
	}
	// 对准且射速冷却到才射（转头途中不射，省箭）
	if (FMath::Abs(DeltaYaw) > AimYawToleranceDeg
		|| FMath::Abs(DeltaPitch) > AimPitchToleranceDeg)
	{
		return;
	}
	UWorld* World = GetWorld();
	if (!World
		|| World->GetTimeSeconds() - LastFireTime
			< FMath::Max(FireIntervalSeconds, 0.2f))
	{
		return;
	}
	FireBolt(Target);
}

void ALDAutoTurret::FireBolt(AActor* Target)
{
	if (!Target || !IsActive())
	{
		return;
	}
	if (UWorld* World = GetWorld())
	{
		LastFireTime = World->GetTimeSeconds();
	}
	// 箭已离弦：先扣弹仓（实物消耗，见头文件与围栏口径区别）
	--Ammo;
	FLDDamageInfo Info;
	Info.BaseDamage = DamagePerBolt;
	Info.DamageType = ELDDamageType::Arrow; // 吃箭矢抗性，同弓
	Info.HitZone = ELDHitZone::Body; // 自动瞄躯干，不吃爆头倍率
	Info.StaggerPower = StaggerPowerPerBolt;
	Info.KnockbackImpulse = KnockbackPerBolt;
	Info.HitLocation = Target->GetActorLocation() + FVector(0.f, 0.f, 40.f);
	FVector Away = Target->GetActorLocation() - GetHeadLocation();
	Away.Z = 0.f;
	Info.HitDirection = Away.IsNearlyZero()
		? GetActorForwardVector() : Away.GetSafeNormal();
	Info.Instigator = this; // 塔射死不计玩家参与击杀（同陷阱）
	// 曳光端点在结算前捕获：枪口=待发箭箭尖处（PitchPivot
	// 本地 X=50、箭槽高 Z=12，与 BoltMesh 摆放对齐），命中点
	// =本箭 HitLocation。先捕获防目标被这一箭打死/对象池回收
	// 后位置变化让曳光指错地方；纯表现，不影响结算。
	const FVector MuzzleLocation = PitchPivot
		? PitchPivot->GetComponentTransform().TransformPosition(
			FVector(50.f, 0.f, 12.f))
		: GetHeadLocation();
	const FVector TracerHitLocation = Info.HitLocation;
	if (ULDDamageReceiverComponent* Receiver =
		Target->FindComponentByClass<ULDDamageReceiverComponent>())
	{
		Receiver->ApplyDamageInfo(Info);
	}
	else
	{
		ULDDamageReceiverComponent::ApplyDamageWithoutReceiver(Target, Info);
	}
	ShowTracer(MuzzleLocation, TracerHitLocation);
	OnFired.Broadcast(this, Target);
	// 每箭损耗耐久并镜像建造记录（逐箭不标脏，靠下一次存档
	// 捕获当刻值，同围栏口径）
	const float Loss = FMath::Min(DurabilityLossPerBolt, Health);
	Health = FMath::Max(0.f, Health - Loss);
	OnDurabilityChanged.Broadcast(this, Health, Loss);
	if (IsBroken())
	{
		HandleBroken(/*bBroadcast=*/true);
		return;
	}
	if (Ammo <= 0)
	{
		// 射空停转待装填（指示灯转黄，提示文案明说没箭）
		RefreshCombatTimers();
		RefreshVisual();
	}
}

void ALDAutoTurret::ShowTracer(const FVector& MuzzleLocation,
	const FVector& HitLocation)
{
	// 按画质档取存活/粗细，热降级静默减弱（不弹窗，同全工程
	// 口径）：1 级存活×0.75，2 级存活×0.5+粗细×0.8，3 级直接
	// 不显示——发烫时先砍纯表现。只在开火时查一次静态档位，
	// 无常驻开销。
	float LifetimeSeconds = TracerLifetimeBalancedSeconds;
	float ThicknessCm = TracerThicknessBalancedCm;
	switch (ULDQualitySettings::GetCurrentTier())
	{
	case ELDQualityTier::Smooth:
		LifetimeSeconds = TracerLifetimeSmoothSeconds;
		ThicknessCm = TracerThicknessSmoothCm;
		break;
	case ELDQualityTier::Extreme:
		LifetimeSeconds = TracerLifetimeExtremeSeconds;
		ThicknessCm = TracerThicknessExtremeCm;
		break;
	case ELDQualityTier::Balanced:
	default:
		break;
	}
	const int32 ThermalStep = ULDQualitySettings::GetThermalStep();
	if (ThermalStep >= 3)
	{
		return;
	}
	if (ThermalStep == 2)
	{
		LifetimeSeconds *= 0.5f;
		ThicknessCm *= 0.8f;
	}
	else if (ThermalStep == 1)
	{
		LifetimeSeconds *= 0.75f;
	}

	UWorld* World = GetWorld();
	if (!World || TracerMeshes.IsEmpty())
	{
		return;
	}
	const FVector Delta = HitLocation - MuzzleLocation;
	const float LengthCm = Delta.Size();
	if (LengthCm < 1.f)
	{
		return; // 枪口贴脸命中：曳光无长度可画，跳过不报错
	}
	// 轮转复用一格（池满覆盖最旧）；复用前清其旧回收定时器，
	// 防旧定时器把新曳光提前隐藏
	const int32 Index = NextTracerIndex % TracerMeshes.Num();
	NextTracerIndex = (Index + 1) % TracerMeshes.Num();
	UStaticMeshComponent* Tracer = TracerMeshes[Index];
	if (!Tracer || !Tracer->GetStaticMesh())
	{
		return; // 基础圆柱加载失败时静默无曳光，数值照常运转
	}
	FTimerManager& Timers = World->GetTimerManager();
	Timers.ClearTimer(TracerTimers[Index]);
	// 细圆柱拉伸对齐：基础圆柱高 100cm 沿本地 Z、径 100cm，
	// 故 Z 缩放=长度/100、X/Y 缩放=直径/100；世界变换一次
	// 落位（中点+Z 轴转到射向），显示期间不再更新（无 Tick）
	const float ThicknessScale = ThicknessCm / 100.f;
	Tracer->SetWorldLocation((MuzzleLocation + HitLocation) * 0.5f);
	Tracer->SetWorldRotation(
		FQuat::FindBetweenVectors(FVector::UpVector, Delta / LengthCm));
	Tracer->SetWorldScale3D(
		FVector(ThicknessScale, ThicknessScale, LengthCm / 100.f));
	Tracer->SetVisibility(true);
	// 定时器回收隐藏（带下标参数的委托，弱引用本塔：塔销毁
	// 时 EndPlay 已清表，此处再兜底不悬空回调）
	FTimerDelegate HideDelegate = FTimerDelegate::CreateUObject(
		this, &ALDAutoTurret::HideTracer, Index);
	Timers.SetTimer(TracerTimers[Index], HideDelegate,
		LifetimeSeconds, /*bLoop=*/false);
}

void ALDAutoTurret::HideTracer(int32 Index)
{
	if (TracerMeshes.IsValidIndex(Index) && TracerMeshes[Index])
	{
		TracerMeshes[Index]->SetVisibility(false);
	}
}

void ALDAutoTurret::HideAllTracers()
{
	if (UWorld* World = GetWorld())
	{
		for (FTimerHandle& Timer : TracerTimers)
		{
			World->GetTimerManager().ClearTimer(Timer);
		}
	}
	for (UStaticMeshComponent* Tracer : TracerMeshes)
	{
		if (Tracer)
		{
			Tracer->SetVisibility(false);
		}
	}
	NextTracerIndex = 0;
}

bool ALDAutoTurret::IsTargetValid(AActor* Target) const
{
	// 只打感染者：类型过滤一处定死，玩家/NPC/动物/犬/游商
	// 永远进不了目标（扫描与校验共用此口径）
	ALDInfectedCharacter* Infected = Cast<ALDInfectedCharacter>(Target);
	if (!Infected || !Infected->Survival || !Infected->Survival->IsAlive())
	{
		return false; // 已销毁/已死/对象池回收待命
	}
	if (FVector::Dist2D(Infected->GetActorLocation(), GetHeadLocation())
		> RangeCm)
	{
		return false;
	}
	return HasLineOfSight(Infected);
}

bool ALDAutoTurret::HasLineOfSight(AActor* Target) const
{
	UWorld* World = GetWorld();
	if (!World || !Target)
	{
		return false;
	}
	const FVector Start = GetHeadLocation();
	const FVector End = Target->GetActorLocation() + FVector(0.f, 0.f, 40.f);
	FCollisionQueryParams Params;
	Params.AddIgnoredActor(this); // 不被自己的 HitBox/部件挡
	FHitResult Hit;
	if (!World->LineTraceSingleByChannel(Hit, Start, End,
		ECC_Visibility, Params))
	{
		return true; // 无遮挡（目标胶囊不挡 Visibility 时走此路）
	}
	if (Hit.GetActor() == Target)
	{
		return true;
	}
	// 命中物在目标身前 60cm 以上才算遮挡（目标半径余量，防
	// 射线擦到目标身后墙面误判被挡）
	return Hit.Distance >= FVector::Dist(Start, End) - 60.f;
}

float ALDAutoTurret::TargetHealthFraction(AActor* Target)
{
	if (const ULDDamageReceiverComponent* Receiver = Target
		? Target->FindComponentByClass<ULDDamageReceiverComponent>()
		: nullptr)
	{
		return FMath::Clamp(Receiver->GetHealthFraction(), 0.f, 1.f);
	}
	if (const ALDInfectedCharacter* Infected =
		Cast<ALDInfectedCharacter>(Target))
	{
		if (Infected->Survival && Infected->Survival->MaxHealth > 0.f)
		{
			return FMath::Clamp(
				Infected->Survival->Health / Infected->Survival->MaxHealth,
				0.f, 1.f);
		}
	}
	return 1.f;
}

FVector ALDAutoTurret::GetHeadLocation() const
{
	return YawPivot ? YawPivot->GetComponentLocation()
		: GetActorLocation() + FVector(0.f, 0.f, 155.f);
}

void ALDAutoTurret::HandleBroken(bool bBroadcast)
{
	GetWorldTimerManager().ClearTimer(ScanTimer);
	GetWorldTimerManager().ClearTimer(AimTimer);
	CurrentTarget.Reset();
	// 注销电力释放 40W 给其他设备（发电机重新分配，可能恢复
	// 此前被超载断电的低优先级设备）；注销触发的断电回调会把
	// bPowered 落账为 false 并刷视觉
	if (ALDGenerator* Generator = LinkedGenerator.Get())
	{
		LinkedGenerator.Reset();
		Generator->UnregisterConsumer(this);
	}
	bPowered = false;
	RefreshVisual();
	if (bBroadcast)
	{
		// 损坏是关键状态变化，标脏合并自动存（逐箭损耗不标脏）
		ULDSaveSubsystem::MarkDirty(this);
		OnTurretBroken.Broadcast(this);
	}
}

void ALDAutoTurret::LinkRetryCheck()
{
	if (LinkedGenerator.IsValid() || IsBroken() || bEndingPlay)
	{
		GetWorldTimerManager().ClearTimer(LinkRetryTimer);
		return;
	}
	TryLinkToNearestGenerator();
	RefreshLinkRetryTimer();
}

void ALDAutoTurret::RefreshLinkRetryTimer()
{
	UWorld* World = GetWorld();
	if (!World || bEndingPlay || IsActorBeingDestroyed())
	{
		return;
	}
	if (bAutoLinkRetry && !LinkedGenerator.IsValid() && !IsBroken())
	{
		if (!World->GetTimerManager().IsTimerActive(LinkRetryTimer))
		{
			World->GetTimerManager().SetTimer(LinkRetryTimer, this,
				&ALDAutoTurret::LinkRetryCheck,
				LinkRetryIntervalSeconds, /*bLoop=*/true);
		}
	}
	else
	{
		World->GetTimerManager().ClearTimer(LinkRetryTimer);
	}
}

void ALDAutoTurret::EnsureVisuals()
{
	// 底座：继承 Mesh 未指定网格时套混凝土块（约 90x90x40cm）；
	// 蓝图已指定正式网格不覆盖
	if (Mesh && !Mesh->GetStaticMesh())
	{
		if (UStaticMesh* Cube = LoadObject<UStaticMesh>(
			nullptr, TEXT("/Engine/BasicShapes/Cube.Cube")))
		{
			Mesh->SetStaticMesh(Cube);
			Mesh->SetRelativeScale3D(FVector(0.9f, 0.9f, 0.4f));
			Mesh->SetRelativeLocation(FVector(0.f, 0.f, 20.f));
			ApplyPlaceholderTint(BaseTintMaterial, Mesh, BaseColor());
		}
	}
	// 支柱/弩身/弩臂/待发箭/指示灯/弹药箱：引擎基础形拼装。
	// 蓝图已给组件指定网格时不覆盖（只补缺失的）；加载失败
	// 静默（数值照常运转）。
	UStaticMesh* Cube = LoadObject<UStaticMesh>(
		nullptr, TEXT("/Engine/BasicShapes/Cube.Cube"));
	UStaticMesh* Cylinder = LoadObject<UStaticMesh>(
		nullptr, TEXT("/Engine/BasicShapes/Cylinder.Cylinder"));
	UStaticMesh* Sphere = LoadObject<UStaticMesh>(
		nullptr, TEXT("/Engine/BasicShapes/Sphere.Sphere"));
	if (PedestalMesh && !PedestalMesh->GetStaticMesh() && Cylinder)
	{
		PedestalMesh->SetStaticMesh(Cylinder);
		// 支柱约径 35cm、高 110cm，立在底座上托转头（顶约 150cm）
		PedestalMesh->SetRelativeScale3D(FVector(0.35f, 0.35f, 1.1f));
		PedestalMesh->SetRelativeLocation(FVector(0.f, 0.f, 95.f));
		ApplyPlaceholderTint(PedestalTintMaterial, PedestalMesh,
			PedestalColor());
	}
	if (AmmoCrateMesh && !AmmoCrateMesh->GetStaticMesh() && Cube)
	{
		AmmoCrateMesh->SetStaticMesh(Cube);
		// 弹药箱约 55x40x35cm，靠底座侧边（装填点视觉锚）
		AmmoCrateMesh->SetRelativeScale3D(FVector(0.55f, 0.4f, 0.35f));
		AmmoCrateMesh->SetRelativeLocation(FVector(-10.f, 68.f, 17.5f));
		ApplyPlaceholderTint(CrateTintMaterial, AmmoCrateMesh, WoodColor());
	}
	if (BodyMesh && !BodyMesh->GetStaticMesh() && Cube)
	{
		BodyMesh->SetStaticMesh(Cube);
		// 弩身约 85cm 长木槽，沿本地 X（射向），略前探
		BodyMesh->SetRelativeScale3D(FVector(0.85f, 0.22f, 0.18f));
		BodyMesh->SetRelativeLocation(FVector(10.f, 0.f, 0.f));
		ApplyPlaceholderTint(BodyTintMaterial, BodyMesh, WoodColor());
	}
	auto SetupArm = [this, Cube](UStaticMeshComponent* Arm, float Y,
		float Yaw, UMaterialInstanceDynamic*& TintMaterial)
	{
		if (Arm && !Arm->GetStaticMesh() && Cube)
		{
			Arm->SetStaticMesh(Cube);
			// 弩臂约 65cm 长，横置弩身前端并向后掠（末世拼装感）
			Arm->SetRelativeScale3D(FVector(0.08f, 0.65f, 0.06f));
			Arm->SetRelativeLocation(FVector(38.f, Y, 0.f));
			Arm->SetRelativeRotation(FRotator(0.f, Yaw, 0.f));
			ApplyPlaceholderTint(TintMaterial, Arm, ArmColor());
		}
	};
	SetupArm(ArmMeshL, -32.f, 25.f, ArmTintMaterialL);
	SetupArm(ArmMeshR, 32.f, -25.f, ArmTintMaterialR);
	if (BoltMesh && !BoltMesh->GetStaticMesh() && Cylinder)
	{
		BoltMesh->SetStaticMesh(Cylinder);
		// 待发箭约 70cm 长细杆，躺弩槽上沿射向（圆柱轴转到 X）
		BoltMesh->SetRelativeScale3D(FVector(0.025f, 0.025f, 0.7f));
		BoltMesh->SetRelativeLocation(FVector(15.f, 0.f, 12.f));
		BoltMesh->SetRelativeRotation(FRotator(90.f, 0.f, 0.f));
		ApplyPlaceholderTint(BoltTintMaterial, BoltMesh, BoltColor());
	}
	if (LampMesh && !LampMesh->GetStaticMesh() && Sphere)
	{
		LampMesh->SetStaticMesh(Sphere);
		// 指示灯：转头后部小球，径约 9cm（颜色见 RefreshVisual）
		LampMesh->SetRelativeScale3D(FVector(0.09f));
		LampMesh->SetRelativeLocation(FVector(-28.f, 0.f, 22.f));
	}
	// 曳光池：每格套基础圆柱+暖黄染色（MID 每格建一次缓存，
	// 开火时只改变换/可见性，不新建材质）。保持隐藏待复用；
	// 圆柱加载失败则该格 ShowTracer 静默跳过。
	for (int32 Index = 0; Index < TracerMeshes.Num(); ++Index)
	{
		UStaticMeshComponent* Tracer = TracerMeshes[Index];
		if (Tracer && !Tracer->GetStaticMesh() && Cylinder)
		{
			Tracer->SetStaticMesh(Cylinder);
			if (TracerTintMaterials.IsValidIndex(Index))
			{
				ApplyPlaceholderTint(TracerTintMaterials[Index],
					Tracer, TracerColor());
			}
		}
	}
}

void ALDAutoTurret::RefreshVisual()
{
	// 指示灯是状态信号：通电有箭绿、通电没箭黄、断电/损坏暗红。
	// 只在状态翻转/读档恢复时调用，不每拍改材质（手机口径）
	const FLinearColor LampColor = IsBroken() || !bPowered
		? LampOffColor()
		: (Ammo > 0 ? LampOnColor() : LampEmptyColor());
	ApplyPlaceholderTint(LampTintMaterial, LampMesh, LampColor);
}

void ALDAutoTurret::ApplyPlaceholderTint(UMaterialInstanceDynamic*& Mid,
	UPrimitiveComponent* MeshComp, const FLinearColor& Color)
{
	if (!MeshComp)
	{
		return;
	}
	if (!Mid)
	{
		// 基础形自带 BasicShapeMaterial（Color 参数）；MID 只建
		// 一次缓存复用，后续只改参数，不每拍新建材质（手机内存）
		Mid = MeshComp->CreateDynamicMaterialInstance(0);
	}
	if (Mid)
	{
		// 同名参数全写：BasicShapeMaterial 认 Color，带
		// BaseColor/Tint 参数的母材质也生效，无同名参数则无-op
		// （与 LDElectricFence 占位色调同口径）
		Mid->SetVectorParameterValue(TEXT("Color"), Color);
		Mid->SetVectorParameterValue(TEXT("BaseColor"), Color);
		Mid->SetVectorParameterValue(TEXT("Tint"), Color);
	}
}

#include "World/LDWaterVolume.h"
#include "Components/BoxComponent.h"
#include "Components/CapsuleComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/StaticMesh.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "GameFramework/Pawn.h"
#include "Kismet/GameplayStatics.h"
#include "LDInfectedCharacter.h"
#include "LDPlayerCharacter.h"
#include "LDQualitySettings.h"
#include "LDSurvivalComponent.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "Materials/MaterialInterface.h"
#include "UObject/ConstructorHelpers.h"
#include "World/LDCampfire.h"

DEFINE_LOG_CATEGORY_STATIC(LogLDWaterVolume, Log, All);

namespace
{
// 共享涉水状态（理由见头文件类注释「多水域重叠/相邻」）：
// 玩家分档/湿身与感染者减速都是全局量，浅/深两盒边界相接时
// 按一份状态结算，不双份扣体力、不叠乘减速。驱动水域负责
// 低频结算拍与广播，驱动卸载/玩家离盒时移交仍在盒内的水域。
struct FPlayerWaterState
{
	TSet<TWeakObjectPtr<ALDWaterVolume>> Volumes;
	TWeakObjectPtr<ALDWaterVolume> Driver;
	ELDWadingDepth Depth = ELDWadingDepth::None;
	bool bWet = false;
	float WetRemainingSeconds = 0.f;
	// 湿身篝火缓存（湿身开始时查一次、之后低频刷新，见
	// UpdateWetState；不每拍全图扫描）
	TArray<TWeakObjectPtr<ALDCampfire>> CachedCampfires;
	float CampfireCacheAgeSeconds = 0.f;
	float LastSplashTimeSeconds = -100.f;
};

struct FInfectedWaterState
{
	TSet<TWeakObjectPtr<ALDWaterVolume>> Volumes;
	TWeakObjectPtr<ALDWaterVolume> Driver;
	// 减速恢复口径同 LDSpikeTrap：只恢复自己设下的值，
	// 外部改速（种类灌入/Boss 阶段）以外部为准重新打折
	float BaseSpeed = 0.f;
	float AppliedSpeed = 0.f;
	bool bSlowed = false;
};

TMap<TWeakObjectPtr<ALDPlayerCharacter>, FPlayerWaterState> GPlayerStates;
TMap<TWeakObjectPtr<ALDInfectedCharacter>, FInfectedWaterState> GInfectedStates;
TWeakObjectPtr<UWorld> GWaterWorld;

// 共享状态按 World 归属：PIE 重开/切图后旧 World 的登记
// 全部作废（弱引用本也会失效，清表防旧条目占位串状态）
void EnsureSharedWorld(UWorld* World)
{
	if (World && GWaterWorld.Get() != World)
	{
		GPlayerStates.Reset();
		GInfectedStates.Reset();
		GWaterWorld = TWeakObjectPtr<UWorld>(World);
	}
}

// 从登记集合里挑一个仍有效的驱动水域（优先当前驱动）
ALDWaterVolume* PickDriver(
	const TSet<TWeakObjectPtr<ALDWaterVolume>>& Volumes,
	ALDWaterVolume* Preferred)
{
	if (Preferred && Volumes.Contains(TWeakObjectPtr<ALDWaterVolume>(Preferred)))
	{
		return Preferred;
	}
	for (const TWeakObjectPtr<ALDWaterVolume>& Weak : Volumes)
	{
		if (ALDWaterVolume* Volume = Weak.Get())
		{
			return Volume;
		}
	}
	return nullptr;
}
} // namespace

ALDWaterVolume::ALDWaterVolume()
{
	PrimaryActorTick.bCanEverTick = false; // 手机架构：overlap + 低频定时器，不开 Tick

	TriggerBox = CreateDefaultSubobject<UBoxComponent>(TEXT("TriggerBox"));
	TriggerBox->InitBoxExtent(BoxExtent);
	// Trigger 配置：QueryOnly、与 Pawn 重叠、不挡移动不做物理
	// 模拟（与 ALDReachTrigger 一致）
	TriggerBox->SetCollisionProfileName(TEXT("Trigger"));
	TriggerBox->SetGenerateOverlapEvents(true);
	TriggerBox->SetCastShadow(false);
	RootComponent = TriggerBox;

	// 水面网格：引擎 Plane（100x100cm，面朝 +Z）按盒顶面
	// 缩放（SyncWaterSurfaceTransform），首包零新增网格资产。
	// 无碰撞/不重叠/不投阴影/不作遮挡体：不挡移动与触摸、
	// 不进阴影图。构造时默认隐藏，BeginPlay 材质解析成功
	// 才显示（ResolveWaterSurface）——编辑器与材质全失败时
	// 不出现默认材质白平面（同辐射区半透明壳口径）。
	static ConstructorHelpers::FObjectFinder<UStaticMesh> PlaneMesh(
		TEXT("/Engine/BasicShapes/Plane.Plane"));
	WaterSurfaceMesh = CreateDefaultSubobject<UStaticMeshComponent>(
		TEXT("WaterSurfaceMesh"));
	WaterSurfaceMesh->SetupAttachment(TriggerBox);
	if (PlaneMesh.Succeeded())
	{
		WaterSurfaceMesh->SetStaticMesh(PlaneMesh.Object);
	}
	WaterSurfaceMesh->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	WaterSurfaceMesh->SetGenerateOverlapEvents(false);
	WaterSurfaceMesh->SetCastShadow(false);
	WaterSurfaceMesh->bUseAsOccluder = false;
	WaterSurfaceMesh->TranslucencySortPriority = 0;
	WaterSurfaceMesh->SetVisibility(false);

	// 微光层：同 Plane，位置/内缩在 SyncWaterSurfaceTransform，
	// 半透明排序在基础水面之后（先画基础、后叠微光）
	WaterSurfaceSheenMesh = CreateDefaultSubobject<UStaticMeshComponent>(
		TEXT("WaterSurfaceSheenMesh"));
	WaterSurfaceSheenMesh->SetupAttachment(TriggerBox);
	if (PlaneMesh.Succeeded())
	{
		WaterSurfaceSheenMesh->SetStaticMesh(PlaneMesh.Object);
	}
	WaterSurfaceSheenMesh->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	WaterSurfaceSheenMesh->SetGenerateOverlapEvents(false);
	WaterSurfaceSheenMesh->SetCastShadow(false);
	WaterSurfaceSheenMesh->bUseAsOccluder = false;
	WaterSurfaceSheenMesh->TranslucencySortPriority = 1;
	WaterSurfaceSheenMesh->SetVisibility(false);

	SyncWaterSurfaceTransform();
}

void ALDWaterVolume::SyncWaterSurfaceTransform()
{
	// 基础水面与盒顶面严格对齐：相对位置 Z=+盒半高（盒顶=
	// 水面线），XY 按盒半尺寸缩放（Plane 原始 100cm 见方）。
	// Actor 整体缩放时相对变换随根缩放，水面仍贴盒顶；
	// 盒不要旋转的口径不变（旋转后水面随盒倾斜、水深判定
	// 同样失效）。微光层高 2cm、XY 内缩 2%，防与基础水面
	// 边缘重叠闪烁。BoxExtent 被配成非正值时钳到最小可见
	// 尺寸，不生成零缩放平面。
	const FVector SafeExtent = BoxExtent.ComponentMax(FVector(10.f, 10.f, 1.f));
	if (WaterSurfaceMesh)
	{
		WaterSurfaceMesh->SetRelativeLocation(
			FVector(0.f, 0.f, SafeExtent.Z));
		WaterSurfaceMesh->SetRelativeRotation(FRotator::ZeroRotator);
		WaterSurfaceMesh->SetRelativeScale3D(FVector(
			SafeExtent.X * 2.f / 100.f, SafeExtent.Y * 2.f / 100.f, 1.f));
	}
	if (WaterSurfaceSheenMesh)
	{
		WaterSurfaceSheenMesh->SetRelativeLocation(
			FVector(0.f, 0.f, SafeExtent.Z + 2.f));
		WaterSurfaceSheenMesh->SetRelativeRotation(FRotator::ZeroRotator);
		WaterSurfaceSheenMesh->SetRelativeScale3D(FVector(
			SafeExtent.X * 2.f * 0.98f / 100.f,
			SafeExtent.Y * 2.f * 0.98f / 100.f, 1.f));
	}
}

void ALDWaterVolume::OnConstruction(const FTransform& Transform)
{
	Super::OnConstruction(Transform);
	if (TriggerBox)
	{
		TriggerBox->SetBoxExtent(BoxExtent);
	}
	// 编辑器里改盒半尺寸后水面随盒顶同步（水面本身在
	// BeginPlay 才显示，编辑器靠盒线框摆位，见类注释）
	SyncWaterSurfaceTransform();
}

void ALDWaterVolume::BeginPlay()
{
	Super::BeginPlay();
	EnsureSharedWorld(GetWorld());
	if (WaterId.IsNone())
	{
		UE_LOG(LogLDWaterVolume, Warning,
			TEXT("水域 %s 的 WaterId 为空，摆放/校验脚本认领不了，"
				"请在关卡里填唯一 WaterId（如 Water_River_Shallow）。"),
			*GetName());
	}
	// 水面材质解析/显示（与触发盒独立：盒异常时水面仍按
	// BoxExtent 呈现，不连带消失）
	ResolveWaterSurface();
	if (!TriggerBox)
	{
		return;
	}
	TriggerBox->OnComponentBeginOverlap.AddDynamic(
		this, &ALDWaterVolume::HandleTriggerBeginOverlap);
	TriggerBox->OnComponentEndOverlap.AddDynamic(
		this, &ALDWaterVolume::HandleTriggerEndOverlap);
	// 开局/读档就站在水里时不会有新的 BeginOverlap，一次性
	// 补查登记（与 ALDReachTrigger 同口径）
	TArray<AActor*> Overlapping;
	TriggerBox->GetOverlappingActors(Overlapping,
		ALDPlayerCharacter::StaticClass());
	for (AActor* Actor : Overlapping)
	{
		if (ALDPlayerCharacter* Player = Cast<ALDPlayerCharacter>(Actor))
		{
			RegisterPlayer(Player);
		}
	}
	Overlapping.Reset();
	TriggerBox->GetOverlappingActors(Overlapping,
		ALDInfectedCharacter::StaticClass());
	for (AActor* Actor : Overlapping)
	{
		if (ALDInfectedCharacter* Infected = Cast<ALDInfectedCharacter>(Actor))
		{
			RegisterInfected(Infected);
		}
	}
}

void ALDWaterVolume::EndPlay(const EEndPlayReason::Type EndPlayReason)
{
	// 流式卸载/销毁：占用者正常注销——玩家恢复移速（最后
	// 一片水域卸载时）、感染者恢复速度；湿身由本水域驱动时
	// 直接取消不广播（关卡正在卸载，HUD 可能已先走；玩家
	// 下次出水会重新湿身）。拷贝一份再遍历，注销会改本表。
	const TArray<TWeakObjectPtr<ALDPlayerCharacter>> Players =
		InsidePlayers.Array();
	for (const TWeakObjectPtr<ALDPlayerCharacter>& Weak : Players)
	{
		if (ALDPlayerCharacter* Player = Weak.Get())
		{
			UnregisterPlayer(Player, /*bFromEndPlay=*/true);
		}
	}
	InsidePlayers.Reset();
	const TArray<TWeakObjectPtr<ALDInfectedCharacter>> InfectedList =
		InsideInfected.Array();
	for (const TWeakObjectPtr<ALDInfectedCharacter>& Weak : InfectedList)
	{
		if (ALDInfectedCharacter* Infected = Weak.Get())
		{
			UnregisterInfected(Infected);
		}
	}
	InsideInfected.Reset();
	// 本水域若是某玩家湿身驱动（玩家已不在盒内），湿身取消
	for (auto It = GPlayerStates.CreateIterator(); It; ++It)
	{
		FPlayerWaterState& State = It.Value();
		if (State.Driver.Get() == this && State.Volumes.IsEmpty())
		{
			It.RemoveCurrent();
		}
	}
	if (UWorld* World = GetWorld())
	{
		World->GetTimerManager().ClearTimer(UpdateTimer);
		World->GetTimerManager().ClearTimer(SurfacePollTimer);
	}
	Super::EndPlay(EndPlayReason);
}

float ALDWaterVolume::GetWaterSurfaceZ() const
{
	// 盒顶 = 水面线（盒不要旋转，见头文件类注释）
	return TriggerBox
		? TriggerBox->GetComponentLocation().Z
			+ TriggerBox->GetScaledBoxExtent().Z
		: GetActorLocation().Z + BoxExtent.Z;
}

float ALDWaterVolume::GetDepthCmForActor(AActor* Actor) const
{
	if (!Actor)
	{
		return 0.f;
	}
	float FeetZ = Actor->GetActorLocation().Z;
	if (const ACharacter* Character = Cast<ACharacter>(Actor))
	{
		if (const UCapsuleComponent* Capsule =
			Character->GetCapsuleComponent())
		{
			FeetZ -= Capsule->GetScaledCapsuleHalfHeight();
		}
	}
	return GetWaterSurfaceZ() - FeetZ;
}

ELDWadingDepth ALDWaterVolume::GetPlayerWadingDepth(AActor* Player)
{
	ALDPlayerCharacter* Character = Cast<ALDPlayerCharacter>(Player);
	if (!Character || GWaterWorld.Get() != Character->GetWorld())
	{
		return ELDWadingDepth::None;
	}
	const FPlayerWaterState* State = GPlayerStates.Find(TWeakObjectPtr<ALDPlayerCharacter>(Character));
	return State ? State->Depth : ELDWadingDepth::None;
}

float ALDWaterVolume::GetPlayerWetRemainingSeconds(AActor* Player)
{
	ALDPlayerCharacter* Character = Cast<ALDPlayerCharacter>(Player);
	if (!Character || GWaterWorld.Get() != Character->GetWorld())
	{
		return 0.f;
	}
	const FPlayerWaterState* State = GPlayerStates.Find(TWeakObjectPtr<ALDPlayerCharacter>(Character));
	return (State && State->bWet) ? State->WetRemainingSeconds : 0.f;
}

void ALDWaterVolume::HandleTriggerBeginOverlap(
	UPrimitiveComponent* /*OverlappedComponent*/, AActor* OtherActor,
	UPrimitiveComponent* /*OtherComp*/, int32 /*OtherBodyIndex*/,
	bool /*bFromSweep*/, const FHitResult& /*SweepResult*/)
{
	// 只认主角 + 感染者，NPC/伙伴犬/动物/摩托不触发
	if (ALDPlayerCharacter* Player = Cast<ALDPlayerCharacter>(OtherActor))
	{
		RegisterPlayer(Player);
	}
	else if (ALDInfectedCharacter* Infected =
		Cast<ALDInfectedCharacter>(OtherActor))
	{
		RegisterInfected(Infected);
	}
}

void ALDWaterVolume::HandleTriggerEndOverlap(
	UPrimitiveComponent* /*OverlappedComponent*/, AActor* OtherActor,
	UPrimitiveComponent* /*OtherComp*/, int32 /*OtherBodyIndex*/)
{
	// 多个碰撞组件先后离盒时仍有组件在盒内就不算离开
	// （与 ALDReachTrigger 同口径，防边界抖动反复进出）
	if (TriggerBox && TriggerBox->IsOverlappingActor(OtherActor))
	{
		return;
	}
	if (ALDPlayerCharacter* Player = Cast<ALDPlayerCharacter>(OtherActor))
	{
		UnregisterPlayer(Player, /*bFromEndPlay=*/false);
	}
	else if (ALDInfectedCharacter* Infected =
		Cast<ALDInfectedCharacter>(OtherActor))
	{
		UnregisterInfected(Infected);
	}
}

void ALDWaterVolume::RegisterPlayer(ALDPlayerCharacter* Player)
{
	if (!Player)
	{
		return;
	}
	EnsureSharedWorld(GetWorld());
	InsidePlayers.Add(TWeakObjectPtr<ALDPlayerCharacter>(Player));
	FPlayerWaterState& State = GPlayerStates.FindOrAdd(TWeakObjectPtr<ALDPlayerCharacter>(Player));
	const bool bWasWet = State.bWet;
	State.Volumes.Add(TWeakObjectPtr<ALDWaterVolume>(this));
	ALDWaterVolume* NewDriver = PickDriver(State.Volumes, State.Driver.Get());
	State.Driver = TWeakObjectPtr<ALDWaterVolume>(NewDriver);
	if (bWasWet)
	{
		// 湿身中再入水：湿身取消，出水后重新计时（见类注释）
		State.bWet = false;
		State.WetRemainingSeconds = 0.f;
		OnPlayerWetChanged.Broadcast(Player, false, 0.f);
	}
	// 立即结算一拍：入水当刻移速/分档就生效，不等定时器首拍
	if (NewDriver == this)
	{
		UpdateOccupants();
	}
	EnsureUpdateTimer();
}

void ALDWaterVolume::UnregisterPlayer(ALDPlayerCharacter* Player,
	bool bFromEndPlay)
{
	if (!Player)
	{
		return;
	}
	InsidePlayers.Remove(TWeakObjectPtr<ALDPlayerCharacter>(Player));
	FPlayerWaterState* StatePtr = GPlayerStates.Find(TWeakObjectPtr<ALDPlayerCharacter>(Player));
	if (!StatePtr)
	{
		MaybeStopUpdateTimer();
		return;
	}
	FPlayerWaterState& State = *StatePtr;
	State.Volumes.Remove(TWeakObjectPtr<ALDWaterVolume>(this));
	if (!State.Volumes.IsEmpty())
	{
		// 还在其它水域（浅/深跨界）：驱动移交，状态不断
		ALDWaterVolume* NewDriver =
			PickDriver(State.Volumes, State.Driver.Get());
		const bool bDriverChanged = State.Driver.Get() != NewDriver;
		State.Driver = TWeakObjectPtr<ALDWaterVolume>(NewDriver);
		if (bDriverChanged && NewDriver)
		{
			NewDriver->EnsureUpdateTimer();
		}
		MaybeStopUpdateTimer();
		return;
	}
	// 离开全部水域：恢复移速、分档回 None 并广播
	const ELDWadingDepth OldDepth = State.Depth;
	State.Depth = ELDWadingDepth::None;
	Player->SetWadingSpeedMultiplier(1.f);
	if (OldDepth != ELDWadingDepth::None)
	{
		OnPlayerWadingChanged.Broadcast(Player, OldDepth,
			ELDWadingDepth::None, 0.f);
		OnWaterSplash.Broadcast(Player, OldDepth, /*bEntering=*/false);
	}
	if (bFromEndPlay || WetDurationSeconds <= 0.f)
	{
		// 水域卸载不启动湿身（驱动实例没了）；湿身时长配 0
		// 表示关湿身。两种情况状态条目直接清掉。
		GPlayerStates.Remove(TWeakObjectPtr<ALDPlayerCharacter>(Player));
		MaybeStopUpdateTimer();
		return;
	}
	// 进入湿身：本水域（最后离开的）作驱动跑干燥计时，
	// 篝火列表先查一次缓存（之后低频刷新，见 UpdateOccupants）
	State.bWet = true;
	State.WetRemainingSeconds = WetDurationSeconds;
	State.Driver = TWeakObjectPtr<ALDWaterVolume>(this);
	State.CachedCampfires.Reset();
	State.CampfireCacheAgeSeconds = 0.f;
	TArray<AActor*> Campfires;
	UGameplayStatics::GetAllActorsOfClass(GetWorld(),
		ALDCampfire::StaticClass(), Campfires);
	for (AActor* Actor : Campfires)
	{
		if (ALDCampfire* Campfire = Cast<ALDCampfire>(Actor))
		{
			State.CachedCampfires.Add(TWeakObjectPtr<ALDCampfire>(Campfire));
		}
	}
	OnPlayerWetChanged.Broadcast(Player, true, State.WetRemainingSeconds);
	EnsureUpdateTimer();
}

void ALDWaterVolume::RegisterInfected(ALDInfectedCharacter* Infected)
{
	if (!Infected)
	{
		return;
	}
	EnsureSharedWorld(GetWorld());
	InsideInfected.Add(TWeakObjectPtr<ALDInfectedCharacter>(Infected));
	FInfectedWaterState& State = GInfectedStates.FindOrAdd(TWeakObjectPtr<ALDInfectedCharacter>(Infected));
	State.Volumes.Add(TWeakObjectPtr<ALDWaterVolume>(this));
	State.Driver = TWeakObjectPtr<ALDWaterVolume>(
		PickDriver(State.Volumes, State.Driver.Get()));
	// 首次进水当刻减速（跨盒已登记的不叠乘，见类注释）
	if (State.Driver.Get() == this && !State.bSlowed)
	{
		UpdateOccupants();
	}
	EnsureUpdateTimer();
}

void ALDWaterVolume::UnregisterInfected(ALDInfectedCharacter* Infected)
{
	if (!Infected)
	{
		return;
	}
	InsideInfected.Remove(TWeakObjectPtr<ALDInfectedCharacter>(Infected));
	FInfectedWaterState* StatePtr = GInfectedStates.Find(TWeakObjectPtr<ALDInfectedCharacter>(Infected));
	if (!StatePtr)
	{
		MaybeStopUpdateTimer();
		return;
	}
	FInfectedWaterState& State = *StatePtr;
	State.Volumes.Remove(TWeakObjectPtr<ALDWaterVolume>(this));
	if (!State.Volumes.IsEmpty())
	{
		ALDWaterVolume* NewDriver =
			PickDriver(State.Volumes, State.Driver.Get());
		const bool bDriverChanged = State.Driver.Get() != NewDriver;
		State.Driver = TWeakObjectPtr<ALDWaterVolume>(NewDriver);
		if (bDriverChanged && NewDriver)
		{
			NewDriver->EnsureUpdateTimer();
		}
		MaybeStopUpdateTimer();
		return;
	}
	// 离开全部水域：只恢复自己设下的减速值（外部已改速
	// 则以外部为准，同 LDSpikeTrap 恢复口径）。不溺水、
	// 不扣血：减速是感染者涉水的全部效果（见类注释）。
	if (State.bSlowed)
	{
		UCharacterMovementComponent* Move =
			Infected->GetCharacterMovement();
		if (Move && FMath::IsNearlyEqual(Move->MaxWalkSpeed,
			State.AppliedSpeed, 1.f))
		{
			Move->MaxWalkSpeed = State.BaseSpeed;
		}
	}
	GInfectedStates.Remove(TWeakObjectPtr<ALDInfectedCharacter>(Infected));
	MaybeStopUpdateTimer();
}

void ALDWaterVolume::EnsureUpdateTimer()
{
	UWorld* World = GetWorld();
	if (!World)
	{
		return;
	}
	FTimerManager& Timers = World->GetTimerManager();
	if (!Timers.IsTimerActive(UpdateTimer))
	{
		Timers.SetTimer(UpdateTimer, this,
			&ALDWaterVolume::UpdateOccupants,
			FMath::Max(UpdateIntervalSeconds, 0.05f), /*bLoop=*/true);
	}
}

void ALDWaterVolume::MaybeStopUpdateTimer()
{
	if (!InsidePlayers.IsEmpty() || !InsideInfected.IsEmpty())
	{
		return;
	}
	// 还在驱动某玩家湿身就不能停表
	for (const auto& Pair : GPlayerStates)
	{
		if (Pair.Value.Driver.Get() == this && Pair.Value.bWet)
		{
			return;
		}
	}
	if (UWorld* World = GetWorld())
	{
		World->GetTimerManager().ClearTimer(UpdateTimer);
	}
}

void ALDWaterVolume::ResolveWaterSurface()
{
	if (bSurfaceResolved)
	{
		return;
	}
	bSurfaceResolved = true; // 只解析一次：失败不重试、不刷日志
	if (!bShowWaterSurface || !WaterSurfaceMesh
		|| !WaterSurfaceMesh->GetStaticMesh())
	{
		// 设计关闭水面，或引擎 Plane 加载失败：保持隐藏，
		// 触发盒玩法照常（不放无网格/白膜平面）
		if (bShowWaterSurface)
		{
			UE_LOG(LogLDWaterVolume, Warning,
				TEXT("[LastDawn][Water] 水域 %s 引擎 Plane 网格缺失，"
					"水面隐藏、涉水玩法不受影响。"), *GetName());
		}
		return;
	}
	SyncWaterSurfaceTransform();

	const bool bDeep = SurfaceDepthClass == ELDWaterSurfaceClass::Deep;
	const FLinearColor SurfaceColor =
		bDeep ? DeepSurfaceColor : ShallowSurfaceColor;
	const float SurfaceOpacity = FMath::Clamp(
		bDeep ? DeepSurfaceOpacity : ShallowSurfaceOpacity, 0.05f, 1.f);

	// 材质回退链（同 ghost/天气口径，见头文件类注释）：
	// 专用水面材质（create_water_material.py 生成、
	// 资产待编辑器装配）-> ghost 半透明父材质 ->
	// BasicShapeMaterial 实色染色 -> 全失败隐藏。
	// LoadSynchronous 只发生在 BeginPlay 一次，资产小且
	// 之后进引擎缓存，不在巡检/结算路径上。
	UMaterialInterface* Parent = WaterSurfaceMaterial.LoadSynchronous();
	if (!Parent)
	{
		Parent = LoadObject<UMaterialInterface>(nullptr,
			TEXT("/Game/Environment/Materials/M_LD_GhostPreview.M_LD_GhostPreview"));
	}
	if (Parent)
	{
		SurfaceMaterial = UMaterialInstanceDynamic::Create(Parent, this);
	}
	if (SurfaceMaterial)
	{
		bSurfaceTranslucent = true;
		// 参数名 GhostColor/Opacity 沿用 ghost 口径（专用
		// 水面材质建时须同名）；Color 别名供实色父材质，
		// 无同名参数时 MID 写入无副作用（同天气口径）
		SurfaceMaterial->SetVectorParameterValue(
			TEXT("GhostColor"), SurfaceColor);
		SurfaceMaterial->SetVectorParameterValue(
			TEXT("Color"), SurfaceColor);
		SurfaceMaterial->SetScalarParameterValue(
			TEXT("Opacity"), SurfaceOpacity);
		WaterSurfaceMesh->SetMaterial(0, SurfaceMaterial);
		if (WaterSurfaceSheenMesh
			&& WaterSurfaceSheenMesh->GetStaticMesh())
		{
			SheenMaterial =
				UMaterialInstanceDynamic::Create(Parent, this);
			if (SheenMaterial)
			{
				SheenMaterial->SetVectorParameterValue(
					TEXT("GhostColor"), SheenColor);
				SheenMaterial->SetVectorParameterValue(
					TEXT("Color"), SheenColor);
				SheenMaterial->SetScalarParameterValue(TEXT("Opacity"),
					FMath::Clamp(SheenOpacity, 0.f, 1.f));
				WaterSurfaceSheenMesh->SetMaterial(0, SheenMaterial);
			}
		}
	}
	else
	{
		// 半透明父材质都载不到（多半是编辑器还没跑
		// create_ghost_material.py 或资产没打进包）：实色
		// 染色回退，灰绿不透明、关微光层，不是白膜
		UE_LOG(LogLDWaterVolume, Warning,
			TEXT("[LastDawn][Water] 水域 %s 半透明水面材质未加载（%s），"
				"回退实色水面；请在编辑器跑 create_water_material.py "
				"并确认资产进包，专用水面材质生成脚本/装配状态见 "
				"Docs/WaterSystem.md。"),
			*GetName(),
			*WaterSurfaceMaterial.ToSoftObjectPath().ToString());
		if (UMaterialInterface* Fallback = LoadObject<UMaterialInterface>(
			nullptr,
			TEXT("/Engine/BasicShapes/BasicShapeMaterial.BasicShapeMaterial")))
		{
			SurfaceMaterial =
				UMaterialInstanceDynamic::Create(Fallback, this);
		}
		if (!SurfaceMaterial)
		{
			UE_LOG(LogLDWaterVolume, Warning,
				TEXT("[LastDawn][Water] 水域 %s 水面回退材质也载入失败，"
					"水面隐藏、涉水玩法不受影响。"), *GetName());
			return;
		}
		bSurfaceTranslucent = false;
		SurfaceMaterial->SetVectorParameterValue(
			TEXT("Color"), SurfaceColor);
		WaterSurfaceMesh->SetMaterial(0, SurfaceMaterial);
	}

	// 显示并启动 2s 巡检（画质/热降级/距离剔除，见类注释）；
	// 首拍立即执行，按当前档位定微光层与显隐
	WaterSurfaceMesh->SetVisibility(true);
	if (UWorld* World = GetWorld())
	{
		World->GetTimerManager().SetTimer(SurfacePollTimer, this,
			&ALDWaterVolume::RefreshWaterSurfaceQuality,
			2.f, /*bLoop=*/true);
	}
	RefreshWaterSurfaceQuality();
}

void ALDWaterVolume::RefreshWaterSurfaceQuality()
{
	if (!SurfaceMaterial || !WaterSurfaceMesh)
	{
		return;
	}
	// 距离剔除（滞回防边界闪烁）：热降级步数>=2 剔除距离
	// 减半，远处水面先消失省半透明片元；近处基础水面永不
	// 关。无玩家 Pawn（主菜单/过场）时保持可见。
	const int32 ThermalStep = ULDQualitySettings::GetThermalStep();
	const float CullDistance = FMath::Max(SurfaceCullDistance, 1000.f)
		* (ThermalStep >= 2 ? 0.5f : 1.f);
	if (APawn* Pawn = UGameplayStatics::GetPlayerPawn(GetWorld(), 0))
	{
		const float Dist = FVector::Dist(
			Pawn->GetActorLocation(), GetActorLocation());
		if (bSurfaceInRange && Dist > CullDistance)
		{
			bSurfaceInRange = false;
		}
		else if (!bSurfaceInRange && Dist < CullDistance * 0.9f)
		{
			bSurfaceInRange = true;
		}
	}
	// 微光层是额外效果：流畅档或热降级步数>=1 静默关闭，
	// 只剩基础水面（均衡/极致档且未热降级时开）；实色回退
	// 无微光层。基础水面只受距离剔除，不受档位影响。
	const bool bSheenWanted = bSurfaceTranslucent && SheenMaterial
		&& ULDQualitySettings::GetCurrentTier() != ELDQualityTier::Smooth
		&& ThermalStep == 0;
	if (WaterSurfaceMesh->IsVisible() != bSurfaceInRange)
	{
		WaterSurfaceMesh->SetVisibility(bSurfaceInRange);
	}
	if (WaterSurfaceSheenMesh)
	{
		const bool bSheenVisible = bSurfaceInRange && bSheenWanted;
		if (WaterSurfaceSheenMesh->IsVisible() != bSheenVisible)
		{
			WaterSurfaceSheenMesh->SetVisibility(bSheenVisible);
		}
	}
}

void ALDWaterVolume::UpdateOccupants()
{
	const float DeltaSeconds = FMath::Max(UpdateIntervalSeconds, 0.05f);
	const float NowSeconds = GetWorld()
		? GetWorld()->GetTimeSeconds() : 0.f;
	bool bDrivingAnything = false;

	// ---- 玩家：只由驱动水域结算（防相邻两盒双份扣）----
	for (auto It = GPlayerStates.CreateIterator(); It; ++It)
	{
		ALDPlayerCharacter* Player = It.Key().Get();
		FPlayerWaterState& State = It.Value();
		if (!Player)
		{
			It.RemoveCurrent();
			continue;
		}
		if (State.Driver.Get() != this)
		{
			continue;
		}
		bDrivingAnything = true;
		if (State.Volumes.IsEmpty())
		{
			// 湿身计时拍（玩家已出水，本水域驱动干燥）
			if (!State.bWet)
			{
				It.RemoveCurrent();
				continue;
			}
			// 篝火缓存低频刷新（约 4s 一次）：湿身中新建的
			// 篝火也能烤干，不每拍全图扫描
			State.CampfireCacheAgeSeconds += DeltaSeconds;
			if (State.CampfireCacheAgeSeconds >= 4.f)
			{
				State.CampfireCacheAgeSeconds = 0.f;
				State.CachedCampfires.Reset();
				TArray<AActor*> Campfires;
				UGameplayStatics::GetAllActorsOfClass(GetWorld(),
					ALDCampfire::StaticClass(), Campfires);
				for (AActor* Actor : Campfires)
				{
					if (ALDCampfire* Campfire = Cast<ALDCampfire>(Actor))
					{
						State.CachedCampfires.Add(TWeakObjectPtr<ALDCampfire>(Campfire));
					}
				}
			}
			bool bNearLitCampfire = false;
			for (const TWeakObjectPtr<ALDCampfire>& Weak :
				State.CachedCampfires)
			{
				// GetWarmth01 熄灭/陷落恒 0，>0 即点燃取暖半径内
				if (const ALDCampfire* Campfire = Weak.Get())
				{
					if (Campfire->GetWarmth01(
						Player->GetActorLocation()) > 0.f)
					{
						bNearLitCampfire = true;
						break;
					}
				}
			}
			const float DryRate = bNearLitCampfire
				? FMath::Max(CampfireDryMultiplier, 1.f) : 1.f;
			State.WetRemainingSeconds -= DeltaSeconds * DryRate;
			if (Player->Survival && Player->Survival->IsAlive())
			{
				Player->Survival->AddBodyTemperature(
					-WetCoolingPerSec * DeltaSeconds);
			}
			if (State.WetRemainingSeconds <= 0.f)
			{
				OnPlayerWetChanged.Broadcast(Player, false, 0.f);
				It.RemoveCurrent();
			}
			continue;
		}

		// 涉水拍：按所在全部水域的最深水深分档，数值取最深
		// 那片水域的调参（浅/深盒调参不同时以深处为准）
		ALDWaterVolume* DeepestVolume = nullptr;
		float DeepestDepthCm = -10000.f;
		for (const TWeakObjectPtr<ALDWaterVolume>& Weak : State.Volumes)
		{
			if (ALDWaterVolume* Volume = Weak.Get())
			{
				const float DepthCm = Volume->GetDepthCmForActor(Player);
				if (DepthCm > DeepestDepthCm)
				{
					DeepestDepthCm = DepthCm;
					DeepestVolume = Volume;
				}
			}
		}
		if (!DeepestVolume)
		{
			// 所在水域全部失效（流式卸载未走注销的兜底）：
			// 恢复移速清状态，不留永久减速
			Player->SetWadingSpeedMultiplier(1.f);
			It.RemoveCurrent();
			continue;
		}
		ELDWadingDepth NewDepth = ELDWadingDepth::None;
		if (DeepestDepthCm > DeepestVolume->MinWadingDepthCm)
		{
			NewDepth = DeepestDepthCm > DeepestVolume->DeepDepthThresholdCm
				? ELDWadingDepth::Deep : ELDWadingDepth::Shallow;
		}
		const float SpeedMultiplier = NewDepth == ELDWadingDepth::Deep
			? DeepestVolume->DeepSpeedMultiplier
			: NewDepth == ELDWadingDepth::Shallow
				? DeepestVolume->ShallowSpeedMultiplier : 1.f;
		Player->SetWadingSpeedMultiplier(SpeedMultiplier);
		if (NewDepth != State.Depth)
		{
			const ELDWadingDepth OldDepth = State.Depth;
			State.Depth = NewDepth;
			// 所在全部水域同步广播（HUD 只绑一个，见委托注释）
			for (const TWeakObjectPtr<ALDWaterVolume>& Weak : State.Volumes)
			{
				if (ALDWaterVolume* Volume = Weak.Get())
				{
					Volume->OnPlayerWadingChanged.Broadcast(Player,
						OldDepth, NewDepth, FMath::Max(DeepestDepthCm, 0.f));
				}
			}
			if (OldDepth == ELDWadingDepth::None
				&& NewDepth != ELDWadingDepth::None)
			{
				OnWaterSplash.Broadcast(Player, NewDepth,
					/*bEntering=*/true);
				State.LastSplashTimeSeconds = NowSeconds;
			}
		}
		if (NewDepth == ELDWadingDepth::None)
		{
			continue; // 跳跃离水/沾鞋底：不扣体力体温
		}
		const bool bMoving = Player->GetVelocity().Size2D() > 30.f;
		if (Player->Survival && Player->Survival->IsAlive())
		{
			const float CoolingPerSec = NewDepth == ELDWadingDepth::Deep
				? DeepestVolume->DeepCoolingPerSec
				: DeepestVolume->ShallowCoolingPerSec;
			Player->Survival->AddBodyTemperature(
				-CoolingPerSec * DeltaSeconds);
			if (bMoving)
			{
				const float StaminaPerSec =
					NewDepth == ELDWadingDepth::Deep
						? DeepestVolume->DeepStaminaDrainPerSec
						: DeepestVolume->ShallowStaminaDrainPerSec;
				Player->Survival->DrainStamina(
					StaminaPerSec * DeltaSeconds);
			}
		}
		// 移动水花节流广播（音效接口预留，见委托注释）
		if (bMoving && NowSeconds - State.LastSplashTimeSeconds
			>= SplashIntervalSeconds)
		{
			OnWaterSplash.Broadcast(Player, NewDepth,
				/*bEntering=*/true);
			State.LastSplashTimeSeconds = NowSeconds;
		}
	}

	// ---- 感染者：驱动水域复查减速基数 ----
	for (auto It = GInfectedStates.CreateIterator(); It; ++It)
	{
		ALDInfectedCharacter* Infected = It.Key().Get();
		FInfectedWaterState& State = It.Value();
		if (!Infected)
		{
			It.RemoveCurrent();
			continue;
		}
		if (State.Driver.Get() != this)
		{
			continue;
		}
		bDrivingAnything = true;
		UCharacterMovementComponent* Move =
			Infected->GetCharacterMovement();
		if (!Move)
		{
			continue;
		}
		const bool bAlive = !Infected->Survival
			|| Infected->Survival->IsAlive();
		if (!bAlive)
		{
			// 死在水里：恢复速度防尸体/池复用带减速串下一条命；
			// 登记保留，复活仍在水里下一拍重新减速
			if (State.bSlowed && FMath::IsNearlyEqual(
				Move->MaxWalkSpeed, State.AppliedSpeed, 1.f))
			{
				Move->MaxWalkSpeed = State.BaseSpeed;
			}
			State.bSlowed = false;
			continue;
		}
		if (State.bSlowed && FMath::IsNearlyEqual(
			Move->MaxWalkSpeed, State.AppliedSpeed, 1.f))
		{
			continue; // 减速仍生效，不重复打折
		}
		// 首次进水，或外部改过速度（种类灌入/Boss 阶段）：
		// 以当前速度为新基数重新打折（同 LDSpikeTrap 口径）
		State.BaseSpeed = Move->MaxWalkSpeed;
		State.AppliedSpeed = State.BaseSpeed
			* FMath::Clamp(InfectedSpeedMultiplier, 0.05f, 1.f);
		State.bSlowed = true;
		Move->MaxWalkSpeed = State.AppliedSpeed;
	}

	// 清理本盒失效占用者记录
	for (auto It = InsidePlayers.CreateIterator(); It; ++It)
	{
		if (!It->IsValid())
		{
			It.RemoveCurrent();
		}
	}
	for (auto It = InsideInfected.CreateIterator(); It; ++It)
	{
		if (!It->IsValid())
		{
			It.RemoveCurrent();
		}
	}
	// 本水域不驱动任何状态时停表（占用者都在别的驱动水域
	// 名下结算；驱动移交回来时会 EnsureUpdateTimer 重启）
	if (!bDrivingAnything)
	{
		if (UWorld* World = GetWorld())
		{
			World->GetTimerManager().ClearTimer(UpdateTimer);
		}
		return;
	}
	MaybeStopUpdateTimer();
}

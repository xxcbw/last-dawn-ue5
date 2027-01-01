#include "World/LDRadiationZone.h"
#include "Components/BoxComponent.h"
#include "Components/SceneComponent.h"
#include "Components/SphereComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/World.h"
#include "LDPlayerCharacter.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "TimerManager.h"
#include "UObject/ConstructorHelpers.h"

// 辐射区实现。手机口径：无 Tick，overlap 事件定进出 + 0.5Hz 低频
// 定时器结算（仅驱动区一台表在跑），无人在区且辐射归零自动停表。
// 未编译验证（本机无 UE5 工具链），按 UE5.5 保守 API 编写。

DEFINE_LOG_CATEGORY_STATIC(LogLDRadiationZone, Log, All);

namespace
{
// 辐射值是玩家全局量，存进程内共享状态（理由见头文件类注释）。
// 弱引用持有 World/区/玩家，不阻止 GC 与关卡卸载；换 World 时
// 由首个 BeginPlay 的区清零（读档导入值除外，bHasPendingImport）。
struct FLDRadiationSharedState
{
	TWeakObjectPtr<UWorld> World;
	bool bHasPendingImport = false;
	float Value = 0.f;
	ELDRadiationStage Stage = ELDRadiationStage::Safe;
	float LastBroadcastValue = 0.f;
	// 防护贡献按来源存（防辐射服/抗辐射药/Manual），合成见
	// ALDRadiationZone::GetProtectionFactor。
	TMap<FName, float> ProtectionContributions;
	TArray<TWeakObjectPtr<ALDRadiationZone>> Zones;
	TWeakObjectPtr<ALDPlayerCharacter> Player;
	TWeakObjectPtr<ALDRadiationZone> LastDriver;
};

FLDRadiationSharedState& SharedState()
{
	static FLDRadiationSharedState State;
	return State;
}

// 清理失效区引用并返回在册区快照（广播/选举时拷贝遍历，防回调里
// 销毁区改动原数组）。
TArray<ALDRadiationZone*> CollectValidZones()
{
	FLDRadiationSharedState& State = SharedState();
	TArray<ALDRadiationZone*> Valid;
	for (int32 i = State.Zones.Num() - 1; i >= 0; --i)
	{
		if (ALDRadiationZone* Zone = State.Zones[i].Get())
		{
			Valid.Add(Zone);
		}
		else
		{
			State.Zones.RemoveAt(i);
		}
	}
	return Valid;
}
} // namespace

ALDRadiationZone::ALDRadiationZone()
{
	PrimaryActorTick.bCanEverTick = false; // 手机架构：事件+低频定时器，不开 Tick

	Root = CreateDefaultSubobject<USceneComponent>(TEXT("Root"));
	RootComponent = Root;

	// 触发体积：QueryOnly、与 Pawn 重叠、不挡移动不做物理模拟
	// （与 ALDReachTrigger/ALDAntibodyTrigger 一致）。球/盒二选一，
	// 未选中的那个在 SyncShapeAndVisuals 里关碰撞。
	TriggerSphere = CreateDefaultSubobject<USphereComponent>(TEXT("TriggerSphere"));
	TriggerSphere->SetupAttachment(Root);
	TriggerSphere->InitSphereRadius(ZoneRadius);
	TriggerSphere->SetCollisionProfileName(TEXT("Trigger"));
	TriggerSphere->SetGenerateOverlapEvents(true);
	TriggerSphere->SetCastShadow(false);

	TriggerBox = CreateDefaultSubobject<UBoxComponent>(TEXT("TriggerBox"));
	TriggerBox->SetupAttachment(Root);
	TriggerBox->InitBoxExtent(BoxExtent);
	TriggerBox->SetCollisionProfileName(TEXT("Trigger"));
	TriggerBox->SetGenerateOverlapEvents(true);
	TriggerBox->SetCastShadow(false);

	VisualRangeSphere = CreateDefaultSubobject<USphereComponent>(TEXT("VisualRangeSphere"));
	VisualRangeSphere->SetupAttachment(Root);
	VisualRangeSphere->InitSphereRadius(ZoneRadius + VisualShowMargin);
	VisualRangeSphere->SetCollisionProfileName(TEXT("Trigger"));
	VisualRangeSphere->SetGenerateOverlapEvents(true);
	VisualRangeSphere->SetCastShadow(false);

	// 占位网格走引擎 BasicShapes（与 CropPlot/LootDrop 占位同口径），
	// 正式美术资产就绪后蓝图子类/关卡实例替换网格与材质即可。
	static ConstructorHelpers::FObjectFinder<UStaticMesh> SphereMesh(
		TEXT("/Engine/BasicShapes/Sphere.Sphere"));
	static ConstructorHelpers::FObjectFinder<UStaticMesh> CylinderMesh(
		TEXT("/Engine/BasicShapes/Cylinder.Cylinder"));

	// 半透明壳：单层球壳占位，未指定 ShellMaterial 时保持隐藏
	// （RefreshVisualVisibility 把关），不放不透明白球遮挡画面。
	ShellMesh = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("ShellMesh"));
	ShellMesh->SetupAttachment(Root);
	if (SphereMesh.Succeeded())
	{
		ShellMesh->SetStaticMesh(SphereMesh.Object);
	}
	ShellMesh->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	ShellMesh->SetCastShadow(false);
	ShellMesh->SetVisibility(false);

	// 边界警示标记柱：构造固定 8 根，位置/显隐在 SyncShapeAndVisuals
	// 同步（球形沿圆周均布，盒形占四角+四边中点）。
	for (int32 i = 0; i < 8; ++i)
	{
		const FName MarkerName = FName(*FString::Printf(TEXT("MarkerMesh%d"), i));
		UStaticMeshComponent* Marker =
			CreateDefaultSubobject<UStaticMeshComponent>(MarkerName);
		Marker->SetupAttachment(Root);
		if (CylinderMesh.Succeeded())
		{
			Marker->SetStaticMesh(CylinderMesh.Object);
		}
		Marker->SetCollisionEnabled(ECollisionEnabled::NoCollision);
		Marker->SetCastShadow(false);
		MarkerMeshes.Add(Marker);
	}
}

void ALDRadiationZone::OnConstruction(const FTransform& Transform)
{
	Super::OnConstruction(Transform);
	// 编辑器里改半径/形状/强度后同步碰撞与视觉（运行时改属性不走
	// 这里，运行时请调 SetZoneRadius）。
	SyncShapeAndVisuals();
}

void ALDRadiationZone::BeginPlay()
{
	Super::BeginPlay();

	FLDRadiationSharedState& State = SharedState();
	UWorld* World = GetWorld();
	if (State.World.Get() != World)
	{
		// 换 World（PIE 重开/切图）：上一局的辐射值/防护不带进新局；
		// 读档 ImportState 已先行导入的除外（保留导入值）。
		if (!State.bHasPendingImport)
		{
			State.Value = 0.f;
			State.Stage = ELDRadiationStage::Safe;
			State.LastBroadcastValue = 0.f;
			State.ProtectionContributions.Reset();
			State.Player.Reset();
			State.LastDriver.Reset();
		}
		State.World = World;
		State.bHasPendingImport = false;
	}

	// 注册到共享状态（去重），供驱动选举与同步广播。
	bool bAlreadyRegistered = false;
	for (const TWeakObjectPtr<ALDRadiationZone>& Weak : State.Zones)
	{
		if (Weak.Get() == this)
		{
			bAlreadyRegistered = true;
			break;
		}
	}
	if (!bAlreadyRegistered)
	{
		State.Zones.Add(this);
	}

	SyncShapeAndVisuals();
	ApplyMarkerTint();

	if (TriggerSphere)
	{
		TriggerSphere->OnComponentBeginOverlap.AddDynamic(
			this, &ALDRadiationZone::HandleTriggerBeginOverlap);
		TriggerSphere->OnComponentEndOverlap.AddDynamic(
			this, &ALDRadiationZone::HandleTriggerEndOverlap);
	}
	if (TriggerBox)
	{
		TriggerBox->OnComponentBeginOverlap.AddDynamic(
			this, &ALDRadiationZone::HandleTriggerBeginOverlap);
		TriggerBox->OnComponentEndOverlap.AddDynamic(
			this, &ALDRadiationZone::HandleTriggerEndOverlap);
	}
	if (VisualRangeSphere)
	{
		VisualRangeSphere->OnComponentBeginOverlap.AddDynamic(
			this, &ALDRadiationZone::HandleVisualBeginOverlap);
		VisualRangeSphere->OnComponentEndOverlap.AddDynamic(
			this, &ALDRadiationZone::HandleVisualEndOverlap);
	}

	// 玩家开局/读档就站在区内（或视觉圈内）时不会有新的
	// BeginOverlap，一次性补查（与 ALDReachTrigger 同口径）。
	if (VisualRangeSphere)
	{
		TArray<AActor*> Overlapping;
		VisualRangeSphere->GetOverlappingActors(Overlapping,
			ALDPlayerCharacter::StaticClass());
		bPlayerInVisualRange = Overlapping.Num() > 0;
	}
	RefreshVisualVisibility();

	if (UPrimitiveComponent* Active = GetActiveTrigger())
	{
		TArray<AActor*> Overlapping;
		Active->GetOverlappingActors(Overlapping,
			ALDPlayerCharacter::StaticClass());
		if (Overlapping.Num() > 0)
		{
			if (ALDPlayerCharacter* Player =
					Cast<ALDPlayerCharacter>(Overlapping[0]))
			{
				HandlePlayerEnter(Player);
				return; // HandlePlayerEnter 内已 RefreshDriverAndTimers
			}
		}
	}
	// 不在区内也要刷新一次：读档导入的辐射值 >0 时启动衰减表。
	RefreshDriverAndTimers();
}

void ALDRadiationZone::EndPlay(const EEndPlayReason::Type EndPlayReason)
{
	StopOwnTimers();
	bPlayerInside = false;
	bPlayerInVisualRange = false;

	FLDRadiationSharedState& State = SharedState();
	State.Zones.Remove(TWeakObjectPtr<ALDRadiationZone>(this));
	if (State.LastDriver.Get() == this)
	{
		State.LastDriver.Reset();
	}

	// 本区是驱动区且被销毁/流式卸载时，把结算表移交剩余在册区，
	// 衰减/掉血不中断；切图/退出（LevelTransition/Quit）不移交，
	// 避免在关卡拆除途中给将卸载的区设定时器。全部区卸载后衰减
	// 暂停、数值保留，任一区重新加载 BeginPlay 时恢复（见类注释）。
	if (EndPlayReason == EEndPlayReason::Destroyed ||
		EndPlayReason == EEndPlayReason::RemovedFromWorld)
	{
		const TArray<ALDRadiationZone*> Remaining = CollectValidZones();
		if (Remaining.Num() > 0)
		{
			Remaining[0]->RefreshDriverAndTimers();
		}
	}
	Super::EndPlay(EndPlayReason);
}

void ALDRadiationZone::SyncShapeAndVisuals()
{
	IntensityLevel = FMath::Clamp(IntensityLevel, 1, 3);
	ZoneRadius = FMath::Max(100.f, ZoneRadius);
	BoxExtent = BoxExtent.ComponentMax(FVector(50.f, 50.f, 50.f));

	if (TriggerSphere)
	{
		TriggerSphere->SetSphereRadius(ZoneRadius);
		TriggerSphere->SetCollisionEnabled(bUseBoxShape
			? ECollisionEnabled::NoCollision
			: ECollisionEnabled::QueryOnly);
		TriggerSphere->SetGenerateOverlapEvents(!bUseBoxShape);
	}
	if (TriggerBox)
	{
		TriggerBox->SetBoxExtent(BoxExtent);
		TriggerBox->SetCollisionEnabled(bUseBoxShape
			? ECollisionEnabled::QueryOnly
			: ECollisionEnabled::NoCollision);
		TriggerBox->SetGenerateOverlapEvents(bUseBoxShape);
	}
	if (VisualRangeSphere)
	{
		const float BaseRadius = bUseBoxShape
			? FVector2D(BoxExtent.X, BoxExtent.Y).Size()
			: ZoneRadius;
		VisualRangeSphere->SetSphereRadius(BaseRadius + FMath::Max(0.f, VisualShowMargin));
	}

	// 壳缩放：BasicShapes/Sphere 半径 50cm，缩放 = 目标半径/50；
	// 盒形按半尺寸逐轴缩放成椭球近似（占位口径）。
	if (ShellMesh)
	{
		if (ShellMaterial)
		{
			ShellMesh->SetMaterial(0, ShellMaterial);
		}
		ShellMesh->SetRelativeScale3D(bUseBoxShape
			? BoxExtent / 50.f
			: FVector(ZoneRadius / 50.f));
	}

	// 标记柱：圆柱占位高 100cm，缩放后高 180cm、直径约 15cm；
	// 相对 Z 抬半高使柱底落在区原点平面（摆放时区原点贴地）。
	const float MarkerHalfHeight = 90.f;
	for (int32 i = 0; i < MarkerMeshes.Num(); ++i)
	{
		UStaticMeshComponent* Marker = MarkerMeshes[i];
		if (!Marker)
		{
			continue;
		}
		FVector Pos = FVector::ZeroVector;
		if (bUseBoxShape)
		{
			// 四角 + 四边中点（俯视矩形周界 8 点）
			static const FVector2D Perimeter[8] = {
				FVector2D(-1.f, -1.f), FVector2D(0.f, -1.f),
				FVector2D(1.f, -1.f),  FVector2D(1.f, 0.f),
				FVector2D(1.f, 1.f),   FVector2D(0.f, 1.f),
				FVector2D(-1.f, 1.f),  FVector2D(-1.f, 0.f)
			};
			Pos = FVector(Perimeter[i].X * BoxExtent.X,
				Perimeter[i].Y * BoxExtent.Y, MarkerHalfHeight);
		}
		else
		{
			const float Angle = (2.f * PI * static_cast<float>(i)) /
				static_cast<float>(MarkerMeshes.Num());
			Pos = FVector(FMath::Cos(Angle) * ZoneRadius,
				FMath::Sin(Angle) * ZoneRadius, MarkerHalfHeight);
		}
		Marker->SetRelativeLocation(Pos);
		Marker->SetRelativeScale3D(FVector(0.15f, 0.15f, 1.8f));
	}
	RefreshVisualVisibility();
}

void ALDRadiationZone::RefreshVisualVisibility()
{
	// 编辑器构造期（未 BeginPlay）常显，方便关卡摆放看范围；
	// 游戏中只在玩家进入视觉圈时显示，远距隐藏省绘制。
	const bool bInRange = !HasActorBegunPlay() || bPlayerInVisualRange;
	const bool bShow = bShowVisuals && bInRange;
	for (int32 i = 0; i < MarkerMeshes.Num(); ++i)
	{
		if (MarkerMeshes[i])
		{
			MarkerMeshes[i]->SetVisibility(bShow && i < VisibleMarkerCount);
		}
	}
	if (ShellMesh)
	{
		// 未指定半透明材质不显示壳（防不透明白球遮挡，见头文件）。
		ShellMesh->SetVisibility(bShow && ShellMaterial != nullptr);
	}
}

void ALDRadiationZone::ApplyMarkerTint()
{
	// 占位柱染色：MID 只建一次缓存复用，8 根共用同一 MID；
	// 同名参数全写（BasicShapeMaterial 认 Color，与 CropPlot 同口径）。
	for (UStaticMeshComponent* Marker : MarkerMeshes)
	{
		if (!Marker)
		{
			continue;
		}
		if (!MarkerMaterial)
		{
			MarkerMaterial = Marker->CreateDynamicMaterialInstance(0);
			if (MarkerMaterial)
			{
				MarkerMaterial->SetVectorParameterValue(TEXT("Color"), MarkerColor);
				MarkerMaterial->SetVectorParameterValue(TEXT("BaseColor"), MarkerColor);
				MarkerMaterial->SetVectorParameterValue(TEXT("Tint"), MarkerColor);
			}
		}
		else
		{
			Marker->SetMaterial(0, MarkerMaterial);
		}
	}
}

UPrimitiveComponent* ALDRadiationZone::GetActiveTrigger() const
{
	return bUseBoxShape
		? static_cast<UPrimitiveComponent*>(TriggerBox)
		: static_cast<UPrimitiveComponent*>(TriggerSphere);
}

void ALDRadiationZone::HandleTriggerBeginOverlap(
	UPrimitiveComponent* OverlappedComponent, AActor* OtherActor,
	UPrimitiveComponent* /*OtherComp*/, int32 /*OtherBodyIndex*/,
	bool /*bFromSweep*/, const FHitResult& /*SweepResult*/)
{
	if (OverlappedComponent != GetActiveTrigger())
	{
		return; // 未启用的形状体积不参与判定
	}
	ALDPlayerCharacter* Player = Cast<ALDPlayerCharacter>(OtherActor);
	if (!Player || bPlayerInside)
	{
		return; // 只认主角；多碰撞组件重复进入只算一次
	}
	HandlePlayerEnter(Player);
}

void ALDRadiationZone::HandleTriggerEndOverlap(
	UPrimitiveComponent* OverlappedComponent, AActor* OtherActor,
	UPrimitiveComponent* /*OtherComp*/, int32 /*OtherBodyIndex*/)
{
	if (OverlappedComponent != GetActiveTrigger())
	{
		return;
	}
	ALDPlayerCharacter* Player = Cast<ALDPlayerCharacter>(OtherActor);
	if (!Player || !bPlayerInside)
	{
		return;
	}
	// 玩家多个碰撞组件先后离区时，仍有组件在区内就不算离开
	// （与 ALDReachTrigger 同口径，防边界抖动反复进出）。
	if (UPrimitiveComponent* Active = GetActiveTrigger())
	{
		if (Active->IsOverlappingActor(Player))
		{
			return;
		}
	}
	HandlePlayerExit(Player);
}

void ALDRadiationZone::HandleVisualBeginOverlap(
	UPrimitiveComponent* /*OverlappedComponent*/, AActor* OtherActor,
	UPrimitiveComponent* /*OtherComp*/, int32 /*OtherBodyIndex*/,
	bool /*bFromSweep*/, const FHitResult& /*SweepResult*/)
{
	if (!Cast<ALDPlayerCharacter>(OtherActor))
	{
		return;
	}
	bPlayerInVisualRange = true;
	RefreshVisualVisibility();
}

void ALDRadiationZone::HandleVisualEndOverlap(
	UPrimitiveComponent* /*OverlappedComponent*/, AActor* OtherActor,
	UPrimitiveComponent* /*OtherComp*/, int32 /*OtherBodyIndex*/)
{
	ALDPlayerCharacter* Player = Cast<ALDPlayerCharacter>(OtherActor);
	if (!Player)
	{
		return;
	}
	if (VisualRangeSphere && VisualRangeSphere->IsOverlappingActor(Player))
	{
		return; // 仍有碰撞组件在视觉圈内
	}
	bPlayerInVisualRange = false;
	RefreshVisualVisibility();
}

void ALDRadiationZone::HandlePlayerEnter(ALDPlayerCharacter* Player)
{
	bPlayerInside = true;
	SharedState().Player = Player;
	OnPlayerEnteredZone.Broadcast(this, GetEffectiveIntensityLevel());
	RefreshDriverAndTimers();
}

void ALDRadiationZone::HandlePlayerExit(ALDPlayerCharacter* /*Player*/)
{
	bPlayerInside = false;
	OnPlayerExitedZone.Broadcast(this, GetEffectiveIntensityLevel());
	// 离区不立即停表：辐射值 >0 时驱动区继续跑衰减/掉血结算，
	// 归零后 RefreshDriverAndTimers 自动停表；盖革随离区停止。
	RefreshDriverAndTimers();
}

ALDRadiationZone* ALDRadiationZone::ResolveDriverZone()
{
	const TArray<ALDRadiationZone*> Zones = CollectValidZones();
	ALDRadiationZone* BestInside = nullptr;
	for (ALDRadiationZone* Zone : Zones)
	{
		if (Zone->bPlayerInside &&
			(!BestInside ||
				Zone->GetEffectiveIntensityLevel() >
					BestInside->GetEffectiveIntensityLevel()))
		{
			BestInside = Zone;
		}
	}
	if (BestInside)
	{
		return BestInside; // 重叠取最高强度区驱动，只按最高累积
	}
	FLDRadiationSharedState& State = SharedState();
	if (ALDRadiationZone* Last = State.LastDriver.Get())
	{
		if (Zones.Contains(Last))
		{
			return Last; // 衰减期沿用最后驱动区，配置口径稳定
		}
	}
	return Zones.Num() > 0 ? Zones[0] : nullptr;
}

void ALDRadiationZone::RefreshDriverAndTimers()
{
	ALDRadiationZone* Driver = ResolveDriverZone();
	const TArray<ALDRadiationZone*> Zones = CollectValidZones();
	for (ALDRadiationZone* Zone : Zones)
	{
		if (Zone != Driver)
		{
			Zone->StopOwnTimers(); // 全图只有驱动区一台结算表在跑
		}
	}
	if (!Driver)
	{
		return;
	}
	SharedState().LastDriver = Driver;

	UWorld* World = Driver->GetWorld();
	if (!World)
	{
		return;
	}
	FTimerManager& Timers = World->GetTimerManager();
	const bool bNeedUpdate =
		Driver->GetActiveIntensityLevel() > 0 || SharedState().Value > 0.f;
	if (bNeedUpdate)
	{
		if (!Timers.IsTimerActive(Driver->UpdateTimerHandle))
		{
			Timers.SetTimer(Driver->UpdateTimerHandle, Driver,
				&ALDRadiationZone::RadiationUpdateTick,
				FMath::Max(0.5f, Driver->UpdateIntervalSeconds), true);
		}
	}
	else
	{
		// 无人在区且辐射归零：停表零轮询（手机架构）。
		Timers.ClearTimer(Driver->UpdateTimerHandle);
	}
	Driver->UpdateGeigerTimer();
}

void ALDRadiationZone::StopOwnTimers()
{
	if (UWorld* World = GetWorld())
	{
		World->GetTimerManager().ClearTimer(UpdateTimerHandle);
		World->GetTimerManager().ClearTimer(GeigerTimerHandle);
	}
	ActiveGeigerInterval = 0.f;
}

void ALDRadiationZone::UpdateGeigerTimer()
{
	UWorld* World = GetWorld();
	if (!World)
	{
		return;
	}
	FTimerManager& Timers = World->GetTimerManager();
	const int32 Level = GetActiveIntensityLevel();
	if (Level <= 0)
	{
		Timers.ClearTimer(GeigerTimerHandle);
		ActiveGeigerInterval = 0.f;
		return;
	}
	const float Interval = GetGeigerIntervalForLevel(Level);
	if (Timers.IsTimerActive(GeigerTimerHandle) &&
		FMath::Abs(ActiveGeigerInterval - Interval) < 0.01f)
	{
		return; // 强度未变不重置节奏，防进出重叠区时滴答断续
	}
	ActiveGeigerInterval = Interval;
	Timers.SetTimer(GeigerTimerHandle, this,
		&ALDRadiationZone::GeigerTick, Interval, true);
}

void ALDRadiationZone::GeigerTick()
{
	const int32 Level = GetActiveIntensityLevel();
	if (Level <= 0)
	{
		UpdateGeigerTimer(); // 已离区：停表，不广播
		return;
	}
	// 所有在册区同步广播，音频层绑任意一个实例即可（只绑一个）。
	for (ALDRadiationZone* Zone : CollectValidZones())
	{
		Zone->OnGeigerTick.Broadcast(Level, ActiveGeigerInterval);
	}
}

void ALDRadiationZone::RadiationUpdateTick()
{
	// 只有驱动区应跑到这里；驱动已移交时自停并刷新（防御性，
	// 正常路径 RefreshDriverAndTimers 已停掉非驱动区的表）。
	if (ResolveDriverZone() != this)
	{
		StopOwnTimers();
		RefreshDriverAndTimers();
		return;
	}

	FLDRadiationSharedState& State = SharedState();
	const float Delta = FMath::Max(0.5f, UpdateIntervalSeconds);
	// 玩家 Pawn 已销毁但未收到 EndOverlap（死亡销毁/切关卡竞态）：
	// 清掉残留的区内标记走衰减口径，防无人时辐射继续累积。
	if (!State.Player.IsValid())
	{
		for (ALDRadiationZone* Zone : CollectValidZones())
		{
			Zone->bPlayerInside = false;
		}
	}
	const int32 Level = GetActiveIntensityLevel();
	if (Level > 0)
	{
		// 区内累积：速率按最高强度取表，防护系数阻挡一部分；
		// 区内不衰减（剂量只进不出，离区才消退）。
		const float Gain = GetGainPerSecForLevel(Level) *
			(1.f - GetProtectionFactor()) * Delta;
		if (Gain > 0.f)
		{
			SetRadiationValue(State.Value + Gain, /*bForceBroadcast=*/false);
		}
	}
	else if (State.Value > 0.f)
	{
		SetRadiationValue(State.Value - DecayPerSec * Delta,
			/*bForceBroadcast=*/false);
	}

	// 阶段掉血：中度起持续、重度加速。只广播不直接扣血，
	// 集成层落到生存组件（见头文件 OnRadiationDamage 注释）。
	float DamagePerSec = 0.f;
	if (State.Stage == ELDRadiationStage::Severe)
	{
		DamagePerSec = SevereDamagePerSec;
	}
	else if (State.Stage == ELDRadiationStage::Moderate)
	{
		DamagePerSec = ModerateDamagePerSec;
	}
	if (DamagePerSec > 0.f)
	{
		if (ALDPlayerCharacter* Player = State.Player.Get())
		{
			OnRadiationDamage.Broadcast(Player, DamagePerSec * Delta,
				ELDDamageSource::Radiation);
		}
	}

	// 归零且离区时停表；强度变化时同步盖革间隔。
	RefreshDriverAndTimers();
}

void ALDRadiationZone::SetRadiationValue(float NewValue, bool bForceBroadcast)
{
	FLDRadiationSharedState& State = SharedState();
	const float Clamped = FMath::Clamp(NewValue, 0.f, FMath::Max(0.f, MaxRadiation));
	const ELDRadiationStage NewStage = ComputeStage(Clamped);
	const bool bStageChanged = NewStage != State.Stage;
	const ELDRadiationStage OldStage = State.Stage;
	State.Value = Clamped;
	State.Stage = NewStage;

	if (bStageChanged)
	{
		for (ALDRadiationZone* Zone : CollectValidZones())
		{
			Zone->OnRadiationStageChanged.Broadcast(OldStage, NewStage);
		}
	}
	if (bForceBroadcast || bStageChanged ||
		FMath::Abs(State.Value - State.LastBroadcastValue) >= BroadcastMinDelta)
	{
		State.LastBroadcastValue = State.Value;
		for (ALDRadiationZone* Zone : CollectValidZones())
		{
			Zone->OnRadiationChanged.Broadcast(State.Value, State.Stage);
		}
	}
}

ELDRadiationStage ALDRadiationZone::ComputeStage(float Value) const
{
	// 阈值被蓝图改乱顺序时仍按高到低判定，不崩、不跳档
	// （与感染组件 ComputeStage 同口径）。
	if (Value >= SevereThreshold) return ELDRadiationStage::Severe;
	if (Value >= ModerateThreshold) return ELDRadiationStage::Moderate;
	if (Value >= MildThreshold) return ELDRadiationStage::Mild;
	return ELDRadiationStage::Safe;
}

float ALDRadiationZone::GetRadiationValue() const
{
	return SharedState().Value;
}

float ALDRadiationZone::GetRadiation01() const
{
	return MaxRadiation > 0.f
		? FMath::Clamp(SharedState().Value / MaxRadiation, 0.f, 1.f)
		: 0.f;
}

ELDRadiationStage ALDRadiationZone::GetStage() const
{
	return SharedState().Stage;
}

FText ALDRadiationZone::GetStageDisplayName() const
{
	switch (SharedState().Stage)
	{
	case ELDRadiationStage::Mild:     return FText::FromString(TEXT("轻微"));
	case ELDRadiationStage::Moderate: return FText::FromString(TEXT("中度"));
	case ELDRadiationStage::Severe:   return FText::FromString(TEXT("重度"));
	case ELDRadiationStage::Safe:
	default:                          return FText::FromString(TEXT("安全"));
	}
}

int32 ALDRadiationZone::GetEffectiveIntensityLevel() const
{
	return FMath::Clamp(IntensityLevel, 1, 3);
}

int32 ALDRadiationZone::GetActiveIntensityLevel() const
{
	int32 Best = 0;
	for (ALDRadiationZone* Zone : CollectValidZones())
	{
		if (Zone->bPlayerInside)
		{
			Best = FMath::Max(Best, Zone->GetEffectiveIntensityLevel());
		}
	}
	return Best;
}

float ALDRadiationZone::GetGainPerSecForLevel(int32 Level) const
{
	switch (FMath::Clamp(Level, 1, 3))
	{
	case 3:  return GainPerSecLevel3;
	case 2:  return GainPerSecLevel2;
	case 1:
	default: return GainPerSecLevel1;
	}
}

float ALDRadiationZone::GetGainPerSec() const
{
	return GetGainPerSecForLevel(GetEffectiveIntensityLevel());
}

float ALDRadiationZone::GetGeigerIntervalForLevel(int32 Level) const
{
	switch (FMath::Clamp(Level, 1, 3))
	{
	case 3:  return FMath::Max(0.05f, GeigerIntervalLevel3);
	case 2:  return FMath::Max(0.05f, GeigerIntervalLevel2);
	case 1:
	default: return FMath::Max(0.05f, GeigerIntervalLevel1);
	}
}

void ALDRadiationZone::SetProtectionFactor(float Factor)
{
	SetProtectionContribution(FName(TEXT("Manual")), Factor);
}

void ALDRadiationZone::SetProtectionContribution(FName SourceId, float Factor)
{
	// 防护贡献只写共享状态、与实例无关，统一走静态口一份逻辑。
	SetSharedProtectionContribution(SourceId, Factor);
}

void ALDRadiationZone::ClearProtectionContribution(FName SourceId)
{
	SharedState().ProtectionContributions.Remove(SourceId);
}

float ALDRadiationZone::GetProtectionFactor() const
{
	// 多来源边际递减合成：总阻挡 = 1 - Π(1 - 各贡献)。
	float Remaining = 1.f;
	for (const TPair<FName, float>& Pair :
		SharedState().ProtectionContributions)
	{
		Remaining *= (1.f - FMath::Clamp(Pair.Value, 0.f, 1.f));
	}
	return FMath::Clamp(1.f - Remaining, 0.f, 1.f);
}

void ALDRadiationZone::ClearRadiation()
{
	SetRadiationValue(0.f, /*bForceBroadcast=*/true);
	RefreshDriverAndTimers(); // 离区则停表，区内继续累积
}

float ALDRadiationZone::ReduceRadiation(float Amount)
{
	if (Amount <= 0.f)
	{
		return 0.f;
	}
	const float Before = SharedState().Value;
	SetRadiationValue(Before - Amount, /*bForceBroadcast=*/true);
	RefreshDriverAndTimers();
	return Before - SharedState().Value;
}

float ALDRadiationZone::AddRadiation(float Amount)
{
	if (Amount <= 0.f)
	{
		return 0.f;
	}
	const float Before = SharedState().Value;
	SetRadiationValue(Before + Amount, /*bForceBroadcast=*/true);
	RefreshDriverAndTimers(); // 值 >0 后衰减/掉血表须跑起来
	return SharedState().Value - Before;
}

void ALDRadiationZone::ResetForRespawn()
{
	SharedState().ProtectionContributions.Reset();
	SetRadiationValue(0.f, /*bForceBroadcast=*/true);
	RefreshDriverAndTimers();
}

void ALDRadiationZone::SetZoneRadius(float NewRadius)
{
	ZoneRadius = FMath::Max(100.f, NewRadius);
	SyncShapeAndVisuals();
}

FLDRadiationSaveData ALDRadiationZone::ExportState() const
{
	FLDRadiationSaveData Data;
	Data.RadiationValue = SharedState().Value;
	Data.SaveVersion = 1;
	return Data;
}

void ALDRadiationZone::ImportState(const FLDRadiationSaveData& Data)
{
	FLDRadiationSharedState& State = SharedState();
	// 读档分发可能先于区 BeginPlay：标记待导入，首个区 BeginPlay
	// 换 World 清零时保留本值；已在游戏 World 内则直接认领 World。
	if (UWorld* World = GetWorld())
	{
		if (World->IsGameWorld())
		{
			State.World = World;
			State.bHasPendingImport = false;
		}
		else
		{
			State.bHasPendingImport = true;
		}
	}
	else
	{
		State.bHasPendingImport = true;
	}
	// 未知高版本只读已知字段（当前仅 RadiationValue），钳制后广播；
	// 不标存档脏（读档本身不是状态变更，与感染组件同口径）。
	SetRadiationValue(Data.RadiationValue, /*bForceBroadcast=*/true);
	RefreshDriverAndTimers();
}

FLDRadiationSaveData ALDRadiationZone::ExportSharedState()
{
	FLDRadiationSaveData Data;
	Data.RadiationValue = SharedState().Value;
	Data.SaveVersion = 1;
	return Data;
}

void ALDRadiationZone::ImportSharedState(
	const FLDRadiationSaveData& Data, UWorld* World)
{
	// 有在册区：转调实例版，阈值钳制/广播/启表与既有口径一致。
	const TArray<ALDRadiationZone*> Zones = CollectValidZones();
	if (!Zones.IsEmpty())
	{
		Zones[0]->ImportState(Data);
		return;
	}
	// 无区在册（流式未加载/关卡未摆区）：直接写共享状态暂存，
	// 首个区 BeginPlay 保留导入值并接管（见 BeginPlay 的
	// bHasPendingImport 口径）；阶段按默认阈值判定，区就位后
	// 下一拍结算会按其配置重算。防护贡献不入档、不在此恢复。
	FLDRadiationSharedState& State = SharedState();
	if (World && World->IsGameWorld())
	{
		State.World = World;
		State.bHasPendingImport = false;
	}
	else
	{
		State.bHasPendingImport = true;
	}
	State.Value = FMath::Clamp(Data.RadiationValue, 0.f, 100.f);
	State.Stage = State.Value >= 75.f ? ELDRadiationStage::Severe
		: State.Value >= 50.f ? ELDRadiationStage::Moderate
		: State.Value >= 25.f ? ELDRadiationStage::Mild
		: ELDRadiationStage::Safe;
	State.LastBroadcastValue = State.Value;
}

void ALDRadiationZone::ResetSharedForRespawn()
{
	const TArray<ALDRadiationZone*> Zones = CollectValidZones();
	if (!Zones.IsEmpty())
	{
		Zones[0]->ResetForRespawn();
		return;
	}
	FLDRadiationSharedState& State = SharedState();
	State.ProtectionContributions.Reset();
	State.Value = 0.f;
	State.Stage = ELDRadiationStage::Safe;
	State.LastBroadcastValue = 0.f;
}

float ALDRadiationZone::GetSharedRadiationValue()
{
	return SharedState().Value;
}

float ALDRadiationZone::ReduceSharedRadiation(float Amount)
{
	if (Amount <= 0.f)
	{
		return 0.f;
	}
	// 有在册区：转调实例版，广播/停表口径与既有一致。
	const TArray<ALDRadiationZone*> Zones = CollectValidZones();
	if (!Zones.IsEmpty())
	{
		return Zones[0]->ReduceRadiation(Amount);
	}
	// 无区在册（流式未加载/关卡未摆区）：直接降共享值暂存，
	// 阶段按默认阈值 25/50/75 判定（与 ImportSharedState 无区
	// 口径一致）；无区即无广播对象，首个区 BeginPlay 接管后
	// 下一拍按其配置重算。不标存档脏与否由调用方（背包消耗
	// 已标脏）决定，本函数只改值。
	FLDRadiationSharedState& State = SharedState();
	const float Before = State.Value;
	State.Value = FMath::Clamp(Before - Amount, 0.f, 100.f);
	State.Stage = State.Value >= 75.f ? ELDRadiationStage::Severe
		: State.Value >= 50.f ? ELDRadiationStage::Moderate
		: State.Value >= 25.f ? ELDRadiationStage::Mild
		: ELDRadiationStage::Safe;
	State.LastBroadcastValue = State.Value;
	return Before - State.Value;
}

void ALDRadiationZone::SetSharedProtectionContribution(FName SourceId,
	float Factor)
{
	if (SourceId.IsNone())
	{
		UE_LOG(LogLDRadiationZone, Warning,
			TEXT("SetSharedProtectionContribution 的 SourceId 为空，已忽略。"));
		return;
	}
	FLDRadiationSharedState& State = SharedState();
	const float Clamped = FMath::Clamp(Factor, 0.f, 1.f);
	if (Clamped <= 0.f)
	{
		State.ProtectionContributions.Remove(SourceId);
	}
	else
	{
		State.ProtectionContributions.Add(SourceId, Clamped);
	}
}

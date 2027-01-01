#include "World/LDMotorcycle.h"
#include "Camera/CameraComponent.h"
#include "Components/BoxComponent.h"
#include "Components/CapsuleComponent.h"
#include "Components/SceneComponent.h"
#include "Components/SkeletalMeshComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/StaticMesh.h"
#include "Engine/World.h"
#include "GameFramework/Character.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "GameFramework/PlayerController.h"
#include "GameFramework/SpringArmComponent.h"
#include "Materials/MaterialInstanceDynamic.h"
// 摩托伤害批：骑手/感染者伤害直走既有受击结算通道（见头文件
// 类注释第 7 点），只在 cpp 引用、不进头文件防循环包含
#include "Combat/LDBossCharacter.h"
#include "Combat/LDCombatTypes.h"
#include "Combat/LDDamageReceiverComponent.h"
#include "LDInfectedCharacter.h"
#include "LDSurvivalComponent.h"
#include "Systems/LDWoundComponent.h"
#include "World/LDWaterVolume.h"

DEFINE_LOG_CATEGORY_STATIC(LogLDMotorcycle, Log, All);

namespace
{
// 占位拼装色（灰黄低饱和末世锈色，绝不白膜；FColor 为 sRGB，
// 构造 FLinearColor 时转线性，与净水器/收集器占位色同口径）
FLinearColor BodyColor() { return FLinearColor(FColor(104, 78, 58)); }   // 锈褐车身
FLinearColor TankColor() { return FLinearColor(FColor(92, 96, 70)); }    // 橄榄灰油箱
FLinearColor SeatColor() { return FLinearColor(FColor(70, 60, 50)); }    // 旧皮座椅
FLinearColor WheelColor() { return FLinearColor(FColor(42, 42, 44)); }   // 旧轮胎
FLinearColor ForkColor() { return FLinearColor(FColor(96, 94, 88)); }    // 灰铁前叉
} // namespace

ALDMotorcycle::ALDMotorcycle()
{
	PrimaryActorTick.bCanEverTick = true;
	PrimaryActorTick.bStartWithTickEnabled = false; // 默认关，骑乘才开

	// 盒碰撞根：Actor 原点在盒中心（离地约 55cm，贴地口径见
	// GroundClearance 默认值与 StepDrive）
	CollisionBox = CreateDefaultSubobject<UBoxComponent>(TEXT("CollisionBox"));
	RootComponent = CollisionBox;
	CollisionBox->InitBoxExtent(FVector(95.f, 35.f, 55.f));
	CollisionBox->SetCollisionEnabled(ECollisionEnabled::QueryAndPhysics);
	CollisionBox->SetCollisionObjectType(ECC_WorldDynamic);
	CollisionBox->SetCollisionResponseToAllChannels(ECR_Ignore);
	// Visibility：主角 Interact 射线命中；Pawn：防玩家穿车；
	// WorldStatic/WorldDynamic：驾驶 Sweep 撞墙/撞设施判定。
	// 不挡 Camera（第三人称相机可穿过车身防抖）、不挡武器
	// 通道（车不是掩体，受击走 TakeDamage/ApplyVehicleDamage）
	CollisionBox->SetCollisionResponseToChannel(ECC_Visibility, ECR_Block);
	CollisionBox->SetCollisionResponseToChannel(ECC_Pawn, ECR_Block);
	CollisionBox->SetCollisionResponseToChannel(ECC_WorldStatic, ECR_Block);
	CollisionBox->SetCollisionResponseToChannel(ECC_WorldDynamic, ECR_Block);

	VisualRoot = CreateDefaultSubobject<USceneComponent>(TEXT("VisualRoot"));
	VisualRoot->SetupAttachment(RootComponent);
	VisualRoot->SetRelativeLocation(FVector(0.f, 0.f, -55.f)); // 子件按地面原点设计

	Mesh = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("Mesh"));
	Mesh->SetupAttachment(VisualRoot);
	Mesh->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	Mesh->SetCastShadow(false); // 均衡档阴影预算留给建筑/角色

	SeatPoint = CreateDefaultSubobject<USceneComponent>(TEXT("SeatPoint"));
	SeatPoint->SetupAttachment(RootComponent);
	// 座高约 90cm（盒中心 55 + 35），与占位座椅顶（约 89）
	// 齐平；骑手原点在胶囊中心（约髋高），程序化骑姿在此
	// 基础上前倾+微移贴合（见 ApplyRiderPose），正式骑姿
	// 动画到位后在蓝图微调本点对齐座椅即可
	SeatPoint->SetRelativeLocation(FVector(-10.f, 0.f, 35.f));

	// 载具相机（完善批）：臂挂碰撞根、枢轴离地约 140
	// （盒中心 55 + 85）；臂长/FOV 构造期先按参数默认值
	// 落，蓝图改 RideCameraArmLength/RideCameraFov 后在
	// ActivateRideCamera 时再同步一次（防构造后改参不生效）。
	// 相机滞后开（驾驶转向平滑）；臂 Tick 默认关，仅玩家
	// 骑乘期间开（手机口径：无人骑乘零常驻）。相机本身
	// 不开任何后处理/渲染目标，均衡档无额外渲染负载。
	RideCameraBoom = CreateDefaultSubobject<USpringArmComponent>(
		TEXT("RideCameraBoom"));
	RideCameraBoom->SetupAttachment(RootComponent);
	RideCameraBoom->SetRelativeLocation(FVector(0.f, 0.f, 85.f));
	RideCameraBoom->TargetArmLength = RideCameraArmLength;
	RideCameraBoom->SocketOffset = FVector(0.f, 0.f, 40.f);
	RideCameraBoom->TargetOffset = FVector(80.f, 0.f, 30.f);
	RideCameraBoom->bUsePawnControlRotation = false; // 车非 Pawn，旋转手动同步
	RideCameraBoom->bEnableCameraLag = true;
	RideCameraBoom->CameraLagSpeed = 8.f;
	RideCameraBoom->bEnableCameraRotationLag = true;
	RideCameraBoom->CameraRotationLagSpeed = 10.f;
	RideCameraBoom->bDoCollisionTest = true; // Camera 通道探针防穿墙
	RideCameraBoom->SetComponentTickEnabled(false);

	RideCamera = CreateDefaultSubobject<UCameraComponent>(TEXT("RideCamera"));
	RideCamera->SetupAttachment(RideCameraBoom,
		USpringArmComponent::SocketName);
	RideCamera->FieldOfView = RideCameraFov;
	RideCamera->bUsePawnControlRotation = false;
	// 不抢占步行相机：只有上车切 ViewTarget 到本车时才成为
	// 视图（PlayerCameraManager 取 ViewTarget 上的相机组件）
	RideCamera->bAutoActivate = false;

	auto MakePlaceholder = [this](const TCHAR* Name) -> UStaticMeshComponent*
	{
		UStaticMeshComponent* Comp =
			CreateDefaultSubobject<UStaticMeshComponent>(Name);
		Comp->SetupAttachment(VisualRoot);
		Comp->SetCollisionEnabled(ECollisionEnabled::NoCollision);
		Comp->SetCastShadow(false);
		Comp->SetMobility(EComponentMobility::Movable);
		return Comp;
	};
	PlaceholderBody = MakePlaceholder(TEXT("PlaceholderBody"));
	PlaceholderTank = MakePlaceholder(TEXT("PlaceholderTank"));
	PlaceholderSeat = MakePlaceholder(TEXT("PlaceholderSeat"));
	PlaceholderFrontWheel = MakePlaceholder(TEXT("PlaceholderFrontWheel"));
	PlaceholderRearWheel = MakePlaceholder(TEXT("PlaceholderRearWheel"));
	PlaceholderFork = MakePlaceholder(TEXT("PlaceholderFork"));

	// 正式网格已落盘（Poly Pizza CC0，AssetManifest 第 14
	// 节）：约定路径与 import_cc0_assets.py 的
	// PolyPizza_Motorcycle 规则一致，导入后自动生效并按
	// 包围盒归一化贴地（ResolveVisual），加载不到走占位拼装
	VehicleMesh = TSoftObjectPtr<UStaticMesh>(FSoftObjectPath(
		TEXT("/Game/Vehicles/Imported/Motorcycle/SM_Motorcycle.SM_Motorcycle")));

	Fuel = InitialFuel;
	Health = MaxHealth;
}

void ALDMotorcycle::BeginPlay()
{
	Super::BeginPlay();
	if (MotorcycleId.IsNone())
	{
		// 没填 Id：按预置落点派生（10cm 粒度，同净水器口径）
		const FVector Loc = GetActorLocation();
		MotorcycleId = FName(*FString::Printf(TEXT("Motorcycle_Built_%d_%d"),
			FMath::RoundToInt(Loc.X / 10.f), FMath::RoundToInt(Loc.Y / 10.f)));
	}
	// BeginPlay 不重置 Fuel/Health：构造期已给初始值，读档由
	// ImportState 覆盖（同净水器不在 BeginPlay 刷满口径）
	ResolveVisual();
	RefreshTickGate();
}

void ALDMotorcycle::EndPlay(const EEndPlayReason::Type EndPlayReason)
{
	// 关卡卸载时若还在骑乘：只恢复骑手不广播（HUD 可能已销毁）
	if (AActor* Rider = CurrentRider.Get())
	{
		// 瞬切相机：本车即将销毁，混合的旧 ViewTarget 会失效，
		// 不给相机留指向已销毁 Actor 的混合状态
		RestoreRider(Rider, /*bPlaceBeside=*/false, /*bInstantCamera=*/true);
		CurrentRider.Reset();
	}
	Super::EndPlay(EndPlayReason);
}

void ALDMotorcycle::Tick(float DeltaSeconds)
{
	Super::Tick(DeltaSeconds);
	StepDrive(DeltaSeconds);
	SyncRideCameraRotation(); // 触屏拖动视角跟随（仅骑乘 Tick 内）
	RefreshTickGate(); // 滑停且无人骑乘时自关 Tick 休眠
}

float ALDMotorcycle::TakeDamage(float DamageAmount,
	struct FDamageEvent const& DamageEvent,
	class AController* EventInstigator, AActor* DamageCauser)
{
	Super::TakeDamage(DamageAmount, DamageEvent, EventInstigator, DamageCauser);
	return ApplyVehicleDamage(DamageAmount, DamageCauser);
}

bool ALDMotorcycle::Interact(AActor* Interactor)
{
	if (!Interactor)
	{
		return false;
	}
	if (CurrentRider.Get() == Interactor)
	{
		return TryDismount(Interactor);
	}
	return TryMount(Interactor);
}

bool ALDMotorcycle::TryMount(AActor* Rider)
{
	if (!Rider || CurrentRider.IsValid() || IsWrecked())
	{
		if (Rider && IsWrecked())
		{
			BroadcastMessage(TEXT("摩托车报废了，先修好它"));
		}
		return false;
	}
	if (FVector::Dist(Rider->GetActorLocation(), GetActorLocation()) > InteractRange)
	{
		return false;
	}
	CurrentRider = Rider;
	// 通用附着处理：附着座位+关移动/碰撞+程序化骑姿+载具
	// 相机（HUD/输入仍走委托，见头文件集成约定）
	Rider->AttachToComponent(SeatPoint,
		FAttachmentTransformRules::SnapToTargetNotIncludingScale);
	if (ACharacter* Character = Cast<ACharacter>(Rider))
	{
		if (UCharacterMovementComponent* Move = Character->GetCharacterMovement())
		{
			Move->StopMovementImmediately(); // 清步行残留速度，防下车窜出
			Move->DisableMovement();
		}
	}
	Rider->SetActorEnableCollision(false); // 防胶囊与车盒互推
	ApplyRiderPose(Rider);
	ActivateRideCamera(Rider); // 非玩家骑手内部跳过
	// 上车瞬间伤害宽限：附着贴座的位移/贴地修正不结算坠落
	// 与碰撞，宽限内开始的腾空段整段免结算（见头文件参数）
	ResetImpactTracking(/*bStartGrace=*/true);
	InputThrottle = 0.f;
	InputSteer = 0.f;
	InputBrake = 0.f;
	RefreshTickGate();
	OnMountedChanged.Broadcast(this, Rider, true);
	ReceiveMountedChanged(Rider, true);
	if (!HasFuel())
	{
		BroadcastMessage(TEXT("没油了，加了油才能开"));
	}
	return true;
}

bool ALDMotorcycle::TryDismount(AActor* Rider, bool bInstantCamera)
{
	AActor* Who = Rider ? Rider : CurrentRider.Get();
	if (!Who || CurrentRider.Get() != Who)
	{
		return false;
	}
	CurrentRider.Reset();
	RestoreRider(Who, /*bPlaceBeside=*/true, bInstantCamera);
	InputThrottle = 0.f;
	InputSteer = 0.f;
	InputBrake = 0.f;
	RefreshTickGate(); // 车未停则继续滑行 Tick，滑停自关
	OnMountedChanged.Broadcast(this, Who, false);
	ReceiveMountedChanged(Who, false);
	return true;
}

void ALDMotorcycle::RestoreRider(AActor* Rider, bool bPlaceBeside,
	bool bInstantCamera)
{
	if (!Rider)
	{
		return;
	}
	// 先恢复骑姿网格变换（附着状态下改相对变换与下车后改
	// 等效，先做防 Detach 后引用失效），再切回步行相机
	RestoreRiderPose();
	Rider->DetachFromActor(FDetachmentTransformRules::KeepWorldTransform);
	if (bPlaceBeside)
	{
		// 落点候选：左侧（默认下车侧）-> 右侧（左侧贴墙时）
		// -> 车后；逐个探地面并做胶囊重叠测试防卡地形/嵌墙，
		// 全卡时仍用左侧（把人困在车上更糟，落地后玩家可
		// 自行走出；碰撞恢复后 CharacterMovement 会解穿透）
		const FVector Candidates[] = {
			GetActorLocation() - GetActorRightVector() * 120.f,
			GetActorLocation() + GetActorRightVector() * 120.f,
			GetActorLocation() - GetActorForwardVector() * 170.f };
		// 胶囊半高读骑手真值（主角 96），非 Character 用 96 兜底
		float CapsuleHalfHeight = 96.f;
		if (const ACharacter* Character = Cast<ACharacter>(Rider))
		{
			if (const UCapsuleComponent* Capsule =
					Character->GetCapsuleComponent())
			{
				CapsuleHalfHeight = Capsule->GetScaledCapsuleHalfHeight();
			}
		}
		FVector Chosen = Candidates[0];
		bool bFoundClear = false;
		for (const FVector& Candidate : Candidates)
		{
			float GroundZ = 0.f;
			const float CandidateZ = ProbeGroundZ(Candidate, GroundZ)
				? GroundZ + CapsuleHalfHeight + 5.f // 留 5cm 防嵌地
				: GetActorLocation().Z + 40.f; // 探不到地面不扔进地下
			const FVector Spot(Candidate.X, Candidate.Y, CandidateZ);
			if (!bFoundClear)
			{
				Chosen = Spot; // 先记首选，全卡时用它兜底
			}
			if (IsDismountSpotClear(Spot, Rider))
			{
				Chosen = Spot;
				bFoundClear = true;
				break;
			}
		}
		Rider->SetActorLocation(Chosen,
			false, nullptr, ETeleportType::TeleportPhysics);
		Rider->SetActorRotation(FRotator(0.f, GetActorRotation().Yaw, 0.f));
	}
	Rider->SetActorEnableCollision(true);
	if (ACharacter* Character = Cast<ACharacter>(Rider))
	{
		if (UCharacterMovementComponent* Move = Character->GetCharacterMovement())
		{
			Move->StopMovementImmediately();
			Move->SetMovementMode(EMovementMode::MOVE_Walking);
		}
	}
	DeactivateRideCamera(Rider, bInstantCamera); // 切回骑手 Pawn 相机（非玩家跳过）
}

bool ALDMotorcycle::IsDismountSpotClear(const FVector& Location,
	const AActor* Rider) const
{
	const UWorld* World = GetWorld();
	if (!World)
	{
		return true; // 无世界（销毁期）不拦下车
	}
	// 胶囊形按主角规格（半径 42/半高 96）略缩一圈测试：
	// 贴墙但能站的位置不误判为卡死
	FCollisionQueryParams Params(SCENE_QUERY_STAT(LDMotorcycleDismount),
		/*bTraceComplex=*/false, this);
	if (Rider)
	{
		Params.AddIgnoredActor(Rider);
	}
	return !World->OverlapBlockingTestByChannel(Location, FQuat::Identity,
		ECC_Pawn, FCollisionShape::MakeCapsule(38.f, 90.f), Params);
}

void ALDMotorcycle::ActivateRideCamera(AActor* Rider)
{
	APawn* Pawn = Cast<APawn>(Rider);
	APlayerController* PC = Pawn
		? Cast<APlayerController>(Pawn->GetController()) : nullptr;
	if (!PC || !RideCameraBoom || !RideCamera)
	{
		return; // NPC/无控制器骑手不切相机（步行相机不受影响）
	}
	// 蓝图改过的臂长/FOV 在此同步（构造期默认值可能已被覆盖）
	RideCameraBoom->TargetArmLength = RideCameraArmLength;
	RideCamera->FieldOfView = RideCameraFov;
	// Controller 朝向对齐车头、略俯视：相机落在车后上方，
	// 触屏拖动视角此后改 Controller 旋转、Tick 同步给臂
	PC->SetControlRotation(FRotator(-8.f, GetActorRotation().Yaw, 0.f));
	bRideCameraActive = true; // 先置标记，Sync 才不被自身守卫挡掉
	SyncRideCameraRotation();
	RideCameraBoom->SetComponentTickEnabled(true);
	PC->SetViewTargetWithBlend(this, RideCameraBlendSeconds);
}

void ALDMotorcycle::DeactivateRideCamera(AActor* Rider, bool bInstantCamera)
{
	if (RideCameraBoom)
	{
		RideCameraBoom->SetComponentTickEnabled(false); // 休眠零常驻
	}
	if (!bRideCameraActive)
	{
		return;
	}
	bRideCameraActive = false;
	APawn* Pawn = Cast<APawn>(Rider);
	APlayerController* PC = Pawn
		? Cast<APlayerController>(Pawn->GetController()) : nullptr;
	if (!PC || !Pawn)
	{
		return; // 控制器已销毁（关卡卸载）不硬切
	}
	// 朝向对齐车头再切回步行相机，防 bUseControllerRotationYaw
	// 让主角瞬间扭回上车前朝向；俯仰保留玩家当前视角
	const float Pitch = PC->GetControlRotation().Pitch;
	PC->SetControlRotation(FRotator(Pitch, GetActorRotation().Yaw, 0.f));
	// 瞬切（混合 0 秒）：死亡/重生传送/读档落位时骑手马上
	// 不在车边，混合会被死亡界面暂停冻结、解除后从车位
	// 扫向新位置；瞬切让 ViewTarget 当刻落回主角 Pawn，
	// 死亡界面与重生后视角都只认主角，不卡在摩托上
	PC->SetViewTargetWithBlend(Pawn,
		bInstantCamera ? 0.f : RideCameraBlendSeconds);
}

void ALDMotorcycle::SyncRideCameraRotation()
{
	if (!bRideCameraActive || !RideCameraBoom)
	{
		return;
	}
	const APawn* Pawn = Cast<APawn>(CurrentRider.Get());
	const AController* Controller = Pawn ? Pawn->GetController() : nullptr;
	if (!Controller)
	{
		return;
	}
	// 触屏 TouchLook/键鼠 Look 改的都是 Controller 旋转；
	// 车非 Pawn、SpringArm 不自动跟随，故驾驶 Tick 内同步
	// （一帧一次旋转赋值）。只取 Yaw/Pitch、Roll 归零防晕
	const FRotator Control = Controller->GetControlRotation();
	RideCameraBoom->SetWorldRotation(
		FRotator(Control.Pitch, Control.Yaw, 0.f));
}

void ALDMotorcycle::ApplyRiderPose(AActor* Rider)
{
	if (!bUseProceduralRiderPose || bRiderPoseApplied)
	{
		return;
	}
	ACharacter* Character = Cast<ACharacter>(Rider);
	USkeletalMeshComponent* MeshComp = Character
		? Character->GetMesh() : nullptr;
	if (!MeshComp)
	{
		return; // 无骨骼网格骑手保持站姿附着，不假装有骑姿
	}
	SavedRiderMeshTransform = MeshComp->GetRelativeTransform();
	PosedRiderMesh = MeshComp;
	// 前倾在骑手 Actor 空间合成（LeanQuat * 原旋转），不依赖
	// 网格自身朝向约定（蓝图网格 Yaw -90 等）；偏移加在原
	// 相对位置上。护甲表现件挂根组件不随网格前倾，属已知
	// 粗糙点，正式 AnimBP 骑姿到位后整套替换
	const FQuat LeanQuat(FRotator(RiderPoseLeanPitchDegrees, 0.f, 0.f));
	const FTransform PoseTransform(
		LeanQuat * SavedRiderMeshTransform.GetRotation(),
		SavedRiderMeshTransform.GetLocation() + RiderPoseMeshOffset,
		SavedRiderMeshTransform.GetScale3D());
	MeshComp->SetRelativeTransform(PoseTransform);
	bRiderPoseApplied = true;
}

void ALDMotorcycle::RestoreRiderPose()
{
	if (!bRiderPoseApplied)
	{
		return;
	}
	bRiderPoseApplied = false;
	if (USkeletalMeshComponent* MeshComp = PosedRiderMesh.Get())
	{
		MeshComp->SetRelativeTransform(SavedRiderMeshTransform);
	}
	PosedRiderMesh.Reset();
}

FText ALDMotorcycle::GetInteractPrompt() const
{
	if (IsWrecked())
	{
		// 报废车 Interact 直达维修（主角侧分发），提示带
		// 真实造价，点之前就知道要花多少废铁
		return FText::FromString(FString::Printf(
			TEXT("维修摩托车（需废铁×%d）"), GetRepairScrapCost()));
	}
	if (CurrentRider.IsValid())
	{
		return FText::FromString(TEXT("下车"));
	}
	// 油量+耐久一并报：受损车上车前就看得见耐久，步行
	// 维修钮的造价与此同源（GetRepairScrapCost）
	if (!HasFuel())
	{
		return FText::FromString(FString::Printf(
			TEXT("骑摩托车（没油·耐久 %d%%）"),
			FMath::RoundToInt(GetHealth01() * 100.f)));
	}
	return FText::FromString(FString::Printf(
		TEXT("骑摩托车（油量 %d·耐久 %d%%）"),
		FMath::RoundToInt(Fuel),
		FMath::RoundToInt(GetHealth01() * 100.f)));
}

void ALDMotorcycle::SetDriveInput(float Throttle, float Steer, float Brake)
{
	InputThrottle = FMath::Clamp(Throttle, -1.f, 1.f);
	InputSteer = FMath::Clamp(Steer, -1.f, 1.f);
	InputBrake = FMath::Clamp(Brake, 0.f, 1.f);
}

float ALDMotorcycle::AddFuel(float Amount)
{
	if (Amount <= 0.f || Fuel >= 100.f)
	{
		return 0.f;
	}
	const float Added = FMath::Min(Amount, 100.f - Fuel);
	Fuel += Added;
	if (Fuel > LowFuelThreshold)
	{
		bLowFuelWarned = false;
	}
	OnFuelChanged.Broadcast(this, Fuel);
	return Added;
}

float ALDMotorcycle::ApplyVehicleDamage(float Amount, AActor* DamageCauser)
{
	(void)DamageCauser; // 预留：仇恨/统计集成时用
	if (Amount <= 0.f || Health <= 0.f)
	{
		return 0.f;
	}
	const float Applied = FMath::Min(Amount, Health);
	const bool bWasSmoking = IsSmoking();
	Health -= Applied;
	OnHealthChanged.Broadcast(this, Health);
	if (Health <= 0.f)
	{
		CurrentSpeed = 0.f;
		BroadcastMessage(TEXT("摩托车报废了"));
		ReceiveWrecked();
		if (CurrentRider.IsValid())
		{
			TryDismount(CurrentRider.Get());
		}
		RefreshTickGate();
	}
	else if (!bWasSmoking && IsSmoking())
	{
		BroadcastMessage(TEXT("摩托车冒烟了，耐久很低"));
	}
	return Applied;
}

float ALDMotorcycle::Repair(float Amount)
{
	if (Amount <= 0.f || Health >= MaxHealth)
	{
		return 0.f;
	}
	const float Applied = FMath::Min(Amount, MaxHealth - Health);
	Health += Applied;
	OnHealthChanged.Broadcast(this, Health);
	return Applied;
}

FLDMotorcycleSaveData ALDMotorcycle::ExportState() const
{
	FLDMotorcycleSaveData Data;
	Data.MotorcycleId = MotorcycleId;
	Data.Location = GetActorLocation();
	Data.YawDegrees = GetActorRotation().Yaw;
	Data.Fuel = Fuel;
	Data.Health = Health;
	return Data;
}

void ALDMotorcycle::ImportState(const FLDMotorcycleSaveData& Data)
{
	// 防御：读档时序下一般无人骑乘；若有人先强制下车再落位
	// （瞬切相机：本车马上瞬移到存档位置，混合会从旧车位
	// 扫向骑手，读档后视角不该飞）
	if (CurrentRider.IsValid())
	{
		TryDismount(CurrentRider.Get(), /*bInstantCamera=*/true);
	}
	// MotorcycleId 以本台配置/派生为准，不被存档覆盖（对号用）
	Fuel = FMath::Clamp(Data.Fuel, 0.f, 100.f);
	Health = FMath::Clamp(Data.Health, 0.f, MaxHealth);
	CurrentSpeed = 0.f;
	CurrentLeanDegrees = 0.f;
	bLowFuelWarned = Fuel <= LowFuelThreshold;
	SetActorLocation(Data.Location, false, nullptr,
		ETeleportType::TeleportPhysics);
	SetActorRotation(FRotator(0.f, Data.YawDegrees, 0.f));
	// 读档落点贴地：存档位置可能在腾空途中/地形微调后悬空，
	// 600cm 内有地面直接落到地面，不让读档变成一次坠落；
	// 更深的悬空靠下方宽限段免结算兜底
	float GroundZ = 0.f;
	if (ProbeGroundZBelow(GetActorLocation(), 600.f, GroundZ))
	{
		const float TargetZ = GroundZ + GroundClearance + 55.f;
		if (TargetZ < GetActorLocation().Z)
		{
			SetActorLocation(FVector(GetActorLocation().X,
				GetActorLocation().Y, TargetZ), false, nullptr,
				ETeleportType::TeleportPhysics);
		}
	}
	ResetImpactTracking(/*bStartGrace=*/true);
	ApplyLean(1.f); // 侧倾回正（Delta 取大值直接到位）
	RefreshTickGate();
}

void ALDMotorcycle::StepDrive(float DeltaSeconds)
{
	if (DeltaSeconds <= 0.f)
	{
		return;
	}
	const bool bHasRider = CurrentRider.IsValid();
	const bool bEngineOn = bHasRider && HasFuel() && !IsWrecked();

	// 外部传送跳变检测：单帧 Z 变化远超终端速度所能达到的
	// 位移 = 被外部代码瞬移（快速旅行骑乘中禁止、读档走
	// ImportState 自带宽限，此为兜底），清坠落跟踪并开宽限，
	// 防传送落点按旧顶点误结算坠落
	if (bHasLastStepZ)
	{
		const float MaxFallStep = FMath::Max(300.f,
			FallTerminalSpeed * DeltaSeconds * 1.5f);
		if (FMath::Abs(GetActorLocation().Z - LastStepZ) > MaxFallStep)
		{
			ResetImpactTracking(/*bStartGrace=*/true);
		}
	}

	// —— 速度积分（腾空期油门/刹车/滑行阻力都不生效：
	// 车轮离地无驱动力，水平速度保持到落地）——
	if (InputBrake > 0.f && bHasRider && !bAirborne)
	{
		// 刹车只减速不倒车（倒车走负油门，见 SetDriveInput）
		const float Decel = BrakeDeceleration * InputBrake * DeltaSeconds;
		CurrentSpeed = FMath::Abs(CurrentSpeed) <= Decel
			? 0.f
			: CurrentSpeed - FMath::Sign(CurrentSpeed) * Decel;
	}
	else if (bEngineOn && !bAirborne && !FMath::IsNearlyZero(InputThrottle))
	{
		CurrentSpeed += InputThrottle * Acceleration * DeltaSeconds;
		// 燃料消耗随油门负载（怠速不耗油，省一拍广播防刷屏）
		const float Before = Fuel;
		Fuel = FMath::Max(0.f, Fuel
			- FuelConsumePerSec * FMath::Abs(InputThrottle) * DeltaSeconds);
		if (Before > LowFuelThreshold && Fuel <= LowFuelThreshold
			&& Fuel > 0.f && !bLowFuelWarned)
		{
			bLowFuelWarned = true;
			BroadcastMessage(TEXT("油量很低，找油桶加油"));
			OnFuelChanged.Broadcast(this, Fuel);
		}
		if (Before > 0.f && Fuel <= 0.f)
		{
			BroadcastMessage(TEXT("没油了，摩托车熄火了"));
			OnFuelChanged.Broadcast(this, Fuel);
			ReceiveEngineStalled();
		}
	}
	else if (!bAirborne)
	{
		// 松油门/无人/无油：滑行阻力减速
		const float Decel = CoastDeceleration * DeltaSeconds;
		CurrentSpeed = FMath::Abs(CurrentSpeed) <= Decel
			? 0.f
			: CurrentSpeed - FMath::Sign(CurrentSpeed) * Decel;
	}
	CurrentSpeed = FMath::Clamp(CurrentSpeed,
		-MaxReverseSpeed, MaxForwardSpeed);

	// —— 转向（随速衰减；静止/腾空不转，倒车方向自然反转）——
	if (bHasRider && !bAirborne && FMath::Abs(CurrentSpeed) > 10.f
		&& !FMath::IsNearlyZero(InputSteer))
	{
		const float Speed01 = FMath::Clamp(
			FMath::Abs(CurrentSpeed) / FMath::Max(MaxForwardSpeed, 1.f),
			0.f, 1.f);
		const float SteerRate = MaxSteerDegreesPerSec
			* FMath::Lerp(1.f, HighSpeedSteerFraction, Speed01);
		const float YawDelta = InputSteer * SteerRate * DeltaSeconds
			* FMath::Sign(CurrentSpeed);
		FRotator Rot = GetActorRotation();
		Rot.Yaw += YawDelta;
		Rot.Pitch = 0.f;
		Rot.Roll = 0.f;
		SetActorRotation(Rot);
	}

	// —— 位移 + 贴地/腾空（Sweep 撞击结算见 HandleSweepImpact；
	// 静止且贴地时整段跳过，零射线开销）——
	if (!FMath::IsNearlyZero(CurrentSpeed) || bAirborne)
	{
		const float CurrentZ = GetActorLocation().Z;
		FVector NewLocation = GetActorLocation()
			+ GetActorForwardVector() * CurrentSpeed * DeltaSeconds;
		// 单条向下射线（仅骑乘/滑行/腾空 Tick 内）；腾空时按
		// 下落速度加长下探，防高速下落一帧穿过地面漏检落地
		const float DownProbe = bAirborne
			? FMath::Max(GroundProbeDistance,
				FMath::Abs(VerticalSpeed) * DeltaSeconds + 120.f)
			: GroundProbeDistance;
		float GroundZ = 0.f;
		const bool bFoundGround =
			ProbeGroundZBelow(NewLocation, DownProbe, GroundZ);
		const float TargetZ = GroundZ + GroundClearance + 55.f;
		bool bLandingThisFrame = false;
		float LandingFallHeightCm = 0.f;
		if (!bAirborne)
		{
			if (!bFoundGround
				|| TargetZ < CurrentZ - AirborneGroundDropCm)
			{
				// 冲出断崖/地面塌陷：进入腾空，本帧起重力积分。
				// 宽限期内开始的腾空段整段免结算（读档落点/
				// 上车贴座防误伤，见 ImpactGraceSeconds）
				bAirborne = true;
				VerticalSpeed = 0.f;
				FallApexZ = CurrentZ;
				FallPeakDownwardSpeed = 0.f;
				bFallGraceExempt = IsInImpactGrace();
			}
			else
			{
				// 平滑上下坡，防台阶/碎石面抖动
				NewLocation.Z = FMath::FInterpTo(CurrentZ,
					TargetZ, DeltaSeconds, 8.f);
			}
		}
		if (bAirborne)
		{
			VerticalSpeed = FMath::Max(
				VerticalSpeed - FallGravityCmPerSecSq * DeltaSeconds,
				-FallTerminalSpeed);
			FallPeakDownwardSpeed = FMath::Max(FallPeakDownwardSpeed,
				-VerticalSpeed);
			NewLocation.Z = CurrentZ + VerticalSpeed * DeltaSeconds;
			FallApexZ = FMath::Max(FallApexZ, NewLocation.Z);
			if (bFoundGround && NewLocation.Z <= TargetZ)
			{
				// 落地：落差取顶点落差与落地速度等效高度较大
				// 者（同主角 Landed 口径），结算在位移完成后
				NewLocation.Z = TargetZ;
				const float SpeedHeightCm = FallPeakDownwardSpeed
					* FallPeakDownwardSpeed
					/ (2.f * FMath::Max(FallGravityCmPerSecSq, 1.f));
				LandingFallHeightCm = FMath::Max(
					FallApexZ - TargetZ, SpeedHeightCm);
				bLandingThisFrame = true;
				bAirborne = false;
				VerticalSpeed = 0.f;
			}
		}
		FHitResult Hit;
		SetActorLocation(NewLocation, /*bSweep=*/true, &Hit);
		if (Hit.bBlockingHit)
		{
			CurrentSpeed *= HandleSweepImpact(Hit, CurrentSpeed);
		}
		if (bLandingThisFrame)
		{
			SettleFallLanding(LandingFallHeightCm);
		}
	}

	LastStepZ = GetActorLocation().Z;
	bHasLastStepZ = true;
	ApplyLean(DeltaSeconds);
}

bool ALDMotorcycle::ProbeGroundZ(const FVector& AtLocation,
	float& OutGroundZ) const
{
	return ProbeGroundZBelow(AtLocation, GroundProbeDistance, OutGroundZ);
}

bool ALDMotorcycle::ProbeGroundZBelow(const FVector& AtLocation,
	float DownDistance, float& OutGroundZ) const
{
	const UWorld* World = GetWorld();
	if (!World)
	{
		return false;
	}
	const FVector Start(AtLocation.X, AtLocation.Y,
		AtLocation.Z + GroundProbeDistance);
	const FVector End(AtLocation.X, AtLocation.Y,
		AtLocation.Z - FMath::Max(DownDistance, 0.f));
	FCollisionQueryParams Params(SCENE_QUERY_STAT(LDMotorcycleGround),
		/*bTraceComplex=*/false, this);
	if (AActor* Rider = CurrentRider.Get())
	{
		Params.AddIgnoredActor(Rider);
	}
	FHitResult Hit;
	if (World->LineTraceSingleByChannel(Hit, Start, End,
		ECC_WorldStatic, Params))
	{
		OutGroundZ = Hit.ImpactPoint.Z;
		return true;
	}
	return false;
}

void ALDMotorcycle::ResetImpactTracking(bool bStartGrace)
{
	bAirborne = false;
	VerticalSpeed = 0.f;
	FallApexZ = GetActorLocation().Z;
	FallPeakDownwardSpeed = 0.f;
	bFallGraceExempt = false;
	LastStepZ = GetActorLocation().Z;
	bHasLastStepZ = true;
	if (bStartGrace && GetWorld())
	{
		ImpactGraceUntilTime = GetWorld()->GetTimeSeconds()
			+ FMath::Max(ImpactGraceSeconds, 0.f);
	}
}

bool ALDMotorcycle::IsInImpactGrace() const
{
	return GetWorld()
		&& GetWorld()->GetTimeSeconds() < ImpactGraceUntilTime;
}

float ALDMotorcycle::ApplyRiderImpactDamage(AActor* Rider, float Damage,
	bool bFallDamage, float EffectiveExcessCm,
	const FVector& HitLocation, const FVector& HitDirection)
{
	if (!Rider || Damage <= 0.f)
	{
		return 0.f;
	}
	ULDSurvivalComponent* Survival =
		Rider->FindComponentByClass<ULDSurvivalComponent>();
	ULDDamageReceiverComponent* Receiver =
		Rider->FindComponentByClass<ULDDamageReceiverComponent>();
	const bool bAliveBefore = Survival ? Survival->IsAlive()
		: (Receiver && Receiver->IsAlive());
	if (!bAliveBefore)
	{
		return 0.f; // 已死亡骑手不重复结算（死亡下车路径兜底）
	}
	ULDWoundComponent* Wound =
		Rider->FindComponentByClass<ULDWoundComponent>();
	const ELDBleedingLevel BleedingBefore = Wound
		? Wound->GetBleedingLevel() : ELDBleedingLevel::None;
	float FinalDamage = 0.f;
	if (Receiver)
	{
		// Fall 类型：护甲不减/不损耗耐久、死因记坠落、出血骰
		// 在受击结算内掷（重击骨折骰对 Fall 跳过，骨折下方
		// 按落差单独掷，防双骰叠加，同主角 Landed）。
		// Environment 类型（碰撞）：护甲正常减伤、出血与重击
		// 骨折骰走伤势组件既有通道。碰撞 Instigator 记摩托
		// 本体供分类层判车祸死因；坠落留空（Fall 类型已分类）。
		FLDDamageInfo Info;
		Info.BaseDamage = Damage;
		Info.DamageType = bFallDamage
			? ELDDamageType::Fall : ELDDamageType::Environment;
		Info.Instigator = bFallDamage ? nullptr : this;
		Info.HitZone = ELDHitZone::Body; // 倍率 1，不借四肢打折
		Info.HitLocation = HitLocation;
		Info.HitDirection = HitDirection;
		FinalDamage = Receiver->ApplyDamageInfo(Info);
	}
	else if (Survival)
	{
		// 受击组件缺失（蓝图误删）兜底直扣生存组件，死因仍
		// 分类；出血/骨折骰随受击通道缺席，如实不补（骨折
		// 下方仍可掷，伤势组件独立存在时不浪费）
		Survival->ApplyDamageFromSource(Damage,
			/*bAudibleHurt=*/true,
			bFallDamage ? ELDDamageSource::Fall
				: ELDDamageSource::MotorcycleCrash,
			bFallDamage ? TEXT("坠落") : TEXT("摩托车祸"));
		FinalDamage = Damage;
	}
	if (FinalDamage <= 0.f)
	{
		return 0.f; // 抗性/护甲完全挡下
	}
	const bool bAliveAfter = Survival ? Survival->IsAlive()
		: (Receiver && Receiver->IsAlive());
	bool bFractured = false;
	if (bFallDamage && Wound && bAliveAfter)
	{
		// 传入落差以伤势组件自身安全高度为基准对齐其概率
		// 插值，涉水折扣已折进 EffectiveExcessCm（同主角）
		bFractured = Wound->NotifyFallLanding(
			Wound->FallSafeHeightCm + EffectiveExcessCm);
	}
	// Toast 同主角口径：出血/骨折新触发时伤势委托已发提示，
	// 不叠发盖掉它；都未触发且存活才发，死亡走死亡界面
	const bool bNewBleeding = Wound
		&& Wound->GetBleedingLevel() != BleedingBefore;
	if (bAliveAfter && !bFractured && !bNewBleeding)
	{
		BroadcastMessage(FString::Printf(
			bFallDamage ? TEXT("摔伤了（-%d）") : TEXT("撞伤了（-%d）"),
			FMath::Max(1, FMath::RoundToInt(FinalDamage))));
	}
	return FinalDamage;
}

void ALDMotorcycle::SettleFallLanding(float FallHeightCm)
{
	const bool bGraceExempt = bFallGraceExempt;
	bFallGraceExempt = false;
	FallPeakDownwardSpeed = 0.f;
	FallApexZ = GetActorLocation().Z;
	if (bGraceExempt || FallHeightCm <= FMath::Max(FallSafeHeightCm, 0.f))
	{
		return; // 宽限段/安全落差内零伤、不掷骨折骰
	}
	AActor* Rider = CurrentRider.Get();
	// 涉水折扣同主角档位：查水域共享涉水状态。已知局限：
	// 骑乘中骑手碰撞关闭，水域登记可能滞后/未登记，此时按
	// 干地结算（不做落地射线查水面，水域盒无碰撞查不到）
	const ELDWadingDepth WadingDepth = Rider
		? ALDWaterVolume::GetPlayerWadingDepth(Rider)
		: ELDWadingDepth::None;
	const float WaterMultiplier = WadingDepth == ELDWadingDepth::Deep
		? FMath::Clamp(FallDeepWaterMultiplier, 0.f, 1.f)
		: WadingDepth == ELDWadingDepth::Shallow
			? FMath::Clamp(FallShallowWaterMultiplier, 0.f, 1.f) : 1.f;
	// 超安全高度部分打折后同时决定骑手扣血、骨折落差与车辆
	// 耐久损耗，三口径一致（同主角涉水处理思路）
	const float EffectiveExcessCm =
		(FallHeightCm - FMath::Max(FallSafeHeightCm, 0.f)) * WaterMultiplier;
	// 骑手先结算：车辆耐久归零会触发自动下车，先扣车辆会把
	// 骑手甩下车再按步行坠落二次结算。骑手致死时死亡下车
	// 同步发生，车辆损耗照常落账（车留坠崖现场）
	const float RiderDamage = Rider
		? ApplyRiderImpactDamage(Rider,
			EffectiveExcessCm * FMath::Max(FallDamagePerCmBeyondSafe, 0.f),
			/*bFallDamage=*/true, EffectiveExcessCm,
			GetActorLocation(), FVector(0.f, 0.f, -1.f))
		: 0.f;
	const float VehicleDamage = ApplyVehicleDamage(FMath::Min(
		EffectiveExcessCm * FMath::Max(FallVehicleDamagePerCm, 0.f),
		FMath::Max(FallVehicleDamageCap, 0.f)));
	UE_LOG(LogLDMotorcycle, Log,
		TEXT("骑乘坠落落地: 落差 %.0fcm 涉水档 %d 骑手扣血 %.1f "
			"车辆耐久 -%.1f（耐久 %.0f/%.0f）"),
		FallHeightCm, static_cast<int32>(WadingDepth), RiderDamage,
		VehicleDamage, Health, MaxHealth);
	ReceiveFallLanded(FallHeightCm, RiderDamage, VehicleDamage);
	RefreshTickGate(); // 落地后无人骑乘且停稳即关 Tick
}

float ALDMotorcycle::HandleSweepImpact(const FHitResult& Hit,
	float PreHitSpeed)
{
	// 地面/坡面法线命中（贴地平滑滞后时扫到坡面）不是碰撞，
	// 不结算不卸速，下一帧贴地射线把车身抬上坡面
	if (Hit.Normal.Z > 0.7f)
	{
		return 1.f;
	}
	// 接近速度 = 速度沿撞击法线反方向的分量：正面撞墙等于
	// 车速、侧面刮擦近零（零伤防误伤的核心判据），倒车同理
	const FVector Velocity = GetActorForwardVector() * PreHitSpeed;
	const float ClosingSpeed = FMath::Max(
		-FVector::DotProduct(Velocity, Hit.Normal), 0.f);
	const double Now = GetWorld() ? GetWorld()->GetTimeSeconds() : 0.0;
	const bool bGrace = IsInImpactGrace();
	AActor* HitActor = Hit.GetActor();

	// 撞感染者（Boss 是感染者子类，明确排除：碾压首领不成立，
	// 按硬障碍结算骑手/车辆，Boss 本身不吃碾压伤）
	ALDInfectedCharacter* Infected = Cast<ALDInfectedCharacter>(HitActor);
	if (Infected && !Cast<ALDBossCharacter>(HitActor))
	{
		if (!bGrace && ClosingSpeed > RamSafeClosingSpeed
			&& Now - LastRamSettleTime >= RamCooldownSeconds)
		{
			LastRamSettleTime = Now;
			const float RamDamage = FMath::Min(
				(ClosingSpeed - RamSafeClosingSpeed)
					* FMath::Max(RamDamagePerSpeed, 0.f),
				FMath::Max(RamDamageCap, 0.f));
			FLDDamageInfo Info;
			Info.BaseDamage = RamDamage;
			Info.DamageType = ELDDamageType::Environment;
			Info.HitZone = ELDHitZone::Body;
			Info.KnockbackImpulse = FMath::Min(
				ClosingSpeed * FMath::Max(RamKnockbackFactor, 0.f),
				FMath::Max(RamKnockbackCap, 0.f));
			Info.StaggerPower = RamDamage;
			Info.HitLocation = Hit.ImpactPoint;
			Info.HitDirection = GetActorForwardVector()
				* FMath::Sign(PreHitSpeed);
			// Instigator 记骑手：击杀参与/任务判定与武器击杀
			// 同口径（受击组件 NoteDamageInstigator）；无人
			// 骑乘滑行撞上则为空，不冒充玩家击杀
			Info.Instigator = CurrentRider.Get();
			if (ULDDamageReceiverComponent* Receiver =
					Infected->FindComponentByClass<
						ULDDamageReceiverComponent>())
			{
				Receiver->ApplyDamageInfo(Info);
			}
			else
			{
				ULDDamageReceiverComponent::ApplyDamageWithoutReceiver(
					Infected, Info);
			}
			// 车辆耐久按碰撞口径同扣（骑手不伤：软目标吸能）
			float VehicleDamage = 0.f;
			if (ClosingSpeed > CrashSafeClosingSpeed)
			{
				VehicleDamage = ApplyVehicleDamage(FMath::Min(
					(ClosingSpeed - CrashSafeClosingSpeed)
						* FMath::Max(CrashVehicleDamagePerSpeed, 0.f),
					FMath::Max(CrashVehicleDamageCap, 0.f)), HitActor);
			}
			UE_LOG(LogLDMotorcycle, Log,
				TEXT("撞感染者: 接近速度 %.0fcm/s 碾压伤 %.1f "
					"车辆耐久 -%.1f"),
				ClosingSpeed, RamDamage, VehicleDamage);
			ReceiveCrashImpact(ClosingSpeed, 0.f, VehicleDamage,
				/*bRamInfected=*/true);
		}
		// 碾过减速不停车；低速顶住感染者同样只卸速不结算
		return FMath::Clamp(RamSpeedRetention, 0.f, 1.f);
	}

	// 硬障碍（墙/建筑/设施/NPC/野生动物等一律只结算骑手与
	// 车辆，不伤对方——只有感染者吃碾压伤，见上）
	if (!bGrace && ClosingSpeed > CrashSafeClosingSpeed
		&& Now - LastCrashSettleTime >= CrashCooldownSeconds)
	{
		LastCrashSettleTime = Now;
		const float ExcessSpeed = ClosingSpeed - CrashSafeClosingSpeed;
		// 骑手先结算（车辆报废自动下车不吞骑手伤，同坠落）
		const float RiderDamage = CurrentRider.IsValid()
			? ApplyRiderImpactDamage(CurrentRider.Get(),
				FMath::Min(ExcessSpeed
						* FMath::Max(CrashRiderDamagePerSpeed, 0.f),
					FMath::Max(CrashRiderDamageCap, 0.f)),
				/*bFallDamage=*/false, 0.f,
				Hit.ImpactPoint, -Hit.Normal)
			: 0.f;
		const float VehicleDamage = ApplyVehicleDamage(FMath::Min(
			ExcessSpeed * FMath::Max(CrashVehicleDamagePerSpeed, 0.f),
			FMath::Max(CrashVehicleDamageCap, 0.f)), HitActor);
		UE_LOG(LogLDMotorcycle, Log,
			TEXT("高速碰撞: 接近速度 %.0fcm/s 骑手扣血 %.1f "
				"车辆耐久 -%.1f（耐久 %.0f/%.0f）"),
			ClosingSpeed, RiderDamage, VehicleDamage, Health, MaxHealth);
		ReceiveCrashImpact(ClosingSpeed, RiderDamage, VehicleDamage,
			/*bRamInfected=*/false);
	}
	// 卸速比例随接近速度占比插值：正面撞击保留 0.25（旧
	// 口径）、纯刮擦近 1.0 不被墙面粘住；冷却/宽限内同样
	// 卸速防穿墙，只是不扣血
	const float ClosingFraction = FMath::Abs(PreHitSpeed) > 1.f
		? FMath::Clamp(ClosingSpeed / FMath::Abs(PreHitSpeed), 0.f, 1.f)
		: 0.f;
	return 1.f - 0.75f * ClosingFraction;
}

void ALDMotorcycle::ApplyLean(float DeltaSeconds)
{
	// 侧倾目标：转向输入 × 速度因子（静止/慢速不倾）；
	// 符号为视觉约定（右转右倾），待真机核对后可翻符号
	const float Speed01 = FMath::Clamp(
		FMath::Abs(CurrentSpeed) / FMath::Max(MaxForwardSpeed, 1.f),
		0.f, 1.f);
	const float Target = CurrentRider.IsValid()
		? -InputSteer * MaxLeanDegrees * Speed01
		: 0.f;
	CurrentLeanDegrees = FMath::FInterpTo(CurrentLeanDegrees, Target,
		DeltaSeconds, 6.f);
	if (VisualRoot)
	{
		VisualRoot->SetRelativeRotation(
			FRotator(0.f, 0.f, CurrentLeanDegrees));
	}
}

void ALDMotorcycle::RefreshTickGate()
{
	// 腾空坠落期间 Tick 不关（无人骑乘被撞下崖也要落完地
	// 结算车辆耐久），落地后 RefreshTickGate 自关休眠
	const bool bNeedTick = CurrentRider.IsValid() || bAirborne
		|| !FMath::IsNearlyZero(CurrentSpeed, 1.f);
	SetActorTickEnabled(bNeedTick);
}

void ALDMotorcycle::BroadcastMessage(const FString& Text)
{
	OnMotorcycleMessage.Broadcast(FText::FromString(Text));
}

void ALDMotorcycle::ResolveVisual()
{
	// 蓝图子类已给 Mesh 指定网格时以蓝图为准，不覆盖、
	// 不归一化（蓝图手工调的缩放/朝向优先）
	if (Mesh && Mesh->GetStaticMesh())
	{
		SetPlaceholderVisible(false);
		return;
	}
	if (!VehicleMesh.IsNull())
	{
		if (UStaticMesh* Loaded = VehicleMesh.LoadSynchronous())
		{
			Mesh->SetStaticMesh(Loaded);
			// 包围盒归一化（同掉落物/野生动物口径，不猜导入
			// 单位）：水平最大边缩放至目标车长、水平居中、
			// 底面贴 VisualRoot 原点（地面）。源 GLB 约
			// 104cm 长/49 高/21 宽（UE 导入后单位以包围盒
			// 实测为准），目标 205 时车高约 96、座面约 80，
			// 与碰撞盒（190 长/110 高）及 SeatPoint（座高
			// 90）量级对齐，骑姿/相机不随本批改、待真机校。
			// 朝向：源车头朝 glTF -Z，预期导入后朝 Actor
			// +X；不符时改 VehicleMeshYawOffsetDegrees，
			// 居中偏移随该角旋转防偏心。包围盒退化或目标
			// 车长 <=0 时只套朝向角、缩放回退 1，不除零。
			const FBoxSphereBounds Bounds = Loaded->GetBounds();
			const float HorizontalLength =
				FMath::Max(Bounds.BoxExtent.X, Bounds.BoxExtent.Y) * 2.f;
			float UniformScale = 1.f;
			FVector LocalOffset = FVector::ZeroVector;
			if (VehicleMeshTargetLengthCm > 0.f && HorizontalLength > 1.f)
			{
				UniformScale = FMath::Clamp(
					VehicleMeshTargetLengthCm / HorizontalLength,
					0.05f, 20.f);
				LocalOffset = FVector(-Bounds.Origin.X, -Bounds.Origin.Y,
					-(Bounds.Origin.Z - Bounds.BoxExtent.Z));
			}
			const FRotator MeshRotation(0.f,
				VehicleMeshYawOffsetDegrees, 0.f);
			Mesh->SetRelativeScale3D(FVector(UniformScale));
			Mesh->SetRelativeRotation(MeshRotation);
			Mesh->SetRelativeLocation(
				MeshRotation.RotateVector(LocalOffset) * UniformScale);
			// 阴影维持构造期口径：正式网格也不投阴影，均衡
			// 档（默认）阴影预算留给建筑/角色，不涨负载；
			// 无碰撞同构造期，碰撞只认根盒
			UE_LOG(LogLDMotorcycle, Log,
				TEXT("摩托正式网格已装: %s 包围盒 %.0fx%.0fx%.0fcm "
					"缩放 %.3f 目标车长 %.0fcm Yaw校正 %.0f°"
					"（朝向/座高贴合待编辑器目视核对）"),
				*Loaded->GetPathName(),
				Bounds.BoxExtent.X * 2.f, Bounds.BoxExtent.Y * 2.f,
				Bounds.BoxExtent.Z * 2.f, UniformScale,
				VehicleMeshTargetLengthCm, VehicleMeshYawOffsetDegrees);
			SetPlaceholderVisible(false);
			return;
		}
		UE_LOG(LogLDMotorcycle, Warning,
			TEXT("摩托正式网格加载失败，回退占位拼装: %s"
				"（先跑 import_cc0_assets.py 导入 PolyPizza_Motorcycle）"),
			*VehicleMesh.ToSoftObjectPath().ToString());
	}
	// 素材未导入/加载失败：占位拼装（非白膜），不崩
	EnsurePlaceholderVisuals();
	SetPlaceholderVisible(true);
}

void ALDMotorcycle::SetPlaceholderVisible(bool bVisible)
{
	bPlaceholderActive = bVisible;
	UStaticMeshComponent* Parts[] = {
		PlaceholderBody, PlaceholderTank, PlaceholderSeat,
		PlaceholderFrontWheel, PlaceholderRearWheel, PlaceholderFork };
	for (UStaticMeshComponent* Part : Parts)
	{
		if (Part)
		{
			Part->SetVisibility(bVisible);
		}
	}
}

void ALDMotorcycle::EnsurePlaceholderVisuals()
{
	UStaticMesh* Cube = LoadObject<UStaticMesh>(nullptr,
		TEXT("/Engine/BasicShapes/Cube.Cube"));
	UStaticMesh* Cylinder = LoadObject<UStaticMesh>(nullptr,
		TEXT("/Engine/BasicShapes/Cylinder.Cylinder"));
	if (!Cube || !Cylinder)
	{
		UE_LOG(LogLDMotorcycle, Warning,
			TEXT("引擎基础形加载失败，摩托车占位视觉缺失"));
		return;
	}
	auto SetupPart = [](UStaticMeshComponent* Comp, UStaticMesh* Shape,
		const FVector& Location, const FRotator& Rotation,
		const FVector& Scale)
	{
		if (!Comp || Comp->GetStaticMesh())
		{
			return; // 蓝图已指定该件网格时不覆盖
		}
		Comp->SetStaticMesh(Shape);
		Comp->SetRelativeLocation(Location);
		Comp->SetRelativeRotation(Rotation);
		Comp->SetRelativeScale3D(Scale);
	};
	// 尺寸按地面原点设计（VisualRoot 已下移 55）：轮径约 66、
	// 座高约 88、车长约 200（引擎 Cube/Cylinder 均为 100 单位）
	SetupPart(PlaceholderBody, Cube, FVector(0.f, 0.f, 52.f),
		FRotator::ZeroRotator, FVector(1.55f, 0.26f, 0.34f));
	SetupPart(PlaceholderTank, Cube, FVector(22.f, 0.f, 78.f),
		FRotator::ZeroRotator, FVector(0.55f, 0.34f, 0.28f));
	SetupPart(PlaceholderSeat, Cube, FVector(-38.f, 0.f, 84.f),
		FRotator::ZeroRotator, FVector(0.62f, 0.30f, 0.10f));
	// 轮：Cylinder 轴向 Z，Roll 90 转成横轴（Y），Z 向压薄
	SetupPart(PlaceholderFrontWheel, Cylinder, FVector(68.f, 0.f, 33.f),
		FRotator(0.f, 0.f, 90.f), FVector(0.66f, 0.66f, 0.16f));
	SetupPart(PlaceholderRearWheel, Cylinder, FVector(-68.f, 0.f, 33.f),
		FRotator(0.f, 0.f, 90.f), FVector(0.66f, 0.66f, 0.16f));
	SetupPart(PlaceholderFork, Cube, FVector(64.f, 0.f, 58.f),
		FRotator(-22.f, 0.f, 0.f), FVector(0.07f, 0.07f, 1.05f));

	ApplyTint(BodyTint, PlaceholderBody, BodyColor());
	ApplyTint(TankTint, PlaceholderTank, TankColor());
	ApplyTint(SeatTint, PlaceholderSeat, SeatColor());
	ApplyTint(WheelTint, PlaceholderFrontWheel, WheelColor());
	// 后轮与前轮共用同一 MID（ApplyTint 检测到已有材质时复用）
	if (PlaceholderRearWheel && WheelTint)
	{
		PlaceholderRearWheel->SetMaterial(0, WheelTint);
	}
	ApplyTint(ForkTint, PlaceholderFork, ForkColor());
}

void ALDMotorcycle::ApplyTint(UMaterialInstanceDynamic*& Mid,
	UStaticMeshComponent* MeshComp, const FLinearColor& Color)
{
	if (!MeshComp || !MeshComp->GetStaticMesh())
	{
		return;
	}
	if (!Mid)
	{
		Mid = MeshComp->CreateDynamicMaterialInstance(0);
	}
	if (!Mid)
	{
		return; // 无材质槽时静默（同净水器占位色口径）
	}
	// 引擎基础材质参数名不一：三个同名参数都写，命中的生效
	Mid->SetVectorParameterValue(TEXT("Color"), Color);
	Mid->SetVectorParameterValue(TEXT("BaseColor"), Color);
	Mid->SetVectorParameterValue(TEXT("Tint"), Color);
}

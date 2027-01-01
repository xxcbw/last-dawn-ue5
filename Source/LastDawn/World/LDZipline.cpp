#include "World/LDZipline.h"
#include "Components/BoxComponent.h"
#include "Components/SceneComponent.h"
#include "Components/SphereComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/StaticMesh.h"
#include "LDPlayerCharacter.h"
#include "Materials/MaterialInstanceDynamic.h"

DEFINE_LOG_CATEGORY_STATIC(LogLDZipline, Log, All);

namespace
{
// 占位拼装色（灰黄低饱和末世色，绝不白膜；FColor 为 sRGB，
// 构造 FLinearColor 时转线性，与 LDClimbable 占位色同口径）
FLinearColor RopeColor() { return FLinearColor(FColor(58, 54, 50)); }     // 深灰钢索
FLinearColor PostColor() { return FLinearColor(FColor(84, 66, 52)); }     // 锈褐锚柱（同梯杆）
FLinearColor TrolleyColor() { return FLinearColor(FColor(150, 84, 40)); } // 锈橙滑轮/吊带（远看可辨的上索点）

// 绳索直径（cm）：4cm 细索，远看是一条线、近看有实体感；
// 再细在均衡档动态分辨率下会闪烁消失
constexpr float RopeDiameterCm = 4.f;
// 锚柱截面（cm）：方柱 22 见方，木柱/钢柱剪影
constexpr float PostSectionCm = 22.f;
// 起点命中盒半尺寸（cm）：罩住锚柱顶段，射线好命中；
// 上索吸附点在前方 160cm，胶囊不与本盒重叠
constexpr float HitBoxHalfExtentCm = 45.f;
} // namespace

ALDZipline::ALDZipline()
{
	PrimaryActorTick.bCanEverTick = false; // 手机架构：不开 Tick；滑动驱动在主角侧定时器（仅滑动期间）

	SceneRoot = CreateDefaultSubobject<USceneComponent>(TEXT("SceneRoot"));
	RootComponent = SceneRoot;

	StartHitBox = CreateDefaultSubobject<UBoxComponent>(TEXT("StartHitBox"));
	StartHitBox->SetupAttachment(SceneRoot);
	StartHitBox->SetCollisionEnabled(ECollisionEnabled::QueryOnly);
	StartHitBox->SetCollisionObjectType(ECC_WorldStatic);
	StartHitBox->SetCollisionResponseToAllChannels(ECR_Ignore);
	// Visibility 供主角 Interact 射线命中；Pawn 防穿锚柱
	// （攀爬 HitBox 同口径）。不挡战斗射线通道：锚柱不是掩体。
	StartHitBox->SetCollisionResponseToChannel(ECC_Visibility, ECR_Block);
	StartHitBox->SetCollisionResponseToChannel(ECC_Pawn, ECR_Block);
	StartHitBox->SetGenerateOverlapEvents(false);
	StartHitBox->SetCastShadow(false);

	StartTriggerSphere =
		CreateDefaultSubobject<USphereComponent>(TEXT("StartTriggerSphere"));
	StartTriggerSphere->SetupAttachment(SceneRoot);
	StartTriggerSphere->SetCollisionEnabled(ECollisionEnabled::QueryOnly);
	StartTriggerSphere->SetCollisionObjectType(ECC_WorldStatic);
	StartTriggerSphere->SetCollisionResponseToAllChannels(ECR_Ignore);
	// 只与 Pawn 重叠做就近登记（攀爬触发盒同口径）；
	// 不挡 Visibility，Interact 射线穿过它命中 StartHitBox
	StartTriggerSphere->SetCollisionResponseToChannel(ECC_Pawn, ECR_Overlap);
	StartTriggerSphere->SetGenerateOverlapEvents(true);
	StartTriggerSphere->SetCastShadow(false);

	auto MakeVisualMesh = [this](const TCHAR* Name) -> UStaticMeshComponent*
	{
		UStaticMeshComponent* Comp =
			CreateDefaultSubobject<UStaticMeshComponent>(Name);
		Comp->SetupAttachment(SceneRoot);
		Comp->SetCollisionEnabled(ECollisionEnabled::NoCollision);
		Comp->SetGenerateOverlapEvents(false);
		Comp->SetCastShadow(false); // 默认均衡档阴影预算留给建筑/角色
		Comp->bReceivesDecals = false;
		return Comp;
	};
	RopeMesh = MakeVisualMesh(TEXT("RopeMesh"));
	StartPostMesh = MakeVisualMesh(TEXT("StartPostMesh"));
	EndPostMesh = MakeVisualMesh(TEXT("EndPostMesh"));
	TrolleyMesh = MakeVisualMesh(TEXT("TrolleyMesh"));
	StrapMesh = MakeVisualMesh(TEXT("StrapMesh"));

	SyncGeometry(false, false); // 构造期只定盒体，网格 BeginPlay/OnConstruction 再载
}

void ALDZipline::OnConstruction(const FTransform& Transform)
{
	Super::OnConstruction(Transform);
	// 编辑器里改 EndAnchorOffset 等字段即时同步盒体与拼装；
	// 不建 MID（构造期建材质会脏资产，染色在 BeginPlay）
	SyncGeometry(false);
}

void ALDZipline::BeginPlay()
{
	Super::BeginPlay();
	SyncGeometry(true);
	if (StartTriggerSphere)
	{
		StartTriggerSphere->OnComponentBeginOverlap.AddDynamic(
			this, &ALDZipline::HandleTriggerBeginOverlap);
		StartTriggerSphere->OnComponentEndOverlap.AddDynamic(
			this, &ALDZipline::HandleTriggerEndOverlap);
		// 读档/流式加载时主角已站在触发球内不会有新
		// BeginOverlap：补查一次登记候选（攀爬触发盒同口径）
		TArray<AActor*> Overlapping;
		StartTriggerSphere->GetOverlappingActors(Overlapping);
		for (AActor* Actor : Overlapping)
		{
			if (ALDPlayerCharacter* Player = Cast<ALDPlayerCharacter>(Actor))
			{
				Player->NotifyZiplineProximity(this, true);
			}
		}
	}
}

void ALDZipline::EndPlay(const EEndPlayReason::Type EndPlayReason)
{
	// 流式卸载/销毁时若主角正滑本索：先清占用再让主角下索
	// （顺序防 StopZiplining 回调 EndRide 重入广播），
	// 主角恢复步行下落，不悬空卡在已卸载的索上
	if (ALDPlayerCharacter* Rider = CurrentRider.Get())
	{
		CurrentRider.Reset();
		Rider->StopZiplining();
	}
	Super::EndPlay(EndPlayReason);
}

void ALDZipline::HandleTriggerBeginOverlap(
	UPrimitiveComponent* /*OverlappedComponent*/, AActor* OtherActor,
	UPrimitiveComponent* /*OtherComp*/, int32 /*OtherBodyIndex*/,
	bool /*bFromSweep*/, const FHitResult& /*SweepResult*/)
{
	// 只认主角：感染者/NPC/伙伴犬进触发球不登记、不滑索
	if (ALDPlayerCharacter* Player = Cast<ALDPlayerCharacter>(OtherActor))
	{
		Player->NotifyZiplineProximity(this, true);
	}
}

void ALDZipline::HandleTriggerEndOverlap(
	UPrimitiveComponent* /*OverlappedComponent*/, AActor* OtherActor,
	UPrimitiveComponent* /*OtherComp*/, int32 /*OtherBodyIndex*/)
{
	if (ALDPlayerCharacter* Player = Cast<ALDPlayerCharacter>(OtherActor))
	{
		Player->NotifyZiplineProximity(this, false);
	}
}

bool ALDZipline::Interact(AActor* Interactor)
{
	ALDPlayerCharacter* Player = Cast<ALDPlayerCharacter>(Interactor);
	if (!Player)
	{
		return false; // 感染者/NPC 不滑索，源头拒绝
	}
	return Player->TryStartZiplining(this);
}

FText ALDZipline::GetInteractPrompt() const
{
	if (IsOccupied())
	{
		return FText::FromString(TEXT("滑索使用中"));
	}
	if (!IsRideableGeometry())
	{
		return FText::FromString(TEXT("这条滑索落差不够，滑不下去"));
	}
	return FText::FromString(TEXT("上滑索（滑动中跳跃可中途跳下）"));
}

bool ALDZipline::TryBeginRide(ALDPlayerCharacter* Player)
{
	if (!Player)
	{
		return false;
	}
	if (ALDPlayerCharacter* Occupant = CurrentRider.Get())
	{
		return Occupant == Player; // 已被占用不抢占；本人重复登记幂等
	}
	CurrentRider = Player;
	SetTrolleyProgress(StartClearanceCm);
	OnRideStarted.Broadcast(this, Player);
	return true;
}

void ALDZipline::EndRide(ALDPlayerCharacter* Player)
{
	if (!Player || CurrentRider.Get() != Player)
	{
		return;
	}
	CurrentRider.Reset();
	// 滑轮小车停回上索点待命（见头文件占位视觉口径）
	SetTrolleyProgress(StartClearanceCm);
	OnRideEnded.Broadcast(this, Player);
}

void ALDZipline::SetTrolleyProgress(float DistanceCm)
{
	// 世界点转回局部再写相对变换：组件挂 SceneRoot，
	// Actor 旋转/缩放口径与绳索拼装一致，不另算一套
	const FVector RopePoint = GetRopePointAt(DistanceCm);
	const FTransform& ActorTransform = GetActorTransform();
	const FVector LocalRope = ActorTransform.InverseTransformPosition(RopePoint);
	if (TrolleyMesh)
	{
		// 小车盒 34x20x26 骑在绳上（中心略高于绳 6cm，
		// 滑轮压绳的剪影）；朝向随 Actor yaw（滑行方向）
		TrolleyMesh->SetRelativeLocation(LocalRope + FVector(0.f, 0.f, 6.f));
	}
	if (StrapMesh)
	{
		// 吊带自小车垂到悬挂点上方：长 = HangBelowRopeCm，
		// 中心在绳下半程；缩放由 SyncGeometry 定，此处只挪位
		StrapMesh->SetRelativeLocation(LocalRope
			- FVector(0.f, 0.f, FMath::Max(HangBelowRopeCm, 0.f) * 0.5f));
	}
}

void ALDZipline::SyncGeometry(bool bApplyTint, bool bLoadMeshes)
{
	const float RopeLength = GetRopeLengthCm();

	if (StartHitBox)
	{
		StartHitBox->SetBoxExtent(FVector(
			HitBoxHalfExtentCm, HitBoxHalfExtentCm, HitBoxHalfExtentCm));
		StartHitBox->SetRelativeLocation(FVector::ZeroVector);
	}
	if (StartTriggerSphere)
	{
		// 球心在上索悬挂点（世界点转局部），半径即交互半径：
		// 站在锚柱旁的平台上胶囊压进触发球登记候选
		const FVector BoardingHang = GetHangPointAt(StartClearanceCm);
		StartTriggerSphere->SetRelativeLocation(
			GetActorTransform().InverseTransformPosition(BoardingHang));
		StartTriggerSphere->SetSphereRadius(
			FMath::Clamp(InteractRadiusCm, 120.f, 420.f));
	}

	if (!bLoadMeshes)
	{
		return;
	}
	UStaticMesh* Cube = LoadObject<UStaticMesh>(
		nullptr, TEXT("/Engine/BasicShapes/Cube.Cube"));
	UStaticMesh* Cylinder = LoadObject<UStaticMesh>(
		nullptr, TEXT("/Engine/BasicShapes/Cylinder.Cylinder"));
	if (!Cube || !Cylinder)
	{
		return; // 引擎基础形加载失败静默（碰撞/玩法照常，见攀爬物同口径）
	}

	// 绳索：细圆柱轴 Z 转到滑行方向（局部空间算：终点局部
	// 偏移即方向向量，FindBetweenVectors 同自动弩塔曳光口径），
	// 中点在偏移半程；索长退化时隐藏不画坏几何
	if (RopeMesh)
	{
		RopeMesh->SetStaticMesh(Cylinder);
		const float ThicknessScale = RopeDiameterCm / 100.f;
		RopeMesh->SetRelativeScale3D(FVector(
			ThicknessScale, ThicknessScale, FMath::Max(RopeLength, 1.f) / 100.f));
		RopeMesh->SetRelativeLocation(EndAnchorOffset * 0.5f);
		if (RopeLength > 1.f)
		{
			RopeMesh->SetRelativeRotation(FQuat::FindBetweenVectors(
				FVector::UpVector, EndAnchorOffset / RopeLength));
		}
		RopeMesh->SetVisibility(bShowVisual && RopeLength > 1.f);
		if (bApplyTint)
		{
			ApplyTint(RopeTintMaterial, RopeMesh, RopeColor());
		}
	}
	// 起/终点锚柱：方柱自锚点垂下，柱顶与锚点齐平
	// （中心在锚点下半柱长处）；长度 0 时隐藏（锚点直接
	// 钉在墙面/崖壁的摆法不需要柱）
	auto SyncPost = [this, Cube, bApplyTint](
		UStaticMeshComponent* Post, const FVector& AnchorLocal, float LengthCm)
	{
		if (!Post)
		{
			return;
		}
		Post->SetStaticMesh(Cube);
		Post->SetRelativeScale3D(FVector(
			PostSectionCm / 100.f, PostSectionCm / 100.f,
			FMath::Max(LengthCm, 1.f) / 100.f));
		Post->SetRelativeLocation(
			AnchorLocal - FVector(0.f, 0.f, LengthCm * 0.5f));
		Post->SetRelativeRotation(FQuat::Identity);
		Post->SetVisibility(bShowVisual && LengthCm > 1.f);
		if (bApplyTint)
		{
			ApplyTint(PostTintMaterial, Post, PostColor());
		}
	};
	SyncPost(StartPostMesh, FVector::ZeroVector,
		FMath::Max(StartPostLengthCm, 0.f));
	SyncPost(EndPostMesh, EndAnchorOffset,
		FMath::Max(EndPostLengthCm, 0.f));
	// 滑轮小车/吊带：尺寸在此定、位置由 SetTrolleyProgress
	// 维护（同步几何后停回上索点，滑动中改字段不抢位置——
	// 占用中 SyncGeometry 只在编辑器构造期/ BeginPlay 走，
	// 运行时改字段的手动同步请在空闲时做）
	if (TrolleyMesh)
	{
		TrolleyMesh->SetStaticMesh(Cube);
		TrolleyMesh->SetRelativeScale3D(FVector(0.34f, 0.20f, 0.26f));
		TrolleyMesh->SetRelativeRotation(FQuat::Identity);
		TrolleyMesh->SetVisibility(bShowVisual);
		if (bApplyTint)
		{
			ApplyTint(TrolleyTintMaterial, TrolleyMesh, TrolleyColor());
		}
	}
	if (StrapMesh)
	{
		StrapMesh->SetStaticMesh(Cube);
		StrapMesh->SetRelativeScale3D(FVector(0.07f, 0.07f,
			FMath::Max(HangBelowRopeCm, 1.f) / 100.f));
		StrapMesh->SetRelativeRotation(FQuat::Identity);
		StrapMesh->SetVisibility(bShowVisual);
		if (bApplyTint)
		{
			ApplyTint(TrolleyTintMaterial, StrapMesh, TrolleyColor());
		}
	}
	if (!IsOccupied())
	{
		SetTrolleyProgress(StartClearanceCm);
	}
}

void ALDZipline::ApplyTint(UMaterialInstanceDynamic*& Mid,
	UStaticMeshComponent* MeshComp, const FLinearColor& Color)
{
	if (!MeshComp)
	{
		return;
	}
	if (!Mid)
	{
		// 基础形自带 BasicShapeMaterial（Color 参数）；MID
		// 只建一次缓存复用（攀爬物 ApplyTint 同口径）。共用
		// 一份 MID 的后续组件先 SetMaterial 指过去。
		Mid = MeshComp->CreateDynamicMaterialInstance(0);
	}
	else if (MeshComp->GetMaterial(0) != Mid)
	{
		MeshComp->SetMaterial(0, Mid);
	}
	if (Mid)
	{
		Mid->SetVectorParameterValue(TEXT("Color"), Color);
		Mid->SetVectorParameterValue(TEXT("BaseColor"), Color);
		Mid->SetVectorParameterValue(TEXT("Tint"), Color);
	}
}

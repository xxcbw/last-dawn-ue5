#include "World/LDClimbable.h"
#include "Components/BoxComponent.h"
#include "Components/InstancedStaticMeshComponent.h"
#include "Components/SceneComponent.h"
#include "Components/SkeletalMeshComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/StaticMesh.h"
#include "LDPlayerCharacter.h"
#include "LDQualitySettings.h" // 画质档/热降级步数（姿态幅度门控）
#include "LDSurvivalComponent.h" // DrainStamina（攀爬体力消耗）
#include "Materials/MaterialInstanceDynamic.h"

DEFINE_LOG_CATEGORY_STATIC(LogLDClimbable, Log, All);

namespace
{
// 占位拼装色（灰黄低饱和末世色，绝不白膜；FColor 为 sRGB，
// 构造 FLinearColor 时转线性，与 LDStorageChest 占位色同口径）
FLinearColor RailColor() { return FLinearColor(FColor(84, 66, 52)); }   // 锈褐梯杆
FLinearColor RungColor() { return FLinearColor(FColor(104, 74, 48)); }  // 锈橙横档/抓手
FLinearColor WallColor() { return FLinearColor(FColor(96, 90, 78)); }   // 灰黄混凝土面板

// HitBox 半深（cm）：攀爬面 X=0 两侧各 18，玩家贴靠距离
// StandOffCm 默认 62 = 胶囊半径 42 + 18 + 2cm 缝（见头文件）
constexpr float HitBoxHalfDepthCm = 18.f;
// 横档/抓手竖向间距（cm）：约一步一档，554cm 瞭望塔约
// 10 档；ISMC 一批绘制，档数不影响 draw call
constexpr float RungSpacingCm = 55.f;
constexpr float FirstRungZCm = 45.f;
// 体力/姿态定时器间隔（秒）：与主角攀爬移动定时器同为
// 20Hz，只在占用期间运行；每拍扣 Rate*间隔、姿态按
// 相位推进，20Hz 下摆动肉眼平滑且负载可忽略
constexpr float ClimbEffortIntervalSec = 0.05f;
// 判定「升降中」的竖直速度阈值（cm/s）：攀爬速度默认
// 175，贴靠校正只写水平速度，竖直速度近零即悬挂；
// 阈值取 25 防速度残余/碰撞滑动把悬挂误判成升降多扣
constexpr float ClimbMovingSpeedThresholdCmPerSec = 25.f;
} // namespace

ALDClimbable::ALDClimbable()
{
	PrimaryActorTick.bCanEverTick = false; // 手机架构：不开 Tick；定时器仅攀爬占用期间 20Hz 运行

	SceneRoot = CreateDefaultSubobject<USceneComponent>(TEXT("SceneRoot"));
	RootComponent = SceneRoot;

	HitBox = CreateDefaultSubobject<UBoxComponent>(TEXT("HitBox"));
	HitBox->SetupAttachment(SceneRoot);
	HitBox->SetCollisionEnabled(ECollisionEnabled::QueryOnly);
	HitBox->SetCollisionObjectType(ECC_WorldStatic);
	HitBox->SetCollisionResponseToAllChannels(ECR_Ignore);
	// Visibility 供主角 Interact 射线命中；Pawn 防穿梯/穿墙
	// （储物箱/收集器 HitBox 同口径）。不挡战斗射线通道：
	// 梯子不是掩体，隔梯射击口径与储物箱一致。
	HitBox->SetCollisionResponseToChannel(ECC_Visibility, ECR_Block);
	HitBox->SetCollisionResponseToChannel(ECC_Pawn, ECR_Block);
	HitBox->SetGenerateOverlapEvents(false);
	HitBox->SetCastShadow(false);

	TriggerBox = CreateDefaultSubobject<UBoxComponent>(TEXT("TriggerBox"));
	TriggerBox->SetupAttachment(SceneRoot);
	TriggerBox->SetCollisionEnabled(ECollisionEnabled::QueryOnly);
	TriggerBox->SetCollisionObjectType(ECC_WorldStatic);
	TriggerBox->SetCollisionResponseToAllChannels(ECR_Ignore);
	// 只与 Pawn 重叠做就近登记（尖刺陷阱触发盒同口径）；
	// 不挡 Visibility，Interact 射线穿过它命中 HitBox
	TriggerBox->SetCollisionResponseToChannel(ECC_Pawn, ECR_Overlap);
	TriggerBox->SetGenerateOverlapEvents(true);
	TriggerBox->SetCastShadow(false);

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
	LadderRailA = MakeVisualMesh(TEXT("LadderRailA"));
	LadderRailB = MakeVisualMesh(TEXT("LadderRailB"));
	WallPanel = MakeVisualMesh(TEXT("WallPanel"));

	RungInstances =
		CreateDefaultSubobject<UInstancedStaticMeshComponent>(TEXT("RungInstances"));
	RungInstances->SetupAttachment(SceneRoot);
	RungInstances->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	RungInstances->SetGenerateOverlapEvents(false);
	RungInstances->SetCastShadow(false);
	RungInstances->bReceivesDecals = false;

	SyncGeometry(false, false); // 构造期只定盒体，网格 BeginPlay/OnConstruction 再载
}

void ALDClimbable::OnConstruction(const FTransform& Transform)
{
	Super::OnConstruction(Transform);
	// 编辑器里改 HeightCm/WidthCm/Kind 即时同步盒体与拼装；
	// 不建 MID（构造期建材质会脏资产，染色在 BeginPlay）
	SyncGeometry(false);
}

void ALDClimbable::BeginPlay()
{
	Super::BeginPlay();
	SyncGeometry(true);
	if (TriggerBox)
	{
		TriggerBox->OnComponentBeginOverlap.AddDynamic(
			this, &ALDClimbable::HandleTriggerBeginOverlap);
		TriggerBox->OnComponentEndOverlap.AddDynamic(
			this, &ALDClimbable::HandleTriggerEndOverlap);
		// 读档/流式加载时主角已站在触发盒内不会有新
		// BeginOverlap：补查一次登记候选（尖刺陷阱同口径）
		TArray<AActor*> Overlapping;
		TriggerBox->GetOverlappingActors(Overlapping);
		for (AActor* Actor : Overlapping)
		{
			if (ALDPlayerCharacter* Player = Cast<ALDPlayerCharacter>(Actor))
			{
				Player->NotifyClimbableProximity(this, true);
			}
		}
	}
}

void ALDClimbable::EndPlay(const EEndPlayReason::Type EndPlayReason)
{
	// 先停体力/姿态定时器并还原网格（下方清占用后
	// StopClimbing 回调的 EndClimb 会因占用已清直接
	// 返回，姿态还原不能只靠它，须在这里先做）
	StopEffortTimerAndRestorePose();
	// 流式卸载/销毁时若主角正爬本处：先清占用再让主角脱离
	// （顺序防 StopClimbing 回调 EndClimb 重入广播），
	// 主角恢复步行下落，不悬空卡在已卸载的梯子上
	if (ALDPlayerCharacter* Climber = CurrentClimber.Get())
	{
		CurrentClimber.Reset();
		Climber->StopClimbing();
	}
	Super::EndPlay(EndPlayReason);
}

void ALDClimbable::HandleTriggerBeginOverlap(
	UPrimitiveComponent* /*OverlappedComponent*/, AActor* OtherActor,
	UPrimitiveComponent* /*OtherComp*/, int32 /*OtherBodyIndex*/,
	bool /*bFromSweep*/, const FHitResult& /*SweepResult*/)
{
	// 只认主角：感染者/NPC/伙伴犬进盒不登记、不攀爬
	if (ALDPlayerCharacter* Player = Cast<ALDPlayerCharacter>(OtherActor))
	{
		Player->NotifyClimbableProximity(this, true);
	}
}

void ALDClimbable::HandleTriggerEndOverlap(
	UPrimitiveComponent* /*OverlappedComponent*/, AActor* OtherActor,
	UPrimitiveComponent* /*OtherComp*/, int32 /*OtherBodyIndex*/)
{
	if (ALDPlayerCharacter* Player = Cast<ALDPlayerCharacter>(OtherActor))
	{
		Player->NotifyClimbableProximity(this, false);
	}
}

bool ALDClimbable::Interact(AActor* Interactor)
{
	ALDPlayerCharacter* Player = Cast<ALDPlayerCharacter>(Interactor);
	if (!Player)
	{
		return false; // 感染者/NPC 不攀爬，源头拒绝
	}
	return Player->TryStartClimbing(this);
}

FText ALDClimbable::GetInteractPrompt() const
{
	if (IsOccupied())
	{
		return FText::FromString(TEXT("攀爬中"));
	}
	return FText::FromString(Kind == ELDClimbableKind::Wall
		? TEXT("攀爬墙面（摇杆上下，顶部翻越）")
		: TEXT("上梯子（摇杆上下，顶部翻越）"));
}

bool ALDClimbable::TryBeginClimb(ALDPlayerCharacter* Player)
{
	if (!Player)
	{
		return false;
	}
	if (ALDPlayerCharacter* Occupant = CurrentClimber.Get())
	{
		return Occupant == Player; // 已被占用不抢占；本人重复登记幂等
	}
	CurrentClimber = Player;
	// 捕获网格原相对变换供姿态合成与脱离还原（重复登记
	// 已在上方幂等返回，不会把摆动中的变换误存为原样）；
	// 无骨骼网格时只扣体力、不做姿态，不假装有动作
	PosedMesh.Reset();
	bPoseCaptured = false;
	ClimbPosePhaseCycles = 0.f;
	ClimbPoseMoveBlend = 0.f;
	if (USkeletalMeshComponent* Mesh = Player->GetMesh())
	{
		PosedMesh = Mesh;
		SavedMeshRelativeTransform = Mesh->GetRelativeTransform();
		bPoseCaptured = true;
	}
	// 体力/姿态 20Hz 定时器只在占用期间运行（与主角
	// 攀爬移动定时器同频）；无 World（编辑器预览）不启
	if (UWorld* World = GetWorld())
	{
		World->GetTimerManager().SetTimer(ClimbEffortTimer, this,
			&ALDClimbable::TickClimbEffort, ClimbEffortIntervalSec, true);
	}
	OnClimbStarted.Broadcast(this, Player);
	return true;
}

void ALDClimbable::EndClimb(ALDPlayerCharacter* Player)
{
	if (!Player || CurrentClimber.Get() != Player)
	{
		return;
	}
	CurrentClimber.Reset();
	// 先停定时器还原姿态再广播结束：订阅方看到的已是
	// 恢复原样的主角，不在摆动残留上叠加其它表现
	StopEffortTimerAndRestorePose();
	OnClimbEnded.Broadcast(this, Player);
}

void ALDClimbable::StopEffortTimerAndRestorePose()
{
	if (UWorld* World = GetWorld())
	{
		World->GetTimerManager().ClearTimer(ClimbEffortTimer);
	}
	if (bPoseCaptured)
	{
		if (USkeletalMeshComponent* Mesh = PosedMesh.Get())
		{
			Mesh->SetRelativeTransform(SavedMeshRelativeTransform);
		}
	}
	PosedMesh.Reset();
	bPoseCaptured = false;
	ClimbPoseMoveBlend = 0.f;
}

void ALDClimbable::TickClimbEffort()
{
	ALDPlayerCharacter* Player = CurrentClimber.Get();
	if (!Player)
	{
		// 攀爬者已销毁/失效：自清定时器与姿态，不留空转
		StopEffortTimerAndRestorePose();
		return;
	}
	ULDSurvivalComponent* Survival = Player->Survival;
	if (Survival && !Survival->IsAlive())
	{
		return; // 死亡脱离由主角侧处理并回调 EndClimb 清理
	}

	// 升降/悬挂判定看竖直速度（主角定时器同频写速度，
	// 两定时器相位差至多一拍，判定滞后 ≤50ms 无感）
	const bool bMoving = FMath::Abs(Player->GetVelocity().Z)
		> ClimbMovingSpeedThresholdCmPerSec;

	// ---- 体力消耗：毛扣盖过 12/秒恢复，净耗见头文件 ----
	if (Survival)
	{
		const float DrainPerSec = FMath::Max(0.f,
			bMoving ? ClimbStaminaDrainPerSec : HangStaminaDrainPerSec);
		if (DrainPerSec > 0.f
			&& !Survival->DrainStamina(DrainPerSec * ClimbEffortIntervalSec))
		{
			// 耗尽（含体力为 0 时强行上梯）：先广播提示
			// hook 再安全脱离——StopClimbing 恢复步行
			// 模式并回调 EndClimb 清定时器/还原姿态，
			// 速度保留自然下落，不悬空不锁死。回调后
			// 本对象状态已变，直接返回不再碰姿态段。
			UE_LOG(LogLDClimbable, Log,
				TEXT("[LastDawn][Climb] 体力耗尽脱离攀爬 ClimbId=%s"),
				*ClimbId.ToString());
			OnClimbStaminaExhausted.Broadcast(this, Player);
			Player->StopClimbing();
			return;
		}
	}

	// ---- 程序化姿态：升降摆动+前倾 / 悬挂呼吸微动 ----
	if (!bPoseCaptured)
	{
		return;
	}
	USkeletalMeshComponent* Mesh = PosedMesh.Get();
	if (!Mesh)
	{
		return;
	}
	if (!bEnableProceduralClimbPose)
	{
		// 攀爬中途关开关：当拍还原原变换，不留摆动冻结帧
		Mesh->SetRelativeTransform(SavedMeshRelativeTransform);
		return;
	}
	// 画质/热降级门控：流畅档或热降级步数高时减弱幅度
	// （姿态本身极便宜，减弱是为低档视觉稳定与省电，
	// 不是性能兜底；静默执行不弹窗，锁帧提示口径不变）
	float AmplitudeScale = 1.f;
	if (ULDQualitySettings::GetCurrentTier() == ELDQualityTier::Smooth)
	{
		AmplitudeScale = 0.35f;
	}
	const int32 ThermalStep = ULDQualitySettings::GetThermalStep();
	if (ThermalStep >= 2)
	{
		AmplitudeScale = FMath::Min(AmplitudeScale, 0.35f);
	}
	else if (ThermalStep == 1)
	{
		AmplitudeScale = FMath::Min(AmplitudeScale, 0.65f);
	}

	// 升降/悬挂混合逐拍插值，启停时幅度平滑过渡；
	// 相位频率随混合在呼吸（0.25Hz）与步频摆动
	// （1.6Hz，约每两档横档一个左右周期）之间过渡
	ClimbPoseMoveBlend = FMath::FInterpTo(ClimbPoseMoveBlend,
		bMoving ? 1.f : 0.f, ClimbEffortIntervalSec, 6.f);
	const float Blend = ClimbPoseMoveBlend;
	ClimbPosePhaseCycles += ClimbEffortIntervalSec
		* FMath::Lerp(0.25f, 1.6f, Blend);
	const float Sway = FMath::Sin(
		2.f * PI * ClimbPosePhaseCycles);
	const float Breath = FMath::Sin(
		2.f * PI * ClimbPosePhaseCycles + PI * 0.5f);

	// 前倾：升降满幅、悬挂约六成并叠呼吸起伏（Pitch
	// 负=朝攀爬面俯身，与摩托骑姿同口径）；侧倾与横向
	// 偏移同相左右摆，悬挂时收至约四分之一只剩微动
	const float LeanDegrees = ClimbPoseLeanDegrees
		* FMath::Lerp(0.6f, 1.f, Blend) * AmplitudeScale;
	const float PitchDegrees = -LeanDegrees
		+ Breath * 0.6f * (1.f - Blend) * AmplitudeScale;
	const float RollDegrees = Sway
		* FMath::Lerp(0.8f, 3.2f, Blend) * AmplitudeScale;
	const float LateralCm = Sway * ClimbPoseSwayCm
		* FMath::Lerp(0.25f, 1.f, Blend) * AmplitudeScale;
	// 竖直微动：升降时随步频小幅起伏、悬挂时呼吸浮动
	const float BobCm = (FMath::Abs(Breath) * 1.2f * Blend
		+ Breath * 0.7f * (1.f - Blend)) * AmplitudeScale;

	// 姿态在攀爬者 Actor 空间合成（小旋转 * 原旋转，
	// 不依赖网格自身朝向约定，摩托骑姿同法）；偏移加
	// 在原相对位置上（Y 横向沿攀爬面、Z 上），胶囊与
	// 相机不动，脱离时 StopEffortTimerAndRestorePose
	// 原样还原 SavedMeshRelativeTransform
	const FQuat PoseQuat(FRotator(PitchDegrees, 0.f, RollDegrees));
	Mesh->SetRelativeTransform(FTransform(
		PoseQuat * SavedMeshRelativeTransform.GetRotation(),
		SavedMeshRelativeTransform.GetLocation()
			+ FVector(0.f, LateralCm, BobCm),
		SavedMeshRelativeTransform.GetScale3D()));
}

void ALDClimbable::SyncGeometry(bool bApplyTint, bool bLoadMeshes)
{
	const float Height = GetEffectiveHeightCm();
	const float Width = GetEffectiveWidthCm();
	const bool bLadder = Kind == ELDClimbableKind::Ladder;

	if (HitBox)
	{
		HitBox->SetBoxExtent(FVector(HitBoxHalfDepthCm, Width * 0.5f, Height * 0.5f));
		HitBox->SetRelativeLocation(FVector(0.f, 0.f, Height * 0.5f));
	}
	if (TriggerBox)
	{
		// X 向 -80..150：地面接近侧留足登记距离，平台落点
		// （X=-TopExitBackOffsetCm，默认 -150）在盒外，走到
		// 平台边缘（胶囊压到 -80）才登记可爬下，不误亮
		TriggerBox->SetBoxExtent(FVector(115.f, Width * 0.5f + 45.f, Height * 0.5f + 60.f));
		TriggerBox->SetRelativeLocation(FVector(35.f, 0.f, Height * 0.5f));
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
		return; // 引擎基础形加载失败静默（碰撞/玩法照常，见储物箱同口径）
	}

	// 梯子双竖杆：圆柱轴 Z，立于攀爬面 X=0、宽两端
	for (int32 i = 0; i < 2; ++i)
	{
		UStaticMeshComponent* Rail = i == 0 ? LadderRailA : LadderRailB;
		if (!Rail)
		{
			continue;
		}
		Rail->SetStaticMesh(Cylinder);
		Rail->SetRelativeScale3D(FVector(0.08f, 0.08f, Height / 100.f));
		Rail->SetRelativeLocation(FVector(
			0.f, (i == 0 ? -0.5f : 0.5f) * Width, Height * 0.5f));
		Rail->SetVisibility(bShowVisual && bLadder);
		if (bApplyTint)
		{
			ApplyTint(RailTintMaterial, Rail, RailColor());
		}
	}
	// 墙面面板：26cm 厚混凝土片，前面贴攀爬面后 1cm
	// （X 中心 -14、前面 -1），抓手在其前外露
	if (WallPanel)
	{
		WallPanel->SetStaticMesh(Cube);
		WallPanel->SetRelativeScale3D(FVector(0.26f, Width / 100.f, Height / 100.f));
		WallPanel->SetRelativeLocation(FVector(-14.f, 0.f, Height * 0.5f));
		WallPanel->SetVisibility(bShowVisual && !bLadder);
		if (bApplyTint)
		{
			ApplyTint(WallTintMaterial, WallPanel, WallColor());
		}
	}
	// 横档/抓手 ISMC：梯子圆档横贯双杆，墙面方抓手外露
	// 面板前；同一批实例按形态换网格/变换，恒一 draw call
	if (RungInstances)
	{
		RungInstances->SetStaticMesh(bLadder ? Cylinder : Cube);
		RungInstances->ClearInstances();
		for (float Z = FirstRungZCm; Z <= Height - 20.f; Z += RungSpacingCm)
		{
			FTransform Instance;
			if (bLadder)
			{
				// 圆柱轴 Z 转到 Y（roll 90），长 = 宽 - 6
				Instance.SetLocation(FVector(0.f, 0.f, Z));
				Instance.SetRotation(FQuat(FRotator(0.f, 0.f, 90.f)));
				Instance.SetScale3D(FVector(0.06f, 0.06f, (Width - 6.f) / 100.f));
			}
			else
			{
				// 方抓手：深 18 探出面板前 11cm，手有得抓的剪影
				Instance.SetLocation(FVector(6.f, 0.f, Z));
				Instance.SetRotation(FQuat::Identity);
				Instance.SetScale3D(FVector(0.18f, (Width - 24.f) / 100.f, 0.07f));
			}
			RungInstances->AddInstance(Instance);
		}
		RungInstances->SetVisibility(bShowVisual);
		if (bApplyTint)
		{
			ApplyTint(RungTintMaterial, RungInstances, RungColor());
		}
	}
}

void ALDClimbable::ApplyTint(UMaterialInstanceDynamic*& Mid,
	UStaticMeshComponent* MeshComp, const FLinearColor& Color)
{
	if (!MeshComp)
	{
		return;
	}
	if (!Mid)
	{
		// 基础形自带 BasicShapeMaterial（Color 参数）；MID
		// 只建一次缓存复用（储物箱 ApplyPlaceholderTint 同口径）。
		// 双竖杆共用一份 RailTintMaterial：第二根杆复用同一
		// MID 对象需先 SetMaterial 指过去，CreateDynamicMaterial-
		// Instance 只对首个组件建，后续组件直接挂同一 MID。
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

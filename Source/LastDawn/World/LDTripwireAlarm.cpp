#include "World/LDTripwireAlarm.h"
#include "Audio/LDAudioManager.h"
#include "Components/BoxComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Sound/SoundBase.h"
#include "Engine/StaticMesh.h"
#include "Engine/World.h"
#include "Kismet/GameplayStatics.h"
#include "LDInfectedCharacter.h"
#include "LDPlayerCharacter.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "NPC/LDCampNpcCharacter.h"
#include "Systems/LDSaveSubsystem.h"
#include "TimerManager.h"
// TSoftObjectPtr 由自身头文件链传递包含（与 LDRainCollector
// 软引用用法一致，单独 include 会触发审计白名单 WARN）

DEFINE_LOG_CATEGORY_STATIC(LogLDTripwireAlarm, Log, All);

namespace
{
// 占位色（灰黄低饱和末世色，绝不白膜；与 LDRainCollector 同口径）
FLinearColor PostColor() { return FLinearColor(FColor(100, 80, 58)); }  // 旧木桩
FLinearColor WireColor() { return FLinearColor(FColor(140, 126, 96)); } // 麻纤维索
FLinearColor CanColor() { return FLinearColor(FColor(128, 104, 84)); }  // 锈废铁罐
// 双桩间距：横跨一格建造位（300cm）内缩，桩在 Y=±140
constexpr float PostOffsetY = 140.f;
constexpr float WireHeightCm = 45.f; // 绊索离地高（绊脚踝量级）
} // namespace

ALDTripwireAlarm::ALDTripwireAlarm()
{
	PrimaryActorTick.bCanEverTick = false; // 手机架构：重叠事件+冷却定时器，不开 Tick

	// 旧单资源放置路径造价兜底；正式造价在建造构件表
	// TripwireAlarm 行（纤维+废铁）。耐久即 Health，与构件表
	// MaxHealth 60 一致（木桩脆，被打几下就倒）。
	CostResource = TEXT("Fiber");
	CostAmount = 4;
	MaxHealth = 60.f;
	Health = MaxHealth;

	// 绊索中间段走继承 Mesh：无碰撞不挡路，不投阴影
	if (Mesh)
	{
		Mesh->SetCollisionEnabled(ECollisionEnabled::NoCollision);
		Mesh->SetCastShadow(false);
		Mesh->SetMobility(EComponentMobility::Movable); // 垂落/绷紧需 Movable
	}

	auto MakeAssemblyMesh = [this](const TCHAR* Name) -> UStaticMeshComponent*
	{
		UStaticMeshComponent* Comp =
			CreateDefaultSubobject<UStaticMeshComponent>(Name);
		Comp->SetupAttachment(RootComponent);
		Comp->SetCollisionEnabled(ECollisionEnabled::NoCollision);
		Comp->SetCastShadow(false);
		Comp->SetMobility(EComponentMobility::Movable);
		return Comp;
	};
	PostMeshA = MakeAssemblyMesh(TEXT("PostMeshA"));
	PostMeshB = MakeAssemblyMesh(TEXT("PostMeshB"));
	WireMeshA = MakeAssemblyMesh(TEXT("WireMeshA"));
	WireMeshB = MakeAssemblyMesh(TEXT("WireMeshB"));
	CanMesh = MakeAssemblyMesh(TEXT("CanMesh"));

	TriggerBox = CreateDefaultSubobject<UBoxComponent>(TEXT("TriggerBox"));
	TriggerBox->SetupAttachment(RootComponent);
	// 横跨双桩：沿索方向（Y）罩满桩距，穿越方向（X）薄盒
	// 60cm 深，高度罩住角色胶囊下半防跳跃误判口径统一
	TriggerBox->InitBoxExtent(FVector(30.f, PostOffsetY, 60.f));
	TriggerBox->SetRelativeLocation(FVector(0.f, 0.f, 60.f));
	TriggerBox->SetCollisionEnabled(ECollisionEnabled::QueryOnly);
	TriggerBox->SetCollisionObjectType(ECC_WorldStatic);
	TriggerBox->SetCollisionResponseToAllChannels(ECR_Ignore);
	TriggerBox->SetCollisionResponseToChannel(ECC_Pawn, ECR_Overlap);
	// Visibility Block 让主角 Interact 射线能命中修理/重新武装
	// （盒高仅 120cm，射击遮挡面小；同电网 HitBox 口径）
	TriggerBox->SetCollisionResponseToChannel(ECC_Visibility, ECR_Block);
	TriggerBox->SetGenerateOverlapEvents(true);
	TriggerBox->SetCastShadow(false);
}

void ALDTripwireAlarm::BeginPlay()
{
	Super::BeginPlay();
	if (AlarmId.IsNone())
	{
		const FVector Loc = GetActorLocation();
		AlarmId = FName(*FString::Printf(TEXT("TripwireAlarm_Built_%d_%d"),
			FMath::RoundToInt(Loc.X / 10.f), FMath::RoundToInt(Loc.Y / 10.f)));
	}
	bArmed = bStartArmed;
	bCoolingDown = false;
	EnsureVisuals();
	RefreshVisual();
	if (TriggerBox)
	{
		TriggerBox->OnComponentBeginOverlap.AddDynamic(
			this, &ALDTripwireAlarm::HandleTriggerBeginOverlap);
		// 不做开局补查：读档/流式加载时感染者已站在索上不算
		// 「绊到」，等它离开再进来或下一只触发（与尖刺陷阱
		// 持续扎伤的补查口径不同，警报是边沿事件）
	}
}

void ALDTripwireAlarm::EndPlay(const EEndPlayReason::Type EndPlayReason)
{
	GetWorldTimerManager().ClearTimer(CooldownTimer);
	Super::EndPlay(EndPlayReason);
}

bool ALDTripwireAlarm::Interact(AActor* Interactor)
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
	if (bArmed)
	{
		return false; // 已武装/冷却中不用布置，状态看 GetInteractPrompt
	}
	// 一次性已触发：玩家重新绑索布置（免费，骨架口径）
	RearmAlarm();
	return true;
}

FText ALDTripwireAlarm::GetInteractPrompt() const
{
	if (!bArmed)
	{
		return FText::FromString(TEXT("重新布置绊索警报（已触发）"));
	}
	if (bCoolingDown)
	{
		return FText::FromString(TEXT("绊索警报（已触发，恢复中）"));
	}
	return FText::FromString(TEXT("绊索警报（已武装）"));
}

void ALDTripwireAlarm::RearmAlarm()
{
	if (bArmed && !bCoolingDown)
	{
		return;
	}
	GetWorldTimerManager().ClearTimer(CooldownTimer);
	bArmed = true;
	bCoolingDown = false;
	RefreshVisual();
	ULDSaveSubsystem::MarkDirty(this);
	OnTripwireRearmed.Broadcast(this);
}

void ALDTripwireAlarm::ResetAlarmState()
{
	GetWorldTimerManager().ClearTimer(CooldownTimer);
	bArmed = bStartArmed;
	bCoolingDown = false;
	RefreshVisual();
}

FLDTripwireAlarmSaveData ALDTripwireAlarm::ExportState() const
{
	FLDTripwireAlarmSaveData Data;
	Data.AlarmId = AlarmId;
	Data.bArmed = bArmed;
	return Data;
}

void ALDTripwireAlarm::ImportState(const FLDTripwireAlarmSaveData& Data)
{
	GetWorldTimerManager().ClearTimer(CooldownTimer);
	bArmed = Data.bArmed;
	bCoolingDown = false; // 冷却不进存档，读档后直接按武装状态走
	RefreshVisual();
}

void ALDTripwireAlarm::HandleTriggerBeginOverlap(
	UPrimitiveComponent* /*OverlappedComp*/, AActor* OtherActor,
	UPrimitiveComponent* /*OtherComp*/, int32 /*OtherBodyIndex*/,
	bool /*bFromSweep*/, const FHitResult& /*SweepResult*/)
{
	if (IsArmed() && ShouldTrigger(OtherActor))
	{
		TriggerAlarm(OtherActor);
	}
}

bool ALDTripwireAlarm::ShouldTrigger(AActor* Actor) const
{
	if (!Actor || Actor == this)
	{
		return false;
	}
	if (Cast<ALDInfectedCharacter>(Actor))
	{
		return true; // 感染者恒触发（Boss 是其子类）
	}
	if (bTriggerOnPlayer && Cast<ALDPlayerCharacter>(Actor))
	{
		return true;
	}
	if (bTriggerOnNPC && Cast<ALDCampNpcCharacter>(Actor))
	{
		return true;
	}
	return false;
}

void ALDTripwireAlarm::TriggerAlarm(AActor* TriggerActor)
{
	if (bOneShot)
	{
		bArmed = false; // 一次性：解除待玩家重新布置
	}
	else
	{
		bCoolingDown = true;
		if (UWorld* World = GetWorld())
		{
			World->GetTimerManager().SetTimer(CooldownTimer, this,
				&ALDTripwireAlarm::HandleCooldownFinished,
				FMath::Max(CooldownSeconds, 0.1f), /*bLoop=*/false);
		}
	}
	RefreshVisual();
	// 警报音：配了 AlarmSound 才播（未配/资产缺失静默，Toast
	// 与表现走委托）；节流键按本台 AlarmId，多台警报互不吞声
	if (!AlarmSound.IsNull())
	{
		if (ULDAudioManager* Audio = ULDAudioManager::Get(this))
		{
			Audio->PlayOneShotAtLocation(AlarmSound, GetActorLocation(),
				ELDOneShotKind::Generic, AlarmId);
		}
	}
	// 一次性触发是关键状态变化标脏；冷却型触发不标脏（状态
	// 自动恢复，夜袭连环触发标脏会高频写盘）
	if (bOneShot)
	{
		ULDSaveSubsystem::MarkDirty(this);
	}
	OnTripwireTriggered.Broadcast(this, TriggerActor);
}

void ALDTripwireAlarm::HandleCooldownFinished()
{
	bCoolingDown = false;
	RefreshVisual();
	OnTripwireRearmed.Broadcast(this);
}

void ALDTripwireAlarm::EnsureVisuals()
{
	UStaticMesh* Cube = LoadObject<UStaticMesh>(
		nullptr, TEXT("/Engine/BasicShapes/Cube.Cube"));
	UStaticMesh* Cylinder = LoadObject<UStaticMesh>(
		nullptr, TEXT("/Engine/BasicShapes/Cylinder.Cylinder"));
	auto SetupPost = [Cube](UStaticMeshComponent* Post, float Y,
		UMaterialInstanceDynamic*& Tint, ALDTripwireAlarm* Self)
	{
		if (Post && !Post->GetStaticMesh() && Cube)
		{
			Post->SetStaticMesh(Cube);
			// 木桩约 10x10x70cm，微倾斜手工感
			Post->SetRelativeScale3D(FVector(0.1f, 0.1f, 0.7f));
			Post->SetRelativeLocation(FVector(0.f, Y, 35.f));
			Post->SetRelativeRotation(FRotator(Y > 0.f ? 3.f : -4.f, 0.f, 2.f));
			Self->ApplyPlaceholderTint(Tint, Post, PostColor());
		}
	};
	SetupPost(PostMeshA, -PostOffsetY, PostTintMaterialA, this);
	SetupPost(PostMeshB, PostOffsetY, PostTintMaterialB, this);
	// 绊索三段：中间段走继承 Mesh（水平），两侧斜段连桩顶到
	// 中段两端，拼出垂索弧线；具体位置/角度在 RefreshVisual
	// 按武装状态统一摆（武装绷紧、触发垂落）
	auto SetupWire = [Cube](UStaticMeshComponent* Wire,
		UMaterialInstanceDynamic*& Tint, ALDTripwireAlarm* Self)
	{
		if (Wire && !Wire->GetStaticMesh() && Cube)
		{
			Wire->SetStaticMesh(Cube);
			Self->ApplyPlaceholderTint(Tint, Wire, WireColor());
		}
	};
	SetupWire(Mesh, WireTintMaterial, this);
	SetupWire(WireMeshA, WireTintMaterialA, this);
	SetupWire(WireMeshB, WireTintMaterialB, this);
	if (CanMesh && !CanMesh->GetStaticMesh() && Cylinder)
	{
		CanMesh->SetStaticMesh(Cylinder);
		// 废铁罐约 16cm 径、24cm 高，挂 A 桩内侧（位置在
		// RefreshVisual 按状态摆）
		CanMesh->SetRelativeScale3D(FVector(0.16f, 0.16f, 0.24f));
		ApplyPlaceholderTint(CanTintMaterial, CanMesh, CanColor());
	}
}

void ALDTripwireAlarm::RefreshVisual()
{
	const bool bTaut = IsArmed();
	// 绊索三段摆位：武装时中段高 WireHeightCm、斜段微垂；
	// 触发/冷却时整索垂落贴地（中段 8cm、斜段陡降），状态
	// 一眼可辨。段长按桩距三等分约 95cm，粗 2cm。
	const float MidZ = bTaut ? WireHeightCm - 6.f : 8.f;
	const float EndZ = bTaut ? WireHeightCm : 30.f;
	auto PlaceWire = [](UStaticMeshComponent* Wire, float Y, float Z,
		float PitchDeg)
	{
		if (!Wire)
		{
			return;
		}
		Wire->SetRelativeScale3D(FVector(0.02f, 0.95f, 0.02f));
		Wire->SetRelativeLocation(FVector(0.f, Y, Z));
		// 索沿 Y 轴：绕 X 轴倾斜实现垂落坡度
		Wire->SetRelativeRotation(FRotator(0.f, 0.f, PitchDeg));
	};
	const float SlopeDeg = FMath::RadiansToDegrees(
		FMath::Atan2(EndZ - MidZ, 95.f));
	PlaceWire(Mesh, 0.f, MidZ, 0.f);
	PlaceWire(WireMeshA, -95.f, (EndZ + MidZ) * 0.5f, -SlopeDeg);
	PlaceWire(WireMeshB, 95.f, (EndZ + MidZ) * 0.5f, SlopeDeg);
	if (CanMesh)
	{
		// 武装：罐子挂在 A 桩顶内侧高处；触发：罐子落到桩脚
		CanMesh->SetRelativeLocation(bTaut
			? FVector(14.f, -PostOffsetY + 16.f, 58.f)
			: FVector(20.f, -PostOffsetY + 30.f, 12.f));
		CanMesh->SetRelativeRotation(bTaut
			? FRotator(8.f, 0.f, 6.f) : FRotator(84.f, 0.f, 20.f));
	}
}

void ALDTripwireAlarm::ApplyPlaceholderTint(UMaterialInstanceDynamic*& Mid,
	UStaticMeshComponent* MeshComp, const FLinearColor& Color)
{
	if (!MeshComp)
	{
		return;
	}
	if (!Mid)
	{
		Mid = MeshComp->CreateDynamicMaterialInstance(0);
	}
	if (Mid)
	{
		Mid->SetVectorParameterValue(TEXT("Color"), Color);
		Mid->SetVectorParameterValue(TEXT("BaseColor"), Color);
		Mid->SetVectorParameterValue(TEXT("Tint"), Color);
	}
}

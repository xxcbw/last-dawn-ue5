#include "World/LDSpikeTrap.h"
#include "Combat/LDCombatTypes.h"
#include "Combat/LDDamageReceiverComponent.h"
#include "Components/BoxComponent.h"
#include "Components/InstancedStaticMeshComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/StaticMesh.h"
#include "Engine/World.h"
#include "GameFramework/Character.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "Kismet/GameplayStatics.h"
#include "LDInfectedCharacter.h"
#include "LDPlayerCharacter.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "NPC/LDCampNpcCharacter.h"
#include "Systems/LDSaveSubsystem.h"
#include "TimerManager.h"

DEFINE_LOG_CATEGORY_STATIC(LogLDSpikeTrap, Log, All);

namespace
{
// 占位色（灰黄低饱和末世色，绝不白膜；与 LDRainCollector 同口径）
FLinearColor BaseColor() { return FLinearColor(FColor(96, 76, 56)); }    // 旧木底座
FLinearColor SpikeColor() { return FLinearColor(FColor(122, 96, 78)); }  // 锈铁尖刺
// 尖刺阵列：4x4 共 16 根，间距 70cm 铺满一格建造位（300cm）
constexpr int32 SpikeGridCount = 4;
constexpr float SpikeSpacingCm = 70.f;
} // namespace

ALDSpikeTrap::ALDSpikeTrap()
{
	PrimaryActorTick.bCanEverTick = false; // 手机架构：重叠事件+占用定时器，不开 Tick

	// 旧单资源放置路径造价兜底；正式造价在建造构件表
	// SpikeTrap 行（木板+废铁）。耐久即 Health，与构件表
	// MaxHealth 120 一致。
	CostResource = TEXT("Scrap");
	CostAmount = 4;
	MaxHealth = 120.f;
	Health = MaxHealth;

	// 底座走继承 Mesh：无碰撞不挡路（陷阱不阻挡，见类注释），
	// 不投阴影（默认均衡档阴影预算留给建筑/角色）
	if (Mesh)
	{
		Mesh->SetCollisionEnabled(ECollisionEnabled::NoCollision);
		Mesh->SetCastShadow(false);
	}

	SpikeMesh = CreateDefaultSubobject<UInstancedStaticMeshComponent>(TEXT("SpikeMesh"));
	SpikeMesh->SetupAttachment(RootComponent);
	SpikeMesh->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	SpikeMesh->SetCastShadow(false);
	SpikeMesh->SetMobility(EComponentMobility::Movable); // 失效收起需 Movable

	TriggerBox = CreateDefaultSubobject<UBoxComponent>(TEXT("TriggerBox"));
	TriggerBox->SetupAttachment(RootComponent);
	// 一格建造位 300cm 见方内缩到 280，高度罩住角色胶囊下半
	TriggerBox->InitBoxExtent(FVector(140.f, 140.f, 60.f));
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

void ALDSpikeTrap::BeginPlay()
{
	Super::BeginPlay();
	if (TrapId.IsNone())
	{
		const FVector Loc = GetActorLocation();
		TrapId = FName(*FString::Printf(TEXT("SpikeTrap_Built_%d_%d"),
			FMath::RoundToInt(Loc.X / 10.f), FMath::RoundToInt(Loc.Y / 10.f)));
	}
	EnsureVisuals();
	RefreshVisual();
	if (TriggerBox)
	{
		TriggerBox->OnComponentBeginOverlap.AddDynamic(
			this, &ALDSpikeTrap::HandleTriggerBeginOverlap);
		TriggerBox->OnComponentEndOverlap.AddDynamic(
			this, &ALDSpikeTrap::HandleTriggerEndOverlap);
		// 读档/流式加载时已有感染者站在陷阱上不会有新
		// BeginOverlap，一次性补查登记（同 LDReachTrigger 口径）
		TArray<AActor*> Overlapping;
		TriggerBox->GetOverlappingActors(Overlapping);
		for (AActor* Actor : Overlapping)
		{
			if (ShouldTrigger(Actor))
			{
				AddOccupant(Actor);
			}
		}
	}
}

void ALDSpikeTrap::EndPlay(const EEndPlayReason::Type EndPlayReason)
{
	GetWorldTimerManager().ClearTimer(DamageTimer);
	// 销毁/流式卸载前恢复全体占用者减速，不留残余慢速
	for (const FOccupantState& State : Occupants)
	{
		RestoreSlow(State);
	}
	Occupants.Reset();
	Super::EndPlay(EndPlayReason);
}

bool ALDSpikeTrap::Interact(AActor* Interactor)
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
	if (Health >= MaxHealth || !OnRepairRequested.IsBound())
	{
		return false; // 满耐久不用修；无监听不做免费修理（本类不碰背包）
	}
	OnRepairRequested.Broadcast(this, Who);
	return true;
}

FText ALDSpikeTrap::GetInteractPrompt() const
{
	const int32 Durability = FMath::CeilToInt(FMath::Max(Health, 0.f));
	const int32 MaxDurability = FMath::FloorToInt(FMath::Max(MaxHealth, 1.f));
	if (IsExhausted())
	{
		return FText::Format(
			FText::FromString(TEXT("修理尖刺陷阱（已失效，耐久 0/{0}）")),
			FText::AsNumber(MaxDurability));
	}
	if (Health < MaxHealth)
	{
		return FText::Format(
			FText::FromString(TEXT("修理尖刺陷阱（耐久 {0}/{1}）")),
			FText::AsNumber(Durability), FText::AsNumber(MaxDurability));
	}
	return FText::Format(
		FText::FromString(TEXT("尖刺陷阱（耐久 {0}/{1}）")),
		FText::AsNumber(Durability), FText::AsNumber(MaxDurability));
}

float ALDSpikeTrap::RepairTrap(float Amount)
{
	if (Amount <= 0.f)
	{
		return Health;
	}
	// 修理上限即抬升后的 MaxHealth；存量 Health 若已超上限
	// （旧路径直写增益耐久）先把上限抬到存量，修理不反扣。
	if (FMath::IsFinite(Health) && Health > MaxHealth)
	{
		MaxHealth = Health;
	}
	Health = FMath::Clamp(Health + Amount, 0.f, FMath::Max(MaxHealth, 1.f));
	RefreshVisual(); // 修到 >0 尖刺自动升起重新武装
	// 修理动了材料与耐久，标脏合并自动存（连续扎伤损耗不标脏，
	// 口径同收集器蓄水，避免夜袭时高频写盘）
	ULDSaveSubsystem::MarkDirty(this);
	return Health;
}

void ALDSpikeTrap::SyncDurability(float NewDurability, float DurabilityCeiling)
{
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
	RefreshVisual(); // 修回 >0 尖刺升起、打到 0 尖刺收起
}

void ALDSpikeTrap::ResetTrapState()
{
	GetWorldTimerManager().ClearTimer(DamageTimer);
	for (const FOccupantState& State : Occupants)
	{
		RestoreSlow(State);
	}
	Occupants.Reset();
	MaxHealth = 120.f; // 回构造标准上限，增益不随池复用残留/叠乘
	Health = MaxHealth;
	RefreshVisual();
}

FLDSpikeTrapSaveData ALDSpikeTrap::ExportState() const
{
	FLDSpikeTrapSaveData Data;
	Data.TrapId = TrapId;
	Data.Durability = Health;
	Data.MaxDurability = FMath::IsFinite(MaxHealth) ? MaxHealth : 0.f;
	return Data;
}

void ALDSpikeTrap::ImportState(const FLDSpikeTrapSaveData& Data)
{
	// 先抬上限再恢复耐久：上限取存档 MaxDurability 与剩余
	// 耐久的较大者、只升不降——增益座受损后读档上限不丢，
	// 旧档无 MaxDurability 时剩余耐久里的增益值也不被钳掉；
	// 绝对值恢复，重复读档不叠乘。标准座上限恒等。
	SyncDurability(Data.Durability, Data.MaxDurability);
}

void ALDSpikeTrap::HandleTriggerBeginOverlap(
	UPrimitiveComponent* /*OverlappedComp*/, AActor* OtherActor,
	UPrimitiveComponent* /*OtherComp*/, int32 /*OtherBodyIndex*/,
	bool /*bFromSweep*/, const FHitResult& /*SweepResult*/)
{
	if (ShouldTrigger(OtherActor))
	{
		AddOccupant(OtherActor);
	}
}

void ALDSpikeTrap::HandleTriggerEndOverlap(
	UPrimitiveComponent* /*OverlappedComp*/, AActor* OtherActor,
	UPrimitiveComponent* /*OtherComp*/, int32 /*OtherBodyIndex*/)
{
	RemoveOccupant(OtherActor);
}

bool ALDSpikeTrap::ShouldTrigger(AActor* Actor) const
{
	if (!Actor || Actor == this)
	{
		return false;
	}
	// 感染者恒触发（Boss 是其子类，一并包含）
	if (Cast<ALDInfectedCharacter>(Actor))
	{
		return true;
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

void ALDSpikeTrap::AddOccupant(AActor* Actor)
{
	if (!Actor || IsExhausted())
	{
		return; // 失效陷阱不登记不扎伤，修理后靠新进入/补查重新触发
	}
	// 建造修理经 SyncDurability 已对齐视觉；这里仍顺手对齐，
	// 兜住直接改 Health 的外部路径
	RefreshVisual();
	for (const FOccupantState& State : Occupants)
	{
		if (State.Actor.Get() == Actor)
		{
			return; // 已登记（胶囊多组件重叠只算一次）
		}
	}
	FOccupantState NewState;
	NewState.Actor = Actor;
	Occupants.Add(NewState);
	// 踩入立即扎一跳+减速，之后定时器周期扎（首跳不等待，
	// 防快速穿过陷阱零代价）
	FOccupantState& State = Occupants.Last();
	ApplySlow(State);
	ApplySpikeHit(Actor);
	if (IsExhausted())
	{
		HandleExhausted();
		return;
	}
	if (UWorld* World = GetWorld())
	{
		if (!World->GetTimerManager().IsTimerActive(DamageTimer))
		{
			World->GetTimerManager().SetTimer(DamageTimer, this,
				&ALDSpikeTrap::DamageTick,
				FMath::Max(DamageIntervalSeconds, 0.1f), /*bLoop=*/true);
		}
	}
}

void ALDSpikeTrap::RemoveOccupant(AActor* Actor)
{
	for (int32 Index = Occupants.Num() - 1; Index >= 0; --Index)
	{
		if (Occupants[Index].Actor.Get() == Actor)
		{
			RestoreSlow(Occupants[Index]);
			Occupants.RemoveAt(Index);
		}
	}
	if (Occupants.IsEmpty())
	{
		GetWorldTimerManager().ClearTimer(DamageTimer); // 无人踩不跑定时器
	}
}

void ALDSpikeTrap::DamageTick()
{
	// 外部改耐久后视觉对齐兜底（见 AddOccupant 注释）
	RefreshVisual();
	for (int32 Index = Occupants.Num() - 1; Index >= 0; --Index)
	{
		AActor* Actor = Occupants[Index].Actor.Get();
		ULDDamageReceiverComponent* Receiver = Actor
			? Actor->FindComponentByClass<ULDDamageReceiverComponent>() : nullptr;
		if (!Actor || (Receiver && !Receiver->IsAlive()))
		{
			// 已销毁/已死（尸体留在陷阱上不继续损耗耐久）
			RestoreSlow(Occupants[Index]);
			Occupants.RemoveAt(Index);
			continue;
		}
		ApplySlow(Occupants[Index]); // 外部改过速度时按新基数重减速
		ApplySpikeHit(Actor);
		if (IsExhausted())
		{
			HandleExhausted();
			return;
		}
	}
	if (Occupants.IsEmpty())
	{
		GetWorldTimerManager().ClearTimer(DamageTimer);
	}
}

bool ALDSpikeTrap::ApplySpikeHit(AActor* Target)
{
	if (!Target || IsExhausted() || DamagePerHit <= 0.f)
	{
		return false;
	}
	FLDDamageInfo Info;
	Info.BaseDamage = DamagePerHit;
	Info.DamageType = ELDDamageType::Melee; // 物理扎伤，吃近战抗性
	Info.HitZone = ELDHitZone::Limb;        // 扎脚，不吃爆头倍率
	Info.StaggerPower = StaggerPowerPerHit;
	Info.HitLocation = Target->GetActorLocation();
	Info.HitDirection = FVector::UpVector;
	Info.Instigator = this;
	float Dealt = 0.f;
	if (ULDDamageReceiverComponent* Receiver =
		Target->FindComponentByClass<ULDDamageReceiverComponent>())
	{
		Dealt = Receiver->ApplyDamageInfo(Info);
	}
	else
	{
		Dealt = ULDDamageReceiverComponent::ApplyDamageWithoutReceiver(Target, Info)
			? DamagePerHit : 0.f;
	}
	if (Dealt <= 0.f)
	{
		return false; // 目标已死/免疫：不损耗耐久
	}
	const float Loss = FMath::Min(DurabilityLossPerHit, Health);
	Health = FMath::Max(0.f, Health - Loss);
	OnDurabilityChanged.Broadcast(this, Health, Loss);
	return true;
}

void ALDSpikeTrap::ApplySlow(FOccupantState& State)
{
	ACharacter* Character = Cast<ACharacter>(State.Actor.Get());
	UCharacterMovementComponent* Move = Character
		? Character->GetCharacterMovement() : nullptr;
	if (!Move)
	{
		return;
	}
	const float Current = Move->MaxWalkSpeed;
	if (State.bSlowed && FMath::IsNearlyEqual(Current, State.AppliedSpeed, 1.f))
	{
		return; // 减速仍生效，不重复打折
	}
	// 首次减速，或外部系统改过速度（狂暴/Boss 阶段）：以当前
	// 速度为新基数重新打折
	State.BaseSpeed = Current;
	State.AppliedSpeed = Current * FMath::Clamp(SlowMultiplier, 0.05f, 1.f);
	State.bSlowed = true;
	Move->MaxWalkSpeed = State.AppliedSpeed;
}

void ALDSpikeTrap::RestoreSlow(const FOccupantState& State)
{
	if (!State.bSlowed)
	{
		return;
	}
	ACharacter* Character = Cast<ACharacter>(State.Actor.Get());
	UCharacterMovementComponent* Move = Character
		? Character->GetCharacterMovement() : nullptr;
	if (!Move)
	{
		return;
	}
	// 只在当前速度仍是本陷阱设下的减速值时恢复；外部已改速
	// 则以外部为准，不覆盖（见类注释多陷阱重叠局限）
	if (FMath::IsNearlyEqual(Move->MaxWalkSpeed, State.AppliedSpeed, 1.f))
	{
		Move->MaxWalkSpeed = State.BaseSpeed;
	}
}

void ALDSpikeTrap::HandleExhausted()
{
	GetWorldTimerManager().ClearTimer(DamageTimer);
	for (const FOccupantState& State : Occupants)
	{
		RestoreSlow(State);
	}
	Occupants.Reset();
	RefreshVisual();
	// 失效是关键状态变化，标脏合并自动存（逐跳损耗不标脏）
	ULDSaveSubsystem::MarkDirty(this);
	OnTrapExhausted.Broadcast(this);
}

void ALDSpikeTrap::EnsureVisuals()
{
	// 底座：继承 Mesh 未指定网格时套旧木板（约 280x280x12cm，
	// 铺满触发盒）；蓝图已指定正式网格不覆盖
	if (Mesh && !Mesh->GetStaticMesh())
	{
		if (UStaticMesh* Cube = LoadObject<UStaticMesh>(
			nullptr, TEXT("/Engine/BasicShapes/Cube.Cube")))
		{
			Mesh->SetStaticMesh(Cube);
			Mesh->SetRelativeScale3D(FVector(2.8f, 2.8f, 0.12f));
			Mesh->SetRelativeLocation(FVector(0.f, 0.f, 6.f));
			ApplyPlaceholderTint(BaseTintMaterial, Mesh, BaseColor());
		}
	}
	// 尖刺：实例化锥阵列（一次 DrawCall）。蓝图已给 SpikeMesh
	// 指定网格/实例时不覆盖；只给网格没给实例时按阵列补实例。
	if (SpikeMesh && SpikeMesh->GetInstanceCount() == 0)
	{
		if (!SpikeMesh->GetStaticMesh())
		{
			if (UStaticMesh* Cone = LoadObject<UStaticMesh>(
				nullptr, TEXT("/Engine/BasicShapes/Cone.Cone")))
			{
				SpikeMesh->SetStaticMesh(Cone);
				ApplyPlaceholderTint(SpikeTintMaterial, SpikeMesh, SpikeColor());
			}
		}
		if (SpikeMesh->GetStaticMesh())
		{
			// 引擎 Cone 高 100cm、底径 100cm：缩到约 20cm 粗、
			// 45cm 高，锥尖朝上（Cone 原点在中心，抬 22.5+底座
			// 12cm）；逐根确定性微倾斜，末世手工感不整齐列队
			const float HalfSpan = (SpikeGridCount - 1) * SpikeSpacingCm * 0.5f;
			for (int32 X = 0; X < SpikeGridCount; ++X)
			{
				for (int32 Y = 0; Y < SpikeGridCount; ++Y)
				{
					const int32 Seed = X * SpikeGridCount + Y;
					const float TiltX = static_cast<float>((Seed * 37) % 13) - 6.f;
					const float TiltY = static_cast<float>((Seed * 53) % 13) - 6.f;
					const FTransform Instance(
						FRotator(TiltX, 0.f, TiltY),
						FVector(-HalfSpan + X * SpikeSpacingCm,
							-HalfSpan + Y * SpikeSpacingCm, 34.f),
						FVector(0.2f, 0.2f, 0.45f));
					SpikeMesh->AddInstance(Instance);
				}
			}
		}
	}
}

void ALDSpikeTrap::RefreshVisual()
{
	const bool bExhausted = IsExhausted();
	if (bExhausted == bExhaustedVisual && SpikeMesh)
	{
		// 状态没变不重复移（DamageTick 每跳调到这里）
		if (FMath::IsNearlyEqual(SpikeMesh->GetRelativeLocation().Z,
			bExhausted ? -40.f : 0.f, 0.1f))
		{
			return;
		}
	}
	bExhaustedVisual = bExhausted;
	if (SpikeMesh)
	{
		// 失效尖刺沉入底座下（肉眼可辨已失效，待修理升起）
		SpikeMesh->SetRelativeLocation(FVector(0.f, 0.f, bExhausted ? -40.f : 0.f));
	}
}

void ALDSpikeTrap::ApplyPlaceholderTint(UMaterialInstanceDynamic*& Mid,
	UPrimitiveComponent* MeshComp, const FLinearColor& Color)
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

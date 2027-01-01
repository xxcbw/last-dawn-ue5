#include "World/LDElectricFence.h"
#include "Combat/LDCombatTypes.h"
#include "Combat/LDDamageReceiverComponent.h"
#include "Components/BoxComponent.h"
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

DEFINE_LOG_CATEGORY_STATIC(LogLDElectricFence, Log, All);

namespace
{
// 占位色（灰黄低饱和末世色，绝不白膜；与 LDRainCollector 同口径）。
// 横线/指示灯颜色是通电状态信号：通电暗黄+绿灯、断电锈色+暗红灯。
FLinearColor BaseColor() { return FLinearColor(FColor(104, 98, 88)); }       // 灰混凝土底座
FLinearColor PostColor() { return FLinearColor(FColor(110, 84, 64)); }       // 锈铁立柱
FLinearColor WirePoweredColor() { return FLinearColor(FColor(196, 164, 84)); } // 通电暗黄线
FLinearColor WireOffColor() { return FLinearColor(FColor(122, 96, 78)); }    // 断电锈线
FLinearColor LampOnColor() { return FLinearColor(FColor(120, 180, 90)); }    // 通电绿灯
FLinearColor LampOffColor() { return FLinearColor(FColor(110, 52, 44)); }    // 断电暗红灯
// 未连发电机时的重连间隔（秒）：0.2Hz 低频扫描，连上即停
constexpr float LinkRetryIntervalSeconds = 5.f;
} // namespace

ALDElectricFence::ALDElectricFence()
{
	PrimaryActorTick.bCanEverTick = false; // 手机架构：重叠事件+电击/重连定时器，不开 Tick

	// 旧单资源放置路径造价兜底；正式造价在建造构件表
	// ElectricFence 行（待集成，见 Docs/PowerSystem.md 建议值：
	// 废铁做线柱+木板底座）。耐久即 Health，与构件表建议
	// MaxHealth 180 一致。
	CostResource = TEXT("Scrap");
	CostAmount = 5;
	MaxHealth = 180.f;
	Health = MaxHealth;

	// 底座走继承 Mesh：无碰撞不挡路（阻挡靠 HitBox），不投阴影
	// （默认均衡档阴影预算留给建筑/角色）
	if (Mesh)
	{
		Mesh->SetCollisionEnabled(ECollisionEnabled::NoCollision);
		Mesh->SetCastShadow(false);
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
	WireMeshC = MakeAssemblyMesh(TEXT("WireMeshC"));
	LampMesh = MakeAssemblyMesh(TEXT("LampMesh"));

	HitBox = CreateDefaultSubobject<UBoxComponent>(TEXT("HitBox"));
	HitBox->SetupAttachment(RootComponent);
	// 一格建造位 300cm 宽、180cm 高、薄盒：Visibility 供交互
	// 射线、Pawn 防穿（断电时仍是物理障碍）；相邻段 HitBox 相接
	// 成连续防线。不挡战斗射线（围栏不是掩体，同收集器口径）
	HitBox->InitBoxExtent(FVector(150.f, 12.f, 90.f));
	HitBox->SetRelativeLocation(FVector(0.f, 0.f, 90.f));
	HitBox->SetCollisionEnabled(ECollisionEnabled::QueryOnly);
	HitBox->SetCollisionObjectType(ECC_WorldStatic);
	HitBox->SetCollisionResponseToAllChannels(ECR_Ignore);
	HitBox->SetCollisionResponseToChannel(ECC_Visibility, ECR_Block);
	HitBox->SetCollisionResponseToChannel(ECC_Pawn, ECR_Block);

	TriggerBox = CreateDefaultSubobject<UBoxComponent>(TEXT("TriggerBox"));
	TriggerBox->SetupAttachment(RootComponent);
	// 比 HitBox 深：感染者被 HitBox 挡在栏外时胶囊仍在触发盒内
	// 吃电击；只重叠不阻挡（阻挡是 HitBox 的事）
	TriggerBox->InitBoxExtent(FVector(150.f, 45.f, 90.f));
	TriggerBox->SetRelativeLocation(FVector(0.f, 0.f, 90.f));
	TriggerBox->SetCollisionEnabled(ECollisionEnabled::QueryOnly);
	TriggerBox->SetCollisionObjectType(ECC_WorldStatic);
	TriggerBox->SetCollisionResponseToAllChannels(ECR_Ignore);
	TriggerBox->SetCollisionResponseToChannel(ECC_Pawn, ECR_Overlap);
	TriggerBox->SetGenerateOverlapEvents(true);
	TriggerBox->SetCastShadow(false);
}

void ALDElectricFence::BeginPlay()
{
	Super::BeginPlay();
	if (FenceId.IsNone())
	{
		const FVector Loc = GetActorLocation();
		FenceId = FName(*FString::Printf(TEXT("ElectricFence_Built_%d_%d"),
			FMath::RoundToInt(Loc.X / 10.f), FMath::RoundToInt(Loc.Y / 10.f)));
	}
	EnsureVisuals();
	RefreshVisual();
	if (TriggerBox)
	{
		TriggerBox->OnComponentBeginOverlap.AddDynamic(
			this, &ALDElectricFence::HandleTriggerBeginOverlap);
		TriggerBox->OnComponentEndOverlap.AddDynamic(
			this, &ALDElectricFence::HandleTriggerEndOverlap);
		// 读档/流式加载时已有感染者贴在栏上不会有新 BeginOverlap，
		// 一次性补查登记（同尖刺陷阱口径）；此时尚未通电只登记，
		// 下面注册发电机若分配到电会立即电击已贴栏者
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
	// 向最近发电机注册功率占用（损坏状态不注册，见
	// TryLinkToNearestGenerator）；没连上则低频重试（先建围栏
	// 后建发电机的顺序也能自动接上）
	TryLinkToNearestGenerator();
	RefreshLinkRetryTimer();
}

void ALDElectricFence::EndPlay(const EEndPlayReason::Type EndPlayReason)
{
	bEndingPlay = true;
	GetWorldTimerManager().ClearTimer(ShockTimer);
	GetWorldTimerManager().ClearTimer(LinkRetryTimer);
	// 销毁/流式卸载前恢复全体占用者减速，不留残余慢速
	for (FFenceOccupantState& State : Occupants)
	{
		RestoreSlow(State);
	}
	Occupants.Reset();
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

bool ALDElectricFence::Interact(AActor* Interactor)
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

FText ALDElectricFence::GetInteractPrompt() const
{
	const int32 Durability = FMath::CeilToInt(FMath::Max(Health, 0.f));
	const int32 MaxDurability = FMath::FloorToInt(FMath::Max(MaxHealth, 1.f));
	if (IsBroken())
	{
		return FText::Format(
			FText::FromString(TEXT("修理电网围栏（已损坏，耐久 0/{0}）")),
			FText::AsNumber(MaxDurability));
	}
	if (bPowered)
	{
		return FText::Format(
			FText::FromString(TEXT("电网围栏（通电中，耐久 {0}/{1}）")),
			FText::AsNumber(Durability), FText::AsNumber(MaxDurability));
	}
	if (const ALDGenerator* Generator = LinkedGenerator.Get())
	{
		// 已连发电机但没电：明说原因，不假装在工作
		return FText::Format(
			FText::FromString(Generator->GetTotalSupplyWatts() > 0.5f
				? TEXT("电网围栏（超载断电，耐久 {0}/{1}）")
				: TEXT("电网围栏（发电机未启动，耐久 {0}/{1}）")),
			FText::AsNumber(Durability), FText::AsNumber(MaxDurability));
	}
	return FText::Format(
		FText::FromString(TEXT("电网围栏（未连接发电机，耐久 {0}/{1}）")),
		FText::AsNumber(Durability), FText::AsNumber(MaxDurability));
}

float ALDElectricFence::RepairFence(float Amount)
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
	}
	// 修理动了材料与耐久，标脏合并自动存（逐跳损耗不标脏，
	// 口径同尖刺陷阱）
	ULDSaveSubsystem::MarkDirty(this);
	return Health;
}

void ALDElectricFence::SyncDurability(float NewDurability, float DurabilityCeiling)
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
	}
}

void ALDElectricFence::ResetFenceState()
{
	bSuppressPowerBroadcast = true;
	GetWorldTimerManager().ClearTimer(ShockTimer);
	for (FFenceOccupantState& State : Occupants)
	{
		RestoreSlow(State);
	}
	Occupants.Reset();
	MaxHealth = 180.f; // 回构造标准上限，增益不随池复用残留/叠乘
	Health = MaxHealth;
	if (ALDGenerator* Generator = LinkedGenerator.Get())
	{
		LinkedGenerator.Reset();
		Generator->UnregisterConsumer(this);
	}
	bPowered = false;
	TryLinkToNearestGenerator();
	RefreshLinkRetryTimer();
	RefreshVisual();
	bSuppressPowerBroadcast = false;
}

bool ALDElectricFence::LinkToGenerator(ALDGenerator* Generator)
{
	if (!Generator || IsBroken() || bEndingPlay)
	{
		return false; // 损坏围栏不占功率，修理后走 TryLink 重新注册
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

bool ALDElectricFence::TryLinkToNearestGenerator()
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

void ALDElectricFence::OnPowerSupplyChanged(bool bNewPowered)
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
	if (bPowered)
	{
		// 来电时已贴栏的占用者立即电击一跳+减速（断电期间只登记
		// 未电击，不能让它们白贴到下一跳定时器）
		for (int32 Index = Occupants.Num() - 1; Index >= 0; --Index)
		{
			AActor* Actor = Occupants[Index].Actor.Get();
			if (!Actor)
			{
				Occupants.RemoveAt(Index);
				continue;
			}
			ApplySlow(Occupants[Index]);
			ApplyShockHit(Actor);
			if (IsBroken())
			{
				return; // 电击损耗打坏了围栏，HandleBroken 已处理
			}
		}
		if (!Occupants.IsEmpty())
		{
			if (UWorld* World = GetWorld())
			{
				if (!World->GetTimerManager().IsTimerActive(ShockTimer))
				{
					World->GetTimerManager().SetTimer(ShockTimer, this,
						&ALDElectricFence::ShockTick,
						FMath::Max(ShockIntervalSeconds, 0.1f), /*bLoop=*/true);
				}
			}
		}
	}
	else
	{
		// 断电：停电击、恢复全体减速；占用者登记保留（来电时
		// 上面立即电击，离开时 EndOverlap 正常注销）
		GetWorldTimerManager().ClearTimer(ShockTimer);
		for (FFenceOccupantState& State : Occupants)
		{
			RestoreSlow(State);
		}
	}
}

void ALDElectricFence::OnPowerSourceLost()
{
	// 发电机被拆/销毁：清连接并低频重试找其他发电机（本段也在
	// 销毁中时不启动定时器，见 RefreshLinkRetryTimer 守卫）
	LinkedGenerator.Reset();
	RefreshLinkRetryTimer();
}

FLDElectricFenceState ALDElectricFence::ExportState() const
{
	FLDElectricFenceState Data;
	Data.FenceId = FenceId;
	Data.Durability = Health;
	Data.MaxDurability = FMath::IsFinite(MaxHealth) ? MaxHealth : 0.f;
	return Data;
}

void ALDElectricFence::ImportState(const FLDElectricFenceState& Data)
{
	// FenceId 以本段配置/派生为准不被存档覆盖；读档恢复不广播
	// 事件（电力注册/注销照常，通电状态由发电机分配决定）
	bSuppressPowerBroadcast = true;
	// 先抬上限再恢复耐久（同尖刺陷阱 ImportState 口径）：
	// 上限取存档 MaxDurability 与剩余耐久的较大者、只升
	// 不降，增益段受损后读档不丢上限、旧档增益值不被钳掉、
	// 重复读档不叠乘；电力注册/注销由 SyncDurability 按
	// 损坏状态翻转处理，标准段上限恒等。
	SyncDurability(Data.Durability, Data.MaxDurability);
	RefreshVisual();
	bSuppressPowerBroadcast = false;
}

void ALDElectricFence::HandleTriggerBeginOverlap(
	UPrimitiveComponent* /*OverlappedComp*/, AActor* OtherActor,
	UPrimitiveComponent* /*OtherComp*/, int32 /*OtherBodyIndex*/,
	bool /*bFromSweep*/, const FHitResult& /*SweepResult*/)
{
	if (ShouldTrigger(OtherActor))
	{
		AddOccupant(OtherActor);
	}
}

void ALDElectricFence::HandleTriggerEndOverlap(
	UPrimitiveComponent* /*OverlappedComp*/, AActor* OtherActor,
	UPrimitiveComponent* /*OtherComp*/, int32 /*OtherBodyIndex*/)
{
	RemoveOccupant(OtherActor);
}

bool ALDElectricFence::ShouldTrigger(AActor* Actor) const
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
	if (bShockPlayer && Cast<ALDPlayerCharacter>(Actor))
	{
		return true;
	}
	if (bShockNPC && Cast<ALDCampNpcCharacter>(Actor))
	{
		return true;
	}
	return false;
}

void ALDElectricFence::AddOccupant(AActor* Actor)
{
	if (!Actor)
	{
		return;
	}
	for (const FFenceOccupantState& State : Occupants)
	{
		if (State.Actor.Get() == Actor)
		{
			return; // 已登记（胶囊多组件重叠只算一次）
		}
	}
	FFenceOccupantState NewState;
	NewState.Actor = Actor;
	Occupants.Add(NewState);
	if (!bPowered || IsBroken())
	{
		return; // 断电/损坏只登记不电击，来电时统一立即电击
	}
	// 贴栏立即电击一跳+减速，之后定时器周期电（首跳不等待，
	// 防快速贴栏又离开零代价）
	FFenceOccupantState& State = Occupants.Last();
	ApplySlow(State);
	ApplyShockHit(Actor);
	if (IsBroken())
	{
		return; // HandleBroken 已停定时器/注销电力
	}
	if (UWorld* World = GetWorld())
	{
		if (!World->GetTimerManager().IsTimerActive(ShockTimer))
		{
			World->GetTimerManager().SetTimer(ShockTimer, this,
				&ALDElectricFence::ShockTick,
				FMath::Max(ShockIntervalSeconds, 0.1f), /*bLoop=*/true);
		}
	}
}

void ALDElectricFence::RemoveOccupant(AActor* Actor)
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
		GetWorldTimerManager().ClearTimer(ShockTimer); // 无人贴栏不跑定时器
	}
}

void ALDElectricFence::ShockTick()
{
	if (!bPowered || IsBroken())
	{
		GetWorldTimerManager().ClearTimer(ShockTimer);
		return;
	}
	for (int32 Index = Occupants.Num() - 1; Index >= 0; --Index)
	{
		AActor* Actor = Occupants[Index].Actor.Get();
		ULDDamageReceiverComponent* Receiver = Actor
			? Actor->FindComponentByClass<ULDDamageReceiverComponent>() : nullptr;
		if (!Actor || (Receiver && !Receiver->IsAlive()))
		{
			// 已销毁/已死（尸体贴在栏上不继续损耗耐久）
			RestoreSlow(Occupants[Index]);
			Occupants.RemoveAt(Index);
			continue;
		}
		ApplySlow(Occupants[Index]); // 外部改过速度时按新基数重减速
		ApplyShockHit(Actor);
		if (IsBroken())
		{
			return; // HandleBroken 已处理停表/注销
		}
	}
	if (Occupants.IsEmpty())
	{
		GetWorldTimerManager().ClearTimer(ShockTimer);
	}
}

bool ALDElectricFence::ApplyShockHit(AActor* Target)
{
	if (!Target || !bPowered || IsBroken() || DamagePerShock <= 0.f)
	{
		return false;
	}
	FLDDamageInfo Info;
	Info.BaseDamage = DamagePerShock;
	// 电击类型（枚举尾部追加）：受击侧按 Resistances[Electric]
	// 查抗性（无条目倍率 1.0），数值与此前暂用 Environment 时一致
	Info.DamageType = ELDDamageType::Electric;
	Info.HitZone = ELDHitZone::Body; // 电击全身，不吃爆头倍率
	Info.StaggerPower = StaggerPowerPerShock;
	Info.HitLocation = Target->GetActorLocation();
	FVector Away = Target->GetActorLocation() - GetActorLocation();
	Away.Z = 0.f;
	Info.HitDirection = Away.IsNearlyZero()
		? GetActorForwardVector() : Away.GetSafeNormal();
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
			? DamagePerShock : 0.f;
	}
	if (Dealt <= 0.f)
	{
		return false; // 目标已死/免疫：不损耗耐久
	}
	const float Loss = FMath::Min(DurabilityLossPerShock, Health);
	Health = FMath::Max(0.f, Health - Loss);
	OnDurabilityChanged.Broadcast(this, Health, Loss);
	if (IsBroken())
	{
		HandleBroken(/*bBroadcast=*/true);
	}
	return true;
}

void ALDElectricFence::ApplySlow(FFenceOccupantState& State)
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

void ALDElectricFence::RestoreSlow(FFenceOccupantState& State)
{
	if (!State.bSlowed)
	{
		return;
	}
	State.bSlowed = false; // 占用者登记保留（断电恢复后可再减速）
	ACharacter* Character = Cast<ACharacter>(State.Actor.Get());
	UCharacterMovementComponent* Move = Character
		? Character->GetCharacterMovement() : nullptr;
	if (!Move)
	{
		return;
	}
	// 只在当前速度仍是本围栏设下的减速值时恢复；外部已改速
	// 则以外部为准，不覆盖（见类注释多段围栏重叠局限）
	if (FMath::IsNearlyEqual(Move->MaxWalkSpeed, State.AppliedSpeed, 1.f))
	{
		Move->MaxWalkSpeed = State.BaseSpeed;
	}
}

void ALDElectricFence::HandleBroken(bool bBroadcast)
{
	GetWorldTimerManager().ClearTimer(ShockTimer);
	for (FFenceOccupantState& State : Occupants)
	{
		RestoreSlow(State);
	}
	// 注销电力释放 30W 给其他设备（发电机重新分配，可能恢复
	// 此前被超载断电的低优先级设备）；注销触发的断电回调会把
	// bPowered 落账为 false 并刷视觉。占用者登记保留，修理+
	// 来电后立即电击已贴栏者。
	if (ALDGenerator* Generator = LinkedGenerator.Get())
	{
		LinkedGenerator.Reset();
		Generator->UnregisterConsumer(this);
	}
	bPowered = false;
	RefreshVisual();
	if (bBroadcast)
	{
		// 损坏是关键状态变化，标脏合并自动存（逐跳损耗不标脏）
		ULDSaveSubsystem::MarkDirty(this);
		OnFenceBroken.Broadcast(this);
	}
}

void ALDElectricFence::LinkRetryCheck()
{
	if (LinkedGenerator.IsValid() || IsBroken() || bEndingPlay)
	{
		GetWorldTimerManager().ClearTimer(LinkRetryTimer);
		return;
	}
	TryLinkToNearestGenerator();
	RefreshLinkRetryTimer();
}

void ALDElectricFence::RefreshLinkRetryTimer()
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
				&ALDElectricFence::LinkRetryCheck,
				LinkRetryIntervalSeconds, /*bLoop=*/true);
		}
	}
	else
	{
		World->GetTimerManager().ClearTimer(LinkRetryTimer);
	}
}

void ALDElectricFence::EnsureVisuals()
{
	// 底座：继承 Mesh 未指定网格时套混凝土条（约 300x40x15cm，
	// 铺满一格建造位）；蓝图已指定正式网格不覆盖
	if (Mesh && !Mesh->GetStaticMesh())
	{
		if (UStaticMesh* Cube = LoadObject<UStaticMesh>(
			nullptr, TEXT("/Engine/BasicShapes/Cube.Cube")))
		{
			Mesh->SetStaticMesh(Cube);
			Mesh->SetRelativeScale3D(FVector(3.0f, 0.4f, 0.15f));
			Mesh->SetRelativeLocation(FVector(0.f, 0.f, 7.5f));
			ApplyPlaceholderTint(BaseTintMaterial, Mesh, BaseColor());
		}
	}
	// 立柱/横线/指示灯：引擎基础形拼装。蓝图已给组件指定网格
	// 时不覆盖（只补缺失的）；加载失败静默（数值照常运转）。
	UStaticMesh* Cube = LoadObject<UStaticMesh>(
		nullptr, TEXT("/Engine/BasicShapes/Cube.Cube"));
	UStaticMesh* Cylinder = LoadObject<UStaticMesh>(
		nullptr, TEXT("/Engine/BasicShapes/Cylinder.Cylinder"));
	UStaticMesh* Sphere = LoadObject<UStaticMesh>(
		nullptr, TEXT("/Engine/BasicShapes/Sphere.Sphere"));
	auto SetupPost = [this, Cube](UStaticMeshComponent* Post, float X,
		UMaterialInstanceDynamic*& TintMaterial)
	{
		if (Post && !Post->GetStaticMesh() && Cube)
		{
			Post->SetStaticMesh(Cube);
			// 立柱约 12x12x180cm，立在段两端内侧
			Post->SetRelativeScale3D(FVector(0.12f, 0.12f, 1.8f));
			Post->SetRelativeLocation(FVector(X, 0.f, 90.f));
			ApplyPlaceholderTint(TintMaterial, Post, PostColor());
		}
	};
	SetupPost(PostMeshA, -140.f, PostTintMaterialA);
	SetupPost(PostMeshB, 140.f, PostTintMaterialB);
	auto SetupWire = [this, Cylinder](UStaticMeshComponent* Wire, float Z)
	{
		if (Wire && !Wire->GetStaticMesh() && Cylinder)
		{
			Wire->SetStaticMesh(Cylinder);
			// 横线长约 280cm（柱间）、径约 3cm，圆柱轴转到 X；
			// 颜色由 RefreshVisual 按通电状态刷
			Wire->SetRelativeScale3D(FVector(0.03f, 0.03f, 2.8f));
			Wire->SetRelativeLocation(FVector(0.f, 0.f, Z));
			Wire->SetRelativeRotation(FRotator(90.f, 0.f, 0.f));
		}
	};
	SetupWire(WireMeshA, 60.f);
	SetupWire(WireMeshB, 110.f);
	SetupWire(WireMeshC, 160.f);
	if (LampMesh && !LampMesh->GetStaticMesh() && Sphere)
	{
		LampMesh->SetStaticMesh(Sphere);
		// 指示灯：右立柱顶小球，径约 10cm（颜色见 RefreshVisual）
		LampMesh->SetRelativeScale3D(FVector(0.1f));
		LampMesh->SetRelativeLocation(FVector(140.f, 10.f, 188.f));
	}
}

void ALDElectricFence::RefreshVisual()
{
	// 横线/指示灯是状态信号：通电暗黄+绿灯、断电锈色+暗红灯。
	// 只在通电状态翻转/读档恢复时调用，不每拍改材质（手机口径）
	const FLinearColor WireColor = bPowered ? WirePoweredColor() : WireOffColor();
	ApplyPlaceholderTint(WireTintMaterialA, WireMeshA, WireColor);
	ApplyPlaceholderTint(WireTintMaterialB, WireMeshB, WireColor);
	ApplyPlaceholderTint(WireTintMaterialC, WireMeshC, WireColor);
	ApplyPlaceholderTint(LampTintMaterial, LampMesh,
		bPowered ? LampOnColor() : LampOffColor());
}

void ALDElectricFence::ApplyPlaceholderTint(UMaterialInstanceDynamic*& Mid,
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
		// （与 LDRainCollector 占位色调同口径）
		Mid->SetVectorParameterValue(TEXT("Color"), Color);
		Mid->SetVectorParameterValue(TEXT("BaseColor"), Color);
		Mid->SetVectorParameterValue(TEXT("Tint"), Color);
	}
}

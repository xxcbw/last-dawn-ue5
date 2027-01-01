#include "World/LDSnareTrap.h"
#include "Combat/LDCombatTypes.h"
#include "Combat/LDDamageReceiverComponent.h"
#include "Components/BoxComponent.h"
#include "Components/InstancedStaticMeshComponent.h"
#include "Components/SphereComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/StaticMesh.h"
#include "Engine/World.h"
#include "GameFramework/Character.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "Kismet/GameplayStatics.h"
#include "LDInfectedCharacter.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "Systems/LDInventoryComponent.h" // 放饵预判：只读背包格定位将被扣的诱饵格
#include "Systems/LDSaveSubsystem.h"
#include "TimerManager.h"

DEFINE_LOG_CATEGORY_STATIC(LogLDSnareTrap, Log, All);

namespace
{
// 占位色（灰黄低饱和末世色，绝不白膜；与 LDSpikeTrap 同口径）
FLinearColor BaseColor() { return FLinearColor(FColor(92, 74, 54)); }      // 旧木底板
FLinearColor StakeColor() { return FLinearColor(FColor(104, 84, 60)); }    // 木桩
FLinearColor LoopArmedColor() { return FLinearColor(FColor(150, 124, 88)); }    // 武装绳圈：麻绳黄
FLinearColor LoopIdleColor() { return FLinearColor(FColor(110, 98, 80)); }      // 未武装：灰麻
FLinearColor LoopTriggeredColor() { return FLinearColor(FColor(96, 84, 70)); }  // 已触发：沾泥暗绳
FLinearColor BaitFiberColor() { return FLinearColor(FColor(128, 118, 74)); }     // 纤维饵团
FLinearColor BaitFoodColor() { return FLinearColor(FColor(140, 84, 62)); }       // 食料饵团
FLinearColor BaitMeatColor() { return FLinearColor(FColor(122, 62, 52)); }       // 生肉/生鱼饵团：暗红
FLinearColor BaitSpoiledColor() { return FLinearColor(FColor(96, 92, 58)); }    // 腐败饵团：灰绿发暗，一眼可辨
// 绳圈串珠数（实例化一次 DrawCall，状态变化时才重排）
constexpr int32 LoopBeadCount = 12;
// 构造标准耐久上限（与建议构件表 SnareTrap 行 MaxHealth 一致，
// 集成方加建造表行时对齐此值，见 Docs/SnareTrap.md）
constexpr float StandardMaxHealth = 60.f;
} // namespace

ALDSnareTrap::ALDSnareTrap()
{
	PrimaryActorTick.bCanEverTick = false; // 手机架构：武装后低频定时器检查，不开 Tick

	// 旧单资源放置路径造价兜底；正式造价在建造构件表
	// SnareTrap 行（建议木材+纤维+废铁，见 Docs）。耐久即
	// Health，绳套比尖刺陷阱（120）脆。
	CostResource = TEXT("Fiber");
	CostAmount = 4;
	MaxHealth = StandardMaxHealth;
	Health = MaxHealth;

	// 诱饵默认选项：物品表真实 Id（无浆果 Id，不编造）。顺序
	// 即集成方扣物优先序：既有纤维/食料在前不变，生肉/生鱼
	// 排后（腐败肉可用作诱饵且有捕获加成，见头文件类注释；
	// 优先扣腐败肉须集成方改序）
	BaitOptions = { FLDItemAmount(TEXT("Fiber"), 2),
		FLDItemAmount(TEXT("Food"), 1),
		FLDItemAmount(TEXT("RawMeat"), 1),
		FLDItemAmount(TEXT("RawFish"), 1) };

	// 底板走继承 Mesh：无碰撞不挡路（陷阱不阻挡，同尖刺），
	// 不投阴影（默认均衡档阴影预算留给建筑/角色）
	if (Mesh)
	{
		Mesh->SetCollisionEnabled(ECollisionEnabled::NoCollision);
		Mesh->SetCastShadow(false);
	}

	LoopMesh = CreateDefaultSubobject<UInstancedStaticMeshComponent>(TEXT("LoopMesh"));
	LoopMesh->SetupAttachment(RootComponent);
	LoopMesh->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	LoopMesh->SetCastShadow(false);
	LoopMesh->SetMobility(EComponentMobility::Movable); // 状态重排实例需 Movable

	for (int32 Index = 0; Index < 2; ++Index)
	{
		UStaticMeshComponent* Stake = CreateDefaultSubobject<UStaticMeshComponent>(
			*FString::Printf(TEXT("StakeMesh_%d"), Index));
		Stake->SetupAttachment(RootComponent);
		Stake->SetCollisionEnabled(ECollisionEnabled::NoCollision);
		Stake->SetCastShadow(false);
		StakeMeshes.Add(Stake);
	}

	BaitMesh = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("BaitMesh"));
	BaitMesh->SetupAttachment(RootComponent);
	BaitMesh->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	BaitMesh->SetCastShadow(false);
	BaitMesh->SetVisibility(false);

	PreyMesh = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("PreyMesh"));
	PreyMesh->SetupAttachment(RootComponent);
	PreyMesh->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	PreyMesh->SetCastShadow(false);
	PreyMesh->SetVisibility(false);

	TriggerSphere = CreateDefaultSubobject<USphereComponent>(TEXT("TriggerSphere"));
	TriggerSphere->SetupAttachment(RootComponent);
	TriggerSphere->InitSphereRadius(CaptureRadius);
	TriggerSphere->SetRelativeLocation(FVector(0.f, 0.f, 40.f));
	TriggerSphere->SetCollisionEnabled(ECollisionEnabled::QueryOnly);
	TriggerSphere->SetCollisionObjectType(ECC_WorldStatic);
	TriggerSphere->SetCollisionResponseToAllChannels(ECR_Ignore);
	TriggerSphere->SetCollisionResponseToChannel(ECC_Pawn, ECR_Overlap);
	TriggerSphere->SetGenerateOverlapEvents(true);
	TriggerSphere->SetCastShadow(false);

	HitBox = CreateDefaultSubobject<UBoxComponent>(TEXT("HitBox"));
	HitBox->SetupAttachment(RootComponent);
	HitBox->InitBoxExtent(FVector(70.f, 70.f, 45.f));
	HitBox->SetRelativeLocation(FVector(0.f, 0.f, 45.f));
	HitBox->SetCollisionEnabled(ECollisionEnabled::QueryOnly);
	HitBox->SetCollisionObjectType(ECC_WorldStatic);
	HitBox->SetCollisionResponseToAllChannels(ECR_Ignore);
	// Visibility Block 让主角 Interact 射线能命中放饵/收获/修理
	// （盒小，射击遮挡面小；同尖刺触发盒口径）
	HitBox->SetCollisionResponseToChannel(ECC_Visibility, ECR_Block);
	HitBox->SetGenerateOverlapEvents(false);
	HitBox->SetCastShadow(false);
}

void ALDSnareTrap::BeginPlay()
{
	Super::BeginPlay();
	if (TrapId.IsNone())
	{
		const FVector Loc = GetActorLocation();
		TrapId = FName(*FString::Printf(TEXT("SnareTrap_Built_%d_%d"),
			FMath::RoundToInt(Loc.X / 10.f), FMath::RoundToInt(Loc.Y / 10.f)));
	}
	// 捕获半径可能被蓝图改过，触发球跟随配置值
	if (TriggerSphere)
	{
		TriggerSphere->SetSphereRadius(FMath::Max(CaptureRadius, 50.f));
	}
	EnsureVisuals();
	if (bInitiallyArmed && State == ELDSnareTrapState::Unarmed && !IsExhausted()
		&& !BaitOptions.IsEmpty())
	{
		// 关卡预置武装：直接置状态不扣物品、不广播（摆景口径，
		// 同畜牧围栏 Initial* 预置）
		BaitItemId = BaitOptions[0].ItemId;
		State = ELDSnareTrapState::Armed;
	}
	RefreshVisual();
	RefreshCheckTimer();
}

void ALDSnareTrap::EndPlay(const EEndPlayReason::Type EndPlayReason)
{
	GetWorldTimerManager().ClearTimer(CheckTimer);
	GetWorldTimerManager().ClearTimer(BindTimer);
	// 销毁/流式卸载前恢复束缚减速，不留残余慢速
	RestoreBindSlow();
	Super::EndPlay(EndPlayReason);
}

bool ALDSnareTrap::Interact(AActor* Interactor)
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
	if (State == ELDSnareTrapState::HasPrey)
	{
		if (!OnPreyHarvested.IsBound())
		{
			return false; // 无人接产出不收获，产出保留（同围栏口径）
		}
		FLDSnareHarvestResult Dummy;
		return TryHarvest(Who, Dummy);
	}
	if (IsExhausted())
	{
		if (!OnRepairRequested.IsBound())
		{
			return false; // 无监听不做免费修理（本类不碰背包）
		}
		OnRepairRequested.Broadcast(this, Who);
		return true;
	}
	if (CanPlaceBait())
	{
		if (!OnBaitRequested.IsBound())
		{
			return false; // 无监听不做免费武装（本类不碰背包）
		}
		// 广播前预判将被扣的诱饵档（扣物后那格已没了、无从
		// 查档）；集成方改调 TryPlaceBaitWithBand 时以其为准
		PredictPendingBait(Who);
		OnBaitRequested.Broadcast(this, Who);
		return true;
	}
	return false; // 武装中：无动作，状态看提示文案
}

FText ALDSnareTrap::GetInteractPrompt() const
{
	const int32 Durability = FMath::CeilToInt(FMath::Max(Health, 0.f));
	const int32 MaxDurability = FMath::FloorToInt(FMath::Max(MaxHealth, 1.f));
	if (State == ELDSnareTrapState::HasPrey)
	{
		return FText::Format(
			FText::FromString(TEXT("收获猎物（{0}）")),
			SpeciesDisplayName(CapturedSpecies));
	}
	if (IsExhausted())
	{
		return FText::Format(
			FText::FromString(TEXT("修理捕兽陷阱（已耗尽，耐久 0/{0}）")),
			FText::AsNumber(MaxDurability));
	}
	if (State == ELDSnareTrapState::Armed)
	{
		// 腐败/不新鲜诱饵在提示里明说加成，玩家才知道烂肉
		// 拿来当诱饵是赚的（数值与 GetBaitCaptureBonus 同源）
		if (GetBaitCaptureBonus() > 0.f)
		{
			return FText::Format(
				FText::FromString(TEXT("捕兽陷阱已武装（{0}诱饵，捕获率 +{1}%，耐久 {2}/{3}）")),
				ULDFoodSpoilageComponent::GetBandDisplayName(BaitFreshnessBand),
				FText::AsNumber(FMath::RoundToInt(GetBaitCaptureBonus() * 100.f)),
				FText::AsNumber(Durability), FText::AsNumber(MaxDurability));
		}
		return FText::Format(
			FText::FromString(TEXT("捕兽陷阱已武装（耐久 {0}/{1}）")),
			FText::AsNumber(Durability), FText::AsNumber(MaxDurability));
	}
	// 未武装/已触发：提示放饵造价（首选诱饵，另一选项集成方
	// 可在背包选择 UI 里给，见 Docs）
	if (!BaitOptions.IsEmpty())
	{
		const FLDItemAmount& Bait = BaitOptions[0];
		const FText BaitName = Bait.ItemId == TEXT("Fiber")
			? FText::FromString(TEXT("纤维"))
			: (Bait.ItemId == TEXT("Food")
				? FText::FromString(TEXT("食料"))
				: FText::FromName(Bait.ItemId));
		return FText::Format(
			FText::FromString(TEXT("放诱饵武装捕兽陷阱（{0} x{1}，也可用食料/生肉/生鱼，腐败肉更招兽）")),
			BaitName, FText::AsNumber(Bait.Count));
	}
	return FText::FromString(TEXT("捕兽陷阱（未武装）"));
}

bool ALDSnareTrap::CanPlaceBait() const
{
	return (State == ELDSnareTrapState::Unarmed
		|| State == ELDSnareTrapState::Triggered)
		&& !IsExhausted() && !BaitOptions.IsEmpty();
}

void ALDSnareTrap::PredictPendingBait(AActor* Interactor)
{
	PendingBaitItemId = NAME_None;
	PendingBaitBand = ELDFoodFreshnessBand::NotPerishable;
	if (!Interactor)
	{
		return;
	}
	const ULDInventoryComponent* Inventory =
		Interactor->FindComponentByClass<ULDInventoryComponent>();
	const ULDFoodSpoilageComponent* Spoilage =
		Interactor->FindComponentByClass<ULDFoodSpoilageComponent>();
	if (!Inventory || !Spoilage)
	{
		return; // 无背包/无腐败组件：不预判，旧口径无加成
	}
	// 镜像集成方现有扣物路径（建造组件 HandleSnareBaitRequested）：
	// 按 BaitOptions 序取第一个数量够的选项 RemoveItem；
	// RemoveItem 从后往前、先扣无耐久堆叠，故将被扣的第一件
	// 在最后一个无耐久同 Id 格。只读预判，不扣任何东西；
	// 集成方改扣物顺序/改调 TryPlaceBaitWithBand 后本预判
	// 对不上号即弃用（TryPlaceBait 内对号），不假给加成。
	const TArray<FLDItemStack> Slots = Inventory->GetSlots();
	for (const FLDItemAmount& Option : BaitOptions)
	{
		if (Option.Count <= 0
			|| Inventory->CountItem(Option.ItemId) < Option.Count)
		{
			continue;
		}
		for (int32 i = Slots.Num() - 1; i >= 0; --i)
		{
			if (!Slots[i].IsEmpty() && Slots[i].ItemId == Option.ItemId
				&& !Slots[i].HasDurability())
			{
				PendingBaitItemId = Option.ItemId;
				// 多件选项（如纤维 x2）跨格时以第一件所在格
				// 档为准；易腐选项默认均为 x1，单件精确
				PendingBaitBand = Spoilage->GetSlotBand(i);
				return;
			}
		}
		return; // 数量够却找不到无耐久格（脏数据）：不预判
	}
}

bool ALDSnareTrap::TryPlaceBait(FName InBaitItemId)
{
	// 旧口：档位取 Interact 预判（对号才采用），无预判无加成
	const ELDFoodFreshnessBand Band = (PendingBaitItemId == InBaitItemId)
		? PendingBaitBand : ELDFoodFreshnessBand::NotPerishable;
	return TryPlaceBaitWithBand(InBaitItemId, Band);
}

bool ALDSnareTrap::TryPlaceBaitWithBand(FName InBaitItemId,
	ELDFoodFreshnessBand InBaitBand)
{
	if (!CanPlaceBait())
	{
		return false;
	}
	bool bAccepted = false;
	for (const FLDItemAmount& Option : BaitOptions)
	{
		if (Option.ItemId == InBaitItemId && Option.Count > 0)
		{
			bAccepted = true;
			break;
		}
	}
	if (!bAccepted)
	{
		return false; // 诱饵不在选项表内：不武装（集成方退回误扣）
	}
	BaitItemId = InBaitItemId;
	// 非易腐诱饵（纤维）不认档：防误传档给纤维白加成；
	// 易腐判定走腐败组件静态分类表，同一套判据
	BaitFreshnessBand = ULDFoodSpoilageComponent::IsPerishable(InBaitItemId)
		? InBaitBand : ELDFoodFreshnessBand::NotPerishable;
	PendingBaitItemId = NAME_None;
	PendingBaitBand = ELDFoodFreshnessBand::NotPerishable;
	SetState(ELDSnareTrapState::Armed);
	RefreshCheckTimer();
	// 放饵是离散状态变化（诱饵已扣），标脏合并自动存
	ULDSaveSubsystem::MarkDirty(this);
	return true;
}

float ALDSnareTrap::GetBaitCaptureBonus() const
{
	if (State != ELDSnareTrapState::Armed)
	{
		return 0.f;
	}
	switch (BaitFreshnessBand)
	{
	case ELDFoodFreshnessBand::Spoiled:
		return FMath::Max(SpoiledBaitCaptureBonus, 0.f);
	case ELDFoodFreshnessBand::Stale:
		return FMath::Max(StaleBaitCaptureBonus, 0.f);
	default:
		return 0.f; // 新鲜/非易腐：原口径不变
	}
}

bool ALDSnareTrap::TryHarvest(AActor* Interactor, FLDSnareHarvestResult& OutResult)
{
	OutResult = FLDSnareHarvestResult();
	if (State != ELDSnareTrapState::HasPrey)
	{
		return false;
	}
	OutResult.Species = CapturedSpecies;
	OutResult.Loot = CapturedLoot;
	CapturedLoot.Reset();
	SetState(ELDSnareTrapState::Unarmed);
	// 收获是离散状态变化，标脏合并自动存（防进程被杀后猎物
	// 读回、产出白拿一份）
	ULDSaveSubsystem::MarkDirty(this);
	OnPreyHarvested.Broadcast(this, Interactor, OutResult);
	return true;
}

bool ALDSnareTrap::CanDemolish() const
{
	// 有猎物/未收获产出拒拆（口径见头文件 CanDemolish 注释）。
	// CapturedLoot 单独判一遍兜状态与产出不一致的坏数据：
	// 只要还有产出没收获就不许拆吞。已武装有诱饵可拆、诱饵
	// 不返还（消耗品口径，武装中无卸饵交互不锁死陷阱）。
	return State != ELDSnareTrapState::HasPrey && CapturedLoot.IsEmpty();
}

FText ALDSnareTrap::GetDemolishBlockReason() const
{
	if (CanDemolish())
	{
		return FText::GetEmpty();
	}
	return FText::FromString(TEXT("陷阱里还有猎物，先收获再拆除"));
}

float ALDSnareTrap::GetCaptureChance(ELDWildlifeSpecies InSpecies) const
{
	float Chance = 0.f;
	switch (InSpecies)
	{
	case ELDWildlifeSpecies::Chicken: Chance = ChickenCaptureChance; break;
	case ELDWildlifeSpecies::Rabbit:  Chance = RabbitCaptureChance; break;
	case ELDWildlifeSpecies::Goat:    Chance = GoatCaptureChance; break;
	case ELDWildlifeSpecies::Deer:    Chance = DeerCaptureChance; break;
	case ELDWildlifeSpecies::Boar:    Chance = BoarCaptureChance; break;
	}
	// 诱饵档加成并入判定与预判同一函数（CheckTrap 掷骰读的
	// 就是这里）；上限钳制防必中
	return FMath::Clamp(Chance + GetBaitCaptureBonus(), 0.f,
		FMath::Clamp(CaptureChanceCap, 0.f, 1.f));
}

float ALDSnareTrap::RepairTrap(float Amount)
{
	if (Amount <= 0.f)
	{
		return Health;
	}
	// 修理上限即抬升后的 MaxHealth；存量 Health 若已超上限
	// 先把上限抬到存量，修理不反扣（同尖刺 RepairTrap）
	if (FMath::IsFinite(Health) && Health > MaxHealth)
	{
		MaxHealth = Health;
	}
	Health = FMath::Clamp(Health + Amount, 0.f, FMath::Max(MaxHealth, 1.f));
	RefreshVisual();
	RefreshCheckTimer(); // 武装中耗尽暂停的检查，修回后自动续查
	ULDSaveSubsystem::MarkDirty(this);
	return Health;
}

void ALDSnareTrap::SyncDurability(float NewDurability, float DurabilityCeiling)
{
	// 上限只升不降、绝对值幂等（同尖刺 SyncDurability）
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
	RefreshVisual();
	RefreshCheckTimer(); // 同步到 0 停查、修回 >0 续查（诱饵保留）
}

void ALDSnareTrap::ResetTrapState()
{
	GetWorldTimerManager().ClearTimer(CheckTimer);
	GetWorldTimerManager().ClearTimer(BindTimer);
	RestoreBindSlow();
	NextAttemptAtByAnimal.Reset();
	BaitItemId = NAME_None;
	BaitFreshnessBand = ELDFoodFreshnessBand::NotPerishable;
	PendingBaitItemId = NAME_None;
	PendingBaitBand = ELDFoodFreshnessBand::NotPerishable;
	CapturedLoot.Reset();
	State = ELDSnareTrapState::Unarmed;
	MaxHealth = StandardMaxHealth; // 回构造标准上限，增益不随池复用残留
	Health = MaxHealth;
	RefreshVisual();
}

FLDSnareTrapSaveData ALDSnareTrap::ExportState() const
{
	FLDSnareTrapSaveData Data;
	Data.StructVersion = 2;
	Data.TrapId = TrapId;
	Data.State = State;
	Data.Durability = Health;
	Data.MaxDurability = FMath::IsFinite(MaxHealth) ? MaxHealth : 0.f;
	Data.BaitItemId = BaitItemId;
	Data.BaitFreshnessBand = BaitFreshnessBand;
	Data.CapturedSpecies = CapturedSpecies;
	Data.CapturedLoot = CapturedLoot;
	return Data;
}

void ALDSnareTrap::ImportState(const FLDSnareTrapSaveData& Data)
{
	// 先抬上限再恢复耐久（同尖刺 ImportState）；不广播事件
	SyncDurability(Data.Durability, Data.MaxDurability);
	// 状态钳制防坏档：枚举越界回未武装；武装无诱饵、 有猎物
	// 无产出都降级为已触发（可重新放饵，不卡死）
	ELDSnareTrapState NewState = Data.State;
	if (static_cast<uint8>(NewState) > static_cast<uint8>(ELDSnareTrapState::HasPrey))
	{
		NewState = ELDSnareTrapState::Unarmed;
	}
	BaitItemId = Data.BaitItemId;
	// 诱饵档钳制防坏档（旧数据默认 NotPerishable 无加成）
	BaitFreshnessBand = static_cast<uint8>(Data.BaitFreshnessBand)
		<= static_cast<uint8>(ELDFoodFreshnessBand::Spoiled)
		? Data.BaitFreshnessBand : ELDFoodFreshnessBand::NotPerishable;
	CapturedSpecies = Data.CapturedSpecies;
	if (static_cast<uint8>(CapturedSpecies)
		> static_cast<uint8>(ELDWildlifeSpecies::Boar))
	{
		CapturedSpecies = ELDWildlifeSpecies::Rabbit;
	}
	CapturedLoot.Reset();
	for (const FLDItemAmount& Item : Data.CapturedLoot)
	{
		if (!Item.ItemId.IsNone() && Item.Count > 0)
		{
			CapturedLoot.Add(Item);
		}
	}
	if (NewState == ELDSnareTrapState::Armed && BaitItemId.IsNone())
	{
		NewState = ELDSnareTrapState::Triggered;
	}
	if (NewState == ELDSnareTrapState::HasPrey && CapturedLoot.IsEmpty())
	{
		NewState = ELDSnareTrapState::Triggered;
	}
	if (NewState != ELDSnareTrapState::HasPrey)
	{
		CapturedLoot.Reset();
	}
	if (NewState != ELDSnareTrapState::Armed)
	{
		BaitItemId = NAME_None;
		BaitFreshnessBand = ELDFoodFreshnessBand::NotPerishable;
	}
	State = NewState;
	RefreshVisual();
	RefreshCheckTimer(); // 武装状态读档后从原状态继续低频检查
}

void ALDSnareTrap::CheckTrap()
{
	if (State != ELDSnareTrapState::Armed || IsExhausted() || !TriggerSphere)
	{
		return; // 状态已变/耗尽：不重排，定时器自然停
	}
	// 距离裁剪定下一拍间隔：80m 外降频（不暂停，见类注释）
	float NextInterval = FMath::Max(CheckIntervalSeconds, 1.f);
	if (APawn* Player = UGameplayStatics::GetPlayerPawn(this, 0))
	{
		if (FVector::Dist2D(Player->GetActorLocation(), GetActorLocation())
			> FarCullDistance)
		{
			NextInterval = FMath::Max(FarCheckIntervalSeconds, NextInterval);
		}
	}
	// 本拍判定：只查触发球重叠（0.2Hz 一次，不扫全图）。
	// 感染者优先于动物（营地防御口径：夜袭踩中先束缚，
	// 动物捕获让位于保命，见 Docs）
	TArray<AActor*> Overlapping;
	TriggerSphere->GetOverlappingActors(Overlapping);
	const float Now = GetWorld() ? GetWorld()->GetTimeSeconds() : 0.f;
	// 顺手剔除冷却账本失效项，表不无限涨
	for (auto It = NextAttemptAtByAnimal.CreateIterator(); It; ++It)
	{
		if (!It.Key().IsValid())
		{
			It.RemoveCurrent();
		}
	}
	AActor* InfectedInRadius = nullptr;
	ALDWildlifeAnimal* AnimalInRadius = nullptr;
	for (AActor* Actor : Overlapping)
	{
		if (!Actor || Actor == this)
		{
			continue;
		}
		if (FVector::Dist2D(Actor->GetActorLocation(), GetActorLocation())
			> CaptureRadius)
		{
			continue; // 球重叠含胶囊边缘，中心距再卡一次口径
		}
		if (!InfectedInRadius && Cast<ALDInfectedCharacter>(Actor))
		{
			ULDDamageReceiverComponent* Receiver =
				Actor->FindComponentByClass<ULDDamageReceiverComponent>();
			if (!Receiver || Receiver->IsAlive())
			{
				InfectedInRadius = Actor;
			}
			continue;
		}
		if (!AnimalInRadius)
		{
			if (ALDWildlifeAnimal* Animal = Cast<ALDWildlifeAnimal>(Actor))
			{
				if (Animal->IsAlive() && !Animal->IsActorHiddenInGame())
				{
					const float* NextAt = NextAttemptAtByAnimal.Find(
						TWeakObjectPtr<AActor>(Animal));
					if (!NextAt || Now >= *NextAt)
					{
						AnimalInRadius = Animal;
					}
				}
			}
		}
	}
	if (InfectedInRadius)
	{
		BindInfected(InfectedInRadius);
		return; // 已触发，FinishTrigger 已停表
	}
	if (AnimalInRadius)
	{
		// 先记冷却再掷骰：失败逃跑后折返也不立刻重掷
		NextAttemptAtByAnimal.Add(TWeakObjectPtr<AActor>(AnimalInRadius),
			Now + FMath::Max(RetryCooldownSeconds, 0.f));
		if (FMath::FRand() < GetCaptureChance(AnimalInRadius->GetSpecies()))
		{
			CaptureAnimal(AnimalInRadius);
		}
		else
		{
			AnimalEscaped(AnimalInRadius);
		}
		return; // 已触发，FinishTrigger 已停表
	}
	// 未触发：按距离裁剪间隔重排下一拍
	if (UWorld* World = GetWorld())
	{
		World->GetTimerManager().SetTimer(CheckTimer, this,
			&ALDSnareTrap::CheckTrap, NextInterval, /*bLoop=*/false);
	}
}

void ALDSnareTrap::RefreshCheckTimer()
{
	UWorld* World = GetWorld();
	if (!World)
	{
		return;
	}
	if (State == ELDSnareTrapState::Armed && !IsExhausted())
	{
		if (!World->GetTimerManager().IsTimerActive(CheckTimer))
		{
			World->GetTimerManager().SetTimer(CheckTimer, this,
				&ALDSnareTrap::CheckTrap,
				FMath::Max(CheckIntervalSeconds, 1.f), /*bLoop=*/false);
		}
	}
	else
	{
		World->GetTimerManager().ClearTimer(CheckTimer);
	}
}

void ALDSnareTrap::CaptureAnimal(ALDWildlifeAnimal* Animal)
{
	if (!Animal)
	{
		return;
	}
	CapturedSpecies = Animal->GetSpecies();
	CapturedLoot = RollCaptureLoot(Animal);
	FinishTrigger(ELDSnareTrapState::HasPrey, DurabilityLossPerAnimalTrigger);
	// 先捕获广播（监听方可回收本体进池）再触发广播，最后
	// 移出野生本体（口径同抓捕组件，见委托注释）
	OnPreyCaptured.Broadcast(this, CapturedSpecies, CapturedLoot);
	OnTrapTriggered.Broadcast(this, Animal, ELDSnareTriggerResult::PreyCaptured);
	if (IsValid(Animal) && !Animal->IsActorBeingDestroyed()
		&& !Animal->IsActorHiddenInGame())
	{
		Animal->DeactivateForPool();
		Animal->Destroy();
	}
	UE_LOG(LogLDSnareTrap, Log, TEXT("捕兽陷阱 %s 捕获 %s，产出 %d 件待收获。"),
		*TrapId.ToString(), *SpeciesDisplayName(CapturedSpecies).ToString(),
		CapturedLoot.Num());
}

void ALDSnareTrap::AnimalEscaped(ALDWildlifeAnimal* Animal)
{
	if (!Animal)
	{
		return;
	}
	FinishTrigger(ELDSnareTrapState::Triggered, DurabilityLossPerAnimalTrigger);
	Animal->Scare(this, GetActorLocation());
	OnTrapTriggered.Broadcast(this, Animal, ELDSnareTriggerResult::PreyEscaped);
}

void ALDSnareTrap::BindInfected(AActor* Infected)
{
	if (!Infected)
	{
		return;
	}
	// 小额伤害（口径同尖刺扎伤：Melee/Limb/Instigator=陷阱，
	// 击杀不计玩家参与任务击杀）
	if (InfectedBindDamage > 0.f)
	{
		FLDDamageInfo Info;
		Info.BaseDamage = InfectedBindDamage;
		Info.DamageType = ELDDamageType::Melee;
		Info.HitZone = ELDHitZone::Limb;
		Info.StaggerPower = InfectedBindStaggerPower;
		Info.HitLocation = Infected->GetActorLocation();
		Info.HitDirection = FVector::UpVector;
		Info.Instigator = this;
		if (ULDDamageReceiverComponent* Receiver =
			Infected->FindComponentByClass<ULDDamageReceiverComponent>())
		{
			Receiver->ApplyDamageInfo(Info);
		}
		else
		{
			ULDDamageReceiverComponent::ApplyDamageWithoutReceiver(Infected, Info);
		}
	}
	ApplyBindSlow(Infected);
	if (UWorld* World = GetWorld())
	{
		World->GetTimerManager().SetTimer(BindTimer, this,
			&ALDSnareTrap::HandleBindExpired,
			FMath::Max(InfectedBindSeconds, 0.1f), /*bLoop=*/false);
	}
	FinishTrigger(ELDSnareTrapState::Triggered,
		DurabilityLossPerInfectedTrigger);
	OnTrapTriggered.Broadcast(this, Infected,
		ELDSnareTriggerResult::InfectedBound);
}

void ALDSnareTrap::FinishTrigger(ELDSnareTrapState NewState, float DurabilityLoss)
{
	BaitItemId = NAME_None; // 触发即消耗诱饵，重新武装须再放饵
	BaitFreshnessBand = ELDFoodFreshnessBand::NotPerishable;
	GetWorldTimerManager().ClearTimer(CheckTimer);
	SetState(NewState);
	const float Loss = FMath::Min(FMath::Max(DurabilityLoss, 0.f),
		FMath::Max(Health, 0.f));
	if (Loss > 0.f)
	{
		Health = FMath::Max(0.f, Health - Loss);
		OnDurabilityChanged.Broadcast(this, Health, Loss);
	}
	RefreshVisual(); // 耐久耗尽时绳圈再压暗一档（见 RefreshVisual）
	if (IsExhausted())
	{
		OnTrapExhausted.Broadcast(this);
	}
	// 触发是离散状态变化，标脏合并自动存
	ULDSaveSubsystem::MarkDirty(this);
}

TArray<FLDItemAmount> ALDSnareTrap::RollCaptureLoot(
	const ALDWildlifeAnimal* Animal) const
{
	// 算法与 ALDWildlifeAnimal::RollLoot 完全一致（狩猎产出口径），
	// 只是数据源是被捕获个体的档案（蓝图自定义档案也生效）
	TArray<FLDItemAmount> Result;
	if (!Animal)
	{
		return Result;
	}
	for (const FLDLootEntry& Entry : Animal->Profile.LootEntries)
	{
		if (Entry.ResourceName.IsNone() || Entry.MaxAmount <= 0)
		{
			continue;
		}
		if (FMath::FRand() > FMath::Clamp(Entry.Chance, 0.f, 1.f))
		{
			continue;
		}
		const int32 Amount = FMath::RandRange(
			FMath::Max(Entry.MinAmount, 0), Entry.MaxAmount);
		if (Amount <= 0)
		{
			continue;
		}
		bool bMerged = false;
		for (FLDItemAmount& Existing : Result)
		{
			if (Existing.ItemId == Entry.ResourceName)
			{
				Existing.Count += Amount;
				bMerged = true;
				break;
			}
		}
		if (!bMerged)
		{
			Result.Add(FLDItemAmount(Entry.ResourceName, Amount));
		}
	}
	return Result;
}

void ALDSnareTrap::ApplyBindSlow(AActor* Target)
{
	RestoreBindSlow(); // 理论上至多一只，先清旧账本防残留
	ACharacter* Character = Cast<ACharacter>(Target);
	UCharacterMovementComponent* Move = Character
		? Character->GetCharacterMovement() : nullptr;
	if (!Move)
	{
		return;
	}
	BoundInfected = Target;
	BindBaseSpeed = Move->MaxWalkSpeed;
	BindAppliedSpeed = BindBaseSpeed
		* FMath::Clamp(InfectedBindSlowMultiplier, 0.05f, 1.f);
	bBindSlowed = true;
	Move->MaxWalkSpeed = BindAppliedSpeed;
}

void ALDSnareTrap::RestoreBindSlow()
{
	if (!bBindSlowed)
	{
		return;
	}
	bBindSlowed = false;
	ACharacter* Character = Cast<ACharacter>(BoundInfected.Get());
	BoundInfected.Reset();
	UCharacterMovementComponent* Move = Character
		? Character->GetCharacterMovement() : nullptr;
	if (!Move)
	{
		return;
	}
	// 只在当前速度仍是本陷阱设下的减速值时恢复；外部已改速
	// 则以外部为准，不覆盖（同尖刺减速账本口径）
	if (FMath::IsNearlyEqual(Move->MaxWalkSpeed, BindAppliedSpeed, 1.f))
	{
		Move->MaxWalkSpeed = BindBaseSpeed;
	}
}

void ALDSnareTrap::HandleBindExpired()
{
	RestoreBindSlow();
}

void ALDSnareTrap::SetState(ELDSnareTrapState NewState)
{
	State = NewState;
	RefreshVisual();
	OnStateChanged.Broadcast(this, State);
}

void ALDSnareTrap::EnsureVisuals()
{
	// 底板：继承 Mesh 未指定网格时套旧木板（约 220x220x8cm）；
	// 蓝图已指定正式网格不覆盖
	if (Mesh && !Mesh->GetStaticMesh())
	{
		if (UStaticMesh* Cube = LoadObject<UStaticMesh>(
			nullptr, TEXT("/Engine/BasicShapes/Cube.Cube")))
		{
			Mesh->SetStaticMesh(Cube);
			Mesh->SetRelativeScale3D(FVector(2.2f, 2.2f, 0.08f));
			Mesh->SetRelativeLocation(FVector(0.f, 0.f, 4.f));
			ApplyPlaceholderTint(BaseTintMaterial, Mesh, BaseColor());
		}
	}
	// 木桩：双桩斜插（Cube 缩放染色）；蓝图已指定不覆盖
	StakeTintMaterials.SetNum(StakeMeshes.Num());
	for (int32 Index = 0; Index < StakeMeshes.Num(); ++Index)
	{
		UStaticMeshComponent* Stake = StakeMeshes[Index];
		if (Stake && !Stake->GetStaticMesh())
		{
			if (UStaticMesh* Cube = LoadObject<UStaticMesh>(
				nullptr, TEXT("/Engine/BasicShapes/Cube.Cube")))
			{
				const float Side = Index == 0 ? -1.f : 1.f;
				Stake->SetStaticMesh(Cube);
				Stake->SetRelativeScale3D(FVector(0.12f, 0.12f, 0.7f));
				Stake->SetRelativeLocation(FVector(Side * 70.f, 0.f, 28.f));
				Stake->SetRelativeRotation(FRotator(0.f, 0.f, Side * 18.f));
				ApplyPlaceholderTint(StakeTintMaterials[Index], Stake, StakeColor());
			}
		}
	}
	// 绳圈：实例化小珠串圈（引擎 Sphere）；蓝图已给 LoopMesh
	// 指定网格时不覆盖实例、也不染色，状态靠诱饵/猎物显隐区分
	if (LoopMesh && !LoopMesh->GetStaticMesh())
	{
		if (UStaticMesh* Sphere = LoadObject<UStaticMesh>(
			nullptr, TEXT("/Engine/BasicShapes/Sphere.Sphere")))
		{
			LoopMesh->SetStaticMesh(Sphere);
			bLoopPlaceholder = true;
		}
	}
	// 诱饵团：扁球；蓝图已指定不覆盖
	if (BaitMesh && !BaitMesh->GetStaticMesh())
	{
		if (UStaticMesh* Sphere = LoadObject<UStaticMesh>(
			nullptr, TEXT("/Engine/BasicShapes/Sphere.Sphere")))
		{
			BaitMesh->SetStaticMesh(Sphere);
			BaitMesh->SetRelativeScale3D(FVector(0.35f, 0.35f, 0.22f));
			BaitMesh->SetRelativeLocation(FVector(0.f, 0.f, 14.f));
			bBaitPlaceholder = true;
		}
	}
	// 猎物占位：Cube 按物种毛色/体型在 RefreshVisual 里缩放染色
	if (PreyMesh && !PreyMesh->GetStaticMesh())
	{
		if (UStaticMesh* Cube = LoadObject<UStaticMesh>(
			nullptr, TEXT("/Engine/BasicShapes/Cube.Cube")))
		{
			PreyMesh->SetStaticMesh(Cube);
			bPreyPlaceholder = true;
		}
	}
}

void ALDSnareTrap::RefreshVisual()
{
	// 绳圈姿态/颜色三态（+未武装）：武装大张、已触发收拢偏移、
	// 有猎物收紧、未武装平摊。只在状态/耐久变化时调用，
	// 重排 12 个实例无每帧开销。蓝图正式绳圈网格不重排不染色
	// （蓝图正式绳圈网格不重排不染色，靠诱饵/猎物显隐区分）
	if (LoopMesh && LoopMesh->GetStaticMesh() && bLoopPlaceholder)
	{
		float Radius = 60.f;
		FVector Center(0.f, 0.f, 6.f);
		FVector BeadScale(0.16f, 0.16f, 0.10f);
		FLinearColor LoopColor = LoopIdleColor();
		switch (State)
		{
		case ELDSnareTrapState::Armed:
			Radius = 75.f;
			Center = FVector(0.f, 0.f, 10.f);
			BeadScale = FVector(0.16f, 0.16f, 0.16f);
			LoopColor = LoopArmedColor();
			break;
		case ELDSnareTrapState::Triggered:
			Radius = 28.f;
			Center = FVector(35.f, 0.f, 8.f); // 收拢并被拖偏，一眼看出触发过
			BeadScale = FVector(0.16f, 0.16f, 0.08f);
			LoopColor = LoopTriggeredColor();
			break;
		case ELDSnareTrapState::HasPrey:
			Radius = 45.f;
			Center = FVector(0.f, 0.f, 12.f);
			BeadScale = FVector(0.16f, 0.16f, 0.14f);
			LoopColor = LoopArmedColor();
			break;
		case ELDSnareTrapState::Unarmed:
		default:
			break;
		}
		if (IsExhausted())
		{
			LoopColor = LoopTriggeredColor(); // 耗尽再压暗，提示要修理
		}
		LoopMesh->ClearInstances();
		for (int32 Index = 0; Index < LoopBeadCount; ++Index)
		{
			const float Angle = 2.f * PI * static_cast<float>(Index)
				/ static_cast<float>(LoopBeadCount);
			const FTransform Instance(FRotator::ZeroRotator,
				Center + FVector(FMath::Cos(Angle) * Radius,
					FMath::Sin(Angle) * Radius, 0.f),
				BeadScale);
			LoopMesh->AddInstance(Instance);
		}
		ApplyPlaceholderTint(LoopTintMaterial, LoopMesh, LoopColor);
	}
	// 诱饵团只在武装时可见，颜色按诱饵种类区分
	if (BaitMesh)
	{
		BaitMesh->SetVisibility(State == ELDSnareTrapState::Armed);
		if (State == ELDSnareTrapState::Armed && bBaitPlaceholder)
		{
			// 颜色按诱饵种类/档位区分：腐败饵灰绿发暗优先，
			// 生肉/生鱼暗红，食料/纤维原色
			const FLinearColor BaitColor =
				BaitFreshnessBand == ELDFoodFreshnessBand::Spoiled ? BaitSpoiledColor()
				: (BaitItemId == TEXT("RawMeat") || BaitItemId == TEXT("RawFish"))
					? BaitMeatColor()
					: (BaitItemId == TEXT("Food") ? BaitFoodColor() : BaitFiberColor());
			ApplyPlaceholderTint(BaitTintMaterial, BaitMesh, BaitColor);
		}
	}
	// 猎物占位只在有猎物时可见：物种毛色 + 体型（档案占位
	// 尺寸的 0.8 倍，略小于活体）+ 微侧倾的无力姿态
	if (PreyMesh)
	{
		PreyMesh->SetVisibility(State == ELDSnareTrapState::HasPrey);
		if (State == ELDSnareTrapState::HasPrey && bPreyPlaceholder)
		{
			const FLDWildlifeSpeciesProfile Profile =
				ALDWildlifeAnimal::DefaultProfileFor(CapturedSpecies);
			const FVector Size = Profile.PlaceholderSize * 0.8f;
			PreyMesh->SetRelativeScale3D(Size / 100.f);
			PreyMesh->SetRelativeLocation(FVector(0.f, 0.f, Size.Z * 0.42f));
			PreyMesh->SetRelativeRotation(FRotator(0.f, 25.f, 15.f));
			ApplyPlaceholderTint(PreyTintMaterial, PreyMesh,
				Profile.PlaceholderColor);
		}
	}
}

void ALDSnareTrap::ApplyPlaceholderTint(UMaterialInstanceDynamic*& Mid,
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

FText ALDSnareTrap::SpeciesDisplayName(ELDWildlifeSpecies InSpecies) const
{
	// 与 DefaultProfileFor 的 DisplayName 对齐（写死 switch 防
	// 提示文案每帧构造整份档案；新增物种时两处同步）
	switch (InSpecies)
	{
	case ELDWildlifeSpecies::Rabbit:  return FText::FromString(TEXT("野兔"));
	case ELDWildlifeSpecies::Chicken: return FText::FromString(TEXT("野鸡"));
	case ELDWildlifeSpecies::Deer:    return FText::FromString(TEXT("鹿"));
	case ELDWildlifeSpecies::Goat:    return FText::FromString(TEXT("山羊"));
	case ELDWildlifeSpecies::Boar:    return FText::FromString(TEXT("野猪"));
	}
	return FText::FromString(TEXT("猎物"));
}

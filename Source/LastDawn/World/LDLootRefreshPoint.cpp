#include "World/LDLootRefreshPoint.h"
#include "Components/BoxComponent.h"
#include "Components/SceneComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/StaticMesh.h"
#include "Engine/World.h"
#include "GameFramework/Pawn.h"
#include "Kismet/GameplayStatics.h"
#include "LDDayNightCycle.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "Systems/LDInventoryComponent.h"
#include "Systems/LDSaveSubsystem.h"

DEFINE_LOG_CATEGORY_STATIC(LogLDLootRefreshPoint, Log, All);

namespace
{
// 全图搜刮点注册表（弱引用：点被销毁/GC 后自动失效，
// AdvanceAllToDay 顺手剔除，不发悬空指针）。BeginPlay
// 注册、EndPlay 注销；只为黎明批量推进服务，不做查询口。
TArray<TWeakObjectPtr<ALDLootRefreshPoint>> RegisteredPoints;

// 占位拼装色（灰黄低饱和末世色，绝不白膜；FColor 为 sRGB，
// 构造 FLinearColor 时转线性，与搜刮点/遗物包占位色同口径）。
FLinearColor RustColor() { return FLinearColor(FColor(122, 84, 58)); }       // 锈铁
FLinearColor DarkMetalColor() { return FLinearColor(FColor(74, 70, 66)); }  // 暗金属
FLinearColor WoodColor() { return FLinearColor(FColor(112, 88, 60)); }      // 旧木
FLinearColor CanvasColor() { return FLinearColor(FColor(128, 116, 88)); }   // 帆布/纸箱
FLinearColor OliveColor() { return FLinearColor(FColor(96, 102, 72)); }     // 军绿
FLinearColor CabinetColor() { return FLinearColor(FColor(148, 146, 138)); } // 药柜灰白漆（做旧）
FLinearColor CrossColor() { return FLinearColor(FColor(140, 52, 44)); }     // 暗红十字标
FLinearColor GoodsColor() { return FLinearColor(FColor(140, 118, 82)); }    // 货架物资块（做旧包装）

FLDLootRefreshEntry Row(const TCHAR* ItemId, float Chance01,
	int32 MinCount, int32 MaxCount)
{
	FLDLootRefreshEntry Entry;
	Entry.ItemId = FName(ItemId);
	Entry.Chance01 = Chance01;
	Entry.MinCount = MinCount;
	Entry.MaxCount = MaxCount;
	return Entry;
}
} // namespace

ALDLootRefreshPoint::ALDLootRefreshPoint()
{
	PrimaryActorTick.bCanEverTick = false; // 手机架构：无 Tick、无定时器，事件/惰性检查
	PrimaryActorTick.bStartWithTickEnabled = false;

	Root = CreateDefaultSubobject<USceneComponent>(TEXT("Root"));
	RootComponent = Root;

	// 拼装件池：6 件足够四种外形，BeginPlay 按类型定形，
	// 未用到的隐藏。无碰撞不投阴影，柜门/箱盖需 Movable。
	for (int32 i = 0; i < 6; ++i)
	{
		UStaticMeshComponent* Part = CreateDefaultSubobject<UStaticMeshComponent>(
			*FString::Printf(TEXT("Part%d"), i));
		Part->SetupAttachment(Root);
		Part->SetCollisionEnabled(ECollisionEnabled::NoCollision);
		Part->SetCastShadow(false); // 默认均衡档阴影预算留给建筑/角色
		Part->SetMobility(EComponentMobility::Movable);
		Parts.Add(Part);
	}
	PartTintMaterials.SetNum(Parts.Num());

	HitBox = CreateDefaultSubobject<UBoxComponent>(TEXT("HitBox"));
	HitBox->SetupAttachment(Root);
	// 默认盒按柜子量级，BeginPlay 按类型再调；只罩本体供
	// 射线命中与防穿模，不挡感染者/战斗射线（不是掩体）
	HitBox->InitBoxExtent(FVector(70.f, 70.f, 90.f));
	HitBox->SetRelativeLocation(FVector(0.f, 0.f, 90.f));
	HitBox->SetCollisionEnabled(ECollisionEnabled::QueryOnly);
	HitBox->SetCollisionObjectType(ECC_WorldStatic);
	HitBox->SetCollisionResponseToAllChannels(ECR_Ignore);
	HitBox->SetCollisionResponseToChannel(ECC_Visibility, ECR_Block);
	HitBox->SetCollisionResponseToChannel(ECC_Pawn, ECR_Block);
}

void ALDLootRefreshPoint::BeginPlay()
{
	Super::BeginPlay();
	if (LootPointId.IsNone())
	{
		// 手工摆放没填 Id：按落点坐标派生（10cm 粒度，同
		// 落点叠放两点会撞，见存档结构注释）
		const FVector Loc = GetActorLocation();
		LootPointId = FName(*FString::Printf(TEXT("LootRefresh_%d_%d"),
			FMath::RoundToInt(Loc.X / 10.f), FMath::RoundToInt(Loc.Y / 10.f)));
	}
	RegisteredPoints.AddUnique(TWeakObjectPtr<ALDLootRefreshPoint>(this));
	EnsureVisuals();
	// 开局满物资；读档后 ImportState 以存档状态覆盖，不会
	// 每读档刷一批（旧档跳过恢复时保持本批，见文档守卫）
	RollLoot();
	RefreshVisual();
	// 认领当前天数（GetRemainingCooldownDays/搜空起冷却
	// 兜底用）；无昼夜系统只警告一次、不猜天数
	ResolveCurrentDay();
}

void ALDLootRefreshPoint::EndPlay(const EEndPlayReason::Type EndPlayReason)
{
	RegisteredPoints.RemoveAll(
		[this](const TWeakObjectPtr<ALDLootRefreshPoint>& Weak)
		{
			return !Weak.IsValid() || Weak.Get() == this;
		});
	Super::EndPlay(EndPlayReason);
}

bool ALDLootRefreshPoint::TryLoot(ULDInventoryComponent* Inventory,
	TArray<FLDItemAmount>& OutTakenLoot)
{
	OutTakenLoot.Reset();
	if (!Inventory)
	{
		return false;
	}
	// 惰性到期检查：睡眠跳时/黎明钩子未接时，走到点前
	// 交互也能刷出新一批，不对着搜空点干等
	RefreshIfDue();
	if (!HasLoot())
	{
		return false; // 已搜空冷却中，状态看 GetInteractPrompt
	}
	// 逐项真入包、只扣实际入包数（满包不吞硬口径，见类
	// 注释）：AddItem 返回未能入包的剩余，装不下的部分
	// 原样留在点里。逆序遍历方便边扣边移除。
	int32 TakenPieces = 0;
	for (int32 Index = RemainingLoot.Num() - 1; Index >= 0; --Index)
	{
		FLDItemAmount& Stack = RemainingLoot[Index];
		const int32 NotTaken = Inventory->AddItem(Stack.ItemId, Stack.Count);
		const int32 Taken = Stack.Count - FMath::Clamp(NotTaken, 0, Stack.Count);
		if (Taken <= 0)
		{
			continue; // 满包/超重/未知物品：整项留点，不吞
		}
		TakenPieces += Taken;
		bool bMerged = false;
		for (FLDItemAmount& TakenEntry : OutTakenLoot)
		{
			if (TakenEntry.ItemId == Stack.ItemId)
			{
				TakenEntry.Count += Taken;
				bMerged = true;
				break;
			}
		}
		if (!bMerged)
		{
			OutTakenLoot.Add(FLDItemAmount(Stack.ItemId, Taken));
		}
		Stack.Count -= Taken;
		if (Stack.Count <= 0)
		{
			RemainingLoot.RemoveAt(Index);
		}
	}
	if (TakenPieces <= 0)
	{
		OutTakenLoot.Reset();
		return false; // 满包一件都装不下：点内不动、不进冷却
	}
	if (!HasLoot())
	{
		// 全部拿走才标记搜空进冷却（EnterCooldown 内标脏
		// +广播 OnLooted/OnLootChanged+刷视觉）
		EnterCooldown();
	}
	else
	{
		// 部分拿走：剩余留点等腾包，剩余状态标脏落盘
		// （读档不刷满、不重掷）
		ULDSaveSubsystem::MarkDirty(this);
		OnLootChanged.Broadcast(this);
	}
	return true;
}

bool ALDLootRefreshPoint::Interact(AActor* Interactor)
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
		return false; // 与搜刮点 Interact 同口径：距离校验在被交互方
	}
	// 走到跟前交互过 = 已发现（哪怕满包/冷却中没搜成，
	// 点位已亲眼见过，上图供日后规划路线）
	MarkDiscovered();
	ULDInventoryComponent* Inventory =
		Who->FindComponentByClass<ULDInventoryComponent>();
	if (!Inventory)
	{
		return false;
	}
	TArray<FLDItemAmount> TakenLoot;
	// 满包/冷却中返回 false：主角 Interact 据此出「背包已
	// 满/已搜空」反馈（文案看 GetInteractPrompt），不假装
	// 搜刮成功。产出清单走 OnLootChanged 后的背包变化
	// 事件与 Toast，集成方需要清单时直调 TryLoot。
	return TryLoot(Inventory, TakenLoot);
}

FText ALDLootRefreshPoint::GetInteractPrompt() const
{
	if (HasLoot())
	{
		return FText::Format(FText::FromString(TEXT("搜刮{0}")),
			GetDisplayName());
	}
	if (bLooted)
	{
		const int32 Remaining = GetRemainingCooldownDays();
		if (Remaining > 0)
		{
			return FText::Format(
				FText::FromString(TEXT("{0}已搜空，约 {1} 天后刷新")),
				GetDisplayName(), FText::AsNumber(Remaining));
		}
		return FText::Format(
			FText::FromString(TEXT("{0}已搜空，即将刷新")),
			GetDisplayName());
	}
	return FText::Format(FText::FromString(TEXT("{0}暂无物资")),
		GetDisplayName());
}

FText ALDLootRefreshPoint::GetDisplayName() const
{
	if (!DisplayName.IsEmpty())
	{
		return DisplayName;
	}
	switch (Kind)
	{
	case ELDLootRefreshKind::SupermarketShelf: return FText::FromString(TEXT("超市货架"));
	case ELDLootRefreshKind::HospitalCabinet:  return FText::FromString(TEXT("医院药柜"));
	case ELDLootRefreshKind::MilitaryCrate:    return FText::FromString(TEXT("军用补给箱"));
	case ELDLootRefreshKind::RuinedCabinet:
	default:                                   return FText::FromString(TEXT("废墟柜子"));
	}
}

int32 ALDLootRefreshPoint::GetCooldownDays() const
{
	return CooldownDaysOverride > 0
		? CooldownDaysOverride : DefaultCooldownDays(Tier);
}

float ALDLootRefreshPoint::GetRareChance() const
{
	return RareChanceOverride >= 0.f
		? FMath::Clamp(RareChanceOverride, 0.f, 1.f)
		: DefaultRareChance(Tier);
}

int32 ALDLootRefreshPoint::GetRemainingCooldownDays() const
{
	if (!bLooted || ReadyDay <= 0)
	{
		return 0;
	}
	return FMath::Max(0, ReadyDay - LastKnownDay);
}

bool ALDLootRefreshPoint::AdvanceDay(int32 CurrentDay)
{
	if (CurrentDay <= 0)
	{
		return false; // 天数未知不猜
	}
	LastKnownDay = FMath::Max(LastKnownDay, CurrentDay);
	if (!bLooted)
	{
		return false; // 还剩物资不刷新、不补满（见类注释）
	}
	if (ReadyDay > 0 && CurrentDay < ReadyDay)
	{
		return false; // 未到期（含读档回旧天：不延长不回滚）
	}
	RefreshInternal(/*bMarkDirty=*/true, /*bBroadcast=*/true);
	return true;
}

bool ALDLootRefreshPoint::RefreshIfDue()
{
	ALDDayNightCycle* DayNightSys = ResolveDayNight();
	if (!DayNightSys)
	{
		// 无昼夜系统：只认 AdvanceDay 显式推进，不猜天数。
		// 最近已知天数已到期时仍可刷（AdvanceDay 已推进过
		// 天数但当时点未搜空、之后才搜空且 ReadyDay 已过
		// 的边角），其余情况无动作。
		return bLooted && ReadyDay > 0 && LastKnownDay >= ReadyDay
			? AdvanceDay(LastKnownDay) : false;
	}
	return AdvanceDay(DayNightSys->DayCount);
}

void ALDLootRefreshPoint::ForceRefresh()
{
	RefreshInternal(/*bMarkDirty=*/true, /*bBroadcast=*/true);
}

int32 ALDLootRefreshPoint::AdvanceAllToDay(int32 CurrentDay)
{
	if (CurrentDay <= 0)
	{
		return 0;
	}
	// 拷贝一份再遍历：刷新广播里集成方可能增删搜刮点，
	// 直接遍历注册表会被改容器
	const TArray<TWeakObjectPtr<ALDLootRefreshPoint>> Snapshot = RegisteredPoints;
	int32 Refreshed = 0;
	for (const TWeakObjectPtr<ALDLootRefreshPoint>& Weak : Snapshot)
	{
		if (ALDLootRefreshPoint* Point = Weak.Get())
		{
			if (Point->AdvanceDay(CurrentDay))
			{
				++Refreshed;
			}
		}
	}
	RegisteredPoints.RemoveAll(
		[](const TWeakObjectPtr<ALDLootRefreshPoint>& Weak)
		{
			return !Weak.IsValid();
		});
	return Refreshed;
}

bool ALDLootRefreshPoint::MarkDiscovered()
{
	if (bDiscovered)
	{
		return false; // 幂等：发现是单向知识，不重复广播/标脏
	}
	bDiscovered = true;
	ULDSaveSubsystem::MarkDirty(this);
	OnDiscovered.Broadcast(this);
	return true;
}

TArray<ALDLootRefreshPoint*> ALDLootRefreshPoint::GetAllPoints()
{
	TArray<ALDLootRefreshPoint*> Result;
	Result.Reserve(RegisteredPoints.Num());
	for (const TWeakObjectPtr<ALDLootRefreshPoint>& Weak : RegisteredPoints)
	{
		if (ALDLootRefreshPoint* Point = Weak.Get())
		{
			Result.Add(Point);
		}
	}
	RegisteredPoints.RemoveAll(
		[](const TWeakObjectPtr<ALDLootRefreshPoint>& Weak)
		{
			return !Weak.IsValid();
		});
	return Result;
}

int32 ALDLootRefreshPoint::DefaultCooldownDays(ELDLootRefreshTier InTier)
{
	switch (InTier)
	{
	case ELDLootRefreshTier::Quality:  return 2;
	case ELDLootRefreshTier::Military: return 3;
	case ELDLootRefreshTier::Common:
	default:                           return 1;
	}
}

float ALDLootRefreshPoint::DefaultRareChance(ELDLootRefreshTier InTier)
{
	switch (InTier)
	{
	case ELDLootRefreshTier::Quality:  return 0.15f;
	case ELDLootRefreshTier::Military: return 0.35f;
	case ELDLootRefreshTier::Common:
	default:                           return 0.05f;
	}
}

TArray<FLDLootRefreshEntry> ALDLootRefreshPoint::DefaultTierLootTable(
	ELDLootRefreshTier InTier)
{
	// 全部 Id 已核对物品表登记（Systems/LDItemTypes.cpp
	// DefaultDefs，grep 验证清单见 Docs/LootRefresh.md）；
	// 概率/数量为骨架值待真机手玩调。
	switch (InTier)
	{
	case ELDLootRefreshTier::Quality:
		return {
			Row(TEXT("Food"), 1.f, 2, 3),
			Row(TEXT("CleanWater"), 0.85f, 1, 2),
			Row(TEXT("Scrap"), 0.80f, 3, 6),
			Row(TEXT("Bandage"), 0.75f, 1, 2),
			Row(TEXT("OldCoin"), 0.60f, 5, 12),
			Row(TEXT("Ammo_9mm"), 0.55f, 6, 12),
			Row(TEXT("Plank"), 0.50f, 2, 4),
		};
	case ELDLootRefreshTier::Military:
		return {
			Row(TEXT("Ammo_556"), 1.f, 10, 20),
			Row(TEXT("Ammo_9mm"), 0.85f, 8, 16),
			Row(TEXT("Bandage"), 0.80f, 2, 3),
			Row(TEXT("Ammo_12g"), 0.70f, 4, 8),
			Row(TEXT("Food"), 0.70f, 2, 3),
			Row(TEXT("OldCoin"), 0.65f, 10, 25),
			Row(TEXT("Scrap"), 0.60f, 4, 8),
		};
	case ELDLootRefreshTier::Common:
	default:
		return {
			Row(TEXT("Scrap"), 1.f, 2, 4),
			Row(TEXT("Fiber"), 0.80f, 2, 5),
			Row(TEXT("Wood"), 0.60f, 2, 4),
			Row(TEXT("Food"), 0.45f, 1, 2),
			Row(TEXT("OldCoin"), 0.35f, 2, 5),
			Row(TEXT("Bandage"), 0.30f, 1, 1),
			Row(TEXT("Ammo_Arrow"), 0.30f, 3, 8),
		};
	}
}

TArray<FLDLootRefreshEntry> ALDLootRefreshPoint::KindFlavorLootTable(
	ELDLootRefreshKind InKind)
{
	switch (InKind)
	{
	case ELDLootRefreshKind::SupermarketShelf:
		return {
			Row(TEXT("Food"), 0.60f, 1, 2),
			Row(TEXT("CleanWater"), 0.50f, 1, 1),
		};
	case ELDLootRefreshKind::HospitalCabinet:
		return {
			Row(TEXT("Bandage"), 0.60f, 1, 2),
			Row(TEXT("AntiRadPill"), 0.35f, 1, 1),
			Row(TEXT("DisinfectantBandage"), 0.30f, 1, 1),
		};
	case ELDLootRefreshKind::MilitaryCrate:
		return {
			Row(TEXT("Ammo_556"), 0.50f, 5, 10),
			Row(TEXT("Flare"), 0.45f, 1, 2),
		};
	case ELDLootRefreshKind::RuinedCabinet:
	default:
		return {
			Row(TEXT("Fiber"), 0.60f, 1, 3),
			Row(TEXT("Herb"), 0.40f, 1, 2),
		};
	}
}

TArray<FLDLootRefreshEntry> ALDLootRefreshPoint::RareLootPool(
	ELDLootRefreshTier InTier)
{
	// 稀有命中后等概率抽一行（Chance01 不参与，填 1 占位）
	switch (InTier)
	{
	case ELDLootRefreshTier::Quality:
		return {
			Row(TEXT("GasCan"), 1.f, 1, 1),
			Row(TEXT("ExtendedMag"), 1.f, 1, 1),
			Row(TEXT("RedDotSight"), 1.f, 1, 1),
			Row(TEXT("DisinfectantBandage"), 1.f, 2, 2),
			Row(TEXT("AntiInfectionSerum"), 1.f, 1, 1),
			// 麻痹涂层剂（涂层掉落批，Docs/AmmoCoating.md §7）：
			// 优质点稀有 15% 命中后池内等概率抽一行，恒单件；
			// 满包剩余留点不吞（TryLoot 口径）
			Row(TEXT("ParalyzingCoating"), 1.f, 1, 1),
			// 电子元件（2027-01-01 电子元件批，气象站传感核心
			// 造价物）：优质稀有池 7 选 1，单点单轮约 2.1%
			// （15%/7），出 1-2 件；满包剩余留点不吞
			Row(TEXT("ElectronicParts"), 1.f, 1, 2),
		};
	case ELDLootRefreshTier::Military:
		return {
			Row(TEXT("Ammo_762"), 1.f, 5, 10),
			Row(TEXT("Suppressor"), 1.f, 1, 1),
			Row(TEXT("Scope4x"), 1.f, 1, 1),
			Row(TEXT("DrumMag"), 1.f, 1, 1),
			Row(TEXT("AntiInfectionSerum"), 1.f, 1, 2),
			Row(TEXT("PipeBomb"), 1.f, 1, 2),
			// 燃烧/麻痹涂层剂（涂层掉落批，Docs/AmmoCoating.md
			// §7）：军用点稀有 35% 命中后池内等概率抽一行，
			// 恒单件（冷却 3 游戏日）
			Row(TEXT("IncendiaryCoating"), 1.f, 1, 1),
			Row(TEXT("ParalyzingCoating"), 1.f, 1, 1),
			// 电子元件（2027-01-01 电子元件批）：军用稀有池
			// 9 选 1，单点单轮约 3.9%（35%/9），出 1-2 件；
			// 满包剩余留点不吞（TryLoot 口径）
			Row(TEXT("ElectronicParts"), 1.f, 1, 2),
		};
	case ELDLootRefreshTier::Common:
	default:
		return {
			Row(TEXT("DisinfectantBandage"), 1.f, 1, 1),
			Row(TEXT("Torch"), 1.f, 1, 2),
			Row(TEXT("HerbTea"), 1.f, 1, 1),
			Row(TEXT("GasCan"), 1.f, 1, 1),
		};
	}
}

FLDLootRefreshSaveData ALDLootRefreshPoint::ExportState() const
{
	FLDLootRefreshSaveData Data;
	Data.LootPointId = LootPointId;
	Data.bLooted = bLooted;
	Data.RemainingLoot = RemainingLoot;
	Data.ReadyDay = bLooted ? ReadyDay : 0;
	// 剩余天数快照按最近已知天数算；集成方收集前先
	// AdvanceAllToDay(当日) 可保证快照与 ReadyDay 一致
	// （ReadyDay 本身是权威，快照只作兜底，见结构注释）
	Data.RemainingCooldownDays = GetRemainingCooldownDays();
	Data.Tier = Tier;
	Data.Kind = Kind;
	Data.bDiscovered = bDiscovered; // 结构 v2，见头文件注释
	return Data;
}

void ALDLootRefreshPoint::ImportState(const FLDLootRefreshSaveData& Data)
{
	if (Data.StructVersion > 2)
	{
		// 存档来自更新版本：已知字段照读（向前兼容降级）
		UE_LOG(LogLDLootRefreshPoint, Warning,
			TEXT("搜刮点 %s 存档结构版本 %d 高于当前 2，按 v2 字段降级读取"),
			*LootPointId.ToString(), Data.StructVersion);
	}
	// 发现状态先落地（本函数多处提前返回，须在分支前设）：
	// 结构 v1 旧档无 bDiscovered 反序列化为 false，但
	// bLooted=true 的点必然被玩家搜空过，推定已发现免得
	// 读档后标记消失；未搜空的旧档点靠走近重新发现。
	// 直接赋值不广播不标脏（读档口径，同路牌解锁恢复）。
	bDiscovered = Data.bDiscovered || Data.bLooted;
	if (Data.Tier != Tier || Data.Kind != Kind)
	{
		// 关卡改过档位/类型：以关卡配置为准，只警告不覆盖
		UE_LOG(LogLDLootRefreshPoint, Warning,
			TEXT("搜刮点 %s 存档档位/类型与关卡配置不一致，以关卡配置为准"),
			*LootPointId.ToString());
	}
	// 剩余物资清洗：同 Id 合并、数量<=0 丢弃、未登记物品
	// Id 丢弃并警告（物品表改版删 Id 时不留拿不走的死物）
	RemainingLoot.Reset();
	for (const FLDItemAmount& Item : Data.RemainingLoot)
	{
		if (Item.ItemId.IsNone() || Item.Count <= 0)
		{
			continue;
		}
		if (!LDItems::FindDef(Item.ItemId, nullptr))
		{
			UE_LOG(LogLDLootRefreshPoint, Warning,
				TEXT("搜刮点 %s 存档物资 %s 未在物品表登记，丢弃该项"),
				*LootPointId.ToString(), *Item.ItemId.ToString());
			continue;
		}
		bool bMerged = false;
		for (FLDItemAmount& Existing : RemainingLoot)
		{
			if (Existing.ItemId == Item.ItemId)
			{
				Existing.Count += Item.Count;
				bMerged = true;
				break;
			}
		}
		if (!bMerged)
		{
			RemainingLoot.Add(Item);
		}
	}
	if (HasLoot())
	{
		// 点内还有物资（含满包留剩余）：以物资为准，不进
		// 冷却、不重掷（Data.bLooted 与物资并存属坏档，
		// 物资优先防吞物）
		bLooted = false;
		ReadyDay = 0;
		RefreshVisual();
		return; // 读档不标脏（防自动存回环，同搜刮点口径）
	}
	if (!Data.bLooted)
	{
		// 存档说未搜空但物资为空（坏档/清洗后全丢）：直接
		// 刷一批，不留死点
		RefreshInternal(/*bMarkDirty=*/false, /*bBroadcast=*/false);
		return;
	}
	// 已搜空：定 ReadyDay（绝对天优先，剩余快照兜底）
	bLooted = true;
	const int32 Today = ResolveCurrentDay();
	if (Data.ReadyDay > 0)
	{
		ReadyDay = Data.ReadyDay;
		if (Today <= 0 && Data.RemainingCooldownDays >= 0)
		{
			// 当日未知时用快照反推最近已知天数，剩余天数
			// 提示/导出不至于算出 ReadyDay 本身
			LastKnownDay = FMath::Max(0,
				ReadyDay - Data.RemainingCooldownDays);
		}
	}
	else if (Data.RemainingCooldownDays > 0)
	{
		ReadyDay = FMath::Max(Today, 1) + Data.RemainingCooldownDays;
	}
	else
	{
		// 搜空且冷却信息全无：视为冷却已到，直接刷新
		RefreshInternal(/*bMarkDirty=*/false, /*bBroadcast=*/false);
		return;
	}
	if (Today > 0 && Today >= ReadyDay)
	{
		// 离线/读档跨天已到期：立即刷新（不标脏不广播，
		// 读档口径；玩家看到的就是刷好的点）
		RefreshInternal(/*bMarkDirty=*/false, /*bBroadcast=*/false);
		return;
	}
	RefreshVisual(); // 保持搜空外观，等 AdvanceDay/交互推进
}

void ALDLootRefreshPoint::RollLoot()
{
	RemainingLoot.Reset();
	if (!LootTable.IsEmpty())
	{
		for (const FLDLootRefreshEntry& Entry : LootTable)
		{
			AddRolledEntry(Entry, /*bCheckChance=*/true);
		}
	}
	else
	{
		for (const FLDLootRefreshEntry& Entry : DefaultTierLootTable(Tier))
		{
			AddRolledEntry(Entry, /*bCheckChance=*/true);
		}
		for (const FLDLootRefreshEntry& Entry : KindFlavorLootTable(Kind))
		{
			AddRolledEntry(Entry, /*bCheckChance=*/true);
		}
	}
	// 稀有掷骰：命中后从档位稀有池等概率抽一行（自定义
	// 基础表也照掷，关稀有把 RareChanceOverride 填 0）
	const float RareChance = GetRareChance();
	if (RareChance > 0.f && FMath::FRand() < RareChance)
	{
		const TArray<FLDLootRefreshEntry> Pool = RareLootPool(Tier);
		if (!Pool.IsEmpty())
		{
			AddRolledEntry(Pool[FMath::RandRange(0, Pool.Num() - 1)],
				/*bCheckChance=*/false);
		}
	}
	if (RemainingLoot.IsEmpty())
	{
		// 保底：概率表全没掷中也不空转一轮，取基础表首个
		// 合法行；整表无合法行（配置错误）给废铁兜底并
		// 报错，搜刮点永不变成死点（同搜刮点口径）
		const TArray<FLDLootRefreshEntry> Base = LootTable.IsEmpty()
			? DefaultTierLootTable(Tier) : LootTable;
		for (const FLDLootRefreshEntry& Entry : Base)
		{
			if (!Entry.ItemId.IsNone()
				&& LDItems::FindDef(Entry.ItemId, nullptr))
			{
				RemainingLoot.Add(FLDItemAmount(Entry.ItemId,
					FMath::Max(Entry.MinCount, 1)));
				return;
			}
		}
		UE_LOG(LogLDLootRefreshPoint, Error,
			TEXT("搜刮点 %s 掉落表无合法物品行，保底废铁 x2；请检查 LootTable 配置"),
			*LootPointId.ToString());
		RemainingLoot.Add(FLDItemAmount(LDItems::ScrapItemId(), 2));
	}
}

void ALDLootRefreshPoint::AddRolledEntry(
	const FLDLootRefreshEntry& Entry, bool bCheckChance)
{
	if (Entry.ItemId.IsNone()
		|| !LDItems::FindDef(Entry.ItemId, nullptr))
	{
		UE_LOG(LogLDLootRefreshPoint, Warning,
			TEXT("搜刮点 %s 掉落表物品 %s 未在物品表登记，跳过该行"),
			*LootPointId.ToString(), *Entry.ItemId.ToString());
		return;
	}
	if (bCheckChance
		&& FMath::FRand() > FMath::Clamp(Entry.Chance01, 0.f, 1.f))
	{
		return;
	}
	const int32 MinCount = FMath::Max(Entry.MinCount, 1);
	const int32 MaxCount = FMath::Max(Entry.MaxCount, MinCount);
	const int32 Count = FMath::RandRange(MinCount, MaxCount);
	for (FLDItemAmount& Existing : RemainingLoot)
	{
		if (Existing.ItemId == Entry.ItemId)
		{
			Existing.Count += Count;
			return;
		}
	}
	RemainingLoot.Add(FLDItemAmount(Entry.ItemId, Count));
}

void ALDLootRefreshPoint::EnterCooldown()
{
	const int32 Today = ResolveCurrentDay();
	// 当日未知（无昼夜系统且无人推进过天数）按第 1 天起
	// 算：冷却照样成立，集成方 AdvanceDay 推进到 ReadyDay
	// 即刷新，不留死点（可能提前刷，属无昼夜配置的代价）
	const int32 StartDay = Today > 0 ? Today : 1;
	LastKnownDay = FMath::Max(LastKnownDay, StartDay);
	bLooted = true;
	ReadyDay = StartDay + GetCooldownDays();
	RefreshVisual();
	ULDSaveSubsystem::MarkDirty(this);
	// 先置状态再广播，监听方看到的是搜空新状态
	OnLooted.Broadcast(this, GetCooldownDays(), ReadyDay);
	OnLootChanged.Broadcast(this);
}

void ALDLootRefreshPoint::RefreshInternal(bool bMarkDirty, bool bBroadcast)
{
	bLooted = false;
	ReadyDay = 0;
	RollLoot();
	RefreshVisual();
	if (bMarkDirty)
	{
		// 刷新是世界状态变化，标脏让下一次存档捕获新一批
		// （黎明全图点位同拍标脏，自动存节流合并一次写盘）
		ULDSaveSubsystem::MarkDirty(this);
	}
	if (bBroadcast)
	{
		OnRefreshed.Broadcast(this);
		OnLootChanged.Broadcast(this);
	}
}

int32 ALDLootRefreshPoint::ResolveCurrentDay()
{
	if (ALDDayNightCycle* DayNightSys = ResolveDayNight())
	{
		if (DayNightSys->DayCount > 0)
		{
			LastKnownDay = FMath::Max(LastKnownDay, DayNightSys->DayCount);
		}
	}
	return LastKnownDay;
}

ALDDayNightCycle* ALDLootRefreshPoint::ResolveDayNight()
{
	if (ALDDayNightCycle* Cached = DayNight.Get())
	{
		return Cached;
	}
	// 只在未缓存/已失效时全图找一次（关卡昼夜单例）；找到
	// 后弱引用缓存，之后只读天数不扫描（同搜刮点口径）
	ALDDayNightCycle* Found = Cast<ALDDayNightCycle>(
		UGameplayStatics::GetActorOfClass(this,
			ALDDayNightCycle::StaticClass()));
	DayNight = Found;
	if (!Found && !bDayNightMissingWarned)
	{
		bDayNightMissingWarned = true;
		UE_LOG(LogLDLootRefreshPoint, Warning,
			TEXT("搜刮点 %s 找不到 ALDDayNightCycle，冷却只靠 AdvanceDay/AdvanceAllToDay 显式推进；请确认关卡已摆昼夜系统"),
			*GetName());
	}
	return Found;
}

void ALDLootRefreshPoint::EnsureVisuals()
{
	// 引擎基础形拼装（Cube/Cylinder 100cm 边长）。蓝图已
	// 给拼装件指定网格时不覆盖该件（只补缺失的）；加载
	// 失败静默（数值照常运转，HitBox 仍可交互）。
	UStaticMesh* Cube = LoadObject<UStaticMesh>(
		nullptr, TEXT("/Engine/BasicShapes/Cube.Cube"));
	UStaticMesh* Cylinder = LoadObject<UStaticMesh>(
		nullptr, TEXT("/Engine/BasicShapes/Cylinder.Cylinder"));

	auto SetupPart = [this](int32 Index, UStaticMesh* Mesh,
		const FVector& Scale, const FVector& Location,
		const FRotator& Rotation, const FLinearColor& Color)
	{
		if (!Parts.IsValidIndex(Index) || !Parts[Index])
		{
			return;
		}
		UStaticMeshComponent* Part = Parts[Index];
		if (Part->GetStaticMesh())
		{
			Part->SetCullDistance(CullDistanceCm);
			return; // 蓝图/关卡已指定正式网格：以其为准
		}
		if (!Mesh)
		{
			Part->SetVisibility(false);
			return;
		}
		Part->SetStaticMesh(Mesh);
		Part->SetRelativeScale3D(Scale);
		Part->SetRelativeLocation(Location);
		Part->SetRelativeRotation(Rotation);
		Part->SetVisibility(true);
		Part->SetCullDistance(CullDistanceCm); // 距离裁剪，远处不绘制
		ApplyPlaceholderTint(PartTintMaterials[Index], Part, Color);
	};
	auto HidePart = [this](int32 Index)
	{
		if (Parts.IsValidIndex(Index) && Parts[Index]
			&& !Parts[Index]->GetStaticMesh())
		{
			Parts[Index]->SetVisibility(false);
		}
	};
	auto SetHitBox = [this](const FVector& Extent, float CenterZ)
	{
		if (HitBox)
		{
			HitBox->InitBoxExtent(Extent);
			HitBox->SetRelativeLocation(FVector(0.f, 0.f, CenterZ));
		}
	};

	switch (Kind)
	{
	case ELDLootRefreshKind::SupermarketShelf:
		// 背板+三层层板+顶层物资块+侧框；物资块=门件，
		// 搜空后隐藏（货架被搬空）
		SetupPart(0, Cube, FVector(0.08f, 1.8f, 1.9f),
			FVector(-28.f, 0.f, 95.f), FRotator::ZeroRotator, DarkMetalColor());
		SetupPart(1, Cube, FVector(0.6f, 1.8f, 0.06f),
			FVector(0.f, 0.f, 45.f), FRotator::ZeroRotator, RustColor());
		SetupPart(2, Cube, FVector(0.6f, 1.8f, 0.06f),
			FVector(0.f, 0.f, 105.f), FRotator::ZeroRotator, RustColor());
		SetupPart(3, Cube, FVector(0.6f, 1.8f, 0.06f),
			FVector(0.f, 0.f, 165.f), FRotator::ZeroRotator, RustColor());
		SetupPart(4, Cube, FVector(0.45f, 1.5f, 0.5f),
			FVector(0.f, 0.f, 135.f), FRotator::ZeroRotator, GoodsColor());
		SetupPart(5, Cube, FVector(0.45f, 1.3f, 0.4f),
			FVector(0.f, 0.f, 72.f), FRotator::ZeroRotator, CanvasColor());
		LidPartIndex = 4;
		SetHitBox(FVector(45.f, 95.f, 100.f), 100.f);
		break;
	case ELDLootRefreshKind::HospitalCabinet:
		// 灰白柜体+顶盖+暗红十字两划+底座；顶盖=门件，
		// 搜空后掀开
		SetupPart(0, Cube, FVector(0.55f, 1.1f, 1.7f),
			FVector(0.f, 0.f, 90.f), FRotator::ZeroRotator, CabinetColor());
		SetupPart(1, Cube, FVector(0.62f, 1.18f, 0.08f),
			FVector(0.f, 0.f, 178.f), FRotator::ZeroRotator, DarkMetalColor());
		SetupPart(2, Cube, FVector(0.04f, 0.5f, 0.16f),
			FVector(29.f, 0.f, 125.f), FRotator::ZeroRotator, CrossColor());
		SetupPart(3, Cube, FVector(0.04f, 0.16f, 0.5f),
			FVector(29.f, 0.f, 125.f), FRotator::ZeroRotator, CrossColor());
		SetupPart(4, Cube, FVector(0.65f, 1.2f, 0.12f),
			FVector(0.f, 0.f, 6.f), FRotator::ZeroRotator, DarkMetalColor());
		HidePart(5);
		LidPartIndex = 1;
		SetHitBox(FVector(40.f, 65.f, 95.f), 95.f);
		break;
	case ELDLootRefreshKind::MilitaryCrate:
		// 军绿箱体+箱盖+双绑带+标识牌+侧把手；箱盖=门件
		SetupPart(0, Cube, FVector(1.1f, 1.5f, 0.75f),
			FVector(0.f, 0.f, 40.f), FRotator::ZeroRotator, OliveColor());
		SetupPart(1, Cube, FVector(1.18f, 1.58f, 0.14f),
			FVector(0.f, 0.f, 83.f), FRotator::ZeroRotator, OliveColor());
		SetupPart(2, Cube, FVector(1.16f, 0.12f, 0.8f),
			FVector(0.f, -45.f, 42.f), FRotator::ZeroRotator, DarkMetalColor());
		SetupPart(3, Cube, FVector(1.16f, 0.12f, 0.8f),
			FVector(0.f, 45.f, 42.f), FRotator::ZeroRotator, DarkMetalColor());
		SetupPart(4, Cube, FVector(0.04f, 0.55f, 0.3f),
			FVector(57.f, 0.f, 45.f), FRotator::ZeroRotator, CanvasColor());
		SetupPart(5, Cylinder, FVector(0.06f, 0.06f, 0.5f),
			FVector(0.f, 82.f, 55.f), FRotator(90.f, 0.f, 0.f), DarkMetalColor());
		LidPartIndex = 1;
		SetHitBox(FVector(65.f, 85.f, 50.f), 50.f);
		break;
	case ELDLootRefreshKind::RuinedCabinet:
	default:
		// 旧木柜体+顶盖+斜靠木板+柜顶杂物箱+锈铁把手；
		// 顶盖=门件，搜空后掀开
		SetupPart(0, Cube, FVector(0.6f, 1.2f, 1.6f),
			FVector(0.f, 0.f, 82.f), FRotator::ZeroRotator, WoodColor());
		SetupPart(1, Cube, FVector(0.68f, 1.28f, 0.08f),
			FVector(0.f, 0.f, 166.f), FRotator::ZeroRotator, RustColor());
		SetupPart(2, Cube, FVector(0.06f, 0.35f, 1.5f),
			FVector(38.f, -72.f, 70.f), FRotator(0.f, 0.f, 14.f), WoodColor());
		SetupPart(3, Cube, FVector(0.45f, 0.55f, 0.4f),
			FVector(-5.f, 25.f, 192.f), FRotator(0.f, 12.f, 0.f), CanvasColor());
		SetupPart(4, Cylinder, FVector(0.05f, 0.05f, 0.4f),
			FVector(33.f, 0.f, 95.f), FRotator(90.f, 0.f, 0.f), RustColor());
		HidePart(5);
		LidPartIndex = 1;
		SetHitBox(FVector(45.f, 70.f, 95.f), 95.f);
		break;
	}
	if (Parts.IsValidIndex(LidPartIndex) && Parts[LidPartIndex])
	{
		LidClosedTransform = Parts[LidPartIndex]->GetRelativeTransform();
	}
}

void ALDLootRefreshPoint::RefreshVisual()
{
	if (!Parts.IsValidIndex(LidPartIndex) || !Parts[LidPartIndex])
	{
		return;
	}
	UStaticMeshComponent* Lid = Parts[LidPartIndex];
	if (Kind == ELDLootRefreshKind::SupermarketShelf)
	{
		// 货架物资块（顶层门件+下层）：有物资显形、搜空
		// 隐藏（被搬空）
		Lid->SetVisibility(HasLoot());
		if (Parts.IsValidIndex(5) && Parts[5])
		{
			Parts[5]->SetVisibility(HasLoot());
		}
		return;
	}
	if (bLooted)
	{
		// 顶盖/箱盖掀开：绕后沿上翻示意已翻过（中心枢轴
		// 近似，后移+俯仰，不穿柜体太多）
		FTransform Open = LidClosedTransform;
		Open.SetLocation(LidClosedTransform.GetLocation()
			+ FVector(-32.f, 0.f, 26.f));
		Open.SetRotation(FQuat(FRotator(-52.f, 0.f, 0.f))
			* LidClosedTransform.GetRotation());
		Lid->SetRelativeTransform(Open);
	}
	else
	{
		Lid->SetRelativeTransform(LidClosedTransform);
	}
}

void ALDLootRefreshPoint::ApplyPlaceholderTint(UMaterialInstanceDynamic*& Mid,
	UStaticMeshComponent* MeshComp, const FLinearColor& Color)
{
	if (!MeshComp)
	{
		return;
	}
	if (!Mid)
	{
		// 基础形自带 BasicShapeMaterial（Color 参数）；MID
		// 只建一次缓存复用（同搜刮点 ApplyPlaceholderTint 口径）
		Mid = MeshComp->CreateDynamicMaterialInstance(0);
	}
	if (Mid)
	{
		Mid->SetVectorParameterValue(TEXT("Color"), Color);
		Mid->SetVectorParameterValue(TEXT("BaseColor"), Color);
		Mid->SetVectorParameterValue(TEXT("Tint"), Color);
	}
}

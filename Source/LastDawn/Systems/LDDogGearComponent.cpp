#include "Systems/LDDogGearComponent.h"
#include "Kismet/GameplayStatics.h" // GetPlayerPawn（找主角腐败组件判同档合并）
#include "Systems/LDFoodSpoilageComponent.h" // 易腐判定/同档合并/加权新鲜度（鞍袋新鲜度）
#include "Systems/LDSaveSubsystem.h" // ULDSaveSubsystem::MarkDirty（标脏合并写）

namespace
{
// 找主角腐败组件（同储物箱 ResolveSpoilage 口径：玩家 Pawn
// 上 FindComponentByClass）。只在存入合并判定时查一次（点格
// 事件路径），不缓存、不轮询；查不到（无玩家 Pawn 的测试/
// 预览环境）返回空，合并判定退默认档位阈值，不崩。
ULDFoodSpoilageComponent* ResolvePlayerSpoilage(const UObject* WorldContext)
{
	APawn* PlayerPawn = WorldContext
		? UGameplayStatics::GetPlayerPawn(WorldContext, 0) : nullptr;
	return PlayerPawn
		? PlayerPawn->FindComponentByClass<ULDFoodSpoilageComponent>()
		: nullptr;
}

// 两堆易腐食物可否合并：优先认主角腐败组件实例阈值
// （CanMergeStacks，与背包/储物箱同一判据）；无组件时退
// 默认阈值静态判定，口径一致不洗白。
bool CanMergeByFreshness(const UObject* WorldContext, FName ItemId,
	float FreshnessA, float FreshnessB)
{
	if (ULDFoodSpoilageComponent* Spoilage = ResolvePlayerSpoilage(WorldContext))
	{
		return Spoilage->CanMergeStacks(ItemId, FreshnessA, FreshnessB);
	}
	if (!ULDFoodSpoilageComponent::IsPerishable(ItemId)) return true;
	const ELDFoodFreshnessBand BandA = FreshnessA < 0.f
		? ELDFoodFreshnessBand::Fresh
		: ULDFoodSpoilageComponent::BandForFreshnessDefault(FreshnessA);
	const ELDFoodFreshnessBand BandB = FreshnessB < 0.f
		? ELDFoodFreshnessBand::Fresh
		: ULDFoodSpoilageComponent::BandForFreshnessDefault(FreshnessB);
	return BandA == BandB;
}
} // namespace

ULDDogGearComponent::ULDDogGearComponent()
{
	PrimaryComponentTick.bCanEverTick = false; // 事件驱动，不轮询（手机省电）
	Equipped.SetNum(3);
}

void ULDDogGearComponent::EnsureInitialized()
{
	if (Equipped.Num() != 3) Equipped.SetNum(3);
}

bool ULDDogGearComponent::IsValidSlot(ELDDogGearSlot Slot)
{
	return Slot == ELDDogGearSlot::Collar || Slot == ELDDogGearSlot::Saddlebag
		|| Slot == ELDDogGearSlot::Vest;
}

int32 ULDDogGearComponent::SlotIndex(ELDDogGearSlot Slot)
{
	return static_cast<int32>(Slot); // Collar=0 / Saddlebag=1 / Vest=2（None 不得传入）
}

const TMap<FName, FLDDogGearDef>& ULDDogGearComponent::DefaultGearDefs()
{
	// 内置默认定义表：6 件约定 Id（物品行待新增登记，见头文件
	// 与 Docs/DogGear.md 第 3 节）。每槽两档：兽皮/纤维前期档
	// （狩猎后可做）、废铁/加固中期档（绑工作台）。
	// 数值口径（骨架值，待真机手玩调）：
	// - 项圈警戒 ×1.35 / ×1.75：犬索敌 18m -> 24.3m / 31.5m，
	//   守卫 8m -> 10.8m / 14m；4Hz 扫描面积涨约 1.8 / 3.1 倍，
	//   仍是单只犬小半径 Overlap，默认均衡档可承受（硬上限
	//   ×2.5 防误配）。提前预警 2s / 4s 给玩家反应窗口。
	// - 鞍袋 8 / 14 格：玩家背包 40 格，鞍袋约 +20% / +35%
	//   携带量，不喧宾夺主。
	// - 背心受伤 ×0.75 / ×0.60（减伤 25% / 40%）：犬血 120，
	//   等效血量约 160 / 200；耐久 60 / 110 配合损耗系数
	//   0.6，约吸收 100 / 183 点伤害后损坏。
	static const TMap<FName, FLDDogGearDef> Defs = []()
	{
		TMap<FName, FLDDogGearDef> M;
		auto AddCollar = [&M](const TCHAR* Id, float MaxDurability,
			float AlertMultiplier, float EarlyWarningSeconds)
		{
			FLDDogGearDef D;
			D.Slot = ELDDogGearSlot::Collar;
			D.MaxDurability = MaxDurability;
			D.AlertRadiusMultiplier = AlertMultiplier;
			D.EarlyWarningSeconds = EarlyWarningSeconds;
			M.Add(FName(Id), D);
		};
		auto AddSaddlebag = [&M](const TCHAR* Id, float MaxDurability, int32 StorageSlots)
		{
			FLDDogGearDef D;
			D.Slot = ELDDogGearSlot::Saddlebag;
			D.MaxDurability = MaxDurability;
			D.StorageSlots = StorageSlots;
			M.Add(FName(Id), D);
		};
		auto AddVest = [&M](const TCHAR* Id, float MaxDurability, float DamageTakenMultiplier)
		{
			FLDDogGearDef D;
			D.Slot = ELDDogGearSlot::Vest;
			D.MaxDurability = MaxDurability;
			D.DamageTakenMultiplier = DamageTakenMultiplier;
			M.Add(FName(Id), D);
		};
		// —— 项圈（DogCollar 兽皮项圈 / DogScoutCollar 侦察项圈）——
		AddCollar(TEXT("DogCollar"),      80.f,  1.35f, 2.f);
		AddCollar(TEXT("DogScoutCollar"), 120.f, 1.75f, 4.f);
		// —— 鞍袋（DogSaddlebag 兽皮鞍袋 / DogReinforcedSaddlebag 加固鞍袋）——
		AddSaddlebag(TEXT("DogSaddlebag"),           100.f, 8);
		AddSaddlebag(TEXT("DogReinforcedSaddlebag"), 160.f, 14);
		// —— 背心（DogHideVest 兽皮护甲背心 / DogScrapVest 废铁护甲背心）——
		AddVest(TEXT("DogHideVest"),  60.f,  0.75f);
		AddVest(TEXT("DogScrapVest"), 110.f, 0.60f);
		return M;
	}();
	return Defs;
}

bool ULDDogGearComponent::FindGearDef(FName ItemId, FLDDogGearDef& OutDef) const
{
	if (ItemId.IsNone()) return false;
	const FLDDogGearDef* Found = GearDefOverrides.Find(ItemId);
	if (!Found) Found = DefaultGearDefs().Find(ItemId);
	if (!Found) return false;
	// 定义不合法视为非犬装备（防蓝图误配穿错槽/除零）。
	if (!IsValidSlot(Found->Slot) || Found->MaxDurability <= 0.f) return false;
	OutDef = *Found;
	return true;
}

bool ULDDogGearComponent::IsDogGearItem(FName ItemId) const
{
	FLDDogGearDef Def;
	return FindGearDef(ItemId, Def);
}

bool ULDDogGearComponent::GetGearSlotForItem(FName ItemId, ELDDogGearSlot& OutSlot) const
{
	FLDDogGearDef Def;
	if (!FindGearDef(ItemId, Def))
	{
		OutSlot = ELDDogGearSlot::None;
		return false;
	}
	OutSlot = Def.Slot;
	return true;
}

void ULDDogGearComponent::SetSlotState(ELDDogGearSlot Slot,
	const FLDEquippedDogGear& NewState, bool bMarkDirty)
{
	EnsureInitialized();
	FLDEquippedDogGear& Current = Equipped[SlotIndex(Slot)];
	const FName OldItemId = Current.ItemId;
	Current = NewState;
	if (Slot == ELDDogGearSlot::Saddlebag)
	{
		SyncStorageCapacity();
		OnDogStorageChanged.Broadcast(); // 容量变化，储物面板刷新
	}
	if (bMarkDirty) ULDSaveSubsystem::MarkDirty(GetWorld());
	OnDogGearChanged.Broadcast(Slot, OldItemId, NewState.ItemId);
}

bool ULDDogGearComponent::EquipGear(FName ItemId)
{
	FLDDogGearDef Def;
	if (!FindGearDef(ItemId, Def)) return false;
	return EquipGearWithDurability(ItemId, Def.MaxDurability);
}

bool ULDDogGearComponent::EquipGearWithDurability(FName ItemId, float Durability)
{
	FLDDogGearDef Def;
	if (!FindGearDef(ItemId, Def)) return false;
	EnsureInitialized();
	// 鞍袋储物非空时拒绝换袋（防物品被换袋吞掉）；同袋重装
	// 也拦——集成层先取空。耐久 0 的损坏件允许上身（见头文件）。
	if (Def.Slot == ELDDogGearSlot::Saddlebag && !IsStorageEmpty()) return false;
	FLDEquippedDogGear NewState;
	NewState.ItemId = ItemId;
	NewState.MaxDurability = Def.MaxDurability;
	NewState.CurrentDurability = FMath::Clamp(Durability, 0.f, Def.MaxDurability);
	SetSlotState(Def.Slot, NewState, true); // 同槽替换：旧件经委托 OldItemId 交集成层
	return true;
}

bool ULDDogGearComponent::UnequipGear(ELDDogGearSlot Slot)
{
	if (!IsValidSlot(Slot)) return false;
	EnsureInitialized();
	if (Equipped[SlotIndex(Slot)].IsEmpty()) return false;
	if (Slot == ELDDogGearSlot::Saddlebag && !IsStorageEmpty()) return false; // 先取空
	SetSlotState(Slot, FLDEquippedDogGear(), true);
	return true;
}

void ULDDogGearComponent::UnequipAllGear()
{
	for (ELDDogGearSlot Slot : { ELDDogGearSlot::Collar, ELDDogGearSlot::Saddlebag, ELDDogGearSlot::Vest })
	{
		UnequipGear(Slot); // 空槽/鞍袋非空内部直接返回 false，不广播
	}
}

FLDEquippedDogGear ULDDogGearComponent::GetEquippedGear(ELDDogGearSlot Slot) const
{
	if (!IsValidSlot(Slot) || Equipped.Num() != 3) return FLDEquippedDogGear();
	return Equipped[SlotIndex(Slot)];
}

FName ULDDogGearComponent::GetEquippedItemId(ELDDogGearSlot Slot) const
{
	return GetEquippedGear(Slot).ItemId;
}

bool ULDDogGearComponent::IsSlotOccupied(ELDDogGearSlot Slot) const
{
	return !GetEquippedGear(Slot).IsEmpty();
}

bool ULDDogGearComponent::IsSlotBroken(ELDDogGearSlot Slot) const
{
	return GetEquippedGear(Slot).IsBroken();
}

int32 ULDDogGearComponent::GetEquippedCount() const
{
	int32 Count = 0;
	for (const FLDEquippedDogGear& G : Equipped)
	{
		if (!G.IsEmpty()) ++Count;
	}
	return Count;
}

// ---- 项圈效果 ----

float ULDDogGearComponent::GetAlertRadiusMultiplier() const
{
	const FLDEquippedDogGear Collar = GetEquippedGear(ELDDogGearSlot::Collar);
	if (!Collar.IsEffective()) return 1.f;
	FLDDogGearDef Def;
	if (!FindGearDef(Collar.ItemId, Def)) return 1.f;
	return FMath::Clamp(Def.AlertRadiusMultiplier, 1.f, HardMaxAlertRadiusMultiplier);
}

float ULDDogGearComponent::ApplyAlertRadius(float BaseRadiusCm) const
{
	return FMath::Max(0.f, BaseRadiusCm) * GetAlertRadiusMultiplier();
}

float ULDDogGearComponent::GetEarlyWarningSeconds() const
{
	const FLDEquippedDogGear Collar = GetEquippedGear(ELDDogGearSlot::Collar);
	if (!Collar.IsEffective()) return 0.f;
	FLDDogGearDef Def;
	if (!FindGearDef(Collar.ItemId, Def)) return 0.f;
	return FMath::Max(0.f, Def.EarlyWarningSeconds);
}

// ---- 背心效果 ----

float ULDDogGearComponent::GetDamageTakenMultiplier() const
{
	const FLDEquippedDogGear Vest = GetEquippedGear(ELDDogGearSlot::Vest);
	if (!Vest.IsEffective()) return 1.f;
	FLDDogGearDef Def;
	if (!FindGearDef(Vest.ItemId, Def)) return 1.f;
	return FMath::Clamp(Def.DamageTakenMultiplier, HardMinDamageTakenMultiplier, 1.f);
}

float ULDDogGearComponent::MitigateDogDamage(float IncomingDamage) const
{
	return FMath::Max(0.f, IncomingDamage) * GetDamageTakenMultiplier();
}

// ---- 耐久 ----

bool ULDDogGearComponent::ApplyDurabilityLoss(ELDDogGearSlot Slot, float Loss)
{
	EnsureInitialized();
	FLDEquippedDogGear& Current = Equipped[SlotIndex(Slot)];
	if (Current.IsEmpty() || Loss <= 0.f || Current.CurrentDurability <= 0.f) return false;
	Current.CurrentDurability = FMath::Max(0.f, Current.CurrentDurability - Loss);
	const bool bJustBroke = Current.CurrentDurability <= 0.f;
	ULDSaveSubsystem::MarkDirty(GetWorld());
	OnDogGearDurabilityChanged.Broadcast(Slot, Current.CurrentDurability, Current.MaxDurability);
	if (bJustBroke)
	{
		// 损坏留槽、效果归零（不消失，见头文件）；鞍袋损坏时
		// 容量归零但已存物品滞留可取，广播储物变化刷面板。
		if (Slot == ELDDogGearSlot::Saddlebag) OnDogStorageChanged.Broadcast();
		OnDogGearBroken.Broadcast(Slot, Current.ItemId);
	}
	return bJustBroke;
}

bool ULDDogGearComponent::ApplyHitDurabilityLoss(float IncomingDamage)
{
	if (IncomingDamage <= 0.f) return false;
	const float Absorbed = IncomingDamage - MitigateDogDamage(IncomingDamage);
	if (Absorbed <= 0.f) return false; // 无背心/已损坏：不吸收也不扣耐久
	return ApplyDurabilityLoss(ELDDogGearSlot::Vest,
		Absorbed * FMath::Max(0.f, VestDurabilityLossPerAbsorbedPoint));
}

bool ULDDogGearComponent::DamageGearSlot(ELDDogGearSlot Slot, float Amount)
{
	if (!IsValidSlot(Slot) || Amount <= 0.f) return false;
	EnsureInitialized();
	if (Equipped[SlotIndex(Slot)].IsEmpty()) return false;
	ApplyDurabilityLoss(Slot, Amount);
	return true;
}

bool ULDDogGearComponent::RepairGearSlot(ELDDogGearSlot Slot, float Amount)
{
	if (!IsValidSlot(Slot) || Amount <= 0.f) return false;
	EnsureInitialized();
	FLDEquippedDogGear& Current = Equipped[SlotIndex(Slot)];
	if (Current.IsEmpty() || Current.CurrentDurability >= Current.MaxDurability) return false;
	const bool bWasBroken = Current.IsBroken();
	Current.CurrentDurability = FMath::Min(Current.MaxDurability,
		Current.CurrentDurability + Amount);
	ULDSaveSubsystem::MarkDirty(GetWorld());
	OnDogGearDurabilityChanged.Broadcast(Slot, Current.CurrentDurability, Current.MaxDurability);
	// 鞍袋由损坏修好：容量恢复，储物面板刷新（效果开关变化
	// 不走 OnDogGearChanged——装备没换，只是恢复生效）。
	if (bWasBroken && Slot == ELDDogGearSlot::Saddlebag) OnDogStorageChanged.Broadcast();
	return true;
}

int32 ULDDogGearComponent::RepairAllGear(float AmountPerPiece)
{
	int32 Repaired = 0;
	for (ELDDogGearSlot Slot : { ELDDogGearSlot::Collar, ELDDogGearSlot::Saddlebag, ELDDogGearSlot::Vest })
	{
		if (RepairGearSlot(Slot, AmountPerPiece)) ++Repaired;
	}
	return Repaired;
}

// ---- 鞍袋储物 ----

void ULDDogGearComponent::EnsureFreshnessAligned()
{
	// 平行数组恒与储物格同长；新增格补 -1（无新鲜度概念），
	// 不能用 SetNum 的 0 值填充——0 是「新鲜度耗尽已腐败」。
	while (StorageFreshness.Num() < Storage.Num())
	{
		StorageFreshness.Add(-1.f);
	}
	if (StorageFreshness.Num() > Storage.Num())
	{
		StorageFreshness.SetNum(Storage.Num());
	}
}

void ULDDogGearComponent::SyncStorageCapacity()
{
	const int32 Capacity = GetStorageCapacity();
	if (Storage.Num() < Capacity)
	{
		Storage.SetNum(Capacity); // 扩容补空格（默认构造即空格）
	}
	else if (Capacity == 0 && IsStorageEmpty())
	{
		Storage.Reset(); // 空袋卸下/损坏且无滞留物：清零释放
	}
	// 其余情况（损坏滞留、容量小于已占用跨度）不截断，绝不丢物；
	// 存入侧按 Capacity 拦截，取出侧照常。
	EnsureFreshnessAligned();
}

float ULDDogGearComponent::GetStorageSlotFreshness(int32 Index) const
{
	return StorageFreshness.IsValidIndex(Index)
		? StorageFreshness[Index] : -1.f;
}

TArray<float> ULDDogGearComponent::GetStorageFreshness() const
{
	TArray<float> Out = StorageFreshness;
	while (Out.Num() < Storage.Num()) Out.Add(-1.f);
	if (Out.Num() > Storage.Num()) Out.SetNum(Storage.Num());
	return Out;
}

void ULDDogGearComponent::SetStorageSlotFreshness(int32 Index, float Freshness)
{
	EnsureFreshnessAligned();
	if (!StorageFreshness.IsValidIndex(Index)) return;
	StorageFreshness[Index] = Freshness < 0.f
		? -1.f : FMath::Clamp(Freshness, 0.f, 100.f);
	// 不广播/不标脏：腐败结算数值滑动口径，见头文件注释
}

int32 ULDDogGearComponent::GetStorageCapacity() const
{
	const FLDEquippedDogGear Bag = GetEquippedGear(ELDDogGearSlot::Saddlebag);
	if (!Bag.IsEffective()) return 0;
	FLDDogGearDef Def;
	if (!FindGearDef(Bag.ItemId, Def)) return 0;
	return FMath::Max(0, Def.StorageSlots);
}

int32 ULDDogGearComponent::GetStorageUsedSlots() const
{
	int32 Used = 0;
	for (const FLDItemStack& Stack : Storage)
	{
		if (!Stack.IsEmpty()) ++Used;
	}
	return Used;
}

int32 ULDDogGearComponent::CountInStorage(FName ItemId) const
{
	if (ItemId.IsNone()) return 0;
	int32 Total = 0;
	for (const FLDItemStack& Stack : Storage)
	{
		if (Stack.ItemId == ItemId) Total += Stack.Count;
	}
	return Total;
}

FLDItemStack ULDDogGearComponent::GetStorageSlot(int32 Index) const
{
	if (!Storage.IsValidIndex(Index)) return FLDItemStack();
	return Storage[Index];
}

TArray<FLDItemStack> ULDDogGearComponent::GetStorageSlots() const
{
	return Storage;
}

int32 ULDDogGearComponent::MaxStackFor(FName ItemId)
{
	// 查内置默认表（Table=nullptr 走默认表，见 LDItemTypes）；
	// 查不到（待新增物品等）按 1 件保守处理，不误堆叠。
	if (const FLDItemDef* Def = LDItems::FindDef(ItemId, nullptr))
	{
		return FMath::Max(1, Def->MaxStack);
	}
	return 1;
}

int32 ULDDogGearComponent::AddToStorage(FName ItemId, int32 Count)
{
	// 新获得物品按新鲜 100 存入（同背包 AddItem 口径）；
	// 互转已有食物走 AddToStorageWithFreshness 精确交接。
	return AddToStorageWithFreshness(ItemId, Count, 100.f);
}

int32 ULDDogGearComponent::AddToStorageWithFreshness(
	FName ItemId, int32 Count, float Freshness)
{
	if (ItemId.IsNone() || Count <= 0) return 0;
	const int32 Capacity = GetStorageCapacity();
	if (Capacity <= 0) return 0; // 无鞍袋/损坏：不能存入
	SyncStorageCapacity();
	const int32 MaxStack = MaxStackFor(ItemId);
	// 易腐物入参 <0（未追踪）按新鲜计；非易腐恒 -1 不追踪
	// （与背包/储物箱平行数组口径一致）。
	const bool bPerishable = ULDFoodSpoilageComponent::IsPerishable(ItemId);
	const float IncomingFreshness = bPerishable
		? (Freshness < 0.f ? 100.f : FMath::Clamp(Freshness, 0.f, 100.f))
		: -1.f;
	int32 Remaining = Count;
	// 先并入同 Id 未满普通堆（带耐久单件不参与合并；易腐
	// 食物只并同新鲜度档，跨档另开新格，存入不洗白也不
	// 污染新鲜堆，同背包/储物箱合并口径）。
	for (int32 i = 0; i < Capacity && Remaining > 0; ++i)
	{
		FLDItemStack& Stack = Storage[i];
		if (Stack.ItemId != ItemId || Stack.HasDurability()) continue;
		if (!CanMergeByFreshness(GetWorld(), ItemId,
			StorageFreshness[i], IncomingFreshness)) continue;
		const int32 Space = MaxStack - Stack.Count;
		if (Space <= 0) continue;
		const int32 Moved = FMath::Min(Space, Remaining);
		if (bPerishable)
		{
			StorageFreshness[i] = ULDFoodSpoilageComponent::MergedFreshness(
				Stack.Count, StorageFreshness[i], Moved, IncomingFreshness);
		}
		Stack.Count += Moved;
		Remaining -= Moved;
	}
	// 再占空格（只在容量内找，损坏滞留的超容格不参与）；
	// 新开格新鲜度 = 入参原样（腐败食物存入不洗白）。
	for (int32 i = 0; i < Capacity && Remaining > 0; ++i)
	{
		FLDItemStack& Stack = Storage[i];
		if (!Stack.IsEmpty()) continue;
		const int32 Moved = FMath::Min(MaxStack, Remaining);
		Stack.ItemId = ItemId;
		Stack.Count = Moved;
		Stack.Durability = -1.f;
		StorageFreshness[i] = IncomingFreshness;
		Remaining -= Moved;
	}
	const int32 Added = Count - Remaining;
	if (Added > 0)
	{
		ULDSaveSubsystem::MarkDirty(GetWorld());
		OnDogStorageChanged.Broadcast();
	}
	return Added;
}

bool ULDDogGearComponent::AddDurableItemToStorage(FName ItemId, float Durability)
{
	if (ItemId.IsNone() || Durability < 0.f) return false;
	const int32 Capacity = GetStorageCapacity();
	if (Capacity <= 0) return false;
	SyncStorageCapacity();
	for (int32 i = 0; i < Capacity; ++i)
	{
		FLDItemStack& Stack = Storage[i];
		if (!Stack.IsEmpty()) continue;
		Stack.ItemId = ItemId;
		Stack.Count = 1; // 带耐久单件恒 1 件独占一格（背包同口径）
		Stack.Durability = Durability;
		StorageFreshness[i] = -1.f; // 带耐久件非易腐食物，不追踪新鲜度
		ULDSaveSubsystem::MarkDirty(GetWorld());
		OnDogStorageChanged.Broadcast();
		return true;
	}
	return false;
}

int32 ULDDogGearComponent::TakeFromStorage(FName ItemId, int32 Count)
{
	if (ItemId.IsNone() || Count <= 0) return 0;
	EnsureFreshnessAligned();
	// 鞍袋损坏也允许取出（不锁死玩家物品）；无鞍袋但有滞留
	// 物时同理（正常流程卸袋前已取空，滞留只来自损坏）。
	int32 Remaining = Count;
	// 先扣普通堆，后扣带耐久单件（耐久件是玩家特意存的）。
	for (int32 Pass = 0; Pass < 2 && Remaining > 0; ++Pass)
	{
		for (int32 i = 0; i < Storage.Num(); ++i)
		{
			if (Remaining <= 0) break;
			FLDItemStack& Stack = Storage[i];
			if (Stack.ItemId != ItemId) continue;
			if ((Pass == 0) == Stack.HasDurability()) continue;
			const int32 Taken = FMath::Min(Stack.Count, Remaining);
			Stack.Count -= Taken;
			Remaining -= Taken;
			if (Stack.Count <= 0)
			{
				Stack.Clear();
				StorageFreshness[i] = -1.f; // 格空新鲜度同步清，防串到下一件
			}
			// 部分取出余量留原格，新鲜度不变
		}
	}
	const int32 TakenTotal = Count - Remaining;
	if (TakenTotal > 0)
	{
		SyncStorageCapacity(); // 滞留物取空后回收格数组
		ULDSaveSubsystem::MarkDirty(GetWorld());
		OnDogStorageChanged.Broadcast();
	}
	return TakenTotal;
}

bool ULDDogGearComponent::TakeStorageSlot(int32 Index, FName& OutItemId,
	int32& OutCount, float& OutDurability)
{
	OutItemId = NAME_None;
	OutCount = 0;
	OutDurability = -1.f;
	if (!Storage.IsValidIndex(Index) || Storage[Index].IsEmpty()) return false;
	OutItemId = Storage[Index].ItemId;
	OutCount = Storage[Index].Count;
	OutDurability = Storage[Index].Durability;
	Storage[Index].Clear();
	if (StorageFreshness.IsValidIndex(Index)) StorageFreshness[Index] = -1.f;
	SyncStorageCapacity();
	ULDSaveSubsystem::MarkDirty(GetWorld());
	OnDogStorageChanged.Broadcast();
	return true;
}

bool ULDDogGearComponent::TakeFromStorageSlot(int32 Index, int32 Count,
	FName& OutItemId, int32& OutCount, float& OutDurability)
{
	float IgnoredFreshness = -1.f;
	return TakeFromStorageSlotWithFreshness(Index, Count,
		OutItemId, OutCount, OutDurability, IgnoredFreshness);
}

bool ULDDogGearComponent::TakeFromStorageSlotWithFreshness(
	int32 Index, int32 Count, FName& OutItemId, int32& OutCount,
	float& OutDurability, float& OutFreshness)
{
	OutItemId = NAME_None;
	OutCount = 0;
	OutDurability = -1.f;
	OutFreshness = -1.f;
	if (!Storage.IsValidIndex(Index) || Storage[Index].IsEmpty()) return false;
	EnsureFreshnessAligned();
	FLDItemStack& Stack = Storage[Index];
	OutItemId = Stack.ItemId;
	OutFreshness = StorageFreshness[Index]; // 取出保留原新鲜度，不洗白
	if (Stack.HasDurability() && Stack.Count == 1)
	{
		// 带耐久单件整件取出，不拆耐久（同背包 TakeOneFromSlot）
		OutCount = 1;
		OutDurability = Stack.Durability;
		Stack.Clear();
		StorageFreshness[Index] = -1.f;
	}
	else
	{
		// 普通堆（及脏数据带耐久多件格：取出件按无耐久、耐久
		// 留原格，防同一耐久复制，同储物箱互转口径）
		OutCount = Count <= 0 ? Stack.Count
			: FMath::Min(Count, Stack.Count);
		Stack.Count -= OutCount;
		if (Stack.Count <= 0)
		{
			Stack.Clear();
			StorageFreshness[Index] = -1.f;
		}
		// 部分取出余量留原格，新鲜度不变
	}
	SyncStorageCapacity();
	ULDSaveSubsystem::MarkDirty(GetWorld());
	OnDogStorageChanged.Broadcast();
	return true;
}

// ---- 存档 ----

FLDDogGearSaveData ULDDogGearComponent::ExportState() const
{
	FLDDogGearSaveData Data;
	Data.Slots.SetNum(3);
	for (int32 i = 0; i < 3 && i < Equipped.Num(); ++i)
	{
		Data.Slots[i].ItemId = Equipped[i].ItemId;
		Data.Slots[i].Durability = Equipped[i].CurrentDurability;
	}
	Data.Storage = Storage;
	Data.StorageFreshness = GetStorageFreshness(); // 与 Storage 同序同长
	return Data;
}

void ULDDogGearComponent::ImportState(const FLDDogGearSaveData& Data)
{
	EnsureInitialized();
	FName OldIds[3];
	for (int32 i = 0; i < 3; ++i) OldIds[i] = Equipped[i].ItemId;
	for (int32 i = 0; i < 3; ++i) Equipped[i] = FLDEquippedDogGear();
	Storage.Reset();
	StorageFreshness.Reset();

	for (int32 i = 0; i < 3 && i < Data.Slots.Num(); ++i)
	{
		const FLDDogGearSlotSaveData& Saved = Data.Slots[i];
		if (Saved.ItemId.IsNone()) continue;
		FLDDogGearDef Def;
		if (!FindGearDef(Saved.ItemId, Def)) continue; // 未知/已下线物品跳过，不崩
		if (SlotIndex(Def.Slot) != i) continue;         // 槽位与定义不符（坏档/串槽）跳过
		FLDEquippedDogGear Restored;
		Restored.ItemId = Saved.ItemId;
		Restored.MaxDurability = Def.MaxDurability;
		// 耐久 0 的损坏件照常恢复（损坏不消失）；负值钳到 0。
		Restored.CurrentDurability = FMath::Clamp(Saved.Durability, 0.f, Def.MaxDurability);
		Equipped[i] = Restored;
	}

	// 储物恢复：按恢复后鞍袋容量截断。正常存档不会超容
	// （卸袋前已取空、损坏滞留也在原容量内）；超容只来自
	// 坏档或定义改小，截断部分丢弃并警告，不静默吞。
	const int32 Capacity = GetStorageCapacity();
	// 鞍袋损坏时容量为 0，但滞留物是合法状态：按存档格数
	// 恢复（上限取两档鞍袋最大格数防坏档爆内存）。
	const bool bBagBroken = GetEquippedGear(ELDDogGearSlot::Saddlebag).IsBroken();
	const int32 RestoreCap = bBagBroken ? FMath::Max(Capacity, 14) : Capacity;
	int32 DroppedStacks = 0;
	for (int32 i = 0; i < Data.Storage.Num(); ++i)
	{
		const FLDItemStack& Saved = Data.Storage[i];
		if (Saved.IsEmpty()) continue; // 空格压缩，平行新鲜度同下标跳过保持对号
		if (Storage.Num() >= RestoreCap)
		{
			++DroppedStacks;
			continue;
		}
		Storage.Add(Saved);
		// 新鲜度与物品同格恢复：非易腐恒 -1；易腐物存档无值/
		// 为 -1（旧档 <v31 字段已被恢复侧剥离、或坏档短数组）
		// 按新鲜 100 计，不烂旧档食物、不重置已存物品。
		const float SavedFreshness = Data.StorageFreshness.IsValidIndex(i)
			? Data.StorageFreshness[i] : -1.f;
		StorageFreshness.Add(
			ULDFoodSpoilageComponent::IsPerishable(Saved.ItemId)
				? (SavedFreshness < 0.f ? 100.f
					: FMath::Clamp(SavedFreshness, 0.f, 100.f))
				: -1.f);
	}
	if (DroppedStacks > 0)
	{
		UE_LOG(LogTemp, Warning,
			TEXT("[LastDawn][DogGear] 读档鞍袋储物超容，丢弃 %d 格（容量 %d）"),
			DroppedStacks, RestoreCap);
	}
	SyncStorageCapacity();

	for (int32 i = 0; i < 3; ++i)
	{
		if (OldIds[i] != Equipped[i].ItemId)
		{
			OnDogGearChanged.Broadcast(static_cast<ELDDogGearSlot>(i), OldIds[i], Equipped[i].ItemId);
		}
	}
	OnDogStorageChanged.Broadcast();
}

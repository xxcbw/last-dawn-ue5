#include "Systems/LDFoodSpoilageComponent.h"
#include "Engine/World.h"
#include "GameFramework/Actor.h"
#include "Kismet/GameplayStatics.h"
#include "LDDayNightCycle.h"
#include "Systems/LDInfectionComponent.h"
#include "Systems/LDDogGearComponent.h" // 鞍袋储物格/新鲜度平行数组（v31）
#include "Systems/LDInventoryComponent.h"
#include "Systems/LDSaveSubsystem.h"
#include "World/LDCompanionDog.h" // BeginPlay 扫描登记鞍袋
#include "World/LDStorageChest.h"

// 食物腐败系统实现。手机口径：无 Tick，低频定时器（默认 25s
// 真实时间 ≈ 游戏内 30 分钟）仅在有易腐食物时运行，按游戏
// 时钟差结算；静默无弹窗，仅档位跨越广播供 UI 标色。
// 未编译验证（本机无 UE5 工具链），按 UE5.5 API 编写。

namespace
{
	FLDFoodSpoilageDef MakeSpoilageDef(const TCHAR* Id, float DecayPerGameHour, bool bRaw = false)
	{
		FLDFoodSpoilageDef D;
		D.ItemId = FName(Id);
		D.DecayPerGameHour = DecayPerGameHour;
		D.bRaw = bRaw;
		return D;
	}
}

ULDFoodSpoilageComponent::ULDFoodSpoilageComponent()
{
	// 纯事件 + 低频定时器驱动，永不 Tick。
	PrimaryComponentTick.bCanEverTick = false;
}

void ULDFoodSpoilageComponent::BeginPlay()
{
	Super::BeginPlay();
	// 绑背包变化委托做对账（ResolveInventory 内部绑定，幂等）；
	// 读档 Import 可能先于 BeginPlay，这里补一次对账与启表判定，
	// 无易腐物时 EnsureTimerRunning 内部判空闲不启表，零开销。
	ReconcileBackpack();
	// 登记关卡内已存在的储物箱（预置箱）：箱子 BeginPlay 也会
	// 主动登记（自建/读档重生覆盖），此处扫一遍兜底 BeginPlay
	// 顺序（箱子先于主角时它找不到玩家组件登记）。只在
	// BeginPlay 扫一次，不轮询；重复登记幂等。
	if (GetWorld())
	{
		TArray<AActor*> ChestActors;
		UGameplayStatics::GetAllActorsOfClass(GetWorld(),
			ALDStorageChest::StaticClass(), ChestActors);
		for (AActor* Actor : ChestActors)
		{
			if (ALDStorageChest* Chest = Cast<ALDStorageChest>(Actor))
			{
				if (!Chest->IsActorBeingDestroyed()) RegisterChest(Chest);
			}
		}
		// 登记伙伴犬鞍袋（全图一只）：同储物箱兜底 BeginPlay
		// 顺序，犬装备组件构造自带、Actor 在关卡里即可登记，
		// 不等犬 BeginPlay。只扫一次，不轮询；重复登记幂等。
		TArray<AActor*> DogActors;
		UGameplayStatics::GetAllActorsOfClass(GetWorld(),
			ALDCompanionDog::StaticClass(), DogActors);
		for (AActor* Actor : DogActors)
		{
			if (ALDCompanionDog* Dog = Cast<ALDCompanionDog>(Actor))
			{
				if (!Dog->IsActorBeingDestroyed() && Dog->Gear)
				{
					RegisterSaddlebag(Dog->Gear);
					break; // 全图一只犬
				}
			}
		}
	}
	EnsureTimerRunning();
}

void ULDFoodSpoilageComponent::EndPlay(const EEndPlayReason::Type EndPlayReason)
{
	if (UWorld* World = GetWorld())
	{
		World->GetTimerManager().ClearTimer(SettlementTimerHandle);
	}
	// 解绑鞍袋委托（犬可能比主角活得久，防悬空回调）
	if (ULDDogGearComponent* Gear = SaddlebagGear.Get())
	{
		Gear->OnDogStorageChanged.RemoveDynamic(
			this, &ULDFoodSpoilageComponent::HandleSaddlebagStorageChanged);
	}
	SaddlebagGear.Reset();
	// 解绑箱子委托（箱子可能比主角活得久，防悬空回调）
	for (FTrackedSlots& Set : ChestSets)
	{
		if (ALDStorageChest* Chest = Cast<ALDStorageChest>(Set.Container.Get()))
		{
			Chest->OnChestContentsChanged.RemoveDynamic(
				this, &ULDFoodSpoilageComponent::HandleChestContentsChanged);
		}
	}
	Super::EndPlay(EndPlayReason);
}

// ---- 食物分类表 ----

const TArray<FLDFoodSpoilageDef>& ULDFoodSpoilageComponent::DefaultTable()
{
	// 速率口径（新鲜度 100 起步，档界 60/25）：
	// 生食约半天不新鲜、不到一天腐败；熟食约一天多不新鲜、
	// 两天腐败；餐食（带汤水）略快于烤食；食料是耐储口粮，
	// 约六天才腐败；净水不腐。箱内 x0.5 全部翻倍保鲜时长。
	// 物品 Id 与 LDItemTypes 内置默认表逐一对齐；未登记的
	// 消耗品（绷带/药剂等）与原材料一律不腐，不在此表。
	static const TArray<FLDFoodSpoilageDef> Table = {
		MakeSpoilageDef(TEXT("RawMeat"),    4.0f, true),  // 生肉
		MakeSpoilageDef(TEXT("RawFish"),    4.5f, true),  // 生鱼（比生肉更易坏）
		MakeSpoilageDef(TEXT("SheepMilk"),  3.0f),        // 羊奶
		MakeSpoilageDef(TEXT("Egg"),        2.5f),        // 鸡蛋
		MakeSpoilageDef(TEXT("HeartyStew"), 1.8f),        // 营地炖肉（餐食）
		MakeSpoilageDef(TEXT("CheeseStew"), 1.8f),        // 奶酪炖肉（餐食同营地炖肉；奶酪单吃 0.15 慢腐，炖成餐食现做现吃）
		MakeSpoilageDef(TEXT("FishSoup"),   1.8f),        // 鱼汤（餐食）
		MakeSpoilageDef(TEXT("CookedFood"), 1.5f),        // 烤食
		MakeSpoilageDef(TEXT("CookedFish"), 1.5f),        // 烤鱼
		MakeSpoilageDef(TEXT("RoastedEgg"), 1.5f),        // 烤蛋（熟食同烤鱼）
		MakeSpoilageDef(TEXT("HerbTea"),    1.0f),        // 草药茶（煮好的茶放久也馊）
		MakeSpoilageDef(TEXT("Food"),       0.5f),        // 食料（耐储口粮，极慢）
		MakeSpoilageDef(TEXT("FermentedBrew"), 0.3f),     // 发酵酿（发酵酒耐储，慢于食料）
		MakeSpoilageDef(TEXT("Spirits"), 0.1f),          // 烈酒（精馏耐储，慢于发酵酿）
		MakeSpoilageDef(TEXT("DriedMeat"),  0.1f),        // 肉干（干粮档上限，约31天才入腐败档；非生食）
		MakeSpoilageDef(TEXT("DriedFish"),  0.1f),        // 鱼干（同肉干口径；非生食）
		MakeSpoilageDef(TEXT("Honey"),      0.05f),       // 蜂蜜（天然抗腐，干粮档下限；蜂蜡非食物不登记）
		MakeSpoilageDef(TEXT("Cheese"),     0.15f),        // 奶酪（v44 压制架成品，慢腐储备粮：约21天才入腐败档，介于肉干与熏肉之间；非生食）
		MakeSpoilageDef(TEXT("SmokedMeat"), 0.05f),       // 熏肉（v41 熏肉架成品，干粮档下限约62天才入腐败档，全食物链最长；非生食）
		MakeSpoilageDef(TEXT("CannedMeat"), 0.02f),       // 罐装烤肉（玻璃罐热封密封档：约83天才不新鲜、约156天才入腐败档，全食物链最长，超熏肉；非生食，见 Docs/GlassJarUses.md）
		MakeSpoilageDef(TEXT("PickledEgg"), 0.02f),       // 腌蛋罐头（玻璃罐盐腌密封档，同罐装烤肉 0.02；非生食）
		MakeSpoilageDef(TEXT("Wheat"),      0.1f),        // 小麦（干谷物耐储，同肉干档；非生食，Docs/Mill.md）
		MakeSpoilageDef(TEXT("Flour"),      0.2f),        // 面粉（粉状怕潮虫，比整粒小麦易坏；非生食）
		MakeSpoilageDef(TEXT("Bread"),      0.8f),        // 面包（会变硬发霉，现做现吃主食，介于食料与草药茶之间；非生食）
		MakeSpoilageDef(TEXT("FriedFish"),  1.2f),        // 油炸鱼（油炸封住水分略慢于烤鱼 1.5，仍现做现吃档；食用油本身 Resource 不登记，Docs/OilPress.md）
		MakeSpoilageDef(TEXT("CleanWater"), 0.0f),        // 净水（不腐，登记备查）
		MakeSpoilageDef(TEXT("Salt"),       0.0f),        // 盐（制盐盘产出，矿物不腐，登记备查同净水；腌成品走肉干/鱼干档）
	};
	return Table;
}

const FLDFoodSpoilageDef* ULDFoodSpoilageComponent::FindSpoilageDef(FName ItemId)
{
	if (ItemId.IsNone()) return nullptr;
	for (const FLDFoodSpoilageDef& Def : DefaultTable())
	{
		if (Def.ItemId == ItemId) return &Def;
	}
	return nullptr;
}

bool ULDFoodSpoilageComponent::IsPerishable(FName ItemId)
{
	const FLDFoodSpoilageDef* Def = FindSpoilageDef(ItemId);
	return Def && Def->DecayPerGameHour > 0.f;
}

bool ULDFoodSpoilageComponent::IsRawFood(FName ItemId)
{
	const FLDFoodSpoilageDef* Def = FindSpoilageDef(ItemId);
	return Def && Def->bRaw;
}

float ULDFoodSpoilageComponent::GetDecayPerGameHour(FName ItemId)
{
	const FLDFoodSpoilageDef* Def = FindSpoilageDef(ItemId);
	return Def ? Def->DecayPerGameHour : 0.f;
}

ELDFoodFreshnessBand ULDFoodSpoilageComponent::BandForFreshness(float Freshness) const
{
	if (Freshness < 0.f) return ELDFoodFreshnessBand::NotPerishable;
	// 阈值被蓝图改乱顺序时仍按高到低判定，不崩、不跳档
	if (Freshness >= FreshThreshold) return ELDFoodFreshnessBand::Fresh;
	if (Freshness >= SpoiledThreshold) return ELDFoodFreshnessBand::Stale;
	return ELDFoodFreshnessBand::Spoiled;
}

ELDFoodFreshnessBand ULDFoodSpoilageComponent::BandForFreshnessDefault(float Freshness)
{
	if (Freshness < 0.f) return ELDFoodFreshnessBand::NotPerishable;
	if (Freshness >= DefaultFreshThreshold) return ELDFoodFreshnessBand::Fresh;
	if (Freshness >= DefaultSpoiledThreshold) return ELDFoodFreshnessBand::Stale;
	return ELDFoodFreshnessBand::Spoiled;
}

FText ULDFoodSpoilageComponent::GetBandDisplayName(ELDFoodFreshnessBand Band)
{
	switch (Band)
	{
	case ELDFoodFreshnessBand::Fresh:   return FText::FromString(TEXT("新鲜"));
	case ELDFoodFreshnessBand::Stale:   return FText::FromString(TEXT("不新鲜"));
	case ELDFoodFreshnessBand::Spoiled: return FText::FromString(TEXT("腐败"));
	case ELDFoodFreshnessBand::NotPerishable:
	default:                            return FText::FromString(TEXT("不腐"));
	}
}

// ---- 背包格新鲜度读写 ----

float ULDFoodSpoilageComponent::GetSlotFreshness(int32 SlotIndex) const
{
	return BackpackSet.Freshness.IsValidIndex(SlotIndex)
		? BackpackSet.Freshness[SlotIndex] : -1.f;
}

ELDFoodFreshnessBand ULDFoodSpoilageComponent::GetSlotBand(int32 SlotIndex) const
{
	return BandForFreshness(GetSlotFreshness(SlotIndex));
}

void ULDFoodSpoilageComponent::SetSlotFreshness(int32 SlotIndex, float Freshness)
{
	ULDInventoryComponent* Inventory = ResolveInventory();
	if (!Inventory) return;
	const TArray<FLDItemStack> Slots = Inventory->GetSlots();
	if (!Slots.IsValidIndex(SlotIndex)) return;
	ReconcileSet(BackpackSet, Slots); // 先对齐数组长度与快照再精确写入
	if (!BackpackSet.Freshness.IsValidIndex(SlotIndex)) return;
	const FName ItemId = Slots[SlotIndex].ItemId;
	if (Slots[SlotIndex].IsEmpty() || !IsPerishable(ItemId)) return;
	const ELDFoodFreshnessBand OldBand = BandForFreshness(BackpackSet.Freshness[SlotIndex]);
	BackpackSet.Freshness[SlotIndex] = FMath::Clamp(Freshness, 0.f, 100.f);
	const ELDFoodFreshnessBand NewBand = BandForFreshness(BackpackSet.Freshness[SlotIndex]);
	if (NewBand != OldBand)
	{
		OnFreshnessBandChanged.Broadcast(nullptr, SlotIndex, ItemId, OldBand, NewBand);
	}
	EnsureTimerRunning();
}

// ---- 储物箱登记与格新鲜度 ----

void ULDFoodSpoilageComponent::RegisterChest(ALDStorageChest* Chest)
{
	if (!Chest || FindChestSet(Chest)) return; // 重复登记幂等
	FTrackedSlots Set;
	Set.Container = Chest;
	ChestSets.Add(MoveTemp(Set));
	Chest->OnChestContentsChanged.AddUniqueDynamic(
		this, &ULDFoodSpoilageComponent::HandleChestContentsChanged);
	// 登记当刻箱内食物按新鲜对账（此前在箱里放了多久无从追溯，
	// 与旧档食物按新鲜处理同口径；集成层若有存档新鲜度，
	// 登记后调 ImportChestFreshness 覆盖）
	ReconcileSet(ChestSets.Last(), Chest->GetSlots());
	EnsureTimerRunning();
}

void ULDFoodSpoilageComponent::UnregisterChest(ALDStorageChest* Chest)
{
	if (!Chest) return;
	Chest->OnChestContentsChanged.RemoveDynamic(
		this, &ULDFoodSpoilageComponent::HandleChestContentsChanged);
	for (int32 i = ChestSets.Num() - 1; i >= 0; --i)
	{
		if (ChestSets[i].Container.Get() == Chest) ChestSets.RemoveAt(i);
	}
	StopTimerIfIdle();
}

float ULDFoodSpoilageComponent::GetChestSlotFreshness(
	ALDStorageChest* Chest, int32 SlotIndex) const
{
	const FTrackedSlots* Set = FindChestSet(Chest);
	return (Set && Set->Freshness.IsValidIndex(SlotIndex))
		? Set->Freshness[SlotIndex] : -1.f;
}

void ULDFoodSpoilageComponent::SetChestSlotFreshness(
	ALDStorageChest* Chest, int32 SlotIndex, float Freshness)
{
	if (!Chest) return;
	if (!FindChestSet(Chest)) RegisterChest(Chest); // 未登记先登记再写
	FTrackedSlots* Set = FindChestSet(Chest);
	if (!Set) return;
	const TArray<FLDItemStack> Slots = Chest->GetSlots();
	if (!Slots.IsValidIndex(SlotIndex)) return;
	ReconcileSet(*Set, Slots);
	if (!Set->Freshness.IsValidIndex(SlotIndex)) return;
	const FName ItemId = Slots[SlotIndex].ItemId;
	if (Slots[SlotIndex].IsEmpty() || !IsPerishable(ItemId)) return;
	const ELDFoodFreshnessBand OldBand = BandForFreshness(Set->Freshness[SlotIndex]);
	Set->Freshness[SlotIndex] = FMath::Clamp(Freshness, 0.f, 100.f);
	const ELDFoodFreshnessBand NewBand = BandForFreshness(Set->Freshness[SlotIndex]);
	if (NewBand != OldBand)
	{
		OnFreshnessBandChanged.Broadcast(Chest, SlotIndex, ItemId, OldBand, NewBand);
	}
	EnsureTimerRunning();
}

// ---- 伙伴犬鞍袋登记与格新鲜度 ----

void ULDFoodSpoilageComponent::RegisterSaddlebag(ULDDogGearComponent* Gear)
{
	if (!Gear) return;
	if (SaddlebagGear.Get() == Gear)
	{
		NormalizeSaddlebagFreshness(Gear); // 重复登记幂等，只补归一化
		EnsureTimerRunning();
		return;
	}
	// 换犬：先解旧绑（全图一只，正常不会换，防测试关卡多犬串绑）
	if (ULDDogGearComponent* Old = SaddlebagGear.Get())
	{
		Old->OnDogStorageChanged.RemoveDynamic(
			this, &ULDFoodSpoilageComponent::HandleSaddlebagStorageChanged);
	}
	SaddlebagGear = Gear;
	Gear->OnDogStorageChanged.AddUniqueDynamic(
		this, &ULDFoodSpoilageComponent::HandleSaddlebagStorageChanged);
	// 登记当刻归一化：此前存入未追踪的易腐物按新鲜计
	// （与旧档食物、箱子登记同口径；存档新鲜度由犬装备
	// ImportState 已精确恢复，归一化不覆盖有值格）
	NormalizeSaddlebagFreshness(Gear);
	EnsureTimerRunning();
}

void ULDFoodSpoilageComponent::UnregisterSaddlebag(ULDDogGearComponent* Gear)
{
	if (!Gear || SaddlebagGear.Get() != Gear) return;
	Gear->OnDogStorageChanged.RemoveDynamic(
		this, &ULDFoodSpoilageComponent::HandleSaddlebagStorageChanged);
	SaddlebagGear.Reset();
	StopTimerIfIdle();
}

float ULDFoodSpoilageComponent::GetSaddlebagSlotFreshness(
	ULDDogGearComponent* Gear, int32 SlotIndex) const
{
	return Gear ? Gear->GetStorageSlotFreshness(SlotIndex) : -1.f;
}

ELDFoodFreshnessBand ULDFoodSpoilageComponent::GetSaddlebagSlotBand(
	ULDDogGearComponent* Gear, int32 SlotIndex) const
{
	return BandForFreshness(GetSaddlebagSlotFreshness(Gear, SlotIndex));
}

void ULDFoodSpoilageComponent::NormalizeSaddlebagFreshness(
	ULDDogGearComponent* Gear)
{
	if (!Gear) return;
	const TArray<FLDItemStack> Slots = Gear->GetStorageSlots();
	for (int32 i = 0; i < Slots.Num(); ++i)
	{
		const float Current = Gear->GetStorageSlotFreshness(i);
		if (Slots[i].IsEmpty() || !IsPerishable(Slots[i].ItemId))
		{
			if (Current >= 0.f) Gear->SetStorageSlotFreshness(i, -1.f);
		}
		else if (Current < 0.f)
		{
			Gear->SetStorageSlotFreshness(i, 100.f); // 未追踪按新鲜
		}
	}
}

bool ULDFoodSpoilageComponent::AdvanceSaddlebag(
	ULDDogGearComponent* Gear, float GameHours)
{
	if (!Gear || GameHours <= 0.f) return false;
	NormalizeSaddlebagFreshness(Gear);
	// 先算后广播（同 AdvanceSet：监听方可能改鞍袋，防重入）
	struct FBandChange { int32 Slot; FName ItemId; ELDFoodFreshnessBand Old; ELDFoodFreshnessBand New; };
	TArray<FBandChange> Changes;
	const TArray<FLDItemStack> Slots = Gear->GetStorageSlots();
	for (int32 i = 0; i < Slots.Num(); ++i)
	{
		const float Current = Gear->GetStorageSlotFreshness(i);
		if (Current < 0.f || Slots[i].IsEmpty()) continue;
		const float Decay = GetDecayPerGameHour(Slots[i].ItemId)
			* GameHours * SaddlebagRateScale;
		if (Decay <= 0.f) continue;
		const ELDFoodFreshnessBand OldBand = BandForFreshness(Current);
		const float Next = FMath::Clamp(Current - Decay, 0.f, 100.f);
		Gear->SetStorageSlotFreshness(i, Next);
		const ELDFoodFreshnessBand NewBand = BandForFreshness(Next);
		if (NewBand != OldBand)
		{
			Changes.Add({ i, Slots[i].ItemId, OldBand, NewBand });
		}
	}
	for (const FBandChange& Change : Changes)
	{
		// Container = 犬 Actor，鞍袋面板据此与背包/储物箱区分
		OnFreshnessBandChanged.Broadcast(
			Gear->GetOwner(), Change.Slot, Change.ItemId,
			Change.Old, Change.New);
	}
	return Changes.Num() > 0;
}

// ---- 腐败优先扣除（堆肥投料用）----

namespace
{
	// 候选格排序键：无耐久优先、新鲜度升序（未追踪 -1 按新鲜
	// 100 排最后）、同新鲜度靠后格优先。背包格数 40 量级，
	// 每次投料现算现排开销可忽略，不缓存（缓存会与对账漂移）。
	struct FOldestFirstCandidate
	{
		int32 SlotIndex = INDEX_NONE;
		bool bHasDurability = false;
		float EffectiveFreshness = 100.f;
	};
} // namespace

int32 ULDFoodSpoilageComponent::FindMostSpoiledBackpackSlot(FName ItemId)
{
	ULDInventoryComponent* Inventory = ResolveInventory();
	if (!Inventory || ItemId.IsNone()) return INDEX_NONE;
	ReconcileBackpack(); // 先对齐平行数组再查，防格子已变新鲜度未跟
	const TArray<FLDItemStack> Slots = Inventory->GetSlots();
	int32 Best = INDEX_NONE;
	FOldestFirstCandidate BestKey;
	for (int32 i = 0; i < Slots.Num(); ++i)
	{
		if (Slots[i].IsEmpty() || Slots[i].ItemId != ItemId) continue;
		FOldestFirstCandidate Key;
		Key.SlotIndex = i;
		Key.bHasDurability = Slots[i].HasDurability();
		const float Freshness = GetSlotFreshness(i);
		Key.EffectiveFreshness = Freshness < 0.f
			? 100.f : FMath::Clamp(Freshness, 0.f, 100.f);
		if (Best == INDEX_NONE
			|| (Key.bHasDurability != BestKey.bHasDurability
				? !Key.bHasDurability
				: (Key.EffectiveFreshness != BestKey.EffectiveFreshness
					? Key.EffectiveFreshness < BestKey.EffectiveFreshness
					: Key.SlotIndex > BestKey.SlotIndex)))
		{
			Best = i;
			BestKey = Key;
		}
	}
	return Best;
}

bool ULDFoodSpoilageComponent::ConsumeOldestFirst(FName ItemId, int32 Count)
{
	if (Count <= 0) return true; // 同 RemoveItem 口径
	ULDInventoryComponent* Inventory = ResolveInventory();
	if (!Inventory || ItemId.IsNone()) return false;
	ReconcileBackpack();
	const TArray<FLDItemStack> Slots = Inventory->GetSlots();
	TArray<FOldestFirstCandidate> Candidates;
	int32 Total = 0;
	for (int32 i = 0; i < Slots.Num(); ++i)
	{
		if (Slots[i].IsEmpty() || Slots[i].ItemId != ItemId) continue;
		Total += Slots[i].Count;
		FOldestFirstCandidate Key;
		Key.SlotIndex = i;
		Key.bHasDurability = Slots[i].HasDurability();
		const float Freshness = GetSlotFreshness(i);
		Key.EffectiveFreshness = Freshness < 0.f
			? 100.f : FMath::Clamp(Freshness, 0.f, 100.f);
		Candidates.Add(Key);
	}
	if (Total < Count) return false; // 原子：不足不扣任何，同 RemoveItem
	Candidates.Sort([](const FOldestFirstCandidate& A,
		const FOldestFirstCandidate& B)
	{
		if (A.bHasDurability != B.bHasDurability) return !A.bHasDurability;
		if (A.EffectiveFreshness != B.EffectiveFreshness)
		{
			return A.EffectiveFreshness < B.EffectiveFreshness;
		}
		return A.SlotIndex > B.SlotIndex; // 同新鲜度扣后排，保快捷栏靠前堆
	});
	int32 Remaining = Count;
	for (const FOldestFirstCandidate& Candidate : Candidates)
	{
		if (Remaining <= 0) break;
		// 逐格扣前复核当刻格子：RemoveFromSlot 内的溢出补入可能
		// 改动后续格（补入只会增件/填空格，候选格不会被抽走，
		// 此为防御性复核，保证扣的仍是同 Id）
		const TArray<FLDItemStack> Current = Inventory->GetSlots();
		if (!Current.IsValidIndex(Candidate.SlotIndex)
			|| Current[Candidate.SlotIndex].IsEmpty()
			|| Current[Candidate.SlotIndex].ItemId != ItemId)
		{
			continue;
		}
		const int32 Take = FMath::Min(Remaining,
			Current[Candidate.SlotIndex].Count);
		// RemoveFromSlot 广播变化委托触发对账：件数减少新鲜度
		// 不变、整格扣空新鲜度清 -1，剩余批次不被洗白也不串格
		Remaining -= Inventory->RemoveFromSlot(Candidate.SlotIndex, Take);
	}
	if (Remaining > 0)
	{
		// 正常单线程路径走不到（总数已预检、候选格只增不减）；
		// 兜底用 RemoveItem 补足，保证「返回 true 即扣满」不
		// 出现扣一半的中间态，补足部分的新鲜度顺序不保证
		return Inventory->RemoveItem(ItemId, Remaining);
	}
	return true;
}

// ---- 合并判定 ----

bool ULDFoodSpoilageComponent::CanMergeStacks(
	FName ItemId, float FreshnessA, float FreshnessB) const
{
	if (!IsPerishable(ItemId)) return true;
	// 未追踪（<0，旧档/新入包未对账）按新鲜档，与对账口径一致
	const ELDFoodFreshnessBand BandA = FreshnessA < 0.f
		? ELDFoodFreshnessBand::Fresh : BandForFreshness(FreshnessA);
	const ELDFoodFreshnessBand BandB = FreshnessB < 0.f
		? ELDFoodFreshnessBand::Fresh : BandForFreshness(FreshnessB);
	return BandA == BandB; // 跨档不合并：新鲜堆不被腐败堆污染
}

float ULDFoodSpoilageComponent::MergedFreshness(
	int32 CountA, float FreshnessA, int32 CountB, float FreshnessB)
{
	const float A = FreshnessA < 0.f ? 100.f : FMath::Clamp(FreshnessA, 0.f, 100.f);
	const float B = FreshnessB < 0.f ? 100.f : FMath::Clamp(FreshnessB, 0.f, 100.f);
	const int32 Total = FMath::Max(CountA, 0) + FMath::Max(CountB, 0);
	if (Total <= 0) return 100.f;
	return (A * FMath::Max(CountA, 0) + B * FMath::Max(CountB, 0)) / Total;
}

// ---- 食用结算修正 ----

FLDEatSpoilageResult ULDFoodSpoilageComponent::ResolveEating(
	FName ItemId, float Freshness) const
{
	FLDEatSpoilageResult Result;
	if (!IsPerishable(ItemId) || Freshness < 0.f)
	{
		return Result; // 不腐/未追踪：x1 无感染，旧食用路径无感
	}
	Result.Freshness = FMath::Clamp(Freshness, 0.f, 100.f);
	Result.Band = BandForFreshness(Result.Freshness);
	switch (Result.Band)
	{
	case ELDFoodFreshnessBand::Stale:
		Result.RestoreMultiplier = StaleRestoreMultiplier;
		Result.bInfectionTriggered = FMath::FRand() < StaleInfectionChance;
		Result.InfectionGain = Result.bInfectionTriggered ? StaleInfectionGain : 0.f;
		break;
	case ELDFoodFreshnessBand::Spoiled:
		Result.RestoreMultiplier = SpoiledRestoreMultiplier;
		Result.bInfectionTriggered = FMath::FRand() < SpoiledInfectionChance;
		Result.InfectionGain = Result.bInfectionTriggered ? SpoiledInfectionGain : 0.f;
		break;
	default: // Fresh
		break;
	}
	return Result;
}

FLDEatSpoilageResult ULDFoodSpoilageComponent::ResolveEatingInSlot(int32 SlotIndex) const
{
	// 物品 Id 取对账快照（与新鲜度数组同源，避免格子已变、
	// 新鲜度未对账时错配；正常流程变化委托已先对账）
	const FName ItemId = BackpackSet.SnapshotIds.IsValidIndex(SlotIndex)
		? BackpackSet.SnapshotIds[SlotIndex] : NAME_None;
	return ResolveEating(ItemId, GetSlotFreshness(SlotIndex));
}

float ULDFoodSpoilageComponent::ApplyEatingInfection(
	ULDInfectionComponent* Infection, const FLDEatSpoilageResult& Result) const
{
	if (!Infection || Result.InfectionGain <= 0.f) return 0.f;
	// 专属来源 SpoiledFood（2027-01-01 集成批尾部追加），
	// HUD/日志可区分「吃坏肚子」与环境感染。
	return Infection->AddInfection(Result.InfectionGain, ELDInfectionSource::SpoiledFood);
}

// ---- 结算驱动 ----

void ULDFoodSpoilageComponent::AdvanceSpoilage(float GameHours)
{
	if (GameHours <= 0.f) return;
	bool bBandChanged = false;
	if (ULDInventoryComponent* Inventory = ResolveInventory())
	{
		const TArray<FLDItemStack> Slots = Inventory->GetSlots();
		ReconcileSet(BackpackSet, Slots);
		bBandChanged |= AdvanceSet(BackpackSet, Slots, GameHours, 1.f);
	}
	for (int32 i = ChestSets.Num() - 1; i >= 0; --i)
	{
		ALDStorageChest* Chest = Cast<ALDStorageChest>(ChestSets[i].Container.Get());
		if (!Chest)
		{
			ChestSets.RemoveAt(i); // 箱子已销毁，清登记防数组只涨不缩
			continue;
		}
		const TArray<FLDItemStack> Slots = Chest->GetSlots();
		ReconcileSet(ChestSets[i], Slots);
		bBandChanged |= AdvanceSet(ChestSets[i], Slots, GameHours, ChestRateScale);
	}
	// 伙伴犬鞍袋：速率 x1（犬在户外非阴凉储藏，见头文件）；
	// 鞍袋损坏滞留的食物照样腐败（食物还在袋里，损坏只锁
	// 存入不保鲜），取出时保留已腐败状态不洗白。
	if (ULDDogGearComponent* Gear = SaddlebagGear.Get())
	{
		bBandChanged |= AdvanceSaddlebag(Gear, GameHours);
	}
	// 手动结算后同步时钟锚点，防定时器下一拍把同一段时长重复结算
	if (ALDDayNightCycle* Cycle = CachedDayNight.Get())
	{
		AnchorDayCount = Cycle->DayCount;
		AnchorTimeOfDay = Cycle->TimeOfDay;
		bClockAnchorValid = true;
	}
	if (bBandChanged)
	{
		// 仅档位跨越标脏（数值滑动不标，防每拍触发自动存；
		// 下一次任意标脏的自动存会带上最新新鲜度）
		ULDSaveSubsystem::MarkDirty(GetWorld());
	}
	StopTimerIfIdle();
}

void ULDFoodSpoilageComponent::NotifyLoaded()
{
	bClockAnchorValid = false; // 首拍只记锚点，离线/读档不补算
	ReconcileBackpack();
	for (FTrackedSlots& Set : ChestSets)
	{
		if (ALDStorageChest* Chest = Cast<ALDStorageChest>(Set.Container.Get()))
		{
			ReconcileSet(Set, Chest->GetSlots());
		}
	}
	// 鞍袋新鲜度已随犬装备 ImportState 恢复（旧档按新鲜），
	// 此处只归一化对齐，不补算离线时长（同既有口径）
	if (ULDDogGearComponent* Gear = SaddlebagGear.Get())
	{
		NormalizeSaddlebagFreshness(Gear);
	}
	EnsureTimerRunning();
}

void ULDFoodSpoilageComponent::SetDayNightCycle(ALDDayNightCycle* Cycle)
{
	CachedDayNight = Cycle;
}

void ULDFoodSpoilageComponent::SettlementTick()
{
	ALDDayNightCycle* Cycle = ResolveDayNight();
	if (!Cycle)
	{
		// 关卡无昼夜 Actor：只对账不结算（不崩、不假装推进），
		// 集成层摆好昼夜或调 SetDayNightCycle 后自动恢复
		ReconcileBackpack();
		return;
	}
	if (!bClockAnchorValid)
	{
		AnchorDayCount = Cycle->DayCount;
		AnchorTimeOfDay = Cycle->TimeOfDay;
		bClockAnchorValid = true;
		return; // 首拍只记锚点（新局/读档不补算）
	}
	const float ElapsedGameHours =
		(Cycle->DayCount - AnchorDayCount) * 24.f
		+ (Cycle->TimeOfDay - AnchorTimeOfDay);
	AnchorDayCount = Cycle->DayCount;
	AnchorTimeOfDay = Cycle->TimeOfDay;
	// 时钟倒退（读档落更早时刻/调试改时）不结算；正向跳变
	// （睡眠/调试快进）封顶补算，防食物一次烂光
	if (ElapsedGameHours <= 0.f) return;
	AdvanceSpoilage(FMath::Min(ElapsedGameHours, MaxCatchUpGameHours));
}

// ---- 存档数组接口 ----

TArray<float> ULDFoodSpoilageComponent::ExportBackpackFreshness() const
{
	return BackpackSet.Freshness;
}

void ULDFoodSpoilageComponent::ImportBackpackFreshness(const TArray<float>& Data)
{
	ULDInventoryComponent* Inventory = ResolveInventory();
	if (!Inventory) return;
	const TArray<FLDItemStack> Slots = Inventory->GetSlots();
	ReconcileSet(BackpackSet, Slots); // 先对齐长度/快照再覆盖数值
	for (int32 i = 0; i < Slots.Num() && i < BackpackSet.Freshness.Num(); ++i)
	{
		if (Slots[i].IsEmpty() || !IsPerishable(Slots[i].ItemId))
		{
			BackpackSet.Freshness[i] = -1.f;
		}
		else if (Data.IsValidIndex(i) && Data[i] >= 0.f)
		{
			BackpackSet.Freshness[i] = FMath::Clamp(Data[i], 0.f, 100.f);
		}
		// 存档无此格/为 -1（旧档）：保留对账给的新鲜值，不烂旧档食物
	}
	EnsureTimerRunning();
}

TArray<FLDChestFreshnessSaveData> ULDFoodSpoilageComponent::ExportChestFreshness() const
{
	TArray<FLDChestFreshnessSaveData> Out;
	for (const FTrackedSlots& Set : ChestSets)
	{
		const ALDStorageChest* Chest = Cast<ALDStorageChest>(Set.Container.Get());
		if (!Chest || Chest->ChestId.IsNone()) continue;
		FLDChestFreshnessSaveData Row;
		Row.ChestId = Chest->ChestId;
		Row.SlotFreshness = Set.Freshness;
		Out.Add(MoveTemp(Row));
	}
	return Out;
}

void ULDFoodSpoilageComponent::ImportChestFreshness(
	const TArray<FLDChestFreshnessSaveData>& Data)
{
	for (FTrackedSlots& Set : ChestSets)
	{
		ALDStorageChest* Chest = Cast<ALDStorageChest>(Set.Container.Get());
		if (!Chest) continue;
		const FLDChestFreshnessSaveData* Row = Data.FindByPredicate(
			[Chest](const FLDChestFreshnessSaveData& R) { return R.ChestId == Chest->ChestId; });
		if (!Row) continue; // 对不上号跳过（旧档/新箱子按新鲜处理）
		const TArray<FLDItemStack> Slots = Chest->GetSlots();
		ReconcileSet(Set, Slots);
		for (int32 i = 0; i < Slots.Num() && i < Set.Freshness.Num(); ++i)
		{
			if (Slots[i].IsEmpty() || !IsPerishable(Slots[i].ItemId))
			{
				Set.Freshness[i] = -1.f;
			}
			else if (Row->SlotFreshness.IsValidIndex(i) && Row->SlotFreshness[i] >= 0.f)
			{
				Set.Freshness[i] = FMath::Clamp(Row->SlotFreshness[i], 0.f, 100.f);
			}
		}
	}
	EnsureTimerRunning();
}

// ---- 内部 ----

ULDInventoryComponent* ULDFoodSpoilageComponent::ResolveInventory()
{
	if (ULDInventoryComponent* Inventory = CachedInventory.Get()) return Inventory;
	AActor* Owner = GetOwner();
	ULDInventoryComponent* Inventory = Owner
		? Owner->FindComponentByClass<ULDInventoryComponent>() : nullptr;
	if (Inventory)
	{
		CachedInventory = Inventory;
		Inventory->OnInventoryChanged.AddUniqueDynamic(
			this, &ULDFoodSpoilageComponent::HandleInventoryChanged);
	}
	return Inventory;
}

ALDDayNightCycle* ULDFoodSpoilageComponent::ResolveDayNight()
{
	if (ALDDayNightCycle* Cycle = CachedDayNight.Get()) return Cycle;
	if (!GetWorld()) return nullptr;
	TArray<AActor*> Found;
	UGameplayStatics::GetAllActorsOfClass(
		GetWorld(), ALDDayNightCycle::StaticClass(), Found);
	if (Found.Num() > 0)
	{
		CachedDayNight = Cast<ALDDayNightCycle>(Found[0]);
	}
	return CachedDayNight.Get();
}

ULDFoodSpoilageComponent::FTrackedSlots*
ULDFoodSpoilageComponent::FindChestSet(ALDStorageChest* Chest)
{
	if (!Chest) return nullptr;
	for (FTrackedSlots& Set : ChestSets)
	{
		if (Set.Container.Get() == Chest) return &Set;
	}
	return nullptr;
}

const ULDFoodSpoilageComponent::FTrackedSlots*
ULDFoodSpoilageComponent::FindChestSet(ALDStorageChest* Chest) const
{
	if (!Chest) return nullptr;
	for (const FTrackedSlots& Set : ChestSets)
	{
		if (Set.Container.Get() == Chest) return &Set;
	}
	return nullptr;
}

void ULDFoodSpoilageComponent::ReconcileSet(
	FTrackedSlots& Set, const TArray<FLDItemStack>& Slots)
{
	// 数组与格子等长对齐（格数变化保留已有值，新增补 -1）
	Set.Freshness.SetNum(Slots.Num());
	Set.SnapshotIds.SetNum(Slots.Num());
	Set.SnapshotCounts.SetNum(Slots.Num());
	for (int32 i = 0; i < Slots.Num(); ++i)
	{
		const FLDItemStack& Slot = Slots[i];
		if (Slot.IsEmpty() || !IsPerishable(Slot.ItemId))
		{
			Set.Freshness[i] = -1.f;
		}
		else if (Set.SnapshotIds[i] != Slot.ItemId)
		{
			// 新物品落入此格（采集/制作/拾取/互转入）：按新鲜计；
			// 互转件的真实新鲜度由集成层随后 Set*Freshness 精确交接
			Set.Freshness[i] = 100.f;
		}
		else if (Slot.Count > Set.SnapshotCounts[i])
		{
			// 同 Id 件数增加：新增件按新鲜 100 与原堆加权平均
			// （同档合并的近似口径；跨档合并本应被 CanMergeStacks
			// 拦下分堆，集成前此处是兜底近似，见 Docs）
			Set.Freshness[i] = MergedFreshness(
				Set.SnapshotCounts[i], Set.Freshness[i],
				Slot.Count - Set.SnapshotCounts[i], 100.f);
		}
		else if (Set.Freshness[i] < 0.f)
		{
			Set.Freshness[i] = 100.f; // 同物但未追踪（旧档）：按新鲜
		}
		// 件数减少/不变：新鲜度原样保留
		Set.SnapshotIds[i] = Slot.IsEmpty() ? NAME_None : Slot.ItemId;
		Set.SnapshotCounts[i] = Slot.IsEmpty() ? 0 : Slot.Count;
	}
}

void ULDFoodSpoilageComponent::ReconcileBackpack()
{
	if (ULDInventoryComponent* Inventory = ResolveInventory())
	{
		ReconcileSet(BackpackSet, Inventory->GetSlots());
	}
}

bool ULDFoodSpoilageComponent::AdvanceSet(FTrackedSlots& Set,
	const TArray<FLDItemStack>& Slots, float GameHours, float RateScale)
{
	// 先算后广播：监听方可能改背包/箱子，避免迭代中重入对账
	struct FBandChange { int32 Slot; FName ItemId; ELDFoodFreshnessBand Old; ELDFoodFreshnessBand New; };
	TArray<FBandChange> Changes;
	const int32 Num = FMath::Min(Slots.Num(), Set.Freshness.Num());
	for (int32 i = 0; i < Num; ++i)
	{
		if (Set.Freshness[i] < 0.f || Slots[i].IsEmpty()) continue;
		const float Decay = GetDecayPerGameHour(Slots[i].ItemId) * GameHours * RateScale;
		if (Decay <= 0.f) continue;
		const ELDFoodFreshnessBand OldBand = BandForFreshness(Set.Freshness[i]);
		Set.Freshness[i] = FMath::Clamp(Set.Freshness[i] - Decay, 0.f, 100.f);
		const ELDFoodFreshnessBand NewBand = BandForFreshness(Set.Freshness[i]);
		if (NewBand != OldBand)
		{
			Changes.Add({ i, Slots[i].ItemId, OldBand, NewBand });
		}
	}
	for (const FBandChange& Change : Changes)
	{
		OnFreshnessBandChanged.Broadcast(
			Set.Container.Get(), Change.Slot, Change.ItemId, Change.Old, Change.New);
	}
	return Changes.Num() > 0;
}

bool ULDFoodSpoilageComponent::HasAnyPerishable() const
{
	// 只认新鲜度 >0 的易腐物：已烂到 0 的食物不再变化，
	// 不值得为它常驻定时器（新食物入包会经变化委托重新启表）
	for (float Freshness : BackpackSet.Freshness)
	{
		if (Freshness > 0.f) return true;
	}
	for (const FTrackedSlots& Set : ChestSets)
	{
		for (float Freshness : Set.Freshness)
		{
			if (Freshness > 0.f) return true;
		}
	}
	if (const ULDDogGearComponent* Gear = SaddlebagGear.Get())
	{
		for (float Freshness : Gear->GetStorageFreshness())
		{
			if (Freshness > 0.f) return true;
		}
	}
	return false;
}

void ULDFoodSpoilageComponent::EnsureTimerRunning()
{
	UWorld* World = GetWorld();
	if (!World || !HasAnyPerishable()) return;
	if (!World->GetTimerManager().IsTimerActive(SettlementTimerHandle))
	{
		World->GetTimerManager().SetTimer(SettlementTimerHandle, this,
			&ULDFoodSpoilageComponent::SettlementTick,
			FMath::Max(SettlementIntervalSeconds, 1.f), true);
	}
}

void ULDFoodSpoilageComponent::StopTimerIfIdle()
{
	if (HasAnyPerishable()) return;
	if (UWorld* World = GetWorld())
	{
		World->GetTimerManager().ClearTimer(SettlementTimerHandle);
	}
	// 停表后锚点作废：下次有易腐物启表时首拍只记锚点，
	// 不把无食物期间的时长补算到新食物头上
	bClockAnchorValid = false;
}

void ULDFoodSpoilageComponent::HandleInventoryChanged()
{
	ReconcileBackpack();
	EnsureTimerRunning();
	StopTimerIfIdle();
}

void ULDFoodSpoilageComponent::HandleChestContentsChanged(ALDStorageChest* Chest)
{
	if (FTrackedSlots* Set = FindChestSet(Chest))
	{
		ReconcileSet(*Set, Chest->GetSlots());
	}
	EnsureTimerRunning();
	StopTimerIfIdle();
}

void ULDFoodSpoilageComponent::HandleSaddlebagStorageChanged()
{
	// 鞍袋存取/容量变化：归一化新落格新鲜度并按需启停表
	// （精确交接值已由存取口写入，归一化只补未追踪格）
	if (ULDDogGearComponent* Gear = SaddlebagGear.Get())
	{
		NormalizeSaddlebagFreshness(Gear);
	}
	EnsureTimerRunning();
	StopTimerIfIdle();
}

#include "Systems/LDInventoryComponent.h"
#include "GameFramework/Actor.h"
#include "Systems/LDSaveGameEx.h"
#include "Systems/LDSaveSubsystem.h"
#include "LDSurvivalComponent.h"
#include "Systems/LDInfectionComponent.h"
#include "Systems/LDWoundComponent.h"
#include "Systems/LDFoodSpoilageComponent.h"
#include "Systems/LDMealBuffComponent.h"
#include "World/LDRadiationZone.h" // 抗辐射片降辐射（静态共享口）
#include "Systems/LDAmmoCoatingComponent.h" // 涂层剂使用分发
#include "Combat/LDCombatComponent.h" // 当前武器槽/拉弓守卫（涂覆）
#include "Combat/LDWeaponBase.h" // 换弹守卫（涂覆）

namespace
{
// 丢弃耐久待交接表：DiscardFromSlot 广播 OnItemDiscarded 前登记、
// 广播后清除未领取项；掉落物在广播同步期间领取。进程内静态即可
// （单玩家、同步广播，无跨帧状态，不进存档）。
TArray<TPair<FName, float>>& PendingDiscardedDurabilities()
{
	static TArray<TPair<FName, float>> Pending;
	return Pending;
}
} // namespace

ULDInventoryComponent::ULDInventoryComponent()
{
	PrimaryComponentTick.bCanEverTick = false; // 事件驱动，不轮询
}

void ULDInventoryComponent::BeginPlay()
{
	Super::BeginPlay();
	EnsureInitialized();
}

void ULDInventoryComponent::EnsureInitialized()
{
	if (Slots.Num() > SlotCount)
	{
		// 格数调小：截断的非空格转溢出暂存（带耐久走 Stacks），不静默丢物。
		for (int32 i = SlotCount; i < Slots.Num(); ++i)
		{
			if (!Slots[i].IsEmpty()) PendingOverflowStacks.Add(Slots[i]);
		}
	}
	if (Slots.Num() != SlotCount) Slots.SetNum(SlotCount);
	if (HotbarSlots.Num() != HotbarCount)
	{
		// 格数变化保留前 N 个绑定，新增格填 -1，不整表清空。
		const TArray<int32> OldHotbar = HotbarSlots;
		HotbarSlots.Init(-1, HotbarCount);
		for (int32 i = 0; i < FMath::Min(OldHotbar.Num(), HotbarCount); ++i)
		{
			HotbarSlots[i] = (OldHotbar[i] >= 0 && OldHotbar[i] < SlotCount) ? OldHotbar[i] : -1;
		}
	}
	SelectedHotbar = FMath::Clamp(SelectedHotbar, 0, FMath::Max(0, HotbarCount - 1));
}

void ULDInventoryComponent::RecalcWeight()
{
	float W = 0.f;
	for (const FLDItemStack& S : Slots)
	{
		if (S.IsEmpty()) continue;
		if (const FLDItemDef* Def = LDItems::FindDef(S.ItemId, ItemTable))
		{
			W += Def->Weight * S.Count;
		}
	}
	if (!FMath::IsNearlyEqual(W, CachedWeight))
	{
		CachedWeight = W;
		OnWeightChanged.Broadcast(CachedWeight, MaxWeight);
	}
}

bool ULDInventoryComponent::ExtractAllItemsForDeathCache(
	TArray<FLDItemStack>& OutItems)
{
	EnsureInitialized();
	OutItems.Reset();
	for (const FLDItemStack& Slot : Slots)
	{
		if (!Slot.IsEmpty()) OutItems.Add(Slot);
	}
	// 溢出暂存同属玩家物品：一并入遗物包（普通暂存转堆叠、
	// 带耐久暂存原样），清零防清包后自动补回造成复制/假清包。
	for (const FLDItemAmount& Amount : PendingOverflow)
	{
		if (!Amount.ItemId.IsNone() && Amount.Count > 0)
		{
			FLDItemStack Stack;
			Stack.ItemId = Amount.ItemId;
			Stack.Count = Amount.Count;
			OutItems.Add(Stack);
		}
	}
	for (const FLDItemStack& Stack : PendingOverflowStacks)
	{
		if (!Stack.IsEmpty()) OutItems.Add(Stack);
	}
	if (OutItems.IsEmpty()) return false;
	for (FLDItemStack& Slot : Slots) Slot = FLDItemStack();
	for (int32& Bound : HotbarSlots) Bound = -1; // 快捷栏绑定同步清理
	PendingOverflow.Reset();
	PendingOverflowStacks.Reset();
	NotifyChanged(NAME_None, 0); // 重算负重+广播+标脏
	OnHotbarChanged.Broadcast(SelectedHotbar);
	return true;
}

void ULDInventoryComponent::NotifyChanged(FName ItemId, int32 Delta)
{
	RecalcWeight();
	OnInventoryChanged.Broadcast();
	if (Delta > 0) OnItemAdded.Broadcast(ItemId, Delta);
	else if (Delta < 0) OnItemRemoved.Broadcast(ItemId, -Delta);
	ULDSaveSubsystem::MarkDirty(GetWorld());
}

ULDFoodSpoilageComponent* ULDInventoryComponent::ResolveSpoilage() const
{
	AActor* Owner = GetOwner();
	return Owner ? Owner->FindComponentByClass<ULDFoodSpoilageComponent>() : nullptr;
}

int32 ULDInventoryComponent::CapacityFor(FName ItemId) const
{
	// 普通入包（采集/制作/拾取）入包件按新鲜 100 计
	return CapacityForWithFreshness(ItemId, 100.f);
}

int32 ULDInventoryComponent::CapacityForWithFreshness(
	FName ItemId, float IncomingFreshness) const
{
	const FLDItemDef* Def = LDItems::FindDef(ItemId, ItemTable);
	if (!Def) return 0;
	ULDFoodSpoilageComponent* Spoilage = ResolveSpoilage();
	int32 Space = 0;
	for (int32 i = 0; i < Slots.Num(); ++i)
	{
		const FLDItemStack& S = Slots[i];
		if (S.IsEmpty()) Space += Def->MaxStack;
		// 带耐久单件格不接受并入（不同耐久不合并），其剩余堆叠空间不计；
		// 易腐食物跨新鲜度档不合并（新鲜堆不被腐败堆污染），
		// 跨档堆叠余量同样不计，与 AddItemWithFreshness 同判定
		else if (S.ItemId == ItemId && !S.HasDurability()
			&& (!Spoilage || Spoilage->CanMergeStacks(
				ItemId, Spoilage->GetSlotFreshness(i), IncomingFreshness)))
			Space += FMath::Max(0, Def->MaxStack - S.Count);
	}
	if (Def->Weight > KINDA_SMALL_NUMBER)
	{
		const int32 ByWeight = FMath::FloorToInt(FMath::Max(0.f, MaxWeight - CachedWeight) / Def->Weight);
		Space = FMath::Min(Space, ByWeight);
	}
	return Space;
}

int32 ULDInventoryComponent::AddItem(FName ItemId, int32 Count)
{
	return AddItemWithFreshness(ItemId, Count, 100.f);
}

int32 ULDInventoryComponent::AddItemWithFreshness(
	FName ItemId, int32 Count, float IncomingFreshness)
{
	if (Count <= 0) return 0;
	EnsureInitialized();
	const FLDItemDef* Def = LDItems::FindDef(ItemId, ItemTable);
	if (!Def) return Count; // 未知物品拒绝入包
	ULDFoodSpoilageComponent* Spoilage = ResolveSpoilage();
	int32 Remaining = FMath::Min(Count,
		CapacityForWithFreshness(ItemId, IncomingFreshness));
	const int32 ToAdd = Remaining;
	// 先填已有堆叠（易腐食物只填同新鲜度档堆叠，跨档另开
	// 新格；落格新鲜度由腐败组件对账近似、互转交接精确修正）
	for (int32 i = 0; i < Slots.Num(); ++i)
	{
		FLDItemStack& S = Slots[i];
		if (Remaining <= 0) break;
		if (!S.IsEmpty() && S.ItemId == ItemId && !S.HasDurability()
			&& S.Count < Def->MaxStack
			&& (!Spoilage || Spoilage->CanMergeStacks(
				ItemId, Spoilage->GetSlotFreshness(i), IncomingFreshness)))
		{
			const int32 Add = FMath::Min(Remaining, Def->MaxStack - S.Count);
			S.Count += Add; Remaining -= Add;
		}
	}
	// 再开新格
	for (FLDItemStack& S : Slots)
	{
		if (Remaining <= 0) break;
		if (S.IsEmpty())
		{
			const int32 Add = FMath::Min(Remaining, Def->MaxStack);
			S.ItemId = ItemId; S.Count = Add; S.Durability = -1.f; Remaining -= Add;
		}
	}
	if (ToAdd > 0) NotifyChanged(ItemId, ToAdd);
	return Count - ToAdd;
}

bool ULDInventoryComponent::RemoveItem(FName ItemId, int32 Count)
{
	if (Count <= 0) return true;
	if (CountItem(ItemId) < Count) return false;
	int32 Remaining = Count;
	// 两趟从后往前扣（保住快捷栏靠前堆叠的稳定性）：先扣无耐久
	// 堆叠，带耐久单件最后才动——制作/通用扣除不该先吃掉一件
	// 有耐久记录的旧护甲；按格穿戴走 TakeOneFromSlot 不经这里。
	for (int32 Pass = 0; Pass < 2 && Remaining > 0; ++Pass)
	{
		for (int32 i = Slots.Num() - 1; i >= 0 && Remaining > 0; --i)
		{
			FLDItemStack& S = Slots[i];
			if (S.IsEmpty() || S.ItemId != ItemId) continue;
			if ((Pass == 0) == S.HasDurability()) continue;
			const int32 Take = FMath::Min(Remaining, S.Count);
			S.Count -= Take; Remaining -= Take;
			if (S.Count <= 0) S.Clear();
		}
	}
	NotifyChanged(ItemId, -Count);
	TryFlushOverflow();
	return true;
}

int32 ULDInventoryComponent::CountItem(FName ItemId) const
{
	int32 Total = 0;
	for (const FLDItemStack& S : Slots)
	{
		if (!S.IsEmpty() && S.ItemId == ItemId) Total += S.Count;
	}
	return Total;
}

bool ULDInventoryComponent::HasItems(const TArray<FLDItemAmount>& Costs) const
{
	// 同种物品在清单里出现多次时先合并再比，避免逐项够、合计不够的误判
	TMap<FName, int32> Need;
	for (const FLDItemAmount& C : Costs) Need.FindOrAdd(C.ItemId) += C.Count;
	for (const auto& Pair : Need)
	{
		if (CountItem(Pair.Key) < Pair.Value) return false;
	}
	return true;
}

bool ULDInventoryComponent::ConsumeItems(const TArray<FLDItemAmount>& Costs)
{
	if (!HasItems(Costs)) return false;
	for (const FLDItemAmount& C : Costs) RemoveItem(C.ItemId, C.Count);
	return true;
}

void ULDInventoryComponent::GrantItems(const TArray<FLDItemAmount>& Items)
{
	for (const FLDItemAmount& It : Items)
	{
		int32 Remaining = It.Count;
		// 丢弃生成失败返还：待交接耐久只在丢弃广播同步期间存在，
		// 此时同 Id 返还 1 件即刚丢的那件，带回原耐久入包/暂存，
		// 不因地面生成失败把耐久刷满。广播外待交接表恒空，无影响。
		float DiscardedDurability = -1.f;
		if (Remaining > 0 && ClaimDiscardedDurability(It.ItemId, DiscardedDurability))
		{
			GrantItemWithDurability(It.ItemId, DiscardedDurability);
			Remaining -= 1;
		}
		if (Remaining > 0)
		{
			const int32 Leftover = AddItem(It.ItemId, Remaining);
			if (Leftover > 0) PendingOverflow.Add(FLDItemAmount(It.ItemId, Leftover));
		}
	}
}

bool ULDInventoryComponent::AddItemWithDurability(FName ItemId, float Durability)
{
	if (Durability < 0.f) return AddItem(ItemId, 1) == 0; // 无耐久概念走普通入包
	if (Durability == 0.f) return false; // 已损坏件不入包（损坏即消失口径）
	EnsureInitialized();
	const FLDItemDef* Def = LDItems::FindDef(ItemId, ItemTable);
	if (!Def) return false; // 未知物品拒绝入包（同 AddItem）
	// 负重双限之一：单件重量会超上限则装不下（与 CapacityFor 同口径）
	if (Def->Weight > KINDA_SMALL_NUMBER
		&& CachedWeight + Def->Weight > MaxWeight + KINDA_SMALL_NUMBER)
	{
		return false;
	}
	for (FLDItemStack& S : Slots)
	{
		if (!S.IsEmpty()) continue;
		// 独占空格、恒 1 件：不同耐久永不合并，也不并入已有堆叠
		S.ItemId = ItemId;
		S.Count = 1;
		S.Durability = Durability;
		NotifyChanged(ItemId, 1);
		return true;
	}
	return false; // 无空格
}

bool ULDInventoryComponent::GrantItemWithDurability(FName ItemId, float Durability)
{
	if (Durability <= 0.f) return false; // 损坏/无耐久不走带耐久返还
	if (AddItemWithDurability(ItemId, Durability)) return true;
	// 背包满/超重：带耐久暂存（随存档落盘），腾空 TryFlushOverflow 补发
	FLDItemStack Queued;
	Queued.ItemId = ItemId;
	Queued.Count = 1;
	Queued.Durability = Durability;
	PendingOverflowStacks.Add(Queued);
	ULDSaveSubsystem::MarkDirty(GetWorld()); // 暂存进存档，变化须标脏
	return false;
}

bool ULDInventoryComponent::TakeOneFromSlot(int32 SlotIndex, FName& OutItemId, float& OutDurability)
{
	EnsureInitialized();
	OutItemId = NAME_None;
	OutDurability = -1.f;
	if (!Slots.IsValidIndex(SlotIndex) || Slots[SlotIndex].IsEmpty()) return false;
	FLDItemStack& S = Slots[SlotIndex];
	OutItemId = S.ItemId;
	// 整格只有这一件时耐久随件取出；脏数据 Count>1 时耐久留在
	// 原格、取出件按无耐久（防复制耐久，见头文件注释）
	if (S.Count == 1) OutDurability = S.Durability;
	S.Count -= 1;
	if (S.Count <= 0) S.Clear();
	NotifyChanged(OutItemId, -1);
	TryFlushOverflow(); // 腾出格子后溢出（含带耐久暂存）可补入
	return true;
}

bool ULDInventoryComponent::ClaimDiscardedDurability(FName ItemId, float& OutDurability)
{
	TArray<TPair<FName, float>>& Pending = PendingDiscardedDurabilities();
	for (int32 i = 0; i < Pending.Num(); ++i)
	{
		if (Pending[i].Key == ItemId)
		{
			OutDurability = Pending[i].Value;
			Pending.RemoveAt(i);
			return true;
		}
	}
	return false;
}

void ULDInventoryComponent::TryFlushOverflow()
{
	// 带耐久单件先补（独占空格，晚补可能被普通堆叠占满空格）
	for (int32 i = PendingOverflowStacks.Num() - 1; i >= 0; --i)
	{
		const FLDItemStack Queued = PendingOverflowStacks[i];
		if (AddItemWithDurability(Queued.ItemId, Queued.Durability))
		{
			PendingOverflowStacks.RemoveAt(i);
		}
	}
	for (int32 i = PendingOverflow.Num() - 1; i >= 0; --i)
	{
		const int32 Leftover = AddItem(PendingOverflow[i].ItemId, PendingOverflow[i].Count);
		if (Leftover <= 0) PendingOverflow.RemoveAt(i);
		else PendingOverflow[i].Count = Leftover;
	}
}

// ---- 快捷栏 ----

bool ULDInventoryComponent::BindHotbar(int32 HotbarIndex, int32 SlotIndex)
{
	EnsureInitialized();
	if (!HotbarSlots.IsValidIndex(HotbarIndex)) return false;
	if (SlotIndex != -1 && !Slots.IsValidIndex(SlotIndex)) return false;
	HotbarSlots[HotbarIndex] = SlotIndex;
	OnHotbarChanged.Broadcast(SelectedHotbar);
	ULDSaveSubsystem::MarkDirty(GetWorld());
	return true;
}

void ULDInventoryComponent::SelectHotbar(int32 HotbarIndex)
{
	EnsureInitialized();
	if (!HotbarSlots.IsValidIndex(HotbarIndex) || HotbarIndex == SelectedHotbar) return;
	SelectedHotbar = HotbarIndex;
	OnHotbarChanged.Broadcast(SelectedHotbar);
	ULDSaveSubsystem::MarkDirty(GetWorld()); // 选中格进存档，变化须标脏
}

bool ULDInventoryComponent::SwapHotbarBindings(int32 HotbarIndexA, int32 HotbarIndexB)
{
	EnsureInitialized();
	if (HotbarIndexA == HotbarIndexB
		|| !HotbarSlots.IsValidIndex(HotbarIndexA)
		|| !HotbarSlots.IsValidIndex(HotbarIndexB))
	{
		return false;
	}
	Swap(HotbarSlots[HotbarIndexA], HotbarSlots[HotbarIndexB]);
	OnHotbarChanged.Broadcast(SelectedHotbar);
	ULDSaveSubsystem::MarkDirty(GetWorld()); // 绑定进存档，变化须标脏
	return true;
}

FLDItemStack ULDInventoryComponent::GetHotbarStack(int32 HotbarIndex) const
{
	if (!HotbarSlots.IsValidIndex(HotbarIndex)) return FLDItemStack();
	const int32 Slot = HotbarSlots[HotbarIndex];
	return Slots.IsValidIndex(Slot) ? Slots[Slot] : FLDItemStack();
}

int32 ULDInventoryComponent::GetHotbarBoundSlot(int32 HotbarIndex) const
{
	return HotbarSlots.IsValidIndex(HotbarIndex) ? HotbarSlots[HotbarIndex] : -1;
}

bool ULDInventoryComponent::UseItemInSlot(int32 SlotIndex)
{
	EnsureInitialized();
	LastUseFailureMessage.Reset();
	LastUseSuccessMessage.Reset();
	if (!Slots.IsValidIndex(SlotIndex) || Slots[SlotIndex].IsEmpty()) return false;
	const FName ItemId = Slots[SlotIndex].ItemId;
	const FLDItemDef* Def = LDItems::FindDef(ItemId, ItemTable);
	if (!Def || !Def->bUsableFromHotbar) return false;
	AActor* Owner = GetOwner();
	// 武器涂层剂分发（2027-01-01 涂层集成批）：不走食用
	// 结算，顺序不可换——先预检再扣物，避免扣了涂不上。
	// 守卫对齐既有攻击守卫：骑乘/滑索中（附着父级非空，
	// 主角无其它附着用途）拒绝、拉弓/换弹中拒绝（涂层是
	// 双手活）、当前槽无武器拒绝（不把涂层剂浪费在空槽）。
	// 失败原因写 LastUseFailureMessage 分因显示（背包状态
	// 行/快捷栏 Toast），成功写 LastUseSuccessMessage。
	if (ULDAmmoCoatingComponent* Coating = Owner
		? Owner->FindComponentByClass<ULDAmmoCoatingComponent>() : nullptr)
	{
		const ELDAmmoCoatingKind Kind = Coating->CoatingKindForItem(ItemId);
		if (Kind != ELDAmmoCoatingKind::None)
		{
			ULDCombatComponent* Combat = Owner->FindComponentByClass<ULDCombatComponent>();
			const int32 WeaponSlot = Combat ? Combat->CurrentSlot : -1;
			if (Owner->GetAttachParentActor())
			{
				LastUseFailureMessage = TEXT("骑乘/滑索中无法涂覆，先下来");
				return false;
			}
			if (!Combat || !Combat->GetCurrentWeapon())
			{
				LastUseFailureMessage = TEXT("当前槽没有武器，先装备武器再涂");
				return false;
			}
			if (Combat->IsCurrentWeaponCharging())
			{
				LastUseFailureMessage = TEXT("拉弓中无法涂覆，先松开攻击");
				return false;
			}
			if (Combat->GetCurrentWeapon()->bReloading)
			{
				LastUseFailureMessage = TEXT("换完弹再涂");
				return false;
			}
			FString Reason;
			if (!Coating->CanApplyCoating(Kind, WeaponSlot, Reason))
			{
				LastUseFailureMessage = Reason.IsEmpty()
					? FString(TEXT("当前无法涂覆")) : Reason;
				return false;
			}
			if (!ConsumeItems(Coating->GetCoatingCost(Kind)))
			{
				LastUseFailureMessage = TEXT("涂层剂不足，涂覆失败");
				return false;
			}
			if (!Coating->ApplyCoatingAfterConsume(Kind, WeaponSlot))
			{
				// 预检已过、扣物后仍失败只剩状态竞态：退回
				// 涂层剂不吞物，明确失败（防扣了涂不上）。
				GrantItems(Coating->GetCoatingCost(Kind));
				LastUseFailureMessage = TEXT("涂覆失败，涂层剂已退回");
				return false;
			}
			const FLDAmmoCoatingState State = Coating->GetCoatingState(WeaponSlot);
			LastUseSuccessMessage = FString::Printf(TEXT("已涂%s（%d 击）"),
				*ULDAmmoCoatingComponent::GetCoatingDisplayName(Kind).ToString(),
				State.RemainingCharges);
			return true;
		}
	}
	ULDSurvivalComponent* Survival = Owner ? Owner->FindComponentByClass<ULDSurvivalComponent>() : nullptr;
	if (!Survival) return false;
	ULDInfectionComponent* Infection = Owner->FindComponentByClass<ULDInfectionComponent>();
	ULDWoundComponent* Wound = Owner->FindComponentByClass<ULDWoundComponent>();
	ULDFoodSpoilageComponent* Spoilage = ResolveSpoilage();

	// 伤势预判（扣格前）：医疗物品先问伤势组件这一件用下去
	// 有没有疗效。Treated* 放行扣格后 TryTreat；NeedsSplint/
	// AlreadyRecovering 不消耗并留具体原因给 UI（背包状态行/
	// 快捷栏 Toast）；NoWound 时普通绷带仍可回血使用（既有
	// 逻辑无满血拦截，不新增），唯简易夹板 RestoreHealth=0
	// 无骨折时用掉等于白扔，拦截说明。预判在食用结算之前：
	// 被拦截时不掷腐败感染骰，互不误拦。
	const bool bWoundItem = Wound && Wound->IsWoundTreatmentItem(ItemId);
	bool bWoundTreatEffective = false;
	if (bWoundItem)
	{
		switch (Wound->PreviewTreat(ItemId))
		{
		case ELDWoundTreatResult::TreatedBleeding:
		case ELDWoundTreatResult::TreatedFracture:
		case ELDWoundTreatResult::TreatedBoth:
			bWoundTreatEffective = true;
			break;
		case ELDWoundTreatResult::NeedsSplint:
			LastUseFailureMessage = TEXT("骨折需要夹板固定，绷带绑不住");
			return false;
		case ELDWoundTreatResult::AlreadyRecovering:
			LastUseFailureMessage = TEXT("骨折已固定，正在恢复，不用再绑");
			return false;
		case ELDWoundTreatResult::NoWound:
			if (ItemId == TEXT("SimpleSplint"))
			{
				LastUseFailureMessage = TEXT("没有骨折，不需要夹板");
				return false;
			}
			break; // 绷带类：落回回血用途
		default:
			break; // WrongItem 不会发生（已判医疗物品），落回旧逻辑
		}
	}
	// 抗感染药无症状时不消耗（防误点浪费稀缺药剂），失败由 UI 播错误音。
	// 消毒绷带联合预判：它同时是止血用品，正在出血（伤势疗效
	// 有效）时即使感染为 0 也放行，扣格后止血与降感染各自
	// 结算；抗感染药剂无伤势疗效，保持感染 0 不消耗。
	if (Infection && Infection->IsAntiInfectionItem(ItemId)
		&& Infection->GetInfectionValue() <= 0.f
		&& !bWoundTreatEffective) return false;
	// 抗辐射片同口径：辐射为 0 时不消耗，失败由 UI 播错误音
	// （背包面板 PlayError；辐射值走辐射区静态共享口，
	// 无区在册也能查/降，不依赖关卡摆区）。
	const bool bAntiRadPill = (ItemId == TEXT("AntiRadPill"));
	if (bAntiRadPill && ALDRadiationZone::GetSharedRadiationValue() <= 0.f)
	{
		return false;
	}
	// 食用腐败结算（扣格前读该格新鲜度档；非易腐物返回
	// 倍率 1、感染 0 的空结果）：饱食按档打折、腐败档概率
	// 加感染；生肉/生鱼既有 EatRawFood 不动、与之叠加。
	const FLDEatSpoilageResult EatResult = Spoilage
		? Spoilage->ResolveEatingInSlot(SlotIndex) : FLDEatSpoilageResult();
	// 只扣指定格（旧实现按 ItemId 从后往前扣，可能扣到别的堆叠）
	Slots[SlotIndex].Count -= 1;
	if (Slots[SlotIndex].Count <= 0) Slots[SlotIndex].Clear();
	NotifyChanged(ItemId, -1);
	// 空罐回收（2027-01-01 空罐回收批，见 Docs/GlassJarUses.md）：
	// 玻璃罐装的罐头（罐装烤肉/腌蛋罐头）食用成功后返还空
	// GlassJar x1。挂点在扣格成功之后：上方所有预判拦截
	// （伤势/抗感染/抗辐射/涂层分发）与失败返回都不返罐，
	// 本函数无食用中途打断路径，扣格即食用成立（含腐败档
	// 吃坏，空罐是实物照返）。背包食用与快捷栏食用都汇合
	// 到本函数（UseSelectedHotbarItem 转调此处），只此一处
	// 返罐、不重复。返罐走既有 GrantItems 返还口径：先并入
	// 已有 GlassJar 堆叠、再开空格；满包/超重装不下进
	// PendingOverflow 暂存（随存档落盘、腾位 TryFlushOverflow
	// 自动补发），不吞罐、也不必为返罐拦截食用。顺序在
	// TryFlushOverflow 之前：吃掉该格最后一件腾出的空格优先
	// 给空罐（罐 0.4kg 轻于罐头 0.6~0.7kg，扣格后负重只降
	// 不升，腾格时必装得下）；堆叠未吃完未腾格且包满时空罐
	// 进暂存，文案如实区分。成功文案写 LastUseSuccessMessage，
	// 快捷栏 Toast 与背包状态行共用（同涂层剂口径）。
	if (ItemId == TEXT("CannedMeat") || ItemId == TEXT("PickledEgg"))
	{
		const bool bJarFitsNow = CapacityFor(TEXT("GlassJar")) >= 1;
		GrantItems({ FLDItemAmount(TEXT("GlassJar"), 1) });
		LastUseSuccessMessage = bJarFitsNow
			? FString(TEXT("空罐已回收：玻璃罐 x1"))
			: FString(TEXT("空罐已暂存，腾出空间后自动入包"));
	}
	TryFlushOverflow();
	if (Def->RestoreHealth > 0.f) Survival->Heal(Def->RestoreHealth);
	if (Def->RestoreFood > 0.f) Survival->Eat(Def->RestoreFood * EatResult.RestoreMultiplier);
	if (Def->RestoreWater > 0.f) Survival->Drink(Def->RestoreWater);
	if (bWoundTreatEffective)
	{
		Wound->TryTreat(ItemId);
	}
	if (Infection)
	{
		if (Infection->IsAntiInfectionItem(ItemId)) Infection->UseAntiInfectionItem(ItemId);
		else if (ItemId == TEXT("RawMeat") || ItemId == TEXT("RawFish")) Infection->EatRawFood();
	}
	if (Spoilage && EatResult.InfectionGain > 0.f)
	{
		Spoilage->ApplyEatingInfection(Infection, EatResult);
	}
	// 抗辐射片：降辐射值（量见辐射区 AntiRadPillReduceAmount）；
	// 辐射 != 感染，不动感染值。扣格已在上方完成并标脏，
	// 辐射值本身随存档 v16 RadiationData 落盘。
	if (bAntiRadPill)
	{
		ALDRadiationZone::ReduceSharedRadiation(
			ALDRadiationZone::AntiRadPillReduceAmount);
	}
	// 篝火餐食限时增益（草药茶暖胃/炖肉饱腹/鱼汤振奋）：即时
	// 回复已由上方物品表字段结算，这里只登记增益（非餐食无动作）。
	// 腐败档不触发增益（吃坏了还给暖胃增益说不通）；不新鲜
	// 照常触发。
	if (EatResult.Band != ELDFoodFreshnessBand::Spoiled)
	{
		if (ULDMealBuffComponent* MealBuff = Owner->FindComponentByClass<ULDMealBuffComponent>())
		{
			MealBuff->NotifyItemConsumed(ItemId);
		}
	}
	return true;
}

int32 ULDInventoryComponent::DiscardFromSlot(int32 SlotIndex, int32 Count)
{
	EnsureInitialized();
	if (Count <= 0 || !Slots.IsValidIndex(SlotIndex) || Slots[SlotIndex].IsEmpty())
	{
		return 0;
	}
	const FName ItemId = Slots[SlotIndex].ItemId;
	const FLDItemDef* Def = LDItems::FindDef(ItemId, ItemTable);
	if (Def && !Def->bDroppable) return 0; // 任务物品等不可丢弃
	const int32 Removed = FMath::Min(Count, Slots[SlotIndex].Count);
	// 整格丢完才交接耐久；脏数据 Count>Removed 时耐久留在原格，
	// 丢出件按无耐久，防同一耐久复制（正常带耐久格恒 1 件整格丢）
	const float DiscardedDurability =
		(Slots[SlotIndex].Count == Removed) ? Slots[SlotIndex].Durability : -1.f;
	Slots[SlotIndex].Count -= Removed;
	if (Slots[SlotIndex].Count <= 0) Slots[SlotIndex].Clear();
	NotifyChanged(ItemId, -Removed);
	TryFlushOverflow(); // 腾出空间后溢出物品可补入（同 RemoveItem 口径）
	// 背包状态落定后再广播：监听方（主角）据此在身前生成地面掉落物，
	// 带 ItemId+实际丢弃数；不可丢弃/空格在上面已返回 0，不会广播。
	// 带耐久时先登记待交接，掉落物在广播同步期间领取（合并进已有
	// 堆/新生成堆均可）；广播后仍未领取（生成失败已由 GrantItems
	// 返还带回，或无监听方）即清除，不串到下一次丢弃。
	if (DiscardedDurability >= 0.f)
	{
		PendingDiscardedDurabilities().Add(TPair<FName, float>(ItemId, DiscardedDurability));
	}
	OnItemDiscarded.Broadcast(ItemId, Removed);
	if (DiscardedDurability >= 0.f)
	{
		TArray<TPair<FName, float>>& Pending = PendingDiscardedDurabilities();
		for (int32 i = 0; i < Pending.Num(); ++i)
		{
			if (Pending[i].Key == ItemId && Pending[i].Value == DiscardedDurability)
			{
				Pending.RemoveAt(i);
				break;
			}
		}
	}
	return Removed;
}

int32 ULDInventoryComponent::RemoveFromSlot(int32 SlotIndex, int32 Count)
{
	EnsureInitialized();
	if (Count <= 0 || !Slots.IsValidIndex(SlotIndex) || Slots[SlotIndex].IsEmpty())
	{
		return 0;
	}
	const FName ItemId = Slots[SlotIndex].ItemId;
	const int32 Removed = FMath::Min(Count, Slots[SlotIndex].Count);
	Slots[SlotIndex].Count -= Removed;
	if (Slots[SlotIndex].Count <= 0) Slots[SlotIndex].Clear();
	NotifyChanged(ItemId, -Removed);
	TryFlushOverflow(); // 腾出空间后溢出物品可补入（同 RemoveItem 口径）
	return Removed;
}

int32 ULDInventoryComponent::SplitStack(int32 SlotIndex, int32 Amount)
{
	EnsureInitialized();
	if (!Slots.IsValidIndex(SlotIndex) || Slots[SlotIndex].IsEmpty())
	{
		return -1;
	}
	// 带耐久单件不可拆（恒 1 件，拆分会复制耐久）
	if (Slots[SlotIndex].HasDurability())
	{
		return -1;
	}
	// 源格至少留 1：Amount 须为正且严格小于源格数量
	if (Amount <= 0 || Amount >= Slots[SlotIndex].Count)
	{
		return -1;
	}
	const FName ItemId = Slots[SlotIndex].ItemId;
	const FLDItemDef* Def = LDItems::FindDef(ItemId, ItemTable);
	// 脏数据下源格可能超单格上限：拆出量不得超过上限，防新堆超堆叠
	if (Def && Amount > Def->MaxStack)
	{
		return -1;
	}
	int32 DestIndex = -1;
	for (int32 i = 0; i < Slots.Num(); ++i)
	{
		if (Slots[i].IsEmpty())
		{
			DestIndex = i;
			break;
		}
	}
	if (DestIndex < 0)
	{
		return -1; // 无空格：不改数据
	}
	// 校验全过才动数据。源格索引不变，HotbarSlots 里指向源格的
	// 绑定继续有效、不串格；目标空格若此前被显式绑过快捷栏，
	// 新堆经该绑定显形（同 AddItem 填空格口径），不另行改绑定。
	Slots[SlotIndex].Count -= Amount;
	Slots[DestIndex].ItemId = ItemId;
	Slots[DestIndex].Count = Amount;
	Slots[DestIndex].Durability = -1.f;
	// 总件数/负重不变：Delta 0 只广播刷新与标脏，不发增减事件；
	// 也未腾出容量，不调 TryFlushOverflow。
	NotifyChanged(ItemId, 0);
	return DestIndex;
}

bool ULDInventoryComponent::SortInventory()
{
	EnsureInitialized();

	// 整理后的一格 + 排序键 + 来源旧格（快捷栏绑定跟随靠它：
	// 旧格 -> 整理后同物品所在格，合并掉的堆指向合并主堆）。
	struct FSortEntry
	{
		FLDItemStack Stack;
		int32 CategoryRank = 6; // ELDItemCategory 枚举序，未知定义垫底（6）
		FString IdString;
		TArray<int32> SourceSlots; // 恒非空，首项为最早来源格
		float Freshness = -1.f; // 易腐物落格新鲜度（-1=无概念）
	};
	// 同种可堆叠的合并组（无耐久、有定义才进组）。易腐食物
	// 按新鲜度档分开成组（食物腐败集成批）：跨档整理不合并，
	// 新鲜堆不被腐败堆污染；组内记加权平均新鲜度落格写回。
	struct FMergeGroup
	{
		FName ItemId = NAME_None;
		int32 Total = 0;
		int32 MaxStack = 1;
		int32 CategoryRank = 6;
		TArray<int32> SourceSlots;
		float FreshnessSum = 0.f;
		int32 FreshnessCount = 0;
	};
	ULDFoodSpoilageComponent* Spoilage = ResolveSpoilage();

	TArray<FSortEntry> Entries;
	TArray<FMergeGroup> Groups;
	TMap<FString, int32> GroupByItem; // 键=Id|新鲜度档
	int32 NonEmptyCount = 0;
	for (int32 i = 0; i < Slots.Num(); ++i)
	{
		const FLDItemStack& S = Slots[i];
		if (S.IsEmpty()) continue;
		++NonEmptyCount;
		const FLDItemDef* Def = LDItems::FindDef(S.ItemId, ItemTable);
		const int32 Rank = Def ? static_cast<int32>(Def->Category) : 6;
		if (S.HasDurability() || !Def)
		{
			// 带耐久单件永不合并、保持独立格（耐久随件走）；
			// 未知定义不知单格上限，不合并、原样保留防吞脏数据。
			FSortEntry Entry;
			Entry.Stack = S;
			Entry.CategoryRank = Rank;
			Entry.IdString = S.ItemId.ToString();
			Entry.SourceSlots.Add(i);
			Entries.Add(Entry);
			continue;
		}
		const ELDFoodFreshnessBand SlotBand = Spoilage
			? Spoilage->GetSlotBand(i) : ELDFoodFreshnessBand::NotPerishable;
		const FString GroupKey = S.ItemId.ToString() + TEXT("|")
			+ FString::FromInt(static_cast<int32>(SlotBand));
		const float SlotFreshness = Spoilage ? Spoilage->GetSlotFreshness(i) : -1.f;
		if (const int32* GroupIndex = GroupByItem.Find(GroupKey))
		{
			FMergeGroup& Group = Groups[*GroupIndex];
			Group.Total += S.Count;
			Group.SourceSlots.Add(i);
			if (SlotFreshness >= 0.f)
			{
				Group.FreshnessSum += SlotFreshness * S.Count;
				Group.FreshnessCount += S.Count;
			}
		}
		else
		{
			FMergeGroup Group;
			Group.ItemId = S.ItemId;
			Group.Total = S.Count;
			Group.MaxStack = FMath::Max(1, Def->MaxStack);
			Group.CategoryRank = Rank;
			Group.SourceSlots.Add(i);
			if (SlotFreshness >= 0.f)
			{
				Group.FreshnessSum = SlotFreshness * S.Count;
				Group.FreshnessCount = S.Count;
			}
			GroupByItem.Add(GroupKey, Groups.Num());
			Groups.Add(Group);
		}
	}
	// 空包/单格无可整理：直接返回，不广播、不动绑定。
	if (NonEmptyCount <= 1) return false;

	// 合并组按单格上限重新分堆（满堆在前、余数堆在后由排序
	// 的数量降序保证）；每堆来源记全组旧格，绑定跟随取首堆。
	for (const FMergeGroup& Group : Groups)
	{
		int32 Remaining = Group.Total;
		while (Remaining > 0)
		{
			const int32 Chunk = FMath::Min(Remaining, Group.MaxStack);
			FSortEntry Entry;
			Entry.Stack.ItemId = Group.ItemId;
			Entry.Stack.Count = Chunk;
			Entry.Stack.Durability = -1.f;
			Entry.CategoryRank = Group.CategoryRank;
			Entry.IdString = Group.ItemId.ToString();
			Entry.SourceSlots = Group.SourceSlots;
			Entry.Freshness = Group.FreshnessCount > 0
				? Group.FreshnessSum / Group.FreshnessCount : -1.f;
			Entries.Add(Entry);
			Remaining -= Chunk;
		}
	}

	// 脏数据下单堆超上限、重新分堆后格数可能超过背包容量：
	// 整理拒绝执行、原样保留，绝不为整理丢物。
	if (Entries.Num() > Slots.Num()) return false;

	// 分类 -> 物品 Id -> 数量降序；同 Id 同数量时耐久高者靠前
	// （带耐久件之间），再以最早来源格定序，保证结果确定。
	Entries.Sort([](const FSortEntry& A, const FSortEntry& B)
	{
		if (A.CategoryRank != B.CategoryRank) return A.CategoryRank < B.CategoryRank;
		if (A.IdString != B.IdString) return A.IdString < B.IdString;
		if (A.Stack.Count != B.Stack.Count) return A.Stack.Count > B.Stack.Count;
		if (A.Stack.Durability != B.Stack.Durability)
		{
			return A.Stack.Durability > B.Stack.Durability;
		}
		return A.SourceSlots[0] < B.SourceSlots[0];
	});

	TArray<FLDItemStack> NewSlots;
	NewSlots.SetNum(Slots.Num()); // 默认空格，整理结果填前部、空格沉底
	for (int32 i = 0; i < Entries.Num(); ++i)
	{
		NewSlots[i] = Entries[i].Stack;
	}
	// 整理后与现状完全一致（已整齐）：不广播、不动绑定，返回 false。
	bool bSame = true;
	for (int32 i = 0; i < Slots.Num(); ++i)
	{
		if (NewSlots[i].ItemId != Slots[i].ItemId
			|| NewSlots[i].Count != Slots[i].Count
			|| NewSlots[i].Durability != Slots[i].Durability)
		{
			bSame = false;
			break;
		}
	}
	if (bSame) return false;

	// 旧格 -> 新格映射：非空格取同物品首个整理后格（合并组即
	// 主堆，带耐久件即其本身）；空格按旧序各指一个整理后空格，
	// 绑定空格仍绑空格，不串到被挪进原位置的别的物品上。
	TArray<int32> OldToNew;
	OldToNew.Init(-1, Slots.Num());
	for (int32 NewIndex = 0; NewIndex < Entries.Num(); ++NewIndex)
	{
		for (const int32 Source : Entries[NewIndex].SourceSlots)
		{
			if (OldToNew[Source] < 0) OldToNew[Source] = NewIndex;
		}
	}
	int32 NextEmpty = Entries.Num();
	for (int32 i = 0; i < Slots.Num() && NextEmpty < Slots.Num(); ++i)
	{
		if (Slots[i].IsEmpty()) OldToNew[i] = NextEmpty++;
	}

	// 快捷栏绑定跟随物品重映射（绑定存格子索引，不重映射就会
	// 串格/指向空格）；-1 空绑定不变，坏档越界绑定清为 -1。
	bool bBindingChanged = false;
	for (int32& Bound : HotbarSlots)
	{
		if (Bound == -1) continue;
		const int32 Remapped = Slots.IsValidIndex(Bound) ? OldToNew[Bound] : -1;
		if (Remapped != Bound)
		{
			Bound = Remapped;
			bBindingChanged = true;
		}
	}
	Slots = NewSlots;
	// 新鲜度平行数组跟随落格：逐堆写回组内加权平均（同档
	// 合并后档位不变）；先于 NotifyChanged 写，广播对账时
	// 快照已与新格一致、件数不变保留写回值不被覆盖。
	if (Spoilage)
	{
		for (int32 i = 0; i < Entries.Num(); ++i)
		{
			if (Entries[i].Freshness >= 0.f)
			{
				Spoilage->SetSlotFreshness(i, Entries[i].Freshness);
			}
		}
	}
	// 总件数/负重不变：Delta 0 只广播刷新与标脏，不发增减事件。
	// 任务物品只挪了位置，bDroppable 不可丢规则未动。
	NotifyChanged(NAME_None, 0);
	if (bBindingChanged)
	{
		// 绑定索引变了：通知 HUD 回刷快捷栏（选中格不变，
		// 手边物品随绑定指向整理后的同物品格）。
		OnHotbarChanged.Broadcast(SelectedHotbar);
	}
	// 合并可能腾出空格：溢出暂存（含带耐久）补入，口径同
	// RemoveItem/DiscardFromSlot；补入只填空格/已有堆、不挪格，
	// 上面重映射好的绑定仍然指向同物品。
	TryFlushOverflow();
	return true;
}

bool ULDInventoryComponent::UseSelectedHotbarItem()
{
	EnsureInitialized();
	if (!HotbarSlots.IsValidIndex(SelectedHotbar)) return false;
	return UseItemInSlot(HotbarSlots[SelectedHotbar]);
}

int32 ULDInventoryComponent::FindHotbarIndexForSlot(int32 SlotIndex) const
{
	if (!Slots.IsValidIndex(SlotIndex) || Slots[SlotIndex].IsEmpty()) return -1;
	for (int32 i = 0; i < HotbarSlots.Num(); ++i)
	{
		if (HotbarSlots[i] == SlotIndex) return i;
	}
	return -1;
}

// ---- 旧口径桥接 / 存档 ----

TMap<FName, int32> ULDInventoryComponent::ExportToLegacyMap() const
{
	TMap<FName, int32> Map;
	for (const FLDItemStack& S : Slots)
	{
		if (!S.IsEmpty()) Map.FindOrAdd(S.ItemId) += S.Count;
	}
	return Map;
}

void ULDInventoryComponent::ImportFromLegacyMap(const TMap<FName, int32>& Legacy)
{
	EnsureInitialized();
	for (FLDItemStack& S : Slots) S.Clear();
	PendingOverflow.Reset();
	PendingOverflowStacks.Reset(); // 旧口径导入整体重置，带耐久暂存一并清
	RecalcWeight();
	for (const auto& Pair : Legacy)
	{
		// 旧存档可能超新负重/格数：装不下的进溢出，不静默丢
		const int32 Leftover = AddItem(Pair.Key, Pair.Value);
		if (Leftover > 0) PendingOverflow.Add(FLDItemAmount(Pair.Key, Leftover));
	}
	NotifyChanged(NAME_None, 0);
}

FLDInventorySaveData ULDInventoryComponent::ExportState() const
{
	FLDInventorySaveData Data;
	Data.Slots = Slots;
	Data.HotbarSlots = HotbarSlots;
	Data.SelectedHotbar = SelectedHotbar;
	Data.PendingOverflow = PendingOverflow;
	Data.PendingOverflowStacks = PendingOverflowStacks;
	return Data;
}

void ULDInventoryComponent::ImportState(const FLDInventorySaveData& Data)
{
	Slots = Data.Slots;
	HotbarSlots = Data.HotbarSlots;
	SelectedHotbar = Data.SelectedHotbar;
	PendingOverflow = Data.PendingOverflow; // 溢出随档恢复，不丢物
	PendingOverflowStacks = Data.PendingOverflowStacks;
	// 耐久字段规整：负值统一 -1（无耐久概念；旧档 <=v7 无此字段
	// 反序列化即默认 -1，护甲格穿戴按满耐久，兼容旧档）；0 保留
	// 为已损坏件（可丢弃清理，穿戴会被装备组件拒绝）。
	for (FLDItemStack& S : Slots)
	{
		if (S.Durability < 0.f) S.Durability = -1.f;
	}
	for (int32 i = PendingOverflowStacks.Num() - 1; i >= 0; --i)
	{
		FLDItemStack& Q = PendingOverflowStacks[i];
		if (Q.IsEmpty() || Q.Durability <= 0.f)
		{
			PendingOverflowStacks.RemoveAt(i); // 坏条目/损坏件不暂存
		}
		else
		{
			Q.Count = 1; // 带耐久暂存恒单件，防坏档补发出多件同耐久
		}
	}
	EnsureInitialized();
	// 绑定指向不存在的格（旧档格数变化/坏档）清为 -1，防快捷栏读越界格
	for (int32& Bound : HotbarSlots)
	{
		if (Bound != -1 && !Slots.IsValidIndex(Bound)) Bound = -1;
	}
	RecalcWeight();
	OnInventoryChanged.Broadcast();
	OnHotbarChanged.Broadcast(SelectedHotbar);
}

void ULDInventoryComponent::ExportToSave(ULDSaveGameEx* Save) const
{
	if (Save) Save->InventoryData = ExportState();
}

void ULDInventoryComponent::ImportFromSave(const ULDSaveGameEx* Save)
{
	if (Save) ImportState(Save->InventoryData);
}

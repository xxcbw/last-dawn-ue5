#include "Systems/LDWeaponModComponent.h"
#include "Combat/LDCombatData.h" // ULDWeaponData（MaxDurability/WeaponType）
#include "Combat/LDWeaponBase.h" // ALDWeaponBase::Durability/Repair
#include "GameFramework/Actor.h"
#include "Systems/LDCraftingComponent.h" // IsNearStation（工作台站登记）
#include "Systems/LDInventoryComponent.h"
#include "Systems/LDSaveSubsystem.h"
#include "World/LDWorkbench.h" // WorkbenchStationTag（站标记唯一出处）

ULDWeaponModComponent::ULDWeaponModComponent()
{
	PrimaryComponentTick.bCanEverTick = false; // 事件驱动，不轮询（手机省电）
}

bool ULDWeaponModComponent::IsValidSlot(ELDWeaponModSlot Slot)
{
	return Slot == ELDWeaponModSlot::Optic || Slot == ELDWeaponModSlot::Muzzle
		|| Slot == ELDWeaponModSlot::Magazine || Slot == ELDWeaponModSlot::Grip;
}

int32 ULDWeaponModComponent::SlotIndex(ELDWeaponModSlot Slot)
{
	return static_cast<int32>(Slot); // Optic=0 / Muzzle=1 / Magazine=2 / Grip=3（None 不得传入）
}

bool ULDWeaponModComponent::IsValidDef(const FLDWeaponModDef& Def)
{
	if (!IsValidSlot(Def.Slot)) return false;
	if (!Def.bAllowGun && !Def.bAllowBow && !Def.bAllowMelee) return false;
	const FLDWeaponModModifiers& M = Def.Modifiers;
	const float Multipliers[] = {
		M.DamageMultiplier, M.FireIntervalMultiplier, M.ReloadSecondsMultiplier,
		M.MagazineSizeMultiplier, M.SpreadDegreesMultiplier, M.RangeMultiplier,
		M.StaggerPowerMultiplier, M.KnockbackMultiplier, M.StaminaCostMultiplier,
		M.DurabilityPerUseMultiplier
	};
	for (const float Value : Multipliers)
	{
		// 乘区必须为正有限值：0/负数会把武器属性打成 0 或负数，NaN 会污染汇总
		if (!FMath::IsFinite(Value) || Value <= 0.f) return false;
	}
	return FMath::IsFinite(M.HeadshotMultiplierAdd)
		&& FMath::IsFinite(M.MeleeArcHalfAngleAdd);
}

const TMap<FName, FLDWeaponModDef>& ULDWeaponModComponent::DefaultModDefs()
{
	// 内置默认配件表（10 件）：数值口径见 Docs/WeaponMods.md 配件表，
	// 与本表逐项一致；物品表登记/游商售价/工作台配方由集成阶段按
	// 文档清单补齐，本表只保留槽位/适用性/修正口径。
	// 设计取向：配件主要改手感与续航（散布/射速/换弹/弹匣），伤害
	// 只给小幅加成，避免配件成为数值碾压的唯一来源；每槽内互有取舍
	// （如消音器降伤换聚拢、弹鼓大容量换慢换弹），无全槽最优解。
	static const TMap<FName, FLDWeaponModDef> Defs = []()
	{
		TMap<FName, FLDWeaponModDef> M;
		auto Add = [&M](const TCHAR* Id, const TCHAR* Name, ELDWeaponModSlot Slot,
			bool bAllowGun, bool bAllowBow, bool bAllowMelee,
			const FLDWeaponModModifiers& Modifiers,
			float OpticMagnification = 1.f)
		{
			FLDWeaponModDef D;
			D.ItemId = FName(Id);
			D.DisplayName = FText::FromString(Name);
			D.Slot = Slot;
			D.bAllowGun = bAllowGun;
			D.bAllowBow = bAllowBow;
			D.bAllowMelee = bAllowMelee;
			D.Modifiers = Modifiers;
			D.OpticMagnification = OpticMagnification;
			M.Add(D.ItemId, D);
		};

		// —— 瞄具（仅枪械）——
		{
			FLDWeaponModModifiers Mod;
			Mod.DamageMultiplier = 1.02f;
			Mod.HeadshotMultiplierAdd = 0.10f;
			Mod.FireIntervalMultiplier = 0.97f;
			Mod.SpreadDegreesMultiplier = 0.85f;
			// 红点倍率 1.0：开镜保持普通准星，不进镜面遮罩。
			Add(TEXT("RedDotSight"), TEXT("红点瞄具"), ELDWeaponModSlot::Optic,
				true, false, false, Mod, 1.f);
		}
		{
			FLDWeaponModModifiers Mod;
			Mod.DamageMultiplier = 1.05f;
			Mod.HeadshotMultiplierAdd = 0.35f;
			Mod.FireIntervalMultiplier = 1.08f; // 高倍镜瞄准更慢，近战吃亏
			Mod.SpreadDegreesMultiplier = 0.75f;
			Mod.RangeMultiplier = 1.15f;
			// 4 倍镜倍率 4.0：开镜进 ULDScopeWidget 圆形镜面，
			// 相机 FOV 按倍率换算（基础 90° 时约 28.1°）。
			Add(TEXT("Scope4x"), TEXT("4倍镜"), ELDWeaponModSlot::Optic,
				true, false, false, Mod, 4.f);
		}

		// —— 枪口（仅枪械）——
		{
			FLDWeaponModModifiers Mod;
			Mod.DamageMultiplier = 0.95f; // 消音降伤换聚拢（降噪待警戒半径字段）
			Mod.SpreadDegreesMultiplier = 0.80f;
			Mod.RangeMultiplier = 0.95f;
			Mod.DurabilityPerUseMultiplier = 1.10f;
			Add(TEXT("Suppressor"), TEXT("消音器"), ELDWeaponModSlot::Muzzle,
				true, false, false, Mod);
		}
		{
			FLDWeaponModModifiers Mod;
			Mod.DamageMultiplier = 1.03f;
			Mod.FireIntervalMultiplier = 0.94f;
			Mod.SpreadDegreesMultiplier = 0.70f;
			Mod.StaggerPowerMultiplier = 1.05f;
			Add(TEXT("Compensator"), TEXT("补偿器"), ELDWeaponModSlot::Muzzle,
				true, false, false, Mod);
		}

		// —— 弹匣（仅枪械）——
		{
			FLDWeaponModModifiers Mod;
			Mod.MagazineSizeAdd = 10;
			Mod.ReloadSecondsMultiplier = 1.08f;
			Add(TEXT("ExtendedMag"), TEXT("扩容弹匣"), ELDWeaponModSlot::Magazine,
				true, false, false, Mod);
		}
		{
			FLDWeaponModModifiers Mod;
			Mod.ReloadSecondsMultiplier = 0.70f;
			Add(TEXT("QuickMag"), TEXT("快速弹匣"), ELDWeaponModSlot::Magazine,
				true, false, false, Mod);
		}
		{
			FLDWeaponModModifiers Mod;
			Mod.MagazineSizeMultiplier = 1.8f;
			Mod.ReloadSecondsMultiplier = 1.35f;
			Mod.SpreadDegreesMultiplier = 1.10f; // 弹鼓沉重，散布略增
			Mod.DurabilityPerUseMultiplier = 1.05f;
			Add(TEXT("DrumMag"), TEXT("弹鼓"), ELDWeaponModSlot::Magazine,
				true, false, false, Mod);
		}

		// —— 握把（垂直握把/激光仅枪械；防滑缠带枪/弓/近战通用）——
		{
			FLDWeaponModModifiers Mod;
			Mod.FireIntervalMultiplier = 0.96f;
			Mod.SpreadDegreesMultiplier = 0.82f;
			Mod.StaggerPowerMultiplier = 1.05f;
			Add(TEXT("VerticalGrip"), TEXT("垂直握把"), ELDWeaponModSlot::Grip,
				true, false, false, Mod);
		}
		{
			FLDWeaponModModifiers Mod;
			Mod.HeadshotMultiplierAdd = 0.05f;
			Mod.SpreadDegreesMultiplier = 0.80f;
			Mod.RangeMultiplier = 1.05f;
			Add(TEXT("LaserSight"), TEXT("激光指示器"), ELDWeaponModSlot::Grip,
				true, false, false, Mod);
		}
		{
			FLDWeaponModModifiers Mod;
			Mod.FireIntervalMultiplier = 0.97f;
			Mod.SpreadDegreesMultiplier = 0.92f; // 弓的散布走投射物方向时同口径
			Mod.StaminaCostMultiplier = 0.85f;   // 近战/拉弓更省体力
			Mod.DurabilityPerUseMultiplier = 0.85f;
			Mod.MeleeArcHalfAngleAdd = 5.f;      // 近战挥砍扇形半角 +5 度
			Add(TEXT("GripWrap"), TEXT("防滑缠带"), ELDWeaponModSlot::Grip,
				true, true, true, Mod);
		}
		return M;
	}();
	return Defs;
}

bool ULDWeaponModComponent::FindModDef(FName ItemId, FLDWeaponModDef& OutDef) const
{
	if (ItemId.IsNone()) return false;
	const FLDWeaponModDef* Found = ModDefOverrides.Find(ItemId);
	if (!Found) Found = DefaultModDefs().Find(ItemId);
	if (!Found) return false; // 未知 Id / 非配件物品（资源/消耗品/护甲等）
	if (!IsValidDef(*Found)) return false; // 坏配置拒绝安装，不崩、不产生无敌武器
	OutDef = *Found;
	OutDef.ItemId = ItemId; // 覆盖表键即权威 Id，防定义内 ItemId 填错串件
	return true;
}

bool ULDWeaponModComponent::IsModItem(FName ItemId) const
{
	FLDWeaponModDef Def;
	return FindModDef(ItemId, Def);
}

bool ULDWeaponModComponent::GetModSlotForItem(FName ItemId, ELDWeaponModSlot& OutSlot) const
{
	FLDWeaponModDef Def;
	if (!FindModDef(ItemId, Def))
	{
		OutSlot = ELDWeaponModSlot::None;
		return false;
	}
	OutSlot = Def.Slot;
	return true;
}

ULDInventoryComponent* ULDWeaponModComponent::FindInventory() const
{
	// 每次现查不缓存：主角构造顺序/蓝图增删组件都不影响，且不持有
	// 可能失效的引用（装/卸是低频操作，查找开销可忽略）。
	const AActor* OwnerActor = GetOwner();
	return OwnerActor ? OwnerActor->FindComponentByClass<ULDInventoryComponent>() : nullptr;
}

bool ULDWeaponModComponent::CanInstallMod(FName WeaponId, ELDWeaponType WeaponType,
	FName ModItemId, FString& OutReason) const
{
	OutReason.Reset();
	if (WeaponId.IsNone())
	{
		OutReason = TEXT("没有选中的武器。");
		return false;
	}
	FLDWeaponModDef Def;
	if (!FindModDef(ModItemId, Def))
	{
		OutReason = TEXT("这件物品不是武器配件。");
		return false;
	}
	if (!Def.AllowsWeaponType(WeaponType))
	{
		OutReason = (WeaponType == ELDWeaponType::Gun)
			? TEXT("该配件不适用于这把武器。")
			: TEXT("弓与近战武器只能装握把类配件。");
		return false;
	}
	if (const FLDWeaponModLoadout* Existing = Loadouts.Find(WeaponId))
	{
		if (Existing->WeaponType != WeaponType)
		{
			OutReason = TEXT("该武器的改装方案类型不一致，无法安装。");
			return false;
		}
		if (Existing->GetMod(Def.Slot) == ModItemId)
		{
			OutReason = TEXT("该配件已经装在这把武器上了。");
			return false;
		}
	}
	const ULDInventoryComponent* Inventory = FindInventory();
	if (!Inventory)
	{
		OutReason = TEXT("找不到背包，无法安装配件。");
		return false;
	}
	if (Inventory->CountItem(ModItemId) < 1)
	{
		OutReason = TEXT("背包里没有这件配件。");
		return false;
	}
	return true;
}

void ULDWeaponModComponent::SetSlotState(FName WeaponId, ELDWeaponType WeaponType,
	ELDWeaponModSlot Slot, FName NewModItemId, bool bMarkDirty)
{
	FLDWeaponModLoadout& Loadout = Loadouts.FindOrAdd(WeaponId);
	Loadout.WeaponType = WeaponType;
	if (Loadout.ModItemIds.Num() != 4) Loadout.ModItemIds.Init(NAME_None, 4);
	const FName OldModItemId = Loadout.ModItemIds[SlotIndex(Slot)];
	Loadout.ModItemIds[SlotIndex(Slot)] = NewModItemId;
	if (Loadout.IsEmpty())
	{
		Loadouts.Remove(WeaponId); // 空方案不保留，查询/存档都干净
	}
	// 广播时方案已是新状态，监听方查 GetModModifiers 拿到新汇总
	OnModsChanged.Broadcast(WeaponId, Slot, OldModItemId, NewModItemId);
	if (bMarkDirty) ULDSaveSubsystem::MarkDirty(GetWorld());
}

bool ULDWeaponModComponent::InstallMod(FName WeaponId, ELDWeaponType WeaponType, FName ModItemId)
{
	FString Reason;
	if (!CanInstallMod(WeaponId, WeaponType, ModItemId, Reason)) return false;

	FLDWeaponModDef Def;
	FindModDef(ModItemId, Def); // CanInstallMod 已校验存在，此处必成功
	ULDInventoryComponent* Inventory = FindInventory();
	const FName OldModItemId = GetInstalledMod(WeaponId, Def.Slot);

	// 先扣新件（原子，不足不扣）：扣失败方案原样不动。
	if (!Inventory->RemoveItem(ModItemId, 1)) return false;
	SetSlotState(WeaponId, WeaponType, Def.Slot, ModItemId, true);
	if (!OldModItemId.IsNone())
	{
		// 替换下来的旧件返还背包：刚扣掉新件腾了位置，多数情况直接
		// 入包；仍装不下（负重等）进 PendingOverflow 暂存不吞物，
		// 腾空后背包自动补发。
		Inventory->GrantItems({ FLDItemAmount(OldModItemId, 1) });
	}
	return true;
}

bool ULDWeaponModComponent::UninstallMod(FName WeaponId, ELDWeaponModSlot Slot)
{
	if (WeaponId.IsNone() || !IsValidSlot(Slot)) return false;
	const FLDWeaponModLoadout* Existing = Loadouts.Find(WeaponId);
	if (!Existing) return false;
	const FName ModItemId = Existing->GetMod(Slot);
	if (ModItemId.IsNone()) return false;
	ULDInventoryComponent* Inventory = FindInventory();
	if (!Inventory) return false; // 无背包不卸：宁可留在枪上，不吞物
	const ELDWeaponType WeaponType = Existing->WeaponType;
	SetSlotState(WeaponId, WeaponType, Slot, NAME_None, true);
	// 返还背包：满包/超重进 PendingOverflow 暂存、腾空自动补发，不吞物。
	Inventory->GrantItems({ FLDItemAmount(ModItemId, 1) });
	return true;
}

int32 ULDWeaponModComponent::UninstallAllMods(FName WeaponId)
{
	int32 Removed = 0;
	for (const ELDWeaponModSlot Slot : { ELDWeaponModSlot::Optic, ELDWeaponModSlot::Muzzle,
		ELDWeaponModSlot::Magazine, ELDWeaponModSlot::Grip })
	{
		if (UninstallMod(WeaponId, Slot)) ++Removed;
	}
	return Removed;
}

FLDWeaponModLoadout ULDWeaponModComponent::GetLoadout(FName WeaponId) const
{
	if (const FLDWeaponModLoadout* Found = Loadouts.Find(WeaponId))
	{
		return *Found;
	}
	return FLDWeaponModLoadout();
}

FName ULDWeaponModComponent::GetInstalledMod(FName WeaponId, ELDWeaponModSlot Slot) const
{
	if (!IsValidSlot(Slot)) return NAME_None;
	const FLDWeaponModLoadout* Found = Loadouts.Find(WeaponId);
	return Found ? Found->GetMod(Slot) : NAME_None;
}

bool ULDWeaponModComponent::HasAnyMod(FName WeaponId) const
{
	const FLDWeaponModLoadout* Found = Loadouts.Find(WeaponId);
	return Found && !Found->IsEmpty();
}

TArray<FName> ULDWeaponModComponent::GetModdedWeaponIds() const
{
	TArray<FName> Ids;
	Loadouts.GetKeys(Ids);
	return Ids;
}

FLDWeaponModModifiers ULDWeaponModComponent::AggregateModifiers(
	const TArray<FLDWeaponModModifiers>& Parts)
{
	FLDWeaponModModifiers Total; // 恒等起步：乘区 1、加区 0
	for (const FLDWeaponModModifiers& Part : Parts)
	{
		// 单件坏值（0/负/NaN 乘区）按恒等跳过该字段，不污染总汇总；
		// 正常路径定义校验已挡住，这里是蓝图直调纯函数的兜底。
		auto Mul = [](float& Acc, float Value)
		{
			if (FMath::IsFinite(Value) && Value > 0.f) Acc *= Value;
		};
		auto Add = [](float& Acc, float Value)
		{
			if (FMath::IsFinite(Value)) Acc += Value;
		};
		Mul(Total.DamageMultiplier, Part.DamageMultiplier);
		Add(Total.HeadshotMultiplierAdd, Part.HeadshotMultiplierAdd);
		Mul(Total.FireIntervalMultiplier, Part.FireIntervalMultiplier);
		Mul(Total.ReloadSecondsMultiplier, Part.ReloadSecondsMultiplier);
		Mul(Total.MagazineSizeMultiplier, Part.MagazineSizeMultiplier);
		Total.MagazineSizeAdd += Part.MagazineSizeAdd;
		Mul(Total.SpreadDegreesMultiplier, Part.SpreadDegreesMultiplier);
		Mul(Total.RangeMultiplier, Part.RangeMultiplier);
		Mul(Total.StaggerPowerMultiplier, Part.StaggerPowerMultiplier);
		Mul(Total.KnockbackMultiplier, Part.KnockbackMultiplier);
		Mul(Total.StaminaCostMultiplier, Part.StaminaCostMultiplier);
		Mul(Total.DurabilityPerUseMultiplier, Part.DurabilityPerUseMultiplier);
		Add(Total.MeleeArcHalfAngleAdd, Part.MeleeArcHalfAngleAdd);
	}

	// 统一钳制（硬上限，见头文件常量）：配件再多也叠不出无敌数值。
	Total.DamageMultiplier = FMath::Clamp(Total.DamageMultiplier,
		HardMinDamageMultiplier, HardMaxDamageMultiplier);
	Total.HeadshotMultiplierAdd = FMath::Clamp(Total.HeadshotMultiplierAdd,
		HardMinHeadshotMultiplierAdd, HardMaxHeadshotMultiplierAdd);
	Total.FireIntervalMultiplier = FMath::Clamp(Total.FireIntervalMultiplier,
		HardMinFireIntervalMultiplier, HardMaxFireIntervalMultiplier);
	Total.ReloadSecondsMultiplier = FMath::Clamp(Total.ReloadSecondsMultiplier,
		HardMinReloadSecondsMultiplier, HardMaxReloadSecondsMultiplier);
	Total.MagazineSizeMultiplier = FMath::Clamp(Total.MagazineSizeMultiplier,
		HardMinMagazineSizeMultiplier, HardMaxMagazineSizeMultiplier);
	Total.MagazineSizeAdd = FMath::Clamp(Total.MagazineSizeAdd,
		-HardMaxMagazineSizeAdd, HardMaxMagazineSizeAdd);
	Total.SpreadDegreesMultiplier = FMath::Clamp(Total.SpreadDegreesMultiplier,
		HardMinSpreadDegreesMultiplier, HardMaxSpreadDegreesMultiplier);
	Total.RangeMultiplier = FMath::Clamp(Total.RangeMultiplier,
		HardMinRangeMultiplier, HardMaxRangeMultiplier);
	Total.StaggerPowerMultiplier = FMath::Clamp(Total.StaggerPowerMultiplier,
		HardMinStaggerKnockbackMultiplier, HardMaxStaggerKnockbackMultiplier);
	Total.KnockbackMultiplier = FMath::Clamp(Total.KnockbackMultiplier,
		HardMinStaggerKnockbackMultiplier, HardMaxStaggerKnockbackMultiplier);
	Total.StaminaCostMultiplier = FMath::Clamp(Total.StaminaCostMultiplier,
		HardMinStaminaCostMultiplier, HardMaxStaminaCostMultiplier);
	Total.DurabilityPerUseMultiplier = FMath::Clamp(Total.DurabilityPerUseMultiplier,
		HardMinDurabilityPerUseMultiplier, HardMaxDurabilityPerUseMultiplier);
	Total.MeleeArcHalfAngleAdd = FMath::Clamp(Total.MeleeArcHalfAngleAdd,
		0.f, HardMaxMeleeArcHalfAngleAdd);
	return Total;
}

FLDWeaponModModifiers ULDWeaponModComponent::GetModModifiers(FName WeaponId) const
{
	const FLDWeaponModLoadout* Found = Loadouts.Find(WeaponId);
	if (!Found || Found->IsEmpty())
	{
		return FLDWeaponModModifiers(); // 恒等修正，武器侧可无条件注入
	}
	TArray<FLDWeaponModModifiers> Parts;
	Parts.Reserve(4);
	for (const FName& ModItemId : Found->ModItemIds)
	{
		if (ModItemId.IsNone()) continue;
		FLDWeaponModDef Def;
		// 定义已下线/被覆盖成坏配置的配件不参与汇总（方案保留，
		// 定义恢复后自动生效；卸下仍可返还背包）。
		if (FindModDef(ModItemId, Def)) Parts.Add(Def.Modifiers);
	}
	return AggregateModifiers(Parts);
}

float ULDWeaponModComponent::ApplyToDamage(float BaseDamage, const FLDWeaponModModifiers& Mods)
{
	if (!FMath::IsFinite(BaseDamage) || BaseDamage <= 0.f) return FMath::Max(BaseDamage, 0.f);
	const float Mult = FMath::Clamp(Mods.DamageMultiplier,
		HardMinDamageMultiplier, HardMaxDamageMultiplier);
	return BaseDamage * (FMath::IsFinite(Mult) ? Mult : 1.f);
}

float ULDWeaponModComponent::ApplyToHeadshotMultiplier(float BaseHeadshotMultiplier,
	const FLDWeaponModModifiers& Mods)
{
	const float Add = FMath::IsFinite(Mods.HeadshotMultiplierAdd)
		? FMath::Clamp(Mods.HeadshotMultiplierAdd,
			HardMinHeadshotMultiplierAdd, HardMaxHeadshotMultiplierAdd)
		: 0.f;
	// 爆头倍率下限 1.0：配件再差也不把爆头打成比躯干还低
	return FMath::Max(1.f, BaseHeadshotMultiplier + Add);
}

float ULDWeaponModComponent::ApplyToFireInterval(float BaseFireInterval,
	const FLDWeaponModModifiers& Mods)
{
	if (!FMath::IsFinite(BaseFireInterval) || BaseFireInterval <= 0.f) return BaseFireInterval;
	const float Mult = FMath::IsFinite(Mods.FireIntervalMultiplier)
		? FMath::Clamp(Mods.FireIntervalMultiplier,
			HardMinFireIntervalMultiplier, HardMaxFireIntervalMultiplier)
		: 1.f;
	return FMath::Max(0.03f, BaseFireInterval * Mult);
}

float ULDWeaponModComponent::ApplyToReloadSeconds(float BaseReloadSeconds,
	const FLDWeaponModModifiers& Mods)
{
	if (!FMath::IsFinite(BaseReloadSeconds) || BaseReloadSeconds <= 0.f) return BaseReloadSeconds;
	const float Mult = FMath::IsFinite(Mods.ReloadSecondsMultiplier)
		? FMath::Clamp(Mods.ReloadSecondsMultiplier,
			HardMinReloadSecondsMultiplier, HardMaxReloadSecondsMultiplier)
		: 1.f;
	return FMath::Max(0.1f, BaseReloadSeconds * Mult);
}

int32 ULDWeaponModComponent::ApplyToMagazineSize(int32 BaseMagazineSize,
	const FLDWeaponModModifiers& Mods)
{
	// 近战/弓 MagazineSize=0（无弹匣）：原样返回，不凭空造出弹匣
	if (BaseMagazineSize <= 0) return BaseMagazineSize;
	const float Mult = FMath::IsFinite(Mods.MagazineSizeMultiplier)
		? FMath::Clamp(Mods.MagazineSizeMultiplier,
			HardMinMagazineSizeMultiplier, HardMaxMagazineSizeMultiplier)
		: 1.f;
	const int32 Add = FMath::Clamp(Mods.MagazineSizeAdd,
		-HardMaxMagazineSizeAdd, HardMaxMagazineSizeAdd);
	const int32 Effective = FMath::RoundToInt(
		static_cast<float>(BaseMagazineSize + Add) * Mult);
	// 弹匣配件只增不减：加区为负的坏配置也不把容量打到原容量以下
	return FMath::Max(BaseMagazineSize, Effective);
}

float ULDWeaponModComponent::ApplyToSpreadDegrees(float BaseSpreadDegrees,
	const FLDWeaponModModifiers& Mods)
{
	if (!FMath::IsFinite(BaseSpreadDegrees) || BaseSpreadDegrees <= 0.f)
	{
		return FMath::Max(BaseSpreadDegrees, 0.f);
	}
	const float Mult = FMath::IsFinite(Mods.SpreadDegreesMultiplier)
		? FMath::Clamp(Mods.SpreadDegreesMultiplier,
			HardMinSpreadDegreesMultiplier, HardMaxSpreadDegreesMultiplier)
		: 1.f;
	return BaseSpreadDegrees * Mult;
}

float ULDWeaponModComponent::ApplyToRange(float BaseRange, const FLDWeaponModModifiers& Mods)
{
	if (!FMath::IsFinite(BaseRange) || BaseRange <= 0.f) return BaseRange;
	const float Mult = FMath::IsFinite(Mods.RangeMultiplier)
		? FMath::Clamp(Mods.RangeMultiplier, HardMinRangeMultiplier, HardMaxRangeMultiplier)
		: 1.f;
	return BaseRange * Mult;
}

// ---- 武器修理（计价公式与判定序见头文件 / Docs/WeaponRepair.md）----

TArray<FLDItemAmount> ULDWeaponModComponent::ComputeRepairCosts(
	ELDWeaponType WeaponType, float CurrentDurability, float MaxDurability)
{
	TArray<FLDItemAmount> Costs;
	if (!FMath::IsFinite(CurrentDurability) || !FMath::IsFinite(MaxDurability)
		|| MaxDurability <= 0.f)
	{
		return Costs; // 不损坏武器 / 坏数据：无造价，不免费也不乱扣
	}
	const float Missing = MaxDurability - FMath::Clamp(CurrentDurability, 0.f, MaxDurability);
	if (Missing <= RepairFullEpsilon)
	{
		return Costs; // 已满（容差内）：不修，造价为空
	}
	const float Fraction = FMath::Clamp(Missing / MaxDurability, 0.f, 1.f);
	auto AddCost = [&Costs, Fraction](FName ItemId, int32 AtFullMissing)
	{
		// 向上取整：Fraction>0 时至少 1 件，轻微磨损也收最低修理费
		const int32 Count = FMath::Max(1,
			FMath::CeilToInt(static_cast<float>(AtFullMissing) * Fraction));
		Costs.Add(FLDItemAmount(ItemId, Count));
	};
	switch (WeaponType)
	{
	case ELDWeaponType::Gun:
		AddCost(LDItems::ScrapItemId(), GunRepairScrapAtFullMissing);
		break;
	case ELDWeaponType::Melee:
		AddCost(LDItems::ScrapItemId(), MeleeRepairScrapAtFullMissing);
		AddCost(LDItems::PlankItemId(), MeleeRepairPlankAtFullMissing);
		break;
	case ELDWeaponType::Bow:
		AddCost(LDItems::ScrapItemId(), BowRepairScrapAtFullMissing);
		AddCost(LDItems::PlankItemId(), BowRepairPlankAtFullMissing);
		break;
	}
	return Costs;
}

bool ULDWeaponModComponent::CanRepairWeapon(ALDWeaponBase* Weapon,
	TArray<FLDItemAmount>& OutCosts, FString& OutReason) const
{
	OutCosts.Reset();
	OutReason.Reset();
	if (!Weapon || !Weapon->Data)
	{
		OutReason = TEXT("没有选中的武器。");
		return false;
	}
	const ULDWeaponData* Data = Weapon->Data;
	if (!FMath::IsFinite(Weapon->Durability) || !FMath::IsFinite(Data->MaxDurability))
	{
		OutReason = TEXT("武器耐久数据异常，无法修理。");
		return false;
	}
	if (Data->MaxDurability <= 0.f)
	{
		OutReason = TEXT("这把武器不会损坏，无需修理。");
		return false;
	}
	OutCosts = ComputeRepairCosts(Data->WeaponType, Weapon->Durability,
		Data->MaxDurability);
	if (OutCosts.IsEmpty())
	{
		OutReason = TEXT("武器耐久已满，无需修理。");
		return false;
	}
	// 须在工作台旁：站登记由 ALDWorkbench 进出半径维护（制作
	// 组件 NearbyStations），这里只读判定、不做距离轮询。
	const AActor* OwnerActor = GetOwner();
	const ULDCraftingComponent* Crafting = OwnerActor
		? OwnerActor->FindComponentByClass<ULDCraftingComponent>() : nullptr;
	if (!Crafting || !Crafting->IsNearStation(ALDWorkbench::WorkbenchStationTag()))
	{
		OutReason = TEXT("修理要在工作台旁进行。");
		return false;
	}
	const ULDInventoryComponent* Inventory = FindInventory();
	if (!Inventory)
	{
		OutReason = TEXT("找不到背包，无法修理。");
		return false;
	}
	if (!Inventory->HasItems(OutCosts))
	{
		// 逐项写缺多少（材料名走物品表，查不到回退 Id），
		// 玩家不用自己算还差几件。
		TArray<FString> MissingParts;
		for (const FLDItemAmount& Cost : OutCosts)
		{
			const int32 Have = Inventory->CountItem(Cost.ItemId);
			if (Have >= Cost.Count) continue;
			const FLDItemDef* Def = LDItems::FindDef(Cost.ItemId,
				Inventory->ItemTable);
			const FString Name = (Def && !Def->DisplayName.IsEmpty())
				? Def->DisplayName.ToString() : Cost.ItemId.ToString();
			MissingParts.Add(FString::Printf(TEXT("%s还差 %d（需 %d、有 %d）"),
				*Name, Cost.Count - Have, Cost.Count, Have));
		}
		OutReason = FString::Printf(TEXT("材料不足：%s。"),
			*FString::Join(MissingParts, TEXT("，")));
		return false;
	}
	return true;
}

bool ULDWeaponModComponent::TryRepairWeapon(ALDWeaponBase* Weapon,
	FString& OutReason)
{
	TArray<FLDItemAmount> Costs;
	if (!CanRepairWeapon(Weapon, Costs, OutReason))
	{
		return false; // 预检不过不扣任何材料（满耐久/不在台旁/材料不足）
	}
	ULDInventoryComponent* Inventory = FindInventory();
	if (!Inventory || !Inventory->ConsumeItems(Costs))
	{
		// 预检与执行之间背包被外部改动：原子扣失败即整单不修，
		// 重跑预检取当前原因，不报含糊失败、不假成功。
		TArray<FLDItemAmount> RecheckCosts;
		if (CanRepairWeapon(Weapon, RecheckCosts, OutReason) || OutReason.IsEmpty())
		{
			OutReason = TEXT("修理材料扣除失败。");
		}
		return false;
	}
	// 扣料成功后回满（Repair 内部钳到 MaxDurability，返回实际恢复量）
	const float Missing = Weapon->Data->MaxDurability - Weapon->Durability;
	const float Restored = Weapon->Repair(Missing);
	if (Restored <= 0.f)
	{
		// 意外未恢复（数据被外部改动等）：全额退回材料，不吞物
		Inventory->GrantItems(Costs);
		OutReason = TEXT("修理未生效，材料已退回。");
		return false;
	}
	OutReason.Reset();
	// 耐久随既有武器槽存档落盘（FLDWeaponSlotSaveData::Durability），
	// 这里只标脏触发自动存档，不新增存档字段。
	ULDSaveSubsystem::MarkDirty(GetWorld());
	OnWeaponRepaired.Broadcast(Weapon->Data->WeaponId, Restored);
	return true;
}

FLDWeaponModSaveData ULDWeaponModComponent::ExportState() const
{
	FLDWeaponModSaveData Data;
	Data.Loadouts.Reserve(Loadouts.Num());
	for (const TPair<FName, FLDWeaponModLoadout>& Pair : Loadouts)
	{
		if (Pair.Key.IsNone() || Pair.Value.IsEmpty()) continue; // 空方案不入档
		FLDWeaponModLoadoutSaveData Saved;
		Saved.WeaponId = Pair.Key;
		Saved.WeaponType = Pair.Value.WeaponType;
		Saved.ModItemIds = Pair.Value.ModItemIds;
		Saved.ModItemIds.SetNum(4); // 恒 4 项，缺项补 None
		Data.Loadouts.Add(Saved);
	}
	return Data;
}

void ULDWeaponModComponent::ImportState(const FLDWeaponModSaveData& Data)
{
	// 快照旧方案，恢复后只广播实际变化的槽；读档不标脏、不动背包。
	const TMap<FName, FLDWeaponModLoadout> OldLoadouts = Loadouts;
	Loadouts.Reset();

	for (const FLDWeaponModLoadoutSaveData& Saved : Data.Loadouts)
	{
		if (Saved.WeaponId.IsNone()) continue;
		if (Loadouts.Contains(Saved.WeaponId)) continue; // 同武器重复条目只认首条
		FLDWeaponModLoadout Restored;
		Restored.WeaponType = Saved.WeaponType;
		for (int32 i = 0; i < 4 && i < Saved.ModItemIds.Num(); ++i)
		{
			const FName ModItemId = Saved.ModItemIds[i];
			if (ModItemId.IsNone()) continue;
			FLDWeaponModDef Def;
			if (!FindModDef(ModItemId, Def)) continue; // 未知/已下线配件跳过，不崩
			if (SlotIndex(Def.Slot) != i) continue;    // 槽位与定义不符（坏档/串槽）跳过
			if (!Def.AllowsWeaponType(Saved.WeaponType)) continue; // 类型不适用跳过
			Restored.ModItemIds[i] = ModItemId;
		}
		if (!Restored.IsEmpty())
		{
			Loadouts.Add(Saved.WeaponId, Restored);
		}
	}

	// 逐武器逐槽 diff 广播（旧有新无、新有旧无、换件都覆盖）
	TSet<FName> WeaponIds;
	for (const TPair<FName, FLDWeaponModLoadout>& Pair : OldLoadouts) WeaponIds.Add(Pair.Key);
	for (const TPair<FName, FLDWeaponModLoadout>& Pair : Loadouts) WeaponIds.Add(Pair.Key);
	for (const FName& WeaponId : WeaponIds)
	{
		const FLDWeaponModLoadout* Old = OldLoadouts.Find(WeaponId);
		const FLDWeaponModLoadout* New = Loadouts.Find(WeaponId);
		for (int32 i = 0; i < 4; ++i)
		{
			const ELDWeaponModSlot Slot = static_cast<ELDWeaponModSlot>(i);
			const FName OldId = Old ? Old->GetMod(Slot) : NAME_None;
			const FName NewId = New ? New->GetMod(Slot) : NAME_None;
			if (OldId != NewId)
			{
				OnModsChanged.Broadcast(WeaponId, Slot, OldId, NewId);
			}
		}
	}
}

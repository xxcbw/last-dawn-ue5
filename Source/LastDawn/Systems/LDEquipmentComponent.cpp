#include "Systems/LDEquipmentComponent.h"
#include "Systems/LDSaveGameEx.h"
#include "Systems/LDSaveSubsystem.h"
#include "World/LDRadiationZone.h" // 防辐射服防护上报（静态共享口）

ULDEquipmentComponent::ULDEquipmentComponent()
{
	PrimaryComponentTick.bCanEverTick = false; // 事件驱动，不轮询（手机省电）
	Equipped.SetNum(3);
}

void ULDEquipmentComponent::BeginPlay()
{
	Super::BeginPlay();
	EnsureInitialized();
	// 清掉上一局/PIE 残留的本来源防护贡献（读档恢复会在
	// ImportState 再上报；新局空槽上报 0 即移除）。
	RefreshRadiationProtection();
}

void ULDEquipmentComponent::EnsureInitialized()
{
	if (Equipped.Num() != 3) Equipped.SetNum(3);
}

bool ULDEquipmentComponent::IsValidSlot(ELDArmorSlot Slot)
{
	return Slot == ELDArmorSlot::Head || Slot == ELDArmorSlot::Body || Slot == ELDArmorSlot::Legs;
}

int32 ULDEquipmentComponent::SlotIndex(ELDArmorSlot Slot)
{
	return static_cast<int32>(Slot); // Head=0 / Body=1 / Legs=2（None 不得传入）
}

const TMap<FName, FLDArmorDef>& ULDEquipmentComponent::DefaultArmorDefs()
{
	// 内置默认护甲表（兜底）：护甲防御/耐久的约定 Id 与数值，
	// 物品表已按这些 Id 登记 FLDItemDef（图标/配方同批补齐），本表只保留防御/耐久口径。
	// 四档：布衣（前期保命）总防御 16，皮革（狩猎+鞣制中档）
	// 总防御 24，丝绸内衬皮甲（养蚕+鞣制高级档，2027-01-02
	// 丝绸下游批）总防御 28，废铁（中期）总防御 32；配合
	// DefenseScaleConstant=60，减伤约 21% / 29% / 32% / 35%，
	// 上限 75% 钳制。皮革耐久取布衣/废铁中点（90/120/105）；
	// 丝绸内衬耐久取皮革/废铁中点附近（105/140/125），
	// 负重却低于皮革套（物品表口径，见 Docs/SilkDownstream.md）。
	// 防辐射服占 Body 槽：防御 6（低于布夹克 7/废铁胸甲 14）
	// 换辐射防护 0.65——2 级区累积 0.8/s 降到约 0.28/s、
	// 3 级核心区 1.6/s 降到约 0.56/s，仍须配抗辐射片。
	static const TMap<FName, FLDArmorDef> Defs = []()
	{
		TMap<FName, FLDArmorDef> M;
		auto Add = [&M](const TCHAR* Id, ELDArmorSlot Slot, float Defense, float MaxDurability,
			float RadiationProtection = 0.f)
		{
			FLDArmorDef D;
			D.Slot = Slot;
			D.Defense = Defense;
			D.MaxDurability = MaxDurability;
			D.RadiationProtection = RadiationProtection;
			M.Add(FName(Id), D);
		};
		// —— 布衣套（ClothCap 布帽 / ClothJacket 布夹克 / ClothPants 布长裤）——
		Add(TEXT("ClothCap"),    ELDArmorSlot::Head, 4.f,  60.f);
		Add(TEXT("ClothJacket"), ELDArmorSlot::Body, 7.f,  80.f);
		Add(TEXT("ClothPants"),  ELDArmorSlot::Legs, 5.f,  70.f);
		// —— 皮革套（LeatherCap 皮帽 / LeatherJacket 皮夹克 /
		// LeatherPants 皮裤，2027-01-01 皮革护甲批：布衣与废铁
		// 之间的中档，逐件防御/耐久均介于同槽布衣与废铁之间）——
		Add(TEXT("LeatherCap"),    ELDArmorSlot::Head, 6.f,  90.f);
		Add(TEXT("LeatherJacket"), ELDArmorSlot::Body, 10.f, 120.f);
		Add(TEXT("LeatherPants"),  ELDArmorSlot::Legs, 8.f,  105.f);
		// —— 丝绸内衬皮甲套（LeatherSilkCap 丝绸内衬皮帽 /
		// LeatherSilkJacket 丝绸内衬皮夹克 / LeatherSilkPants
		// 丝绸内衬皮裤，2027-01-02 丝绸下游批：逐件防御介于
		// 同槽皮革与废铁之间，耐久皮革/废铁中点附近；无辐射
		// 防护。FLDArmorDef 无移速/体力字段，轻便只体现在
		// 物品负重低于皮革套，不另编加成）——
		Add(TEXT("LeatherSilkCap"),    ELDArmorSlot::Head, 7.f,  105.f);
		Add(TEXT("LeatherSilkJacket"), ELDArmorSlot::Body, 12.f, 140.f);
		Add(TEXT("LeatherSilkPants"),  ELDArmorSlot::Legs, 9.f,  125.f);
		// —— 废铁套（ScrapHelmet 废铁头盔 / ScrapChestplate 废铁胸甲 / ScrapLeggings 废铁护腿）——
		Add(TEXT("ScrapHelmet"),     ELDArmorSlot::Head, 8.f,  120.f);
		Add(TEXT("ScrapChestplate"), ELDArmorSlot::Body, 14.f, 160.f);
		Add(TEXT("ScrapLeggings"),   ELDArmorSlot::Legs, 10.f, 140.f);
		// —— 防辐射服（Body 槽，与胸甲二选一）——
		Add(TEXT("HazmatSuit"),      ELDArmorSlot::Body, 6.f,  120.f, 0.65f);
		// —— 迷彩外套（CamoJacket，2027-01-02 染坊批：
		// Body 槽单件，防御 8.5/耐久 100 介于布夹克 7/80 与
		// 皮夹克 10/120 之间，迷彩布 x2+纤维 x2 工作台缝制
		// 见 LDCraftingComponent。隐蔽加成已接（集成批）：
		// 主角装备变更时经 ULDStealthComponent 装备修正口
		// 写 0.85（脱下恢复 1.0），见 Docs/DyeVat.md）——
		Add(TEXT("CamoJacket"),      ELDArmorSlot::Body, 8.5f, 100.f);
		// —— 迷彩帽/迷彩裤（CamoCap/CamoPants，2027-01-02
		// 迷彩套装批，与迷彩外套凑整套，见 Docs/CamoSet.md）：
		// 帽 Head 防御 5.5/耐久 80 介于布帽 4/60 与皮帽
		// 6/90 之间；裤 Legs 防御 6.5/耐久 88 为布长裤
		// 5/70 与皮裤 8/105 的中点附近。整套总防御
		// 5.5+8.5+6.5=20.5，介于布衣套 16 与皮革套 24
		// 之间（减伤约 25%）。隐蔽倍率帽 x0.93/裤 x0.92
		// 与外套 x0.85 连乘钳下限 0.65（整套约 0.727），
		// 主角装备变更事件重算写潜行组件装备修正口；
		// FLDArmorDef 无隐蔽字段，不在此表编数值。配方
		// 工作台吃迷彩布 DyedCloth+Fiber 见
		// LDCraftingComponent。已穿随现有装备存档按
		// ItemId+耐久落盘，不升存档版本——
		Add(TEXT("CamoCap"),         ELDArmorSlot::Head, 5.5f, 80.f);
		Add(TEXT("CamoPants"),       ELDArmorSlot::Legs, 6.5f, 88.f);
		return M;
	}();
	return Defs;
}

bool ULDEquipmentComponent::FindArmorDef(FName ItemId, FLDArmorDef& OutDef) const
{
	if (ItemId.IsNone()) return false;
	const FLDArmorDef* Found = ArmorDefOverrides.Find(ItemId);
	if (!Found) Found = DefaultArmorDefs().Find(ItemId);
	if (!Found) return false; // 未知 Id / 非护甲物品（资源/消耗品/工具等）
	// 定义合法性校验：坏配置（蓝图填错）拒绝装备，不崩、不产生无敌护甲。
	if (!IsValidSlot(Found->Slot) || Found->MaxDurability <= 0.f || Found->Defense < 0.f)
	{
		return false;
	}
	OutDef = *Found;
	return true;
}

bool ULDEquipmentComponent::IsArmorItem(FName ItemId) const
{
	FLDArmorDef Def;
	return FindArmorDef(ItemId, Def);
}

bool ULDEquipmentComponent::GetArmorSlotForItem(FName ItemId, ELDArmorSlot& OutSlot) const
{
	FLDArmorDef Def;
	if (!FindArmorDef(ItemId, Def))
	{
		OutSlot = ELDArmorSlot::None;
		return false;
	}
	OutSlot = Def.Slot;
	return true;
}

void ULDEquipmentComponent::SetSlotState(ELDArmorSlot Slot, const FLDEquippedArmor& NewState, bool bMarkDirty)
{
	EnsureInitialized();
	const FName OldItemId = Equipped[SlotIndex(Slot)].ItemId;
	Equipped[SlotIndex(Slot)] = NewState;
	// 广播前先上报防护，监听方查辐射防护时已是新状态
	// （穿/卸/损坏自动卸下都经此入口）。
	RefreshRadiationProtection();
	OnEquipmentChanged.Broadcast(Slot, OldItemId, NewState.ItemId);
	if (bMarkDirty) ULDSaveSubsystem::MarkDirty(GetWorld());
}

bool ULDEquipmentComponent::EquipArmor(FName ItemId)
{
	FLDArmorDef Def;
	if (!FindArmorDef(ItemId, Def)) return false;
	return EquipArmorWithDurability(ItemId, Def.MaxDurability);
}

bool ULDEquipmentComponent::EquipArmorWithDurability(FName ItemId, float Durability)
{
	FLDArmorDef Def;
	if (!FindArmorDef(ItemId, Def)) return false;
	if (Durability <= 0.f) return false; // 已损坏的护甲不允许装备
	FLDEquippedArmor NewState;
	NewState.ItemId = ItemId;
	NewState.MaxDurability = Def.MaxDurability;
	NewState.CurrentDurability = FMath::Clamp(Durability, 0.f, Def.MaxDurability);
	SetSlotState(Def.Slot, NewState, true); // 同槽替换：旧件经委托 OldItemId 交集成层
	return true;
}

bool ULDEquipmentComponent::UnequipArmor(ELDArmorSlot Slot)
{
	if (!IsValidSlot(Slot)) return false;
	EnsureInitialized();
	if (Equipped[SlotIndex(Slot)].IsEmpty()) return false;
	SetSlotState(Slot, FLDEquippedArmor(), true);
	return true;
}

void ULDEquipmentComponent::UnequipAllArmor()
{
	for (ELDArmorSlot Slot : { ELDArmorSlot::Head, ELDArmorSlot::Body, ELDArmorSlot::Legs })
	{
		UnequipArmor(Slot); // 空槽内部直接返回 false，不广播
	}
}

FLDEquippedArmor ULDEquipmentComponent::GetEquippedArmor(ELDArmorSlot Slot) const
{
	if (!IsValidSlot(Slot) || Equipped.Num() != 3) return FLDEquippedArmor();
	return Equipped[SlotIndex(Slot)];
}

FName ULDEquipmentComponent::GetEquippedItemId(ELDArmorSlot Slot) const
{
	return GetEquippedArmor(Slot).ItemId;
}

bool ULDEquipmentComponent::IsSlotOccupied(ELDArmorSlot Slot) const
{
	return !GetEquippedArmor(Slot).IsEmpty();
}

int32 ULDEquipmentComponent::GetEquippedCount() const
{
	int32 Count = 0;
	for (const FLDEquippedArmor& A : Equipped)
	{
		if (!A.IsEmpty()) ++Count;
	}
	return Count;
}

float ULDEquipmentComponent::GetTotalDefense() const
{
	float Total = 0.f;
	for (const FLDEquippedArmor& A : Equipped)
	{
		if (A.IsEmpty()) continue;
		FLDArmorDef Def;
		if (FindArmorDef(A.ItemId, Def)) Total += Def.Defense;
	}
	return Total;
}

float ULDEquipmentComponent::ComputeReductionFraction(float TotalDefense, float DefenseScale, float MaxReductionFraction)
{
	const float Defense = FMath::Max(0.f, TotalDefense);
	const float Scale = (DefenseScale > 0.f) ? DefenseScale : 60.f; // 非正 Scale 回退默认常数，防除零
	const float Cap = FMath::Clamp(MaxReductionFraction, 0.f, HardMaxReductionFraction);
	const float Fraction = Defense / (Defense + Scale); // 边际递减，堆防御收益越来越低
	return FMath::Min(Fraction, Cap);
}

float ULDEquipmentComponent::ComputeMitigatedDamage(float IncomingDamage, float TotalDefense, float DefenseScale, float MaxReductionFraction)
{
	if (IncomingDamage <= 0.f) return 0.f; // 负伤害（治疗）不经护甲折算，避免放大/反转
	const float Fraction = ComputeReductionFraction(TotalDefense, DefenseScale, MaxReductionFraction);
	return IncomingDamage * (1.f - Fraction);
}

float ULDEquipmentComponent::GetDamageReductionFraction() const
{
	return ComputeReductionFraction(GetTotalDefense(), DefenseScaleConstant, MaxDamageReductionFraction);
}

float ULDEquipmentComponent::MitigateDamage(float IncomingDamage) const
{
	return ComputeMitigatedDamage(IncomingDamage, GetTotalDefense(), DefenseScaleConstant, MaxDamageReductionFraction);
}

bool ULDEquipmentComponent::DamageArmorSlot(ELDArmorSlot Slot, float Amount)
{
	if (!IsValidSlot(Slot) || Amount <= 0.f) return false;
	EnsureInitialized();
	FLDEquippedArmor& A = Equipped[SlotIndex(Slot)];
	if (A.IsEmpty()) return false;
	A.CurrentDurability -= Amount;
	if (A.CurrentDurability <= 0.f)
	{
		// 损坏自动卸下：先广播损坏（集成层播音效/提示），再广播装备变更。
		const FName BrokenId = A.ItemId;
		OnArmorBroken.Broadcast(Slot, BrokenId);
		SetSlotState(Slot, FLDEquippedArmor(), true);
	}
	else
	{
		OnArmorDurabilityChanged.Broadcast(Slot, A.CurrentDurability, A.MaxDurability);
		ULDSaveSubsystem::MarkDirty(GetWorld());
	}
	return true;
}

int32 ULDEquipmentComponent::ApplyHitDurabilityLoss(float IncomingDamage)
{
	if (IncomingDamage <= 0.f) return 0;
	const int32 Count = GetEquippedCount();
	if (Count <= 0) return 0;
	// 被吸收部分才磨护甲；均摊到每件，避免只磨一件或三件全额磨。
	const float Absorbed = IncomingDamage - MitigateDamage(IncomingDamage);
	const float LossPerPiece = Absorbed * FMath::Max(0.f, DurabilityLossPerAbsorbedPoint) / Count;
	if (LossPerPiece <= 0.f) return 0;
	int32 Broken = 0;
	for (ELDArmorSlot Slot : { ELDArmorSlot::Head, ELDArmorSlot::Body, ELDArmorSlot::Legs })
	{
		const FName Before = GetEquippedItemId(Slot);
		if (Before.IsNone()) continue;
		DamageArmorSlot(Slot, LossPerPiece);
		if (GetEquippedItemId(Slot).IsNone()) ++Broken; // 损耗后变空 = 本次损坏
	}
	return Broken;
}

bool ULDEquipmentComponent::RepairArmorSlot(ELDArmorSlot Slot, float Amount)
{
	if (!IsValidSlot(Slot) || Amount <= 0.f) return false;
	EnsureInitialized();
	FLDEquippedArmor& A = Equipped[SlotIndex(Slot)];
	if (A.IsEmpty() || A.CurrentDurability >= A.MaxDurability) return false;
	A.CurrentDurability = FMath::Min(A.MaxDurability, A.CurrentDurability + Amount);
	OnArmorDurabilityChanged.Broadcast(Slot, A.CurrentDurability, A.MaxDurability);
	ULDSaveSubsystem::MarkDirty(GetWorld());
	return true;
}

int32 ULDEquipmentComponent::RepairAllArmor(float AmountPerPiece)
{
	int32 Repaired = 0;
	for (ELDArmorSlot Slot : { ELDArmorSlot::Head, ELDArmorSlot::Body, ELDArmorSlot::Legs })
	{
		if (RepairArmorSlot(Slot, AmountPerPiece)) ++Repaired;
	}
	return Repaired;
}

FLDEquipmentSaveData ULDEquipmentComponent::ExportState() const
{
	FLDEquipmentSaveData Data;
	Data.Slots.SetNum(3);
	for (int32 i = 0; i < 3 && i < Equipped.Num(); ++i)
	{
		Data.Slots[i].ItemId = Equipped[i].ItemId;
		Data.Slots[i].Durability = Equipped[i].IsEmpty() ? 0.f : Equipped[i].CurrentDurability;
	}
	return Data;
}

void ULDEquipmentComponent::ImportState(const FLDEquipmentSaveData& Data)
{
	EnsureInitialized();
	// 先快照旧 Id，恢复后只广播实际变化的槽；读档不标脏。
	FName OldIds[3];
	for (int32 i = 0; i < 3; ++i) OldIds[i] = Equipped[i].ItemId;
	for (int32 i = 0; i < 3; ++i) Equipped[i] = FLDEquippedArmor();

	for (int32 i = 0; i < 3 && i < Data.Slots.Num(); ++i)
	{
		const FLDArmorSlotSaveData& Saved = Data.Slots[i];
		if (Saved.ItemId.IsNone() || Saved.Durability <= 0.f) continue;
		FLDArmorDef Def;
		if (!FindArmorDef(Saved.ItemId, Def)) continue; // 未知/已下线物品跳过，不崩
		if (SlotIndex(Def.Slot) != i) continue;          // 槽位与定义不符（坏档/串槽）跳过
		FLDEquippedArmor Restored;
		Restored.ItemId = Saved.ItemId;
		Restored.MaxDurability = Def.MaxDurability;
		Restored.CurrentDurability = FMath::Clamp(Saved.Durability, 0.f, Def.MaxDurability);
		Equipped[i] = Restored;
	}

	// 读档恢复后重报防护（防护不入档，见辐射区存档注释）；
	// 广播前上报与 SetSlotState 同口径。
	RefreshRadiationProtection();
	for (int32 i = 0; i < 3; ++i)
	{
		if (OldIds[i] != Equipped[i].ItemId)
		{
			OnEquipmentChanged.Broadcast(static_cast<ELDArmorSlot>(i), OldIds[i], Equipped[i].ItemId);
		}
	}
}

void ULDEquipmentComponent::RefreshRadiationProtection()
{
	EnsureInitialized();
	// 三槽边际递减合成：总阻挡 = 1 - Π(1 - 各件防护)，
	// 与辐射区多来源合成同口径；当前只有防辐射服有防护，
	// 将来头/腿出防护件自动叠加不改本函数。
	float Remaining = 1.f;
	for (const FLDEquippedArmor& A : Equipped)
	{
		if (A.IsEmpty()) continue;
		FLDArmorDef Def;
		if (FindArmorDef(A.ItemId, Def))
		{
			Remaining *= (1.f - FMath::Clamp(Def.RadiationProtection, 0.f, 1.f));
		}
	}
	ALDRadiationZone::SetSharedProtectionContribution(
		FName(TEXT("EquipmentArmor")), 1.f - Remaining);
}

void ULDEquipmentComponent::ExportToSave(ULDSaveGameEx* Save) const
{
	if (Save) Save->EquipmentData = ExportState();
}

void ULDEquipmentComponent::ImportFromSave(const ULDSaveGameEx* Save)
{
	// 旧档（v5 及以前）EquipmentData 为默认空 Slots，ImportState
	// 逐槽跳过、恢复为空槽，与旧档实际状态一致；新档恢复三槽
	// 已装备护甲与耐久（校验/钳制见 ImportState）。
	if (Save) ImportState(Save->EquipmentData);
}

#pragma once
#include "CoreMinimal.h"
#include "Engine/DataTable.h"
#include "Engine/Texture2D.h"
#include "LDItemTypes.generated.h"

// ============================================================================
// 物品基础类型（数据驱动）
// - 物品定义走 UDataTable（行结构 FLDItemDef），策划在编辑器改表，不改代码。
// - 未配表时回退到 LDItemTypes.cpp 里的内置默认表，保证骨架可直接玩。
// - ItemId 沿用现有口径：Wood / Stone / Scrap / Fiber / Herb / Food /
//   CleanWater，与 LDGatherable.ResourceName、LDBuildPiece.CostResource、
//   ALDPlayerCharacter.Inventory 的键完全一致，旧存档可直接迁移。
// ============================================================================

UENUM(BlueprintType)
enum class ELDItemCategory : uint8
{
	Resource,    // 原材料（木/石/废铁/纤维）
	Consumable,  // 食物/水/药品，可进快捷栏使用
	Tool,        // 工具/武器（不堆叠或低堆叠）
	BuildKit,    // 建造套件
	QuestItem,   // 任务物品（不可丢弃/出售）
	Misc
};

UENUM(BlueprintType)
enum class ELDItemQuality : uint8
{
	Common, Uncommon, Rare, Epic, Legendary
};

// 一组「物品 x 数量」，配方材料、建造造价、任务奖励共用。
USTRUCT(BlueprintType)
struct LASTDAWN_API FLDItemAmount
{
	GENERATED_BODY()
	UPROPERTY(EditAnywhere, BlueprintReadWrite) FName ItemId = NAME_None;
	UPROPERTY(EditAnywhere, BlueprintReadWrite) int32 Count = 0;
	FLDItemAmount() = default;
	FLDItemAmount(FName InId, int32 InCount) : ItemId(InId), Count(InCount) {}
};

// 物品定义（DataTable 行）。行名即 ItemId。
USTRUCT(BlueprintType)
struct LASTDAWN_API FLDItemDef : public FTableRowBase
{
	GENERATED_BODY()
	UPROPERTY(EditAnywhere, BlueprintReadWrite) FText DisplayName;
	UPROPERTY(EditAnywhere, BlueprintReadWrite) FText Description;
	UPROPERTY(EditAnywhere, BlueprintReadWrite) ELDItemCategory Category = ELDItemCategory::Resource;
	UPROPERTY(EditAnywhere, BlueprintReadWrite) ELDItemQuality Quality = ELDItemQuality::Common;
	// 单格最大堆叠；1 = 不可堆叠（工具类）
	UPROPERTY(EditAnywhere, BlueprintReadWrite, meta = (ClampMin = "1")) int32 MaxStack = 99;
	// 单件负重（kg 口径，仅数值）
	UPROPERTY(EditAnywhere, BlueprintReadWrite, meta = (ClampMin = "0")) float Weight = 0.1f;
	// 消耗品效果（使用时加到 ULDSurvivalComponent，非消耗品留 0）
	UPROPERTY(EditAnywhere, BlueprintReadWrite) float RestoreHealth = 0.f;
	UPROPERTY(EditAnywhere, BlueprintReadWrite) float RestoreFood = 0.f;
	UPROPERTY(EditAnywhere, BlueprintReadWrite) float RestoreWater = 0.f;
	UPROPERTY(EditAnywhere, BlueprintReadWrite) bool bUsableFromHotbar = false;
	UPROPERTY(EditAnywhere, BlueprintReadWrite) bool bDroppable = true;
	// UI 图标（软引用，手机上按需加载，不常驻内存）。
	// 约定路径 /Game/UI/Icons/T_Icon_<ItemId>（自制 PNG 在
	// Content/UI/Icons/，由 Tools/EditorScripts/import_item_icons.py
	// 导入为 Texture2D；清单见 Docs/AssetManifest.md 自制图标节）。
	// 内置默认表已按约定预填；外部 DataTable 行留空时 UI 侧用
	// LDItems::ResolveIcon 回退到约定路径，不必逐行手填。
	UPROPERTY(EditAnywhere, BlueprintReadWrite) TSoftObjectPtr<UTexture2D> Icon;
};

// 背包一格。Count==0 或 ItemId==None 视为空格。
// 单件耐久（v8 存档起随格落盘）：Durability >= 0 表示本格是带耐久的
// 单件（护甲卸下/丢弃拾回时保留，恒 Count==1、独占一格、不与任何
// 堆叠合并，规则见 ULDInventoryComponent）；Durability < 0（默认 -1）
// 表示无耐久概念——普通堆叠物，以及旧档（<=v7）读入/新制作的护甲
// （穿戴时按满耐久）。0 = 已损坏件（仅坏档/外部写入可能出现，
// 穿戴会被装备组件拒绝，可丢弃清理）。
USTRUCT(BlueprintType)
struct LASTDAWN_API FLDItemStack
{
	GENERATED_BODY()
	UPROPERTY(BlueprintReadOnly) FName ItemId = NAME_None;
	UPROPERTY(BlueprintReadOnly) int32 Count = 0;
	UPROPERTY(BlueprintReadOnly) float Durability = -1.f;
	bool IsEmpty() const { return ItemId.IsNone() || Count <= 0; }
	bool HasDurability() const { return Durability >= 0.f; }
	void Clear() { ItemId = NAME_None; Count = 0; Durability = -1.f; }
};

namespace LDItems
{
	// 旧世币（游商交易货币，World/LDWanderingTrader）：ItemId 唯一
	// 口径，交易/余额显示统一走这里，不散写 TEXT("OldCoin")。
	// 定义在内置默认表（Misc、可堆叠、无负重，见 LDItemTypes.cpp）；
	// 图标未单独生成，ResolveIcon 回退约定路径未命中时 UI 显
	// 分类色块+「旧」字，与其他未导入图标物品同口径。
	inline FName OldCoinItemId()
	{
		static const FName Id(TEXT("OldCoin"));
		return Id;
	}
	// 汽油桶（摩托车燃料，World/LDMotorcycle）：ItemId 唯一口径，
	// 加油扣物（ALDPlayerCharacter::TryRefuelMotorcycle）/游商库存/
	// 工作台提炼配方统一走这里，不散写 TEXT("GasCan")。定义在
	// 内置默认表（Misc、堆叠 5、单件 4kg，见 LDItemTypes.cpp）；
	// 图标 T_Icon_GasCan 已生成（generate_item_icons.py /
	// import_item_icons.py 清单同步，默认表图标 87 件）。
	inline FName GasCanItemId()
	{
		static const FName Id(TEXT("GasCan"));
		return Id;
	}
	// 废铁（摩托维修扣物，ALDPlayerCharacter::TryRepairMotorcycle）：
	// ItemId 唯一口径。定义在内置默认表（Resource、堆叠 99，
	// 见 LDItemTypes.cpp）；既有配方/建造造价表里的字面量
	// TEXT("Scrap") 与此同值，新代码统一走这里不散写。
	inline FName ScrapItemId()
	{
		static const FName Id(TEXT("Scrap"));
		return Id;
	}
	// 木板（武器修理扣物，ULDWeaponModComponent::ComputeRepairCosts）：
	// ItemId 唯一口径。定义在内置默认表（Resource、堆叠 50，
	// 见 LDItemTypes.cpp）；既有配方/建造造价表里的字面量
	// TEXT("Plank") 与此同值，新代码统一走这里不散写。
	inline FName PlankItemId()
	{
		static const FName Id(TEXT("Plank"));
		return Id;
	}
	// 长夜狙击步枪（物品 Id = 武器 WeaponId 同值，改装方案/
	// 存档武器栏按 WeaponId 键）：定义在内置默认表尾部
	// （Tool、单件、Epic，见 LDItemTypes.cpp）；武器参数走
	// ULDWeaponData::CreateSniperRifleData（Combat/LDCombatData.h），
	// 图标 T_Icon_SniperRifle 已生成。新代码统一走这里不散写。
	inline FName SniperRifleItemId()
	{
		static const FName Id(TEXT("SniperRifle"));
		return Id;
	}
	// 7.62 狙击弹（ELDAmmoType::Sniper762 的背包资源名，映射
	// 见 LDCombatStatics::AmmoResourceName）：定义在内置默认
	// 表尾部（Misc、堆叠 50）；图标 T_Icon_Ammo_762 已生成。
	inline FName Ammo762ItemId()
	{
		static const FName Id(TEXT("Ammo_762"));
		return Id;
	}
	// 石斧/木棍（近战武器，物品 Id = 武器 WeaponId 同值，
	// 装备流映射/存档武器栏按此键）：定义在内置默认表
	// 工具段（Tool、单件）；武器参数走 ULDWeaponData::
	// CreateStoneAxeData / CreateWoodenClubData（Combat/
	// LDCombatData.cpp），已登记 ULDCombatComponent 装备
	// 流映射入 0 号近战槽。新代码统一走这里不散写。
	inline FName StoneAxeItemId()
	{
		static const FName Id(TEXT("StoneAxe"));
		return Id;
	}
	inline FName WoodenClubItemId()
	{
		static const FName Id(TEXT("WoodenClub"));
		return Id;
	}
	// 木弓（弓类武器，物品 Id = 武器 WeaponId 同值，
	// 装备流映射/存档武器栏按此键）：定义在内置默认表
	// 尾部（Tool、单件、Uncommon，见 LDItemTypes.cpp）；
	// 武器参数走 ULDWeaponData::CreateWoodenBowData
	// （Combat/LDCombatData.cpp，满蓄 45 伤、逐发从背包
	// 取 Ammo_Arrow、无弹匣），已登记 ULDCombatComponent
	// 装备流映射入 1 号弓槽（ALDBowWeapon），工作台配方
	// 见 LDCraftingComponent，图标 T_Icon_WoodenBow 已
	// 生成（默认表图标现 87 件）。新代码统一走这里不散写。
	inline FName WoodenBowItemId()
	{
		static const FName Id(TEXT("WoodenBow"));
		return Id;
	}
	// 有机肥（堆肥箱产出，World/LDCompostBin；作物施肥
	// 扣物在主角作物分支）：ItemId 唯一口径。定义在内置
	// 默认表尾部（Resource、堆叠 20，见 LDItemTypes.cpp）；
	// 图标 T_Icon_Fertilizer 已生成（默认表图标现 87 件）。
	// 新代码统一走这里不散写。
	inline FName FertilizerItemId()
	{
		static const FName Id(TEXT("Fertilizer"));
		return Id;
	}
	// 查物品定义：优先外部 DataTable（可为 nullptr），缺行时回退内置默认表。
	// 返回 nullptr 表示未知物品，调用方必须处理（拒绝入包，避免脏数据）。
	LASTDAWN_API const FLDItemDef* FindDef(FName ItemId, const UDataTable* Table);
	// 内置默认表（与 DataTable 同结构，供无表骨架与单元逻辑使用）
	LASTDAWN_API const TMap<FName, FLDItemDef>& DefaultDefs();
	// 图标约定软路径：/Game/UI/Icons/T_Icon_<ItemId>（ItemId=None 返回空路径）
	LASTDAWN_API FSoftObjectPath IconSoftPath(FName ItemId);
	// 解析物品图标供 UI 显示：优先定义表 Icon 字段，留空回退约定路径；
	// 同步加载（256 小图、格子数量有限，打开背包时一次性解析可接受），
	// 资产未导入/未知物品返回 nullptr，调用方回退分类色块占位。
	// 背包格子与快捷栏 FLDHotbarSlotData::Icon 统一走这里。
	LASTDAWN_API UTexture2D* ResolveIcon(FName ItemId, const UDataTable* Table);
}

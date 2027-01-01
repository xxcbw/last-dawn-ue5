#pragma once
#include "CoreMinimal.h"
#include "Engine/DataAsset.h"
#include "Combat/LDCombatTypes.h"
#include "LDCombatData.generated.h"

class UStaticMesh;
class UAnimMontage;
class USoundBase;
class ALDProjectile;

// 数值全部数据驱动：武器/感染者/Boss 各一个 DataAsset，调平衡只改资产不改代码。
// 在编辑器 Content/Combat/Data 下右键 Miscellaneous -> Data Asset 创建。
// 建议初始数值表见同目录 README.md。

// 武器配置（近战/弓/枪共用一份结构，按 WeaponType 取用对应字段）
UCLASS(BlueprintType)
class LASTDAWN_API ULDWeaponData : public UPrimaryDataAsset
{
	GENERATED_BODY()
public:
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Weapon") FName WeaponId = TEXT("Weapon_None");
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Weapon") FText DisplayName;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Weapon") ELDWeaponType WeaponType = ELDWeaponType::Melee;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Weapon") ELDDamageType DamageType = ELDDamageType::Melee;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Weapon|Damage") float BaseDamage = 25.f;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Weapon|Damage") float HeadshotMultiplier = 1.f;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Weapon|Damage") float KnockbackImpulse = 200.f;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Weapon|Damage") float StaggerPower = 10.f;
	// 有效射程（cm）：近战=挥砍半径，枪/弓=最大命中距离
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Weapon|Damage") float Range = 200.f;
	// 枪械衰减：此距离内全伤，Range 处衰减到 FalloffMinFraction
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Weapon|Damage") float FullDamageRange = 1500.f;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Weapon|Damage", meta = (ClampMin = "0.0", ClampMax = "1.0")) float FalloffMinFraction = 0.4f;

	// 攻击间隔（秒）：近战=挥砍间隔，枪=射速，弓=最小射击间隔（不含拉弓）
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Weapon|Fire") float FireInterval = 0.6f;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Weapon|Fire") bool bAutomatic = false; // 枪械连发
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Weapon|Fire") int32 PelletsPerShot = 1; // 霰弹 >1
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Weapon|Fire") float SpreadDegrees = 1.5f;
	// 每次攻击体力消耗（近战/拉弓；枪械一般 0）
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Weapon|Fire") float StaminaCost = 8.f;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Weapon|Ammo") ELDAmmoType AmmoType = ELDAmmoType::None;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Weapon|Ammo") int32 MagazineSize = 0; // 0 = 无弹匣（近战/弓逐发取箭）
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Weapon|Ammo") float ReloadSeconds = 1.8f;

	// 本体自带瞄准镜倍率（狙击类武器填 4/8 等）：0 = 无本体镜。
	// 开镜判定 ULDScopeWidget::ResolveMagnification：装了瞄具
	// 以瞄具倍率为准（红点 1.0 不进镜面），无瞄具才用本字段；
	// >=1.5 显示圆形镜面遮罩并按倍率换算相机 FOV（不叠其它
	// 缩放）。长夜狙击步枪默认本体 4 倍镜（见下方
	// CreateSniperRifleData），装 Scope4x 配件同倍、装红点
	// 按红点 1 倍不开镜面，是玩家配装选择。
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Weapon|Scope",
		meta = (ClampMin = "0.0", ClampMax = "12.0")) float ScopeMagnification = 0.f;

	// 耐久：MaxDurability 0 = 不损坏；每次攻击扣 DurabilityPerUse，归零武器损坏不可用（可修理，修理逻辑在背包/制作线）
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Weapon|Durability") float MaxDurability = 100.f;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Weapon|Durability") float DurabilityPerUse = 1.f;
	// 耐久低于此比例时伤害打折（钝刃），0 = 不打折
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Weapon|Durability", meta = (ClampMin = "0.0", ClampMax = "1.0")) float WornThresholdFraction = 0.2f;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Weapon|Durability", meta = (ClampMin = "0.0", ClampMax = "1.0")) float WornDamageFraction = 0.6f;

	// 近战：挥砍扇形半角（度），扇形外不命中
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Weapon|Melee") float MeleeArcHalfAngle = 70.f;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Weapon|Melee") int32 MeleeMaxTargets = 3;

	// 弓：拉满弓时间、箭速（cm/s）、未拉满时伤害/箭速比例下限、箭矢回收率
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Weapon|Bow") float BowDrawSeconds = 0.9f;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Weapon|Bow") float ArrowSpeed = 3200.f;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Weapon|Bow", meta = (ClampMin = "0.0", ClampMax = "1.0")) float BowMinChargeFraction = 0.35f;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Weapon|Bow", meta = (ClampMin = "0.0", ClampMax = "1.0")) float ArrowRecoverChance = 0.5f;

	// 表现（软引用，按需加载，省手机内存；为空则跳过对应表现）
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Weapon|Visual") TSoftObjectPtr<UStaticMesh> Mesh;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Weapon|Visual") TSoftObjectPtr<UAnimMontage> AttackMontage;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Weapon|Visual") TSoftObjectPtr<USoundBase> AttackSound;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Weapon|Visual") TSoftObjectPtr<USoundBase> ReloadSound;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Weapon|Visual") TSoftObjectPtr<USoundBase> EmptyClickSound;
	// 弓箭/投射物类（走对象池）；枪械即时命中不用
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Weapon|Visual") TSubclassOf<ALDProjectile> ProjectileClass;

	// 长夜狙击步枪默认参数（2027-01-01 狙击线）。工程现有
	// 枪械（手枪/步枪/霰弹）只有 Combat/README.md 建议数值
	// 表、DataAsset 待编辑器建，无代码登记表；本工厂给狙击
	// 枪一份代码侧权威默认值，集成装配时二选一：直接
	// ALDRangedWeapon::InitWeapon(CreateSniperRifleData(Outer), Owner)
	// 入武器栏，或在编辑器建 DataAsset 时逐字段照抄后删本
	// 工厂调用（数值以本处为准、别两处各改一份）。
	// WeaponId 与物品 Id 同值 SniperRifle（LDItems::
	// SniperRifleItemId，改装方案/存档武器栏按此键）。
	// 定位对照 README 建议表：步枪 24 伤/0.11s/30 发，狙击
	// 120 伤（普通感染者 80 血一发躯干、坦克 650 血子弹
	// 抗性 0.5 需多发爆头）/1.6s 栓动/5 发小弹匣/换弹 3.2s，
	// 射程 120m（FullDamageRange 80m 内全伤、120m 处衰减
	// 到 70%，远射不打折太狠是狙击的饭碗），散布 0.15°
	// （开镜屏息基本指哪打哪，腰射靠散布惩罚），爆头倍率
	// 2.0 与步枪同口径（再乘受击方弱点倍率），击退/硬直
	// 拉高体现大口径。默认本体 4 倍镜（ScopeMagnification
	// =4，配方吃 1 个 Scope4x 作本体镜，见制作组件）。
	// ⚠️ 后坐：工程无后坐字段（改装系统注释已明示「后坐」
	// 以散布承载、开火震屏按枪械统一 1.0 倍，见
	// LDCameraShake::PlayWeaponFireShake），本数据不编造
	// 无人消费的字段；狙击大后坐手感（震屏倍率/枪口上跳）
	// 待集成给 ULDWeaponData 加字段并在 LDWeaponBase 消费。
	// 骨架值待真机手玩回校，未编译验证。
	static ULDWeaponData* CreateSniperRifleData(UObject* Outer)
	{
		ULDWeaponData* Data = NewObject<ULDWeaponData>(Outer,
			TEXT("WeaponData_SniperRifle"));
		Data->WeaponId = TEXT("SniperRifle");
		Data->DisplayName = FText::FromString(TEXT("长夜狙击步枪"));
		Data->WeaponType = ELDWeaponType::Gun;
		Data->DamageType = ELDDamageType::Bullet;
		Data->BaseDamage = 120.f;
		Data->HeadshotMultiplier = 2.f;
		Data->KnockbackImpulse = 600.f;
		Data->StaggerPower = 60.f;
		Data->Range = 12000.f;
		Data->FullDamageRange = 8000.f;
		Data->FalloffMinFraction = 0.7f;
		Data->FireInterval = 1.6f;
		Data->bAutomatic = false;
		Data->PelletsPerShot = 1;
		Data->SpreadDegrees = 0.15f;
		Data->StaminaCost = 0.f;
		Data->AmmoType = ELDAmmoType::Sniper762;
		Data->MagazineSize = 5;
		Data->ReloadSeconds = 3.2f;
		Data->ScopeMagnification = 4.f;
		Data->MaxDurability = 130.f;
		Data->DurabilityPerUse = 1.5f;
		return Data;
	}

	// 近战/弓代码侧参数工厂（2027-01-01 近战弓登记批）。
	// 与 CreateSniperRifleData 同口径：代码侧权威默认值，
	// 集成装配二选一（直接 InitWeapon(工厂(Outer), Owner)
	// 入武器栏，或编辑器建 DataAsset 逐字段照抄后删工厂
	// 调用），数值只改一处。定义在 LDCombatData.cpp（弓
	// 工厂要给 ProjectileClass 填 ALDProjectile 具体类，
	// 本头只有前置声明，内联定义拿不到完整类型）。
	// WeaponId 与物品 Id 同值（装备流映射/存档武器栏按
	// 此键，见 ULDCombatComponent 映射表）。
	// 石斧 StoneAxe / 木棍 WoodenClub：物品已在默认表
	// （Tool 单件，LDItems::StoneAxeItemId /
	// WoodenClubItemId），已登记装备流映射入 0 号近战槽。
	// 木弓 WoodenBow：物品已登记（2027-01-01 弓物品
	// 登记批，默认表尾部 Tool 单件 Uncommon，
	// LDItems::WoodenBowItemId + 工作台配方 Wood x6 /
	// Fiber x3 + 图标 T_Icon_WoodenBow），已登记装备流
	// 映射入 1 号弓槽（ALDBowWeapon），卸下带耐久返还、
	// 读档按 WeaponId 重建，存档不升版。
	static ULDWeaponData* CreateStoneAxeData(UObject* Outer);
	static ULDWeaponData* CreateWoodenClubData(UObject* Outer);
	static ULDWeaponData* CreateWoodenBowData(UObject* Outer);
};

// 感染者种类配置：一种一个 DataAsset，ULDInfectedSpeciesComponent 把数值灌进现有
// ALDInfectedCharacter（生存组件/移动/攻击字段），不改现有类。
UCLASS(BlueprintType)
class LASTDAWN_API ULDInfectedData : public UPrimaryDataAsset
{
	GENERATED_BODY()
public:
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Infected") ELDInfectedSpecies Species = ELDInfectedSpecies::Common;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Infected") FText DisplayName;
	// 夜袭刷怪预算消耗（见 ALDNightRaidManager）：越强越贵
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Infected") int32 SpawnBudgetCost = 1;
	// 预算选怪权重（同价位内抽取概率）
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Infected") float SpawnWeight = 1.f;
	// 最早出现天数（夜袭第几天起才刷）
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Infected") int32 MinRaidDay = 1;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Infected|Stats") float MaxHealth = 80.f;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Infected|Stats") float MoveSpeedDay = 380.f;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Infected|Stats") float MoveSpeedNight = 460.f;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Infected|Stats") float AttackDamage = 12.f;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Infected|Stats") float AttackRange = 180.f;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Infected|Stats") float AttackCooldown = 1.2f;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Infected|Stats") float SightRangeDay = 2200.f;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Infected|Stats") float SightRangeNight = 3200.f;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Infected|Stats") float ModelScale = 1.f;

	// 受击：弱点头部倍率、四肢倍率、硬直阈值、击退抗性（0=全吃，1=免疫）
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Infected|Hit") float HeadWeaknessMultiplier = 2.5f;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Infected|Hit") float LimbMultiplier = 0.6f;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Infected|Hit") float StaggerThreshold = 30.f;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Infected|Hit") float StaggerDuration = 0.8f;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Infected|Hit", meta = (ClampMin = "0.0", ClampMax = "1.0")) float KnockbackResistance = 0.f;
	// 伤害类型抗性倍率（未填=1.0；如坦克 Bullet 0.5、喷吐者 Spit 0）
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Infected|Hit") TMap<ELDDamageType, float> Resistances;

	// 特殊行为参数（按种类取用，见 ULDInfectedSpeciesComponent）
	// 疾跑者：扑击距离/扑击速度倍率/扑击冷却
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Infected|Special") float LungeRange = 650.f;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Infected|Special") float LungeSpeedMultiplier = 2.2f;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Infected|Special") float SpecialCooldown = 5.f;
	// 喷吐者：保持距离、喷吐射程/间隔/毒伤（直伤+DoT）
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Infected|Special") float PreferredRange = 1100.f;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Infected|Special") float SpitDamage = 8.f;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Infected|Special") float SpitDamagePerSecond = 3.f;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Infected|Special") float SpitDuration = 4.f;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Infected|Special") float SpitSpeed = 1400.f;
	// 夜行者：夜晚伤害/速度额外倍率，白天速度倍率（昼伏夜出，白天迟缓）
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Infected|Special") float NightDamageMultiplier = 1.6f;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Infected|Special") float DaySpeedMultiplier = 0.55f;
	// 坦克：冲锋速度倍率、冲锋撞击伤害、地面重击半径
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Infected|Special") float ChargeSpeedMultiplier = 1.8f;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Infected|Special") float ChargeImpactDamage = 30.f;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Infected|Special") float SlamRadius = 320.f;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Infected|Loot") TArray<FLDLootEntry> LootTable;
	// 经验/积分（后续成长系统用，先留字段）
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Infected|Loot") int32 ExperienceReward = 10;
};

// Boss 配置：阶段表 + 技能参数，ALDBossCharacter 读取
UCLASS(BlueprintType)
class LASTDAWN_API ULDBossData : public UPrimaryDataAsset
{
	GENERATED_BODY()
public:
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Boss") FName BossId = TEXT("Boss_None");
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Boss") FText DisplayName;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Boss") float MaxHealth = 3000.f;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Boss") float MoveSpeed = 420.f;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Boss") float AttackDamage = 35.f;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Boss") float AttackRange = 260.f;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Boss") float AttackCooldown = 1.6f;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Boss") float ModelScale = 1.8f;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Boss") float HeadWeaknessMultiplier = 1.8f;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Boss") float StaggerThreshold = 400.f; // Boss 很难硬直
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Boss", meta = (ClampMin = "0.0", ClampMax = "1.0")) float KnockbackResistance = 0.9f;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Boss") TMap<ELDDamageType, float> Resistances;

	// 阶段表：按 HealthFractionThreshold 从高到低填（1.0 / 0.66 / 0.33 …）
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Boss|Phases") TArray<FLDBossPhaseConfig> Phases;

	// 技能参数
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Boss|Skills") float ChargeDamage = 45.f;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Boss|Skills") float ChargeSpeedMultiplier = 2.4f;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Boss|Skills") float SlamDamage = 40.f;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Boss|Skills") float SlamRadius = 520.f;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Boss|Skills") float SkillTelegraphSeconds = 0.9f; // 技能前摇（给玩家躲避+播预警表现）
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Boss|Skills") int32 SummonCountPerCast = 4;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Boss|Skills") int32 SpitBarrageCount = 6;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Boss|Skills") float SpitDamage = 14.f;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Boss|Loot") TArray<FLDLootEntry> LootTable;
};

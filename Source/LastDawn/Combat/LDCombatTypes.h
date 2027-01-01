#pragma once
#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "LDCombatTypes.generated.h"

// 战斗系统公共类型（战斗线新增，2026-12-31）。
// 口径与现有工程一致：手机优先、Tick 分级/降频、对象池复用、数值数据驱动。
// ⚠️ 本目录全部代码未编译验证（本机无 UE5），首次在装有 UE5.5 的电脑上编译时需修可能的报错。
// 集成方式见同目录 README.md；本目录不改动任何现有文件。

// 伤害类型：抗性表、受击表现、掉落判定都按此分流
UENUM(BlueprintType)
enum class ELDDamageType : uint8
{
	Melee    UMETA(DisplayName = "近战"),
	Bullet   UMETA(DisplayName = "子弹"),
	Arrow    UMETA(DisplayName = "箭矢"),
	Explosive UMETA(DisplayName = "爆炸"),
	Spit     UMETA(DisplayName = "喷吐/毒液"),
	Fire     UMETA(DisplayName = "火焰"),
	Environment UMETA(DisplayName = "环境/摔落"),
	// 电击追加在枚举尾部，不动既有枚举值（已序列化数值/蓝图引脚稳定）；
	// 目前唯一来源是电网围栏 ALDElectricFence，抗性经受击组件
	// Resistances 表按类型查（无条目 = 倍率 1.0，不改数值）
	Electric UMETA(DisplayName = "电击"),
	// 坠落追加在枚举尾部，不动既有枚举值；唯一来源是主角落地
	// 结算（ALDPlayerCharacter::Landed），死因经受击组件分类为
	// ELDDamageSource::Fall，与陷阱等 Environment 环境伤区分。
	// 护甲不减坠落伤（见受击组件 ApplyDamageInfo），出血概率
	// 复用环境伤口径，骨折按落差单独掷（伤势组件）。
	Fall     UMETA(DisplayName = "坠落")
};

// 命中部位：由骨骼名推导（见 LDCombatStatics::HitZoneFromBone），弱点倍率在受击组件上配
UENUM(BlueprintType)
enum class ELDHitZone : uint8
{
	Body UMETA(DisplayName = "躯干"),
	Head UMETA(DisplayName = "头部(弱点)"),
	Limb UMETA(DisplayName = "四肢")
};

UENUM(BlueprintType)
enum class ELDWeaponType : uint8
{
	Melee  UMETA(DisplayName = "近战"),
	Bow    UMETA(DisplayName = "弓"),
	Gun    UMETA(DisplayName = "枪械")
};

// 弹药种类：与玩家背包资源名一一对应（见 LDCombatStatics::AmmoResourceName），
// 备弹直接存在 ALDPlayerCharacter::Inventory 里，不另开一套计数。
UENUM(BlueprintType)
enum class ELDAmmoType : uint8
{
	None       UMETA(DisplayName = "无"),
	Arrow      UMETA(DisplayName = "箭矢"),
	Pistol9mm  UMETA(DisplayName = "9mm手枪弹"),
	Rifle556   UMETA(DisplayName = "5.56步枪弹"),
	Shotgun12g UMETA(DisplayName = "12号霰弹"),
	// 狙击弹追加在枚举尾部，不动既有枚举值（序列化/蓝图稳定）；
	// 长夜狙击步枪专用（ULDWeaponData::CreateSniperRifleData），
	// 背包物品 Ammo_762 登记在 LDItemTypes.cpp 默认表尾部
	Sniper762  UMETA(DisplayName = "7.62狙击弹")
};

// 感染者种类：普通/疾跑者/坦克/喷吐者/夜行者（+ Boss 单独走 ALDBossCharacter）
UENUM(BlueprintType)
enum class ELDInfectedSpecies : uint8
{
	Common      UMETA(DisplayName = "普通感染者"),
	Runner      UMETA(DisplayName = "疾跑者"),
	Tank        UMETA(DisplayName = "坦克"),
	Spitter     UMETA(DisplayName = "喷吐者"),
	NightStalker UMETA(DisplayName = "夜行者")
};

// 一次伤害的完整描述：武器/投射物/技能组装后交给 ULDDamageReceiverComponent 结算。
// 不用引擎 ApplyDamage 的原因是手机端要省：避免 FDamageEvent 拷贝与全 Actor 广播，
// 且弱点/硬直/击退/抗性需要结构化字段。无受击组件的目标回退到生存组件直扣（兼容旧代码）。
USTRUCT(BlueprintType)
struct LASTDAWN_API FLDDamageInfo
{
	GENERATED_BODY()

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Combat") float BaseDamage = 0.f;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Combat") ELDDamageType DamageType = ELDDamageType::Melee;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Combat") ELDHitZone HitZone = ELDHitZone::Body;
	// 武器自带爆头倍率（与受击方弱点倍率相乘；近战一般 1.0）
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Combat") float HeadshotMultiplier = 1.f;
	// 击退冲量（cm/s 量级，沿 HitDirection 水平推出；0 = 不击退）
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Combat") float KnockbackImpulse = 0.f;
	// 硬直值：累积到受击方阈值触发硬直（打断攻击/冲锋）
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Combat") float StaggerPower = 0.f;
	UPROPERTY(BlueprintReadWrite, Category = "Combat") FVector HitLocation = FVector::ZeroVector;
	UPROPERTY(BlueprintReadWrite, Category = "Combat") FVector HitDirection = FVector::ForwardVector;
	UPROPERTY(BlueprintReadWrite, Category = "Combat") AActor* Instigator = nullptr;
	// 持续伤害（喷吐毒液等）：每秒伤害与持续秒数，0 = 无 DoT
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Combat") float DamagePerSecond = 0.f;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Combat") float DamageDuration = 0.f;
	// 本次结算是否为 DoT 跳伤（受击组件 DotTick 内部置位，外部组装伤害
	// 不要设）：跳伤不播命中/受伤音效——初次命中已播过，每 0.5s 跳一次
	// 再播冲击音会刷屏；扣血/死亡/任务参与判定不受影响。
	UPROPERTY(BlueprintReadWrite, Category = "Combat") bool bIsDotTick = false;
};

// 死亡掉落一条：概率掷骰后生成 LDLootDrop（走对象池），资源名与背包一致
// （木材 Wood / 石头 Stone / 废铁 Scrap / 纤维 Fiber / 草药 Herb / 食料 Food / 净水 Water，
//  弹药见 ELDAmmoType 对应资源名；具体命名以背包线最终定版为准，改这里的数据即可）
USTRUCT(BlueprintType)
struct LASTDAWN_API FLDLootEntry
{
	GENERATED_BODY()

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Loot") FName ResourceName = TEXT("Scrap");
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Loot") int32 MinAmount = 1;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Loot") int32 MaxAmount = 2;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Loot", meta = (ClampMin = "0.0", ClampMax = "1.0")) float Chance = 0.5f;
};

// Boss 一个阶段的配置（数据驱动，见 ULDBossData / ALDBossCharacter）
USTRUCT(BlueprintType)
struct LASTDAWN_API FLDBossPhaseConfig
{
	GENERATED_BODY()

	// 血量比例降到此值以下进入本阶段（第一阶段填 1.0）
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Boss", meta = (ClampMin = "0.0", ClampMax = "1.0")) float HealthFractionThreshold = 1.f;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Boss") float MoveSpeedMultiplier = 1.f;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Boss") float DamageMultiplier = 1.f;
	// 本阶段解锁的技能名（Charge/Slam/Summon/SpitBarrage），技能实现见 ALDBossCharacter
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Boss") TArray<FName> UnlockedSkills;
	// 技能释放间隔（秒，随机抖动 ±25%）
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Boss") float SkillInterval = 6.f;
	// 阶段切换时召唤小怪数（0 = 不召唤）
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Boss") int32 SummonOnEnter = 0;
};

namespace LDCombatStatics
{
	// 弹药 -> 背包资源名
	inline FName AmmoResourceName(ELDAmmoType AmmoType)
	{
		switch (AmmoType)
		{
		case ELDAmmoType::Arrow:      return TEXT("Ammo_Arrow");
		case ELDAmmoType::Pistol9mm:  return TEXT("Ammo_9mm");
		case ELDAmmoType::Rifle556:   return TEXT("Ammo_556");
		case ELDAmmoType::Shotgun12g: return TEXT("Ammo_12g");
		case ELDAmmoType::Sniper762:  return TEXT("Ammo_762");
		default:                      return NAME_None;
		}
	}

	// 骨骼名 -> 命中部位。骨骼命名约定：head/neck 为头，arm/leg/hand/foot 为四肢，其余躯干。
	// 模型导入后若骨骼名不同，只改这里。
	inline ELDHitZone HitZoneFromBone(FName BoneName)
	{
		if (BoneName.IsNone()) return ELDHitZone::Body;
		const FString Name = BoneName.ToString().ToLower();
		if (Name.Contains(TEXT("head")) || Name.Contains(TEXT("neck"))) return ELDHitZone::Head;
		if (Name.Contains(TEXT("arm")) || Name.Contains(TEXT("leg")) ||
			Name.Contains(TEXT("hand")) || Name.Contains(TEXT("foot")) ||
			Name.Contains(TEXT("thigh")) || Name.Contains(TEXT("calf")))
		{
			return ELDHitZone::Limb;
		}
		return ELDHitZone::Body;
	}

	// 距离衰减：FullDamageRange 内全伤，MaxRange 处衰减到 MinFraction，线性插值
	inline float DamageFalloff(float Distance, float FullDamageRange, float MaxRange, float MinFraction)
	{
		if (MaxRange <= FullDamageRange) return 1.f;
		const float Alpha = FMath::Clamp((Distance - FullDamageRange) / (MaxRange - FullDamageRange), 0.f, 1.f);
		return FMath::Lerp(1.f, MinFraction, Alpha);
	}
}

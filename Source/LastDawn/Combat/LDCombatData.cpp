#include "Combat/LDCombatData.h"
#include "Combat/LDProjectile.h"

// 近战/弓武器参数工厂（2027-01-01 近战弓登记批，声明与
// 口径见 LDCombatData.h）。数值对齐 Combat/README.md 建议
// 初始表与现有枪械平衡（手枪 28 伤/0.32s、步枪 24 伤/
// 0.11s 连发、霰弹 9x8/0.9s、狙击 120 伤/1.6s；普通感染
// 者 80 血、硬直阈值 30）：近战省弹药但要贴身吃感染者
// 12 伤反击，单发伤害高于手枪、DPS 低于步枪连发。
// 骨架值待真机手玩回校，未编译验证（本机无 UE5）。

ULDWeaponData* ULDWeaponData::CreateStoneAxeData(UObject* Outer)
{
	// 石斧：README 建议值原样落代码（34 伤/0.65s/耐久 80/
	// 扇形 70°/最多 2 目标/体力 8）。普通感染者 80 血三
	// 斧倒（34x3=102），两斧硬直（20x2>=30 阈值）。
	// Range 210cm：挥砍半径略大于感染者攻击距离 180，
	// 卡距离能先手；爆头倍率 1.0（近战不吃爆头口径，
	// 命中部位只走受击方弱点倍率）。无弹匣无弹药，
	// 装备流弹匣装填/返还自动跳过（MagazineSize=0）。
	ULDWeaponData* Data = NewObject<ULDWeaponData>(Outer,
		TEXT("WeaponData_StoneAxe"));
	Data->WeaponId = TEXT("StoneAxe");
	Data->DisplayName = FText::FromString(TEXT("石斧"));
	Data->WeaponType = ELDWeaponType::Melee;
	Data->DamageType = ELDDamageType::Melee;
	Data->BaseDamage = 34.f;
	Data->HeadshotMultiplier = 1.f;
	Data->KnockbackImpulse = 260.f;
	Data->StaggerPower = 20.f;
	Data->Range = 210.f;
	Data->FireInterval = 0.65f;
	Data->StaminaCost = 8.f;
	Data->AmmoType = ELDAmmoType::None;
	Data->MagazineSize = 0;
	Data->MaxDurability = 80.f;
	Data->DurabilityPerUse = 1.f;
	Data->MeleeArcHalfAngle = 70.f;
	Data->MeleeMaxTargets = 2;
	return Data;
}

ULDWeaponData* ULDWeaponData::CreateWoodenClubData(UObject* Outer)
{
	// 木棍：开局武器（配方只要木材 x4），定位快攻控场而
	// 非伤害——20 伤/0.5s（DPS 40，低于石斧 52），换
	// 扇形 80°/最多 3 目标、击退 380/硬直 26（一棍近
	// 硬直阈值、两棍必硬直）与更低体力 6，夜袭被围时
	// 推开一圈保命。耐久 60 低于石斧（纯木质易损）。
	// ⚠️ 空手兜底现为 25 伤/无冷却/无体力（主角 Attack
	// 扇形直扣），单发高于木棍——空手数值不在本批文件
	// 范围内，未动；集成时建议把空手降到木棍以下（如
	// 12 伤），否则开局武器不如拳头。
	ULDWeaponData* Data = NewObject<ULDWeaponData>(Outer,
		TEXT("WeaponData_WoodenClub"));
	Data->WeaponId = TEXT("WoodenClub");
	Data->DisplayName = FText::FromString(TEXT("木棍"));
	Data->WeaponType = ELDWeaponType::Melee;
	Data->DamageType = ELDDamageType::Melee;
	Data->BaseDamage = 20.f;
	Data->HeadshotMultiplier = 1.f;
	Data->KnockbackImpulse = 380.f;
	Data->StaggerPower = 26.f;
	Data->Range = 200.f;
	Data->FireInterval = 0.5f;
	Data->StaminaCost = 6.f;
	Data->AmmoType = ELDAmmoType::None;
	Data->MagazineSize = 0;
	Data->MaxDurability = 60.f;
	Data->DurabilityPerUse = 1.f;
	Data->MeleeArcHalfAngle = 80.f;
	Data->MeleeMaxTargets = 3;
	return Data;
}

ULDWeaponData* ULDWeaponData::CreateWoodenBowData(UObject* Outer)
{
	// 木弓：README 建议值落代码（满蓄 45 伤/拉弓 0.9s/
	// 爆头 x1.5/箭回收 50%/耐久 60）。满蓄一箭 45、爆头
	// 再乘受击方弱点倍率可秒普通感染者（80 血）；未拉满
	// 按 BowMinChargeFraction 0.35 下限缩放（贴脸速射
	// 约 16 伤）。FireInterval 0.35 是放箭后最小间隔
	// （不含拉弓，防连点速射刷箭）。StaminaCost=0：拉弓
	// 体力走 ALDBowWeapon::DrawStaminaPerSec 持续消耗，
	// 弓 TryFire 不走基类单发体力扣费，填了也无人消费。
	// Range/衰减字段弓不消费（投射物伤害固定、射程由箭
	// 速/重力/寿命决定），填名义值供 HUD/瞄准辅助参考。
	// ProjectileClass 填 C++ 具体类 ALDProjectile：无投
	// 射物类时 ReleaseArrow 会扣箭扣耐久却无箭飞出，工
	// 厂必须给默认值；正式箭模型在蓝图子类换 Mesh 后
	// 可覆盖本字段。物品已登记并接通装备流（2027-01-01
	// 弓物品登记批，见 LDCombatData.h 声明处注释）。
	ULDWeaponData* Data = NewObject<ULDWeaponData>(Outer,
		TEXT("WeaponData_WoodenBow"));
	Data->WeaponId = TEXT("WoodenBow");
	Data->DisplayName = FText::FromString(TEXT("木弓"));
	Data->WeaponType = ELDWeaponType::Bow;
	Data->DamageType = ELDDamageType::Arrow;
	Data->BaseDamage = 45.f;
	Data->HeadshotMultiplier = 1.5f;
	Data->KnockbackImpulse = 150.f;
	Data->StaggerPower = 12.f;
	Data->Range = 6000.f;
	Data->FullDamageRange = 3500.f;
	Data->FalloffMinFraction = 0.5f;
	Data->FireInterval = 0.35f;
	Data->SpreadDegrees = 0.5f;
	Data->StaminaCost = 0.f;
	Data->AmmoType = ELDAmmoType::Arrow;
	Data->MagazineSize = 0; // 逐发从背包取箭（Ammo_Arrow）
	Data->MaxDurability = 60.f;
	Data->DurabilityPerUse = 1.f;
	Data->BowDrawSeconds = 0.9f;
	Data->ArrowSpeed = 3200.f;
	Data->BowMinChargeFraction = 0.35f;
	Data->ArrowRecoverChance = 0.5f;
	Data->ProjectileClass = ALDProjectile::StaticClass();
	return Data;
}

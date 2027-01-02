#include "Systems/LDItemTypes.h"

namespace
{
	FLDItemDef MakeDef(const TCHAR* Id, const TCHAR* Name, ELDItemCategory Cat, int32 MaxStack, float Weight,
		float Heal = 0.f, float Food = 0.f, float Water = 0.f, bool bHotbar = false)
	{
		FLDItemDef D;
		D.DisplayName = FText::FromString(Name);
		// 图标按约定路径预填软引用（资产未导入时解析为 nullptr，UI 回退色块）
		D.Icon = TSoftObjectPtr<UTexture2D>(LDItems::IconSoftPath(FName(Id)));
		D.Category = Cat;
		D.MaxStack = MaxStack;
		D.Weight = Weight;
		D.RestoreHealth = Heal;
		D.RestoreFood = Food;
		D.RestoreWater = Water;
		D.bUsableFromHotbar = bHotbar;
		return D;
	}
}

const TMap<FName, FLDItemDef>& LDItems::DefaultDefs()
{
	static const TMap<FName, FLDItemDef> Defs = []()
	{
		TMap<FName, FLDItemDef> M;
		// —— 原材料（与现有采集/建造键名一致）——
		M.Add(TEXT("Wood"),       MakeDef(TEXT("Wood"), TEXT("木材"), ELDItemCategory::Resource, 99, 0.5f));
		M.Add(TEXT("Stone"),      MakeDef(TEXT("Stone"), TEXT("石头"), ELDItemCategory::Resource, 99, 0.8f));
		M.Add(TEXT("Scrap"),      MakeDef(TEXT("Scrap"), TEXT("废铁"), ELDItemCategory::Resource, 99, 0.6f));
		M.Add(TEXT("Fiber"),      MakeDef(TEXT("Fiber"), TEXT("纤维"), ELDItemCategory::Resource, 99, 0.1f));
		M.Add(TEXT("Herb"),       MakeDef(TEXT("Herb"), TEXT("草药"), ELDItemCategory::Resource, 50, 0.1f));
		M.Add(TEXT("Plank"),      MakeDef(TEXT("Plank"), TEXT("木板"), ELDItemCategory::Resource, 50, 0.8f));
		M.Add(TEXT("DirtyWater"), MakeDef(TEXT("DirtyWater"), TEXT("浑水"), ELDItemCategory::Resource, 20, 0.5f));
		// —— 弹药（备弹存背包，Id 与 LDCombatTypes::AmmoResourceName 一致；
		// 缺定义时采集/掉落 AddItem 会拒绝入包、弹药静默丢失）——
		M.Add(TEXT("Ammo_Arrow"), MakeDef(TEXT("Ammo_Arrow"), TEXT("箭矢"), ELDItemCategory::Misc, 99, 0.05f));
		M.Add(TEXT("Ammo_9mm"),   MakeDef(TEXT("Ammo_9mm"), TEXT("9mm子弹"), ELDItemCategory::Misc, 99, 0.02f));
		M.Add(TEXT("Ammo_556"),   MakeDef(TEXT("Ammo_556"), TEXT("5.56子弹"), ELDItemCategory::Misc, 99, 0.03f));
		M.Add(TEXT("Ammo_12g"),   MakeDef(TEXT("Ammo_12g"), TEXT("12号霰弹"), ELDItemCategory::Misc, 99, 0.05f));
		// —— 消耗品 ——
		M.Add(TEXT("Food"),       MakeDef(TEXT("Food"), TEXT("食料"), ELDItemCategory::Consumable, 20, 0.3f, 0.f, 35.f, 0.f, true));
		M.Add(TEXT("CookedFood"), MakeDef(TEXT("CookedFood"), TEXT("烤食"), ELDItemCategory::Consumable, 20, 0.3f, 5.f, 60.f, 0.f, true));
		M.Add(TEXT("CleanWater"), MakeDef(TEXT("CleanWater"), TEXT("净水"), ELDItemCategory::Consumable, 20, 0.5f, 0.f, 0.f, 50.f, true));
		M.Add(TEXT("Bandage"),    MakeDef(TEXT("Bandage"), TEXT("绷带"), ELDItemCategory::Consumable, 10, 0.1f, 30.f, 0.f, 0.f, true));
		// —— 抗感染（感染值系统 Systems/LDInfectionComponent：降感染量
		// 在该组件药效表，不在此表；背包 UseItemInSlot 已接
		// UseAntiInfectionItem，制作配方与图标已补齐）——
		M.Add(TEXT("AntiInfectionSerum"),  MakeDef(TEXT("AntiInfectionSerum"), TEXT("抗感染药剂"), ELDItemCategory::Consumable, 5, 0.2f, 0.f, 0.f, 0.f, true));
		M.Add(TEXT("DisinfectantBandage"), MakeDef(TEXT("DisinfectantBandage"), TEXT("消毒绷带"), ELDItemCategory::Consumable, 10, 0.1f, 15.f, 0.f, 0.f, true));
		// —— 伤势医疗（2027-01-01 伤势集成批，Systems/
		// LDWoundComponent）：简易夹板固定骨折进恢复期，不回血
		// （RestoreHealth=0，疗效全在伤势组件 TryTreat；无骨折/
		// 已恢复期时 UseItemInSlot 预判不消耗）。堆叠 5、0.4kg、
		// 快捷栏可用；配方随身制作 Plank x1 + Fiber x2、5s
		// （LDCraftingComponent）；图标 T_Icon_SimpleSplint 已生成
		// （默认表图标现 87 件，三处清单同步）——
		FLDItemDef& SimpleSplint = M.Add(TEXT("SimpleSplint"),
			MakeDef(TEXT("SimpleSplint"), TEXT("简易夹板"), ELDItemCategory::Consumable, 5, 0.4f, 0.f, 0.f, 0.f, true));
		SimpleSplint.Description = FText::FromString(
			TEXT("木板加纤维绑带做的简易夹板，骨折时固定伤腿，之后慢慢恢复。"));
		SimpleSplint.Quality = ELDItemQuality::Common;
		// —— 防辐射（辐射区 World/LDRadiationZone：降辐射量在
		// ALDRadiationZone::AntiRadPillReduceAmount，背包
		// UseItemInSlot 已接 ReduceSharedRadiation，辐射为 0
		// 不消耗；配方绑工作台、图标同批补齐。辐射 != 感染，
		// 本药不清感染、抗感染药剂不清辐射）——
		FLDItemDef& AntiRadPill = M.Add(TEXT("AntiRadPill"),
			MakeDef(TEXT("AntiRadPill"), TEXT("抗辐射片"), ELDItemCategory::Consumable, 5, 0.1f, 0.f, 0.f, 0.f, true));
		AntiRadPill.Description = FText::FromString(TEXT("服用后降低体内辐射剂量，进污染区前后都能吃。"));
		AntiRadPill.Quality = ELDItemQuality::Uncommon;
		// —— 工具 ——
		// 石斧/木棍兼近战武器：物品 Id 与 WeaponId 同值
		// （LDItems::StoneAxeItemId / WoodenClubItemId），
		// 武器参数走 ULDWeaponData 工厂（Combat/
		// LDCombatData.cpp），物品->武器栏装备流已接通
		// （2027-01-01，ULDCombatComponent 映射表登记，
		// 背包「装备武器」入 0 号近战槽、卸下带耐久返还；
		// 无弹匣，弹匣装填/返还自动跳过）。木弓同口径已
		// 登记（定义追加表尾不重排，见下方 WoodenBow）。
		M.Add(TEXT("StoneAxe"),   MakeDef(TEXT("StoneAxe"), TEXT("石斧"), ELDItemCategory::Tool, 1, 1.5f));
		M.Add(TEXT("WoodenClub"), MakeDef(TEXT("WoodenClub"), TEXT("木棍"), ELDItemCategory::Tool, 1, 1.0f));
		M.Add(TEXT("Torch"),      MakeDef(TEXT("Torch"), TEXT("火把"), ELDItemCategory::Tool, 5, 0.4f, 0.f, 0.f, 0.f, true));
		// —— 护甲（2026-12-31 装备线：Id 与 LDEquipmentComponent 默认护甲表
		// 约定一致，单件不堆叠；防御/耐久在装备组件表，不在此表）——
		M.Add(TEXT("ClothCap"),        MakeDef(TEXT("ClothCap"), TEXT("布帽"), ELDItemCategory::Tool, 1, 0.3f));
		M.Add(TEXT("ClothJacket"),     MakeDef(TEXT("ClothJacket"), TEXT("布夹克"), ELDItemCategory::Tool, 1, 0.8f));
		M.Add(TEXT("ClothPants"),      MakeDef(TEXT("ClothPants"), TEXT("布长裤"), ELDItemCategory::Tool, 1, 0.6f));
		M.Add(TEXT("ScrapHelmet"),     MakeDef(TEXT("ScrapHelmet"), TEXT("废铁头盔"), ELDItemCategory::Tool, 1, 1.2f));
		M.Add(TEXT("ScrapChestplate"), MakeDef(TEXT("ScrapChestplate"), TEXT("废铁胸甲"), ELDItemCategory::Tool, 1, 3.0f));
		M.Add(TEXT("ScrapLeggings"),   MakeDef(TEXT("ScrapLeggings"), TEXT("废铁护腿"), ELDItemCategory::Tool, 1, 2.0f));
		// 防辐射服：复用 Body 护甲槽（与布夹克/废铁胸甲互斥，
		// 防护系数 0.65 在 LDEquipmentComponent 默认护甲表
		// FLDArmorDef.RadiationProtection，穿戴经装备组件上报
		// 辐射区共享防护；防御低于废铁胸甲，换的是辐射减免）
		FLDItemDef& HazmatSuit = M.Add(TEXT("HazmatSuit"),
			MakeDef(TEXT("HazmatSuit"), TEXT("防辐射服"), ELDItemCategory::Tool, 1, 2.5f));
		HazmatSuit.Description = FText::FromString(TEXT("密封防护服，大幅减缓污染区辐射累积。占身体槽，与胸甲二选一。"));
		HazmatSuit.Quality = ELDItemQuality::Rare;
		// —— 种植/狩猎（2026-12-31：CropSeed 对齐 LDCropPlot 默认种子，
		// RawMeat/Hide/Bone/Feather 对齐 LDWildlifeAnimal 掉落表；
		// 缺定义时收获/掉落入包会被拒，故先登记）——
		M.Add(TEXT("CropSeed"), MakeDef(TEXT("CropSeed"), TEXT("作物种子"), ELDItemCategory::Resource, 50, 0.05f));
		M.Add(TEXT("RawMeat"),  MakeDef(TEXT("RawMeat"), TEXT("生肉"), ELDItemCategory::Consumable, 20, 0.4f, 0.f, 15.f, 0.f, true));
		M.Add(TEXT("Hide"),     MakeDef(TEXT("Hide"), TEXT("兽皮"), ELDItemCategory::Resource, 50, 0.5f));
		M.Add(TEXT("Bone"),     MakeDef(TEXT("Bone"), TEXT("兽骨"), ELDItemCategory::Resource, 50, 0.3f));
		M.Add(TEXT("Feather"),  MakeDef(TEXT("Feather"), TEXT("羽毛"), ELDItemCategory::Resource, 99, 0.02f));
		// —— 钓鱼（河湾钓点 World/LDFishingSpot 渔获；RawFish 命名与
		// RawMeat/CookedFood 同口径，生鱼可直接吃但回食少于烤鱼，
		// 篝火烤鱼配方见 LDCraftingComponent CookedFish）——
		M.Add(TEXT("RawFish"),    MakeDef(TEXT("RawFish"), TEXT("生鱼"), ELDItemCategory::Consumable, 20, 0.3f, 0.f, 12.f, 0.f, true));
		M.Add(TEXT("CookedFish"), MakeDef(TEXT("CookedFish"), TEXT("烤鱼"), ELDItemCategory::Consumable, 20, 0.3f, 5.f, 55.f, 0.f, true));
		// —— 篝火餐食（2027-01-01 烹饪扩展：即时回复在此表，限时
		// 增益在 ULDMealBuffComponent——草药茶暖胃/炖肉饱腹/鱼汤
		// 振奋，配方绑 Campfire 站见 LDCraftingComponent）——
		M.Add(TEXT("HerbTea"),    MakeDef(TEXT("HerbTea"), TEXT("草药茶"), ELDItemCategory::Consumable, 10, 0.4f, 0.f, 0.f, 20.f, true));
		M.Add(TEXT("HeartyStew"), MakeDef(TEXT("HeartyStew"), TEXT("营地炖肉"), ELDItemCategory::Consumable, 10, 0.6f, 10.f, 80.f, 0.f, true));
		M.Add(TEXT("FishSoup"),   MakeDef(TEXT("FishSoup"), TEXT("鱼汤"), ELDItemCategory::Consumable, 10, 0.5f, 5.f, 45.f, 25.f, true));
		// —— 货币（游商交易 World/LDWanderingTrader + UI/LDTradeWidget）——
		// 旧世币：旧世界硬币，游商认这个。Misc 大堆叠（9999 一格，
		// 余额不占背包规划）、无负重（交易预检不必为币重留余量，
		// 买入时先扣币后入包的容量口径见游商 TryBuy 注释）；
		// 不可快捷栏使用，可丢弃（地面掉落同普通物）。图标未单独
		// 生成（不进 generate_item_icons.py / import_item_icons.py
		// 清单）：MakeDef 预填的约定路径 T_Icon_OldCoin 未导入时
		// ResolveIcon 返回 nullptr，UI 回退色块+「旧」字。
		FLDItemDef& OldCoin = M.Add(TEXT("OldCoin"),
			MakeDef(TEXT("OldCoin"), TEXT("旧世币"), ELDItemCategory::Misc, 9999, 0.f));
		OldCoin.Description = FText::FromString(TEXT("旧世界的硬币，游商只认这个。"));
		OldCoin.Quality = ELDItemQuality::Uncommon;
		// —— 燃料（2027-01-01 摩托加油批：此前物品表无任何燃料/
		// 汽油类物品，AddFuel 无物可扣，故新增汽油桶）。Misc 不可
		// 快捷栏直接使用（加油走骑乘 HUD「加油」钮 ->
		// ALDPlayerCharacter::TryRefuelMotorcycle 扣 1 桶加
		// ALDMotorcycle::FuelPerGasCan 点油，满油/无桶不扣不假
		// 成功）；堆叠 5、单件 4kg（满油两桶半，负重逼取舍）。
		// 来源：游商库存常售（LDWanderingTrader Stock）+ 工作台
		// 废油提炼配方（LDCraftingComponent GasCan）+ 废车/补给
		// 箱搜刮（World/LDScavengePoint 默认掉落表，废车 45%/
		// 补给箱 15% 出 1 桶）。图标 T_Icon_GasCan
		// 已生成（默认表图标现 87 件，三处清单同步）——
		FLDItemDef& GasCan = M.Add(TEXT("GasCan"),
			MakeDef(TEXT("GasCan"), TEXT("汽油桶"), ELDItemCategory::Misc, 5, 4.0f));
		GasCan.Description = FText::FromString(
			TEXT("装满汽油的锈铁桶。骑上摩托车点「加油」给油箱加油。"));
		GasCan.Quality = ELDItemQuality::Uncommon;

		// —— 投掷物（2027-01-01 投掷物线，Combat/LDThrowable）：
		// Misc 同弹药口径（不走快捷栏直接使用，投掷走战斗组件
		// TryThrowThrowable 扣物）；图标 T_Icon_Molotov /
		// T_Icon_PipeBomb 已由 generate_item_icons.py 生成
		// （2027-01-01 集成批，默认表图标现 87 件、三处清单
		// 同步；未导入资产时仍走 ResolveIcon 色块回退）——
		M.Add(TEXT("Molotov"),  MakeDef(TEXT("Molotov"), TEXT("燃烧瓶"), ELDItemCategory::Misc, 10, 0.6f));
		M.Add(TEXT("PipeBomb"), MakeDef(TEXT("PipeBomb"), TEXT("土制手雷"), ELDItemCategory::Misc, 5, 0.8f));

		// —— 畜牧产出与照明弹（2027-01-01 集成批：围栏
		// World/LDLivestockPen 收获 Egg/SheepMilk、照明弹
		// Combat/LDFlare 发射扣 Flare；图标三件已生成，
		// 默认表图标 87 件、三处清单同步）——
		M.Add(TEXT("Egg"),       MakeDef(TEXT("Egg"), TEXT("鸡蛋"), ELDItemCategory::Consumable, 20, 0.05f, 0.f, 20.f, 0.f, true));
		M.Add(TEXT("SheepMilk"), MakeDef(TEXT("SheepMilk"), TEXT("羊奶"), ELDItemCategory::Consumable, 10, 0.4f, 0.f, 15.f, 25.f, true));
		M.Add(TEXT("Flare"),     MakeDef(TEXT("Flare"), TEXT("照明弹"), ELDItemCategory::Misc, 10, 0.3f));

		// —— 武器配件（v17 集成，Docs/WeaponMods.md §2）：Tool、
		// 堆叠 5、负重/品质按文档建议，骨架值待真机回校。图标
		// T_Icon_<ItemId> 10 件已由 generate_item_icons.py 补齐
		// （默认表图标现 87 件，三处清单同步），未导入资产时仍走
		// ResolveIcon 色块回退。——
		auto AddMod = [&M](const TCHAR* Id, const TCHAR* Name, float Weight, ELDItemQuality Quality)
		{
			FLDItemDef& D = M.Add(FName(Id),
				MakeDef(Id, Name, ELDItemCategory::Tool, 5, Weight));
			D.Quality = Quality;
		};
		AddMod(TEXT("RedDotSight"), TEXT("红点瞄具"), 0.2f, ELDItemQuality::Uncommon);
		AddMod(TEXT("Scope4x"), TEXT("4倍镜"), 0.2f, ELDItemQuality::Epic);
		AddMod(TEXT("Suppressor"), TEXT("消音器"), 0.2f, ELDItemQuality::Rare);
		AddMod(TEXT("Compensator"), TEXT("补偿器"), 0.2f, ELDItemQuality::Rare);
		AddMod(TEXT("ExtendedMag"), TEXT("扩容弹匣"), 0.3f, ELDItemQuality::Uncommon);
		AddMod(TEXT("QuickMag"), TEXT("快速弹匣"), 0.3f, ELDItemQuality::Uncommon);
		AddMod(TEXT("DrumMag"), TEXT("弹鼓"), 0.8f, ELDItemQuality::Epic);
		AddMod(TEXT("VerticalGrip"), TEXT("垂直握把"), 0.2f, ELDItemQuality::Uncommon);
		AddMod(TEXT("LaserSight"), TEXT("激光指示器"), 0.2f, ELDItemQuality::Rare);
		AddMod(TEXT("GripWrap"), TEXT("防滑缠带"), 0.1f, ELDItemQuality::Common);

		// —— 狙击步枪与狙击弹（2027-01-01 狙击线，追加表尾
		// 不重排、不升存档版本；新 Id 旧档无此物、读档无碍）。
		// 长夜狙击步枪：Tool 单件不堆叠、4.5kg 逼取舍、Epic；
		// 武器参数（高伤/低射速/远射程/5 发弹匣/默认本体
		// 4 倍镜）见 ULDWeaponData::CreateSniperRifleData，
		// 物品 Id 与 WeaponId 同值（LDItems::SniperRifleItemId）。
		// 来源：工作台配方（吃 1 个 Scope4x 作本体镜）+ 游商
		// 限量 1 把 + 空投低概率。图标 T_Icon_SniperRifle 已
		// 生成（generate/import 两处清单同步至 87 件）。
		// 物品->武器栏装备流已接通（2027-01-01）：
		// ULDCombatComponent 映射表登记本物品，背包「装备
		// 武器」取出单件、按 CreateSniperRifleData 建
		// ALDRangedWeapon 入枪械槽手持，卸下带耐久返还。
		FLDItemDef& SniperRifle = M.Add(TEXT("SniperRifle"),
			MakeDef(TEXT("SniperRifle"), TEXT("长夜狙击步枪"), ELDItemCategory::Tool, 1, 4.5f));
		SniperRifle.Description = FText::FromString(
			TEXT("自带 4 倍镜的栓动狙击步枪，一发入魂，射速慢、后坐大。用 7.62 狙击弹。"));
		SniperRifle.Quality = ELDItemQuality::Epic;
		// 7.62 狙击弹：Misc 同其它弹药口径，堆叠 50（稀缺弹
		// 不囤成山）、单发 0.04kg；来源：工作台拆 5.56 重装
		// 配方 + 游商常售 + 空投。图标 T_Icon_Ammo_762 已生成。
		FLDItemDef& Ammo762 = M.Add(TEXT("Ammo_762"),
			MakeDef(TEXT("Ammo_762"), TEXT("7.62狙击弹"), ELDItemCategory::Misc, 50, 0.04f));
		Ammo762.Description = FText::FromString(TEXT("长夜狙击步枪专用弹，稀缺，别浪费。"));
		Ammo762.Quality = ELDItemQuality::Rare;

		// —— 木弓（2027-01-01 弓物品登记批，追加表尾不
		// 重排、不升存档版本；新 Id 旧档无此物、读档无碍，
		// 已装备武器随现有 FLDWeaponSlotSaveData 按
		// WeaponId 落盘/重建）。Tool 单件不堆叠、1.2kg
		// （石斧 1.5kg/木棍 1.0kg 之间，弓身长但纯木质）；
		// 品质 Uncommon 略高于石斧/木棍的 Common——首件
		// 远程武器、满蓄 45 伤且要绑工作台制作，稀缺度
		// 高一档，但远不及 Epic 狙击枪。武器参数（满蓄
		// 45/拉弓 0.9s/爆头 x1.5/箭回收 50%/耐久 60、无
		// 弹匣逐发从背包取 Ammo_Arrow）见 ULDWeaponData::
		// CreateWoodenBowData，物品 Id 与 WeaponId 同值
		// （LDItems::WoodenBowItemId）。来源：工作台配方
		// Wood x6 + Fiber x3、10s（LDCraftingComponent）。
		// 装备流已接通：ULDCombatComponent 映射表登记本
		// 物品，背包「装备武器」取出单件、按
		// CreateWoodenBowData 建 ALDBowWeapon 入 1 号弓
		// 槽手持，卸下带耐久返还（无弹匣，装填/返还自动
		// 跳过）。图标 T_Icon_WoodenBow 已生成（generate/
		// import 两处清单同步至 87 件）。
		FLDItemDef& WoodenBow = M.Add(TEXT("WoodenBow"),
			MakeDef(TEXT("WoodenBow"), TEXT("木弓"), ELDItemCategory::Tool, 1, 1.2f));
		WoodenBow.Description = FText::FromString(
			TEXT("木条弯成的猎弓，按住拉弓、松开放箭，拉满威力最大。用箭矢，箭能回收一半。"));
		WoodenBow.Quality = ELDItemQuality::Uncommon;

		// —— 蛋奶烹饪（2027-01-01，追加表尾不重排、不升
		// 存档版本；新 Id 旧档无此物、读档无碍）：畜牧产出
		// Egg 的篝火出口——烤蛋 Egg x2 篝火烤制（配方见
		// LDCraftingComponent RoastedEgg；蛋奶炖肉变体
		// EggMilkStew 产物复用 HeartyStew，不新增物品）。
		// 数值照 CookedFish 口径：生蛋 2 枚共回饱食 40，
		// 烤后 55 + 回血 5（略低于烤食 60，鸡蛋可由鸡栏
		// 再生）；只回饱食/少量血，不挂餐食增益（增益仍
		// 只认 HerbTea/HeartyStew/FishSoup 三餐食）。堆叠
		// 20、0.1kg（2 枚生蛋重量）、快捷栏可用；腐败
		// 1.5/游戏小时同烤食/烤鱼（LDFoodSpoilageComponent
		// 已登记）。图标 T_Icon_RoastedEgg 已生成（默认表
		// 图标现 87 件，三处清单同步）——
		M.Add(TEXT("RoastedEgg"), MakeDef(TEXT("RoastedEgg"), TEXT("烤蛋"), ELDItemCategory::Consumable, 20, 0.1f, 5.f, 55.f, 0.f, true));

		// —— 噪音诱饵（2027-01-01 集成批，World/LDNoiseDecoy，
		// 追加表尾不重排、不升存档版本；新 Id 旧档无此物、
		// 读档无碍，在场罐子为瞬态不进存档）：Misc 同投掷物/
		// 照明弹口径（不走快捷栏直接使用，投掷走战斗组件
		// TryThrowNoiseDecoy 扣物，HUD 常驻钮/键鼠 V 同一
		// 入口）；堆叠 10、0.4kg（Docs/NoiseDecoy.md §5.1）。
		// 来源：随身配方废铁 x2 + 纤维 x1 出 2 罐
		// （LDCraftingComponent NoiseDecoy）。图标
		// T_Icon_NoiseDecoy 已生成、generate/import 清单
		// 同步，未导入资产时走 ResolveIcon 色块回退 ——
		FLDItemDef& NoiseDecoy = M.Add(TEXT("NoiseDecoy"),
			MakeDef(TEXT("NoiseDecoy"), TEXT("锈铃罐"), ELDItemCategory::Misc, 10, 0.4f));
		NoiseDecoy.Description = FText::FromString(
			TEXT("塞了闹钟机芯和碎玻璃的铁皮罐。扔出去会叮铃作响，把附近巡逻的感染者引过去。点常驻钮或按 V 投掷。"));
		NoiseDecoy.Quality = ELDItemQuality::Common;

		// —— 伙伴犬装备 6 件（2027-01-01 集成批，Systems/
		// LDDogGearComponent 三槽：项圈/鞍袋/背心，Docs/
		// DogGear.md §3）：Tool/MaxStack1（带耐久单件，同护甲
		// 口径，背包详情「给犬装备」穿戴、犬装备条卸下返还）；
		// 品质前期 Common、侦察项圈/加固鞍袋 Uncommon、废铁
		// 背心 Rare。配方见 LDCraftingComponent 同名条。图标
		// T_Icon_Dog* 已生成（默认表图标现 87 件，三处清单同步）——
		FLDItemDef& DogCollar = M.Add(TEXT("DogCollar"),
			MakeDef(TEXT("DogCollar"), TEXT("兽皮项圈"), ELDItemCategory::Tool, 1, 0.3f));
		DogCollar.Description = FText::FromString(TEXT("给伙伴犬戴的兽皮项圈。犬戴上后警戒范围 +35%，感染者靠近会提前示警。背包选中后点「给犬装备」。"));
		DogCollar.Quality = ELDItemQuality::Common;
		FLDItemDef& DogScoutCollar = M.Add(TEXT("DogScoutCollar"),
			MakeDef(TEXT("DogScoutCollar"), TEXT("侦察项圈"), ELDItemCategory::Tool, 1, 0.4f));
		DogScoutCollar.Description = FText::FromString(TEXT("带铃铛与反光片的侦察项圈。犬戴上后警戒范围 +75%，提前示警更早。背包选中后点「给犬装备」。"));
		DogScoutCollar.Quality = ELDItemQuality::Uncommon;
		FLDItemDef& DogSaddlebag = M.Add(TEXT("DogSaddlebag"),
			MakeDef(TEXT("DogSaddlebag"), TEXT("兽皮鞍袋"), ELDItemCategory::Tool, 1, 1.2f));
		DogSaddlebag.Description = FText::FromString(TEXT("搭在犬背两侧的兽皮鞍袋，多 8 格储物。背包选中物品点「存入鞍袋」、点鞍袋条取回。"));
		DogSaddlebag.Quality = ELDItemQuality::Common;
		FLDItemDef& DogReinforcedSaddlebag = M.Add(TEXT("DogReinforcedSaddlebag"),
			MakeDef(TEXT("DogReinforcedSaddlebag"), TEXT("加固鞍袋"), ELDItemCategory::Tool, 1, 1.8f));
		DogReinforcedSaddlebag.Description = FText::FromString(TEXT("废铁铆钉加固的大鞍袋，多 14 格储物。背包选中物品点「存入鞍袋」、点鞍袋条取回。"));
		DogReinforcedSaddlebag.Quality = ELDItemQuality::Uncommon;
		FLDItemDef& DogHideVest = M.Add(TEXT("DogHideVest"),
			MakeDef(TEXT("DogHideVest"), TEXT("兽皮护甲背心"), ELDItemCategory::Tool, 1, 1.5f));
		DogHideVest.Description = FText::FromString(TEXT("多层兽皮缝的犬用护甲背心，犬受伤 -25%。背包选中后点「给犬装备」。"));
		DogHideVest.Quality = ELDItemQuality::Common;
		FLDItemDef& DogScrapVest = M.Add(TEXT("DogScrapVest"),
			MakeDef(TEXT("DogScrapVest"), TEXT("废铁护甲背心"), ELDItemCategory::Tool, 1, 3.2f));
		DogScrapVest.Description = FText::FromString(TEXT("废铁片铆在兽皮衬上的犬用护甲背心，犬受伤 -40%。背包选中后点「给犬装备」。"));
		DogScrapVest.Quality = ELDItemQuality::Rare;

		// —— 发酵酿造（2027-01-01 发酵线，追加表尾不重排、
		// 不升存档版本；新 Id 旧档无此物、读档无碍）：发酵桶
		// World/LDFermentBarrel 投料食料 x3+净水 x2、480 秒
		// 一批产 2 份（物品表无浆果/小麦，原料用已有食料，
		// 见 Docs/Fermentation.md）。即时回复饱食 15+水分 35
		// （低于净水 50，酿是增益饮品不是水源替代）；限时增益
		// 走 ULDMealBuffComponent 新种类 Bracing「壮行」体力
		// 恢复 x1.6、360 秒（既有餐食通道，不另起增益系统）。
		// 堆叠 10、0.5kg 同净水、快捷栏可用；腐败 0.3/游戏
		// 小时（发酵酒耐储，LDFoodSpoilageComponent 已登记）。
		// 图标 T_Icon_FermentedBrew 已生成（默认表图标现 83
		// 件，三处清单同步）——
		FLDItemDef& FermentedBrew = M.Add(TEXT("FermentedBrew"),
			MakeDef(TEXT("FermentedBrew"), TEXT("营地发酵酿"), ELDItemCategory::Consumable, 10, 0.5f, 0.f, 15.f, 35.f, true));
		FermentedBrew.Description = FText::FromString(
			TEXT("发酵桶里酿出的浊酿。喝下壮行：体力恢复加快，赶路和连续战斗更耐久。"));
		FermentedBrew.Quality = ELDItemQuality::Uncommon;

		// —— 武器涂层剂 3 件（2027-01-01 涂层集成批，追加表尾
		// 不重排、不升存档版本；新 Id 旧档无此物、读档无碍）：
		// Consumable/堆叠 10/0.2kg/快捷栏可用（Docs/
		// AmmoCoating.md §4 建议），品质 Uncommon（备战消耗品、
		// 配方绑工作台）。使用走背包 UseItemInSlot 涂覆分发：
		// 给当前武器槽涂层（毒 12 击/180s、燃烧 8 击/120s、
		// 麻痹 6 击/150s，数值在 ULDAmmoCoatingComponent），
		// 即时回复全 0（不吃不回血）。图标 T_Icon_<ItemId>
		// 3 件已生成（默认表图标现 87 件，三处清单同步）——
		FLDItemDef& VenomCoating = M.Add(TEXT("VenomCoating"),
			MakeDef(TEXT("VenomCoating"), TEXT("毒涂层剂"), ELDItemCategory::Consumable, 10, 0.2f, 0.f, 0.f, 0.f, true));
		VenomCoating.Description = FText::FromString(
			TEXT("抹在当前武器上：接下来 12 次命中附带中毒持续伤害，持续 180 秒。背包选中点「使用」涂覆。"));
		VenomCoating.Quality = ELDItemQuality::Uncommon;
		FLDItemDef& IncendiaryCoating = M.Add(TEXT("IncendiaryCoating"),
			MakeDef(TEXT("IncendiaryCoating"), TEXT("燃烧涂层剂"), ELDItemCategory::Consumable, 10, 0.2f, 0.f, 0.f, 0.f, true));
		IncendiaryCoating.Description = FText::FromString(
			TEXT("抹在当前武器上：接下来 8 次命中附带燃烧持续伤害，持续 120 秒。背包选中点「使用」涂覆。"));
		IncendiaryCoating.Quality = ELDItemQuality::Uncommon;
		FLDItemDef& ParalyzingCoating = M.Add(TEXT("ParalyzingCoating"),
			MakeDef(TEXT("ParalyzingCoating"), TEXT("麻痹涂层剂"), ELDItemCategory::Consumable, 10, 0.2f, 0.f, 0.f, 0.f, true));
		ParalyzingCoating.Description = FText::FromString(
			TEXT("抹在当前武器上：接下来 6 次命中累积硬直并减速感染者，持续 150 秒。背包选中点「使用」涂覆。"));
		ParalyzingCoating.Quality = ELDItemQuality::Uncommon;

		// —— 电子元件（2027-01-01 电子元件批，追加表尾不
		// 重排、不升存档版本；新 Id 旧档无此物、读档无碍，
		// 背包/储物按 ItemId 落盘）：Resource 材料类、堆叠
		// 20、0.2kg、品质 Uncommon（比废铁稀缺、比武器
		// 配件易得）。用途：气象站传感核心造价 x1（替代
		// 此前暂用的 LaserSight，见 World/LDWeatherStation
		// BuildCosts），后续电子设施共用。来源：搜刮刷新点
		// 优质/军用稀有池（World/LDLootRefreshPoint
		// RareLootPool）+ 游商常售（World/LDWanderingTrader
		// Stock，买价 90/卖价 36/每日 2 件、无声望门槛保
		// 气象站可达）。图标 T_Icon_ElectronicParts 已生成
		// （默认表图标现 87 件，三处清单同步）——
		FLDItemDef& ElectronicParts = M.Add(TEXT("ElectronicParts"),
			MakeDef(TEXT("ElectronicParts"), TEXT("电子元件"), ELDItemCategory::Resource, 20, 0.2f));
		ElectronicParts.Description = FText::FromString(
			TEXT("从旧设备上拆下的电路板与传感元件。建造气象站等电子设施要用。"));
		ElectronicParts.Quality = ELDItemQuality::Uncommon;

		// —— 晾晒干货 2 件（2027-01-01 晾晒架线，追加表尾
		// 不重排、不升存档版本；新 Id 旧档无此物、读档无碍，
		// 背包/储物按 ItemId 落盘）：晾晒架
		// World/LDDryingRack 投料 RawMeat->DriedMeat、
		// RawFish->DriedFish，600 秒/件、6 架位并行晾晒
		// （Docs/DryingRack.md）。数值定位「耐储换口感」：
		// 肉干饱食 40（烤食 CookedFood 60、食料 Food 35、
		// 生肉 15 之间）、鱼干饱食 36（烤鱼 CookedFish 55、
		// 生鱼 12 之间）；均不回血（烤食/烤鱼回 5）、不回
		// 水分（干货不解渴；RestoreWater 负值在背包食用
		// 结算被 >0 守卫挡掉、写负数不生效，故如实留 0，
		// 不假装扣水）。脱水减重：肉干 0.2kg（生肉 0.4
		// 一半）、鱼干 0.15kg（生鱼 0.3 一半）；堆叠 20
		// 同生/熟肉鱼、快捷栏可用、品质 Common（低成本
		// 保鲜，不抬稀缺度）。腐败口径（待集成方登记）：
		// 建议 LDFoodSpoilageComponent::DefaultTable 加
		// DriedMeat/DriedFish 各 0.1/游戏小时（Docs/
		// FoodSpoilage.md 干粮档 0.05~0.1 上限：慢于食料
		// 0.5 与发酵酿 0.3、远慢于生肉 4.0/生鱼 4.5 与
		// 烤食/烤鱼 1.5；新鲜度 100->腐败档 25 约 750
		// 游戏小时约 31 天）。⚠️ 本批文件所有权不含腐败
		// 组件、尚未登记：登记前两件按未登记消耗品口径
		// 不腐（速率 0），集成登记 0.1 后才如上极慢腐败，
		// 不要据此宣称已接腐败。图标 T_Icon_DriedMeat /
		// T_Icon_DriedFish 已生成（默认表图标现 87 件，
		// generate 清单同步；import CATALOG 在
		// EditorScripts、由集成方同步至 83）——
		FLDItemDef& DriedMeat = M.Add(TEXT("DriedMeat"),
			MakeDef(TEXT("DriedMeat"), TEXT("肉干"), ELDItemCategory::Consumable, 20, 0.2f, 0.f, 40.f, 0.f, true));
		DriedMeat.Description = FText::FromString(
			TEXT("晾晒架上风干的肉条。硬、咸、耐放，远行口粮；不解渴，配水吃。"));
		DriedMeat.Quality = ELDItemQuality::Common;
		FLDItemDef& DriedFish = M.Add(TEXT("DriedFish"),
			MakeDef(TEXT("DriedFish"), TEXT("鱼干"), ELDItemCategory::Consumable, 20, 0.15f, 0.f, 36.f, 0.f, true));
		DriedFish.Description = FText::FromString(
			TEXT("晾晒架上风干的整鱼。轻便耐储，撕着吃；不解渴，配水吃。"));
		DriedFish.Quality = ELDItemQuality::Common;

		// —— 堆肥/养蜂产出 3 件（2027-01-01 三系统集成批，
		// 追加表尾不重排、不因物品行升存档版本；新 Id 旧档
		// 无此物、读档无碍）：有机肥 Fertilizer 是堆肥箱
		// World/LDCompostBin 产出（Resource/堆叠 20/0.3kg/
		// Common、不可食用，走近生长中作物交互施肥生长
		// x1.5/1200 秒，见 Docs/CompostBin.md §4；不登记
		// 腐败表、不腐）；蜂蜜 Honey 是蜂箱
		// World/LDBeehive 产出（Consumable/堆叠 10/0.3kg/
		// 饱食 45+回血 5/快捷栏可用/Uncommon 季节性产出；
		// 腐败 0.05/游戏小时已登记 LDFoodSpoilageComponent，
		// 天然抗腐）；蜂蜡 Beeswax 同为蜂箱附带产出
		// （Misc/堆叠 20/0.1kg/Common、不可食用、不登记
		// 腐败，用途待后续配方）。图标 T_Icon_Fertilizer /
		// T_Icon_Honey / T_Icon_Beeswax 已真生成（默认表
		// 图标现 87 件，三处清单同步）——
		FLDItemDef& Fertilizer = M.Add(TEXT("Fertilizer"),
			MakeDef(TEXT("Fertilizer"), TEXT("有机肥"), ELDItemCategory::Resource, 20, 0.3f));
		Fertilizer.Description = FText::FromString(
			TEXT("堆肥箱里发酵成的有机肥。走近生长中的作物按交互键施肥，生长加快。"));
		Fertilizer.Quality = ELDItemQuality::Common;
		FLDItemDef& Honey = M.Add(TEXT("Honey"),
			MakeDef(TEXT("Honey"), TEXT("蜂蜜"), ELDItemCategory::Consumable, 10, 0.3f, 5.f, 45.f, 0.f, true));
		Honey.Description = FText::FromString(
			TEXT("蜂箱里收的蜜。高能量甜食，耐储；收获时小心被蛰。"));
		Honey.Quality = ELDItemQuality::Uncommon;
		FLDItemDef& Beeswax = M.Add(TEXT("Beeswax"),
			MakeDef(TEXT("Beeswax"), TEXT("蜂蜡"), ELDItemCategory::Misc, 20, 0.1f));
		Beeswax.Description = FText::FromString(
			TEXT("蜂箱附带产出的蜂蜡。加进烛台点燃照明，夜里小光比篝火隐蔽。"));
		Beeswax.Quality = ELDItemQuality::Common;

		// —— 皮革（2027-01-01 烛台/鞣皮架集成批，追加表尾
		// 不重排、不因物品行升存档版本；新 Id 旧档无此物、读
		// 档无碍）：Leather 是鞣皮架 World/LDTanningRack 把
		// 兽皮 Hide 鞣制成的加工材料（Resource/堆叠 50/
		// 0.35kg/Common、不可食用、不登记腐败表不腐，耐储
		// 正是加工意义）；用途为中后期护甲内衬/密封层、弹鼓
		// 皮套、伙伴犬加固鞍袋/废铁护甲背心等配方（见
		// LDCraftingComponent）。图标 T_Icon_Leather 已真生
		// 成（默认表图标现 87 件，三处清单同步）——
		FLDItemDef& Leather = M.Add(TEXT("Leather"),
			MakeDef(TEXT("Leather"), TEXT("皮革"), ELDItemCategory::Resource, 50, 0.35f));
		Leather.Description = FText::FromString(
			TEXT("鞣皮架上把兽皮鞣成的皮革。耐储耐用，做护甲内衬、密封层、鞍袋和绑带。"));
		Leather.Quality = ELDItemQuality::Common;

		// —— 皮革护甲套 3 件（2027-01-01 皮革护甲批，追加表尾
		// 不重排、不因物品行升存档版本；新 Id 旧档无此物、读档
		// 无碍，已穿三件随现有 FLDEquipmentSaveData 按
		// ItemId+耐久落盘、读档查护甲表自动兼容）：布衣与废铁
		// 之间的中档，狩猎+鞣皮架闭环的直接回报。Tool/单件不
		// 堆叠同既有护甲口径，负重介于同槽布衣与废铁之间
		// （帽 0.3<0.6<1.2、衣 0.8<1.6<3.0、裤 0.6<1.1<2.0），
		// 品质 Uncommon 高布衣一档、低于防辐射服 Rare；防御/
		// 耐久在 LDEquipmentComponent 默认护甲表（总防御 24，
		// 介于布衣 16 与废铁 32 之间），不在此表。配方绑工作台
		// 吃 Leather+纤维（LDCraftingComponent 同名条，材料量
		// 按 Docs/TanningRack.md §5.4 建议）。图标
		// T_Icon_LeatherCap/Jacket/Pants 已真生成（默认表图标
		// 现 87 件，三处清单同步）——
		FLDItemDef& LeatherCap = M.Add(TEXT("LeatherCap"),
			MakeDef(TEXT("LeatherCap"), TEXT("皮帽"), ELDItemCategory::Tool, 1, 0.6f));
		LeatherCap.Description = FText::FromString(
			TEXT("鞣制皮革缝的皮帽，带护耳片。比布帽结实，比废铁头盔轻便。"));
		LeatherCap.Quality = ELDItemQuality::Uncommon;
		FLDItemDef& LeatherJacket = M.Add(TEXT("LeatherJacket"),
			MakeDef(TEXT("LeatherJacket"), TEXT("皮夹克"), ELDItemCategory::Tool, 1, 1.6f));
		LeatherJacket.Description = FText::FromString(
			TEXT("多层鞣制皮革缝的皮夹克，胸口加厚。防御介于布夹克与废铁胸甲之间。"));
		LeatherJacket.Quality = ELDItemQuality::Uncommon;
		FLDItemDef& LeatherPants = M.Add(TEXT("LeatherPants"),
			MakeDef(TEXT("LeatherPants"), TEXT("皮裤"), ELDItemCategory::Tool, 1, 1.1f));
		LeatherPants.Description = FText::FromString(
			TEXT("鞣制皮革缝的皮裤，膝盖处双层加固。比布长裤耐磨，比废铁护腿灵活。"));
		LeatherPants.Quality = ELDItemQuality::Uncommon;

		// —— 木炭+熏肉（2027-01-01 风机/土窑/熏肉架集成批，
		// 追加表尾不重排、不因物品行升存档版本；新 Id 旧档
		// 无此物、读档无碍）：Charcoal 是土窑 World/LDKiln
		// 把 6 木材闷烧 600 秒成的 4 件高效燃料（Resource/
		// 堆叠 50/0.3kg/Common、不可食用、不登记腐败表
		// 不腐），篝火添柴优先扣 1 件续 240 秒（木材 120 秒
		// 的 2 倍，见 World/LDCampfire）；也是净水器木炭
		// 滤芯材料（2 件换 40 次/20 秒每份，优于纤维滤
		// 芯，见 Docs/CharcoalFilter.md）。
		// SmokedMeat 是熏肉架 World/LDSmokehouse 把生肉/
		// 生鱼烧柴熏成的远行口粮（Consumable/堆叠 20/
		// 0.25kg/饱食 55/不回血不解渴/快捷栏可用/Common，
		// 腐败 0.05/游戏小时干粮档下限登记在
		// LDFoodSpoilageComponent，保质期全食物链最长）。
		// 图标 T_Icon_Charcoal/T_Icon_SmokedMeat 已真生成
		// （默认表图标现 87 件，三处清单同步）——
		FLDItemDef& Charcoal = M.Add(TEXT("Charcoal"),
			MakeDef(TEXT("Charcoal"), TEXT("木炭"), ELDItemCategory::Resource, 50, 0.3f));
		Charcoal.Description = FText::FromString(
			TEXT("土窑里闷烧木材得的木炭。高效燃料：1 件续篝火约 240 秒；也可做净水器木炭滤芯（2 件一芯，40 次）。"));
		Charcoal.Quality = ELDItemQuality::Common;
		FLDItemDef& SmokedMeat = M.Add(TEXT("SmokedMeat"),
			MakeDef(TEXT("SmokedMeat"), TEXT("熏肉"), ELDItemCategory::Consumable, 20, 0.25f, 0.f, 55.f, 0.f, true));
		SmokedMeat.Description = FText::FromString(
			TEXT("熏肉架上慢熏的肉。烟火气足、耐放，远行口粮；夜间熏制当心引来感染者。"));
		SmokedMeat.Quality = ELDItemQuality::Common;

		// —— 布料（2027-01-01 织布机集成批，追加表尾不
		// 重排、不因物品行升存档版本；新 Id 旧档无此物、
		// 读档无碍）：Cloth 是织布机 World/LDLoom 把
		// 4 纤维织 360 秒成的 1 件布（Resource/堆叠 20/
		// 0.2kg/Common、不可食用、不腐）。用途双轨：绷带
		// 批量配方 BandageFromCloth（布 1+草药 1 出绷带
		// 2）与布衣布料版三条（ClothCapFromCloth 布 1/
		// ClothJacketFromCloth 布 1+纤维 1/ClothPantsFromCloth
		// 布 1，见 LDCraftingComponent 与
		// Docs/ClothArmorRecipe.md）；纤维版绷带/布衣保留、
		// 前期不回退。图标 T_Icon_Cloth 已真生成（默认
		// 表图标现 87 件，三处清单同步）——
		FLDItemDef& Cloth = M.Add(TEXT("Cloth"),
			MakeDef(TEXT("Cloth"), TEXT("布料"), ELDItemCategory::Resource, 20, 0.2f));
		Cloth.Description = FText::FromString(
			TEXT("织布机上纤维织成的粗布。做绷带更省料（1 件布加草药出 2 条），也能缝布衣（布帽/布夹克/布长裤布料版更省料更快）。"));
		Cloth.Quality = ELDItemQuality::Common;

		// —— 盐（2027-01-01 捕鱼笼/制盐盘/储水罐集成批，
		// 追加表尾不重排、不因物品行升存档版本；新 Id 旧
		// 档无此物、读档无碍）：Salt 是制盐盘
		// World/LDSaltPan 把 2 份水露天晒 900 秒成的腌制
		// 原料（脏水出 2 份、净水出 3 份；Resource/堆叠
		// 20/0.1kg/Common、不可食用，腐败表登记 0 速率
		// 不腐备查，见 LDFoodSpoilageComponent）。用途：
		// 工作台腌制配方 SaltCuredMeat/SaltCuredFish
		// （盐 1+生肉/生鱼 1 出肉干/鱼干，绑工作台 15
		// 秒，见 LDCraftingComponent），花盐换快+不看天，
		// 与晾晒架免费慢风干双轨并存。图标 T_Icon_Salt
		// 已真生成（默认表图标现 87 件，三处清单同步）——
		FLDItemDef& Salt = M.Add(TEXT("Salt"),
			MakeDef(TEXT("Salt"), TEXT("盐"), ELDItemCategory::Resource, 20, 0.1f));
		Salt.Description = FText::FromString(
			TEXT("制盐盘上晒出的粗盐。在工作台腌生肉/生鱼成肉干/鱼干（盐 1 份腌 1 份），比晾晒快、不怕下雨。"));
		Salt.Quality = ELDItemQuality::Common;

		// —— 奶酪（2027-01-01 奶酪压制架/玻璃工坊/稻草人
		// 集成批，追加表尾不重排、不因物品行升存档版本；
		// 新 Id 旧档无此物、读档无碍）：Cheese 是奶酪压制架
		// World/LDCheesePress 把 2 份羊奶压 900 秒成的 1 份
		// 储备粮（Consumable/堆叠 20/0.3kg/Common、饱食
		// 65、不解渴、快捷栏可用，腐败 0.15/游戏小时慢腐，
		// 见 LDFoodSpoilageComponent）。图标 T_Icon_Cheese
		// 已真生成（默认表图标现 87 件，三处清单同步）——
		FLDItemDef& Cheese = M.Add(TEXT("Cheese"),
			MakeDef(TEXT("Cheese"), TEXT("奶酪"), ELDItemCategory::Consumable, 20, 0.3f, 0.f, 65.f, 0.f, true));
		Cheese.Description = FText::FromString(
			TEXT("羊奶在压制架上压成的奶酪。顶饱又耐放，是营地储备粮；压一块要 2 份羊奶等大半天。"));
		Cheese.Quality = ELDItemQuality::Common;

		// —— 玻璃罐（同批追加表尾）：GlassJar 是玻璃工坊
		// World/LDGlassworks 石头 3+木炭 1 烧 600 秒出的
		// 2 件容器原料（Resource/堆叠 20/0.4kg/Common、
		// 不可食用、不腐；下游腌制/储水/灯罩用途待主线
		// 规划）。图标 T_Icon_GlassJar 已真生成（默认表
		// 图标现 87 件，三处清单同步）——
		FLDItemDef& GlassJar = M.Add(TEXT("GlassJar"),
			MakeDef(TEXT("GlassJar"), TEXT("玻璃罐"), ELDItemCategory::Resource, 20, 0.4f));
		GlassJar.Description = FText::FromString(
			TEXT("玻璃工坊里石头熔吹成的粗玻璃罐。罐口厚、透光差，但装东西不漏：篝火旁热封烤肉成罐装烤肉，工作台加盐腌蛋成腌蛋罐头，都极耐放；罐头吃完空罐回收，可再装。"));
		GlassJar.Quality = ELDItemQuality::Common;

		// —— 奶酪炖肉（2027-01-01 奶酪下游配方批，追加表尾
		// 不重排、不因物品行升存档版本；新 Id 旧档无此物、读档
		// 无碍）：奶酪 Cheese 的篝火出口——Cheese x1 + RawMeat
		// x1 + Wood x1 篝火炖 15 秒（配方见 LDCraftingComponent
		// CheeseStew，Docs/CheeseRecipes.md）。即时回复对齐
		// 营地炖肉 HeartyStew（回血 10/饱食 80/堆叠 10）只
		// 高 5 饱食：奶酪单吃已回 65、压一块要 2 份羊奶等
		// 900 秒，贵在加工链不在数值碾压；限时增益复用既有
		// 饱腹 Satiating（衰减 x0.5、300 秒，与营地炖肉同
		// 数值同种类、连吃只刷新不叠乘，见
		// ULDMealBuffComponent）。堆叠 10 同餐食口径、0.7kg
		// （奶酪 0.3+生肉 0.4）、快捷栏可用、Uncommon（加工
		// 链长于普通炖肉）；腐败 1.8/游戏小时同营地炖肉
		// （炖成餐食就不再是慢腐储备粮，现做现吃，见
		// LDFoodSpoilageComponent 已登记）。图标
		// T_Icon_CheeseStew 已真生成（默认表图标现 90 件，
		// generate/import/run_all_setup 三处清单同步）——
		FLDItemDef& CheeseStew = M.Add(TEXT("CheeseStew"),
			MakeDef(TEXT("CheeseStew"), TEXT("奶酪炖肉"), ELDItemCategory::Consumable, 10, 0.7f, 10.f, 85.f, 0.f, true));
		CheeseStew.Description = FText::FromString(
			TEXT("奶酪化进炖肉里，浓香顶饱。吃下饱腹：饱食和水分消耗减半，适合出远门前在篝火现做现吃，放久了会馊。"));
		CheeseStew.Quality = ELDItemQuality::Uncommon;

		// —— 玻璃罐下游罐头（2027-01-01 GlassJar 下游批，
		// 追加表尾不重排、不因物品行升存档版本；新 Id 旧
		// 档无此物、读档无碍，见 Docs/GlassJarUses.md）：
		// CannedMeat 是玻璃罐+烤食在篝火旁热封的罐装烤
		// 肉（Consumable/堆叠 20/0.7kg=罐 0.4+烤食 0.3/
		// Common、回血 5 饱食 60 与烤食同值不加成、快捷
		// 栏可用，腐败 0.02/游戏小时密封档登记在
		// LDFoodSpoilageComponent，保质期超过熏肉成全食
		// 物链最长）；PickledEgg 是玻璃罐+盐+2 鸡蛋在工
		// 作台腌的腌蛋罐头（Consumable/堆叠 20/0.6kg=
		// 罐 0.4+盐 0.1+蛋 2x0.05/Common、饱食 40=2 蛋
		// 同值、快捷栏可用，腐败同 0.02 密封档）。吃完
		// 返还空 GlassJar x1（空罐回收批接在背包
		// UseItemInSlot 扣格成功后，满包进溢出暂存不吞，
		// 见 Docs/GlassJarUses.md）。图标
		// T_Icon_CannedMeat/T_Icon_PickledEgg 已真生成
		// （默认表图标现 90 件，三处清单同步）——
		FLDItemDef& CannedMeat = M.Add(TEXT("CannedMeat"),
			MakeDef(TEXT("CannedMeat"), TEXT("罐装烤肉"), ELDItemCategory::Consumable, 20, 0.7f, 5.f, 60.f, 0.f, true));
		CannedMeat.Description = FText::FromString(
			TEXT("烤肉装进玻璃罐、篝火旁热封的罐头。密封极耐放，是远行和过冬的储备粮；开罐即食，吃完空罐回收可再装。"));
		CannedMeat.Quality = ELDItemQuality::Common;
		FLDItemDef& PickledEgg = M.Add(TEXT("PickledEgg"),
			MakeDef(TEXT("PickledEgg"), TEXT("腌蛋罐头"), ELDItemCategory::Consumable, 20, 0.6f, 0.f, 40.f, 0.f, true));
		PickledEgg.Description = FText::FromString(
			TEXT("鸡蛋加盐封进玻璃罐腌成的罐头。蛋多吃不完时腌起来，密封极耐放；开罐即食，吃完空罐回收可再装。"));
		PickledEgg.Quality = ELDItemQuality::Common;

		// —— 小麦/面粉/面包（2027-01-01 石磨磨坊集成批，追加
		// 表尾不重排、不因物品行升存档版本；新 Id 旧档无此
		// 物、读档无碍，见 Docs/Mill.md）：Wheat 游商/补给箱
		// 采集来源，石磨磨坊 World/LDMill 2 份磨 240 秒出
		// Flour x1，Flour+CleanWater+Wood 篝火烘 Bread（配方
		// 见 LDCraftingComponent Bread）。Wheat/Flour 不可食
		// （Resource），Bread 饱食 50/回血 5 低于烤食 60，
		// 腐败 Wheat 0.1/Flour 0.2/Bread 0.8 见
		// LDFoodSpoilageComponent。图标 T_Icon_Wheat/
		// T_Icon_Flour/T_Icon_Bread 已真生成（默认表图标现
		// 100 件，三处清单同步）——
		FLDItemDef& Wheat = M.Add(TEXT("Wheat"),
			MakeDef(TEXT("Wheat"), TEXT("小麦"), ELDItemCategory::Resource, 50, 0.1f));
		Wheat.Description = FText::FromString(
			TEXT("晒干的小麦粒。生吃硌牙又难消化，拿到石磨磨坊磨成面粉，再加净水烘成面包才是正经吃法。"));
		Wheat.Quality = ELDItemQuality::Common;
		FLDItemDef& Flour = M.Add(TEXT("Flour"),
			MakeDef(TEXT("Flour"), TEXT("面粉"), ELDItemCategory::Resource, 20, 0.3f));
		Flour.Description = FText::FromString(
			TEXT("石磨磨出的粗面粉，带着麸皮。不能直接吃，加净水和面、篝火烘成面包；放久了怕潮怕虫。"));
		Flour.Quality = ELDItemQuality::Common;
		FLDItemDef& Bread = M.Add(TEXT("Bread"),
			MakeDef(TEXT("Bread"), TEXT("面包"), ELDItemCategory::Consumable, 20, 0.35f, 5.f, 50.f, 0.f, true));
		Bread.Description = FText::FromString(
			TEXT("面粉加净水在篝火旁烘的粗面包。顶饱、能当一顿正餐；放久了会变硬发霉，现做现吃最好。"));
		Bread.Quality = ELDItemQuality::Common;

		// —— 食用油/油炸鱼（2027-01-01 榨油坊集成批，同批追
		// 加表尾，见 Docs/OilPress.md）：CookingOil 是榨油坊
		// World/LDOilPress 作物种子 3 冷榨 300 秒出的原料
		// （Resource/堆叠 10/0.5kg/Common、不可直接食用、
		// 不登记腐败同蜂蜡/玻璃罐口径）；下游油炸鱼
		// FriedFish（生鱼+食用油+木篝火 8 秒，饱食 75/回血
		// 8 高于烤鱼 55/5、腐败 1.2/游戏小时现做现吃档，
		// 配方见 LDCraftingComponent FriedFish）与燃烧瓶油
		// 料变体 MolotovOil。图标 T_Icon_CookingOil/
		// T_Icon_FriedFish 已真生成（默认表图标现 100 件，
		// 三处清单同步）——
		FLDItemDef& CookingOil = M.Add(TEXT("CookingOil"),
			MakeDef(TEXT("CookingOil"), TEXT("食用油"), ELDItemCategory::Resource, 10, 0.5f));
		CookingOil.Description = FText::FromString(
			TEXT("榨油坊冷榨的种子油。油炸食物更顶饿，也能灌燃烧瓶省汽油，还能给烛台当油灯燃料。"));
		CookingOil.Quality = ELDItemQuality::Common;
		FLDItemDef& FriedFish = M.Add(TEXT("FriedFish"),
			MakeDef(TEXT("FriedFish"), TEXT("油炸鱼"), ELDItemCategory::Consumable, 20, 0.3f, 8.f, 75.f, 0.f, true));
		FriedFish.Description = FText::FromString(
			TEXT("食用油里炸透的鱼，外脆里嫩，比烤鱼顶饿得多。"));
		FriedFish.Quality = ELDItemQuality::Common;

		// —— 小麦种子（2027-01-01 小麦种植线，追加表尾不重排、
		// 不因物品行升存档版本；新 Id 旧档无此物、读档无碍，
		// 见 Docs/WheatPlanting.md）：菜园播种长 Wheat x4
		// （LDCropPlot 作物定义表 WheatSeed 行，1500 秒/85%
		// 返种），来源游商常售/补给箱/收获返种。规格与通用
		// CropSeed 一致（Resource/堆叠 50/0.05kg/Common），
		// 不可食、不登记腐败（同 CropSeed 口径）。图标
		// T_Icon_WheatSeed 已真生成（默认表图标现 100 件，
		// 三处清单同步）——
		FLDItemDef& WheatSeed = M.Add(TEXT("WheatSeed"),
			MakeDef(TEXT("WheatSeed"), TEXT("小麦种子"), ELDItemCategory::Resource, 50, 0.05f));
		WheatSeed.Description = FText::FromString(
			TEXT("留种的小麦粒。播进菜园地块，浇水等它长成麦穗；收割时多半能留回一颗种子，续上下一茬。"));
		WheatSeed.Quality = ELDItemQuality::Common;

		// —— 黏土/陶罐（2027-01-01 陶器坊批，追加表尾不
		// 重排、不因物品行升存档版本；新 Id 旧档无此物、
		// 读档无碍，见 Docs/Pottery.md）：Clay 是陶器坊
		// World/LDPottery 原料（Resource/堆叠 50/0.4kg/
		// Common、不可食、不登记腐败同石头/玻璃罐口径；
		// 来源搜刮池 JunkPile 垃圾堆行，河湾
		// Scavenge_River_01 即此类）；ClayPot 是陶器坊
		// 4 黏土+1 木炭烧 480 秒出 2 的容器成品
		// （Resource/堆叠 10/0.5kg/Common、不可直接食用、
		// 不登记腐败；堆叠压在玻璃罐 20 之下，陶罐更占
		// 地方且易碎）。下游已接通烹饪容器一条：陶罐炖肉
		// ClayPotStew 配方（陶罐+生肉+草药+木篝火 15 秒
		// 出营地炖肉，省一份生肉、罐体直火开裂报废，见
		// LDCraftingComponent）；腌制/储水扩容待办见
		// Docs/Pottery.md，不假接。图标 T_Icon_Clay/
		// T_Icon_ClayPot 已真生成（本批落盘时默认表图标
		// 96 -> 98 件，三处清单同步，集成线对齐总数）——
		FLDItemDef& Clay = M.Add(TEXT("Clay"),
			MakeDef(TEXT("Clay"), TEXT("黏土"), ELDItemCategory::Resource, 50, 0.4f));
		Clay.Description = FText::FromString(
			TEXT("河岸与废墟土堆里挖的湿黏土。捏坯入陶器坊烧成陶罐，是营地自制容器的原料。"));
		Clay.Quality = ELDItemQuality::Common;
		FLDItemDef& ClayPot = M.Add(TEXT("ClayPot"),
			MakeDef(TEXT("ClayPot"), TEXT("陶罐"), ELDItemCategory::Resource, 10, 0.5f));
		ClayPot.Description = FText::FromString(
			TEXT("陶器坊烧的粗陶罐。架火慢炖最出味，一份生肉炖出整锅营地炖肉；直火久烧会开裂，炖完报废。"));
		ClayPot.Quality = ELDItemQuality::Common;

		// —— 蚕丝/丝绸（2027-01-02 蚕架集成批，追加表尾不
		// 重排、不因物品行升存档版本；见 Docs/SilkwormRack.md
		// §3.1/§6）：SilkThread 蚕架结茧产出（Resource/堆叠
		// 20/0.05kg/Uncommon、不可食、不登记腐败同布料口径）；
		// SilkCloth 工作台蚕丝4+布料1织20秒（Resource/堆叠
		// 20/0.15kg/Uncommon、不登记腐败）。图标
		// T_Icon_SilkThread/T_Icon_SilkCloth 已真生成（默认表
		// 图标 98 -> 100 件，三处清单同步）——
		FLDItemDef& SilkThread = M.Add(TEXT("SilkThread"),
			MakeDef(TEXT("SilkThread"), TEXT("蚕丝"), ELDItemCategory::Resource, 20, 0.05f));
		SilkThread.Description = FText::FromString(
			TEXT("蚕架上结茧缫出的蚕丝。细韧轻软，与布料一起织成丝绸。"));
		SilkThread.Quality = ELDItemQuality::Uncommon;
		FLDItemDef& SilkCloth = M.Add(TEXT("SilkCloth"),
			MakeDef(TEXT("SilkCloth"), TEXT("丝绸"), ELDItemCategory::Resource, 20, 0.15f));
		SilkCloth.Description = FText::FromString(
			TEXT("蚕丝与布料织成的丝绸。轻软坚韧，是高级纺织材料。"));
		SilkCloth.Quality = ELDItemQuality::Uncommon;

		// —— 桑叶（2027-01-02 桑叶饲料线，追加表尾不重排、
		// 不因物品行升存档版本；新 Id 旧档无此物、读档无碍，
		// 见 Docs/MulberryLeaf.md）：蚕架优先饲料，每层 2 片
		//（纤维 4 份退路）、结茧周期 x0.8（LDSilkwormRack
		// MulberryFeedPerLayer/MulberryCycleMultiplier）。
		// 规格与同类植物 Herb 一致（Resource/堆叠 50/
		// Common），重量 0.05kg（鲜叶轻于草药束 0.1）；
		// 不可食、不登记腐败（同 Herb 口径，鲜叶久放问题
		// 待真机调，不假接）。来源：采集 Herb/Fiber 节点
		// 35% 概率附带 1 片（LDGatherable）。图标
		// T_Icon_MulberryLeaf 已真生成；计数/清单同步由
		// 主线统一处理（本线不改计数文档）——
		FLDItemDef& MulberryLeaf = M.Add(TEXT("MulberryLeaf"),
			MakeDef(TEXT("MulberryLeaf"), TEXT("桑叶"), ELDItemCategory::Resource, 50, 0.05f));
		MulberryLeaf.Description = FText::FromString(
			TEXT("野桑灌木上摘的鲜桑叶，蚕最爱吃。投进蚕架每层只要 2 片，结茧还更快；采草药、纤维时有机会顺手摘到。"));
		MulberryLeaf.Quality = ELDItemQuality::Common;

		// —— 丝绸内衬皮甲套 3 件（2027-01-02 丝绸下游批，
		// 追加表尾不重排、不因物品行升存档版本；新 Id 旧档
		// 无此物、读档无碍，已穿三件随现有
		// FLDEquipmentSaveData 按 ItemId+耐久落盘、读档查
		// 护甲表自动兼容，见 Docs/SilkDownstream.md）：
		// 薄皮外层 + 多层丝绸内衬，防御介于皮革套与废铁套
		// 之间（总防御 28，皮革 24 / 废铁 32，防御/耐久在
		// LDEquipmentComponent 默认护甲表，不在此表），负重
		// 比同槽皮革件还轻（帽 0.5<0.6、衣 1.4<1.6、裤
		// 1.0<1.1；整套 2.9kg 对皮革 3.3kg、废铁 6.2kg），
		// 轻便是本套卖点。FLDArmorDef 无移速/体力字段，
		// 不编造减负以外的轻便加成。Tool/单件不堆叠同既有
		// 护甲口径，品质 Rare 高皮革套一档。Id 以 Leather
		// 开头：主角护甲表现件按 Leather 前缀判皮革外观
		// （LDPlayerCharacter IsLeatherArmorVisual），本套
		// 皮外层外观与之相符，无需改表现件判定。配方绑
		// 工作台吃 Leather+SilkCloth+纤维（LDCraftingComponent
		// 同名条）。图标 T_Icon_LeatherSilkCap/Jacket/Pants
		// 已由 generate_item_icons.py 真生成（计数/清单同步
		// 待主线集成）——
		FLDItemDef& LeatherSilkCap = M.Add(TEXT("LeatherSilkCap"),
			MakeDef(TEXT("LeatherSilkCap"), TEXT("丝绸内衬皮帽"), ELDItemCategory::Tool, 1, 0.5f));
		LeatherSilkCap.Description = FText::FromString(
			TEXT("薄皮帽身内衬多层丝绸，护耳片也加了绸衬。比皮帽结实轻便，接近废铁头盔的防护。"));
		LeatherSilkCap.Quality = ELDItemQuality::Rare;
		FLDItemDef& LeatherSilkJacket = M.Add(TEXT("LeatherSilkJacket"),
			MakeDef(TEXT("LeatherSilkJacket"), TEXT("丝绸内衬皮夹克"), ELDItemCategory::Tool, 1, 1.4f));
		LeatherSilkJacket.Description = FText::FromString(
			TEXT("皮夹克内衬多层丝绸，胸口绸衬加厚。防御接近废铁胸甲，重量却不到它一半。"));
		LeatherSilkJacket.Quality = ELDItemQuality::Rare;
		FLDItemDef& LeatherSilkPants = M.Add(TEXT("LeatherSilkPants"),
			MakeDef(TEXT("LeatherSilkPants"), TEXT("丝绸内衬皮裤"), ELDItemCategory::Tool, 1, 1.0f));
		LeatherSilkPants.Description = FText::FromString(
			TEXT("皮裤内衬丝绸，膝盖处绸衬叠层。比皮裤耐磨轻便，跑动不拖腿。"));
		LeatherSilkPants.Quality = ELDItemQuality::Rare;

		// —— 迷彩布/染色丝绸/迷彩外套（2027-01-02 染坊批，
		// 追加表尾不重排、不因物品行升存档版本；新 Id 旧档
		// 无此物、读档无碍，见 Docs/DyeVat.md）：DyedCloth
		// 是染坊 World/LDDyeVat 布料批产出（布料 2+草药 2
		// 染 300 秒出 2，Resource/堆叠 20/0.2kg 同布料规格、
		// 品质 Uncommon 高布料一档、不可食、不登记腐败同
		// 布料口径）；DyedSilk 是丝绸批产出（丝绸 1+草药 2
		// 染 360 秒出 1，Resource/堆叠 20/0.15kg 同丝绸
		// 规格、Uncommon、不登记腐败）；CamoJacket 迷彩外套
		// 是迷彩布下游护甲（Tool/单件不堆叠同既有护甲口径、
		// 0.9kg 略重于布夹克 0.8、Uncommon，防御 8.5/耐久
		// 100 在 LDEquipmentComponent 默认护甲表介于布夹克
		// 与皮夹克之间，配方工作台迷彩布 2+纤维 2 见
		// LDCraftingComponent；隐蔽加成未接——潜行组件无
		// 外部修正接口，见 Docs/DyeVat.md）。图标
		// T_Icon_DyedCloth/T_Icon_DyedSilk/T_Icon_CamoJacket
		// 已由 generate_item_icons.py 真生成（计数/清单同步
		// 待主线集成）——
		FLDItemDef& DyedCloth = M.Add(TEXT("DyedCloth"),
			MakeDef(TEXT("DyedCloth"), TEXT("迷彩布"), ELDItemCategory::Resource, 20, 0.2f));
		DyedCloth.Description = FText::FromString(
			TEXT("染坊用草木染料浸染的布料，灰绿斑驳。缝成迷彩外套，在废墟草丛里不那么扎眼。"));
		DyedCloth.Quality = ELDItemQuality::Uncommon;
		FLDItemDef& DyedSilk = M.Add(TEXT("DyedSilk"),
			MakeDef(TEXT("DyedSilk"), TEXT("染色丝绸"), ELDItemCategory::Resource, 20, 0.15f));
		DyedSilk.Description = FText::FromString(
			TEXT("丝绸浸草木染液染成的灰绿绸面，光泽还在。高级纺织材料。"));
		DyedSilk.Quality = ELDItemQuality::Uncommon;
		FLDItemDef& CamoJacket = M.Add(TEXT("CamoJacket"),
			MakeDef(TEXT("CamoJacket"), TEXT("迷彩外套"), ELDItemCategory::Tool, 1, 0.9f));
		CamoJacket.Description = FText::FromString(
			TEXT("迷彩布缝的外套，比布夹克结实、比皮夹克轻。灰绿斑纹在野外不扎眼。"));
		CamoJacket.Quality = ELDItemQuality::Uncommon;

		// —— 迷彩帽/迷彩裤（2027-01-02 迷彩套装批，追加
		// 表尾不重排、不因物品行升存档版本；新 Id 旧档无
		// 此物、读档无碍，已穿随现有 FLDEquipmentSaveData
		// 按 ItemId+耐久落盘、读档查护甲表自动兼容，见
		// Docs/CamoSet.md）：与迷彩外套凑整套，迷彩布
		// DyedCloth（染坊产物）下游。Tool/单件不堆叠同
		// 既有护甲口径、品质 Uncommon 同外套；负重帽
		// 0.4kg 介于布帽 0.3 与皮帽 0.6 之间、裤 0.8kg
		// 介于布长裤 0.6 与皮裤 1.1 之间。防御/耐久在
		// LDEquipmentComponent 默认护甲表（帽 5.5/80、
		// 裤 6.5/88），隐蔽倍率帽 x0.93/裤 x0.92 与外套
		// x0.85 连乘（主角装备变更事件重算，见
		// LDPlayerCharacter）。Id 以 Camo 开头：主角护甲
		// 表现件按 Camo 前缀判迷彩外观。配方绑工作台
		// 吃 DyedCloth+Fiber（LDCraftingComponent 同名
		// 条）。图标 T_Icon_CamoCap/T_Icon_CamoPants 已由
		// generate_item_icons.py 真生成（物品/图标
		// 107 -> 109 件，三处清单同步）——
		FLDItemDef& CamoCap = M.Add(TEXT("CamoCap"),
			MakeDef(TEXT("CamoCap"), TEXT("迷彩帽"), ELDItemCategory::Tool, 1, 0.4f));
		CamoCap.Description = FText::FromString(
			TEXT("迷彩布缝的帽子，灰绿斑纹压住头顶轮廓。比布帽结实、比皮帽轻，野外不扎眼。"));
		CamoCap.Quality = ELDItemQuality::Uncommon;
		FLDItemDef& CamoPants = M.Add(TEXT("CamoPants"),
			MakeDef(TEXT("CamoPants"), TEXT("迷彩裤"), ELDItemCategory::Tool, 1, 0.8f));
		CamoPants.Description = FText::FromString(
			TEXT("迷彩布缝的长裤，膝盖处加厚。比布长裤结实、比皮裤轻，草丛里不扎眼。"));
		CamoPants.Quality = ELDItemQuality::Uncommon;

		// —— 烈酒（2027-01-02 蒸馏器批，追加表尾不重排、
		// 不因物品行升存档版本；新 Id 旧档无此物、读档无碍，
		// 见 Docs/Still.md）：Spirits 是蒸馏器 World/LDStill
		// 产出（发酵酿 2+木炭 1 蒸 420 秒出 1，Consumable/
		// 堆叠 10/0.5kg 同发酵酿规格、品质 Uncommon、快捷栏
		// 可用）。即时回复饱食 10+水分 20（烈酒不解渴，低于
		// 发酵酿 15/35）；限时增益走 ULDMealBuffComponent
		// 新种类 Fiery「烈酒暖身」体力恢复 x1.8、300 秒并
		// 持续回暖体温（照发酵酿壮行口径，与壮行/振奋取 max
		// 不叠乘）。腐败 0.1/游戏小时（烈酒耐储，
		// LDFoodSpoilageComponent 已登记）。图标
		// T_Icon_Spirits 已由 generate_item_icons.py 真生成
		// （计数 109 -> 110 件，清单同步）——
		FLDItemDef& Spirits = M.Add(TEXT("Spirits"),
			MakeDef(TEXT("Spirits"), TEXT("烈酒"), ELDItemCategory::Consumable, 10, 0.5f, 0.f, 10.f, 20.f, true));
		Spirits.Description = FText::FromString(
			TEXT("蒸馏器精馏出的烈酒。喝下浑身发热：体力恢复大涨、体温回暖，寒夜赶路和连续战斗都撑得住。"));
		Spirits.Quality = ELDItemQuality::Uncommon;
		return M;
	}();
	return Defs;
}

const FLDItemDef* LDItems::FindDef(FName ItemId, const UDataTable* Table)
{
	if (ItemId.IsNone()) return nullptr;
	if (Table)
	{
		if (const FLDItemDef* Row = Table->FindRow<FLDItemDef>(ItemId, TEXT("LDItems::FindDef"), false))
		{
			return Row;
		}
	}
	return DefaultDefs().Find(ItemId);
}

FSoftObjectPath LDItems::IconSoftPath(FName ItemId)
{
	if (ItemId.IsNone()) return FSoftObjectPath();
	// 约定：Content/UI/Icons/T_Icon_<ItemId>.png 导入为同名 Texture2D 资产
	return FSoftObjectPath(FString::Printf(TEXT("/Game/UI/Icons/T_Icon_%s.T_Icon_%s"),
		*ItemId.ToString(), *ItemId.ToString()));
}

UTexture2D* LDItems::ResolveIcon(FName ItemId, const UDataTable* Table)
{
	if (const FLDItemDef* Def = FindDef(ItemId, Table))
	{
		if (!Def->Icon.IsNull())
		{
			if (UTexture2D* Tex = Def->Icon.LoadSynchronous()) return Tex;
		}
	}
	// 定义表未填图标（或指向资产不存在）时回退约定路径
	return Cast<UTexture2D>(IconSoftPath(ItemId).TryLoad());
}

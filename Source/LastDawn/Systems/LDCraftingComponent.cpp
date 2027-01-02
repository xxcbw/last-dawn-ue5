#include "Systems/LDCraftingComponent.h"
#include "GameFramework/Actor.h"
#include "Systems/LDInventoryComponent.h"
#include "Systems/LDQuestComponent.h"
#include "Systems/LDAchievementComponent.h"
#include "Systems/LDSaveGameEx.h"
#include "Systems/LDSaveSubsystem.h"

ULDCraftingComponent::ULDCraftingComponent()
{
	PrimaryComponentTick.bCanEverTick = true;
	PrimaryComponentTick.bStartWithTickEnabled = false; // 队列非空才开
}

void ULDCraftingComponent::BeginPlay()
{
	Super::BeginPlay();
	RefreshTickEnabled();
}

const TMap<FName, FLDCraftRecipe>& ULDCraftingComponent::DefaultRecipes()
{
	static const TMap<FName, FLDCraftRecipe> Recipes = []()
	{
		TMap<FName, FLDCraftRecipe> M;
		auto Add = [&M](const TCHAR* Id, const TCHAR* Name, FLDItemAmount Out,
			TArray<FLDItemAmount> Costs, float Seconds, FName Station = NAME_None)
		{
			FLDCraftRecipe R;
			R.DisplayName = FText::FromString(Name);
			R.Output = Out; R.Costs = MoveTemp(Costs);
			R.CraftSeconds = Seconds; R.RequiredStation = Station;
			M.Add(FName(Id), R);
		};
		Add(TEXT("Plank"),      TEXT("木板"), FLDItemAmount(TEXT("Plank"), 2),
			{ FLDItemAmount(TEXT("Wood"), 3) }, 2.f);
		Add(TEXT("Bandage"),    TEXT("绷带"), FLDItemAmount(TEXT("Bandage"), 1),
			{ FLDItemAmount(TEXT("Fiber"), 2), FLDItemAmount(TEXT("Herb"), 1) }, 3.f);
		// 布料绷带（2027-01-01 织布机集成批）：织布机织的
		// 布做绷带更省——1 布（=4 纤维织成）+1 草药出 2
		// 条绷带，折算每条耗 2 纤维当量+半草药，比纤维
		// 直做省草药；前期没织布机仍走上行纤维配方，
		// 两条线并行不回退。配方 Id 与产物 Id 分开登记
		// （BandageFromCloth 出 Bandage），随身可做。
		Add(TEXT("BandageFromCloth"), TEXT("绷带（布料）"), FLDItemAmount(TEXT("Bandage"), 2),
			{ FLDItemAmount(TEXT("Cloth"), 1), FLDItemAmount(TEXT("Herb"), 1) }, 4.f);
		// —— 抗感染（2027-01-01，配感染值系统 LDInfectionComponent
		// 药效：消毒绷带降感染 18 + 回血 15、抗感染药剂降感染 45）。
		// 消毒绷带门槛低：现成绷带浸草药汁，随身可做、感染早期
		// 就能自救；抗感染药剂门槛高：4 草药 + 1 净水提炼、绑
		// 工作台（与废铁护甲同站），逼玩家回营地备药而非野外
		// 随手搓强效药。材料/产物 Id 均对齐 LDItemTypes 默认表 ——
		Add(TEXT("DisinfectantBandage"), TEXT("消毒绷带"), FLDItemAmount(TEXT("DisinfectantBandage"), 1),
			{ FLDItemAmount(TEXT("Bandage"), 1), FLDItemAmount(TEXT("Herb"), 1) }, 4.f);
		Add(TEXT("AntiInfectionSerum"), TEXT("抗感染药剂"), FLDItemAmount(TEXT("AntiInfectionSerum"), 1),
			{ FLDItemAmount(TEXT("Herb"), 4), FLDItemAmount(TEXT("CleanWater"), 1) }, 12.f, TEXT("Workbench"));
		// 简易夹板（2027-01-01 伤势集成批）：木板做夹、纤维绑带，
		// 随身可做（骨折在野外发生，回营地做等于没救），5s。
		Add(TEXT("SimpleSplint"), TEXT("简易夹板"), FLDItemAmount(TEXT("SimpleSplint"), 1),
			{ FLDItemAmount(TEXT("Plank"), 1), FLDItemAmount(TEXT("Fiber"), 2) }, 5.f);
		Add(TEXT("StoneAxe"),   TEXT("石斧"), FLDItemAmount(TEXT("StoneAxe"), 1),
			{ FLDItemAmount(TEXT("Wood"), 2), FLDItemAmount(TEXT("Stone"), 3), FLDItemAmount(TEXT("Fiber"), 1) }, 5.f);
		Add(TEXT("WoodenClub"), TEXT("木棍"), FLDItemAmount(TEXT("WoodenClub"), 1),
			{ FLDItemAmount(TEXT("Wood"), 4) }, 3.f);
		Add(TEXT("Torch"),      TEXT("火把"), FLDItemAmount(TEXT("Torch"), 1),
			{ FLDItemAmount(TEXT("Wood"), 1), FLDItemAmount(TEXT("Fiber"), 1) }, 2.f);
		Add(TEXT("CookedFood"), TEXT("烤食"), FLDItemAmount(TEXT("CookedFood"), 1),
			{ FLDItemAmount(TEXT("Food"), 1), FLDItemAmount(TEXT("Wood"), 1) }, 6.f, TEXT("Campfire"));
		Add(TEXT("CleanWater"), TEXT("净水"), FLDItemAmount(TEXT("CleanWater"), 1),
			{ FLDItemAmount(TEXT("DirtyWater"), 1), FLDItemAmount(TEXT("Wood"), 1) }, 6.f, TEXT("Campfire"));
		// —— 狩猎线（2026-12-31）：生肉烤成熟食（与 Food 烤食同
		// 产物 CookedFood，配方 Id 独立不冲突）；箭矢给羽毛出口，
		// 骨作箭头。材料口径：一只兔约 1~2 生肉，烤肉 1:1 不亏；
		// 箭 1 羽毛出 3 支，野鸡羽毛 1~3 根够打一轮狩猎 ——
		Add(TEXT("RoastMeat"), TEXT("烤肉"), FLDItemAmount(TEXT("CookedFood"), 1),
			{ FLDItemAmount(TEXT("RawMeat"), 1), FLDItemAmount(TEXT("Wood"), 1) }, 6.f, TEXT("Campfire"));
		Add(TEXT("BoneArrow"), TEXT("骨箭"), FLDItemAmount(TEXT("Ammo_Arrow"), 3),
			{ FLDItemAmount(TEXT("Wood"), 1), FLDItemAmount(TEXT("Feather"), 1), FLDItemAmount(TEXT("Bone"), 1) }, 4.f);
		// —— 钓鱼线：河湾钓点（World/LDFishingSpot）生鱼篝火烤鱼，
		// 与烤肉同口径 1 生鱼 + 1 木材、6 秒、绑 Campfire 站 ——
		Add(TEXT("CookedFish"), TEXT("烤鱼"), FLDItemAmount(TEXT("CookedFish"), 1),
			{ FLDItemAmount(TEXT("RawFish"), 1), FLDItemAmount(TEXT("Wood"), 1) }, 6.f, TEXT("Campfire"));
		// —— 篝火餐食（2027-01-01 烹饪扩展，增益见
		// ULDMealBuffComponent）：比烤食贵一档材料+更久制作时间，
		// 换 3~5 分钟限时增益，出门前在篝火备餐。草药茶给草药
		// 日常出口（抗寒），炖肉吃 2 生肉（狩猎盈余出口、饱腹
		// 长途），鱼汤吃 2 生鱼（钓鱼盈余出口、振奋赶路）——
		Add(TEXT("HerbTea"), TEXT("草药茶"), FLDItemAmount(TEXT("HerbTea"), 1),
			{ FLDItemAmount(TEXT("Herb"), 1), FLDItemAmount(TEXT("CleanWater"), 1), FLDItemAmount(TEXT("Wood"), 1) }, 8.f, TEXT("Campfire"));
		Add(TEXT("HeartyStew"), TEXT("营地炖肉"), FLDItemAmount(TEXT("HeartyStew"), 1),
			{ FLDItemAmount(TEXT("RawMeat"), 2), FLDItemAmount(TEXT("Herb"), 1), FLDItemAmount(TEXT("Wood"), 1) }, 15.f, TEXT("Campfire"));
		Add(TEXT("FishSoup"), TEXT("鱼汤"), FLDItemAmount(TEXT("FishSoup"), 1),
			{ FLDItemAmount(TEXT("RawFish"), 2), FLDItemAmount(TEXT("CleanWater"), 1), FLDItemAmount(TEXT("Wood"), 1) }, 12.f, TEXT("Campfire"));
		// —— 蛋奶烹饪（2027-01-01，畜牧产出 Egg/SheepMilk
		// 的篝火出口）：烤蛋 2 枚鸡蛋直接篝火烤（不另吃
		// 木材，蛋小烤得快；6s 同烤鱼/烤肉），产物 RoastedEgg
		// 只回饱食 55+回血 5、不挂餐食增益。蛋奶炖肉是
		// 营地炖肉的蛋奶变体（最小方案：不新增物品，产物
		// 复用 HeartyStew——即时回复与饱腹增益 300s 全走
		// 既有餐食口径，ULDMealBuffComponent 按产物 Id
		// 认增益自动生效）；材料以蛋+羊奶替掉 1 生肉+1
		// 草药（狩猎盈余不够时靠畜牧补位），15s 同炖肉 ——
		Add(TEXT("RoastedEgg"), TEXT("烤蛋"), FLDItemAmount(TEXT("RoastedEgg"), 1),
			{ FLDItemAmount(TEXT("Egg"), 2) }, 6.f, TEXT("Campfire"));
		Add(TEXT("EggMilkStew"), TEXT("蛋奶炖肉"), FLDItemAmount(TEXT("HeartyStew"), 1),
			{ FLDItemAmount(TEXT("RawMeat"), 1), FLDItemAmount(TEXT("Egg"), 1), FLDItemAmount(TEXT("SheepMilk"), 1), FLDItemAmount(TEXT("Wood"), 1) }, 15.f, TEXT("Campfire"));
		// —— 种植入口：种子无野外来源时靠草药育种（收获另有返种，
		// 见 LDCropPlot SeedReturnCount），防种植线开不了头 ——
		Add(TEXT("CropSeed"), TEXT("作物种子"), FLDItemAmount(TEXT("CropSeed"), 2),
			{ FLDItemAmount(TEXT("Herb"), 2) }, 4.f);
		// —— 护甲（Id/防御档对齐 LDEquipmentComponent 默认护甲表：
		// 布衣总防御 16 前期、皮革 24 中档、废铁 32 中期。布衣双轨
		// （2027-01-01 布衣改吃布评估，见 Docs/ClothArmorRecipe.md）：
		// 纤维版随身直搓、狩猎前就能凑齐（前期保命不卡织布机）；
		// 布料版吃织布机布料、整套纤维当量更省且缝制更快，是建好
		// 织布机后做替换装/第二套的加工回报。皮革套吃鞣制皮革+纤维缝线（材料量
		// 按 Docs/TanningRack.md §5.4 建议：帽 Leather x2、夹克 x5、
		// 裤 x4），是狩猎+鞣皮架闭环的直接回报，不吃废铁、与废铁
		// 套不抢同一资源；废铁吃废铁+皮革绑带（皮革经鞣皮架鞣制，
		// 逼狩猎+加工），逼玩家先狩猎再升级。
		// 皮革/废铁套绑工作台：营地预置工作台 ALDWorkbench（关卡
		// LD_Workbench_Camp）进 StationRadius 即登记
		// SetNearbyStation("Workbench")，高级配方须在台旁做；
		// 布衣等基础配方保持随身可做，不回退）——
		Add(TEXT("ClothCap"), TEXT("布帽"), FLDItemAmount(TEXT("ClothCap"), 1),
			{ FLDItemAmount(TEXT("Fiber"), 3) }, 6.f);
		Add(TEXT("ClothJacket"), TEXT("布夹克"), FLDItemAmount(TEXT("ClothJacket"), 1),
			{ FLDItemAmount(TEXT("Fiber"), 6) }, 10.f);
		Add(TEXT("ClothPants"), TEXT("布长裤"), FLDItemAmount(TEXT("ClothPants"), 1),
			{ FLDItemAmount(TEXT("Fiber"), 5) }, 8.f);
		// 布衣布料版（配方 Id 与产物 Id 分开登记，同
		// BandageFromCloth 口径；产物仍是同一件布衣、防御/
		// 耐久不变，随身缝制不绑站）。1 布=4 纤维织成：
		// 夹克布 1+纤维 1（当量 5<纤维版 6）、长裤布 1
		// （当量 4<5）各省 1 纤维；布帽布 1 当量 4>纤维版
		// 3，是整匹布最小单位压不下去的下限，单件略贵、
		// 换缝制 4s（纤维版 6s）与消耗盈余布。整套布料版
		// 当量 13<纤维版 14、缝制 17s<24s；3 匹布在织布机
		// 4 织位并行一轮 360 秒织完（后台织、不占手），
		// 前期没织布机走上行纤维版，两条线并行不回退。
		Add(TEXT("ClothCapFromCloth"), TEXT("布帽（布料）"), FLDItemAmount(TEXT("ClothCap"), 1),
			{ FLDItemAmount(TEXT("Cloth"), 1) }, 4.f);
		Add(TEXT("ClothJacketFromCloth"), TEXT("布夹克（布料）"), FLDItemAmount(TEXT("ClothJacket"), 1),
			{ FLDItemAmount(TEXT("Cloth"), 1), FLDItemAmount(TEXT("Fiber"), 1) }, 7.f);
		Add(TEXT("ClothPantsFromCloth"), TEXT("布长裤（布料）"), FLDItemAmount(TEXT("ClothPants"), 1),
			{ FLDItemAmount(TEXT("Cloth"), 1) }, 6.f);
		// 皮革套时长 8/14/11s 介于同槽布衣纤维版（6/10/8s）与废铁
		// （12/18/15s）之间，绑工作台裁切缝制。
		Add(TEXT("LeatherCap"), TEXT("皮帽"), FLDItemAmount(TEXT("LeatherCap"), 1),
			{ FLDItemAmount(TEXT("Leather"), 2), FLDItemAmount(TEXT("Fiber"), 2) }, 8.f, TEXT("Workbench"));
		Add(TEXT("LeatherJacket"), TEXT("皮夹克"), FLDItemAmount(TEXT("LeatherJacket"), 1),
			{ FLDItemAmount(TEXT("Leather"), 5), FLDItemAmount(TEXT("Fiber"), 3) }, 14.f, TEXT("Workbench"));
		Add(TEXT("LeatherPants"), TEXT("皮裤"), FLDItemAmount(TEXT("LeatherPants"), 1),
			{ FLDItemAmount(TEXT("Leather"), 4), FLDItemAmount(TEXT("Fiber"), 2) }, 11.f, TEXT("Workbench"));
		Add(TEXT("ScrapHelmet"), TEXT("废铁头盔"), FLDItemAmount(TEXT("ScrapHelmet"), 1),
			{ FLDItemAmount(TEXT("Scrap"), 4), FLDItemAmount(TEXT("Fiber"), 2) }, 12.f, TEXT("Workbench"));
		Add(TEXT("ScrapChestplate"), TEXT("废铁胸甲"), FLDItemAmount(TEXT("ScrapChestplate"), 1),
			{ FLDItemAmount(TEXT("Scrap"), 8), FLDItemAmount(TEXT("Leather"), 2), FLDItemAmount(TEXT("Fiber"), 2) }, 18.f, TEXT("Workbench"));
		Add(TEXT("ScrapLeggings"), TEXT("废铁护腿"), FLDItemAmount(TEXT("ScrapLeggings"), 1),
			{ FLDItemAmount(TEXT("Scrap"), 6), FLDItemAmount(TEXT("Leather"), 1), FLDItemAmount(TEXT("Fiber"), 2) }, 15.f, TEXT("Workbench"));
		// —— 防辐射（配辐射区 World/LDRadiationZone：抗辐射片
		// 一次降 35、防辐射服防护 0.65 占 Body 槽）。两件都绑
		// 工作台：进污染区前回营备齐，不野外随手搓。抗辐射片
		// 一炉出 2 片（草药提炼+净水，与抗感染药剂同材料线
		// 但便宜一档，辐射药是消耗品要常备）；防辐射服吃皮革
		// 密封层（鞣制才密封）+纤维织层+废铁扣件，逼先狩猎再进核心区 ——
		Add(TEXT("AntiRadPill"), TEXT("抗辐射片"), FLDItemAmount(TEXT("AntiRadPill"), 2),
			{ FLDItemAmount(TEXT("Herb"), 3), FLDItemAmount(TEXT("CleanWater"), 1) }, 12.f, TEXT("Workbench"));
		Add(TEXT("HazmatSuit"), TEXT("防辐射服"), FLDItemAmount(TEXT("HazmatSuit"), 1),
			{ FLDItemAmount(TEXT("Leather"), 3), FLDItemAmount(TEXT("Fiber"), 6), FLDItemAmount(TEXT("Scrap"), 2) }, 25.f, TEXT("Workbench"));
		// —— 燃料（2027-01-01 摩托加油批）：汽油桶废油提炼——
		// 废铁焊桶/虹吸管 + 纤维过滤，绑工作台 20 秒（与废铁
		// 护甲同站，回营地备油）；材料价压在游商买价之下但吃
		// 废铁，与护甲/建造抢同一资源。产物 Id 对齐
		// LDItems::GasCanItemId（加油扣物口径见主角
		// TryRefuelMotorcycle）；另一来源为游商常售，废车搜刮
		// 待搜刮点接线 ——
		Add(TEXT("GasCan"), TEXT("汽油桶（废油提炼）"), FLDItemAmount(TEXT("GasCan"), 1),
			{ FLDItemAmount(TEXT("Scrap"), 4), FLDItemAmount(TEXT("Fiber"), 2) }, 20.f, TEXT("Workbench"));

		// —— 投掷物（2027-01-01，Combat/LDThrowable）：燃烧瓶
		// 随身可做（布芯纤维 + 汽油桶分装，一桶灌 3 瓶，逼玩家
		// 在摩托油料与火攻之间取舍）；土制手雷绑工作台（废铁
		// 管体 + 纤维引线，工程无火药类材料，用拆 12 号霰弹
		// 取火药代替，注释在此将来有火药材料再换）——
		Add(TEXT("Molotov"), TEXT("燃烧瓶"), FLDItemAmount(TEXT("Molotov"), 3),
			{ FLDItemAmount(TEXT("Fiber"), 2), FLDItemAmount(TEXT("GasCan"), 1) }, 6.f);
		Add(TEXT("PipeBomb"), TEXT("土制手雷"), FLDItemAmount(TEXT("PipeBomb"), 1),
			{ FLDItemAmount(TEXT("Scrap"), 3), FLDItemAmount(TEXT("Fiber"), 1), FLDItemAmount(TEXT("Ammo_12g"), 2) }, 10.f, TEXT("Workbench"));

		// —— 照明弹（2027-01-01 集成批，Combat/LDFlare）：
		// 废铁管体 + 纤维伞绳 + 拆 12 号霰弹取发射药/镁粉，
		// 一次做 2 枚，绑工作台 8s。材料 Id 均已核实在
		// 默认物品表（Scrap/Fiber/Ammo_12g）——
		Add(TEXT("Flare"), TEXT("照明弹"), FLDItemAmount(TEXT("Flare"), 2),
			{ FLDItemAmount(TEXT("Scrap"), 1), FLDItemAmount(TEXT("Fiber"), 1), FLDItemAmount(TEXT("Ammo_12g"), 1) }, 8.f, TEXT("Workbench"));

		// —— 武器配件（v17，Docs/WeaponMods.md §2 配方建议，
		// 骨架值待真机回校）：除防滑缠带随身可做外均绑工作台。
		Add(TEXT("RedDotSight"), TEXT("红点瞄具"), FLDItemAmount(TEXT("RedDotSight"), 1),
			{ FLDItemAmount(TEXT("Scrap"), 6), FLDItemAmount(TEXT("Fiber"), 2) }, 15.f, TEXT("Workbench"));
		Add(TEXT("Scope4x"), TEXT("4倍镜"), FLDItemAmount(TEXT("Scope4x"), 1),
			{ FLDItemAmount(TEXT("Scrap"), 10), FLDItemAmount(TEXT("Fiber"), 3), FLDItemAmount(TEXT("Bone"), 2) }, 25.f, TEXT("Workbench"));
		Add(TEXT("Suppressor"), TEXT("消音器"), FLDItemAmount(TEXT("Suppressor"), 1),
			{ FLDItemAmount(TEXT("Scrap"), 8), FLDItemAmount(TEXT("Fiber"), 2) }, 20.f, TEXT("Workbench"));
		Add(TEXT("Compensator"), TEXT("补偿器"), FLDItemAmount(TEXT("Compensator"), 1),
			{ FLDItemAmount(TEXT("Scrap"), 7) }, 15.f, TEXT("Workbench"));
		Add(TEXT("ExtendedMag"), TEXT("扩容弹匣"), FLDItemAmount(TEXT("ExtendedMag"), 1),
			{ FLDItemAmount(TEXT("Scrap"), 6), FLDItemAmount(TEXT("Fiber"), 1) }, 12.f, TEXT("Workbench"));
		Add(TEXT("QuickMag"), TEXT("快速弹匣"), FLDItemAmount(TEXT("QuickMag"), 1),
			{ FLDItemAmount(TEXT("Scrap"), 5), FLDItemAmount(TEXT("Fiber"), 2) }, 12.f, TEXT("Workbench"));
		Add(TEXT("DrumMag"), TEXT("弹鼓"), FLDItemAmount(TEXT("DrumMag"), 1),
			{ FLDItemAmount(TEXT("Scrap"), 12), FLDItemAmount(TEXT("Leather"), 1) }, 25.f, TEXT("Workbench"));
		Add(TEXT("VerticalGrip"), TEXT("垂直握把"), FLDItemAmount(TEXT("VerticalGrip"), 1),
			{ FLDItemAmount(TEXT("Scrap"), 4), FLDItemAmount(TEXT("Fiber"), 3) }, 10.f, TEXT("Workbench"));
		Add(TEXT("LaserSight"), TEXT("激光指示器"), FLDItemAmount(TEXT("LaserSight"), 1),
			{ FLDItemAmount(TEXT("Scrap"), 8), FLDItemAmount(TEXT("Fiber"), 1) }, 18.f, TEXT("Workbench"));
		Add(TEXT("GripWrap"), TEXT("防滑缠带"), FLDItemAmount(TEXT("GripWrap"), 1),
			{ FLDItemAmount(TEXT("Fiber"), 4), FLDItemAmount(TEXT("Hide"), 1) }, 8.f);

		// —— 狙击线（2027-01-01）：长夜狙击步枪绑工作台 40s，
		// 废铁枪身/枪管 + 木板枪托 + 纤维背带缠带，并吃掉 1 个
		// 4倍镜作本体镜（默认 4 倍开镜的来源，见
		// ULDWeaponData::CreateSniperRifleData 的
		// ScopeMagnification=4；装配件瞄具仍以配件倍率为准）。
		// 材料价压在游商限量售价之下但吃稀缺 Scope4x，逼
		// 玩家在「4倍镜装步枪」与「攒狙击」之间取舍。
		// 7.62 狙击弹：拆 5.56 步枪弹重装大口径（与土制手雷
		// 拆霰弹取火药同口径，工程无火药/底火材料），3 发
		// 5.56 + 1 废铁出 3 发狙击弹、绑工作台 10s，单发
		// 成本高于游商常售价的机会成本防无限刷弹。产物/
		// 材料 Id 均已登记物品表（SniperRifle/Ammo_762 在
		// 表尾，见 LDItemTypes.cpp）——
		Add(TEXT("SniperRifle"), TEXT("长夜狙击步枪"), FLDItemAmount(TEXT("SniperRifle"), 1),
			{ FLDItemAmount(TEXT("Scrap"), 20), FLDItemAmount(TEXT("Plank"), 4),
			  FLDItemAmount(TEXT("Fiber"), 4), FLDItemAmount(TEXT("Scope4x"), 1) }, 40.f, TEXT("Workbench"));
		Add(TEXT("Ammo_762"), TEXT("7.62狙击弹（拆弹重装）"), FLDItemAmount(TEXT("Ammo_762"), 3),
			{ FLDItemAmount(TEXT("Ammo_556"), 3), FLDItemAmount(TEXT("Scrap"), 1) }, 10.f, TEXT("Workbench"));

		// —— 木弓（2027-01-01 弓物品登记批，追加表尾）：
		// 首件可制作远程武器，绑工作台 10s（弓身烤弯定型
		// + 纤维搓弦须在台上做，不野外随手搓；与废铁护甲
		// 同站，回营地备弓）。材料 Wood x6 + Fiber x3：
		// 量级压在石斧（Wood x2 + Stone x3 + Fiber x1、
		// 随身 5s）之上、狙击枪（Scrap x20 + Scope4x、
		// 40s）之下——满蓄 45 伤远程先手值这个价，但材料
		// 全是可再生基础资源、不吃兽皮/废铁（弓是狩猎
		// 入口，不能反过来卡狩猎产出）。箭矢另走骨箭配方
		// （BoneArrow 出 Ammo_Arrow）。产物 Id 对齐
		// LDItems::WoodenBowItemId，装备入 1 号弓槽 ——
		Add(TEXT("WoodenBow"), TEXT("木弓"), FLDItemAmount(TEXT("WoodenBow"), 1),
			{ FLDItemAmount(TEXT("Wood"), 6), FLDItemAmount(TEXT("Fiber"), 3) }, 10.f, TEXT("Workbench"));

		// —— 噪音诱饵（2027-01-01 集成批，World/LDNoiseDecoy，
		// 追加表尾）：废铁缠罐 + 纤维绑铃，随身可做、一次
		// 2 罐、6s（Docs/NoiseDecoy.md §5.2）——便宜的战术
		// 消耗品才有人愿意扔，材料与护甲/建造抢废铁形成
		// 取舍。产物/材料 Id 均已登记默认物品表
		// （NoiseDecoy/Scrap/Fiber）——
		Add(TEXT("NoiseDecoy"), TEXT("锈铃罐"), FLDItemAmount(TEXT("NoiseDecoy"), 2),
			{ FLDItemAmount(TEXT("Scrap"), 2), FLDItemAmount(TEXT("Fiber"), 1) }, 6.f);

		// —— 伙伴犬装备（2027-01-01 集成批，Docs/DogGear.md
		// §3）：前期档只吃狩猎产出随身可做，中期档绑工作台+
		// 废铁与玩家废铁护甲同节奏。产物/材料 Id 均已登记
		// 默认物品表（Dog*/Hide/Fiber/Scrap）——
		Add(TEXT("DogCollar"), TEXT("兽皮项圈"), FLDItemAmount(TEXT("DogCollar"), 1),
			{ FLDItemAmount(TEXT("Hide"), 2), FLDItemAmount(TEXT("Fiber"), 2) }, 6.f);
		Add(TEXT("DogScoutCollar"), TEXT("侦察项圈"), FLDItemAmount(TEXT("DogScoutCollar"), 1),
			{ FLDItemAmount(TEXT("Scrap"), 3), FLDItemAmount(TEXT("Hide"), 1), FLDItemAmount(TEXT("Fiber"), 2) }, 12.f, TEXT("Workbench"));
		Add(TEXT("DogSaddlebag"), TEXT("兽皮鞍袋"), FLDItemAmount(TEXT("DogSaddlebag"), 1),
			{ FLDItemAmount(TEXT("Hide"), 4), FLDItemAmount(TEXT("Fiber"), 4) }, 12.f);
		Add(TEXT("DogReinforcedSaddlebag"), TEXT("加固鞍袋"), FLDItemAmount(TEXT("DogReinforcedSaddlebag"), 1),
			{ FLDItemAmount(TEXT("Leather"), 3), FLDItemAmount(TEXT("Scrap"), 4), FLDItemAmount(TEXT("Fiber"), 4) }, 20.f, TEXT("Workbench"));
		Add(TEXT("DogHideVest"), TEXT("兽皮护甲背心"), FLDItemAmount(TEXT("DogHideVest"), 1),
			{ FLDItemAmount(TEXT("Hide"), 5), FLDItemAmount(TEXT("Fiber"), 3) }, 14.f);
		Add(TEXT("DogScrapVest"), TEXT("废铁护甲背心"), FLDItemAmount(TEXT("DogScrapVest"), 1),
			{ FLDItemAmount(TEXT("Scrap"), 8), FLDItemAmount(TEXT("Leather"), 2), FLDItemAmount(TEXT("Fiber"), 2) }, 22.f, TEXT("Workbench"));

		// —— 武器涂层剂（2027-01-01 涂层集成批，追加表尾，
		// Docs/AmmoCoating.md §4）：绑工作台研磨调配。Docs
		// 建议的毒囊/油脂/麻痹腺体尚未登记物品表（无掉落
		// 来源），本批材料只用已登记物品：毒涂层剂草药研汁
		// +纤维作载体、燃烧涂层剂纤维浸木脂（不用汽油桶，
		// 汽油是摩托燃料硬通货不与骑行抢资源）、麻痹涂层剂
		// 草药用量最重（控场药最贵）。产物/材料 Id 均已登记
		// 默认物品表（*Coating/Herb/Fiber/Wood）——
		Add(TEXT("VenomCoating"), TEXT("毒涂层剂"), FLDItemAmount(TEXT("VenomCoating"), 1),
			{ FLDItemAmount(TEXT("Herb"), 2), FLDItemAmount(TEXT("Fiber"), 1) }, 8.f, TEXT("Workbench"));
		Add(TEXT("IncendiaryCoating"), TEXT("燃烧涂层剂"), FLDItemAmount(TEXT("IncendiaryCoating"), 1),
			{ FLDItemAmount(TEXT("Fiber"), 2), FLDItemAmount(TEXT("Wood"), 1) }, 8.f, TEXT("Workbench"));
		Add(TEXT("ParalyzingCoating"), TEXT("麻痹涂层剂"), FLDItemAmount(TEXT("ParalyzingCoating"), 1),
			{ FLDItemAmount(TEXT("Herb"), 3), FLDItemAmount(TEXT("Fiber"), 1) }, 10.f, TEXT("Workbench"));

		// —— 盐腌保鲜（2027-01-01 制盐盘集成批，追加表
		// 尾，Docs/SaltPan.md 配方建议）：制盐盘晒的盐
		// 腌生肉/生鱼直出肉干/鱼干（产物复用晾晒架干货
		// DriedMeat/DriedFish，腐败档/饱食全走既有口径，
		// 不另设腌肉物品）。配方 Id 与产物 Id 分开登记
		// （SaltCuredMeat 出 DriedMeat、SaltCuredFish 出
		// DriedFish，同 BandageFromCloth 口径）。绑工作
		// 台 15 秒（Docs 建议制作台/篝火旁 10~20 秒，取
		// 工作台：腌制是回营备粮动作、不野外随手搓，与
		// 护甲/涂层同站；随身口径不做）：晾晒架风干免
		// 费但慢+怕雨，盐腌花盐（2 份水晒 900 秒换
		// 2~3 份盐）换快+不看天，两条保鲜路线并存。
		// 材料/产物 Id 均已登记默认物品表（Salt 本批
		// 新增、RawMeat/RawFish/DriedMeat/DriedFish 既
		// 有）——
		Add(TEXT("SaltCuredMeat"), TEXT("盐腌肉干"), FLDItemAmount(TEXT("DriedMeat"), 1),
			{ FLDItemAmount(TEXT("Salt"), 1), FLDItemAmount(TEXT("RawMeat"), 1) }, 15.f, TEXT("Workbench"));
		Add(TEXT("SaltCuredFish"), TEXT("盐腌鱼干"), FLDItemAmount(TEXT("DriedFish"), 1),
			{ FLDItemAmount(TEXT("Salt"), 1), FLDItemAmount(TEXT("RawFish"), 1) }, 15.f, TEXT("Workbench"));

		// —— 奶酪炖肉（2027-01-01 奶酪下游配方批，追加表尾，
		// Docs/CheeseRecipes.md）：奶酪压制架成品 Cheese 的
		// 篝火出口，Cheese x1 + RawMeat x1 + Wood x1、绑
		// Campfire 15 秒（与营地炖肉 HeartyStew 同站同时长）。
		// 与营地炖肉（RawMeat x2 + Herb x1 + Wood x1）的取舍：
		// 少吃 1 生肉+1 草药、多吃 1 奶酪（=2 份羊奶压 900
		// 秒的加工链），换即时饱食 85（炖肉 80）+ 同款饱腹
		// 增益（Satiating 衰减 x0.5、300 秒，见
		// ULDMealBuffComponent 按产物 Id 认增益）；狩猎盈余
		// 不够、畜牧有余时靠奶酪补位，奶酪单吃（饱食 65、
		// 慢腐储备）与炖成餐食（更顶饱带增益、但腐败升到
		// 餐食档 1.8/游戏小时）二选一。产物/材料 Id 均已
		// 登记默认物品表（CheeseStew 本批新增表尾、Cheese/
		// RawMeat/Wood 既有）——
		Add(TEXT("CheeseStew"), TEXT("奶酪炖肉"), FLDItemAmount(TEXT("CheeseStew"), 1),
			{ FLDItemAmount(TEXT("Cheese"), 1), FLDItemAmount(TEXT("RawMeat"), 1), FLDItemAmount(TEXT("Wood"), 1) }, 15.f, TEXT("Campfire"));

		// —— 玻璃罐下游罐头（2027-01-01 GlassJar 下游批，
		// 追加表尾，Docs/GlassJarUses.md）：玻璃工坊的罐
		// 子两条真实下游——罐装烤肉绑篝火热封（罐 1+烤
		// 食 1、20 秒，热封要火、不随身搓）；腌蛋罐头绑
		// 工作台盐腌（罐 1+盐 1+鸡蛋 2、15 秒，与盐腌
		// 肉干/鱼干同站同时长）。两产物饱食与原料同值、
		// 不加成，换的是密封档腐败 0.02/游戏小时的极长
		// 保质期（LDFoodSpoilageComponent）；罐子随配方
		// 占用、吃完返还空罐（空罐回收批，见
		// Docs/GlassJarUses.md）。材料/产物 Id 均已登记
		// 默认物品表（GlassJar/CookedFood/Salt/Egg 既有、
		// CannedMeat/PickledEgg 本批新增表尾）——
		Add(TEXT("CannedMeat"), TEXT("罐装烤肉"), FLDItemAmount(TEXT("CannedMeat"), 1),
			{ FLDItemAmount(TEXT("GlassJar"), 1), FLDItemAmount(TEXT("CookedFood"), 1) }, 20.f, TEXT("Campfire"));
		Add(TEXT("PickledEgg"), TEXT("腌蛋罐头"), FLDItemAmount(TEXT("PickledEgg"), 1),
			{ FLDItemAmount(TEXT("GlassJar"), 1), FLDItemAmount(TEXT("Salt"), 1), FLDItemAmount(TEXT("Egg"), 2) }, 15.f, TEXT("Workbench"));

		// —— 面包（2027-01-01 石磨磨坊集成批，追加表尾，
		// Docs/Mill.md）：面粉 Flour（石磨 2 小麦磨 240 秒
		// 出 1）+ 净水 + 木绑篝火烘 10 秒（烘烤要火，与烤
		// 鱼/烤蛋/奶酪炖肉同站；不给餐食增益，主食定位）。
		// 材料/产物 Id 均已登记默认物品表（Bread/Flour 本
		// 批新增表尾、CleanWater/Wood 既有）——
		Add(TEXT("Bread"), TEXT("面包"), FLDItemAmount(TEXT("Bread"), 1),
			{ FLDItemAmount(TEXT("Flour"), 1), FLDItemAmount(TEXT("CleanWater"), 1), FLDItemAmount(TEXT("Wood"), 1) }, 10.f, TEXT("Campfire"));

		// —— 油炸鱼 + 燃烧瓶油料变体（2027-01-01 榨油坊集
		// 成批，追加表尾，Docs/OilPress.md）：食用油
		// CookingOil（榨油坊 3 种子冷榨 300 秒出 1）两条下
		// 游——油炸鱼绑篝火 8 秒（饱食 75/回血 8 高于烤鱼
		// 55/5，1 油换；腐败 1.2 现做现吃）；燃烧瓶油料变
		// 体随身可做（纤维 2+食用油 2 出 2 瓶，汽油版纤维
		// 2+汽油桶 1 出 3 瓶，油不如汽油烈、省汽油给摩托）。
		// 材料/产物 Id 均已登记（FriedFish/CookingOil 本批
		// 新增表尾、RawFish/Wood/Fiber/Molotov 既有）——
		Add(TEXT("FriedFish"), TEXT("油炸鱼"), FLDItemAmount(TEXT("FriedFish"), 1),
			{ FLDItemAmount(TEXT("RawFish"), 1), FLDItemAmount(TEXT("CookingOil"), 1), FLDItemAmount(TEXT("Wood"), 1) }, 8.f, TEXT("Campfire"));
		Add(TEXT("MolotovOil"), TEXT("燃烧瓶（油料）"), FLDItemAmount(TEXT("Molotov"), 2),
			{ FLDItemAmount(TEXT("Fiber"), 2), FLDItemAmount(TEXT("CookingOil"), 2) }, 6.f);

		// —— 陶罐炖肉（2027-01-01 陶器坊批，追加表尾，
		// Docs/Pottery.md）：陶罐 ClayPot 的烹饪容器下游
		// ——陶罐 x1 + 生肉 x1 + 草药 x1 + 木 x1 绑篝火
		// 15 秒出营地炖肉 HeartyStew x1（产物复用既有
		// 餐食，即时回复与饱腹增益 300s 全走
		// ULDMealBuffComponent 按产物 Id 认增益，同蛋奶
		// 炖肉口径）。与营地炖肉原配方（生肉 x2+草药+木）
		// 的取舍：陶罐慢炖锁汁省一份生肉，代价是陶罐直火
		// 久烧开裂报废、随配方消耗（与玻璃罐吃完返还空罐
		// 形成对照：陶罐便宜可再生但一次性，玻璃罐贵而
		// 可回收）。材料/产物 Id 均已登记（ClayPot 本批
		// 新增表尾、RawMeat/Herb/Wood/HeartyStew 既有）——
		Add(TEXT("ClayPotStew"), TEXT("陶罐炖肉"), FLDItemAmount(TEXT("HeartyStew"), 1),
			{ FLDItemAmount(TEXT("ClayPot"), 1), FLDItemAmount(TEXT("RawMeat"), 1), FLDItemAmount(TEXT("Herb"), 1), FLDItemAmount(TEXT("Wood"), 1) }, 15.f, TEXT("Campfire"));

		// —— 丝绸（2027-01-02 蚕架集成批，追加表尾，
		// Docs/SilkwormRack.md §6）：蚕丝 x4 + 布料 x1 绑
		// 工作台 20 秒出丝绸 x1（不改织布机纤维单料槽）。
		// 材料/产物 Id 均已登记（SilkThread/SilkCloth 本批
		// 新增表尾、Cloth 既有）。默认配方 70 -> 71 条——
		Add(TEXT("SilkClothFromSilk"), TEXT("丝绸"), FLDItemAmount(TEXT("SilkCloth"), 1),
			{ FLDItemAmount(TEXT("SilkThread"), 4), FLDItemAmount(TEXT("Cloth"), 1) }, 20.f, TEXT("Workbench"));

		// —— 丝绸内衬皮甲套（2027-01-02 丝绸下游批，追加
		// 表尾，Docs/SilkDownstream.md）：薄皮外层 + 多层
		// 丝绸内衬，绑工作台裁切缝制（与皮革/废铁套同站）。
		// 材料是「以绸代皮」不是「皮上加绸」：整套 Leather
		// 6（皮革套 11）+ SilkCloth 4（= 蚕丝 16 + 布料 4，
		// 约两满架蚕丝）+ Fiber 4，省皮革/不吃废铁，换养蚕
		// 加工链；总防御 28 介于皮革 24 与废铁 32 之间、
		// 整套负重 2.9kg 低于皮革套 3.3kg（防御/耐久/负重
		// 口径见 LDEquipmentComponent 与 LDItemTypes）。
		// 时长 10/16/13s 介于同槽皮革套（8/14/11s）与废铁
		// 套（12/18/15s）之间。产物/材料 Id 均已登记默认
		// 物品表（LeatherSilk* 本批新增表尾、Leather/
		// SilkCloth/Fiber 既有）——
		Add(TEXT("LeatherSilkCap"), TEXT("丝绸内衬皮帽"), FLDItemAmount(TEXT("LeatherSilkCap"), 1),
			{ FLDItemAmount(TEXT("Leather"), 1), FLDItemAmount(TEXT("SilkCloth"), 1), FLDItemAmount(TEXT("Fiber"), 1) }, 10.f, TEXT("Workbench"));
		Add(TEXT("LeatherSilkJacket"), TEXT("丝绸内衬皮夹克"), FLDItemAmount(TEXT("LeatherSilkJacket"), 1),
			{ FLDItemAmount(TEXT("Leather"), 3), FLDItemAmount(TEXT("SilkCloth"), 2), FLDItemAmount(TEXT("Fiber"), 2) }, 16.f, TEXT("Workbench"));
		Add(TEXT("LeatherSilkPants"), TEXT("丝绸内衬皮裤"), FLDItemAmount(TEXT("LeatherSilkPants"), 1),
			{ FLDItemAmount(TEXT("Leather"), 2), FLDItemAmount(TEXT("SilkCloth"), 1), FLDItemAmount(TEXT("Fiber"), 1) }, 13.f, TEXT("Workbench"));

		// —— 迷彩外套（2027-01-02 染坊批，追加表尾，
		// Docs/DyeVat.md）：迷彩布 DyedCloth 的护甲下游，
		// 绑工作台裁切缝制（与皮革套同站）。迷彩布 x2 正好
		// 一批染坊布料批产出（布料 2+草药 2 染 300 秒）+
		// 纤维 x2 缝线，12 秒介于布夹克布料版 7 秒（随身）
		// 与皮夹克 14 秒之间。防御 8.5/耐久 100 介于布夹克
		// 7/80 与皮夹克 10/120（LDEquipmentComponent 默认
		// 护甲表）；默认配方现 75 条（71+丝绸内衬3+本条1）。
		// 隐蔽加成已接（潜行组件装备修正口，集成批，
		// 见 Docs/DyeVat.md §隐蔽加成待接），先只做防御
		// 定位。材料/产物 Id 均已登记默认物品表
		// （DyedCloth/CamoJacket 本批新增表尾、Fiber 既有）——
		Add(TEXT("CamoJacket"), TEXT("迷彩外套"), FLDItemAmount(TEXT("CamoJacket"), 1),
			{ FLDItemAmount(TEXT("DyedCloth"), 2), FLDItemAmount(TEXT("Fiber"), 2) }, 12.f, TEXT("Workbench"));

		// —— 迷彩帽/迷彩裤（2027-01-02 迷彩套装批，追加
		// 表尾，Docs/CamoSet.md）：迷彩布 DyedCloth（染坊
		// 布料批产物）下游，与迷彩外套凑整套，绑工作台
		// 裁切缝制同外套/皮革套。帽迷彩布 x1+纤维 x1
		// 7 秒（介于布帽布料版 4 秒随身与皮帽 8 秒工作台
		// 之间）；裤迷彩布 x2+纤维 x1 10 秒（介于布长裤
		// 布料版 6 秒与皮裤 11 秒之间）。整套迷彩布共
		// 1+2+2=5 块，约两批半染坊布料批。防御帽
		// 5.5/裤 6.5、隐蔽帽 x0.93/裤 x0.92 与外套
		// x0.85 连乘（LDEquipmentComponent/
		// LDPlayerCharacter）。默认配方 75 -> 77 条。
		// 材料/产物 Id 均已登记默认物品表
		// （CamoCap/CamoPants 本批新增表尾、DyedCloth/
		// Fiber 既有）——
		Add(TEXT("CamoCap"), TEXT("迷彩帽"), FLDItemAmount(TEXT("CamoCap"), 1),
			{ FLDItemAmount(TEXT("DyedCloth"), 1), FLDItemAmount(TEXT("Fiber"), 1) }, 7.f, TEXT("Workbench"));
		Add(TEXT("CamoPants"), TEXT("迷彩裤"), FLDItemAmount(TEXT("CamoPants"), 1),
			{ FLDItemAmount(TEXT("DyedCloth"), 2), FLDItemAmount(TEXT("Fiber"), 1) }, 10.f, TEXT("Workbench"));
		return M;
	}();
	return Recipes;
}

const FLDCraftRecipe* ULDCraftingComponent::FindRecipe(FName RecipeId) const
{
	if (RecipeTable)
	{
		if (const FLDCraftRecipe* Row = RecipeTable->FindRow<FLDCraftRecipe>(RecipeId, TEXT("FindRecipe"), false))
		{
			return Row;
		}
	}
	return DefaultRecipes().Find(RecipeId);
}

TArray<FName> ULDCraftingComponent::GetAllRecipeIds() const
{
	TArray<FName> Ids;
	if (RecipeTable) Ids = RecipeTable->GetRowNames();
	if (Ids.IsEmpty()) DefaultRecipes().GetKeys(Ids);
	return Ids;
}

ULDInventoryComponent* ULDCraftingComponent::GetInventory() const
{
	return GetOwner() ? GetOwner()->FindComponentByClass<ULDInventoryComponent>() : nullptr;
}

void ULDCraftingComponent::SetNearbyStation(FName Station, bool bNearby)
{
	// 只在集合真变化时广播（篝火/工作台 1Hz 重复登记同状态不刷 UI）
	const bool bChanged = bNearby
		? !NearbyStations.Contains(Station)
		: NearbyStations.Contains(Station);
	if (!bChanged) return;
	if (bNearby) NearbyStations.Add(Station);
	else NearbyStations.Remove(Station);
	OnNearbyStationsChanged.Broadcast();
}

bool ULDCraftingComponent::CanCraft(FName RecipeId, FString& OutReason) const
{
	const FLDCraftRecipe* Recipe = FindRecipe(RecipeId);
	if (!Recipe) { OutReason = TEXT("未知配方"); return false; }
	if (!UnlockedRecipes.IsEmpty() && !UnlockedRecipes.Contains(RecipeId))
	{
		OutReason = TEXT("配方未解锁"); return false;
	}
	if (!Recipe->RequiredStation.IsNone() && !NearbyStations.Contains(Recipe->RequiredStation))
	{
		// 站标记是英文 Id，原因文案映射成中文（与制作面板
		// StationText 同口径，不把 Workbench/Campfire 漏给玩家）
		const FName Station = Recipe->RequiredStation;
		const FString StationName = Station == TEXT("Workbench") ? TEXT("工作台")
			: Station == TEXT("Campfire") ? TEXT("篝火")
			: Station.ToString();
		OutReason = FString::Printf(TEXT("需在%s旁制作"), *StationName);
		return false;
	}
	if (Queue.Num() >= MaxQueueLength) { OutReason = TEXT("制作队列已满"); return false; }
	const ULDInventoryComponent* Inv = GetInventory();
	if (!Inv) { OutReason = TEXT("无背包组件"); return false; }
	if (!Inv->HasItems(Recipe->Costs)) { OutReason = TEXT("材料不足"); return false; }
	OutReason.Reset();
	return true;
}

bool ULDCraftingComponent::EnqueueCraft(FName RecipeId)
{
	FString Reason;
	if (!CanCraft(RecipeId, Reason)) return false;
	const FLDCraftRecipe* Recipe = FindRecipe(RecipeId);
	ULDInventoryComponent* Inv = GetInventory();
	if (!Inv->ConsumeItems(Recipe->Costs)) return false; // 入队即扣材料

	FLDCraftQueueEntry Entry;
	Entry.RecipeId = RecipeId;
	Entry.TotalSeconds = Entry.RemainingSeconds = Recipe->CraftSeconds;
	Queue.Add(Entry);
	OnQueueChanged.Broadcast();
	ULDSaveSubsystem::MarkDirty(GetWorld());
	if (Recipe->CraftSeconds <= 0.f) CompleteHead();
	else RefreshTickEnabled();
	return true;
}

bool ULDCraftingComponent::CancelCraft(int32 QueueIndex)
{
	if (!Queue.IsValidIndex(QueueIndex)) return false;
	const FLDCraftQueueEntry Entry = Queue[QueueIndex];
	Queue.RemoveAt(QueueIndex);
	if (!Entry.bStarted)
	{
		if (const FLDCraftRecipe* Recipe = FindRecipe(Entry.RecipeId))
		{
			if (ULDInventoryComponent* Inv = GetInventory()) Inv->GrantItems(Recipe->Costs);
		}
	}
	OnQueueChanged.Broadcast();
	ULDSaveSubsystem::MarkDirty(GetWorld());
	RefreshTickEnabled();
	return true;
}

void ULDCraftingComponent::TickComponent(float DeltaTime, ELevelTick TickType,
	FActorComponentTickFunction* ThisTickFunction)
{
	Super::TickComponent(DeltaTime, TickType, ThisTickFunction);
	if (Queue.IsEmpty()) { RefreshTickEnabled(); return; }
	FLDCraftQueueEntry& Head = Queue[0];
	Head.bStarted = true;
	Head.RemainingSeconds -= DeltaTime;

	ProgressNotifyAccum += DeltaTime;
	if (ProgressNotifyAccum >= 0.25f) // 进度事件节流，不每帧刷 UI
	{
		ProgressNotifyAccum = 0.f;
		const float Frac = Head.TotalSeconds > 0.f
			? 1.f - FMath::Clamp(Head.RemainingSeconds / Head.TotalSeconds, 0.f, 1.f) : 1.f;
		OnCraftProgress.Broadcast(Head.RecipeId, Frac);
	}
	if (Head.RemainingSeconds <= 0.f) CompleteHead();
}

void ULDCraftingComponent::CompleteHead()
{
	if (Queue.IsEmpty()) return;
	const FLDCraftQueueEntry Entry = Queue[0];
	Queue.RemoveAt(0);
	if (const FLDCraftRecipe* Recipe = FindRecipe(Entry.RecipeId))
	{
		if (ULDInventoryComponent* Inv = GetInventory())
		{
			const int32 Leftover = Inv->AddItem(Recipe->Output.ItemId, Recipe->Output.Count);
			if (Leftover > 0) PendingOutput.Add(FLDItemAmount(Recipe->Output.ItemId, Leftover));
		}
		OnCraftFinished.Broadcast(Entry.RecipeId, Recipe->Output);
		// 通知任务系统（制作目标 + 曙光一日制作阶段），事件式无轮询
		if (AActor* Owner = GetOwner())
		{
			if (ULDQuestComponent* Quest = Owner->FindComponentByClass<ULDQuestComponent>())
			{
				Quest->NotifyCrafted(Entry.RecipeId, Recipe->Output.ItemId, Recipe->Output.Count);
			}
			// 成就「累计制作 25 件」与任务制作同完成点并列
			if (ULDAchievementComponent* Achievement = Owner->FindComponentByClass<ULDAchievementComponent>())
			{
				Achievement->NotifyCrafted(Entry.RecipeId, Recipe->Output.Count);
			}
		}
	}
	OnQueueChanged.Broadcast();
	ULDSaveSubsystem::MarkDirty(GetWorld());
	RefreshTickEnabled();
}

void ULDCraftingComponent::RefreshTickEnabled()
{
	SetComponentTickEnabled(!Queue.IsEmpty());
}

// ---- 存档 ----

FLDCraftingSaveData ULDCraftingComponent::ExportState() const
{
	FLDCraftingSaveData Data;
	Data.Queue = Queue;
	Data.PendingOutput = PendingOutput;
	Data.UnlockedRecipes = UnlockedRecipes;
	return Data;
}

void ULDCraftingComponent::ImportState(const FLDCraftingSaveData& Data)
{
	Queue = Data.Queue;
	PendingOutput = Data.PendingOutput;
	UnlockedRecipes = Data.UnlockedRecipes;
	// 补发上次没装下的产物
	if (ULDInventoryComponent* Inv = GetInventory())
	{
		for (int32 i = PendingOutput.Num() - 1; i >= 0; --i)
		{
			const int32 Leftover = Inv->AddItem(PendingOutput[i].ItemId, PendingOutput[i].Count);
			if (Leftover <= 0) PendingOutput.RemoveAt(i);
			else PendingOutput[i].Count = Leftover;
		}
	}
	OnQueueChanged.Broadcast();
	RefreshTickEnabled();
}

void ULDCraftingComponent::ExportToSave(ULDSaveGameEx* Save) const
{
	if (Save) Save->CraftingData = ExportState();
}

void ULDCraftingComponent::ImportFromSave(const ULDSaveGameEx* Save)
{
	if (Save) ImportState(Save->CraftingData);
}

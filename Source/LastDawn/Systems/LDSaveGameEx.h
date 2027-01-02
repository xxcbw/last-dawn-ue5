#pragma once
#include "CoreMinimal.h"
#include "LDSaveGame.h"
#include "Systems/LDSystemSaveData.h"
#include "Systems/LDInfectionComponent.h"
#include "Systems/LDAchievementComponent.h" // FLDAchievementSaveData（成就，v12）
#include "Systems/LDWeaponModComponent.h" // FLDWeaponModSaveData（武器改装，v17）
#include "Systems/LDCampProsperityComponent.h" // FLDCampProsperitySaveData（营地繁荣度，v17）
#include "Systems/LDSkillComponent.h" // FLDSkillSaveData（技能熟练度，v18）
#include "World/LDBedroll.h" // FLDSleepSaveData（睡眠记录，v19）
#include "Systems/LDCodexComponent.h" // FLDCodexSaveData（图鉴，v22）
#include "World/LDBloodMoonManager.h" // FLDBloodMoonSaveData（血月锚点，v22）
#include "World/LDFastTravelSign.h" // FLDFastTravelSaveData（路牌解锁，v22）
#include "Systems/LDWoundComponent.h" // FLDWoundSaveData（伤势，v27）
#include "Systems/LDFoodSpoilageComponent.h" // FLDChestFreshnessSaveData（食物新鲜度，v27）
#include "Systems/LDTraderReputationComponent.h" // FLDTraderReputationSaveData（游商声望，v28）
#include "Systems/LDMapExplorationComponent.h" // FLDMapExplorationSaveData（地图迷雾探索，v33）
#include "LDSaveGameEx.generated.h"

// 存档头：槽位列表 UI 只读头，不反序列化整档（手机上省 IO）。
USTRUCT(BlueprintType)
struct LASTDAWN_API FLDSaveHeader
{
	GENERATED_BODY()
	UPROPERTY() int32 SaveVersion = 0;
	UPROPERTY() int64 SavedAtUnixSeconds = 0;
	UPROPERTY() int32 DayCount = 1;
	UPROPERTY() float PlaySeconds = 0.f;
	UPROPERTY() FString SlotName;
};

// ============================================================================
// 扩展存档：继承现有 ULDSaveGame（位置/生存/旧背包 TMap 字段保留兼容），
// 新增各系统结构化数据 + 版本号。
// 版本口径：
//   v1 = 旧 ULDSaveGame（只有 TMap 背包，无 SaveVersion 字段，读出为 0）
//   v2 = 引入 InventoryData 格子背包
//   v3 = 引入制作/建造/任务/曙光一日
//   v4 = 背包溢出/主角战斗状态/世界状态（篝火/天气），昼夜天数时刻开始真捕获
//   v5 = 主角体温落盘（PlayerStateData.BodyTemperature，旧档默认中性 50）
//   v6 = 护甲装备落盘（EquipmentData 头/身/腿三槽 Id+耐久，旧档默认空槽）
//   v7 = 种植地块状态落盘（WorldData.CropPlots 按 PlotId 对号，
//        旧档空数组=地块保持关卡初始状态）
//   v8 = 背包格单件耐久落盘（FLDItemStack.Durability，卸下护甲返还
//        背包保留耐久）+ 带耐久溢出暂存（InventoryData.
//        PendingOverflowStacks）；旧档格子耐久默认 -1（无耐久概念，
//        背包里护甲穿戴按满耐久，与旧行为一致）、暂存空数组
//   v9 = 雨水收集器蓄水落盘（WorldData.RainCollectors 按
//        CollectorId 对号，旧档空数组=收集器保持关卡初始蓄水）
//   v10 = 感染值落盘（InfectionData，旧档默认 0 无症状）
//   v11 = 营地防御陷阱状态落盘（WorldData.SpikeTraps 尖刺耐久按
//        TrapId 对号 + WorldData.TripwireAlarms 绊索武装状态按
//        AlarmId 对号，预置与自建件同覆盖；旧档空数组=预置陷阱
//        保持关卡初始满耐久/武装、自建尖刺按建造记录 Health
//        恢复）
//   v12 = 储物箱内容落盘（WorldData.StorageChests 按 ChestId
//        对号，旧档空数组=箱子保持关卡初始内容）+ 成就落盘
//        （AchievementData 已解锁集合+累计进度计数，旧档默认
//        空集合/空计数，读档不重播解锁 Toast）
//   v13 = 伙伴犬状态落盘（WorldData.CompanionDog 收服/血量/
//        饥饿/模式/倒地/位置，全图一只；旧档无此字段且读档按
//        读入版本 <13 跳过 ImportState，绝不把已收服犬重置为
//        未收服）
//   v14 = 游商当日库存落盘（WorldData.WanderingTrader 各商品
//        剩余量按 ItemId 对号 + 刷新日 StockDay，全图一名；
//        旧档无此字段且读档按读入版本 <14 跳过 ImportState，
//        库存由黎明/跨天刷新逻辑正常生成，同日读档不再重置
//        满额刷货）
//   v15 = 净水器状态落盘（WorldData.WaterPurifiers 浑水队列/
//        净水内仓/滤芯次数/过滤进度按 PurifierId 对号，预置与
//        自建件同覆盖；旧档无此字段且读档按读入版本 <15 跳过
//        恢复，净水器保持关卡初始空仓满滤芯）
//   v16 = 辐射值+摩托车落盘（WorldData.RadiationData 全局辐射值
//        经 ALDRadiationZone 静态共享口收集/恢复、无区在册也能
//        暂存，防护贡献不入档；WorldData.Motorcycles 按
//        MotorcycleId 对号恢复位置/Yaw/燃料/耐久，档里有而关卡
//        无此 Id 的车不自动 Spawn；旧档无此两字段且读档按读入
//        版本 <16 整段跳过，不清活辐射、不重置已骑走的车）
//   v17 = 电力+武器改装+营地繁荣度落盘（WorldData.Generators/
//        ElectricFences 按 Id 对号、WeaponModData 按 WeaponId
//        四槽方案、ProsperityData 只存历史最高+已领奖励；旧档
//        无此四字段反序列化为默认/空数组，读档按读入版本 <17
//        整段跳过，不重置发电机/围栏/当前改装/繁荣度历史）
//   v18 = 技能熟练度落盘（SkillData 5 项技能累计经验，等级读档
//        按阈值表推出；旧档无此字段反序列化为默认空数组，读档按
//        读入版本 <18 整段跳过，不重置当前熟练度）
//   v19 = 睡眠记录落盘（SleepData.LastSleptDay 最近一次睡醒的
//        DayCount，经 ALDBedroll 全图共享口收集/恢复；旧档无此
//        字段反序列化为默认 0，读档按读入版本 <19 整段跳过，
//        不清当前会话已睡记录）
//   v20 = 搜刮点落盘（WorldData.ScavengePoints 按 PointId 对号
//        恢复剩余物资/冷却剩余秒数，满包留剩余状态原样落盘；
//        旧档无此字段反序列化为空数组，读档按读入版本 <20 整
//        段跳过，搜刮点保持关卡初始满物资）
//   v21 = 探照灯落盘（WorldData.Searchlights 按 SearchlightId
//        对号恢复耐久，通电/亮灯/手动覆盖不存、读档重新注册
//        由发电机分配；旧档无此字段反序列化为空数组，读档按
//        读入版本 <21 整段跳过，不重置活灯）
//   v22 = 图鉴+血月+快速旅行落盘（CodexData 已解锁条目集合、
//        BloodMoonData 已预警/已结算轮次锚点+累计熬过轮数、
//        FastTravelData 已解锁路牌 SignId 列表；旧档无此三
//        字段反序列化为默认空/0，读档按读入版本 <22 整段跳过
//        恢复，防默认空集合清掉当前会话图鉴/路牌解锁、防血月
//        锚点清零重复预警/重复发奖）
//   v23 = 每日委托刷新锚点落盘（QuestData.DailyCommissionDay
//        最近刷新 3 条每日委托的 DayCount，定义按天种子重生成
//        不落盘、进度走 QuestData.Quests 固定槽位；旧档无此
//        字段反序列化为默认 0，读档按读入版本 <23 保留当前
//        会话锚点不覆盖，防默认 0 清锚点后同日重复刷新刷
//        奖励）
//   v24 = 畜牧围栏落盘（WorldData.LivestockPens 按 PenId 对号
//        恢复物种/数量/饱腹剩余/产出进度/已存产出；旧档无此
//        字段反序列化为空数组，读档按读入版本 <24 整段跳过，
//        围栏保持关卡预置/当前状态不重置）
//   v25 = 携带动物落盘（WorldData.CarriedAnimalSpecies 主角
//        手里抱着的一只物种，None=空手；旧档无此字段反序列
//        化为 None，读档按读入版本 <25 整段跳过、不重置当前
//        携带，防默认 None 清掉手里动物；读档只恢复携带状态、
//        不刷野生实体）
//   v26 = 死亡遗物包+捕兽陷阱落盘（WorldData.DeathCache 单
//        字段存唯一遗物包位置/内容/剩余秒数，离线不扣寿命；
//        WorldData.SnareTraps 按 TrapId 对号恢复状态/耐久/
//        诱饵/待收获产出，离线不结算捕获；旧档无此两字段反
//        序列化为默认，读档按读入版本 <26 整段跳过、不重置
//        活包/活陷阱；新游戏清会话遗物包防串档）
//   v27 = 伤势+食物新鲜度落盘（WoundData 出血等级/骨折
//        状态/恢复进度；BackpackFreshnessData 背包新鲜度
//        平行数组与格同序；ChestFreshnessData 储物箱新鲜度
//        按 ChestId 对号；旧档无此三字段反序列化为默认/空，
//        读档按读入版本 <27 整段跳过、不清活伤势/活新鲜度，
//        离线不补算腐败）
//   v28 = 游商声望落盘（TraderReputationData 点数/历史最高
//        档/天数锚点/累计计数，档位由点数与最高档推导不单独
//        存；旧档无此字段反序列化为默认陌生 0 点，读档按读入
//        版本 <28 整段跳过、不重置活声望，同伙伴犬口径；
//        同版 WorldData.Watchtowers 瞭望塔数组按 WatchtowerId
//        对号恢复警戒开关/驻守 NPC，旧档空数组整段跳过）
//   v29 = 搜刮刷新点+伙伴犬装备落盘（WorldData.
//        LootRefreshPoints 按 LootPointId 对号恢复剩余物资/
//        冷却 ReadyDay；WorldData.CompanionDogGear 犬三槽
//        装备 Id+耐久/鞍袋储物；旧档无此两字段反序列化为
//        默认，读档按读入版本 <29 整段跳过，搜刮点保持关卡
//        初始满物资、犬装备保持空槽）
//   v30 = 建筑构件升级档位落盘（BuildingData.Pieces[i].
//        UpgradeTier 木质/石质/加固，嵌套在既有建造记录内；
//        旧档无此字段反序列化为木质，与旧档实际状态一致，
//        读档按读入版本 <30 把档位整段归木质、建筑本身照常
//        恢复不重置，见 ULDSaveSubsystem::ApplyLoadedState）
//   v31 = 伙伴犬鞍袋食物新鲜度落盘（WorldData.
//        CompanionDogGear.StorageFreshness 与鞍袋储物格平行
//        数组、-1=空格/非易腐，嵌套在 v29 犬装备结构内；
//        旧档无此字段反序列化为空数组，读档按读入版本 <31
//        把新鲜度整段剥离后恢复犬装备——鞍袋物品本身照常
//        恢复不重置、易腐物按新鲜计，离线不补算腐败）
//   v32 = 营地居民落盘（WorldData.CampResidents 无线电求救
//        救回的居民 NpcId/位置/Yaw/救回天数，运行时生成
//        Actor 靠此重建、人口计数与居民实体对齐；核心五人等
//        关卡预置 NPC 不入数组。旧档无此字段反序列化为空
//        数组，读档按读入版本 <32 整段跳过恢复——不移除/
//        不重置当前会话已有居民、不动 camp_population，
//        之后写档开始捕获居民）
//   v33 = 地图迷雾探索落盘（MapExplorationData 已探索位图
//        144 格 18 字节 + 网格几何 + 里程碑掩码，16m 网格
//        12×12 罩 ±96m 七区；旧档无此字段反序列化为默认空
//        位图/零几何，读档按读入版本 <33 整段跳过恢复——
//        不拿空位图清掉当前会话已探索、不动里程碑掩码，
//        之后写档开始捕获探索进度；同版 WorldData.FermentBarrels
//        发酵桶批次/成酿/进度按 BarrelId 落盘，旧档 <33 整段
//        跳过不重置活桶）
//   v34 = 温室大棚落盘（WorldData.Greenhouses 通风口开关按
//        GreenhouseId 对号，位置/耐久走建造记录；同版
//        WorldData.CropPlots[i].FrostSeconds 作物冻害累计，
//        旧档反序列化为 0 无冻害、与旧档无冻害系统状态一致；
//        旧档无 Greenhouses 字段反序列化为空数组，读档按读入
//        版本 <34 整段跳过温室恢复——不拿默认关棚覆盖当前
//        会话通风口状态，之后写档开始捕获）
//   v35 = 地窖保鲜储藏落盘（WorldData.RootCellars 窖内格子+
//        平行新鲜度按 CellarId 对号，空窖入档防预置窖初始
//        内容刷回，位置/耐久走建造记录；旧档无 RootCellars
//        字段反序列化为空数组，读档按读入版本 <35 整段跳过
//        地窖恢复——不拿空数组清当前会话窖内物品，之后写档
//        开始捕获。弹药涂层/天气预报为运行时状态不进存档、
//        不升版）
//   v36 = 气象站落盘（WorldData.WeatherStations 开关
//        bEnabled 按 StationId 对号，位置/耐久走建造记录、
//        Health 仅预置座兜底；旧档无 WeatherStations 字段
//        反序列化为空数组，读档按读入版本 <36 整段跳过气象
//        站恢复——不拿默认开机覆盖当前会话开关，之后写档
//        开始捕获；恢复后重新注入预报准确率档位）
//   v37 = 太阳能板落盘（WorldData.SolarPanels 耐久按 SolarId
//        对号，位置/耐久走建造记录、Health 仅预置块兜底，出
//        力/并网不存档读档现算；旧档无 SolarPanels 字段反序
//        列化为空数组，读档按读入版本 <37 整段跳过太阳能板恢
//        复——不拿默认值覆盖当前会话活板，之后写档开始捕获）
//   v38 = 蓄电池组落盘（WorldData.BatteryBanks 电量
//        StoredWh 按 BatteryId 对号，位置/朝向/耐久走建造
//        记录、Location/Yaw/Health 仅预置座兜底，充放/并网
//        不存档读档由发电机结算现算，离线不结算；旧档无
//        BatteryBanks 字段反序列化为空数组，读档按读入版本
//        <38 整段跳过蓄电池组恢复——不拿默认值覆盖当前会话
//        活电量，之后写档开始捕获；同版并入晾晒架
//        WorldData.DryingRacks 架位/成品仓按 RackId 对号、
//        离线不结算，不另升版，<38 同样整段跳过晾晒架恢复）
//   v39 = 堆肥箱+灌溉塔+蜂箱落盘（WorldData.CompostBins
//        料仓/成肥/进度按 BinId、WorldData.Irrigations
//        开关/水箱余水按 IrrigationId、WorldData.Beehives
//        蜂群/产蜜进度/存货按 HiveId 对号，位置/耐久走建
//        造记录、Health 仅预置座兜底，离线不结算；旧档无
//        三字段反序列化为空数组，读档按读入版本 <39 整段
//        跳过三系统恢复——不拿默认值覆盖当前会话活状态，
//        之后写档开始捕获；同版 FLDCropPlotSaveData 新增
//        施肥两字段 FertilizerGrowthMultiplier/
//        FertilizerRemainingSeconds，旧档反序列化为默认
//        1/0=未施肥、不整段跳过地块恢复）
//   v40 = 烛台+鞣皮架落盘（WorldData.CandleStands 燃料/
//        当前块余量/点燃态按 StandId、WorldData.
//        TanningRacks 架位剩余秒数/成品仓皮革按 RackId
//        对号，位置/耐久走建造记录、Health 仅预置件兜底，
//        离线不结算；旧档无两字段反序列化为空数组，读档按
//        读入版本 <40 整段跳过两系统恢复——不拿默认值覆盖
//        当前会话活状态，之后写档开始捕获；皮革 Leather
//        物品行追加表尾不升版、旧档无此物读档无碍）
//   v41 = 风力发电机+土窑+熏肉架落盘（WorldData.
//        WindTurbines 开关/耐久按 TurbineId、WorldData.
//        Kilns 批状态/闷烧剩余/成品木炭按 KilnId、
//        WorldData.Smokehouses 挂位/熏料/成品熏肉按
//        SmokehouseId 对号，位置/耐久走建造记录、Health
//        仅预置件兜底，出力/并网不存档读档现算，离线不
//        结算；旧档无三字段反序列化为空数组，读档按读入
//        版本 <41 整段跳过三系统恢复——不拿默认值覆盖当
//        前会话活状态，之后写档开始捕获；木炭 Charcoal/
//        熏肉 SmokedMeat 物品行追加表尾不另升版、旧档无
//        此物读档无碍）
//   v42 = 织布机落盘（WorldData.Looms 织位/剩余秒数/
//        成品仓布料按 LoomId 对号，位置/耐久走建造记
//        录、Health 仅预置机兜底，离线不结算；旧档无此
//        字段反序列化为空数组，读档按读入版本 <42 整段
//        跳过织布机恢复——不拿默认值覆盖当前会话活状
//        态，之后写档开始捕获；布料 Cloth 物品行追加表
//        尾、净水器滤芯种类 FilterKind 新增字段默认 0=
//        纤维，均不另升版、旧档读档无碍；风场倍率由季
//        节+高度现算不进存档）
//   v43 = 捕鱼笼+制盐盘+储水罐落盘（WorldData.FishTraps
//        饵料/进度/笼仓/下笼态按 TrapId、WorldData.
//        SaltPans 水源/晒制进度/成品盐按 SaltPanId、
//        WorldData.WaterTanks 存水/漏水进度按 TankId 对
//        号，位置/耐久走建造记录、Health 仅预置件兜底，
//        离线不结算；酸雨/雨天/昼夜注入态不入档、读档
//        后 GameMode 低频节拍重新注入。旧档无三字段反序
//        列化为空数组，读档按读入版本 <43 整段跳过三系
//        统恢复——不拿默认值覆盖当前会话活状态，之后写
//        档开始捕获；盐 Salt 物品行追加表尾、盐腌配方两
//        条，均不另升版、旧档无此物读档无碍）
//   v44 = 奶酪压制架+玻璃工坊+稻草人诱饵落盘
//        （WorldData.CheesePresses 压位/进度/成品奶酪按
//        CheesePressId、WorldData.Glassworks 批状态/剩余
//        秒数/成品玻璃罐按 GlassworksId、WorldData.
//        Scarecrows 引怪开关按 ScarecrowId 对号，位置/耐
//        久走建造记录、Health 仅预置件兜底（稻草人耐久
//        全走建造镜像），离线不结算；酸雨注入态不入档、
//        读档后 GameMode 低频节拍重新注入，玻璃工坊天气
//        自查。旧档无三字段反序列化为空数组，读档按读入
//        版本 <44 整段跳过三系统恢复——不拿默认值覆盖当
//        前会话活状态，之后写档开始捕获；奶酪 Cheese/玻
//        璃罐 GlassJar 物品行追加表尾，均不另升版、旧档
//        无此物读档无碍）
//   v45 = 石磨磨坊+榨油坊落盘（WorldData.Mills 料斗排队
//        小麦/本批进度/面粉仓面粉按 MillId、WorldData.
//        OilPresses 批状态/剩余秒数/成品仓食用油按
//        OilPressId 对号，位置/耐久走建造记录、Health 仅
//        预置件兜底，离线不结算；磨坊酸雨注入态不入档、
//        读档后 GameMode 低频节拍重新注入，榨油坊酸雨自
//        查。旧档无两字段反序列化为空数组，读档按读入版
//        本 <45 整段跳过两系统恢复——不拿默认值覆盖当前
//        会话活状态，之后写档开始捕获；小麦 Wheat/面粉
//        Flour/面包 Bread/食用油 CookingOil/油炸鱼
//        FriedFish 物品行追加表尾，均不另升版、旧档无此
//        物读档无碍）
//   v46 = 陶器坊落盘（WorldData.Potteries 批状态/剩余
//        秒数/成品仓陶罐按 PotteryId 对号，位置/耐久走
//        建造记录、Health 仅预置件兜底，离线不结算；
//        陶器坊天气自查不注入。旧档无此字段反序列化为
//        空数组，读档按读入版本 <46 整段跳过陶器坊恢
//        复——不拿默认值覆盖当前会话活状态，之后写档
//        开始捕获；黏土 Clay/陶罐 ClayPot/小麦种子
//        WheatSeed 物品行追加表尾，均不另升版、旧档无
//        此物读档无碍；烛台存档结构内加 OilPortions/
//        CurrentFuelType 两字段（双燃料，旧档默认 0/None
//        按纯蜂蜡口径恢复、不重置蜡量，同 v39 施肥字段
//        先例不另升版）；小麦地块复用 v7 作物存档字段
//        SeedItemId/YieldItemId/YieldCount，不另升版）
//   v47 = 陶罐容器 ClayPots 数组（腌制/待取/存水三态按
//        ClayPotId 对号，离线不结算；旧档 <47 整段跳过陶罐
//        恢复不重置；播种选种/烛台加料面板为纯 UI 不入档）
//   v48 = 蚕架 SilkwormRacks 数组（各层占用/剩余秒数/蚕丝
//        仓量按 RackId 对号，离线不结算；旧档 <48 整段跳过
//        蚕架恢复不重置；蚕丝/丝绸物品行追加表尾不另升版、
//        烛台取料为纯 UI 回调不入档、陶罐灌溉抽水复用既有
//        字段不另升版）
//   v49 = 染坊 DyeVats 数组（在染本批/剩余秒数/排队批次/
//        成品仓迷彩布与染色丝绸按 DyeVatId 对号，离线不
//        结算；旧档 <49 整段跳过染坊恢复不重置；桑叶/丝绸
//        内衬皮甲三件/迷彩布/染色丝绸/迷彩外套物品行追加
//        表尾不另升版、迷彩隐蔽修正不入档读档现算）
//   v50 = 信号塔 RadioTowers 数组（开关按 TowerId 对号，
//        位置/耐久走建造记录、Health 仅手工座兜底，通电态
//        不入档读档按发电机账面现算；旧档 <50 整段跳过信号
//        塔恢复不重置；预报 Precise 档与求救奖励加成均为
//        现算不入档）
//   v51 = 蒸馏器 Stills 数组（在蒸本批/剩余秒数/排队批次/
//        成品仓烈酒按 StillId 对号，离线不结算；旧档 <51
//        整段跳过蒸馏器恢复不重置；烈酒 Spirits 物品行追加
//        表尾不另升版、烈酒暖身增益不入档读档消失）（当前）
// 迁移在 MigrateIfNeeded 里单向向前，旧字段 Inventory 始终同步写一份，
// 保证回退到旧构建也能读到资源数量（降级兼容）。
// 槽位与网页版 lastdawn_dev60__ / 公众 v58 完全隔离（沿用 LDSettings 口径）。
// ============================================================================
UCLASS()
class LASTDAWN_API ULDSaveGameEx : public ULDSaveGame
{
	GENERATED_BODY()
public:
	static constexpr int32 CurrentSaveVersion = 51;

	UPROPERTY() FLDSaveHeader Header;
	UPROPERTY() FLDInventorySaveData InventoryData;
	UPROPERTY() FLDCraftingSaveData CraftingData;
	UPROPERTY() FLDBuildingSaveData BuildingData;
	UPROPERTY() FLDQuestSaveData QuestData;
	UPROPERTY() FLDStorySaveData StoryData; // 背景故事进度（章节/结局计数器/碎片/NPC链）
	UPROPERTY() FLDPlayerStateSaveData PlayerStateData; // 武器槽/耐久/弹匣/体力/体温/手电
	UPROPERTY() FLDWorldSaveData WorldData; // 篝火/天气/种植地块/雨水收集器/防御陷阱/储物箱/伙伴犬/游商库存/净水器/辐射值/摩托车（昼夜走旧字段 DayCount/TimeOfDay）
	UPROPERTY() FLDEquipmentSaveData EquipmentData; // 已装备护甲三槽（v6，旧档默认空槽）
	UPROPERTY() FLDInfectionSaveData InfectionData; // 感染值（v10，旧档默认 0）
	UPROPERTY() FLDAchievementSaveData AchievementData; // 成就已解锁+累计进度（v12，旧档默认空）
	UPROPERTY() FLDWeaponModSaveData WeaponModData; // 武器改装四槽方案（v17，旧档默认空）
	UPROPERTY() FLDCampProsperitySaveData ProsperityData; // 繁荣度历史最高+已领（v17，旧档默认 1/空）
	UPROPERTY() FLDSkillSaveData SkillData; // 技能熟练度累计经验（v18，旧档默认空、<18 跳过恢复）
	UPROPERTY() FLDSleepSaveData SleepData; // 睡眠记录 LastSleptDay（v19，旧档默认 0、<19 跳过恢复）
	UPROPERTY() FLDCodexSaveData CodexData; // 图鉴已解锁条目（v22，旧档默认空、<22 跳过恢复）
	UPROPERTY() FLDBloodMoonSaveData BloodMoonData; // 血月预警/结算锚点（v22，旧档默认 0、<22 跳过恢复）
	UPROPERTY() FLDFastTravelSaveData FastTravelData; // 已解锁路牌（v22，旧档默认空、<22 跳过恢复）
	UPROPERTY() FLDWoundSaveData WoundData; // 伤势出血/骨折/恢复进度（v27，旧档默认无伤、<27 跳过恢复）
	UPROPERTY() TArray<float> BackpackFreshnessData; // 背包新鲜度平行数组（v27，与背包格同序、-1=空格/非易腐，<27 跳过）
	UPROPERTY() TArray<FLDChestFreshnessSaveData> ChestFreshnessData; // 储物箱新鲜度按 ChestId（v27，<27 跳过）
	UPROPERTY() FLDTraderReputationSaveData TraderReputationData; // 游商声望点数/最高档/锚点（v28，旧档默认陌生 0 点、<28 跳过恢复）
	UPROPERTY() FLDMapExplorationSaveData MapExplorationData; // 地图迷雾探索位图+网格几何+里程碑掩码（v33，旧档默认空位图、<33 跳过恢复不清当前探索）

	// 读档后调用：把旧版本数据迁到当前结构。返回是否发生了迁移。
	bool MigrateIfNeeded();
	// 写档前调用：刷新头信息 + 同步旧字段 Inventory（降级兼容）。
	void PrepareForSave(const FString& SlotName, double PlaySeconds);
};

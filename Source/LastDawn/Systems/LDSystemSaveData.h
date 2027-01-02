#pragma once
#include "CoreMinimal.h"
#include "Systems/LDItemTypes.h"
#include "World/LDCropPlot.h" // FLDCropPlotSaveData（种植地块状态）
#include "World/LDRainCollector.h" // FLDRainCollectorSaveData（雨水收集器蓄水）
#include "World/LDSpikeTrap.h" // FLDSpikeTrapSaveData（尖刺陷阱耐久）
#include "World/LDTripwireAlarm.h" // FLDTripwireAlarmSaveData（绊索武装状态）
#include "World/LDStorageChest.h" // FLDStorageChestSaveData（储物箱内容）
#include "World/LDCompanionDog.h" // FLDCompanionDogSaveData（伙伴犬状态）
#include "World/LDWanderingTrader.h" // FLDWanderingTraderSaveData（游商当日库存）
#include "World/LDWaterPurifier.h" // FLDWaterPurifierSaveData（净水器队列/内仓/滤芯）
#include "World/LDRadiationZone.h" // FLDRadiationSaveData（辐射值，v16）
#include "World/LDMotorcycle.h" // FLDMotorcycleSaveData（摩托车，v16）
#include "World/LDGenerator.h" // FLDGeneratorState（发电机，v17）
#include "World/LDElectricFence.h" // FLDElectricFenceState（电网围栏，v17）
#include "World/LDAutoTurret.h" // FLDAutoTurretState（自动弩塔，v18）
#include "World/LDScavengePoint.h" // FLDScavengePointSaveData（搜刮点，v20）
#include "World/LDSearchlight.h" // FLDSearchlightState（探照灯，v21）
#include "World/LDLivestockPen.h" // FLDLivestockPenSaveData（畜牧围栏，v24）
#include "World/LDDeathCache.h" // FLDDeathCacheSaveData（死亡遗物包，v26）
#include "World/LDSnareTrap.h" // FLDSnareTrapSaveData（捕兽陷阱，v26）
#include "World/LDWatchtower.h" // FLDWatchtowerSaveData（瞭望塔，v28）
#include "World/LDLootRefreshPoint.h" // FLDLootRefreshSaveData（搜刮刷新点，v29）
#include "Systems/LDDogGearComponent.h" // FLDDogGearSaveData（伙伴犬装备，v29）
#include "Systems/LDCampPopulationComponent.h" // FLDCampResidentSaveData（营地居民，v32）
#include "World/LDFermentBarrel.h" // FLDFermentBarrelSaveData（发酵桶，v33）
#include "World/LDGreenhouse.h" // FLDGreenhouseSaveData（温室大棚，v34）
#include "World/LDRootCellar.h" // FLDRootCellarSaveData（地窖保鲜储藏，v35）
#include "World/LDWeatherStation.h" // FLDWeatherStationSaveData（气象站，v36）
#include "World/LDSolarPanel.h" // FLDSolarPanelSaveData（太阳能板，v37）
#include "World/LDBatteryBank.h" // FLDBatteryBankSaveData（蓄电池组，v38）
#include "World/LDDryingRack.h" // FLDDryingRackSaveData（晾晒架，v38 并入）
#include "World/LDCompostBin.h" // FLDCompostBinSaveData（堆肥箱，v39）
#include "World/LDIrrigation.h" // FLDIrrigationSaveData（灌溉塔，v39）
#include "World/LDBeehive.h" // FLDBeehiveSaveData（蜂箱，v39）
#include "World/LDCandleStand.h" // FLDCandleStandSave（烛台，v40）
#include "World/LDTanningRack.h" // FLDTanningRackSave（鞣皮架，v40）
#include "World/LDWindTurbine.h" // FLDWindTurbineSave（风力发电机，v41）
#include "World/LDKiln.h" // FLDKilnSave（土窑，v41）
#include "World/LDSmokehouse.h" // FLDSmokehouseSave（熏肉架，v41）
#include "World/LDLoom.h" // FLDLoomSaveData（织布机，v42）
#include "World/LDFishTrap.h" // FLDFishTrapSaveData（捕鱼笼，v43）
#include "World/LDSaltPan.h" // FLDSaltPanSaveData（制盐盘，v43）
#include "World/LDWaterTank.h" // FLDWaterTankSaveData（储水罐，v43）
#include "World/LDCheesePress.h" // FLDCheesePressSaveData（奶酪压制架，v44）
#include "World/LDGlassworks.h" // FLDGlassworksSaveData（玻璃工坊，v44）
#include "World/LDScarecrow.h" // FLDScarecrowSaveData（稻草人诱饵，v44）
#include "World/LDMill.h" // FLDMillSaveData（石磨磨坊，v45）
#include "World/LDOilPress.h" // FLDOilPressSaveData（榨油坊，v45）
#include "World/LDPottery.h" // FLDPotterySaveData（陶器坊，字段待集成升版）
#include "World/LDClayPot.h" // FLDClayPotSaveData（陶罐容器，v47）
#include "World/LDSilkwormRack.h" // FLDSilkwormRackSaveData（蚕架，v48）
#include "World/LDDyeVat.h" // FLDDyeVatSaveData（染坊，v49）
#include "World/LDRadioTower.h" // FLDRadioTowerSaveData（信号塔，v50）
#include "World/LDStill.h" // FLDStillSaveData（蒸馏器，v51）
#include "LDSystemSaveData.generated.h"

// ============================================================================
// 各系统可序列化状态（纯数据结构，无 UObject 引用）。
// 存档类 ULDSaveGameEx 只存这些结构；各组件 Export/Import 与之互转。
// 好处：存档格式与运行时对象解耦，版本迁移只改结构层，手机上序列化体积小。
// ============================================================================

// ---- 背包 ----
USTRUCT(BlueprintType)
struct LASTDAWN_API FLDInventorySaveData
{
	GENERATED_BODY()
	UPROPERTY() TArray<FLDItemStack> Slots;
	// 快捷栏：绑定的是背包格下标，-1 = 空。绑定格而非物品，保证同种物品多堆时指向明确。
	UPROPERTY() TArray<int32> HotbarSlots;
	UPROPERTY() int32 SelectedHotbar = 0;
	// 背包满/超重未能入包的溢出（GrantItems 暂存）：不存会读档丢物，
	// 与制作 PendingOutput 同口径落盘，腾出空间后自动补发
	UPROPERTY() TArray<FLDItemAmount> PendingOverflow;
	// 带耐久单件溢出暂存（v8 新增，每项恒 Count==1、Durability>=0）：
	// 卸下护甲背包满时暂存于此，腾空自动补发且耐久不丢；旧档无此
	// 字段反序列化为空数组。格子单件耐久本身在 Slots[i].Durability
	// （FLDItemStack v8 新增字段，旧档默认 -1=无耐久/满耐久口径）。
	UPROPERTY() TArray<FLDItemStack> PendingOverflowStacks;
};

// ---- 制作队列 ----
USTRUCT(BlueprintType)
struct LASTDAWN_API FLDCraftQueueEntry
{
	GENERATED_BODY()
	UPROPERTY() FName RecipeId = NAME_None;
	UPROPERTY() float RemainingSeconds = 0.f;
	UPROPERTY() float TotalSeconds = 0.f;
	// 材料在入队时已扣除；取消未开始的条目全额返还，进行中的不返（见制作组件）。
	UPROPERTY() bool bStarted = false;
};

USTRUCT(BlueprintType)
struct LASTDAWN_API FLDCraftingSaveData
{
	GENERATED_BODY()
	UPROPERTY() TArray<FLDCraftQueueEntry> Queue;
	// 已制作完成但背包满/超重未能入包的产物，腾出空间后自动补发，不丢东西。
	UPROPERTY() TArray<FLDItemAmount> PendingOutput;
	UPROPERTY() TArray<FName> UnlockedRecipes; // 空 = 全部默认解锁（骨架口径）
};

// ---- 建造 ----
// 建筑构件升级档位（v30 新增，Docs/BuildingUpgrade.md）：结构件
// （地基/墙/地板/屋顶）逐级 木质 -> 石质 -> 加固；Prop 设施恒
// 木质档（不可升级）。旧档（<v30）无此字段反序列化为 Wood，与
// 旧档实际状态一致；恢复侧另按读入版本 <30 把档位整段归 Wood
// （建筑本身照常恢复，不重置，见 ULDSaveSubsystem::
// ApplyLoadedState），防外部改档/降级回写串档位。
UENUM(BlueprintType)
enum class ELDBuildUpgradeTier : uint8
{
	Wood UMETA(DisplayName = "木质"),
	Stone UMETA(DisplayName = "石质"),
	Reinforced UMETA(DisplayName = "加固")
};

USTRUCT(BlueprintType)
struct LASTDAWN_API FLDPlacedBuildRecord
{
	GENERATED_BODY()
	UPROPERTY() FGuid Id;
	UPROPERTY() FName PieceId = NAME_None;
	UPROPERTY() FTransform Transform = FTransform::Identity;
	UPROPERTY() float Health = 0.f;
	// 结构完整性 0~1，由建造组件 BFS 重算，不信任存档值（读档后重算）。
	UPROPERTY() float Integrity = 1.f;
	// 升级档位（v30，见上枚举注释）；耐久上限 = 构件表 MaxHealth
	// x 档位倍率（口径唯一出处 ULDBuildingComponent），Health 仍是
	// 绝对耐久值，升级按比例换算不白嫖满血。
	UPROPERTY() ELDBuildUpgradeTier UpgradeTier = ELDBuildUpgradeTier::Wood;
};

USTRUCT(BlueprintType)
struct LASTDAWN_API FLDBuildingSaveData
{
	GENERATED_BODY()
	UPROPERTY() TArray<FLDPlacedBuildRecord> Pieces;
};

// ---- 任务 ----
UENUM(BlueprintType)
enum class ELDQuestType : uint8 { Main, Commission, Daily };

UENUM(BlueprintType)
enum class ELDQuestStatus : uint8 { Locked, Available, Active, ReadyToTurnIn, Completed, Failed };

UENUM(BlueprintType)
enum class ELDObjectiveType : uint8
{
	Gather,       // 采集 TargetId 物品
	Craft,        // 制作 TargetId 配方/产物
	Kill,         // 清剿感染者（TargetId 可空=任意）
	Build,        // 建造 TargetId 构件
	Reach,        // 到达地点（TargetId=地点标记名）
	ReturnToCamp  // 回营结算
};

USTRUCT(BlueprintType)
struct LASTDAWN_API FLDQuestObjectiveState
{
	GENERATED_BODY()
	UPROPERTY() int32 Progress = 0;
	UPROPERTY() bool bDone = false;
};

USTRUCT(BlueprintType)
struct LASTDAWN_API FLDQuestState
{
	GENERATED_BODY()
	UPROPERTY() FName QuestId = NAME_None;
	UPROPERTY() ELDQuestStatus Status = ELDQuestStatus::Available;
	UPROPERTY() TArray<FLDQuestObjectiveState> Objectives;
};

// 「曙光一日」每日闭环阶段：采集 -> 制作 -> 清剿 -> 回营结算
UENUM(BlueprintType)
enum class ELDDawnDayPhase : uint8
{
	NotStarted, Gather, Craft, Clear, Return, Settled
};

USTRUCT(BlueprintType)
struct LASTDAWN_API FLDDawnDayState
{
	GENERATED_BODY()
	UPROPERTY() int32 DayCount = 0;              // 属于第几天（与昼夜 DayCount 对齐）
	UPROPERTY() ELDDawnDayPhase Phase = ELDDawnDayPhase::NotStarted;
	UPROPERTY() int32 Gathered = 0;  UPROPERTY() int32 GatherTarget = 0;
	UPROPERTY() int32 Crafted = 0;   UPROPERTY() int32 CraftTarget = 0;
	UPROPERTY() int32 Killed = 0;    UPROPERTY() int32 KillTarget = 0;
	UPROPERTY() int32 Score = 0;                 // 结算评分（超额完成加分）
	// 叙事理由（Story.md 对应）：今日为何要采集/清剿、夜里为何有夜袭。
	// 存 Id 查文本表，不存长文本进存档；UI 按 Id 取当日文案。
	UPROPERTY() FName DawnDayReasonId = NAME_None;
	UPROPERTY() FName NightRaidReasonId = NAME_None;
	UPROPERTY() bool bNightRaidSurvived = false;
};

// ---- 剧情（背景故事挂钩，详见 LDStoryComponent.h / Docs/Story.md）----
USTRUCT(BlueprintType)
struct LASTDAWN_API FLDNpcChainState
{
	GENERATED_BODY()
	UPROPERTY() FName NpcId = NAME_None;
	UPROPERTY() int32 StageIndex = 0;   // 当前进行到委托链第几环
	UPROPERTY() int32 Affinity = 0;     // 好感度（量化，结局条件可用）
	UPROPERTY() bool bChainCompleted = false;
};

USTRUCT(BlueprintType)
struct LASTDAWN_API FLDStorySaveData
{
	GENERATED_BODY()
	// 主线章节进度：当前章（1~6）+ 已完成章节 Id 列表
	UPROPERTY() int32 CurrentChapter = 1;
	UPROPERTY() TArray<FName> CompletedChapters;
	// 可量化计数器：结局判定与剧情分支的唯一数据源
	// （Story.md §3.2 口径：fragments_found / npc_bond_total / mother_choice /
	//   camp_defense_level / camp_population / zones_cleared 等，及
	//   InfectedKilled / DaysSurvived / CampBuiltPieces 等玩法计数）
	UPROPERTY() TMap<FName, int32> Counters;
	// 已收集的环境叙事碎片 Id
	UPROPERTY() TArray<FName> CollectedFragments;
	// 5 个营地 NPC 个人委托链进度
	UPROPERTY() TArray<FLDNpcChainState> NpcChains;
	// 已达成的结局 Id（多周目记录，空=未通关）
	UPROPERTY() TArray<FName> AchievedEndings;
};

// ---- 主角状态（战斗组件本身不在 Systems/，由存档子系统统一捕获/恢复）----
// 武器本体是蓝图摆放的 Actor、不进存档；只存槽位状态，读档时按 WeaponId
// 与当前槽内武器核对一致才恢复耐久/弹匣，核对不上跳过（防串武器数据）。
// 备弹在背包里（Ammo_* 物品），随 InventoryData 落盘，不在此重复存。
USTRUCT(BlueprintType)
struct LASTDAWN_API FLDWeaponSlotSaveData
{
	GENERATED_BODY()
	UPROPERTY() FName WeaponId = NAME_None; // ULDWeaponData.WeaponId
	UPROPERTY() float Durability = 100.f;
	UPROPERTY() int32 AmmoInMagazine = 0;
};

USTRUCT(BlueprintType)
struct LASTDAWN_API FLDPlayerStateSaveData
{
	GENERATED_BODY()
	UPROPERTY() int32 CurrentWeaponSlot = 0;
	UPROPERTY() TArray<FLDWeaponSlotSaveData> WeaponSlots; // 下标=武器槽
	UPROPERTY() float Stamina = 100.f; // 生存组件体力（旧字段只存生命/饱食/水分）
	// 生存组件体温（0~100，中性 50）；v5 新增，旧档无此字段时
	// 反序列化保留默认值 50（中性），读档不冻不热，兼容旧档
	UPROPERTY() float BodyTemperature = 50.f;
	UPROPERTY() bool bFlashlightOn = false;
};

// ---- 世界状态（昼夜天数/时刻走 ULDSaveGame 旧字段 DayCount/TimeOfDay）----
// 篝火燃料/血量/点燃/陷落影响安全区与终局判定（bCampfireFell），必须落盘；
// 天气只存类型，读档 ForceWeather 给一段默认时长，不存剩余秒数。
// 种植地块（v7 新增）：每块地一条 FLDCropPlotSaveData，按 PlotId
// 对号恢复（阶段/种子/产出/生长进度/湿度/缺水累计）；旧档无此
// 字段反序列化为空数组，读档地块保持关卡初始状态（兼容旧档）。
// PlotId 为空的地块不入档（无对号标记），存档里无对应地块的
// 条目读档忽略（地块已从关卡移除）；离线生长不结算，口径见
// World/LDCropPlot.h 的 FLDCropPlotSaveData 注释。
// 雨水收集器（v9 新增）：每台一条 FLDRainCollectorSaveData，按
// CollectorId 对号恢复蓄水（关卡预置 Rain_Camp_01/02、自建件
// 按落点派生 Id）；旧档无此字段反序列化为空数组，读档收集器
// 保持关卡初始蓄水（兼容旧档）。离线蓄水不结算，口径见
// World/LDRainCollector.h 的 FLDRainCollectorSaveData 注释。
// 营地防御陷阱（v11 新增）：尖刺每座一条 FLDSpikeTrapSaveData 按
// TrapId 对号恢复耐久（关卡预置 Spike_Camp_01..04、自建件按落点
// 派生 SpikeTrap_Built_<X>_<Y>），绊索每道一条
// FLDTripwireAlarmSaveData 按 AlarmId 对号恢复武装状态（预置
// Tripwire_Camp_01/02、自建件派生 TripwireAlarm_Built_<X>_<Y>，
// 一次性已触发 bArmed=false 读档不重新武装；冷却不进存档）。
// 旧档（v10 及以前）无此两字段反序列化为空数组，读档整段跳过：
// 预置尖刺保持关卡满耐久、绊索保持关卡初始武装、自建尖刺按
// 建造记录 Health 恢复（兼容旧档）。双写口径：本两数组是陷阱
// Actor 状态的权威源；自建尖刺耐久在写档时另镜像回存档内
// BuildingData 对应记录 Health（见 ULDSaveSubsystem
// SyncSpikeTrapDurabilityToBuildingData），两处同值、读档先建造
// 重生后本数组覆盖，不互相打架。详见 Docs/DefenseTraps.md。
// 储物箱（v12 新增）：每台一条 FLDStorageChestSaveData，按
// ChestId 对号恢复全部格子（含空格与单件耐久；关卡预置
// Chest_Camp_01、自建件按落点派生 StorageChest_Built_<X>_<Y>）；
// 旧档（v11 及以前）无此字段反序列化为空数组，读档整段跳过、
// 箱子保持关卡初始内容 InitialContents（兼容旧档）。口径见
// World/LDStorageChest.h 的 FLDStorageChestSaveData 注释。
// 伙伴犬（v13 新增）：全图只放一只，单结构体 CompanionDog 存
// 收服/血量/饥饿/模式/倒地/位置（非数组、不按 Id 对号，恢复
// 时找关卡预置犬 ImportState）。旧档（v12 及以前）无此字段
// 反序列化为默认（未收服），且读档按读入版本 <13 整段跳过
// ImportState——绝不拿默认未收服态覆盖关卡里已收服的犬
// （同局先收服再读旧档，犬保持已收服；新开局犬本就是营地
// 受伤预置态，与旧档语义一致）。口径见 World/LDCompanionDog.h
// 的 FLDCompanionDogSaveData 注释。
// 游商当日库存（v14 新增）：全图只放一名游商，单结构体
// WanderingTrader 存各商品剩余量（按 ItemId 对号）+ 刷新日
// StockDay，恢复时找关卡预置游商 ImportState（须在昼夜天数/
// 时刻恢复之后，ImportState 靠落点同步黎明刷新守卫，防读档
// 后定时器误判跨天把恢复的库存刷满）。旧档（v13 及以前）无
// 此字段反序列化为默认（bHasTraderStock=false），且读档按
// 读入版本 <14 整段跳过 ImportState——库存保持当前状态、由
// 昼夜定时器的黎明/跨天刷新逻辑正常生成（同日读旧档不重置
// 满额、跨天落白天按新一天刷新），不报错。口径见
// World/LDWanderingTrader.h 的 FLDWanderingTraderSaveData 注释。
// 净水器（v15 新增）：每台一条 FLDWaterPurifierSaveData，按
// PurifierId 对号恢复浑水队列/净水内仓/滤芯次数/过滤进度
// （关卡预置 Purifier_Camp_01、自建件按落点派生
// WaterPurifier_Built_<X>_<Y>）；旧档（v14 及以前）无此字段
// 反序列化为空数组，且读档按读入版本 <15 整段跳过、净水器保持
// 关卡初始状态（空仓、满滤芯，兼容旧档）。离线过滤不结算，
// 口径见 World/LDWaterPurifier.h 的 FLDWaterPurifierSaveData
// 注释。
// 辐射值+摩托车（v16 新增，同一次升版）：RadiationData 单结构体
// 存玩家全局辐射值（防护贡献不入档，读档后装备/药物重报；收集/
// 恢复走 ALDRadiationZone 静态共享口，无区在册也能暂存/恢复，
// 首个区 BeginPlay 接管）；Motorcycles 每台一条
// FLDMotorcycleSaveData 按 MotorcycleId 对号恢复位置/Yaw/燃料/
// 耐久（关卡预置 Motorcycle_Camp_01，留空 Id 运行时按落点派生；
// 档里有、关卡无此 Id 的车不自动 Spawn，集成口径见
// World/LDMotorcycle.h）。旧档（v15 及以前）无此两字段反序列化
// 为默认（辐射 0/空数组），且读档按读入版本 <16 整段跳过：
// 绝不拿默认 0 清掉活辐射、也不重置已骑走的车（同伙伴犬口径）。
USTRUCT(BlueprintType)
struct LASTDAWN_API FLDWorldSaveData
{
	GENERATED_BODY()
	UPROPERTY() bool bHasCampfire = false; // 关卡无篝火时整块不恢复
	UPROPERTY() float CampfireFuelSeconds = 0.f;
	UPROPERTY() float CampfireHealth = 0.f;
	UPROPERTY() bool bCampfireLit = false;
	UPROPERTY() bool bCampfireFell = false;
	UPROPERTY() bool bHasWeather = false;
	UPROPERTY() int32 Weather = 0; // ELDWeather 编码
	UPROPERTY() TArray<FLDCropPlotSaveData> CropPlots; // v7，见上
	UPROPERTY() TArray<FLDRainCollectorSaveData> RainCollectors; // v9，见上
	UPROPERTY() TArray<FLDSpikeTrapSaveData> SpikeTraps; // v11，见上
	UPROPERTY() TArray<FLDTripwireAlarmSaveData> TripwireAlarms; // v11，见上
	UPROPERTY() TArray<FLDStorageChestSaveData> StorageChests; // v12，见上
	UPROPERTY() FLDCompanionDogSaveData CompanionDog; // v13，见上（全图一只）
	UPROPERTY() FLDWanderingTraderSaveData WanderingTrader; // v14，见上（全图一名）
	UPROPERTY() TArray<FLDWaterPurifierSaveData> WaterPurifiers; // v15，见上
	UPROPERTY() FLDRadiationSaveData RadiationData; // v16，见上（全局辐射值）
	UPROPERTY() TArray<FLDMotorcycleSaveData> Motorcycles; // v16，见上（按 MotorcycleId 对号）
	// 电力（v17 新增）：Generators 按 GeneratorId 对号恢复燃料/
	// 运转（预置 Gen_Camp_01、自建件按落点派生），ElectricFences
	// 按 FenceId 对号恢复耐久（通电状态不存，读档重新注册由发电
	// 机分配）；旧档（v16 及以前）无此两字段反序列化为空数组，
	// 恢复侧按读入版本 <17 整段跳过、不重置已运转发电机/围栏。
	UPROPERTY() TArray<FLDGeneratorState> Generators; // v17，见上
	UPROPERTY() TArray<FLDElectricFenceState> ElectricFences; // v17，见上
	// 自动弩塔（v18 新增）：按 TurretId 对号恢复耐久+弹仓（通电
	// 状态不存，读档重新注册由发电机分配）；旧档 <18 无此字段
	// 反序列化为空数组，恢复侧整段跳过不重置活塔。
	UPROPERTY() TArray<FLDAutoTurretState> AutoTurrets; // v18，见上
	// 搜刮点（v20 新增）：ScavengePoints 每点一条
	// FLDScavengePointSaveData，按 PointId 对号恢复剩余物资/
	// 冷却剩余秒数（关卡预置 Scavenge_<区>_NN、留空按落点
	// 派生）；旧档（v19 及以前）无此字段反序列化为空数组，
	// 且读档按读入版本 <20 整段跳过、搜刮点保持关卡初始满
	// 物资。离线冷却不结算、黎明守卫按恢复后昼夜落点认领，
	// 口径见 World/LDScavengePoint.h 存档结构注释。
	UPROPERTY() TArray<FLDScavengePointSaveData> ScavengePoints; // v20，见上
	// 探照灯（v21 新增）：按 SearchlightId 对号恢复耐久（通电/
	// 亮灯/手动覆盖状态不存，读档重新注册由发电机分配+昼夜
	// 决定，同围栏口径）；旧档 <21 无此字段反序列化为空数组，
	// 恢复侧整段跳过不重置活灯。
	UPROPERTY() TArray<FLDSearchlightState> Searchlights; // v21，见上
	// 畜牧围栏（v24 新增）：按 PenId 对号恢复物种/数量/饱腹
	// 剩余/产出进度/已存产出（关卡预置 Pen_Camp_01/02）；
	// 旧档 <24 无此字段反序列化为空数组，恢复侧整段跳过
	// 不重置活围栏（预置鸡/羊保持关卡初始）。
	UPROPERTY() TArray<FLDLivestockPenSaveData> LivestockPens; // v24，见上
	// 携带动物（v25 新增）：主角手里抱着的一只（抓捕组件一次
	// 只带一只，故单物种枚举、无数量；None=空手）。旧档 <25
	// 无此字段反序列化为 None，恢复侧整段跳过不重置当前携带
	//（同围栏口径，防旧档默认 None 清掉手里动物）；读档只
	// 恢复携带状态、不刷野生实体（携带就是携带）。
	UPROPERTY() ELDLivestockSpecies CarriedAnimalSpecies = ELDLivestockSpecies::None; // v25，见上
	// 死亡遗物包+捕兽陷阱（v26 新增，同一次升版）：DeathCache
	// 单字段存同时只保留 1 个的遗物包（位置/内容/剩余秒数，
	// 离线不扣寿命）；SnareTraps 每座一条按 TrapId 对号恢复
	// 状态/耐久/诱饵/待收获产出（离线不结算捕获）。旧档 <26
	// 无此两字段反序列化为默认（bHasCache=false/空数组），
	// 恢复侧整段跳过不重置活包/活陷阱（同围栏口径）。自建
	// 捕兽陷阱耐久双写镜像同尖刺（写档时 SnareTraps 耐久
	// 镜像回 BuildingData 记录，见 ULDSaveSubsystem
	// SyncSnareTrapDurabilityToBuildingData）。
	UPROPERTY() FLDDeathCacheSaveData DeathCache; // v26，见上
	UPROPERTY() TArray<FLDSnareTrapSaveData> SnareTraps; // v26，见上
	// 瞭望塔（v28 新增，与游商声望同一次升版）：每座一条按
	// WatchtowerId 对号恢复警戒开关/驻守 NPC（自建塔派生
	// Watchtower_Built_<X>_<Y>、包装件与塔本体同公式）；耐久
	// 走建造记录 Health 镜像不双存，警报/威胁数不存（读档
	// 首拍 1Hz 扫描重判）。旧档 <28 无此字段反序列化为空
	// 数组，恢复侧整段跳过不重置活塔（同探照灯口径）。
	UPROPERTY() TArray<FLDWatchtowerSaveData> Watchtowers; // v28，见上
	// 搜刮刷新点+伙伴犬装备（v29 新增，同一次升版）：
	// LootRefreshPoints 每点一条按 LootPointId 对号恢复剩余
	// 物资/搜空冷却 ReadyDay（满包留剩余原样落盘，读档不
	// 重掷防刷稀有）；CompanionDogGear 单结构体存犬三槽装备
	// Id+耐久与鞍袋储物格（与 CompanionDog 并列）。旧档 <29
	// 无此两字段反序列化为默认（空数组/空槽），恢复侧整段
	// 跳过：搜刮点保持关卡初始满物资、犬装备保持空槽，
	// 不重置活点/活装备。
	UPROPERTY() TArray<FLDLootRefreshSaveData> LootRefreshPoints; // v29，见上
	UPROPERTY() FLDDogGearSaveData CompanionDogGear; // v29，见上（全图一只犬）
	// 营地居民（v32 新增）：无线电求救救回的居民每名一条
	// FLDCampResidentSaveData（NpcId/位置/Yaw/救回天数），
	// 收集/重建走 ULDCampPopulationComponent::ExportResidents/
	// RestoreResidents。居民是运行时生成 Actor、关卡无预置件，
	// 不存读档即消失且人口回落（此前已知缺口）；核心五人等
	// 关卡预置 NPC 不入此数组（靠关卡重摆+死标记抑制）。
	// 旧档 <32 无此字段反序列化为空数组，恢复侧整段跳过、
	// 不移除/不重置当前会话居民（同围栏口径）；之后写档开始
	// 捕获居民，读档按数组重建并与人口计数对齐。口径见
	// Docs/CampResidents.md。
	UPROPERTY() TArray<FLDCampResidentSaveData> CampResidents; // v32，见上
	// 发酵桶（v33 新增，与地图迷雾同一次升版）：每桶一条按
	// BarrelId 对号恢复待发酵批次/成酿仓/当前批进度（自建桶
	// 派生 FermentBarrel_Built_<X>_<Y>）；桶位置/耐久走建造记录
	// 不双存，离线发酵不结算、读档从原进度继续。旧档 <33 无此
	// 字段反序列化为空数组，恢复侧整段跳过不重置活桶（同净水器
	// 口径）。口径见 Docs/Fermentation.md §6。
	UPROPERTY() TArray<FLDFermentBarrelSaveData> FermentBarrels; // v33，见上
	// 温室大棚（v34 新增）：每座一条按 GreenhouseId 对号恢复
	// 通风口开关（自建座派生 Greenhouse_Built_<X>_<Y>）；温室
	// 位置/耐久走建造记录不双存，覆盖地块/庇护登记读档后由
	// 温室复查推导不存。同版 FLDCropPlotSaveData 新增
	// FrostSeconds 冻害累计（旧档反序列化为 0）。旧档 <34 无
	// 此字段反序列化为空数组，恢复侧整段跳过不重置活温室
	// 通风口（同发酵桶口径）。口径见 Docs/Greenhouse.md。
	UPROPERTY() TArray<FLDGreenhouseSaveData> Greenhouses; // v34，见上
	// 地窖保鲜储藏（v35 新增）：每座一条按 CellarId 对号恢复
	// 窖内格子+平行新鲜度（自建座派生 RootCellar_Built_<X>_<Y>）；
	// 位置/耐久走建造记录不双存（Health 仅预置座兜底）。空窖
	// 同样入档，防预置窖初始内容读档刷回。旧档 <35 无此字段
	// 反序列化为空数组，恢复侧整段跳过不重置活地窖（同温室
	// 口径）。口径见 Docs/RootCellar.md §5。
	UPROPERTY() TArray<FLDRootCellarSaveData> RootCellars; // v35，见上
	// 气象站（v36 新增）：每座一条按 StationId 对号恢复开关
	// bEnabled（自建座派生 WeatherStation_Built_<X>_<Y>）；
	// 位置/耐久走建造记录不双存（Health 仅预置座兜底恢复
	// 破损）。营地至多一座，正常仅一条。旧档 <36 无此字段
	// 反序列化为空数组，恢复侧整段跳过不拿默认开机覆盖活
	// 站开关（同地窖口径），恢复后重新注入预报档位。
	// 口径见 Docs/WeatherStation.md §5。
	UPROPERTY() TArray<FLDWeatherStationSaveData> WeatherStations; // v36，见上
	// 太阳能板（v37 新增）：每块一条按 SolarId 对号恢复耐久
	// （自建块派生 SolarPanel_Built_<X>_<Y>）；位置/耐久走建
	// 造记录不双存（Health 仅预置块兜底恢复破损），出力/并
	// 网连接不存档、读档后按当刻昼夜天气现算重新并网。旧档
	// <37 无此字段反序列化为空数组，恢复侧整段跳过不拿默认
	// 值覆盖活板（同气象站口径）。口径见 Docs/PowerSystem.md
	// 太阳能板一节。
	UPROPERTY() TArray<FLDSolarPanelSaveData> SolarPanels; // v37，见上
	// 蓄电池组（v38 新增）：每座一条按 BatteryId 对号恢复
	// 电量 StoredWh（自建座派生 BatteryBank_Built_<X>_<Y>）；
	// 位置/朝向/耐久走建造记录不双存（Location/Yaw/Health
	// 随导出写当刻值、仅预置座恢复兜底与落点校验），充放
	// 功率/并网连接不存档、读档后由发电机结算按当刻盈余/
	// 缺口现算，离线不结算。营地至多 2 座，正常至多两条。
	// 旧档 <38 无此字段反序列化为空数组，恢复侧整段跳过不
	// 拿默认值覆盖活电量（同太阳能板口径）。口径见
	// Docs/BatteryBank.md。
	UPROPERTY() TArray<FLDBatteryBankSaveData> BatteryBanks; // v38，见上
	// 晾晒架（v38 并入，不升版）：每座一条按 RackId 对号恢复
	// 架位（原料+已晾进度）与成品仓肉干/鱼干（自建座派生
	// DryingRack_Built_<X>_<Y>）；位置/朝向走建造记录不双存
	// （Location/Rotation/Health 随导出写当刻值、仅预置座
	// 恢复耐久兜底），离线晾晒不结算、读档从原进度继续。
	// 空架同样入档，防预置架初始内容读档刷回。旧档 <38 无此
	// 字段反序列化为空数组，恢复侧整段跳过不拿默认值清当前
	// 会话架内状态（同蓄电池组口径）；v38 早期档（本字段落
	// 盘前写出）同样为空数组，恢复侧因数组空整段跳过、架保
	// 持初始空架。口径见 Docs/DryingRack.md §5。
	UPROPERTY() TArray<FLDDryingRackSaveData> DryingRacks; // v38 并入，见上
	// 堆肥箱（v39 新增）：每座一条按 BinId 对号恢复料仓点
	// 数/成肥仓/当前轮进度（自建座派生
	// CompostBin_Built_<X>_<Y>）；位置/朝向走建造记录不双
	// 存（Location/Rotation/Health 随导出写当刻值、仅预置
	// 座恢复耐久兜底），离线堆肥不结算、读档从原进度继
	// 续。空箱同样入档，防预置箱初始内容读档刷回。旧档
	// <39 无此字段反序列化为空数组，恢复侧整段跳过不拿默
	// 认值清当前会话箱内状态（同晾晒架口径）。口径见
	// Docs/CompostBin.md §5。
	UPROPERTY() TArray<FLDCompostBinSaveData> CompostBins; // v39，见上
	// 灌溉塔（v39 新增）：每座一条按 IrrigationId 对号恢
	// 复开关/水箱余水/余水来源（自建座派生
	// Irrigation_Built_<X>_<Y>）；位置/耐久走建造记录不双
	// 存（Location/Health 随导出写当刻值、仅预置座恢复兜
	// 底），覆盖地块/通电/滴灌会话不存档、读档后复查现
	// 算，离线不灌溉。旧档 <39 无此字段反序列化为空数组，
	// 恢复侧整段跳过不拿默认开启/空水箱覆盖活塔（同堆肥
	// 箱口径）。口径见 Docs/Irrigation.md。
	UPROPERTY() TArray<FLDIrrigationSaveData> Irrigations; // v39，见上
	// 蜂箱（v39 新增）：每座一条按 HiveId 对号恢复蜂群/
	// 安家剩余/产蜜进度/蜂蜜蜂蜡存货/受惊剩余（自建座派
	// 生 Beehive_Built_<X>_<Y>）；位置/朝向走建造记录不双
	// 存（Location/Rotation/Health 随导出写当刻值、仅预置
	// 座恢复耐久兜底），离线不结算、读档从原进度继续。空
	// 箱同样入档，防预置箱初始蜂群读档刷回。旧档 <39 无
	// 此字段反序列化为空数组，恢复侧整段跳过不拿默认值清
	// 当前会话蜂群/存货（同灌溉塔口径）。口径见
	// Docs/Beehive.md §5。
	UPROPERTY() TArray<FLDBeehiveSaveData> Beehives; // v39，见上
	// 烛台（v40 新增）：每台一条按 StandId 对号恢复燃料/
	// 当前块余量/点燃态（自建台派生
	// CandleStand_Built_<X>_<Y>）；位置/朝向走建造记录不
	// 双存（Location/Rotation/Health 随导出写当刻值、仅预
	// 置台恢复耐久兜底），离线不结算、读档续烧。空台同样
	// 入档，防预置台初始蜂蜡/点燃态读档刷回。旧档 <40 无
	// 此字段反序列化为空数组，恢复侧整段跳过不拿默认值清
	// 当前会话台内状态（同蜂箱口径）。口径见
	// Docs/CandleStand.md §5.3。
	UPROPERTY() TArray<FLDCandleStandSave> CandleStands; // v40，见上
	// 鞣皮架（v40 新增）：每架一条按 RackId 对号恢复架位
	// 剩余秒数/成品仓皮革（自建架派生
	// TanningRack_Built_<X>_<Y>）；位置/朝向走建造记录不双
	// 存（Location/Rotation/Health 随导出写当刻值、仅预置
	// 架恢复耐久兜底），离线不结算、读档从剩余秒数继续。
	// 空架同样入档，防预置架初始内容读档刷回。旧档 <40 无
	// 此字段反序列化为空数组，恢复侧整段跳过不拿默认值清
	// 当前会话架内状态（同烛台口径）。口径见
	// Docs/TanningRack.md §5.5。
	UPROPERTY() TArray<FLDTanningRackSave> TanningRacks; // v40，见上
	// 风力发电机（v41 新增）：每台一条按 TurbineId 对号恢
	// 复开关/耐久（自建机派生 WindTurbine_Built_<X>_<Y>）；
	// 位置/朝向走建造记录不双存（Location/Rotation/Health
	// 随导出写当刻值、仅预置机恢复耐久兜底），出力/并网/
	// 转子角度不存档、读档按当刻天气现算重新并网。关停的
	// 机同样入档防读档假装在转。旧档 <41 无此字段反序列化
	// 为空数组，恢复侧整段跳过不拿默认值清当前会话开关
	// （同鞣皮架口径）。口径见 Docs/WindTurbine.md §5.4。
	UPROPERTY() TArray<FLDWindTurbineSave> WindTurbines; // v41，见上
	// 土窑（v41 新增）：每座一条按 KilnId 对号恢复批状态/
	// 闷烧剩余秒数/成品仓木炭（自建窑派生
	// Kiln_Built_<X>_<Y>）；位置/朝向走建造记录不双存
	// （Location/Rotation/Health 随导出写当刻值、仅预置窑
	// 恢复耐久兜底），离线不结算、读档从剩余秒数继续。空
	// 窑同样入档，防预置窑初始内容读档刷回。旧档 <41 无此
	// 字段反序列化为空数组，恢复侧整段跳过不拿默认值清当
	// 前会话窑内状态（同风机口径）。口径见 Docs/Kiln.md。
	UPROPERTY() TArray<FLDKilnSave> Kilns; // v41，见上
	// 熏肉架（v41 新增）：每架一条按 SmokehouseId 对号恢
	// 复挂位/熏料/成品仓熏肉（自建架派生
	// Smokehouse_Built_<X>_<Y>）；位置/朝向走建造记录不双
	// 存（Location/Rotation/Health 随导出写当刻值、仅预置
	// 架恢复耐久兜底），离线不结算、读档从原进度继续。空
	// 架同样入档，防预置架初始内容读档刷回。旧档 <41 无此
	// 字段反序列化为空数组，恢复侧整段跳过不拿默认值清当
	// 前会话架内状态（同土窑口径）。口径见
	// Docs/Smokehouse.md §5.5。
	UPROPERTY() TArray<FLDSmokehouseSave> Smokehouses; // v41，见上
	// 织布机（v42 新增）：每台一条按 LoomId 对号恢复织
	// 位/剩余秒数/成品仓布料（自建机派生
	// Loom_Built_<X>_<Y>）；位置/朝向走建造记录不双存
	// （Location/Rotation/Health 随导出写当刻值、仅预置
	// 机恢复耐久兜底），离线不结算、读档从原进度继续。
	// 空机同样入档，防预置机初始内容读档刷回。旧档 <42
	// 无此字段反序列化为空数组，恢复侧整段跳过不拿默认
	// 值清当前会话机内状态（同熏肉架口径）。净水器滤芯
	// 种类 FilterKind 搭 FLDWaterPurifierSaveData 新增字
	// 段（默认 0=纤维、旧档兼容，不单独升版）。口径见
	// Docs/Loom.md、Docs/CharcoalFilter.md。
	UPROPERTY() TArray<FLDLoomSaveData> Looms; // v42，见上
	// 捕鱼笼（v43 新增）：每笼一条按 TrapId 对号恢复饵
	// 料种类/剩余时长/本轮进度/笼仓鱼数/下笼态（自建笼
	// 派生 FishTrap_Built_<X>_<Y>）；位置/朝向走建造记
	// 录不双存（Location/Rotation/Health 随导出写当刻
	// 值、仅预置笼恢复耐久兜底），离线不结算、读档从
	// 剩余值继续。空笼同样入档，防预置笼初始内容读档
	// 刷回。酸雨开关/季节倍率是环境注入态不入档，读档
	// 后 GameMode 低频节拍按当刻环境重新注入。旧档 <43
	// 无此字段反序列化为空数组，恢复侧整段跳过不拿默
	// 认值清当前会话笼内状态（同织布机口径）。口径见
	// Docs/FishTrap.md §5.3。
	UPROPERTY() TArray<FLDFishTrapSaveData> FishTraps; // v43，见上
	// 制盐盘（v43 新增）：每盘一条按 SaltPanId 对号恢
	// 复水源/晒制进度/成品仓盐（自建盘派生
	// SaltPan_Built_<X>_<Y>）；位置/朝向走建造记录不双
	// 存（Location/Rotation/Health 随导出写当刻值、仅
	// 预置盘恢复耐久兜底），离线不结算、读档从原进度
	// 继续。空盘同样入档，防预置盘初始内容读档刷回。
	// 雨天开关/昼夜倍率是环境注入态不入档，读档后重新
	// 注入。旧档 <43 整段跳过（同捕鱼笼口径）。口径见
	// Docs/SaltPan.md。
	UPROPERTY() TArray<FLDSaltPanSaveData> SaltPans; // v43，见上
	// 储水罐（v43 新增）：每罐一条按 TankId 对号恢复存
	// 水小数份/漏水进度（自建罐派生
	// WaterTank_Built_<X>_<Y>）；位置/朝向走建造记录不
	// 双存（Location/Rotation/Health 随导出写当刻值、
	// 仅预置罐恢复耐久兜底），离线漏水不结算、读档从
	// 存档值继续。空罐同样入档，防预置罐初始存水读档
	// 刷回。旧档 <43 整段跳过（同捕鱼笼口径）。口径见
	// Docs/WaterTank.md §5.3。
	UPROPERTY() TArray<FLDWaterTankSaveData> WaterTanks; // v43，见上
	// 奶酪压制架（v44 新增）：每架一条按 CheesePressId
	// 对号恢复压位占用/进度/成品仓奶酪（自建架派生
	// CheesePress_Built_<X>_<Y>）；位置/朝向走建造记录
	// 不双存（Location/Rotation/Health 随导出写当刻值、
	// 仅预置架恢复耐久兜底），离线压制不结算、读档从原
	// 进度继续。空架同样入档，防预置架初始内容读档刷
	// 回。酸雨注入态不入档，读档后 GameMode 低频节拍重
	// 新注入（本类另自查主角酸雨组件）。旧档 <44 整段跳
	// 过（同捕鱼笼口径）。口径见 Docs/CheesePress.md。
	UPROPERTY() TArray<FLDCheesePressSaveData> CheesePresses; // v44，见上
	// 玻璃工坊（v44 新增）：每座一条按 GlassworksId 对号
	// 恢复批状态/剩余秒数/成品仓玻璃罐（自建座派生
	// Glassworks_Built_<X>_<Y>）；位置/朝向走建造记录不
	// 双存（Health 仅预置座兜底），离线烧制不结算。空炉
	// 同样入档。天气自查不入档。旧档 <44 整段跳过。口径
	// 见 Docs/Glassworks.md。
	UPROPERTY() TArray<FLDGlassworksSaveData> Glassworks; // v44，见上
	// 稻草人诱饵（v44 新增）：每座一条按 ScarecrowId 对号
	// 恢复引怪开关（自建座派生 Scarecrow_Built_<X>_<Y>）；
	// 耐久不进本结构、走建造记录镜像（自结算撕扯掉耐久
	// 经破损翻转/收集时回写+建造导出有效耐久对齐）。空
	// 开关（停用）同样入档防读档刷回启用。旧档 <44 整段
	// 跳过。口径见 Docs/Scarecrow.md §5。
	UPROPERTY() TArray<FLDScarecrowSaveData> Scarecrows; // v44，见上
	// 石磨磨坊（v45 新增）：每座一条按 MillId 对号恢复料
	// 斗排队小麦/本批进度/面粉仓面粉（自建座派生
	// Mill_Built_<X>_<Y>）；位置/朝向走建造记录不双存
	// （Location/Rotation/Health 随导出写当刻值、仅预置
	// 座恢复耐久兜底），离线研磨不结算、读档从原进度继
	// 续。空磨同样入档，防预置磨初始内容读档刷回。酸雨
	// 注入态不入档，读档后 GameMode 低频节拍重新注入
	// （本类另自查主角酸雨组件）。旧档 <45 整段跳过（同
	// 奶酪压制架口径）。口径见 Docs/Mill.md。
	UPROPERTY() TArray<FLDMillSaveData> Mills; // v45，见上
	// 榨油坊（v45 新增）：每座一条按 OilPressId 对号恢复
	// 批状态/剩余秒数/成品仓食用油（自建座派生
	// OilPress_Built_<X>_<Y>）；位置/朝向走建造记录不双
	// 存（Health 仅预置座兜底），离线压榨不结算。空槽同
	// 样入档。酸雨自查不入档。旧档 <45 整段跳过。口径见
	// Docs/OilPress.md。
	UPROPERTY() TArray<FLDOilPressSaveData> OilPresses; // v45，见上
	// 陶器坊（字段本批新增、版本号待集成线统一升，预计
	// v46，本批不擅自升版）：每座一条按 PotteryId 对号恢
	// 复批状态/剩余秒数/成品仓陶罐（自建座派生
	// Pottery_Built_<X>_<Y>）；位置/朝向走建造记录不双
	// 存（Health 仅预置座兜底），离线烧制不结算。空窑同
	// 样入档。天气自查不入档。恢复守卫
	// LoadedSaveVersion >= 46 且数组非空，旧档整段跳过
	// （升版前守卫不触发、收集照常写字段）。口径见
	// Docs/Pottery.md。
	UPROPERTY() TArray<FLDPotterySaveData> Potteries; // v46，见上
	// 陶罐容器（v47 新增）：每罐一条按 ClayPotId 对号恢复
	// 腌制/待取/存水三态（自建罐派生 ClayPot_Built_<X>_<Y>）；
	// 位置/朝向走建造记录、Health 仅预置罐兜底，离线腌制
	// 不结算。空罐同样入档。旧档 <47 整段跳过。口径见
	// Docs/Pottery.md 陶罐容器节。
	UPROPERTY() TArray<FLDClayPotSaveData> ClayPots; // v47，见上
	// 蚕架（v48 新增）：每架一条按 RackId 对号恢复各层占用/
	// 剩余秒数/蚕丝仓量（自建架派生 SilkwormRack_Built_<X>_<Y>）；
	// 位置/朝向走建造记录、Health 仅预置架兜底，离线结茧
	// 不结算。空架同样入档。旧档 <48 整段跳过。口径见
	// Docs/SilkwormRack.md。
	UPROPERTY() TArray<FLDSilkwormRackSaveData> SilkwormRacks; // v48，见上
	// 染坊（v49 新增）：每座一条按 DyeVatId 对号恢复在染本批/
	// 剩余秒数/排队批次/成品仓两样（自建座派生
	// DyeVat_Built_<X>_<Y>）；位置/朝向走建造记录、Health 仅
	// 预置座兜底，离线染色不结算。空缸同样入档。旧档 <49
	// 整段跳过。口径见 Docs/DyeVat.md。
	UPROPERTY() TArray<FLDDyeVatSaveData> DyeVats; // v49，见上
	// 信号塔（v50 新增）：至多一座按 TowerId 对号恢复开关
	// （自建座派生 RadioTower_Built_<X>_<Y>，关卡不预置）；
	// 位置/耐久走建造记录、Health 仅手工座兜底，通电态不
	// 入档读档现算。旧档 <50 整段跳过。口径见
	// Docs/RadioTower.md。
	UPROPERTY() TArray<FLDRadioTowerSaveData> RadioTowers; // v50，见上
	// 蒸馏器（v51 新增）：每座一条按 StillId 对号恢复在蒸
	// 本批/剩余秒数/排队批次/成品仓烈酒（自建座派生
	// Still_Built_<X>_<Y>）；位置/朝向走建造记录、Health
	// 仅预置座兜底，离线蒸馏不结算。空器同样入档。旧档
	// <51 整段跳过。口径见 Docs/Still.md。
	UPROPERTY() TArray<FLDStillSaveData> Stills; // v51，见上
};

USTRUCT(BlueprintType)
struct LASTDAWN_API FLDQuestSaveData
{
	GENERATED_BODY()
	UPROPERTY() TArray<FLDQuestState> Quests;
	UPROPERTY() FLDDawnDayState DawnDay;
	UPROPERTY() int32 TotalDawnDaysSettled = 0;
	// 每日委托刷新锚点（v23 新增）：最近一次刷新 3 条每日委托的
	// DayCount，0=从未刷新。委托定义本身不落盘——按锚点天数种子
	// 确定性重生成（ULDQuestComponent::BuildDailyCommissionDefs），
	// 进度/完成状态走 Quests 里 DailyCommission_1~3 三个固定槽位。
	// 旧档 <23 无此字段反序列化为 0，恢复侧按读入版本守卫保留
	// 当前会话锚点不覆盖（见 ULDSaveSubsystem::ApplyLoadedState），
	// 防默认 0 清掉锚点后同日重复刷新刷奖励。
	UPROPERTY() int32 DailyCommissionDay = 0;
};

// ---- 护甲装备（v6 新增，旧档无此字段反序列化保留默认空槽，兼容旧档）----
// 下标 = ELDArmorSlot（0 头 / 1 身 / 2 腿，见 LDEquipmentComponent.h），
// 恒 3 项；只存 ItemId + 当前耐久，防御/耐久上限读档时按护甲定义表
// 重算（数值调整后旧档自动跟新口径，耐久钳到新上限）。
USTRUCT(BlueprintType)
struct LASTDAWN_API FLDArmorSlotSaveData
{
	GENERATED_BODY()
	UPROPERTY() FName ItemId = NAME_None;
	UPROPERTY() float Durability = 0.f;
};

USTRUCT(BlueprintType)
struct LASTDAWN_API FLDEquipmentSaveData
{
	GENERATED_BODY()
	UPROPERTY() TArray<FLDArmorSlotSaveData> Slots;
};

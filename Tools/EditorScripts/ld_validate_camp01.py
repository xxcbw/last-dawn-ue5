# -*- coding: utf-8 -*-
"""
《最后曙光 LAST DAWN》LD_Camp01 关卡校验脚本
============================================

用途：生成脚本跑完后运行本脚本，检查关键 Actor 是否齐全并打印报告
（Output Log 里搜 [LD-Validate]）。只读不改关卡，可反复跑。

检查项：
  - 核心玩法：PlayerStart（存在、LD_PlayerStart tag、坐标与生成脚本
    常量一致=死亡重生点口径）/ ALDInfectedCharacter 刷怪点 /
    ALDGatherable（按资源分项）/ ALDDayNightCycle 及其 Sun、Sky 引用 /
    GameMode 覆盖
  - 光照氛围：DirectionalLight / SkyLight / SkyAtmosphere / 尘霾雾 /
    后处理体积 / 篝火与电火花点光源 / 投阴影动态光数量（手机预算）；
    后期/尘霾另查数值口径（Unbound 全局、饱和约 0.7、暗角/Bloom
    克制、颗粒关、雾密度低且雾色灰黄）：缺失 FAIL（营地生成脚本
    本应摆好，缺了默认档末世调色不成立），数值漂移只 WARN——手调
    数值是合法美术判断、旧关卡营地现值（暗角 0.38/颗粒 0.16）与
    create_main_level.py 新表不完全一致，不因调色偏好判关卡不合格；
    属性读不到同样 WARN 不误报。口径见 EXPECTED["atmosphere"]。
  - 场景件：地面 / 营地建筑 / 废墟 / 倒塌高架 / 废车 / 广告牌 / 电台塔
  - 散布：ISMC 实例数（枯树/岩石/枯草/裂地/积水/瓦砾）
  - 剧情碎片埋点：电台/信件/涂鸦/广告牌（Tag 认领，与 Story.md 对应）
  - 剧情/据点摆放：CH6 终局触发器 ALDFinaleTrigger×1 / 章节触发器
    ALDChapterTrigger×5 且 TargetChapter 恰为 {2,3,4,5,6} 各一 /
    CH4 抗体触发器 ALDAntibodyTrigger×1 / 八区到达触发器
    ALDReachTrigger×8 且 LocationTag 恰为八大区域 Id 各一
    （任务 Reach 目标调用方，bRepeatable 须为 false）/ 七区据点
    ALDZoneStronghold×7 且 ZoneId 齐全唯一（Story.md §2 七区口径）、
    波次/预置配置（b_auto_seal_on_begin_play /
    expected_infected_count）与 create_main_level.py 摆放表一致、
    预置区盒内预置怪达目标数（医院 3 只/沉陷街区 2 只，空盒 FAIL）、
    刷怪导演 ALDSpawnDirector 恰好 1 个真类（缺失/只有占位标记/
    重复均 FAIL：波次五区无人注册永不封口）/
    核心五 NPC 真类 ALDCampNpcCharacter×5 且 npc_id 齐全唯一
    （NPC_SHEN/TANG/CHUI/LIN/MAN，只剩占位标记算真类未就位 FAIL）/
    营地菜园种植地块 ALDCropPlot×6 且 PlotId 恰为 Plot_Camp_01..06
    各一（PlotId 是存档对号标记，重复/空值/只剩占位标记 FAIL；
    手工额外地块 PlotId 非空唯一合法）/
    河湾钓点 ALDFishingSpot×2 且 SpotId 恰为 Fishing_River_01/02
    各一（SpotId 是认领标记，重复/空值/只剩占位标记 FAIL；
    手工额外钓点 SpotId 非空唯一合法）/
    可攀爬物 ALDClimbable×3 且 ClimbId 恰为
    Climb_Camp_Tower/Climb_Ruin02_NorthWall/Climb_Overpass_Deck
    各一、形态 kind 与高度 height_cm 与摆放表一致（ClimbId
    是认领标记不进存档，重复/空值/只剩占位标记 FAIL；高度
    漂移=翻越落点错位 FAIL；手工额外攀爬物 ClimbId 非空
    唯一合法）/
    滑索 ALDZipline×3 且 ZiplineId 恰为
    Zip_Camp_Tower/Zip_Ruin02_South/Zip_Overpass_West
    各一、end_anchor_offset 水平距/落差与摆放表一致
    （ZiplineId 是认领标记不进存档，重复/空值/只剩占位
    标记 FAIL；偏移漂移=终点锚点错位 FAIL；手工额外滑索
    ZiplineId 非空唯一合法）/
    河湾涉水水域 ALDWaterVolume×2 且 WaterId 恰为
    Water_River_Shallow/Deep 各一、盒半尺寸与水面呈现分档
    （surface_depth_class 浅/深）与摆放表一致、水面未被关
    （WaterId 是认领标记，重复/空值/只剩占位标记/盒漂移/
    分档错位 FAIL；手工额外水域 WaterId 非空唯一合法）/
    营地雨水收集器 ALDRainCollector×2 且 CollectorId 恰为
    Rain_Camp_01/02 各一（CollectorId 是存档对号标记，重复/
    站位空值/只剩占位标记 FAIL；手工额外收集器 CollectorId
    非空唯一合法，空值运行时按落点派生只 WARN）/
    营地净水器 ALDWaterPurifier×1 且 PurifierId 恰为
    Purifier_Camp_01（PurifierId 是存档 v15 对号标记，重复/
    站位空值/只剩占位标记 FAIL；手工额外净水器 PurifierId
    非空唯一合法，空值运行时按落点派生只 WARN）/
    营地地窖 ALDRootCellar×1 且 CellarId 恰为
    RootCellar_Camp_01（CellarId 是存档 v35 对号标记，重复/
    站位空值/只剩占位标记 FAIL；手工额外地窖 CellarId 非空
    唯一合法，空值运行时按落点派生只 WARN）/
    营地发酵桶 ALDFermentBarrel×1 且 BarrelId 恰为
    FermentBarrel_Camp_01（BarrelId 是存档 v33 对号标记，
    重复/站位空值/只剩占位标记 FAIL；手工额外发酵桶
    BarrelId 非空唯一合法，空值运行时按落点派生只 WARN）/
    营地太阳能板 ALDSolarPanel×1 且 SolarId 恰为
    SolarPanel_Camp_01（SolarId 是存档 v37 对号标记，重复/
    站位空值/只剩占位标记 FAIL；手工额外太阳能板 SolarId
    非空唯一合法，空值运行时按落点派生只 WARN）/
    营地蓄电池组 ALDBatteryBank×1 且 BatteryId 恰为
    BatteryBank_Camp_01（BatteryId 对号标记口径同太阳能板：
    重复/站位空值/只剩占位标记 FAIL；手工额外蓄电池组
    BatteryId 非空唯一合法，空值只 WARN）/
    营地蜂箱 ALDBeehive×1 且 HiveId 恰为 Beehive_Camp_01
    且 b_initial_colony=True（HiveId 是存档 v39 对号标记，
    重复/站位空值/只剩占位标记 FAIL；开局秋季野蜂不安家，
    预置箱未安家 FAIL；手工额外蜂箱 HiveId 非空唯一合法，
    空值只 WARN）/
    营地烛台 ALDCandleStand×2 且 StandId 恰为
    CandleStand_Camp_01/02 各一（StandId 是存档 v40 对号
    标记，重复/站位空值/只剩占位标记 FAIL；另核开局预置
    initial_fuel_blocks=2 且 b_initial_lit=False——预置点
    燃会开局引怪，漂移 FAIL、读不到 WARN；手工额外烛台
    StandId 非空唯一合法，空值只 WARN）/
    营地鞣皮架 ALDTanningRack×1 且 RackId 恰为
    TanningRack_Camp_01（RackId 是存档 v40 对号标记，
    重复/站位空值/只剩占位标记 FAIL；手工额外鞣皮架
    RackId 非空唯一合法，空值只 WARN）/
    营地防御陷阱尖刺 ALDSpikeTrap×4 且 TrapId 恰为
    Spike_Camp_01..04 各一、绊索 ALDTripwireAlarm×2 且
    AlarmId 恰为 Tripwire_Camp_01/02 各一（TrapId/AlarmId 是
    存档 v11 对号标记，重复/站位空值/只剩占位标记 FAIL；
    手工额外陷阱 Id 非空唯一合法，空值运行时按落点派生只
    WARN；绊索 b_one_shot 与摆放表不一致 FAIL、LocationLabel
    为空 WARN）/
    营地储物箱 ALDStorageChest×1 且 ChestId 恰为
    Chest_Camp_01（ChestId 是存档 v12 对号标记，重复/站位
    空值/只剩占位标记 FAIL；手工额外储物箱 ChestId 非空唯一
    合法，空值运行时按落点派生只 WARN）/
    游商 ALDWanderingTrader×1 且 TraderId 恰为
    Trader_Camp_01（TraderId 是认领标记非存档对号，重复/站位
    空值/只剩占位标记 FAIL——标记不能交易；手工额外游商
    TraderId 非空唯一合法，空值只 WARN）/
    伙伴犬 ALDCompanionDog 恰好×1（label/tag 均为
    LD_CompanionDog，存档 v13 单结构体只认一只：缺失/重复/
    只剩占位标记均 FAIL——标记不能喂食收服）/
    空投事件 ALDAirdropEvent 恰好×1（label/tag 均为
    LD_AirdropEvent，单 Actor 调度+箱体、同屏最多一轮：
    缺失/重复/只剩占位标记均 FAIL——标记不会排期投放；
    不进存档，CampCenter/CampSafeRadius 与刷怪导演不一致
    只 WARN）/
    无线电求救事件 ALDDistressSignal 恰好×1（label/tag 均为
    LD_DistressSignal，单 Actor 调度+幸存者、同一时间至多
    一个事件：缺失/重复/只剩占位标记均 FAIL——标记不会
    排期触发；不进存档，CampCenter 与刷怪导演不一致只
    WARN）/
    营地快速旅行路牌 ALDFastTravelSign×1 且 SignId 恰为
    FT_CAMP、ZoneId 恰为 ZONE_CAMP（SignId 是存档对号标记，
    已解锁集合按此落盘：缺失/重复/站位真类为空/只剩占位
    标记均 FAIL——标记不能解锁、玩家无法直传回营；七区牌
    只摆 L_Main、本关卡不查，手工额外路牌 SignId 非空唯一
    合法只报数量，空值不注册只 WARN）/
    营地摩托车 ALDMotorcycle×1 且 MotorcycleId 恰为
    Motorcycle_Camp_01（MotorcycleId 是存档 v16 对号标记，
    重复/站位空值/只剩占位标记 FAIL；手工额外摩托
    MotorcycleId 非空唯一合法，空值运行时按落点派生只 WARN）/
    工厂辐射区 ALDRadiationZone×1（label
    LD_RadiationZone_Factory_01，强度恰为 2、半径 2000 球形，
    只剩占位标记/强度漂移 FAIL；手工额外辐射区合法只报数量，
    强度超出 1~3 FAIL）/
    营地篝火点（真类或占位标记）。摆放由 create_main_level.py 的
    place_story_actors 幂等补齐（把其 LEVEL_PATH 指向本关卡再跑，
    只补缺失不重建）；ld_generate_camp01.py 尚未摆这些时本项会 FAIL，
    这是如实报缺失、不是校验误报。只读校验，不改关卡。
  - 氛围占位：尘埃/碎屑/乌鸦/火花/篝火烟标记
  - 风力发电机 ALDWindTurbine：预置 TurbineId
    WindTurbine_Camp_01（存档 v41 对号、开局开启并网）必
    须真类在场；TurbineId 重复 FAIL；真类 TurbineId 为空
    FAIL（BeginPlay 派生只认自建件、预置空 Id 会与存档脱
    节）；只有占位标记（类未编译）/缺失 FAIL；手工多放
    非空唯一 TurbineId 合法；多放空 Id 只 WARN（运行时按
    落点派生 WindTurbine_Built_*）。
  - 土窑 ALDKiln：预置 KilnId Kiln_Camp_01（存档 v41 对
    号、空窑开局）必须真类在场；KilnId 重复 FAIL；真类
    KilnId 为空 FAIL（BeginPlay 派生只认自建件、预置空
    Id 会与存档脱节）；只有占位标记（类未编译）/缺失
    FAIL；手工多放非空唯一 KilnId 合法；多放空 Id 只
    WARN（运行时按落点派生 Kiln_Built_*）。
  - 熏肉架 ALDSmokehouse：预置 SmokehouseId
    Smokehouse_Camp_01（存档 v41 对号、空架无柴开局）必
    须真类在场；SmokehouseId 重复 FAIL；真类
    SmokehouseId 为空 FAIL（BeginPlay 派生只认自建件、
    预置空 Id 会与存档脱节）；只有占位标记（类未编译）/
    缺失 FAIL；手工多放非空唯一 SmokehouseId 合法；多放
    空 Id 只 WARN（运行时按落点派生 Smokehouse_Built_*）。
  - 捕鱼笼 ALDFishTrap / 制盐盘 ALDSaltPan / 储水罐
    ALDWaterTank：预置 TrapId FishTrap_River_01（河湾
    岸线）/ SaltPanId SaltPan_Camp_01 / TankId
    WaterTank_Camp_01（存档 v43 对号；储水罐另核
    initial_water_units=4 预置净水）必须真类在场；Id
    重复 FAIL；真类 Id 为空 FAIL；只有占位标记/缺失
    FAIL；手工多放非空唯一 Id 合法；多放空 Id 只 WARN
    （运行时按落点派生 FishTrap_Built_* 等）。
  - 奶酪压制架 ALDCheesePress / 玻璃工坊 ALDGlassworks /
    稻草人诱饵 ALDScarecrow：预置 CheesePressId
    CheesePress_Camp_01 / GlassworksId Glassworks_Camp_01 /
    ScarecrowId Scarecrow_Camp_01（存档 v44 对号）必须真
    类在场；Id 重复 FAIL；真类 Id 为空 FAIL；只有占位标
    记/缺失 FAIL；手工多放非空唯一 Id 合法；多放空 Id
    只 WARN（运行时按落点派生 CheesePress_Built_* 等）。
  - NavMesh：NavMeshBoundsVolume 与 RecastNavMesh（缺失给修复提示）
  - 手机预算粗检：Actor 总数 / StaticMeshActor 数 / 无材质网格数

⚠️ 如实标注：未在 UE 编辑器里实跑验证，API 按 UE 5.5 文档写，
读不到的属性按 WARN 处理不误报 FAIL（拿不准的项在报告里注明）。
"""

import unreal

LEVEL_PATH = "/Game/Maps/LD_Camp01"
# 当前打开的不是 LD_Camp01 时是否自动打开它再校验
AUTO_LOAD_LEVEL = True

# 期望值须与 ld_generate_camp01.py 的生成数量保持同步
EXPECTED = {
    # 出生/重生点口径：与 ld_generate_camp01.py、create_main_level.py 的
    # PLAYER_START_LOCATION 及 C++ ALDGameMode.CampRespawnLocation
    # 默认值四处一致（cm）；坐标漂移意味着死亡重生点与出生点脱节。
    "player_start_location": (-1250.0, 0.0, 130.0),
    "player_start_tolerance_cm": 1.0,
    "infected_min": 8,
    "gatherable_min": 15,
    "gather_by_resource": {"Wood": 4, "Stone": 3, "Scrap": 4, "Herb": 4},
    "ruins_min": 5,
    "wreck_cars_min": 6,
    "story_types": ["LD_Story_Radio", "LD_Story_Letter",
                    "LD_Story_Graffiti", "LD_Story_Billboard"],
    "fx_tags": ["LD_FX_Dust", "LD_FX_WindDebris", "LD_FX_Crows",
                "LD_FX_Spark", "LD_FX_Smoke"],
    "ismc_min_instances": {
        "LD_Scatter_TreeTrunks": 200,
        "LD_Scatter_Rocks": 100,
        "LD_Scatter_DryGrass": 400,
        "LD_Scatter_GroundCracks": 90,
        "LD_Scatter_Puddles": 15,
        "LD_Scatter_Rubble": 280,
        "LD_Fence_Posts": 40,
    },
    # 剧情/据点摆放口径：与 create_main_level.py 摆放表、
    # LDStoryComponent.ClearableZoneIds、ULDCampPopulationComponent
    # .GetCoreNpcIds 三处一致（Story.md §2 七区 / §4 核心五人）。
    "finale_class": "LDFinaleTrigger",
    "finale_label": "LD_FinaleTrigger_CH6",
    # 章节/抗体触发器口径：与 create_main_level.py 摆放表一致——
    # ChapterTrigger TargetChapter=2~6 各一（label 与唯一 tag 均为
    # LD_ChapterTrigger_CH2..CH6），AntibodyTrigger 恰好一个
    # （label 与唯一 tag 均为 LD_AntibodyTrigger_CH4）。
    "chapter_class": "LDChapterTrigger",
    "chapter_target_chapters": [2, 3, 4, 5, 6],
    "chapter_label_prefix": "LD_ChapterTrigger_CH",
    "antibody_class": "LDAntibodyTrigger",
    "antibody_label": "LD_AntibodyTrigger_CH4",
    # 八区到达触发器口径：与 create_main_level.py 的
    # REACH_TRIGGER_PLACEMENTS 一致——八大区域（含营地 ZONE_CAMP，
    # 与七区据点口径不同：Reach 目标含回营地）各一个真类，
    # LocationTag 与任务 Reach 目标 TargetId 同名，label/唯一 tag
    # 均为 LD_ReachTrigger_ZONE_X。缺一区/填错一区，该区 Reach
    # 任务永远推进不了；bRepeatable 须为 false（同一次停留只报
    # 一次、离区重置，语义见 LDReachTrigger.h），改 true 漂移 FAIL。
    "reach_class": "LDReachTrigger",
    "reach_zone_ids": ["ZONE_CAMP", "ZONE_RUIN", "ZONE_FOREST",
                       "ZONE_RIVER", "ZONE_FACTORY", "ZONE_HOSPITAL",
                       "ZONE_STATION", "ZONE_CORE"],
    "reach_label_prefix": "LD_ReachTrigger_",
    "stronghold_class": "LDZoneStronghold",
    "stronghold_zone_ids": ["ZONE_RUIN", "ZONE_FOREST", "ZONE_RIVER",
                            "ZONE_FACTORY", "ZONE_HOSPITAL",
                            "ZONE_STATION", "ZONE_CORE"],
    # 七区波次/预置配置口径：ZoneId -> (b_auto_seal_on_begin_play,
    # expected_infected_count)，须与 create_main_level.py 的
    # STRONGHOLD_WAVE_CONFIG 同步（数值理由/手机同屏预算/未刷满
    # Expected 的清剿风险见该表注释）。预置区 (True, 0)、波次区
    # (False, N>0)；(False, 0) 是导演不注册又不自动封口的不可
    # 清剿组合，校验直接 FAIL。
    "stronghold_wave_config": {
        "ZONE_RUIN": (True, 0),
        "ZONE_FOREST": (False, 6),
        "ZONE_RIVER": (False, 7),
        "ZONE_FACTORY": (False, 8),
        "ZONE_HOSPITAL": (True, 0),
        "ZONE_STATION": (False, 10),
        "ZONE_CORE": (False, 12),
    },
    # 据点盒 XY 半长（cm，ALDZoneStronghold Bounds 默认 1500）：
    # 数盒内预置感染者用，与 C++ 默认值一致；关卡里缩放过盒子时
    # 本项只是近似，报告里注明。
    "stronghold_bounds_half_cm": 1500.0,
    # 预置区盒内预置感染者目标数：与 create_main_level.py 的
    # PREPLACED_INFECTED_PLACEMENTS 表长一致（医院冷库/走廊/大厅
    # 3 只、沉陷街区 2 只；LD_Camp01 沉陷街区由
    # ld_generate_camp01.py 已摆 2 只，create 脚本只补缺口不重复
    # 摆）。盒内 0 只=硬性不可清剿 FAIL，少于目标但非空=WARN。
    "preplaced_infected_min": {"ZONE_HOSPITAL": 3, "ZONE_RUIN": 2},
    "spawn_director_class": "LDSpawnDirector",
    "spawn_director_label": "LD_SpawnDirector",
    "spawn_director_tag": "LD_SpawnDirector",
    "npc_class": "LDCampNpcCharacter",
    "npc_ids": ["NPC_SHEN", "NPC_TANG", "NPC_CHUI", "NPC_LIN", "NPC_MAN"],
    # 营地菜园种植地块口径：与 create_main_level.py 的
    # CROP_PLOT_PLACEMENTS 一致——PlotId 恰为 Plot_Camp_01..06
    # 各一真类（label/唯一 tag 均为 LD_CropPlot_<PlotId>）。
    # PlotId 是存档对号标记（存档 v7 WorldData.CropPlots 按此
    # 恢复）：重复 PlotId 读档串地块、空 PlotId 不进存档，均须
    # 拦下；只剩占位标记=不能种植 FAIL。手工额外摆的地块只要
    # PlotId 非空唯一即合法（存档同样按 Id 恢复），只报数量。
    "crop_plot_class": "LDCropPlot",
    "crop_plot_ids": ["Plot_Camp_01", "Plot_Camp_02", "Plot_Camp_03",
                      "Plot_Camp_04", "Plot_Camp_05", "Plot_Camp_06"],
    "crop_plot_label_prefix": "LD_CropPlot_",
    # 营地畜牧围栏口径：与 create_main_level.py 的
    # LIVESTOCK_PEN_PLACEMENTS 一致——PenId 恰为 Pen_Camp_01/02
    # 各一真类（label/唯一 tag 均为 LD_LivestockPen_<PenId>），
    # 预置物种/只数与表一致（鸡 3/羊 2，漂移=开局产出链断，
    # FAIL）。PenId 是存档对号标记（存档 v24
    # WorldData.LivestockPens 按此恢复）：重复读档串栏、空值
    # 不进存档，均 FAIL；只剩占位标记=不能喂食/收获 FAIL。
    # 手工额外围栏 PenId 非空唯一即合法，只报数量。
    "livestock_pen_class": "LDLivestockPen",
    "livestock_pen_ids": ["Pen_Camp_01", "Pen_Camp_02"],
    "livestock_pen_label_prefix": "LD_LivestockPen_",
    "livestock_pen_species": {"Pen_Camp_01": "Chicken",
                              "Pen_Camp_02": "Sheep"},
    "livestock_pen_counts": {"Pen_Camp_01": 3, "Pen_Camp_02": 2},
    # 河湾钓点口径：与 create_main_level.py 的
    # FISHING_SPOT_PLACEMENTS 一致——SpotId 恰为 Fishing_River_01/02
    # 各一真类（label/唯一 tag 均为 LD_FishingSpot_<SpotId>）。
    # SpotId 不进存档（垂钓状态不持久化），但重复/空值会让摆放与
    # 校验认领串点，须拦下；只剩占位标记=不能垂钓 FAIL。手工
    # 额外摆的钓点只要 SpotId 非空唯一即合法，只报数量。
    "fishing_spot_class": "LDFishingSpot",
    "fishing_spot_ids": ["Fishing_River_01", "Fishing_River_02"],
    "fishing_spot_label_prefix": "LD_FishingSpot_",
    # 河湾涉水水域口径：与 create_main_level.py 的
    # WATER_VOLUME_PLACEMENTS 一致——WaterId 恰为
    # Water_River_Shallow/Deep 各一真类（label/唯一 tag 均为
    # LD_WaterVolume_<WaterId>），盒半尺寸与表一致（盒顶=
    # 水面线，半高漂移=水深分档错位，须 FAIL），水面呈现
    # 分档 surface_depth_class 与表一致（深水盒漏写默认浅滩
    # 色、深浅不可分，须 FAIL），且 b_show_water_surface
    # 未关（关了河面不可见，须 FAIL）。WaterId 不进存档
    # （涉水/湿身瞬时状态），但重复/空值会让摆放与校验
    # 认领串盒，须拦下；只剩占位标记=不能涉水 FAIL。手工
    # 额外摆的水域只要 WaterId 非空唯一即合法，只报数量。
    # 可攀爬物口径：与 ld_generate_camp01.py 的
    # CLIMBABLE_PLACEMENTS 一致——ClimbId 恰为三处各一真类
    # （label/唯一 tag 均为 LD_Climbable_<ClimbId>），形态
    # kind 与高度 height_cm 与表一致（高度决定顶部翻越
    # 落点，漂移会翻进栏杆/悬空，须 FAIL）。ClimbId 不进
    # 存档（攀爬瞬时状态），但重复/空值会让摆放与校验
    # 认领串处，须拦下；只剩占位标记=不能攀爬 FAIL。
    # 手工额外摆的攀爬物只要 ClimbId 非空唯一即合法。
    "climbable_class": "LDClimbable",
    "climbable_ids": ["Climb_Camp_Tower", "Climb_Ruin02_NorthWall",
                      "Climb_Overpass_Deck"],
    "climbable_label_prefix": "LD_Climbable_",
    "climbable_kinds": {
        "Climb_Camp_Tower": "Ladder",
        "Climb_Ruin02_NorthWall": "Wall",
        "Climb_Overpass_Deck": "Ladder",
    },
    "climbable_heights_cm": {
        "Climb_Camp_Tower": 554.0,
        "Climb_Ruin02_NorthWall": 342.0,
        "Climb_Overpass_Deck": 668.0,
    },
    # 滑索口径：与 ld_generate_camp01.py 的 ZIPLINE_PLACEMENTS
    # 一致——ZiplineId 恰为三条各一真类（label/唯一 tag 均为
    # LD_Zipline_<ZiplineId>），end_anchor_offset 的水平距
    # (x)/落差(-z) 与表一致（偏移决定终点锚点与坡度，漂移
    # 会滑进栏杆/地面或落差不足，须 FAIL）。ZiplineId 不进
    # 存档（滑行瞬时状态），但重复/空值会让摆放与校验认领
    # 串处，须拦下；只剩占位标记=不能滑 FAIL。手工额外摆的
    # 滑索只要 ZiplineId 非空唯一即合法。
    "zipline_class": "LDZipline",
    "zipline_ids": ["Zip_Camp_Tower", "Zip_Ruin02_South",
                    "Zip_Overpass_West"],
    "zipline_label_prefix": "LD_Zipline_",
    # ZiplineId -> (水平距cm, 落差cm)，由摆放表世界起终点换算
    "zipline_offsets_cm": {
        "Zip_Camp_Tower": (1960.0, 506.0),
        "Zip_Ruin02_South": (2100.0, 294.0),
        "Zip_Overpass_West": (2100.0, 620.0),
    },
    "water_volume_class": "LDWaterVolume",
    "water_volume_ids": ["Water_River_Shallow", "Water_River_Deep"],
    "water_volume_label_prefix": "LD_WaterVolume_",
    "water_volume_box_extents": {
        "Water_River_Shallow": (1500.0, 350.0, 60.0),
        "Water_River_Deep": (1500.0, 350.0, 90.0),
    },
    "water_volume_surface_classes": {
        "Water_River_Shallow": "Shallow",
        "Water_River_Deep": "Deep",
    },
    # 营地雨水收集器口径：与 create_main_level.py 的
    # RAIN_COLLECTOR_PLACEMENTS 一致——CollectorId 恰为
    # Rain_Camp_01/02 各一真类（label/唯一 tag 均为
    # LD_RainCollector_<CollectorId>）。CollectorId 是存档对号
    # 标记（存档 v9 WorldData.RainCollectors 按此恢复蓄水）：
    # 重复读档串台、站位真类为空（脚本没写对）均须拦下；只剩
    # 占位标记=不能蓄水/取水 FAIL。手工额外摆的收集器只要
    # CollectorId 非空唯一即合法（存档同样按 Id 恢复）；额外
    # 台 CollectorId 为空运行时 BeginPlay 按落点派生
    # RainCollector_Built_<X>_<Y>，能存档但认领不直观，只 WARN。
    "rain_collector_class": "LDRainCollector",
    "rain_collector_ids": ["Rain_Camp_01", "Rain_Camp_02"],
    "rain_collector_label_prefix": "LD_RainCollector_",
    # 营地净水器口径：与 create_main_level.py 的
    # WATER_PURIFIER_PLACEMENTS 一致——PurifierId 恰为
    # Purifier_Camp_01 一台真类（label/唯一 tag 均为
    # LD_WaterPurifier_<PurifierId>）。PurifierId 是存档对号
    # 标记（存档 v15 WorldData.WaterPurifiers 按此恢复队列/
    # 内仓/滤芯）：重复读档串台、站位真类为空（脚本没写对）
    # 均须拦下；只剩占位标记=不能过滤/存取 FAIL。手工额外摆
    # 的净水器只要 PurifierId 非空唯一即合法（存档同样按 Id
    # 恢复）；额外台 PurifierId 为空运行时 BeginPlay 按落点
    # 派生 WaterPurifier_Built_<X>_<Y>，能存档但认领不直观，
    # 只 WARN。
    "water_purifier_class": "LDWaterPurifier",
    "water_purifier_ids": ["Purifier_Camp_01"],
    "water_purifier_label_prefix": "LD_WaterPurifier_",
    # 营地地窖口径：与 create_main_level.py 的
    # ROOT_CELLAR_PLACEMENTS 一致——CellarId 恰为
    # RootCellar_Camp_01 一座真类（label/唯一 tag 均为
    # LD_RootCellar_<CellarId>，篝火北侧 600,0）。CellarId 是
    # 存档 v35 对号标记（WorldData.RootCellars 按此恢复窖内
    # 物品/新鲜度/耐久）：重复读档串窖、站位真类为空（脚本没
    # 写对）均须拦下；只剩占位标记=不能存取/保鲜 FAIL。手工
    # 额外摆的地窖只要 CellarId 非空唯一即合法（存档同样按 Id
    # 恢复）；额外座 CellarId 为空运行时 BeginPlay 按落点派生
    # RootCellar_Built_<X>_<Y>，能存档但认领不直观，只 WARN。
    "root_cellar_class": "LDRootCellar",
    "root_cellar_ids": ["RootCellar_Camp_01"],
    "root_cellar_label_prefix": "LD_RootCellar_",
    # 营地发酵桶口径：与 create_main_level.py 的
    # FERMENT_BARREL_PLACEMENTS 一致——BarrelId 恰为
    # FermentBarrel_Camp_01 一台真类（label/唯一 tag 均为
    # LD_FermentBarrel_<BarrelId>，东墙内侧 0,1450）。BarrelId
    # 是存档 v33 对号标记（WorldData.FermentBarrels 按此恢复
    # 批次/成酿/进度）：重复读档串桶、站位真类为空均须拦下；
    # 只剩占位标记=不能投料/发酵 FAIL。手工额外摆的发酵桶
    # 只要 BarrelId 非空唯一即合法；额外台 BarrelId 为空运行
    # 时 BeginPlay 按落点派生 FermentBarrel_Built_<X>_<Y>，
    # 能存档但认领不直观，只 WARN。
    "ferment_barrel_class": "LDFermentBarrel",
    "ferment_barrel_ids": ["FermentBarrel_Camp_01"],
    "ferment_barrel_label_prefix": "LD_FermentBarrel_",
    # 搜刮点口径：与 create_main_level.py 的
    # SCAVENGE_POINT_PLACEMENTS 一致——PointId 恰为下表 8 点
    # 各一真类（label/唯一 tag 均为 LD_ScavengePoint_<PointId>）。
    # PointId 是存档对号标记（存档 v20 WorldData.ScavengePoints
    # 按此恢复剩余物资/冷却）：重复读档串点、站位真类为空
    # 均须拦下；只剩占位标记=不能搜刮 FAIL。手工额外搜刮点
    # 只要 PointId 非空唯一即合法（存档同样按 Id 恢复）；额外
    # 点 PointId 为空运行时 BeginPlay 按落点派生
    # ScavengePoint_<X>_<Y>，能存档但认领不直观，只 WARN。
    "scavenge_point_class": "LDScavengePoint",
    "scavenge_point_ids": [
        "Scavenge_Road_01", "Scavenge_Ruin_01", "Scavenge_Ruin_02",
        "Scavenge_River_01", "Scavenge_Forest_01",
        "Scavenge_Factory_01", "Scavenge_Hospital_01",
        "Scavenge_Station_01",
    ],
    "scavenge_point_label_prefix": "LD_ScavengePoint_",
    # 搜刮刷新点口径：与 create_main_level.py 的
    # LOOT_REFRESH_POINT_PLACEMENTS 一致——三档四型 6 点各一
    # 真类（label/唯一 tag 均为 LD_LootRefreshPoint_<LootPointId>）。
    # LootPointId 是存档对号标记（存档 v29
    # WorldData.LootRefreshPoints 按此恢复剩余物资/冷却天数）：
    # 重复读档串点、站位真类为空均须拦下；只剩占位标记=不能
    # 搜刮 FAIL。手工额外点只要 LootPointId 非空唯一即合法；
    # 额外点为空运行时按落点派生，只 WARN。
    "loot_refresh_point_class": "LDLootRefreshPoint",
    "loot_refresh_point_ids": [
        "LootRefresh_Ruin_01", "LootRefresh_Station_01",
        "LootRefresh_Hospital_01", "LootRefresh_Factory_01",
        "LootRefresh_Forest_01", "LootRefresh_River_01",
    ],
    "loot_refresh_point_label_prefix": "LD_LootRefreshPoint_",
    # 营地摩托车口径：与 create_main_level.py 的
    # MOTORCYCLE_PLACEMENTS 一致——MotorcycleId 恰为
    # Motorcycle_Camp_01 一台真类。MotorcycleId 是存档对号
    # 标记（存档 v16 WorldData.Motorcycles 按此恢复位置/Yaw/
    # 燃料/耐久）：重复读档串车、站位真类为空均须拦下；只剩
    # 占位标记=不能骑乘 FAIL。手工额外摩托只要 MotorcycleId
    # 非空唯一即合法；为空运行时按落点派生，只 WARN。
    "motorcycle_class": "LDMotorcycle",
    "motorcycle_ids": ["Motorcycle_Camp_01"],
    "motorcycle_label_prefix": "LD_Motorcycle_",
    # 营地快速旅行路牌口径：与 create_main_level.py 的
    # CAMP_FAST_TRAVEL_SIGN_* / Tools/Level/
    # place_fast_travel_signs.py 的 CAMP_SIGN 一致——营地牌
    # SignId=FT_CAMP、ZoneId=ZONE_CAMP 恰好 1 块真类。
    # SignId 是存档对号标记（已解锁集合按 SignId 落盘恢复）：
    # 重复时注册表先到者占册、后到者不注册，目的地对号
    # 混乱；缺失/只剩占位标记=不能解锁、无法直传回营，均
    # FAIL。七区牌（FT_RUIN…FT_CORE）只摆 L_Main 不进本
    # 关卡，故本项只查营地牌恰好 1 个，不查八牌齐全；
    # 手工额外路牌 SignId 非空唯一合法只报数量，空值运行时
    # 不注册不解锁只 WARN。
    "fast_travel_sign_class": "LDFastTravelSign",
    "fast_travel_camp_sign_id": "FT_CAMP",
    "fast_travel_camp_zone_id": "ZONE_CAMP",
    "fast_travel_sign_label_prefix": "LD_FastTravelSign_",
    # 营地电力口径（v17）：与 create_main_level.py 的
    # GENERATOR_PLACEMENTS / ELECTRIC_FENCE_PLACEMENTS 一致——
    # GeneratorId 恰为 Gen_Camp_01 一台、FenceId 恰为
    # Fence_Camp_01/02 两段真类（label/唯一 tag 均为
    # LD_Generator_<Id> / LD_ElectricFence_<Id>）。两 Id 是存档
    # v17 对号标记：重复读档串台、站位真类为空、只剩占位标记
    # 均 FAIL；手工额外设备 Id 非空唯一合法，空值运行时按落点
    # 派生只 WARN。发电机预置油期望 40，漂移 WARN（手调合法）。
    "generator_class": "LDGenerator",
    "generator_ids": ["Gen_Camp_01"],
    "generator_label_prefix": "LD_Generator_",
    "generator_initial_fuel": 40.0,
    "electric_fence_class": "LDElectricFence",
    "electric_fence_ids": ["Fence_Camp_01", "Fence_Camp_02"],
    "electric_fence_label_prefix": "LD_ElectricFence_",
    # 自动弩塔口径：与 create_main_level.py 的
    # AUTO_TURRET_PLACEMENTS 一致——TurretId 恰为
    # Turret_Camp_01 一座真类（label/唯一 tag 均为
    # LD_AutoTurret_<Id>）。TurretId 是存档对号标记
    # （Export/Import 已备、待 v18 线接入），重复/站位真类
    # 为空/只剩占位标记均 FAIL；手工额外弩塔 Id 非空唯一
    # 合法，空值运行时按落点派生只 WARN。
    "auto_turret_class": "LDAutoTurret",
    "auto_turret_ids": ["Turret_Camp_01"],
    "auto_turret_label_prefix": "LD_AutoTurret_",
    # 探照灯口径（v21）：与 create_main_level.py 的
    # SEARCHLIGHT_PLACEMENTS 一致——SearchlightId 恰为
    # Light_Camp_01 一盏真类（label/唯一 tag 均为
    # LD_Searchlight_<Id>）。SearchlightId 是存档 v21 对号
    # 标记，重复/站位真类为空/只剩占位标记均 FAIL；手工
    # 额外探照灯 Id 非空唯一合法，空值运行时按落点派生只
    # WARN（口径同自动弩塔）。
    "searchlight_class": "LDSearchlight",
    "searchlight_ids": ["Light_Camp_01"],
    "searchlight_label_prefix": "LD_Searchlight_",
    # 营地太阳能板口径（v37）：与 create_main_level.py 的
    # SOLAR_PANEL_PLACEMENTS 一致——SolarId 恰为
    # SolarPanel_Camp_01 一块真类（label/唯一 tag 均为
    # LD_SolarPanel_<Id>，电力角 (-950,-700) yaw=180 板面
    # 朝南）。SolarId 是存档 v37 对号标记，重复/站位真类
    # 为空/只剩占位标记均 FAIL；手工额外太阳能板 Id 非空
    # 唯一合法，空值运行时按落点派生只 WARN（口径同探照灯）。
    "solar_panel_class": "LDSolarPanel",
    "solar_panel_ids": ["SolarPanel_Camp_01"],
    "solar_panel_label_prefix": "LD_SolarPanel_",
    # 营地蓄电池组口径：与 create_main_level.py 的
    # BATTERY_BANK_PLACEMENTS 一致——BatteryId 恰为
    # BatteryBank_Camp_01 一座真类（label/唯一 tag 均为
    # LD_BatteryBank_<Id>，太阳能板与发电机之间
    # (-1150,-850)）。属性名 battery_id 已核对
    # ALDBatteryBank 的 BatteryId UPROPERTY：重复/站位真类
    # 为空/只剩占位标记均
    # FAIL；手工额外蓄电池组 Id 非空唯一合法，空值只 WARN。
    "battery_bank_class": "LDBatteryBank",
    "battery_bank_ids": ["BatteryBank_Camp_01"],
    "battery_bank_label_prefix": "LD_BatteryBank_",
    # 营地蜂箱口径（v39）：与 create_main_level.py 的
    # BEEHIVE_PLACEMENTS 一致——HiveId 恰为 Beehive_Camp_01
    # 一座真类（label/唯一 tag 均为 LD_Beehive_<Id>，菜园
    # 南侧靠南墙 (-1140,-1600) yaw=90 正面朝北），且
    # b_initial_colony=True 开局已安家（开局秋季野蜂群不安
    # 家，预置已安家让养蜂线开局可玩）。HiveId 是存档 v39
    # 对号标记，重复/站位真类为空/只剩占位标记均 FAIL；
    # b_initial_colony 非 True FAIL（重跑 create 脚本写回）；
    # 手工额外蜂箱 Id 非空唯一合法，空值运行时按落点派生只
    # WARN（口径同蓄电池组）。
    "beehive_class": "LDBeehive",
    "beehive_ids": ["Beehive_Camp_01"],
    "beehive_label_prefix": "LD_Beehive_",
    # 营地烛台口径（v40）：与 create_main_level.py 的
    # CANDLE_STAND_PLACEMENTS 一致——StandId 恰为
    # CandleStand_Camp_01（工作区 (620,-380)）/02（帐篷
    # 庇护侧 (-60,820)）各一真类（label/唯一 tag 均为
    # LD_CandleStand_<Id>），且每台 initial_fuel_blocks=2、
    # b_initial_lit=False（预置少量蜡但不点燃，未点燃光源
    # 吸引加成恒 0 不引怪；预置点燃/蜡数漂移 FAIL，读不到
    # WARN）。StandId 是存档 v40 对号标记，重复/站位真类
    # 为空/只剩占位标记均 FAIL；手工额外烛台 Id 非空唯一
    # 合法，空值运行时按落点派生只 WARN（口径同蜂箱）。
    "candle_stand_class": "LDCandleStand",
    "candle_stand_ids": ["CandleStand_Camp_01",
                         "CandleStand_Camp_02"],
    "candle_stand_label_prefix": "LD_CandleStand_",
    "candle_stand_initial_fuel_blocks": 2,
    # 营地鞣皮架口径（v40）：与 create_main_level.py 的
    # TANNING_RACK_PLACEMENTS 一致——RackId 恰为
    # TanningRack_Camp_01 一座真类（label/唯一 tag 均为
    # LD_TanningRack_<Id>，北墙内侧通风处 (1450,500)
    # yaw=180 正面朝营地中心）。RackId 是存档 v40 对号
    # 标记，重复/站位真类为空/只剩占位标记均 FAIL；手工
    # 额外鞣皮架 Id 非空唯一合法，空值只 WARN。
    "tanning_rack_class": "LDTanningRack",
    "tanning_rack_ids": ["TanningRack_Camp_01"],
    "tanning_rack_label_prefix": "LD_TanningRack_",
    # 营地风力发电机口径（v41）：与 create_main_level.py 的
    # WIND_TURBINE_PLACEMENTS 一致——TurbineId 恰为
    # WindTurbine_Camp_01（西北角边缘 (1350,-1450)，开局
    # 开启并网发电机）一真类（label/唯一 tag 均为
    # LD_WindTurbine_<Id>）。TurbineId 是存档 v41 对号标
    # 记，重复/真类为空/只剩占位标记均 FAIL；手工额外风
    # 机 Id 非空唯一合法，空值运行时按落点派生只 WARN
    # （口径同鞣皮架）。
    "wind_turbine_class": "LDWindTurbine",
    "wind_turbine_ids": ["WindTurbine_Camp_01"],
    "wind_turbine_label_prefix": "LD_WindTurbine_",
    # 营地土窑口径（v41）：与 create_main_level.py 的
    # KILN_PLACEMENTS 一致——KilnId 恰为 Kiln_Camp_01（篝
    # 火西南侧 (-450,-480)，空窑开局）一真类（label/唯一
    # tag 均为 LD_Kiln_<Id>）。KilnId 是存档 v41 对号标
    # 记，重复/真类为空/只剩占位标记均 FAIL；手工额外土
    # 窑 Id 非空唯一合法，空值运行时按落点派生只 WARN。
    "kiln_class": "LDKiln",
    "kiln_ids": ["Kiln_Camp_01"],
    "kiln_label_prefix": "LD_Kiln_",
    # 营地熏肉架口径（v41）：与 create_main_level.py 的
    # SMOKEHOUSE_PLACEMENTS 一致——SmokehouseId 恰为
    # Smokehouse_Camp_01（篝火西北侧 (-450,480)，空架无
    # 柴开局）一真类（label/唯一 tag 均为
    # LD_Smokehouse_<Id>）。SmokehouseId 是存档 v41 对号
    # 标记，重复/真类为空/只剩占位标记均 FAIL；手工额外
    # 熏肉架 Id 非空唯一合法，空值运行时按落点派生只 WARN。
    "smokehouse_class": "LDSmokehouse",
    "smokehouse_ids": ["Smokehouse_Camp_01"],
    "smokehouse_label_prefix": "LD_Smokehouse_",
    # 营地织布机口径（v42）：与 create_main_level.py 的
    # LOOM_PLACEMENTS 一致——LoomId 恰为 Loom_Camp_01
    # （工作台东侧 (900,-420)，空机开局）一真类
    # （label/唯一 tag 均为 LD_Loom_<Id>）。LoomId 是存
    # 档 v42 对号标记，重复/真类为空/只剩占位标记均
    # FAIL；手工额外织布机 Id 非空唯一合法，空值运行
    # 时按落点派生只 WARN。
    "loom_class": "LDLoom",
    "loom_ids": ["Loom_Camp_01"],
    "loom_label_prefix": "LD_Loom_",
    # 河湾捕鱼笼口径（v43）：与 create_main_level.py 的
    # FISH_TRAP_PLACEMENTS 一致——TrapId 恰为
    # FishTrap_River_01（两钓点之间岸线 (-5450,-8000)
    # yaw=-90 +X 朝水，空笼开局）一真类（label/唯一 tag
    # 均为 LD_FishTrap_<Id>）。TrapId 是存档 v43 对号标
    # 记，重复/站位真类为空/只剩占位标记均 FAIL；手工
    # 额外捕鱼笼 Id 非空唯一合法，空值运行时按落点派生
    # 只 WARN。
    "fish_trap_class": "LDFishTrap",
    "fish_trap_ids": ["FishTrap_River_01"],
    "fish_trap_label_prefix": "LD_FishTrap_",
    # 营地制盐盘口径（v43）：与 create_main_level.py 的
    # SALT_PAN_PLACEMENTS 一致——SaltPanId 恰为
    # SaltPan_Camp_01（制作区东侧 (1150,-700) yaw=180，
    # 空盘开局）一真类（label/唯一 tag 均为
    # LD_SaltPan_<Id>）。SaltPanId 是存档 v43 对号标记，
    # 重复/站位真类为空/只剩占位标记均 FAIL；手工额外
    # 制盐盘 Id 非空唯一合法，空值只 WARN。
    "salt_pan_class": "LDSaltPan",
    "salt_pan_ids": ["SaltPan_Camp_01"],
    "salt_pan_label_prefix": "LD_SaltPan_",
    # 营地储水罐口径（v43）：与 create_main_level.py 的
    # WATER_TANK_PLACEMENTS 一致——TankId 恰为
    # WaterTank_Camp_01（菜园/净水器之间 (-180,-1050)
    # yaw=90）一真类（label/唯一 tag 均为
    # LD_WaterTank_<Id>），且 initial_water_units=4（预
    # 置净水教学锚点，漂移 FAIL、读不到 WARN）。TankId
    # 是存档 v43 对号标记，重复/站位真类为空/只剩占位
    # 标记均 FAIL；手工额外储水罐 Id 非空唯一合法，空
    # 值只 WARN。
    "water_tank_class": "LDWaterTank",
    "water_tank_ids": ["WaterTank_Camp_01"],
    "water_tank_label_prefix": "LD_WaterTank_",
    "water_tank_initial_water_units": 4.0,
    # 营地奶酪压制架口径（v44）：与 create_main_level.py
    # 的 CHEESE_PRESS_PLACEMENTS 一致——CheesePressId 恰为
    # CheesePress_Camp_01（储水罐东侧 (150,-1250) yaw=90，
    # 空架开局）一真类（label/唯一 tag 均为
    # LD_CheesePress_<Id>）。CheesePressId 是存档 v44 对号
    # 标记，重复/站位真类为空/只剩占位标记均 FAIL；手工
    # 额外压制架 Id 非空唯一合法，空值只 WARN。
    "cheese_press_class": "LDCheesePress",
    "cheese_press_ids": ["CheesePress_Camp_01"],
    "cheese_press_label_prefix": "LD_CheesePress_",
    # 营地玻璃工坊口径（v44）：与 create_main_level.py 的
    # GLASSWORKS_PLACEMENTS 一致——GlassworksId 恰为
    # Glassworks_Camp_01（土窑西侧 (-850,-250) yaw=16，
    # 空炉开局）一真类（label/唯一 tag 均为
    # LD_Glassworks_<Id>）。GlassworksId 是存档 v44 对号标
    # 记，重复/站位真类为空/只剩占位标记均 FAIL；手工额
    # 外工坊 Id 非空唯一合法，空值只 WARN。
    "glassworks_class": "LDGlassworks",
    "glassworks_ids": ["Glassworks_Camp_01"],
    "glassworks_label_prefix": "LD_Glassworks_",
    # 营地外围稻草人口径（v44）：与 create_main_level.py
    # 的 SCARECROW_PLACEMENTS 一致——ScarecrowId 恰为
    # Scarecrow_Camp_01（西侧外围 (-1850,250) yaw=180，开
    # 局启用）一真类（label/唯一 tag 均为
    # LD_Scarecrow_<Id>）。ScarecrowId 是存档 v44 对号标
    # 记，重复/站位真类为空/只剩占位标记均 FAIL；手工额
    # 外稻草人 Id 非空唯一合法，空值只 WARN。
    "scarecrow_class": "LDScarecrow",
    "scarecrow_ids": ["Scarecrow_Camp_01"],
    "scarecrow_label_prefix": "LD_Scarecrow_",
    # 营地石磨磨坊口径（v45）：与 create_main_level.py 的
    # MILL_PLACEMENTS 一致——MillId 恰为 Mill_Camp_01（羊
    # 栏东侧 (480,-1480) yaw=90，空磨开局）一真类
    # （label/唯一 tag 均为 LD_Mill_<Id>）。MillId 是存档
    # v45 对号标记，重复/站位真类为空/只剩占位标记均
    # FAIL；手工额外磨坊 Id 非空唯一合法，空值只 WARN。
    "mill_class": "LDMill",
    "mill_ids": ["Mill_Camp_01"],
    "mill_label_prefix": "LD_Mill_",
    # 营地榨油坊口径（v45）：与 create_main_level.py 的
    # OIL_PRESS_PLACEMENTS 一致——OilPressId 恰为
    # OilPress_Camp_01（玻璃工坊北侧 (-850,250) yaw=-16，
    # 空槽开局）一真类（label/唯一 tag 均为
    # LD_OilPress_<Id>）。OilPressId 是存档 v45 对号标记，
    # 重复/站位真类为空/只剩占位标记均 FAIL；手工额外榨
    # 油坊 Id 非空唯一合法，空值只 WARN。
    "oil_press_class": "LDOilPress",
    "oil_press_ids": ["OilPress_Camp_01"],
    "oil_press_label_prefix": "LD_OilPress_",
    # 营地陶器坊口径：与 create_main_level.py 的
    # POTTERY_PLACEMENTS 一致——PotteryId 恰为
    # Pottery_Camp_01（榨油坊北侧 (-850,750) yaw=-41，
    # 空窑开局）一真类（label/唯一 tag 均为
    # LD_Pottery_<Id>）。PotteryId 是存档字段对号标记
    # （待集成升版），重复/站位真类为空/只剩占位标记均
    # FAIL；手工额外陶器坊 Id 非空唯一合法，空值只 WARN。
    "pottery_class": "LDPottery",
    "pottery_ids": ["Pottery_Camp_01"],
    "pottery_label_prefix": "LD_Pottery_",
    # 营地陶罐容器：ClayPot_Camp_01（陶器坊东侧 (-590,750)，
    # 空罐开局），存档 v47 对号；口径同陶器坊。
    "clay_pot_class": "LDClayPot",
    "clay_pot_ids": ["ClayPot_Camp_01"],
    "clay_pot_label_prefix": "LD_ClayPot_",
    # 营地蚕架：SilkwormRack_Camp_01（织布机北侧 (900,-80)
    # yaw180，空架开局），存档 v48 对号；口径同陶罐。
    "silkworm_rack_class": "LDSilkwormRack",
    "silkworm_rack_ids": ["SilkwormRack_Camp_01"],
    "silkworm_rack_label_prefix": "LD_SilkwormRack_",
    # 营地染坊：DyeVat_Camp_01（蚕架北侧 (900,260) yaw180，
    # 空缸开局），存档 v49 对号；口径同蚕架，缺失/只剩占位
    # 标记 FAIL。
    "dye_vat_class": "LDDyeVat",
    "dye_vat_ids": ["DyeVat_Camp_01"],
    "dye_vat_label_prefix": "LD_DyeVat_",
    # 营地蒸馏器：Still_Camp_01（发酵桶东侧 (380,1450)
    # yaw-90，空器开局），存档 v51 对号；口径同染坊，缺失/
    # 只剩占位标记 FAIL。
    "still_class": "LDStill",
    "still_ids": ["Still_Camp_01"],
    "still_label_prefix": "LD_Still_",
    # 工厂辐射区口径：与 create_main_level.py 的
    # RADIATION_ZONE_PLACEMENTS 一致——label
    # LD_RadiationZone_Factory_01 一区真类，强度 2、半径
    # 2000 球形。只剩占位标记=不能累积辐射 FAIL；强度/半径/
    # 形状漂移 FAIL（改污染口径须改摆放表两处同步）。手工
    # 额外辐射区合法，只报数量；强度超出 1~3 FAIL。
    "radiation_zone_class": "LDRadiationZone",
    "radiation_zone_label": "LD_RadiationZone_Factory_01",
    "radiation_zone_intensity": 2,
    "radiation_zone_radius": 2000.0,
    # 营地防御陷阱口径：与 create_main_level.py 的
    # SPIKE_TRAP_PLACEMENTS / TRIPWIRE_ALARM_PLACEMENTS 一致——
    # TrapId 恰为 Spike_Camp_01..04、AlarmId 恰为
    # Tripwire_Camp_01/02 各一真类（label/唯一 tag 均为
    # LD_SpikeTrap_<TrapId> / LD_TripwireAlarm_<AlarmId>）。
    # TrapId/AlarmId 是存档对号标记（存档 v11
    # WorldData.SpikeTraps/TripwireAlarms 按此恢复耐久/武装
    # 状态）：重复读档串座/串道、站位真类为空（脚本没写对）
    # 均须拦下；只剩占位标记=不能扎伤/报警 FAIL。手工额外
    # 陷阱只要 Id 非空唯一即合法（存档同样按 Id 恢复）；额外
    # 座/道 Id 为空运行时 BeginPlay 按落点派生
    # SpikeTrap_Built_<X>_<Y> / TripwireAlarm_Built_<X>_<Y>，
    # 能存档但认领不直观，只 WARN。绊索 b_one_shot 期望：
    # 01 南门一次性 True、02 北侧冷却型 False，漂移 FAIL
    # （改了读档武装语义就变）；LocationLabel 为空只 WARN
    # （Toast 未接时不影响报警本体，文案位置名缺失而已）。
    "spike_trap_class": "LDSpikeTrap",
    "spike_trap_ids": ["Spike_Camp_01", "Spike_Camp_02",
                       "Spike_Camp_03", "Spike_Camp_04"],
    "spike_trap_label_prefix": "LD_SpikeTrap_",
    "tripwire_alarm_class": "LDTripwireAlarm",
    "tripwire_alarm_ids": ["Tripwire_Camp_01", "Tripwire_Camp_02"],
    "tripwire_alarm_label_prefix": "LD_TripwireAlarm_",
    "tripwire_one_shot": {"Tripwire_Camp_01": True,
                          "Tripwire_Camp_02": False},
    # 营地储物箱口径：与 create_main_level.py 的
    # STORAGE_CHEST_PLACEMENTS 一致——ChestId 恰为 Chest_Camp_01
    # 一台真类（label/唯一 tag 均为 LD_StorageChest_<ChestId>）。
    # ChestId 是存档对号标记（存档 v12 WorldData.StorageChests
    # 按此恢复全部格子）：重复读档串箱、站位真类为空（脚本没
    # 写对）均须拦下；只剩占位标记=不能存取 FAIL。手工额外摆
    # 的储物箱只要 ChestId 非空唯一即合法（存档同样按 Id
    # 恢复）；额外台 ChestId 为空运行时 BeginPlay 按落点派生
    # StorageChest_Built_<X>_<Y>，能存档但认领不直观，只 WARN。
    "storage_chest_class": "LDStorageChest",
    "storage_chest_ids": ["Chest_Camp_01"],
    "storage_chest_label_prefix": "LD_StorageChest_",
    # 游商口径：与 create_main_level.py 的
    # WANDERING_TRADER_PLACEMENTS 一致——TraderId 恰为
    # Trader_Camp_01 一名真类（label/唯一 tag 均为
    # LD_WanderingTrader_<TraderId>）。TraderId 是认领标记非
    # 存档对号（库存不进存档、黎明刷新）：重复会让两个摊位
    # 同名认领、站位真类为空（脚本没写对）均须拦下；只剩占位
    # 标记=不能交易 FAIL。手工额外游商只要 TraderId 非空唯一
    # 即合法；额外名 TraderId 为空只 WARN（不影响交易本体，
    # 只是认领不直观）。
    "wandering_trader_class": "LDWanderingTrader",
    "wandering_trader_ids": ["Trader_Camp_01"],
    "wandering_trader_label_prefix": "LD_WanderingTrader_",
    # 伙伴犬口径：与 create_main_level.py 的
    # COMPANION_DOG_PLACEMENT 一致——恰好 1 只真类（label/tag
    # 均为 LD_CompanionDog，无 DogId 属性不按 Id 对号）。存档
    # v13 WorldData.CompanionDog 是单结构体、恢复只认关卡预置
    # 的一只：缺失=不能喂食收服、重复=存档串状态、只剩占位
    # 标记=真类未就位，均须 FAIL，不设手工额外犬合法口径。
    "companion_dog_class": "LDCompanionDog",
    "companion_dog_label": "LD_CompanionDog",
    # 空投事件口径：与 create_main_level.py 的
    # AIRDROP_EVENT_* 常量一致——恰好 1 个真类（label/tag
    # 均为 LD_AirdropEvent，锚点在营地原点上方、待机隐藏）。
    # 单 Actor 同时是调度器与补给箱、同屏最多一轮，运行时
    # 单例守卫会停用误摆的第二个：缺失=永远没空投、重复=
    # 只有一个在调度易误判、只剩占位标记=不会排期，均须
    # FAIL，不设手工额外空投合法口径。不进存档（瞬时事件，
    # 不升存档版本）。CampCenter/CampSafeRadius 期望与刷怪
    # 导演同一组值（原点/2500cm，落点避营地安全区），漂移
    # 只 WARN（两处一起手调是合法关卡判断）。
    "airdrop_event_class": "LDAirdropEvent",
    "airdrop_event_label": "LD_AirdropEvent",
    "airdrop_camp_center": (0.0, 0.0, 0.0),
    "airdrop_camp_safe_radius": 2500.0,
    # 无线电求救事件口径：与 create_main_level.py 的
    # DISTRESS_SIGNAL_* 常量一致——恰好 1 个真类（label/tag
    # 均为 LD_DistressSignal，锚点在营地原点上方偏移、待机
    # 隐藏）。单 Actor 同时是调度器与幸存者、同一时间至多
    # 一个事件，运行时单例守卫会停用误摆的第二个：缺失=
    # 永远没求救事件、重复=只有一个在调度易误判、只剩占位
    # 标记=不会排期，均须 FAIL，不设手工额外事件合法口径。
    # 不进存档（瞬时事件，当日防刷走剧情计数器，不升存档
    # 版本）。CampCenter 期望与刷怪导演同一组值（原点，救援
    # 居民生成点基准），漂移只 WARN。
    "distress_signal_class": "LDDistressSignal",
    "distress_signal_label": "LD_DistressSignal",
    "distress_camp_center": (0.0, 0.0, 0.0),
    "campfire_label": "LD_Campfire_Core",
    "campfire_tag": "LD_Campfire",
    "placeholder_tag": "LD_PlaceholderMarker",
    # 末世后期/尘霾口径：与 create_main_level.py 的 POST_PROCESS_*/
    # DUST_FOG_* 常量与数值表同步（label 两关卡同名；managed tag 是
    # create 脚本我方摆放标记，营地生成脚本摆的无此 tag，按 label/
    # 类认领）。区间放宽容手调与营地现值：饱和 0.70（区间
    # 0.60~0.80）、暗角新表 0.25/营地 0.38（上限 0.45）、Bloom
    # 新表 0.30（上限 0.60）、颗粒新表关 0.0/营地 0.16（>0.05
    # WARN 提示手机性能）、色温新表 6000/营地 6100（区间
    # 5500~6800）；雾密度新表 0.0040/营地 0.0042（区间
    # 0.0015~0.0080）。数值漂移 WARN 不 FAIL，理由见脚本头。
    "atmosphere": {
        "post_process_label": "LD_PostProcess_Apocalypse",
        "post_process_tag": "LD_Atmosphere_PostProcess",
        "dust_fog_label": "LD_DustFog",
        "dust_fog_tag": "LD_Atmosphere_DustFog",
        "saturation_range": (0.60, 0.80),
        "vignette_max": 0.45,
        "bloom_intensity_max": 0.60,
        "film_grain_warn_above": 0.05,
        "white_temp_range": (5500.0, 6800.0),
        "fog_density_range": (0.0015, 0.0080),
    },
    # 手机预算粗线（占位阶段）：超了不 FAIL，只 WARN 提醒合批/实例化
    "static_mesh_actor_warn": 420,
    "shadow_dynamic_lights_warn": 1,  # 只允许太阳一盏投阴影动态光
}

_results = []  # (level, message) level in PASS/WARN/FAIL


def report(level, message):
    _results.append((level, message))
    line = "[LD-Validate][%s] %s" % (level, message)
    if level == "FAIL":
        unreal.log_error(line)
    elif level == "WARN":
        unreal.log_warning(line)
    else:
        unreal.log(line)


def check(condition, ok_msg, fail_msg, warn_only=False):
    if condition:
        report("PASS", ok_msg)
    else:
        report("WARN" if warn_only else "FAIL", fail_msg)
    return bool(condition)


def actor_label(actor):
    try:
        return actor.get_actor_label()
    except Exception:  # noqa: BLE001
        return actor.get_name()


def actor_class_name(actor):
    try:
        return actor.get_class().get_name()
    except Exception:  # noqa: BLE001
        return ""


def actor_tags(actor):
    try:
        return [str(t) for t in actor.get_editor_property("tags")]
    except Exception:  # noqa: BLE001
        return []


def main():
    eas = unreal.get_editor_subsystem(unreal.EditorActorSubsystem)
    level_sub = unreal.get_editor_subsystem(unreal.LevelEditorSubsystem)

    # 确保校验的是 LD_Camp01
    editor_sub = unreal.get_editor_subsystem(unreal.UnrealEditorSubsystem)
    world = editor_sub.get_editor_world()
    current_path = ""
    if world is not None:
        try:
            current_path = world.get_path_name()
        except Exception:  # noqa: BLE001
            current_path = ""
    if LEVEL_PATH not in current_path:
        if AUTO_LOAD_LEVEL and unreal.EditorAssetLibrary.does_asset_exist(LEVEL_PATH):
            unreal.log("[LD-Validate] 当前关卡不是 LD_Camp01，正在打开: "
                       + LEVEL_PATH)
            level_sub.load_level(LEVEL_PATH)
            world = editor_sub.get_editor_world()
        else:
            report("FAIL", "当前打开的不是 %s 且自动打开失败/已关闭，"
                           "请先打开该关卡" % LEVEL_PATH)
            _summary()
            return

    actors = eas.get_all_level_actors()
    by_class = {}
    by_label = {}
    by_tag = {}
    for actor in actors:
        by_class.setdefault(actor_class_name(actor), []).append(actor)
        by_label[actor_label(actor)] = actor
        for tag in actor_tags(actor):
            by_tag.setdefault(tag, []).append(actor)

    unreal.log("[LD-Validate] ===== LD_Camp01 校验报告 =====")
    unreal.log("[LD-Validate] Actor 总数: %d" % len(actors))

    _check_gameplay(by_class, by_label, by_tag, world)
    _check_lighting(by_class, by_label, by_tag)
    _check_scenery(by_label)
    _check_scatter(by_label)
    _check_story_and_fx(by_tag, by_label)
    _check_story_actors(by_class, by_label, by_tag)
    _check_crop_plots(by_class, by_label, by_tag)
    _check_livestock_pens(by_class, by_label, by_tag)
    _check_fishing_spots(by_class, by_label, by_tag)
    _check_climbables(by_class, by_label, by_tag)
    _check_ziplines(by_class, by_label, by_tag)
    _check_water_volumes(by_class, by_label, by_tag)
    _check_rain_collectors(by_class, by_label, by_tag)
    _check_water_purifiers(by_class, by_label, by_tag)
    _check_root_cellars(by_class, by_label, by_tag)
    _check_ferment_barrels(by_class, by_label, by_tag)
    _check_scavenge_points(by_class, by_label, by_tag)
    _check_loot_refresh_points(by_class, by_label, by_tag)
    _check_defense_traps(by_class, by_label, by_tag)
    _check_storage_chests(by_class, by_label, by_tag)
    _check_wandering_traders(by_class, by_label, by_tag)
    _check_companion_dog(by_class, by_label, by_tag)
    _check_airdrop_event(by_class, by_label, by_tag)
    _check_distress_signal(by_class, by_label, by_tag)
    _check_motorcycles(by_class, by_label, by_tag)
    _check_camp_fast_travel_sign(by_class, by_label, by_tag)
    _check_radiation_zones(by_class, by_label, by_tag)
    _check_power_facilities(by_class, by_label, by_tag)
    _check_candle_stands(by_class, by_label, by_tag)
    _check_tanning_racks(by_class, by_label, by_tag)
    _check_wind_turbines(by_class, by_label, by_tag)
    _check_kilns(by_class, by_label, by_tag)
    _check_smokehouses(by_class, by_label, by_tag)
    _check_looms(by_class, by_label, by_tag)
    _check_fish_traps(by_class, by_label, by_tag)
    _check_salt_pans(by_class, by_label, by_tag)
    _check_water_tanks(by_class, by_label, by_tag)
    _check_cheese_presses(by_class, by_label, by_tag)
    _check_glassworks(by_class, by_label, by_tag)
    _check_scarecrows(by_class, by_label, by_tag)
    _check_mills(by_class, by_label, by_tag)
    _check_oil_presses(by_class, by_label, by_tag)
    _check_potteries(by_class, by_label, by_tag)
    _check_clay_pots(by_class, by_label, by_tag)
    _check_silkworm_racks(by_class, by_label, by_tag)
    _check_dye_vats(by_class, by_label, by_tag)
    _check_stills(by_class, by_label, by_tag)
    _check_navmesh(by_class)
    _check_mobile_budget(by_class, actors)
    _summary()


def _check_gameplay(by_class, by_label, by_tag, world):
    starts = by_class.get("PlayerStart", [])
    check(len(starts) >= 1,
          "PlayerStart x%d" % len(starts),
          "缺 PlayerStart，玩家无处出生")
    if len(starts) > 1:
        report("WARN", "PlayerStart 有 %d 个，出生点可能随机" % len(starts))

    # 重生点口径校验：带 LD_PlayerStart tag 的 PlayerStart 存在（运行时
    # 兜底依据；缺 tag 只 WARN，因 C++ 默认重生点仍同坐标），且其坐标与
    # 脚本常量一致（漂移 FAIL：死亡重生默认点会与出生点脱节）。
    tagged_starts = [a for a in by_tag.get("LD_PlayerStart", [])
                     if actor_class_name(a) == "PlayerStart"]
    check(len(tagged_starts) >= 1,
          "PlayerStart 带 LD_PlayerStart tag x%d" % len(tagged_starts),
          "PlayerStart 缺 LD_PlayerStart tag：CampRespawnLocation 设为 "
          "ZeroVector 时运行时兜底找不到出生点（默认重生点不受影响）",
          warn_only=True)
    reference_start = tagged_starts[0] if tagged_starts else (
        starts[0] if starts else None)
    if reference_start is not None:
        expected_loc = EXPECTED["player_start_location"]
        try:
            actual_loc = reference_start.get_actor_location()
            delta = max(abs(actual_loc.x - expected_loc[0]),
                        abs(actual_loc.y - expected_loc[1]),
                        abs(actual_loc.z - expected_loc[2]))
            check(delta <= EXPECTED["player_start_tolerance_cm"],
                  "PlayerStart 坐标 (%.0f, %.0f, %.0f) 与脚本常量一致"
                  "（死亡重生点同口径）"
                  % (actual_loc.x, actual_loc.y, actual_loc.z),
                  "PlayerStart 坐标 (%.0f, %.0f, %.0f) 与期望 %s 不一致："
                  "死亡重生默认点将与出生点脱节。同步改两个生成脚本的 "
                  "PLAYER_START_LOCATION、本脚本 EXPECTED 与 C++ "
                  "ALDGameMode.CampRespawnLocation 默认值，或把 "
                  "CampRespawnLocation 设 ZeroVector 跟随 PlayerStart"
                  % (actual_loc.x, actual_loc.y, actual_loc.z, expected_loc))
        except Exception as exc:  # noqa: BLE001 - 读不到按 WARN 不误报
            report("WARN", "PlayerStart 坐标读取失败（手动核对）: %s" % exc)

    infected = by_class.get("LDInfectedCharacter", [])
    spawn_tags = by_tag.get("LD_InfectedSpawn", [])
    check(len(infected) >= EXPECTED["infected_min"],
          "感染者 ALDInfectedCharacter x%d" % len(infected),
          "感染者只有 %d 个（期望 >=%d）；若为 0 多半是 C++ 未编译、"
          "生成时类加载失败，只留了标记" % (len(infected),
                                           EXPECTED["infected_min"]))
    check(len(spawn_tags) >= EXPECTED["infected_min"],
          "刷怪点 Tag LD_InfectedSpawn x%d" % len(spawn_tags),
          "刷怪点 Tag 只有 %d 个" % len(spawn_tags), warn_only=True)

    gatherables = by_class.get("LDGatherable", [])
    check(len(gatherables) >= EXPECTED["gatherable_min"],
          "采集节点 ALDGatherable x%d" % len(gatherables),
          "采集节点只有 %d 个（期望 >=%d）" % (len(gatherables),
                                              EXPECTED["gatherable_min"]))
    for resource, minimum in EXPECTED["gather_by_resource"].items():
        count = len(by_tag.get("LD_Gather_" + resource, []))
        check(count >= minimum,
              "采集 %s x%d" % (resource, count),
              "采集 %s 只有 %d 个（期望 >=%d）" % (resource, count, minimum),
              warn_only=True)

    cycles = by_class.get("LDDayNightCycle", [])
    if check(len(cycles) >= 1, "昼夜循环 ALDDayNightCycle x%d" % len(cycles),
             "缺 ALDDayNightCycle，昼夜不会推进"):
        dn = cycles[0]
        for prop, display in (("sun", "Sun 太阳引用"), ("sky", "Sky 天空光引用")):
            try:
                ref = dn.get_editor_property(prop)
            except Exception:  # noqa: BLE001
                ref = None
            check(ref is not None,
                  "昼夜循环 %s 已接: %s" % (display, actor_label(ref) if ref else ""),
                  "昼夜循环 %s 为空，运行时太阳/天空光不动" % display)

    # GameMode 覆盖（读不到按 WARN，不误报）
    game_mode_name = ""
    try:
        settings = world.get_world_settings()
        game_mode_cls = settings.get_editor_property("default_game_mode")
        if game_mode_cls is not None:
            game_mode_name = game_mode_cls.get_name()
    except Exception as exc:  # noqa: BLE001
        report("WARN", "读取 World Settings GameMode 失败（手动核对）: %s" % exc)
    if game_mode_name:
        check("LDGameMode" in game_mode_name,
              "World Settings GameMode = %s" % game_mode_name,
              "World Settings GameMode = %s，不是 LDGameMode，"
              "主角/重生/存档入口不对" % game_mode_name)
    else:
        report("WARN", "World Settings 未设 GameMode 覆盖：请手动选 LDGameMode，"
                       "或确认 Project Settings 默认 GameMode 已是它")


def _read_prop(obj, prop):
    """容错读编辑器属性：返回 (是否读到, 值)，读不到不误报。"""
    try:
        return True, obj.get_editor_property(prop)
    except Exception:  # noqa: BLE001
        return False, None


def _pick_atmosphere(candidates, managed_tag, label, by_label):
    """认领后期/雾 Actor：managed tag 优先，其次同 label，再其次
    同类第一个（与 create_main_level.py 的挑选口径一致）。"""
    for actor in candidates:
        if managed_tag in actor_tags(actor):
            return actor
    labelled = by_label.get(label)
    if labelled is not None and labelled in candidates:
        return labelled
    return candidates[0] if candidates else None


def _check_atmosphere(by_class, by_label, by_tag):
    """
    末世后期/尘霾数值校验（只读）。存在性已由 _check_lighting 的
    类计数 FAIL 把关（缺后期/雾默认档调色不成立）；本函数查数值：
    一律 WARN 不 FAIL——手调数值合法、营地现值与新表有已知差异
    （暗角/颗粒）、属性名未经编辑器实跑确认，读不到/漂移只提醒
    人工核对，不判关卡不合格。区间见 EXPECTED["atmosphere"]。
    """
    spec = EXPECTED["atmosphere"]
    # --- 后处理体积：Unbound/饱和/暗角/Bloom/颗粒/色温 ---
    ppvs = by_class.get("PostProcessVolume", [])
    if len(ppvs) > 1:
        report("WARN", "PostProcessVolume 有 %d 个 %s：多体积按 "
               "Priority 叠加调色，建议只留一个全局体积"
               % (len(ppvs), [actor_label(a) for a in ppvs]))
    ppv = _pick_atmosphere(ppvs, spec["post_process_tag"],
                           spec["post_process_label"], by_label)
    if ppv is not None:
        ok, unbound = _read_prop(ppv, "unbound")
        if not ok:
            report("WARN", "后处理 %s 的 unbound 读不到，请在细节面板"
                   "核对已勾 Unbound（全局调色）" % actor_label(ppv))
        elif not unbound:
            report("WARN", "后处理 %s 不是 Unbound：全局压饱和/灰黄"
                   "只在盒内生效、盒外仍鲜艳；确认局部调色意图或勾 "
                   "Unbound" % actor_label(ppv))
        else:
            report("PASS", "后处理 %s 为 Unbound 全局体积"
                   % actor_label(ppv))
        ok, settings = _read_prop(ppv, "settings")
        if not ok or settings is None:
            report("WARN", "后处理 %s 的 settings 读不到，饱和/暗角/"
                   "Bloom/颗粒数值未校验（手动核对饱和约 0.7）"
                   % actor_label(ppv))
        else:
            _check_post_process_values(settings, spec)
    # --- 尘霾雾：密度/雾色灰黄 ---
    fogs = by_class.get("ExponentialHeightFog", [])
    if len(fogs) > 1:
        report("WARN", "ExponentialHeightFog 有 %d 个 %s：多雾叠加"
               "变浓，建议只留一个"
               % (len(fogs), [actor_label(a) for a in fogs]))
    fog = _pick_atmosphere(fogs, spec["dust_fog_tag"],
                           spec["dust_fog_label"], by_label)
    if fog is None:
        return
    comp_cls = getattr(unreal, "ExponentialHeightFogComponent", None)
    comp = None
    if comp_cls is not None:
        try:
            comp = fog.get_component_by_class(comp_cls)
        except Exception:  # noqa: BLE001
            comp = None
    if comp is None:
        report("WARN", "尘霾雾 %s 拿不到雾组件，密度/雾色未校验"
               % actor_label(fog))
        return
    lo, hi = spec["fog_density_range"]
    ok, density = _read_prop(comp, "fog_density")
    if not ok or density is None:
        report("WARN", "尘霾雾密度读不到，请手动核对约 0.0040"
               "（低密度尘霾）")
    elif lo <= float(density) <= hi:
        report("PASS", "尘霾雾密度 %.4f 在低密度区间 %.4f~%.4f"
               % (float(density), lo, hi))
    else:
        report("WARN", "尘霾雾密度 %.4f 不在区间 %.4f~%.4f：过低"
               "尘霾不成立、过高近景发糊（期望约 0.0040，手调确认"
               "意图即可）" % (float(density), lo, hi))
    ok, color = _read_prop(comp, "fog_inscattering_color")
    if not ok or color is None:
        report("WARN", "尘霾雾内散射色读不到，请手动核对为灰黄"
               "（约 0.48,0.44,0.35，不是引擎默认蓝灰）")
    else:
        try:
            r, g, b = float(color.r), float(color.g), float(color.b)
        except Exception:  # noqa: BLE001
            report("WARN", "尘霾雾内散射色 %r 解析不了，手动核对灰黄"
                   % (color,))
        else:
            # 灰黄判据：红>=绿>=蓝（容差 0.03）；蓝最高是默认蓝灰雾
            if r + 0.03 >= g and g + 0.03 >= b and r > b:
                report("PASS", "尘霾雾色灰黄 (%.2f, %.2f, %.2f)"
                       % (r, g, b))
            else:
                report("WARN", "尘霾雾色 (%.2f, %.2f, %.2f) 不是灰黄"
                       "（红>=绿>=蓝）：疑似引擎默认蓝灰，末世尘霾"
                       "不成立，期望约 (0.48, 0.44, 0.35)" % (r, g, b))


def _check_post_process_values(settings, spec):
    """后期数值逐项 WARN 校验（口径见 _check_atmosphere）。"""
    # 饱和：override 开且 x 在区间内才算全局压饱和成立
    lo, hi = spec["saturation_range"]
    ok_flag, override_sat = _read_prop(
        settings, "override_color_saturation")
    ok_val, saturation = _read_prop(settings, "color_saturation")
    if not ok_val or saturation is None:
        report("WARN", "后期饱和值读不到，手动核对约 0.70")
    else:
        try:
            sat_x = float(saturation.x)
        except Exception:  # noqa: BLE001
            sat_x = None
        if sat_x is None:
            report("WARN", "后期饱和值 %r 解析不了，手动核对约 0.70"
                   % (saturation,))
        elif ok_flag and not override_sat:
            report("WARN", "后期饱和 override 未开（值 %.2f 不生效）："
                   "全局压饱和不成立，画面靠材质单侧压饱和；勾 "
                   "Color Saturation override 并设约 0.70" % sat_x)
        elif lo <= sat_x <= hi:
            report("PASS", "后期全局饱和 %.2f 在区间 %.2f~%.2f"
                   "（默认档低饱和可见）" % (sat_x, lo, hi))
        else:
            report("WARN", "后期全局饱和 %.2f 不在区间 %.2f~%.2f："
                   "过高鲜艳网游色、过低近黑白（期望约 0.70）"
                   % (sat_x, lo, hi))
    # 暗角/Bloom/颗粒/色温：只在 override 开时查值，未开不报
    # （未开=走引擎默认，暗角/Bloom 默认克制、颗粒默认关）
    for prop, display, limit in (
            ("vignette_intensity", "暗角", spec["vignette_max"]),
            ("bloom_intensity", "Bloom 强度",
             spec["bloom_intensity_max"])):
        ok_flag, override = _read_prop(settings, "override_" + prop)
        ok_val, value = _read_prop(settings, prop)
        if ok_flag and override and ok_val and value is not None:
            if float(value) <= limit:
                report("PASS", "后期%s %.2f 克制（<=%.2f）"
                       % (display, float(value), limit))
            else:
                report("WARN", "后期%s %.2f 偏强（>%.2f）：手机小屏"
                       "易糊/压暗，建议回调（新表暗角 0.25/Bloom "
                       "0.30）" % (display, float(value), limit))
    ok_flag, override_grain = _read_prop(
        settings, "override_film_grain_intensity")
    ok_val, grain = _read_prop(settings, "film_grain_intensity")
    if ok_flag and override_grain and ok_val and grain is not None:
        if float(grain) <= spec["film_grain_warn_above"]:
            report("PASS", "后期胶片颗粒 %.2f（关/近关，保手机性能）"
                   % float(grain))
        else:
            report("WARN", "后期胶片颗粒 %.2f 开着：逐像素噪声吃"
                   "手机性能，新口径默认关（营地现值 0.16 是旧口径，"
                   "均衡档想留颗粒感确认帧率/发烫可接受）"
                   % float(grain))
    ok_flag, override_temp = _read_prop(settings, "override_white_temp")
    ok_val, temp = _read_prop(settings, "white_temp")
    if ok_flag and override_temp and ok_val and temp is not None:
        lo, hi = spec["white_temp_range"]
        if lo <= float(temp) <= hi:
            report("PASS", "后期色温 %.0fK 在灰黄区间 %.0f~%.0f"
                   % (float(temp), lo, hi))
        else:
            report("WARN", "后期色温 %.0fK 不在区间 %.0f~%.0f，"
                   "手动核对灰黄方向（期望约 6000K）"
                   % (float(temp), lo, hi))


def _check_lighting(by_class, by_label, by_tag):
    for cls_name, display in (
            ("DirectionalLight", "太阳 DirectionalLight"),
            ("SkyLight", "天空光 SkyLight"),
            ("SkyAtmosphere", "大气 SkyAtmosphere"),
            ("ExponentialHeightFog", "尘霾雾 ExponentialHeightFog"),
            ("PostProcessVolume", "后处理体积（低饱和末世色调）")):
        count = len(by_class.get(cls_name, []))
        check(count >= 1, "%s x%d" % (display, count), "缺 %s" % display)
    # 后期/尘霾数值口径（存在性上方 FAIL、数值漂移 WARN，见函数头）
    _check_atmosphere(by_class, by_label, by_tag)
    for label, display in (("LD_CampfireLight", "篝火暖光"),
                           ("LD_SparkLight", "断线电火花光")):
        check(label in by_label, "%s %s 存在" % (display, label),
              "缺 %s（%s）" % (display, label), warn_only=True)

    # 投阴影的动态光数量（手机预算：只许太阳）
    shadow_movable = []
    light_classes = ("DirectionalLight", "PointLight", "SpotLight", "SkyLight")
    for cls_name in light_classes:
        for actor in by_class.get(cls_name, []):
            comp = None
            for comp_cls in (unreal.DirectionalLightComponent,
                             unreal.PointLightComponent,
                             unreal.SpotLightComponent,
                             unreal.SkyLightComponent):
                comp = actor.get_component_by_class(comp_cls)
                if comp is not None:
                    break
            if comp is None:
                continue
            try:
                mobility = str(comp.get_editor_property("mobility"))
                casts = bool(comp.get_editor_property("cast_shadows"))
            except Exception:  # noqa: BLE001
                continue
            if casts and "MOVABLE" in mobility.upper():
                shadow_movable.append(actor_label(actor))
    check(len(shadow_movable) <= EXPECTED["shadow_dynamic_lights_warn"],
          "投阴影动态光 %d 盏: %s" % (len(shadow_movable), shadow_movable),
          "投阴影动态光 %d 盏 %s，超手机预算（只许太阳，"
          "篝火/火花/油灯应关阴影）" % (len(shadow_movable), shadow_movable),
          warn_only=True)


def _check_scenery(by_label):
    labels = list(by_label.keys())

    def count_prefix(prefix):
        return sum(1 for lb in labels if lb.startswith(prefix))

    check("LD_Ground" in by_label, "地面 LD_Ground 存在", "缺地面 LD_Ground")
    for prefix, display in (("LD_Tent_", "帐篷"), ("LD_Cabin_", "木屋"),
                            ("LD_RV_", "房车"), ("LD_Tower_", "瞭望塔"),
                            ("LD_Fence_", "营地围墙"),
                            ("LD_Campfire_", "篝火"),
                            ("LD_Overpass_", "倒塌高架"),
                            ("LD_RadioTower_", "电台塔地标"),
                            ("LD_PowerPole_", "电线杆")):
        count = count_prefix(prefix)
        check(count >= 1, "%s部件 x%d" % (display, count),
              "缺%s（标签前缀 %s）" % (display, prefix), warn_only=True)
    ruin_ids = set()
    for lb in labels:
        if lb.startswith("LD_Ruin0"):
            ruin_ids.add(lb.split("_")[1])
    check(len(ruin_ids) >= EXPECTED["ruins_min"],
          "废墟建筑 x%d (%s)" % (len(ruin_ids), sorted(ruin_ids)),
          "废墟只有 %d 栋（期望 >=%d）" % (len(ruin_ids),
                                          EXPECTED["ruins_min"]),
          warn_only=True)
    car_ids = set(lb.split("_")[2] for lb in labels
                  if lb.startswith("LD_WreckCar_") and len(lb.split("_")) > 2)
    check(len(car_ids) >= EXPECTED["wreck_cars_min"],
          "废弃车辆 x%d" % len(car_ids),
          "废弃车辆只有 %d 辆（期望 >=%d）" % (len(car_ids),
                                              EXPECTED["wreck_cars_min"]),
          warn_only=True)
    billboards = [lb for lb in labels if "Billboard" in lb
                  and not lb.endswith(("_Pole-1", "_Pole1", "_ArtRed",
                                       "_ArtWhite", "_RustEdge", "_Marker"))]
    check(len(billboards) >= 2, "广告牌 x%d (%s)" % (len(billboards), billboards),
          "广告牌只有 %d 块（期望 >=2）" % len(billboards), warn_only=True)


def _check_scatter(by_label):
    for label, minimum in EXPECTED["ismc_min_instances"].items():
        actor = by_label.get(label)
        if actor is None:
            report("FAIL", "缺散布 ISMC: %s" % label)
            continue
        comp = actor.get_component_by_class(
            unreal.InstancedStaticMeshComponent)
        if comp is None:
            report("FAIL", "%s 上没有 InstancedStaticMeshComponent" % label)
            continue
        try:
            count = comp.get_instance_count()
        except Exception as exc:  # noqa: BLE001
            report("WARN", "%s 实例数读取失败: %s" % (label, exc))
            continue
        check(count >= minimum,
              "%s 实例 x%d" % (label, count),
              "%s 实例只有 %d（期望 >=%d）" % (label, count, minimum),
              warn_only=True)


def _check_story_and_fx(by_tag, by_label):
    for tag in EXPECTED["story_types"]:
        count = len(by_tag.get(tag, []))
        check(count >= 1, "剧情碎片 %s x%d" % (tag, count),
              "缺剧情碎片埋点 %s（与 Docs/Story.md 环境叙事清单对应）" % tag)
    for tag in EXPECTED["fx_tags"]:
        count = len(by_tag.get(tag, []))
        check(count >= 1, "氛围占位 %s x%d" % (tag, count),
              "缺氛围占位标记 %s" % tag, warn_only=True)
    crows = len(by_tag.get("LD_AmbientCrow", []))
    check(crows >= 3, "乌鸦占位 x%d" % crows,
          "乌鸦占位只有 %d 只" % crows, warn_only=True)


def _check_story_actors(by_class, by_label, by_tag):
    """
    终局/章节/抗体/八区到达触发器、七区据点、NPC、篝火点齐全性与
    TargetChapter / LocationTag / ZoneId 唯一性（只读）。
    缺失/重复/TargetChapter、LocationTag 或 ZoneId 填错一律 FAIL：
    这些直接决定章节推进、抗体线、任务 Reach 目标、三结局判定、
    zones_cleared 与 camp_population 能不能涨，缺了不是小瑕疵。
    占位标记（LD_PlaceholderMarker）算「位置已留」但不算真类就位：
    终局/章节/抗体/到达/据点/NPC 只有标记时 FAIL 并说明补法（NPC 标记
    不向人口登记簿注册，camp_population 永不封口）；篝火标记是当前
    阶段的预期形态（篝火类未编译），齐全即 PASS 另打 WARN。
    据点另校验波次/预置配置与摆放表一致（读不到属性 WARN 不崩）、
    预置区盒内预置怪达目标数（医院 3 只/沉陷街区 2 只：空盒硬性
    不可清剿 FAIL，少于目标但非空 WARN）、刷怪导演真类恰好 1 个
    （create_main_level.py 已幂等补放，缺失/只有占位标记/重复
    一律 FAIL：波次五区无人注册永不封口，不再是 WARN）。NPC 另
    校验真类 npc_id 齐全唯一（读不到 WARN
    并退回 label/tag 推断）。
    """
    placeholder_tag = EXPECTED["placeholder_tag"]

    # --- CH6 终局触发器：真类恰好 1 个 ---
    finales = by_class.get(EXPECTED["finale_class"], [])
    finale_markers = [a for a in by_tag.get("LD_FinaleTrigger", [])
                      if actor_class_name(a) != EXPECTED["finale_class"]]
    if len(finales) == 1:
        check(True, "终局触发器 ALDFinaleTrigger x1 (%s)"
              % actor_label(finales[0]), "")
    elif len(finales) > 1:
        check(False, "", "终局触发器有 %d 个（应恰好 1 个），"
              "多放会重复弹抉择面板/重复判定，请删多余的: %s"
              % (len(finales), [actor_label(a) for a in finales]))
    elif finale_markers:
        check(False, "", "终局触发器只有占位标记 %s，真类未就位："
              "先编译 C++，再跑 create_main_level.py（LEVEL_PATH 指向"
              "本关卡）自动替换标记，或手工摆 ALDFinaleTrigger"
              % [actor_label(a) for a in finale_markers])
    else:
        check(False, "", "缺终局触发器 ALDFinaleTrigger（CH6 终局点，"
              "应摆 ZONE_CORE 观测站深处）：跑 create_main_level.py "
              "补齐摆放（LEVEL_PATH 指向本关卡）或手工摆放")

    # --- 章节触发器：真类 5 个，TargetChapter 恰为 {2,3,4,5,6} 各一 ---
    chapter_triggers = by_class.get(EXPECTED["chapter_class"], [])
    expected_chapters = EXPECTED["chapter_target_chapters"]
    chapter_to_actors = {}
    chapter_unreadable = []
    for actor in chapter_triggers:
        target_chapter = None
        try:
            raw_target = actor.get_editor_property("target_chapter")
            if raw_target is not None:
                target_chapter = int(raw_target)
        except Exception:  # noqa: BLE001 - 读不到退回 label/tag 推断
            target_chapter = None
        if not target_chapter:
            # 退路：label LD_ChapterTrigger_CH<n> 或唯一 tag 同名
            label = actor_label(actor)
            tags = actor_tags(actor)
            inferred = None
            for candidate in expected_chapters:
                marker_name = EXPECTED["chapter_label_prefix"] + str(candidate)
                if label == marker_name or marker_name in tags:
                    inferred = candidate
                    break
            if inferred is not None:
                target_chapter = inferred
                chapter_unreadable.append(label)
        chapter_to_actors.setdefault(target_chapter, []).append(actor)
    if chapter_unreadable:
        report("WARN", "章节触发器 TargetChapter 属性读不到、按 label/tag "
               "推断: %s（请在细节面板核对 TargetChapter 实填值）"
               % chapter_unreadable)
    for target_chapter in expected_chapters:
        actors = chapter_to_actors.get(target_chapter, [])
        marker_name = EXPECTED["chapter_label_prefix"] + str(target_chapter)
        if len(actors) == 1:
            check(True, "章节触发器 CH%d x1 (%s)"
                  % (target_chapter, actor_label(actors[0])), "")
        elif len(actors) > 1:
            check(False, "", "章节触发器 TargetChapter=%d 重复 %d 个 %s："
                  "章节推进会重复触发/互相覆盖，每章只留一个"
                  % (target_chapter, len(actors),
                     [actor_label(a) for a in actors]))
        else:
            found = {}
            for actor in by_tag.get(marker_name, []):
                found[id(actor)] = actor
            label_actor = by_label.get(marker_name)
            if label_actor is not None:
                found[id(label_actor)] = label_actor
            non_true = [a for a in found.values()
                        if actor_class_name(a) != EXPECTED["chapter_class"]]
            markers = [a for a in non_true
                       if placeholder_tag in actor_tags(a)]
            if markers:
                check(False, "", "章节触发器 CH%d 只有占位标记 %s，真类"
                      "未就位：先编译 C++，再跑 create_main_level.py"
                      "（LEVEL_PATH 指向本关卡 LD_Camp01）自动替换标记，"
                      "或手工摆 ALDChapterTrigger 并填 TargetChapter=%d"
                      % (target_chapter,
                         [actor_label(a) for a in markers], target_chapter))
            elif non_true:
                check(False, "", "章节触发器 CH%d 位置上是非真类 Actor %s"
                      "（不是 ALDChapterTrigger）：先编译 C++，再跑 "
                      "create_main_level.py（LEVEL_PATH 指向本关卡 "
                      "LD_Camp01）补齐/替换，或手工摆 ALDChapterTrigger "
                      "并填 TargetChapter=%d"
                      % (target_chapter,
                         [actor_label(a) for a in non_true], target_chapter))
            else:
                check(False, "", "缺章节触发器 CH%d（ALDChapterTrigger，"
                      "TargetChapter 填 %d，label/tag %s）：跑 "
                      "create_main_level.py 补齐摆放（LEVEL_PATH 指向本"
                      "关卡 LD_Camp01）或手工摆放"
                      % (target_chapter, target_chapter, marker_name))
    for target_chapter, actors in sorted(chapter_to_actors.items(),
                                         key=lambda item: str(item[0])):
        if target_chapter not in expected_chapters:
            check(False, "", "章节触发器 %s 的 TargetChapter=%r 不在口径 "
                  "%s 内：章节推进会错位/永不触发，请改对"
                  % ([actor_label(a) for a in actors], target_chapter,
                     expected_chapters))
    check(len(chapter_triggers) == len(expected_chapters),
          "章节触发器总数 x%d（CH2~CH6 各一）" % len(chapter_triggers),
          "章节触发器总数 %d（期望 %d，TargetChapter 恰为 %s 各一）"
          % (len(chapter_triggers), len(expected_chapters),
             expected_chapters))

    # --- CH4 抗体触发器：真类恰好 1 个 ---
    antibodies = by_class.get(EXPECTED["antibody_class"], [])
    if len(antibodies) == 1:
        check(True, "抗体触发器 ALDAntibodyTrigger x1 (%s)"
              % actor_label(antibodies[0]), "")
    elif len(antibodies) > 1:
        check(False, "", "抗体触发器有 %d 个（应恰好 1 个），多放会重复"
              "触发抗体线，请删多余的: %s"
              % (len(antibodies), [actor_label(a) for a in antibodies]))
    else:
        found = {}
        for actor in by_tag.get(EXPECTED["antibody_label"], []):
            found[id(actor)] = actor
        label_actor = by_label.get(EXPECTED["antibody_label"])
        if label_actor is not None:
            found[id(label_actor)] = label_actor
        non_true = [a for a in found.values()
                    if actor_class_name(a) != EXPECTED["antibody_class"]]
        markers = [a for a in non_true if placeholder_tag in actor_tags(a)]
        if markers:
            check(False, "", "抗体触发器只有占位标记 %s，真类未就位："
                  "先编译 C++，再跑 create_main_level.py（LEVEL_PATH "
                  "指向本关卡 LD_Camp01）自动替换标记，或手工摆 "
                  "ALDAntibodyTrigger"
                  % [actor_label(a) for a in markers])
        elif non_true:
            check(False, "", "抗体触发器位置上是非真类 Actor %s（不是 "
                  "ALDAntibodyTrigger）：先编译 C++，再跑 "
                  "create_main_level.py（LEVEL_PATH 指向本关卡 "
                  "LD_Camp01）补齐/替换，或手工摆 ALDAntibodyTrigger"
                  % [actor_label(a) for a in non_true])
        else:
            check(False, "", "缺抗体触发器 ALDAntibodyTrigger（CH4 抗体线，"
                  "label/tag %s）：跑 create_main_level.py 补齐摆放"
                  "（LEVEL_PATH 指向本关卡 LD_Camp01）或手工摆放"
                  % EXPECTED["antibody_label"])

    # --- 八区到达触发器：真类 8 个，LocationTag 八区齐全且唯一 ---
    # Reach 目标的唯一调用方：缺一区/LocationTag 填错，该区 Reach
    # 任务（主线+NPC 委托）永远推进不了；重复则同一次进区多报、
    # 区域提示与任务更新广播翻倍。故与章节/据点同口径一律 FAIL，
    # 只有占位标记同样 FAIL（标记不会上报到达）。
    reach_triggers = by_class.get(EXPECTED["reach_class"], [])
    expected_reach_zones = EXPECTED["reach_zone_ids"]
    reach_to_actors = {}
    reach_unreadable = []
    for actor in reach_triggers:
        location_tag = ""
        try:
            location_tag = str(actor.get_editor_property("location_tag"))
        except Exception:  # noqa: BLE001 - 读不到退回 label/tag 推断
            location_tag = ""
        if not location_tag or location_tag == "None":
            # 退路：label LD_ReachTrigger_ZONE_X 或唯一 tag 同名
            label = actor_label(actor)
            for candidate in expected_reach_zones:
                marker_name = EXPECTED["reach_label_prefix"] + candidate
                if label == marker_name or marker_name in actor_tags(actor):
                    location_tag = candidate
                    break
            if location_tag:
                reach_unreadable.append(label)
        reach_to_actors.setdefault(location_tag, []).append(actor)
    if reach_unreadable:
        report("WARN", "到达触发器 LocationTag 属性读不到/为空、按 "
               "label/tag 推断: %s（请在细节面板核对 LocationTag "
               "实填值，填错/为空该区 Reach 任务不推进）"
               % reach_unreadable)
    for zone_id in expected_reach_zones:
        actors = reach_to_actors.get(zone_id, [])
        marker_name = EXPECTED["reach_label_prefix"] + zone_id
        if len(actors) == 1:
            # bRepeatable 须为 false（同一次停留只报一次、离区重置）：
            # 读不到 WARN 不误报，改 true 是配置漂移 FAIL。
            repeatable = None
            try:
                repeatable = bool(actors[0].get_editor_property(
                    "b_repeatable"))
            except Exception:  # noqa: BLE001 - 读不到 WARN 不误报
                repeatable = None
            if repeatable:
                check(False, "", "到达触发器 %s 的 bRepeatable=true："
                      "区内每次 overlap 都上报、重复刷任务更新广播。"
                      "重跑 create_main_level.py（LEVEL_PATH 指向本"
                      "关卡）自动校正为 false，或在细节面板改对"
                      % marker_name)
            elif repeatable is None:
                check(True, "到达触发器 %s x1 (%s)"
                      % (zone_id, actor_label(actors[0])), "")
                report("WARN", "到达触发器 %s 的 bRepeatable 读不到，"
                       "请在细节面板核对为 false" % marker_name)
            else:
                check(True, "到达触发器 %s x1 (%s, bRepeatable=false)"
                      % (zone_id, actor_label(actors[0])), "")
        elif len(actors) > 1:
            check(False, "", "到达触发器 LocationTag %s 重复 %d 个 %s："
                  "同一次进区会多报到达，每区只留一个"
                  % (zone_id, len(actors),
                     [actor_label(a) for a in actors]))
        else:
            found = {}
            for actor in by_tag.get(marker_name, []):
                found[id(actor)] = actor
            label_actor = by_label.get(marker_name)
            if label_actor is not None:
                found[id(label_actor)] = label_actor
            non_true = [a for a in found.values()
                        if actor_class_name(a) != EXPECTED["reach_class"]]
            markers = [a for a in non_true
                       if placeholder_tag in actor_tags(a)]
            if markers:
                check(False, "", "到达触发器 %s 只有占位标记 %s，真类"
                      "未就位：标记不会上报到达，该区 Reach 任务推进"
                      "不了。先编译 C++，再跑 create_main_level.py"
                      "（LEVEL_PATH 指向本关卡 LD_Camp01）自动替换"
                      "标记，或手工摆 ALDReachTrigger 并填 "
                      "LocationTag=%s"
                      % (zone_id, [actor_label(a) for a in markers],
                         zone_id))
            elif non_true:
                check(False, "", "到达触发器 %s 位置上是非真类 Actor "
                      "%s（不是 ALDReachTrigger）：该区 Reach 任务"
                      "推进不了。先编译 C++，再跑 create_main_level.py"
                      "（LEVEL_PATH 指向本关卡 LD_Camp01）补齐/替换，"
                      "或手工摆 ALDReachTrigger 并填 LocationTag=%s"
                      % (zone_id, [actor_label(a) for a in non_true],
                         zone_id))
            else:
                check(False, "", "缺到达触发器 %s（ALDReachTrigger，"
                      "LocationTag 填 %s，label/tag %s）：该区 Reach "
                      "任务永远推进不了。跑 create_main_level.py 补齐"
                      "摆放（LEVEL_PATH 指向本关卡 LD_Camp01）或手工"
                      "摆放" % (zone_id, zone_id, marker_name))
    for location_tag, actors in sorted(reach_to_actors.items()):
        if location_tag not in expected_reach_zones:
            check(False, "", "到达触发器 %s 的 LocationTag=%r 不在八区"
                  "口径 %s 内：与任何 Reach 目标都对不上、永不推进"
                  "任务，请改对"
                  % ([actor_label(a) for a in actors], location_tag,
                     expected_reach_zones))
    check(len(reach_triggers) == len(expected_reach_zones),
          "到达触发器总数 x%d（八区各一）" % len(reach_triggers),
          "到达触发器总数 %d（期望 %d，LocationTag 恰为 %s 各一）"
          % (len(reach_triggers), len(expected_reach_zones),
             expected_reach_zones))

    # --- 七区据点：真类 7 个，ZoneId 齐全且唯一 ---
    strongholds = by_class.get(EXPECTED["stronghold_class"], [])
    expected_zones = EXPECTED["stronghold_zone_ids"]
    zone_to_actors = {}
    unreadable = []
    for actor in strongholds:
        zone_id = ""
        try:
            zone_id = str(actor.get_editor_property("zone_id"))
        except Exception:  # noqa: BLE001 - 读不到退回 label/tag 推断
            zone_id = ""
        if not zone_id or zone_id == "None":
            # 退路：label LD_Stronghold_ZONE_X 或唯一 tag 同名
            label = actor_label(actor)
            for candidate in expected_zones:
                if label == "LD_Stronghold_" + candidate or \
                        ("LD_Stronghold_" + candidate) in actor_tags(actor):
                    zone_id = candidate
                    break
            if zone_id:
                unreadable.append(label)
        zone_to_actors.setdefault(zone_id, []).append(actor)
    if unreadable:
        report("WARN", "据点 ZoneId 属性读不到、按 label/tag 推断: %s"
               "（请在细节面板核对 ZoneId 实填值）" % unreadable)
    for zone_id in expected_zones:
        actors = zone_to_actors.get(zone_id, [])
        if len(actors) == 1:
            check(True, "据点 %s x1 (%s)" % (zone_id, actor_label(actors[0])), "")
        elif len(actors) > 1:
            check(False, "", "据点 ZoneId %s 重复 %d 个 %s：清剿计数会"
                  "互相干扰（先清完的写 zones_cleared，后一个被判已清剿"
                  "抑制刷怪），每区只留一个"
                  % (zone_id, len(actors),
                     [actor_label(a) for a in actors]))
        else:
            markers = [a for a in by_tag.get("LD_Stronghold_" + zone_id, [])
                       if actor_class_name(a) != EXPECTED["stronghold_class"]]
            if markers:
                check(False, "", "据点 %s 只有占位标记 %s，真类未就位："
                      "先编译 C++ 再跑 create_main_level.py 自动替换"
                      % (zone_id, [actor_label(a) for a in markers]))
            else:
                check(False, "", "缺据点 %s（ALDZoneStronghold，ZoneId "
                      "填 %s）：跑 create_main_level.py 补齐摆放"
                      "（LEVEL_PATH 指向本关卡）或手工摆放"
                      % (zone_id, zone_id))
    for zone_id, actors in sorted(zone_to_actors.items()):
        if zone_id not in expected_zones:
            check(False, "", "据点 %s 的 ZoneId=%r 不在七区口径内 %s："
                  "MarkZoneCleared 会拒绝、清剿不计数，请改对"
                  % ([actor_label(a) for a in actors], zone_id,
                     expected_zones))
    check(len(strongholds) == len(expected_zones),
          "据点总数 x%d（七区各一）" % len(strongholds),
          "据点总数 %d（期望 %d，七区各一）"
          % (len(strongholds), len(expected_zones)))

    # --- 七区据点波次/预置配置与摆放表一致（容错读属性） ---
    # 配置漂移的后果：波次区被改成预置口径且盒内无怪=硬性不可
    # 清剿；Expected 被改大=导演刷不满永不封口；(False, 0)=导演
    # 不注册又不自动封口。故不一致 FAIL，读不到属性 WARN 不崩。
    wave_config = EXPECTED["stronghold_wave_config"]
    infected_actors = by_class.get("LDInfectedCharacter", [])
    bounds_half = EXPECTED["stronghold_bounds_half_cm"]
    for zone_id in expected_zones:
        actors = zone_to_actors.get(zone_id, [])
        if len(actors) != 1:
            continue  # 缺失/重复已在上方 FAIL，配置无从校验
        actor = actors[0]
        expected_auto_seal, expected_count = wave_config[zone_id]
        actual_auto_seal = None
        actual_count = None
        try:
            actual_auto_seal = bool(actor.get_editor_property(
                "b_auto_seal_on_begin_play"))
        except Exception:  # noqa: BLE001 - 读不到 WARN 不误报
            actual_auto_seal = None
        try:
            actual_count = int(actor.get_editor_property(
                "expected_infected_count"))
        except Exception:  # noqa: BLE001
            actual_count = None
        mode_text = ("预置怪口径" if expected_auto_seal
                     else "波次口径 Expected=%d" % expected_count)
        if actual_auto_seal is None or actual_count is None:
            report("WARN", "据点 %s 波次配置属性读不到（bAutoSeal=%r, "
                   "Expected=%r），请在细节面板核对期望 %s"
                   "（b_auto_seal_on_begin_play=%s, "
                   "expected_infected_count=%d）"
                   % (zone_id, actual_auto_seal, actual_count, mode_text,
                      expected_auto_seal, expected_count))
        elif actual_auto_seal == expected_auto_seal \
                and actual_count == expected_count:
            check(True, "据点 %s 波次配置一致（%s）" % (zone_id, mode_text), "")
        else:
            extra = ""
            if not actual_auto_seal and actual_count == 0:
                extra = "；且 (False, 0) 是 SpawnDirector 不注册、又不" \
                        "自动封口的不可清剿组合"
            check(False, "", "据点 %s 波次配置漂移：实际 "
                  "b_auto_seal_on_begin_play=%s, "
                  "expected_infected_count=%d，期望 %s"
                  "（b_auto_seal_on_begin_play=%s, "
                  "expected_infected_count=%d）%s。重跑 "
                  "create_main_level.py（LEVEL_PATH 指向本关卡）"
                  "自动校正，或在细节面板改对"
                  % (zone_id, actual_auto_seal, actual_count, mode_text,
                     expected_auto_seal, expected_count, extra))
        # 盒内预置感染者数（XY 近似，盒半长取 C++ 默认 1500cm）：
        # 预置区空盒=封口但注册总数 0、导演又不注册，硬性不可清剿；
        # 波次区预置怪计入 Expected 配额，报数供核对还差几次注册。
        try:
            center = actor.get_actor_location()
            preplaced = sum(
                1 for inf in infected_actors
                if abs(inf.get_actor_location().x - center.x) <= bounds_half
                and abs(inf.get_actor_location().y - center.y) <= bounds_half)
        except Exception as exc:  # noqa: BLE001 - 读不到位置 WARN
            report("WARN", "据点 %s 盒内预置怪数统计失败（手动核对）: %s"
                   % (zone_id, exc))
            continue
        if expected_auto_seal:
            preplaced_min = EXPECTED["preplaced_infected_min"].get(
                zone_id, 1)
            if preplaced >= preplaced_min:
                check(True, "据点 %s 预置区盒内预置感染者 x%d"
                      "（目标 >=%d，杀完即清剿）"
                      % (zone_id, preplaced, preplaced_min), "")
            elif preplaced > 0:
                report("WARN", "据点 %s 预置区盒内预置感染者 x%d，"
                       "少于目标 %d 只（非空仍可清剿，但未达摆放表"
                       "口径）：重跑 create_main_level.py（LEVEL_PATH "
                       "指向本关卡）按缺口补齐，或手工往盒内补怪"
                       % (zone_id, preplaced, preplaced_min))
            else:
                check(False, "", "据点 %s 是预置怪口径但盒内预置"
                      "感染者 x0（目标 %d 只）：BeginPlay 封口后注册"
                      "总数 0、SpawnDirector 不往已封口据点注册，"
                      "该区硬性不可清剿。先编译 C++（占位标记不算"
                      "预置怪），再跑 create_main_level.py"
                      "（LEVEL_PATH 指向本关卡）按缺口补齐，或手工"
                      "往盒内摆预置怪" % (zone_id, preplaced_min))
        else:
            check(True, "据点 %s 波次区盒内预置感染者 x%d（计入 "
                  "Expected=%d 配额，导演还需注册 %d 只才封口）"
                  % (zone_id, preplaced, expected_count,
                     max(0, expected_count - preplaced)), "")

    # --- 刷怪导演：真类恰好 1 个（缺失/占位/重复 FAIL） ---
    # create_main_level.py 已幂等补放/认领导演，缺失说明没跑摆放
    # 脚本或被删：波次五区（FOREST 6/RIVER 7/FACTORY 8/STATION 10/
    # CORE 12）无人把环带刷怪注册进据点、永不封口，与终局/据点
    # 缺失同级，故由 WARN 升 FAIL；重复则双份刷怪上限/注册干扰。
    directors = by_class.get(EXPECTED["spawn_director_class"], [])
    wave_zones_text = "/".join(
        "%s %d" % (zone_id, wave_config[zone_id][1])
        for zone_id in expected_zones if not wave_config[zone_id][0])
    if len(directors) == 1:
        check(True, "刷怪导演 ALDSpawnDirector x1 (%s，波次区 %s "
              "靠它注册封口)" % (actor_label(directors[0]),
                                 wave_zones_text), "")
    elif len(directors) > 1:
        check(False, "", "刷怪导演 ALDSpawnDirector 有 %d 个 %s"
              "（应恰好 1 个）：会各刷一份上限、波次注册互相干扰，"
              "请手工只留一个" % (len(directors),
              [actor_label(a) for a in directors]))
    else:
        found = {}
        for actor in by_tag.get(EXPECTED["spawn_director_tag"], []):
            found[id(actor)] = actor
        label_actor = by_label.get(EXPECTED["spawn_director_label"])
        if label_actor is not None:
            found[id(label_actor)] = label_actor
        non_true = [a for a in found.values()
                    if actor_class_name(a)
                    != EXPECTED["spawn_director_class"]]
        markers = [a for a in non_true
                   if placeholder_tag in actor_tags(a)]
        if markers:
            check(False, "", "刷怪导演只有占位标记 %s，真类未就位："
                  "标记不会刷怪/注册，波次区（%s）永不封口。先编译 "
                  "C++，再跑 create_main_level.py（LEVEL_PATH 指向"
                  "本关卡）自动替换标记，或手工摆 ALDSpawnDirector"
                  % ([actor_label(a) for a in markers], wave_zones_text))
        elif non_true:
            check(False, "", "刷怪导演位置上是非真类 Actor %s（不是 "
                  "ALDSpawnDirector）：波次区（%s）无人注册永不封口。"
                  "删掉后跑 create_main_level.py（LEVEL_PATH 指向"
                  "本关卡）补齐，或手工摆 ALDSpawnDirector"
                  % ([actor_label(a) for a in non_true], wave_zones_text))
        else:
            check(False, "", "缺刷怪导演 ALDSpawnDirector（label/tag "
                  "%s）：波次区（%s）无人注册刷怪、永不封口，杀完"
                  "盒内预置怪也不会清剿。跑 create_main_level.py"
                  "（LEVEL_PATH 指向本关卡）补齐摆放，或手工摆放"
                  "（若导演在未加载的流式子关卡里，本校验看不到，"
                  "请确认后再忽略）"
                  % (EXPECTED["spawn_director_label"], wave_zones_text))

    # --- 核心五 NPC：真类恰好各 1 且 npc_id 齐全唯一 ---
    # 真类判定：类名 LDCampNpcCharacter，或站位上能读到 npc_id 属性
    # 的蓝图子类；只剩占位标记（LD_PlaceholderMarker）算真类未就位
    # FAIL——标记不向人口登记簿注册，camp_population 永不封口。
    # npc_id 读不到 WARN 并退回 label/tag 推断，不直接误报 FAIL。
    expected_npc_ids = EXPECTED["npc_ids"]
    npc_pool = {}
    for actor in by_class.get(EXPECTED["npc_class"], []):
        npc_pool[id(actor)] = actor
    for npc_id in expected_npc_ids:
        for actor in by_tag.get(npc_id, []):
            npc_pool[id(actor)] = actor
        label_actor = by_label.get("LD_NPC_" + npc_id)
        if label_actor is not None:
            npc_pool[id(label_actor)] = label_actor
    npc_id_to_actors = {}
    npc_unreadable = []
    for actor in npc_pool.values():
        npc_id_value = ""
        try:
            raw_npc_id = actor.get_editor_property("npc_id")
            if raw_npc_id is not None:
                npc_id_value = str(raw_npc_id)
        except Exception:  # noqa: BLE001 - 无 npc_id 属性=标记/手工 Actor
            npc_id_value = ""
        if npc_id_value and npc_id_value != "None":
            npc_id_to_actors.setdefault(npc_id_value, []).append(actor)
        elif actor_class_name(actor) == EXPECTED["npc_class"]:
            # 真类但 npc_id 为空/读不到：退回 label/tag 推断站位 Id
            inferred = ""
            for candidate in expected_npc_ids:
                if actor_label(actor) == "LD_NPC_" + candidate or \
                        candidate in actor_tags(actor):
                    inferred = candidate
                    break
            if inferred:
                npc_unreadable.append(actor_label(actor))
                npc_id_to_actors.setdefault(inferred, []).append(actor)
            else:
                npc_id_to_actors.setdefault("", []).append(actor)
    if npc_unreadable:
        report("WARN", "NPC 真类 npc_id 属性读不到/为空、按 label/tag "
               "推断: %s（请在细节面板核对 npc_id 实填值，填错/为空"
               "不向人口登记簿注册）" % npc_unreadable)
    for npc_id in expected_npc_ids:
        found = {}
        for actor in by_tag.get(npc_id, []):
            found[id(actor)] = actor
        label_actor = by_label.get("LD_NPC_" + npc_id)
        if label_actor is not None:
            found[id(label_actor)] = label_actor
        true_actors = npc_id_to_actors.get(npc_id, [])
        if len(true_actors) > 1:
            check(False, "", "NPC npc_id=%s 重复 %d 个 %s：同 Id 重复"
                  "注册会互相覆盖人口登记，每名 NPC 只留一个真类"
                  % (npc_id, len(true_actors),
                     [actor_label(a) for a in true_actors]))
        elif len(true_actors) == 1:
            others = [a for a in found.values()
                      if id(a) != id(true_actors[0])]
            if others:
                check(False, "", "NPC %s 真类已就位但站位上还有多余 "
                      "Actor %s（占位标记未删/手工重复摆放）：请删多余"
                      "的，只留真类 %s"
                      % (npc_id, [actor_label(a) for a in others],
                         actor_label(true_actors[0])))
            else:
                check(True, "NPC %s 真类 x1 (%s, npc_id=%s)"
                      % (npc_id, actor_label(true_actors[0]), npc_id), "")
        else:
            markers = [a for a in found.values()
                       if placeholder_tag in actor_tags(a)]
            if markers:
                check(False, "", "NPC %s 只有占位标记 %s，真类未就位："
                      "先编译 C++（ALDCampNpcCharacter），再跑 "
                      "create_main_level.py（LEVEL_PATH 指向本关卡）"
                      "自动替换标记并写 npc_id，或手工摆真类并填 "
                      "npc_id=%s；标记阶段 camp_population 不会封口"
                      % (npc_id, [actor_label(a) for a in markers], npc_id))
            elif found:
                check(False, "", "NPC %s 站位上是非真类/ npc_id 不对的 "
                      "Actor %s（应为 ALDCampNpcCharacter 且 "
                      "npc_id=%s）：删掉后重跑 create_main_level.py "
                      "补齐，或手工摆真类并填对 npc_id"
                      % (npc_id,
                         [actor_label(a) for a in found.values()], npc_id))
            else:
                check(False, "", "缺 NPC %s 真类（label LD_NPC_%s / "
                      "tag %s）：跑 create_main_level.py 补齐摆放"
                      "（LEVEL_PATH 指向本关卡）或手工摆真类并填 "
                      "npc_id=%s" % (npc_id, npc_id, npc_id, npc_id))
    for npc_id_value, actors in sorted(npc_id_to_actors.items()):
        if npc_id_value not in expected_npc_ids:
            check(False, "", "NPC 真类 %s 的 npc_id=%r 不在核心五人"
                  "口径 %s 内：不会计入 camp_population 封口，请改对"
                  % ([actor_label(a) for a in actors], npc_id_value,
                     expected_npc_ids))
    true_npc_count = len(by_class.get(EXPECTED["npc_class"], []))
    check(true_npc_count == len(expected_npc_ids),
          "NPC 真类总数 x%d（核心五人各一）" % true_npc_count,
          "NPC 真类总数 %d（期望 %d，npc_id 恰为 %s 各一；蓝图子类"
          "本体不计入本数时以上面逐名 npc_id 校验为准）"
          % (true_npc_count, len(expected_npc_ids), expected_npc_ids),
          warn_only=True)

    # --- 营地篝火点：真类或标记至少 1 个 ---
    campfires = {}
    for actor in by_tag.get(EXPECTED["campfire_tag"], []):
        campfires[id(actor)] = actor
    label_actor = by_label.get(EXPECTED["campfire_label"])
    if label_actor is not None:
        campfires[id(label_actor)] = label_actor
    if len(campfires) == 1:
        actor = list(campfires.values())[0]
        if placeholder_tag in actor_tags(actor):
            check(True, "篝火点 %s 存在（占位标记）" % actor_label(actor), "")
            report("WARN", "篝火点仍是占位标记：编译 C++ 后重跑 "
                   "create_main_level.py 自动替换为 ALDCampfire 真类"
                   "并接 FinaleTrigger 引用")
        else:
            check(True, "篝火点 %s 存在（%s）"
                  % (actor_label(actor), actor_class_name(actor)), "")
    elif len(campfires) > 1:
        check(False, "", "篝火点有 %d 个 %s：营地核心篝火只应一个，"
              "请删多余的" % (len(campfires),
              [actor_label(a) for a in campfires.values()]))
    else:
        check(False, "", "缺营地篝火点（label %s / tag %s）：跑 "
              "create_main_level.py 补齐摆放（LEVEL_PATH 指向本关卡）"
              % (EXPECTED["campfire_label"], EXPECTED["campfire_tag"]))


def _check_crop_plots(by_class, by_label, by_tag):
    """
    营地菜园种植地块校验：期望 PlotId 各一真类（口径见
    EXPECTED["crop_plot_ids"]）。真类判定：能读到 plot_id 属性
    （ALDCropPlot 本体或蓝图子类）；占位标记无此属性。PlotId
    重复=读档串地块 FAIL，站位真类 PlotId 为空=不进存档 FAIL，
    只剩标记/缺失=不能种植 FAIL。手工额外地块 PlotId 非空唯一
    合法，只报数量；额外地块 PlotId 为空 WARN（种了也不存档）。
    """
    expected_ids = EXPECTED["crop_plot_ids"]
    prefix = EXPECTED["crop_plot_label_prefix"]
    placeholder_tag = EXPECTED["placeholder_tag"]
    pool = {}
    for actor in by_class.get(EXPECTED["crop_plot_class"], []):
        pool[id(actor)] = actor
    for plot_id in expected_ids:
        label = prefix + plot_id
        for actor in by_tag.get(label, []):
            pool[id(actor)] = actor
        label_actor = by_label.get(label)
        if label_actor is not None:
            pool[id(label_actor)] = label_actor

    # 逐个读 PlotId：读不到属性=标记/手工非真类，读到空=真类未填
    plot_id_of = {}   # id(actor) -> PlotId 字符串（真类才有键）
    for actor in pool.values():
        try:
            raw = actor.get_editor_property("plot_id")
        except Exception:  # noqa: BLE001 - 无 plot_id 属性=非真类
            continue
        value = "" if raw is None else str(raw)
        plot_id_of[id(actor)] = "" if value == "None" else value

    by_plot_id = {}
    for actor in pool.values():
        value = plot_id_of.get(id(actor), "")
        if value:
            by_plot_id.setdefault(value, []).append(actor)
    for value, actors in sorted(by_plot_id.items()):
        if len(actors) > 1:
            check(False, "", "种植地块 PlotId=%s 重复 %d 个 %s：存档按 "
                  "PlotId 对号恢复，重复会串地块（后恢复的覆盖先的），"
                  "每块地 PlotId 必须唯一"
                  % (value, len(actors),
                     [actor_label(a) for a in actors]))

    for plot_id in expected_ids:
        label = prefix + plot_id
        station = {}
        for actor in by_tag.get(label, []):
            station[id(actor)] = actor
        label_actor = by_label.get(label)
        if label_actor is not None:
            station[id(label_actor)] = label_actor
        true_actors = by_plot_id.get(plot_id, [])
        if len(true_actors) == 1:
            others = [a for a in station.values()
                      if id(a) != id(true_actors[0])]
            if others:
                check(False, "", "种植地块 %s 真类已就位但站位上还有"
                      "多余 Actor %s（占位标记未删/手工重复摆放）："
                      "请删多余的，只留真类 %s"
                      % (plot_id, [actor_label(a) for a in others],
                         actor_label(true_actors[0])))
            else:
                check(True, "种植地块 %s 真类 x1 (%s, PlotId=%s)"
                      % (plot_id, actor_label(true_actors[0]), plot_id),
                      "")
            continue
        if len(true_actors) > 1:
            continue  # 重复已在上面 FAIL，不重复报
        # 无 PlotId 对号的真类：看站位上是什么
        station_true = [a for a in station.values()
                        if id(a) in plot_id_of]
        if station_true:
            values = [plot_id_of[id(a)] or "<空>" for a in station_true]
            check(False, "", "种植地块 %s 站位真类 %s 的 PlotId 为 %s"
                  "（应为 %s）：PlotId 为空不进存档、填错读档串地块。"
                  "重跑 create_main_level.py（LEVEL_PATH 指向本关卡）"
                  "校正，或在细节面板改对"
                  % (plot_id, [actor_label(a) for a in station_true],
                     values, plot_id))
        elif station:
            markers = [a for a in station.values()
                       if placeholder_tag in actor_tags(a)]
            if markers:
                check(False, "", "种植地块 %s 只有占位标记 %s，真类未"
                      "就位：先编译 C++（ALDCropPlot），再跑 "
                      "create_main_level.py（LEVEL_PATH 指向本关卡）"
                      "自动替换标记并写 PlotId，或手工摆真类并填 "
                      "PlotId=%s；标记阶段不能种植"
                      % (plot_id, [actor_label(a) for a in markers],
                         plot_id))
            else:
                check(False, "", "种植地块 %s 站位上是非真类 Actor %s"
                      "（应为 ALDCropPlot 且 PlotId=%s）：删掉后重跑 "
                      "create_main_level.py 补齐，或手工摆真类并填对 "
                      "PlotId"
                      % (plot_id,
                         [actor_label(a) for a in station.values()],
                         plot_id))
        else:
            check(False, "", "缺种植地块 %s 真类（label %s / tag %s）："
                  "跑 create_main_level.py 补齐摆放（LEVEL_PATH 指向"
                  "本关卡）或手工摆真类并填 PlotId=%s"
                  % (plot_id, label, label, plot_id))

    # 手工额外地块：PlotId 非空唯一合法（存档同样按 Id 恢复）
    extras = [a for a in pool.values()
              if plot_id_of.get(id(a))
              and plot_id_of[id(a)] not in expected_ids]
    if extras:
        report("PASS", "手工额外种植地块 x%d（PlotId %s，非空唯一即"
               "合法，存档按 Id 恢复）"
               % (len(extras),
                  sorted(plot_id_of[id(a)] for a in extras)))
    empty_extras = [a for a in pool.values()
                    if id(a) in plot_id_of and not plot_id_of[id(a)]
                    and actor_label(a) not in
                    [prefix + p for p in expected_ids]]
    if empty_extras:
        report("WARN", "种植地块 %s PlotId 为空：能种但不进存档，"
               "读档回关卡初始状态；请填唯一 PlotId"
               % [actor_label(a) for a in empty_extras])


def _check_livestock_pens(by_class, by_label, by_tag):
    """
    营地畜牧围栏校验：期望 PenId 各一真类且预置物种/只数
    与表一致（口径见 EXPECTED["livestock_pen_*"]）。真类
    判定：能读到 pen_id 属性；占位标记无此属性。PenId
    重复=读档串栏 FAIL，站位真类 PenId 为空=不进存档
    FAIL，只剩标记/缺失=不能喂食收获 FAIL，物种/只数
    漂移 FAIL。手工额外围栏 PenId 非空唯一合法，只报数量。
    """
    expected_ids = EXPECTED["livestock_pen_ids"]
    prefix = EXPECTED["livestock_pen_label_prefix"]
    placeholder_tag = EXPECTED["placeholder_tag"]
    species_order = ["None", "Chicken", "Sheep"]
    pool = {}
    for actor in by_class.get(EXPECTED["livestock_pen_class"], []):
        pool[id(actor)] = actor
    for pen_id in expected_ids:
        label = prefix + pen_id
        for actor in by_tag.get(label, []):
            pool[id(actor)] = actor
        label_actor = by_label.get(label)
        if label_actor is not None:
            pool[id(label_actor)] = label_actor

    pen_id_of = {}
    for actor in pool.values():
        try:
            raw = actor.get_editor_property("pen_id")
        except Exception:  # noqa: BLE001 - 无 pen_id 属性=非真类
            continue
        value = "" if raw is None else str(raw)
        pen_id_of[id(actor)] = "" if value == "None" else value

    by_pen_id = {}
    for actor in pool.values():
        value = pen_id_of.get(id(actor), "")
        if value:
            by_pen_id.setdefault(value, []).append(actor)
    for value, actors in sorted(by_pen_id.items()):
        if len(actors) > 1:
            check(False, "", "畜牧围栏 PenId=%s 重复 %d 个 %s：存档按 "
                  "PenId 对号恢复，重复会串栏，每栏 PenId 必须唯一"
                  % (value, len(actors),
                     [actor_label(a) for a in actors]))

    for pen_id in expected_ids:
        label = prefix + pen_id
        station = {}
        for actor in by_tag.get(label, []):
            station[id(actor)] = actor
        label_actor = by_label.get(label)
        if label_actor is not None:
            station[id(label_actor)] = label_actor
        true_actors = by_pen_id.get(pen_id, [])
        if len(true_actors) == 1:
            others = [a for a in station.values()
                      if id(a) != id(true_actors[0])]
            if others:
                check(False, "", "畜牧围栏 %s 真类已就位但站位上还有"
                      "多余 Actor %s（占位标记未删/手工重复摆放）："
                      "请删多余的，只留真类 %s"
                      % (pen_id, [actor_label(a) for a in others],
                         actor_label(true_actors[0])))
                continue
            # 预置物种/只数对表（枚举回读可能是枚举名或整数序）
            actor = true_actors[0]
            try:
                raw_species = actor.get_editor_property("initial_species")
                species_text = str(raw_species)
                if species_text.isdigit():
                    species_text = species_order[int(species_text)]
                else:
                    species_text = species_text.rsplit(".", 1)[-1] \
                        .rsplit("::", 1)[-1]
            except Exception:  # noqa: BLE001
                species_text = "<读不到>"
            try:
                count = int(actor.get_editor_property(
                    "initial_animal_count"))
            except Exception:  # noqa: BLE001
                count = -1
            expected_species = EXPECTED["livestock_pen_species"][pen_id]
            expected_count = EXPECTED["livestock_pen_counts"][pen_id]
            if species_text != expected_species or count != expected_count:
                check(False, "", "畜牧围栏 %s 预置漂移：物种 %s/只数 %d"
                      "（应为 %s x%d）：重跑 create_main_level.py "
                      "校正，或改两处摆放表口径"
                      % (pen_id, species_text, count,
                         expected_species, expected_count))
            else:
                check(True, "畜牧围栏 %s 真类 x1 (%s, %s x%d)"
                      % (pen_id, actor_label(actor),
                         expected_species, expected_count), "")
            continue
        if len(true_actors) > 1:
            continue  # 重复已在上面 FAIL
        station_true = [a for a in station.values()
                        if id(a) in pen_id_of]
        if station_true:
            values = [pen_id_of[id(a)] or "<空>" for a in station_true]
            check(False, "", "畜牧围栏 %s 站位真类 %s 的 PenId 为 %s"
                  "（应为 %s）：PenId 为空不进存档、填错读档串栏。"
                  "重跑 create_main_level.py 校正，或在细节面板改对"
                  % (pen_id, [actor_label(a) for a in station_true],
                     values, pen_id))
        elif station:
            markers = [a for a in station.values()
                       if placeholder_tag in actor_tags(a)]
            if markers:
                check(False, "", "畜牧围栏 %s 只有占位标记 %s，真类未"
                      "就位：先编译 C++（ALDLivestockPen），再跑 "
                      "create_main_level.py 自动替换标记并写 PenId；"
                      "标记阶段不能喂食/收获"
                      % (pen_id, [actor_label(a) for a in markers]))
            else:
                check(False, "", "畜牧围栏 %s 站位上是非真类 Actor %s"
                      "（应为 ALDLivestockPen 且 PenId=%s）：删掉后"
                      "重跑 create_main_level.py 补齐"
                      % (pen_id,
                         [actor_label(a) for a in station.values()],
                         pen_id))
        else:
            check(False, "", "缺畜牧围栏 %s 真类（label %s / tag %s）："
                  "跑 create_main_level.py 补齐摆放或手工摆真类并"
                  "填 PenId=%s" % (pen_id, label, label, pen_id))

    extras = [a for a in pool.values()
              if pen_id_of.get(id(a))
              and pen_id_of[id(a)] not in expected_ids]
    if extras:
        report("PASS", "手工额外畜牧围栏 x%d（PenId %s，非空唯一即"
               "合法，存档按 Id 恢复）"
               % (len(extras),
                  sorted(pen_id_of[id(a)] for a in extras)))
    empty_extras = [a for a in pool.values()
                    if id(a) in pen_id_of and not pen_id_of[id(a)]
                    and actor_label(a) not in
                    [prefix + p for p in expected_ids]]
    if empty_extras:
        report("WARN", "畜牧围栏 %s PenId 为空：能用但不进存档，"
               "读档回关卡初始状态；请填唯一 PenId"
               % [actor_label(a) for a in empty_extras])


def _check_fishing_spots(by_class, by_label, by_tag):
    """
    河湾钓点校验：期望 SpotId 各一真类（口径见
    EXPECTED["fishing_spot_ids"]）。真类判定：能读到 spot_id 属性
    （ALDFishingSpot 本体或蓝图子类）；占位标记无此属性。SpotId
    重复=认领串点 FAIL，站位真类 SpotId 为空 FAIL，只剩标记/缺失
    =不能垂钓 FAIL。手工额外钓点 SpotId 非空唯一合法，只报数量；
    额外钓点 SpotId 为空 WARN（能钓但认领不了）。
    """
    expected_ids = EXPECTED["fishing_spot_ids"]
    prefix = EXPECTED["fishing_spot_label_prefix"]
    placeholder_tag = EXPECTED["placeholder_tag"]
    pool = {}
    for actor in by_class.get(EXPECTED["fishing_spot_class"], []):
        pool[id(actor)] = actor
    for spot_id in expected_ids:
        label = prefix + spot_id
        for actor in by_tag.get(label, []):
            pool[id(actor)] = actor
        label_actor = by_label.get(label)
        if label_actor is not None:
            pool[id(label_actor)] = label_actor

    spot_id_of = {}   # id(actor) -> SpotId 字符串（真类才有键）
    for actor in pool.values():
        try:
            raw = actor.get_editor_property("spot_id")
        except Exception:  # noqa: BLE001 - 无 spot_id 属性=非真类
            continue
        value = "" if raw is None else str(raw)
        spot_id_of[id(actor)] = "" if value == "None" else value

    by_spot_id = {}
    for actor in pool.values():
        value = spot_id_of.get(id(actor), "")
        if value:
            by_spot_id.setdefault(value, []).append(actor)
    for value, actors in sorted(by_spot_id.items()):
        if len(actors) > 1:
            check(False, "", "河湾钓点 SpotId=%s 重复 %d 个 %s：摆放与"
                  "校验按 SpotId 认领，重复会串点，每个钓点 SpotId "
                  "必须唯一"
                  % (value, len(actors),
                     [actor_label(a) for a in actors]))

    for spot_id in expected_ids:
        label = prefix + spot_id
        station = {}
        for actor in by_tag.get(label, []):
            station[id(actor)] = actor
        label_actor = by_label.get(label)
        if label_actor is not None:
            station[id(label_actor)] = label_actor
        true_actors = by_spot_id.get(spot_id, [])
        if len(true_actors) == 1:
            others = [a for a in station.values()
                      if id(a) != id(true_actors[0])]
            if others:
                check(False, "", "河湾钓点 %s 真类已就位但站位上还有"
                      "多余 Actor %s（占位标记未删/手工重复摆放）："
                      "请删多余的，只留真类 %s"
                      % (spot_id, [actor_label(a) for a in others],
                         actor_label(true_actors[0])))
            else:
                check(True, "河湾钓点 %s 真类 x1 (%s, SpotId=%s)"
                      % (spot_id, actor_label(true_actors[0]), spot_id),
                      "")
            continue
        if len(true_actors) > 1:
            continue  # 重复已在上面 FAIL，不重复报
        station_true = [a for a in station.values()
                        if id(a) in spot_id_of]
        if station_true:
            values = [spot_id_of[id(a)] or "<空>" for a in station_true]
            check(False, "", "河湾钓点 %s 站位真类 %s 的 SpotId 为 %s"
                  "（应为 %s）：重跑 create_main_level.py（LEVEL_PATH "
                  "指向本关卡）校正，或在细节面板改对"
                  % (spot_id, [actor_label(a) for a in station_true],
                     values, spot_id))
        elif station:
            markers = [a for a in station.values()
                       if placeholder_tag in actor_tags(a)]
            if markers:
                check(False, "", "河湾钓点 %s 只有占位标记 %s，真类未"
                      "就位：先编译 C++（ALDFishingSpot），再跑 "
                      "create_main_level.py（LEVEL_PATH 指向本关卡）"
                      "自动替换标记并写 SpotId，或手工摆真类并填 "
                      "SpotId=%s；标记阶段不能垂钓"
                      % (spot_id, [actor_label(a) for a in markers],
                         spot_id))
            else:
                check(False, "", "河湾钓点 %s 站位上是非真类 Actor %s"
                      "（应为 ALDFishingSpot 且 SpotId=%s）：删掉后重跑 "
                      "create_main_level.py 补齐，或手工摆真类并填对 "
                      "SpotId"
                      % (spot_id,
                         [actor_label(a) for a in station.values()],
                         spot_id))
        else:
            check(False, "", "缺河湾钓点 %s 真类（label %s / tag %s）："
                  "跑 create_main_level.py 补齐摆放（LEVEL_PATH 指向"
                  "本关卡）或手工摆真类并填 SpotId=%s"
                  % (spot_id, label, label, spot_id))

    extras = [a for a in pool.values()
              if spot_id_of.get(id(a))
              and spot_id_of[id(a)] not in expected_ids]
    if extras:
        report("PASS", "手工额外河湾钓点 x%d（SpotId %s，非空唯一即"
               "合法）"
               % (len(extras),
                  sorted(spot_id_of[id(a)] for a in extras)))
    empty_extras = [a for a in pool.values()
                    if id(a) in spot_id_of and not spot_id_of[id(a)]
                    and actor_label(a) not in
                    [prefix + p for p in expected_ids]]
    if empty_extras:
        report("WARN", "河湾钓点 %s SpotId 为空：能钓但摆放/校验"
               "认领不了，请填唯一 SpotId"
               % [actor_label(a) for a in empty_extras])



def _check_climbables(by_class, by_label, by_tag):
    """
    可攀爬物校验：期望 ClimbId 各一真类、形态/高度与摆放表
    一致（口径见 EXPECTED["climbable_*"]）。真类判定：能读到
    climb_id 属性（ALDClimbable 本体或蓝图子类）；占位标记无
    此属性。ClimbId 重复=认领串处 FAIL，站位真类 ClimbId
    为空 FAIL，只剩标记/缺失=不能攀爬 FAIL，kind 形态错位
    FAIL（梯/墙视觉与宽度口径不同），height_cm 漂移 FAIL
    （顶部翻越落点按高度算，漂移会翻进栏杆或悬空；属性
    读不到只 WARN，同水域 box_extent 口径）。
    手工额外攀爬物 ClimbId 非空唯一合法，只报数量；额外
    攀爬物 ClimbId 为空 WARN（能爬但认领不了）。
    """
    expected_ids = EXPECTED["climbable_ids"]
    prefix = EXPECTED["climbable_label_prefix"]
    placeholder_tag = EXPECTED["placeholder_tag"]
    pool = {}
    for actor in by_class.get(EXPECTED["climbable_class"], []):
        pool[id(actor)] = actor
    for climb_id in expected_ids:
        label = prefix + climb_id
        for actor in by_tag.get(label, []):
            pool[id(actor)] = actor
        label_actor = by_label.get(label)
        if label_actor is not None:
            pool[id(label_actor)] = label_actor

    climb_id_of = {}  # id(actor) -> ClimbId 字符串（真类才有键）
    for actor in pool.values():
        try:
            raw = actor.get_editor_property("climb_id")
        except Exception:  # noqa: BLE001 - 无 climb_id 属性=非真类
            continue
        value = "" if raw is None else str(raw)
        climb_id_of[id(actor)] = "" if value == "None" else value

    by_climb_id = {}
    for actor in pool.values():
        value = climb_id_of.get(id(actor), "")
        if value:
            by_climb_id.setdefault(value, []).append(actor)
    for value, actors in sorted(by_climb_id.items()):
        if len(actors) > 1:
            check(False, "", "可攀爬物 ClimbId=%s 重复 %d 个 %s：摆放与"
                  "校验按 ClimbId 认领，重复会串处，每处 ClimbId "
                  "必须唯一"
                  % (value, len(actors),
                     [actor_label(a) for a in actors]))

    for climb_id in expected_ids:
        label = prefix + climb_id
        station = {}
        for actor in by_tag.get(label, []):
            station[id(actor)] = actor
        label_actor = by_label.get(label)
        if label_actor is not None:
            station[id(label_actor)] = label_actor
        true_actors = by_climb_id.get(climb_id, [])
        if len(true_actors) == 1:
            others = [a for a in station.values()
                      if id(a) != id(true_actors[0])]
            if others:
                check(False, "", "可攀爬物 %s 真类已就位但站位上还有"
                      "多余 Actor %s（占位标记未删/手工重复摆放）："
                      "请删多余的，只留真类 %s"
                      % (climb_id, [actor_label(a) for a in others],
                         actor_label(true_actors[0])))
            else:
                check(True, "可攀爬物 %s 真类 x1 (%s, ClimbId=%s)"
                      % (climb_id, actor_label(true_actors[0]), climb_id),
                      "")
            # 形态核对：kind 决定梯/墙视觉拼装，枚举读回
            # 字符串格式随引擎版本浮动，按子串判定（同水域
            # surface_depth_class 口径）；读不到只 WARN
            expected_kind = EXPECTED["climbable_kinds"][climb_id]
            try:
                raw_kind = str(true_actors[0].get_editor_property(
                    "kind")).lower()
            except Exception:  # noqa: BLE001
                raw_kind = ""
            if not raw_kind:
                report("WARN", "可攀爬物 %s kind 读不到，无法核对"
                       "梯/墙形态" % climb_id)
            else:
                check(expected_kind.lower() in raw_kind,
                      "可攀爬物 %s 形态 %s" % (climb_id, expected_kind),
                      "可攀爬物 %s 形态为 %s（应为 %s，梯/墙视觉与"
                      "宽度口径不同）：重跑 ld_generate_camp01.py "
                      "(FORCE_REBUILD) 校正，或改摆放表两处同步"
                      % (climb_id, raw_kind, expected_kind))
            # 高度核对：height_cm 决定顶部翻越触发与落点，
            # 漂移会翻进栏杆/悬空。读不到只 WARN。
            expected_height = EXPECTED["climbable_heights_cm"][climb_id]
            try:
                height = float(true_actors[0].get_editor_property(
                    "height_cm"))
            except Exception:  # noqa: BLE001
                height = None
            if height is None:
                report("WARN", "可攀爬物 %s height_cm 读不到，无法"
                       "核对翻越落点高度" % climb_id)
            else:
                check(abs(height - expected_height) < 1.0,
                      "可攀爬物 %s 高度 %.0fcm" % (climb_id, height),
                      "可攀爬物 %s 高度为 %.0fcm（应为 %.0fcm，"
                      "翻越落点按高度算）：重跑 ld_generate_camp01.py "
                      "(FORCE_REBUILD) 校正，或改摆放表两处同步"
                      % (climb_id, height, expected_height))
            continue
        if len(true_actors) > 1:
            continue  # 重复已在上面 FAIL，不重复报
        station_true = [a for a in station.values()
                        if id(a) in climb_id_of]
        if station_true:
            values = [climb_id_of[id(a)] or "<空>" for a in station_true]
            check(False, "", "可攀爬物 %s 站位真类 %s 的 ClimbId 为 %s"
                  "（应为 %s）：重跑 ld_generate_camp01.py "
                  "(FORCE_REBUILD) 校正，或在细节面板改对"
                  % (climb_id, [actor_label(a) for a in station_true],
                     values, climb_id))
        elif station:
            markers = [a for a in station.values()
                       if placeholder_tag in actor_tags(a)]
            if markers:
                check(False, "", "可攀爬物 %s 只有占位标记 %s，真类未"
                      "就位：先编译 C++（ALDClimbable），再跑 "
                      "ld_generate_camp01.py (FORCE_REBUILD) 自动"
                      "替换标记并写 ClimbId，或手工摆真类并填 "
                      "ClimbId=%s；标记阶段不能攀爬"
                      % (climb_id, [actor_label(a) for a in markers],
                         climb_id))
            else:
                check(False, "", "可攀爬物 %s 站位上是非真类 Actor %s"
                      "（应为 ALDClimbable 且 ClimbId=%s）：删掉后重跑 "
                      "ld_generate_camp01.py (FORCE_REBUILD) 补齐，"
                      "或手工摆真类并填对 ClimbId"
                      % (climb_id,
                         [actor_label(a) for a in station.values()],
                         climb_id))
        else:
            check(False, "", "缺可攀爬物 %s 真类（label %s / tag %s）："
                  "跑 ld_generate_camp01.py (FORCE_REBUILD) 补齐摆放"
                  "或手工摆真类并填 ClimbId=%s"
                  % (climb_id, label, label, climb_id))

    extras = [a for a in pool.values()
              if climb_id_of.get(id(a))
              and climb_id_of[id(a)] not in expected_ids]
    if extras:
        report("PASS", "手工额外可攀爬物 x%d（ClimbId %s，非空唯一即"
               "合法）"
               % (len(extras),
                  sorted(climb_id_of[id(a)] for a in extras)))
    empty_extras = [a for a in pool.values()
                    if id(a) in climb_id_of and not climb_id_of[id(a)]
                    and actor_label(a) not in
                    [prefix + p for p in expected_ids]]
    if empty_extras:
        report("WARN", "可攀爬物 %s ClimbId 为空：能爬但摆放/校验"
               "认领不了，请填唯一 ClimbId"
               % [actor_label(a) for a in empty_extras])




def _check_ziplines(by_class, by_label, by_tag):
    """
    滑索校验：期望 ZiplineId 各一真类、end_anchor_offset
    水平距/落差与摆放表一致（口径见 EXPECTED["zipline_*"]）。
    真类判定：能读到 zipline_id 属性（ALDZipline 本体或蓝图
    子类）；占位标记无此属性。ZiplineId 重复=认领串处 FAIL，
    站位真类 ZiplineId 为空 FAIL，只剩标记/缺失=不能滑
    FAIL，偏移漂移 FAIL（终点锚点/坡度错位；属性读不到
    只 WARN，同攀爬物 height_cm 口径）。手工额外滑索
    ZiplineId 非空唯一合法，只报数量；额外滑索 ZiplineId
    为空 WARN（能滑但认领不了）。
    """
    expected_ids = EXPECTED["zipline_ids"]
    prefix = EXPECTED["zipline_label_prefix"]
    placeholder_tag = EXPECTED["placeholder_tag"]
    pool = {}
    for actor in by_class.get(EXPECTED["zipline_class"], []):
        pool[id(actor)] = actor
    for zipline_id in expected_ids:
        label = prefix + zipline_id
        for actor in by_tag.get(label, []):
            pool[id(actor)] = actor
        label_actor = by_label.get(label)
        if label_actor is not None:
            pool[id(label_actor)] = label_actor

    zipline_id_of = {}  # id(actor) -> ZiplineId 字符串（真类才有键）
    for actor in pool.values():
        try:
            raw = actor.get_editor_property("zipline_id")
        except Exception:  # noqa: BLE001 - 无 zipline_id 属性=非真类
            continue
        value = "" if raw is None else str(raw)
        zipline_id_of[id(actor)] = "" if value == "None" else value

    by_zipline_id = {}
    for actor in pool.values():
        value = zipline_id_of.get(id(actor), "")
        if value:
            by_zipline_id.setdefault(value, []).append(actor)
    for value, actors in sorted(by_zipline_id.items()):
        if len(actors) > 1:
            check(False, "", "滑索 ZiplineId=%s 重复 %d 个 %s：摆放与"
                  "校验按 ZiplineId 认领，重复会串处，每条 ZiplineId "
                  "必须唯一"
                  % (value, len(actors),
                     [actor_label(a) for a in actors]))

    for zipline_id in expected_ids:
        label = prefix + zipline_id
        station = {}
        for actor in by_tag.get(label, []):
            station[id(actor)] = actor
        label_actor = by_label.get(label)
        if label_actor is not None:
            station[id(label_actor)] = label_actor
        true_actors = by_zipline_id.get(zipline_id, [])
        if len(true_actors) == 1:
            others = [a for a in station.values()
                      if id(a) != id(true_actors[0])]
            if others:
                check(False, "", "滑索 %s 真类已就位但站位上还有"
                      "多余 Actor %s（占位标记未删/手工重复摆放）："
                      "请删多余的，只留真类 %s"
                      % (zipline_id, [actor_label(a) for a in others],
                         actor_label(true_actors[0])))
            else:
                check(True, "滑索 %s 真类 x1 (%s, ZiplineId=%s)"
                      % (zipline_id, actor_label(true_actors[0]),
                         zipline_id), "")
            # 偏移核对：end_anchor_offset.x=水平距、-z=落差，
            # 决定终点锚点与坡度。读不到只 WARN。
            expected_horiz, expected_drop = \
                EXPECTED["zipline_offsets_cm"][zipline_id]
            try:
                offset = true_actors[0].get_editor_property(
                    "end_anchor_offset")
                horiz = float(offset.x)
                drop = -float(offset.z)
            except Exception:  # noqa: BLE001
                horiz = drop = None
            if horiz is None:
                report("WARN", "滑索 %s end_anchor_offset 读不到，"
                       "无法核对终点锚点" % zipline_id)
            else:
                check(abs(horiz - expected_horiz) < 2.0
                      and abs(drop - expected_drop) < 2.0,
                      "滑索 %s 水平距 %.0fcm 落差 %.0fcm"
                      % (zipline_id, horiz, drop),
                      "滑索 %s 水平距 %.0fcm 落差 %.0fcm（应为 "
                      "%.0f/%.0f，终点锚点按偏移算）：重跑 "
                      "ld_generate_camp01.py (FORCE_REBUILD) 校正，"
                      "或改摆放表两处同步"
                      % (zipline_id, horiz, drop,
                         expected_horiz, expected_drop))
            continue
        if len(true_actors) > 1:
            continue  # 重复已在上面 FAIL，不重复报
        station_true = [a for a in station.values()
                        if id(a) in zipline_id_of]
        if station_true:
            values = [zipline_id_of[id(a)] or "<空>"
                      for a in station_true]
            check(False, "", "滑索 %s 站位真类 %s 的 ZiplineId 为 %s"
                  "（应为 %s）：重跑 ld_generate_camp01.py "
                  "(FORCE_REBUILD) 校正，或在细节面板改对"
                  % (zipline_id,
                     [actor_label(a) for a in station_true],
                     values, zipline_id))
        elif station:
            markers = [a for a in station.values()
                       if placeholder_tag in actor_tags(a)]
            if markers:
                check(False, "", "滑索 %s 只有占位标记 %s，真类未"
                      "就位：先编译 C++（ALDZipline），再跑 "
                      "ld_generate_camp01.py (FORCE_REBUILD) 自动"
                      "替换标记并写 ZiplineId，或手工摆真类并填 "
                      "ZiplineId=%s；标记阶段不能滑"
                      % (zipline_id,
                         [actor_label(a) for a in markers], zipline_id))
            else:
                check(False, "", "滑索 %s 站位上是非真类 Actor %s"
                      "（应为 ALDZipline 且 ZiplineId=%s）：删掉后重跑 "
                      "ld_generate_camp01.py (FORCE_REBUILD) 补齐，"
                      "或手工摆真类并填对 ZiplineId"
                      % (zipline_id,
                         [actor_label(a) for a in station.values()],
                         zipline_id))
        else:
            check(False, "", "缺滑索 %s 真类（label %s / tag %s）："
                  "跑 ld_generate_camp01.py (FORCE_REBUILD) 补齐摆放"
                  "或手工摆真类并填 ZiplineId=%s"
                  % (zipline_id, label, label, zipline_id))

    extras = [a for a in pool.values()
              if zipline_id_of.get(id(a))
              and zipline_id_of[id(a)] not in expected_ids]
    if extras:
        report("PASS", "手工额外滑索 x%d（ZiplineId %s，非空唯一即"
               "合法）"
               % (len(extras),
                  sorted(zipline_id_of[id(a)] for a in extras)))
    empty_extras = [a for a in pool.values()
                    if id(a) in zipline_id_of and not zipline_id_of[id(a)]
                    and actor_label(a) not in
                    [prefix + p for p in expected_ids]]
    if empty_extras:
        report("WARN", "滑索 %s ZiplineId 为空：能滑但摆放/校验"
               "认领不了，请填唯一 ZiplineId"
               % [actor_label(a) for a in empty_extras])


def _check_water_volumes(by_class, by_label, by_tag):
    """
    河湾涉水水域校验：期望 WaterId 各一真类、盒半尺寸与
    水面呈现分档与摆放表一致、水面未关（口径见
    EXPECTED["water_volume_*"]）。真类判定：能读到 water_id
    属性（ALDWaterVolume 本体或蓝图子类）；占位标记无此
    属性。WaterId 重复=认领串盒 FAIL，站位真类 WaterId
    为空 FAIL，只剩标记/缺失=不能涉水 FAIL，盒半尺寸漂移
    =水面线/深浅分档错位 FAIL，水面分档错位/水面被关
    FAIL（属性读不到只 WARN）。
    手工额外水域 WaterId 非空唯一合法，只报数量；额外水域
    WaterId 为空 WARN（能涉水但认领不了）。
    """
    expected_ids = EXPECTED["water_volume_ids"]
    prefix = EXPECTED["water_volume_label_prefix"]
    placeholder_tag = EXPECTED["placeholder_tag"]
    pool = {}
    for actor in by_class.get(EXPECTED["water_volume_class"], []):
        pool[id(actor)] = actor
    for water_id in expected_ids:
        label = prefix + water_id
        for actor in by_tag.get(label, []):
            pool[id(actor)] = actor
        label_actor = by_label.get(label)
        if label_actor is not None:
            pool[id(label_actor)] = label_actor

    water_id_of = {}   # id(actor) -> WaterId 字符串（真类才有键）
    for actor in pool.values():
        try:
            raw = actor.get_editor_property("water_id")
        except Exception:  # noqa: BLE001 - 无 water_id 属性=非真类
            continue
        value = "" if raw is None else str(raw)
        water_id_of[id(actor)] = "" if value == "None" else value

    by_water_id = {}
    for actor in pool.values():
        value = water_id_of.get(id(actor), "")
        if value:
            by_water_id.setdefault(value, []).append(actor)
    for value, actors in sorted(by_water_id.items()):
        if len(actors) > 1:
            check(False, "", "河湾水域 WaterId=%s 重复 %d 个 %s：摆放与"
                  "校验按 WaterId 认领，重复会串盒，每片水域 WaterId "
                  "必须唯一"
                  % (value, len(actors),
                     [actor_label(a) for a in actors]))

    for water_id in expected_ids:
        label = prefix + water_id
        station = {}
        for actor in by_tag.get(label, []):
            station[id(actor)] = actor
        label_actor = by_label.get(label)
        if label_actor is not None:
            station[id(label_actor)] = label_actor
        true_actors = by_water_id.get(water_id, [])
        if len(true_actors) == 1:
            others = [a for a in station.values()
                      if id(a) != id(true_actors[0])]
            if others:
                check(False, "", "河湾水域 %s 真类已就位但站位上还有"
                      "多余 Actor %s（占位标记未删/手工重复摆放）："
                      "请删多余的，只留真类 %s"
                      % (water_id, [actor_label(a) for a in others],
                         actor_label(true_actors[0])))
            else:
                check(True, "河湾水域 %s 真类 x1 (%s, WaterId=%s)"
                      % (water_id, actor_label(true_actors[0]), water_id),
                      "")
            # 盒半尺寸核对：盒顶=水面线，半高漂移直接改水深
            # 分档（浅滩盒半高被改大就变深水）。Vector 属性
            # 读不到只 WARN（同辐射区 zone_radius 口径）。
            expected_extent = EXPECTED["water_volume_box_extents"][water_id]
            try:
                raw_extent = true_actors[0].get_editor_property("box_extent")
                extent = (float(raw_extent.x), float(raw_extent.y),
                          float(raw_extent.z))
            except Exception:  # noqa: BLE001
                extent = None
            if extent is None:
                report("WARN", "河湾水域 %s box_extent 读不到，无法"
                       "核对水面线" % water_id)
            else:
                check(all(abs(extent[i] - expected_extent[i]) < 1.0
                          for i in range(3)),
                      "河湾水域 %s 盒半尺寸 (%.0f, %.0f, %.0f)"
                      % ((water_id,) + extent),
                      "河湾水域 %s 盒半尺寸为 (%.0f, %.0f, %.0f)（应为 "
                      "(%.0f, %.0f, %.0f)，盒顶=水面线）：重跑 "
                      "create_main_level.py 校正，或改摆放表两处同步"
                      % ((water_id,) + extent + expected_extent))
            # 水面呈现分档核对：surface_depth_class 决定水面
            # 网格浅/深色（C++ ALDWaterVolume 水面批），深水盒
            # 漏写默认浅滩色会让深浅不可分。枚举读回字符串
            # 格式随引擎版本浮动，按子串判定；属性读不到
            # （旧编译无水面字段）只 WARN，同 box_extent 口径。
            expected_class = \
                EXPECTED["water_volume_surface_classes"][water_id]
            try:
                raw_class = str(true_actors[0].get_editor_property(
                    "surface_depth_class")).lower()
            except Exception:  # noqa: BLE001
                raw_class = ""
            if not raw_class:
                report("WARN", "河湾水域 %s surface_depth_class "
                       "读不到（C++ 未编译到水面批？），无法核对"
                       "水面深浅呈现" % water_id)
            else:
                check(expected_class.lower() in raw_class,
                      "河湾水域 %s 水面分档 %s"
                      % (water_id, expected_class),
                      "河湾水域 %s 水面分档为 %s（应为 %s，深浅"
                      "水面色不可分）：重跑 create_main_level.py "
                      "校正，或改摆放表两处同步"
                      % (water_id, raw_class, expected_class))
            # 水面开关核对：b_show_water_surface 被关则河面
            # 不可见（只有触发盒），与水面批交付口径不符
            try:
                show_surface = bool(true_actors[0].get_editor_property(
                    "b_show_water_surface"))
            except Exception:  # noqa: BLE001
                show_surface = None
            if show_surface is None:
                report("WARN", "河湾水域 %s b_show_water_surface "
                       "读不到，无法核对水面开关" % water_id)
            else:
                check(show_surface,
                      "河湾水域 %s 水面已开启" % water_id,
                      "河湾水域 %s b_show_water_surface=False，"
                      "河面不可见：请在细节面板打开，或确认是"
                      "有意纯玩法水域后改校验口径" % water_id)
            continue
        if len(true_actors) > 1:
            continue  # 重复已在上面 FAIL，不重复报
        station_true = [a for a in station.values()
                        if id(a) in water_id_of]
        if station_true:
            values = [water_id_of[id(a)] or "<空>" for a in station_true]
            check(False, "", "河湾水域 %s 站位真类 %s 的 WaterId 为 %s"
                  "（应为 %s）：重跑 create_main_level.py（LEVEL_PATH "
                  "指向本关卡）校正，或在细节面板改对"
                  % (water_id, [actor_label(a) for a in station_true],
                     values, water_id))
        elif station:
            markers = [a for a in station.values()
                       if placeholder_tag in actor_tags(a)]
            if markers:
                check(False, "", "河湾水域 %s 只有占位标记 %s，真类未"
                      "就位：先编译 C++（ALDWaterVolume），再跑 "
                      "create_main_level.py（LEVEL_PATH 指向本关卡）"
                      "自动替换标记并写 WaterId，或手工摆真类并填 "
                      "WaterId=%s；标记阶段不能涉水"
                      % (water_id, [actor_label(a) for a in markers],
                         water_id))
            else:
                check(False, "", "河湾水域 %s 站位上是非真类 Actor %s"
                      "（应为 ALDWaterVolume 且 WaterId=%s）：删掉后重跑 "
                      "create_main_level.py 补齐，或手工摆真类并填对 "
                      "WaterId"
                      % (water_id,
                         [actor_label(a) for a in station.values()],
                         water_id))
        else:
            check(False, "", "缺河湾水域 %s 真类（label %s / tag %s）："
                  "跑 create_main_level.py 补齐摆放（LEVEL_PATH 指向"
                  "本关卡）或手工摆真类并填 WaterId=%s"
                  % (water_id, label, label, water_id))

    extras = [a for a in pool.values()
              if water_id_of.get(id(a))
              and water_id_of[id(a)] not in expected_ids]
    if extras:
        report("PASS", "手工额外河湾水域 x%d（WaterId %s，非空唯一即"
               "合法）"
               % (len(extras),
                  sorted(water_id_of[id(a)] for a in extras)))
    empty_extras = [a for a in pool.values()
                    if id(a) in water_id_of and not water_id_of[id(a)]
                    and actor_label(a) not in
                    [prefix + p for p in expected_ids]]
    if empty_extras:
        report("WARN", "河湾水域 %s WaterId 为空：能涉水但摆放/校验"
               "认领不了，请填唯一 WaterId"
               % [actor_label(a) for a in empty_extras])


def _check_rain_collectors(by_class, by_label, by_tag):
    """
    营地雨水收集器校验：期望 CollectorId 各一真类（口径见
    EXPECTED["rain_collector_ids"]）。真类判定：能读到
    collector_id 属性（ALDRainCollector 本体或蓝图子类）；占位
    标记无此属性。CollectorId 重复=读档串台 FAIL，站位真类
    CollectorId 为空=脚本没写对 FAIL，只剩标记/缺失=不能蓄水
    FAIL。手工额外收集器 CollectorId 非空唯一合法，只报数量；
    额外台 CollectorId 为空 WARN（运行时按落点派生 Id 存档）。
    """
    expected_ids = EXPECTED["rain_collector_ids"]
    prefix = EXPECTED["rain_collector_label_prefix"]
    placeholder_tag = EXPECTED["placeholder_tag"]
    pool = {}
    for actor in by_class.get(EXPECTED["rain_collector_class"], []):
        pool[id(actor)] = actor
    for collector_id in expected_ids:
        label = prefix + collector_id
        for actor in by_tag.get(label, []):
            pool[id(actor)] = actor
        label_actor = by_label.get(label)
        if label_actor is not None:
            pool[id(label_actor)] = label_actor

    # 逐台读 CollectorId：读不到属性=标记/手工非真类，读到空=真类未填
    collector_id_of = {}   # id(actor) -> CollectorId 字符串（真类才有键）
    for actor in pool.values():
        try:
            raw = actor.get_editor_property("collector_id")
        except Exception:  # noqa: BLE001 - 无 collector_id 属性=非真类
            continue
        value = "" if raw is None else str(raw)
        collector_id_of[id(actor)] = "" if value == "None" else value

    by_collector_id = {}
    for actor in pool.values():
        value = collector_id_of.get(id(actor), "")
        if value:
            by_collector_id.setdefault(value, []).append(actor)
    for value, actors in sorted(by_collector_id.items()):
        if len(actors) > 1:
            check(False, "", "雨水收集器 CollectorId=%s 重复 %d 台 %s：存档按 "
                  "CollectorId 对号恢复蓄水，重复会串台（后恢复的覆盖先的），"
                  "每台 CollectorId 必须唯一"
                  % (value, len(actors),
                     [actor_label(a) for a in actors]))

    for collector_id in expected_ids:
        label = prefix + collector_id
        station = {}
        for actor in by_tag.get(label, []):
            station[id(actor)] = actor
        label_actor = by_label.get(label)
        if label_actor is not None:
            station[id(label_actor)] = label_actor
        true_actors = by_collector_id.get(collector_id, [])
        if len(true_actors) == 1:
            others = [a for a in station.values()
                      if id(a) != id(true_actors[0])]
            if others:
                check(False, "", "雨水收集器 %s 真类已就位但站位上还有"
                      "多余 Actor %s（占位标记未删/手工重复摆放）："
                      "请删多余的，只留真类 %s"
                      % (collector_id, [actor_label(a) for a in others],
                         actor_label(true_actors[0])))
            else:
                check(True, "雨水收集器 %s 真类 x1 (%s, CollectorId=%s)"
                      % (collector_id, actor_label(true_actors[0]),
                         collector_id),
                      "")
            continue
        if len(true_actors) > 1:
            continue  # 重复已在上面 FAIL，不重复报
        station_true = [a for a in station.values()
                        if id(a) in collector_id_of]
        if station_true:
            values = [collector_id_of[id(a)] or "<空>"
                      for a in station_true]
            check(False, "", "雨水收集器 %s 站位真类 %s 的 CollectorId 为 %s"
                  "（应为 %s）：填错/为空读档蓄水对不上号。"
                  "重跑 create_main_level.py（LEVEL_PATH 指向本关卡）"
                  "校正，或在细节面板改对"
                  % (collector_id,
                     [actor_label(a) for a in station_true],
                     values, collector_id))
        elif station:
            markers = [a for a in station.values()
                       if placeholder_tag in actor_tags(a)]
            if markers:
                check(False, "", "雨水收集器 %s 只有占位标记 %s，真类未"
                      "就位：先编译 C++（ALDRainCollector），再跑 "
                      "create_main_level.py（LEVEL_PATH 指向本关卡）"
                      "自动替换标记并写 CollectorId，或手工摆真类并填 "
                      "CollectorId=%s；标记阶段不能蓄水/取水"
                      % (collector_id,
                         [actor_label(a) for a in markers],
                         collector_id))
            else:
                check(False, "", "雨水收集器 %s 站位上是非真类 Actor %s"
                      "（应为 ALDRainCollector 且 CollectorId=%s）：删掉后重跑 "
                      "create_main_level.py 补齐，或手工摆真类并填对 "
                      "CollectorId"
                      % (collector_id,
                         [actor_label(a) for a in station.values()],
                         collector_id))
        else:
            check(False, "", "缺雨水收集器 %s 真类（label %s / tag %s）："
                  "跑 create_main_level.py 补齐摆放（LEVEL_PATH 指向"
                  "本关卡）或手工摆真类并填 CollectorId=%s"
                  % (collector_id, label, label, collector_id))

    # 手工额外收集器：CollectorId 非空唯一合法（存档同样按 Id 恢复）
    extras = [a for a in pool.values()
              if collector_id_of.get(id(a))
              and collector_id_of[id(a)] not in expected_ids]
    if extras:
        report("PASS", "手工额外雨水收集器 x%d（CollectorId %s，非空唯一即"
               "合法，存档按 Id 恢复蓄水）"
               % (len(extras),
                  sorted(collector_id_of[id(a)] for a in extras)))
    empty_extras = [a for a in pool.values()
                    if id(a) in collector_id_of
                    and not collector_id_of[id(a)]
                    and actor_label(a) not in
                    [prefix + c for c in expected_ids]]
    if empty_extras:
        report("WARN", "雨水收集器 %s CollectorId 为空：运行时按落点派生 "
               "RainCollector_Built_<X>_<Y> 存档，认领不直观；"
               "请填唯一 CollectorId"
               % [actor_label(a) for a in empty_extras])

def _check_water_purifiers(by_class, by_label, by_tag):
    """
    营地净水器校验：期望 PurifierId 各一真类（口径见
    EXPECTED["water_purifier_ids"]）。真类判定：能读到
    purifier_id 属性（ALDWaterPurifier 本体或蓝图子类）；占位
    标记无此属性。PurifierId 重复=读档串台 FAIL，站位真类
    PurifierId 为空=脚本没写对 FAIL，只剩标记/缺失=不能过滤
    FAIL。手工额外净水器 PurifierId 非空唯一合法，只报数量；
    额外台 PurifierId 为空 WARN（运行时按落点派生 Id 存档）。
    """
    expected_ids = EXPECTED["water_purifier_ids"]
    prefix = EXPECTED["water_purifier_label_prefix"]
    placeholder_tag = EXPECTED["placeholder_tag"]
    pool = {}
    for actor in by_class.get(EXPECTED["water_purifier_class"], []):
        pool[id(actor)] = actor
    for purifier_id in expected_ids:
        label = prefix + purifier_id
        for actor in by_tag.get(label, []):
            pool[id(actor)] = actor
        label_actor = by_label.get(label)
        if label_actor is not None:
            pool[id(label_actor)] = label_actor

    # 逐台读 PurifierId：读不到属性=标记/手工非真类，读到空=真类未填
    purifier_id_of = {}   # id(actor) -> PurifierId 字符串（真类才有键）
    for actor in pool.values():
        try:
            raw = actor.get_editor_property("purifier_id")
        except Exception:  # noqa: BLE001 - 无 purifier_id 属性=非真类
            continue
        value = "" if raw is None else str(raw)
        purifier_id_of[id(actor)] = "" if value == "None" else value

    by_purifier_id = {}
    for actor in pool.values():
        value = purifier_id_of.get(id(actor), "")
        if value:
            by_purifier_id.setdefault(value, []).append(actor)
    for value, actors in sorted(by_purifier_id.items()):
        if len(actors) > 1:
            check(False, "", "净水器 PurifierId=%s 重复 %d 台 %s：存档按 "
                  "PurifierId 对号恢复队列/内仓/滤芯，重复会串台（后恢复的覆盖先的），"
                  "每台 PurifierId 必须唯一"
                  % (value, len(actors),
                     [actor_label(a) for a in actors]))

    for purifier_id in expected_ids:
        label = prefix + purifier_id
        station = {}
        for actor in by_tag.get(label, []):
            station[id(actor)] = actor
        label_actor = by_label.get(label)
        if label_actor is not None:
            station[id(label_actor)] = label_actor
        true_actors = by_purifier_id.get(purifier_id, [])
        if len(true_actors) == 1:
            others = [a for a in station.values()
                      if id(a) != id(true_actors[0])]
            if others:
                check(False, "", "净水器 %s 真类已就位但站位上还有"
                      "多余 Actor %s（占位标记未删/手工重复摆放）："
                      "请删多余的，只留真类 %s"
                      % (purifier_id, [actor_label(a) for a in others],
                         actor_label(true_actors[0])))
            else:
                check(True, "净水器 %s 真类 x1 (%s, PurifierId=%s)"
                      % (purifier_id, actor_label(true_actors[0]),
                         purifier_id),
                      "")
            continue
        if len(true_actors) > 1:
            continue  # 重复已在上面 FAIL，不重复报
        station_true = [a for a in station.values()
                        if id(a) in purifier_id_of]
        if station_true:
            values = [purifier_id_of[id(a)] or "<空>"
                      for a in station_true]
            check(False, "", "净水器 %s 站位真类 %s 的 PurifierId 为 %s"
                  "（应为 %s）：填错/为空读档队列/内仓/滤芯对不上号。"
                  "重跑 create_main_level.py（LEVEL_PATH 指向本关卡）"
                  "校正，或在细节面板改对"
                  % (purifier_id,
                     [actor_label(a) for a in station_true],
                     values, purifier_id))
        elif station:
            markers = [a for a in station.values()
                       if placeholder_tag in actor_tags(a)]
            if markers:
                check(False, "", "净水器 %s 只有占位标记 %s，真类未"
                      "就位：先编译 C++（ALDWaterPurifier），再跑 "
                      "create_main_level.py（LEVEL_PATH 指向本关卡）"
                      "自动替换标记并写 PurifierId，或手工摆真类并填 "
                      "PurifierId=%s；标记阶段不能过滤/存取"
                      % (purifier_id,
                         [actor_label(a) for a in markers],
                         purifier_id))
            else:
                check(False, "", "净水器 %s 站位上是非真类 Actor %s"
                      "（应为 ALDWaterPurifier 且 PurifierId=%s）：删掉后重跑 "
                      "create_main_level.py 补齐，或手工摆真类并填对 "
                      "PurifierId"
                      % (purifier_id,
                         [actor_label(a) for a in station.values()],
                         purifier_id))
        else:
            check(False, "", "缺净水器 %s 真类（label %s / tag %s）："
                  "跑 create_main_level.py 补齐摆放（LEVEL_PATH 指向"
                  "本关卡）或手工摆真类并填 PurifierId=%s"
                  % (purifier_id, label, label, purifier_id))

    # 手工额外净水器：PurifierId 非空唯一合法（存档同样按 Id 恢复）
    extras = [a for a in pool.values()
              if purifier_id_of.get(id(a))
              and purifier_id_of[id(a)] not in expected_ids]
    if extras:
        report("PASS", "手工额外净水器 x%d（PurifierId %s，非空唯一即"
               "合法，存档按 Id 恢复队列/内仓/滤芯）"
               % (len(extras),
                  sorted(purifier_id_of[id(a)] for a in extras)))
    empty_extras = [a for a in pool.values()
                    if id(a) in purifier_id_of
                    and not purifier_id_of[id(a)]
                    and actor_label(a) not in
                    [prefix + c for c in expected_ids]]
    if empty_extras:
        report("WARN", "净水器 %s PurifierId 为空：运行时按落点派生 "
               "WaterPurifier_Built_<X>_<Y> 存档，认领不直观；"
               "请填唯一 PurifierId"
               % [actor_label(a) for a in empty_extras])


def _check_id_facility(by_class, by_label, by_tag, noun, class_name,
                       expected_ids, prefix, id_prop, id_name,
                       save_note, placeholder_note, derived_prefix):
    """
    按 Id 对号的营地设施校验（地窖/发酵桶共用，口径同净水器
    _check_water_purifiers）：期望 Id 各一真类。真类判定：能读到
    id 属性（本体或蓝图子类）；占位标记无此属性。Id 重复=读档
    串台 FAIL，站位真类 Id 为空=脚本没写对 FAIL，只剩标记/缺失
    FAIL。手工额外设施 Id 非空唯一合法，只报数量；额外件 Id 为
    空 WARN（运行时按落点派生 Id 存档）。
    """
    placeholder_tag = EXPECTED["placeholder_tag"]
    pool = {}
    for actor in by_class.get(class_name, []):
        pool[id(actor)] = actor
    for facility_id in expected_ids:
        label = prefix + facility_id
        for actor in by_tag.get(label, []):
            pool[id(actor)] = actor
        label_actor = by_label.get(label)
        if label_actor is not None:
            pool[id(label_actor)] = label_actor

    # 逐件读 Id：读不到属性=标记/手工非真类，读到空=真类未填
    id_of = {}   # id(actor) -> Id 字符串（真类才有键）
    for actor in pool.values():
        try:
            raw = actor.get_editor_property(id_prop)
        except Exception:  # noqa: BLE001 - 无 id 属性=非真类
            continue
        value = "" if raw is None else str(raw)
        id_of[id(actor)] = "" if value == "None" else value

    by_id = {}
    for actor in pool.values():
        value = id_of.get(id(actor), "")
        if value:
            by_id.setdefault(value, []).append(actor)
    for value, actors in sorted(by_id.items()):
        if len(actors) > 1:
            check(False, "", "%s %s=%s 重复 %d 件 %s：存档按 "
                  "%s 对号恢复%s，重复会串台（后恢复的覆盖先的），"
                  "每件 %s 必须唯一"
                  % (noun, id_name, value, len(actors),
                     [actor_label(a) for a in actors],
                     id_name, save_note, id_name))

    for facility_id in expected_ids:
        label = prefix + facility_id
        station = {}
        for actor in by_tag.get(label, []):
            station[id(actor)] = actor
        label_actor = by_label.get(label)
        if label_actor is not None:
            station[id(label_actor)] = label_actor
        true_actors = by_id.get(facility_id, [])
        if len(true_actors) == 1:
            others = [a for a in station.values()
                      if id(a) != id(true_actors[0])]
            if others:
                check(False, "", "%s %s 真类已就位但站位上还有"
                      "多余 Actor %s（占位标记未删/手工重复摆放）："
                      "请删多余的，只留真类 %s"
                      % (noun, facility_id,
                         [actor_label(a) for a in others],
                         actor_label(true_actors[0])))
            else:
                check(True, "%s %s 真类 x1 (%s, %s=%s)"
                      % (noun, facility_id,
                         actor_label(true_actors[0]),
                         id_name, facility_id),
                      "")
            continue
        if len(true_actors) > 1:
            continue  # 重复已在上面 FAIL，不重复报
        station_true = [a for a in station.values()
                        if id(a) in id_of]
        if station_true:
            values = [id_of[id(a)] or "<空>" for a in station_true]
            check(False, "", "%s %s 站位真类 %s 的 %s 为 %s"
                  "（应为 %s）：填错/为空读档%s对不上号。"
                  "重跑 create_main_level.py（LEVEL_PATH 指向本关卡）"
                  "校正，或在细节面板改对"
                  % (noun, facility_id,
                     [actor_label(a) for a in station_true],
                     id_name, values, facility_id, save_note))
        elif station:
            markers = [a for a in station.values()
                       if placeholder_tag in actor_tags(a)]
            if markers:
                check(False, "", "%s %s 只有占位标记 %s，真类未"
                      "就位：先编译 C++（A%s），再跑 "
                      "create_main_level.py（LEVEL_PATH 指向本关卡）"
                      "自动替换标记并写 %s，或手工摆真类并填 "
                      "%s=%s；标记阶段%s"
                      % (noun, facility_id,
                         [actor_label(a) for a in markers],
                         class_name, id_name, id_name, facility_id,
                         placeholder_note))
            else:
                check(False, "", "%s %s 站位上是非真类 Actor %s"
                      "（应为 A%s 且 %s=%s）：删掉后重跑 "
                      "create_main_level.py 补齐，或手工摆真类并填对 "
                      "%s"
                      % (noun, facility_id,
                         [actor_label(a) for a in station.values()],
                         class_name, id_name, facility_id, id_name))
        else:
            check(False, "", "缺%s %s 真类（label %s / tag %s）："
                  "跑 create_main_level.py 补齐摆放（LEVEL_PATH 指向"
                  "本关卡）或手工摆真类并填 %s=%s"
                  % (noun, facility_id, label, label,
                     id_name, facility_id))

    # 手工额外设施：Id 非空唯一合法（存档同样按 Id 恢复）
    extras = [a for a in pool.values()
              if id_of.get(id(a)) and id_of[id(a)] not in expected_ids]
    if extras:
        report("PASS", "手工额外%s x%d（%s %s，非空唯一即"
               "合法，存档按 Id 恢复%s）"
               % (noun, len(extras), id_name,
                  sorted(id_of[id(a)] for a in extras), save_note))
    empty_extras = [a for a in pool.values()
                    if id(a) in id_of
                    and not id_of[id(a)]
                    and actor_label(a) not in
                    [prefix + c for c in expected_ids]]
    if empty_extras:
        report("WARN", "%s %s %s 为空：运行时按落点派生 "
               "%s<X>_<Y> 存档，认领不直观；请填唯一 %s"
               % (noun, [actor_label(a) for a in empty_extras],
                  id_name, derived_prefix, id_name))


def _check_root_cellars(by_class, by_label, by_tag):
    """营地地窖校验（口径见 EXPECTED["root_cellar_ids"]）。"""
    _check_id_facility(
        by_class, by_label, by_tag, "地窖",
        EXPECTED["root_cellar_class"], EXPECTED["root_cellar_ids"],
        EXPECTED["root_cellar_label_prefix"], "cellar_id", "CellarId",
        "窖内物品/新鲜度/耐久", "不能存取/保鲜", "RootCellar_Built_")


def _check_ferment_barrels(by_class, by_label, by_tag):
    """营地发酵桶校验（口径见 EXPECTED["ferment_barrel_ids"]）。"""
    _check_id_facility(
        by_class, by_label, by_tag, "发酵桶",
        EXPECTED["ferment_barrel_class"],
        EXPECTED["ferment_barrel_ids"],
        EXPECTED["ferment_barrel_label_prefix"], "barrel_id",
        "BarrelId", "批次/成酿/进度", "不能投料/发酵",
        "FermentBarrel_Built_")


def _check_candle_stands(by_class, by_label, by_tag):
    """
    营地烛台校验（口径见 EXPECTED["candle_stand_ids"]）：
    期望 StandId 各一真类（_check_id_facility 同口径），另核
    开局预置 initial_fuel_blocks/b_initial_lit 与摆放表一致
    ——预置点燃开局就引怪（点燃吸引加成 0.10）、蜡数漂移
    改开局教学量，均 FAIL；属性读不到 WARN 不误报。缺失/
    重复已由 _check_id_facility FAIL，预置核对只对恰好一台
    真类做，不重复报。
    """
    _check_id_facility(
        by_class, by_label, by_tag, "烛台",
        EXPECTED["candle_stand_class"],
        EXPECTED["candle_stand_ids"],
        EXPECTED["candle_stand_label_prefix"], "stand_id",
        "StandId", "燃料/点燃状态/耐久", "不能点燃/照明",
        "CandleStand_Built_")
    pool = by_class.get(EXPECTED["candle_stand_class"], [])
    for stand_id in EXPECTED["candle_stand_ids"]:
        matches = []
        for actor in pool:
            try:
                raw = actor.get_editor_property("stand_id")
            except Exception:  # noqa: BLE001
                continue
            if raw is not None and str(raw) == stand_id:
                matches.append(actor)
        if len(matches) != 1:
            continue  # 缺失/重复已 FAIL，不重复报
        actor = matches[0]
        try:
            fuel = int(actor.get_editor_property(
                "initial_fuel_blocks"))
        except Exception:  # noqa: BLE001 - 读不到 WARN 不误报
            report("WARN", "烛台 %s initial_fuel_blocks 读不到，"
                   "无法核对预置蜡数（期望 %d），请在细节面板"
                   "人工确认"
                   % (stand_id,
                      EXPECTED["candle_stand_initial_fuel_blocks"]))
        else:
            check(fuel == EXPECTED["candle_stand_initial_fuel_blocks"],
                  "烛台 %s initial_fuel_blocks=%d 与摆放表一致"
                  % (stand_id, fuel),
                  "烛台 %s initial_fuel_blocks=%d 与摆放表期望 "
                  "%d 不一致：重跑 create_main_level.py 校正，"
                  "或改摆放表与 EXPECTED 同步"
                  % (stand_id, fuel,
                     EXPECTED["candle_stand_initial_fuel_blocks"]))
        try:
            initial_lit = actor.get_editor_property("b_initial_lit")
        except Exception:  # noqa: BLE001 - 读不到 WARN 不误报
            report("WARN", "烛台 %s b_initial_lit 读不到，无法"
                   "核对开局不点燃（期望 False），请在细节面板"
                   "人工确认" % stand_id)
        else:
            check(not bool(initial_lit),
                  "烛台 %s b_initial_lit=False（开局不点燃、"
                  "不引怪）" % stand_id,
                  "烛台 %s b_initial_lit 非 False：开局点燃会"
                  "引怪（夜间吸引加成），重跑 "
                  "create_main_level.py 写回 False" % stand_id)


def _check_tanning_racks(by_class, by_label, by_tag):
    """营地鞣皮架校验（口径见 EXPECTED["tanning_rack_ids"]）。"""
    _check_id_facility(
        by_class, by_label, by_tag, "鞣皮架",
        EXPECTED["tanning_rack_class"],
        EXPECTED["tanning_rack_ids"],
        EXPECTED["tanning_rack_label_prefix"], "rack_id",
        "RackId", "架位/成品/耐久", "不能投料/鞣制",
        "TanningRack_Built_")


def _check_storage_chests(by_class, by_label, by_tag):
    """
    营地储物箱校验：期望 ChestId 各一真类（口径见
    EXPECTED["storage_chest_ids"]）。真类判定：能读到
    chest_id 属性（ALDStorageChest 本体或蓝图子类）；占位
    标记无此属性。ChestId 重复=读档串箱 FAIL，站位真类
    ChestId 为空=脚本没写对 FAIL，只剩标记/缺失=不能存取
    FAIL。手工额外储物箱 ChestId 非空唯一合法，只报数量；
    额外台 ChestId 为空 WARN（运行时按落点派生 Id 存档）。
    """
    expected_ids = EXPECTED["storage_chest_ids"]
    prefix = EXPECTED["storage_chest_label_prefix"]
    placeholder_tag = EXPECTED["placeholder_tag"]
    pool = {}
    for actor in by_class.get(EXPECTED["storage_chest_class"], []):
        pool[id(actor)] = actor
    for chest_id in expected_ids:
        label = prefix + chest_id
        for actor in by_tag.get(label, []):
            pool[id(actor)] = actor
        label_actor = by_label.get(label)
        if label_actor is not None:
            pool[id(label_actor)] = label_actor

    # 逐台读 ChestId：读不到属性=标记/手工非真类，读到空=真类未填
    chest_id_of = {}   # id(actor) -> ChestId 字符串（真类才有键）
    for actor in pool.values():
        try:
            raw = actor.get_editor_property("chest_id")
        except Exception:  # noqa: BLE001 - 无 chest_id 属性=非真类
            continue
        value = "" if raw is None else str(raw)
        chest_id_of[id(actor)] = "" if value == "None" else value

    by_chest_id = {}
    for actor in pool.values():
        value = chest_id_of.get(id(actor), "")
        if value:
            by_chest_id.setdefault(value, []).append(actor)
    for value, actors in sorted(by_chest_id.items()):
        if len(actors) > 1:
            check(False, "", "储物箱 ChestId=%s 重复 %d 台 %s：存档按 "
                  "ChestId 对号恢复内容，重复会串箱（后恢复的覆盖先的），"
                  "每台 ChestId 必须唯一"
                  % (value, len(actors),
                     [actor_label(a) for a in actors]))

    for chest_id in expected_ids:
        label = prefix + chest_id
        station = {}
        for actor in by_tag.get(label, []):
            station[id(actor)] = actor
        label_actor = by_label.get(label)
        if label_actor is not None:
            station[id(label_actor)] = label_actor
        true_actors = by_chest_id.get(chest_id, [])
        if len(true_actors) == 1:
            others = [a for a in station.values()
                      if id(a) != id(true_actors[0])]
            if others:
                check(False, "", "储物箱 %s 真类已就位但站位上还有"
                      "多余 Actor %s（占位标记未删/手工重复摆放）："
                      "请删多余的，只留真类 %s"
                      % (chest_id, [actor_label(a) for a in others],
                         actor_label(true_actors[0])))
            else:
                check(True, "储物箱 %s 真类 x1 (%s, ChestId=%s)"
                      % (chest_id, actor_label(true_actors[0]),
                         chest_id),
                      "")
            continue
        if len(true_actors) > 1:
            continue  # 重复已在上面 FAIL，不重复报
        station_true = [a for a in station.values()
                        if id(a) in chest_id_of]
        if station_true:
            values = [chest_id_of[id(a)] or "<空>"
                      for a in station_true]
            check(False, "", "储物箱 %s 站位真类 %s 的 ChestId 为 %s"
                  "（应为 %s）：填错/为空读档内容对不上号。"
                  "重跑 create_main_level.py（LEVEL_PATH 指向本关卡）"
                  "校正，或在细节面板改对"
                  % (chest_id,
                     [actor_label(a) for a in station_true],
                     values, chest_id))
        elif station:
            markers = [a for a in station.values()
                       if placeholder_tag in actor_tags(a)]
            if markers:
                check(False, "", "储物箱 %s 只有占位标记 %s，真类未"
                      "就位：先编译 C++（ALDStorageChest），再跑 "
                      "create_main_level.py（LEVEL_PATH 指向本关卡）"
                      "自动替换标记并写 ChestId，或手工摆真类并填 "
                      "ChestId=%s；标记阶段不能存取物品"
                      % (chest_id,
                         [actor_label(a) for a in markers],
                         chest_id))
            else:
                check(False, "", "储物箱 %s 站位上是非真类 Actor %s"
                      "（应为 ALDStorageChest 且 ChestId=%s）：删掉后重跑 "
                      "create_main_level.py 补齐，或手工摆真类并填对 "
                      "ChestId"
                      % (chest_id,
                         [actor_label(a) for a in station.values()],
                         chest_id))
        else:
            check(False, "", "缺储物箱 %s 真类（label %s / tag %s）："
                  "跑 create_main_level.py 补齐摆放（LEVEL_PATH 指向"
                  "本关卡）或手工摆真类并填 ChestId=%s"
                  % (chest_id, label, label, chest_id))

    # 手工额外收集器：ChestId 非空唯一合法（存档同样按 Id 恢复）
    extras = [a for a in pool.values()
              if chest_id_of.get(id(a))
              and chest_id_of[id(a)] not in expected_ids]
    if extras:
        report("PASS", "手工额外储物箱 x%d（ChestId %s，非空唯一即"
               "合法，存档按 Id 恢复内容）"
               % (len(extras),
                  sorted(chest_id_of[id(a)] for a in extras)))
    empty_extras = [a for a in pool.values()
                    if id(a) in chest_id_of
                    and not chest_id_of[id(a)]
                    and actor_label(a) not in
                    [prefix + c for c in expected_ids]]
    if empty_extras:
        report("WARN", "储物箱 %s ChestId 为空：运行时按落点派生 "
               "StorageChest_Built_<X>_<Y> 存档，认领不直观；"
               "请填唯一 ChestId"
               % [actor_label(a) for a in empty_extras])


def _check_wandering_traders(by_class, by_label, by_tag):
    """
    游商校验：期望 TraderId 各一真类（口径见
    EXPECTED["wandering_trader_ids"]）。真类判定：能读到
    trader_id 属性（ALDWanderingTrader 本体或蓝图子类）；占位
    标记无此属性。TraderId 重复=同名认领 FAIL，站位真类
    TraderId 为空=脚本没写对 FAIL，只剩标记/缺失=不能交易
    FAIL。手工额外游商 TraderId 非空唯一合法，只报数量；
    额外名 TraderId 为空 WARN。
    """
    expected_ids = EXPECTED["wandering_trader_ids"]
    prefix = EXPECTED["wandering_trader_label_prefix"]
    placeholder_tag = EXPECTED["placeholder_tag"]
    pool = {}
    for actor in by_class.get(EXPECTED["wandering_trader_class"], []):
        pool[id(actor)] = actor
    for trader_id in expected_ids:
        label = prefix + trader_id
        for actor in by_tag.get(label, []):
            pool[id(actor)] = actor
        label_actor = by_label.get(label)
        if label_actor is not None:
            pool[id(label_actor)] = label_actor

    # 逐名读 TraderId：读不到属性=标记/手工非真类，读到空=真类未填
    trader_id_of = {}   # id(actor) -> TraderId 字符串（真类才有键）
    for actor in pool.values():
        try:
            raw = actor.get_editor_property("trader_id")
        except Exception:  # noqa: BLE001 - 无 trader_id 属性=非真类
            continue
        value = "" if raw is None else str(raw)
        trader_id_of[id(actor)] = "" if value == "None" else value

    by_trader_id = {}
    for actor in pool.values():
        value = trader_id_of.get(id(actor), "")
        if value:
            by_trader_id.setdefault(value, []).append(actor)
    for value, actors in sorted(by_trader_id.items()):
        if len(actors) > 1:
            check(False, "", "游商 TraderId=%s 重复 %d 名 %s：同名认领"
                  "会让校验/摆放对不上号，每名游商 TraderId 必须唯一"
                  % (value, len(actors),
                     [actor_label(a) for a in actors]))

    for trader_id in expected_ids:
        label = prefix + trader_id
        station = {}
        for actor in by_tag.get(label, []):
            station[id(actor)] = actor
        label_actor = by_label.get(label)
        if label_actor is not None:
            station[id(label_actor)] = label_actor
        true_actors = by_trader_id.get(trader_id, [])
        if len(true_actors) == 1:
            others = [a for a in station.values()
                      if id(a) != id(true_actors[0])]
            if others:
                check(False, "", "游商 %s 真类已就位但站位上还有"
                      "多余 Actor %s（占位标记未删/手工重复摆放）："
                      "请删多余的，只留真类 %s"
                      % (trader_id, [actor_label(a) for a in others],
                         actor_label(true_actors[0])))
            else:
                check(True, "游商 %s 真类 x1 (%s, TraderId=%s)"
                      % (trader_id, actor_label(true_actors[0]),
                         trader_id),
                      "")
            continue
        if len(true_actors) > 1:
            continue  # 重复已在上面 FAIL，不重复报
        station_true = [a for a in station.values()
                        if id(a) in trader_id_of]
        if station_true:
            values = [trader_id_of[id(a)] or "<空>"
                      for a in station_true]
            check(False, "", "游商 %s 站位真类 %s 的 TraderId 为 %s"
                  "（应为 %s）：填错/为空认领对不上号。"
                  "重跑 create_main_level.py（LEVEL_PATH 指向本关卡）"
                  "校正，或在细节面板改对"
                  % (trader_id,
                     [actor_label(a) for a in station_true],
                     values, trader_id))
        elif station:
            markers = [a for a in station.values()
                       if placeholder_tag in actor_tags(a)]
            if markers:
                check(False, "", "游商 %s 只有占位标记 %s，真类未"
                      "就位：先编译 C++（ALDWanderingTrader），再跑 "
                      "create_main_level.py（LEVEL_PATH 指向本关卡）"
                      "自动替换标记并写 TraderId，或手工摆真类并填 "
                      "TraderId=%s；标记阶段不能交易"
                      % (trader_id,
                         [actor_label(a) for a in markers],
                         trader_id))
            else:
                check(False, "", "游商 %s 站位上是非真类 Actor %s"
                      "（应为 ALDWanderingTrader 且 TraderId=%s）："
                      "删掉后重跑 create_main_level.py 补齐，或手工"
                      "摆真类并填对 TraderId"
                      % (trader_id,
                         [actor_label(a) for a in station.values()],
                         trader_id))
        else:
            check(False, "", "缺游商 %s 真类（label %s / tag %s）："
                  "跑 create_main_level.py 补齐摆放（LEVEL_PATH 指向"
                  "本关卡）或手工摆真类并填 TraderId=%s"
                  % (trader_id, label, label, trader_id))

    # 手工额外游商：TraderId 非空唯一合法（多摊位各自交易）
    extras = [a for a in pool.values()
              if trader_id_of.get(id(a))
              and trader_id_of[id(a)] not in expected_ids]
    if extras:
        report("PASS", "手工额外游商 x%d（TraderId %s，非空唯一即"
               "合法）"
               % (len(extras),
                  sorted(trader_id_of[id(a)] for a in extras)))
    empty_extras = [a for a in pool.values()
                    if id(a) in trader_id_of
                    and not trader_id_of[id(a)]
                    and actor_label(a) not in
                    [prefix + t for t in expected_ids]]
    if empty_extras:
        report("WARN", "游商 %s TraderId 为空：认领不直观，"
               "请填唯一 TraderId"
               % [actor_label(a) for a in empty_extras])


def _check_companion_dog(by_class, by_label, by_tag):
    """
    伙伴犬校验：恰好 1 只真类（口径见 EXPECTED
    ["companion_dog_label"]）。真类判定：类名为
    LDCompanionDog，或能读到犬专属属性 hunger_decay_per_sec
    （蓝图子类类名不同但属性在；占位标记无此属性）。候选池 =
    真类 ∪ label/tag LD_CompanionDog 的站位 Actor：池空=缺失
    FAIL，池内真类 !=1（0 只只有标记/手工非真类、或 >1 只
    重复）FAIL，真类 1 只但站位还有多余 Actor（标记未删）FAIL。
    """
    label = EXPECTED["companion_dog_label"]
    placeholder_tag = EXPECTED["placeholder_tag"]
    pool = {}
    for actor in by_class.get(EXPECTED["companion_dog_class"], []):
        pool[id(actor)] = actor
    for actor in by_tag.get(label, []):
        pool[id(actor)] = actor
    label_actor = by_label.get(label)
    if label_actor is not None:
        pool[id(label_actor)] = label_actor

    def _is_true_dog(actor):
        if actor_class_name(actor) == EXPECTED["companion_dog_class"]:
            return True
        try:
            actor.get_editor_property("hunger_decay_per_sec")
        except Exception:  # noqa: BLE001 - 无犬专属属性=非真类
            return False
        return True

    true_dogs = [a for a in pool.values() if _is_true_dog(a)]
    if len(true_dogs) == 1:
        others = [a for a in pool.values()
                  if id(a) != id(true_dogs[0])]
        if others:
            check(False, "", "伙伴犬真类已就位但站位上还有多余 "
                  "Actor %s（占位标记未删/手工重复摆放）：请删多余"
                  "的，只留真类 %s（存档 v13 只认一只）"
                  % ([actor_label(a) for a in others],
                     actor_label(true_dogs[0])))
        else:
            check(True, "伙伴犬真类 x1 (%s)" % actor_label(true_dogs[0]),
                  "")
        return
    if len(true_dogs) > 1:
        check(False, "", "伙伴犬真类重复 %d 只 %s：全图恰好 1 只"
              "（存档 v13 单结构体只认一只，多摆会串状态），"
              "请删到只剩 label/tag %s 的一只"
              % (len(true_dogs),
                 [actor_label(a) for a in true_dogs], label))
        return
    if pool:
        markers = [a for a in pool.values()
                   if placeholder_tag in actor_tags(a)]
        if markers:
            check(False, "", "伙伴犬只有占位标记 %s，真类未就位："
                  "先编译 C++（ALDCompanionDog），再跑 "
                  "create_main_level.py（LEVEL_PATH 指向本关卡）"
                  "自动替换标记，或手工摆真类并打 label/tag %s；"
                  "标记阶段不能喂食收服"
                  % ([actor_label(a) for a in markers], label))
        else:
            check(False, "", "伙伴犬站位上是非真类 Actor %s（应为 "
                  "ALDCompanionDog）：删掉后重跑 "
                  "create_main_level.py 补齐，或手工摆真类并打 "
                  "label/tag %s"
                  % ([actor_label(a) for a in pool.values()], label))
    else:
        check(False, "", "缺伙伴犬真类（label %s / tag %s）：跑 "
              "create_main_level.py 补齐摆放（LEVEL_PATH 指向本"
              "关卡）或手工摆真类并打 label/tag %s"
              % (label, label, label))


def _check_airdrop_event(by_class, by_label, by_tag):
    """
    空投事件校验：恰好 1 个真类（口径见 EXPECTED
    ["airdrop_event_label"]）。真类判定：类名为
    LDAirdropEvent，或能读到空投专属属性 landed_seconds
    （蓝图子类类名不同但属性在；占位标记无此属性）。候选池 =
    真类 ∪ label/tag LD_AirdropEvent 的站位 Actor：池空=缺失
    FAIL，池内真类 !=1（0 个只有标记/手工非真类、或 >1 个
    重复）FAIL，真类 1 个但站位还有多余 Actor（标记未删）
    FAIL。真类就位后另查 CampCenter/CampSafeRadius 与期望
    （原点/2500cm，与刷怪导演同一组值）是否一致，漂移只
    WARN、读不到属性也 WARN 不误报。
    """
    label = EXPECTED["airdrop_event_label"]
    placeholder_tag = EXPECTED["placeholder_tag"]
    pool = {}
    for actor in by_class.get(EXPECTED["airdrop_event_class"], []):
        pool[id(actor)] = actor
    for actor in by_tag.get(label, []):
        pool[id(actor)] = actor
    label_actor = by_label.get(label)
    if label_actor is not None:
        pool[id(label_actor)] = label_actor

    def _is_true_airdrop(actor):
        if actor_class_name(actor) == EXPECTED["airdrop_event_class"]:
            return True
        try:
            actor.get_editor_property("landed_seconds")
        except Exception:  # noqa: BLE001 - 无空投专属属性=非真类
            return False
        return True

    true_events = [a for a in pool.values() if _is_true_airdrop(a)]
    if len(true_events) == 1:
        others = [a for a in pool.values()
                  if id(a) != id(true_events[0])]
        if others:
            check(False, "", "空投事件真类已就位但站位上还有多余 "
                  "Actor %s（占位标记未删/手工重复摆放）：请删多余"
                  "的，只留真类 %s（全图恰好 1 个）"
                  % ([actor_label(a) for a in others],
                     actor_label(true_events[0])))
            return
        check(True, "空投事件真类 x1 (%s)"
              % actor_label(true_events[0]), "")
        # 营地安全区口径：与刷怪导演同一组值才不会把空投落进
        # 安全区；漂移 WARN 不 FAIL（两处一起手调合法），
        # 属性读不到同样 WARN（拿不准不误报，见脚本头）。
        try:
            center = true_events[0].get_editor_property("camp_center")
            radius = float(true_events[0].get_editor_property(
                "camp_safe_radius"))
            expected_center = EXPECTED["airdrop_camp_center"]
            drift = max(abs(float(center.x) - expected_center[0]),
                        abs(float(center.y) - expected_center[1]),
                        abs(float(center.z) - expected_center[2]))
            check(drift <= 1.0 and abs(
                      radius - EXPECTED["airdrop_camp_safe_radius"])
                  < 1.0,
                  "空投营地安全区 CampCenter=(%.0f, %.0f, %.0f) "
                  "半径 %.0fcm（与刷怪导演同一组值）"
                  % (float(center.x), float(center.y),
                     float(center.z), radius),
                  "空投 CampCenter/CampSafeRadius 与期望（原点/"
                  "%.0fcm）不一致：确认与关卡里 ALDSpawnDirector "
                  "填的是同一组值，否则空投可能落进营地安全区"
                  % EXPECTED["airdrop_camp_safe_radius"],
                  warn_only=True)
        except Exception as exc:  # noqa: BLE001 - 读不到不误报 FAIL
            report("WARN", "空投 CampCenter/CampSafeRadius 读不到"
                   "（%s），请在细节面板核对与刷怪导演同一组值"
                   % exc)
        return
    if len(true_events) > 1:
        check(False, "", "空投事件真类重复 %d 个 %s：全图恰好 1 个"
              "（单 Actor 调度+箱体、同屏最多一轮，副实例运行时"
              "自动停用易误判），请删到只剩 label/tag %s 的一个"
              % (len(true_events),
                 [actor_label(a) for a in true_events], label))
        return
    if pool:
        markers = [a for a in pool.values()
                   if placeholder_tag in actor_tags(a)]
        if markers:
            check(False, "", "空投事件只有占位标记 %s，真类未就位："
                  "先编译 C++（ALDAirdropEvent），再跑 "
                  "create_main_level.py（LEVEL_PATH 指向本关卡）"
                  "自动替换标记，或手工摆真类并打 label/tag %s；"
                  "标记阶段不会排期投放"
                  % ([actor_label(a) for a in markers], label))
        else:
            check(False, "", "空投事件站位上是非真类 Actor %s（应为 "
                  "ALDAirdropEvent）：删掉后重跑 "
                  "create_main_level.py 补齐，或手工摆真类并打 "
                  "label/tag %s"
                  % ([actor_label(a) for a in pool.values()], label))
    else:
        check(False, "", "缺空投事件真类（label %s / tag %s）：跑 "
              "create_main_level.py 补齐摆放（LEVEL_PATH 指向本"
              "关卡）或手工摆真类并打 label/tag %s"
              % (label, label, label))


def _check_distress_signal(by_class, by_label, by_tag):
    """
    无线电求救事件校验：恰好 1 个真类（口径见 EXPECTED
    ["distress_signal_label"]）。真类判定：类名为
    LDDistressSignal，或能读到求救专属属性 rescue_seconds
    （蓝图子类类名不同但属性在；占位标记无此属性）。候选
    池 = 真类 ∪ label/tag LD_DistressSignal 的站位 Actor：
    池空=缺失 FAIL，池内真类 !=1（0 个只有标记/手工非真
    类、或 >1 个重复）FAIL，真类 1 个但站位还有多余 Actor
    （标记未删）FAIL。真类就位后另查 CampCenter 与期望
    （原点，与刷怪导演同一组值）是否一致，漂移只 WARN、
    读不到属性也 WARN 不误报。
    """
    label = EXPECTED["distress_signal_label"]
    placeholder_tag = EXPECTED["placeholder_tag"]
    pool = {}
    for actor in by_class.get(EXPECTED["distress_signal_class"], []):
        pool[id(actor)] = actor
    for actor in by_tag.get(label, []):
        pool[id(actor)] = actor
    label_actor = by_label.get(label)
    if label_actor is not None:
        pool[id(label_actor)] = label_actor

    def _is_true_distress(actor):
        if actor_class_name(actor) == EXPECTED["distress_signal_class"]:
            return True
        try:
            actor.get_editor_property("rescue_seconds")
        except Exception:  # noqa: BLE001 - 无求救专属属性=非真类
            return False
        return True

    true_events = [a for a in pool.values() if _is_true_distress(a)]
    if len(true_events) == 1:
        others = [a for a in pool.values()
                  if id(a) != id(true_events[0])]
        if others:
            check(False, "", "无线电求救事件真类已就位但站位上还有多余 "
                  "Actor %s（占位标记未删/手工重复摆放）：请删多余"
                  "的，只留真类 %s（全图恰好 1 个）"
                  % ([actor_label(a) for a in others],
                     actor_label(true_events[0])))
            return
        check(True, "无线电求救事件真类 x1 (%s)"
              % actor_label(true_events[0]), "")
        # 营地中心口径：与刷怪导演同一组值（救援居民生成点
        # 基准）；漂移 WARN 不 FAIL，属性读不到同样 WARN。
        try:
            center = true_events[0].get_editor_property("camp_center")
            expected_center = EXPECTED["distress_camp_center"]
            drift = max(abs(float(center.x) - expected_center[0]),
                        abs(float(center.y) - expected_center[1]),
                        abs(float(center.z) - expected_center[2]))
            check(drift <= 1.0,
                  "求救事件营地中心 CampCenter=(%.0f, %.0f, %.0f)"
                  "（与刷怪导演同一组值）"
                  % (float(center.x), float(center.y),
                     float(center.z)),
                  "求救事件 CampCenter 与期望（原点）不一致：确认与"
                  "关卡里 ALDSpawnDirector 填的是同一组值，否则救援"
                  "居民会生成到营地外",
                  warn_only=True)
        except Exception as exc:  # noqa: BLE001 - 读不到不误报 FAIL
            report("WARN", "求救事件 CampCenter 读不到"
                   "（%s），请在细节面板核对与刷怪导演同一组值"
                   % exc)
        return
    if len(true_events) > 1:
        check(False, "", "无线电求救事件真类重复 %d 个 %s：全图恰好 1 个"
              "（同一时间至多一个事件，副实例运行时自动停用易误判），"
              "请删到只剩 label/tag %s 的一个"
              % (len(true_events),
                 [actor_label(a) for a in true_events], label))
        return
    if pool:
        markers = [a for a in pool.values()
                   if placeholder_tag in actor_tags(a)]
        if markers:
            check(False, "", "无线电求救事件只有占位标记 %s，真类未就位："
                  "先编译 C++（ALDDistressSignal），再跑 "
                  "create_main_level.py（LEVEL_PATH 指向本关卡）"
                  "自动替换标记，或手工摆真类并打 label/tag %s；"
                  "标记阶段不会排期触发"
                  % ([actor_label(a) for a in markers], label))
        else:
            check(False, "", "无线电求救事件站位上是非真类 Actor %s（应为 "
                  "ALDDistressSignal）：删掉后重跑 "
                  "create_main_level.py 补齐，或手工摆真类并打 "
                  "label/tag %s"
                  % ([actor_label(a) for a in pool.values()], label))
    else:
        check(False, "", "缺无线电求救事件真类（label %s / tag %s）：跑 "
              "create_main_level.py 补齐摆放（LEVEL_PATH 指向本"
              "关卡）或手工摆真类并打 label/tag %s"
              % (label, label, label))


def _check_defense_traps(by_class, by_label, by_tag):
    """
    营地防御陷阱校验：尖刺/绊索期望 Id 各一真类（口径见
    EXPECTED["spike_trap_ids"] / ["tripwire_alarm_ids"]，FAIL
    口径对齐雨水收集器）。真类判定：能读到 trap_id/alarm_id
    属性；占位标记无此属性。Id 重复=读档串座/串道 FAIL，站位
    真类 Id 为空=脚本没写对 FAIL，只剩标记/缺失=不能扎伤/
    报警 FAIL。手工额外陷阱 Id 非空唯一合法，只报数量；额外
    座/道 Id 为空 WARN（运行时按落点派生 Id 存档）。绊索另查
    b_one_shot 与摆放表一致（漂移 FAIL、读不到 WARN）与
    LocationLabel 非空（为空 WARN）。
    """
    placeholder_tag = EXPECTED["placeholder_tag"]
    # (中文名, 类名, 期望 Id 列表, label 前缀, Id 属性名,
    #  C++ 类名, 派生 Id 前缀, 失效后果文案)
    kinds = [
        ("尖刺陷阱", EXPECTED["spike_trap_class"],
         EXPECTED["spike_trap_ids"],
         EXPECTED["spike_trap_label_prefix"], "trap_id",
         "ALDSpikeTrap", "SpikeTrap_Built_<X>_<Y>", "不能扎伤"),
        ("绊索警报", EXPECTED["tripwire_alarm_class"],
         EXPECTED["tripwire_alarm_ids"],
         EXPECTED["tripwire_alarm_label_prefix"], "alarm_id",
         "ALDTripwireAlarm", "TripwireAlarm_Built_<X>_<Y>",
         "不能报警"),
    ]
    for (kind_name, class_name, expected_ids, prefix, id_prop,
         cpp_class, derived_prefix, dead_text) in kinds:
        pool = {}
        for actor in by_class.get(class_name, []):
            pool[id(actor)] = actor
        for expected_id in expected_ids:
            label = prefix + expected_id
            for actor in by_tag.get(label, []):
                pool[id(actor)] = actor
            label_actor = by_label.get(label)
            if label_actor is not None:
                pool[id(label_actor)] = label_actor

        id_of = {}  # id(actor) -> Id 字符串（真类才有键）
        for actor in pool.values():
            try:
                raw = actor.get_editor_property(id_prop)
            except Exception:  # noqa: BLE001 - 无 Id 属性=非真类
                continue
            value = "" if raw is None else str(raw)
            id_of[id(actor)] = "" if value == "None" else value

        by_expected_id = {}
        for actor in pool.values():
            value = id_of.get(id(actor), "")
            if value:
                by_expected_id.setdefault(value, []).append(actor)
        for value, actors in sorted(by_expected_id.items()):
            if len(actors) > 1:
                check(False, "", "%s Id=%s 重复 %d 个 %s：存档按 Id "
                      "对号恢复状态，重复会串台（后恢复的覆盖先的），"
                      "每个 Id 必须唯一"
                      % (kind_name, value, len(actors),
                         [actor_label(a) for a in actors]))

        for expected_id in expected_ids:
            label = prefix + expected_id
            station = {}
            for actor in by_tag.get(label, []):
                station[id(actor)] = actor
            label_actor = by_label.get(label)
            if label_actor is not None:
                station[id(label_actor)] = label_actor
            true_actors = by_expected_id.get(expected_id, [])
            if len(true_actors) == 1:
                others = [a for a in station.values()
                          if id(a) != id(true_actors[0])]
                if others:
                    check(False, "", "%s %s 真类已就位但站位上还有"
                          "多余 Actor %s（占位标记未删/手工重复摆放）："
                          "请删多余的，只留真类 %s"
                          % (kind_name, expected_id,
                             [actor_label(a) for a in others],
                             actor_label(true_actors[0])))
                else:
                    check(True, "%s %s 真类 x1 (%s, Id=%s)"
                          % (kind_name, expected_id,
                             actor_label(true_actors[0]), expected_id),
                          "")
                if kind == "蜂箱":
                    try:
                        initial = true_actors[0].get_editor_property(
                            "b_initial_colony")
                    except Exception:  # noqa: BLE001
                        check(False, "", "蜂箱 %s b_initial_colony "
                              "读不到（应为 True 开局已安家）：重跑 "
                              "create_main_level.py 写回，或在细节"
                              "面板勾选" % expected_id)
                    else:
                        check(bool(initial),
                              "蜂箱 %s b_initial_colony=True（开局已安家）"
                              % expected_id,
                              "蜂箱 %s b_initial_colony 非 True：开局"
                              "秋季野蜂群不安家，预置箱须已安家，重跑 "
                              "create_main_level.py 写回" % expected_id)
                continue
            if len(true_actors) > 1:
                continue  # 重复已在上面 FAIL，不重复报
            station_true = [a for a in station.values()
                            if id(a) in id_of]
            if station_true:
                values = [id_of[id(a)] or "<空>" for a in station_true]
                check(False, "", "%s %s 站位真类 %s 的 Id 为 %s"
                      "（应为 %s）：填错/为空读档状态对不上号。"
                      "重跑 create_main_level.py（LEVEL_PATH 指向"
                      "本关卡）校正，或在细节面板改对"
                      % (kind_name, expected_id,
                         [actor_label(a) for a in station_true],
                         values, expected_id))
            elif station:
                markers = [a for a in station.values()
                           if placeholder_tag in actor_tags(a)]
                if markers:
                    check(False, "", "%s %s 只有占位标记 %s，真类未"
                          "就位：先编译 C++（%s），再跑 "
                          "create_main_level.py（LEVEL_PATH 指向"
                          "本关卡）自动替换标记并写 Id，或手工摆"
                          "真类并填 Id=%s；标记阶段%s"
                          % (kind_name, expected_id,
                             [actor_label(a) for a in markers],
                             cpp_class, expected_id, dead_text))
                else:
                    check(False, "", "%s %s 站位上是非真类 Actor %s"
                          "（应为 %s 且 Id=%s）：删掉后重跑 "
                          "create_main_level.py 补齐，或手工摆真类"
                          "并填对 Id"
                          % (kind_name, expected_id,
                             [actor_label(a) for a in station.values()],
                             cpp_class, expected_id))
            else:
                check(False, "", "缺%s %s 真类（label %s / tag %s）："
                      "跑 create_main_level.py 补齐摆放（LEVEL_PATH "
                      "指向本关卡）或手工摆真类并填 Id=%s"
                      % (kind_name, expected_id, label, label,
                         expected_id))

        extras = [a for a in pool.values()
                  if id_of.get(id(a))
                  and id_of[id(a)] not in expected_ids]
        if extras:
            report("PASS", "手工额外%s x%d（Id %s，非空唯一即合法，"
                   "存档按 Id 恢复状态）"
                   % (kind_name, len(extras),
                      sorted(id_of[id(a)] for a in extras)))
        empty_extras = [a for a in pool.values()
                        if id(a) in id_of and not id_of[id(a)]
                        and actor_label(a) not in
                        [prefix + i for i in expected_ids]]
        if empty_extras:
            report("WARN", "%s %s Id 为空：运行时按落点派生 %s "
                   "存档，认领不直观；请填唯一 Id"
                   % (kind_name,
                      [actor_label(a) for a in empty_extras],
                      derived_prefix))

    # 绊索配置漂移：b_one_shot 与摆放表不一致 FAIL（一次性/
    # 冷却语义与读档武装状态都变），读不到 WARN 不误报；
    # LocationLabel 为空 WARN（Toast 文案无位置名）。
    alarm_pool = by_class.get(EXPECTED["tripwire_alarm_class"], [])
    for alarm_id, expected_one_shot in \
            sorted(EXPECTED["tripwire_one_shot"].items()):
        matches = []
        for actor in alarm_pool:
            try:
                raw = actor.get_editor_property("alarm_id")
            except Exception:  # noqa: BLE001
                continue
            if raw is not None and str(raw) == alarm_id:
                matches.append(actor)
        if len(matches) != 1:
            continue  # 缺失/重复已在上方 FAIL，不重复报
        actor = matches[0]
        try:
            actual_one_shot = actor.get_editor_property("b_one_shot")
        except Exception:  # noqa: BLE001 - 读不到 WARN 不误报
            report("WARN", "绊索警报 %s b_one_shot 读不到，无法核对"
                   "一次性配置（期望 %s），请在细节面板人工确认"
                   % (alarm_id, expected_one_shot))
        else:
            check(bool(actual_one_shot) == expected_one_shot,
                  "绊索警报 %s b_one_shot=%s 与摆放表一致"
                  % (alarm_id, expected_one_shot),
                  "绊索警报 %s b_one_shot=%s 与摆放表期望 %s 不一致："
                  "重跑 create_main_level.py 校正，或改摆放表与 "
                  "EXPECTED 同步（一次性/冷却语义不同）"
                  % (alarm_id, actual_one_shot, expected_one_shot))
        try:
            location_label = actor.get_editor_property("location_label")
        except Exception:  # noqa: BLE001
            location_label = None
        if location_label is None or not str(location_label).strip():
            report("WARN", "绊索警报 %s LocationLabel 为空：Toast "
                   "绑定后文案无位置名，请填（如「营地南门外」）"
                   % alarm_id)


def _check_motorcycles(by_class, by_label, by_tag):
    """
    营地摩托车校验：期望 MotorcycleId 各一真类（口径见
    EXPECTED["motorcycle_ids"]）。真类判定：能读到
    motorcycle_id 属性；占位标记无此属性。MotorcycleId 重复=
    读档串车 FAIL，站位真类为空 FAIL，只剩标记/缺失=不能
    骑乘 FAIL。手工额外摩托 MotorcycleId 非空唯一合法，只报
    数量；额外台为空 WARN（运行时按落点派生 Id 存档）。
    """
    expected_ids = EXPECTED["motorcycle_ids"]
    prefix = EXPECTED["motorcycle_label_prefix"]
    placeholder_tag = EXPECTED["placeholder_tag"]
    pool = {}
    for actor in by_class.get(EXPECTED["motorcycle_class"], []):
        pool[id(actor)] = actor
    for motorcycle_id in expected_ids:
        label = prefix + motorcycle_id
        for actor in by_tag.get(label, []):
            pool[id(actor)] = actor
        label_actor = by_label.get(label)
        if label_actor is not None:
            pool[id(label_actor)] = label_actor

    motorcycle_id_of = {}
    for actor in pool.values():
        try:
            raw = actor.get_editor_property("motorcycle_id")
        except Exception:  # noqa: BLE001 - 无 motorcycle_id 属性=非真类
            continue
        value = "" if raw is None else str(raw)
        motorcycle_id_of[id(actor)] = "" if value == "None" else value

    by_motorcycle_id = {}
    for actor in pool.values():
        value = motorcycle_id_of.get(id(actor), "")
        if value:
            by_motorcycle_id.setdefault(value, []).append(actor)
    for value, actors in sorted(by_motorcycle_id.items()):
        if len(actors) > 1:
            check(False, "", "摩托车 MotorcycleId=%s 重复 %d 台 %s：存档按 "
                  "MotorcycleId 对号恢复位置/燃料/耐久，重复会串车，"
                  "每台 MotorcycleId 必须唯一"
                  % (value, len(actors),
                     [actor_label(a) for a in actors]))

    for motorcycle_id in expected_ids:
        label = prefix + motorcycle_id
        station = {}
        for actor in by_tag.get(label, []):
            station[id(actor)] = actor
        label_actor = by_label.get(label)
        if label_actor is not None:
            station[id(label_actor)] = label_actor
        true_actors = by_motorcycle_id.get(motorcycle_id, [])
        if len(true_actors) == 1:
            others = [a for a in station.values()
                      if id(a) != id(true_actors[0])]
            if others:
                check(False, "", "摩托车 %s 真类已就位但站位上还有"
                      "多余 Actor %s（占位标记未删/手工重复摆放）："
                      "请删多余的，只留真类 %s"
                      % (motorcycle_id, [actor_label(a) for a in others],
                         actor_label(true_actors[0])))
            else:
                check(True, "摩托车 %s 真类 x1 (%s, MotorcycleId=%s)"
                      % (motorcycle_id, actor_label(true_actors[0]),
                         motorcycle_id),
                      "")
            continue
        if len(true_actors) > 1:
            continue  # 重复已在上面 FAIL，不重复报
        station_true = [a for a in station.values()
                        if id(a) in motorcycle_id_of]
        if station_true:
            values = [motorcycle_id_of[id(a)] or "<空>"
                      for a in station_true]
            check(False, "", "摩托车 %s 站位真类 %s 的 MotorcycleId 为 %s"
                  "（应为 %s）：填错/为空读档位置/燃料/耐久对不上号。"
                  "重跑 create_main_level.py（LEVEL_PATH 指向本关卡）"
                  "校正，或在细节面板改对"
                  % (motorcycle_id,
                     [actor_label(a) for a in station_true],
                     values, motorcycle_id))
        elif station:
            markers = [a for a in station.values()
                       if placeholder_tag in actor_tags(a)]
            if markers:
                check(False, "", "摩托车 %s 只有占位标记 %s，真类未"
                      "就位：先编译 C++（ALDMotorcycle），再跑 "
                      "create_main_level.py（LEVEL_PATH 指向本关卡）"
                      "自动替换标记并写 MotorcycleId，或手工摆真类并填 "
                      "MotorcycleId=%s；标记阶段不能骑乘"
                      % (motorcycle_id,
                         [actor_label(a) for a in markers],
                         motorcycle_id))
            else:
                check(False, "", "摩托车 %s 站位上是非真类 Actor %s"
                      "（应为 ALDMotorcycle 且 MotorcycleId=%s）：删掉后重跑 "
                      "create_main_level.py 补齐，或手工摆真类并填对 "
                      "MotorcycleId"
                      % (motorcycle_id,
                         [actor_label(a) for a in station.values()],
                         motorcycle_id))
        else:
            check(False, "", "缺摩托车 %s 真类（label %s / tag %s）："
                  "跑 create_main_level.py 补齐摆放（LEVEL_PATH 指向"
                  "本关卡）或手工摆真类并填 MotorcycleId=%s"
                  % (motorcycle_id, label, label, motorcycle_id))

    extras = [a for a in pool.values()
              if motorcycle_id_of.get(id(a), "")
              and motorcycle_id_of[id(a)] not in expected_ids]
    if extras:
        report("INFO", "手工额外摩托车 %d 台（MotorcycleId 非空唯一，"
               "存档同样按 Id 恢复）: %s"
               % (len(extras), [actor_label(a) for a in extras]))
    empty_extras = [a for a in pool.values()
                    if id(a) in motorcycle_id_of
                    and not motorcycle_id_of[id(a)]]
    # 站位真类为空已在上面 FAIL；这里只 WARN 非站位额外台
    station_labels = set(prefix + i for i in expected_ids)
    empty_extras = [a for a in empty_extras
                    if actor_label(a) not in station_labels]
    if empty_extras:
        report("WARN", "额外摩托车 %d 台 MotorcycleId 为空 %s：运行时 "
               "BeginPlay 按落点派生 Id 能存档，但认领不直观，"
               "建议在细节面板填唯一 MotorcycleId"
               % (len(empty_extras),
                  [actor_label(a) for a in empty_extras]))


def _check_camp_fast_travel_sign(by_class, by_label, by_tag):
    """
    营地快速旅行路牌校验：营地牌 SignId=FT_CAMP 恰好 1 块
    真类、ZoneId=ZONE_CAMP（口径见
    EXPECTED["fast_travel_camp_sign_id"]）。真类判定：能读到
    sign_id 属性；占位标记无此属性。SignId 重复=注册表先到
    者占册、存档对号混乱 FAIL，站位真类为空 FAIL，只剩
    标记/缺失=不能解锁、无法直传回营 FAIL。七区牌只摆
    L_Main、本关卡不查；手工额外路牌 SignId 非空唯一合法，
    只报数量；额外牌为空 WARN（运行时不注册不解锁）。
    """
    camp_sign_id = EXPECTED["fast_travel_camp_sign_id"]
    camp_zone_id = EXPECTED["fast_travel_camp_zone_id"]
    label = EXPECTED["fast_travel_sign_label_prefix"] + camp_sign_id
    placeholder_tag = EXPECTED["placeholder_tag"]
    pool = {}
    for actor in by_class.get(EXPECTED["fast_travel_sign_class"], []):
        pool[id(actor)] = actor
    for actor in by_tag.get(label, []):
        pool[id(actor)] = actor
    label_actor = by_label.get(label)
    if label_actor is not None:
        pool[id(label_actor)] = label_actor

    sign_id_of = {}
    zone_id_of = {}
    for actor in pool.values():
        try:
            raw = actor.get_editor_property("sign_id")
        except Exception:  # noqa: BLE001 - 无 sign_id 属性=非真类
            continue
        value = "" if raw is None else str(raw)
        sign_id_of[id(actor)] = "" if value == "None" else value
        try:
            raw_zone = actor.get_editor_property("zone_id")
        except Exception:  # noqa: BLE001 - zone_id 读不到按空处理
            raw_zone = None
        zone_value = "" if raw_zone is None else str(raw_zone)
        zone_id_of[id(actor)] = "" if zone_value == "None" else zone_value

    by_sign_id = {}
    for actor in pool.values():
        value = sign_id_of.get(id(actor), "")
        if value:
            by_sign_id.setdefault(value, []).append(actor)
    for value, actors in sorted(by_sign_id.items()):
        if len(actors) > 1:
            check(False, "", "快速旅行路牌 SignId=%s 重复 %d 块 %s："
                  "注册表先到者占册、已解锁集合按 SignId 存档对号，"
                  "重复会目的地混乱，每块路牌 SignId 必须唯一"
                  % (value, len(actors),
                     [actor_label(a) for a in actors]))

    station = {}
    for actor in by_tag.get(label, []):
        station[id(actor)] = actor
    if label_actor is not None:
        station[id(label_actor)] = label_actor
    true_actors = by_sign_id.get(camp_sign_id, [])
    if len(true_actors) == 1:
        camp_sign = true_actors[0]
        others = [a for a in station.values()
                  if id(a) != id(camp_sign)]
        if others:
            check(False, "", "营地路牌 %s 真类已就位但站位上还有"
                  "多余 Actor %s（占位标记未删/手工重复摆放）："
                  "请删多余的，只留真类 %s"
                  % (camp_sign_id, [actor_label(a) for a in others],
                     actor_label(camp_sign)))
        elif zone_id_of.get(id(camp_sign), "") != camp_zone_id:
            check(False, "", "营地路牌 %s 的 ZoneId 为 %s（应为 %s）："
                  "面板分组/大地图标记对不上号。重跑 "
                  "create_main_level.py（LEVEL_PATH 指向本关卡）"
                  "校正，或在细节面板改对"
                  % (camp_sign_id,
                     zone_id_of.get(id(camp_sign), "") or "<空>",
                     camp_zone_id))
        else:
            check(True, "营地路牌 %s 真类 x1 (%s, SignId=%s, "
                  "ZoneId=%s，可直传回营)"
                  % (camp_sign_id, actor_label(camp_sign),
                     camp_sign_id, camp_zone_id), "")
    elif len(true_actors) > 1:
        pass  # 重复已在上面 FAIL，不重复报
    else:
        station_true = [a for a in station.values()
                        if id(a) in sign_id_of]
        if station_true:
            values = [sign_id_of[id(a)] or "<空>"
                      for a in station_true]
            check(False, "", "营地路牌站位真类 %s 的 SignId 为 %s"
                  "（应为 %s）：填错/为空已解锁集合对不上号、"
                  "无法直传回营。重跑 create_main_level.py"
                  "（LEVEL_PATH 指向本关卡）校正，或在细节面板改对"
                  % ([actor_label(a) for a in station_true],
                     values, camp_sign_id))
        elif station:
            markers = [a for a in station.values()
                       if placeholder_tag in actor_tags(a)]
            if markers:
                check(False, "", "营地路牌 %s 只有占位标记 %s，真类"
                      "未就位：先编译 C++（ALDFastTravelSign），再跑 "
                      "create_main_level.py（LEVEL_PATH 指向本关卡）"
                      "自动替换标记并写 SignId，或手工摆真类并填 "
                      "SignId=%s/ZoneId=%s；标记阶段不能解锁、"
                      "无法直传回营"
                      % (camp_sign_id,
                         [actor_label(a) for a in markers],
                         camp_sign_id, camp_zone_id))
            else:
                check(False, "", "营地路牌站位上是非真类 Actor %s"
                      "（应为 ALDFastTravelSign 且 SignId=%s）："
                      "删掉后重跑 create_main_level.py 补齐，或手工"
                      "摆真类并填对 SignId"
                      % ([actor_label(a) for a in station.values()],
                         camp_sign_id))
        else:
            check(False, "", "缺营地路牌 %s 真类（label %s / tag %s）："
                  "跑 create_main_level.py 补齐摆放（LEVEL_PATH "
                  "指向本关卡）或手工摆真类并填 SignId=%s/"
                  "ZoneId=%s；无营地牌玩家无法直传回营"
                  % (camp_sign_id, label, label,
                     camp_sign_id, camp_zone_id))

    extras = [a for a in pool.values()
              if sign_id_of.get(id(a), "")
              and sign_id_of[id(a)] != camp_sign_id]
    if extras:
        report("INFO", "手工额外快速旅行路牌 %d 块（SignId 非空唯一，"
               "七区牌本应只摆 L_Main）: %s"
               % (len(extras), [actor_label(a) for a in extras]))
    empty_extras = [a for a in pool.values()
                    if id(a) in sign_id_of
                    and not sign_id_of[id(a)]
                    and actor_label(a) != label]
    if empty_extras:
        report("WARN", "额外快速旅行路牌 %d 块 SignId 为空 %s："
               "运行时不注册不解锁，建议在细节面板填唯一 SignId"
               "或删掉"
               % (len(empty_extras),
                  [actor_label(a) for a in empty_extras]))


def _check_radiation_zones(by_class, by_label, by_tag):
    """
    工厂辐射区校验：期望站位一区真类、强度/半径/形状与摆放
    表一致（口径见 EXPECTED["radiation_zone_*"]）。真类判定：
    能读到 intensity_level 属性；占位标记无此属性，只剩标记/
    缺失=不能累积辐射 FAIL。手工额外辐射区合法只报数量，
    强度超出 1~3 FAIL（累积/掉血数值表只定义三档）。
    """
    label = EXPECTED["radiation_zone_label"]
    placeholder_tag = EXPECTED["placeholder_tag"]
    pool = {}
    for actor in by_class.get(EXPECTED["radiation_zone_class"], []):
        pool[id(actor)] = actor
    for actor in by_tag.get(label, []):
        pool[id(actor)] = actor
    label_actor = by_label.get(label)
    if label_actor is not None:
        pool[id(label_actor)] = label_actor

    def read_intensity(actor):
        try:
            return int(actor.get_editor_property("intensity_level"))
        except Exception:  # noqa: BLE001 - 无属性=非真类
            return None

    station = {}
    for actor in by_tag.get(label, []):
        station[id(actor)] = actor
    if label_actor is not None:
        station[id(label_actor)] = label_actor
    station_true = [a for a in station.values()
                    if read_intensity(a) is not None]
    if len(station_true) == 1:
        zone = station_true[0]
        others = [a for a in station.values() if id(a) != id(zone)]
        if others:
            check(False, "", "辐射区 %s 真类已就位但站位上还有多余 "
                  "Actor %s（占位标记未删/手工重复摆放）：请删多余的，"
                  "只留真类 %s"
                  % (label, [actor_label(a) for a in others],
                     actor_label(zone)))
        intensity = read_intensity(zone)
        check(intensity == EXPECTED["radiation_zone_intensity"],
              "辐射区 %s 真类 x1（强度 %d）" % (label, intensity),
              "辐射区 %s 强度为 %d（应为 %d）：重跑 "
              "create_main_level.py 校正，或改摆放表两处同步"
              % (label, intensity, EXPECTED["radiation_zone_intensity"]))
        try:
            radius = float(zone.get_editor_property("zone_radius"))
        except Exception:  # noqa: BLE001
            radius = None
        if radius is None:
            report("WARN", "辐射区 %s zone_radius 读不到，无法核对半径"
                   % label)
        else:
            check(abs(radius - EXPECTED["radiation_zone_radius"]) < 1.0,
                  "辐射区 %s 半径 %.0f" % (label, radius),
                  "辐射区 %s 半径为 %.0f（应为 %.0f）：重跑 "
                  "create_main_level.py 校正，或改摆放表两处同步"
                  % (label, radius, EXPECTED["radiation_zone_radius"]))
        try:
            use_box = bool(zone.get_editor_property("b_use_box_shape"))
        except Exception:  # noqa: BLE001
            use_box = None
        if use_box is None:
            report("WARN", "辐射区 %s b_use_box_shape 读不到，无法核对形状"
                   % label)
        else:
            check(not use_box, "辐射区 %s 球形" % label,
                  "辐射区 %s 为盒形（应为球形半径 %.0f）：重跑 "
                  "create_main_level.py 校正"
                  % (label, EXPECTED["radiation_zone_radius"]))
    elif len(station_true) > 1:
        check(False, "", "辐射区 %s 站位真类 %d 个 %s（应恰好 1 个）："
              "同站位多区重叠按最高强度累积、口径混乱，请只留一个"
              % (label, len(station_true),
                 [actor_label(a) for a in station_true]))
    elif station:
        markers = [a for a in station.values()
                   if placeholder_tag in actor_tags(a)]
        if markers:
            check(False, "", "辐射区 %s 只有占位标记 %s，真类未就位："
                  "先编译 C++（ALDRadiationZone），再跑 "
                  "create_main_level.py（LEVEL_PATH 指向本关卡）"
                  "自动替换标记；标记阶段不能累积辐射"
                  % (label, [actor_label(a) for a in markers]))
        else:
            check(False, "", "辐射区 %s 站位上是非真类 Actor %s"
                  "（应为 ALDRadiationZone 强度 %d）：删掉后重跑 "
                  "create_main_level.py 补齐"
                  % (label, [actor_label(a) for a in station.values()],
                     EXPECTED["radiation_zone_intensity"]))
    else:
        check(False, "", "缺辐射区 %s 真类（label/tag %s）：跑 "
              "create_main_level.py 补齐摆放（LEVEL_PATH 指向本关卡）"
              % (label, label))

    extras = [a for a in pool.values()
              if id(a) not in station and read_intensity(a) is not None]
    if extras:
        report("INFO", "手工额外辐射区 %d 个（合法，正式分区按剧情摆）: %s"
               % (len(extras), [actor_label(a) for a in extras]))
    for actor in pool.values():
        intensity = read_intensity(actor)
        if intensity is not None and not 1 <= intensity <= 3:
            check(False, "", "辐射区 %s 强度 %d 超出 1~3：累积/掉血"
                  "数值表只定义三档，请改回 1~3"
                  % (actor_label(actor), intensity))


def _check_power_facilities(by_class, by_label, by_tag):
    """
    营地电力校验（v17/v21/v37）：发电机 Gen_Camp_01 + 电网
    围栏 Fence_Camp_01/02 + 自动弩塔 Turret_Camp_01 + 探照灯
    Light_Camp_01 + 太阳能板 SolarPanel_Camp_01 + 蓄电池组
    BatteryBank_Camp_01 各一真类（口径见 EXPECTED）；蜂箱
    Beehive_Camp_01（v39）同口径并入本表校验、另核
    b_initial_colony=True。真类判定：
    能读到对应 *_id 属性；占位标记无此属性。
    Id 重复=读档串台 FAIL，站位真类 Id 填错/为空 FAIL，只剩
    标记/缺失=不能发电/电击 FAIL。手工额外设备 Id 非空唯一
    合法只报数量，空值 WARN（运行时按落点派生）。发电机预置
    油与期望漂移 WARN 不 FAIL（手调合法，读档以存档为准）。
    """
    placeholder_tag = EXPECTED["placeholder_tag"]
    specs = [
        ("发电机", EXPECTED["generator_class"], EXPECTED["generator_ids"],
         EXPECTED["generator_label_prefix"], "generator_id"),
        ("电网围栏", EXPECTED["electric_fence_class"],
         EXPECTED["electric_fence_ids"],
         EXPECTED["electric_fence_label_prefix"], "fence_id"),
        ("自动弩塔", EXPECTED["auto_turret_class"],
         EXPECTED["auto_turret_ids"],
         EXPECTED["auto_turret_label_prefix"], "turret_id"),
        ("探照灯", EXPECTED["searchlight_class"],
         EXPECTED["searchlight_ids"],
         EXPECTED["searchlight_label_prefix"], "searchlight_id"),
        ("太阳能板", EXPECTED["solar_panel_class"],
         EXPECTED["solar_panel_ids"],
         EXPECTED["solar_panel_label_prefix"], "solar_id"),
        ("蓄电池组", EXPECTED["battery_bank_class"],
         EXPECTED["battery_bank_ids"],
         EXPECTED["battery_bank_label_prefix"], "battery_id"),
        ("蜂箱", EXPECTED["beehive_class"],
         EXPECTED["beehive_ids"],
         EXPECTED["beehive_label_prefix"], "hive_id"),
    ]
    for kind, cls_name, expected_ids, prefix, prop in specs:
        pool = {}
        for actor in by_class.get(cls_name, []):
            pool[id(actor)] = actor
        for expected_id in expected_ids:
            label = prefix + expected_id
            for actor in by_tag.get(label, []):
                pool[id(actor)] = actor
            label_actor = by_label.get(label)
            if label_actor is not None:
                pool[id(label_actor)] = label_actor
        id_of = {}
        for actor in pool.values():
            try:
                raw = actor.get_editor_property(prop)
            except Exception:  # noqa: BLE001 - 无属性=非真类
                continue
            value = "" if raw is None else str(raw)
            id_of[id(actor)] = "" if value == "None" else value
        by_id = {}
        for actor in pool.values():
            value = id_of.get(id(actor), "")
            if value:
                by_id.setdefault(value, []).append(actor)
        for value, actors in sorted(by_id.items()):
            if len(actors) > 1:
                check(False, "", "%s %s=%s 重复 %d 台 %s：存档按 "
                      "Id 对号恢复，重复会串台，每台 Id 必须唯一"
                      % (kind, prop, value, len(actors),
                         [actor_label(a) for a in actors]))
        for expected_id in expected_ids:
            label = prefix + expected_id
            station = {}
            for actor in by_tag.get(label, []):
                station[id(actor)] = actor
            label_actor = by_label.get(label)
            if label_actor is not None:
                station[id(label_actor)] = label_actor
            true_actors = by_id.get(expected_id, [])
            if len(true_actors) == 1:
                others = [a for a in station.values()
                          if id(a) != id(true_actors[0])]
                if others:
                    check(False, "", "%s %s 真类已就位但站位上还有多余 "
                          "Actor %s（占位标记未删/手工重复摆放）：请删"
                          "多余的，只留真类 %s"
                          % (kind, expected_id,
                             [actor_label(a) for a in others],
                             actor_label(true_actors[0])))
                else:
                    check(True, "%s %s 真类 x1 (%s, %s=%s)"
                          % (kind, expected_id,
                             actor_label(true_actors[0]), prop, expected_id),
                          "")
                    if kind == "发电机":
                        try:
                            fuel = float(true_actors[0].get_editor_property(
                                "initial_fuel_units"))
                        except Exception:  # noqa: BLE001
                            report("WARN", "发电机 %s initial_fuel_units "
                                   "读不到，预置油未核（期望 %.0f）"
                                   % (expected_id,
                                      EXPECTED["generator_initial_fuel"]))
                        else:
                            if abs(fuel - EXPECTED["generator_initial_fuel"]) > 0.01:
                                report("WARN", "发电机 %s 预置油 %.0f 与期望 "
                                       "%.0f 漂移（手调合法，读档以存档为准）"
                                       % (expected_id, fuel,
                                          EXPECTED["generator_initial_fuel"]))
                continue
            if len(true_actors) > 1:
                continue  # 重复已 FAIL
            station_true = [a for a in station.values() if id(a) in id_of]
            if station_true:
                values = [id_of[id(a)] or "<空>" for a in station_true]
                check(False, "", "%s %s 站位真类 %s 的 %s 为 %s（应为 "
                      "%s）：重跑 create_main_level.py 校正，或在细节"
                      "面板改对" % (kind, expected_id,
                                    [actor_label(a) for a in station_true],
                                    prop, values, expected_id))
            elif station:
                markers = [a for a in station.values()
                           if placeholder_tag in actor_tags(a)]
                if markers:
                    check(False, "", "%s %s 只有占位标记 %s，真类未就位："
                          "先编译 C++，再跑 create_main_level.py 自动"
                          "替换标记并写 %s=%s；标记阶段不能%s"
                          % (kind, expected_id,
                             [actor_label(a) for a in markers], prop,
                             expected_id,
                             {"发电机": "发电", "电网围栏": "电击",
                              "探照灯": "照明", "太阳能板": "发电并网",
                              "蓄电池组": "蓄电",
                              "蜂箱": "产蜜"}.get(kind, "射击")))
                else:
                    check(False, "", "%s %s 站位上是非真类 Actor %s（应为 "
                          "%s 且 %s=%s）：删掉后重跑 create_main_level.py"
                          % (kind, expected_id,
                             [actor_label(a) for a in station.values()],
                             cls_name, prop, expected_id))
            else:
                check(False, "", "缺%s %s 真类（label %s / tag %s）：跑 "
                      "create_main_level.py 补齐摆放，或手工摆真类并填 "
                      "%s=%s" % (kind, expected_id, label, label, prop,
                                 expected_id))
        extras = [a for a in pool.values()
                  if id_of.get(id(a), "") and id_of[id(a)] not in expected_ids]
        if extras:
            report("INFO", "手工额外%s %d 台（Id 非空唯一，存档同样按 "
                   "Id 恢复）: %s" % (kind, len(extras),
                                      [actor_label(a) for a in extras]))
        station_labels = set(prefix + i for i in expected_ids)
        empty_extras = [a for a in pool.values()
                        if id(a) in id_of and not id_of[id(a)]
                        and actor_label(a) not in station_labels]
        if empty_extras:
            report("WARN", "额外%s %d 台 Id 为空 %s：运行时按落点派生 "
                   "能存档，但认领不直观，建议填唯一 Id"
                   % (kind, len(empty_extras),
                      [actor_label(a) for a in empty_extras]))


def _check_wind_turbines(by_class, by_label, by_tag):
    _check_id_facility(by_class, by_label, by_tag, "风力发电机",
                       EXPECTED["wind_turbine_class"],
                       EXPECTED["wind_turbine_ids"],
                       EXPECTED["wind_turbine_label_prefix"], "turbine_id",
                       "TurbineId", "开关/耐久", "不能发电并网",
                       "WindTurbine_Built_")


def _check_kilns(by_class, by_label, by_tag):
    _check_id_facility(by_class, by_label, by_tag, "土窑",
                       EXPECTED["kiln_class"], EXPECTED["kiln_ids"],
                       EXPECTED["kiln_label_prefix"], "kiln_id", "KilnId",
                       "批状态/成品木炭/耐久", "不能烧炭", "Kiln_Built_")


def _check_smokehouses(by_class, by_label, by_tag):
    _check_id_facility(by_class, by_label, by_tag, "熏肉架",
                       EXPECTED["smokehouse_class"],
                       EXPECTED["smokehouse_ids"],
                       EXPECTED["smokehouse_label_prefix"], "smokehouse_id",
                       "SmokehouseId", "挂位/熏料/成品熏肉/耐久",
                       "不能熏制", "Smokehouse_Built_")


def _check_looms(by_class, by_label, by_tag):
    _check_id_facility(by_class, by_label, by_tag, "织布机",
                       EXPECTED["loom_class"], EXPECTED["loom_ids"],
                       EXPECTED["loom_label_prefix"], "loom_id",
                       "LoomId", "织位/成品布料/耐久", "不能织布",
                       "Loom_Built_")


def _check_fish_traps(by_class, by_label, by_tag):
    _check_id_facility(by_class, by_label, by_tag, "捕鱼笼",
                       EXPECTED["fish_trap_class"],
                       EXPECTED["fish_trap_ids"],
                       EXPECTED["fish_trap_label_prefix"], "trap_id",
                       "TrapId", "饵料/笼仓/下笼态/耐久",
                       "不能投饵捕鱼", "FishTrap_Built_")


def _check_salt_pans(by_class, by_label, by_tag):
    _check_id_facility(by_class, by_label, by_tag, "制盐盘",
                       EXPECTED["salt_pan_class"],
                       EXPECTED["salt_pan_ids"],
                       EXPECTED["salt_pan_label_prefix"], "salt_pan_id",
                       "SaltPanId", "水源/晒制进度/成品盐/耐久",
                       "不能晒盐", "SaltPan_Built_")


def _check_water_tanks(by_class, by_label, by_tag):
    _check_id_facility(by_class, by_label, by_tag, "储水罐",
                       EXPECTED["water_tank_class"],
                       EXPECTED["water_tank_ids"],
                       EXPECTED["water_tank_label_prefix"], "tank_id",
                       "TankId", "存水/漏水进度/耐久",
                       "不能存取净水", "WaterTank_Built_")
    # 预置存水核对：initial_water_units 应为 4（教学锚
    # 点；漂移 FAIL、读不到 WARN 不误报，口径同烛台预置蜡）
    for actor in by_class.get(EXPECTED["water_tank_class"], []):
        try:
            tank_id = str(actor.get_editor_property("tank_id"))
        except Exception:  # noqa: BLE001
            continue
        if tank_id not in EXPECTED["water_tank_ids"]:
            continue
        try:
            initial = float(actor.get_editor_property(
                "initial_water_units"))
        except Exception:  # noqa: BLE001
            report("WARN", "储水罐 %s initial_water_units 读不到，"
                   "预置净水未核（期望 %.0f）"
                   % (tank_id,
                      EXPECTED["water_tank_initial_water_units"]))
        else:
            check(abs(initial
                      - EXPECTED["water_tank_initial_water_units"]) <= 0.01,
                  "储水罐 %s 预置净水 %.0f 份" % (tank_id, initial),
                  "储水罐 %s initial_water_units=%.1f 与期望 %.0f "
                  "漂移：重跑 create_main_level.py 校正"
                  % (tank_id, initial,
                     EXPECTED["water_tank_initial_water_units"]))


def _check_cheese_presses(by_class, by_label, by_tag):
    _check_id_facility(by_class, by_label, by_tag, "奶酪压制架",
                       EXPECTED["cheese_press_class"],
                       EXPECTED["cheese_press_ids"],
                       EXPECTED["cheese_press_label_prefix"],
                       "cheese_press_id",
                       "CheesePressId", "压位进度/成品奶酪/耐久",
                       "不能压酪", "CheesePress_Built_")


def _check_glassworks(by_class, by_label, by_tag):
    _check_id_facility(by_class, by_label, by_tag, "玻璃工坊",
                       EXPECTED["glassworks_class"],
                       EXPECTED["glassworks_ids"],
                       EXPECTED["glassworks_label_prefix"],
                       "glassworks_id",
                       "GlassworksId", "批状态/成品玻璃罐/耐久",
                       "不能烧玻璃罐", "Glassworks_Built_")


def _check_scarecrows(by_class, by_label, by_tag):
    _check_id_facility(by_class, by_label, by_tag, "稻草人诱饵",
                       EXPECTED["scarecrow_class"],
                       EXPECTED["scarecrow_ids"],
                       EXPECTED["scarecrow_label_prefix"],
                       "scarecrow_id",
                       "ScarecrowId", "引怪开关/耐久",
                       "不能引怪", "Scarecrow_Built_")


def _check_mills(by_class, by_label, by_tag):
    _check_id_facility(by_class, by_label, by_tag, "石磨磨坊",
                       EXPECTED["mill_class"],
                       EXPECTED["mill_ids"],
                       EXPECTED["mill_label_prefix"],
                       "mill_id",
                       "MillId", "料斗排队小麦/本批进度/面粉仓面粉/耐久",
                       "不能磨粉", "Mill_Built_")


def _check_oil_presses(by_class, by_label, by_tag):
    _check_id_facility(by_class, by_label, by_tag, "榨油坊",
                       EXPECTED["oil_press_class"],
                       EXPECTED["oil_press_ids"],
                       EXPECTED["oil_press_label_prefix"],
                       "oil_press_id",
                       "OilPressId", "批状态/剩余秒数/成品仓食用油/耐久",
                       "不能榨油", "OilPress_Built_")


def _check_potteries(by_class, by_label, by_tag):
    _check_id_facility(by_class, by_label, by_tag, "陶器坊",
                       EXPECTED["pottery_class"],
                       EXPECTED["pottery_ids"],
                       EXPECTED["pottery_label_prefix"],
                       "pottery_id",
                       "PotteryId", "批状态/剩余秒数/成品仓陶罐/耐久",
                       "不能烧陶罐", "Pottery_Built_")


def _check_clay_pots(by_class, by_label, by_tag):
    _check_id_facility(by_class, by_label, by_tag, "陶罐",
                       EXPECTED["clay_pot_class"],
                       EXPECTED["clay_pot_ids"],
                       EXPECTED["clay_pot_label_prefix"],
                       "clay_pot_id",
                       "ClayPotId", "腌制/待取/存水三态/耐久",
                       "不能腌制/储水", "ClayPot_Built_")


def _check_silkworm_racks(by_class, by_label, by_tag):
    _check_id_facility(by_class, by_label, by_tag, "蚕架",
                       EXPECTED["silkworm_rack_class"],
                       EXPECTED["silkworm_rack_ids"],
                       EXPECTED["silkworm_rack_label_prefix"],
                       "rack_id",
                       "RackId", "各层占用/剩余秒数/蚕丝仓/耐久",
                       "不能养蚕", "SilkwormRack_Built_")


def _check_dye_vats(by_class, by_label, by_tag):
    _check_id_facility(by_class, by_label, by_tag, "染坊",
                       EXPECTED["dye_vat_class"],
                       EXPECTED["dye_vat_ids"],
                       EXPECTED["dye_vat_label_prefix"],
                       "dye_vat_id",
                       "DyeVatId", "在染本批/排队批次/成品仓/耐久",
                       "不能染色", "DyeVat_Built_")


def _check_stills(by_class, by_label, by_tag):
    _check_id_facility(by_class, by_label, by_tag, "蒸馏器",
                       EXPECTED["still_class"],
                       EXPECTED["still_ids"],
                       EXPECTED["still_label_prefix"],
                       "still_id",
                       "StillId", "在蒸本批/排队批次/成品仓烈酒/耐久",
                       "不能蒸馏", "Still_Built_")


def _check_navmesh(by_class):
    volumes = by_class.get("NavMeshBoundsVolume", [])
    check(len(volumes) >= 1, "NavMeshBoundsVolume x%d" % len(volumes),
          "缺 NavMeshBoundsVolume，感染者 AI 无路可走")
    recast = by_class.get("RecastNavMesh", [])
    if recast:
        report("PASS", "RecastNavMesh 已生成 x%d（按 P 键可看绿色导航面）"
               % len(recast))
    else:
        report("WARN", "未找到 RecastNavMesh：Python 放置的体积可能没自动生成。"
                       "在编辑器里 Build > Build Paths，或删掉体积手动重放一个，"
                       "再按 P 确认导航面覆盖营地/公路/废墟")


def _check_mobile_budget(by_class, actors):
    static_actors = by_class.get("StaticMeshActor", [])
    check(len(static_actors) <= EXPECTED["static_mesh_actor_warn"],
          "StaticMeshActor x%d（占位阶段预算内）" % len(static_actors),
          "StaticMeshActor x%d 超占位预算线 %d：真实素材阶段需合批/HLOD/"
          "实例化，见 LevelGuide" % (len(static_actors),
                                     EXPECTED["static_mesh_actor_warn"]),
          warn_only=True)
    no_material = 0
    for actor in static_actors:
        comp = actor.get_component_by_class(unreal.StaticMeshComponent)
        if comp is None:
            continue
        try:
            if comp.get_material(0) is None:
                no_material += 1
        except Exception:  # noqa: BLE001
            pass
    check(no_material == 0,
          "StaticMeshActor 材质齐全",
          "%d 个 StaticMeshActor 无材质（会显示灰格），检查占位材质生成"
          % no_material, warn_only=True)
    unreal.log("[LD-Validate] Actor 总数 %d / StaticMeshActor %d"
               % (len(actors), len(static_actors)))


def _summary():
    passes = sum(1 for lv, _ in _results if lv == "PASS")
    warns = sum(1 for lv, _ in _results if lv == "WARN")
    fails = sum(1 for lv, _ in _results if lv == "FAIL")
    unreal.log("[LD-Validate] ===== 汇总: PASS %d / WARN %d / FAIL %d ====="
               % (passes, warns, fails))
    if fails:
        unreal.log_error("[LD-Validate] 有 FAIL 项，关卡还不能算最小可玩，"
                         "按上面提示修（多半先编译 C++ 再重跑生成脚本）")
    elif warns:
        unreal.log_warning("[LD-Validate] 无 FAIL，有 WARN 待人工确认"
                           "（NavMesh/GameMode/预算类居多）")
    else:
        unreal.log("[LD-Validate] 全部通过，可以 PIE 实测了")


# main() 在文件末尾调用（_check_scavenge_points 等函数定义在下方，
# 提前调用会 NameError 中断后续校验，含营地路牌检查）

def _check_scavenge_points(by_class, by_label, by_tag):
    """
    营地搜刮点校验：期望 PointId 各一真类（口径见
    EXPECTED["scavenge_point_ids"]）。真类判定：能读到
    point_id 属性（ALDScavengePoint 本体或蓝图子类）；占位
    标记无此属性。PointId 重复=读档串台 FAIL，站位真类
    PointId 为空=脚本没写对 FAIL，只剩标记/缺失=不能搜刮
    FAIL。手工额外搜刮点 PointId 非空唯一合法，只报数量；
    额外台 PointId 为空 WARN（运行时按落点派生 Id 存档）。
    """
    expected_ids = EXPECTED["scavenge_point_ids"]
    prefix = EXPECTED["scavenge_point_label_prefix"]
    placeholder_tag = EXPECTED["placeholder_tag"]
    pool = {}
    for actor in by_class.get(EXPECTED["scavenge_point_class"], []):
        pool[id(actor)] = actor
    for point_id in expected_ids:
        label = prefix + point_id
        for actor in by_tag.get(label, []):
            pool[id(actor)] = actor
        label_actor = by_label.get(label)
        if label_actor is not None:
            pool[id(label_actor)] = label_actor

    # 逐台读 PointId：读不到属性=标记/手工非真类，读到空=真类未填
    point_id_of = {}   # id(actor) -> PointId 字符串（真类才有键）
    for actor in pool.values():
        try:
            raw = actor.get_editor_property("point_id")
        except Exception:  # noqa: BLE001 - 无 point_id 属性=非真类
            continue
        value = "" if raw is None else str(raw)
        point_id_of[id(actor)] = "" if value == "None" else value

    by_point_id = {}
    for actor in pool.values():
        value = point_id_of.get(id(actor), "")
        if value:
            by_point_id.setdefault(value, []).append(actor)
    for value, actors in sorted(by_point_id.items()):
        if len(actors) > 1:
            check(False, "", "搜刮点 PointId=%s 重复 %d 台 %s：存档按 "
                  "PointId 对号恢复剩余物资/冷却，重复会串台（后恢复的覆盖先的），"
                  "每台 PointId 必须唯一"
                  % (value, len(actors),
                     [actor_label(a) for a in actors]))

    for point_id in expected_ids:
        label = prefix + point_id
        station = {}
        for actor in by_tag.get(label, []):
            station[id(actor)] = actor
        label_actor = by_label.get(label)
        if label_actor is not None:
            station[id(label_actor)] = label_actor
        true_actors = by_point_id.get(point_id, [])
        if len(true_actors) == 1:
            others = [a for a in station.values()
                      if id(a) != id(true_actors[0])]
            if others:
                check(False, "", "搜刮点 %s 真类已就位但站位上还有"
                      "多余 Actor %s（占位标记未删/手工重复摆放）："
                      "请删多余的，只留真类 %s"
                      % (point_id, [actor_label(a) for a in others],
                         actor_label(true_actors[0])))
            else:
                check(True, "搜刮点 %s 真类 x1 (%s, PointId=%s)"
                      % (point_id, actor_label(true_actors[0]),
                         point_id),
                      "")
            continue
        if len(true_actors) > 1:
            continue  # 重复已在上面 FAIL，不重复报
        station_true = [a for a in station.values()
                        if id(a) in point_id_of]
        if station_true:
            values = [point_id_of[id(a)] or "<空>"
                      for a in station_true]
            check(False, "", "搜刮点 %s 站位真类 %s 的 PointId 为 %s"
                  "（应为 %s）：填错/为空读档剩余物资/冷却对不上号。"
                  "重跑 create_main_level.py（LEVEL_PATH 指向本关卡）"
                  "校正，或在细节面板改对"
                  % (point_id,
                     [actor_label(a) for a in station_true],
                     values, point_id))
        elif station:
            markers = [a for a in station.values()
                       if placeholder_tag in actor_tags(a)]
            if markers:
                check(False, "", "搜刮点 %s 只有占位标记 %s，真类未"
                      "就位：先编译 C++（ALDScavengePoint），再跑 "
                      "create_main_level.py（LEVEL_PATH 指向本关卡）"
                      "自动替换标记并写 PointId，或手工摆真类并填 "
                      "PointId=%s；标记阶段不能搜刮"
                      % (point_id,
                         [actor_label(a) for a in markers],
                         point_id))
            else:
                check(False, "", "搜刮点 %s 站位上是非真类 Actor %s"
                      "（应为 ALDScavengePoint 且 PointId=%s）：删掉后重跑 "
                      "create_main_level.py 补齐，或手工摆真类并填对 "
                      "PointId"
                      % (point_id,
                         [actor_label(a) for a in station.values()],
                         point_id))
        else:
            check(False, "", "缺搜刮点 %s 真类（label %s / tag %s）："
                  "跑 create_main_level.py 补齐摆放（LEVEL_PATH 指向"
                  "本关卡）或手工摆真类并填 PointId=%s"
                  % (point_id, label, label, point_id))

    # 手工额外搜刮点：PointId 非空唯一合法（存档同样按 Id 恢复）
    extras = [a for a in pool.values()
              if point_id_of.get(id(a))
              and point_id_of[id(a)] not in expected_ids]
    if extras:
        report("PASS", "手工额外搜刮点 x%d（PointId %s，非空唯一即"
               "合法，存档按 Id 恢复剩余物资/冷却）"
               % (len(extras),
                  sorted(point_id_of[id(a)] for a in extras)))
    empty_extras = [a for a in pool.values()
                    if id(a) in point_id_of
                    and not point_id_of[id(a)]
                    and actor_label(a) not in
                    [prefix + c for c in expected_ids]]
    if empty_extras:
        report("WARN", "搜刮点 %s PointId 为空：运行时按落点派生 "
               "ScavengePoint_<X>_<Y> 存档，认领不直观；"
               "请填唯一 PointId"
               % [actor_label(a) for a in empty_extras])



def _check_loot_refresh_points(by_class, by_label, by_tag):
    """
    搜刮刷新点校验：期望 LootPointId 各一真类（口径见
    EXPECTED["loot_refresh_loot_point_ids"]）。真类判定：能读到
    loot_point_id 属性（ALDLootRefreshPoint 本体或蓝图子类）；占位
    标记无此属性。LootPointId 重复=读档串台 FAIL，站位真类
    LootPointId 为空=脚本没写对 FAIL，只剩标记/缺失=不能搜刮
    FAIL。手工额外搜刮刷新点 LootPointId 非空唯一合法，只报数量；
    额外台 LootPointId 为空 WARN（运行时按落点派生 Id 存档）。
    """
    expected_ids = EXPECTED["loot_refresh_loot_point_ids"]
    prefix = EXPECTED["loot_refresh_point_label_prefix"]
    placeholder_tag = EXPECTED["placeholder_tag"]
    pool = {}
    for actor in by_class.get(EXPECTED["loot_refresh_point_class"], []):
        pool[id(actor)] = actor
    for loot_point_id in expected_ids:
        label = prefix + loot_point_id
        for actor in by_tag.get(label, []):
            pool[id(actor)] = actor
        label_actor = by_label.get(label)
        if label_actor is not None:
            pool[id(label_actor)] = label_actor

    # 逐台读 LootPointId：读不到属性=标记/手工非真类，读到空=真类未填
    loot_point_id_of = {}   # id(actor) -> LootPointId 字符串（真类才有键）
    for actor in pool.values():
        try:
            raw = actor.get_editor_property("loot_point_id")
        except Exception:  # noqa: BLE001 - 无 loot_point_id 属性=非真类
            continue
        value = "" if raw is None else str(raw)
        loot_point_id_of[id(actor)] = "" if value == "None" else value

    by_loot_point_id = {}
    for actor in pool.values():
        value = loot_point_id_of.get(id(actor), "")
        if value:
            by_loot_point_id.setdefault(value, []).append(actor)
    for value, actors in sorted(by_loot_point_id.items()):
        if len(actors) > 1:
            check(False, "", "搜刮刷新点 LootPointId=%s 重复 %d 台 %s：存档按 "
                  "LootPointId 对号恢复剩余物资/冷却，重复会串台（后恢复的覆盖先的），"
                  "每台 LootPointId 必须唯一"
                  % (value, len(actors),
                     [actor_label(a) for a in actors]))

    for loot_point_id in expected_ids:
        label = prefix + loot_point_id
        station = {}
        for actor in by_tag.get(label, []):
            station[id(actor)] = actor
        label_actor = by_label.get(label)
        if label_actor is not None:
            station[id(label_actor)] = label_actor
        true_actors = by_loot_point_id.get(loot_point_id, [])
        if len(true_actors) == 1:
            others = [a for a in station.values()
                      if id(a) != id(true_actors[0])]
            if others:
                check(False, "", "搜刮刷新点 %s 真类已就位但站位上还有"
                      "多余 Actor %s（占位标记未删/手工重复摆放）："
                      "请删多余的，只留真类 %s"
                      % (loot_point_id, [actor_label(a) for a in others],
                         actor_label(true_actors[0])))
            else:
                check(True, "搜刮刷新点 %s 真类 x1 (%s, LootPointId=%s)"
                      % (loot_point_id, actor_label(true_actors[0]),
                         loot_point_id),
                      "")
            continue
        if len(true_actors) > 1:
            continue  # 重复已在上面 FAIL，不重复报
        station_true = [a for a in station.values()
                        if id(a) in loot_point_id_of]
        if station_true:
            values = [loot_point_id_of[id(a)] or "<空>"
                      for a in station_true]
            check(False, "", "搜刮刷新点 %s 站位真类 %s 的 LootPointId 为 %s"
                  "（应为 %s）：填错/为空读档剩余物资/冷却对不上号。"
                  "重跑 create_main_level.py（LEVEL_PATH 指向本关卡）"
                  "校正，或在细节面板改对"
                  % (loot_point_id,
                     [actor_label(a) for a in station_true],
                     values, loot_point_id))
        elif station:
            markers = [a for a in station.values()
                       if placeholder_tag in actor_tags(a)]
            if markers:
                check(False, "", "搜刮刷新点 %s 只有占位标记 %s，真类未"
                      "就位：先编译 C++（ALDLootRefreshPoint），再跑 "
                      "create_main_level.py（LEVEL_PATH 指向本关卡）"
                      "自动替换标记并写 LootPointId，或手工摆真类并填 "
                      "LootPointId=%s；标记阶段不能搜刮"
                      % (loot_point_id,
                         [actor_label(a) for a in markers],
                         loot_point_id))
            else:
                check(False, "", "搜刮刷新点 %s 站位上是非真类 Actor %s"
                      "（应为 ALDLootRefreshPoint 且 LootPointId=%s）：删掉后重跑 "
                      "create_main_level.py 补齐，或手工摆真类并填对 "
                      "LootPointId"
                      % (loot_point_id,
                         [actor_label(a) for a in station.values()],
                         loot_point_id))
        else:
            check(False, "", "缺搜刮刷新点 %s 真类（label %s / tag %s）："
                  "跑 create_main_level.py 补齐摆放（LEVEL_PATH 指向"
                  "本关卡）或手工摆真类并填 LootPointId=%s"
                  % (loot_point_id, label, label, loot_point_id))

    # 手工额外搜刮刷新点：LootPointId 非空唯一合法（存档同样按 Id 恢复）
    extras = [a for a in pool.values()
              if loot_point_id_of.get(id(a))
              and loot_point_id_of[id(a)] not in expected_ids]
    if extras:
        report("PASS", "手工额外搜刮刷新点 x%d（LootPointId %s，非空唯一即"
               "合法，存档按 Id 恢复剩余物资/冷却）"
               % (len(extras),
                  sorted(loot_point_id_of[id(a)] for a in extras)))
    empty_extras = [a for a in pool.values()
                    if id(a) in loot_point_id_of
                    and not loot_point_id_of[id(a)]
                    and actor_label(a) not in
                    [prefix + c for c in expected_ids]]
    if empty_extras:
        report("WARN", "搜刮刷新点 %s LootPointId 为空：运行时按落点派生 "
               "LootRefresh_<X>_<Y> 存档，认领不直观；"
               "请填唯一 LootPointId"
               % [actor_label(a) for a in empty_extras])


main()

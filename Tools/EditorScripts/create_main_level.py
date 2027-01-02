# -*- coding: utf-8 -*-
"""
《最后曙光》UE5 一键生成主关卡骨架（在装有 UE5 的电脑上运行）。

用法（编辑器内）：Window > Developer Tools > Output Log，底部 Python 输入框执行：
    exec(open(r"<工程路径>/Tools/EditorScripts/create_main_level.py", encoding="utf-8").read())
或命令行（无界面生成）：
    UnrealEditor-Cmd.exe LastDawn.uproject -run=pythonscript -script="Tools/EditorScripts/create_main_level.py"

生成内容：/Game/Maps/L_Main —— 200m×200m 地面、太阳光/天空光、
末世画面后期+尘霾（place_atmosphere_actors：Unbound PostProcessVolume
全局压饱和约 0.7/灰黄罩色/轻暗角/低 Bloom/胶片颗粒关 +
ExponentialHeightFog 灰黄尘霾，默认均衡档打开就能看出来、不是极致档
才有；幂等策略见下方 ATMOSPHERE 常量注释）、
PlayerStart（与 LD_Camp01 营地出生点同坐标，见 PLAYER_START_LOCATION）、
NavMeshBoundsVolume、昼夜系统、刷怪调度、天气系统、
对象池、一圈采集节点占位。GameMode 设为 LDGameMode，死亡重生点与出生点同口径。
之后仍需人工：换正式地形/建筑/植被、烘焙光照、刷 NavMesh、放模型与 UMG。

剧情/据点摆放（place_story_actors，幂等，按 label/tag 查存量，重复跑
不重复摆放、也不挪动已存在的）：刷怪导演 ALDSpawnDirector×1（波次
五区靠它注册封口；旧版新建 L_Main 时直摆的 label=SpawnDirector 也会
被认领不重复摆）、CH6 终局触发器 ALDFinaleTrigger×1、
七区清剿据点 ALDZoneStronghold×7（ZoneId 按 Docs/Story.md §2 与
LDStoryComponent.ClearableZoneIds 口径：ZONE_RUIN/FOREST/RIVER/FACTORY/
HOSPITAL/STATION/CORE，营地 ZONE_CAMP 不计）、章节推进触发器
ALDChapterTrigger×5（TargetChapter 2/3/4/5/6，位置按 Story.md §3.1
章末钩子就近各章关键点、见 CHAPTER_TRIGGER_PLACEMENTS 选点注释）、
CH4 冷库抗体抉择触发器 ALDAntibodyTrigger×1（静默医院据点内冷库
点位，RequiredChapter 保持 0 防软锁，见 ANTIBODY_LOCATION 注释）、
八区到达触发器 ALDReachTrigger×8（任务 Reach 目标的调用方，
LocationTag=ZONE_CAMP/RUIN/FOREST/RIVER/FACTORY/HOSPITAL/STATION/
CORE，坐标与营地篝火/七区据点中心对齐、盒半长与据点 Bounds 同值，
见 REACH_TRIGGER_PLACEMENTS 注释）、
营地篝火点×1（探到 ALDCampfire 类摆真类，探不到摆 TargetPoint 标记
等该类落盘后替换）、营地工作台×1（篝火东南侧，ALDWorkbench 真类/
占位标记同篝火口径，站标记 Workbench 解锁废铁护甲套等高级配方，
见 WORKBENCH_LOCATION）、核心五 NPC 本体×5（NPC_SHEN/TANG/CHUI/LIN/MAN，
Story.md §4；探到 ALDCampNpcCharacter 真类摆真类并写 npc_id，探不到
先摆同 label/tag 占位标记、警告并等编译后重跑替换；标记本身不会向
人口登记簿注册）、营地畜牧围栏 ALDLivestockPen×2（菜园东侧南墙边，
Pen_Camp_01 鸡 3 只/Pen_Camp_02 羊 2 只，见
LIVESTOCK_PEN_PLACEMENTS）、营地菜园种植地块 ALDCropPlot×6（西南角围墙内
2 行×3 列，PlotId=Plot_Camp_01..06 存档对号、01 预置成熟/02 幼苗/
余空地，见 CROP_PLOT_PLACEMENTS）、河湾钓点 ALDFishingSpot×2
（浊水河滩据点南侧水岸，SpotId=Fishing_River_01/02、yaw 朝水面，
见 FISHING_SPOT_PLACEMENTS）、河湾涉水水域 ALDWaterVolume×2
（钓点南侧浅滩带+河道深水带，WaterId=Water_River_Shallow/Deep、
盒顶即水面线且 C++ 水面网格贴盒顶呈现、浅/深分档写
surface_depth_class，见 WATER_VOLUME_PLACEMENTS）、营地雨水收集器 ALDRainCollector×2
（水箱旁/菜园东侧，CollectorId=Rain_Camp_01/02 存档对号、01 预置
4 份浑水兼取水教学，见 RAIN_COLLECTOR_PLACEMENTS）、营地净水器 ALDWaterPurifier×1
（水源角南侧，PurifierId=Purifier_Camp_01 存档对号、浑水队列
定时过滤成净水存内仓、滤芯耗尽扣纤维更换，
见 WATER_PURIFIER_PLACEMENTS）、营地防御陷阱
尖刺 ALDSpikeTrap×4 + 绊索 ALDTripwireAlarm×2（营地外围防线，
TrapId=Spike_Camp_01..04 / AlarmId=Tripwire_Camp_01/02 存档对号、
南门绊索一次性，见 SPIKE_TRAP_PLACEMENTS /
TRIPWIRE_ALARM_PLACEMENTS）、营地储物箱 ALDStorageChest×1
（工作台旁，ChestId=Chest_Camp_01 存档对号、24 格与背包互转，
见 STORAGE_CHEST_PLACEMENTS）、营地地窖 ALDRootCellar×1
（篝火北侧，CellarId=RootCellar_Camp_01 存档 v35 对号、空窖
开局，见 ROOT_CELLAR_PLACEMENTS）、营地发酵桶
ALDFermentBarrel×1（东墙内侧边缘，BarrelId=
FermentBarrel_Camp_01 存档 v33 对号、空桶开局，见
FERMENT_BARREL_PLACEMENTS）、营地太阳能板 ALDSolarPanel×1
（南门内侧电力角，SolarId=SolarPanel_Camp_01 存档 v37 对号、
yaw=180 板面朝南倾斜并网发电机，见 SOLAR_PANEL_PLACEMENTS）、
营地蓄电池组 ALDBatteryBank×1（太阳能板与发电机之间，
BatteryId=BatteryBank_Camp_01，见 BATTERY_BANK_PLACEMENTS；
类由并行批落盘、探不到先摆占位标记）、营地蜂箱
ALDBeehive×1（菜园南侧靠南墙，HiveId=Beehive_Camp_01 存档
v39 对号、b_initial_colony=True 开局已安家——开局秋季野蜂
不安家，预置一座已安家蜂箱让养蜂线开局可玩，见
BEEHIVE_PLACEMENTS）、营地烛台 ALDCandleStand×2
（工作区/帐篷庇护侧各一，StandId=CandleStand_Camp_01/02
存档 v40 对号、各预置 2 块蜂蜡但默认不点燃——未点燃光源
吸引加成恒 0、不引怪，玩家自己点，见
CANDLE_STAND_PLACEMENTS）、营地鞣皮架 ALDTanningRack×1
（北墙内侧通风处，RackId=TanningRack_Camp_01 存档 v40
对号、空架开局，见 TANNING_RACK_PLACEMENTS）、
营地风力发电机 ALDWindTurbine×1（西北角边缘空地，TurbineId=
WindTurbine_Camp_01 存档 v41 对号、开局开启并网发电机，
见 WIND_TURBINE_PLACEMENTS）、营地土窑 ALDKiln×1（篝火
西南侧，KilnId=Kiln_Camp_01 存档 v41 对号、空窑开局，
见 KILN_PLACEMENTS）、营地熏肉架 ALDSmokehouse×1（篝火
西北侧，SmokehouseId=Smokehouse_Camp_01 存档 v41 对号、
空架无柴开局，见 SMOKEHOUSE_PLACEMENTS）、河湾捕鱼笼
ALDFishTrap×1（两钓点之间岸线、+X 朝水，TrapId=
FishTrap_River_01 存档 v43 对号、空笼开局，见
FISH_TRAP_PLACEMENTS）、营地制盐盘 ALDSaltPan×1（制作区
东侧，SaltPanId=SaltPan_Camp_01 存档 v43 对号、空盘开
局，见 SALT_PAN_PLACEMENTS）、营地储水罐 ALDWaterTank×1
（菜园/净水器之间，TankId=WaterTank_Camp_01 存档 v43 对
号、预置 4 份净水，见 WATER_TANK_PLACEMENTS）、营地奶酪
压制架 ALDCheesePress×1（储水罐东侧，CheesePressId=
CheesePress_Camp_01 存档 v44 对号、空架开局，见
CHEESE_PRESS_PLACEMENTS）、营地玻璃工坊 ALDGlassworks×1
（土窑西侧加工区，GlassworksId=Glassworks_Camp_01 存档
v44 对号、空炉开局，见 GLASSWORKS_PLACEMENTS）、营地外围
稻草人诱饵 ALDScarecrow×1（西侧外围，ScarecrowId=
Scarecrow_Camp_01 存档 v44 对号、开局启用，见
SCARECROW_PLACEMENTS）、营地石磨磨坊 ALDMill×1（羊栏东
侧，MillId=Mill_Camp_01 存档 v45 对号、空磨开局，见
MILL_PLACEMENTS）、营地榨油坊 ALDOilPress×1（玻璃工坊北
侧，OilPressId=OilPress_Camp_01 存档 v45 对号、空槽开
局，见 OIL_PRESS_PLACEMENTS）、营地陶器坊 ALDPottery×1
（榨油坊北侧加工区，PotteryId=Pottery_Camp_01 存档字段
对号待集成升版、空窑开局，见 POTTERY_PLACEMENTS）、游商
ALDWanderingTrader×1
（篝火东北侧摆摊，白天在营地卖货收材料换旧世币、夜里离开、
黎明刷新库存，TraderId=Trader_Camp_01 认领标记，
见 WANDERING_TRADER_PLACEMENTS）、营地快速旅行路牌
ALDFastTravelSign×1（篝火西南侧，SignId=FT_CAMP 存档对号、
直传回营目的地，见 CAMP_FAST_TRAVEL_SIGN_*；七区牌另由
Tools/Level/place_fast_travel_signs.py 摆 L_Main）、伙伴犬 ALDCompanionDog×1
（营地西侧受伤预置态，喂食收服，存档 v13 落盘，
见 COMPANION_DOG_PLACEMENT）、营地摩托车 ALDMotorcycle×1
（南门内侧空地，MotorcycleId=Motorcycle_Camp_01 存档 v16 对号、
yaw 朝大门/公路，见 MOTORCYCLE_PLACEMENTS）、工厂辐射区
ALDRadiationZone×1（熔炉工业区据点中心、强度 2、半径 2000 球形，
见 RADIATION_ZONE_PLACEMENTS）、搜刮点 ALDScavengePoint×8
（各据点+营地南公路，PointId 存档 v20 对号、废车/垃圾堆/
补给箱/医疗柜四型，见 SCAVENGE_POINT_PLACEMENTS）、空投事件
ALDAirdropEvent×1（营地原点上方编辑器锚点，待机隐藏、触发时
瞬移到玩家环带落点，不进存档，见 AIRDROP_EVENT_LOCATION 与
Docs/AirdropEvent.md）、无线电求救事件 ALDDistressSignal×1
（营地原点上方偏移锚点，待机隐藏、白天随机时段在七区之一
触发幸存者围困救援，不进存档，见 DISTRESS_SIGNAL_LOCATION 与
Docs/DistressSignal.md）、预置区盒内预置感染者补缺（静默医院目标 3 只、
沉陷街区目标 2 只，见 PREPLACED_INFECTED_PLACEMENTS：按盒内已有
真类/刷怪点标记计数只补缺口，LD_Camp01 沉陷街区已有 2 只就不重复
摆，L_Main 骨架两区皆空则补满）。七区据点另按
STRONGHOLD_WAVE_CONFIG 写波次/预置配置（b_auto_seal_on_begin_play /
expected_infected_count），口径与软锁风险见该表注释。
C++ 未编译导致导演/终局/据点/章节/抗体/到达/感染者类加载失败时同样先摆
同 label/tag 的标记占位（占位标记不算真类、不注册波次也不算预置怪），
类可用后重跑本脚本会自动把占位标记替换成真类（只替换本脚本打了
LD_PlaceholderMarker tag 的标记，不动手工摆的 Actor）。

如实标注：本脚本在本机（无 UE）编写，未在编辑器实跑验证；API 按 UE 5.5
Python 写并做了多路回退，首次运行看 Output Log 的 [LastDawn] 日志逐项确认。
已存在 L_Main 时默认不再中止：打开它、只补齐缺失的剧情/据点摆放与
末世后期/尘霾并保存（AUGMENT_EXISTING_LEVEL=True），不重建骨架、
不覆盖手工内容；运行前请先保存当前关卡（脚本会切换关卡）。确要整关
重建把 FORCE_REBUILD 改 True。
把 LEVEL_PATH 改成 /Game/Maps/LD_Camp01 再跑，同样只给该关卡补齐缺失
的刷怪导演/终局/据点/章节触发器/抗体触发器/八区到达触发器/篝火/
NPC 本体/菜园种植地块/营地工作台/雨水收集器/净水器/防御陷阱/预置区预置感染者缺口（坐标按营地布局
设计，见下方摆放表注释），后期/尘霾复用 ld_generate_camp01.py 已摆的
LD_PostProcess_Apocalypse/LD_DustFog 不覆盖其数值（见下方策略），
不重建 LD_Camp01 的建筑/散布——那仍归 ld_generate_camp01.py。
"""

import math

import unreal

FORCE_REBUILD = False
# 关卡已存在时：True=打开它只补齐缺失的剧情/据点摆放（幂等）；
# False=旧行为，直接中止防覆盖。FORCE_REBUILD=True 时忽略本项整关重建。
AUGMENT_EXISTING_LEVEL = True
LEVEL_PATH = "/Game/Maps/L_Main"
LOG = "[LastDawn] "
# 营地出生/重生点坐标（cm）：与 ld_generate_camp01.py 的
# PLAYER_START_LOCATION、C++ ALDGameMode.CampRespawnLocation 默认值
# 三处同口径（LD_Camp01 南门内侧面朝篝火；Z=130 在胶囊半高 96 之上，
# 不埋地）。本最小关卡无营地建筑，坐标仍照此放，保两关卡出生/重生一致；
# PlayerStart 同样打 LD_PlayerStart tag，供 CampRespawnLocation 被设为
# ZeroVector 时运行时兜底查找。改坐标须四处同步（含校验脚本期望值）。
PLAYER_START_LOCATION = (-1250.0, 0.0, 130.0)

# ----------------------------------------------------------------------------
# 剧情/据点摆放表（cm；+X 北、+Y 东，营地篝火在原点，与
# ld_generate_camp01.py 坐标约定一致）。L_Main 是 200m×200m 骨架，
# 七区在此压缩摆放：据点盒默认 30m×30m（ALDZoneStronghold Bounds
# 半长 1500cm），下表各盒互不重叠、都在地面范围内（±10000）、不罩
# 营地（围墙半边 1700）。正式版按 Level Streaming 分区子关卡时，
# 据点随各区场景迁移，ZoneId/label/tag 口径不变。
# ZoneId 口径：Docs/Story.md §2 八大区域中营地外七区，与
# LDStoryComponent.ClearableZoneIds / LDZoneStronghold 白名单一致；
# 填错会被 MarkZoneCleared 拒绝。校验见 ld_validate_camp01.py。
# ----------------------------------------------------------------------------
# (ZoneId, 区域名, 坐标)；坐标尽量对齐 LD_Camp01 已有地标：
# RUIN 压废墟01（6500,-4500，LD_Camp01 盒内含其 2 个预置感染者，
# L_Main 由预置补缺摆到同数）、
# STATION 压南边公路/倒塌高架一带、CORE 放最远角（观测站/母体方向，
# 与 Camp01 电台塔同为东北远角），其余按章节由近及远散开四方。
STRONGHOLD_PLACEMENTS = [
    ("ZONE_RUIN",     "沉陷街区",   (6500.0, -4500.0, 200.0)),
    ("ZONE_FOREST",   "灰杉林",     (-6000.0, 5200.0, 200.0)),
    ("ZONE_RIVER",    "浊水河滩",   (-5200.0, -6200.0, 200.0)),
    ("ZONE_FACTORY",  "熔炉工业区", (4500.0, 7800.0, 200.0)),
    ("ZONE_HOSPITAL", "静默医院",   (8200.0, -800.0, 200.0)),
    ("ZONE_STATION",  "终点车站",   (-8200.0, 800.0, 200.0)),
    ("ZONE_CORE",     "尘幕之心",   (8200.0, 8200.0, 200.0)),
]
# ----------------------------------------------------------------------------
# 七区据点波次/预置配置表：ZoneId -> (b_auto_seal_on_begin_play,
# expected_infected_count)。难度梯度按 Story.md §2 章节顺序（CH1 沉陷
# 街区 -> CH6 尘幕之心），核心区最高、营地近区最低/预置。校验脚本
# ld_validate_camp01.py 的 EXPECTED["stronghold_wave_config"] 须与本表
# 同步，改一处改两处。
#
# 两种口径（LDZoneStronghold / LDSpawnDirector 现行代码）：
# - 预置怪（True, 0）：BeginPlay 收集盒内预置感染者后自动封口，杀完
#   盒内预置怪即清剿；SpawnDirector 不往已封口据点注册环境怪。
# - 波次（False, N>0）：不自动封口；SpawnDirector 运行时刷出的怪只有
#   刷怪点落在据点抑制半径内（默认 Bounds 半长 1500cm=15m）才注册
#   进据点并武装待封口，注册总数（含盒内预置怪，BeginPlay 已收集）
#   达 N 自动封口，此后不再注册补员，杀完已注册的即清剿。
#
# 手机同屏怪数预算：Expected 是累计注册配额、不是同屏数，但按同屏
# 上限封顶取值防配额永远刷不满——SpawnDirector 同屏上限流畅档
# 白天8/夜晚12、均衡档（默认）12/20、极致档16/28。下表最大值 12
# = 均衡档白天上限；早期区 <=8 在流畅档白天也能凑满，后期区 10~12
# 在流畅档白天靠击杀腾位/入夜上限提高后凑满。尸体是否及时销毁/回池
# 腾 Active 名额由蓝图/夜袭管理器决定（C++ 未定），Expected 超过
# 同屏上限时若尸体长期占位，注册数会停在上限附近、永不封口——故
# 不取 16/20/28 这类极致/夜晚数值冒充默认档可达配额。
#
# ⚠️ 波次未刷满 Expected 的清剿风险（读 LDZoneStronghold.cpp /
# LDSpawnDirector.cpp 确认，非臆测）：
# 1. 未达额不封口、杀完也不清剿：bSealed 为假时 RecountAndMaybeClear
#    直接返回。波次据点若 SpawnDirector 一只都没注册进来（导演已被
#    本脚本 place_story_actors 幂等补放进 L_Main/LD_Camp01，缺失
#    只剩没跑本脚本/被手工删掉/类未编译只剩占位标记等情况，校验
#    脚本对此 FAIL；或玩家始终站在据点中心：刷怪环带 35~55m 全部
#    落在 15m 抑制半径外，注册数恒为 0），连盒内预置怪全杀完也不会涨
#    zones_cleared。不是永久软锁：玩家退到距据点中心约 40~45m 处
#    环带与抑制圆交叠最大（几何估算约一成刷怪点落入圆内），刷怪
#    注册凑满 Expected 后封口，再杀完已注册怪即可清剿；但体验上
#    是「在区里杀完没反应、要退远了刷」，正式版应由 C++ 线改
#    定向波次刷怪/按玩家进区注册，本表数值治不了这个几何问题。
# 2. 注册数会被回收扣减：已注册活怪距玩家 >90m 被回收时解注册并
#    重开据点（UnregisteredAliveCount>0 期间不清剿），死怪回收也
#    从注册表移除。凑额途中离开区域，进度会回退，须回区重新凑满；
#    封口后活怪被回收同样重开、须再注册补位。均可恢复、非永久
#    软锁，但 Expected 越大往返成本越高，也是下表封顶 12 的原因。
# 3. 预置怪口径的空盒是硬性不可清剿：盒内 0 只预置怪时 BeginPlay
#    封口但注册总数 0，空据点保护不清剿，SpawnDirector 又不注册
#    环境怪，该区永远清不完。ld_generate_camp01.py 在 LD_Camp01
#    盒内已摆预置怪：RUIN 2 只、RIVER 1 只、STATION 1 只，医院
#    0 只；L_Main 骨架原本七区全 0 只。本脚本现按
#    PREPLACED_INFECTED_PLACEMENTS 只补缺口：医院两关卡各补到
#    3 只、沉陷街区 LD_Camp01 已有 2 只不重复摆/L_Main 补到 2 只，
#    两预置区跑过本脚本且感染者真类就位后不再空盒；没跑本脚本、
#    预置怪被删、或类未编译只剩占位标记时仍是空盒，校验脚本对
#    预置区盒内 0 只 FAIL、少于目标数 WARN。
# ----------------------------------------------------------------------------
STRONGHOLD_WAVE_CONFIG = {
    # CH1 教学区、离营最近：预置怪确定性教学（采集/战斗/第一次
    # 夜袭），不让新玩家为凑波次配额在区外刷怪；Camp01 盒内已有
    # 2 只预置怪，杀完即清。L_Main 骨架由本脚本按缺口补到 2 只
    # （骨架点位，正式街区场景再精修，见上方风险 3）。
    "ZONE_RUIN":     (True, 0),
    # CH2 灰杉林：孢子雾+疾行型首现，雾中伏击适合波次；盒内无
    # 预置怪。6 <= 流畅档白天同屏上限 8，早期区低压。
    "ZONE_FOREST":   (False, 6),
    # CH2 后半浊水河滩：护送净水队/守净水站，防守波次贴合玩法；
    # 盒内已有 1 只预置怪计入配额，导演再注册 6 只封口。
    "ZONE_RIVER":    (False, 7),
    # CH3 熔炉工业区：夺回冶炼线、巨躯型首现，波次给持续压力；
    # 盒内无预置怪。8 = 流畅档白天上限，均衡档白天有余量。
    "ZONE_FACTORY":  (False, 8),
    # CH4 静默医院：潜行+冷库探索+喷吐型首现，室内定点遭遇适合
    # 预置怪编排，环带波次刷在院外与室内潜行不搭。本脚本往盒内
    # 补 3 只骨架点位预置怪（冷库/走廊/大厅，医院场景线再精修），
    # 杀完即清；Expected 保持 0（预置口径自动封口不看配额），
    # 填了大于实际预置数的值会永不封口。
    "ZONE_HOSPITAL": (True, 0),
    # CH5 终点车站：夺回车站/信号塔、尸潮逼近的大规模防守战，
    # 波次最贴合；盒内已有 1 只预置怪计入配额。10 > 流畅档白天
    # 上限 8，流畅档靠击杀腾位/入夜凑满，均衡档白天可直接凑满。
    "ZONE_STATION":  (False, 10),
    # CH6 尘幕之心：母体巢穴最终战，配额最高；12 = 均衡档（默认）
    # 白天同屏上限封顶，不取夜晚/极致档数值（理由见表头预算段）。
    "ZONE_CORE":     (False, 12),
}
# 刷怪导演 ALDSpawnDirector×1：波次五区（FOREST 6/RIVER 7/FACTORY 8/
# STATION 10/CORE 12）靠它把环带刷怪注册进据点、达额封口，没有它
# 波次区永不封口。读 LDSpawnDirector.h/.cpp 确认：刷怪环带 35~55m
# 绕玩家位置、营地安全区看 CampCenter 属性（默认原点、半径 25m），
# 不依赖导演 Actor 自身位置；Pool 可选（没放池直接 Spawn）、DayNight
# 未填 BeginPlay 自动找。故摆营地原点上方 300cm 纯为编辑器里好找、
# 不与篝火本体叠选，camp_center 显式写原点校正漂移。旧版新建
# L_Main 时 main() 直摆的 label=SpawnDirector（无 tag）会被认领补
# tag/文件夹不重复摆；手工摆的真类同理认领，多于 1 个只警告不删。
# 类探不到（C++ 未编译）先摆同 label/tag 占位标记，标记不会刷怪/
# 注册，编译后重跑自动替换。
SPAWN_DIRECTOR_LABEL = "LD_SpawnDirector"
SPAWN_DIRECTOR_TAG = "LD_SpawnDirector"
SPAWN_DIRECTOR_CLASS_PATH = "/Script/LastDawn.LDSpawnDirector"
SPAWN_DIRECTOR_LOCATION = (0.0, 0.0, 300.0)
# 预置区盒内预置感染者补缺表：ZoneId -> [(槽位名, 相对据点中心
# XY 偏移 cm, yaw)]。表长是盒内目标总数、不是每次必摆数：摆放前
# 先数盒内已有真类感染者（及 LD_Camp01 未编译时留下的
# LD_InfectedSpawn 刷怪点标记），只补缺口——沉陷街区在 LD_Camp01
# 已有 ld_generate_camp01.py 摆的 2 只（废墟01周边，盒内），本脚本
# 在该关卡 0 新增、不重复计数；L_Main 骨架两区皆空，医院补 3 只、
# 沉陷街区补 2 只。偏移都在据点盒半长 1500cm 内，Z=130 与
# LD_Camp01 预置怪同口径（胶囊中心，盒 Z 半长 500、据点 Z=200
# 罩得住）。点位是骨架点位：医院冷库/走廊/大厅、沉陷街区西南/
# 东北，正式场景线按建筑精修时挪位置即可，label/tag 口径不变；
# 避开抗体触发点（医院西南象限 7300,-1700）与章节触发点不重叠。
# 类探不到走占位标记机制（同 label/唯一 tag，编译后重跑替换），
# 标记不算预置怪、该区仍不可清剿，校验脚本会 FAIL 提醒。
INFECTED_CLASS_PATH = "/Script/LastDawn.LDInfectedCharacter"
PREPLACED_INFECTED_PLACEMENTS = {
    "ZONE_HOSPITAL": [
        ("ColdStorage", (-700.0, -700.0), 45.0),   # 冷库（西南，近抗体点不重叠）
        ("Corridor", (0.0, 0.0), 180.0),           # 走廊（据点中心）
        ("Hall", (700.0, 700.0), -135.0),          # 大厅（东北）
    ],
    "ZONE_RUIN": [
        ("Southwest", (-600.0, -600.0), 45.0),     # 街区西南（避 Camp01 已有两点）
        ("Northeast", (600.0, 600.0), -135.0),     # 街区东北
    ],
}
# CH6 终局点：ZONE_CORE 据点盒内、观测站深处母体处（LDFinaleTrigger.h
# 摆法说明）。RequiredChapter 保持 C++ 默认 0 不设门槛：章节推进触发器
# （ALDChapterTrigger×5）已由本脚本摆放，但尚未在编辑器实跑验证章节
# 能否真实推到 CH6，未验证前设 6 仍有永不触发的软锁风险（见该头文件
# 注释）；以摆放位置为门槛。验证通过后要改门槛须同步改下方显式写入值。
FINALE_LOCATION = (8000.0, 8000.0, 150.0)
FINALE_LABEL = "LD_FinaleTrigger_CH6"
# 营地篝火点：原点，与 Camp01 篝火石圈/暖光同心。ALDCampfire 类已
# 落盘（World/LDCampfire.h，安全区/烹饪站/血量陷落），编译后探类
# 摆真类并接 FinaleTrigger 引用；未编译探不到时先摆标记，重跑替换。
CAMPFIRE_LOCATION = (0.0, 0.0, 0.0)
CAMPFIRE_LABEL = "LD_Campfire_Core"
CAMPFIRE_CLASS_PATH = "/Script/LastDawn.LDCampfire"
# 营地工作台：篝火东南侧（420,-420），距篝火约 594cm——在篝火
# 取暖半径 700 内、烹饪交互半径 400 外，站在两站之间（距各约
# 300cm）可同时登记 Campfire/Workbench 两站；工作台站登记半径
# 400 与篝火烹饪半径同值。选点避开：五 NPC 站位（最近沈伯
# -320,-260）、帐篷（1020,260）、木屋（720,-820，距约 500cm）、
# 出生通道（-1250,0)->篝火、章节触发 CH2 盒（-550,500）。
# yaw=135 朝向篝火/营地中心（台面长边横对篝火，玩家站台与篝火
# 之间面朝台面时背对篝火暖光）。ALDWorkbench 类已落盘
# （World/LDWorkbench.h，站登记/交互开制作面板），编译后探类摆
# 真类；未编译探不到时先摆标记，重跑替换（标记阶段不登记站
# 标记，废铁护甲套等高级配方做不了，校验口径同菜园/篝火：
# ld_validate_camp01.py 须对真类缺失 FAIL，改一处改两处）。
# label/tag 口径：label=LD_Workbench_Camp、tag 含 LD_Workbench
# 与 label 本身（唯一 tag 查存量，与菜园同口径）；重建保留靠
# ensure_actor 幂等（已存在不挪位、只补 tag/文件夹并按表重写
# station_radius/interact_range 校正漂移）。
WORKBENCH_LOCATION = (420.0, -420.0, 0.0)
WORKBENCH_YAW = 135.0
WORKBENCH_LABEL = "LD_Workbench_Camp"
WORKBENCH_CLASS_PATH = "/Script/LastDawn.LDWorkbench"
WORKBENCH_STATION_RADIUS = 400.0
WORKBENCH_INTERACT_RANGE = 350.0
# 营地床铺：篝火东北侧（420,420），与工作台（420,-420）对篝火
# 镜像，距篝火约 594cm——在篝火取暖半径 700 内（睡前取暖）、
# 烹饪交互半径 400 外。选点避开：五 NPC 站位（最近林晚
# 850,620）、帐篷（1020,260）、出生通道（-1250,0)->篝火、
# 章节触发 CH2 盒（-550,500）。yaw=-135 床头朝篝火/营地中心。
# ALDBedroll 类已落盘（World/LDBedroll.h，睡眠系统），编译后
# 探类摆真类；未编译探不到时先摆标记，重跑替换（标记阶段
# 不能睡觉）。label/tag 口径：label=LD_Bedroll_Camp、tag 含
# LD_Bedroll 与 label 本身（唯一 tag 查存量，与工作台同口径）；
# ld_generate_camp01.py FORCE_REBUILD 保留名单含本类/label
# 前缀，重建营地不删床铺。本脚本未在编辑器实跑，摆放待
# 构建机编译后实跑验证。
BEDROLL_LOCATION = (420.0, 420.0, 0.0)
BEDROLL_YAW = -135.0
BEDROLL_LABEL = "LD_Bedroll_Camp"
BEDROLL_CLASS_PATH = "/Script/LastDawn.LDBedroll"
# 核心五 NPC 本体（Story.md §4.1~§4.5，Id 与
# ULDCampPopulationComponent.GetCoreNpcIds 一致）。真类
# ALDCampNpcCharacter（EditAnywhere FName 属性 npc_id）探到就摆真类
# 并写 npc_id，探不到（C++ 未编译/类未落盘）先摆占位标记并警告，
# 编译后重跑本脚本按 ensure_actor 占位替换机制自动换真类。
# 坐标按 Camp01 营地
# 布局避开帐篷（-520,-1020)/(-240,1120)/(1020,260)、木屋（720,-820)、
# 房车（560,940)、瞭望塔（1320,1320）与出生点通道（-1250,0)->篝火，
# 各站其职能点旁：沈伯守篝火、阿棠靠水箱、老锤靠工坊料堆、林晚在
# 帐篷区、小满靠瞭望塔（电台）。yaw 朝向营地中心/篝火。
# (NpcId, 名字, 坐标, yaw)
NPC_PLACEMENTS = [
    ("NPC_SHEN", "沈伯", (-320.0, -260.0, 0.0), 39.0),
    ("NPC_TANG", "阿棠", (950.0, -1150.0, 0.0), 129.0),
    ("NPC_CHUI", "老锤", (150.0, -1250.0, 0.0), 97.0),
    ("NPC_LIN",  "林晚", (850.0, 620.0, 0.0), -144.0),
    ("NPC_MAN",  "小满", (1000.0, 1080.0, 0.0), -133.0),
]
NPC_CLASS_PATH = "/Script/LastDawn.LDCampNpcCharacter"
# 章节推进触发器 ALDChapterTrigger×5（TargetChapter 2~6；Story.md
# §3.1 章末钩子）。触发盒半长默认 300/300/200（LDChapterTrigger.h），
# Z=100 使盒体罩住地面玩家胶囊。选点通则：贴各章章末关键点、但避开
# 据点中心正上方（据点盒半长 1500，下表据点内点位均为中心偏移
# ±900 的靠边象限，触发盒 600 见方仍落在据点盒内）与出生通道
# （-1250,0)->篝火；放在朝下一章/回营的出口侧，玩家补完主线离区时
# 自然重进触发盒复查（区内补完目标不会产生新 BeginOverlap，见头
# 文件）。条件判定在 ULDStoryComponent::TryAdvanceChapter 内，本表
# 文案仅展示（PrerequisiteDescription），改文案不改条件。
# (TargetChapter, 坐标, 前置条件展示文案)
CHAPTER_TRIGGER_PLACEMENTS = [
    # CH1->CH2：第一夜守围墙后回营地、电台收到循环广播（§3.1 CH1
    # 章末钩子）。营地篝火东南空地（围墙半边 1700 内）：偏开篝火本体
    # 与五 NPC 站位，触发盒边距出生通道（y=0）200cm、直走进营不
    # 误触，回营后在营内活动自然经过。
    (2, (-550.0, 500.0, 100.0),
     "完成第一夜守围墙后回营地（电台收到循环广播）"),
    # CH2->CH3：修复浊水河滩净水站、发现耐受者标记指向工业区
    # （§3.1 CH2 章末钩子）。ZONE_RIVER 据点（-5200,-6200）东北象限，
    # 即净水站靠营地/工业区方向的出口侧，不压据点中心。
    (3, (-4300.0, -5300.0, 100.0),
     "修复浊水河滩净水站后，循耐受者标记前往熔炉工业区"),
    # CH3->CH4：夺回冶炼线、日志揭露「灰霉抑制剂」批量生产
    # （§3.1 CH3 章末钩子）。ZONE_FACTORY 据点（4500,7800）西北
    # 象限，即冶炼线靠静默医院方向一侧，不压据点中心。
    (4, (5400.0, 6900.0, 100.0),
     "夺回熔炉工业区冶炼线、读到灰霉抑制剂日志后，前往静默医院"),
    # CH4->CH5：医院记录证实孢子源头在观测站、母体在「学习」营地
    # 位置（§3.1 CH4 章末钩子）。ZONE_HOSPITAL 据点（8200,-800）
    # 东南象限（病历/记录室一侧、离院回营方向），与下方冷库抗体
    # 触发点（西南象限）相距 1800cm 不重叠。抗体抉择本身也会做一次
    # 章节推进检查；本点是兜底复查——抉择时 CH4 主线未完成、之后
    # 补完，离院路上在此再查一次；已推到 CH5 时进区直接无操作。
    (5, (7300.0, 100.0, 100.0),
     "在静默医院查清抗体研究记录（冷库抉择后）离院回营地"),
    # CH5->CH6：夺回终点车站与信号塔、外界回电只接「带抗体样本的
    # 人」（§3.1 CH5 章末钩子）。ZONE_STATION 据点（-8200,800）东北
    # 象限，即信号塔靠尘幕之心（ZONE_CORE）方向的出发侧，不压中心。
    (6, (-7300.0, 1700.0, 100.0),
     "夺回终点车站与信号塔、收到外界回电后，前往尘幕之心"),
]
# CH4 冷库抗体抉择触发器 ALDAntibodyTrigger×1（Story.md §3.1 CH4 /
# §3.2 antibody_sample 二选一；LDAntibodyTrigger.h 摆法：静默医院
# 地下冷库样本柜前）。L_Main 是压缩骨架、无医院建筑，点位取
# ZONE_HOSPITAL 据点（8200,-800）西南象限冷库点位：偏开据点中心，
# 与 CH5 章节触发点（东南象限）分开；正式医院场景落盘后随冷库
# 样本柜位置迁移，label/tag 口径不变。RequiredChapter 保持 0 不设
# 门槛（防软锁，与 LDAntibodyTrigger.h 一致：章节触发器尚未在编辑器
# 验证能推到 CH4 前，设 4 有面板永远不弹的风险；以冷库摆放位置为
# 门槛）。验证通过后要设 4 须同步改下方显式写入值，否则重跑写回 0。
ANTIBODY_LOCATION = (7300.0, -1700.0, 100.0)
ANTIBODY_LABEL = "LD_AntibodyTrigger_CH4"
# 八区到达触发器 ALDReachTrigger×8（任务系统 Reach 目标的关卡调用方，
# ULDQuestComponent::NotifyReached(LocationTag)；此前无调用方，全部
# Reach 目标推进不了）。LocationTag 口径：Docs/Story.md §2 八大区域
# Id，与 LDQuestComponent 默认表 Reach 目标 TargetId 同名——填错/漏摆
# 一区，该区 Reach 任务（主线与 NPC 委托都有）永远完不成，校验脚本
# 对八区齐全唯一 FAIL。坐标对齐现有据点/营地：营地外七区直接复用
# STRONGHOLD_PLACEMENTS 的据点中心（不另抄一份坐标防漂移），营地
# ZONE_CAMP 用篝火原点抬高到与据点同 Z=200；盒半长与据点 Bounds
# 同为 1500/1500/500（30m×30m），即「走进据点盒 = 抵达该区」，营地
# 盒罩住围墙内（围墙半边 1700）与出生点（-1250,0,130）。各区盒互不
# 重叠（据点表已保证），不会一次进区误报两区。bRepeatable 保持
# false（同一次停留只报一次、离区重置，语义见 LDReachTrigger.h：
# 同区被多任务复用，不能只报一次锁死）。真类探不到走占位标记机制，
# 标记不会上报到达，编译后重跑自动替换。正式分区子关卡时触发器随
# 各区场景迁移，LocationTag/label/tag 口径不变；校验口径见
# ld_validate_camp01.py 的 EXPECTED["reach_zone_ids"]，改一处改两处。
REACH_TRIGGER_CLASS_PATH = "/Script/LastDawn.LDReachTrigger"
REACH_TRIGGER_BOX_EXTENT = (1500.0, 1500.0, 500.0)
REACH_TRIGGER_PLACEMENTS = [
    ("ZONE_CAMP", "晨光营地", (0.0, 0.0, 200.0)),
] + list(STRONGHOLD_PLACEMENTS)
# 营地菜园种植地块 ALDCropPlot×6（Story.md §2 营地地标「菜园」、
# 阿棠管菜园；种植线 World/LDCropPlot.h）。2 行×3 列网格摆在营地
# 西南角围墙内（围墙半边 1700）：列 X=-1420/-1140/-860、行
# Y=-1380/-1100，间距 280cm（土垄占位约 120cm 见方，留 160cm
# 走道；站在两行中间距每块地 140cm，在 InteractRange 350 内，
# 触屏交互不用逐块贴脸）。选点避开：帐篷01（-520,-1020，东侧
# 最近地块 -860,-1100 距其中心约 350cm）、油桶（-1250,-620）、
# 出生通道（-1250,0)->篝火、南门门洞（X=-1700、|Y|<230）、
# 章节触发 CH2 盒（-550,500 半长 300）、五 NPC 站位。L_Main 骨架
# 无营地建筑，同坐标落在空地、采集环带（半径>=3000）之外。
# PlotId 是存档对号标记（FLDCropPlotSaveData.PlotId，存档 v7 起
# WorldData.CropPlots 按此恢复）：每块唯一、改名等于换一块新地
# （旧档里该 Id 的作物状态不再恢复），不要随手改。label/tag 口径：
# label=LD_CropPlot_<PlotId>、tag 含 LD_CropPlot 与 label 本身
# （唯一 tag 查存量，与到达触发器同口径）；校验口径见
# ld_validate_camp01.py 的 EXPECTED["crop_plot_ids"]，改一处改
# 两处；ld_generate_camp01.py FORCE_REBUILD 保留名单含本类/label
# 前缀，重建营地不删菜园。
# 开局预置：01 成熟（进度 1.0，开局即可收获，兼种植教学锚点）、
# 02 幼苗（0.55）、其余空地由玩家播种；湿度统一 0.6（C++ 默认）。
# 预置只在 BeginPlay 生效，读档后以存档状态为准（ImportState
# 覆盖），不会每读档刷一茬。每次重跑本脚本按本表重写
# plot_id/b_start_planted/initial_* 校正漂移（同据点/NPC 口径），
# 但不挪已存在地块的位置、不动生长调参（GrowthDurationSeconds
# 等）；想手调预置请改本表，否则重跑写回表值。真类探不到走占位
# 标记机制（标记不能种植/存档，编译后重跑自动替换）。
# (PlotId, 坐标, bStartPlanted, InitialGrowthProgress01)
CROP_PLOT_CLASS_PATH = "/Script/LastDawn.LDCropPlot"
CROP_PLOT_PLACEMENTS = [
    ("Plot_Camp_01", (-1420.0, -1380.0, 0.0), True, 1.0),   # 成熟，可收获
    ("Plot_Camp_02", (-1140.0, -1380.0, 0.0), True, 0.55),  # 幼苗
    ("Plot_Camp_03", (-860.0, -1380.0, 0.0), False, 0.0),   # 空地
    ("Plot_Camp_04", (-1420.0, -1100.0, 0.0), False, 0.0),
    ("Plot_Camp_05", (-1140.0, -1100.0, 0.0), False, 0.0),
    ("Plot_Camp_06", (-860.0, -1100.0, 0.0), False, 0.0),
]
CROP_PLOT_INITIAL_MOISTURE01 = 0.6
# 营地畜牧围栏 ALDLivestockPen×2（畜牧线 World/LDLivestockPen.h，
# 2027-01-01 集成批）：菜园东侧南墙边一排（围墙半边 1700、
# 南墙 Y=-1700），围栏占地 300x300（HitBox 半长 150）：鸡栏
# 中心 (-400,-1480) 占 X -550~-250、羊栏中心 (60,-1480) 占
# X -90~210，两栏间留 160cm 走道、北侧 Y=-1330 起为营内
# 空地站位交互（InteractRange 350）。选点避开：菜园东列
# (-860,-1380/-1100)、雨水收集器02 (-620,-1380，距鸡栏西缘
# 70cm)、帐篷01 (-520,-1020)、老锤站位 (150,-1250，羊栏
# 北缘外 80cm)、木箱 (420,-1280)/(520,-1210)、净水器
# (820,-1480)、出生通道与南门门洞。L_Main 骨架无营地建筑，
# 同坐标落在空地。PenId 是存档对号标记（存档 v24
# WorldData.LivestockPens 按此恢复）：每栏唯一、不要随手改。
# label=LD_LivestockPen_<PenId>、tag 含 LD_LivestockPen 与
# label 本身；校验口径见 ld_validate_camp01.py 的
# EXPECTED["livestock_pen_*"]，改一处改两处；
# ld_generate_camp01.py FORCE_REBUILD 保留名单含本类/label
# 前缀。开局预置：鸡 3 只/羊 2 只、初始饱食各 600 秒
# （半顿量：鸡栏约 10 分钟产首蛋兼教学，羊栏需玩家喂食
# 续产；预置只在 BeginPlay 生效，读档以存档为准）。每次
# 重跑按本表重写 pen_id/initial_* 校正漂移，不挪位置。
# 真类探不到走占位标记（标记不能喂食/收获/存档，编译后
# 重跑自动替换）。
# (PenId, 坐标, 物种 Chicken/Sheep, 预置只数, 初始饱食秒)
LIVESTOCK_PEN_CLASS_PATH = "/Script/LastDawn.LDLivestockPen"
LIVESTOCK_PEN_PLACEMENTS = [
    ("Pen_Camp_01", (-400.0, -1480.0, 0.0), "Chicken", 3, 600.0),
    ("Pen_Camp_02", (60.0, -1480.0, 0.0), "Sheep", 2, 600.0),
]
LIVESTOCK_SPECIES_ORDER = ["None", "Chicken", "Sheep"]  # 与 C++ ELDLivestockSpecies 序一致
LIVESTOCK_PEN_INTERACT_RANGE = 350.0
# 河湾钓点 ALDFishingSpot×2（钓鱼线 World/LDFishingSpot.h：抛竿->
# 等待->咬钩窗口收竿->生鱼入包->篝火烤鱼）。选点：浊水河滩据点
# ZONE_RIVER 中心 (-5200,-6200) 南侧水岸一线，Y=-8000 在据点盒
# （半长 1500，南界 Y=-7700）与到达触发盒之外——站在岸边钓鱼不
# 触发据点封口/到达上报，往北走进盒内才算进区；两点 X 相隔
# 1200cm 分开站位，避开 CH3 章节触发点 (-4300,-5300)。L_Main
# 骨架无河流水面网格，同坐标落在地面南缘空地，正式河湾场景
# 落盘后随水岸线迁移，SpotId/label/tag 口径不变。yaw=180 朝南
# （-X）：钓点本地 +X 朝水面（浮标占位摆在 +X 前方 140cm），
# 朝南即浮标落向河湾方向。SpotId 是钓点认领标记（不进存档，
# 垂钓状态不持久化）：每点唯一，校验口径见 ld_validate_camp01.py
# 的 EXPECTED["fishing_spot_ids"]，改一处改两处；
# ld_generate_camp01.py FORCE_REBUILD 保留名单含本类/label 前缀，
# 重建营地不删钓点。label=LD_FishingSpot_<SpotId>、tag 含
# LD_FishingSpot 与 label 本身（唯一 tag 查存量，与菜园同口径）。
# 每次重跑按本表重写 spot_id/interact_range 校正漂移，不挪已存在
# 钓点的位置、不动等待/概率调参。真类探不到走占位标记机制
# （标记不能垂钓，编译后重跑自动替换）。
# (SpotId, 坐标, yaw)
FISHING_SPOT_CLASS_PATH = "/Script/LastDawn.LDFishingSpot"
FISHING_SPOT_PLACEMENTS = [
    ("Fishing_River_01", (-5800.0, -8000.0, 0.0), 180.0),
    ("Fishing_River_02", (-4600.0, -8000.0, 0.0), 180.0),
]
FISHING_SPOT_INTERACT_RANGE = 350.0
# 河湾涉水水域 ALDWaterVolume×2（涉水线 World/LDWaterVolume.h：
# 浅/深分档减速+体力体温+出水湿身，感染者进水 ×0.6 不溺水）。
# 选点：接钓点水岸一线往南（-Y）两条相接的带——浅滩带
# Y=-8800..-8100、河道深水带 Y=-9500..-8800，X 同为
# -6700..-3700（半长 1500 罩住两钓点 X=-5800/-4600 正前方
# 水面，玩家从任一钓点下水都先浅后深）；浅滩北界 Y=-8100
# 距钓点站位 Y=-8000 留 100cm，站在钓点垂钓胶囊（半径
# 42）不压水盒、不会边钓鱼边涉水扣体温。两带在 Y=-8800
# 相接不重叠，跨界时胶囊短暂同压两盒由 C++ 共享状态按
# 最深档结算（不双份扣体力）。盒顶=水面线（C++ 水深判定
# 口径）：浅滩盒中心 Z=-25、半高 60 -> 水面 Z=35，站河床
# （地面 Z=0）水深 35 判浅（<=70）；深水盒中心 Z=-5、半高
# 90 -> 水面 Z=85，水深 85 判深（>70，近腰）。盒底埋入
# 地面以下无妨。可见水面由 C++ ALDWaterVolume 自带（引擎
# Plane 贴盒顶 Z=35/85、浅灰绿较透/深暗灰绿较实，材质
# 回退链见 World/LDWaterVolume.h 类注释），本脚本只写
# surface_depth_class 分档、不摆水面网格；正式河湾场景
# 落盘、河床下挖后按新河床高重算盒中心 Z（水深=盒顶-
# 脚下，口径不变），WaterId/label/tag 不变。
# WaterId 是摆放/校验认领标记（不进存档，涉水/湿身瞬时
# 状态）：每片唯一，校验口径见 ld_validate_camp01.py 的
# EXPECTED["water_volume_ids"]，改一处改两处；
# ld_generate_camp01.py FORCE_REBUILD 保留名单含本类/label
# 前缀，重建营地不删水域。label=LD_WaterVolume_<WaterId>、
# tag 含 LD_WaterVolume 与 label 本身（唯一 tag 查存量，
# 与钓点同口径）。每次重跑按本表重写 water_id/box_extent/
# surface_depth_class 校正漂移（box_extent 决定水面线，
# 被改偏水深分档就错；surface_depth_class 决定水面呈现
# 深浅色，深水盒漏写会呈现成浅滩色），不挪已存在水域的
# 位置、不动减速/体力/体温/水面颜色调参；想手调水面线
# 请改本表，否则重跑写回表值。真类探不到走占位标记机制
# （标记不能涉水也无水面，编译后重跑自动替换）。
# (WaterId, 坐标, 盒半尺寸, 水面分档 Shallow/Deep)
WATER_VOLUME_CLASS_PATH = "/Script/LastDawn.LDWaterVolume"
WATER_VOLUME_PLACEMENTS = [
    ("Water_River_Shallow", (-5200.0, -8450.0, -25.0),
     (1500.0, 350.0, 60.0), "Shallow"),   # 浅滩带，水面 Z=35
    ("Water_River_Deep", (-5200.0, -9150.0, -5.0),
     (1500.0, 350.0, 90.0), "Deep"),      # 河道深水带，水面 Z=85
]
# ELDWaterSurfaceClass 枚举序（UE Python 枚举名不可用时
# 整数序回退，口径同搜刮点 scavenge_type）
WATER_SURFACE_CLASS_ORDER = ["Shallow", "Deep"]
# 营地雨水收集器 ALDRainCollector×2（生存补水源：下雨蓄浑水
# DirtyWater -> 取水 -> 篝火烧开成净水，World/LDRainCollector.h）。
# 选点：01 在营地水箱（1260,-1080）西南、阿棠站位（950,-1150）
# 东南空地（距水箱中心约 269cm、集雨盘半径约 85cm 不压水箱，
# 距阿棠约 184cm 不挡站位），与水箱同属营地水源角；02 在菜园
# 东侧（-620,-1380，距最近地块 Plot_Camp_03/06 中心约 240cm、
# 盘缘不压土垄，距帐篷01（-520,-1020）约 374cm），取浑水浇地/
# 烧水都顺路。两台都在围墙半边 1700 内、避出生通道与五 NPC
# 站位。L_Main 骨架无营地建筑，同坐标落在空地。
# CollectorId 是存档对号标记（FLDRainCollectorSaveData.
# CollectorId，存档 v9 起 WorldData.RainCollectors 按此恢复
# 蓄水）：每台唯一、改名等于换一台新收集器（旧档该 Id 蓄水
# 不再恢复），不要随手改。label/tag 口径：label=
# LD_RainCollector_<CollectorId>、tag 含 LD_RainCollector 与
# label 本身（唯一 tag 查存量，与菜园/钓点同口径）；校验口径
# 见 ld_validate_camp01.py 的 EXPECTED["rain_collector_ids"]，
# 改一处改两处；ld_generate_camp01.py FORCE_REBUILD 保留名单
# 含本类/label 前缀，重建营地不删收集器。
# 开局预置：01 蓄 4 份浑水（开局即可取水+篝火烧水，兼教学
# 锚点）、02 空桶靠下雨蓄。预置只在 BeginPlay 生效，读档后以
# 存档蓄水为准（ImportState 覆盖），不会每读档刷一桶。每次
# 重跑本脚本按本表重写 collector_id/initial_water_units/
# interact_range 校正漂移（同菜园口径），但不挪已存在收集器
# 的位置、不动蓄水/蒸发调参；想手调预置请改本表。真类探不到
# 走占位标记机制（标记不能蓄水/取水/存档，编译后重跑自动
# 替换）。玩家自建收集器走建造构件表 RainCollector 行，与
# 本表预置同类，不在此摆放。
# (CollectorId, 坐标, InitialWaterUnits)
RAIN_COLLECTOR_CLASS_PATH = "/Script/LastDawn.LDRainCollector"
RAIN_COLLECTOR_PLACEMENTS = [
    ("Rain_Camp_01", (1080.0, -1280.0, 0.0), 4.0),  # 水箱旁，预置 4 份
    ("Rain_Camp_02", (-620.0, -1380.0, 0.0), 0.0),  # 菜园东侧，空桶
]
RAIN_COLLECTOR_INTERACT_RANGE = 350.0
# 营地净水器 ALDWaterPurifier×1（无人值守批量过滤：放入浑水
# DirtyWater -> 定时过滤 -> 净水 CleanWater 存内仓取出，滤芯
# 耐久耗尽扣纤维更换，World/LDWaterPurifier.h）。选点：营地
# 水源角南侧（820,-1480），距雨水收集器 01（1080,-1280）约
# 328cm——取浑水转身即放入净水器（交互距离各 350），距阿棠
# 站位（950,-1150）约 355cm 不挡站位，距水箱（1260,-1080）
# 约 594cm、距营地木箱（520,-1210）约 406cm 不压杂物；yaw=120
# 出水嘴面朝营地中心/篝火方向。在围墙半边 1700 内、避出生
# 通道与五 NPC 站位；L_Main 骨架无营地建筑，同坐标落在空地。
# PurifierId 是存档对号标记（FLDWaterPurifierSaveData.
# PurifierId，存档 v15 起 WorldData.WaterPurifiers 按此恢复
# 队列/内仓/滤芯）：唯一、改名等于换一台新净水器（旧档该 Id
# 状态不再恢复），不要随手改。label/tag 口径：label=
# LD_WaterPurifier_<PurifierId>、tag 含 LD_WaterPurifier 与
# label 本身（唯一 tag 查存量，与收集器同口径）；校验口径见
# ld_validate_camp01.py 的 EXPECTED["water_purifier_ids"]，
# 改一处改两处；ld_generate_camp01.py FORCE_REBUILD 保留名单
# 含本类/label 前缀，重建营地不删净水器。
# 开局预置：空仓满滤芯（C++ BeginPlay 默认，本表不写队列/内仓
# 预置；读档后以存档为准、不会每读档刷满滤芯）。每次重跑按本
# 表重写 purifier_id/interact_range 校正漂移，不挪已存在净水
# 器的位置、不动过滤/容量调参；想手调请改本表。真类探不到走
# 占位标记机制（标记不能过滤/存取/存档，编译后重跑自动
# 替换）。玩家自建净水器走建造构件表 WaterPurifier 行，与本
# 表预置同类，不在此摆放。
# (PurifierId, 坐标, yaw)
WATER_PURIFIER_CLASS_PATH = "/Script/LastDawn.LDWaterPurifier"
WATER_PURIFIER_PLACEMENTS = [
    ("Purifier_Camp_01", (820.0, -1480.0, 0.0), 120.0),  # 水源角南侧
]
WATER_PURIFIER_INTERACT_RANGE = 350.0
# 营地防御陷阱：尖刺陷阱 ALDSpikeTrap×4 + 绊索警报
# ALDTripwireAlarm×2（营地外围防线，Docs/DefenseTraps.md）。
# 选点（围墙半边 1700、南门门洞 X=-1700 且 |Y|<230 为唯一
# 缺口、散布营地净空 |X|<2150 且 |Y|<2150、出生通道
# (-1250,0)->篝火在墙内）：尖刺 01/02 守南门外两翼
# (-1980,±360，触发盒 280 见方内缘 Y=±220 只擦门洞边、
# 中央通道留空给玩家进出，夜袭感染者挤门洞时踩中两翼；
# 两座触发盒互不重叠，避开双陷阱减速残余局限），03/04 守
# 西/东围墙外中段 (0,±1980，墙外 280cm，翻墙/贴墙来袭
# 先踩尖刺)；绊索 01 横在南边公路来路上 (-2350,0，本地索
# 沿 Y、穿越方向 X，yaw=0 即横跨公路，散布公路走廊留空
# 不压散布），02 在北围墙外 (2050,0，yaw=0 索沿 Y 横挡
# 北来方向）。L_Main 骨架无营地建筑/围墙，同坐标落在空地
# （地面 ±10000 内），防线形状仍成立。
# TrapId/AlarmId 是存档对号标记（存档 v11 起
# WorldData.SpikeTraps/TripwireAlarms 按此恢复耐久/武装
# 状态）：每座/道唯一、改名等于换一座新陷阱（旧档该 Id
# 状态不再恢复），不要随手改。label/tag 口径：label=
# LD_SpikeTrap_<TrapId> / LD_TripwireAlarm_<AlarmId>、tag
# 含 LD_SpikeTrap / LD_TripwireAlarm 与 label 本身（唯一
# tag 查存量，与菜园/收集器同口径）；校验口径见
# ld_validate_camp01.py 的 EXPECTED["spike_trap_ids"] /
# ["tripwire_alarm_ids"]，改一处改两处；
# ld_generate_camp01.py FORCE_REBUILD 保留名单含两类/label
# 前缀，重建营地不删防线。
# 开局预置：尖刺满耐久 120（C++ 构造默认，本表不写 health，
# 读档后以存档耐久为准、不会每读档回满）；绊索 01 一次性
# (b_one_shot=True，南门主来路触发后垂落待玩家重新布置，
# 一次性状态进存档）、02 冷却型自动重新武装
# (b_one_shot=False）；LocationLabel 供 Toast 文案拼位置名
# （绑定未接，见 Docs/DefenseTraps.md 集成点）。每次重跑按
# 本表重写 trap_id/alarm_id/interact_range 与绊索
# b_one_shot/location_label 校正漂移，不挪已存在陷阱的
# 位置、不动伤害/冷却调参；想手调请改本表。真类探不到走
# 占位标记机制（标记不能扎伤/报警/存档，编译后重跑自动
# 替换）。玩家自建陷阱走建造构件表 SpikeTrap/TripwireAlarm
# 两行，与本表预置同类，不在此摆放。
# (TrapId, 坐标)
SPIKE_TRAP_CLASS_PATH = "/Script/LastDawn.LDSpikeTrap"
SPIKE_TRAP_PLACEMENTS = [
    ("Spike_Camp_01", (-1980.0, -360.0, 0.0)),  # 南门外西翼
    ("Spike_Camp_02", (-1980.0, 360.0, 0.0)),   # 南门外东翼
    ("Spike_Camp_03", (0.0, -1980.0, 0.0)),     # 西围墙外
    ("Spike_Camp_04", (0.0, 1980.0, 0.0)),      # 东围墙外
]
SPIKE_TRAP_INTERACT_RANGE = 350.0
# (AlarmId, 坐标, yaw, bOneShot, LocationLabel)
TRIPWIRE_ALARM_CLASS_PATH = "/Script/LastDawn.LDTripwireAlarm"
TRIPWIRE_ALARM_PLACEMENTS = [
    ("Tripwire_Camp_01", (-2350.0, 0.0, 0.0), 0.0, True,
     "营地南门外"),   # 公路来路，一次性
    ("Tripwire_Camp_02", (2050.0, 0.0, 0.0), 0.0, False,
     "营地北侧"),     # 北围墙外，冷却自动恢复
]
TRIPWIRE_ALARM_INTERACT_RANGE = 350.0
# 营地储物箱 ALDStorageChest×1（24 格仓储、与背包按格互转，
# World/LDStorageChest.h）。选点：工作台（420,-420）东南侧
# （560,-620），距工作台约 244cm——站在工作台与箱子之间可
# 轮流交互两件（交互距离各 350），距木屋（720,-820）约
# 256cm 不压建筑，避出生通道与五 NPC 站位；yaw=135 与工作台
# 同朝向篝火/营地中心（锁扣面朝玩家站位侧）。在围墙半边
# 1700 内；L_Main 骨架无营地建筑，同坐标落在空地。
# ChestId 是存档对号标记（FLDStorageChestSaveData.ChestId，
# 存档 v12 起 WorldData.StorageChests 按此恢复全部格子）：
# 唯一、改名等于换一台新箱子（旧档该 Id 内容不再恢复），
# 不要随手改。label/tag 口径：label=LD_StorageChest_<ChestId>、
# tag 含 LD_StorageChest 与 label 本身（唯一 tag 查存量，与
# 收集器同口径）；校验口径见 ld_validate_camp01.py 的
# EXPECTED["storage_chest_ids"]，改一处改两处；
# ld_generate_camp01.py FORCE_REBUILD 保留名单含本类/label
# 前缀，重建营地不删储物箱。
# 开局预置：InitialContents 本表不写（空箱开局，玩家存第一批
# 建材即教学；FLDItemAmount 数组的 Python 写法未经编辑器验证，
# 不编造。想放开局建材在细节面板填 InitialContents，读档后以
# 存档为准、不会每读档刷一份）。每次重跑按本表重写
# chest_id/interact_range 校正漂移，不挪已存在箱子的位置、
# 不动格数/初始内容调参；想手调请改本表。真类探不到走占位
# 标记机制（标记不能存取/存档，编译后重跑自动替换）。玩家
# 自建箱走建造构件表 StorageBox 行（木板 6 + 废铁 2，
# PieceClass 指 ALDStorageChest 本类），与本表预置同类，
# 不在此摆放。
# (ChestId, 坐标, yaw)
STORAGE_CHEST_CLASS_PATH = "/Script/LastDawn.LDStorageChest"
STORAGE_CHEST_PLACEMENTS = [
    ("Chest_Camp_01", (560.0, -620.0, 0.0), 135.0),  # 工作台旁
]
STORAGE_CHEST_INTERACT_RANGE = 350.0
# 游商 ALDWanderingTrader×1（白天摆摊交易、夜里离开、黎明刷新
# 库存，World/LDWanderingTrader.h）。选点：篝火东北侧
# （380,380），距篝火约 537cm 在取暖半径 700 内、与工作台
# （420,-420）隔篝火相对不抢站位，避出生通道与五 NPC 站位
# （最近林晚 850,620 距约 520cm）、帐篷（1020,260）；yaw=-135
# 面朝篝火/营地中心（货箱在身前 +X 朝玩家来向，玩家站篝火与
# 摊位之间交易）。在围墙半边 1700 内；L_Main 骨架无营地建筑，
# 同坐标落在空地。TraderId 是认领标记（非存档对号，库存不进
# 存档、黎明刷新）：唯一，改名须同步 ld_validate_camp01.py 的
# EXPECTED["wandering_trader_ids"]，改一处改两处；
# ld_generate_camp01.py FORCE_REBUILD 保留名单含本类/label
# 前缀，重建营地不删游商。label/tag 口径：
# label=LD_WanderingTrader_<TraderId>、tag 含 LD_WanderingTrader
# 与 label 本身（唯一 tag 查存量，与储物箱同口径）。每次重跑按
# 本表重写 trader_id/interact_range 校正漂移，不挪已存在游商的
# 位置、不动库存/价格表调参；想手调请改本表或蓝图。真类探不到
# 走占位标记机制（标记不能交易，编译后重跑自动替换）。
# (TraderId, 坐标, yaw)
WANDERING_TRADER_CLASS_PATH = "/Script/LastDawn.LDWanderingTrader"
WANDERING_TRADER_PLACEMENTS = [
    ("Trader_Camp_01", (380.0, 380.0, 0.0), -135.0),  # 篝火东北侧
]
WANDERING_TRADER_INTERACT_RANGE = 350.0
# 营地快速旅行路牌 ALDFastTravelSign×1（FT_CAMP/ZONE_CAMP，
# 直传回营目的地，World/LDFastTravelSign.h）。七区牌只摆
# L_Main（Tools/Level/place_fast_travel_signs.py 八牌表，含
# 本营地牌）；本脚本再摆一份营地牌，是为了 LD_Camp01 也能
# 解锁/使用回营牌且校验有据（run_all 第 15 步以 LEVEL_PATH
# 指向 LD_Camp01 跑本脚本补齐）。两脚本 label/tag/坐标完全
# 一致，L_Main 内谁先跑都幂等不重复（ensure_actor 按 label/
# 唯一 tag 查存量）；两关卡各一份同 SignId 不冲突（不同关卡
# 不同时加载，注册表按关卡 Actor 注册；解锁集合走存档共享）。
# 选点由现有营地常量推导：篝火原点、出生点 (-1250,0,130)、
# 工作台 (420,-420)、床铺 (420,420)、沈伯 (-320,-260)、
# 伙伴犬 (-700,350)、CH2 触发盒 (-550,500) 半长 300——取
# 篝火西南侧 (-650,-350,0)：距篝火约 738cm 不挡篝火本体、
# 偏离出生通道（y=0）350cm 不挡出生进营、距沈伯约 342cm、
# 在 CH2 触发盒外；yaw=28.3 板面朝篝火，传送落点约
# (-456,-246) 不落进篝火/出生通道。解锁半径 600：出生点距
# 牌约 695cm 不自动解锁，走进营地途中自然解锁。
# ⚠️ 待编辑器核对：正式建筑/围墙/散布落位后确认不埋墙、
# 不悬空、不挡南门进出。SignId 是存档对号（已解锁集合按
# SignId 落盘），改名等于换一块新牌，不要随手改；校验口径
# 见 ld_validate_camp01.py 的 EXPECTED["fast_travel_camp_*"]
# （营地牌恰好 1 个真类，缺失/重复/占位 FAIL），改一处改
# 两处；与 place_fast_travel_signs.py 的 CAMP_SIGN 亦须同步；
# ld_generate_camp01.py FORCE_REBUILD 保留名单含本类/label
# 前缀，重建营地不删营地牌。label/tag 口径与七区牌一致：
# label=LD_FastTravelSign_FT_CAMP、tag 含 LD_FastTravelSign、
# LD_FastTravel_FT_CAMP 与 label 本身。
CAMP_FAST_TRAVEL_SIGN_CLASS_PATH = "/Script/LastDawn.LDFastTravelSign"
CAMP_FAST_TRAVEL_SIGN_ID = "FT_CAMP"
CAMP_FAST_TRAVEL_SIGN_ZONE_ID = "ZONE_CAMP"
CAMP_FAST_TRAVEL_SIGN_DISPLAY_NAME = "晨光营地路牌"
CAMP_FAST_TRAVEL_SIGN_LOCATION = (-650.0, -350.0, 0.0)
CAMP_FAST_TRAVEL_SIGN_YAW = 28.3
# 伙伴犬 ALDCompanionDog×1（营地受伤的犬，喂食一次收服为伙伴，
# World/LDCompanionDog.h）。选点：营地西侧 (-700, 350)，在围墙
# 半边 1700 内、出生点 (-1250, 0) 东北约 650cm——玩家出生进营
# 路上先看见它（受伤侧卧待喂食），不挡南门通道与篝火圈；
# Z=55 为犬胶囊中心贴地高（犬体型小于人形，胶囊半高约 55，
# 与摆放表给定值一致，编辑器首跑看是否埋地/悬空再校）；
# yaw=-147.5 面朝出生点方向（atan2(0-350, -1250+700)≈-147.5°，
# 犬头朝玩家来向，喂食交互面对面）。全图恰好 1 只：存档 v13
# WorldData.CompanionDog 单结构体落盘、恢复找关卡预置犬
# ImportState，多摆会串状态（校验脚本对缺失/重复 FAIL）。
# 无 DogId 属性（单只不按 Id 对号）：label/tag 均为
# LD_CompanionDog（唯一 tag 查存量，与游商同口径）；
# ld_generate_camp01.py FORCE_REBUILD 保留名单含本类/label，
# 重建营地不删犬。每次重跑只补 tag/文件夹并重写
# interact_range 校正漂移，不挪已存在犬的位置、不动数值调参
# （已收服犬跟随玩家，位置本就随玩法变；想手调请改本表）。
# 真类探不到走占位标记机制（标记不能喂食/收服/存档，编译后
# 重跑自动替换）。在 L_Main 骨架无营地建筑，同坐标落在空地。
# (坐标, yaw)
COMPANION_DOG_CLASS_PATH = "/Script/LastDawn.LDCompanionDog"
COMPANION_DOG_LABEL = "LD_CompanionDog"
COMPANION_DOG_PLACEMENT = ((-700.0, 350.0, 55.0), -147.5)
COMPANION_DOG_INTERACT_RANGE = 350.0
# 营地摩托车 ALDMotorcycle×1（骑乘载具，World/LDMotorcycle.h；
# 主角 Interact 上车、HUD 油门/刹车/下车驾驶钮、存档 v16
# WorldData.Motorcycles 按 MotorcycleId 对号恢复位置/Yaw/燃料/
# 耐久）。选点：南门（X=-1700、|Y|<230 门洞）内侧北旁空地
# (-1350, 650)，车头 yaw=180 朝 -X 大门/公路方向，上车左转
# 即出门；距油桶（-980,520）约 390cm、木箱（-1120,1080）约
# 480cm、伙伴犬（-700,350）约 720cm、出生点（-1250,0）约
# 660cm，不挡出生通道（-1250,0)->篝火与门洞进出（车身半长
# 95cm、半宽 35cm，Y=650 远离门洞 |Y|<230）。Z=55 为碰撞盒
# 中心贴地高（盒半高 55，见 LDMotorcycle 构造注释），编辑器
# 首跑看是否埋地/悬空再校。MotorcycleId 唯一、改名等于换一台
# 新车（旧档该 Id 位置/燃料/耐久不再恢复），不要随手改；
# label=LD_Motorcycle_<MotorcycleId>、tag 含 LD_Motorcycle 与
# label 本身；校验口径见 ld_validate_camp01.py 的
# EXPECTED["motorcycle_ids"]，改一处改两处；
# ld_generate_camp01.py FORCE_REBUILD 保留名单含本类/label
# 前缀，重建营地不删摩托。开局预置：满油满耐久（C++ 默认，
# 本表不写燃料/耐久，读档后以存档为准、不会每读档刷满）。
# 每次重跑按本表重写 motorcycle_id/interact_range 校正漂移，
# 不挪已存在摩托的位置（骑走停别处是玩法状态，存档亦然）。
# 真类探不到走占位标记机制（标记不能骑乘/存档，编译后重跑
# 自动替换）。
# (MotorcycleId, 坐标, yaw)
MOTORCYCLE_CLASS_PATH = "/Script/LastDawn.LDMotorcycle"
MOTORCYCLE_PLACEMENTS = [
    ("Motorcycle_Camp_01", (-1350.0, 650.0, 55.0), 180.0),  # 南门内侧
]
MOTORCYCLE_INTERACT_RANGE = 350.0
# 营地电力（v17，Docs/PowerSystem.md）：发电机 ALDGenerator×1 +
# 电网围栏 ALDElectricFence×2。发电机选点南门内侧西旁空地
# (-1400,-650)：距出生点 (-1250,0) 约 667cm 不压出生通道、
# 距篝火原点约 1543cm、距摩托 (-1350,650) 隔门洞相对；预置
# 油 40（一桶量兼教学，InitialFuelUnits）。围栏两段守南门
# 入口两翼：段宽 300cm 沿本地 X，yaw=90 转沿 Y，中心
# (-1700,±380) 恰覆盖 Y=±(230..530)，门洞 |Y|<230 中央留空
# 给玩家进出、与围墙线 X=-1700 齐平；距发电机约 403/1093cm
# 均在电缆 3000cm 内，触发盒互不重叠（Y 间隔 760）。尖刺
# 01/02 在门外 (-1980,±360) 与围栏错层不重叠。GeneratorId/
# FenceId 是存档 v17 对号标记，唯一勿改名；label/tag 口径同
# 摩托（LD_Generator_<Id> / LD_ElectricFence_<Id>）；校验见
# ld_validate_camp01.py EXPECTED["generator_ids"/"electric_fence_ids"]，
# ld_generate_camp01.py 保留名单含两类/label 前缀。每次重跑
# 重写 id/interact_range 与发电机 initial_fuel_units 校正漂移，
# 不挪已存在位置。真类探不到走占位标记。玩家自建走建造构件
# 表 Generator/ElectricFence 两行，与预置同类。
# (GeneratorId, 坐标, yaw, InitialFuelUnits)
GENERATOR_CLASS_PATH = "/Script/LastDawn.LDGenerator"
GENERATOR_PLACEMENTS = [
    ("Gen_Camp_01", (-1400.0, -650.0, 0.0), 0.0, 40.0),  # 南门内侧西旁
]
GENERATOR_INTERACT_RANGE = 350.0
# (FenceId, 坐标, yaw)
ELECTRIC_FENCE_CLASS_PATH = "/Script/LastDawn.LDElectricFence"
ELECTRIC_FENCE_PLACEMENTS = [
    ("Fence_Camp_01", (-1700.0, -380.0, 0.0), 90.0),  # 南门西翼
    ("Fence_Camp_02", (-1700.0, 380.0, 0.0), 90.0),   # 南门东翼
]
ELECTRIC_FENCE_INTERACT_RANGE = 350.0
# 自动弩塔 ALDAutoTurret×1（营地防御，World/LDAutoTurret.h；
# 40W/座、优先级 90 低于电网围栏 100，弹仓装 Ammo_Arrow）。
# 选点南门内侧东旁空地 (-1450, 350)：距东翼围栏 (-1700,380)
# 约 252cm、距摩托 (-1350,650) 约 316cm、距出生点 (-1250,0)
# 约 403cm，不挡门洞 |Y|<230 与出生通道；yaw=180 弩头朝 -X
# 南门来路，射程 1800cm 覆盖门外一段。距发电机 (-1400,-650)
# 约 1001cm 在电缆 3000cm 内。电力账：2 段围栏 60W+弩塔 40W
# 恰满发电机 100W，再加用电设备必有一台超载断电（有意取舍）。
# TurretId 是存档对号标记（Export/Import 已备、待 v18 线接入
# 存档系统，本批未升版本），唯一勿改名；label/tag 口径同围栏
# （LD_AutoTurret_<Id>）；校验见 ld_validate_camp01.py
# EXPECTED["auto_turret_ids"]，ld_generate_camp01.py 保留名单
# 含本类/label 前缀。每次重跑重写 turret_id/interact_range
# 校正漂移，不挪已存在位置、不动弹仓/功率调参。真类探不到走
# 占位标记。玩家自建走建造构件表 AutoTurret 行，与预置同类。
# (TurretId, 坐标, yaw)
AUTO_TURRET_CLASS_PATH = "/Script/LastDawn.LDAutoTurret"
AUTO_TURRET_PLACEMENTS = [
    ("Turret_Camp_01", (-1450.0, 350.0, 0.0), 180.0),  # 南门内侧东旁
]
AUTO_TURRET_INTERACT_RANGE = 350.0
# 探照灯 ALDSearchlight×1（v21，Docs/PowerSystem.md；15W/
# 优先级 10 照明最低档，夜间自动亮、白天自动灭，可手动覆盖）。
# 选点南门内侧西旁 (-1500, -350)：围墙线 X=-1700 内侧 200cm、
# 西翼围栏 (-1700,-380) 东北约 202cm，不挡门洞 |Y|<230 与
# 出生通道（距出生点 (-1250,0) 约 430cm）；yaw=180 灯头朝
# -X 门外来路，射程 4500cm 罩住南门外一段。距发电机
# (-1400,-650) 约 316cm 在电缆 3000cm 内。电力账：预置总
# 负载 2 段围栏 60W+弩塔 40W+探照灯 15W=115W 超发电机
# 100W，探照灯优先级最低、默认超载断电（先保防御的既定
# 取舍，提示文案明说；玩家拆/停其他设备或加第二台发电机
# 后自动恢复供电）。SearchlightId 是存档 v21 对号标记，
# 唯一勿改名；label/tag 口径同围栏（LD_Searchlight_<Id>）；
# 校验见 ld_validate_camp01.py EXPECTED["searchlight_ids"]，
# ld_generate_camp01.py 保留名单含本类/label 前缀。每次重跑
# 重写 searchlight_id/interact_range 校正漂移，不挪已存在
# 位置、不动功率/光源调参。真类探不到走占位标记。玩家自建
# 走建造构件表 Searchlight 行，与预置同类。
# (SearchlightId, 坐标, yaw)
SEARCHLIGHT_CLASS_PATH = "/Script/LastDawn.LDSearchlight"
SEARCHLIGHT_PLACEMENTS = [
    ("Light_Camp_01", (-1500.0, -350.0, 0.0), 180.0),  # 南门内侧西旁朝门外
]
SEARCHLIGHT_INTERACT_RANGE = 350.0
# 营地太阳能板 ALDSolarPanel×1（v37 并网供电，World/
# LDSolarPanel.h、Docs/PowerSystem.md 太阳能板一节；正午峰值
# 60W、向 3000cm 内最近发电机注册出力）。选点：南门内侧
# 电力角空地 (-950,-700)——距发电机 Gen_Camp_01 (-1400,-650)
# 约 453cm 远在并网半径 3000 内、与探照灯 (-1500,-350)/
# 油桶 (-1250,-620)/菜园 Plot_Camp_06 (-860,-1100)/帐篷01
# (-520,-1020)/快速旅行牌 (-650,-350) 分别约 652/310/410/
# 536/461cm；占地 HitBox 半长 (70,90)、yaw=180 后世界
# X -1020..-880、Y -790..-610，与既有预置件不重叠，不挡
# 南门门洞 |Y|<230 与出生通道 (-1250,0)->篝火，南侧为菜园
# 低地块无高建筑遮挡（遮挡不模拟、纯站位叙事）。朝向口径：
# Actor yaw=180、pitch/roll=0——板面倾斜是拼装内建的
# （PanelFrame pitch=-30、低边前支柱在本地 +X、高边后支柱
# 在本地 -X，见 LDSolarPanel 布局表），yaw=180 把本地 +X
# 转向 -X（南），即板面低边朝南、面朝南上倾；切勿再给
# Actor 加 pitch，否则双重倾斜。SolarId 是存档 v37 对号
# 标记（WorldData.SolarPanels 按此恢复），唯一勿改名；
# label/tag 口径：label=LD_SolarPanel_<SolarId>、tag 含
# LD_SolarPanel 与 label 本身；校验口径见
# ld_validate_camp01.py 的 EXPECTED["solar_panel_ids"]，改一
# 处改两处；ld_generate_camp01.py FORCE_REBUILD 保留名单含
# 本类/label 前缀，重建营地不删太阳能板。开局预置：满耐久
# （C++ 默认，本表不写出力/耐久，读档后以存档为准）。真类
# 探不到走占位标记机制（标记不能发电并网，编译后重跑自动
# 替换）。玩家自建板走建造构件表 SolarPanel 行，与本表
# 预置同类，不在此摆放。
# (SolarId, 坐标, yaw)
SOLAR_PANEL_CLASS_PATH = "/Script/LastDawn.LDSolarPanel"
SOLAR_PANEL_PLACEMENTS = [
    ("SolarPanel_Camp_01", (-950.0, -700.0, 0.0), 180.0),  # 电力角朝南
]
SOLAR_PANEL_INTERACT_RANGE = 350.0
# 营地蓄电池组 ALDBatteryBank×1（电力角储能，与太阳能板/
# 发电机并网成组；类由并行批新建落盘，本脚本只按类路径
# 字符串引用、不依赖其代码先到，探不到走占位标记、类可用
# 后重跑自动替换）。选点：太阳能板与发电机之间
# (-1150,-850)——距太阳能板 (-950,-700) 约 250cm、发电机
# (-1400,-650) 约 320cm、油桶 (-1250,-620) 约 251cm、菜园
# Plot_Camp_05 (-1140,-1100) 约 250cm、帐篷01 (-520,-1020)
# 约 653cm，与既有预置件不重叠（蓄电池组实际占地待其类
# 落盘后 PIE 核站位，中心距均留了 250cm 量级余量），不挡
# 门洞/出生通道。yaw=0：按营地设施惯例本地 +X 为正面时
# 朝 +X（北、篝火/玩家来路侧）交互；若该类正面口径不同，
# PIE 核对后只改本表 yaw。BatteryId 按同批设施惯例为存档
# 对号标记（属性名 battery_id 已核对 ALDBatteryBank 的
# BatteryId UPROPERTY，与 generator_id/solar_id 同口径），
# 唯一勿改名；label/tag 口径：
# label=LD_BatteryBank_<BatteryId>、tag 含 LD_BatteryBank
# 与 label 本身；校验口径见 ld_validate_camp01.py 的
# EXPECTED["battery_bank_ids"]，改一处改两处；
# ld_generate_camp01.py FORCE_REBUILD 保留名单含本类/label
# 前缀。开局电量本表不写（走 C++ 默认、读档以存档为准）。
# (BatteryId, 坐标, yaw)
BATTERY_BANK_CLASS_PATH = "/Script/LastDawn.LDBatteryBank"
BATTERY_BANK_PLACEMENTS = [
    ("BatteryBank_Camp_01", (-1150.0, -850.0, 0.0), 0.0),  # 板与发电机之间
]
BATTERY_BANK_INTERACT_RANGE = 350.0
# 营地蜂箱 ALDBeehive×1（养蜂产蜜，World/LDBeehive.h、
# Docs/Beehive.md §5.7；v39 三系统集成批）。选点：菜园南侧
# 靠南墙 (-1140,-1600)——距菜园 Plot_Camp_02 (-1140,-1380)
# 约 220cm、Plot_Camp_01/03 (-1420/-860,-1380) 约 355cm、
# 雨水收集器02 (-620,-1380) 约 565cm、鸡栏西缘 (-550,-1480)
# 约 602cm，南墙 Y=-1700、箱体半宽约 30cm 不压墙；占地
# HitBox 半长 (38,30)，与既有预置件不重叠，不挡出生通道/
# 南门门洞。yaw=90：蜂箱正面（巢门/起降板）在本地 +X，
# yaw=90 把正面转向 +Y（北、菜园/玩家来路侧）交互。
# HiveId 是存档 v39 对号标记（WorldData.Beehives 按此恢
# 复），唯一勿改名；label/tag 口径：label=LD_Beehive_<HiveId>、
# tag 含 LD_Beehive 与 label 本身；校验口径见
# ld_validate_camp01.py 的 EXPECTED["beehive_ids"]，改一处
# 改两处；ld_generate_camp01.py FORCE_REBUILD 保留名单含本
# 类/label 前缀，重建营地不删蜂箱。开局预置：
# b_initial_colony=True（开局秋季野蜂群不安家，预置一座已
# 安家蜂箱、视为安家完成直接产蜜，秋季倍率 0.5 约 30 分钟
# 一份蜂蜜；预置只在 BeginPlay 生效，读档后以存档为准，
# 空箱同样入档防初始蜂群读档刷回）。每次重跑按本表重写
# hive_id/interact_range/b_initial_colony 校正漂移。真类探
# 不到走占位标记机制（标记不能产蜜/收获，编译后重跑自动
# 替换）。玩家自建箱走建造构件表 Beehive 行，与本表预置
# 同类，不在此摆放。
# (HiveId, 坐标, yaw)
BEEHIVE_CLASS_PATH = "/Script/LastDawn.LDBeehive"
BEEHIVE_PLACEMENTS = [
    ("Beehive_Camp_01", (-1140.0, -1600.0, 0.0), 90.0),  # 菜园南侧靠南墙，正面朝北
]
BEEHIVE_INTERACT_RANGE = 350.0
# 营地烛台 ALDCandleStand×2（蜂蜡照明线 World/LDCandleStand.h、
# Docs/CandleStand.md §5.6；存档 v40 CandleStands）。选点：
# 01 工作区 (620,-380)——工作台 (420,-420) 东北约 204cm、
# 储物箱 (560,-620) 约 247cm、地窖 (600,0) 约 381cm，夜里
# 赶工点一盏小光照台面周边（光照半径 450），不压木屋
# (720,-820)；02 庇护侧 (-60,820)——帐篷02 (-240,1120)
# 东南约 350cm、床铺 (420,420)/游商 (380,380) 约 625cm、
# 发酵桶 (0,1450) 约 633cm，睡前/守夜照明锚点。两台都在
# 围墙半边 1700 内、避出生通道 (-1250,0)->篝火与五 NPC
# 站位，HitBox 半长 26 不与既有预置件重叠；L_Main 骨架无
# 营地建筑，同坐标落在空地。yaw 朝篝火/营地中心（台体
# 近轴对称，纯摆景朝向）。
# StandId 是存档 v40 对号标记（WorldData.CandleStands 按此
# 恢复燃料/点燃/耐久）：每台唯一、改名等于换一台新烛台
# （旧档该 Id 状态不再恢复），不要随手改。label/tag 口径：
# label=LD_CandleStand_<StandId>、tag 含 LD_CandleStand 与
# label 本身；校验口径见 ld_validate_camp01.py 的
# EXPECTED["candle_stand_ids"]，改一处改两处；
# ld_generate_camp01.py FORCE_REBUILD 保留名单含本类/label
# 前缀，重建营地不删烛台。
# 开局预置（安全默认）：每台 initial_fuel_blocks=2（Docs
# §5.6 建议值，约 1200 游戏秒）+ b_initial_lit=False 默认
# 不点燃——类默认值本就是 0 蜡/不点燃，预置少量蜡让玩家
# 开局就能自己点（兼教学），未点燃时 GetLightAttraction
# BonusAt 恒 0、不引怪；点不点、引不引怪由玩家决定，不
# 替玩家开局点着。预置只在 BeginPlay 生效，读档后以存档
# 为准（空台同样入档防初始蜡读档刷回）。每次重跑按本表
# 重写 stand_id/interact_range/initial_fuel_blocks/
# b_initial_lit 校正漂移。真类探不到走占位标记机制（标记
# 不能点燃/照明，编译后重跑自动替换）。玩家自建台走建造
# 构件表 CandleStand 行，与本表预置同类，不在此摆放。
# (StandId, 坐标, yaw)
CANDLE_STAND_CLASS_PATH = "/Script/LastDawn.LDCandleStand"
CANDLE_STAND_PLACEMENTS = [
    ("CandleStand_Camp_01", (620.0, -380.0, 0.0), 149.0),   # 工作区
    ("CandleStand_Camp_02", (-60.0, 820.0, 0.0), -86.0),    # 帐篷庇护侧
]
CANDLE_STAND_INTERACT_RANGE = 350.0
CANDLE_STAND_INITIAL_FUEL_BLOCKS = 2
# 营地鞣皮架 ALDTanningRack×1（兽皮鞣制线
# World/LDTanningRack.h、Docs/TanningRack.md；存档 v40
# TanningRacks）。选点：北墙内侧通风处 (1450,500)——营地
# 边缘远离居住/工作区（生皮鞣制气味大、怕雨怕潮，靠墙
# 通风晾皮），距帐篷03 (1020,260) 约 492cm、小满站位
# (1000,1080) 约 734cm、瞭望塔 (1320,1320) 约 830cm；
# 架体宽约 200cm（本地 Y 向）、深约 90cm，yaw=180 把
# 正面（鞣制槽，本地 +X）转向 -X 朝营地中心，架宽沿 Y
# 占 400~600、架身 X 约 1405~1495，距北墙 X=1700 留
# 约 200cm 不压墙。在围墙半边 1700 内、避出生通道与五
# NPC 站位；L_Main 骨架无营地建筑，同坐标落在空地。
# RackId 是存档 v40 对号标记（WorldData.TanningRacks 按此
# 恢复架位/成品/耐久）：唯一、改名等于换一台新架（旧档
# 该 Id 状态不再恢复），不要随手改。label/tag 口径：
# label=LD_TanningRack_<RackId>、tag 含 LD_TanningRack 与
# label 本身；校验口径见 ld_validate_camp01.py 的
# EXPECTED["tanning_rack_ids"]，改一处改两处；
# ld_generate_camp01.py FORCE_REBUILD 保留名单含本类/label
# 前缀，重建营地不删鞣皮架。开局空架（类无初始内容预置
# 属性，玩家狩猎得兽皮自己挂，读档以存档为准）。每次
# 重跑按本表重写 rack_id/interact_range 校正漂移。真类探
# 不到走占位标记机制（标记不能投料/鞣制，编译后重跑自动
# 替换）。玩家自建架走建造构件表 TanningRack 行，与本表
# 预置同类，不在此摆放。
# (RackId, 坐标, yaw)
TANNING_RACK_CLASS_PATH = "/Script/LastDawn.LDTanningRack"
TANNING_RACK_PLACEMENTS = [
    ("TanningRack_Camp_01", (1450.0, 500.0, 0.0), 180.0),  # 北墙内侧通风处
]
TANNING_RACK_INTERACT_RANGE = 350.0
# 营地风力发电机 ALDWindTurbine×1（无油发电线
# World/LDWindTurbine.h、Docs/WindTurbine.md；存档 v41
# WindTurbines）。选点：营地西北角边缘空地 (1350,-1450)
# ——距发电机 Gen_Camp_01 (-1400,-650) 约 2864cm，在并网
# 半径 3000 内（开局即并网供营地电网，夜里晴 60W 守夜
# 不烧油的教学摆景）；距雨水收集器01 (1080,-1280) 约
# 314cm、水箱 (1260,-1080) 约 380cm、净水器 (820,-1480)
# 约 531cm、阿棠站位 (950,-1150) 约 500cm，塔基占地小
# （HitBox 罩塔基+控制盒）、转子直径约 360cm 在 5.3m 高
# 空不扫人头，与既有预置件不重叠，不挡出生通道/南门门
# 洞。yaw=0：迎风面本地 +X 朝北墙外空地。TurbineId 是
# 存档 v41 对号标记（WorldData.WindTurbines 按此恢复开
# 关/耐久）：唯一、改名等于换一台新机，不要随手改。
# label/tag 口径：label=LD_WindTurbine_<TurbineId>、tag
# 含 LD_WindTurbine 与 label 本身；校验口径见
# ld_validate_camp01.py 的 EXPECTED["wind_turbine_ids"]，
# 改一处改两处；ld_generate_camp01.py FORCE_REBUILD 保
# 留名单含本类/label 前缀，重建营地不删风机。开局预置：
# b_initial_power_enabled=True 开启（类默认即开，本表显
# 式重写校正漂移；读档后以存档开关为准）。真类探不到走
# 占位标记机制（标记不能发电并网，编译后重跑自动替
# 换）。玩家自建机走建造构件表 WindTurbine 行，与本表
# 预置同类，不在此摆放。
# (TurbineId, 坐标, yaw)
WIND_TURBINE_CLASS_PATH = "/Script/LastDawn.LDWindTurbine"
WIND_TURBINE_PLACEMENTS = [
    ("WindTurbine_Camp_01", (1350.0, -1450.0, 0.0), 0.0),  # 西北角边缘，迎风朝北
]
WIND_TURBINE_INTERACT_RANGE = 350.0
# 营地土窑 ALDKiln×1（烧炭线 World/LDKiln.h、
# Docs/Kiln.md；存档 v41 Kilns）。选点：篝火西南侧
# (-450,-480)——距篝火原点约 658cm（窑火光源半径 600
# 不与篝火暖光完全重叠、夜间吸引窑火列独立可感），距沈
# 伯站位 (-320,-260) 约 256cm、快速旅行牌 (-650,-350)
# 约 239cm、帐篷01 (-520,-1020) 约 545cm，不挡出生通道
# (-1250,0)->篝火（窑在通道南侧 480cm 外）。yaw=47：窑
# 口正面本地 +X 朝篝火/营地中心。KilnId 是存档 v41 对号
# 标记（WorldData.Kilns 按此恢复批状态/成品/耐久）：唯
# 一、改名等于换一座新窑，不要随手改。label/tag 口径：
# label=LD_Kiln_<KilnId>、tag 含 LD_Kiln 与 label 本身；
# 校验口径见 ld_validate_camp01.py 的
# EXPECTED["kiln_ids"]，改一处改两处；
# ld_generate_camp01.py FORCE_REBUILD 保留名单含本类/
# label 前缀，重建营地不删土窑。开局空窑、成品仓空（类
# 无初始内容预置属性，玩家砍木自己开第一窑，读档以存档
# 为准）。真类探不到走占位标记机制（标记不能烧炭，编译
# 后重跑自动替换）。玩家自建窑走建造构件表 Kiln 行，与
# 本表预置同类，不在此摆放。
# (KilnId, 坐标, yaw)
KILN_CLASS_PATH = "/Script/LastDawn.LDKiln"
KILN_PLACEMENTS = [
    ("Kiln_Camp_01", (-450.0, -480.0, 0.0), 47.0),  # 篝火西南侧，窑口朝篝火
]
KILN_INTERACT_RANGE = 350.0
# 营地熏肉架 ALDSmokehouse×1（熏制保鲜线
# World/LDSmokehouse.h、Docs/Smokehouse.md；存档 v41
# Smokehouses）。选点：篝火西北侧 (-450,480)，与土窑隔
# 篝火南北对置——距篝火原点约 658cm、伙伴犬 (-700,350)
# 约 282cm、油桶 (-980,520) 约 532cm、烛台02 (-60,820)
# 约 517cm、帐篷02 (-240,1120) 约 674cm，不挡出生通道
# （架在通道北侧 480cm 外），与晾晒架/鞣皮架错开不重
# 叠。yaw=-47：正面本地 +X 朝篝火/营地中心。
# SmokehouseId 是存档 v41 对号标记
# （WorldData.Smokehouses 按此恢复挂位/熏料/成品/耐
# 久）：唯一、改名等于换一架新架，不要随手改。label/tag
# 口径：label=LD_Smokehouse_<SmokehouseId>、tag 含
# LD_Smokehouse 与 label 本身；校验口径见
# ld_validate_camp01.py 的 EXPECTED["smokehouse_ids"]，
# 改一处改两处；ld_generate_camp01.py FORCE_REBUILD 保
# 留名单含本类/label 前缀，重建营地不删熏肉架。开局空
# 架无柴（类无初始内容预置属性，玩家自行挂肉投柴，读档
# 以存档为准）。真类探不到走占位标记机制（标记不能熏
# 制，编译后重跑自动替换）。玩家自建架走建造构件表
# Smokehouse 行，与本表预置同类，不在此摆放。
# (SmokehouseId, 坐标, yaw)
SMOKEHOUSE_CLASS_PATH = "/Script/LastDawn.LDSmokehouse"
SMOKEHOUSE_PLACEMENTS = [
    ("Smokehouse_Camp_01", (-450.0, 480.0, 0.0), -47.0),  # 篝火西北侧，正面朝篝火
]
SMOKEHOUSE_INTERACT_RANGE = 350.0
# 营地织布机 ALDLoom×1（纤维织布线 World/LDLoom.h、
# Docs/Loom.md；存档 v42 Looms）。选点：工作台 (420,-420)
# 东侧 (900,-420)，距工作台 480cm 同属制作区、距烛台01
# (620,-380) 约 283cm、距木屋 (720,-820) 约 438cm，不挡
# 出生通道。yaw=180 正面本地 +X 朝西向工作台/营地中心。
# LoomId 是存档 v42 对号标记（WorldData.Looms 按此恢复
# 织位/成品/耐久）：唯一、改名等于换一台新机，不要随手
# 改。label/tag 口径：label=LD_Loom_<LoomId>、tag 含
# LD_Loom 与 label 本身；校验口径见 ld_validate_camp01.py
# 的 EXPECTED["loom_ids"]，改一处改两处；
# ld_generate_camp01.py FORCE_REBUILD 保留名单含本类/
# label 前缀，重建营地不删织布机。开局空机（类无初始内
# 容预置属性，玩家自行投纤维，读档以存档为准）。真类探
# 不到走占位标记机制（标记不能织布，编译后重跑自动替
# 换）。玩家自建机走建造构件表 Loom 行，与本表预置同
# 类，不在此摆放。摆放未在编辑器实跑、站位待 PIE 核对。
# (LoomId, 坐标, yaw)
LOOM_CLASS_PATH = "/Script/LastDawn.LDLoom"
LOOM_PLACEMENTS = [
    ("Loom_Camp_01", (900.0, -420.0, 0.0), 180.0),  # 工作台东侧，正面朝工作台
]
LOOM_INTERACT_RANGE = 350.0
# 河湾捕鱼笼 ALDFishTrap×1（被动捕鱼线 World/LDFishTrap.h、
# Docs/FishTrap.md；存档 v43 FishTraps）。选点：两钓点
# Fishing_River_01 (-5800,-8000) 与 02 (-4600,-8000) 之间
# 岸线 (-5450,-8000)，距钓点 01 约 350cm 不挡垂钓站位、
# 同属河湾玩法示范区；yaw=-90 本地 +X 朝 -Y 水面（涉水
# 浅滩带 Y=-8100..-8800 在正前方，浮标落水侧、木桩在岸
# 侧，玩家站岸边 350cm 交互距离内投饵收鱼）。TrapId 是
# 存档 v43 对号标记（WorldData.FishTraps 按此恢复饵料/笼
# 仓/下笼态）：唯一、改名等于换一笼，不要随手改。
# label/tag 口径：label=LD_FishTrap_<TrapId>、tag 含
# LD_FishTrap 与 label 本身；校验口径见 ld_validate_camp01.py
# 的 EXPECTED["fish_trap_ids"]，改一处改两处；
# ld_generate_camp01.py FORCE_REBUILD 保留名单含本类/label
# 前缀，重建营地不删捕鱼笼。开局空笼未下笼（类无初始饵/
# 鱼预置属性，玩家投饵才开始判定，读档以存档为准）。真类
# 探不到走占位标记机制（标记不能投饵捕鱼，编译后重跑自
# 动替换）。玩家自建笼走建造构件表 FishTrap 行，与本表预
# 置同类，不在此摆放。摆放未在编辑器实跑、站位待 PIE 核对。
# (TrapId, 坐标, yaw)
FISH_TRAP_CLASS_PATH = "/Script/LastDawn.LDFishTrap"
FISH_TRAP_PLACEMENTS = [
    ("FishTrap_River_01", (-5450.0, -8000.0, 0.0), -90.0),  # 河湾岸线，+X 朝水
]
FISH_TRAP_INTERACT_RANGE = 350.0
# 营地制盐盘 ALDSaltPan×1（晒盐线 World/LDSaltPan.h、
# Docs/SaltPan.md；存档 v43 SaltPans）。选点：织布机
# (900,-420) 东南空地 (1150,-700)，距织布机约 375cm 同属
# 制作区、距雨水收集器01 (1080,-1280) 约 585cm 取脏水顺
# 路、露天无遮挡晒盐，不挡出生通道。yaw=180 正面本地 +X
# 朝西向营地中心。SaltPanId 是存档 v43 对号标记
# （WorldData.SaltPans 按此恢复水源/进度/成品盐）：唯一、
# 改名等于换一盘，不要随手改。label/tag 口径：
# label=LD_SaltPan_<SaltPanId>、tag 含 LD_SaltPan 与 label
# 本身；校验口径见 ld_validate_camp01.py 的
# EXPECTED["salt_pan_ids"]，改一处改两处；
# ld_generate_camp01.py FORCE_REBUILD 保留名单含本类/label
# 前缀，重建营地不删制盐盘。开局空盘（类无初始盐水/成品
# 预置属性，玩家注水晒第一批，读档以存档为准）。真类探
# 不到走占位标记机制（标记不能晒盐，编译后重跑自动替
# 换）。玩家自建盘走建造构件表 SaltPan 行，与本表预置同
# 类，不在此摆放。摆放未在编辑器实跑、站位待 PIE 核对。
# (SaltPanId, 坐标, yaw)
SALT_PAN_CLASS_PATH = "/Script/LastDawn.LDSaltPan"
SALT_PAN_PLACEMENTS = [
    ("SaltPan_Camp_01", (1150.0, -700.0, 0.0), 180.0),  # 制作区东侧，正面朝营地中心
]
SALT_PAN_INTERACT_RANGE = 350.0
# 营地储水罐 ALDWaterTank×1（净水仓储线
# World/LDWaterTank.h、Docs/WaterTank.md；存档 v43
# WaterTanks）。选点：菜园与净水器之间南侧空地
# (-180,-1050)，距菜园最近地块 Plot_Camp_03 (-860,-1380)
# 约 760cm、距净水器 (820,-1480) 约 1080cm、距雨水收集器
# 02 (-620,-1380) 约 550cm，玩家转运净水顺路；自建灌溉
# 塔建菜园中心时软管半径 1200 覆盖本罐（灌溉抽水顺序浑
# 水 > 本罐净水留 5 份 > 净水器兜底）。yaw=90 正面本地 +X
# 朝 +Y 营地中心（阀门/水位条可见）。TankId 是存档 v43
# 对号标记（WorldData.WaterTanks 按此恢复存水/漏水进
# 度）：唯一、改名等于换一罐，不要随手改。label/tag 口
# 径：label=LD_WaterTank_<TankId>、tag 含 LD_WaterTank 与
# label 本身；校验口径见 ld_validate_camp01.py 的
# EXPECTED["water_tank_ids"]，改一处改两处；
# ld_generate_camp01.py FORCE_REBUILD 保留名单含本类/label
# 前缀，重建营地不删储水罐。开局预置 initial_water_units
# =4 份净水作存取教学锚点（同雨水收集器01 预置口径，属
# 性由本表 extra_props 真写入、非手动项；预置只在
# BeginPlay 生效，读档后以存档存水为准、不会每读档刷
# 水）。真类探不到走占位标记机制（标记不能存取水，编译
# 后重跑自动替换）。玩家自建罐走建造构件表 WaterTank
# 行，与本表预置同类，不在此摆放。摆放未在编辑器实跑、
# 站位待 PIE 核对。
# (TankId, 坐标, yaw)
WATER_TANK_CLASS_PATH = "/Script/LastDawn.LDWaterTank"
WATER_TANK_PLACEMENTS = [
    ("WaterTank_Camp_01", (-180.0, -1050.0, 0.0), 90.0),  # 菜园/净水器之间，正面朝营地中心
]
WATER_TANK_INTERACT_RANGE = 350.0
WATER_TANK_INITIAL_WATER_UNITS = 4.0
# 营地奶酪压制架 ALDCheesePress×1（畜牧深加工线
# World/LDCheesePress.h、Docs/CheesePress.md；存档 v44
# CheesePresses）。选点：储水罐 (-180,-1050) 东侧空地
# (150,-1250)，距储水罐约 390cm、距净水器 (820,-1480)
# 约 710cm、距畜牧围栏 (-400,-1480) 约 600cm，投奶/取酪
# 与畜牧动线顺路，不挡出生通道。yaw=90 正面本地 +X 朝
# +Y 营地中心。CheesePressId 是存档 v44 对号标记
# （WorldData.CheesePresses 按此恢复压位/成品奶酪）：唯
# 一、改名等于换一架，不要随手改。label/tag 口径：
# label=LD_CheesePress_<CheesePressId>、tag 含
# LD_CheesePress 与 label 本身；校验口径见
# ld_validate_camp01.py 的 EXPECTED["cheese_press_ids"]，
# 改一处改两处；ld_generate_camp01.py FORCE_REBUILD 保
# 留名单含本类/label 前缀，重建营地不删压制架。开局空
# 架（类无初始奶/酪预置属性，玩家投羊奶压第一块，读
# 档以存档为准）。真类探不到走占位标记机制（标记不能
# 压酪，编译后重跑自动替换）。玩家自建架走建造构件表
# CheesePress 行，与本表预置同类，不在此摆放。摆放未
# 在编辑器实跑、站位待 PIE 核对。
# (CheesePressId, 坐标, yaw)
CHEESE_PRESS_CLASS_PATH = "/Script/LastDawn.LDCheesePress"
CHEESE_PRESS_PLACEMENTS = [
    ("CheesePress_Camp_01", (150.0, -1250.0, 0.0), 90.0),  # 储水罐东侧，正面朝营地中心
]
CHEESE_PRESS_INTERACT_RANGE = 350.0
# 营地玻璃工坊 ALDGlassworks×1（熔制玻璃罐线
# World/LDGlassworks.h、Docs/Glassworks.md；存档 v44
# Glassworks）。选点：土窑 (-450,-480) 西侧空地
# (-850,-250)，距土窑约 460cm 同属加工区、距太阳能板
# (-950,-700) 约 460cm、距熏肉架 (-450,480) 约 830cm，
# 炉口朝营地内侧。yaw=16 正面本地 +X 朝营地中心。
# GlassworksId 是存档 v44 对号标记（WorldData.
# Glassworks 按此恢复批状态/成品玻璃罐）：唯一、改名等
# 于换一座，不要随手改。label/tag 口径：
# label=LD_Glassworks_<GlassworksId>、tag 含
# LD_Glassworks 与 label 本身；校验口径见
# ld_validate_camp01.py 的 EXPECTED["glassworks_ids"]，
# 改一处改两处；ld_generate_camp01.py FORCE_REBUILD 保
# 留名单含本类/label 前缀，重建营地不删工坊。开局空炉
# （不预置烧制中状态，玩家开第一炉，读档以存档为准）。
# 真类探不到走占位标记机制（标记不能烧玻璃罐，编译后
# 重跑自动替换）。玩家自建座走建造构件表 Glassworks
# 行，与本表预置同类，不在此摆放。摆放未在编辑器实
# 跑、站位待 PIE 核对。
# (GlassworksId, 坐标, yaw)
GLASSWORKS_CLASS_PATH = "/Script/LastDawn.LDGlassworks"
GLASSWORKS_PLACEMENTS = [
    ("Glassworks_Camp_01", (-850.0, -250.0, 0.0), 16.0),  # 土窑西侧加工区，炉口朝营地中心
]
GLASSWORKS_INTERACT_RANGE = 350.0
# 营地外围稻草人诱饵 ALDScarecrow×1（营地防御线
# World/LDScarecrow.h、Docs/Scarecrow.md；存档 v44
# Scarecrows）。选点：营地西侧外围空地 (-1850,250)，距
# 自动弩塔 (-1450,350) 约 410cm、距摩托车 (-1350,650)
# 约 640cm、距尖刺陷阱西翼 (-1980,-360) 约 620cm，夜袭
# 巡逻怪先被假人勾在外围撕扯。yaw=180 正面本地 +X 朝
# -X 营地外侧（人形轮廓朝来怪方向）。ScarecrowId 是存
# 档 v44 对号标记（WorldData.Scarecrows 按此恢复引怪开
# 关；耐久走建造记录镜像）：唯一、改名等于换一座，不
# 要随手改。label/tag 口径：
# label=LD_Scarecrow_<ScarecrowId>、tag 含 LD_Scarecrow
# 与 label 本身；校验口径见 ld_validate_camp01.py 的
# EXPECTED["scarecrow_ids"]，改一处改两处；
# ld_generate_camp01.py FORCE_REBUILD 保留名单含本类/
# label 前缀，重建营地不删稻草人。开局启用满耐久（类
# 默认 bStartEnabled，读档以存档开关为准）。真类探不到
# 走占位标记机制（标记不能引怪，编译后重跑自动替
# 换）。玩家自建座走建造构件表 Scarecrow 行，与本表预
# 置同类，不在此摆放。摆放未在编辑器实跑、站位待 PIE
# 核对。
# (ScarecrowId, 坐标, yaw)
SCARECROW_CLASS_PATH = "/Script/LastDawn.LDScarecrow"
SCARECROW_PLACEMENTS = [
    ("Scarecrow_Camp_01", (-1850.0, 250.0, 0.0), 180.0),  # 营地西侧外围，正面朝营地外
]
SCARECROW_INTERACT_RANGE = 350.0
# 营地石磨磨坊 ALDMill×1（谷物深加工线 World/LDMill.h、
# Docs/Mill.md；存档 v45 Mills）。选点：营地南侧食品加工
# 带羊栏东侧空地 (480,-1480)，距羊栏东缘约 270cm、距净
# 水器 (820,-1480) 约 340cm、距木箱 (420,-1280) 约 209cm，
# 磨体半宽约 85cm 不重叠，与奶酪压制架 (150,-1250) 同带。
# yaw=90 正面本地 +X 朝 +Y 营地中心。MillId 是存档 v45 对
# 号标记（WorldData.Mills 按此恢复料斗/本批/面粉仓）：唯
# 一、改名等于换一座，不要随手改。label/tag 口径：
# label=LD_Mill_<MillId>、tag 含 LD_Mill 与 label 本身；
# 校验口径见 ld_validate_camp01.py 的 EXPECTED["mill_ids"]，
# 改一处改两处；ld_generate_camp01.py FORCE_REBUILD 保留
# 名单含本类/label 前缀，重建营地不删磨坊。开局空磨（类
# 无初始小麦/面粉预置属性，玩家投小麦磨第一批，读档以存
# 档为准）。真类探不到走占位标记机制（标记不能磨粉，编
# 译后重跑自动替换）。玩家自建座走建造构件表 Mill 行，与
# 本表预置同类，不在此摆放。摆放未在编辑器实跑、站位待
# PIE 核对。
# (MillId, 坐标, yaw)
MILL_CLASS_PATH = "/Script/LastDawn.LDMill"
MILL_PLACEMENTS = [
    ("Mill_Camp_01", (480.0, -1480.0, 0.0), 90.0),  # 羊栏东侧，正面朝营地中心
]
MILL_INTERACT_RANGE = 350.0
# 营地榨油坊 ALDOilPress×1（种子冷榨食用油线
# World/LDOilPress.h、Docs/OilPress.md；存档 v45
# OilPresses）。选点：玻璃工坊 (-850,-250) 正北 500cm
# (-850,-250)->(-850,250)，距熏肉架 (-450,480) 约 460cm、
# 距土窑 (-450,-480) 约 830cm、距太阳能板 (-950,-700) 约
# 950cm，与西侧加工区成组、不与既有设施重叠。yaw=-16 正
# 面本地 +X 朝营地中心。OilPressId 是存档 v45 对号标记
# （WorldData.OilPresses 按此恢复批状态/成品油）：唯一、
# 改名等于换一座，不要随手改。label/tag 口径：
# label=LD_OilPress_<OilPressId>、tag 含 LD_OilPress 与
# label 本身；校验口径见 ld_validate_camp01.py 的
# EXPECTED["oil_press_ids"]，改一处改两处；
# ld_generate_camp01.py FORCE_REBUILD 保留名单含本类/
# label 前缀，重建营地不删榨油坊。开局空槽（玩家投作物
# 种子榨第一批，读档以存档为准）。真类探不到走占位标记
# 机制（标记不能榨油，编译后重跑自动替换）。玩家自建座
# 走建造构件表 OilPress 行，与本表预置同类，不在此摆
# 放。摆放未在编辑器实跑、站位待 PIE 核对。
# (OilPressId, 坐标, yaw)
OIL_PRESS_CLASS_PATH = "/Script/LastDawn.LDOilPress"
OIL_PRESS_PLACEMENTS = [
    ("OilPress_Camp_01", (-850.0, 250.0, 0.0), -16.0),  # 玻璃工坊北侧加工区，正面朝营地中心
]
OIL_PRESS_INTERACT_RANGE = 350.0
# 营地陶器坊 ALDPottery×1（黏土烧陶罐线
# World/LDPottery.h、Docs/Pottery.md；存档字段
# Potteries 待集成线统一升版、恢复守卫 >=46）。选点：
# 榨油坊 (-850,250) 正北 500cm (-850,750)，距熏肉架
# (-450,480) 约 483cm、距摩托车 (-1350,650) 约 510cm、
# 距自动弩塔 (-1450,350) 约 721cm，西侧加工区向北成组、
# 不与既有设施重叠（坊体半宽约 90cm）。yaw=-41 正面本地
# +X 朝营地中心。PotteryId 是存档对号标记（WorldData.
# Potteries 按此恢复批状态/成品陶罐）：唯一、改名等于换
# 一座，不要随手改。label/tag 口径：
# label=LD_Pottery_<PotteryId>、tag 含 LD_Pottery 与
# label 本身；校验口径见 ld_validate_camp01.py 的
# EXPECTED["pottery_ids"]，改一处改两处；
# ld_generate_camp01.py FORCE_REBUILD 保留名单含本类/
# label 前缀，重建营地不删陶器坊。开局空窑（玩家投黏土
# 木炭烧第一批，读档以存档为准）。真类探不到走占位标记
# 机制（标记不能烧陶罐，编译后重跑自动替换）。玩家自建
# 座走建造构件表 Pottery 行，与本表预置同类，不在此摆
# 放。摆放未在编辑器实跑、站位待 PIE 核对。
# (PotteryId, 坐标, yaw)
POTTERY_CLASS_PATH = "/Script/LastDawn.LDPottery"
POTTERY_PLACEMENTS = [
    ("Pottery_Camp_01", (-850.0, 750.0, 0.0), -41.0),  # 榨油坊北侧加工区，窑口朝营地中心
]
POTTERY_INTERACT_RANGE = 350.0
# 营地陶罐容器 ALDClayPotx1（腌制/储水，Docs/Pottery.md
# 陶罐容器节；存档 v47 ClayPots 按 ClayPotId 对号）。选点
# 陶器坊 (-850,750) 东侧 260cm (-590,750) 加工区成组、空罐
# 开局；label=LD_ClayPot_<Id>、校验 EXPECTED["clay_pot_ids"]
# 改一处改两处；重建保留名单含本类/label 前缀。自建罐走
# 建造表 ClayPot 行。摆放未在编辑器实跑、站位待 PIE 核对。
CLAY_POT_CLASS_PATH = "/Script/LastDawn.LDClayPot"
CLAY_POT_PLACEMENTS = [
    ("ClayPot_Camp_01", (-590.0, 750.0, 0.0), -41.0),  # 陶器坊东侧，空罐开局
]
CLAY_POT_INTERACT_RANGE = 350.0
# 营地蚕架 ALDSilkwormRackx1（养蚕缫丝，Docs/SilkwormRack.md
# §3.5；存档 v48 SilkwormRacks 按 RackId 对号）。选点织布机
# (900,-420) 北侧纺织角 (900,-80) yaw180 正面朝营地中心、
# 空架开局；label=LD_SilkwormRack_<Id>、校验
# EXPECTED["silkworm_rack_ids"] 改一处改两处；重建保留名单
# 含本类/label 前缀。自建架走建造表 SilkwormRack 行。摆放
# 未在编辑器实跑、站位待 PIE 核对。
SILKWORM_RACK_CLASS_PATH = "/Script/LastDawn.LDSilkwormRack"
SILKWORM_RACK_PLACEMENTS = [
    ("SilkwormRack_Camp_01", (900.0, -80.0, 0.0), 180.0),  # 织布机北侧，空架开局
]
SILKWORM_RACK_INTERACT_RANGE = 350.0
# 营地染坊 ALDDyeVatx1（草木染迷彩，Docs/DyeVat.md；存档
# v49 DyeVats 按 DyeVatId 对号）。选点蚕架 (900,-80) 北侧
# 纺织区 (900,260) yaw180 缸口朝营地中心，距蚕架 340cm、
# 地窖 (600,0) 约 403cm、游商 (380,380) 约 522cm，不与
# 织布机 (900,-420)/蚕架重叠，空缸开局；label=
# LD_DyeVat_<Id>、校验 EXPECTED["dye_vat_ids"] 改一处改
# 两处；重建保留名单含本类/label 前缀。自建座走建造表
# DyeVat 行。摆放未在编辑器实跑、站位待 PIE 核对。
DYE_VAT_CLASS_PATH = "/Script/LastDawn.LDDyeVat"
DYE_VAT_PLACEMENTS = [
    ("DyeVat_Camp_01", (900.0, 260.0, 0.0), 180.0),  # 蚕架北侧纺织区，空缸开局
]
DYE_VAT_INTERACT_RANGE = 350.0
# 营地蒸馏器 ALDStillx1（发酵酿精馏烈酒，Docs/Still.md；
# 存档 v51 Stills 按 StillId 对号）。选点发酵桶 (0,1450)
# 东侧酿酒角 (380,1450) yaw-90 出酒口朝营地中心，距发酵
# 桶 380cm、房车 (560,940) 约 540cm，不与发酵桶/帐篷02
# (-240,1120) 重叠，空器开局；label=LD_Still_<Id>、校验
# EXPECTED["still_ids"] 改一处改两处；重建保留名单含本类/
# label 前缀。自建座走建造表 Still 行。摆放未在编辑器
# 实跑、站位待 PIE 核对。
STILL_CLASS_PATH = "/Script/LastDawn.LDStill"
STILL_PLACEMENTS = [
    ("Still_Camp_01", (380.0, 1450.0, 0.0), -90.0),  # 发酵桶东侧酿酒角，空器开局
]
STILL_INTERACT_RANGE = 350.0
# 工厂辐射区 ALDRadiationZone×1（辐射污染示例区，
# World/LDRadiationZone.h；玩家在区内按强度累积辐射值，HUD
# 辐射条+进区 Toast、GameMode 绑掉血、存档 v16 辐射值落盘）。
# 选点：熔炉工业区 ZONE_FACTORY 据点中心 (4500, 7800)，球形
# 半径 2000cm 罩住据点盒（半长 1500）绝大部分与进区前沿——
# 进工厂搜刮即进污染区，强度 2（中度：累积 0.9/秒量级，
# 搜刮要速战速决/备防护，数值口径见头文件）。Z=0 球心贴地
# （半径 2000 垂直覆盖无虞）。label=LD_RadiationZone_Factory_01、
# tag 含 LD_RadiationZone 与 label 本身；校验口径见
# ld_validate_camp01.py 的 EXPECTED["radiation_zone_*"]，改一处
# 改两处；ld_generate_camp01.py FORCE_REBUILD 保留名单含本类/
# label 前缀，重建营地不删辐射区。每次重跑按本表重写
# intensity_level/zone_radius/b_use_box_shape 校正漂移，不挪
# 已存在区的位置、不动累积/衰减/掉血调参。真类探不到走占位
# 标记机制（标记不能累积辐射，编译后重跑自动替换）。手工
# 额外辐射区合法（校验只报数量+强度范围），正式分区时各区
# 按剧情再摆。
# (label 后缀, 坐标, IntensityLevel, ZoneRadius)
RADIATION_ZONE_CLASS_PATH = "/Script/LastDawn.LDRadiationZone"
RADIATION_ZONE_PLACEMENTS = [
    ("Factory_01", (4500.0, 7800.0, 0.0), 2, 2000.0),  # 熔炉工业区
]

# 搜刮点 ALDScavengePoint×8（可搜刮容器：废车/垃圾堆/补给箱/
# 医疗柜，World/LDScavengePoint.h；交互搜刮入包、满包留剩余、
# 搜空冷却 1200 秒/黎明再生，存档 v20 按 PointId 对号）。
# 选点：各据点盒（半长 1500）内偏入口一侧，进区先搜刮后清剿
# 或清剿后搜刮都顺路；营地南公路一箱作开局教学锚点（出南门
# 沿公路走约 11m 即见，不进营地围墙内防开局白嫖循环）。工厂
# 补给箱在辐射区（中心 4500,7800 半径 2000）内，速搜速退是
# 有意取舍；医院医疗柜对位静默医院主题；废车两台给汽油桶
# GasCan 野外来源（45% 出 1 桶，掉落表在 C++ 默认表）。
# PointId 唯一、改名等于换一个新点（旧档该 Id 剩余物资/冷却
# 不再恢复），不要随手改；label=LD_ScavengePoint_<PointId>、
# tag 含 LD_ScavengePoint 与 label 本身（唯一 tag 查存量，
# 与收集器同口径）；校验口径见 ld_validate_camp01.py 的
# EXPECTED["scavenge_point_ids"]，改一处改两处；
# ld_generate_camp01.py FORCE_REBUILD 保留名单含本类/label
# 前缀，重建营地不删搜刮点。每次重跑按本表重写 point_id/
# scavenge_type/interact_range 校正漂移，不挪已存在点的位置、
# 不动掉落表/冷却调参；想手调请改本表或蓝图。真类探不到走
# 占位标记机制（标记不能搜刮/存档，编译后重跑自动替换）。
# (PointId, 类型名, 坐标, yaw)；类型名与 ELDScavengeType
# 枚举值同名，写属性时按 unreal.LDScavengeType 解析、失败
# 回退整数序（见 _place_scavenge_points）。
SCAVENGE_POINT_CLASS_PATH = "/Script/LastDawn.LDScavengePoint"
SCAVENGE_POINT_PLACEMENTS = [
    ("Scavenge_Road_01", "SupplyCrate", (-2800.0, -800.0, 0.0), 20.0),
    ("Scavenge_Ruin_01", "WreckCar", (5900.0, -4100.0, 0.0), 30.0),
    ("Scavenge_Ruin_02", "JunkPile", (7100.0, -4900.0, 0.0), 0.0),
    ("Scavenge_River_01", "JunkPile", (-4700.0, -5800.0, 0.0), 0.0),
    ("Scavenge_Forest_01", "JunkPile", (-5500.0, 4800.0, 0.0), 0.0),
    ("Scavenge_Factory_01", "SupplyCrate", (4000.0, 7300.0, 0.0), -35.0),
    ("Scavenge_Hospital_01", "MedicalCache", (7700.0, -500.0, 0.0), 180.0),
    ("Scavenge_Station_01", "WreckCar", (-7600.0, 500.0, 0.0), -20.0),
]
SCAVENGE_POINT_INTERACT_RANGE = 350.0
# ELDScavengeType 枚举序（与 LDScavengePoint.h 一致，Python
# 枚举解析失败时的整数回退）
SCAVENGE_TYPE_ORDER = ["WreckCar", "JunkPile", "SupplyCrate",
                       "MedicalCache"]
# 搜刮刷新点 ALDLootRefreshPoint×6（建筑内搜刮：废墟柜子/
# 超市货架/医院药柜/军用补给箱，World/LDLootRefreshPoint.h；
# 搜空按游戏日冷却刷新，普通1天/优质2天/军用3天，存档 v29
# 按 LootPointId 对号）。三档四型各至少一处：废墟普通柜子、
# 车站超市货架、医院优质药柜、工厂军用补给箱（辐射区内
# 速搜速退）、森林普通柜子、河湾普通超市货架。坐标错开既有
# 搜刮点约 6m 不叠放。LootPointId 唯一、改名等于换新点；
# label=LD_LootRefreshPoint_<LootPointId>、tag 含
# LD_LootRefreshPoint 与 label；校验口径见
# ld_validate_camp01.py EXPECTED["loot_refresh_point_ids"]，
# 改一处改两处；ld_generate_camp01.py 保留名单含本类/label
# 前缀。真类探不到走占位标记（不能搜刮/存档，编译后重跑
# 自动替换）。(LootPointId, 档位名, 类型名, 坐标, yaw)
LOOT_REFRESH_POINT_CLASS_PATH = "/Script/LastDawn.LDLootRefreshPoint"
LOOT_REFRESH_POINT_PLACEMENTS = [
    ("LootRefresh_Ruin_01", "Common", "RuinedCabinet", (6500.0, -4600.0, 0.0), 15.0),
    ("LootRefresh_Station_01", "Quality", "SupermarketShelf", (-7000.0, 1100.0, 0.0), -10.0),
    ("LootRefresh_Hospital_01", "Quality", "HospitalCabinet", (8300.0, 100.0, 0.0), 180.0),
    ("LootRefresh_Factory_01", "Military", "MilitaryCrate", (4600.0, 6700.0, 0.0), -35.0),
    ("LootRefresh_Forest_01", "Common", "RuinedCabinet", (-4900.0, 5400.0, 0.0), 0.0),
    ("LootRefresh_River_01", "Common", "SupermarketShelf", (-4100.0, -5200.0, 0.0), 0.0),
]
LOOT_REFRESH_POINT_INTERACT_RANGE = 350.0
# 枚举序（与 LDLootRefreshPoint.h 一致，Python 枚举解析
# 失败时的整数回退）
LOOT_REFRESH_TIER_ORDER = ["Common", "Quality", "Military"]
LOOT_REFRESH_KIND_ORDER = ["RuinedCabinet", "SupermarketShelf",
                           "HospitalCabinet", "MilitaryCrate"]
# 空投事件 ALDAirdropEvent×1（白天随机空投补给箱，调度器与
# 箱体同一 Actor，World/LDAirdropEvent.h、Docs/AirdropEvent.md）。
# 全图恰好 1 个：同屏最多一轮靠单 Actor 复用+同世界单例守卫，
# 误摆第二个运行时自动停用并警告，校验脚本对缺失/重复/只剩
# 占位标记 FAIL。摆放位置只是编辑器锚点（待机隐藏，触发时
# 瞬移到玩家 60~120m 环带落点）：摆营地原点上方 600cm——在
# 刷怪导演锚点（0,0,300）正上方、篝火本体之上，Outliner 里
# 好找且不与地面交互物叠选；运行时隐藏不占空间。label/tag
# 均为 LD_AirdropEvent（唯一 tag 查存量，与伙伴犬同口径）；
# ld_generate_camp01.py FORCE_REBUILD 保留名单含本类/label，
# 重建营地不删空投。CampCenter/CampSafeRadius 每次重跑显式
# 写原点/2500cm 与刷怪导演同一组值（落点避营地安全区口径
# 一致，防实例被改偏后空投落进安全区），InteractRange 写
# 350 与主角/搜刮点对齐；排期/环带/掉落表等调参保持 C++
# 默认不在此重写，想手调请改蓝图/CDO（重跑只校正上述三项）。
# 不进存档（瞬时事件，读档后按首投延迟重新排期），不升存档
# 版本。真类探不到走占位标记机制（标记不会排期投放，编译后
# 重跑自动替换）。
AIRDROP_EVENT_CLASS_PATH = "/Script/LastDawn.LDAirdropEvent"
AIRDROP_EVENT_LABEL = "LD_AirdropEvent"
AIRDROP_EVENT_LOCATION = (0.0, 0.0, 600.0)
AIRDROP_EVENT_CAMP_CENTER = (0.0, 0.0, 0.0)
AIRDROP_EVENT_CAMP_SAFE_RADIUS = 2500.0
AIRDROP_EVENT_INTERACT_RANGE = 350.0
# 无线电求救事件 ALDDistressSignal×1（白天随机时段七区之一
# 幸存者被围困求救，调度器与幸存者同一 Actor，
# World/LDDistressSignal.h、Docs/DistressSignal.md）。全图
# 恰好 1 个：同一时间至多一个事件靠单 Actor 复用+同世界
# 单例守卫，误摆第二个运行时自动停用并警告，校验脚本对
# 缺失/重复/只剩占位标记 FAIL。摆放位置只是编辑器锚点
# （待机隐藏，触发时瞬移到目标区信号点）：摆营地原点上方
# 600cm、Y 偏移 300cm 与空投锚点错开防叠选，运行时隐藏
# 不占空间。label/tag 均为 LD_DistressSignal（唯一 tag 查
# 存量，与空投同口径）；ld_generate_camp01.py FORCE_REBUILD
# 保留名单含本类/label，重建营地不删求救事件。CampCenter
# 每次重跑显式写原点与刷怪导演同一组值（救援居民生成点
# 基准），InteractRange 写 350 与主角/搜刮点对齐；排期
# 窗口/限时/奖励表等调参保持 C++ 默认不在此重写，想手调
# 请改蓝图/CDO（重跑只校正上述两项）。不进存档（瞬时
# 事件，当日防刷锚点走剧情计数器 distress_last_day），
# 不升存档版本。真类探不到走占位标记机制（标记不会排期
# 触发，编译后重跑自动替换）。
DISTRESS_SIGNAL_CLASS_PATH = "/Script/LastDawn.LDDistressSignal"
DISTRESS_SIGNAL_LABEL = "LD_DistressSignal"
DISTRESS_SIGNAL_LOCATION = (0.0, 300.0, 600.0)
DISTRESS_SIGNAL_CAMP_CENTER = (0.0, 0.0, 0.0)
DISTRESS_SIGNAL_INTERACT_RANGE = 350.0
# 营地地窖 ALDRootCellar×1（保鲜储藏 24 格，World/LDRootCellar.h、
# Docs/RootCellar.md §6 第 7 项关卡预置）。选点：篝火北侧空地
# （600,0），距篝火 600cm 在取暖半径 700 内、烹饪交互半径 400
# 外——烤好的食物转身入窖保鲜；占地 216×216（HitBox 半长 108），
# 最近既有设施：床铺（420,420）/工作台（420,-420）各约 457cm、
# 帐篷03（1020,260）约 494cm、游商（380,380）约 439cm、木屋
# （720,-820）约 829cm，均不压；避出生通道（-1250,0)->篝火与
# 五 NPC 站位（最近林晚 850,620 距约 668cm）。yaw=90 使窖盖
# 把手侧（本地 +Y）朝 -X 面向篝火，玩家站篝火与窖之间开盖。
# CellarId 是存档 v35 对号标记（WorldData.RootCellars 按此恢复
# 窖内物品/新鲜度/耐久），唯一勿改名；label/tag 口径：
# label=LD_RootCellar_<CellarId>、tag 含 LD_RootCellar 与 label
# 本身（唯一 tag 查存量，与储物箱同口径）；校验口径见
# ld_validate_camp01.py 的 EXPECTED["root_cellar_ids"]，改一处
# 改两处；ld_generate_camp01.py FORCE_REBUILD 保留名单含本类/
# label 前缀，重建营地不删地窖。开局预置：InitialContents 本表
# 不写（空窖开局，FLDItemAmount 数组 Python 写法未经编辑器
# 验证、不编造；读档后以存档为准）。真类探不到走占位标记机制
# （标记不能存取/保鲜/存档，编译后重跑自动替换）。玩家自建窖
# 走建造构件表 RootCellar 行，与本表预置同类，不在此摆放。
# (CellarId, 坐标, yaw)
ROOT_CELLAR_CLASS_PATH = "/Script/LastDawn.LDRootCellar"
ROOT_CELLAR_PLACEMENTS = [
    ("RootCellar_Camp_01", (600.0, 0.0, 0.0), 90.0),  # 篝火北侧
]
ROOT_CELLAR_INTERACT_RANGE = 350.0
# 营地发酵桶 ALDFermentBarrel×1（投料发酵酿造，World/
# LDFermentBarrel.h、Docs/Fermentation.md）。选点：营地东墙内侧
# 边缘（0,1450）——发酵气味离床铺/篝火圈远，围墙半边 1700、
# 桶占地 100×100（HitBox 半长 50），桶东缘距墙 200cm 留检修
# 缝；最近既有设施帐篷02（-240,1120）约 408cm、房车（560,940）
# 约 757cm、木箱（-1120,1080）约 1179cm，不压；墙外正对尖刺
# 陷阱03（0,1980）隔墙相望不重叠；避出生通道、五 NPC 站位
# （最近小满 1000,1080 距约 1066cm）与滑索瞭望塔线（x=1320
# 向东，桶不在索线下方）。yaw=-90 使出酒龙头（本地 +X）朝 -Y
# 面向营地中心，玩家站桶西侧投料/取酿。BarrelId 是存档 v33
# 对号标记（WorldData.FermentBarrels 按此恢复批次/成酿/进度），
# 唯一勿改名；label/tag 口径：label=LD_FermentBarrel_<BarrelId>、
# tag 含 LD_FermentBarrel 与 label 本身；校验口径见
# ld_validate_camp01.py 的 EXPECTED["ferment_barrel_ids"]，改一
# 处改两处；ld_generate_camp01.py FORCE_REBUILD 保留名单含本类/
# label 前缀，重建营地不删发酵桶。开局预置：空桶（C++ 默认，
# 本表不写批次/成酿，读档后以存档为准）。真类探不到走占位标记
# 机制（标记不能投料/发酵/存档，编译后重跑自动替换）。玩家
# 自建桶走建造构件表 FermentBarrel 行，与本表预置同类。
# (BarrelId, 坐标, yaw)
FERMENT_BARREL_CLASS_PATH = "/Script/LastDawn.LDFermentBarrel"
FERMENT_BARREL_PLACEMENTS = [
    ("FermentBarrel_Camp_01", (0.0, 1450.0, 0.0), -90.0),  # 东墙内侧
]
FERMENT_BARREL_INTERACT_RANGE = 350.0
# 本脚本占位标记的识别 tag：只有带此 tag 的标记才会在真类可用后被
# 自动替换，手工摆的同名 Actor 不会被删。
PLACEHOLDER_TAG = "LD_PlaceholderMarker"
# ----------------------------------------------------------------------------
# 末世画面后期+尘霾（place_atmosphere_actors，默认均衡档可见）：
# 此前 L_Main 只有裸 ExponentialHeightFog（引擎默认蓝灰雾、无任何
# 配置）、无 PostProcessVolume，全局压饱和/灰黄只写在
# Docs/ArtDirection.md 与 AssetManifest §1（后期饱和 0.65~0.75）里，
# 默认档打开看不出来。本批落脚本：Unbound 后处理体积全局调色 +
# 指数高度雾灰黄尘霾，与母材质 create_wasteland_material.py 的压
# 饱和叠加时注意不要两边都拉满（母材质 Saturation 默认 0.6 是材质
# 局部、后期 0.70 是全局，编辑器里看实际画面再定是否回调一侧）。
# label 与 ld_generate_camp01.py 已摆的 LD_PostProcess_Apocalypse /
# LD_DustFog 同名，两关卡口径一致、校验脚本按此认领。
#
# 幂等/不覆盖手改策略（靠 managed tag 区分我方摆放）：
# - 带 LD_Atmosphere_PostProcess / LD_Atmosphere_DustFog tag 的是
#   本脚本摆的：每次重跑按下方数值表重写校正漂移（同据点波次配置
#   口径，脚本表为准）。想手调数值请先删掉该 tag（或改本表），
#   否则重跑会写回表值——这是有意为之，防默认档调色被改偏无人察觉。
# - 已有同类 Actor 但无 managed tag（ld_generate_camp01.py 摆的
#   营地后期/雾、或手工摆的）：复用不重复摆、数值原样保留、不补
#   managed tag（补了下次重跑就会覆盖），只日志说明并在明显不成立
#   时警告（如后处理非 Unbound 全局调色罩不住全图）。营地现值
#   （饱和 0.70/暗角 0.38/颗粒 0.16/雾密度 0.0042）与下表接近但不
#   完全一致，保留不强行统一；校验脚本对数值漂移只 WARN。
# - 唯一例外：label 恰为 HeightFog 的雾是旧版新建 L_Main 时本脚本
#   直摆的裸雾（无配置），认领为我方摆放：改名 LD_DustFog、打
#   managed tag 并按表配置。若曾在该裸雾上手调过数值，认领会覆盖
#   ——手调过的请先改 label 再跑本脚本。
# - 同类多于 1 个：只警告不自动删（后处理多体积靠 Priority 叠加、
#   多雾叠加变浓，都请手工只留一个）。
# 数值口径（手机架构：默认均衡档约 1920x864~2218x1024 动态/近景
# 2K/阴影 2048/60 帧不烫；后期只做廉价全屏调色+轻暗角+低 Bloom，
# 胶片颗粒关保性能——颗粒是逐像素噪声、手机上收益低，极致档想开
# 在细节面板手动开 FilmGrainIntensity；体积雾均衡档开、流畅档靠
# Device Profile r.VolumetricFog=0 关，见 Docs/MobileArchitecture.md
# 与 LevelGuide 雾效口径，热降级静默关体积雾不弹窗）。
# 校验口径见 ld_validate_camp01.py 的 EXPECTED["atmosphere"]，
# 改数值区间须两处同步。
# ----------------------------------------------------------------------------
POST_PROCESS_LABEL = "LD_PostProcess_Apocalypse"
POST_PROCESS_TAG = "LD_Atmosphere_PostProcess"
DUST_FOG_LABEL = "LD_DustFog"
DUST_FOG_TAG = "LD_Atmosphere_DustFog"
LEGACY_FOG_LABEL = "HeightFog"  # 旧版新建 L_Main 直摆的裸雾 label
ATMOSPHERE_FOLDER = "LD/Lighting"
# 后处理数值表：(FPostProcessSettings 属性名, 值)；Vector4/LinearColor
# 在 _apply_post_process_settings 里按元组长度构造（本表只存纯数值，
# 干跑自查可直接读）。override_* 与值成对写，任一属性名在 UE5.5
# Python 不存在只计数警告、不假成功（见 _set_counted）。
# 饱和 0.70 落 AssetManifest §1 的 0.65~0.75；对比 1.05 温和；
# 阴影冷灰（饱和 0.58/0.60/0.64 + 增益偏青灰）对高光微暖灰黄，
# 篝火暖光对冷灰外界；色温 6000K + 场景罩色偏灰黄（色温方向待
# 编辑器目视确认，罩色/增益才是灰黄主力）；暗角 0.25 轻；
# Bloom 强度 0.30/阈值 1.0 只让篝火/高光微微泛光不糊屏；
# 胶片颗粒显式关（0.0）；曝光偏置 -0.2、亮度钳制 0.35~1.6 防
# 惨白天光爆白、夜晚不自动提亮成白天（与营地现值同口径）。
POST_PROCESS_SETTINGS = [
    ("override_color_saturation", True),
    ("color_saturation", (0.70, 0.70, 0.70, 1.0)),
    ("override_color_contrast", True),
    ("color_contrast", (1.05, 1.05, 1.05, 1.0)),
    ("override_color_saturation_shadows", True),
    ("color_saturation_shadows", (0.58, 0.60, 0.64, 1.0)),
    ("override_color_gain_shadows", True),
    ("color_gain_shadows", (0.94, 0.98, 1.04, 1.0)),
    ("override_color_gain_highlights", True),
    ("color_gain_highlights", (1.05, 1.00, 0.90, 1.0)),
    ("override_color_gain", True),
    ("color_gain", (1.02, 1.00, 0.94, 1.0)),
    ("override_white_temp", True),
    ("white_temp", 6000.0),
    ("override_scene_color_tint", True),
    ("scene_color_tint", (1.00, 0.97, 0.88, 1.0)),  # LinearColor 灰黄罩
    ("override_vignette_intensity", True),
    ("vignette_intensity", 0.25),
    ("override_bloom_intensity", True),
    ("bloom_intensity", 0.30),
    ("override_bloom_threshold", True),
    ("bloom_threshold", 1.0),
    ("override_film_grain_intensity", True),
    ("film_grain_intensity", 0.0),  # 关：保手机性能（见表头）
    ("override_film_grain_intensity_shadows", True),
    ("film_grain_intensity_shadows", 0.0),
    ("override_auto_exposure_bias", True),
    ("auto_exposure_bias", -0.2),
    ("override_auto_exposure_min_brightness", True),
    ("auto_exposure_min_brightness", 0.35),
    ("override_auto_exposure_max_brightness", True),
    ("auto_exposure_max_brightness", 1.6),
]
# 尘霾雾数值表：(ExponentialHeightFogComponent 属性名, 值)。
# 密度 0.0040 低密度（100m 处透射约 exp(-0.4)=0.67，远景地标雾中
# 只剩轮廓、近景可读；与营地 0.0042 同量级）；高度衰减 0.18 让
# 雾贴地成层；内散射色灰黄 (0.48,0.44,0.35) 不是引擎默认蓝灰；
# 最大不透明度 0.92 保远景剪影不被雾全吞；起始距离 12m 近景不糊；
# 方向内散射让朝阳方向尘霾微亮；体积雾开（均衡档口径，流畅档
# cvar 关）但消光 1.0 克制。颜色元组在 apply 时按属性名构造
# LinearColor（volumetric_fog_albedo 是 FColor，单独标出）。
DUST_FOG_SETTINGS = [
    ("fog_density", 0.0040),
    ("fog_height_falloff", 0.18),
    ("fog_inscattering_color", (0.48, 0.44, 0.35, 1.0)),
    ("fog_max_opacity", 0.92),
    ("start_distance", 1200.0),
    ("directional_inscattering_exponent", 4.0),
    ("directional_inscattering_start_distance", 4000.0),
    ("directional_inscattering_color", (0.56, 0.50, 0.39, 1.0)),
    ("enable_volumetric_fog", True),
    ("volumetric_fog_scattering_distribution", 0.30),
    ("volumetric_fog_extinction_scale", 1.0),
    ("volumetric_fog_albedo", (196, 188, 168, 255)),  # FColor 灰黄
]


def log(msg):
    unreal.log(LOG + msg)


def load_class(path):
    cls = unreal.load_class(None, path)
    if cls is None:
        unreal.log_warning(LOG + "类加载失败（模块是否已编译？）: " + path)
    return cls


def spawn(cls, location, rotation=None, label=None):
    """优先 EditorActorSubsystem，回退 EditorLevelLibrary。"""
    rotation = rotation or unreal.Rotator(0.0, 0.0, 0.0)
    actor = None
    subsystem = unreal.get_editor_subsystem(unreal.EditorActorSubsystem)
    if subsystem is not None:
        actor = subsystem.spawn_actor_from_class(cls, location, rotation)
    if actor is None and hasattr(unreal, "EditorLevelLibrary"):
        actor = unreal.EditorLevelLibrary.spawn_actor_from_class(cls, location, rotation)
    if actor is not None and label:
        actor.set_actor_label(label)
    return actor


# ----------------------------------------------------------------------------
# 幂等摆放小工具：按 label / tag 查存量，重复跑不重复摆放。
# ----------------------------------------------------------------------------
def _actor_label(actor):
    try:
        return actor.get_actor_label()
    except Exception:  # noqa: BLE001 - 拿不到 label 就当无名
        return ""


def _actor_tags(actor):
    try:
        return [str(t) for t in actor.get_editor_property("tags")]
    except Exception:  # noqa: BLE001
        return []


def _actor_class_name(actor):
    try:
        return actor.get_class().get_name()
    except Exception:  # noqa: BLE001
        return ""


def _all_level_actors():
    subsystem = unreal.get_editor_subsystem(unreal.EditorActorSubsystem)
    if subsystem is not None:
        try:
            return list(subsystem.get_all_level_actors())
        except Exception as exc:  # noqa: BLE001
            unreal.log_warning(LOG + "枚举关卡 Actor 失败，幂等查存量不可用: %s" % exc)
    return []


def find_existing(label, unique_tags):
    """按 label 或任一唯一 tag 找已摆放的 Actor（手工改过 label 也能认 tag）。"""
    for actor in _all_level_actors():
        if label and _actor_label(actor) == label:
            return actor
        tags = _actor_tags(actor)
        if any(t in tags for t in unique_tags):
            return actor
    return None


def apply_tags_and_folder(actor, tags, folder):
    """补齐缺失 tag（不删已有）+ 设文件夹；失败只警告不中断。"""
    if actor is None:
        return
    try:
        merged = _actor_tags(actor)
        for tag in tags:
            if tag not in merged:
                merged.append(tag)
        actor.set_editor_property("tags", [unreal.Name(t) for t in merged])
    except Exception as exc:  # noqa: BLE001
        unreal.log_warning(LOG + "打 tag 失败 %s: %s" % (_actor_label(actor), exc))
    if folder:
        try:
            actor.set_folder_path(unreal.Name(folder))
        except Exception:  # noqa: BLE001 - 文件夹只是整理用
            pass


def _destroy_actor(actor):
    subsystem = unreal.get_editor_subsystem(unreal.EditorActorSubsystem)
    if subsystem is not None:
        try:
            return bool(subsystem.destroy_actor(actor))
        except Exception as exc:  # noqa: BLE001
            unreal.log_warning(LOG + "删除占位标记失败 %s: %s"
                               % (_actor_label(actor), exc))
    return False


def ensure_actor(cls, location, label, tags, folder, yaw=0.0,
                 unique_tags=None, placeholder_cls=None):
    """
    幂等摆放一个 Actor，返回 (actor, 状态)：
      "existing"    已存在（真类或手工摆的），不挪动，只补 tag/文件夹；
      "created"     新摆的真类；
      "placeholder" 真类不可用（cls 为 None），新摆/已有占位标记；
      "replaced"    旧占位标记已替换成真类（先摆真类成功才删标记）；
      "failed"      摆放失败。
    unique_tags：查存量用的唯一 tag（默认用 tags 全集，调用方应传
    只属于本 Actor 的 tag，如 ZoneId/NpcId，避免误认同类其他 Actor）。
    """
    unique_tags = unique_tags if unique_tags is not None else tags
    existing = find_existing(label, unique_tags)
    if existing is not None:
        is_placeholder = PLACEHOLDER_TAG in _actor_tags(existing)
        if not (is_placeholder and cls is not None):
            apply_tags_and_folder(existing, tags, folder)
            log("已存在，跳过摆放: %s（%s）" % (label, _actor_class_name(existing)))
            return existing, ("placeholder" if is_placeholder else "existing")
        # 旧占位标记 + 真类已可用：先摆真类，成功后才删标记，
        # 摆失败则保留标记不丢位置。
        actor = spawn(cls, location, unreal.Rotator(pitch=0.0, yaw=float(yaw), roll=0.0), label=label)
        if actor is None:
            unreal.log_warning(LOG + "真类摆放失败，保留占位标记: " + label)
            return existing, "placeholder"
        apply_tags_and_folder(actor, tags, folder)
        if not _destroy_actor(existing):
            unreal.log_warning(LOG + "占位标记删除失败，关卡里会多一个标记，"
                               "请手动删旧标记: " + label)
        log("占位标记已替换为真类: %s（%s）" % (label, _actor_class_name(actor)))
        return actor, "replaced"

    if cls is not None:
        actor = spawn(cls, location, unreal.Rotator(pitch=0.0, yaw=float(yaw), roll=0.0), label=label)
        if actor is None:
            unreal.log_error(LOG + "摆放失败: " + label)
            return None, "failed"
        apply_tags_and_folder(actor, tags, folder)
        log("已摆放: %s（%s）@ (%.0f, %.0f, %.0f)"
            % (label, _actor_class_name(actor),
               location.x, location.y, location.z))
        return actor, "created"

    # 真类不可用：摆 TargetPoint 占位标记保住位置/label/tag，
    # 类可用后重跑本脚本自动替换（见上方 replaced 分支）。
    marker_cls = placeholder_cls or unreal.TargetPoint
    actor = spawn(marker_cls, location, unreal.Rotator(pitch=0.0, yaw=float(yaw), roll=0.0), label=label)
    if actor is None:
        unreal.log_error(LOG + "占位标记摆放失败: " + label)
        return None, "failed"
    apply_tags_and_folder(actor, list(tags) + [PLACEHOLDER_TAG], folder)
    unreal.log_warning(LOG + "真类不可用，先摆占位标记: %s"
                       "（编译 C++ 后重跑本脚本自动替换）" % label)
    return actor, "placeholder"


def try_load_class(path):
    """探测类是否存在：不存在/未编译返回 None，不打 load_class 的警告。"""
    try:
        return unreal.load_class(None, path)
    except Exception:  # noqa: BLE001 - 探测失败按不存在处理
        return None


def _try_set_property(actor, prop, value, label):
    """容错写编辑器属性：失败只警告（保持 C++ 默认/现值），不中断摆放。"""
    try:
        actor.set_editor_property(prop, value)
        return True
    except Exception as exc:  # noqa: BLE001 - 属性名随类版本差异时兜底
        unreal.log_warning(LOG + "%s 属性 %s 设置失败"
                           "（保持 C++ 默认/现值）: %s" % (label, prop, exc))
        return False


def _try_set_and_verify(actor, prop, value, label):
    """
    容错写属性并回读校正漂移：每次重跑都以脚本摆放表为准重写，
    回读与写入不一致（或读不到）只警告请人工核对，不中断摆放。
    比较走 str 归一（bool/int/unreal.Name 回读类型各异）。
    """
    if not _try_set_property(actor, prop, value, label):
        return False
    try:
        actual = actor.get_editor_property(prop)
    except Exception as exc:  # noqa: BLE001 - 写成功读不到，按警告处理
        unreal.log_warning(LOG + "%s 属性 %s 已写入但回读失败"
                           "（请在细节面板核对）: %s" % (label, prop, exc))
        return False
    if str(actual) != str(value):
        unreal.log_warning(LOG + "%s 属性 %s 回读漂移：期望 %s，实际 %s，"
                           "请在细节面板手动改对" % (label, prop, value, actual))
        return False
    return True


def _find_actors_by_class_name(class_name):
    return [a for a in _all_level_actors()
            if _actor_class_name(a) == class_name]


def _wire_if_empty(actor, prop, target_class_name, label):
    """引用属性为空时才接关卡里同类第一个 Actor，不覆盖手工接线。"""
    try:
        current = actor.get_editor_property(prop)
    except Exception as exc:  # noqa: BLE001 - 读不到不硬写
        unreal.log_warning(LOG + "%s 属性 %s 读取失败（保持现值）: %s"
                           % (label, prop, exc))
        return
    if current is not None:
        return
    targets = _find_actors_by_class_name(target_class_name)
    if targets:
        _try_set_property(actor, prop, targets[0], label)
        log("%s %s 已接 %s" % (label, prop, _actor_label(targets[0])))


def _place_spawn_director():
    """
    幂等摆放/认领刷怪导演×1（理由与位置口径见 SPAWN_DIRECTOR_*
    常量注释）。关卡里已有真类（旧版 main() 直摆的 SpawnDirector、
    或手工摆的）直接认领补 tag/文件夹，不再摆第二个——两个导演
    会各刷一份上限、波次注册互相干扰；多于 1 个只警告请手工删，
    不自动删手工 Actor。没有真类才走 ensure_actor（占位标记在
    真类可用后自动替换）。
    """
    director_cls = try_load_class(SPAWN_DIRECTOR_CLASS_PATH)
    existing = _find_actors_by_class_name("LDSpawnDirector")
    if existing:
        director = existing[0]
        if len(existing) > 1:
            unreal.log_warning(
                LOG + "关卡里有 %d 个 ALDSpawnDirector %s：会重复刷怪/"
                "注册波次，请手工只留一个（本脚本不自动删）"
                % (len(existing), [_actor_label(a) for a in existing]))
        if _actor_label(director) == "SpawnDirector":
            # 旧版新建关卡直摆的无 tag 导演：改名对齐现行口径。
            try:
                director.set_actor_label(SPAWN_DIRECTOR_LABEL)
            except Exception as exc:  # noqa: BLE001 - 改名失败靠 tag 认领
                unreal.log_warning(LOG + "旧 SpawnDirector 改名失败"
                                   "（靠 tag 认领）: %s" % exc)
        apply_tags_and_folder(
            director, ["LD_SpawnDirectorActor", SPAWN_DIRECTOR_TAG],
            "LD/Gameplay")
        log("刷怪导演已存在，认领不重复摆放: %s" % _actor_label(director))
        state = "existing"
    else:
        director, state = ensure_actor(
            director_cls, unreal.Vector(*SPAWN_DIRECTOR_LOCATION),
            SPAWN_DIRECTOR_LABEL,
            ["LD_SpawnDirectorActor", SPAWN_DIRECTOR_TAG], "LD/Gameplay",
            unique_tags=[SPAWN_DIRECTOR_TAG])
    if director is not None \
            and _actor_class_name(director) == "LDSpawnDirector":
        # 营地安全区中心显式写原点（C++ 默认值，防实例被改偏后
        # 安全区与篝火/围墙脱节）；环带/上限等数值保持 C++ 默认，
        # 不在此改（环带几何问题是 C++ 线的事，见波次表风险 1）。
        _try_set_property(director, "camp_center",
                          unreal.Vector(0.0, 0.0, 0.0),
                          SPAWN_DIRECTOR_LABEL)
        # Pool/DayNight 只在为空时接关卡现成的（DayNight 运行时
        # 本会自动找，接上是为编辑器里一眼可见；Pool 没接则直接
        # Spawn，行为合法）。
        _wire_if_empty(director, "pool", "LDObjectPool",
                       SPAWN_DIRECTOR_LABEL)
        _wire_if_empty(director, "day_night", "LDDayNightCycle",
                       SPAWN_DIRECTOR_LABEL)
    elif state == "placeholder":
        unreal.log_warning(LOG + "ALDSpawnDirector 类探不到（C++ 未编译？），"
                           "导演先摆占位标记 " + SPAWN_DIRECTOR_LABEL
                           + "；标记不会刷怪/注册波次，编译后重跑本脚本"
                           "自动替换为真类")
    return director


def _place_preplaced_infected():
    """
    预置区（医院/沉陷街区）盒内预置感染者按缺口补齐，目标总数
    见 PREPLACED_INFECTED_PLACEMENTS。盒内已有真类感染者、以及
    LD_Camp01 类未编译时 ld_generate_camp01.py 留下的
    LD_InfectedSpawn 刷怪点标记，都算已占名额，不重复摆放/计数；
    本脚本自己的槽位（label/唯一 tag）已存在时走 ensure_actor
    补 tag 或把占位标记替换成真类。计数口径与校验脚本一致：
    XY 落在据点中心 ±1500cm 内（Z 不计）。
    """
    infected_cls = try_load_class(INFECTED_CLASS_PATH)
    if infected_cls is None:
        unreal.log_warning(LOG + "ALDInfectedCharacter 类探不到（C++ 未编译"
                           "？），预置感染者缺口先摆占位标记；标记不算"
                           "预置怪，编译后重跑本脚本自动替换为真类")
    centers = {zone_id: location
               for zone_id, _name, location in STRONGHOLD_PLACEMENTS}
    for zone_id, slots in PREPLACED_INFECTED_PLACEMENTS.items():
        center = centers[zone_id]
        labels = ["LD_Preplace_%s_%s" % (zone_id, slot_name)
                  for slot_name, _offset, _yaw in slots]
        actors = _all_level_actors()
        ours = [a for a in actors
                if _actor_label(a) in labels
                or any(lb in _actor_tags(a) for lb in labels)]
        our_ids = set(id(a) for a in ours)
        other_count = 0
        for actor in actors:
            if id(actor) in our_ids:
                continue
            try:
                loc = actor.get_actor_location()
            except Exception:  # noqa: BLE001 - 读不到位置不计数
                continue
            if abs(loc.x - center[0]) > 1500.0 \
                    or abs(loc.y - center[1]) > 1500.0:
                continue
            if _actor_class_name(actor) == "LDInfectedCharacter" \
                    or "LD_InfectedSpawn" in _actor_tags(actor):
                other_count += 1
        need_new = len(slots) - other_count - len(ours)
        log("预置感染者 %s：目标 %d 只，盒内已有非本脚本 %d 只、"
            "本脚本槽位 %d 个，本次补 %d 只"
            % (zone_id, len(slots), other_count, len(ours),
               max(0, need_new)))
        for (slot_name, offset, yaw), label in zip(slots, labels):
            if find_existing(label, [label]) is None and need_new <= 0:
                log("预置感染者槽位 %s 跳过：盒内名额已满（已有预置怪"
                    "占位，不重复摆放）" % label)
                continue
            is_new = find_existing(label, [label]) is None
            location = (center[0] + offset[0], center[1] + offset[1],
                        130.0)
            actor, state = ensure_actor(
                infected_cls, unreal.Vector(*location), label,
                ["LD_InfectedSpawn", "LD_PreplaceInfected", label],
                "LD/Zones/Infected", yaw=yaw, unique_tags=[label])
            if is_new and actor is not None:
                need_new -= 1
            log("预置感染者 %s（%s 骨架点位）@ (%.0f, %.0f, %.0f)（%s）"
                % (label, slot_name, location[0], location[1],
                   location[2],
                   "占位标记，待真类替换" if state == "placeholder"
                   else "摆放失败" if actor is None else "真类就位"))


def _place_crop_plots():
    """
    幂等摆放营地菜园种植地块×6（选点/PlotId/预置口径见
    CROP_PLOT_PLACEMENTS 注释）。已存在的只补 tag/文件夹并按表
    重写 plot_id 与开局预置三项校正漂移，不挪位置、不动生长调参
    （手工挪过的地块位置保留；预置被手改会写回表值，理由见表头）。
    真类探不到先摆占位标记，编译后重跑自动替换；标记阶段不能
    种植、存档也无此地块（校验脚本对此 FAIL）。
    """
    crop_cls = try_load_class(CROP_PLOT_CLASS_PATH)
    if crop_cls is None:
        unreal.log_warning(LOG + "ALDCropPlot 类探不到（C++ 未编译？），"
                           "菜园地块先摆/保留占位标记；标记不能种植，"
                           "编译后重跑本脚本自动替换为真类")
    for plot_id, location, start_planted, initial_progress in \
            CROP_PLOT_PLACEMENTS:
        label = "LD_CropPlot_" + plot_id
        actor, state = ensure_actor(
            crop_cls, unreal.Vector(*location), label,
            ["LD_CropPlot", label], "LD/Camp/Garden",
            unique_tags=[label])
        if actor is not None and state != "placeholder":
            # 真类（或带 plot_id 属性的蓝图子类）才写属性；站位上是
            # 无此属性的手工 Actor 只警告不硬写（同 NPC 口径）。
            try:
                actor.get_editor_property("plot_id")
            except Exception:  # noqa: BLE001 - 无此属性按非真类处理
                unreal.log_warning(
                    LOG + "%s 站位上是 %s、无 plot_id 属性，不是 "
                    "ALDCropPlot 本体：请删掉手工 Actor 后重跑本脚本，"
                    "或手工摆真类并填 plot_id=%s"
                    % (label, _actor_class_name(actor), plot_id))
            else:
                # PlotId 是存档对号标记，填错/重复读档串地块：回读校验。
                _try_set_and_verify(actor, "plot_id",
                                    unreal.Name(plot_id), label)
                _try_set_and_verify(actor, "b_start_planted",
                                    bool(start_planted), label)
                # float 回读字符串带精度尾巴，str 比较会误报漂移，
                # 只容错写不回读校验（同到达触发器 BoxExtent 口径）。
                _try_set_property(actor, "initial_growth_progress01",
                                  float(initial_progress), label)
                _try_set_property(actor, "initial_moisture01",
                                  float(CROP_PLOT_INITIAL_MOISTURE01),
                                  label)
        log("种植地块 %s PlotId=%s @ (%.0f, %.0f, %.0f)（%s）"
            % (label, plot_id, location[0], location[1], location[2],
               "占位标记，待真类替换" if state == "placeholder"
               else "摆放失败" if actor is None
               else "真类就位，预置进度 %.2f" % initial_progress
               if start_planted else "真类就位，空地"))


def _place_livestock_pens():
    """
    幂等摆放营地畜牧围栏×2（选点/PenId/预置口径见
    LIVESTOCK_PEN_PLACEMENTS 注释）。已存在的只补 tag/文件夹
    并按表重写 pen_id 与开局预置校正漂移，不挪位置、不动
    容量/饲料/产出调参。真类探不到先摆占位标记，编译后
    重跑自动替换；标记阶段不能喂食/收获/存档（校验 FAIL）。
    """
    pen_cls = try_load_class(LIVESTOCK_PEN_CLASS_PATH)
    if pen_cls is None:
        unreal.log_warning(LOG + "ALDLivestockPen 类探不到（C++ 未编译？），"
                           "畜牧围栏先摆/保留占位标记；标记不能喂食/收获，"
                           "编译后重跑本脚本自动替换为真类")
    for pen_id, location, species, animal_count, satiety in \
            LIVESTOCK_PEN_PLACEMENTS:
        label = "LD_LivestockPen_" + pen_id
        actor, state = ensure_actor(
            pen_cls, unreal.Vector(*location), label,
            ["LD_LivestockPen", label], "LD/Camp/Livestock",
            unique_tags=[label])
        if actor is not None and state != "placeholder":
            try:
                actor.get_editor_property("pen_id")
            except Exception:  # noqa: BLE001 - 无此属性按非真类处理
                unreal.log_warning(
                    LOG + "%s 站位上是 %s、无 pen_id 属性，不是 "
                    "ALDLivestockPen 本体：请删掉手工 Actor 后重跑本脚本，"
                    "或手工摆真类并填 pen_id=%s"
                    % (label, _actor_class_name(actor), pen_id))
            else:
                # PenId 是存档对号标记，填错/重复读档串栏：回读校验。
                _try_set_and_verify(actor, "pen_id",
                                    unreal.Name(pen_id), label)
                # 枚举按 C++ 序写整数（同攀爬物 kind 口径），
                # 回读类型各异只容错写不校验。
                _try_set_property(
                    actor, "initial_species",
                    LIVESTOCK_SPECIES_ORDER.index(species), label)
                _try_set_and_verify(actor, "initial_animal_count",
                                    int(animal_count), label)
                _try_set_property(actor, "initial_satiety_seconds",
                                  float(satiety), label)
                _try_set_property(actor, "interact_range",
                                  float(LIVESTOCK_PEN_INTERACT_RANGE), label)
        log("畜牧围栏 %s PenId=%s %s x%d @ (%.0f, %.0f, %.0f)（%s）"
            % (label, pen_id, species, animal_count,
               location[0], location[1], location[2],
               "占位标记，待真类替换" if state == "placeholder"
               else "摆放失败" if actor is None
               else "真类就位"))


def _place_fishing_spots():
    """
    幂等摆放河湾钓点×2（选点/SpotId/yaw 口径见
    FISHING_SPOT_PLACEMENTS 注释）。已存在的只补 tag/文件夹并按表
    重写 spot_id/interact_range 校正漂移，不挪位置、不动等待/概率
    调参（手工挪过的钓点位置保留）。真类探不到先摆占位标记，
    编译后重跑自动替换；标记阶段不能垂钓（校验脚本对此 FAIL）。
    """
    fishing_cls = try_load_class(FISHING_SPOT_CLASS_PATH)
    if fishing_cls is None:
        unreal.log_warning(LOG + "ALDFishingSpot 类探不到（C++ 未编译？），"
                           "河湾钓点先摆/保留占位标记；标记不能垂钓，"
                           "编译后重跑本脚本自动替换为真类")
    for spot_id, location, yaw in FISHING_SPOT_PLACEMENTS:
        label = "LD_FishingSpot_" + spot_id
        actor, state = ensure_actor(
            fishing_cls, unreal.Vector(*location), label,
            ["LD_FishingSpot", label], "LD/Zones/River",
            yaw=yaw, unique_tags=[label])
        if actor is not None and state != "placeholder":
            # 真类（或带 spot_id 属性的蓝图子类）才写属性；站位上是
            # 无此属性的手工 Actor 只警告不硬写（同菜园口径）。
            try:
                actor.get_editor_property("spot_id")
            except Exception:  # noqa: BLE001 - 无此属性按非真类处理
                unreal.log_warning(
                    LOG + "%s 站位上是 %s、无 spot_id 属性，不是 "
                    "ALDFishingSpot 本体：请删掉手工 Actor 后重跑本脚本，"
                    "或手工摆真类并填 spot_id=%s"
                    % (label, _actor_class_name(actor), spot_id))
            else:
                _try_set_and_verify(actor, "spot_id",
                                    unreal.Name(spot_id), label)
                # float 只容错写不回读校验（同菜园 initial_* 口径）
                _try_set_property(actor, "interact_range",
                                  float(FISHING_SPOT_INTERACT_RANGE), label)
        log("河湾钓点 %s SpotId=%s @ (%.0f, %.0f, %.0f) yaw=%.0f（%s）"
            % (label, spot_id, location[0], location[1], location[2], yaw,
               "占位标记，待真类替换" if state == "placeholder"
               else "摆放失败" if actor is None
               else "真类就位"))


def _place_water_volumes():
    """
    幂等摆放河湾涉水水域×2（选点/WaterId/盒顶水面线口径见
    WATER_VOLUME_PLACEMENTS 注释）。已存在的只补 tag/文件夹
    并按表重写 water_id/box_extent/surface_depth_class 校正
    漂移，不挪位置、不动减速/体力/体温/水面颜色调参（手工
    挪过的水域位置保留，但 box_extent 被改偏会写回表值——
    它决定水面线与深浅分档）。真类探不到先摆占位标记，
    编译后重跑自动替换；标记阶段不能涉水也无水面
    （校验脚本对此 FAIL）。
    """
    water_cls = try_load_class(WATER_VOLUME_CLASS_PATH)
    if water_cls is None:
        unreal.log_warning(LOG + "ALDWaterVolume 类探不到（C++ 未编译？），"
                           "河湾水域先摆/保留占位标记；标记不能涉水，"
                           "编译后重跑本脚本自动替换为真类")
    for water_id, location, box_extent, surface_class in \
            WATER_VOLUME_PLACEMENTS:
        label = "LD_WaterVolume_" + water_id
        actor, state = ensure_actor(
            water_cls, unreal.Vector(*location), label,
            ["LD_WaterVolume", label], "LD/Zones/River",
            unique_tags=[label])
        if actor is not None and state != "placeholder":
            # 真类（或带 water_id 属性的蓝图子类）才写属性；站位上是
            # 无此属性的手工 Actor 只警告不硬写（同钓点口径）。
            try:
                actor.get_editor_property("water_id")
            except Exception:  # noqa: BLE001 - 无此属性按非真类处理
                unreal.log_warning(
                    LOG + "%s 站位上是 %s、无 water_id 属性，不是 "
                    "ALDWaterVolume 本体：请删掉手工 Actor 后重跑"
                    "本脚本，或手工摆真类并填 water_id=%s"
                    % (label, _actor_class_name(actor), water_id))
            else:
                _try_set_and_verify(actor, "water_id",
                                    unreal.Name(water_id), label)
                # Vector 回读字符串格式易误报漂移，只容错写不回读
                # 校验（同到达触发器 box_extent 口径）；C++ 侧
                # OnConstruction 把 box_extent 同步到碰撞盒，
                # 编辑器 set_editor_property 是否触发 OnConstruction
                # 待首次编辑器实跑确认（见 Docs/WaterSystem.md）。
                _try_set_property(actor, "box_extent",
                                  unreal.Vector(*box_extent), label)
                # 水面呈现分档（枚举类型：UE Python 枚举名
                # UPPER_SNAKE 优先，整数序回退，口径同搜刮点）
                enum_value = None
                enum_cls = getattr(unreal, "LDWaterSurfaceClass", None)
                if enum_cls is not None:
                    snake = "".join(
                        "_" + ch if ch.isupper() and i else ch
                        for i, ch in enumerate(surface_class)).upper()
                    enum_value = getattr(enum_cls, snake, None)
                if enum_value is not None:
                    _try_set_property(actor, "surface_depth_class",
                                      enum_value, label)
                else:
                    _try_set_property(
                        actor, "surface_depth_class",
                        WATER_SURFACE_CLASS_ORDER.index(surface_class),
                        label)
        log("河湾水域 %s WaterId=%s 水面分档=%s @ (%.0f, %.0f, %.0f) "
            "水面Z=%.0f（%s）"
            % (label, water_id, surface_class,
               location[0], location[1], location[2],
               location[2] + box_extent[2],
               "占位标记，待真类替换" if state == "placeholder"
               else "摆放失败" if actor is None
               else "真类就位"))


def _place_rain_collectors():
    """
    幂等摆放营地雨水收集器×2（选点/CollectorId/预置口径见
    RAIN_COLLECTOR_PLACEMENTS 注释）。已存在的只补 tag/文件夹并
    按表重写 collector_id 与开局预置校正漂移，不挪位置、不动
    蓄水/蒸发调参（手工挪过的收集器位置保留；预置被手改会写回
    表值，理由见表头）。真类探不到先摆占位标记，编译后重跑
    自动替换；标记阶段不能蓄水/取水、存档也无此台（校验脚本
    对此 FAIL）。
    """
    collector_cls = try_load_class(RAIN_COLLECTOR_CLASS_PATH)
    if collector_cls is None:
        unreal.log_warning(LOG + "ALDRainCollector 类探不到（C++ 未编译？），"
                           "雨水收集器先摆/保留占位标记；标记不能蓄水，"
                           "编译后重跑本脚本自动替换为真类")
    for collector_id, location, initial_water in \
            RAIN_COLLECTOR_PLACEMENTS:
        label = "LD_RainCollector_" + collector_id
        actor, state = ensure_actor(
            collector_cls, unreal.Vector(*location), label,
            ["LD_RainCollector", label], "LD/Camp",
            unique_tags=[label])
        if actor is not None and state != "placeholder":
            # 真类（或带 collector_id 属性的蓝图子类）才写属性；
            # 站位上是无此属性的手工 Actor 只警告不硬写（同菜园口径）。
            try:
                actor.get_editor_property("collector_id")
            except Exception:  # noqa: BLE001 - 无此属性按非真类处理
                unreal.log_warning(
                    LOG + "%s 站位上是 %s、无 collector_id 属性，不是 "
                    "ALDRainCollector 本体：请删掉手工 Actor 后重跑"
                    "本脚本，或手工摆真类并填 collector_id=%s"
                    % (label, _actor_class_name(actor), collector_id))
            else:
                # CollectorId 是存档对号标记，填错/重复读档串台：回读校验。
                _try_set_and_verify(actor, "collector_id",
                                    unreal.Name(collector_id), label)
                # float 只容错写不回读校验（同菜园 initial_* 口径）
                _try_set_property(actor, "initial_water_units",
                                  float(initial_water), label)
                _try_set_property(actor, "interact_range",
                                  float(RAIN_COLLECTOR_INTERACT_RANGE), label)
        log("雨水收集器 %s CollectorId=%s @ (%.0f, %.0f, %.0f)（%s）"
            % (label, collector_id, location[0], location[1], location[2],
               "占位标记，待真类替换" if state == "placeholder"
               else "摆放失败" if actor is None
               else "真类就位，预置蓄水 %.0f 份" % initial_water
               if initial_water > 0 else "真类就位，空桶"))


def _place_water_purifiers():
    """
    幂等摆放营地净水器×1（选点/PurifierId 口径见
    WATER_PURIFIER_PLACEMENTS 注释）。已存在的只补 tag/文件夹
    并按表重写 purifier_id/interact_range 校正漂移，不挪位置、
    不动过滤/容量调参（手工挪过的净水器位置保留）。真类探不到
    先摆占位标记，编译后重跑自动替换；标记阶段不能过滤/存取、
    存档也无此台（校验脚本对此 FAIL）。
    """
    purifier_cls = try_load_class(WATER_PURIFIER_CLASS_PATH)
    if purifier_cls is None:
        unreal.log_warning(LOG + "ALDWaterPurifier 类探不到（C++ 未编译？），"
                           "净水器先摆/保留占位标记；标记不能过滤，"
                           "编译后重跑本脚本自动替换为真类")
    for purifier_id, location, yaw in WATER_PURIFIER_PLACEMENTS:
        label = "LD_WaterPurifier_" + purifier_id
        actor, state = ensure_actor(
            purifier_cls, unreal.Vector(*location), label,
            ["LD_WaterPurifier", label], "LD/Camp",
            yaw=yaw, unique_tags=[label])
        if actor is not None and state != "placeholder":
            # 真类（或带 purifier_id 属性的蓝图子类）才写属性；
            # 站位上是无此属性的手工 Actor 只警告不硬写（同收集
            # 器口径）。
            try:
                actor.get_editor_property("purifier_id")
            except Exception:  # noqa: BLE001 - 无此属性按非真类处理
                unreal.log_warning(
                    LOG + "%s 站位上是 %s、无 purifier_id 属性，不是 "
                    "ALDWaterPurifier 本体：请删掉手工 Actor 后重跑"
                    "本脚本，或手工摆真类并填 purifier_id=%s"
                    % (label, _actor_class_name(actor), purifier_id))
            else:
                # PurifierId 是存档对号标记，填错/重复读档串台：回读校验。
                _try_set_and_verify(actor, "purifier_id",
                                    unreal.Name(purifier_id), label)
                _try_set_property(actor, "interact_range",
                                  float(WATER_PURIFIER_INTERACT_RANGE), label)
        log("净水器 %s PurifierId=%s @ (%.0f, %.0f, %.0f) yaw=%.0f（%s）"
            % (label, purifier_id, location[0], location[1], location[2], yaw,
               "占位标记，待真类替换" if state == "placeholder"
               else "摆放失败" if actor is None
               else "真类就位，空仓满滤芯"))


def _place_storage_chests():
    """
    幂等摆放营地储物箱×1（选点/ChestId 口径见
    STORAGE_CHEST_PLACEMENTS 注释）。已存在的只补 tag/文件夹并
    按表重写 chest_id/interact_range 校正漂移，不挪位置、不动
    格数/初始内容调参（手工挪过的箱子位置保留）。真类探不到
    先摆占位标记，编译后重跑自动替换；标记阶段不能存取、存档
    也无此箱（校验脚本对此 FAIL）。
    """
    chest_cls = try_load_class(STORAGE_CHEST_CLASS_PATH)
    if chest_cls is None:
        unreal.log_warning(LOG + "ALDStorageChest 类探不到（C++ 未编译？），"
                           "储物箱先摆/保留占位标记；标记不能存取，"
                           "编译后重跑本脚本自动替换为真类")
    for chest_id, location, yaw in STORAGE_CHEST_PLACEMENTS:
        label = "LD_StorageChest_" + chest_id
        actor, state = ensure_actor(
            chest_cls, unreal.Vector(*location), label,
            ["LD_StorageChest", label], "LD/Camp",
            yaw=yaw, unique_tags=[label])
        if actor is not None and state != "placeholder":
            # 真类（或带 chest_id 属性的蓝图子类）才写属性；站位上是
            # 无此属性的手工 Actor 只警告不硬写（同收集器口径）。
            try:
                actor.get_editor_property("chest_id")
            except Exception:  # noqa: BLE001 - 无此属性按非真类处理
                unreal.log_warning(
                    LOG + "%s 站位上是 %s、无 chest_id 属性，不是 "
                    "ALDStorageChest 本体：请删掉手工 Actor 后重跑"
                    "本脚本，或手工摆真类并填 chest_id=%s"
                    % (label, _actor_class_name(actor), chest_id))
            else:
                # ChestId 是存档对号标记，填错/重复读档串箱：回读校验。
                _try_set_and_verify(actor, "chest_id",
                                    unreal.Name(chest_id), label)
                # float 只容错写不回读校验（同收集器口径）
                _try_set_property(actor, "interact_range",
                                  float(STORAGE_CHEST_INTERACT_RANGE), label)
        log("储物箱 %s ChestId=%s @ (%.0f, %.0f, %.0f) yaw=%.0f（%s）"
            % (label, chest_id, location[0], location[1], location[2], yaw,
               "占位标记，待真类替换" if state == "placeholder"
               else "摆放失败" if actor is None
               else "真类就位"))


def _place_wandering_traders():
    """
    幂等摆放游商×1（选点/TraderId 口径见
    WANDERING_TRADER_PLACEMENTS 注释）。已存在的只补 tag/文件夹
    并按表重写 trader_id/interact_range 校正漂移，不挪位置、
    不动库存/价格表调参（手工挪过的游商位置保留）。真类探不到
    先摆占位标记，编译后重跑自动替换；标记阶段不能交易
    （校验脚本对此 FAIL）。
    """
    trader_cls = try_load_class(WANDERING_TRADER_CLASS_PATH)
    if trader_cls is None:
        unreal.log_warning(LOG + "ALDWanderingTrader 类探不到（C++ 未编译？），"
                           "游商先摆/保留占位标记；标记不能交易，"
                           "编译后重跑本脚本自动替换为真类")
    for trader_id, location, yaw in WANDERING_TRADER_PLACEMENTS:
        label = "LD_WanderingTrader_" + trader_id
        actor, state = ensure_actor(
            trader_cls, unreal.Vector(*location), label,
            ["LD_WanderingTrader", label], "LD/Camp",
            yaw=yaw, unique_tags=[label])
        if actor is not None and state != "placeholder":
            # 真类（或带 trader_id 属性的蓝图子类）才写属性；站位
            # 上是无此属性的手工 Actor 只警告不硬写（同储物箱口径）。
            try:
                actor.get_editor_property("trader_id")
            except Exception:  # noqa: BLE001 - 无此属性按非真类处理
                unreal.log_warning(
                    LOG + "%s 站位上是 %s、无 trader_id 属性，不是 "
                    "ALDWanderingTrader 本体：请删掉手工 Actor 后重跑"
                    "本脚本，或手工摆真类并填 trader_id=%s"
                    % (label, _actor_class_name(actor), trader_id))
            else:
                # TraderId 是认领标记，填错/重复校验对不上号：回读校验。
                _try_set_and_verify(actor, "trader_id",
                                    unreal.Name(trader_id), label)
                _try_set_property(actor, "interact_range",
                                  float(WANDERING_TRADER_INTERACT_RANGE), label)
        log("游商 %s TraderId=%s @ (%.0f, %.0f, %.0f) yaw=%.0f（%s）"
            % (label, trader_id, location[0], location[1], location[2], yaw,
               "占位标记，待真类替换" if state == "placeholder"
               else "摆放失败" if actor is None
               else "真类就位"))


def _place_camp_fast_travel_sign():
    """
    幂等摆放营地快速旅行路牌×1（选点/SignId 口径见
    CAMP_FAST_TRAVEL_SIGN_* 注释）。已存在的只补 tag/文件夹
    并按表重写 sign_id/zone_id/display_name 校正漂移，不挪
    位置（手工挪过的牌位置保留）；真类探不到先摆占位标记，
    编译后重跑自动替换（标记阶段不能解锁/旅行，校验脚本
    对此 FAIL）。全图恰好 1 块营地牌：本函数只认领
    label/tag LD_FastTravelSign_FT_CAMP 的一块，手工多摆的
    营地牌由校验脚本 FAIL 拦下（SignId 重复先到者占册）。
    与 Tools/Level/place_fast_travel_signs.py 的 CAMP_SIGN
    同 label/tag/坐标，L_Main 内两脚本不重复摆放。
    """
    sign_cls = try_load_class(CAMP_FAST_TRAVEL_SIGN_CLASS_PATH)
    if sign_cls is None:
        unreal.log_warning(LOG + "ALDFastTravelSign 类探不到（C++ 未编译？），"
                           "营地路牌先摆/保留占位标记；标记不能解锁/旅行，"
                           "编译后重跑本脚本自动替换为真类")
    label = "LD_FastTravelSign_" + CAMP_FAST_TRAVEL_SIGN_ID
    unique_tag = "LD_FastTravel_" + CAMP_FAST_TRAVEL_SIGN_ID
    location = CAMP_FAST_TRAVEL_SIGN_LOCATION
    actor, state = ensure_actor(
        sign_cls, unreal.Vector(*location), label,
        ["LD_FastTravelSign", unique_tag, label], "LD/FastTravel",
        yaw=CAMP_FAST_TRAVEL_SIGN_YAW, unique_tags=[unique_tag])
    if actor is not None and state != "placeholder":
        # 真类（或带 sign_id 属性的蓝图子类）才写属性；站位上
        # 是无此属性的手工 Actor 只警告不硬写（同游商口径）。
        try:
            actor.get_editor_property("sign_id")
        except Exception:  # noqa: BLE001 - 无此属性按非真类处理
            unreal.log_warning(
                LOG + "%s 站位上是 %s、无 sign_id 属性，不是 "
                "ALDFastTravelSign 本体：请删掉手工 Actor 后重跑"
                "本脚本，或手工摆真类并填 sign_id=%s"
                % (label, _actor_class_name(actor),
                   CAMP_FAST_TRAVEL_SIGN_ID))
        else:
            # SignId/ZoneId 是存档对号/分类，填错串档：回读校验。
            _try_set_and_verify(actor, "sign_id",
                                unreal.Name(CAMP_FAST_TRAVEL_SIGN_ID),
                                label)
            _try_set_and_verify(actor, "zone_id",
                                unreal.Name(CAMP_FAST_TRAVEL_SIGN_ZONE_ID),
                                label)
            # DisplayName 是 FText：先按 str 写，失败再试
            # unreal.Text 包装（同 place_fast_travel_signs.py）。
            try:
                actor.set_editor_property(
                    "display_name", CAMP_FAST_TRAVEL_SIGN_DISPLAY_NAME)
            except Exception:  # noqa: BLE001
                text_cls = getattr(unreal, "Text", None)
                if text_cls is None or not _try_set_property(
                        actor, "display_name",
                        text_cls(CAMP_FAST_TRAVEL_SIGN_DISPLAY_NAME),
                        label):
                    unreal.log_warning(
                        LOG + "%s 显示名设置失败，请在细节面板手动填 "
                        "DisplayName: %s"
                        % (label, CAMP_FAST_TRAVEL_SIGN_DISPLAY_NAME))
    log("营地路牌 %s SignId=%s ZoneId=%s @ (%.0f, %.0f, %.0f) "
        "yaw=%.1f（%s）"
        % (label, CAMP_FAST_TRAVEL_SIGN_ID,
           CAMP_FAST_TRAVEL_SIGN_ZONE_ID,
           location[0], location[1], location[2],
           CAMP_FAST_TRAVEL_SIGN_YAW,
           "占位标记，待真类替换" if state == "placeholder"
           else "摆放失败" if actor is None
           else "真类就位"))


def _place_companion_dog():
    """
    幂等摆放伙伴犬×1（选点/朝向口径见 COMPANION_DOG_PLACEMENT
    注释）。已存在的只补 tag/文件夹并按表重写 interact_range
    校正漂移，不挪位置、不动数值调参（手工挪过的犬位置保留）。
    真类探不到先摆占位标记，编译后重跑自动替换；标记阶段不能
    喂食/收服/存档（校验脚本对此 FAIL）。全图恰好 1 只：本函
    数只认领 label/tag LD_CompanionDog 的一只，手工多摆的犬
    由校验脚本 FAIL 拦下（存档 v13 只认一只）。
    """
    dog_cls = try_load_class(COMPANION_DOG_CLASS_PATH)
    if dog_cls is None:
        unreal.log_warning(LOG + "ALDCompanionDog 类探不到（C++ 未编译？），"
                           "伙伴犬先摆/保留占位标记；标记不能喂食收服，"
                           "编译后重跑本脚本自动替换为真类")
    location, yaw = COMPANION_DOG_PLACEMENT
    label = COMPANION_DOG_LABEL
    actor, state = ensure_actor(
        dog_cls, unreal.Vector(*location), label,
        [label], "LD/Camp",
        yaw=yaw, unique_tags=[label])
    if actor is not None and state != "placeholder":
        # 真类（或带 interact_range 属性的蓝图子类）才写属性；
        # 站位上是无此属性的手工 Actor 只警告不硬写（同游商口径）。
        try:
            actor.get_editor_property("interact_range")
        except Exception:  # noqa: BLE001 - 无此属性按非真类处理
            unreal.log_warning(
                LOG + "%s 站位上是 %s、无 interact_range 属性，不是 "
                "ALDCompanionDog 本体：请删掉手工 Actor 后重跑"
                "本脚本，或手工摆真类并打 label/tag %s"
                % (label, _actor_class_name(actor), label))
        else:
            _try_set_property(actor, "interact_range",
                              float(COMPANION_DOG_INTERACT_RANGE), label)
    log("伙伴犬 %s @ (%.0f, %.0f, %.0f) yaw=%.1f（%s）"
        % (label, location[0], location[1], location[2], yaw,
           "占位标记，待真类替换" if state == "placeholder"
           else "摆放失败" if actor is None
           else "真类就位"))


def _place_motorcycles():
    """
    幂等摆放营地摩托车×1（选点/MotorcycleId 口径见
    MOTORCYCLE_PLACEMENTS 注释）。已存在的只补 tag/文件夹并
    按表重写 motorcycle_id/interact_range 校正漂移，不挪位置
    （骑走停别处是玩法状态）、不动燃料/耐久调参。真类探不到
    先摆占位标记，编译后重跑自动替换；标记阶段不能骑乘、
    存档也无此车（校验脚本对此 FAIL）。
    """
    motorcycle_cls = try_load_class(MOTORCYCLE_CLASS_PATH)
    if motorcycle_cls is None:
        unreal.log_warning(LOG + "ALDMotorcycle 类探不到（C++ 未编译？），"
                           "摩托车先摆/保留占位标记；标记不能骑乘，"
                           "编译后重跑本脚本自动替换为真类")
    for motorcycle_id, location, yaw in MOTORCYCLE_PLACEMENTS:
        label = "LD_Motorcycle_" + motorcycle_id
        actor, state = ensure_actor(
            motorcycle_cls, unreal.Vector(*location), label,
            ["LD_Motorcycle", label], "LD/Camp",
            yaw=yaw, unique_tags=[label])
        if actor is not None and state != "placeholder":
            try:
                actor.get_editor_property("motorcycle_id")
            except Exception:  # noqa: BLE001 - 无此属性按非真类处理
                unreal.log_warning(
                    LOG + "%s 站位上是 %s、无 motorcycle_id 属性，不是 "
                    "ALDMotorcycle 本体：请删掉手工 Actor 后重跑"
                    "本脚本，或手工摆真类并填 motorcycle_id=%s"
                    % (label, _actor_class_name(actor), motorcycle_id))
            else:
                # MotorcycleId 是存档对号标记，填错/重复读档串车：回读校验。
                _try_set_and_verify(actor, "motorcycle_id",
                                    unreal.Name(motorcycle_id), label)
                _try_set_property(actor, "interact_range",
                                  float(MOTORCYCLE_INTERACT_RANGE), label)
        log("摩托车 %s MotorcycleId=%s @ (%.0f, %.0f, %.0f) yaw=%.0f（%s）"
            % (label, motorcycle_id, location[0], location[1], location[2],
               yaw,
               "占位标记，待真类替换" if state == "placeholder"
               else "摆放失败" if actor is None
               else "真类就位，满油满耐久"))


def _place_power_facilities():
    """
    幂等摆放营地电力：发电机×1（预置油 40）+ 电网围栏×2 +
    自动弩塔×1 + 探照灯×1（选点/Id 口径见各 PLACEMENTS
    注释）。已存在的只
    补 tag/文件夹并按表重写 id/interact_range/预置油校正漂移，
    不挪位置、不动功率/伤害调参。真类探不到先摆占位标记，
    编译后重跑自动替换；标记阶段不能发电/电击、存档也无此
    设备（校验脚本对此 FAIL）。
    """
    generator_cls = try_load_class(GENERATOR_CLASS_PATH)
    if generator_cls is None:
        unreal.log_warning(LOG + "ALDGenerator 类探不到（C++ 未编译？），"
                           "发电机先摆/保留占位标记；标记不能发电，"
                           "编译后重跑本脚本自动替换为真类")
    for generator_id, location, yaw, initial_fuel in GENERATOR_PLACEMENTS:
        label = "LD_Generator_" + generator_id
        actor, state = ensure_actor(
            generator_cls, unreal.Vector(*location), label,
            ["LD_Generator", label], "LD/Camp",
            yaw=yaw, unique_tags=[label])
        if actor is not None and state != "placeholder":
            try:
                actor.get_editor_property("generator_id")
            except Exception:  # noqa: BLE001
                unreal.log_warning(
                    LOG + "%s 站位上是 %s、无 generator_id 属性，不是 "
                    "ALDGenerator 本体：请删掉手工 Actor 后重跑本脚本，"
                    "或手工摆真类并填 generator_id=%s"
                    % (label, _actor_class_name(actor), generator_id))
            else:
                _try_set_and_verify(actor, "generator_id",
                                    unreal.Name(generator_id), label)
                _try_set_property(actor, "initial_fuel_units",
                                  float(initial_fuel), label)
                _try_set_property(actor, "interact_range",
                                  float(GENERATOR_INTERACT_RANGE), label)
        log("发电机 %s GeneratorId=%s @ (%.0f, %.0f, %.0f) yaw=%.0f（%s）"
            % (label, generator_id, location[0], location[1], location[2],
               yaw,
               "占位标记，待真类替换" if state == "placeholder"
               else "摆放失败" if actor is None
               else "真类就位，预置油 %.0f" % initial_fuel))
    fence_cls = try_load_class(ELECTRIC_FENCE_CLASS_PATH)
    if fence_cls is None:
        unreal.log_warning(LOG + "ALDElectricFence 类探不到（C++ 未编译？），"
                           "电网围栏先摆/保留占位标记；标记不能电击，"
                           "编译后重跑本脚本自动替换为真类")
    for fence_id, location, yaw in ELECTRIC_FENCE_PLACEMENTS:
        label = "LD_ElectricFence_" + fence_id
        actor, state = ensure_actor(
            fence_cls, unreal.Vector(*location), label,
            ["LD_ElectricFence", label], "LD/Camp",
            yaw=yaw, unique_tags=[label])
        if actor is not None and state != "placeholder":
            try:
                actor.get_editor_property("fence_id")
            except Exception:  # noqa: BLE001
                unreal.log_warning(
                    LOG + "%s 站位上是 %s、无 fence_id 属性，不是 "
                    "ALDElectricFence 本体：请删掉手工 Actor 后重跑"
                    "本脚本，或手工摆真类并填 fence_id=%s"
                    % (label, _actor_class_name(actor), fence_id))
            else:
                _try_set_and_verify(actor, "fence_id",
                                    unreal.Name(fence_id), label)
                _try_set_property(actor, "interact_range",
                                  float(ELECTRIC_FENCE_INTERACT_RANGE), label)
        log("电网围栏 %s FenceId=%s @ (%.0f, %.0f, %.0f) yaw=%.0f（%s）"
            % (label, fence_id, location[0], location[1], location[2],
               yaw,
               "占位标记，待真类替换" if state == "placeholder"
               else "摆放失败" if actor is None
               else "真类就位"))

    turret_cls = try_load_class(AUTO_TURRET_CLASS_PATH)
    if turret_cls is None:
        unreal.log_warning(LOG + "ALDAutoTurret 类探不到（C++ 未编译？），"
                           "自动弩塔先摆/保留占位标记；标记不能射击，"
                           "编译后重跑本脚本自动替换为真类")
    for turret_id, location, yaw in AUTO_TURRET_PLACEMENTS:
        label = "LD_AutoTurret_" + turret_id
        actor, state = ensure_actor(
            turret_cls, unreal.Vector(*location), label,
            ["LD_AutoTurret", label], "LD/Camp",
            yaw=yaw, unique_tags=[label])
        if actor is not None and state != "placeholder":
            try:
                actor.get_editor_property("turret_id")
            except Exception:  # noqa: BLE001
                unreal.log_warning(
                    LOG + "%s 站位上是 %s、无 turret_id 属性，不是 "
                    "ALDAutoTurret 本体：请删掉手工 Actor 后重跑本脚本，"
                    "或手工摆真类并填 turret_id=%s"
                    % (label, _actor_class_name(actor), turret_id))
            else:
                _try_set_and_verify(actor, "turret_id",
                                    unreal.Name(turret_id), label)
                _try_set_property(actor, "interact_range",
                                  float(AUTO_TURRET_INTERACT_RANGE), label)
        log("自动弩塔 %s TurretId=%s @ (%.0f, %.0f, %.0f) yaw=%.0f（%s）"
            % (label, turret_id, location[0], location[1], location[2],
               yaw,
               "占位标记，待真类替换" if state == "placeholder"
               else "摆放失败" if actor is None
               else "真类就位"))

    searchlight_cls = try_load_class(SEARCHLIGHT_CLASS_PATH)
    if searchlight_cls is None:
        unreal.log_warning(LOG + "ALDSearchlight 类探不到（C++ 未编译？），"
                           "探照灯先摆/保留占位标记；标记不能照明，"
                           "编译后重跑本脚本自动替换为真类")
    for searchlight_id, location, yaw in SEARCHLIGHT_PLACEMENTS:
        label = "LD_Searchlight_" + searchlight_id
        actor, state = ensure_actor(
            searchlight_cls, unreal.Vector(*location), label,
            ["LD_Searchlight", label], "LD/Camp",
            yaw=yaw, unique_tags=[label])
        if actor is not None and state != "placeholder":
            try:
                actor.get_editor_property("searchlight_id")
            except Exception:  # noqa: BLE001
                unreal.log_warning(
                    LOG + "%s 站位上是 %s、无 searchlight_id 属性，不是 "
                    "ALDSearchlight 本体：请删掉手工 Actor 后重跑"
                    "本脚本，或手工摆真类并填 searchlight_id=%s"
                    % (label, _actor_class_name(actor), searchlight_id))
            else:
                _try_set_and_verify(actor, "searchlight_id",
                                    unreal.Name(searchlight_id), label)
                _try_set_property(actor, "interact_range",
                                  float(SEARCHLIGHT_INTERACT_RANGE), label)
        log("探照灯 %s SearchlightId=%s @ (%.0f, %.0f, %.0f) yaw=%.0f（%s）"
            % (label, searchlight_id, location[0], location[1], location[2],
               yaw,
               "占位标记，待真类替换" if state == "placeholder"
               else "摆放失败" if actor is None
               else "真类就位"))


def _place_radiation_zones():
    """
    幂等摆放辐射区示例×1（选点/强度口径见
    RADIATION_ZONE_PLACEMENTS 注释）。已存在的只补 tag/文件夹
    并按表重写 intensity_level/zone_radius/b_use_box_shape
    校正漂移，不挪位置、不动累积/衰减/掉血调参。真类探不到
    先摆占位标记，编译后重跑自动替换；标记阶段不能累积辐射
    （校验脚本对此 FAIL）。
    """
    zone_cls = try_load_class(RADIATION_ZONE_CLASS_PATH)
    if zone_cls is None:
        unreal.log_warning(LOG + "ALDRadiationZone 类探不到（C++ 未编译？），"
                           "辐射区先摆/保留占位标记；标记不能累积辐射，"
                           "编译后重跑本脚本自动替换为真类")
    for suffix, location, intensity, radius in RADIATION_ZONE_PLACEMENTS:
        label = "LD_RadiationZone_" + suffix
        actor, state = ensure_actor(
            zone_cls, unreal.Vector(*location), label,
            ["LD_RadiationZone", label], "LD/Zones/Factory",
            unique_tags=[label])
        if actor is not None and state != "placeholder":
            try:
                actor.get_editor_property("intensity_level")
            except Exception:  # noqa: BLE001 - 无此属性按非真类处理
                unreal.log_warning(
                    LOG + "%s 站位上是 %s、无 intensity_level 属性，不是 "
                    "ALDRadiationZone 本体：请删掉手工 Actor 后重跑"
                    "本脚本，或手工摆真类并填 intensity_level=%d"
                    % (label, _actor_class_name(actor), intensity))
            else:
                _try_set_and_verify(actor, "intensity_level",
                                    int(intensity), label)
                _try_set_property(actor, "zone_radius",
                                  float(radius), label)
                _try_set_property(actor, "b_use_box_shape",
                                  False, label)
        log("辐射区 %s 强度=%d 半径=%.0f @ (%.0f, %.0f, %.0f)（%s）"
            % (label, intensity, radius,
               location[0], location[1], location[2],
               "占位标记，待真类替换" if state == "placeholder"
               else "摆放失败" if actor is None
               else "真类就位"))



def _place_scavenge_points():
    """
    幂等摆放搜刮点×8（选点/PointId/类型口径见
    SCAVENGE_POINT_PLACEMENTS 注释）。已存在的只补 tag/文件夹
    并按表重写 point_id/scavenge_type/interact_range 校正漂移，
    不挪位置、不动掉落表/冷却调参（手工挪过的点位置保留）。
    真类探不到先摆占位标记，编译后重跑自动替换；标记阶段
    不能搜刮、存档也无此点（校验脚本对此 FAIL）。
    scavenge_type 是 ELDScavengeType 枚举属性：优先按
    unreal.LDScavengeType.<UPPER_SNAKE> 解析（UE Python 枚举
    命名口径），解析不到回退整数序写入，两条都失败只警告
    不中断（点位/PointId 仍就位，类型可在细节面板手改）。
    """
    point_cls = try_load_class(SCAVENGE_POINT_CLASS_PATH)
    if point_cls is None:
        unreal.log_warning(LOG + "ALDScavengePoint 类探不到（C++ 未编译？），"
                           "搜刮点先摆/保留占位标记；标记不能搜刮，"
                           "编译后重跑本脚本自动替换为真类")
    for point_id, type_name, location, yaw in \
            SCAVENGE_POINT_PLACEMENTS:
        label = "LD_ScavengePoint_" + point_id
        actor, state = ensure_actor(
            point_cls, unreal.Vector(*location), label,
            ["LD_ScavengePoint", label], "LD/Scavenge",
            yaw=yaw, unique_tags=[label])
        if actor is not None and state != "placeholder":
            try:
                actor.get_editor_property("point_id")
            except Exception:  # noqa: BLE001 - 无此属性按非真类处理
                unreal.log_warning(
                    LOG + "%s 站位上是 %s、无 point_id 属性，不是 "
                    "ALDScavengePoint 本体：请删掉手工 Actor 后重跑"
                    "本脚本，或手工摆真类并填 point_id=%s"
                    % (label, _actor_class_name(actor), point_id))
            else:
                # PointId 是存档对号标记，填错/重复读档串点：回读校验。
                _try_set_and_verify(actor, "point_id",
                                    unreal.Name(point_id), label)
                # 枚举类型：UE Python 枚举名 UPPER_SNAKE 优先，
                # 整数序回退（口径见函数注释）
                enum_value = None
                enum_cls = getattr(unreal, "LDScavengeType", None)
                if enum_cls is not None:
                    snake = "".join(
                        "_" + ch if ch.isupper() and i else ch
                        for i, ch in enumerate(type_name)).upper()
                    enum_value = getattr(enum_cls, snake, None)
                if enum_value is not None:
                    _try_set_property(actor, "scavenge_type",
                                      enum_value, label)
                else:
                    _try_set_property(
                        actor, "scavenge_type",
                        SCAVENGE_TYPE_ORDER.index(type_name), label)
                _try_set_property(actor, "interact_range",
                                  float(SCAVENGE_POINT_INTERACT_RANGE),
                                  label)
        log("搜刮点 %s PointId=%s 类型=%s @ (%.0f, %.0f, %.0f) "
            "yaw=%.0f（%s）"
            % (label, point_id, type_name, location[0], location[1],
               location[2], yaw,
               "占位标记，待真类替换" if state == "placeholder"
               else "摆放失败" if actor is None
               else "真类就位"))



def _set_enum_property(actor, prop_name, enum_cls_name, value_name,
                       order, label):
    """枚举属性写入：优先 unreal.<枚举类>.<UPPER_SNAKE> 解析，
    解析不到回退整数序（同搜刮点 scavenge_type 口径）。"""
    enum_value = None
    enum_cls = getattr(unreal, enum_cls_name, None)
    if enum_cls is not None:
        snake = "".join(
            "_" + ch if ch.isupper() and i else ch
            for i, ch in enumerate(value_name)).upper()
        enum_value = getattr(enum_cls, snake, None)
    if enum_value is not None:
        _try_set_property(actor, prop_name, enum_value, label)
    else:
        _try_set_property(actor, prop_name, order.index(value_name), label)


def _place_loot_refresh_points():
    """
    幂等摆放搜刮刷新点×6（选点/LootPointId/档位类型口径见
    LOOT_REFRESH_POINT_PLACEMENTS 注释）。已存在的只补 tag/
    文件夹并按表重写 loot_point_id/tier/kind/interact_range
    校正漂移，不挪位置、不动掉落表/冷却覆盖调参。真类探不到
    先摆占位标记，编译后重跑自动替换；标记阶段不能搜刮、
    存档也无此点（校验脚本对此 FAIL）。
    """
    point_cls = try_load_class(LOOT_REFRESH_POINT_CLASS_PATH)
    if point_cls is None:
        unreal.log_warning(LOG + "ALDLootRefreshPoint 类探不到（C++ 未编译？），"
                           "搜刮刷新点先摆/保留占位标记；标记不能搜刮，"
                           "编译后重跑本脚本自动替换为真类")
    for point_id, tier_name, kind_name, location, yaw in \
            LOOT_REFRESH_POINT_PLACEMENTS:
        label = "LD_LootRefreshPoint_" + point_id
        actor, state = ensure_actor(
            point_cls, unreal.Vector(*location), label,
            ["LD_LootRefreshPoint", label], "LD/LootRefresh",
            yaw=yaw, unique_tags=[label])
        if actor is not None and state != "placeholder":
            try:
                actor.get_editor_property("loot_point_id")
            except Exception:  # noqa: BLE001 - 无此属性按非真类处理
                unreal.log_warning(
                    LOG + "%s 站位上是 %s、无 loot_point_id 属性，不是 "
                    "ALDLootRefreshPoint 本体：请删掉手工 Actor 后重跑"
                    "本脚本，或手工摆真类并填 loot_point_id=%s"
                    % (label, _actor_class_name(actor), point_id))
            else:
                _try_set_and_verify(actor, "loot_point_id",
                                    unreal.Name(point_id), label)
                _set_enum_property(actor, "tier", "LDLootRefreshTier",
                                   tier_name, LOOT_REFRESH_TIER_ORDER, label)
                _set_enum_property(actor, "kind", "LDLootRefreshKind",
                                   kind_name, LOOT_REFRESH_KIND_ORDER, label)
                _try_set_property(actor, "interact_range",
                                  float(LOOT_REFRESH_POINT_INTERACT_RANGE),
                                  label)
        log("搜刮刷新点 %s LootPointId=%s 档位=%s 类型=%s @ (%.0f, %.0f, %.0f) "
            "yaw=%.0f（%s）"
            % (label, point_id, tier_name, kind_name, location[0],
               location[1], location[2], yaw,
               "占位标记，待真类替换" if state == "placeholder"
               else "摆放失败" if actor is None
               else "真类就位"))


def _place_airdrop_event():
    """
    幂等摆放空投事件×1（锚点/恰好一个/不进存档口径见
    AIRDROP_EVENT_LOCATION 注释）。已存在的只补 tag/文件夹并
    按表重写 camp_center/camp_safe_radius/interact_range 校正
    漂移，不挪位置、不动排期/环带/掉落表调参。真类探不到先
    摆占位标记，编译后重跑自动替换；标记阶段不会排期投放
    （校验脚本对此 FAIL）。手工多摆的真类本函数不自动删，
    只警告（运行时单例守卫会停用副实例，校验脚本 FAIL 拦下）。
    """
    airdrop_cls = try_load_class(AIRDROP_EVENT_CLASS_PATH)
    if airdrop_cls is None:
        unreal.log_warning(LOG + "ALDAirdropEvent 类探不到（C++ 未编译？），"
                           "空投事件先摆/保留占位标记；标记不会排期"
                           "投放，编译后重跑本脚本自动替换为真类")
    label = AIRDROP_EVENT_LABEL
    actor, state = ensure_actor(
        airdrop_cls, unreal.Vector(*AIRDROP_EVENT_LOCATION), label,
        [label], "LD/Gameplay",
        unique_tags=[label])
    if actor is not None and state != "placeholder":
        # 真类（或带 camp_safe_radius 属性的蓝图子类）才写属性；
        # 站位上是无此属性的手工 Actor 只警告不硬写（同伙伴犬口径）。
        try:
            actor.get_editor_property("camp_safe_radius")
        except Exception:  # noqa: BLE001 - 无此属性按非真类处理
            unreal.log_warning(
                LOG + "%s 站位上是 %s、无 camp_safe_radius 属性，不是 "
                "ALDAirdropEvent 本体：请删掉手工 Actor 后重跑"
                "本脚本，或手工摆真类并打 label/tag %s"
                % (label, _actor_class_name(actor), label))
        else:
            # 营地安全区与刷怪导演同一组值（原点/2500cm），防落点
            # 避区口径漂移；Vector/float 只容错写不回读校验
            # （回读字符串格式易误报，同到达触发器 BoxExtent 口径）。
            _try_set_property(actor, "camp_center",
                              unreal.Vector(*AIRDROP_EVENT_CAMP_CENTER),
                              label)
            _try_set_property(actor, "camp_safe_radius",
                              float(AIRDROP_EVENT_CAMP_SAFE_RADIUS),
                              label)
            _try_set_property(actor, "interact_range",
                              float(AIRDROP_EVENT_INTERACT_RANGE), label)
    true_count = len(_find_actors_by_class_name("LDAirdropEvent"))
    if true_count > 1:
        unreal.log_warning(
            LOG + "关卡里有 %d 个 ALDAirdropEvent 真类：全图恰好 1 个"
            "（同屏最多一轮，副实例运行时自动停用），请手工删到只剩 "
            "%s（本脚本不自动删手工 Actor）" % (true_count, label))
    log("空投事件 %s @ (%.0f, %.0f, %.0f)（%s）"
        % (label, AIRDROP_EVENT_LOCATION[0], AIRDROP_EVENT_LOCATION[1],
           AIRDROP_EVENT_LOCATION[2],
           "占位标记，待真类替换" if state == "placeholder"
           else "摆放失败" if actor is None
           else "真类就位，营地安全区原点/%.0fcm"
           % AIRDROP_EVENT_CAMP_SAFE_RADIUS))


def _place_distress_signal():
    """
    幂等摆放无线电求救事件×1（锚点/恰好一个/不进存档口径
    见 DISTRESS_SIGNAL_LOCATION 注释）。已存在的只补 tag/
    文件夹并按表重写 camp_center/interact_range 校正漂移，
    不挪位置、不动排期窗口/限时/奖励表调参。真类探不到先
    摆占位标记，编译后重跑自动替换；标记阶段不会排期触发
    （校验脚本对此 FAIL）。手工多摆的真类本函数不自动删，
    只警告（运行时单例守卫会停用副实例，校验脚本 FAIL 拦下）。
    """
    distress_cls = try_load_class(DISTRESS_SIGNAL_CLASS_PATH)
    if distress_cls is None:
        unreal.log_warning(LOG + "ALDDistressSignal 类探不到（C++ 未编译？），"
                           "无线电求救事件先摆/保留占位标记；标记不会排期"
                           "触发，编译后重跑本脚本自动替换为真类")
    label = DISTRESS_SIGNAL_LABEL
    actor, state = ensure_actor(
        distress_cls, unreal.Vector(*DISTRESS_SIGNAL_LOCATION), label,
        [label], "LD/Gameplay",
        unique_tags=[label])
    if actor is not None and state != "placeholder":
        # 真类（或带 rescue_seconds 属性的蓝图子类）才写属性；
        # 站位上是无此属性的手工 Actor 只警告不硬写（同空投口径）。
        try:
            actor.get_editor_property("rescue_seconds")
        except Exception:  # noqa: BLE001 - 无此属性按非真类处理
            unreal.log_warning(
                LOG + "%s 站位上是 %s、无 rescue_seconds 属性，不是 "
                "ALDDistressSignal 本体：请删掉手工 Actor 后重跑"
                "本脚本，或手工摆真类并打 label/tag %s"
                % (label, _actor_class_name(actor), label))
        else:
            # 营地中心与刷怪导演同一组值（原点，救援居民生成
            # 点基准）；Vector/float 只容错写不回读校验（回读
            # 字符串格式易误报，同空投口径）。
            _try_set_property(actor, "camp_center",
                              unreal.Vector(*DISTRESS_SIGNAL_CAMP_CENTER),
                              label)
            _try_set_property(actor, "interact_range",
                              float(DISTRESS_SIGNAL_INTERACT_RANGE),
                              label)
    true_count = len(_find_actors_by_class_name("LDDistressSignal"))
    if true_count > 1:
        unreal.log_warning(
            LOG + "关卡里有 %d 个 ALDDistressSignal 真类：全图恰好 1 个"
            "（同一时间至多一个事件，副实例运行时自动停用），请手工删到只剩 "
            "%s（本脚本不自动删手工 Actor）" % (true_count, label))
    log("无线电求救事件 %s @ (%.0f, %.0f, %.0f)（%s）"
        % (label, DISTRESS_SIGNAL_LOCATION[0], DISTRESS_SIGNAL_LOCATION[1],
           DISTRESS_SIGNAL_LOCATION[2],
           "占位标记，待真类替换" if state == "placeholder"
           else "摆放失败" if actor is None
           else "真类就位，营地中心原点"))


def _place_id_facility(class_path, placements, label_prefix, class_tag,
                       id_prop, id_name, noun, class_name, interact_range,
                       placeholder_note, extra_props=None,
                       folder="LD/Camp"):
    """
    幂等摆放按 Id 对号的营地设施（地窖/发酵桶/太阳能板/蓄电池组
    共用，选点/Id 口径见各自 PLACEMENTS 注释）。与净水器/储物箱
    同口径：label/唯一 tag 查存量不重复摆、按表重写
    id/interact_range 校正漂移；一处不同——带本脚本 managed
    tag（label 本身）的已有实例会校正回表坐标/yaw（这些是营地
    固定设施、表为坐标唯一口径，
    防手挪后与校验/文档坐标脱节）；无 managed tag 的手工同名
    Actor 不挪位。真类探不到先摆占位标记，编译后重跑自动替换。
    """
    cls = try_load_class(class_path)
    if cls is None:
        unreal.log_warning(LOG + "%s 类探不到（C++ 未编译？），"
                           "%s先摆/保留占位标记；%s，"
                           "编译后重跑本脚本自动替换为真类"
                           % (class_name, noun, placeholder_note))
    for facility_id, location, yaw in placements:
        label = label_prefix + facility_id
        existing = find_existing(label, [label])
        managed = existing is not None and label in _actor_tags(existing)
        actor, state = ensure_actor(
            cls, unreal.Vector(*location), label,
            [class_tag, label], folder,
            yaw=yaw, unique_tags=[label])
        if actor is not None and managed and state in ("existing",
                                                      "placeholder"):
            # managed 实例校正回表坐标/yaw（见函数注释）
            try:
                actor.set_actor_location_and_rotation(
                    unreal.Vector(*location),
                    unreal.Rotator(pitch=0.0, yaw=float(yaw), roll=0.0),
                    False, True)
            except Exception as exc:  # noqa: BLE001
                unreal.log_warning(LOG + "%s 校正位置失败: %s"
                                   % (label, exc))
        if actor is not None and state != "placeholder":
            # 真类（或带 id 属性的蓝图子类）才写属性；站位上是无此
            # 属性的手工 Actor 只警告不硬写（同净水器口径）。
            try:
                actor.get_editor_property(id_prop)
            except Exception:  # noqa: BLE001 - 无此属性按非真类处理
                unreal.log_warning(
                    LOG + "%s 站位上是 %s、无 %s 属性，不是 "
                    "%s 本体：请删掉手工 Actor 后重跑"
                    "本脚本，或手工摆真类并填 %s=%s"
                    % (label, _actor_class_name(actor), id_prop,
                       class_name, id_prop, facility_id))
            else:
                # Id 是存档对号标记，填错/重复读档串台：回读校验。
                _try_set_and_verify(actor, id_prop,
                                    unreal.Name(facility_id), label)
                _try_set_property(actor, "interact_range",
                                  float(interact_range), label)
                # 设施专属预置属性（如蜂箱 b_initial_colony）：
                # 同表重写校正漂移，口径同 id/interact_range
                for prop_name, prop_value in (extra_props or {}).items():
                    _try_set_property(actor, prop_name, prop_value, label)
        log("%s %s %s=%s @ (%.0f, %.0f, %.0f) yaw=%.0f（%s）"
            % (noun, label, id_name, facility_id, location[0],
               location[1], location[2], yaw,
               "占位标记，待真类替换" if state == "placeholder"
               else "摆放失败" if actor is None
               else "真类就位"))


def _place_root_cellars():
    """幂等摆放营地地窖×1（口径见 ROOT_CELLAR_PLACEMENTS 注释）。"""
    _place_id_facility(
        ROOT_CELLAR_CLASS_PATH, ROOT_CELLAR_PLACEMENTS,
        "LD_RootCellar_", "LD_RootCellar", "cellar_id", "CellarId",
        "地窖", "ALDRootCellar", ROOT_CELLAR_INTERACT_RANGE,
        "标记不能存取/保鲜")


def _place_ferment_barrels():
    """幂等摆放营地发酵桶×1（口径见 FERMENT_BARREL_PLACEMENTS 注释）。"""
    _place_id_facility(
        FERMENT_BARREL_CLASS_PATH, FERMENT_BARREL_PLACEMENTS,
        "LD_FermentBarrel_", "LD_FermentBarrel", "barrel_id", "BarrelId",
        "发酵桶", "ALDFermentBarrel", FERMENT_BARREL_INTERACT_RANGE,
        "标记不能投料/发酵")


def _place_solar_panels():
    """幂等摆放营地太阳能板×1（口径见 SOLAR_PANEL_PLACEMENTS 注释）。"""
    _place_id_facility(
        SOLAR_PANEL_CLASS_PATH, SOLAR_PANEL_PLACEMENTS,
        "LD_SolarPanel_", "LD_SolarPanel", "solar_id", "SolarId",
        "太阳能板", "ALDSolarPanel", SOLAR_PANEL_INTERACT_RANGE,
        "标记不能发电并网")


def _place_beehives():
    """幂等摆放营地蜂箱×1（口径见 BEEHIVE_PLACEMENTS 注释）。"""
    _place_id_facility(
        BEEHIVE_CLASS_PATH, BEEHIVE_PLACEMENTS,
        "LD_Beehive_", "LD_Beehive", "hive_id", "HiveId",
        "蜂箱", "ALDBeehive", BEEHIVE_INTERACT_RANGE,
        "标记不能产蜜/收获",
        extra_props={"b_initial_colony": True})


def _place_candle_stands():
    """幂等摆放营地烛台×2（口径见 CANDLE_STAND_PLACEMENTS 注释）。"""
    _place_id_facility(
        CANDLE_STAND_CLASS_PATH, CANDLE_STAND_PLACEMENTS,
        "LD_CandleStand_", "LD_CandleStand", "stand_id", "StandId",
        "烛台", "ALDCandleStand", CANDLE_STAND_INTERACT_RANGE,
        "标记不能点燃/照明",
        extra_props={
            "initial_fuel_blocks": CANDLE_STAND_INITIAL_FUEL_BLOCKS,
            # 安全默认：预置少量蜡但不点燃，未点燃吸引加成
            # 恒 0 不引怪（见摆放表注释）
            "b_initial_lit": False,
        })


def _place_tanning_racks():
    """幂等摆放营地鞣皮架×1（口径见 TANNING_RACK_PLACEMENTS 注释）。"""
    _place_id_facility(
        TANNING_RACK_CLASS_PATH, TANNING_RACK_PLACEMENTS,
        "LD_TanningRack_", "LD_TanningRack", "rack_id", "RackId",
        "鞣皮架", "ALDTanningRack", TANNING_RACK_INTERACT_RANGE,
        "标记不能投料/鞣制")


def _place_wind_turbines():
    """幂等摆放营地风力发电机×1（口径见 WIND_TURBINE_PLACEMENTS 注释）。"""
    _place_id_facility(
        WIND_TURBINE_CLASS_PATH, WIND_TURBINE_PLACEMENTS,
        "LD_WindTurbine_", "LD_WindTurbine", "turbine_id", "TurbineId",
        "风力发电机", "ALDWindTurbine", WIND_TURBINE_INTERACT_RANGE,
        "标记不能发电并网",
        extra_props={"b_initial_power_enabled": True})


def _place_kilns():
    """幂等摆放营地土窑×1（口径见 KILN_PLACEMENTS 注释）。"""
    _place_id_facility(
        KILN_CLASS_PATH, KILN_PLACEMENTS,
        "LD_Kiln_", "LD_Kiln", "kiln_id", "KilnId",
        "土窑", "ALDKiln", KILN_INTERACT_RANGE,
        "标记不能烧炭")


def _place_smokehouses():
    """幂等摆放营地熏肉架×1（口径见 SMOKEHOUSE_PLACEMENTS 注释）。"""
    _place_id_facility(
        SMOKEHOUSE_CLASS_PATH, SMOKEHOUSE_PLACEMENTS,
        "LD_Smokehouse_", "LD_Smokehouse", "smokehouse_id", "SmokehouseId",
        "熏肉架", "ALDSmokehouse", SMOKEHOUSE_INTERACT_RANGE,
        "标记不能熏制")


def _place_looms():
    """幂等摆放营地织布机×1（口径见 LOOM_PLACEMENTS 注释）。"""
    _place_id_facility(
        LOOM_CLASS_PATH, LOOM_PLACEMENTS,
        "LD_Loom_", "LD_Loom", "loom_id", "LoomId",
        "织布机", "ALDLoom", LOOM_INTERACT_RANGE,
        "标记不能织布")


def _place_fish_traps():
    """幂等摆放河湾捕鱼笼×1（口径见 FISH_TRAP_PLACEMENTS 注释）。"""
    _place_id_facility(
        FISH_TRAP_CLASS_PATH, FISH_TRAP_PLACEMENTS,
        "LD_FishTrap_", "LD_FishTrap", "trap_id", "TrapId",
        "捕鱼笼", "ALDFishTrap", FISH_TRAP_INTERACT_RANGE,
        "标记不能投饵捕鱼", folder="LD/Zones/River")


def _place_salt_pans():
    """幂等摆放营地制盐盘×1（口径见 SALT_PAN_PLACEMENTS 注释）。"""
    _place_id_facility(
        SALT_PAN_CLASS_PATH, SALT_PAN_PLACEMENTS,
        "LD_SaltPan_", "LD_SaltPan", "salt_pan_id", "SaltPanId",
        "制盐盘", "ALDSaltPan", SALT_PAN_INTERACT_RANGE,
        "标记不能晒盐")


def _place_water_tanks():
    """幂等摆放营地储水罐×1（口径见 WATER_TANK_PLACEMENTS 注释）。"""
    _place_id_facility(
        WATER_TANK_CLASS_PATH, WATER_TANK_PLACEMENTS,
        "LD_WaterTank_", "LD_WaterTank", "tank_id", "TankId",
        "储水罐", "ALDWaterTank", WATER_TANK_INTERACT_RANGE,
        "标记不能存取净水",
        extra_props={
            "initial_water_units": WATER_TANK_INITIAL_WATER_UNITS,
        })


def _place_cheese_presses():
    """幂等摆放营地奶酪压制架×1（口径见 CHEESE_PRESS_PLACEMENTS 注释）。"""
    _place_id_facility(
        CHEESE_PRESS_CLASS_PATH, CHEESE_PRESS_PLACEMENTS,
        "LD_CheesePress_", "LD_CheesePress", "cheese_press_id", "CheesePressId",
        "奶酪压制架", "ALDCheesePress", CHEESE_PRESS_INTERACT_RANGE,
        "标记不能压酪")


def _place_glassworks():
    """幂等摆放营地玻璃工坊×1（口径见 GLASSWORKS_PLACEMENTS 注释）。"""
    _place_id_facility(
        GLASSWORKS_CLASS_PATH, GLASSWORKS_PLACEMENTS,
        "LD_Glassworks_", "LD_Glassworks", "glassworks_id", "GlassworksId",
        "玻璃工坊", "ALDGlassworks", GLASSWORKS_INTERACT_RANGE,
        "标记不能烧玻璃罐")


def _place_scarecrows():
    """幂等摆放营地外围稻草人诱饵×1（口径见 SCARECROW_PLACEMENTS 注释）。"""
    _place_id_facility(
        SCARECROW_CLASS_PATH, SCARECROW_PLACEMENTS,
        "LD_Scarecrow_", "LD_Scarecrow", "scarecrow_id", "ScarecrowId",
        "稻草人诱饵", "ALDScarecrow", SCARECROW_INTERACT_RANGE,
        "标记不能引怪")



def _place_mills():
    """幂等摆放营地石磨磨坊×1（口径见 MILL_PLACEMENTS 注释）。"""
    _place_id_facility(
        MILL_CLASS_PATH, MILL_PLACEMENTS,
        "LD_Mill_", "LD_Mill", "mill_id", "MillId",
        "石磨磨坊", "ALDMill", MILL_INTERACT_RANGE,
        "标记不能磨粉")


def _place_oil_presses():
    """幂等摆放营地榨油坊×1（口径见 OIL_PRESS_PLACEMENTS 注释）。"""
    _place_id_facility(
        OIL_PRESS_CLASS_PATH, OIL_PRESS_PLACEMENTS,
        "LD_OilPress_", "LD_OilPress", "oil_press_id", "OilPressId",
        "榨油坊", "ALDOilPress", OIL_PRESS_INTERACT_RANGE,
        "标记不能榨油")


def _place_potteries():
    """幂等摆放营地陶器坊×1（口径见 POTTERY_PLACEMENTS 注释）。"""
    _place_id_facility(
        POTTERY_CLASS_PATH, POTTERY_PLACEMENTS,
        "LD_Pottery_", "LD_Pottery", "pottery_id", "PotteryId",
        "陶器坊", "ALDPottery", POTTERY_INTERACT_RANGE,
        "标记不能烧陶罐")


def _place_clay_pots():
    """幂等摆放营地陶罐容器×1（口径见 CLAY_POT_PLACEMENTS 注释）。"""
    _place_id_facility(
        CLAY_POT_CLASS_PATH, CLAY_POT_PLACEMENTS,
        "LD_ClayPot_", "LD_ClayPot", "clay_pot_id", "ClayPotId",
        "陶罐", "ALDClayPot", CLAY_POT_INTERACT_RANGE,
        "标记不能腌制/储水")


def _place_silkworm_racks():
    """幂等摆放营地蚕架×1（口径见 SILKWORM_RACK_PLACEMENTS 注释）。"""
    _place_id_facility(
        SILKWORM_RACK_CLASS_PATH, SILKWORM_RACK_PLACEMENTS,
        "LD_SilkwormRack_", "LD_SilkwormRack", "rack_id", "RackId",
        "蚕架", "ALDSilkwormRack", SILKWORM_RACK_INTERACT_RANGE,
        "标记不能养蚕")


def _place_dye_vats():
    """幂等摆放营地染坊×1（口径见 DYE_VAT_PLACEMENTS 注释）。"""
    _place_id_facility(
        DYE_VAT_CLASS_PATH, DYE_VAT_PLACEMENTS,
        "LD_DyeVat_", "LD_DyeVat", "dye_vat_id", "DyeVatId",
        "染坊", "ALDDyeVat", DYE_VAT_INTERACT_RANGE,
        "标记不能染色")


def _place_stills():
    """幂等摆放营地蒸馏器×1（口径见 STILL_PLACEMENTS 注释）。"""
    _place_id_facility(
        STILL_CLASS_PATH, STILL_PLACEMENTS,
        "LD_Still_", "LD_Still", "still_id", "StillId",
        "蒸馏器", "ALDStill", STILL_INTERACT_RANGE,
        "标记不能蒸馏")


def _place_battery_banks():
    """幂等摆放营地蓄电池组×1（口径见 BATTERY_BANK_PLACEMENTS 注释）。"""
    _place_id_facility(
        BATTERY_BANK_CLASS_PATH, BATTERY_BANK_PLACEMENTS,
        "LD_BatteryBank_", "LD_BatteryBank", "battery_id", "BatteryId",
        "蓄电池组", "ALDBatteryBank", BATTERY_BANK_INTERACT_RANGE,
        "标记不能蓄电/供电")


def _place_defense_traps():
    """
    幂等摆放营地防御陷阱：尖刺×4 + 绊索×2（选点/TrapId/
    AlarmId/一次性口径见 SPIKE_TRAP_PLACEMENTS /
    TRIPWIRE_ALARM_PLACEMENTS 注释）。已存在的只补 tag/文件夹
    并按表重写 id 与预置项校正漂移，不挪位置、不动伤害/冷却
    调参（手工挪过的陷阱位置保留；预置被手改会写回表值，
    理由见表头）。真类探不到先摆占位标记，编译后重跑自动
    替换；标记阶段不能扎伤/报警、存档也无此陷阱（校验脚本
    对此 FAIL）。
    """
    spike_cls = try_load_class(SPIKE_TRAP_CLASS_PATH)
    if spike_cls is None:
        unreal.log_warning(LOG + "ALDSpikeTrap 类探不到（C++ 未编译？），"
                           "尖刺陷阱先摆/保留占位标记；标记不能扎伤，"
                           "编译后重跑本脚本自动替换为真类")
    for trap_id, location in SPIKE_TRAP_PLACEMENTS:
        label = "LD_SpikeTrap_" + trap_id
        actor, state = ensure_actor(
            spike_cls, unreal.Vector(*location), label,
            ["LD_SpikeTrap", label], "LD/Camp/Defense",
            unique_tags=[label])
        if actor is not None and state != "placeholder":
            # 真类（或带 trap_id 属性的蓝图子类）才写属性；站位上是
            # 无此属性的手工 Actor 只警告不硬写（同收集器口径）。
            try:
                actor.get_editor_property("trap_id")
            except Exception:  # noqa: BLE001 - 无此属性按非真类处理
                unreal.log_warning(
                    LOG + "%s 站位上是 %s、无 trap_id 属性，不是 "
                    "ALDSpikeTrap 本体：请删掉手工 Actor 后重跑本脚本，"
                    "或手工摆真类并填 trap_id=%s"
                    % (label, _actor_class_name(actor), trap_id))
            else:
                # TrapId 是存档对号标记，填错/重复读档串座：回读校验。
                _try_set_and_verify(actor, "trap_id",
                                    unreal.Name(trap_id), label)
                # float 只容错写不回读校验（同收集器口径）；耐久不写，
                # 满耐久走 C++ 构造默认、读档以存档为准。
                _try_set_property(actor, "interact_range",
                                  float(SPIKE_TRAP_INTERACT_RANGE), label)
        log("尖刺陷阱 %s TrapId=%s @ (%.0f, %.0f, %.0f)（%s）"
            % (label, trap_id, location[0], location[1], location[2],
               "占位标记，待真类替换" if state == "placeholder"
               else "摆放失败" if actor is None
               else "真类就位"))
    alarm_cls = try_load_class(TRIPWIRE_ALARM_CLASS_PATH)
    if alarm_cls is None:
        unreal.log_warning(LOG + "ALDTripwireAlarm 类探不到（C++ 未编译？），"
                           "绊索警报先摆/保留占位标记；标记不能报警，"
                           "编译后重跑本脚本自动替换为真类")
    for alarm_id, location, yaw, one_shot, location_label in \
            TRIPWIRE_ALARM_PLACEMENTS:
        label = "LD_TripwireAlarm_" + alarm_id
        actor, state = ensure_actor(
            alarm_cls, unreal.Vector(*location), label,
            ["LD_TripwireAlarm", label], "LD/Camp/Defense",
            yaw=yaw, unique_tags=[label])
        if actor is not None and state != "placeholder":
            try:
                actor.get_editor_property("alarm_id")
            except Exception:  # noqa: BLE001 - 无此属性按非真类处理
                unreal.log_warning(
                    LOG + "%s 站位上是 %s、无 alarm_id 属性，不是 "
                    "ALDTripwireAlarm 本体：请删掉手工 Actor 后重跑"
                    "本脚本，或手工摆真类并填 alarm_id=%s"
                    % (label, _actor_class_name(actor), alarm_id))
            else:
                # AlarmId 是存档对号标记，填错/重复读档串道：回读校验。
                _try_set_and_verify(actor, "alarm_id",
                                    unreal.Name(alarm_id), label)
                _try_set_and_verify(actor, "b_one_shot",
                                    bool(one_shot), label)
                _try_set_property(actor, "interact_range",
                                  float(TRIPWIRE_ALARM_INTERACT_RANGE),
                                  label)
                # LocationLabel 是 FText：先按 str 写，失败再试
                # unreal.Text 包装（同章节触发器文案口径），都失败
                # 只警告不中断（Toast 未接时不影响报警本体）。
                try:
                    actor.set_editor_property("location_label",
                                              location_label)
                except Exception:  # noqa: BLE001
                    text_cls = getattr(unreal, "Text", None)
                    if text_cls is None or not _try_set_property(
                            actor, "location_label",
                            text_cls(location_label), label):
                        unreal.log_warning(
                            LOG + "%s 位置名设置失败，请在细节面板"
                            "手动填 LocationLabel: %s"
                            % (label, location_label))
        log("绊索警报 %s AlarmId=%s @ (%.0f, %.0f, %.0f) yaw=%.0f（%s）"
            % (label, alarm_id, location[0], location[1], location[2],
               yaw,
               "占位标记，待真类替换" if state == "placeholder"
               else "摆放失败" if actor is None
               else "真类就位，一次性" if one_shot
               else "真类就位，冷却自动恢复"))


def _set_counted(obj, prop, value, label, counters):
    """
    容错写属性并计数（counters=[成功数, 失败属性名列表]）：属性名在
    UE5.5 Python 不存在/类型不符只警告并记入失败清单，汇总时如实
    报「成功 N/共 M、失败属性 [...]」，不假成功、不中断其余属性。
    """
    try:
        obj.set_editor_property(prop, value)
    except Exception as exc:  # noqa: BLE001 - 属性名版本差异兜底
        counters[1].append(prop)
        unreal.log_warning(LOG + "%s 属性 %s 设置失败（保持现值，"
                           "属性名待编辑器确认）: %s" % (label, prop, exc))
        return False
    counters[0] += 1
    return True


def _apply_post_process_settings(ppv):
    """把 POST_PROCESS_SETTINGS 写进后处理体积（我方摆放才调用）。"""
    counters = [0, []]
    # Unbound 全局罩全图（不靠盒体范围）、Priority 1 压过默认体积、
    # BlendWeight 1 全量生效；enabled 显式开防被关掉后调色消失。
    for prop, value in (("unbound", True), ("priority", 1.0),
                        ("blend_weight", 1.0), ("enabled", True)):
        _set_counted(ppv, prop, value, POST_PROCESS_LABEL, counters)
    try:
        settings = ppv.get_editor_property("settings")
    except Exception as exc:  # noqa: BLE001 - 读不到结构体整表写不了
        unreal.log_error(LOG + "%s 读取 settings 结构体失败，后期调色"
                         "未落地（请在细节面板手动设饱和 0.70 等）: %s"
                         % (POST_PROCESS_LABEL, exc))
        return counters
    for prop, value in POST_PROCESS_SETTINGS:
        if isinstance(value, tuple):
            # scene_color_tint 是 FLinearColor，其余调色量是 FVector4
            if prop == "scene_color_tint":
                value = unreal.LinearColor(*value)
            else:
                value = unreal.Vector4(*value)
        _set_counted(settings, prop, value, POST_PROCESS_LABEL, counters)
    # FPostProcessSettings 是结构体拷贝，改完必须写回 Actor 才生效
    _set_counted(ppv, "settings", settings, POST_PROCESS_LABEL, counters)
    total = counters[0] + len(counters[1])
    if counters[1]:
        unreal.log_warning(
            LOG + "%s 后期属性写入 %d/%d，失败 %s（失败项保持现值，"
            "请在细节面板核对/手动补；饱和 0.70 是否生效看 PIE 画面）"
            % (POST_PROCESS_LABEL, counters[0], total, counters[1]))
    else:
        log("%s 后期属性写入 %d/%d：饱和 0.70/对比 1.05/暗角 0.25/"
            "Bloom 0.30/颗粒关/色温 6000K 灰黄罩（默认档可见）"
            % (POST_PROCESS_LABEL, counters[0], total))
    return counters


def _apply_dust_fog_settings(fog):
    """把 DUST_FOG_SETTINGS 写进高度雾组件（我方摆放才调用）。"""
    counters = [0, []]
    comp_cls = getattr(unreal, "ExponentialHeightFogComponent", None)
    comp = None
    if comp_cls is not None:
        try:
            comp = fog.get_component_by_class(comp_cls)
        except Exception as exc:  # noqa: BLE001
            unreal.log_warning(LOG + "%s 取雾组件失败: %s"
                               % (DUST_FOG_LABEL, exc))
    if comp is None:
        unreal.log_error(LOG + "%s 拿不到 ExponentialHeightFogComponent，"
                         "尘霾数值未落地（雾仍是现值）" % DUST_FOG_LABEL)
        counters[1].append("<component>")
        return counters
    for prop, value in DUST_FOG_SETTINGS:
        if isinstance(value, tuple):
            if prop == "volumetric_fog_albedo":
                value = unreal.Color(*value)
            else:
                value = unreal.LinearColor(*value)
        _set_counted(comp, prop, value, DUST_FOG_LABEL, counters)
    total = counters[0] + len(counters[1])
    if counters[1]:
        unreal.log_warning(
            LOG + "%s 尘霾属性写入 %d/%d，失败 %s（失败项保持现值，"
            "请在细节面板核对/手动补）"
            % (DUST_FOG_LABEL, counters[0], total, counters[1]))
    else:
        log("%s 尘霾属性写入 %d/%d：密度 0.0040/高度衰减 0.18/"
            "灰黄内散射 (0.48,0.44,0.35)/体积雾开（流畅档 cvar 关）"
            % (DUST_FOG_LABEL, counters[0], total))
    return counters


def _pick_atmosphere_actor(candidates, managed_tag, label):
    """
    从同类 Actor 里挑复用对象：我方 managed tag 优先，其次同 label，
    再其次第一个。返回 (actor 或 None, 是否我方 managed)。
    """
    for actor in candidates:
        if managed_tag in _actor_tags(actor):
            return actor, True
    for actor in candidates:
        if _actor_label(actor) == label:
            return actor, False
    if candidates:
        return candidates[0], False
    return None, False


def place_atmosphere_actors():
    """
    幂等摆放/配置末世后期+尘霾（新建与补齐已有两条路径共用）：
    Unbound PostProcessVolume 全局压饱和/灰黄 + ExponentialHeightFog
    灰黄尘霾，默认均衡档打开就能看出来。已有同类 Actor 复用不重复
    摆；数值覆盖策略靠 managed tag 区分（见 ATMOSPHERE 常量注释：
    我方摆放重跑按表校正，非我方保留现值不覆盖、旧版裸雾 HeightFog
    认领配置）。属性写入逐项计数，失败如实报不假成功。
    """
    # --- 全局后处理体积×1 ---
    ppvs = _find_actors_by_class_name("PostProcessVolume")
    if len(ppvs) > 1:
        unreal.log_warning(
            LOG + "关卡里有 %d 个 PostProcessVolume %s：多体积按 "
            "Priority 叠加调色，请手工只留一个全局体积（本脚本不"
            "自动删）" % (len(ppvs), [_actor_label(a) for a in ppvs]))
    ppv, ppv_managed = _pick_atmosphere_actor(
        ppvs, POST_PROCESS_TAG, POST_PROCESS_LABEL)
    if ppv is None:
        ppv = spawn(unreal.PostProcessVolume, unreal.Vector(0, 0, 300),
                    label=POST_PROCESS_LABEL)
        if ppv is None:
            unreal.log_error(LOG + "后处理体积摆放失败，全局压饱和/"
                             "灰黄未落地，请手工摆 PostProcessVolume "
                             "并设 Unbound+饱和 0.70")
        else:
            apply_tags_and_folder(ppv, [POST_PROCESS_TAG],
                                  ATMOSPHERE_FOLDER)
            log("已摆放全局后处理体积 %s（Unbound）" % POST_PROCESS_LABEL)
            _apply_post_process_settings(ppv)
    elif ppv_managed:
        apply_tags_and_folder(ppv, [POST_PROCESS_TAG], ATMOSPHERE_FOLDER)
        log("后处理体积已存在（我方摆放 %s），按数值表校正"
            % _actor_label(ppv))
        _apply_post_process_settings(ppv)
    else:
        # 非我方（营地生成脚本/手工）：保留现值不覆盖、不补 managed
        # tag；只查 Unbound 是否成立，不成立全局调色罩不住全图。
        log("后处理体积已存在（非我方摆放 %s），复用不重复摆、数值"
            "保留不覆盖；想改走脚本数值表请删掉它重跑本脚本"
            % _actor_label(ppv))
        try:
            if not ppv.get_editor_property("unbound"):
                unreal.log_warning(
                    LOG + "%s 不是 Unbound：全局压饱和/灰黄只在盒内"
                    "生效、盒外仍鲜艳；确认是局部调色意图，或在细节"
                    "面板勾 Unbound" % _actor_label(ppv))
        except Exception:  # noqa: BLE001 - 读不到只跳过检查
            pass

    # --- 尘霾高度雾×1 ---
    fogs = _find_actors_by_class_name("ExponentialHeightFog")
    if len(fogs) > 1:
        unreal.log_warning(
            LOG + "关卡里有 %d 个 ExponentialHeightFog %s：多雾叠加"
            "会变浓，请手工只留一个（本脚本不自动删）"
            % (len(fogs), [_actor_label(a) for a in fogs]))
    fog, fog_managed = _pick_atmosphere_actor(
        fogs, DUST_FOG_TAG, DUST_FOG_LABEL)
    if fog is not None and not fog_managed \
            and _actor_label(fog) == LEGACY_FOG_LABEL:
        # 旧版新建 L_Main 直摆的裸雾（无配置）：认领为我方摆放并
        # 按表配置（手调过的请先改 label，见常量注释）。
        try:
            fog.set_actor_label(DUST_FOG_LABEL)
        except Exception as exc:  # noqa: BLE001 - 改名失败靠 tag 认领
            unreal.log_warning(LOG + "旧裸雾 HeightFog 改名失败"
                               "（靠 tag 认领）: %s" % exc)
        fog_managed = True
        log("认领旧版裸雾 HeightFog 为尘霾雾 %s，按数值表配置"
            % DUST_FOG_LABEL)
    if fog is None:
        fog = spawn(unreal.ExponentialHeightFog, unreal.Vector(0, 0, 0),
                    label=DUST_FOG_LABEL)
        if fog is None:
            unreal.log_error(LOG + "尘霾雾摆放失败，请手工摆 "
                             "ExponentialHeightFog 并设密度 0.0040/"
                             "灰黄内散射色")
        else:
            apply_tags_and_folder(fog, [DUST_FOG_TAG], ATMOSPHERE_FOLDER)
            log("已摆放尘霾雾 %s" % DUST_FOG_LABEL)
            _apply_dust_fog_settings(fog)
    elif fog_managed:
        apply_tags_and_folder(fog, [DUST_FOG_TAG], ATMOSPHERE_FOLDER)
        log("尘霾雾已存在（我方摆放 %s），按数值表校正"
            % _actor_label(fog))
        _apply_dust_fog_settings(fog)
    else:
        log("高度雾已存在（非我方摆放 %s），复用不重复摆、数值保留"
            "不覆盖；想改走脚本数值表请删掉它重跑本脚本"
            % _actor_label(fog))


def place_story_actors():
    """
    幂等摆放剧情/据点 Actor（新建关卡与补齐已有关系共用）：
    刷怪导演×1（已有真类认领不重复摆）、终局触发器×1、七区据点×7
    （含波次/预置配置写入）、预置区盒内预置感染者按缺口补齐
    （医院目标 3 只/沉陷街区目标 2 只）、章节推进触发器×5
    （TargetChapter 2~6）、CH4 冷库抗体抉择触发器×1、八区到达
    触发器×8（LocationTag=八大区域 Id，任务 Reach 目标调用方）、
    营地篝火点×1、营地工作台×1（篝火东南侧，站标记 Workbench）、
    核心五 NPC 本体×5（真类探不到先摆占位标记）、
    营地菜园种植地块×6（PlotId=Plot_Camp_01..06，存档对号）、
    河湾钓点×2、营地雨水收集器×2（CollectorId=Rain_Camp_01/02，
    存档对号）、营地摩托车×1（MotorcycleId=Motorcycle_Camp_01，
    存档对号）、工厂辐射区×1（强度 2）、搜刮点×8（PointId
    存档 v20 对号）、空投事件×1（恰好一个、不进存档）。
    重复跑只补缺失项；已存在的只补 tag/ZoneId/波次配置/触发器
    属性/npc_id/plot_id 与开局预置，不挪位置。
    导演/章节/抗体/到达/NPC/预置感染者/种植地块/工作台真类探不到时先摆同 label/tag
    占位标记，类可用后重跑自动替换（ensure_actor 机制，与终局/
    据点/篝火一致）。
    """
    # --- 刷怪导演×1（波次五区注册封口靠它，见 _place_spawn_director） ---
    _place_spawn_director()

    # --- CH6 终局触发器（ZONE_CORE 观测站深处） ---
    finale_cls = try_load_class("/Script/LastDawn.LDFinaleTrigger")
    finale, _state = ensure_actor(
        finale_cls, unreal.Vector(*FINALE_LOCATION), FINALE_LABEL,
        ["LD_FinaleTrigger"], "LD/Story",
        unique_tags=["LD_FinaleTrigger"])
    if finale is not None and finale_cls is not None:
        # 触发半径与章节门槛保持 C++ 默认（300cm / 0 不设门槛），
        # 显式写一遍防蓝图/CDO 被改偏后无人察觉；属性名走容错。
        for prop, value in (("trigger_radius", 300.0),
                            ("required_chapter", 0)):
            try:
                finale.set_editor_property(prop, value)
            except Exception as exc:  # noqa: BLE001
                unreal.log_warning(LOG + "终局触发器 %s 设置失败"
                                   "（C++ 默认值不变）: %s" % (prop, exc))

    # --- 七区清剿据点（ZoneId 与 Story §2 / MarkZoneCleared 白名单一致） ---
    # 波次/预置配置按 STRONGHOLD_WAVE_CONFIG 写入（数值理由、手机
    # 同屏预算与未刷满 Expected 的清剿风险见该表注释）：新摆的要填，
    # 已存在的每次重跑重写校正漂移（防手工改偏后波次区变预置口径
    # 空盒不可清剿、或 Expected 被改大永不封口）。
    stronghold_cls = try_load_class("/Script/LastDawn.LDZoneStronghold")
    for zone_id, zone_name, location in STRONGHOLD_PLACEMENTS:
        label = "LD_Stronghold_" + zone_id
        actor, _state = ensure_actor(
            stronghold_cls, unreal.Vector(*location), label,
            ["LD_ZoneStronghold", zone_id, "LD_Stronghold_" + zone_id],
            "LD/Zones", unique_tags=["LD_Stronghold_" + zone_id])
        auto_seal, expected_count = STRONGHOLD_WAVE_CONFIG[zone_id]
        if actor is not None and stronghold_cls is not None \
                and _state != "placeholder":
            # ZoneId 是清剿计数的唯一依据：新摆的要填，已存在的也要
            # 校正（防手工改错后 MarkZoneCleared 被拒、zones_cleared 不涨）。
            _try_set_and_verify(actor, "zone_id", unreal.Name(zone_id), label)
            _try_set_and_verify(actor, "b_auto_seal_on_begin_play",
                                bool(auto_seal), label)
            _try_set_and_verify(actor, "expected_infected_count",
                                int(expected_count), label)
        log("据点 %s %s @ (%.0f, %.0f, %.0f) %s"
            % (zone_id, zone_name, location[0], location[1], location[2],
               "预置怪口径（自动封口）" if auto_seal
               else "波次口径 Expected=%d" % expected_count))
    # 据点感染者来源：盒内预置感染者 BeginPlay 自动收集（计入波次
    # 配额）；SpawnDirector 运行时刷怪只注册进未封口波次据点
    # （bAutoSealOnBeginPlay=false 且 ExpectedInfectedCount>0 且刷怪点
    # 落在抑制半径内），达额自动封口截断补员；预置怪据点不注册环境
    # 怪防无限补员。波次未刷满 Expected 时不封口、杀完预置怪也不
    # 清剿，及空盒预置区硬性不可清剿等风险见 STRONGHOLD_WAVE_CONFIG
    # 表头注释。未编译/未在编辑器验证。

    # --- 预置区盒内预置感染者补缺（医院 3 只/沉陷街区 2 只目标） ---
    # 只补缺口不重复计数：LD_Camp01 沉陷街区已有 2 只时 0 新增，
    # L_Main 骨架两区皆空时补满（见 _place_preplaced_infected）。
    _place_preplaced_infected()

    # --- 章节推进触发器×5（TargetChapter 2~6，Story.md §3.1） ---
    # 真类探不到（C++ 未编译）时 ensure_actor 先摆同 label/唯一 tag 的
    # TargetPoint 占位标记（带 LD_PlaceholderMarker），类可用后重跑
    # 自动替换为真类；已存在的真类只校正属性、不挪位置。
    chapter_cls = try_load_class("/Script/LastDawn.LDChapterTrigger")
    for target_chapter, location, description in CHAPTER_TRIGGER_PLACEMENTS:
        label = "LD_ChapterTrigger_CH%d" % target_chapter
        actor, _state = ensure_actor(
            chapter_cls, unreal.Vector(*location), label,
            ["LD_ChapterTrigger", label], "LD/Story",
            unique_tags=[label])
        if actor is not None \
                and _actor_class_name(actor) == "LDChapterTrigger":
            # 显式写目标章与前置文案：新摆的要填，已存在的校正防手工
            # 改偏（脚本摆放表为准）；属性名走容错，失败只警告。
            # BoxExtent 保持 C++ 默认半长 300/300/200，不在此改。
            _try_set_property(actor, "target_chapter",
                              int(target_chapter), label)
            # PrerequisiteDescription 是 FText：先按 str 写，失败再试
            # unreal.Text 包装（版本差异），都失败只警告不中断。
            try:
                actor.set_editor_property("prerequisite_description",
                                          description)
            except Exception:  # noqa: BLE001
                text_cls = getattr(unreal, "Text", None)
                if text_cls is None or not _try_set_property(
                        actor, "prerequisite_description",
                        text_cls(description), label):
                    unreal.log_warning(
                        LOG + "%s 前置文案设置失败，请在细节面板手动填: %s"
                        % (label, description))
        log("章节触发器 %s TargetChapter=%d @ (%.0f, %.0f, %.0f)"
            % (label, target_chapter,
               location[0], location[1], location[2]))

    # --- CH4 冷库抗体抉择触发器×1（静默医院据点内冷库点位） ---
    # 占位/替换机制同上。RequiredChapter 保持 0 不设门槛防软锁
    # （与 LDAntibodyTrigger.h 一致，理由见 ANTIBODY_LOCATION 注释），
    # 显式写 0 防 CDO/实例被改偏后章节推不到 CH4、面板永不弹；
    # 编辑器验证章节推进后要设 4，须同步改这里与摆放表注释。
    antibody_cls = try_load_class("/Script/LastDawn.LDAntibodyTrigger")
    antibody, _state = ensure_actor(
        antibody_cls, unreal.Vector(*ANTIBODY_LOCATION), ANTIBODY_LABEL,
        ["LD_AntibodyTrigger", ANTIBODY_LABEL], "LD/Story",
        unique_tags=[ANTIBODY_LABEL])
    if antibody is not None \
            and _actor_class_name(antibody) == "LDAntibodyTrigger":
        _try_set_property(antibody, "trigger_radius", 300.0, ANTIBODY_LABEL)
        _try_set_property(antibody, "required_chapter", 0, ANTIBODY_LABEL)
    log("抗体抉择触发器 %s @ (%.0f, %.0f, %.0f) RequiredChapter=0（防软锁）"
        % (ANTIBODY_LABEL, ANTIBODY_LOCATION[0], ANTIBODY_LOCATION[1],
           ANTIBODY_LOCATION[2]))

    # --- 八区到达触发器×8（任务 Reach 目标调用方，NotifyReached） ---
    # 占位/替换机制同上。唯一 tag 用 label 本身（LD_ReachTrigger_ZONE_X）：
    # 不能拿区域 Id 当唯一 tag 查存量——七区据点也打了区域 Id tag，
    # 会误认据点为已摆放。LocationTag/bRepeatable 每次重跑重写校正
    # 漂移（LocationTag 填错该区 Reach 任务永不推进；bRepeatable 被
    # 改 true 会在区内重复刷任务更新广播）；BoxExtent 写与据点
    # Bounds 同值（走进据点盒=抵达该区，见 REACH_TRIGGER_PLACEMENTS
    # 注释），Vector 回读字符串格式易误报漂移，只容错写不回读校验。
    reach_cls = try_load_class(REACH_TRIGGER_CLASS_PATH)
    if reach_cls is None:
        unreal.log_warning(LOG + "ALDReachTrigger 类探不到（C++ 未编译？），"
                           "八区到达触发器先摆/保留占位标记；标记不会"
                           "上报任务到达，编译后重跑本脚本自动替换为真类")
    for zone_id, zone_name, location in REACH_TRIGGER_PLACEMENTS:
        label = "LD_ReachTrigger_" + zone_id
        actor, reach_state = ensure_actor(
            reach_cls, unreal.Vector(*location), label,
            ["LD_ReachTrigger", label], "LD/Zones/Reach",
            unique_tags=[label])
        if actor is not None \
                and _actor_class_name(actor) == "LDReachTrigger":
            _try_set_and_verify(actor, "location_tag",
                                unreal.Name(zone_id), label)
            _try_set_and_verify(actor, "b_repeatable", False, label)
            _try_set_property(actor, "box_extent",
                              unreal.Vector(*REACH_TRIGGER_BOX_EXTENT),
                              label)
        log("到达触发器 %s %s LocationTag=%s @ (%.0f, %.0f, %.0f)（%s）"
            % (label, zone_name, zone_id,
               location[0], location[1], location[2],
               "占位标记，待真类替换" if reach_state == "placeholder"
               else "摆放失败" if actor is None else "真类就位"))

    # --- 营地篝火点：探 ALDCampfire 类，有则摆真类，无则摆标记 ---
    campfire_cls = try_load_class(CAMPFIRE_CLASS_PATH)
    campfire, campfire_state = ensure_actor(
        campfire_cls, unreal.Vector(*CAMPFIRE_LOCATION), CAMPFIRE_LABEL,
        ["LD_Campfire"], "LD/Camp",
        unique_tags=["LD_Campfire"])
    if campfire_state == "placeholder":
        unreal.log_warning(LOG + "ALDCampfire 类探不到（C++ 未编译？），"
                           "篝火点先摆标记 " + CAMPFIRE_LABEL
                           + "；编译后重跑本脚本自动替换为真类")
    # 篝火陷落要通知终局触发器（SetCampfireFell）：两边都是真类时
    # 直接接引用，省蓝图手工拖；任一是占位标记则等替换后重跑再接。
    if campfire is not None and finale is not None \
            and _actor_class_name(campfire) == "LDCampfire" \
            and _actor_class_name(finale) == "LDFinaleTrigger":
        try:
            campfire.set_editor_property("finale_trigger", finale)
            log("篝火 FinaleTrigger 引用已接终局触发器")
        except Exception as exc:  # noqa: BLE001
            unreal.log_warning(LOG + "篝火 FinaleTrigger 引用接线失败，"
                               "请在细节面板手动拖: %s" % exc)

    # --- 营地工作台×1：探 ALDWorkbench 类，有则摆真类，无则摆标记 ---
    # 口径同篝火/菜园：ensure_actor 幂等（已存在不挪位、占位标记
    # 在真类可用后自动替换、手工 Actor 不动）；真类时按表重写
    # station_radius/interact_range 校正漂移（float 只容错写不回读
    # 校验，同菜园 initial_* 口径）。站类型保持 C++ 默认 Workbench
    # （普通台网格），不在此写枚举（Python 枚举名待编辑器确认，
    # 默认值即目标值）。标记/摆放失败时高级配方无站可登记，
    # log_error 明确报错不静默（校验脚本真类缺失 FAIL 见常量注释）。
    workbench_cls = try_load_class(WORKBENCH_CLASS_PATH)
    workbench, workbench_state = ensure_actor(
        workbench_cls, unreal.Vector(*WORKBENCH_LOCATION), WORKBENCH_LABEL,
        ["LD_Workbench", WORKBENCH_LABEL], "LD/Camp",
        yaw=WORKBENCH_YAW, unique_tags=[WORKBENCH_LABEL])
    if workbench_state == "placeholder":
        unreal.log_warning(LOG + "ALDWorkbench 类探不到（C++ 未编译？），"
                           "工作台先摆标记 " + WORKBENCH_LABEL
                           + "；标记不登记站标记、高级配方做不了，"
                           "编译后重跑本脚本自动替换为真类")
    elif workbench is None:
        unreal.log_error(LOG + "工作台摆放失败: " + WORKBENCH_LABEL
                         + "（高级配方将无工作台可登记，请手动摆 "
                         "ALDWorkbench 于篝火附近后重跑）")
    elif _actor_class_name(workbench) == "LDWorkbench":
        _try_set_property(workbench, "station_radius",
                          float(WORKBENCH_STATION_RADIUS), WORKBENCH_LABEL)
        _try_set_property(workbench, "interact_range",
                          float(WORKBENCH_INTERACT_RANGE), WORKBENCH_LABEL)
    else:
        unreal.log_warning(
            LOG + "%s 站位上是 %s、不是 ALDWorkbench 本体：请删掉手工 "
            "Actor 后重跑本脚本，或手工摆真类（站标记 Workbench）"
            % (WORKBENCH_LABEL, _actor_class_name(workbench)))
    log("工作台 %s @ (%.0f, %.0f, %.0f) yaw=%.0f（%s）"
        % (WORKBENCH_LABEL, WORKBENCH_LOCATION[0], WORKBENCH_LOCATION[1],
           WORKBENCH_LOCATION[2], WORKBENCH_YAW,
           "占位标记，待真类替换" if workbench_state == "placeholder"
           else "摆放失败" if workbench is None
           else "真类就位，站半径 %.0f" % WORKBENCH_STATION_RADIUS))

    # --- 营地床铺×1：探 ALDBedroll 类，有则摆真类，无则摆标记 ---
    # 口径同工作台：ensure_actor 幂等（已存在不挪位、占位标记
    # 在真类可用后自动替换、手工 Actor 不动）；睡眠调参保持
    # C++ 默认（危险半径 1800/恢复代价骨架值），不在此重写。
    # 标记/摆放失败时玩家无处睡觉，log_error 明确报错不静默。
    bedroll_cls = try_load_class(BEDROLL_CLASS_PATH)
    bedroll, bedroll_state = ensure_actor(
        bedroll_cls, unreal.Vector(*BEDROLL_LOCATION), BEDROLL_LABEL,
        ["LD_Bedroll", BEDROLL_LABEL], "LD/Camp",
        yaw=BEDROLL_YAW, unique_tags=[BEDROLL_LABEL])
    if bedroll_state == "placeholder":
        unreal.log_warning(LOG + "ALDBedroll 类探不到（C++ 未编译？），"
                           "床铺先摆标记 " + BEDROLL_LABEL
                           + "；标记不能睡觉，编译后重跑本脚本自动替换为真类")
    elif bedroll is None:
        unreal.log_error(LOG + "床铺摆放失败: " + BEDROLL_LABEL
                         + "（玩家将无处睡觉，请手动摆 ALDBedroll "
                         "于篝火附近后重跑）")
    elif _actor_class_name(bedroll) != "LDBedroll":
        unreal.log_warning(
            LOG + "%s 站位上是 %s、不是 ALDBedroll 本体：请删掉手工 "
            "Actor 后重跑本脚本，或手工摆真类"
            % (BEDROLL_LABEL, _actor_class_name(bedroll)))
    log("床铺 %s @ (%.0f, %.0f, %.0f) yaw=%.0f（%s）"
        % (BEDROLL_LABEL, BEDROLL_LOCATION[0], BEDROLL_LOCATION[1],
           BEDROLL_LOCATION[2], BEDROLL_YAW,
           "占位标记，待真类替换" if bedroll_state == "placeholder"
           else "摆放失败" if bedroll is None
           else "真类就位"))

    # --- 核心五 NPC 本体（ALDCampNpcCharacter 真类，探不到摆标记） ---
    # 真类时写 npc_id（EditAnywhere FName）：新摆/替换的要填，已存在
    # 的每次重跑重写校正漂移——npc_id 填错/为空 NPC 不向人口登记簿
    # 注册，camp_population 永不封口。label/tag 约定不变（LD_NPC_<Id>
    # + NpcId tag 查存量，LD_NPC_Marker tag 保留作站位认领标记，真类
    # 与占位标记靠 LD_PlaceholderMarker 区分）；坐标沿用 NPC_PLACEMENTS
    # 原标记坐标不挪。类探不到（C++ 未编译/类未落盘）保持占位标记并
    # 警告，编译后重跑 ensure_actor 自动把标记替换为真类。
    npc_cls = try_load_class(NPC_CLASS_PATH)
    if npc_cls is None:
        unreal.log_warning(LOG + "ALDCampNpcCharacter 类探不到（C++ 未编译"
                           "或类未落盘？），五名 NPC 先摆/保留占位标记；"
                           "编译后重跑本脚本自动替换为真类并写 npc_id")
    for npc_id, npc_name, location, yaw in NPC_PLACEMENTS:
        label = "LD_NPC_" + npc_id
        actor, npc_state = ensure_actor(
            npc_cls, unreal.Vector(*location), label,
            ["LD_NPC_Marker", "LD_CampPopulation_NPC", npc_id],
            "LD/Camp/NPC", yaw=yaw, unique_tags=[npc_id])
        if actor is not None and npc_state != "placeholder":
            # 真类（或手工摆的带 npc_id 属性的蓝图子类）才写 npc_id；
            # 属性探不到说明站位上是非 NPC 的手工 Actor，只警告不硬写。
            try:
                actor.get_editor_property("npc_id")
            except Exception:  # noqa: BLE001 - 无此属性按非真类处理
                unreal.log_warning(
                    LOG + "%s 站位上是 %s、无 npc_id 属性，不是 "
                    "ALDCampNpcCharacter 本体：请删掉手工 Actor 后重跑"
                    "本脚本，或手工摆真类并填 npc_id=%s"
                    % (label, _actor_class_name(actor), npc_id))
            else:
                _try_set_and_verify(actor, "npc_id",
                                    unreal.Name(npc_id), label)
        log("NPC %s %s @ (%.0f, %.0f, %.0f) yaw=%.0f（%s）"
            % (npc_id, npc_name, location[0], location[1], location[2], yaw,
               "占位标记，待真类替换" if npc_state == "placeholder"
               else "摆放失败" if actor is None
               else "本体 npc_id 已校正"))

    # --- 营地菜园种植地块×6（ALDCropPlot，PlotId 存档对号） ---
    _place_crop_plots()

    # --- 营地畜牧围栏×2（ALDLivestockPen，PenId 存档 v24 对号） ---
    _place_livestock_pens()

    # --- 河湾钓点×2（ALDFishingSpot，SpotId 认领标记） ---
    _place_fishing_spots()

    # --- 河湾涉水水域×2（ALDWaterVolume，WaterId 认领标记） ---
    _place_water_volumes()

    # --- 营地雨水收集器×2（ALDRainCollector，CollectorId 存档对号） ---
    _place_rain_collectors()

    # --- 营地净水器×1（ALDWaterPurifier，PurifierId 存档对号） ---
    _place_water_purifiers()

    # --- 营地防御陷阱尖刺×4+绊索×2（TrapId/AlarmId 存档对号） ---
    _place_defense_traps()

    # --- 营地储物箱×1（ALDStorageChest，ChestId 存档对号） ---
    _place_storage_chests()

    # --- 游商×1（ALDWanderingTrader，TraderId 认领标记） ---
    _place_wandering_traders()

    # --- 营地快速旅行路牌×1（ALDFastTravelSign FT_CAMP，直传回营） ---
    _place_camp_fast_travel_sign()

    # --- 伙伴犬×1（ALDCompanionDog，营地受伤预置态） ---
    _place_companion_dog()

    # --- 营地摩托车×1（ALDMotorcycle，MotorcycleId 存档对号） ---
    _place_motorcycles()

    # --- 工厂辐射区×1（ALDRadiationZone，强度 2 示例污染区） ---
    _place_radiation_zones()

    # --- 营地电力发电机×1+电网围栏×2+弩塔×1+探照灯×1（各 Id 存档对号） ---
    _place_power_facilities()

    # --- 搜刮点×8（ALDScavengePoint，PointId 存档 v20 对号） ---
    _place_scavenge_points()

    # --- 搜刮刷新点×6（ALDLootRefreshPoint，LootPointId 存档 v29 对号） ---
    _place_loot_refresh_points()

    # --- 空投事件×1（ALDAirdropEvent，恰好一个、不进存档） ---
    _place_airdrop_event()

    # --- 无线电求救事件×1（ALDDistressSignal，恰好一个、不进存档） ---
    _place_distress_signal()

    # --- 营地地窖×1（ALDRootCellar，CellarId 存档 v35 对号） ---
    _place_root_cellars()

    # --- 营地发酵桶×1（ALDFermentBarrel，BarrelId 存档 v33 对号） ---
    _place_ferment_barrels()

    # --- 营地太阳能板×1（ALDSolarPanel，SolarId 存档 v37 对号） ---
    _place_solar_panels()

    # --- 营地蓄电池组×1（ALDBatteryBank，BatteryId 对号） ---
    _place_battery_banks()

    # --- 营地蜂箱×1（ALDBeehive，HiveId 存档 v39 对号、已安家） ---
    _place_beehives()

    # --- 营地烛台×2（ALDCandleStand，StandId 存档 v40 对号、
    # 预置 2 蜡不点燃）+ 鞣皮架×1（ALDTanningRack，RackId
    # 存档 v40 对号、空架） ---
    _place_candle_stands()
    _place_tanning_racks()

    # --- 营地风机/土窑/熏肉架×各1（存档 v41 对号、风机开局
    # 开启并网、土窑空窑、熏肉架空架无柴） ---
    _place_wind_turbines()
    _place_kilns()
    _place_smokehouses()

    # --- 营地织布机×1（存档 v42 对号、空机开局） ---
    _place_looms()

    # --- 河湾捕鱼笼×1 + 营地制盐盘×1 + 储水罐×1（存档
    # v43 对号；捕鱼笼空笼、制盐盘空盘、储水罐预置 4 份
    # 净水） ---
    _place_fish_traps()
    _place_salt_pans()
    _place_water_tanks()

    # --- 营地奶酪压制架×1 + 玻璃工坊×1 + 外围稻草人×1
    # （存档 v44 对号；压制架空架、工坊空炉、稻草人开局
    # 启用） ---
    _place_cheese_presses()
    _place_glassworks()
    _place_scarecrows()

    # --- 营地石磨磨坊×1 + 榨油坊×1（存档 v45 对号；磨坊
    # 空磨、榨油坊空槽开局） ---
    _place_mills()
    _place_oil_presses()

    # --- 营地陶器坊×1（存档字段对号待集成升版；空窑开局） ---
    _place_potteries()
    _place_clay_pots()

    # --- 营地蚕架×1（存档 v48 对号；空架开局） ---
    _place_silkworm_racks()

    # --- 营地染坊×1（存档 v49 对号；空缸开局） ---
    _place_dye_vats()

    # --- 营地蒸馏器×1（存档 v51 对号；空器开局） ---
    _place_stills()


def augment_existing_level(level_subsystem):
    """关卡已存在：打开它，只补齐缺失的剧情/据点摆放并保存（幂等）。"""
    if not level_subsystem.load_level(LEVEL_PATH):
        unreal.log_error(LOG + "打开已有关卡失败: " + LEVEL_PATH)
        return
    log("已打开已有关卡，只补齐缺失的剧情/据点摆放与末世后期/尘霾"
        "（不重建骨架）: " + LEVEL_PATH)
    place_atmosphere_actors()
    place_story_actors()
    if level_subsystem.save_current_level():
        log("补齐完成并已保存。下一步：跑 ld_validate_camp01.py 校验"
            "（校验 LD_Camp01 时同理），再 PIE 实测")
    else:
        unreal.log_error(LOG + "关卡保存失败，请在编辑器里手动 Ctrl+S")


def main():
    asset_lib = unreal.EditorAssetLibrary
    if asset_lib.does_asset_exist(LEVEL_PATH) and not FORCE_REBUILD:
        if not AUGMENT_EXISTING_LEVEL:
            unreal.log_warning(LOG + LEVEL_PATH + " 已存在，中止以免覆盖。"
                               "补齐摆放请开 AUGMENT_EXISTING_LEVEL，"
                               "整关重建请改 FORCE_REBUILD=True")
            return
        level_subsystem = unreal.get_editor_subsystem(
            unreal.LevelEditorSubsystem)
        if level_subsystem is None:
            unreal.log_error(LOG + "拿不到 LevelEditorSubsystem，无法打开关卡")
            return
        augment_existing_level(level_subsystem)
        return

    level_subsystem = unreal.get_editor_subsystem(unreal.LevelEditorSubsystem)
    if level_subsystem is None or not level_subsystem.new_level(LEVEL_PATH):
        unreal.log_error(LOG + "新建关卡失败: " + LEVEL_PATH)
        return
    log("已新建关卡 " + LEVEL_PATH)

    # --- 地面：引擎自带 Cube 拉成 200m×200m×1m，占位用，正式地形后替换 ---
    cube = unreal.load_asset("/Engine/BasicShapes/Cube")
    ground = spawn(unreal.StaticMeshActor, unreal.Vector(0, 0, -50), label="Ground_Placeholder")
    if ground is not None and cube is not None:
        ground.static_mesh_component.set_static_mesh(cube)
        ground.set_actor_scale3d(unreal.Vector(200, 200, 1))
        # 手机架构：地面只收烘焙光照贴图，不投射动态阴影省功耗
        ground.static_mesh_component.set_editor_property("cast_shadow", False)

    # --- 光照：烘焙 GI 为主 + 动态太阳（昼夜系统驱动），默认档不 Lumen ---
    sun = spawn(unreal.DirectionalLight, unreal.Vector(0, 0, 3000),
                unreal.Rotator(-50.0, -30.0, 0.0), label="Sun")
    if sun is not None:
        sun.light_component.set_editor_property("mobility", unreal.ComponentMobility.MOVABLE)
        sun.light_component.set_editor_property("intensity", 3.0)
    sky = spawn(unreal.SkyLight, unreal.Vector(0, 0, 1000), label="SkyLight")
    if sky is not None:
        sky.light_component.set_editor_property("mobility", unreal.ComponentMobility.STATIONARY)
    # 末世后期+尘霾：Unbound 全局压饱和/灰黄 + 灰黄高度雾（幂等，
    # 默认档可见；旧版此处直摆裸雾 HeightFog 无配置，已改走此函数）
    place_atmosphere_actors()

    # --- 出生点（与 LD_Camp01 同坐标，见 PLAYER_START_LOCATION）+ 导航网格 ---
    player_start = spawn(unreal.PlayerStart,
                         unreal.Vector(*PLAYER_START_LOCATION),
                         label="PlayerStart_Camp")
    if player_start is not None:
        try:
            player_start.set_editor_property("tags", [unreal.Name("LD_PlayerStart")])
        except Exception as exc:  # tag 失败只影响 ZeroVector 兜底，默认重生点不受影响
            unreal.log_warning(LOG + "PlayerStart 打 LD_PlayerStart tag 失败: %s" % exc)
    nav = spawn(unreal.NavMeshBoundsVolume, unreal.Vector(0, 0, 500), label="NavMeshBounds")
    if nav is not None:
        nav.set_actor_scale3d(unreal.Vector(200, 200, 20))

    # --- 游戏系统 Actor（C++ 类，模块须先编译成功） ---
    day_night_cls = load_class("/Script/LastDawn.LDDayNightCycle")
    day_night = spawn(day_night_cls, unreal.Vector(0, 0, 0), label="DayNightCycle") if day_night_cls else None
    if day_night is not None and sun is not None:
        day_night.set_editor_property("sun", sun)
    if day_night is not None and sky is not None:
        day_night.set_editor_property("sky", sky)

    pool_cls = load_class("/Script/LastDawn.LDObjectPool")
    pool = spawn(pool_cls, unreal.Vector(0, 0, 0), label="ObjectPool") if pool_cls else None

    # 刷怪导演不在此直摆：统一由下方 place_story_actors 的
    # _place_spawn_director 幂等摆放/认领并接 Pool/DayNight 空引用，
    # 新建与补齐已有两条路径只此一份，不会摆出两个导演。营地安全区
    # 25m、默认均衡档上限在 C++ 默认值里，不在此改数值。

    weather_cls = load_class("/Script/LastDawn.LDWeatherSystem")
    if weather_cls:
        spawn(weather_cls, unreal.Vector(0, 0, 0), label="WeatherSystem")

    # --- 采集节点占位：营地外 30~70m 环带散布，资源轮换，正式模型后替换 ---
    gather_cls = load_class("/Script/LastDawn.LDGatherable")
    if gather_cls:
        resources = ["Wood", "Stone", "Scrap", "Fiber", "Herb"]
        for i in range(24):
            angle = (i / 24.0) * math.pi * 2.0
            radius_cm = 3000.0 + (i % 5) * 1000.0
            loc = unreal.Vector(math.cos(angle) * radius_cm, math.sin(angle) * radius_cm, 60)
            node = spawn(gather_cls, loc, label="Gather_%02d_%s" % (i, resources[i % len(resources)]))
            if node is not None:
                node.set_editor_property("resource_name", resources[i % len(resources)])

    # --- 剧情/据点摆放：导演/终局/七区据点/预置感染者/章节/抗体/八区到达/篝火/工作台/NPC/菜园地块（幂等） ---
    place_story_actors()

    # --- World Settings：GameMode = LDGameMode ---
    game_mode_cls = load_class("/Script/LastDawn.LDGameMode")
    world = unreal.EditorLevelLibrary.get_editor_world() if hasattr(unreal, "EditorLevelLibrary") else None
    if world is not None and game_mode_cls is not None:
        try:
            world.get_world_settings().set_editor_property("default_game_mode", game_mode_cls)
            log("World Settings GameMode 已设 LDGameMode")
        except Exception as exc:  # 属性名随版本差异时人工在 World Settings 里选
            unreal.log_warning(LOG + "GameMode 自动设置失败，请人工在 World Settings 选 LDGameMode: %s" % exc)
        # 重生点对齐：World Settings 只存 GameMode 类引用，没有 per-level
        # GameMode 实例；UE Python 可经 get_default_object() 改 CDO 属性，
        # 但 C++ 原生类 CDO 改动不序列化进关卡，只活在当前编辑器会话。
        # 持久口径是 C++ CampRespawnLocation 默认值（已与出生点同坐标），
        # 这里当场对齐+回读校验，防默认值被改偏。详见
        # ld_generate_camp01.py apply_camp_respawn_location 注释；
        # 要偏离默认值须做蓝图子类手工改 Class Defaults（脚本代劳不了）。
        try:
            cdo = unreal.get_default_object(game_mode_cls)
            cdo.set_editor_property("camp_respawn_location",
                                    unreal.Vector(*PLAYER_START_LOCATION))
            actual = cdo.get_editor_property("camp_respawn_location")
            log("GameMode CDO CampRespawnLocation 已对齐出生点: "
                "(%.0f, %.0f, %.0f)（不存关卡，持久口径为 C++ 默认值）"
                % (actual.x, actual.y, actual.z))
        except Exception as exc:
            unreal.log_warning(LOG + "CDO CampRespawnLocation 对齐失败"
                               "（C++ 默认值仍为出生点坐标）: %s" % exc)

    if level_subsystem.save_current_level():
        log("关卡已保存。下一步人工：PIE 验证主角能动 → 换正式地形/建筑 → 烘焙光照 → 刷 NavMesh → 打 Development APK 真机测帧率/发烫")
    else:
        unreal.log_error(LOG + "关卡保存失败，请在编辑器里手动 Ctrl+S")


main()

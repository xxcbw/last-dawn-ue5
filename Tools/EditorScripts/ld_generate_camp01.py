# -*- coding: utf-8 -*-
"""
《最后曙光 LAST DAWN》UE5 安卓工程 —— 一键生成最小可玩关卡 LD_Camp01
====================================================================

用途：在 UE 5.5 编辑器里运行本脚本，自动新建 /Game/Maps/LD_Camp01，
摆好地面、晨光营地（帐篷/篝火/木屋/房车/围墙/瞭望塔）、废墟建筑、
倒塌高架、废弃车辆、破损广告牌、枯树/岩石散布（ISMC 实例化）、
裂地/积水、DirectionalLight + SkyAtmosphere + SkyLight + 尘霾雾、
后处理（低饱和末世色调）、NavMeshBoundsVolume、PlayerStart、
感染者（ALDInfectedCharacter）、采集节点（ALDGatherable）、
可攀爬物（ALDClimbable×3：瞭望塔梯/废墟02北墙/高架桥面梯，
见 CLIMBABLE_PLACEMENTS，本脚本幂等摆放）、
滑索（ALDZipline×3：瞭望塔→营外东侧/废墟02楼板→西南地面/
高架桥面→桥西地面，见 ZIPLINE_PLACEMENTS，本脚本幂等摆放）、
昼夜循环（ALDDayNightCycle）、剧情碎片埋点（电台/信件/涂鸦墙/广告牌）、
氛围占位标记（尘埃/风吹碎屑/乌鸦/电线火花），并保存关卡。

美术方向（用户 2026-12-31 定）：末世感。低饱和灰黄/灰绿 + 锈蚀橙点缀，
天空灰蒙带尘霾，昼夜都压抑；营地篝火暖光与外界冷灰对比（安全感锚点）；
低角度惨白阳光、长阴影。避免鲜艳网游色。占位材质全部按此色板生成，
真实素材到位后按同名替换即可（替换点见 Docs/LevelGuide.md）。

⚠️ 如实标注：本脚本在无 UE 环境的机器上编写，未在 UE 编辑器里实跑验证。
API 按 UE 5.5 Python 文档写；拿不准的属性名都走了 try/except 兜底，
失败只打 [LD-Level][WARN] 不中断生成，跑完请对照 Output Log 逐条核对，
并运行同目录 ld_validate_camp01.py 做完整性校验。

剧情/据点摆放（刷怪导演、终局/章节/抗体触发器、七区据点、预置区
预置感染者补缺、篝火点、NPC 本体、营地菜园种植地块、营地防御陷阱
尖刺×4+绊索×2）由 create_main_level.py 的
place_story_actors 幂等补齐，本脚本不摆（本脚本只摆营地/废墟等
场景与 9 个 LD_InfectedSpawn_* 预置感染者，其中沉陷街区盒内
2 只、医院盒内 0 只，缺口由 create 脚本补）；FORCE_REBUILD 清理时
保留这些 Actor 不删（识别口径见 PRESERVE_STORY_* 常量）。生成后
须先跑 create_main_level.py
（LEVEL_PATH 指向 LD_Camp01）补齐/替换剧情摆放，再跑校验脚本。

前置条件：
  1. 工程 C++ 已编译成功（ALDGameMode 等类能被 load_class 到）；
  2. 已启用 Python Editor Script Plugin（步骤见 Docs/LevelGuide.md）；
  3. 运行前保存好当前关卡——脚本会新建/切换关卡。

运行时创建的资产（脚本自动生成，不用手建）：
  - /Game/Maps/LD_Camp01（关卡）
  - /Game/Environment/Materials/Placeholder/M_LD_*（占位材质）

坐标约定：UE 单位 cm；+X 北、+Y 东；营地篝火在原点；大门朝南（-X），
一条破损公路从大门向南延伸，倒塌高架在南边横跨公路。
"""

import math
import random

import unreal

# ----------------------------------------------------------------------------
# 配置（改这里即可，不用动下面的生成逻辑）
# ----------------------------------------------------------------------------
LEVEL_PATH = "/Game/Maps/LD_Camp01"
MATERIAL_DIR = "/Game/Environment/Materials/Placeholder"
# 关卡已存在时：False=直接报错退出防重复生成；True=打开旧关卡、清掉本脚本
# 生成的 Actor（标签 LD_ 前缀）后原地重建。手动摆的东西（非 LD_ 前缀）保留；
# create_main_level.py 摆的剧情/据点 Actor 虽同为 LD_ 前缀，也保留不删
# （见下方 PRESERVE_STORY_*），重建后仍须跑它补齐/替换、再跑校验脚本。
FORCE_REBUILD = False
SEED = 20261231  # 散布随机种子，固定保证每次生成布局一致

GROUND_SIZE_CM = 40000        # 地面 400m x 400m
CAMP_HALF_CM = 1700           # 营地围墙半边长（34m x 34m）
DAY_LENGTH_SECONDS = 1200.0   # 一天 20 分钟，与 ALDGameMode 默认值一致
# 营地出生/重生点坐标（cm）：南门内侧、面朝篝火（篝火在原点），Z=130 为
# 主角胶囊半高 96cm 之上（脚底离地约 34cm 落地小坠，不埋地）。
# 口径同步四处，改一处须同步另三处：本常量、create_main_level.py 的
# PLAYER_START_LOCATION、C++ ALDGameMode.CampRespawnLocation 默认值、
# ld_validate_camp01.py 的 EXPECTED 期望坐标。
# PlayerStart 带 LD_PlayerStart tag：CampRespawnLocation 被设为
# ZeroVector 时，运行时兜底按此 tag 找 PlayerStart 作重生点。
PLAYER_START_LOCATION = (-1250.0, 0.0, 130.0)

# C++ 类路径（模块名 LastDawn，类名去掉 A 前缀）
CLS_GAME_MODE = "/Script/LastDawn.LDGameMode"
CLS_INFECTED = "/Script/LastDawn.LDInfectedCharacter"
CLS_DAY_NIGHT = "/Script/LastDawn.LDDayNightCycle"
CLS_GATHERABLE = "/Script/LastDawn.LDGatherable"
CLS_CLIMBABLE = "/Script/LastDawn.LDClimbable"
CLS_ZIPLINE = "/Script/LastDawn.LDZipline"

# 可攀爬物摆放表（攀爬批 World/LDClimbable.h）：原点在攀爬面
# 底部中心、+X 外法线朝接近侧、height_cm 为顶部平台表面高、
# top_exit_back_cm 为翻越落点在墙后距离。ClimbId 是认领标记
# 不进存档（攀爬瞬时状态），校验口径见 ld_validate_camp01.py
# EXPECTED["climbable_*"]，改一处改两处。label=
# LD_Climbable_<ClimbId>、tag 含 LD_Climbable 与 label 本身。
# 本脚本幂等摆放（place_climbables）：FORCE_REBUILD 保留名单
# 含本类/label 前缀不删，重建时按表校正位置/属性不重复堆；
# 真类探不到摆占位标记（标记不能攀爬，编译后重跑本脚本
# 自动替换）。选点：
# - 瞭望塔梯：塔心 (1320,1320) 平台 330x330 顶面 Z=554，
#   梯面在西侧 x=1135（原场景爬梯位置，视觉改由
#   ALDClimbable 自带拼装提供，build_watchtower 不再摆
#   场景梯；西栏杆中段留口供翻越），落点 x=1285 在平台内。
# - 废墟02北墙：废墟心 (-7500,5500) yaw=-32、宽1250，
#   北墙外表面局部 x=638 换算世界 (-6959,5162)，一层楼板
#   顶 Z=342（330+板厚12），落点局部 x=468 在楼板
#   （局部 x -150..600）内。墙段高度随机残缺，攀爬面板
#   视觉覆盖墙面、抓手外露，不依赖墙段实际高度。
# - 高架桥面梯：东段桥面 x -9490..-8510、y 1000..4400、
#   顶面 Z=668，西侧面 x=-9490 中段 y=2700 挂梯，西栏杆
#   该段留口，落点 x=-9320 在桥面内。桥下接近侧为西侧
#   空地（公路在桥下沿 X 向，梯脚不在车道上）。
# (ClimbId, kind Ladder/Wall, 坐标, yaw, height_cm, width_cm,
#  top_exit_back_cm)
CLIMBABLE_PLACEMENTS = [
    ("Climb_Camp_Tower", "Ladder", (1135.0, 1320.0, 0.0), 180.0,
     554.0, 90.0, 150.0),
    ("Climb_Ruin02_NorthWall", "Wall", (-6959.0, 5162.0, 0.0), -32.0,
     342.0, 220.0, 170.0),
    ("Climb_Overpass_Deck", "Ladder", (-9490.0, 2700.0, 0.0), 180.0,
     668.0, 110.0, 170.0),
]
CLIMBABLE_KIND_ORDER = ["Ladder", "Wall"]  # 与 C++ ELDClimbableKind 序一致

# 滑索摆放表（Traversal 批 World/LDZipline.h）：Actor 原点=
# 起点锚点（绳索高处固定点），终点锚点由脚本按世界起终点
# 换算 yaw 与 EndAnchorOffset（水平距, 0, 负落差）写入。
# ZiplineId 是认领标记不进存档（滑行瞬时状态），校验口径见
# ld_validate_camp01.py EXPECTED["zipline_*"]，改一处改两处。
# label=LD_Zipline_<ZiplineId>、tag 含 LD_Zipline 与 label 本身。
# 本脚本幂等摆放（place_ziplines，口径同 place_climbables）：
# FORCE_REBUILD 保留名单含本类/label 前缀不删，重建时按表
# 校正位置/属性不重复堆；真类探不到摆占位标记（标记不能
# 滑，编译后重跑本脚本自动替换）。选点（坐标均实查本脚本
# 场景拼搭，不另编）：
# - 瞭望塔→营外东侧：塔心 (1320,1320) 平台 330x330 顶面
#   Z=554，起点锚柱立平台东缘内侧 (1320,1440) 锚点
#   Z=766（高出平台 212，上索悬挂点在锚点东 160cm 已越
#   东栏杆 y=1480、脚底刚离台面），向东越营地围墙
#   (y=1700，绳高约 725 远高于围墙 255）落营外地面
#   (1320,3400) 终点锚点 Z=260。索长约 2024、落差 506。
# - 废墟02楼板→西南地面：废墟心 (-7500,5500) yaw=-32、
#   一层楼板顶 Z=342（局部 x -150..600、y -530..530），
#   起点锚柱立楼板局部 (-100,-200) 换算世界
#   (-7691,5383) 锚点 Z=554（高出楼板 212），沿局部 -X
#   穿南墙洞口（南墙中段两段缺失，局部 y -275..275；
#   索线 y=-200 在洞口内且避开倒塌斜板局部 y -140..380）
#   落西南地面局部 (-2200,-200) 换算世界 (-9472,6496)
#   终点锚点 Z=260。索长约 2121、落差 294。
# - 高架桥面→桥西地面：东段桥面 x -9490..-8510、
#   y 1000..4400、顶面 Z=668，起点锚柱立桥面西缘内侧
#   (-9400,3400) 锚点 Z=880（高出桥面 212；y=3400 避开
#   攀爬梯 y=2700 的西栏杆口，绳越西栏杆 x=-9470 时高
#   约 858 远高于栏杆顶 738），向西落桥西地面
#   (-11500,3400) 终点锚点 Z=260。索长约 2190、落差 620。
# 终点地面散布（岩石/枯树）为随机散布、未逐点避让，PIE
# 实测若终点锚柱压散布件，挪终点须同步改校验表。
# (ZiplineId, 起点锚点, 终点锚点, 起点柱长cm, 终点柱长cm)
ZIPLINE_PLACEMENTS = [
    ("Zip_Camp_Tower", (1320.0, 1440.0, 766.0), (1320.0, 3400.0, 260.0),
     212.0, 260.0),
    ("Zip_Ruin02_South", (-7691.0, 5383.0, 554.0), (-9472.0, 6496.0, 260.0),
     212.0, 260.0),
    ("Zip_Overpass_West", (-9400.0, 3400.0, 880.0), (-11500.0, 3400.0, 260.0),
     212.0, 260.0),
]

# FORCE_REBUILD 时保留的剧情/据点摆放 Actor（create_main_level.py 的
# place_story_actors 幂等摆放，本脚本不生成这些）：按真类类名、或 label
# 前缀、或占位标记 tag 任一命中即保留，避免重建营地把剧情摆放全删且
# 无人提醒。注意篝火只保留 LD_Campfire_Core 本体，篝火石圈/柴堆等
# 场景件（LD_Campfire_Stones/Log*/SeatLog*）照常清理重建。
PRESERVE_STORY_CLASSES = (
    "LDSpawnDirector", "LDFinaleTrigger", "LDZoneStronghold",
    "LDChapterTrigger", "LDAntibodyTrigger", "LDCampfire", "LDReachTrigger",
    "LDCampNpcCharacter", "LDCropPlot", "LDFishingSpot", "LDWaterVolume",
    "LDRainCollector",
    "LDSpikeTrap", "LDTripwireAlarm", "LDStorageChest",
    "LDWanderingTrader", "LDCompanionDog", "LDWaterPurifier",
    "LDMotorcycle", "LDRadiationZone", "LDGenerator", "LDElectricFence",
    "LDAutoTurret", "LDSearchlight", "LDBedroll", "LDScavengePoint", "LDAirdropEvent",
    "LDFastTravelSign", "LDClimbable", "LDZipline", "LDLivestockPen", "LDLootRefreshPoint",
    "LDDistressSignal", "LDRootCellar", "LDFermentBarrel",
    "LDSolarPanel", "LDBatteryBank", "LDBeehive",
    "LDCandleStand", "LDTanningRack", "LDLoom",
    "LDWindTurbine", "LDKiln", "LDSmokehouse",
    "LDFishTrap", "LDSaltPan", "LDWaterTank",
    "LDCheesePress", "LDGlassworks", "LDScarecrow",
    "LDMill", "LDOilPress", "LDPottery", "LDClayPot", "LDSilkwormRack", "LDDyeVat", "LDStill",
    # 信号塔关卡不预置（玩家自建，Docs/RadioTower.md）；登记保留名单防手工摆放座被重建清掉
    "LDRadioTower",
)
# 注意不按 LDInfectedCharacter 类名保留：本脚本自己的
# LD_InfectedSpawn_* 预置怪重建时要删掉重摆，只保留 create 脚本
# 补缺的 LD_Preplace_* 槽位（医院 3 只等），否则重建会重复堆怪。
PRESERVE_STORY_LABEL_PREFIXES = (
    "LD_SpawnDirector", "LD_FinaleTrigger", "LD_Stronghold_",
    "LD_ChapterTrigger", "LD_AntibodyTrigger", "LD_Campfire_Core", "LD_ReachTrigger_",
    "LD_NPC_", "LD_Preplace_", "LD_CropPlot_", "LD_FishingSpot_",
    "LD_WaterVolume_",
    "LD_RainCollector_", "LD_SpikeTrap_", "LD_TripwireAlarm_",
    "LD_StorageChest_", "LD_WanderingTrader_", "LD_CompanionDog",
    "LD_WaterPurifier_", "LD_Motorcycle_", "LD_RadiationZone_",
    "LD_Generator_", "LD_ElectricFence_", "LD_AutoTurret_", "LD_Searchlight_", "LD_Bedroll_",
    "LD_ScavengePoint_", "LD_AirdropEvent", "LD_FastTravelSign_",
    "LD_Climbable_", "LD_Zipline_", "LD_LivestockPen_", "LD_LootRefreshPoint_",
    "LD_DistressSignal", "LD_RootCellar_", "LD_FermentBarrel_",
    "LD_SolarPanel_", "LD_BatteryBank_", "LD_Beehive_",
    "LD_CandleStand_", "LD_TanningRack_", "LD_Loom_",
    "LD_WindTurbine_", "LD_Kiln_", "LD_Smokehouse_",
    "LD_FishTrap_", "LD_SaltPan_", "LD_WaterTank_",
    "LD_CheesePress_", "LD_Glassworks_", "LD_Scarecrow_",
    "LD_Mill_", "LD_OilPress_", "LD_Pottery_", "LD_ClayPot_", "LD_SilkwormRack_", "LD_DyeVat_", "LD_Still_",
    "LD_RadioTower_",
)
PRESERVE_PLACEHOLDER_TAG = "LD_PlaceholderMarker"

BASIC_SHAPES = {
    "cube": "/Engine/BasicShapes/Cube.Cube",
    "sphere": "/Engine/BasicShapes/Sphere.Sphere",
    "cylinder": "/Engine/BasicShapes/Cylinder.Cylinder",
    "cone": "/Engine/BasicShapes/Cone.Cone",
    "plane": "/Engine/BasicShapes/Plane.Plane",
}

# ----------------------------------------------------------------------------
# 日志与容错小工具
# ----------------------------------------------------------------------------
_WARNINGS = []


def log(msg):
    unreal.log("[LD-Level] " + msg)


def warn(msg):
    _WARNINGS.append(msg)
    unreal.log_warning("[LD-Level][WARN] " + msg)


def set_prop(obj, prop_name, value):
    """set_editor_property 容错版：属性名拿不准的都走这里，失败只警告。"""
    try:
        obj.set_editor_property(prop_name, value)
        return True
    except Exception as exc:  # noqa: BLE001 - 编辑器脚本要尽量跑完
        warn("set %s.%s 失败: %s" % (obj.get_name(), prop_name, exc))
        return False


def vec(x, y, z):
    return unreal.Vector(float(x), float(y), float(z))


def rot(pitch=0.0, yaw=0.0, roll=0.0):
    # 用关键字参数，避免 Rotator 位置参数顺序（roll/pitch/yaw）记混
    return unreal.Rotator(pitch=float(pitch), yaw=float(yaw), roll=float(roll))


EAS = None   # EditorActorSubsystem，main 里初始化
MESHES = {}  # name -> StaticMesh
MATS = {}    # name -> Material
RNG = random.Random(SEED)


# ----------------------------------------------------------------------------
# 占位材质：低饱和灰黄/灰绿 + 锈橙点缀（末世色板）
# 颜色是 LinearColor 近似值，占位用；真实材质到位后同名替换/重定向。
# ----------------------------------------------------------------------------
PALETTE = {
    # name: (base_color, roughness, metallic, emissive or None)
    "GroundDry":      ((0.20, 0.21, 0.14), 1.00, 0.0, None),   # 灰绿干地
    "Dirt":           ((0.30, 0.26, 0.18), 1.00, 0.0, None),   # 灰黄土
    "AsphaltCracked": ((0.14, 0.14, 0.13), 0.95, 0.0, None),   # 破损沥青
    "Concrete":       ((0.36, 0.36, 0.34), 0.95, 0.0, None),   # 灰混凝土
    "ConcreteDark":   ((0.23, 0.23, 0.22), 0.97, 0.0, None),
    "Rust":           ((0.40, 0.19, 0.09), 0.85, 0.25, None),  # 锈蚀橙（点缀）
    "RustDark":       ((0.28, 0.15, 0.08), 0.90, 0.20, None),
    "WoodDead":       ((0.28, 0.23, 0.17), 1.00, 0.0, None),   # 枯木灰褐
    "WoodCamp":       ((0.34, 0.25, 0.15), 0.95, 0.0, None),
    "CanvasOlive":    ((0.27, 0.29, 0.20), 1.00, 0.0, None),   # 褪色军绿帐篷布
    "CanvasFaded":    ((0.42, 0.39, 0.30), 1.00, 0.0, None),
    "MetalGrey":      ((0.33, 0.35, 0.36), 0.55, 0.60, None),
    "GlassDark":      ((0.04, 0.06, 0.07), 0.15, 0.10, None),
    "CarRedFaded":    ((0.32, 0.13, 0.10), 0.70, 0.30, None),
    "CarBlueFaded":   ((0.14, 0.20, 0.24), 0.70, 0.30, None),
    "CarWhiteDirty":  ((0.50, 0.48, 0.43), 0.75, 0.20, None),
    "Tire":           ((0.04, 0.04, 0.04), 1.00, 0.0, None),
    "TrunkDead":      ((0.20, 0.17, 0.14), 1.00, 0.0, None),
    "CanopySparse":   ((0.18, 0.24, 0.13), 1.00, 0.0, None),   # 稀疏灰绿树冠
    "Rock":           ((0.30, 0.29, 0.27), 1.00, 0.0, None),
    "GrassDry":       ((0.33, 0.32, 0.18), 1.00, 0.0, None),   # 枯黄草
    "Crack":          ((0.06, 0.06, 0.05), 1.00, 0.0, None),   # 裂地暗缝
    # 积水：高金属度+低粗糙度假装反射天空（手机无 SSR，靠 SkyLight/反射捕获；
    # 真实版换带法线扰动的积水材质，见 LevelGuide 替换点）
    "Puddle":         ((0.08, 0.11, 0.13), 0.08, 0.90, None),
    "Paper":          ((0.60, 0.57, 0.50), 1.00, 0.0, None),   # 遗留信件
    "PaintRedFaded":  ((0.42, 0.15, 0.11), 1.00, 0.0, None),   # 涂鸦褪色红漆
    "PaintWhiteFaded": ((0.55, 0.53, 0.47), 1.00, 0.0, None),
    "BillboardFaded": ((0.46, 0.42, 0.32), 0.90, 0.0, None),   # 褪色广告牌
    "InfectedBody":   ((0.22, 0.26, 0.18), 1.00, 0.0, None),   # 病态灰绿，与主角区分
    "CrowBlack":      ((0.03, 0.03, 0.035), 0.90, 0.0, None),
    "CoalEmissive":   ((0.15, 0.04, 0.02), 1.00, 0.0, (3.0, 0.85, 0.22)),
    "EyeGlow":        ((0.02, 0.01, 0.01), 1.00, 0.0, (2.4, 0.65, 0.12)),
    "RadioDial":      ((0.05, 0.10, 0.05), 0.60, 0.0, (0.35, 1.1, 0.45)),
    "BeaconRed":      ((0.10, 0.02, 0.02), 0.60, 0.0, (2.0, 0.15, 0.10)),
}


def make_materials():
    """在 MATERIAL_DIR 下建占位材质；已存在则复用（不覆盖手改过的）。"""
    asset_tools = unreal.AssetToolsHelpers.get_asset_tools()
    if not unreal.EditorAssetLibrary.does_directory_exist(MATERIAL_DIR):
        unreal.EditorAssetLibrary.make_directory(MATERIAL_DIR)
    for name, (color, roughness, metallic, emissive) in PALETTE.items():
        asset_name = "M_LD_" + name
        asset_path = MATERIAL_DIR + "/" + asset_name
        if unreal.EditorAssetLibrary.does_asset_exist(asset_path):
            MATS[name] = unreal.EditorAssetLibrary.load_asset(asset_path)
            continue
        mat = asset_tools.create_asset(
            asset_name, MATERIAL_DIR, unreal.Material, unreal.MaterialFactoryNew())
        if mat is None:
            warn("材质创建失败: " + asset_path)
            continue
        mel = unreal.MaterialEditingLibrary
        base = mel.create_material_expression(
            mat, unreal.MaterialExpressionConstant3Vector, -400, 0)
        set_prop(base, "constant",
                 unreal.LinearColor(color[0], color[1], color[2], 1.0))
        mel.connect_material_property(
            base, "", unreal.MaterialProperty.MP_BASE_COLOR)
        rough = mel.create_material_expression(
            mat, unreal.MaterialExpressionConstant, -400, 160)
        set_prop(rough, "r", float(roughness))
        mel.connect_material_property(
            rough, "", unreal.MaterialProperty.MP_ROUGHNESS)
        metal = mel.create_material_expression(
            mat, unreal.MaterialExpressionConstant, -400, 280)
        set_prop(metal, "r", float(metallic))
        mel.connect_material_property(
            metal, "", unreal.MaterialProperty.MP_METALLIC)
        if emissive is not None:
            emi = mel.create_material_expression(
                mat, unreal.MaterialExpressionConstant3Vector, -400, 400)
            set_prop(emi, "constant",
                     unreal.LinearColor(emissive[0], emissive[1], emissive[2], 1.0))
            mel.connect_material_property(
                emi, "", unreal.MaterialProperty.MP_EMISSIVE_COLOR)
        mel.recompile_material(mat)
        unreal.EditorAssetLibrary.save_loaded_asset(mat)
        MATS[name] = mat
    log("占位材质就绪: %d 个 (%s)" % (len(MATS), MATERIAL_DIR))


def load_basic_meshes():
    for name, path in BASIC_SHAPES.items():
        mesh = unreal.EditorAssetLibrary.load_asset(path)
        if mesh is None:
            warn("基础几何体加载失败: " + path)
        MESHES[name] = mesh


# ----------------------------------------------------------------------------
# Actor 生成小工具
# ----------------------------------------------------------------------------
def finish_actor(actor, label, folder, tags=None):
    """统一打标签/文件夹/Tag。文件夹与 Tag 是后续替换素材、剧情系统认领的依据。"""
    if actor is None:
        warn("Actor 生成失败: " + label)
        return None
    try:
        actor.set_actor_label(label)
    except Exception as exc:  # noqa: BLE001
        warn("set_actor_label %s 失败: %s" % (label, exc))
    try:
        actor.set_folder_path(unreal.Name(folder))
    except Exception as exc:  # noqa: BLE001
        warn("set_folder_path %s 失败: %s" % (label, exc))
    if tags:
        set_prop(actor, "tags", [unreal.Name(t) for t in tags])
    return actor


def spawn_actor(cls, location, rotation, label, folder, tags=None):
    actor = EAS.spawn_actor_from_class(cls, location, rotation)
    return finish_actor(actor, label, folder, tags)


def _setup_mesh_component(comp, mesh_name, mat_name, cast_shadow,
                          collision_profile, mobility):
    comp.set_static_mesh(MESHES[mesh_name])
    if mat_name and MATS.get(mat_name) is not None:
        comp.set_material(0, MATS[mat_name])
    set_prop(comp, "mobility", mobility)
    try:
        comp.set_cast_shadow(bool(cast_shadow))
    except Exception as exc:  # noqa: BLE001
        warn("set_cast_shadow 失败: %s" % exc)
    if collision_profile:
        try:
            comp.set_collision_profile_name(unreal.Name(collision_profile))
        except Exception as exc:  # noqa: BLE001
            warn("set_collision_profile_name %s 失败: %s" % (collision_profile, exc))


def spawn_mesh(mesh_name, mat_name, location, size_cm, label, folder,
               pitch=0.0, yaw=0.0, roll=0.0, cast_shadow=True,
               collision_profile="BlockAll",
               mobility=unreal.ComponentMobility.STATIC, tags=None,
               lightmap_res=None):
    """
    基础几何体占位体。size_cm 是目标尺寸（cm）：
      cube/sphere: (长, 宽, 高)；cylinder/cone: (直径, 直径, 高)；
      plane: (长, 宽, 1)。基础几何体原始尺寸均为 100cm。
    """
    actor = EAS.spawn_actor_from_class(
        unreal.StaticMeshActor, location, rot(pitch, yaw, roll))
    if actor is None:
        warn("StaticMeshActor 生成失败: " + label)
        return None
    actor.set_actor_scale3d(vec(size_cm[0] / 100.0, size_cm[1] / 100.0,
                                size_cm[2] / 100.0))
    comp = actor.get_component_by_class(unreal.StaticMeshComponent)
    if comp is not None:
        _setup_mesh_component(comp, mesh_name, mat_name, cast_shadow,
                              collision_profile, mobility)
        if lightmap_res:
            # 烘焙光照用；属性名按 UE5.5，失败不影响动态光运行
            set_prop(comp, "override_light_map_res", True)
            set_prop(comp, "light_map_resolution", int(lightmap_res))
    return finish_actor(actor, label, folder, tags)


def spawn_ismc(mesh_name, mat_name, transforms, label, folder,
               cast_shadow=True, collision_profile="BlockAll",
               cull_end_cm=None, tags=None):
    """
    实例化散布（InstancedStaticMeshComponent）：树/岩石/草/裂缝等一律走这里，
    不逐个放 Actor（手机 DrawCall 预算，见 Docs/MobileArchitecture.md）。
    transforms: [(location_vec, rotator, scale_vec), ...]，世界坐标。
    """
    actor = EAS.spawn_actor_from_class(unreal.Actor, vec(0, 0, 0), rot())
    if actor is None:
        warn("ISMC Actor 生成失败: " + label)
        return None
    comp = actor.add_component_by_class(
        unreal.InstancedStaticMeshComponent, False, unreal.Transform(), False)
    if comp is None:
        warn("ISMC 组件创建失败: " + label)
        return finish_actor(actor, label, folder, tags)
    _setup_mesh_component(comp, mesh_name, mat_name, cast_shadow,
                          collision_profile, unreal.ComponentMobility.STATIC)
    if cull_end_cm:
        # 实例剔除距离：远处整批不画，手机视距预算的一部分
        set_prop(comp, "instance_start_cull_distance", 0)
        set_prop(comp, "instance_end_cull_distance", int(cull_end_cm))
    for loc, rotation, scale in transforms:
        comp.add_instance(unreal.Transform(
            location=loc, rotation=rotation, scale=scale))
    log("%s: %d 个实例" % (label, len(transforms)))
    return finish_actor(actor, label, folder, tags)


def spawn_marker(label, location, folder, tags):
    """氛围/剧情占位标记（TargetPoint）：Niagara/音频/剧情系统后续按 Tag 认领。"""
    return spawn_actor(unreal.TargetPoint, location, rot(), label, folder, tags)


def offset(center, dx, dy, dz, yaw_deg=0.0):
    """局部偏移按 yaw 旋转后加到中心点（拼建筑/车辆用）。"""
    rad = math.radians(yaw_deg)
    wx = dx * math.cos(rad) - dy * math.sin(rad)
    wy = dx * math.sin(rad) + dy * math.cos(rad)
    return vec(center.x + wx, center.y + wy, center.z + dz)


# ----------------------------------------------------------------------------
# 营地建筑拼搭（基础几何体占位，真实模型到位后按标签整组替换）
# ----------------------------------------------------------------------------
def build_tent(center, yaw, label, mat_name):
    folder = "LD/Camp/Tents"
    # 两片斜顶 + 后墙 + 地垫，三角帐篷轮廓
    for side in (-1, 1):
        spawn_mesh("cube", mat_name,
                   offset(center, 0, side * 85, 95, yaw),
                   (320, 230, 8), label + "_Roof%d" % side, folder,
                   pitch=0, yaw=yaw, roll=side * 48)
    spawn_mesh("cube", mat_name, offset(center, -155, 0, 80, yaw),
               (8, 300, 160), label + "_Back", folder, yaw=yaw)
    spawn_mesh("cube", "Dirt", offset(center, 0, 0, 4, yaw),
               (340, 320, 8), label + "_Floor", folder, yaw=yaw,
               cast_shadow=False)
    # 睡袋/背包小件，营地生活气
    spawn_mesh("cube", "CanvasFaded", offset(center, -60, 40, 22, yaw),
               (190, 70, 28), label + "_Bedroll", folder, yaw=yaw + 6)
    spawn_mesh("cube", "RustDark", offset(center, 120, -110, 30, yaw),
               (55, 40, 60), label + "_Pack", folder, yaw=yaw - 15)


def build_cabin(center, yaw):
    """木屋：四墙留门洞/窗洞（分段拼）、双坡屋顶、门廊、烟囱。剧情电台在屋内桌上。"""
    folder = "LD/Camp/Cabin"
    w, d, h, t = 620, 480, 300, 18  # 长/宽/墙高/墙厚 cm
    # 后墙与两侧墙整片
    spawn_mesh("cube", "WoodCamp", offset(center, -w / 2, 0, h / 2, yaw),
               (t, d, h), "LD_Cabin_WallBack", folder, yaw=yaw)
    for side in (-1, 1):
        spawn_mesh("cube", "WoodCamp",
                   offset(center, 0, side * d / 2, h / 2, yaw),
                   (w, t, h), "LD_Cabin_WallSide%d" % side, folder, yaw=yaw)
        # 侧窗：暗玻璃片贴墙外（占位，夜晚屋内灯光透出靠自发光材质替换）
        spawn_mesh("cube", "GlassDark",
                   offset(center, 60, side * (d / 2 + 6), 185, yaw),
                   (130, 6, 110), "LD_Cabin_Window%d" % side, folder, yaw=yaw,
                   cast_shadow=False)
    # 前墙分三段留门洞（宽 110、高 215）
    seg = (d - 110) / 2.0
    for side in (-1, 1):
        spawn_mesh("cube", "WoodCamp",
                   offset(center, w / 2, side * (55 + seg / 2), h / 2, yaw),
                   (t, seg, h), "LD_Cabin_WallFront%d" % side, folder, yaw=yaw)
    spawn_mesh("cube", "WoodCamp", offset(center, w / 2, 0, 215 + (h - 215) / 2, yaw),
               (t, 110, h - 215), "LD_Cabin_Lintel", folder, yaw=yaw)
    # 半开的木门
    spawn_mesh("cube", "WoodDead", offset(center, w / 2 + 45, -95, 105, yaw),
               (6, 105, 210), "LD_Cabin_Door", folder, yaw=yaw + 55)
    # 双坡屋顶（锈铁皮）+ 屋脊
    for side in (-1, 1):
        spawn_mesh("cube", "Rust", offset(center, 0, side * 135, h + 78, yaw),
                   (w + 90, 330, 10), "LD_Cabin_Roof%d" % side, folder,
                   yaw=yaw, roll=side * 30)
    spawn_mesh("cube", "RustDark", offset(center, 0, 0, h + 158, yaw),
               (w + 90, 40, 18), "LD_Cabin_Ridge", folder, yaw=yaw)
    # 烟囱 + 门廊柱/顶
    spawn_mesh("cube", "ConcreteDark", offset(center, -180, -120, h + 130, yaw),
               (55, 55, 190), "LD_Cabin_Chimney", folder, yaw=yaw)
    for side in (-1, 1):
        spawn_mesh("cylinder", "WoodDead",
                   offset(center, w / 2 + 150, side * 170, 120, yaw),
                   (16, 16, 240), "LD_Cabin_PorchPost%d" % side, folder, yaw=yaw)
    spawn_mesh("cube", "RustDark", offset(center, w / 2 + 80, 0, 252, yaw),
               (210, 420, 8), "LD_Cabin_PorchRoof", folder, yaw=yaw, roll=0,
               pitch=-8)
    # 屋内桌椅 + 剧情碎片：废墟电台（环境叙事埋点，见 LevelGuide 对应表）
    spawn_mesh("cube", "WoodDead", offset(center, -w / 2 + 90, 90, 55, yaw),
               (150, 70, 12), "LD_Cabin_Table", folder, yaw=yaw)
    radio_loc = offset(center, -w / 2 + 90, 90, 82, yaw)
    spawn_mesh("cube", "MetalGrey", radio_loc, (62, 34, 38),
               "LD_Story_Radio_Camp", "LD/Story",
               yaw=yaw + 180, tags=["LD_StoryFragment", "LD_Story_Radio"])
    spawn_mesh("cube", "RadioDial", offset(center, -w / 2 + 122, 90, 84, yaw),
               (4, 26, 18), "LD_Story_Radio_Dial", "LD/Story", yaw=yaw,
               cast_shadow=False, collision_profile="NoCollision")
    spawn_mesh("cylinder", "MetalGrey",
               offset(center, -w / 2 + 70, 118, 165, yaw), (3, 3, 150),
               "LD_Story_Radio_Antenna", "LD/Story", yaw=yaw, roll=18,
               cast_shadow=False, collision_profile="NoCollision")
    spawn_marker("LD_Story_Radio_Marker", vec(radio_loc.x, radio_loc.y, 160),
                 "LD/Story", ["LD_StoryFragment", "LD_Story_Radio"])


def build_rv(center, yaw):
    """房车：车身/驾驶室/车轮/车窗/车顶行李，营地地标。遗留信件在车门边箱子上。"""
    folder = "LD/Camp/RV"
    spawn_mesh("cube", "CarWhiteDirty", offset(center, -60, 0, 165, yaw),
               (620, 240, 250), "LD_RV_Body", folder, yaw=yaw)
    spawn_mesh("cube", "Rust", offset(center, -60, 0, 78, yaw),
               (624, 244, 42), "LD_RV_RustSkirt", folder, yaw=yaw)
    spawn_mesh("cube", "CarBlueFaded", offset(center, 330, 0, 118, yaw),
               (190, 225, 165), "LD_RV_Cab", folder, yaw=yaw)
    spawn_mesh("cube", "GlassDark", offset(center, 428, 0, 158, yaw),
               (8, 195, 78), "LD_RV_Windshield", folder, yaw=yaw,
               cast_shadow=False)
    for side in (-1, 1):
        for i, dx in enumerate((-260, -60, 140)):
            spawn_mesh("cube", "GlassDark",
                       offset(center, dx, side * 124, 205, yaw),
                       (120, 6, 72), "LD_RV_Window%d_%d" % (side, i), folder,
                       yaw=yaw, cast_shadow=False)
        for dx in (-240, 330):
            spawn_mesh("cylinder", "Tire",
                       offset(center, dx, side * 112, 48, yaw),
                       (96, 96, 34), "LD_RV_Wheel_%d_%d" % (dx, side), folder,
                       yaw=yaw, roll=90)
    spawn_mesh("cube", "CanvasOlive", offset(center, -120, 0, 322, yaw),
               (300, 180, 55), "LD_RV_RoofCargo", folder, yaw=yaw + 4)
    spawn_mesh("cube", "MetalGrey", offset(center, 210, -128, 150, yaw),
               (95, 6, 205), "LD_RV_Door", folder, yaw=yaw)
    # 剧情碎片：遗留信件（压在车门边木箱上）
    spawn_mesh("cube", "WoodCamp", offset(center, 230, -210, 32, yaw),
               (72, 72, 64), "LD_RV_Crate", folder, yaw=yaw + 12)
    letter_loc = offset(center, 230, -210, 67, yaw)
    spawn_mesh("cube", "Paper", letter_loc, (34, 24, 2),
               "LD_Story_Letter_RV", "LD/Story", yaw=yaw + 24,
               cast_shadow=False, collision_profile="NoCollision",
               tags=["LD_StoryFragment", "LD_Story_Letter"])
    spawn_marker("LD_Story_Letter_Marker",
                 vec(letter_loc.x, letter_loc.y, 140), "LD/Story",
                 ["LD_StoryFragment", "LD_Story_Letter"])


def build_watchtower(center, yaw):
    folder = "LD/Camp/Tower"
    for sx in (-1, 1):
        for sy in (-1, 1):
            spawn_mesh("cylinder", "WoodDead",
                       offset(center, sx * 105, sy * 105, 260, yaw),
                       (20, 20, 560), "LD_Tower_Leg%d%d" % (sx, sy), folder,
                       yaw=yaw, pitch=sy * 7, roll=-sx * 7)
    spawn_mesh("cube", "WoodCamp", offset(center, 0, 0, 545, yaw),
               (330, 330, 18), "LD_Tower_Platform", folder, yaw=yaw)
    for side in (-1, 1):
        if side == -1:
            # 西栏杆中段留 150cm 口：攀爬梯（CLIMBABLE_PLACEMENTS
            # Climb_Camp_Tower）在西侧，顶部翻越从此口进平台，
            # 不穿栏杆。两段各长 90、中心 y=+-120。
            for seg in (-1, 1):
                spawn_mesh("cube", "WoodDead",
                           offset(center, side * 160, seg * 120, 620, yaw),
                           (10, 90, 85),
                           "LD_Tower_RailX%d_%d" % (side, seg), folder,
                           yaw=yaw)
        else:
            spawn_mesh("cube", "WoodDead",
                       offset(center, side * 160, 0, 620, yaw),
                       (10, 330, 85), "LD_Tower_RailX%d" % side, folder,
                       yaw=yaw)
        spawn_mesh("cube", "WoodDead", offset(center, 0, side * 160, 620, yaw),
                   (330, 10, 85), "LD_Tower_RailY%d" % side, folder, yaw=yaw)
    for sx in (-1, 1):
        for sy in (-1, 1):
            spawn_mesh("cylinder", "WoodDead",
                       offset(center, sx * 145, sy * 145, 700, yaw),
                       (12, 12, 300), "LD_Tower_RoofPost%d%d" % (sx, sy),
                       folder, yaw=yaw)
    spawn_mesh("cone", "Rust", offset(center, 0, 0, 920, yaw),
               (520, 520, 170), "LD_Tower_Roof", folder, yaw=yaw)
    # 爬梯视觉与玩法由 ALDClimbable（Climb_Camp_Tower，
    # place_climbables 幂等摆放）自带拼装提供：梯面在塔西侧
    # 局部 x=-185（世界 x=1135）、平台顶 Z=554。此处不再摆
    # 场景梯，避免与攀爬物双份几何重叠。


def build_campfire(center):
    """篝火：石圈+柴堆+余烬（自发光）。暖光点光源在灯光段统一放。"""
    folder = "LD/Camp/Campfire"
    stones = []
    for i in range(12):
        ang = i / 12.0 * math.tau
        stones.append((vec(center.x + math.cos(ang) * 95,
                           center.y + math.sin(ang) * 95, 16),
                       rot(yaw=RNG.uniform(0, 360)),
                       vec(0.42, 0.38, 0.34)))
    spawn_ismc("sphere", "Rock", stones, "LD_Campfire_Stones", folder,
               cull_end_cm=6000)
    for i in range(6):
        ang = i * 60 + 18
        spawn_mesh("cylinder", "WoodDead",
                   offset(center, math.cos(math.radians(ang)) * 34,
                          math.sin(math.radians(ang)) * 34, 26, 0),
                   (15, 15, 105), "LD_Campfire_Log%d" % i, folder,
                   yaw=ang, pitch=62)
    spawn_mesh("sphere", "CoalEmissive", vec(center.x, center.y, 14),
               (95, 95, 34), "LD_Campfire_Coals", folder, cast_shadow=False,
               collision_profile="NoCollision")
    # 坐凳圆木 + 铁锅架
    for i, ang in enumerate((35, 150, 265)):
        spawn_mesh("cylinder", "WoodCamp",
                   offset(center, math.cos(math.radians(ang)) * 215,
                          math.sin(math.radians(ang)) * 215, 26, 0),
                   (46, 46, 190), "LD_Campfire_SeatLog%d" % i, folder,
                   yaw=ang + 90, roll=90)
    spawn_marker("LD_FX_CampfireSmoke", vec(center.x, center.y, 260),
                 "LD/FX", ["LD_FX", "LD_FX_Smoke"])
    spawn_marker("LD_FX_CampfireEmbers", vec(center.x, center.y, 90),
                 "LD/FX", ["LD_FX", "LD_FX_Embers"])


def build_fence():
    """营地围墙：木桩 ISMC + 横杆 + 南门（半开铁门）。南边留 4m 门洞。"""
    folder = "LD/Camp/Fence"
    posts = []
    half = CAMP_HALF_CM
    step = 260
    coords = list(range(-half, half + 1, step))
    for c in coords:
        for x, y in ((half, c), (-half, c), (c, half), (c, -half)):
            if x == -half and abs(y) < 230:
                continue  # 南门门洞
            posts.append((vec(x, y, 125), rot(yaw=RNG.uniform(-4, 4),
                                              pitch=RNG.uniform(-2.5, 2.5)),
                          vec(0.20, 0.20, 2.55)))
    spawn_ismc("cube", "WoodDead", posts, "LD_Fence_Posts", folder,
               cull_end_cm=22000)
    # 横杆：整边长杆（南边分两段避开门洞）
    for z in (85, 185):
        spawn_mesh("cube", "WoodDead", vec(half, 0, z), (12, half * 2, 14),
                   "LD_Fence_RailN_%d" % z, folder)
        spawn_mesh("cube", "WoodDead", vec(0, half, z), (half * 2, 12, 14),
                   "LD_Fence_RailE_%d" % z, folder)
        spawn_mesh("cube", "WoodDead", vec(0, -half, z), (half * 2, 12, 14),
                   "LD_Fence_RailW_%d" % z, folder)
        seg_len = half - 230
        for side in (-1, 1):
            spawn_mesh("cube", "WoodDead",
                       vec(-half, side * (230 + seg_len / 2.0), z),
                       (12, seg_len, 14), "LD_Fence_RailS%d_%d" % (side, z),
                       folder)
    # 半开的锈铁门 + 门柱
    for side in (-1, 1):
        spawn_mesh("cube", "WoodCamp", vec(-half, side * 235, 150),
                   (26, 26, 300), "LD_Gate_Post%d" % side, folder)
        spawn_mesh("cube", "Rust", vec(-half - 95, side * 150, 105),
                   (8, 205, 190), "LD_Gate_Panel%d" % side, folder,
                   yaw=side * -38)
    # 门口警示牌（涂鸦剧情的营地侧呼应，文字靠真实贴图）
    spawn_mesh("cube", "PaintWhiteFaded", vec(-half - 30, 330, 175),
               (6, 120, 80), "LD_Gate_Sign", folder, yaw=-12)


# ----------------------------------------------------------------------------
# 废墟 / 高架 / 废车 / 广告牌（末世场景件）
# ----------------------------------------------------------------------------
def build_ruin(center, yaw, label, width=1500, depth=1100, floors=3,
               graffiti=False):
    """废墟楼：残墙分段高低错落、楼板断口、倾斜倒塌板、柱子、瓦砾由散布补。"""
    folder = "LD/Ruins"
    floor_h = 330
    wall_t = 26
    # 四面墙：每面切 4 段，高度随机残缺；一面墙整段缺失露出内部
    sides = [("N", width / 2, 0, True), ("S", -width / 2, 0, True),
             ("E", 0, depth / 2, False), ("W", 0, -depth / 2, False)]
    for side_name, cx, cy, along_y in sides:
        length = depth if along_y else width
        seg = length / 4.0
        for i in range(4):
            if side_name == "S" and i in (1, 2):
                continue  # 南墙大洞口，入口
            h = floor_h * floors * RNG.uniform(0.35, 1.0)
            if side_name == "N" and i == 0:
                h *= 0.45  # 一角塌陷
            along = -length / 2 + seg * (i + 0.5)
            dx, dy = (cx, along) if along_y else (along, cy)
            size = (wall_t, seg - 6, h) if along_y else (seg - 6, wall_t, h)
            mat = "Concrete" if (i % 2 == 0) else "ConcreteDark"
            spawn_mesh("cube", mat, offset(center, dx, dy, h / 2, yaw), size,
                       "%s_Wall%s%d" % (label, side_name, i), folder, yaw=yaw,
                       lightmap_res=128)
            # 窗洞暗片：贴在残墙上假装破窗（真实版用带洞模型/贴图）
            if h > floor_h * 1.4 and RNG.random() < 0.8:
                wz = floor_h * RNG.choice((1, 2)) - 60
                if along_y:
                    wsize, wdx, wdy = (6, 120, 150), dx + (16 if cx > 0 else -16), dy
                else:
                    wsize, wdx, wdy = (120, 6, 150), dx, dy + (16 if cy > 0 else -16)
                spawn_mesh("cube", "GlassDark",
                           offset(center, wdx, wdy, wz, yaw), wsize,
                           "%s_Window%s%d" % (label, side_name, i), folder,
                           yaw=yaw, cast_shadow=False,
                           collision_profile="NoCollision")
    # 残存楼板（半幅）+ 倒塌斜板靠墙
    for f in range(1, floors):
        spawn_mesh("cube", "ConcreteDark",
                   offset(center, width * 0.18, 0, f * floor_h, yaw),
                   (width * 0.6, depth - 40, 24),
                   "%s_Slab%d" % (label, f), folder, yaw=yaw, lightmap_res=128)
    spawn_mesh("cube", "Concrete", offset(center, -width / 2 - 260, 120, 210, yaw),
               (640, 520, 26), label + "_CollapsedSlab", folder,
               yaw=yaw + 14, pitch=38)
    # 露筋柱子
    for i, (dx, dy) in enumerate(((width * 0.3, depth * 0.3),
                                  (width * 0.3, -depth * 0.3),
                                  (-width * 0.3, depth * 0.3))):
        h = floor_h * RNG.uniform(1.2, floors)
        spawn_mesh("cube", "ConcreteDark", offset(center, dx, dy, h / 2, yaw),
                   (42, 42, h), "%s_Column%d" % (label, i), folder, yaw=yaw)
    if graffiti:
        # 剧情碎片：墙面涂鸦（南墙残段外侧，褪色红/白漆条占位，文字靠贴图）
        g_loc = offset(center, -width / 2 - 22, depth * 0.32, 190, yaw)
        spawn_mesh("cube", "PaintRedFaded", g_loc, (6, 460, 150),
                   "LD_Story_Graffiti_Ruin01", "LD/Story", yaw=yaw,
                   cast_shadow=False, collision_profile="NoCollision",
                   tags=["LD_StoryFragment", "LD_Story_Graffiti"])
        spawn_mesh("cube", "PaintWhiteFaded",
                   offset(center, -width / 2 - 26, depth * 0.32, 120, yaw),
                   (6, 380, 42), "LD_Story_Graffiti_Stripe", "LD/Story",
                   yaw=yaw, cast_shadow=False, collision_profile="NoCollision")
        spawn_marker("LD_Story_Graffiti_Marker",
                     vec(g_loc.x, g_loc.y, 220), "LD/Story",
                     ["LD_StoryFragment", "LD_Story_Graffiti"])


def build_wrecked_car(center, yaw, label, mat_name, flipped=False, tilt=0.0):
    """废弃车辆：车身/车厢/轮胎/锈裙，个别翻倒或倾斜。"""
    folder = "LD/Wrecks"
    body_z = 62 if not flipped else 95
    roll = 168 if flipped else tilt
    spawn_mesh("cube", mat_name, offset(center, 0, 0, body_z, yaw),
               (440, 185, 78), label + "_Body", folder, yaw=yaw, roll=roll)
    spawn_mesh("cube", "GlassDark", offset(center, -25, 0, body_z + 58, yaw),
               (225, 168, 62), label + "_Cabin", folder, yaw=yaw, roll=roll)
    spawn_mesh("cube", "Rust", offset(center, 150, 0, body_z - 22, yaw),
               (150, 188, 30), label + "_RustFront", folder, yaw=yaw, roll=roll)
    if not flipped:
        for dx in (-150, 150):
            for side in (-1, 1):
                if RNG.random() < 0.2:
                    continue  # 个别轮胎被拆走
                spawn_mesh("cylinder", "Tire",
                           offset(center, dx, side * 88, 36, yaw),
                           (72, 72, 28), "%s_Wheel%d_%d" % (label, dx, side),
                           folder, yaw=yaw, roll=90)
    # 敞开的车门
    spawn_mesh("cube", mat_name, offset(center, 30, -128, body_z + 8, yaw),
               (105, 6, 78), label + "_DoorOpen", folder, yaw=yaw + 52,
               roll=roll)


def build_overpass():
    """倒塌高架：横跨南边公路（X=-9000），中段塌落压在路上，两端残桥。"""
    folder = "LD/Ruins/Overpass"
    cx = -9000
    deck_z = 640
    # 东西两段残存桥面（沿 Y 方向）
    for side, cy, length in ((-1, -2600, 3600), (1, 2700, 3400)):
        spawn_mesh("cube", "Concrete", vec(cx, cy, deck_z),
                   (980, length, 55), "LD_Overpass_Deck%d" % side, folder,
                   lightmap_res=128)
        for rail_x in (-470, 470):
            if side == 1 and rail_x == -470:
                # 东段桥面西栏杆在 y=2700 处留 220cm 口：攀爬梯
                # （CLIMBABLE_PLACEMENTS Climb_Overpass_Deck）
                # 顶部翻越从此口上桥面，不穿栏杆。桥面 y 范围
                # 1000..4400，两段为 1000..2590 与 2810..4400。
                for seg_cy, seg_len in ((1795, 1590), (3605, 1590)):
                    spawn_mesh("cube", "ConcreteDark",
                               vec(cx + rail_x, seg_cy, deck_z + 62),
                               (28, seg_len, 72),
                               "LD_Overpass_Rail%d_%d_%d"
                               % (side, rail_x, seg_cy), folder)
                continue
            spawn_mesh("cube", "ConcreteDark", vec(cx + rail_x, cy, deck_z + 62),
                       (28, length, 72), "LD_Overpass_Rail%d_%d" % (side, rail_x),
                       folder)
        # 桥墩（个别断裂只剩半截）
        for py in (cy - length / 2 + 500, cy + length / 2 - 500):
            broken = (side == 1 and py < cy)
            h = deck_z - 30 if not broken else 300
            spawn_mesh("cube", "ConcreteDark", vec(cx, py, h / 2),
                       (150, 150, h), "LD_Overpass_Pier%d_%d" % (side, int(py)),
                       folder)
    # 塌落中段：斜搭在公路上形成天然路障/掩体
    spawn_mesh("cube", "Concrete", vec(cx + 120, 60, 265), (980, 1750, 55),
               "LD_Overpass_CollapsedDeck", folder, yaw=6, roll=17,
               lightmap_res=128)
    spawn_mesh("cube", "ConcreteDark", vec(cx - 420, -520, 120),
               (420, 380, 240), "LD_Overpass_RubbleBlock", folder, yaw=24)
    # 桥面上的废车 + 桥下废车
    build_wrecked_car(vec(cx - 180, -2100, deck_z + 28), 96,
                      "LD_WreckCar_OverpassTop", "CarRedFaded")
    build_wrecked_car(vec(cx + 640, 780, 0), -38,
                      "LD_WreckCar_OverpassUnder", "CarBlueFaded", tilt=7)
    spawn_marker("LD_FX_Dust_Overpass", vec(cx, 0, 420), "LD/FX",
                 ["LD_FX", "LD_FX_Dust"])


def build_billboard(center, yaw, label, story=False):
    """破损广告牌：双柱+倾斜面板+褪色画面条+锈边。公路边一块兼剧情埋点。"""
    folder = "LD/Story" if story else "LD/Ruins"
    for side in (-1, 1):
        spawn_mesh("cylinder", "RustDark",
                   offset(center, 0, side * 260, 330, yaw), (26, 26, 660),
                   label + "_Pole%d" % side, folder, yaw=yaw,
                   pitch=side * 2.5)
    panel_loc = offset(center, 0, 0, 800, yaw)
    tags = ["LD_StoryFragment", "LD_Story_Billboard"] if story else None
    spawn_mesh("cube", "BillboardFaded", panel_loc, (18, 980, 340),
               label, folder, yaw=yaw, roll=4.5, tags=tags, lightmap_res=128)
    # 褪色画面色块（旧广告构图占位，真实版换剧情贴图：战前广告/疏散通知）
    spawn_mesh("cube", "PaintRedFaded", offset(center, -14, -210, 845, yaw),
               (6, 420, 120), label + "_ArtRed", folder, yaw=yaw, roll=4.5,
               cast_shadow=False, collision_profile="NoCollision")
    spawn_mesh("cube", "PaintWhiteFaded", offset(center, -14, 190, 760, yaw),
               (6, 480, 90), label + "_ArtWhite", folder, yaw=yaw, roll=4.5,
               cast_shadow=False, collision_profile="NoCollision")
    spawn_mesh("cube", "Rust", offset(center, 0, 0, 615, yaw),
               (30, 1000, 26), label + "_RustEdge", folder, yaw=yaw, roll=4.5)
    if story:
        spawn_marker("LD_Story_Billboard_Marker",
                     vec(panel_loc.x, panel_loc.y, 300), "LD/Story",
                     ["LD_StoryFragment", "LD_Story_Billboard"])


def build_radio_tower(center):
    """远处电台塔地标（剪影）：四腿收分+横杆+天线+红色信标，剧情远景锚点。"""
    folder = "LD/Ruins"
    height = 4200
    for sx in (-1, 1):
        for sy in (-1, 1):
            spawn_mesh("cube", "RustDark",
                       vec(center.x + sx * 190, center.y + sy * 190, height / 2),
                       (26, 26, height), "LD_RadioTower_Leg%d%d" % (sx, sy),
                       folder, pitch=sy * 4.2, roll=-sx * 4.2)
    for i, z in enumerate((700, 1500, 2300, 3100, 3900)):
        span = 560 - i * 62
        spawn_mesh("cube", "RustDark", vec(center.x, center.y, z),
                   (span, 18, 18), "LD_RadioTower_CrossX%d" % i, folder)
        spawn_mesh("cube", "RustDark", vec(center.x, center.y, z),
                   (18, span, 18), "LD_RadioTower_CrossY%d" % i, folder)
    spawn_mesh("cylinder", "MetalGrey", vec(center.x, center.y, height + 420),
               (10, 10, 900), "LD_RadioTower_Antenna", folder)
    spawn_mesh("sphere", "BeaconRed", vec(center.x, center.y, height + 880),
               (42, 42, 42), "LD_RadioTower_Beacon", folder, cast_shadow=False,
               collision_profile="NoCollision",
               tags=["LD_StoryFragment", "LD_Story_RadioTower"])
    spawn_marker("LD_Story_RadioTower_Marker",
                 vec(center.x, center.y, 240), "LD/Story",
                 ["LD_StoryFragment", "LD_Story_RadioTower"])


def build_power_line():
    """沿公路电线杆 + 下垂电线；一根断杆倾斜，断口留电火花点光源（灯光段）。"""
    folder = "LD/Ruins/PowerLine"
    pole_x = list(range(-3200, -18001, -2600))
    tops = []
    broken_x = -11400
    for x in pole_x:
        broken = (x == broken_x)
        tilt = 21 if broken else RNG.uniform(-2, 2)
        h = 620 if broken else 780
        spawn_mesh("cylinder", "WoodDead", vec(x, 680, h / 2), (20, 20, h),
                   "LD_PowerPole_%d" % x, folder, pitch=tilt)
        spawn_mesh("cube", "WoodDead", vec(x, 680, h - 55), (14, 230, 14),
                   "LD_PowerPole_Cross_%d" % x, folder, pitch=tilt)
        tops.append((x, 680, h - 40, broken))
    # 电线：相邻杆顶两段下垂线（细圆柱近似，真实版换 Cable 组件/样条）
    for (x1, y1, z1, b1), (x2, y2, z2, b2) in zip(tops, tops[1:]):
        if b1 or b2:
            continue  # 断杆两侧电线已坠地
        mid = vec((x1 + x2) / 2.0, y1, min(z1, z2) - 130)
        for (ax, az), (bx, bz) in (((x1, z1), (mid.x, mid.z)),
                                   ((mid.x, mid.z), (x2, z2))):
            length = math.hypot(bx - ax, bz - az)
            pitch = math.degrees(math.atan2(bz - az, bx - ax))
            spawn_mesh("cylinder", "Tire",
                       vec((ax + bx) / 2.0, y1, (az + bz) / 2.0),
                       (4, 4, length), "LD_PowerWire_%d_%d" % (ax, bx), folder,
                       pitch=90 - pitch, cast_shadow=False,
                       collision_profile="NoCollision")
    # 坠地电线 + 火花标记（点光源在灯光段，闪烁逻辑后续蓝图节流驱动）
    spawn_mesh("cylinder", "Tire", vec(broken_x + 260, 560, 26), (4, 4, 620),
               "LD_PowerWire_Fallen", folder, pitch=78, yaw=24,
               cast_shadow=False, collision_profile="NoCollision")
    spawn_marker("LD_FX_Spark_PowerLine", vec(broken_x + 430, 470, 60),
                 "LD/FX", ["LD_FX", "LD_FX_Spark"])
    return vec(broken_x + 430, 470, 70)  # 火花光源位置


def build_crows():
    """乌鸦占位：广告牌/废墟边缘几只静止剪影 + 群飞标记（Niagara 后续）。"""
    folder = "LD/FX"
    perches = [(-6900, 980, 985), (-6150, 980, 975), (6380, -3980, 1010),
               (6520, -3850, 990), (1290, 1290, 1015)]
    for i, (x, y, z) in enumerate(perches):
        yaw = RNG.uniform(0, 360)
        spawn_mesh("sphere", "CrowBlack", vec(x, y, z), (38, 20, 22),
                   "LD_Crow_%d" % i, folder, yaw=yaw, cast_shadow=False,
                   collision_profile="NoCollision", tags=["LD_AmbientCrow"])
        spawn_mesh("cone", "CrowBlack",
                   offset(vec(x, y, z), -26, 0, 6, yaw), (14, 14, 34),
                   "LD_CrowTail_%d" % i, folder, yaw=yaw, pitch=-72,
                   cast_shadow=False, collision_profile="NoCollision")
    spawn_marker("LD_FX_CrowFlock_Ruins", vec(6800, -4200, 1600), folder,
                 ["LD_FX", "LD_FX_Crows"])
    spawn_marker("LD_FX_WindDebris_Road", vec(-5200, 0, 160), folder,
                 ["LD_FX", "LD_FX_WindDebris"])
    spawn_marker("LD_FX_Dust_Ruin01", vec(6500, -4500, 320), folder,
                 ["LD_FX", "LD_FX_Dust"])


# ----------------------------------------------------------------------------
# 地面 / 公路 / 散布（枯树、岩石、枯草、裂地、积水、瓦砾）
# ----------------------------------------------------------------------------
RUIN_CENTERS = [(6500, -4500), (-7500, 5500), (9200, 7200),
                (-6200, -8200), (2400, -11200)]


def _scatter_ok(x, y, camp_clear=2150, ruin_clear=1750):
    if abs(x) < camp_clear and abs(y) < camp_clear:
        return False  # 营地内不散布
    if x < -1500 and abs(y) < 620:
        return False  # 南边公路走廊留空
    if abs(x + 9000) < 900 and abs(y) < 5200:
        return False  # 高架范围
    for rx, ry in RUIN_CENTERS:
        if math.hypot(x - rx, y - ry) < ruin_clear:
            return False
    return True


def _sample_points(count, r_min, r_max, **kwargs):
    pts = []
    guard = count * 40
    while len(pts) < count and guard > 0:
        guard -= 1
        ang = RNG.uniform(0, math.tau)
        radius = RNG.uniform(r_min, r_max)
        x, y = math.cos(ang) * radius, math.sin(ang) * radius
        if _scatter_ok(x, y, **kwargs):
            pts.append((x, y))
    return pts


def build_ground_and_road():
    folder = "LD/Ground"
    # 大地面：扁盒（有厚度防穿帮），顶面 z=0。真实版换 Landscape/地形网格+2K 材质
    spawn_mesh("cube", "GroundDry", vec(0, 0, -50),
               (GROUND_SIZE_CM, GROUND_SIZE_CM, 100), "LD_Ground", folder,
               cast_shadow=False, lightmap_res=256)
    # 营地夯土坪 + 公路（破损沥青带，裂缝/积水散布在其上）
    spawn_mesh("cylinder", "Dirt", vec(0, 0, 3), (4600, 4600, 6),
               "LD_CampGroundPatch", folder, cast_shadow=False,
               collision_profile="NoCollision", lightmap_res=128)
    spawn_mesh("cube", "AsphaltCracked", vec(-10800, 0, 4), (18200, 760, 8),
               "LD_Road_South", folder, cast_shadow=False,
               collision_profile="NoCollision", lightmap_res=128)
    spawn_mesh("cube", "Dirt", vec(-1950, 0, 3), (700, 520, 6),
               "LD_Road_CampApron", folder, cast_shadow=False,
               collision_profile="NoCollision")
    # 公路褪色中线残段
    dashes = []
    for x in range(-2600, -19600, -620):
        if RNG.random() < 0.35:
            continue  # 磨损缺失
        dashes.append((vec(x, 0, 10), rot(), vec(2.6, 0.16, 0.03)))
    spawn_ismc("cube", "PaintWhiteFaded", dashes, "LD_Road_CenterDashes",
               folder, cast_shadow=False, collision_profile="NoCollision",
               cull_end_cm=20000)


def build_scatter():
    folder = "LD/Scatter"
    # 枯树为主（约六成无叶）+ 稀疏灰绿树冠；树干有碰撞、树冠无碰撞
    tree_pts = _sample_points(230, 2500, 18800)
    trunks, canopies, branches = [], [], []
    for x, y in tree_pts:
        h = RNG.uniform(420, 760)
        tilt_p, tilt_r = RNG.uniform(-4, 4), RNG.uniform(-4, 4)
        trunks.append((vec(x, y, h / 2), rot(pitch=tilt_p, yaw=RNG.uniform(0, 360),
                                             roll=tilt_r),
                       vec(0.34, 0.34, h / 100.0)))
        if RNG.random() < 0.42:
            s = RNG.uniform(2.6, 4.4)
            canopies.append((vec(x, y, h + s * 42),
                             rot(yaw=RNG.uniform(0, 360)),
                             vec(s, s, s * 1.25)))
        else:
            for _ in range(3):  # 枯枝：斜伸细圆柱
                byaw = RNG.uniform(0, 360)
                blen = RNG.uniform(150, 260)
                branches.append((
                    vec(x + math.cos(math.radians(byaw)) * blen * 0.32,
                        y + math.sin(math.radians(byaw)) * blen * 0.32,
                        h * RNG.uniform(0.72, 0.95)),
                    rot(pitch=RNG.uniform(38, 58), yaw=byaw),
                    vec(0.09, 0.09, blen / 100.0)))
    spawn_ismc("cylinder", "TrunkDead", trunks, "LD_Scatter_TreeTrunks",
               folder, cull_end_cm=19000)
    spawn_ismc("cone", "CanopySparse", canopies, "LD_Scatter_TreeCanopies",
               folder, collision_profile="NoCollision", cull_end_cm=17000)
    spawn_ismc("cylinder", "TrunkDead", branches, "LD_Scatter_DeadBranches",
               folder, cast_shadow=False, collision_profile="NoCollision",
               cull_end_cm=13000)
    # 岩石 / 枯草丛 / 灌木
    rocks = [(vec(x, y, RNG.uniform(8, 30)), rot(yaw=RNG.uniform(0, 360)),
              vec(s, s * RNG.uniform(0.7, 1.1), s * 0.62))
             for x, y in _sample_points(130, 2300, 19000)
             for s in (RNG.uniform(0.5, 2.1),)]
    spawn_ismc("sphere", "Rock", rocks, "LD_Scatter_Rocks", folder,
               cull_end_cm=15000)
    grass = [(vec(x, y, 26), rot(yaw=RNG.uniform(0, 360)),
              vec(s, s, s * 1.15))
             for x, y in _sample_points(520, 2050, 17500)
             for s in (RNG.uniform(0.45, 0.95),)]
    spawn_ismc("cone", "GrassDry", grass, "LD_Scatter_DryGrass", folder,
               cast_shadow=False, collision_profile="NoCollision",
               cull_end_cm=7000)
    bushes = [(vec(x, y, 42), rot(yaw=RNG.uniform(0, 360)),
               vec(s, s, s * 0.72))
              for x, y in _sample_points(90, 2300, 18000)
              for s in (RNG.uniform(0.9, 1.7),)]
    spawn_ismc("sphere", "CanopySparse", bushes, "LD_Scatter_Bushes", folder,
               collision_profile="NoCollision", cull_end_cm=11000)
    # 裂地：暗色裂缝条（公路与荒野），真实版换裂缝贴花/地形材质混合
    cracks = []
    for _ in range(46):
        x = RNG.uniform(-19500, -2400)
        y = RNG.uniform(-330, 330)
        cracks.append((vec(x, y, 11), rot(yaw=RNG.uniform(-50, 50)),
                       vec(RNG.uniform(2.2, 6.5), RNG.uniform(0.08, 0.22), 0.03)))
    for x, y in _sample_points(70, 2200, 18500):
        cracks.append((vec(x, y, 4), rot(yaw=RNG.uniform(0, 360)),
                       vec(RNG.uniform(1.8, 5.5), RNG.uniform(0.08, 0.20), 0.03)))
    spawn_ismc("cube", "Crack", cracks, "LD_Scatter_GroundCracks", folder,
               cast_shadow=False, collision_profile="NoCollision",
               cull_end_cm=12000)
    # 积水：反光扁圆片（公路低洼+废墟边+营地外），夜晚映篝火/月光
    puddles = []
    for _ in range(9):
        puddles.append((vec(RNG.uniform(-18000, -3000), RNG.uniform(-300, 300), 12),
                        rot(yaw=RNG.uniform(0, 360)),
                        vec(RNG.uniform(2.4, 5.2), RNG.uniform(1.6, 3.4), 0.04)))
    for x, y in _sample_points(10, 2300, 16000):
        puddles.append((vec(x, y, 5), rot(yaw=RNG.uniform(0, 360)),
                        vec(RNG.uniform(2.0, 4.6), RNG.uniform(1.4, 3.0), 0.04)))
    spawn_ismc("cylinder", "Puddle", puddles, "LD_Scatter_Puddles", folder,
               cast_shadow=False, collision_profile="NoCollision",
               cull_end_cm=14000)
    # 瓦砾：废墟与高架周边碎石块
    rubble = []
    for rx, ry in RUIN_CENTERS + [(-9000, 0)]:
        for _ in range(55):
            ang, rad = RNG.uniform(0, math.tau), RNG.uniform(500, 1650)
            s = RNG.uniform(0.25, 1.05)
            rubble.append((vec(rx + math.cos(ang) * rad,
                               ry + math.sin(ang) * rad, s * 22),
                           rot(pitch=RNG.uniform(-24, 24),
                               yaw=RNG.uniform(0, 360),
                               roll=RNG.uniform(-24, 24)),
                           vec(s, s * 0.8, s * 0.55)))
    spawn_ismc("cube", "ConcreteDark", rubble, "LD_Scatter_Rubble", folder,
               cull_end_cm=13000)


# ----------------------------------------------------------------------------
# 光照 / 天空 / 雾 / 后处理（末世压抑色调；营地暖光 vs 外界冷灰）
# ----------------------------------------------------------------------------
def build_lighting(spark_loc):
    folder = "LD/Lighting"
    # 太阳：低角度惨白阳光、长阴影。Movable——ALDDayNightCycle 运行时驱动角度；
    # 烘焙 GI 不含太阳直射（架构：烘焙全局光 + 动态太阳，见 MobileArchitecture）
    sun = spawn_actor(unreal.DirectionalLight, vec(0, 0, 6000),
                      rot(pitch=-27, yaw=-42), "LD_Sun", folder)
    sun_comp = sun.get_component_by_class(unreal.DirectionalLightComponent)
    if sun_comp is not None:
        set_prop(sun_comp, "mobility", unreal.ComponentMobility.MOVABLE)
        set_prop(sun_comp, "intensity", 2.6)
        set_prop(sun_comp, "light_color",
                 unreal.Color(242, 236, 224, 255))  # 惨白微暖，非金黄
        set_prop(sun_comp, "atmosphere_sun_light", True)
        set_prop(sun_comp, "atmosphere_sun_light_index", 0)
        # 手机动态阴影距离：只保营地+近景长阴影，远景靠烘焙/AO 压暗
        set_prop(sun_comp, "dynamic_shadow_distance_movable_light", 9000.0)
        set_prop(sun_comp, "cascade_distribution_exponent", 2.2)
        try:
            sun_comp.set_cast_shadows(True)
        except Exception as exc:  # noqa: BLE001
            warn("太阳 set_cast_shadows 失败: %s" % exc)
    # 天空光：灰蒙环境光。Stationary+捕获场景；昼夜强度由 ALDDayNightCycle 调
    sky_light = spawn_actor(unreal.SkyLight, vec(0, 0, 3000), rot(),
                            "LD_SkyLight", folder)
    sky_comp = sky_light.get_component_by_class(unreal.SkyLightComponent)
    if sky_comp is not None:
        set_prop(sky_comp, "mobility", unreal.ComponentMobility.STATIONARY)
        set_prop(sky_comp, "intensity", 0.75)
        set_prop(sky_comp, "light_color", unreal.Color(178, 182, 176, 255))
        set_prop(sky_comp, "real_time_capture", False)  # 手机不做实时捕获
    # 大气：加大米氏散射=尘霾灰蒙天空（属性名按 UE5.5，失败走默认值）
    atmo = spawn_actor(unreal.SkyAtmosphere, vec(0, 0, 0), rot(),
                       "LD_SkyAtmosphere", folder)
    atmo_comp = atmo.get_component_by_class(unreal.SkyAtmosphereComponent)
    if atmo_comp is not None:
        set_prop(atmo_comp, "rayleigh_scattering_scale", 0.028)
        set_prop(atmo_comp, "mie_scattering_scale", 0.012)
        set_prop(atmo_comp, "mie_absorption_scale", 0.0022)
        set_prop(atmo_comp, "mie_anisotropy", 0.72)
        set_prop(atmo_comp, "other_absorption_scale", 0.0018)
    # 指数高度雾：灰黄尘霾 + 体积雾（均衡档开、流畅档靠 cvar 关，见指南）
    fog = spawn_actor(unreal.ExponentialHeightFog, vec(0, 0, 0), rot(),
                      "LD_DustFog", folder)
    fog_comp = fog.get_component_by_class(unreal.ExponentialHeightFogComponent)
    if fog_comp is not None:
        set_prop(fog_comp, "fog_density", 0.0042)
        set_prop(fog_comp, "fog_height_falloff", 0.16)
        set_prop(fog_comp, "fog_inscattering_color",
                 unreal.LinearColor(0.46, 0.43, 0.36, 1.0))  # 灰黄尘霾
        set_prop(fog_comp, "directional_inscattering_exponent", 6.0)
        set_prop(fog_comp, "directional_inscattering_start_distance", 4000.0)
        set_prop(fog_comp, "directional_inscattering_color",
                 unreal.LinearColor(0.55, 0.50, 0.40, 1.0))
        set_prop(fog_comp, "enable_volumetric_fog", True)
        set_prop(fog_comp, "volumetric_fog_scattering_distribution", 0.35)
        set_prop(fog_comp, "volumetric_fog_extinction_scale", 1.15)
        set_prop(fog_comp, "volumetric_fog_albedo",
                 unreal.Color(196, 188, 168, 255))
    # 篝火暖光：营地安全感锚点，与外界冷灰强对比。不投阴影（手机预算）
    fire = spawn_actor(unreal.PointLight, vec(0, 0, 130), rot(),
                       "LD_CampfireLight", folder)
    fire_comp = fire.get_component_by_class(unreal.PointLightComponent)
    if fire_comp is not None:
        set_prop(fire_comp, "mobility", unreal.ComponentMobility.MOVABLE)
        set_prop(fire_comp, "intensity", 2600.0)  # 物理单位 candela，占位待调
        set_prop(fire_comp, "light_color", unreal.Color(255, 146, 64, 255))
        set_prop(fire_comp, "attenuation_radius", 1500.0)
        set_prop(fire_comp, "source_radius", 42.0)
        set_prop(fire_comp, "soft_source_radius", 30.0)
        try:
            fire_comp.set_cast_shadows(False)
        except Exception as exc:  # noqa: BLE001
            warn("篝火光 set_cast_shadows 失败: %s" % exc)
    # 木屋油灯暖光（小半径，夜晚窗口透光感）
    lantern = spawn_actor(unreal.PointLight, vec(650, -760, 210), rot(),
                          "LD_CabinLanternLight", folder)
    lan_comp = lantern.get_component_by_class(unreal.PointLightComponent)
    if lan_comp is not None:
        set_prop(lan_comp, "mobility", unreal.ComponentMobility.MOVABLE)
        set_prop(lan_comp, "intensity", 650.0)
        set_prop(lan_comp, "light_color", unreal.Color(255, 178, 102, 255))
        set_prop(lan_comp, "attenuation_radius", 850.0)
        try:
            lan_comp.set_cast_shadows(False)
        except Exception as exc:  # noqa: BLE001
            warn("油灯 set_cast_shadows 失败: %s" % exc)
    # 断线电火花冷白点光：小半径不投阴影；闪烁由后续蓝图节流驱动
    # （规格：0.08~0.2s 随机脉冲、40m 外禁用，见 LevelGuide 氛围预算表）
    spark = spawn_actor(unreal.PointLight, spark_loc, rot(),
                        "LD_SparkLight", folder,
                        tags=["LD_FX", "LD_FX_Spark"])
    spark_comp = spark.get_component_by_class(unreal.PointLightComponent)
    if spark_comp is not None:
        set_prop(spark_comp, "mobility", unreal.ComponentMobility.MOVABLE)
        set_prop(spark_comp, "intensity", 900.0)
        set_prop(spark_comp, "light_color", unreal.Color(190, 216, 255, 255))
        set_prop(spark_comp, "attenuation_radius", 620.0)
        try:
            spark_comp.set_cast_shadows(False)
        except Exception as exc:  # noqa: BLE001
            warn("火花光 set_cast_shadows 失败: %s" % exc)
    build_post_process(folder)
    return sun, sky_light


def build_post_process(folder):
    """
    全局后处理（Unbound）：低饱和、冷灰阴影、轻微暗角+胶片颗粒。
    手机流畅档关颗粒/暗角的办法见 LevelGuide（sg.PostProcessQuality）。
    FPostProcessSettings 字段名按 UE5.5，逐项容错。
    """
    ppv = spawn_actor(unreal.PostProcessVolume, vec(0, 0, 300), rot(),
                      "LD_PostProcess_Apocalypse", folder)
    set_prop(ppv, "unbound", True)
    set_prop(ppv, "priority", 1.0)
    try:
        settings = ppv.get_editor_property("settings")
    except Exception as exc:  # noqa: BLE001
        warn("读取 PostProcess settings 失败: %s" % exc)
        return ppv

    def s4(r, g, b, a=1.0):
        return unreal.Vector4(float(r), float(g), float(b), float(a))

    overrides = [
        # 整体低饱和 + 微增对比，压掉网游鲜艳感
        ("override_color_saturation", True),
        ("color_saturation", s4(0.70, 0.70, 0.70)),
        ("override_color_contrast", True),
        ("color_contrast", s4(1.06, 1.06, 1.06)),
        # 阴影冷灰：阴影区降饱和、微偏青灰
        ("override_color_saturation_shadows", True),
        ("color_saturation_shadows", s4(0.55, 0.58, 0.62)),
        ("override_color_gain_shadows", True),
        ("color_gain_shadows", s4(0.92, 0.97, 1.05)),
        # 高光微暖灰黄（尘霾阳光），与篝火暖光呼应但不抢
        ("override_color_gain_highlights", True),
        ("color_gain_highlights", s4(1.04, 1.00, 0.92)),
        ("override_white_temp", True),
        ("white_temp", 6100.0),
        ("override_scene_color_tint", True),
        ("scene_color_tint", unreal.LinearColor(0.96, 0.98, 0.94, 1.0)),
        # 暗角 + 胶片颗粒（轻微；流畅档可关）
        ("override_vignette_intensity", True),
        ("vignette_intensity", 0.38),
        ("override_film_grain_intensity", True),
        ("film_grain_intensity", 0.16),
        ("override_film_grain_intensity_shadows", True),
        ("film_grain_intensity_shadows", 0.22),
        # 曝光：压一点高光保惨白天光不爆，夜晚靠篝火/手电读图
        ("override_auto_exposure_bias", True),
        ("auto_exposure_bias", -0.25),
        ("override_auto_exposure_min_brightness", True),
        ("auto_exposure_min_brightness", 0.35),
        ("override_auto_exposure_max_brightness", True),
        ("auto_exposure_max_brightness", 1.6),
    ]
    for prop, value in overrides:
        set_prop(settings, prop, value)
    set_prop(ppv, "settings", settings)
    return ppv


# ----------------------------------------------------------------------------
# 玩法 Actor：PlayerStart / 感染者 / 采集节点 / 昼夜 / NavMesh
# ----------------------------------------------------------------------------
def load_ld_class(path, display_name):
    cls = unreal.load_class(None, path)
    if cls is None:
        warn("类加载失败 %s（%s）：先确认工程 C++ 已编译成功" % (path, display_name))
    return cls


def build_gameplay(sun, sky_light):
    folder = "LD/Gameplay"
    # 出生点：营地南门内侧，面朝篝火（+X），开局即看到暖光锚点。
    # 坐标走 PLAYER_START_LOCATION 常量（与死亡重生点同口径，见顶部注释），
    # LD_PlayerStart tag 是 CampRespawnLocation=ZeroVector 时的运行时兜底依据。
    spawn_actor(unreal.PlayerStart, vec(*PLAYER_START_LOCATION), rot(yaw=0),
                "LD_PlayerStart_Camp", folder, tags=["LD_PlayerStart"])

    # 感染者：直接放 ALDInfectedCharacter（AutoPossessAI 已在 C++ 设好），
    # Tag 标记刷怪点，后续对象池刷怪系统按 Tag 接管。占位体+眼睛微光保夜晚可读性。
    infected_cls = load_ld_class(CLS_INFECTED, "感染者")
    infected_spots = [
        (5600, -3600, 210), (7200, -5400, -40),   # 废墟1周边
        (-8400, 8600, 150),                        # 公路北段西侧荒野
        (-8200, 1150, 20), (-9800, -1250, -160),   # 高架两端
        (8600, 6400, -120),                        # 废墟3
        (-5400, -7300, 60),                        # 废墟4
        (3200, -10400, 170),                       # 废墟5
        (-4300, 2600, -90),                        # 营地西北外围（夜袭方向）
    ]
    if infected_cls is not None:
        for i, (x, y, yaw) in enumerate(infected_spots):
            actor = spawn_actor(
                infected_cls, vec(x, y, 130), rot(yaw=yaw),
                "LD_InfectedSpawn_%02d" % i, folder,
                tags=["LD_InfectedSpawn"])
            if actor is not None:
                _add_infected_placeholder(actor)
    else:
        for i, (x, y, yaw) in enumerate(infected_spots):
            spawn_marker("LD_InfectedSpawn_%02d" % i, vec(x, y, 130), folder,
                         ["LD_InfectedSpawn"])

    # 采集节点：ALDGatherable，资源名与 LDPlayerCharacter 背包口径一致
    # （Wood/Stone/Scrap/Herb）。网格挂在其自带 Mesh 组件上并开 Visibility 碰撞，
    # 因为 Interact() 是 ECC_Visibility 射线判定。
    gather_cls = load_ld_class(CLS_GATHERABLE, "采集节点")
    gather_spots = [
        # (resource, amount, harvests, x, y, mesh, mat, size_cm, z)
        ("Wood", 3, 3, 2650, -1500, "cone", "CanopySparse", (260, 260, 520), 260),
        ("Wood", 3, 3, -2750, 1900, "cone", "CanopySparse", (240, 240, 480), 240),
        ("Wood", 3, 3, 2400, 2300, "cone", "CanopySparse", (280, 280, 560), 280),
        ("Wood", 4, 3, 5200, -2600, "cone", "CanopySparse", (300, 300, 600), 300),
        ("Stone", 3, 3, 2900, 900, "sphere", "Rock", (190, 170, 130), 45),
        ("Stone", 3, 3, -2500, -2350, "sphere", "Rock", (220, 190, 150), 55),
        ("Stone", 4, 3, -6800, 4600, "sphere", "Rock", (260, 230, 180), 65),
        ("Scrap", 2, 2, 6100, -4100, "cube", "Rust", (150, 110, 80), 40),
        ("Scrap", 2, 2, -8700, 620, "cube", "MetalGrey", (140, 100, 75), 38),
        ("Scrap", 3, 2, 8900, 6900, "cube", "RustDark", (170, 120, 90), 45),
        ("Scrap", 2, 2, -5900, -7700, "cube", "Rust", (145, 105, 80), 40),
        ("Herb", 2, 2, 2150, -650, "sphere", "CanopySparse", (85, 85, 60), 26),
        ("Herb", 2, 2, -2100, 1250, "sphere", "CanopySparse", (80, 80, 58), 24),
        ("Herb", 3, 2, 4300, 3300, "sphere", "CanopySparse", (95, 95, 66), 28),
        ("Herb", 2, 2, -3600, -3200, "sphere", "CanopySparse", (82, 82, 60), 25),
    ]
    if gather_cls is not None:
        counters = {}
        for resource, amount, harvests, x, y, mesh, mat, size, z in gather_spots:
            counters[resource] = counters.get(resource, 0) + 1
            label = "LD_Gather_%s_%02d" % (resource, counters[resource])
            actor = spawn_actor(gather_cls, vec(x, y, 0), rot(yaw=RNG.uniform(0, 360)),
                                label, folder, tags=["LD_Gatherable", "LD_Gather_" + resource])
            if actor is None:
                continue
            set_prop(actor, "resource_name", unreal.Name(resource))
            set_prop(actor, "amount_per_harvest", int(amount))
            set_prop(actor, "harvest_count", int(harvests))
            comp = actor.get_component_by_class(unreal.StaticMeshComponent)
            if comp is not None:
                _setup_mesh_component(comp, mesh, mat, True, "BlockAll",
                                      unreal.ComponentMobility.STATIC)
                comp.set_relative_scale3d(vec(size[0] / 100.0, size[1] / 100.0,
                                              size[2] / 100.0))
                try:
                    comp.set_relative_location(vec(0, 0, z))
                except Exception as exc:  # noqa: BLE001
                    warn("采集节点网格偏移失败 %s: %s" % (label, exc))

    # 昼夜循环：接上太阳/天空光引用（C++ Tick 驱动角度与强度）
    dn_cls = load_ld_class(CLS_DAY_NIGHT, "昼夜循环")
    if dn_cls is not None:
        dn = spawn_actor(dn_cls, vec(0, 0, 500), rot(),
                         "LD_DayNightCycle", folder, tags=["LD_DayNight"])
        if dn is not None:
            set_prop(dn, "sun", sun)
            set_prop(dn, "sky", sky_light)
            set_prop(dn, "day_length_seconds", DAY_LENGTH_SECONDS)
            # TimeOfDay 在 C++ 是 BlueprintReadOnly（默认 9.5 晨光开局），
            # 编辑器里尝试改到 8.2 让开局阳光更低、影子更长；失败不影响运行
            set_prop(dn, "time_of_day", 8.2)

    # NavMesh 覆盖可玩区（营地+公路+废墟，约 260m 见方）。
    # 注意：Python 放的 NavMeshBoundsVolume 可能不自动生成 RecastNavMesh，
    # 校验脚本会查；缺失时在编辑器里 Build > Build Paths 或删掉重放一个。
    nav = spawn_actor(unreal.NavMeshBoundsVolume, vec(-1500, 0, 600), rot(),
                      "LD_NavMeshBounds", folder, tags=["LD_NavMesh"])
    if nav is not None:
        scale = _navmesh_scale(nav, desired_cm=(26000, 26000, 2400))
        nav.set_actor_scale3d(scale)


def place_climbables():
    """幂等摆放可攀爬物x3（选点/ClimbId 口径见
    CLIMBABLE_PLACEMENTS 注释）。与 create_main_level.py 的
    预置件不同，本表由本脚本摆放：FORCE_REBUILD 保留名单
    含本类/label 前缀，重建不清掉它们，本函数按 label 认领
    存量、按表校正位置/属性（表为唯一口径，手挪位置重跑
    写回），重复 label 只留一个真类、其余删掉防双梯重叠。
    真类探不到（C++ 未编译）摆占位标记留位，编译后重跑
    本脚本（FORCE_REBUILD）自动替换为真类；标记不能攀爬，
    校验脚本对标记 FAIL 如实报缺失。
    """
    climb_cls = load_ld_class(CLS_CLIMBABLE, "可攀爬物")
    existing_by_label = {}
    for actor in EAS.get_all_level_actors():
        try:
            label = actor.get_actor_label()
        except Exception:  # noqa: BLE001 - 读不到 label 跳过
            continue
        if label.startswith("LD_Climbable_"):
            existing_by_label.setdefault(label, []).append(actor)

    for (climb_id, kind, location, yaw, height_cm, width_cm,
         top_exit_back_cm) in CLIMBABLE_PLACEMENTS:
        label = "LD_Climbable_" + climb_id
        candidates = existing_by_label.get(label, [])
        # 认领存量真类（能读到 climb_id 属性）；占位标记/
        # 手工非真类在真类可摆时删掉替换，真类探不到时
        # 保留标记留位不删位置信息
        actor = None
        for candidate in candidates:
            try:
                candidate.get_editor_property("climb_id")
            except Exception:  # noqa: BLE001 - 无 climb_id=非真类
                continue
            actor = candidate
            break
        if actor is not None:
            for extra in candidates:
                if extra is not actor:
                    EAS.destroy_actor(extra)
                    warn("可攀爬物 %s 重复存量 %s 已删，只留真类一个"
                         % (climb_id, label))
        elif climb_cls is not None:
            for extra in candidates:
                EAS.destroy_actor(extra)  # 占位标记/非真类替换为真类
            actor = spawn_actor(climb_cls, vec(*location), rot(yaw=yaw),
                                label, "LD/Gameplay/Climb",
                                tags=["LD_Climbable", label])
        elif candidates:
            actor = candidates[0]  # 真类探不到：保留标记留位
            log("可攀爬物 %s 真类探不到，保留占位标记 %s（不能"
                "攀爬，编译 C++ 后 FORCE_REBUILD 重跑替换）"
                % (climb_id, label))
            continue
        else:
            actor = spawn_marker(label, vec(*location),
                                 "LD/Gameplay/Climb",
                                 ["LD_Climbable", label,
                                  PRESERVE_PLACEHOLDER_TAG])
            warn("可攀爬物 %s 真类探不到，先摆占位标记（不能"
                 "攀爬，编译 C++ 后 FORCE_REBUILD 重跑替换）"
                 % climb_id)
            continue
        if actor is None:
            warn("可攀爬物 %s 摆放失败" % climb_id)
            continue
        # 按表校正位置/朝向/缩放（存量手挪过也写回表值）
        try:
            actor.set_actor_location_and_rotation(
                vec(*location), rot(yaw=yaw), False, True)
            actor.set_actor_scale3d(vec(1.0, 1.0, 1.0))
        except Exception as exc:  # noqa: BLE001
            warn("可攀爬物 %s 位置校正失败: %s" % (climb_id, exc))
        finish_actor(actor, label, "LD/Gameplay/Climb",
                     tags=["LD_Climbable", label])
        set_prop(actor, "climb_id", unreal.Name(climb_id))
        # 形态枚举：UE Python 枚举名 UPPER_SNAKE 优先，
        # 整数序回退（口径同 create_main_level.py 水面分档）
        enum_value = None
        enum_cls = getattr(unreal, "LDClimbableKind", None)
        if enum_cls is not None:
            enum_value = getattr(enum_cls, kind.upper(), None)
        if enum_value is not None:
            set_prop(actor, "kind", enum_value)
        else:
            set_prop(actor, "kind", CLIMBABLE_KIND_ORDER.index(kind))
        set_prop(actor, "height_cm", float(height_cm))
        set_prop(actor, "width_cm", float(width_cm))
        set_prop(actor, "top_exit_back_offset_cm",
                 float(top_exit_back_cm))
        log("可攀爬物 %s kind=%s @ (%.0f, %.0f, %.0f) yaw=%.0f "
            "高=%.0f 宽=%.0f（真类就位）"
            % (climb_id, kind, location[0], location[1], location[2],
               yaw, height_cm, width_cm))


def place_ziplines():
    """幂等摆放滑索x3（选点/ZiplineId 口径见
    ZIPLINE_PLACEMENTS 注释）。口径同 place_climbables：
    FORCE_REBUILD 保留名单含本类/label 前缀，重建不清掉
    它们，本函数按 label 认领存量、按表校正位置/属性
    （表为唯一口径，手挪位置重跑写回），重复 label 只留
    一个真类、其余删掉防双索重叠。真类探不到（C++ 未
    编译）摆占位标记留位，编译后重跑本脚本
    （FORCE_REBUILD）自动替换为真类；标记不能滑，
    校验脚本对标记 FAIL 如实报缺失。
    """
    zip_cls = load_ld_class(CLS_ZIPLINE, "滑索")
    existing_by_label = {}
    for actor in EAS.get_all_level_actors():
        try:
            label = actor.get_actor_label()
        except Exception:  # noqa: BLE001 - 读不到 label 跳过
            continue
        if label.startswith("LD_Zipline_"):
            existing_by_label.setdefault(label, []).append(actor)

    for (zipline_id, start, end, start_post_cm,
         end_post_cm) in ZIPLINE_PLACEMENTS:
        label = "LD_Zipline_" + zipline_id
        # 世界起终点换算 Actor yaw 与局部 EndAnchorOffset：
        # yaw 朝向终点，偏移 X=水平距、Z=负落差（见
        # World/LDZipline.h 坐标约定）
        dx = end[0] - start[0]
        dy = end[1] - start[1]
        yaw = math.degrees(math.atan2(dy, dx))
        horiz_cm = math.hypot(dx, dy)
        drop_cm = start[2] - end[2]
        candidates = existing_by_label.get(label, [])
        # 认领存量真类（能读到 zipline_id 属性）；占位标记/
        # 手工非真类在真类可摆时删掉替换，真类探不到时
        # 保留标记留位不删位置信息
        actor = None
        for candidate in candidates:
            try:
                candidate.get_editor_property("zipline_id")
            except Exception:  # noqa: BLE001 - 无 zipline_id=非真类
                continue
            actor = candidate
            break
        if actor is not None:
            for extra in candidates:
                if extra is not actor:
                    EAS.destroy_actor(extra)
                    warn("滑索 %s 重复存量 %s 已删，只留真类一个"
                         % (zipline_id, label))
        elif zip_cls is not None:
            for extra in candidates:
                EAS.destroy_actor(extra)  # 占位标记/非真类替换为真类
            actor = spawn_actor(zip_cls, vec(*start), rot(yaw=yaw),
                                label, "LD/Gameplay/Zipline",
                                tags=["LD_Zipline", label])
        elif candidates:
            actor = candidates[0]  # 真类探不到：保留标记留位
            log("滑索 %s 真类探不到，保留占位标记 %s（不能"
                "滑，编译 C++ 后 FORCE_REBUILD 重跑替换）"
                % (zipline_id, label))
            continue
        else:
            actor = spawn_marker(label, vec(*start),
                                 "LD/Gameplay/Zipline",
                                 ["LD_Zipline", label,
                                  PRESERVE_PLACEHOLDER_TAG])
            warn("滑索 %s 真类探不到，先摆占位标记（不能"
                 "滑，编译 C++ 后 FORCE_REBUILD 重跑替换）"
                 % zipline_id)
            continue
        if actor is None:
            warn("滑索 %s 摆放失败" % zipline_id)
            continue
        # 按表校正位置/朝向/缩放（存量手挪过也写回表值）
        try:
            actor.set_actor_location_and_rotation(
                vec(*start), rot(yaw=yaw), False, True)
            actor.set_actor_scale3d(vec(1.0, 1.0, 1.0))
        except Exception as exc:  # noqa: BLE001
            warn("滑索 %s 位置校正失败: %s" % (zipline_id, exc))
        finish_actor(actor, label, "LD/Gameplay/Zipline",
                     tags=["LD_Zipline", label])
        set_prop(actor, "zipline_id", unreal.Name(zipline_id))
        set_prop(actor, "end_anchor_offset",
                 vec(horiz_cm, 0.0, -drop_cm))
        set_prop(actor, "start_post_length_cm", float(start_post_cm))
        set_prop(actor, "end_post_length_cm", float(end_post_cm))
        log("滑索 %s @ 起点 (%.0f, %.0f, %.0f) yaw=%.0f "
            "水平距=%.0f 落差=%.0f（真类就位）"
            % (zipline_id, start[0], start[1], start[2], yaw,
               horiz_cm, drop_cm))

def _navmesh_scale(nav_actor, desired_cm):
    """按 Brush 实际尺寸反推缩放；读不到就用经验值（默认刷子约 200cm 立方）。"""
    try:
        brush = nav_actor.get_component_by_class(unreal.BrushComponent)
        bounds = brush.get_editor_property("bounds")
        extent = bounds.get_editor_property("box_extent")
        base = (max(extent.x, 1.0) * 2, max(extent.y, 1.0) * 2,
                max(extent.z, 1.0) * 2)
        return vec(desired_cm[0] / base[0], desired_cm[1] / base[1],
                   desired_cm[2] / base[2])
    except Exception as exc:  # noqa: BLE001
        warn("读取 NavMesh Brush 尺寸失败，用经验缩放: %s" % exc)
        return vec(130, 130, 12)


def _add_infected_placeholder(actor):
    """
    感染者无骨骼模型时的占位体：病态灰绿圆柱身 + 两点眼睛微光。
    夜晚战斗可读性规格：眼睛微光 + 轮廓（真实模型换 Fresnel 边缘光材质，
    见 LevelGuide 夜晚可读性一节）。无碰撞，不挡 AI 移动与玩家攻击判定。
    """
    body = actor.add_component_by_class(
        unreal.StaticMeshComponent, False,
        unreal.Transform(location=vec(0, 0, -6)), False)
    if body is not None:
        _setup_mesh_component(body, "cylinder", "InfectedBody", True,
                              "NoCollision", unreal.ComponentMobility.MOVABLE)
        body.set_relative_scale3d(vec(0.62, 0.62, 1.72))
    for side in (-1, 1):
        eye = actor.add_component_by_class(
            unreal.StaticMeshComponent, False,
            unreal.Transform(location=vec(26, side * 11, 62)), False)
        if eye is not None:
            _setup_mesh_component(eye, "sphere", "EyeGlow", False,
                                  "NoCollision",
                                  unreal.ComponentMobility.MOVABLE)
            eye.set_relative_scale3d(vec(0.07, 0.07, 0.07))


# ----------------------------------------------------------------------------
# 关卡创建 / 清理 / 保存
# ----------------------------------------------------------------------------
def _is_story_placement_actor(actor, label):
    """是否 create_main_level.py 摆的剧情/据点 Actor（重建时保留）。

    识别口径（任一命中即保留）：真类类名在 PRESERVE_STORY_CLASSES 内；
    label 以 PRESERVE_STORY_LABEL_PREFIXES 任一开头；带占位标记 tag
    LD_PlaceholderMarker（真类未编译时留的位置标记，待
    create_main_level.py 编译后自动替换，删了就丢位置）。
    类名/tag 读不到时按未命中处理，只靠 label 兜底，不中断清理。
    """
    if label.startswith(PRESERVE_STORY_LABEL_PREFIXES):
        return True
    try:
        if actor.get_class().get_name() in PRESERVE_STORY_CLASSES:
            return True
    except Exception:  # noqa: BLE001 - 读不到不误判，继续看 tag
        pass
    try:
        tags = [str(t) for t in actor.get_editor_property("tags")]
    except Exception:  # noqa: BLE001
        tags = []
    return PRESERVE_PLACEHOLDER_TAG in tags


def prepare_level(level_sub):
    """新建关卡，或 FORCE_REBUILD 时打开旧关卡清掉 LD_ 前缀 Actor。

    例外：剧情/据点摆放 Actor（_is_story_placement_actor 命中）保留
    不删并计数打日志。返回是否继续。
    """
    exists = unreal.EditorAssetLibrary.does_asset_exist(LEVEL_PATH)
    if exists and not FORCE_REBUILD:
        unreal.log_error(
            "[LD-Level] 关卡已存在: %s。为防重复生成已中止。"
            "要重建请把脚本顶部 FORCE_REBUILD 改为 True 再跑。" % LEVEL_PATH)
        return False
    if exists and FORCE_REBUILD:
        if not level_sub.load_level(LEVEL_PATH):
            unreal.log_error("[LD-Level] 打开已有关卡失败: " + LEVEL_PATH)
            return False
        removed = 0
        preserved_labels = []
        for actor in EAS.get_all_level_actors():
            try:
                label = actor.get_actor_label()
            except Exception:  # noqa: BLE001
                label = ""
            if not label.startswith("LD_"):
                continue
            if _is_story_placement_actor(actor, label):
                preserved_labels.append(label)
                continue
            EAS.destroy_actor(actor)
            removed += 1
        log("FORCE_REBUILD：已清除旧生成 Actor %d 个" % removed)
        log("FORCE_REBUILD：保留剧情/据点摆放 Actor %d 个（不随重建删除，"
            "重建后跑 create_main_level.py 补齐/替换、再跑 "
            "ld_validate_camp01.py 校验）: %s"
            % (len(preserved_labels), preserved_labels))
        return True
    if not unreal.EditorAssetLibrary.does_directory_exist("/Game/Maps"):
        unreal.EditorAssetLibrary.make_directory("/Game/Maps")
    # is_partitioned_world=False：先单关卡跑通；World Partition/流式分区
    # 的开启步骤与手机参数见 LevelGuide（转换是一次性操作，手动确认更稳）
    if not level_sub.new_level(LEVEL_PATH, False):
        unreal.log_error("[LD-Level] 新建关卡失败: " + LEVEL_PATH)
        return False
    log("已新建关卡: " + LEVEL_PATH)
    return True


def apply_camp_respawn_location(game_mode_cls):
    """把 GameMode 默认对象（CDO）的 CampRespawnLocation 设为出生点坐标。

    如实说明 UE 的限制：World Settings 只存 GameMode 类引用
    （default_game_mode），没有 per-level 的 GameMode 实例可设属性；
    UE Python 可经 unreal.get_default_object() 拿到 CDO 并
    set_editor_property，但对 C++ 原生类，改动只活在当前编辑器会话、
    不会序列化进关卡/工程。真正持久的口径是 C++ 里
    CampRespawnLocation 的默认值（已与 PLAYER_START_LOCATION 同坐标），
    本函数只是当场对齐+回读校验，防 C++ 默认值日后被改偏而无人察觉。
    若以后要让重生点偏离 C++ 默认：做 ALDGameMode 蓝图子类，在其
    Class Defaults 里改 CampRespawnLocation（设 ZeroVector 表示运行时
    跟随带 LD_PlayerStart tag 的 PlayerStart），并把 World Settings
    的 GameMode 指向该蓝图子类——这一步脚本代劳不了，须编辑器手工做。
    """
    try:
        cdo = unreal.get_default_object(game_mode_cls)
    except Exception as exc:  # noqa: BLE001
        warn("拿不到 GameMode CDO，CampRespawnLocation 未当场对齐"
             "（C++ 默认值仍为出生点坐标）: %s" % exc)
        return
    if cdo is None:
        warn("GameMode CDO 为空，CampRespawnLocation 未当场对齐"
             "（C++ 默认值仍为出生点坐标）")
        return
    if not set_prop(cdo, "camp_respawn_location", vec(*PLAYER_START_LOCATION)):
        warn("CDO CampRespawnLocation 设置失败：请确认 C++ 默认值仍为 "
             "%s，或按 LevelGuide 重生点一节手工核对" % (PLAYER_START_LOCATION,))
        return
    try:
        actual = cdo.get_editor_property("camp_respawn_location")
        log("GameMode CDO CampRespawnLocation 已对齐出生点: "
            "(%.0f, %.0f, %.0f)（原生类 CDO 改动不存关卡，持久口径为 "
            "C++ 默认值，见函数注释）" % (actual.x, actual.y, actual.z))
    except Exception as exc:  # noqa: BLE001
        warn("CDO CampRespawnLocation 已设但回读失败: %s" % exc)


def apply_world_settings():
    """World Settings：GameMode 覆盖为 ALDGameMode + 重生点对齐 + Lightmass 尝试。"""
    editor_sub = unreal.get_editor_subsystem(unreal.UnrealEditorSubsystem)
    world = editor_sub.get_editor_world()
    if world is None:
        warn("拿不到 Editor World，World Settings 未设置")
        return
    settings = world.get_world_settings()
    game_mode_cls = load_ld_class(CLS_GAME_MODE, "游戏模式")
    if game_mode_cls is not None:
        if set_prop(settings, "default_game_mode", game_mode_cls):
            log("World Settings GameMode 已设为 ALDGameMode")
        else:
            warn("GameMode 自动设置失败：请在 World Settings 里手动选 LDGameMode")
        apply_camp_respawn_location(game_mode_cls)
    # Lightmass：手机烘焙档（静态光照质量/反弹）。前提是项目已开
    # r.AllowStaticLighting=True，否则烘焙不可用，见 LevelGuide 烘焙一节。
    try:
        lm = settings.get_editor_property("lightmass_settings")
        set_prop(lm, "static_lighting_level_scale", 1.0)
        set_prop(lm, "num_indirect_lighting_bounces", 2)
        set_prop(lm, "indirect_lighting_quality", 1.0)
        set_prop(lm, "indirect_lighting_smoothness", 0.85)
        set_prop(settings, "lightmass_settings", lm)
    except Exception as exc:  # noqa: BLE001
        warn("Lightmass 参数自动设置失败（可手动设，见指南）: %s" % exc)


def main():
    global EAS
    EAS = unreal.get_editor_subsystem(unreal.EditorActorSubsystem)
    level_sub = unreal.get_editor_subsystem(unreal.LevelEditorSubsystem)
    log("开始生成 LD_Camp01（末世营地最小可玩关卡）...")
    if not prepare_level(level_sub):
        return
    load_basic_meshes()
    make_materials()

    build_ground_and_road()
    # 晨光营地
    build_campfire(vec(0, 0, 0))
    build_tent(vec(-520, -1020, 0), 24, "LD_Tent_01", "CanvasOlive")
    build_tent(vec(-240, 1120, 0), -38, "LD_Tent_02", "CanvasFaded")
    build_tent(vec(1020, 260, 0), 168, "LD_Tent_03", "CanvasOlive")
    build_cabin(vec(720, -820, 0), -18)
    build_rv(vec(560, 940, 0), 142)
    build_watchtower(vec(1320, 1320, 0), 0)
    build_fence()
    # 营地杂物：油桶/木箱/水箱（掩体与生活气）
    for i, (x, y, yaw) in enumerate(((-980, 520, 10), (-900, 640, 40),
                                     (1180, -420, 0), (-1250, -620, 22))):
        spawn_mesh("cylinder", "Rust" if i % 2 == 0 else "MetalGrey",
                   vec(x, y, 46), (62, 62, 92), "LD_Camp_Barrel%d" % i,
                   "LD/Camp/Props", yaw=yaw)
    for i, (x, y, yaw) in enumerate(((420, -1280, 8), (520, -1210, -14),
                                     (-1120, 1080, 30))):
        spawn_mesh("cube", "WoodCamp", vec(x, y, 36), (76, 76, 72),
                   "LD_Camp_Crate%d" % i, "LD/Camp/Props", yaw=yaw)
    spawn_mesh("cylinder", "MetalGrey", vec(1260, -1080, 130),
               (150, 150, 260), "LD_Camp_WaterTank", "LD/Camp/Props")
    # 废墟与末世场景件
    build_ruin(vec(6500, -4500, 0), 18, "LD_Ruin01", floors=3, graffiti=True)
    build_ruin(vec(-7500, 5500, 0), -32, "LD_Ruin02", width=1250, floors=2)
    build_ruin(vec(9200, 7200, 0), 64, "LD_Ruin03", width=1700, floors=4)
    build_ruin(vec(-6200, -8200, 0), 8, "LD_Ruin04", width=1150, floors=2)
    build_ruin(vec(2400, -11200, 0), -55, "LD_Ruin05", width=1350, floors=3)
    build_overpass()
    build_billboard(vec(-6500, 980, 0), -90, "LD_Story_Billboard_Road",
                    story=True)
    build_billboard(vec(7800, -6800, 0), 128, "LD_Billboard_Ruins")
    build_radio_tower(vec(15200, 12400, 0))
    build_wrecked_car(vec(-4200, -210, 0), 178, "LD_WreckCar_Road01",
                      "CarWhiteDirty")
    build_wrecked_car(vec(-13200, 240, 0), 6, "LD_WreckCar_Road02",
                      "CarRedFaded", flipped=True)
    build_wrecked_car(vec(5600, -5900, 0), 74, "LD_WreckCar_Ruin01",
                      "CarBlueFaded", tilt=5)
    build_wrecked_car(vec(-2600, 4300, 0), -118, "LD_WreckCar_Wild01",
                      "CarWhiteDirty")
    spark_loc = build_power_line()
    build_crows()
    build_scatter()

    sun, sky_light = build_lighting(spark_loc)
    build_gameplay(sun, sky_light)
    place_climbables()
    place_ziplines()
    apply_world_settings()

    if level_sub.save_current_level():
        log("关卡已保存: " + LEVEL_PATH)
    else:
        warn("save_current_level 返回 False，请手动 Ctrl+S 保存")
    unreal.EditorAssetLibrary.save_asset(LEVEL_PATH, only_if_is_dirty=False)
    log("生成完成。警告 %d 条（见上方 [WARN]）。" % len(_WARNINGS))
    log("下一步（顺序别反）：1) 跑 create_main_level.py（把其 LEVEL_PATH "
        "指向 LD_Camp01，即 %s）补齐/替换剧情/据点摆放（终局/章节/"
        "抗体触发器、七区据点、篝火点、NPC 占位；本脚本不摆这些，"
        "FORCE_REBUILD 保留下来的也在那一步幂等核对）；"
        "2) 跑 ld_validate_camp01.py 校验；3) 再 PIE 实测。" % LEVEL_PATH)
    log("提醒：默认地图（EditorStartupMap/GameDefaultMap）需在 "
        "Project Settings > Maps & Modes 手动指到 LD_Camp01，见 LevelGuide。")


main()

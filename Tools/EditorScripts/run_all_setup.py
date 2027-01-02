# -*- coding: utf-8 -*-
"""
《最后曙光 LAST DAWN》UE5 安卓版 —— 构建机一键装配总入口
============================================================

用途：在装有 UE 5.5 的电脑上（C++ 已编译、已启用 Python Editor
Script Plugin），按固定顺序串起全部编辑器装配脚本，替代逐个
exec。顺序按依赖排：导入 -> 网格 LOD 装配 -> 蓝图 -> 关卡 -> 校验。
共 17 步：
  1. import_cc0_assets.py        导入 CC0 网格/贴图（蓝图步的地基）
  2. import_audio_assets.py      导入音频 30 件 Catalog
                                 （与网格导入互不依赖，同属导入段；
                                 资产路径与 LDAudioManager 软引用
                                 约定一致，导入即生效）
  3. import_item_icons.py        导入自制物品图标 110 件
                                 （Content/UI/Icons PNG ->
                                 /Game/UI/Icons/T_Icon_<ItemId>，
                                 背包/快捷栏经 LDItems::ResolveIcon
                                 按约定路径取图；与网格/音频同属
                                 导入段，蓝图/关卡前完成；任一 PNG
                                 缺失整批中止，后置条件查 110 件资产）
  4. setup_mesh_lods.py          CC0 导入 StaticMesh 移动端装配：
                                 按尺寸/面数分档 LOD 链（小件 2 级、
                                 大件 3 级、建筑 4 级，ScreenSize 按
                                 默认均衡档 1920x864~2218x1024）、
                                 Nanite 关、简单碰撞盒/凸包、贴图组/
                                 ASTC 路线、裁剪/阴影/HLOD 建议值写
                                 metadata（关卡侧落地为手动项）；
                                 导入根缺失/无网格整步失败
  5. setup_animation_blueprints.py  主角/感染者 ABP 壳（角色蓝图要
                                 指定 anim_class，须先于第 6 步）
  6. setup_character_blueprints.py  BP_PlayerSurvivor/BP_Infected_*
  7. create_npc_blueprints.py    BP_NPC_* 五名 NPC（依赖第 1 步
                                 幸存者网格）
  8. create_building_blueprints.py  BP_Build_* 七件建造构件正式
                                 模型蓝图（依赖第 1 步 Kenney 网格；
                                 构件表 PieceClass 已由 C++ 按约定
                                 路径自动接线，见 Docs/BuildingBlueprints.md）
  9. create_lootdrop_blueprint.py BP_LootDrop 掉落物蓝图（依赖第 1 步
                                 Kenney 网格；C++ 基类自带分类网格，
                                 蓝图覆写同一组软引用供美术调整，
                                 见 Docs/LootDropBlueprints.md）
10. create_wasteland_material.py 末世化母材质 M_Wasteland_Master
                                 + 五个常用实例（混凝土/锈金属/
                                 枯木/地面土/载具锈漆，AssetManifest
                                 §1/§4 压饱和规格；只建材质资产，
                                 不自动换导入网格材质槽）
 11. create_ghost_material.py    建造 ghost 半透明父材质+合法/非法
                                 实例（C++ 软引用加载，缺失回退实色）
 12. create_weather_material.py  天气粒子母材质 M_Weather_Particle
                                 + 程序化软边贴图 T_LD_WeatherSoftDot
                                 （LDWeatherVisuals 默认父材质软引用
                                 指向它，GhostColor/Opacity/
                                 ParticleTexture 参数与 C++ 对齐；
                                 不依赖关卡，Kenney 贴图缺失时软边
                                 图兜底，见 Docs/WeatherMaterial.md）
 13. create_water_material.py    专用水面材质 M_LD_WaterSurface
                                 （LDWaterVolume 默认软引用指向它，
                                 GhostColor/Opacity 参数与 C++ MID
                                 写入同名、SheenStrength Fresnel
                                 微光；Translucent/Unlit/双面，不依赖
                                 关卡与导入资产，见 Docs/WaterSystem.md）
 14. create_main_level.py        建/补 L_Main 骨架与剧情据点摆放
                                 + 末世后期/尘霾（Unbound 后处理全局
                                 压饱和约 0.7/灰黄/颗粒关 + 灰黄高度
                                 雾，默认档可见；摆 C++ 真类；
                                 DefaultEngine.ini 的 GameDefaultMap
                                 指向此图）
 15. 营地关卡：/Game/Maps/LD_Camp01 不存在时跑
     ld_generate_camp01.py 生成，已存在则跳过生成（不重建、
     不动其 FORCE_REBUILD；确要重建单独改那个脚本再跑）；
     随后以 LEVEL_PATH 指向 LD_Camp01 再跑一遍
     create_main_level.py，只幂等补齐剧情/据点摆放（生成脚本
     本身不摆这些，校验脚本却按有这些摆放查，缺这一步第 17 步
     营地校验必然 FAIL；其末世后期/尘霾补摆复用营地已摆的
     LD_PostProcess_Apocalypse/LD_DustFog 不覆盖数值）。
     LEVEL_PATH 改写靠源码精确替换且校验
     恰好命中一处，命中不了本步直接失败，不会误补到 L_Main。
 16. 快速旅行路牌摆放：切回 L_Main 跑
     Tools/Level/place_fast_travel_signs.py，摆八牌
     FT_CAMP+FT_RUIN…FT_CORE（营地牌可直传回营，LD_Camp01
     的营地牌已由第 15 步 create 补摆、校验恰好 1 个；七区牌
     坐标为区中心偏移点、营地牌为篝火西南侧显式选点，
     正式地形落位后逐牌确认不埋墙/不悬空/不挡主路；真类未
     编译时摆 TargetPoint 占位，编译后重跑本步替换）。
 17. 校验：动画蓝图校验（setup_animation_blueprints 的
     validate_animation_blueprints）+ 全部预期资产存在性复查
     （含音频 30 件与 LD_Camp01）+ ld_validate_camp01.py
     营地校验（营地关卡存在时跑）。

失败即停：每步执行后做后置条件检查（关键资产是否存在），任一步
抛异常、返回 ok=False 或后置条件不满足，立即停后续步并在汇总里
标明停在哪步、为什么。已有脚本（1/2/3/7/14/15 及第 17 步的营地校验）
main() 不返回结果且 exec 时自动运行，本入口靠后置条件判断成败，
不假装读到了它们的内部计数——细节看各脚本自己的日志前缀
（[LD-Import]/[LD-AudioImport]/[LD-MeshLOD]/[LastDawn]/[LD-NPC-BP]/
[LD-Level]/[LD-Validate]）。新脚本（4/5/6/8/9/10/11/12/13）以 LD_SUPPRESS_AUTORUN
载入后显式调 main() 并收集其 done/failed/manual。第 15 步剧情
补摆的内部成败同样读不到，以第 17 步营地校验报告为准。

开关在文件顶部：可关单步（如素材已导入关 RUN_IMPORT 省时间）、
STOP_ON_FAILURE=False 时失败继续跑完其余步（汇总仍如实标红）。
幂等：各步本身幂等，整入口可重复跑；重跑会重置蓝图默认值
（见各脚本说明），事件图/状态机手改内容不动。

跑完仍须手动的（汇总里逐项列）：AnimBP 状态机接线、WeaponSocket
挂点、感染者组件/Data 填充、音频试听、网格 LOD 抽查与
裁剪/HLOD 关卡落地、烘焙光照、NavMesh
Build Paths、导入网格材质槽逐件换母材质实例、
GameMode/刷怪引用切到蓝图类、
正式关卡切换（GameDefaultMap 现指 L_Main，LD_Camp01 生成了也
不会自动进包，见汇总手动项）、真机打包验证。
本入口不打包、不编译 C++——那几步见
Docs/IntegrationChecklist.md 与 Docs/Packaging.md。
glTF 导入走 UE5.5 Interchange 默认管线（import_cc0_assets 不设
options）；若第 1 步 glTF 无产出，先在编辑器确认 Interchange
相关插件已启用（本机无 UE，未核实其默认启用状态，不臆造）。

用法（编辑器内）：
    exec(open(r"<工程路径>/Tools/EditorScripts/run_all_setup.py",
              encoding="utf-8").read())
或命令行：
    UnrealEditor-Cmd.exe LastDawn.uproject -run=pythonscript ^
        -script="Tools/EditorScripts/run_all_setup.py"
运行前先保存当前关卡（第 14/15/16/17 步会切换/打开关卡）。

本机无 UE 编写，只过 py_compile 与无 unreal 干跑（干跑只打印
步骤计划，不 exec 子脚本），未在编辑器实跑。
"""

import json
import os

try:
    import unreal
except ImportError:  # 本机无 UE 时只打印计划
    unreal = None

# ============================================================================
# 开关
# ============================================================================
RUN_IMPORT = True            # 1 素材导入（已导入可关，省扫描时间）
RUN_AUDIO_IMPORT = True      # 2 音频导入（已导入可关）
RUN_ICON_IMPORT = True       # 3 物品图标导入 110 件（已导入可关，
                             #   但关掉后背包/快捷栏只剩分类色块/名称）
RUN_MESH_LODS = True         # 4 导入网格 LOD/HLOD/碰撞装配（已装配可关，
                             #   但关掉后新导入网格只有 LodGroup 粗放设置）
RUN_ANIMATION_BLUEPRINTS = True   # 5 主角/感染者 ABP 壳
RUN_CHARACTER_BLUEPRINTS = True   # 6 主角/感染者蓝图
RUN_NPC_BLUEPRINTS = True         # 7 NPC 蓝图
RUN_BUILDING_BLUEPRINTS = True    # 8 建造构件蓝图 BP_Build_*
RUN_LOOTDROP_BLUEPRINT = True    # 9 掉落物蓝图 BP_LootDrop
RUN_WASTELAND_MATERIAL = True    # 10 末世化母材质+五实例
RUN_GHOST_MATERIAL = True        # 11 建造 ghost 半透明材质
RUN_WEATHER_MATERIAL = True      # 12 天气粒子母材质+软边贴图
RUN_WATER_MATERIAL = True        # 13 专用水面材质 M_LD_WaterSurface
RUN_MAIN_LEVEL = True        # 14 主关卡 L_Main 骨架/剧情摆放
RUN_CAMP_LEVEL = True        # 15 营地 LD_Camp01 生成(缺时)+剧情补摆
RUN_FAST_TRAVEL_SIGNS = True      # 16 快速旅行路牌摆放（L_Main 八牌含营地）
RUN_VALIDATION = True             # 17 校验（ABP 校验+资产复查+营地校验）
STOP_ON_FAILURE = True       # True=任一步失败立即停；False=跑完再汇总

LOG_PREFIX = "[LD-SetupAll] "

# 后置条件要查的关键资产（与各脚本产物口径一致，改产物名同步改这里）
EXPECTED_MESHES_ANY = [  # 每组任一存在即算导入到位（glTF 优先/FBX 兜底）
    ("/Game/Characters/Imported/Quaternius_ZombieApocalypse/glTF/"
     "Characters_Shaun_SingleWeapon",
     "/Game/Characters/Imported/Quaternius_ZombieApocalypse/FBX/"
     "Characters_Shaun"),
    ("/Game/Infected/Imported/Quaternius_ZombieApocalypse/glTF/"
     "Zombie_Basic",
     "/Game/Infected/Imported/Quaternius_ZombieApocalypse/FBX/"
     "Zombie_Basic"),
]
# 音频 Catalog 30 件（与 import_audio_assets.py 的 CATALOG 及
# LDAudioManager.cpp 软引用逐字一致，改一处同步三处；照明弹
# 燃烧循环 SC_FlareBurnLoop 为非 Catalog 循环资产，不在此列）
EXPECTED_AUDIO = [
    "/Game/Audio/Ambient/SC_WindDay",
    "/Game/Audio/Ambient/SC_WindNight",
    "/Game/Audio/Ambient/SC_Rain",
    "/Game/Audio/Ambient/SC_DustStorm",
    "/Game/Audio/Ambient/SC_Campfire",
    "/Game/Audio/Ambient/SC_GeneratorLoop",
    "/Game/Audio/Ambient/SC_MolotovBurnLoop",
    "/Game/Audio/Ambient/SC_NoiseDecoyRingLoop",
    "/Game/Audio/Ambient/SC_AcidRainLoop",
    "/Game/Audio/Ambient/SC_ColdSnapWindLoop",
    "/Game/Audio/SFX/SC_CombatHit",
    "/Game/Audio/SFX/SC_Gather",
    "/Game/Audio/SFX/SC_PlayerHurt",
    "/Game/Audio/SFX/SC_GeigerClick",
    "/Game/Audio/SFX/SC_ThrowWhoosh",
    "/Game/Audio/SFX/SC_MolotovBreak",
    "/Game/Audio/SFX/SC_PipeBombExplosion",
    "/Game/Audio/SFX/SC_FlareLaunch",
    "/Game/Audio/SFX/SC_FlareDeploy",
    "/Game/Audio/SFX/SC_FlareExtinguish",
    "/Game/Audio/SFX/SC_WaterSplash",
    "/Game/Audio/SFX/SC_WaterWade",
    "/Game/Audio/SFX/SC_NoiseDecoyClatter",
    "/Game/Audio/SFX/SC_WatchtowerAlarmBell",
    "/Game/Audio/UI/SC_UIClick",
    "/Game/Audio/UI/SC_UIConfirm",
    "/Game/Audio/SFX/SC_ScarecrowTearing",
    "/Game/Audio/SFX/SC_ScarecrowTornDown",
    "/Game/Audio/SFX/SC_ScarecrowRepaired",
    "/Game/Audio/UI/SC_UIError",
]
# 物品图标 110 件（与 import_item_icons.py CATALOG 及 LDItemTypes.cpp
# 内置默认表逐字一致，改一处同步三处；资产 /Game/UI/Icons/T_Icon_<ItemId>）
EXPECTED_ICONS = [
    "/Game/UI/Icons/T_Icon_" + item_id for item_id in (
        "Wood", "Stone", "Scrap", "Fiber", "Herb", "Plank", "DirtyWater",
        "Ammo_Arrow", "Ammo_9mm", "Ammo_556", "Ammo_12g",
        "Food", "CookedFood", "CleanWater", "Bandage",
        "StoneAxe", "WoodenClub", "Torch",
        "ClothCap", "ClothJacket", "ClothPants",
        "ScrapHelmet", "ScrapChestplate", "ScrapLeggings",
        "CropSeed", "RawMeat", "Hide", "Bone", "Feather",
        "RawFish", "CookedFish",
        "AntiInfectionSerum", "DisinfectantBandage",
        "HerbTea", "HeartyStew", "FishSoup", "OldCoin",
        "AntiRadPill", "HazmatSuit", "GasCan",
        "RedDotSight", "Scope4x", "Suppressor", "Compensator",
        "ExtendedMag", "QuickMag", "DrumMag", "VerticalGrip",
        "LaserSight", "GripWrap",
        "Molotov", "PipeBomb", "Egg", "SheepMilk", "Flare",
        "SniperRifle", "Ammo_762", "SimpleSplint", "WoodenBow",
        "RoastedEgg", "NoiseDecoy",
        "DogCollar", "DogScoutCollar", "DogSaddlebag",
        "DogReinforcedSaddlebag", "DogHideVest", "DogScrapVest",
        "FermentedBrew",
        "VenomCoating", "IncendiaryCoating", "ParalyzingCoating",
        "ElectronicParts", "DriedMeat", "DriedFish",
        "Fertilizer", "Honey", "Beeswax", "Leather",
        "LeatherCap", "LeatherJacket", "LeatherPants",
        "Charcoal", "SmokedMeat", "Cloth", "Salt",
        "Cheese", "GlassJar", "CheeseStew",
        "CannedMeat", "PickledEgg",
        "Wheat", "Flour", "Bread",
        "CookingOil", "FriedFish", "WheatSeed",
        "Clay", "ClayPot",
        "SilkThread", "SilkCloth", "MulberryLeaf",
        "LeatherSilkCap", "LeatherSilkJacket", "LeatherSilkPants",
        "DyedCloth", "DyedSilk", "CamoJacket",
        "CamoCap", "CamoPants", "Spirits")
]
EXPECTED_BUILDING_BLUEPRINTS = [
    "/Game/Building/Blueprints/BP_Build_Foundation",
    "/Game/Building/Blueprints/BP_Build_Wall",
    "/Game/Building/Blueprints/BP_Build_Floor",
    "/Game/Building/Blueprints/BP_Build_Roof",
    "/Game/Building/Blueprints/BP_Build_Campfire",
    "/Game/Building/Blueprints/BP_Build_Workbench",
    # StorageBox 不生成 BP_Build_StorageBox：PieceClass 指
    # ALDStorageChest 本类（造价木板 6 + 废铁 2），见
    # create_building_blueprints.py 文件头。
]
EXPECTED_LOOTDROP_BLUEPRINTS = ["/Game/Loot/Blueprints/BP_LootDrop"]
EXPECTED_WASTELAND_MATERIALS = [
    "/Game/Environment/Materials/M_Wasteland_Master",
    "/Game/Environment/Materials/MI_Wasteland_Concrete",
    "/Game/Environment/Materials/MI_Wasteland_RustMetal",
    "/Game/Environment/Materials/MI_Wasteland_DeadWood",
    "/Game/Environment/Materials/MI_Wasteland_GroundDirt",
    "/Game/Environment/Materials/MI_Wasteland_VehiclePaint",
]
EXPECTED_GHOST_MATERIALS = [
    "/Game/Environment/Materials/M_LD_GhostPreview",
    "/Game/Environment/Materials/MI_LD_GhostValid",
    "/Game/Environment/Materials/MI_LD_GhostInvalid",
]
EXPECTED_WEATHER_MATERIALS = [
    "/Game/VFX/Materials/M_Weather_Particle",
    "/Game/VFX/Materials/T_LD_WeatherSoftDot",
]
EXPECTED_WATER_MATERIALS = [
    "/Game/Environment/Materials/M_LD_WaterSurface",
]
EXPECTED_LEVEL = "/Game/Maps/L_Main"
CAMP_LEVEL = "/Game/Maps/LD_Camp01"
EXPECTED_ANIM_BLUEPRINTS = [
    "/Game/Characters/Player/Anim/ABP_PlayerSurvivor",
    "/Game/Infected/Anim/ABP_Infected_Basic",
    "/Game/Infected/Anim/ABP_Infected_Chubby",
    "/Game/Infected/Anim/ABP_Infected_Arm",
    "/Game/Infected/Anim/ABP_Infected_Ribcage",
]
EXPECTED_CHARACTER_BLUEPRINTS = [
    "/Game/Characters/Player/BP_PlayerSurvivor",
    "/Game/Infected/Blueprints/BP_Infected_Basic",
    "/Game/Infected/Blueprints/BP_Infected_Chubby",
    "/Game/Infected/Blueprints/BP_Infected_Arm",
    "/Game/Infected/Blueprints/BP_Infected_Ribcage",
]
EXPECTED_NPC_BLUEPRINTS = [
    "/Game/Characters/NPC/BP_NPC_Shen",
    "/Game/Characters/NPC/BP_NPC_Tang",
    "/Game/Characters/NPC/BP_NPC_Chui",
    "/Game/Characters/NPC/BP_NPC_Lin",
    "/Game/Characters/NPC/BP_NPC_Man",
]

# 跑完仍须手动的固定清单（各步 manual 另行汇总，这里是跨步项）
GLOBAL_MANUAL = [
    "AnimBP 状态机接线：5 个主角/感染者 ABP + 4 个 NPC ABP，"
    "照各脚本打印清单手动搭（Python 无 AnimGraph 接口）",
    "WeaponSocket 武器挂点：主角骨骼右手骨建 socket 并微调"
    "（setup_character_blueprints 日志含手部骨名）",
    "感染者组件：受击/种类组件若未自动加上则手动加，Data/"
    "SpitProjectileClass/掉落物类手动填",
    "网格 LOD 关卡落地（第 4 步只装配资产并写 metadata 建议值）："
    "抽查建筑/废车/武器 LOD 预览与简单碰撞，裁剪距离写组件/"
    "Instanced instance_end_cull_distance，小件 CastShadow 关、"
    "中件以上开，large/building 在正式关卡建 HLOD Layer 合并远景",
    "烘焙光照（Build > Build Lighting）与 NavMesh（Build Paths）；"
    "手机口径烘焙为主、动态光数量守预算",
    "导入网格材质槽逐件换末世母材质实例（第 10 步只建母材质+五实例，"
    "不自动换槽；建筑->Concrete、废车->RustMetal/VehiclePaint、"
    "枯树->DeadWood、地面->GroundDirt，角色/武器不要全刷），"
    "实例挂 BaseColorTex 时 UseBaseColorTexture 改 1",
    "GameMode Player Pawn 切 BP_PlayerSurvivor、刷怪/预置感染者切 "
    "BP_Infected_*（现关卡摆 C++ 真类无网格，切换另开一批）",
    "逐个蓝图核对网格朝向/脚底/胶囊；PIE 实测后再走打包"
    "（Docs/Packaging.md）装 REDMI 验帧率/发烫/触摸",
    "正式关卡切换：GameDefaultMap/EditorStartupMap 现指 L_Main，"
    "无 MapsToCook 时 Cook 只带默认图及其引用，LD_Camp01 生成了"
    "也不会自动进包；改以 LD_Camp01 为正式关卡时两行一起改指"
    "并重 Cook（DefaultEngine.ini 注释与 Docs/Packaging.md §7）",
]


def log(msg):
    if unreal is not None:
        unreal.log(LOG_PREFIX + msg)
    else:
        print(LOG_PREFIX + msg)


def log_warn(msg):
    if unreal is not None:
        unreal.log_warning(LOG_PREFIX + "[WARN] " + msg)
    else:
        print(LOG_PREFIX + "[WARN] " + msg)


def log_error(msg):
    if unreal is not None:
        unreal.log_error(LOG_PREFIX + "[ERROR] " + msg)
    else:
        print(LOG_PREFIX + "[ERROR] " + msg)


def scripts_dir():
    if "__file__" in globals():
        return os.path.dirname(os.path.abspath(__file__))
    # 编辑器 exec 时 __file__ 可能缺失：按工程 Content 推导
    if unreal is not None:
        try:
            content = unreal.Paths.convert_relative_path_to_full(
                unreal.Paths.project_content_dir())
            candidate = os.path.normpath(os.path.join(
                content, "..", "Tools", "EditorScripts"))
            if os.path.isdir(candidate):
                return candidate
        except Exception as exc:
            log_warn("推导脚本目录失败：%s" % exc)
    return os.getcwd()


def asset_exists(path):
    try:
        return bool(unreal.EditorAssetLibrary.does_asset_exist(path))
    except Exception as exc:
        log_warn("查资产失败 %s：%s" % (path, exc))
        return False


def check_assets(paths, any_of=False):
    """返回缺失列表。any_of=True 时 paths 是候选组列表，组内任一
    存在即通过。"""
    missing = []
    if any_of:
        for group in paths:
            if not any(asset_exists(p) for p in group):
                missing.append(" | ".join(group))
    else:
        for path in paths:
            if not asset_exists(path):
                missing.append(path)
    return missing


def exec_script(filename, suppress_autorun=False, source_replacements=None):
    """exec 子脚本，返回其命名空间。异常向上抛由调用方记失败。

    source_replacements=[(旧串, 新串)]：exec 前对源码做精确替换，
    每条必须恰好命中一处，否则抛 ValueError 让本步失败——宁可
    停下也不能带着改错/没改的配置跑（第 14 步改 LEVEL_PATH 用）。
    """
    path = os.path.join(scripts_dir(), filename)
    with open(path, encoding="utf-8") as handle:
        source = handle.read()
    for old, new in source_replacements or []:
        hits = source.count(old)
        if hits != 1:
            raise ValueError(
                "%s 源码替换命中 %d 处（期望恰好 1 处）：%r，"
                "子脚本可能已改版，核对后再跑" % (filename, hits, old))
        source = source.replace(old, new)
    namespace = {"__file__": path, "__name__": "ld_setup_" +
                 os.path.splitext(filename)[0]}
    if suppress_autorun:
        namespace["LD_SUPPRESS_AUTORUN"] = True
    exec(compile(source, path, "exec"), namespace)
    return namespace


# ============================================================================
# 步骤定义：(开关, 名称, 执行函数) —— 执行函数返回 (ok, 说明, manual列表)
# ============================================================================
def step_import():
    # 已有脚本 exec 即自动跑、main 无返回值：成败看后置条件。
    exec_script("import_cc0_assets.py")
    missing = check_assets(EXPECTED_MESHES_ANY, any_of=True)
    if missing:
        return False, ("导入后关键网格仍缺失：%s"
                       "（看 [LD-Import] 失败清单）" % missing), []
    return True, "关键网格已导入（全量计数看 [LD-Import] 汇总）", []


def step_audio_import():
    # 已有脚本 exec 即自动跑、main 无返回值：成败看后置条件。
    # Catalog 任一缺失对应槽位静默，按失败处理（失败即停口径）。
    exec_script("import_audio_assets.py")
    missing = check_assets(EXPECTED_AUDIO)
    if missing:
        return False, ("导入后 Catalog 音频仍缺失：%s"
                       "（看 [LD-AudioImport] 失败清单）" % missing), []
    return True, "Catalog 音频 30 件就位（计数看 [LD-AudioImport] 汇总）", [
        "逐个试听 30 件 Catalog 音频，确认环境 10 件 Looping 已开；"
        "PIE 验证风声/篝火/UI 声与音量分组；确认后可把 Content/Audio "
        "源 .ogg 与 LICENSES/ 挪到工程外再打包"]


def step_icon_import():
    # 已有脚本 exec 即自动跑、main 返回 bool 不返回 dict：成败看
    # 后置条件（110 件图标资产齐全）。任一 PNG 缺失其内部整批中止、
    # 不导入任何一件，后置条件会把缺失资产逐件列出。
    exec_script("import_item_icons.py")
    missing = check_assets(EXPECTED_ICONS)
    if missing:
        return False, ("导入后物品图标仍缺失：%s"
                       "（看 [LD-IconImport] 日志；PNG 缺失先跑 "
                       "Tools/generate_item_icons.py 补齐）" % missing), []
    return True, "物品图标 110 件就位（计数看 [LD-IconImport] 汇总）", [
        "PIE 目视背包格子与底中快捷栏图标：110 件应显示自制图标、"
        "不再是分类色块；确认后可把 Content/UI/Icons 源 PNG 挪到"
        "工程外再打包（挪走后本步会整批报缺失，届时关 "
        "RUN_ICON_IMPORT）"]


def _run_new_script(filename):
    namespace = exec_script(filename, suppress_autorun=True)
    result = namespace["main"]()
    if not isinstance(result, dict):
        return False, "%s main() 未返回结果 dict" % filename, []
    detail = "完成 %s" % (result.get("done") or "无")
    if result.get("failed"):
        detail += "；失败 %s" % result["failed"]
    return bool(result.get("ok")), detail, result.get("manual") or []


def step_mesh_lods():
    # 新脚本返回 ok/done/failed/manual：导入根缺失/无 StaticMesh/
    # 核心 LOD API 缺失时其内部整批失败，这里如实透传（失败即停）。
    # 无额外资产存在性后置条件——网格存在性已由第 1 步后置条件把关，
    # LOD 读回核对在子脚本内逐件做。
    return _run_new_script("setup_mesh_lods.py")


def step_animation_blueprints():
    ok, detail, manual = _run_new_script(
        "setup_animation_blueprints.py")
    missing = check_assets(EXPECTED_ANIM_BLUEPRINTS)
    if missing:
        return False, detail + "；缺 ABP %s" % missing, manual
    return ok, detail, manual


def step_character_blueprints():
    ok, detail, manual = _run_new_script(
        "setup_character_blueprints.py")
    missing = check_assets(EXPECTED_CHARACTER_BLUEPRINTS)
    if missing:
        return False, detail + "；缺蓝图 %s" % missing, manual
    return ok, detail, manual


def step_npc_blueprints():
    exec_script("create_npc_blueprints.py")
    missing = check_assets(EXPECTED_NPC_BLUEPRINTS)
    if missing:
        return False, "缺 NPC 蓝图 %s（看 [LD-NPC-BP] 日志）" % missing, []
    return True, "5 名 NPC 蓝图就位", [
        "NPC ABP 状态机手动搭（create_npc_blueprints 清单）；"
        "NPC 网格材质槽未换成末世母材质实例（第 10 步）前 Tint "
        "色调不生效"]


def step_building_blueprints():
    ok, detail, manual = _run_new_script(
        "create_building_blueprints.py")
    missing = check_assets(EXPECTED_BUILDING_BLUEPRINTS)
    if missing:
        return False, detail + "；缺建造蓝图 %s" % missing, manual
    return ok, detail, manual


def step_lootdrop_blueprint():
    ok, detail, manual = _run_new_script(
        "create_lootdrop_blueprint.py")
    missing = check_assets(EXPECTED_LOOTDROP_BLUEPRINTS)
    if missing:
        return False, detail + "；缺掉落物蓝图 %s" % missing, manual
    return ok, detail, manual


def step_wasteland_material():
    ok, detail, manual = _run_new_script(
        "create_wasteland_material.py")
    missing = check_assets(EXPECTED_WASTELAND_MATERIALS)
    if missing:
        return False, detail + "；缺末世母材质/实例 %s" % missing, manual
    return ok, detail, manual


def step_ghost_material():
    ok, detail, manual = _run_new_script("create_ghost_material.py")
    missing = check_assets(EXPECTED_GHOST_MATERIALS)
    if missing:
        return False, detail + "；缺 ghost 材质 %s" % missing, manual
    return ok, detail, manual


def step_weather_material():
    ok, detail, manual = _run_new_script("create_weather_material.py")
    missing = check_assets(EXPECTED_WEATHER_MATERIALS)
    if missing:
        return False, detail + "；缺天气材质/软边贴图 %s" % missing, manual
    return ok, detail, manual


def step_water_material():
    ok, detail, manual = _run_new_script("create_water_material.py")
    missing = check_assets(EXPECTED_WATER_MATERIALS)
    if missing:
        return False, detail + "；缺水面材质 %s" % missing, manual
    return ok, detail, manual


def step_main_level():
    exec_script("create_main_level.py")
    if not asset_exists(EXPECTED_LEVEL):
        return False, "关卡 %s 不存在（看 [LastDawn] 日志）" \
            % EXPECTED_LEVEL, []
    return True, "关卡 %s 就位" % EXPECTED_LEVEL, [
        "L_Main 正式地形/建筑/植被替换占位地面，烘焙光照+NavMesh",
        "PIE 目视末世后期/尘霾：默认档饱和约 0.7 灰黄、暗角轻、"
        "Bloom 低、颗粒关、远景灰黄尘霾；与母材质压饱和叠加过灰"
        "则回调一侧（看 [LastDawn] 后期/尘霾属性写入计数，失败"
        "属性在细节面板手动补）"]


def step_camp_level():
    # 生成：已存在跳过（ld_generate_camp01 的 FORCE_REBUILD=False
    # 本来就会中止报错，跳过避免日志误报失败；重建是手动决定，
    # 本入口不替用户清关卡）。不存在才生成，后置条件查资产。
    if asset_exists(CAMP_LEVEL):
        generated = "关卡 %s 已存在，跳过生成（不重建）" % CAMP_LEVEL
    else:
        exec_script("ld_generate_camp01.py")
        if not asset_exists(CAMP_LEVEL):
            return False, "生成后关卡 %s 仍不存在（看 [LD-Level] 日志）" \
                % CAMP_LEVEL, []
        generated = "关卡 %s 已生成" % CAMP_LEVEL
    # 剧情/据点补摆：生成脚本不摆这些、校验脚本却查，必须补。
    # create_main_level.py 顶部 LEVEL_PATH 写死 L_Main，靠源码
    # 精确替换指向营地（恰好一处，见 exec_script）；关卡已存在时
    # 它走 AUGMENT_EXISTING_LEVEL 只补缺失摆放并保存，幂等。
    # 其内部成败读不到（main 无返回值），以第 17 步营地校验为准。
    exec_script(
        "create_main_level.py",
        source_replacements=[(
            'LEVEL_PATH = "/Game/Maps/L_Main"',
            'LEVEL_PATH = "%s"' % CAMP_LEVEL)])
    return True, generated + "；剧情/据点摆放已幂等补齐" \
        "（内部成败看第 17 步 [LD-Validate] 报告）", [
        "LD_Camp01 烘焙光照+NavMesh Build Paths；占位材质/散布"
        "按 Docs/LevelGuide.md 换正式素材"]


def step_fast_travel_signs():
    """第 16 步：八牌快速旅行路牌摆放（Tools/Level 脚本）。

    第 15 步结束时当前关卡是 LD_Camp01，而路牌属于主关卡
    L_Main 的八牌路网，必须先切回 L_Main 再摆，否则八牌会
    摆进营地图。摆放脚本 exec 即跑 main()（无返回值），成败
    以异常为准，摆了几块/几块占位看脚本日志（[FastTravelSigns]
    前缀汇总），不假装读到了内部计数；真类未编译时摆
    TargetPoint 占位，编译后重跑本步自动替换。营地牌
    FT_CAMP 在八牌表内（直传回营）；LD_Camp01 的营地牌由
    第 15 步 create_main_level 补摆，与本步同 label/tag，
    L_Main 内不重复。
    """
    if not asset_exists(EXPECTED_LEVEL):
        return False, ("L_Main 不存在（第 14 步未建/被跳过），"
                       "无处摆路牌；先建主关卡再重跑本步"), [
            "快速旅行路牌未摆放：L_Main 缺失，建好主关卡后"
            "重跑 run_all_setup.py（或打开 L_Main 单独 exec "
            "Tools/Level/place_fast_travel_signs.py）"]
    level_editor = unreal.get_editor_subsystem(
        unreal.LevelEditorSubsystem)
    if level_editor is None or not level_editor.load_level(
            EXPECTED_LEVEL):
        return False, ("切回 L_Main 失败（LevelEditorSubsystem "
                       "不可用或关卡加载失败），路牌未摆放"), [
            "快速旅行路牌未摆放：手动打开 L_Main 后单独 exec "
            "Tools/Level/place_fast_travel_signs.py"]
    exec_script(os.path.join("..", "Level",
                             "place_fast_travel_signs.py"))
    return True, ("八牌路牌已摆入 L_Main（真类/占位与数量看 "
                  "[FastTravelSigns] 日志汇总）"), [
        "快速旅行路牌逐牌落位确认：七区牌为区中心偏移点、"
        "营地牌为篝火西南侧选点（待编辑器核对不挡出生/篝火），"
        "正式地形/建筑落位后逐牌确认不埋墙、不悬空、不挡主路；"
        "占位牌（TargetPoint）须在 C++ 编译后重跑第 16 步替换"
        "为真类",
        "路牌摆放后保存 L_Main 关卡（本步不自动保存，与第 13/14 "
        "步口径一致，防覆盖未确认的手工修改）"]


def step_validation():
    manual = []
    problems = []
    # ABP 校验（只读）：载入动画脚本调其 validate 函数
    namespace = exec_script("setup_animation_blueprints.py",
                            suppress_autorun=True)
    result = namespace["validate_animation_blueprints"]()
    manual.extend(result.get("manual") or [])
    if not result.get("ok"):
        problems.extend(result.get("failed") or ["AnimBP 校验未过"])
    # 全部预期资产复查一遍（防某步关了开关却以为齐了）
    for label, paths in (("音频", EXPECTED_AUDIO),
                         ("物品图标", EXPECTED_ICONS),
                         ("AnimBP", EXPECTED_ANIM_BLUEPRINTS),
                         ("角色蓝图", EXPECTED_CHARACTER_BLUEPRINTS),
                         ("NPC 蓝图", EXPECTED_NPC_BLUEPRINTS),
                         ("建造蓝图", EXPECTED_BUILDING_BLUEPRINTS),
                         ("掉落物蓝图", EXPECTED_LOOTDROP_BLUEPRINTS),
                         ("末世母材质", EXPECTED_WASTELAND_MATERIALS),
                         ("ghost 材质", EXPECTED_GHOST_MATERIALS),
                         ("天气材质", EXPECTED_WEATHER_MATERIALS),
                         ("水面材质", EXPECTED_WATER_MATERIALS)):
        missing = check_assets(paths)
        if missing:
            problems.append("%s 缺失 %s（对应步是否被开关关掉？）"
                            % (label, missing))
    if not asset_exists(EXPECTED_LEVEL):
        problems.append("关卡 %s 不存在" % EXPECTED_LEVEL)
    # 营地校验：关卡存在才跑（该脚本只读、自动打开 LD_Camp01；
    # 其 FAIL 只打日志不抛异常，这里无法读其内部结果，如实标注
    # 须看 [LD-Validate] 报告，不把跑过当通过）。
    if asset_exists(CAMP_LEVEL):
        exec_script("ld_validate_camp01.py")
        manual.append("已跑 ld_validate_camp01.py：逐项看 "
                      "[LD-Validate] 报告，FAIL 项按提示修"
                      "（本入口读不到其内部计数，不宣称校验通过）")
    elif globals().get("RUN_CAMP_LEVEL"):
        # 第 15 步开着却没营地：那步应已失败停下或被 STOP_ON_FAILURE
        # =False 放行到这里，属真缺失，按校验问题报。
        problems.append("关卡 %s 不存在（第 15 步营地生成未产出，"
                        "看 [LD-Level] 日志）" % CAMP_LEVEL)
    else:
        manual.append("LD_Camp01 不存在且 RUN_CAMP_LEVEL=False，"
                      "未跑营地校验；要生成营地把该开关打开重跑"
                      "本入口（第 15 步生成+剧情补摆，第 17 步校验）")
    if problems:
        return False, "校验问题：%s" % problems, manual
    return True, "资产复查齐全（状态机/营地报告仍须人工看）", manual


STEPS = [
    ("RUN_IMPORT", "1 素材导入 import_cc0_assets.py", step_import),
    ("RUN_AUDIO_IMPORT", "2 音频导入 import_audio_assets.py",
     step_audio_import),
    ("RUN_ICON_IMPORT", "3 物品图标导入 import_item_icons.py",
     step_icon_import),
    ("RUN_MESH_LODS", "4 网格 LOD 装配 setup_mesh_lods.py",
     step_mesh_lods),
    ("RUN_ANIMATION_BLUEPRINTS",
     "5 动画蓝图 setup_animation_blueprints.py",
     step_animation_blueprints),
    ("RUN_CHARACTER_BLUEPRINTS",
     "6 角色蓝图 setup_character_blueprints.py",
     step_character_blueprints),
    ("RUN_NPC_BLUEPRINTS", "7 NPC 蓝图 create_npc_blueprints.py",
     step_npc_blueprints),
    ("RUN_BUILDING_BLUEPRINTS",
     "8 建造蓝图 create_building_blueprints.py",
     step_building_blueprints),
    ("RUN_LOOTDROP_BLUEPRINT",
     "9 掉落物蓝图 create_lootdrop_blueprint.py",
     step_lootdrop_blueprint),
    ("RUN_WASTELAND_MATERIAL",
     "10 末世母材质 create_wasteland_material.py",
     step_wasteland_material),
    ("RUN_GHOST_MATERIAL",
     "11 ghost 材质 create_ghost_material.py",
     step_ghost_material),
    ("RUN_WEATHER_MATERIAL",
     "12 天气材质 create_weather_material.py",
     step_weather_material),
    ("RUN_WATER_MATERIAL",
     "13 水面材质 create_water_material.py",
     step_water_material),
    ("RUN_MAIN_LEVEL", "14 主关卡 create_main_level.py",
     step_main_level),
    ("RUN_CAMP_LEVEL",
     "15 营地关卡 ld_generate_camp01.py + 剧情补摆",
     step_camp_level),
    ("RUN_FAST_TRAVEL_SIGNS",
     "16 快速旅行路牌摆放 ../Level/place_fast_travel_signs.py",
     step_fast_travel_signs),
    ("RUN_VALIDATION", "17 校验 validate + 资产复查 + 营地校验",
     step_validation),
]


def main():
    """返回 {"ok","done","failed","manual"}；单独 exec 时自动跑。"""
    result = {"ok": True, "done": [], "failed": [], "manual": []}
    if unreal is None:
        log("未检测到 unreal 模块（本机无 UE）：只打印步骤计划，"
            "不 exec 子脚本。请到装 UE 5.5 的电脑在编辑器里运行。")
        for switch, name, _fn in STEPS:
            log("计划 %s（开关 %s=%s）"
                % (name, switch, globals().get(switch)))
        log("跑完仍须手动：")
        for line in GLOBAL_MANUAL:
            log("  手动 " + line)
        result["ok"] = False
        result["failed"].append("无 UE 环境，未执行装配（干跑）")
        result["manual"].extend(GLOBAL_MANUAL)
        return result

    log("一键装配开始（失败即停=%s）。运行前请已保存当前关卡、"
        "C++ 已编译。" % STOP_ON_FAILURE)
    stopped_at = None
    for switch, name, fn in STEPS:
        if not globals().get(switch):
            log("跳过 %s（开关 %s=False）" % (name, switch))
            continue
        log("=" * 60)
        log("开始 %s" % name)
        try:
            ok, detail, manual = fn()
        except Exception as exc:  # 子脚本异常 = 本步失败
            ok, detail, manual = False, "异常：%s" % exc, []
        result["manual"].extend(manual)
        if ok:
            result["done"].append(name)
            log("完成 %s：%s" % (name, detail))
        else:
            result["ok"] = False
            result["failed"].append("%s：%s" % (name, detail))
            log_error("失败 %s：%s" % (name, detail))
            if STOP_ON_FAILURE:
                stopped_at = name
                break

    result["manual"].extend(GLOBAL_MANUAL)
    log("=" * 60)
    log("一键装配汇总：成功 %d 步 %s；失败 %d 步%s"
        % (len(result["done"]), result["done"],
           len(result["failed"]),
           "；停在 %s，后续步未跑" % stopped_at if stopped_at else ""))
    for line in result["failed"]:
        log_error("  失败 " + line)
    log("仍需手动（%d 项，去重后逐项做）：" % len(result["manual"]))
    seen = set()
    for line in result["manual"]:
        if line not in seen:
            seen.add(line)
            log("  手动 " + line)
    if result["ok"]:
        log("装配脚本全部跑完。注意：这不等于可打包——手动项做完、"
            "PIE 实测、烘焙/NavMesh 后再走 Docs/Packaging.md。")
    # 哨兵 JSON：CI 不只 grep 汇总行，还校验本文件 ok/failed，
    # 防日志截断或汇总行误读造成假绿。写失败只打日志不改结果。
    try:
        sentinel = os.path.join(unreal.Paths.project_dir(),
                                "ci-setup-result.json")
        with open(sentinel, "w", encoding="utf-8") as fh:
            json.dump(result, fh, ensure_ascii=False, indent=2)
        log("哨兵结果已写 %s（ok=%s）" % (sentinel, result["ok"]))
    except Exception as exc:
        log_error("哨兵结果写入失败：%s" % exc)
    return result


if not globals().get("LD_SUPPRESS_AUTORUN"):
    main()

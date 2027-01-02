# -*- coding: utf-8 -*-
"""
《最后曙光 LAST DAWN》UE5 安卓版 —— 物品图标一键导入脚本
==============================================================
用途：在装有 UE 5.5 的电脑上，把 Content/UI/Icons/ 下自制物品图标 PNG
（Tools/generate_item_icons.py 程序化绘制，清单/授权见
Docs/AssetManifest.md 自制图标节）批量导入为 Texture2D 资产，资产路径
与 Source/LastDawn/Systems/LDItemTypes.cpp 的约定软引用逐字一致
（/Game/UI/Icons/T_Icon_<ItemId>），导入后背包/快捷栏经
LDItems::ResolveIcon 自动取到、零逐行接线。

用法（编辑器内）：
  1. 确认已启用 Python Editor Script Plugin（.uproject 已预置）。
  2. Window > Developer Tools > Output Log，底部切 Python 输入框，执行：
         exec(open(r"<工程路径>/Tools/EditorScripts/import_item_icons.py",
                   encoding="utf-8").read())
  3. 首次建议先把 DRY_RUN 改 True 看计划，确认 [LD-IconImport] 日志
     无异常后再正式跑。

用法（命令行无界面）：
    UnrealEditor-Cmd.exe LastDawn.uproject -run=pythonscript ^
        -script="Tools/EditorScripts/import_item_icons.py"

完整性（整批口径）：CATALOG 110 件任一 PNG 缺失即整批报错中止、不导入
任何一件（避免背包里一半格子有图标一半色块还查不出原因）；先跑
Tools/generate_item_icons.py 补齐再导入。

幂等：目标资产已存在默认跳过导入（不覆盖手改资产），但仍补做后处理
并保存——后处理是幂等赋值，重复跑结果一致；图标重绘后要刷新资产把
FORCE_REIMPORT 改 True（replace_existing 覆盖同名资产）。

后处理口径（手机预算）：sRGB 开、TEXTUREGROUP_UI、关 Mipmap
（256 图标原尺寸显示，省内存与带宽）、上限 256；压缩走默认
（TC_DEFAULT），安卓 ASTC 靠打包 -cookflavor=ASTC，不在资产侧写死。

如实标注：本脚本在本机（无 UE、无显卡）编写，只通过了 python3 语法
验证与无 unreal 环境下的计划干跑，**未在 UE 编辑器实跑**；拿不准的
API 全部 try/except 包住，失败只打 [WARN] 跳过该步，首次实跑对照
Output Log 核对。

注意（源文件位置）：PNG 源文件放在 Content/UI/Icons/ 下，UE 不会把
它们打包进游戏（只打包 .uasset），但会让工程体积虚胖；导入确认无误
后可把 PNG 挪到工程外（如 <工程>/ArtSource/UI/Icons/）再打包，挪走后
本脚本会整批报缺失、不会重复导入（已导入资产不受影响）。
"""

import os

try:
    import unreal
except ImportError:  # 本机无 UE 时允许干跑打印计划
    unreal = None

# ============================================================================
# 开关（在编辑器里改这里即可）
# ============================================================================
FORCE_REIMPORT = False   # True=已存在也重新导入并覆盖（图标重绘后用）
DRY_RUN = False          # True=只打印导入计划，不真正导入
SAVE_AFTER_IMPORT = True

LOG_PREFIX = "[LD-IconImport] "
DEST_PATH = "/Game/UI/Icons"

# 约定表：ItemId 与 LDItemTypes.cpp 内置默认表逐字一致；
# 源文件 Content/UI/Icons/T_Icon_<ItemId>.png -> 资产 /Game/UI/Icons/T_Icon_<ItemId>。
# 新增物品三处同步：LDItemTypes.cpp、Tools/generate_item_icons.py、这里。
CATALOG = [
    "Wood", "Stone", "Scrap", "Fiber", "Herb", "Plank", "DirtyWater",
    "Ammo_Arrow", "Ammo_9mm", "Ammo_556", "Ammo_12g",
    "Food", "CookedFood", "CleanWater", "Bandage",
    "StoneAxe", "WoodenClub", "Torch",
    "ClothCap", "ClothJacket", "ClothPants",
    "ScrapHelmet", "ScrapChestplate", "ScrapLeggings",
    "CropSeed", "RawMeat", "Hide", "Bone", "Feather",
    "RawFish", "CookedFish",
    "AntiInfectionSerum", "DisinfectantBandage",
    "HerbTea", "HeartyStew", "FishSoup",
    "OldCoin",
    "AntiRadPill", "HazmatSuit",
    "GasCan",
    "RedDotSight", "Scope4x", "Suppressor", "Compensator",
    "ExtendedMag", "QuickMag", "DrumMag", "VerticalGrip",
    "LaserSight", "GripWrap",
    "Molotov", "PipeBomb",
    "Egg", "SheepMilk", "Flare",
    "SniperRifle", "Ammo_762",
    "SimpleSplint",
    "WoodenBow",
    "RoastedEgg",
    "NoiseDecoy",
    "DogCollar", "DogScoutCollar", "DogSaddlebag",
    "DogReinforcedSaddlebag", "DogHideVest", "DogScrapVest",
    "FermentedBrew",
    "VenomCoating", "IncendiaryCoating", "ParalyzingCoating",
    "ElectronicParts",
    "DriedMeat", "DriedFish",
    "Fertilizer", "Honey", "Beeswax",
    "Leather",
    "LeatherCap", "LeatherJacket", "LeatherPants",
    "Charcoal", "SmokedMeat",
    "Cloth",
    "Salt",
    "Cheese", "GlassJar",
    "CheeseStew",
    "CannedMeat", "PickledEgg",
    "Wheat", "Flour", "Bread",
    "CookingOil", "FriedFish",
    "WheatSeed",
    "Clay", "ClayPot",
    "SilkThread", "SilkCloth",
    "MulberryLeaf",
    "LeatherSilkCap", "LeatherSilkJacket", "LeatherSilkPants",
    "DyedCloth", "DyedSilk", "CamoJacket",
    "CamoCap", "CamoPants",
    "Spirits",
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


def set_prop(obj, name, value, ctx=""):
    try:
        obj.set_editor_property(name, value)
        return True
    except Exception:
        pass
    try:
        setattr(obj, name, value)
        return True
    except Exception as exc:
        log_warn("设置属性失败 %s.%s=%r: %s" % (ctx, name, value, exc))
        return False


def find_icons_dir():
    """定位工程 Content/UI/Icons 目录：优先 UE Paths API，回退脚本相对路径。"""
    if unreal is not None:
        for getter in ("project_content_dir", "project_dir"):
            try:
                path = getattr(unreal.Paths, getter)()
                path = unreal.Paths.convert_relative_path_to_full(path)
                if getter == "project_dir":
                    path = os.path.join(path, "Content")
                cand = os.path.join(path, "UI", "Icons")
                if os.path.isdir(cand):
                    return cand
            except Exception as exc:
                log_warn("Paths.%s 定位失败: %s" % (getter, exc))
    # Tools/EditorScripts/ -> 工程根 -> Content/UI/Icons
    here = os.path.dirname(os.path.abspath(__file__)) \
        if "__file__" in globals() else os.getcwd()
    return os.path.normpath(os.path.join(here, "..", "..", "Content", "UI", "Icons"))


def post_process(asset, asset_name):
    """UI 图标后处理：sRGB / UI 纹理组 / 关 Mipmap / 上限 256（幂等赋值）。"""
    set_prop(asset, "srgb", True, asset_name)
    try:
        set_prop(asset, "lod_group", unreal.TextureGroup.TEXTUREGROUP_UI,
                 asset_name)
    except Exception as exc:
        log_warn("%s 设置 TEXTUREGROUP_UI 失败: %s" % (asset_name, exc))
    try:
        set_prop(asset, "mip_gen_settings",
                 unreal.TextureMipGenSettings.TMGS_NO_MIPMAPS, asset_name)
    except Exception as exc:
        log_warn("%s 关 Mipmap 失败: %s" % (asset_name, exc))
    set_prop(asset, "max_texture_size", 256, asset_name)


def main():
    icons_dir = find_icons_dir()
    log("源目录: %s" % icons_dir)

    # —— 整批完整性检查：任一缺失整批报错中止 ——
    plan = []      # (item_id, src_png, asset_name, asset_path)
    missing = []
    for item_id in CATALOG:
        asset_name = "T_Icon_" + item_id
        src = os.path.join(icons_dir, asset_name + ".png")
        if os.path.isfile(src):
            plan.append((item_id, src, asset_name,
                         DEST_PATH + "/" + asset_name))
        else:
            missing.append(asset_name + ".png")
    if missing:
        log_error("缺失 %d/%d 件图标源文件，整批中止、未导入任何一件: %s"
                  % (len(missing), len(CATALOG), ", ".join(missing)))
        log_error("先跑 Tools/generate_item_icons.py 补齐（系统 python3+PIL），"
                  "或确认 PNG 未被挪出 Content/UI/Icons/。")
        return False

    log("计划导入 %d 件 -> %s (DRY_RUN=%s, FORCE_REIMPORT=%s)"
        % (len(plan), DEST_PATH, DRY_RUN, FORCE_REIMPORT))
    for item_id, src, asset_name, asset_path in plan:
        log("  %s -> %s" % (os.path.basename(src), asset_path))

    if DRY_RUN or unreal is None:
        log("干跑结束（%s），未导入。"
            % ("DRY_RUN=True" if DRY_RUN else "无 unreal 环境"))
        return True

    asset_tools = unreal.AssetToolsHelpers.get_asset_tools()
    imported, skipped, failed = 0, 0, 0
    for item_id, src, asset_name, asset_path in plan:
        exists = unreal.EditorAssetLibrary.does_asset_exist(asset_path)
        if exists and not FORCE_REIMPORT:
            skipped += 1
            log("已存在跳过导入（仍补后处理）: %s" % asset_path)
        else:
            task = unreal.AssetImportTask()
            task.filename = src
            task.destination_path = DEST_PATH
            task.destination_name = asset_name
            task.replace_existing = True
            task.automated = True
            task.save = False   # 后处理完统一保存
            try:
                asset_tools.import_asset_tasks([task])
            except Exception as exc:
                failed += 1
                log_warn("导入失败 %s: %s" % (asset_name, exc))
                continue
            if not unreal.EditorAssetLibrary.does_asset_exist(asset_path):
                failed += 1
                log_warn("导入后资产不存在（查 Output Log 导入报错）: %s"
                         % asset_path)
                continue
            imported += 1
            log("已导入: %s" % asset_path)

        asset = unreal.EditorAssetLibrary.load_asset(asset_path)
        if asset is None:
            failed += 1
            log_warn("加载资产失败，跳过后处理: %s" % asset_path)
            continue
        post_process(asset, asset_name)
        if SAVE_AFTER_IMPORT:
            try:
                unreal.EditorAssetLibrary.save_loaded_asset(asset)
            except Exception as exc:
                log_warn("保存失败 %s: %s" % (asset_path, exc))

    log("完成: 导入 %d、跳过 %d、失败 %d（共 %d）"
        % (imported, skipped, failed, len(plan)))
    if failed:
        log_error("有 %d 件失败，整批未达标，对照上面 [WARN] 处理后重跑（幂等）。"
                  % failed)
        return False
    return True


if __name__ == "__main__" or unreal is not None:
    main()

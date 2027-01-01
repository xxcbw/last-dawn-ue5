# -*- coding: utf-8 -*-
"""
《最后曙光 LAST DAWN》UE5 安卓版 —— 掉落物蓝图 BP_LootDrop 装配脚本
============================================================

用途：为 ALDLootDrop（Source/LastDawn/Combat/LDLootDrop.h）建
蓝图子类 /Game/Loot/Blueprints/BP_LootDrop，把按物品类别选的
Kenney CC0 正式网格写进 CDO 的分类网格软引用字段
（resource_mesh / consumable_mesh / tool_mesh / build_kit_mesh /
quest_item_mesh / misc_mesh + 水/食物/医疗/弹药细分覆盖
water_mesh / food_mesh / medical_mesh / ammo_mesh），供美术在
编辑器里调整掉落物外观，不必改代码。

与 C++ 的分工（重要）：C++ 构造函数已按同一组约定路径预填
分类网格，InitDrop 时按类别（ELDItemCategory + ItemId 细分）
选网格、按包围盒归一化缩放、写类别色调、悬浮旋转；所以生成
点用 ALDLootDrop 基类（箭矢回收、DiscardLootDropClass 未填）
也有正式模型，本蓝图不是运行时必需品。蓝图 CDO 覆写同一组
字段后，只有以 BP_LootDrop 为类生成的掉落物用覆写值；候选链
回退（首选缺失改用候选）也只修蓝图实例——基类实例仍按 C++
首选路径加载、缺失回退占位盒，首选真缺失时须同步改
LDLootDrop.cpp 构造函数路径。生成点把 LootDropClass /
DiscardLootDropClass 指向 BP_LootDrop 属集成接线，不在本脚本
范围（见 Docs/LootDropBlueprints.md 手动项）。

类别 -> 网格映射（源文件均在 Content/_ThirdParty 下真实存在，
已逐个清点并用 import_cc0_assets.py 的 plan_imports 干跑核对
全部候选路径都在导入计划内；导入后路径按其 SOURCE_RULES
推导：_ThirdParty/Kenney_SurvivalKit -> /Game/Environment/
Imported/Kenney_SurvivalKit，Kenney_BlasterKit ->
/Game/Weapons/Imported/Kenney_BlasterKit，剩余段
Models/FBX format 消毒为 Models/FBX_format，文件名连字符
消毒为下划线）：
    Resource   材料     resource-wood    (SurvivalKit)
    Consumable 消耗品   box-open         (SurvivalKit)
    Tool       工具/武器 tool-axe        (SurvivalKit)
    BuildKit   建造套件 resource-planks  (SurvivalKit)
    QuestItem  任务物品 chest            (SurvivalKit)
    Misc       杂项     crate-small      (BlasterKit)
    Water      水(细分) bottle           (SurvivalKit)
    Food       食物(细分) fish           (SurvivalKit)
    Medical    医疗(细分) box            (SurvivalKit)
    Ammo       弹药(细分) clip-small     (BlasterKit)
每项另备候选链（同为真实源文件，见 MESH_TABLE）：首选缺失时
按序试候选，实际用了哪条打进日志；全部候选缺失则预检整批
中止并列全缺失路径，不创建半成品蓝图、不假填不存在的资产。
两包均为 CC0（各自 License.txt）。

CDO 同步值：分类网格 10 项 + Mesh 组件默认网格（Misc 箱，
仅编辑器预览用，运行时 InitDrop 按类别重选并归一化缩放；
预览缩放按包围盒现算到 55cm，读不到包围盒回退 1 并警告）+
吸附/拾取/超时/丢弃延迟与外观开关（与 C++ 默认一致：
Magnet 320 / Pickup 90 / Despawn 120s / 丢弃延迟 1s /
悬浮旋转开 / 色调开 / 缩放倍率 1 / 动画半径 1500cm）。
Mesh 组件沿用父类（无碰撞、不投阴影，手机口径），脚本不改
碰撞/阴影/mobility。

打包进包：C++ 软引用是代码字符串，Cooker 不自动收集依赖；
须靠 Config/DefaultGame.ini 的 DirectoriesToAlwaysCook 含
/Game/Loot/Blueprints（集成统一接，本脚本不改 Config）。
分类网格本身经蓝图 CDO 硬引用进包；基类实例走的约定路径
网格若蓝图未生成则可能未进包、真机回退占位盒——生成蓝图
并 Cook 目录后两条路都通。

前置条件：1. C++ 已在 UE 5.5 编译（否则父类不存在，预检
中止）；2. 已跑 import_cc0_assets.py 导入 Kenney 网格；
3. Python 插件。
用法（编辑器内）：
    exec(open(r"<工程路径>/Tools/EditorScripts/"
              "create_lootdrop_blueprint.py", encoding="utf-8").read())
集成方也可经 run_all_setup.py 统一接线后自动跑（本脚本
main() 返回 {"ok","done","failed","manual"} 供汇总，
LD_SUPPRESS_AUTORUN 载入时不自动执行）。

幂等：蓝图已存在则复用并把默认值（分类网格/预览网格/半径/
开关）重置为本表后重新编译保存，事件图手改不动；已有资产
父类不是 ALDLootDrop 则警告跳过，不覆盖。

如实标注：本脚本在本机（无 UE、无显卡）编写，只过
py_compile 与无 unreal 干跑，**未在 UE 编辑器实跑**，不宣称
已生成蓝图/已打包 APK。手机架构口径不变（Mobile Forward +
Vulkan、默认均衡档 1920x864~2218x1024 动态/近景 2K/阴影
2048/目标 60 帧不烫，极致档手动 2772x1280）；掉落物为低模
CC0、无碰撞不投阴影、悬浮旋转复用 0.1s 降频 Tick 且 1500cm
外不算，默认档开销以真机实测为准。
"""

try:
    import unreal
except ImportError:  # 本机无 UE 时允许干跑打印计划（见 main）
    unreal = None

# ============================================================================
# 配置表（改映射改这里 + 同步 LDLootDrop.cpp 构造函数，重跑生效）
# ============================================================================
BP_DIR = "/Game/Loot/Blueprints"
BP_NAME = "BP_LootDrop"
PARENT_CLASS_PATH = "/Script/LastDawn.LDLootDrop"

_SURVIVAL = ("/Game/Environment/Imported/Kenney_SurvivalKit"
             "/Models/FBX_format/")
_BLASTER = ("/Game/Weapons/Imported/Kenney_BlasterKit"
            "/Models/FBX_format/")

# 每行：field 为 CDO 软引用字段的 python 名（C++ 成员蛇形化）；
# label 类别/细分名；candidates 导入后网格候选链（首选在前，
# 与 LDLootDrop.cpp 构造函数首选逐字一致）。
MESH_TABLE = [
    {"field": "resource_mesh", "label": "Resource 材料",
     "candidates": [_SURVIVAL + "resource_wood",
                    _SURVIVAL + "resource_stone",
                    _SURVIVAL + "box"]},
    {"field": "consumable_mesh", "label": "Consumable 消耗品",
     "candidates": [_SURVIVAL + "box_open",
                    _SURVIVAL + "box",
                    _SURVIVAL + "chest"]},
    {"field": "tool_mesh", "label": "Tool 工具/武器",
     "candidates": [_SURVIVAL + "tool_axe",
                    _SURVIVAL + "tool_hammer",
                    _SURVIVAL + "tool_pickaxe"]},
    {"field": "build_kit_mesh", "label": "BuildKit 建造套件",
     "candidates": [_SURVIVAL + "resource_planks",
                    _SURVIVAL + "box_large",
                    _SURVIVAL + "box"]},
    {"field": "quest_item_mesh", "label": "QuestItem 任务物品",
     "candidates": [_SURVIVAL + "chest",
                    _SURVIVAL + "box_large_open",
                    _SURVIVAL + "box_large"]},
    {"field": "misc_mesh", "label": "Misc 杂项",
     "candidates": [_BLASTER + "crate_small",
                    _BLASTER + "crate_medium",
                    _SURVIVAL + "box"]},
    {"field": "water_mesh", "label": "Water 水(细分)",
     "candidates": [_SURVIVAL + "bottle",
                    _SURVIVAL + "bottle_large",
                    _SURVIVAL + "bucket"]},
    {"field": "food_mesh", "label": "Food 食物(细分)",
     "candidates": [_SURVIVAL + "fish",
                    _SURVIVAL + "fish_large",
                    _SURVIVAL + "box_open"]},
    {"field": "medical_mesh", "label": "Medical 医疗(细分)",
     "candidates": [_SURVIVAL + "box",
                    _SURVIVAL + "box_open",
                    _SURVIVAL + "chest"]},
    {"field": "ammo_mesh", "label": "Ammo 弹药(细分)",
     "candidates": [_BLASTER + "clip_small",
                    _BLASTER + "clip_large",
                    _BLASTER + "bullet_foam"]},
]

# CDO 数值默认值（与 LDLootDrop.h 默认一致，重置时写回）
CDO_VALUES = [
    ("magnet_radius", 320.0),
    ("pickup_radius", 90.0),
    ("despawn_seconds", 120.0),
    ("discard_pickup_delay_seconds", 1.0),
    ("b_enable_hover_spin", True),
    ("b_apply_category_tint", True),
    ("visual_scale_multiplier", 1.0),
    ("visual_anim_radius", 1500.0),
]

# Mesh 组件编辑器预览目标最大边长（cm，与 C++ Misc 目标一致）
PREVIEW_TARGET_CM = 55.0

LOG_PREFIX = "[LD-Loot-BP] "


# ============================================================================
# 日志与属性小工具（与 create_building_blueprints.py 同口径）
# ============================================================================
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
        log_warn("设置属性失败 %s.%s=%r：%s" % (ctx, name, value, exc))
        return False


def get_prop(obj, name, default=None):
    try:
        return obj.get_editor_property(name)
    except Exception:
        pass
    try:
        return getattr(obj, name)
    except Exception:
        return default


def asset_path_of(obj):
    try:
        return obj.get_path_name()
    except Exception:
        return repr(obj)


# ============================================================================
# 网格查找与预览缩放
# ============================================================================
def find_mesh(row):
    """按候选链找导入网格，返回 (StaticMesh 资产, 实际路径)。"""
    lib = unreal.EditorAssetLibrary
    for path in row["candidates"]:
        try:
            if lib.does_asset_exist(path):
                asset = lib.load_asset(path)
                if asset is not None:
                    if path != row["candidates"][0]:
                        log_warn("%s 首选网格缺失，改用候选 %s"
                                 "（只修蓝图实例，基类实例仍走 C++ "
                                 "首选路径，见文件头）"
                                 % (row["label"], path))
                    return asset, path
                log_warn("资产存在但加载失败：%s" % path)
        except Exception as exc:
            log_warn("查资产失败 %s：%s" % (path, exc))
    return None, None


def mesh_bounds(mesh):
    """读网格包围盒，返回 (min_xyz, max_xyz) 三元组或 None。"""
    try:
        bounds = mesh.get_bounds()
        origin, extent = bounds.origin, bounds.box_extent
        return ((origin.x - extent.x, origin.y - extent.y,
                 origin.z - extent.z),
                (origin.x + extent.x, origin.y + extent.y,
                 origin.z + extent.z))
    except Exception:
        pass
    for prop in ("bounding_box", "extended_bounds"):
        box = get_prop(mesh, prop)
        if box is None:
            continue
        try:
            lo, hi = box.min, box.max
            return (lo.x, lo.y, lo.z), (hi.x, hi.y, hi.z)
        except Exception:
            continue
    return None


def preview_scale(mesh):
    """预览缩放：最大边归一化到 PREVIEW_TARGET_CM（运行时 C++
    按类别目标重算，这里只为编辑器里打开蓝图不至于过大过小）。
    包围盒不可用/退化时回退 1 并警告。"""
    bounds = mesh_bounds(mesh)
    if bounds is None:
        log_warn("读不到预览网格包围盒，预览缩放回退 1；"
                 "运行时缩放由 C++ 按类别目标现算，不受影响")
        return 1.0
    lo, hi = bounds
    max_dim = max(hi[i] - lo[i] for i in range(3))
    if max_dim <= 1.0:
        log_warn("预览网格包围盒退化（最大边 %.2fcm），预览缩放回退 1"
                 % max_dim)
        return 1.0
    return PREVIEW_TARGET_CM / max_dim


# ============================================================================
# 蓝图创建与 CDO 写入（模板同 create_building_blueprints.py）
# ============================================================================
def ensure_directory(path):
    lib = unreal.EditorAssetLibrary
    try:
        if not lib.does_directory_exist(path):
            lib.make_directory(path)
    except Exception as exc:
        log_warn("建目录失败 %s：%s" % (path, exc))


def load_parent_class():
    try:
        return unreal.load_class(None, PARENT_CLASS_PATH)
    except Exception as exc:
        log_warn("load_class 失败 %s：%s" % (PARENT_CLASS_PATH, exc))
        return None


def get_cdo(bp):
    gen = get_prop(bp, "generated_class")
    if gen is None:
        try:
            gen = bp.generated_class()
        except Exception:
            gen = None
    if gen is None:
        return None
    try:
        return gen.get_default_object()
    except Exception:
        pass
    try:
        return unreal.get_default_object(gen)
    except Exception as exc:
        log_warn("取 CDO 失败 %s：%s" % (asset_path_of(bp), exc))
        return None


def compile_and_save(asset, label):
    try:
        unreal.BlueprintEditorLibrary.compile_blueprint(asset)
    except Exception as exc:
        log_warn("编译失败 %s：%s（请在编辑器打开后手动 Compile）"
                 % (label, exc))
    try:
        unreal.EditorAssetLibrary.save_loaded_asset(asset)
    except Exception as exc:
        log_warn("保存失败 %s：%s" % (label, exc))


def ensure_blueprint(parent_cls):
    """建/取 BP_LootDrop；已有但父类不对则返回 None 不覆盖。"""
    path = BP_DIR + "/" + BP_NAME
    lib = unreal.EditorAssetLibrary
    if lib.does_asset_exist(path):
        bp = lib.load_asset(path)
        if bp is None:
            log_error("蓝图存在但加载失败：%s" % path)
            return None
        existing_parent = get_prop(bp, "parent_class")
        if existing_parent is not None and \
                asset_path_of(existing_parent) != PARENT_CLASS_PATH:
            log_error("已有资产 %s 父类是 %s，不是 %s，跳过不覆盖；"
                      "确认无用后手动删除再重跑"
                      % (path, asset_path_of(existing_parent),
                         PARENT_CLASS_PATH))
            return None
        log("蓝图已存在，复用并重置默认值：%s" % path)
        return bp
    factory = unreal.BlueprintFactory()
    set_prop(factory, "parent_class", parent_cls, "BlueprintFactory")
    tools = unreal.AssetToolsHelpers.get_asset_tools()
    bp = tools.create_asset(BP_NAME, BP_DIR, unreal.Blueprint, factory)
    if bp is None:
        log_error("创建蓝图失败：%s（父类 %s）" % (path, PARENT_CLASS_PATH))
        return None
    log("已创建蓝图：%s" % path)
    return bp


def get_mesh_component(cdo, label):
    comp = get_prop(cdo, "mesh")  # ALDLootDrop::Mesh 的 python 名
    if comp is not None:
        return comp
    try:
        comps = cdo.get_components_by_class(unreal.StaticMeshComponent)
    except Exception as exc:
        log_warn("%s 取静态网格组件失败：%s" % (label, exc))
        return None
    if comps:
        if len(comps) > 1:
            log_warn("%s 有 %d 个 StaticMeshComponent，取第一个；"
                     "请在编辑器核对" % (label, len(comps)))
        return comps[0]
    log_warn("%s CDO 上找不到 StaticMeshComponent" % label)
    return None


def apply_defaults(bp, meshes):
    """把分类网格/数值/预览网格写进蓝图 CDO。返回关键项是否写上。

    meshes: {field: (StaticMesh 资产, 实际路径)}，预检已保证
    10 项齐全。软引用字段直接赋资产对象（编辑器属性接受对象
    转软引用）；赋失败逐项警告并计入失败，不假报写上。"""
    label = asset_path_of(bp)
    cdo = get_cdo(bp)
    if cdo is None:
        log_error("%s 取不到 CDO，默认值未写入" % label)
        return False
    ok = True
    for row in MESH_TABLE:
        mesh, _path = meshes[row["field"]]
        if not set_prop(cdo, row["field"], mesh, label):
            log_error("%s 分类网格字段 %s（%s）写入失败，"
                      "请在蓝图 Details 手动选 %s"
                      % (label, row["field"], row["label"],
                         asset_path_of(mesh)))
            ok = False
    for name, value in CDO_VALUES:
        set_prop(cdo, name, value, label)
    # Mesh 组件预览网格 = Misc 箱（运行时 InitDrop 按类别重选）
    comp = get_mesh_component(cdo, label)
    if comp is None:
        return False
    misc_mesh, _path = meshes["misc_mesh"]
    mesh_ok = False
    try:
        comp.set_static_mesh(misc_mesh)
        mesh_ok = True
    except Exception as exc:
        log_warn("%s set_static_mesh 失败：%s" % (label, exc))
        mesh_ok = set_prop(comp, "static_mesh", misc_mesh, label)
    if not mesh_ok:
        log_error("%s 预览网格指定失败，请在蓝图 Mesh 组件手动选 %s"
                  % (label, asset_path_of(misc_mesh)))
        return False
    s = preview_scale(misc_mesh)
    set_prop(comp, "relative_scale3d", unreal.Vector(s, s, s), label)
    set_prop(comp, "relative_location",
             unreal.Vector(0.0, 0.0, 20.0), label)
    set_prop(comp, "relative_rotation", unreal.Rotator(0.0, 0.0, 0.0),
             label)
    # 碰撞/阴影/mobility 沿用父类（无碰撞、不投阴影，手机口径）
    return ok


def print_plan():
    log("计划（干跑）：父类 %s -> %s/%s"
        % (PARENT_CLASS_PATH, BP_DIR, BP_NAME))
    for row in MESH_TABLE:
        log("计划 %s 字段 %s 候选网格 %s"
            % (row["label"], row["field"],
               " | ".join(row["candidates"])))
    log("CDO 数值默认值：%s" % (CDO_VALUES,))


# ============================================================================
# 主流程
# ============================================================================
def main():
    """返回 {"ok","done","failed","manual"} 供 run_all_setup.py 汇总。"""
    result = {"ok": True, "done": [], "failed": [], "manual": []}
    if unreal is None:
        log("未检测到 unreal 模块（本机无 UE）：只打印计划，不创建蓝图。"
            "请到装 UE 5.5 的电脑在编辑器里运行。")
        print_plan()
        result["ok"] = False
        result["failed"].append("无 UE 环境，未创建掉落物蓝图（干跑）")
        return result

    # --- 预检：父类 + 全部 10 项分类网格，缺任一整批中止 ---
    parent_cls = load_parent_class()
    meshes = {}
    missing = []
    if parent_cls is None:
        missing.append("父类 %s（C++ 未编译？先在 UE 里编译工程）"
                       % PARENT_CLASS_PATH)
    for row in MESH_TABLE:
        mesh, path = find_mesh(row)
        if mesh is None:
            missing.append("%s 网格，候选路径 %s（先跑 "
                           "import_cc0_assets.py 导入）"
                           % (row["label"],
                              " | ".join(row["candidates"])))
        else:
            meshes[row["field"]] = (mesh, path)
            log("%s -> %s" % (row["label"], path))
    if missing:
        result["ok"] = False
        result["failed"].extend(missing)
        log_error("预检失败，缺失 %d 项，整批中止（未创建任何蓝图）："
                  % len(missing))
        for line in missing:
            log_error("  缺失 " + line)
        return result

    ensure_directory(BP_DIR)
    bp = ensure_blueprint(parent_cls)
    if bp is None:
        result["ok"] = False
        result["failed"].append("%s：蓝图创建/复用失败" % BP_NAME)
        return result
    if apply_defaults(bp, meshes):
        result["done"].append(BP_NAME)
    else:
        result["failed"].append(
            "%s：默认值写入不完整，见上方警告" % BP_NAME)
    compile_and_save(bp, BP_NAME)

    log("=" * 60)
    log("BP_LootDrop 生成类路径：%s/%s.%s_C（生成点 LootDropClass / "
        "DiscardLootDropClass 指向它属集成接线；不指向时基类靠 "
        "C++ 约定路径同样有分类模型）" % (BP_DIR, BP_NAME, BP_NAME))
    result["manual"].append(
        "集成接线：Config/DefaultGame.ini DirectoriesToAlwaysCook "
        "加 /Game/Loot/Blueprints（代码字符串软引用 Cooker 不自动"
        "收集）；生成点 LootDropClass/DiscardLootDropClass 是否"
        "指向 BP_LootDrop 由集成统一决定")
    result["manual"].append(
        "PIE 核对各类别掉落：材料/食物/水/医疗/工具/弹药/任务物品"
        "网格、缩放、色调、悬浮旋转是否符合预期，日志搜 "
        "[LastDawn][Loot] 无网格载入失败警告；导入材质无 Color "
        "参数时色调不生效属预期（见 Docs/LootDropBlueprints.md）")
    result["ok"] = not result["failed"]
    log("汇总：掉落物蓝图成功 %d / 失败 %d"
        % (len(result["done"]), len(result["failed"])))
    for line in result["failed"]:
        log_error("  失败 " + line)
    return result


# run_all_setup.py 以 LD_SUPPRESS_AUTORUN=True 载入后显式调 main()。
if not globals().get("LD_SUPPRESS_AUTORUN"):
    main()

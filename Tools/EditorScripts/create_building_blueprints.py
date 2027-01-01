# -*- coding: utf-8 -*-
"""
《最后曙光 LAST DAWN》UE5 安卓版 —— 建造构件正式模型蓝图装配脚本
============================================================

用途：为 ULDBuildingComponent 内置默认构件表（Source/LastDawn/
Systems/LDBuildingComponent.cpp DefaultDefs）中走约定蓝图的
6 件构件
建一个 ALDBuildPiece（Source/LastDawn/LDBuildPiece.h）蓝图子类，
指定 Kenney CC0 正式网格，替代 PieceClass 未配时的代码占位盒
（ApplyBoxPlaceholder）。占位盒只作兜底保留，不删。

构件 -> 网格映射（源文件均在 Content/_ThirdParty 下真实存在，
已逐个清点；导入后路径按 import_cc0_assets.py SOURCE_RULES 推导：
_ThirdParty/Kenney_SurvivalKit -> /Game/Environment/Imported/
Kenney_SurvivalKit，剩余段 Models/FBX format 消毒为
Models/FBX_format，文件名连字符消毒为下划线；GraveyardKit 同理）：
    Foundation 地基   structure-floor        (SurvivalKit)
    Wall       木墙   structure-metal-wall   (SurvivalKit)
    Floor      地板   floor                  (SurvivalKit)
    Roof       屋顶   structure-roof         (SurvivalKit)
    Campfire   篝火   campfire-pit           (SurvivalKit)
    Workbench  工作台 workbench              (SurvivalKit)
StorageBox 储物箱不在本表：构件表 StorageBox 行造价木板 6 +
废铁 2，PieceClass 显式指 C++ 本类 ALDStorageChest（24 格
仓储逻辑，箱体网格由本类软引用 Kenney chest 自行解析），
不再生成 BP_Build_StorageBox（那是无仓储逻辑的占位件）。
同理 RainCollector/SpikeTrap/TripwireAlarm/WaterPurifier 四行 PieceClass
指各自 C++ 本类，也不建约定蓝图。
每件另备候选链（同为真实源文件，见 PIECE_TABLE）：首选缺失时
按序试候选，实际用了哪条打进日志；全部候选缺失则预检整批中止
并列全缺失路径，不创建一半蓝图。Wall 首选是金属墙板、与显示名
「木墙」/造价 Plank 不完全对应——取同套 structure-* 模块件保证
与地基/屋顶拼缝尺度一致；介意的话改 PIECE_TABLE 把
fence-fortified（木质加固栅栏）提为首选重跑即可。
门/楼梯：DefaultDefs 没有 Door/Stairs 构件定义，本脚本不为
不存在的构件建蓝图。可用储备网格：structure-metal-doorway、
fence-doorway（SurvivalKit）、crypt-door、crypt-large-door
（GraveyardKit）；楼梯类网格在 SurvivalKit/GraveyardKit（乃至
整个 _ThirdParty）清点均无。新增门/楼梯须先在 C++ 构件表加
定义（SnapType/造价/支撑规则），再在本表加一行。

尺寸口径（与 C++ 一致：300cm 一格、PlaceholderSizeFor 占位尺寸）：
    Foundation 300x300x40 / Wall 300x30x300 / Floor 300x300x30 /
    Roof 300x300x30 / Prop 占位 120 见方。
结构件（地基/墙/地板/屋顶）按目标尺寸非等比拉伸对齐一格，
保证吸附拼缝严丝合缝；设施（篝火/工作台）等比缩放
装进目标盒，不拉变形。缩放不写死猜测值：运行时读导入网格的
实际包围盒（get_bounds/bounding_box）现算，底面贴 Actor 原点
（原点=地面落点，与建造吸附/ghost 口径一致）、水平居中；墙板
薄轴若在 X 向自动转 Yaw 90 度。包围盒读不到时缩放回退 1 并
警告，须在编辑器手动对齐——Kenney FBX 导入单位/朝向未实测。

产物：/Game/Building/Blueprints/BP_Build_<PieceId>（6 个）。
CDO 默认值同步 DefaultDefs：MaxHealth 与单资源造价
（CostResource/CostAmount，旧 TryPlace 路径用；多资源造价
如屋顶 Plank+ Fiber 以构件表 Costs 为准，蓝图单造价只填
第一项）。Mesh 组件沿用父类（Root+Mesh，碰撞/阴影默认），
脚本只写网格/缩放/位置；不设 Static mobility——ghost 预览
要移动同一类 Actor，静态组件会挡预览移动。

构件表 PieceClass 映射（已自动接线）：工程里没有构件
DataTable 资产，构件表是 C++ 代码默认表 DefaultDefs；其
PieceClass 已按约定路径软引用本脚本产物
/Game/Building/Blueprints/BP_Build_<PieceId>.BP_Build_<PieceId>_C，
ULDBuildingComponent::ResolvePieceClass 首次放置/ghost 预览时
加载并缓存，加载失败（蓝图未生成/未进包）回退 ALDBuildPiece
基类占位盒、每构件只打一次 Warning。将来若建 DataTable，
行里 PieceClass 未填/填基类同样按约定路径自动接线，显式填
别的蓝图子类则以表为准。本脚本只建蓝图、不改任何资产的
PieceClass 字段；跑完打印映射行供核对（PieceId -> 生成类
路径须与 C++ 约定路径逐字一致，改 BP_DIR/命名须同步改
LDBuildingComponent.cpp 的 LDConventionPieceClassPath）。
打包进包靠 Config/DefaultGame.ini 的 DirectoriesToAlwaysCook
含 /Game/Building/Blueprints（代码字符串软引用 Cooker 不
自动收集依赖）；删掉那行真机就只剩占位盒。

前置条件：1. C++ 已在 UE 5.5 编译（否则父类不存在，预检中止）；
2. 已跑 import_cc0_assets.py 导入 Kenney 网格；3. Python 插件。
用法（编辑器内）：
    exec(open(r"<工程路径>/Tools/EditorScripts/"
              "create_building_blueprints.py", encoding="utf-8").read())
或经 run_all_setup.py 第 8 步自动跑（导入->...->建造蓝图->
关卡->校验）。

幂等：蓝图已存在则复用并把默认值（网格/缩放/位置/造价/血量）
重置为本表后重新编译保存，事件图手改不动；已有资产父类不是
ALDBuildPiece 则警告跳过该件，不覆盖。

如实标注：本脚本在本机（无 UE、无显卡）编写，只过 py_compile
与无 unreal 干跑，**未在 UE 编辑器实跑**，不宣称已生成蓝图/
已打包 APK。手机架构口径不变（Mobile Forward + Vulkan、默认
均衡档 1920x864~2218x1024 动态/近景 2K/阴影 2048/60 帧不烫，
极致档手动 2772x1280）；构件网格为低模 CC0，默认档开销以
真机实测为准。
"""

import math

try:
    import unreal
except ImportError:  # 本机无 UE 时允许干跑打印计划（见 main）
    unreal = None

# ============================================================================
# 配置表（改映射/尺寸改这里，重跑脚本即生效）
# ============================================================================
BP_DIR = "/Game/Building/Blueprints"
PARENT_CLASS_PATH = "/Script/LastDawn.LDBuildPiece"
# 构件 DataTable 若将来建在此路径，脚本只探存在并提醒核对，
# 不自动改其行（行结构填充无可靠 Python 接口，不编造）。
PIECE_TABLE_PATH = "/Game/Building/DT_BuildPieces"

_SURVIVAL = ("/Game/Environment/Imported/Kenney_SurvivalKit"
             "/Models/FBX_format/")
_GRAVEYARD = ("/Game/Environment/Imported/Kenney_GraveyardKit"
              "/Models/FBX_format/")

# 每行：piece_id/display_name/snap_type 与 DefaultDefs 逐字一致；
# candidates 为导入后网格候选链（首选在前，源文件见文件头）；
# target_cm 为对齐目标尺寸（结构件=占位盒尺寸，设施=装入盒）；
# fit="stretch" 非等比拉满 / "fit" 等比装入；
# cost=(资源, 数量) 单资源造价（多资源只填第一项，见文件头）。
PIECE_TABLE = [
    {"piece_id": "Foundation", "display_name": "地基",
     "snap_type": "Foundation", "bp": "BP_Build_Foundation",
     "candidates": [_SURVIVAL + "structure_floor",
                    _SURVIVAL + "structure_metal_floor",
                    _SURVIVAL + "floor_old"],
     "target_cm": (300.0, 300.0, 40.0), "fit": "stretch",
     "cost": ("Wood", 10), "max_health": 500.0},
    {"piece_id": "Wall", "display_name": "木墙",
     "snap_type": "Wall", "bp": "BP_Build_Wall",
     "candidates": [_SURVIVAL + "structure_metal_wall",
                    _SURVIVAL + "fence_fortified",
                    _GRAVEYARD + "brick_wall",
                    _GRAVEYARD + "stone_wall"],
     "target_cm": (300.0, 30.0, 300.0), "fit": "stretch",
     "cost": ("Plank", 4), "max_health": 300.0},
    {"piece_id": "Floor", "display_name": "地板",
     "snap_type": "Floor", "bp": "BP_Build_Floor",
     "candidates": [_SURVIVAL + "floor",
                    _SURVIVAL + "structure_metal_floor",
                    _SURVIVAL + "floor_hole"],
     "target_cm": (300.0, 300.0, 30.0), "fit": "stretch",
     "cost": ("Plank", 6), "max_health": 350.0},
    {"piece_id": "Roof", "display_name": "屋顶",
     "snap_type": "Roof", "bp": "BP_Build_Roof",
     "candidates": [_SURVIVAL + "structure_roof",
                    _SURVIVAL + "structure_metal_roof",
                    _GRAVEYARD + "crypt_small_roof"],
     "target_cm": (300.0, 300.0, 30.0), "fit": "stretch",
     "cost": ("Plank", 4), "max_health": 250.0},
    {"piece_id": "Campfire", "display_name": "篝火",
     "snap_type": "Prop", "bp": "BP_Build_Campfire",
     "candidates": [_SURVIVAL + "campfire_pit",
                    _SURVIVAL + "campfire_stand"],
     "target_cm": (160.0, 160.0, 120.0), "fit": "fit",
     "cost": ("Stone", 5), "max_health": 100.0},
    {"piece_id": "Workbench", "display_name": "工作台",
     "snap_type": "Prop", "bp": "BP_Build_Workbench",
     "candidates": [_SURVIVAL + "workbench",
                    _SURVIVAL + "workbench_grind",
                    _SURVIVAL + "workbench_anvil"],
     "target_cm": (200.0, 120.0, 140.0), "fit": "fit",
     "cost": ("Plank", 6), "max_health": 200.0},
    # StorageBox 不在此表：PieceClass 指 ALDStorageChest 本类
    # （造价木板 6 + 废铁 2），不再生成 BP_Build_StorageBox，
    # 口径见文件头。
]

LOG_PREFIX = "[LD-Build-BP] "


# ============================================================================
# 日志与属性小工具（与 create_npc_blueprints.py 同口径）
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
# 网格查找与尺寸对齐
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
                        log_warn("构件 %s 首选网格缺失，改用候选 %s"
                                 % (row["piece_id"], path))
                    return asset, path
                log_warn("资产存在但加载失败：%s" % path)
        except Exception as exc:
            log_warn("查资产失败 %s：%s" % (path, exc))
    return None, None


def mesh_bounds(mesh):
    """读网格包围盒，返回 (min_xyz, max_xyz) 三元组或 None。

    依次试 get_bounds()（BoxSphereBounds: origin/box_extent）、
    bounding_box / extended_bounds 属性（Box: min/max）。"""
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


def compute_alignment(row, mesh):
    """算 Mesh 组件的 (scale, location, yaw_deg) 对齐目标尺寸。

    底面贴原点、水平居中。墙板薄轴在 X 向时转 Yaw 90 度，
    使薄向对齐世界 Y（占位盒口径 300x30x300，朝向量化 90 度
    由建造组件负责）。包围盒不可用/退化时回退 (1, 原点, 0)
    并警告手动对齐。"""
    bounds = mesh_bounds(mesh)
    if bounds is None:
        log_warn("构件 %s 读不到网格包围盒，缩放回退 1；"
                 "请在蓝图里手动对齐到 %s cm"
                 % (row["piece_id"], row["target_cm"]))
        return (1.0, 1.0, 1.0), (0.0, 0.0, 0.0), 0.0
    lo, hi = bounds
    size = tuple(max(hi[i] - lo[i], 0.001) for i in range(3))
    center = tuple((hi[i] + lo[i]) * 0.5 for i in range(3))
    target = row["target_cm"]
    yaw = 0.0
    if row["fit"] == "fit":
        s = min(target[i] / size[i] for i in range(3))
        scale = (s, s, s)
    elif row["snap_type"] == "Wall" and size[0] < size[1]:
        # 薄轴在 X：转 90 度后本地 X->世界 Y（厚 30）、
        # 本地 Y->世界 X（宽 300）。
        yaw = 90.0
        scale = (target[1] / size[0], target[0] / size[1],
                 target[2] / size[2])
    else:
        scale = tuple(target[i] / size[i] for i in range(3))
    # 本地偏移：水平居中、底面贴地；再按 yaw 旋到世界向。
    offset = (-center[0] * scale[0], -center[1] * scale[1],
              -lo[2] * scale[2])
    rad = math.radians(yaw)
    loc = (offset[0] * math.cos(rad) - offset[1] * math.sin(rad),
           offset[0] * math.sin(rad) + offset[1] * math.cos(rad),
           offset[2])
    log("构件 %s 网格尺寸 %.0fx%.0fx%.0fcm -> 缩放 "
        "(%.3f, %.3f, %.3f) 位置 (%.1f, %.1f, %.1f) Yaw %.0f"
        % (row["piece_id"], size[0], size[1], size[2],
           scale[0], scale[1], scale[2], loc[0], loc[1], loc[2], yaw))
    return scale, loc, yaw


# ============================================================================
# 蓝图创建与 CDO 写入（模板同 create_npc_blueprints.py）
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


def ensure_blueprint(row, parent_cls):
    """建/取构件蓝图；已有但父类不对则返回 None 不覆盖。"""
    path = BP_DIR + "/" + row["bp"]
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
    bp = tools.create_asset(row["bp"], BP_DIR, unreal.Blueprint, factory)
    if bp is None:
        log_error("创建蓝图失败：%s（父类 %s）" % (path, PARENT_CLASS_PATH))
        return None
    log("已创建蓝图：%s" % path)
    return bp


def get_mesh_component(cdo, label):
    comp = get_prop(cdo, "mesh")  # ALDBuildPiece::Mesh 的 python 名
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


def apply_defaults(bp, row, mesh):
    """把网格/对齐/造价/血量写进蓝图 CDO。返回关键项是否写上。"""
    label = asset_path_of(bp)
    cdo = get_cdo(bp)
    if cdo is None:
        log_error("%s 取不到 CDO，默认值未写入" % label)
        return False
    set_prop(cdo, "cost_resource", row["cost"][0], label)
    set_prop(cdo, "cost_amount", row["cost"][1], label)
    set_prop(cdo, "max_health", row["max_health"], label)
    set_prop(cdo, "health", row["max_health"], label)
    comp = get_mesh_component(cdo, label)
    if comp is None:
        return False
    # set_static_mesh 为组件方法（create_main_level.py 同用法），
    # 失败回退 static_mesh 属性。
    mesh_ok = False
    try:
        comp.set_static_mesh(mesh)
        mesh_ok = True
    except Exception as exc:
        log_warn("%s set_static_mesh 失败：%s" % (label, exc))
        mesh_ok = set_prop(comp, "static_mesh", mesh, label)
    if not mesh_ok:
        log_error("%s 网格指定失败，请在蓝图 Mesh 组件手动选 %s"
                  % (label, asset_path_of(mesh)))
        return False
    scale, loc, yaw = compute_alignment(row, mesh)
    set_prop(comp, "relative_scale3d",
             unreal.Vector(scale[0], scale[1], scale[2]), label)
    set_prop(comp, "relative_location",
             unreal.Vector(loc[0], loc[1], loc[2]), label)
    set_prop(comp, "relative_rotation",
             unreal.Rotator(0.0, yaw, 0.0), label)
    # 碰撞/阴影沿用父类默认（ghost 预览时 C++ 自行关闭）；
    # 不设 Static mobility，理由见文件头。
    return True


def piece_class_rows():
    """构件表 PieceClass 约定映射行（C++ 已自动接线，供核对）。"""
    return ["%s (%s/%s) PieceClass = %s/%s.%s_C"
            % (row["piece_id"], row["display_name"], row["snap_type"],
               BP_DIR, row["bp"], row["bp"]) for row in PIECE_TABLE]


def print_plan():
    log("计划（干跑）：父类 %s -> %s" % (PARENT_CLASS_PATH, BP_DIR))
    for row in PIECE_TABLE:
        log("计划 %s %s [%s] %s 目标 %scm %s 造价 %s 血量 %.0f "
            "候选网格 %s"
            % (row["piece_id"], row["display_name"], row["snap_type"],
               row["bp"], row["target_cm"], row["fit"], row["cost"],
               row["max_health"], " | ".join(row["candidates"])))
    log("构件表 PieceClass 约定映射行（C++ DefaultDefs/ResolvePieceClass "
        "已按此路径自动接线，脚本不改资产字段）：")
    for line in piece_class_rows():
        log("  " + line)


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
        result["failed"].append("无 UE 环境，未创建建造蓝图（干跑）")
        return result

    # --- 预检：父类 + 全部构件网格，缺任一整批中止并列全缺失 ---
    parent_cls = load_parent_class()
    meshes = {}
    missing = []
    if parent_cls is None:
        missing.append("父类 %s（C++ 未编译？先在 UE 里编译工程）"
                       % PARENT_CLASS_PATH)
    for row in PIECE_TABLE:
        mesh, path = find_mesh(row)
        if mesh is None:
            missing.append("构件 %s 网格，候选路径 %s（先跑 "
                           "import_cc0_assets.py 导入）"
                           % (row["piece_id"],
                              " | ".join(row["candidates"])))
        else:
            meshes[row["piece_id"]] = (mesh, path)
            log("构件 %s -> %s" % (row["piece_id"], path))
    if missing:
        result["ok"] = False
        result["failed"].extend(missing)
        log_error("预检失败，缺失 %d 项，整批中止（未创建任何蓝图）："
                  % len(missing))
        for line in missing:
            log_error("  缺失 " + line)
        return result

    ensure_directory(BP_DIR)
    for row in PIECE_TABLE:
        mesh, _path = meshes[row["piece_id"]]
        bp = ensure_blueprint(row, parent_cls)
        if bp is None:
            result["failed"].append("%s %s：蓝图创建/复用失败"
                                    % (row["piece_id"], row["bp"]))
            continue
        if apply_defaults(bp, row, mesh):
            result["done"].append(row["bp"])
        else:
            result["failed"].append(
                "%s %s：默认值写入不完整，见上方警告"
                % (row["piece_id"], row["bp"]))
        compile_and_save(bp, row["bp"])

    # --- 构件表映射：C++ 已按约定路径自动接线，打印供核对 ---
    log("=" * 60)
    log("构件表 PieceClass 约定映射行（C++ 已自动接线，无须手动填；"
        "蓝图生成后 PIE 放置应见正式模型，日志搜 [LastDawn][Build] "
        "正式模型类已接线）：")
    for line in piece_class_rows():
        log("  " + line)
    try:
        if unreal.EditorAssetLibrary.does_asset_exist(PIECE_TABLE_PATH):
            log_warn("检测到 %s 已存在：脚本未改其行。行内 PieceClass "
                     "未填/填基类会按约定路径自动接线，显式填别的类"
                     "以表为准；请核对各行无指错的类（StorageBox/"
                     "RainCollector/SpikeTrap/TripwireAlarm/WaterPurifier 应指"
                     "各自 C++ 本类）" % PIECE_TABLE_PATH)
    except Exception as exc:
        log_warn("查构件表资产失败 %s：%s" % (PIECE_TABLE_PATH, exc))
    result["manual"].append(
        "PIE 核对 PieceClass 自动接线：放置/ghost 预览 6 件应见正式"
        "模型，日志 [LastDawn][Build] 每件一条正式模型类已接线；"
        "若见占位盒+载入失败 Warning，查蓝图是否生成、"
        "DefaultGame.ini DirectoriesToAlwaysCook 是否含 "
        "/Game/Building/Blueprints")
    result["manual"].append(
        "逐个打开 BP_Build_* 核对网格朝向/底面贴地/拼缝（300cm "
        "一格），PIE 实测放置/ghost 预览/拆除后再打包")

    result["ok"] = not result["failed"]
    log("汇总：建造蓝图成功 %d / 失败 %d（共 %d）"
        % (len(result["done"]), len(result["failed"]), len(PIECE_TABLE)))
    for line in result["failed"]:
        log_error("  失败 " + line)
    return result


# run_all_setup.py 以 LD_SUPPRESS_AUTORUN=True 载入后显式调 main()。
if not globals().get("LD_SUPPRESS_AUTORUN"):
    main()

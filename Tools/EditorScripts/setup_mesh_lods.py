# -*- coding: utf-8 -*-
"""
《最后曙光 LAST DAWN》UE5 安卓版 —— CC0 导入网格移动端 LOD/HLOD/碰撞装配
========================================================================

用途：import_cc0_assets.py 导入后（run_all_setup.py 第 4 步，蓝图/关卡
之前），遍历导入根目录下的 StaticMesh，按尺寸/面数/类别分档系统化
移动端设置，替代导入脚本只设 LodGroup 的粗放后处理：
  /Game/Characters/Imported、/Game/Infected/Imported、
  /Game/Weapons/Imported、/Game/Environment/Imported
（路径约定见 import_cc0_assets.py SOURCE_RULES 与 Docs/AssetManifest.md
第 8 节；骨骼网格不在本脚本范围，角色/感染者动画 LOD 另行处理。）

分档（资产 LOD 链按默认均衡档设计：动态 1920x864~2218x1024、近景
2K、阴影 2048、目标 60 帧不烫；ScreenSize 为占屏高比例，均衡档
864 像素高时 0.12 约 104px、0.35 约 302px、0.45 约 389px）：
  small    小件/武器/配件：2 级，减面 100%/45%，ScreenSize 1.0/0.12，
           建议裁剪 35m，光照贴图 64，盒体简单碰撞
  medium   道具/家具/枯树：3 级，100%/55%/28%，1.0/0.35/0.12，
           建议裁剪 70m，光照贴图 128，凸包碰撞（2 hull/24 顶点）
  large    载具/集装箱/水塔：3 级，100%/50%/22%，1.0/0.30/0.10，
           建议裁剪 120m，光照贴图 256，凸包碰撞（4 hull/32 顶点），
           HLOD 候选
  building 建筑/街道/地标：4 级，100%/60%/35%/18%，
           1.0/0.45/0.22/0.08，建议裁剪 180m（地面/街道不裁剪、
           地标 250m），光照贴图 256，盒体碰撞，HLOD 候选
极致档（手动，原生 2772x1280、主角/武器 4K、阴影 4096、Lumen
实验）与均衡档共用同一条资产 LOD 链：同一 ScreenSize 比例在
1280 像素高下对应更大像素尺寸，近景保真自然更高；极致档不另建
资产变体，掉帧发烫可接受。流畅档靠运行时视距/LOD 偏置更激进，
同样不改资产链。汇报规格时分清默认均衡档与极致档实际数值。

每件网格还做：
  - Nanite 关（全档默认关口径：DefaultEngine.ini 已设
    r.Nanite.ProjectEnabled=False + r.Nanite=0，本脚本再把资产侧
    NaniteSettings.enabled 明确关掉并读回核对；极致档也不靠
    Nanite，英雄资产实验须先改 ini 并重新 Cook，见
    Docs/MobileArchitecture.md 第 1 节）。
  - 简单碰撞：已有简单碰撞形状保留不动（不重复加、不覆盖手调
    碰撞）；没有才按档自动加盒体/凸包分解；CollisionTraceFlag
    设 CTF_USE_SIMPLE_AS_COMPLEX，复杂网格碰撞不参与。
  - lod_group 设 None + auto_compute_lod_distances 关（能读到该
    属性才设），避免 LodGroup 自动生成覆盖本脚本显式 LOD 链；
    显式 LOD 写完读回 LOD 数/ScreenSize/减面比例核对，核对不过
    记失败、不假成功。
  - 光照贴图分辨率按档设；小件/中件关网格距离场生成（默认档
    烘焙光照不用，省 Cook/内存），大件/建筑保留给极致档 Lumen
    实验。属性读不到只警告跳过并标注待首次运行核对。
  - 距离裁剪/阴影/HLOD 建议值写资产 metadata（LD_CullDistanceCm、
    LD_ShadowCastRecommend、LD_HLODCandidate、LD_MeshLODTier）并
    在汇总打印：裁剪距离与 CastShadow 是组件级属性、HLOD 要在
    关卡里建 HLOD Layer，本脚本不冒充已在关卡生效，手动项列明
    怎么落（Instanced 组件 instance_end_cull_distance 等）。
  - 同根目录 Texture2D 顺带系统化：纹理组按根目录
    （Character/Weapon/World）、压缩 TC_DEFAULT（Normal->
    TC_NORMALMAP、Roughness/AO/ORM/Mask->TC_MASKS 且关 sRGB）、
    max_texture_size 默认 2048（已有 >2048 的保留不钳制并列
    清单，极致档 4K 只在 ALLOW_4K_EXTREME 开时给主角/武器类）、
    never_stream 关。ASTC 本身资产侧无枚举、靠打包
    -cookflavor=ASTC（Docs/Packaging.md），脚本只打印核对清单。

幂等与手调保护（沿工程 managed 模式，资产侧用 metadata tag）：
  - 处理过的网格打 LD_MeshLOD_Managed=v1|<档>|<规格哈希>|...；
    重跑规格未变且读回与规格一致 -> 跳过不重生成；规格哈希变了
    （脚本分档数值更新）-> 只重刷 managed 资产。
  - managed 资产读回与规格不一致（疑似手调过）-> 跳过不覆盖，
    列手动清单；确要强制重刷改 FORCE_REAPPLY=True。
  - 无 managed 标记但已有显式 LOD（lod_group 为 None 且 LOD>1
    且与规格不一致）、Nanite 已开、碰撞走复杂网格、lod_group
    为非导入默认的自定义值 -> 视为疑似手调，跳过并列清单。
    想明确保护某件：给资产加 metadata LD_MeshLOD_HandTuned=1，
    或把路径子串加进 HAND_TUNED_PATHS。
  - 已有简单碰撞形状一律保留；贴图已有 >2K 上限一律保留。
  - 缺失/空目录：任一导入根目录不存在、或全批扫不到 StaticMesh
    -> 整批 ok=False 明确报错（多半是第 1 步导入没跑/没成功），
    不假成功。核心 LOD API（减面/ScreenSize 写入或 LOD 数读回）
    在编辑器里找不到 -> 改动任何资产前整批中止。

用法（编辑器内）：
    exec(open(r"<工程路径>/Tools/EditorScripts/setup_mesh_lods.py",
              encoding="utf-8").read())
或命令行：
    UnrealEditor-Cmd.exe LastDawn.uproject -run=pythonscript ^
        -script="Tools/EditorScripts/setup_mesh_lods.py"
首次建议 LIMIT=10 小批试跑 + 抽查一栋建筑/一辆车/一把武器的
LOD 预览与简单碰撞，确认无误再全量（452 件静态网格重建 LOD
在编辑器里可能要跑一阵，属正常）。

如实标注：本机无 UE、无显卡，本脚本只过 py_compile 与无 unreal
干跑（干跑只打印分档计划），**未在编辑器实跑、未编译、无 APK**。
UE5.5 Python API 名按 EditorStaticMeshLibrary /
StaticMeshEditorSubsystem 两路候选写，逐项 try/except + 读回
核对；拿不准的（metadata tag、距离场、BuildSettings 属性名等）
失败只警告并标注待首次运行核对，不编造成功。
"""

import hashlib

try:
    import unreal
except ImportError:  # 本机无 UE 时允许干跑打印分档计划
    unreal = None

# ============================================================================
# 开关
# ============================================================================
DRY_RUN = False               # True=只扫描分类打印计划，不改资产
LIMIT = 0                     # 0=不限；>0 只处理前 N 件网格（首次建议 10）
ONLY_TIERS = []               # 空=全部；如 ["building", "large"]
ONLY_ROOTS = []               # 空=全部导入根；如 ["/Game/Environment/Imported"]
EXCLUDE_SUBSTRINGS = []       # 资产路径含任一子串则跳过
HAND_TUNED_PATHS = []         # 手调保护名单（路径子串），永不覆盖
FORCE_REAPPLY = False         # True=连 managed 漂移/疑似手调也强制重刷
                              # （手调内容会丢，慎用；HandTuned 名单仍保护）
APPLY_TEXTURE_SETTINGS = True  # 顺带系统化同根目录 Texture2D
ALLOW_4K_EXTREME = False      # 与 import_cc0_assets.py 同口径：开后仅
                              # 主角/武器类贴图上限放宽 4096（极致档）
SAVE_AFTER_CHANGE = True

LOG_PREFIX = "[LD-MeshLOD] "

# 导入根 -> 类别（与 import_cc0_assets.py SOURCE_RULES 目标根一致）
IMPORT_ROOTS = [
    ("/Game/Characters/Imported", "Characters"),
    ("/Game/Infected/Imported", "Infected"),
    ("/Game/Weapons/Imported", "Weapons"),
    ("/Game/Environment/Imported", "Environment"),
]

# 分档规格（数值口径见脚本头；改数值会改变规格哈希，managed 资产
# 下次重跑自动按新规格重刷，手调漂移资产仍受保护）
TIERS = {
    "small": {
        "label": "小件",
        "percents": (1.0, 0.45),
        "screen_sizes": (1.0, 0.12),
        "cull_cm": 3500,
        "lightmap": 64,
        "collision": "box",
        "hull_count": 1,
        "hull_verts": 16,
        "shadow": "off_if_tiny",
        "hlod": False,
        "distance_field": False,
    },
    "medium": {
        "label": "中件",
        "percents": (1.0, 0.55, 0.28),
        "screen_sizes": (1.0, 0.35, 0.12),
        "cull_cm": 7000,
        "lightmap": 128,
        "collision": "convex",
        "hull_count": 2,
        "hull_verts": 24,
        "shadow": "on",
        "hlod": False,
        "distance_field": False,
    },
    "large": {
        "label": "大件",
        "percents": (1.0, 0.50, 0.22),
        "screen_sizes": (1.0, 0.30, 0.10),
        "cull_cm": 12000,
        "lightmap": 256,
        "collision": "convex",
        "hull_count": 4,
        "hull_verts": 32,
        "shadow": "on",
        "hlod": True,
        "distance_field": True,
    },
    "building": {
        "label": "建筑",
        "percents": (1.0, 0.60, 0.35, 0.18),
        "screen_sizes": (1.0, 0.45, 0.22, 0.08),
        "cull_cm": 18000,
        "lightmap": 256,
        "collision": "box",
        "hull_count": 4,
        "hull_verts": 32,
        "shadow": "on",
        "hlod": True,
        "distance_field": True,
    },
}

BUILDING_HINTS = ("building", "house", "factory", "warehouse", "shop",
                  "store", "commercial", "industrial", "apartment",
                  "wall", "roof", "foundation", "bridge", "tower",
                  "street", "road", "sidewalk", "graveyard_gate")
VEHICLE_HINTS = ("vehicle", "car_", "_car", "truck", "pickup", "van_",
                 "bus_", "ambulance", "police", "firetruck", "tractor",
                 "sports", "armored", "suv", "sedan", "taxi")
GROUND_HINTS = ("ground", "street", "road", "floor", "terrain",
                "sidewalk", "pavement", "asphalt")
LANDMARK_HINTS = ("tower", "sign", "billboard", "watertower",
                  "water_tower", "antenna", "crane")
BOX_COLLISION_HINTS = BUILDING_HINTS + GROUND_HINTS + (
    "container", "crate", "box_", "_box", "barrier", "fence", "wall")
HERO_NAME_HINTS = ("shaun", "lis", "matt", "sam")  # 与导入脚本一致

MANAGED_KEY = "LD_MeshLOD_Managed"
HAND_TUNED_KEYS = ("LD_MeshLOD_HandTuned", "LD_HandTuned")
SPEC_VERSION = "v1"
# 导入脚本设过的 lod_group 默认值（其余非空值视为自定义/手调）
IMPORT_LOD_GROUPS = ("", "none", "smallprop", "largeprop", "character",
                     "decal", "foliage")

MANUAL_ITEMS = [
    "抽查一栋建筑/一辆废车/一把武器：StaticMesh 编辑器 LOD 预览"
    "逐级切换无破面、简单碰撞盒/凸包贴合（建筑门口/车轮处尤其），"
    "ScreenSize 阈值在均衡档（1920x864~2218x1024）下切换距离可接受",
    "距离裁剪落关卡：metadata LD_CullDistanceCm 只是建议值，摆件时"
    "写到组件（普通组件走 LD 的距离裁剪口径，Instanced/Foliage 写"
    "instance_end_cull_distance：小件 3500/中件 7000/大件 12000/"
    "建筑 18000cm，地面街道不裁剪）；小件 CastShadow 建议关、"
    "中件以上开，动态阴影距离守营地太阳 90m 口径",
    "HLOD 落关卡：large/building 已标 LD_HLODCandidate，须在正式"
    "关卡建 HLOD Layer（或 World Partition HLOD）把远景街区/建筑群"
    "合并，脚本不建关卡 HLOD；建完 PIE 看远景切换无闪烁",
    "贴图 ASTC 核对：资产侧已设纹理组/压缩/2K 上限，ASTC 靠打包 "
    "-cookflavor=ASTC（Docs/Packaging.md）；已有 >2K 贴图清单逐件"
    "确认是极致档主角/武器 4K 还是误设，默认均衡档不该有 4K",
    "Kenney 网格比例抽查：尺寸明显偏小（日志 scale_suspect 计数）"
    "的件先在关卡里对主角 180cm 核对缩放，缩放改了分档可能要重跑",
    "PIE + REDMI 真机验帧率/发烫：默认均衡档 60 帧不烫为准，还烫"
    "先收紧 ScreenSize/裁剪距离再堆细节；极致档原生分辨率下同一"
    "LOD 链保真更高属预期，接受掉帧发烫",
]

# ============================================================================
# 日志与属性小工具（同 import_cc0_assets.py 模式）
# ============================================================================
_WARNED = set()
_warnings = []


def log(msg):
    if unreal is not None:
        unreal.log(LOG_PREFIX + msg)
    else:
        print(LOG_PREFIX + msg)


def log_warn(msg):
    _warnings.append(msg)
    if unreal is not None:
        unreal.log_warning(LOG_PREFIX + "[WARN] " + msg)
    else:
        print(LOG_PREFIX + "[WARN] " + msg)


def log_error(msg):
    if unreal is not None:
        unreal.log_error(LOG_PREFIX + "[ERROR] " + msg)
    else:
        print(LOG_PREFIX + "[ERROR] " + msg)


def warn_once(key, msg):
    if key not in _WARNED:
        _WARNED.add(key)
        log_warn(msg + "（同类警告后续不再重复）")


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
        warn_once("set:" + name,
                  "设置属性失败 %s.%s=%r: %s（待首次运行核对属性名）"
                  % (ctx, name, value, exc))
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


# ============================================================================
# 资产 metadata（managed 标记；API 名拿不准，多路候选 + 失败降级）
# ============================================================================
def metadata_get(asset, key):
    lib = unreal.EditorAssetLibrary
    for owner, fn_name in ((lib, "get_metadata_tag"),
                           (asset, "get_metadata_tag")):
        fn = getattr(owner, fn_name, None)
        if fn is None:
            continue
        try:
            value = fn(asset, key) if owner is lib else fn(key)
            return str(value) if value else None
        except Exception as exc:
            warn_once("meta_get", "metadata 读取 API %s 失败: %s"
                      "（待首次运行核对，managed 标记降级为读回比对）"
                      % (fn_name, exc))
            return None
    warn_once("meta_get_missing",
              "找不到 metadata 读取 API（EditorAssetLibrary."
              "get_metadata_tag 等），managed 标记不可用，"
              "幂等降级为 LOD 读回比对（待首次运行核对）")
    return None


def metadata_set(asset, key, value):
    lib = unreal.EditorAssetLibrary
    for owner, fn_name in ((lib, "set_metadata_tag"),
                           (asset, "set_metadata_tag")):
        fn = getattr(owner, fn_name, None)
        if fn is None:
            continue
        try:
            if owner is lib:
                fn(asset, key, value)
            else:
                fn(key, value)
            return True
        except Exception as exc:
            warn_once("meta_set", "metadata 写入 API %s 失败: %s"
                      "（待首次运行核对）" % (fn_name, exc))
            return False
    warn_once("meta_set_missing",
              "找不到 metadata 写入 API，managed/裁剪建议标记未写入"
              "（待首次运行核对）")
    return False


def is_hand_tuned(asset, pkg_path):
    if any(s in pkg_path for s in HAND_TUNED_PATHS):
        return True
    for key in HAND_TUNED_KEYS:
        value = metadata_get(asset, key)
        if value and value.strip().lower() not in ("0", "false", "no"):
            return True
    return False


# ============================================================================
# UE API 候选层：EditorStaticMeshLibrary / StaticMeshEditorSubsystem / 网格方法
# ============================================================================
class MeshApi(object):
    """发现可用的 StaticMesh 编辑 API；核心写入/读回缺失整批中止。"""

    def __init__(self):
        self.libs = []
        lib = getattr(unreal, "EditorStaticMeshLibrary", None)
        if lib is not None:
            self.libs.append(("EditorStaticMeshLibrary", lib))
        subsystem_cls = getattr(unreal, "StaticMeshEditorSubsystem", None)
        if subsystem_cls is not None:
            try:
                subsystem = unreal.get_editor_subsystem(subsystem_cls)
            except Exception as exc:
                subsystem = None
                warn_once("subsystem",
                          "get_editor_subsystem(StaticMeshEditorSubsystem)"
                          " 失败: %s" % exc)
            if subsystem is not None:
                self.libs.append(("StaticMeshEditorSubsystem", subsystem))
        self.available = {}
        for name in ("set_lod_count", "set_num_lods",
                     "set_lod_reduction_settings", "set_lod_screen_size",
                     "get_lod_count", "get_num_lods",
                     "get_lod_screen_size", "get_lod_reduction_settings",
                     "get_number_triangles", "get_num_triangles",
                     "add_simple_collisions",
                     "set_convex_decomposition_collisions",
                     "get_simple_collision_count",
                     "get_nanite_settings", "set_nanite_settings",
                     "get_lod_build_settings", "set_lod_build_settings",
                     "set_lods"):
            for owner_name, owner in self.libs:
                if hasattr(owner, name):
                    self.available[name] = owner_name
                    break

    def call(self, names, mesh, *args):
        """依次试候选方法名（库层优先、网格方法兜底），返回 (ok, 结果)。"""
        if isinstance(names, str):
            names = (names,)
        last_exc = None
        for name in names:
            for _owner_name, owner in self.libs:
                fn = getattr(owner, name, None)
                if fn is None:
                    continue
                try:
                    return True, fn(mesh, *args)
                except Exception as exc:
                    last_exc = exc
            fn = getattr(mesh, name, None)
            if fn is not None:
                try:
                    return True, fn(*args)
                except Exception as exc:
                    last_exc = exc
        if last_exc is not None:
            warn_once("api:" + names[0],
                      "API %s 调用失败: %s（待首次运行核对签名）"
                      % ("/".join(names), last_exc))
        return False, None

    def core_missing(self):
        """核心能力检查：减面写入、ScreenSize 写入、LOD 数读回。"""
        missing = []
        if "set_lod_reduction_settings" not in self.available \
                and "set_lods" not in self.available:
            missing.append("set_lod_reduction_settings/set_lods")
        if "set_lod_screen_size" not in self.available \
                and "set_lods" not in self.available:
            missing.append("set_lod_screen_size/set_lods")
        if "get_lod_count" not in self.available \
                and "get_num_lods" not in self.available:
            missing.append("get_lod_count/get_num_lods")
        return missing


def lod_count(api, mesh):
    ok, value = api.call(("get_lod_count", "get_num_lods"), mesh)
    if ok and value is not None:
        try:
            return int(value)
        except Exception:
            pass
    source_models = get_prop(mesh, "source_models")
    if source_models is not None:
        try:
            return len(source_models)
        except Exception:
            pass
    return None


def triangle_count(api, mesh):
    ok, value = api.call(("get_number_triangles", "get_num_triangles"),
                         mesh, 0)
    if ok and value is not None:
        try:
            return int(value)
        except Exception:
            pass
    # 部分版本签名无 LOD 参数
    ok, value = api.call(("get_number_triangles", "get_num_triangles"),
                         mesh)
    if ok and value is not None:
        try:
            return int(value)
        except Exception:
            pass
    warn_once("triangles",
              "读不到网格面数（get_number_triangles 等不可用），"
              "分档降级为尺寸/类别/名称判断（待首次运行核对）")
    return None


def mesh_size_cm(mesh):
    """包围盒尺寸 (x,y,z) cm 或 None（同 create_building_blueprints）。"""
    try:
        bounds = mesh.get_bounds()
        extent = bounds.box_extent
        return (abs(extent.x) * 2.0, abs(extent.y) * 2.0,
                abs(extent.z) * 2.0)
    except Exception:
        pass
    for prop in ("bounding_box", "extended_bounds"):
        box = get_prop(mesh, prop)
        if box is None:
            continue
        try:
            lo, hi = box.min, box.max
            return (abs(hi.x - lo.x), abs(hi.y - lo.y), abs(hi.z - lo.z))
        except Exception:
            continue
    warn_once("bounds", "读不到网格包围盒，分档降级为面数/类别/名称判断")
    return None


# ============================================================================
# 分档
# ============================================================================
def classify(category, pkg_path, size_cm, tris):
    """返回 (tier_name, spec_overrides, scale_suspect)。"""
    name_low = pkg_path.rsplit("/", 1)[-1].lower()
    max_dim = max(size_cm) if size_cm else None
    flat = bool(size_cm and max_dim >= 300
                and size_cm[2] < 0.15 * max(size_cm[0], size_cm[1]))
    overrides = {}
    if any(h in name_low for h in GROUND_HINTS) or flat:
        overrides["collision"] = "box"
        overrides["cull_cm"] = 0  # 地面/街道不裁剪，裁了露空洞
    if any(h in name_low for h in LANDMARK_HINTS):
        overrides["cull_cm"] = 25000
    if any(h in name_low for h in BOX_COLLISION_HINTS):
        overrides.setdefault("collision", "box")

    if category in ("Weapons", "Characters", "Infected"):
        tier = "small"
        if (tris is not None and tris >= 15000) or \
                (max_dim is not None and max_dim >= 250):
            tier = "medium"
    elif any(h in name_low for h in BUILDING_HINTS) or flat and \
            max_dim is not None and max_dim >= 800 or \
            (max_dim is not None and max_dim >= 1200) or \
            (tris is not None and tris >= 25000):
        tier = "building"
    elif any(h in name_low for h in VEHICLE_HINTS) or \
            (max_dim is not None and max_dim >= 500) or \
            (tris is not None and tris >= 10000):
        tier = "large"
    elif (max_dim is not None and max_dim >= 150) or \
            (tris is not None and tris >= 2500):
        tier = "medium"
    elif max_dim is None and tris is None:
        tier = "medium"  # 无尺寸无面数：环境件保守中件，不假装小件
    else:
        tier = "small"

    # Kenney 等低模包单位偏小：靠名称判到中/大/建筑但实际尺寸
    # 极小，多半导入比例未对齐，标记提醒抽查（分档不因此降级，
    # 关卡里放大后仍需对应 LOD 链）。
    scale_suspect = bool(max_dim is not None and max_dim < 30
                         and tier in ("medium", "large", "building"))
    return tier, overrides, scale_suspect


def spec_for(tier, overrides):
    spec = dict(TIERS[tier])
    spec.update(overrides or {})
    return spec


def spec_hash(tier, spec):
    raw = "%s|%s|%s|%s|cull=%s|lm=%s|col=%s|hull=%sx%s" % (
        SPEC_VERSION, tier, spec["percents"], spec["screen_sizes"],
        spec["cull_cm"], spec["lightmap"], spec["collision"],
        spec["hull_count"], spec["hull_verts"])
    return hashlib.sha1(raw.encode("utf-8")).hexdigest()[:10]


def managed_value(tier, spec):
    return "%s|%s|%s|cull_cm=%s|hlod=%d" % (
        SPEC_VERSION, tier, spec_hash(tier, spec), spec["cull_cm"],
        1 if spec["hlod"] else 0)


# ============================================================================
# LOD 读回核对
# ============================================================================
def read_lod_settings(api, mesh, count):
    """返回 [(percent_or_None, screen_or_None), ...]，读不到为 None。"""
    rows = []
    for index in range(count or 0):
        percent = None
        ok, reduction = api.call("get_lod_reduction_settings", mesh, index)
        if ok and reduction is not None:
            value = get_prop(reduction, "percent_triangles")
            if value is not None:
                try:
                    percent = float(value)
                except Exception:
                    percent = None
        screen = None
        ok, value = api.call("get_lod_screen_size", mesh, index)
        if ok and value is not None:
            try:
                screen = float(value)
            except Exception:
                screen = None
        rows.append((percent, screen))
    return rows


def lod_matches_spec(api, mesh, spec):
    """读回与规格一致返回 True；不一致 False；读不全返回 None。"""
    count = lod_count(api, mesh)
    if count is None:
        return None
    if count != len(spec["percents"]):
        return False
    rows = read_lod_settings(api, mesh, count)
    readable = False
    for index, (percent, screen) in enumerate(rows):
        if index == 0:
            continue  # LOD0 减面/ScreenSize 引擎常钳制，不作判据
        if percent is not None:
            readable = True
            if abs(percent - spec["percents"][index]) > 0.03:
                return False
        if screen is not None:
            readable = True
            if abs(screen - spec["screen_sizes"][index]) > 0.03:
                return False
    return True if readable else None


# ============================================================================
# Nanite / 碰撞
# ============================================================================
def nanite_enabled(api, mesh):
    ok, settings = api.call("get_nanite_settings", mesh)
    if ok and settings is not None:
        value = get_prop(settings, "enabled")
        if value is not None:
            return bool(value)
    settings = get_prop(mesh, "nanite_settings")
    if settings is not None:
        value = get_prop(settings, "enabled")
        if value is not None:
            return bool(value)
    value = get_prop(mesh, "nanite_enabled")
    if value is not None:
        return bool(value)
    return None


def disable_nanite(api, mesh, pkg_path):
    """关 Nanite 并读回；返回 True 已关/已确认关，False 未确认。"""
    current = nanite_enabled(api, mesh)
    if current is False:
        return True
    done = False
    ok, settings = api.call("get_nanite_settings", mesh)
    if ok and settings is not None:
        if set_prop(settings, "enabled", False, pkg_path):
            ok2, _ = api.call("set_nanite_settings", mesh, settings)
            done = ok2
    if not done:
        settings = get_prop(mesh, "nanite_settings")
        if settings is not None and \
                set_prop(settings, "enabled", False, pkg_path):
            done = set_prop(mesh, "nanite_settings", settings, pkg_path)
    if not done and hasattr(unreal, "NaniteSettings"):
        try:
            settings = unreal.NaniteSettings()
            if set_prop(settings, "enabled", False, pkg_path):
                ok2, _ = api.call("set_nanite_settings", mesh, settings)
                done = ok2 or set_prop(mesh, "nanite_settings",
                                       settings, pkg_path)
        except Exception as exc:
            warn_once("nanite_struct",
                      "构造 NaniteSettings 失败: %s（待首次运行核对）"
                      % exc)
    if not done:
        done = set_prop(mesh, "nanite_enabled", False, pkg_path)
    after = nanite_enabled(api, mesh)
    if after is False:
        return True
    if done and after is None:
        warn_once("nanite_unverified",
                  "Nanite 关闭已写入但读回 API 不可用，未能核对"
                  "（ini 层 r.Nanite.ProjectEnabled=False 兜底，"
                  "待首次运行在网格细节面板抽查 Nanite Enabled 关）")
        return True
    log_warn("Nanite 未能确认关闭 %s（读回 %r），记失败" % (pkg_path, after))
    return False


def simple_collision_count(api, mesh):
    ok, value = api.call("get_simple_collision_count", mesh)
    if ok and value is not None:
        try:
            return int(value)
        except Exception:
            pass
    body_setup = get_prop(mesh, "body_setup")
    if body_setup is None:
        return None
    agg = get_prop(body_setup, "agg_geom")
    if agg is None:
        return None
    total = 0
    seen = False
    for prop in ("box_elements", "convex_elements", "sphere_elements",
                 "capsule_elements", "tapered_capsule_elements"):
        elements = get_prop(agg, prop)
        if elements is not None:
            seen = True
            try:
                total += len(elements)
            except Exception:
                pass
    return total if seen else None


def ensure_collision(api, mesh, pkg_path, spec, tris):
    """简单碰撞 + TraceFlag。已有形状保留；返回 True 达成。"""
    body_setup = get_prop(mesh, "body_setup")
    if body_setup is not None:
        try:
            flag = unreal.CollisionTraceFlag.CTF_USE_SIMPLE_AS_COMPLEX
            set_prop(body_setup, "collision_trace_flag", flag, pkg_path)
        except Exception as exc:
            warn_once("collision_trace_flag",
                      "CollisionTraceFlag 不可用: %s（待首次运行核对）"
                      % exc)
    else:
        warn_once("body_setup", "读不到 StaticMesh.body_setup，"
                  "碰撞 TraceFlag 未设置（待首次运行核对）")

    count = simple_collision_count(api, mesh)
    if count is not None and count > 0:
        return True  # 已有简单碰撞（导入/手调）保留，不重复加
    if count is None:
        warn_once("collision_count",
                  "读不到简单碰撞数量，为免重复添加跳过自动碰撞，"
                  "请抽查建筑/车辆碰撞（待首次运行核对 API）")
        return False

    mode = spec["collision"]
    if mode == "convex" and tris is not None and tris < 300:
        mode = "box"  # 面数太少凸包分解易失败，盒体足够
    if mode == "convex":
        ok, _ = api.call("set_convex_decomposition_collisions", mesh,
                         spec["hull_count"], spec["hull_verts"], 100000)
        if ok and (simple_collision_count(api, mesh) or 0) > 0:
            return True
        log_warn("凸包碰撞未生效 %s，回退盒体" % pkg_path)
    # 盒体（或凸包回退）
    shape = None
    shape_cls = getattr(unreal, "PrimitiveShapeType", None)
    if shape_cls is not None:
        shape = getattr(shape_cls, "BOX", None)
    if shape is not None:
        ok, _ = api.call("add_simple_collisions", mesh, shape)
        if ok and (simple_collision_count(api, mesh) or 0) > 0:
            return True
    warn_once("add_collision",
              "自动简单碰撞 API 未生效（add_simple_collisions/"
              "set_convex_decomposition_collisions 待首次运行核对签名）")
    log_warn("简单碰撞添加失败 %s" % pkg_path)
    return False


# ============================================================================
# 单件网格装配
# ============================================================================
def apply_lod_chain(api, mesh, pkg_path, spec):
    """写显式 LOD 链并读回核对，返回 True 达成。"""
    # 先脱离 LodGroup 自动生成，再写显式链
    set_prop(mesh, "lod_group", "None", pkg_path)
    auto = get_prop(mesh, "auto_compute_lod_distances")
    if auto is not None:
        set_prop(mesh, "auto_compute_lod_distances", False, pkg_path)
    else:
        warn_once("auto_lod_distances",
                  "读不到 auto_compute_lod_distances 属性，显式 "
                  "ScreenSize 可能被自动计算覆盖（待首次运行核对）")

    wanted = len(spec["percents"])
    ok, _ = api.call(("set_lod_count", "set_num_lods"), mesh, wanted)
    if not ok:
        warn_once("set_lod_count",
                  "无 set_lod_count API，靠逐级写减面设置扩 LOD，"
                  "写完读回数量核对（待首次运行核对）")
    for index in range(wanted):
        reduction = None
        ok, current = api.call("get_lod_reduction_settings", mesh, index)
        if ok and current is not None:
            reduction = current
        elif hasattr(unreal, "MeshReductionSettings"):
            try:
                reduction = unreal.MeshReductionSettings()
            except Exception as exc:
                warn_once("reduction_struct",
                          "构造 MeshReductionSettings 失败: %s" % exc)
        if reduction is None:
            log_warn("拿不到 LOD%d 减面设置对象 %s" % (index, pkg_path))
            return False
        if not set_prop(reduction, "percent_triangles",
                        float(spec["percents"][index]), pkg_path):
            return False
        ok, _ = api.call("set_lod_reduction_settings", mesh, index,
                         reduction)
        if not ok:
            log_warn("写 LOD%d 减面设置失败 %s" % (index, pkg_path))
            return False
        ok, _ = api.call("set_lod_screen_size", mesh, index,
                         float(spec["screen_sizes"][index]))
        if not ok:
            log_warn("写 LOD%d ScreenSize 失败 %s" % (index, pkg_path))
            return False

    # LOD0 BuildSettings：移动端省内存（半精度 UV）+ 建筑/大件
    # 光照贴图 UV；读不到/写不进只警告，不拖垮整件。
    ok, build = api.call("get_lod_build_settings", mesh, 0)
    if ok and build is not None:
        set_prop(build, "use_full_precision_u_vs", False, pkg_path)
        if spec["lightmap"] >= 128:
            if not set_prop(build, "generate_lightmap_uvs", True,
                            pkg_path):
                set_prop(build, "generate_lightmap_u_vs", True, pkg_path)
        api.call("set_lod_build_settings", mesh, 0, build)
    else:
        warn_once("build_settings",
                  "读不到 LOD BuildSettings，半精度 UV/光照贴图 UV "
                  "未系统化（待首次运行核对）")

    try:
        mesh.post_edit_change()
    except Exception as exc:
        warn_once("post_edit_change", "post_edit_change 失败: %s" % exc)

    matched = lod_matches_spec(api, mesh, spec)
    if matched is True:
        return True
    count = lod_count(api, mesh)
    rows = read_lod_settings(api, mesh, count or 0)
    log_warn("LOD 读回与规格不一致 %s：期望 %d 级 %s/%s，实际 %s 级 %s"
             "（LOD 可能异步构建中，编辑器里等构建完抽查；仍不一致"
             "按失败处理）" % (pkg_path, wanted, spec["percents"],
                               spec["screen_sizes"], count, rows))
    return False


def presumed_hand_tuned(api, mesh, pkg_path, spec):
    """无 managed 标记时的疑似手调信号，返回原因或 None。"""
    if nanite_enabled(api, mesh) is True:
        return "Nanite 已开（与全档关口径相悖，疑似英雄资产手调）"
    body_setup = get_prop(mesh, "body_setup")
    if body_setup is not None:
        flag = get_prop(body_setup, "collision_trace_flag")
        if flag is not None and "COMPLEX_AS_SIMPLE" in str(flag).upper():
            return "碰撞走复杂网格（疑似手调）"
    lod_group = get_prop(mesh, "lod_group")
    group_text = str(lod_group).strip().lower() if lod_group else ""
    if group_text and group_text not in IMPORT_LOD_GROUPS:
        return "lod_group=%s 非导入默认（疑似手调）" % lod_group
    count = lod_count(api, mesh)
    if group_text in ("", "none") and count is not None and count > 1 \
            and lod_matches_spec(api, mesh, spec) is False:
        return "已有显式 %d 级 LOD 且与规格不一致（疑似手调）" % count
    return None


def save_asset(asset, pkg_path):
    if not SAVE_AFTER_CHANGE:
        return True
    try:
        unreal.EditorAssetLibrary.save_loaded_asset(asset)
        return True
    except Exception as exc:
        log_warn("保存资产失败 %s: %s" % (pkg_path, exc))
        return False


def process_mesh(api, mesh, pkg_path, category, stats, skipped_hand,
                 failures):
    size_cm = mesh_size_cm(mesh)
    tris = triangle_count(api, mesh)
    tier, overrides, scale_suspect = classify(category, pkg_path,
                                              size_cm, tris)
    spec = spec_for(tier, overrides)
    stats["tier"][tier] = stats["tier"].get(tier, 0) + 1
    if scale_suspect:
        stats["scale_suspect"] += 1
    if tris is None:
        stats["tris_unknown"] += 1
    if ONLY_TIERS and tier not in ONLY_TIERS:
        stats["filtered"] += 1
        return
    if DRY_RUN:
        log("计划 %s [%s/%s] 尺寸=%s 面数=%s LOD=%s Screen=%s "
            "裁剪=%scm 碰撞=%s 光照贴图=%d HLOD=%s"
            % (pkg_path, category, tier,
               ("%.0fx%.0fx%.0f" % size_cm) if size_cm else "未知",
               tris if tris is not None else "未知",
               spec["percents"], spec["screen_sizes"], spec["cull_cm"],
               spec["collision"], spec["lightmap"], spec["hlod"]))
        stats["planned"] += 1
        return

    if is_hand_tuned(mesh, pkg_path):
        skipped_hand.append("%s（HandTuned 标记/名单）" % pkg_path)
        stats["skipped_hand"] += 1
        return

    managed = metadata_get(mesh, MANAGED_KEY)
    want_value = managed_value(tier, spec)
    if managed and not FORCE_REAPPLY:
        if managed == want_value:
            matched = lod_matches_spec(api, mesh, spec)
            if matched is True:
                stats["already_managed"] += 1
                return
            if matched is False:
                skipped_hand.append(
                    "%s（managed 后读回漂移，疑似手调，未覆盖；"
                    "强制重刷改 FORCE_REAPPLY=True）" % pkg_path)
                stats["skipped_hand"] += 1
                return
            # 读回不全：不重生成，计数提醒抽查
            stats["managed_unverified"] += 1
            return
        # 规格已更新：managed 资产按新规格重刷（落到下面应用）
        stats["spec_updated"] += 1
    elif not managed and not FORCE_REAPPLY:
        if lod_matches_spec(api, mesh, spec) is True:
            # 已与规格一致（可能 metadata API 不可用时上次已刷）：
            # 只补标记，不重生成
            metadata_set(mesh, MANAGED_KEY, want_value)
            write_recommendation_tags(mesh, tier, spec)
            if save_asset(mesh, pkg_path):
                stats["adopted"] += 1
            else:
                failures.append("%s：补 managed 标记后保存失败" % pkg_path)
            return
        reason = presumed_hand_tuned(api, mesh, pkg_path, spec)
        if reason:
            skipped_hand.append("%s（%s）" % (pkg_path, reason))
            stats["skipped_hand"] += 1
            return

    ok = True
    if not apply_lod_chain(api, mesh, pkg_path, spec):
        ok = False
    if not disable_nanite(api, mesh, pkg_path):
        ok = False
    if not ensure_collision(api, mesh, pkg_path, spec, tris):
        ok = False
    # 光照贴图分辨率（烘焙 GI 预算）；读不到属性只警告
    current_lm = get_prop(mesh, "light_map_resolution")
    if current_lm is not None:
        try:
            if int(current_lm) != spec["lightmap"]:
                set_prop(mesh, "light_map_resolution",
                         spec["lightmap"], pkg_path)
        except Exception:
            set_prop(mesh, "light_map_resolution", spec["lightmap"],
                     pkg_path)
    else:
        warn_once("light_map_resolution",
                  "读不到 light_map_resolution 属性，光照贴图分辨率"
                  "未系统化（待首次运行核对）")
    # 距离场：小/中件关省内存，大件/建筑保留给极致档 Lumen 实验
    df = get_prop(mesh, "generate_mesh_distance_field")
    if df is not None and bool(df) != spec["distance_field"]:
        set_prop(mesh, "generate_mesh_distance_field",
                 spec["distance_field"], pkg_path)
    elif df is None:
        warn_once("distance_field",
                  "读不到 generate_mesh_distance_field 属性，距离场"
                  "生成未系统化（待首次运行核对）")

    metadata_set(mesh, MANAGED_KEY, want_value)
    write_recommendation_tags(mesh, tier, spec)
    if not save_asset(mesh, pkg_path):
        ok = False
    if ok:
        stats["applied"] += 1
    else:
        failures.append("%s [%s]：LOD/Nanite/碰撞/保存有未达成项，"
                        "见 [LD-MeshLOD] 日志" % (pkg_path, tier))


def write_recommendation_tags(mesh, tier, spec):
    metadata_set(mesh, "LD_MeshLODTier", tier)
    metadata_set(mesh, "LD_CullDistanceCm", str(spec["cull_cm"]))
    metadata_set(mesh, "LD_ShadowCastRecommend", spec["shadow"])
    metadata_set(mesh, "LD_HLODCandidate",
                 "1" if spec["hlod"] else "0")


# ============================================================================
# 贴图系统化（纹理组/压缩/上限；ASTC 靠打包 cook flavor）
# ============================================================================
def process_texture(tex, pkg_path, category, stats, big_textures):
    if is_hand_tuned(tex, pkg_path):
        stats["tex_skipped_hand"] += 1
        return
    name_low = pkg_path.lower()
    changed = False

    def set_if_diff(name, value):
        nonlocal changed
        current = get_prop(tex, name)
        if current is not None and str(current) == str(value):
            return
        if set_prop(tex, name, value, pkg_path):
            changed = True

    comp = unreal.TextureCompressionSettings
    if "normal" in name_low:
        set_if_diff("compression_settings", comp.TC_NORMALMAP)
        set_if_diff("srgb", False)
    elif any(k in name_low for k in ("roughness", "_ao", "_orm", "mask",
                                     "displacement", "metallic")):
        set_if_diff("compression_settings", comp.TC_MASKS)
        set_if_diff("srgb", False)
    else:
        # TC_DEFAULT 在 -cookflavor=ASTC 下即编 ASTC；不设 BC7/未压缩
        set_if_diff("compression_settings", comp.TC_DEFAULT)
    set_if_diff("compression_none", False)
    set_if_diff("never_stream", False)

    max_size = 2048
    if ALLOW_4K_EXTREME and (category == "Weapons" or any(
            h in name_low for h in HERO_NAME_HINTS)):
        max_size = 4096
    current_max = get_prop(tex, "max_texture_size")
    if current_max is not None:
        try:
            current_max = int(current_max)
        except Exception:
            current_max = None
    if current_max is not None and current_max > 2048 \
            and not ALLOW_4K_EXTREME:
        big_textures.append("%s（上限 %d，保留未钳制）"
                            % (pkg_path, current_max))
    elif current_max != max_size:
        set_if_diff("max_texture_size", max_size)

    group_name = {"Characters": "TEXTUREGROUP_CHARACTER",
                  "Infected": "TEXTUREGROUP_CHARACTER",
                  "Weapons": "TEXTUREGROUP_WEAPON"}.get(
                      category, "TEXTUREGROUP_WORLD")
    group = getattr(unreal.TextureGroup, group_name, None)
    if group is None:
        warn_once("texture_group",
                  "TextureGroup.%s 不可用（待首次运行核对）" % group_name)
    else:
        current_group = get_prop(tex, "texture_group")
        # 只纠正默认 WORLD 组；已有非默认组视为手调保留
        if current_group is None or "WORLD" in str(current_group).upper() \
                or str(current_group) == str(group):
            set_if_diff("texture_group", group)

    if changed:
        if save_asset(tex, pkg_path):
            stats["tex_applied"] += 1
        else:
            stats["tex_failed"] += 1
    else:
        stats["tex_already"] += 1


# ============================================================================
# 扫描导入根
# ============================================================================
def scan_root(root):
    """返回 (资产路径列表, 类名映射或 None)。优先 AssetRegistry
    按类过滤，失败回退 list_assets + 逐个加载判类。"""
    registry_helpers = getattr(unreal, "AssetRegistryHelpers", None)
    if registry_helpers is not None:
        try:
            registry = registry_helpers.get_asset_registry()
            assets = registry.get_assets_by_path(root, recursive=True)
            paths = []
            classes = {}
            for data in assets or []:
                pkg = get_prop(data, "package_name")
                if pkg is None:
                    pkg = getattr(data, "package_name", None)
                if pkg is None:
                    continue
                pkg = str(pkg)
                cls_name = None
                class_path = get_prop(data, "asset_class_path")
                if class_path is not None:
                    cls_name = get_prop(class_path, "asset_name")
                    if cls_name is None:
                        cls_name = getattr(class_path, "asset_name", None)
                if cls_name is None:
                    cls_name = get_prop(data, "asset_class")
                paths.append(pkg)
                classes[pkg] = str(cls_name) if cls_name else None
            if paths:
                return sorted(paths), classes
        except Exception as exc:
            warn_once("asset_registry",
                      "AssetRegistry 扫描失败，回退 list_assets: %s" % exc)
    lib = unreal.EditorAssetLibrary
    paths = []
    for path in lib.list_assets(root, recursive=True,
                                include_folder=False) or []:
        text = str(path)
        clean = text.split(".")[0] if "." in text.rsplit("/", 1)[-1] \
            else text
        paths.append(clean)
    return sorted(set(paths)), None


def load_asset(pkg_path):
    try:
        return unreal.EditorAssetLibrary.load_asset(pkg_path)
    except Exception as exc:
        log_warn("加载资产失败 %s: %s" % (pkg_path, exc))
        return None


# ============================================================================
# 主流程
# ============================================================================
def print_tier_plan():
    for tier in ("small", "medium", "large", "building"):
        spec = TIERS[tier]
        log("分档 %s（%s）：%d 级 LOD 减面 %s ScreenSize %s "
            "建议裁剪 %dcm 光照贴图 %d 碰撞 %s HLOD %s"
            % (tier, spec["label"], len(spec["percents"]),
               spec["percents"], spec["screen_sizes"], spec["cull_cm"],
               spec["lightmap"], spec["collision"], spec["hlod"]))


def main():
    """返回 {"ok","done","failed","manual"}；单独 exec 时自动跑。"""
    if unreal is None:
        log("干跑（无 unreal 模块）：只打印分档计划，不扫描/不改资产。"
            "请到装 UE 5.5 的电脑在编辑器里运行（run_all_setup.py "
            "第 4 步已串入）。")
        print_tier_plan()
        log("导入根：%s" % [root for root, _cat in IMPORT_ROOTS])
        log("未在编辑器实跑、未编译、无 APK。")
        return {"ok": True, "done": ["干跑计划"], "failed": [],
                "manual": list(MANUAL_ITEMS)}

    roots = [(root, cat) for root, cat in IMPORT_ROOTS
             if not ONLY_ROOTS or root in ONLY_ROOTS]
    if not roots:
        log_error("ONLY_ROOTS=%s 与导入根无交集，整批中止" % ONLY_ROOTS)
        return {"ok": False, "done": [],
                "failed": ["ONLY_ROOTS 无匹配导入根"],
                "manual": list(MANUAL_ITEMS)}

    lib = unreal.EditorAssetLibrary
    missing_roots = []
    for root, _cat in roots:
        try:
            exists = bool(lib.does_directory_exist(root))
        except Exception as exc:
            warn_once("does_directory_exist",
                      "does_directory_exist 失败: %s" % exc)
            exists = True  # 查不了不误杀，靠扫描结果判空
        if not exists:
            missing_roots.append(root)
    if missing_roots:
        log_error("导入根目录不存在：%s（第 1 步 import_cc0_assets.py "
                  "是否已成功导入？）整批中止，不假成功" % missing_roots)
        return {"ok": False, "done": [],
                "failed": ["导入根目录缺失 %s" % missing_roots],
                "manual": ["先跑通导入步再重跑本步"] + list(MANUAL_ITEMS)}

    api = MeshApi()
    log("StaticMesh 编辑 API 可用项：%s（库：%s）"
        % (sorted(api.available.keys()),
           [name for name, _owner in api.libs] or "无"))
    missing_api = api.core_missing()
    if missing_api and not DRY_RUN:
        log_error("核心 LOD API 缺失：%s，改动任何资产前整批中止。"
                  "请在编辑器 Python 里核对 EditorStaticMeshLibrary/"
                  "StaticMeshEditorSubsystem 方法名后回报再改脚本，"
                  "不要手工逐件凑数冒充批量完成" % missing_api)
        return {"ok": False, "done": [],
                "failed": ["核心 LOD API 缺失 %s" % missing_api],
                "manual": list(MANUAL_ITEMS)}

    stats = {"tier": {}, "planned": 0, "applied": 0, "adopted": 0,
             "already_managed": 0, "managed_unverified": 0,
             "spec_updated": 0, "skipped_hand": 0, "filtered": 0,
             "scale_suspect": 0, "tris_unknown": 0,
             "tex_applied": 0, "tex_already": 0, "tex_failed": 0,
             "tex_skipped_hand": 0}
    skipped_hand = []
    failures = []
    big_textures = []
    mesh_total = 0
    tex_total = 0
    per_root = {}

    for root, category in roots:
        paths, classes = scan_root(root)
        root_meshes = 0
        for pkg_path in paths:
            if any(s in pkg_path for s in EXCLUDE_SUBSTRINGS):
                continue
            cls_name = classes.get(pkg_path) if classes else None
            if cls_name is not None and cls_name not in (
                    "StaticMesh", "Texture2D"):
                continue
            if cls_name == "Texture2D" and not APPLY_TEXTURE_SETTINGS:
                continue
            asset = load_asset(pkg_path)
            if asset is None:
                failures.append("%s：资产加载失败" % pkg_path)
                continue
            actual_cls = asset.get_class().get_name()
            if actual_cls == "StaticMesh":
                if LIMIT > 0 and mesh_total >= LIMIT:
                    continue
                mesh_total += 1
                root_meshes += 1
                process_mesh(api, asset, pkg_path, category, stats,
                             skipped_hand, failures)
            elif actual_cls == "Texture2D" and APPLY_TEXTURE_SETTINGS:
                if DRY_RUN:
                    tex_total += 1
                    continue
                if LIMIT > 0 and tex_total >= LIMIT:
                    continue
                tex_total += 1
                process_texture(asset, pkg_path, category, stats,
                                big_textures)
        per_root[root] = root_meshes
        if root_meshes == 0:
            log_warn("导入根 %s 扫到 0 件 StaticMesh（该根可能只有"
                     "骨骼/贴图，或导入未完成），继续其余根" % root)

    log("=" * 60)
    print_tier_plan()
    log("扫描 StaticMesh %d 件（各根 %s），分档 %s；尺寸偏小疑似"
        "比例未对齐 %d 件，面数读不到 %d 件"
        % (mesh_total, per_root, stats["tier"], stats["scale_suspect"],
           stats["tris_unknown"]))
    if mesh_total == 0:
        log_error("全批扫不到 StaticMesh：导入根为空或导入未成功，"
                  "整批失败，不假成功。先核对第 1 步导入日志。")
        return {"ok": False, "done": [],
                "failed": ["导入根下无 StaticMesh（各根 %s）" % per_root],
                "manual": list(MANUAL_ITEMS)}

    if DRY_RUN:
        log("干跑汇总：计划处理网格 %d 件（分档过滤跳过 %d），贴图 "
            "%d 件，未改任何资产。确认计划后关 DRY_RUN 全量跑。"
            % (stats["planned"], stats["filtered"], tex_total))
        return {"ok": not failures, "done": ["干跑计划 %d 件"
                                             % stats["planned"]],
                "failed": failures, "manual": list(MANUAL_ITEMS)}

    log("网格汇总：新装配 %d，补标记采纳 %d，managed 已达标跳过 %d"
        "（其中规格更新重刷 %d），managed 读回不全 %d，疑似手调跳过 "
        "%d，分档过滤 %d，失败 %d"
        % (stats["applied"], stats["adopted"], stats["already_managed"],
           stats["spec_updated"], stats["managed_unverified"],
           stats["skipped_hand"], stats["filtered"], len(failures)))
    if APPLY_TEXTURE_SETTINGS:
        log("贴图汇总：扫描 %d，系统化 %d，已达标 %d，手调跳过 %d，"
            "保存失败 %d；已有 >2K 上限保留 %d 件"
            % (tex_total, stats["tex_applied"], stats["tex_already"],
               stats["tex_skipped_hand"], stats["tex_failed"],
               len(big_textures)))
    if skipped_hand:
        log_warn("疑似手调跳过清单（%d 件，未覆盖；确认可刷的把路径"
                 "移出手调名单或改 FORCE_REAPPLY 后重跑）前 30 件："
                 % len(skipped_hand))
        for line in skipped_hand[:30]:
            log_warn("  跳过 " + line)
    if big_textures:
        log_warn("已有 >2K 贴图上限保留清单（%d 件）前 30 件："
                 % len(big_textures))
        for line in big_textures[:30]:
            log_warn("  >2K " + line)
    if failures:
        log_error("失败清单（%d 件）：" % len(failures))
        for line in failures[:50]:
            log_error("  失败 " + line)
    log("提醒：裁剪距离/阴影/HLOD 建议值在资产 metadata "
        "(LD_CullDistanceCm 等)，关卡侧落地见手动项；Nanite 全档"
        "关、ASTC 靠打包 -cookflavor=ASTC；本步不等于真机已验，"
        "帧率/发烫以 REDMI 实测为准。")

    manual = list(MANUAL_ITEMS)
    if skipped_hand:
        manual.append("疑似手调跳过 %d 件未装配 LOD（清单见 "
                      "[LD-MeshLOD] 日志）：逐件确认是手调保留还是"
                      "误判，误判的移出手调保护后重跑本步"
                      % len(skipped_hand))
    if big_textures:
        manual.append("已有 >2K 贴图 %d 件保留未钳制（清单见日志）："
                      "确认极致档 4K 意图，默认均衡档不该有 4K"
                      % len(big_textures))
    done = ["%s:%d" % (tier, count)
            for tier, count in sorted(stats["tier"].items())]
    done.append("装配%d/跳过手调%d/贴图系统化%d"
                % (stats["applied"] + stats["adopted"],
                   stats["skipped_hand"], stats["tex_applied"]))
    ok = not failures and stats["tex_failed"] == 0
    return {"ok": ok, "done": done,
            "failed": failures + (["贴图保存失败 %d 件"
                                   % stats["tex_failed"]]
                                  if stats["tex_failed"] else []),
            "manual": manual}


if not globals().get("LD_SUPPRESS_AUTORUN"):
    main()

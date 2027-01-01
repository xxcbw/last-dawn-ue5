# -*- coding: utf-8 -*-
"""
《最后曙光 LAST DAWN》UE5 安卓版 —— 专用水面母材质 M_LD_WaterSurface
====================================================================

用途：给 ALDWaterVolume（Source/LastDawn/World/LDWaterVolume.*）
的基础水面 + 微光层两片 Plane 建专用半透明母材质，补上
Docs/WaterSystem.md「水面网格」节记录的资产缺口。此前代码默认
软引用已指向本材质、但资产没建，运行时实际落到回退链第②级
借建造 ghost 的 M_LD_GhostPreview（Unlit 平色、单面：相机钻到
水面以下看不见水面）。本脚本产物只有一个资产：
    /Game/Environment/Materials/M_LD_WaterSurface   水面母材质

与 C++ 的对齐（逐字核对 LDWaterVolume.h/.cpp，改名请两边同步）：
  - 资产路径：LDWaterVolume.h 的 WaterSurfaceMaterial 默认软引用
    已指向 /Game/Environment/Materials/M_LD_WaterSurface
    .M_LD_WaterSurface（本脚本落盘前已确认，C++ 无需改路径）；
    回退链保留不变：本材质 -> M_LD_GhostPreview
    （create_ghost_material.py）-> 引擎 BasicShapeMaterial 实色
    染色（关微光层）-> 全失败隐藏水面只留触发盒，玩法不受影响。
  - VectorParameter「GhostColor」：代码 ResolveWaterSurface 对
    基础水面写浅滩 Linear(0.11,0.15,0.10) / 深水
    Linear(0.045,0.075,0.055)（按 SurfaceDepthClass）、对微光层
    写 Linear(0.20,0.26,0.20)。名字沿用 ghost 口径就是为了
    代码零改动从 ghost 切过来；本材质里它就是水面基础色。
  - ScalarParameter「Opacity」：代码写浅滩 0.55 / 深水 0.78 /
    微光层 0.15。直通 Opacity 输出，不做任何再映射，深浅
    可读性数值以 C++ 为准。
  - 代码还写 VectorParameter「Color」（与 GhostColor 同值），
    那是给回退链③ BasicShapeMaterial 实色染色的别名。本材质
    故意不建 Color 参数：若建了并与 GhostColor 相乘，同一颜色
    会被乘两次（0.11^2 量级、水面发黑）；不建则该写入在 MID
    侧无同名参数、无副作用（同天气材质口径）。
  - 额外 ScalarParameter「SheenStrength」默认 0.55，代码不写，
    只控制下面 Fresnel 掠射微光的增亮倍率，供美术在母材质上
    微调（0 = 纯平色，同 ghost 观感但双面）。

材质图（手机架构：Mobile Forward + Vulkan、默认均衡档约
1920x864~2218x1024 动态/近景 2K/阴影 2048/60 帧不烫）：
  Emissive  = GhostColor x (1 + Fresnel x SheenStrength)
  BaseColor = GhostColor（兜底：ShadingModel 万一被改成非
              Unlit 也不全黑，同 ghost/天气材质口径）
  Opacity   = Opacity 参数（直通）
  BlendMode = Translucent，ShadingModel = Unlit，TwoSided = True
  （双面是本材质相对 ghost 的核心修正：涉水时相机贴近/钻到
  水面以下仍看得见水面；水面占屏时双面片元代价与单面相同，
  只有背面朝向相机时才多画本来就该画的那片）。
  为什么不用 DefaultLit 低粗糙度出太阳高光：C++ 的深浅/微光
  三组颜色是按 Unlit 平色调的（深浅一眼可分是玩法信息），
  DefaultLit 会让颜色随太阳角度/烘焙光漂移、夜里发黑，且
  半透明逐像素光照在水面占屏大时是实打实的片元成本，默认
  均衡档负载会涨。Fresnel 掠射增亮是廉价替代：正对水面
  增亮约 2%（Fresnel≈0.04）、掠射角最高 +55%，移动视角时
  水面有微光层次，色相不变。波纹动画（UV 平移/法线扰动）
  本批不做：Plane 按盒缩放、UV 尺度随水域尺寸漂移，要做
  须走世界坐标且先真机看平色+Fresnel 够不够，不先堆节点。
  开销口径：每片水域仍是 C++ 的 2 个 draw call（流畅档/热
  降级关微光层剩 1 个，C++ 2s 巡检静默降级不变）、无贴图
  采样、无阴影、无 Tick；相对 ghost 只多 Fresnel + 两次乘法
  + 一次加法的片元 ALU，默认均衡档负载不涨档。

幂等与失败口径（同 create_weather_material.py 的严口径）：
资产已存在则复用不覆盖手改，只读回校验 BlendMode/参数名，
不符合整批中止（想重建请先在编辑器删掉该资产再重跑）。
核心 API 预检缺任一即整批中止、一个资产都不建；搭建中任一
核心连线/属性失败同样整批中止，并回滚删除本次新建资产
（不留半成品冒充完成），删除失败会列出待手动删除路径。
滑杆范围/参数分组/UsedWith* 等编辑器体验项失败只警告。
脚本中止/资产没建时运行时自动落回退链② ghost，不崩、
不白膜，所以装配失败不会把游戏打挂，但也别把「没报错」
当成本材质已生效——生效证据是 PIE 里水面双面可见且日志
无「半透明水面材质未加载」警告。

集成状态：已串入 run_all_setup.py 第 13 步（第 12 步天气
材质之后、第 14 步主关卡之前，总 17 步）：材质资产段
（10 末世/11 ghost/12 天气）收尾，主关卡摆放水域后 PIE
即可看到专用水面；本脚本不依赖关卡与导入资产，只依赖
Python 插件。后置条件查
/Game/Environment/Materials/M_LD_WaterSurface 一个资产，
第 17 步校验复查同加。

用法（编辑器内）：
    exec(open(r"<工程路径>/Tools/EditorScripts/create_water_material.py",
              encoding="utf-8").read())
或命令行：
    UnrealEditor-Cmd.exe LastDawn.uproject -run=pythonscript ^
        -script="Tools/EditorScripts/create_water_material.py"
前置：已启用 Python Editor Script Plugin。不依赖 C++ 编译
（纯材质资产），但水面吃本材质要 C++ 已编译（默认软引用
已指向本材质，见上），并 PIE 实测。

本机无 UE 编写，只过 py_compile 与无 unreal 干跑，未在编辑器
实跑；MaterialEditingLibrary 的表达式连接/参数读写、
Fresnel 表达式类名按 UE5 文档口径与本工程
create_weather_material.py / create_wasteland_material.py
的同类用法写并逐项容错，首次在编辑器跑完请按脚本末尾
手动清单核对材质图与 PIE 水面效果。
"""

try:
    import unreal
except ImportError:  # 本机无 UE 时允许干跑打印计划
    unreal = None

# ============================================================================
# 配置表（参数名与 LDWaterVolume.cpp 逐字对齐，见脚本头）
# ============================================================================
MATERIAL_DIR = "/Game/Environment/Materials"
PARENT_NAME = "M_LD_WaterSurface"

COLOR_PARAM = "GhostColor"      # VectorParameter，代码写深/浅/微光色
OPACITY_PARAM = "Opacity"       # ScalarParameter，代码写 0.55/0.78/0.15
SHEEN_PARAM = "SheenStrength"   # ScalarParameter，代码不写，Fresnel 增亮
# 代码写的 Color 别名故意不建（同值双写，相乘会平方变暗，见脚本头）。

# LinearColor 线性值：默认值取浅滩色/浅滩不透明度（与 C++
# ShallowSurfaceColor/ShallowSurfaceOpacity 一致），MID 创建后
# 即被代码按深浅/微光覆盖，默认值只影响编辑器预览与兜底。
DEFAULT_COLOR = (0.11, 0.15, 0.10)
DEFAULT_OPACITY = 0.55
DEFAULT_SHEEN = 0.55

_failures = []    # 整批中止原因（任一非空即 ok=False）
_warnings = []    # 非核心项警告（滑杆/分组/UsedWith* 等）
_created = []     # 本次新建资产路径（失败回滚用）


class AbortBatch(Exception):
    """核心 API 缺失/连线失败：整批中止，不假成功。"""


def log(msg):
    print("[LastDawn][WaterMat] " + msg)
    if unreal is not None:
        unreal.log("[LastDawn][WaterMat] " + msg)


def log_warn(msg):
    _warnings.append(msg)
    print("[LastDawn][WaterMat][WARN] " + msg)
    if unreal is not None:
        unreal.log_warning("[LastDawn][WaterMat] " + msg)


def log_error(msg):
    print("[LastDawn][WaterMat][ERROR] " + msg)
    if unreal is not None:
        unreal.log_error("[LastDawn][WaterMat] " + msg)


def abort(msg):
    _failures.append(msg)
    raise AbortBatch(msg)


def get_prop(obj, name, default=None):
    try:
        return obj.get_editor_property(name)
    except Exception:
        return default


def set_prop_required(obj, name, value, ctx):
    try:
        obj.set_editor_property(name, value)
    except Exception as exc:
        abort("%s 设置核心属性 %s 失败（%s），整批中止" % (ctx, name, exc))


def set_prop_optional(obj, name, value, ctx):
    """编辑器体验项（滑杆/分组/UsedWith*）：失败只警告。"""
    try:
        obj.set_editor_property(name, value)
    except Exception:
        log_warn("%s 可选属性 %s 设置失败（属性名待编辑器确认），"
                 "不影响材质本体" % (ctx, name))


# ============================================================================
# API 预检：核心 API 缺任一，建任何资产之前整批中止
# ============================================================================
def preflight():
    missing = []

    def need(obj, attr, label):
        if obj is None or getattr(obj, attr, None) is None:
            missing.append(label)
            return None
        return getattr(obj, attr)

    lib = getattr(unreal, "EditorAssetLibrary", None)
    for attr in ("does_asset_exist", "load_asset", "save_loaded_asset",
                 "does_directory_exist", "make_directory", "delete_asset"):
        need(lib, attr, "EditorAssetLibrary." + attr)
    need(getattr(unreal, "AssetToolsHelpers", None), "get_asset_tools",
         "AssetToolsHelpers.get_asset_tools")
    for cls in ("Material", "MaterialFactoryNew", "LinearColor"):
        need(unreal, cls, "unreal." + cls)
    mel = getattr(unreal, "MaterialEditingLibrary", None)
    for attr in ("create_material_expression",
                 "connect_material_expressions",
                 "connect_material_property", "recompile_material"):
        need(mel, attr, "MaterialEditingLibrary." + attr)
    for cls in ("MaterialExpressionVectorParameter",
                "MaterialExpressionScalarParameter",
                "MaterialExpressionMultiply",
                "MaterialExpressionAdd",
                "MaterialExpressionConstant",
                "MaterialExpressionFresnel"):
        need(unreal, cls, "unreal." + cls)
    need(getattr(unreal, "BlendMode", None), "BLEND_TRANSLUCENT",
         "BlendMode.BLEND_TRANSLUCENT")
    need(getattr(unreal, "MaterialShadingModel", None), "MSM_UNLIT",
         "MaterialShadingModel.MSM_UNLIT")
    for prop in ("MP_EMISSIVE_COLOR", "MP_BASE_COLOR", "MP_OPACITY"):
        need(getattr(unreal, "MaterialProperty", None), prop,
             "MaterialProperty." + prop)
    if missing:
        abort("核心 API 缺失（%s），整批中止、未建任何资产；"
              "请确认 UE 版本与 Python Editor Script Plugin 已启用；"
              "运行时水面将回退 ghost 材质，不崩"
              % "、".join(missing))
    return mel


# ============================================================================
# 母材质图搭建（新建时；任一核心步失败抛 AbortBatch 由 main 回滚）
# ============================================================================
def _expr(mel, mat, cls_name, x, y, ctx):
    cls = getattr(unreal, cls_name)
    try:
        expr = mel.create_material_expression(mat, cls, x, y)
    except Exception as exc:
        abort("%s 建表达式 %s 异常（%s），整批中止" % (ctx, cls_name, exc))
    if expr is None:
        abort("%s 建表达式 %s 返回 None，整批中止" % (ctx, cls_name))
    return expr


def _connect_expr(mel, src, dst, input_candidates, ctx,
                  output_candidates=("",)):
    """src 输出 -> dst 输入；输入/输出名拿不准的逐个候选尝试，
    全部连不上整批中止（不留断线材质冒充完成）。"""
    for out_name in output_candidates:
        for in_name in input_candidates:
            try:
                ok = mel.connect_material_expressions(
                    src, out_name, dst, in_name)
            except Exception:
                ok = False
            if ok:
                return
    abort("%s 连线失败（输出候选 %s -> 输入候选 %s），整批中止；"
          "请在材质编辑器核对该节点输入名后修脚本候选表"
          % (ctx, output_candidates, input_candidates))


def _connect_prop(mel, src, prop_enum_name, ctx):
    prop = getattr(unreal.MaterialProperty, prop_enum_name)
    try:
        ok = mel.connect_material_property(src, "", prop)
    except Exception as exc:
        abort("%s connect_material_property(%s) 异常（%s），整批中止"
              % (ctx, prop_enum_name, exc))
    if ok is False:
        abort("%s connect_material_property(%s) 返回 False，整批中止"
              % (ctx, prop_enum_name))


def _vector_param(mel, mat, name, rgb, x, y):
    expr = _expr(mel, mat, "MaterialExpressionVectorParameter", x, y, name)
    set_prop_required(expr, "parameter_name", name, name)
    set_prop_required(expr, "default_value",
                      unreal.LinearColor(rgb[0], rgb[1], rgb[2], 1.0), name)
    set_prop_optional(expr, "group", "Water", name)
    return expr


def _scalar_param(mel, mat, name, default, x, y, slider_max=1.0):
    expr = _expr(mel, mat, "MaterialExpressionScalarParameter", x, y, name)
    set_prop_required(expr, "parameter_name", name, name)
    set_prop_required(expr, "default_value", default, name)
    set_prop_optional(expr, "group", "Water", name)
    set_prop_optional(expr, "slider_min", 0.0, name)
    set_prop_optional(expr, "slider_max", slider_max, name)
    return expr


def _multiply(mel, mat, a, b, x, y, ctx):
    expr = _expr(mel, mat, "MaterialExpressionMultiply", x, y, ctx)
    _connect_expr(mel, a, expr, ("A",), ctx + ".A")
    _connect_expr(mel, b, expr, ("B",), ctx + ".B")
    return expr


def build_parent_graph(mel, mat):
    ctx = PARENT_NAME
    # --- 基础色：GhostColor（代码按深浅/微光写）---
    color = _vector_param(mel, mat, COLOR_PARAM, DEFAULT_COLOR, -800, -220)
    # --- Fresnel 掠射微光：增亮倍率 = 1 + Fresnel x SheenStrength ---
    fresnel = _expr(mel, mat, "MaterialExpressionFresnel",
                    -800, 0, "Fresnel")
    # 指数/基础反射率属性名随引擎版本可能不同，失败只警告：
    # 节点默认值（指数约 5、基础反射约 0.04）即设计口径，
    # 设不上不影响微光成立（见脚本头开销/观感推导）。
    set_prop_optional(fresnel, "exponent", 5.0, "Fresnel")
    set_prop_optional(fresnel, "base_reflect_fraction", 0.04, "Fresnel")
    sheen = _scalar_param(mel, mat, SHEEN_PARAM, DEFAULT_SHEEN,
                          -800, 180, slider_max=2.0)
    sheen_gain = _multiply(mel, mat, fresnel, sheen, -540, 80,
                           "FresnelSheen")
    one = _expr(mel, mat, "MaterialExpressionConstant", -540, 240, "One")
    set_prop_required(one, "r", 1.0, "One")
    brightness = _expr(mel, mat, "MaterialExpressionAdd",
                       -300, 140, "Brightness")
    _connect_expr(mel, one, brightness, ("A",), "Brightness.A")
    _connect_expr(mel, sheen_gain, brightness, ("B",), "Brightness.B")
    final_color = _multiply(mel, mat, color, brightness, -60, -60,
                            "WaterColor")
    _connect_prop(mel, final_color, "MP_EMISSIVE_COLOR", ctx)
    _connect_prop(mel, color, "MP_BASE_COLOR", ctx)  # 非 Unlit 兜底
    # --- 不透明度：Opacity 参数直通（代码写深浅/微光数值）---
    opacity = _scalar_param(mel, mat, OPACITY_PARAM, DEFAULT_OPACITY,
                            -300, 320)
    _connect_prop(mel, opacity, "MP_OPACITY", ctx)
    try:
        mel.recompile_material(mat)
    except Exception as exc:
        abort("%s recompile_material 异常（%s），整批中止" % (ctx, exc))


def apply_parent_settings(mat):
    set_prop_required(mat, "blend_mode",
                      unreal.BlendMode.BLEND_TRANSLUCENT, PARENT_NAME)
    set_prop_required(mat, "shading_model",
                      unreal.MaterialShadingModel.MSM_UNLIT, PARENT_NAME)
    # 双面：相对 ghost 的核心修正，相机钻到水面以下仍可见
    set_prop_required(mat, "two_sided", True, PARENT_NAME)
    # 以下为可选预算项：属性名随引擎版本可能不同，失败只警告。
    # allow_fog 保持开（河湾水面要吃尘霾高度雾与场景融为一体，
    # 不同于脚边 ghost 关雾）；Translucent 默认不写深度，另
    # 尝试关 AllowCustomDepthWrites 防误开。
    for prop, val in (("allow_custom_depth_writes", False),
                      ("cast_dynamic_shadow_as_masked", False),
                      ("allow_fog", True),
                      ("enable_responsive_aa", False),
                      ("used_with_static_mesh", True)):
        set_prop_optional(mat, prop, val, PARENT_NAME)


def verify_existing_parent(mel, mat):
    """复用前读回校验；核心契约不符整批中止（不覆盖手改）。"""
    blend = str(get_prop(mat, "blend_mode", "读不到"))
    if "TRANSLUCENT" not in blend.upper():
        abort("%s 已存在但 BlendMode 读回为 %s（期望 Translucent），"
              "整批中止；确认是手改还是误建，删掉该资产重跑可重建"
              % (PARENT_NAME, blend))
    shading = str(get_prop(mat, "shading_model", "读不到"))
    if "UNLIT" not in shading.upper():
        log_warn("%s ShadingModel 读回为 %s（期望 Unlit）；非 Unlit "
                 "也能半透明但颜色随光照漂移、片元更贵，手机预算"
                 "建议改 Unlit" % (PARENT_NAME, shading))
    two_sided = get_prop(mat, "two_sided")
    if two_sided is False:
        log_warn("%s TwoSided 读回为 False（期望 True），相机钻到"
                 "水面以下时水面会消失（退回 ghost 单面局限）"
                 % PARENT_NAME)
    checks = (("get_vector_parameter_names", (COLOR_PARAM,)),
              ("get_scalar_parameter_names", (OPACITY_PARAM, SHEEN_PARAM)))
    for getter, expected in checks:
        fn = getattr(mel, getter, None)
        if fn is None:
            abort("%s 已存在但 %s 不可用、无法校验参数，整批中止"
                  "（不盲目复用）；请在编辑器手动核对参数 %s"
                  % (PARENT_NAME, getter, list(expected)))
        try:
            names = [str(n) for n in fn(mat)]
        except Exception as exc:
            abort("%s 已存在但 %s 异常（%s）、无法校验参数，整批中止"
                  % (PARENT_NAME, getter, exc))
        missing = [n for n in expected if n not in names]
        if missing:
            abort("%s 已存在但缺参数 %s（现有 %s），整批中止；"
                  "删掉该资产重跑可按现行规格重建"
                  % (PARENT_NAME, missing, names))


def save_asset(asset, path):
    try:
        unreal.EditorAssetLibrary.save_loaded_asset(asset)
    except Exception as exc:
        abort("保存 %s 失败（%s），整批中止" % (path, exc))
    log("已保存 %s" % path)


def ensure_parent(mel):
    path = MATERIAL_DIR + "/" + PARENT_NAME
    lib = unreal.EditorAssetLibrary
    if lib.does_asset_exist(path):
        mat = lib.load_asset(path)
        if mat is None:
            abort("母材质存在但加载失败：%s，整批中止" % path)
        log("母材质已存在，复用不覆盖手改：%s" % path)
        verify_existing_parent(mel, mat)
        return mat
    tools = unreal.AssetToolsHelpers.get_asset_tools()
    mat = tools.create_asset(PARENT_NAME, MATERIAL_DIR,
                             unreal.Material, unreal.MaterialFactoryNew())
    if mat is None:
        abort("创建母材质失败：%s，整批中止" % path)
    _created.append(path)  # 先登记，搭建失败由 main 回滚删除
    apply_parent_settings(mat)
    build_parent_graph(mel, mat)
    try:
        mat.post_edit_change()
    except Exception:
        pass
    save_asset(mat, path)
    return mat


def rollback_created():
    """整批中止时删除本次新建资产，不留半成品；复用资产不动。"""
    lib = unreal.EditorAssetLibrary
    for path in reversed(_created):
        try:
            ok = lib.delete_asset(path)
        except Exception as exc:
            ok = False
            log_error("回滚删除 %s 异常（%s），请手动删除该半成品资产"
                      % (path, exc))
        if ok:
            log("已回滚删除本次新建的 %s" % path)
        elif lib.does_asset_exist(path):
            log_error("回滚删除 %s 未成功，请手动删除该半成品资产" % path)


# ============================================================================
# 主流程
# ============================================================================
MANUAL_ITEMS = [
    "打开 M_LD_WaterSurface 核对材质图：GhostColor x (1 + Fresnel x "
    "SheenStrength) 接 Emissive、GhostColor 接 BaseColor、Opacity "
    "直通 Opacity；Blend=Translucent、Shading=Unlit、TwoSided 开；"
    "预览球为半透明灰绿、掠射边缘略亮；参数表有 GhostColor/"
    "Opacity/SheenStrength、无 Color（故意不建，见脚本头）",
    "确认 LDWaterVolume.h 的 WaterSurfaceMaterial 默认软引用指 "
    "/Game/Environment/Materials/M_LD_WaterSurface"
    ".M_LD_WaterSurface（落盘前已核对一致）；本脚本已串入 "
    "run_all_setup.py 第 13 步（天气材质后、"
    "主关卡前，总 16 -> 17 步），后置条件查本资产一个",
    "PIE 到河湾水域实测：浅滩/深水两带颜色与不透明度可区分、"
    "微光层在均衡档可见、流畅档/热降级静默关微光层；相机压低"
    "贴近水面与钻到水面以下水面仍可见（双面生效证据）；日志无"
    "「半透明水面材质未加载」警告（有警告说明仍在回退 ghost/"
    "实色，本材质未生效）；均衡档帧率与发烫真机复测",
    "打包前确认 M_LD_WaterSurface 进包（C++ 软引用已指向、应被"
    "收集；若缺失把 /Game/Environment/Materials 加进 Additional "
    "Asset Directories to Cook，与 ghost 材质同目录）；资产缺失"
    "时运行时回退 ghost -> 实色，不崩但双面/Fresnel 不生效",
]


def main():
    if unreal is None:
        log("干跑（无 unreal 模块）：计划在 %s 建 %s（Translucent/"
            "Unlit/双面，GhostColor+Opacity+SheenStrength 参数，"
            "Fresnel 掠射微光，规格见脚本头）；已存在资产复用不"
            "覆盖，核心 API 缺失整批中止不建资产。"
            % (MATERIAL_DIR, PARENT_NAME))
        log("LDWaterVolume 默认软引用已指向本材质、回退链保留；"
            "本脚本已串入 run_all_setup.py 第 13 步；"
            "未在编辑器实跑。")
        return {"ok": True, "done": ["干跑计划"], "failed": [],
                "manual": list(MANUAL_ITEMS)}
    done = []
    try:
        mel = preflight()
        lib = unreal.EditorAssetLibrary
        try:
            if not lib.does_directory_exist(MATERIAL_DIR):
                lib.make_directory(MATERIAL_DIR)
        except Exception as exc:
            abort("建目录 %s 失败（%s），整批中止" % (MATERIAL_DIR, exc))
        ensure_parent(mel)
        done.append(PARENT_NAME)
    except AbortBatch as exc:
        log_error("整批中止：%s" % exc)
        rollback_created()
        return {"ok": False, "done": [],
                "failed": list(_failures) or [str(exc)],
                "manual": ["按中止原因修好后重跑本脚本；本次新建资产"
                           "已回滚删除（删除失败的见日志手动删）；"
                           "修复前运行时水面回退 ghost 材质，不崩"]}
    log("=" * 60)
    log("汇总：水面母材质 %s 就位；警告 %d 条（见上）"
        % (PARENT_NAME, len(_warnings)))
    for item in MANUAL_ITEMS:
        log("手动核对：" + item)
    return {"ok": True, "done": done, "failed": [],
            "manual": list(MANUAL_ITEMS)}


if not globals().get("LD_SUPPRESS_AUTORUN"):
    main()

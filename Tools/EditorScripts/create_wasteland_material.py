# -*- coding: utf-8 -*-
"""
《最后曙光 LAST DAWN》UE5 安卓版 —— 末世化母材质 + 常用实例
============================================================

用途：落地 Docs/AssetManifest.md 第 1/4 节的母材质规格，替代
import_cc0_assets.py 里「材质压饱和只留 TODO 不自动改」的空缺：
建一个末世化母材质与五个常用材质实例，供建筑/载具/地面/枯木
等网格手动换材质槽、或新蓝图直接引用。产物（与 ghost 材质同
目录）：
    /Game/Environment/Materials/M_Wasteland_Master     母材质
    /Game/Environment/Materials/MI_Wasteland_Concrete  建筑混凝土
    /Game/Environment/Materials/MI_Wasteland_RustMetal 锈金属
    /Game/Environment/Materials/MI_Wasteland_DeadWood  枯木
    /Game/Environment/Materials/MI_Wasteland_GroundDirt 地面土
    /Game/Environment/Materials/MI_Wasteland_VehiclePaint 载具锈漆

美术口径（AssetManifest §1：灰黄低饱和、尘霾废墟锈车枯树裂地、
篝火暖光对冷灰外界，不做鲜艳网游色；锈蚀橙只作点缀）：
  BaseColor = Lerp(平色 BaseColor, 基础色贴图, UseBaseColorTexture)
              x 灰黄罩色 Tint（默认 0.72,0.68,0.58）
              -> Desaturation（Saturation 默认 0.6，即压饱和约
                 40%，落在 §1 的 30%~45% 区间）
              -> Lerp(., 脏污贴图 DirtTex x Tint,
                      DirtStrength x UseDirtTexture)
              -> Lerp(., 尘土色 DustColor, DustStrength)
  Roughness = Clamp(Roughness 参数, 0.7, 1.0)（§4 粗糙度下限 0.7
              硬钳制，实例滑杆范围同样 0.7~1.0）
  Metallic  = Metallic 参数（默认 0，锈金属/车漆实例小幅给）
  Normal    = Lerp(平法线 (0,0,1), 法线贴图 NormalTex,
                   UseNormalTexture)
  参数名 Tint 与 create_npc_blueprints.py 预留的色调参数名一致
  （Tint/BaseColorTint/BaseColor），NPC 网格材质槽换成本母材质
  实例后其色调才真正生效——换槽本身不在本脚本范围（见下）。

手机架构口径（Mobile Forward + Vulkan、默认均衡档约
1920x864~2218x1024 动态/近景 2K/阴影 2048/60 帧不烫；极致档
原生 2772x1280/主角武器 4K/阴影 4096/Lumen 实验，与本材质
无关）：不透明（BlendMode=Opaque）、Default Lit、单层、无
半透明/折射/次表面/自发光，节点只有贴图采样 x3 + Lerp/Multiply/
Desaturation/Clamp 等廉价运算；TwoSided 关（闭合网格正面足够，
双面需求另建变体）；AllowFog 保持默认开（尘霾雾效要吃雾）。
注意三张贴图采样在 Use*Texture=0 时也会执行（Lerp 只选结果
不省采样），这是换取「无贴图实例立刻能用平色」的代价；流畅
档若实测吃紧，另批做无贴图参数的精简变体，不要在本母材质上
堆 StaticSwitch 排列组合。

贴图挂载：实例默认 UseBaseColorTexture=0 显示平色（立刻可用、
不黑屏）；在实例细节面板挂上 BaseColorTex 后把
UseBaseColorTexture 改 1。锈金属/载具锈漆两个实例会尝试自动
挂已导入的 Rust009（CC0，AssetManifest §3）到 DirtTex（及
NormalTex），前提是导入时开过 INCLUDE_STANDALONE_TEXTURES；
没找到只警告并列手动项，实例照建（DirtStrength 已预置，挂上
贴图并把 UseDirtTexture 改 1 即生效）。先导入独立贴图再跑本
脚本可自动挂；实例已建好后再导入贴图的，须手动挂或删实例
重跑（幂等复用不覆盖手改，见下）。

本脚本不做的事（如实标注）：不批量改导入网格的材质槽——
514 个导入网格逐个换槽、逐件选实例是美术判断，自动全换会把
角色/武器也刷成混凝土；换槽清单见脚本末尾手动项与
AssetManifest §4。后期 PostProcess 全局饱和 0.65~0.75 + 灰黄
LUT（§1 备选路线）也不在本脚本，与母材质二选一或叠加须在
编辑器看实际画面定，不要两边都拉满。

幂等与失败口径（比 ghost 脚本更严）：资产已存在则复用不覆盖
手改，只读回校验（母材质 BlendMode/参数名、实例父级），不符
合整批中止并列手动清单（想重建请先在编辑器删掉该资产再重
跑）。核心 API（MaterialEditingLibrary 建表达式/连线/写实例
参数、工厂、枚举等）预检缺任一即整批中止、一个资产都不建；
搭建中任一核心连线/属性失败同样整批中止，并回滚删除本次新
建的资产（不留半成品冒充完成），删除失败会列出待手动删除
路径。滑杆范围/参数分组/UsedWith* 等编辑器体验项失败只警告。

用法（编辑器内）：
    exec(open(r"<工程路径>/Tools/EditorScripts/create_wasteland_material.py",
              encoding="utf-8").read())
或命令行：
    UnrealEditor-Cmd.exe LastDawn.uproject -run=pythonscript ^
        -script="Tools/EditorScripts/create_wasteland_material.py"
前置：已启用 Python Editor Script Plugin。不依赖 C++ 编译
（纯材质资产）。run_all_setup.py 第 9 步已串入本脚本。

本机无 UE 编写，只过 py_compile、无 unreal 干跑与假 unreal
桩测试，未在编辑器实跑；MaterialEditingLibrary 的表达式输入
名按 UE5 文档口径写并对拿不准的输入名逐个候选尝试、连不上
即整批中止报错，首次在编辑器跑完请按脚本末尾手动清单核对
材质图与 PIE 画面。
"""

try:
    import unreal
except ImportError:  # 本机无 UE 时允许干跑打印计划
    unreal = None

# ============================================================================
# 配置表（数值口径见脚本头；颜色为 LinearColor 线性值，与 ghost/NPC
# 脚本同约定。改预置值只影响新建实例，已存在实例复用不覆盖）
# ============================================================================
MATERIAL_DIR = "/Game/Environment/Materials"
PARENT_NAME = "M_Wasteland_Master"

# 母材质参数（名 -> 默认值）。Tint 名与 NPC 色调脚本预留名一致。
VECTOR_PARAMS = {
    "BaseColor": (0.42, 0.40, 0.36),   # 无贴图平色（灰混凝土色）
    "Tint": (0.72, 0.68, 0.58),        # 灰黄罩色（AssetManifest §1）
    "DustColor": (0.50, 0.45, 0.35),   # 尘土膜色（灰黄土）
}
SCALAR_PARAMS = {
    # 名: (默认值, 滑杆下限, 滑杆上限)
    "UseBaseColorTexture": (0.0, 0.0, 1.0),
    "Saturation": (0.6, 0.0, 1.0),     # §4 默认 0.6（压饱和约 40%）
    "UseDirtTexture": (0.0, 0.0, 1.0),
    "DirtStrength": (0.0, 0.0, 1.0),
    "DustStrength": (0.25, 0.0, 1.0),
    "Roughness": (0.85, 0.7, 1.0),     # §4 下限 0.7，图内另有 Clamp
    "Metallic": (0.0, 0.0, 1.0),
    "UseNormalTexture": (0.0, 0.0, 1.0),
}
TEXTURE_PARAMS = ("BaseColorTex", "DirtTex", "NormalTex")
ROUGHNESS_MIN = 0.7
ROUGHNESS_MAX = 1.0

# Rust009 导入落点候选（import_cc0_assets.py 独立贴图映射 +
# 文件名消毒：连字符换下划线；未消毒名作兜底候选）
_RUST_DIR = "/Game/Environment/Imported/Textures_ambientCG/Rust009_1K"
RUST_COLOR_CANDIDATES = [
    _RUST_DIR + "/Rust009_1K_JPG_Color",
    _RUST_DIR + "/Rust009_1K-JPG_Color",
]
RUST_NORMAL_CANDIDATES = [
    _RUST_DIR + "/Rust009_1K_JPG_NormalDX",
    _RUST_DIR + "/Rust009_1K-JPG_NormalDX",
]

# 五个常用实例预置：(实例名, 中文名, 向量参数, 标量参数, 是否挂 Rust009)
# 颜色全部低饱和：混凝土灰、锈橙只在锈金属作点缀、枯木灰褐、
# 地面灰黄土、车漆褪色灰绿（不做鲜艳网游色）。
INSTANCES = [
    ("MI_Wasteland_Concrete", "建筑混凝土",
     {"BaseColor": (0.40, 0.39, 0.36), "Tint": (0.78, 0.74, 0.64),
      "DustColor": (0.50, 0.45, 0.35)},
     {"Saturation": 0.55, "DustStrength": 0.30,
      "Roughness": 0.92, "Metallic": 0.0},
     False),
    ("MI_Wasteland_RustMetal", "锈金属",
     {"BaseColor": (0.32, 0.20, 0.13), "Tint": (0.80, 0.72, 0.60),
      "DustColor": (0.48, 0.42, 0.32)},
     {"Saturation": 0.65, "DirtStrength": 0.85, "DustStrength": 0.20,
      "Roughness": 0.80, "Metallic": 0.25},
     True),
    ("MI_Wasteland_DeadWood", "枯木",
     {"BaseColor": (0.30, 0.25, 0.19), "Tint": (0.74, 0.70, 0.60),
      "DustColor": (0.50, 0.45, 0.35)},
     {"Saturation": 0.50, "DustStrength": 0.35,
      "Roughness": 0.95, "Metallic": 0.0},
     False),
    ("MI_Wasteland_GroundDirt", "地面土",
     {"BaseColor": (0.38, 0.33, 0.24), "Tint": (0.76, 0.71, 0.58),
      "DustColor": (0.52, 0.46, 0.34)},
     {"Saturation": 0.55, "DustStrength": 0.45,
      "Roughness": 1.0, "Metallic": 0.0},
     False),
    ("MI_Wasteland_VehiclePaint", "载具锈漆",
     {"BaseColor": (0.28, 0.32, 0.30), "Tint": (0.78, 0.73, 0.62),
      "DustColor": (0.50, 0.45, 0.35)},
     {"Saturation": 0.50, "DirtStrength": 0.45, "DustStrength": 0.30,
      "Roughness": 0.72, "Metallic": 0.15},
     True),
]

_failures = []    # 整批中止原因（任一非空即 ok=False）
_warnings = []    # 非核心项警告（滑杆/分组/Rust009 未挂等）
_created = []     # 本次新建资产路径（失败回滚用）


class AbortBatch(Exception):
    """核心 API 缺失/连线失败：整批中止，不假成功。"""


def log(msg):
    print("[LastDawn][WastelandMat] " + msg)
    if unreal is not None:
        unreal.log("[LastDawn][WastelandMat] " + msg)


def log_warn(msg):
    _warnings.append(msg)
    print("[LastDawn][WastelandMat][WARN] " + msg)
    if unreal is not None:
        unreal.log_warning("[LastDawn][WastelandMat] " + msg)


def log_error(msg):
    print("[LastDawn][WastelandMat][ERROR] " + msg)
    if unreal is not None:
        unreal.log_error("[LastDawn][WastelandMat] " + msg)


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
    for cls in ("Material", "MaterialInstanceConstant",
                "MaterialFactoryNew", "MaterialInstanceConstantFactoryNew",
                "LinearColor"):
        need(unreal, cls, "unreal." + cls)
    mel = getattr(unreal, "MaterialEditingLibrary", None)
    for attr in ("create_material_expression", "connect_material_expressions",
                 "connect_material_property", "recompile_material",
                 "set_material_instance_vector_parameter_value",
                 "set_material_instance_scalar_parameter_value",
                 "set_material_instance_texture_parameter_value"):
        need(mel, attr, "MaterialEditingLibrary." + attr)
    for cls in ("MaterialExpressionTextureSampleParameter2D",
                "MaterialExpressionVectorParameter",
                "MaterialExpressionScalarParameter",
                "MaterialExpressionLinearInterpolate",
                "MaterialExpressionMultiply",
                "MaterialExpressionOneMinus",
                "MaterialExpressionDesaturation",
                "MaterialExpressionClamp",
                "MaterialExpressionConstant3Vector"):
        need(unreal, cls, "unreal." + cls)
    need(getattr(unreal, "BlendMode", None), "BLEND_OPAQUE",
         "BlendMode.BLEND_OPAQUE")
    need(getattr(unreal, "MaterialShadingModel", None), "MSM_DEFAULT_LIT",
         "MaterialShadingModel.MSM_DEFAULT_LIT")
    for prop in ("MP_BASE_COLOR", "MP_ROUGHNESS", "MP_METALLIC", "MP_NORMAL"):
        need(getattr(unreal, "MaterialProperty", None), prop,
             "MaterialProperty." + prop)
    for sampler in ("SAMPLERTYPE_Color", "SAMPLERTYPE_Normal"):
        need(getattr(unreal, "MaterialSamplerType", None), sampler,
             "MaterialSamplerType." + sampler)
    if missing:
        abort("核心 API 缺失（%s），整批中止、未建任何资产；"
              "请确认 UE 版本与 Python Editor Script Plugin 已启用"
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


def _connect_expr(mel, src, dst, input_candidates, ctx, output_candidates=("",)):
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
    set_prop_optional(expr, "group", "Wasteland", name)
    return expr


def _scalar_param(mel, mat, name, x, y):
    default, lo, hi = SCALAR_PARAMS[name]
    expr = _expr(mel, mat, "MaterialExpressionScalarParameter", x, y, name)
    set_prop_required(expr, "parameter_name", name, name)
    set_prop_required(expr, "default_value", default, name)
    set_prop_optional(expr, "group", "Wasteland", name)
    set_prop_optional(expr, "slider_min", lo, name)
    set_prop_optional(expr, "slider_max", hi, name)
    return expr


def _texture_param(mel, mat, name, sampler_name, x, y):
    expr = _expr(mel, mat, "MaterialExpressionTextureSampleParameter2D",
                 x, y, name)
    set_prop_required(expr, "parameter_name", name, name)
    set_prop_required(expr, "sampler_type",
                      getattr(unreal.MaterialSamplerType, sampler_name), name)
    set_prop_optional(expr, "group", "Wasteland", name)
    return expr


def _lerp(mel, mat, a, b, alpha, x, y, ctx):
    expr = _expr(mel, mat, "MaterialExpressionLinearInterpolate", x, y, ctx)
    _connect_expr(mel, a, expr, ("A",), ctx + ".A")
    _connect_expr(mel, b, expr, ("B",), ctx + ".B",
                  output_candidates=("", "RGB"))
    _connect_expr(mel, alpha, expr, ("Alpha",), ctx + ".Alpha")
    return expr


def _multiply(mel, mat, a, b, x, y, ctx):
    expr = _expr(mel, mat, "MaterialExpressionMultiply", x, y, ctx)
    _connect_expr(mel, a, expr, ("A",), ctx + ".A")
    _connect_expr(mel, b, expr, ("B",), ctx + ".B")
    return expr


def build_parent_graph(mel, mat):
    ctx = PARENT_NAME
    # --- 基础色：平色/贴图二选一 x 灰黄罩色 ---
    base_tex = _texture_param(mel, mat, "BaseColorTex",
                              "SAMPLERTYPE_Color", -1100, -300)
    base_flat = _vector_param(mel, mat, "BaseColor",
                              VECTOR_PARAMS["BaseColor"], -1100, -100)
    use_base = _scalar_param(mel, mat, "UseBaseColorTexture", -1100, 60)
    base_mix = _lerp(mel, mat, base_flat, base_tex, use_base,
                     -800, -200, "BaseColorMix")
    tint = _vector_param(mel, mat, "Tint", VECTOR_PARAMS["Tint"],
                         -800, 60)
    tinted = _multiply(mel, mat, base_mix, tint, -560, -160, "Tinted")
    # --- 压饱和：Desaturation 的 Fraction = 1 - Saturation ---
    saturation = _scalar_param(mel, mat, "Saturation", -560, 60)
    one_minus = _expr(mel, mat, "MaterialExpressionOneMinus",
                      -360, 60, "OneMinusSaturation")
    _connect_expr(mel, saturation, one_minus, ("Input", ""),
                  "OneMinusSaturation")
    desat = _expr(mel, mat, "MaterialExpressionDesaturation",
                  -320, -160, "Desaturation")
    _connect_expr(mel, tinted, desat, ("Input", ""), "Desaturation.Input")
    _connect_expr(mel, one_minus, desat, ("Fraction", "Percent"),
                  "Desaturation.Fraction")
    # --- 脏污贴图（Rust009 等）混入，强度受 UseDirtTexture 门控 ---
    dirt_tex = _texture_param(mel, mat, "DirtTex",
                              "SAMPLERTYPE_Color", -320, -420)
    dirt_tinted = _multiply(mel, mat, dirt_tex, tint, -80, -380,
                            "DirtTinted")
    dirt_strength = _scalar_param(mel, mat, "DirtStrength", -320, 220)
    use_dirt = _scalar_param(mel, mat, "UseDirtTexture", -320, 340)
    dirt_alpha = _multiply(mel, mat, dirt_strength, use_dirt,
                           -80, 260, "DirtAlpha")
    dirt_mix = _lerp(mel, mat, desat, dirt_tinted, dirt_alpha,
                     140, -220, "DirtMix")
    # --- 尘土膜：均匀混向尘土色（无遮罩，廉价；遮罩脏污靠 DirtTex）---
    dust_color = _vector_param(mel, mat, "DustColor",
                               VECTOR_PARAMS["DustColor"], 140, 40)
    dust_strength = _scalar_param(mel, mat, "DustStrength", 140, 200)
    final_color = _lerp(mel, mat, dirt_mix, dust_color, dust_strength,
                        380, -140, "DustMix")
    _connect_prop(mel, final_color, "MP_BASE_COLOR", ctx)
    # --- 粗糙度：参数 + Clamp 硬下限 0.7（AssetManifest §4）---
    roughness = _scalar_param(mel, mat, "Roughness", 140, 360)
    clamp = _expr(mel, mat, "MaterialExpressionClamp", 380, 360,
                  "RoughnessClamp")
    set_prop_required(clamp, "min_default", ROUGHNESS_MIN, "RoughnessClamp")
    set_prop_required(clamp, "max_default", ROUGHNESS_MAX, "RoughnessClamp")
    _connect_expr(mel, roughness, clamp, ("Input", ""), "RoughnessClamp")
    _connect_prop(mel, clamp, "MP_ROUGHNESS", ctx)
    # --- 金属度 ---
    metallic = _scalar_param(mel, mat, "Metallic", 380, 520)
    _connect_prop(mel, metallic, "MP_METALLIC", ctx)
    # --- 法线：平法线/贴图二选一 ---
    normal_tex = _texture_param(mel, mat, "NormalTex",
                                "SAMPLERTYPE_Normal", -1100, 520)
    flat_normal = _expr(mel, mat, "MaterialExpressionConstant3Vector",
                        -1100, 700, "FlatNormal")
    set_prop_required(flat_normal, "constant",
                      unreal.LinearColor(0.0, 0.0, 1.0, 1.0), "FlatNormal")
    use_normal = _scalar_param(mel, mat, "UseNormalTexture", -1100, 840)
    normal_mix = _lerp(mel, mat, flat_normal, normal_tex, use_normal,
                       -800, 620, "NormalMix")
    _connect_prop(mel, normal_mix, "MP_NORMAL", ctx)
    try:
        mel.recompile_material(mat)
    except Exception as exc:
        abort("%s recompile_material 异常（%s），整批中止" % (ctx, exc))


def apply_parent_settings(mat):
    set_prop_required(mat, "blend_mode",
                      unreal.BlendMode.BLEND_OPAQUE, PARENT_NAME)
    set_prop_required(mat, "shading_model",
                      unreal.MaterialShadingModel.MSM_DEFAULT_LIT,
                      PARENT_NAME)
    set_prop_required(mat, "two_sided", False, PARENT_NAME)
    # AllowFog 不动（默认开，尘霾雾效）；UsedWith* 为体验项，
    # 缺失时首次用到骨骼网格编辑器会提示补编译，手动勾选即可。
    for prop in ("used_with_static_mesh", "used_with_skeletal_mesh",
                 "used_with_landscape"):
        set_prop_optional(mat, prop, True, PARENT_NAME)


def verify_existing_parent(mel, mat):
    """复用前读回校验；不符整批中止（不覆盖手改）。"""
    blend = str(get_prop(mat, "blend_mode", "读不到"))
    if "OPAQUE" not in blend.upper():
        abort("%s 已存在但 BlendMode 读回为 %s（期望 Opaque），整批"
              "中止；确认是手改还是误建，删掉该资产重跑可重建"
              % (PARENT_NAME, blend))
    checks = (("get_vector_parameter_names", VECTOR_PARAMS),
              ("get_scalar_parameter_names", SCALAR_PARAMS))
    for getter, expected in checks:
        fn = getattr(mel, getter, None)
        if fn is None:
            abort("%s 已存在但 %s 不可用、无法校验参数，整批中止"
                  "（不盲目复用）；请在编辑器手动核对参数 %s"
                  % (PARENT_NAME, getter, sorted(expected)))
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
    fn = getattr(mel, "get_texture_parameter_names", None)
    if fn is None:
        log_warn("%s get_texture_parameter_names 不可用，贴图参数 %s "
                 "待编辑器手动确认" % (PARENT_NAME, TEXTURE_PARAMS))
    else:
        try:
            names = [str(n) for n in fn(mat)]
            missing = [n for n in TEXTURE_PARAMS if n not in names]
            if missing:
                abort("%s 已存在但缺贴图参数 %s（现有 %s），整批中止；"
                      "删掉该资产重跑可重建" % (PARENT_NAME, missing, names))
        except AbortBatch:
            raise
        except Exception as exc:
            log_warn("%s 贴图参数校验异常（%s），待编辑器手动确认"
                     % (PARENT_NAME, exc))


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


# ============================================================================
# 五个常用实例
# ============================================================================
def find_first_asset(candidates):
    lib = unreal.EditorAssetLibrary
    for path in candidates:
        if lib.does_asset_exist(path):
            asset = lib.load_asset(path)
            if asset is not None:
                return path, asset
    return None, None


def ensure_instance(mel, parent, spec, rust_color, rust_normal):
    name, label, vectors, scalars, want_rust = spec
    path = MATERIAL_DIR + "/" + name
    lib = unreal.EditorAssetLibrary
    if lib.does_asset_exist(path):
        mic = lib.load_asset(path)
        if mic is None:
            abort("材质实例存在但加载失败：%s，整批中止" % path)
        log("材质实例已存在，复用不覆盖手改：%s（%s）" % (path, label))
        cur_parent = get_prop(mic, "parent")
        if cur_parent is not None and cur_parent != parent:
            abort("%s 父级不是 %s（读回 %s），整批中止；确认手改"
                  "意图或删掉该实例重跑" % (name, PARENT_NAME, cur_parent))
        return mic
    tools = unreal.AssetToolsHelpers.get_asset_tools()
    mic = tools.create_asset(
        name, MATERIAL_DIR, unreal.MaterialInstanceConstant,
        unreal.MaterialInstanceConstantFactoryNew())
    if mic is None:
        abort("创建材质实例失败：%s，整批中止" % path)
    _created.append(path)
    set_prop_required(mic, "parent", parent, name)
    for param, rgb in vectors.items():
        try:
            mel.set_material_instance_vector_parameter_value(
                mic, param, unreal.LinearColor(rgb[0], rgb[1], rgb[2], 1.0))
        except Exception as exc:
            abort("%s 写向量参数 %s 失败（%s），整批中止" % (name, param, exc))
    scalars = dict(scalars)
    textures = {}
    if want_rust:
        if rust_color is not None:
            textures["DirtTex"] = rust_color
            scalars["UseDirtTexture"] = 1.0
        else:
            log_warn("%s（%s）未找到已导入 Rust009 颜色贴图（候选 %s），"
                     "DirtStrength 已预置但 UseDirtTexture 保持 0；"
                     "导入独立贴图后手动挂 DirtTex 并改 1，或删实例"
                     "重跑本脚本自动挂" % (name, label, RUST_COLOR_CANDIDATES))
        if rust_normal is not None:
            textures["NormalTex"] = rust_normal
            scalars["UseNormalTexture"] = 1.0
    for param, value in scalars.items():
        try:
            mel.set_material_instance_scalar_parameter_value(
                mic, param, float(value))
        except Exception as exc:
            abort("%s 写标量参数 %s 失败（%s），整批中止" % (name, param, exc))
    for param, texture in textures.items():
        try:
            mel.set_material_instance_texture_parameter_value(
                mic, param, texture)
        except Exception as exc:
            abort("%s 挂贴图参数 %s 失败（%s），整批中止" % (name, param, exc))
        log("%s 已挂 %s（Rust009）" % (name, param))
    update = getattr(mel, "update_material_instance", None)
    if update is not None:
        try:
            update(mic)
        except Exception:
            pass  # 部分版本无此 API，保存时亦会更新
    save_asset(mic, path)
    log("已建实例 %s（%s）" % (name, label))
    return mic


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
    "打开 M_Wasteland_Master 核对材质图：BaseColor 平色/贴图 Lerp "
    "x Tint -> Desaturation -> DirtMix -> DustMix 接 BaseColor，"
    "Roughness 经 Clamp(0.7,1.0)，Blend=Opaque、Default Lit、"
    "TwoSided 关；预览球为低饱和灰黄、不鲜艳",
    "五个 MI 父级均为 M_Wasteland_Master，平色分别为混凝土灰/"
    "锈橙褐/枯木灰褐/地面灰黄土/褪色灰绿车漆；锈金属与载具锈漆"
    "若未自动挂 Rust009，按日志手动挂 DirtTex/NormalTex 并把 "
    "UseDirtTexture/UseNormalTexture 改 1",
    "把导入网格的材质槽逐件换成对应 MI（建筑->Concrete、废车/"
    "集装箱->RustMetal 或 VehiclePaint、枯树->DeadWood、地面/"
    "裂街->GroundDirt），角色/武器不要全刷；换槽未自动做，"
    "换完 PIE 看末世灰黄是否成立、篝火暖光对冷灰外界是否分明",
    "给实例挂 BaseColorTex 时同步把 UseBaseColorTexture 改 1；"
    "贴图上限近景 2K、主角/武器 4K 只极致档（AssetManifest §4），"
    "ASTC 靠打包 -cookflavor=ASTC",
    "打包前确认母材质+五实例进包（被网格引用即自动收集；若尚无"
    "网格引用，把 /Game/Environment/Materials 加进 Additional "
    "Asset Directories to Cook）",
]


def main():
    if unreal is None:
        log("干跑（无 unreal 模块）：计划在 %s 建 %s（Opaque/Default "
            "Lit 单层，BaseColor/Tint/Saturation/Dust/Roughness 等"
            "参数，规格见脚本头）与五实例 %s；已存在资产复用不覆盖，"
            "核心 API 缺失整批中止不建资产。"
            % (MATERIAL_DIR, PARENT_NAME,
               [spec[0] for spec in INSTANCES]))
        log("本脚本不自动换导入网格材质槽，换槽为手动项；"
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
        parent = ensure_parent(mel)
        done.append(PARENT_NAME)
        rust_color_path, rust_color = find_first_asset(RUST_COLOR_CANDIDATES)
        rust_normal_path, rust_normal = find_first_asset(
            RUST_NORMAL_CANDIDATES)
        if rust_color is not None:
            log("找到 Rust009 颜色贴图：%s" % rust_color_path)
        if rust_normal is not None:
            log("找到 Rust009 法线贴图：%s" % rust_normal_path)
        for spec in INSTANCES:
            ensure_instance(mel, parent, spec, rust_color, rust_normal)
            done.append(spec[0])
    except AbortBatch as exc:
        log_error("整批中止：%s" % exc)
        rollback_created()
        return {"ok": False, "done": [],
                "failed": list(_failures) or [str(exc)],
                "manual": ["按中止原因修好后重跑本脚本；本次新建资产"
                           "已回滚删除（删除失败的见日志手动删）"]}
    log("=" * 60)
    log("汇总：母材质 %s + 实例 %d 个就位；警告 %d 条（见上）"
        % (PARENT_NAME, len(INSTANCES), len(_warnings)))
    for item in MANUAL_ITEMS:
        log("手动核对：" + item)
    return {"ok": True, "done": done, "failed": [],
            "manual": list(MANUAL_ITEMS)}


if not globals().get("LD_SUPPRESS_AUTORUN"):
    main()

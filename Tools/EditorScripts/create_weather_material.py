# -*- coding: utf-8 -*-
"""
《最后曙光 LAST DAWN》UE5 安卓版 —— 天气粒子母材质（雨丝/尘线贴图参数）
====================================================================

用途：给 ALDWeatherVisuals（Source/LastDawn/World/LDWeatherVisuals.*）
的雨丝/尘粒 InstancedStaticMesh 建专用半透明母材质。此前代码复用
建造 ghost 的 M_LD_GhostPreview（无贴图参数，Kenney CC0 粒子贴图
雨 trace_01 / 尘 smoke_05 不生效，粒子只是半透明色拉长 Cube）；
集成批已把 LDWeatherVisuals 默认父材质改指本材质、并串入
run_all_setup.py 第 12 步（ghost 后、水面材质前，总 17 步）。本脚本产物：
    /Game/VFX/Materials/M_Weather_Particle        天气粒子母材质
    /Game/VFX/Materials/T_LD_WeatherSoftDot       程序化软边贴图
                                                  （母材质贴图参数的
                                                  默认值，见下）

与 C++ 的参数对齐（逐字核对 LDWeatherVisuals.cpp
EnsureParticleAssets，改名请两边同步）：
  - VectorParameter「GhostColor」：代码 SetVectorParameterValue
    写雨色 (0.62,0.70,0.78) / 尘色 (0.58,0.48,0.33)。名字沿用
    ghost 的 GhostColor 而不是 BaseColor，就是为了代码零改动
    即可从 ghost 母材质切过来；本材质里它就是基础色。
  - ScalarParameter「Opacity」：代码写雨 0.34 / 尘 0.20。
  - TextureParameter「ParticleTexture」：代码对 ParticleTexture /
    BaseColorTexture / DiffuseTexture 三个名字写同一张贴图，
    本材质只建 ParticleTexture 一个（另两个写入无同名参数，
    MID 侧无副作用），雨/尘共用一个参数槽、各自 MID 填各自
    的 Kenney 贴图。
  - 额外 VectorParameter「Tint」默认纯白 (1,1,1)，代码不写，
    仅供美术在实例/母材质上整体罩色微调，不影响运行时。
  - 代码没有 Fade/距离淡出参数，本材质不建（粒子盒半径 18m
    跟随玩家，距离淡出收益小；近相机穿帮靠软边贴图 alpha
    缓解，真机若明显再单独立项，不要先堆节点）。

贴图缺失回退（不下载外部素材）：脚本内程序化生成一张 128x128
软边圆点 TGA（白 RGB + 径向平滑 alpha）导入为
T_LD_WeatherSoftDot，并设为 ParticleTexture 参数的默认贴图。
运行时 Kenney 贴图未导入/未打包时，代码 LoadSynchronous 拿到
空指针就不写参数，MID 自动用默认软边贴图——粒子是软边色块
而不是棋盘格/黑块，也不报错；Kenney 贴图就位后代码写入即
覆盖默认贴图。生成/导入失败则整批中止报错（见下），不建一张
默认贴图缺失的母材质冒充完成。

材质图（手机架构：Mobile Forward + Vulkan、默认均衡档约
1920x864~2218x1024 动态/近景 2K/阴影 2048/60 帧不烫）：
  Emissive  = GhostColor x Tint x ParticleTexture.RGB
  BaseColor = 同上（兜底：ShadingModel 万一不是 Unlit 也不全黑，
              同 ghost 材质口径）
  Opacity   = Opacity 参数 x ParticleTexture.A
  BlendMode = Translucent，ShadingModel = Unlit（不吃光照、
  不接收阴影；组件侧已关 CastShadow），TwoSided = True
  （粒子盒包着玩家、雨丝会贴脸穿过相机，单面会在近处整片
  消失；实例屏幕占比小，双面片元代价可控）。折射/深度淡出
  不接（手机上贵且无必要）。粒子预算由 C++ 封顶（均衡档雨
  320/尘 200，流畅减半、热降级静默减量），本材质单次采样
  + 两次乘法，均衡档开销主要在半透明 overdraw 而非节点。

集成状态（已接通）：LDWeatherVisuals.h 的 ParticleParentMaterial
默认软引用已改指 /Game/VFX/Materials/M_Weather_Particle
.M_Weather_Particle（ghost 材质本身不动，建造预览还在用）；
run_all_setup.py 已串入本脚本为第 12 步（ghost 后、主关卡前，
总 17 步）。本脚本不依赖关卡，只依赖 Python 插件，Kenney
贴图在不在都能跑。

幂等与失败口径（同 create_wasteland_material.py 的严口径）：
资产已存在则复用不覆盖手改，只读回校验 BlendMode/参数名，
不符合整批中止（想重建请先在编辑器删掉该资产再重跑）。
核心 API 预检缺任一即整批中止、一个资产都不建；搭建中任一
核心连线/属性失败同样整批中止，并回滚删除本次新建资产
（不留半成品冒充完成），删除失败会列出待手动删除路径。
滑杆范围/参数分组/UsedWith* 等编辑器体验项失败只警告。

用法（编辑器内）：
    exec(open(r"<工程路径>/Tools/EditorScripts/create_weather_material.py",
              encoding="utf-8").read())
或命令行：
    UnrealEditor-Cmd.exe LastDawn.uproject -run=pythonscript ^
        -script="Tools/EditorScripts/create_weather_material.py"
前置：已启用 Python Editor Script Plugin。不依赖 C++ 编译
（纯材质/贴图资产），但粒子吃贴图要 C++ 已编译（默认路径
已改指本材质，见上），并 PIE 实测。

本机无 UE 编写，只过 py_compile 与无 unreal 干跑，未在编辑器
实跑；MaterialEditingLibrary 的表达式连接/参数读写、贴图
导入 API 按 UE5 文档口径与本工程 import_cc0_assets.py 的
AssetImportTask 用法写并逐项容错，首次在编辑器跑完请按脚本
末尾手动清单核对材质图与 PIE 雨/尘效果。
"""

import math
import os
import struct
import tempfile

try:
    import unreal
except ImportError:  # 本机无 UE 时允许干跑打印计划
    unreal = None

# ============================================================================
# 配置表（参数名与 LDWeatherVisuals.cpp 逐字对齐，见脚本头）
# ============================================================================
MATERIAL_DIR = "/Game/VFX/Materials"
PARENT_NAME = "M_Weather_Particle"
TEXTURE_NAME = "T_LD_WeatherSoftDot"
TEXTURE_SIZE = 128

COLOR_PARAM = "GhostColor"        # VectorParameter，代码写雨/尘色
TINT_PARAM = "Tint"               # VectorParameter，代码不写，默认纯白
OPACITY_PARAM = "Opacity"         # ScalarParameter，代码写 0.34/0.20
TEXTURE_PARAM = "ParticleTexture"  # TextureParameter，代码写 Kenney 贴图

# LinearColor 线性值：默认值取雨色/雨不透明度（与 C++ RainColor/
# RainOpacity 一致），MID 创建后即被代码覆盖，默认值只影响
# 编辑器预览与代码未写参数时的兜底。
DEFAULT_COLOR = (0.62, 0.70, 0.78)
DEFAULT_TINT = (1.0, 1.0, 1.0)
DEFAULT_OPACITY = 0.34

_failures = []    # 整批中止原因（任一非空即 ok=False）
_warnings = []    # 非核心项警告（滑杆/分组/UsedWith* 等）
_created = []     # 本次新建资产路径（失败回滚用）


class AbortBatch(Exception):
    """核心 API 缺失/连线失败：整批中止，不假成功。"""


def log(msg):
    print("[LastDawn][WeatherMat] " + msg)
    if unreal is not None:
        unreal.log("[LastDawn][WeatherMat] " + msg)


def log_warn(msg):
    _warnings.append(msg)
    print("[LastDawn][WeatherMat][WARN] " + msg)
    if unreal is not None:
        unreal.log_warning("[LastDawn][WeatherMat] " + msg)


def log_error(msg):
    print("[LastDawn][WeatherMat][ERROR] " + msg)
    if unreal is not None:
        unreal.log_error("[LastDawn][WeatherMat] " + msg)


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
    for cls in ("Material", "MaterialFactoryNew", "LinearColor",
                "AssetImportTask"):
        need(unreal, cls, "unreal." + cls)
    mel = getattr(unreal, "MaterialEditingLibrary", None)
    for attr in ("create_material_expression",
                 "connect_material_expressions",
                 "connect_material_property", "recompile_material"):
        need(mel, attr, "MaterialEditingLibrary." + attr)
    for cls in ("MaterialExpressionTextureSampleParameter2D",
                "MaterialExpressionVectorParameter",
                "MaterialExpressionScalarParameter",
                "MaterialExpressionMultiply"):
        need(unreal, cls, "unreal." + cls)
    need(getattr(unreal, "BlendMode", None), "BLEND_TRANSLUCENT",
         "BlendMode.BLEND_TRANSLUCENT")
    need(getattr(unreal, "MaterialShadingModel", None), "MSM_UNLIT",
         "MaterialShadingModel.MSM_UNLIT")
    for prop in ("MP_EMISSIVE_COLOR", "MP_BASE_COLOR", "MP_OPACITY"):
        need(getattr(unreal, "MaterialProperty", None), prop,
             "MaterialProperty." + prop)
    need(getattr(unreal, "MaterialSamplerType", None), "SAMPLERTYPE_Color",
         "MaterialSamplerType.SAMPLERTYPE_Color")
    if missing:
        abort("核心 API 缺失（%s），整批中止、未建任何资产；"
              "请确认 UE 版本与 Python Editor Script Plugin 已启用"
              % "、".join(missing))
    return mel


# ============================================================================
# 程序化软边贴图：白 RGB + 径向平滑 alpha 的 TGA，导入为默认贴图
# ============================================================================
def _soft_dot_tga_bytes(size):
    """未压缩 32 位 TGA（BGRA，左上原点）：alpha 中心 1、边缘 0
    平滑衰减，贴在拉长 Cube 任一面上都是软边色块，不露硬边。"""
    header = struct.pack(
        "<BBBHHBHHHHBB",
        0,        # ID 长度
        0,        # 无色表
        2,        # 未压缩真彩
        0, 0, 0,  # 色表起点/长度/位深
        0, 0,     # 图像原点
        size, size,
        32,       # 位深（含 alpha）
        0x28,     # 左上原点 + 8 位 alpha
    )
    pixels = bytearray()
    half = size / 2.0
    for y in range(size):
        dy = (y + 0.5 - half) / half
        for x in range(size):
            dx = (x + 0.5 - half) / half
            r = math.sqrt(dx * dx + dy * dy)
            # smoothstep 衰减：r>=1 全透，中心全实，中间平滑
            t = max(0.0, min(1.0, 1.0 - r))
            alpha = t * t * (3.0 - 2.0 * t)
            pixels += bytes((255, 255, 255, int(round(alpha * 255))))
    return header + bytes(pixels)


def _temp_tga_path():
    """TGA 临时落点：优先工程 Saved 目录，拿不到退系统临时目录。"""
    base = None
    paths = getattr(unreal, "Paths", None)
    getter = getattr(paths, "project_saved_dir", None) if paths else None
    if getter is not None:
        try:
            base = getter()
        except Exception:
            base = None
    if not base:
        base = tempfile.gettempdir()
    return os.path.join(base, TEXTURE_NAME + ".tga")


def ensure_soft_dot_texture():
    """建/取默认软边贴图；已存在复用不覆盖。返回 Texture2D，
    失败整批中止（无默认贴图的母材质不冒充完成，见脚本头）。"""
    path = MATERIAL_DIR + "/" + TEXTURE_NAME
    lib = unreal.EditorAssetLibrary
    if lib.does_asset_exist(path):
        tex = lib.load_asset(path)
        if tex is None:
            abort("默认贴图存在但加载失败：%s，整批中止" % path)
        log("默认贴图已存在，复用不覆盖手改：%s" % path)
        return tex
    tga_path = _temp_tga_path()
    try:
        parent_dir = os.path.dirname(tga_path)
        if parent_dir and not os.path.isdir(parent_dir):
            os.makedirs(parent_dir)
        with open(tga_path, "wb") as fh:
            fh.write(_soft_dot_tga_bytes(TEXTURE_SIZE))
    except Exception as exc:
        abort("写程序化贴图 TGA 失败（%s：%s），整批中止"
              % (tga_path, exc))
    task = unreal.AssetImportTask()
    set_prop_required(task, "filename", tga_path, "AssetImportTask")
    set_prop_required(task, "destination_path", MATERIAL_DIR,
                      "AssetImportTask")
    set_prop_required(task, "destination_name", TEXTURE_NAME,
                      "AssetImportTask")
    set_prop_required(task, "replace_existing", False, "AssetImportTask")
    set_prop_required(task, "automated", True, "AssetImportTask")
    set_prop_required(task, "save", True, "AssetImportTask")
    tools = unreal.AssetToolsHelpers.get_asset_tools()
    try:
        tools.import_asset_tasks([task])
    except Exception as exc:
        abort("导入默认贴图异常（%s），整批中止" % exc)
    if not lib.does_asset_exist(path):
        abort("导入默认贴图后资产不存在：%s（源 %s），整批中止；"
              "请确认 TGA 导入管线可用后重跑" % (path, tga_path))
    _created.append(path)
    tex = lib.load_asset(path)
    if tex is None:
        abort("默认贴图导入后加载失败：%s，整批中止" % path)
    # 颜色贴图口径：sRGB 开、默认压缩（ASTC 靠打包 -cookflavor，
    # 同 import_cc0_assets.py）；属性名拿不准，失败只警告。
    set_prop_optional(tex, "srgb", True, TEXTURE_NAME)
    comp = getattr(unreal, "TextureCompressionSettings", None)
    tc_default = getattr(comp, "TC_DEFAULT", None) if comp else None
    if tc_default is not None:
        set_prop_optional(tex, "compression_settings", tc_default,
                          TEXTURE_NAME)
    try:
        lib.save_loaded_asset(tex)
    except Exception as exc:
        abort("保存默认贴图 %s 失败（%s），整批中止" % (path, exc))
    log("已生成并导入默认软边贴图 %s（%dx%d 程序化 TGA）"
        % (path, TEXTURE_SIZE, TEXTURE_SIZE))
    return tex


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
    set_prop_optional(expr, "group", "Weather", name)
    return expr


def _multiply(mel, mat, a, b, x, y, ctx,
              a_outputs=("",), b_outputs=("",)):
    expr = _expr(mel, mat, "MaterialExpressionMultiply", x, y, ctx)
    _connect_expr(mel, a, expr, ("A",), ctx + ".A",
                  output_candidates=a_outputs)
    _connect_expr(mel, b, expr, ("B",), ctx + ".B",
                  output_candidates=b_outputs)
    return expr


def build_parent_graph(mel, mat, default_texture):
    ctx = PARENT_NAME
    # --- 颜色：GhostColor（代码写）x Tint（美术罩色）x 贴图 RGB ---
    color = _vector_param(mel, mat, COLOR_PARAM, DEFAULT_COLOR, -800, -220)
    tint = _vector_param(mel, mat, TINT_PARAM, DEFAULT_TINT, -800, -40)
    tex = _expr(mel, mat, "MaterialExpressionTextureSampleParameter2D",
                -800, 160, TEXTURE_PARAM)
    set_prop_required(tex, "parameter_name", TEXTURE_PARAM, TEXTURE_PARAM)
    set_prop_required(tex, "sampler_type",
                      unreal.MaterialSamplerType.SAMPLERTYPE_Color,
                      TEXTURE_PARAM)
    # 默认贴图 = 程序化软边图：Kenney 贴图缺失时 MID 不写参数
    # 也吃软边 alpha 回退，不报错、不棋盘格（见脚本头）
    set_prop_required(tex, "texture", default_texture, TEXTURE_PARAM)
    set_prop_optional(tex, "group", "Weather", TEXTURE_PARAM)
    tinted = _multiply(mel, mat, color, tint, -520, -140, "ColorTint")
    final_color = _multiply(mel, mat, tinted, tex, -260, -60,
                            "ColorTexture", b_outputs=("RGB", ""))
    _connect_prop(mel, final_color, "MP_EMISSIVE_COLOR", ctx)
    _connect_prop(mel, final_color, "MP_BASE_COLOR", ctx)  # 非 Unlit 兜底
    # --- 不透明度：Opacity 参数（代码写）x 贴图 alpha（软边）---
    opacity = _expr(mel, mat, "MaterialExpressionScalarParameter",
                    -520, 220, OPACITY_PARAM)
    set_prop_required(opacity, "parameter_name", OPACITY_PARAM,
                      OPACITY_PARAM)
    set_prop_required(opacity, "default_value", DEFAULT_OPACITY,
                      OPACITY_PARAM)
    set_prop_optional(opacity, "group", "Weather", OPACITY_PARAM)
    set_prop_optional(opacity, "slider_min", 0.0, OPACITY_PARAM)
    set_prop_optional(opacity, "slider_max", 1.0, OPACITY_PARAM)
    final_opacity = _multiply(mel, mat, opacity, tex, -260, 220,
                              "OpacityTexture", b_outputs=("A",))
    _connect_prop(mel, final_opacity, "MP_OPACITY", ctx)
    try:
        mel.recompile_material(mat)
    except Exception as exc:
        abort("%s recompile_material 异常（%s），整批中止" % (ctx, exc))


def apply_parent_settings(mat):
    set_prop_required(mat, "blend_mode",
                      unreal.BlendMode.BLEND_TRANSLUCENT, PARENT_NAME)
    set_prop_required(mat, "shading_model",
                      unreal.MaterialShadingModel.MSM_UNLIT, PARENT_NAME)
    # 双面：粒子盒包着玩家，雨丝贴脸穿相机时单面会整片消失
    set_prop_required(mat, "two_sided", True, PARENT_NAME)
    # 以下为可选预算项：属性名随引擎版本可能不同，失败只警告。
    # allow_fog 保持开（尘暴里粒子要吃雾与场景融为一体，盒半径
    # 18m 内雾影响小但不该与雾墙脱节）；Translucent 默认不写
    # 深度，另尝试关 AllowCustomDepthWrites 防误开。
    for prop, val in (("allow_custom_depth_writes", False),
                      ("cast_dynamic_shadow_as_masked", False),
                      ("allow_fog", True),
                      ("enable_responsive_aa", False),
                      ("used_with_static_mesh", True),
                      ("used_with_instanced_static_meshes", True)):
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
                 "也能半透明但吃光照/阴影，手机预算建议改 Unlit"
                 % (PARENT_NAME, shading))
    two_sided = get_prop(mat, "two_sided")
    if two_sided is False:
        log_warn("%s TwoSided 读回为 False（期望 True），雨丝贴脸"
                 "穿相机时可能整片消失" % PARENT_NAME)
    checks = (("get_vector_parameter_names", (COLOR_PARAM, TINT_PARAM)),
              ("get_scalar_parameter_names", (OPACITY_PARAM,)),
              ("get_texture_parameter_names", (TEXTURE_PARAM,)))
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


def ensure_parent(mel, default_texture):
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
    build_parent_graph(mel, mat, default_texture)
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
    "打开 M_Weather_Particle 核对材质图：GhostColor x Tint x "
    "ParticleTexture.RGB 接 Emissive+BaseColor，Opacity x "
    "ParticleTexture.A 接 Opacity；Blend=Translucent、"
    "Shading=Unlit、TwoSided 开；ParticleTexture 默认贴图为 "
    "T_LD_WeatherSoftDot，预览球为软边半透明色块",
    "确认 LDWeatherVisuals.h 的 ParticleParentMaterial 默认"
    "软引用指 /Game/VFX/Materials/M_Weather_Particle"
    ".M_Weather_Particle（集成批已改指）；本脚本已串入 "
    "run_all_setup.py 第 12 步（总 17 步），单独跑时核对一致",
    "PIE 切雨/沙尘暴天气实测：雨丝/尘线带软边（Kenney 贴图"
    "已导入时应吃 trace_01/smoke_05 纹理，未导入时是软边"
    "色块、不报错不棋盘格）；进屋粒子隐藏、雾照常；均衡档"
    "雨 320/尘 200 实例下帧率与发烫真机复测",
    "打包前确认 M_Weather_Particle + T_LD_WeatherSoftDot 进包"
    "（C++ 软引用已改指、应被收集；若缺失把 /Game/VFX/Materials "
    "加进 Additional Asset Directories to Cook）；Kenney 贴图"
    "靠其自身软引用收集，缺了只是回退软边图",
]


def main():
    if unreal is None:
        log("干跑（无 unreal 模块）：计划在 %s 建 %s（Translucent/"
            "Unlit/双面，GhostColor+Tint+Opacity+ParticleTexture "
            "参数，规格见脚本头）与程序化软边贴图 %s（%dx%d，作 "
            "ParticleTexture 默认值）；已存在资产复用不覆盖，"
            "核心 API 缺失整批中止不建资产。"
            % (MATERIAL_DIR, PARENT_NAME, TEXTURE_NAME,
               TEXTURE_SIZE, TEXTURE_SIZE))
        log("LDWeatherVisuals 默认材质已改指本材质、本脚本已串入 "
            "run_all_setup.py 第 12 步；未在编辑器实跑。")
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
        default_texture = ensure_soft_dot_texture()
        done.append(TEXTURE_NAME)
        ensure_parent(mel, default_texture)
        done.append(PARENT_NAME)
    except AbortBatch as exc:
        log_error("整批中止：%s" % exc)
        rollback_created()
        return {"ok": False, "done": [],
                "failed": list(_failures) or [str(exc)],
                "manual": ["按中止原因修好后重跑本脚本；本次新建资产"
                           "已回滚删除（删除失败的见日志手动删）"]}
    log("=" * 60)
    log("汇总：天气母材质 %s + 默认软边贴图 %s 就位；警告 %d 条（见上）"
        % (PARENT_NAME, TEXTURE_NAME, len(_warnings)))
    for item in MANUAL_ITEMS:
        log("手动核对：" + item)
    return {"ok": True, "done": done, "failed": [],
            "manual": list(MANUAL_ITEMS)}


if not globals().get("LD_SUPPRESS_AUTORUN"):
    main()

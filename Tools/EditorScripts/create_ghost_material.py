# -*- coding: utf-8 -*-
"""
《最后曙光 LAST DAWN》UE5 安卓版 —— 建造 ghost 真半透明材质
============================================================

用途：给 ULDBuildingComponent 的放置预览（ghost）建正式的
Translucent 父材质，替代运行时回退的引擎 BasicShapeMaterial
（不透明，颜色 alpha 不生效，预览是实色）。产物：
    /Game/Environment/Materials/M_LD_GhostPreview      父材质
    /Game/Environment/Materials/MI_LD_GhostValid       合法实例（苔绿）
    /Game/Environment/Materials/MI_LD_GhostInvalid     非法实例（锈红）

父材质口径（手机架构：Mobile Forward + Vulkan、默认均衡档
1920x864~2218x1024 动态/近景 2K/阴影 2048/60 帧不烫）：
  - BlendMode = Translucent，ShadingModel = Unlit：不吃光照、
    不接收阴影，ghost 组件侧已关 CastShadow（LDBuildPiece::
    SetPreviewAppearance），默认档零阴影开销。
  - 只有两个参数、无贴图：VectorParameter「GhostColor」接
    Emissive + BaseColor（BaseColor 是兜底：万一 ShadingModel
    没设成 Unlit 也不至于全黑），ScalarParameter「Opacity」
    接 Opacity。折射输入不接（手机上折射贵且无必要）。
  - TwoSided 关（占位盒/构件网格是闭合体，正面足够，省一倍
    片元）；Translucent 材质默认不写深度（DepthWrite 关），
    本脚本另尝试关 AllowCustomDepthWrites 防误开。
  - 颜色是低饱和末世色板（LinearColor 线性值）：合法苔绿
    (0.10, 0.35, 0.14)、非法锈红 (0.45, 0.10, 0.07)，不要
    鲜艳网游绿红；Opacity 默认 0.45。C++ 运行时
    ULDBuildingComponent::SetGhostValidColor 用同一组数值
    动态改色，改色请两边同步（或只改 C++，实例仅作初始值/
    设计师手动引用/父材质缺失时的回退父级）。

运行时加载顺序（C++ 已实现，本脚本只负责把资产建出来）：
  M_LD_GhostPreview（软引用）-> MI_LD_GhostValid（软引用，
  作 MID 父级）-> 引擎 BasicShapeMaterial 实色回退。
  资产没建/没打包进包时游戏照常跑，只是预览不透明。

幂等：资产已存在则复用、不覆盖手改——只读回校验
BlendMode/ShadingModel/参数名/实例父级，不符合时打警告并
列手动清单（想重建请先在编辑器删掉该资产再重跑本脚本）。
新建资产时表达式/属性逐项 try/except，失败项汇总打印，
不假装成功。

用法（编辑器内）：
    exec(open(r"<工程路径>/Tools/EditorScripts/create_ghost_material.py",
              encoding="utf-8").read())
或命令行：
    UnrealEditor-Cmd.exe LastDawn.uproject -run=pythonscript ^
        -script="Tools/EditorScripts/create_ghost_material.py"
前置：已启用 Python Editor Script Plugin。不依赖 C++ 编译
（纯材质资产），但预览要生效需 C++ 已编译且 PIE 实测。

本机无 UE 编写，只过 py_compile 与无 unreal 干跑（打印计划），
未在编辑器实跑；MaterialEditingLibrary 的表达式连接/参数
读写 API 按 UE5 文档口径写并逐项容错，首次在编辑器跑完
请按脚本末尾手动清单核对材质图与 PIE 半透明效果。
"""

try:
    import unreal
except ImportError:  # 本机无 UE 时允许干跑打印计划
    unreal = None

# ============================================================================
# 配置表（与 C++ LDBuildingComponent.cpp 的 ghost 颜色保持一致）
# ============================================================================
MATERIAL_DIR = "/Game/Environment/Materials"
PARENT_NAME = "M_LD_GhostPreview"
VALID_NAME = "MI_LD_GhostValid"
INVALID_NAME = "MI_LD_GhostInvalid"
COLOR_PARAM = "GhostColor"   # VectorParameter
OPACITY_PARAM = "Opacity"    # ScalarParameter
OPACITY = 0.45
# LinearColor 线性值，低饱和：苔绿 / 锈红（末世灰黄底上可辨，
# 不用鲜艳网游绿红）。合法/非法另有 UI 文字原因，不只靠颜色。
VALID_COLOR = (0.10, 0.35, 0.14)
INVALID_COLOR = (0.45, 0.10, 0.07)

_failures = []   # 本次运行失败/待手动确认项，末尾汇总


def log(msg):
    print("[LastDawn][GhostMat] " + msg)
    if unreal is not None:
        unreal.log("[LastDawn][GhostMat] " + msg)


def log_warn(msg):
    print("[LastDawn][GhostMat][WARN] " + msg)
    if unreal is not None:
        unreal.log_warning("[LastDawn][GhostMat] " + msg)


def log_error(msg):
    print("[LastDawn][GhostMat][ERROR] " + msg)
    if unreal is not None:
        unreal.log_error("[LastDawn][GhostMat] " + msg)


def fail(msg):
    """记一条失败/待手动项并打警告，末尾汇总成手动清单。"""
    _failures.append(msg)
    log_warn(msg)


def set_prop(obj, name, value, ctx=""):
    """set_editor_property 容错版；成功 True，失败记手动清单。"""
    try:
        obj.set_editor_property(name, value)
        return True
    except Exception as exc:
        fail("%s 设置属性 %s 失败（%s），请在编辑器手动核对"
             % (ctx or repr(obj), name, exc))
        return False


def get_prop(obj, name, default=None):
    try:
        return obj.get_editor_property(name)
    except Exception:
        return default


def ensure_directory(path):
    lib = unreal.EditorAssetLibrary
    try:
        if not lib.does_directory_exist(path):
            lib.make_directory(path)
    except Exception as exc:
        fail("建目录 %s 失败（%s），请在 Content Browser 手动建" % (path, exc))


def save_asset(asset, path):
    try:
        unreal.EditorAssetLibrary.save_loaded_asset(asset)
        log("已保存 %s" % path)
    except Exception as exc:
        fail("保存 %s 失败（%s），请在编辑器手动 Ctrl+S" % (path, exc))


# ============================================================================
# 父材质
# ============================================================================
def _connect(mel, expr, prop_enum_name, ctx):
    """表达式输出 -> 材质属性；API/枚举不可用记手动清单。"""
    prop = getattr(getattr(unreal, "MaterialProperty", None),
                   prop_enum_name, None)
    if prop is None:
        fail("%s：unreal.MaterialProperty.%s 不可用，请手动连线"
             % (ctx, prop_enum_name))
        return False
    try:
        ok = mel.connect_material_property(expr, "", prop)
    except Exception as exc:
        fail("%s：connect_material_property(%s) 异常（%s），请手动连线"
             % (ctx, prop_enum_name, exc))
        return False
    if ok is False:
        fail("%s：connect_material_property(%s) 返回 False，请手动连线"
             % (ctx, prop_enum_name))
        return False
    return True


def _build_parent_graph(mat, ctx):
    """新建父材质时搭表达式图：GhostColor/Opacity 两个参数。"""
    mel = getattr(unreal, "MaterialEditingLibrary", None)
    if mel is None:
        fail("%s：unreal.MaterialEditingLibrary 不可用，材质图须手动搭"
             "（VectorParameter GhostColor->Emissive+BaseColor，"
             "ScalarParameter Opacity->Opacity）" % ctx)
        return
    # --- GhostColor 向量参数 ---
    vec_cls = getattr(unreal, "MaterialExpressionVectorParameter", None)
    if vec_cls is None:
        fail("%s：MaterialExpressionVectorParameter 不可用，请手动建参数" % ctx)
    else:
        try:
            vec = mel.create_material_expression(mat, vec_cls, -400, 0)
        except Exception as exc:
            vec = None
            fail("%s：建 VectorParameter 异常（%s），请手动建" % (ctx, exc))
        if vec is not None:
            set_prop(vec, "parameter_name", COLOR_PARAM, ctx)
            set_prop(vec, "group", "Ghost", ctx)
            set_prop(vec, "default_value",
                     unreal.LinearColor(VALID_COLOR[0], VALID_COLOR[1],
                                        VALID_COLOR[2], OPACITY), ctx)
            _connect(mel, vec, "MP_EMISSIVE_COLOR", ctx)
            _connect(mel, vec, "MP_BASE_COLOR", ctx)  # 非 Unlit 时兜底不全黑
    # --- Opacity 标量参数 ---
    sca_cls = getattr(unreal, "MaterialExpressionScalarParameter", None)
    if sca_cls is None:
        fail("%s：MaterialExpressionScalarParameter 不可用，请手动建参数" % ctx)
    else:
        try:
            sca = mel.create_material_expression(mat, sca_cls, -400, 220)
        except Exception as exc:
            sca = None
            fail("%s：建 ScalarParameter 异常（%s），请手动建" % (ctx, exc))
        if sca is not None:
            set_prop(sca, "parameter_name", OPACITY_PARAM, ctx)
            set_prop(sca, "group", "Ghost", ctx)
            set_prop(sca, "default_value", OPACITY, ctx)
            # 滑杆范围仅编辑器体验，属性名不确定，失败不算手动项
            for prop, val in (("slider_min", 0.0), ("slider_max", 1.0)):
                try:
                    sca.set_editor_property(prop, val)
                except Exception:
                    pass
            _connect(mel, sca, "MP_OPACITY", ctx)
    try:
        mel.recompile_material(mat)
    except Exception as exc:
        fail("%s：recompile_material 异常（%s），请在材质编辑器手动 Apply"
             % (ctx, exc))


def _apply_parent_settings(mat, ctx):
    """新建父材质时写混合/着色/手机预算属性（逐项容错）。"""
    blend = getattr(getattr(unreal, "BlendMode", None),
                    "BLEND_TRANSLUCENT", None)
    if blend is None:
        fail("%s：unreal.BlendMode.BLEND_TRANSLUCENT 不可用，"
             "请手动设 Blend Mode = Translucent" % ctx)
    else:
        set_prop(mat, "blend_mode", blend, ctx)
    shading = getattr(getattr(unreal, "MaterialShadingModel", None),
                      "MSM_UNLIT", None)
    if shading is None:
        fail("%s：unreal.MaterialShadingModel.MSM_UNLIT 不可用，"
             "请手动设 Shading Model = Unlit" % ctx)
    else:
        set_prop(mat, "shading_model", shading, ctx)
    set_prop(mat, "two_sided", False, ctx)  # 手机预算：闭合网格正面足够
    # 以下为可选预算项：属性名随引擎版本可能不同，失败只提示不算失败
    optional = [
        ("allow_custom_depth_writes", False),   # Translucent 默认不写深度
        ("cast_dynamic_shadow_as_masked", False),
        ("allow_fog", False),                   # ghost 在脚边，免雾计算
        ("enable_responsive_aa", False),
        ("used_with_static_mesh", True),
    ]
    for prop, val in optional:
        try:
            mat.set_editor_property(prop, val)
        except Exception:
            log_warn("%s：可选属性 %s 设置失败（属性名待编辑器确认），"
                     "不影响半透明本体" % (ctx, prop))


def _verify_parent(mat, ctx):
    """读回校验（新建与复用都跑）：不对只警告，不改手改资产。"""
    blend = str(get_prop(mat, "blend_mode", "读不到"))
    if "TRANSLUCENT" not in blend.upper():
        fail("%s：BlendMode 读回为 %s（期望 Translucent），预览可能不透明，"
             "请在材质编辑器改 Blend Mode = Translucent" % (ctx, blend))
    shading = str(get_prop(mat, "shading_model", "读不到"))
    if "UNLIT" not in shading.upper():
        log_warn("%s：ShadingModel 读回为 %s（期望 Unlit）；非 Unlit 也能"
                 "半透明但吃光照/阴影，手机预算建议改 Unlit" % (ctx, shading))
    mel = getattr(unreal, "MaterialEditingLibrary", None)
    if mel is None:
        return
    for getter, param in (("get_vector_parameter_names", COLOR_PARAM),
                          ("get_scalar_parameter_names", OPACITY_PARAM)):
        fn = getattr(mel, getter, None)
        if fn is None:
            log_warn("%s：%s 不可用，参数 %s 待编辑器确认" % (ctx, getter, param))
            continue
        try:
            names = [str(n) for n in fn(mat)]
        except Exception as exc:
            log_warn("%s：%s 异常（%s），参数 %s 待编辑器确认"
                     % (ctx, getter, exc, param))
            continue
        if param not in names:
            fail("%s：父材质缺参数 %s（现有 %s），C++ 动态改色不会生效；"
                 "请手动补参数或删资产重跑本脚本" % (ctx, param, names))


def ensure_parent_material():
    """建/取父材质；已存在复用不覆盖。返回 Material 或 None。"""
    path = MATERIAL_DIR + "/" + PARENT_NAME
    lib = unreal.EditorAssetLibrary
    if lib.does_asset_exist(path):
        mat = lib.load_asset(path)
        if mat is None:
            log_error("父材质存在但加载失败：%s" % path)
            return None
        log("父材质已存在，复用不覆盖手改：%s" % path)
        _verify_parent(mat, PARENT_NAME)
        return mat
    factory_cls = getattr(unreal, "MaterialFactoryNew", None)
    if factory_cls is None:
        log_error("unreal.MaterialFactoryNew 不可用，无法新建父材质 %s" % path)
        return None
    tools = unreal.AssetToolsHelpers.get_asset_tools()
    mat = tools.create_asset(PARENT_NAME, MATERIAL_DIR,
                             unreal.Material, factory_cls())
    if mat is None:
        log_error("创建父材质失败：%s" % path)
        return None
    _apply_parent_settings(mat, PARENT_NAME)
    _build_parent_graph(mat, PARENT_NAME)
    try:
        mat.post_edit_change()
    except Exception:
        pass
    _verify_parent(mat, PARENT_NAME)
    save_asset(mat, path)
    return mat


# ============================================================================
# 合法/非法实例
# ============================================================================
def ensure_instance(name, parent, color):
    """建/取 MI；已存在复用不覆盖（只校验父级）。返回 MIC 或 None。"""
    path = MATERIAL_DIR + "/" + name
    lib = unreal.EditorAssetLibrary
    if lib.does_asset_exist(path):
        mic = lib.load_asset(path)
        if mic is None:
            log_error("材质实例存在但加载失败：%s" % path)
            return None
        log("材质实例已存在，复用不覆盖手改：%s" % path)
        cur_parent = get_prop(mic, "parent")
        if cur_parent is not None and parent is not None \
                and cur_parent != parent:
            fail("%s：父级不是 %s（读回 %s），请在编辑器确认是否手改过"
                 % (name, PARENT_NAME, cur_parent))
        return mic
    factory_cls = getattr(unreal, "MaterialInstanceConstantFactoryNew", None)
    if factory_cls is None:
        fail("%s：MaterialInstanceConstantFactoryNew 不可用，请手动建 "
             "Material Instance 并设父级 %s" % (name, PARENT_NAME))
        return None
    tools = unreal.AssetToolsHelpers.get_asset_tools()
    mic = tools.create_asset(name, MATERIAL_DIR,
                             unreal.MaterialInstanceConstant, factory_cls())
    if mic is None:
        log_error("创建材质实例失败：%s" % path)
        return None
    if parent is not None:
        set_prop(mic, "parent", parent, name)
    mel = getattr(unreal, "MaterialEditingLibrary", None)
    if mel is None:
        fail("%s：MaterialEditingLibrary 不可用，GhostColor/Opacity "
             "请在实例细节面板手动填 %s / %.2f" % (name, color, OPACITY))
    else:
        try:
            mel.set_material_instance_vector_parameter_value(
                mic, COLOR_PARAM,
                unreal.LinearColor(color[0], color[1], color[2], OPACITY))
        except Exception as exc:
            fail("%s：写 GhostColor 失败（%s），请手动填 %s"
                 % (name, exc, color))
        try:
            mel.set_material_instance_scalar_parameter_value(
                mic, OPACITY_PARAM, OPACITY)
        except Exception as exc:
            fail("%s：写 Opacity 失败（%s），请手动填 %.2f"
                 % (name, exc, OPACITY))
        try:
            mel.update_material_instance(mic)
        except Exception:
            pass  # 部分版本无此 API，保存时亦会更新
    save_asset(mic, path)
    return mic


# ============================================================================
# 主流程
# ============================================================================
def main():
    if unreal is None:
        log("干跑（无 unreal 模块）：计划在 %s 建 %s（Translucent/Unlit，"
            "GhostColor+Opacity 参数）与 %s（苔绿 %s）/ %s（锈红 %s），"
            "Opacity=%.2f；已存在资产复用不覆盖。"
            % (MATERIAL_DIR, PARENT_NAME, VALID_NAME, VALID_COLOR,
               INVALID_NAME, INVALID_COLOR, OPACITY))
        log("运行时 C++ 软引用优先加载父材质动态改色，加载不到回退 "
            "BasicShapeMaterial 实色，不崩。")
        return {"ok": True, "done": ["干跑计划"], "failed": [],
                "manual": []}
    ensure_directory(MATERIAL_DIR)
    parent = ensure_parent_material()
    valid = ensure_instance(VALID_NAME, parent, VALID_COLOR)
    invalid = ensure_instance(INVALID_NAME, parent, INVALID_COLOR)
    log("=" * 60)
    log("汇总：父材质 %s / 合法实例 %s / 非法实例 %s；失败/待手动项 %d 个"
        % ("OK" if parent else "失败", "OK" if valid else "失败",
           "OK" if invalid else "失败", len(_failures)))
    for item in _failures:
        log_error("  待手动：" + item)
    log("手动核对清单（首次编辑器运行必做）："
        "①打开 %s 看材质图：GhostColor 接 Emissive+BaseColor、"
        "Opacity 接 Opacity，Blend=Translucent、Shading=Unlit，"
        "预览球半透明；②两个 MI 父级正确、颜色为低饱和苔绿/锈红；"
        "③PIE 进建造放置模式：ghost 半透明、合法/非法切换变色、"
        "不挡视线不投阴影；④打包前确认三个资产进了包"
        "（C++ 软引用应被收集，若缺失把 %s 加进 Additional Asset "
        "Directories to Cook）。" % (PARENT_NAME, MATERIAL_DIR))
    ok = bool(parent and valid and invalid and not _failures)
    return {"ok": ok,
            "done": [PARENT_NAME, VALID_NAME, INVALID_NAME],
            "failed": list(_failures),
            "manual": ["打开父材质核对 Translucent/Unlit 与参数接线；"
                       "PIE 验证 ghost 半透明变色；确认三资产进包"]}


if not globals().get("LD_SUPPRESS_AUTORUN"):
    main()

# -*- coding: utf-8 -*-
"""
《最后曙光 LAST DAWN》UE5 安卓版 —— 核心五 NPC 蓝图装配脚本
============================================================

用途：为剧情五名 NPC（Docs/Story.md §4：沈伯/阿棠/老锤/林晚/小满）
各创建一个 C++ 类 ALDCampNpcCharacter（Source/LastDawn/NPC/
LDCampNpcCharacter.h，Blueprintable）的蓝图子类，填好 NpcId /
DisplayName 默认值，指定 Quaternius 幸存者正常人类骨骼网格
（CC0，Docs/AssetManifest.md §2.1；禁止拿同包僵尸模型充 NPC），
并尝试建动画蓝图壳。碰撞/胶囊/移动全部沿用父类（胶囊 34/88、
站桩 MaxWalkSpeed=0、无 Tick，见 .cpp），脚本不改。

产物（Content/Characters/NPC/）：
    BP_NPC_Shen   NPC_SHEN 沈伯  Characters_Matt   缩放 0.97
    BP_NPC_Tang   NPC_TANG 阿棠  Characters_Lis    缩放 1.00
    BP_NPC_Chui   NPC_CHUI 老锤  Characters_Sam    缩放 1.06
    BP_NPC_Lin    NPC_LIN  林晚  Characters_Lis    缩放 1.02（复用 Lis）
    BP_NPC_Man    NPC_MAN  小满  Characters_Shaun  缩放 0.92
    Anim/ABP_NPC_<模型名>        每模型一个动画蓝图壳（同模型共用）
    Materials/MI_NPC_<Id>_Tint   每人一个色调材质实例（见下方说明）
4 个幸存者模型 5 人复用：阿棠/林晚同用 Lis，靠缩放 + 色调材质
实例区分。注意 Shaun 同时是 AssetManifest §2.1 的「主角首选」，
小满用它靠 0.92 缩放 + 色调与主角拉开；若主角定版 Shaun 后觉得
撞脸，改下方 NPC_TABLE 的 model 字段（换 Sam 并调缩放/色调）重跑
即可，脚本幂等。映射表在文件顶部，可直接改。

模型资产路径依据（import_cc0_assets.py 的 SOURCE_RULES 映射）：
源文件 Content/Characters/OpenSource/Quaternius_ZombieApocalypse/
{FBX,glTF}/Characters_<名>.* 导入后落
    /Game/Characters/Imported/Quaternius_ZombieApocalypse/FBX/Characters_<名>
    /Game/Characters/Imported/Quaternius_ZombieApocalypse/glTF/Characters_<名>_SingleWeapon
脚本按候选链查找：优先 glTF SingleWeapon（9k~11k tris，移动端
默认档口径，AssetManifest §2.1），找不到再试 FBX 全武器版
（25k~28k tris），最后用 AssetRegistry 在 Imported 目录下按
「SkeletalMesh 且名字含模型名」兜底搜索（glTF Interchange 导入
可能改名/建子目录）。实际用了哪条路径会打进日志。

前置条件（顺序别反）：
  1. C++ 工程已在 UE 5.5 编译成功（否则 /Script/LastDawn.
     LDCampNpcCharacter 类不存在，脚本预检会报错中止）。
  2. 已跑过 Tools/EditorScripts/import_cc0_assets.py 导入幸存者
     模型（否则网格资产不存在，预检列出全部缺失路径后中止，
     不会创建一半蓝图留烂摊子）。
  3. 已启用 Python Editor Script Plugin。

用法（编辑器内）：
    exec(open(r"<工程路径>/Tools/EditorScripts/create_npc_blueprints.py",
              encoding="utf-8").read())
或命令行：
    UnrealEditor-Cmd.exe LastDawn.uproject -run=pythonscript ^
        -script="Tools/EditorScripts/create_npc_blueprints.py"

幂等：蓝图/AnimBP/材质实例已存在则复用并把 Class Defaults
（npc_id/display_name/网格/缩放/色调/anim_class）重置为本表
数值后重新编译保存；蓝图事件图（对话接线等手改内容）不动。
重跑前若在细节面板手改过上述默认值，会被本表覆盖——改数值请
改本表。已有蓝图的父类若不是 ALDCampNpcCharacter，脚本警告并
跳过该 NPC，不覆盖别人的资产。

AnimBP 做到哪一步（如实标注）：
UE 官方 Python API 没有 AnimGraph 节点/状态机编辑接口（没有
公开的建状态、连过渡、放序列播放节点的 API），脚本无法用
Python 搭 Idle/Walk 状态机，不编造 API。脚本能做的：用
AnimBlueprintFactory 建 ABP 壳、绑目标骨骼（target_skeleton）、
把 ABP 生成类指定到 NPC 蓝图 Mesh 组件的 anim_class，并用
AssetRegistry 探出该模型导入的 Idle/Walk 动画序列路径打进
日志。状态机须在编辑器手动搭（每模型一次，约 2 分钟）：
  1. 双击打开 ABP_NPC_<模型名>，进 AnimGraph；
  2. 右键 Add State Machine，命名 Locomotion，连到 Output Pose；
  3. 双击进状态机，建 Idle、Walk 两状态；
  4. Idle 状态内放日志里探到的 Idle 序列播放节点，连 Output；
     Walk 同理放 Walk 序列；
  5. 过渡 Idle->Walk 条件先填 false（NPC 站桩不走动，Walk
     只是占位；将来 NPC 巡逻再接速度变量），Walk->Idle 填 true；
  6. Compile + Save。五名 NPC 站桩其实只需 Idle，Walk 占位是
     为后续巡逻/跟随留口。
若 AnimBP 壳都建不出来（工厂 API 差异），脚本回退尝试把 Mesh
组件设为单节点播放 Idle 序列（animation_data），再失败则只
警告——NPC 会是 T/A-Pose 站桩，手动步骤见 Docs/NpcBlueprints.md。

色调材质说明：脚本为每人建 MI_NPC_<Id>_Tint（父材质取网格
0 号材质槽），尝试写 Tint/BaseColorTint/BaseColor 向量参数并
挂到 Mesh 组件 override_materials[0]。导入的 Quaternius 材质
大概率没有这些参数——参数不存在时色调不生效（脚本会查父材质
参数名并警告），须先按 AssetManifest §1 建带 Tint 参数的母
材质（BaseColor x Tint、压饱和）并把网格材质换成其实例，
色调才看得见。在此之前五人区分靠模型+缩放，色调是预留位。

关卡摆放（不在本脚本范围）：create_main_level.py 目前摆的是
ALDCampNpcCharacter 真类并校正 npc_id（NPC_PLACEMENTS /
NPC_CLASS_PATH）。蓝图建好后，后续可把摆放切换到蓝图生成类
/Game/Characters/NPC/BP_NPC_Shen.BP_NPC_Shen_C 等（每人一个
类路径，ensure_actor 的占位替换/查存量逻辑需一并核对）——
为避免与关卡脚本并行改动冲突，本脚本不改 create_main_level.py，
切换时另开一批做。在切换前，关卡里摆的真类 NPC 没有网格
（C++ 里网格留空），进游戏是隐形站桩，只有登记/交互逻辑；
想先看效果可手动把 BP_NPC_* 拖进关卡站位点试。

如实标注：本脚本在本机（无 UE、无显卡）编写，只通过
python3 -m py_compile 语法验证与无 unreal 环境下的计划干跑，
**未在 UE 编辑器实跑**，不宣称已生成蓝图。拿不准的 unreal
Python API 逐项 try/except：失败打 [LD-NPC-BP][WARN] 并说明
手动补法，不静默跳过；资产缺失则预检整批中止并列全路径。
首次实跑请对照 Output Log 核对汇总、实际模型路径与警告清单，
并在编辑器里逐个打开蓝图确认网格朝向/脚底对齐（Quaternius
FBX/glTF 导入朝向与单位未实测，脚本只按父类胶囊半高 88 做
缩放补偿，不臆测模型自身的旋转/缩放修正）。
"""

import os

try:
    import unreal
except ImportError:  # 本机无 UE 时允许干跑打印计划（见 main）
    unreal = None

# ============================================================================
# 配置表（改映射/缩放/色调改这里，重跑脚本即生效）
# ============================================================================
NPC_BP_DIR = "/Game/Characters/NPC"
NPC_ANIM_DIR = NPC_BP_DIR + "/Anim"
NPC_MAT_DIR = NPC_BP_DIR + "/Materials"
PARENT_CLASS_PATH = "/Script/LastDawn.LDCampNpcCharacter"
IMPORTED_ROOT = "/Game/Characters/Imported/Quaternius_ZombieApocalypse"
# True=优先 SingleWeapon glTF（移动端默认档 tris 口径）；
# False=优先 FBX 全武器版。两者都找不到才走 AssetRegistry 兜底搜索。
PREFER_SINGLE_WEAPON = True
CREATE_ANIM_BLUEPRINTS = True   # False=不建 ABP 壳（手动装配动画时关）
APPLY_TINT_MATERIAL = True      # False=不建/不挂色调材质实例
CAPSULE_HALF_HEIGHT = 88.0      # 父类胶囊半高（.cpp InitCapsuleSize(34,88)）
TINT_PARAM_NAMES = ("Tint", "BaseColorTint", "BaseColor")

# (NpcId, 显示名, 蓝图名, 幸存者模型名, 网格缩放, 色调 RGB)
# 色调配合 AssetManifest §1 末世压饱和方向：灰黄/灰绿罩色，
# 数值只是五人互相区分的相对偏移，正式母材质落地后再统一调。
NPC_TABLE = [
    ("NPC_SHEN", "沈伯", "BP_NPC_Shen", "Matt",  0.97, (0.78, 0.80, 0.86)),
    ("NPC_TANG", "阿棠", "BP_NPC_Tang", "Lis",   1.00, (1.00, 0.92, 0.80)),
    ("NPC_CHUI", "老锤", "BP_NPC_Chui", "Sam",   1.06, (0.96, 0.82, 0.70)),
    ("NPC_LIN",  "林晚", "BP_NPC_Lin",  "Lis",   1.02, (0.82, 0.95, 0.88)),
    ("NPC_MAN",  "小满", "BP_NPC_Man",  "Shaun", 0.92, (0.90, 0.95, 1.00)),
]

LOG_PREFIX = "[LD-NPC-BP] "


# ============================================================================
# 日志与属性小工具（与 import_cc0_assets.py 同口径）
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
# 模型/动画资产查找（候选链 + AssetRegistry 兜底）
# ============================================================================
def mesh_candidates(model):
    """幸存者模型导入后的候选资产路径（依据见文件头注释）。"""
    gltf = "%s/glTF/Characters_%s_SingleWeapon" % (IMPORTED_ROOT, model)
    fbx = "%s/FBX/Characters_%s" % (IMPORTED_ROOT, model)
    return [gltf, fbx] if PREFER_SINGLE_WEAPON else [fbx, gltf]


def _registry_assets(root, class_name):
    """AssetRegistry 列 root 下指定类的资产数据；失败返回 []。"""
    try:
        registry = unreal.AssetRegistryHelpers.get_asset_registry()
        assets = registry.get_assets_by_path(root, recursive=True) or []
    except Exception as exc:
        log_warn("AssetRegistry 查询失败 %s：%s" % (root, exc))
        return []
    result = []
    for data in assets:
        try:
            cls = str(data.asset_class_path.asset_name)
        except Exception:
            cls = ""
        if cls == class_name:
            result.append(data)
    return result


def find_mesh(model):
    """返回 (SkeletalMesh 资产, 实际路径)；找不到返回 (None, None)。"""
    lib = unreal.EditorAssetLibrary
    for path in mesh_candidates(model):
        try:
            if lib.does_asset_exist(path):
                asset = lib.load_asset(path)
                if asset is not None:
                    return asset, path
                log_warn("资产存在但加载失败：%s" % path)
        except Exception as exc:
            log_warn("查资产失败 %s：%s" % (path, exc))
    # 兜底：glTF Interchange 可能改名/建子目录，按名字含模型名搜。
    # 排除狗与武器件：只认 SkeletalMesh 且名字含 Characters_<模型>。
    needle = ("characters_" + model).lower()
    hits = []
    for data in _registry_assets(IMPORTED_ROOT, "SkeletalMesh"):
        name = str(data.asset_name)
        if needle in name.lower():
            hits.append((str(data.package_name), name))
    if hits:
        hits.sort()
        path = hits[0][0]
        log_warn("模型 %s 未在候选路径命中，AssetRegistry 兜底命中 %s"
                 "（共 %d 个候选，请核对是不是目标网格）"
                 % (model, path, len(hits)))
        return lib.load_asset(path), path
    return None, None


def find_anim_sequences(model, skeleton):
    """探该模型的 Idle/Walk 动画序列，返回 {Idle: 路径或None, ...}。

    FBX 导入的序列命名未实测（可能是 Characters_<名>_Idle、
    Idle、<名>_Idle 等），故按「名字以 _Idle 结尾或恰为 Idle」
    匹配，排除 Idle_Gun 等变体；有骨骼时再按骨骼一致过滤。
    只探路径打日志供手动搭状态机，不自动接图（API 不支持）。"""
    found = {"Idle": None, "Walk": None}
    candidates = {"Idle": [], "Walk": []}
    model_low = model.lower()
    for data in _registry_assets(IMPORTED_ROOT, "AnimSequence"):
        name = str(data.asset_name)
        low = name.lower()
        for key in ("Idle", "Walk"):
            if low == key.lower() or low.endswith("_" + key.lower()):
                # 名字带模型名优先（四模型同目录时防串人）
                score = 0 if model_low in low else 1
                candidates[key].append((score, str(data.package_name)))
    skeleton_path = asset_path_of(skeleton) if skeleton is not None else None
    for key, hits in candidates.items():
        hits.sort()
        for _score, path in hits:
            if skeleton_path is None:
                found[key] = path
                break
            try:
                seq = unreal.EditorAssetLibrary.load_asset(path)
                seq_skel = get_prop(seq, "skeleton") if seq else None
            except Exception:
                seq_skel = None
            if seq_skel is not None and \
                    asset_path_of(seq_skel) == skeleton_path:
                found[key] = path
                break
        if found[key] is None and hits:
            log_warn("模型 %s 的 %s 序列有候选但骨骼对不上/读不到，"
                     "未采用：%s" % (model, key, [h[1] for h in hits]))
    return found


# ============================================================================
# 蓝图/AnimBP/材质实例创建与 CDO 写入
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
        cls = unreal.load_class(None, PARENT_CLASS_PATH)
    except Exception as exc:
        log_warn("load_class 失败 %s：%s" % (PARENT_CLASS_PATH, exc))
        cls = None
    return cls


def get_generated_class(bp):
    gen = get_prop(bp, "generated_class")
    if gen is not None:
        return gen
    try:
        return bp.generated_class()
    except Exception:
        return None


def get_cdo(bp):
    gen = get_generated_class(bp)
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


def ensure_blueprint(bp_name, parent_cls):
    """建/取 NPC 蓝图；已有但父类不对则返回 None 不覆盖。"""
    path = NPC_BP_DIR + "/" + bp_name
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
    bp = tools.create_asset(bp_name, NPC_BP_DIR, unreal.Blueprint, factory)
    if bp is None:
        log_error("创建蓝图失败：%s（父类 %s）" % (path, PARENT_CLASS_PATH))
        return None
    log("已创建蓝图：%s" % path)
    return bp


def ensure_anim_blueprint(model, skeleton):
    """建/取 ABP_NPC_<模型> 壳并绑骨骼；返回 ABP 资产或 None。

    只建壳：状态机无 Python API，手动步骤见文件头注释。"""
    if not CREATE_ANIM_BLUEPRINTS:
        return None
    abp_name = "ABP_NPC_" + model
    path = NPC_ANIM_DIR + "/" + abp_name
    lib = unreal.EditorAssetLibrary
    if lib.does_asset_exist(path):
        abp = lib.load_asset(path)
        if abp is not None:
            log("AnimBP 已存在，复用（状态机手改内容不动）：%s" % path)
            return abp
        log_warn("AnimBP 存在但加载失败：%s" % path)
        return None
    factory_cls = getattr(unreal, "AnimBlueprintFactory", None)
    if factory_cls is None:
        log_warn("unreal.AnimBlueprintFactory 不可用，跳过 AnimBP 壳；"
                 "手动建法见 Docs/NpcBlueprints.md")
        return None
    factory = factory_cls()
    set_prop(factory, "parent_class", unreal.AnimInstance,
             "AnimBlueprintFactory")
    if skeleton is not None:
        # 属性名 target_skeleton 为 UE5 AnimBlueprintFactory 口径，
        # 设不上则警告，编辑器里建 ABP 时手动选骨骼补上。
        if not set_prop(factory, "target_skeleton", skeleton,
                        "AnimBlueprintFactory"):
            log_warn("ABP %s 未能绑骨骼 %s，打开后在 Class Settings "
                     "手动指定 Target Skeleton"
                     % (path, asset_path_of(skeleton)))
    tools = unreal.AssetToolsHelpers.get_asset_tools()
    abp = tools.create_asset(abp_name, NPC_ANIM_DIR,
                             unreal.AnimBlueprint, factory)
    if abp is None:
        log_warn("创建 AnimBP 失败：%s（手动建法见 Docs/NpcBlueprints.md）"
                 % path)
        return None
    log("已创建 AnimBP 壳：%s（状态机须手动搭，见脚本头注释）" % path)
    return abp


def ensure_tint_material(npc_id, mesh, tint):
    """建/取 MI_NPC_<Id>_Tint 并尝试写色调参数；返回 MIC 或 None。"""
    if not APPLY_TINT_MATERIAL:
        return None
    mic_name = "MI_NPC_%s_Tint" % npc_id.replace("NPC_", "")
    path = NPC_MAT_DIR + "/" + mic_name
    lib = unreal.EditorAssetLibrary
    # 父材质 = 网格 0 号材质槽
    parent_mat = None
    materials = get_prop(mesh, "materials") or []
    if materials:
        parent_mat = get_prop(materials[0], "material_interface")
    if parent_mat is None:
        log_warn("%s 网格读不到 0 号材质，跳过色调材质实例" % npc_id)
        return None
    if lib.does_asset_exist(path):
        mic = lib.load_asset(path)
        if mic is None:
            log_warn("色调材质实例存在但加载失败：%s" % path)
            return None
    else:
        factory_cls = getattr(unreal, "MaterialInstanceConstantFactoryNew",
                              None)
        if factory_cls is None:
            log_warn("unreal.MaterialInstanceConstantFactoryNew 不可用，"
                     "跳过色调材质实例 %s" % path)
            return None
        tools = unreal.AssetToolsHelpers.get_asset_tools()
        mic = tools.create_asset(mic_name, NPC_MAT_DIR,
                                 unreal.MaterialInstanceConstant,
                                 factory_cls())
        if mic is None:
            log_warn("创建色调材质实例失败：%s" % path)
            return None
    set_prop(mic, "parent", parent_mat, mic_name)
    # 查父材质向量参数名：没有 Tint 类参数时色调写了也不生效，
    # 明确警告而不是假装区分已完成（母材质口径见脚本头注释）。
    param_names = None
    try:
        param_names = [str(n) for n in
                       unreal.MaterialEditingLibrary
                       .get_vector_parameter_names(parent_mat)]
    except Exception:
        param_names = None
    color = unreal.LinearColor(tint[0], tint[1], tint[2], 1.0)
    wrote = None
    for param in TINT_PARAM_NAMES:
        if param_names is not None and param not in param_names:
            continue
        try:
            unreal.MaterialEditingLibrary \
                .set_material_instance_vector_parameter_value(
                    mic, param, color)
            wrote = param
            break
        except Exception as exc:
            log_warn("写色调参数失败 %s.%s：%s" % (mic_name, param, exc))
    if wrote is None:
        log_warn("%s 父材质 %s 无 %s 向量参数（现有参数 %s），色调暂不"
                 "生效；建带 Tint 参数的母材质后重跑本脚本"
                 % (mic_name, asset_path_of(parent_mat),
                    "/".join(TINT_PARAM_NAMES),
                    param_names if param_names is not None else "读不到"))
    else:
        log("%s 色调已写参数 %s = %s" % (mic_name, wrote, tint))
    try:
        lib.save_loaded_asset(mic)
    except Exception as exc:
        log_warn("保存色调材质实例失败 %s：%s" % (path, exc))
    return mic


def get_mesh_component(cdo, label):
    comp = get_prop(cdo, "mesh")  # ACharacter::Mesh 的 python 名
    if comp is not None:
        return comp
    try:
        comps = cdo.get_components_by_class(unreal.SkeletalMeshComponent)
    except Exception as exc:
        log_warn("%s 取骨骼网格组件失败：%s" % (label, exc))
        return None
    if comps:
        if len(comps) > 1:
            log_warn("%s 有 %d 个 SkeletalMeshComponent，取第一个；"
                     "请在编辑器核对" % (label, len(comps)))
        return comps[0]
    log_warn("%s CDO 上找不到 SkeletalMeshComponent" % label)
    return None


def apply_defaults(bp, npc_id, display_name, mesh, scale, mic, abp,
                   idle_seq_path):
    """把表内默认值写进蓝图 CDO。返回是否关键项（Id/网格）都写上。"""
    label = asset_path_of(bp)
    cdo = get_cdo(bp)
    if cdo is None:
        log_error("%s 取不到 CDO，默认值未写入" % label)
        return False
    ok = set_prop(cdo, "npc_id", npc_id, label)
    # DisplayName 是 FText，python str 应可自动转换；失败只警告，
    # 对话 UI 显示名可在细节面板手填，不影响登记/任务逻辑。
    set_prop(cdo, "display_name", display_name, label)
    comp = get_mesh_component(cdo, label)
    if comp is None:
        return False
    # UE5.1+ 属性名 skeletal_mesh_asset，旧名 skeletal_mesh 兜底
    mesh_ok = set_prop(comp, "skeletal_mesh_asset", mesh, label)
    if not mesh_ok:
        mesh_ok = set_prop(comp, "skeletal_mesh", mesh, label)
    if not mesh_ok:
        log_error("%s 网格指定失败，请在蓝图 Mesh 组件手动选 %s"
                  % (label, asset_path_of(mesh)))
        ok = False
    # 缩放区分 + 脚底补偿：父类 Mesh 默认相对 Z=-88（胶囊半高），
    # 缩放后 Z 同步乘 scale 保持脚底贴地。模型自身朝向/单位未
    # 实测，不在此臆测旋转修正，编辑器里逐个核对。
    set_prop(comp, "relative_scale3d",
             unreal.Vector(scale, scale, scale), label)
    set_prop(comp, "relative_location",
             unreal.Vector(0.0, 0.0, -CAPSULE_HALF_HEIGHT * scale), label)
    if mic is not None:
        slot_count = len(get_prop(mesh, "materials") or []) or 1
        overrides = [mic] + [None] * (slot_count - 1)
        if not set_prop(comp, "override_materials", overrides, label):
            log_warn("%s 色调材质挂载失败，请手动设 Mesh 组件 "
                     "Materials[0]=%s" % (label, asset_path_of(mic)))
    # 动画：优先 ABP 生成类；没有 ABP 时回退单节点播 Idle。
    anim_done = False
    if abp is not None:
        abp_cls = get_generated_class(abp)
        if abp_cls is not None:
            try:
                set_prop(comp, "animation_mode",
                         unreal.AnimationMode.ANIMATION_BLUEPRINT, label)
            except Exception as exc:
                log_warn("%s 设 animation_mode 失败：%s" % (label, exc))
            anim_done = set_prop(comp, "anim_class", abp_cls, label)
            if not anim_done:
                log_warn("%s anim_class 指定失败，请手动设 Mesh 组件 "
                         "Anim Class=%s_C" % (label, asset_path_of(abp)))
    if not anim_done and idle_seq_path:
        try:
            seq = unreal.EditorAssetLibrary.load_asset(idle_seq_path)
            anim_data = get_prop(comp, "animation_data")
            if seq is not None and anim_data is not None:
                set_prop(comp, "animation_mode",
                         unreal.AnimationMode.ANIMATION_SINGLE_NODE, label)
                set_prop(anim_data, "anim_to_play", seq, label)
                set_prop(anim_data, "saved_looping", True, label)
                set_prop(comp, "animation_data", anim_data, label)
                anim_done = True
                log("%s 无 AnimBP，回退单节点循环播放 Idle：%s"
                    % (label, idle_seq_path))
        except Exception as exc:
            log_warn("%s 单节点 Idle 回退失败：%s" % (label, exc))
    if not anim_done:
        log_warn("%s 未指定动画（无 ABP 且无 Idle 序列），进游戏将是"
                 "绑定姿势站桩；手动装配见 Docs/NpcBlueprints.md" % label)
    # 碰撞/胶囊沿用父类：脚本不碰 CapsuleComponent 与
    # CharacterMovement（站桩参数在 C++ 构造里定死）。
    return ok


# ============================================================================
# 主流程
# ============================================================================
def print_plan():
    log("计划（干跑）：父类 %s -> %s" % (PARENT_CLASS_PATH, NPC_BP_DIR))
    for npc_id, name, bp_name, model, scale, tint in NPC_TABLE:
        log("计划 %s %s %s 模型 Characters_%s 缩放 %.2f 色调 %s "
            "候选路径 %s" % (npc_id, name, bp_name, model, scale, tint,
                             " | ".join(mesh_candidates(model))))


def main():
    if unreal is None:
        log("未检测到 unreal 模块（本机无 UE）：只打印计划，不创建蓝图。"
            "请到装 UE 5.5 的电脑在编辑器里运行。")
        print_plan()
        log("汇总（干跑）：计划 %d 名 NPC，未创建（无 UE 环境）"
            % len(NPC_TABLE))
        return

    # --- 预检：父类 + 全部模型，缺任一整批中止并列全缺失路径 ---
    parent_cls = load_parent_class()
    models = sorted({row[3] for row in NPC_TABLE})
    meshes = {}
    missing = []
    if parent_cls is None:
        missing.append("父类 %s（C++ 未编译？先在 UE 里编译工程）"
                       % PARENT_CLASS_PATH)
    for model in models:
        mesh, path = find_mesh(model)
        if mesh is None:
            missing.append("模型 Characters_%s，候选路径 %s（先跑 "
                           "import_cc0_assets.py 导入）"
                           % (model, " | ".join(mesh_candidates(model))))
        else:
            meshes[model] = (mesh, path)
            log("模型 Characters_%s -> %s" % (model, path))
    if missing:
        log_error("预检失败，缺失 %d 项，整批中止（未创建任何蓝图）："
                  % len(missing))
        for line in missing:
            log_error("  缺失 " + line)
        return

    ensure_directory(NPC_BP_DIR)
    ensure_directory(NPC_ANIM_DIR)
    ensure_directory(NPC_MAT_DIR)

    # --- 每模型：骨骼 + Idle/Walk 序列探查 + AnimBP 壳 ---
    anim_info = {}
    for model in models:
        mesh, _path = meshes[model]
        skeleton = get_prop(mesh, "skeleton")
        if skeleton is None:
            log_warn("模型 %s 读不到 skeleton，AnimBP 无法绑骨骼，"
                     "序列骨骼过滤跳过" % model)
        seqs = find_anim_sequences(model, skeleton)
        for key in ("Idle", "Walk"):
            if seqs[key]:
                log("模型 %s %s 序列：%s（手动搭状态机时用）"
                    % (model, key, seqs[key]))
            else:
                log_warn("模型 %s 未探到 %s 动画序列（导入时是否勾了 "
                         "Import Animations？）；状态机该状态先空着"
                         % (model, key))
        abp = ensure_anim_blueprint(model, skeleton)
        if abp is not None:
            compile_and_save(abp, "ABP_NPC_" + model)
        anim_info[model] = (abp, seqs)

    # --- 每 NPC：蓝图 + 色调材质 + CDO 默认值 + 编译保存 ---
    done = failed = 0
    failures = []
    for npc_id, name, bp_name, model, scale, tint in NPC_TABLE:
        mesh, _path = meshes[model]
        abp, seqs = anim_info[model]
        bp = ensure_blueprint(bp_name, parent_cls)
        if bp is None:
            failed += 1
            failures.append("%s %s：蓝图创建/复用失败" % (npc_id, bp_name))
            continue
        mic = ensure_tint_material(npc_id, mesh, tint)
        if apply_defaults(bp, npc_id, name, mesh, scale, mic, abp,
                          seqs["Idle"]):
            done += 1
        else:
            failed += 1
            failures.append("%s %s：默认值写入不完整，见上方警告"
                            % (npc_id, bp_name))
        compile_and_save(bp, bp_name)

    log("=" * 60)
    log("汇总：NPC 蓝图成功 %d / 失败 %d（共 %d）"
        % (done, failed, len(NPC_TABLE)))
    if failures:
        for line in failures:
            log_error("  失败 " + line)
    log("提醒：①逐个打开 BP_NPC_* 核对网格朝向/脚底/缩放；"
        "②ABP_NPC_* 状态机须手动搭（脚本头注释 6 步），未搭前 "
        "NPC 无 Idle 动画；③色调参数警告若出现，先建带 Tint 的"
        "母材质再重跑；④关卡仍摆真类，切换蓝图类另开一批，"
        "见脚本头注释。")


if __name__ == "__main__" or unreal is not None:
    main()

# -*- coding: utf-8 -*-
"""
《最后曙光 LAST DAWN》UE5 安卓版 —— 主角/感染者动画蓝图装配脚本
================================================================

用途：为 Quaternius 幸存者（主角 Shaun）与 4 种僵尸感染者各建一个
AnimBlueprint 壳并绑目标骨骼，探出每个状态对应的 AnimSequence 路径，
打印状态机手动接线清单。产物：
    /Game/Characters/Player/Anim/ABP_PlayerSurvivor
    /Game/Infected/Anim/ABP_Infected_Basic / _Chubby / _Arm / _Ribcage
NPC 的 ABP_NPC_* 已由 create_npc_blueprints.py 覆盖，本脚本不重复建；
setup_character_blueprints.py 会把上面这些 ABP 指定到对应蓝图的
Mesh 组件 anim_class（故 run_all_setup.py 里本脚本排在它前面）。

状态机规格（STATE_SPEC 表，手动接线与校验共用同一份）：
    状态：Idle / Walk / Run / Attack / Hit / Death
    变量：Speed (float)、IsAttacking (bool)、IsDead (bool)
    过渡条件见 TRANSITIONS 表（Speed 阈值与 C++ 移速口径对齐：
    主角 WalkSpeed=450、SprintSpeed=720；感染者 MaxWalkSpeed 默认
    380，各变体在 setup_character_blueprints.py 表里）。
序列名映射按 AssetManifest §2.1/§2.2 实测动画名：幸存者
Idle/Walk/Run/Slash/HitReact/Death；僵尸 Idle/Walk/Run/Punch/
HitReact/Death（Ribcage 只有 9 动画，缺项脚本会如实报缺并给
替代建议，如 Attack 用 Crawl 占位、Hit 用 Idle 占位）。

如实标注（API 边界）：
UE 官方 Python API 没有 AnimGraph 节点/状态机编辑接口（无公开的
建状态、连过渡、放序列播放节点 API），本脚本**无法用 Python 搭
状态机**，不编造 API。脚本能自动做的只有：
  1. 用 AnimBlueprintFactory 建 ABP 壳、绑 target_skeleton；
  2. 尝试加成员变量 Speed/IsAttacking/IsDead（BlueprintEditorLibrary
     若有 add_member_variable 类接口则用，探不到就列入手动清单，
     不假装已加）；
  3. AssetRegistry 探每个状态的 AnimSequence 路径（按骨骼过滤防串人）；
  4. 打印逐 ABP 的手动接线清单（状态、序列路径、过渡条件原文）；
  5. validate_animation_blueprints() 校验：ABP 存在/骨骼已绑/
     序列齐缺，run_all_setup.py 校验步与手动复查都调它。
状态机接线仍须在编辑器手动做（每个 ABP 约 5 分钟，共 5 个）；
未接线前角色是绑定姿势或单节点 Idle（回退在角色蓝图脚本里）。

前置：C++ 已编译不影响本脚本（只依赖导入的骨骼网格）；
须先跑 import_cc0_assets.py 导入幸存者/僵尸网格，否则预检整批
中止并列出缺失路径。已启用 Python Editor Script Plugin。

用法（编辑器内）：
    exec(open(r"<工程路径>/Tools/EditorScripts/setup_animation_blueprints.py",
              encoding="utf-8").read())
或命令行：
    UnrealEditor-Cmd.exe LastDawn.uproject -run=pythonscript ^
        -script="Tools/EditorScripts/setup_animation_blueprints.py"
幂等：ABP 已存在则复用、不动已手搭的状态机，只重新探序列并打印
清单；骨骼绑定若为空尝试补绑，已绑其他骨骼只警告不改。

本机无 UE 编写，只过 py_compile 与无 unreal 干跑，未在编辑器实跑。
"""

try:
    import unreal
except ImportError:  # 本机无 UE 时允许干跑打印计划
    unreal = None

# ============================================================================
# 配置表
# ============================================================================
PLAYER_ANIM_DIR = "/Game/Characters/Player/Anim"
INFECTED_ANIM_DIR = "/Game/Infected/Anim"
SURVIVOR_ROOT = "/Game/Characters/Imported/Quaternius_ZombieApocalypse"
INFECTED_ROOT = "/Game/Infected/Imported/Quaternius_ZombieApocalypse"
PREFER_SINGLE_WEAPON = True  # 主角优先 glTF SingleWeapon（移动端 tris 口径）

# 状态机变量：(变量名, 类型说明, 默认值说明)。Speed 由 AnimBP 的
# Event Blueprint Update Animation 里读 Owning Actor 速度填（手动接线
# 清单第 2 步）；IsAttacking/IsDead 由战斗/生存逻辑或状态机内
# 通知置位（C++ 未暴露现成字段，不要臆造绑定，先手动/蓝图事件驱动）。
VARIABLES = [
    ("Speed", "float", "0.0"),
    ("IsAttacking", "bool", "false"),
    ("IsDead", "bool", "false"),
]

# 过渡条件原文（手动接线时照抄进过渡规则；阈值 cm/s）：
# 主角走 450 / 疾跑 720，Idle->Walk 取 10（防抖）、Walk->Run 取
# 500（介于走/跑之间）；感染者默认 380、各变体 300~430，
# Walk->Run 取 300，慢速变体（Chubby 300）基本只走 Walk 属预期。
TRANSITIONS = [
    ("Idle", "Walk", "Speed > 10"),
    ("Walk", "Idle", "Speed <= 10"),
    ("Walk", "Run", "Speed > 500（主角）/ Speed > 300（感染者）"),
    ("Run", "Walk", "Speed <= 480（主角）/ Speed <= 280（感染者）"),
    ("Idle/Walk/Run（任意状态）", "Attack",
     "IsAttacking == true（过渡 Blend 0.1s；Attack 状态内序列播完"
     "自动回 Idle：Attack->Idle 条件 Time Remaining < 0.1 或"
     "IsAttacking == false）"),
    ("Idle/Walk/Run（任意状态）", "Hit",
     "受击事件触发（先用 IsAttacking 同款 bool 或 AnimNotify 驱动；"
     "Hit->Idle 条件 Time Remaining < 0.1）"),
    ("任意状态", "Death",
     "IsDead == true（最高优先级；Death 状态不循环、播完停最后一帧，"
     "尸体回收/对象池逻辑另接，不在本状态机内）"),
]

# (ABP 名, 目录, 网格候选路径生成键, 模型名, 状态->序列名候选[按优先])
# 序列名是导入后 AnimSequence 的名字尾段（匹配规则见 find_sequence）。
def _survivor_candidates(model):
    gltf = "%s/glTF/Characters_%s_SingleWeapon" % (SURVIVOR_ROOT, model)
    fbx = "%s/FBX/Characters_%s" % (SURVIVOR_ROOT, model)
    return [gltf, fbx] if PREFER_SINGLE_WEAPON else [fbx, gltf]


def _zombie_candidates(model):
    # 僵尸 glTF 无 SingleWeapon 后缀（AssetManifest §2.2）；优先 glTF
    # 低 tris 版，FBX 兜底。
    return ["%s/glTF/%s" % (INFECTED_ROOT, model),
            "%s/FBX/%s" % (INFECTED_ROOT, model)]


ABP_TABLE = [
    {
        "abp": "ABP_PlayerSurvivor", "dir": PLAYER_ANIM_DIR,
        "model": "Shaun", "root": SURVIVOR_ROOT,
        "candidates": _survivor_candidates("Shaun"),
        "states": {
            "Idle": ["Idle"], "Walk": ["Walk"], "Run": ["Run"],
            "Attack": ["Slash", "Stab", "Punch"],
            "Hit": ["HitReact"], "Death": ["Death"],
        },
    },
    {
        "abp": "ABP_Infected_Basic", "dir": INFECTED_ANIM_DIR,
        "model": "Zombie_Basic", "root": INFECTED_ROOT,
        "candidates": _zombie_candidates("Zombie_Basic"),
        "states": {
            "Idle": ["Idle"], "Walk": ["Walk"],
            "Run": ["Run_Arms", "Run"],
            "Attack": ["Punch", "Run_Attack"],
            "Hit": ["HitReact"], "Death": ["Death"],
        },
    },
    {
        "abp": "ABP_Infected_Chubby", "dir": INFECTED_ANIM_DIR,
        "model": "Zombie_Chubby", "root": INFECTED_ROOT,
        "candidates": _zombie_candidates("Zombie_Chubby"),
        "states": {
            "Idle": ["Idle"], "Walk": ["Walk"],
            "Run": ["Run_Arms", "Run"],
            "Attack": ["Punch", "Run_Attack"],
            "Hit": ["HitReact"], "Death": ["Death"],
        },
    },
    {
        "abp": "ABP_Infected_Arm", "dir": INFECTED_ANIM_DIR,
        "model": "Zombie_Arm", "root": INFECTED_ROOT,
        "candidates": _zombie_candidates("Zombie_Arm"),
        "states": {
            "Idle": ["Idle"], "Walk": ["Walk"],
            "Run": ["Run_Arms", "Run"],
            "Attack": ["Punch", "Run_Attack"],
            "Hit": ["HitReact"], "Death": ["Death"],
        },
    },
    {
        "abp": "ABP_Infected_Ribcage", "dir": INFECTED_ANIM_DIR,
        "model": "Zombie_Ribcage", "root": INFECTED_ROOT,
        "candidates": _zombie_candidates("Zombie_Ribcage"),
        # Ribcage 仅 9 动画（Crawl/Idle/Walk/Run/Death 等）：Attack/
        # Hit 大概率缺，候选里放 Crawl 占位并在清单里标注。
        "states": {
            "Idle": ["Idle"], "Walk": ["Crawl", "Walk"],
            "Run": ["Run", "Crawl"],
            "Attack": ["Crawl"],
            "Hit": ["Idle"],
            "Death": ["Death"],
        },
    },
]

LOG_PREFIX = "[LD-AnimBP] "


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
# 网格/序列查找（候选链 + AssetRegistry 兜底，同 NPC 脚本口径）
# ============================================================================
def _registry_assets(root, class_name):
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


def find_mesh(row):
    lib = unreal.EditorAssetLibrary
    for path in row["candidates"]:
        try:
            if lib.does_asset_exist(path):
                asset = lib.load_asset(path)
                if asset is not None:
                    return asset, path
                log_warn("资产存在但加载失败：%s" % path)
        except Exception as exc:
            log_warn("查资产失败 %s：%s" % (path, exc))
    needle = row["model"].lower()
    hits = []
    for data in _registry_assets(row["root"], "SkeletalMesh"):
        name = str(data.asset_name)
        if needle in name.lower():
            hits.append(str(data.package_name))
    if hits:
        hits.sort()
        log_warn("模型 %s 未在候选路径命中，AssetRegistry 兜底命中 %s"
                 "（共 %d 个候选，请核对）" % (row["model"], hits[0],
                                              len(hits)))
        return lib.load_asset(hits[0]), hits[0]
    return None, None


def find_sequence(row, skeleton, seq_names):
    """按候选序列名探 AnimSequence，返回 (路径或None, 命中的序列名)。

    匹配：资产名恰为序列名、或以 _<序列名> 结尾（FBX 导入命名未
    实测）；名字含模型名优先防串人；有骨骼时按骨骼一致过滤，
    骨骼对不上的不采用（宁缺毋滥，清单里报缺）。"""
    skeleton_path = asset_path_of(skeleton) if skeleton is not None else None
    all_seqs = _registry_assets(row["root"], "AnimSequence")
    model_low = row["model"].lower()
    for seq_name in seq_names:
        hits = []
        for data in all_seqs:
            name = str(data.asset_name)
            low = name.lower()
            if low == seq_name.lower() or \
                    low.endswith("_" + seq_name.lower()):
                score = 0 if model_low in low else 1
                hits.append((score, str(data.package_name)))
        hits.sort()
        for _score, path in hits:
            if skeleton_path is None:
                return path, seq_name
            try:
                seq = unreal.EditorAssetLibrary.load_asset(path)
                seq_skel = get_prop(seq, "skeleton") if seq else None
            except Exception:
                seq_skel = None
            if seq_skel is not None and \
                    asset_path_of(seq_skel) == skeleton_path:
                return path, seq_name
        if hits:
            log_warn("%s 序列 %s 有候选但骨骼对不上/读不到，未采用：%s"
                     % (row["abp"], seq_name, [h[1] for h in hits]))
    return None, None


# ============================================================================
# ABP 壳创建 / 变量尝试 / 校验
# ============================================================================
def ensure_directory(path):
    lib = unreal.EditorAssetLibrary
    try:
        if not lib.does_directory_exist(path):
            lib.make_directory(path)
    except Exception as exc:
        log_warn("建目录失败 %s：%s" % (path, exc))


def ensure_anim_blueprint(row, skeleton):
    """建/取 ABP 壳并绑骨骼；返回 ABP 资产或 None。已有不动状态机。"""
    path = row["dir"] + "/" + row["abp"]
    lib = unreal.EditorAssetLibrary
    if lib.does_asset_exist(path):
        abp = lib.load_asset(path)
        if abp is None:
            log_error("AnimBP 存在但加载失败：%s" % path)
            return None
        bound = get_prop(abp, "target_skeleton")
        if bound is None and skeleton is not None:
            if set_prop(abp, "target_skeleton", skeleton, path):
                log("AnimBP 已存在，补绑骨骼：%s -> %s"
                    % (path, asset_path_of(skeleton)))
            else:
                log_warn("AnimBP %s 骨骼为空且补绑失败，打开后在 Class "
                         "Settings 手动指定 Target Skeleton=%s"
                         % (path, asset_path_of(skeleton)))
        elif bound is not None and skeleton is not None and \
                asset_path_of(bound) != asset_path_of(skeleton):
            log_warn("AnimBP %s 已绑骨骼 %s，与网格骨骼 %s 不一致，"
                     "脚本不改，请人工确认（状态机序列可能对不上）"
                     % (path, asset_path_of(bound),
                        asset_path_of(skeleton)))
        else:
            log("AnimBP 已存在，复用（状态机手改内容不动）：%s" % path)
        return abp
    factory_cls = getattr(unreal, "AnimBlueprintFactory", None)
    if factory_cls is None:
        log_error("unreal.AnimBlueprintFactory 不可用，无法建 %s；"
                  "手动建法：内容浏览器右键 Animation > Anim Blueprint，"
                  "选骨骼 %s 后命名 %s 放 %s"
                  % (path,
                     asset_path_of(skeleton) if skeleton else "（网格骨骼）",
                     row["abp"], row["dir"]))
        return None
    factory = factory_cls()
    set_prop(factory, "parent_class", unreal.AnimInstance,
             "AnimBlueprintFactory")
    if skeleton is not None:
        if not set_prop(factory, "target_skeleton", skeleton,
                        "AnimBlueprintFactory"):
            log_warn("ABP %s 未能绑骨骼 %s，打开后在 Class Settings "
                     "手动指定 Target Skeleton"
                     % (path, asset_path_of(skeleton)))
    tools = unreal.AssetToolsHelpers.get_asset_tools()
    abp = tools.create_asset(row["abp"], row["dir"],
                             unreal.AnimBlueprint, factory)
    if abp is None:
        log_error("创建 AnimBP 失败：%s（手动建法见上方）" % path)
        return None
    log("已创建 AnimBP 壳：%s（状态机须手动搭，见下方清单）" % path)
    return abp


def try_add_variables(abp, abp_name):
    """尝试用 BlueprintEditorLibrary 加成员变量；探不到接口返回 False。

    UE 官方 Python 对蓝图成员变量没有稳定公开接口，这里只做能力
    探测：有 add_member_variable 类方法才调，参数形态不对就放弃
    并列入手动清单，不硬凑。"""
    lib = getattr(unreal, "BlueprintEditorLibrary", None)
    adder = getattr(lib, "add_member_variable", None) if lib else None
    if adder is None:
        return False
    # 变量类型描述形态各版本不一（EdGraphPinType 构造未验证），
    # 逐个 try，任一失败整体放弃走手动，避免加出一半错类型变量。
    pin_type_cls = getattr(unreal, "EdGraphPinType", None)
    if pin_type_cls is None:
        return False
    try:
        for var_name, var_type, _default in VARIABLES:
            pin = pin_type_cls()
            set_prop(pin, "pin_category",
                     "float" if var_type == "float" else "bool", abp_name)
            adder(abp, var_name, pin)
    except Exception as exc:
        log_warn("%s 自动加变量失败（%s），改手动加（见清单）"
                 % (abp_name, exc))
        return False
    log("%s 已尝试自动加变量 %s，请打开核对类型/默认值"
        % (abp_name, [v[0] for v in VARIABLES]))
    return True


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


def print_manual_checklist(row, seq_paths, variables_done):
    """打印单个 ABP 的状态机手动接线清单（序列路径为实探结果）。"""
    log("-" * 60)
    log("手动接线清单 %s（%s/%s）：" % (row["abp"], row["dir"], row["abp"]))
    if variables_done:
        log("  1. 变量已尝试自动加，打开核对：%s"
            % "、".join("%s %s 默认 %s" % v for v in VARIABLES))
    else:
        log("  1. My Blueprint 面板手动加变量：%s"
            % "、".join("%s（%s，默认 %s）" % v for v in VARIABLES))
    log("  2. Event Graph：Event Blueprint Update Animation 里把 "
        "Owning Actor 的 Velocity 长度（Size）赋给 Speed；"
        "IsAttacking/IsDead 先留 bool 由战斗/生存蓝图事件置位，"
        "C++ 未暴露现成字段，不要臆造绑定。")
    log("  3. AnimGraph：右键 Add State Machine 命名 Locomotion，"
        "连到 Output Pose；双击进入建 6 个状态：")
    for state in ("Idle", "Walk", "Run", "Attack", "Hit", "Death"):
        path = seq_paths.get(state)
        if path:
            loop = "循环" if state in ("Idle", "Walk", "Run") else \
                "不循环（播完停最后一帧）" if state == "Death" else \
                "不循环"
            log("     - %s：放序列播放节点 %s（%s），连状态 Output"
                % (state, path, loop))
        else:
            log_warn("     - %s：未探到序列（候选 %s），先空状态占位；"
                     "检查导入是否勾 Import Animations，或内容浏览器"
                     "按名搜序列手动拖（骨骼对不上的不要硬接）"
                     % (state, "/".join(row["states"][state])))
    log("  4. 过渡条件照抄：")
    for src, dst, cond in TRANSITIONS:
        log("     - %s -> %s：%s" % (src, dst, cond))
    log("  5. Compile + Save；PIE 里看 Idle/Walk/Run 切换与 Attack/"
        "Hit/Death 是否触发。手机口径：远处感染者动画降频/LOD 在"
        "角色蓝图或 C++ 侧配（见 IntegrationChecklist），状态机内"
        "不要加逐帧重计算节点。")


def validate_animation_blueprints():
    """校验 ABP 壳/骨骼/序列齐缺，返回结果 dict（run_all 校验步用）。

    只读：不建资产、不改状态机。状态机内部接线 Python 读不到，
    本校验不宣称状态机已搭——那一项只能 PIE 目视确认。"""
    result = {"ok": True, "done": [], "failed": [], "manual": []}
    if unreal is None:
        result["ok"] = False
        result["failed"].append("无 unreal 环境，无法校验 AnimBP")
        return result
    for row in ABP_TABLE:
        path = row["dir"] + "/" + row["abp"]
        lib = unreal.EditorAssetLibrary
        if not lib.does_asset_exist(path):
            result["ok"] = False
            result["failed"].append("缺 AnimBP %s" % path)
            continue
        abp = lib.load_asset(path)
        skeleton = get_prop(abp, "target_skeleton") if abp else None
        if skeleton is None:
            result["ok"] = False
            result["failed"].append("%s 未绑 Target Skeleton" % path)
        mesh, _mesh_path = find_mesh(row)
        mesh_skel = get_prop(mesh, "skeleton") if mesh else None
        missing_states = []
        for state, seq_names in row["states"].items():
            seq_path, _hit = find_sequence(row, mesh_skel, seq_names)
            if seq_path is None:
                missing_states.append(state)
        if missing_states:
            result["manual"].append(
                "%s 缺序列状态 %s（手动确认导入/占位）"
                % (row["abp"], "/".join(missing_states)))
        result["done"].append("%s 壳就位%s" % (
            row["abp"], "、骨骼已绑" if skeleton is not None else ""))
    result["manual"].append(
        "5 个 ABP 状态机内部接线 Python 无法校验，须逐个打开确认"
        "6 状态+过渡、PIE 目视（见本脚本打印清单）")
    return result


# ============================================================================
# 主流程
# ============================================================================
def print_plan():
    for row in ABP_TABLE:
        log("计划 %s/%s 模型 %s 候选 %s 状态 %s"
            % (row["dir"], row["abp"], row["model"],
               " | ".join(row["candidates"]),
               {k: "/".join(v) for k, v in row["states"].items()}))
    log("变量 %s" % (VARIABLES,))
    for src, dst, cond in TRANSITIONS:
        log("过渡 %s -> %s：%s" % (src, dst, cond))


def main():
    """返回 {"ok","done","failed","manual"} 供 run_all_setup.py 汇总。"""
    result = {"ok": True, "done": [], "failed": [], "manual": []}
    if unreal is None:
        log("未检测到 unreal 模块（本机无 UE）：只打印计划，不创建 "
            "AnimBP。请到装 UE 5.5 的电脑在编辑器里运行。")
        print_plan()
        result["ok"] = False
        result["failed"].append("无 UE 环境，未创建 AnimBP（干跑）")
        return result

    # 预检：全部网格先探齐，缺任一整批中止不建一半。
    meshes = {}
    missing = []
    for row in ABP_TABLE:
        mesh, path = find_mesh(row)
        if mesh is None:
            missing.append("模型 %s，候选路径 %s（先跑 "
                           "import_cc0_assets.py 导入）"
                           % (row["model"],
                              " | ".join(row["candidates"])))
        else:
            meshes[row["abp"]] = (mesh, path)
            log("模型 %s -> %s" % (row["model"], path))
    if missing:
        result["ok"] = False
        result["failed"].extend(missing)
        log_error("预检失败，缺失 %d 项，整批中止（未创建任何 AnimBP）："
                  % len(missing))
        for line in missing:
            log_error("  缺失 " + line)
        return result

    ensure_directory(PLAYER_ANIM_DIR)
    ensure_directory(INFECTED_ANIM_DIR)

    for row in ABP_TABLE:
        mesh, _path = meshes[row["abp"]]
        skeleton = get_prop(mesh, "skeleton")
        if skeleton is None:
            log_warn("模型 %s 读不到 skeleton，ABP 无法绑骨骼，"
                     "序列骨骼过滤跳过" % row["model"])
        seq_paths = {}
        for state, seq_names in row["states"].items():
            seq_path, hit = find_sequence(row, skeleton, seq_names)
            seq_paths[state] = seq_path
            if seq_path:
                log("%s %s 序列：%s（命中名 %s）"
                    % (row["abp"], state, seq_path, hit))
            else:
                log_warn("%s %s 未探到序列（候选 %s）"
                         % (row["abp"], state, "/".join(seq_names)))
                result["manual"].append(
                    "%s %s 状态缺序列，手动确认/占位"
                    % (row["abp"], state))
        abp = ensure_anim_blueprint(row, skeleton)
        if abp is None:
            result["ok"] = False
            result["failed"].append("%s 创建失败" % row["abp"])
            continue
        variables_done = try_add_variables(abp, row["abp"])
        if not variables_done:
            result["manual"].append(
                "%s 手动加变量 Speed/IsAttacking/IsDead" % row["abp"])
        compile_and_save(abp, row["abp"])
        result["done"].append(row["abp"])
        print_manual_checklist(row, seq_paths, variables_done)

    result["manual"].append(
        "5 个 ABP 状态机手动接线（Idle/Walk/Run/Attack/Hit/Death "
        "+过渡，清单见上方日志），接完逐个 Compile+Save、PIE 目视")
    log("=" * 60)
    log("汇总：AnimBP 壳成功 %d / 失败 %d（共 %d）；状态机接线全部"
        "手动，见各清单" % (len(result["done"]), len(result["failed"]),
                            len(ABP_TABLE)))
    for line in result["failed"]:
        log_error("  失败 " + line)
    return result


# run_all_setup.py 以 LD_SUPPRESS_AUTORUN=True 载入后显式调 main()，
# 避免 exec 时自动跑一遍再被调一遍；单独 exec/命令行则直接跑。
if not globals().get("LD_SUPPRESS_AUTORUN"):
    main()

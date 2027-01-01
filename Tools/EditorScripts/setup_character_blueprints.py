# -*- coding: utf-8 -*-
"""
《最后曙光 LAST DAWN》UE5 安卓版 —— 主角/感染者蓝图装配脚本
============================================================

用途：从已导入的 Quaternius 骨骼网格生成主角与感染者蓝图，省掉
手工逐个建蓝图、选网格、调胶囊。产物：
    /Game/Characters/Player/BP_PlayerSurvivor
        父类 ALDPlayerCharacter（/Script/LastDawn.LDPlayerCharacter）
        网格 Characters_Shaun（AssetManifest §2.1 主角首选，正常人类）
    /Game/Infected/Blueprints/BP_Infected_Basic / _Chubby / _Arm /
        _Ribcage，父类 ALDInfectedCharacter，网格 Zombie_* 四种
NPC 蓝图已由 create_npc_blueprints.py 覆盖，本脚本不重复；
AnimBP 壳由 setup_animation_blueprints.py 建，本脚本把对应 ABP
指定到 Mesh 组件 anim_class（ABP 不存在时回退单节点播 Idle 并
警告，先跑动画脚本再跑本脚本可避免回退，run_all_setup.py 已排序）。

自动写入的 Class Defaults（CHARACTER_TABLE 表，改数值改表重跑）：
  - Mesh 组件：骨骼网格、anim_class（或单节点 Idle 回退）、
    相对 Z = -胶囊半高（脚底贴地）；旋转不动（ACharacter 默认
    Mesh yaw=-90，Quaternius 导入朝向未实测，编辑器逐个核对）。
  - 胶囊体：capsule_radius / capsule_half_height。主角 42/96 与
    C++ 构造 InitCapsuleSize(42,96) 同值显式写；感染者 C++ 未设
    胶囊（ACharacter 默认 34/88），各变体按体型给起始值：
    Basic 34/88、Chubby 48/88（胖）、Arm 38/92（异变臂高大）、
    Ribcage 34/45（爬行低矮）。均为起始值，须在编辑器对照网格
    目视微调（尤其 Ribcage 爬行姿态与胶囊是否罩得住）。
  - 感染者数值：attack_damage/attack_range/attack_cooldown 与
    CharacterMovement max_walk_speed，按变体给起始梯度（表内
    注释），真机平衡后再调；主角移速沿用 C++ WalkSpeed/
    SprintSpeed，脚本不改。
  - 感染者组件：只尝试加 ULDInfectedSpeciesComponent。
    ULDDamageReceiverComponent 已由 ALDInfectedCharacter 的 C++
    构造挂好（组件名 DamageReceiver，BeginPlay 有防重复守卫），
    蓝图不要重复加，本脚本也不再自动添加；要调弱点/抗性/掉落
    在蓝图里选中原生 DamageReceiver 改 Details（见
    Docs/InfectedBlueprints.md）。玩家同理：ALDPlayerCharacter
    C++ 构造已挂 DamageReceiver，本脚本不给玩家加任何组件。
    加种类组件走 SubobjectDataSubsystem 能力探测，API 不可用/
    失败则列入手动清单，不假装已加。种类组件的 Data
    （ULDInfectedData）/SpitProjectileClass、原生受击组件的
    掉落物类脚本不填（DataAsset 未建），手动清单里标注。
    若旧版脚本已给蓝图加过第二个 DamageReceiver，本脚本只
    检测并列入手动清单（删除 API 未验证，不自动删），请按
    Docs/InfectedBlueprints.md 第 4 节手动删除多余组件。

武器挂点 socket（说明 + 检测，不自动建）：
C++ 战斗组件把武器挂到名为 WeaponSocket 的骨骼插槽
（Source/LastDawn/Combat/LDCombatComponent.cpp 约定）。Quaternius
骨骼大概率没有这个 socket。脚本检测网格/骨骼已有 socket 名并
列出含 hand 的骨骼名打进日志；没有 WeaponSocket 时手动做：
  1. 打开主角骨骼资产（Shaun 的 Skeleton），Skeleton Tree 里
     找到右手骨（日志里含 hand 的骨名，常见 hand_r / Hand_R）；
  2. 右键该骨 > Add Socket，命名 WeaponSocket；
  3. 拖一把武器网格预览（/Game/Weapons/Imported/...），微调
     socket 的相对位置/旋转到握把贴手心、刃/枪口朝前；
  4. 保存骨骼。感染者不需要 WeaponSocket（徒手攻击）。
自动建 socket 的 Python API 未验证且位置必须目视微调，故不自动
建、不假装挂点已就绪——没建 socket 前武器会挂到原点/报错，
PIE 拿武器前必须先做这一步。

前置：C++ 已编译（父类存在）、已跑 import_cc0_assets.py 导入
网格；建议先跑 setup_animation_blueprints.py 建 ABP 壳。
任一父类/网格缺失预检整批中止并列全缺失路径，不建一半。
已启用 Python Editor Script Plugin。

用法（编辑器内）：
    exec(open(r"<工程路径>/Tools/EditorScripts/setup_character_blueprints.py",
              encoding="utf-8").read())
或命令行：
    UnrealEditor-Cmd.exe LastDawn.uproject -run=pythonscript ^
        -script="Tools/EditorScripts/setup_character_blueprints.py"
幂等：蓝图已存在则复用并把表内默认值重置后编译保存，事件图
不动；已有蓝图父类不对则警告跳过、不覆盖。重跑会覆盖细节面板
手改的上述默认值——改数值请改本表。

本机无 UE 编写，只过 py_compile 与无 unreal 干跑，未在编辑器实跑。
"""

try:
    import unreal
except ImportError:  # 本机无 UE 时允许干跑打印计划
    unreal = None

# ============================================================================
# 配置表（改映射/胶囊/数值改这里，重跑即生效）
# ============================================================================
PLAYER_BP_DIR = "/Game/Characters/Player"
INFECTED_BP_DIR = "/Game/Infected/Blueprints"
SURVIVOR_ROOT = "/Game/Characters/Imported/Quaternius_ZombieApocalypse"
INFECTED_ROOT = "/Game/Infected/Imported/Quaternius_ZombieApocalypse"
PREFER_SINGLE_WEAPON = True   # 主角优先 SingleWeapon glTF（9k~11k tris）
WEAPON_SOCKET_NAME = "WeaponSocket"  # Combat 组件约定，见文件头
ADD_INFECTED_COMPONENTS = True       # 尝试加种类组件（探测式）

# 只加种类组件：LDDamageReceiverComponent 已由 C++ 构造挂好，
# 蓝图不要重复加（见文件头与 Docs/InfectedBlueprints.md）。
INFECTED_COMPONENT_CLASSES = [
    "/Script/LastDawn.LDInfectedSpeciesComponent",
]


def _survivor_candidates(model):
    gltf = "%s/glTF/Characters_%s_SingleWeapon" % (SURVIVOR_ROOT, model)
    fbx = "%s/FBX/Characters_%s" % (SURVIVOR_ROOT, model)
    return [gltf, fbx] if PREFER_SINGLE_WEAPON else [fbx, gltf]


def _zombie_candidates(model):
    return ["%s/glTF/%s" % (INFECTED_ROOT, model),
            "%s/FBX/%s" % (INFECTED_ROOT, model)]


# 每行：蓝图名/目录/父类/模型/网格候选/ABP 路径/胶囊(半径,半高)/
# 感染者数值（主角为 None）。数值是起始梯度，真机平衡后改表重跑。
CHARACTER_TABLE = [
    {
        "bp": "BP_PlayerSurvivor", "dir": PLAYER_BP_DIR,
        "parent": "/Script/LastDawn.LDPlayerCharacter",
        "model": "Shaun", "root": SURVIVOR_ROOT,
        "candidates": _survivor_candidates("Shaun"),
        "abp": "/Game/Characters/Player/Anim/ABP_PlayerSurvivor",
        "capsule": (42.0, 96.0),  # 与 C++ InitCapsuleSize(42,96) 同值
        "infected_stats": None,   # 移速/生存沿用 C++，脚本不改
        "idle_seq_names": ["Idle"],
    },
    {
        "bp": "BP_Infected_Basic", "dir": INFECTED_BP_DIR,
        "parent": "/Script/LastDawn.LDInfectedCharacter",
        "model": "Zombie_Basic", "root": INFECTED_ROOT,
        "candidates": _zombie_candidates("Zombie_Basic"),
        "abp": "/Game/Infected/Anim/ABP_Infected_Basic",
        "capsule": (34.0, 88.0),
        # (attack_damage, attack_range, attack_cooldown, max_walk_speed)
        "infected_stats": (12.0, 180.0, 1.2, 380.0),  # = C++ 默认值
        "idle_seq_names": ["Idle"],
    },
    {
        "bp": "BP_Infected_Chubby", "dir": INFECTED_BP_DIR,
        "parent": "/Script/LastDawn.LDInfectedCharacter",
        "model": "Zombie_Chubby", "root": INFECTED_ROOT,
        "candidates": _zombie_candidates("Zombie_Chubby"),
        "abp": "/Game/Infected/Anim/ABP_Infected_Chubby",
        "capsule": (48.0, 88.0),  # 胖型加宽
        "infected_stats": (18.0, 170.0, 1.5, 300.0),  # 慢而重
        "idle_seq_names": ["Idle"],
    },
    {
        "bp": "BP_Infected_Arm", "dir": INFECTED_BP_DIR,
        "parent": "/Script/LastDawn.LDInfectedCharacter",
        "model": "Zombie_Arm", "root": INFECTED_ROOT,
        "candidates": _zombie_candidates("Zombie_Arm"),
        "abp": "/Game/Infected/Anim/ABP_Infected_Arm",
        "capsule": (38.0, 92.0),
        "infected_stats": (16.0, 200.0, 1.1, 430.0),  # 臂长攻距大、快
        "idle_seq_names": ["Idle"],
    },
    {
        "bp": "BP_Infected_Ribcage", "dir": INFECTED_BP_DIR,
        "parent": "/Script/LastDawn.LDInfectedCharacter",
        "model": "Zombie_Ribcage", "root": INFECTED_ROOT,
        "candidates": _zombie_candidates("Zombie_Ribcage"),
        "abp": "/Game/Infected/Anim/ABP_Infected_Ribcage",
        "capsule": (34.0, 45.0),  # 爬行低矮，须目视核对网格罩得住
        "infected_stats": (10.0, 150.0, 0.9, 320.0),  # 低伤高频
        "idle_seq_names": ["Idle", "Crawl"],
    },
]

LOG_PREFIX = "[LD-CharBP] "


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
# 网格/序列查找（候选链 + AssetRegistry 兜底）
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
    hits = [str(d.package_name)
            for d in _registry_assets(row["root"], "SkeletalMesh")
            if needle in str(d.asset_name).lower()]
    if hits:
        hits.sort()
        log_warn("模型 %s 未在候选路径命中，AssetRegistry 兜底命中 %s"
                 "（共 %d 个候选，请核对）" % (row["model"], hits[0],
                                              len(hits)))
        return lib.load_asset(hits[0]), hits[0]
    return None, None


def find_idle_sequence(row, skeleton):
    skeleton_path = asset_path_of(skeleton) if skeleton is not None else None
    model_low = row["model"].lower()
    for seq_name in row["idle_seq_names"]:
        hits = []
        for data in _registry_assets(row["root"], "AnimSequence"):
            low = str(data.asset_name).lower()
            if low == seq_name.lower() or \
                    low.endswith("_" + seq_name.lower()):
                hits.append((0 if model_low in low else 1,
                             str(data.package_name)))
        hits.sort()
        for _score, path in hits:
            if skeleton_path is None:
                return path
            try:
                seq = unreal.EditorAssetLibrary.load_asset(path)
                seq_skel = get_prop(seq, "skeleton") if seq else None
            except Exception:
                seq_skel = None
            if seq_skel is not None and \
                    asset_path_of(seq_skel) == skeleton_path:
                return path
    return None


# ============================================================================
# 蓝图创建与 CDO 写入
# ============================================================================
def ensure_directory(path):
    lib = unreal.EditorAssetLibrary
    try:
        if not lib.does_directory_exist(path):
            lib.make_directory(path)
    except Exception as exc:
        log_warn("建目录失败 %s：%s" % (path, exc))


def load_class(path):
    try:
        return unreal.load_class(None, path)
    except Exception as exc:
        log_warn("load_class 失败 %s：%s" % (path, exc))
        return None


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


def ensure_blueprint(row, parent_cls):
    path = row["dir"] + "/" + row["bp"]
    lib = unreal.EditorAssetLibrary
    if lib.does_asset_exist(path):
        bp = lib.load_asset(path)
        if bp is None:
            log_error("蓝图存在但加载失败：%s" % path)
            return None
        existing_parent = get_prop(bp, "parent_class")
        if existing_parent is not None and \
                asset_path_of(existing_parent) != row["parent"]:
            log_error("已有资产 %s 父类是 %s，不是 %s，跳过不覆盖；"
                      "确认无用后手动删除再重跑"
                      % (path, asset_path_of(existing_parent),
                         row["parent"]))
            return None
        log("蓝图已存在，复用并重置默认值：%s" % path)
        return bp
    factory = unreal.BlueprintFactory()
    set_prop(factory, "parent_class", parent_cls, "BlueprintFactory")
    tools = unreal.AssetToolsHelpers.get_asset_tools()
    bp = tools.create_asset(row["bp"], row["dir"], unreal.Blueprint,
                            factory)
    if bp is None:
        log_error("创建蓝图失败：%s（父类 %s；父类是否 Blueprintable、"
                  "C++ 是否已编译？）" % (path, row["parent"]))
        return None
    log("已创建蓝图：%s" % path)
    return bp


def get_component(cdo, prop_name, comp_cls, label):
    comp = get_prop(cdo, prop_name)
    if comp is not None:
        return comp
    try:
        comps = cdo.get_components_by_class(comp_cls)
    except Exception as exc:
        log_warn("%s 取组件 %s 失败：%s" % (label, prop_name, exc))
        return None
    return comps[0] if comps else None


def apply_defaults(row, bp, mesh, idle_seq_path):
    """写网格/动画/胶囊/感染者数值到 CDO。返回 (关键项OK, 手动项列表)。"""
    label = asset_path_of(bp)
    manual = []
    cdo = get_cdo(bp)
    if cdo is None:
        log_error("%s 取不到 CDO，默认值未写入" % label)
        return False, manual
    radius, half_height = row["capsule"]

    # --- 胶囊体 ---
    capsule = get_component(cdo, "capsule_component",
                            unreal.CapsuleComponent, label)
    if capsule is not None:
        ok_r = set_prop(capsule, "capsule_radius", radius, label)
        ok_h = set_prop(capsule, "capsule_half_height", half_height,
                        label)
        if ok_r and ok_h:
            log("%s 胶囊半径 %.0f / 半高 %.0f" % (label, radius,
                                                  half_height))
        else:
            manual.append("%s 胶囊手动设半径 %.0f 半高 %.0f"
                          % (row["bp"], radius, half_height))
    else:
        log_warn("%s 找不到 CapsuleComponent" % label)
        manual.append("%s 胶囊手动设半径 %.0f 半高 %.0f"
                      % (row["bp"], radius, half_height))

    # --- 网格 + 动画 ---
    comp = get_component(cdo, "mesh", unreal.SkeletalMeshComponent,
                         label)
    if comp is None:
        log_error("%s CDO 上找不到 SkeletalMeshComponent" % label)
        return False, manual
    mesh_ok = set_prop(comp, "skeletal_mesh_asset", mesh, label)
    if not mesh_ok:
        mesh_ok = set_prop(comp, "skeletal_mesh", mesh, label)
    if not mesh_ok:
        log_error("%s 网格指定失败，请在蓝图 Mesh 组件手动选 %s"
                  % (label, asset_path_of(mesh)))
        manual.append("%s Mesh 组件手动选网格 %s"
                      % (row["bp"], asset_path_of(mesh)))
    set_prop(comp, "relative_location",
             unreal.Vector(0.0, 0.0, -half_height), label)
    # 旋转不改：ACharacter 默认 Mesh yaw=-90；导入朝向未实测，
    # 编辑器里逐个确认面朝 +X（角色前进方向），不对再改表外手动调。

    anim_done = False
    lib = unreal.EditorAssetLibrary
    if lib.does_asset_exist(row["abp"]):
        abp = lib.load_asset(row["abp"])
        abp_cls = get_generated_class(abp) if abp is not None else None
        if abp_cls is not None:
            try:
                set_prop(comp, "animation_mode",
                         unreal.AnimationMode.ANIMATION_BLUEPRINT, label)
            except Exception as exc:
                log_warn("%s 设 animation_mode 失败：%s" % (label, exc))
            anim_done = set_prop(comp, "anim_class", abp_cls, label)
            if anim_done:
                log("%s anim_class -> %s（状态机接线见动画脚本清单）"
                    % (label, row["abp"]))
            else:
                manual.append("%s Mesh 组件手动设 Anim Class=%s_C"
                              % (row["bp"], row["abp"]))
    else:
        log_warn("%s 的 AnimBP 不存在：%s（先跑 "
                 "setup_animation_blueprints.py 再重跑本脚本）"
                 % (label, row["abp"]))
        manual.append("%s 缺 AnimBP %s，先跑动画脚本后重跑本脚本"
                      % (row["bp"], row["abp"]))
    if not anim_done and idle_seq_path:
        try:
            seq = lib.load_asset(idle_seq_path)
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
        log_warn("%s 未指定动画，进游戏将是绑定姿势；手动装配见"
                 "动画脚本清单" % label)
        manual.append("%s 未指定动画，手动设 Anim Class 或单节点 Idle"
                      % row["bp"])

    # --- 感染者数值 ---
    stats = row["infected_stats"]
    if stats is not None:
        damage, attack_range, cooldown, walk_speed = stats
        set_prop(cdo, "attack_damage", damage, label)
        set_prop(cdo, "attack_range", attack_range, label)
        set_prop(cdo, "attack_cooldown", cooldown, label)
        movement = get_component(cdo, "character_movement",
                                 unreal.CharacterMovementComponent,
                                 label)
        if movement is not None:
            set_prop(movement, "max_walk_speed", walk_speed, label)
        log("%s 感染者数值：伤害 %.0f 距离 %.0f 冷却 %.1f 移速 %.0f"
            "（起始值，真机平衡后改表）"
            % (label, damage, attack_range, cooldown, walk_speed))
    return mesh_ok, manual


# ============================================================================
# 感染者组件（探测式添加）与 WeaponSocket 检测
# ============================================================================
def try_add_infected_components(row, bp):
    """尝试给感染者蓝图加种类组件，返回手动项列表（空=已加齐）。

    只加 LDInfectedSpeciesComponent；LDDamageReceiverComponent
    已由 C++ 构造挂好，绝不自动添加。顺带只读检测旧版脚本可能
    留下的重复 DamageReceiver（>1 个），检测到只列手动清单、
    不自动删（删除组件的 Python API 未验证，手动删见
    Docs/InfectedBlueprints.md 第 4 节）。

    UE5 的 SubobjectDataSubsystem 是加蓝图组件的官方路径，但
    Python 侧参数形态（AddNewSubobjectParams 构造、句柄类型）
    未在本机验证，故全程能力探测+try：任一步失败就整项转手动，
    已加上的组件靠类名查重不重复加。"""
    manual = []
    cdo = get_cdo(bp)
    existing = set()
    receiver_count = 0
    if cdo is not None:
        try:
            for comp in cdo.get_components_by_class(
                    unreal.ActorComponent) or []:
                class_name = comp.get_class().get_name()
                existing.add(class_name)
                if class_name == "LDDamageReceiverComponent":
                    receiver_count += 1
        except Exception:
            pass
    if receiver_count > 1:
        log_warn("%s 有 %d 个 LDDamageReceiverComponent（C++ 原生应"
                 "只有 1 个），多余的须手动删除"
                 % (row["bp"], receiver_count))
        manual.append(
            "%s 手动删除多余的 LDDamageReceiverComponent（只保留 "
            "C++ 原生 DamageReceiver，配置先迁到原生组件 Details；"
            "见 Docs/InfectedBlueprints.md 第 4 节）" % row["bp"])
    elif receiver_count == 1:
        log("%s 已有 C++ 原生 DamageReceiver，不重复添加"
            % row["bp"])
    if not ADD_INFECTED_COMPONENTS:
        manual.append("%s 手动加组件 %s（开关已关；受击组件 C++ "
                      "已挂，不要手动加）"
                      % (row["bp"],
                         " + ".join(INFECTED_COMPONENT_CLASSES)))
        return manual
    subsystem = None
    try:
        subsystem = unreal.get_engine_subsystem(
            unreal.SubobjectDataSubsystem)
    except Exception:
        subsystem = None
    for class_path in INFECTED_COMPONENT_CLASSES:
        class_name = class_path.rsplit(".", 1)[-1]
        if class_name in existing:
            log("%s 已有组件 %s，跳过" % (row["bp"], class_name))
            continue
        comp_cls = load_class(class_path)
        if comp_cls is None:
            manual.append("%s 组件类 %s 不存在（C++ 未编译？），编译后"
                          "重跑或手动加" % (row["bp"], class_path))
            continue
        added = False
        if subsystem is not None:
            try:
                handles = subsystem.gather_subobject_data_for_blueprint(
                    bp)
                params_cls = getattr(unreal, "AddNewSubobjectParams",
                                     None)
                if handles and params_cls is not None:
                    params = params_cls()
                    set_prop(params, "parent_handle", handles[0],
                             row["bp"])
                    set_prop(params, "new_class", comp_cls, row["bp"])
                    set_prop(params, "blueprint_context", bp, row["bp"])
                    _handle, fail_reason = subsystem.add_new_subobject(
                        params)
                    added = not str(fail_reason or "")
                    if not added:
                        log_warn("%s 加组件 %s 被拒：%s"
                                 % (row["bp"], class_name, fail_reason))
            except Exception as exc:
                log_warn("%s 加组件 %s 失败：%s" % (row["bp"], class_name,
                                                    exc))
        if added:
            log("%s 已加组件 %s" % (row["bp"], class_name))
        else:
            manual.append(
                "%s 手动加组件 %s（蓝图 Components 面板 Add）；"
                "种类组件填 Data/SpitProjectileClass；掉落物类 "
                "ALDLootDrop 填在 C++ 原生 DamageReceiver 的 "
                "Details 上，不要为此再加受击组件（见 "
                "Combat/README 集成点 2）"
                % (row["bp"], class_name))
    return manual


def check_weapon_socket(row, mesh):
    """检测 WeaponSocket 与手部骨名，返回手动项列表。只检测不建。"""
    manual = []
    socket_names = []
    for holder in (mesh, get_prop(mesh, "skeleton")):
        if holder is None:
            continue
        for sock in get_prop(holder, "sockets") or []:
            name = get_prop(sock, "socket_name")
            if name is not None:
                socket_names.append(str(name))
    if WEAPON_SOCKET_NAME in socket_names:
        log("%s 已有 %s 插槽（已有 socket：%s），仍须目视微调位置"
            % (row["bp"], WEAPON_SOCKET_NAME, socket_names))
        manual.append("%s %s 位置目视微调（握把贴手心）"
                      % (row["bp"], WEAPON_SOCKET_NAME))
        return manual
    hand_bones = []
    skeleton = get_prop(mesh, "skeleton")
    # 骨名枚举 API 形态不一，逐路探测，探不到不报错、清单里说明。
    for getter in ("get_bone_names", "get_all_bone_names"):
        fn = getattr(skeleton, getter, None) if skeleton else None
        if fn is None:
            continue
        try:
            hand_bones = [str(b) for b in fn()
                          if "hand" in str(b).lower()]
            break
        except Exception:
            continue
    log_warn("%s 无 %s 插槽（已有 socket：%s；含 hand 的骨：%s）。"
             "手动建法见脚本头注释：骨骼资产右手骨 Add Socket 命名 "
             "%s 并微调，没建前武器挂点不成立"
             % (row["bp"], WEAPON_SOCKET_NAME,
                socket_names or "无", hand_bones or "探不到（打开骨骼"
                "资产在 Skeleton Tree 里找右手骨）", WEAPON_SOCKET_NAME))
    manual.append("%s 手动建 %s 插槽（右手骨 %s）并微调位置"
                  % (row["bp"], WEAPON_SOCKET_NAME,
                     "/".join(hand_bones) if hand_bones else "见骨骼资产"))
    return manual


# ============================================================================
# 主流程
# ============================================================================
def print_plan():
    for row in CHARACTER_TABLE:
        log("计划 %s/%s 父类 %s 模型 %s 候选 %s ABP %s 胶囊 %s 数值 %s"
            % (row["dir"], row["bp"], row["parent"], row["model"],
               " | ".join(row["candidates"]), row["abp"],
               row["capsule"], row["infected_stats"]))


def main():
    """返回 {"ok","done","failed","manual"} 供 run_all_setup.py 汇总。"""
    result = {"ok": True, "done": [], "failed": [], "manual": []}
    if unreal is None:
        log("未检测到 unreal 模块（本机无 UE）：只打印计划，不创建蓝图。"
            "请到装 UE 5.5 的电脑在编辑器里运行。")
        print_plan()
        result["ok"] = False
        result["failed"].append("无 UE 环境，未创建角色蓝图（干跑）")
        return result

    # 预检：父类 + 全部网格，缺任一整批中止。
    parents = {}
    meshes = {}
    missing = []
    for row in CHARACTER_TABLE:
        if row["parent"] not in parents:
            parents[row["parent"]] = load_class(row["parent"])
            if parents[row["parent"]] is None:
                missing.append("父类 %s（C++ 未编译？先在 UE 里编译工程）"
                               % row["parent"])
        mesh, path = find_mesh(row)
        if mesh is None:
            missing.append("模型 %s，候选路径 %s（先跑 "
                           "import_cc0_assets.py 导入）"
                           % (row["model"],
                              " | ".join(row["candidates"])))
        else:
            meshes[row["bp"]] = (mesh, path)
            log("模型 %s -> %s" % (row["model"], path))
    if missing:
        result["ok"] = False
        result["failed"].extend(missing)
        log_error("预检失败，缺失 %d 项，整批中止（未创建任何蓝图）："
                  % len(missing))
        for line in missing:
            log_error("  缺失 " + line)
        return result

    ensure_directory(PLAYER_BP_DIR)
    ensure_directory(INFECTED_BP_DIR)

    for row in CHARACTER_TABLE:
        mesh, _path = meshes[row["bp"]]
        skeleton = get_prop(mesh, "skeleton")
        idle_path = find_idle_sequence(row, skeleton)
        bp = ensure_blueprint(row, parents[row["parent"]])
        if bp is None:
            result["ok"] = False
            result["failed"].append("%s 创建/复用失败" % row["bp"])
            continue
        ok, manual = apply_defaults(row, bp, mesh, idle_path)
        result["manual"].extend(manual)
        if row["infected_stats"] is not None:
            result["manual"].extend(
                try_add_infected_components(row, bp))
        else:
            result["manual"].extend(check_weapon_socket(row, mesh))
        compile_and_save(bp, row["bp"])
        if ok:
            result["done"].append(row["bp"])
        else:
            result["ok"] = False
            result["failed"].append("%s 默认值写入不完整" % row["bp"])

    result["manual"].append(
        "逐个打开 BP_PlayerSurvivor/BP_Infected_* 核对网格朝向"
        "（面朝前进方向）、脚底贴地、胶囊罩体（尤其 Ribcage 爬行）")
    result["manual"].append(
        "GameMode/关卡引用切换：Player Pawn 类指向 BP_PlayerSurvivor、"
        "刷怪/预置感染者指向 BP_Infected_*（现关卡脚本摆 C++ 真类，"
        "真类无网格；切换另开一批核对查存量逻辑，本脚本不改关卡）")
    log("=" * 60)
    log("汇总：角色蓝图成功 %d / 失败 %d（共 %d）"
        % (len(result["done"]), len(result["failed"]),
           len(CHARACTER_TABLE)))
    for line in result["failed"]:
        log_error("  失败 " + line)
    if result["manual"]:
        log("仍需手动（%d 项）：" % len(result["manual"]))
        for line in result["manual"]:
            log("  手动 " + line)
    return result


# run_all_setup.py 以 LD_SUPPRESS_AUTORUN=True 载入后显式调 main()。
if not globals().get("LD_SUPPRESS_AUTORUN"):
    main()

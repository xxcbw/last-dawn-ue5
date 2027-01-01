# -*- coding: utf-8 -*-
"""
《最后曙光》UE5 快速旅行路牌摆放（营地一牌 + 七区区口各一，幂等）。

用法（编辑器内，先打开目标关卡，如 /Game/Maps/L_Main）：
    Window > Developer Tools > Output Log，底部 Python 输入框执行：
    exec(open(r"<工程路径>/Tools/Level/place_fast_travel_signs.py",
              encoding="utf-8").read())
或命令行（无界面）：
    UnrealEditor-Cmd.exe LastDawn.uproject -run=pythonscript
        -script="Tools/Level/place_fast_travel_signs.py"
命令行模式下本脚本会先打开 LEVEL_PATH 再摆放保存；编辑器内
若已打开别的关卡，则在当前关卡摆放（不强行切关卡，防丢未保存
修改），日志会报当前关卡名请人工核对。

摆放内容：ALDFastTravelSign ×8（营地牌 FT_CAMP/ZONE_CAMP
一牌 + 营地外七区各一，玩家可从任意已解锁区牌直传回营；
夜间/夜袭/战斗禁传对回营同样生效，C++ 规则不分方向）。
营地牌同坐标亦由 create_main_level.py 的
_place_camp_fast_travel_sign 幂等补摆（label/tag 完全一致，
L_Main 内两脚本谁先跑都不重复；LD_Camp01 只靠 create 脚本
那一份，校验 ld_validate_camp01.py 对营地牌恰好 1 个 FAIL
把关）。坐标来源（真实值，非编造）：区中心抄自
Tools/EditorScripts/create_main_level.py 的 STRONGHOLD_PLACEMENTS
（该脚本 import 即执行 main()，不能 import 复用，故在此抄表；
改据点坐标须两处同步）。路牌不摆区中心（据点感染者堆里），
摆在区中心朝营地（原点篝火）方向偏移 SIGN_OFFSET_FROM_CENTER
处作「区口」，yaw 朝营地（板面朝来路、传送落点在牌前营地侧）；
Z=0 贴骨架地面（据点盒中心 Z=200 是盒中心、不是地面）。
⚠️ 偏移点未经地形/建筑核对：正式地形/建筑落位后须在编辑器里
逐牌确认不埋墙、不悬空、不挡主路，手工挪过的位置重跑本脚本
不会被挪回（幂等只补 tag/校正 Id 类属性，不动已存在 Actor）。

幂等口径（同 create_main_level.py）：按 label / 唯一 tag 查存量，
重复跑不重复摆放；真类未编译时摆 TargetPoint 占位标记保住
位置/label/tag，编译后重跑自动替换成真类；已存在的真类只
校正 sign_id/zone_id/display_name（脚本表为准，防手工改偏
串档）与补 tag/文件夹。
"""
import math

import unreal

LOG = "[LastDawn][FastTravel] "
LEVEL_PATH = "/Game/Maps/L_Main"
SIGN_CLASS_PATH = "/Script/LastDawn.LDFastTravelSign"
PLACEHOLDER_TAG = "LD_PlaceholderMarker"  # 与 create_main_level.py 同口径
FOLDER = "LD/FastTravel"

# 区中心朝营地（原点）偏移距离（cm）：据点盒半长 1500，偏移
# 1600 约在盒缘外侧区口，玩家进区先解锁、再决定打不打据点。
SIGN_OFFSET_FROM_CENTER = 1600.0

# (SignId, ZoneId, 区域名, 区中心坐标)；区中心抄自
# create_main_level.py STRONGHOLD_PLACEMENTS（Z 为盒中心 200，
# 本脚本只取 XY 算区口、Z 另取地面 0）。区域名口径同
# LDWorldMapWidget 八区名单 / Docs/Story.md §2。
ZONE_CENTERS = [
    ("FT_RUIN",     "ZONE_RUIN",     "沉陷街区",   (6500.0, -4500.0)),
    ("FT_FOREST",   "ZONE_FOREST",   "灰杉林",     (-6000.0, 5200.0)),
    ("FT_RIVER",    "ZONE_RIVER",    "浊水河滩",   (-5200.0, -6200.0)),
    ("FT_FACTORY",  "ZONE_FACTORY",  "熔炉工业区", (4500.0, 7800.0)),
    ("FT_HOSPITAL", "ZONE_HOSPITAL", "静默医院",   (8200.0, -800.0)),
    ("FT_STATION",  "ZONE_STATION",  "终点车站",   (-8200.0, 800.0)),
    ("FT_CORE",     "ZONE_CORE",     "尘幕之心",   (8200.0, 8200.0)),
]

# 营地牌（直传回营目的地）：不走区中心偏移（营地中心即篝火
# 原点，偏移公式无方向），显式选点。坐标由现有营地常量推导
# （create_main_level.py：篝火 CAMPFIRE_LOCATION=(0,0,0)、
# 出生点 PLAYER_START_LOCATION=(-1250,0,130)、工作台
# (420,-420)、床铺 (420,420)、沈伯 (-320,-260)、伙伴犬
# (-700,350)、章节触发 CH2 盒 (-550,500) 半长 300）：
# 取篝火西南侧 (-650,-350,0)，距篝火约 738cm（不挡篝火本体/
# 烹饪站位）、距出生点约 695cm 且偏离出生通道（y=0）350cm
# （不挡出生进营路线；解锁半径 600，玩家自出生点走向篝火
# 途中自然解锁，不在出生瞬间自动解锁）、距最近 NPC 沈伯约
# 342cm、距 CH2 触发盒约 856cm（盒外）。yaw=28.3 板面朝篝火
# （atan2(350,650)≈28.3°），传送落点在牌前 220cm 处约
# (-456,-246)，距篝火约 518cm，不落进篝火/出生通道。
# ⚠️ 待编辑器核对：正式营地建筑/围墙/散布落位后确认不埋墙、
# 不悬空、不挡南门进出；与 create_main_level.py 的
# CAMP_FAST_TRAVEL_SIGN_* 常量须两处同步（改一处改两处）。
# (SignId, ZoneId, 区域名, 坐标, yaw)
CAMP_SIGN = ("FT_CAMP", "ZONE_CAMP", "晨光营地",
             (-650.0, -350.0, 0.0), 28.3)


def log(msg):
    unreal.log(LOG + msg)


def sign_placement(center_xy):
    """区口坐标 + 朝营地 yaw：中心朝原点偏移，板面（+X）朝营地。"""
    cx, cy = center_xy
    dist = math.hypot(cx, cy)
    if dist < 1.0:  # 区中心在原点时不偏移（营地牌走 CAMP_SIGN 显式选点，不经此）
        return (cx, cy, 0.0), 180.0
    ux, uy = -cx / dist, -cy / dist  # 朝营地方向单位向量
    location = (cx + ux * SIGN_OFFSET_FROM_CENTER,
                cy + uy * SIGN_OFFSET_FROM_CENTER, 0.0)
    yaw = math.degrees(math.atan2(uy, ux))
    return location, yaw


# ----------------------------------------------------------------------------
# 幂等摆放小工具（自带一份，不 import create_main_level.py——
# 它 import 即跑 main() 会重建/补齐整关；写法与其一致）。
# ----------------------------------------------------------------------------
def _actor_label(actor):
    try:
        return actor.get_actor_label()
    except Exception:  # noqa: BLE001 - 拿不到 label 就当无名
        return ""


def _actor_tags(actor):
    try:
        return [str(t) for t in actor.get_editor_property("tags")]
    except Exception:  # noqa: BLE001
        return []


def _actor_class_name(actor):
    try:
        return actor.get_class().get_name()
    except Exception:  # noqa: BLE001
        return ""


def _all_level_actors():
    subsystem = unreal.get_editor_subsystem(unreal.EditorActorSubsystem)
    if subsystem is not None:
        try:
            return list(subsystem.get_all_level_actors())
        except Exception as exc:  # noqa: BLE001
            unreal.log_warning(LOG + "枚举关卡 Actor 失败，幂等查存量不可用: %s" % exc)
    return []


def find_existing(label, unique_tags):
    """按 label 或任一唯一 tag 找已摆放的 Actor（手工改过 label 也能认 tag）。"""
    for actor in _all_level_actors():
        if label and _actor_label(actor) == label:
            return actor
        tags = _actor_tags(actor)
        if any(t in tags for t in unique_tags):
            return actor
    return None


def apply_tags_and_folder(actor, tags, folder):
    """补齐缺失 tag（不删已有）+ 设文件夹；失败只警告不中断。"""
    if actor is None:
        return
    try:
        merged = _actor_tags(actor)
        for tag in tags:
            if tag not in merged:
                merged.append(tag)
        actor.set_editor_property("tags", [unreal.Name(t) for t in merged])
    except Exception as exc:  # noqa: BLE001
        unreal.log_warning(LOG + "打 tag 失败 %s: %s" % (_actor_label(actor), exc))
    if folder:
        try:
            actor.set_folder_path(unreal.Name(folder))
        except Exception:  # noqa: BLE001 - 文件夹只是整理用
            pass


def spawn(cls, location, yaw, label):
    """优先 EditorActorSubsystem，回退 EditorLevelLibrary。"""
    rotation = unreal.Rotator(pitch=0.0, yaw=float(yaw), roll=0.0)
    actor = None
    subsystem = unreal.get_editor_subsystem(unreal.EditorActorSubsystem)
    if subsystem is not None:
        actor = subsystem.spawn_actor_from_class(cls, location, rotation)
    if actor is None and hasattr(unreal, "EditorLevelLibrary"):
        actor = unreal.EditorLevelLibrary.spawn_actor_from_class(
            cls, location, rotation)
    if actor is not None and label:
        actor.set_actor_label(label)
    return actor


def _destroy_actor(actor):
    subsystem = unreal.get_editor_subsystem(unreal.EditorActorSubsystem)
    if subsystem is not None:
        try:
            return bool(subsystem.destroy_actor(actor))
        except Exception as exc:  # noqa: BLE001
            unreal.log_warning(LOG + "删除占位标记失败 %s: %s"
                               % (_actor_label(actor), exc))
    return False


def ensure_actor(cls, location, label, tags, folder, yaw, unique_tags):
    """
    幂等摆放一个 Actor，返回 (actor, 状态)：
      "existing"    已存在（真类或手工摆的），不挪动，只补 tag/文件夹；
      "created"     新摆的真类；
      "placeholder" 真类不可用，新摆/已有占位标记；
      "replaced"    旧占位标记已替换成真类（先摆真类成功才删标记）；
      "failed"      摆放失败。
    """
    existing = find_existing(label, unique_tags)
    if existing is not None:
        is_placeholder = PLACEHOLDER_TAG in _actor_tags(existing)
        if not (is_placeholder and cls is not None):
            apply_tags_and_folder(existing, tags, folder)
            log("已存在，跳过摆放: %s（%s）" % (label, _actor_class_name(existing)))
            return existing, ("placeholder" if is_placeholder else "existing")
        actor = spawn(cls, location, yaw, label)
        if actor is None:
            unreal.log_warning(LOG + "真类摆放失败，保留占位标记: " + label)
            return existing, "placeholder"
        apply_tags_and_folder(actor, tags, folder)
        if not _destroy_actor(existing):
            unreal.log_warning(LOG + "占位标记删除失败，关卡里会多一个标记，"
                               "请手动删旧标记: " + label)
        log("占位标记已替换为真类: %s（%s）" % (label, _actor_class_name(actor)))
        return actor, "replaced"

    if cls is not None:
        actor = spawn(cls, location, yaw, label)
        if actor is None:
            unreal.log_error(LOG + "摆放失败: " + label)
            return None, "failed"
        apply_tags_and_folder(actor, tags, folder)
        log("已摆放: %s（%s）@ (%.0f, %.0f, %.0f) yaw=%.0f"
            % (label, _actor_class_name(actor),
               location.x, location.y, location.z, yaw))
        return actor, "created"

    marker = spawn(unreal.TargetPoint, location, yaw, label)
    if marker is None:
        unreal.log_error(LOG + "占位标记摆放失败: " + label)
        return None, "failed"
    apply_tags_and_folder(marker, list(tags) + [PLACEHOLDER_TAG], folder)
    unreal.log_warning(LOG + "真类不可用，先摆占位标记: %s"
                       "（编译 C++ 后重跑本脚本自动替换）" % label)
    return marker, "placeholder"


def try_load_class(path):
    """探测类是否存在：不存在/未编译返回 None，不打 load_class 的警告。"""
    try:
        return unreal.load_class(None, path)
    except Exception:  # noqa: BLE001 - 探测失败按不存在处理
        return None


def _try_set_property(actor, prop, value, label):
    """容错写编辑器属性：失败只警告（保持 C++ 默认/现值），不中断摆放。"""
    try:
        actor.set_editor_property(prop, value)
        return True
    except Exception as exc:  # noqa: BLE001 - 属性名随类版本差异时兜底
        unreal.log_warning(LOG + "%s 属性 %s 设置失败"
                           "（保持 C++ 默认/现值）: %s" % (label, prop, exc))
        return False


def _try_set_and_verify(actor, prop, value, label):
    """容错写属性并回读校正漂移（SignId/ZoneId 存档对号，填错串档）。"""
    if not _try_set_property(actor, prop, value, label):
        return False
    try:
        actual = actor.get_editor_property(prop)
    except Exception as exc:  # noqa: BLE001 - 写成功读不到，按警告处理
        unreal.log_warning(LOG + "%s 属性 %s 已写入但回读失败"
                           "（请在细节面板核对）: %s" % (label, prop, exc))
        return False
    if str(actual) != str(value):
        unreal.log_warning(LOG + "%s 属性 %s 回读漂移：期望 %s，实际 %s，"
                           "请在细节面板手动改对" % (label, prop, value, actual))
        return False
    return True


def _set_display_name(actor, display_name, label):
    """DisplayName 是 FText：先按 str 写，失败再试 unreal.Text 包装。"""
    try:
        actor.set_editor_property("display_name", display_name)
        return
    except Exception:  # noqa: BLE001
        pass
    text_cls = getattr(unreal, "Text", None)
    if text_cls is None or not _try_set_property(
            actor, "display_name", text_cls(display_name), label):
        unreal.log_warning(LOG + "%s 显示名设置失败，请在细节面板"
                           "手动填 DisplayName: %s" % (label, display_name))


def place_fast_travel_signs():
    sign_cls = try_load_class(SIGN_CLASS_PATH)
    if sign_cls is None:
        unreal.log_warning(LOG + "ALDFastTravelSign 类不可用（C++ 未编译？），"
                           "先摆占位标记，编译后重跑本脚本自动替换。")
    # 八牌统一摆放表：营地牌显式选点在前，七区牌按区中心偏移。
    placements = [CAMP_SIGN]
    for sign_id, zone_id, zone_name, center_xy in ZONE_CENTERS:
        location, yaw = sign_placement(center_xy)
        placements.append((sign_id, zone_id, zone_name, location, yaw))
    placed = 0
    for sign_id, zone_id, zone_name, location, yaw in placements:
        label = "LD_FastTravelSign_%s" % sign_id
        unique_tag = "LD_FastTravel_%s" % sign_id
        actor, state = ensure_actor(
            sign_cls, unreal.Vector(*location), label,
            ["LD_FastTravelSign", unique_tag, label], FOLDER,
            yaw=yaw, unique_tags=[unique_tag])
        if actor is None:
            continue
        if _actor_class_name(actor) == "LDFastTravelSign":
            # 新摆的要填、已存在的校正防手工改偏（脚本表为准）；
            # SignId/ZoneId 回读校验，DisplayName 容错写。
            _try_set_and_verify(actor, "sign_id", unreal.Name(sign_id), label)
            _try_set_and_verify(actor, "zone_id", unreal.Name(zone_id), label)
            _set_display_name(actor, "%s路牌" % zone_name, label)
            placed += 1
        log("路牌 %s SignId=%s ZoneId=%s @ (%.0f, %.0f, %.0f) yaw=%.0f（%s）"
            % (label, sign_id, zone_id,
               location[0], location[1], location[2], yaw,
               "占位标记，待真类替换" if state == "placeholder"
               else "真类就位"))
    log("快速旅行路牌摆放完成：真类 %d/%d。下一步：逐牌核对不埋墙/"
        "不悬空，PIE 走近解锁 + 交互开面板（面板集成见 Docs/FastTravel.md）。"
        % (placed, len(placements)))
    return placed


def main():
    level_subsystem = unreal.get_editor_subsystem(
        unreal.LevelEditorSubsystem)
    # 已有打开的关卡就在当前关卡摆（不强行切关卡丢未保存修改）；
    # 无当前关卡（命令行模式）则打开 LEVEL_PATH。
    world = None
    if hasattr(unreal, "EditorLevelLibrary"):
        try:
            world = unreal.EditorLevelLibrary.get_editor_world()
        except Exception:  # noqa: BLE001
            world = None
    if world is None:
        if level_subsystem is None or not level_subsystem.load_level(LEVEL_PATH):
            unreal.log_error(LOG + "打开关卡失败: " + LEVEL_PATH
                             + "（请先在编辑器打开目标关卡再跑本脚本）")
            return
        log("已打开关卡: " + LEVEL_PATH)
    else:
        log("在当前打开的关卡摆放（请核对是目标关卡）: %s" % world.get_name())
    place_fast_travel_signs()
    if level_subsystem is not None and level_subsystem.save_current_level():
        log("关卡已保存。")
    else:
        unreal.log_error(LOG + "关卡保存失败，请在编辑器里手动 Ctrl+S")


main()

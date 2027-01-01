# -*- coding: utf-8 -*-
"""
《最后曙光 LAST DAWN》UE5 安卓版 —— CC0 音频资产一键导入脚本
============================================================

用途：在装有 UE 5.5 的电脑上，把 Content/Audio/ 下已落盘的 CC0 音频
（清单/来源/授权见 Docs/AssetManifest.md 音频段与 Content/Audio/LICENSES/）
批量导入成 SoundWave 资产，资产名与 Source/LastDawn/Audio/LDAudioManager.cpp
里 Catalog 软引用约定路径完全一致（/Game/Audio/Ambient/SC_WindDay 等），
导入即自动生效、零接线。注意资产是 SoundWave 而非 SoundCue：Catalog 类型是
TSoftObjectPtr<USoundBase>，SoundWave 可直接被软引用解析；SC_ 前缀只是
约定命名，不要求资产类型为 SoundCue。

用法（编辑器内）：
  1. 确认已启用 Python Editor Script Plugin（.uproject 已预置）。
  2. Window > Developer Tools > Output Log，底部切 Python 输入框，执行：
         exec(open(r"<工程路径>/Tools/EditorScripts/import_audio_assets.py",
                   encoding="utf-8").read())
  3. 首次建议先把 DRY_RUN 改 True 看计划，确认 [LD-AudioImport] 日志无异常
     后再正式跑。

用法（命令行无界面）：
    UnrealEditor-Cmd.exe LastDawn.uproject -run=pythonscript ^
        -script="Tools/EditorScripts/import_audio_assets.py"

幂等：目标资产已存在默认跳过导入（不覆盖手改资产），但仍会补做后处理
（Looping/压缩质量）并保存——后处理是幂等赋值，重复跑结果一致；确要重导
源文件把 FORCE_REIMPORT 改 True（replace_existing 覆盖同名资产，慎用）。

后处理口径（手机预算，与 Audio/README.md 一致）：
  - 环境循环 10 件（WindDay/WindNight/Rain/DustStorm/Campfire/GeneratorLoop/MolotovBurnLoop/NoiseDecoyRingLoop/AcidRainLoop/ColdSnapWindLoop）开 Looping
    （另非 Catalog 照明弹燃烧循环 SC_FlareBurnLoop 同开 Looping）；
    一次性 SFX/UI 关 Looping。
  - 压缩质量（Vorbis，UE 的 compression_quality 1~100）：环境 40、
    战斗/采集 50、受伤/UI/盖革 70。
  - 不设 Attenuation：距离衰减由 LDAudioManager 按距离算倍率，双衰减过头。

如实标注：本脚本在本机（无 UE、无显卡）编写，只通过了 python3 语法验证
与无 unreal 环境下的计划干跑，**未在 UE 编辑器实跑**；拿不准的 API 全部
try/except 包住，失败只打 [WARN] 跳过该步，首次实跑对照 Output Log 核对。

注意（源文件位置）：.ogg 源文件放在 Content/Audio/ 下，UE 不会把它们
打包进游戏（只打包 .uasset），但会让工程体积虚胖；导入确认无误后可把
源 .ogg 与 LICENSES/ 挪到工程外（如 <工程>/ArtSource/Audio/）再打包，
挪走后本脚本扫不到源文件、不会重复导入（已导入资产不受影响）。
"""

import os

try:
    import unreal
except ImportError:  # 本机无 UE 时允许干跑打印计划
    unreal = None

# ============================================================================
# 开关（在编辑器里改这里即可）
# ============================================================================
FORCE_REIMPORT = False   # True=已存在也重新导入并覆盖
DRY_RUN = False          # True=只打印导入计划，不真正导入
SAVE_AFTER_IMPORT = True

LOG_PREFIX = "[LD-AudioImport] "
AUDIO_EXTS = (".ogg", ".wav")

# Catalog 约定表：(源文件相对 Content/Audio 的路径, 是否循环, 压缩质量 1~100)
# 目标资产 = /Game/Audio/<源相对目录>/<文件名去扩展名>，与 LDAudioManager
# 构造函数预填的软引用逐字一致。改 Catalog 路径时同步改这里。
CATALOG = [
    ("Ambient/SC_WindDay.ogg",   True,  40),
    ("Ambient/SC_WindNight.ogg", True,  40),
    ("Ambient/SC_Rain.ogg",      True,  40),
    ("Ambient/SC_DustStorm.ogg", True,  40),
    ("Ambient/SC_Campfire.ogg",  True,  40),
    ("Ambient/SC_GeneratorLoop.ogg", True, 40),
    # 燃烧瓶火焰区持续燃烧循环：自制程序化 OGG（见 LICENSES/SC_MolotovBurnLoop_SelfMade.txt）
    ("Ambient/SC_MolotovBurnLoop.ogg", True, 40),
    # 锈铃罐铃声循环：自制程序化 OGG，罐子自带组件播（见 LICENSES/SC_BellSFX_SelfMade.txt）
    ("Ambient/SC_NoiseDecoyRingLoop.ogg", True, 40),
    # 酸雨环境循环：自制程序化 OGG，雨声+腐蚀滋滋（见 LICENSES/SC_AcidRainLoop_SelfMade.txt）
    ("Ambient/SC_AcidRainLoop.ogg", True, 40),
    # 寒潮专属风声循环：自制程序化 OGG，低频轰鸣+呼啸哨音+深阵风（见 LICENSES/SC_ColdSnapWindLoop_SelfMade.txt）
    ("Ambient/SC_ColdSnapWindLoop.ogg", True, 40),
    ("SFX/SC_CombatHit.ogg",     False, 50),
    ("SFX/SC_Gather.ogg",        False, 50),
    ("SFX/SC_PlayerHurt.ogg",    False, 70),
    # 盖革咔哒：自制程序化 WAV（见 LICENSES/SC_GeigerClick_SelfMade.txt）
    ("SFX/SC_GeigerClick.wav",   False, 70),
    # 投掷三件：自制程序化 OGG（见 LICENSES/SC_ThrowableSFX_SelfMade.txt）
    ("SFX/SC_ThrowWhoosh.ogg",       False, 50),
    ("SFX/SC_MolotovBreak.ogg",      False, 50),
    ("SFX/SC_PipeBombExplosion.ogg", False, 50),
    # 照明弹两件：自制程序化 OGG（见 LICENSES/SC_FlareSFX_SelfMade.txt）
    ("SFX/SC_FlareLaunch.ogg",       False, 50),
    ("SFX/SC_FlareDeploy.ogg",       False, 50),
    # 照明弹燃烧循环：自制程序化 OGG，开伞后循环播放（见 Docs/Flare.md）
    ("Ambient/SC_FlareBurnLoop.ogg", True, 40),
    # 照明弹熄灭+涉水两件：自制程序化 OGG（见 LICENSES/SC_WaterFlareSFX_SelfMade.txt）
    ("SFX/SC_FlareExtinguish.ogg", False, 50),
    ("SFX/SC_WaterSplash.ogg",     False, 50),
    ("SFX/SC_WaterWade.ogg",       False, 50),
    # 锈铃罐落地哐啷+瞭望塔警钟：自制程序化 OGG（见 LICENSES/SC_BellSFX_SelfMade.txt）
    ("SFX/SC_NoiseDecoyClatter.ogg",    False, 50),
    ("SFX/SC_WatchtowerAlarmBell.ogg",  False, 50),
    # 稻草人三件：自制程序化 OGG（见 LICENSES/SC_ScarecrowSFX_SelfMade.txt）
    ("SFX/SC_ScarecrowTearing.ogg",  False, 50),
    ("SFX/SC_ScarecrowTornDown.ogg", False, 50),
    ("SFX/SC_ScarecrowRepaired.ogg", False, 50),
    ("UI/SC_UIClick.ogg",        False, 70),
    ("UI/SC_UIConfirm.ogg",      False, 70),
    ("UI/SC_UIError.ogg",        False, 70),
]
# 表外新增的 wav/ogg（以后补武器声等）也会被扫到：按相对路径映射到
# /Game/Audio/... 同名资产，Ambient/ 下默认开 Looping、压缩 40，其余
# 关 Looping、压缩 50。LICENSES/ 目录不扫。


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
        log_warn("设置属性失败 %s.%s=%r: %s" % (ctx, name, value, exc))
        return False


def find_audio_dir():
    """定位工程 Content/Audio 目录：优先 UE Paths API，回退脚本相对路径。"""
    if unreal is not None:
        for getter in ("project_content_dir", "project_dir"):
            try:
                path = getattr(unreal.Paths, getter)()
                path = unreal.Paths.convert_relative_path_to_full(path)
                if getter == "project_dir":
                    path = os.path.join(path, "Content")
                audio = os.path.join(path, "Audio")
                if os.path.isdir(audio):
                    return audio
            except Exception as exc:
                log_warn("unreal.Paths.%s() 失败: %s" % (getter, exc))
    here = os.path.dirname(os.path.abspath(__file__)) \
        if "__file__" in globals() else os.getcwd()
    # Tools/EditorScripts/ -> 工程根 -> Content/Audio
    audio = os.path.normpath(os.path.join(here, "..", "..", "Content", "Audio"))
    return audio if os.path.isdir(audio) else None


def plan_imports(audio_dir):
    """生成导入计划：Catalog 表优先，表外 wav/ogg 按路径兜底映射。"""
    plan = []
    seen = set()
    for rel, looping, quality in CATALOG:
        seen.add(rel.replace("\\", "/").lower())
        plan.append(make_entry(audio_dir, rel, looping, quality, catalog=True))
    for root, dirs, files in os.walk(audio_dir):
        dirs[:] = [d for d in dirs if d != "LICENSES"]
        for name in sorted(files):
            if not name.lower().endswith(AUDIO_EXTS):
                continue
            rel = os.path.relpath(os.path.join(root, name), audio_dir) \
                .replace("\\", "/")
            if rel.lower() in seen:
                continue
            looping = rel.startswith("Ambient/")
            plan.append(make_entry(audio_dir, rel, looping,
                                   40 if looping else 50, catalog=False))
    return plan


def make_entry(audio_dir, rel, looping, quality, catalog):
    rel_dir, name = os.path.split(rel)
    stem = os.path.splitext(name)[0]
    dest_dir = "/Game/Audio" + ("/" + rel_dir if rel_dir else "")
    return {
        "src_abs": os.path.join(audio_dir, rel.replace("/", os.sep)),
        "rel": rel,
        "dest_dir": dest_dir,
        "dest_name": stem,
        "dest_pkg": dest_dir + "/" + stem,
        "looping": looping,
        "quality": quality,
        "catalog": catalog,
        "exists_on_disk": os.path.isfile(
            os.path.join(audio_dir, rel.replace("/", os.sep))),
    }


def asset_exists(dest_pkg):
    try:
        return unreal.EditorAssetLibrary.does_asset_exist(dest_pkg)
    except Exception as exc:
        log_warn("does_asset_exist 失败 %s: %s" % (dest_pkg, exc))
        return False


def import_one(entry):
    task = unreal.AssetImportTask()
    set_prop(task, "filename", entry["src_abs"], "AssetImportTask")
    set_prop(task, "destination_path", entry["dest_dir"], "AssetImportTask")
    set_prop(task, "destination_name", entry["dest_name"], "AssetImportTask")
    set_prop(task, "replace_existing", FORCE_REIMPORT, "AssetImportTask")
    set_prop(task, "automated", True, "AssetImportTask")
    set_prop(task, "save", SAVE_AFTER_IMPORT, "AssetImportTask")
    tools = unreal.AssetToolsHelpers.get_asset_tools()
    tools.import_asset_tasks([task])
    produced = []
    try:
        produced = list(task.get_editor_property("imported_object_paths"))
    except Exception:
        pass
    if not produced and asset_exists(entry["dest_pkg"]):
        produced = [entry["dest_pkg"]]
    return produced


def postprocess(entry):
    """幂等后处理：Looping + 压缩质量，保存。返回 True=已处理。"""
    asset = None
    try:
        asset = unreal.EditorAssetLibrary.load_asset(entry["dest_pkg"])
    except Exception as exc:
        log_warn("load_asset 失败 %s: %s" % (entry["dest_pkg"], exc))
    if asset is None:
        log_warn("后处理找不到资产 %s，跳过" % entry["dest_pkg"])
        return False
    set_prop(asset, "looping", entry["looping"], entry["dest_name"])
    set_prop(asset, "compression_quality", entry["quality"],
             entry["dest_name"])
    if SAVE_AFTER_IMPORT:
        try:
            unreal.EditorAssetLibrary.save_loaded_asset(asset)
        except Exception as exc:
            log_warn("保存资产失败 %s: %s" % (entry["dest_pkg"], exc))
    return True


def main():
    audio_dir = find_audio_dir()
    if not audio_dir:
        log_warn("找不到 Content/Audio 目录，中止。请在 UE 编辑器内运行，"
                 "或确认脚本位于 Tools/EditorScripts/ 下。")
        return
    plan = plan_imports(audio_dir)
    catalog_plan = [e for e in plan if e["catalog"]]
    missing = [e["rel"] for e in catalog_plan if not e["exists_on_disk"]]
    log("扫描完成：Audio=%s，计划 %d 个（Catalog %d / 表外 %d）"
        % (audio_dir, len(plan), len(catalog_plan),
           len(plan) - len(catalog_plan)))
    log("开关：FORCE_REIMPORT=%s DRY_RUN=%s" % (FORCE_REIMPORT, DRY_RUN))
    if missing:
        log_warn("Catalog 源文件缺失 %d 个（对应槽位导入后仍静默）：%s"
                 % (len(missing), ", ".join(missing)))

    if unreal is None:
        log("未检测到 unreal 模块（本机无 UE）：只打印计划，不导入。")
        for e in plan:
            log("计划 %s -> %s（Looping=%s，压缩质量=%d）%s"
                % (e["rel"], e["dest_pkg"], e["looping"], e["quality"],
                   "" if e["exists_on_disk"] else " [源文件缺失]"))
        log("汇总（干跑）：计划 %d，Catalog 缺失 %d，未导入（无 UE 环境）"
            % (len(plan), len(missing)))
        return

    imported = skipped = failed = post_done = 0
    failures = []
    for e in plan:
        if not e["exists_on_disk"]:
            failed += 1
            failures.append("%s：源文件缺失" % e["rel"])
            continue
        exists = asset_exists(e["dest_pkg"])
        if exists and not FORCE_REIMPORT:
            skipped += 1
            log("已存在跳过导入（仍补后处理）：%s" % e["dest_pkg"])
        elif DRY_RUN:
            skipped += 1
            log("计划 %s -> %s（Looping=%s，压缩质量=%d）%s"
                % (e["rel"], e["dest_pkg"], e["looping"], e["quality"],
                   "（已存在，正式跑将跳过）" if exists else ""))
            continue
        else:
            try:
                produced = import_one(e)
            except Exception as exc:
                failed += 1
                failures.append("%s：导入异常 %s" % (e["rel"], exc))
                log_warn("导入失败 %s: %s" % (e["rel"], exc))
                continue
            if not produced:
                failed += 1
                failures.append("%s：导入无产出资产（目标 %s）"
                                % (e["rel"], e["dest_pkg"]))
                log_warn("导入无产出 %s -> %s" % (e["rel"], e["dest_pkg"]))
                continue
            imported += 1
            log("已导入 %s -> %s" % (e["rel"], e["dest_pkg"]))
        if not DRY_RUN and postprocess(e):
            post_done += 1

    log("=" * 60)
    log("汇总：计划 %d，导入 %d，跳过 %d（已存在/干跑），失败 %d，"
        "后处理 %d" % (len(plan), imported, skipped, failed, post_done))
    if failures:
        log_warn("失败清单（%d 条）：" % len(failures))
        for line in failures:
            log_warn("  失败 " + line)
    else:
        log("失败清单：无")
    log("提醒：①在编辑器里逐个试听 27 个 Catalog 资产并确认环境 10 件"
        "Looping 已开；②PIE 里验证风声/篝火/UI 声能播且音量分组生效；"
        "③确认无误后可把 Content/Audio 下源 .ogg 与 LICENSES/ 挪到工程外"
        "再打包，避免包体虚胖。")


if __name__ == "__main__" or unreal is not None:
    main()

#!/usr/bin/env python3
# -*- coding: utf-8 -*-
"""
《最后曙光 LAST DAWN》UE5 安卓版 —— 打包前工程预检（preflight）

查什么：工程本身是否完整、自洽（.uproject / Config / Source / Content /
装配脚本 / 签名配置状态）。构建机拿到工程后第一步先跑它，一眼看出缺什么。

不查什么：机器环境（引擎/VS/JDK/SDK/NDK/磁盘/手机连接）——那是同目录
Check-Environment.ps1 的活，两者互补、不要互相替代。本脚本纯标准库，
Windows / Linux / macOS 的普通 Python 3 都能跑，不需要装 UE。

分级口径（关键，别混）：
  [PASS] 已就绪。
  [WARN] 不挡「开始干活」，但打包前要处理。分三类，输出里带标签：
         【待装配生成】.uasset 蓝图 / .umap 地图等要在编辑器里跑
                        Tools/EditorScripts/run_all_setup.py 17 步才生成，
                        仓库里本来就没有——这不是工程缺失，不要当丢文件找。
         【待现场处理】签名 keystore、图标安装等构建机现场做的事。
         【注意】      配置口径提醒（如插件未显式启用、授权文件待核对）。
  [FAIL] 工程缺失或配置自相矛盾：源文件/源资产丢了、关键键写错、
         脚本语法错误、审计报错等。先修 FAIL 再编译/装配/打包。

退出码：有 FAIL -> 1；无 FAIL -> 0（WARN 不挡，装配前的工程必然有
【待装配生成】WARN）。加 --strict 时 WARN 也返回 1（装配完成后想
「全绿才打包」时用）。

用法：
    python Tools/Packaging/preflight_project.py [工程根目录]
    python Tools/Packaging/preflight_project.py --strict
    python Tools/Packaging/preflight_project.py --skip-audit   # 跳过静态审计子进程

本脚本只读，不写任何文件（语法检查用内存 compile，不落 __pycache__；
审计子进程 Tools/Audit/audit_compile_risks.py 本身也是只读）。
它不能证明能编译、能打包、能在真机跑——那三件事分别要首次编译、
RunUAT 出包、REDMI 真机实测，本机无 UE 时一律未验。
"""

import argparse
import ast
import json
import os
import re
import struct
import subprocess
import sys

try:
    sys.stdout.reconfigure(encoding="utf-8", errors="replace")
except (AttributeError, ValueError):
    pass

PASS, WARN, FAIL = "PASS", "WARN", "FAIL"
RESULTS = []  # (level, group, name, detail)


def report(level, group, name, detail=""):
    RESULTS.append((level, group, name, detail))


def ok(group, name, detail=""):
    report(PASS, group, name, detail)


def warn(group, name, detail, kind="注意"):
    report(WARN, group, name, "【%s】%s" % (kind, detail))


def fail(group, name, detail):
    report(FAIL, group, name, detail)


# ---------------------------------------------------------------- 基础工具

def read_text(path):
    with open(path, "r", encoding="utf-8-sig", errors="replace") as f:
        return f.read()


def parse_ini(path):
    """极简 UE ini 解析：返回 {(section, key): [values]}，保留 +Key 数组键。

    只处理本工程用到的写法：[Section]、Key=Value、+Key=Value、; 注释。
    不做 UE 的父级 ini 合并——本工程关键键都应显式写在 Config/*.ini 里，
    查不到就是没写死，这正是预检要抓的。
    """
    data = {}
    section = ""
    for raw in read_text(path).splitlines():
        line = raw.strip()
        if not line or line.startswith(";"):
            continue
        if line.startswith("[") and line.endswith("]"):
            section = line[1:-1].strip()
            continue
        if "=" in line:
            key, value = line.split("=", 1)
            data.setdefault((section, key.strip()), []).append(value.strip())
    return data


def ini_get(ini, section, key, default=None):
    values = ini.get((section, key))
    return values[-1] if values else default


def game_path_to_fs(root, game_path, ext):
    """'/Game/Maps/L_Main.L_Main' -> <root>/Content/Maps/L_Main<ext>"""
    p = game_path.strip().strip('"')
    if p.startswith("/Game/"):
        p = p[len("/Game/"):]
    if "." in os.path.basename(p):
        p = p.rsplit(".", 1)[0]
    return os.path.join(root, "Content", *p.split("/")) + ext


def png_size(path):
    """读 PNG IHDR 尺寸；不是 PNG 返回 None。"""
    with open(path, "rb") as f:
        head = f.read(24)
    if len(head) < 24 or head[:8] != b"\x89PNG\r\n\x1a\n":
        return None
    return struct.unpack(">II", head[16:24])


def count_files(base, exts=None):
    n = 0
    for dirpath, dirnames, filenames in os.walk(base):
        dirnames[:] = [d for d in dirnames if d != "__pycache__"]
        for fn in filenames:
            if exts is None or os.path.splitext(fn)[1].lower() in exts:
                n += 1
    return n


# ---------------------------------------------------------------- 检查项

REQUIRED_PLUGINS = ["EnhancedInput", "EngineCameras", "AndroidFileServer",
                    "PythonScriptPlugin", "EditorScriptingUtilities"]

# 装配 17 步的脚本文件（与 run_all_setup.py / Docs/BuildHandoff.md 第 3 节一致；
# 路牌脚本在 Tools/Level，路径相对 EditorScripts）
SETUP_STEPS = [
    ("第1步 导入CC0网格/贴图", "import_cc0_assets.py"),
    ("第2步 导入CC0音频", "import_audio_assets.py"),
    ("第3步 导入物品图标90件", "import_item_icons.py"),
    ("第4步 网格LOD/HLOD/碰撞装配", "setup_mesh_lods.py"),
    ("第5步 动画蓝图壳", "setup_animation_blueprints.py"),
    ("第6步 主角/感染者蓝图", "setup_character_blueprints.py"),
    ("第7步 NPC蓝图", "create_npc_blueprints.py"),
    ("第8步 建造构件蓝图", "create_building_blueprints.py"),
    ("第9步 掉落物蓝图", "create_lootdrop_blueprint.py"),
    ("第10步 末世母材质", "create_wasteland_material.py"),
    ("第11步 建造ghost材质", "create_ghost_material.py"),
    ("第12步 天气粒子母材质", "create_weather_material.py"),
    ("第13步 专用水面材质", "create_water_material.py"),
    ("第14步 主关卡L_Main", "create_main_level.py"),
    ("第15步 营地LD_Camp01生成", "ld_generate_camp01.py"),
    ("第16步 快速旅行路牌摆放", "../Level/place_fast_travel_signs.py"),
    ("第17步 营地校验", "ld_validate_camp01.py"),
]

# 音频源文件 .ogg 29 件（Catalog 共 30 槽，另 1 件为自制盖革 .wav；
# 与 import_audio_assets.py CATALOG / LDAudioManager 软引用一致；
# 非 Catalog 燃烧循环 SC_FlareBurnLoop.ogg 不在此列，同既有口径）
EXPECTED_AUDIO_OGG = [
    "Ambient/SC_WindDay.ogg", "Ambient/SC_WindNight.ogg",
    "Ambient/SC_Rain.ogg", "Ambient/SC_DustStorm.ogg",
    "Ambient/SC_Campfire.ogg", "Ambient/SC_GeneratorLoop.ogg",
    "Ambient/SC_MolotovBurnLoop.ogg", "Ambient/SC_NoiseDecoyRingLoop.ogg",
    "Ambient/SC_AcidRainLoop.ogg", "Ambient/SC_ColdSnapWindLoop.ogg",
    "SFX/SC_CombatHit.ogg",
    "SFX/SC_Gather.ogg", "SFX/SC_PlayerHurt.ogg",
    "SFX/SC_ThrowWhoosh.ogg", "SFX/SC_MolotovBreak.ogg",
    "SFX/SC_PipeBombExplosion.ogg",
    "SFX/SC_FlareLaunch.ogg", "SFX/SC_FlareDeploy.ogg",
    "SFX/SC_FlareExtinguish.ogg", "SFX/SC_WaterSplash.ogg",
    "SFX/SC_WaterWade.ogg", "SFX/SC_NoiseDecoyClatter.ogg",
    "SFX/SC_WatchtowerAlarmBell.ogg",
    "SFX/SC_ScarecrowTearing.ogg", "SFX/SC_ScarecrowTornDown.ogg",
    "SFX/SC_ScarecrowRepaired.ogg",
    "UI/SC_UIClick.ogg", "UI/SC_UIConfirm.ogg", "UI/SC_UIError.ogg",
]

# 品牌图源文件与期望尺寸（Install-AndroidBranding.py 的输入）
EXPECTED_BRANDING = {
    "Icon_App_1024.png": (1024, 1024),
    "Icon_AdaptiveForeground_1024.png": (1024, 1024),
    "Icon_AdaptiveBackground_1024.png": (1024, 1024),
    "Splash_Landscape_2772x1280.png": (2772, 1280),
}

# 装配后应生成的关键资产（与 run_all_setup.py EXPECTED_* 口径一致，抽代表项；
# 完整复查是装配第 17 步在编辑器里做的事，这里只看磁盘上有没有）
EXPECTED_GENERATED = [
    "Maps/L_Main.umap", "Maps/LD_Camp01.umap",
    "Characters/Player/BP_PlayerSurvivor.uasset",
    "Characters/Player/Anim/ABP_PlayerSurvivor.uasset",
    "Infected/Blueprints/BP_Infected_Basic.uasset",
    "Characters/NPC/BP_NPC_Shen.uasset",
    "Building/Blueprints/BP_Build_Foundation.uasset",
    "Environment/Materials/M_Wasteland_Master.uasset",
    "Environment/Materials/M_LD_GhostPreview.uasset",
    "VFX/Materials/M_Weather_Particle.uasset",
    "Environment/Materials/M_LD_WaterSurface.uasset",
    "Audio/Ambient/SC_WindDay.uasset",
]


def check_uproject(root):
    g = "1 工程骨架 (.uproject)"
    path = os.path.join(root, "LastDawn.uproject")
    if not os.path.isfile(path):
        fail(g, "LastDawn.uproject", "工程根目录找不到 LastDawn.uproject——拿到的不是完整工程，先重新获取工程包")
        return None
    try:
        proj = json.loads(read_text(path))
    except ValueError as e:
        fail(g, "LastDawn.uproject 可解析", "JSON 解析失败: %s" % e)
        return None
    ok(g, "LastDawn.uproject 可解析", path)

    engine = str(proj.get("EngineAssociation", ""))
    if engine == "5.5":
        ok(g, "EngineAssociation", "5.5（与 Docs/BuildHandoff.md 口径一致）")
    else:
        warn(g, "EngineAssociation",
             "写的是 %r，工程按 UE 5.5 编写；用其它版本打开要预期 API/工具链差异" % engine)

    modules = [m.get("Name") for m in proj.get("Modules", [])]
    if "LastDawn" in modules:
        ok(g, "运行时模块", "Modules 含 LastDawn")
    else:
        fail(g, "运行时模块", "Modules 里没有 LastDawn: %r" % (modules,))

    platforms = proj.get("TargetPlatforms", [])
    if "Android" in platforms:
        ok(g, "TargetPlatforms", "含 Android（%s）" % "/".join(platforms))
    else:
        fail(g, "TargetPlatforms", "不含 Android: %r——安卓打包无从谈起" % (platforms,))

    plugins = {p.get("Name"): p.get("Enabled") for p in proj.get("Plugins", [])}
    missing = [p for p in REQUIRED_PLUGINS if plugins.get(p) is not True]
    if not missing:
        ok(g, "必需插件已启用", "、".join(REQUIRED_PLUGINS))
    else:
        fail(g, "必需插件已启用",
             "未启用/未声明: %s（EnhancedInput=输入、PythonScriptPlugin+"
             "EditorScriptingUtilities=装配脚本、AndroidFileServer=真机调试文件服务）"
             % "、".join(missing))
    if plugins.get("Interchange") is not True:
        warn(g, "Interchange 插件",
             "未在 .uproject 显式启用；装配第 1 步 glTF 导入靠它，若导入无产出"
             "先在编辑器确认其启用状态（本机无 UE，未核实 5.5 默认状态）")
    return proj


def check_config(root):
    g = "2 配置 (Config/*.ini)"
    cfg = os.path.join(root, "Config")
    inis = {}
    for name in ("DefaultEngine.ini", "DefaultGame.ini",
                 "DefaultInput.ini", "DefaultDeviceProfiles.ini"):
        p = os.path.join(cfg, name)
        if os.path.isfile(p):
            inis[name] = parse_ini(p)
            ok(g, name, "存在")
        else:
            fail(g, name, "缺失——工程不完整，先重新获取工程包")
    eng = inis.get("DefaultEngine.ini")
    game = inis.get("DefaultGame.ini")
    if eng is None:
        return None, None

    def expect(ini, section, key, want, label, why):
        got = ini_get(ini, section, key)
        if got is not None and got.lower() == want.lower():
            ok(g, label, "%s=%s" % (key, got))
        elif got is None:
            fail(g, label, "[%s] 未写 %s（应为 %s）：%s" % (section, key, want, why))
        else:
            fail(g, label, "%s=%s，应为 %s：%s" % (key, got, want, why))

    # 渲染口径：Mobile Forward + 烘焙光照为主，Lumen/Nanite 默认关
    rs = "/Script/Engine.RendererSettings"
    expect(eng, rs, "r.Mobile.ShadingPath", "0", "Mobile Forward",
           "0=Forward 手机前向渲染口径，1=Deferred 会偏离手机架构设计")
    expect(eng, rs, "r.AllowStaticLighting", "True", "烘焙光照",
           "关掉会剥掉光照贴图，默认均衡档功耗/发热上去")
    expect(eng, rs, "r.DynamicGlobalIlluminationMethod", "0", "Lumen 默认关",
           "Lumen 只放极致档实验开关，默认开会拖垮均衡档")
    expect(eng, rs, "r.Nanite.ProjectEnabled", "False", "Nanite 默认关",
           "手机口径默认关，极致档实验前在编辑器改回并重 Cook")

    # 安卓口径：横屏全屏 + Vulkan + arm64-only
    ars = "/Script/AndroidRuntimeSettings.AndroidRuntimeSettings"
    expect(eng, ars, "Orientation", "Landscape", "横屏", "用户定版横屏全屏")
    expect(eng, ars, "bFullScreen", "True", "全屏", "进游戏直接全屏")
    expect(eng, ars, "bSupportsVulkan", "True", "Vulkan 支持", "手机架构口径默认 Vulkan")
    expect(eng, ars, "bDetectVulkanByDefault", "True", "Vulkan 默认",
           "支持 Vulkan 的机型默认走 Vulkan，不回退 GLES")
    expect(eng, ars, "bBuildForArm64", "True", "arm64", "arm64-only 口径")
    expect(eng, ars, "bBuildForX8664", "False", "无 x86_64", "arm64-only 口径")
    expect(eng, ars, "bBuildForES31", "False", "无 GLES3.1 回退包", "Vulkan-only 口径")

    pkg = ini_get(eng, ars, "PackageName", "")
    if pkg == "com.lastdawn.game":
        ok(g, "PackageName", pkg)
    elif re.fullmatch(r"[a-z][a-z0-9_]*(\.[a-z][a-z0-9_]*)+", pkg or ""):
        warn(g, "PackageName", "是 %s，与交接口径 com.lastdawn.game 不同——"
             "改包名等于换应用身份，确认是有意为之" % pkg)
    else:
        fail(g, "PackageName", "缺失或格式非法: %r" % pkg)

    try:
        min_sdk = int(ini_get(eng, ars, "MinSDKVersion", ""))
        tgt_sdk = int(ini_get(eng, ars, "TargetSDKVersion", ""))
        if min_sdk <= tgt_sdk:
            ok(g, "SDK 版本", "MinSDK %d / TargetSDK %d" % (min_sdk, tgt_sdk))
        else:
            fail(g, "SDK 版本", "MinSDK %d > TargetSDK %d，自相矛盾" % (min_sdk, tgt_sdk))
    except ValueError:
        fail(g, "SDK 版本", "MinSDKVersion/TargetSDKVersion 缺失或非整数")

    pid = ini_get(eng, "/Script/EngineSettings.GeneralProjectSettings",
                  "ProjectID", "")
    if re.fullmatch(r"[0-9A-Fa-f]{32}", pid or ""):
        ok(g, "ProjectID", "32 位十六进制")
    else:
        warn(g, "ProjectID", "不是 32 位十六进制: %r，首次开编辑器时确认" % pid)

    # 默认地图三处一致性：GameDefaultMap / EditorStartupMap / MapsToCook
    gms = "/Script/EngineSettings.GameMapsSettings"
    default_map = ini_get(eng, gms, "GameDefaultMap")
    startup_map = ini_get(eng, gms, "EditorStartupMap")
    if not default_map:
        fail(g, "GameDefaultMap", "未设置——打包 Cook 可能不含游戏关卡，APK 启动进引擎空图")
    else:
        ok(g, "GameDefaultMap", default_map)
        map_fs = game_path_to_fs(root, default_map, ".umap")
        if os.path.isfile(map_fs):
            ok(g, "默认地图文件", "已生成: Content/%s" %
               os.path.relpath(map_fs, os.path.join(root, "Content")))
        else:
            warn(g, "默认地图文件",
                 "%s 还不存在——跑装配第 14 步 create_main_level.py 生成，"
                 "生成前不要打包（Cook 会报缺图）" %
                 os.path.relpath(map_fs, root), kind="待装配生成")
    if startup_map and default_map and startup_map != default_map:
        warn(g, "EditorStartupMap", "与 GameDefaultMap 不一致（%s vs %s），"
             "改正式关卡时两行一起改" % (startup_map, default_map))
    elif startup_map:
        ok(g, "EditorStartupMap", "与 GameDefaultMap 一致")

    gamemode = ini_get(eng, gms, "GlobalDefaultGameMode", "")
    if gamemode:
        cls = gamemode.rsplit(".", 1)[-1]
        header = os.path.join(root, "Source", "LastDawn", cls + ".h")
        if os.path.isfile(header) and re.search(
                r"class\s+\w*\s*A%s\b" % re.escape(cls), read_text(header)):
            ok(g, "GlobalDefaultGameMode", "%s（Source 里有 A%s）" % (gamemode, cls))
        else:
            fail(g, "GlobalDefaultGameMode",
                 "%s 在 Source 里找不到对应类 A%s，启动会找不到 GameMode" % (gamemode, cls))
    else:
        fail(g, "GlobalDefaultGameMode", "未设置——默认地图无 GameMode 兜底")

    if game is not None:
        pps = "/Script/UnrealEd.ProjectPackagingSettings"
        maps_to_cook = []
        for v in game.get((pps, "+MapsToCook"), []):
            m = re.search(r'FilePath="([^"]+)"', v)
            if m:
                maps_to_cook.append(m.group(1))
        if not maps_to_cook:
            fail(g, "MapsToCook", "DefaultGame.ini 未显式列 Cook 地图，"
                 "不要靠「只 Cook 默认图」的隐式行为")
        else:
            ok(g, "MapsToCook", "、".join(maps_to_cook))
            if default_map:
                want = default_map.rsplit(".", 1)[0]
                if want not in maps_to_cook:
                    fail(g, "MapsToCook 含默认地图",
                         "默认地图 %s 不在 MapsToCook 里，三处口径不一致" % want)
            for m in maps_to_cook:
                if not os.path.isfile(game_path_to_fs(root, m, ".umap")):
                    warn(g, "MapsToCook 地图文件",
                         "%s 的 .umap 还不存在，装配生成后再打包" % m,
                         kind="待装配生成")

        always = []
        for v in game.get((pps, "+DirectoriesToAlwaysCook"), []):
            m = re.search(r'Path="([^"]+)"', v)
            if m:
                always.append(m.group(1))
        if "/Game/Building/Blueprints" in always:
            ok(g, "DirectoriesToAlwaysCook", "含 /Game/Building/Blueprints"
               "（建造蓝图靠软引用，必须强制 Cook 进包）")
        else:
            fail(g, "DirectoriesToAlwaysCook",
                 "缺 /Game/Building/Blueprints——BP_Build_* 只被代码字符串软引用，"
                 "不加这行蓝图不进包、真机只剩占位盒（现值: %s）" % (always or "无"))
        for d in always:
            fs = game_path_to_fs(root, d, "")
            if not os.path.isdir(fs):
                warn(g, "AlwaysCook 目录",
                     "%s 还不存在（装配第 8/9 步生成蓝图后出现）" % d,
                     kind="待装配生成")

        tier = ini_get(game, "LastDawn", "DefaultQualityTier")
        if tier == "1":
            ok(g, "默认画质档", "DefaultQualityTier=1（均衡档默认，极致档手动）")
        else:
            warn(g, "默认画质档", "DefaultQualityTier=%r，口径应为 1（均衡默认）" % tier)

    inp = inis.get("DefaultInput.ini")
    if inp is not None:
        sec = "/Script/Engine.InputSettings"
        if (ini_get(inp, sec, "DefaultPlayerInputClass", "").endswith("EnhancedPlayerInput")
                and ini_get(inp, sec, "DefaultInputComponentClass", "")
                .endswith("EnhancedInputComponent")):
            ok(g, "Enhanced Input 输入类", "PlayerInput/InputComponent 已切 Enhanced Input")
        else:
            fail(g, "Enhanced Input 输入类", "DefaultInput.ini 未指向 Enhanced Input 类")

    dp = inis.get("DefaultDeviceProfiles.ini")
    if dp is not None:
        text = read_text(os.path.join(cfg, "DefaultDeviceProfiles.ini"))
        profiles = ["Android", "Android_Low", "Android_Mid", "Android_High",
                    "Android_Smooth", "Android_Extreme"]
        missing = [p for p in profiles
                   if ("[%s DeviceProfile]" % p) not in text]
        if not missing:
            ok(g, "Device Profiles", "低/中/高 + 流畅/均衡基线/极致档齐全")
        else:
            fail(g, "Device Profiles", "缺档位: %s" % "、".join(missing))

    return eng, ars


def check_signing(root, eng, ars):
    g = "3 签名配置"
    example = os.path.join(root, "Tools", "Packaging", "signing.example.ini")
    if os.path.isfile(example):
        text = read_text(example)
        filled = re.findall(r"(?m)^\s*(KeyStorePassword|KeyPassword)\s*=\s*(\S+)", text)
        if filled:
            fail(g, "signing.example.ini", "模板里被填了密码——模板不许填真值，"
                 "真值只填编辑器 Distribution Signing（写进 DefaultEngine.ini）")
        else:
            ok(g, "signing.example.ini", "仍是空模板（无真密钥、无密码，符合预期）")
    else:
        fail(g, "signing.example.ini", "缺失")

    if eng is None:
        return
    keystore = ini_get(eng, ars, "KeyStore", "") or ""
    if not keystore:
        warn(g, "正式签名 KeyStore",
             "未配置——Dev APK 用 debug key 不受影响；Shipping AAB 前用 "
             "Tools/Packaging/Make-Keystore.bat 现场生成自己的 keystore 并在编辑器填，"
             "不要把 signing.example.ini 当真签名、不要用别人的 keystore",
             kind="待现场处理")
    else:
        candidates = [os.path.join(root, "Build", "Android", keystore),
                      os.path.join(root, keystore),
                      keystore if os.path.isabs(keystore) else ""]
        if any(c and os.path.isfile(c) for c in candidates):
            ok(g, "正式签名 KeyStore", "已配置且文件在位（路径不打印细节）")
        else:
            fail(g, "正式签名 KeyStore",
                 "DefaultEngine.ini 里 KeyStore 已填但找不到文件——"
                 "Shipping 打包会失败；确认 keystore 放 Build/Android/ 下")
    for key in ("KeyStorePassword", "KeyPassword"):
        if ini_get(eng, ars, key):
            warn(g, key, "已明文填在 DefaultEngine.ini（UE 的存法）——"
                 "填了密码的该文件与 .keystore 不要进任何共享仓库/快照")
    stray = []
    for dirpath, dirnames, filenames in os.walk(root):
        dirnames[:] = [d for d in dirnames
                       if d not in ("__pycache__", "Saved", "Packaged",
                                    "Intermediate", "Binaries", "DerivedDataCache")]
        stray += [os.path.join(dirpath, f) for f in filenames
                  if f.lower().endswith((".keystore", ".jks"))]
    if stray:
        warn(g, "keystore 文件", "工程内有 %d 个 keystore 文件——自己保管好、"
             "备份到工程外，丢了无法更新同一上架包" % len(stray))


def check_source(root, skip_audit):
    g = "4 C++ 源码 (Source/)"
    src = os.path.join(root, "Source")
    if not os.path.isdir(src):
        fail(g, "Source 目录", "缺失——工程不完整")
        return
    n_cpp = count_files(src, {".cpp"})
    n_h = count_files(src, {".h"})
    n_cs = count_files(src, {".cs"})
    if n_cpp and n_h:
        ok(g, "源码计数", ".cpp %d / .h %d / .cs %d" % (n_cpp, n_h, n_cs))
    else:
        fail(g, "源码计数", ".cpp %d / .h %d——源码缺失" % (n_cpp, n_h))

    for rel in ("LastDawn.Target.cs", "LastDawnEditor.Target.cs",
                os.path.join("LastDawn", "LastDawn.Build.cs")):
        if os.path.isfile(os.path.join(src, rel)):
            ok(g, rel.replace(os.sep, "/"), "存在")
        else:
            fail(g, rel.replace(os.sep, "/"), "缺失——无法生成工程/编译")

    empty = []
    for dirpath, dirnames, filenames in os.walk(src):
        dirnames[:] = [d for d in dirnames if d != "__pycache__"]
        for fn in filenames:
            p = os.path.join(dirpath, fn)
            if os.path.splitext(fn)[1].lower() in (".cpp", ".h", ".cs") \
                    and os.path.getsize(p) == 0:
                empty.append(os.path.relpath(p, root))
    if empty:
        fail(g, "空源码文件", "0 字节: %s" % "、".join(empty[:5]))
    else:
        ok(g, "空源码文件", "无 0 字节 .cpp/.h/.cs")

    audit = os.path.join(root, "Tools", "Audit", "audit_compile_risks.py")
    if not os.path.isfile(audit):
        fail(g, "静态审计脚本", "Tools/Audit/audit_compile_risks.py 缺失")
    elif skip_audit:
        warn(g, "静态审计脚本", "已按 --skip-audit 跳过运行（只确认文件存在）")
    else:
        try:
            proc = subprocess.run([sys.executable, audit, root],
                                  capture_output=True, text=True,
                                  encoding="utf-8", errors="replace",
                                  timeout=300)
            tail = [ln for ln in proc.stdout.splitlines() if "ERROR" in ln]
            summary = tail[-1].strip() if tail else "退出码 %d" % proc.returncode
            if proc.returncode == 0:
                ok(g, "静态审计可运行", summary +
                   "（静态审计不能替代真编译，首次编译仍可能报 API/UHT 错）")
            else:
                fail(g, "静态审计可运行", "审计报错: %s——先修再编译" % summary)
        except (OSError, subprocess.TimeoutExpired) as e:
            fail(g, "静态审计可运行", "跑不起来: %s" % e)


def check_content(root):
    g = "5 内容资产 (Content/)"
    content = os.path.join(root, "Content")
    if not os.path.isdir(content):
        fail(g, "Content 目录", "缺失——工程不完整")
        return
    ok(g, "Content 文件数", "%d 个文件（源资产；.uasset/.umap 是装配产物，见下）"
       % count_files(content))

    for d in ("Maps", "Characters", "Infected", "Environment", "Weapons",
              "UI", "VFX", "Audio", "_ThirdParty"):
        if os.path.isdir(os.path.join(content, d)):
            ok(g, "Content/%s" % d, "目录存在")
        else:
            fail(g, "Content/%s" % d, "目录缺失——工程不完整")

    missing_audio = [rel for rel in EXPECTED_AUDIO_OGG
                     if not os.path.isfile(os.path.join(content, "Audio", *rel.split("/")))
                     or os.path.getsize(os.path.join(content, "Audio", *rel.split("/"))) == 0]
    if not missing_audio:
        ok(g, "音频源文件", "%d 件 .ogg 齐全（Catalog 30 槽另含盖革 .wav，装配第 2 步导入为 SoundWave）" % len(EXPECTED_AUDIO_OGG))
    else:
        fail(g, "音频源文件", "缺失/空文件: %s" % "、".join(missing_audio))

    branding = os.path.join(content, "UI", "Branding")
    bad = []
    for fn, want in EXPECTED_BRANDING.items():
        p = os.path.join(branding, fn)
        if not os.path.isfile(p):
            bad.append("%s 缺失" % fn)
        elif png_size(p) != want:
            bad.append("%s 尺寸 %s != %s" % (fn, png_size(p), want))
    if not bad:
        ok(g, "图标/启动图源图", "4 件齐全且尺寸正确（1024 图标×3 + 2772×1280 启动图）")
    else:
        fail(g, "图标/启动图源图", "；".join(bad))

    res = os.path.join(root, "Build", "Android", "res")
    if os.path.isdir(res) and count_files(res):
        ok(g, "安卓图标已安装", "Build/Android/res 有 %d 个文件" % count_files(res))
    else:
        warn(g, "安卓图标已安装",
             "Build/Android/res 还没有——打包前跑 python Tools/Packaging/"
             "Install-AndroidBranding.py（需 Pillow）把源图装成各密度图标",
             kind="待现场处理")

    third = os.path.join(content, "_ThirdParty")
    if os.path.isdir(third):
        packs = sorted(d for d in os.listdir(third)
                       if os.path.isdir(os.path.join(third, d)))
        no_license = [p for p in packs
                      if not any(f.lower().startswith("license")
                                 for f in os.listdir(os.path.join(third, p)))]
        if packs and not no_license:
            ok(g, "第三方素材授权", "%d 个素材包均带 License 文件" % len(packs))
        elif packs:
            warn(g, "第三方素材授权",
                 "%d 个素材包中 %s 包内无 License 文件——授权口径只收 CC0/MIT/Apache，"
                 "核对 Docs/AssetManifest.md 记录，缺记录的不要混入正式包"
                 % (len(packs), "、".join(no_license)))
        else:
            fail(g, "第三方素材授权", "Content/_ThirdParty 为空——CC0 素材没拿到")

    n_uasset = count_files(content, {".uasset"})
    n_umap = count_files(content, {".umap"})
    present = [rel for rel in EXPECTED_GENERATED
               if os.path.isfile(os.path.join(content, *rel.split("/")))]
    if len(present) == len(EXPECTED_GENERATED):
        ok(g, "装配生成资产", "代表项 %d/%d 在位（.uasset %d / .umap %d）；"
           "完整性以装配第 17 步校验为准"
           % (len(present), len(EXPECTED_GENERATED), n_uasset, n_umap))
    else:
        missing = [rel for rel in EXPECTED_GENERATED if rel not in present]
        warn(g, "装配生成资产",
             "代表项 %d/%d 在位（.uasset %d / .umap %d），缺如 %s——"
             "这些是编辑器装配产物，仓库里本来就没有；C++ 编译后跑 "
             "run_all_setup.py 17 步生成，不要当丢文件找、也不要在生成前打包"
             % (len(present), len(EXPECTED_GENERATED), n_uasset, n_umap,
                "、".join(missing[:3])),
             kind="待装配生成")


def check_scripts_and_docs(root):
    g = "6 装配/打包脚本与文档"
    editor = os.path.join(root, "Tools", "EditorScripts")
    run_all = os.path.join(editor, "run_all_setup.py")
    if os.path.isfile(run_all):
        ok(g, "run_all_setup.py", "17 步装配总入口存在")
        text = read_text(run_all)
        unreferenced = [fn for _, fn in SETUP_STEPS if fn not in text]
        if unreferenced:
            warn(g, "总入口引用", "run_all_setup.py 未提及: %s——确认 17 步顺序表没漏"
                 % "、".join(unreferenced))
    else:
        fail(g, "run_all_setup.py", "缺失——装配无总入口")
    missing = ["%s(%s)" % (label, fn) for label, fn in SETUP_STEPS
               if not os.path.isfile(os.path.join(editor, fn))]
    if not missing:
        ok(g, "装配 17 步脚本", "17 步文件齐全")
    else:
        fail(g, "装配 17 步脚本", "缺失: %s" % "、".join(missing))

    packaging = os.path.join(root, "Tools", "Packaging")
    for fn in ("Build-Android.ps1", "Build-DevAPK.bat", "Build-ShippingAAB.bat",
               "Check-Environment.ps1", "Make-Keystore.bat", "Collect-PSO.ps1",
               "Install-AndroidBranding.py"):
        if os.path.isfile(os.path.join(packaging, fn)):
            ok(g, "Packaging/%s" % fn, "存在")
        else:
            fail(g, "Packaging/%s" % fn, "缺失")

    # 全部 Python 工具语法检查（内存 compile，不落 __pycache__）
    py_files = []
    for base in (editor, packaging, os.path.join(root, "Tools", "Audit")):
        if os.path.isdir(base):
            py_files += [os.path.join(base, f) for f in sorted(os.listdir(base))
                         if f.endswith(".py")]
    syntax_bad = []
    for p in py_files:
        try:
            compile(read_text(p), p, "exec")
        except SyntaxError as e:
            syntax_bad.append("%s:%s %s" % (os.path.basename(p), e.lineno, e.msg))
    if not py_files:
        fail(g, "Python 工具语法", "Tools 下一个 .py 都没有——工程不完整")
    elif not syntax_bad:
        ok(g, "Python 工具语法", "%d 个 .py 全部可编译（仅语法，未在编辑器实跑）"
           % len(py_files))
    else:
        fail(g, "Python 工具语法", "语法错误: %s" % "；".join(syntax_bad))

    for fn in ("BuildHandoff.md", "Packaging.md", "IntegrationChecklist.md",
               "MobileArchitecture.md", "AssetManifest.md"):
        if os.path.isfile(os.path.join(root, "Docs", fn)):
            ok(g, "Docs/%s" % fn, "存在")
        else:
            fail(g, "Docs/%s" % fn, "缺失——构建机交接文档不完整")


# ---------------------------------------------------------------- 文档口径
# 文档里的数字（文件数/装配步数/图标件数）最容易过期：代码批次只改代码、
# 忘了同步 README/BuildHandoff，构建机操作者就会照旧口径找东西。这组检查
# 把三处口径与磁盘实际对一遍，偏差只报 WARN（不挡干活，但打包前要同步），
# 不报 FAIL——文档过期不是工程缺失。

# 清点工程文件时排除的生成目录（编辑器/打包产物不算仓库文件数）
GENERATED_DIRS = {"__pycache__", "Saved", "Intermediate", "Binaries",
                  "DerivedDataCache", "Packaged"}


def count_project_files(root):
    n = 0
    for dirpath, dirnames, filenames in os.walk(root):
        dirnames[:] = [d for d in dirnames if d not in GENERATED_DIRS]
        # Build/Android/res 是 Install-AndroidBranding.py 的生成物，不计
        if os.path.relpath(dirpath, root).replace(os.sep, "/") == "Build":
            dirnames[:] = [d for d in dirnames if d != "Android"]
        n += len(filenames)
    return n


def parse_string_list(path, var_name):
    """用 ast 读脚本顶层 `VAR = ["a", ...]` 字符串列表；读不到返回 None。
    不 exec 脚本（编辑器脚本 import unreal，本机跑不了也不该跑）。"""
    try:
        tree = ast.parse(read_text(path))
    except (OSError, SyntaxError):
        return None
    for node in tree.body:
        if isinstance(node, ast.Assign) and any(
                isinstance(t, ast.Name) and t.id == var_name
                for t in node.targets):
            try:
                value = ast.literal_eval(node.value)
            except ValueError:
                return None
            if isinstance(value, (list, tuple)) and all(
                    isinstance(v, str) for v in value):
                return list(value)
            return None
    return None


def check_doc_consistency(root):
    g = "7 文档口径一致性 (README/BuildHandoff vs 实际)"
    readme_path = os.path.join(root, "README.md")
    handoff_path = os.path.join(root, "Docs", "BuildHandoff.md")
    run_all_path = os.path.join(root, "Tools", "EditorScripts",
                                "run_all_setup.py")
    readme = read_text(readme_path) if os.path.isfile(readme_path) else ""
    handoff = read_text(handoff_path) if os.path.isfile(handoff_path) else ""

    # 1) README 文件数 vs 实际清点（偏差 >5% 报 WARN）
    m = re.search(r"工程文件数：\*\*(\d+)\s*个文件", readme)
    actual = count_project_files(root)
    if not m:
        warn(g, "README 文件数", "README 当前状态段没写「工程文件数：**N 个文件」，"
             "无法核对（实际清点 %d 个，不含 __pycache__/生成目录）" % actual)
    else:
        claimed = int(m.group(1))
        drift = abs(actual - claimed) / float(claimed) if claimed else 1.0
        if drift > 0.05:
            warn(g, "README 文件数",
                 "README 写 %d 个、实际清点 %d 个（偏差 %.1f%% >5%%）——"
                 "文档口径过期，同步 README/BuildHandoff 当前状态段"
                 % (claimed, actual, drift * 100))
        else:
            ok(g, "README 文件数", "README %d 个 vs 实际 %d 个（偏差 %.1f%%，"
               "不含 __pycache__/生成目录）" % (claimed, actual, drift * 100))

    # 2) run_all_setup 实际步数 vs BuildHandoff 提及步数与表格行数
    run_all = read_text(run_all_path) if os.path.isfile(run_all_path) else ""
    steps = len(re.findall(r'\("RUN_[A-Z_]+",', run_all))
    title = re.search(r"一键装配\s*(\d+)\s*步", handoff)
    table_rows = [int(n) for n in re.findall(r"(?m)^\|\s*(\d+)\s*\|", handoff)]
    if not steps:
        warn(g, "装配步数口径", "run_all_setup.py 里数不到 STEPS 开关，无法核对步数")
    elif not title:
        warn(g, "装配步数口径", "BuildHandoff 第 3 节标题没写步数，"
             "run_all_setup 实际 %d 步" % steps)
    elif int(title.group(1)) != steps or table_rows != list(range(1, steps + 1)):
        warn(g, "装配步数口径",
             "run_all_setup 实际 %d 步，BuildHandoff 标题写 %s 步、表格行号 %s——"
             "步数口径不一致，照 run_all_setup 的 STEPS 同步文档"
             % (steps, title.group(1), table_rows or "无"))
    else:
        ok(g, "装配步数口径", "run_all_setup %d 步 = BuildHandoff 标题与表格"
           "（1~%d 齐全）" % (steps, steps))

    # 3) 图标：Content/UI/Icons PNG vs import_item_icons CATALOG
    #    vs run_all_setup EXPECTED_ICONS（三处应逐字一致）
    catalog = parse_string_list(
        os.path.join(root, "Tools", "EditorScripts", "import_item_icons.py"),
        "CATALOG")
    icons_dir = os.path.join(root, "Content", "UI", "Icons")
    png_ids = sorted(fn[len("T_Icon_"):-len(".png")]
                     for fn in (os.listdir(icons_dir)
                                if os.path.isdir(icons_dir) else [])
                     if fn.startswith("T_Icon_") and fn.endswith(".png"))
    if catalog is None:
        warn(g, "物品图标口径", "import_item_icons.py 的 CATALOG 解析不到，无法核对")
    elif sorted(catalog) != png_ids:
        warn(g, "物品图标口径",
             "CATALOG %d 件与 Content/UI/Icons PNG %d 件不一致"
             "（CATALOG 独有 %s；PNG 独有 %s）——导入脚本任一 PNG 缺失整批中止，"
             "先补齐再装配" % (len(catalog), len(png_ids),
                               "、".join(sorted(set(catalog) - set(png_ids))) or "无",
                               "、".join(sorted(set(png_ids) - set(catalog))) or "无"))
    else:
        ok(g, "物品图标口径", "CATALOG %d 件 = Content/UI/Icons PNG %d 件，逐件对齐"
           % (len(catalog), len(png_ids)))
    # EXPECTED_ICONS 是生成式列表，ast literal 读不了，退而数 ItemId 字面量
    expected_block = re.search(r"EXPECTED_ICONS\s*=\s*\[(.*?)\]",
                               run_all, re.S)
    if catalog is not None and expected_block:
        expected_ids = re.findall(r'"([A-Za-z0-9_]+)"', expected_block.group(1))
        expected_ids = [i for i in expected_ids if i != "/Game/UI/Icons/T_Icon_"]
        if sorted(expected_ids) != sorted(catalog):
            warn(g, "装配后置条件图标",
                 "run_all_setup EXPECTED_ICONS %d 件与 CATALOG %d 件不一致"
                 "（后置条件少查 %s）——装配第 3/17 步会漏查图标资产，同步三处"
                 % (len(expected_ids), len(catalog),
                    "、".join(sorted(set(catalog) - set(expected_ids))) or "无"))
        else:
            ok(g, "装配后置条件图标", "EXPECTED_ICONS %d 件与 CATALOG 一致"
               % len(expected_ids))


# ---------------------------------------------------------------- 主入口

def main(argv=None):
    parser = argparse.ArgumentParser(
        description="《最后曙光》UE5 工程打包前预检（查工程本身；机器环境查 "
                    "Check-Environment.ps1）")
    parser.add_argument("project_root", nargs="?", default=None,
                        help="工程根目录（默认：本脚本上两级）")
    parser.add_argument("--strict", action="store_true",
                        help="WARN 也返回非零退出码（装配完成后全绿才打包时用）")
    parser.add_argument("--skip-audit", action="store_true",
                        help="跳过 Tools/Audit 静态审计子进程")
    args = parser.parse_args(argv)

    if args.project_root:
        root = os.path.abspath(args.project_root)
    else:
        root = os.path.abspath(os.path.join(
            os.path.dirname(os.path.abspath(__file__)), "..", ".."))

    print("=" * 72)
    print("《最后曙光 LAST DAWN》UE5 安卓版 —— 打包前工程预检")
    print("工程: %s" % root)
    print("说明: 本脚本只查工程本身；机器环境（UE/VS/JDK/SDK/NDK）另跑 "
          "Check-Environment.ps1。")
    print("      WARN【待装配生成】= 仓库里本来就没有、要在编辑器跑 17 步生成的"
          "资产，不是丢文件。")
    print("=" * 72)

    if not os.path.isdir(root):
        print("[FAIL] 工程根目录不存在: %s" % root)
        return 1

    check_uproject(root)
    eng, ars = check_config(root)
    check_signing(root, eng, ars)
    check_source(root, args.skip_audit)
    check_content(root)
    check_scripts_and_docs(root)
    check_doc_consistency(root)

    current_group = None
    for level, group, name, detail in RESULTS:
        if group != current_group:
            print("\n--- %s ---" % group)
            current_group = group
        print("[%s] %s%s" % (level, name, (" — " + detail) if detail else ""))

    n_pass = sum(1 for r in RESULTS if r[0] == PASS)
    n_warn = sum(1 for r in RESULTS if r[0] == WARN)
    n_fail = sum(1 for r in RESULTS if r[0] == FAIL)
    print("\n" + "=" * 72)
    print("汇总: PASS %d / WARN %d / FAIL %d" % (n_pass, n_warn, n_fail))
    if n_fail:
        print("结论: 有 FAIL（工程缺失/配置矛盾），先逐项修掉再编译/装配/打包。")
    elif n_warn:
        print("结论: 无 FAIL，工程本身完整自洽；WARN 按标签处理——"
              "【待装配生成】跑 run_all_setup.py 17 步，"
              "【待现场处理】构建机现场做，【注意】逐项确认。")
        print("      下一步: Check-Environment.ps1 查机器 -> 编译 C++ -> "
              "装配 17 步 -> PIE 冒烟 -> Build-DevAPK.bat"
              "（见 Docs/BuildHandoff.md）。")
    else:
        print("结论: 全绿。下一步按 Docs/BuildHandoff.md 编译/装配/打包，"
              "真机实测前不宣称能玩/不烫。")
    if n_fail or (args.strict and n_warn):
        return 1
    return 0


if __name__ == "__main__":
    sys.exit(main())

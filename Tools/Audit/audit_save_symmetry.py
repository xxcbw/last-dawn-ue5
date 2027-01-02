#!/usr/bin/env python3
# -*- coding: utf-8 -*-
"""
LastDawn UE5 存档收集/恢复对称性静态自检（无 UE 环境也能跑）。

目的：存档版本已到 v44，字段只增不减。最容易出的事故是
「收集了没恢复 / 恢复了没收集 / 新字段旧档无版本守卫拿默认值
覆盖活状态 / 旧档包装漏拷基类字段」。本脚本静态核对这四类，
不能替代真编译与真机读旧档实测。

用法：python3 Tools/Audit/audit_save_symmetry.py [工程根目录]
退出码：0 = 无 ERROR；1 = 有 ERROR（WARN 不影响退出码）。

检查项：
  S1 ULDSaveGameEx 每个数据字段在收集侧（组件 ExportToSave 或
     CapturePlayerAndWorldState）与恢复侧（组件 ImportFromSave
     或 ApplyPlayerAndWorldState）都被引用
  S2 各组件 ExportState/ImportState 引用的存档结构字段对称
     （SaveVersion 结构版本字段除外：只写不读是既定口径）
  S3 版本守卫：v13 伙伴犬 / v14 游商 / v15 净水器 /
     v16 辐射+摩托 / v17 电力+改装+繁荣度 / v18 技能 /
     v19 睡眠记录 / v20 搜刮点 / v21 探照灯 /
     v22 图鉴+血月+路牌 / v23 每日委托锚点（守卫在
     ApplyLoadedState 的任务 Import 前后，<23 保留会话锚点）/
     v24 畜牧围栏 / v25 携带动物 / v26 遗物包+捕兽陷阱 /
     v27 伤势+食物新鲜度 / v28 游商声望+瞭望塔 /
     v29 搜刮刷新点+伙伴犬装备 /
     v30 建筑升级档位（守卫在 ApplyLoadedState 的建造 Import
     前，<30 档位整段归木质、建筑照常恢复）/
     v31 鞍袋食物新鲜度（守卫在 ApplyPlayerAndWorldState 的
     犬装备 Import 前，<31 整段剥离 StorageFreshness、鞍袋
     物品照常恢复）/
     v32 营地居民（<32 整段跳过重建，不移除当前会话居民）/
     v33 地图迷雾探索（<33 整段跳过恢复，不清当前会话探索/
     不重播里程碑）/
     v34 温室大棚（<34 整段跳过恢复，不拿默认关棚覆盖活温室
     通风口）/
     v35 地窖保鲜储藏（<35 整段跳过恢复，不拿空数组清当前
     会话窖内物品）/
     v36 气象站（<36 整段跳过恢复，不拿默认开机覆盖活站
     开关）/
     v37 太阳能板（<37 整段跳过恢复，不拿默认值覆盖活板
     耐久）/
     v38 蓄电池组（<38 整段跳过恢复，不拿默认值覆盖活电量）+
     同版并入晾晒架 DryingRacks（<38 整段跳过，不清活架状态，
     与蓄电池组同版故单独核对字段守卫防假过）/
     v39 堆肥箱 CompostBins + 灌溉塔 Irrigations + 蜂箱
     Beehives（<39 整段跳过，不拿默认值覆盖活状态；三字段
     同版故逐字段核对守卫防假过）/
     v40 烛台 CandleStands + 鞣皮架 TanningRacks（<40 整段
     跳过，不拿默认值覆盖活状态；两字段同版故逐字段核对守
     卫防假过）/
     v41 风力发电机 WindTurbines + 土窑 Kilns + 熏肉架
     Smokehouses（<41 整段跳过，不拿默认值覆盖活状态；三
     字段同版故逐字段核对守卫防假过）/
     v42 织布机 Looms（<42 整段跳过）/
     v43 捕鱼笼 FishTraps + 制盐盘 SaltPans + 储水罐
     WaterTanks（<43 整段跳过；三字段同版逐字段核对）/
     v44 奶酪压制架 CheesePresses + 玻璃工坊 Glassworks +
     稻草人 Scarecrows（<44 整段跳过；三字段同版逐字段
     核对）/
     v45 石磨磨坊 Mills + 榨油坊 OilPresses（<45 整段跳
     过；两字段同版逐字段核对）/
     v4 主角状态
     在恢复侧有 LoadedSaveVersion 判定
  S4 CurrentSaveVersion 与 LDSaveGameEx.h 版本表最大 vN 一致
  S5 旧档（ULDSaveGame）包装拷贝覆盖基类全部 UPROPERTY 字段
  S6 PrepareForSave 旧 TMap 镜像覆盖 Slots + 两种溢出暂存
"""

import os
import re
import sys

ROOT = sys.argv[1] if len(sys.argv) > 1 else os.path.join(
    os.path.dirname(os.path.abspath(__file__)), "..", "..")
SRC = os.path.join(ROOT, "Source", "LastDawn")
SYS = os.path.join(SRC, "Systems")

errors, warns = [], []


def read(path):
    with open(path, encoding="utf-8", errors="replace") as f:
        return f.read()


def body_of(src, pattern):
    """取 pattern 首次出现后第一个 { } 配平的函数体。"""
    m = re.search(pattern, src)
    if not m:
        return ""
    i = src.find("{", m.end())
    if i < 0:
        return ""
    depth = 0
    for j in range(i, len(src)):
        if src[j] == "{":
            depth += 1
        elif src[j] == "}":
            depth -= 1
            if depth == 0:
                return src[i:j + 1]
    return src[i:]


# ---- S1：存档字段收集/恢复双侧引用 ----
save_ex_h = read(os.path.join(SYS, "LDSaveGameEx.h"))
sub_cpp = read(os.path.join(SYS, "LDSaveSubsystem.cpp"))
fields = re.findall(r"UPROPERTY\(\)\s+\w+\s+(\w+Data|Header);", save_ex_h)
capture = body_of(sub_cpp, r"::CapturePlayerAndWorldState\b")
apply_ = body_of(sub_cpp, r"::ApplyPlayerAndWorldState\b")
comp_src = ""
for name in sorted(os.listdir(SYS)):
    if name.endswith(".cpp"):
        comp_src += read(os.path.join(SYS, name))
exports = "\n".join(re.findall(
    r"::ExportToSave\b.*?\n\}", comp_src, re.S))
imports = "\n".join(re.findall(
    r"::ImportFromSave\b.*?\n\}", comp_src, re.S))
for field in fields:
    if field == "Header":
        continue  # 头信息由 PrepareForSave/Migrate 维护
    if field not in exports and field not in capture:
        errors.append(f"S1 {field} 收集侧无引用（ExportToSave/Capture 均未写）")
    if field not in imports and field not in apply_:
        errors.append(f"S1 {field} 恢复侧无引用（ImportFromSave/Apply 均未读）")
print(f"S1 存档字段 {len(fields)} 个（含 Header），双侧引用核对完成")

# ---- S2：组件 ExportState/ImportState 字段对称 ----
for name in sorted(os.listdir(SYS)):
    if not name.endswith("Component.cpp"):
        continue
    src = read(os.path.join(SYS, name))
    if "::ExportState" not in src or "::ImportState" not in src:
        continue
    exp = set(re.findall(r"\bData\.(\w+)", body_of(src, r"::ExportState\b")))
    imp = set(re.findall(r"\bData\.(\w+)", body_of(src, r"::ImportState\b")))
    exp.discard("SaveVersion")  # 结构版本只写不读，既定口径
    imp.discard("SaveVersion")
    if exp != imp:
        errors.append(
            f"S2 {name} Export/Import 字段不对称："
            f"只收集 {sorted(exp - imp)}，只恢复 {sorted(imp - exp)}")
    else:
        print(f"S2 {name} 字段对称 {sorted(exp)}")

# ---- S3：版本守卫 ----
for ver, label in [(4, "主角状态 PlayerStateData"), (13, "伙伴犬"),
                   (14, "游商库存"), (15, "净水器"),
                   (16, "辐射值+摩托车"),
                   (17, "电力+武器改装+营地繁荣度"),
                   (18, "技能熟练度"), (19, "睡眠记录"),
                   (20, "搜刮点"), (21, "探照灯"),
                   (22, "图鉴+血月+路牌"), (24, "畜牧围栏"),
                   (25, "携带动物"),
                   (26, "遗物包+捕兽陷阱"),
                   (27, "伤势+食物新鲜度"),
                   (28, "游商声望+瞭望塔"),
                   (29, "搜刮刷新点+伙伴犬装备"),
                   (31, "鞍袋食物新鲜度"),
                   (32, "营地居民"),
                   (33, "地图迷雾探索"), (34, "温室大棚"),
                   (35, "地窖保鲜储藏"), (36, "气象站"),
                   (37, "太阳能板"), (38, "蓄电池组"),
                   (39, "堆肥箱/灌溉塔/蜂箱"),
                   (40, "烛台/鞣皮架"),
                   (41, "风机/土窑/熏肉架"),
                   (42, "织布机"),
                   (43, "捕鱼笼/制盐盘/储水罐"),
                   (44, "奶酪压制架/玻璃工坊/稻草人")]:
    if re.search(rf"LoadedSaveVersion >= {ver}\b", apply_):
        print(f"S3 v{ver} {label} 恢复守卫在位")
    else:
        errors.append(f"S3 v{ver} {label} 恢复侧缺 LoadedSaveVersion >= {ver} 守卫")
# v38 并入晾晒架与蓄电池组同版：上面 (38, ...) 只证明恢复侧
# 有一处 >=38 守卫，DryingRacks 字段守卫被删仍会假过，故单独
# 核对字段级守卫在位
if re.search(r"LoadedSaveVersion >= 38\s*&&\s*!World\.DryingRacks\.IsEmpty\(\)", apply_):
    print("S3 v38 晾晒架 DryingRacks 恢复守卫在位")
else:
    errors.append("S3 v38 晾晒架缺 LoadedSaveVersion >= 38 && !World.DryingRacks.IsEmpty() 守卫")
# v39 三系统同版：上面 (39, ...) 只证明恢复侧有一处 >=39
# 守卫，任一字段守卫被删仍会假过，故逐字段核对守卫在位
for _field, _label in [("CompostBins", "堆肥箱"),
                       ("Irrigations", "灌溉塔"),
                       ("Beehives", "蜂箱")]:
    if re.search(rf"LoadedSaveVersion >= 39\s*&&\s*!World\.{_field}\.IsEmpty\(\)", apply_):
        print(f"S3 v39 {_label} {_field} 恢复守卫在位")
    else:
        errors.append(f"S3 v39 {_label}缺 LoadedSaveVersion >= 39 && !World.{_field}.IsEmpty() 守卫")
# v40 两系统同版：同 v39 口径逐字段核对守卫防假过
for _field, _label in [("CandleStands", "烛台"),
                       ("TanningRacks", "鞣皮架")]:
    if re.search(rf"LoadedSaveVersion >= 40\s*&&\s*!World\.{_field}\.IsEmpty\(\)", apply_):
        print(f"S3 v40 {_label} {_field} 恢复守卫在位")
    else:
        errors.append(f"S3 v40 {_label}缺 LoadedSaveVersion >= 40 && !World.{_field}.IsEmpty() 守卫")
# v41 三系统同版：同 v40 口径逐字段核对守卫防假过
for _field, _label in [("WindTurbines", "风力发电机"),
                       ("Kilns", "土窑"),
                       ("Smokehouses", "熏肉架")]:
    if re.search(rf"LoadedSaveVersion >= 41\s*&&\s*!World\.{_field}\.IsEmpty\(\)", apply_):
        print(f"S3 v41 {_label} {_field} 恢复守卫在位")
    else:
        errors.append(f"S3 v41 {_label}缺 LoadedSaveVersion >= 41 && !World.{_field}.IsEmpty() 守卫")
# v42 织布机单字段：同 v38 口径单独核对字段级守卫防假过
if re.search(r"LoadedSaveVersion >= 42\s*&&\s*!World\.Looms\.IsEmpty\(\)", apply_):
    print("S3 v42 织布机 Looms 恢复守卫在位")
else:
    errors.append("S3 v42 织布机缺 LoadedSaveVersion >= 42 && !World.Looms.IsEmpty() 守卫")
# v43 三系统同版：同 v41 口径逐字段核对守卫防假过
for _field, _label in [("FishTraps", "捕鱼笼"),
                       ("SaltPans", "制盐盘"),
                       ("WaterTanks", "储水罐")]:
    if re.search(rf"LoadedSaveVersion >= 43\s*&&\s*!World\.{_field}\.IsEmpty\(\)", apply_):
        print(f"S3 v43 {_label} {_field} 恢复守卫在位")
    else:
        errors.append(f"S3 v43 {_label}缺 LoadedSaveVersion >= 43 && !World.{_field}.IsEmpty() 守卫")
# v44 三系统同版：同 v43 口径逐字段核对守卫防假过
for _field, _label in [("CheesePresses", "奶酪压制架"),
                       ("Glassworks", "玻璃工坊"),
                       ("Scarecrows", "稻草人")]:
    if re.search(rf"LoadedSaveVersion >= 44\s*&&\s*!World\.{_field}\.IsEmpty\(\)", apply_):
        print(f"S3 v44 {_label} {_field} 恢复守卫在位")
    else:
        errors.append(f"S3 v44 {_label}缺 LoadedSaveVersion >= 44 && !World.{_field}.IsEmpty() 守卫")
# v45 两系统同版：同 v44 口径逐字段核对守卫防假过
for _field, _label in [("Mills", "石磨磨坊"),
                       ("OilPresses", "榨油坊")]:
    if re.search(rf"LoadedSaveVersion >= 45\s*&&\s*!World\.{_field}\.IsEmpty\(\)", apply_):
        print(f"S3 v45 {_label} {_field} 恢复守卫在位")
    else:
        errors.append(f"S3 v45 {_label}缺 LoadedSaveVersion >= 45 && !World.{_field}.IsEmpty() 守卫")
# v46 陶器坊 / v47 陶罐容器 / v48 蚕架 / v49 染坊 / v50 信号塔 /
# v51 蒸馏器：同口径逐字段核对守卫防假过
for _ver, _field, _label in [(46, "Potteries", "陶器坊"),
                             (47, "ClayPots", "陶罐容器"),
                             (48, "SilkwormRacks", "蚕架"),
                             (49, "DyeVats", "染坊"),
                             (50, "RadioTowers", "信号塔"),
                             (51, "Stills", "蒸馏器")]:
    if re.search(rf"LoadedSaveVersion >= {_ver}\s*&&\s*!World\.{_field}\.IsEmpty\(\)", apply_):
        print(f"S3 v{_ver} {_label} {_field} 恢复守卫在位")
    else:
        errors.append(f"S3 v{_ver} {_label}缺 LoadedSaveVersion >= {_ver} && !World.{_field}.IsEmpty() 守卫")
# v23 每日委托锚点守卫不在 ApplyPlayerAndWorldState：任务组件
# Import 在 ApplyLoadedState 内，旧档 <23 时保留会话锚点防默认 0
# 覆盖（LoadedSaveVersion < 23 判定 + 写回口同时在位才算过）
apply_loaded = body_of(sub_cpp, r"::ApplyLoadedState\b")
if re.search(r"LoadedSaveVersion < 23\b", apply_loaded) \
        and "RestoreDailyCommissionDayForLegacyLoad" in apply_loaded:
    print("S3 v23 每日委托锚点恢复守卫在位")
else:
    errors.append("S3 v23 每日委托锚点恢复侧缺 <23 守卫/写回口")
# v30 建筑升级档位守卫不在 ApplyPlayerAndWorldState：档位嵌在
# BuildingData.Pieces 内，建造 Import 在 ApplyLoadedState 先行，
# 旧档 <30 时 Import 前把档位整段归木质（建筑本身照常恢复）
if re.search(r"LoadedSaveVersion < 30\b", apply_loaded) \
        and "ELDBuildUpgradeTier::Wood" in apply_loaded:
    print("S3 v30 建筑升级档位恢复守卫在位")
else:
    errors.append("S3 v30 建筑升级档位恢复侧缺 <30 守卫/归木质口")

# ---- S4：版本号与版本表一致 ----
m = re.search(r"CurrentSaveVersion = (\d+)", save_ex_h)
current = int(m.group(1)) if m else -1
table = [int(v) for v in re.findall(r"//\s+v(\d+) =", save_ex_h)]
if table and max(table) == current:
    print(f"S4 CurrentSaveVersion={current}，版本表最大 v{max(table)}，一致")
else:
    errors.append(f"S4 CurrentSaveVersion={current} 与版本表最大 "
                  f"v{max(table) if table else '?'} 不一致")

# ---- S5：旧档包装拷贝覆盖基类字段 ----
base_h = read(os.path.join(SRC, "LDSaveGame.h"))
base_fields = re.findall(r"UPROPERTY\(\)\s+[\w<>:, ]+?\s(\w+)(?:\s*=|;)", base_h)
wrap = body_of(sub_cpp, r"::OnAsyncLoadDone\b")
for f in base_fields:
    if f"Ex->{f} = Legacy->{f}" not in wrap:
        errors.append(f"S5 旧档包装漏拷基类字段 {f}")
print(f"S5 基类字段 {base_fields} 包装拷贝核对完成")

# ---- S6：旧 TMap 镜像覆盖 ----
save_ex_cpp = read(os.path.join(SYS, "LDSaveGameEx.cpp"))
prep = body_of(save_ex_cpp, r"::PrepareForSave\b")
for token in ["InventoryData.Slots", "InventoryData.PendingOverflow",
              "InventoryData.PendingOverflowStacks"]:
    if token not in prep:
        errors.append(f"S6 PrepareForSave 旧镜像未覆盖 {token}")
print("S6 旧 TMap 镜像覆盖核对完成")

for w in warns:
    print("WARN", w)
for e in errors:
    print("ERROR", e)
print(f"结果：{len(errors)} ERROR，{len(warns)} WARN")
sys.exit(1 if errors else 0)

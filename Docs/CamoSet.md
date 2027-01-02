# 迷彩套装（CamoCap / CamoJacket / CamoPants）

> 状态：**已全接通（2027-01-02 迷彩套装批）**：新增迷彩帽
> `CamoCap`、迷彩裤 `CamoPants` 与既有迷彩外套 `CamoJacket`
> 凑整套；物品表尾登记、护甲表登记、工作台配方、图标真生成
> 2 张、隐蔽三件连乘经既有装备变更事件重算、外观 Camo 前缀
> 染色 + 专属件、损坏音布面档。计数同步物品/图标 107→109 件、
> 默认配方 75→77 条、护甲 14→16 件。存档不升版（仍 v49，
> 护甲走既有装备字段）。未编译验证（本机无 UE 环境），数值
> 均为骨架值待真机手玩调。

## 实查依据

- 染坊产物 Id 实查 `Docs/DyeVat.md` 与 `World/LDDyeVat.h`：
  迷彩布是 `DyedCloth`（布料批 Cloth×2+Herb×2 染 300 秒
  出 2），**不是** `CamoCloth`（工程内无此 Id）。本批配方
  一律吃 `DyedCloth`。
- 既有迷彩外套：Body 防御 8.5/耐久 100，配方 DyedCloth×2+
  Fiber×2 工作台 12 秒，隐蔽穿戴 ×0.85 经
  `ULDStealthComponent::SetEquipmentPerceptionMultiplier`
  由主角 `HandleEquipmentChangedForVisual` 在装备变更事件
  写入（无 Tick）。
- 同类护甲口径实查 `LDEquipmentComponent::DefaultArmorDefs()`：
  布衣套总防御 16（帽 4/60、衣 7/80、裤 5/70），皮革套 24
  （6/90、10/120、8/105），丝绸内衬皮甲套 28，废铁套 32。
- 潜行/光源钳制实查：姿态倍率蹲伏静止 0.35 起
  （`LDStealthComponent`），光源倍率与姿态连乘后感染者侧
  总钳制 0.25~1.90（`LDInfectedAIController`
  Min/MaxCombinedPerceptionMultiplier）；装备修正口自身
  硬守卫钳 0.5~1.0。

## 数值与配方

| 件 | 槽 | 防御 | 耐久 | 负重 | 品质 | 配方（工作台） | 时长 | 隐蔽 |
|---|---|---|---|---|---|---|---|---|
| 迷彩帽 `CamoCap` | Head | 5.5 | 80 | 0.4kg | Uncommon | 迷彩布 DyedCloth×1 + 纤维 Fiber×1 | 7 秒 | ×0.93 |
| 迷彩外套 `CamoJacket`（既有） | Body | 8.5 | 100 | 0.9kg | Uncommon | 迷彩布×2 + 纤维×2 | 12 秒 | ×0.85 |
| 迷彩裤 `CamoPants` | Legs | 6.5 | 88 | 0.8kg | Uncommon | 迷彩布 DyedCloth×2 + 纤维 Fiber×1 | 10 秒 | ×0.92 |

- 防御/耐久/负重均介于同槽布衣与皮革之间（帽 5.5 在布帽 4
  与皮帽 6 之间、裤 6.5 为布长裤 5 与皮裤 8 中点），整套
  总防御 20.5、总负重 2.1kg，介于布衣套 16 与皮革套 24
  之间，减伤约 25%（DefenseScaleConstant=60 口径）。
- 时长照同类护甲口径：帽 7 秒介于布帽布料版 4 秒与皮帽
  8 秒之间，裤 10 秒介于布长裤布料版 6 秒与皮裤 11 秒
  之间，均绑工作台裁切缝制同外套。
- 整套迷彩布共 5 块（1+2+2），约两批半染坊布料批产出。
- 物品表尾追加（`LDItemTypes.cpp`，不重排），Tool/单件不
  堆叠同既有护甲口径；护甲表登记
  （`LDEquipmentComponent::DefaultArmorDefs()` 表尾）；
  图标 `T_Icon_CamoCap` / `T_Icon_CamoPants` 已由
  `Tools/generate_item_icons.py` DRAWERS 真生成 256×256
  PNG 到 `Content/UI/Icons/`（只生成这 2 张，未重跑全表），
  三处清单（DRAWERS / import CATALOG / run_all_setup
  EXPECTED_ICONS）与 README/preflight 计数同步 109 件。

## 隐蔽叠加口径

- 三件连乘：帽 0.93 × 外套 0.85 × 裤 0.92 ≈ **0.727**，
  连乘钳制下限 **0.65**（整套不触下限；下限防日后加件/
  改数值叠成近隐身）。单件/两件按所穿件连乘（如只穿外套
  0.85、帽+裤 0.8556）。
- 重算点：主角既有装备变更事件
  `HandleEquipmentChangedForVisual` 每次变更整套重算三槽
  后写 `SetEquipmentPerceptionMultiplier(Clamp(连乘,
  0.65, 1.0))`。穿/卸/换装/损坏自动卸/读档恢复/死亡卸装
  都经此事件，脱下任一件即时按剩余件恢复，无 Tick 轮询。
  装备修正口自身 0.5~1.0 硬守卫比套装下限 0.65 更宽，
  不冲突。
- 与蹲伏/光源连乘不冲突：最终感知倍率 = 姿态倍率 × 装备
  连乘 × 光源倍率，感染者侧总钳制 0.25~1.90 不变。最低
  组合蹲伏静止 0.35 × 整套 0.727 ≈ 0.255，仍在总下限
  0.25 之上（贴脸攻击距离不吃倍率，照常被打）；开手电/
  靠篝火光源倍率照常把发现距离拉回去，迷彩不是隐身。
- 不进存档：读档恢复装备时事件重写。

## 外观与损坏音

- 染色判定：物品 Id `Camo` 前缀（`IsCamoArmorVisual`，
  主角 `LDPlayerCharacter.cpp`），优先级最高，先于皮革/
  废铁/防辐射判定。顺带修正既有隐患：迷彩外套防御 8.5
  此前按防御推断误判废铁套、染锈铁色且损坏音走金属档，
  本批起整套染灰绿迷彩色（头稍浅/身居中/腿深一档，低
  饱和不鲜绿）、损坏音走布面撕裂档（与布衣套同档：
  CombatHit 槽音量 0.75/音调 1.25）。
- 专属外观件照皮革套口径（每槽至少一件，混搭可认槽）：
  头槽帽檐片 `CamoCapBrim`、身槽胸前斑块贴片
  `CamoChestPatch`、腿槽双膝贴片 `CamoKneePatchL/R`，
  件类别 `ArmorPieceCamoOnly`，靠明暗系数压成深灰绿与
  服体拉开对比。表现件总数 19→23。无碰撞无阴影、复用
  同一动态材质，无 Tick、无光源（迷彩不发光、不接光源
  吸引扫描）。穿防辐射服时头罩盖住迷彩帽表现件同既有
  口径（数值仍生效）。
- 真迷彩纹理待正式网格/材质导入；当前无贴图靠色差 +
  专属件剪影认套，不假报已有迷彩贴图。

## 存档

- 护甲走既有 `FLDEquipmentSaveData` 按 ItemId+耐久落盘，
  读档查护甲表自动兼容；新 Id 旧档无此物、读档无碍。
  **不升存档版本**（当前 v49，本批未动存档版本与结构）。

## 未验项

- 未编译（本机无 UE 环境）：外观件构造、装备变更重算、
  配方/护甲表登记的编译语义待首次云构建确认。
- 真机未验：防御/隐蔽数值、配方时长、占位表现件视觉与
  帽檐/贴片位置待真机截图与手玩调；图标只验了 PNG 落盘
  与尺寸，游戏内 UI 显示待导入资产后验。

# 小麦种植线（菜园种小麦 → 石磨 → 面包）

> 状态：已接通（物品登记 + 作物定义表 + 主角播种分发 + 游商/补给箱种子来源 + 图标真生成）。
> ⚠️ **未编译、未真机验**：本机无 UE5 环境，代码只做了静态自查；数值均为骨架值，待首次云构建出包后真机手玩调。不升存档版本（见 §5）。

## 1. 背景与现状（实查）

- 此前种植线只有通用作物一条：`CropSeed`（作物种子，Resource/堆叠 50/0.05kg）→ 菜园 6 块地（`World/LDCropPlot`，Plot_Camp_01..06）→ `Food` 食料 ×3，生长 1200 秒（约一昼夜）、收获必返 1 颗种子。主角播种分发（`LDPlayerCharacter::HandleCropPlantRequested`）写死扣地块默认种子。
- 小麦 `Wheat`/面粉 `Flour`/面包 `Bread` 已随石磨磨坊集成（`Docs/Mill.md`），但小麦只有游商常售 + 补给箱采集两个来源，没有种植来源——本线补齐，闭合「种麦 → 磨粉 → 烘面包」自给链。
- 既有结算通道（本线全部复用、不另开）：5 秒一拍定时器（无常驻 Tick）、湿度/缺水减速与枯萎、施肥 `ApplyFertilizer`、温室庇护 `SetGreenhouseShelter`、灌溉浇水 `Water()`、冬季/寒潮冻害与季节倍率，全部在 `ALDCropPlot::StepGrowth` 连乘。

## 2. 作物定义表（`LDCropPlot` 新增）

`FLDCropDef`（`LDCropPlot.h`）+ 定义表 `CropDefs()`（`LDCropPlot.cpp` 匿名命名空间）：

| 种子 | 产出 | 生长时长 | 收获返种 |
|---|---|---|---|
| `CropSeed` 作物种子 | `Food` ×3 | 基准 ×1.0 = 1200 秒 | 100% 返 1 颗（旧口径逐值不变） |
| `WheatSeed` 小麦种子 | `Wheat` ×4 | 基准 ×1.25 = 1500 秒 | 85% 返 1 颗 |

- **时长用相对倍率**（`GrowthDurationMultiplier` × 地块 `GrowthDurationSeconds`）：关卡/蓝图改基准时长时各作物同比例缩放。小麦 1500 秒的理由：谷物生长期长于速生通用作物、与现有作物同量级（1.25 个昼夜）；湿度干透 600 秒不变，一茬小麦约浇水 2~3 次，养护成本高于通用作物，与更高产出对价。
- **产出 4 份**：正好磨 2 批面粉（石磨 2 麦 → 1 粉，240 秒/批）烘 2 个面包，一块地一茬 = 两顿主食（面包饱食 50）。6 块地全种小麦一轮 24 份小麦。
- **返种 85%**：期望返种 0.85 < 1，不指数刷种；15% 损耗靠游商补种（§4），种植链整体可持续。通用作物保持必返，防老玩法回退。
- 接口：`TryPlantSeed(SeedItemId)` 查表播种（未登记种子返回 false，集成方退回已扣种子）；`FindCropDef` 预检；`GetActiveGrowthDurationSeconds()` 实际时长（HUD 提示用）。旧 `TryPlant(Seed, Yield, Count)` 保留，未登记种子走地块默认时长 + 固定 `SeedReturnCount` 兜底。
- 交互提示带作物名：小麦地块显示「小麦生长中 x%」/「温室小麦生长中 x%」/「收获小麦」，与通用作物一眼区分（混种时）。占位视觉沿用既有阶段缩放/变色，未给小麦单独网格。

## 3. 播种分发（主角侧）

`HandleCropPlantRequested` 改为选种播种：

1. 背包有 `WheatSeed` → 优先种小麦（专用种子带它就是要种麦；通用 `CropSeed` 另有榨油坊投料用途，不抢先消耗）。
2. 无小麦种子 → 回退地块默认种子（通用作物，行为同旧版）。
3. 扣 1 颗种子成功才 `TryPlantSeed`；播种失败全额退回种子、不吞种；两种子皆无时 Toast 明示来源（旧版静默无反馈，本次顺带补）。
4. 播种成功 Toast 明示种了什么（「已播种小麦…」/「已播种作物…」）。

选种面板 `ULDSeedPickerWidget` 已集成接线（§8）：多种子时玩家点选、单种子直播、无种子 Toast；上面的优先序只作选项排序与面板不可用兜底。注意：地块蓝图若改过 `DefaultYield*` 自定义产出，现经定义表播种会以表内产出为准（通用作物表值与默认值一致，无实际变化）。

## 4. 种子来源与物品登记

- **新物品 `WheatSeed` 小麦种子**（`Systems/LDItemTypes.cpp` 表尾追加，不重排）：Resource/堆叠 50/0.05kg/Common，与 `CropSeed` 同规格；不可食、不登记腐败（同 CropSeed 口径）。图标 `T_Icon_WheatSeed` 已真生成（种袋 + 麦穗标 + 袋口麦粒，与 CropSeed 小芽种袋、Wheat 三束麦穗区分；灰黄低饱和），默认表图标 95 → 96 件（同批陶器坊再 +2 至 98 件，蚕架批再 +2，现 **100 件**），三处清单同步（`Tools/generate_item_icons.py` DRAWERS、`Tools/EditorScripts/import_item_icons.py` CATALOG、`Tools/EditorScripts/run_all_setup.py` EXPECTED_ICONS），生成时只单图生成、已有 95 件 PNG 校验未改动。
- **游商常售**（`World/LDWanderingTrader.cpp`）：买 10 / 卖 4 / 库存 10。定价依据：通用种子买 8/卖 3、小麦本身买 8/卖 3；专用种子略贵一档，卖价守 40% 口径；库存 10 颗够种满 6 块地并留补种。库存表行数 26 → 27（两处计数注释原写 25 已与实际不符，一并校正为 27）。
- **补给箱**（`World/LDScavengePoint.cpp` SupplyCrate 池）：35% 出 1~3 颗，低于小麦本身 55%，作开局种子来源。
- **收获返种**：85%（§2）。

## 5. 存档兼容（不升版）

- 作物种类**不需要新字段**：`FLDCropPlotSaveData`（v7 起）本就存 `SeedItemId/YieldItemId/YieldCount`，小麦地块存 `WheatSeed/Wheat/4`；生长时长倍率与返种概率读档时按 `SeedItemId` 查定义表现算（`GetActiveGrowthDurationSeconds`/`TryHarvest` 内查表），不入档。
- 旧档：无小麦地块（种子只有 CropSeed 或空地），恢复路径与数值逐值不变，不重置、不整段跳过；新物品 Id 旧档无此物、读档无碍（同 Wheat/Flour/Bread 口径）。
- 集成线无需为本线升存档版本，也无待补字段/守卫。

## 6. 改动文件清单

- `Source/LastDawn/World/LDCropPlot.h/.cpp`：`FLDCropDef` 定义表、`TryPlantSeed/FindCropDef/GetActiveGrowthDurationSeconds`、概率返种、时长倍率结算、小麦提示文案。
- `Source/LastDawn/Systems/LDItemTypes.cpp`：表尾追加 `WheatSeed`；图标计数注释 95 → 96。
- `Source/LastDawn/LDPlayerCharacter.cpp`：播种选种分发（小麦优先、失败退种、无种 Toast）。
- `Source/LastDawn/World/LDWanderingTrader.cpp/.h`：小麦种子货行；库存计数注释校正 27 件。
- `Source/LastDawn/World/LDScavengePoint.cpp`：补给箱加小麦种子行。
- `Tools/generate_item_icons.py`：`draw_wheat_seed` + DRAWERS 条目；计数 96。
- `Tools/EditorScripts/import_item_icons.py`、`Tools/EditorScripts/run_all_setup.py`：清单加 `WheatSeed`；计数 96。
- `Content/UI/Icons/T_Icon_WheatSeed.png`：新图标（256×256 RGBA，单图生成）。
- `README.md`：两处现行图标计数 95 → 96（历史批次记录不动）。
- 本文档。

## 7. 未接通 / 后续可选

- 播种选种 UI 已集成（§8）：`HandleCropPlantRequested` 按 0/1/多种分流。
- 小麦专属植株网格/成熟麦浪视觉（当前共用占位阶段色；正式网格导入后按地块指定即可）。
- 任务/图鉴条目（首次种麦/收麦成就可听 `OnCropPlanted/OnCropHarvested`，按 `SeedItemId==WheatSeed` 过滤）。
- `Docs/Mill.md` 中「种植线后续接」的旧记述已被本线完成，未回改原文（历史记录）；以本文为准。

## 8. 播种选种面板（`ULDSeedPickerWidget`，已集成）

> 状态：面板已接进主角分发（`HandleCropPlantRequested` 0/1/多种分流、点选回调扣种、取消不扣）。⚠️ 未编译、未真机验。

### 8.1 流程口径（空地块交互时）

「可播种子」= `ALDCropPlot::GetRegisteredSeedItemIds()` 登记表内（当前 `CropSeed`/`WheatSeed`，新作物登记进表自动纳入）且背包 `CountItem > 0` 的种子。按可播种数分流：

| 可播种数 | 行为 |
|---|---|
| 0 种 | 不弹面板，Toast `ULDSeedPickerWidget::GetNoSeedToastText()`（沿既有文案逐字：「没有种子（游商/补给箱可得小麦种子，草药育种得作物种子）」） |
| 恰 1 种 | 不弹面板不打扰，直接走既有扣 1 颗 + `TryPlantSeed`（失败全额退种） |
| 2 种及以上 | 弹选种面板（种子名 + ×数量大按钮 + 取消）；点选后才扣种播种，取消不扣种子、地块保持空地 |

面板本身不引用背包/地块、绝不扣种：只有玩家点选才广播 `OnSeedChosen(SeedItemId)` 一次（广播前先关面板防连点），扣种只发生在协调者收到委托后。`ClosePicker()` 程序化静默关闭（不广播取消），`CancelPicker()`/取消钮广播 `OnCancelled`。布局：居中偏上（宽 780、选项行高 112、取消钮高 100、高随选项数自适应封顶 820 滚动），根画布 `SelfHitTestInvisible`、只有面板本体吃触摸，不挡右下战斗按钮与底部中央物品栏；事件驱动无 Tick。建议 `AddToViewport(25)`（战斗 20 之上、收纳盒 30 之下）。

### 8.2 Widget API（`UI/LDSeedPickerWidget.h`）

- 选项结构 `FLDSeedPickerOption{ FName SeedItemId; FText DisplayName; int32 Count; FText DetailText; }`：`DisplayName` 留空面板按物品表自查；`DetailText` 可选小字（如「收获 小麦 ×4」）。
- `bool ShowPicker(const TArray<FLDSeedPickerOption>& Options)`：过滤空 Id/数量<=0/重复 Id，无有效选项返回 false 不显示不广播；已打开时再调 = 换选项重显。
- 委托 `OnSeedChosen(FName SeedItemId)`、`OnCancelled()`（均 `BlueprintAssignable`）。
- `void ClosePicker()`（静默）、`void CancelPicker()`（广播取消）、`bool IsPickerOpen() const`、`static FText GetNoSeedToastText()`。
- 地块侧新增只读接口：`ALDCropPlot::GetCropDefs()`、`ALDCropPlot::GetRegisteredSeedItemIds()`（登记顺序）。

### 8.3 接线实现（`HandleCropPlantRequested` 分流，已落盘）

1. 主角/HUD 持有一个 `ULDSeedPickerWidget` 实例（`CreateWidget` + `AddToViewport(25)`，默认隐藏），绑定 `OnSeedChosen`/`OnCancelled` 一次；另存弱引用 `PendingPlantPlot` 记录本次待播地块。
2. `HandleCropPlantRequested(Plot, Interactor)`：遍历 `GetRegisteredSeedItemIds()`，`CountItem>0` 的组 `FLDSeedPickerOption`（顺序建议小麦在前沿旧优先序，或登记顺序；`DetailText` 可由 `FindCropDef` 产出 + 物品表名拼「收获 X ×N」）。
3. 0 种 → Toast `GetNoSeedToastText()` 返回；1 种 → 直接走既有扣种播种段；多种 → `PendingPlantPlot = Plot; SeedPicker->ShowPicker(Options);` 返回（此时**不扣种**）。
4. `OnSeedChosen(SeedId)` 处理：校验 `PendingPlantPlot` 仍有效且 `IsEmpty()`（面板打开期间地块可能被其他路径占用/失效，失效则 Toast 提示且不扣种），再走既有「`RemoveItem(SeedId,1)` 成功才 `TryPlantSeed`、失败 `AddItem` 全额退回 + `SyncLegacyInventoryMirror` + 成功 Toast」段（建议把该段抽成 `PlantSeedOnPlot(Plot, SeedId)` 供 1 种直播与点选共用，成功 Toast 文案按种子区分沿 §3）。
5. `OnCancelled` 处理：清 `PendingPlantPlot` 即可，不扣种不 Toast（或轻提示「已取消播种」，口径自定）。切场景/打开其他面板时可调 `ClosePicker()` 静默关并清 `PendingPlantPlot`。

### 8.4 本批改动文件

- 新建 `Source/LastDawn/UI/LDSeedPickerWidget.h/.cpp`。
- `Source/LastDawn/World/LDCropPlot.h/.cpp`：仅加 `GetCropDefs()`/`GetRegisteredSeedItemIds()` 只读访问。
- 本文档 §3/§7 口径更新 + 本节。未改主角/HUD/物品表/存档/README/计数注释。

# 地图迷雾探索（Map Exploration）

> 2027-01-01 新系统。走近点亮网格、大地图迷雾遮罩、小地图标记按已探索过滤、
> 探索率百分比与 25/50/75/100% 里程碑。存档升 **v33**。
> ⚠️ 未编译验证（本机无 UE5 工具链、无显卡），无 APK、真机未验；只做了静态审计。

## 1. 网格尺度（按关卡实查定的，不是套示例值）

任务示例是 64m 一格，实查关卡后不适用：

| 依据 | 实查值 | 出处 |
|---|---|---|
| 正式骨架关卡 L_Main | 200m×200m 地面（±100m） | `Tools/EditorScripts/create_main_level.py` 摆放表注释 |
| 七区据点坐标 | 压缩摆在 ±82m 内，最远 ZONE_CORE (82, 82)m | 同上 `STRONGHOLD_PLACEMENTS` |
| 据点盒 | 30m×30m（半长 15m） | `ALDZoneStronghold` Bounds 默认 |
| LD_Camp01 | 地面 400m×400m、可玩/Nav 约 260m，七区坐标同口径 | `Docs/LevelGuide.md` §2 |
| 小地图旧覆盖面 | `MapExtent` 默认 ±400m（800m×800m 占位） | `UI/LDMinimapWidget.h` |

64m 一格在约 192m 的可探索面上只有 3×3=9 格，里程碑粒度太粗、营地预亮即近全图；
按小地图 ±400m 占位面算探索率又永远到不了 100%。故取：

- **探索边界 ±96m**（192m×192m，罩住七区 + 据点盒 82+15=97m 的主体）；
- **格边长 16m，12×12 = 144 格**（Col 沿世界 X 北、Row 沿世界 Y 东，
  与小地图映射 X 北上 / Y 东右同口径）；
- **点亮半径 24m**：格心距玩家 ≤24m 的格点亮，玩家所在格恒亮。
  站格心亮 3×3、站格角亮 2×2，行走形成约 3 格（48m）宽已探索带；
- **营地预亮半径 40m**（世界原点篝火为心，营地围墙半边 17m 外扩一圈）：
  开局静默点亮 16 格 ≈ **11.1%**，不播里程碑、不标脏；
- 里程碑门槛格数：25% = 36 格、50% = 72 格、75% = 108 格、100% = 144 格。

正式流式大地图定版后只改 `ULDMapExplorationComponent` 头文件三个几何常量
（`BoundsHalfCm` / `CellSizeCm` / `GridCols`·`GridRows`），存档带几何、读档重映射（§4）。

## 2. 点亮节律（手机架构口径）

- **无 Tick**：1Hz 定时器检查（≤1Hz），且玩家自上次检查移动 **<4m 直接跳过扫描**
  （站着不动/原地战斗只剩一次位置比较）；
- 每拍只扫点亮半径包围盒内候选格（≤4×4=16 格），**距离平方裁剪**，
  不遍历全网格、不遍历全场 Actor；
- 首拍静默补亮出生点（不误弹里程碑）；快速旅行/死亡重生等传送位移远超 4m 门限，
  下一拍（≤1s）自动点亮落点，无需各传送点单独接线；
- 普通点亮不播报；新格点亮标存档脏（`ULDSaveSubsystem::MarkDirty` 合并自动存）；
- 外部事件可调 `RevealRadiusAtLocation(Center, RadiusCm, bAnnounce)` 直接点亮一片
  （预留给 Story.md §2「登顶解锁该区地图」等，本批未接登顶触发）。

## 3. 显示接线

| 位置 | 行为 | 接线点 |
|---|---|---|
| 大地图迷雾 | 未探索格压暗（近黑灰烬色）、已探索亮显（暖灰纸色），逐格粗线填充、格间细缝；内嵌地图 `MapExtent` 对齐探索边界 ±96m（旧 ±400m 会让七区挤在图心、迷雾只占中央一块） | `ULDWorldMapWidget::BindToPlayer` 开 `bShowExplorationFog` 并绑组件；绘制在 `ULDMinimapWidget::NativePaint` |
| 大地图探索率 | 名单上方「探索率 N%（x/144 格）」；打开刷新 + 打开期间既有 1Hz 位姿定时器顺带更新，关着零开销。WBP 未绑 `ExplorationText` 时拼进名单首行 | `ULDWorldMapWidget::UpdateExplorationText` / `RefreshZoneList` |
| 小地图标记 | 结构类标记（篝火/据点/已解锁路牌/瞭望塔）只画已探索格内；右上小地图**不开迷雾遮罩**（小尺寸保可读），只吃标记过滤 | HUD `BindMapExplorationComponent` 转绑 `Minimap->BindExplorationComponent`；过滤在 `RefreshMarkersIfDue` |
| 里程碑 | 跨 25/50/75/100% 各播一次：Toast **Normal 不弹窗** + 电台日志 `AppendLogEntry`，仿四季双通道；战斗按钮常驻、物品栏位置不动 | 组件广播 `OnExplorationMessage` / `OnExplorationRadioLog`，HUD 转发 |

标记豁免（已知情报，藏了坑玩家；与既有发现口径协调、不双写）：

- **已发现搜刮刷新点**：发现判定（走近 60m）仍由搜刮点自身唯一负责
  （小地图标记刷新顺带 `MarkDiscovered`），探索组件不写其状态；
  发现半径 60m 大于点亮半径 24m，按格过滤会把刚发现的点藏掉，故豁免；
- **死亡遗物包**：自己的尸体必须能找回；
- **无线电求救信号**：电台广播的位置；
- **瞭望塔威胁点**：自家塔的实时警报情报（塔本体仍按已探索过滤）。

未绑探索组件（测试关卡/蓝图主角未挂组件）时小地图不滤标记、大地图不画迷雾、
探索率显示「未探明」——旧行为兜底，不黑图、不编造数字。
探索变化靠组件版本号脏检查，借小地图既有 ≤2Hz 标记刷新比对，变化才重过滤/重绘。

## 4. 存档 v33

- 新字段 `ULDSaveGameEx.MapExplorationData`（`FLDMapExplorationSaveData`，
  定义在组件头文件，同图鉴 v22 显式 Export/Import、不走通用分发防双写）；
- **紧凑位图**：每格 1 bit，144 格 = **18 字节**；加网格几何
  （Cols/Rows/CellSize/BoundsHalf）、里程碑掩码、结构版本，整段原始数据约 40 字节量级，
  UE 序列化开销另计，相对整档可忽略。对比 `TArray<int32>` 格下标方案：
  全图探满 144×4 = 576 字节且随探索增长，位图恒定 18 字节，故选位图；
- **旧档 <33 整段跳过恢复**（恢复侧 `LoadedSaveVersion >= 33` 守卫，
  判定用迁移前读入版本）：不拿默认空位图清当前会话已探索、不清里程碑掩码；
  之后写档开始捕获。迁移注释见 `LDSaveGameEx.cpp` v32→v33；
- **读档静默恢复**：`ImportState` 不广播里程碑、不标脏；掩码取存档值并与当前
  探索率对齐（已达成档位静默置位），绝不误弹 Toast/电台日志；
- **几何重映射**：存档带写档时的格尺/边界，读档按每个已探索格的格心世界坐标
  映射到当前网格——将来改网格尺度旧探索按位置保留，不整表作废；
  恢复时并入营地预亮圈（合法存档本就含，兜底改档/重映射后营地变黑）；
- 坏档守卫：几何非法/位图装不下声明格数时整段忽略、保留当前会话探索并打警告，不清图；
- 审计脚本 `Tools/Audit/audit_save_symmetry.py` 已同步 v33 守卫检查（S3 新增
  「v33 地图迷雾探索」，S1/S2/S4 自动覆盖新字段双侧引用与字段对称）。

## 5. 文件清单

新增：

- `Source/LastDawn/Systems/LDMapExplorationComponent.h/.cpp` — 探索组件 + 存档结构
- `Docs/MapExploration.md` — 本文档

修改（共享文件均最小追加，未动物品表/建造表/SpawnDirector）：

- `Source/LastDawn/LDPlayerCharacter.h/.cpp` — 挂 `MapExploration` 组件 + Getter
- `Source/LastDawn/Systems/LDSaveGameEx.h/.cpp` — 存档升 v33 + 新字段 + 迁移注释
- `Source/LastDawn/Systems/LDSaveSubsystem.cpp` — 显式收集 + `>=33` 守卫恢复
- `Source/LastDawn/UI/LDMinimapWidget.h/.cpp` — 绑组件、标记过滤、迷雾绘制、版本号脏检查
- `Source/LastDawn/UI/LDWorldMapWidget.h/.cpp` — 开迷雾、覆盖面对齐、探索率行、图例补迷雾说明
- `Source/LastDawn/UI/LDTouchHUDWidget.h/.cpp` — 里程碑 Toast/电台日志转发 + 小地图转绑（仿四季）
- `Tools/Audit/audit_save_symmetry.py` — v33 守卫检查

## 6. 未验项（如实）

- **未编译**：本机无 UE5 工具链，C++ 按 UE5.5 API 写，首次在装有 UE5 的机器上
  编译可能要修签名/UHT 问题；**无 APK、真机未验**（帧率/发烫/触摸均未测，
  本系统负载为 1Hz ≤16 格扫描 + 大地图打开时 144 格线描，理论可忽略，
  但不拿理论冒充实测）；
- 迷雾粗线填充的线帽/缝隙实际观感、探索率行布局须 PIE/真机看图确认；
- 登顶解锁区域地图（Story.md §2）只预留了 `RevealRadiusAtLocation` 入口，未接触发；
- 探索边界 ±96m 绑定当前骨架关卡尺度，正式大地图定版须改几何常量并复核
  100% 可达性（当前四角格心 ±88m 在地面 ±100m 内、点亮半径 24m 覆盖，几何上可达，
  但围墙/地形实际可达性未实测）。

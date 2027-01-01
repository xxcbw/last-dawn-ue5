# 建筑拆除与材料返还（BuildingDemolish）

> 状态：交互层组件已落盘（`ULDBuildingDemolishComponent`），**未编译验证**（本机无 UE 环境）、未接 HUD/输入。真正拆除走既有 `ULDBuildingComponent::DemolishPiece` 权威路径，本组件不复制第二份拆除逻辑。

## 现状摸底（2027-01-01）

- 建造配方/成本：`FLDBuildPieceDef`（`Systems/LDBuildingComponent.h`）——`Costs`（`TArray<FLDItemAmount>`）+ `DemolishRefundRatio`（默认 0.5）；内置表 `ULDBuildingComponent::DefaultDefs()`（地基 Wood×10、木墙 Plank×4、地板 Plank×6、屋顶 Plank×4+Fiber×2、篝火/工作台/储物箱/雨水收集器/净水器/尖刺/绊索/发电机/电网围栏/弩塔/探照灯等），可被 DataTable 覆盖。实际造价走 `GetEffectiveCosts`（建造熟练度折扣）。
- 既有拆除：`DemolishPiece(FGuid)` 已实现——返还 = 造价 × 返还比例 × 剩余血量比例向下取整（破损件可能返 0），`GrantItems` 入包（满包进 `PendingOverflow` 暂存），移除后 `RecalculateIntegrity` 连锁坍塌（BFS 支撑传播，无支撑结构件坍塌无返还），同步剧情计数并标脏存档。内容非空（储物箱/净水器/畜牧围栏/有猎物捕兽陷阱）由 `CanDemolishPiece` 拒绝拆除并给中文原因；捕兽陷阱已武装有诱饵可拆、诱饵不返还（见 `Docs/SnareTrap.md` 拆除保护）。
- 既有 UI：`ULDCraftBuildWidget` 已有「最近构件 + 两段确认」拆除（`FindNearestPiece` 选中、再点一次确认、返还预览 `GetDemolishRefund`）。本组件补的是射线瞄准、长按、支撑影响预演与返还「至少 1」口径，不替代面板已有路径（两者可并存，最终留哪条由集成方定）。

## 新增文件

| 文件 | 内容 |
|---|---|
| `Source/LastDawn/Systems/LDBuildingDemolishComponent.h/.cpp` | 拆除交互组件（无 Tick） |
| `Docs/BuildingDemolish.md` | 本文档 |

未改任何共享文件（`LDBuildingComponent`、README、存档、HUD、PlayerCharacter 均未动）。

## 对外 API

挂在主角身上（与 `ULDBuildingComponent`/`ULDInventoryComponent` 同 Actor）。

预览（只读，给 HUD 瞄准提示/确认文案）：

- `GetPreviewByRay(Start, Direction, OutPreview)` / `GetPreviewById(...)` / `GetPreviewNearest(...)`
- `FLDDemolishPreview`：目标名、耐久比例、实际返还 `Refund`、连锁坍塌预演 `WouldCollapseIds`、可否拆 `bCanDemolish` + 人话 `Reason`。

长按拆除（触屏主推）：

- `BeginHold(Start, Direction, OutPreview)`：瞄准锁定 + 起一次性定时器（默认 0.8s），到点自动执行。
- `RefreshHoldAim(Start, Direction)`：HUD 在按住期间 0.1s 低频调用，瞄丢/换目标自动取消。
- `CancelHold()`（松手/关面板）、`IsHolding()`、`GetHoldProgress()`（0~1，进度环轮询）。
- 委托 `OnHoldStarted` / `OnHoldCancelled`。

两段确认拆除（兼容现有面板口径）：

- `ArmDemolishByRay/ById(...)` → `ConfirmArmedDemolish(OutResult)`；待确认默认 5s 超时自动解除；`CancelArmed()`、`IsArmed()`。

一键直拆（调试/蓝图用，正式 HUD 不要绑，防误触拆地基）：

- `TryDemolish(Start, Direction, OutResult)` / `TryDemolishById(...)`。

结果与钩子：

- `FLDDemolishResult`：成功与否、返还总量 `RefundGranted`、溢出暂存部分 `OverflowToPending`、连锁坍塌 `CollapsedIds`、失败 `Reason`。
- 委托 `OnDemolishCompleted(Result)` / `OnDemolishFailed(Reason)` / `OnDemolishFxRequested(Location, PieceDefId, CollapsedCount)`（音效/粒子/震屏钩子）；另有可选 `DemolishSound` 属性，赋值即在构件位置播放。
- `CancelAll()`：读档/死亡/切场景/关面板时调用，清长按与待确认。

可调参数（EditAnywhere）：`TraceRange` 700、`MaxDemolishDistance` 600、`HoldDurationSeconds` 0.8、`ArmTimeoutSeconds` 5、`SupportPolicy`、`bTopUpRefundToHalfCost`、`DemolishSound`。

## 规则口径

- **返还**：目标 = 造价（`GetEffectiveCosts`，含熟练度折扣）× `DemolishRefundRatio`（默认 0.5）向下取整、**每项至少 1**。既有公式还乘血量比例、破损件可返 0；本组件在 `DemolishPiece` 成功后把差额经 `GrantItems` 补齐（`bTopUpRefundToHalfCost` 默认开）。例：木墙 Plank×4 → 返 2；屋顶 Plank×4+Fiber×2 → 返 Plank 2 + Fiber 1；地基 Wood×10 → 返 5。若日后把「至少 1/不乘血量」改进建造组件公式，关掉补齐开关即可，预览与实返共用同一计算。
- **满包溢出**：选「不吞」路线（同围栏/收获溢出口径）——返还全走 `GrantItems`，装不下的进 `PendingOverflow` 暂存，腾空自动补入、随存档落盘；不生成地面掉落（省 Actor/物理），也不因满包拒绝拆除。结果里 `OverflowToPending` 单独列出，HUD 应提示「背包已满，部分材料暂存」。
- **承重/支撑**：拆除前按与 `RecalculateIntegrity` 完全相同的邻接规则（|Δ|≤GridSize 三轴、MaxSupportHops 跳、地基为源、Prop 不参与）做「假装已拆」BFS 预演，算出会失去支撑连锁坍塌的件数。策略 `SupportPolicy`：`WarnAndAllow`（默认，确认文案带坍塌件数，执行后真坍塌无返还）/ `BlockIfWouldCollapse`（会连锁就拒绝，提示先拆上方件）。限制：预演与真坍塌共用同一套简化邻接模型（非真实结构力学），件与件斜对角相邻也算支撑，与现有完整性模型一致。
- **瞄准对号**：射线（ECC_Visibility）打中 `ALDBuildPiece` 后按 Actor 位置对号建造记录（生成时位置精确对应，容差取 min(150, 半格) 防串邻件）。容差内无记录 = 关卡预置件，不可拆并提示「非自建」。限制：建造组件无公开 Actor→Id 接口，故用位置对号；若日后给 `ULDBuildingComponent` 加公开 `FindIdForActor`，应换用它。
- **距离**：玩家到构件水平距离 > `MaxDemolishDistance` 不许拆（防隔墙拆家），长按到点执行前复检存在/可拆/距离。
- **手机架构**：无常驻 Tick；长按与待确认超时各一个一次性定时器；射线只在瞄准/按下/低频刷新时打；进度是纯时间差计算。

## 主 agent 集成时要在共享文件接什么

1. **挂组件**：`ALDPlayerCharacter` 构造里 `CreateDefaultSubobject<ULDBuildingDemolishComponent>`（与建造/背包组件并列）。
2. **输入绑定**：触屏拆除钮（建议放建造面板/放置模式内，非战斗常驻钮，避免误触）按下 → `BeginHold(相机位置, 相机朝向)`，松手 → `CancelHold()`，按住期间既有 0.1s 定时器调 `RefreshHoldAim` + `GetHoldProgress` 刷进度环；或沿用两段确认 `ArmDemolishByRay`/`ConfirmArmedDemolish`。键鼠可绑长按 X / 两段确认 Delete 等，Enhanced Input 动作在 PlayerCharacter 侧加。
3. **HUD**：绑 `OnHoldStarted/OnHoldCancelled` 显示/隐藏进度环与确认文案（文案须带 `Preview.Refund` 与 `WouldCollapseIds.Num()` 坍塌警告）；绑 `OnDemolishCompleted` Toast 返还（`OverflowToPending` 非空时加「背包已满，部分暂存」）；绑 `OnDemolishFailed` Toast 原因；绑 `OnDemolishFxRequested` 播尘土粒子/震屏（或给 `DemolishSound` 赋值）。与现有 `ULDCraftBuildWidget` 最近构件拆除并存时注意别两条路同时响应同一按钮。
4. **存档**：不需要。本组件不进存档、不升版本；拆除落盘由 `DemolishPiece` 标脏完成，溢出暂存已有落盘。读档完成/死亡时调 `CancelAll()` 即可。
5. **可选收尾**：若决定返还口径长期如此，可把「至少 1」并入 `ULDBuildingComponent::GetDemolishRefund` 并关 `bTopUpRefundToHalfCost`；若加公开 `FindIdForActor`，替换位置对号。

## 未验什么

- 未编译（本机无 UE 环境）：UHT 委托签名（结构体 const 引用参数）、定时器、射线接口均为常规用法但未经编译器确认。
- 未真机验证：长按手感/时长、射线瞄准墙/地基/屋顶的对号准确性、进度环表现、坍塌警告文案可读性。
- 数值（700/600/0.8s/5s）为骨架值，待真机手玩调；返还比例沿用构件表 `DemolishRefundRatio`。
- 预演坍塌与真坍塌一致性未实测（同规则复刻，理论一致；若建造组件邻接规则日后改动，本组件预演需同步）。

# 桑叶饲料（蚕架投料优先级）

> 状态：**已落地（2027-01-02 桑叶线）**。本文件为新增独立
> 文档（不并入 `Docs/SilkwormRack.md`：该文件是蚕架集成批
> 的历史记录，其 §1「无桑叶、饲料暂用 Fiber」口径自本线起
> 被本文取代，蚕架本体数值/存档/建造仍以该文件为准）。
> 本机无 UE 环境，**未编译验证**，数值均为骨架值待真机手玩调。
> 物品计数/三处图标清单同步由主线统一处理，本线未改
> README 与计数文档。

## 1. 物品

| 项 | 值 |
|---|---|
| 物品 Id | `MulberryLeaf`（桑叶） |
| 登记位置 | `Systems/LDItemTypes.cpp` 默认表表尾追加（SilkCloth 之后，不重排、不升存档版） |
| 类别/堆叠/重量 | Resource / 50 / 0.05kg（堆叠与同类植物 Herb 一致，鲜叶更轻） |
| 品质 | Common；不可食、不登记腐败（同 Herb 口径） |
| 图标 | `Content/UI/Icons/T_Icon_MulberryLeaf.png`（`Tools/generate_item_icons.py` 新增 `draw_mulberry_leaf` 真生成，单片大叶+桑葚串，与草药束区分；脚本重跑其余 100 件内容无变化） |

## 2. 来源（采集附带，真实接通一条）

选采集而非搜刮池/游商：已有灌木类采集结构
（`ALDGatherable` 通用 `ResourceName` 节点，关卡实摆 Herb
草药节点 4 处×2 刀、Fiber 纤维节点在营地外环带轮换中），
桑叶挂进植物节点最贴合「野桑混生灌木顺手摘叶」，且不改
关卡脚本。

- `LDGatherable::Harvest`：`ResourceName` 为 `Herb` 或
  `Fiber` 时，每次采集 **35%** 概率附带桑叶 **×1**
  （`MulberryLeafBonusChance01=0.35` /
  `MulberryLeafBonusCount=1` / `MulberryLeafItemId`，
  均为 EditAnywhere，概率设 0 关闭；其余节点不掷骰）。
- 入包走 `AddResource` 同主产出口径：满包进溢出暂存
  `PendingOverflow`（随存档、腾位补发），**不吞**；
  任务/成就/采集熟练度只报实际入包差值（同主产出
  「宁可少报不误报」口径）；桑叶真入包也播采集音。
- 独立一掷：不叠难度产量倍率与熟练度额外产量概率。
- 折算参考：草药 4 节点一轮 8 刀期望约 2.8 片，纤维
  节点另计；一满架桑叶需 8 片，靠多轮采集攒，纤维
  退路保证不断粮。

## 3. 蚕架投料优先级

主角 `HandleSilkwormRackInteractRequested` 单键分发
（破损修理 > 取丝 > 投饲料不变），投饲料段改为：

1. 背包桑叶 ≥2 → 扣桑叶 ×2，`TryLoadFeedKind(MulberryLeaf)`；
2. 否则纤维 ≥4 → 扣纤维 ×4，`TryLoadFeedKind(Fiber)`；
3. 两种都不够 → 不扣料，Toast 写清两种用量与桑叶来源。

| 饲料 | 每层用量 | 结茧周期（春夏） | 产丝 |
|---|---|---|---|
| 桑叶 `MulberryLeaf`（优先） | 2 片（`MulberryFeedPerLayer`） | 900×0.8=**720 秒**（`MulberryCycleMultiplier=0.8`，快 20%） | 蚕丝 ×2（不变） |
| 纤维 `Fiber`（退路） | 4 份（`FeedPerLayer`） | 900 秒 | 蚕丝 ×2 |

- **加成选结茧更快、不选产丝+1**：周期缩短在投料时
  直接写进该层 `RemainingSeconds`，该字段已在存档
  结构 `FLDSilkwormLayerSaveData` 内——饲料种类不另设
  字段、**不升存档版本**，读档后加成不丢（导入钳
  [0, 900]，桑叶层 720 在界内）。产丝+1 需逐层饲料
  标记持久化，故不选。代价：`GetLayerProgress01`
  分母恒标准周期，桑叶层起始进度约 20%（与周期
  x0.8 同口径，已在头文件注明）。
- **失败全退不吞料**：先扣包后投，`TryLoadFeedKind`
  返回 false（满架等）把同种饲料全额退回背包；
  扣包失败直接返回不投。旧 `TryLoadFeed` 保留为
  纤维兼容入口（等价 `TryLoadFeedKind(Fiber)`）。
- 用量/Id 查询统一走蚕架 `GetFeedCostPerLayer(Kind)` /
  `GetFeedItemId(Kind)`，主角与状态文案共用防漂移；
  `OnFeedLoaded` 的 `FeedCount` 为本层实际用量
  （桑叶 2 / 纤维 4），委托签名不变。
- Toast/提示区分两种饲料：成功分「已投桑叶上层
  （耗桑叶 x2，结茧快 20%，…）」/「已投纤维上层
  （耗纤维 x4，…）」；`GetStatusText` 空层提示同时
  写两种用量与周期。反馈走既有单槽 Toast，不弹窗。
- 季节倍率/酸雨/寒潮/破损暂停、蚕丝仓、拆除守卫
  口径不变；冬季投的桑叶层照样休眠等春，720 秒
  剩余不因休眠清零。

## 4. 手机架构

无新增 Tick：采集附带只在 `Harvest` 事件内掷一骰；
蚕架仍 5 秒一拍定时器、空架停表。无新 Actor/粒子/AI，
默认均衡档与极致档行为一致，热降级静默不弹窗。

## 5. 改动文件

- `Source/LastDawn/Systems/LDItemTypes.cpp`：表尾登记
  `MulberryLeaf`。
- `Source/LastDawn/LDGatherable.h/.cpp`：桑叶附带掉落
  配置与掷骰入包。
- `Source/LastDawn/World/LDSilkwormRack.h/.cpp`：
  `ELDSilkwormFeedKind`、桑叶用量/周期倍率/Id 配置、
  `TryLoadFeedKind` + 查询接口、状态文案双饲料。
- `Source/LastDawn/LDPlayerCharacter.cpp`：蚕架投料
  优先级分发与区分 Toast。
- `Tools/generate_item_icons.py` + `Content/UI/Icons/
  T_Icon_MulberryLeaf.png`：图标真生成。
- 本文件。未改：存档版本/结构、README、计数文档、
  关卡脚本、搜刮池、游商。

## 6. 未验项

- 未编译（本机无 UE 环境）：枚举/接口已按既有范式
  静态对齐，首次云构建以编译结果为准。
- 35% 附带率、桑叶 2 片/层、周期 x0.8 均为骨架值，
  待真机手玩调（攒满一架桑叶的节奏、与纤维退路的
  取舍是否成立）。
- 图标导入清单（`import_item_icons.py` CATALOG）与
  计数同步待主线统一处理；导入前 UI 回退色块、
  物品本身可正常入包使用。
- 满包溢出暂存、投料失败全退、读档后桑叶层剩余
  秒数保持，均待真机/PIE 实测。

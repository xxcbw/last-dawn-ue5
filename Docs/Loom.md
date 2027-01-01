# 织布机（纤维织布：Fiber → Cloth）

> 状态（2027-01-01）：C++ 代码完成（`Source/LastDawn/World/LDLoom.h/.cpp`，
> 本线只新建这三个文件）；**未编译、无 APK、真机未验**（本机无 UE 环境）。
> 数值均为骨架值，待真机手玩调。建造表/主角交互/存档/物品表/关卡预置
> 均待主线集成（见 §5），新物品 `Cloth` 布料由主线登记，本类只按
> Id `"Cloth"` 引用。

## 1. 玩法闭环

采集纤维盈余 → 织布机投料 → 织造等待（不怕雨）→ 取布料 → 绷带/布衣：

1. 在建造面板造「织布机」（建议造价：木板 Plank x8 + 木材 Wood x4 +
   纤维 Fiber x4，耐久 180，见 §5；建造表待主线登记）。
2. 走近织布机按交互键投纤维：每织位投 **4 Fiber → 1 Cloth**。
   4 个织位**并行**织造（投上的织位同时织，与晾晒架/鞣皮架同口径），
   满机拒投、不吞料；一次交互投一位，主线分发可循环投满（见 §5.3）。
3. 每位 **360 秒**织成（一天 20 分钟口径约 3/10 个昼夜：投满
   16 纤维约 6 分钟收 4 匹布）。成品进成品仓（上限 12 件 = 三满机
   产出）；成品仓满时织成的布暂留织位占位，取走成品后自动入仓，
   不溢出、不吞料。
4. **雨天/酸雨不暂停**：织造是室内手艺，与晾晒架/鞣皮架露天风干怕雨
   明确区分——投上料不用看天，雨天投料/取货/织造全部照常。本类不查
   天气系统、无天气依赖。
5. **破损暂停**：耐久 <= 30%（`BrokenHealthFraction`，同鞣皮架/温室
   破损线）时木框松散暂停织造，进度保留、不吞料，修理回破损线以上
   自动恢复；投料/取货破损时照常，交互优先走修理分发。
6. 有成品时交互键优先取布；满包/超重取 0 件、布料留机不吞，容量够
   多少取多少。织位有料或成品仓非空时拒绝拆除（先取空再拆）。

单一交互键优先级：破损修理 > 取布 > 投纤维（与 `GetInteractPrompt`
文案一致）。全部反馈走 HUD Toast Normal，不弹窗；战斗按钮常驻、
物品栏布局不受影响。

## 2. 布料用途（已落地：双轨，单轨建议未采纳）

布料消耗口已落地（`LDCraftingComponent.cpp`），口径为**双轨**，
与绷带双轨（`Bandage` 纤维版 + `BandageFromCloth` 布料版）
一致：加工链是回报、不是门槛。评估与数字见
Docs/ClothArmorRecipe.md。

| 配方 | 纤维版（保留，前期保命随身直搓） | 布料版（新增，吃织布机布料） |
|---|---|---|
| 绷带 Bandage | Fiber x2 + Herb x1，随身，出 1 | `BandageFromCloth`：Cloth x1 + Herb x1，随身，出 2 |
| 布帽 ClothCap | Fiber x3，6s | `ClothCapFromCloth`：Cloth x1，4s |
| 布夹克 ClothJacket | Fiber x6，10s | `ClothJacketFromCloth`：Cloth x1 + Fiber x1，7s |
| 布裤 ClothPants | Fiber x5，8s | `ClothPantsFromCloth`：Cloth x1，6s |

- 布衣整套纤维当量：纤维版 14、布料版 13（1 布 = 4 纤维，
  3 匹布 4 织位并行一轮 360 秒后台织，缝制 24s → 17s）；
  布帽单件当量 +1 是整数下限，整套仍净省 1（见
  Docs/ClothArmorRecipe.md §3）。
- 两版均随身可做（无 Station 绑定）；产物 Id 不变，护甲表/
  物品表/存档/图标不用动。
- 本节原「单轨替换」建议（绷带改 Cloth x1+Herb x1 出 1、
  布帽 Cloth x1、布夹克 Cloth x2、布裤 Cloth x1+Fiber x2，
  整套当量 18）**未采纳**：会把第一套布衣卡在织布机造价
  （木板 8+木材 4+纤维 4）之后，压没布衣与皮革套的解锁
  间隔；双轨下第一套时点与改动前完全一致（理由见
  Docs/ClothArmorRecipe.md §2）。
- 布料不塞进皮革/废铁套配方，避免三条加工链互相抢料；
  布料定位是前期衣物 + 医疗耗材的中间品。
- `Cloth` 物品已登记（物品表尾）：Resource 类、堆叠 20、
  负重 0.2kg、Common 品质；不进腐败表，不进快捷栏。

## 3. 与晾晒/鞣皮的定位差异（加工链三件）

| | 织布机（本线） | 晾晒架 DryingRack | 鞣皮架 TanningRack |
|---|---|---|---|
| 机制 | 4 纤维织 1 布，中间品 | 生食变干货，耐储口粮 | 生皮鞣皮革，护甲材料 |
| 造价 | 木板 8 + 木材 4 + 纤维 4 | 木板 4 + 纤维 4 | 木板 8 + 纤维 6 |
| 耐久 | 180 | 120 | 160 |
| 容量/吞吐 | 4 织位并行、360 秒/匹 | 6 架位并行、600 秒/件 | 6 架位并行、900 秒/张 |
| 天气 | **雨天不暂停**（室内手艺） | 雨天/酸雨暂停 | 雨天/酸雨暂停 |
| 破损 | <=30% 暂停织造 | 不暂停（轻木架） | <=30% 暂停鞣制 |

## 4. 手机架构口径

- 无 Tick：仅机上有占用织位时跑 5 秒一拍（0.2Hz）定时器，首拍随机
  错峰；空机停表零轮询（只有成品待取也停表；破损暂停期间保持跑表
  查修理恢复）。数值远距照常推进，距离裁剪只裁视觉刷新（布面显隐/
  颜色、成品布堆，`VisualCullDistance` 6000cm，交互强刷）。
- 不查天气：雨天不暂停就没有天气单例查询，默认均衡档比晾晒/鞣皮
  还少一次枚举读 + 酸雨组件查询。破损判定每拍现查耐久两次浮点比较。
- 占位视觉：底座引擎 Cube 木台板 + 木褐染色；木框双立柱/顶梁/底梁、
  支脚、8 条经线竖条、梭杆横杆、卷布轴布卷引擎基础形染色拼装常驻
  （灰黄低饱和，不白膜），与建造 ghost 共用
  `GetPlaceholderPartLayouts()` 同一张布局表，预览 = 实放空机形状；
  4 面布面随织位占用显隐，颜色 = 状态提示（织造中浅米灰 / 织成
  浅布黄 / 破损灰褐；无雨天湿灰，与晾晒架区分），成品布堆随成品仓
  显隐。蓝图指定正式网格后不覆盖不染色（拼装件恒染色）。
- 织造进度推进不标脏（防自动存周期写盘）；投料/取货标脏合并自动存。
- 默认均衡档不新增常驻负载：空机零开销，织造中每机 0.2Hz 几次
  整数/浮点比较。静默降级、无弹窗提示。

## 5. 集成清单（待主线接，本线未改任何现有文件）

1. **物品登记**：物品表尾追加 `Cloth` 布料（建议值见 §2 末条）+
   图标生成与 import 清单计数同步。`Fiber` 已在物品表（纤维，
   Resource/堆叠 99/0.1kg），造价三 Id `Plank`/`Wood`/`Fiber`
   均实查存在，无需换 Id。
2. **建造表登记**：`ULDBuildingComponent::DefaultDefs` 尾部加
   `Loom` 行（仿 TanningRack 行）：名称「织布机」、
   `ELDBuildSnapType::Prop`、造价引用 `ALDLoom::BuildCosts()`
   （木板 Plank x8 + 木材 Wood x4 + 纤维 Fiber x4）、耐久
   `ALDLoom::SuggestedMaxHealth`（180），PieceClass 显式指
   `FSoftObjectPath(TEXT("/Script/LastDawn.LDLoom"))`；include
   `World/LDLoom.h`。ghost 实形预览走
   `ALDLoom::GetPlaceholderPartLayouts()`（`SetPreviewParts`）。
3. **拆除守卫**：`CanDemolishPiece` 加织布机分支：Cast 到 `ALDLoom`
   后查 `CanDemolish()`，非空拒绝并给文案
   （「织布机上还有东西，先取空再拆」）。
4. **主角交互分支**：`ALDPlayerCharacter::Interact()` 射线分支在
   鞣皮架分支旁加 `Cast<ALDLoom>`：先
   `Loom->OnLoomInteractRequested.AddUniqueDynamic(...)` 绑处理，
   再 `Loom->Interact(this)` 并 return。处理函数分发：破损先走修理；
   有成品取布（`CapacityFor(ClothItemId)` 预检、`TryTakeCloth`、
   入包剩余 `AddReadyCloth` 退回）；其余投纤维（背包纤维 >=
   `FiberPerSlot` 时扣 4 后 `TryLoadFiber`，返回 false 全额退回；
   想一次投满就循环扣+投、任一轮失败退回该轮并停）；纤维不足/满机
   Toast 说明（明说每位要 4 纤维）。
5. **配方改吃布（已完成，见 §2）**：绷带/布衣已双轨落地
   （纤维版保留 + 布料版新增，见 Docs/ClothArmorRecipe.md），
   单轨替换建议未采纳，前期退路保留。
6. **存档落盘（升 v42）**：结构 `FLDLoomSaveData` 已定义在
   `World/LDLoom.h`（LoomId / Location / Rotation / Health /
   Slots[bOccupied+RemainingSeconds] / ReadyClothCount），
   `ExportState`/`ImportState` 已实现且字段对称。主线升存档 v42：
   `LDSystemSaveData.h` 的 `FLDWorldSaveData` 尾部加
   `TArray<FLDLoomSaveData> Looms`；收集侧全图
   `GetAllActorsOfClass(ALDLoom::StaticClass(), ...)` 逐机守空 Id/
   重复 Id 只捕获第一台 `ExportState()`（空机也入档）；恢复侧守卫
   `LoadedSaveVersion >= 42`（旧档整段跳过、织布机保持初始空机），
   在建造组件 ImportFromSave 之后按 LoomId 对号 `ImportState`，
   跳过 `IsActorBeingDestroyed` 的旧自建件。离线织造不结算
   （存剩余秒数本身，读档从原值继续）。
7. **关卡预置（可选）**：`create_main_level.py` 幂等摆 1 台预置机
   于营地工作台旁空地（与工作台/鞣皮架组成加工区，避开篝火
   交互半径重叠），`LoomId = Loom_Camp_01`，空机开局；校验脚本
   同步登记。玩家自建机不依赖此步。

未改：物品表、建造表、主角交互、存档、配方、电力、EditorScripts、
公众 v58、网页版。

## 6. 数值表（骨架值）

| 项 | 值 | 依据 |
|---|---|---|
| 建造造价 | 木板 8 + 木材 4 + 纤维 4，耐久 180 | 机架/卷布轴/经线引线、无废铁；加工设施档，重木机架耐久高于鞣皮架 160 |
| 投料/产出 | 4 Fiber → 1 Cloth | 散纤维织整匹，材料浓缩换配方门槛 |
| 织造时长 | 360 秒/匹 | 约 3/10 个昼夜；快于晾晒 600/鞣皮 900（室内手艺、无天气风险，等待短一档） |
| 织位/成品仓 | 4 位并行 / 12 件 | 投满 16 纤维约 6 分钟收 4 匹；成品仓 = 三满机产出 |
| 雨天 | 普通雨/酸雨不暂停 | 室内手艺，与晾晒/鞣皮露天风干区分 |
| 破损 | 耐久 <=30% 暂停、不丢料 | 同鞣皮架/温室破损线 |

## 7. 未验项（如实）

- 未编译（本机无 UE）、无 APK、真机未验：交互射线命中、建造放置
  Spawn 本体、ghost 实形预览、Toast 显示、占位拼装比例（木框/
  经线/布面/布卷）均待首次编译 + 真机横屏截图验收。
- 建造/主角交互/存档 v42/物品登记均未接入（§5）：接入前织布机
  只能靠关卡手工摆放 + 蓝图绑委托验证，读档清零为已知缺口。
- 布料配方已双轨落地（§2、Docs/ClothArmorRecipe.md），Cloth
  消耗口为绷带/布衣布料版；配方列表六条布衣（纤维/布料各
  三）的显示与排序待真机看。

# 晾晒架（风干保鲜：生肉/生鱼 → 肉干/鱼干）

> 状态（2027-01-01）：C++ 代码 + 图标 + 集成接线完成（建造表登记、
> 主角交互分发、腐败登记、存档并入 v38、图标 import 清单 87 件，见 §5）；
> **未编译、无 APK、真机未验**（本机无 UE 环境）。数值均为骨架值，
> 待真机手玩调。关卡预置架（§5.7 可选）未摆，玩家自建不依赖此步。

## 1. 玩法闭环

打猎/钓鱼盈余 → 晾晒架投料 → 风干等待（怕雨）→ 取干货 → 耐储口粮：

1. 在建造面板造「晾晒架」（建议造价：木板 Plank x4 + 纤维 Fiber x4，
   耐久 120，见 §5；建造表已登记）。
2. 走近晾晒架按交互键投料一件：**生肉 RawMeat → 肉干 DriedMeat** 或
   **生鱼 RawFish → 鱼干 DriedFish**，1:1 转化。6 个架位**并行**晾晒
   （挂上去同时风干，与发酵桶串行批次区分），满架拒投、不吞料。
3. 每件 **600 秒**晾成（一天 20 分钟口径约半个昼夜：早上挂、傍晚收；
   满架 6 件并行约 10 分钟全成）。成品进成品仓（肉干/鱼干各 12 件
   = 两满架产出）；成品仓满时晾成的件暂留架位占位，取走成品后自动
   入仓，不溢出、不吞料。
4. **雨天暂停**：普通雨（`ALDWeatherSystem::CurrentWeather == Rain`）
   或酸雨进行中（主角 `ULDAcidRainComponent::IsAcidRaining()`，酸雨
   未必伴随普通雨故两处都查）暂停全部架位进度，进度保留、不吞料、
   雨停自动继续；投料/取货雨天照常。沙尘暴/雾不暂停。关卡无天气
   系统时按无雨照常晾（不因缺天气单例锁死设施）。
5. 有成品时交互键优先取货；满包/超重取 0 件、成品留架不吞，容量够
   多少取多少。架上有料或成品仓非空时拒绝拆除（先取空再拆）。

单一交互键优先级：取货 > 投料（与 `GetInteractPrompt` 文案一致）。
两种原料都有时集成方定投料优先序，建议先投腐败更快的生鱼
（4.5/游戏小时 > 生肉 4.0）。全部反馈走 HUD Toast Normal，不弹窗；
战斗按钮常驻、物品栏布局不受影响。

## 2. 干货数值（耐储换口感）

物品登记在物品表尾（`LDItemTypes.cpp` DefaultDefs 末尾追加，不重排、
不升存档版本）：

| 项 | 肉干 DriedMeat | 鱼干 DriedFish | 对照 |
|---|---|---|---|
| 类别/堆叠/快捷栏 | Consumable / 20 / 可用 | 同左 | 同生/熟肉鱼 |
| 负重 | 0.2kg | 0.15kg | 生肉 0.4 / 生鱼 0.3，脱水减半 |
| 饱食 | 40 | 36 | 烤食 60 / 烤鱼 55、食料 35、生肉 15 / 生鱼 12 |
| 回血/水分 | 0 / 0 | 0 / 0 | 烤食/烤鱼回血 5；干货不解渴（`RestoreWater` 负值在食用结算被 `>0` 守卫挡掉、写负数不生效，故如实留 0，不假装扣水） |
| 品质 | Common | Common | 低成本保鲜，不抬稀缺度 |
| 腐败 | 0.1/游戏小时 | 0.1/游戏小时 | 见下，已登记腐败表 |

腐败口径：`Docs/FoodSpoilage.md` 干粮档为 0.05~0.1/游戏小时，取上限
0.1——慢于食料 0.5 与发酵酿 0.3、远慢于烤食/烤鱼 1.5 与生肉 4.0/
生鱼 4.5；新鲜度 100 → 腐败档 25 约 750 游戏小时（约 31 天），
背包里放一个月才烂。已在 `ULDFoodSpoilageComponent::DefaultTable()`
登记两行 0.1（非生食，不进 `bRaw`，生食感染不适用）。

图标 `T_Icon_DriedMeat.png` / `T_Icon_DriedFish.png` 已由
`Tools/generate_item_icons.py` 真生成（256x256 RGBA，麻绳横杆挂肉条 /
吊整鱼，灰黄低饱和）；物品表、generate DRAWERS 与 import CATALOG
三处已同步，**默认表图标现 87 件**（集成前导入脚本按 72 件计划，
现已补两条，新图标随整批导入进游戏资产）。

## 3. 与地窖/发酵的定位差异（保鲜链三档）

| | 晾晒架（本线） | 地窖 RootCellar | 发酵桶 FermentBarrel |
|---|---|---|---|
| 机制 | 转化：生食变干货，物品本身极慢腐 | 储藏：放进去慢腐（×0.15~0.35） | 加工：食料盈余换增益饮品 |
| 造价 | 木板 4 + 纤维 4（最低） | 木板 10 + 废铁 4 + 纤维 6 | 木板 6 + 废铁 2 + 纤维 2 |
| 耐久 | 120 | 300 | 160 |
| 容量/吞吐 | 6 架位并行、600 秒/件 | 24 格仓储 | 4 批串行队列、480 秒/批 |
| 代价 | 饱食低于烤食、不回血不解渴、怕雨 | 占仓储格、破损保鲜失效 | 吃食料+净水、产出是饮品非口粮 |
| 适用 | 前期无电无窖、打猎钓鱼盈余转远行口粮 | 中后期大宗囤粮 | 种植盈余转壮行增益 |

三者不互斥：生肉可先晾成肉干再进地窖（腐败速率再乘地窖倍率），
但干货本身已极慢腐，地窖格子留给生/熟食更划算——数值上自然分工，
不另设互斥规则。

## 4. 手机架构口径

- 无 Tick：仅架上有占用架位时跑 5 秒一拍（0.2Hz）定时器，首拍随机
  错峰；空架停表零轮询（只有成品待取也停表）。数值远距照常推进，
  距离裁剪只裁视觉刷新（挂条显隐/颜色、成品筐，
  `VisualCullDistance` 6000cm，交互强刷）。
- 雨天判定每拍只读缓存的天气系统弱引用枚举 + 主角酸雨组件查询，
  不全图扫描（天气单例只在缓存失效时找一次，同雨水收集器口径）。
- 占位视觉：底座引擎 Cube 木台板 + 木褐染色，双立柱/横杆/底部横撑/
  成品筐引擎基础形染色拼装（灰黄低饱和，不白膜）；6 条挂肉条随架位
  占用显隐，颜色 = 状态提示（生肉暗红 / 生鱼灰蓝 / 晾成深褐 / 雨天
  湿灰），成品筐随成品仓显隐。蓝图指定正式网格后不覆盖不染色
  （拼装件恒染色）。
- 晾晒进度推进不标脏（防自动存周期写盘）；投料/取货标脏合并自动存。
- 默认均衡档不新增常驻负载：空架零开销，晾晒中每架 0.2Hz 几次
  整数/浮点比较 + 一次天气枚举读。静默降级、无弹窗提示。

## 5. 集成清单（2027-01-01 集成批已接，§5.7 可选未做）

1. **建造表登记**：`ULDBuildingComponent::DefaultDefs` 尾部加
   `DryingRack` 行（仿 FermentBarrel 行）：名称「晾晒架」、
   `ELDBuildSnapType::Prop`、造价引用 `ALDDryingRack::BuildCosts()`
   （木板 Plank x4 + 纤维 Fiber x4）、耐久
   `ALDDryingRack::SuggestedMaxHealth`（120），PieceClass 显式指
   `FSoftObjectPath(TEXT("/Script/LastDawn.LDDryingRack"))`；
   include `World/LDDryingRack.h`。ghost 预览仍是基类占位盒。
2. **拆除守卫**：`CanDemolishPiece` 加晾晒架分支：Cast 到
   `ALDDryingRack` 后查 `CanDemolish()`，非空拒绝并给文案
   （「晾晒架上还有东西，先取空再拆」）。
3. **主角交互分支**：`ALDPlayerCharacter::Interact()` 射线分支在
   发酵桶分支旁加 `Cast<ALDDryingRack>`：先
   `Rack->OnDryingInteractRequested.AddUniqueDynamic(...)` 绑处理，
   再 `Rack->Interact(this)` 并 return。处理函数分发：有成品先取货
   （逐 Id `CapacityFor` 预检、`TryTakeReady`、入包剩余
   `AddReadyItem` 退回）；其余投料一件（生鱼优先于生肉，扣包后
   `TryLoadItem`，失败全额退回）；无原料/满架 Toast 说明。
4. **腐败登记**：`ULDFoodSpoilageComponent::DefaultTable()` 加
   `DriedMeat 0.1`、`DriedFish 0.1` 两行（非生食，`bRaw=false`）；
   `Docs/FoodSpoilage.md` 分类表同步两行。
5. **图标 import 清单**：`Tools/EditorScripts/import_item_icons.py`
   CATALOG 加 `DriedMeat`/`DriedFish` 至 74 件，并同步全工程图标
   计数 72→74（本批已改自有文件：`LDItemTypes.h/.cpp` 注释、
   `Tools/generate_item_icons.py`；未改的计数处见交付汇报清单，
   含 EditorScripts、README、Docs/AssetManifest.md 等）。
6. **存档落盘**（升版由主线定，本批不擅自升）：结构
   `FLDDryingRackSaveData` 已定义在 `World/LDDryingRack.h`
   （RackId / Location / Rotation / Health / Slots[InputItemId+
   ProgressSeconds] / ReadyDriedMeat / ReadyDriedFish），
   `ExportState`/`ImportState` 已实现且字段对称。主线在
   `LDSystemSaveData.h` 的 `FLDWorldSaveData` 尾部加
   `TArray<FLDDryingRackSaveData> DryingRacks`；收集侧全图
   `GetAllActorsOfClass(ALDDryingRack::StaticClass(), ...)` 逐架
   守空 Id/重复 Id 只捕获第一台 `ExportState()`；恢复侧守卫
   `LoadedSaveVersion >= 集成所升版本`（旧档整段跳过、架保持初始
   空架），在建造组件 ImportFromSave 之后按 RackId 对号
   `ImportState`，跳过 `IsActorBeingDestroyed` 的旧自建件。
   离线晾晒不结算（存进度本身，读档从原值继续）。
7. **关卡预置（可选）**：`create_main_level.py` 幂等摆 1 座预置架
   于营地篝火旁空地，`RackId = DryingRack_Camp_01`，空架开局；
   校验脚本同步登记。玩家自建架不依赖此步。

未改：`LDCraftingComponent`（晾晒是投料制设施加工，不加即时配方——
加了会绕过晾晒架与等待、且雨天暂停无从体现，同发酵口径）、存档
文件、建造表、电力、EditorScripts、公众 v58、网页版。

## 6. 数值表（骨架值）

| 项 | 值 | 依据 |
|---|---|---|
| 建造造价 | 木板 4 + 纤维 4，耐久 120 | 架体/挂绳、无废铁；保鲜链最低造价，轻木架耐久低于发酵桶 160 |
| 投料/产出 | 生肉 1→肉干 1、生鱼 1→鱼干 1 | 1:1 转化不增不减 |
| 晾晒时长 | 600 秒/件 | 约半个昼夜，挂-收跨半天决策；慢于烤制 6 秒换耐储 |
| 架位/成品仓 | 6 位并行 / 每种 12 件 | 满架并行约 10 分钟全成；成品仓 = 两满架产出 |
| 肉干 | 饱食 40、0.2kg、堆叠 20 | 低于烤食 60、高于食料 35；脱水减重一半 |
| 鱼干 | 饱食 36、0.15kg、堆叠 20 | 低于烤鱼 55；同上 |
| 腐败 | 0.1/游戏小时 | 干粮档上限，约 31 天才入腐败档（已登记） |
| 雨天 | 普通雨/酸雨暂停、进度保留 | 怕雨是晾晒的核心代价与决策点 |

## 7. 未验项（如实）

- 未编译（本机无 UE）、无 APK、真机未验：交互射线命中、建造放置
  Spawn 本体、ghost 预览、Toast 显示、占位拼装比例（立柱/横杆/
  挂条/成品筐）均待首次编译 + 真机横屏截图验收。
- 建造/主角交互/腐败/存档/import 清单已接入（§5）但未编译：建造
  放置 Spawn、交互分发、读档恢复、图标导入均待首次编译 + 真机验；
  关卡预置架（§5.7）未摆。
- 雨天暂停的酸雨判定走主角组件查询，未验酸雨与普通雨错峰时的
  暂停/恢复时序；天气系统缺失按无雨处理为骨架口径。

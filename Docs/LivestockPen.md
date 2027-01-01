# 畜牧围栏（LDLivestockPen）

末世营地养殖线：抓/买动物入栏 → 喂纤维 → 饱食期间周期产出鸡蛋/羊奶 → 交互收获入包。
代码：`Source/LastDawn/World/LDLivestockPen.h/.cpp`（单 Actor、无 Tick、5 秒一拍 0.2Hz 定时器）。
⚠️ 未编译验证（本机无 UE 环境），数值为骨架值待真机手玩调。2027-01-01 集成批已接通：
物品登记+图标、主角 Interact 喂食扣 Fiber/收获入包、关卡预置两栏、存档 v24（见下
「集成状态」）。动物来源（抓捕/游商活畜/任务奖励）与玩家自建围栏仍未做。

## 玩法与数值（默认值，均为骨架值）

| 项 | 鸡 | 羊 |
|---|---|---|
| 枚举 | `ELDLivestockSpecies::Chicken` | `ELDLivestockSpecies::Sheep` |
| 容量 | 6 只 | 4 只 |
| 饲料（喂一次/只） | 纤维 `Fiber` x1 | 纤维 `Fiber` x2 |
| 产出 | 鸡蛋 `Egg` | 羊奶 `SheepMilk` |
| 产出周期 | 1800 动物·秒/份（满栏约 300 秒/蛋） | 2400 动物·秒/份（满栏约 600 秒/奶） |

- 一栏一物种：空栏由首只入栏动物定种，异种入栏拒绝；最后一只移出后回空栏可改养。
- 喂食：整栏一次喂，造价 = 每只饲料 x 只数（`GetFeedCost()`）；饱食 +1200 秒（约一昼夜），
  上限 2400 秒可预喂两顿。饱食已满时 `CanFeed()` 为假，集成方不要扣饲料。
- 产出按「动物·秒」累计：饱食期间每真实秒涨 `AnimalCount` 点，攒满周期产 1 份进存货。
- 未喂食（饱食归零）只停产、不死亡、不掉进度；喂食后从原进度继续。
- 存货上限 20 份；满时产出进度清零不攒隐形库存，但饱食照常消耗，催玩家及时收获。
- 收获一次取走全部存货。满包不吞二选一（同种植收获口径）：
  ① 收获前查 `ULDInventoryComponent::CapacityFor(GetStoredYieldItemId())`，装不下别调 `TryHarvest`；
  ② 直接 `GrantItems` 入包，装不下的进 `PendingOverflow` 暂存随存档落盘、腾位自动补发。
- 饲料选型：物品表（`Systems/LDItemTypes.cpp` 内置默认表）无专用饲料/草料 Id；真实存在的
  `Fiber`（纤维）/`Herb`（草药）中选 `Fiber` 代草料（`Herb` 是药品原料，喂羊太贵也违和）。
  以后登记专用饲料只需改 `ChickenFeedItemId`/`SheepFeedItemId` 配置（提示文案写死「纤维」，
  改饲料时一并改 `GetInteractPrompt`）。
- 离线不结算：存饱食/进度本身，读档继续；要离线结算可读档后调 `SimulateSeconds(离线秒数)`，
  饱食耗尽即停产、不会饿死。

## 登记物品（2027-01-01 集成批已登记）

`Egg`、`SheepMilk` 已按下表登记进 `Systems/LDItemTypes.cpp` 内置默认表，图标
`T_Icon_Egg`/`T_Icon_SheepMilk` 已生成并同步三处清单（物品与图标现 87 件）：

| Id | 显示名 | 类别 | 堆叠 | 重量 | RestoreHealth | RestoreFood | RestoreWater | 快捷栏可用 |
|---|---|---|---|---|---|---|---|---|
| `Egg` | 鸡蛋 | Consumable | 20 | 0.05 | 0 | 20 | 0 | 是 |
| `SheepMilk` | 羊奶 | Consumable | 10 | 0.4 | 0 | 15 | 25 | 是 |

配方侧已补（2027-01-01 蛋奶烹饪批，篝火站，配方在
`Systems/LDCraftingComponent.cpp` 默认配方表）：

| 配方 | 材料 | 产物 | 制作 | 效果口径 |
|---|---|---|---|---|
| 烤蛋 `RoastedEgg` | 鸡蛋×2 | 烤蛋×1（新物品，Consumable/堆叠20/0.1kg/快捷栏可用） | 6s，绑篝火 | 只回饱食 55 + 回血 5，不挂餐食增益；腐败 1.5/游戏小时同烤鱼 |
| 蛋奶炖肉 `EggMilkStew` | 生肉×1 + 鸡蛋×1 + 羊奶×1 + 木材×1 | 营地炖肉×1（复用 `HeartyStew`，不新增物品） | 15s，绑篝火 | 即时回复与饱腹增益 300s 全走既有餐食口径（`ULDMealBuffComponent` 按产物 Id 认增益）；以蛋+奶替掉原炖肉的 1 生肉 + 1 草药 |

烤蛋图标 `T_Icon_RoastedEgg` 已由生成器真生成（裂壳杯托
蛋白蛋黄+热气），默认表图标 59 → 60 件，三处清单与全
工程计数已同步。未编译/未真机验（本机无 UE5）。

## 集成状态（2027-01-01 集成批）

1. ✅ **物品登记**：`Egg`/`SheepMilk` 已入默认物品表 + 图标三处清单（现 87 件）。
2. ✅ **关卡摆放**：`create_main_level.py` 幂等摆 `Pen_Camp_01`（鸡 3 只，
   (-400,-1480)）/`Pen_Camp_02`（羊 2 只，(60,-1480)）于菜园东侧南墙边，
   初始饱食各 600 秒；`ld_validate_camp01.py` 校验两栏真类唯一+物种/只数
   对表（占位/缺失/重复 FAIL）；`ld_generate_camp01.py` FORCE_REBUILD
   保留名单含本类/label 前缀。
3. ✅ **主角 Interact 接线**：射线分支 + 近距兜底（谁近处理谁、遮挡检查防
   隔墙，照菜园口径）均先绑喂食/收获委托再调 `Pen->Interact(this)`；
   喂食 `CanFeed()` 预检 → 扣 Fiber（`GetFeedCost()`）成功才 `TryFeed()`，
   饲料不足 Toast 报需/有不扣，误扣 `GrantItems` 退回；收获 `GrantItems`
   入包（满包进溢出暂存不吞）+ Toast 报产出；Interact 返回 false 时
   Toast 显示 `GetInteractPrompt()` 状态。
4. **动物来源**（本批不做，集成方选一或多）：野外抓捕（野生动物系统加可抓捕鸡/羊）、
   游商出售（`LDWanderingTrader` 库存加活鸡/活羊，购买后调 `TryAddAnimal`，满栏/异种时
   `TryAddAnimal` 返回 false，集成方须退款不吞币）、任务奖励。`TryAddAnimal` 本身不扣任何
   物品/货币，代价处理在调用前；`RemoveAnimal()` 供放生/屠宰/出售，返回物种供集成方发产出。
5. ✅ **存档接入**（存档升 v24）：`FLDWorldSaveData.LivestockPens` 数组，
   `ULDSaveSubsystem` 收集 `ExportState()`（空/重复 PenId 跳过警告、只收
   第一栏）、按 PenId 对号 `ImportState()`；旧档 <24 整段跳过不重置活
   围栏。存档对称审计含 v24 守卫检查。
6. **建造系统（可选）**：若要玩家自建围栏，照雨水收集器模式让本类改继承 `ALDBuildPiece`
   并在 `ULDBuildingComponent::DefaultDefs` 加行（造价如木板+纤维）；本批是普通 `AActor`，
   只支持关卡预置。自建件的 `PenId` 派生口径可照抄雨水收集器落点坐标派生。
7. **正式视觉**：蓝图子类指定 `ShelterMesh` 正式棚舍网格（不染色）；栅栏/食槽/动物目前是
   基础形拼装染色占位（非白膜），换正式模型时动物占位件数上限 6、固定站位，游走/动画
   由蓝图或动画系统接管（不要给本类加 Tick）。

## 移动端口径

- 无 Tick；产出定时器 5 秒一拍（0.2Hz），首拍随机错峰；空栏/停产时定时器停掉零开销。
- 数值远距照常推进，距离裁剪（`VisualCullDistance` 默认 6000cm）只裁动物占位显隐刷新。
- 单 Actor，动物是占位组件不是独立 Pawn，无 AI/动画/寻路开销；占位材质 MID 缓存复用。
- 交互走主角统一 `Interact`（触屏 HUD 交互按钮共用），战斗按钮常驻、物品栏布局不受影响。

## 自建围栏与动物抓捕（2027-01-01 新增，待集成接线）

补齐上节第 4 项（动物来源之抓捕一路）与第 6 项（玩家自建围栏）的代码本体；
两件均为新增文件，未改建造/存档/主角/HUD 共享文件，集成接线见下。
⚠️ 未编译验证（本机无 UE 环境），造价/成功率为骨架值待真机手玩调。

### 自建围栏：`World/LDLivestockPenBuildPiece.h/.cpp`

- `ALDLivestockPenBuildPiece : ALDBuildPiece` 包装件：建造系统只认
  `ALDBuildPiece` 子类，故不改 `ALDLivestockPen` 基类（已接通预置栏/
  Interact/存档 v24，改基类要动 Root 组件命名与关卡引用）。包装件
  `BeginPlay` 在同落点 Deferred Spawn 一栏真围栏本体，`PenId` 按落点
  坐标派生 `LivestockPen_Built_<X/10>_<Y/10>`（照雨水收集器口径）；
  读档建造系统同坐标重生包装件、派生同一 Id，存档 v24 段（在组件
  `ImportFromSave` 之后）对号恢复畜群/饱食/存货。`EndPlay`（拆除/
  坍塌/重建）连带销毁本体，不留无主围栏。
- 静态接口：`BuildPieceId()` = `LivestockPen`；`BuildCosts()` =
  木板 `Plank` x8 + 木材 `Wood` x6 + 纤维 `Fiber` x4（纯木作，不用
  废铁）；`BuildMaxHealth` = 250；`DerivePenId(Location)`；
  `GetPen()`；`CanDemolish()`/`GetDemolishBlockReason()`（栏内有动物
  或待收存货不可拆，防拆栏吞动物/存货）。
- 继承 `Mesh` 只作标记：`BeginPlay` 挂引擎 Cube 后隐藏+无碰撞+不投
  阴影，防建造系统套 Prop 占位盒（120cm 实心盒堵栏中央）；外观全由
  围栏本体拼装承担。ghost 预览是基类单例、永不实例化本类；预览为
  围栏实形：建造系统按 `ALDLivestockPen::GetPlaceholderPartLayouts`
  共享布局表（本体构造与 ghost 同表）在 ghost 载体上池化拼栅栏/
  棚顶/食槽 14 件（`ALDBuildPiece::SetPreviewParts`，无碰撞无阴影、
  ghost 材质合法绿/非法红），切其它构件隐藏池恢复单网格。无
  Tick/定时器。
- **集成待接**：`ULDBuildingComponent::DefaultDefs` 加 `LivestockPen`
  行（显示名「畜牧围栏」、Prop、造价/耐久照上、`PieceClass` 显式指
  `/Script/LastDawn.LDLivestockPenBuildPiece` 不走约定蓝图）；
  `CanDemolishPiece` 照储物箱/净水器口径查 `CanDemolish()` 拒绝拆除
  并回 `GetDemolishBlockReason()` 文案。建造 UI 读构件表自动出现。

### 动物抓捕：`World/LDAnimalCaptureComponent.h/.cpp`

- `ULDAnimalCaptureComponent`（挂主角，无 Tick/定时器）：野外抓野生
  鸡/山羊 → 携带一只带回 → `TryDeliverToPen` 调围栏
  `TryAddAnimal` 入栏。映射：野生鸡 `Chicken`→栏内鸡、野生山羊
  `Goat`→栏内羊（产羊奶）；兔/鹿/野猪不可抓（走狩猎线）。
- 数值：抓捕距离 300cm、入栏 450cm；诱饵 `Fiber` 鸡 x2/羊 x4，
  尝试即消耗（成功失败都吃，防连点）；成功率鸡 75%/羊 55%，警戒
  -10%、逃跑 -25%，钳制 5%~95%；失败动物受惊逃跑（`Scare`）+
  1.5 秒尝试冷却。诱饵从 Owner 的 `ULDInventoryComponent` 原子扣除，
  无背包/不足不扣不掷骰。一次只携带一只，入栏失败（满栏/异种）
  携带保留不吞动物；`ReleaseCarried()` 放生不回生野生动物。
- 对外 API：`CanCapture/TryCapture(Animal, OutReason)`、
  `CanDeliverToPen/TryDeliverToPen(Pen, OutReason)`、
  `GetCaptureChance/GetBaitCost`、`FindNearestCapturable(MaxDistance,
  OutDistance)`（全图扫野生动物类，只许 HUD 低频/交互触发调用）、
  `GetCapturePrompt/GetDeliverPrompt`、静态
  `MapWildlifeToLivestock/IsCapturableSpecies/SpeciesDisplayName/
  GetFailReasonText`；委托 `OnAnimalCaptured/OnAnimalCaptureFailed/
  OnAnimalDeliveredToPen/OnCarriedAnimalChanged`。抓捕成功广播后销毁
  野生本体（监听方已回收进池隐藏则不销毁）；刷怪导演弱引用下一拍
  自动剔除、不占生态名额。
- **集成待接**：主角加本组件；HUD/Interact 低频查
  `FindNearestCapturable` 显示 `GetCapturePrompt` 并绑交互按钮调
  `TryCapture`，携带时近围栏显示 `GetDeliverPrompt` 调
  `TryDeliverToPen`（或在围栏 Interact 分支前先判携带入栏）；
  失败 `OutReason` 经 `GetFailReasonText` Toast（掷骰失败
  `OutReason=None`+返回 false，听 `OnAnimalCaptureFailed`）。
  携带状态已接存档 v25：`WorldData.CarriedAnimalSpecies`
  单物种枚举，`ULDSaveSubsystem` 收集 `GetCarriedSpecies()`、
  读档 >=25 时 `RestoreCarriedSpecies()` 恢复（只恢复携带
  状态、不刷野生实体；旧档 <25 整段跳过不重置当前携带；
  抓到/入栏/放生标脏，新游戏清携带）。

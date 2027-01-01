# 烛台（蜂蜡/食用油双燃料：烧蜡或烧油照明）

> 状态（2027-01-02 烛台取料批）：加料面板补**取料钮**
> （取回蜂蜡/食用油各 x1 整份回背包，无整份可取置灰明说
> 原因），烛台侧新增 `RetrieveFuel(Type, MaxCount)` /
> `GetRemovableFuelCount(Type)` 对称接口，快照新增
> `RemovableWaxBlocks`/`RemovableOilPortions`/
> `bCurrentUnitPartial`。取料规则收紧为**正在燃烧的当前份
> 不可取**（须先熄灭，且已部分烧过熄灭后仍取不回）。
> 面板委托 `OnRetrieveFuelRequested` **已由主线在主角侧接线**
> （2027-01-02 集成批：声明/绑定/回调三处，背包满不扣仓、
> AddItem 剩余退仓、Toast+反馈行双通道，见 §5.8）。⚠️ 未编译、
> 真机未验。
>
> 此前状态（2027-01-01 烛台加料次级入口批）：加料次级入口选
> **轻量面板** `ULDCandleFuelWidget`（新建，显示蜡/油量与
> 仓剩余、当前燃烧种类与剩余时长、背包持有量，加蜡/加油
> 大按钮每点加 1 份、点燃/熄灭钮、关闭钮），烛台侧新增
> `FLDCandleFuelSnapshot` + `GetFuelSnapshot()` 快照接口。
> **加料面板已集成接线**（打开时机分流、
> 扣料回调、Toast 口径见 §5.7；
> 一致）。选面板不选长按的理由见 §5.7。
>
> 此前状态（2027-01-01 烛台油料燃料批，清榨油坊待办）：烛台
> 燃料仓支持蜂蜡 + 食用油双燃料共享仓混存（见 §1 双燃料
> 节），主角 Interact 空仓加料先蜡后油，存档结构加
> `OilPortions`/`CurrentFuelType` 两字段**未升版**（旧档
> 默认兼容，集成线统一升版，见 §5.3）。此前集成批已接通
> 建造/交互/存档 v40/光源吸引，见下。
>
> 此前状态（2027-01-01 烛台/鞣皮架集成批）：**集成已接通**——
> 建造表 CandleStand 行（木板4+纤维2、耐久120）+ghost 实形+
> 有蜡拒拆、主角 Interact 射线+近距兜底分发（破损修理>熄灭>
> 点燃>无蜡加蜡）、存档升 v40 CandleStands 按 StandId 对号
> （旧档<40整段跳过）、光源吸引烛光扫描列已接（§3，最小接法
> 落地）。关卡预置烛台未摆（§5.6 可选，玩家自建不依赖）。
> ⚠️ 未编译、无 APK、真机未验（本机无 UE 环境），数值均为骨架值待真机手玩调。

## 1. 玩法闭环

蜂箱附带产出蜂蜡（`Beeswax`，已登记物品表）此前无用途；烛台给它
一个消耗出口：

建造烛台 -> 往燃料仓加蜂蜡或食用油 -> 点燃得一小片暖光
-> 烧完自动熄灭 -> 再加料续上。

定位与篝火错开：篝火是大光源 + 安全区 + 取暖/回血/烹饪台；
烛台是便宜安静的**小光**——不取暖、不回血、不开制作台、不构成
安全区，只照明。适合室内、床边、储物角、哨塔等放不下/不想点
篝火的位置，夜间吸引代价也远低于篝火（见第 3 节）。

- 燃料仓上限 6 份（见下双燃料），每块蜂蜡燃烧 600 游戏秒
  （约半个昼夜，同晾晒架单件时长口径），满仓纯蜡连烧约
  3600 秒。
- 当前份烧完自动滚下一份（余量结转不吞秒）；全部烧完自动熄灭
  （`ELDCandleExtinguishReason::FuelExhausted`）。
- 手动熄灭保留当前份剩余秒数，再点燃接着烧，不浪费半份。
- 点燃中可加料续仓（不断火）；破损时可加料但不能点燃。
- 取回整份走面板取料钮（§5.8）或 `RetrieveFuel(Type, n)`
  （具名版 `RemoveFuel`/`RemoveOilFuel`）：**正在燃烧的当前
  份不可取**（须先熄灭，且熄灭后若已部分烧过仍取不回，
  余量只能烧完或留台）；未点燃时未动过的整份可取；非当前
  种类的排队整份点燃中也可取（不断火）。台内有任何燃料时
  拒绝拆除（`CanDemolish()=false`），先取回/烧完再拆，不会
  软锁（防软锁口径对油与蜡一致）。

### 双燃料（共享仓混存，不分仓）

榨油坊产出食用油 `CookingOil`（3 作物种子冷榨 300 秒出 1，
见 Docs/OilPress.md）后，烛台也能烧油：

- **共享仓**：燃料仓上限 6「份」，蜂蜡块与食用油份共用仓位
  （蜡 4 + 油 2 即满仓），分开计数（`FuelBlocks` /
  `OilPortions`，`GetTotalFuelCount()` 为合计）。不分仓的
  理由：台子只有一个蜡盘/油盏，仓位按「份」统一计量最
  直观，也不用为两种燃料各设上限把满仓总时长翻倍。
- **每份时长**：蜂蜡 600 秒/块，食用油 **720 秒/份**（长
  两成）。理由：油是 3 种子 + 300 秒压榨的加工品，还有
  油炸鱼/燃烧瓶等竞争用途，成本高于蜂箱附带产出的蜂蜡，
  灯芯吸油慢烧也合常理；只长两成不让油成为明显更优燃料
  淘汰蜂蜡，定位是「没蜡时的替代燃料 + 略耐烧」。满仓
  纯油连烧约 4320 秒，混存按份数加权
  （`GetTotalBurnSecondsRemaining()`）。
- **燃烧顺序**：先烧当前种类（空仓时先加哪种哪种为当前种，
  `GetCurrentFuelType()`），该种烧完再自动切另一种，不
  交替——可预测，状态行明示「燃烧中（烧食用油/蜂蜡）」。
  点燃中加另一种燃料排队等当前种烧完，不断火。
- **加料优先级（单交互键）**：空仓交互先加蜂蜡、背包无蜡
  才加食用油——蜂蜡是专用燃料，食用油留给烹饪/燃烧瓶
  不抢。加料按 `AddFuel`/`AddOilFuel` 返回值扣对应物品，
  满仓返回 0 不扣、失败不吞（见 §5.2）。
- **油焰光照**：烧油时光源强度 380/半径 500cm（烧蜡
  320/450cm，约 +19%/+11%），夜间吸引满额 +0.12/外半径
  550cm（烧蜡 +0.10/500cm）——油焰略亮略宽，代价略更
  扎眼；仍远低于篝火 1500/1600cm/+0.30，「比篝火隐蔽」
  定位不变。光源/吸引参数随当前燃烧种类即时切换
  （`RefreshVisual` / `GetLightAttractionBonusAt` 内按
  `CurrentFuelType` 取值，光源吸引组件无需改）。
- **占位视觉**：燃料柱高度按总份数占满仓比例（当前份按
  余量比例计），当前种为蜂蜡时暖米色、食用油时转琥珀色。
- 破损（耐久 ≤ 上限 30%，同温室/气象站/太阳能板破损线）：不能
  点燃（`ToggleLit` 返回 `Broken`），已点燃在燃烧定时器下一拍
  自动熄灭（`Reason=Broken`；耐久由外部系统改动，本类无受击
  回调，集成方修理/打坏后也可主动调 `RefreshBrokenState()` 立即
  同步）。修理回过破损线后可再点燃，不自动复燃。破损时占位木件
  染色转焦暗提示。

## 2. 数值表（骨架值，待真机手玩调）

| 项 | 值 | 说明 |
|---|---|---|
| 耐久 | 120 | 轻木件，同晾晒架量级（`SuggestedMaxHealth`） |
| 造价建议 | 木板 Plank x4 + 纤维 Fiber x2 | 木座立柱 + 蜡盘衬垫绑扎，低成本小件（`BuildCosts()`） |
| 燃料仓上限 | 6 份（蜡+油共享） | 含当前份，混存不分仓 |
| 每块蜂蜡燃烧 | 600 游戏秒 | 满仓纯蜡约 3600 秒 |
| 每份食用油燃烧 | 720 游戏秒 | 比蜂蜡长两成，满仓纯油约 4320 秒 |
| 光源半径 | 蜡 450cm / 油 500cm | 只照台周一圈（篝火 1600cm） |
| 光源强度 | 蜡 320 / 油 380 | 篝火 1500 的约两成，夜景真机调 |
| 光源阴影 | 恒关（全档） | 小光源阴影收益低，极致档也不开 |
| 夜间吸引加成 | 蜡 +0.10 / 油 +0.12（满额） | 感知倍率约 x1.10/x1.12，手电 +0.45 / 篝火 +0.30 |
| 吸引满额/外半径 | 150cm / 蜡 500cm·油 550cm | 线性衰减，外半径略大于光照半径 |
| 破损线 | 耐久 ≤ 30% | 不能点燃、已点燃自动熄灭 |
| 燃烧定时器 | 5 秒一拍（0.2Hz） | 仅点燃时跑，未点燃停表零轮询 |
| 视觉裁剪距离 | 6000cm | 远于此隐藏光源+火焰，燃烧照常 |

占位视觉：木座底盘 + 立柱 + 蜡盘（灰黄低饱和染色）+ 燃料柱
圆柱（烧蜡暖米/烧油琥珀，高度随燃料总份数缩放当油量表，
空仓隐藏）+ 深色烛芯 +
火焰双锥体（外焰橙/内焰 pale 黄，emissive 参数写入，熄灭隐藏）。
ghost 实形走 `GetPlaceholderPartLayouts()` 共用布局表（不含火焰，
空台预览与实放一致）。

## 3. 夜间光源吸引（已接通，结论与最小接法）

`ULDLightAttractionComponent` 目前**硬编码只扫篝火**
（`CachedCampfires` 弱引用缓存 + 位移门/间隔门重扫
`GetAllActorsOfClass(ALDCampfire)`，读 `IsLit` + 距离衰减），
**没有通用光源注册接口**，烛台无法自助接入。本线不改那个文件；
烛台侧已提供现成查询，集成时照篝火同法加一列扫描即可：

- `ALDCandleStand::IsLit()`——是否点燃。
- `ALDCandleStand::GetLightAttractionBonusAt(Location)`——未点燃
  恒 0；点燃时按当前燃料种类取满额/外半径（烧蜡
  0.10/500cm、烧油 0.12/550cm），按水平距离在
  150cm..外半径间线性衰减，返回原始加成（昼夜系数、叠加
  封顶归吸引组件）。双燃料批未改吸引组件，油焰数值在
  烛台侧内部切换。

建议最小接法（主线集成，约在 `LDLightAttractionComponent` 内
照篝火缓存复制一份烛台缓存）：

1. 头文件加 `TArray<TWeakObjectPtr<ALDCandleStand>> CachedCandleStands`
   与前置声明，复用既有位移门/间隔门重扫时机（同一次重扫顺带扫
   烛台，不新增扫描频率）。
2. 评估时算 `CandleBonus = max over CachedCandleStands of
   GetLightAttractionBonusAt(OwnerLocation)`（多台取 max **不叠加**，
   摆一排烛台不该比篝火更扎眼）。
3. 与篝火加成同样取 max 后再与手电相加、套既有
   `MaxLightMultiplier` 1.75 封顶与黄昏/黎明 `ShoulderFactor`，
   即 `光源加成 = 手电加成 + max(篝火加成, 烛光加成)`。
4. `ELDLightExposureSource` 若要区分来源，加 `Candle` /
   `FlashlightAndCandle` 两项并补 Toast 文案（如「烛光在夜里
   也会被看见」）；不加枚举时烛光暴露会归到篝火文案，不建议。

集成批已按上法接通：烛光夜间按满额（蜡 +0.10/油 +0.12）衰减增加暴露，
与篝火取 max、多台取 max 不叠加。

## 4. 手机架构口径

- 不开 Tick：仅点燃时 5 秒一拍（0.2Hz）燃烧定时器，首拍随机
  错峰；未点燃停表零轮询。破损自动熄灭靠燃烧拍轮询（最多晚
  5 秒，集成方可调 `RefreshBrokenState()` 即时同步）。
- 单盏无阴影点光源（全档 `CastShadows=false`），移动前向渲染
  友好；玩家远于 6000cm 隐藏光源+火焰（同篝火特效裁剪），
  燃烧数值远距照常推进。
- 无粒子、无闪烁定时器；火焰是静态 emissive 小锥体占位，正式
  表现由蓝图按 `OnCandleLitChanged` 委托做。
- 静默降级、不弹窗；反馈走 Toast Normal。战斗按钮常驻、物品栏
  布局不受本类影响。默认均衡档新增负载为一盏无阴影点光源。

## 5. 集成点清单（2027-01-01 集成批已按单接入，§5.6 关卡预置未做）

### 5.1 建造表

`LDBuildingComponent` 建造构件表加 `CandleStand` 行（照 Beehive
行同法）：造价引用 `ALDCandleStand::BuildCosts()`
（木板 4 + 纤维 2）、耐久引用 `SuggestedMaxHealth`（120）、
`PieceClass` 显式指 `/Script/LastDawn.LDCandleStand`、ghost 实形
布局走 `GetPlaceholderPartLayouts()`。建造菜单图标/分类按既有
设施口径登记（图标脚本由主线跑）。

### 5.2 主角交互分发

主角 `Interact` 射线命中烛台 HitBox 后调 `ALDCandleStand::Interact`，
并先绑 `OnCandleInteractRequested`（照 `BindBeehiveDelegates`
同法在生成/预置时绑）。单一交互键建议分发优先级：

1. 破损 -> 修理流程（建造组件 `RepairPiece` 同法），修后可调
   `RefreshBrokenState()`。
2. 已点燃 -> `ToggleLit` 熄灭，`OutReason` 转 Toast。
3. 有燃料（蜡或油）未点燃 -> `ToggleLit` 点燃，`OutReason`
   转 Toast。
4. 空仓 -> 从背包加料，**先蜂蜡、无蜡才食用油**：
   `AddFuel(min(背包 Beeswax 数, GetFreeFuelCapacity()))`
   或 `AddOilFuel(min(背包 CookingOil 数,
   GetFreeFuelCapacity()))`，按返回值扣对应物品（返回值即
   应扣数，不吞不多扣、满仓不扣）；两者皆无 Toast 说明去
   蜂箱收获蜂蜡或去榨油坊榨油。

加料次级入口已定为轻量面板 `ULDCandleFuelWidget`（本体
已集成，见 §5.7）：上列第 2/4 条分流
改为「已点燃未满开面板、空仓开面板选料」，第 1/3 条与
已点燃满仓直接熄灭不变。取料走同一面板取料钮（见 §5.8）：
面板取料钮（§5.8，待主线接委托）。提示文案可直接用
`GetInteractPrompt()`（已按 §5.7 分流同步），详情用
`GetStatusText()`。

### 5.3 存档

`FLDWorldSaveData` 加 `TArray<FLDCandleStandSave> CandleStands`
并按当期版本口径升版（或并入当期版本）；`ULDSaveSubsystem`
存档全图收集 `ExportSave()`、读档按 `StandId` 对号 `ApplySave()`
（恢复在建造组件 `ImportFromSave` 之后；旧档无此数组整段跳过，
烛台保持关卡初始状态）。注意本线命名是 `ExportSave/ApplySave`
（规格名），与兄弟设施 `ExportState/ImportState` 同语义别混调。
离线不结算（存当前份剩余秒数，读档续烧）。

**油料字段（本批新增，未升版）**：`FLDCandleStandSave` 新增
`OilPortions`（台内食用油份数，默认 0）与 `CurrentFuelType`
（当前份种类，默认 `None`）两字段，**未升存档版本号**
（当前 v45，集成线统一升版时在版本注释里补记本字段）。
兼容口径：旧档（v40..v45）无此两字段反序列化为默认
0/`None`，`ApplySave` 按纯蜂蜡旧口径恢复——蜡量原样不
重置、油量 0、当前种推断为蜂蜡、当前份余量钳蜂蜡每块
600 秒；整段守卫仍是既有 `LoadedSaveVersion>=40`
（`LDSaveSubsystem`），不新增版本门、不整段跳过。钳制顺序
蜂蜡先钳、食用油按共享仓剩余仓位钳（配置改小仓位时先
保蜡）。同类先例：v39 地块施肥字段、v42 净水器
`FilterKind` 均为结构内加字段默认兼容、不另升版。

### 5.4 拆除守卫

建造组件 `CanDemolishPiece` 加烛台分支（照 Beehive 分支同法）：
`!CanDemolish()` 时拒绝并用 `GetDemolishBlockReason()` 作
`OutReason`（台内有燃料，先取回或烧完；原因文案含
蜡/油构成）。

### 5.5 光源吸引

按第 3 节最小接法在 `ULDLightAttractionComponent` 加烛台扫描
列；点燃/熄灭后可经 `OnCandleLitChanged` 调既有
`RefreshExposure()` 即时刷新（不等 1Hz 评估拍）。

### 5.6 关卡预置（已摆脚本）

`create_main_level.py` 的 `CANDLE_STAND_PLACEMENTS` 幂等
预置两台：`CandleStand_Camp_01` 工作区 (620,-380)、
`CandleStand_Camp_02` 帐篷庇护侧 (-60,820)，各
`InitialFuelBlocks=2`、`bInitialLit=false`（预置少量蜡
但开局不点：未点燃吸引加成恒 0 不引怪，教玩家自己点；
类默认值本为 0 蜡/不点燃）。`ld_validate_camp01.py` 核
两台 StandId 齐全唯一与预置蜡数/不点燃，
`ld_generate_camp01.py` 重建保留名单含本类/label 前缀。
自建件 `StandId` 留空自动派生。未在编辑器实跑（本机
无 UE），待构建机编译后跑脚本落关卡再校验。

### 5.7 加料次级入口：轻量面板（已集成）

**选面板不选长按的理由**：现有长按框架只有两处——战斗钮
`ULDTouchButtonWidget`（0.35 秒长按委托，服务战斗动作）与
建造面板拆除钮（长按拆除 + 吞点击防误触）。交互钮是战斗
常驻次级钮，给它加长按语义要改 HUD/主角并处理短按已触发
交互与长按的互斥吞点击，且长按本身解决不了本任务两个
核心诉求：**看当前蜡/油量与剩余**、**明选加蜡还是加油**
（长按只能盲加一种或仍要弹面板选）。轻量面板有现成先例
（储物箱/游商面板：主角 Interact 命中经 HUD 懒创建开关、
根 `SelfHitTestInvisible` 空白穿透、不暂停游戏、与其它
面板互斥由 HUD 管），照此接线最稳。面板
`Source/LastDawn/UI/LDCandleFuelWidget.h/.cpp`，C++ 兜底
布局 1000×720 锚屏幕中上（0.5,0.41，设计分辨率下约
x886..1886、y165..885，含取料行），不压底中物品栏（上缘约 y1116）
与右下战斗簇（次级钮列左缘约 x1936）；事件驱动、无 Tick、
无定时器，剩余时长为快照时刻值不逐秒跳动。

**Widget API（精确签名）**：

```cpp
// 委托（BlueprintAssignable）
FLDOnCandleAddFuelRequested  OnAddFuelRequested;   // (ELDCandleFuelType FuelType)，只发 Beeswax/CookingOil
FLDOnCandleRetrieveFuelRequested OnRetrieveFuelRequested; // 同上，取料钮（§5.8）
FLDOnCandleToggleLitRequested OnToggleLitRequested; // ()
FLDOnCandleFuelPanelClosed   OnClosed;             // ()，仅玩家点关闭钮广播
void ShowPanel(const FLDCandleFuelSnapshot& Snapshot, int32 WaxInBag, int32 OilInBag);
void Refresh  (const FLDCandleFuelSnapshot& Snapshot, int32 WaxInBag, int32 OilInBag);
void HidePanel();                       // 不广播 OnClosed（HUD 互斥/暂停/死亡关闭走这里）
void SetFeedbackText(const FText& Text); // 面板内反馈行，与 Toast 同文案双通道；Refresh 后调
bool IsPanelShown() const;
```

快照由烛台新接口 `ALDCandleStand::GetFuelSnapshot()`
一次取齐（`FLDCandleFuelSnapshot`：蜡/油份数、共享仓上限、
剩余仓位、当前燃烧种类、点燃/破损、当前份剩余秒、总可燃
秒、两种每份秒数）；背包持有量烛台不知，由集成方
`CountItem(Stand->FuelItemId/OilFuelItemId)` 另传。面板
**不持烛台/背包引用、不直接扣料**（储物/交易面板直连
组件是会话型先例，本面板是无状态快照型，与烛台本体
「不碰背包」口径一致）。满仓两加料钮**置灰** + 状态行明说
已满；背包没料钮**不置灰**（钮面标「背包 x0」，点击后
集成方 Toast 说明去哪弄料，置灰会藏掉原因）。加料钮每点
加 **1 份**（钮面明示 x1，不一次吞光食用油，连点可填满）。

**接线实现（已落盘）**：

1. HUD 照储物/游商面板同法懒创建 `ULDCandleFuelWidget`，
   与其它面板互斥、暂停/死亡自动关（关走 `HidePanel()`）；
   落位 Z 序低于战斗钮层（紧凑宽高比下战斗簇左移时按钮
   仍可点、面板被压在下层），根已 `SelfHitTestInvisible`
   面板外触摸穿透，不挡战斗按钮与物品栏。
2. 主角 `HandleCandleInteractRequested` 分流改法（不破坏
   修理与点燃流程，只动两处）：
   - 破损 → 修理（**不变**，不开面板）；
   - 已点燃且满仓（`GetFreeFuelCapacity()<=0`）→ 直接
     熄灭（**不变**，无料可加不开面板）；
   - 已点燃未满 → **开面板**（补料；熄灭走面板熄灭钮，
     比旧一键熄灭多一次点击，是换取中途补料的代价）；
   - 未点燃有燃料 → 直接点燃（**不变**，保持一键快点；
     想补料点燃后再交互开面板）；
   - 空仓 → **开面板选蜡/油**（替代旧自动先蜡后油，玩家
     明选不抢食用油；加完点面板点燃钮或关面板再交互）。
   `GetInteractPrompt()` 文案已按此分流同步。
3. 集成方持有当前烛台弱引用，绑三委托（`AddUniqueDynamic`）：
   - `OnAddFuelRequested(Type)`：先验烛台有效且玩家仍在
     `Stand->InteractRange` 内（走远了关面板 + Toast
     「离烛台太远了」）；按 `Type` 取物品 Id
     （`Stand->FuelItemId`/`OilFuelItemId`，不硬编码）查
     背包数，为 0 不调 Add、不扣，Toast + `SetFeedbackText`
     同文案（见下）；有料调 `AddFuel(1)`/`AddOilFuel(1)`，
     返回值 `Added<=0`（满仓竞态）不扣、Toast 满仓文案；
     `Added>0` 按返回值 `RemoveItem(Id, Added)` +
     `SyncLegacyInventoryMirror()`，再
     `Refresh(Stand->GetFuelSnapshot(), 蜡背包数, 油背包数)`
     并 Toast 成功文案。
   - `OnToggleLitRequested()`：同距离校验后
     `Stand->ToggleLit(Reason)`，Toast `Reason`，`Refresh`
     回刷；点燃/熄灭后**不关面板**（可继续补料，玩家点
     关闭钮走）。
   - `OnClosed()`：清当前烛台引用（面板已自隐）。
4. 可选：面板开着时烛台 `OnCandleStateChanged`（如燃料
   烧完自动熄灭）顺手 `Refresh` 一次，防显示过期；不接
   也不错位到下一次点击（点击回调都会 Refresh）。

**Toast 文案口径（集成方发，Normal 不弹窗）**：

| 情形 | 文案 |
|---|---|
| 加蜡成功 | `已往烛台加蜂蜡 x1（燃料仓共 {总份数}/{上限} 份）` |
| 加油成功 | `已往烛台加食用油 x1（燃料仓共 {总份数}/{上限} 份）` |
| 满仓（竞态兜底，正常置灰点不到） | `烛台燃料仓已满，先烧掉或取回整份再加` |
| 背包没蜡 | `背包里没有蜂蜡，去蜂箱收获蜂蜡再来加` |
| 背包没油 | `背包里没有食用油，去榨油坊榨油再来加` |
| 点燃/熄灭 | `ToggleLit` 的 `OutReason` 原文（已有口径） |
| 走远点钮 | `离烛台太远了，靠近些再加料` |

没料/满仓文案同时经 `SetFeedbackText` 显在面板内（Toast
在屏幕上方、视线在面板上，双通道防漏看）；成功文案只发
Toast 即可，面板数字变化本身就是反馈。

### 5.8 取料：面板取料钮（已集成接线）

面板加料行下方新增取料行「取回蜂蜡 x1 / 取回食用油 x1」，
每点取回 **1 整份**到背包（连点可逐份取空排队料，与加料
逐份口径一致）。取料规则（钮面文案同口径，玩家不用试错）：

- **正在燃烧的当前份不可取**，须先熄灭；熄灭后若该份已
  部分烧过，仍取不回（余量只能烧完或留台）。
- 未点燃时未动过的整份可取；非当前种类的排队整份点燃中
  也可取（不断火，如烧蜡时取回排队的食用油）。
- 无整份可取时对应钮**置灰**，说明行明说原因：「仓内没有
  蜂蜡/食用油」「正在燃烧，先熄灭再取回」「当前份已烧过
  一部分，取不回」；可取时说明行标「仓内可取 xN」。
- 背包满**不吞、不扣仓**：集成方先查容量再取料（见下），
  面板不知背包容量，故背包满不置灰、点击后 Toast 说明。
- 取料成功后集成方 `Refresh` 回刷，仓量/剩余可燃时长/
  取料钮可用态即时更新（事件驱动，无 Tick/定时器）。

烛台侧接口（`RemoveFuel`/`RemoveOilFuel` 具名版保留）：

```cpp
int32 ALDCandleStand::RetrieveFuel(ELDCandleFuelType Type, int32 MaxCount);
int32 ALDCandleStand::GetRemovableFuelCount(ELDCandleFuelType Type) const;
// 快照新增：RemovableWaxBlocks / RemovableOilPortions / bCurrentUnitPartial
```

**主线接线（LDPlayerCharacter，已落地）**：头文件
`HandleCandleAddFuelRequested` 声明旁加一行，`OpenCandleFuelPanel`
绑委托处加一行绑定，再落回调实现：

```cpp
// .h：HandleCandleAddFuelRequested 声明旁
UFUNCTION() void HandleCandleRetrieveFuelRequested(ELDCandleFuelType FuelType);

// .cpp OpenCandleFuelPanel 绑 OnAddFuelRequested 旁
CandleFuelWidget->OnRetrieveFuelRequested.AddUniqueDynamic(
    this, &ALDPlayerCharacter::HandleCandleRetrieveFuelRequested);

// .cpp HandleCandleAddFuelRequested 实现后
void ALDPlayerCharacter::HandleCandleRetrieveFuelRequested(ELDCandleFuelType FuelType)
{
    ALDCandleStand* Stand = CandlePanelStand.Get();
    if (!Stand || !InventoryComp || !CandleFuelWidget) return;
    auto Feedback = [this](const FString& Message, bool bSuccess)
    {
        ShowMotorcycleActionFeedback(Message, bSuccess);
        if (CandleFuelWidget)
            CandleFuelWidget->SetFeedbackText(FText::FromString(Message));
    };
    if (FVector::Dist(GetActorLocation(), Stand->GetActorLocation())
        > Stand->InteractRange + 150.f)
    {
        CandleFuelWidget->HidePanel();
        CandlePanelStand.Reset();
        ShowMotorcycleActionFeedback(TEXT("离烛台太远了，靠近些再取料"), false);
        return;
    }
    const bool bWax = FuelType == ELDCandleFuelType::Beeswax;
    const FName ItemId = bWax ? Stand->FuelItemId : Stand->OilFuelItemId;
    // 背包满不取、不扣仓（格数+负重双限，CapacityFor 已取小）
    if (InventoryComp->CapacityFor(ItemId) < 1)
    {
        RefreshCandleFuelPanel();
        Feedback(TEXT("背包已满，先腾出空位再取回燃料"), false);
        return;
    }
    const int32 Retrieved = Stand->RetrieveFuel(FuelType, 1);
    if (Retrieved <= 0)
    {
        RefreshCandleFuelPanel();
        Feedback(TEXT("没有整份燃料可取回（燃烧中或已烧过一部分的当前份取不回）"), false);
        return;
    }
    // AddItem 返回未能入包的剩余数；竞态剩余退回仓内不吞
    const int32 Leftover = InventoryComp->AddItem(ItemId, Retrieved);
    if (Leftover > 0)
    {
        if (bWax) Stand->AddFuel(Leftover); else Stand->AddOilFuel(Leftover);
    }
    SyncLegacyInventoryMirror();
    RefreshCandleFuelPanel();
    Feedback(FString::Printf(TEXT("已取回%s x%d（燃料仓还剩 %d/%d 份）"),
        bWax ? TEXT("蜂蜡") : TEXT("食用油"), Retrieved - Leftover,
        Stand->GetTotalFuelCount(), Stand->FuelCapacityBlocks), true);
}
```

物品 Id 不硬编码：经 `Stand->FuelItemId`（`Beeswax`）/
`Stand->OilFuelItemId`（`CookingOil`），两 Id 已实查物品表
（`LDItemTypes.cpp` 蜂蜡堆叠 20、食用油堆叠 10）。


## 6. 未接事项

- 关卡预置烛台已摆脚本（§5.6，未在编辑器实跑落关卡）；
  建造表行、主角交互分发、
  存档数组、拆除守卫、光源吸引烛光列均已接通（见第 5 节）。
- 正式网格/火焰材质未到位：占位拼装 + emissive 参数写入
  （BasicShapeMaterial 无 emissive 参数时火焰只有亮色染色，
  靠点光源照亮台周；正式火焰母材质有 `EmissiveColor` 参数即
  自动发光）。蓝图指定正式网格后占位不覆盖。
- 文案中文直写，未接本地化表（与兄弟设施同口径）。
- 蜂蜡堆叠上限 20、食用油堆叠上限 10（物品表已登记），
  满仓 6 份一次加满一格足够；无需改物品表。食用油物品
  描述未提可作烛台燃料（物品表不在本线所有权内，集成线
  可顺手补一句「也能给烛台当油料」）。
- 加料次级入口面板已集成（§5.7）：点燃未满/空仓交互开面板逐份选蜡/油加料，满仓不扣、没料 Toast；
  主角懒创建面板（Z25 不挡战斗钮/物品栏）。取料钮已集成
  （§5.8）：主角侧绑 `OnRetrieveFuelRequested` 并落回调，
  背包满不扣仓、剩余退仓、Toast+反馈行双通道，拆除守卫
  的取料需求已通。
- 存档油量字段未升版（见 §5.3），集成线升版时补版本注释；
  在此之前新档写出的油量字段同构建可读、旧档读入默认
  兼容。

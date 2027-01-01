# 小型风力发电机（与太阳能互补的无油发电）

> 状态：**已集成（2027-01-01）**——建造表 WindTurbine
> 行、主角射线+近距兜底分发（破损修理>开关，修理走
> RepairActorPiece、建造侧只绑破损镜像防双扣料）、存档
> v41 WindTurbines、营地预置 WindTurbine_Camp_01
> （西北角 (1350,-1450)、开局开启并网发电机）均已接通，
> 见 §5 勾选。电力账未改（类自带并网，§3）。
> ⚠️ 未编译、无 APK、真机未验（本机无 UE 环境），数值均为
> 骨架值待真机手玩调。

## 1. 定位与分工

太阳能板白天发电、夜间恒 0，守夜只能烧油（发电机噪音
引怪 + 油耗取舍）；风力发电机**不看昼夜、只看天气**，
夜里照常发电，补上太阳能的夜间空缺。三者分工：

| 来源 | 出力 | 何时有电 | 代价 |
|---|---|---|---|
| 燃油发电机 `ALDGenerator` | 容量 100W | 开机有油即有，确定性最高 | 烧汽油桶、噪音半径 2500cm 引怪 |
| 太阳能板 `ALDSolarPanel` | 正午峰值 60W | 仅白天，天气打折（雨 0.35/沙尘 0.25） | 造价中（木板6+废铁6+纤维2）、夜里 0 |
| **风力发电机 `ALDWindTurbine`** | **晴 60W / 雨·沙尘 110W** | **昼夜都有，恶劣天气反而最高** | **造价最高（木板8+废铁10+纤维4）、破损直接停发** |

典型组合：白天太阳能+风机带生产负载、发电机停机省油
免噪音；晴夜风机 60W 独立带两段电网围栏（30W/段）守夜
不烧油；雨夜/沙尘夜风机 110W 可带满守夜负载，但天气
不可控，确定性守夜仍靠烧油。蓄电池组（`ALDBatteryBank`）
由发电机统一结算盈余/缺口，风机出力自然进账（白天盈余
充电、夜里缺口放电补），柜体侧无需为风机改任何东西。

平衡取舍（骨架值理由）：

- 晴天 60W 与太阳能正午峰值同量级——单台风机不盖过
  「太阳能+发电机」的既有组合，只是把发电时段挪到全天。
- 雨/沙尘封顶 110W 略高于发电机容量 100W：恶劣天气本
  就伴随能见度/感知惩罚，高出力是对玩家守营的补偿；
  再高会盖过烧油发电机的定位，故封顶不叠加。
- 破损（耐久 ≤30%）**出力归零、转子停转**，比太阳能板
  破损减半更严：转子/轴承坏了就是不转。这是它造价高、
  出力稳的代价侧，逼玩家维护高塔。
- 不设数量上限，多台并网叠加（造价与占地即上限，同
  太阳能板口径）。无噪音脉冲（不像发电机引怪）——安静
  是它相对烧油机的卖点；若真机平衡觉得过强，主线可
  考虑给转子加小半径噪音，本类未预埋该接口。

## 2. 数值表（骨架值，待真机手玩调）

| 项 | 值 | 说明 |
|---|---|---|
| 耐久 | 260 | 高塔结构件（`SuggestedMaxHealth`），高于太阳能板 200 |
| 造价建议 | 木板 Plank x8 + 废铁 Scrap x10 + 纤维 Fiber x4 | 塔身/转子机舱轴承/绑扎尾翼（`BuildCosts()`，Id 实查物品表存在） |
| 晴天出力 | 60W | 基础风，夜里不打折（`ClearWatts`） |
| 雾天出力 | 75W | 起风带雾（`FogWatts`） |
| 雨天出力 | 110W | 风雨交加（`RainWatts`） |
| 沙尘暴出力 | 110W | 大风封顶同雨天（`DustStormWatts`） |
| 外部倍率 | 默认 1，钳 0~2 | `SetExternalWindMultiplier` 注入点（高度/季节/地形风场由集成方算，本类不编造风场模型；不进存档） |
| 破损线 | 耐久 ≤30% | 出力归零+停转+交互走修理；修回线以上且开关开着自动恢复 |
| 并网半径 | 3000cm | 与发电机 `MaxCableDistance`/太阳能板一致，超距不并网 |
| 功率检查 | 5 秒一拍（0.2Hz） | 现算天气出力、未并网重试、出力变化才推账 |
| 转子旋转 | 0.1s 一拍 | 仅开关开+未破损+有出力（或缓停中）+玩家 6000cm 内；远处停表只算功率 |
| 转子降频 | 0.25s 一拍 | 流畅档/热降级自动降频（读 `ULDQualitySettings`），或 `bForceReducedRotorAnimation` 强制；步长同步放大转速不变 |
| 转速映射 | 60W≈222°/s、110W≈332°/s、封顶 360°/s | 纯表现缓起缓停，不进账 |
| 塔高/转子 | 轮毂约 5.3m、转子直径约 3.6m | 最低叶尖离地约 3.5m 不扫人头（占位尺寸待真机截图确认） |

天气读法：`ALDWeatherSystem::CurrentWeather`
（`ELDWeather::Clear/Fog/Rain/DustStorm` 四档，与太阳能板
同一公开口、曲线反着来）；关卡无天气系统按晴天 60W。
本类不读昼夜系统——昼夜不打折是定位本身，不是漏接。

占位视觉：混凝土底座 + 两段锈钢管塔身 + 塔箍 + 灰绿旧漆
机舱 + 锈红尾翼 + 三叶转子（旧漆灰白叶片，挂 `RotorRoot`
绕 X 轴旋转，迎风面朝 +X）+ 塔基控制盒 + 指示灯（发电绿/
未并网琥珀/关停暗灰/破损锈红，只染色无动态光源）。灰黄
低饱和末世色、绝不白膜；全不投阴影、无碰撞（HitBox 除外）。
ghost 实形走 `GetPlaceholderPartLayouts()` 共用布局表
（含三叶静止姿态，预览与实放一致）。

## 3. 电力接入（真实接口，已核实）

太阳能板功率进电力账的路径（grep 核实，非编造）：

- 接口 `ILDPowerSupply` 定义在 `World/LDGenerator.h`
  （`GetSupplyWatts()` + `OnPowerGridLost()`），太阳能板
  `ALDSolarPanel : public ALDBuildPiece, public ILDPowerSupply`。
- 注册/刷新/注销走发电机三个函数：`ALDGenerator::RegisterSupply(AActor*)`、
  `RefreshSupply(AActor*)`、`UnregisterSupply(AActor*)`
  （另有查询 `IsSupplyRegistered`）。发电机总供电 =
  运转容量 + 全部已注册供电方出力 + 蓄电池放电，用电
  设备按优先级贪心分配，账只有一本、权威在发电机。
- 太阳能板在 `BeginPlay`/0.2Hz 检查里找半径内最近发电机
  并网，出力变化才 `RefreshSupply`，`EndPlay` 注销，
  发电机被拆经 `OnPowerGridLost` 回调清连接重试。

风机**照抄同一条路**（本类已实现，集成方不用改电力账）：

- `ALDWindTurbine : public ALDBuildPiece, public ILDPowerSupply`，
  `GetSupplyWatts()` 返回当刻出力缓存，`OnPowerGridLost()`
  清连接靠 0.2Hz 检查重试。
- `BeginPlay` 先现算出力再 `TryLinkToNearestGenerator()`
  并网；天气切换/开关/破损/修理导致出力变化时
  `RefreshOutputNow()` 内调 `RefreshSupply(this)` 推账；
  `EndPlay` 调 `UnregisterSupply(this)` 退出账面。
- 未并网（3000cm 内无发电机）时出力不进任何账，提示
  文案明说「未并网」，指示灯琥珀；先建风机后建发电机
  靠 0.2Hz 检查自动并网。破损/关停也可并网占位（出力
  0），修理/开机后自动恢复进账。

## 4. 手机架构口径

- 不开 Tick。0.2Hz 功率定时器常驻（与太阳能板同一拍
  量级）；转子 0.1s 定时器只在近距+转动时跑，远距/
  关停停转后停表零轮询，功率账远距照常推进。
- 流畅档（`ULDQualitySettings::GetCurrentTier()==Smooth`）
  或热降级（`GetThermalStep()>0`）转子降频 0.25s，
  静默降级不弹窗；默认均衡档转子 10Hz 推进一片三叶
  网格，负载可忽略。无动态光源（指示灯只是染色小块，
  全档不开阴影），占位件全不投阴影。
- 反馈走 Toast Normal 不弹窗；战斗按钮常驻、物品栏
  布局不受本类影响；横屏全屏口径不变。

## 5. 集成清单（2027-01-01 已完成，§5.6 可选后续除外）

### 5.1 建造表 ✅

建造构件表加 `WindTurbine` 行（照 SolarPanel 行同法）：
造价引用 `ALDWindTurbine::BuildCosts()`（木板8+废铁10+
纤维4）、耐久引用 `SuggestedMaxHealth`（260）、
`PieceClass` 显式指 `/Script/LastDawn.LDWindTurbine`、
ghost 实形布局走 `GetPlaceholderPartLayouts()`、构件 Id
用 `BuildPieceId`（`WindTurbine`）。拆除守卫登记
`CanDemolish()`（恒可拆）+ `GetDemolishBlockReason()`
（恒空串）。耐久同步接 `SyncDurability(耐久, 上限)`、
破损镜像听 `OnWindTurbineBroken`（同太阳能板接法）。

### 5.2 主角交互分发 ✅

主角 `Interact()` 射线命中 HitBox 后调
`ALDWindTurbine::Interact(Interactor)`（与太阳能板/发电机
同签名），HUD 提示读 `GetInteractPrompt()`，反馈文案读
`GetLastInteractFeedback()` 转 Toast。委托绑定
（BindXxxDelegates 同法）：

- `OnWindTurbineInteractRequested(Turbine, Interactor)`：
  未破损交互，建议分发为开关机 `TogglePower()`（提示
  文案已含当前出力）；查看摘要用 `GetOutputSummary()`。
  未绑定时 `Interact` 已退化为直接 `TogglePower()` 兜底，
  绑定后行为以集成方为准。
- `OnRepairRequested(Turbine, Interactor)`：破损交互，
  建造组件扣料修理（自建机走 RepairPiece、预置机扣料后
  `RepairWindTurbine(回满量)`），材料不足 Toast 不假成功。
- `OnPowerChanged(Turbine, bPowerEnabled, CurrentWatts)`：
  开关翻转/出力整数瓦变化（天气切换、破损停发、修理
  恢复），HUD 负载条/音效听这个，不轮询。
- `OnWindTurbineBroken(Turbine)`：耐久归零，建造记录
  耐久镜像。

### 5.3 电力功率表 ✅

无需改电力账（见 §3）：风机已实现 `ILDPowerSupply` 并
自带并网/推账/注销。若主线有「营地总出力」汇总 UI，
读发电机 `GetExternalSupplyWatts()` 即含风机+太阳能
合计；单台出力读 `GetCurrentPowerWatts()`。

### 5.4 存档升版（预计 v41） ✅

`FLDWorldSaveData` 加 `TArray<FLDWindTurbineSave> WindTurbines`
并升版至 v41（或并入当期版本）：存档全图收集
`ExportSave()`（按 `TurbineId` 去重只捕获第一台），读档
仅当 `LoadedSaveVersion >= 41` 才在建造重生后按
`TurbineId` 对号 `ApplySave()`（旧档整段跳过、风机保持
初始状态）。存开关+耐久+落点，出力/并网/转子角度不存、
读档现算。命名是 `ExportSave/ApplySave`（烛台口径），
与太阳能板的 `ExportState/ImportState` 同义别混调。

### 5.5 关卡预置建议（可选） ✅

营地预置一台做教学/摆景：`TurbineId=WindTurbine_Camp_01`，
摆在营地发电机 3000cm 内（否则未并网、指示灯琥珀，
反而可作「先建发电机」的教学提示，二选一由主线定）；
迎风面 +X 朝营地外空地、塔基留交互站位。
`bInitialPowerEnabled=false` 可做「待启用」摆景，玩家
交互开启即转。预置机耐久/开关靠存档 §5.4 恢复。

### 5.6 可选后续（仍待办：高度/地形风场倍率、转子噪音、正式网格/叶片材质）

- 高度/地形风场：集成方算倍率后调
  `SetExternalWindMultiplier(0~2)`，本类不自带风场模型。
- 转子噪音/光源吸引：本批无噪音脉冲（见 §1 平衡说明），
  要加再议。
- 正式网格/叶片材质：蓝图指定正式网格后占位拼装不覆盖
  （底座 Mesh 口径）；叶片正式件须挂 `RotorRoot` 才随转。

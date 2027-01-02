# 电力系统（发电机 + 电网围栏 + 太阳能板并网）

> 状态：**已集成接线、未编译验证**（2027-01-01 v17 集成批；本机无
> UE/显卡）。主角 Interact/加油分发、建造构件表两行、围栏耐久镜像/
> 修理、SpawnDirector 噪音引怪、关卡预置（Gen_Camp_01 油 40 + 南门
> 围栏 2 段）、存档 v17 均已接（落点见文末集成记录）。数值骨架值待真机调。

## 新增文件

| 文件 | 内容 |
|---|---|
| `Source/LastDawn/World/LDGenerator.h/.cpp` | `ALDGenerator` 发电机 + `ILDPowerConsumer` 用电接口 + `FLDGeneratorState` 存档结构 |
| `Source/LastDawn/World/LDElectricFence.h/.cpp` | `ALDElectricFence` 电网围栏 + `FLDElectricFenceState` 存档结构 |
| `Source/LastDawn/World/LDSearchlight.h/.cpp` | `ALDSearchlight` 探照灯 + `FLDSearchlightState` 存档结构（**已集成**，见探照灯一节） |
| `Source/LastDawn/World/LDSolarPanel.h/.cpp` | `ALDSolarPanel` 太阳能板 + `FLDSolarPanelSaveData` 存档结构（**已集成 v37**，见太阳能板一节） |
| `Docs/PowerSystem.md` | 本文件 |

以上都继承 `ALDBuildPiece`（与雨水收集器/尖刺陷阱同口径，自建件与关卡
预置件同类同逻辑）。不新增物品：燃料复用汽油桶 `GasCan`（物品表已有，
与摩托车共用，`LDItems::GasCanItemId()`）。

## 玩法闭环

找/炼汽油桶 → 给发电机加油 → 开机（噪音引怪是代价）→ 电网围栏通电
守夜电击减速感染者 → 油尽/停机/超载则围栏退化为普通障碍 → 修理围栏
耐久、补油。油在摩托出行与营地防御之间分，是核心资源取舍。

## 功率表（真实分配，不是注册就有电）

发电机容量 **100W**。用电设备经 `RegisterConsumer` 注册（弱引用，
注册时缓存功率/优先级），`ReallocatePower` 按**优先级降序、同优先级
注册顺序升序**贪心分配：装不进剩余容量的设备断电并收到
`OnPowerSupplyChanged(false)`；停机/没油全断；注销/损坏释放的功率
自动恢复给此前被断电的设备。优先级分档约定：防御 100、生产 50、
照明 10。

| 设备 | 功率 | 优先级 | 状态 |
|---|---|---|---|
| 电网围栏（每段） | 30W | 100 | 本批已实现 |
| 探照灯 | 15W | 10 | 已集成（见探照灯一节） |
| 灌溉塔 | 20W | 50 | 已集成（v39，Docs/Irrigation.md；仅滴灌会话中注册需求，待机/关闭/破损/缺水注销，无需求时电力账恒等；HUD 负载条读发电机账面，会话中才含本塔） |
| 信号塔 | 30W | 50 | 已集成（v50，Docs/RadioTower.md；完好开机才注册需求，破损/关机/拆除注销，无塔/停机时电力账恒等；通电且气象站完好时预报 Precise、求救奖励 +50%） |
| 电动净水器（建议） | 20W | 50 | 未做，未来设备按此档 |

太阳能板（v37）是供电方不是用电件：经 `ILDPowerSupply`
向最近发电机注册出力，总供电 = 运转容量 100W + 太阳能
出力合计，分配/超载/优先级仍是同一本账（见太阳能板一节）。

典型组合：3 段围栏 = 90W（余 10W）；2 段围栏 + 探照灯 = 75W；
2 段围栏 + 探照灯 + 灌溉塔（滴灌中）= 95W；
4 段围栏 = 120W 超载 → 后注册的第 4 段断电（提示文案明说「超载
断电」），玩家须加第二台发电机或拆段。电缆距离上限 3000cm（水平
距离，`MaxCableDistance` 与围栏 `LinkSearchRadius` 对齐），超距
注册失败返回 false。

## 发电机数值（`ALDGenerator`）

- 油箱 100 点 = 2.5 桶；1 桶 `GasCan` = `FuelPerGasCan` 40 点
  （与摩托车 `ALDMotorcycle::FuelPerGasCan` 一致）。
- 耗油随已分配负载插值：空载 0.02 点/秒、满载 0.05 点/秒。
  满箱满载约 33 分钟、一桶满载约 13 分钟、空载满箱约 83 分钟。
- 无油开机返回 false 不假成功；油尽自动停机全断电，广播
  `OnPowerChanged(false)` + `OnFuelChanged(0)` 并标脏。
- 噪音半径 2500cm：运转期间每 5 秒广播 `OnNoisePulse(Generator,
  Location, Radius)`，另有轮询口 `IsRunning()` / `GetNoiseRadius()`
  （停机为 0）。**SpawnDirector 已接**（`BindGeneratorNoise` 绑 `OnNoisePulse`，
  半径内巡逻态感染者引向发电机，见文末集成记录）。
- 交互：`Interact(AActor*)` 与收集器/净水器同签名。已绑
  `OnGeneratorInteractRequested` 时广播给集成方分发；未绑时退化为
  直接开关机（加油必须经集成方扣物，本类不碰背包）。
- 手机口径：无 Tick；运转 1Hz 定时器耗油/噪音脉冲，停机即停表；
  占位拼装（机身/油箱/排气管/面板/指示灯）全不投阴影，指示灯只在
  状态翻转时改色。

## 电网围栏数值（`ALDElectricFence`）

- 一段 300cm（一格建造位）×180cm 高；`HitBox` 挡 Pawn（断电仍是
  物理障碍）+ Visibility 交互射线，`TriggerBox` 只重叠登记贴栏者。
- 通电电击：贴栏立即一跳，之后 1 秒/跳，12 伤害/跳（约 12 DPS，
  高于尖刺陷阱约 10 DPS——电网烧油+引噪音，回报须更高），硬直
  18/跳（受击组件默认阈值 30，两跳打断扑咬），在内移速 ×0.35。
  伤害走 `ULDDamageReceiverComponent::ApplyDamageInfo`（无受击组件
  走静态直扣兜底，照抄尖刺陷阱写法）；`DamageType` 为 `ELDDamageType::Electric`（2027-01-01 已接，
  枚举尾部追加、数值不变）。
- 耐久即 `Health`，上限 180，每电一跳损耗 0.5；耗尽损坏：停电击、
  恢复减速、**注销电力释放 30W**、广播 `OnFenceBroken`；修理回
  >0 自动重新注册（能否通电仍由发电机分配决定）。玩家/NPC 默认
  不触发（`bShockPlayer`/`bShockNPC` 可开），野生动物不触发。
- 连接：`BeginPlay` 向半径内最近发电机注册；未连上/发电机被拆时
  5 秒一拍重试（`bAutoLinkRetry` 可关）；集成放置钩子可直接调
  `TryLinkToNearestGenerator()` / `LinkToGenerator(Gen)`。
- 手机口径：无 Tick；通电且有人贴栏才跑电击定时器，未连发电机
  才跑重连定时器；占位拼装（底座/双立柱/三横线/指示灯）不投阴影，
  横线/灯色随通电状态翻转（暗黄+绿 / 锈色+暗红）。

## 探照灯数值（`ALDSearchlight`，**已集成**）

- 15W、优先级 10（照明最低档）：超载先断探照灯保围栏（100）与
  生产设施（50）。连接/重连/损坏注销/修理重注册与围栏同口径
  （半径 3000cm、5 秒重试、`bAutoLinkRetry` 可关）。
- 夜间自动亮、白天自动灭：0.5Hz 定时器读
  `ALDDayNightCycle::IsNight()`（黎明 6 时/入夜 19 时），无 Tick；
  关卡无昼夜系统时按 `bAssumeNightWhenNoDayNight`（默认按夜间）
  兜底。手动覆盖 `ToggleManualOverride()`/`SetManualOverride(bOn)`/
  `ClearManualOverride()`：夜间手动关后当夜不自动亮、白天手动开
  强制亮（耗电照算），黎明边沿自动复位回自动；手动覆盖不绕过
  电力，没电/损坏恒灭，提示文案明说原因。
- 单个 `SpotLight` 聚光源（灯高约 2.65m、俯角 18°、内/外锥
  22°/38°、射程 4500cm、基准强度 8000 candela 骨架值）：默认
  均衡档与流畅档恒无阴影，仅手动极致档且热降级步数 0 才投影
  （照篝火光源口径）；流畅档光强 ×0.55、射程 ×0.7。占位拼装
  （混凝土底座/锈铁灯杆/灰绿灯头/灯镜/指示灯）不投阴影，灯镜/
  指示灯色随亮灯/通电翻转。
- 耐久即 `Health`，上限 120，外部改耐久走 `SyncDurability`
  （同围栏口径）；损坏注销释放 15W、修理回 >0 重新注册。
  `FLDSearchlightState` 已接存档 v21（见下集成记录）。
- 已集成：主角 Interact 射线分支+近距兜底（命中调
  `Interact(this)`，损坏时 `OnRepairRequested` 走建造组件修理
  扣料、其余切换手动覆盖，返回 false 时 Toast 提示状态）；
  建造构件表 `Searchlight` 行（废铁 ×4 + 木板 ×2、
  `MaxHealth 120`、Prop、
  `PieceClass=/Script/LastDawn.LDSearchlight`）；建造组件
  `BindSearchlight`（预置 BeginPlay 扫描+自建生成绑定、修理
  扣料照围栏口径、耐久镜像/有效耐久/只升不降上限照防御
  构件口径；探照灯无自损源，镜像靠 `SetPieceHealth` 同写+
  有效耐久取活 Actor+读档 `MirrorActorHealth`+损坏事件兜底）；
  关卡预置 `SearchlightId=Light_Camp_01` 摆南门内侧西旁
  (-1500,-350) yaw=180 朝门外（距 Gen_Camp_01 约 316cm）；
  存档 v21 `WorldData.Searchlights` 按 SearchlightId 对号
  （旧档 <21 整段跳过不重置活灯）。预置总负载 115W 超发电机
  100W，探照灯优先级最低默认超载断电（先保防御既定取舍，
  提示文案明说，玩家取舍后自动恢复供电）。

## 太阳能板数值（`ALDSolarPanel`，**已集成 v37**）

- 并网不另起账：实现 `ILDPowerSupply`（`LDGenerator.h`），
  向半径 3000cm 内最近发电机 `RegisterSupply` 注册当前出
  力；总供电 = 发电机运转容量 100W + 全部太阳能出力，用
  电设备照旧向发电机注册、按优先级贪心分配，设备不感知
  电源构成。发电机停机/没油时太阳能照常供电（白天关机省
  油免噪音、只靠太阳能带低负载）；无太阳能板/夜间出力 0
  时账面与旧口径恒等（分配容量、耗油负载、提示文案逐值
  不变）。耗油与运转音负载按发电机自担部分算（已分配扣
  太阳能覆盖），太阳能带满时运转只烧空载油。未找到发电
  机时出力不进任何账、提示明说「未并网」；先建板后建发
  电机靠 0.2Hz 检查自动并网；并网发电机被拆经
  `OnPowerGridLost` 清账重试。电缆距离上限 3000cm 与用电
  件一致。
- 出力曲线：正午峰值 60W（约两段围栏，不替代发电机守
  夜）；昼夜正弦曲线（黎明 6 时/入夜 19 时与
  `ALDDayNightCycle` 同口径，清晨/黄昏低、正午 12:30 峰
  值，夜间 0W）；天气打折读 `ALDWeatherSystem.CurrentWeather`
  （晴 1.0/雾 0.55/雨 0.35/沙尘暴 0.25），酸雨进行中
  （主角 `ULDAcidRainComponent::IsAcidRaining`）压到
  0.15；耐久 ≤30% 出力减半、耐久 0 出力 0。无昼夜系统按
  白天 0.75 日照兜底、无天气系统按晴天。
- 造价木板 6 + 废铁 6 + 纤维 2、耐久 200（气象站量级，
  建造表 `SolarPanel` 行引用 `BuildCosts()`/`BuildMaxHealth`
  静态表防漂移）；不设数量上限，多块出力叠加，夜间恒 0
  不破坏守夜油耗取舍。
- 手机口径：无 Tick；0.2Hz 定时器一拍做未并网重试+出力
  现算+变化才推账（`RefreshSupply`），指示灯只在发电档位
  翻转时改色（发电绿/低出力琥珀/夜间未并网暗灰/破损锈
  红）。占位拼装（混凝土底板/木支架/倾斜板框/深蓝灰电池
  条/接线盒/指示灯）基础形染色非白膜、不投阴影；ghost 按
  `GetPlaceholderPartLayouts` 共享布局表拼实形（17 件），
  本体与预览同表。
- 已集成：主角 Interact 射线+近距兜底分支（未破损查看出
  力摘要转 Toast、破损修理委托归建造组件）；建造组件
  `BindSolarPanel`（预置 BeginPlay 扫描+自建生成绑定/修理
  扣料照气象站口径/耐久镜像+只升不降上限照探照灯口径，
  自建块生成后立即并网）；`CanDemolishPiece` 登记恒可拆
  （拆除出力经 EndPlay 注销退出账）；HUD 负载条分母改总
  供电、停机太阳能供电显「太阳能供电」不灰显、超载按总
  供电判，借新增 `OnSupplyChanged`（总供电整数瓦变化）
  跟上出力曲线；用电件断电原因提示改判总供电（有供电没
  分到电报超载、无供电报未启动，无太阳能时判定恒等）。
- 存档 v37 `WorldData.SolarPanels` 按 SolarId 对号（旧档
  <37 整段跳过不重置活板；位置/耐久走建造记录、Health 仅
  预置块兜底，出力/并网不存档读档现算）。**关卡预置已
  做**：`create_main_level.py` 幂等摆 `SolarId=
  SolarPanel_Camp_01` 于南门内侧电力角 (-950,-700,0)、
  Actor yaw=180/pitch=0（板面拼装内建 pitch -30，yaw 转
  向后低边朝南、面朝南上倾），距发电机约 453cm 并网；
  同批预置蓄电池组 `BatteryId=BatteryBank_Camp_01` 于
  (-1150,-850,0) yaw=0（板与发电机之间）。

## 集成接线清单（已完成，保留作落点记录）

1. **主角 Interact 分支**（`LDPlayerCharacter.cpp` 射线命中分发，
   照收集器/净水器分支抄）：命中 `ALDGenerator` 先
   `AddUniqueDynamic` 绑 `OnGeneratorInteractRequested` 到新增的
   `HandleGeneratorInteractRequested` 再调 `Interact(this)` 并 return；
   命中 `ALDElectricFence` 同理绑 `OnRepairRequested`（修理扣料走
   建造组件，见第 3 条）后调 `Interact(this)`。头文件需前置声明/
   include 两新类。
2. **加油/开关分发**（`HandleGeneratorInteractRequested` 建议逻辑，
   单一交互键）：运转中 → `SetRunning(false)`；停机且
   `GetFuel() < FuelPerGasCan` 且 `GetResource(LDItems::GasCanItemId()) > 0`
   → 扣桶加油，扣物照抄 `TryRefuelMotorcycle`（先查、`SpendResource`
   原子扣、`AddFuel(FuelPerGasCan)` 返回 0 退桶、Toast 反馈）；
   其余 → `SetRunning(true)`，返回 false 时 Toast「没油了，需要
   汽油桶」。满油不扣桶（`AddFuel` 满箱返回 0 已兜底，但分发层
   先判 `GetFuel() >= MaxFuelUnits` 给明确提示）。
3. **建造构件表两行**（`LDBuildingComponent.cpp` `DefaultDefs`，
   照 `RainCollector`/`SpikeTrap` 行抄，`PieceClass` 显式指 C++
   本类不走约定蓝图）：
   - `Generator` 发电机，Prop，造价建议 `Scrap×12 + Plank×4`
     （废铁机身+木板底座，贵于收集器、是营地核心设施），
     `MaxHealth 200`，`PieceClass=/Script/LastDawn.LDGenerator`。
   - `ElectricFence` 电网围栏，Prop，造价建议 `Scrap×6 + Plank×2`
     （线柱废铁+底座木板，与尖刺陷阱同价位带），`MaxHealth 180`，
     `PieceClass=/Script/LastDawn.LDElectricFence`。
   另：建造组件须像 `BindSpikeTrap` 一样绑围栏 `OnDurabilityChanged`
   镜像建造记录 Health、`OnRepairRequested` 按造价公式扣料后
   `RepairFence` 回满、建造修理/承伤走 `SyncDurability`；放置新
   发电机/围栏后可调围栏 `TryLinkToNearestGenerator()` 立即接线
   （不调也能靠 5 秒重试自动连上）。拆除发电机时其 `EndPlay` 已
   通知全部设备断电+重连，建造侧无需额外处理。
4. **关卡摆放**（`create_main_level.py` 或编辑器）：营地预置 1 台
   发电机 `GeneratorId=Gen_Camp_01`、`InitialFuelUnits=40`（一桶
   量兼教学）放在营地内侧；预置围栏段 `FenceId=Fence_Camp_01..`
   摆在营地入口/缺口处、距发电机 ≤3000cm、触发盒互不重叠（并排
   拼接可以）。自建件不填 Id，按落点派生。
5. **存档 v17**（`LDSystemSaveData.h` + `LDSaveGameEx.h` +
   `LDSaveSubsystem`）：`FLDWorldSaveData` 新增
   `TArray<FLDGeneratorState> Generators` 与
   `TArray<FLDElectricFenceState> ElectricFences`（两结构已在各自
   头文件定义，`LDSystemSaveData.h` 需 include 两新头或前置声明
   后在 cpp 收集）；`CurrentSaveVersion` 16→17；存档时全图
   `GetAllActorsOfClass` 收集 `ExportState()`（同 Id 只收第一台
   并警告，照收集器口径），读档在建造系统重生自建件之后按 Id
   对号 `ImportState()`，旧档无两数组时保持关卡初始状态。围栏
   通电状态不存档（读档重新注册由发电机分配）；发电机
   `bRunning`+燃料存档，读档有油才恢复运转。连续耗油/逐跳耐久
   损耗不标脏（两类已按此实现），靠下一次存档捕获当刻值。
6. **SpawnDirector 噪音接口**（`LDSpawnDirector`，目前无噪音吸引
   逻辑）：绑定每台发电机 `OnNoisePulse`（或低频轮询
   `IsRunning/GetNoiseRadius`），把半径 2500cm 内感染者目标点
   引向发电机位置（建议只改游荡/寻路目标、不直接传送仇恨，
   夜袭波次不额外加量，避免开电网=必死）；关机/油尽后脉冲停止
   自动失效。接好前发电机噪音只是接口，不引怪。
7. ~~可选：`ELDDamageType` 新增 `Electric`~~（2027-01-01 已接）；
   ~~HUD 油量/负载条~~（2027-01-01 已接，见下 HUD 段）；
   ~~发电机运转音效~~（此前已接：`ALDGenerator::RefreshGeneratorAudio`
   开机登记/停机注销 + `ULDAudioManager::RegisterGeneratorLoop`，
   资产 `SC_GeneratorLoop.ogg` 已落盘，见下运转音段）。

## 集成记录（2027-01-01 v17）/ 仍未接 / 未验

已接：主角 Interact 射线+近距兜底分支与
`HandleGeneratorInteractRequested`（停机/低油扣 GasCan 加油/开机/
无油 Toast）；建造构件表 Generator（废铁 12+木板 4、200）/
ElectricFence（废铁 6+木板 2、180）两行 PieceClass 指 C++ 本类；
建造组件 `BindElectricFence` 耐久镜像+修理（预置扫描/自建生成）、
自建围栏立即 `TryLinkToNearestGenerator`、自建发电机绑噪音；
SpawnDirector `HandleGeneratorNoisePulse` 轻量引怪（只遍历 Active、
巡逻态、6 秒吸引，AI 新增 `AttractToLocation`，追击优先）；
关卡脚本幂等摆放 Gen_Camp_01（-1400,-650，油 40）+ Fence_Camp_01/02
（-1700,±380，yaw 90 守南门两翼），校验 FAIL、重建保留名单已补；
存档 v17 `WorldData.Generators/ElectricFences` 对号收集/恢复
（旧档 <17 跳过，先发电机后围栏）。

探照灯集成记录（2027-01-01 v21 批）：建造构件表 Searchlight
行、建造组件 BindSearchlight（预置扫描+自建生成绑定/修理
扣料/耐久镜像与只升不降上限）、主角 Interact 射线+近距兜底
分支、关卡脚本幂等预置 Light_Camp_01（-1500,-350，yaw 180
朝门外）+校验恰好 1 盏 FAIL 口径+重建保留名单、存档 v21
Searchlights 收集/恢复均已接。睡眠黑屏同批集成见
Docs/SleepSystem.md。

已接：`ELDDamageType::Electric`（枚举尾部追加，围栏伤害已改
Electric；受击侧抗性走 `Resistances[Electric]`、无默认条目倍率
1.0，护甲减伤照旧适用，只加类型标记不改数值；死因分类写
「电击」）。

HUD 油量/负载条（2027-01-01 本批已接，未编译验证）：
`ULDTouchHUDWidget` 新增 `GeneratorFuelBar/GeneratorLoadBar` +
叠条标签，左上状态区湿身小字正下方固定两槽（标准档
x148~608、油量 y334~356、负载 y362~384，左缘避开收纳盒
标签竖条；不挡战斗按钮与底中物品栏，HitTestInvisible，
收纳盒展开盖左段为瞬时遮挡同餐食条口径）。显示哪台定版：
**营地预置台（`GeneratorId=Gen_Camp_01`）优先**，无预置台
时显示首台发现的发电机并保持稳定（不按最近台切换：免
轮询玩家位置、多台运转时油量事件不轮流抢显示；其余台
看走近交互提示的油量/负载）。预置台流式后生成时补绑扫描
自动改显；显示台拆除/卸载后补绑扫描改显下一台，无台整组
隐藏。**停机不隐藏**：两条灰显+负载标签「已停机」（营地
核心设施常驻可见）；低油（<=20%）油量条/标签锈橙+「油量
低」，没油干血红+「没油了」（停机时标色不被灰显盖掉）；
超载（需求>容量且运转中）负载条/标签锈橙+「超载断电
（需求 NW）」。事件驱动无 Tick/不进 10Hz 轮询：绑全部已
发现发电机的 `OnFuelChanged`（整数油量/加油）+
`OnPowerChanged`（开关机/油尽）刷显示台（其余台事件吞掉
不抢显示）；负载无专用委托（`ReallocatePower` 不广播），
借运转期既有 `OnNoisePulse`（5 秒一拍）刷负载真值，设备
注册/注销/超载变化最迟约 5 秒跟上，不新增定时器。绑定
扫描复用流式补绑时器（构造/BindToPlayer 各扫一次，自建
台靠补绑或显式 `RefreshGeneratorBindings()` 立即补绑），
AddUnique 防重复、HUD 销毁全解绑。读档 `ImportState` 不
广播：运转恢复靠噪音脉冲约 5 秒自愈，停机恢复的油量若
读档在 HUD 绑定之后、集成方可调 `RefreshGeneratorBars()`
对齐（不调则下一次加油/开关机事件对齐）。WBP 可选绑定
同名四控件，不绑 C++ 补建。

发电机运转音（实查此前已完整接线，本批未改音频代码/资产，
只纠正本文旧状态）：Catalog 槽 `GeneratorLoop` ->
`/Game/Audio/Ambient/SC_GeneratorLoop`，资产
`Content/Audio/Ambient/SC_GeneratorLoop.ogg` 已落盘
（41,762 字节、3.79s、44.1kHz 单声道 Vorbis；CC0 汽车引擎
怠速实录加工——降混单声道、降调×0.85、1.1kHz 低通、0.9s
尾接头交叉淡变无缝循环、约 -20 LUFS，来源/授权见
`Content/Audio/LICENSES/OpenGameArt_CC0_Sources.txt` 第 6
条，非发电机实录、可同名替换）。运转登记/停机注销在
`ALDGenerator::RefreshGeneratorAudio`（`SetRunning`/
`ImportState`/`EndPlay` 调用，没油走 `SetRunning(false)`
同路径停声），负载变化经 `ReallocatePower` ->
`SetGeneratorLoopLoad` 同步音量/音高。管理器口径同燃烧
循环：最近 2 台、28m 起/32m 停迟滞、7m 内满音量线性衰减、
负载音量×0.85~1.2/音高×0.92~1.08、淡入淡出 0.8s、环境
音量组、切后台暂停/回前台恢复、0.5s 看门狗仅有登记时
运行；资产未导入时异步加载失败静默不崩。计数现行口径：
Catalog 现 26 槽（环境循环 9 含酸雨/发电机/燃烧/铃声循环 +
SFX 14 + UI 3，24 件 .ogg + 盖革 1 件 .wav 全落盘，另非
Catalog 照明弹燃烧循环 1 件，导入表共 26 件）；本批当时
同步了 `import_audio_assets.py`/`run_all_setup.py` 里残留
的旧计数 19->22，后铃声/警钟批再同步至 25。

太阳能板集成记录（2027-01-01 v37 批）：发电机电力账最小
扩展供电方接口 `ILDPowerSupply`+注册/注销/刷新/总供电汇
总（无供电方时行为恒等），太阳能板本体（昼夜正弦曲线
60W 峰值/天气酸雨打折/破损减半/0.2Hz 检查/拼装视觉+
ghost 实形）、建造表 SolarPanel 行（木板 6+废铁 6+纤维
2、200）、建造组件 BindSolarPanel+修理/镜像/拆除登记、
主角 Interact 查看出力转 Toast（射线+近距兜底）、HUD 负
载条总供电口径+`OnSupplyChanged`、用电件断电提示改判总
供电、存档 v37 SolarPanels 收集/恢复（<37 跳过）+
`audit_save_symmetry.py` S3 v37 守卫均已接。关卡预置已做
（见太阳能板一节坐标/朝向）。

仍未接：无（本系统表现项已清）。未验项见下。

未验：未编译、无 APK、真机未验。UHT 委托签名（含 HUD 新增
三条发电机委托绑定与 v37 `OnSupplyChanged`/`ILDPowerSupply`
接口）、太阳能板拼装朝向（板面 Pitch -30 朝 +X 上倾）/尺寸
与 ghost 实形、并网分配与出力曲线手感、占位视觉朝向/尺寸、HitBox 阻挡与触发
盒覆盖、超载分配与噪音引怪手感、关卡脚本编辑器实跑、HUD
油量/负载条落位与灰显/标色（须横屏截图确认不挡战斗钮/
物品栏/收纳盒标签）、运转音实际听感/距离/负载音高、导入
脚本编辑器实跑（Looping 是否真开）都须首次编译+真机截图/
实玩确认。数值（100W/30W/耗油/电击/低油 20% 线）为骨架值
待真机回校。

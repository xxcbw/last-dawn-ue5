# 灌溉塔（Irrigation，已集成 v39）

滴灌塔/水泵：建在菜园旁，覆盖半径内作物湿度跌破触发线时自动
滴灌补水，耗储水、耗电（并入发电机同一本账）。只借《明日之后》
式营地设施玩法，不抄素材。2027-01-01 三系统集成批已接建造表
Irrigation 行+ghost 实形、存档升 v39、主角交互（射线+近距兜
底）、拆除守卫、修理/损坏委托与 SyncDurability、功率表补行
（见集成点清单）；未接事项如实标注在文末。**未编译、无 APK、
真机未验**。

## 玩法口径

- 作用对象是既有种植地块 `ALDCropPlot`（真实接口已核：湿度读
  `GetMoisture01()`、阶段读 `GetStage()`、补水调
  `Water(Amount01)` 真进湿度结算并清缺水累计；地块无
  `WaterLevel` 命名）。空地/枯萎不浇。
- 会话制滴灌：任一覆盖作物湿度 < 触发线 0.45 启动会话，每
  5 秒一拍把覆盖内低于目标 0.85 的作物各补 0.05 湿度
  （0.01/秒），全部补到目标停泵。地块缺水减速线 0.25、湿度
  满到干 600 秒（`LDCropPlot` 默认），0.45 触发不让作物进
  减速区；0.85→0.45 约 240 秒一轮（温室保湿 x0.7 时约
  343 秒，与温室叠加不冲突：温室管生长/防冻，灌溉塔管补水）。
- 耗水接真实储水接口：雨水收集器 `TryCollectWater(整数
  份)`、陶罐 `TryDrawWaterForIrrigation(整份)`、净水器
  `TryTakeCleanWater(整数份)` 为整数取水口，储水罐
  `TryDrawWater(float)` 为小数口。故灌溉塔带内置水箱（容
  量 6 份）做小数缓冲：整数源滴灌前逐份抽整份进水箱、按
  小数实耗扣水箱（守恒不造水），储水罐按实耗精确抽小数
  份；正常流程余水恒 <1 份、不囤水源的水。水源优先级（抽
  水半径 1200cm 内最近者）：雨水收集器浑水 > 储水罐净水
  （留饮水保留线 `WaterTankReserveUnits` 默认 5 份）> 陶罐
  净水（小容量应急水，完好罐留 `ClayPotReserveUnits` 默认
  1 份/罐给玩家喝、破损罐可抽干抢救，只抽储水态、腌制/
  待取不抽，抽后水位即时更新、抽干回空态；灌溉不回注陶
  罐，关塔退水仍只退净水器/收集器）> 净水器内仓（净水兜
  底）。无陶罐时抽水行为与接陶罐前逐值恒等。水箱有余水时
  只抽同类水防混账（退水对号）。水量不足本拍全量时各块按
  比例缩放共享余水；水源全空停泵报缺水，不编造水量。
- 耗电并入发电机同一本账：实现 `ILDPowerConsumer` 向半径内
  最近发电机注册（同探照灯用电件口径；太阳能/蓄电池经发电
  机账面供到本塔，本塔不感知电来源）。只在滴灌会话中注册
  20W 需求，待机/关闭/破损/无覆盖/缺水时注销——无灌溉需求
  时电力账与没有本塔时逐值恒等。优先级 50（生产设施档）：
  超载先断照明（10）、再断本塔、保电网围栏（100）。注册
  成功不等于通电：超载/停机没油报断电、不补水，供电恢复
  下一拍自动续灌。
- 破损停灌：耐久 <= 上限 30% 停泵注销电力，交互改为修理
  请求；修回破损线以上自动恢复。拆除守卫：水箱余水 >=1 份
  拒绝拆除防吞水（关塔自动退回整数余水到水源，正常流程
  余水 <1 份恒可拆；<1 份小数拆除不返还）。
- 开关：默认开启（建好即自动灌溉），控制柱单一交互键切换；
  关塔退水+注销电力。反馈走既有单槽 Toast，失败走
  PlayUIError，不弹窗；战斗按钮常驻、物品栏布局不受影响。
- 手机架构：无常驻 Tick。覆盖到地块才跑 5 秒一拍（0.2Hz）
  定时器，首拍随机错峰；覆盖 0 停表零轮询，靠交互/开关/
  修理主动复查（同温室口径；流式子关卡晚加载地块在停表时
  不自动发现，交互时补上）。指示灯只在状态翻转时改色，占位
  拼装全不投阴影、无碰撞（HitBox 除外）。

## 数值表（骨架值，待真机手玩调）

| 项 | 值 | 依据 |
| --- | --- | --- |
| 覆盖半径 | 420cm | 同温室，菜园 6 块地 280cm 间距 3x2 全覆盖 |
| 抽水半径（水源） | 1200cm | 软管长度概念，营地内收集器/净水器可达 |
| 电缆半径（发电机） | 3000cm | 与发电机 MaxCableDistance 对齐 |
| 触发/目标湿度 | 0.45 / 0.85 | 地块减速线 0.25、蒸发 600 秒满到干 |
| 滴灌速率 | 0.01 湿度/秒/块（每拍 0.05） | 0.45→0.85 一轮约 40 秒泵转 |
| 耗水系数 | 0.5 份/块/湿度 1.0 | 6 块地一轮 1.2 份；一茬 1200 秒约 6 份 |
| 水箱容量 | 6 份 | 整数抽水小数缓冲，正常余水 <1 份 |
| 储水罐保留线 `WaterTankReserveUnits` | 5 份 | 灌溉抽储水罐时留饮水储备 |
| 陶罐保留线 `ClayPotReserveUnits` | 1 份/罐（完好罐） | 小容量应急水留 1 份给玩家喝；破损罐可抽干抢救 |
| 耗电 | 20W，优先级 50 | 2 段围栏 60W+探照灯 15W+本塔 20W=95W/100W |
| 造价建议 | 木板 Plank x8 + 废铁 Scrap x8 + 纤维 Fiber x4 | 塔架/水箱泵体管路/软管绑扎，`BuildCosts()` 静态表 |
| 耐久 | 220 | 太阳能板 200/温室 260 同量级，`BuildMaxHealth` |
| 破损线 | 耐久 <=30% 停灌 | 同温室/太阳能板破损线 |
| 复查间隔 | 5 秒（0.2Hz） | 手机低频口径，同温室/菜园 |

造价物品 Id（Plank/Scrap/Fiber）均已核
`Systems/LDItemTypes.cpp` 物品表存在，不编造新物品。

## 接线（本批已落盘）

- `Source/LastDawn/World/LDIrrigation.h/.cpp`：建造构件本体
  （继承 `ALDBuildPiece` + `ILDPowerConsumer`），静态表
  `BuildPieceId="Irrigation"` / `BuildMaxHealth=220` /
  `BuildCosts()` / `GetPlaceholderPartLayouts()`（ghost 实形
  与本体拼装共用布局表，同太阳能板口径）。
- 占位视觉非白膜：底座+塔架四腿+水箱+箱盖+水泵+竖管+横置
  滴灌管色罩（灰蓝管罩+三滴头）+控制柱（锈橙）+指示灯
  （滴灌蓝绿/待机暗灰/缺水断电琥珀/破损锈红），引擎基础形
  染色拼装，灰黄低饱和末世色。
- 公开接口：`Interact/GetInteractPrompt/GetLastInteractFeedback`
  （同温室签名）、`SetEnabled`、`DrainStoredWater`、
  `RepairIrrigation`、`SyncDurability`、`CanDemolish`、
  `RefreshIrrigationNow`、`LinkToGenerator/
  TryLinkToNearestGenerator`、`ExportState/ImportState`，
  状态查询 `GetState/IsIrrigating/IsPowered/
  GetCoveredPlotCount/GetStoredWaterUnits`，委托
  `OnRepairRequested/OnToggled/OnStateChanged/
  OnIrrigationBroken`。

## 集成点清单（2027-01-01 三系统集成批已按单接入）

1. 建造表：`ULDBuildingComponent::DefaultDefs` 加 Irrigation
   行（Prop 自由摆放，造价引用 `ALDIrrigation::BuildCosts()`、
   耐久 `BuildMaxHealth`，PieceClass 显式指
   `/Script/LastDawn.LDIrrigation`，同太阳能板行口径）；ghost
   预览接 `GetPlaceholderPartLayouts()` 实形（同太阳能板
   ghost 接法）；生成时绑 `OnRepairRequested`（自建座走
   RepairPiece、预置座同公式扣料后 `RepairIrrigation`）与
   `OnIrrigationBroken` 耐久镜像，`SyncDurability` 同步口
   照太阳能板接；关卡预置座 BeginPlay 扫描绑同口径（本批
   不做关卡预置，避免与关卡脚本冲突）。
2. 存档：`FLDWorldSaveData` 加 `Irrigations` 数组
   （`FLDIrrigationSaveData` 已在 `LDIrrigation.h` 定义：
   Id+落点+耐久+开关+水箱余水+余水来源），分配下一个存档
   版本（现行至少 v38，版本号主线定），收集/恢复照太阳能板
   对称（按 Id 去重、旧档整段跳过、建造重生后对号
   ImportState）；版本表与迁移注释同步登记。
3. 供电账：无需改发电机——本塔经既有 `ILDPowerConsumer`
   注册进同一本账（太阳能/蓄电池出力自动覆盖）；主线只需
   把功率表（Docs/PowerSystem.md）补一行灌溉塔 20W/优先级
   50，并确认 HUD 负载条读发电机账面时含本塔需求（会话中
   才在账面，待机不在）。
4. Interact：主角 `ALDPlayerCharacter::Interact()` 射线命中
   分支加灌溉塔（调 `Interact`，反馈读
   `GetLastInteractFeedback` 转单槽 Toast、失败
   PlayUIError，提示读 `GetInteractPrompt`，同温室分支）；
   近距兜底扫描如有设施清单一并登记。
5. CanDemolishPiece：登记灌溉塔查 `CanDemolish()`（水箱
   >=1 份拒拆并 Toast 说明先关塔退水，同净水器非空拒拆
   口径）；拆除返还走建造系统通用口径。
6. 设施清单类登记（如有）：建造面板分类、图鉴/任务判定若
   有设施枚举，补 Irrigation 一项；本塔不自带图鉴数据。

## 未接事项（如实标注）

- 未编译（本机无 UE 环境）：include/宏/委托仿温室、太阳能
  板、探照灯现有写法，首次云构建时以编译结果为准；数值与
  占位拼装尺寸为骨架值，待真机截图/手玩调。
- 存档已接 v39（见集成点 2）：开关/水箱余水落盘，旧档
  <39 整段跳过不重置。
- 抽水广播副作用已核（2027-01-01 集成批实查）：C++ 侧
  `OnRainWaterCollected`/`OnCleanWaterTaken`/`OnCropWatered`
  三委托**无任何监听方**（主角/HUD/音频均未绑），灌溉抽水
  与每拍浇地不会刷 Toast/音效，无需过滤/节流；若后续蓝图
  或新代码绑这些委托，须按 Interactor 类型过滤/节流。若要
  静默小数抽水，仍需给雨水收集器/净水器各加最小接口（如
  `TryDrawWaterUnits(float, AActor*)` 返回实际抽走小数
  份），本批不编造接口、不用整数口硬凑小数账。
- 关卡预置座未摆（玩家自建不依赖）：如需营地预置，Id 填
  `Irrigation_Camp_01`、滴灌臂朝 +X 对菜园。
- 滴灌无水流粒子/音效（指示灯+提示文案已表状态）；正式
  网格未接，蓝图指定网格时占位拼装不覆盖。

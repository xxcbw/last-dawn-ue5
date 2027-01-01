# 陶器坊（ALDPottery）

营地加工设施：黏土烧陶罐，给烹饪（已接通）与陶罐容器
腌制/储水（见下「陶罐容器」，已集成）提供自制容器。代码 `Source/LastDawn/World/LDPottery.h/.cpp`，
口径与玻璃工坊（`LDGlassworks`，烧制类）一致：不开 Tick、
5 秒一拍定时器（仅烧制中跑表、空窑停表零轮询）、本类不直接
碰背包（交互广播委托、主角分发扣包/入包后回调）、满仓不吞
料、满包取货不吞成品、破损停工、非空拒拆、占位拼装非白膜
（赭石窑膛+旧木晾坯架+湿坯/成品陶罐堆，低饱和末世色）、
ghost 共用布局表。天气口径同玻璃工坊烧制：**普通雨半速
0.5、酸雨暂停、破损（耐久 <=30%）暂停**，进度保留不吞料，
恢复自动继续；投料/取货雨天照常。烧制中一盏无阴影点光源
（480/半径 600cm，压在土窑 520 之下，远距裁剪），夜间吸引
查询 `GetLightAttractionBonusAt` 满额 0.15（与土窑同档）。

⚠️ 未编译验证（本机无 UE 环境），数值均为骨架值待真机手玩调。
**本批已集成**：物品登记、搜刮来源、建造表、拆除守卫、ghost、
主角分发、关卡预置+校验、存档字段、下游配方一条。唯一未闭环：
存档版本号未升（见下「存档」），集成线统一升版后恢复才生效。

## 实查依据（既有通道）

- 黏土来源：无既有黏土/陶土物品。选真实存在的搜刮池通道：
  `LDScavengePoint::DefaultLootTable` 的 JunkPile（垃圾堆）
  行加 `Clay 0.65 概率 2~4 件`——关卡河湾点
  `Scavenge_River_01` 即 JunkPile 类，河岸土堆挖黏土叙事
  成立；其余 JunkPile 点（废墟/森林）同池。未新造采集点
  类型、未编造区域 Id。
- 燃料：木炭 `Charcoal` 物品表已有（土窑产出），与玻璃
  工坊同燃料口径。
- 下游既有系统：玻璃罐下游已有罐装烤肉/腌蛋罐头（吃完
  返还空玻璃罐，返罐按产物 Id 认）；陶罐若复用同一产物
  会出现「吃完陶罐变玻璃罐」，故不走罐头产物。篝火餐食
  营地炖肉 `HeartyStew`（生肉 2+草药+木）与蛋奶炖肉变体
  （产物复用、增益按产物 Id 认）是现成先例，陶罐下游照
  此接烹饪容器一条（见下）。

## 定位与配方

- 投料：黏土 `Clay` x4 + 木炭 `Charcoal` x1。
- 产出：陶罐 `ClayPot` x2。
- 单窑一批（不做多槽排队）：烧制中不可加料续批、不可中途
  取料/退料，与玻璃工坊单炉一批同口径。
- 新物品（物品表尾登记，追加不重排）：`Clay` Resource/
  堆叠 50/0.4kg；`ClayPot` Resource/堆叠 10/0.5kg（压在
  玻璃罐 20 之下，陶罐占地方且易碎）。两者不可直接食用、
  不登记腐败（同石头/玻璃罐口径）。图标 `T_Icon_Clay`/
  `T_Icon_ClayPot` 已真生成（256x256 RGBA，只生成新图未
  覆盖既有）；本批落盘时默认表图标 96 -> 98 件（并行小麦
  种子线已占 1 件），三处清单（`generate_item_icons.py`
  DRAWERS、`import_item_icons.py`、`run_all_setup.py`）
  同步，集成线对齐总数。

## 玩法与数值表

| 项 | 值 | 说明 |
|---|---|---|
| 建造造价 `BuildCosts()` | 石头 Stone x8 + 木板 Plank x4 | 石砌陶窑膛 + 木晾坯架/窑门（Id 实查存在） |
| 耐久 `SuggestedMaxHealth` | 280 | 石砌件，低于土窑 300/玻璃工坊 320（小陶窑），高于榨油坊 200 |
| 破损线 `BrokenHealthFraction` | 0.3（耐久 <= 84） | 破损不能开窑、烧制暂停，修理走建造组件；取陶罐照常 |
| 每批投料 | 黏土 x4 + 木炭 x1 | 投料时主角双料原子扣除（ConsumeItems），失败全退 |
| 每批产出 `ClayPotsPerBatch` | 陶罐 x2 | 入成品仓待取 |
| 烧制时长 `FiringSeconds` | 480 秒 | 玻璃工坊 600 之下、榨油坊 300 之上：陶窑温低、陶罐消耗型要走量 |
| 成品仓 `ReadyCapacity` | 12 件（= 六批） | 仓余量 <2 不许开窑，先取陶罐腾仓（满仓不吞料） |
| 检查间隔 `CheckIntervalSeconds` | 5 秒（0.2Hz） | 仅烧制中跑表，空窑零轮询，首拍随机错峰 |
| 普通雨 | 半速 0.5 | 窑温被雨压（同玻璃工坊） |
| 酸雨 | 暂停烧制 | 酸雨浇裂热坯，进度保留，酸雨停自动继续 |
| 光源 | 点光 480/600cm 无阴影 | 仅烧制中+玩家近距，远距裁剪 |
| 夜间吸引 `AttractionBonus` | 0.15（满额 200cm/外沿 750cm） | 与土窑同档，低于玻璃工坊 0.18/篝火 0.30；扫描列未接（见待办） |
| 交互距离 `InteractRange` | 350cm | 与主角/玻璃工坊对齐 |

交互优先级（主角 `HandlePotteryInteractRequested`，与
`GetStatusText` 一致）：破损修理 > 取陶罐 > 烧制中（Toast
剩余/雨天半速/酸雨暂停）> 投料开窑。取陶罐按背包
`CapacityFor(ClayPotItemId)` 取，满包不吞、入包剩余经
`AddReadyClayPots` 退回成品仓；投料预检 `CanStartBatch`
后双料原子扣除，`StartBatch` 返回 false 两样全部退回。

占位视觉：石基座（继承 Mesh）+ 两层收分陶窑膛/烟囱/晾坯架
（双立柱+架板+架上两只湿坯罐）常驻拼装，赭石/旧木/暗褐低
饱和末世色；窑口黑洞面常驻，窑火光（烧制中，暂停转暗红）、
烟件三块、成品陶罐堆（仓非空）随状态显隐、远距裁剪。ghost
实形走 `GetPlaceholderPartLayouts()` 同表（不含窑口/窑火/
烟件/陶罐堆，预览=空窑实放形状）。

## 下游用途

已接通一条（烹饪容器）：配方 `ClayPotStew` 陶罐炖肉
（`LDCraftingComponent` 表尾）——陶罐 x1 + 生肉 x1 + 草药
x1 + 木 x1，绑篝火 15 秒，出营地炖肉 `HeartyStew` x1。
产物复用既有餐食，即时回复与饱腹增益 300s 全走
`ULDMealBuffComponent` 按产物 Id 认增益（同蛋奶炖肉口径）。
取舍：原营地炖肉吃生肉 x2，陶罐慢炖锁汁省一份生肉；代价
陶罐直火久烧开裂报废、随配方消耗（与玻璃罐吃完返还空罐
对照：陶罐便宜可再生但一次性，玻璃罐贵而可回收）。

陶罐下游第二条（腌制/储水）已落独立设施 `ALDClayPot`，
见下「陶罐容器」节，已集成（建造表/拆除守卫/主角
分发/存档升版/关卡预置）。不复用 `PickledEgg`/`CannedMeat`
（吃完返还空玻璃罐、陶罐变玻璃罐问题不存在：腌成出既有
`DriedMeat`/`DriedFish`，无返罐口径）。
- 光源吸引扫描列已接通（集成批）：`ULDLightAttractionComponent`
  加陶器坊一列（满额 0.15、扫描取 max 不叠加、暴露来源
  ELDLightExposureSource::Pottery/FlashlightAndPottery +
  Toast），照玻璃工坊同法。

## 陶罐容器（ALDClayPot，已集成）

可放置陶罐容器，代码 `Source/LastDawn/World/LDClayPot.h/.cpp`
（建造表 ClayPot 行+ghost+非空拒拆、主角分发、存档 v47、关卡预置 ClayPot_Camp_01 均已接）。
口径与陶器坊一致：不开 Tick、5 秒一拍定时器（仅腌制中跑
表、其余状态停表零轮询）、本类不直接碰背包（交互广播委托、
主角分发扣包/入包后回调）、满包不吞、破损停工、非空拒拆、
占位拼装非白膜、ghost 共用布局表、无光源无夜间吸引。

**物品实查（不新增物品）**：`SaltCuredMeat`/`SaltCuredFish`
是工作台配方 Id、不是物品 Id，产物为既有 `DriedMeat` 肉干/
`DriedFish` 鱼干（盐 1+生料 1、绑工作台 15 秒）；陶罐腌制
出同产物、同腐败档。原料 `RawMeat`/`RawFish`/`Salt`、存水
`CleanWater` 均物品表已有。浑水 `DirtyWater` 无入口、不许
入罐（防污染，同储水罐水质守卫）。

**三态互斥**：单容器同一时刻只做一件事——腌制中不可存水、
存水 >0 不可腌制、腌货待取未取空不可存水/开新腌（成品仓
即罐身）。模式由内容派生 `GetMode()`（Empty/Curing/Ready/
Water），无独立标记可漂移。一罐腌一罐存就放两口。

| 项 | 值 | 说明 |
|---|---|---|
| 建造造价 `BuildCosts()` | 陶罐 ClayPot x2 + 木板 Plank x2 | 两罐拼大罐+木盖/木架 |
| 耐久 `SuggestedMaxHealth` | 120 | 陶器脆，远低于陶器坊 280/储水罐 240 |
| 破损线 `BrokenHealthFraction` | 0.3（耐久 <= 36） | 不能开腌/存水、腌制暂停；取腌货/取水照常 |
| 单批腌制 `MaxCurePortions` | 4 份（生肉/生鱼可混批） | 1:1 出肉干/鱼干，开腌后不可加料/退料 |
| 腌制时长 `CureSeconds` | 360 秒/整批 | 不按份数拉长；对照工作台 15 秒/份、晾晒 600 秒/份、熏制 50 秒/份耗柴 |
| 盐耗 `GetSaltCostForPortions` | 每 2 份 1 盐向上取整 | 1 份 1 盐、2 份 1 盐、3~4 份 2 盐（卤水复用，省一半盐是卖点） |
| 储水容量 `WaterCapacityUnits` | 8 整份 | 储水罐 20 份的四成，廉价扩容/分点备水；整份存取，灌溉整份抽水已接（见下），小数抽水仍走储水罐 |
| 检查间隔 `CheckIntervalSeconds` | 5 秒（0.2Hz） | 仅腌制中跑表，首拍随机错峰 |
| 天气 | 普通雨/酸雨均不影响 | 带盖密封（与陶器坊露天窑火对照），不查天气系统 |
| 交互距离 `InteractRange` | 350cm | 与主角/陶器坊对齐 |

破损不漏水扣存量（与储水罐漏水不同：陶罐开裂即拒存、存量
靠玩家取走，不做静默损失）。灌溉抽水已接（`TryDrawWaterForIrrigation`/
`GetIrrigationDrawableUnits`，由灌溉塔 0.2Hz 节拍驱动、无新
增 Tick）：抽水顺序雨水收集器浑水 > 储水罐净水（留 5 份）>
陶罐净水 > 净水器兜底；只抽储水态（腌制/待取不抽，三态互
斥不破），完好罐留 1 份/罐饮水保留线
（`ALDIrrigation::ClayPotReserveUnits`），破损罐不留保留线
可抽干抢救、灌溉不回注破损罐；整份进灌溉塔水箱小数缓冲
守恒，抽后水位即时更新、抽干回空态。离线腌制不结算：存档只存剩余
秒数、读档恢复不补算（同陶器坊烧制口径）；腌制推进/腌成
不标脏，开腌/取货/存取水标脏。

单键分发优先级（集成方 `HandleClayPotInteractRequested`，
与 `GetStatusText` 一致）：破损且有待取/存水先抢救取走、
取空再修理（破损腌制中/空罐直接修理，修好调
`RefreshPauseState()`）> 取腌货 > 腌制中 Toast 剩余 >
存水中（身带净水且未满先存、否则取）> 空罐先腌后存。
空罐腌制优先于存水的取舍：生肉/生鱼腐败快、净水不腐，
单键先救易腐料；身带生料+盐又想存水的玩家需先腌或换一口
罐（已知单键取舍）。规划口径 `PlanCuringBatch`：份数 =
min(4, 生肉+生鱼, 盐x2)，生鱼优先装批（腐败 4.5/游戏小时
高于生肉 4.0），盐不够就少腌不浪费省盐档。

满包/满罐不吞：取腌货逐 Id 查 `CapacityFor` 后回调
`TakeReadyCured(MaxMeat, MaxFish)`，入包剩余经
`AddReadyCured` 退回；存水按 `TryDepositCleanWater` 返回
实际份数扣包（满罐返回 0）；取水查容量后回调
`TryTakeCleanWater`。⚠️ 破损抢救取水时集成方须先查容量传
准：破损拒存，入包剩余退不回罐（`TryDepositCleanWater`
破损返回 0），传容量以内的数即无此问题。

占位视觉：石座（继承 Mesh）+ 罐腹/罐肩/罐颈/罐口/双耳
常驻拼装，赭褐低饱和；木盖随状态开合（腌制/储水盖严、空
罐/待取掀开斜靠）、罐口盐霜环（腌制中显、破损暂停转暗）、
罐前水位条（储水按份数缩放）、罐口肉干条（待取显）、裂纹
条+罐腹转深褐（破损显）。ghost 走 `GetPlaceholderPartLayouts()`
同表（不含木盖/状态件，预览=敞口空罐）。

存档（v47 已集成）：`FLDClayPotSaveData`（ClayPotId/Location/
Rotation/Health/bCuring/CureRemainingSeconds/
CuringMeatPortions/CuringFishPortions/ReadyDriedMeat/
ReadyDriedFish/StoredWaterUnits），`ExportSave()`/
`ApplySave()` 已备；存档已升 v47 加
`FLDWorldSaveData.ClayPots` 数组、收集按 ClayPotId 去重、
恢复守卫版本+非空对号、建造 ImportFromSave 之后恢复。
坏档多组内容非空时 ApplySave 按腌制 > 待取 > 存水保留一组。

集成清单（已完成）：建造表加 `ClayPot` 行（造价/耐久引静态表、
PieceClass 指 `/Script/LastDawn.LDClayPot`）、ghost 分支、
拆除守卫分支（`CanDemolish`/`GetDemolishBlockReason`）、
受损/修理回调 `RefreshPauseState()`、主角射线命中分支+
`HandleClayPotInteractRequested`（优先级见上）、关卡可选
预置一口空罐 `ClayPot_Camp_01` 作教学锚点、存档升版接线。

未验项：未编译（本机无 UE 环境，引用只依赖既有头文件
LDBuildPiece/LDItemTypes/LDSaveSubsystem，仿陶器坊同组
include）；腌制时长/省盐价值/8 份储水/120 耐久均为骨架值，
待 Development APK 装 REDMI 手玩调；集成后须真机验单键
优先级与三态视觉辨识。

## 集成落点（本批已落）

- 物品：`LDItemTypes.cpp` 表尾 `Clay`/`ClayPot`；搜刮池
  `LDScavengePoint.cpp` JunkPile 行加 Clay。
- 建造：`LDBuildingComponent.cpp` 建造表尾 `Pottery` 行
  （造价/耐久引静态表、PieceClass 指
  `/Script/LastDawn.LDPottery`）、ghost 分支、拆除守卫
  分支、受损/修理回调两处 `RefreshPauseState()`。
- 主角：`LDPlayerCharacter.h/.cpp` 前置声明+处理函数声明、
  Interact 射线命中分支、`HandlePotteryInteractRequested`。
- 关卡：`create_main_level.py` `POTTERY_PLACEMENTS`
  预置一座 `Pottery_Camp_01` 于 (-850, 750) yaw=-41
  （榨油坊正北 500cm，距熏肉架约 483cm、摩托车约
  510cm、自动弩塔约 721cm，西侧加工区成组不重叠，窑口
  朝营地中心），`_place_potteries()` 幂等摆放；
  `ld_validate_camp01.py` EXPECTED 加 pottery 三项 +
  `_check_potteries`（缺失/Id 不符/只剩占位标记 FAIL）；
  `ld_generate_camp01.py` FORCE_REBUILD 保留名单加
  `LDPottery` 类与 `LD_Pottery_` label 前缀。
- 下游配方：`LDCraftingComponent.cpp` 表尾 `ClayPotStew`。

## 存档

- 字段：`FLDWorldSaveData.Potteries`
  （`TArray<FLDPotterySaveData>`，每座一条：PotteryId/
  Location/Rotation/Health/BatchState/
  BatchRemainingSeconds/ReadyClayPotCount）。
- 收集：`ULDSaveSubsystem` 全图按 PotteryId 去重
  `ExportSave()`（空窑同样入档，Id 空/重复只收第一座并
  打日志），不看版本号照常写字段。
- 恢复守卫：`LoadedSaveVersion >= 46 && !World.Potteries.IsEmpty()`
  才按 PotteryId 对号 `ApplySave`（在建造
  ImportFromSave 之后，自建件同坐标重生派生同一
  PotteryId；旧档整段跳过、不拿默认值覆盖活状态）。
- **版本号未升**：`CurrentSaveVersion` 仍为 45，本批按
  任务口径不擅自升版；集成线统一升到 46（或当期新版并
  同步改守卫数字）后恢复才生效。升版前陶器坊批状态/
  成品仓读档不恢复（保持关卡初始空窑），不损坏存档。
  离线烧制不结算，读档从原剩余秒数继续；烧制推进不标
  脏，投料/取货标脏（同玻璃工坊口径）。

## 未验项

- 未编译（本机无 UE 环境）：引用关系自洽（只依赖既有头
  文件 LDBuildPiece/LDItemTypes/LDAcidRainComponent/
  LDWeatherSystem/LDSaveSubsystem，仿玻璃工坊同组
  include），待云构建首次编译验证。
- 关卡摆放未在编辑器实跑，站位待 PIE 核对；校验脚本
  语法已 py_compile 通过，未在编辑器内跑。
- 真机未验：烧制时长/黏土掉率/陶罐炖肉省肉价值/吸引
  数值均为骨架值，待 Development APK 装 REDMI 手玩调。

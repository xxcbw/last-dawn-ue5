# 搜刮点刷新（LDLootRefreshPoint）

建筑内固定搜刮点：废墟柜子 / 超市货架 / 医院药柜 / 军用补给箱，按**档位**
（普通 / 优质 / 军用）决定冷却天数、基础掉落与稀有物概率，搜空后按**游戏日**
冷却、到期自动刷新。实现：`Source/LastDawn/World/LDLootRefreshPoint.h/.cpp`
（`ALDLootRefreshPoint`）。⚠️ 本机无 UE，未编译验证；数值均为骨架值待真机手玩调。

**已集成**（2027-01-01 集成批）：主角 Interact 射线+近距兜底分支
（TryLoot 真入包、满包留剩余、Toast 报清单/冷却）、昼夜黎明边沿
`AdvanceAllToDay`（含睡眠跳黎明）、存档 v29 `LootRefreshPoints`
按 LootPointId 对号（旧档 <29 整段跳过）、关卡脚本幂等预置 6 点
（三档四型各至少一处）+校验 FAIL+重建保留。
**地图标记已接**（2027-01-01 标记批）：小地图/大地图（内嵌同一
`ULDMinimapWidget`）已发现搜刮点补给箱标记，规则见「地图标记」节。

与既有 `ALDScavengePoint` 的分工：那边是野外散点（类型决定掉落、秒级冷却 +
黎明再生）；本类是建筑内固定点（档位决定价值、按天冷却），支撑玩家按路线
规划每日搜刮。两者可共存，关卡摆放不要同点叠放。

## 玩法口径

- 闭环：交互搜刮 → 物资逐项真入包 → **全部拿走才标记搜空**进冷却 →
  到期刷新新一批。还剩物资的点不刷新、不补满（留一件等刷新不能成最优解）。
- 冷却按游戏日（`ALDDayNightCycle::DayCount`，午夜递增）：搜空当日记
  `ReadyDay = 当日 + 冷却天数`，当前天数 `>= ReadyDay` 时刷新。例：普通点
  第 5 天搜空，`ReadyDay=6`，第 6 天（黎明批量推进或走到点前交互）刷新。
- 刷新触发两条路，任一即可、都接最好：
  1. 集成方黎明边沿调 `ALDLootRefreshPoint::AdvanceAllToDay(DayCount)`
     （注册表弱引用批量推进，地图标记可预刷新）；
  2. 玩家 `Interact/TryLoot` 前本类自查昼夜天数惰性刷新（睡眠跳时醒来
     立刻可搜，不依赖黎明钩子是否已接）。
- 无 Tick、无定时器：冷却只记目标天。无昼夜系统且无人调 `AdvanceDay`
  时不猜天数、不刷新（只警告一次）；搜空时当日未知按第 1 天起算，
  之后 `AdvanceDay` 推进到 `ReadyDay` 即刷，不留死点。

## 数值表（骨架值）

| 档位 | 冷却 | 稀有概率 | 基础表（概率 数量） |
|---|---|---|---|
| 普通 Common | 1 日 | 5% | 废铁 Scrap 100% 2–4、纤维 Fiber 80% 2–5、木材 Wood 60% 2–4、食料 Food 45% 1–2、旧世币 OldCoin 35% 2–5、绷带 Bandage 30% 1、箭矢 Ammo_Arrow 30% 3–8 |
| 优质 Quality | 2 日 | 15% | 食料 Food 100% 2–3、净水 CleanWater 85% 1–2、废铁 Scrap 80% 3–6、绷带 Bandage 75% 1–2、旧世币 OldCoin 60% 5–12、9mm Ammo_9mm 55% 6–12、木板 Plank 50% 2–4 |
| 军用 Military | 3 日 | 35% | 5.56 Ammo_556 100% 10–20、9mm Ammo_9mm 85% 8–16、绷带 Bandage 80% 2–3、12 号 Ammo_12g 70% 4–8、食料 Food 70% 2–3、旧世币 OldCoin 65% 10–25、废铁 Scrap 60% 4–8 |

类型风味行（叠加在基础表后掷，同 Id 合并）：

| 类型 Kind | 风味行 |
|---|---|
| 废墟柜子 RuinedCabinet | 纤维 Fiber 60% 1–3、草药 Herb 40% 1–2 |
| 超市货架 SupermarketShelf | 食料 Food 60% 1–2、净水 CleanWater 50% 1 |
| 医院药柜 HospitalCabinet | 绷带 Bandage 60% 1–2、抗辐射片 AntiRadPill 35% 1、消毒绷带 DisinfectantBandage 30% 1 |
| 军用补给箱 MilitaryCrate | 5.56 Ammo_556 50% 5–10、照明弹 Flare 45% 1–2 |

稀有池（稀有命中后等概率抽一行）：

| 档位 | 稀有池 |
|---|---|
| 普通 | 消毒绷带 DisinfectantBandage×1、火把 Torch×1–2、草药茶 HerbTea×1、汽油桶 GasCan×1 |
| 优质 | 汽油桶 GasCan×1、扩容弹匣 ExtendedMag×1、红点瞄具 RedDotSight×1、消毒绷带 DisinfectantBandage×2、抗感染药剂 AntiInfectionSerum×1、麻痹涂层剂 ParalyzingCoating×1、电子元件 ElectronicParts×1–2 |
| 军用 | 7.62 狙击弹 Ammo_762×5–10、消音器 Suppressor×1、4 倍镜 Scope4x×1、弹鼓 DrumMag×1、抗感染药剂 AntiInfectionSerum×1–2、土制手雷 PipeBomb×1–2、燃烧涂层剂 IncendiaryCoating×1、麻痹涂层剂 ParalyzingCoating×1、电子元件 ElectronicParts×1–2 |

全部 ItemId 已 grep 核对 `Systems/LDItemTypes.cpp` 内置默认表登记存在
（共 30 个：Ammo_12g/Ammo_556/Ammo_762/Ammo_9mm/Ammo_Arrow/
AntiInfectionSerum/AntiRadPill/Bandage/CleanWater/DisinfectantBandage/
DrumMag/ElectronicParts/ExtendedMag/Fiber/Flare/Food/GasCan/Herb/
HerbTea/IncendiaryCoating/OldCoin/ParalyzingCoating/PipeBomb/Plank/
RedDotSight/Scope4x/Scrap/Suppressor/Torch/Wood）。电子元件
`ElectronicParts` 2027-01-01 电子元件批入优质（7 选 1，单点单轮约
2.1%）/军用（9 选 1，约 3.9%）稀有池，出 1–2 件，满包剩余留点不吞。
全表没掷中时保底首个合法行，搜刮点永不空转一轮。

逐点覆盖：`CooldownDaysOverride`（0=按档位）、`RareChanceOverride`
（<0=按档位，0=不出稀有）、`LootTable` 非空覆盖「基础表+风味行」
（稀有池仍按档位掷）。推荐搭配：废墟柜子/超市货架配普通或优质，
医院药柜配优质，军用补给箱配军用；类型与档位独立配置，配错不报错。

## 接口

```cpp
// 搜刮主接口：OutTakenLoot = 本次实际入包清单；有任何一件入包返回 true
bool TryLoot(ULDInventoryComponent* Inventory, TArray<FLDItemAmount>& OutTakenLoot);
// 统一交互（主角射线分支调，签名同搜刮点/储物箱）
bool Interact(AActor* Interactor);
FText GetInteractPrompt() const;          // 「搜刮医院药柜」「…已搜空，约 2 天后刷新」
TArray<FLDItemAmount> GetRemainingLoot() const; // 预览/满包预判
bool HasLoot() const; bool IsLooted() const;
int32 GetCooldownDays() const; float GetRareChance() const;
int32 GetReadyDay() const; int32 GetRemainingCooldownDays() const;
bool AdvanceDay(int32 CurrentDay);        // 单点推进到某天，到期刷新返回 true
bool RefreshIfDue();                      // 读昼夜天数自查（TryLoot 内已调）
void ForceRefresh();                      // 调试/剧情强制刷新（整批覆盖）
static int32 AdvanceAllToDay(int32 CurrentDay); // 黎明批量推进，返回刷新点数
FLDLootRefreshSaveData ExportState() const;
void ImportState(const FLDLootRefreshSaveData& Data);
```

委托：`OnLootChanged`（物资变化）、`OnLooted(Point, CooldownDays, ReadyDay)`
（搜空进冷却，Toast 用）、`OnRefreshed(Point)`（刷新出新一批，标记用）。

## 满包不吞（硬口径）

`TryLoot` **逐项真入包**：每项调背包 `AddItem(ItemId, Count)`，只按实际
入包件数（`Count - AddItem 返回的剩余`）扣点内物资；装不下的部分原样
留在点里，`bLooted` 只在点内清空时才置位并起冷却。部分拿走只广播
`OnLootChanged`，腾包后再搜剩余（不算重复搜刮、不起冷却）；满包一件都
装不下返回 `false` 且点内不动。**不走 `GrantItems` 溢出暂存**，点本身
就是暂存（同尸体搜刮 / `ALDScavengePoint` 口径）。

为什么不用逐项 `CapacityFor` 预检再整批拿：多物品的格子/负重是累计
消耗，逐项预检会互相高估（每项都按当前空格算），真入包的返回值才是
权威。集成方只需调 `TryLoot/Interact`，不需要自己做容量判断；需要
产出清单做飘字时用 `TryLoot` 的 `OutTakenLoot`（`Interact` 不回清单，
产出走背包变化事件）。

## 存档设计（v29 已接，与犬装备合并升版）

结构 `FLDLootRefreshSaveData` 已在头文件定义（纯数据、无 UObject 引用）：

| 字段 | 说明 |
|---|---|
| `StructVersion=2` | 结构自身版本，与全局存档版本分开；字段只往尾部加，`>2` 降级读已知字段；v2 尾加 `bDiscovered`（见下） |
| `LootPointId` | 对号标记（关卡预置唯一值；留空按落点派生 `LootRefresh_<X>_<Y>`） |
| `bLooted` | 是否已搜空进冷却 |
| `RemainingLoot` | 还没拿走的物资本身（满包留剩余原样落盘，读档不重掷/不刷满，防满包+读档刷稀有） |
| `ReadyDay` | 刷新目标天（绝对 `DayCount`，权威字段；离线跨天靠存档天数本身推进） |
| `RemainingCooldownDays` | 导出当刻剩余天数快照（兜底/查档：`ReadyDay<=0` 时按读档当日+剩余重建） |
| `Tier/Kind` | 校验记录，读档以关卡配置为准不覆盖 |
| `bDiscovered` | 结构 v2 尾加：是否已发现（地图标记显隐）。**不升全局存档版**：v29 数组本就全图每点一条、每次写档全量捕获，发现状态搭同一条记录落盘；旧 v29 档（结构 v1）缺此字段反序列化为 `false`，导入时 `bLooted=true` 的点推定已发现（搜空过必然去过），未搜空的旧档点走近 60m 重新发现。审计 S3 守卫不变（仍 `LoadedSaveVersion >= 29` 整段） |

集成批接线（已按此落地 v29）：

1. `FLDWorldSaveData`（`Systems/LDSystemSaveData.h`）尾部加
   `TArray<FLDLootRefreshSaveData> LootRefreshPoints;` 并写版本注释。
2. `ULDSaveGameEx::CurrentSaveVersion` 由 28 升一版（若与其他系统同批
   只升一次），`LDSaveGameEx.h` 版本史加一行：旧档无此数组反序列化为
   空数组，恢复侧按读入版本 `< 新版` **整段跳过**、搜刮点保持关卡初始
   满物资（同 v20 搜刮点守卫口径，不重置活点）。
3. 存档收集：全图 `ALDLootRefreshPoint` 逐点 `ExportState()` 入数组；
   收集前先 `AdvanceAllToDay(当日)` 保证剩余天数快照与 `ReadyDay` 一致；
   `LootPointId` 重复时只收第一点并警告（同搜刮点口径）。
4. 读档恢复：昼夜天数恢复之后，按 `LootPointId` 对号 `ImportState()`；
   数组里有、关卡里没有的 Id 跳过并警告（关卡删点不崩）；关卡里有、
   数组里没有的点保持初始满物资。`ImportState` 不标脏、不广播。
5. 新游戏：不恢复即可（关卡初始满物资）；若同会话重开新局且点位已搜空，
   集成方对全图点调 `ForceRefresh()` 或重载关卡，二选一写死一种。

`ImportState` 已处理：剩余物资清洗（合并同 Id、丢 `<=0` 与未登记 Id）、
搜空且 `ReadyDay` 已到期立即刷新、冷却信息全无直接刷新不留死点、
`bLooted` 与物资并存时物资优先（防吞物）。

## 集成点清单（已接，口径记录）

1. **主角交互**：`ALDPlayerCharacter::Interact` 射线分支加
   `Cast<ALDLootRefreshPoint>` → `Interact(this)`；返回 `false` 时按
   `HasLoot()` 区分 Toast「背包已满」/ 提示文案 `GetInteractPrompt()`。
   战斗按钮常驻、物品栏布局不受影响（本类不碰 HUD）。
2. **黎明推进**：昼夜黎明边沿 / `StartDawnDay` 处调
   `AdvanceAllToDay(DayCount)`（不接也能靠交互惰性刷新，只是地图
   标记不预刷新）。
3. **存档**：v29 已接（见上节）。
4. **关卡摆放**：逐点填 `LootPointId/Tier/Kind`，校验 Id 全图唯一；
   建议命名 `LootRefresh_<区域>_<序号>`。摆放密度骨架建议：营地周边
   普通点为主、医院/超市优质点、军事区军用点，军用点离营地远、
   周边配感染者守点（数值待真机手玩调）。
5. **地图标记**（已接）：见下节。

## 地图标记（小地图/大地图同一套）

实现：`ULDMinimapWidget` 现有标记缓存（大地图内嵌同一控件同享，
不另画一份），数据源 `ALDLootRefreshPoint::GetAllPoints()` 注册表
（同路牌 `GetAllSigns` 口径，不遍历全场）。

- **发现口径**：未发现不画、不剧透点位（同未解锁路牌不画）。发现
  判定两条：①小地图标记刷新（既有 ≤2Hz 节流）顺带查玩家位姿，
  走近点位 `DiscoveryRadiusCm`（默认 6000cm=60m，与占位视觉裁剪
  同量级）内即 `MarkDiscovered()`；②`Interact` 过（满包/冷却中
  没搜成也算亲眼见过）。发现单向不回退，首次发现标脏存档 +
  广播 `OnDiscovered`（Toast/图鉴可听，当前未接 Toast），读档
  恢复不广播不标脏。发现状态存档见上节 `bDiscovered`（结构 v2，
  不升全局版）。
- **标记样式**：补给箱形（箱体方框 + 箱盖横线，与据点方框带叉/勾、
  路牌形、菱形都不同，不只靠颜色）。可搜刮**亮显 + 内芯小方框**，
  按档位分色：普通灰白 / 优质赭黄 / 军用锈红（压饱和末世色，
  与药柜灰白漆/路牌赭黄/据点锈红同族，形状区分）。冷却中**同色
  压暗暗显**（RGB×0.45、alpha 0.55）不消失——玩家靠暗标记规划
  明日路线，消失反而记不住点位；到期刷新下一拍（≤0.5s）转亮。
- **刷新频率**：无新 Tick/定时器，搭小地图既有 ≤2Hz 标记节流
  （`MarkerRefreshInterval=0.5s`）；已发现点入缓存前先
  `RefreshIfDue()`，黎明 `AdvanceAllToDay` 已接时为无操作，未接/
  睡眠跳时标记到期也转亮不滞后。`NativePaint` 只读缓存。
- **数量上限**：`ULDMinimapWidget::MaxLootMarkers=24` 封顶防刷屏，
  超限按距玩家近保留（关卡预置 6 点远未触顶；填 0 不画搜刮点）。
- **远处标记**：与现有标记同一钳边规则——超出地图覆盖范围沿方向
  钳到圆框内边缘并缩小一号，保留方位提示，不裁掉。

## 手机架构

无 Tick、无定时器、零常驻开销；占位视觉 6 个基础形件、无碰撞（HitBox
只挡 Visibility + Pawn 防穿模）、无阴影、`CullDistanceCm=6000` 距离
裁剪，灰黄低饱和末世色染色、搜空后柜门/箱盖掀开（货架物资块消失）。
正式网格批次可换软引用网格，数值/交互/存档口径不变。默认均衡档
（约 1920×864~2218×1024 动态、目标 60 帧不烫）下本类负载可忽略；
极致档无额外开关（无 Lumen/Nanite 依赖）。

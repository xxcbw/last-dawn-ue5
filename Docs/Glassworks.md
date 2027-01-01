# 玻璃工坊（ALDGlassworks）

营地加工设施：石头熔制吹成玻璃罐。代码
`Source/LastDawn/World/LDGlassworks.h/.cpp`，口径与土窑
（`LDKiln`）一致：不开 Tick、5 秒一拍定时器（仅烧制中跑表）、
本类不直接碰背包（交互广播委托、集成方扣包/入包后回调）、
满仓不吞料、满包取货不吞成品、破损停工、拆除守卫、占位拼装
非白膜、ghost 共用布局表。天气口径与土窑不同：**普通雨半速、
酸雨暂停**（土窑是雨天/酸雨都暂停）。

⚠️ 未编译验证（本机无 UE 环境），数值均为骨架值待真机手玩调。
**主线集成已完成（存档 v44 批）**：玻璃罐 GlassJar 登记
（Resource/堆叠 20/0.4kg）+图标真生成（默认表图标 87 件三处
清单同步）、建造表 Glassworks 行+拆除守卫+ghost、主角交互
分发（破损修理>取罐>开炉石头 3+木炭 1 双料原子扣失败全
退）、光源吸引加玻璃工坊扫描列（取 max 不叠加）、天气自查
不注入、存档 v44 `WorldData.Glassworks` 按 GlassworksId 对
号旧档<44 整段跳过、关卡预置 Glassworks_Camp_01（土窑西侧
(-850,-250)）+校验 FAIL+重建保留。下列清单为集成依据存档。

## 定位与配方

- 投料：石头 `Stone` x3（物品表已有，实查
  `Systems/LDItemTypes.cpp`）+ 木炭 `Charcoal` x1（物品表
  已有，土窑产出）作高温燃料。
- 产出：玻璃罐 `GlassJar` x2（**已登记** Resource/堆叠 20/0.4kg，本类只
  引用 `FName("GlassJar")`；登记前开炉产出入包会因无定义被
  拒，集成时先登记物品再开玩法）。
- 单炉一批：烧制中不可加料续批、不可中途取料/退料。
- 玻璃罐下游用途（腌制/储水/灯罩等）由主线规划，本类只
  负责产出，不预设配方。

## 玩法与数值表

| 项 | 值 | 说明 |
|---|---|---|
| 建造造价 `BuildCosts()` | 石头 Stone x10 + 废铁 Scrap x4 | 石砌熔炉膛 + 废铁吹管架/炉门（Scrap 实查物品表存在） |
| 耐久 `SuggestedMaxHealth` | 320 | 石砌件，与土窑 300 同档略高 |
| 破损线 `BrokenHealthFraction` | 0.3（耐久 <= 96） | 破损不能开炉、烧制暂停，修理走建造组件；取罐照常 |
| 每批投料 | 石头 x3 + 木炭 x1 | 开炉时集成方原子扣除两样 |
| 每批产出 `GlassJarsPerBatch` | 玻璃罐 x2 | 入成品仓待取 |
| 烧制时长 `FiringSeconds` | 600 秒 | 一天 20 分钟口径约半个昼夜 |
| 成品仓 `ReadyCapacity` | 12 件（= 六批） | 仓余量 < 2 时不许开炉，先取罐腾仓（满仓不吞料） |
| 检查间隔 `CheckIntervalSeconds` | 5 秒（0.2Hz） | 仅烧制中跑表，空炉零轮询 |
| 普通雨 `RainSpeedFactor` | 半速（0.5） | 炉温被雨压，进度照走一半 |
| 酸雨 | 暂停烧制 | 进度保留、不吞料，酸雨停自动继续（仍下普通雨则半速） |
| 炉火光源 | 点光源 600 / 半径 650cm / 无阴影 | 仅烧制中 + 玩家 60m 内才显 |
| 夜间吸引 `AttractionBonus` | 0.18（满额 200cm、外沿 750cm） | 介于土窑 0.15 与篝火 0.30 之间 |
| 交互距离 `InteractRange` | 350cm | 与主角/土窑对齐 |

交互优先级（集成方分发，与 `GetStatusText` 一致）：
破损修理 > 取罐 > 烧制中（Toast 剩余/半速/酸雨暂停）> 开炉。
取罐烧制中/破损时也可取；开炉雨天/酸雨可开（开后半速/暂停
等天气过去）。

占位视觉：石基座（继承 Mesh）+ 两层收分熔炉膛 + 后置烟囱 +
吹管架（双立柱+横杆+两根斜靠吹管）常驻拼装，灰黄/锈褐低
饱和末世色；炉口黑洞面常驻，熔体光（emissive 橙黄、酸雨/
破损暂停转暗红）、三块烟件、灰绿玻璃罐堆随状态显隐。ghost
实形走 `GetPlaceholderPartLayouts()` 同表（不含炉口/熔体/
烟件/罐堆，空炉预览与实放一致）。

## 接口一览（集成方调用）

- `Interact(Interactor)`：距离校验后广播
  `OnGlassworksInteractRequested`，无监听返回 false（不做
  免费兜底）。
- `CanStartBatch(OutReason)`：开炉预检 + 中文原因（不查背包
  石头/木炭数）。
- `StartBatch(Interactor)`：集成方扣石头 x3 + 木炭 x1 后
  回调；返回 false 时两样全部退回。
- `TakeGlassJars(Count, Interactor)`：传
  `CapacityFor(GlassJar)` 结果，返回实际取出数后集成方
  `AddItem(GlassJar, 返回值)`；满包传 0 不吞成品。入包仍有
  剩余经 `AddReadyGlassJars(剩余)` 退回成品仓。
- 状态查询：`GetBatchState/IsFiring/GetBatchRemainingSeconds/
  GetBatchProgress01/GetReadyGlassJarCount/GetFreeReadyCapacity/
  IsBroken/IsRainSlowed/IsAcidRainPaused/IsPaused/GetSpeedFactor/
  GetStatusText/GetInteractPrompt`。
- 炉火夜间吸引：`IsFiring()`（烧制中含雨天半速与酸雨/破损
  暂停——炉火未熄、吸引照常）、`GetAttractionBonus()`（原始
  加成上限，烧制中 0.18、空炉 0）、
  `GetLightAttractionBonusAt(Location)`（同土窑同名接口，
  按距离衰减）。
- `CanDemolish()/GetDemolishBlockReason()`：烧制中或有待取
  罐拒拆（非空拒拆）。
- `RefreshPauseState()`：修理/耐久变化后即时对齐暂停
  （不调也行，每拍现查）。
- `SimulateSeconds(Seconds, bIgnorePauses)`：离线结算/调试/
  自动化验证（false 时按当前天气半速/暂停）。
- 委托：`OnGlassworksInteractRequested / OnBatchStarted /
  OnBatchFinished / OnGlassJarsTaken / OnPausedChanged /
  OnGlassworksStateChanged`（暂停委托只报酸雨/破损暂停翻转，
  普通雨半速不触发）。
- 存档：`ExportSave()/ApplySave(FLDGlassworksSaveData)`，
  结构定义在头文件，**已接入存档 v44**（见集成清单第 6 项）。

## 集成清单（v44 已按此接通）

1. **物品表登记 `GlassJar`**：新物品「玻璃罐」。建议属性：
   分类 Resource、堆叠 20、重量 0.4kg、描述写清用途（待主线
   定下游）；图标 `T_Icon_GlassJar` 需生成并同步图标清单。
   登记前不要开放开炉玩法（产出入包会被拒）。
2. **建造表**：加 `Glassworks` 行，造价引用
   `ALDGlassworks::BuildCosts()`（Stone x10 + Scrap x4）、
   耐久 `ALDGlassworks::SuggestedMaxHealth`（320）、
   `PieceClass` 显式指 `ALDGlassworks` C++ 路径；拆除守卫查
   `CanDemolish()` + `GetDemolishBlockReason()`；ghost 实形
   走 `GetPlaceholderPartLayouts()`。
3. **主角交互分发**：`Interact` 射线命中玻璃工坊时先绑
   `OnGlassworksInteractRequested` 再调
   `Glassworks->Interact`，按修理（建造组件
   `RepairPiece/RepairActorPiece`）> 取罐（`CapacityFor` 后
   `TakeGlassJars` 再 `AddItem`）> 开炉
   （`CountItem(Stone) >= 3 && CountItem(Charcoal) >= 1` 时
   `RemoveItem` 原子扣除两样后 `StartBatch`，失败全部退回）
   分发；背包接口 `CountItem/RemoveItem/AddItem/CapacityFor`
   已由土窑集成核实存在于 `ULDInventoryComponent`。
4. **状态委托绑定**：照土窑 `BindKilnDelegates` 同法绑
   `OnBatchFinished/OnGlassJarsTaken/OnGlassworksStateChanged`
   做 Toast/UI 刷新（烧制小数进度不广播）。
5. **光源吸引**：`ULDLightAttractionComponent` 照土窑同法加
   一列玻璃工坊扫描（弱引用缓存 + 位移门重扫），每座调
   `GetLightAttractionBonusAt(玩家位置)`（或先查 `IsFiring()`
   + `GetAttractionBonus()` 自行衰减），与篝火/土窑/烛台/
   手电取 max 不叠加。雨天半速与酸雨/破损暂停期间加成照常
   （炉火未熄，本类已写死口径）。
6. **存档升版**：`FLDWorldSaveData` 加
   `TArray<FLDGlassworksSaveData> Glassworks` 并按当期版本
   升版；收集侧全图按 `GlassworksId` 去重 `ExportSave`
   （空炉也入档），恢复侧仅当读入版本含本数组且非空才按
   `GlassworksId` 对号 `ApplySave`（旧档整段跳过），恢复在
   建造组件 `ImportFromSave` 之后。离线烧制不结算（存剩余
   秒数）。
7. **关卡预置建议**：营地预置 1 座
   `GlassworksId = Glassworks_Camp_01`，摆在土窑旁成加工区
   （炉口朝营地内侧 +X 对玩家动线）；开局空炉、成品仓空。
   不要预置烧制中状态。野外废弃工坊可作探索点预置破损炉
   （耐久压到破损线下、成品仓留 2~4 玻璃罐当拾取奖励，
   取罐破损时可取、开炉须先修）。

## 手机架构口径

不开 Tick；烧制中 0.2Hz 定时器、空炉零轮询；数值远距照常
推进，距离裁剪只裁光源/烟件（60m）；一盏无阴影点光源（仅
烧制时），极致档也不开阴影；占位拼装为程序化 Cube 染色、
无粒子、无动态材质每拍新建（MID 缓存复用）；静默降级不
弹窗。默认均衡档新增负载可忽略；烧制 600 秒为游戏秒、与
画质档无关，三档数值一致。

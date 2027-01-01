# 土窑烧炭（ALDKiln）

营地加工设施：木材闷烧成木炭。代码 `Source/LastDawn/World/LDKiln.h/.cpp`，
口径与鞣皮架（`LDTanningRack`）/烛台（`LDCandleStand`）一致：不开 Tick、
5 秒一拍定时器（仅闷烧中跑表）、本类不直接碰背包（交互广播委托、集成方
扣包/入包后回调）、取货满包不吞、雨天暂停、破损停工、拆除守卫、占位拼装
非白膜、ghost 共用布局表。

⚠️ 未编译验证（本机无 UE 环境），数值均为骨架值待真机手玩调。

## 定位：木炭的用途

木炭 `Charcoal`（新物品，主线登记物品表，本类只引用 Id）两条用途线：

1. **高效燃料**：篝火现行口径 1 木材续 120 秒（`LDCampfire::Interact`）。
   建议木炭 1 件续篝火 **240 秒**（木材两倍）。一批 6 木材直接添篝火
   = 720 秒燃料；烧成 4 木炭 = 960 秒，净增约 1/3，代价是闷烧 600 秒
   等待 + 怕雨 + 夜间窑火招眼。不是白赚，是把「白天砍的木头」加工成
   「夜里更耐烧的燃料」，长夜/寒潮前备炭。
2. **净水滤料**：净水器现行滤芯用纤维（2 纤维换满 20 次，见
   `LDWaterPurifier.h`，当时因物品表无木炭类物品才用纤维）。木炭登记后
   建议给净水器加一条炭滤芯路径：**1 木炭补 10 次滤芯耐久**（或
   2 木炭换满 20 次），与纤维换芯并存二选一——纤维便宜随处可采，
   木炭要烧窑但补得快/量大。集成方式见下清单第 5 项；
   **2027-01-01 后续集成批已做（实际落地 2 木炭换木炭滤芯
   40 次/20 秒每份，优于纤维 20 次/30 秒，见
   Docs/CharcoalFilter.md），与纤维换芯并存、换芯优先木炭。**

不做：木炭不可直接食用/不可当武器材料（除非主线另有配方规划）；
不做随身烧炭，土窑是营地设施。

## 玩法与数值表

单批制：一窑同时只闷一批，闷烧中不可加柴续批、不可中途取料/退料。

| 项 | 值 | 说明 |
|---|---|---|
| 建造造价 `BuildCosts()` | 石头 Stone x12 + 木材 Wood x4 | 石砌窑体 + 木窑门支架 |
| 耐久 `SuggestedMaxHealth` | 300 | 石砌件，高于木架设施（鞣皮架 160） |
| 破损线 `BrokenHealthFraction` | 0.3（耐久 <= 90） | 破损不能开窑、闷烧暂停，修理走建造组件 |
| 每批投料 `WoodPerBatch` | 木材 x6 | 开窑时集成方原子扣除 |
| 每批产出 `CharcoalPerBatch` | 木炭 x4 | 入成品仓待取 |
| 闷烧时长 `SmolderSeconds` | 600 秒 | 一天 20 分钟口径约半个昼夜 |
| 成品仓 `ReadyCapacity` | 12 件（= 三批） | 仓余量不足装下一批时不许开窑，先取炭 |
| 检查间隔 `CheckIntervalSeconds` | 5 秒（0.2Hz） | 仅闷烧中跑表，空窑零轮询 |
| 雨天/酸雨 | 暂停闷烧 | 与鞣皮架一致：进度保留、雨停自动继续 |
| 窑火光源 | 点光源 520 / 半径 600cm / 无阴影 | 闷烧中 + 玩家 60m 内才显 |
| 夜间吸引 `AttractionBonus` | 0.15（满额 200cm、外沿 700cm） | 介于烛台 0.10 与篝火 0.30 之间 |
| 交互距离 `InteractRange` | 350cm | 与主角/鞣皮架对齐 |

交互优先级（集成方分发，与 `GetStatusText` 一致）：
破损修理 > 取炭 > 闷烧中（Toast 剩余时间）> 开窑。
取炭闷烧中/破损时也可取；开窑雨天可开（开后暂停等雨停）。

## 接口一览（集成方调用）

- `Interact(Interactor)`：距离校验后广播 `OnKilnInteractRequested`，
  无监听返回 false（不做免费兜底）。
- `CanStartBatch(OutReason)`：开窑预检 + 中文原因（不查背包木材数）。
- `StartBatch(Interactor)`：集成方扣 6 木材后回调；返回 false 时退回木材。
- `TakeCharcoal(Count, Interactor)`：传 `CapacityFor(Charcoal)` 结果，
  返回实际取出数后集成方 `AddItem(Charcoal, 返回值)`；满包传 0 不吞货。
  入包仍有剩余经 `AddReadyCharcoal(剩余)` 退回成品仓。
- 状态查询：`GetBatchState/IsSmoldering/GetBatchRemainingSeconds/
  GetBatchProgress01/GetReadyCharcoalCount/GetFreeReadyCapacity/
  IsBroken/IsWeatherPaused/IsPaused/GetStatusText/GetInteractPrompt`。
- `GetLightAttractionBonusAt(Location)`：光源吸引组件集成用（见下）。
- `CanDemolish()/GetDemolishBlockReason()`：闷烧中或有待取炭拒拆。
- `RefreshPauseState()`：修理/耐久变化后即时对齐暂停（不调也行，每拍现查）。
- `SimulateSeconds(Seconds, bIgnorePauses)`：离线结算/调试/自动化验证。
- 委托：`OnKilnInteractRequested / OnBatchStarted / OnBatchFinished /
  OnCharcoalTaken / OnPausedChanged / OnKilnStateChanged`
  （主线 `BindKilnDelegates` 绑后三个做 Toast/UI 刷新，闷烧小数进度不广播）。
- 存档：`ExportSave()/ApplySave(FLDKilnSave)`，已接入 v41 Kilns（见下）。

## 集成清单（2027-01-01 已集成，第 5 项净水器炭滤芯后续批已补）

> 集成结果：建造表 Kiln 行、Charcoal 物品+图标（图标总数
> 87 件）、主角分发（破损修理>取炭满包不吞>开窑扣 6 木失
> 败退回）、篝火优先扣木炭续 240 秒、光源吸引土窑列
> （max 不叠加）、存档 v41 Kilns、营地预置 Kiln_Camp_01
> （篝火西南侧 (-450,-480) 空窑）均已接通。**净水器炭滤
> 芯已于后续集成批接通（见第 5 项与 Docs/CharcoalFilter.md）**；
> 木炭物品描述已补净水用途。未编译、无 APK、真机未验。

1. **建造表** ✅：加 `Kiln` 行，造价引用 `ALDKiln::BuildCosts()`（Stone x12 +
   Wood x4）、耐久 `ALDKiln::SuggestedMaxHealth`（300）、`PieceClass`
   显式指 `ALDKiln` C++ 路径；拆除守卫查 `CanDemolish()` +
   `GetDemolishBlockReason()`；ghost 实形走 `GetPlaceholderPartLayouts()`。
2. **物品表** ✅：登记 `Charcoal`（木炭）。建议属性：分类 Resource、
   堆叠 50、重量 0.3kg（比木材 0.5 轻、比纤维 0.1 重）、描述写清
   「高效燃料：1 件续篝火约 240 秒；也可作净水滤料」；图标
   `T_Icon_Charcoal` 需生成并同步图标清单（登记前土窑产出入包会因
   无定义被拒，先登记物品再开窑玩法）。
3. **主角交互分发** ✅：`Interact` 射线命中土窑时先绑
   `OnKilnInteractRequested` 再调 `Kiln->Interact`，按修理（建造组件
   `RepairPiece/RepairActorPiece`）> 取炭（`CapacityFor` 后
   `TakeCharcoal` 再 `AddItem`）> 开窑（`CountItem(Wood) >= 6` 时
   `RemoveItem(Wood, 6)` 后 `StartBatch`，失败退回）分发；
   背包接口均已核实存在于 `ULDInventoryComponent`
   （`CountItem/RemoveItem/AddItem/CapacityFor`）。
4. **篝火接木炭** ✅：`ALDCampfire::Interact` 现行只认木材（1 木 = 120 秒）。
   建议添柴分发改为：背包有木炭优先扣 1 木炭续 240 秒，无木炭再扣
   木材；或长按/次级入口选燃料。`AddFuel(Seconds)` 接口现成，只改
   扣料分支与 `GetInteractPrompt` 文案。注意燃料上限 `MaxFuelSeconds`
   600 秒：240 秒一添容易顶满，顶满不扣料的现有守卫保留。
5. **净水器接木炭** ✅ 后续批已做：`ALDWaterPurifier` 双滤芯
   （纤维 2 件/20 次/30 秒每份，木炭 2 件/40 次/20 秒每份），
   主角换芯分发优先木炭、不足退纤维、都不足 Toast 明说；
   存档 FilterKind 字段默认 0=纤维旧档兼容。详见
   Docs/CharcoalFilter.md。
6. **光源吸引** ✅：`ULDLightAttractionComponent` 照烛台同法加一列土窑
   扫描（弱引用缓存 + 位移门重扫），每座调
   `GetLightAttractionBonusAt(玩家位置)`，与篝火/烛台/手电取 max
   不叠加。雨天暂停期间加成照常（窑火未熄，本类已写死口径）。
7. **存档升版（预计 v41）** ✅：`FLDWorldSaveData` 加
   `TArray<FLDKilnSave> Kilns`；收集侧全图按 `KilnId` 去重
   `ExportSave`（空窑也入档），恢复侧仅当读入版本含本数组且非空才按
   `KilnId` 对号 `ApplySave`（旧档整段跳过），恢复在建造组件
   `ImportFromSave` 之后。离线闷烧不结算（存剩余秒数）。
8. **关卡预置建议** ✅：营地预置 1 座 `KilnId = Kiln_Camp_01`，摆在篝火
   旁但不挡安全区中心（窑口朝营地内侧 +X 对玩家动线）；开局空窑、
   成品仓空，让玩家自己砍木开第一窑。不要预置闷烧中状态（读档/开局
   语义不清）。野外废弃土窑可作探索点预置破损窑（耐久压到破损线下、
   成品仓留 2~4 木炭当拾取奖励，取炭破损时可取、开窑须先修）。

## 手机架构口径

不开 Tick；闷烧中 0.2Hz 定时器、空窑零轮询；数值远距照常推进，
距离裁剪只裁光源/烟件（60m）；一盏无阴影点光源（闷烧时），
极致档也不开阴影；占位拼装为程序化 Cube 染色、无粒子、无动态
材质每拍新建（MID 缓存复用）；静默降级不弹窗。默认均衡档新增
负载可忽略；闷烧 600 秒为游戏秒、与画质档无关，三档数值一致。

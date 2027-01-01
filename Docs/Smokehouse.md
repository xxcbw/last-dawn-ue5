# 熏肉架（生肉/生鱼 → 熏肉：保鲜链的「快而贵」一档）

> 状态（2027-01-01）：**已集成**——建造表 Smokehouse 行、
> SmokedMeat 物品+图标（图标总数 87 件）+腐败登记
> 0.05/游戏小时、主角分发（破损修理>取熏肉满包不吞>缺柴
> 投柴>挂肉先鱼后肉>备柴）、存档 v41 Smokehouses、夜间
> 烟火吸引、营地预置 Smokehouse_Camp_01（篝火西北侧
> (-450,480) 空架无柴）均已接通，见 §5 勾选；
> **未编译、无 APK、真机未验**（本机无 UE 环境）。数值均为骨架值，
> 待真机手玩调。关卡预置架（§5.6 可选）未摆，玩家自建不依赖此步。

## 1. 玩法闭环

打猎/钓鱼得生食 → 熏肉架挂肉投柴 → 冒烟熏制 → 取熏肉：

1. 在建造面板造「熏肉架」（建议造价：石头 Stone x6 + 木板
   Plank x6 + 废铁 Scrap x2，耐久 200，见 §5；建造表已登记）。
2. 走近熏肉架按交互键挂肉：**生肉 RawMeat / 生鱼 RawFish →
   熏肉 SmokedMeat**，1:1 转化（生鱼熏后亦归熏肉一件，不另设
   熏鱼）。6 个挂位**并行**熏制，满架拒挂、不吞料；挂肉 API
   `TryLoadItem(InputItemId, Interactor)` 只认两种原料 Id，返回
   false 时集成方退回已扣原料。
3. 投木材 Wood 作熏料（仓上限 6 根，`AddFuelWood(Count,
   Interactor)` 返回实际加入数、集成方按返回值扣包）。每份
   **50 秒**熏成（一天 20 分钟口径约 1 游戏小时；6 份并行满架
   约 50 秒全成）。成品进成品仓（上限 12 件 = 两满架产出）；
   成品仓满时熏成的份暂留挂位占位，取走成品后自动入仓，
   不溢出不吞料。
4. **熏料烧完暂停**：进度与挂肉保留不毁料，补柴自动继续；
   空架/全熏成自动停烧保柴，不白烧。未动过的整根木材可
   `RemoveFuelWood` 取回（部分烧过的当前根取不回，同烛台口径）。
5. **雨天半速不暂停**：普通雨或酸雨熏制速率 x0.5（柴潮烟弱），
   但木材仍按正常速率烧——雨天熏一份实际约 100 秒、费柴一倍。
   投料/取货雨天照常。沙尘暴/雾不影响。
6. **破损停工**：耐久 ≤ 30%（破损线同鞣皮架/烛台）暂停熏制且
   停烧，进度/挂肉/熏料全保留；修理回破损线以上自动恢复
   （`RepairSmokehouse(Amount)` 回耐久，或建造组件修理后调
   `RefreshPauseState()`）。挂肉/投柴/取货破损时照常。
7. 有成品时交互键优先取货；满包/超重取 0 件、成品留架不吞
   （`TakeSmokedMeat(Count, Interactor)` 只按请求数扣减，集成方
   传背包 `CapacityFor(SmokedMeat)` 结果，满包传 0）。挂肉或
   成品待取时拒绝拆除（`CanDemolish()` / `GetDemolishBlockReason()`，
   先取空再拆；只剩熏料时可拆但熏料随架消失，拆除前应提示
   先取回整根木材）。

单一交互键优先级：破损修理 > 取货 > 架上有肉缺柴时投柴 >
挂肉 > 备柴（与 `GetStatusText()` 文案一致，委托注释有分发细则）。

**夜间风险**：熏制中冒烟有火光与肉香，夜间引怪加成建议
+0.20（见 §4 集成点）——赶在夜袭前熏完一批是收益，入夜还
冒烟是代价，玩家自己掂量。

## 2. 熏肉数值（已登记：Consumable/堆叠20/0.25kg/饱食55，腐败 0.05/游戏小时）

`SmokedMeat` 为新物品，由主线在物品表登记（`LDItemTypes.cpp`
DefaultDefs 末尾追加，不重排、不因物品行升存档版本），本类只
引用 `FName("SmokedMeat")`。建议行：

| 项 | 熏肉 SmokedMeat（建议） | 对照 |
|---|---|---|
| 类别/堆叠 | Consumable / 20 | 肉干/鱼干同为 Consumable / 20 |
| 负重 | 0.25kg | 生肉 0.4 / 肉干 0.2，熏制去水但带脂，居中 |
| 饱食 | 55 | 肉干 40 / 鱼干 36 / 烤鱼 55；熏肉是加工精品，饱食对齐烤食档 |
| 回血/解渴 | 0 / 0（不回血不解渴） | 同肉干/鱼干，配水吃 |
| 品质 | Common（或 Uncommon） | 加工品可略抬稀缺度，二选一主线定 |
| 腐败 | **0.05/游戏小时**（干粮档下限） | 见下 |
| 图标 | `T_Icon_SmokedMeat.png`（待图标脚本新增） | 深红褐熏肉块挂绳，灰黄低饱和 |
| 描述建议 | 「熏肉架上慢熏的肉。烟火气足、耐放，远行口粮；夜间熏制当心引来感染者。」 | |

腐败口径：`Docs/FoodSpoilage.md` 干粮档为 0.05~0.1/游戏小时；
肉干/鱼干取上限 0.1（约 31 天入腐败档），熏肉取下限 **0.05**
（新鲜度 100 → 腐败档 25 约 1500 游戏小时，约 62 天），是全
食物链保质期最长的一件——这是烧柴+引怪换来的核心收益。
⚠️ 登记前熏肉按未登记消耗品口径不腐（速率 0），集成时须在
`ULDFoodSpoilageComponent::DefaultTable` 登记 0.05（非生食，
`bRaw=false`），不要据此宣称已接腐败。

## 3. 与晾晒架 / 地窖保鲜的分工

三条保鲜线各占一档，不互相替代：

| | 晾晒架（已有） | 熏肉架（本线） | 地窖（已有） |
|---|---|---|---|
| 做法 | 挂生肉/生鱼风干 | 挂生肉/生鱼烧柴熏 | 生食原样存入慢腐 |
| 速度 | 600 秒/件（约半个昼夜） | **50 秒/份（约 1 游戏小时）** | 即时存取，无转化 |
| 消耗 | 无（免费） | 木材（1 根烧 100 秒） | 无（但造价高） |
| 成品保质 | 肉干/鱼干 0.1/游戏小时（约 31 天） | **熏肉 0.05/游戏小时（约 62 天）** | 原食物速率 x0.15~0.35（生肉冬季约 5.2 天） |
| 成品饱食 | 40 / 36 | 55 | 原食物不变（生食仍有生食风险） |
| 雨天 | 暂停 | 半速（柴照烧） | 不受影响 |
| 风险 | 无 | **夜间烟火引怪 +0.20** | 无 |
| 造价/耐久 | 木板4+纤维4 / 120 | 石头6+木板6+废铁2 / 200 | 木板10+废铁4+纤维6 / 300 |
| 定位 | 日常免费保鲜，挂上等半天 | 猎获丰盛时快速转化、备远行口粮，付柴与风险 | 仓储慢腐，囤生食/食料 |

一句话分工：**晾晒省柴慢、地窖囤货、熏肉快而贵**。生食
（腐败 4.0~4.5/游戏小时）不处理约 19 游戏小时入腐败档，
三条线分别用时间、仓储、木材+风险换保质期。

## 4. 数值表（骨架值）

| 项 | 数值 | 说明 |
|---|---|---|
| 挂位 | 6 份并行 | 同晾晒架/鞣皮架 |
| 熏制时长 | 50 秒/份 | 约 1 游戏小时；满架并行约 50 秒全成 |
| 雨天速率 | x0.5 | 实际约 100 秒/份，木材照常烧 |
| 熏料 | Wood，仓上限 6 根 | 每根烧 100 秒 = 两满架；满仓连熏约 600 秒 |
| 熏料摊销 | 满架每份约 0.17 根；单挂一份烧 50 秒 | 攒满一架再点火最划算（刻意批量激励） |
| 成品仓 | 12 件 | 满仓熏成份暂留挂位 |
| 耐久 | 200 | 石木重件；破损线 ≤30%（60）停工停烧 |
| 造价 | Stone x6 + Plank x6 + Scrap x2 | `BuildCosts()` 静态表 |
| 交互距离 | 350cm | 与主角 InteractRange、晾晒架对齐 |
| 余烬光源 | 强度 500 / 半径 700cm / 无阴影 | 熏制中+玩家 6000cm 内才显 |
| 夜间吸引 | 上限 +0.20，满额 300cm / 外半径 1400cm | 介于烛台 0.10 与篝火 0.30；烟香飘远故外半径大 |
| 定时器 | 5 秒一拍（0.2Hz），首拍错峰 | 仅有未熏成挂肉时跑表，空架零轮询；不开 Tick |

手机架构口径：Mobile Forward + Vulkan 下本设施新增负载为
一盏无阴影点光源（熏制中+近距才显）+ 约 18 个无阴影占位
拼装件；数值远距照常推进、视觉距离裁剪（6000cm）；无粒子
烟雾（正式烟效蓝图按 `OnSmokingChanged` 做）；默认均衡档
（约 1920x864~2218x1024 动态）与极致档（原生 2772x1280）
表现一致，挂肉显隐两档都可见（不挂极致档专属细节层）。

## 5. 集成清单（2027-01-01 已全部完成）

1. **物品表** ✅：`LDItemTypes.cpp` 追加 `SmokedMeat` 行（§2 建议
   属性）+ 图标脚本新增 `T_Icon_SmokedMeat.png`（默认表图标
   件数同步）。⚠️ 顺序：物品行须先于交互分发上线，否则取货
   `AddItem(SmokedMeat)` 被物品表拒、熏肉卡在成品仓。
2. **腐败表** ✅：`ULDFoodSpoilageComponent::DefaultTable` 登记
   `SmokedMeat` 0.05/游戏小时、非生食（§2）。
3. **建造表** ✅：构件表加 `Smokehouse` 行，造价引用
   `ALDSmokehouse::BuildCosts()`（Stone6+Plank6+Scrap2）、耐久
   `SuggestedMaxHealth` 200、PieceClass 显式指
   `/Script/LastDawn.LDSmokehouse`；ghost 实形走
   `GetPlaceholderPartLayouts()`；拆除守卫查 `CanDemolish()`、
   拒绝文案用 `GetDemolishBlockReason()`（只剩熏料可拆时
   另提示熏料随架消失）。
4. **主角交互分发** ✅：`BindSmokehouseDelegates` 绑
   `OnSmokehouseInteractRequested`（及状态变化委托
   `OnSmokehouseStateChanged` 刷提示），按委托注释优先级分发：
   破损修理 > 取货（`CapacityFor(SmokedMeat)` 后
   `TakeSmokedMeat`，满包传 0）> 缺柴投柴（`AddFuelWood`
   按返回值扣 Wood）> 挂肉（扣 1 件生肉/生鱼后 `TryLoadItem`，
   失败退回；建议先挂生鱼）> 备柴。反馈 Toast Normal 不弹窗；
   战斗按钮常驻、物品栏布局不受影响。
5. **存档升版（预计 v41）** ✅：`FLDWorldSaveData` 加
   `TArray<FLDSmokehouseSave>`；收集侧全图按 `SmokehouseId`
   去重 `ExportSave`（空架同样入档），恢复侧仅当
   `LoadedSaveVersion >= 41`（或集成时定的版本）且数组非空
   才按 Id 对号 `ApplySave`，旧档整段跳过；恢复在建造组件
   `ImportFromSave` 之后。若与其它新系统同批集成，版本号
   以主线当期为准、头文件注释同步改。
6. **关卡预置（可选）** ✅：营地预置 1 座熏肉架摆在篝火旁空地
   （正面 +X 朝营地中心、与晾晒架错开不重叠），填
   `SmokehouseId = Smokehouse_Camp_01`；初始空架无柴（玩家
   自行挂肉投柴，教学向）。不预置则玩家自建，功能不依赖此步。
7. **夜间烟火吸引** ✅：`ULDLightAttractionComponent` 照篝火缓存
   同法加一列熏肉架扫描（弱引用缓存+位移门重扫），每座调
   `GetSmokeAttractionBonusAt(玩家位置)`，与篝火/手电/烛台
   取 max 不叠加，昼夜系数归该组件；`OnSmokingChanged` 可供
   即时刷新。（2027-01-01 已接：光源吸引组件熏肉架列取
   max 不叠加；未编译真机未验，引怪强度待实测。）
8. **修理接线** ✅：建造面板修理（自建架 `RepairPiece` /
   `RepairActorPiece`，预置架按 Smokehouse 构件造价公式扣料）
   完成后调 `RefreshPauseState()` 立即恢复熏制判定；或扣料后
   直接调 `RepairSmokehouse(Amount)`。

## 6. 接口速查（集成方）

- 建造：`BuildCosts()` / `SuggestedMaxHealth` /
  `GetPlaceholderPartLayouts()` / `CanDemolish()` /
  `GetDemolishBlockReason()`
- 交互：`Interact(Interactor)` / `GetStatusText()` /
  `GetInteractPrompt()` / 委托 `OnSmokehouseInteractRequested`
- 玩法：`TryLoadItem(Id, Interactor)` /
  `AddFuelWood(Count, Interactor)` / `RemoveFuelWood(Max)` /
  `TakeSmokedMeat(Count, Interactor)` /
  `AddReadySmokedMeat(Units)`（入包剩余退回）/
  `RepairSmokehouse(Amount)` / `RefreshPauseState()`
- 查询：`GetOccupiedSlots()` / `GetFreeSlots()` /
  `GetReadyCount()` / `GetFuelWoodCount()` /
  `GetFreeFuelCapacity()` / `GetRemovableFuelWood()` /
  `GetTotalFuelSecondsRemaining()` / `GetSlotProgress01(i)` /
  `GetSlotRemainingSeconds(i)` / `IsBroken()` /
  `IsWeatherSlowed()` / `IsSmoking()` /
  `GetSmokeAttractionBonusAt(Location)`
- 委托：`OnMeatLoaded` / `OnFuelAdded` / `OnSmokedMeatTaken` /
  `OnSmokedMeatFinished` / `OnSmokingChanged` /
  `OnWeatherSlowedChanged` / `OnSmokehouseStateChanged`
- 存档：`ExportSave()` / `ApplySave(Data)`（结构
  `FLDSmokehouseSave`，已接入存档 v41）
- 调试：`SimulateSeconds(Seconds, bIgnorePauses)`

本类不直接碰背包：所有扣包/入包由集成方按返回值执行
（满包取 0 不吞、投料失败退回），与晾晒架/鞣皮架同口径。

## 7. 未验证项

- 未编译（本机无 UE 环境）：include/宏/委托仿晾晒架、鞣皮架、
  烛台现有写法，首次云构建时以编译结果为准。
- 数值（50 秒/份、1 根柴 100 秒、雨天半速、吸引 +0.20、造价/
  耐久）为骨架值，待真机手玩调；尤其夜间引怪强度须与夜袭
  节奏一起实测，别让熏肉架变成夜里不敢用的摆设。
- 占位拼装视觉（石火膛/斜屋顶/烟囱比例、挂肉块大小、余烬
  光源夜景）待真机横屏截图微调；正式网格/烟效到位后蓝图
  指定即替换，数值口径不变。

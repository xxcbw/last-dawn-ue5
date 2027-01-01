# 储水罐（营地蓄水：净水仓储 + 灌溉小数抽水）

> 状态（2027-01-01）：C++ 代码完成（`Source/LastDawn/World/LDWaterTank.h/.cpp`）；
> **主线集成已完成（存档 v43 批，见 §5 各小节 ✅ 标注）**：建造表
> WaterTank 行+拆除守卫+ghost、主角交互分发（破损修理>身带净水注水>
> 取水）、存档 v43 `WorldData.WaterTanks`、关卡预置 WaterTank_Camp_01
> （initial_water_units=4 真写入）、灌溉抽水三档顺序接入（保留线 5 份）。
> **未编译、无 APK、真机未验**（本机无 UE 环境）。数值均为骨架值，待真机
> 手玩调。物品 Id 均已实查物品表存在，本类只按 Id 字符串引用，不新增物品。

## 1. 玩法闭环

净水产出（篝火烧开浑水 / 净水器）→ 存入储水罐 → 整份取走饮用/制作，
或由灌溉塔按小数份精确抽水浇地：

1. 在建造面板造「储水罐」（建议造价：木板 Plank x10 + 废铁 Scrap x8 +
   纤维 Fiber x2，耐久 240，见 §5.1；建造表待主线登记）。
2. 走近储水罐按交互键存/取净水：**整份存取**，容量 **20 份**
   （= `CleanWater` 一格堆叠上限，同雨水收集器容量口径，存满一罐正好
   一格净水）。满罐注水返回 0 不扣包、部分注满只注到上限剩余留背包；
   空罐取水返回 0、满包取 0 份水留罐——**不吞不扣**。
3. **只存净水**：浑水 `DirtyWater` 与未知物品注入口一律拒绝并返回
   原因枚举（`FLDWaterTankFillResult.RejectReason`），防一桶浑水污染
   整罐净水。雨水收集器的浑水须先净化才能入罐。
4. **破损漏水**：耐久 <= 30%（`BrokenHealthFraction`，同织布机/雨水
   收集器破损线）时罐体开裂，每 **1 游戏小时**（`GameHourSeconds`
   默认 50 秒 = 一天 20 分钟口径）漏 **1 份**，只扣罐内存水、不外溢
   （不生成水洼/不污染周边）；修回破损线以上停漏并清零未攒满的漏水
   进度。破损时存/取/抽水照常（先把水取走/用掉好过漏掉），交互优先
   走修理分发。
5. 罐内有水时拒绝拆除（`CanDemolish`，防拆罐吞水，同雨水收集器口径），
   先取空再拆。

单一交互键建议优先级：破损修理 > 身带净水且罐未满先注水 > 取水
（见 §5.2）。全部反馈走 HUD Toast Normal，不弹窗；战斗按钮常驻、
物品栏布局不受影响。

## 2. 数值表（骨架值，待真机手玩调）

| 项 | 值 | 依据 |
|---|---|---|
| 建造造价 `BuildCosts()` | 木板 x10 + 废铁 x8 + 纤维 x2 | 木板做支架台面、废铁做锈铁罐体/阀门、纤维密封绑扎；密封净水罐高于开敞集雨的雨水收集器 6/5/3 |
| 耐久 `SuggestedMaxHealth` | 240 | 厚铁罐体+木支架，营地重型仓储设施，高于灌溉塔 220 |
| 容量 `CapacityUnits` | 20 份 | = `CleanWater` 一格堆叠上限，同雨水收集器 20 份口径 |
| 破损线 `BrokenHealthFraction` | 0.3（耐久 <= 72） | 同织布机/雨水收集器/温室 0.3 破损线 |
| 漏水速率 | 1 份 / 游戏小时（50 秒） | 一罐满水破损约 1000 秒（约 5/6 个昼夜）漏光，给玩家回营修理的窗口；只扣罐内 |
| 漏水检查间隔 `CheckIntervalSeconds` | 10 秒（0.1Hz） | 同雨水收集器低频口径，首拍随机错峰，空罐停表零轮询 |
| 交互距离 `InteractRange` | 350cm | 与主角 `InteractRange`、织布机对齐 |
| 开局预置存水 `InitialWaterUnits` | 0（关卡可改） | 预置罐可预置少量净水作教学锚点，读档后以存档为准 |

手机架构：不开 Tick、无动态光、拼装件全不投阴影；仅罐内有水时跑
10 秒一拍定时器（完好有水也跑表查破损起漏，单拍只是现查耐久+浮点
运算），空罐停表。水位条为罐体正面侧边静态缩放件，只在存取/抽注/
漏水扣份时刷新；漏水渍静态显隐无粒子。默认均衡档新增负载可忽略，
极致档无额外开关（本设施无 Lumen/Nanite 相关件）。

占位视觉（非白膜，灰黄低饱和末世色）：木台面底座（继承 Mesh）+
四腿木支架/四面横撑 + 锈铁罐体/罐盖/双道箍带（破损转深锈色）+
正面出水管/阀门（手柄锈橙标交互点）+ 正面侧边水位槽与灰蓝水位条
（随存量缩放、空罐隐藏）。ghost 实形走 `GetPlaceholderPartLayouts`
共用表（不含水位条/漏水渍，空罐预览与实放一致）。

## 3. 接口清单

建造/拆除（与织布机同形）：

- `static TArray<FLDItemAmount> BuildCosts()` — 木板 10 + 废铁 8 + 纤维 2
- `static constexpr float SuggestedMaxHealth = 240.f`
- `static const TArray<FLDPreviewPartLayout>& GetPlaceholderPartLayouts()`
- `bool CanDemolish() const` — 罐内无水（<= 0.01 份）才可拆
- `FString GetDemolishBlockReason() const` — 可拆时为空串

交互（与织布机/雨水收集器同签名）：

- `bool Interact(AActor* Interactor)` — 距离内且有监听广播
  `OnTankInteractRequested` 返回 true；超距/无监听返回 false
- `FText GetStatusText() const` / `FText GetInteractPrompt() const`
- 事件：`OnTankInteractRequested`、`OnWaterDeposited`（整数份注水）、
  `OnWaterTaken`（整数份取水）、`OnWaterLevelChanged`（整数份变化，
  小数不广播）、`OnLeakingChanged`（漏水状态翻转）

玩家整份存取（返回实际份数，不吞不扣；本类不碰背包）：

- `int32 TryFillCleanWater(int32 Units, AActor* Interactor)` — 实际注入
  份数，满罐/请求 <= 0 返回 0；集成方按返回值扣包。成功标脏。
- `FLDWaterTankFillResult TryFillByItemId(FName ItemId, int32 Units, AActor* Interactor)`
  — 水质守卫口：净水同上，浑水/未知 Id 拒绝（`AddedUnits=0` + 原因
  枚举），满罐返回 `Full` 原因。
- `int32 TryTakeCleanWater(int32 MaxUnits, AActor* Interactor)` — 实际
  取走份数，空罐/满包（传容量 0）返回 0；集成方按返回值入包，入包
  剩余经 `TryFillCleanWater` 退回。成功标脏。
- `ELDWaterTankWaterKind ClassifyWaterItemId(FName ItemId) const` —
  Clean / Dirty / Unknown
- `static FText GetFillRejectReasonText(ELDWaterTankFillRejectReason Reason)`
  — 拒绝原因说明文案（集成方转 Toast）

设施小数抽/注（净水专用，见 §4 对齐点）：

- `float TryDrawWater(float Units)` — 实际抽走份数（小数），空罐/
  请求 <= 0 返回 0；不广播取水事件、不标脏，跨整数份广播水位事件。
- `float TryAddWater(float Units)` — 实际注入份数（小数），满罐返回
  0 不吞；⚠️ 调用方保证来源是净水，浑水禁止直接调本口。

状态/存档：

- `float GetStoredWaterUnits() const` / `void SetStoredWaterUnits(float Units)`
  — 存水量 Getter/Setter（Setter 钳 0..容量、刷视觉/启停定时器，
  不广播存取事件、不标脏，供存档恢复/集成/调试）
- `int32 GetTakeableUnits() const` / `int32 GetFreeWholeUnits() const` /
  `float GetFill01() const` / `bool IsFull() const` / `bool IsEmpty() const`
- `bool IsBroken() const` / `bool IsLeaking() const`（破损且有水）
- `bool RefreshLeakState()` — 修理/耐久变化后立即重查停漏/起漏，
  返回是否漏水中（不调也行，定时器每拍现查）
- `void SimulateSeconds(float Seconds, bool bIgnoreBroken = false)` —
  快进漏水（调试/自动化验证）
- `FLDWaterTankSaveData ExportState() const` /
  `void ImportState(const FLDWaterTankSaveData& Data)` — 存档字段：
  `TankId` / `Location` / `Rotation` / `Health`（-1 未记录不覆盖）/
  `StoredWaterUnits`（小数原样存，不取整）/ `LeakProgress01`

## 4. 与灌溉塔/雨水收集器的水量口径对齐点

读 `LDIrrigation.h` / `LDRainCollector.h` 后对齐（本类不改两类）：

- **份数口径一致**：1 份 = 1 个 `DirtyWater`/`CleanWater` 物品量
  （灌溉塔 `StoredWaterUnits`、雨水收集器 `WaterUnits` 同注释口径），
  罐内余量为小数份，容量 20 与雨水收集器/`CleanWater` 堆叠上限一致。
- **灌溉塔现有抽水是整数口**：其类注释已核实雨水收集器
  `TryCollectWater(整数份)` / 净水器 `TryTakeCleanWater(整数份)` 无
  小数抽水口，故带内置水箱（小数余水）缓冲、按需向上取整抽整数份。
  本类 `TryDrawWater(float)` 是**小数抽水口**：灌溉塔集成后可按本拍
  实耗精确抽小数份，抽多少扣多少、返回实际值不编造水量，不必再为
  储水罐这一源走整数取整+水箱缓冲（其 `RefillTank` 整数口径保留作
  雨水收集器/净水器兜底即可）。`TryDrawWater` 不广播取水事件，
  也避开了灌溉塔注释里「整数取水广播事件可能刷 Toast」的顾虑。
- **退水口**：灌溉塔 `DrainStoredWater` 关塔退回整数余水时，若余水
  来源是净水（`bStoredWaterIsClean`），可经 `TryAddWater(float)`
  退回储水罐（小数也可退、满罐返回实际值剩余留塔不吞）；浑水余水
  仍退雨水收集器 `AddWaterUnits`，**不得**进储水罐。
- **雨水收集器不能直灌储水罐**：收集器蓄的是浑水，储水罐只存净水。
  `TryAddWater(float)` 签名形态与收集器 `AddWaterUnits(float)` 对齐
  （小数入、返回实际加入、钳容量），但水质契约不同：收集器到储水罐
  之间必须隔净化一步（篝火烧开/净水器，玩家整份转运或集成方在净化
  产出口调用），集成时不要图省事把收集器出水直接接 `TryAddWater`。

## 5. 集成记录（主线已集成，存档 v43 批）

> 以下五项均已落盘（2027-01-01 主线集成线），原文建议保留作口径依据，
> 每小节首行标注实际接法与取舍。

### 5.1 建造表

✅ 已集成：WaterTank 行引用 `BuildCosts()`+`SuggestedMaxHealth`、拆除守卫、ghost 实形；修理后 `RefreshLeakState` 即时停漏（建造组件两处刷新+主角修理分支）。

- 建造构件表加 `WaterTank` 行：造价引用 `ALDWaterTank::BuildCosts()`
  （木板 10 + 废铁 8 + 纤维 2）、耐久 `SuggestedMaxHealth`（240）、
  `PieceClass` 显式指本类 C++ 路径；ghost 实形布局引用
  `GetPlaceholderPartLayouts()`。
- 拆除守卫登记 `CanDemolish()` / `GetDemolishBlockReason()`（罐内
  有水拒拆）；修理路径修理后可调 `RefreshLeakState()` 立即停漏
  （不调也行，10 秒一拍现查）。

### 5.2 主角交互存取水

✅ 已集成：`HandleWaterTankInteractRequested` 按破损修理>身带净水注水（先扣 min(身带,空位)、差额退回）>取水（满包留罐）分发，Toast 不弹窗。

- 主角 `Interact()` 射线命中本类 `HitBox` 后调 `Interact()`，绑
  `OnTankInteractRequested` 分发。建议单一交互键优先级：
  1. 破损（`IsBroken()`）→ 修理分发（同织布机口径）；
  2. 玩家身带 `CleanWater` 且罐未满（`GetFreeWholeUnits() > 0`）→
     注水：回调 `TryFillCleanWater(身带件数)`，按返回值扣包
     （部分注满剩余留包）；带任意水物品时可改走 `TryFillByItemId`，
     拒绝时用 `GetFillRejectReasonText` 转 Toast；
  3. 罐内有可取水（`GetTakeableUnits() > 0`）→ 取水：先查背包
     `CapacityFor(CleanWaterItemId)` 再回调
     `TryTakeCleanWater(容量)` 入包，满包 Toast 说明、水留罐。
  注水优先于取水的理由：身带净水走近储水罐多半是来存的；存完再按
  一次交互（身已无净水）即转为取水，不需要额外按键/弹窗。
- 反馈走 Toast Normal 不弹窗；战斗按钮常驻、物品栏布局不动。

### 5.3 存档（旧档兼容）

✅ 已集成：存档升 v43，`WorldData.WaterTanks` 按 TankId 去重收集、恢复仅 `LoadedSaveVersion >= 43` 对号、旧档整段跳过，顺序在建造 Import 之后。

- 升存档版本（版本号由主线定），`FLDWorldSaveData` 加
  `TArray<FLDWaterTankSaveData> WaterTanks`；收集侧全图按 `TankId`
  去重 `ExportState()`（空罐也入档，防预置罐初始存水读档刷回），
  恢复侧在建造组件 `ImportFromSave` 之后按 `TankId` 对号
  `ImportState()`（自建罐同坐标重生派生同一 Id）。
- **旧档兼容**：旧版本存档无 `WaterTanks` 数组，恢复侧仅当
  `LoadedSaveVersion >= 新版本` 且数组非空才对号恢复；旧档整段跳过、
  储水罐保持关卡/建造初始状态（`InitialWaterUnits`），不拿默认值
  覆盖活状态。结构内字段均为带默认值的纯数据，后续加字段时旧档缺
  字段取默认值（`Health=-1` 不覆盖耐久、`LeakProgress01=0` 最多差
  不到 1 份漏水进度），同织布机/雨水收集器存档口径。
- 漏水推进与设施小数抽/注不标脏（靠下一次存档捕获当刻值）；玩家
  整份注水/取水已在本类标脏。离线漏水不结算，读档从存档值继续。

### 5.4 灌溉抽水顺序建议

✅ 已集成全三档：收集器浑水 > 储水罐净水（`TryDrawWater` 小数精确抽、保留线 `WaterTankReserveUnits` 默认 5 份）> 净水器兜底；无罐时与旧版逐值恒等。取舍：关塔退水 `DrainStoredWater` 未接储水罐退水口（仍退净水器/收集器整数口），防小数退水记账风险，待真机验证后再接。

灌溉塔集成储水罐为水源时，建议抽水顺序（在其 `SupplyRadiusCm`
1200cm 软管半径内找源）：

1. **雨水收集器浑水优先**（现有口径不变）：浑水浇地足够、免费再生，
   不动净水储备；
2. **储水罐净水次之**，经 `TryDrawWater(float)` 按本拍实耗精确抽
   小数份（无整数取整浪费、不广播事件）；但建议留**饮水保留线**
   （如罐内 <= 5 份时灌溉不再抽，保留线数值/是否做开关由主线定，
   本类不内置），防自动灌溉把玩家存的饮用水浇光；
3. **净水器内仓兜底**（现有口径）：净水器是生产端内仓，优先级低于
   已入库的储水罐存量，避免灌溉与玩家取净水在净水器口抢水。

即：浑水（免费）> 储水罐净水（仓储、精确小数抽、留保留线）>
净水器净水（生产内仓兜底）。灌溉塔状态文案在抽净水浇地时不掩盖
（同其现有「提示文案不掩盖在用净水浇地」口径）。

### 5.5 关卡预置

✅ 已集成：WaterTank_Camp_01 预置于菜园/净水器之间 (-180,-1050) yaw=90，`initial_water_units=4` 经摆放脚本 extra_props 真写入（非手动项），保留名单/校验同步；未在编辑器实跑、站位待 PIE 核对。

- 营地可预置 1 台（`TankId=WaterTank_Camp_01`，`InitialWaterUnits`
  建议 4 份净水作存取教学锚点，同雨水收集器 01 台预置口径）；落点
  建议靠近篝火/净水器与菜园之间（玩家转运净水、灌溉塔 1200cm 软管
  半径覆盖菜园），正面 +X 朝玩家动线（阀门/水位条可见）。
- 预置罐无建造记录，耐久/存水靠 §5.3 存档恢复；自建罐同类同逻辑。

## 6. 未验证声明

**未编译验证、未真机验**：本机无 UE 环境、无显卡，本线只落 C++ 源码
与本文档，未编译、未打包 APK、未在 REDMI 真机实测。数值（造价/
容量/漏水速率/破损线）均为骨架值，待首次云构建出包后真机手玩调；
水位条缩放、漏水定时器、存取实际份数语义待编译后自动化/手玩验证。

# 奶酪压制架 LDCheesePress（营地设施·畜牧深加工）

> 状态：`Source/LastDawn/World/LDCheesePress.h/.cpp` + 本文档，**主线集成已完成（存档 v44 批）**：奶酪物品 Cheese 登记（Consumable/堆叠 20/0.3kg/饱食 65）+图标真生成（默认表图标 87 件三处清单同步）+腐败 0.15/游戏小时、建造表 CheesePress 行+拆除守卫+ghost、主角交互分发（破损修理>取奶酪>投奶扣 2 羊奶失败退回）、GameMode 1 秒节拍只注入酸雨（普通雨不注入）、存档 v44 `WorldData.CheesePresses` 按 CheesePressId 对号旧档<44 整段跳过、关卡预置 CheesePress_Camp_01（储水罐东侧 (150,-1250)）+校验 FAIL+重建保留。任务/图鉴仍为可选未做；奶酪烹饪配方已于 2027-01-01 下游配方批落地一条（奶酪炖肉 CheeseStew，见 `Docs/CheeseRecipes.md`）。
> ⚠️ **未编译、未真机验**：本机无 UE5 环境，代码未编译验证、未打包、未装机实测；数值均为骨架值，待首次云构建出包后真机手玩调。

## 玩法定位

羊奶 `SheepMilk`（畜牧围栏产出，物品表已有，腐败 3.0/游戏小时属易腐）压成奶酪 `Cheese`（新物品，主线登记）。奶酪定位为慢腐高饱食的储备粮：代价是 2 份羊奶换 1 份、要等 900 秒、占营地一块地，不是随身秒搓。与晾晒架（生肉/生鱼风干）并列为保鲜链的畜牧一环。只借末世生存奶制品加工玩法，不抄素材。

## 数值表

| 项 | 值 | 说明 |
|---|---|---|
| 建造造价 `BuildCosts()` | 木板 Plank ×6 + 石头 Stone ×4 + 废铁 Scrap ×2 | 木板做架体/压板/棚顶、石头做石重锤与墩脚、废铁做压杆箍件；中档加工设施（重于晾晒架、轻于制盐盘 8/4/6） |
| 耐久 `SuggestedMaxHealth` | 160 | 木架+石锤，与发酵桶同档 |
| 压位 `MaxSlots` | 4 并行 | 与晾晒架多槽位同口径（与制盐盘单批区分）；满架一次投羊奶 8 份 |
| 每压位投料 `MilkPerSlot` | SheepMilk ×2 | 集成方扣包，`TryLoadMilk` 本身不扣背包 |
| 每压位产出 `CheesePerSlot` | Cheese ×1 | 2 份羊奶压 1 份奶酪 |
| 压制时长 `PressSecondsPerSlot` | 900 秒/压位 | 一天 20 分钟口径约 3/4 个昼夜（清晨投奶、傍晚收酪）；与制盐盘/鞣皮架单批 900 秒同一量级 |
| 成品仓 `ReadyCapacity` | 8 份 | = 两满架产出；仓余量装不下「在压产出+本压位」时不许投奶（满仓不吞料），先取奶酪腾仓 |
| 普通雨 | **不暂停** | 自带棚顶、棚下作业（与晾晒架/制盐盘怕雨区分）；集成注入时不要把普通雨算进来 |
| 酸雨 | 暂停压制 | 进度保留、不吞奶、酸雨停自动继续；投奶/取货酸雨中照常。两路取或：集成注入 `bAcidRainPaused`（`SetAcidRainPaused`）或本类自查主角 `ULDAcidRainComponent::IsAcidRaining` |
| 破损线 `BrokenHealthFraction` | 耐久 ≤30% | 停产（暂停全部压位、进度保留）且不许投新奶；修理回线以上自动恢复；取奶酪照常 |
| 检查间隔 `CheckIntervalSeconds` | 5 秒（0.2Hz） | 无 Tick；空架/全部压成暂留停表零轮询，首拍随机错峰；暂停期间保持跑表查酸雨停/修理恢复 |
| 交互距离 `InteractRange` | 350cm | 与主角/制盐盘对齐 |
| 视觉裁剪 `VisualCullDistance` | 6000cm | 只裁奶块/压板刷新，数值远距照常推进 |

满仓细节：压成那刻若成品仓被外部注货塞满，奶酪暂留压位（进度钳满、占位不释放，`HasFinishedPending()` 为真），取货腾仓后自动入仓，不溢出不吞成品；全部压位暂留时停表，入仓由 `TryCollectCheese` 同步触发。正常投奶路径有 `CanLoadMilk` 的在压产出预留，暂留只作外部注货塞满时的兜底。

## 接口清单

类 `ALDCheesePress : ALDBuildPiece`，与制盐盘 `ALDSaltPan` / 晾晒架 `ALDDryingRack` 同形。

### 静态/建造
- `static TArray<FLDItemAmount> BuildCosts()` — Plank×6 + Stone×4 + Scrap×2
- `static constexpr float SuggestedMaxHealth = 160.f`
- `static const TArray<FLDPreviewPartLayout>& GetPlaceholderPartLayouts()` — 压床+四立柱/横档/棚顶/模具托盘/石墩布局表（本体与建造 ghost 共用；不含奶块/压板/石重锤/成品堆）
- `bool CanDemolish() const` — 压位与成品仓皆空才可拆（非空拒拆防吞料吞货）
- `FString GetDemolishBlockReason() const` — 拆除被拒中文原因，可拆时为空串

### 交互/生产（本类不直接碰背包，集成方扣/入包）
- `bool Interact(AActor* Interactor)` — 距离内广播 `OnCheesePressInteractRequested`，集成方按修理 > 取货 > 投奶优先级分发
- `FText GetStatusText() const` / `FText GetInteractPrompt() const` — HUD 状态行（破损修理 > 取货 > 满仓暂留 > 酸雨暂停 > 压制中 > 投奶）
- `bool CanLoadMilk(FString& OutReason) const` — 投奶预检（未破损/有空压位/成品仓装得下在压产出+本压位），`OutReason` 中文原因供 Toast；不查背包羊奶量；酸雨/普通雨均可投奶，预检不挡天气
- `bool TryLoadMilk(AActor* Interactor = nullptr)` — 占一个空压位开始压制；集成方先 `RemoveItem(MilkItemId, MilkPerSlot)` 原子扣除，返回 false 时全额退回
- `int32 TryCollectCheese(int32 MaxUnits, AActor* Interactor = nullptr)` — 取奶酪，**返回实际取走份数**（仓空/满包传 0 返回 0 不吞成品）；集成方拿到返回值后 `AddItem(CheeseItemId, 返回值)`，入包剩余经 `AddReadyCheese` 退回
- `int32 AddReadyCheese(int32 Units)` — 往成品仓加奶酪（入包剩余退回/调试注货），钳容量返回实际加入
- `void SimulateSeconds(float Seconds, bool bIgnorePauses = false)` — 快进模拟（酸雨/破损暂停照常生效，`bIgnorePauses=true` 假定无酸雨完好）
- `bool RefreshPauseState()` — 立即重查暂停（酸雨注入+自查+破损），修理后调用可即时恢复

### 环境注入（集成方调用）
- `void SetAcidRainPaused(bool bPaused)` / 属性 `bAcidRainPaused` — 酸雨暂停开关（**只注入酸雨、普通雨不注入**，棚下作业普通雨不停；直接写属性下一拍生效，Setter 立即生效）。本类同时自查主角酸雨组件，两路取或，集成未注入时也不漏停

### 查询
- `int32 GetOccupiedSlots() const`、`int32 GetFreeSlots() const`、`bool IsSlotOccupied(int32 SlotIndex) const`
- `float GetSlotProgress01(int32 SlotIndex) const`（空位/越界 0）、`bool HasFinishedPending() const`
- `int32 GetReadyCheeseCount() const`、`int32 GetFreeReadyCapacity() const`
- `bool IsBroken() const`、`bool IsAcidRainPaused() const`（注入或自查缓存；普通雨恒不暂停）、`bool IsPaused() const`（酸雨或破损；满仓暂留不算暂停）
- 属性：`MilkItemId = "SheepMilk"`、`CheeseItemId = "Cheese"`、`MaxSlots = 4`、`MilkPerSlot = 2`、`CheesePerSlot = 1`、`PressSecondsPerSlot = 900`、`ReadyCapacity = 8`

### 存档
- `FLDCheesePressSaveData ExportState() const` / `void ImportState(const FLDCheesePressSaveData& Data)`
- 委托：`OnCheesePressInteractRequested`、`OnMilkLoaded`、`OnCheeseFinished`（入仓那刻广播，满仓暂留不广播）、`OnCheeseCollected`、`OnPausedChanged`、`OnCheesePressStateChanged`

### 存档结构 `FLDCheesePressSaveData`
`CheesePressId / Location / Rotation / Health（-1=未记录）/ Slots（TArray<FLDCheesePressSlotSaveData>，每项 bOccupied + ProgressSeconds 0..900，空位进度恒 0，=900 且占用=满仓暂留）/ ReadyCheeseCount`。
- **旧档兼容**：已并入**存档 v44**：`FLDWorldSaveData` 加 `TArray<FLDCheesePressSaveData> CheesePresses`；恢复侧仅当 `LoadedSaveVersion >= 44` 且数组非空才按 `CheesePressId` 对号 `ImportState`，旧档整段跳过、压制架保持关卡初始空架，不拿默认值覆盖活状态。空架同样入档防预置架初始内容读档刷回。
- 恢复在建造组件 `ImportFromSave` 之后（自建架按建造记录同坐标重生、派生同一 `CheesePressId`：预置填 `CheesePress_Camp_01`，自建 BeginPlay 派生 `CheesePress_Built_<X>_<Y>`）。`ImportState` 不传送、只校验落点偏差并钳 Health/进度/仓量；不广播事件、不标脏。
- 离线压制不结算：存进度秒数本身，读档后从原值继续。酸雨注入态不入档，读档后集成方重新注入（自查主角酸雨组件不依赖注入）。压制推进不标脏，投奶/取货标脏。

## 占位视觉

压床走继承 Mesh（深木褐染色、**非白兜底**，正式网格指定后不覆盖）；四立柱/横档/斜棚顶/模具托盘/石墩为引擎 Cube 染色拼装常驻（灰黄低饱和，棚顶即普通雨不停的视觉依据）；4 块奶块随压位占用显隐、颜色随进度由乳白转深黄、破损/酸雨暂停转灰；每压位压板+石重锤随占用显隐、压板随进度缓降约 8cm（压实感）；成品奶酪堆随成品仓显隐、堆高随份数略增。无 Tick、无动态光、无阴影无碰撞（拼装件 `CastShadow=false`、碰撞归 HitBox），默认均衡档新增负载可忽略。

## 集成点（主线集成清单，v44 已按此接通；第 7 项腐败已登记、奶酪炖肉配方已落地（Docs/CheeseRecipes.md）、第 8 项任务/图鉴未做）

1. **新物品 Cheese 登记+图标**：物品表加 `Cheese`（奶酪，建议消耗品类、堆叠 20、单重约 0.3kg、饱食约 65、不解渴，腐败建议 0.15/游戏小时慢腐储备粮口径——对照 SheepMilk 饱食 15/解渴 25、DriedMeat 饱食 40/腐败 0.1，2 份羊奶+900 秒换一份高饱食慢腐，数值待主线定稿）；图标走既有图标管线并同步图标计数清单。本类只引用 `FName("Cheese")`（`CheeseItemId`），未登记前取奶酪入包会失败，集成时先登记再接交互。`SheepMilk` 已在物品表登记（实查 `Systems/LDItemTypes.cpp`），无需新增。
2. **建造表**：建造构件表加 CheesePress 行，造价引用 `ALDCheesePress::BuildCosts()`、耐久 `SuggestedMaxHealth`、`PieceClass` 显式指本类 C++ 路径；拆除守卫接 `CanDemolish()` + `GetDemolishBlockReason()`；ghost 实形走 `GetPlaceholderPartLayouts()`。
3. **主角交互分发**：`Interact` 射线命中本类后绑 `OnCheesePressInteractRequested`，按修理（`IsBroken`）> 取货（`CapacityFor(CheeseItemId)` 后 `TryCollectCheese`，满包传 0 不吞成品）> 投奶（背包 `SheepMilk >= MilkPerSlot` 时 `CanLoadMilk` 预检、`RemoveItem(MilkItemId, MilkPerSlot)` 扣 2 份后 `TryLoadMilk`、失败全额退回；羊奶不足/压位全满/成品仓将满时 Toast `CanLoadMilk` 原因或 `GetStatusText`）分发；反馈走 Toast Normal 不弹窗，战斗按钮常驻、物品栏布局不动。
4. **酸雨注入**：`SyncFacilityEnvironment` 对全图奶酪压制架只注入酸雨状态 `SetAcidRainPaused(酸雨进行中)`，**普通雨不要注入 true**（棚下作业，与制盐盘/晾晒架注入普通雨+酸雨区分）；新架 BeginPlay 后补注入当前酸雨态（本类 BeginPlay 回默认无酸雨）。注：本类已自查主角酸雨组件，注入是冗余保险，两路取或不会冲突。
5. **存档接入（v44）**：按上「存档结构」加 `WorldData.CheesePresses` 数组并入存档 v44、收集按 `CheesePressId` 去重、旧档（<44）整段跳过、恢复在建造 `ImportFromSave` 之后。
6. **关卡预置（可选）**：营地预置一座时填 `CheesePressId = CheesePress_Camp_01` 并同步保留名单/校验；自建件不填、自动派生。
7. **腐败/配方（可选）**：Cheese 腐败条目按第 1 项建议登记；奶酪入烹饪配方已落地奶酪炖肉一条（Cheese+RawMeat+Wood 篝火炖，见 Docs/CheeseRecipes.md），本类不预设。
8. **任务/图鉴（可选）**：首次投奶/收酪成就与图鉴条目由主线按既有口径接 `OnMilkLoaded/OnCheeseFinished` 委托，本类不预设。

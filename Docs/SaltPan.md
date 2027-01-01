# 制盐盘 LDSaltPan（营地设施·晒盐）

> 状态：`Source/LastDawn/World/LDSaltPan.h/.cpp` + 本文档；**主线集成已完成（存档 v43 批，见下「集成记录」）**：盐物品 Salt 登记（Resource/堆叠 20/0.1kg）+图标真生成（默认表图标 87 件三处清单同步）+盐腌配方两条（绑工作台 15 秒）、建造表 SaltPan 行+拆除守卫+ghost、主角交互分发（破损修理>取盐>注水，注水优先脏水）、存档 v43 `WorldData.SaltPans`、关卡预置 SaltPan_Camp_01、雨天/昼夜注入（GameMode 1 秒节拍低频比对）。
> ⚠️ **未编译、未真机验**：本机无 UE5 环境，代码未编译验证、未打包、未装机实测；数值均为骨架值，待首次云构建出包后真机手玩调。

## 玩法定位

盐（新物品 `Salt`，主线登记）是腌制保鲜原料。制盐盘把水露天晒成盐：水源二选一，脏水便宜易得但出盐少一档，净水满额出盐但要拿饮水换保鲜，取舍交给玩家。代价是等待、看天（雨天停晒、入夜变慢）、占营地一块地，不是随身秒搓。只借末世生存晒盐/腌制玩法，不抄素材。

## 数值表

| 项 | 值 | 说明 |
|---|---|---|
| 建造造价 `BuildCosts()` | 木板 Plank ×8 + 废铁 Scrap ×4 + 石头 Stone ×6 | 木板做盘底衬板/木架、废铁做盘沿箍边、石头做配重墩脚；与织布机 8/4/4 同档加工设施 |
| 耐久 `SuggestedMaxHealth` | 180 | 木架+铁箍，与织布机同档 |
| 每批注水 `WaterPerBatch` | 2 份 | `DirtyWater` ×2 或 `CleanWater` ×2 二选一，单批制、晒制中不可追加/退水 |
| 净水产盐 `SaltPerCleanBatch` | Salt ×3 | 满额 |
| 脏水产盐 `SaltPerDirtyBatch` | Salt ×2 | **出盐率低一档**（杂质多、结晶少）；脏水胜在不用净化、随取随用 |
| 晴天晒制 `EvaporateSeconds` | 900 秒/批 | 一天 20 分钟口径约 3/4 个昼夜（清晨注水、傍晚收盐）；与鞣皮架单张 900 秒同一量级 |
| 成品仓 `ReadyCapacity` | 12 份 | = 四批净水产出；仓余量不足装下一批时不许注水（满仓暂停不吞水），先取盐腾仓 |
| 雨天/酸雨 | 暂停晒制 | 只认集成注入开关 `bRainPaused`（`SetRainPaused`），本类不自查天气系统；进度保留、不吞水，雨停自动继续；注水/取盐雨天照常 |
| 入夜 | 速率减半 | 只认集成注入倍率 `DayNightRateMultiplier`（白天 1.0 / 夜晚 0.5，`SetDayNightRateMultiplier`），本类不自查昼夜系统；实际墙钟 = 900 秒 ÷ 当时倍率（整夜晒约 1800 秒） |
| 破损线 `BrokenHealthFraction` | 耐久 ≤30% | 停产（暂停晒制、进度保留）且不许注新水；修理回线以上自动恢复；取盐照常 |
| 检查间隔 `CheckIntervalSeconds` | 5 秒（0.2Hz） | 无 Tick；空盘/满仓暂留停表零轮询，首拍随机错峰 |
| 交互距离 `InteractRange` | 350cm | 与主角/织布机对齐 |
| 视觉裁剪 `VisualCullDistance` | 6000cm | 只裁水面/盐面刷新，数值远距照常推进 |

满仓细节：晒成那刻若成品仓被外部注货塞满，整批盐暂留盘内（进度钳满、水源保留、`IsFinishedPending()` 为真），取盐腾仓后自动入仓，不溢出不吞盐；暂留期间停表，入仓由 `TryTakeSalt` 同步触发。

## 接口清单

类 `ALDSaltPan : ALDBuildPiece`，与织布机 `ALDLoom` / 土窑 `ALDKiln` 同形。

### 静态/建造
- `static TArray<FLDItemAmount> BuildCosts()` — Plank×8 + Scrap×4 + Stone×6
- `static constexpr float SuggestedMaxHealth = 180.f`
- `static const TArray<FLDPreviewPartLayout>& GetPlaceholderPartLayouts()` — 浅盘+木架+盘沿+石墩布局表（本体与建造 ghost 共用；不含水面/盐晶面/盐堆）
- `bool CanDemolish() const` — 空盘且成品仓空才可拆（盘内有盐水或成品盐拒拆防吞物）
- `FString GetDemolishBlockReason() const` — 拆除被拒中文原因，可拆时为空串

### 交互/生产（本类不直接碰背包，集成方扣/入包）
- `bool Interact(AActor* Interactor)` — 距离内广播 `OnSaltPanInteractRequested`，集成方按修理 > 取盐 > 注水优先级分发
- `FText GetStatusText() const` / `FText GetInteractPrompt() const` — HUD 状态行（破损修理 > 取盐 > 满仓暂留 > 雨天暂停 > 晒制中 > 注水）
- `bool CanAddWater(FName WaterItemId, FString& OutReason) const` — 注水预检（水 Id 合法/未破损/空盘/成品仓装得下本批产盐），`OutReason` 中文原因供 Toast；不查背包水量
- `bool TryAddWater(FName WaterItemId, AActor* Interactor = nullptr)` — 注一批水开始晒制；集成方先 `RemoveItem(WaterItemId, WaterPerBatch)` 原子扣除，返回 false 时全额退回
- `int32 TryTakeSalt(int32 MaxUnits, AActor* Interactor = nullptr)` — 取盐，**返回实际取走份数**（仓空/满包传 0 返回 0 不吞货）；集成方拿到返回值后 `AddItem(SaltItemId, 返回值)`，入包剩余经 `AddReadySalt` 退回
- `int32 AddReadySalt(int32 Units)` — 往成品仓加盐（入包剩余退回/调试注货），钳容量返回实际加入
- `void SimulateSeconds(float Seconds, bool bIgnorePauses = false)` — 快进模拟（昼夜倍率照常生效）
- `bool RefreshPauseState()` — 立即重查暂停（雨天注入+破损），修理后调用可即时恢复

### 环境注入（集成方调用，本类不自查天气/昼夜）
- `void SetRainPaused(bool bPaused)` / 属性 `bRainPaused` — 雨天/酸雨暂停开关（普通雨或酸雨任一成立时注入 true；直接写属性下一拍生效，Setter 立即生效）
- `void SetDayNightRateMultiplier(float Multiplier)` / `float GetDayNightRateMultiplier() const` — 昼夜倍率（白天 1.0 / 入夜 0.5，钳 0..2）

### 查询
- `ELDSaltPanWaterSource GetWaterSource() const`（None/Dirty/Clean）、`bool HasWater() const`
- `float GetProgressSeconds() const`、`float GetRemainingSeconds() const`、`float GetProgress01() const`
- `int32 GetExpectedSaltYield() const`（净水 3 / 脏水 2 / 空盘 0）、`bool IsFinishedPending() const`
- `int32 GetReadySaltCount() const`、`int32 GetFreeReadyCapacity() const`
- `bool IsBroken() const`、`bool IsRainPaused() const`、`bool IsPaused() const`（雨天注入或破损；满仓暂留不算暂停）

### 存档
- `FLDSaltPanSaveData ExportState() const` / `void ImportState(const FLDSaltPanSaveData& Data)`
- 逐字段 Getter/Setter：`GetWaterSource/SetWaterSource(ELDSaltPanWaterSource)`、`GetProgressSeconds/SetProgressSeconds(float)`、`GetReadySaltCount/SetReadySaltCount(int32)`；位置/朝向/耐久走 Actor 与建造件既有字段（`GetActorLocation/Rotation`、`Health`），整包口径见 `ExportState`
- 委托：`OnSaltPanInteractRequested`、`OnWaterAdded`、`OnSaltFinished`（入仓那刻广播，满仓暂留不广播）、`OnSaltTaken`、`OnPausedChanged`、`OnSaltPanStateChanged`

### 存档结构 `FLDSaltPanSaveData`
`SaltPanId / Location / Rotation / Health（-1=未记录）/ WaterSource / ProgressSeconds（0..900，空盘恒 0，=900 且有水=满仓暂留）/ ReadySaltCount`。
- **旧档兼容**：尚未接入存档。主线集成时在 `FLDWorldSaveData` 加 `TArray<FLDSaltPanSaveData> SaltPans` 并升版；恢复侧仅当存档版本含本数组且非空才按 `SaltPanId` 对号 `ImportState`，旧档整段跳过、制盐盘保持关卡初始空盘，不拿默认值覆盖活状态。空盘同样入档防预置盘初始内容读档刷回。
- 恢复在建造组件 `ImportFromSave` 之后（自建盘按建造记录同坐标重生、派生同一 `SaltPanId`：预置填 `SaltPan_Camp_01`，自建 BeginPlay 派生 `SaltPan_Built_<X>_<Y>`）。`ImportState` 不传送、只校验落点偏差并钳 Health/进度/仓量；不广播事件、不标脏。
- 离线晒制不结算：存进度秒数本身，读档后从原值继续。雨天开关与昼夜倍率是环境注入态、不入档，读档后集成方重新注入。晒制推进不标脏，注水/取盐标脏。

## 占位视觉

浅盘盘底走继承 Mesh（深灰褐铁皮染色、**非白兜底**，正式网格指定后不覆盖）；木架四腿/横档、废铁盘沿、石墩为引擎 Cube 染色拼装常驻（灰黄低饱和）；盘内水面随水源显隐变色（脏水浑黄褐 / 净水灰青）并随进度收缩，盐晶面暖白（盐面可白）进度过四分之一后析出扩张、破损转灰，成品盐堆随成品仓显隐。无 Tick、无动态光、无阴影（拼装件 `CastShadow=false`），默认均衡档新增负载可忽略。

## 集成记录（主线已集成，存档 v43 批）

> 以下八项除第 8 项可选外均已落盘（2027-01-01 主线集成线），原文建议
> 保留作口径依据，每项标注实际接法。

1. **新物品 Salt 登记+图标** ✅ 已集成（堆叠按主线口径 20、非本文建议 99；0.1kg/Common，图标 T_Icon_Salt 真生成、计数 84→85 全工程同步）。：物品表加 `Salt`（盐，建议资源类、堆叠 99、单重约 0.1）；图标走既有图标管线。本类只引用 `FName("Salt")`（`SaltItemId`），未登记前取盐入包会失败，集成时先登记再接交互。
2. **腌制配方建议** ✅ 已集成：`SaltCuredMeat`/`SaltCuredFish` 两条，盐 1+生肉/生鱼 1 出肉干/鱼干，绑工作台 15 秒（取建议区间中值、工作台口径非随身）。（数值建议，待主线定稿，本线未改配方）：
   - `Salt ×1 + RawMeat ×1 → DriedMeat ×1`，制作台/篝火旁即时或短时（建议 10~20 秒）完成。理由：晾晒架风干是「免费但慢+怕雨」，腌制是「花盐但快+不看天」，盐的成本（2 份水+900 秒晒制换 2~3 份盐，即约 1/3~1/2 批水量/份盐）换掉等待与天气风险，两条保鲜路线并存不互斥。
   - `Salt ×1 + RawFish ×1 → DriedFish ×1`，同上。鱼易腐（若后续做腐烂系统，腌鱼价值更高），盐耗与腌肉同档起步、真机手玩后调。
   - 若觉得盐太便宜/太贵，先调每批产盐（3/2）再调配方盐耗，避免两处同时动。
3. **建造表** ✅ 已集成：SaltPan 行引用 `BuildCosts()`+`SuggestedMaxHealth`、拆除守卫、ghost 实形。：建造构件表加 SaltPan 行，造价引用 `ALDSaltPan::BuildCosts()`、耐久 `SuggestedMaxHealth`、`PieceClass` 显式指本类 C++ 路径；拆除守卫接 `CanDemolish()` + `GetDemolishBlockReason()`；ghost 实形走 `GetPlaceholderPartLayouts()`。
4. **主角交互分发** ✅ 已集成：`HandleSaltPanInteractRequested` 修理>取盐>注水；注水优先脏水省净水（脏水不足才用净水），先扣包失败退回，Toast 不弹窗。：`Interact` 射线命中本类后绑 `OnSaltPanInteractRequested`，按修理（`IsBroken`）> 取盐（`CapacityFor(SaltItemId)` 后 `TryTakeSalt`）> 注水（背包脏水/净水二选一，建议优先脏水省净水或弹选择；`CanAddWater` 预检、`RemoveItem` 扣 2 份后 `TryAddWater`、失败退回）分发；反馈走 Toast Normal 不弹窗，战斗按钮常驻、物品栏布局不动。
5. **环境注入** ✅ 已集成：GameMode 1 秒节拍 `SyncFacilityEnvironment` 注入 `SetRainPaused`（普通雨或酸雨）与 `SetDayNightRateMultiplier`（白天 1.0/夜 0.5），覆盖生成/读档/边沿。：天气侧普通雨或酸雨任一成立时对全图制盐盘 `SetRainPaused(true)`、雨停 false（或直接写 `bRainPaused`）；昼夜侧入夜 `SetDayNightRateMultiplier(0.5)`、天亮 1.0。注入频率建议随天气/昼夜状态变化事件，不逐帧轮询；新盘 BeginPlay 后补注入当前环境态（本类 BeginPlay 回默认晴天白天）。
6. **存档接入** ✅ 已集成：存档 v43 `WorldData.SaltPans`，旧档 <43 整段跳过，恢复在建造 Import 之后。：按上「存档结构」加数组升版、收集去重、旧档跳过、恢复顺序在建造 `ImportFromSave` 之后。
7. **关卡预置** ✅ 已集成：SaltPan_Camp_01 预置于制作区东侧 (1150,-700) yaw=180，保留名单/校验同步；未在编辑器实跑。：营地预置一座时填 `SaltPanId = SaltPan_Camp_01`；自建件不填、自动派生。
8. **任务/图鉴（可选）** ⏸ 未接（可选）：成就/图鉴条目未新增，待主线按既有口径另批。：首次注水/收盐/腌制成就与图鉴条目由主线按既有口径接 `OnWaterAdded/OnSaltFinished` 委托，本类不预设。

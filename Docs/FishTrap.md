# 捕鱼笼（被动捕鱼：投饵下笼 → 按轮判定 → 收生鱼）

> 状态（2027-01-01）：C++ 代码完成（`Source/LastDawn/World/LDFishTrap.h/.cpp`）；
> **主线集成已完成（存档 v43 批，见 §5 各小节 ✅ 标注）**：建造表 FishTrap
> 行+拆除守卫+ghost 实形、主角交互分发（破损修理>收鱼>投饵/下笼/收笼）、
> 存档 v43 `WorldData.FishTraps`、关卡预置 FishTrap_River_01、酸雨注入
> （GameMode 既有 1 秒节拍低频比对注入，生成/读档/边沿至多 1 秒对齐）。
> **未编译、无 APK、真机未验**（本机无 UE 环境）。数值均为骨架值，待真机
> 手玩调。渔获与饵料物品 `RawFish` / `RawMeat` / `Herb` 物品表均已有，
> 不新增物品。季节/天气倍率 `SetCatchChanceMultiplier` 未接（无现成季节
> 渔获倍率口径，默认 1 运转，待季节系统给出数值再注入）。

## 1. 玩法闭环

与主动钓鱼点 `ALDFishingSpot` 明确区分：钓点是站桩抛竿等咬钩的秒级
主动玩法；捕鱼笼是建造设施，下笼投饵后玩家走开，笼子按轮被动判定
渔获攒在笼仓，回来一次收走。渔获同为生鱼 `RawFish`，走同一条篝火
烤鱼链。

1. 在建造面板造「捕鱼笼」（建议造价：木板 Plank x6 + 纤维 Fiber x4 +
   废铁 Scrap x2，耐久 160，见 §5；建造表待主线登记），摆在河湾水边，
   本地 +X 朝水面（浮标在 +X 前方，同钓点朝向约定）。
2. 走近按交互键投饵下笼，饵料二选一：**生肉 RawMeat x1**（饵效
   1800 秒）或**草药 Herb x2**（饵效 1200 秒）；两种饵都没有也可
   空笼下水走无饵低概率。已有饵时拒投新饵（不叠加、不吞饵）。
3. 下笼后每 **600 秒**（约 1/2 个昼夜）一轮渔获判定，单轮最多中
   1 条生鱼进笼仓（上限 **6 条**）。饵尽后自动回无饵低概率继续
   判定，笼不自动收起。
4. 笼内有鱼时交互键优先收鱼；满包/超重收 0 条、鱼留笼不吞，容量
   够多少收多少。收空且无饵时自动收笼停表；无饵下笼中可主动收笼
   （有鱼/有饵拒收，防收笼吞物）。
5. **满仓暂停**：笼仓 6 条满后暂停判定且饵效不消耗（不吞饵），
   收走任意条数自动恢复；满仓时拒投新饵（先收鱼再投）。
6. **破损暂停**：耐久 <= 30% 时笼体破口暂停判定、饵效不消耗、进度
   保留，修理回破损线以上自动恢复；投饵/收鱼破损时照常，交互
   优先走修理分发。
7. **酸雨作废**：集成方注入酸雨状态期间，到轮判定渔获作废（不中
   鱼、广播作废事件），饵效照常消耗——酸雨是水质事件不是停工
   事件，与满仓/破损暂停口径区分。本类不自查天气系统。
8. 笼内有鱼或饵效未尽时拒绝拆除（先收空/等饵尽再拆，防拆笼吞物）。

单一交互键优先级：破损修理 > 收鱼 > 投饵/下笼（与 `GetInteractPrompt`
文案一致）。全部反馈走 HUD Toast Normal，不弹窗；战斗按钮常驻、
物品栏布局不受影响。

## 2. 数值表（骨架值，待真机手玩调）

| 项 | 值 | 说明 |
|---|---|---|
| 造价 | 木板 Plank x6 + 纤维 Fiber x4 + 废铁 Scrap x2 | 木板笼框、纤维编笼绳、废铁坠石扣/铰链 |
| 耐久 | 160 | `SuggestedMaxHealth`，与鞣皮架同档 |
| 判定轮次 | 600 秒/轮，单轮最多 1 条 | 约 1/2 个昼夜一轮 |
| 笼仓上限 | 6 条 RawFish | 满仓暂停、不吞饵 |
| 生肉饵 | RawMeat x1，饵效 1800 秒（约 3 轮），单轮概率 0.75 | 期望约 2.25 条/块生肉 |
| 草药饵 | Herb x2，饵效 1200 秒（约 2 轮），单轮概率 0.55 | 期望约 1.1 条/2 草药 |
| 无饵 | 单轮概率 0.15 | 空笼下水兜底，攒满 6 条期望约 6.7 小时 |
| 破损线 | 耐久 <= 30% 暂停 | 同织布机/鞣皮架/温室口径 |
| 酸雨 | 到轮渔获作废，饵效照常消耗 | 集成方 `SetAcidRainActive` 注入 |
| 季节/天气倍率 | 默认 1，注入钳 0..3，实际概率钳 0..1 | 集成方 `SetCatchChanceMultiplier` 注入 |
| 推进检查 | 5 秒一拍（0.2Hz） | 仅已下笼且未满仓时跑表 |

期望值口径：生肉饵是把一块生肉换约 2.25 条生鱼的时间投资（须守
河湾约 30 分钟），草药饵是无肉时的次选；无饵只作保底，不替代
主动垂钓（钓点 4~12 秒一竿）。倍率注入建议：丰水季/雨后约
1.2~1.3、枯水/严冬约 0.5~0.7，由集成方按季节天气系统算好注入，
本类不自查全局系统。

## 3. 手机架构口径

- 无 Tick：仅已下笼且未满仓时跑 5 秒一拍（0.2Hz）定时器，首拍随机
  错峰；未下笼的空笼无饵零定时器零轮询，满仓停表（收鱼重启），
  收空无饵自动收笼停表。破损暂停期间保持跑表查修理恢复（同织布机）。
- 数值远距照常推进；距离裁剪只裁视觉刷新（鱼堆/饵料块显隐，玩家
  远于 `VisualCullDistance` 6000cm 不刷、靠近补刷、交互强刷）。
- 占位视觉非白膜：竹木编笼竖条/横箍/漏斗口斜条 + 浮标 + 绳索 +
  岸边木桩，引擎 Cube 染色拼装（灰黄低饱和末世色），无阴影、无
  动态光；笼内鱼堆随笼仓显隐、饵料块随饵效显隐并按饵种变色
  （生肉暗红褐/草药橄榄绿/破损灰褐）。笼底走继承 Mesh 组件，
  蓝图指定正式网格不覆盖；ghost 实形与本体共用
  `GetPlaceholderPartLayouts()` 布局表。
- 静默降级、不弹窗；默认均衡档新增负载可忽略（单笼 0.2Hz 一次
  数值推进）。汇报分档口径：本设施无画质分档差异，三档同数值、
  同占位视觉，极致档不加动态光/阴影。

## 4. 接口清单

建造/拆除（与织布机同形）：

- `static TArray<FLDItemAmount> ALDFishTrap::BuildCosts()` — 木板 6 +
  纤维 4 + 废铁 2，主线建造表行引用防漂移。
- `static constexpr float ALDFishTrap::SuggestedMaxHealth = 160.f`
- `bool CanDemolish() const` — 笼内无鱼且无饵才可拆。
- `FString GetDemolishBlockReason() const` — 拆除被拒中文原因，可拆为空。
- `static const TArray<FLDPreviewPartLayout>& GetPlaceholderPartLayouts()`
  — 本体/ghost 共用占位布局表。

交互/玩法（本类不直接碰背包，扣包/入包由集成方做）：

- `bool Interact(AActor* Interactor)` — 距离内广播
  `OnTrapInteractRequested`，集成方按修理 > 收鱼 > 投饵/下笼分发。
- `FText GetStatusText() const` / `GetInteractPrompt() const` — HUD 文案。
- `bool TryLoadBait(ELDFishTrapBaitType BaitType, AActor* Interactor)`
  — 投饵（`RawMeat` 扣 `MeatBaitCount`=1 / `Herb` 扣
  `HerbBaitCount`=2，集成方先扣包、失败全额退回）；已有饵/满仓
  返回 false 不改状态；成功自动下笼。
- `bool TryDeploy(AActor* Interactor)` — 无饵下笼。
- `bool TryStow(AActor* Interactor)` — 无鱼无饵时收笼停表。
- `int32 TryTakeFish(int32 MaxUnits, AActor* Interactor)` — 返回
  **实际收走条数** `min(笼仓, MaxUnits)`；满包时集成方传
  `CapacityFor(FishItemId)` 结果（0 即不收、剩余留笼），拿到
  返回值后 `AddItem(FishItemId, 返回值)`，入包若仍有剩余经
  `AddStoredFish(剩余)` 退回笼仓。
- `int32 AddStoredFish(int32 Units)` — 入包剩余退回/调试注货，
  钳笼仓上限，返回实际加入条数。
- `void SimulateSeconds(float Seconds, bool bIgnoreBroken = false)`
  — 快进模拟（离线结算/调试/自动化验证），与定时器同口径。
- `bool RefreshPauseState()` — 修理后立即对齐暂停状态。

环境注入（集成方调用，本类不自查全局季节/天气系统）：

- `void SetAcidRainActive(bool bActive)` / `bool IsAcidRainActive() const`
  — 酸雨开关，酸雨期间到轮渔获作废。
- `void SetCatchChanceMultiplier(float Multiplier)` /
  `float GetCatchChanceMultiplier() const` — 季节/天气倍率（钳 0..3）。
- `float GetEffectiveCatchChance01() const` — 当前饵档实际单轮概率。

状态查询：`GetStoredFishCount()`、`GetBaitType()`、
`GetBaitRemainingSeconds()`、`HasBait()`、`IsDeployed()`、`IsFull()`、
`GetCatchProgress01()`、`GetSecondsUntilNextCatch()`、`IsBroken()`、
`IsPaused()`（破损或满仓；酸雨不暂停）。

委托：`OnTrapInteractRequested`、`OnBaitLoaded`、`OnFishTaken`、
`OnFishCaught`（中鱼，带笼内条数）、`OnCatchVoidedAcidRain`（酸雨
作废）、`OnPausedChanged`、`OnTrapStateChanged`。UI/音效听委托，
不轮询。

存档：`FLDFishTrapSaveData ExportState() const` /
`void ImportState(const FLDFishTrapSaveData& Data)`，字段含 TrapId、
位置/朝向、耐久、饵料种类/剩余时长、本轮进度、笼内鱼数、是否
已下笼（见 §5.3 旧档兼容）。

## 5. 集成记录（主线已集成，存档 v43 批）

> 以下五项均已落盘（2027-01-01 主线集成线），原文建议保留作口径依据，
> 每小节首行标注实际接法。未编译/真机未验声明见 §6 不变。

### 5.1 建造表

✅ 已集成：建造表 FishTrap 行引用 `BuildCosts()`+`SuggestedMaxHealth`、PieceClass 指 `/Script/LastDawn.LDFishTrap`，拆除守卫三分支之一、ghost 走布局表；摆放不做水域校验（建造系统暂无水域判定，先放行靠玩家自选河湾）。

建造构件表加 FishTrap 行：造价引用 `ALDFishTrap::BuildCosts()`、
耐久 `SuggestedMaxHealth`、PieceClass 显式指本类 C++ 路径
（`/Script/LastDawn.LDFishTrap` 以实际模块路径为准）；拆除守卫查
`CanDemolish()` / `GetDemolishBlockReason()`；ghost 实形走
`GetPlaceholderPartLayouts()`。摆放建议限制在水边（与钓点同水域
判定口径，若建造系统暂无水域校验则先放行、靠玩家自选河湾）。

### 5.2 主角交互分发

✅ 已集成：`HandleFishTrapInteractRequested` 按破损修理>收鱼（满包留笼）>投饵（生肉优先、草药次之，先扣包失败退回）>无饵下笼/收笼分发，Toast Normal 不弹窗。

主角 `Interact()` 射线命中本笼 HitBox 后调 `Interact()`，绑
`OnTrapInteractRequested` 按优先级分发：破损修理 > 收鱼
（`CapacityFor("RawFish")` 后 `TryTakeFish`，满包传 0 剩余留笼，
Toast 提示）> 投饵（背包有 RawMeat 优先扣 1 投生肉饵，否则
Herb >= 2 扣 2 投草药饵，`TryLoadBait` 返回 false 全额退回；
两种饵都无则 `TryDeploy` 无饵下笼，已下笼无饵再交互 `TryStow`
收笼）。反馈走 Toast Normal，不弹窗；战斗按钮/物品栏不受影响。

### 5.3 存档接入与旧档兼容

✅ 已集成：存档升 v43，`WorldData.FishTraps` 收集按 TrapId 去重、恢复仅 `LoadedSaveVersion >= 43` 对号、旧档 <43 整段跳过，顺序在建造 Import 之后。

随当期存档版本升版：`FLDWorldSaveData` 加
`TArray<FLDFishTrapSaveData> FishTraps`；收集侧全图按 TrapId 去重
`ExportState()`（空笼同样入档），恢复侧仅当
`LoadedSaveVersion >= 接入版本` 且数组非空才按 TrapId 对号
`ImportState()`，且在建造组件 `ImportFromSave` 之后（自建笼按
建造记录同坐标重生、派生同一 TrapId）。**旧档兼容**：旧版本存档
无此字段/数组为空时整段跳过，捕鱼笼保持关卡初始空笼未下笼，不拿
默认值覆盖活状态；新档读旧笼同理。离线渔获不结算，饵效/进度存
剩余值本身、读档继续。酸雨开关与倍率不入档，读档后集成方按当刻
天气/季节重新注入（`SetAcidRainActive` /
`SetCatchChanceMultiplier`），未注入前按无酸雨、倍率 1 运转。
渔获推进不标脏，投饵/收鱼/下笼/收笼已在本类内 `MarkDirty`。

### 5.4 关卡河湾预置

✅ 已集成：`create_main_level.py` 预置 FishTrap_River_01 于两钓点之间岸线 (-5450,-8000) yaw=-90（+X 朝水），managed tag 幂等、保留名单与校验 FAIL 项已同步；未在编辑器实跑、站位待 PIE 核对。

关卡生成脚本在河湾钓点旁预置 1~2 台捕鱼笼作玩法示范：填唯一
TrapId（如 `FishTrap_River_01`），yaw 朝河（本地 +X 朝水面、
浮标入水侧），落点在岸线可达处（交互距离 350cm 内能站人）。
预置笼初始空笼未下笼，玩家投饵才开始判定，不预置饵/鱼防读档
刷回（空笼入档口径见 §5.3）。

### 5.5 环境注入接线

✅ 已集成（酸雨）：GameMode 既有 1 秒节拍 `SyncFacilityEnvironment` 低频比对注入 `SetAcidRainActive`（覆盖生成/读档/边沿，不每帧轮询）；季节倍率未接、默认 1（见状态头）。

天气系统酸雨起止时对全图捕鱼笼调 `SetAcidRainActive`；季节/天气
变化时算倍率调 `SetCatchChanceMultiplier`（建议值见 §2）。两处
均为事件驱动注入，不要逐帧/逐秒轮询全图笼子。

## 6. 未验声明

**未编译、未打包、真机未验**：本机无 UE 环境，本线只落 C++ 骨架与
本文档；概率/时长/造价均为骨架值，须首次云构建出包后在 REDMI
真机实测（投饵/收鱼触摸交互、满仓/破损/酸雨三路暂停与作废、
存档读档恢复、默认均衡档帧率发烫）再调数值。不得以本文档或
文件数宣称捕鱼笼已能玩。

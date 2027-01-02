# 无线电求救事件（Distress Signal）

白天随机时段、七区之一有幸存者被感染者围困并发出无线电求救：
玩家收到 Toast + 小地图信号标记，限时赶到清围或交互救援，
成功得旧世币+材料包、营地人口 +1；超时/幸存者死亡事件失败、
无惩罚。末世生存对标《明日之后》救援类随机事件，只借玩法不抄素材。

实现：`Source/LastDawn/World/LDDistressSignal.h/.cpp`（单 Actor
调度器+幸存者本体，仿空投 `ALDAirdropEvent` 范式）+
`UI/LDMinimapWidget` 信号标记（大地图内嵌小地图同享）。
**未编译验证**（本机无 UE 环境），数值均为骨架值待真机手玩调。

## 玩法流程与数值（骨架值，待真机手玩调）

1. **排期**：待机期 30s 一拍检查（`ScheduleCheckSeconds`）。
   白天窗口游戏时 8:00~16:00（`WindowStartHour/WindowEndHour`）
   内每拍 12% 概率触发（`TriggerChancePerCheck`，窗口约 13 拍、
   约 81% 在保底前触发）；15:00（`GuaranteedHour`）后当日保底
   触发。**每日至多 1 次、同一时间至多 1 个、血月日不触发**
   （`ALDBloodMoonManager::IsBloodMoonDay`；关卡无血月管理器时
   按非血月处理并警告一次）。无昼夜系统不猜白天、顺延检查。
2. **信号点**：七区据点（`ALDZoneStronghold`，`ZoneId` 非空）
   随机一区，圆心 8m（`SignalOffsetRadius`）内偏移落点、地面
   射线贴地（陡坡/高差过大换角度，8 次失败退回圆心）。已清剿
   区也可触发。触发即 Toast Normal「收到求救信号：{区}方向有
   幸存者被围困」+ 无线电日志行（见接线点 3）+ 小地图信号橙
   同心菱形标记（发现即上图）。
3. **围困**：围困怪 3~6 只（`BesiegerCountMin/Max`，每 3 天 +1
   封顶），走集成方生成回调（接线点 2），不注册进据点、不影响
   清剿判定。幸存者血量 120（`SurvivorMaxHealth`），围困怪存活
   期间按存活比例掉血，满围 0.6/s（`SurvivorDrainPerSecond`，
   约 200s 归零）；清掉一部分即减速。
4. **救援判定**：限时 240s（`RescueSeconds`，真实时间）。
   玩家到场清掉全部围困怪（且玩家在信号点 30m
   `ClearCheckRadius` 内）或与幸存者交互（`Interact`，距离
   350cm 与搜刮点对齐）即成功。超时或幸存者血量归零失败：
   Toast 明说（「求救信号已中断：…」）、无惩罚，围困怪留在
   原地成环境压力（生命周期归生成方）。
5. **奖励（二选一已定：营地人口 +1，不走游商声望**——声望是
   交易专属口径，救援涨交易声望语义不对）：
   - 旧世币+材料包（下表）走 `OnRewardRequested` 委托入包，
     满包溢出留待发清单不吞，幸存者留原地 120s
     （`RewardClaimSeconds`）补领窗口，腾包再交互补发；
   - 人口 +1 走 `ULDCampPopulationComponent` 既有接口：营地
     中心 4~9m 随机落点生成常驻居民 Actor（占位拼装人体 +
     `ULDCampNpcComponent`，唯一 `NpcId=NPC_RESCUED_D<天>_<序>`），
     组件自动注册进登记簿，人口随重算写入 `camp_population`。

## 奖励表（默认，`RewardTable` 非空时覆盖）

| 物品 | 数量 | 说明 |
|---|---|---|
| 旧世币 `OldCoin` | 60 | `LDItems::OldCoinItemId()` |
| 废铁 `Scrap` | 12 | 材料包 |
| 木板 `Plank` | 8 | 材料包 |
| 绷带 `Bandage` | 2 | |
| 熟食 `CookedFood` | 2 | |

量级对标每日委托一轮、略高于空投单箱（赶路+清围风险更高）。信号塔完好开机通电时全行 +50%（90/18/12/3/3，待发清单生成时一次性放大、补领不重复加成，见 Docs/RadioTower.md）。

## 视觉占位（程序化拼装，无新素材）

引擎基础形（Cube/Cylinder/Sphere）+末世色染色：正常人类幸存者
（暖赭夹克躯干+肤色头+深灰裤腿，与感染者明显区分，不做僵尸样）
右臂上举求救、1s 拍挥手脉动；信号橙地面标记环。拼装件无碰撞、
不投阴影（默认均衡档阴影预算留给建筑/角色），交互靠 HitBox。
正式 CC0 人物模型批次替换拼装件，数值/交互口径不变。

## 手机预算（mobile-first）

- 不开 Tick：排期检查 30s 一拍、事件期 1s 一拍（掉血/清围判定/
  挥手脉动）、限时/补领窗口一次性定时器；待机期除 30s 检查外
  零常驻开销。选区只在触发那一拍遍历据点（至多七个）。
- 小地图标记搭既有 ≤2Hz 节流刷新（静态查询口
  `GetActiveSignalInfo`，同遗物包口径），无新 Tick/定时器；
  大地图内嵌小地图控件同享，无单独接线。
- Toast 走既有单槽 Normal、不弹窗；战斗按钮常驻、物品栏布局
  不受影响。默认均衡档数值即上表，极致档无额外开销项。

## 存档口径（事件态不进存档、防读档刷；居民 v32 落盘）

事件态不进存档（与酸雨/空投一致，分钟级事件态）。防读档刷用最小方案：触发当日即写剧情计数器
`distress_last_day=<DayCount>`（`ULDStoryComponent::SetCounter`，
随 `FLDStorySaveData.Counters` 既有结构落盘，与 `npc_dead_<Id>`
同套路）+ 累计救援计数器 `distress_rescued_total`。读档后当日
计数器已是当日则不再触发，当日名额不因读档/事件失败恢复。
拿不到 Story 组件时只靠内存锚点（读档防刷失效，日志警告）。

**居民持久化（v32 已修原已知缺口）**：营地居民 Actor 随
`WorldData.CampResidents` 落盘（NpcId/位置/Yaw/救回天数），
读档按存档重建、人口与居民实体对齐，不再回落；旧档 <32
整段跳过不重置当前会话居民。机制/字段/兼容/待验见
Docs/CampResidents.md。

## 集成接线点（2027-01-01 集成批已全部接通，未编译验证）

集成批已接：围困怪走 `ALDSpawnDirector::SpawnInfectedAtLocation`
公开口（池+Active 名额+精英选种、不注册据点、保护期免回收，
主角 `BindDistressSignalDelegates` 接回调，BeginPlay/HUD 流式
补绑/Interact 三路补接）；`OnDistressMessage` 转 HUD Toast
Normal（流式补绑同节拍）；`ULDRadioLogWidget::AppendLogEntry`
已补并转接 `OnRadioLogEntry`（追加行在现生成行之后显示）；
`OnRewardRequested` 主角逐项容量入包+`ConsumeReward`（满包留
待发补领）；Interact 射线+近距兜底均加求救分支（提示读
`GetInteractPrompt()`）；`OnDistressFinished` 未接成就（无对应
条目不编造，绑定处留注释）。未改 run_all_setup/preflight 计数、
未升存档版本。关卡摆放已落脚本：`create_main_level.py`
`_place_distress_signal()` 幂等摆 ×1（label/tag
`LD_DistressSignal`，锚点 (0,300,600)，重写
`camp_center`/`interact_range` 校正漂移）、`ld_validate_camp01.py`
`_check_distress_signal` 校验恰好 1 个真类（CampCenter 漂移
WARN）、`ld_generate_camp01.py` FORCE_REBUILD 保留名单含本类/
label。三脚本已 `python3 -m py_compile` 通过（未在编辑器实跑）。

### 1. 谁生成：关卡摆一个（已落脚本）

关卡恰好 1 个 `ALDDistressSignal`（单例守卫停用误摆的第二个）。
摆放位置只是编辑器锚点，待机隐藏、触发时瞬移到信号点。

### 2. 围困怪生成回调（必须接，否则无围困怪）

`ALDSpawnDirector::SpawnInfectedAt` 是 private、无公开指定点
刷怪接口，本类不自己 Spawn 绕过对象池。主线二选一：
(a) 给 SpawnDirector 加公开口（如
`SpawnInfectedAtLocation(FVector, int32, TArray<AActor*>&)`，
内部走池+Active 名额+血月精英选种，不注册据点）；
(b) 集成方直接用关卡 `ALDObjectPool::Acquire` 刷感染者类。
然后在主角/GameMode 初始化处接：

```cpp
Distress->SetBesiegerSpawnCallback(
    [Director](const FVector& Loc, int32 Count) {
        // 在 Loc 周围 6~10m 环带刷 Count 只，返回 Actor 数组
    });
```

回调未接时事件照常进行（幸存者掉血、限时照走、救援靠交互），
日志警告一次。返回的怪被池回收/Destroy 后本类靠弱指针识别为
已清；存活判定查 `ULDSurvivalComponent::IsAlive`。

### 3. Toast + 无线电日志 + 奖励入包（主角/HUD 绑委托）

仿空投接线（`HandleAirdrop*` 同位置加）：

- `OnDistressMessage` → HUD `ShowToast(Message)`（Normal，
  不弹窗）。未绑时消息只落日志。
- `OnRadioLogEntry` → 电台日志数据源。**查实**：
  `ULDRadioLogWidget` 现无追加数据入口（`RefreshAll` 按游戏
  状态现生成日志行），故本批只预留委托；集成方需给电台面板
  补 `AppendLogEntry(FText)`（或 HUD 暂存日志行、打开面板时
  注入），再把本委托转接过去。未绑时日志行只落 UE_LOG，
  不假装已写入面板。
- `OnRewardRequested(Event, Interactor)` → 逐项
  `Inventory->CapacityFor(ItemId)` 后 `AddItem`，入包成功件数
  回调 `Event->ConsumeReward(ItemId, Added)`；满包剩余留
  待发清单，补领窗口内玩家再交互会重广播本委托。
- `OnDistressFinished(Event, Result, ZoneId)` → 可选转成就/
  统计（`distress_rescued_total` 计数器已由本类维护）。
- `Interact` 分支：主角 Interact 射线命中 HitBox 后调
  `Distress->Interact(this)`（与搜刮点/空投同签名），提示文案
  读 `GetInteractPrompt()`；返回 false 时按提示 Toast。

### 4. 可选后续（不在本接线范围）

- HUD 边缘方向标记听 `OnPhaseChanged` + `GetSignalLocation()`；
- 正式 CC0 幸存者/居民模型与求救动画替换拼装件；
- 成就「雪中送炭」类条目听 `OnDistressFinished`。

## 验证清单（构建机/真机，集成后执行）

- [ ] C++ 编译通过（本机无 UE，未编译）；
- [ ] 编辑器跑 `create_main_level.py` + `ld_validate_camp01.py`，
      求救事件真类 ×1 校验通过；
- [ ] `ForceStartEventNow` 触发：信号点在七区之一、Toast 出现、
      小地图/大地图标记上图、围困怪刷出（回调接线后）；
- [ ] 清围成功 / 交互成功 / 超时失败 / 幸存者死亡四条路径；
- [ ] 满包救援：剩余物资补领窗口内可领、窗口结束消失；
- [ ] 人口 +1：登记簿 `camp_population` 增 1，居民在营地可见；
- [ ] 居民持久化：存档读档后居民重建、人口不回落（见 Docs/CampResidents.md 待验清单）；
- [ ] 当日二次触发被拒、血月日不触发、读档后当日不重刷；
- [ ] 真机横屏触摸交互、默认均衡档帧率/发烫无异常（事件期
      1s 拍 + 小地图 2Hz 节流，无新增常驻 Tick）。

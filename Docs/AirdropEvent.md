# 空投补给事件（Airdrop Event）

白天随机间隔在玩家周围投放一箱补给：先有地面标记+橙色信号
烟雾预警，补给箱挂伞下降，落地限时搜刮，搜空或超时消失。
对标《明日之后》空投玩法，只借玩法不抄素材。

- 代码：`Source/LastDawn/World/LDAirdropEvent.h/.cpp`
  （`ALDAirdropEvent`，单 Actor 同时是调度器与补给箱本体）
- 状态：**已集成接线、未编译/未真机验**（本机无 UE5 工具链）。
  集成批已按「集成接线点」清单落地：关卡脚本幂等摆放恰好
  一个、校验脚本恰好一个校验、主角 Interact 空投分支+
  `HandleAirdropLootRequested` 入包、`OnAirdropMessage` 转
  既有 Toast；存档不升版。编译/真机验证清单见文末，跑通前
  不宣称空投已能在游戏里触发。

## 玩法流程与数值（骨架值，待真机手玩调）

| 环节 | 口径 | 默认值 |
|---|---|---|
| 排期 | 白天随机间隔；首投延迟与每轮间隔分开掷 | 首投 240~420s，之后每轮 420~780s（真实时间） |
| 夜晚 | 排期到时是夜晚不投，90s 短重试顺延到白天，不重掷整段间隔 | `RetryDelaySeconds=90` |
| 选点 | 玩家为圆心环带随机点，避开营地安全区，地面射线定高 | 环带 60~120m；安全区圆心 `CampCenter`（默认原点）半径 25m |
| 预警 | 地面信号标记+橙色烟雾先行，Toast 报距离 | 25s |
| 下降 | 箱体挂伞自 90m 缓降，轻微摆动，落地对准标记中心 | 18s（约 5m/s） |
| 落地 | 可交互搜刮，烟雾继续指引；超时整箱消失 | 600s |
| 搜空 | 掀盖示意，2.5s 后消失并排下一轮 | — |
| 同屏上限 | 单 Actor 复用+同世界单例守卫 | 最多 1 轮 |

节奏依据：一天 1200s（`ALDGameMode::DayLengthSeconds`）、
6~19 时为昼（`ALDDayNightCycle::DawnHour/DuskHour`），白天
约 650s 真实时间；默认间隔大致每白天一次上下。已落地的箱子
跨入夜不强制消失，仍按落地超时走——夜里去拿是玩家自己的
风险抉择。关卡无昼夜系统时不猜白天：顺延重试并只警告一次。

选点细节：至多 12 次采样；落点进营地安全区、地面射线命中
陡坡（法线 Z<0.55）或与玩家脚下高差 >15m（屋顶/悬崖/深谷）
换点；射线无命中退回玩家脚下高度（平地骨架关卡口径）。
12 次全失败本轮顺延 90s 重试，不作废。已知粗糙点：低矮屋顶
（高差 ≤15m）可能成为落点，箱子落在屋顶上玩家够不着时只能
等超时——正式关卡地形定型后如频发，再加「落点可达性」校验。

## 掉落表（默认，`LootTable` 非空时覆盖）

全部 ItemId 已核对物品表登记（`Systems/LDItemTypes.cpp`
`DefaultDefs`），不编造新物品。丰厚度高于补给箱搜刮点
（限时+赶路的回报）：

| ItemId | 概率 | 数量 |
|---|---|---|
| CookedFood 烤食 | 100% | 1~2 |
| CleanWater 净水 | 100% | 2~3 |
| Bandage 绷带 | 90% | 2~3 |
| Ammo_556 | 65% | 10~24 |
| Ammo_9mm | 55% | 8~18 |
| Ammo_12g | 40% | 4~8 |
| DisinfectantBandage 消毒绷带 | 50% | 1~2 |
| AntiInfectionSerum 抗感染药剂 | 35% | 1 |
| AntiRadPill 抗辐射片 | 25% | 1~2 |
| GasCan 汽油桶 | 30% | 1 |
| OldCoin 旧世币 | 60% | 8~20 |
| Scrap 废铁 | 65% | 5~10 |
| ExtendedMag 扩容弹匣 | 16% | 1 |
| RedDotSight 红点瞄具 | 13% | 1 |
| Suppressor 消音器 | 9% | 1 |
| Scope4x 4倍镜 | 5% | 1 |
| DrumMag 弹鼓 | 4% | 1 |

未登记 Id 掷骰时跳过并警告；全表没掷中保底首个合法行，
整表无合法行保底废铁 x5 并报错（口径同搜刮点 `RollLoot`）。
全中时总负重偏高（废铁/汽油桶），满包留剩余、超时消失是
预期取舍。

## 视觉占位（程序化拼装，无新素材）

引擎基础形（Cube/Cylinder/Sphere）18 件拼装+末世色染色，
非白膜：军绿箱体+旧木箱盖+双绑带+暗红十字标、赭橙伞盖+
四伞绳、信号橙地面圆盘+土黄内圈、5 团橙灰烟雾球循环上升
（地面至约 12m）。信号橙是唯一高饱和色，专供 60~120m 外
辨识。拼装件无碰撞、不投阴影；交互/防穿靠 `HitBox`
（Visibility+Pawn，下降/落地期开启）。蓝图已给某件指定
网格时不覆盖该件，正式网格/粒子批次替换拼装件即可，数值
与交互口径不变。已知粗糙点：烟雾是不透明球体（无透明材质
不硬做 alpha）、无投放飞机与音效、伞绳角度为近似。

## 手机预算（mobile-first）

- **无常驻 Tick**：排期/预警/落地超时/搜空收尾都是一次性
  定时器；视觉步进只在事件进行期跑（下降 0.1s 一步、预警/
  落地 0.5s 一拍），待机期零常驻开销。
- 同屏最多 1 轮：单 Actor 复用（隐藏→瞬移落点→隐藏），
  不生成/销毁、不走对象池；误摆第二个自动停用并警告。
- 选点至多 12 次采样+射线，只在触发那一拍；昼夜判定只在
  排期到时读一次 `IsNight()`，不轮询昼夜边沿；昼夜系统
  弱引用缓存，不每拍扫描。
- 18 件基础形+每件一个缓存 MID，默认均衡档（约
  1920×864~2218×1024 动态、近景 2K、阴影 2048、目标
  60 帧不烫）下绘制开销可忽略；无阴影投射、不占阴影预算。
  极致档数值不冒充默认体验，本系统两档行为一致、无档位
  分支。

## 集成接线点（集成批已照此落地，未编译验证）

### 1. 谁生成：关卡摆一个（推荐）

在主关卡摆 **一个** `ALDAirdropEvent`（摆放位置只是编辑器
锚点，事件触发时瞬移到落点，建议摆营地附近方便在 Outliner
找，命名如 `LD_AirdropEvent`）。关卡生成脚本
`Tools/EditorScripts/create_main_level.py` 需同步加一条摆放
记录，校验脚本 `ld_validate_camp01.py` 可加「恰好一个」
检查。不要在 GameMode 里运行时生成——关卡预置与刷怪导演/
昼夜系统同口径，蓝图子类调参也方便。

摆好后核对两个配置与关卡现状一致：

- `CampCenter/CampSafeRadius` 须与关卡里 `ALDSpawnDirector`
  填同一组值（默认原点/2500cm），否则空投可能落在刷怪
  安全区口径之外的地方；
- 关卡须已有 `ALDDayNightCycle`（骨架自带），否则事件
  永远顺延不投（日志警告一次）。

### 2. Interact 分支：主角加一条（仿搜刮点分支）

`Source/LastDawn/LDPlayerCharacter.h/.cpp`：

- 前置声明 `class ALDAirdropEvent;`，.cpp 加
  `#include "World/LDAirdropEvent.h"`；
- `Interact()` 射线命中循环里，紧挨搜刮点分支后加空投
  分支（先绑委托再调，返回 false 时 Toast 提示状态，
  不回落采集其后采集物）：

```cpp
if (ALDAirdropEvent* Airdrop = Cast<ALDAirdropEvent>(HitActor))
{
    Airdrop->OnLootRequested.AddUniqueDynamic(this,
        &ALDPlayerCharacter::HandleAirdropLootRequested);
    if (!Airdrop->Interact(this))
    {
        ShowMotorcycleActionFeedback(
            Airdrop->GetInteractPrompt().ToString(), true);
    }
    return;
}
```

- 新增 `HandleAirdropLootRequested(ALDAirdropEvent* Event,
  AActor* Interactor)`：照抄 `HandleScavengeRequested` 的
  逐项 `CapacityFor` 预检+`AddItem` 入包+`ConsumeLoot`
  扣箱内剩余+汇总 Toast，仅把 `Point` 换成 `Event`、
  文案「搜刮空投补给箱：…」「背包已满，剩余物资留在
  箱里，超时前腾出空间再来」。满包不吞、剩余留箱口径
  与搜刮点完全一致，不走 GrantItems 溢出暂存。

战斗按钮常驻、物品栏布局不受影响（只多一条射线分支）。

### 3. Toast：绑事件消息委托

主角 `BeginPlay` 里找关卡中的空投 Actor 并绑定（或由
GameMode 绑定转发，二选一，不要两边都绑导致双 Toast）：

```cpp
if (ALDAirdropEvent* Airdrop = Cast<ALDAirdropEvent>(
        UGameplayStatics::GetActorOfClass(this,
            ALDAirdropEvent::StaticClass())))
{
    Airdrop->OnAirdropMessage.AddUniqueDynamic(this,
        &ALDPlayerCharacter::HandleAirdropMessage);
}
```

`HandleAirdropMessage(ALDAirdropEvent*, FText Message)`
转既有单槽 Toast（`ShowMotorcycleActionFeedback(Message.
ToString(), true)` 或 HUD `TouchHUD->ShowToast`，Normal
风格不弹窗，与成就/伙伴犬消息同通道）。消息共三条：预警
（报约多少米外橙色烟雾）、落地、超时消失；搜刮汇总由
第 2 步的 handler 发，不重复。未绑定时消息落日志，全流程
仍可见。注意：空投 Actor 若随流式子关卡晚加载，BeginPlay
时可能找不到——主关卡预置则无此问题；若改流式摆放，绑定
需改到子关卡加载完成回调。

### 4. 存档：不需要（明确不进存档）

空投是瞬时事件，**不新增存档字段、不升存档版本**：读档后
Actor 按首投延迟重新排期，读档前未搜的空投不恢复；已入包
物资照常随背包落盘（背包侧标脏，本类不标脏）。若后续想
做「读档保留已落地空投」，需在 `FLDWorldSaveData` 加
阶段/落点/剩余物资/剩余秒数并升版本，属单独批次，不要
顺手塞进本接线。

### 5. 可选后续（不在本接线范围）

- HUD 边缘方向标记：听 `OnPhaseChanged` 显隐、读
  `GetDropLocation()` 算方向，事件结束自动隐藏；
- 成就「天降补给」（`ACH_AirdropLooted`，首次搜空空投解锁，
  成就总数现 16）：成就表与事件源已落代码——本类新增委托
  `OnLootEmptied`，`ConsumeLoot` 把箱内扣到空的那一刻广播
  （每轮至多一次；满包只搜走一部分不广播、落地超时消失不
  广播），成就组件新增 `NotifyAirdropLooted()`（无参
  `TryUnlock` 幂等，重复搜空不重复弹；不新增存档字段、不升
  存档版本，解锁走既有 `AchievementData.UnlockedIds`；空投
  不进存档、无读档补解锁，上线前搜空过的玩家下次搜空即解锁）。
  **主角侧绑定已接（2027-01-01 集成批，未编译验证）**：
  `ALDPlayerCharacter` 在绑 `OnLootRequested` 的同两处
  （Interact 分支补绑、BeginPlay 预绑）并列
  `OnLootEmptied.AddUniqueDynamic` 到
  `HandleAirdropLootEmptied`，回调里调
  `Achievement->NotifyAirdropLooted()`。注意广播在逐项 `ConsumeLoot`
  循环内、搜刮汇总 Toast 之前，成就 Toast 会被汇总覆盖
  （单槽 Toast 已知口径，成就记录/面板不受影响）。未编译/
  真机未验；任务计数仍未做。
- 音效：预警/落地时在消息 handler 旁播提示音，走
  `LDAudioManager` 既有通道。

## 验证清单（构建机/真机，集成后执行）

1. 编译通过后关卡摆一个 Actor，蓝图/控制台调
   `ForceStartEventNow()`：标记+烟雾出现、Toast 报距离，
   25s 后箱体挂伞下降，落地 Toast，烟雾持续。
2. 落点在玩家 60~120m 环带内、不进营地安全区；白天排期
   自动触发，夜里排期到时不投、次日白天补投。
3. 落地交互搜刮：物资逐项入包、汇总 Toast 正确；满包时
   剩余留箱、腾包后可再搜且不解锁成就；搜空掀盖并消失、
   排下一轮，首次搜空解锁成就「天降补给」（主角侧
   `OnLootEmptied` 绑定已接、编译后验，成就面板可见；重复搜空
   不重复弹）。
4. 落地 600s 不搜：超时消失 Toast，未拿物资不入包。
5. 关卡误摆两个 Actor：第二个停用并警告，只有一轮空投。
6. 默认均衡档真机：事件全程帧率/发烫无异常（无 Tick、
   18 件基础形，预期零感知），横屏全屏下 Toast 不遮
   战斗按钮与物品栏。

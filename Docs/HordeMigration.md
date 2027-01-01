# 尸潮迁徙事件（Horde Migration）

白天一股尸群沿路线从地图一侧穿到另一侧：提前预警（Toast + 电台日志 +
地图标记方向），玩家可避开让它穿过消散，也可拦截整股清剿拿旧世币+材料。
与夜袭/血月（夜里冲营地）、无线电求救（定点围困救援）区分——本事件不冲
营地、不主动锁玩家。末世生存对标《明日之后》尸潮类随机事件，只借玩法
不抄素材。

实现：`Source/LastDawn/World/LDHordeMigrationManager.h/.cpp`（单 Actor
调度器，无可见本体）+ 主角委托接线 + 刷怪导演两个公开口 + 酸雨/求救
反向互斥守卫各一行。**未编译验证**（本机无 UE 环境），数值均为骨架值
待真机手玩调。

## 玩法流程与数值（骨架值，待真机手玩校准）

1. **排期**：待机期 30s 一拍检查（`ScheduleCheckSeconds`）。白天窗口
   游戏时 9:00~14:00（`WindowStartHour/WindowEndHour`）内每拍 3.5%
   概率触发（`TriggerChancePerCheck`，窗口约 8 拍、单日约 25%），
   **无保底**。每日至多 1 次、两股间隔 DayCount 差 ≥2
   （`MinDayGap`）、第 3 天前不触发（`FirstEligibleDay`）、血月日不
   触发。季节修正：概率乘四季 `GetInfectedSpawnMultiplier`
   （夏 1.15 更频、冬 0.8 更稀），只缩放概率不抬同屏上限。
2. **同日互斥**（白天大事件一天至多一场，先触发者占名额）：
   - 尸潮触发前查：寒潮 `HasColdSnapOnDay`、求救计数器
     `distress_last_day`、酸雨 `ALDWeatherSystem::HasAcidRainOnDay`
     （含预告期）+ `IsAcidRaining`。
   - 反向守卫：酸雨调度 `MaybeScheduleAcidRain` 与求救排期
     `HandleScheduleCheck` 各加一行查 `HasMigrationOnDay`——尸潮先
     触发时当日不再掷酸雨/发求救信号（求救保底同日让位）。
   - 寒潮黎明掷骰先于尸潮窗口，无需反向守卫。
3. **预警**：触发即 Toast「尸潮预警：一股尸群正从{方位}穿过地图，已标
   在地图上，可避可打」+ 电台日志（天数/方位/约只数），60s
   （`WarningSeconds`）后尸群入图。方位按入口相对营地（+X 北 +Y 东）
   八方位。
4. **路线**：随机行进方向 + 距营地中心 35~55m 偏置的直线
   （`RouteCampClearanceMin/Max`，不穿营地安全区 25m），与可玩区
   方形边界（`MapHalfExtent` 95m）求交取入口/出口，中间 2 个途经点
   四等分、逐点地面射线贴地。穿行长度不足 100m 的角部短线重掷方向
   （至多 8 次）。
5. **尸群规模**（按同屏上限封顶，绝不 `TriggerSurge` 抬上限）：
   期望 = round(上限 × 2/3) + 每 7 天 +1（至多 +2），钳 [4, 上限-2]。

   | 画质档 | 白天上限 | 尸群只数 |
   |---|---|---|
   | 流畅 | 8 | 5（后期 6） |
   | 均衡（默认） | 12 | 8（后期 10） |
   | 极致 | 16 | 11（后期 13） |

   生成走 `ALDSpawnDirector::SpawnInfectedAtLocation`（对象池、入
   Active 名额、满员先回收环境怪腾位、不注册据点不影响清剿判定），
   入口 6~10m 环带刷出、横向散布 ±7m。保护期覆盖穿行上限+120s，
   穿行期每 30s 续期（`RenewEventProtection`），防远处成员被距离
   回收进池复用。实际刷出少于期望时按实际数结算；刷出 0 只按
   `SpawnFailed` 收尾（Toast 明说、无奖励不惩罚、当日名额已占用）。
6. **迁移行为**（复用既有 AI，不改 AI 文件）：巡逻态 +
   `AttractToLocation`（噪音吸引同口径），管理器 1s 一拍给巡逻态
   成员续吸引到当前途经点（12m 内推进下一点）。巡逻态不主动锁
   玩家：玩家进入既有昼间视距（22m × 潜行倍率）才转 Chase/Attack。
   玩家开火打伤任一成员（1s 拍查血量下降）整股被激怒 45s
   （`ProvokeSeconds`）：巡逻态成员吸引目标改玩家位置（70m
   `ProvokeAttractRadius` 内），进视距转追击；无新伤害到期平息、
   恢复路线。玩家拉开脱战后尸群继续穿行，不死追全图。
7. **结束判定**：
   - **整股清剿**（击杀数 == 刷出数）→ 发奖励（下表）。
   - **穿过消散**：成员到达出口（巡逻态、距出口点 12m 内）逐只回收
     进池；全部或死或走 → `Passed`，不惩罚（部分击杀的正常掉落
     照常，整股奖励不发）。
   - **超时**：穿行超 720s（`MaxMigrationSeconds`，防卡死兜底非
     玩法限时）→ 距玩家 60m 外成员回收、近身成员留作环境压力
     （保护期停续，导演按距离/尸体口径回收），不惩罚。
   - **卡住兜底**：巡逻态、玩家 40m 外、25s 几乎没挪动先重吸引下
     一途经点，再卡住按掉队消散回收（计穿过侧），防占池名额泄漏。

## 奖励表（默认按刷出数缩放，`RewardTable` 非空时覆盖为固定表）

| 物品 | 数量 | 均衡档 8 只 |
|---|---|---|
| 旧世币 `OldCoin` | 8 × 只数 | 64 |
| 废铁 `Scrap` | 1 × 只数 | 8 |
| 木板 `Plank` | 只数/2（至少 1） | 4 |

量级对标求救一轮（旧世币 60+材料包），整股清剿风险更高略高一线。
走 `OnRewardRequested` 待发清单：主角逐项查 `CapacityFor` 入包后
`ConsumeReward` 扣清单，**满包不吞**——剩余每 20s
（`RewardRetrySeconds`）静默重试（`bIsRetry=true`，无入包不刷
Toast），腾包后自动入包；首次发放满包 Toast 明说待领。

## 接线点（已接通）

1. **生成**：关卡可摆 `ALDHordeMigrationManager`×1；没摆时
   `ALDGameMode::BeginPlay` 自动生成（同血月管理器口径）。误摆两个
   时运行时单例守卫停用后认领的。`CampCenter` 默认原点，与导演/求救
   同一组值，关卡脚本显式摆放时写同一组。
2. **主角**：`BindHordeMigrationDelegates` 绑消息（单槽 Toast
   Normal）/电台日志（`ULDTouchHUDWidget::AppendRadioLogEntry` 公开
   入口，面板未建先建隐藏实例存行）/清剿奖励三委托。管理器
   BeginPlay 自补绑 + 排期/事件拍换 Pawn 补绑 + 主角 BeginPlay 扫描，
   三路 `AddUnique` 幂等。
3. **刷怪导演**：新增公开口 `RecycleEventInfected`（事件怪提前回收
   腾名额）与 `RenewEventProtection`（保护期续期），均为最小追加，
   不改既有调度/上限口径。
4. **互斥反向守卫**：`LDWeatherSystem::MaybeScheduleAcidRain`、
   `LDDistressSignal::HandleScheduleCheck` 各一行查
   `HasMigrationOnDay`；天气系统新增 `HasAcidRainOnDay` 查询口。

## 地图标记（已由主线接进小地图/大地图，2027-01-01 集成批：暗血红方向箭头+尾迹点，豁免迷雾过滤）

查询口已提供，地图 UI 接线归主线（与地图迷雾线防撞）：

```cpp
// 小地图/大地图既有节流刷新里调用（同求救 GetActiveSignalInfo 口径）
FVector MarkerLocation, Heading;
int32 AliveCount = 0;
if (ALDHordeMigrationManager::GetActiveMigrationInfo(
        MarkerLocation, Heading, AliveCount))
{
    // 预警期 MarkerLocation=入口点、AliveCount=计划数；
    // 穿行期 MarkerLocation=存活成员质心、AliveCount=存活数；
    // Heading 为 XY 单位行进方向，画带方向的尸群标记
    // （建议锈橙/暗红箭头，与求救信号橙菱形区分）
}
```

事件结束返回 false，标记下一拍自动消失。`OnPhaseChanged` 委托也可
订阅做边缘标记显隐，不必轮询。

## 手机预算（mobile-first）

- 不开 Tick：排期 30s 一拍、预警一次性定时器、穿行期 1s 一拍
  （成员 ≤13 只查血量/AI 态/续吸引），待机期除 30s 检查外零常驻
  开销。成员移动/追击走感染者 AI 既有 0.2s 降频 Tick。
- 尸群占同屏名额内的既有实体预算（均衡档白天 12 中占 8~10），
  不抬上限、不新增光源/粒子/材质；默认均衡档
  （1920×864~2218×1024 动态、60 帧不烫）无额外渲染负载，热降级
  静默口径不变（本事件不感知温度、不弹窗）。
- Toast 走既有单槽 Normal；战斗按钮常驻、物品栏布局不受影响。

## 存档口径（事件态不进存档、防读档刷、不升存档版本）

- 触发当日即写剧情计数器 `horde_last_day`（随
  `FLDStorySaveData.Counters` 落盘，同 `distress_last_day` 套路）：
  读档后当日不再触发、间隔与同日互斥以计数器为准。计数器为准而非
  内存锚点取大值——读档回退旧档时锚点随档走。拿不到 Story 组件时
  只靠内存锚点（读档防刷失效，日志警告）。
- 累计计数器 `horde_cleared_total` / `horde_passed_total` 同路径
  落盘（成就/统计事件源，成就条目未加、将来在主角绑定处接
  `OnMigrationFinished`）。
- 待发奖励不进存档（同求救补领口径）：读档未领部分丢失，已入包
  物资随背包落盘。

## 未验项（如实标注）

- 未编译（本机无 UE）、无 APK、真机未验：刷怪/迁移/激怒/回收/奖励
  全链只经静态审计，数值待真机手玩回校。
- 导航网格覆盖：入口/出口贴地图边缘，成员 `MoveToLocation` 路径
  依赖关卡 NavMesh 覆盖路线全程；边缘无导航区时成员可能卡住走
  卡住兜底回收（计穿过），正式关卡装配时须确认 NavMesh 覆盖
  ±95m 或调小 `MapHalfExtent`。
- 地图方向标记未画（查询口已给，主线合并，见上节）。
- 关卡脚本（`create_main_level.py`）未加本管理器摆放项：靠 GameMode
  自动生成兜底；主线若要关卡显式摆放/校验脚本计数，另批补。

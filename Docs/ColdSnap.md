# 寒潮事件系统（LDColdSnapComponent）

2027-01-01 新增。只挂主角的玩家组件：低频白天天气事件，黎明后掷骰
触发、提前 60s 预告、持续约 300s 入夜前结束；露天额外降温（湿透
加重）、避风/室内/篝火半径内全停、露天移速轻微下降。**未编译验证**
（本机无 UE 环境），数值均为骨架值待真机手玩回校。**已集成**
（2027-01-01 集成批）：主角挂载、移速合成、HUD 小字/Toast、
酸雨反向互斥、雾色冷灰蓝、风声拉满/恢复均已按下方接线点接通；
寒潮专属风声资产已落盘并接线（见「寒潮专属风声资产与接线」节）；
未编译、未真机验，游戏内表现待首次构建实测。

## 实查结论（新增前既有实现）

| 系统 | 既有口径 | 本组件如何复用 |
|---|---|---|
| `LDDayNightCycle` | `DayCount/TimeOfDay/IsNight()`，`DawnHour=6`、`DuskHour=19`，`DayLengthSeconds=1200`；无黎明委托（血月管理器同因 2s 轮询边沿） | 10s 心跳读字段判黎明窗口掷骰，不改昼夜文件 |
| `World/LDBloodMoonManager` | `IsBloodMoonDay(Day)` 查询（酸雨调度同口径避让血月日） | 掷骰守卫查它，弱引用缓存+节流发现，找不到按非血月日处理 |
| `Systems/LDAcidRainComponent` | 同挂主角，`IsAcidRaining()`；由 `LDWeatherSystem::MaybeScheduleAcidRain` 在白天转雨时掷（20%/场雨、每日至多一场、血月日不触发） | 掷骰/开场/进行中三处查 `IsAcidRaining()` 互斥让位；反向守卫需主线补一行（见接线点 4） |
| `LDSurvivalComponent` | 体温 0~100、中性 50、≤20 失温扣血；夜降 0.03/s、淋雨降 0.04/s、白天回升 0.02/s；`AddBodyTemperature` 入口 | 降温经 `AddBodyTemperature` 只补差额结算，不直接扣血，冻伤走既有失温链 |
| `Systems/LDWetnessComponent` | `GetWetness01()` 0~1、`IsGettingWetFromRain()`；湿身降温上限 0.03/s 且只补差额；避雨射线头顶 +220~+1500cm `ECC_WorldStatic`；篝火列表 4s 缓存 | 只读湿身值加重寒潮目标降温；避风判定同参数自查射线+篝火 `GetWarmth01>0`，不写湿身值 |
| `World/LDWeatherVisuals` | 雾唯一写入方：血月 `SetBloodMoonFogTint01`、酸雨自查 `IsAcidRaining` 染黄绿灰（`AcidRainFogColor/Blend/Density`），混色在 `FogTargetFor` 内完成，档位/热降级缩放 `AcidRainEffectiveTint01` | 本组件绝不写雾，只给 `GetVisualTint01()`（已含档位/热缩放）供其 SlowPoll 自查混冷灰蓝，无双写 |
| 移速合成 | 感染/伤势/蹲伏以 `GetMoveSpeedMultiplier()` 供主角 Tick 合成 `MaxWalkSpeed`（`LDPlayerCharacter.cpp` 约 1045~1069 行连乘） | 同口径只给倍率接口，不写速度 |
| `Audio/LDAudioManager` | Catalog 有 `WindDayLoop/WindNightLoop` 风声循环槽，`SetWindIntensity(0~1)` 只调风声音量倍率（默认 0.7）；酸雨另有 `AcidRainLoop` 专属层顶替天气层 | 寒潮期风强 `SetWindIntensity(1)`/结束恢复（接线点 6）之外，已新增第 27 槽 `ColdSnapWindLoop` 专属风声顶替普通风声资产（见音频节） |

## 调度与数值口径

- 掷骰：`TimeOfDay` 在黎明窗口 [6:00, 8:00]（`DawnRollWindowHours=2`）
  内、一天至多掷一次（守卫拦截/没掷中都记 `LastRolledDay`）。
  睡过头/读档落正午当天不补掷。概率 `DailyChance01=0.12`（约每
  8 天一场，实际受下面守卫更稀）。
- 守卫（任一不过当天不触发）：`DayCount>=FirstEligibleDay=3`（开局
  两天不来，主线想改改 1）；距上一场 `DayCount` 差 `>=MinDayGap=3`
  （中间至少隔 2 个完整天）；非血月日；酸雨未在下；预告+全程装得
  下入夜前（正常 1200s 一天黎明窗口内必然装得下，`DayLengthSeconds`
  调短时兜底）。
- 预告：`WarningSeconds=60`，Toast Normal「寒潮将至——约 60 秒后
  寒风压境，找避风处或篝火」（不弹窗）；强度预爬升到 0.25 给雾色
  预热，降温不开。预告开始即记 `LastColdSnapDay`，反向互斥从预告
  期生效。预告期内酸雨开下/时刻跳入夜里则本场取消，Toast「寒潮
  散了——虚惊一场」。
- 持续：`DurationSeconds=300`（约半个白天，黎明后开场约正午结束），
  开场时按距入夜剩余真实秒数再钳，入夜前必结束；进行中被睡眠跳时
  拖入夜里则截断结束（`bEndedNaturally=false`）。强度 tau=8s 指数
  爬升，剩余 ≤`FadeOutSeconds=30` 时目标转 0 收尾淡出。
- 降温（只补差额/取最大值口径，与湿身统一）：寒潮目标降温率
  `=(0.05 + 0.025*Wetness01)*Intensity01` 点/秒；实际施加
  `=max(0, 目标 - max(露天淋雨?0.04:0, 0.03*Wetness01))`，即总
  降温 `=max(既有降温, 寒潮目标)`，永不与淋雨/湿身叠加翻倍；湿透
  加重含在目标值里。0.04/0.03 为镜像值
  （`AssumedRainCoolingPerSec/AssumedWetCoolingMaxPerSec`），改生存/
  湿身默认值须同步改这里。全程露天干身扣白天回升净约降 9 点
  （50→41），浑身湿透净约降 16 点（50→34），均高于失温阈值 20：
  单场寒潮冻不死人，逼避风/烤火；叠夜里淋雨后续才危险。
- 避风全停：头顶射线有遮挡（屋檐/室内）或点燃篝火取暖半径内
  （`GetWarmth01>0`，半径默认 700cm）或 `SetSheltered` 注入时，
  寒潮降温与移速惩罚全停（湿衣服自身失温仍由湿身组件结算）。
  无屋顶纯避风（墙后/山坳）射线检不出，靠注入覆盖。
- 移速：露天倍率按强度在 1 与 `ExposedMoveSpeedMultiplier=0.92`
  间插值，避风/篝火/非寒潮恒 1；与感染/伤势/蹲伏/涉水倍率连乘。
- Toast（Normal 不弹窗，节流 20s、关键节点强制）：将至/到了（分
  避风与露天两版）/露天挨冻警告（每场至多一次）/过去了/被酸雨压
  过去了/散了。HUD 小字 `GetStatusHintText()`：预告「寒潮将至 ·
  找避风处或篝火」、露天「寒潮 · 露天挨冻，找避风处或篝火」、湿透
  「寒潮 · 浑身湿透挨冻，立刻找篝火烤干」、避风「寒潮 · 避风中，
  别出去」、无事件空文本隐藏。

## 接口清单

- 入口：`StartColdSnap(InDurationSeconds)` 手动开场（跳过预告、
  入夜钳制、记账防次日自动再来；预告/进行中或已入夜返回 false）、
  `StopColdSnap()` 提前结束/取消预告。
- 查询：`IsColdSnapApproaching/IsColdSnapActive`、
  `GetWarningRemainingSeconds/GetColdSnapRemainingSeconds/
  GetColdSnapElapsedSeconds`、`GetIntensity01`（原始强度）、
  `GetVisualTint01`（已乘档位/热缩放，视觉直接用勿再缩放）、
  `IsExposedToColdSnap/IsSheltered`、`GetMoveSpeedMultiplier`、
  `GetLastColdSnapDay/HasColdSnapOnDay(Day)`（反向互斥守卫）、
  `GetStatusHintText`。
- 委托：`OnColdSnapApproaching(LeadSeconds)`、
  `OnColdSnapStarted(DurationSeconds)`、
  `OnColdSnapEnded(ActualDurationSeconds, bEndedNaturally)`、
  `OnExposureChanged(bExposed)`、`OnColdSnapMessage(FText)`。
- 注入：`SetSheltered(bool)/ClearShelteredOverride()`（同酸雨口径）。
- 自调度开关 `bAutoSchedule`：将来调度收归天气系统时关掉即可。

## 接线点（2027-01-01 集成批已全部接通，保留清单备查）

1. **主角挂载** `LDPlayerCharacter.h/.cpp`（仿 AcidRain 约 h:191-201、
   cpp:221）：前置声明 `class ULDColdSnapComponent;`；
   `UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category="Systems")
   ULDColdSnapComponent* ColdSnap;` + `GetColdSnap()`；
   构造 `ColdSnap = CreateDefaultSubobject<ULDColdSnapComponent>
   (TEXT("ColdSnap"));`，cpp 顶部 `#include "Systems/LDColdSnapComponent.h"`。
2. **移速合成** `LDPlayerCharacter.cpp` 约 1052~1067 行：仿
   `InfectionSpeedScale` 加
   `const float ColdSnapSpeedScale = ColdSnap ? ColdSnap->GetMoveSpeedMultiplier() : 1.f;`
   并乘进 `Move->MaxWalkSpeed` 合成式（`MaxWalkSpeedCrouched` 是否
   同乘由主线定，建议同乘口径一致）。
3. **HUD 小字+Toast** `LDTouchHUDWidget`（仿 `BindAcidRainComponent/
   RefreshAcidRainHintInternal/HandleAcidRainMessage`）：新增一行
   小字（建议酸雨小字下方），绑 `OnColdSnapMessage` 转
   `ShowToast(Message, 3.5f, false)`，小字轮询
   `GetStatusHintText()` 空文本隐藏；解绑防销毁后误弹。战斗按钮
   常驻不动，本组件不碰 HUD 布局。
4. **反向互斥** `LDWeatherSystem::MaybeScheduleAcidRain`：血月守卫
   旁加一行——主角 `ColdSnap && ColdSnap->HasColdSnapOnDay
   (DayNight->DayCount)` 时 return（寒潮日不再掷酸雨）。不接时
   本组件单侧让位兜底（酸雨开下寒潮提前结束），不会双叠，但会
   出现「寒潮被酸雨压过去」而非同日互斥，仍建议接。
5. **雾色** `LDWeatherVisuals`（仿酸雨三件）：SlowPoll/30Hz 更新里
   自查主角 `ColdSnap->GetVisualTint01()`（不要再乘档位/热缩放，
   组件已缩放）；`FogTargetFor` 混色建议冷灰蓝
   `FLinearColor(0.34, 0.42, 0.52)`、满强度混合比 0.7、密度地板
   0.016（略高于酸雨 0.014，寒潮雾更沉），参数按 `AcidRainFog*`
   同式新增 `ColdSnapFog*` 三字段。混色优先序建议：天气色 → 寒潮
   → 酸雨 → 血月（后混优先；三者调度互斥，万一同现血月最优先，
   与现有「酸雨先混、血月后混」一致）。不加粒子（寒风尘粒可选，
   预算走既有 `BudgetFor`，本批不要求）；环境光不染（血月管理器
   是光色写入方，避免双写）。
6. **音效**：风强由 GameMode 既有 1s 节拍调
   `LDAudioManager::SetWindIntensity(1.0f)` / 结束恢复 0.7
   （已接通）；专属风声资产与接线见下「寒潮专属风声资产与
   接线」节（2027-01-01 音频批已落盘接线，不再复用普通
   风声资产冒充寒潮声）。
7. **存档**：不接。事件态与掷骰锚点不进存档、不升版本（同酸雨）。

## 寒潮专属风声资产与接线（2027-01-01 音频批）

- 资产：`Content/Audio/Ambient/SC_ColdSnapWindLoop.ogg`，自制
  程序化（`Tools/generate_cold_snap_sfx.py`，确定性种子
  20270214，授权记录
  `Content/Audio/LICENSES/SC_ColdSnapWindLoop_SelfMade.txt`）。
  10.00 s 无缝循环、44100 Hz 单声道、105635 字节、RMS
  -21.0 dBFS、峰值 -6.8 dBFS（解码复测 -21.1/-6.6），与现有
  循环音同量级（白天风声 11.0 s/115481 字节、酸雨 8.0 s/
  86598 字节）。
- 听感与普通风声的区分：实测 `SC_WindDay` 能量集中
  400~1000 Hz、RMS 约 -24 dBFS、起伏平缓；寒潮层反着做——
  低频轰鸣底（带通约 60~320 Hz）+ 呼啸主体（280~850 Hz）+
  窄带哨音扫频 720~1080 Hz（寒风过缝隙的尖啸）+ 深阵风
  调幅（0.1/0.3 Hz 整数周期，逐秒 RMS 起伏约 6.7 dB，一阵
  阵扑面）+ 约 70 个稀疏冰碴细响小爆点。无缝：连续层等功率
  交叉淡化、哨音相位解析积分整数周期、离散点尾巴回绕，
  解码接缝采样差 0.013（正常采样差 p99.9 约 0.083），无爆音。
- Catalog：第 27 槽 `ColdSnapWindLoop`
  （`/Game/Audio/Ambient/SC_ColdSnapWindLoop`，环境循环
  10 + SFX 14 + UI 3 = 27），构造函数预填约定路径、预加载
  表已登记；`import_audio_assets.py` CATALOG 表登记
  Looping 开、压缩质量 40，`run_all_setup.py` EXPECTED_AUDIO
  与 `preflight_project.py` EXPECTED_AUDIO_OGG 计数同步 27。
- 接线口径（顶替不叠加）：`ULDAudioManager::SetColdSnapAmbient
  (bool)` 只换资产——寒潮进行中在同一 `WindLoop` 声道把普通
  昼/夜风声交叉淡变为寒潮风声（`AmbientFadeSeconds=2`），
  结束切回；不双叠两层风声、不另占声道（循环声道上限仍 8）。
  基准音量走既有风声口径，与 GameMode 节拍
  `SetWindIntensity(1.0/0.7)` 正交（开关换资产、风强调音量）。
  归环境音量组、2D 不做距离裁剪、切后台暂停/回前台恢复同
  风声；环境未启动时只记期望状态，`StartAmbient` 补启；
  资产缺失静默不崩（同其它槽）。
- 驱动方：寒潮组件开场/结束边沿（`BeginActive`/
  `StartColdSnap` 开、`FinishColdSnap`/`EndPlay` 关，文件内
  `SyncColdSnapWindAudio` 助手），预告期不开——与风强拉满
  同时机，预告取消/开场复查取消从未开过层，无需关。手动
  `StopColdSnap` 走 `FinishColdSnap` 同关。避风/室内不关层
  （同酸雨口径：室内也应听见闷寒风，避风只停降温与移速）。
- 未验：未编译、无 APK、真机未听验（哨音电平、阵风深度、
  与普通风声切换的交叉淡变听感待首次构建实测回校）。

## 手机架构口径

无 Tick：平时 10s 心跳只读昼夜两字段（零射线零扫描，昼夜/血月发现
失败 30s 节流重试）；预告+进行中 1Hz 结算（1 次避风射线、篝火列表
4s 缓存刷新、一次体温增减），结束降回心跳。无粒子/材质/光源新增；
`GetVisualTint01` 档位缩放流畅 x0.6、均衡（默认，1920x864~
2218x1024 动态、60 帧不烫）x1、极致 x1.15 钳 1，热降级步 1/2/3
再乘 0.85/0.7/0.55，静默不弹窗。降温/移速玩法数值不随档位缩放
（只缩视觉强度，同酸雨口径）。

## 未验项

- 未编译（本机无 UE）：新文件 include/委托签名/静态接口
  （`ULDQualitySettings::GetCurrentTier/GetThermalStep`、
  `ALDBloodMoonManager::IsBloodMoonDay`、`ALDCampfire::GetWarmth01`、
  `ULDWetnessComponent::IsSoaked/IsGettingWetFromRain`）均按头文件
  实查签名书写，待首次云构建验证。
- 已集成未验：主角挂载、HUD 小字/Toast、移速合成、雾色、
  风声、反向互斥均已接通（接线点见上），但未编译、未真机
  看过寒潮表现（小字槽位在酸雨小字下方、发电机条顺延一槽）。
- 数值待真机手玩：12% 概率、300s 时长、降温 0.05/湿透 0.075、
  移速 0.92 均为骨架推导，未在 REDMI 真机验体温曲线与压迫感；
  雾色冷灰蓝建议值未看过实际画面。
- 避风射线：玩家自建屋顶是否 WorldStatic 碰撞可检出（同湿身/酸雨
  未验项）；墙后避风检不出，靠 `SetSheltered` 注入，未接建筑体积
  判定前按「有屋顶或篝火才算避风」理解。
- 读档口径：掷骰锚点不进存档，读档后当天可能重新掷骰、两场间隔
  守卫重置；寒潮进行中存档读回当无寒潮（体温已降部分随体温存档
  保留）。低频事件可接受，如需严格防重须主线另议存档字段。
- 睡眠跳黎明（`SkipToDawn`）后心跳 10s 内掷骰，窗口 [6:00,8:00]
  内有效；跳时落点恰在窗口外则当天不掷，未真机验。

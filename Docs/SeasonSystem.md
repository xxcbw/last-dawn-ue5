# 四季系统（LDSeasonComponent）

2027-01-01 新增（C 线）。只挂主角的玩家组件：由游戏天数推导的常驻
底色系统——季节是雾色/光照色温的底色、环境温度基线与刷怪倍率的
来源，血月/酸雨/寒潮等事件在其之上覆盖。**未编译验证**（本机无
UE 环境），数值均为骨架值待真机手玩回校。**已集成接线**
（2027-01-01 集成批）：下方 7 条接线清单全部接通，另加冬季
寒潮更频（见下）；未升存档版本（季节纯推导）、未编译/无 APK/
真机未验，季节画面分辨度待真机横屏截图验收。

## 实查结论（新增前既有实现）

| 系统 | 既有口径 | 本组件如何复用 |
|---|---|---|
| `LDDayNightCycle` | `DayCount`（午夜递增、开局 1）/`TimeOfDay`/`IsNight()`，`DawnHour=6`、`DuskHour=19`，`DayLengthSeconds=1200`；无跨天委托（寒潮同因低频心跳） | 10s 心跳读字段判更替，不改昼夜文件；找不到昼夜按 DayCount=1 兜底、30s 节流重试发现 |
| `World/LDBloodMoonManager` | `CycleDays=7`，第 7/14/21… 天夜晚血月 | 每季 7 天与血月周期咬合：每季更替前夜都是血月夜（见下开局定季） |
| `World/LDWeatherVisuals` | 雾唯一写入方，混色优先序写死：天气色 → 寒潮 → 酸雨 → 血月（后混优先）；晴天为捕获的关卡基线（尘霾密度 0.0040 灰黄）；寒潮强度取组件 `GetVisualTint01` 已缩放值不再缩放 | 季节底色插在优先序最前面（见下雾色优先序）；本组件绝不写雾，只给雾色/已缩放混合比/基线密度倍率供其 SlowPoll 自查 |
| 光照颜色 | 昼夜系统只写太阳光强度不写颜色；血月管理器是夜里光色写入方（黎明恢复） | 本组件只给太阳光色温倾向色+混合比；集成方白天混合、血月夜覆盖、黎明恢复到季节色而非纯白（接线点 4） |
| `LDSurvivalComponent` | 体温 0~100、中性 50、≤20 失温、≥85 过热；夜降 0.03/s、淋雨降 0.04/s、沙尘降 0.015/s、白天低于中性回升 0.02/s、高于舒适上限 70 散热 0.04/s；体温只对玩家生效（`Cast<ALDPlayerCharacter>` 守卫）；寒潮经 `AddBodyTemperature` 只补差额 | 季节是基线不是事件增量：只给中性点偏移（推荐）/速率偏移（二选一）查询口，不直接改体温组件（接线点 5） |
| `World/LDSpawnDirector` | 感染者同屏上限按画质档（均衡白天 12/夜 20、流畅 8/12、极致 16/28，另有 `TriggerSurge` 临时抬高）；野生动物上限均衡 6（流畅 4/极致 8，夜里 -2）；动物 4s 低频补员、感染者 0.5s 调度 | 只给倍率口不改导演：动物为上限倍率（乘后钳 [2,8]），感染者为补员速率倍率（不抬同屏上限，守手机实体预算）（接线点 6） |
| HUD/电台 | 酸雨/寒潮小字+Toast 口径：组件给 `GetStatusHintText()` 整句与 `On*Message(FText)` 委托，HUD 转 `ShowToast`；无线电求救 `OnRadioLogEntry` 转 `ULDRadioLogWidget::AppendLogEntry` | 同口径：`GetStatusHintText()/GetSeasonShortText()` + `OnSeasonMessage`（Toast）+ `OnSeasonRadioLog`（电台日志），不碰 HUD 布局 |

## 机制与数值表

- 推导：每季 `DaysPerSeason=7` 个游戏日，春→夏→秋→冬循环，
  一年 28 天（游戏日 1200s，一年约 9.3 小时游玩）。
  `季节 = StartingSeason + (DayCount-1)/7`（取模 4），
  当季第几天 `= (DayCount-1)%7+1`。纯推导、不进存档、不升
  存档版本，读档按恢复天数自动一致。
- **开局定在秋季**（`StartingSeason=Autumn`，DayCount 1~7）：
  ①灰黄低饱和末世基调本就是深秋色，开局画面与既有尘霾基线
  一致不跳变；②第 7 天夜晚首个血月，熬过次日（第 8 天）入冬，
  之后每季更替前夜都是血月夜（第 14 天血月→第 15 天入春，
  以此类推），玩家形成「血月之后换季」的预期；③给 7 天备柴
  囤粮准备期，冬季压力有预告地到来。开局定春季则暖意与末世感
  相悖且冬季要等第 22 天，四季存在感太弱。
- 换季过渡：新季头 `TransitionDurationDays=1` 个游戏日内，雾色/
  光色/温度基线/刷怪倍率从旧季线性插值到新季（查询口返回插值
  后数值，集成方零额外平滑）；开局第一季不做过渡。更替在午夜
  发生时状态立即切换、Toast/电台日志延到黎明广播（夜里不刷屏，
  睡眠跳黎明同样补发）；每季最后一天白天发一句预告 Toast
  （如「明日入冬——备好柴火与食物，今晚是最后的秋夜」）。
  读档天数回退静默同步不广播；跳变跨多季只报落点一季。
- 四季参数（`FLDSeasonProfile`，EditAnywhere 可调）：

| 参数 | 春 | 夏 | 秋（开局） | 冬 |
|---|---|---|---|---|
| 雾色 FogColor | (0.42,0.46,0.38) 潮湿灰绿 | (0.52,0.46,0.34) 晒白灰黄 | (0.48,0.40,0.30) 锈褐灰 | (0.40,0.44,0.50) 冷灰蓝（浅于寒潮） |
| 雾混合比 FogBlend01 | 0.35 | 0.30 | 0.35 | 0.45 |
| 基线雾密度倍率 | 1.15 | 0.85 | 1.00 | 1.25 |
| 太阳光倾向 SunTint | (1,0.98,0.92) 混合 0.25 | (1,0.95,0.82) 混合 0.35 | (1,0.88,0.72) 混合 0.35 | (0.82,0.88,1) 混合 0.40 |
| 体温中性点偏移（点） | -2（平衡 48） | +6（平衡 56） | -5（平衡 45） | -12（平衡 38） |
| 环境速率偏移（点/秒，备选） | -0.002 | +0.006 | -0.005 | -0.012 |
| 野生动物上限倍率 | 1.30 | 1.15 | 1.00 | 0.55 |
| 感染者补员速率倍率 | 1.00 | 1.15 | 1.05 | 0.80 |

- 温度推导（中性点偏移口径）：白天回升目标与散热下限同步平移
  到 `50+偏移`。冬季白天平衡 38，整夜无火（夜降 0.03/s × 约
  550s ≈ -16.5）黎明约 21.5，逼近失温阈值 20 但不直接扣血——
  逼夜里生火/回营，叠淋雨（-0.04/s）或寒潮才真危险；夏季平衡
  56 距过热 85 尚远，单靠季节不会中暑，叠篝火烹饪/正午活动才
  需注意。速率式备选口径数值与中性点口径大致等效（冬 -0.012
  使夜降总 -0.042/s），**两者只能接一个、禁止双接**（防双重
  叠加，同寒潮只补差额口径）。
- 刷怪推导：动物上限均衡 6 只，春 1.3→约 8 只（钳上限 8）、
  冬 0.55→约 3 只（钳下限 2，夜里再 -2 时仍 ≥2 的钳制由集成
  方公式保证，见接线点 6）；感染者只改补员速率（夏补员快
  15%、冬慢 20%），同屏上限恒守画质档预算，默认均衡档实体数
  不因季节增加、不烫。
- HUD 小字 `GetStatusHintText()` 恒有文本：临近换季（剩余
  ≤2 天）报倒计时如「秋季 · 第 6/7 天 · 2 天后入冬」，其余报
  倾向如「冬季 · 第 2/7 天 · 夜里生火保暖」；紧凑短标
  `GetSeasonShortText()` 如「秋 3/7」。建议拼到既有天数行，
  不新增常驻行（主界面清爽、战斗按钮常驻口径不变）。

## 雾色/光色优先序（与各事件协调，不双写）

雾仍由 `ALDWeatherVisuals` 唯一写入，季节只提供底色查询。
完整优先序（后者覆盖前者）：

1. **季节底色**（本组件）：晴天目标色 = 关卡基线色向
   `GetSeasonFogColor()` 混 `GetSeasonFogBlend01()`（已含
   画质档/热缩放，勿再缩放）；非晴天天气目标色只混
   `GetSeasonFogBlend01()*0.3`（冬雨更冷、夏尘更燥，但天气
   身份不被季节吞掉）。晴天基线密度乘
   `GetSeasonFogDensityScale()`；恶劣天气密度绝对值不变。
2. **天气**（雨/雾/沙尘暴既有目标色与密度）。
3. **寒潮**冷灰蓝（既有，密度地板 0.016 不变；冬季底色与寒潮
   同为冷色但更浅，寒潮来时仍能分辨「比平时更冷一层」）。
4. **酸雨**黄绿灰（既有，密度地板 0.014 不变）。
5. **血月**暗红（既有，最优先；只染颜色不改密度口径不变）。

光色：白天太阳光色 = 白色向 `GetSeasonSunTintColor()` 混
`GetSeasonSunTintBlend01()`；血月夜由血月管理器覆盖染红
（既有写入方）；黎明恢复目标改为季节色而非纯白。昼夜系统只写
光强不写颜色，不打架。

## 接口清单

- 推导：`GetSeasonForDay(DayCount)`、`GetDayInSeasonForDay`、
  `GetProfileForSeason(Season)`、`GetSeasonDisplayName`（静态）、
  `GetNextSeason`（静态）。
- 当前状态：`GetCurrentSeason`、`GetCurrentDayCount`、
  `GetDayInSeason`、`GetDaysRemainingInSeason`（最后一天 0）、
  `GetTransitionProgress01`、`GetCurrentSeasonProfile`（过渡
  插值后，FogBlend01 为原始值）。
- 视觉：`GetSeasonFogColor`、`GetSeasonFogBlend01`（已缩放）、
  `GetSeasonFogDensityScale`、`GetSeasonSunTintColor`、
  `GetSeasonSunTintBlend01`。
- 体温（二选一）：`GetSeasonNeutralTemperatureOffset`（推荐）、
  `GetAmbientTemperatureOffsetPerSec`（备选）。
- 刷怪：`GetWildlifeSpawnMultiplier`（上限倍率）、
  `GetInfectedSpawnMultiplier`（补员速率倍率）。
- HUD：`GetStatusHintText`、`GetSeasonShortText`。
- 入口：`RefreshSeason(bAnnounceIfChanged)`（读档恢复天数后
  立即同步，不等心跳）。
- 委托：`OnSeasonChanged(OldSeason, NewSeason, DayCount)`、
  `OnSeasonMessage(FText)`（Toast）、`OnSeasonRadioLog(FText)`
  （电台日志，仅换季）。
- 配置：`DaysPerSeason`、`StartingSeason`、
  `TransitionDurationDays`、四季 `SpringProfile` 等参数表。

## 集成接线清单（2027-01-01 集成批已全部接通）

实际落点与清单的细化：①主角 `Season` 成员+`GetSeason()`+
构造挂载；②HUD 天数行拼 `GetSeasonShortText()`（如「第 3 天
09:30 · 秋 3/7」，不新增常驻行）、`OnSeasonMessage` 转
`ShowToast(...,3.5f,false)`、`OnSeasonRadioLog` 仿无线电求救
懒创建电台面板 `AppendLogEntry`，解绑防销毁误弹；③
WeatherVisuals SlowPoll/30Hz 缓存季节三件，`FogTargetFor`
季节层在寒潮之前（晴天全额/非晴天 0.3、晴天基线密度乘倍率、
事件地板不动）；④太阳光色温由昼夜系统既有 0.5s Tick 白天写
（脏比较不重写）、夜里归血月，血月混色起点与 EndPlay 恢复改
当前季节色，SkyLight 不染防双写；⑤体温只接中性点偏移一条
（回升目标+散热下限同步平移，速率式未接）；⑥动物上限先乘
后钳 [2,8]、夜减最后不低于 2，感染者额度累积器缩放补员
节奏（冬均 1.6/夏均 2.3 只/拍，不抬同屏上限）；⑦读档完成
`RefreshSeason(false)` 静默同步（主角绑 OnLoadFinished）。

**冬季寒潮更频**（集成批新增）：寒潮黎明掷骰处读
`GetCurrentSeason` 修正 `DailyChance01`（基础 0.12）——
冬季 ×2 = **0.24/天**、夏季 ×0.25 = **0.03/天**、春/秋不变
0.12；找不到四季组件按基础概率。血月日/酸雨同日互斥、
MinDayGap 间隔守卫口径不变。只读季节缓存、不调
`RefreshSeason`（防清换季待广播）。

1. **主角挂载** `LDPlayerCharacter.h/.cpp`（仿 ColdSnap 约
   h:201-212、cpp 构造处）：前置声明 `class ULDSeasonComponent;`；
   `UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category="Systems")
   ULDSeasonComponent* Season;` + `GetSeason()`；构造
   `Season = CreateDefaultSubobject<ULDSeasonComponent>(TEXT("Season"));`，
   cpp 顶部 `#include "Systems/LDSeasonComponent.h"`。
2. **HUD 小字+Toast+电台** `LDTouchHUDWidget`（仿
   `BindColdSnapComponent/HandleColdSnapMessage`）：绑
   `OnSeasonMessage` 转 `ShowToast(Message, 3.5f, false)`；
   绑 `OnSeasonRadioLog` 转电台面板 `AppendLogEntry`（仿无线电
   求救 `HandleDistressRadioLog` 的懒创建暂存口径）；季节小字
   建议拼到既有天数/时刻行尾（`GetSeasonShortText()` 或整句
   `GetStatusHintText()`），轮询刷新或绑 `OnSeasonChanged`
   刷新+天数变化时刷新；解绑防销毁后误弹。战斗按钮常驻不动。
3. **雾色底色** `LDWeatherVisuals`（仿寒潮三件）：SlowPoll 里
   自查主角 `Season` 组件（重生换组件不用重绑，同酸雨/寒潮
   自查口径）；`FogTargetFor` 最前面加季节层——晴天基线色向
   `GetSeasonFogColor()` 混 `GetSeasonFogBlend01()`（已缩放
   勿再乘档位/热因子）、非晴天混 `*0.3`、晴天基线密度乘
   `GetSeasonFogDensityScale()`；之后寒潮→酸雨→血月既有
   混色顺序与密度地板全不动。换季过渡已在组件内插值，视觉侧
   不用再平滑（既有雾过渡 tau 叠加无妨）。
4. **太阳光色温**：白天把太阳光颜色设为白色向
   `GetSeasonSunTintColor()` 混 `GetSeasonSunTintBlend01()`
   （驱动点建议昼夜系统黎明边沿或 GameMode 既有低频节拍，
   换季过渡期需低频跟随插值，10s 级足够）；血月管理器夜里
   覆盖、黎明恢复时恢复到季节色而非纯白（改其恢复目标一处）。
   SkyLight 是否同步染由主线定（建议同色低混合比，避免双写
   先确认其现有写入方）。
5. **体温基线** `LDSurvivalComponent::UpdateBodyTemperature`
   （仅玩家实例，本函数已有玩家守卫）：缓存/查找同体
   `ULDSeasonComponent`（仿其繁荣度组件 `FindComponentByClass`
   口径或弱引用缓存），把白天回升目标与散热下限的
   `NeutralBodyTemperature` 换成
   `NeutralBodyTemperature + Season->GetSeasonNeutralTemperatureOffset()`
   （找不到组件时偏移按 0，行为与集成前一致）。**不要同时接**
   `GetAmbientTemperatureOffsetPerSec` 速率式。寒潮/湿身/淋雨
   降温口径全不动（季节只平移平衡点，不参与差额结算）。
6. **刷怪倍率** `ALDSpawnDirector`：动物上限
   `GetWildlifeCap` 结果乘主角 `GetWildlifeSpawnMultiplier()`
   后 `FMath::Clamp(Round(...), 2, 8)`（夜里 -2 在乘倍率前
   还是后由主线定，建议先乘后钳、夜减最后且不低于 2）；
   感染者补员节奏乘 `GetInfectedSpawnMultiplier()`（如
   `ScheduleInterval` 除以倍率、或每拍补员概率乘倍率），
   **禁止**用它乘 `GetCurrentCap` 抬同屏上限（守画质档实体
   预算与不烫口径；`TriggerSurge` 临时抬高口径不变）。
   导演拿不到主角组件时倍率按 1，行为与集成前一致。
7. **存档**：不接。季节由 DayCount 纯推导，不进存档、不升
   版本；读档恢复天数后可调 `RefreshSeason(false)` 立即同步
   （不调则 10s 心跳内自动同步，期间查询为旧季节缓存）。

## 手机架构口径

无 Tick：10s 心跳只读昼夜两字段（零射线零扫描，昼夜发现失败
30s 节流重试）；查询读缓存+常数次插值。无粒子/材质/光源新增；
雾混合比档位缩放流畅 x0.6、均衡（默认，1920x864~2218x1024
动态、60 帧不烫）x1、极致 x1.15 钳 1，热降级步 1/2/3 再乘
0.85/0.7/0.55，静默不弹窗（同寒潮/酸雨视觉口径）。温度/刷怪
玩法数值不随档位缩放（只缩雾色混合比）；感染者倍率只改补员
节奏不抬同屏上限，默认档实体预算不变。

## 未验项

- 未编译（本机无 UE）：新文件 include/委托签名/静态接口
  （`ULDQualitySettings::GetCurrentTier/GetThermalStep`、
  `ALDDayNightCycle::DawnHour/DuskHour`、
  `FLinearColor::LerpUsingHSV`）均按头文件实查签名书写，
  待首次云构建验证。无 APK、真机未验。
- 已集成接线（见上清单落点），但未编译/无 APK/真机未验：
  默认档是否「打开就能看出来」（尤其秋季开局与既有基线
  接近、冬季冷灰蓝是否够分辨）须真机横屏截图验收，不拿
  参数表冒充画面。
- 数值待真机手玩：7 天一季、冬季平衡点 38/黎明约 21.5、
  夏季平衡 56、动物冬 0.55/感染者夏 1.15 等均为骨架推导，
  未在 REDMI 真机验体温曲线、猎物密度与压迫感；四季雾色/
  光色建议值未看过实际画面，灰黄低饱和基调下是否过艳或
  分辨不出待截图回校。
- 换季 Toast 延到黎明：若玩家整夜在室内/睡眠跳黎明，Toast
  在黎明心跳（10s 内）补发，未真机验；电台日志已接 HUD
  懒创建面板，未真机验打开即显示。
- 与寒潮叠加：冬季寒潮概率已做季节修正（冬 0.24/夏
  0.03/春·秋 0.12，见上），实际频次与冬季体温基线叠加
  压力待真机手玩回校。

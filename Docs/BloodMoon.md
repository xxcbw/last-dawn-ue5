# 血月尸潮（LDBloodMoonManager）

每 7 天一次的周期性高压夜：第 7/14/21… 天夜晚，雾色与环境光染暗红、感染者刷怪加压、新刷出的感染者有概率成为精英；熬到黎明结算存活奖励。本系统做**判定、广播与血月视觉驱动**，不刷怪、不发奖、不写存档文件——刷怪/发奖各层听委托或读强度接口接入（见「集成点」）。

代码：`Source/LastDawn/World/LDBloodMoonManager.h/.cpp`（`ALDBloodMoonManager : AActor`）。已集成（2027-01-01 集成批）：GameMode 开机自动生成（防重复，关卡预置则用预置的、只认第一个）、HUD 订阅预警 Toast/开始时按画质档缩放 TriggerSurge 只抬同屏上限不加夜袭预算（防与 7 天 Boss 双重加压）/黎明存活发奖（废铁/旧世币随轮次递增封顶）、主角死亡通知、床铺血月夜拒绝睡眠，存档升 v22（`BloodMoonData` 锚点，旧档 <v22 跳过）。2027-01-01 血月视觉与精英批补齐此前未接的两项：**雾色/环境光染红已接**（管理器自驱，见「视觉」节）、**精英选种已接刷怪导演**（见「精英感染者」节）；其后夜袭与 Boss 召唤小怪选种亦已接齐，三条刷怪路径全覆盖（见「精英感染者」节）。**仍未编译验证**（本机无 UE）。

## 规则

| 项目 | 口径 |
|---|---|
| 周期 | `CycleDays = 7`，第 7/14/21… 天的夜晚为血月夜 |
| 夜晚窗口 | 与昼夜系统同口径：`ALDDayNightCycle::DuskHour`（19:00）入夜、`DawnHour`（6:00）黎明。`DayCount` 在午夜递增，所以第 D 天血月夜横跨「DayCount==D 傍晚」到「DayCount==D+1 凌晨」，判定两段都算 |
| 预警 | 血月前一天（`WarningLeadDays = 1`）入夜广播 `OnBloodMoonWarning`，给玩家一整天备战。预警夜整夜都是窗口，读档落入该夜会补发一次，靠存档锚点防重复 |
| 开始 | 入夜边沿广播 `OnBloodMoonStarted`；读档/开局直接落入血月夜中途也会补发一次，让刷怪层同步到进行中状态（视觉由管理器自驱，不依赖委托） |
| 结束 | 黎明边沿广播 `OnBloodMoonEnded`（无论玩家死活）；雾色/环境光在黎明渐变中恢复基线 |
| 存活结算 | 黎明且当夜玩家未死 → 广播 `OnBloodMoonSurvived(血月天数)`，奖励由集成层发放。当夜死过（集成层调 `NotifyPlayerDiedDuringBloodMoon()`）只广播 Ended、不结算 |
| 读档落白天 | 不补发 Ended/Survived（没亲历整夜不结算，宁可少报不误报，与昼夜系统夜袭存活口径一致） |
| 睡眠跳时 | 血月夜床铺拒绝睡眠（已集成），不能睡过血月拿奖励；`SkipToDawn()` 若被其他路径调用跳过血月夜，仍会走到黎明结算 |

## 数值（骨架值，待真机手玩调；全部封顶保帧率）

强度随轮次（第 7 天=第 1 轮）小幅成长并封顶，再往后靠精英概率与波次构成加压，不无限堆量：

| 数值 | 第 1 轮 | 每轮成长 | 上限 | 接口 |
|---|---|---|---|---|
| 刷怪倍率 | ×2.0 | +0.15 | ×3.0 | `GetSpawnRateMultiplier()` |
| 额外同屏名额（建议值） | +6 | — | +6 | `GetCapBonus()` |
| 精英感染者概率（血月夜新刷出） | 25% | +2% | 35% | `GetEliteChance01()` |
| 非血月夜精英概率 | 0%（精英只在血月夜出） | — | — | 同上（非血月夜返回 0） |

- 非血月夜所有强度接口返回基准值（倍率 1.0、名额 +0、精英 0%），集成层可无条件读，不必先判是否血月；但精英选种仍须先判 `IsBloodMoonActive()`（见下节，只影响新刷出个体）。
- 同屏名额只是**建议值**：均衡档夜晚上限 20（见 `LDSpawnDirector`），+6 即 26 只，仅血月夜。集成层应按画质档缩放（流畅档建议减半），热降级时可不抬——本类不感知温度、不改画质设置，锁帧/热提示默认关的口径不变。
- 视觉强度 `GetBloodMoonVisualIntensity01()`：入夜后 0.5 游戏小时（`VisualRampHours`）内 0→1 渐入、黎明前同样时长渐出，非血月夜恒 0。

## 视觉（雾色/环境光染红，已接通）

管理器在既有 2s 边沿节拍里自驱，渐变段另起 0.25s 平滑定时器（显示强度向目标指数趋近，时间常数 4s），满强度/白天停表；**无常驻 Tick，只改颜色参数、不加光源/粒子/材质，流畅档与热降级零新增负载**（默认均衡档口径不变，极致档也不多花）。

| 通道 | 写入方与权威 | 血月改什么 |
|---|---|---|
| 雾密度/最大不透明度/起始距离 | `ALDWeatherVisuals` 唯一写入，恒由天气决定 | 不改（能见度口径不变，雨/雾/沙尘暴数值照常） |
| 雾颜色 | WeatherVisuals 写入；管理器经其最小接口 `SetBloodMoonFogTint01(强度)` 供强度 | 天气目标色按 强度×0.85 向暗红（0.30, 0.045, 0.035）混合，留 15% 天气色分辨天气；强度回 0 平滑恢复天气色/尘霾基线 |
| 月光颜色（DayNight 的 Sun） | 管理器直写 LightColor；昼夜 Tick 只写光强/角度、从不写颜色，不打架 | 基线色（首次染红前捕获）→ 暗红（0.85, 0.20, 0.15）按强度混合；夜里光强仍被昼夜压到 0.05，染红不增亮 |
| 环境光颜色（DayNight 的 Sky） | 同上 | 基线色 → 暗红（0.42, 0.12, 0.09）按强度混合，黎明精确恢复基线 |

- 关卡没有月亮 Actor/月面材质，「月亮染红」以月光颜色 + 雾色呈现，不假装有月面贴图可换；日后加月面网格时听 `OnBloodMoonStarted/Ended` 或读强度接口即可。
- WeatherVisuals/灯找不到时静默跳过该路、下一拍重试发现（后生成/流式加载也能接上）；灯优先用 DayNight 指定的 Sun/Sky（关卡脚本已接线），未指定时发现关卡第一盏同类灯。
- 管理器 EndPlay 兜底恢复雾色强度清零 + 环境光基线色，销毁/切关不把染红留在关卡上。

## 精英感染者（已接刷怪导演/夜袭/Boss 召唤）

- **选种**：三条刷怪路径同口径——刷怪导演 `ALDSpawnDirector::SpawnInfectedAt`（环境环带与定向波次共用入口）、夜袭 `ALDNightRaidManager::SpawnOne`、Boss 召唤小怪 `ALDBossCharacter::SkillSummon`（阶段切换召唤与技能召唤共用此入口，逐只小怪独立掷骰；Boss 本体不参与、永不精英）。每条新命先判 `IsBloodMoonActive()`，血月夜内按 `GetEliteChance01()` 掷骰（第 1 轮 25%、逐轮 +2%、封顶 35%），非血月夜恒非精英；已存活个体在血月开始时不追溯变精英。各刷怪方管理器弱指针缓存、失效 5s 节流重发现，找不到恒非精英、安全跳过不崩。Boss 召唤插入点为 `ApplySpecies(...)` 之后、`ResetHealthForNewLife()` 之前（种类路径选种后统一再调健康重置，精英血量倍率才生效；无种类组件兜底同走此序）。
- **倍率与乘序**（`ALDInfectedCharacter`，骨架值待真机调）：血量 ×2.2、伤害 ×1.4、体型 ×1.15（相对种类/BP 基准）。血量乘序写死为 **种类/构造基准 × 难度倍率 × 精英倍率**，在健康重置时绝对赋值不叠乘；伤害乘序为 **种类基础伤害 × 精英倍率 × 难度倍率**（普攻在 `TryAttack` 内齐乘，种类特殊技能——坦克冲锋/重击、喷吐直伤与 DoT——乘精英倍率、难度在受击组件后乘）。精英倍率不写进 `AttackDamage` 字段，防种类 `RefreshStats` 昼夜切换抹掉/叠乘。
- **辨识**：体型变大 + 锈红染色（逐材质槽 MID 写 Color/BaseColor/Tint/EmissiveColor，母材质无同名参数时不生效，编辑器换带 Tint 参数的末世母材质后自动生效）+ 双眼 HDR 红发光小球（无碰撞无阴影、不加光源，靠后期 Bloom；眼位按胶囊估算，未挂头骨，正式模型实测后微调偏移）。死因文案暂不区分精英（`InfectedDisplayName` 在受击组件内，本批未动）。
- **掉落更丰厚**：基准掉落表每条数量向上取整 ×1.5、概率 +25 个百分点（封顶 100%），另加保底废铁 3~5（100%）与旧世币 1~2（60%）。基准表为空时只剩加奖两条。`LootDropClass` 未配的蓝图受击组件整体不掉落，属蓝图装配口径。
- **池复用防残留**：每条新命刷怪方必须在健康重置前调 `SetEliteForNewLife(掷骰结果)`（导演/夜袭/Boss 召唤均已接，每条命必调，哪怕结果为否）。未来新增刷怪路径若漏调，复用池中精英时健康重置发现本条命无人做精英决定，自动清标记并恢复基准体型/原材质/基准掉落表，不残留进非血月夜。种类灌入 `ApplySpecies` 末尾调 `ReapplyEliteAfterSpeciesData` 按新种类基准重挂，故 setter 在灌入前/后调都成立。Boss 本体永不精英（setter 内强制）。
- **刷怪路径覆盖**：导演/夜袭/Boss 召唤三条路径均已参与选种，无剩余未接路径；新增刷怪路径须照「选种」条口径在健康重置前掷骰 + `SetEliteForNewLife(...)`，漏调靠池复用防残留兜底清为普通怪。

## 手机架构口径

- **无 Tick**：2 秒定时器查入夜/黎明边沿（`CheckIntervalSeconds`）+ 视觉渐变段 0.25s 平滑定时器（追上目标即停）。昼夜系统没有入夜/黎明委托可订阅（`LDDayNightCycle.h` 无委托声明，已核实），轮询边沿是现有接口下的做法；2s 误差对预警/结算无感知。
- 不刷怪、不持有感染者引用，对象池与同屏上限仍归 `ALDSpawnDirector` / `ALDNightRaidManager`；精英个体不新增 Tick/光源/粒子，均衡档负载与普通怪同级（仅多两个无阴影小球与材质槽 MID，刷出时建一次）。
- 天数来源：`ALDDayNightCycle::DayCount / TimeOfDay`（BeginPlay 自动查找关卡里的昼夜 Actor，也可在编辑器指定 `DayNight`）。无昼夜 Actor 的测试关卡可用 `SetDayTimeProvider()` 注入天数/时刻（C++ `TFunction`，注入后优先于昼夜系统）；两者都没有时静默等待并打一条 Warning，不崩、不误触发（视觉强度随之归 0 恢复基线）。

## 集成点（状态）

1. **摆 Actor**：已集成——GameMode 开机自动生成（关卡预置则用预置的、只认第一个）。不需要摆刷怪点。
2. **HUD 预警**：已集成——HUD 订阅 `OnBloodMoonWarning` 转 Toast。
3. **视觉染红**：已接通——管理器自驱雾色（经 WeatherVisuals 接口）+ 环境光颜色，无需集成层接线；前提是关卡有 WeatherVisuals（GameMode 已自动生成）与 DayNight 的 Sun/Sky 接线（关卡脚本已接）。
4. **刷怪加压**：已集成——HUD 在 `OnBloodMoonStarted` 时按画质档缩放调 `TriggerSurge` 只抬同屏上限，不加夜袭预算。精英选种已接刷怪导演/夜袭/Boss 召唤小怪（见上节），无剩余插入点。
5. **存活奖励**：已集成——HUD 订阅 `OnBloodMoonSurvived` 发奖（废铁/旧世币随轮次递增封顶）。
6. **玩家死亡**：已集成——主角生存组件 `OnDeath` 接 `NotifyPlayerDiedDuringBloodMoon()`。
7. **床铺**：已集成——血月夜拒绝睡眠。
8. **存档**：见下节，已接入 v22。

## 存档

血月是否进行中可由天数+时刻推导，不需要存；但「哪一轮已预警/已结算」推导不出来——血月夜中途存档、熬到黎明领奖、再读回中途存档熬一次会重复发奖。故纯数据结构体 `FLDBloodMoonSaveData`（`LastWarnedBloodMoonDay` / `LastSurvivedBloodMoonDay` / `TotalBloodMoonsSurvived`）已接入存档 v22（`FLDWorldSaveData.BloodMoonData`）：存档调 `ExportState()` 收集、读档 `ImportState()` 后 `EvaluateNow()` 同步边沿（落血月夜中途补发 Started、视觉随强度渐入；已结算轮次不重复结算），旧档 <v22 跳过恢复。精英标记与视觉强度不进存档（个体不存档、视觉由天数+时刻推导），本批未升存档版本。

## 公开接口清单

委托：`OnBloodMoonWarning` / `OnBloodMoonStarted` / `OnBloodMoonEnded` / `OnBloodMoonSurvived`（均为 `(ALDBloodMoonManager*, int32 BloodMoonDay)`）。

查询：`IsBloodMoonActive()`、`IsBloodMoonDay(Day)`、`GetCurrentBloodMoonDay()`、`GetNextBloodMoonDay()`、`GetDaysUntilNextBloodMoon()`、`GetCurrentCycleIndex()`、`GetTotalBloodMoonsSurvived()`、`GetWarningMessageText()`。

强度：`GetSpawnRateMultiplier()`、`GetCapBonus()`、`GetEliteChance01()`、`GetBloodMoonVisualIntensity01()`。

调用：`NotifyPlayerDiedDuringBloodMoon()`、`EvaluateNow()`、`SetDayTimeProvider(...)`（C++）、`ExportState()` / `ImportState(...)`（C++）。

跨系统接口：`ALDWeatherVisuals::SetBloodMoonFogTint01(float)`（雾色强度，管理器写入）；`ALDInfectedCharacter::SetEliteForNewLife(bool)` / `IsElite()` / `GetEliteDamageMultiplier()`（精英选种与结算）。

## 未验证

本机无显卡、编不了 UE5：以上代码未编译、未进关卡、真机未验。首次云构建时重点看：UHT 对委托/结构体反射的报错与 `TFunction` 注入接口；灯组件 `LightColor`/`SetLightColor` 签名；精英眼位与正式模型头部的贴合、锈红染色在 Quaternius 材质上是否生效（无 Tint 参数则靠体型+发光眼）；雾色/环境光染红的实际观感与黎明恢复。数值（倍率/名额/精英概率与倍率）为骨架值，以真机帧率、发烫与手玩实测为准再调。

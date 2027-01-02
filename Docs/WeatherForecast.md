# 天气预报电台（Weather Forecast）

> 状态：**已集成**（2027-01-01 集成批）：主角挂组件、HUD 天数行
> 下方头条小字、OnForecastMessage 转 Toast Normal、全文只黎明
> 边界入电台日志（黄昏只 Toast）、读档静默重算；§7 缺口 1/2
> 已补真口。预报全文面板已落（`UI/LDWeatherForecastWidget`，
> 收纳盒「预报」条目，见 §9.8）。**未编译、无 APK、真机未验**（本机无 UE 环境），
> 数值待真机手玩回校。气象站精度档映射已接（§9 第 5 项）。
> 定位：把酸雨/寒潮/血月/尸潮迁徙/无线电求救的「今日状态 + 明日风险」汇成一条可查预报，玩家提前备战；各事件 45~60s 临场预告照旧，预报只给提前量、不替代临场预告。

## 1. 设计口径

- **挂主角**（不挂 GameMode）：酸雨/寒潮/四季同挂主角，同体直取；血月/尸潮/求救/天气/昼夜为关卡 Actor，`GetActorOfClass` 发现 + 弱引用缓存，失败 30s 节流重试（同寒潮组件口径）。重生新 Pawn 时新组件 `BeginPlay` 静默重算。
- **只读推导**：不触发/不取消/不改任何事件排期；概率公式直接读各事件公开调度参数（见 §3），主线调参后预报自动跟随，本组件不自带平行概率表。
- **预报不是全知**：明日掷骰都还没发生（寒潮黎明掷、酸雨转雨时掷、尸潮/求救白天逐拍掷），文案只给概率区间；只有血月 7 天周期确定，写「已排定」。
- **手机架构**：无 Tick、无粒子/材质/光源。常驻开销 = 黎明/黄昏边界一次性定时器 + 60s 安全网一拍读天数/相位（查睡眠/读档跳变）；事件委托回调里做一次 O(5) 纯算术重算。默认均衡档（1920×864~2218×1024 动态、60 帧不烫）新增负载可忽略；不碰战斗按钮/HUD 布局，只给文本与委托；无弹窗、静默降级不涉及表现层。

## 2. 今日状态汇聚（真实 API 对齐表）

| 事件 | 今日状态来源（已 grep 核实存在） | 状态映射 |
|---|---|---|
| 酸雨 | `ULDAcidRainComponent::IsAcidRaining()`；`ALDWeatherSystem::HasAcidRainOnDay(Day)` | 进行中=Active；当日已占名额（预告中或已下过，无公开 pending 口区分，见 §7）=DoneToday |
| 寒潮 | `ULDColdSnapComponent::IsColdSnapApproaching()/IsColdSnapActive()/HasColdSnapOnDay(Day)` | Warning / Active / DoneToday |
| 血月 | `ALDBloodMoonManager::IsBloodMoonActive()/IsBloodMoonDay(Day)/GetDaysUntilNextBloodMoon()` | Active；血月日白天=Warning（今晚）；血月前夜=Warning（明日夜）；否则报距下一轮天数 |
| 尸潮迁徙 | `ALDHordeMigrationManager::GetPhase()`（Idle/Warning/Migrating）+ 静态 `HasMigrationOnDay(Day)` | Warning / Active / DoneToday |
| 求救 | `ALDDistressSignal::IsActive()/GetPhase()` + 阶段委托内存锚点 | Active；今日已发过（委托记账）=DoneToday；保底时刻前且非血月日=ExpectedToday |
| 季节 | `ULDSeasonComponent::GetSeasonForDay(Day)`、`GetSeasonDisplayName()` | 全文首行报明日季节（换季只在电台全文提一句，不与四季换季 Toast 双弹） |
| 昼夜 | `ALDDayNightCycle::DayCount/TimeOfDay/IsNight()`、`DawnHour=6/DuskHour=19/DayLengthSeconds` | 天数与边界定时换算；无跨天委托（已核实），故用边界定时器 + 安全网 |

来源缺失（组件/Actor 不在场）的事件行记 `Unknown`、全文不报该行——不编造「无风险」冒充查过。

## 3. 明日风险公式（季节 × 事件）

风险阈值（组件字段可调）：概率 **<8% 低、8%~20% 中、≥20% 高**（`MediumRiskThreshold01=0.08`、`HighRiskThreshold01=0.20`）。

| 事件 | 明日概率公式（读真实参数） | 春 | 夏 | 秋 | 冬 | 默认档 |
|---|---|---|---|---|---|---|
| 寒潮 | `DailyChance01(0.12) × 季节修正`，修正与黎明掷骰同一张表：冬 ×2、夏 ×0.25、春秋 ×1；季节取 `GetSeasonForDay(明日)` | 12% 中 | 3% 低 | 12% 中 | **24% 高** | — |
| 酸雨 | `1-(1-AcidRainChancePerRain)^E`，E=明日白天期望转入普通雨次数（见下） | ≈5.6% 低 | ≈5.6% 低 | ≈5.6% 低 | ≈5.6% 低 | 天气系统无季节修正，不编造 |
| 血月 | `IsBloodMoonDay(明日)` 周期确定 | 0 或 100% | 同左 | 同左 | 同左 | 高（已排定）/低 |
| 尸潮 | `1-(1-TriggerChancePerCheck×季节感染倍率)^N`，N=窗口拍数（见下）；倍率读明日季节 `FLDSeasonProfile::InfectedSpawnMultiplier` | ≈25.7% 高 | ≈29.0% 高 | ≈26.8% 高 | ≈21.1% 高 | — |
| 求救 | `(1-尸潮明日概率) × 0.95`（保底必发，只扣尸潮占名额让位 + 5% 尾部） | ≈70.6% 高 | ≈67.5% 高 | ≈69.5% 高 | ≈75.0% 高 | 日常事件，不抢头条 |

推导细节与假设：

- **寒潮守卫镜像** `MaybeRollAtDawn`：`bAutoSchedule=false`、明日 < `FirstEligibleDay(3)`、明日与 `GetLastColdSnapDay()` 差 < `MinDayGap(3)`、明日血月日 → 概率 0、`bBlockedByGuard=true`，文案「排期上不会来（间隔/避让期）」（手动/剧情触发仍可越过，故不写死）。
- **酸雨 E 估算**：白天真实秒数 = `DayLengthSeconds×(19-6)/24`（默认 650s）；平均天气段长 = `0.55×晴段均值 + 0.45×恶劣段均值`（权重晴55/雨20/雾15/沙尘10，`RollNextWeather`；晴段 600~1200 均值 900、恶劣段 180~420 均值 300 → 段长 630s）；转雨占比近似 0.25（20/80，排除当前天气）。E≈650/630×0.25≈0.258，概率 ≈1-0.8^0.258≈5.6%。明日血月日 → 0（天气系统守卫）。**假设**：未扣寒潮/尸潮同日互斥对酸雨的削减（酸雨排期在转雨时才查当日名额），本值是上界估计；当前天气状态不影响明日（段长远小于一天，近似独立）。
- **尸潮 N 估算**：窗口 `WindowEndHour-WindowStartHour=5` 游戏时 × 每游戏时真实秒（`DayLengthSeconds/24`=50s）=250s ÷ `ScheduleCheckSeconds(30)` ≈8.33 拍。守卫镜像排期：`bEnabled=false`、明日 < `FirstEligibleDay(3)`、间隔内（`HasMigrationOnDay` 逐日回查 `MinDayGap-1` 天）、明日血月日 → 0。**上界口径**：未扣寒潮/酸雨/求救先占当日名额的互斥削减。
- **求救**：`GuaranteedHour(15)` 保底必发，系统性让位只有尸潮先占名额（求救排期查 `HasMigrationOnDay`）；0.95 留选区失败等尾部。明日血月日或 `bEnabled=false` → 0。求救近乎每日高风险，属日常事件：全文如实报，但头条选取跳过它（除非其余全低——现行实现头条只在高/中里选非求救事件，全低时报「暂无高风险」，求救行仍在电台全文），防每日同句刷屏。
- **血月**：`CycleDays=7`，明日概率 1/0 确定值，`bDeterministic=true`，不给区间。

## 4. 文案表

整行格式（`FLDWeatherForecastEntry::LineText`）：

| 情形 | 文案 |
|---|---|
| 今日进行中 | `今日：{事件}进行中，{备战提示}` |
| 今日预告中 | `今日：{事件}已发预告，{备战提示}`（血月特例：`今晚：血月尸潮来袭，…` / `明日夜：血月已排定，…`） |
| 求救今日预计 | `今日：大概率有求救信号（{GuaranteedHour} 时前后保底），留好体力与弹药` |
| 明日已排定（血月） | `明日：血月已排定，提前加固营地，备足弹药` |
| 明日被守卫挡 | `明日：{事件}排期上不会来（间隔/避让期）` |
| 明日中/高风险 | `明日：{事件}风险{中/高}（约 X%~Y%），{备战提示}`，如「明日：寒潮风险高（约 5%~40%），备好篝火燃料，别湿着出门」 |
| 明日低风险 | `明日：{事件}风险低（约 X%~Y%）` |
| 血月非明日 | `血月：距下一轮还有 N 天` |
| 全低头条 | `明日：暂无高风险事件，可安心远行` |
| 无昼夜兜底 | `预报电台：信号不稳，暂无预报` |

备战提示：酸雨「备好屋檐路线，雨水先别直饮」；寒潮「备好篝火燃料，别湿着出门」；血月「提前加固营地，备足弹药」；尸潮「留意地图标记，可避可打」；求救「留好体力与弹药，随时出发救援」。

头条（`GetHeadlineText()`，HUD 小字用）选取：今晚/明日夜血月 > 明日高风险中概率最高者（跳过求救）> 明日中风险最高者 > 全低一句。全文（`GetFullForecastText()`，电台用）：首行「第 N 天预报 · 明日{季节}」+ 每事件一行（来源缺失行省略）。

## 5. 准确率机制（气象站接口）

- `ELDForecastAccuracyTier`：`Rough`（默认，无气象站）区间半宽 ±15 个百分点；`Standard`（气象站完好）±8；`Precise`（气象站+信号塔双完好通电，v50）±4（原预留 ±3 本批改 ±4 发放，见 Docs/RadioTower.md）。只有信号塔无气象站仍 Rough。区间上下限取整到 5 的倍数（如冬季寒潮 24%：Rough「约 5%~40%」、Standard「约 15%~35%」、Precise「约 20%~30%」）。
- 接口：`SetForecastAccuracyTier(Tier)` / `GetForecastAccuracyTier()`。主线在气象站建成/拆除/读档恢复时注入档位；改档静默重算区间、不补发 Toast。**建造件本体不在本组件**，不查建筑、不占建造表。
- 档位只收窄措辞，不改概率本身：概率由调度参数决定，气象站不能让事件更可能发生，只能让预报说得更准。确定事件（血月）与被守卫挡的事件不给区间，与档位无关。

## 6. 刷新与播报（防刷屏 / 防双弹）

- **事件驱动重算**（静默，只发 `OnForecastUpdated(Headline, Full)` 更新 HUD 小字）：订阅酸雨 `OnAcidRainStarted/Ended`、寒潮 `OnColdSnapApproaching/Started/Ended`、血月 `OnBloodMoonWarning/Started/Ended`、尸潮/求救 `OnPhaseChanged`、四季 `OnSeasonChanged`、天气 `OnWeatherChanged`。内容签名（全文）没变不重复广播。
- **黎明/黄昏边界播报**：按 `DayLengthSeconds` 换算距下一边界（6:00/19:00）的真实秒数排一次性定时器（+2s 等边沿结算落地）；到点重算并允许播报：`OnForecastMessage(Headline)`（Toast，Normal 级）+ `OnForecastRadioLog(FullText)`（电台日志），**每日至多 2 次**（`MaxBroadcastsPerDay=2`，黎明+黄昏各一次；计数按 DayCount 记，天数变化/回退重置）。
- **60s 安全网**：只查 DayCount/昼夜相位是否被外部跳变（睡眠 `SkipToDawn`、读档改字段都不发委托）与来源 Actor 后生成；跳变才静默重算并重排边界，不补发播报。
- **与各事件自身 Toast 的关系（防重复口径，主线须守）**：预报是提前量（明日/今晚风险），各事件 Toast 是临场预告（45~60s 后开场）。预报 Toast 只在黎明/黄昏边界发、只讲明日/今晚，绝不在事件预告期重复播报同一事件；中途重算不发 Toast。主线把 `OnForecastMessage` 转既有单槽 Toast 与各事件 Message 同通道排队即可，不需额外去重；边界播报与临场 Toast 同秒相撞时后到覆盖先到属可接受（预报全文在电台日志可回查）。

## 7. 各事件缺口（1/2 已补，3/4 为既定口径）

以下缺口不阻塞现行预报（已用现有口径绕开并如实标注），补上后预报可更准：

1. **酸雨 pending 口（已补）**：集成批在酸雨组件加公开 `IsAcidRainPending()`（预告置位、落下/雨停清零），预报已改用真口区分 Warning/DoneToday。原缺口：`ALDWeatherSystem::bAcidRainPending` 为私有，`HasAcidRainOnDay` 预告期与雨停后同为 true，预报只能记 DoneToday。最小接口：`bool IsAcidRainPending() const`（天气系统）或酸雨组件 `IsAcidRainApproaching()`。补上后今日状态可区分 Warning/DoneToday。
2. **求救当日锚点口（已补）**：集成批加静态 `ALDDistressSignal::HasDistressOnDay(Day)`（仿尸潮同名口，查计数器+内存锚点），预报以真口为主、阶段委托内存锚点保留为兜底。原缺口：无 `HasDistressOnDay(Day)` 公开查询（锚点在剧情计数器 `distress_last_day` 私有读写），预报靠 `OnPhaseChanged` 委托记内存锚点，读档后锚点缺失会退回 ExpectedToday 误报「今日预计」。最小接口：`static bool HasDistressOnDay(int32 Day)`（仿尸潮 `HasMigrationOnDay`，查计数器+内存）。
3. **寒潮/酸雨/尸潮/求救「明日已排定」口**：四者明日掷骰都还没发生，本就不存在已排定状态，预报用概率估计是正确口径，**不需要**为预报预掷骰（预掷会改变事件分布与存档语义）。若将来主线想让气象站 Precise 档「看穿」明日掷骰，需各事件支持预掷+存档锚点，属大改，不在本批。
4. **昼夜跨天委托**：`ALDDayNightCycle` 无黎明/黄昏委托，预报用边界定时器+安全网绕开。若将来昼夜加 `OnDawn/OnDusk` 委托，预报可改订阅并删安全网（非必需）。

## 8. 存档

**不进存档、不升存档版本。** 预报全部由天数/季节/各事件当前状态推导；读档后静默重算（安全网 60s 内发现天数跳变，或主线读档后调 `RefreshForecast(false)` 立即重算）。播报计数只记内存并按 DayCount 重置，读档回退天数不会带旧额度刷屏，也不会因读档多弹一次（重算默认静默，边界到点才播报）。求救内存锚点读档后可能缺失，见 §7.2。

## 9. 集成清单（已集成，2027-01-01）

1. **挂载**：主角 `CreateDefaultSubobject<ULDWeatherForecastComponent>`（与酸雨/寒潮/四季同批挂载处），无需关卡摆 Actor；血月/尸潮/求救/天气/昼夜 Actor 照既有摆法，预报自动发现。
2. **HUD 小字落位**：绑 `OnForecastUpdated` 取 Headline 显示，或轮询 `GetHeadlineText()`（读缓存零成本）。建议拼到既有天数/季节小字行下方一行，不压战斗按钮、不压中间正下方物品栏；横屏全屏布局不变。
3. **Toast**：`OnForecastMessage` → 既有 `ULDToastWidget::ShowToast`（Normal 级、不弹窗），与各事件 Message 同通道。
4. **电台日志**：`OnForecastRadioLog` → `ULDRadioLogWidget::AppendLogEntry(FullText)`（或 TouchHUD 公开入口 `AppendRadioLogEntry`，面板未建时先建隐藏实例存行，同求救/四季口径）。全文多行拼一条日志行；追加行上限 30 行滚动淘汰既有口径不变（每日 2 条预报约占 15 天额度，主线如觉挤可只在黎明边界接电台、黄昏只 Toast——组件侧调 `MaxBroadcastsPerDay` 无法区分两路，需主线在回调里按时刻过滤）。
5. **气象站（已接）**：建造/拆除经 `LDBuildingComponent`、读档恢复经 `LDSaveSubsystem` 调 `SetForecastAccuracyTier(Standard/Rough/Precise)` 注入档位（存档 v36 气象站）；预报全文面板精度提示只读 `GetForecastAccuracyTier()` 显示。
6. **读档/睡眠后**（可选）：调 `RefreshForecast(false)` 立即静默重算，不等 60s 安全网。
7. **不要**在事件预告期另行转发预报头条（防双弹，见 §6）；不要把 `TomorrowProbability01` 原值显示给玩家（只露区间，保「预报不是全知」）。
8. **预报全文面板**（已落）：收纳盒新增「预报」条目（`ELDDrawerEntry::Forecast`，收纳盒现 12 条目、十一面板互斥 `CloseAllPanels`，暂停/死亡自动关），开关 `ULDWeatherForecastWidget`（居中 1400×880 同图鉴/技能规格，不压战斗区/物品栏）。面板只读组件接口（`GetForecastEntries/GetHeadlineText/GetFullForecastText/GetForecastAccuracyTier`），不自算风险：头条行 + 五事件各一行（今日状态 + 明日风险档与区间 + 组件整行文案含备战提示；来源缺失灰显「暂无信号」）+ 气象站精度提示（Rough 提示建造气象站可提升精度）。无 Tick：打开前 HUD 静默 `RefreshForecast(false)` 重算一次再 `RefreshAll`，开着时绑 `OnForecastUpdated` 事件刷新、收起零重建。

## 10. 真机待验项

- [ ] 首次 UE5.5 编译：委托签名（血月三委托共用 `HandleBloodMoonEdge`、尸潮/求救阶段枚举参数）、UHT 对三枚举+一结构体的生成。
- [ ] 黎明/黄昏边界播报时刻与昼夜边沿的先后（+2s 缓冲是否够曙光一日结算落地）；睡眠跳黎明后预报是否静默更新、是否误播。
- [ ] 读档回退天数后播报计数重置、不刷屏；求救读档后 ExpectedToday 误报窗口（§7.2 补口前）。
- [ ] HUD 小字落位横屏实机截图：不压战斗按钮/物品栏；头条长句（如冬季寒潮行）在 1920×864 均衡档是否截断。
- [ ] 电台日志每日 2 条全文对 30 行上限的挤占手感；Toast 与临场预告同秒相撞的覆盖手感。
- [ ] 概率数值手玩回校：冬季寒潮「高」是否名副其实、尸潮常年「高」是否让玩家麻木（若麻木可调 `HighRiskThreshold01` 或头条策略）、酸雨常年「低」是否降低备战感。
- [ ] 气象站建成后区间收窄的感知是否足够（Rough ±15 → Standard ±8）。
- [ ] 预报全文面板横屏实机截图：五事件行+头条+精度提示在 1400×880 内不截断、收纳盒 12 条目两列 6 行可点、开面板不压战斗按钮/物品栏、暂停/死亡自动关。
- [ ] 关卡缺某事件 Actor 时预报全文缺行、其余行正常（不崩、不误报）。

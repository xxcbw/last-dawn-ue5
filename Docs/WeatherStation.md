# 气象站（Weather Station）

> 状态：**建造件本体已落盘、待主线集成**（2027-01-01 气象站批）：`World/LDWeatherStation.h/.cpp` 新增，建造表登记、主角交互分支、预报档位注入、存档落盘均未接（集成清单 §6）。**未编译、无 APK、真机未验**（本机无 UE 环境），数值待真机手玩回校。
> 定位：补上天气预报（`Docs/WeatherForecast.md` §5/§9 第 5 项）预留未接的准确率档位接口——预报组件只收档位、不查建筑，气象站是「营地有没有一座完好气象站」的权威判定方。公众 v58 / 网页版不动。

## 1. 设计口径

- **完好开机 = Standard 档**：预报概率区间半宽 ±15 → ±8 个百分点（如冬季寒潮 24%：「约 5%~40%」→「约 15%~35%」）。破损（耐久 ≤ 上限 30%，同温室/地窖破损线）、关机、拆除后退回 `Rough`。`Precise`（±3）留给将来的升级气象站，本件不发放。
- **档位只收窄措辞、不改概率**：概率由各事件调度参数决定，气象站不能让寒潮更可能来，只能让预报说得更准（同预报组件口径）。血月确定事件与被守卫挡的事件不给区间，与档位无关。
- **营地至多一座**：守卫由集成线在建造表/放置校验执行，本类提供静态查询口（§3）。破损/关机的站仍占名额（先修理或拆除再建新的），防拆旧建新绕过修理造价、也防两座档位判定打架；关卡预置座与自建座同等计数。
- **无 Tick、无定时器**：运行状态惰性判定，`IsOperational()/GetForecastAccuracyTier()` 每次现算耐久与开关，外部伤害改了 `Health` 立即在查询口生效。代价：`OnOperationalChanged` 只在明确时点广播（开关/修理/复查/读档），集成方须在伤害结算、拆除等时点主动复查或重新注入档位（§6），否则预报组件缓存档位滞后。
- **手机架构**：无光源无粒子、占位拼装静态网格无阴影无碰撞（HitBox 除外），默认均衡档（1920×864~2218×1024 动态、60 帧不烫）零常驻负载；风速杯静态姿态不逐帧旋转。不碰战斗按钮/物品栏/HUD 布局，只给数据口与委托；无弹窗。

## 2. 造价与耐久

| 项 | 值 | 说明 |
|---|---|---|
| 构件 Id | `WeatherStation`（显示名「气象站」） | `ALDWeatherStation::BuildPieceId` |
| 造价 | 木板 `Plank` x8 + 废铁 `Scrap` x6 + 电子元件 `ElectronicParts` x1 | `ALDWeatherStation::BuildCosts()` 静态表，建造表行直接引用防漂移 |
| 耐久 | 200 | `BuildMaxHealth` 与构造 `MaxHealth` 一致，量级对齐发电机 200 |
| 破损线 | 耐久 ≤ 30%（即 ≤60）传感失效 | `BrokenHealthFraction=0.3`，同温室/地窖口径；修回 60 以上自动恢复 |

造价选料说明：木板做百叶箱+支架、废铁做桅杆/风速杯/天线、电子元件作传感核心。**2027-01-01 电子元件批已新增正式物品 `ElectronicParts`（电子元件，Resource/堆叠 20/0.2kg/Uncommon，追加物品表尾部、不升存档版）**，造价由暂用的激光指示器 `LaserSight` x1 改为 `ElectronicParts` x1（只改 `ALDWeatherStation::BuildCosts()` 一处，建造表行与修理公式引用同一静态表自动跟随；至多一座守卫不变）。来源两条真实接线：①搜刮刷新点优质/军用稀有池（`LDLootRefreshPoint::RareLootPool`，优质 7 选 1 单点单轮约 2.1%、军用 9 选 1 约 3.9%，出 1–2 件，满包剩余留点不吞）；②游商常售（`LDWanderingTrader` Stock 买价 90/卖价 36/每日 2 件、无声望门槛，满包容量预检不扣币）。图标 `T_Icon_ElectronicParts` 已真生成（默认表图标现 87 件，三处清单同步）。

## 3. 接口清单

### 3.1 静态守卫/档位查询（集成线调用，低频不逐帧）

| 接口 | 用途 |
|---|---|
| `static int32 CountWeatherStations(const UObject* WorldContext)` | 全图座数（预置+自建、完好与破损/关机全计） |
| `static bool CanBuildWeatherStation(const UObject* WorldContext)` | 座数 == 0 才可再建；放置校验与建造面板置灰查这个 |
| `static ALDWeatherStation* FindWeatherStation(const UObject* WorldContext)` | 第一座（守卫下即唯一座），无则 nullptr |
| `static ELDForecastAccuracyTier ResolveCampAccuracyTier(const UObject* WorldContext)` | 任一座完好开机 → `Standard`，否则 `Rough`；集成线一行注入预报组件 |

### 3.2 实例状态与操作

| 接口 | 用途 |
|---|---|
| `bool IsBroken() const` | 耐久 ≤ 破损线 |
| `bool IsOperational() const` | 未破损且开机（精度加成总开关，惰性现算） |
| `ELDForecastAccuracyTier GetForecastAccuracyTier() const` | 本座当刻档位（完好开机 Standard，否则 Rough） |
| `bool IsStationEnabled() const` / `void SetStationEnabled(bool)` | 开关查询/切换（建造面板/蓝图调用，不占交互键；变化广播+标脏） |
| `void RefreshOperationalNow()` | 修理/伤害结算后复查：刷状态灯，翻转广播 `OnOperationalChanged` |
| `float RepairStation(float Amount)` | 预置座修理回耐久（建造组件扣料后调用）；自建座走建造 `RepairPiece` 后调 `RefreshOperationalNow()` |
| `bool CanDemolish() const` | 恒 true（无内容物；拆除后集成方重新注入档位） |

### 3.3 交互与预报数据口（只提供数据，不做 UI）

| 接口/委托 | 用途 |
|---|---|
| `bool Interact(AActor* Interactor)` | 统一交互入口（同温室签名）：破损广播修理请求，未破损广播查看请求；超距/无监听返回 false 并置反馈文案 |
| `FText GetInteractPrompt() const` | HUD 提示（「查看天气预报（标准精度）」/「修理气象站（破损、预报精度下降）」/关机版） |
| `FText GetLastInteractFeedback() const` | 最近一次交互反馈（主角分支转 Toast） |
| `FText GetForecastSummary() const` | 站状态行 + 预报头条一句（Toast 显示用；预报组件缺失如实报「暂无预报」） |
| `FText GetForecastFullText() const` | 站状态行 + 预报多行全文（预报面板/电台回查用） |
| `OnForecastViewRequested(Station, Interactor, Summary)` | 查看请求：集成方转 Toast Normal 或开面板读全文 |
| `OnRepairRequested(Station, Interactor)` | 破损修理请求：建造组件绑定处理（同温室口径） |
| `OnOperationalChanged(Station, bOperational, AccuracyTier)` | 运行翻转：集成方据此 `SetForecastAccuracyTier` 注入预报组件 |

预报数据现查玩家 Pawn 上的 `ULDWeatherForecastComponent`（`GetHeadlineText()/GetFullForecastText()`，已核实存在），不缓存指针、主角重生自动跟上；找不到不编造预报。

### 3.4 存档口

`FLDWeatherStationSaveData ExportState() const` / `void ImportState(const FLDWeatherStationSaveData&)`，结构见 §5。

## 4. 占位视觉（非白膜）

灰黄锈色低饱和末世色，引擎基础形染色拼装，全部无阴影无碰撞（HitBox 除外）、运行时不逐帧移动：

- **百叶箱**（继承 Mesh）：70×50×60cm 箱体、箱心高 150cm，灰黄旧漆；正面三条百叶斜置。
- **支架**：双木柱（120cm 高）+ 中段横撑，托起百叶箱。
- **传感盒**：箱底前部锈褐小盒 + 正面状态灯（完好开机橄榄绿、破损/关机锈红，只染占位灯）。
- **桅杆天线**：箱后灰铁细杆升至约 330cm，顶部横杆。
- **风速杯**：桅杆中段横臂 + 三只褪色灰黄杯静态三角排布（不逐帧旋转，手机架构口径）。
- **HitBox**：55×55×165cm 半Extent 罩整站，Visibility 供交互射线、Pawn 防穿，不挡感染者/战斗射线（不是掩体）。

蓝图指定正式网格时百叶箱不覆盖不染色；拼装件恒染色（同温室口径）。

## 5. 存档需求（集成线升存档版）

结构 `FLDWeatherStationSaveData` 已定义（`StationId / Location / Health / bEnabled`），**尚未落盘**。建议并入存档 **v36**（当前 v35 地窖批，`LDSaveGameEx::CurrentSaveVersion`）：

1. `FLDWorldSaveData` 尾部加 `TArray<FLDWeatherStationSaveData> WeatherStations`。
2. `ULDSaveSubsystem` 收集侧全图 `ExportState`（按 `StationId` 去重只捕获第一座，撞 Id 打 Warning）。
3. 恢复侧仅当 `LoadedSaveVersion >= 36` 才在建造重生后按 `StationId` 对号 `ImportState`；<36 整段跳过、气象站保持关卡/建造初始状态（开机），不拿默认值覆盖活状态。
4. `Location/Health` 与既有建造记录重叠：自建座以建造记录为准，`ImportState` 不传送、只校验落点偏差（>300cm 打 Warning），`Health>=0` 时钳制恢复（预置座靠它恢复破损）；真正新增字段是开关 `bEnabled`。
5. 恢复后重新注入预报档位：`ImportState` 会强制广播 `OnOperationalChanged`，集成线也可统一调 `ResolveCampAccuracyTier` 注入（二选一，注入同值无副作用）。
6. 合并 v36 前已知缺口：开关读档回开机（耐久随建造记录走不受影响），不假装已持久化。

`StationId` 口径：关卡预置填 `WeatherStation_Camp_01`；自建件 `BeginPlay` 按落点派生 `WeatherStation_Built_<X/10>_<Y/10>`（同地窖口径）。

## 6. 集成清单（主线执行，本批未改任何共享文件）

1. **建造表登记**（`ULDBuildingComponent::DefaultDefs` 尾部加行，同地窖行写法）：`Add(TEXT("WeatherStation"), TEXT("气象站"), ELDBuildSnapType::Prop, ALDWeatherStation::BuildCosts(), ALDWeatherStation::BuildMaxHealth)`，`PieceClass` 显式指 `/Script/LastDawn.LDWeatherStation`，不走约定蓝图；ghost 预览仍是基类占位盒。无需跑建蓝图脚本。
2. **至多一座守卫**：放置校验（建造组件放置/确认路径）查 `ALDWeatherStation::CanBuildWeatherStation(this)`，为 false 时拒绝放置并 Toast「营地已有气象站（至多一座），先修理或拆除现有气象站」；建造面板气象站条目同口径置灰。注意关卡预置座也计数（预置了就不能再建，属预期）。
3. **预报档位注入**（预报组件 `SetForecastAccuracyTier`，补 `Docs/WeatherForecast.md` §9 第 5 项）：在以下时点统一调 `Player->WeatherForecast->SetForecastAccuracyTier(ALDWeatherStation::ResolveCampAccuracyTier(Player))`——建成后、拆除后、建造修理后、外部伤害结算后（站体耐久变化处）、读档恢复后；并绑每座站的 `OnOperationalChanged` 做开关/修理翻转的即时注入（新建座生成后补绑，同温室 `BindGreenhouse` 模式）。改档静默重算区间、不补发 Toast（预报组件既有口径）。
4. **主角交互分支**（`ALDPlayerCharacter::Interact` 射线命中链加一支，同温室/地窖写法）：`Cast<ALDWeatherStation>` 命中后先绑 `OnForecastViewRequested`（回调把 Summary 转单槽 Toast Normal，或开预报面板读 `GetForecastFullText()`）再调 `Interact(this)`；返回 false 时读 `GetLastInteractFeedback()` 转 Toast + `PlayUIError`。提示文案走 `GetInteractPrompt()` 进既有交互提示行，不压战斗按钮/物品栏。
5. **修理接线**（建造组件，同温室 `BindGreenhouse/HandleGreenhouseRepairRequested` 模式）：绑 `OnRepairRequested`；自建座走 `RepairPiece`、预置座按 WeatherStation 构件定义同一造价公式扣料后 `RepairStation` 回满，材料不足 Toast 说明不假成功；修理落点后调 `RefreshOperationalNow()` 并按第 3 项重新注入档位。建造面板修理路径同样在修理后调 `RefreshOperationalNow()`（本类无定时器自查，不调状态灯/档位会滞后）。
6. **拆除守卫登记**（`CanDemolishPiece` 加一支）：查 `CanDemolish()`（恒 true，直接放行即可，登记是为了拆除后按第 3 项重新注入档位、预报退回粗略）。
7. **存档 v36**：按 §5 落盘/恢复，恢复后注入档位。
8. **关卡预置建议**（可选）：营地内空旷高处预置一座 `WeatherStation_Camp_01`（朝向 +X 正面朝营地中心），让玩家开局就感知标准精度、再理解破损/拆除的代价；预置后建造表气象站条目会被守卫置灰，属预期。若希望玩家自建体验完整则不预置。预置座耐久/开关靠 §5 存档段恢复（v36 前开关不持久、耐久无建造记录不恢复，预置破损座读档会回满——集成 v36 前别预置破损座做教学）。
9. **不要**把 `TomorrowProbability01` 原值经气象站面板显示给玩家（只露区间，保「预报不是全知」，同预报文档口径）；不要给气象站加逐帧风速杯旋转/粒子/光源（手机架构）。

## 7. 未验项

- [ ] 首次 UE5.5 编译：三委托签名（含 `FText`/`ELDForecastAccuracyTier` 参数）、UHT 对存档结构体生成、`BuildCosts()` 静态表与建造表行引用。
- [ ] 集成后真机：建成即区间收窄感知（Rough ±15 → Standard ±8）、破损跌破 60 后退回粗略、修理恢复、拆除退回、关机/开机切换，档位注入时点无滞后无重复 Toast。
- [ ] 至多一座守卫：预置座在场时建造面板置灰与放置拒绝文案；拆除后可再建。
- [ ] 交互查看摘要 Toast 在横屏 1920×864 均衡档是否截断；HitBox 330cm 高是否误挡交互射线/玩家走位（桅杆细但盒宽 110cm，待实机截图回校盒体）。
- [ ] 占位拼装实机截图：百叶箱/支架/风速杯/天线比例与灰黄锈色是否达标、状态灯变色可辨；正式网格到位后拼装件去留。
- [ ] 存档 v36 落盘后：开关/预置座破损耐久读档恢复、旧档（<36）跳过不覆盖、恢复后档位正确。
- [ ] 造价手感：`ElectronicParts` 稀有池概率/游商 90 币是否卡气象站进度（真机手玩回校）。

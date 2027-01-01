# 稻草人诱饵（营地防御设施）

十字木架套破布衣、戴草帽的人形假人，靠人形轮廓把巡逻态感染者
勾到营地外围撕扯，给玩家/营地争取时间。只借末世生存通用玩法，
不抄任何现成游戏素材。

> ⚠️ 全部代码未编译验证（本机无 UE5 环境、无显卡），数值均为
> 骨架值，待装有 UE5.5 的电脑首次编译 + REDMI 真机手玩调。
> 不要把本文当已验证结论。
> 🔧 集成状态（2027-01-01）：**已集成（存档 v44 批）**。
> 建造表 Scarecrow 行+ghost、主角 Interact 射线+近距兜底
> 分发（完好切开关、破损扣 RepairCosts 纤维 4+布料 1 修
> 满并镜像回建造记录）、耐久镜像（破损翻转绑定+存档收集
> 时回写+建造导出有效耐久）、存档 v44 `WorldData.
> Scarecrows` 按 ScarecrowId 对号旧档<44 整段跳过、关卡预
> 置 Scarecrow_Camp_01（营地西侧外围 (-1850,250)）+校验
> FAIL+重建保留。HUD 标记角标（§5.4）已于 2027-01-01
> HUD 角标批接通（小地图十字假人标记+状态小字+撕烂
> Toast，见 §8，未编译未真机验）；音效（§5.6/§9）槽位+接线
> 已落、资产待配未配静默；
> 拆除无非空守卫走通用路径。

## 文件

| 文件 | 内容 |
|---|---|
| `Source/LastDawn/World/LDScarecrow.h` | 本体声明（引怪/耐久/存档结构/委托） |
| `Source/LastDawn/World/LDScarecrow.cpp` | 本体实现（1Hz 扫描/承伤节流/占位拼装） |
| `Docs/Scarecrow.md` | 本文 |

## 1. 玩法定位与分工

| 手段 | 形态 | 半径 | 持续 | 定位 |
|---|---|---|---|---|
| 锈铃罐 `ALDNoiseDecoy` | 扔出去的持续声源 | 32m（落地首拍 40m） | 12 秒一次性 | 绕路/搜刮/脱身的临时窗口 |
| 瞭望塔 `ALDWatchtower` | 固定建造设施 | 白天有人 60m 起 | 长期 | 只预警、不引怪 |
| **稻草人诱饵（本类）** | 固定建造设施 | 白天 20m / 夜晚 32.5m | 长期，会被撕坏要修理 | 营地外围常驻假人，夜袭时把巡逻怪勾在外围撕扯 |

典型打法：营地外围（尤其夜袭来向）放 1~2 座稻草人 → 夜里巡逻怪
被勾到假人边撕扯 → 玩家在营地内射击/修墙，或趁怪聚堆扔燃烧瓶。
白天半径打折（假人轮廓不唬人），主要价值在夜晚，与夜袭节奏对齐。

## 2. 引怪机制（复用现成接口，不新造 AI）

1Hz 扫描遍历 `ALDInfectedCharacter`，对半径内、存活
（`Survival->IsAlive()`）、未隐藏（池中待命体跳过）、控制器
`State == ELDInfectedState::Patrol` 的感染者调现成接口周期刷新：

```cpp
AI->AttractToLocation(Center, AttractDurationSeconds); // 2.5s，1Hz 刷新
```

口径与噪音诱饵/手雷噪音/照明弹完全一致：

- **追击/攻击玩家中的不打断**：本类只引 Patrol 态，且
  `ALDInfectedAIController::Tick` 里玩家感知分支优先于吸引分支。
  玩家贴在稻草人边上时感染者先追人、不理假人——稻草人要放营地
  外围、玩家别站它旁边。这是刻意的玩法边界，不是 bug。
- 感知仍是纯距离球、无视线判定，隔墙同样被勾（与既有 AI 同模型，
  不在本批改平衡模型）。
- 停用/破损失效后已发出的吸引计时不撤销、自然过期（2.5 秒），
  怪在假人边停留数秒才散回巡逻，不瞬间放怪（同噪音诱饵哑火口径）。

## 3. 数值（骨架值）

- 继承 `ALDBuildPiece`，耐久即 `Health/MaxHealth`，上限
  **260**（`SuggestedMaxHealth`，别名 `BuildMaxHealth` 同值；
  比自动弩塔 220 略厚、远低于瞭望塔 400）。
- 建造造价 `BuildCosts()`：**木材 Wood x6 + 纤维 Fiber x8 +
  布料 Cloth x3**（木架/麦秸填充绑扎/破布衣裤；便宜消耗型防御，
  营地外围可多放）。修理造价 `RepairCosts()`：**纤维 x4 + 布料 x1**。
- 吸引半径乘算口径：

  ```text
  有效半径 = BaseAttractRadius(2500cm=25m)
           × 昼夜系数（夜 NightRadiusScale 1.3 / 白天 DayRadiusScale 0.8）
  ```

  | 情形 | 有效半径 |
  |---|---|
  | 白天 | 20m |
  | 夜晚 | 32.5m |
  | 停用/破损 | 0（不引怪） |

  昼夜判定读 `ALDDayNightCycle::IsNight()`（DawnHour=6 /
  DuskHour=19，同瞭望塔口径）；关卡无昼夜系统时按白天算
  （`bAssumeNightWhenNoDayNight=false`，半径取小的一侧，宁可少引
  不可误引）。夜里感染者视距 3200 与夜引半径 3250 同界：夜袭时
  稻草人能把巡逻怪勾在外围，但玩家自己别进怪的视距。
- **破损线**：耐久 <= 上限 `BrokenHealthFraction`（**30%**，同温室/
  织布机等设施破损线）时假人被撕烂失效：停止引怪、不再承伤
  （感染者失去兴趣散开），草帽倾斜、头耷拉、破布衣变死灰；
  修理回 30% 以上自动恢复引怪。耐久归零为彻底损坏
  （`IsDestroyed()`），是否拆除归建造系统通用路径。
- **承伤节流**（防一群怪瞬间拆光）：每只撕扯中的感染者每秒贡献
  `TearingDamagePerAttackerPerSecond`（**2**），全体每秒总量封顶
  `MaxTearingDamagePerSecond`（**8**，固定 1 秒窗口）。可用耐久
  182（260 的 70%）下：单只约 91 秒撕到失效、2 只约 46 秒、
  4 只以上围攻约 23 秒——够拖一波夜袭，又不无敌钉死怪群。
  不直接用感染者 `AttackDamage`（12/1.2s=10 点/秒，单只 18 秒就
  撕到失效，假人撑不过一波）。
- 撕扯距离 `TearRange` **300cm**：控制器停步点在吸引点 150cm 外、
  移动接受半径 80，300 容忍站位漂移又不隔空掉耐久。
- 玩家交互：完好态 `Interact` 切换启用/停用；破损态广播
  `OnRepairRequested` 请求修理（集成方扣 `RepairCosts()` 后回调
  `RepairToFull()`/`RepairByAmount()`，本类不碰背包；无监听返回
  false）。提示文案含引住只数/耐久百分比/当前半径。

## 4. AI 接线真实情况（重要，勿误报「怪会打稻草人」）

查 `LDInfectedAIController.h/.cpp` 与 `LDInfectedCharacter`
实证，现状是：

- 控制器只有 `Patrol/Chase/Attack` 三态；`Attack` 只认玩家
  （Tick 内与玩家距离 <= `AttackRange` 时 `TryAttack(Player)`），
  **没有攻击建筑/假人的目标接口**，也没有仇恨目标字段可写。
- 被吸引（`AttractToLocation`）的感染者走向吸引点，距点
  **150cm 外停步**（控制器既有 `>150` 判定），不会挥爪。
- `ALDInfectedCharacter::TryAttack(AActor* Target)` 虽是公开
  函数，但只对带 `ULDSurvivalComponent` 的目标扣血；建造件没有
  该组件，直接调它打稻草人是零伤害（只吃冷却）。

所以本类的承伤**由稻草人自己结算**（`bSelfApplyTearingDamage`
默认 true）：扫描时统计已走到撕扯距离内、仍在 Patrol 态且被本
稻草人吸引的感染者，按 §3 节流口径扣自身耐久。表现上感染者围在
假人边、耐久持续掉、撕到 30% 失效散开，玩法闭环成立且不改 AI。
缺口是感染者没有攻击动画/朝向锁定（停步围观姿态，动画归蓝图/
动画系统，本批不做）。

将来主线若给 AI 加建筑攻击目标（例如控制器新增
`AttackTarget` 弱引用 + 到达后周期调目标的受击口），接线方式：

1. AI 命中假人时调公开接口
   `Scarecrow->ApplyTearingDamage(Amount, InfectedActor)`
   （已带每秒总量节流与破损/停用不承伤，返回实际扣除量）；
2. 同时把该稻草人的 `bSelfApplyTearingDamage` 设为 false，
   防自结算与 AI 命中双算；
3. 引怪仍走现有 `AttractToLocation` 刷新，不需要改本类。

在主线做这一步之前，不要对外宣称感染者会「攻击」稻草人——准确
说法是「被吸引到稻草人边撕扯（耐久由稻草人按只数节流结算）」。

## 5. 父级集成清单（v44 已接通 1/2/3/5/7；4 HUD 角标 2027-01-01 已接通见 §8；6 音效槽位+接线已落、资产待配见 §9）

1. **建造表行**：`ULDBuildingComponent::DefaultDefs` 新增
   `Scarecrow` 行（显示名「稻草人诱饵」），`PieceClass` 显式指
   `ALDScarecrow`（同 TripwireAlarm 口径；若走包装件模式同
   Watchtower，则另建包装件生成真身），造价/耐久读
   `BuildCosts()`/`SuggestedMaxHealth`；ghost 实形接
   `GetPlaceholderPartLayouts()`（同瞭望塔接法）。
2. **耐久镜像**：建造记录 Health 与本体互相同步走
   `SyncDurability(NewDurability, Ceiling)`（上限只升不降）；
   本体自结算撕扯掉的耐久需回写建造记录（读 `Health` 或绑
   `OnBrokenChanged` 时同步），否则读档/拆除返还按旧耐久算。
   拆除走通用路径（`CanDemolishPiece`），返还口径父级定。
3. **主角 Interact 分发**：射线命中 + 近距兜底两路都认
   `ALDScarecrow`，调 `Interact(Player)`，提示文案读
   `GetInteractPrompt()`；破损态先绑 `OnRepairRequested`
   （扣 `RepairCosts()` 材料、成功后 `RepairToFull()` 并回写
   建造记录耐久、材料不足 Toast 提示），再调 `Interact`。
4. **HUD/标记（已接通，见 §8）**：绑 `OnAttractedCountChanged`
   （状态小字「引住 N 只」，只在变化时广播）、`OnBrokenChanged`
   （Toast「稻草人被撕烂了」+ 小地图标记变色，位置名读
   `LocationLabel`）；战斗按钮常驻口径不变，稻草人是建造
   设施不进战斗簇。
5. **存档段**：`FLDScarecrowSaveData`（ScarecrowId + bEnabled）
   并入 `FLDWorldSaveData` 新数组、升存档版本、旧档整段跳过
   （同瞭望塔 v28 接法）；耐久走建造记录镜像不进本结构。
   `ExportState/ImportState` 已备，Import 须在 BeginPlay 后调。
6. **音效（槽位+接线已落、资产待配，见 §9）**：撕扯/撕烂/修好
   三声走 ULDAudioManager Catalog 槽，资产按约定名落盘即生效，
   未配静默。
7. **关卡预置**：营地外围预置点（可选，`bStartEnabled`/
   `ScarecrowId`/`LocationLabel` 在关卡实例上填）。

## 6. 手机架构口径

- 无常驻 Tick（`PrimaryActorTick.bCanEverTick=false`）：1Hz
  定时器扫描（间隔钳制下限 1.0s），多座相位天然错开；停用/破损
  整拍跳过感染者遍历。距离一律 `DistSquared2D` 平方裁剪、无
  开方；遍历复用成员数组 `ScratchInfected` 不反复分配。
- 占位视觉：19 件基础形拼装染色非白膜（十字木架+斜撑+土堆+
  灰蓝破布衣/锈红补丁+麦秸手颈腰束+草帽+麻布袋头，灰黄低
  饱和），全部 `NoCollision`（交互靠 HitBox Visibility）、
  `CastShadow=false`、无光源；状态色/草帽倾斜只在破损/开关
  翻转时刷。默认均衡档（约 1920×864~2218×1024 动态、阴影
  2048、目标 60 帧不烫）下单座新增负载 = 19 个基础形件 +
  1Hz 一次感染者遍历，与瞭望塔同量级。
- 画质三档（流畅约 1600×720 / 均衡默认 / 极致原生 2772×1280）
  本类无档位分支：无阴影无光源无逐帧逻辑，三档同开销；正式
  网格到位后 LOD/ASTC 走全局管线，蓝图子类换网格时
  `EnsureVisuals` 不覆盖已指定网格的件。

## 7. 未验证项

- 未编译（本机无 UE5）：头文件包含路径、委托签名、部件表组件
  顺序与 `EnsureVisuals` 遍历一致性均为静态自查，未经编译器
  与 UHT 验证。
- 未真机：吸引半径昼夜手感、撕扯节流时长、破损/修理闭环、
  占位拼装比例与草帽倾斜观感、1Hz 扫描与夜袭怪群叠加的帧率/
  发烫，均待 Development APK 装 REDMI 实测。
- AI 攻击动画/朝向缺口见 §4；在主线给 AI 加建筑攻击目标并按
  §4 接线前，感染者是停步围观姿态撕扯。
- 集成清单 §5 第 6 项音效槽位+接线已落、资产待配（§9）；
  第 4 项 HUD 标记角标已
  接通（§8）；其余已接通（建造表/Interact/存档/关卡
  预置），未编译未真机验同上。

## 8. HUD 角标/状态提示（2027-01-01 HUD 角标批）

> ⚠️ 未编译验证（本机无 UE5 环境、无显卡）、未真机验：
> 标记形状/小字槽位/Toast 时长均为静态自查口径，待
> Development APK 装 REDMI 横屏实测（小字与摇杆区/
> 收纳盒的实际间距、标记在小地图尺寸下的可辨识度）。

### 数据口（本体新增，纯读无副作用）

- `ELDScarecrowHUDState`：`Disabled / Functioning /
  Tearing / Broken / Destroyed`，判定优先级
  Destroyed > Broken > Disabled > Tearing >
  Functioning（破损待修优先于停用显示；撕扯是生效
  子态单独成档）。入口 `GetHUDState()`。
- `FLDScarecrowHUDInfo` + `GetHUDInfo()`：状态 +
  耐久百分比整数（`GetDurabilityPercent()`，0~100
  钳制、上限异常按 0）+ 引住数 + 撕扯数，一次读齐。
- 不改存档结构/版本、不改建造与主角：HUD 侧只读
  数据口 + 绑既有 `OnAttractedCountChanged` /
  `OnBrokenChanged` 两条委托。

### 小地图标记（`ULDMinimapWidget`，大地图同享）

- 复用既有 ≤2Hz 标记刷新（借 HUD 10Hz 位姿轮询内部
  节流），无新增 Tick/定时器；NativePaint 只读缓存。
- 十字假人形（头小菱形+横臂+竖杆，线描无新资产）：
  生效麦秸黄、被撕扯锈红+外环菱形、已撕烂/彻底损坏
  死灰+叉、停用暗灰蓝；图标下三段耐久档刻度
  （>66% 三段 / >33% 两段 / >0 一段 / 归零无段）。
  耐久百分比入标记缓存前量化到档位边界，防撕扯掉
  耐久时缓存逐拍不等触发无谓重绘；精确百分比看
  状态小字。
- 迷雾过滤与瞭望塔同口径：绑了探索组件时只画已探索
  格内的稻草人（结构类标记不剧透）；未探索格内的
  撕烂状态仍由状态小字+Toast 告知，不藏警报。

### HUD 状态小字（`ULDTouchHUDWidget::ScarecrowText`）

- 风场小字正下方固定一槽（标准档约 y532~560、x148
  起宽同风场小字，左下摇杆区上缘约 y612 留间隙），
  字号 20、纸黄字+深色投影、`HitTestInvisible` 纯
  展示，不挡战斗按钮/底中物品栏/摇杆视角区，不进
  收纳盒，横屏全屏布局不动；WBP 可选绑定，不绑则
  C++ 补建。无稻草人整条 Collapsed 保主界面清爽。
- 汇总全部已绑稻草人一行（单座位置看小地图标记）：
  - 被撕扯中（锈红）：「稻草人 被撕扯中：引住 N 只 ·
    撕扯 M 只 · 最低耐久 P%」（有撕烂座附「· 已撕烂
    X 座」）
  - 有撕烂失效（锈橙）：「稻草人 已撕烂 X 座 · 待修理
    （纤维 x4 + 布料 x1）」（有生效座附「· 其余 Y 座
    生效中」）
  - 生效中（纸黄）：「稻草人 生效中 X 座（· 引住 N
    只）· 最低耐久 P%」
  - 全停用（灰显）：「稻草人 已停用 X 座」
  - 最低耐久只统计生效/撕扯座（撕烂/停用座混进来
    会误导）。
- 驱动：事件+低频，无常驻 Tick、无新定时器。引住数
  变化/破损翻转走委托即时刷新；撕扯数/耐久% 无专用
  委托，借既有流式补绑扫描（2 秒快扫/4 秒慢扫）
  顺带对账，撕扯开始与耐久掉档最迟一扫跟上。绑定
  扫描同发电机口径：构造/BindToPlayer 各扫一次、
  流式/自建靠补绑或显式 `RefreshScarecrowBindings()`
  立即补绑、AddUnique 防重复、NativeDestruct 全
  解绑；文案+色档脏比较，没变零重绘。
- Toast：撕烂翻转锈橙警示 4 秒「{LocationLabel}的
  稻草人被撕烂了 · 已失效，去修理（纤维 x4 + 布料
  x1）」（位置名留空用通用文案）；修回 Normal 2.5
  秒「稻草人已修好 · 恢复引怪」。只在翻转事件弹，
  绑定时已破损不补弹（小字常驻提示待修理）。

### 手机架构口径

- 新增负载：小地图 ≤2Hz 刷新多遍历个位数稻草人读
  数据口；HUD 小字事件刷新 + 既有补绑扫描顺带对账
  （不新增定时器）；标记线描每座约 5~8 条线段。
  默认均衡档（约 1920×864~2218×1024 动态、阴影
  2048、目标 60 帧不烫）下可忽略，三档同开销。
- 未动：`LDPlayerCharacter` / `LDBuildingComponent` /
  `LDSaveSubsystem` / 存档版本；战斗按钮常驻与底中
  物品栏布局未改。

## 9. 音效（2027-01-01 稻草人音效批）

> ⚠️ 未编译验证（本机无 UE5 环境）、未真机验；三件资产待配，
> 未配时全部静默（槽位/接线先行，资产落盘即生效零改代码）。
> 资产清单/检索词/格式见 `Source/LastDawn/Audio/README.md`
> 「稻草人三件待配资产」。

- Catalog 三槽：`ScarecrowTearing`（稻草/布料撕扯）/
  `ScarecrowTornDown`（撕烂倒下）/ `ScarecrowRepaired`
  （修好确认），约定路径 `/Game/Audio/SFX/SC_Scarecrow*`，
  预加载目录已含三槽。
- 类别 `ELDOneShotKind::Scarecrow`（尾部追加）：40m 裁剪
  （同战斗声，假人在营地外围、玩家在营地内可闻）+平方
  衰减、节流 0.9s、并发 2、优先级 2（可抢占战斗/水声，
  被受伤/UI/爆炸/警钟抢占）；归音效音量组，切后台静音
  同一次性口径。默认均衡档口径不变（一次性声、不占常驻
  声道、无循环组件）。
- 撕扯声：1Hz 扫描拍内触发，撕扯数>0 且单座距上次播声满
  `TearingSoundIntervalSeconds`（默认 2.5s，1Hz 量化实际
  约每 3 拍一声）播一声一次性音效，首只撕扯立即播；音量
  随撕扯数 0.55~0.79、音高随机 0.92~1.08。管理器全局
  节流键 `LD_ScarecrowTearing` 再限全图至多约每 0.9s 一声，
  多座同撕不叠合唱（单座节流状态在本体、无常驻 Tick）。
  本拍刚撕烂时只播撕烂声不叠撕扯声。
- 撕烂/修好声：破损翻转事件播（与 Toast 同事件，一处汇合
  RepairByAmount 修理与 SyncDurability 通用修理/受损两路，
  不双播），节流键按座 `ScarecrowId`；撕烂音量 0.95、修好
  0.8 位置声（玩家修理时在旁边，不走 2D UI 声）。生成/读档
  初始 `SyncDurability` 翻转不播：音效首拍扫描/玩家交互/
  外部撕扯/修理入口后才武装（`bAudioPrimed`），初始状态
  对齐不误报「刚被撕烂」。
- 未动：存档结构/版本（节流/武装状态不进存档）、公众 v58、
  网页版；资产落盘时再同步导入脚本计数。

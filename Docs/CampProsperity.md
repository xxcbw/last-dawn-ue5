# 营地繁荣度系统（Camp Prosperity）

对标《明日之后》营地繁荣度：把建造、防御、人口、种植、设施汇总成一个
营地成长评分，等级 1~5，升级给一次性奖励、高等级给常驻增益。

- 代码：`Source/LastDawn/Systems/LDCampProsperityComponent.h/.cpp`
  （`ULDCampProsperityComponent`，UActorComponent）
- 状态：**已集成接线、未编译/未真机验**（2027-01-01 v17 集成批；
  本机无 UE5 工具链）。主角挂载、升级 Toast+奖励自动发放、生命/
  体力/游商折扣/作物概率四项增益注入、存档 v17 均已接；夜袭奖励
  倍率 2027-01-01 已接黎明结算（见增益表）。落点见文末集成记录。

## 挂载与性能口径（mobile-first）

- 挂主角 `ALDPlayerCharacter`，与 Building/CampPopulation/Story/
  Achievement 同体（数据源都在同体或关卡里）；不挂 GameMode——本工程
  无自定义 GameMode 承载系统组件的先例，存档恢复也按玩家组件走。
- **无 Tick**。事件驱动：同体 `ULDBuildingComponent::OnBuildChanged`、
  `ULDCampPopulationComponent::OnPopulationChanged` 触发即复算；
  另加 30s 低频定时器兜底（篝火点燃/熄灭、作物阶段、预置设施无委托）。
- 复算含 6 类 `TActorIterator` 关卡扫描（篝火/菜地/储物箱/工作台/
  净水器/雨水收集器），每类个位数~十几量级、30s 一次，均衡档常驻
  负载为零。查询接口读缓存，HUD 每帧读也零成本。
- 首次复算在 BeginPlay 后 2s 静默进行（等 NPC 注册/关卡就绪，开局
  不弹「升级」Toast）；读档 `ImportState` 同样静默校准。

## 评分公式

全部只读真实数据源，无编造接口：

| 分项 | 数据源（真实接口） | 公式 | 上限 |
|---|---|---|---|
| 构件数 | `ULDBuildingComponent::GetPieces()` | 件数 ×1 | 150 |
| 构件种类 | 同上记录 `PieceId` 去重 | 种类 ×6 | 60（10 种） |
| 防御等级 | `ULDStoryComponent::GetCounter("camp_defense_level")`（0~5，建造组件同步） | 等级 ×12 | 60 |
| 人口 | `ULDCampPopulationComponent::GetAliveCount()` | 存活 ×15 | 120（8 人） |
| 种植 | `ALDCropPlot` 扫描 + `GetStage()` | 地块 ×4（封顶 12 块）+ 在种（Seed/Sprout/Mature）×3（封顶 12） | 84 |
| 设施 | 建造记录 PieceId（StorageBox/Workbench/WaterPurifier/RainCollector）与关卡 Actor（`ALDStorageChest`/`ALDWorkbench`/`ALDWaterPurifier`/`ALDRainCollector`）**取大** | 每类：首台 15、每多一台 +3（最多计 5 台=27），4 类 | 108 |
| 篝火 | `ALDCampfire::IsLit()` + `Health/MaxHealth`（篝火无等级概念） | 点燃 20 + 耐久比 ×10（取整）；无篝火 Actor 但有自建 Campfire 构件记录给 8 分保底 | 30 |
| 陷阱 | 建造记录 SpikeTrap/TripwireAlarm | 件数 ×3 | 30（10 件） |

说明与取舍：

- 设施「取大」防双计：自建储物箱/净水/集雨生成的正是同类 C++ Actor，
  记录数与 Actor 数是同一批；工作台自建走蓝图占位件、预置是
  `ALDWorkbench`，两边都有时取大少计——宁少勿刷。
- 防御等级与构件数有部分重叠（墙既计件数又涨防御），是刻意的：
  防御分奖励「围得起来」而非单纯堆件。
- 人口未封口（NPC 流式加载中）时 `GetAliveCount()` 可能偏低，30s
  复算自愈；本系统不写任何剧情变量，不污染结局判定。
- 各项封顶防单项刷分（刷墙/刷菜地到顶后必须补其他短板）。

## 等级与阈值

| 等级 | 名称 | 阈值分 | 参考状态 |
|---|---|---|---|
| 1 | 废墟营地 | 0 | 开局预置营地（篝火+工作台+储物箱+几块菜地）约 70~90 分 |
| 2 | 临时据点 | 100 | 自建一圈基础构件+设施齐一两样 |
| 3 | 安稳营地 | 220 | 墙围成型、人口到齐、种植/净水运转 |
| 4 | 繁荣庄园 | 360 | 大庄园+多设施+陷阱防线 |
| 5 | 曙光要塞 | 520 | 接近各项封顶的满配营地 |

当前等级随评分升降（拆房/NPC 死亡会掉级，增益按当前等级）；历史
最高等级单独记录，决定一次性奖励可领范围。阈值为骨架值，待真机
手玩校准（尤其预置营地实际得分需进关卡实测）。

## 增益表与注入点（五项均已注入）

组件只提供查询，结算处相乘（与感染/餐食倍率同口径）：

| 增益 | 查询接口 | L1 | L2 | L3 | L4 | L5 | 注入点 |
|---|---|---|---|---|---|---|---|
| 营地内生命回复（点/秒） | `GetCampHealthRegenPerSec()` | 0 | 0.15 | 0.30 | 0.50 | 0.80 | 生存结算（`ULDSurvivalComponent` Tick 或主角低频定时器）：`IsOwnerInCamp()` 为真时 `Heal(速率×Dt)`；建议饱食/水分任一为 0 时不回复，防饿着回血 |
| 营地内体力恢复倍率 | `GetCampStaminaRegenMultiplier()` | 1.00 | 1.10 | 1.20 | 1.35 | 1.50 | 生存 Tick 体力恢复处，与感染 `GetStaminaRegenMultiplier()`、餐食倍率连乘 `StaminaRegenPerSec`；仅营地内 |
| 游商买入价倍率 | `GetTraderBuyPriceMultiplier()` | 1.00 | 0.97 | 0.94 | 0.90 | 0.85 | 交易结算算买入价处（`FLDTraderStockEntry::BuyPrice` 参与计算的唯一地点，集成时定位）：`max(1, ceil(BuyPrice×倍率))` 旧世币；卖出价不打折 |
| 作物额外产出概率 | `GetCropBonusYieldChance()` | 0 | 5% | 10% | 15% | 20% | 收获结算（`ALDCropPlot::OnCropHarvested` 回调入包前）：掷骰命中主产出 +1 |
| 夜袭奖励倍率 | `GetNightRaidRewardMultiplier()` | 1.00 | 1.10 | 1.25 | 1.40 | 1.60 | 黎明结算 `ULDQuestComponent::NotifyNightRaidSurvived`：基础奖励废铁 8+2×天数/旧世币 5+天数（天数钳 1~20）乘倍率向上取整、单项封顶 999，HUD Toast 报实际发放与倍率 |

「营地内」判定：`IsOwnerInCamp()`——挂载者距最近一座点燃篝火
≤ `CampRadiusCm`（默认 2500cm）内，位置为上次复算缓存，不扫描；
篝火熄灭则营地增益整体失效（与末世设定一致：火是营地的心脏）。

## 一次性升级奖励

| 升至 | 奖励 |
|---|---|
| 2 临时据点 | 木材 Wood ×50、石头 Stone ×30 |
| 3 安稳营地 | 木板 Plank ×40、废铁 Scrap ×20、草药 Herb ×10 |
| 4 繁荣庄园 | 废铁 ×40、净水 CleanWater ×10、食物 Food ×10、旧世币 ×30 |
| 5 曙光要塞 | 废铁 ×80、草药 ×20、净水 ×20、旧世币 ×80 |

发放两阶段（防满包丢失/读档重复领）：

1. `GetLevelRewardItems(Level, OutItems)` 取清单（不标记）；
2. 集成方 `ULDInventoryComponent::GrantItems(OutItems)` 入包——
   装不下的部分进 `PendingOverflow` 溢出队列，**满包不丢失**；
3. `MarkRewardClaimed(Level)` 标记已领并标存档脏（幂等，重复调用
   返回 false）。

建议集成方式：订阅 `OnProsperityLevelUp`（`bFirstTime=true` 时）
自动走完三步 + Toast 提示；掉级后重新升回 `bFirstTime=false`、
无新奖励（已领集合判据）。`GetClaimableRewardLevels()` 供面板
红点/补发（旧档升过级但没领的）。

## 事件

- `OnProsperityLevelUp(NewLevel, LevelName, bFirstTime)`：升级广播
  （含掉级后升回）。Toast/成就集成订阅这个，组件本身不弹窗
  （静默口径同成就系统）。
- `OnProsperityLevelChanged(OldLevel, NewLevel)`：含掉级，HUD 刷新。

## 存档（v17 已集成）

只存历史最高等级+已领奖励标记，评分/当前等级读档实时重算
（防读档刷奖励、拆掉的建筑不靠旧档涨回来）：

```cpp
// ULDSaveGameEx 新增（v16 -> v17，旧档无此字段反序列化保留默认：
// HighestLevel=1/已领为空，天然兼容；迁移注释照 v15->v16 写法）
UPROPERTY() FLDCampProsperitySaveData ProsperityData;
```

`ULDSaveSubsystem` 显式收集/恢复（同成就系统口径，不走
`ILDSystemSerializable` 通用分发防双写）：收集调 `ExportState()`，
恢复调 `ImportState()`（不广播、不重播 Toast、历史最高不回退）。
恢复顺序建议在建造/人口恢复之后（静默复算读到的是读档后真值）；
若顺序在前，30s 定时器也会校准，只是面板首开可能短暂显示旧分。

## 集成清单（已完成项见文末记录；HUD 面板与成就均已接）

1. **挂载**：`ALDPlayerCharacter` 构造 `CreateDefaultSubobject<
   ULDCampProsperityComponent>(TEXT("CampProsperity"))`，头文件加
   成员指针（照 Achievement 的写法）。
2. **存档 v17**：按上节加字段+子系统收集/恢复+迁移注释。
3. **Toast**：HUD 绑 `OnProsperityLevelUp`，
   `ULDToastWidget::ShowToast(FText::Format("营地繁荣度提升：{0}", LevelName))`
   Normal 风格（单槽覆盖可接受，升级低频）；`bFirstTime` 时顺带
   自动发放奖励（见上三步）并在文案里带奖励摘要。
4. **成就（已完成）**：「繁荣庄园」（`ACH_ProsperityManor`，营地
   繁荣度达 4 级解锁，成就总数现 16）已入成就表。接法：成就组件
   `BeginPlay` 自绑同体本组件 `OnProsperityLevelUp` 转
   `NotifyProsperityLevelReached`（与主角发奖励并列订阅，正常游玩
   跨级走 Toast）；读档/开局静默复算不广播升级委托，改由本组件
   `RecalculateNow` 静默分支调成就 `SyncProsperityManor()` 按历史
   最高等级静默补解锁（不弹 Toast、不标脏，成就面板 `RefreshAll`
   再校准兜底）——成就上线前已达 4 级的旧档不漏解锁、读档恢复
   不误弹。不新增存档字段、不升存档版本（解锁状态走既有
   `AchievementData.UnlockedIds`）。未编译/真机未验。
5. **增益注入**：按增益表逐个接（生命/体力回复、游商折扣、作物
   概率、夜袭倍率），接一个验一个；未接的增益不要在 UI 里宣传。
6. **HUD 显示**：营地面板（或主界面左上状态区下方小字）显示
   「繁荣度 Lv.3 安稳营地 · 268/360」+ 明细（`GetBreakdown()`）；
   **不挡战斗按钮（常驻）与物品栏（中间正下方）**，不做常驻大面板，
   建议放进侧边收纳盒的营地页，角标只留等级小字。
   （面板本体已建且 HUD 入口已接，见下「繁荣度 HUD 面板」节。）
7. **面板打开时**调一次 `RecalculateNow()` 刷新（事件+30s 之外
   的即时性），并查 `GetClaimableRewardLevels()` 补发/红点。
   （面板 `RefreshAll()` 已内含复算+待领提示，HUD 打开时调它即可。）

## 繁荣度 HUD 面板（已建、HUD 已接入口）

- 代码：`Source/LastDawn/UI/LDCampProsperityWidget.h/.cpp`
  （`ULDCampProsperityWidget`，C++ UMG 无 WBP 依赖，风格仿成就
  面板：居中 1400×880、根 `SelfHitTestInvisible` 不暂停、灰黄
  低饱和、滚动列表）。**HUD 入口已接**（2027-01-01 集成批）：
  收纳盒「营地」条目（`ELDDrawerEntry::Camp`，10 条目两列 5 行）、
  懒创建 1400×880 居中、`BindToPlayer` 后打开 `RefreshAll()`、
  纳入十面板互斥（`CloseAllPanels`，暂停/死亡自动关）、
  `OnClosed` 收起。打开显隐用 `SelfHitTestInvisible`（同其他
  面板，空白触摸穿透摇杆/视角）。
- 内容：顶部「Lv.N 等级名 · 评分」（历史最高高于当前时标注）；
  距下一级进度条+差值（满级满格）；评分构成 7 项当前分/封顶+
  原始计数（构件件数/种类、防御等级、存活人口、菜地/在种、
  设施、篝火点燃状态、陷阱）；当前增益 4 项实际数值（营地回血
  点/秒、体力恢复倍率、游商买入价倍率/折扣、作物额外产出概率，
  中性值显示「未生效」整行灰显）；是否在营地内一行；待领升级
  奖励仅提示不发放（发放走升级回调两阶段）。构成行封顶值抄自本文公式表（组件未暴露上限
  查询，改公式须同步面板 `kScoreCaps`）。
- 刷新口径（事件驱动、无 Tick）：绑 `OnProsperityLevelChanged`+
  `OnProsperityLevelUp`，收起时不重建、升级双委托连发按等级+
  评分去重。组件无评分变化委托，同级评分涨跌靠打开时
  `RefreshAll()`（内含 `RecalculateNow()`）与面板「刷新」按钮
  手动复算；`NativeConstruct`/`BindToPlayer` 只按缓存重建不
  复算，防 HUD 预创建抢在首次静默复算前广播升级 Toast。
- 集成接口（已按此接线）：`CreateWidget<ULDCampProsperityWidget>`
  后挂 HUD Canvas（1400×880 居中）→ `BindToPlayer(Player)` →
  打开时 `SetVisibility(SelfHitTestInvisible)` + `RefreshAll()`
  → 绑 `OnClosed` 收起（`Collapsed`）并纳入十面板互斥；入口为
  收纳盒「营地」条目（非战斗功能，不占战斗按钮与物品栏位置）。

## 集成记录（2027-01-01 v17）/ 未验项

已接：主角挂 `CampProsperity`+getter；`OnProsperityLevelUp` 在主角
BeginPlay 绑定，处理函数走 HUD Toast（Normal 不弹窗）+
bFirstTime 两阶段自动发放（GetLevelRewardItems→GrantItems 满包进
溢出→MarkRewardClaimed，含漏领补发）；增益注入四项真实生效——
营地内生命回复+体力恢复倍率（`ULDSurvivalComponent` 既有 0.25s
Tick，与感染/餐食连乘，饱食/水分见底不回血）、游商买入价倍率
（`ALDWanderingTrader::GetEffectiveBuyPrice` 结算与交易面板显示
同源，卖出不打折）、作物额外产出概率（主角收获处理掷骰主产出
+1）；存档 v17 `ProsperityData` 显式收集/恢复（旧档 <17 跳过，
恢复在建造/世界之后最后静默复算）。

成就「繁荣庄园」已接（见集成清单第 4 条：自绑升级委托 +
静默复算补解锁，未编译/真机未验）。HUD 繁荣度面板已建
且入口/互斥已接（`ULDCampProsperityWidget`，见上节），主界面
等级角标 2027-01-01 已接（任务追踪正下方纯展示、不挡触摸）。

未验：未编译、无 APK、真机未验。阈值/增益/奖励数值骨架值待真机
手玩校准，预置营地实际得分需进关卡实测后回校阈值。

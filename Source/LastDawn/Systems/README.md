# Systems 玩法系统层

> 状态：**代码未编译验证**（本机无 UE5 工具链/显卡，见工程 README 口径）。
> 首次在装有 UE5.5 的机器上打开时先编译本目录，报错优先看文末「已知风险点」。
> 本目录只新增文件，**未修改任何现有文件**；公众 v58 / 网页版存档与此无关。

## 文件清单

| 文件 | 内容 |
|---|---|
| `LDItemTypes.h/.cpp` | 物品定义（DataTable 行 `FLDItemDef`）、分类/品质、堆叠结构、内置默认物品表 |
| `LDInventoryComponent.h/.cpp` | 背包：格子堆叠、负重、快捷栏绑定/使用、溢出暂存、旧 `TMap` 桥接 |
| `LDCraftingComponent.h/.cpp` | 制作：配方（DataTable）、材料入队即扣、队列、取消返还、工作台门槛 |
| `LDBuildingComponent.h/.cpp` | 建造：构件定义、300cm 网格吸附、支撑 BFS 完整性/坍塌、拆除返还、修理；放置/拆除/倒塌后自动同步 `camp_defense_level` 给剧情组件 |
| `LDQuestComponent.h/.cpp` | 任务：主线/委托、顺序目标追踪、「曙光一日」采集→制作→清剿→回营结算、每日委托池（黎明刷新 3 条采集/击杀/上交，见 Docs/DailyCommissions.md） |
| `LDStoryComponent.h/.cpp` | 剧情挂钩：六章进度、三结局量化判定（`ResolveFinaleEnding` 权威判定）、结局变量写入接口、5 NPC 委托链、碎片收集、计数器 |
| `LDSystemSaveData.h` | 各系统可序列化纯数据结构（含剧情/曙光一日叙事字段） |
| `LDSystemSerializable.h/.cpp` | 系统序列化接口 `ILDSystemSerializable` |
| `LDSaveGameEx.h/.cpp` | 扩展存档（继承 `ULDSaveGame`）、版本号、v1→v3 迁移 |
| `LDSaveSubsystem.h/.cpp` | 存档子系统：多槽位、异步写、标脏合并自动存、统一收集/分发 |

## 设计口径（手机）

- **数据驱动**：物品/配方/构件/任务/章节/结局/NPC链/碎片全部是 DataTable 行结构；
  未配表时回退代码内默认表（骨架可玩），策划填表后自动优先用表。
- **事件代替轮询**：背包/建造/任务/剧情组件不 Tick；制作只在队列非空时 Tick，
  进度事件节流 0.25s。UI 绑各组件的 `On*Changed` 委托刷新。
- **存档异步写**：`AsyncSaveGameToSlot` 后台落盘不卡帧；各系统状态变化只调
  `ULDSaveSubsystem::MarkDirty(GetWorld())`，子系统延迟 5s 合并写自动槽；
  写进行中再标脏合并为一次补写。退出时 `Deinitialize` 同步兜底。
- **物品 Id 沿用现有口径**：`Wood/Stone/Scrap/Fiber/Herb/Food/CleanWater`，
  与 `LDGatherable.ResourceName`、`LDBuildPiece.CostResource`、旧背包键一致。

## 集成点（需要改现有文件的地方，由集成线执行，本目录未动）

1. **玩家挂组件**：`ALDPlayerCharacter` 构造里加 5 个组件
   （Inventory / Crafting / Building / Quest / Story），或在玩家蓝图里添加。
   各组件靠 `GetOwner()->FindComponentByClass<>()` 互相找，不要求挂载顺序。
2. **旧背包转发**：`AddResource/SpendResource/GetResource` 改为转发
   `ULDInventoryComponent::AddItem/RemoveItem/CountItem`；保留旧 `Inventory` TMap
   字段做存档降级兼容（`ExportToLegacyMap` 同步）。采集 `Harvest` 额外调
   采集已接线（2026-12-31）：`ALDGatherable::Harvest` 入包后按实际
   入包增量调 `NotifyGathered(ResourceName, 增量)`，溢出暂存部分不计
   （补发入包不补报，宁可少报不误报）。
3. **建造入口**：放置 UI 调 `ULDBuildingComponent::PlacePiece`（多资源造价+完整性），
   替代旧 `ALDBuildPiece::TryPlace`（单资源）；构件蓝图类填进构件表 `PieceClass`。
   篝火/工作台 Actor 靠近时调 `ULDCraftingComponent::SetNearbyStation("Campfire", true)`。
4. **击杀/回营/到达**：击杀与回营已接线（2026-12-31）。击杀：
   `ALDInfectedCharacter` 绑生存组件 `OnDeath`，仅玩家 30s 内参与过
   伤害才调 `NotifyKilled(类型名)`（Boss 为 `Boss`，其余为种类枚举名，
   无种类组件为 `Common`），一条命只报一次、池复用清参与记录；
   纯 NPC/环境击杀不计。回营：`ALDCampfire` 借已有 1Hz 检查做进出
   状态机，走进 `SafeRadius`（默认 2500cm）调 `NotifyReturnedToCamp()`，
   离开到 +500cm 外才重置，开局/读档/重生传送落点不报。仍待接：
   地点标记调 `NotifyReached(标记)`（含 `ZONE_CAMP` 的 Reach 目标，
   与回营事件是两条路）；夜袭结算调 `NotifyNightRaidSurvived()`。
5. **昼夜跨天**：`ALDDayNightCycle` 天数 +1 时调
   `ULDQuestComponent::StartDawnDay(DayCount)` 开启当日闭环。
6. **存档入口**：`ALDGameMode::SaveGameNow/LoadGameNow` 改调
   `ULDSaveSubsystem::SaveToSlotAsync(0)/LoadFromSlotAsync(0)`（0 号槽名 =
   `LDSettings::SaveSlotName`，旧存档无缝迁移）；切后台调 `SaveAutoSync()`。
   开局调 `ULDQuestComponent::AutoAcceptMainQuests()`。
7. **HUD**：快捷栏读 `GetHotbarStack(i)`、点击调 `SelectHotbar/UseSelectedHotbarItem`；
   任务追踪绑 `OnQuestUpdated` + `OnDawnDayPhaseChanged`；存档槽列表用
   `GetSlotHeader(i)` 显示天数/时长。
8. **DataTable 资产**（编辑器里建，可后补）：物品表行结构 `FLDItemDef`、配方表
   `FLDCraftRecipe`、构件表 `FLDBuildPieceDef`、任务表 `FLDQuestDef`、
   章节/结局/NPC链/碎片表见剧情组件四个表字段。行名即 Id。

## 与 Docs/Story.md 的对应关系

> Story.md 已定稿（长夜事件、六章、5 名 NPC、40 件碎片、三结局、八大区域），
> 本目录内置默认表已按定稿对齐；DataTable 填表后以表为准，行名须用下表 Id。
> 历史说明（已废弃的占位口径，仅存档迁移参考）：章节 `Ch1~Ch6`、结局
> `Ending_A/B/C`、NPC `NPC_01~05`、主线任务 `Main_01_FirstDawn` /
> `Main_02_ClearAround`、计数器 `FragmentsCollected`。工程尚未发布、无真实
> 玩家存档，旧 Id 直接废弃不做映射；开发期本地存档若留有旧 Id，删档重开。

| Story.md 内容 | 代码挂钩（定稿 Id） |
|---|---|
| §1 长夜事件世界观 | 只存进度/计数不存文案；文案走文本表，代码里以 Id 引用 |
| §2 八大区域 | `ZONE_CAMP` 晨光营地 / `ZONE_RUIN` 沉陷街区 / `ZONE_FOREST` 灰杉林 / `ZONE_RIVER` 浊水河滩 / `ZONE_FACTORY` 熔炉工业区 / `ZONE_HOSPITAL` 静默医院 / `ZONE_STATION` 终点车站 / `ZONE_CORE` 尘幕之心；碎片 `RegionId` + `GetRegionFragmentProgress` 按区统计，任务 Reach 目标以区域 Id 为标记（关卡触发器须同名调 `NotifyReached`） |
| §3.1 六章主线 | `CH1` 醒在灰里 / `CH2` 水与林子 / `CH3` 熔炉不熄 / `CH4` 静默病房 / `CH5` 终点站 / `CH6` 最后曙光；`CurrentChapter/CompletedChapters`、`TryAdvanceChapter`（本章主线全完成才推进，并同步计数器 `chapter`）；主线任务 `MAIN_CH1_01/02`、`MAIN_CH2_01`~`MAIN_CH6_01` 以前置链按章解锁，任务定义 `ChapterIndex` 标所属章 |
| §3.2 判定变量 | 计数器键名即变量名，写入方：`chapter`（`TryAdvanceChapter`）、`camp_defense_level`(0~5，建造组件放置/拆除/倒塌后经 `RecalculateCampDefenseLevel` 自动写，口径见下）、`camp_population`（`SetCampPopulation`，下限 0，待 NPC 存活系统调用）、`npc_bond_total`(0~25，委托链推进)、`zones_cleared`(0~7，`MarkZoneCleared` 幂等写，待清剿据点调用；已清剿集合以计数器标志位 `zone_cleared_<ZoneId>` 随存档落盘)、`fragments_found`(0~40，碎片拾取)、`antibody_sample`/`train_repaired`/`signal_sent`（bool 以 0/1 表达，任务完成写入，见「抉择分支」行）、`mother_choice`（`ELDMotherChoice` 编码 0 未选/1 `Leave`/2 `Seal`/3 `Destroy`，终局抉择面板 `UI/LDEndingChoiceWidget` 点击经 `SetMotherChoice` 写入） |
| §3.3 三结局 | 权威判定 `ResolveFinaleEnding(bCampfireFell)`（CH6 终局触发点调，判定后调 `AchieveEnding` 记录多周目并返回结局 Id）：① A「光熄了」任一触发优先（`Leave` 且列车未修 / 篝火陷落 / 人口<=1 且非 `Destroy`）；② `Seal` 且防御>=3 且人口>=3 -> B「光守住了」，不达标降 A；③ `Destroy` 五条全满足（抗体样本+发报+列车+好感>=18+碎片>=28）-> C「光传出去了」，条件不全按人口>=3 落 B 变体、<=2 落 A；④ `Leave` 且列车已修且人口>1 -> B 变体「撤离的守望」（Story.md 未定义此情形，本批口径：成功撤离不算光熄了，但母体未封未毁、营地已放弃，不算 C；防御不参与）。未抉择且无 A 触发返回 `NAME_None` 不达成。`GetEligibleEndings` 仅阈值预判（默认表 B 用 `mother_choice>=2`，`Destroy` 也会被预判进 B），不可当终局结论 |
| §4 5 营地 NPC 委托链 | `NPC_SHEN` 沈伯 / `NPC_TANG` 阿棠 / `NPC_CHUI` 老锤 / `NPC_LIN` 林晚 / `NPC_MAN` 小满，各 5 环 `NPC_<名>_Q1~Q5`（标题与数量按定稿，如木材 x10、废铁 x15、草药 x8）；好感每环 +1、上限 5，同步累入 `npc_bond_total`；任务完成自动 `AdvanceNpcChain`，链完成另写统计计数器 `NpcChainsCompleted` |
| §5 环境叙事碎片 | `FRAG_01~FRAG_40`（电台录音 01~10 / 遗留信件 11~22 / 墙面涂鸦 23~32 / 旧广告牌 33~40），内置默认表按 §5.1 埋点建议落区与解锁章；`CollectFragment` 写计数器 `fragments_found`。Story.md 未逐件编号，编号顺序为本批口径，正式文本/录音稿待撰写 |
| §1.4 夜袭叙事理由 | `FLDDawnDayState.NightRaidReasonId`：`NightRaid_HeatSeeking`（趋温聚集）/ `NightRaid_SporeSurge`（入夜孢子活性回升）/ `NightRaid_DustStorm`（雨夜/尘暴夜），按天轮换；`DawnDayReasonId` 为日常理由、非剧情 Id |
| 抉择分支 | 任务定义 `CounterDeltasOnComplete` 完成时写入 §3.2 变量：`MAIN_CH5_01` 置 `train_repaired`、`NPC_MAN_Q4` 置 `signal_sent`、`NPC_LIN_Q5` 置 `antibody_sample`（血样补齐，§4.4） |

已自动写入的计数器：§3.2 变量中的 `chapter`、`npc_bond_total`、
`fragments_found`、`train_repaired`、`signal_sent`、`antibody_sample`（见上）、
`camp_defense_level`（建造组件放置/拆除/倒塌/读档重建后自动同步）、
`mother_choice`（终局抉择面板点击写入），以及非剧情统计 `InfectedKilled`、
`CampBuiltPieces`（当前构件数，建造组件写）、`DawnDaysSettled`、
`DaysSurvived`、`NightRaidsSurvived`、`NpcChainsCompleted`。
`camp_population` / `zones_cleared` 已有写入接口（`SetCampPopulation` /
`MarkZoneCleared`），尚待 NPC 存活系统与清剿据点建成后调用（见已知缺口）。

`camp_defense_level` 映射口径（`RecalculateCampDefenseLevel`）：防御件按现有
构件类型只认 `Wall` 墙（瞭望台/陷阱尚无构件定义，不编造，新增时在建造组件
`SyncDefenseToStory` 扩展计数）；分数 = 防御件×2 + min(非防御件, 防御件)
（支撑件只作陪衬、计数封顶，防刷家具涨防御，没墙恒 0 级）；阈值
6/14/26/40/56 -> 1/2/3/4/5 级（如 9 墙+9 地基=27 分达 3 级，纯墙 13 面达
3 级、28 面达 5 级）。同 Actor 无剧情组件时建造同步跳过、不报错。

### 剧情对齐的已知缺口（Story.md 已定、代码尚未实现或只能代理）

- **终局流程已接线（C++ 闭环，未编译/未真机验）**：CH6 触发点
  `World/ALDFinaleTrigger` 已建，关卡生成脚本 `create_main_level.py` 摆放
  ×1 并接篝火 `FinaleTrigger` 引用（陷落调 `SetCampfireFell`）；玩家进区
  -> 建抉择面板 `BindStoryComponent` + `Show` -> `OnChoiceMade` ->
  `ResolveFinaleEnding(bCampfireFell)` -> 立即异步写自动槽落盘结局标记 ->
  轻量字幕过场 `UI/ULDEndingCutsceneWidget`（全屏黑幕逐行字幕、触屏
  「跳过」按钮+任意键可跳过、仅播放期 20Hz 定时器无 Tick；文案按
  结局 A/B/C 及 B 封印/带伤/撤离变体取 Story.md §3.3「演出」定稿，
  未写演出的变体只用克制过渡句并在代码标注；暂停/死亡界面中不起播、
  直接结算兜底）-> 播完/跳过切结局结算页（标题取
  `FLDEndingDef.Title` + 收束文案，点「继续」移除控件）；判定完成即
  广播 `OnFinaleEndingResolved`（在字幕过场开始时，不等播完）。防重复：
  面板/过场/结算页打开期间不重弹、已达成结局（含读档）不弹、判定后
  关碰撞；已选抉择但结局未达成（中间档）不重弹面板、直接判定并走
  过场+结算页。剩余缺口：完整 3D 过场演出（镜头/角色演出/回标题）
  未做，蓝图可监听 `OnFinaleEndingResolved` 接（接管时把抉择面板
  `bPlayCutsceneBeforeResult` 关掉防与字幕叠播）；`RequiredChapter`
  默认 0（章节推进尚无调用方，见下条），正式关卡
  章节线接通后设 6。`FLDEndingDef`/`GetEligibleEndings` 只作预判。
- **写入接口已备、调用方未建的 §3.2 变量**：`camp_population`
  （`SetCampPopulation` 已备，NPC 存活/死亡系统未建，尚无人调用）、
  `zones_cleared`（`MarkZoneCleared` 幂等写入已备，区域清剿据点未建，
  尚无人调用）；`antibody_sample` 的 CH4 抉择（带走样本 vs 销毁原株）
  未编码，目前只有林晚 Q5 血样一条置位路径。
- **任务目标代理**：木矛暂以 `WoodenClub`、滤芯/土枪/深井零件暂以 `Scrap`、
  抑制剂暂以 `Bandage`、篱笆暂以 `Plank`、隔离棚暂以 `Foundation`、工坊
  最高级暂以 `Workbench` 计；沈伯 Q5 的防御等级条件、小满 Q3 的录音碎片
  数、阿棠 Q4 的「好感 +1 全员」无对应目标类型/编码，暂以到达营地/制作
  代理或未编码。`train_repaired` 的零件数 Story.md 未给数值，暂定废铁 x20
  且未校验建造等级。
- **章节拦截未强制**：任务 `ChapterIndex` 目前只是标注，`AcceptQuest` 不按
  章节拦截，解锁靠前置任务链；NPC 委托的章节归属为按区域解锁推定
  （Story.md 未逐环给章节）。
- **碎片埋点推定**：断桥桥面涂鸦暂归 `ZONE_RIVER`、高速路牌暂归
  `ZONE_RUIN`（§5.1 未注明所属区）；各区碎片总数为营地 5 / 沉陷街区 7 /
  灰杉林 5 / 浊水河滩 5 / 工业区 5 / 医院 5 / 车站 5 / 尘幕之心 3。

## 存档版本与槽位

- 版本：v1 旧 `ULDSaveGame`（TMap 背包）→ v2 格子背包 → v3 制作/建造/任务/剧情。
  `ULDSaveGameEx::MigrateIfNeeded` 单向迁移；旧字段 `Inventory` 每次写档同步汇总，
  回退旧构建仍能读到资源数。
- 槽位：0=`LastDawnUE5_Save01`（现有口径）、1/2 手动槽、另有 `LastDawnUE5_AutoSave`。
  全部与网页版 `lastdawn_dev60__`、公众 v58 隔离。
- 新增系统接入存档：组件实现 `ILDSystemSerializable` 并在 `ULDSaveGameEx`
  加一块结构，子系统自动收集/分发，无需改子系统。

## 已知风险点（未编译验证，首次编译重点看）

1. `Cast<ILDSystemSerializable>(Comp)` 对 UInterface 的转换需组件类在反射中
   声明实现该接口（已用多重继承声明，理论成立）；若不成立，改用
   `Comp->Implements<ULDSystemSerializable>()` + `Cast` 组合或显式组件列表。
2. `FAsyncSaveGameToSlotDelegate/FAsyncLoadGameFromSlotDelegate` 签名按 UE5.5
   `GameplayStatics.h` 写的（SlotName, UserIndex, bSuccess/USaveGame*）。
3. 结构体里 `TMap<FName,int32>` 进 DataTable 行（章节/结局/任务计数器字段）：
   UE 支持，但编辑器填表体验一般；若出问题改成 `TArray<FLDItemAmount>` 式数组。
4. `ULDInventoryComponent::GetSlots` 等返回 const 引用给 BlueprintPure：
   UHT 可能要求返回值类型可蓝图化，`TArray<FLDItemStack>` 已是 BlueprintType，
   const 引用返回在蓝图侧会拷贝，C++ 侧正常。
5. 默认表用 `static const TMap` + lambda 初始化，含 `FText`，在模块加载期
   构造；若启动期有本地化时序问题，改成函数内首次调用构造（现已是函数内 static）。

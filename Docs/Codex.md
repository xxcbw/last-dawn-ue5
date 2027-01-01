# 图鉴/收集日志（Codex）

> 状态：已集成（2027-01-01 集成批）：主角构造挂组件、收纳盒「图鉴」入口开面板（十面板互斥）、解锁 Toast、击杀感染者/Boss/动物、伙伴犬收服、开局营地与八区到达触发解锁，存档升 v22（`CodexData`，旧档 <v22 跳过恢复）。物品解锁统一挂背包 `OnItemAdded`（采集/制作/拾取/购买/奖励/溢出补发等一切真正入包路径全覆盖，不散改各入包点）；读档恢复的已收服伙伴犬走 `SyncCompanionDogAdopted` 静默补解锁（不弹 Toast，读档完成回调 + 绑犬时校准）。**仍未编译验证**（本机无 UE5 工具链，代码按 UE5.5 API 编写）。
> 手机口径：纯事件驱动、无 Tick、无轮询；默认均衡档零负载（仅解锁待播期间一个一次性合并定时器）；解锁静默走 Toast，不弹窗。
> 播报时机（2027-01-01 补）：解锁先落状态，`OnEntryUnlocked` 播报进待播队列延迟 0.8 秒合并广播，不在读档瞬间/制作完成同帧叠弹；读档时制作补发先于图鉴恢复入包触发的解锁由 `ImportState` 对账（已在存档内取消播报防误弹、真补发保留延后播报防丢、回档泄漏丢弃）。挂起/恢复已接读档与面板（见「集成状态」2/3）：读档全程挂起、非图鉴面板/收纳盒展开/流程层打开期间 HUD 持一次挂起，全部关闭后 End 由组件 0.8 秒合并播出，图鉴面板本身打开不挂起。

## 文件

| 文件 | 内容 |
|---|---|
| `Source/LastDawn/Systems/LDCodexComponent.h/.cpp` | `ULDCodexComponent`（UActorComponent）：四分类条目默认表、解锁/查询、委托、存档 Export/Import |
| `Source/LastDawn/UI/LDCodexWidget.h/.cpp` | `ULDCodexWidget`（UUserWidget，纯 C++ 建控件，仿成就列表面板）：分类页签、条目列表、完成度 |

（初版批未改已有文件；集成批已挂主角/存档/HUD，见下「集成状态」。）

## 条目表（28 条，代码内默认表）

名称与 `SourceId` 全部对齐现有内容，不编造：感染者取 `ELDInfectedSpecies`（`Combat/LDCombatTypes.h`）+ 首领级感染者（`ALDBossCharacter` 兜底名）；动物取 `ELDWildlifeSpecies`（`World/LDWildlifeAnimal.h`）+ 伙伴犬；物品 `SourceId` 为 `LDItemTypes` 内置默认表真实 Id；地点为 `Docs/Story.md` §2 八大区域 `ZONE_` Id。

- **感染者（6）**：普通感染者 `Common`、疾跑者 `Runner`、坦克 `Tank`、喷吐者 `Spitter`、夜行者 `NightStalker`、首领级感染者 `Boss`
- **动物（6）**：野兔 `Rabbit`、野鸡 `Chicken`、鹿 `Deer`、山羊 `Goat`、野猪 `Boar`、伙伴犬 `CompanionDog`
- **物品（8）**：木材 `Wood`、草药 `Herb`、绷带 `Bandage`、抗感染药剂 `AntiInfectionSerum`、石斧 `StoneAxe`、生肉 `RawMeat`、汽油桶 `GasCan`、旧世币 `OldCoin`
- **地点（8）**：晨光营地 `ZONE_CAMP`、沉陷街区 `ZONE_RUIN`、灰杉林 `ZONE_FOREST`、浊水河滩 `ZONE_RIVER`、熔炉工业区 `ZONE_FACTORY`、静默医院 `ZONE_HOSPITAL`、终点车站 `ZONE_STATION`、尘幕之心 `ZONE_CORE`

条目 Id 为 `CODEX_` 前缀（如 `CODEX_Infected_Runner`），存档按此落盘、勿改名；新增条目只往默认表加一条，不升存档版本（旧档无此 Id 即默认未解锁）。描述一句话、不写数值（数值以各系统档案为准，图鉴不做第二数据源）。

## 组件接口

- `UnlockEntry(EntryId) -> bool`：首次解锁立即记录集合、标存档脏，`OnEntryUnlocked(EntryId, Category, Title, Description)` 播报进待播队列、0.8 秒合并延迟后广播（同帧连环解锁合并一批、制作完成状态行先出不同帧叠弹、开局营地不因 HUD 未绑委托错过；世界暂停/死亡界面时定时器冻结、恢复后才播）；未知 Id / 重复解锁返回 `false`，不广播（幂等）。
- `Begin/EndUnlockAnnouncementSuspension()` / `FlushPendingAnnouncements()` / `GetPendingAnnouncementCount()`：播报挂起（计数式配对，解锁照常落状态只压播报，恢复到零补标脏并排合并延迟播出）/ 立即播出待播（挂起中无操作，HUD 绑好委托后可调）/ 待播条数。
- `UnlockBySource(Category, SourceId) -> bool`：集成层主入口，按分类+来源 Id 映射；未收录来源静默返回 `false`，可对每次采集/入包无脑调用。
- `IsUnlocked / GetUnlockedCount / GetTotalCount / GetUnlockedCountByCategory / GetTotalCountByCategory / GetEntryIdsByCategory`（已按 `SortOrder` 排序）/ `FindDef`：只读查询，完成度 x/y 按定义表动态统计。
- `ExportState() / ImportState(Data)`：存档收集/恢复；Import 只认已知 Id 并去重，不直接广播（读档不重播 Toast）。待播队列对账：读档顺序是背包/制作先恢复、图鉴后恢复，制作 `PendingOutput` 补发与旧档背包导入的 `AddItem` 会先于图鉴恢复触发解锁——待播条目已在存档集合内取消播报（防误弹首次解锁）；不在存档内但挂起期间解锁、或物品类且读档后背包确实持有，保留解锁并延后播报（真补发不丢，保留时标脏）；其余待播随存档回滚丢弃（防跨档泄漏）。
- `SyncCompanionDogAdopted(bool)`：伙伴犬静默补解锁（口径同成就同名函数）：只补集合，不广播（不弹 Toast）、不标脏，未收服不撤销，幂等。

## 存档结构体

```cpp
struct FLDCodexSaveData
{
    TArray<FName> UnlockedIds; // 已解锁条目 Id（CODEX_ 前缀，顺序为解锁先后）
    int32 SaveVersion = 1;     // 结构版本，预留演进
};
```

集成层升一版存档时：`ULDSaveGameEx` 加 `FLDCodexSaveData` 字段，`ULDSaveSubsystem` 显式 `ExportState` 收集 / `ImportState` 恢复（与成就 v12 同口径，不走 `ILDSystemSerializable` 通用分发防双写）；旧档无此字段默认空集合兼容。

## 面板

`ULDCodexWidget`：居中 1400×880（HUD 落位，与成就/任务/背包同规格），根 `SelfHitTestInvisible` 不暂停游戏、不压战斗区与物品栏。四分类页签（文案带各分类 x/y，选中锈橙底）；未解锁条目显示「???」灰显、不剧透名称描述，已解锁显示「✓ 名称」+一句话描述、暖色行底；顶部「完成度 x/y」。绑 `OnEntryUnlocked` 事件刷新，面板收起时不重建，HUD 打开时调 `RefreshAll()`。`BindToPlayer(ALDPlayerCharacter*)` 内部 `FindComponentByClass<ULDCodexComponent>`，主角挂上组件即通；关闭走 `OnClosed` 委托由 HUD 收起。

## 集成状态（已接）

1. **挂组件**：`ALDPlayerCharacter` 构造里 `CreateDefaultSubobject<ULDCodexComponent>`（与成就并列，只挂玩家）。
2. **Toast**：HUD 在绑成就解锁同处绑 `OnEntryUnlocked`，回调 `ULDToastWidget::ShowToast("图鉴解锁：{标题}", Normal)`（Toast 本身已是排队式、Normal 不覆盖，图鉴播报另有 0.8 秒合并延迟）。`BindCodexComponent` 绑好后先按当前面板状态对账挂起、再调 `FlushPendingAnnouncements()` 让早期解锁在 HUD 就绪当刻播出（挂起中 Flush 无操作）。**面板挂起已接（2027-01-01）**：HUD `SyncCodexAnnouncementSuspension()` 期望状态对账（幂等，HUD 只持 0/1 次，与读档挂起计数叠加互不吃 End）——任一非图鉴面板（设置/制作建造/背包/任务/地图/电台/成就/营地/技能/快速旅行/储物箱/交易）打开、收纳盒展开或流程层（主菜单/暂停/死亡）打开时持一次 `BeginUnlockAnnouncementSuspension()`，全部关闭后配对 `End...` 一次，待播解锁由组件 End 后排 0.8 秒合并播出（HUD 不另调 Flush 防重复播）；图鉴面板本身打开不挂起（与收纳盒同开时也不计收纳盒），面板内刷新与 Toast 不延迟。调用点：各 `SetXOpen`/`OpenX` 末尾、`CloseAllPanels`、收纳盒展开/收起事件、流程层打开（构造主菜单/暂停/死亡）、`Bind/UnbindCodexComponent`；流程层内部关闭（继续/恢复/重生）无关闭委托，借既有 10Hz `PollDirtyState` 兜底对账（无新增 Tick）。互斥切换的 End→Begin 同调用栈完成，End 排的合并定时器被 Begin 清掉不误播。HUD 销毁/换绑/新游戏走 `UnbindCodexComponent` 对旧组件配对 End，挂起计数不泄漏到下一局；组件先销毁时弱指针失效只清标记。
3. **解锁触发**（既有事件点旁并列加一行）：
   - 感染者击杀：`ALDInfectedCharacter` 死亡处（现调 Quest/Achievement `NotifyKilled` 同处）按 `ULDInfectedSpeciesComponent::GetSpecies()` 映射 `Common/Runner/Tank/Spitter/NightStalker` 调 `UnlockBySource(Infected, ...)`。注意现有 `NotifyKilled` 传的 `GetQuestTypeName()` 未必等于物种名，勿直接映射，先核对。Boss 在 `ALDBossCharacter::OnBossDefeated` 回调调 `UnlockBySource(Infected, "Boss")`。
   - 动物击杀：`ALDWildlifeAnimal::OnWildlifeDied` 回调（现行接线在 `ALDSpawnDirector`）按 `Species` 映射 `Rabbit/Chicken/Deer/Goat/Boar` 调 `UnlockBySource(Animal, ...)`，只认击杀者为玩家；伙伴犬收服在主角 `HandleDogAdopted` 调 `UnlockBySource(Animal, "CompanionDog")`，读档恢复的已收服犬由主角读档完成回调 `HandleLoadFinishedForCodex`（全部 ImportState 之后扫犬）+ `BindCompanionDogDelegates` 绑犬校准走 `SyncCompanionDogAdopted` 静默补解锁，不弹 Toast。
   - 物品入包：统一挂背包 `ULDInventoryComponent::OnItemAdded`（主角 BeginPlay 绑 `HandleItemAddedForCodex`，真正入包 Delta>0 才广播）：采集/制作（`LDCraftingComponent::CompleteHead` 产物入包）/拾取（掉落物 `AddItem`/`AddItemWithDurability`）/购买与卖出得币（游商 `AddItem`）/奖励 `GrantItems`/溢出补发/储物箱取出/遗物包回收等全经 `AddItem` 广播该事件，一处接线全覆盖；采集点原散接的解锁已撤（统一事件覆盖）。背包 `ImportState` 读档恢复不广播该事件，不误弹 Toast；装不下进溢出暂存时不解锁，补发真正入包时解锁。读档时制作 `PendingOutput` 补发/旧档背包导入的入包发生在图鉴 `ImportState` 之前，靠延迟播报+对账防误弹/防丢（见「组件接口」）；`ULDSaveSubsystem::ApplyLoadedState` 入口 `BeginUnlockAnnouncementSuspension()`、出口配对 `End...` 已接，读档全程解锁（含非物品类）延到读档完成后播报且保留条目补标脏落盘；与 HUD 面板挂起计数叠加，须两者都 End 后才播。
   - 到达地点：首次进入区域处（区域流式加载完成/区域触发器/剧情区域解锁判定处）`UnlockBySource(Location, ZoneId)`；开局在营地，BeginPlay 后补 `ZONE_CAMP`。
4. **存档升版**：见上「存档结构体」。
5. **收纳盒入口**：`ELDDrawerEntry` 尾部追加 `Codex`，HUD 懒创建 `ULDCodexWidget` 并纳入面板互斥（`CloseAllPanels`）。

## 未验证

未编译（本机无 UE5）、Toast 文案/时长、0.8 秒播报延迟手感与面板真机触摸未验；读档/面板挂起已接线但真机播报时机（面板开关/暂停恢复/死亡重生后 Toast 出现时刻、收纳盒展开期间解锁延后）未验；条目描述为骨架文案，可随世界观批次润色。

# 食物腐败系统（Food Spoilage）

对标《明日之后》食物新鲜度，只借玩法、数值文案原创：易腐食物按游戏时长掉新鲜度，生食快、熟食中、餐食偏快、食料极慢、净水不腐；吃不新鲜/腐败食物饱食打折且概率触发感染累积，储物箱内阴凉减速。

- 代码：`Source/LastDawn/Systems/LDFoodSpoilageComponent.h/.cpp`（`ULDFoodSpoilageComponent`，只挂主角）
- 物品：分类表 Id 全部对齐 `LDItemTypes` 内置默认表；干粮类已有肉干/鱼干（晾晒架产出，速率 0.1/游戏小时、非生食）；罐头类仍无，新增时在分类表加一行速率 0（不腐）即可
- 状态：**已集成**（2027-01-01 集成批，平行数组方案：主角挂组件+昼夜注入、食用结算、背包/箱子同档合并与整理分档、互转 diff 加权交接、箱子三类生成点统一登记+销毁注销、感染来源 `SpoiledFood`、背包格「不新鲜/腐败」小字+详情行、存档 v27 新鲜度数组且 <v27 跳过、读档 `NotifyLoaded`）；**未编译验证**，数值骨架值待真机手玩调。快捷栏/储物面板两栏已补同口径标色（2027-01-01：快捷格左下小字、储物面板格底小字，均绑档位委托事件驱动）

## 手机架构口径

- 无常驻 Tick：低频定时器默认 25s 真实时间一拍（默认昼夜 `DayLengthSeconds=1200` 时恰为游戏内 30 分钟），仅当背包或已登记储物箱存在新鲜度 >0 的易腐食物时运行，无易腐物自动停表零轮询（与感染/餐食增益组件同口径）。
- 每拍读 `ALDDayNightCycle` 的 `DayCount/TimeOfDay` 与上拍锚点作差，按实际流逝游戏小时结算：改昼夜时长、睡眠 `SkipToDawn` 跳过的整夜都自动计入，不假设固定换算。关卡无昼夜 Actor 时只对账不结算、不崩（或集成层 `SetDayNightCycle` 注入）。
- 静默结算：不弹窗、不播音；仅档位跨越广播 `OnFreshnessBandChanged` 供背包/储物 UI 标色，数值滑动不广播。存档标脏同理仅档位跨越时（防每拍触发自动存；下一次任意标脏的自动存带上最新新鲜度）。
- 离线/读档不补算：只按游戏时钟流逝结算，真实离线时长不计（关游戏不烂食物）；单拍补算封顶 12 游戏小时（覆盖整夜睡眠约 11 小时），时钟倒退不结算；读档后集成层调 `NotifyLoaded()` 重置锚点，首拍只记锚点。**读档不会把食物一次烂光。**

## 新鲜度存哪（与耐久字段的关系）

**不复用 `FLDItemStack::Durability`**：耐久是带耐久单件（护甲）语义——`>=0` 独占一格恒 1 件、`AddItem` 永不并入、`0` = 已损坏拒绝入包；食物是可堆叠消耗品，复用会让一格烤肉被当护甲独占、堆叠合并全乱，且「新鲜度 0」会被读成「已损坏」。

本组件先用**平行数组**自洽落地（不改现有文件）：与背包格/箱格同下标的新鲜度数组，`-1` = 空格/非易腐/未追踪。`BeginPlay` 绑背包 `OnInventoryChanged`、`RegisterChest` 绑箱子 `OnChestContentsChanged`，每次变化按格子快照（ItemId+Count）对账：换 Id/新物落格按新鲜 100；同 Id 件数增加按「新增件 100」加权平均；件数减少/不变新鲜度保留。

**推荐终态**（主线集成时做，一处字段全通）：给 `FLDItemStack` 加平行字段

```cpp
UPROPERTY(BlueprintReadOnly) float Freshness = -1.f; // -1=无新鲜度概念（非易腐/旧档），0~100 易腐食物
bool HasFreshness() const { return Freshness >= 0.f; }
// Clear() 里同步 Freshness = -1.f;
```

届时背包/储物箱/互转/丢弃掉落/死亡遗物包/存档自动携带新鲜度，本组件平行数组与对账逻辑可删，只留分类表、结算与食用修正，结算改为直接遍历格子字段。平行数组期的已知局限（终态自动消除）：同 Id 不同新鲜度两堆互转/整理合并时对账看不出来源、按加权/新物近似；丢弃到地面再拾回、死亡遗物包取回按新物 100（腐败食物可被「洗白」），集成层用 `SetSlotFreshness` 交接可堵互转一处，掉落/遗物包需终态字段才彻底。

## 易腐分类表（速率：新鲜度/游戏小时）

新鲜度 100 起步，分档：**新鲜 ≥60 / 不新鲜 25~60 / 腐败 <25**。下表时长为背包内（速率 ×1）；储物箱内 ×0.5，保鲜时长翻倍。

| ItemId | 物品 | 速率 | 不新鲜起 | 腐败起 | 烂到 0 | 备注 |
| --- | --- | ---: | ---: | ---: | ---: | --- |
| `RawFish` | 生鱼 | 4.5 | ~8.9h | ~16.7h | ~22.2h | 生食，比生肉更易坏 |
| `RawMeat` | 生肉 | 4.0 | 10h | ~18.8h | 25h | 生食 |
| `SheepMilk` | 羊奶 | 3.0 | ~13.3h | 25h | ~33.3h | |
| `Egg` | 鸡蛋 | 2.5 | 16h | 30h | 40h | |
| `HeartyStew` | 营地炖肉 | 1.8 | ~22.2h | ~41.7h | ~55.6h | 餐食（带汤水偏快） |
| `FishSoup` | 鱼汤 | 1.8 | ~22.2h | ~41.7h | ~55.6h | 餐食 |
| `CookedFood` | 烤食 | 1.5 | ~26.7h | 50h | ~66.7h | 熟食 |
| `CookedFish` | 烤鱼 | 1.5 | ~26.7h | 50h | ~66.7h | 熟食 |
| `RoastedEgg` | 烤蛋 | 1.5 | ~26.7h | 50h | ~66.7h | 熟食（蛋奶烹饪批，篝火烤鸡蛋） |
| `HerbTea` | 草药茶 | 1.0 | 40h | 75h | 100h | 煮好的茶放久也馊 |
| `Food` | 食料 | 0.5 | 80h | 150h | 200h | 耐储口粮，极慢 |
| `DriedMeat` | 肉干 | 0.1 | ~400h | ~750h | ~1000h | 干粮档上限，非生食（晾晒架） |
| `DriedFish` | 鱼干 | 0.1 | ~400h | ~750h | ~1000h | 同肉干口径，非生食（晾晒架） |
| `CleanWater` | 净水 | 0 | — | — | — | 不腐（登记备查） |

未登记的消耗品（绷带/抗感染药/抗辐射片）与原材料（草药/浑水/种子等）一律不腐。将来加罐头：在 `DefaultTable()` 加一行速率 0 即可，无需改逻辑（干粮档 0.05~0.1 已有肉干/鱼干取上限 0.1）。

## 食用惩罚

| 档位 | 饱食倍率 | 感染概率 | 感染增量 |
| --- | ---: | ---: | ---: |
| 新鲜 / 不腐 | ×1.0 | — | 0 |
| 不新鲜 | ×0.75 | 15% | +6（约一次浑水） |
| 腐败 | ×0.4 | 70% | +14（约半程进轻度） |

生食基础感染不变：`RawMeat/RawFish` 既有 `ULDInfectionComponent::EatRawFood()`（+5）照常调用，本系统增量是腐败额外量——腐败生肉总增量 = 5 + 大概率 14。倍率建议同乘物品表 `RestoreHealth`（腐败餐食回血同样打折），不乘 `RestoreWater`（净水恒 ×1）。

## 合并规则

同 Id **不同新鲜度档不合并**（`CanMergeStacks`：同档可合并、合并值按件数加权平均 `MergedFreshness`；非易腐恒可合并；未追踪 -1 按新鲜档）。按档而非精确值判：每次采集时刻不同、精确值永不相等，按精确值判会让 40 格背包被同种食物碎片占满——与带耐久「不同耐久不合并」同精神、不同粒度。注意：当前背包/箱子 `AddItem` 还不查新鲜度，集成前同 Id 新旧食物仍会并入同一堆、对账按加权平均近似（新鲜堆被旧堆拉低但不跨档污染到腐败，除非旧堆占比极高）；集成后跨档自动分堆。

## 接口清单

分类查询（静态，不依赖实例）：`IsPerishable / IsRawFood / GetDecayPerGameHour / FindSpoilageDef / DefaultTable`；档位：`BandForFreshness / GetBandDisplayName`。

背包格：`GetSlotFreshness / GetSlotBand / SetSlotFreshness`（精确交接，物品落格后调）。
储物箱：`RegisterChest / UnregisterChest / GetChestSlotFreshness / SetChestSlotFreshness`。
合并：`CanMergeStacks / MergedFreshness`。
食用：`ResolveEating(ItemId, Freshness) / ResolveEatingInSlot(SlotIndex)` 返回 `FLDEatSpoilageResult{Band, Freshness, RestoreMultiplier, InfectionGain, bInfectionTriggered}`（内部掷骰，每吃一件调一次、不要预掷缓存）；`ApplyEatingInfection(Infection, Result)` 代加感染（来源暂借 `ELDInfectionSource::Environment`）。
结算：`AdvanceSpoilage(GameHours)` 手动推进（内部同步时钟锚点防定时器重复结算）；`NotifyLoaded()` 读档重置；`SetDayNightCycle(Cycle)` 可选注入。
存档数组：`ExportBackpackFreshness / ImportBackpackFreshness / ExportChestFreshness / ImportChestFreshness`（箱子按 `ChestId` 对号，结构 `FLDChestFreshnessSaveData` 在本组件头文件）。
委托：`OnFreshnessBandChanged(Container, SlotIndex, ItemId, OldBand, NewBand)`，`Container` 空 = 背包、非空 = 储物箱；仅档位跨越广播。

## 储物箱缺口与最小改法

箱格同为 `FLDItemStack`、同样没有新鲜度字段，且箱子本身无定时器（纯事件驱动）。本组件的覆盖方式：集成层登记箱子后，箱内食物由本组件平行数组追踪、按 ×0.5 结算；**未登记的箱子不结算**（食物在未登记箱里不腐，是集成漏登记时的静默缺口，集成时应在箱子 `BeginPlay` 或主角附近箱子发现处统一登记，不要只在开箱时登记——只开箱登记等于不开箱不腐、可囤烂肉）。登记当刻箱内食物按新鲜对账（此前放了多久无从追溯），有存档新鲜度时登记后调 `ImportChestFreshness` 覆盖。

最小改法二选一：(a) 平行数组期：主线在箱子生成/读档重生处统一 `RegisterChest`（一处调用）；(b) 终态：`FLDItemStack` 加 `Freshness` 字段后箱子自动携带，只需结算遍历全图箱子（或维持登记表只作遍历索引）。

## 存档（v27 已落地：平行数组方案）

存档已升 **v27**，本批采用平行数组方案（`BackpackFreshnessData`/`ChestFreshnessData`，字段名以 Data 结尾供审计捕获，显式收集/恢复、<v27 整段跳过不清活新鲜度）；终态字段方案保留为后续选项：

- **终态（推荐）**：`FLDItemStack` 加 `Freshness` 字段（见上）。背包 `InventoryData.Slots`、溢出暂存、储物箱 `WorldData.StorageChests[].Slots`、死亡遗物包全部自动落盘，无新增存档结构。版本守卫：旧档（≤v26）反序列化 `Freshness` 默认 -1 = 未追踪，读档对账按新鲜 100 处理（旧档食物不烂）；`MigrateIfNeeded` 加 v26→v27 注释即可，无数据变换。注意回退旧构建读新档：旧构建忽略未知字段、食物按无新鲜度处理，与既有降级兼容口径一致。
- **平行数组期**：`ULDSaveGameEx` 加 `TArray<float> BackpackFreshness;` 与 `TArray<FLDChestFreshnessSaveData> ChestFreshness;`，收集/分发调本组件 Export/Import；守卫同上（旧档空数组 → Import 保留对账新鲜值）。做终态字段后删此二字段。

两种口径共同守卫：读档分发完成后调 `NotifyLoaded()`（锚点重置、离线不补算）；导入时非易腐格强制 -1、数值钳 0~100（Import 内部已做）。

## 集成点（2027-01-01 集成批已逐条落地；第 8 条背包/快捷栏/储物面板均已标色；第 9 条可选玩法已接，见下）

1. **挂组件**：主角 `ALDPlayerCharacter` 构造里 `CreateDefaultSubobject<ULDFoodSpoilageComponent>`，与生存/背包/装备/感染并列，只挂玩家。
2. **食用注入**：`ULDInventoryComponent::UseItemInSlot` 扣格前查拥有者的腐败组件 `ResolveEatingInSlot(SlotIndex)`；结算时 `RestoreFood`（建议含 `RestoreHealth`）乘 `RestoreMultiplier`，`InfectionGain>0` 时 `ApplyEatingInfection`；生食既有 `EatRawFood()` 不动、叠加。快捷栏食用走同一函数自动覆盖。餐食增益 `NotifyItemConsumed` 是否因腐败打折由集成决定（建议腐败档不触发增益、不新鲜照常）。
3. **合并改造**：背包 `AddItem/CapacityFor` 与箱子 `AddToSlots/CapacityFor` 的「填已有堆叠」条件加 `CanMergeStacks` 判定（入包件新鲜度来源：采集/制作/拾取默认 100，互转/掉落拾回传来源格新鲜度）；`SortInventory` 合并同理按档分堆。平行数组期入包件新鲜度需调用方传入或落格后 `SetSlotFreshness` 修正，终态字段期直接读格子字段。
4. **互转交接**：`ALDStorageChest::TransferToChest/TransferToBackpack` 成功后，把来源格新鲜度 `SetChestSlotFreshness/SetSlotFreshness` 写到目标落格（整格转精确、部分转同值复制到目标堆），防腐败食物经箱子洗白。终态字段期此步自动（字段随格走），仅需合并判定。
5. **箱子登记**：箱子生成/读档重生处统一 `RegisterChest`（见缺口节，不要只开箱登记）；箱子销毁可不注销（结算时自动清理失效登记），拆除返还走既有流程后新鲜度按对账近似、终态字段期精确。
6. **存档 v27**：按上节二选一落地 + 读档后 `NotifyLoaded()`。
7. **感染来源**：给 `ELDInfectionSource` 尾部追加 `SpoiledFood`（吃坏肚子），`ApplyEatingInfection` 改走专属来源，HUD/日志可区分。
8. **UI 标色**：背包格/快捷栏/储物面板绑 `OnFreshnessBandChanged` + 打开时查 `GetSlotBand/GetChestSlotFreshness` 初始化：实际落地口径为小字标色（背包格先行、快捷栏/储物面板跟随同一套）：不新鲜病黄「不新鲜」、腐败锈橙「腐败」，新鲜/非易腐/无新鲜度数据不标色；详情文案用 `GetBandDisplayName`。静默口径：不弹窗、不播音。
9. **可选玩法接线**（2027-01-01 已接，三处共用 `GetSlotBand` 一套档位判据，未升存档版本、无新增常驻 Tick；数值均为骨架值待真机手玩调）：
   - **捕兽陷阱诱饵**（`ALDSnareTrap`）：诱饵选项扩为纤维 x2/食料 x1/生肉 x1/生鱼 x1（既有优先序不变、肉类排后防误吃鲜肉）；腐败档诱饵捕获率 **+0.15**、不新鲜档 **+0.07**、新鲜/非易腐零加成（鲜肉原口径不变），总概率钳 0.90（`SpoiledBaitCaptureBonus/StaleBaitCaptureBonus/CaptureChanceCap` 可调；`GetCaptureChance` 含加成，判定与 HUD 预判同源；武装提示明说加成、腐败饵团灰绿染色）。扣物仍在建造组件（按 `BaitOptions` 序 `RemoveItem`），陷阱 `Interact` 广播前按同一扣物路径只读预判将被扣格的档位暂存、`TryPlaceBait` 对号采用（对不上号无加成、不假给）；新增推荐口 `TryPlaceBaitWithBand(ItemId, Band)` 供集成方扣物前自查档位直调。诱饵档入陷阱存档结构尾部字段 `BaitFreshnessBand`（`StructVersion` 1->2，存档总版本不变，旧数据默认无加成），读档不丢加成。**主线集成已接（2027-01-01 本批）**：建造组件 `HandleSnareBaitRequested` 先扫背包格优先扣腐败档、次不新鲜档的单件诱饵（逐格查档、`TakeOneFromSlot` 精准扣、连档回调 `TryPlaceBaitWithBand`，失败退回），无此类诱饵再走 `BaitOptions` 原顺序；陷阱内预判保留兜底。
   - **伙伴犬喂食接受度**（`ALDCompanionDog`）：选食按食物优先序（生肉>生鱼>食料>烤鱼>烤食）×档位逐格挑，同种先新鲜/不腐次不新鲜、**腐败档一律拒食**——只有腐败食物时不扣物、不收服、不复起，`OnDogMessage` 分因提示换新鲜食物并指去处（陷阱诱饵）；不新鲜档照吃但饥饿/回血 **×0.5**（`StaleFoodRestoreMultiplier`）且提示分因；新鲜/不腐原口径。扣物走 `TakeOneFromSlot` 精准扣选中格（`RemoveItem` 从后扣会扣到同种腐败堆，故不用），扣前复核格内容防串格。本类无好感度字段，拒食即接受度口径，未假装掉好感（日后加好感系统再接）。`OnDogMessage` 已由主角转 Toast，无新增绑定。
   - **游商拒收腐败食物**（`ALDWanderingTrader`）：卖给游商时**腐败档拒收**（不扣不计价；只有腐败件整单拒绝并分因提示，卖全部时腐败件留包、成交原因注明拒收件数）；**不新鲜档半价**（`StaleSellPriceMultiplier=0.5`，向下取整下限 1 币：生肉 4->2、烤鱼 9->4、食料 5->2）；新鲜/不腐全价。卖出顺序先不新鲜后新鲜，逐格计划（`TakeOneFromSlot`，每件扣前复核、失败全额返还）使聚合/计价/扣除同源；币容量预检按逐格计划模拟。`CountSellableInBackpack` 已排除腐败件（面板聚合自动不算）；新增 `CountSpoiledInBackpack` 与 `GetEffectiveSellPrice`（下一件实收价）。游商卖给玩家的货为新货：库存无新鲜度概念，`TryBuy` 入包件对账按新鲜 100，不卖腐败货（核对无误，无需改）。**主线集成已接（2027-01-01 本批）**：交易面板卖价改读 `GetEffectiveSellPrice`（下一件实收价），全卖价签改读新增 `GetSellAllValue` 逐件按档求和（防新旧混杂时价签高估），卖出格加「腐败×N 拒收」小字；只有腐败件时保留一格压暗明说拒收、点下去给 `TrySell` 分因提示。极端满包回滚时返还件按新货对账（平行数组近似，不新鲜件新鲜度可能被洗，终态字段方案消除）。

10. **伙伴犬鞍袋**（2027-01-01 新鲜度批已接，存档升 v31）：平行新鲜度数组 `StorageFreshness` 与鞍袋储物格同住犬装备组件，本组件 `RegisterSaddlebag` 登记后按 `SaddlebagRateScale` 默认 x1（背包同速，犬在户外非阴凉储藏）结算，离线不补算；同档才合并、面板与背包快捷存入精确交接不洗白，鞍袋格标色同背包口径。旧档 <v31 整段剥离新鲜度、鞍袋物品照常恢复。细节见 Docs/DogGear.md 第 7 节。

## 未验证项

- 未编译（本机无 UE5 工具链）：UHT 委托五参、结构体、定时器与委托绑定按 UE5.5 API 与工程既有组件（感染/餐食增益/背包）同写法，未经编译器确认。
- 已集成未真机：速率与惩罚概率为骨架值，保鲜时长是否适配实际探索节奏（一天 1200s）待真机手玩调；食用只乘 `RestoreFood`（`RestoreHealth` 不打折，按集成批口径）。
- 平行数组对账为近似口径（同 Id 多堆互转/整理/掉落拾回/遗物包），终态 `Freshness` 字段落地前存在洗白/串值边角，见上文局限说明。

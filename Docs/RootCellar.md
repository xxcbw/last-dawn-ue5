# 地窖保鲜储藏（RootCellar，存档 v35）

挖进地下的阴凉储藏窖：24 格仓储与储物箱同口径，窖内食物
腐败速率大幅减速。只借《明日之后》式食物储藏玩法，不抄素材。
**集成状态（2027-01-01 集成批）**：已集成——建造表登记
（木板10+废铁4+纤维6、耐久300）、拆除守卫查 CanDemolish、
建造面板修理后 RefreshPreservationNow、主角 Interact 射线+
近距兜底绑 OnCellarOpenRequested、HUD 复用储物面板地窖模式
（SetCellar：头行保鲜倍率+最快腐败估算、破损红字、新鲜度
查地窖 GetSlotBand、互转/委托齐全）、存档升 v35 落盘
（§5 已落盘）。§6 第 7 项关卡预置窖已落脚本（§8，编辑器
实跑未验；玩家自建不依赖）。未编译、无 APK、真机未验（见 §7）。

## 1. 玩法口径与数值表

| 项 | 数值 | 说明 |
|---|---|---|
| 容量 | 24 格 | 与储物箱同档；价值在保鲜不在扩容，不设负重上限 |
| 耐久 | 300 | 建造构件表登记时与构造一致（见 §6） |
| 交互半径 | 350cm | 与主角 InteractRange、储物箱对齐；点设施无面积覆盖，保鲜只作用窖内物品 |
| 保鲜倍率（完好） | 春/秋 ×0.25、夏 ×0.35、冬 ×0.15 | 地下恒温：冬季更冷、夏季略升；对比储物箱 ×0.5、背包 ×1 |
| 破损线 | 耐久 ≤ 上限 30% | 同温室破损线；保鲜失效变 ×1.0（与背包同速率），物品不丢、照常存取，窖盖转锈褐 |
| 修理 | 修回 30% 以上 | 保鲜自动恢复（`RefreshPreservationNow`/`RepairCellar`） |
| 拆除 | 窖空才可拆 | `CanDemolish()` 非空拒绝，防拆窖吞物 |
| 结算 | 惰性 + 30 秒定时器 | 无 Tick、无光源；仅窖内有易腐物时跑表，空窖/烂完停表零轮询 |

保鲜时长示例（新鲜度 100 → 跌破腐败档 25，基础速率取
`ULDFoodSpoilageComponent::DefaultTable`）：

| 食物 | 基础速率/游戏小时 | 背包 ×1 | 储物箱 ×0.5 | 地窖春/秋 ×0.25 | 地窖冬 ×0.15 |
|---|---|---|---|---|---|
| 生肉 RawMeat | 4.0 | 18.8 游戏小时 | 37.5 | 75（约 3.1 天） | 125（约 5.2 天） |
| 烤食 CookedFood | 1.5 | 50 | 100 | 200（约 8.3 天） | 333（约 13.9 天） |
| 食料 Food | 0.5 | 150 | 300 | 600（约 25 天） | 1000（约 41.7 天） |

夏季 ×0.35 介于储物箱与春/秋档之间（如生肉约 53.6 游戏
小时）。数值均为骨架值，待真机手玩调；倍率是
`ALDRootCellar` 的 EditAnywhere 属性（四季 + 破损五档），
调参不改代码。

## 2. 格子与互转口径（同储物箱）

- 格子语义与背包/储物箱完全一致：`FLDItemStack` + LDItems
  物品表，普通物按 MaxStack 堆叠、先填已有堆叠再开新格；
  带耐久单件恒 1 件独占一格、存取保留耐久；未知物品拒绝
  入窖；只受格数限、不设负重。
- 互转不吞物：`TransferToCellar`/`TransferToBackpack` 先算
  目标侧可容纳量（含背包负重、按源新鲜度档判定合并），
  满窖/满包返回 0 且源格一格不动；部分可容纳只转可容纳
  部分、余量留源格；异常路径剩余退回源侧/溢出暂存。
- 新鲜度精确交接：进窖带背包格新鲜度、出窖带窖格新鲜度，
  落格按件数加权，腐败食物经地窖不洗白；同 Id 不同新鲜度
  档不合并（判定走腐败组件 `CanMergeStacks`，无组件时按
  默认阈值分档兜底）。
- `TakeAllContents(OutFreshness)` 取空返还（拆除返还/搬家）；
  经 `GrantItems` 返还时新鲜度只能近似合并，精确交接须
  逐格 `TransferToBackpack`。

## 3. 新鲜度归属与惰性结算

腐败组件的平行新鲜度数组只登记背包/储物箱/鞍袋
（`RegisterChest` 类型写死 `ALDStorageChest*`），地窖无法
登记，故窖内新鲜度住本类平行数组 `SlotFreshness`
（同鞍袋新鲜度住犬装备组件的先例），-1 = 无概念、易腐物
0~100。

结算自带且惰性，口径与腐败组件一致：

- 触发点：存取（`Transfer*`/`AddItem*`）、交互开窖、新鲜度
  查询（`GetSlotFreshness`/`GetSlotBand`/
  `GetFastestSpoilingRemainingGameHours`）、存档导出，以及
  窖内有易腐物时的 30 秒一拍定时器（首拍随机错峰）。
  `GetInteractPrompt`/`GetSpoilageRateMultiplier` 纯读不
  结算（提示高频刷新不带结算副作用）。
- 时钟：读 `ALDDayNightCycle` 的 DayCount/TimeOfDay 与上次
  锚点作差，按实际流逝游戏小时结算；单次补算封顶
  `MaxCatchUpGameHours`（默认 12，整夜睡眠全额计入）、
  时钟倒退不结算、首拍/读档只记锚点（离线不补算，关游戏
  不烂食物）。
- 倍率：结算当刻的 `GetSpoilageRateMultiplier()`（破损
  ×1.0，完好按当前季节现查玩家 Pawn 的
  `ULDSeasonComponent`，找不到按春季基准）。整段流逝时长
  按当刻季节/破损状态计——30 秒一拍下误差可忽略；长时
  间没开窖又跨季时以开窖当刻口径结算（已知近似）。
- 档位跨越广播 `OnFreshnessBandChanged` 并标脏，数值滑动
  不标脏、不弹窗不播音（静默口径同腐败组件）。

## 4. 腐败系统钩子（主线二选一，不要双结）

现状：腐败组件按背包 + 已登记储物箱 + 鞍袋结算，地窖不在
其登记表内。本类默认自带结算（`bSelfSettleFreshness=true`），
主线不改腐败组件也能玩。两个可选接法：

- **方案 A（推荐，零改动）**：保持自带结算。主线只需在
  睡眠跳时后可选调各窖 `SettleFreshnessNow()` 立即结算
  跳过的小时（不调也行，下一次存取/定时器自动补，封顶
  12 游戏小时覆盖整夜）。
- **方案 B（并入腐败组件统一结算）**：在
  `ULDFoodSpoilageComponent` 加地窖登记表（仿 ChestSets：
  `RegisterCellar(ALDRootCellar*)` + 弱引用数组），
  `AdvanceSpoilage(GameHours)` 内对每座已登记地窖调
  `Cellar->AdvanceFreshness(GameHours)`（本类已备好：内部
  按 `GetSpoilageRateMultiplier()` 衰减、档位跨越广播、
  同步时钟锚点）；同时把地窖 `bSelfSettleFreshness` 关掉
  （建造登记行/CDO 默认或登记时置 false），否则同一段
  时长被自带惰性结算与组件各结一次、双重腐败。登记时机
  仿储物箱：地窖 BeginPlay 主动登记 + 组件 BeginPlay
  全图扫描兜底，重复登记幂等。

无论哪种，倍率只有 `GetSpoilageRateMultiplier()` 一份实现，
主线查询口径：窖内一格衰减 =
`ULDFoodSpoilageComponent::GetDecayPerGameHour(ItemId)`
× 倍率 × 流逝游戏小时。

## 5. 存档 v35（已落盘）

结构 `FLDRootCellarSaveData` 已定义（CellarId / Location /
Health / Slots / SlotFreshness），集成批已按下列口径落盘：

1. `LDSystemSaveData.h` 的 `FLDWorldSaveData` 尾部加
   `TArray<FLDRootCellarSaveData> RootCellars;`（注释登记
   v35 口径，仿 Greenhouses 行）。
2. `ULDSaveSubsystem` 收集侧全图收集 `ExportState()`（空窖
   同样入档防初始内容刷回、按 CellarId 去重只捕获第一座，
   口径同 StorageChests）。注意 `ExportState()` 非 const
   （导出前惰性结算新鲜度），收集侧拿非 const Actor 指针
   调用。
3. 恢复侧仅当 `LoadedSaveVersion >= 35` 才在建造重生后按
   CellarId 对号 `ImportState`；旧档（v34 及以前）无此
   字段反序列化为空数组且版本不达标，整段跳过、地窖保持
   关卡/建造初始状态，不拿默认值覆盖活状态。之后写档开始
   捕获。
4. `CurrentSaveVersion` 升 35 并在版本表登记迁移注释
   （仿 v34 温室条目）。
5. Location/Health 与建造记录重叠的处理已在类内定好：
   ImportState 不传送（只校验落点偏差 >300cm 打 Warning）、
   Health ≥0 才钳制恢复（预置座无建造记录靠它恢复破损，
   自建座与建造记录同刻导出一致）。新鲜度锚点不存，读档
   重置、离线不补算。
6. 建造登记与存档 v35 已同批上线，窖内物品/新鲜度随 v35
   落盘，不存在先建窖囤粮读档丢粮的窗口。

## 6. 集成清单（已集成，2027-01-01）

1. **建造表登记**：`ULDBuildingComponent::DefaultDefs` 尾部
   加 RootCellar 行（仿 Greenhouse 行写法）：
   `Add(TEXT("RootCellar"), TEXT("地窖"), ELDBuildSnapType::Prop,
   { Plank×10, Scrap×4, Fiber×6 }, 300.f)`，PieceClass 显式
   指 `FSoftObjectPath(TEXT("/Script/LastDawn.LDRootCellar"))`。
   造价量级对齐：储物箱 6/2/0、发酵桶 6/2/2、温室 12/6/8——
   地窖木板做窖盖木轨、废铁做拉手通风管、纤维做密封保温层，
   10/4/6 居中。ghost 预览仍是基类占位盒（同其他构件）。
2. **拆除守卫**：`ULDBuildingComponent::CanDemolishPiece`
   加地窖分支仿储物箱：Cast 到 `ALDRootCellar` 后查
   `CanDemolish()`，非空拒绝拆除并给具体失败文案
   （「地窖里还有东西，先取空再拆」），不自动返还防读档
   重建复制。
3. **修理接线**：建造面板修理（自建座 RepairPiece / 预置座
   按 RootCellar 构件定义造价公式扣料，仿温室预置座修理）
   完成后调 `RefreshPreservationNow()` 恢复保鲜并刷窖盖
   状态色；预置座也可扣料后调 `RepairCellar(Amount)` 回满。
   破损时交互照常开窖取物（不走修理委托），修理入口在
   建造面板，提示文案已说明保鲜失效。
4. **主角交互分支**：`ALDPlayerCharacter::Interact()` 射线
   分支在储物箱分支旁加 `Cast<ALDRootCellar>`：先
   `Cellar->OnCellarOpenRequested.AddUniqueDynamic(...)`
   绑开窖处理，再 `Cellar->Interact(this)` 并 return 不
   回落采集（口径同储物箱分支）。开窖处理仿
   `HandleChestOpenRequested` 经 HUD 开地窖面板。
5. **HUD 面板复用储物箱面板**：`ULDStorageChestWidget` 现
   类型写死 `ALDStorageChest*`（`SetChest`），最小改法是
   给它加地窖模式：新增 `SetCellar(ALDRootCellar*)` 与
   模式枚举，格子渲染共用 `GetSlots()`；差异点只有四处——
   标题/头行（地窖显示保鲜倍率 +
   `GetFastestSpoilingRemainingGameHours` 的「最快约 X
   游戏小时后腐败」、破损时红字保鲜失效）、格新鲜度来源
   （地窖 `GetSlotFreshness(i)` vs 储物箱腐败组件
   `GetChestSlotFreshness`）、点格互转调用
   （`TransferToCellar/TransferToBackpack` vs 箱版）、
   内容变化委托（`OnCellarContentsChanged` +
   `OnFreshnessBandChanged` vs `OnChestContentsChanged`）。
   关面板调 `CloseCellar()` 合盖。战斗按钮常驻、物品栏
   屏幕中间正下方布局不受影响。
6. **存档 v35**：见 §5。**腐败钩子**：见 §4（方案 A 零
   改动，方案 B 记得关 `bSelfSettleFreshness`）。
7. **关卡摆放（可选）**：`create_main_level.py` 幂等摆
   1 座预置窖于营地菜园/储物箱旁，`CellarId =
   RootCellar_Camp_01`，InitialContents 不写（空窖开局，
   教学锚点）；校验脚本同步登记。玩家自建窖不依赖此步。

## 7. 未验项

- 未编译（本机无 UE 环境）：include/宏/委托仿储物箱、温室、
  发酵桶现有写法，首次云构建时以编译结果为准。
- 数值（造价/耐久/四季倍率/破损线/容量）为骨架值，待真机
  手玩调；占位拼装视觉（土台/窖盖/木轨/通风管比例、开盖
  姿态、破损锈褐辨识度）待真机横屏截图微调。
- 默认均衡档负载：无 Tick、无光源、6 个无阴影静态网格 +
  30 秒低频定时器（仅有易腐物时），理论零常驻压力；真机
  帧率/发烫仍待实测，不宣称已验。
- 触摸交互（射线命中 HitBox、面板点格互转）待真机真实
  触摸验收，桌面探针不算数。
- 存档 v35/建造/HUD/主角分支已集成（静态），仍需验旧档
  （v34）读入跳过、新档往返、破损保鲜失效与修理恢复、
  满窖/满包不吞物；关卡预置窖（§6 第 7 项）已落脚本
  （见 §8），编辑器实跑未验。

## 8. 关卡预置（2027-01-01 关卡批）

`create_main_level.py` 的 `ROOT_CELLAR_PLACEMENTS` 幂等预置
1 座：篝火北侧空地 **(600, 0, 0)、yaw=90**（窖盖把手侧朝
篝火），`CellarId = RootCellar_Camp_01`，label/tag
`LD_RootCellar_RootCellar_Camp_01`（tag 另含 `LD_RootCellar`）。
距篝火 600cm（取暖半径 700 内、烹饪半径 400 外）；最近既有
设施床铺/工作台各约 457cm、帐篷03 约 494cm，不压出生通道与
NPC 站位。InitialContents 不写、空窖开局。带 managed tag 的
已有实例重跑校正回表坐标；真类探不到摆占位标记、编译后重跑
自动替换。`ld_validate_camp01.py` 已登记校验（缺失/重复/站位
空值/只剩占位标记 FAIL，`EXPECTED["root_cellar_ids"]`）；
`ld_generate_camp01.py` FORCE_REBUILD 保留名单含
`LDRootCellar` 类与 `LD_RootCellar_` label 前缀。未在编辑器
实跑，待构建机编译后跑 create + validate 确认。

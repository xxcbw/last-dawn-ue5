# 伙伴犬装备（ULDDogGearComponent）三槽系统与集成点

> 犬装备批（2027-01-01）：项圈 / 背包鞍袋 / 护甲背心三槽，装备/卸下、
> 效果查询、耐久与损坏、鞍袋储物、变更委托、存档导出/导入。
> 代码在 `Source/LastDawn/Systems/LDDogGearComponent.h/.cpp`。
> ⚠️ 未编译验证（本机无 UE5），数值均为骨架值待真机手玩调；未打包、未真机验。
> **已集成**（2027-01-01 集成批）：6 件物品+配方登记、图标真生成
> （全工程 87 件）、犬构造自带组件、项圈警戒半径倍率（助攻扫描+
> 待命守卫）+提前示警 Toast（30s 节流）、背心减伤接受击组件/
> 感染者普攻直扣/空手直扣三路、存档 v29 `CompanionDogGear`、
> 背包犬装备条（三槽点卸下+「打开鞍袋」）与详情「给犬装备/
> 存入鞍袋」入口。**鞍袋逐格面板已落**（2027-01-01 鞍袋面板批，
> `UI/LDDogSaddlebagWidget`，规则见第 7 节）。**鞍袋食物
> 新鲜度已补齐**（2027-01-01 新鲜度批，存档升 v31——v30
> 已被建筑升级档位占用，见第 7 节）。

## 1. 设计口径

- **无 Tick、纯事件驱动**：效果全是纯函数查询（警戒倍率/储物容量/受伤倍率），
  由犬既有 4Hz 决策拍与受击结算顺带读一次，不新增轮询/扫描，默认均衡档
  零常驻负载（手机架构口径）。
- **槽位由定义决定**：`EquipGear(ItemId)` 自动落槽，不接受调用方指定槽位
  （同玩家护甲 `ULDEquipmentComponent` 范式）。定义表内置于组件
  （`DefaultGearDefs`），蓝图可用 `GearDefOverrides` 覆盖/新增。
- **损坏不消失**（与玩家护甲有意不同）：耐久耗尽后装备仍留在槽里、效果
  归零（`IsBroken`），不自动卸下、不返还背包；修理（`RepairGearSlot`）
  或手动卸下换新。犬装备是伙伴养成投入，与犬「不真死」同口径防挫败。
  因此 `EquipGearWithDurability` 接受耐久 0 的损坏件上身。
- **不碰玩家背包**：装备前扣除、卸下/替换后返还由集成层负责（耐久经
  `FLDItemStack::Durability` 随格保留，`TakeOneFromSlot` 取、
  `GrantItemWithDurability` 返，同护甲穿戴口径）。
- **鞍袋非空拦截换/卸**：储物非空时 `EquipGear`（换袋）与
  `UnequipGear(Saddlebag)` 返回 false，先取空，防物品被换袋吞掉。

## 2. 三槽效果与数值（骨架值）

| 槽 | 物品 Id（待新增） | 名称 | 耐久 | 效果 |
|---|---|---|---|---|
| 项圈 | `DogCollar` | 兽皮项圈 | 80 | 警戒半径 ×1.35、提前预警 2s |
| 项圈 | `DogScoutCollar` | 侦察项圈 | 120 | 警戒半径 ×1.75、提前预警 4s |
| 鞍袋 | `DogSaddlebag` | 兽皮鞍袋 | 100 | 储物 +8 格 |
| 鞍袋 | `DogReinforcedSaddlebag` | 加固鞍袋 | 160 | 储物 +14 格 |
| 背心 | `DogHideVest` | 兽皮护甲背心 | 60 | 受伤 ×0.75（减伤 25%） |
| 背心 | `DogScrapVest` | 废铁护甲背心 | 110 | 受伤 ×0.60（减伤 40%） |

- 警戒倍率硬上限 ×2.5（`HardMaxAlertRadiusMultiplier`，防误配让 4Hz
  扫描面积爆炸）；受伤倍率硬下限 ×0.4（最多减伤 60%，防无敌犬）。
- 背心耐久损耗：被吸收伤害 ×0.6（`VestDurabilityLossPerAbsorbedPoint`），
  兽皮背心约吸收 100 点、废铁背心约 183 点后损坏。项圈/鞍袋平时不掉
  耐久，只走 `DamageGearSlot`（环境/剧情）。
- 鞍袋容量参照玩家背包 40 格：+8/+14 约 +20%/+35% 携带量。

### 查询接口（集成层读这些，不直接读定义表）

- 项圈：`GetAlertRadiusMultiplier()`（无/损坏=1）、
  `ApplyAlertRadius(BaseCm)`、`GetEarlyWarningSeconds()`（无/损坏=0）。
- 背心：`GetDamageTakenMultiplier()`（无/损坏=1）、
  `MitigateDogDamage(Raw)` 纯折算，扣血后调 `ApplyHitDurabilityLoss(Raw)`。
- 鞍袋：`GetStorageCapacity()`（无/损坏=0）、`GetStorageUsedSlots()`、
  `CountInStorage(Id)`、`GetStorageSlot(i)` / `GetStorageSlots()`；
  存取 `AddToStorage(Id,Count)`（返回实际存入）、
  `AddDurableItemToStorage(Id,Durability)`、`TakeFromStorage(Id,Count)`
  （返回实际取出，先扣普通堆后扣耐久件）、`TakeStorageSlot(i,...)`
  整格取（带耐久值）。堆叠上限认 `LDItems::FindDef` 内置默认表，
  查不到的物品按 1 格 1 件保守处理。鞍袋损坏后不能存入、仍可取出
  （不锁死玩家物品）。
- 委托：`OnDogGearChanged(Slot,OldId,NewId)`、
  `OnDogGearBroken(Slot,ItemId)`、
  `OnDogGearDurabilityChanged(Slot,Current,Max)`、
  `OnDogStorageChanged()`，HUD/面板绑它刷新，不轮询。
  逐格部分取出 `TakeFromStorageSlot(i,Count,...)`（鞍袋面板批
  新增，Count<=0 整格、否则余量留原格，带耐久单件恒整件）。

## 3. 待新增物品登记建议（本批未改物品表，集成批做）

2027-01-01 grep 核实：`LDItemTypes` 内置默认表无项圈/鞍袋/犬用护甲行，
以下 6 个 Id 全部「待新增」；配方材料引用的 `Fiber`/`Hide`/`Scrap`/`Bone`
均为物品表已存在的真实 Id。登记方式与护甲当年一致：

1. `LDItemTypes.cpp` 内置默认表各加一行 `MakeDef`：
   Category=`Tool`、MaxStack=1；重量建议：项圈 0.3/0.4kg、鞍袋
   1.2/1.8kg、背心 1.5/3.2kg；品质建议：前期档 Common、侦察项圈与
   加固鞍袋 Uncommon、废铁背心 Rare；描述写清效果数值（如「犬戴上后
   警戒范围 +35%，感染者靠近会提前示警」）。图标走约定路径
   `T_Icon_<ItemId>`（`Content/UI/Icons/` 自制 PNG，清单同步
   `Docs/AssetManifest.md`）。
2. `LDCraftingComponent.cpp` 默认配方各加一条（`Add` 格式同护甲线）：
   - `DogCollar` 兽皮项圈：兽皮×2 + 纤维×2，6s，随身可做；
   - `DogScoutCollar` 侦察项圈：废铁×3 + 兽皮×1 + 纤维×2，12s，工作台；
   - `DogSaddlebag` 兽皮鞍袋：兽皮×4 + 纤维×4，12s，随身可做；
   - `DogReinforcedSaddlebag` 加固鞍袋：兽皮×4 + 废铁×4 + 纤维×4，
     20s，工作台；
   - `DogHideVest` 兽皮护甲背心：兽皮×5 + 纤维×3，14s，随身可做；
   - `DogScrapVest` 废铁护甲背心：废铁×8 + 兽皮×3 + 纤维×2，22s，工作台。
   前期档只吃狩猎产出（兽皮/纤维），狩猎后即可给犬配齐；中期档绑
   工作台+废铁，与玩家废铁护甲同节奏。
3. 登记后无需改本组件：定义表已按这些 Id 约定，物品入背包后集成层
   调 `EquipGearWithDurability` 即可。游商库存/掉落是否加入由集成批定。

## 4. 集成接线点（主线做）

1. **挂组件**：`ALDCompanionDog` 构造自带 `ULDDogGearComponent`
   （与 Survival/DamageReceiver 并列，蓝图不要再手动加第二个）。
2. **警戒半径**：犬决策拍两处半径乘倍率后照常 4Hz 扫描——
   `AssistScanRadius`（1800cm→项圈档 2430/3150cm）与
   `StayGuardRadius`（800cm→1080/1400cm），调
   `Gear->ApplyAlertRadius(...)` 或乘 `GetAlertRadiusMultiplier()`。
   扫描频率与次数不变，只是半径变大（面积涨约 1.8/3.1 倍，单只犬
   小半径 Overlap，默认均衡档可承受）。
3. **提前预警**：本组件只给 `GetEarlyWarningSeconds()` 数值。建议实现：
   犬扫描发现「新进入警戒半径」的感染者时（与上一拍目标集做差，
   集成层维护），若预警秒数 >0，立即给玩家 HUD 提示（如犬吠音效+
   方向箭头/Toast「犬在示警：感染者接近」），同方向冷却防刷屏；
   预警秒数的语义是「比感染者走到玩家身边大约提前多久示警」的
   设计目标，实际提示时机以进入警戒半径为准，不做精确倒计时。
4. **背心减伤**：犬受击扣血前 `Final = Gear->MitigateDogDamage(Raw)`，
   扣血后 `Gear->ApplyHitDurabilityLoss(Raw)`。⚠️ 感染者普攻若直扣犬
   的 Survival 组件不经 DamageReceiver，该直扣点须同样接入，否则
   背心只挡经受击组件的伤害（与玩家护甲同注意事项，集成时明确二选一）。
   倒地期间胶囊已切 QueryOnly 不吃子弹，背心耐久不该在倒地时继续掉。
5. **UI**：犬面板/背包面板加三槽（图标+耐久条+损坏标红）与鞍袋储物格，
   绑第 2 节四个委托刷新；装备走背包选中格「给犬装备」
   （`TakeOneFromSlot` 取 Id/耐久→`EquipGearWithDurability`，格耐久
   -1 按满耐久传 `EquipGear`），卸下/替换旧件
   `GrantItemWithDurability` 返还；鞍袋非空时装备/卸下被拒，UI 先提示
   「先取空鞍袋」。存取鞍袋时集成层负责玩家背包的扣/返
   （存入按 `AddToStorage` 实际存入数扣背包，取出按实际取出数
   `GrantItems` 返还，满了进溢出暂存不丢）。
6. **外观**（可选后做）：项圈/鞍袋/背心片体件挂犬网格，绑
   `OnDogGearChanged` 显隐/换色，无碰撞无阴影（同主角护甲表现件口径）。

## 5. 存档字段设计与版本守卫（本批未改存档文件，集成批做）

结构已定义在组件头文件：`FLDDogGearSaveData { Slots[3], Storage[] }`，
单槽 `FLDDogGearSlotSaveData { ItemId, Durability }`（当前装备 Id +
当前耐久；上限不入档，读档按定义表重算；耐久 0 的损坏件照常恢复）。
`Storage` 为 `FLDItemStack` 数组（鞍袋储物格，空格 ItemId=None）。

集成建议（与伙伴犬 v13 存档同范式）：

1. `FLDWorldSaveData` 新增字段 `CompanionDogGear`（类型
   `FLDDogGearSaveData`，与 `CompanionDog` 并列，不塞进犬结构体，
   避免改 `FLDCompanionDogSaveData` 既有布局）。
2. `CurrentSaveVersion` 由当前 **v28 升 v29**，`LDSaveGameEx.h` 版本
   注释补一行 v29=伙伴犬装备三槽+鞍袋储物落盘；迁移函数对旧档
   无需补值（新字段默认空槽/空储物即旧档语义：犬没装备）。
3. 收集：存档子系统捕获世界状态处找犬（既有
   `GetAllActorsOfClass(ALDCompanionDog)` 同一处），调犬上
   `ULDDogGearComponent::ExportState()` 落盘。
4. 恢复：用迁移前记下的 `LoadedSaveVersion >= 29` 守卫（判定口径同
   v13~v28 既有守卫，勿用已被迁移抬升的 `Header.SaveVersion`）；
   旧档整段跳过，犬装备保持空槽。`ImportState` 内部已做逐槽校验
   （未知 Id/串槽跳过、耐久钳制、储物超容截断并警告、损坏鞍袋的
   滞留物按原格数恢复），不标脏、只广播实际变化。
5. 组件状态变化已内部调 `ULDSaveSubsystem::MarkDirty(GetWorld())`
   标脏（装备/卸下/耐久/储物变化），集成后自动合并异步写，无需
   集成层再标。

## 6. 未验项

- 未编译（本机无 UE5）、未打包、未真机验；数值骨架值待手玩调。
- 物品/配方/图标、组件挂犬、警戒倍率+示警、背心三路减伤、背包
  UI、存档 v29、鞍袋逐格面板均已接线（见文首与第 7 节）。

## 7. 鞍袋逐格面板（ULDDogSaddlebagWidget，2027-01-01 鞍袋面板批）

- **入口**：背包犬装备条「打开鞍袋」钮（原「鞍袋取出」第一格
  最小路径已替换，成员名 `BtnDogStorageWithdraw` 保留兼容 WBP
  绑定）。未装鞍袋/无犬灰显且钮面说明（「未装」/「无犬」），
  损坏有滞留物可开（「损坏·仅取出」），正常钮面带已用/容量。
  点按广播背包 `OnDogSaddlebagRequested`，HUD
  `OpenDogSaddlebag` 开面板；不对犬 Interact 开面板（犬交互已
  占喂食/跟随切换，背包入口与装备流一致、更顺手）。详情
  「存入鞍袋」保留作快捷存入。
- **面板**：居中 1400×880（同背包/储物箱，不压右下战斗常驻区、
  不压底中物品栏），左鞍袋格（格数随档位 8/14，损坏显示滞留
  格）、右背包格；图标/分类色块/中文名首字回退、数量、带耐久
  小字同储物箱格口径。纳入 HUD 面板互斥（`CloseAllPanels`
  一并关、解绑犬委托），暂停/死亡自动关，图鉴播报挂起对账
  含本面板。事件驱动零常驻 Tick：绑 `OnDogStorageChanged`/
  `OnDogGearChanged`/背包 `OnInventoryChanged`/腐败档位委托
  （仅背包侧）/犬 `OnStateChanged`。
- **存取口径**（与储物箱一致的整格点选）：点鞍袋格整格取出、
  点背包格整格存入；满包/满袋只转可容纳部分、余量留源格，
  转 0 件源格不动（不吞物、不进溢出暂存），状态行注明原因+
  错误音。带耐久单件整件转、耐久原样保留（取出先入包成功再
  清鞍袋格，防损坏鞍袋塞不回去吞物；存入先确认空格再动背包
  格）。存入扣除只动点的背包格（背包组件新增
  `RemoveFromSlot`，不跨堆误扣快捷栏堆叠；详情快捷存入同改）。
  鞍袋损坏：只能取出、不能存入，滞留物不锁死。
- **可用性分因**（`ULDDogSaddlebagWidget::CheckAccess`，打开前
  与点格时共用）：无犬/未收服/倒地/未装鞍袋/损坏取空/犬不在
  身边（距离 >800cm 骨架值，待命守营地走远即超距）分别 Toast
  说明、不开空面板（打开失败时背包保持打开）；打开期间犬倒地
  经 `OnStateChanged`、点格时超距经复检，广播 `OnAccessLost`
  由 HUD 关面板+Toast。不弹窗。
- **数据/存档**：物品格复用存档 v29 `CompanionDogGear.Storage`。
  **新鲜度已落地**（2027-01-01 新鲜度批）：平行新鲜度数组
  `StorageFreshness` 与储物格同住犬装备组件（存取/扩容/存档
  同处对齐，不与腐败组件各存一份对账漂移；与原评估「腐败
  组件持有平行数组」的差异在此，口径不变），腐败组件
  `RegisterSaddlebag` 登记后结算（BeginPlay 扫犬、存档收集/
  恢复前、面板打开、背包快捷存入均登记兜底，幂等）。
  速率 `SaddlebagRateScale` 默认 x1 与背包同速（犬在户外、
  鞍袋非阴凉储藏，不享储物箱 x0.5；塞鞍袋只是扩容不是
  保鲜），离线不补算同既有口径，鞍袋损坏滞留食物照样腐败。
  合并同档才并（认腐败组件 `CanMergeStacks`，跨档另开格）、
  合并值加权平均；面板存入/取出与背包详情「存入鞍袋」快捷
  入口均精确交接新鲜度，存入不洗白、取出保留原新鲜度。
  存档升 **v31**（原计划 v30 已被建筑构件升级档位占用，
  故顺延一版）：`FLDDogGearSaveData.StorageFreshness` 与
  `Storage` 同序同长落盘，收集/恢复对称（犬装备
  Export/ImportState）；旧档 <31 恢复侧整段剥离新鲜度字段
  后导入犬装备，鞍袋物品本身照常恢复不重置、易腐物按新鲜
  计（`LoadedSaveVersion>=31` 守卫，审计脚本 S3 已同步）。
  面板两栏格子均腐败标色（鞍袋格查 `GetSaddlebagSlotBand`，
  不新鲜病黄/腐败锈橙，档位委托 Container=犬 Actor 驱动，
  事件驱动无 Tick）。未编译/未真机验。
- **顺带修复**：背包三处把 `IsDogGearItem`/`GetGearSlotForItem`
  当静态函数调用（与组件头文件签名不符，静态审计未检出），
  已改实例调用；旧「鞍袋取出」按容量循环在鞍袋损坏（容量 0）
  时取不出滞留物的问题随面板替换一并消失。

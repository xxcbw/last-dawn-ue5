# 鞣皮架（兽皮 → 皮革：狩猎产出加工链）

> 状态（2027-01-01）：C++ 代码完成（`World/LDTanningRack.h/.cpp`，
> 本线只新增这两个文件 + 本文档）；**集成已接通**（建造表
> TanningRack 行木板8+纤维6耐久160+ghost 实形+非空拒拆、
> Leather 物品登记+图标 87 件、主角交互分发破损修理>取货>
> 投料、存档升 v40 TanningRacks 按 RackId 对号旧档<40整段
> 跳过、6 条配方 Hide 改 Leather，见 §5 清单）；
> **未编译、无 APK、真机未验**（本机无 UE 环境）。数值均为骨架值，
> 待真机手玩调。关卡预置架（§5.7 可选）未摆，玩家自建不依赖此步。

## 1. 玩法闭环

打猎得兽皮 → 鞣皮架投料 → 鞣制等待（怕雨、怕破损）→ 取皮革 →
中后期护甲/鞍袋/绑带配方：

1. 在建造面板造「鞣皮架」（建议造价：木板 Plank x8 + 纤维 Fiber x6，
   耐久 160，见 §5；建造表待主线登记）。
2. 走近鞣皮架按交互键投料：**兽皮 Hide → 皮革 Leather**，1:1 转化。
   6 个架位**并行**鞣制（挂上去同时鞣，与晾晒架同口径），满架拒投、
   不吞料；投料 API `AddHide(Count, Interactor)` 返回实际加入数，
   集成方按差额退回背包。
3. 每张 **900 秒**鞣成（一天 20 分钟口径约 3/4 个昼夜：早上挂、
   入夜前后收；满架 6 张并行约 15 分钟全成）。成品进成品仓
   （上限 12 件 = 两满架产出）；成品仓满时鞣成的皮暂留架位占位，
   取走成品后自动入仓，不溢出、不吞料。
4. **雨天暂停**：普通雨（`ALDWeatherSystem::CurrentWeather == Rain`）
   或酸雨进行中（主角 `ULDAcidRainComponent::IsAcidRaining()`，酸雨
   未必伴随普通雨故两处都查）暂停全部架位进度，进度保留、不吞料、
   雨停自动继续；投料/取货雨天照常。沙尘暴/雾不暂停。关卡无天气
   系统时按无雨照常鞣（不因缺天气单例锁死设施，与晾晒架同口径）。
5. **破损暂停**：耐久 ≤ 30%（破损线同温室/气象站口径）暂停鞣制，
   进度保留、不吞料；修理回破损线以上自动恢复（定时器每拍现查
   耐久，集成方修理后也可调 `RefreshPauseState()` 立即对齐）。
   投料/取货破损时照常。
6. 有成品时交互键优先取货；满包/超重取 0 件、成品留架不吞
   （`TakeLeather(Count, Interactor)` 只按请求数扣减，集成方传
   背包 `CapacityFor(Leather)` 结果，满包传 0）。架上有皮或成品仓
   非空时拒绝拆除（`CanDemolish()`，先取空再拆）。

单一交互键优先级：破损修理 > 取货 > 投料（与 `GetStatusText()`
文案一致）。

## 2. 皮革数值（已登记）

`Leather` 为新物品，由主线在物品表登记（`LDItemTypes.cpp`
DefaultDefs 末尾追加，不重排、不升存档版本），本类只引用 Id
字符串 `"Leather"`（可经 `LeatherItemId` 配置改）。建议行：

| 项 | 皮革 Leather（建议） | 对照 |
|---|---|---|
| 类别/堆叠 | Resource / 50 | 兽皮 Hide 同为 Resource / 50 |
| 负重 | 0.35kg | 兽皮 0.5kg，鞣制去水去脂略轻 |
| 品质 | Common（或 Uncommon） | 加工品可略抬稀缺度，二选一主线定 |
| 腐败 | 不登记（不腐败） | 兽皮亦未见腐败登记；皮革耐储是加工意义 |
| 图标 | `T_Icon_Leather.png`（待图标脚本新增） | 横杆挂鞣成皮张、浅 tan 色，灰黄低饱和 |

## 3. 与晾晒架的定位差异（同为挂架、不同链）

| | 晾晒架 | 鞣皮架 |
|---|---|---|
| 链条 | 食物保鲜（生肉/生鱼 → 干货） | 材料加工（兽皮 → 皮革） |
| 造价/耐久 | 木板 4 + 纤维 4 / 120 | 木板 8 + 纤维 6 / 160（重木架+鞣制槽） |
| 单件时长 | 600 秒 | 900 秒（鞣制比风干慢，加工品更耐用） |
| 架位/成品仓 | 6 位并行 / 每种 12 | 6 位并行 / 12 |
| 暂停 | 雨天/酸雨 | 雨天/酸雨 + 破损（≤30%） |
| 投料/取货 API | 单件 `TryLoadItem`/`TryTakeReady` | 批量 `AddHide`/`TakeLeather`（材料件数多，一次挂满/取满） |

## 4. 实现口径（手机架构）

- 不开 Tick：仅架上有占用架位时跑 5 秒一拍（0.2Hz）定时器，
  首拍随机错峰；空架停表零轮询（只有成品待取也停表）。暂停期间
  保持跑表查雨停/修理恢复。数值远距照常推进，距离裁剪只裁视觉
  刷新（皮张显隐/颜色，远于 `VisualCullDistance` 6000cm 不刷、
  靠近补刷、交互强刷）。静默降级、不弹窗；默认均衡档（约
  1920×864~2218×1024 动态）新增负载可忽略，极致档不另加规格。
- 天气接口结论：**现成可用，无需改天气文件**。普通雨读关卡单例
  `ALDWeatherSystem::CurrentWeather == ELDWeather::Rain`（弱引用
  缓存、只在失效时全图找一次）；酸雨读主角
  `ULDAcidRainComponent::IsAcidRaining()`。与晾晒架/蜂箱完全同
  口径，找不到天气系统/主角组件时按无雨处理。
- 占位视觉不是白膜：底座台板 + 双支脚 + 双立柱 + 横杆 + 底撑 +
  鞣制槽/鞣液面，引擎 Cube 染色拼装（灰黄低饱和末世色）；
  6 张皮张为棕褐色扁盒（约 3×24×95cm）垂挂横杆下，**占用数与
  可见皮张数一一对应、空位隐藏**；颜色随状态变：鞣制中生皮
  棕褐 / 鞣成浅 tan / 雨天湿灰 / 破损灰褐。成品皮革堆随成品仓
  显隐。底座走继承的 Mesh 组件（蓝图指定正式网格则不覆盖，
  也保证自建件 HasMesh 为真不被通用占位盒覆盖）。
- ghost 实形：`GetPlaceholderPartLayouts()` 静态布局表（底座+
  支脚+立柱+横杆+底撑+鞣制槽共 9 件），本体构造与建造 ghost
  共用同一张表（同蜂箱签名 `static const
  TArray<FLDPreviewPartLayout>&`），预览 = 实放空架形状不漂移；
  皮张/成品堆不在表内（空架无皮）。
- 存档结构 `FLDTanningRackSave`（头文件内定义）：`RackId`、
  `Location`/`Rotation`、`Health`（-1 = 未记录不覆盖）、
  `SlotRemainingSeconds`（-1 空位 / 0 鞣成暂留 / >0 剩余秒数）、
  `ReadyLeatherCount`。`ExportSave()` / `ApplySave()` 已提供，
  未改 `LDSaveGame.*`，数组接入待主线（§5.5）。鞣制推进不标脏，
  投料/取货标脏合并自动存；离线不结算，读档从剩余秒数继续。
- 委托：`OnTanningInteractRequested`（交互分发）、`OnHideAdded`、
  `OnLeatherTaken`、`OnLeatherFinished`（一张鞣成）、
  `OnPausedChanged`（暂停翻转）、`OnTanningStateChanged`
  （整数状态变化）。本类不直接碰背包。

## 5. 主线集成清单（2027-01-01 集成批已按单接入，§5.7 关卡预置未做；皮革护甲套已于 2027-01-01 按 §5.4 建议落地）

1. **建造表**：加 `TanningRack` 行，造价引用
   `ALDTanningRack::BuildCosts()`（木板 Plank x8 + 纤维 Fiber x6）、
   耐久引用 `SuggestedMaxHealth`（160），`PieceClass` 显式指
   `ALDTanningRack` C++ 路径；ghost 按蜂箱同方式登记
   `GetPlaceholderPartLayouts()`；拆除守卫查 `CanDemolish()`。
2. **Leather 物品登记**：物品表尾追加 `Leather` 行（数值建议见
   §2）+ 图标 `T_Icon_Leather.png`（图标脚本 DRAWERS 与 import
   CATALOG 同步新增，件数 +1）。
3. **交互分发**：主角 `Interact()` 射线命中本架 HitBox 后调
   `Interact(Interactor)`；绑 `OnTanningInteractRequested` 后按
   优先级分发：`IsBroken()` → 修理（走既有建造修理路径，修后可
   调 `RefreshPauseState()`）；`GetReadyLeatherCount() > 0` → 取货
   （`TakeLeather(CapacityFor(Leather), Interactor)` 后入包，入包
   剩余经 `AddReadyLeather` 退回）；其余 → 投料（扣
   `min(背包兽皮数, GetFreeSlots())` 后 `AddHide`，差额退回）。
   无兽皮/满架等 Toast 说明由集成方拼，状态行用 `GetStatusText()`
   （或同文案的 `GetInteractPrompt()`）。
4. **配方改用 Leather 建议**（只建议，本线未改
   `LDCraftingComponent.cpp`；现用 Hide 的配方实查如下）：
   - 建议改 Leather（中后期/密封/承重件，鞣制才耐用）：
     `ScrapChestplate`（Hide x2 → Leather x2，废铁甲内衬绑带）、
     `ScrapLeggings`（Hide x1 → Leather x1）、
     `HazmatSuit`（Hide x4 → Leather x3，密封层须鞣制、可减 1 件
     补偿加工成本）、`DrumMag`（Hide x2 → Leather x1，弹鼓皮套）、
     `DogReinforcedSaddlebag`（Hide x4 → Leather x3）、
     `DogScrapVest`（Hide x3 → Leather x2）。
   - 建议保留 Hide（前期/粗制件，不卡狩猎入口与伙伴犬前期档）：
     `GripWrap`（Hide x1）、`DogCollar`（Hide x2）、
     `DogScoutCollar`（Hide x1）、`DogSaddlebag`（Hide x4）、
     `DogHideVest`（Hide x5）。
   - 皮革护甲套（2027-01-01 已按此建议落地：布衣与废铁套
     之间的中档，狩猎+鞣制闭环的直接回报；总防御 24，介于
     布衣 16 与废铁 32 之间，逐件防御/耐久 皮帽 6/90、
     皮夹克 10/120、皮裤 8/105）：`LeatherCap`
     （Leather x2 + Fiber x2，8s）、`LeatherJacket`
     （Leather x5 + Fiber x3，14s）、`LeatherPants`
     （Leather x4 + Fiber x2，11s），绑工作台。物品登记
     （LDItemTypes 表尾）、护甲表行（LDEquipmentComponent
     默认表）与图标 3 件随配方一并加，图标现 87 件。
5. **存档数组**：`FLDWorldSaveData` 加
   `TArray<FLDTanningRackSave> TanningRacks`，按当期口径决定是否
   升版；收集侧全图按 `RackId` 去重 `ExportSave()`（空架同样入档），
   恢复侧仅当存档含本数组且非空才按 `RackId` 对号 `ApplySave()`，
   恢复在建造组件 `ImportFromSave` 之后（自建架同坐标重生派生
   同一 RackId）。旧档整段跳过、不拿默认值覆盖活状态。
6. **图标/文案**：建造面板图标（如需单独构件图标）与 Toast 文案
   按既有建造件口径补；状态行文案暂为中文直写，未接本地化表。
7. 关卡预置架（已摆脚本）：`create_main_level.py` 的
   `TANNING_RACK_PLACEMENTS` 幂等预置一台
   `RackId=TanningRack_Camp_01` 于北墙内侧通风处
   (1450,500) yaw=180（正面朝营地中心）、空架开局；
   `ld_validate_camp01.py` 核 RackId 齐全唯一，
   `ld_generate_camp01.py` 重建保留名单含本类/label
   前缀。未在编辑器实跑（本机无 UE），待构建机编译后
   跑脚本落关卡再校验；玩家自建不受影响。

## 6. 验证状态

- 静态核对：公开 API 签名、存档结构字段、天气/酸雨查询接口
  （`LDWeatherSystem.h`、`LDAcidRainComponent.h` 实查）、
  `FLDPreviewPartLayout` 签名（`LDBuildPiece.h` 实查）、Hide
  现有配方（`LDCraftingComponent.cpp` 实查）。
- 未编译（本机无 UE 环境）、无 APK、真机未验：架位推进、雨天/
  破损暂停恢复、满仓暂留、皮张显隐对应、ghost 形状、交互分发
  均待首次云构建出包后真机实测，不宣称已可玩。

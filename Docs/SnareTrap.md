# 捕兽陷阱（狩猎线）

对标《明日之后》狩猎/陷阱玩法，只借玩法不抄素材。建造放置 ->
放诱饵武装 -> 野生动物进半径按概率捕获、产出存陷阱 -> 交互收获
-> 重新放饵。感染者踩中被束缚减速 + 小额伤害，陷阱照样触发。

> ⚠️ 全部代码未编译验证（本机无 UE5 环境、无显卡），数值均为骨架值，
> 待装有 UE5.5 的电脑首次编译 + REDMI 真机手玩调。不要把本文当已验证结论。
> ✅ 集成批已接通（2027-01-01）：建造表 SnareTrap 行、放饵/修理/
> 收获委托（建造组件绑定，扣费入包、满包暂存不吞）、主角 Interact
> 射线+近距兜底分发、自建件耐久镜像、触发 Toast、存档升 v26
> （WorldData.SnareTraps，旧档 <26 整段跳过）。浆果诱饵仍待物品
> 表登记（见下）。

## 文件

| 文件 | 内容 |
|---|---|
| `Source/LastDawn/World/LDSnareTrap.h` | 捕兽陷阱本体声明（状态机/存档结构/委托） |
| `Source/LastDawn/World/LDSnareTrap.cpp` | 本体实现（低频检查/捕获掷骰/束缚/占位视觉） |
| `Docs/SnareTrap.md` | 本文 |

## 玩法与数值（骨架值）

- 继承 `ALDBuildPiece`（同尖刺陷阱接线口径），耐久即
  `Health/MaxHealth`，构造上限 **60**（绳套比尖刺 120 脆）。
- 状态机 `ELDSnareTrapState`：`Unarmed` 未武装 ->（放饵）`Armed`
  已武装 ->（触发）`Triggered` 已触发空 / `HasPrey` 有猎物
  ->（收获）回 `Unarmed`。**触发即消耗诱饵**，任何触发后都须
  重新放饵才能再武装。
- 捕获半径 **180cm**（触发球 QueryOnly 重叠 + 中心距二次卡口径）。
  物种捕获概率（进入半径掷一次）：野鸡 **65%**、野兔 **60%**、
  山羊 **35%**、鹿 **25%**、野猪 **15%**。掷骰失败猎物受惊逃跑
  （`Scare`），同一动物 **30 秒**内不再判定（防站圈重掷刷率）。
- 捕获产出与狩猎一致：读被捕获动物档案 `Profile.LootEntries`
  （RawMeat/Hide/Bone/Feather 数量区间 + Chance），按
  `ALDWildlifeAnimal::RollLoot` 同算法掷骰合并同 Id，存入陷阱
  待收获。**不走动物死亡路径**（不广播 `OnWildlifeDied`、不生成
  地面掉落），无双份产出。野生本体移出世界口径同抓捕组件：
  `OnPreyCaptured` 广播内监听方可回收进对象池（自行
  `DeactivateForPool`+隐藏），否则本类 `DeactivateForPool` 后
  `Destroy`。注意：陷阱捕获是产出线（肉/羽/皮），活捉入栏仍走
  `ULDAnimalCaptureComponent`，两线不混。
- 感染者（含 Boss 子类）踩中：**6 伤**（Melee/Limb，
  Instigator=陷阱，击杀不计玩家参与任务击杀，同尖刺）+
  移速 **×0.35 束缚 4 秒**（直接改 `MaxWalkSpeed`、账本恢复，
  外部改速不覆盖，同尖刺减速口径）。同拍感染者与动物都在半径内
  时**感染者优先**触发（营地防御口径）。
- 耐久损耗：动物触发（捕获/逃脱）**8**、感染者挣扎触发 **15**；
  60 耐久约可触发 7 次动物 / 4 次感染者。耗尽不能武装，修理
  （交互修理委托回调 `RepairTrap`，或建造 `RepairPiece` 经
  `SyncDurability` 同步）回耐久后可重新放饵；修理不自动武装。
  武装中耐久被外部打到 0 时检查暂停、诱饵保留，修回自动续查。

## 诱饵

- 默认选项二选一：**Fiber 纤维 x2** 或 **Food 食料 x1**
  （`BaitOptions` 配置表，均为物品表 `LDItemTypes.cpp` 内置
  默认表真实存在的 Id）。
- ⚠️ **待集成核对**：物品表里**没有浆果类物品 Id**（已核查，
  无 Berry/Fruit 类条目），本类不编造。集成方若登记浆果
  （如 `Berry` 浆果）进物品表 + 图标清单后，在建造表行或蓝图
  子类把 `FLDItemAmount(TEXT("Berry"), 2)` 加进 `BaitOptions`
  即可，代码不用改；诱饵团颜色目前只区分 Fiber（灰黄）/
  Food（红褐），浆果色待登记时补一档。
- 扣费口径同畜牧围栏喂食：本类不碰背包。集成方听
  `OnBaitRequested` 后先查 `CanPlaceBait()`、从背包
  `RemoveItem` 扣任一选项成功，再回调 `TryPlaceBait(扣掉的
  ItemId)`；扣费失败什么都不调，状态不变。无监听时 `Interact`
  返回 false，不做免费武装。

## 建造配方建议（集成方加建造表行）

建议造价：**木材 Wood x6 + 纤维 Fiber x8 + 废铁 Scrap x2**
（木桩+绳套+触发簧片；比尖刺陷阱 Plank x4+Scrap x6 便宜，
狩猎消耗品定位）。耐久 60 与构造 `MaxHealth` 一致。按现有
建造表 `Add` 口径（参照 `LDBuildingComponent.cpp` SpikeTrap 行）：

```cpp
Add(TEXT("SnareTrap"), TEXT("捕兽陷阱"), ELDBuildSnapType::Prop,
	{ FLDItemAmount(TEXT("Wood"), 6), FLDItemAmount(TEXT("Fiber"), 8),
		FLDItemAmount(TEXT("Scrap"), 2) },
	60.f);
if (FLDBuildPieceDef* SnareDef = M.Find(FName(TEXT("SnareTrap"))))
{
	SnareDef->PieceClass = TSoftClassPtr<ALDBuildPiece>(
		FSoftObjectPath(TEXT("/Script/LastDawn.LDSnareTrap")));
}
```

（需在 `LDBuildingComponent.cpp` 顶部 `#include "World/LDSnareTrap.h"`，
并把 SnareTrap 纳入自建件耐久镜像/存档收集的类判定，见下。）

## 手机架构

- 不开 Tick。武装后单条一次性定时器自适应重排：玩家 80m 内
  **5 秒一拍（0.2Hz）**，80m 外降频 **20 秒一拍**（不完全暂停：
  远距动物本就 60m 外休眠不移动，降频只兜已在半径内/刷在半径内
  的目标，不空转扫全图）。每拍只查触发球
  `GetOverlappingActors`，不扫全图、不做射线。
- 未武装/已触发/有猎物/耗尽时定时器停掉，零开销。单拍至多
  触发一次。
- 占位视觉非白膜：旧木底板（继承 Mesh）+ 实例化绳圈
  （`UInstancedStaticMeshComponent` 12 珠串圈，一次 DrawCall）
  + 双木桩 + 诱饵团 + 猎物占位，灰黄低饱和末世染色，全部
  不投阴影。三态可视：武装=绳圈大张麻绳黄+诱饵可见；已触发=
  绳圈收拢拖偏+沾泥暗色+诱饵消失；有猎物=绳圈收紧+猎物占位
  显形（物种毛色/体型、微侧倾）；未武装=绳圈平摊灰麻；耗尽
  绳圈再压暗。状态变化时才重排实例，无每帧开销。蓝图指定正式
  网格的件不重排/不缩放/不染色，只做诱饵/猎物显隐。
- 交互盒与触发球分离：HitBox（140x140x90cm）Visibility Block
  供主角 Interact 射线命中，触发半径放大不扩大可点面。
  战斗按钮/物品栏布局不受本类影响。

## 交互与委托

`Interact(Interactor)` / `GetInteractPrompt()` 同尖刺陷阱签名。
优先级：有猎物->收获（`OnPreyHarvested` 无监听返回 false、
产出保留）；耗尽->广播 `OnRepairRequested`；未武装/已触发->
广播 `OnBaitRequested`；武装中返回 false。未耗尽的耐久修理走
建造 `RepairPiece`，不占交互。提示文案中文直写（如「收获猎物
（野兔）」「放诱饵武装捕兽陷阱（纤维 x2）」「捕兽陷阱已武装
（耐久 52/60）」「修理捕兽陷阱（已耗尽，耐久 0/60）」），
未接本地化表；放饵提示只显示首选诱饵（Fiber），Food 选项
由集成方在背包选择 UI 里给。

| 委托 | 时机 |
|---|---|
| `OnStateChanged(Trap, NewState)` | 每次状态变化 |
| `OnTrapTriggered(Trap, TriggerActor, Result)` | 触发（捕获/逃脱/束缚感染者） |
| `OnPreyCaptured(Trap, Species, Loot)` | 捕获成功（产出预读，本体移出前） |
| `OnPreyHarvested(Trap, Interactor, Result)` | 收获成功，产出包交集成方入包 |
| `OnBaitRequested(Trap, Interactor)` | 交互请求放饵（集成方扣费后回调） |
| `OnRepairRequested(Trap, Interactor)` | 交互请求修理（耗尽时） |
| `OnDurabilityChanged(Trap, NewDurability, Delta)` | 每次触发损耗（镜像建造记录用） |
| `OnTrapExhausted(Trap)` | 耐久耗尽 |

拆除保护（同畜牧围栏/储物箱非空拒拆口径）：`CanDemolish()` /
`GetDemolishBlockReason()` 已备，建造组件 `CanDemolishPiece`
查本口——陷阱里有捕获物/未收获产出（`HasPrey` 或产出清单
非空）时拒拆，原因「陷阱里还有猎物，先收获再拆除」，玩家
先收获再拆（防拆陷阱吞产出/读档重建复制）。**诱饵口径：
已武装有诱饵未触发可拆、诱饵不返还**（放饵时已消耗的
消耗品，同净水器滤芯；武装中无卸饵交互，拒拆会锁死陷阱），
拆除返还只走建造通用比例。长按拆除（预览起手+到点执行
复查）与建造面板短按两段确认（第一段预检+确认段复查）都
经 `CanDemolishPiece` 挡，`DemolishPiece` 内再兜底。空陷阱
（未武装/已触发）正常拆。被打塌/连锁坍塌是销毁不是拆除，
产出随陷阱消失、无返还（同储物箱坍塌口径）。

满包不吞（同畜牧围栏收获二选一）：① 收获前逐件查
`ULDInventoryComponent::CapacityFor`（`GetCapturedLoot()` 预读），
装不下别调 `TryHarvest`，产出留在陷阱；② 直接 `GrantItems`
入包，溢出进 `PendingOverflow` 暂存随存档落盘、腾位自动补发。

## 存档（✅ v26 已接入）

`FLDSnareTrapSaveData`（含结构版本 `StructVersion=1`、TrapId、
状态、耐久/上限、诱饵 Id、捕获物种与待收获产出清单）+
`ExportState/ImportState` 已备。集成方需：

1. `FLDWorldSaveData` 加 `TArray<FLDSnareTrapSaveData> SnareTraps`
   并升存档版本；旧档无此数组时陷阱保持关卡/建造初始状态
   （未武装、无猎物），不报错。
2. `ULDSaveSubsystem` 存档全图收集 `ExportState`（关卡预置与
   玩家自建同覆盖），读档在建造组件重生自建件之后按 `TrapId`
   对号 `ImportState`。TrapId 留空时 BeginPlay 按落点派生
   `SnareTrap_Built_<X>_<Y>`（同尖刺口径）。
3. 耐久镜像：活的 Actor Health 是权威源、建造记录 Health 是
   镜像，`OnDurabilityChanged` 时镜像回记录，写档时本数组
   Durability 与建造记录同值（同尖刺口径）。
4. 离线不结算捕获：Armed 状态读档后从原状态继续低频检查，
   离线期间不掷骰（防读档白捡猎物）。ImportState 已做坏档
   钳制（枚举越界/武装无诱饵/有猎物无产出均降级处理）。

## 集成待办清单（1/2/3/6 已完成，4/5 可选未做）

1. 建造表加 `SnareTrap` 行（配方建议见上）+ include 本头文件；
   自建件耐久镜像/拆除/修理的类判定纳入 `ALDSnareTrap`
   （参照 SpikeTrap 的 BindSpikeTrap 路径）。
2. 绑定 `OnBaitRequested`（扣 Fiber x2 或 Food x1 ->
   `TryPlaceBait`）、`OnRepairRequested`（扣材料 ->
   `RepairTrap`）、`OnPreyHarvested`（`GrantItems` 入包，
   满包口径见上）；主角 Interact 射线命中分发到本类
   `Interact`（同尖刺陷阱分发路径），HUD 提示读
   `GetInteractPrompt`。
3. 存档接入（见上节 1~3）；升存档版本时写迁移注释。
4. （可选）登记浆果物品 Id 后加进 `BaitOptions` + 补诱饵团
   颜色一档；放饵选择 UI 给 Fiber/Food(/浆果) 三选一。
5. （可选）关卡预置陷阱摆放（`bInitiallyArmed` 预置武装 +
   唯一 TrapId）；ghost 预览目前走基类占位盒（同尖刺），
   要实形预览需仿畜牧围栏加布局表。
6. Toast/音效接 `OnTrapTriggered`（三结果文案：捕获「陷阱捕获
   了猎物」/逃脱「猎物挣脱了陷阱」/束缚「感染者被陷阱束缚」，
   骨架文案待 HUD 集成时定稿）。

## 未验项

- ⚠️ 未编译：本机无 UE5。重点核对点：`TMap<TWeakObjectPtr<AActor>,
  float>` 作键的哈希支持、委托 `TArray<FLDItemAmount>` 参数
  （与 `FOnLDWildlifeDied` 同写法，预期可编）、
  `USphereComponent::InitSphereRadius/SetSphereRadius`、
  实例化网格 `ClearInstances/AddInstance` 在 Movable 下的
  运行时重排。
- 真机未验：捕获概率/半径/束缚数值手感、80m 降频下远处陷阱
  体验（动物 60m 休眠与陷阱判定半径的实际配合）、占位视觉
  三态在默认均衡档横屏下的可辨识度、触发球与动物胶囊
  ECC_Pawn 重叠是否如预期（动物/感染者胶囊通道以现有类为准，
  本类只按尖刺陷阱同口径设 Pawn Overlap）。
- 建造 ghost 预览形状、正式绳套网格/动画均未做（占位拼装）。

# 蚕架（养蚕缫丝）

> 状态：**主线集成已完成（存档 v48 批，2027-01-02）**：
> 物品表尾登记 SilkThread/SilkCloth（Resource/堆叠20）+图标
> 真生成 98→100 件三处清单同步、工作台配方 SilkClothFromSilk
> （蚕丝4+布料1→丝绸1，20秒，默认配方 70→71 条）、建造表
> SilkwormRack 行+ghost 12件实形+拆除守卫、主角 Interact
> 分发（破损修理>取丝满包不吞>投饲料失败全退）、存档升 v48
> SilkwormRacks 按 RackId 对号旧档<48整段跳过、关卡预置
> SilkwormRack_Camp_01 (900,-80,0) yaw180 空架+校验 FAIL+
> 重建保留。
> 本机无 UE 环境，**未编译验证**，数值均为骨架值待真机手玩调。
> 范式对齐：投料槽/破损/拆除/存档同织布机 `LDLoom`，
> 季节倍率/环境暂停/停产原因同蜂箱 `LDBeehive`。

## 1. 玩法闭环

建造四层蚕架 → 投饲料上层（蚕卵随饲料入架，一层一批，
四层并行）→ 按季节倍率结茧 → 蚕丝进仓 → 交互取丝入包 →
下游织丝绸（§6）。蚕不饿死/不冻死：冬季蚕卵休眠停产、
春来自动恢复（同蜂箱「长期资产」口径）；酸雨/寒潮/破损
暂停，进度保留、物品不丢。

**饲料口径**：物品表实查（`Systems/LDItemTypes.cpp`）**无
桑叶/树叶类物品**（只有 `Fiber` 纤维、`Herb` 草药），故
饲料暂用 `Fiber`（`FeedItemId` 配置）。主线日后若登记桑叶
物品，只改 `FeedItemId` 默认值，不改本类逻辑。不编造 Id。

## 2. 数值表

| 项 | 值 | 备注 |
|---|---|---|
| 建造造价 | 木板 `Plank`×6 + 纤维 `Fiber`×6 + 木材 `Wood`×4 | 木板做四层托盘、纤维编层垫绑扎、原木做立柱；三 Id 均实查物品表存在 |
| 耐久 | 160 | `SuggestedMaxHealth`，与发酵桶同档、高于蜂箱 140 |
| 蚕层数 | 4 层并行 | `MaxLayers`，同织布机 4 织位 |
| 每层饲料 | `Fiber`×4 | `FeedPerLayer` |
| 结茧周期 | 900 等效秒/批 | `CocoonCycleSeconds`；春夏约 15 分钟、秋约 30 分钟 |
| 每批产出 | 蚕丝 `SilkThread`×2 | `SilkPerBatch`；一满架（4 层）16 纤维 → 8 蚕丝 |
| 蚕丝仓 | 8 件 | `StoredSilkCapacity` = 一满架产出；满仓/仓位装不下整批 2 件时结成茧暂留本层，取丝腾位自动入仓，不拆批不吞料 |
| 破损线 | 耐久 ≤30%（≤48）暂停结茧 | `BrokenHealthFraction=0.3`，同织布机；投料/取丝照常，修好自动恢复 |
| 定时器 | 5 秒一拍（0.2Hz），空架停表 | 无 Tick；首拍随机错峰；暂停期保持跑表查恢复 |
| 交互距离 | 350cm | 同主角 `InteractRange`/织布机 |
| 视觉裁剪 | 6000cm | 远距只推进数值不刷层垫 |

季节倍率（读主角 `ULDSeasonComponent::GetCurrentSeason()`，
同蜂箱口径）：

| 季节 | 倍率 | 实际周期 |
|---|---|---|
| 春 | 1.0 | 约 900 秒 |
| 夏 | 1.0 | 约 900 秒（春夏正常） |
| 秋 | 0.5 | 约 1800 秒（半速） |
| 冬 | 0（恒定，无配置） | 蚕卵休眠停产不死亡；冬季投的层休眠等春 |

环境暂停：酸雨（`ULDAcidRainComponent::IsAcidRaining`）、
寒潮（`ULDColdSnapComponent::IsColdSnapActive`）暂停，
进度保留、恢复自动继续。普通雨不暂停（蚕架有顶框遮蔽，
不查天气系统）。找不到主角/组件按春季/无暂停兜底，不锁死
设施。停产原因优先级（`ELDSilkwormPauseReason`）：
空架 > 破损 > 冬季休眠 > 酸雨 > 寒潮 > 蚕丝仓满
（仓满只在无层推进时报；还有层结茧时整架仍算产出中）。

## 3. 集成点（已按此接线落地）

### 3.1 物品表登记（`Systems/LDItemTypes.cpp` 表尾追加，不重排、不升存档版）

```cpp
FLDItemDef& SilkThread = M.Add(TEXT("SilkThread"),
	MakeDef(TEXT("SilkThread"), TEXT("蚕丝"), ELDItemCategory::Resource, 20, 0.05f));
SilkThread.Description = FText::FromString(
	TEXT("蚕架上结茧缫出的蚕丝。细韧轻软，与布料一起织成丝绸。"));
SilkThread.Quality = ELDItemQuality::Uncommon;
```

材料类（Resource）、堆叠 20、0.05kg、不可食用、不腐
（腐败表不登记或登记 0 速率，与 Cloth 同口径）。图标
`T_Icon_SilkThread` 已真生成并同步三处图标清单（默认表
图标 98→100 件）。

### 3.2 建造表行（`Systems/LDBuildingComponent.cpp`，同蜂箱/织布机行式）

```cpp
#include "World/LDSilkwormRack.h" // 蚕架建造行/ghost 实形/拆除守卫

Add(TEXT("SilkwormRack"), TEXT("蚕架"), ELDBuildSnapType::Prop,
	ALDSilkwormRack::BuildCosts(),
	ALDSilkwormRack::SuggestedMaxHealth);
if (FLDBuildPieceDef* SilkwormRackDef = M.Find(FName(TEXT("SilkwormRack"))))
{
	SilkwormRackDef->PieceClass = TSoftClassPtr<ALDBuildPiece>(
		FSoftObjectPath(TEXT("/Script/LastDawn.LDSilkwormRack")));
}
```

拆除守卫（`CanDemolishPiece` 内，同烛台行式）：

```cpp
if (const ALDSilkwormRack* SilkwormRack = Cast<ALDSilkwormRack>(Actor->Get()))
{
	if (!SilkwormRack->CanDemolish())
	{
		OutReason = SilkwormRack->GetDemolishBlockReason();
		return false;
	}
}
```

ghost 实形（ghost 拼装分支内，同蜂箱行式）：

```cpp
if (GhostPieceId == FName(TEXT("SilkwormRack")) &&
	GhostActor->SetPreviewParts(
		ALDSilkwormRack::GetPlaceholderPartLayouts(),
		GhostMaterial.Get()))
{
	return;
}
```

### 3.3 主角交互分发（`LDPlayerCharacter`，同织布机分支式）

射线命中分支：绑 `OnSilkwormRackInteractRequested`
（AddUniqueDynamic）后调 `Rack->Interact(this)` 并 return，
不回落采集。处理函数分发优先级：破损修理 > 取丝 >
投饲料（与 `GetStatusText()` 文案一致）：

```cpp
// 取丝：先查容量再取，满包传 0 不吞货
const int32 Capacity = InventoryComp->CapacityFor(Rack->SilkItemId);
const int32 Taken = Rack->TryTakeSilk(Capacity, this);
if (Taken > 0)
{
	const int32 Leftover = InventoryComp->AddItem(Rack->SilkItemId, Taken);
	if (Leftover > 0) Rack->AddReadySilk(Leftover); // 入包剩余退回仓
}
// 投饲料：先扣包后投，失败全额退回
const int32 Cost = FMath::Max(Rack->FeedPerLayer, 1);
if (InventoryComp->CountItem(Rack->FeedItemId) >= Cost
	&& InventoryComp->RemoveItem(Rack->FeedItemId, Cost)
	&& !Rack->TryLoadFeed(this))
{
	InventoryComp->AddItem(Rack->FeedItemId, Cost);
}
```

反馈走 HUD 单槽 Toast（Normal 不弹窗），文案可直用
`Rack->GetInteractPrompt()`。战斗按钮/物品栏布局不受影响。

### 3.4 存档（并入下一存档版）

结构 `FLDSilkwormRackSaveData` 已定义在头文件（RackId/
位置/朝向/耐久/各层占用与剩余秒数/蚕丝仓量）。
`FLDWorldSaveData` 加 `TArray<FLDSilkwormRackSaveData>
SilkwormRacks` 并升存档版本；收集侧全图按 RackId 去重
`ExportState`，恢复侧**仅当 `LoadedSaveVersion >=` 该版且
数组非空**才按 RackId 对号 `ImportState`（**旧档整段跳过**，
蚕架保持关卡初始空架，不拿默认值覆盖活状态），恢复在建造
组件 `ImportFromSave` 之后。空架同样入档。离线不结算，
存剩余秒数本身。

### 3.5 关卡预置建议（`Tools/EditorScripts/create_main_level.py`）

实查已有预置坐标后选点：织布机 `Loom_Camp_01` 在
(900, -420)、地窖 `RootCellar_Camp_01` 在 (600, 0)、
烛台 (620, -380)。建议蚕架放织布机北侧纺织角：

```python
SILKWORM_RACK_CLASS_PATH = "/Script/LastDawn.LDSilkwormRack"
SILKWORM_RACK_PLACEMENTS = [
    ("SilkwormRack_Camp_01", (900.0, -80.0, 0.0), 180.0),  # 织布机北侧，正面朝营地中心
]
```

距最近预置件地窖 310cm、织布机 340cm，架体宽 152cm
（Y 向 -156~-4）与织布机（Y -515~-325）不重叠。空架开局，
label/tag 口径同织布机（`LD_SilkwormRack_<RackId>`）。
校验脚本 `ld_validate_camp01.py` 同步加一行（主线接）。

## 4. ghost 实形布局表（12 件）

`GetPlaceholderPartLayouts()` 本体与 ghost 共用，正面朝
+X，Cube 100cm 缩放口径。空架形状（不含层垫/蚕丝堆，
预览与实放一致）：

| 件 | 数量 | 位置/尺寸（cm） |
|---|---|---|
| 立柱 PostFL/FR/BL/BR | 4 | (±30, ±72, 75)，8×8×150 |
| 托盘 Tray0~Tray3 | 4 | (0, 0, 30/65/100/135)，68×152×5；Tray0 本体走继承 Mesh，ghost 整表拼 |
| 顶框侧梁 TopRailLeft/Right | 2 | (0, ±72, 152)，68×6×6 |
| 顶框前后梁 TopRailFront/Back | 2 | (±30, 0, 152)，6×150×6 |

非 ghost 动态件：4 层层垫（56×136×3，铺托盘上 4cm，
占用层才显；结茧中饲料灰绿/已结茧茧白/冬季休眠灰蓝/
破损灰褐）+ 蚕丝堆（架前，蚕丝仓非空才显）。占位色灰黄
低饱和末世染色，非白膜；无阴影、无碰撞（碰撞归 HitBox
80×160×160，只挡 Visibility + Pawn）。

## 5. 手机架构

Mobile Forward + Vulkan 口径下本类零新增渲染负载：
不开 Tick，0.2Hz 定时器、空架停表；无蚕实体/粒子/AI；
数值远距照常推进、视觉 6000cm 裁剪；占位件无阴影；
热降级静默、不弹窗（本类无任何弹窗/提示锁帧逻辑）。
默认均衡档与极致档行为一致（无画质分档开关）。

## 6. 下游：丝绸（SilkCloth，已落地）

二选一取**蚕丝+布料织丝绸**（不改织布机：织布机现为纤维
单料槽，加蚕丝模式要改其槽位口径；工作台配方零侵入）。
物品表表尾追加（同 §3.1 式）：`SilkCloth` 丝绸，
Resource、堆叠 20、0.15kg、Uncommon，
图标 `T_Icon_SilkCloth` 已真生成。配方（
`Systems/LDCraftingComponent.cpp`，同 BandageFromCloth 式，
绑工作台）：

```cpp
Add(TEXT("SilkClothFromSilk"), TEXT("丝绸"),
	FLDItemAmount(TEXT("SilkCloth"), 1),
	{ FLDItemAmount(TEXT("SilkThread"), 4),
	  FLDItemAmount(TEXT("Cloth"), 1) }, 20.f, TEXT("Workbench"));
```

折算：1 丝绸 = 4 蚕丝（= 半架产出、8 纤维饲料）+ 1 布料
（= 4 纤维织成），共 12 纤维当量 + 900 秒结茧 + 360 秒
织布等待，定位高级纺织材料（后续高级护甲内衬/游商高价
货由主线接，本线不预设）。蚕丝直用备选（若主线不想加
SilkCloth）：蚕丝×2 作高级绷带/缝合材料，配方主线定。

## 7. 未验项

- 未编译（本机无 UE 环境）：include/命名/接口已按织布机+
  蜂箱范式静态对齐，首次云构建时以编译结果为准。
- 接线已完成（见文首状态）；关卡预置脚本未在编辑器实跑
  落关卡，待构建机编译后跑脚本再校验。
- 数值骨架：饲料 4/层、900 秒、产 2、仓 8、造价、耐久
  160 均待真机手玩调；季节/酸雨/寒潮暂停待真机验。
- 占位视觉待真机截图验（层垫显隐/颜色、HitBox 防穿）。

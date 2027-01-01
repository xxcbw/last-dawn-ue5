# 石磨磨坊 LDMill（营地设施·谷物深加工）

> 状态：`Source/LastDawn/World/LDMill.h/.cpp` + 本文档，**待主线集成**（本批预计存档 v45）。本线只新建这三个文件，未改任何共享文件；设施类只依赖既有头文件（`LDBuildPiece`/`LDItemTypes`/`LDAcidRainComponent`/`LDSaveSubsystem`），新物品只引用 `FName("Wheat")`/`FName("Flour")` 字符串，主线集成时先登记物品再接交互。
> ⚠️ **未编译、未真机验**：本机无 UE5 环境，代码未编译验证、未打包、未装机实测；数值均为骨架值，待首次云构建出包后真机手玩调。

## 实查依据（设计前查证）

- **无谷物类物品**：`Systems/LDItemTypes.cpp` 默认表全量核查——无小麦/玉米/谷物/面粉/面包；只有通用种植线 `CropSeed`（作物种子）→ `Food`（食料）。故原料新增 `Wheat`、产出新增 `Flour`、食用出口新增 `Bread`，三者均不存在、无复用。
- **净水物品名**：`CleanWater`（净水，Consumable/堆叠 20/0.5kg/解渴 50）。
- **食物数值梯队**（饱食/回血）：食料 Food 35/0、烤食 CookedFood 60/5、烤鱼 CookedFish 55/5、烤蛋 RoastedEgg 55/5、肉干 DriedMeat 40/0、蜂蜜 Honey 45/5、熏肉 SmokedMeat 55/0、奶酪 Cheese 65/0、营地炖肉 HeartyStew 80/10、奶酪炖肉 CheeseStew 85/10；生食档生肉 RawMeat 15、生鱼 RawFish 12、鸡蛋 Egg 20、羊奶 SheepMilk 15（+解渴 25）。
- **腐败梯队**（/游戏小时，`LDFoodSpoilageComponent::DefaultTable`）：生肉 4.0、羊奶 3.0、鸡蛋 2.5、餐食 1.8、烤食/烤鱼/烤蛋 1.5、草药茶 1.0、食料 0.5、发酵酿 0.3、奶酪 0.15、肉干/鱼干 0.1、蜂蜜/熏肉 0.05、罐头 0.02、净水/盐 0.0。
- **模板设施**：奶酪压制架 `LDCheesePress`（v44 已集成）——造价 Plank×6+Stone×4+Scrap×2、耐久 160、4 压位并行、900 秒/批、成品仓 8、破损 ≤30% 停产、棚下普通雨不停/酸雨暂停、拆除非空拒拆、ghost 共用布局表、存档按 Id 对号旧档整段跳过。本类同形，差异：单盘排队（料斗队列）而非多槽并行。
- **种植线现状**：`LDCropPlot::TryPlant(SeedItemId, YieldItemId, YieldCount)` 已支持任意产出，但主角分发写死 `DefaultSeedItemId/DefaultYieldItemId`（CropSeed→Food）。加小麦种植需新增 WheatSeed 物品 + 播种选择分发，属另一批；本批小麦先走**游商库存 + 采集点**（见集成清单①），种植线后续接（CropPlot 本身不用改）。

## 玩法定位

小麦 `Wheat` 在石磨上磨成面粉 `Flour`，面粉加净水在篝火烘成面包 `Bread`。面粉不可直接吃（Resource 类），面包是这一链的食用出口。代价：2 份小麦换 1 份面粉、每批等 240 秒、占营地一块地；与奶酪压制架（畜牧保鲜链）并列为营地主食加工一环。只借末世生存磨粉/烘焙玩法，不抄素材。

## 数值表

| 项 | 值 | 说明 |
|---|---|---|
| 建造造价 `BuildCosts()` | 石头 Stone ×8 + 木板 Plank ×4 + 废铁 Scrap ×2 | 石头做上下磨盘与磨台、木板做架体/料斗/棚顶、废铁做转轴箍件与摇柄；中档加工设施（重于奶酪压制架 6/4/2、轻于玻璃工坊石 10+废铁 4） |
| 耐久 `SuggestedMaxHealth` | 220 | 石盘+木架，介于奶酪压制架 160 与玻璃工坊 320 之间 |
| 每批投料 `WheatPerBatch` | Wheat ×2 | 集成方扣包，`TryLoadWheat` 本身不扣背包 |
| 每批产出 `FlourPerBatch` | Flour ×1 | 2 份小麦磨 1 份面粉 |
| 研磨时长 `MillSecondsPerBatch` | 240 秒/批 | 研磨是机械活、快于压酪 900 秒发酵等待；约 1/5 个昼夜（一天 20 分钟口径） |
| 料斗 `HopperCapacity` | 12 份小麦排队 | = 6 批，满斗约 24 分钟磨完；投麦一次装满（偶数份），玩家可离场、回来收粉 |
| 面粉仓 `ReadyCapacity` | 8 份 | 仓余量装不下「仓内+在磨+排队产出」时限制可投麦量（满仓不吞料），先取面粉腾仓 |
| 普通雨 | **不暂停** | 自带棚顶、石磨在棚下作业，雨淋不到磨盘与面粉（与奶酪压制架同口径）；集成注入时不要把普通雨算进来 |
| 酸雨 | 暂停研磨 | 酸液溅入面粉整批报废；进度保留、不吞麦、酸雨停自动继续；投麦/取粉酸雨中照常。两路取或：集成注入 `bAcidRainPaused`（`SetAcidRainPaused`）或本类自查主角 `ULDAcidRainComponent::IsAcidRaining` |
| 破损线 `BrokenHealthFraction` | 耐久 ≤30% | 停产（暂停研磨、进度保留）且不许投新麦；修理回线以上自动恢复；取面粉照常 |
| 检查间隔 `CheckIntervalSeconds` | 5 秒（0.2Hz） | 无 Tick；空磨/磨成暂留停表零轮询，首拍随机错峰；暂停期间保持跑表查酸雨停/修理恢复 |
| 交互距离 `InteractRange` | 350cm | 与主角/奶酪压制架对齐 |
| 视觉裁剪 `VisualCullDistance` | 6000cm | 只裁上磨盘/麦堆刷新，数值远距照常推进 |

满仓细节：磨成那刻若面粉仓被外部注货塞满，面粉暂留磨盘（进度钳满、本批不释放，`HasFinishedPending()` 为真），停表等取货；取货腾仓后自动入仓并续磨下一批，不溢出不吞成品。正常投麦路径有 `GetMaxLoadableWheat()` 的产出预留，暂留只作外部注货塞满时的兜底。

新物品数值（对齐既有梯队、不膨胀）：

| 物品 | 类别/堆叠/单重 | 回血/饱食/解渴 | 腐败 | 依据 |
|---|---|---|---|---|
| Wheat 小麦 | Resource/50/0.1kg | 不可食 | 0.1 | 干谷物耐储，同肉干档；原料不直接吃防绕过加工链 |
| Flour 面粉 | Resource/20/0.3kg | 不可食 | 0.2 | 粉状怕潮虫、比整粒小麦易坏，介于发酵酿 0.3 与奶酪 0.15 之间；不可直接吃 |
| Bread 面包 | Consumable/20/0.35kg | 5/50/0 | 0.8 | 饱食 50 低于烤食 60/烤鱼 55（原料是可囤的谷物+净水、无狩猎风险），高于食料 35/肉干 40；回血 5 同烤食档；面包会变硬发霉，腐败 0.8 介于食料 0.5 与草药茶 1.0 之间——是现做现吃的主食、不是储备粮（储备粮定位留给奶酪/肉干/罐头） |

面包配方：**篝火**烘烤（不选工作台——烘烤要火，工作台是盐腌/组装站；与烤鱼/烤蛋/奶酪炖肉同站）。`Flour ×1 + CleanWater ×1 + Wood ×1`，10 秒，出 `Bread ×1`。净水机会成本（解渴 50）是这条链的真实代价，故面包饱食给到 50 不亏；木材同其他篝火配方口径。

## 接口清单

类 `ALDMill : ALDBuildPiece`，与奶酪压制架 `ALDCheesePress` 同形。

### 静态/建造
- `static TArray<FLDItemAmount> BuildCosts()` — Stone×8 + Plank×4 + Scrap×2
- `static constexpr float SuggestedMaxHealth = 220.f`
- `static const TArray<FLDPreviewPartLayout>& GetPlaceholderPartLayouts()` — 磨台+四立柱/横档/棚顶/下磨盘/料斗框布局表（本体与建造 ghost 共用；不含上磨盘/麦堆/面粉堆）
- `bool CanDemolish() const` — 料斗、磨盘、面粉仓皆空才可拆（非空拒拆防吞料吞货）
- `FString GetDemolishBlockReason() const` — 拆除被拒中文原因，可拆时为空串

### 交互/生产（本类不直接碰背包，集成方扣/入包）
- `bool Interact(AActor* Interactor)` — 距离内广播 `OnMillInteractRequested`，集成方按修理 > 取货 > 投麦优先级分发
- `FText GetStatusText() const` / `FText GetInteractPrompt() const` — HUD 状态行（破损修理 > 取货 > 满仓暂留 > 酸雨暂停 > 研磨中 > 投麦）
- `int32 GetMaxLoadableWheat() const` — 本次最多可投小麦（偶数；料斗余量与面粉仓产出预留取小；破损返回 0）
- `bool CanLoadWheat(FString& OutReason) const` — 投麦预检，`OutReason` 中文原因供 Toast；不查背包小麦量；酸雨/普通雨均可投麦
- `int32 TryLoadWheat(int32 Units, AActor* Interactor = nullptr)` — 装入料斗排队，**返回实际装入份数**（钳到 `GetMaxLoadableWheat` 并取整批）；集成方先 `RemoveItem(WheatItemId, 投量)` 原子扣除，差额全额退回。磨盘空闲立即开磨第一批
- `int32 TryCollectFlour(int32 MaxUnits, AActor* Interactor = nullptr)` — 取面粉，**返回实际取走份数**（仓空/满包传 0 返回 0 不吞成品）；集成方 `AddItem(FlourItemId, 返回值)`，入包剩余经 `AddReadyFlour` 退回；取货腾仓后暂留面粉自动入仓并续磨
- `int32 AddReadyFlour(int32 Units)` — 往面粉仓加面粉（入包剩余退回/调试注货），钳容量返回实际加入
- `void SimulateSeconds(float Seconds, bool bIgnorePauses = false)` — 快进模拟（酸雨/破损暂停照常生效，`bIgnorePauses=true` 假定无酸雨完好）
- `bool RefreshPauseState()` — 立即重查暂停（酸雨注入+自查+破损），修理后调用可即时恢复

### 环境注入（集成方调用）
- `void SetAcidRainPaused(bool bPaused)` / 属性 `bAcidRainPaused` — 酸雨暂停开关（**只注入酸雨、普通雨不注入**，棚下作业普通雨不停；直接写属性下一拍生效，Setter 立即生效）。本类同时自查主角酸雨组件，两路取或，集成未注入时也不漏停

### 查询
- `int32 GetHopperWheatCount() const`（料斗排队，不含在磨本批）、`bool HasCurrentBatch() const`、`float GetCurrentProgress01() const`（无本批 0）、`bool HasFinishedPending() const`
- `int32 GetReadyFlourCount() const`、`int32 GetFreeReadyCapacity() const`
- `bool IsBroken() const`、`bool IsAcidRainPaused() const`（注入或自查缓存；普通雨恒不暂停）、`bool IsPaused() const`（酸雨或破损；满仓暂留不算暂停）
- 属性：`WheatItemId = "Wheat"`、`FlourItemId = "Flour"`、`WheatPerBatch = 2`、`FlourPerBatch = 1`、`MillSecondsPerBatch = 240`、`HopperCapacity = 12`、`ReadyCapacity = 8`

### 存档
- `FLDMillSaveData ExportState() const` / `void ImportState(const FLDMillSaveData& Data)`
- 委托：`OnMillInteractRequested`、`OnWheatLoaded`、`OnFlourFinished`（入仓那刻广播，满仓暂留不广播）、`OnFlourCollected`、`OnPausedChanged`、`OnMillStateChanged`

### 存档结构 `FLDMillSaveData`
`MillId / Location / Rotation / Health（-1=未记录）/ HopperWheatCount（料斗排队）/ bHasCurrentBatch / CurrentProgressSeconds（0..240，无本批恒 0，=240 且占用=满仓暂留）/ ReadyFlourCount`。
- **旧档兼容（待集成 v45）**：`FLDWorldSaveData` 加 `TArray<FLDMillSaveData> Mills`；恢复侧仅当 `LoadedSaveVersion >= 45` 且数组非空才按 `MillId` 对号 `ImportState`，旧档整段跳过、磨坊保持关卡初始空磨，不拿默认值覆盖活状态。空磨同样入档防预置磨初始内容读档刷回。
- 恢复在建造组件 `ImportFromSave` 之后（自建磨按建造记录同坐标重生、派生同一 `MillId`：预置填 `Mill_Camp_01`，自建 BeginPlay 派生 `Mill_Built_<X>_<Y>`）。`ImportState` 不传送、只校验落点偏差并钳 Health/料斗/进度/仓量；不广播事件、不标脏。
- 离线研磨不结算：存进度秒数本身，读档后从原值继续。酸雨注入态不入档，读档后集成方重新注入（自查主角酸雨组件不依赖注入）。研磨推进不标脏，投麦/取粉标脏。

## 占位视觉

磨台走继承 Mesh（石灰黄染色、**非白兜底**，正式网格指定后不覆盖）；四立柱/横档/斜棚顶/下磨盘/料斗框为引擎 Cube 染色拼装常驻（灰黄低饱和，棚顶即普通雨不停的视觉依据）；上磨盘随本批占用显隐、转角随进度步进两圈（5 秒一拍，无 Tick 不连续转）；料斗麦堆随排队量显隐、堆高随份数略增、破损/酸雨暂停转灰；面粉堆随面粉仓显隐。无 Tick、无动态光、无阴影无碰撞（拼装件 `CastShadow=false`、碰撞归 HitBox），默认均衡档新增负载可忽略。

## 集成清单（主线照抄；本线未改共享文件）

### ① 新物品 Wheat / Flour / Bread 登记（`Systems/LDItemTypes.cpp` 表尾追加，不重排、不因物品行升存档版本；无新枚举，物品 Id 即 FName 字符串，与 Cheese 同口径）

```cpp
		// —— 小麦/面粉/面包（石磨磨坊 World/LDMill 谷物链，追加表尾；
		// 新 Id 旧档无此物、读档无碍）：Wheat 游商/采集来源，磨坊
		// 2 份磨 240 秒出 Flour x1，Flour+CleanWater+Wood 篝火烘
		// Bread（配方见 LDCraftingComponent Bread）。Wheat/Flour
		// 不可食（Resource），Bread 饱食 50/回血 5 低于烤食 60，
		// 腐败 Wheat 0.1/Flour 0.2/Bread 0.8 见
		// LDFoodSpoilageComponent。图标 T_Icon_Wheat/T_Icon_Flour/
		// T_Icon_Bread 待生成（三处清单同步）——
		FLDItemDef& Wheat = M.Add(TEXT("Wheat"),
			MakeDef(TEXT("Wheat"), TEXT("小麦"), ELDItemCategory::Resource, 50, 0.1f));
		Wheat.Description = FText::FromString(
			TEXT("晒干的小麦粒。生吃硌牙又难消化，拿到石磨磨坊磨成面粉，再加净水烘成面包才是正经吃法。"));
		Wheat.Quality = ELDItemQuality::Common;
		FLDItemDef& Flour = M.Add(TEXT("Flour"),
			MakeDef(TEXT("Flour"), TEXT("面粉"), ELDItemCategory::Resource, 20, 0.3f));
		Flour.Description = FText::FromString(
			TEXT("石磨磨出的粗面粉，带着麸皮。不能直接吃，加净水和面、篝火烘成面包；放久了怕潮怕虫。"));
		Flour.Quality = ELDItemQuality::Common;
		FLDItemDef& Bread = M.Add(TEXT("Bread"),
			MakeDef(TEXT("Bread"), TEXT("面包"), ELDItemCategory::Consumable, 20, 0.35f, 5.f, 50.f, 0.f, true));
		Bread.Description = FText::FromString(
			TEXT("面粉加净水在篝火旁烘的粗面包。顶饱、能当一顿正餐；放久了会变硬发霉，现做现吃最好。"));
		Bread.Quality = ELDItemQuality::Common;
```

腐败表（`Systems/LDFoodSpoilageComponent.cpp` `DefaultTable` 追加）：

```cpp
		MakeSpoilageDef(TEXT("Wheat"),      0.1f),        // 小麦（干谷物耐储，同肉干档；非生食）
		MakeSpoilageDef(TEXT("Flour"),      0.2f),        // 面粉（粉状怕潮虫，比整粒小麦易坏；非生食）
		MakeSpoilageDef(TEXT("Bread"),      0.8f),        // 面包（会变硬发霉，现做现吃主食，介于食料与草药茶之间；非生食）
```

小麦来源（本批先行，种植线后续）：游商库存 `LDWanderingTrader.cpp` 默认表加一行（价格对齐 Food 买 12/卖 5：原料便宜些，买 8/卖 3/库存 12）；采集点掉落表加 Wheat（权重由主线按既有采集口径定，本线不预设数值）：

```cpp
		StockRow(TEXT("Wheat"),                  8, 3, 12),
```

后续种植线（可选、另一批）：新增 WheatSeed 物品 + 主角播种分发按背包种子选 Yield（`TryPlant(TEXT("WheatSeed"), TEXT("Wheat"), 3)`），CropPlot 本身已支持、不用改。

### ② 建造表条目（`Systems/LDBuildingComponent.cpp`，仿 CheesePress 行；头文件区加 `#include "World/LDMill.h"`）

```cpp
	Add(TEXT("Mill"), TEXT("石磨磨坊"), ELDBuildSnapType::Prop,
		ALDMill::BuildCosts(),
		ALDMill::SuggestedMaxHealth);
	if (FLDBuildPieceDef* MillDef = M.Find(FName(TEXT("Mill"))))
	{
		MillDef->PieceClass = TSoftClassPtr<ALDBuildPiece>(
			FSoftObjectPath(TEXT("/Script/LastDawn.LDMill")));
	}
```

耐久写回分支（仿 CheesePress 的 `RefreshPauseState` 分支，建造组件写耐久处）：

```cpp
	else if (ALDMill* Mill = Cast<ALDMill>(LiveActor))
	{
		LiveActor->Health = Clamped;
		Mill->RefreshPauseState(); // 受损破损暂停研磨/修回即时恢复
	}
```

### ③ ghost 布局条目（`LDBuildingComponent.cpp` ghost 分发，仿 CheesePress 分支）

```cpp
	if (GhostPieceId == FName(TEXT("Mill")) &&
		GhostActor->SetPreviewParts(
			ALDMill::GetPlaceholderPartLayouts(),
			GhostMaterial.Get()))
	{
		return;
	}
```

### ④ 拆除守卫分支（`LDBuildingComponent.cpp` `CanDemolishPiece`，仿 CheesePress 分支）

```cpp
	if (const ALDMill* Mill = Cast<ALDMill>(Actor->Get()))
	{
		if (!Mill->CanDemolish())
		{
			OutReason = Mill->GetDemolishBlockReason();
			return false;
		}
	}
```

### ⑤ 主角 Interact 分发（`LDPlayerCharacter.cpp/.h`，仿 CheesePress：头文件加前置声明与 `HandleMillInteractRequested` 声明、cpp 加 `#include "World/LDMill.h"`）

射线命中分支（仿 CheesePress 分支，放在其后）：

```cpp
		if (ALDMill* Mill = Cast<ALDMill>(HitActor))
		{
			Mill->OnMillInteractRequested.AddUniqueDynamic(this, &ALDPlayerCharacter::HandleMillInteractRequested);
			Mill->Interact(this);
			return;
		}
```

处理函数（优先级：破损修理 > 取面粉 > 投小麦；满包不吞、失败全退）：

```cpp
void ALDPlayerCharacter::HandleMillInteractRequested(ALDMill* Mill, AActor* /*Interactor*/)
{
	if (!Mill || !InventoryComp) return;
	auto Toast = [this](const FText& Message)
	{
		if (APlayerController* PC = Cast<APlayerController>(GetController()))
		{
			if (ALDHUD* HUD = Cast<ALDHUD>(PC->GetHUD()))
			{
				if (HUD->TouchHUD)
				{
					HUD->TouchHUD->ShowToast(Message);
					return;
				}
			}
		}
		UE_LOG(LogTemp, Log, TEXT("[LastDawn][Mill] %s"), *Message.ToString());
	};
	// 单键优先级：破损修理 > 取面粉 > 投小麦（与磨坊 GetInteractPrompt 一致）
	if (Mill->IsBroken())
	{
		const bool bRepaired = Building
			&& Building->RepairActorPiece(Mill, FName(TEXT("Mill")));
		if (bRepaired) Mill->RefreshPauseState();
		Toast(FText::FromString(bRepaired
			? TEXT("石磨磨坊已修理，恢复磨粉")
			: TEXT("材料不足，石磨磨坊未修理（破损暂停磨粉）")));
		return;
	}
	if (Mill->GetReadyFlourCount() > 0)
	{
		const int32 Capacity = InventoryComp->CapacityFor(Mill->FlourItemId);
		const int32 Taken = Mill->TryCollectFlour(Capacity, this);
		if (Taken <= 0)
		{
			Toast(FText::FromString(TEXT("背包已满，面粉先留在磨坊面粉仓里")));
			return;
		}
		const int32 Leftover = InventoryComp->AddItem(Mill->FlourItemId, Taken);
		if (Leftover > 0)
		{
			Mill->AddReadyFlour(Leftover); // 入包剩余退回面粉仓，不吞货
		}
		SyncLegacyInventoryMirror();
		Toast(FText::Format(
			FText::FromString(TEXT("取出面粉 x{0}（加净水篝火烘面包）")),
			FText::AsNumber(Taken - Leftover)));
		return;
	}
	// 投麦：投量 = min(背包小麦, GetMaxLoadableWheat) 向下取整批；
	// 先预检再扣包，TryLoadWheat 少装时差额全额退回。酸雨/普通雨
	// 均可投麦（普通雨棚下照常磨、酸雨投后暂停等雨停）。
	FString Reason;
	if (!Mill->CanLoadWheat(Reason))
	{
		Toast(FText::FromString(Reason));
		return;
	}
	const int32 PerBatch = FMath::Max(Mill->WheatPerBatch, 1);
	const int32 Load = (FMath::Min(
		InventoryComp->CountItem(Mill->WheatItemId),
		Mill->GetMaxLoadableWheat()) / PerBatch) * PerBatch;
	if (Load < PerBatch)
	{
		Toast(FText::Format(
			FText::FromString(TEXT("磨粉需要小麦 x{0}（游商/采集获得）")),
			FText::AsNumber(PerBatch)));
		return;
	}
	if (!InventoryComp->RemoveItem(Mill->WheatItemId, Load))
	{
		return; // 计数与扣除之间背包被改：不扣不投
	}
	const int32 Loaded = Mill->TryLoadWheat(Load, this);
	if (Loaded < Load)
	{
		InventoryComp->AddItem(Mill->WheatItemId, Load - Loaded); // 差额退回，不吞麦
	}
	if (Loaded <= 0)
	{
		Toast(Mill->GetStatusText());
		return;
	}
	SyncLegacyInventoryMirror();
	Toast(FText::Format(
		FText::FromString(TEXT("已投小麦 x{0} 磨粉（约 {1} 秒/批，普通雨不停、酸雨暂停）")),
		FText::AsNumber(Loaded),
		FText::AsNumber(FMath::RoundToInt(Mill->MillSecondsPerBatch))));
}
```

环境注入（`LDGameMode.cpp` `SyncFacilityEnvironment`，仿 CheesePress 段；**只注入酸雨、普通雨不注入**；头文件区加 `#include "World/LDMill.h"`）：

```cpp
	for (TActorIterator<ALDMill> It(GetWorld()); It; ++It)
	{
		ALDMill* Mill = *It;
		if (Mill && !Mill->IsActorBeingDestroyed()
			&& Mill->bAcidRainPaused != bAcidRaining)
		{
			Mill->SetAcidRainPaused(bAcidRaining);
		}
	}
```

### ⑥ 存档字段与版本（v45；`LDSystemSaveData.h` 加字段、`LDSaveGameEx.h` 版本注释加 v45 行、`LDSaveSubsystem.cpp` 收集/恢复仿 CheesePress 段）

```cpp
	UPROPERTY() TArray<FLDMillSaveData> Mills; // v45，见上
```

收集侧守卫口径同奶酪压制架：全图 `ALDMill` 按 `MillId` 去重 `ExportState`，空 Id/重复跳过记日志，空磨同样入档。恢复侧旧档整段跳过守卫（判定用迁移前 `LoadedSaveVersion`，恢复在建造 `ImportFromSave` 之后）：

```cpp
	if (LoadedSaveVersion >= 45 && !World.Mills.IsEmpty())
	{
		// 按 MillId 对号 ImportState（仿 CheesePresses 恢复段）；
		// 旧档 <45 整段跳过，磨坊保持关卡初始空磨，不拿默认值
		// 覆盖活状态，之后写档开始捕获。
	}
```

存档审计脚本 `Tools/Audit/audit_save_symmetry.py` 同步加 `("Mills", "石磨磨坊")` 一行（仿 CheesePresses 行）。

### ⑦ 关卡预置点位 + 校验条目

选点（实查 `create_main_level.py` 既有预置坐标后选位）：营地南侧食品加工带——奶酪压制架 (150,-1250)、储水罐 (-180,-1050)、羊栏中心 (60,-1480) 占 X -90~210、木箱 (420,-1280)/(520,-1210)、净水器 (820,-1480)、雨水收集器 (1080,-1280)。建议 **(480,-1480) yaw=90**（羊栏东侧空地、南墙边一排，与奶酪压制架同带；距羊栏东缘 270cm、距净水器中心 340cm、距木箱 (420,-1280) 约 209cm，磨体半宽约 85cm 不重叠，正面朝营地中心 +Y）。集成时以关卡脚本实际占地复核为准。

`create_main_level.py` 仿 `CHEESE_PRESS_PLACEMENTS` 加：

```python
MILL_CLASS_PATH = "/Script/LastDawn.LDMill"
MILL_PLACEMENTS = [
    ("Mill_Camp_01", (480.0, -1480.0, 0.0), 90.0),  # 羊栏东侧，正面朝营地中心
]
```

并同步：摆放函数（label=`LD_Mill_<MillId>`、tag 含 `LD_Mill` 与 label 本身、写 `mill_id` 属性）、`ld_validate_camp01.py` EXPECTED 加：

```python
    "mill_class": "LDMill",
    "mill_ids": ["Mill_Camp_01"],
    "mill_label_prefix": "LD_Mill_",
```

`ld_generate_camp01.py` 保留名单加类名 `"LDMill"` 与 label 前缀 `"LD_Mill_"`（仿 LDCheesePress 两处）。

### ⑧ 面包配方（`Systems/LDCraftingComponent.cpp` 表尾追加，仿 CheeseStew 行）

```cpp
		Add(TEXT("Bread"), TEXT("面包"), FLDItemAmount(TEXT("Bread"), 1),
			{ FLDItemAmount(TEXT("Flour"), 1), FLDItemAmount(TEXT("CleanWater"), 1), FLDItemAmount(TEXT("Wood"), 1) }, 10.f, TEXT("Campfire"));
```

选篝火理由：烘烤要火；与烤鱼/烤蛋/奶酪炖肉同站同时长量级（6~15 秒）。不给餐食增益（面包是主食不是餐食，增益留给炖肉/鱼汤档）。

### ⑨ 图标生成清单新增条目（三处同步，仿 CheeseStew/CannedMeat 口径）

- `Tools/generate_item_icons.py`：加 `Wheat`/`Flour`/`Bread` 三行（麦穗束/面粉袋/粗面包，灰黄低饱和末世色、与既有图标同风格同尺寸规格）
- `Tools/EditorScripts/import_item_icons.py` `CATALOG` 表尾加 `"Wheat", "Flour", "Bread",`
- `Tools/EditorScripts/run_all_setup.py` 图标清单同步加三件；默认表图标计数 90 → 93，相关注释计数一并更新
- 资产约定路径 `/Game/UI/Icons/T_Icon_Wheat`、`T_Icon_Flour`、`T_Icon_Bread`（`MakeDef` 按约定自动预填软引用，无需手填）

### 可选未做

任务/图鉴（首次投麦/收粉/烘面包成就接 `OnWheatLoaded/OnFlourFinished` 委托）、小麦种植线（见①）、面包餐食增益——均由主线按既有口径决定，本类不预设。

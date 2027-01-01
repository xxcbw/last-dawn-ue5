# 堆肥箱（有机废料 → 有机肥 → 作物施肥加速）

> 状态（2027-01-01 三系统集成批）：C++ 本体完成
> （`World/LDCompostBin.h/.cpp`）；**集成已接**（Fertilizer
> 物品行+图标 87 件、建造表 CompostBin 行+ghost 实形、主角
> 交互分因分发、拆除守卫、存档升 v39、作物 ApplyFertilizer
> 施肥接口+主角兜底施肥，§5 清单除 §5.9 关卡预置外均已落；
> §5.8 腐败优先扣除主角一行已接通（投料扣包走
> ConsumeOldestFirst 同种类先扣最快腐败）；**未编译、无 APK、真机未验**
> （本机无 UE 环境）。数值均为骨架值，待真机手玩调。

## 1. 玩法闭环

腐败食物/有机废料 → 堆肥箱投料 → 发酵等待 → 取有机肥 →
给生长中的作物施肥 → 生长加速：

1. 在建造面板造「堆肥箱」（建议造价：木板 Plank x6 + 纤维
   Fiber x4，耐久 140，见 §5；建造表待登记）。
2. 走近堆肥箱按交互键投料一件有机物，按点数折算进料仓
   （料仓上限 24 点）：生肉 RawMeat / 生鱼 RawFish 各 3
   点，食料 Food / 烤食 CookedFood / 烤鱼 CookedFish /
   兽骨 Bone 各 2 点，纤维 Fiber / 鸡蛋 Egg 各 1 点。投
   后超料仓上限整件拒绝、不部分吞件。以上 Id 均实查物品
   表（`Systems/LDItemTypes.cpp`）存在；草药 Herb 是药品
   原料不收，防误投。点数表在 `InputPointTable`（默认
   `DefaultInputPoints()`），蓝图可改。
3. 料仓点数够一轮（6 点）自动开始堆肥：**900 秒**消耗 6
   点产 1 份有机肥进成肥仓（容量 8 份）。点数不足 6 点
   不启动、提示文案明说还差几点；成肥仓满暂停堆肥、进度
   与点数保留，取走有机肥后自动继续，不溢出不吞料。满
   料仓 24 点连堆 4 份约 60 分钟。
4. 有成肥时交互键优先取肥；满包/超重取 0 份、成肥留箱不
   吞，容量够多少取多少。料仓有点数或成肥仓非空时拒绝
   拆除（先取空、等堆完取空再拆）。
5. 有机肥对生长中的作物使用：生长速率 **x1.5**、持续
   1200 秒（一份覆盖一茬：默认生长 1200 秒，播种时施肥
   约 800 秒成熟，省约 400 秒）。接线见 §4——**作物地块
   目前没有施肥入口**，需主线加最小接口后才成立。

单一交互键优先级：取肥 > 投料 > 料仓满提示（本类
`GetSuggestedInteractAction()` 分因判定，`GetInteractPrompt`
文案与之同一判定不漂移）。全部反馈走 HUD Toast Normal，
不弹窗；战斗按钮常驻、物品栏布局不受影响。

定位：腐败档食物此前吃下有感染风险、游商拒收、伙伴犬拒
食，只能丢弃；堆肥箱给它一个出口，同时给菜园一个加速来
源。投料优先序建议按腐败速率从快到慢选（生鱼 4.5 > 生
肉 4.0 > 鸡蛋 2.5 > 烤食/烤鱼 1.5 > 食料 0.5 > 兽骨/纤
维不腐），见 §5.4。同一种类内先扣最快腐败的那批：新鲜
度按背包格平行数组记在腐败组件（整堆加权值、非逐件），
`ULDFoodSpoilageComponent::ConsumeOldestFirst(ItemId, Count)`
按新鲜度升序逐格扣（替代不按新鲜度选格的背包
`RemoveItem`），主角投料扣包换这一行即接通，见 §5.8；
跨种类优先序不变（仍按腐败速率选 Id，不跨种类比新鲜
度）。

## 2. 数值表（骨架值）

| 项 | 值 | 依据 |
|---|---|---|
| 建造造价 | 木板 6 + 纤维 4，耐久 140 | 板条箱体+绑扎透气层、无废铁；高于晾晒架 4+4/120，低于发酵桶 6+2+2/160 |
| 投料点数 | 生肉/生鱼 3，食料/烤食/烤鱼/兽骨 2，纤维/鸡蛋 1 | 高氮易腐价值高；骨粉本就是肥料；纤维凑点保底 |
| 料仓/成肥仓 | 24 点 / 8 份 | 料仓 = 4 轮产出量；成肥仓 = 两满料仓产出（同发酵桶两满桶口径） |
| 一轮 | 6 点 + 900 秒 → 有机肥 1 份 | 如 2 件生肉或 6 件纤维；约 0.75 昼夜，慢于发酵 480 秒/批，堆肥是慢工 |
| 施肥效果 | 生长 x1.5、持续 1200 秒、一茬一份不可叠 | 默认生长 1200 秒 → 约 800 秒成熟；与温室庇护倍率连乘（冬季温室+施肥净 2.25） |
| 有机肥物品（待新增） | Resource、堆叠 20、0.3kg、Common、不可食用 | 见 §5.1；不腐败，不登记腐败表 |

## 3. 手机架构口径

- 无 Tick：仅料仓点数够一轮（>=6 点）时跑 5 秒一拍
  （0.2Hz）定时器，首拍随机错峰；空箱/点数不足一轮停表
  零轮询（只有成肥待取也停表）。数值远距照常推进，距离
  裁剪只裁视觉刷新（土堆高度/颜色，`VisualCullDistance`
  6000cm，交互强刷）。
- 占位视觉：底座引擎 Cube 木台板 + 木褐染色，四角柱/前
  后左右三行板条（留缝透气）/后半箱盖/正面取肥小门引擎
  Cube 染色拼装（灰黄低饱和，不白膜）；土堆色罩随料量
  升降（空箱隐藏），颜色 = 状态提示（堆肥中橄榄褐 / 有
  成肥待取深褐）。蓝图指定正式网格后不覆盖不染色（拼装
  件恒染色）。本体拼装与 ghost 预览共用
  `GetPlaceholderPartLayouts()` 布局表（21 件，同蓄电池
  组口径）。
- 堆肥进度推进不标脏（防自动存周期写盘）；投料/取肥标脏
  合并自动存。
- 默认均衡档不新增常驻负载：空箱零开销，堆肥中每箱
  0.2Hz 几次整数/浮点比较。静默降级、无弹窗提示。

## 4. 与作物施肥的接线方案

实查 `World/LDCropPlot.h/.cpp`：**没有施肥/生长倍率的通
用入口**。唯一的生长倍率登记是温室庇护
`SetGreenhouseShelter(Source, GrowthMultiplier, bFrostImmune,
MoistureMultiplier)`，但它是单槽登记（后登记者覆盖先登
记、按 Source 对号注销、源失效按露天），借它做施肥会与
温室互相覆盖/注销，且施肥是限时消耗品、庇护是持续登记，
语义不合，**不要借用**。

主线需给 `ALDCropPlot` 加的最小接口（约 40 行，含存档
字段）：

```cpp
// LDCropPlot.h 公共区（SetGreenhouseShelter 旁）
// 施肥：仅生长中（Seed/Sprout）可施，已施肥返回 false
// 不叠加（集成方据此不扣肥）；倍率钳 1..3、时长为真实
// 秒，剩余时长只在生长推进时消耗（缺水停长/成熟不耗）。
UFUNCTION(BlueprintCallable, Category = "Crop|Fertilizer")
bool ApplyFertilizer(float GrowthMultiplier, float DurationSeconds);
UFUNCTION(BlueprintPure, Category = "Crop|Fertilizer")
bool IsFertilized() const { return FertilizerRemainingSeconds > 0.f; }
UFUNCTION(BlueprintPure, Category = "Crop|Fertilizer")
float GetFertilizerRemainingSeconds() const { return FertilizerRemainingSeconds; }

// LDCropPlot.h 私有区（温室庇护登记旁）
float FertilizerGrowthMultiplier = 1.f;
float FertilizerRemainingSeconds = 0.f;

// FLDCropPlotSaveData 尾部追加（旧档无此字段反序列化为
// 默认值 1/0 = 未施肥，与旧档实际状态一致，不整段跳过
// 地块恢复，同 FrostSeconds 口径）
UPROPERTY() float FertilizerGrowthMultiplier = 1.f;
UPROPERTY() float FertilizerRemainingSeconds = 0.f;
```

```cpp
// LDCropPlot.cpp
bool ALDCropPlot::ApplyFertilizer(float GrowthMultiplier, float DurationSeconds)
{
	if ((Stage != ELDCropStage::Seed && Stage != ELDCropStage::Sprout)
		|| IsFertilized() || DurationSeconds <= 0.f)
	{
		return false;
	}
	FertilizerGrowthMultiplier = FMath::Clamp(GrowthMultiplier, 1.f, 3.f);
	FertilizerRemainingSeconds = DurationSeconds;
	ULDSaveSubsystem::MarkDirty(this); // 施肥动了背包与地块状态
	RefreshVisual(); // 可选：土垄占位色加深提示已施肥
	return true;
}
```

`StepGrowth` 生长倍率连乘段（`RateMultiplier` 算完、乘进
`GrowthProgress01` 之前）插入：

```cpp
	if (FertilizerRemainingSeconds > 0.f)
	{
		RateMultiplier *= FMath::Clamp(FertilizerGrowthMultiplier, 1.f, 3.f);
		FertilizerRemainingSeconds = FMath::Max(
			FertilizerRemainingSeconds - DeltaSeconds, 0.f);
		if (FertilizerRemainingSeconds <= 0.f)
		{
			FertilizerGrowthMultiplier = 1.f;
		}
	}
```

（该段在缺水停长 return 之后、成熟 return 之后，天然实现
「缺水/成熟不消耗肥效」。）另需在 `TryPlant` 成功、
`TryHarvest` 成功、`ClearWithered`、`ResetPlot` 四处清
`FertilizerGrowthMultiplier = 1.f; FertilizerRemainingSeconds
= 0.f;`（新一茬不继承上一茬肥效），`ExportState`/
`ImportState` 对称读写两个新字段（Import 时倍率钳 1..3、
剩余钳 >=0）。

主角侧施肥触发（不改 `ALDCropPlot::Interact` 分发）：地块
生长中且不缺水时 `Plot->Interact(this)` 返回 false 无动
作（实查头文件口径），主角作物分支在此兜底施肥，缺水时
仍先浇水、成熟仍先收获，优先级天然成立：

```cpp
// LDPlayerCharacter.cpp 作物分支，Plot->Interact(this) 改为：
const bool bHandled = Plot->Interact(this);
if (!bHandled && InventoryComp
	&& (Plot->GetStage() == ELDCropStage::Seed
		|| Plot->GetStage() == ELDCropStage::Sprout)
	&& !Plot->IsFertilized()
	&& InventoryComp->CountItem(TEXT("Fertilizer")) > 0)
{
	if (InventoryComp->RemoveItem(TEXT("Fertilizer"), 1)
		&& Plot->ApplyFertilizer(1.5f, 1200.f))
	{
		SyncLegacyInventoryMirror();
		// Toast「已施肥，生长加快」（走既有 ShowToast 通道）
	}
	else
	{
		InventoryComp->AddItem(TEXT("Fertilizer"), 1); // 退回不吞肥
	}
}
return;
```

可选增强（不在最小接口内，主线自定）：施肥同时收获产出
+1（需改 `TryHarvest` 产出包）；地块提示文案显示「已施
肥 x1.5」；背包选中施肥而非走近地块交互。

## 5. 集成清单（2027-01-01 三系统集成批已按单接入；§5.8 腐败优先扣除已接通、§5.9 未做，见文末）

1. **物品行新增（先做，否则取肥入包被拒）**：
   `LDItemTypes.cpp` DefaultDefs 尾部追加（不重排、不升
   存档版本，同 DriedMeat 口径）：
   ```cpp
   FLDItemDef& Fertilizer = M.Add(TEXT("Fertilizer"),
       MakeDef(TEXT("Fertilizer"), TEXT("有机肥"), ELDItemCategory::Resource, 20, 0.3f));
   Fertilizer.Description = FText::FromString(
       TEXT("堆肥箱里发酵成的有机肥。走近生长中的作物按交互键施肥，生长加快。"));
   ```
   图标 `T_Icon_Fertilizer.png` 需在
   `Tools/generate_item_icons.py` 加绘制器真生成、
   `Tools/EditorScripts/import_item_icons.py` CATALOG 加
   一行，并同步全工程图标计数（三系统同批现 87 件，含
   `LDItemTypes.h/.cpp` 注释、README、Docs/AssetManifest.md
   等计数处）。可选：`LDItemTypes.h` 的 `LDItems` 命名空
   间加 `FertilizerItemId()` 唯一口径 helper（同
   GasCanItemId 口径），主角/堆肥箱引用它替代字面量。
   不登记腐败表（不腐败）。
2. **建造表登记**：`ULDBuildingComponent::DefaultDefs` 尾
   部加 `CompostBin` 行（仿 FermentBarrel 行）：名称「堆
   肥箱」、`ELDBuildSnapType::Prop`、造价引用
   `ALDCompostBin::BuildCosts()`（木板 Plank x6 + 纤维
   Fiber x4）、耐久 `ALDCompostBin::BuildMaxHealth`
   （140），PieceClass 显式指
   `FSoftObjectPath(TEXT("/Script/LastDawn.LDCompostBin"))`；
   include `World/LDCompostBin.h`。
3. **ghost 实形**：`ULDBuildingComponent::ApplyGhostMesh`
   加一分支（仿蓄电池组）：`GhostPieceId ==
   ALDCompostBin::BuildPieceId && GhostActor->SetPreviewParts(
   ALDCompostBin::GetPlaceholderPartLayouts(),
   GhostMaterial.Get())` 时 return，拼装失败落占位盒。
4. **主角交互分支**：`ALDPlayerCharacter::Interact()` 射
   线分支在发酵桶/晾晒架分支旁加 `Cast<ALDCompostBin>`：
   先 `Bin->OnCompostInteractRequested.AddUniqueDynamic(...)`
   绑 `HandleCompostInteractRequested`（头文件加 UFUNCTION
   声明、cpp include `World/LDCompostBin.h`），再
   `Bin->Interact(this)` 并 return。处理函数按
   `Bin->GetSuggestedInteractAction()` 分发：
   - `TakeFertilizer`：`CapacityFor(Bin->FertilizerItemId)`
     预检 → `TryTakeFertilizer(容量, this)` → `AddItem`
     入包、剩余 `AddReadyFertilizer` 退回；取 0 份 Toast
     「背包已满，有机肥先留在堆肥箱里」。
   - `LoadOrganic`：按优先序 RawFish → RawMeat → Egg →
     CookedFood → CookedFish → Food → Bone → Fiber 选第
     一件「背包有且点数装得下料仓空位」的有机物（点数查
     `Bin->GetCompostPointsFor(Id)`、空位查
     `Bin->GetFreePoints()`），扣包后 `TryLoadItem`，失
     败全额退回；一件都选不出时分因 Toast（背包无有机物
     / 剩的有机物点数装不下料仓空位）。单次交互投一件
     （同晾晒架口径）；若主线嫌纤维凑点按键太多想连投至
     满，须先接 §5.8 的腐败优先扣除，防一键把新鲜食料
     全倒进箱。
   - `BinFull`：Toast「堆肥箱料仓已满，等堆肥完成」带当
     前轮进度。
   成功后 `SyncLegacyInventoryMirror()` + Toast（Normal
   不弹窗，文案可带料仓点数/还差几点）。
5. **拆除守卫**：`CanDemolishPiece` 加堆肥箱分支（仿发酵
   桶分支）：Cast 到 `ALDCompostBin` 后查 `CanDemolish()`，
   非空拒绝并给文案（「堆肥箱里还有有机物或有机肥，先取
   肥并等堆肥完成再拆除」）。Actor 未生成时按可拆处理，
   口径同发酵桶。
6. **存档落盘**（升版由主线定，本批不擅自升）：结构
   `FLDCompostBinSaveData` 已定义在 `World/LDCompostBin.h`
   （BinId / Location / Rotation / Health / CompostPoints /
   ReadyFertilizer / ProgressSeconds），`ExportState`/
   `ImportState` 已实现且字段对称。主线在
   `LDSystemSaveData.h` 的 `FLDWorldSaveData` 尾部加
   `TArray<FLDCompostBinSaveData> CompostBins` 并 include
   `World/LDCompostBin.h`（仿 DryingRacks v38 并入）；
   `LDSaveSubsystem` 收集侧全图
   `GetAllActorsOfClass(ALDCompostBin::StaticClass(), ...)`
   逐箱守空 Id/重复 Id 只捕获第一座 `ExportState()`；恢
   复侧守卫 `LoadedSaveVersion >= 集成所升版本`（旧档整
   段跳过、箱保持初始空箱），在建造组件 ImportFromSave
   之后按 BinId 对号 `ImportState`，跳过
   `IsActorBeingDestroyed` 的旧自建件。离线堆肥不结算
   （存进度本身，读档从原值继续）。
7. **作物施肥接口**：按 §4 给 `ALDCropPlot` 加最小接口 +
   存档字段 + 主角作物分支兜底施肥。未接此步前有机肥只
   能取进背包、无处可用，集成顺序建议与 §5.1/5.4 同批。
8. **腐败优先消耗（接口已备，待主角一行接线）**：新鲜度
   数据模型是按格平行数组（腐败组件 `BackpackSet.Freshness`
   与背包格同下标、整堆加权值，非按物品 Id 聚合、非逐
   件），故「先扣最快腐败」= 同 Id 格子按新鲜度升序扣。
   接口已落在 `Systems/LDFoodSpoilageComponent.h/.cpp`：
   `bool ConsumeOldestFirst(FName ItemId, int32 Count)`
   （原子性同 `RemoveItem`：不足不扣任何；排序 = 无耐久
   格优先 → 新鲜度低者优先（未追踪 -1/非易腐按新鲜 100
   排最后）→ 同新鲜度靠后格优先保快捷栏；逐格走背包
   `RemoveFromSlot`，变化委托/溢出补入/标脏同路，不进存
   档格式变更）与查询
   `int32 FindMostSpoiledBackpackSlot(FName ItemId)`。
   主线只需改 `LDPlayerCharacter.cpp`
   `HandleCompostInteractRequested` 投料扣包一行
   （现 `if (!InventoryComp->RemoveItem(InputId, 1))`）为：
   ```cpp
   const bool bConsumed = FoodSpoilage
       ? FoodSpoilage->ConsumeOldestFirst(InputId, 1)
       : InventoryComp->RemoveItem(InputId, 1);
   if (!bConsumed) { return; }
   ```
   并把该处「RemoveItem 不按新鲜度选格」注释同步更新。
   既有行为不回退：投料点数、装不下跳选下一件、无料/
   装不下分因 Toast、投料失败退回均不变；兽骨/纤维非易
   腐（新鲜度恒 -1）退化为 `RemoveItem` 的后排优先。
   已知小缺口：投料失败退回走 `AddItem(InputId, 1)` 按新
   鲜件入包，退回的腐败件会被洗白（点数已预检、正常走
   不到失败分支，影响可忽略；要精确退回需扣前记
   `GetSlotFreshness(FindMostSpoiledBackpackSlot(InputId))`
   再交接，主线自定）。接线前投料扣的仍是后排格、未必
   是腐败件，如实标注不假装。
9. **关卡预置（可选）**：`create_main_level.py` 幂等摆 1
   座预置箱于营地菜园旁空地，`BinId = CompostBin_Camp_01`，
   空箱开局；校验脚本同步登记。玩家自建箱不依赖此步。

未改：`LDCraftingComponent`（堆肥是投料制设施加工，不加
即时配方——加了会绕过堆肥箱与等待，同发酵/晾晒口径）、
物品表、建造表、存档文件、主角、作物地块、EditorScripts、
公众 v58、网页版。

## 6. 未验项（如实）

- 未编译（本机无 UE）、无 APK、真机未验：交互射线命中、
  建造放置 Spawn 本体、ghost 实形预览、Toast 显示、占位
  拼装比例（板条/土堆/取肥小门）均待首次编译 + 真机横屏
  截图验收。
- 集成五件（物品行/建造表+ghost/主角分发/拆除守卫/存档
  v39）与作物施肥接口已接（代码层）；投料-堆肥-取肥-施肥
  数值环待首次编译+真机验证。§5.8 腐败优先扣除接口
  `ConsumeOldestFirst` 已备（腐败组件侧、未编译），只差
  主角投料扣包一行换调用，接线前投料扣的未必是腐败
  件；§5.9 关卡预置箱未接（玩家自建不依赖）。
- 数值（点数表、900 秒/轮、施肥 x1.5）为骨架值，待真机
  手玩回校：重点看有机肥产出速度是否跟得上菜园茬口、投
  料单件按键次数是否繁琐。

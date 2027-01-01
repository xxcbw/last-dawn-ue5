# 榨油坊（ALDOilPress）

营地加工设施：作物种子冷榨食用油。代码
`Source/LastDawn/World/LDOilPress.h/.cpp`，口径与玻璃工坊
（`LDGlassworks`，存档 v44 已集成）一致：不开 Tick、5 秒
一拍定时器（仅压榨中跑表）、本类不直接碰背包（交互广播
委托、集成方扣包/入包后回调）、满仓不吞料、满包取货不吞
成品、破损停工、拆除守卫、占位拼装非白膜、ghost 共用
布局表。天气口径与玻璃工坊不同：**普通雨不减速、酸雨
暂停**（冷榨无火无炉温、坊体带顶棚；酸雨混入油料整批
报废故暂停）。

⚠️ 未编译验证（本机无 UE 环境），数值均为骨架值待真机手玩调。
**本批只落设施类 + 本文档，未集成**：食用油物品未登记、
建造表无 OilPress 行、主角无分发分支、存档未升 v45、
关卡无预置。下列清单为集成依据，逐项可照抄。

## 实查依据（既有物品）

- 油/燃料/油脂类：物品表（`Systems/LDItemTypes.cpp`）只有
  汽油桶 `GasCan`（Misc/堆叠 5/4kg，摩托燃料，工作台
  废油提炼 + 游商常售）——不可食用、不可榨，**不复用**；
  无动物油脂/植物油/脂肪掉落物品。产出新增 `CookingOil`。
- 可榨原料：只有作物种子 `CropSeed`（Resource/堆叠 50/
  0.05kg；来源：草药育种配方 Herb x2 -> CropSeed x2、
  作物收获返种 SeedReturnCount 1、游商常售）。无坚果/
  种子类其他物品。原料定 CropSeed，榨油与播种抢同一
  原料即机会成本。
- 下游既有系统：篝火配方站 `Campfire`（烤鱼 CookedFish
  生鱼 1+木 1/6s、饱食 55 回血 5；烤食 CookedFood 饱食
  60）；燃烧瓶 `Molotov` 随身配方 Fiber 2 + GasCan 1 ->
  3 瓶；烛台双燃料已接通（蜂蜡/食用油共享仓 6 份，
  油 720 秒/份，见 Docs/CandleStand.md）。
- 吸引先例：篝火光 0.30、玻璃工坊炉火 0.18、土窑 0.15、
  烛台 0.10，均在 `ULDLightAttractionComponent` 扫描取
  max 不叠加。油脂气味定 0.06（弱于一切明火）。

## 定位与配方

- 投料：作物种子 `CropSeed` x3（物品表已有）。
- 产出：食用油 `CookingOil` x1（**新物品待登记**，本类只
  引用 `FName("CookingOil")`；登记前压榨产出入包会因无
  定义被拒，集成时先登记物品再开玩法）。
- 单槽一批（选单槽不做多槽排队）：压榨中不可加料续批、
  不可中途取料/退料，与玻璃工坊单炉一批同口径。

## 玩法与数值表

| 项 | 值 | 说明 |
|---|---|---|
| 建造造价 `BuildCosts()` | 木板 Plank x8 + 废铁 Scrap x3 + 石头 Stone x2 | 木架压梁/槽体 + 废铁螺杆压盘 + 石压重磨盘（Id 实查存在） |
| 耐久 `SuggestedMaxHealth` | 200 | 木石机械件，与熏肉架 200 同档、织布机 180 之上、石砌玻璃工坊 320 之下 |
| 破损线 `BrokenHealthFraction` | 0.3（耐久 <= 60） | 破损不能投料、压榨暂停，修理走建造组件；取油照常 |
| 每批投料 | 作物种子 x3 | 投料时集成方扣除 |
| 每批产出 `OilPerBatch` | 食用油 x1 | 入成品仓待取 |
| 压榨时长 `PressingSeconds` | 300 秒 | 冷榨无燃料，玻璃工坊 600 秒一半；成本在种子机会成本 |
| 成品仓 `ReadyCapacity` | 10 件（= 十批） | 仓满不许投料，先取油腾仓（满仓停表不吞料） |
| 检查间隔 `CheckIntervalSeconds` | 5 秒（0.2Hz） | 仅压榨中跑表，空槽零轮询 |
| 普通雨 | 不减速 | 冷榨无炉温、顶棚防雨（与玻璃工坊半速不同，写死） |
| 酸雨 | 暂停压榨 | 进度保留、不吞料，酸雨停自动继续 |
| 光源 | 无 | 冷榨零新增光源负载，默认均衡档只多静态拼装件 |
| 气味吸引 `ScentAttractionBonus` | 0.06（满额 150cm/外沿 500cm） | 弱于烛台 0.10/土窑 0.15/玻璃工坊 0.18/篝火 0.30；暂停时油料在槽气味照常 |
| 交互距离 `InteractRange` | 350cm | 与主角/玻璃工坊对齐 |

交互优先级（集成方分发，与 `GetStatusText` 一致）：
破损修理 > 取油 > 压榨中（Toast 剩余/酸雨暂停）> 投料。
取油压榨中/破损时也可取；投料酸雨可投（开后暂停等酸雨
过去）。

占位视觉：石基座（继承 Mesh）+ 木架双立柱/顶棚/压梁/
螺杆/压盘/榨槽常驻拼装，灰黄/锈褐低饱和末世色；槽内
油光面（压榨中）、成品油堆（仓非空）随状态显隐、远距
裁剪。ghost 实形走 `GetPlaceholderPartLayouts()` 同表
（不含油光面/成品油堆，预览=空槽实放形状）。

## 集成清单（主线照抄）

### ① 新物品（先登记再开玩法）

`Systems/LDItemTypes.cpp` 内置默认表尾部（仿 GlassJar
写法，图标约定路径自动预填）：

```cpp
FLDItemDef& CookingOil = M.Add(TEXT("CookingOil"),
    MakeDef(TEXT("CookingOil"), TEXT("食用油"), ELDItemCategory::Resource, 10, 0.5f));
CookingOil.Description = FText::FromString(
    TEXT("榨油坊冷榨的种子油。油炸食物更顶饿，也能灌燃烧瓶，省汽油。"));
CookingOil.Quality = ELDItemQuality::Common;
```

- Resource 类（原料型，与 GlassJar/Charcoal 同口径，不可
  直接食用、不进快捷栏）；堆叠 10（油罐占地方，压在
  GlassJar 20 之下）、单件 0.5kg。
- 腐败：`LDFoodSpoilageComponent` **不登记**（Resource
  非食物，仿蜂蜡/玻璃罐不登记口径；油脂耐放不设腐败）。
- 图标：`T_Icon_CookingOil`，见 ⑨。
- 下游新食物炸鱼（见 ⑧）一并登记：

```cpp
FLDItemDef& FriedFish = M.Add(TEXT("FriedFish"),
    MakeDef(TEXT("FriedFish"), TEXT("油炸鱼"), ELDItemCategory::Consumable, 20, 0.3f, 8.f, 75.f, 0.f, true));
FriedFish.Description = FText::FromString(
    TEXT("食用油里炸透的鱼，外脆里嫩，比烤鱼顶饿得多。"));
```

  腐败登记 `MakeSpoilageDef(TEXT("FriedFish"), 1.2f)`
  （油炸封住水分略慢于烤鱼 1.5/游戏小时，仍是现做现吃
  档，不与熏肉 0.05/罐头 0.02 抢储备粮定位）。

### ② 建造表条目（LDBuildingComponent，仿 Glassworks 行）

```cpp
Add(TEXT("OilPress"), TEXT("榨油坊"), ELDBuildSnapType::Prop,
    ALDOilPress::BuildCosts(),
    ALDOilPress::SuggestedMaxHealth);
if (FLDBuildPieceDef* OilPressDef = M.Find(FName(TEXT("OilPress"))))
{
    OilPressDef->PieceClass = TSoftClassPtr<ALDBuildPiece>(
        FSoftObjectPath(TEXT("/Script/LastDawn.LDOilPress")));
}
```

造价木板 8+废铁 3+石头 2、耐久 200（静态表引用防漂移）。
另在建造组件受损/修理回调处仿 Glassworks 加
`Cast<ALDOilPress>` -> `RefreshPauseState()` 两处
（受损破损暂停、修回即时恢复）。

### ③ ghost 布局条目（LDBuildingComponent ghost 分支）

```cpp
if (GhostPieceId == FName(TEXT("OilPress")) &&
    GhostActor->SetPreviewParts(
        ALDOilPress::GetPlaceholderPartLayouts(),
        GhostMaterial.Get()))
{
    return;
}
```

### ④ 拆除守卫分支（CanDemolishPiece，仿 Glassworks）

```cpp
if (const ALDOilPress* OilPress = Cast<ALDOilPress>(Actor->Get()))
{
    if (!OilPress->CanDemolish())
    {
        OutReason = OilPress->GetDemolishBlockReason();
        return false;
    }
}
```

### ⑤ 主角 Interact 分发（LDPlayerCharacter，仿 Glassworks）

射线命中分支：`Cast<ALDOilPress>(HitActor)` 后
`OnOilPressInteractRequested.AddUniqueDynamic(this,
&ALDPlayerCharacter::HandleOilPressInteractRequested)` +
`OilPress->Interact(this)`。处理函数优先级：

1. `IsBroken()` -> `Building->RepairActorPiece(OilPress,
   FName(TEXT("OilPress")))`，成功后
   `OilPress->RefreshPauseState()`；
2. `GetReadyOilCount() > 0` -> `CapacityFor(OilItemId)`
   传 `TakeOil(Capacity, this)`，`AddItem` 剩余经
   `AddReadyOil(Leftover)` 退回（满包不吞）；
3. `IsPressing()` -> Toast `GetStatusText()`；
4. 否则 `CanStartBatch(Reason)` 预检 -> 查
   `CountItem(SeedItemId) >= SeedsPerBatch` -> 原子扣
   种子 -> `StartBatch(this)` 返回 false 时 `AddItem`
   全额退回种子并 Toast。

### ⑥ 存档（建议升 v45，仿 v44 Glassworks）

- `FLDWorldSaveData` 加
  `TArray<FLDOilPressSaveData> OilPresses;`
- 收集：全图 `ALDOilPress` 按 `OilPressId` 去重
  `ExportSave()`（空槽同样入档，Id 空跳过并打日志，
  重复 Id 只捕获第一座）。
- 恢复守卫（旧档整段跳过、不重置）：

```cpp
if (LoadedSaveVersion >= 45 && !World.OilPresses.IsEmpty())
{
    // 按 OilPressId 建 map -> 全图 ALDOilPress 对号 ApplySave
    // （在建造组件 ImportFromSave 之后，自建件同坐标重生
    // 派生同一 OilPressId）
}
```

- 存档版本号升 45 的其余登记（版本常量/迁移说明）随
  本批其他系统一并处理。

### ⑦ 关卡预置 + 校验

- `Tools/EditorScripts/create_main_level.py` 仿
  GLASSWORKS_PLACEMENTS 加：

```python
OIL_PRESS_CLASS_PATH = "/Script/LastDawn.LDOilPress"
OIL_PRESS_PLACEMENTS = [
    ("OilPress_Camp_01", (-850.0, 250.0, 0.0), -16.0),  # 玻璃工坊北侧加工区，正面朝营地中心
]
OIL_PRESS_INTERACT_RANGE = 350.0
```

  选点依据（实查既有预置坐标）：玻璃工坊 (-850,-250)
  正北 500cm、熏肉架 (-450,480) 约 460cm、土窑
  (-450,-480) 约 830cm、太阳能板 (-950,-700) 约
  950cm，与西侧加工区成组、不与既有设施重叠；yaw=-16
  正面本地 +X 朝营地中心。label=`LD_OilPress_<Id>`、
  tag 含 `LD_OilPress` 与 label；`ld_generate_camp01.py`
  FORCE_REBUILD 保留名单加本类/label 前缀。开局空槽。
- `Tools/EditorScripts/ld_validate_camp01.py` EXPECTED 加
  `"oil_press_class": "LDOilPress"`、
  `"oil_press_ids": ["OilPress_Camp_01"]`、
  `"oil_press_label_prefix": "LD_OilPress_"`，并仿
  `_check_glassworks` 加 `_check_oil_press`（缺失/Id
  不符 FAIL）。

### ⑧ 下游配方（LDCraftingComponent，两个落点）

油炸鱼（篝火站，饱食 75 > 烤鱼 55、回血 8 > 5，用
1 油换；制作 8s 压在烤鱼 6s 与炖肉 15s 之间）：

```cpp
Add(TEXT("FriedFish"), TEXT("油炸鱼"), FLDItemAmount(TEXT("FriedFish"), 1),
    { FLDItemAmount(TEXT("RawFish"), 1), FLDItemAmount(TEXT("CookingOil"), 1), FLDItemAmount(TEXT("Wood"), 1) }, 8.f, TEXT("Campfire"));
```

燃烧瓶油料变体（随身可做，省汽油但出瓶少：汽油版
Fiber 2+GasCan 1 -> 3 瓶，油版 Fiber 2+CookingOil 2 ->
2 瓶，油不如汽油烈）：

```cpp
Add(TEXT("MolotovOil"), TEXT("燃烧瓶（油料）"), FLDItemAmount(TEXT("Molotov"), 2),
    { FLDItemAmount(TEXT("Fiber"), 2), FLDItemAmount(TEXT("CookingOil"), 2) }, 6.f);
```

第三落点已落地：烛台双燃料（蜂蜡/食用油共享仓，
见 Docs/CandleStand.md）；火把 Torch 现为木+纤维随身
配方、无燃料续燃机制，不硬接。

气味吸引集成（可选，不集成不影响玩法）：
`ULDLightAttractionComponent` 仿玻璃工坊扫描列加榨油坊
一列，取 `GetScentAttractionBonusAt(位置)`，与光源加成
**取 max 不叠加**（0.06 恒弱于明火，实际只在无火夜里
贴坊压榨时成立），多座取 max。

### ⑨ 图标生成清单新增

三处清单同步加 `CookingOil`、`FriedFish` 两件（默认表
图标 90 -> 92 件）：

- `Tools/generate_item_icons.py`：DRAWERS 加
  `"CookingOil": draw_cooking_oil, "FriedFish": draw_fried_fish`
  （新绘图函数：油罐=深琥珀罐体+木塞，炸鱼=金黄鱼身；
  低饱和末世色、256 小图口径同既有）。
- `Tools/EditorScripts/import_item_icons.py` 清单加两名。
- `Tools/EditorScripts/run_all_setup.py` 清单加两名。

## 未验项

- 未编译（本机无 UE 环境）：引用关系自洽（只依赖既有头
  文件 LDBuildPiece/LDItemTypes/LDAcidRainComponent/
  LDSaveSubsystem，仿玻璃工坊同组 include），待云构建
  首次编译验证。
- 真机未验：压榨时长/种子成本/气味吸引数值均为骨架值，
  待 Development APK 装 REDMI 手玩调。
- 集成前状态：食用油未登记时本类可独立编译，但投料产出
  入包会被拒——集成顺序先 ① 再 ②⑤。

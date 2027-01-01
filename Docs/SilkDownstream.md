# 丝绸下游：丝绸内衬皮甲套 + 游商丝绸货

> 状态：**已落地（2027-01-02 丝绸下游批）**。蚕架/丝绸本体见
> `Docs/SilkwormRack.md`（`SilkThread` 蚕丝、`SilkCloth` 丝绸、
> 工作台配方 `SilkClothFromSilk` 蚕丝×4+布料×1→丝绸×1、20 秒）。
> 本批给丝绸接两条真实下游：高级护甲内衬（制作消耗）与游商
> 丝绸货（买卖变现/花钱捷径）。本机无 UE 环境，**未编译验证**，
> 数值均为骨架值待真机手玩调。不升存档版本、不改关卡脚本；
> 物品/图标/库存计数与清单同步留主线集成（见 §5）。

## 1. 方案选型（实查现有结构后定）

- 护甲表结构（`Systems/LDEquipmentComponent.h` `FLDArmorDef`）：
  只有 `Slot`（Head/Body/Legs 三槽）/`Defense`/`MaxDurability`/
  `RadiationProtection` 四字段，**无内衬槽、无移速/体力字段**。
  故不做独立内衬件（无槽可装）、不编造移速加成；「更轻」只
  落在物品 `Weight`（负重）上。
- 既有三套总防御：布衣 16（4/7/5）、皮革 24（6/10/8）、废铁
  32（8/14/10）；耐久布衣 60/80/70、皮革 90/120/105、废铁
  120/160/140；负重布衣 0.3/0.8/0.6、皮革 0.6/1.6/1.1、废铁
  1.2/3.0/2.0（kg）。
- 选型：**丝绸内衬皮甲三件套**（薄皮外层+多层丝绸内衬），
  逐件复用皮革套的登记范式（物品表尾+护甲表行+同名工作台
  配方），改动最小且三槽齐全、真实可穿。Id 以 `Leather` 开头
  是刻意的：主角护甲表现件按 `Leather` 前缀判定皮革外观
  （`LDPlayerCharacter.cpp` `IsLeatherArmorVisual`，优先级最高），
  本套皮外层与皮革外观相符，无需改表现件判定代码；若用
  `Silk*` 前缀，防御 ≥8 的身/腿件会被推断成废铁外观、头件
  落布衣外观，三件外观不一致。

## 2. 丝绸内衬皮甲套数值

| 物品 Id | 名称 | 槽 | 防御 | 耐久 | 负重 kg | 品质 | 配方（工作台） | 时长 |
|---|---|---|---|---|---|---|---|---|
| `LeatherSilkCap` | 丝绸内衬皮帽 | Head | 7 | 105 | 0.5 | Rare | `Leather`×1+`SilkCloth`×1+`Fiber`×1 | 10s |
| `LeatherSilkJacket` | 丝绸内衬皮夹克 | Body | 12 | 140 | 1.4 | Rare | `Leather`×3+`SilkCloth`×2+`Fiber`×2 | 16s |
| `LeatherSilkPants` | 丝绸内衬皮裤 | Legs | 9 | 125 | 1.0 | Rare | `Leather`×2+`SilkCloth`×1+`Fiber`×1 | 13s |

- 整套总防御 **28**（皮革 24 与废铁 32 之间），减伤
  28/(28+60)≈**32%**（皮革约 29%、废铁约 35%，
  `DefenseScaleConstant=60`）；逐件防御均介于同槽皮革与废铁
  之间。耐久取皮革/废铁中点附近（105/140/125）。
- 整套负重 **2.9kg**，低于皮革套 3.3kg、不到废铁套 6.2kg
  一半——接近废铁的防护、比皮甲还轻，是本套定位。
- 材料是「以绸代皮」：整套 `Leather` 6（皮革套需 11）+
  `SilkCloth` 4（=蚕丝 16+布料 4，约两满架蚕丝）+`Fiber` 4，
  不吃废铁。狩猎线省皮、养蚕线有高级出口，两条加工链互补；
  时长介于同槽皮革套（8/14/11s）与废铁套（12/18/15s）之间。
- 物品登记：`Systems/LDItemTypes.cpp` 表尾追加，Tool/单件不
  堆叠同既有护甲口径；防御/耐久在
  `Systems/LDEquipmentComponent.cpp` `DefaultArmorDefs`；
  配方在 `Systems/LDCraftingComponent.cpp` 表尾（配方 Id 与
  产物 Id 同名，绑 `Workbench`）。已穿件随现有
  `FLDEquipmentSaveData` 按 ItemId+耐久落盘，读档查护甲表，
  旧档无此物无碍，不升存档版本。无辐射防护（不抢防辐射服
  定位）。

## 3. 游商丝绸货

`World/LDWanderingTrader.cpp` 默认库存表尾追加两行（既有货单
不动，黎明刷新/存档库存按 ItemId 对号，新增行自动兼容旧档）：

| 物品 | 买价（币） | 收购价（币） | 每日库存 | 声望门槛 |
|---|---|---|---|---|
| `SilkThread` 蚕丝 | 15 | 6 | 4 | 无（Stranger） |
| `SilkCloth` 丝绸 | 70 | 28 | 2 | 老友（OldFriend，300 点） |

- 收购：库存行 `SellPrice` 即收购价（`GetSellPrice` 先查
  Stock 再查 SellPrices），故 `SellPrices` 不重复登记两物，
  避免影子行。养蚕盈余可直接卖蚕丝/丝绸变现：一满架蚕丝
  8 件卖 48 币，织成 2 件丝绸卖 56 币（织布增值、但吃布料
  与工时）。
- 出售：没建蚕架也能买蚕丝织绸（无门槛保材料可达）；成品
  丝绸走老友稀有货架（同抗感染药剂/高级配件口径），自织
  明显更划算，游商是省时捷径。
- 防套利：收购价均为买价 40%（全表口径）。声望收购加成
  最高 +10% 后蚕丝 6 币、丝绸 30 币，仍远低于折扣后买价
  下限（合并买价倍率下限 0.75：蚕丝 12 币、丝绸 53 币）；
  买蚕丝（4×15=60 币）织丝绸卖回 28 币亦不套利。护甲三件
  不上架、不收购（同既有护甲口径，制作身份不走商店）。

## 4. 图标

`Tools/generate_item_icons.py` 新增三个绘制函数
（`draw_leather_silk_cap/jacket/pants`，皮革剪影+暖白绸衬，
与蚕丝/丝绸图标同色系、低饱和）并登记 DRAWERS，已真跑
脚本生成（256×256 RGBA 透明底，既有图标内容未变）：

- `Content/UI/Icons/T_Icon_LeatherSilkCap.png`
- `Content/UI/Icons/T_Icon_LeatherSilkJacket.png`
- `Content/UI/Icons/T_Icon_LeatherSilkPants.png`

## 5. 主线集成待办（本批未动）

- 计数/清单同步：新物品 3 件（`LeatherSilkCap`/
  `LeatherSilkJacket`/`LeatherSilkPants`）的物品表/图标计数、
  `Tools/EditorScripts/import_item_icons.py` CATALOG、
  README 等计数文档；游商库存行数（+2）、默认配方条数（+3）、
  `LDEquipmentComponent.h` 头注释护甲件数。
- 图标资产导入：跑 `import_item_icons.py` 把三件 PNG 导入为
  `/Game/UI/Icons/T_Icon_LeatherSilk*` 资产（未导入前 UI 走
  `ResolveIcon` 色块回退，不崩）。

## 6. 手机架构与未验项

- 无新增 Tick、无新光源、无新组件/Actor：三处均为既有静态表
  加行（物品/护甲/配方/库存），运行时零新增常驻负载；默认
  均衡档与极致档行为一致。
- 未编译（本机无 UE 环境）：已跑
  `Tools/Audit/audit_compile_risks.py` 静态审计，结果见本批
  汇报；首次云构建以编译结果为准。
- 未真机验：穿戴外观（皮革表现件）、配方制作、游商买卖与
  老友门槛、数值平衡（防御 28/负重 2.9kg/价格）均待真机
  手玩调。

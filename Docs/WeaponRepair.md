# 武器修理（工作台修耐久）

> 状态：代码已落盘，**未编译验证**（本机无 UE5/无显卡），数值未经真机手玩。
> 入口：背包面板「改装」→ 武器改装面板汇总下方的**修理行**（耐久/造价文本 +「修理（回满）」钮）。
> 战斗按钮常驻、物品栏屏幕中间正下方布局均不动，不新增常驻 HUD 钮。

## 1. 耐久现状（修理前已有，本批未改）

- 武器耐久本体：`ALDWeaponBase::Durability`，上限 `ULDWeaponData::MaxDurability`
  （默认 100，`0` = 不损坏）；每次攻击扣 `DurabilityPerUse`（配件
  `DurabilityPerUseMultiplier` 修正，如防滑缠带 ×0.85）。
- 损坏效果：归零 `IsBroken()` 为真，`TryFire` 直接拒绝出手（无法攻击），
  损坏瞬间广播 `OnBroken`；耐久低于 `WornThresholdFraction`（默认 20%）为
  「钝刃」，伤害乘 `WornDamageFraction`（默认 0.6）。
- 背包格单件耐久 `FLDItemStack::Durability` 是**护甲**的（卸下/丢弃拾回保留），
  武器不在背包格里带耐久——武器是战斗槽上的 Actor。所以修理对象是
  **当前手持武器**，不是背包选中件；要修哪把先切到哪把（切武器钮在 HUD），
  与改装方案「跟当前武器走」同一口径。
- 存档：耐久已随既有武器槽存档落盘（`FLDWeaponSlotSaveData::Durability`，
  `ULDSaveSubsystem` 收集/恢复），修理**不新增存档字段、不升存档版本**，
  成功后只 `MarkDirty` 触发自动存档。

## 2. 修理规则

- 必须在**工作台旁**：判定走制作组件站登记
  `ULDCraftingComponent::IsNearStation(ALDWorkbench::WorkbenchStationTag())`
  （工作台进出 `StationRadius` 400cm 自动登记/注销，Interact 立即登记）。
  不在台旁点修理：不扣料，状态行提示「修理要在工作台旁进行」。
- 修理后**耐久回满**（`ALDWeaponBase::Repair(缺口)`，内部钳到上限），
  不做按材料比例的部分修理——材料不够整单不修，避免「修一半还钝刃」
  的纠结与多次往返。
- 损坏武器（耐久 0）可修，这是修理的主要场景；满耐久（缺口 ≤0.01 容差）
  不修不扣；不损坏武器（`MaxDurability<=0`）不修不扣。
- 扣料原子：`ULDInventoryComponent::ConsumeItems` 一次扣全部材料，
  材料不足一项都不扣、不假成功；失败原因逐项写缺多少
  （如「材料不足：废铁还差 2（需 4、有 2）」）。扣料后若 `Repair`
  意外恢复 0，材料全额退回。

## 3. 计价公式（唯一出处 `ULDWeaponModComponent::ComputeRepairCosts`）

缺口比例 `f = (MaxDurability - 当前耐久) / MaxDurability`（钳 [0,1]），
每种材料用量 `= ceil(满缺口用量 × f)`（向上取整，`f>0` 时至少 1 件）：

| 武器类型 | 废铁 Scrap | 木板 Plank | 损坏（f=1）总价 |
|---|---|---|---|
| 枪械 Gun | ceil(8f) | — | 废铁 8 |
| 近战 Melee | ceil(4f) | ceil(3f) | 废铁 4 + 木板 3 |
| 弓 Bow | ceil(2f) | ceil(4f) | 废铁 2 + 木板 4 |

例：耐久 50/100 的枪 f=0.5，需废铁 4；耐久 80/100 的近战 f=0.2，
需废铁 1 + 木板 1（轻微磨损也收最低 1 件，向上取整口径）；
耐久 10/100 的弓 f=0.9，需废铁 2 + 木板 4。

取向：损坏全修价低于在工作台重做一把同级武器的造价（修理永远比
重做划算，且保留配件方案）；枪只吃废铁、弓偏木板，材料消耗与
武器构成对齐。满缺口用量是组件内 `static constexpr`
（`GunRepairScrapAtFullMissing` 等），调平衡改常量即可，预览与
实际扣除共用同一公式不会对不上。

## 4. 代码落点

| 文件 | 内容 |
|---|---|
| `Systems/LDWeaponModComponent.h/.cpp` | 计价常量、`ComputeRepairCosts` 纯函数、`CanRepairWeapon` 预检（造价+中文原因）、`TryRepairWeapon` 执行（原子扣料→回满→标脏→广播 `OnWeaponRepaired(WeaponId, Restored)`） |
| `UI/LDWeaponModWidget.h/.cpp` | 修理行：耐久（损坏/钝刃标注）+ 造价需/有 + 台旁状态；「修理（回满）」钮恒可点，失败 `PlayUIError` + 状态行原因，成功 `PlayUIConfirm` + 消耗明细；绑 `OnWeaponRepaired`、`OnNearbyStationsChanged` 事件刷新，无 Tick |
| `World/LDWorkbench.h/.cpp` | 站标记静态口 `WorkbenchStationTag()`（`GetStationTag` 同源），修理判定不散写 `"Workbench"` 字面量 |
| `Systems/LDItemTypes.h` | `LDItems::PlankItemId()`（与既有 `ScrapItemId()` 同口径）；废铁/木板定义早已在内置默认表，无新增物品 |
| `Combat/LDWeaponBase.h/.cpp` | 耐久变化委托 `OnDurabilityChanged(当前, 上限)`（HUD 耐久条集成批）：整数百分比或正常/钝刃/损坏状态档变化才广播，`InitWeapon`/`RestoreState` 强制广播对齐，攻击扣耐久/修理回满走节流广播 |
| `UI/LDTouchHUDWidget.h/.cpp` | HUD 武器耐久条（切枪钮正上方空槽，复用生存条+叠条标签，低耐久锈橙/损坏干血红，HitTestInvisible）+ 修理成功 Toast（绑 `OnWeaponRepaired`，失败不弹）；`BindToPlayer`/`NativeConstruct` 自绑，主角侧零接线 |

修理逻辑放改装组件而非新建组件：它已是「当前武器维护」的中枢
（按 WeaponId 管方案、已接背包扣/返、已在主角上实例化），新建
组件还要集成层在主角构造里加一行才能用；本批零集成接线即可用。

## 5. HUD 集成（已落地，2027-01-01 集成批）

- **HUD 耐久条**：`ALDWeaponBase::OnDurabilityChanged(当前耐久, 上限)`
  为耐久变化专用委托，广播口径节流——整数百分比（四舍五入）或
  状态档（正常/钝刃/损坏/不损坏）变化才广播，连发扣耐久不逐发
  刷 UI；`InitWeapon`/`RestoreState` 强制广播，`Repair` 回满与
  攻击扣耐久走节流广播，损坏另有既有 `OnBroken`。HUD 绑当前
  武器两条委托、切枪经 `OnWeaponEquipped` 换绑并强制刷真值，
  事件驱动无 Tick、不进 10Hz 轮询。条落切枪钮正上方空槽
  （380×26，右缘对齐繁荣度角标），复用 `ULDSurvivalBarWidget`
  锈铁褐基准色 + 叠条标签「武器名 耐久 N%」；低耐久（≤20% 或
  已钝刃）锈橙 +「耐久低/钝刃」文案，损坏干血红 +「已损坏 ·
  去工作台修理」；无武器/不损坏武器（`MaxDurability<=0`）整条
  隐藏。条与标签均 `HitTestInvisible`，不挡战斗按钮、不压底中
  物品栏；战斗按钮常驻与物品栏布局未动。
- **修理成功 Toast**：HUD 绑 `ULDWeaponModComponent::OnWeaponRepaired`
  走既有单槽 `ShowToast` Normal 风格「已修理：武器名 耐久回满
  （+N）」并强制刷耐久条。失败**不弹** Toast——失败原因已在
  改装面板状态行直显（`TryRepairWeapon` 的 `OutReason`），不重复。
- **接线口径**：两项均由 HUD 在 `BindToPlayer`/`NativeConstruct`
  自绑（仿成就 Toast 口径，换绑先解旧、`NativeDestruct` 解绑），
  主角侧零接线、无待接集成点。
- **存档**：无需接线（见 §1）。集成层**不要**为修理再加存档字段。
- **WBP 布局**：改装面板若将来做 WBP 子类，须含 `RepairText`/
  `BtnRepair` 同名控件，否则整面板回退 C++ 兜底布局（修理行仍在）；
  HUD 若做 WBP 子类，耐久条同名控件为 `WeaponDurabilityBar`/
  `WeaponDurabilityText`（`BindWidgetOptional`，不绑 C++ 补建）。

## 6. 未验项

- 未编译（本机无 UE）：首次 UE5.5 编译需确认无报错（重点：
  `LDWeaponModComponent.cpp` 新增 include 的循环依赖、
  `BindWidgetOptional` 新控件名）。
- 真机未验：修理行在 1400×880 面板内的实际排布（配件列表滚动区
  被修理行挤掉一行高）、触摸点按、进出台旁时修理行刷新、
  损坏武器修后能否立即开火、材料差额文案是否完整显示；
  HUD 耐久条在标准/紧凑档的实际落位与繁荣度角标/切枪钮间距、
  长武器名标签是否溢出 380 宽、连发时百分比跳动节奏、修理
  成功 Toast 与面板状态行同屏观感。
- 数值未手玩：满缺口用量（枪 8 废铁等）与耐久消耗速度的配比
  待真机一局验证后再调。

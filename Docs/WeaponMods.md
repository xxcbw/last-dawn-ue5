# 武器配件改装系统（Weapon Mods）

> 状态：**已集成接线、未编译/未真机验**（2027-01-01 v17 集成批；本机
> 无 UE5/无显卡）。主角挂载、10 件物品/配方/游商限量库存/图标、
> 武器缓存修正注入、存档 v17 均已接（落点见 §5 集成记录）。
> 背包面板改装入口 UI 已落（§5.4，2027-01-01 UI 批：背包标题行
> 「改装」钮内嵌 `ULDWeaponModWidget`，未编译/未真机验，不要宣称
> 已上线可玩）。配件外观挂件
> （§5.7）已做，未编译/未真机验、贴合位置待编辑器校准。
> 公众 v58 投稿版与网页版与本系统无关，未改动。

## 1. 规则口径

- **四槽**：瞄具 `Optic` / 枪口 `Muzzle` / 弹匣 `Magazine` / 握把 `Grip`
  （`ELDWeaponModSlot`，下标 0/1/2/3 勿重排）。槽位由配件定义决定，
  安装自动落槽，调用方不能指定槽位。
- **方案跟武器走**：按 `ULDWeaponData::WeaponId` 保存每把武器的四槽
  方案（`TMap<FName, FLDWeaponModLoadout>`）。切武器时武器集成按当前
  `WeaponId` 调 `GetModModifiers(WeaponId)` 即自动套用对应方案，
  不需要切枪时搬运配件。同一配件装到多把武器需多件实物，每把方案
  各占 1 件。
- **适用性**：枪械四槽全开；**弓与近战只允许握把槽的防滑缠带**
  （`FLDWeaponModDef::bAllowBow/bAllowMelee`），瞄具/枪口/弹匣对弓与
  近战一律拒绝（`CanInstallMod` 给中文原因，UI 状态行直显）。
- **背包口径**：安装从拥有者 `ULDInventoryComponent` 原子扣 1 件
  （`RemoveItem`，不足不扣）；卸下/替换旧件经 `GrantItems` 返还，
  背包满/超重进 `PendingOverflow` 暂存、腾空自动补发，**不吞物**。
  拥有者无背包组件时装/卸直接失败，配件留在枪上。已装同槽同件
  重复安装拒绝，不重复扣物。
- **无 Tick**：组件 `PrimaryComponentTick.bCanEverTick = false`，
  汇总只在装/卸/查询时算四槽乘加；变更走 `OnModsChanged`
  （WeaponId/槽位/旧件/新件）委托，UI 与武器表现层事件驱动刷新。
- **战斗按钮常驻、物品栏屏幕中间正下方**的布局不动；改装入口只进
  背包面板（§5.4）。

## 2. 配件表（10 件）

数值与 `ULDWeaponModComponent::DefaultModDefs()` 逐项一致（改数值改
代码表与本表两处，或蓝图上用 `ModDefOverrides` 覆盖）。「修正」列只
写非恒等字段；字段落点见 §3。售价为游商买价/收购价建议（旧世币，
收购约买价 40%，与游商现有口径一致：抗感染药剂买 60、汽油桶买 45，
配件定位为中后期耐用品，故 40~220）。配方材料只用已登记物品
（Scrap 废铁 / Fiber 纤维 / Hide 兽皮 / Bone 兽骨），站台
`Workbench` 为制作组件现有站台名。

| ItemId | 中文名 | 槽位 | 适用 | 修正 | 游商买/收 | 工作台配方建议 |
|---|---|---|---|---|---|---|
| `RedDotSight` | 红点瞄具 | 瞄具 | 枪 | 伤害×1.02、爆头+0.10、间隔×0.97、散布×0.85 | 120 / 48 | 废铁6+纤维2，15s，Workbench |
| `Scope4x` | 4倍镜 | 瞄具 | 枪 | 伤害×1.05、爆头+0.35、间隔×1.08、散布×0.75、射程×1.15 | 220 / 88 | 废铁10+纤维3+兽骨2，25s，Workbench |
| `Suppressor` | 消音器 | 枪口 | 枪 | 伤害×0.95、散布×0.80、射程×0.95、耐久消耗×1.10 | 180 / 72 | 废铁8+纤维2，20s，Workbench |
| `Compensator` | 补偿器 | 枪口 | 枪 | 伤害×1.03、间隔×0.94、散布×0.70、硬直×1.05 | 140 / 56 | 废铁7，15s，Workbench |
| `ExtendedMag` | 扩容弹匣 | 弹匣 | 枪 | 弹匣+10、换弹×1.08 | 110 / 44 | 废铁6+纤维1，12s，Workbench |
| `QuickMag` | 快速弹匣 | 弹匣 | 枪 | 换弹×0.70 | 100 / 40 | 废铁5+纤维2，12s，Workbench |
| `DrumMag` | 弹鼓 | 弹匣 | 枪 | 弹匣×1.8、换弹×1.35、散布×1.10、耐久消耗×1.05 | 200 / 80 | 废铁12+兽皮2，25s，Workbench |
| `VerticalGrip` | 垂直握把 | 握把 | 枪 | 间隔×0.96、散布×0.82、硬直×1.05 | 90 / 36 | 废铁4+纤维3，10s，Workbench |
| `LaserSight` | 激光指示器 | 握把 | 枪 | 爆头+0.05、散布×0.80、射程×1.05 | 160 / 64 | 废铁8+纤维1，18s，Workbench |
| `GripWrap` | 防滑缠带 | 握把 | 枪/弓/近战 | 间隔×0.97、散布×0.92、体力×0.85、耐久消耗×0.85、近战扇形半角+5° | 40 / 16 | 纤维4+兽皮1，8s，无站台（前期可做） |

设计取向：配件主要改手感与续航（散布/射速/换弹/弹匣），伤害只给
小幅加成；每槽内互有取舍（消音器降伤换聚拢、4 倍镜远距强但间隔
变慢、弹鼓大容量换慢换弹与散布），无全槽最优解。游商库存建议每日
轮换上架 2~3 件、每件限量 1，不要 10 件常售（防开局买齐）。

物品表登记建议（集成阶段，`LDItemTypes.cpp` 内置默认表或外部
DataTable）：`Category=Tool`、`MaxStack=5`（可囤多件给多把枪）、
单件负重瞄具/枪口/握把 0.2kg、弹匣类 0.3kg、弹鼓 0.8kg、
防滑缠带 0.1kg；品质：缠带 Common、红点/扩容/快速/垂直握把
Uncommon、补偿器/消音器/激光 Rare、4 倍镜/弹鼓 Epic。
**未登记前**背包拒绝入包（`AddItem` 对未知物品返回全额剩余），
`GrantItems` 返还会进 `PendingOverflow` 暂存——所以登记物品表必须
与本系统上线同批做，不能先上组件后补表。

## 3. 属性修正公式

修正结构 `FLDWeaponModModifiers`（单件与汇总共用）。**只映射
`ULDWeaponData` 真实存在的字段**；工程现无暴击率、后坐力、开镜
倍率、枪声警戒半径字段，本系统不编造（见 §6）。

| 修正字段 | 类型 | 落到 ULDWeaponData | 汇总钳制 |
|---|---|---|---|
| `DamageMultiplier` | 乘区 | `BaseDamage` | [0.5, 1.6] |
| `HeadshotMultiplierAdd` | 加区 | `HeadshotMultiplier` | [-0.5, +1.0] |
| `FireIntervalMultiplier` | 乘区 | `FireInterval`（射速，<1 更快） | [0.7, 1.3] |
| `ReloadSecondsMultiplier` | 乘区 | `ReloadSeconds` | [0.5, 1.5] |
| `MagazineSizeMultiplier` | 乘区 | `MagazineSize` | [1.0, 2.5] |
| `MagazineSizeAdd` | 加区 | `MagazineSize` | [-30, +30] |
| `SpreadDegreesMultiplier` | 乘区 | `SpreadDegrees`（「后坐/稳定性」承载） | [0.4, 1.5] |
| `RangeMultiplier` | 乘区 | `Range` 与 `FullDamageRange` 同倍率 | [0.8, 1.4] |
| `StaggerPowerMultiplier` | 乘区 | `StaggerPower` | [0.7, 1.5] |
| `KnockbackMultiplier` | 乘区 | `KnockbackImpulse` | [0.7, 1.5] |
| `StaminaCostMultiplier` | 乘区 | `StaminaCost`（近战/拉弓体力） | [0.6, 1.2] |
| `DurabilityPerUseMultiplier` | 乘区 | `DurabilityPerUse` | [0.6, 1.3] |
| `MeleeArcHalfAngleAdd` | 加区 | `MeleeArcHalfAngle`（度） | [0, +15] |

汇总（`AggregateModifiers`，`GetModModifiers(WeaponId)` 内部调用）：
乘区四槽连乘、加区四槽连加，**最后统一钳制**到上表区间（硬上限在
组件 `Hard*` 常量里，蓝图覆盖定义也突破不了）。单件乘区为 0/负数/
NaN 的坏定义在 `FindModDef` 校验阶段整件拒绝；纯函数直调时坏字段
按恒等跳过，不污染汇总。无方案/未知 WeaponId 返回恒等修正
（乘区全 1、加区全 0），武器侧可无条件注入。

注入换算（组件静态纯函数，武器集成在读取点调用）：

```
有效伤害     = BaseDamage × DamageMultiplier
               （钝刃打折 WornDamageFraction 在武器侧另乘，乘法顺序无关）
有效爆头倍率 = max(1.0, HeadshotMultiplier + HeadshotMultiplierAdd)
有效间隔     = max(0.03, FireInterval × FireIntervalMultiplier)
有效换弹     = max(0.1, ReloadSeconds × ReloadSecondsMultiplier)
有效弹匣     = MagazineSize<=0 ? 原样（近战/弓无弹匣）
               : max(MagazineSize, round((MagazineSize + MagazineSizeAdd)
                                         × MagazineSizeMultiplier))
有效散布     = SpreadDegrees × SpreadDegreesMultiplier
有效射程     = Range × RangeMultiplier（FullDamageRange 同倍率）
硬直/击退/体力/耐久消耗 = 原值 × 对应乘区
近战扇形半角 = MeleeArcHalfAngle + MeleeArcHalfAngleAdd
```

算例（步枪建议值：伤害 24、间隔 0.11s、弹匣 30、换弹 2.2s、
爆头 ×2，见 Combat/README 建议表）：装 4 倍镜+补偿器+弹鼓+激光 →
伤害 24×1.05×1.03≈25.96、爆头 2+0.35+0.05=2.40、
间隔 0.11×1.08×0.94≈0.112s、弹匣 max(30, round(30×1.8))=54、
换弹 2.2×1.35≈2.97s、散布 ×(0.75×0.70×1.10×0.80)=×0.462。
最强散布组合（4 倍镜+补偿器+激光）×0.42，未触钳制下限 0.4；
总伤害倍率现有配件最高约 ×1.08（4 倍镜+补偿器），钳制 1.6 是给
未来高阶配件/覆盖定义留的防无敌闸门，不是当前可达值。

弹匣容量变化的边界：装上扩容/弹鼓**不自动填弹**（弹匣内现有子弹
不变，换弹补到新容量）；卸下后弹匣内子弹可能超过新容量——建议
集成时**保留超额子弹打完为止、不吞弹**，仅 `StartReload` 的满仓
判定改用有效容量（超额时自然不可换弹）。

## 4. 组件 API 速览

`ULDWeaponModComponent`（挂主角，`BlueprintSpawnableComponent`）：

- 定义：`DefaultModDefs()` / `FindModDef(ItemId, OutDef)` /
  `IsModItem(ItemId)` / `GetModSlotForItem(ItemId, OutSlot)`；
  蓝图覆盖走 `ModDefOverrides`（键=ItemId，优先于默认表）。
- 装卸：`CanInstallMod(WeaponId, WeaponType, ModItemId, OutReason)` /
  `InstallMod(...)` / `UninstallMod(WeaponId, Slot)` /
  `UninstallAllMods(WeaponId)`。
- 查询：`GetLoadout(WeaponId)` / `GetInstalledMod(WeaponId, Slot)` /
  `HasAnyMod(WeaponId)` / `GetModdedWeaponIds()`。
- 汇总：`GetModModifiers(WeaponId)`（武器集成唯一入口）+
  `AggregateModifiers(Parts)` 与 `ApplyToDamage / ApplyToHeadshotMultiplier /
  ApplyToFireInterval / ApplyToReloadSeconds / ApplyToMagazineSize /
  ApplyToSpreadDegrees / ApplyToRange` 纯函数。
- 委托：`OnModsChanged(WeaponId, Slot, OldModItemId, NewModItemId)`。
- 存档：`ExportState()` / `ImportState(FLDWeaponModSaveData)`
  （结构在本组件头文件定义；导入逐条校验，坏条目跳过、只广播实际
  变化槽、不标脏、不动背包）。

## 5. 集成接线清单（已完成；保留作落点记录）

### 5.1 主角挂组件

- `LDPlayerCharacter.h`：前置声明 `ULDWeaponModComponent`，加
  `UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category="Systems")
  ULDWeaponModComponent* WeaponMods;`（与 `Equipment` 并列）。
- `LDPlayerCharacter.cpp` 构造：`WeaponMods =
  CreateDefaultSubobject<ULDWeaponModComponent>(TEXT("WeaponMods"));`
  （现有组件构造在该文件约 152~164 行一带，照 `Equipment` 的写法）。
  组件靠 `GetOwner()->FindComponentByClass<ULDInventoryComponent>()`
  现查背包，不需要额外注入引用。

### 5.2 武器读取修正的注入点（已 grep 核实文件/函数）

推荐做法：`ALDWeaponBase` 集成时加一个缓存成员
`FLDWeaponModModifiers CachedMods;` 与刷新函数，在 `InitWeapon`
（`Combat/LDWeaponBase.cpp`）和主角 `OnModsChanged`（WeaponId 与
本武器 `Data->WeaponId` 一致时）刷新；主角侧在
`ULDCombatComponent::EquipSlot`（`Combat/LDCombatComponent.cpp`）
切枪后对新武器刷一次。开火热路径只读缓存，不逐发查表、无 Tick。
（直接每发调 `GetModModifiers` 也可，四槽查表开销可忽略，但缓存
口径更干净。）各读取点：

| 属性 | 注入位置（现有代码） | 改法 |
|---|---|---|
| 伤害 | `ALDWeaponBase::GetEffectiveDamage()`（LDWeaponBase.cpp） | `Data->BaseDamage` 先经 `ApplyToDamage`，再走现有钝刃打折 |
| 爆头/硬直/击退 | `ALDWeaponBase::MakeDamageInfo()`（LDWeaponBase.cpp） | `HeadshotMultiplier` 经 `ApplyToHeadshotMultiplier`；`StaggerPower`/`KnockbackImpulse` 乘对应乘区 |
| 射速/挥砍间隔 | `ALDWeaponBase::CheckCooldown()`（LDWeaponBase.cpp） | `Data->FireInterval` 经 `ApplyToFireInterval` |
| 换弹时长 | `ALDWeaponBase::StartReload()` 的 `SetTimer`（LDWeaponBase.cpp） | `Data->ReloadSeconds` 经 `ApplyToReloadSeconds` |
| 弹匣容量 | `ALDWeaponBase::InitWeapon / StartReload / FinishReload` 三处 `Data->MagazineSize`（LDWeaponBase.cpp） | 统一经 `ApplyToMagazineSize` 取有效容量（建议加 `GetEffectiveMagazineSize()` 辅助，三处共用）；满仓判定与补弹数都用有效容量，超额子弹保留不吞（§3） |
| 体力 | `ALDWeaponBase::ConsumeStamina()`（LDWeaponBase.cpp） | `Data->StaminaCost` 乘 `StaminaCostMultiplier`（查/扣同值） |
| 耐久消耗 | `ALDWeaponBase::ConsumeDurability()`（LDWeaponBase.cpp） | `Data->DurabilityPerUse` 乘 `DurabilityPerUseMultiplier` |
| 散布/射程/衰减 | `ALDRangedWeapon::FireOnePellet()`（Combat/LDRangedWeapon.cpp） | `Data->SpreadDegrees` 经 `ApplyToSpreadDegrees`；`Data->Range` 与 `DamageFalloff` 的 `FullDamageRange/Range` 经 `ApplyToRange`（同倍率） |
| 近战扇形/半径 | `ALDMeleeWeapon::PerformSwingHit()`（Combat/LDMeleeWeapon.cpp） | `Data->MeleeArcHalfAngle` 加 `MeleeArcHalfAngleAdd`；`Data->Range` 经 `ApplyToRange`（缠带射程倍率恒等，未来近战配件可用） |
| 弓拉弓体力 | `ALDBowWeapon::DrawStaminaTick()`（Combat/LDBowWeapon.cpp） | `DrawStaminaPerSec` 乘 `StaminaCostMultiplier`（弓体力不在 `Data->StaminaCost`，别漏这一处）；弓当前不读 `SpreadDegrees`，缠带的散布修正对弓暂不生效，属已知口径 |

切武器自动套用：方案按 WeaponId 存，`EquipSlot` 后新武器按自己的
`Data->WeaponId` 刷缓存即套用其方案；`OnModsChanged` 只刷 WeaponId
匹配的武器（背包里改装非手持武器时手持武器不受影响）。

### 5.3 物品表 / 配方 / 游商登记

- `Systems/LDItemTypes.cpp` 内置默认表加 10 行（§2 登记建议），
  图标走 `T_Icon_<ItemId>` 约定路径自动解析。
- `Systems/LDCraftingComponent.cpp` 默认配方表加 §2 配方（配方 Id
  建议与产物 ItemId 同名，与现有配方口径一致）。
- `World/LDWanderingTrader.cpp` 库存表按 §2 售价轮换上架（或先
  只上防滑缠带/扩容弹匣两件常售，其余靠制作）。

### 5.4 背包面板改装入口 UI（已落，2027-01-01 UI 批；未编译/未真机验）

入口与宿主（二选一选了**背包内嵌**，不经 HUD、未改 HUD 文件）：

- 背包标题行「改装」钮（`BtnWeaponMod`，C++ 兜底自带；WBP 同名
  可选绑定，旧 WBP 无此钮则无入口，同护甲条口径）打开内嵌
  `ULDWeaponModWidget`（`UI/LDWeaponModWidget.h/.cpp`，C++ 构建
  控件、无 WBP 依赖，WBP 子类可绑同名子控件换皮）。面板懒创建
  复用、挂背包根控件全覆盖背包矩形（1400×880 同规格；WBP 根
  建议 Canvas/Overlay），「返回」广播 `OnClosed` 由背包收起回
  格子；关背包一并收起改装面板，下次打开仍是背包。HUD 若要
  独立打开本面板：`CreateWidget<ULDWeaponModWidget>` +
  `BindToPlayer` + 打开时 `RefreshAll` + 绑 `OnClosed` 收起，
  面板互斥由 HUD 管（本批未接，背包内嵌已自洽）。
- 对象 = 当前手持武器（`ULDCombatComponent::GetCurrentWeapon()`
  → `Data->WeaponId/WeaponType`，方案按 WeaponId 跟武器走）。
  四槽条显示瞄具/枪口/弹匣/握把已装配件名/空槽，点已装槽 =
  卸下（`UninstallMod` 返还背包，满包进 `PendingOverflow`、
  状态行注明腾空自动补发）；弓/近战非握把槽显示「不适用」
  禁用。无手持武器时四槽/汇总显示提示，配件列表仍可点、走
  同一失败反馈。
- 修正汇总行：`GetModModifiers(WeaponId)` 经组件 `ApplyTo*`
  纯函数换算有效值与原值对照（伤害/爆头/间隔/弹匣/换弹恒显，
  散布/射程/硬直/击退/体力/耐久消耗/扇形有修正才显；散布只
  对枪械显，弓不读散布字段不冒充生效）。
- 背包配件列表：背包中全部配件物品（`IsModItem`）聚合数量，
  行内写槽位 + 单件修正短文 + 状态（点选安装/替换旧件返还
  背包/已装在这把武器上/不适用当前武器）；点选先
  `CanInstallMod` 预检，失败 `PlayUIError` + 状态行直显
  `OutReason`，成功 `InstallMod`（扣 1 件、旧件返还，满包
  暂存注明）`PlayUIConfirm`。不适用件不藏、点选给原因。
- 事件驱动刷新：绑 `OnModsChanged` / 背包 `OnInventoryChanged` /
  战斗组件 `OnWeaponEquipped`（切武器换方案展示），无 Tick、
  无轮询；行集合变化才重建行，安装执行中延迟重建防销毁正在
  执行点击的行按钮。不动战斗按钮与中间正下方物品栏布局，
  改装只在背包面板内。
- 未做：安装前装前/装后两列对比预览（汇总行已给当前有效值，
  预览留后续）；配件行无图标（文字行，图标资产导入后可加）。

### 5.5 存档 v17 字段（已完成）

`CurrentSaveVersion` 已升 17。实际做法：

1. `Systems/LDSaveGameEx.h`：`#include "Systems/LDWeaponModComponent.h"`
   （或把存档结构挪到 `LDSystemSaveData.h` 并 include 本组件头——
   注意循环 include，推荐前者，与 `FLDInfectionSaveData`/
   `FLDAchievementSaveData` 现有做法一致）；加字段
   `UPROPERTY() FLDWeaponModSaveData WeaponModData;`
   `CurrentSaveVersion` 16→17，版本注释补 v17 一条。
2. 本组件不实现 `ILDSystemSerializable`（防双写）：存档子系统
   显式收集/恢复（同成就口径），旧档 <17 整段跳过；恢复后显式
   刷新全部武器槽修正缓存，不依赖绑定时机。
3. 旧档兼容：v16 及以前无 `WeaponModData` 字段，反序列化为默认
   空结构，`ImportState` 恢复为无改装，与旧档实际状态一致；
   是否按读入版本 <17 整段跳过由集成决定（本组件导入空结构本身
   安全；若同局先改装再读旧档，跳过可保留当前改装，与伙伴犬
   v13 口径一致，推荐跳过）。

### 5.6 图标待补清单

10 张，路径约定 `/Game/UI/Icons/T_Icon_<ItemId>`（源 PNG 在
`Content/UI/Icons/`，走现有 `import_item_icons.py` 流程，清单同步
`Docs/AssetManifest.md`）：

`T_Icon_RedDotSight`、`T_Icon_Scope4x`、`T_Icon_Suppressor`、
`T_Icon_Compensator`、`T_Icon_ExtendedMag`、`T_Icon_QuickMag`、
`T_Icon_DrumMag`、`T_Icon_VerticalGrip`、`T_Icon_LaserSight`、
`T_Icon_GripWrap`。10 件 PNG 已由生成器补齐并同步三处清单（当时 50 件，投掷物集成批补 2 件、畜牧/照明弹集成批补 3 件后现 87 件）；.uasset 导入
待装配第 3 步，未导入时 UI 回退分类色块+首字。

### 5.7 外观表现（已做，未编译/未真机验）

配件外观挂件已落地：`Combat/LDWeaponModVisuals.h/.cpp`
（`ULDWeaponModVisualsComponent`，`ALDWeaponBase` 构造挂载）。
口径与主角护甲板片一致：引擎 BasicShapes（Cube/Cylinder）基础形
缩放拼装 + BasicShapeMaterial 动态材质染色，末世低饱和、按配件
档位区分（Common 土褐布 / Uncommon 橄榄 / Rare 暗钢 / Epic 暗钢
+锈铁点缀），非白膜；挂件无碰撞、不生成重叠事件、不投阴影、
不吃贴花，默认均衡档不涨阴影/物理负载，无 Tick、热降级静默
不弹窗（静态挂件不读热状态；激光束例外，见下条）。

四槽形态（规格表在 `LDWeaponModVisuals.cpp`，每件 3~8 个基础形，
四槽全装约 20 件以内）：

- **瞄具**：红点 = 矮橄榄盒体+暗红前镜片+顶旋钮；4 倍镜 = 暗钢
  长镜筒+物镜筒+深玻璃镜片+锈铁装饰环+双镜脚。
- **枪口**：消音器 = 自枪口向 +X 延伸的长暗钢筒；补偿器 = 短粗
  筒+顶部锈铁泄气口块，两者剪影分清。
- **弹匣**：扩容 = 两段微弯加长橄榄匣；快速 = 标准匣+底部拉环；
  弹鼓 = 侧向大暗钢圆盘+锈铁轴盖。
- **握把**：垂直握把 = 护木下橄榄小柱；激光指示器 = 侧置暗钢
  小盒+亮红镜头点+**激光束**（见下段）；防滑缠带 = 后握把三道
  土褐/橄榄缠带（弓/近战同锚点）。

激光束（已做，未编译/未真机验）：装 `LaserSight` 时自镜头前端面
沿武器本地 +X 发一根细圆柱单网格（独立于挂件池、懒创建，从未
装激光不建），无碰撞/无阴影/不吃贴花/不作遮挡体。长度 =
min(武器有效射程（配件修正后，与开火同口径）, 上限
`LaserBeamMaxLengthCm` 默认 4000cm)，无武器 Data 时用上限；
低频定时器（默认 0.1s，非 Tick）以 Pawn+Visibility 双通道射线
（与 `LDRangedWeapon` 同口径，忽略武器本体与持有者）做命中
截断，方向跟枪身根组件 +X、不跟相机。**无正式半透明/自发光
材质资产**：回退 BasicShapeMaterial 动态染色 + HDR 亮红
（`Color`/`BaseColor`/`EmissiveColor` 同写），是不透明细圆柱、
非真半透明，正式材质资产落地后只换母材质。手机口径：均衡
（默认）/极致全长全频；流畅档长度×0.5、直径×0.8、射线每 3
次回调一次；热降级 1 级长度×0.6、射线每 2 次一次，2 级起
静默关闭、冷却后定时器自动恢复（读
`ULDQualitySettings::GetCurrentTier/GetThermalStep`，同震屏
读法，不弹窗）。卸下激光/换其他握把件/全隐藏停表隐藏，切武器
后旧武器 Actor 隐藏时光束同步隐藏且不射线，销毁经 `EndPlay`
停表、网格随武器 Actor 销毁，均不残留。开关/上限/直径/间隔
在武器蓝图 Details 的 `WeaponModVisuals|Laser` 分类可调。
- 查不到的配件 Id（蓝图覆盖新增件/坏数据）回退该槽锈铁默认件，
  不崩、不留空洞；无配件时挂件全隐藏，挂件池懒创建（从未改装
  的武器一件都不建，零额外负载），建好复用只切显隐/变换/颜色。

刷新触发（事件驱动，与修正缓存同源）：`ALDWeaponBase::
RefreshWeaponMods` 末尾把 `GetLoadout(WeaponId)` 喂给
`ModVisuals->RefreshVisuals`。装/卸/替换经既有 `OnModsChanged`
委托（`HandleModsChanged` 只刷 WeaponId 匹配的武器）、切武器
`EquipSlot`/`SetWeaponInSlot`、读档恢复后存档子系统显式刷新、
`InitWeapon` 均汇到此处，外观恒与当前方案一致；非手持武器随
Actor 隐藏一并隐藏。改装组件逻辑未动（委托原本就有）。

**贴合位置待编辑器校准**：四槽锚点（`OpticAnchor`/`MuzzleAnchor`/
`MagazineAnchor`/`GripAnchor`，武器本地坐标 +X 朝前/+Z 朝上）与
规格表偏移均为骨架猜测值，武器正式网格与 `WeaponSocket` 定版后
在武器蓝图 Details 里校准锚点即可，不改代码；校准前挂件位置
大概率与枪身有偏差，不要据此宣称贴合。极致档细节网格后置。

## 6. 未做 / 待字段（如实标注）

- **暴击率**：工程无暴击字段/结算，配件不提供暴击率；「暴击」手感
  以爆头倍率加区承载。未来加暴击系统时在本结构加
  `CritChanceAdd` 并在受击结算注入。
- **后坐力**：工程无后坐字段（相机震屏走 `LDCameraShake` 固定
  口径），配件以散布承载稳定性；未来震屏按武器参数化时可加
  `RecoilMultiplier`。
- **消音器降噪**：感染者警戒/枪声传播无半径字段，消音器当前只有
  数值取舍（降伤换聚拢）；警戒半径字段落地后给消音器加降噪修正
  才是完整形态。
- **瞄具开镜倍率**：无 ADS/开镜 FOV 系统，红点/4 倍镜当前只有
  数值修正；开镜系统落地后瞄具应带倍率参数。
- **配件耐久/品质词条**：配件无独立耐久、不随机词条（与护甲单件
  耐久口径不同，配件是可堆叠物品）；品质只体现在物品表
  `Quality` 展示色。
- 数值未经真机手玩，售价/配方为骨架建议值。

## 7. 未验项

- 未编译（本机无 UE5/无显卡）：UHT 对四参数动态多播委托
  （`FOnLDWeaponModsChanged`）、`TMap<FName, FLDWeaponModDef>`
  蓝图暴露、结构体默认构造初始化 `ModItemIds` 等需首次编译确认。
- 未真机验：装/卸/替换/满包暂存/切枪套用/读档恢复全流程，
  以及均衡档帧率（本系统无 Tick、开火只读缓存，预期无帧率影响，
  但未实测不宣称）。
- 集成已完成（2027-01-01 v17）：主角挂 `WeaponMods`+getter；物品表
  10 件（Tool/堆叠 5/负重品质按 §2）、配方 10 条、游商 10 件各限量 1
  （库存结构无每日轮换，未轮换如实标注）、图标 10 件已生成（默认表
  当时 50 件三处同步，现 87 件）；武器 `CachedMods` 缓存+`RefreshWeaponMods`
  （InitWeapon/切枪/OnModsChanged）注入伤害/爆头/间隔/换弹/弹匣/
  散布/射程/硬直/击退/体力/耐久/近战扇形/弓体力，超额子弹保留；
  存档 v17 `WeaponModData` 显式收集/恢复（旧档 <17 跳过）。
- 激光束已做（§5.7），未编译/未真机验：光束方向跟枪身 +X 与
  瞄准方向是否一致、直径 0.5cm 在均衡档动态分辨率下是否断续、
  HDR 亮红不透明圆柱的观感、命中截断 0.1s 节拍的跟手感、流畅
  档/热降级减弱与恢复、卸下/切枪/销毁无残留，均待真机验。
  配件外观挂件已做（§5.7），未编译/未真机验、锚点贴合待正式
  武器网格定版后在编辑器校准（激光束起点随 GripAnchor 一并校）。

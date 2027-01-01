# 伤势系统（Wound System：出血 + 骨折）

对标《明日之后》伤势机制的原创实现：受击概率出血（持续掉血、绷带止血）、坠落/重击概率骨折（移速大降+禁疾跑、夹板固定后恢复期自愈）。

- 代码：`Source/LastDawn/Systems/LDWoundComponent.h/.cpp`（`ULDWoundComponent`，只挂主角）
- 物品：`Bandage`（绷带）、`DisinfectantBandage`（消毒绷带）、`SimpleSplint`（简易夹板，Consumable/堆叠5/0.4kg/快捷栏可用/不回血，随身配方 Plank×1+Fiber×2、5s，图标已生成，默认表图标现 87 件）均已登记 `LDItemTypes` 内置默认表
- 状态：**已集成**（2027-01-01 集成批：主角挂组件、受伤判定、移速/疾跑/体力惩罚、用药预判、HUD 伤势小字+Toast、死因 `Bleeding`、重生/新游戏清状态、存档 v27 `WoundData` 显式收集/恢复且 <v27 跳过）；**未编译验证**（本机无 UE5 工具链），数值骨架值待真机手玩调平衡。坠落骨折未接（工程无坠落伤害/落地落差检测，`NotifyFallLanding` 无现成落点）

## 手机架构口径

- 无常驻 Tick：仅有出血或骨折时跑低频定时器（默认 2s 一拍）结算掉血/凝血/恢复进度，无伤势自动停表，零轮询（与感染组件同形态）。
- 静默无弹窗：不弹窗、不播提示音；HUD 只绑委托刷新伤势图标，状态变化 Toast 走 Normal 轻提示不打断操作。出血掉血走静默扣血（不播受伤音效/不震屏，与感染中重度掉血同口径）。
- 惩罚以倍率接口暴露（`GetMoveSpeedMultiplier()` / `GetStaminaRegenMultiplier()` / `CanSprint()`），集成层查询相乘，本组件不直接改移速/体力恢复，避免与感染、潜行、涉水、热降级倍率互相覆盖。
- 流畅档/热降级不涉及表现，无需处理；默认均衡档/极致档数值口径不受本系统影响。

## 出血

### 触发概率

最终概率 = 基础概率 × 伤害量系数 × 难度倍率 × 护甲折算 × 外部倍率，钳到上限 0.90；触发判定共用 3s 冷却（防霰弹多丸/连环命中反复掷骰）。触发后 30% 为重度、70% 为轻度；已轻度时再次触发按 30% 升级重度，否则维持轻度并刷新凝血计时；已重度不再掷骰。

| 伤害类型 `ELDDamageType` | 基础概率 |
| --- | --- |
| 近战 `Melee`（感染者爪击） | 0.12 |
| 子弹 `Bullet` | 0.35 |
| 箭矢 `Arrow` | 0.25 |
| 爆炸 `Explosive` | 0.30 |
| 火焰 `Fire` | 0.05 |
| 环境/摔落 `Environment` | 0.15 |
| 喷吐/毒液 `Spit`、电击 `Electric` | 0（不破皮，走感染/DoT/灼伤口径） |

- 伤害量系数 = `Clamp(FinalDamage / 20, 0.5, 2.0)`（`FinalDamage` 为护甲/难度结算后实际扣血）。
- 四肢命中（`ELDHitZone::Limb`）概率 ×1.3。
- 难度倍率（组件内读 `ULDDifficultySettings::GetDifficulty()` 映射）：剧情 ×0.6 / 标准 ×1.0 / 末世 ×1.4。
- 护甲折算（组件内读 `ULDEquipmentComponent::GetDamageReductionFraction()`）：概率 ×(1 − 减伤比例 × 0.7)，满减伤 0.75 时约降 52%，不完全免疫。
- 外部倍率：`SetExternalChanceMultiplier()`（技能/增益用，默认 1.0，钳 0~2）。

### 结算与治疗

| 等级 | 掉血 | 自停 | 体力恢复倍率 |
| --- | --- | --- | --- |
| 轻度 `Light` | 0.30/s（约 18/分钟） | 90s 自然凝血 | ×0.85 |
| 重度 `Heavy` | 0.80/s（约 48/分钟） | 不自停 | ×0.65 |

- 绷带 `Bandage`：轻度 → 止血；重度 → 降为轻度（还需再处理一次）。
- 消毒绷带 `DisinfectantBandage`：任意出血 → 止血（降感染 18 + 回血 15 走既有结算，不重复）。
- 出血本身不降移速（靠掉血施压）。

## 骨折

### 触发概率

- 重击：单次最终伤害 ≥25 才掷骰，概率 = (0.15 + 超出量 × 0.015) × 难度/护甲/外部修正（30 点伤害约 0.225、50 点约 0.525，未计修正），与出血共用 3s 冷却、同一击可双触发。
- 坠落：落差 <350cm 不掷骰，350~800cm 线性插值到上限 0.85（护甲折算减半）。**工程目前无坠落伤害/落地落差检测**，入口 `NotifyFallLanding(FallHeightCm)` 已预留，待坠落伤害落地后接线并真机校准高度口径。

### 结算与治疗

| 状态 | 移速倍率 | 疾跑 | 体力恢复倍率 | 自愈 |
| --- | --- | --- | --- | --- |
| 未处理 `Fractured` | ×0.55 | 禁 | ×0.70 | 不自愈 |
| 恢复期 `Recovering` | ×0.70 → ×0.95（随进度） | 进度 ≥50% 后可 | ×0.85 | 300s 期满自愈 |

- 简易夹板 `SimpleSplint`：未处理 → 恢复期；已在恢复期重复使用不消耗。
- 只有骨折时用绷带类：返回 `NeedsSplint`，不消耗，提示需要夹板。

## 治疗判定（不消耗逻辑）

`PreviewTreat(ItemId)` 预判不改状态，`TryTreat(ItemId)` 执行并返回同一枚举 `ELDWoundTreatResult`：

| 结果 | 含义 | 消耗 |
| --- | --- | --- |
| `TreatedBleeding` / `TreatedFracture` / `TreatedBoth`（预留复合医疗包） | 确有疗效 | 消耗 |
| `NoWound` | 无对应伤势 | 不消耗 |
| `WrongItem` | 非医疗物品 | 不消耗 |
| `NeedsSplint` | 只有骨折却用绷带类 | 不消耗 |
| `AlreadyRecovering` | 骨折已固定 | 不消耗 |

注意绷带类同时回血（物品表 `RestoreHealth`）：无出血但掉血时是否拦截整次使用由集成层决定，建议仅满血且无伤势才拦截；消毒绷带同时降感染，须与感染侧联合预判（任一有疗效即消耗），防误拦。

## 接口清单

- 查询：`GetBleedingLevel()` / `GetFractureState()` / `IsBleeding()` / `HasFracture()` / `HasAnyWound()` / `GetFractureRecovery01()` / `GetWoundDisplayName()`
- 惩罚倍率：`GetMoveSpeedMultiplier()` / `GetStaminaRegenMultiplier()` / `CanSprint()`
- 概率修正：`SetExternalChanceMultiplier(Multiplier)` / `GetExternalChanceMultiplier()`（难度与护甲已在组件内接）
- 触发：`NotifyHitTaken(FinalDamage, DamageType, HitZone)` / `NotifyFallLanding(FallHeightCm)` / `ApplyBleeding(Level)` / `ApplyFracture()`（后两者绕概率，事件脚本用）
- 治疗：`IsWoundTreatmentItem(ItemId)` / `PreviewTreat(ItemId)` / `TryTreat(ItemId)`
- 死亡重置：`ResetForRespawn()`（清零+停表+广播，幂等；不自动绑 `OnDeath`，避免死亡界面伤势图标先清空）
- 存档：`FLDWoundSaveData` + `ExportState()` / `ImportState(Data)`（不走 `ILDSystemSerializable` 通用分发，存档子系统显式收集/恢复以便 <v27 版本守卫，防双写）
- 委托：`OnBleedingChanged(OldLevel, NewLevel)` / `OnFractureChanged(OldState, NewState)` / `OnFractureRecoveryProgress(Recovery01)`

## 集成点（2027-01-01 集成批已逐条落地，坠落第 3 条除外：无坠落检测落点）

1. **主角挂组件**：`ALDPlayerCharacter` 构造 `CreateDefaultSubobject<ULDWoundComponent>`（与感染并列），只挂玩家；头文件加 `Wound` 成员指针（与 `Infection` 同口径）。
2. **受伤接线**：`ULDDamageReceiverComponent::ApplyDamageInfo` 扣血后、感染累积判定旁并列调 `NotifyHitTaken(FinalDamage, Info.DamageType, Info.HitZone)`（`!Info.bIsDotTick` 且拥有者是玩家时）；感染者直扣路径 `ApplyDamageWithoutReceiver` 目标是玩家时同理补调。护甲完全挡下（`FinalDamage<=0` 已提前返回）不判定。
3. **坠落接线**（待坠落伤害系统）：落地检测算出落差后调 `NotifyFallLanding(落差cm)`；若同时做坠落扣血，走 `Environment` 类型 + `NotifyHitTaken` 掷出血骰。两骰共用冷却，坠落路径建议届时加绕冷却参数。
4. **移速/疾跑落地**：主角 Tick 的 `MaxWalkSpeed` 合成处在感染倍率旁再乘 `GetMoveSpeedMultiplier()`（含蹲伏合成值）；`StartSprint`/`SetSprinting` 加 `CanSprint()` 守卫，疾跑维持处骨折后能停跑（Tick 合成处顺带判 `!CanSprint()` 清 `bSprinting`，或绑 `OnFractureChanged`）。
5. **体力落地**：`ULDSurvivalComponent` 降频 Tick 体力恢复合成处在感染倍率旁再乘 `GetStaminaRegenMultiplier()`。
6. **用药接线**：`ULDInventoryComponent::UseItemInSlot` 扣格前 `PreviewTreat` 预判，`Treated*` 才扣格并在扣格后 `TryTreat`；`NeedsSplint`/`AlreadyRecovering` 不消耗返回 false（错误音 + Toast）；`NoWound` 绷带类仅满血拦截；消毒绷带与感染侧联合预判。
7. **HUD**：伤势图标绑 `OnBleedingChanged`/`OnFractureChanged` 显隐着色（轻度黄/重度红/骨折橙），文案 `GetWoundDisplayName()`，恢复进度环绑 `OnFractureRecoveryProgress`；无伤势隐藏。状态变化 Toast 走 Normal（「你开始流血了，用绷带止血」「骨折了，需要夹板固定」「血止住了」「骨折痊愈了」），不进战斗按钮区、不挡物品栏。
8. **存档**：`ULDSaveGameEx` 加 `FLDWoundSaveData WoundData` 字段 + include 本头文件，`CurrentSaveVersion` 26→27 并登记版本注释；组件补 `ILDSystemSerializable` 继承与 `ExportToSave`/`ImportFromSave` 转发（照感染组件）；读档按读入版本 <27 跳过 `ImportState`（旧档默认无伤势，不清活状态）。凝血剩余/触发冷却不落盘。
9. **死因枚举**：给 `ELDDamageSource`（`LDSurvivalComponent.h`）尾部追加 `Bleeding`（DisplayName「失血」），`GetDeathCauseText` 加文案（如「血一点点流干了，你倒在了长夜里。」）；追加后组件掉血改走该来源，当前暂借 `Environment` + 明细「失血」（死因文案暂为「长夜的荒野吞没了你。」）。
10. **新物品「简易夹板」**：Id `SimpleSplint` 登记 `LDItemTypes` 内置默认表（Consumable、堆叠 5、0.4kg、快捷栏可用、`RestoreHealth=0`）；配方随身制作 `Plank x1 + Fiber x2`、5s；图标 `T_Icon_SimpleSplint` 待制作（缺图回退色块）。与组件同批上线，否则骨折无处理入口（或先只开出血线、骨折概率临时置 0）。
11. **重生**：与 `RestoreFull` / 感染 `ResetForRespawn` 并列调 `ResetForRespawn()`。

## 未验证项

- 未编译（本机无 UE5 工具链）：UHT/编译错误、委托签名蓝图绑定待构建机首次编译确认。
- 已集成未真机：触发概率/惩罚手感/HUD 小字位置待真机验；坠落骨折未接（无坠落检测）。
- 数值未真机校准：触发概率、掉血速率、凝血/恢复时长、坠落高度口径（坠落伤害系统尚不存在）均为骨架值。
- 死因已走专属 `ELDDamageSource::Bleeding`（尾部追加，文案「血一点点流干了，你倒在了长夜里。」）。

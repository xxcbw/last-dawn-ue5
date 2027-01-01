# 感染值系统（Infection System）

对标《明日之后》健康/感染机制的原创实现：感染值 0~100，累积、衰减、阶段惩罚、药物治疗、存档。

- 代码：`Source/LastDawn/Systems/LDInfectionComponent.h/.cpp`（`ULDInfectionComponent`，只挂主角）
- 物品：`AntiInfectionSerum`（抗感染药剂）、`DisinfectantBandage`（消毒绷带）已登记 `LDItemTypes` 内置默认表
- 状态：**未编译验证**（本机无 UE5 工具链），按 UE5.5 API 编写；数值均为骨架值，待真机手玩调平衡

## 手机架构口径

- 无常驻 Tick：仅感染值 >0 或身处毒雾区时跑低频定时器（默认 2s 一拍）结算衰减/毒雾累积/周期掉血，空闲自动停表，零轮询。
- 篝火加速不查篝火位置：复用 `ALDCampfire` 既有 1Hz `ProximityCheck` 主动调 `ApplyCampfireRest`（与体温 `ApplyCampfireWarmth` 同口径）。
- 静默无弹窗：不弹窗、不播提示音；HUD 只绑委托刷新感染条。周期掉血走静默扣血（不播受伤音效/不震屏，与饥饿衰减同口径）。
- 广播节流：定时器结算累计变化 ≥0.25 或阶段变化才广播 `OnInfectionChanged`；事件驱动改值（命中/用药/重置）恒广播。

## 数值与阶段

| 阶段 | 感染值 | 效果 |
| --- | --- | --- |
| 无症状 `None` | <30 | 无 |
| 轻度 `Mild` | 30~60 | 体力恢复 ×0.7 |
| 中度 `Moderate` | 60~85 | 体力恢复 ×0.5；周期掉血 0.15/s |
| 重度 `Severe` | >85 | 体力恢复 ×0.35；掉血 0.45/s；移速 ×0.85 |

惩罚以倍率接口暴露（`GetStaminaRegenMultiplier()` / `GetMoveSpeedMultiplier()`），集成层查询相乘，本组件不直接改移速/体力恢复，避免与其他倍率互相覆盖。

### 累积来源

| 来源 | 默认增量 | 入口 |
| --- | --- | --- |
| 感染者命中 | +4/次（Boss 传 Scale 1.5~2） | `NotifyInfectedHit(Scale)` 或 `AddInfection(Amount, ELDInfectionSource::InfectedAttack)` |
| 喝浑水 | +6 | `DrinkDirtyWater()` |
| 吃生肉/生鱼 | +5 | `EatRawFood()` |
| 毒雾区 | +0.8/s（区内不衰减） | `EnterToxicZone(GainPerSec)` / `ExitToxicZone()`（可重叠计数） |

约 7~8 次感染者命中（无治疗）进轻度。

### 衰减与治疗

- 自然衰减 0.008/s（≈0.48/分钟，30 点约 1 小时）——逼玩家用药/回营。
- 篝火边休息额外衰减：中心 0.05/s、边缘按 `0.25+0.75*Warmth01` 折算，中心合计约 3.5/分钟。
- 抗感染药剂 −45；消毒绷带 −18（另回血 15，走物品表 `RestoreHealth` 既有结算）。
- `UseAntiInfectionItem(ItemId)`：无症状或非抗感染物品返回 `false`，集成层据此不消耗物品。

## 接口清单

- 查询：`GetInfectionValue()` / `GetInfection01()` / `GetStage()` / `GetStageDisplayName()` / `IsInToxicZone()` / `GetLastGainSource()`
- 惩罚倍率：`GetStaminaRegenMultiplier()` / `GetMoveSpeedMultiplier()`
- 累积：`AddInfection(Amount, Source)` / `NotifyInfectedHit(Scale)` / `DrinkDirtyWater()` / `EatRawFood()` / `EnterToxicZone(GainPerSec)` / `ExitToxicZone()`
- 治疗：`ReduceInfection(Amount)` / `UseAntiInfectionItem(ItemId)` / `IsAntiInfectionItem(ItemId)` / `ApplyCampfireRest(Warmth01, DeltaSeconds)`
- 死亡重置：`ResetForRespawn()`（清零+清毒雾计数+停表+广播，幂等；不自动绑 `OnDeath`，避免死亡界面感染条先清空）
- 存档：`FLDInfectionSaveData` + `ExportState()` / `ImportState(Data)`
- 委托：`OnInfectionChanged(Value, Stage)` / `OnStageChanged(OldStage, NewStage)`

## 集成点（主线做）

1. **主角挂组件**：`ALDPlayerCharacter` 构造 `CreateDefaultSubobject<ULDInfectionComponent>`，只挂玩家。
2. **伤害接线**：`ULDDamageReceiverComponent` 感染者/Boss 命中结算后、感染者直扣路径扣血后调 `NotifyInfectedHit(Scale)`；护甲是否减感染增量由集成决定（建议与减伤比例同乘）。
3. **饮食/用药接线**：`ULDInventoryComponent::UseItemInSlot` 里——`RawMeat`/`RawFish` 调 `EatRawFood()`；`AntiInfectionSerum`/`DisinfectantBandage` 调 `UseAntiInfectionItem(ItemId)`，返回 false 不消耗。`DirtyWater` 当前是 Resource 类不可直接饮用，若放开饮用调 `DrinkDirtyWater()`。
4. **毒雾区**：区域 Actor `BeginOverlap`/`EndOverlap` 调 `EnterToxicZone()`/`ExitToxicZone()`；区域销毁时玩家仍在内须补调 Exit（重生重置兜底）。
5. **篝火**：`ALDCampfire::ProximityCheck` 里与 `ApplyCampfireWarmth` 并列调 `ApplyCampfireRest(GetWarmth01(玩家位置), CheckInterval)`。
6. **惩罚落地**：生存 Tick 体力恢复乘 `GetStaminaRegenMultiplier()`；主角移速计算处乘 `GetMoveSpeedMultiplier()`，绑 `OnStageChanged` 重算（不每帧查）。
7. **HUD**：感染条绑 `OnInfectionChanged` 刷新填充/颜色，文案用 `GetStageDisplayName()`；无症状可隐藏整条。
8. **存档**：`ULDSaveGameEx` 加 `FLDInfectionSaveData InfectionData` 字段，收集时 `ExportState()`、读档分发时 `ImportState()`；旧档无字段默认 0，天然兼容。另建议 `ELDDamageSource` 尾部追加 `Infection` 一项——周期掉血当前借 `Poison` 来源+明细「感染」拼死因文本，追加后改走专属来源。
9. **重生**：与 `ULDSurvivalComponent::RestoreFull()` 并列调 `ResetForRespawn()`。
10. **物品来源**：两件药的制作配方/掉落/搜刮来源待补（否则玩家拿不到）；图标按 `T_Icon_<ItemId>` 约定待制作，缺图 UI 回退色块。

## 未验项

- 未编译（无 UE5 工具链）：UHT 反射、委托签名、定时器 API 待首次编译确认。
- 未真机：累积/衰减/掉血速率手感、HUD 感染条、毒雾区与篝火接线均未实测。
- 集成未做：上述 10 项接线前，感染值不会在游戏内变化（组件未挂主角、物品使用不触发疗效）。

# 战斗系统（Combat/）— 集成说明

> ⚠️ **代码未编译验证**：本目录全部代码在本机（无显卡、编不了 UE5）编写，
> 结构与 API 按 UE 5.5 写。第一次在装有 UE5.5 的电脑上编译时需修可能的报错，
> 修完再谈手感数值。公众 v58 / 网页开发版与本目录无关，未改动任何现有文件。

## 文件清单

| 文件 | 内容 |
|---|---|
| `LDCombatTypes.h` | 伤害类型/命中部位/武器/弹药/感染者种类枚举，`FLDDamageInfo`，掉落表条目，Boss 阶段配置，弹药→背包资源名、骨骼→部位、距离衰减工具 |
| `LDCombatData.h` | 数据驱动配置：`ULDWeaponData` / `ULDInfectedData` / `ULDBossData`（DataAsset） |
| `LDDamageReceiverComponent` | 受击结算：弱点倍率、类型抗性、硬直累积、击退、DoT、死亡掉落；扣血转发给现有 `ULDSurvivalComponent` |
| `LDWeaponBase` | 武器基类：耐久/钝刃、弹匣+备弹（背包）、换弹、冷却、体力消耗 |
| `LDMeleeWeapon` | 近战：一挥一次扇形判定（命中检测节流），判定延迟对齐动画 |
| `LDRangedWeapon` | 枪械：即时命中+散布+霰弹多弹丸+距离衰减；子弹不做 Actor，特效走池 |
| `LDBowWeapon` | 弓：按住拉弓蓄力、松开放箭，箭矢池化投射物、可回收 |
| `LDProjectile` | 池化投射物：手动弹道+线段扫掠（箭/毒液/Boss 弹幕共用），溅射；箭按伤害类型 `Arrow` 挂 SM_Arrow 正式网格（70cm、无阴影无碰撞），毒液/弹幕恢复默认外观，池复用不残留 |
| `LDCombatComponent` | 玩家战斗组件：3 格快捷栏、攻击/换弹/切枪转发、触屏瞄准辅助、连发 |
| `LDInfectedSpeciesComponent` | 五种感染者：数值灌入现有类 + 扑击/冲锋重击/喷吐拉距/夜行者昼夜差；Tick 按距离分级 |
| `LDNightRaidManager` | 夜袭波次：波次表/自动生成、预算选怪、同屏上限、对象池刷怪与尸体回收、池预热 |
| `LDBossCharacter` | Boss 骨架：继承 `ALDInfectedCharacter`，阶段切换+技能（冲锋/重击/召唤/弹幕）+前摇预警 |
| `LDLootDrop` | 池化掉落物：吸附拾取进背包，超时回池 |
| `LDPooledEffect` | 池化特效基类（生命周期管理，粒子在蓝图子类挂） |

## 手机口径（与工程架构一致）

- **对象池**：感染者/箭矢/毒液/掉落/特效全部走现有 `ALDObjectPool::Acquire/Release`；
  无池时才 Spawn 兜底（骨架期）。夜袭管理器 `PrewarmPool()` 白天预热，夜里刷怪零 Spawn 尖峰。
- **命中检测节流**：近战一挥一扫；枪械一发一条 Trace；投射物每帧一条线段 Trace；
  受击表现 0.08s 节流广播（霰弹不刷爆动画）。
- **Tick 分级/降频**：武器/受击组件无 Tick（时间戳+定时器）；感染者种类组件近 0.15s/远 0.6s/超远停；
  夜袭管理器 0.5s；Boss 0.2s；掉落物 0.1s 且超吸附半径零开销。
- **同屏上限**：夜袭 `MaxAlive` 默认 14（均衡档建议值；流畅档 10、极致档 20，由画质线动态调）。
- **数据驱动**：全部数值在 DataAsset，调平衡不改代码。

## 集成点（需要改现有文件/蓝图的地方，本目录未动它们）

1. **玩家** `ALDPlayerCharacter`：`ULDCombatComponent` + `ULDDamageReceiverComponent`
   已由 C++ 构造挂好，蓝图不要再加同类组件，只在 Details 里调参数；
   `Attack()` 有武器转发 `Combat->PressAttack()`、空手扇形兜底，松开接 `ReleaseAttack()`
   （弓放箭/连发停火需要松开事件）。换弹/切枪按钮接 `PressReload()` / `EquipSlot(0/1/2)`。
   手部骨骼插槽名约定 `WeaponSocket`。
2. **感染者蓝图**（`BP_Infected_*`，父类 `ALDInfectedCharacter`）：
   `ULDDamageReceiverComponent` 已由 C++ 构造挂好（组件名 `DamageReceiver`），
   蓝图不要再加，只选中原生组件调 Details（弱点/抗性/掉落物类 `ALDLootDrop` 填在此处，
   防重复说明见 `Docs/InfectedBlueprints.md`）；只需另加 `ULDInfectedSpeciesComponent`
   （装配脚本自动尝试添加），种类组件填喷吐投射物类。
   注意：种类组件会把生存组件的饱食/水分衰减关掉（感染者不饿死），这是有意为之。
3. **对象池**：关卡放一个 `ALDObjectPool`，引用分发给夜袭管理器、战斗组件、各种类组件、Boss。
   现有池 `Acquire` 只做显隐/碰撞/Tick 开关，**不重置状态**——本目录各系统在 Acquire 后
   自行重置（`ApplySpecies` / `Launch` / `InitDrop` / `ResetForRaid`），调用方别漏。
   建议后续给池加 `Prewarm(Class, Count)` 与上限淘汰，本目录已用 `PrewarmPool` 绕开。
4. **昼夜** `ALDDayNightCycle`：入夜（`IsNight()` 变 true）调 `NightRaidManager->StartRaid(DayCount)`，
   天亮调 `EndRaid()`；同时把 `bIsNight` 同步给种类组件 `SetNight()`（夜行者昼夜差、移速切换）。
   现有昼夜代码已遍历 AIController 写 `bIsNight`，在此基础上加两行即可。
5. **HUD**：战斗按钮（常驻右下）→ `PressAttack/ReleaseAttack/PressReload`；快捷栏（中间正下方）→
   `EquipSlot`；弹药/耐久显示监听武器 `OnAmmoChanged` 与 `GetDurabilityFraction()`；
   弓蓄力条读 `ALDBowWeapon::GetChargeFraction()`；夜袭波次提示监听 `OnWaveStarted`；
   Boss 血条/阶段监听 `OnPhaseChanged`，技能预警圈监听 `OnSkillTelegraph`。
6. **存档** `ULDSaveGame`：需新增武器栏状态（每格 WeaponId/耐久/弹匣子弹）与当前格，
   读档后 `InitWeapon` + `RestoreState`。弹药备弹已在背包里，随现有 Inventory 存档，无需新增。
   存档槽位与网页版/v58 隔离口径不变。
7. **Build.cs**：本目录只用了现有依赖（Core/Engine/AIModule 等），不改也能编。
   若要 C++ 里直接挂 Niagara 组件，给 `PublicDependencyModuleNames` 加 `"Niagara"`，
   再在 `LDPooledEffect` 加 `UNiagaraComponent` 成员；不加则特效全在蓝图子类里挂，一样能用。
8. **碰撞通道**：沿用现有口径——Pawn 通道判角色、Visibility 判墙体。
   感染者/玩家胶囊体需对 Pawn 通道 Block（现有 `Attack()` 已按此假设），模型骨骼网格
   若要爆头判定需开启物理资产并让 Trace 命中骨骼（`Hit.BoneName`），骨骼命名约定见
   `LDCombatStatics::HitZoneFromBone`（head/neck=头，arm/leg/hand/foot=四肢）。
9. **Boss 召唤计数**：Boss 召唤的小怪不计入夜袭管理器 `AliveCount`（管理器巡检不到），
   同屏总数靠 `SummonCountPerCast` 配置控制；正式版建议给管理器加
   `RegisterExternal(AActor*)` 接口让召唤怪也进巡检/回池流程。
10. **内容资产**（编辑器里建，`Content/Combat/Data/`）：5 个 `ULDInfectedData`、
    武器 `ULDWeaponData`（斧/矛/弓/手枪/步枪/霰弹起步）、1 个 `ULDBossData`、
    投射物蓝图（箭/毒液）、掉落物蓝图、特效蓝图（枪口焰/命中/血雾）。

## 建议初始数值（骨架手感起点，真机手玩后调）

感染者（预算=夜袭点数）：

| 种类 | 血量 | 移速昼/夜 | 伤害 | 预算 | 解锁天 | 特点 |
|---|---|---|---|---|---|---|
| 普通 | 80 | 380/460 | 12 | 1 | 1 | 靠数量；爆头 ×2.5 |
| 疾跑者 | 55 | 560/640 | 10 | 2 | 2 | 中距扑击，冷却 5s |
| 喷吐者 | 65 | 340/400 | 8+毒3/s×4s | 3 | 3 | 保持 1100 距离喷吐溅射；免疫毒液（Spit 抗性 0） |
| 夜行者 | 90 | 昼迟缓/夜 620 | 夜 ×1.6 | 3 | 4 | 白天速度 ×0.55，夜晚高攻速 |
| 坦克 | 650 | 300/340 | 28 | 8 | 5 | 子弹抗性 0.5、击退抗性 0.85、硬直阈值 160、冲锋+重击 |

武器：

| 武器 | 伤害 | 间隔 | 弹匣/换弹 | 耐久 | 备注 |
|---|---|---|---|---|---|
| 石斧（近战） | 34 | 0.65s | — | 80 | 扇形 70°，最多 2 目标，体力 8 |
| 木棍（近战） | 20 | 0.5s | — | 60 | 扇形 80°，最多 3 目标，击退/硬直高，体力 6 |
| 长矛（近战） | 26 | 0.5s | — | 100 | 距离 260，扇形 45°（无对应物品，未登记） |
| 木弓 | 45（满蓄） | 拉弓 0.9s | 逐发取箭 | 60 | 爆头 ×1.5，箭回收 50%（物品 WoodenBow 已登记，工作台 Wood×6+Fiber×3，装备入 1 号弓槽） |
| 手枪 9mm | 28 | 0.32s | 12 / 1.6s | 120 | 爆头 ×2，衰减至 40% |
| 步枪 5.56 | 24 | 0.11s 连发 | 30 / 2.2s | 150 | 爆头 ×2 |
| 霰弹 12g | 9×8 弹丸 | 0.9s | 6 / 2.6s | 110 | 散布 6°，近距爆发 |

Boss 起步：血量 3000，三阶段（100%/66%/33%），二阶段解锁召唤、三阶段移速/伤害
×1.25 且技能间隔 4.5s；技能前摇 0.9s。夜袭自动波次：总预算 = 8 + 4×(天数-1)，
波数 2~5 前轻后重，每 7 天最后一波带 Boss。

## 已知骨架限制（如实标注）

- 未编译验证（见顶部）；动画蒙太奇/音效为软引用字段，播放逻辑只接了音效，
  蒙太奇需在蓝图或后续代码里按 `Data->AttackMontage` 播。
- 弓体力耗尽自动放箭时方向取持有者朝向近似（正式版由战斗组件传当前瞄准方向）。
- 感染者死亡无倒地/布娃娃表现，尸体停留 `CorpseLingerSeconds` 后回池，表现层后续接。
- 玩家受击硬直/击退已通（挂受击组件后），但玩家硬直期间输入锁定需 HUD/角色侧配合。
- 武器修理只有 `Repair()` 接口，修理台/材料消耗在制作线接。

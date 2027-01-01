# 营地防御陷阱（尖刺陷阱 + 绊索警报）

对标《明日之后》营地防御（只借玩法，不抄素材）。两件都是建造构件，
继承 `ALDBuildPiece`，与雨水收集器同一接线口径。

> ⚠️ 全部代码未编译验证（本机无 UE5 环境、无显卡），数值均为骨架值，
> 待装有 UE5.5 的电脑首次编译 + REDMI 真机手玩调。不要把本文当已验证结论。

## 文件

| 文件 | 内容 |
|---|---|
| `Source/LastDawn/World/LDSpikeTrap.h/.cpp` | 尖刺陷阱本体 |
| `Source/LastDawn/World/LDTripwireAlarm.h/.cpp` | 绊索警报本体 |
| `Source/LastDawn/Systems/LDBuildingComponent.cpp` | 构件表追加 `SpikeTrap` / `TripwireAlarm` 两行（造价即配方，PieceClass 显式指 C++ 本类） |
| `Tools/EditorScripts/create_main_level.py` | 关卡预置摆放（尖刺×4+绊索×2，幂等） |
| `Tools/EditorScripts/ld_validate_camp01.py` | 预置陷阱齐全性校验（FAIL 口径对齐收集器） |
| `Tools/EditorScripts/ld_generate_camp01.py` | FORCE_REBUILD 保留名单含两陷阱类/label 前缀 |
| `Source/LastDawn/Systems/LDSystemSaveData.h` | `WorldData.SpikeTraps/TripwireAlarms`（v11） |
| `Source/LastDawn/Systems/LDSaveGameEx.h/.cpp` | 存档版本升 v11 + 迁移注释 |
| `Source/LastDawn/Systems/LDSaveSubsystem.h/.cpp` | 陷阱状态收集/恢复 + 自建尖刺耐久镜像回建造记录 |
| `Docs/DefenseTraps.md` | 本文 |

## 尖刺陷阱 ALDSpikeTrap

- 造价：木板 Plank×4 + 废铁 Scrap×6；耐久（=继承 Health/MaxHealth）120。
- 触发：感染者（含 Boss 子类）踩入 280×280cm 触发盒立即扎一跳，
  之后每 0.8 秒一跳；每跳 8 伤（约 10 DPS）、硬直累积 2、在内移速 ×0.55。
  玩家/营地 NPC 默认不触发（`bTriggerOnPlayer` / `bTriggerOnNPC` 可开，
  开了同样吃扎伤+减速）；野生动物不触发。
- 伤害口径：组装 `FLDDamageInfo`（Melee / Limb / Instigator=陷阱）交
  `ULDDamageReceiverComponent::ApplyDamageInfo`；无受击组件走静态兜底
  `ApplyDamageWithoutReceiver`。陷阱击杀不计玩家参与任务击杀。
- 耐久：每实际扣血一跳损耗 1（多目标各损）；耗尽尖刺沉入底座失效，
  修理（建造 `RepairPiece` 回满，或交互修理委托回调 `RepairTrap`）
  后自动重新武装。逐跳损耗不标脏（防夜袭高频写盘），失效/修理标脏。
- 减速：无现成 Buff 系统，直接改 `CharacterMovement.MaxWalkSpeed`，
  离开/死亡/失效/销毁时恢复；外部改速（狂暴/Boss 阶段）不覆盖、
  下一跳按新基数重减速。已知局限：两座陷阱触发盒重叠同时减速同一
  目标可能留残余减速，摆放避免重叠。
- 视觉占位（非白膜）：旧木底座（继承 Mesh）+ 4×4 实例化锈铁尖刺锥
  （`UInstancedStaticMeshComponent` 一次 DrawCall），灰黄低饱和染色，
  全部不投阴影。蓝图指定正式网格后不覆盖。
- 交互：`Interact` / `GetInteractPrompt` 同收集器签名；耐久未满时
  广播 `OnRepairRequested`（本类不碰背包，集成方查材料后回调
  `RepairTrap(Amount)`）。
- 委托：`OnDurabilityChanged(Trap, NewDurability, Delta)`、
  `OnTrapExhausted(Trap)`、`OnRepairRequested(Trap, Interactor)`。

## 绊索警报 ALDTripwireAlarm

- 造价：纤维 Fiber×4 + 废铁 Scrap×2；耐久 60（木桩脆）。
- 触发：感染者（含 Boss）穿过双桩间触发盒即触发；玩家/NPC 默认不
  触发（开关同上）；野生动物不触发。开局/读档时已站在索上不补触发
  （边沿事件，与尖刺持续扎伤补查口径不同）。
- 表现接口：广播 `OnTripwireTriggered(Alarm, TriggerActor)`——集成方
  绑此上 Toast（`ULDTouchHUDWidget::ShowToast`，文案可用
  `LocationLabel` 拼位置名，如「营地东侧」）/小地图/NPC 警戒；
  本类不直接碰 HUD。`AlarmSound` 软引用配了才走
  `ULDAudioManager::PlayOneShotAtLocation` 播声（节流键=AlarmId），
  未配/资产缺失静默；正式 CC0 音频槽位待音频线分配，未编造路径。
- 防刷屏：触发后冷却 25 秒（`CooldownSeconds`），冷却内再踩不广播
  不播声，绊索垂落+罐子落地示意；冷却结束自动重新武装并广播
  `OnTripwireRearmed`。`bOneShot=true` 时触发后解除，须玩家走近
  交互重新布置（免费）或集成方调 `RearmAlarm()`。
- 触发不损耗耐久；一次性触发标脏，冷却型触发不标脏。
- 视觉占位（非白膜）：双旧木桩 + 三段麻纤维垂索（中间段走继承
  Mesh）+ 锈废铁罐，引擎 Cube/Cylinder 染色拼装，全部不投阴影；
  武装=索绷紧罐高挂，触发/冷却=索垂落罐落地。
- 交互：未武装时 `Interact` 重新布置；`GetInteractPrompt` 给状态文案。

## 手机架构口径（两件共守）

- 无常驻 Tick、无常驻定时器：重叠事件驱动；尖刺仅占用者非空时跑
  0.8 秒定时器，绊索仅冷却时跑一次性定时器。
- 触发盒 QueryOnly 只重叠不阻挡移动（陷阱是消耗防线不是墙，
  不挡感染者冲营、不挡战斗射线）。
- 占位视觉全部 `SetCastShadow(false)`，默认均衡档零额外阴影开销；
  尖刺实例化合并 DrawCall。对象池友好：`ResetTrapState()` /
  `ResetAlarmState()` 回收复用前调用（清占用/恢复减速/回状态）。

## 集成点状态

1. **关卡摆放（已接，未在编辑器实跑）**：`create_main_level.py`
   `_place_defense_traps()` 幂等预置尖刺×4（`Spike_Camp_01..04`：
   南门外两翼 (-1980,±360)、西/东围墙外 (0,±1980)）+ 绊索×2
   （`Tripwire_Camp_01` 南门外公路 (-2350,0) 一次性、
   `LocationLabel=营地南门外`；`Tripwire_Camp_02` 北围墙外
   (2050,0) 冷却型、`营地北侧`），label/tag/folder 口径同菜园/
   收集器（`LD_SpikeTrap_<TrapId>` / `LD_TripwireAlarm_<AlarmId>`、
   `LD/Camp/Defense`），真类探不到走占位标记、编译后重跑自动
   替换。`ld_validate_camp01.py` 已加齐全性校验（Id 齐全唯一/
   站位空值/只剩标记 FAIL，口径对齐收集器；绊索 `b_one_shot`
   漂移 FAIL、`LocationLabel` 为空 WARN，手工额外陷阱 Id 非空
   唯一合法、空 Id WARN）。`ld_generate_camp01.py` FORCE_REBUILD
   保留名单已补两类与 label 前缀，重建营地不误删防线。玩家自建
   走建造菜单构件表两行，无需蓝图。⚠️ 脚本只做了 py_compile，
   未在 UE 编辑器实跑，点位与围墙/散布的实际避让待编辑器目视。
2. **Toast 绑定（未接，本线不做）**：主角/HUD 侧绑
   `OnTripwireTriggered` 上 Toast；自建绊索是建造系统动态 Spawn
   的，绑定时机需集成方定（如建造完成回调或 HUD 定期收集——
   推荐前者，避免轮询）。预置绊索 `LocationLabel` 已填，可直接
   拼位置名文案。
3. **存档同步（已接，存档 v11，未编译验证）**：尖刺耐久与绊索
   武装状态进 `FLDWorldSaveData.SpikeTraps/TripwireAlarms`，
   `ULDSaveSubsystem` 存档瞬间全图收集（预置与玩家自建同覆盖，
   自建件 Id 按落点派生 `SpikeTrap_Built_<X>_<Y>` /
   `TripwireAlarm_Built_<X>_<Y>`），读档在建造组件重生自建件
   之后（`ApplyPlayerAndWorldState`，与雨水收集器 v9 同序）按
   Id 对号 `ImportState`。一次性绊索已触发（`bArmed=false`）
   读档不重新武装；冷却不进存档；耗尽尖刺（耐久≤0）读档恢复
   失效态待修理。旧档（v10 及以前）两数组为空整段跳过：预置
   保持关卡满耐久/初始武装、自建尖刺按建造记录 Health 恢复。
   - **双写方案（选定，不冲突）**：`WorldData` 两数组是陷阱
     Actor 状态的**权威源**；自建尖刺耐久在写档时另由
     `SyncSpikeTrapDurabilityToBuildingData` 按记录落点派生的
     TrapId 查表、**镜像回存档内** `BuildingData` 对应记录
     `Health`，使存档内两处同值。读档先建造重生（记录值）后
     `WorldData` 覆盖（同值），不打架；拆除返还/修理造价读档
     后按镜像后的记录算，不吃旧耐久。绊索触发不损耐久、其
     Health 只经建造 `DamagePiece` 改且记录同步，故不镜像。
   - **覆盖范围与已知局限**：预置+自建全覆盖；同点叠放两座
     自建陷阱派生同 Id 只存第一座（同收集器局限，建造吸附
     网格下需同点叠放才撞）。活记录滞后已由耐久同步口消除
     （见第 5 条）：Actor Health 为权威源、记录为镜像，自损
     事件镜像回记录、建造读口取有效耐久、读档恢复后
     `MirrorActorHealth` 对齐；写档镜像保留作第二道对齐。
4. **防御计数（已接，他线完成）**：`SyncDefenseToStory` 已把
   `SpikeTrap`/`TripwireAlarm` PieceId 纳入 DefensiveCount。
   注意只数建造记录里的自建件，关卡预置 6 件不进建造记录、
   不计防御等级（预置是开局防线、自建才算玩家投入，口径如实
   标注；要改口径需主线定）。
5. **修理材料（已接，未编译验证）**：修理造价唯一公式在
   `ULDBuildingComponent::ComputeRepairCosts`：按耐久缺口比例
   ×0.5 乘建造造价、逐项向上取整（尖刺满缺口=木板×2+废铁×3），
   回满。建造面板 `RepairPiece` 与陷阱交互 `OnRepairRequested`
   共用此公式、只扣一次：自建座交互走 `RepairPiece`，关卡预置
   座（无建造记录）按 `SpikeTrap` 定义同公式扣背包后
   `RepairTrap` 回满；材料不足/无背包/造价表为空不修理、播
   `PlayUIError`，成功播 `PlayUIConfirm`。绑定时机：自建座生成
   时、预置座建造组件 `BeginPlay` 全图扫一次（流式加载后才
   出现的预置座未绑，待真机确认关卡流式口径）。绊索重新布置
   仍免费（绑索非耐久修理）；其耐久修理走面板同公式。
6. **校验脚本（已接）**：见第 1 条；静态审计若有构件表/类清单
   白名单，仍需登记两新类与两构件行（本线未跑全工程审计）。

## 未验项

- 未编译：首次编译可能有 include/签名报错需修（重点看
  `UInstancedStaticMeshComponent`、`ULDAudioManager::Get`、
  重叠委托签名）。
- 未真机：触发盒与感染者胶囊重叠是否可靠（Pawn 通道假设）、
  减速恢复在对象池复用/狂暴改速下的残余、占位视觉比例与垂索
  倾斜方向、数值手感（伤害/耐久/冷却）全待截图+手玩。
- 未在编辑器实跑：三个脚本只过 py_compile，预置点位避让、
  属性名（trap_id/alarm_id/b_one_shot/location_label）与校验
  FAIL 口径待装 UE5.5 的电脑跑 create+validate 实测。
- 未验存档往返：v11 捕获/恢复/镜像与 v10 旧档兼容只做了代码
  对照（同雨水收集器 v9 路径），待编译后存/读档实测尖刺耐久、
  一次性绊索不重新武装、耗尽座恢复失效态。
- 未接：Toast 绑定（见集成点 2，保留未接标注）。修理材料扣除
  与耐久同步口已接（集成点 5），待编译+真机验扣料/失败音/
  预置座交互修理。

# 感染者蓝图装配说明（DamageReceiver 防重复）

> 适用：所有父类为 `ALDInfectedCharacter` 的蓝图子类，包括装配脚本
> 生成的 `BP_Infected_Basic / _Chubby / _Arm / _Ribcage`，以及 Boss
> 蓝图（父类 `ALDBossCharacter`，其父类同为 `ALDInfectedCharacter`）。
> 本机无 UE，未在编辑器实跑；以下为首次编译后在编辑器执行的检查步骤。

## 1. 铁律：不要手动添加 DamageReceiver 组件

`ALDInfectedCharacter` 的 C++ 构造函数已经挂好受击组件：

- 成员：`DamageReceiver`（`ULDDamageReceiverComponent`，组件名
  `DamageReceiver`，`VisibleAnywhere, BlueprintReadOnly`）；
- 同构造还挂了 `Survival`（`ULDSurvivalComponent`），同样不要手动再加。

所以在蓝图子类里：

- **不要**用 Add Component 再加一个 `LDDamageReceiverComponent`
  （无论命名为 `DamageReceiver`、`DamageReceiver1` 还是别的）；
- **不要**给感染者蓝图补受击组件——`Source/LastDawn/Combat/README.md`
  集成点 2 与装配脚本已同步为「C++ 已挂、蓝图不要再加」（见第 5 节）；
- 要调弱点倍率/抗性/硬直/击退/掉落表，选中组件面板里**原生**的
  `DamageReceiver` 改它的 Details，或由种类组件
  `ULDInfectedSpeciesComponent` 按 `ULDInfectedData` 灌入；
  不要靠新增第二个组件承载配置。
- 种类组件 `ULDInfectedSpeciesComponent` 不在 C++ 构造里，蓝图
  子类仍需按集成清单添加（或由装配脚本添加），它与本条不冲突。

Boss 说明：`ALDBossCharacter` 构造里同名
`CreateDefaultSubobject<ULDDamageReceiverComponent>(TEXT("DamageReceiver"))`
取到的是基类已建的同一组件（UE 组件覆盖语义，见
`LDInfectedCharacter.h` 注释），不是第二个；Boss 蓝图同样不要
手动再加。首次 PIE 时按第 4 节确认没有重复组件日志，若出现，
说明同名复用假设不成立，须把 Boss 的 `Receiver` 指针改指基类
`DamageReceiver` 后再测，不要靠守卫长期兜底。

## 2. 重复了会怎样

两个 `ULDDamageReceiverComponent` 并存时：

- 武器/投射物/种类技能都用 `FindComponentByClass` 找受击组件，
  取到哪一个不确定；种类灌入的弱点/抗性/掉落可能写进 A、
  命中结算走 B，表现为「配置改了像没生效」；
- 若蓝图事件、技能或 DoT 对两个组件都调用 `ApplyDamageInfo`，
  同一次命中会双倍扣血、双份掉落、双份 `OnCombatDeath` 广播；
- 任务击杀计数有 `ALDInfectedCharacter::bKillReported` 兜底，
  一条命只报一次，不会因此重复计数；但伤害与掉落没有这层保护，
  不能因此放任重复组件存在。

## 3. 运行时守卫（兜底，不替代修蓝图）

`ALDInfectedCharacter::BeginPlay` 已加防重复守卫：

- 枚举全部 `ULDDamageReceiverComponent`，只保留 C++ 成员
  `DamageReceiver` 指向的那一个（成员异常为空时保留第一个并
  回填成员），其余直接 `DestroyComponent` 并打 Error 日志
  （日志类别 `LogLDInfected`，含 Actor 名与被销毁组件名）；
- 只禁用（Deactivate）不够：禁用后 `FindComponentByClass` 仍能
  找到、`ApplyDamageInfo` 仍可被直调，所以守卫用销毁；
- 被销毁组件上的蓝图配置（掉落表/抗性等）会丢失。看到日志后
  必须回编辑器按第 4 节删掉多余组件、把配置迁到原生
  `DamageReceiver`，不要把守卫当长期方案。

## 4. 编辑器检查步骤（每个感染者/Boss 蓝图做一遍）

1. 在内容浏览器打开蓝图（如
   `/Game/Infected/Blueprints/BP_Infected_Basic`），看左侧
   Components 面板：应有且只有一个 `DamageReceiver`
   （图标/悬停显示为原生组件，不带蓝图新增标记），以及一个
   `Survival`；`Mesh/CapsuleComponent/CharacterMovement` 为
   `ACharacter` 原生组件，正常。
2. 若出现第二个同类组件（常见名 `DamageReceiver1` 或自命名）：
   先选中它，把 Details 里改过的字段（HeadWeaknessMultiplier、
   LimbMultiplier、Resistances、StaggerThreshold/Duration、
   KnockbackResistance、LootTable、LootDropClass 等）逐项抄到
   原生 `DamageReceiver` 的 Details 上；确认原生组件数值无误后，
   选中多余组件删除（Delete 键或右键 Delete）。
3. 检查 Event Graph / Construction Script：没有 Add Component
   节点在运行时再加 `LDDamageReceiverComponent`，也没有对两个
   受击组件分别绑 `OnDamaged/OnCombatDeath` 的逻辑；要绑事件
   只绑原生 `DamageReceiver`。
4. Compile + Save 蓝图。重跑
   `Tools/EditorScripts/setup_character_blueprints.py` 后复查
   本节——该脚本已修订为只加种类组件、不再添加
   `LDDamageReceiverComponent`，并会只读检测重复受击组件
   （>1 个时列入手动清单、不自动删）；但旧版脚本已加进蓝图
   的多余组件不会被自动清除，仍须按上面第 2 步手动删除。
5. PIE 验证：在关卡放一只该蓝图感染者（或等刷怪刷出），看
   Output Log 无 `LogLDInfected` 的重复组件 Error；打它一枪，
   血量只扣一次、死亡只掉一份掉落。Boss 蓝图同样验一遍。

## 5. 旧口径已同步（2026-12-31 晚）

- `Tools/EditorScripts/setup_character_blueprints.py`：感染者
  自动添加清单只剩 `LDInfectedSpeciesComponent`，文件头已注明
  受击组件 C++ 已挂、蓝图不要重复加，并加了重复组件只读检测。
- `Source/LastDawn/Combat/README.md` 集成点 1/2：玩家与感染者
  均改为「C++ 已挂、蓝图不要再加，只调 Details」。
- `Docs/IntegrationChecklist.md` 第 15 条③：手动加只适用于种类
  组件，受击组件不要手动加。

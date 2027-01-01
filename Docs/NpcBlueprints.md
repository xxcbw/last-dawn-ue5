# 核心五 NPC 蓝图装配说明

> 配套脚本：`Tools/EditorScripts/create_npc_blueprints.py`（幂等可重跑）。
> 本机无 UE，脚本只过了 `py_compile` 与无 unreal 干跑，**未在编辑器实跑**；
> 下文手动步骤是 UE Python API 做不到、必须在编辑器补的部分。

## 1. 脚本自动做的

前置：C++ 已编译（`ALDCampNpcCharacter` 类存在）、已跑
`import_cc0_assets.py` 导入 Quaternius 幸存者。任一缺失脚本预检整批
中止并列出全部缺失路径，不创建一半。

| 蓝图 | NpcId | 模型 | 缩放 | 区分 |
|---|---|---|---|---|
| `BP_NPC_Shen` 沈伯 | `NPC_SHEN` | Characters_Matt | 0.97 | 冷灰色调 |
| `BP_NPC_Tang` 阿棠 | `NPC_TANG` | Characters_Lis | 1.00 | 暖色调 |
| `BP_NPC_Chui` 老锤 | `NPC_CHUI` | Characters_Sam | 1.06 | 锈橙色调 |
| `BP_NPC_Lin` 林晚 | `NPC_LIN` | Characters_Lis（复用） | 1.02 | 灰绿色调 |
| `BP_NPC_Man` 小满 | `NPC_MAN` | Characters_Shaun | 0.92 | 冷白色调 |

- 位置：`Content/Characters/NPC/`；AnimBP 壳在 `NPC/Anim/ABP_NPC_<模型>`，
  色调材质实例在 `NPC/Materials/MI_NPC_<Id>_Tint`。
- 写入 Class Defaults：`npc_id`、`display_name`、Mesh 组件骨骼网格、
  缩放（带脚底 Z 补偿）、色调材质挂 0 号槽、`anim_class` 指向 ABP。
- 碰撞/胶囊/移动沿用父类，不改。重跑重置上述默认值，事件图不动；
  已有蓝图父类不对则警告跳过、不覆盖。
- 模型路径候选链：优先 glTF SingleWeapon
  （`/Game/Characters/Imported/Quaternius_ZombieApocalypse/glTF/Characters_<名>_SingleWeapon`，
  9k~11k tris），次选 FBX 全武器版（同目录 `FBX/Characters_<名>`），
  最后 AssetRegistry 按名兜底。实际命中路径看 Output Log。
- Shaun 同时是主角首选（AssetManifest §2.1）；小满靠缩放+色调区分，
  撞脸则改脚本 `NPC_TABLE` 换 Sam 重跑。

## 2. 必须手动做的

### 2.1 AnimBP 状态机（每模型一次，共 4 个 ABP）

UE 官方 Python API 没有 AnimGraph 状态机编辑接口，脚本只建 ABP 壳、
绑骨骼、指定到 Mesh 组件，并在日志里打出探到的 Idle/Walk 序列路径。

1. 双击 `ABP_NPC_<模型>` 进 AnimGraph，右键 Add State Machine，
   命名 `Locomotion`，连到 Output Pose。
2. 双击进状态机，建 `Idle`、`Walk` 两状态。
3. Idle 内放日志里该模型的 Idle 序列播放节点，连 Output；
   Walk 同理放 Walk 序列。
4. 过渡条件按速度切换（2027-01-01 NPC 作息巡逻已落地，见
   Docs/CampNpcSchedule.md）：Idle→Walk 填速度 > 10，Walk→Idle
   填速度 <= 10；速度取角色移动组件水平速度大小。夜休坐姿
   占位按 OnScheduleStateChanged 的 NightRest 状态另接。
5. Compile + Save。

若日志报某模型未探到 Idle/Walk 序列：检查导入时是否勾了
Import Animations，或在内容浏览器按 `Idle`/`Walk` 搜序列手动拖入；
骨骼对不上的序列不要硬接。ABP 壳若没建出来，脚本会回退单节点
循环播 Idle；两者都失败时 NPC 是绑定姿势站桩，按上文手动建 ABP
后在蓝图 Mesh 组件设 Anim Class。

### 2.2 色调母材质（色调生效的前提）

导入的 Quaternius 材质大概率没有 `Tint` 向量参数，此时脚本建的
`MI_NPC_*_Tint` 写不进色调（日志会警告并列父材质现有参数），
五人区分只靠模型+缩放。要让色调生效：按 AssetManifest §1 建母
材质（BaseColor × `Tint` 参数、压饱和 30%~45%、灰黄罩色），把
幸存者网格材质换成该母材质的实例，再重跑脚本写色调值。

### 2.3 逐个核对

- 打开每个 `BP_NPC_*`：网格朝向、脚底是否贴地、缩放是否合理
  （Quaternius 导入朝向/单位未实测，脚本不臆测旋转修正）。
- 细节面板确认 `NpcId`/`DisplayName` 与上表一致（登记簿靠 NpcId）。
- 对话/委托接线在蓝图事件图里接 `OnInteract`/`ReceiveInteract`
  （任务 Id 见 `LDCampNpcCharacter.h` 注释），脚本不生成事件图。

## 3. 关卡切换到蓝图类（后续批次，未做）

`create_main_level.py` 目前摆 `ALDCampNpcCharacter` 真类并校正
`npc_id`，真类无网格、进游戏隐形。蓝图验证后另开一批把摆放切换
到生成类 `/Game/Characters/NPC/BP_NPC_Shen.BP_NPC_Shen_C` 等
（每人一个类路径，`ensure_actor` 查存量/占位替换逻辑一并核对，
避免与已摆真类重复）。切换前想看效果，手动把 `BP_NPC_*` 拖到
营地站位点试，注意别与关卡脚本摆的真类重叠双份注册。

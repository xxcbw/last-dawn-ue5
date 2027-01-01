# 建造构件正式模型蓝图（BP_Build_*）

> 状态：装配脚本已落盘，**未在 UE 编辑器实跑**（本机无 UE/无显卡，未编译、
> 无 APK）。本文记录构件→网格映射、授权与自动接线口径；蓝图真正生成、
> 尺寸对齐与真机表现以构建机实跑 + PIE/真机验收为准。
> 手机架构口径不变：Mobile Forward + Vulkan、默认均衡档
> 1920×864~2218×1024 动态/近景 2K/阴影 2048/目标 60 帧不烫，
> 极致档手动 2772×1280（接受掉帧发烫）。

## 1. 背景

`ULDBuildingComponent` 内置默认构件表（`LDBuildingComponent.cpp`
`DefaultDefs`，代码表、无 DataTable 资产）中走约定蓝图的共 6 件
（另 StorageBox/RainCollector/SpikeTrap/TripwireAlarm 四行
`PieceClass` 显式指各自 C++ 本类，不建约定蓝图，见下表注）。
`PieceClass` 已按
约定路径软引用正式模型蓝图
`/Game/Building/Blueprints/BP_Build_<PieceId>.BP_Build_<PieceId>_C`，
`ResolvePieceClass` 首次放置/ghost 预览时加载并正/负缓存；蓝图未
生成/未进包时回退 `ALDBuildPiece` 基类占位盒（`ApplyBoxPlaceholder`，
按 SnapType 给尺寸）、每构件只打一次 Warning。将来建 DataTable 时
行内 `PieceClass` 未填/填基类同样按约定路径自动接线，显式填别的
子类以表为准。`Tools/EditorScripts/create_building_blueprints.py`
为每件建正式模型蓝图子类；占位盒保留作兜底，不删。

构件尺寸口径（与 C++ 一致）：300cm 一格吸附；
占位尺寸 Foundation 300×300×40、Wall 300×30×300、Floor 300×300×30、
Roof 300×300×30、Prop 120 见方（cm）。

## 2. 构件 → 网格映射表

源文件均在 `Content/_ThirdParty/` 下真实存在（已逐个清点）；
导入后路径按 `import_cc0_assets.py` 的 `SOURCE_RULES` 推导
（`_ThirdParty/Kenney_SurvivalKit` → `/Game/Environment/Imported/Kenney_SurvivalKit`，
剩余段 `Models/FBX format` 消毒为 `Models/FBX_format`，连字符消毒为下划线；
GraveyardKit 同理），并已用导入脚本的 `plan_imports` 干跑逐条核对：
下表全部候选路径都在导入计划内、对应源文件存在。

| PieceId | 显示名/SnapType | 蓝图 | 首选网格（源文件） | 候选（首选缺失时按序） | 目标尺寸 cm / 对齐方式 |
|---|---|---|---|---|---|
| Foundation | 地基 / Foundation | BP_Build_Foundation | `structure-floor.fbx` | `structure-metal-floor.fbx`、`floor-old.fbx` | 300×300×40，非等比拉满 |
| Wall | 木墙 / Wall | BP_Build_Wall | `structure-metal-wall.fbx` | `fence-fortified.fbx`、`brick-wall.fbx`（Graveyard）、`stone-wall.fbx`（Graveyard） | 300×30×300，非等比拉满 |
| Floor | 地板 / Floor | BP_Build_Floor | `floor.fbx` | `structure-metal-floor.fbx`、`floor-hole.fbx` | 300×300×30，非等比拉满 |
| Roof | 屋顶 / Roof | BP_Build_Roof | `structure-roof.fbx` | `structure-metal-roof.fbx`、`crypt-small-roof.fbx`（Graveyard） | 300×300×30，非等比拉满 |
| Campfire | 篝火 / Prop | BP_Build_Campfire | `campfire-pit.fbx` | `campfire-stand.fbx` | 装入 160×160×120，等比 |
| Workbench | 工作台 / Prop | BP_Build_Workbench | `workbench.fbx` | `workbench-grind.fbx`、`workbench-anvil.fbx` | 装入 200×120×140，等比 |
| StorageBox | 储物箱 / Prop | （不生成蓝图） | — | — | 造价木板 6 + 废铁 2；`PieceClass` 指 `ALDStorageChest` 本类（24 格仓储，箱体网格本类软引用 Kenney `chest` 归一化约 140cm），不再生成 `BP_Build_StorageBox` |

导入后完整路径示例（其余同构，见脚本 `PIECE_TABLE`）：
`/Game/Environment/Imported/Kenney_SurvivalKit/Models/FBX_format/structure_metal_wall`、
`/Game/Environment/Imported/Kenney_GraveyardKit/Models/FBX_format/brick_wall`。
蓝图产物目录：`/Game/Building/Blueprints/`，父类 `/Script/LastDawn.LDBuildPiece`。

说明与取舍：

- **Wall 首选金属墙板**与显示名「木墙」/造价 Plank 不完全对应：取同套
  `structure-*` 模块件，保证与地基/屋顶拼缝尺度一致。介意的话改脚本
  `PIECE_TABLE` 把 `fence-fortified`（木质加固栅栏）提为首选重跑即可，
  或后续把显示名改为「金属墙」并调整造价（属构件表数据，不在本批范围）。
- **缩放现算不对猜测值**：脚本运行时读导入网格实际包围盒
  （`get_bounds`/`bounding_box`）算缩放，底面贴 Actor 原点（地面落点）、
  水平居中；墙板薄轴若在 X 向自动转 Yaw 90°。包围盒读不到时缩放回退 1
  并打警告，须手动对齐。Kenney FBX 导入单位/朝向未实测。
- **CDO 默认值**同步 `DefaultDefs`：MaxHealth（500/300/350/250/100/200）
  与单资源造价（Wood 10 / Plank 4 / Plank 6 / Plank 4 / Stone 5 /
  Plank 6）。多资源造价（如屋顶 Plank 4 + Fiber 2）以构件表
  `Costs` 为准，蓝图单造价只填第一项（旧 `TryPlace` 路径用）。
- 不设 Static mobility：ghost 预览要移动同一类 Actor；碰撞/阴影沿用
  父类默认，预览时由 C++ 关闭。
- **门/楼梯**：`DefaultDefs` 没有 Door/Stairs 构件定义，本批不为不存在的
  构件建蓝图。储备网格：`structure-metal-doorway.fbx`、`fence-doorway.fbx`
  （SurvivalKit）、`crypt-door.fbx`、`crypt-large-door.fbx`（GraveyardKit）；
  楼梯类网格在 SurvivalKit/GraveyardKit（乃至整个 `_ThirdParty`）清点均无。
  新增门/楼梯须先在 C++ 构件表加定义（SnapType/造价/支撑规则），
  再在脚本 `PIECE_TABLE` 加一行。

## 3. 授权

| 素材包 | 授权 | 依据 |
|---|---|---|
| Kenney Survival Kit (2.0) | CC0（Creative Commons Zero） | `Content/_ThirdParty/Kenney_SurvivalKit/License.txt` |
| Kenney Graveyard Kit (5.0) | CC0（Creative Commons Zero） | `Content/_ThirdParty/Kenney_GraveyardKit/License.txt` |

CC0 可商用、无需署名（Kenney 建议署名，非强制）。材质末世化压饱和
仍走母材质路线（见 AssetManifest），本批不改材质。

## 4. 手动步骤（构建机，UE 5.5）

前置：C++ 已编译、已跑 `import_cc0_assets.py`（或直接跑
`run_all_setup.py`，建造蓝图是第 8 步：导入 → 音频 → 图标 →
网格 LOD → 动画蓝图 → 角色蓝图 → NPC 蓝图 → **建造蓝图** →
母材质 → ghost 材质 → 主关卡 → 营地关卡 → 校验）。

1. 跑脚本（单独或经 `run_all_setup.py` 第 8 步，开关
   `RUN_BUILDING_BLUEPRINTS`）。预检缺父类/任一构件全部候选网格时
   整批中止并列全缺失路径，不会建一半。看日志前缀 `[LD-Build-BP]`：
   每件实际采用的网格路径、包围盒尺寸与算出的缩放/位置/Yaw。
2. **构件表 PieceClass 接线（已自动，无须手动填）**：C++ 代码
   默认表 `DefaultDefs` 的 `PieceClass` 软引用与
   `ResolvePieceClass` 约定路径兜底已指向下表生成类，脚本跑完
   打印映射行供核对。映射行：
   - `Foundation` → `/Game/Building/Blueprints/BP_Build_Foundation.BP_Build_Foundation_C`
   - `Wall` → `/Game/Building/Blueprints/BP_Build_Wall.BP_Build_Wall_C`
   - `Floor` → `/Game/Building/Blueprints/BP_Build_Floor.BP_Build_Floor_C`
   - `Roof` → `/Game/Building/Blueprints/BP_Build_Roof.BP_Build_Roof_C`
   - `Campfire` → `/Game/Building/Blueprints/BP_Build_Campfire.BP_Build_Campfire_C`
   - `Workbench` → `/Game/Building/Blueprints/BP_Build_Workbench.BP_Build_Workbench_C`
   - `StorageBox` → `/Script/LastDawn.LDStorageChest`（C++ 本类，
     造价木板 6 + 废铁 2；不再生成 `BP_Build_StorageBox`）

   PIE 放置/ghost 预览 6 件应见正式模型，日志每件一条
   `[LastDawn][Build] 构件 X 正式模型类已接线：...`；若见占位盒
   加「正式模型蓝图载入失败」Warning，查蓝图是否已生成、以及
   `Config/DefaultGame.ini` 的 `DirectoriesToAlwaysCook` 是否含
   `/Game/Building/Blueprints`（代码字符串软引用 Cooker 不自动
   收集依赖，缺这行打包后蓝图不进包）。可选：将来想用 DataTable
   调数值，在 `/Game/Building/` 建 `DT_BuildPieces`（行结构
   `FLDBuildPieceDef`）指定给 `ULDBuildingComponent.PieceTable`，
   行内 `PieceClass` 留空/填基类即自动接线、填别的子类以表为准。
3. 逐个打开 `BP_Build_*` 核对：网格朝向、底面贴地、300cm 一格拼缝、
   墙厚方向；缩放回退警告的件手动对齐。重跑脚本会重置默认值
   （网格/缩放/位置/造价/血量），手改数值请改脚本 `PIECE_TABLE`。
4. PIE 实测：放置地基→墙→地板/屋顶、ghost 预览绿/红与正式模型一致、
   拆除返还、存档重建；再走打包（Docs/Packaging.md）装 REDMI 验
   帧率/发烫/触摸。默认均衡档与极致档数值分开报。

## 5. 未验证项

- 未在 UE 编辑器实跑：蓝图创建、CDO 属性名（`mesh`/`cost_resource`
  等 python 名）、包围盒 API、FBX 导入单位/朝向均待构建机首跑核对。
- 未编译 C++、无 APK；PieceClass 自动接线代码已落盘但未编译/
  未 PIE 验证，蓝图未生成前正式模型不生效、走占位盒兜底
  （预期行为）；`DirectoriesToAlwaysCook` 进包效果待首次 Cook 核对。
- 真机帧率/发烫未验；构件为低模 CC0 网格，默认档开销以真机为准。

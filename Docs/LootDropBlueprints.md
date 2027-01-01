# 掉落物蓝图与分类网格（BP_LootDrop）

> 状态：C++ 分类外观 + 装配脚本已落盘，**未在 UE 编辑器实跑**
> （本机无 UE/无显卡，未编译、无 APK）。蓝图真正生成、网格朝向/
> 尺寸、色调是否生效与真机表现以构建机实跑 + PIE/真机验收为准。
> 手机架构口径不变：Mobile Forward + Vulkan、默认均衡档
> 1920×864~2218×1024 动态/近景 2K/阴影 2048/目标 60 帧不烫，
> 极致档手动 2772×1280（接受掉帧发烫）。掉落物外观不分档：
> 两档同为低模 CC0、无碰撞、不投阴影，极致档不给掉落物加规格。

## 1. 背景与分工

掉落物 `ALDLootDrop`（`Source/LastDawn/Combat/LDLootDrop.h/.cpp`）
此前只有一个空 `Mesh` 组件、从不指定网格——地上掉落物是隐形的。
本批给它配上按物品类别区分的正式模型：

- **C++（运行时选型）**：`InitDrop` 时按物品类别
  （`ELDItemCategory`，查 `LDItems` 内置默认表，未知物品按
  `Misc`）选网格/目标尺寸/色调/悬浮旋转；食物/水/医疗/弹药
  再按 ItemId 细分覆盖。分类网格是 10 个 `EditAnywhere` 软引用
  字段，构造函数已按约定路径预填真实 CC0 导入网格，所以生成点
  用基类（箭矢回收 `LDProjectile`、主角 `DiscardLootDropClass`
  未填、受击组件 `LootDropClass` 填基类）也有正式模型，不依赖
  蓝图子类。网格加载失败（未导入/未 Cook 进包）回退引擎 Cube
  占位 + 类别色调，每路径只警告一次、负缓存不重试；拾取逻辑
  （1s 丢弃防秒回包、满包剩余留地上、吸附、超时回池）不变。
- **蓝图（美术调整面）**：`Tools/EditorScripts/
  create_lootdrop_blueprint.py` 幂等创建
  `/Game/Loot/Blueprints/BP_LootDrop`（父类
  `/Script/LastDawn.LDLootDrop`），把同一组分类网格与数值默认
  写进 CDO。蓝图不是运行时必需品；生成点是否指向它由集成统一
  决定（见第 5 节手动项）。
- **脚本候选链回退只修蓝图实例**：首选网格缺失时脚本改用候选
  写进 CDO，但基类实例仍按 C++ 首选路径加载、缺失回退占位盒。
  首选真缺失时须同步改 `LDLootDrop.cpp` 构造函数路径与脚本
  `MESH_TABLE`（两处首选须逐字一致）。

## 2. 类别 → 网格映射表

源文件均在 `Content/_ThirdParty/` 下真实存在（已逐个清点）；
导入后路径按 `import_cc0_assets.py` 的 `SOURCE_RULES` 推导
（`_ThirdParty/Kenney_SurvivalKit` →
`/Game/Environment/Imported/Kenney_SurvivalKit`，
`Kenney_BlasterKit` → `/Game/Weapons/Imported/Kenney_BlasterKit`，
剩余段 `Models/FBX format` 消毒为 `Models/FBX_format`，连字符
消毒为下划线），并已用导入脚本的 `plan_imports` 干跑逐条核对：
下表全部 30 条候选路径都在导入计划内、对应源文件存在。

| 类别/细分 | 命中物品（内置表） | 首选网格（源文件） | 候选（首选缺失时按序） | 目标最大边 / 色调 / 悬浮·自转 |
|---|---|---|---|---|
| Resource 材料 | Wood/Stone/Scrap/Fiber/Herb/Plank/DirtyWater* | `resource-wood.fbx` | `resource-stone.fbx`、`box.fbx` | 55cm / 棕 / 18cm·40°/s |
| Consumable 消耗品 | 其余消耗品（通用兜底） | `box-open.fbx` | `box.fbx`、`chest.fbx` | 45cm / 橙 / 22cm·55°/s |
| Tool 工具/武器 | StoneAxe/WoodenClub/Torch | `tool-axe.fbx` | `tool-hammer.fbx`、`tool-pickaxe.fbx` | 70cm / 钢蓝灰 / 24cm·35°/s |
| BuildKit 建造套件 | （内置表暂无，预留） | `resource-planks.fbx` | `box-large.fbx`、`box.fbx` | 80cm / 浅棕 / 20cm·30°/s |
| QuestItem 任务物品 | （内置表暂无，预留） | `chest.fbx` | `box-large-open.fbx`、`box-large.fbx` | 70cm / 金 / 30cm·70°/s |
| Misc 杂项 | 未知物品等 | `crate-small.fbx`（Blaster） | `crate-medium.fbx`（Blaster）、`box.fbx` | 55cm / 灰 / 20cm·45°/s |
| Water 水（细分） | CleanWater、DirtyWater | `bottle.fbx` | `bottle-large.fbx`、`bucket.fbx` | 40cm / 蓝 / 24cm·60°/s |
| Food 食物（细分） | Food、CookedFood | `fish.fbx` | `fish-large.fbx`、`box-open.fbx` | 45cm / 橙红 / 22cm·55°/s |
| Medical 医疗（细分） | Bandage | `box.fbx` | `box-open.fbx`、`chest.fbx` | 45cm / 红 / 24cm·55°/s |
| Ammo 弹药（细分） | `Ammo_*`（Arrow/9mm/556/12g） | `clip-small.fbx`（Blaster） | `clip-large.fbx`、`bullet-foam.fbx` | 35cm / 黄铜 / 22cm·65°/s |

\* DirtyWater 在内置表是 Resource 类，但按水细分命中 Water 行
（细分优先于类别）；Herb 同理仍走 Resource 材料堆（绿意靠后续
美术换网格，字段在 BP_LootDrop 的 `ResourceMesh` 上改会连带
所有材料，如需单独区分须在 C++ 细分表加一行）。

导入后完整路径示例（其余同构，见脚本 `MESH_TABLE`）：
`/Game/Environment/Imported/Kenney_SurvivalKit/Models/FBX_format/resource_wood`、
`/Game/Weapons/Imported/Kenney_BlasterKit/Models/FBX_format/clip_small`。
蓝图产物：`/Game/Loot/Blueprints/BP_LootDrop`，生成类
`/Game/Loot/Blueprints/BP_LootDrop.BP_LootDrop_C`。

表现细节（C++ `ApplyCategoryVisual`）：

- **缩放归一化**：按网格包围盒最大边缩到类别目标尺寸，不猜
  FBX 导入单位；数量越多堆越大（对数封顶 +30%）。包围盒退化
  时缩放回退 1。底面贴悬浮基准（只修 Z；水平不修，修了自转
  会绕偏心轨道——Kenney 道具默认水平居中，首次实跑核对）。
- **色调**：动态材质实例写 `Color`/`BaseColor`/`Tint` 参数。
  占位盒（BasicShapeMaterial）与带同名参数的母材质生效；
  Kenney 导入材质若无同名参数则自动无-op、保留原色（预期
  行为，不是 bug）。想让正式网格也带类别色编码，须把网格
  材质槽换成带 `Color` 参数的末世母材质实例，或在
  BP_LootDrop 关 `bApplyCategoryTint` 保持原色。
- **悬浮旋转**：复用既有 0.1s 降频 Tick，不新增常驻高频
  Tick；仅玩家在 `VisualAnimRadius`（默认 1500cm）内更新
  Mesh 相对位置/朝向，远处零开销；随机相位防满地同步浮动。
  丢弃物 1s 防秒回包期间照常转（保持可见）。只动 Mesh 相对
  变换，不影响吸附/拾取距离判定。
- **加载与缓存**：每条网格路径全进程只同步加载一次并正/负
  缓存（低模、发生在掉落生成瞬间、不在每帧路径上）；池复用
  同网格只改色调参数，不重建动态材质。

## 3. 授权

| 素材包 | 授权 | 依据 |
|---|---|---|
| Kenney Survival Kit (2.0) | CC0（Creative Commons Zero） | `Content/_ThirdParty/Kenney_SurvivalKit/License.txt` |
| Kenney Blaster Kit (2.1) | CC0（Creative Commons Zero） | `Content/_ThirdParty/Kenney_BlasterKit/License.txt` |

## 4. 装配步骤（构建机）

1. 在 UE 5.5 打开工程并编译 C++（父类不存在时脚本预检中止）。
2. 跑 `import_cc0_assets.py` 导入 Kenney 网格（或经
   `run_all_setup.py` 统一流程，集成方把本脚本接进步骤表）。
3. 在编辑器 Python 输入框执行：
   `exec(open(r"<工程路径>/Tools/EditorScripts/create_lootdrop_blueprint.py", encoding="utf-8").read())`
   预检缺任一网格整批中止并列全缺失路径，不建半成品；幂等，
   重跑重置 CDO 默认值、事件图手改不动。
4. PIE 核对（见第 5 节）后打包；打包前确认 Cook 目录已接
   （第 5 节第 1 项），否则真机可能只剩占位盒。

## 5. 手动项 / 集成接线（本批未做）

1. **Cook 目录**：`Config/DefaultGame.ini` 的
   `DirectoriesToAlwaysCook` 加 `/Game/Loot/Blueprints`
   （与建造蓝图同口径；C++ 代码字符串软引用 Cooker 不自动
   收集依赖）。分类网格经蓝图 CDO 硬引用进包；蓝图未生成时
   基类约定路径网格可能未进包、真机回退占位盒。
2. **生成点指向**（可选）：受击组件 `LootDropClass`、主角
   `DiscardLootDropClass` 是否指向 `BP_LootDrop` 由集成统一
   决定；不指向时基类靠 C++ 约定路径同样有分类模型，指向后
   美术可在蓝图 CDO 调网格/开关。箭矢回收写死基类，不受影响。
3. **run_all_setup 接线**：把 `create_lootdrop_blueprint.py`
   接进 `run_all_setup.py` 步骤表（在素材导入之后），本批按
   分工未改该文件。
4. **PIE 逐类核对**：材料/食物/水/医疗/工具/弹药/任务物品
   各掉一堆，看网格朝向（斧头/鱼/瓶子是否躺平或竖直）、底面
   是否贴悬浮基准、缩放是否合身、色调是否生效（日志搜
   `[LastDawn][Loot]` 应无网格载入失败警告）；丢弃物 1s 内
   不回包、满包剩余留地上、吸附拾取照常。
5. **物品表外置时同步**：类别查询走内置默认表
   （`LDItems::FindDef(..., nullptr)`）；将来物品定义改走
   DataTable 时，`ApplyCategoryVisual` 须同步改查表，否则
   新物品一律 Misc 外观（不崩，只是外观不分）。
6. **真机验收**：均衡档满地掉落时帧率/发烫以 REDMI 实测
   为准；本批未验，不宣称不烫。

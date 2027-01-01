# 发酵酿造系统（发酵桶 + 营地发酵酿）

> 状态（2027-01-01）：C++ 代码 + 静态审计完成；**未编译、无 APK、真机未验**
> （本机无 UE 环境）。数值均为骨架值，待真机手玩调。存档落盘待主线并入
> v33（见 §6），合并前桶内状态读档清零为已知缺口。

## 1. 玩法闭环

种植/搜刮盈余 → 发酵桶投料 → 定时发酵 → 取酿 → 饮用增益：

1. 在建造面板造「发酵桶」（造价即配方：木板 Plank x6 + 废铁 Scrap x2 +
   纤维 Fiber x2，耐久 160）。
2. 走近发酵桶按交互键投料一批：**食料 Food x3 + 净水 CleanWater x2**。
   物品表内无浆果/小麦类物品（实查 `Systems/LDItemTypes.cpp`），不编造
   不存在的 Id；食料是菜园收获产出，发酵给种植盈余一条加工出口。
3. 一桶同时只酿一批、其余排队，最多排 4 批；每批 **480 秒**（一天
   20 分钟口径约 0.4 昼夜，早上投料傍晚取酿；满桶 4 批约 32 分钟）。
4. 每批产出 **营地发酵酿 FermentedBrew x2** 进成酿仓（容量 8 份 =
   满桶产出）；成酿仓装不下下一批产出时暂停发酵、进度保留，取走
   成酿后自动继续，不溢出、不吞原料。
5. 有成酿时交互键优先取酿；满包/超重取 0 份、成酿留桶不吞，容量够
   多少取多少。桶内有批次/成酿时拒绝拆除（先取空再拆），防拆桶吞料。

单一交互键优先级：取酿 > 投料（与 `GetInteractPrompt` 文案一致）。
全部反馈走 HUD Toast Normal，不弹窗；战斗按钮常驻、物品栏布局不受影响。

## 2. 饮品与增益（接既有餐食通道，不另起系统）

- 物品 `FermentedBrew`（营地发酵酿）：登记在物品表尾
  （`LDItemTypes.cpp` DefaultDefs 末尾追加，不重排），Consumable、
  堆叠 10、0.5kg、快捷栏可用、品质 Uncommon；即时回复饱食 15 +
  水分 35（低于净水 50，酿是增益饮品不是水源替代），由既有
  `UseItemInSlot` 按物品表 `Restore*` 结算。
- 限时增益走 `ULDMealBuffComponent` 既有通道，新增种类
  `ELDMealBuffKind::Bracing`「壮行」：**体力恢复 x1.6、360 秒**
  （`FermentedBrewDurationSeconds`）。与鱼汤「振奋」共用
  `GetStaminaRegenMultiplier` 倍率查询、**不叠乘**（同喝鱼汤+发酵酿
  仍 x1.6，只是两条剩余时间各自倒计时）；烹饪熟练度时长倍率、
  同种刷新取大、死亡清增益、HUD 增益条/Toast 命名（「营地发酵酿·
  壮行」）全部自动沿用餐食口径。增益不进存档（同三道篝火餐食）。
- 腐败：`LDFoodSpoilageComponent` 登记 0.3/游戏小时（发酵酒耐储，
  慢于食料 0.5）；腐败档饮用不触发增益（既有口径自动生效）。
- 图标 `T_Icon_FermentedBrew.png` 已由 `Tools/generate_item_icons.py`
  真生成（256x256 RGBA，木塞陶瓶+琥珀浊酿+气泡）；物品表、
  generate DRAWERS、import CATALOG 三处清单同步，**默认表图标现
  68 件**（全工程计数已同步 67→68）。

## 3. 配方口径说明（为什么没有制作表配方）

发酵是「投料 + 等待」的设施加工，不是随身/篝火即时制作，故配方
就是发酵桶的投料表（食料 x3 + 净水 x2 → 发酵酿 x2 / 480 秒），
不另在 `LDCraftingComponent` 加即时配方——加了会绕过发酵桶与等待，
与系统定位冲突。建造造价同理走建造构件表（同净水器/雨水收集器）。

## 4. 接线点（真接线，非只写文档）

| 环节 | 位置 |
|---|---|
| 发酵桶本体 | `World/LDFermentBarrel.h/.cpp`（继承 `ALDBuildPiece`，批次队列/成酿仓/定时器/占位拼装/拆除守卫/存档结构 Export/Import） |
| 建造表 | `ULDBuildingComponent::DefaultDefs` 尾部追加 `FermentBarrel` 行，PieceClass 显式指 `/Script/LastDawn.LDFermentBarrel`；`CanDemolishPiece` 加非空拒拆分支 |
| 主角交互 | `ALDPlayerCharacter::Interact` 射线命中分支（净水器分支后）绑 `OnFermentInteractRequested`；`HandleFermentInteractRequested` 分发取酿（CapacityFor 预检、满包留桶、入包剩余退回成酿仓）/投料（原料预检、双扣、入队失败全额退回） |
| 物品 | `LDItemTypes.cpp` 表尾 `FermentedBrew` |
| 增益 | `LDMealBuffComponent` 新种类 Bracing + `MealKindForItem` 映射（背包 `UseItemInSlot` 既有调用自动生效，无需改背包） |
| 腐败 | `LDFoodSpoilageComponent::DefaultTable` 加一行 |
| 图标 | generate/import 两清单 + PNG 真生成（87 件） |

未改：地图 UI、SpawnDirector、存档版本号、公众 v58、网页版。

## 5. 手机架构口径

- 无 Tick：仅桶内有待发酵批次时跑 5 秒一拍（0.2Hz）定时器，首拍
  随机错峰；空桶停表零轮询。数值远距照常推进，距离裁剪只裁视觉
  刷新（液位管/桶盖状态色，`VisualCullDistance` 6000cm，交互强刷）。
- 占位视觉：桶身引擎 Cylinder 木桶形 + 木褐染色，桶盖/双桶箍/龙头/
  成酿液位管引擎基础形染色拼装（灰黄低饱和，不白膜）；桶盖色 =
  状态提示（空桶木色 / 发酵中橄榄灰 / 酿成待取锈橙），液位管随
  成酿仓升降。蓝图指定正式网格后不覆盖不染色（拼装件恒染色）。
- 发酵进度推进不标脏（防自动存周期写盘）；投料/取酿标脏合并自动存。
- 默认均衡档不新增常驻负载：空桶零开销，酿造中每桶 0.2Hz 几次
  整数/浮点比较。静默降级、无弹窗提示。

## 6. 存档合并说明（已由主线并入 v33，2027-01-01 集成批）

本批不擅自升全局存档版本（v33 已由地图迷雾线升版落盘，本字段并入同一 v33、不再单独升版）。字段已定义在
`World/LDFermentBarrel.h`：`FLDFermentBarrelSaveData`
（BarrelId / PendingBatches / ReadyBrew / ProgressSeconds），
`ExportState`/`ImportState` 已实现且字段对称。合并步骤（照净水器
v15 同构写法）：

1. `Systems/LDSystemSaveData.h`：`#include "World/LDFermentBarrel.h"`，
   `FLDWorldSaveData` 尾部加
   `UPROPERTY() TArray<FLDFermentBarrelSaveData> FermentBarrels; // v33`。
2. `Systems/LDSaveSubsystem.cpp` 收集侧（照 `World.WaterPurifiers`
   收集段）：全图 `GetAllActorsOfClass(ALDFermentBarrel::StaticClass(), ...)`，
   `World.FermentBarrels.Reset()` 后逐桶守空 Id/重复 Id 只捕获
   第一台，`Add(Barrel->ExportState())`；include 发酵桶头文件。
3. 恢复侧（照净水器恢复段）：**守卫 `LoadedSaveVersion >= 33`**
   （<33 整段跳过、桶保持关卡初始空桶，不拿默认值覆盖活状态；
   判定用迁移前 `LoadedSaveVersion`），按 BarrelId 对号
   `ImportState`，跳过 `IsActorBeingDestroyed` 的旧自建件，
   档里有、场上无的条目计数警告忽略。恢复须在建造组件
   ImportFromSave 之后（自建桶按 BuildingData 同坐标重生、派生
   同一 BarrelId 对号），与净水器同序。
4. `LDSaveGameEx.h` 版本表加 v33 行（v33 版本行已由地图迷雾线落盘，只在该行补记发酵桶字段，不要再升 v34）；审计脚本
   `audit_save_symmetry.py` S3 加 v33 守卫检查（可选，主线定）。
5. 离线发酵不结算（存进度本身，读档从原值继续），与净水器/菜园
   同口径；若要离线结算读档后调 `SimulateSeconds(离线秒数)`。

合并前已知缺口：桶位置/耐久随建造记录落盘，但桶内批次/成酿/进度
读档清零，投料已扣原料不返还。合并 v33 后消除。

## 7. 数值表（骨架值）

| 项 | 值 | 依据 |
|---|---|---|
| 建造造价 | 木板 6 + 废铁 2 + 纤维 2，耐久 160 | 桶身/桶箍龙头/密封；低于净水器 180 与雨水收集器 200（露天大件） |
| 投料/批 | 食料 3 + 净水 2 | 食料回饱食 35/个，3 个是种植盈余量级；净水 2 份酿造用水 |
| 产出/批 | 发酵酿 2 | 投入饱食 105 → 产出即时饱食 30+水分 70+增益，加工费换增益 |
| 发酵时长 | 480 秒/批 | 约 0.4 昼夜，投料-取酿跨半天决策 |
| 队列/成酿仓 | 4 批 / 8 份 | 满桶产出正好装满成酿仓，不溢出 |
| 增益 | 壮行：体力恢复 x1.6，360 秒 | 倍率同鱼汤振奋，时长长于鱼汤 240 秒（酿造耗时换长效） |
| 即时回复 | 饱食 15 + 水分 35 | 低于净水 50，不替代水源 |
| 腐败 | 0.3/游戏小时 | 发酵酒耐储 |

## 8. 未验项（如实）

- 未编译（本机无 UE）、无 APK、真机未验：交互射线命中、建造放置
  Spawn 本体、ghost 预览、Toast/HUD 增益条显示、占位拼装比例
  均待首次编译 + 真机截图验收。
- 存档落盘未接入（§6 合并后才持久化桶内状态）。
- 关卡预置发酵桶已落脚本（见 §9），编辑器实跑未验；玩家自建
  路径已通，不依赖预置。

## 9. 关卡预置（2027-01-01 关卡批）

`create_main_level.py` 的 `FERMENT_BARREL_PLACEMENTS` 幂等
预置 1 台：营地东墙内侧边缘 **(0, 1450, 0)、yaw=-90**（出酒
龙头朝营地中心），`BarrelId = FermentBarrel_Camp_01`，
label/tag `LD_FermentBarrel_FermentBarrel_Camp_01`（tag 另含
`LD_FermentBarrel`）。围墙半边 1700、桶东缘距墙 200cm；最近
既有设施帐篷02 约 408cm、房车约 757cm，避出生通道与 NPC
站位，发酵气味离床铺/篝火圈远。空桶开局。带 managed tag 的
已有实例重跑校正回表坐标；真类探不到摆占位标记、编译后重跑
自动替换。`ld_validate_camp01.py` 已登记校验（缺失/重复/站位
空值/只剩占位标记 FAIL，`EXPECTED["ferment_barrel_ids"]`）；
`ld_generate_camp01.py` FORCE_REBUILD 保留名单含
`LDFermentBarrel` 类与 `LD_FermentBarrel_` label 前缀。未在
编辑器实跑，待构建机编译后跑 create + validate 确认。

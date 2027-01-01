# 蜂箱（养蜂产蜜：蜂蜜 + 蜂蜡）

> 状态（2027-01-01 三系统集成批）：C++ 代码完成
> （`Source/LastDawn/World/LDBeehive.h/.cpp`）；**集成已接**
> （建造表 Beehive 行+ghost 实形、Honey/Beeswax 物品登记+
> 图标 87 件+蜂蜜腐败 0.05/游戏小时、存档升 v39、主角交互
> 分发+安家/被蛰 Toast、拆除守卫、关卡预置一座已安家
> Beehive_Camp_01，见 §5 清单）；**未编译、无 APK、真机
> 未验**（本机无 UE 环境）。数值均为骨架值，待真机手玩调。

## 1. 玩法闭环

建造蜂箱 → 蜂群安家 → 按季节产蜜 → 收获（有被蛰风险）：

1. 在建造面板造「蜂箱」（建议造价：木板 Plank x6 + 纤维 Fiber x4，
   耐久 140，见 §5.1；建造表待登记）。
2. 空箱在**春/夏自动吸引野蜂群安家**（期望约 12.5/16.7 分钟，见 §2）；
   秋/冬野蜂群不分蜂安家，空箱只能等来春，或由集成方经
   `TryInstallColony()` 人工引入（抓捕/游商购买/任务奖励，代价归集成方，
   本类不扣任何物品）。入住后有 **300 秒安家适应期**（筑巢认箱，不产蜜）。
3. 安家完成后按季节产蜜存入箱内：春约 15 分钟/份、夏约 12 分钟/份、
   秋约 30 分钟/份、**冬停产**（抱团不出巢）；每产 1 份蜂蜜另有 25%
   附带产 1 份蜂蜡。蜂蜜仓上限 10 份、蜂蜡仓上限 5 份，仓满停产不攒
   隐形库存。
4. **酸雨 / 寒潮 / 普通雨**期间蜜蜂不出巢暂停产蜜，进度保留、恢复自动
   继续；收获、放生在暂停期照常。
5. 走近按交互键收获：集成方按背包容量回调 `TryHarvest`，**满包取 0 件、
   存货留箱不吞、也不触发被蛰**；实际取走 >0 时掷被蛰（无防护 35%、
   扣 4 血，头部护甲减免、密封头盔免疫，见 §3），收获后蜂群受惊 60 秒
   暂停产蜜。
6. 蜂群不会饿死/冻死/逃跑（同围栏「动物是长期资产」口径）；想拆箱先
   收获存货、经 `TryReleaseColony()` 放生蜂群，再拆除（非空拒拆，§5.5）。

单一交互键只做收获（有存货才有动作），放生不挂交互键防误触，集成方经
UI/长按等显式入口调用。全部反馈走 HUD Toast Normal，不弹窗；战斗按钮
常驻、物品栏布局不受影响。

## 2. 数值表（骨架值，待真机手玩调）

### 2.1 产蜜与季节

进度按「等效秒」累计：产蜜期间每真实秒涨季节倍率点，攒满
`HoneyCycleSeconds=900` 产 1 份蜂蜜。季节读主角
`ULDSeasonComponent::GetCurrentSeason()` 真实接口（组件只挂主角，
蜂箱每拍现查玩家 Pawn 组件，同菜园/晾晒架口径；找不到组件按春季
倍率 1.0 兜底不锁死）。

| 季节 | 产蜜倍率 | 约每份蜂蜜 | 野蜂群安家 |
|---|---|---|---|
| 春 Spring | 1.0 | 900 秒（15 分钟） | 每次空箱检查（30s）4%，期望约 12.5 分钟 |
| 夏 Summer | 1.25 | 720 秒（12 分钟） | 每次空箱检查 3%，期望约 16.7 分钟 |
| 秋 Autumn | 0.5 | 1800 秒（30 分钟，减产） | 不安家 |
| 冬 Winter | 0（恒定，无配置） | 停产，抱团不出巢 | 不安家 |

对照：满栏鸡约 300 秒/蛋、满栏羊约 600 秒/奶（围栏）；蜂箱无饲料消耗、
全自动产出，单箱产速慢于满栏养殖是平衡点，蜂蜜定位高价值甜味/料理
原料而非主粮。开局季节为秋季（季节系统口径）：开局造箱要等入冬再等
来春才有野蜂群自动安家——若主线希望开局即可养蜂，建议经游商/任务
给人工引入途径（`TryInstallColony`），或关卡预置一箱已安家蜂箱
（`bInitialColony=true`），二选一由主线定。

### 2.2 环境暂停（蜜蜂不出巢）

| 条件 | 查询口（真实接口） | 效果 |
|---|---|---|
| 酸雨进行中 | 主角 `ULDAcidRainComponent::IsAcidRaining()` | 暂停产蜜 |
| 寒潮进行中 | 主角 `ULDColdSnapComponent::IsColdSnapActive()` | 暂停产蜜 |
| 普通雨 | `ALDWeatherSystem::CurrentWeather == ELDWeather::Rain` | 暂停产蜜 |
| 冬季 | `ULDSeasonComponent::GetCurrentSeason() == Winter` | 停产（倍率 0） |

暂停期间进度保留、不吞存货，恢复自动继续；安家适应/受惊倒计时在箱内
进行，不受暂停影响。找不到主角/组件/天气系统时按无暂停处理（同晾晒架
口径，不因缺单例锁死设施）。停产原因经 `GetPauseReason()` 查询
（`ELDBeehivePauseReason`，优先级：无蜂群 > 安家中 > 冬季 > 酸雨 >
寒潮 > 雨 > 受惊 > 蜂蜜仓满），提示文案 `GetInteractPrompt()` 已按
原因写好中文直写（未接本地化表，同其他设施）。

### 2.3 造价与容量

| 项 | 值 | 对照 |
|---|---|---|
| 建造造价（建议） | 木板 Plank x6 + 纤维 Fiber x4 | 晾晒架 4/4、发酵桶 6/2/2、地窖 10/4/6；Id 实查物品表均存在 |
| 耐久（建议） | 140 | 晾晒架 120、发酵桶 160 |
| 蜂蜜仓 / 蜂蜡仓 | 10 份 / 5 份 | 蜂蜜 10 = 建议堆叠上限，一次收满一格 |
| 蜂蜡附带概率 | 每份蜂蜜 25% 产 1 份蜂蜡 | 蜂蜡仓满时不再产，蜂蜜不受影响 |
| 安家适应期 | 300 秒 | 入住后筑巢认箱 |

## 3. 被蛰风险

实际取走蜂蜜/蜂蜡任一 >0 时掷一次（满包取 0 不掷；无蜂群收获遗留
存货不掷）：

| 防护 | 被蛰概率 | 伤害 |
|---|---|---|
| 无防护 | 35% | 4 点 |
| 头部护甲槽有装备 | 35% x0.4 = 14% | 4 x0.5 = 2 点 |
| 头部密封护甲（`RadiationProtection >= 0.5`，如防辐射服 0.65） | 免疫 | 0 |
| 受惊期内（收获后 60 秒）再收获 | 上述概率 x1.5（钳 0.9） | 同上 |

防护读收获者 `ULDEquipmentComponent` 真实接口（`IsSlotOccupied(Head)` /
`GetEquippedItemId(Head)` / `FindArmorDef` 查 `RadiationProtection`）。
扣血走 `ULDSurvivalComponent::ApplyDamageFromSource(伤害, true,
ELDDamageSource::Environment, "被蜜蜂蛰伤")`（冲击伤害播受伤反馈，
死亡界面死因如实）。**伤势未接**：`ULDWoundComponent` 只有出血/骨折
两类状态，无肿胀/过敏可挂，故只扣血不挂伤势（见 §6）。被蛰广播
`OnBeeStung` 供 Toast/音效；收获后蜂群受惊 60 秒暂停产蜜。

## 4. 手机架构口径

- 无 Tick、无蜜蜂实体/粒子/AI（蜂群是数值状态）。产蜜中 5 秒一拍
  （0.2Hz）；空箱等安家/停产（冬季/暂停/安家/受惊/仓满）降到 30 秒
  一拍只查环境翻转与安家掷骰；空箱且关闭自动吸引（`bAutoAttractColony
  =false`）停表零开销。首拍随机错峰，多箱不与围栏/晾晒架同帧齐跳。
- 数值远距照常推进（同围栏/晾晒架口径），距离裁剪只裁视觉刷新
  （蜜脾指示块显隐，`VisualCullDistance` 6000cm，交互强刷）。
- 占位视觉不是白膜：四腿支架 + 底板 + 三层叠箱（木色逐层微差）+
  倾斜箱盖 + 正面深色巢门槽 + 起降板，引擎 Cube 染色拼装（灰黄低
  饱和末世色）；底箱走继承的 `Mesh` 组件（蓝图指定正式网格不覆盖）；
  箱侧琥珀色蜜脾指示块随蜂蜜存货显隐。拼装布局与建造 ghost 共用
  `GetPlaceholderPartLayouts()` 同一张表，预览=实物不漂移。
- 静默降级、不弹窗；默认均衡档（1920x864~2218x1024 动态、60 帧不烫）
  新增负载可忽略。战斗按钮/HUD 布局本类不碰。

## 5. 集成点清单（2027-01-01 三系统集成批已按单接入）

### 5.1 建造表

`ULDBuildingComponent` 默认构件表加一行（仿晾晒架行）：

- Id `Beehive`、显示名「蜂箱」、`ELDBuildSnapType::Prop`；
- 造价引用 `ALDBeehive::BuildCosts()`（木板 x6 + 纤维 x4）、耐久引用
  `ALDBeehive::SuggestedMaxHealth`（140），防数值漂移；
- `PieceClass` 显式指 `/Script/LastDawn.LDBeehive`（继承
  `ALDBuildPiece`，不走约定蓝图）；
- ghost 实形：仿围栏行接 `ALDBeehive::GetPlaceholderPartLayouts()`
  （`SetPreviewParts`），预览为叠层箱体实形而非占位盒。

### 5.2 物品登记（蜂蜜/蜂蜡，已登记）

`Systems/LDItemTypes.cpp` `DefaultDefs()` 表尾追加两行（不重排、
不升存档版本），建议值：

| 项 | 蜂蜜 Honey | 蜂蜡 Beeswax | 对照 |
|---|---|---|---|
| 类别/堆叠/快捷栏 | Consumable / 10 / 可用 | Misc / 20 / 不可用 | 羊奶 10、鸡蛋 20；蜂蜡是材料非食物 |
| 负重 | 0.3kg | 0.1kg | 羊奶 0.4、鸡蛋 0.05 |
| 饱食/回血/水分 | 45 / 5 / 0 | 0 / 0 / 0 | 烤食 60、食料 35、鸡蛋 20；蜂蜜高能量甜食 |
| 品质 | Uncommon | Common | 蜂蜜季节性产出抬一档稀缺度 |

图标：`Tools/generate_item_icons.py` 加 DRAWERS 两件（蜜罐/蜡块，
灰黄低饱和）、`Tools/EditorScripts/import_item_icons.py` CATALOG 同步，
约定路径 `/Game/UI/Icons/T_Icon_Honey`、`T_Icon_Beeswax`（默认表图标
件数随之 +2，以主线当期计数为准）。若主线改用别的物品 Id，同步改
蜂箱 `HoneyItemId`/`BeeswaxItemId` 默认值或蓝图配置。

### 5.3 腐败登记

`ULDFoodSpoilageComponent::DefaultTable()` 加一行蜂蜜：建议
**0.05/游戏小时**（干粮档 0.05~0.1 下限：蜂蜜天然抗腐，慢于肉干 0.1
与食料 0.5；新鲜度 100→腐败档 25 约 1500 游戏小时，约 62 天）。
蜂蜡非食物不登记（`FindSpoilageDef` 查不到即无新鲜度概念）。
蜂蜜仓内/箱内存货不走腐败（腐败只管背包/箱格/鞍袋，收获入包后
才开始计，同鸡蛋/羊奶口径）。

### 5.4 存档

- `FLDWorldSaveData` 加 `TArray<FLDBeehiveSaveData> Beehives`
  （结构在 `LDBeehive.h`，纯数据）；升存档版本或并入当期版本由主线定，
  `LDSaveGameEx` 版本注释同步。
- 收集侧：全图 `ALDBeehive` 按 `HiveId` 去重 `ExportState()`（空箱
  同样入档防预置箱初始蜂群读档刷回）；恢复侧：仅当存档版本达标且
  数组非空才按 `HiveId` 对号 `ImportState()`，在建造组件
  `ImportFromSave` 之后（自建箱同坐标重生派生同一 `HiveId`：
  `Beehive_Built_<X>_<Y>`，10cm 粒度）。
- 蜂箱离散变化已调 `ULDSaveSubsystem::MarkDirty` 标脏先行，集成后
  自动生效；产蜜进度连续变化不标脏，靠下次存档捕获当刻值。离线不
  结算（读档从原进度继续；要离线结算读档后调 `SimulateSeconds`）。

### 5.5 拆除守卫（CanDemolishPiece）

`ULDBuildingComponent::CanDemolishPiece` 仿晾晒架分支加蜂箱：
`Cast<ALDBeehive>` 后查 `CanDemolish()`（无蜂群且蜂蜜/蜂蜡存货
皆空才可拆），非空拒绝并给人话原因（如「蜂箱里还有蜂群/蜂蜜，
先收获并放生蜂群再拆」）。

### 5.6 主角交互分发（Interact）

主角 `ALDPlayerCharacter::Interact()` 射线命中分支仿晾晒架加蜂箱：
先绑 `OnBeehiveHarvestRequested`（或集成层常驻绑定）再调
`Interact(Interactor)`；处理函数按状态分发：

1. 查 `GetStoredHoneyCount()/GetStoredBeeswaxCount()` 与背包
   `CapacityFor(HoneyItemId/BeeswaxItemId)` 算可装件数（超重口径
   同其他收获路径）；
2. 回调 `TryHarvest(Interactor, 可装蜂蜜, 可装蜂蜡, OutResult)`，
   成功后 `GrantItems` 入包（溢出进 `PendingOverflow` 暂存）；
3. `OutResult.bStung` 时 Toast 提示被蛰（如「被蜜蜂蛰了」，
   Normal 不弹窗）；也可绑 `OnBeeStung` 做音效/震屏；
4. 满包（可装皆 0）时 Toast 提示背包已满，存货留箱。

另绑 `OnColonyArrived`（野蜂群安家 Toast，如「野蜂群在蜂箱安家了」）
与 `OnBeehiveStateChanged`（HUD 提示刷新，可选）。交互提示文案读
`GetInteractPrompt()`，与分发优先级一致。

### 5.7 关卡预置（可选）

营地预置一箱：摆 `ALDBeehive`（或蓝图子类）、`HiveId` 填
`Beehive_Camp_01`；想开局有蜂填 `bInitialColony=true`（视为已安家
完成），想开局有蜜填 `InitialStoredHoneyCount`。玩家自建不依赖此步。

## 6. 未接事项

- **物品已登记**（§5.2/5.3）：蜂蜜/蜂蜡 Id、图标（87 件）、
  蜂蜜腐败行均已落，建造表行已开放。
- **建造表/存档 v39/拆除守卫/主角交互/关卡预置已安家一座**
  （§5.1/5.4/5.5/5.6/5.7）已接线（代码层，待编译真机验）。
- **肿胀/过敏伤势未接**：伤势系统只有出血/骨折，被蛰只扣血
  （§3）；若以后伤势系统加肿胀类状态，在 `RollSting` 命中处补挂。
- **夜间不出巢未建模**：产蜜不分昼夜（季节倍率已含全天平均口径）；
  若要夜间停产需读昼夜系统 `IsNight()` 再乘系数，数值需重校。
- **冬季喂糖/保温玩法未做**：冬季纯停产，无消耗品维持蜂群的玩法；
  蜂群不死亡是刻意口径（§1）。
- **蜂蜡用途未定**：本批只产出蜂蜡，建议后续接蜡烛/防水/武器保养
  等配方（工作台配方归主线）；蜂蜡物品登记前也可先把
  `BeeswaxChancePerCycle` 调 0 只产蜂蜜。
- **正式模型/音效/粒子未做**：占位拼装 + 委托已备，蜜蜂飞舞表现
  由蓝图按 `OnColonyArrived`/`OnBeehiveStateChanged` 做，默认均衡档
  注意粒子预算（近距才播）。
- **未编译、无 APK、真机未验**：本机无 UE 环境，代码风格与接口均按
  现有文件（围栏/晾晒架/季节/酸雨/寒潮/装备/生存）实查对齐，首次
  云构建时一并验证；数值（产速/安家概率/被蛰）待真机手玩回校。

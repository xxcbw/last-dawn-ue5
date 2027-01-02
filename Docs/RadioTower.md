# 信号塔（Radio Tower）

> 状态：**已全接通**（2027-01-02 信号塔批）：建造件本体
> `World/LDRadioTower.h/.cpp` + 建造表登记/至多一座守卫/
> ghost 实形/主角交互/预报档位注入/求救奖励加成/电力
> 注册/存档 v50 全部落盘。**未编译、无 APK、真机未验**
> （本机无 UE 环境），数值待真机手玩回校。公众 v58 /
> 网页版不动。

## 1. 设计口径

- **定位**：气象站下游放大件，玩家自建、关卡不预置。
  完好开机**且通电**时两项功能：
  1. **预报升 Precise 档**：气象站与信号塔都完好 →
     `Precise`（概率区间半宽 ±4 个百分点）；只有气象站
     → `Standard`（±8）；都没有、或只有信号塔 →
     `Rough`（±15）。塔放大传感数据、本身不测天气，
     故单塔不升档。档位只收窄措辞、不改概率（同预报
     组件口径；原预留 Precise ±3 本批改为 ±4 发放）。
  2. **无线电求救奖励 +50%**：旧世币与材料全行，在
     待发清单生成时（`LDDistressSignal::HandleRescued`）
     一次性放大（四舍五入，默认表 60/12/8/2/2 →
     90/18/12/3/3）；满包剩余留待发补领口径不变，
     补领不重复加成；塔破损/关机/未通电/不存在时奖励
     与旧表逐值恒等。人口 +1 不变。
- **电台日志/预报播报不变**：本塔不另发播报，黎明/黄昏
  边界播报与电台全文照旧，只是区间按新档收窄。
- **营地至多一座**：破损/关机/未通电仍占名额（先修理
  或拆除再建），守卫在 `CanPlace` 与建造面板置灰查
  `CanBuildRadioTower`，同气象站口径。
- **破损停机**：耐久 ≤ 上限 30%（≤78）停机并注销电力，
  交互转修理；修回 78 以上重新注册电力、通电即恢复。
- **无 Tick、无定时器**：运行状态惰性判定；并网重试只在
  既有时点（BeginPlay/建成/拆除/修理/伤害结算/读档
  恢复/交互/档位注入与求救结算前的
  `RefreshOperationalNow`）。先建塔后建发电机时，发电机
  建成时点由建造组件刷新档位一并补并网；发电机开关机/
  没油/超载经电力回调即时翻转。

## 2. 造价、耐久与耗电

| 项 | 值 | 说明 |
|---|---|---|
| 构件 Id | `RadioTower`（显示名「信号塔」） | `ALDRadioTower::BuildPieceId` |
| 造价 | 木板 `Plank` x10 + 废铁 `Scrap` x10 + 电子元件 `ElectronicParts` x2 | `BuildCosts()` 静态表，建造表行引用防漂移；电子元件 Id 实查物品表，来源同气象站（搜刮稀有池+游商常售） |
| 耐久 | 260 | `BuildMaxHealth` 与构造一致 |
| 破损线 | 耐久 ≤ 30%（≤78）停机 | 同温室/气象站口径 |
| 耗电 | 30W，优先级 50（生产设施档） | 并入发电机同一本账（`ILDPowerConsumer`，同灌溉塔口径）；完好开机才注册，破损/关机/拆除注销——无塔/停机时电力账与没有本塔时逐值恒等 |
| 电缆半径 | 3000cm | 与发电机 `MaxCableDistance` 对齐，向半径内最近发电机注册 |

注册成功不等于通电：发电机停机/没油/超载分配为断电时
本塔停机（`IsOperational=false`），不假成功；太阳能/
蓄电池经发电机账面供电，本塔不感知来源。

## 3. 接线清单（已落盘）

1. **建造表**：`ULDBuildingComponent::DefaultDefs` 尾部
   `RadioTower` 行，`PieceClass` 显式指
   `/Script/LastDawn.LDRadioTower`；ghost 按
   `GetPlaceholderPartLayouts()` 共享布局表拼实形
   （石基座/塔架四腿/横撑/设备箱/桅杆/天线横杆/碟形
   天线），本体拼装同表不漂移。
2. **至多一座守卫**：`CanPlace` 拒绝 + 建造面板
   （`LDCraftBuildWidget`）置灰与点按原因，同气象站。
3. **预报档位注入**：统一入口
   `ALDRadioTower::ResolveCampAccuracyTier`（双完好
   Precise/只有气象站 Standard/其余 Rough），注入时点
   照气象站五时点——建成（气象站/信号塔/发电机任一
   建成）/拆除（同三类）/建造修理/外部伤害结算/读档
   恢复——加两设施 `OnOperationalChanged` 即时注入
   （`BindWeatherStation`/`BindRadioTower`）。改档静默
   重算区间、不补 Toast。预报面板精度提示文案已同步
   （标准档提示建信号塔、精确档标气象站+信号塔）。
4. **主角交互**：射线 + 近距兜底两路分支
   （`InteractRadioTower`），未破损查看状态摘要转单槽
   Toast（运行/未通电/关机 + 当刻预报档 + 求救加成），
   破损转修理请求（建造组件 `HandleRadioTowerRepairRequested`：
   自建座 `RepairPiece`、手工座同公式扣料 `RepairTower`）。
5. **拆除守卫**：`CanDemolishPiece` 登记（恒可拆、无
   内容物）；拆除后 `EndPlay` 注销 30W、档位重新注入
   退回气象站单档。
6. **耐久同步**：`SyncDurability` 接入
   `SetPieceHealth` 与 `SpawnActorFor`（同灌溉塔），
   伤害/修理/读档重生即时复查电力注册，破损座重生不
   占账面。
7. **求救奖励**：`LDDistressSignal::HandleRescued` 待发
   清单生成时查 `IsCampRadioTowerOperational` 放大
   （见 §1）；入包/补领路径（主角
   `HandleDistressRewardRequested` + `ConsumeReward`）
   未改。
8. **关卡**：不预置（玩家自建）；`ld_generate_camp01.py`
   FORCE_REBUILD 保留名单登记 `LDRadioTower`/
   `LD_RadioTower_`（防手工摆放座被重建清掉，同自建件
   口径）；校验脚本无预置期望（同气象站先例）。

## 4. 存档（v50）

- `FLDWorldSaveData.RadioTowers`（`FLDRadioTowerSaveData`：
  `TowerId/Location/Health/bEnabled`），
  本批升 49 → 50。并行线蒸馏器随后落盘顺延占 v51
  （`Stills`），当前 `CurrentSaveVersion=51`，两线无冲突；
  迷彩为 v49 既有内容。
- 收集侧全图按 `TowerId` 去重 `ExportState`；恢复侧仅
  `LoadedSaveVersion >= 50` 按 `TowerId` 对号
  `ImportState`，旧档整段跳过不拿默认值覆盖活状态；
  恢复后统一注入预报档位。通电态不入档，读档按发电机
  账面现算。存档审计 S3 已补 v50 守卫核对。
- `TowerId`：自建座按落点派生
  `RadioTower_Built_<X/10>_<Y/10>`；手工摆放可填
  `RadioTower_Camp_01`。

## 5. 手机架构

无 Tick/定时器/光源/粒子；占位拼装无阴影无碰撞
（HitBox 除外，80x80x270cm 半 Extent 罩整塔，
Visibility+Pawn 通道）；状态灯只在翻转时改色。默认
均衡档（1920x864~2218x1024 动态、60 帧不烫）零常驻
负载，30W 是游戏内电力账不是真机功耗。不碰战斗按钮/
物品栏/HUD 布局；无弹窗、锁帧提示口径不变。

## 6. 未验项

- [ ] 首次 UE5.5 编译：双委托签名、UHT 存档结构、
  `ILDPowerConsumer` 多重继承与建造表行引用。
- [ ] 真机：建成通电后区间收窄（Standard ±8 →
  Precise ±4）、断电/破损跌破 78 退回标准、修理恢复、
  拆除退回、求救奖励 90/18/12/3/3 与满包补领不重复
  加成、至多一座置灰与拒绝文案。
- [ ] 先建塔后建发电机补并网、发电机拆除后塔断电、
  超载时 30W/优先级 50 分配结果与 HUD 负载条一致。
- [ ] 占位拼装横屏截图：塔架/桅杆/碟形天线比例与
  灰黄锈色、HitBox 540cm 高是否误挡交互射线/走位。
- [ ] 存档 v50：开关读档恢复、旧档（<50）跳过不覆盖、
  恢复后档位正确（蒸馏器 v51 已顺延落盘，审计 S3/S4 过）。

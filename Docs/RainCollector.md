# 雨水收集器 LDRainCollector

营地设施：雨天集水，出**浑水 DirtyWater**（物品表已有，堆叠 20），须经净水器
过滤或篝火烧开成净水 CleanWater——不直接出净水，不抢净水器饭碗，形成
「收集器蓄浑水 → 净水器/篝火 → 净水」链条。

> 现状说明：本设施并非本批新建——`LDRainCollector.h/.cpp` 早已存在并已集成
> （建造表 RainCollector 行、主角取水分支、存档 v9、关卡预置两台）。本批是在
> **保留全部现有公开接口**前提下按最新设施口径（织布机 LDLoom）升级补齐：
> `BuildCosts()/SuggestedMaxHealth/CanDemolish/GetDemolishBlockReason/
> GetPlaceholderPartLayouts`、破损 ≤30% 停集水、存档补 Location/Rotation/Health、
> 检查间隔 5s→10s，并新建本文档。未改任何其他文件。

## 1. 数值表

| 项 | 值 | 理由 |
|---|---|---|
| 造价 BuildCosts | 木板 Plank×6 + 废铁 Scrap×5 + 纤维 Fiber×3（总量 15） | 介于净水器 4/6/4=14 与织布机 8/4/4=16 之间；集雨盘面积大吃木板、盘面/桶箍防锈吃废铁、无滤芯精密件故纤维只绑扎 |
| 耐久 SuggestedMaxHealth | 200 | 露天设施略高于净水器/织布机 180 |
| 储水上限 CapacityUnits | 20 份 | = DirtyWater 一格堆叠上限，取满正好一格 |
| 蓄水速率 FillSecondsPerUnit | 雨天每 40s 蓄 1 份 | 一场雨 180~420s（天气系统 BadMin/BadMax）约蓄 4~10 份 |
| 蒸发 EvapSecondsPerUnit | 晴天每 600s 蒸发 1 份，沙尘暴双倍，雾天不蒸发不蓄水 | 开敞集雨盘无密封盖；催雨后及时取水但不惩罚短时离线 |
| 检查间隔 CheckIntervalSeconds | 10s（0.1Hz 定时器，无 Tick，首拍错峰） | mobile-first 低频口径 |
| 破损线 BrokenHealthFraction | 耐久 ≤30% 停集水 | 同风机/织布机口径；已蓄水照常可取、蒸发照常，修理后自动恢复 |
| 交互距离 InteractRange | 350cm | 与主角 InteractRange 对齐 |

天气判定走真实接口：缓存关卡 `ALDWeatherSystem` 弱引用，每拍读
`CurrentWeather == ELDWeather::Rain` 才蓄水（Clear/Fog/DustStorm 不涨）；
关卡无天气系统时不蓄水不蒸发并警告一次。酸雨期取水拦截由主角侧
`HandleRainCollectRequested` 查 `IsRainWaterSafe()` 处理（已集成），本类不重复判断。

外观（非白膜，灰黄锈色低饱和）：集雨盘（Cylinder 压扁倾斜、锈铁色）+ 双支腿
（旧木色）+ 桶体（Kenney SurvivalKit CC0 `barrel_open` 软引用归一化约 110cm，
未导入时回退 Cube 锈褐桶）+ 水面圆盘随蓄水升降（灰蓝浑水色，空桶隐藏）。
无动态光、无阴影（CastShadow 关）。

## 2. 主角交互接口（已集成，勿改签名）

- `Interact(AActor*)`：距离内且有可取浑水时广播 `OnRainCollectRequested`；
  集成方先查背包 `CapacityFor(WaterItemId)` 再回调 `TryCollectWater(容量, Interactor)`
  入包——满包容量 0 取 0 份，剩余留桶不吞；入包仍有剩余经 `AddWaterUnits` 退回。
- 查储量：`GetWaterUnits()`（含小数进度）/ `GetCollectableUnits()`（整数份）/
  `GetFill01()` / `IsFull()` / `GetInteractPrompt()`（破损无水时提示先修理）。
- 事件：`OnRainWaterCollected`、`OnRainWaterLevelChanged`（整数份变化才广播）、
  `OnPausedChanged`（本批新增，破损停集翻转）。

## 3. 存档

`FLDRainCollectorSaveData`：CollectorId + WaterUnits + Location/Rotation/Health
（后三项本批补登记，Health=-1 表示未记录不覆盖）。已接入存档 v9
（`FLDWorldSaveData.RainCollectors` 按 CollectorId 对号 Export/ImportState）；
旧档无新字段时取默认值。蓄水连续变化不标脏（靠下一次存档捕获），取水标脏；
离线不结算。ImportState 不传送、落点偏差 >300cm 只记日志。

## 4. 集成清单（主线待办，本批未改其他文件）

1. **建造表行更新**（`LDBuildingComponent.cpp` RainCollector 行）：造价改为引用
   `ALDRainCollector::BuildCosts()`、耐久改为 `SuggestedMaxHealth`（现行写死
   木板4/废铁4/纤维2、耐久150，与本类构造 200 不一致，须同步；PieceClass
   显式指 `/Script/LastDawn.LDRainCollector` 不变）。
2. **拆除守卫**：`CanDemolishPiece` 加 RainCollector 分支查 `CanDemolish()`，
   拒绝文案用 `GetDemolishBlockReason()`（桶内有水先取走，防拆机吞水）。
3. **ghost 实形**：建造 ghost 拼池引用 `GetPlaceholderPartLayouts()`
   （Tank/Pan/LegA/LegB），替代基类占位盒。
4. **修理分发**：主角 Interact 命中破损收集器且无可取水时走修理分支
   （查 `IsBroken()`），修理后可调 `RefreshPauseState()` 即时恢复；
   有可取水时仍先取水（破损可取，同织布机口径）。
5. **关卡预置**（已存在，勿重复摆）：Rain_Camp_01 (1080,-1280,0) 预置 4 份、
   Rain_Camp_02 (-620,-1380,0) 空桶，见 create_main_level.py
   RAIN_COLLECTOR_PLACEMENTS；新增预置建议放水源角/菜园边、避出生通道与 NPC 站位，
   CollectorId 必须唯一。
6. **校验口径**：ld_validate_camp01.py 的 rain_collector_ids 期望不变；
   若改造价/耐久同步更新建造表相关校验期望。

## 5. 未编译声明

本机无 UE 环境，代码**未编译验证**，仅静态自查（声明/定义对齐、物品 Id 与
天气接口实查、括号配平）。数值均为骨架值，待首次云构建出包后真机手玩调
（蓄水速率、蒸发、造价、破损线）。

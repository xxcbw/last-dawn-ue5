# 净水器炭滤芯（ALDWaterPurifier 双滤芯）

清上批待办：`Docs/Kiln.md` 集成清单第 5 项「净水器接木炭」。木炭
`Charcoal` 物品已登记（土窑闷烧产出，6 木材一批出 4 木炭），本批给
净水器加木炭滤芯路径，与原纤维滤芯并存。代码
`Source/LastDawn/World/LDWaterPurifier.h/.cpp`，口径不变：不开 Tick、
5 秒一拍（0.2Hz）定时器推进、本类不直接碰背包（交互广播委托、集成方
扣包后回调）、占位拼装非白膜、数值远距照常推进。

⚠️ 未编译验证（本机无 UE 环境）、未真机验，数值均为骨架值待真机手玩调。
本批只改净水器本体与本文档；主角交互分发由主线集成（见下「集成点」），
集成落地前不要宣称炭滤芯已在游戏里可换——净水器提示文案已按双路径写，
主线接线须与之对齐。

## 数值与对比

滤芯耐久按次数计，每过滤 1 份浑水扣 1 次；仅耗尽时可换芯（未耗尽换芯
返回 false、不浪费材料）。新机默认装纤维滤芯满耐久。

| 项 | 纤维滤芯（原有） | 木炭滤芯（新增） |
|---|---|---|
| 枚举 | `ELDPurifierFilterKind::Fiber` | `ELDPurifierFilterKind::Charcoal` |
| 换芯材料 | 纤维 `Fiber` x2 | 木炭 `Charcoal` x2 |
| 满耐久 `MaxFilterCharges` / `CharcoalMaxFilterCharges` | 20 次 | 40 次 |
| 过滤速度 `FilterSecondsPerUnit` / `CharcoalFilterSecondsPerUnit` | 30 秒/份 | 20 秒/份 |
| 满队列 10 份滤完 | 约 5 分钟 | 约 3 分 20 秒 |
| 一芯可滤 | 20 份（两满队列） | 40 份（四满队列） |
| 材料来源 | 随处可采，零加工 | 土窑闷烧（半窑产出换一芯） |
| 滤芯筒颜色（占位） | 灰黄 | 深灰黑 |

定位：纤维便宜随手可得，是保底线；木炭要烧窑等待 + 怕雨，换来两倍
耐久（少跑换芯）和 1.5 倍过滤速度。两条线与篝火烧水（浑水+木材
6 秒/份、人在场）仍互补不替代。木炭由此有两条用途：高效燃料
（1 件续篝火 240 秒，见 `Docs/Kiln.md`）与净水滤料，玩家在「烧还是
滤」之间分配同一批炭。

全部数值是 `EditAnywhere` 属性，蓝图/关卡可调：纤维侧
`FilterMaterialItemId=TEXT("Fiber")`、`FilterMaterialCost=2`、
`MaxFilterCharges=20`、`FilterSecondsPerUnit=30.f`；木炭侧
`CharcoalFilterMaterialItemId=TEXT("Charcoal")`、
`CharcoalFilterMaterialCost=2`、`CharcoalMaxFilterCharges=40`、
`CharcoalFilterSecondsPerUnit=20.f`。

## 行为口径

- 过滤推进（`StepFilter`）、进度 `GetFilterProgress01()`、换芯回满都按
  当前种类数值；一拍跨多份逐份结算口径不变。
- 换种类时已累积的当前份进度秒数钳到新种类每份秒数内（例：纤维进度
  25 秒换木炭钳到 20 秒），浑水队列与净水内仓原样保留不丢。
- 滤芯耗尽暂停过滤、进度保留、内仓净水仍可取；内仓满暂停；两口径与
  改前一致。拆除守卫不变（队列/内仓非空拒拆，滤芯剩余次数不返还）。
- 视觉：滤芯筒占位色按种类区分（纤维灰黄 `122,110,78`、木炭深灰黑
  `48,46,44`，灰黄低饱和末世色非白膜），耗尽锈红 `128,72,52` 提示
  优先于种类色，换芯后恢复种类色；正式网格不染色。MID 缓存复用、
  距离裁剪口径不变，默认均衡档新增负载可忽略。
- 文案：`GetInteractPrompt()` 各分支带当前滤芯种类中文名
  （纤维滤芯/木炭滤芯）与该种类上限；耗尽分支同时报两条换芯材料
  （需木炭 x2 或纤维 x2，数量查 `GetFilterMaterialCostForKind`）。

## 接口一览（集成方调用，签名以头文件为准）

```cpp
bool TryReplaceFilterWithKind(ELDPurifierFilterKind Kind, AActor* Interactor);
ELDPurifierFilterKind GetFilterKind() const;
float GetEffectiveFilterSecondsPerUnit() const; // 按当前滤芯种类
int32 GetMaxFilterCharges() const;              // 按当前滤芯种类
int32 GetCurrentMaxFilterCharges() const;       // 上行别名，同义任选
FName GetFilterMaterialItemIdForKind(ELDPurifierFilterKind Kind) const;
int32 GetFilterMaterialCostForKind(ELDPurifierFilterKind Kind) const;
bool TryReplaceFilter(AActor* Interactor);      // 旧接口保留，内部转 Fiber
```

注：`GetMaxFilterCharges()` 与纤维上限属性 `MaxFilterCharges` 不重名
（属性是纤维滤芯满耐久，函数是当前种类上限），故按原名提供，另附
`GetCurrentMaxFilterCharges()` 别名。`TryReplaceFilterWithKind` 不扣
材料：集成方先查背包、扣包后调用，返回 false 时退回材料（与旧
`TryReplaceFilter` 同口径）。成功换芯广播 `OnFilterReplaced` +
`OnPurifierStateChanged` 并标脏合并自动存。

## 存档兼容

- `FLDWaterPurifierSaveData` 末尾新增 `int32 FilterKind = 0`
  （0=纤维滤芯，1=木炭滤芯，与枚举值对齐）。**不升存档版**：旧档无此
  字段时默认 0=纤维滤芯，与改前行为一致。
- `ExportState()` 带出当前种类；`ImportState()` 先恢复种类（非法值
  一律钳回 0=纤维），耐久与进度再按该种类上限钳——木炭档 40 次不会被
  纤维上限 20 截断，进度按 20 秒/份钳。
- 其余存档口径不变：离线过滤不结算、过滤转换不标脏、放入/取出/换芯
  标脏、PurifierId 对号。

## 集成点（主线接线清单）

1. **主角交互分发**（`HandlePurifierInteractRequested` 滤芯耗尽分支）：
   建议**优先炭滤芯**——背包 `Charcoal` 数量 >=
   `GetFilterMaterialCostForKind(Charcoal)` 时扣木炭后回调
   `TryReplaceFilterWithKind(Charcoal, Interactor)`；木炭不足再走纤维
   （扣 `Fiber` 后 `TryReplaceFilterWithKind(Fiber, ...)`，或旧
   `TryReplaceFilter`）；两样都不足 Toast 说明缺什么。回调返回 false
   时退回已扣材料。理由：炭滤芯更耐用更快，玩家囤炭就是要用；若主线
   想给玩家选择权，可改长按/次级入口选种类，但默认单键优先炭与提示
   文案「需木炭 x2 或纤维 x2」顺序一致。注意与篝火优先扣木炭续燃料
   的口径是两处独立分发，不要串。
2. **物品描述**：`Charcoal` 物品描述补净水用途（「也可作净水滤料：
   2 木炭换木炭滤芯，40 次、20 秒/份」），`Docs/Kiln.md` 第 5 项待办
   届时标完成。
3. **README/系统清单**：净水器条目补双滤芯数值（本批未碰，主线统一改）。
4. 无需改动：建造表（净水器造价不变）、关卡脚本（预置台默认纤维滤芯
   满耐久开局）、存档子系统（结构加字段不升版，收集/恢复路径不变）。

## 手机架构口径

不开 Tick；0.2Hz 定时器、首拍错峰；换芯只是一次枚举赋值 + 染色参数
写入，无新增每帧/每拍负载；无新增光源/粒子/材质（MID 缓存复用）；
静默降级不弹窗。滤芯数值与画质三档无关（流畅/均衡/极致一致），
默认均衡档以真机不烫为准的口径不受本批影响。

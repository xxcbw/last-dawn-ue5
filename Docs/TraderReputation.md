# 游商声望（Trader Reputation）

与游商做买卖、完成委托涨声望，档位给折扣与稀有货解锁。组件：
`Source/LastDawn/Systems/LDTraderReputationComponent.h/.cpp`
（`ULDTraderReputationComponent`，挂主角，与繁荣度/任务组件同体）。
纯事件驱动、无 Tick、无定时器、无关卡扫描；默认均衡档零常驻负载。
⚠️ 未编译验证（本机无 UE5 工具链），数值为骨架值待真机手玩调。

## 档位与增益

| 档位 | 门槛 | 买价倍率 | 收购价倍率 | 解锁 |
|---|---|---|---|---|
| 陌生 Stranger | 0 | 1.00 | 1.00 | — |
| 熟客 Regular | 100 | 0.97 | 1.03 | — |
| 老友 OldFriend | 300 | 0.93 | 1.06 | 稀有货 `HasRareStockUnlocked()` |
| 生死之交 Lifelong | 700 | 0.88 | 1.10 | 专属货 `HasExclusiveStockUnlocked()` |

## 涨点规则

- 买入：实付旧世币 / 20 向下取整，单笔至少 1 点。
- 卖出：实收旧世币 / 30 向下取整，单笔至少 1 点。
- 交易涨点每日上限 40 点（防倒货刷）；委托不占上限。
- 普通委托 +15，游商专属委托 +25。
- 以上均可在组件蓝图属性调（`BuyCoinsPerRepPoint` 等）。

## 衰减规则（温和，不惩罚休闲玩家）

- 只按游戏内天数算，离线真实时间不扣。
- 连续 7 天没和游商打交道（交易/委托）后才开始衰减，每天 -1 点。
- 永不跌破已达最高档门槛：档位只升不降，衰减只吃档内富余点数。
  例：老友 350 点，闲置再久也只衰到 300，折扣与稀有货保留。
- 衰减在天数推进事件里惰性结算（`NotifyNewDay`，或带 `DayCount`
  的交易/委托通知先结算再涨点），不轮询。

## 集成点（2027-01-01 已全部接线，以下为落点记录）

- 挂载：主角 `TraderReputation` 组件；升档 Toast、每日委托
  涨点、黎明衰减在 `ALDPlayerCharacter` BeginPlay 绑委托。
  委托涨点只接每日委托（+15）；可重复 `Commission_Scrap`
  与主线/NPC 链不涨，防绕过每日上限刷声望；游商专属委托
  尚不存在，`bIsTraderCommission` 暂恒 false。
- 价格：买价繁荣度×声望连乘钳制 ≥0.75；收购价先腐败后
  声望、向下取整下限 1，TrySell 与面板显示同源。
- 锁定货：老友解锁抗感染血清/7.62 弹/4 倍镜/消音器/弹鼓
  （稀有货），生死之交解锁长夜狙击步枪（专属货）；面板
  灰显标解锁档，TryBuy 同步校验拒绝。
- 面板：标题下声望行显档位/点数/距下一档/买卖倍率，格内
  为折扣后实付价（附原价）与实收价。

1. **挂载**：主角 `ALDPlayerCharacter` 构造加
   `CreateDefaultSubobject<ULDTraderReputationComponent>`（同繁荣度）。
2. **买价折扣**：`ALDWanderingTrader::GetEffectiveBuyPrice` 现只乘
   繁荣度倍率；在同处经 `Inventory->GetOwner()` 找本组件，
   `Multiplier *= Reputation->GetBuyPriceMultiplier()`，合并倍率
   建议钳制 `FMath::Max(Multiplier, 0.75f)`（双满级连乘为
   0.85×0.88=0.748）。TryBuy 结算与面板显示共用该函数，自动一致。
3. **收购价加成**：游商收购结算（TrySell 计价与
   `GetEffectiveSellPrice`/`GetSellAllValue` 显示）乘
   `GetSellPriceMultiplier()`，向下取整、下限 1 币；不新鲜半价
   先乘腐败倍率再乘声望倍率，逐件计价与卖全部求和须同源。
   注意防套利：卖价倍率最高 1.10，仍须低于同品折扣后买价
   （现库存表卖价≈买价 40%，安全；改表时复核）。
4. **成交涨点**：TryBuy 成功处（扣库存/标脏旁）调
   `NotifyTradeCompleted(true, EffectiveBuyPrice, DayCount)`；
   TrySell 成功处调 `NotifyTradeCompleted(false, Proceeds, DayCount)`。
   `DayCount` 取昼夜系统当前天数。失败路径不调。
5. **委托涨点**：订阅 `ULDQuestComponent::OnQuestCompleted(QuestId)`，
   按 QuestId 是否游商专属委托判定 `bIsTraderCommission` 后调
   `NotifyCommissionCompleted(QuestId, bIsTraderCommission, DayCount)`。
   若只想游商相关委托涨声望，普通委托可不接或传更低数值（组件
   属性 `CommissionRepPoints` 可设 0 关闭普通委托涨点）。
6. **跨天衰减**：黎明跨天处（每日委托刷新同序）调
   `NotifyNewDay(DayCount)`。不接也能靠下次交易的 DayCount
   惰性结算，但面板点数在闲置期间不刷新。
7. **稀有货解锁**：给库存行加要求档位字段（建议
   `FLDTraderStockEntry.RequiredTier`，默认 Stranger），交易面板
   逐行调 `IsStockTierUnlocked(RequiredTier)` 过滤/灰显
   （建议灰显标「老友解锁」而非隐藏）；TryBuy 须同样校验防
   面板绕过。稀有/专属货具体品目由父级定（建议老友放医疗/
   弹药限量包，生死之交放武器配件/特殊补给）。
8. **升档提示**：订阅 `OnTierUp(NewTier, TierName)` 转 Toast
   （如「游商声望提升：老友，稀有货已解锁」）；组件不弹窗。
   `OnReputationChanged(NewPoints, Delta)` 供面板刷新。
9. **面板显示**：交易面板标题旁显示档位名+点数+距下一档
   （`GetTierName(GetTier())` / `GetReputationPoints()` /
   `GetPointsToNextTier()`）。

## 存档字段（v28 已接入）

按繁荣度口径自带结构 + Export/Import，`ULDSaveSubsystem`
显式收集/恢复（不走通用分发）：

- `ULDSaveGameEx` 已升 v28 并加字段（瞭望塔数组由主线并入 v28）：
  `UPROPERTY() FLDTraderReputationSaveData TraderReputationData;`
  并在头文件 include 本组件头（或把结构挪到 `LDSystemSaveData.h`
  时同步改本组件引用，二选一）。
- `ULDSaveSubsystem` 收集侧：找主角本组件
  `Save->TraderReputationData = Reputation->ExportState();`
- 恢复侧：读入版本 < 28 整段跳过 `ImportState`（旧档默认陌生
  0 点，不覆盖活状态，同伙伴犬/游商库存口径）；>= 28 时调
  `ImportState(Save->TraderReputationData)`，不广播不标脏。
- 结构字段：`ReputationPoints / HighestTier / LastInteractionDay /
  LastDecayAppliedDay / LastTradeDay / DailyTradeRepEarned /
  TotalTradeCount / TotalCommissionCount / SaveVersion`。
  档位不单独存，由点数与最高档推导。

## 接口签名速查

```cpp
int32 NotifyTradeCompleted(bool bIsBuy, int32 Coins, int32 DayCount);
int32 NotifyCommissionCompleted(FName QuestId, bool bIsTraderCommission, int32 DayCount);
int32 NotifyNewDay(int32 DayCount);              // 返回衰减点数
ELDTraderReputationTier GetTier() const;
float GetBuyPriceMultiplier() const;             // 1.00/0.97/0.93/0.88
float GetSellPriceMultiplier() const;            // 1.00/1.03/1.06/1.10
bool HasRareStockUnlocked() const;               // 老友起
bool HasExclusiveStockUnlocked() const;          // 生死之交
bool IsStockTierUnlocked(ELDTraderReputationTier RequiredTier) const;
FLDTraderReputationSaveData ExportState() const;
void ImportState(const FLDTraderReputationSaveData& Data);
// 委托: OnReputationChanged(int32 NewPoints, int32 Delta)
//       OnTierUp(ELDTraderReputationTier NewTier, FText TierName)
```

# 夜袭战报结算（NightRaidReport）

每夜夜袭结束生成一份战报数据 + 多行文本，广播给 HUD 显示。
**只统计、不发奖**——这是本系统的第一口径，见下「与既有发奖线的关系」。
实现：`Source/LastDawn/Combat/LDNightRaidManager.h/.cpp`
（`FLDNightRaidReport` / `ELDNightRaidOutcome` / `ELDNightRaidGrade`）。
本机无 UE，未编译验证；真机/HUD 显示未验。

## 实查结论（2027-01-01 落地前核实）

- `ALDNightRaidManager` 原本**不发奖、无 Toast、不计击杀**：只有
  `OnWaveStarted / OnRaidCleared / OnRaidEnded` 三个委托，
  `OnRaidCleared` 注释写明「奖励发放由游戏模式/任务线监听」。
  死亡靠既有 0.5s 降频 Tick `CheckAliveAndCorpses` 巡检生存组件
  `IsAlive()` 检出，尸体停留 `CorpseLingerSeconds` 后回池。
- 普通夜袭存活奖既有线：`ALDDayNightCycle` 黎明边沿
  `SettleNightRaidSurvival`（武装消费 + 同日守卫 + 当夜死过不报）
  → `ULDQuestComponent::NotifyNightRaidSurvived` 发废铁/旧世币
  （繁荣度倍率、广播 `OnNightRaidSurvivedReward`）+ 成就
  `NotifyNightSurvived`。该函数内部无幂等，防重在昼夜系统调用方。
- 血月存活奖既有线：`ALDBloodMoonManager` 黎明广播
  `OnBloodMoonSurvived`（本类不发奖，集成层监听发放），幂等锚点
  存档 `LastSurvivedBloodMoonDay`（v22）；当夜死过只广播 Ended。
- 血月夜同时是夜袭夜（每 7 天），上面两条线按既有口径**各自结算**，
  本战报不介入、不合并、不再发第三份。
- 玩家受伤无干净的单一事件口：受击组件 `OnDamaged` 有 0.08s
  表现节流，且感染者直扣（`LDInfectedCharacter` 走
  `ApplyDamageFromSource`）根本不广播它——累加 `OnDamaged`
  会系统性低估。故战报用血量落差采样（见下）。
- 精英标记：`ALDInfectedCharacter::bIsElite`（血月夜刷怪方掷骰）；
  Boss 是其子类且永不精英，靠刷出时记录的弱引用集判定。
- 建筑血量：`ALDBuildPiece::Health` 由建造组件同步
  （`LDBuildingComponent` 写回 Actor），可直接读；建造 ghost
  预览件同为 `ALDBuildPiece` 且 `SetActorHiddenInGame(true)`，
  快照时按 `IsHidden()` 跳过。

## 战报数据（FLDNightRaidReport）

结算时机二选一、每夜只出一次（`bReportSettledThisRaid` 守卫）：

1. 全部波次清完（天亮前）：Tick 检出清剿 → `SettleReport(ClearedAllWaves)`
   → 广播 `OnReportReady` → 再广播既有 `OnRaidCleared`。
2. 天亮退潮/外部强制结束：`EndRaid()` → 先 `SettleReport(DawnEnd)`
   （退潮回池前统计存活数与建筑现状）→ 广播 `OnReportReady`
   → 回池 → 广播既有 `OnRaidEnded`。

字段：所属天数、是否血月夜/血月天数、结局、评级、分数、持续时长、
波次完成/总波次、刷出总数、击杀数、精英击杀、Boss 击杀、结算时
仍存活数、玩家累计受伤（约计）、玩家 MaxHealth、玩家阵亡次数、
入夜建筑数/总血量、受损件数、倒塌件数、建筑总受损量。
最近一夜战报常驻 `LastReport` + `bHasLastReport`（下一夜结算覆盖，
`StartRaid` 不清零，HUD 晚创建也能读到上一夜）。

### 数据采集口径（无新增 Tick/定时器）

- 击杀/精英/Boss：在既有 0.5s 巡检首次检出死亡时记一次
  （含陷阱、建筑等非玩家击杀，口径是「本夜清剿数」）。
  死亡前已被其它路径 Destroy 的个体巡检检不出、不计（少计不虚报）。
- 玩家受伤：搭既有 0.5s 节拍采样生存组件 `Health`，只累加落差
  （回血/重生上升段不抵扣）。同一 0.5s 窗口内先掉后回的部分
  互相抵消，**约计、略低估**；覆盖直扣/DoT/坠落等全部掉血路径，
  不区分来源。入夜采基线、结算前补采最后一拍。
- 玩家阵亡：`StartRaid` 时 `AddUniqueDynamic` 绑生存组件
  `OnDeath`（跨夜只绑一次，回调按 `bRaidActive` 过滤白天死亡）。
- 建筑：入夜 `GetAllActorsOfClass(ALDBuildPiece)` 快照一次、
  结算对比一次，不进 Tick。弱键失效或血量 <=0 判倒塌；
  夜里新建构件不在快照内不统计，修缮抵消部分受损。
- 血月标注：入夜时读 `ALDBloodMoonManager::GetCurrentBloodMoonDay()`
  并冻结整夜（黎明结算时血月窗口已结束，不能结算时再读）。
  无血月管理器恒为普通夜。**只标注，不触发任何血月结算。**

## 评级口径

分数 0~100，四项相加：

| 项 | 满分 | 算法 |
|---|---|---|
| 波次进度 | 40 | 40 × 已清完波数 / 总波次 |
| 击杀占比 | 30 | 30 × 击杀数 / 刷出总数（整夜没刷出怪给满分，不冤枉） |
| 玩家状态 | 20 | 20 × (1 − 累计受伤 / MaxHealth，钳 0~1)；没采到玩家给满分 |
| 建筑完好 | 10 | 10 × (1 − 建筑总受损 / 入夜总血量，钳 0~1)；无建筑给满分 |

评级：**S ≥ 90 / A ≥ 75 / B ≥ 55 / C < 55**。
当夜玩家死过：分数钳到 54、评级封顶 C（文案分数与评级不矛盾）。
血月夜不加分不减分（难度已体现在刷出量/精英数上，评级只看表现，
也避免与血月存活奖叠加成双份激励）。数值是骨架口径，真机手玩后调。

## 多行文本（FormatReportText）

`ALDNightRaidManager::FormatReportText(Report)` 纯函数生成，
`GetLastReportText()` 读最近一夜（无战报返回空文本）。
血月夜标题「血月战报」，普通夜「夜袭战报」，两者分开标注。示例：

```
血月战报 · 第 7 夜
评级 A（82 分）· 夜袭结束
击杀 31 / 刷出 36（精英 6 · Boss 1）
波次 4 / 5 · 持续 9:12
玩家受伤 35
建筑受损 3 件 · 倒塌 1 件
天亮时仍有 5 只感染者退散
```

建筑行仅入夜有建筑时出现；阵亡时玩家行追加「阵亡 N 次」；
仍存活行为 0 时不出现。`DawnEnd` 结局文案写「夜袭结束」而非
「撑到天亮」——`EndRaid` 可被外部强制调用，不冒充撑满整夜。

## HUD 集成说明（✅ 2027-01-01 集成批已接通：HUD 绑 OnReportReady 显示顶中非模态战报面板约 7 秒、晚绑定读 bHasLastReport 补显一次、回调不发奖；未改存档，版本保持 v27）

1. 订阅点：HUD 或玩家角色 `BeginPlay` 找到关卡里的
   `ALDNightRaidManager`（`UGameplayStatics::GetActorOfClass`，
   与 `ALDDayNightCycle::SyncNightRaid` 同口径），
   `Raid->OnReportReady.AddUniqueDynamic(this, &ThisClass::HandleNightRaidReport);`
   回调签名 `void HandleNightRaidReport(const FLDNightRaidReport& Report)`
   须标 `UFUNCTION()`。
2. 显示：回调里 `ShowToastOrPanel(ALDNightRaidManager::FormatReportText(Report))`，
   建议停留 6~8 秒或点按关闭；多行文本需 TextBlock 允许换行、
   横屏下注意别挡战斗按钮与物品栏（战报是黎明/清剿后出现，
   与战斗按钮常驻口径不冲突，但不要做全屏模态挡触摸）。
3. 兜底：HUD 若在结算后才创建，读 `Raid->bHasLastReport` +
   `Raid->GetLastReportText()` 补显上一夜（注意别每次打开 HUD
   都重弹，建议只在黎明流程里补一次）。
4. **不要在战报回调里发奖**：普通存活奖已由昼夜→任务组件发放、
   血月存活奖由 `OnBloodMoonSurvived` 监听方发放，战报回调
   再发就是双重结算。奖励 Toast 继续走既有
   `OnNightRaidSurvivedReward` / 血月委托，与战报面板并列显示即可。
5. 存档：战报不进存档（本线未改存档文件）。若以后要做
   「历史最佳评级」，需存档线另加字段并升版本，不在本批范围。

## 未验项

- 本机无 UE，未编译：`DECLARE_DYNAMIC_MULTICAST_DELEGATE_OneParam`
  带 `const FLDNightRaidReport&`（与既有 `FOnLDCombatDamaged`
  的 const 结构体引用同例）、`AActor::IsHidden()`、弱键 TMap/TSet
  用法均按 UE5.5 API 自查，待首次云构建验证。
- 真机未验：战报数值与实际一夜对不对得上（尤其受伤约计低估量、
  建筑快照是否漏构件子类）、HUD 显示效果。
- 睡眠跳时（`SkipToDawn`）路径：昼夜系统调 `EndRaid` 的话
  战报照常出（结局 DawnEnd、时长按真实经过秒数，跳时后偏短）；
  若集成层血月夜禁用床铺，口径不变。
- 读档落入夜中途：`StartRaid` 重新调用才会重置采集器；
  若读档后夜袭已在进行但管理器是新实例，战报只统计读档后部分，
  标题天数以 `StartRaid(DayCount)` 入参为准。

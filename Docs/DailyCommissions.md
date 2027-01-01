# 每日委托刷新系统

> 状态：已落地代码（2027-01-01 每日委托批）。**仍未编译验证**（本机无 UE5 工具链，代码按 UE5.5 API 编写）；真机手玩数值待回校。

## 现状核查（本批前）

- 委托只有两类：5 名 NPC 各 5 环一次性委托链（`NPC_*_Q1~Q5`，前置链解锁、不可重复）+ 可重复营地物资委托 `Commission_Scrap`（采集废铁 x15 回营交付，但交付不扣物、且任务面板只读无接取/交付按钮，C++ 路径实际接不到）。
- 「曙光一日」是每日闭环（采集→制作→清剿→回营结算），不是委托池：没有每日刷新、没有过期、没有委托接取。
- `ELDQuestType::Daily` 枚举已存在但无任何定义使用。

## 本批实现

代码：`Source/LastDawn/Systems/LDQuestComponent.h/.cpp`（池与刷新）、`UI/LDQuestLogWidget`（接取/交付按钮）、`UI/LDTouchHUDWidget`（刷新 Toast）、`LDGameMode`（读档补刷）。

- **刷新时机**：黎明 `StartDawnDay` 内同序调用 `EnsureDailyCommissions(DayCount)`（阶段广播之前）；读档完成时 GameMode 再补调一次，覆盖旧档与曙光一日已开启未走 `StartDawnDay` 的存档。锚点守卫：锚点已是当日或更新直接返回，不重刷、不重播 Toast——同日完成委托后不能靠重刷/读档再接刷奖励（读回完成前存档属正常读档行为，不在此列）。
- **3 条构成**：固定槽位 `DailyCommission_1/2/3` = 采集/击杀/上交各一条，`Type=Daily`、`bRepeatable=false`。模板池（采集 5 / 击杀 3 / 上交 5）按天数种子 xorshift32 确定性抽取，同日读档重生成内容恒一致。
- **目标量缩放**：随天数小幅增长封顶（`ScaleDay` 钳 [1,20]，同夜袭奖励口径）。采集基础 6~12、封顶 14~24；击杀基础 4~6、封顶 10~12（不限物种，防稀有物种卡死）；上交基础 5~10、封顶 12~20。
- **奖励**：旧世币 `8 + ScaleDay/2`（第 1 天 8、第 20 天起 18）+ 材料（模板定，基础 1~6 随天数微增）。
- **接取/进度/交付**：全走既有 Quest 机制。任务面板「营地/每日委托」组行内按钮接取（`AcceptQuest`）/交付（`TurnInQuest`）；采集/击杀进度复用既有 `NotifyGathered`/`NotifyKilled` 事件源、达成自动发奖；上交目标为回营（`NotifyReturnedToCamp` 进可交付），交付时经新增 `FLDQuestDef::TurnInCosts` + 背包 `ConsumeItems` 原子扣物，扣不齐交付失败停在可交付。`Commission_Scrap` 同步补上交成本废铁 x15（此前只计数不扣物）。
- **过期**：次日黎明刷新时旧槽位状态一律清除，未完成不惩罚、不发奖。
- **提示**：刷新广播 `OnDailyCommissionsRefreshed`，HUD 转 Toast「今日委托已刷新」（Normal，不弹窗）。
- **手机架构**：无 Tick、无轮询；刷新一天一次 O(3)，进度事件驱动同既有任务口径。

## 存档（v22 → v23）

- 新增字段：`FLDQuestSaveData.DailyCommissionDay`（刷新锚点天，0=从未刷新）。委托定义不落盘、按锚点天种子重生成；进度/完成状态走 `QuestData.Quests` 三个固定槽位，既有收集/恢复对称。
- 旧档守卫：读入版本 <23 时 `ULDSaveSubsystem::ApplyLoadedState` 在任务 Import 前记会话锚点、Import 后经 `RestoreDailyCommissionDayForLegacyLoad` 写回，防旧档默认 0 清锚点后同日重复刷新；任务状态照常按旧档恢复不重置。旧档首次读档由 GameMode 补刷当日委托。
- `Tools/Audit/audit_save_symmetry.py` 已加 v23 守卫检查（S3），本批跑 0 ERROR / 0 WARN。

## 已知限制 / 待真机验证

- 上交类已在营地内接取时，需先离营再回营才触发回营事件（既有回营目标口径，篝火进圈边沿判定）。
- 采集类只计接取后新采集量（既有 `NotifyGathered` 口径），背包已有库存不计；上交类相反，可直接交已有库存。
- 任务表（DataTable）若自带 `DailyCommission_1~3` 行则以表为准、每日池不生效（`FindDef` 表优先口径）；当前未配表。
- 数值（目标量/奖励）为骨架值，未经真机手玩回校；难度系统不作用于委托目标量（标准难度恒等口径未动）。

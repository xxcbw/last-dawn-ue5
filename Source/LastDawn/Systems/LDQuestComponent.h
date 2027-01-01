#pragma once
#include "CoreMinimal.h"
#include "Components/ActorComponent.h"
#include "Engine/DataTable.h"
#include "Systems/LDItemTypes.h"
#include "Systems/LDSystemSaveData.h"
#include "Systems/LDSystemSerializable.h"
#include "LDQuestComponent.generated.h"

class ULDInventoryComponent;

USTRUCT(BlueprintType)
struct LASTDAWN_API FLDQuestObjectiveDef
{
	GENERATED_BODY()
	UPROPERTY(EditAnywhere, BlueprintReadWrite) ELDObjectiveType Type = ELDObjectiveType::Gather;
	// Gather=物品Id，Craft=配方或产物Id，Kill=感染者类型(可空)，Build=构件Id，Reach=地点标记
	UPROPERTY(EditAnywhere, BlueprintReadWrite) FName TargetId = NAME_None;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, meta = (ClampMin = "1")) int32 RequiredCount = 1;
	UPROPERTY(EditAnywhere, BlueprintReadWrite) FText Description;
};

// 任务定义（DataTable 行，行名即 QuestId）。未配表时用内置定稿默认表：
// 主线 MAIN_CH1_01/02、MAIN_CH2_01~MAIN_CH6_01（Docs/Story.md §3.1 六章）+
// 5 名 NPC 各 5 环委托 NPC_SHEN/TANG/CHUI/LIN/MAN_Q1~Q5（§4，标题与数量按定稿）
// + 可重复营地物资委托 Commission_Scrap（非剧情任务，保留）。
// Story.md 未给任务 Id，上述 Id 为本批定的口径；工程未发布、无真实存档，
// 旧主线 Id 直接废弃不做映射（历史清单见 Systems/README.md）。
USTRUCT(BlueprintType)
struct LASTDAWN_API FLDQuestDef : public FTableRowBase
{
	GENERATED_BODY()
	UPROPERTY(EditAnywhere, BlueprintReadWrite) FText Title;
	UPROPERTY(EditAnywhere, BlueprintReadWrite) ELDQuestType Type = ELDQuestType::Main;
	UPROPERTY(EditAnywhere, BlueprintReadWrite) TArray<FLDQuestObjectiveDef> Objectives;
	UPROPERTY(EditAnywhere, BlueprintReadWrite) TArray<FLDItemAmount> Rewards;
	// 上交成本：TurnInQuest 交付时先经背包 ConsumeItems 原子扣除，
	// 扣不齐交付失败、任务停在 ReadyToTurnIn（不发奖不推进）。
	// 空=无上交成本（主线/NPC 链/采集击杀类委托恒空）。
	UPROPERTY(EditAnywhere, BlueprintReadWrite) TArray<FLDItemAmount> TurnInCosts;
	UPROPERTY(EditAnywhere, BlueprintReadWrite) FName PrerequisiteQuestId = NAME_None;
	UPROPERTY(EditAnywhere, BlueprintReadWrite) bool bRepeatable = false;
	// true=目标全完成自动发奖；false=进入 ReadyToTurnIn，等 NPC/营地交付调用 TurnIn
	UPROPERTY(EditAnywhere, BlueprintReadWrite) bool bAutoComplete = true;
	// —— 剧情挂钩（Docs/Story.md 定稿）——
	// 所属主线章节（1~6 对应 CH1~CH6，0=非主线/不限章）。注意：当前仅作数据标注
	// 与 UI 分组，AcceptQuest 尚未按章节强制拦截（解锁靠 PrerequisiteQuestId 链，
	// 见 README 已知缺口）；Story.md 未逐环给章节的委托按区域解锁章节推定。
	UPROPERTY(EditAnywhere, BlueprintReadWrite) int32 ChapterIndex = 0;
	// 所属 NPC 个人委托链（NPC_SHEN/TANG/CHUI/LIN/MAN），空=非 NPC 链任务
	UPROPERTY(EditAnywhere, BlueprintReadWrite) FName NpcChainId = NAME_None;
	// 完成时写入剧情计数器，键名用 Story.md §3.2 变量名
	// （如 signal_sent / train_repaired / antibody_sample），供三结局判定
	UPROPERTY(EditAnywhere, BlueprintReadWrite) TMap<FName, int32> CounterDeltasOnComplete;
};

DECLARE_DYNAMIC_MULTICAST_DELEGATE_OneParam(FOnLDQuestUpdated, FName, QuestId);
DECLARE_DYNAMIC_MULTICAST_DELEGATE_OneParam(FOnLDQuestCompleted, FName, QuestId);
DECLARE_DYNAMIC_MULTICAST_DELEGATE_OneParam(FOnLDDawnDayPhaseChanged, ELDDawnDayPhase, Phase);
// 曙光一日阶段内进度增量（采集/制作/清剿计数变化时广播，含跨阶段那一次；
// 参数为被推进阶段的按值快照，跨阶段时先广播本委托再广播 PhaseChanged）。
// 开启/结算走 PhaseChanged/Settled，读档 ImportState 不广播（同既有口径）。
DECLARE_DYNAMIC_MULTICAST_DELEGATE_ThreeParams(FOnLDDawnDayProgressChanged,
	ELDDawnDayPhase, Phase, int32, Current, int32, Target);
DECLARE_DYNAMIC_MULTICAST_DELEGATE_TwoParams(FOnLDDawnDaySettled, int32, DayCount, int32, Score);
// 夜袭存活奖励已发放：DayCount 为结算时 DawnDay 天数（黎明新一天），
// Multiplier 为本次实际生效的繁荣度夜袭倍率（无繁荣度组件=1.0），
// Rewards 为乘倍率后实际发放清单。集成层订阅转 Toast（如
// 「夜袭存活奖励 ×1.3」），本组件不拼 UI 文案（同成就/繁荣度口径）。
DECLARE_DYNAMIC_MULTICAST_DELEGATE_ThreeParams(FOnLDNightRaidSurvivedReward,
	int32, DayCount, float, Multiplier, const TArray<FLDItemAmount>&, Rewards);
// 每日委托已刷新（黎明 StartDawnDay 同序，或读旧档后 Ensure 补刷）：
// DayCount 为刷新所属天。集成层订阅转 Toast「今日委托已刷新」
// （Normal 不弹窗，HUD 已绑），本组件不拼 UI 文案（同夜袭奖励口径）。
// 同日重复调用/读档恢复不广播（锚点守卫），防 Toast 重播与刷奖励。
DECLARE_DYNAMIC_MULTICAST_DELEGATE_OneParam(FOnLDDailyCommissionsRefreshed, int32, DayCount);

// ============================================================================
// 任务系统：主线/委托 + 目标追踪 + 「曙光一日」每日闭环 + 每日委托池。
// - 纯事件驱动：采集/制作/建造/击杀/到达/回营由各系统主动 Notify，
//   本组件不 Tick、不轮询背包（手机省电）。
// - 曙光一日：采集 -> 制作 -> 清剿 -> 回营结算，阶段目标随天数缩放，
//   超额完成计分，结算发奖并解锁下一天。
// - 每日委托：黎明随 StartDawnDay 同序刷新 3 条（采集/击杀/上交各一，
//   模板池按天数种子确定性抽取，目标量随天数小幅增长封顶），固定
//   槽位 Id DailyCommission_1~3、Type=Daily、不可重复接取（同日完成
//   后不能再接刷奖励）；未完成次日黎明过期清除不惩罚。接取/交付走
//   既有 AcceptQuest/TurnInQuest（任务面板按钮），进度复用既有
//   NotifyGathered/NotifyKilled/NotifyReturnedToCamp 事件源，不另起
//   计数。定义按刷新锚点天数重生成不落盘，锚点随存档 v23 落盘。
// ============================================================================
UCLASS(ClassGroup = (LastDawn), meta = (BlueprintSpawnableComponent))
class LASTDAWN_API ULDQuestComponent : public UActorComponent, public ILDSystemSerializable
{
	GENERATED_BODY()
public:
	ULDQuestComponent();

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Quest")
	UDataTable* QuestTable = nullptr;

	UPROPERTY(BlueprintAssignable, Category = "Quest") FOnLDQuestUpdated OnQuestUpdated;
	UPROPERTY(BlueprintAssignable, Category = "Quest") FOnLDQuestCompleted OnQuestCompleted;
	UPROPERTY(BlueprintAssignable, Category = "Quest|DawnDay") FOnLDDawnDayPhaseChanged OnDawnDayPhaseChanged;
	UPROPERTY(BlueprintAssignable, Category = "Quest|DawnDay") FOnLDDawnDayProgressChanged OnDawnDayProgressChanged;
	UPROPERTY(BlueprintAssignable, Category = "Quest|DawnDay") FOnLDDawnDaySettled OnDawnDaySettled;
	UPROPERTY(BlueprintAssignable, Category = "Quest|DawnDay") FOnLDNightRaidSurvivedReward OnNightRaidSurvivedReward;
	UPROPERTY(BlueprintAssignable, Category = "Quest|Daily") FOnLDDailyCommissionsRefreshed OnDailyCommissionsRefreshed;

	const FLDQuestDef* FindDef(FName QuestId) const;
	static const TMap<FName, FLDQuestDef>& DefaultDefs();
	UFUNCTION(BlueprintPure, Category = "Quest") TArray<FName> GetAllQuestIds() const;
	UFUNCTION(BlueprintPure, Category = "Quest")
	ELDQuestStatus GetQuestStatus(FName QuestId) const;
	UFUNCTION(BlueprintPure, Category = "Quest")
	TArray<FLDQuestState> GetQuestStates() const { return QuestStates; } // 按值返回，同 GetSlots 说明

	UFUNCTION(BlueprintCallable, Category = "Quest") bool AcceptQuest(FName QuestId);
	UFUNCTION(BlueprintCallable, Category = "Quest") bool TurnInQuest(FName QuestId);
	// 开局自动接取无前置主线（GameMode BeginPlay 调一次）
	UFUNCTION(BlueprintCallable, Category = "Quest") void AutoAcceptMainQuests();

	// ---- 事件入口（各系统调用）----
	UFUNCTION(BlueprintCallable, Category = "Quest|Notify")
	void NotifyGathered(FName ItemId, int32 Count);
	UFUNCTION(BlueprintCallable, Category = "Quest|Notify")
	void NotifyCrafted(FName RecipeId, FName OutputItemId, int32 Count);
	UFUNCTION(BlueprintCallable, Category = "Quest|Notify")
	void NotifyKilled(FName InfectedType);
	UFUNCTION(BlueprintCallable, Category = "Quest|Notify")
	void NotifyBuilt(FName PieceId);
	UFUNCTION(BlueprintCallable, Category = "Quest|Notify")
	void NotifyReached(FName LocationTag);
	UFUNCTION(BlueprintCallable, Category = "Quest|Notify")
	void NotifyReturnedToCamp();

	// ---- 曙光一日 ----
	// 昼夜系统跨天时调用（DayCount 与 ALDDayNightCycle.DayCount 对齐）
	UFUNCTION(BlueprintCallable, Category = "Quest|DawnDay")
	void StartDawnDay(int32 DayCount);
	UFUNCTION(BlueprintPure, Category = "Quest|DawnDay")
	FLDDawnDayState GetDawnDay() const { return DawnDay; } // 按值返回，同 GetSlots 说明
	// 夜袭结算入口（叙事理由见 DawnDay.NightRaidReasonId）：记存活
	// 标记+剧情计数器，并发放存活奖励（废铁/旧世币基础量随天数
	// 缩放，乘同体 ULDCampProsperityComponent 夜袭倍率；无繁荣度
	// 组件倍率=1）。一夜只调一次的防重在调用方
	// ALDDayNightCycle::SettleNightRaidSurvived（武装消费+同日守卫）；
	// 本函数内部不做幂等——bNightRaidSurvived 在关掉曙光一日自动
	// 开启时不随天重置，拿它当守卫会误拦后续夜晚的记账与发奖。
	UFUNCTION(BlueprintCallable, Category = "Quest|DawnDay")
	void NotifyNightRaidSurvived();

	// ---- 每日委托 ----
	// 固定槽位 Id（下标 0~2 = 采集/击杀/上交），越界返回 NAME_None
	static FName DailyCommissionId(int32 SlotIndex);
	static bool IsDailyCommissionId(FName QuestId);
	// 刷新锚点天（0=从未刷新，FindDef 对每日槽位返回 nullptr）
	UFUNCTION(BlueprintPure, Category = "Quest|Daily")
	int32 GetDailyCommissionDay() const { return DailyCommissionDay; }
	// 确保 DayCount 当日委托已刷新：锚点已是当日或更新（读档/同日
	// 重复黎明边沿）直接返回 false 不重刷不广播；锚点更早则过期
	// 清除旧槽位状态（不惩罚）、按当日种子生成 3 条并广播刷新。
	// StartDawnDay 内同序调用；GameMode 读档完成时补调一次覆盖
	// 旧档（<v23 无锚点）与曙光一日已开启未走 StartDawnDay 的档。
	UFUNCTION(BlueprintCallable, Category = "Quest|Daily")
	bool EnsureDailyCommissions(int32 DayCount);
	// 旧档（<v23）恢复守卫专用：ImportState 后由存档子系统把读档前
	// 会话锚点写回，防旧档默认 0 覆盖（见 FLDQuestSaveData 注释）。
	// 只抬锚点不清任务状态；新档恢复不走此口。
	void RestoreDailyCommissionDayForLegacyLoad(int32 DayCount);

	// 存档
	FLDQuestSaveData ExportState() const;
	void ImportState(const FLDQuestSaveData& Data);
	virtual void ExportToSave(ULDSaveGameEx* Save) const override;
	virtual void ImportFromSave(const ULDSaveGameEx* Save) override;

private:
	TArray<FLDQuestState> QuestStates;
	FLDDawnDayState DawnDay;
	int32 TotalDawnDaysSettled = 0;
	// 每日委托锚点 + 定义缓存（定义按锚点天数确定性重生成，缓存
	// 只为 FindDef 返回稳定指针；mutable 因 FindDef 为 const）。
	// 刷新/读档时失效重建，不进存档（锚点进存档 v23）。
	int32 DailyCommissionDay = 0;
	mutable TArray<FLDQuestDef> DailyCommissionDefs;
	mutable int32 DailyCommissionDefsDay = 0;
	const FLDQuestDef* FindDailyCommissionDef(FName QuestId) const;
	static TArray<FLDQuestDef> BuildDailyCommissionDefs(int32 DayCount);

	ULDInventoryComponent* GetInventory() const;
	FLDQuestState* FindState(FName QuestId);
	const FLDQuestState* FindState(FName QuestId) const;
	void AdvanceObjectives(ELDObjectiveType Type, FName TargetId, int32 Count, FName AltTargetId = NAME_None);
	// 待广播事件快照：只存按值拷贝的 FName/枚举，不持有 QuestStates 元素
	// 引用。监听方在广播回调里接新任务/交付/重开任务会改 QuestStates
	// 数组（可能重分配），先完成全部状态推进、收集快照再统一广播，
	// 避免迭代中广播导致悬空引用/迭代失效。
	enum class ELDPendingQuestEvent : uint8 { Updated, Completed };
	struct FLDPendingQuestEvent
	{
		ELDPendingQuestEvent Kind = ELDPendingQuestEvent::Updated;
		FName QuestId = NAME_None;
	};
	// 目标全完成时推进完成状态（自动完成发奖/剧情挂钩，或转 ReadyToTurnIn），
	// 事件只追加到 OutEvents 不立即广播；返回是否自动完成（需解锁下一段主线）。
	// QuestId/Def 均按值传入，外部调用（发奖/剧情计数）回调改动
	// QuestStates 也不会使本函数持有的引用悬空。
	bool CheckQuestCompletion(FName QuestId, FLDQuestDef Def,
		TArray<FLDPendingQuestEvent>& OutEvents);
	void BroadcastPendingQuestEvents(const TArray<FLDPendingQuestEvent>& Events);
	void GrantRewards(const FLDQuestDef& Def);
	void ApplyStoryHooks(const FLDQuestDef& Def); // 计数器/NPC链推进
	// ProgressDelta 为本次计数增量（0 不广播进度，避免空事件刷 UI）
	void AdvanceDawnDay(int32 ProgressDelta);
	void SettleDawnDay();
};

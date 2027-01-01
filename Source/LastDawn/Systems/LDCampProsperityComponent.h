#pragma once
#include "CoreMinimal.h"
#include "Components/ActorComponent.h"
#include "TimerManager.h"
#include "Systems/LDItemTypes.h" // FLDItemAmount（升级奖励清单）
#include "LDCampProsperityComponent.generated.h"

// ============================================================================
// 营地繁荣度（对标《明日之后》营地繁荣度：庄园/营地成长的综合评分）
// - 挂载：主角 ALDPlayerCharacter（与 Building/CampPopulation/Story/
//   Achievement 同体，数据源全在同体或关卡里，FindComponentByClass
//   直达；不挂 GameMode——本工程无自定义 GameMode 承载系统组件的
//   先例，且读档恢复顺序在存档子系统里按玩家组件走，见文档）。
// - 手机架构：无 Tick。事件驱动（建造变化/人口变化即复算）+ 30s
//   低频定时器兜底（篝火点燃/熄灭、作物阶段、预置设施这类无委托
//   的变化）。复算含 6 类 TActorIterator 关卡扫描（篝火/菜地/储物
//   箱/工作台/净水器/雨水收集器），每类个位数~十几量级，30s 一次
//   可忽略；均衡档常驻负载为零（无每帧工作）。
// - 评分只读真实数据源，公式/阈值见 Docs/CampProsperity.md：
//   构件数与种类（ULDBuildingComponent::GetPieces）、防御等级
//   （ULDStoryComponent 计数器 camp_defense_level，建造组件同步）、
//   人口（ULDCampPopulationComponent::GetAliveCount）、种植地块
//   （ALDCropPlot 扫描+GetStage）、设施（建造记录 PieceId 与关卡
//   预置 Actor 取大，防自建+预置双计）、篝火（ALDCampfire::IsLit，
//   无等级概念，用点燃+耐久比）、陷阱构件数。
// - 等级 1~5，当前等级随评分升降（拆房/死人会掉级，增益按当前
//   等级）；历史最高等级与已领奖励标记落盘，评分本身不存、读档
//   实时重算，防读档刷一次性奖励。
// - 增益只提供数值查询（Get*Multiplier 等），本组件不直接改生存/
//   交易/收获结算——注入点见文档「增益注入点」，五项均已注入
//   生效（夜袭倍率接 ULDQuestComponent::NotifyNightRaidSurvived
//   存活奖励结算；与感染/餐食倍率同口径：查询方在结算处相乘）。
// - 升级只广播委托，不弹窗不播音（静默口径同成就系统）：集成层
//   订阅 OnProsperityLevelUp 转 Toast/成就。
// - 存档：v17 ULDSaveGameEx.ProsperityData，存档子系统显式收集/恢复
//   （旧档 <17 跳过，恢复在建造/世界之后最后静默复算）。
// - 未编译验证：本机无 UE5 工具链，代码按 UE5.5 API 编写。
// ============================================================================

// 一次评分的明细快照（HUD 营地面板/调试显示用，按值返回不悬空）。
USTRUCT(BlueprintType)
struct LASTDAWN_API FLDCampProsperityBreakdown
{
	GENERATED_BODY()
	UPROPERTY(BlueprintReadOnly) int32 TotalScore = 0;
	UPROPERTY(BlueprintReadOnly) int32 BuildingScore = 0;   // 构件数+种类
	UPROPERTY(BlueprintReadOnly) int32 DefenseScore = 0;    // camp_defense_level
	UPROPERTY(BlueprintReadOnly) int32 PopulationScore = 0; // 存活人口
	UPROPERTY(BlueprintReadOnly) int32 FarmingScore = 0;    // 菜地+在种
	UPROPERTY(BlueprintReadOnly) int32 FacilityScore = 0;   // 储物/工作台/净水/集雨
	UPROPERTY(BlueprintReadOnly) int32 CampfireScore = 0;   // 篝火点燃+耐久
	UPROPERTY(BlueprintReadOnly) int32 TrapScore = 0;       // 尖刺/绊索
	// 原始计数（面板显示「构件 42 · 人口 5」用）
	UPROPERTY(BlueprintReadOnly) int32 PieceCount = 0;
	UPROPERTY(BlueprintReadOnly) int32 PieceKindCount = 0;
	UPROPERTY(BlueprintReadOnly) int32 DefenseLevel = 0;
	UPROPERTY(BlueprintReadOnly) int32 AlivePopulation = 0;
	UPROPERTY(BlueprintReadOnly) int32 CropPlotCount = 0;
	UPROPERTY(BlueprintReadOnly) int32 GrowingPlotCount = 0;
	UPROPERTY(BlueprintReadOnly) bool bCampfireLit = false;
};

// 存档结构：只存历史最高等级 + 已领取奖励的等级集合。评分/当前
// 等级不存（读档按世界真值重算，拆掉的建筑不会靠旧档涨回来）。
USTRUCT(BlueprintType)
struct LASTDAWN_API FLDCampProsperitySaveData
{
	GENERATED_BODY()
	UPROPERTY(EditAnywhere, BlueprintReadWrite) int32 HighestLevel = 1;
	UPROPERTY(EditAnywhere, BlueprintReadWrite) TArray<int32> ClaimedRewardLevels;
	UPROPERTY(EditAnywhere, BlueprintReadWrite) int32 SaveVersion = 1;
};

// 升级（评分跨过更高等级时；含掉级后重新升回，bFirstTime=false
// 表示历史已到过、无新奖励）。Toast/成就集成订阅这个。
DECLARE_DYNAMIC_MULTICAST_DELEGATE_ThreeParams(FOnLDProsperityLevelUp,
	int32, NewLevel, FText, LevelName, bool, bFirstTime);
// 等级任意变化（含掉级）：HUD 角标/营地面板刷新用。
DECLARE_DYNAMIC_MULTICAST_DELEGATE_TwoParams(FOnLDProsperityLevelChanged,
	int32, OldLevel, int32, NewLevel);

UCLASS(ClassGroup = (LastDawn), meta = (BlueprintSpawnableComponent))
class LASTDAWN_API ULDCampProsperityComponent : public UActorComponent
{
	GENERATED_BODY()
public:
	ULDCampProsperityComponent();
	virtual void BeginPlay() override;
	virtual void EndPlay(const EEndPlayReason::Type EndPlayReason) override;

	// 低频复算间隔（秒）：事件驱动为主，此为兜底。调小无收益，
	// 篝火/作物状态变化最多晚这么久反映到评分。
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Prosperity",
		meta = (ClampMin = "5", ClampMax = "300"))
	float RecalculateIntervalSeconds = 30.f;
	// 「营地内」判定半径（cm）：以最近一座点燃篝火为圆心。增益
	// 注入方查 IsOwnerInCamp() 决定是否吃营地回复类增益。
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Prosperity",
		meta = (ClampMin = "500"))
	float CampRadiusCm = 2500.f;

	UPROPERTY(BlueprintAssignable, Category = "Prosperity")
	FOnLDProsperityLevelUp OnProsperityLevelUp;
	UPROPERTY(BlueprintAssignable, Category = "Prosperity")
	FOnLDProsperityLevelChanged OnProsperityLevelChanged;

	// ---- 查询（读缓存，复算时更新；HUD 每帧读也零成本）----
	UFUNCTION(BlueprintPure, Category = "Prosperity")
	int32 GetCurrentLevel() const { return CurrentLevel; }
	UFUNCTION(BlueprintPure, Category = "Prosperity")
	int32 GetHighestLevel() const { return HighestLevel; }
	UFUNCTION(BlueprintPure, Category = "Prosperity")
	int32 GetScore() const { return CachedBreakdown.TotalScore; }
	UFUNCTION(BlueprintPure, Category = "Prosperity")
	FLDCampProsperityBreakdown GetBreakdown() const { return CachedBreakdown; }
	// 距下一级还差多少分（已满级返回 0）；面板进度条用。
	UFUNCTION(BlueprintPure, Category = "Prosperity")
	int32 GetScoreToNextLevel() const;
	// 下一级阈值（满级返回当前阈值）；进度条分母用。
	UFUNCTION(BlueprintPure, Category = "Prosperity")
	int32 GetNextLevelThreshold() const;
	UFUNCTION(BlueprintPure, Category = "Prosperity")
	static FText GetLevelName(int32 Level);
	UFUNCTION(BlueprintPure, Category = "Prosperity")
	static int32 GetLevelThreshold(int32 Level);
	// 挂载者是否在营地内（最近点燃篝火 CampRadiusCm 内；无点燃
	// 篝火恒 false）。查的是上次复算缓存的篝火位置，不扫描。
	UFUNCTION(BlueprintPure, Category = "Prosperity")
	bool IsOwnerInCamp() const;

	// ---- 增益数值（按当前等级；注入点见 Docs/CampProsperity.md）----
	// 营地内生命回复（点/秒，L1=0）：生存结算处在营地内时
	// Heal(GetCampHealthRegenPerSec()*Dt)。
	UFUNCTION(BlueprintPure, Category = "Prosperity|Benefits")
	float GetCampHealthRegenPerSec() const;
	// 营地内体力恢复倍率：乘 ULDSurvivalComponent::StaminaRegenPerSec
	// （与感染/餐食倍率同注入点连乘）。
	UFUNCTION(BlueprintPure, Category = "Prosperity|Benefits")
	float GetCampStaminaRegenMultiplier() const;
	// 游商买入价倍率（<1 打折）：交易结算算 BuyPrice 时乘并
	// 向上取整、下限 1 旧世币。
	UFUNCTION(BlueprintPure, Category = "Prosperity|Benefits")
	float GetTraderBuyPriceMultiplier() const;
	// 作物收获额外产出概率 0~1：收获结算掷骰，命中主产出 +1。
	UFUNCTION(BlueprintPure, Category = "Prosperity|Benefits")
	float GetCropBonusYieldChance() const;
	// 夜袭奖励倍率 L1~L5 = 1.00/1.10/1.25/1.40/1.60：夜袭存活
	// 结算 ULDQuestComponent::NotifyNightRaidSurvived 发废铁/旧世币
	// 时乘（向上取整、单项封顶 999，口径见该函数注释）。
	UFUNCTION(BlueprintPure, Category = "Prosperity|Benefits")
	float GetNightRaidRewardMultiplier() const;

	// ---- 一次性升级奖励（两阶段，防满包丢失/读档重复领）----
	// 某等级奖励是否可领：等级<=历史最高、未领过、该等级有奖励表。
	UFUNCTION(BlueprintPure, Category = "Prosperity|Rewards")
	bool CanClaimLevelReward(int32 Level) const;
	// 待领等级列表（升序）；面板红点/自动发放用。
	UFUNCTION(BlueprintPure, Category = "Prosperity|Rewards")
	TArray<int32> GetClaimableRewardLevels() const;
	// 取奖励清单（不标记已领）：集成方先 GrantItems 入包
	// （ULDInventoryComponent::GrantItems，装不下进 PendingOverflow
	// 不丢失），成功后调 MarkRewardClaimed。不可领返回 false。
	UFUNCTION(BlueprintCallable, Category = "Prosperity|Rewards")
	bool GetLevelRewardItems(int32 Level, TArray<FLDItemAmount>& OutItems) const;
	// 标记已领并标存档脏。重复标记/不可领返回 false（幂等防刷）。
	UFUNCTION(BlueprintCallable, Category = "Prosperity|Rewards")
	bool MarkRewardClaimed(int32 Level);

	// 立即复算（事件入口/调试/面板打开时调）。等级变化广播委托；
	// bSilent=true 时只更新缓存不广播（读档恢复后校准用）。
	UFUNCTION(BlueprintCallable, Category = "Prosperity")
	void RecalculateNow(bool bSilent = false);

	// ---- 存档收集/恢复（集成见文档，v17 字段建议）----
	FLDCampProsperitySaveData ExportState() const;
	// 恢复：钳制等级/去重已领集合，不广播、不标脏；随后静默复算
	// 当前等级（世界真值），历史最高取存档与当前较大者防回退。
	void ImportState(const FLDCampProsperitySaveData& Data);

private:
	int32 CurrentLevel = 1;
	int32 HighestLevel = 1;
	TArray<int32> ClaimedRewardLevels;
	FLDCampProsperityBreakdown CachedBreakdown;
	// 上次复算时点燃篝火的位置（IsOwnerInCamp 用，免扫描）
	TArray<FVector> LitCampfireLocations;
	bool bInitialRecalcDone = false;
	FTimerHandle RecalcTimer;

	FLDCampProsperityBreakdown ComputeBreakdown() const;
	static int32 LevelForScore(int32 Score);
	// 设施分类分：首台 15、每多一台 +3（最多计 5 台）
	static int32 FacilityCategoryScore(int32 Count);

	UFUNCTION() void HandleBuildChanged(FGuid PieceId, bool bPlaced);
	UFUNCTION() void HandlePopulationChanged(int32 AliveCount, int32 RegisteredCount);
	UFUNCTION() void HandleRecalcTimer();
};

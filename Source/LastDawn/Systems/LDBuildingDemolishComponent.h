#pragma once
#include "CoreMinimal.h"
#include "Components/ActorComponent.h"
#include "TimerManager.h"
#include "Systems/LDItemTypes.h"
#include "LDBuildingDemolishComponent.generated.h"

class ULDBuildingComponent;
class ULDInventoryComponent;
class USoundBase;

// 承重件拆除策略：拆掉支撑件后失去支撑的上方/相邻结构件如何处理。
UENUM(BlueprintType)
enum class ELDDemolishSupportPolicy : uint8
{
	// 允许拆除：预览/确认时明确警告将连锁坍塌的件数，执行后由
	// ULDBuildingComponent::RecalculateIntegrity 真坍塌（无返还，
	// 与被感染者打塌同口径）。默认，与现有 DemolishPiece 行为一致。
	WarnAndAllow UMETA(DisplayName = "警告后允许（连锁坍塌）"),
	// 拒绝拆除：只要预演会让任一结构件失去支撑就挡下，提示先拆上方件。
	BlockIfWouldCollapse UMETA(DisplayName = "会连锁坍塌则拒绝")
};

// 拆除预览（瞄准/长按/待确认时给 HUD 显示，不改任何数据）。
USTRUCT(BlueprintType)
struct LASTDAWN_API FLDDemolishPreview
{
	GENERATED_BODY()
	// 是否瞄到了一个可识别的自建构件（false 时其余字段无意义）。
	UPROPERTY(BlueprintReadOnly) bool bHasTarget = false;
	// 当前是否允许拆（CanDemolishPiece + 距离 + 支撑策略全过）。
	UPROPERTY(BlueprintReadOnly) bool bCanDemolish = false;
	UPROPERTY(BlueprintReadOnly) FGuid PieceId;
	UPROPERTY(BlueprintReadOnly) FName PieceDefId = NAME_None;
	UPROPERTY(BlueprintReadOnly) FText DisplayName;
	// 有效耐久比例 0~1（权威源口径同 ULDBuildingComponent）。
	UPROPERTY(BlueprintReadOnly) float HealthFrac = 1.f;
	// 实际将返还的材料（已含「至少 1」补齐，见组件类注释）。
	UPROPERTY(BlueprintReadOnly) TArray<FLDItemAmount> Refund;
	// 拆掉它会失去支撑而连锁坍塌的结构件（预演，不含目标本身；
	// 坍塌件无返还）。HUD 确认文案必须带这个数，防误拆地基。
	UPROPERTY(BlueprintReadOnly) TArray<FGuid> WouldCollapseIds;
	UPROPERTY(BlueprintReadOnly) FVector PieceLocation = FVector::ZeroVector;
	// bCanDemolish=false 时的人话原因（直接上 Toast/确认框）。
	UPROPERTY(BlueprintReadOnly) FString Reason;
};

// 拆除执行结果（成功/失败都填，HUD 据此 Toast，不靠猜）。
USTRUCT(BlueprintType)
struct LASTDAWN_API FLDDemolishResult
{
	GENERATED_BODY()
	UPROPERTY(BlueprintReadOnly) bool bSuccess = false;
	UPROPERTY(BlueprintReadOnly) FGuid PieceId;
	UPROPERTY(BlueprintReadOnly) FName PieceDefId = NAME_None;
	UPROPERTY(BlueprintReadOnly) FText DisplayName;
	// 本次返还总量（入包 + 溢出暂存合计，即玩家最终能拿到的）。
	UPROPERTY(BlueprintReadOnly) TArray<FLDItemAmount> RefundGranted;
	// 其中因背包满/超重进 PendingOverflow 暂存的部分（不吞：
	// 腾空自动补入、随存档落盘，见 ULDInventoryComponent）。
	// 非空时 HUD 应提示「背包已满，部分材料暂存」。
	UPROPERTY(BlueprintReadOnly) TArray<FLDItemAmount> OverflowToPending;
	// 本次拆除连锁坍塌的结构件（无返还）。
	UPROPERTY(BlueprintReadOnly) TArray<FGuid> CollapsedIds;
	UPROPERTY(BlueprintReadOnly) FVector PieceLocation = FVector::ZeroVector;
	UPROPERTY(BlueprintReadOnly) FString Reason;
};

// 长按开始/取消（HUD 绑它显示/隐藏长按进度环）。
DECLARE_DYNAMIC_MULTICAST_DELEGATE_OneParam(FOnLDDemolishHoldChanged,
	const FLDDemolishPreview&, Preview);
// 拆除成功（返还已入包/暂存、坍塌已发生后广播）。
DECLARE_DYNAMIC_MULTICAST_DELEGATE_OneParam(FOnLDDemolishCompleted,
	const FLDDemolishResult&, Result);
// 拆除失败（原因可直接 Toast）。
DECLARE_DYNAMIC_MULTICAST_DELEGATE_OneParam(FOnLDDemolishFailed,
	const FString&, Reason);
// 音效/特效钩子：拆除成功时在构件位置广播，音频/粒子系统绑它
// 播拆除声、尘土粒子、相机微震。本组件不直接依赖粒子模块
// （手机包体/模块口径），只另提供可选 DemolishSound 直播。
DECLARE_DYNAMIC_MULTICAST_DELEGATE_ThreeParams(FOnLDDemolishFxRequested,
	FVector, Location, FName, PieceDefId, int32, CollapsedCount);

// ============================================================================
// 建筑拆除与材料返还（交互层，2027-01-01）
// - 定位：只做「瞄准 + 防误触确认 + 影响预演 + 返还补齐」，真正
//   拆除一律走同 Actor 上 ULDBuildingComponent::DemolishPiece 这条
//   既有权威路径（移除记录/销毁 Actor/返还/连锁坍塌/剧情计数/
//   存档标脏全在那边），本组件不复制第二份拆除逻辑、不改共享文件。
// - 瞄准：射线（ECC_Visibility）打中 ALDBuildPiece 后按 Actor 位置
//   对号建造记录（SpawnActorFor 以记录 Transform 生成，位置精确
//   对应；容差内无记录 = 关卡预置件，不可拆并给原因）。另有
//   ById / Nearest 入口兼容现有 ULDCraftBuildWidget 最近构件口径。
// - 防误触两条路任选：长按（BeginHold -> 定时器到点自动执行，
//   中途 RefreshHoldAim 瞄丢即取消）或两段确认（Arm -> Confirm，
//   超时自动解除待确认）。TryDemolish 为一键直拆（调试/蓝图用，
//   正式 HUD 不要绑它，防误触拆地基）。
// - 返还口径：目标 = 已投入材料（GetInvestedCosts：建造造价 +
//   累计升级造价，含建造熟练度折扣）
//   x 构件表 DemolishRefundRatio（默认 0.5）向下取整、每项至少 1。
//   既有 GetDemolishRefund 还乘剩余血量比例、破损件可能返 0；
//   本组件在 DemolishPiece 成功后把差额经 GrantItems 补齐到上述
//   目标（bTopUpRefundToHalfCost，默认开）。若日后主 agent 把
//   「至少 1/不乘血量」改进 ULDBuildingComponent 公式，关掉本开关
//   即可，预览与实返共用同一计算不漂移。定义丢失的构件无造价
//   可算，只拆不返（与既有口径一致）。
// - 满包溢出：选「不吞」路线——返还全走 GrantItems，装不下的进
//   PendingOverflow 暂存（腾空自动补入、随存档落盘），与围栏/
//   收获溢出不吞同口径；不生成地面掉落（省 Actor/物理、手机
//   口径），也不因满包拒绝拆除（拆地基时被背包卡住更恼人）。
//   结果里 OverflowToPending 单独列出供 HUD 提示。
// - 承重/支撑：拆除前按与 RecalculateIntegrity 完全相同的邻接
//   规则（|Δ|<=GridSize 三轴、MaxSupportHops 跳、地基为源、
//   Prop 不参与）做一次「假装已拆」的 BFS 预演，算出会失去
//   支撑连锁坍塌的件数给确认文案；策略 WarnAndAllow（默认）/
//   BlockIfWouldCollapse 可配。预演只读，不改完整性数据。
// - 手机架构：无常驻 Tick（PrimaryComponentTick 关）。长按/待
//   确认超时各一个一次性定时器；进度查询是纯时间差计算，HUD
//   在按钮按下期间以既有低频定时器（0.1s）轮询即可。射线只在
//   瞄准/按下/刷新时打，不每帧打。
// - 存档：不实现 ILDSystemSerializable、不进存档、不升版本；
//   长按/待确认是瞬时状态，读档/死亡/关面板时 CancelAll()。
//   拆除本身的落盘由 DemolishPiece 标脏完成。
// - 只挂主角（与 ULDBuildingComponent/ULDInventoryComponent 同
//   Actor）；无建造组件时所有 API 安全失败并给原因。
// ⚠️ 未编译验证（本机无 UE 环境），数值均为骨架值待真机手玩调。
// ============================================================================
UCLASS(ClassGroup = (LastDawn), meta = (BlueprintSpawnableComponent))
class LASTDAWN_API ULDBuildingDemolishComponent : public UActorComponent
{
	GENERATED_BODY()
public:
	ULDBuildingDemolishComponent();

	// 射线瞄准距离（cm，从射线起点算）。
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Build|Demolish",
		meta = (ClampMin = "100"))
	float TraceRange = 700.f;
	// 玩家到构件的水平距离上限（cm）：超了不许拆，防隔墙拆家。
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Build|Demolish",
		meta = (ClampMin = "100"))
	float MaxDemolishDistance = 700.f; // 与建造面板 DemolishRepairRange 对齐，面板能锁定的目标长按都能拆
	// 长按时长（秒）：按满自动执行拆除。
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Build|Demolish",
		meta = (ClampMin = "0.2", ClampMax = "3"))
	float HoldDurationSeconds = 0.8f;
	// 两段确认待确认有效期（秒）：超时自动解除，防隔很久误点确认。
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Build|Demolish",
		meta = (ClampMin = "1", ClampMax = "30"))
	float ArmTimeoutSeconds = 5.f;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Build|Demolish")
	ELDDemolishSupportPolicy SupportPolicy = ELDDemolishSupportPolicy::WarnAndAllow;
	// 返还补齐到「造价 x 返还比例向下取整、至少 1」（见类注释）。
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Build|Demolish")
	bool bTopUpRefundToHalfCost = true;
	// 可选拆除音效（赋值才播；特效走 OnDemolishFxRequested 委托）。
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Build|Demolish")
	TObjectPtr<USoundBase> DemolishSound;

	UPROPERTY(BlueprintAssignable, Category = "Build|Demolish")
	FOnLDDemolishHoldChanged OnHoldStarted;
	UPROPERTY(BlueprintAssignable, Category = "Build|Demolish")
	FOnLDDemolishHoldChanged OnHoldCancelled;
	UPROPERTY(BlueprintAssignable, Category = "Build|Demolish")
	FOnLDDemolishCompleted OnDemolishCompleted;
	UPROPERTY(BlueprintAssignable, Category = "Build|Demolish")
	FOnLDDemolishFailed OnDemolishFailed;
	UPROPERTY(BlueprintAssignable, Category = "Build|Demolish")
	FOnLDDemolishFxRequested OnDemolishFxRequested;

	// ---- 预览（只读，HUD 瞄准提示/确认文案用）----
	// 射线瞄准预览：Start/Direction 一般传相机位置与朝向。
	UFUNCTION(BlueprintCallable, Category = "Build|Demolish")
	bool GetPreviewByRay(const FVector& Start, const FVector& Direction,
		FLDDemolishPreview& OutPreview) const;
	UFUNCTION(BlueprintCallable, Category = "Build|Demolish")
	bool GetPreviewById(FGuid PieceId, FLDDemolishPreview& OutPreview) const;
	// 最近构件预览（兼容现有建造面板最近选中口径）。
	UFUNCTION(BlueprintCallable, Category = "Build|Demolish")
	bool GetPreviewNearest(FLDDemolishPreview& OutPreview) const;

	// ---- 长按拆除（触屏主推：按住拆除钮/长按构件）----
	// 开始长按：瞄准并锁定目标、起定时器。瞄不到/不可拆返回
	// false 并广播 OnDemolishFailed（原因在 OutPreview.Reason）。
	UFUNCTION(BlueprintCallable, Category = "Build|Demolish")
	bool BeginHold(const FVector& Start, const FVector& Direction,
		FLDDemolishPreview& OutPreview);
	// 按 Id 开始长按（建造面板最近构件口径用：面板已锁定目标、
	// 玩家未必正瞄着它，射线版会瞄丢）。语义同 BeginHold：
	// 不可拆返回 false 并广播 OnDemolishFailed。
	UFUNCTION(BlueprintCallable, Category = "Build|Demolish")
	bool BeginHoldById(FGuid PieceId, FLDDemolishPreview& OutPreview);
	// 长按期间低频（0.1s）刷新瞄准：仍瞄着同一件返回 true；
	// 瞄丢/目标已不存在则取消长按并返回 false。HUD 不调用也行
	// （到点执行前仍会复检存在/可拆/距离），但调用才防「按住
	// 转身拆掉身后另一件」。
	UFUNCTION(BlueprintCallable, Category = "Build|Demolish")
	bool RefreshHoldAim(const FVector& Start, const FVector& Direction);
	// 松手/关面板/读档/死亡时取消（无长按进行中则无事发生）。
	UFUNCTION(BlueprintCallable, Category = "Build|Demolish")
	void CancelHold();
	UFUNCTION(BlueprintPure, Category = "Build|Demolish")
	bool IsHolding() const { return bHolding; }
	// 长按进度 0~1（纯时间差，HUD 进度环轮询用，不 Tick）。
	UFUNCTION(BlueprintPure, Category = "Build|Demolish")
	float GetHoldProgress() const;

	// ---- 两段确认拆除（点拆除 -> 再点确认，兼容现有面板口径）----
	UFUNCTION(BlueprintCallable, Category = "Build|Demolish")
	bool ArmDemolishByRay(const FVector& Start, const FVector& Direction,
		FLDDemolishPreview& OutPreview);
	UFUNCTION(BlueprintCallable, Category = "Build|Demolish")
	bool ArmDemolishById(FGuid PieceId, FLDDemolishPreview& OutPreview);
	// 执行待确认拆除；无待确认/已超时返回 false 并给原因。
	UFUNCTION(BlueprintCallable, Category = "Build|Demolish")
	bool ConfirmArmedDemolish(FLDDemolishResult& OutResult);
	UFUNCTION(BlueprintCallable, Category = "Build|Demolish")
	void CancelArmed();
	UFUNCTION(BlueprintPure, Category = "Build|Demolish")
	bool IsArmed() const { return ArmedPieceId.IsValid(); }

	// ---- 一键直拆（调试/蓝图脚本用，正式 HUD 走长按或两段确认）----
	UFUNCTION(BlueprintCallable, Category = "Build|Demolish")
	bool TryDemolish(const FVector& Start, const FVector& Direction,
		FLDDemolishResult& OutResult);
	UFUNCTION(BlueprintCallable, Category = "Build|Demolish")
	bool TryDemolishById(FGuid PieceId, FLDDemolishResult& OutResult);

	// 长按与待确认一并取消（读档/死亡/切场景/关面板时调）。
	UFUNCTION(BlueprintCallable, Category = "Build|Demolish")
	void CancelAll();

protected:
	virtual void EndPlay(const EEndPlayReason::Type EndPlayReason) override;

private:
	FTimerHandle HoldTimer;
	FTimerHandle ArmTimer;
	bool bHolding = false;
	FGuid HoldPieceId;
	double HoldStartTimeSeconds = 0.0;
	FGuid ArmedPieceId;
	// 执行拆除期间捕获连锁坍塌（绑建造组件 OnPieceCollapsed）。
	bool bCapturingCollapse = false;
	TArray<FGuid> CapturedCollapsedIds;
	TWeakObjectPtr<ULDBuildingComponent> BoundBuilding;

	ULDBuildingComponent* GetBuilding() const;
	ULDInventoryComponent* GetInventory() const;
	// 确保已绑当前建造组件的坍塌委托（组件后挂/换组件时重绑）。
	void EnsureCollapseBinding();
	UFUNCTION()
	void HandlePieceCollapsed(FGuid PieceId);

	// 射线打中构件 Actor -> 对号建造记录 Id（预置件无记录返回无效）。
	FGuid TracePieceId(const FVector& Start, const FVector& Direction,
		FString& OutReason) const;
	bool BuildPreview(FGuid PieceId, FLDDemolishPreview& OutPreview) const;
	// 支撑预演：假装拆掉 TargetId 后会连锁坍塌的结构件 Id 列表。
	TArray<FGuid> SimulateWouldCollapse(ULDBuildingComponent* Building,
		FGuid TargetId) const;
	// 目标返还（造价 x 比例取整至少 1）与既有公式返还的差额补齐量。
	void ComputeRefundPlan(ULDBuildingComponent* Building, FGuid PieceId,
		TArray<FLDItemAmount>& OutTotalRefund,
		TArray<FLDItemAmount>& OutTopUp) const;
	bool ExecuteDemolish(FGuid PieceId, FLDDemolishResult& OutResult);
	// 长按共用起手（射线/ById 两入口预览通过后调用）：锁定目标、
	// 起一次性定时器、广播 OnHoldStarted。
	bool StartHold(const FLDDemolishPreview& Preview);
	void HandleHoldTimerFired();
	void HandleArmTimerFired();
	void FailWith(const FString& Reason, FLDDemolishResult* OutResult = nullptr);
};

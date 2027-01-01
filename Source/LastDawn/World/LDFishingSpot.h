#pragma once
#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "TimerManager.h"
#include "LDFishingSpot.generated.h"

class USceneComponent;
class UStaticMeshComponent;
class UBoxComponent;
class UMaterialInstanceDynamic;
class ALDFishingSpot;

// 垂钓状态：空闲 -> 等待咬钩 -> 咬钩窗口（限时收竿）-> 回空闲。
// 状态只存本 Actor 内存，不进存档（垂钓是秒级瞬时玩法，读档/重生
// 后回空闲即可，与种植地块的长周期状态不同）。
UENUM(BlueprintType)
enum class ELDFishingState : uint8
{
	Idle,    // 空闲，可开始垂钓
	Waiting, // 已抛竿，等咬钩（随机时长定时器）
	Biting   // 咬钩窗口内，再按 Interact 收竿，超时脱钩
};

// 一次收竿的渔获档位：小鱼 / 大鱼（生鱼数量更多）/ 杂物（河里捞上
// 的废铁）。概率见 ALDFishingSpot 的 BigFishChance01 / JunkChance01。
UENUM(BlueprintType)
enum class ELDFishingCatchTier : uint8
{
	SmallFish,
	BigFish,
	Junk
};

// 一次收竿的渔获包：经 OnFishingCaught 委托交给集成方入包，本类不
// 直接碰背包（与 LDCropPlot 收获产出包同口径）。满包不吞由集成方
// GrantItems 溢出暂存保证，本类广播时状态已回空闲，不做回滚。
USTRUCT(BlueprintType)
struct LASTDAWN_API FLDFishingCatchResult
{
	GENERATED_BODY()
	UPROPERTY(BlueprintReadOnly, Category = "Fishing") ELDFishingCatchTier Tier = ELDFishingCatchTier::SmallFish;
	UPROPERTY(BlueprintReadOnly, Category = "Fishing") FName ItemId = NAME_None;
	UPROPERTY(BlueprintReadOnly, Category = "Fishing") int32 Count = 0;
};

// 开始垂钓（蓝图接抛竿音效/动画）
DECLARE_DYNAMIC_MULTICAST_DELEGATE_TwoParams(FOnLDFishingStarted, ALDFishingSpot*, Spot, AActor*, Fisher);
// 咬钩：咬钩窗口已打开，HUD 提示走这条（工程暂无通用 Toast 通道，
// 提示文案见 GetInteractPrompt / OnFishingPrompt；浮标同时变色放大
// 作世界内提示，不依赖 HUD 接线也能玩）
DECLARE_DYNAMIC_MULTICAST_DELEGATE_TwoParams(FOnLDFishingBite, ALDFishingSpot*, Spot, AActor*, Fisher);
// 收竿成功：渔获包交给集成方入包（满包口径见 FLDFishingCatchResult）
DECLARE_DYNAMIC_MULTICAST_DELEGATE_ThreeParams(FOnLDFishingCaught, ALDFishingSpot*, Spot, AActor*, Fisher, FLDFishingCatchResult, Result);
// 脱钩（咬钩窗口超时未收竿）/ 提前收竿取消 / 走远自动取消共用
DECLARE_DYNAMIC_MULTICAST_DELEGATE_TwoParams(FOnLDFishingEscaped, ALDFishingSpot*, Spot, AActor*, Fisher);
// 提示文案通道：抛竿/咬钩/渔获/脱钩时广播一句中文提示，HUD 将来
// 接通用 Toast 时听这条即可，本类不直接依赖任何 UI 类
DECLARE_DYNAMIC_MULTICAST_DELEGATE_TwoParams(FOnLDFishingPrompt, ALDFishingSpot*, Spot, FText, Prompt);

// ============================================================================
// 河湾钓点（水岸垂钓玩法闭环：抛竿 -> 等待 -> 咬钩窗口收竿 -> 渔获入包
// -> 篝火烤鱼配方，见 LDCraftingComponent 的 CookedFish 配方）
// - 玩法口径：Interact 开始垂钓，随机等待 MinWaitSeconds~MaxWaitSeconds
//   后进入咬钩窗口 BiteWindowSeconds（默认 1.5 秒），窗口内再按
//   Interact 收竿得渔获（小鱼/大鱼/杂物概率分档），超时脱钩回空闲。
//   等待中再按 Interact = 提前收竿取消（无渔获）；垂钓者走出
//   CancelDistance 后咬钩时刻自动取消，不隔空钓鱼。
// - 触屏口径：不新增常驻按钮。主角 ALDPlayerCharacter::Interact 是
//   键鼠/手柄/触屏 HUD 交互按钮共用入口，射线命中钓点开始垂钓；
//   垂钓进行中主角把 Interact 直转本钓点收竿（不要求准星再压中
//   钓点，1.5 秒窗口内触屏瞄准来不及），见 LDPlayerCharacter
//   Interact 钓鱼分支。战斗按钮/物品栏布局不受本类影响。
// - 手机架构：不开常驻 Tick。等待/咬钩各一个一次性定时器，空闲时
//   零定时器零开销；浮标变色只在状态切换时刷一次。
// - 占位视觉：PostMesh（木桩）/ BuoyMesh（浮标）/ LineMesh（钓线）
//   网格在蓝图子类或关卡实例指定，C++ 不绑资产路径（与 LDCropPlot
//   同口径）。未指定网格时 BeginPlay 用引擎 Cube/Sphere 占位并染
//   灰黄低饱和色（末世感，绝不白膜）；浮标颜色随状态变：空闲灰黄、
//   等待浑水土黄、咬钩锈橙并放大——咬钩的世界内提示。指定了正式
//   网格不染色、不动美术原色（咬钩放大仍生效）。HitBox 带
//   Visibility 通道碰撞供交互射线命中（与 LDWorkbench 同口径），
//   同时挡 Pawn 防穿桩；网格本身无碰撞。
// - 朝向约定：Actor 本地 +X 朝水面，浮标占位摆在 +X 前方；关卡摆放
//   时 yaw 朝河湾（见 create_main_level.py FISHING_SPOT_PLACEMENTS）。
// - 物品 Id 口径：渔获都是 FName 物品 Id，与背包一致；RawFish /
//   Scrap 已登记进内置物品表（Systems/LDItemTypes.cpp）。单人占用：
//   同一钓点同时只接一位垂钓者（单机口径，Fisher 记录在案）。
// ⚠️ 未编译验证（本机无 UE 环境），数值均为骨架值待真机手玩调。
// ============================================================================
UCLASS(Blueprintable)
class LASTDAWN_API ALDFishingSpot : public AActor
{
	GENERATED_BODY()
public:
	ALDFishingSpot();
	virtual void BeginPlay() override;
	virtual void EndPlay(const EEndPlayReason::Type EndPlayReason) override;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Fishing")
	USceneComponent* Root = nullptr;
	// 木桩网格占位：蓝图/关卡指定正式网格；未指定则 Cube 占位
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Fishing")
	UStaticMeshComponent* PostMesh = nullptr;
	// 浮标网格占位：本地 +X 前方水面处，状态变色/咬钩放大
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Fishing")
	UStaticMeshComponent* BuoyMesh = nullptr;
	// 钓线网格占位：桩顶到浮标的细长盒（正式网格指定后不染色）
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Fishing")
	UStaticMeshComponent* LineMesh = nullptr;
	// 交互/阻挡盒：Visibility 供 Interact 射线命中、Pawn 防穿桩
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Fishing")
	UBoxComponent* HitBox = nullptr;

	// 钓点标记：关卡里每个钓点填唯一值（如 Fishing_River_01），
	// 摆放/校验脚本按此认领（不进存档，垂钓状态不持久化）
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Fishing")
	FName SpotId = NAME_None;
	// 交互距离（cm，与主角 InteractRange 350、菜园/工作台对齐）
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Fishing",
		meta = (ClampMin = "0.0"))
	float InteractRange = 350.f;
	// 走远自动取消距离（cm）：咬钩时刻垂钓者远于此则取消本竿
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Fishing",
		meta = (ClampMin = "0.0"))
	float CancelDistance = 700.f;

	// 抛竿后等待咬钩的随机时长区间（秒）
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Fishing|Timing",
		meta = (ClampMin = "0.1"))
	float MinWaitSeconds = 4.f;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Fishing|Timing",
		meta = (ClampMin = "0.1"))
	float MaxWaitSeconds = 12.f;
	// 咬钩窗口（秒）：窗口内再按 Interact 收竿，超时脱钩
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Fishing|Timing",
		meta = (ClampMin = "0.1"))
	float BiteWindowSeconds = 1.5f;

	// 大鱼概率（0~1）：生鱼 BigFishCount 条
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Fishing|Catch",
		meta = (ClampMin = "0.0", ClampMax = "1.0"))
	float BigFishChance01 = 0.2f;
	// 杂物概率（0~1）：河里捞上废铁 JunkCount 件；与大鱼概率之和
	// 超过 1 时按先大鱼后杂物的顺序钳制，小鱼概率为剩余部分
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Fishing|Catch",
		meta = (ClampMin = "0.0", ClampMax = "1.0"))
	float JunkChance01 = 0.15f;
	// 小鱼/大鱼渔获（物品 Id 已登记物品表，见类注释）
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Fishing|Catch")
	FName FishItemId = TEXT("RawFish");
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Fishing|Catch",
		meta = (ClampMin = "1"))
	int32 SmallFishCount = 1;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Fishing|Catch",
		meta = (ClampMin = "1"))
	int32 BigFishCount = 3;
	// 杂物渔获
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Fishing|Catch")
	FName JunkItemId = TEXT("Scrap");
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Fishing|Catch",
		meta = (ClampMin = "1"))
	int32 JunkCount = 1;

	UPROPERTY(BlueprintAssignable, Category = "Fishing")
	FOnLDFishingStarted OnFishingStarted;
	UPROPERTY(BlueprintAssignable, Category = "Fishing")
	FOnLDFishingBite OnFishingBite;
	UPROPERTY(BlueprintAssignable, Category = "Fishing")
	FOnLDFishingCaught OnFishingCaught;
	UPROPERTY(BlueprintAssignable, Category = "Fishing")
	FOnLDFishingEscaped OnFishingEscaped;
	UPROPERTY(BlueprintAssignable, Category = "Fishing")
	FOnLDFishingPrompt OnFishingPrompt;

	// 统一交互入口（主角 Interact 射线命中本钓点、或垂钓进行中
	// 主角直转收竿时调用，与菜园/工作台同签名；Interactor 传空按
	// 玩家 Pawn 算距离）。按状态分发：空闲->开始垂钓；等待->提前
	// 收竿取消；咬钩窗口->收竿得渔获。超出 InteractRange、或钓点
	// 正被另一位垂钓者占用时返回 false。返回 true 表示本次交互
	// 已被处理。
	UFUNCTION(BlueprintCallable, Category = "Fishing|Interact")
	bool Interact(AActor* Interactor);
	// HUD 交互提示文案（按状态生成：「垂钓」「等待咬钩…再按收竿」
	// 「咬钩了！快收竿」）。文案暂为中文直写，未接本地化表。
	UFUNCTION(BlueprintPure, Category = "Fishing|Interact")
	FText GetInteractPrompt() const;

	UFUNCTION(BlueprintPure, Category = "Fishing")
	ELDFishingState GetState() const { return State; }
	UFUNCTION(BlueprintPure, Category = "Fishing")
	bool IsIdle() const { return State == ELDFishingState::Idle; }
	UFUNCTION(BlueprintPure, Category = "Fishing")
	bool IsWaiting() const { return State == ELDFishingState::Waiting; }
	UFUNCTION(BlueprintPure, Category = "Fishing")
	bool IsBiting() const { return State == ELDFishingState::Biting; }
	// 当前垂钓者（空闲为 nullptr）
	UFUNCTION(BlueprintPure, Category = "Fishing")
	AActor* GetFisher() const { return Fisher.Get(); }
	// 强制取消本竿（调试/剧情清场用；不广播脱钩，只回空闲刷视觉）
	UFUNCTION(BlueprintCallable, Category = "Fishing")
	void CancelFishing();

private:
	// 等待定时器到期：进入咬钩窗口（走远/垂钓者失效则自动取消）
	void HandleBiteTimer();
	// 咬钩窗口定时器到期：脱钩回空闲
	void HandleEscapeTimer();
	// 状态切换统一入口：改状态、刷浮标视觉（广播由调用方按事件发）
	void SetState(ELDFishingState NewState);
	// 回空闲统一收尾：清定时器、清垂钓者、刷视觉（不广播）
	void ResetToIdle();
	// 收竿渔获掷骰（大鱼/杂物/小鱼概率分档，见类注释）
	FLDFishingCatchResult RollCatch() const;
	// 占位网格兜底：未指定正式网格的组件挂引擎 Cube/Sphere
	void EnsurePlaceholderMeshes();
	// 按状态刷浮标颜色/缩放（正式浮标只缩放不染色）
	void RefreshVisual();
	// 占位色写入（动态材质实例同名参数全写，与 LDCropPlot 同口径）
	void ApplyPlaceholderTint(UMaterialInstanceDynamic*& Mid,
		UStaticMeshComponent* Mesh, const FLinearColor& Color);

	ELDFishingState State = ELDFishingState::Idle;
	// 当前垂钓者（弱引用，垂钓者被销毁后咬钩时刻自动取消）
	TWeakObjectPtr<AActor> Fisher;
	// 浮标 BeginPlay 初始缩放（咬钩放大的基准，正式/占位共用）
	FVector BaseBuoyScale = FVector::OneVector;
	bool bPostPlaceholder = false;
	bool bBuoyPlaceholder = false;
	bool bLinePlaceholder = false;
	// 占位动态材质（仅占位网格创建；UPROPERTY 防 GC）
	UPROPERTY(Transient)
	UMaterialInstanceDynamic* PostTintMaterial = nullptr;
	UPROPERTY(Transient)
	UMaterialInstanceDynamic* BuoyTintMaterial = nullptr;
	UPROPERTY(Transient)
	UMaterialInstanceDynamic* LineTintMaterial = nullptr;

	FTimerHandle BiteTimer;
	FTimerHandle EscapeTimer;
};

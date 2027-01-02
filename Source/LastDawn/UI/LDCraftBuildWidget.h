#pragma once
#include "CoreMinimal.h"
#include "Blueprint/UserWidget.h"
#include "Systems/LDItemTypes.h"
#include "Systems/LDBuildingDemolishComponent.h" // FLDDemolishResult/Preview：UFUNCTION 参数须完整类型（UHT thunk），前置声明不够
#include "TimerManager.h"
#include "LDCraftBuildWidget.generated.h"

class UButton;
class UBorder;
class UScrollBox;
class UTextBlock;
class UVerticalBox;
class ALDPlayerCharacter;
class ULDCraftingComponent;
class ULDBuildingComponent;
class ULDBuildingDemolishComponent;
class ULDInventoryComponent;

DECLARE_DYNAMIC_MULTICAST_DELEGATE(FLDOnCraftBuildClosed);
DECLARE_DYNAMIC_MULTICAST_DELEGATE_OneParam(FLDOnCraftBuildPlacementChanged, bool, bPlacementMode);

// 制作/建造面板（C++ UMG，无 WBP 依赖，写法仿 ULDSettingsWidget）：
// 收纳盒「制作/建造」条目开关（非战斗功能进收纳盒，战斗按钮与中间正下方
// 物品栏布局不动）。HUD 懒创建复用，居中 1400×880（右缘不进右下战斗区、
// 下缘不压物品栏，见 LDTouchHUDWidget 落位）。
//
// 制作页：配方列表读 ULDCraftingComponent::GetAllRecipeIds/FindRecipe，
// 材料拥有/需要数读 ULDInventoryComponent::CountItem，可制作判定走
// CanCraft（材料不足/不在工作台旁/队列满等原因直接显示在行内）；
// 点行 EnqueueCraft 入队，失败 PlayUIError + 状态行显示原因，成功
// PlayUIConfirm。队列行显示制作中进度（OnCraftProgress 节流事件）与
// 排队数，可取消队尾（CancelCraft，未开始条目组件侧全额返还材料）。
// 背包/队列/完成事件驱动刷新，无 Tick 轮询（手机省电口径）。
//
// 建造页：构件列表读 ULDBuildingComponent::GetAllPieceIds/FindDef；
// 材料不足点行即 PlayUIError 不进放置模式；材料齐全点行进入放置模式——
// 面板收起、只留底部放置条（确认放置/旋转/取消，大触控目标），玩家可
// 继续摇杆移动+右半屏转视角对位，目标点 = 玩家前方 PlaceDistance 处
// （地面射线定高，结构件吸附/朝向量化由组件 SnapTransform 做）。
// 放置条 0.1s 定时器刷新 CanPlace 判定文字 + ghost 预览落点/绿红 +
// 附近构件行（查询不播音，见 LDAudioManager::PlayUIError 注释）；
// ghost 是组件单例复用 Actor（无碰撞无阴影），进放置 BeginGhostPreview、
// 退出/关面板 EndGhostPreview。点确认放置才 PlacePiece，失败
// PlayUIError 并留在放置模式，成功 PlayUIConfirm 并留在放置模式连续建，
// 点取消回建造页。放置条位于面板矩形底部（物品栏上方、战斗区左侧），
// 根控件 SelfHitTestInvisible，空白触摸穿透到摇杆/视角区；战斗按钮与
// 物品栏布局不动，放置条只在原宽度内加第二行、向上生长。
//
// 拆除/修理/升级在放置条第二行：目标 = 玩家 DemolishRepairRange 内
// 最近的已放置构件，行内显示档位/耐久/修理造价/升级造价/拆除返还
// （组件只读查询，与执行同公式）；修理/升级点按即执行（升级走
// ULDBuildingComponent::UpgradePiece，材料不足报错不扣，见
// Docs/BuildingUpgrade.md）。拆除两条路：短按连点两次确认（防误触，
// 目标变化自动解除待确认，原口径不变）；长按拆除钮（触屏/键鼠同
// OnPressed/OnReleased）走 ULDBuildingDemolishComponent 长按流程
// （BeginHoldById 锁定当前目标、按满 HoldDurationSeconds 自动拆、
// 返还补齐半价/满包暂存/坍塌预演都在组件侧），进度由放置条既有
// 0.1s 定时器刷按钮文案与目标行百分比，无新增 Tick/定时器。长按
// 中途松手即取消且短按点击照常生效；长按已执行/失败/目标变化被
// 取消时吞掉松手那一下 OnClicked，防误 arm 下一件。关面板/退出
// 放置/暂停时取消进行中的长按。失败 PlayUIError + 放置条闪显原因，
// 成功 PlayUIConfirm。
// PieceClass 未在构件表配置时组件兜底基类占位盒（不再只记数据）。
//
// 两种用法同设置面板：①纯 C++ CreateWidget 后挂 HUD Canvas，
// NativeConstruct 代码拼控件；②WBP 子类绑同名子控件换贴图字体。
// ⚠️ 未编译验证（本机无 UE 环境）。
UCLASS(Blueprintable)
class LASTDAWN_API ULDCraftBuildWidget : public UUserWidget
{
	GENERATED_BODY()
public:
	UPROPERTY(BlueprintAssignable, Category = "LastDawn|UI")
	FLDOnCraftBuildClosed OnClosed;

	UPROPERTY(BlueprintAssignable, Category = "LastDawn|UI")
	FLDOnCraftBuildPlacementChanged OnPlacementModeChanged;

	// 放置目标距玩家前方距离（cm，约一格多；结构件会被吸附到 300 网格）。
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "LastDawn|UI",
		meta = (ClampMin = "100", ClampMax = "800"))
	float PlaceDistance = 360.f;

	// 拆除/修理可选范围（cm，水平距离）：放置条第二行锁定此范围内
	// 离玩家最近的已放置构件。
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "LastDawn|UI",
		meta = (ClampMin = "200", ClampMax = "1500"))
	float DemolishRepairRange = 700.f;

	// 绑定玩家并接其制作/建造/背包组件委托；HUD 创建面板与 BindToPlayer
	// 时调用。重复绑定同一玩家无副作用（AddUniqueDynamic）。
	UFUNCTION(BlueprintCallable, Category = "LastDawn|UI")
	void BindToPlayer(ALDPlayerCharacter* InPlayer);

	// 按组件当前状态刷新两页列表文字/队列行（行控件只在配方/构件集合
	// 变化时重建，常规刷新只改文字与底色，点按回调里调用安全）。
	// HUD 每次打开面板时调用。
	UFUNCTION(BlueprintCallable, Category = "LastDawn|UI")
	void RefreshAll();

	UFUNCTION(BlueprintCallable, Category = "LastDawn|UI")
	void SetCraftTabActive(bool bCraftTab);

	UFUNCTION(BlueprintPure, Category = "LastDawn|UI")
	bool IsPlacementMode() const { return bPlacementMode; }

	// 退出放置模式回建造页（HUD 关闭面板时先调它清状态）。
	UFUNCTION(BlueprintCallable, Category = "LastDawn|UI")
	void CancelPlacement();

protected:
	virtual void NativeConstruct() override;
	virtual void NativeDestruct() override;

	// WBP 可选绑定（同名）。不绑则 C++ 兜底生成整块面板。
	UPROPERTY(meta = (BindWidgetOptional)) TObjectPtr<UBorder> PanelBorder;
	UPROPERTY(meta = (BindWidgetOptional)) TObjectPtr<UButton> BtnTabCraft;
	UPROPERTY(meta = (BindWidgetOptional)) TObjectPtr<UButton> BtnTabBuild;
	UPROPERTY(meta = (BindWidgetOptional)) TObjectPtr<UButton> BtnClose;
	UPROPERTY(meta = (BindWidgetOptional)) TObjectPtr<UScrollBox> CraftScroll;
	UPROPERTY(meta = (BindWidgetOptional)) TObjectPtr<UScrollBox> BuildScroll;
	UPROPERTY(meta = (BindWidgetOptional)) TObjectPtr<UTextBlock> QueueText;
	UPROPERTY(meta = (BindWidgetOptional)) TObjectPtr<UButton> BtnCancelQueueTail;
	UPROPERTY(meta = (BindWidgetOptional)) TObjectPtr<UTextBlock> StatusText;
	UPROPERTY(meta = (BindWidgetOptional)) TObjectPtr<UBorder> PlacementBar;
	UPROPERTY(meta = (BindWidgetOptional)) TObjectPtr<UTextBlock> PlacementLabel;
	UPROPERTY(meta = (BindWidgetOptional)) TObjectPtr<UButton> BtnPlaceConfirm;
	UPROPERTY(meta = (BindWidgetOptional)) TObjectPtr<UButton> BtnPlaceRotate;
	UPROPERTY(meta = (BindWidgetOptional)) TObjectPtr<UButton> BtnPlaceCancel;
	// 放置条第二行：附近构件信息 + 修理/拆除（WBP 换皮须同名绑定，
	// 缺任一则整面板走 C++ 兜底生成，与既有 all-or-nothing 口径一致）
	UPROPERTY(meta = (BindWidgetOptional)) TObjectPtr<UTextBlock> TargetLabel;
	UPROPERTY(meta = (BindWidgetOptional)) TObjectPtr<UButton> BtnRepair;
	UPROPERTY(meta = (BindWidgetOptional)) TObjectPtr<UButton> BtnUpgrade;
	UPROPERTY(meta = (BindWidgetOptional)) TObjectPtr<UButton> BtnDemolish;

private:
	void BuildFallbackIfNeeded();
	void ResolveComponents();
	void UnbindDelegates();
	void RebuildRowsIfNeeded();
	void RefreshCraftRows();
	void RefreshBuildRows();
	void RefreshQueueLine();
	void SetStatus(const FString& Text, bool bError);
	FString ItemDisplayName(FName ItemId) const;
	FString CostsText(const TArray<FLDItemAmount>& Costs) const;
	void EnterPlacement(FName PieceId);
	void ExitPlacement(bool bBackToBuildTab);
	void RefreshPlacementStatus();
	// 放置条第二行：锁定最近构件并刷新耐久/造价/返还文字与按钮底色；
	// 目标变化时解除拆除待确认。由放置定时器驱动，查询不播音。
	void RefreshTargetLine();
	FString AmountsText(const TArray<FLDItemAmount>& Amounts) const;
	// 放置模式内操作结果闪显（面板 StatusText 此时被收起看不见）：
	// 叠在放置标签首行显示约 2 秒，不打断对位判定文字。
	void FlashPlacementMessage(const FString& Text);
	// 取消进行中的长按拆除并复位按钮文案；bSuppressReleaseClick=true
	// 时吞掉松手触发的那一下 OnClicked（长按已执行/被目标变化打断
	// 时用，防误触两段确认的第一段）。无长按进行中则只按需置吞点击标。
	void CancelDemolishHold(bool bSuppressReleaseClick);
	// 拆除钮文案（长按进度/待确认/默认）。按钮内容非 TextBlock 的
	// WBP 换皮时静默跳过，进度仍在目标行百分比可见。
	void SetDemolishButtonText(const FString& Text);
	// 升级钮文案（升级/已加固/不可升级），同拆除钮口径静默跳过
	// 非 TextBlock 内容的 WBP 换皮。
	void SetUpgradeButtonText(const FString& Text);
	bool ComputePlacementTarget(FVector& OutLocation, FRotator& OutRotation) const;
	void PlayError();
	void PlayConfirm();
	void PlayClick();

	UFUNCTION() void HandleTabCraftClicked();
	UFUNCTION() void HandleTabBuildClicked();
	UFUNCTION() void HandleCloseClicked();
	UFUNCTION() void HandleCraftRowClicked();
	UFUNCTION() void HandleBuildRowClicked();
	UFUNCTION() void HandleCancelQueueTailClicked();
	UFUNCTION() void HandlePlaceConfirmClicked();
	UFUNCTION() void HandlePlaceRotateClicked();
	UFUNCTION() void HandlePlaceCancelClicked();
	UFUNCTION() void HandleRepairClicked();
	UFUNCTION() void HandleUpgradeClicked();
	UFUNCTION() void HandleDemolishClicked();
	// 拆除钮长按入口：按下起长按（短按松手取消、点击照常两段确认），
	// 松手/移出取消。触屏长按与键鼠长按同走 UButton 按压事件。
	UFUNCTION() void HandleDemolishPressed();
	UFUNCTION() void HandleDemolishReleased();
	// 按住滑出按钮：取消长按并吞点击（滑回松手不误 arm）
	UFUNCTION() void HandleDemolishUnhovered();
	// 长按拆除结果（组件定时器到点执行后广播）：成功确认音+返还/
	// 坍塌/满包暂存闪显，失败 PlayUIError+原因；两者都吞松手点击。
	UFUNCTION() void HandleDemolishHoldCompleted(const FLDDemolishResult& Result);
	UFUNCTION() void HandleDemolishHoldFailed(const FString& Reason);
	UFUNCTION() void HandleInventoryChanged();
	UFUNCTION() void HandleQueueChanged();
	// 进出工作台/篝火站半径：刷新行内「需在工作台旁」门槛提示
	UFUNCTION() void HandleNearbyStationsChanged();
	UFUNCTION() void HandleCraftProgress(FName RecipeId, float Fraction);
	UFUNCTION() void HandleCraftFinished(FName RecipeId, FLDItemAmount Output);
	UFUNCTION() void HandleBuildChanged(FGuid PieceId, bool bPlaced);

	TWeakObjectPtr<ALDPlayerCharacter> Player;
	TWeakObjectPtr<ULDCraftingComponent> Crafting;
	TWeakObjectPtr<ULDBuildingComponent> Building;
	TWeakObjectPtr<ULDBuildingDemolishComponent> Demolish;
	TWeakObjectPtr<ULDInventoryComponent> Inventory;

	// 行控件与对应 Id 同序；标签单独持有以便只刷文字不重建。
	UPROPERTY() TArray<TObjectPtr<UButton>> CraftRowButtons;
	UPROPERTY() TArray<TObjectPtr<UTextBlock>> CraftRowLabels;
	UPROPERTY() TArray<TObjectPtr<UButton>> BuildRowButtons;
	UPROPERTY() TArray<TObjectPtr<UTextBlock>> BuildRowLabels;
	UPROPERTY() TObjectPtr<UVerticalBox> CraftRowsBox;
	UPROPERTY() TObjectPtr<UVerticalBox> BuildRowsBox;
	TArray<FName> CraftRowIds;
	TArray<FName> BuildRowIds;

	bool bCraftTabActive = true;
	bool bPlacementMode = false;
	FName PlacementPieceId = NAME_None;
	float PlacementYawOffset = 0.f;
	FTimerHandle PlacementStatusTimer;
	// 拆除/修理当前锁定构件（RefreshTargetLine 维护，无目标=无效 Guid）
	FGuid TargetPieceId;
	// 拆除两段确认：首次点按记下待确认构件，再点同一构件才真拆
	FGuid DemolishArmedPieceId;
	// 长按拆除进行中锁定的构件（无效=无长按；与组件 IsHolding 同步，
	// 目标行刷新据此显示进度、目标变化据此取消）
	FGuid DemolishHoldPieceId;
	// 长按预演连锁坍塌件数（目标行警告文案用，BeginHoldById 时记下）
	int32 DemolishHoldCollapseCount = 0;
	// 长按预演返还文案（组件口径：半价补齐，与短按旧公式可能不同，
	// 长按中目标行显示这份，防「显示返 0、实际返材料」对不上）
	FString DemolishHoldRefundText;
	// 拆除钮按下时刻（世界秒，0=未按下）与长按起手失败原因：
	// 起手失败不立刻报错（短按还要走两段确认），按住超过长按判定
	// 时长松手才 PlayUIError + 原因，短按照常点击。
	double DemolishPressStartSeconds = 0.0;
	FString DemolishHoldFailReason;
	// 吞掉下一下拆除 OnClicked（长按已执行/失败/被打断后松手触发）
	bool bSuppressNextDemolishClick = false;
	FString PlacementFlashText;
	double PlacementFlashUntilSeconds = 0.0;
};

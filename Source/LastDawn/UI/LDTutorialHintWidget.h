#pragma once
#include "CoreMinimal.h"
#include "Blueprint/UserWidget.h"
#include "UI/LDUICommon.h"
#include "TimerManager.h"
#include "LDTutorialHintWidget.generated.h"

class UBorder;
class UButton;
class UTextBlock;
class ALDPlayerCharacter;
class ALDWeaponBase;
class ULDCombatComponent;
class ULDInventoryComponent;
class ALDCampfire;

// 新手引导步骤（首次游玩分步提示，末世生存上手顺序）：
// 移动 -> 视角 -> 采集 -> 物品栏 -> 攻击 -> 回营地篝火。
// 只覆盖现有已接线系统，不教不存在的功能。
UENUM(BlueprintType)
enum class ELDTutorialStep : uint8
{
	Move,         // 左摇杆移动（累计位移判定）
	Look,         // 右半屏滑视角（累计转角判定）
	Gather,       // 交互采集入包（背包 OnItemAdded 事件）
	Hotbar,       // 点选下方物品栏另一格（HUD/背包选中事件）
	Attack,       // 攻击钮/键鼠挥击（战斗组件出手事件 + HUD 转发）
	ReturnToCamp, // 回营地篝火旁（距篝火 WarmRadius 内判定）
	Done
};

// 新手引导提示条（纯 C++ UMG，由 ULDTouchHUDWidget 创建并落位）。
//
// 位置与遮挡（HUD 负责落位，规格见 UI/README.md）：屏幕上方中部
// 小条，锚顶中、天数文本正下方（标准档 1080x84，落点约
// (846,84)，下缘 168）。不压左上生存条、右上小地图/任务追踪、
// 左中收纳盒、底中物品栏与右下战斗常驻区，横屏全屏下中心画面
// 全让出。默认均衡档直接可见（无贴图 C++ 兜底，灰黄低饱和末世
// 配色沿 LDUICommon.h）。
//
// 触摸：根控件 SelfHitTestInvisible，提示条本身不吃触摸、空白与
// 文字处触摸穿透到视角区；唯一可点的是条内右侧「跳过」小钮
// （仅引导期间存在，完成/跳过即整条 Collapsed，不新增常驻按钮，
// 也不占用收纳盒条目）。跳过与完成同样持久化，不再弹。
//
// 推进信号（能接事件接事件，接不到的低频检查）：
// - 采集：ULDInventoryComponent::OnItemAdded（采集/制作入包都走
//   AddItem->NotifyChanged 广播；旧 AddResource 转发 GrantItems
//   同样广播）。任务组件 OnQuestUpdated 只给 QuestId、接取任务也
//   广播，语义太泛不作引导信号，故不用。
// - 物品栏：HUD 点选转发 NotifyHotbarSelected + 背包
//   OnHotbarChanged（键鼠切格走后者）；点已选中格不广播，文案
//   明确写「另一格」。
// - 攻击：订阅战斗组件 OnAttackPerformed（持械成功挥击/开火才
//   广播，空手挥击广播 Weapon=nullptr；触屏按钮与键鼠/手柄同走
//   ALDPlayerCharacter::Attack，持械与空手都推进）；HUD 攻击钮
//   按下转发 NotifyAttackPressed 保留作兜底。两路都只置标记，
//   重复到达无副作用。
// - 移动/视角/回篝火：无现成事件，用 2Hz 定时器检查（累计位移
//   >=600cm / 累计转角 >=60 度 / 距最近篝火 <= 其 WarmRadius，
//   无篝火 Actor 时退回原点 700cm——营地篝火在原点，见
//   LDGameMode 注释）。定时器仅引导未完成期间运行，完成/跳过/
//   销毁即清；无 Tick 常驻。事件到达也走同一 TryAdvance，
//   每步最短停留 MinStepDisplaySeconds 防预置标记闪步。
//
// 持久化（选 LDSettings/GameUserSettings.ini，与画质档、操作
// 设置同文件同 [LastDawn] 节，键 TutorialCompleted）：完成/跳过
// 写 true 并 Flush，重启保留。读档不重弹：标记为 true 且自动槽/
// 0 号槽任一存档存在（与 LDGameFlowWidget 的 HasSave 同口径）
// 即整条隐藏、不起定时器。新游戏重置：新游戏删自动槽+0 号槽后
// 重开关卡，HUD 重建时标记为 true 但无存档 -> 判定为新开局，
// 清标记并重跑引导（手动槽 1/2 不影响判定）。已知边角：完成
// 引导后在任何存档写入前杀进程，重启会重跑一次引导（自动存档
// 标脏 5 秒后落盘，窗口很小）。RestartTutorial() 已接设置面板
// 「重看新手引导」按钮（设置面板广播请求、HUD 转发本函数并关
// 面板），不新增常驻按钮。
//
// 暂停/主菜单/死亡期间由 HUD 轮询调 SetSuspended 隐藏提示条
// （流程层打开即挂起），恢复后同一步继续，不丢进度。
//
// WBP 子类可选绑定同名控件：HintBorder(Border)/HintText(TextBlock)/
// BtnSkipTutorial(Button)。不绑则 C++ 兜底生成。
// ⚠️ 未编译验证（本机无 UE 环境），真机未验。
UCLASS(Blueprintable)
class LASTDAWN_API ULDTutorialHintWidget : public UUserWidget
{
	GENERATED_BODY()
public:
	// HUD 落位尺寸（设计单位）：上方中部小条，不进 LDUILayout
	// 规格表的原因是本批只改接线文件，尺寸收在本控件头文件。
	static constexpr float HintWidth = 1080.f;
	static constexpr float HintHeight = 84.f;
	// 天数文本（顶中，高 44）下方间隙，HUD 落位用。
	static constexpr float GapBelowDayText = 12.f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "LastDawn|UI",
		meta = (ClampMin = "0.0"))
	float MoveDistanceRequired = 600.f; // cm，约走 6 米

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "LastDawn|UI",
		meta = (ClampMin = "0.0"))
	float LookYawRequired = 60.f; // 度，累计绝对转角

	// 无篝火 Actor 时的回营判定半径（cm，营地篝火在原点）；
	// 有篝火时用其 WarmRadius（默认 700）与 300 取大。
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "LastDawn|UI",
		meta = (ClampMin = "0.0"))
	float FallbackCampRadius = 700.f;

	// 移动/视角/回篝火低频检查间隔（秒），仅引导期运行。
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "LastDawn|UI",
		meta = (ClampMin = "0.1"))
	float CheckIntervalSeconds = 0.5f; // 2Hz

	// 每步最短停留（秒）：事件标记预置时也不闪步，文案看得清。
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "LastDawn|UI",
		meta = (ClampMin = "0.0"))
	float MinStepDisplaySeconds = 1.2f;

	// 全部完成后的「引导完成」停留秒数；0=直接隐藏。
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "LastDawn|UI",
		meta = (ClampMin = "0.0"))
	float DoneDisplaySeconds = 2.5f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "LastDawn|UI")
	float HintFontSize = 34.f;

	// 绑定玩家并做本会话判定（HUD BindToPlayer 转发）：已完成且
	// 有存档则隐藏不起定时器；未完成或新开局（无存档）则开引导。
	// 重复调用只更新玩家/背包绑定，不重启已判定会话。
	UFUNCTION(BlueprintCallable, Category = "LastDawn|UI")
	void BindToPlayer(ALDPlayerCharacter* InPlayer);

	// HUD 物品栏点选转发（触屏点选不经背包组件时的真实事件）。
	UFUNCTION(BlueprintCallable, Category = "LastDawn|UI")
	void NotifyHotbarSelected();

	// HUD 攻击钮按下转发（兜底；持械/空手另有战斗组件事件，
	// 重复到达只置同一标记、无副作用）。
	UFUNCTION(BlueprintCallable, Category = "LastDawn|UI")
	void NotifyAttackPressed();

	// 跳过引导：与完成同样持久化，整条隐藏、停定时器。
	UFUNCTION(BlueprintCallable, Category = "LastDawn|UI")
	void SkipTutorial();

	// 清持久化标记并从第一步重跑（设置面板「重看新手引导」经
	// HUD 转发调用；引导进行中点按同样从第一步重跑）。
	UFUNCTION(BlueprintCallable, Category = "LastDawn|UI")
	void RestartTutorial();

	// 主菜单/暂停/死亡流程层打开时挂起隐藏，关闭后同一步恢复。
	// HUD 在既有 10Hz 脏轮询里转发 IsGameFlowOpen，不新增 Tick。
	UFUNCTION(BlueprintCallable, Category = "LastDawn|UI")
	void SetSuspended(bool bInSuspended);

	UFUNCTION(BlueprintPure, Category = "LastDawn|UI")
	bool IsTutorialActive() const { return bActive; }

	UFUNCTION(BlueprintPure, Category = "LastDawn|UI")
	ELDTutorialStep GetCurrentStep() const { return CurrentStep; }

	// 持久化标记读值（GameUserSettings.ini [LastDawn] 节）。
	static bool IsPersistedCompleted();

protected:
	virtual void NativeConstruct() override;
	virtual void NativeDestruct() override;

	UPROPERTY(meta = (BindWidgetOptional)) TObjectPtr<UBorder> HintBorder;
	UPROPERTY(meta = (BindWidgetOptional)) TObjectPtr<UTextBlock> HintText;
	UPROPERTY(meta = (BindWidgetOptional)) TObjectPtr<UButton> BtnSkipTutorial;

private:
	void BuildFallbackIfNeeded();
	void StartTutorial();
	void FinishTutorial(bool bSkipped);
	void TryAdvance();
	bool IsCurrentStepSatisfied();
	bool IsNearCampfire();
	ALDCampfire* FindCampfire();
	void UpdateHintText();
	void ApplyVisibility();
	void EnsureCheckTimer();
	void ClearTimers();
	void BindInventory(ULDInventoryComponent* InInventory);
	void UnbindInventory();
	void BindCombat(ULDCombatComponent* InCombat);
	void UnbindCombat();
	static void PersistCompleted(bool bCompleted);
	static bool HasAnySave();

	UFUNCTION() void HandleItemAdded(FName ItemId, int32 Delta);
	UFUNCTION() void HandleHotbarChanged(int32 SelectedIndex);
	UFUNCTION() void HandleAttackPerformed(ALDWeaponBase* Weapon);
	UFUNCTION() void HandleSkipClicked();
	UFUNCTION() void HandleCheckTimer();
	UFUNCTION() void HandleDoneExpired();

	TWeakObjectPtr<ALDPlayerCharacter> Player;
	TWeakObjectPtr<ULDInventoryComponent> BoundInventory;
	TWeakObjectPtr<ULDCombatComponent> BoundCombat;
	TWeakObjectPtr<ALDCampfire> Campfire;

	ELDTutorialStep CurrentStep = ELDTutorialStep::Move;
	bool bActive = false;          // 引导进行中（含完成文案停留期为 false）
	bool bShowingDone = false;     // 「引导完成」短暂显示中
	bool bSuspended = true;        // 默认挂起，等 HUD 首次轮询放行（启动主菜单期不露）
	bool bSessionDecided = false;  // 本 HUD 会话已判定开/不开引导
	double StepStartTime = 0.0;    // 世界时间，暂停期不消耗最短停留

	// 事件标记：绑定后发生过即记，轮到对应步时直接满足
	// （最短停留仍生效，不闪步）。
	bool bItemAdded = false;
	bool bHotbarSelected = false;
	bool bAttackPressed = false;

	// 2Hz 采样累计（仅当前步为移动/视角时累加，基线每拍更新）
	bool bHasLastPose = false;
	FVector LastPlayerLocation = FVector::ZeroVector;
	float LastYaw = 0.f;
	float AccumulatedMove = 0.f;
	float AccumulatedYaw = 0.f;

	FTimerHandle CheckTimer;
	FTimerHandle DoneTimer;
};

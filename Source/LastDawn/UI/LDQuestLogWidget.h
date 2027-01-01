#pragma once
#include "CoreMinimal.h"
#include "Blueprint/UserWidget.h"
#include "Systems/LDSystemSaveData.h" // ELDDawnDayPhase（曙光一日阶段委托参数）
#include "LDQuestLogWidget.generated.h"

class UBorder;
class UButton;
class UScrollBox;
class UTextBlock;
class ALDPlayerCharacter;
class ULDQuestComponent;

DECLARE_DYNAMIC_MULTICAST_DELEGATE(FLDOnQuestLogClosed);

// 任务面板（C++ UMG，无 WBP 依赖，写法仿 ULDBackpackWidget）：
// 收纳盒「任务」条目开关。此前该条目只广播 OnDrawerEntryClicked、
// 无任何监听方，点击等于死按钮；本面板补上真实界面，HUD 内懒创建
// 复用、居中 1400×880（与背包/制作面板同规格，不压右下战斗区、
// 不压中间正下方物品栏），六面板互斥由 HUD 管。打开不暂停游戏
// （根 SelfHitTestInvisible，空白触摸穿透到摇杆/视角，面板内
// 滚动列表与关闭按钮可点；战斗按钮常驻不动）。
//
// 数据全部来自玩家 ULDQuestComponent（ALDPlayerCharacter::Quest），
// 本面板不存任务状态、不改任务：
// - 分组：主线（FLDQuestDef::Type==Main）/ NPC 委托
//   （NpcChainId 非空）/ 营地/每日委托（其余 Commission/Daily，
//   含黎明刷新的 3 条每日委托 DailyCommission_1~3）。
// - 非 NPC 链委托行带操作按钮：Available 显示「接取」、
//   ReadyToTurnIn 显示「交付」（走 AcceptQuest/TurnInQuest，
//   上交类交付时扣 TurnInCosts，扣不齐报错音停在可交付）；
//   主线自动接取、NPC 链走 NPC 交互，均不带按钮。
// - 每条：标题、状态（进行中/可交付/已完成/可接取/已失败，
//   ELDQuestStatus）、各目标 Description + 当前/所需计数
//   （FLDQuestState::Objectives 与 Def Objectives 同序对齐）、
//   奖励摘要（物品名查 LDItems::FindDef，查不到显示 ItemId）。
// - 只显示 Active/ReadyToTurnIn/Completed/Available/Failed；
//   Locked 的 NPC 委托后续环与营地委托不显示（不剧透链内容），
//   Locked 主线只显示下一章一条剪影式提示（不露标题/目标）。
// - 顶部「曙光一日」当前阶段与进度（GetDawnDay 按值快照）。
// 事件驱动：绑 OnQuestUpdated/OnQuestCompleted/
// OnDawnDayPhaseChanged/OnDawnDayProgressChanged 刷新，无 Tick、
// 无轮询（手机省电口径）；NativeDestruct 解绑。读档 ImportState
// 不广播，HUD 每次打开调 RefreshAll 覆盖。
//
// 两种用法同其他面板：①纯 C++ CreateWidget 后挂 HUD Canvas，
// NativeConstruct 代码拼控件；②WBP 子类绑同名子控件换贴图字体
// （任务行仍由 C++ 生成进 QuestScroll）。
// ⚠️ 未编译验证（本机无 UE 环境）。
UCLASS(Blueprintable)
class LASTDAWN_API ULDQuestLogWidget : public UUserWidget
{
	GENERATED_BODY()
public:
	UPROPERTY(BlueprintAssignable, Category = "LastDawn|UI")
	FLDOnQuestLogClosed OnClosed;

	// 绑定玩家并接其任务组件委托；HUD 创建面板与 BindToPlayer 时调用。
	// 重复绑定同一玩家无副作用（AddUniqueDynamic）。
	UFUNCTION(BlueprintCallable, Category = "LastDawn|UI")
	void BindToPlayer(ALDPlayerCharacter* InPlayer);

	// 按任务组件当前状态重建分组列表与曙光一日行。HUD 每次打开时调用。
	UFUNCTION(BlueprintCallable, Category = "LastDawn|UI")
	void RefreshAll();

protected:
	virtual void NativeConstruct() override;
	virtual void NativeDestruct() override;

	// WBP 可选绑定（同名，缺任一则整面板走 C++ 兜底生成，
	// 与背包面板 all-or-nothing 口径一致）。
	UPROPERTY(meta = (BindWidgetOptional)) TObjectPtr<UBorder> PanelBorder;
	UPROPERTY(meta = (BindWidgetOptional)) TObjectPtr<UTextBlock> DawnDayText;
	UPROPERTY(meta = (BindWidgetOptional)) TObjectPtr<UButton> BtnClose;
	UPROPERTY(meta = (BindWidgetOptional)) TObjectPtr<UScrollBox> QuestScroll;

private:
	void BuildFallbackIfNeeded();
	void ResolveComponents();
	void UnbindDelegates();
	void PlayError();
	void PlayClick();

	UFUNCTION() void HandleCloseClicked();
	// 行操作按钮（接取/交付）共用回调：UButton::OnClicked 无参数，
	// 按 IsPressed 回查 RowActionButtons 下标（仿收纳盒条目口径）
	UFUNCTION() void HandleQuestActionClicked();
	UFUNCTION() void HandleQuestUpdated(FName QuestId);
	UFUNCTION() void HandleQuestCompleted(FName QuestId);
	UFUNCTION() void HandleDawnDayPhaseChanged(ELDDawnDayPhase Phase);
	UFUNCTION() void HandleDawnDayProgressChanged(ELDDawnDayPhase Phase,
		int32 Current, int32 Target);

	TWeakObjectPtr<ALDPlayerCharacter> Player;
	TWeakObjectPtr<ULDQuestComponent> Quest;
	// 本次 RefreshAll 生成的行操作按钮与对应 QuestId（同序对齐，
	// RefreshAll 重建时清空；按钮随行控件销毁，UPROPERTY 防 GC）
	UPROPERTY() TArray<TObjectPtr<UButton>> RowActionButtons;
	TArray<FName> RowActionQuestIds;
};

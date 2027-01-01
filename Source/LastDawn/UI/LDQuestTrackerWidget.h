#pragma once
#include "CoreMinimal.h"
#include "Blueprint/UserWidget.h"
#include "UI/LDUICommon.h"
#include "Systems/LDSystemSaveData.h" // ELDDawnDayPhase（曙光一日阶段）
#include "TimerManager.h"
#include "LDQuestTrackerWidget.generated.h"

class UBorder;
class UTextBlock;
class ULDQuestComponent;

// 任务追踪 HUD（默认均衡档打开就能看到当前任务目标，补此前
// 「有 LDQuestComponent 无追踪 UI」的缺口）。
//
// 显示逻辑：
// - 从 ULDQuestComponent 的任务状态里挑一个追踪对象：主线优先于
//   委托、委托优先于每日；同类按接取顺序（GetQuestStates 顺序）。
//   Active 与 ReadyToTurnIn 都算进行中，Active 优先于同类待交付。
// - 「曙光一日」作为每日层纳入：无任何进行中任务（含每日类
//   任务）时显示它，不抢主线/委托/每日任务的位置。数据只读
//   ULDQuestComponent::GetDawnDay()（FLDDawnDayState 按值快照）。
//   四阶段顺序目标（采集→制作→清剿→回营）只显示当前阶段这
//   第一个未完成目标：第一行【每日】曙光一日（第 N 天），
//   第二行阶段目标 + 进度 x/y + 阶段 n/4（回营阶段无计数，
//   显示「回营结算 · 阶段 4/4」）。NotStarted/Settled 不显示。
// - 第一行【主线/委托/每日】+ 任务名；第二行当前第一个未完成
//   目标的描述 + 进度 x/y（与任务组件「只推进第一个未完成目标」
//   的顺序目标口径一致，不会显示还没轮到的目标误导玩家）。
//   ReadyToTurnIn 显示「目标已完成，等待交付」。
// - 任务完成时先短暂显示「任务完成：<任务名>」
//   （CompletionToastSeconds，默认 3 秒），到时切到下一个追踪
//   任务；提示期间的进度更新不打断提示，到时统一刷新。曙光
//   一日结算（OnDawnDaySettled）同走这套提示：显示
//   「第 N 天曙光一日完成 · 评分 S」3 秒后切回追踪对象/隐藏。
// - 无进行中任务且曙光一日未开启/已结算时整控件 Collapsed，
//   不占屏、不留空框。
//
// 刷新模型（手机口径，取舍说明）：纯事件驱动、无常驻 Tick、
// 无轮询定时器。任务状态的全部变化路径（接取/目标推进/自动
// 完成/交付/自动接下一段主线）都广播 OnQuestUpdated /
// OnQuestCompleted；曙光一日的开启/阶段切换/结算广播
// OnDawnDayPhaseChanged / OnDawnDaySettled，阶段内进度增量
// （Gathered/Crafted/Killed +n）广播 OnDawnDayProgressChanged，
// 每日层 x/y 逐次实时刷新。本控件绑这五个委托 + 完成提示的
// 一次性定时器，静止时零开销。唯一不广播的路径是读档
// ImportState：
// 绑定时（BindToQuestComponent）立即 Refresh 一次覆盖「先读档
// 后绑 HUD」；若读档发生在绑定之后，游戏侧调 Refresh()
// （HUD 转发 RefreshQuestTracker）即可，故不为此加低频轮询。
// 文本脏比较：内容没变不 SetText、不 Invalidate。
//
// 位置（LDUILayout 规格，HUD 负责落位）：右上小地图正下方，
// 锚右上 align(1,0)，尺寸 520×148（紧凑档 440×132）。
// 避开左上生存条、顶中天数、左中收纳盒、底中物品栏与右下
// 战斗簇（下缘远在战斗簇上缘之上）；根控件 HitTestInvisible，
// 纯展示不挡右半屏视角滑动与战斗按钮。不弹窗、无锁帧提示。
//
// WBP 子类可选绑定同名控件：TrackerBorder(Border)/
// TitleText(TextBlock)/ObjectiveText(TextBlock)。不绑则 C++
// 兜底生成半透明炭黑褐面板 + 两行纸黄字（末世配色见
// LDUICommon.h），脏污纸质贴图在 WBP 里换 Brush。
// ⚠️ 未编译验证（本机无 UE 环境）。
UCLASS(Blueprintable)
class LASTDAWN_API ULDQuestTrackerWidget : public UUserWidget
{
	GENERATED_BODY()
public:
	// 完成提示停留秒数，到时切下一个任务；0=不提示直接切换。
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "LastDawn|UI",
		meta = (ClampMin = "0.0"))
	float CompletionToastSeconds = 3.0f;

	// C++ 兜底文本字号（设计单位，2772×1280 下约 34/30px）；
	// WBP 绑定文本时以设计器字号为准，不覆盖。
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "LastDawn|UI")
	float TitleFontSize = 34.f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "LastDawn|UI")
	float ObjectiveFontSize = 30.f;

	// 绑定任务组件（HUD 在 BindToPlayer 时转发主角 Quest 组件）。
	// 换绑先解旧委托；传 nullptr 解绑并隐藏。绑定后立即刷新一次，
	// 覆盖读档 ImportState 不广播的情形。
	UFUNCTION(BlueprintCallable, Category = "LastDawn|UI")
	void BindToQuestComponent(ULDQuestComponent* InQuest);

	// 显式刷新（读档在绑定之后完成等无广播路径由游戏侧调用）。
	// 完成提示显示期间调用只登记待刷新，不打断提示。
	UFUNCTION(BlueprintCallable, Category = "LastDawn|UI")
	void Refresh();

	// 当前追踪的任务 Id（无任务/显示曙光一日/曙光一日结算提示
	// 期间为 NAME_None；任务完成提示期间为提示对应任务），
	// 验收/调试用。
	UFUNCTION(BlueprintPure, Category = "LastDawn|UI")
	FName GetTrackedQuestId() const { return TrackedQuestId; }

	// 当前是否在显示曙光一日（每日层追踪或其结算提示期间）。
	UFUNCTION(BlueprintPure, Category = "LastDawn|UI")
	bool IsShowingDawnDay() const { return bShowingDawnDay; }

	UFUNCTION(BlueprintPure, Category = "LastDawn|UI")
	bool IsShowingCompletionToast() const { return bToastActive; }

protected:
	virtual void NativeConstruct() override;
	virtual void NativeDestruct() override;

	UPROPERTY(meta = (BindWidgetOptional)) TObjectPtr<UBorder> TrackerBorder;
	UPROPERTY(meta = (BindWidgetOptional)) TObjectPtr<UTextBlock> TitleText;
	UPROPERTY(meta = (BindWidgetOptional)) TObjectPtr<UTextBlock> ObjectiveText;

private:
	void BuildFallbackIfNeeded();
	void UnbindQuest();
	// 按当前任务状态重算显示（Refresh 的实际执行体，提示期间不调）。
	void RefreshNow();
	// 脏比较后落文本与显隐；bShow=false 时整控件 Collapsed。
	void ApplyDisplay(const FText& InTitle, const FText& InObjective, bool bShow);

	// 完成提示共用入口（任务完成/曙光一日结算）：显示 ToastTitle
	// CompletionToastSeconds 秒后 RefreshNow 切下一个；连环完成
	// 时重设定时器，以最后一个为准。调用方保证秒数 > 0。
	void ShowCompletionToast(const FText& ToastTitle, FName ToastQuestId,
		bool bIsDawnDay);

	UFUNCTION() void HandleQuestUpdated(FName QuestId);
	UFUNCTION() void HandleQuestCompleted(FName QuestId);
	UFUNCTION() void HandleDawnDayPhaseChanged(ELDDawnDayPhase Phase);
	UFUNCTION() void HandleDawnDayProgressChanged(ELDDawnDayPhase Phase,
		int32 Current, int32 Target);
	UFUNCTION() void HandleDawnDaySettled(int32 DayCount, int32 Score);
	UFUNCTION() void HandleToastExpired();

	TWeakObjectPtr<ULDQuestComponent> Quest;
	FName TrackedQuestId = NAME_None;
	bool bShowingDawnDay = false;
	bool bToastActive = false;
	FTimerHandle ToastTimer;

	// 脏比较缓存：与上次落到文本控件的内容全等则不重绘。
	FText CachedTitle;
	FText CachedObjective;
	bool bCachedShown = false;
};

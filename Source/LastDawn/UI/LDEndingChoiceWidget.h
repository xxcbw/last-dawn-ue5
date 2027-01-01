#pragma once
#include "CoreMinimal.h"
#include "Blueprint/UserWidget.h"
#include "Systems/LDStoryComponent.h"
#include "UI/LDEndingCutsceneWidget.h"
#include "UI/LDUICommon.h"
#include "LDEndingChoiceWidget.generated.h"

class UButton;
class UBorder;
class UTextBlock;

DECLARE_DYNAMIC_MULTICAST_DELEGATE_OneParam(FLDOnEndingChoiceMade, ELDMotherChoice, Choice);
DECLARE_DYNAMIC_MULTICAST_DELEGATE(FLDOnEndingResultConfirmed);

// 终局抉择面板（Story.md §3.2 mother_choice / §3.3，CH6 尘幕之心）：
// 三选一——摧毁母体 / 封印母体 / 放弃营地撤离。文案只交代抉择本身，
// 不剧透结局条件（不提抗体样本/列车/防御/人口等判定门槛）。
// 点击后：调所绑 ULDStoryComponent::SetMotherChoice 写 mother_choice，
// 广播 OnChoiceMade，并自动 Hide；终局流程监听 OnChoiceMade 后调
// ULDStoryComponent::ResolveFinaleEnding(bCampfireFell) 判定结局。
// 抉择不可逆：选过后再次点击忽略（读档回 CH6 前重试时调 ResetChoice，
// 或重建控件）。未绑 StoryComponent 时仍广播 OnChoiceMade，游戏侧可
// 自行写计数器，但推荐 Show 前先 BindStoryComponent。
// 无 Tick；默认隐藏（NativeConstruct 后 Collapsed），终局触发点调 Show。
// 配色沿 UI/LDUICommon.h（炭黑面板 + 锈边 + 纸黄字，低饱和末世感）。
//
// WBP 可选绑定：PanelBorder(Border)/DestroyButton(Button)/
// SealButton(Button)/LeaveButton(Button)。三按钮未全绑则 C++ 兜底
// 自建居中面板（标题 + 一句交代 + 三按钮含说明小字）。
// ⚠️ 未编译验证（本机无 UE 环境）。
UCLASS(Blueprintable)
class LASTDAWN_API ULDEndingChoiceWidget : public UUserWidget
{
	GENERATED_BODY()
public:
	UPROPERTY(BlueprintAssignable, Category = "LastDawn|UI")
	FLDOnEndingChoiceMade OnChoiceMade;

	// 结局结算页「继续」点击广播：终局流程监听后移除本控件。
	UPROPERTY(BlueprintAssignable, Category = "LastDawn|UI")
	FLDOnEndingResultConfirmed OnEndingResultConfirmed;

	// 绑定剧情组件（点击时写 mother_choice）；传 nullptr 解绑。
	UFUNCTION(BlueprintCallable, Category = "LastDawn|UI")
	void BindStoryComponent(ULDStoryComponent* InStoryComponent);

	UFUNCTION(BlueprintCallable, Category = "LastDawn|UI")
	void Show();

	UFUNCTION(BlueprintCallable, Category = "LastDawn|UI")
	void Hide();

	// 结局演出/结算闭环：判定完成后由终局流程调。先播轻量字幕过场
	// ULDEndingCutsceneWidget（全屏黑幕逐行字幕，可跳过；该控件只
	// 广播 OnCutsceneFinished，不反向引用本类，无循环依赖），播完/
	// 跳过后切原结算页：结局标题（取所绑 Story 的 FLDEndingDef.Title，
	// 无表/未绑时按 Id 兜底）+ 一句收束文案 + 「继续」按钮，点击
	// 广播 OnEndingResultConfirmed 并 Hide。过场起不来（暂停/死亡
	// 界面中、控件创建失败、bPlayCutsceneBeforeResult=false）时直接
	// 出结算页兜底，不卡流程。重复调用忽略（防重复弹结算/过场）。
	// 完整 3D 过场仍未做，蓝图可监听触发器的 OnFinaleEndingResolved 接。
	UFUNCTION(BlueprintCallable, Category = "LastDawn|UI")
	void ShowEndingResult(FName EndingId, ELDMotherChoice Choice);

	// 结算页前是否先播字幕过场（默认开；关掉则判定完直接结算页）
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "LastDawn|UI")
	bool bPlayCutsceneBeforeResult = true;

	// 可选的字幕过场蓝图（WBP 子类，父类 ULDEndingCutsceneWidget）；
	// 未设置用 C++ 类自带兜底布局。
	UPROPERTY(EditAnywhere, Category = "LastDawn|UI")
	TSubclassOf<ULDEndingCutsceneWidget> EndingCutsceneWidgetClass;

	UFUNCTION(BlueprintPure, Category = "LastDawn|UI")
	bool HasChosen() const { return bHasChosen; }

	// 允许重新抉择（读档重试用）；不清剧情计数器，如需清零游戏侧
	// 自行调 ULDStoryComponent::SetMotherChoice(ELDMotherChoice::None)。
	// 字幕过场播放中调会一并取消过场（不接结算页）。
	UFUNCTION(BlueprintCallable, Category = "LastDawn|UI")
	void ResetChoice();

protected:
	virtual void NativeConstruct() override;
	virtual void NativeDestruct() override;

	UPROPERTY(meta = (BindWidgetOptional)) TObjectPtr<UBorder> PanelBorder;
	UPROPERTY(meta = (BindWidgetOptional)) TObjectPtr<UButton> DestroyButton;
	UPROPERTY(meta = (BindWidgetOptional)) TObjectPtr<UButton> SealButton;
	UPROPERTY(meta = (BindWidgetOptional)) TObjectPtr<UButton> LeaveButton;

private:
	void BuildFallbackIfNeeded();
	void BuildResultPanelIfNeeded();
	void BindButtons();
	void Choose(ELDMotherChoice Choice);
	// 原结算页本体（ShowEndingResult 在过场后/兜底时调）
	void ShowEndingResultPanel(FName EndingId, ELDMotherChoice Choice);
	// 取消播放中的字幕过场并解绑（Hide/ResetChoice/析构共用）
	void CancelPendingCutscene();
	UFUNCTION() void HandleCutsceneFinished(FName EndingId,
		ELDMotherChoice Choice, bool bSkipped);
	UFUNCTION() void HandleDestroyClicked();
	UFUNCTION() void HandleSealClicked();
	UFUNCTION() void HandleLeaveClicked();
	UFUNCTION() void HandleResultConfirmClicked();

	UPROPERTY()
	TObjectPtr<ULDStoryComponent> BoundStoryComponent;

	// 结局结算页（ShowEndingResult 时懒建，不常驻抉择布局）
	UPROPERTY() TObjectPtr<UBorder> ResultBorder;
	UPROPERTY() TObjectPtr<UTextBlock> ResultTitleLabel;
	UPROPERTY() TObjectPtr<UTextBlock> ResultBodyLabel;
	UPROPERTY() TObjectPtr<UButton> ResultConfirmButton;

	// 播放中的字幕过场（ShowEndingResult 时创建，播完/取消即置空，
	// 不常驻）；过场期间本控件隐藏，播完切结算页再显示。
	UPROPERTY() TObjectPtr<ULDEndingCutsceneWidget> CutsceneWidget;

	bool bHasChosen = false;
	bool bResultShown = false;
	bool bIsShown = false; // Show 可在 NativeConstruct 前调，构造时不覆盖
	bool bButtonsBound = false;
};

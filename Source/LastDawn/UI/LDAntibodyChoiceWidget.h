#pragma once
#include "CoreMinimal.h"
#include "Blueprint/UserWidget.h"
#include "Systems/LDStoryComponent.h"
#include "UI/LDUICommon.h"
#include "LDAntibodyChoiceWidget.generated.h"

class UButton;
class UBorder;
class UTextBlock;

DECLARE_DYNAMIC_MULTICAST_DELEGATE_OneParam(FLDOnAntibodyChoiceMade, ELDAntibodyChoice, Choice);

// CH4 抗体抉择面板（Story.md §3.2 antibody_sample，静默医院地下冷库）：
// 二选一——带走完整抗体样本 / 销毁孢子原株。文案只交代抉择本身，
// 不剧透后果门槛（不提结局条件、不提血样补齐的后路）。
// 点击后：调所绑 ULDStoryComponent::SetAntibodyChoice 写 antibody_choice
// 并联动 antibody_sample，广播 OnChoiceMade，并自动 Hide；CH4 流程监听
// OnChoiceMade 后继续主线（冷库触发点摆面板/接续流程不在本控件内）。
// 抉择不可逆：选过后再次点击忽略；Bind/Show 时若剧情组件已有抉择
// （读档恢复）同步为已选，面板不再接受点击。读档回 CH4 前重试时调
// ResetChoice 并配合 ULDStoryComponent::ResetAntibodyChoice。
// 未绑 StoryComponent 时仍广播 OnChoiceMade，游戏侧可自行写计数器，
// 但推荐 Show 前先 BindStoryComponent（不可逆判定靠剧情组件兜底）。
// 无 Tick；默认隐藏（NativeConstruct 后 Collapsed），冷库触发点调 Show。
// 配色沿 UI/LDUICommon.h（炭黑面板 + 锈边 + 纸黄字，低饱和末世感）。
//
// WBP 可选绑定：PanelBorder(Border)/TakeSampleButton(Button)/
// DestroyStrainButton(Button)。两按钮未全绑则 C++ 兜底自建居中面板
// （标题 + 一句交代 + 两按钮含说明小字）。
// ⚠️ 未编译验证（本机无 UE 环境）。
UCLASS(Blueprintable)
class LASTDAWN_API ULDAntibodyChoiceWidget : public UUserWidget
{
	GENERATED_BODY()
public:
	UPROPERTY(BlueprintAssignable, Category = "LastDawn|UI")
	FLDOnAntibodyChoiceMade OnChoiceMade;

	// 绑定剧情组件（点击时写 antibody_choice/antibody_sample）；
	// 传 nullptr 解绑。绑定时若组件已有抉择，同步为已选状态。
	UFUNCTION(BlueprintCallable, Category = "LastDawn|UI")
	void BindStoryComponent(ULDStoryComponent* InStoryComponent);

	UFUNCTION(BlueprintCallable, Category = "LastDawn|UI")
	void Show();

	UFUNCTION(BlueprintCallable, Category = "LastDawn|UI")
	void Hide();

	UFUNCTION(BlueprintPure, Category = "LastDawn|UI")
	bool HasChosen() const { return bHasChosen; }

	// 允许重新抉择（读档重试用）；不清剧情计数器，如需清零游戏侧
	// 自行调 ULDStoryComponent::ResetAntibodyChoice。
	UFUNCTION(BlueprintCallable, Category = "LastDawn|UI")
	void ResetChoice() { bHasChosen = false; }

protected:
	virtual void NativeConstruct() override;

	UPROPERTY(meta = (BindWidgetOptional)) TObjectPtr<UBorder> PanelBorder;
	UPROPERTY(meta = (BindWidgetOptional)) TObjectPtr<UButton> TakeSampleButton;
	UPROPERTY(meta = (BindWidgetOptional)) TObjectPtr<UButton> DestroyStrainButton;

private:
	void BuildFallbackIfNeeded();
	void BindButtons();
	void SyncChosenFromStory();
	void Choose(ELDAntibodyChoice Choice);
	UFUNCTION() void HandleTakeSampleClicked();
	UFUNCTION() void HandleDestroyStrainClicked();

	UPROPERTY()
	TObjectPtr<ULDStoryComponent> BoundStoryComponent;

	bool bHasChosen = false;
	bool bIsShown = false; // Show 可在 NativeConstruct 前调，构造时不覆盖
	bool bButtonsBound = false;
};

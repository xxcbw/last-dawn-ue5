#pragma once
#include "CoreMinimal.h"
#include "Blueprint/UserWidget.h"
#include "TimerManager.h"
#include "LDSleepFadeWidget.generated.h"

class UBorder;
class UTextBlock;

// 全黑到达广播（无参数）：淡入完成、画面全黑那一刻广播且
// 只广播一次。主线在此执行睡眠结算（昼夜 SkipToDawn + 数值
// 结算），玩家看不见时间跳变；跳过/HideImmediately 提前结束
// 时也会先补发本广播再收尾，结算不会因跳过演出而丢失。
DECLARE_DYNAMIC_MULTICAST_DELEGATE(FLDOnSleepFadeBlackReached);
// 演出结束广播（无参数）：淡出完成（或淡出中再次跳过、
// HideImmediately 收尾）后广播且只广播一次；广播前控件已
// 隐藏并自移除，主线可在此恢复输入/释放控件引用。
DECLARE_DYNAMIC_MULTICAST_DELEGATE(FLDOnSleepFadeFinished);

// 睡眠黑屏淡入淡出演出（Docs/SleepSystem.md 演出层）：
// 黑幕淡入（默认 0.8s）→ 全黑停留显示克制文案（默认
// 「长夜过去了……」，不编剧情）→ 淡出（默认 1.2s）→
// 广播 OnFadeFinished 并自移除。纯演出，不含任何睡眠规则：
// 能不能睡、跳时与数值结算全在 ALDBedroll/主线接线处。
//
// 接线口径（已集成）：ALDBedroll::Interact 只做判定，判定
// 通过经 OnSleepFadeRequested 请求主角转发 TouchHUD 懒创建
// 本控件起播（AddToViewport ZOrder 40），全黑回调
// OnFadeBlackReached 时 HUD 调 Bedroll->OnSleepFadeBlackReached
// 执行原结算（SkipToDawn+恢复+成就+MarkDirty+OnSlept+消息），
// 玩家看不见时间跳变。无监听/PlaySleepFade 返回 false（已在
// 播放/暂停死亡界面中/控件树不可用）时床铺直接结算兜底，
// 不等委托。演出期间床铺防重复交互；暂停/死亡界面打开时
// HUD 先 HideImmediately 收幕（补发全黑结算）。
// - 不变量：PlaySleepFade 返回 true 后，OnFadeBlackReached
//   与 OnFadeFinished 各恰好广播一次（自然播完/跳过/
//   HideImmediately 三条路径都守；控件被外部直接销毁除外）。
//
// 跳过：播放中点击/触摸任意处或按任意键，加速到淡出
// （淡入/停留中跳过会先瞬时全黑并补发 OnFadeBlackReached
// 再淡出；淡出中再点一次直接结束）。
//
// 暂停/死亡：起播时游戏已暂停（暂停菜单/死亡界面均
// SetGamePaused(true)，与 LDEndingCutsceneWidget 同口径）
// 返回 false 不启动；播放中打开暂停/死亡界面时，世界定时
// 器冻结、黑幕会停在当前透明度，主线须调 HideImmediately
// 立即收掉黑幕（补发两委托后自移除），不让黑幕残留在
// 暂停/死亡界面之上。跳过在暂停中仍放行，防黑幕软锁。
//
// 手机架构：纯色块（UBorder 纯黑 Brush）+ 一行文本，无贴
// 图、无 Tick；仅播放的约 3.6s 内用 20Hz 定时器步进透明
// 度，播完/跳过/HideImmediately/析构即清表并自移除，不
// 常驻。全屏黑幕播放期 Visibility=Visible 拦截触摸（点击
// 只触发跳过），挡住下层战斗按钮/摇杆/视角区防误操作；
// 文案 HitTestInvisible 不吃触摸；淡出完成立即 Collapsed
// 并 RemoveFromParent，不留一帧拦截。建议主线 AddToViewport
// ZOrder 高于 HUD 战斗区与收纳盒（如 40）、低于或等于暂停/
// 死亡面板，并靠 HideImmediately 保证不盖流程层。横屏全屏
// 由工程配置保证，文案居中、宽度封顶防贴边。
//
// WBP 可选绑定：BlackBorder(Border)/CaptionText(TextBlock)。
// 未全绑则 C++ 兜底自建全屏黑幕布局（无 WBP 依赖）。
// ⚠️ 未编译验证（本机无 UE 环境），真机未验。
UCLASS(Blueprintable)
class LASTDAWN_API ULDSleepFadeWidget : public UUserWidget
{
	GENERATED_BODY()
public:
	UPROPERTY(BlueprintAssignable, Category = "LastDawn|UI")
	FLDOnSleepFadeBlackReached OnFadeBlackReached;
	UPROPERTY(BlueprintAssignable, Category = "LastDawn|UI")
	FLDOnSleepFadeFinished OnFadeFinished;

	// 开始播放：返回 true = 已起播（两委托各广播一次，见类
	// 注释不变量）；返回 false = 未播放（已在播放防重入/暂停
	// 死亡界面中/无世界/控件树不可用），调用方直接结算兜底。
	UFUNCTION(BlueprintCallable, Category = "LastDawn|UI")
	bool PlaySleepFade();

	// 跳过：淡入/停留中加速到淡出（先补发全黑广播保结算），
	// 淡出中直接结束；未播放时忽略。播放中暂停/死亡也放行。
	UFUNCTION(BlueprintCallable, Category = "LastDawn|UI")
	void SkipFade();

	// 立即收掉黑幕（暂停/死亡界面打开、读档重试时调）：清
	// 定时器、隐藏并自移除；若正在播放，先补发未发的
	// OnFadeBlackReached，再广播 OnFadeFinished（各一次）。
	// 未播放时只做隐藏/自移除，不广播。
	UFUNCTION(BlueprintCallable, Category = "LastDawn|UI")
	void HideImmediately();

	UFUNCTION(BlueprintPure, Category = "LastDawn|UI")
	bool IsPlaying() const { return bIsPlaying; }
	// 是否已到达全黑（结算时机已过）；主线调试/兜底判断用。
	UFUNCTION(BlueprintPure, Category = "LastDawn|UI")
	bool HasReachedBlack() const { return bBlackReached; }

	// 节奏（秒）：淡入 0.8 → 全黑停留 1.6（文案淡入淡出含
	// 在停留段内）→ 淡出 1.2，总计约 3.6s，可跳过。
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "LastDawn|UI",
		meta = (ClampMin = "0.05", ClampMax = "3.0"))
	float FadeInSeconds = 0.8f;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "LastDawn|UI",
		meta = (ClampMin = "0.0", ClampMax = "6.0"))
	float BlackHoldSeconds = 1.6f;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "LastDawn|UI",
		meta = (ClampMin = "0.05", ClampMax = "3.0"))
	float FadeOutSeconds = 1.2f;

	// 全黑停留文案：克制过渡句，不编剧情（见 Docs/SleepSystem.md）。
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "LastDawn|UI")
	FText Caption = FText::FromString(TEXT("长夜过去了……"));
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "LastDawn|UI",
		meta = (ClampMin = "12.0", ClampMax = "96.0"))
	float CaptionFontSize = 44.f;

protected:
	virtual void NativeConstruct() override;
	virtual void NativeDestruct() override;
	// 点击/触摸/任意键跳过（播放时本控件持键盘焦点）。
	virtual FReply NativeOnMouseButtonDown(const FGeometry& InGeometry,
		const FPointerEvent& InMouseEvent) override;
	virtual FReply NativeOnTouchStarted(const FGeometry& InGeometry,
		const FPointerEvent& InTouchEvent) override;
	virtual FReply NativeOnKeyDown(const FGeometry& InGeometry,
		const FKeyEvent& InKeyEvent) override;

	UPROPERTY(meta = (BindWidgetOptional)) TObjectPtr<UBorder> BlackBorder;
	UPROPERTY(meta = (BindWidgetOptional)) TObjectPtr<UTextBlock> CaptionText;

private:
	// 播放阶段（纯 C++，不反射）：淡入 → 全黑停留 → 淡出。
	enum class ELDSleepFadePhase : uint8
	{
		Idle,
		FadingIn,
		HoldingBlack,
		FadingOut
	};

	void BuildFallbackIfNeeded();
	void HandleStepTimer();
	// 进入全黑：置不透明、切停留段、广播 OnFadeBlackReached
	// （只一次；广播中主线同步结算，返回后继续停留计时）。
	void ReachBlack();
	// 进入淡出段（文案随黑幕一起淡出）。
	void BeginFadeOut();
	// 收尾：清定时器、隐藏、自移除、广播 OnFadeFinished。
	void FinishFade();
	// 按当前阶段/进度刷黑幕 Alpha 与文案透明度。
	void ApplyOpacity();
	void ClearStepTimer();

	ELDSleepFadePhase Phase = ELDSleepFadePhase::Idle;
	float PhaseElapsed = 0.f;
	// 淡出开始时文案透明度（跳过时文案可能还没淡满，淡出段
	// 按此值等比衰减，不跳变到全显）。
	float FadeOutCaptionStartOpacity = 1.f;
	bool bIsPlaying = false;
	bool bBlackReached = false;
	FTimerHandle StepTimer;
};

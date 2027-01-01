#pragma once
#include "CoreMinimal.h"
#include "Blueprint/UserWidget.h"
#include "Systems/LDStoryComponent.h"
#include "TimerManager.h"
#include "LDEndingCutsceneWidget.generated.h"

class UBorder;
class UButton;
class UTextBlock;

// 字幕过场播完/跳过广播：只回传判定结果，不引用结算页控件，
// 由调用方（ULDEndingChoiceWidget）监听后切现有结算页，避免循环依赖。
DECLARE_DYNAMIC_MULTICAST_DELEGATE_ThreeParams(FLDOnEndingCutsceneFinished,
	FName, EndingId, ELDMotherChoice, Choice, bool, bSkipped);

// 结局过场字幕序列（轻量版，替代「判定完直接结算页」）：
// 全屏黑幕 + 逐行字幕淡入/停留，按 EndingId（ENDING_A/B/C）与
// 抉择变体选文案。文案口径：逐行取自 Docs/Story.md §3.3 各结局
// 「演出」定稿（A 篝火熄灭/残塔沉雾/独自走向灰杉林/广播无人回答；
// B 封印/尘幕裂缝/曙光停一清晨/光没传出去也没熄；C 母体摧毁/
// 尘幕沉降/列车载抗体样本与众人驶向外界/信号塔红灯与晨光同框），
// 不自编新剧情；Story.md 未写演出的变体（B 带伤的守望只写了
// 「母体自爆重创营地」、B 撤离变体未定义，见 Systems/README.md
// §3.3 口径）只用克制过渡句，并在 .cpp 文案表逐行标注来源。
// 完整 3D 过场（镜头/角色演出/回标题）未做，本控件只是字幕层。
//
// 播放：PlayCutscene 成功才显示；EndingId 非 A/B/C、已在播放、
// 游戏暂停中（暂停菜单/死亡界面均 SetGamePaused(true)，见
// LDGameFlowWidget）一律返回 false 不误触发，调用方据此直接走
// 结算页兜底。播放中暂停/死亡时世界定时器不推进、字幕冻结，
// 但跳过仍放行：黑幕在 HUD（含暂停/死亡面板）之上，禁跳会盖住
// 死亡界面软锁；跳过后结算页在上层、点「继续」即回到原界面。
// 跳过：右下触屏「跳过」按钮（安全区内缩）+ 任意键
// （NativeOnKeyDown，播放时 SetKeyboardFocus）。
// 手机架构：无 Tick、无常驻轮询；仅播放的十几秒内用 20Hz
// 定时器步进淡入，播完/跳过/取消/析构即清表并自移除，不常驻
// 内存；黑幕不透明顺带挡住下层触屏 HUD 防误触战斗按钮。
// 横屏全屏由工程配置保证，字幕居中下部、宽度封顶防贴边。
//
// WBP 可选绑定：BlackBorder(Border)/SubtitleText(TextBlock)/
// SkipButton(Button)。未全绑则 C++ 兜底自建全屏黑幕布局。
// ⚠️ 未编译验证（本机无 UE 环境）。
UCLASS(Blueprintable)
class LASTDAWN_API ULDEndingCutsceneWidget : public UUserWidget
{
	GENERATED_BODY()
public:
	UPROPERTY(BlueprintAssignable, Category = "LastDawn|UI")
	FLDOnEndingCutsceneFinished OnCutsceneFinished;

	// 开始播放：EndingId=ENDING_A/B/C，Choice 区分 B 的封印/带伤/
	// 撤离变体。返回 false = 未播放（见类注释），调用方直接结算。
	UFUNCTION(BlueprintCallable, Category = "LastDawn|UI")
	bool PlayCutscene(FName EndingId, ELDMotherChoice Choice);

	// 跳过到结尾（等同播完，广播 bSkipped=true）；未播放时忽略，
	// 播放中暂停/死亡也放行（防黑幕盖住死亡界面，见类注释）。
	UFUNCTION(BlueprintCallable, Category = "LastDawn|UI")
	void SkipCutscene();

	// 取消播放：清定时器、隐藏并自移除，不广播完成（读档重试/
	// 控件被外部关闭时调，防留一个没人接的黑幕）。
	UFUNCTION(BlueprintCallable, Category = "LastDawn|UI")
	void CancelCutscene();

	UFUNCTION(BlueprintPure, Category = "LastDawn|UI")
	bool IsPlaying() const { return bIsPlaying; }

	// 单行节奏（秒）：淡入 + 停留后切下一行；总时长约
	// 行数×(Fade+Hold)，默认 4 行约 12 秒，可跳过。
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "LastDawn|UI",
		meta = (ClampMin = "0.1", ClampMax = "3.0"))
	float LineFadeSeconds = 0.8f;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "LastDawn|UI",
		meta = (ClampMin = "0.5", ClampMax = "6.0"))
	float LineHoldSeconds = 2.2f;

protected:
	virtual void NativeConstruct() override;
	virtual void NativeDestruct() override;
	// 任意键跳过（播放时本控件持键盘焦点）
	virtual FReply NativeOnKeyDown(const FGeometry& InGeometry,
		const FKeyEvent& InKeyEvent) override;

	UPROPERTY(meta = (BindWidgetOptional)) TObjectPtr<UBorder> BlackBorder;
	UPROPERTY(meta = (BindWidgetOptional)) TObjectPtr<UTextBlock> SubtitleText;
	UPROPERTY(meta = (BindWidgetOptional)) TObjectPtr<UButton> SkipButton;

private:
	void BuildFallbackIfNeeded();
	void BindSkipButton();
	void ShowLine(int32 LineIndex);
	void HandleStepTimer();
	void FinishCutscene(bool bSkipped);
	UFUNCTION() void HandleSkipClicked();

	TArray<FString> Lines;
	FName PlayingEndingId = NAME_None;
	ELDMotherChoice PlayingChoice = ELDMotherChoice::None;
	int32 CurrentLine = INDEX_NONE;
	float LineElapsed = 0.f;
	bool bIsPlaying = false;
	bool bSkipBound = false;
	FTimerHandle StepTimer;
};

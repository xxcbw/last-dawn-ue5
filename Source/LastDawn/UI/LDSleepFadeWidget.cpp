#include "UI/LDSleepFadeWidget.h"
#include "Blueprint/WidgetTree.h"
#include "Components/Border.h"
#include "Components/CanvasPanel.h"
#include "Components/CanvasPanelSlot.h"
#include "Components/TextBlock.h"
#include "Engine/World.h"
#include "Kismet/GameplayStatics.h"
#include "Styling/SlateColor.h"
#include "Styling/SlateTypes.h" // FSlateFontInfo（字号）
#include "TimerManager.h"
#include "UI/LDUICommon.h"

namespace
{
	constexpr float StepSeconds = 0.05f; // 仅播放期间 20Hz 步进透明度
	constexpr float CaptionFadeSeconds = 0.4f; // 文案在全黑段内淡入/淡出

	void SetFontSize(UTextBlock* Label, float Size)
	{
		FSlateFontInfo Font = Label->Font;
		Font.Size = Size;
		Label->SetFont(Font);
	}
}

void ULDSleepFadeWidget::NativeConstruct()
{
	Super::NativeConstruct();
	BuildFallbackIfNeeded();
	SetIsFocusable(true); // 任意键跳过需键盘焦点
	if (!bIsPlaying)
	{
		SetVisibility(ESlateVisibility::Collapsed);
	}
}

void ULDSleepFadeWidget::NativeDestruct()
{
	// 外部直接销毁不补发委托（类注释不变量的唯一例外）：
	// 只清定时器防野回调，黑幕随控件一起消失不残留。
	ClearStepTimer();
	bIsPlaying = false;
	Phase = ELDSleepFadePhase::Idle;
	Super::NativeDestruct();
}

bool ULDSleepFadeWidget::PlaySleepFade()
{
	if (bIsPlaying) return false; // 防重入：重复触发不重播不叠黑幕
	// 暂停/死亡界面（均 SetGamePaused(true)）下不启动，
	// 调用方据 false 直接结算兜底，不在流程层下偷播黑幕。
	if (UGameplayStatics::IsGamePaused(this)) return false;
	UWorld* World = GetWorld();
	if (!World) return false;

	BuildFallbackIfNeeded();
	if (!BlackBorder || !CaptionText) return false; // 控件树不可用：调用方兜底

	CaptionText->SetText(Caption);
	SetFontSize(CaptionText, CaptionFontSize);
	Phase = ELDSleepFadePhase::FadingIn;
	PhaseElapsed = 0.f;
	bBlackReached = false;
	bIsPlaying = true;
	// 播放期 Visible 全屏拦截触摸：点击只触发跳过，下层战斗
	// 按钮/摇杆/视角区吃不到误触（文案本身 HitTestInvisible）。
	SetVisibility(ESlateVisibility::Visible);
	SetKeyboardFocus(); // 任意键跳过
	ApplyOpacity(); // 起点全透明，定时器步进淡入
	World->GetTimerManager().SetTimer(StepTimer, this,
		&ULDSleepFadeWidget::HandleStepTimer,
		StepSeconds, /*bLoop=*/true);
	return true;
}

void ULDSleepFadeWidget::SkipFade()
{
	if (!bIsPlaying) return;
	// 播放中暂停/死亡也放行跳过（防黑幕盖住死亡界面软锁，
	// 与 LDEndingCutsceneWidget 同口径）；防误触发只管起播。
	switch (Phase)
	{
	case ELDSleepFadePhase::FadingIn:
		// 先瞬时全黑并补发全黑广播（结算不因跳过丢失），
		// 再直接进淡出，不等停留段。
		ReachBlack();
		if (bIsPlaying && Phase == ELDSleepFadePhase::HoldingBlack)
		{
			BeginFadeOut();
		}
		break;
	case ELDSleepFadePhase::HoldingBlack:
		BeginFadeOut();
		break;
	case ELDSleepFadePhase::FadingOut:
		FinishFade(); // 淡出中再点一次直接结束
		break;
	default:
		break;
	}
}

void ULDSleepFadeWidget::HideImmediately()
{
	if (!bIsPlaying)
	{
		ClearStepTimer();
		SetVisibility(ESlateVisibility::Collapsed);
		RemoveFromParent();
		return;
	}
	// 暂停/死亡界面打开时立即收黑幕；未到全黑先补发全黑
	// 广播保结算，再收尾广播。广播回调里若又调本函数，
	// bBlackReached/bIsPlaying 已先置位，不会重复广播。
	if (!bBlackReached)
	{
		ReachBlack();
	}
	if (bIsPlaying)
	{
		FinishFade();
	}
}

void ULDSleepFadeWidget::HandleStepTimer()
{
	if (!bIsPlaying) return;
	PhaseElapsed += StepSeconds;
	switch (Phase)
	{
	case ELDSleepFadePhase::FadingIn:
		if (PhaseElapsed >= FMath::Max(0.05f, FadeInSeconds))
		{
			ReachBlack();
		}
		else
		{
			ApplyOpacity();
		}
		break;
	case ELDSleepFadePhase::HoldingBlack:
		if (PhaseElapsed >= FMath::Max(0.f, BlackHoldSeconds))
		{
			BeginFadeOut();
		}
		else
		{
			ApplyOpacity();
		}
		break;
	case ELDSleepFadePhase::FadingOut:
		if (PhaseElapsed >= FMath::Max(0.05f, FadeOutSeconds))
		{
			FinishFade();
		}
		else
		{
			ApplyOpacity();
		}
		break;
	default:
		break;
	}
}

void ULDSleepFadeWidget::ReachBlack()
{
	if (!bIsPlaying || bBlackReached) return;
	// 先置状态再广播：主线在回调里同步结算（SkipToDawn），
	// 也可能调 SkipFade/HideImmediately，状态已就绪不重入。
	bBlackReached = true;
	Phase = ELDSleepFadePhase::HoldingBlack;
	PhaseElapsed = 0.f;
	ApplyOpacity(); // 全黑、文案从透明开始淡入
	OnFadeBlackReached.Broadcast();
	// 广播后主线可能已收尾/释放本控件，此后不再访问成员
	// （调用方均已做 bIsPlaying/Phase 复查）。
}

void ULDSleepFadeWidget::BeginFadeOut()
{
	if (!bIsPlaying || Phase == ELDSleepFadePhase::FadingOut) return;
	FadeOutCaptionStartOpacity = CaptionText
		? CaptionText->GetRenderOpacity() : 1.f;
	Phase = ELDSleepFadePhase::FadingOut;
	PhaseElapsed = 0.f;
	ApplyOpacity();
}

void ULDSleepFadeWidget::FinishFade()
{
	if (!bIsPlaying) return;
	ClearStepTimer();
	bIsPlaying = false;
	Phase = ELDSleepFadePhase::Idle;
	PhaseElapsed = 0.f;
	// 先隐藏并自移除再广播：淡出完成立即不再拦截触摸，
	// 主线在回调里恢复输入/释放引用都安全。
	SetVisibility(ESlateVisibility::Collapsed);
	RemoveFromParent();
	OnFadeFinished.Broadcast();
	// 广播后调用方可能释放本控件，此后不再访问成员。
}

void ULDSleepFadeWidget::ApplyOpacity()
{
	if (!BlackBorder) return;
	float BlackAlpha = 0.f;
	float CaptionOpacity = 0.f;
	switch (Phase)
	{
	case ELDSleepFadePhase::FadingIn:
		BlackAlpha = FMath::Clamp(
			PhaseElapsed / FMath::Max(0.05f, FadeInSeconds), 0.f, 1.f);
		break; // 文案全黑后才出现
	case ELDSleepFadePhase::HoldingBlack:
	{
		BlackAlpha = 1.f;
		const float Hold = FMath::Max(0.f, BlackHoldSeconds);
		CaptionOpacity = FMath::Clamp(FMath::Min(
			PhaseElapsed / CaptionFadeSeconds,
			(Hold - PhaseElapsed) / CaptionFadeSeconds), 0.f, 1.f);
		break;
	}
	case ELDSleepFadePhase::FadingOut:
		BlackAlpha = 1.f - FMath::Clamp(
			PhaseElapsed / FMath::Max(0.05f, FadeOutSeconds), 0.f, 1.f);
		CaptionOpacity = FadeOutCaptionStartOpacity * BlackAlpha;
		break;
	default:
		break;
	}
	// 纯色块黑幕：只改 Brush Alpha，无贴图、无材质实例。
	BlackBorder->SetBrushColor(FLinearColor(0.f, 0.f, 0.f, BlackAlpha));
	if (CaptionText)
	{
		CaptionText->SetRenderOpacity(CaptionOpacity);
	}
}

void ULDSleepFadeWidget::ClearStepTimer()
{
	if (UWorld* World = GetWorld())
	{
		World->GetTimerManager().ClearTimer(StepTimer);
	}
}

FReply ULDSleepFadeWidget::NativeOnMouseButtonDown(
	const FGeometry& InGeometry, const FPointerEvent& InMouseEvent)
{
	if (!bIsPlaying)
	{
		return Super::NativeOnMouseButtonDown(InGeometry, InMouseEvent);
	}
	// 触摸模拟的鼠标事件不重复跳过（NativeOnTouchStarted 已
	// 处理同一指），但仍吞掉防穿透到下层 HUD。
	if (!InMouseEvent.IsTouchEvent())
	{
		SkipFade();
	}
	return FReply::Handled();
}

FReply ULDSleepFadeWidget::NativeOnTouchStarted(
	const FGeometry& InGeometry, const FPointerEvent& InTouchEvent)
{
	if (!bIsPlaying)
	{
		return Super::NativeOnTouchStarted(InGeometry, InTouchEvent);
	}
	SkipFade(); // 任意处点按跳过，同时拦截防误触战斗按钮
	return FReply::Handled();
}

FReply ULDSleepFadeWidget::NativeOnKeyDown(const FGeometry& InGeometry,
	const FKeyEvent& InKeyEvent)
{
	if (bIsPlaying)
	{
		SkipFade(); // 任意键跳过（播放中暂停也放行，防黑幕软锁）
		return FReply::Handled();
	}
	return Super::NativeOnKeyDown(InGeometry, InKeyEvent);
}

void ULDSleepFadeWidget::BuildFallbackIfNeeded()
{
	if (BlackBorder && CaptionText) return; // WBP 已绑
	if (!WidgetTree) return;

	// C++ 兜底：全屏纯黑幕（Alpha 由 ApplyOpacity 步进）+
	// 居中文案。黑幕 Visible 吃触摸拦截下层，文案不吃触摸。
	UCanvasPanel* Root = WidgetTree->ConstructWidget<UCanvasPanel>(
		UCanvasPanel::StaticClass(), TEXT("SleepFadeRoot"));
	WidgetTree->RootWidget = Root;

	BlackBorder = WidgetTree->ConstructWidget<UBorder>(
		UBorder::StaticClass(), TEXT("BlackBorder"));
	BlackBorder->SetBrushColor(FLinearColor(0.f, 0.f, 0.f, 0.f));
	if (UCanvasPanelSlot* S = Root->AddChildToCanvas(BlackBorder))
	{
		S->SetAnchors(FAnchors(0.f, 0.f, 1.f, 1.f));
		S->SetOffsets(FMargin(0.f));
	}

	UCanvasPanel* Inner = WidgetTree->ConstructWidget<UCanvasPanel>(
		UCanvasPanel::StaticClass(), TEXT("SleepFadeInner"));
	BlackBorder->SetContent(Inner);

	CaptionText = WidgetTree->ConstructWidget<UTextBlock>(
		UTextBlock::StaticClass(), TEXT("CaptionText"));
	CaptionText->SetText(Caption);
	CaptionText->SetJustification(ETextJustify::Center);
	CaptionText->SetAutoWrapText(true);
	CaptionText->SetColorAndOpacity(FSlateColor(LDUIColors::PaperText));
	SetFontSize(CaptionText, CaptionFontSize);
	CaptionText->SetRenderOpacity(0.f);
	CaptionText->SetVisibility(ESlateVisibility::HitTestInvisible);
	if (UCanvasPanelSlot* S = Inner->AddChildToCanvas(CaptionText))
	{
		S->SetAnchors(FAnchors(0.5f, 0.5f, 0.5f, 0.5f));
		S->SetAlignment(FVector2D(0.5f, 0.5f));
		S->SetPosition(FVector2D(0.f, 0.f));
		S->SetSize(FVector2D(1600.f, 160.f)); // 宽度封顶，防贴边
	}
}

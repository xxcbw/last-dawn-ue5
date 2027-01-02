#include "UI/LDEndingCutsceneWidget.h"
#include "Blueprint/WidgetTree.h"
#include "Components/Border.h"
#include "Components/Button.h"
#include "Components/CanvasPanel.h"
#include "Components/CanvasPanelSlot.h"
#include "Components/TextBlock.h"
#include "Engine/World.h"
#include "Kismet/GameplayStatics.h"
#include "Styling/SlateColor.h"
#include "Styling/SlateTypes.h" // FSlateFontInfo（字号）
#include "UI/LDUICommon.h"

namespace
{
	constexpr float StepSeconds = 0.05f; // 仅播放期间 20Hz 步进淡入

	void SetFontSize(UTextBlock* Label, float Size)
	{
		FSlateFontInfo Font = Label->Font;
		Font.Size = Size;
		Label->SetFont(Font);
	}

	// 字幕文案表：逐行标注来源，不自编新剧情。
	// [Story §3.3] = 定稿「演出」原文拆行；[Story §1.3] = 标题叙事
	// 承诺原文；[过渡] = Story.md 未写该变体演出时的克制过渡句，
	// 只复述判定口径已成立的事实（Systems/README.md §3.3）。
	TArray<FString> BuildLines(FName EndingId, ELDMotherChoice Choice)
	{
		if (EndingId == TEXT("ENDING_C"))
		{
			// [Story §3.3 结局 C 演出] 母体摧毁/尘幕沉降/列车载样本
			// 与众人驶向外界/信号塔红灯与晨光同框；末行结局标题。
			return {
				TEXT("母体摧毁，尘幕开始沉降。"),
				TEXT("列车载着抗体样本与营地众人，驶向外界。"),
				TEXT("信号塔的红灯，与晨光同框。"),
				TEXT("光传出去了"),
			};
		}
		if (EndingId == TEXT("ENDING_B") && Choice == ELDMotherChoice::Destroy)
		{
			// [Story §3.3] 只写「母体自爆重创营地」落 B 变体
			// 「带伤的守望」；中间两行 [过渡]，末行取 §1.3/B 口径。
			return {
				TEXT("母体自爆，重创了营地。"),
				TEXT("活下来的人，还守在篝火旁。"), // [过渡]
				TEXT("光没有传出去，但也没有熄。"), // [过渡，§1.3]
				TEXT("光守住了"),
			};
		}
		if (EndingId == TEXT("ENDING_B") && Choice == ELDMotherChoice::Leave)
		{
			// Story.md 未定义撤离变体演出（判定口径见
			// Systems/README.md §3.3④：母体未封未毁、营地已放弃）；
			// 全为 [过渡]，只复述该口径，不新增情节。
			return {
				TEXT("列车离开了晨光营地。"), // [过渡]
				TEXT("母体仍在尘幕深处，营地的光留在身后。"), // [过渡]
				TEXT("光守住了"),
			};
		}
		if (EndingId == TEXT("ENDING_B"))
		{
			// [Story §3.3 结局 B 演出] 封印/尘幕裂缝/曙光第二次落
			// 残塔尖顶停一清晨/光没传出去但也没熄；末行结局标题。
			return {
				TEXT("母体被封印，沉回深处。"),
				TEXT("尘幕在营地上空裂开一道缝，曙光第二次落在残塔尖顶。"),
				TEXT("这一次，停了整整一个清晨。"),
				TEXT("营地继续守下去——光没传出去，但也没熄。"),
				TEXT("光守住了"),
			};
		}
		// ENDING_A（调用方已校验 Id）：[Story §3.3 结局 A 演出]
		// 篝火熄灭/残塔沉入雾中/独自走向灰杉林/广播无人回答。
		return {
			TEXT("篝火熄灭，残塔沉入雾中。"),
			TEXT("他独自走向灰杉林。"),
			TEXT("电台广播还在循环问：「曙光还在吗」——无人回答。"),
			TEXT("光熄了"),
		};
	}
}

void ULDEndingCutsceneWidget::NativeConstruct()
{
	Super::NativeConstruct();
	BuildFallbackIfNeeded();
	BindSkipButton();
	SetIsFocusable(true); // 任意键跳过需键盘焦点
	if (!bIsPlaying)
	{
		SetVisibility(ESlateVisibility::Collapsed);
	}
}

void ULDEndingCutsceneWidget::NativeDestruct()
{
	if (UWorld* World = GetWorld())
	{
		World->GetTimerManager().ClearTimer(StepTimer);
	}
	bIsPlaying = false;
	Super::NativeDestruct();
}

bool ULDEndingCutsceneWidget::PlayCutscene(FName EndingId,
	ELDMotherChoice Choice)
{
	if (bIsPlaying) return false; // 防重复播放
	if (EndingId != TEXT("ENDING_A") && EndingId != TEXT("ENDING_B")
		&& EndingId != TEXT("ENDING_C"))
	{
		return false; // 非三结局不播（防误触发）
	}
	// 暂停/死亡界面（均 SetGamePaused(true)）下不启动，
	// 调用方据 false 直接走结算页，不在暂停层下偷播。
	if (UGameplayStatics::IsGamePaused(this)) return false;
	UWorld* World = GetWorld();
	if (!World) return false;

	BuildFallbackIfNeeded();
	BindSkipButton();
	if (!SubtitleText) return false; // 控件树不可用：调用方兜底结算

	PlayingEndingId = EndingId;
	PlayingChoice = Choice;
	Lines = BuildLines(EndingId, Choice);
	bIsPlaying = true;
	SetVisibility(ESlateVisibility::Visible);
	SetKeyboardFocus(); // 任意键跳过
	ShowLine(0);
	World->GetTimerManager().SetTimer(StepTimer, this,
		&ULDEndingCutsceneWidget::HandleStepTimer,
		StepSeconds, /*bLoop=*/true);
	return true;
}

void ULDEndingCutsceneWidget::SkipCutscene()
{
	if (!bIsPlaying) return;
	// 播放中暂停/死亡：世界定时器冻结、字幕停住，但跳过仍放行——
	// 黑幕 Z 序在 HUD（含暂停/死亡面板）之上，若跳过也禁掉会盖住
	// 死亡界面软锁；跳过后结算页在上层，点「继续」即回到暂停/死亡
	// 界面。防误触发只管起播（PlayCutscene 的暂停检查），不管跳过。
	FinishCutscene(/*bSkipped=*/true);
}

void ULDEndingCutsceneWidget::CancelCutscene()
{
	if (UWorld* World = GetWorld())
	{
		World->GetTimerManager().ClearTimer(StepTimer);
	}
	bIsPlaying = false;
	Lines.Reset();
	CurrentLine = INDEX_NONE;
	SetVisibility(ESlateVisibility::Collapsed);
	RemoveFromParent(); // 不广播：外部关闭/读档重试时不接结算页
}

void ULDEndingCutsceneWidget::ShowLine(int32 LineIndex)
{
	CurrentLine = LineIndex;
	LineElapsed = 0.f;
	if (!SubtitleText || !Lines.IsValidIndex(LineIndex)) return;
	const bool bIsTitleLine = LineIndex == Lines.Num() - 1;
	SubtitleText->SetText(FText::FromString(Lines[LineIndex]));
	SubtitleText->SetColorAndOpacity(FSlateColor(
		bIsTitleLine ? LDUIColors::AshYellow : LDUIColors::PaperText));
	SetFontSize(SubtitleText, bIsTitleLine ? 56.f : 44.f);
	SubtitleText->SetRenderOpacity(0.f); // 定时器步进淡入
}

void ULDEndingCutsceneWidget::HandleStepTimer()
{
	if (!bIsPlaying) return;
	LineElapsed += StepSeconds;
	const float Fade = FMath::Max(0.1f, LineFadeSeconds);
	if (SubtitleText)
	{
		SubtitleText->SetRenderOpacity(FMath::Clamp(LineElapsed / Fade, 0.f, 1.f));
	}
	if (LineElapsed < Fade + FMath::Max(0.5f, LineHoldSeconds)) return;
	if (CurrentLine + 1 < Lines.Num())
	{
		ShowLine(CurrentLine + 1);
	}
	else
	{
		FinishCutscene(/*bSkipped=*/false);
	}
}

void ULDEndingCutsceneWidget::FinishCutscene(bool bSkipped)
{
	if (!bIsPlaying) return;
	if (UWorld* World = GetWorld())
	{
		World->GetTimerManager().ClearTimer(StepTimer);
	}
	bIsPlaying = false;
	const FName EndingId = PlayingEndingId;
	const ELDMotherChoice Choice = PlayingChoice;
	Lines.Reset();
	CurrentLine = INDEX_NONE;
	SetVisibility(ESlateVisibility::Collapsed);
	RemoveFromParent(); // 播完自移除，不常驻；调用方监听后切结算页
	OnCutsceneFinished.Broadcast(EndingId, Choice, bSkipped);
	// 广播后调用方可能释放本控件，此后不再访问成员。
}

FReply ULDEndingCutsceneWidget::NativeOnKeyDown(const FGeometry& InGeometry,
	const FKeyEvent& InKeyEvent)
{
	if (bIsPlaying)
	{
		SkipCutscene(); // 任意键跳过（播放中暂停也放行，防黑幕软锁）
		return FReply::Handled();
	}
	return Super::NativeOnKeyDown(InGeometry, InKeyEvent);
}

void ULDEndingCutsceneWidget::HandleSkipClicked()
{
	SkipCutscene();
}

void ULDEndingCutsceneWidget::BindSkipButton()
{
	if (bSkipBound || !SkipButton) return;
	SkipButton->OnClicked.AddUniqueDynamic(
		this, &ULDEndingCutsceneWidget::HandleSkipClicked);
	bSkipBound = true;
}

void ULDEndingCutsceneWidget::BuildFallbackIfNeeded()
{
	if (BlackBorder && SubtitleText && SkipButton) return; // WBP 已绑
	if (!WidgetTree) return;

	// C++ 兜底：全屏不透明黑幕（挡下层 HUD 防误触）+ 居中下部
	// 字幕 + 右下安全区内「跳过」触屏按钮（横屏，右拇指可达）。
	UCanvasPanel* Root = WidgetTree->ConstructWidget<UCanvasPanel>(
		UCanvasPanel::StaticClass(), TEXT("EndingCutsceneRoot"));
	WidgetTree->RootWidget = Root;

	BlackBorder = WidgetTree->ConstructWidget<UBorder>(
		UBorder::StaticClass(), TEXT("BlackBorder"));
	BlackBorder->SetBrushColor(FLinearColor(0.f, 0.f, 0.f, 1.f));
	if (UCanvasPanelSlot* S = Root->AddChildToCanvas(BlackBorder))
	{
		S->SetAnchors(FAnchors(0.f, 0.f, 1.f, 1.f));
		S->SetOffsets(FMargin(0.f));
	}

	UCanvasPanel* Inner = WidgetTree->ConstructWidget<UCanvasPanel>(
		UCanvasPanel::StaticClass(), TEXT("EndingCutsceneInner"));
	BlackBorder->SetContent(Inner);

	SubtitleText = WidgetTree->ConstructWidget<UTextBlock>(
		UTextBlock::StaticClass(), TEXT("SubtitleText"));
	SubtitleText->SetJustification(ETextJustify::Center);
	SubtitleText->SetAutoWrapText(true);
	SubtitleText->SetVisibility(ESlateVisibility::HitTestInvisible);
	if (UCanvasPanelSlot* S = Inner->AddChildToCanvas(SubtitleText))
	{
		S->SetAnchors(FAnchors(0.5f, 0.68f, 0.5f, 0.68f));
		S->SetAlignment(FVector2D(0.5f, 0.5f));
		S->SetPosition(FVector2D(0.f, 0.f));
		S->SetSize(FVector2D(1900.f, 260.f)); // 宽度封顶，防贴边
	}

	SkipButton = WidgetTree->ConstructWidget<UButton>(
		UButton::StaticClass(), TEXT("SkipButton"));
	SkipButton->SetBackgroundColor(LDUIColors::ButtonNormal);
	UTextBlock* SkipLabel = WidgetTree->ConstructWidget<UTextBlock>(
		UTextBlock::StaticClass(), TEXT("SkipLabel"));
	SkipLabel->SetText(FText::FromString(TEXT("跳过")));
	SkipLabel->SetJustification(ETextJustify::Center);
	SkipLabel->SetColorAndOpacity(FSlateColor(LDUIColors::MutedText));
	SetFontSize(SkipLabel, 36.f);
	SkipLabel->SetVisibility(ESlateVisibility::HitTestInvisible);
	SkipButton->SetContent(SkipLabel);
	if (UCanvasPanelSlot* S = Inner->AddChildToCanvas(SkipButton))
	{
		S->SetAnchors(FAnchors(1.f, 1.f, 1.f, 1.f));
		S->SetAlignment(FVector2D(1.f, 1.f));
		// 安全区内缩（右 56/下 28）外再留边距，避开手势条/挖孔
		S->SetPosition(FVector2D(-72.f, -44.f));
		S->SetSize(FVector2D(220.f, 96.f));
	}
}

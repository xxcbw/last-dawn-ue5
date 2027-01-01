#include "UI/LDToastWidget.h"
#include "Blueprint/WidgetTree.h"
#include "Components/Border.h"
#include "Components/TextBlock.h"
#include "Engine/World.h"
#include "Styling/SlateColor.h"
#include "Styling/SlateTypes.h"
#include "TimerManager.h"

namespace
{
	// 淡出步进间隔（秒）：0.4 秒淡出约 8 步，肉眼顺滑且定时器
	// 只在淡出段短暂运行，不常驻（手机架构口径）。
	constexpr float FadeStepIntervalSeconds = 0.05f;

	// Urgent 插队时当前 Normal 条的剩余停留宽限（秒）：压到
	// 这么多再淡出，咬钩/绊索警报尽快成为下一条，又不至于
	// 当前条一闪而过。当前条是 Urgent 时不压缩（不打断警报）。
	constexpr float UrgentPreemptGraceSeconds = 0.25f;

	void ApplyFontSize(UTextBlock* Text, float Size)
	{
		if (!Text || Size <= 0.f) return;
		FSlateFontInfo Font = Text->GetFont();
		Font.Size = Size;
		Text->SetFont(Font);
	}
}

void ULDToastWidget::NativeConstruct()
{
	Super::NativeConstruct();
	BuildFallbackIfNeeded();
	// ShowToast 可能在构造前已调用（HUD 懒创建后立即首播，
	// 文本控件当时不存在），此处把已存文案与显隐真正落上，
	// 并补上当时没能起的停留/淡出定时器。
	ApplyMessageAndVisibility();
	ResumeTimersIfNeeded();
}

void ULDToastWidget::NativeDestruct()
{
	ClearTimers();
	Super::NativeDestruct();
}

void ULDToastWidget::BuildFallbackIfNeeded()
{
	if (ToastText) return; // WBP 已绑，设计器布局优先
	if (!WidgetTree) return;

	// C++ 兜底：半透明炭黑褐小条 + 居中纸黄字，与新手引导条
	// 同配色同口径；脏污纸质贴图在 WBP 里换 Brush。
	ToastBorder = WidgetTree->ConstructWidget<UBorder>(
		UBorder::StaticClass(), TEXT("ToastBorder"));
	ToastBorder->SetBrushColor(LDUIColors::PanelDarkStrong);
	ToastBorder->SetPadding(FMargin(28.f, 8.f));
	ToastBorder->SetHorizontalAlignment(HAlign_Center);
	ToastBorder->SetVerticalAlignment(VAlign_Center);
	// 整条不吃触摸：提示只是看的，触摸穿透到视角区/战斗按钮。
	ToastBorder->SetVisibility(ESlateVisibility::HitTestInvisible);

	ToastText = WidgetTree->ConstructWidget<UTextBlock>(
		UTextBlock::StaticClass(), TEXT("ToastText"));
	ToastText->SetColorAndOpacity(FSlateColor(LDUIColors::PaperText));
	ToastText->SetJustification(ETextJustify::Center);
	ToastText->SetVisibility(ESlateVisibility::HitTestInvisible);
	ApplyFontSize(ToastText, ToastFontSize);
	ToastBorder->SetContent(ToastText);

	WidgetTree->RootWidget = ToastBorder;
}

void ULDToastWidget::ShowToast(const FText& Message, float DurationSeconds,
	ELDToastStyle Style)
{
	if (Message.IsEmpty())
	{
		HideToast();
		return;
	}
	FLDToastEntry Entry;
	Entry.Message = Message;
	Entry.DedupeKey = Message.ToString();
	Entry.DurationSeconds = DurationSeconds > 0.f
		? DurationSeconds : DefaultDurationSeconds;
	Entry.Style = Style;
	Entry.EnqueuedAtSeconds = NowSeconds();

	// 同文案短时间重复只留一条（犬短句/钓鱼 Prompt 连发防刷屏，
	// 也防成就条与同文案普通条各排一份）。
	if (TryHandleDuplicate(Entry))
	{
		return;
	}
	// 空闲立即播；忙时排队，不覆盖当前条与待播条——成就条
	// 不再被随后到达的犬短句顶掉。
	if (!bShowing)
	{
		StartToast(Entry);
		return;
	}
	if (!MakeQueueRoom(Style))
	{
		return; // 队列全 Urgent 时新 Normal 丢弃，不挤掉警报
	}
	if (Style == ELDToastStyle::Urgent)
	{
		// 插队到当前条之后成为下一条；当前 Normal 条的剩余
		// 停留压到宽限段，当前 Urgent 条不打断。
		InsertUrgentEntry(Entry);
		ExpediteCurrentNormal();
	}
	else
	{
		PendingQueue.Add(Entry);
	}
}

void ULDToastWidget::HideToast()
{
	ClearTimers();
	PendingQueue.Reset();
	bShowing = false;
	bFading = false;
	CurrentMessage = FText::GetEmpty();
	CurrentDedupeKey.Reset();
	CurrentDurationSeconds = 0.f;
	CurrentEnqueuedAtSeconds = -1.0;
	// 显式隐藏后同文案再来应能立即重播，去重尾巴一并清掉。
	LastFinishedDedupeKey.Reset();
	LastFinishedAtSeconds = -1.0;
	CurrentOpacity = 1.f;
	SetRenderOpacity(1.f);
	ApplyMessageAndVisibility();
}

double ULDToastWidget::NowSeconds() const
{
	const UWorld* World = GetWorld();
	return World ? World->GetTimeSeconds() : -1.0;
}

bool ULDToastWidget::IsWithinDedupeWindow(double ThenSeconds, double Now) const
{
	if (DedupeWindowSeconds <= 0.f) return false; // 配置关闭去重
	// 任一时间戳缺失（构造前入队）按窗口内处理：那条还占着
	// 当前/待播位，同文案再来本就该合并。
	if (ThenSeconds < 0.0 || Now < 0.0) return true;
	return Now - ThenSeconds <= static_cast<double>(DedupeWindowSeconds);
}

bool ULDToastWidget::TryHandleDuplicate(const FLDToastEntry& Entry)
{
	const double Now = Entry.EnqueuedAtSeconds;
	// 命中正在显示的一条：丢弃新条；新条更紧急则当前条原地
	// 升级为 Urgent 样式（计时不动，不重播）。
	if (bShowing && Entry.DedupeKey == CurrentDedupeKey
		&& IsWithinDedupeWindow(CurrentEnqueuedAtSeconds, Now))
	{
		if (Entry.Style == ELDToastStyle::Urgent
			&& CurrentStyle == ELDToastStyle::Normal)
		{
			CurrentStyle = ELDToastStyle::Urgent;
			ApplyMessageAndVisibility();
		}
		return true;
	}
	// 命中待播的一条：丢弃新条；新条更紧急则已有条升级并
	// 移到 Urgent 段尾（成为当前条之后的下一批警报之一）。
	for (int32 Index = 0; Index < PendingQueue.Num(); ++Index)
	{
		const FLDToastEntry& Queued = PendingQueue[Index];
		if (Queued.DedupeKey != Entry.DedupeKey
			|| !IsWithinDedupeWindow(Queued.EnqueuedAtSeconds, Now))
		{
			continue;
		}
		if (Entry.Style == ELDToastStyle::Urgent
			&& Queued.Style == ELDToastStyle::Normal)
		{
			FLDToastEntry Promoted = Queued;
			Promoted.Style = ELDToastStyle::Urgent;
			Promoted.EnqueuedAtSeconds = Now;
			PendingQueue.RemoveAt(Index);
			InsertUrgentEntry(Promoted);
			ExpediteCurrentNormal();
		}
		return true;
	}
	// 命中刚播完的一条：窗口内不重播；但刚播完的是 Normal、
	// 新来的是同文案 Urgent 时放行，警报不能被去重吞掉。
	if (!LastFinishedDedupeKey.IsEmpty()
		&& Entry.DedupeKey == LastFinishedDedupeKey
		&& IsWithinDedupeWindow(LastFinishedAtSeconds, Now)
		&& !(Entry.Style == ELDToastStyle::Urgent
			&& LastFinishedStyle == ELDToastStyle::Normal))
	{
		return true;
	}
	return false;
}

bool ULDToastWidget::MakeQueueRoom(ELDToastStyle IncomingStyle)
{
	if (PendingQueue.Num() < FMath::Max(MaxQueuedToasts, 1))
	{
		return true;
	}
	// 溢出丢最旧的 Normal 待播条（按入队时间找，不假设数组
	// 顺序即年龄——Urgent 插队会打乱位置）。无时间戳的最旧。
	int32 OldestNormalIndex = INDEX_NONE;
	double OldestNormalAt = 0.0;
	for (int32 Index = 0; Index < PendingQueue.Num(); ++Index)
	{
		const FLDToastEntry& Queued = PendingQueue[Index];
		if (Queued.Style != ELDToastStyle::Normal) continue;
		if (OldestNormalIndex == INDEX_NONE
			|| Queued.EnqueuedAtSeconds < OldestNormalAt)
		{
			OldestNormalIndex = Index;
			OldestNormalAt = Queued.EnqueuedAtSeconds;
		}
	}
	if (OldestNormalIndex != INDEX_NONE)
	{
		PendingQueue.RemoveAt(OldestNormalIndex);
		return true;
	}
	// 队列全 Urgent：Normal 新条丢弃；Urgent 允许超上限入队
	// （警报不丢，去重已限制同文案刷屏）。
	return IncomingStyle == ELDToastStyle::Urgent;
}

void ULDToastWidget::InsertUrgentEntry(const FLDToastEntry& Entry)
{
	// 已有 Urgent 待播条之后、首条 Normal 之前：Urgent 之间
	// 保序，整体排在 Normal 段前面。
	int32 InsertIndex = PendingQueue.Num();
	for (int32 Index = 0; Index < PendingQueue.Num(); ++Index)
	{
		if (PendingQueue[Index].Style == ELDToastStyle::Normal)
		{
			InsertIndex = Index;
			break;
		}
	}
	PendingQueue.Insert(Entry, InsertIndex);
}

void ULDToastWidget::ExpediteCurrentNormal()
{
	// 只压缩当前 Normal 条；当前 Urgent 不打断，已淡出的让它
	// 淡完（本就只剩零点几秒）。
	if (!bShowing || bFading
		|| CurrentStyle != ELDToastStyle::Normal)
	{
		return;
	}
	UWorld* World = GetWorld();
	if (!World) return;
	FTimerManager& Timers = World->GetTimerManager();
	if (Timers.IsTimerActive(HoldTimer)
		&& Timers.GetTimerRemaining(HoldTimer) > UrgentPreemptGraceSeconds)
	{
		Timers.SetTimer(HoldTimer, this,
			&ULDToastWidget::HandleHoldExpired,
			UrgentPreemptGraceSeconds, false);
	}
}

void ULDToastWidget::StartToast(const FLDToastEntry& Entry)
{
	ClearTimers();
	CurrentMessage = Entry.Message;
	CurrentDedupeKey = Entry.DedupeKey;
	CurrentDurationSeconds = Entry.DurationSeconds;
	CurrentEnqueuedAtSeconds = Entry.EnqueuedAtSeconds;
	CurrentStyle = Entry.Style;
	bShowing = true;
	bFading = false;
	CurrentOpacity = 1.f;
	BuildFallbackIfNeeded();
	ApplyMessageAndVisibility();
	ArmHoldTimer();
}

void ULDToastWidget::ArmHoldTimer()
{
	// 停留段 = 总时长 - 淡出段；时长短于淡出段时至少留一小段
	// 全不透明显示，不一出来就开始淡。无世界（构造前）时不起
	// 定时器，NativeConstruct 的 ResumeTimersIfNeeded 补上。
	const float HoldSeconds = FMath::Max(
		CurrentDurationSeconds - FadeOutSeconds, 0.05f);
	if (UWorld* World = GetWorld())
	{
		World->GetTimerManager().SetTimer(HoldTimer, this,
			&ULDToastWidget::HandleHoldExpired, HoldSeconds, false);
	}
}

void ULDToastWidget::FinishCurrentAndAdvance()
{
	// 记去重尾巴：同文案紧接着再来不重播（Urgent 升级例外，
	// 见 TryHandleDuplicate）。
	LastFinishedDedupeKey = CurrentDedupeKey;
	LastFinishedStyle = CurrentStyle;
	LastFinishedAtSeconds = NowSeconds();
	if (PendingQueue.Num() > 0)
	{
		const FLDToastEntry Next = PendingQueue[0];
		PendingQueue.RemoveAt(0);
		StartToast(Next);
		return;
	}
	ClearTimers();
	bShowing = false;
	bFading = false;
	CurrentMessage = FText::GetEmpty();
	CurrentDedupeKey.Reset();
	CurrentDurationSeconds = 0.f;
	CurrentEnqueuedAtSeconds = -1.0;
	CurrentOpacity = 1.f;
	SetRenderOpacity(1.f);
	ApplyMessageAndVisibility();
}

void ULDToastWidget::ResumeTimersIfNeeded()
{
	if (!bShowing) return;
	UWorld* World = GetWorld();
	if (!World) return;
	FTimerManager& Timers = World->GetTimerManager();
	if (Timers.IsTimerActive(HoldTimer)
		|| Timers.IsTimerActive(FadeTimer))
	{
		return; // 定时器在跑（正常重构造），不重置计时
	}
	if (bFading)
	{
		// 析构清过淡出定时器：从当前透明度继续淡完再续播。
		Timers.SetTimer(FadeTimer, this,
			&ULDToastWidget::HandleFadeStep,
			FadeStepIntervalSeconds, true);
	}
	else
	{
		ArmHoldTimer();
	}
}

void ULDToastWidget::SetSuspended(bool bInSuspended)
{
	if (bSuspended == bInSuspended) return;
	bSuspended = bInSuspended;
	ApplyMessageAndVisibility();
}

void ULDToastWidget::ApplyMessageAndVisibility()
{
	if (ToastText)
	{
		ToastText->SetText(CurrentMessage);
		ToastText->SetColorAndOpacity(FSlateColor(
			CurrentStyle == ELDToastStyle::Urgent
				? LDUIColors::LowWarning
				: LDUIColors::PaperText));
	}
	// 根 HitTestInvisible：整条不吃触摸；隐藏时 Collapsed 不占屏。
	SetVisibility(bShowing && !bSuspended
		? ESlateVisibility::HitTestInvisible
		: ESlateVisibility::Collapsed);
	SetRenderOpacity(CurrentOpacity);
}

void ULDToastWidget::HandleHoldExpired()
{
	if (!bShowing) return;
	if (FadeOutSeconds <= 0.f)
	{
		FinishCurrentAndAdvance(); // 无淡出：直接续播队首或收起
		return;
	}
	if (UWorld* World = GetWorld())
	{
		bFading = true;
		World->GetTimerManager().SetTimer(FadeTimer, this,
			&ULDToastWidget::HandleFadeStep,
			FadeStepIntervalSeconds, true);
	}
	else
	{
		FinishCurrentAndAdvance();
	}
}

void ULDToastWidget::HandleFadeStep()
{
	if (!bShowing)
	{
		ClearTimers();
		return;
	}
	CurrentOpacity -= FadeStepIntervalSeconds / FMath::Max(FadeOutSeconds, 0.01f);
	if (CurrentOpacity <= 0.f)
	{
		// 淡完续播队首（StartToast 复位透明度）；队列空则
		// 收起整条（Collapsed）。
		FinishCurrentAndAdvance();
		return;
	}
	SetRenderOpacity(CurrentOpacity);
}

void ULDToastWidget::ClearTimers()
{
	if (UWorld* World = GetWorld())
	{
		World->GetTimerManager().ClearTimer(HoldTimer);
		World->GetTimerManager().ClearTimer(FadeTimer);
	}
}

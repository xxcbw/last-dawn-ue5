#include "UI/LDBossHealthWidget.h"
#include "Combat/LDBossCharacter.h"
#include "Blueprint/WidgetTree.h"
#include "Components/Border.h"
#include "Components/HorizontalBox.h"
#include "Components/HorizontalBoxSlot.h"
#include "Components/Overlay.h"
#include "Components/OverlaySlot.h"
#include "Components/SizeBox.h"
#include "Components/TextBlock.h"
#include "Components/VerticalBox.h"
#include "Components/VerticalBoxSlot.h"
#include "Engine/World.h"
#include "Styling/SlateColor.h"
#include "Styling/SlateTypes.h"
#include "TimerManager.h"

namespace
{
	// 白条追赶步进间隔（秒）：0.05 一步肉眼顺滑，定时器只在
	// 白条追赶的零点几秒内运行，不常驻（手机架构口径）。
	constexpr float GhostStepIntervalSeconds = 0.05f;
	// 血条槽底色（比面板更暗一档，红条/白条都压得住）。
	const FLinearColor BarTrackColor(0.050f, 0.045f, 0.040f, 0.85f);
	// 延迟白条色：纸黄半透明（与 PaperText 同色系，不用纯白
	// 避免鲜艳网游感）。
	const FLinearColor GhostColor(0.850f, 0.800f, 0.680f, 0.55f);
	// 低血阈值：<=25% 红条转 LowWarning（静默提亮不闪烁）。
	constexpr float LowHealthFraction = 0.25f;

	void ApplyFontSize(UTextBlock* Text, float Size)
	{
		if (!Text || Size <= 0.f) return;
		FSlateFontInfo Font = Text->GetFont();
		Font.Size = Size;
		Text->SetFont(Font);
	}

	// 条体比例落法：Border 全宽 + RenderScale.x，枢轴钉左缘。
	// 与控件实际宽度无关，WBP 改宽不用改代码；布局不重排，
	// 只改渲染变换（血量事件频率下零布局开销）。
	void SetBarFraction(UBorder* Bar, float Fraction)
	{
		if (!Bar) return;
		Bar->SetRenderTransformPivot(FVector2D(0.f, 0.5f));
		Bar->SetRenderScale(FVector2D(FMath::Clamp(Fraction, 0.f, 1.f), 1.f));
	}
}

void ULDBossHealthWidget::NativeConstruct()
{
	Super::NativeConstruct();
	BuildFallbackIfNeeded();
	// 构造前可能已 BindToBoss 并刷过缓存（HUD 先绑后上屏），
	// 当时控件不存在、落字被跳过但脏缓存已更新；此处清脏
	// 缓存强制把名称/血量真正落到控件上（同任务追踪口径）。
	AppliedName = FText::GetEmpty();
	AppliedPhase = FText::GetEmpty();
	AppliedHealth = FText::GetEmpty();
	AppliedFraction = -1.f;
	AppliedGhostFraction = -1.f;
	ApplyDisplay();
}

void ULDBossHealthWidget::NativeDestruct()
{
	ClearGhostTimers();
	UnbindBoss();
	Super::NativeDestruct();
}

void ULDBossHealthWidget::BuildFallbackIfNeeded()
{
	if (NameText && HealthBar) return; // WBP 已绑，设计器布局优先
	if (!WidgetTree) return;

	// C++ 兜底：半透明炭黑褐面板 + 名称/阶段一行 + 血条一行，
	// 与 Toast/任务追踪同配色同口径；脏污纸质贴图在 WBP 里
	// 换 Brush。整条 HitTestInvisible，不吃触摸。
	BossBorder = WidgetTree->ConstructWidget<UBorder>(
		UBorder::StaticClass(), TEXT("BossBorder"));
	BossBorder->SetBrushColor(LDUIColors::PanelDarkStrong);
	BossBorder->SetPadding(FMargin(24.f, 10.f));
	BossBorder->SetVisibility(ESlateVisibility::HitTestInvisible);

	UVerticalBox* Box = WidgetTree->ConstructWidget<UVerticalBox>(
		UVerticalBox::StaticClass(), TEXT("BossBox"));
	BossBorder->SetContent(Box);

	// 名称行：Boss 名居左占满，阶段居右。
	UHorizontalBox* Header = WidgetTree->ConstructWidget<UHorizontalBox>(
		UHorizontalBox::StaticClass(), TEXT("BossHeader"));
	if (UVerticalBoxSlot* S = Box->AddChildToVerticalBox(Header))
	{
		S->SetPadding(FMargin(0.f));
	}

	NameText = WidgetTree->ConstructWidget<UTextBlock>(
		UTextBlock::StaticClass(), TEXT("NameText"));
	NameText->SetColorAndOpacity(FSlateColor(LDUIColors::PaperText));
	NameText->SetVisibility(ESlateVisibility::HitTestInvisible);
	ApplyFontSize(NameText, NameFontSize);
	if (UHorizontalBoxSlot* S = Header->AddChildToHorizontalBox(NameText))
	{
		S->SetSize(FSlateChildSize(ESlateSizeRule::Fill));
		S->SetHorizontalAlignment(HAlign_Left);
		S->SetVerticalAlignment(VAlign_Center);
	}

	PhaseText = WidgetTree->ConstructWidget<UTextBlock>(
		UTextBlock::StaticClass(), TEXT("PhaseText"));
	PhaseText->SetColorAndOpacity(FSlateColor(LDUIColors::AshYellow));
	PhaseText->SetJustification(ETextJustify::Right);
	PhaseText->SetVisibility(ESlateVisibility::HitTestInvisible);
	ApplyFontSize(PhaseText, PhaseFontSize);
	if (UHorizontalBoxSlot* S = Header->AddChildToHorizontalBox(PhaseText))
	{
		S->SetSize(FSlateChildSize(ESlateSizeRule::Automatic));
		S->SetHorizontalAlignment(HAlign_Right);
		S->SetVerticalAlignment(VAlign_Center);
	}

	// 血条行：槽底 + 白条 + 红条三层 Overlay，数值字压在正中。
	// SizeBox 定高 30，宽度随面板（HUD 给 1200 减内边距）。
	USizeBox* BarSize = WidgetTree->ConstructWidget<USizeBox>(
		USizeBox::StaticClass(), TEXT("BossBarSize"));
	BarSize->SetHeightOverride(30.f);
	if (UVerticalBoxSlot* S = Box->AddChildToVerticalBox(BarSize))
	{
		S->SetPadding(FMargin(0.f, 6.f, 0.f, 0.f));
	}

	UOverlay* BarOverlay = WidgetTree->ConstructWidget<UOverlay>(
		UOverlay::StaticClass(), TEXT("BossBarOverlay"));
	BarSize->SetContent(BarOverlay);

	UBorder* Track = WidgetTree->ConstructWidget<UBorder>(
		UBorder::StaticClass(), TEXT("BossBarTrack"));
	Track->SetBrushColor(BarTrackColor);
	Track->SetVisibility(ESlateVisibility::HitTestInvisible);
	if (UOverlaySlot* S = BarOverlay->AddChildToOverlay(Track))
	{
		S->SetHorizontalAlignment(HAlign_Fill);
		S->SetVerticalAlignment(VAlign_Fill);
	}

	GhostBar = WidgetTree->ConstructWidget<UBorder>(
		UBorder::StaticClass(), TEXT("GhostBar"));
	GhostBar->SetBrushColor(GhostColor);
	GhostBar->SetVisibility(ESlateVisibility::HitTestInvisible);
	if (UOverlaySlot* S = BarOverlay->AddChildToOverlay(GhostBar))
	{
		S->SetHorizontalAlignment(HAlign_Fill);
		S->SetVerticalAlignment(VAlign_Fill);
	}

	HealthBar = WidgetTree->ConstructWidget<UBorder>(
		UBorder::StaticClass(), TEXT("HealthBar"));
	HealthBar->SetBrushColor(
		LDUIColors::SurvivalColor(ELDSurvivalStat::Health));
	HealthBar->SetVisibility(ESlateVisibility::HitTestInvisible);
	if (UOverlaySlot* S = BarOverlay->AddChildToOverlay(HealthBar))
	{
		S->SetHorizontalAlignment(HAlign_Fill);
		S->SetVerticalAlignment(VAlign_Fill);
	}

	HealthText = WidgetTree->ConstructWidget<UTextBlock>(
		UTextBlock::StaticClass(), TEXT("HealthText"));
	HealthText->SetColorAndOpacity(FSlateColor(LDUIColors::PaperText));
	HealthText->SetJustification(ETextJustify::Center);
	HealthText->SetVisibility(ESlateVisibility::HitTestInvisible);
	ApplyFontSize(HealthText, HealthFontSize);
	if (UOverlaySlot* S = BarOverlay->AddChildToOverlay(HealthText))
	{
		S->SetHorizontalAlignment(HAlign_Center);
		S->SetVerticalAlignment(VAlign_Center);
	}

	WidgetTree->RootWidget = BossBorder;
}

void ULDBossHealthWidget::BindToBoss(ALDBossCharacter* InBoss)
{
	if (Boss.Get() == InBoss && InBoss)
	{
		// 同 Boss 重复绑定（HUD 扫描补绑/脱战后重新接战）：
		// 不重复绑委托，拉最新状态并恢复显示。
		Refresh();
		ShowBossBar();
		return;
	}
	UnbindBoss();
	ClearGhostTimers();
	Boss = InBoss;
	bEngaged = false;
	if (InBoss)
	{
		InBoss->OnHealthChanged.AddUniqueDynamic(
			this, &ULDBossHealthWidget::HandleHealthChanged);
		InBoss->OnPhaseChanged.AddUniqueDynamic(
			this, &ULDBossHealthWidget::HandlePhaseChanged);
		InBoss->OnBossDefeated.AddUniqueDynamic(
			this, &ULDBossHealthWidget::HandleBossDefeated);
		// 绑定即接战显示（已死保持隐藏，见 ShowBossBar 守卫）；
		// 先拉状态再显示，首帧就是真实血量不是满条闪一下。
		Refresh();
		ShowBossBar();
	}
	else
	{
		ApplyVisibility();
	}
}

void ULDBossHealthWidget::ShowBossBar()
{
	ALDBossCharacter* B = Boss.Get();
	if (!B || B->GetBossHealth() <= 0.f)
	{
		return; // 未绑定/已死不显示（死亡隐藏口径不被误调顶开）
	}
	bEngaged = true;
	ApplyDisplay();
}

void ULDBossHealthWidget::HideBossBar()
{
	// 脱战隐藏：保留绑定与缓存，白条定时器一并停（隐藏期间
	// 不跑表现定时器；再显示时 Refresh 会把白条对齐红条）。
	bEngaged = false;
	ClearGhostTimers();
	GhostFraction = CachedMaxHealth > 0.f
		? FMath::Clamp(CachedHealth / CachedMaxHealth, 0.f, 1.f) : 0.f;
	ApplyVisibility();
}

void ULDBossHealthWidget::Refresh()
{
	ALDBossCharacter* B = Boss.Get();
	if (!B)
	{
		ApplyVisibility();
		return;
	}
	CachedName = B->GetBossDisplayName();
	CachedPhaseIndex = B->CurrentPhaseIndex;
	CachedTotalPhases = B->GetTotalPhases();
	// Refresh 是对齐口：白条直接对齐当前血量，不演受伤滞后
	// （受伤滞后只走 OnHealthChanged 事件路径）。
	ClearGhostTimers();
	CachedHealth = B->GetBossHealth();
	CachedMaxHealth = B->GetBossMaxHealth();
	GhostFraction = CachedMaxHealth > 0.f
		? FMath::Clamp(CachedHealth / CachedMaxHealth, 0.f, 1.f) : 0.f;
	ApplyDisplay();
}

void ULDBossHealthWidget::SetSuspended(bool bInSuspended)
{
	if (bSuspended == bInSuspended) return;
	bSuspended = bInSuspended;
	ApplyVisibility();
}

void ULDBossHealthWidget::HandleHealthChanged(float Health, float MaxHealth)
{
	SetHealthCache(Health, MaxHealth);
	ApplyDisplay();
}

void ULDBossHealthWidget::HandlePhaseChanged(int32 PhaseIndex, int32 TotalPhases)
{
	CachedPhaseIndex = PhaseIndex;
	CachedTotalPhases = TotalPhases;
	// 阶段切换时名称可能随数据变化（阶段名未做，先重拉显示名
	// 防数据热改后对不上）；血量以 OnHealthChanged 为准不重拉。
	if (ALDBossCharacter* B = Boss.Get())
	{
		CachedName = B->GetBossDisplayName();
	}
	ApplyDisplay();
}

void ULDBossHealthWidget::HandleBossDefeated()
{
	// 死亡自动隐藏并解绑：尸体回池复用是新一条命，由 HUD
	// 重新扫描 BindToBoss 显示，不让旧绑定串台。
	bEngaged = false;
	ClearGhostTimers();
	UnbindBoss();
	Boss.Reset();
	ApplyVisibility();
}

void ULDBossHealthWidget::SetHealthCache(float InHealth, float InMaxHealth)
{
	const float OldFraction = CachedMaxHealth > 0.f
		? FMath::Clamp(CachedHealth / CachedMaxHealth, 0.f, 1.f) : 0.f;
	CachedHealth = FMath::Max(InHealth, 0.f);
	CachedMaxHealth = FMath::Max(InMaxHealth, 0.f);
	const float NewFraction = CachedMaxHealth > 0.f
		? FMath::Clamp(CachedHealth / CachedMaxHealth, 0.f, 1.f) : 0.f;

	if (NewFraction >= OldFraction || CachedHealth <= 0.f)
	{
		// 回血/重置（ResetForRaid 回满广播）或死亡归零：白条
		// 直接跟上/清零，不滞后、不留残影定时器。
		ClearGhostTimers();
		GhostFraction = NewFraction;
		return;
	}
	// 受伤下降：白条停在受伤前的位置（连打时取更高者，不被
	// 后续小伤拉低），延迟后定时器步进追赶红条。隐藏/挂起
	// 时不演白条（脱战 DoT 不起定时器），直接对齐。
	if (!bEngaged || bSuspended)
	{
		GhostFraction = NewFraction;
		return;
	}
	GhostFraction = FMath::Max(GhostFraction, OldFraction);
	if (UWorld* World = GetWorld())
	{
		FTimerManager& Timers = World->GetTimerManager();
		// 已在追赶中则不重置延迟（连打时白条持续追赶，不被
		// 每一下新伤无限推迟）；仅静止时起延迟定时器。
		if (!Timers.IsTimerActive(GhostDrainTimer)
			&& !Timers.IsTimerActive(GhostDelayTimer))
		{
			Timers.SetTimer(GhostDelayTimer, this,
				&ULDBossHealthWidget::HandleGhostDelayExpired,
				FMath::Max(GhostDelaySeconds, 0.01f), false);
		}
	}
	else
	{
		GhostFraction = NewFraction; // 无世界（构造前）不对齐会卡残影
	}
}

void ULDBossHealthWidget::HandleGhostDelayExpired()
{
	if (UWorld* World = GetWorld())
	{
		World->GetTimerManager().SetTimer(GhostDrainTimer, this,
			&ULDBossHealthWidget::HandleGhostDrainStep,
			GhostStepIntervalSeconds, true);
	}
}

void ULDBossHealthWidget::HandleGhostDrainStep()
{
	const float Target = CachedMaxHealth > 0.f
		? FMath::Clamp(CachedHealth / CachedMaxHealth, 0.f, 1.f) : 0.f;
	GhostFraction = FMath::Max(Target,
		GhostFraction - GhostDrainPerSecond * GhostStepIntervalSeconds);
	ApplyDisplay();
	if (GhostFraction <= Target)
	{
		ClearGhostTimers(); // 追平即停，静止零开销
	}
}

void ULDBossHealthWidget::ApplyDisplay()
{
	BuildFallbackIfNeeded();

	const float Fraction = CachedMaxHealth > 0.f
		? FMath::Clamp(CachedHealth / CachedMaxHealth, 0.f, 1.f) : 0.f;
	const bool bLow = Fraction <= LowHealthFraction && CachedHealth > 0.f;

	if (NameText && !AppliedName.EqualTo(CachedName))
	{
		AppliedName = CachedName;
		NameText->SetText(CachedName);
	}
	// 阶段文本：单阶段 Boss 不显示「阶段 1/1」占位噪音。
	const FText Phase = CachedTotalPhases > 1
		? FText::Format(NSLOCTEXT("LastDawnUI", "BossPhase", "阶段 {0}/{1}"),
			FText::AsNumber(CachedPhaseIndex + 1),
			FText::AsNumber(CachedTotalPhases))
		: FText::GetEmpty();
	if (PhaseText && !AppliedPhase.EqualTo(Phase))
	{
		AppliedPhase = Phase;
		PhaseText->SetText(Phase);
	}
	const FText Health = FText::Format(
		NSLOCTEXT("LastDawnUI", "BossHealth", "{0} / {1}"),
		FText::AsNumber(FMath::CeilToInt(CachedHealth)),
		FText::AsNumber(FMath::CeilToInt(CachedMaxHealth)));
	if (HealthText && !AppliedHealth.EqualTo(Health))
	{
		AppliedHealth = Health;
		HealthText->SetText(Health);
	}
	if (FMath::Abs(Fraction - AppliedFraction) > 0.0001f || bLow != bAppliedLow)
	{
		AppliedFraction = Fraction;
		bAppliedLow = bLow;
		SetBarFraction(HealthBar, Fraction);
		if (HealthBar)
		{
			HealthBar->SetBrushColor(bLow
				? LDUIColors::LowWarning
				: LDUIColors::SurvivalColor(ELDSurvivalStat::Health));
		}
	}
	if (FMath::Abs(GhostFraction - AppliedGhostFraction) > 0.0001f)
	{
		AppliedGhostFraction = GhostFraction;
		SetBarFraction(GhostBar, GhostFraction);
	}
	ApplyVisibility();
}

void ULDBossHealthWidget::ApplyVisibility()
{
	// 根 HitTestInvisible：整条不吃触摸；隐藏时 Collapsed 不占屏。
	SetVisibility(bEngaged && !bSuspended && Boss.IsValid()
		? ESlateVisibility::HitTestInvisible
		: ESlateVisibility::Collapsed);
}

void ULDBossHealthWidget::UnbindBoss()
{
	if (ALDBossCharacter* B = Boss.Get())
	{
		B->OnHealthChanged.RemoveDynamic(
			this, &ULDBossHealthWidget::HandleHealthChanged);
		B->OnPhaseChanged.RemoveDynamic(
			this, &ULDBossHealthWidget::HandlePhaseChanged);
		B->OnBossDefeated.RemoveDynamic(
			this, &ULDBossHealthWidget::HandleBossDefeated);
	}
}

void ULDBossHealthWidget::ClearGhostTimers()
{
	if (UWorld* World = GetWorld())
	{
		World->GetTimerManager().ClearTimer(GhostDelayTimer);
		World->GetTimerManager().ClearTimer(GhostDrainTimer);
	}
}

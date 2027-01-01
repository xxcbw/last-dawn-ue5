#include "UI/LDTouchButtonWidget.h"
#include "Audio/LDAudioManager.h"
#include "Styling/SlateColor.h"
#include "Blueprint/WidgetTree.h"
#include "Components/Button.h"
#include "Components/TextBlock.h"
#include "Components/ProgressBar.h"
#include "TimerManager.h"
#include "Engine/World.h"

void ULDTouchButtonWidget::NativeConstruct()
{
	Super::NativeConstruct();

	if (!TouchButton && WidgetTree)
	{
		// C++ 兜底：半透明炭黑圆钮感（正式脏污金属边框/图标在 WBP）。
		TouchButton = WidgetTree->ConstructWidget<UButton>(UButton::StaticClass(), TEXT("TouchButton"));
		TouchButton->SetBackgroundColor(LDUIColors::ButtonNormal);
		if (!LabelText)
		{
			LabelText = WidgetTree->ConstructWidget<UTextBlock>(UTextBlock::StaticClass(), TEXT("LabelText"));
			LabelText->SetJustification(ETextJustify::Center);
			LabelText->SetColorAndOpacity(FSlateColor(LDUIColors::PaperText));
			TouchButton->SetContent(LabelText);
		}
		WidgetTree->RootWidget = TouchButton;
	}

	if (TouchButton)
	{
		TouchButton->OnPressed.AddUniqueDynamic(this, &ULDTouchButtonWidget::HandlePressed);
		TouchButton->OnReleased.AddUniqueDynamic(this, &ULDTouchButtonWidget::HandleReleased);
	}
	if (LabelText && !Label.IsEmpty())
	{
		LabelText->SetText(Label);
	}
	ApplyVisualState();
}

void ULDTouchButtonWidget::NativeDestruct()
{
	if (UWorld* World = GetWorld())
	{
		World->GetTimerManager().ClearTimer(LongPressTimer);
	}
	// 销毁时若正按住（如切场景），补发松开，避免疾跑/瞄准状态卡死。
	if (bHeld)
	{
		bHeld = false;
		OnButtonReleased.Broadcast(Action);
	}
	Super::NativeDestruct();
}

void ULDTouchButtonWidget::SetActionAndLabel(ELDCombatAction InAction, const FText& InLabel)
{
	Action = InAction;
	Label = InLabel;
	if (LabelText)
	{
		LabelText->SetText(Label);
	}
}

void ULDTouchButtonWidget::HandlePressed()
{
	if (bHeld) return;
	bHeld = true;
	// HUD 战斗按钮统一点击音：接在按钮基类一处，全部常驻战斗按钮
	// （攻击/疾跑/瞄准等）按下即有触感反馈，不逐个 widget 撒调用。
	// 只在按下沿播（长按/松开不播），管理器侧 50ms 节流防连点刷屏；
	// 攻击键与武器开火声是两层（按键反馈 vs 武器声），不算双播。
	if (ULDAudioManager* Audio = ULDAudioManager::Get(this))
	{
		Audio->PlayUIClick();
	}
	bLongPressFired = false;
	ApplyVisualState();
	OnButtonPressed.Broadcast(Action);

	if (UWorld* World = GetWorld())
	{
		World->GetTimerManager().SetTimer(LongPressTimer, this,
			&ULDTouchButtonWidget::FireLongPress, LongPressSeconds, false);
	}
}

void ULDTouchButtonWidget::HandleReleased()
{
	if (!bHeld) return;
	bHeld = false;
	if (UWorld* World = GetWorld())
	{
		World->GetTimerManager().ClearTimer(LongPressTimer);
	}
	ApplyVisualState();
	OnButtonReleased.Broadcast(Action);
}

void ULDTouchButtonWidget::FireLongPress()
{
	if (!bHeld || bLongPressFired) return;
	bLongPressFired = true;
	OnButtonLongPress.Broadcast(Action);
}

void ULDTouchButtonWidget::SetCooldownRatio(float Ratio)
{
	Ratio = FMath::Clamp(Ratio, 0.f, 1.f);
	if (CachedCooldownRatio >= 0.f && FMath::Abs(Ratio - CachedCooldownRatio) < 0.01f)
	{
		return; // 脏刷新：变化太小不重绘
	}
	CachedCooldownRatio = Ratio;
	if (CooldownBar)
	{
		CooldownBar->SetPercent(Ratio);
		CooldownBar->SetVisibility(Ratio >= 1.f ? ESlateVisibility::Collapsed
												: ESlateVisibility::HitTestInvisible);
	}
}

void ULDTouchButtonWidget::SetButtonEnabled(bool bEnabled)
{
	if (TouchButton)
	{
		TouchButton->SetIsEnabled(bEnabled);
	}
	if (!bEnabled && bHeld)
	{
		HandleReleased();
	}
	ApplyVisualState();
}

void ULDTouchButtonWidget::ApplyVisualState()
{
	if (!TouchButton) return;
	const bool bEnabled = TouchButton->GetIsEnabled();
	TouchButton->SetBackgroundColor(!bEnabled ? LDUIColors::ButtonDisabled
		: bHeld ? LDUIColors::ButtonPressed
				: LDUIColors::ButtonNormal);
}

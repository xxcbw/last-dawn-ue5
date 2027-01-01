#pragma once
#include "CoreMinimal.h"
#include "Blueprint/UserWidget.h"
#include "UI/LDUICommon.h"
#include "TimerManager.h"
#include "LDTouchButtonWidget.generated.h"

class UButton;
class UTextBlock;
class UImage;
class UProgressBar;

DECLARE_DYNAMIC_MULTICAST_DELEGATE_OneParam(FLDOnCombatButtonEvent, ELDCombatAction, Action);

// 战斗触屏按钮（攻击/瞄准/跳跃/疾跑/采集/手电共用一个基类）。
// 硬规格：主界面常驻（由 ULDTouchHUDWidget 锚右下），绝不进收纳盒。
// 事件：按下 / 松开 / 长按（默认 0.35s，只在按住期间起定时器，无 Tick）。
// 多点触控：每个按钮独立吃自己的指针，可与摇杆、视角滑动同时按
// （如按住瞄准 + 另一指滑视角、按住疾跑 + 摇杆推满）。
// 冷却显示脏刷新：SetCooldownRatio 变化 <1% 不重绘。
//
// WBP 子类可选绑定：TouchButton(Button)/LabelText(TextBlock)/
// IconImage(Image)/CooldownBar(ProgressBar)。不绑则 C++ 兜底生成
// 半透明炭黑底 + 纸黄字标签，锈橙按下态；脏污金属边框贴图在 WBP 换。
// ⚠️ 未编译验证（本机无 UE 环境）。
UCLASS(Blueprintable)
class LASTDAWN_API ULDTouchButtonWidget : public UUserWidget
{
	GENERATED_BODY()
public:
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "LastDawn|UI")
	ELDCombatAction Action = ELDCombatAction::Attack;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "LastDawn|UI")
	FText Label;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "LastDawn|UI", meta = (ClampMin = "0.05"))
	float LongPressSeconds = 0.35f;

	UPROPERTY(BlueprintAssignable, Category = "LastDawn|UI")
	FLDOnCombatButtonEvent OnButtonPressed;

	UPROPERTY(BlueprintAssignable, Category = "LastDawn|UI")
	FLDOnCombatButtonEvent OnButtonReleased;

	UPROPERTY(BlueprintAssignable, Category = "LastDawn|UI")
	FLDOnCombatButtonEvent OnButtonLongPress;

	UFUNCTION(BlueprintCallable, Category = "LastDawn|UI")
	void SetActionAndLabel(ELDCombatAction InAction, const FText& InLabel);

	// 冷却/蓄力比例 0..1（1=可用）。脏刷新，武器系统调用。
	UFUNCTION(BlueprintCallable, Category = "LastDawn|UI")
	void SetCooldownRatio(float Ratio);

	UFUNCTION(BlueprintCallable, Category = "LastDawn|UI")
	void SetButtonEnabled(bool bEnabled);

	UFUNCTION(BlueprintPure, Category = "LastDawn|UI")
	bool IsHeld() const { return bHeld; }

protected:
	virtual void NativeConstruct() override;
	virtual void NativeDestruct() override;

	UPROPERTY(meta = (BindWidgetOptional))
	TObjectPtr<UButton> TouchButton;

	UPROPERTY(meta = (BindWidgetOptional))
	TObjectPtr<UTextBlock> LabelText;

	UPROPERTY(meta = (BindWidgetOptional))
	TObjectPtr<UImage> IconImage;

	UPROPERTY(meta = (BindWidgetOptional))
	TObjectPtr<UProgressBar> CooldownBar;

private:
	UFUNCTION() void HandlePressed();
	UFUNCTION() void HandleReleased();
	void FireLongPress();
	void ApplyVisualState();

	bool bHeld = false;
	bool bLongPressFired = false;
	float CachedCooldownRatio = -1.f;
	FTimerHandle LongPressTimer;
};

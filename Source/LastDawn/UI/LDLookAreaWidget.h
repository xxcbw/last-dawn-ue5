#pragma once
#include "CoreMinimal.h"
#include "Blueprint/UserWidget.h"
#include "LDLookAreaWidget.generated.h"

DECLARE_DYNAMIC_MULTICAST_DELEGATE_TwoParams(FLDOnLookDelta, float, YawDelta, float, PitchDelta);

// 右半屏视角滑动区：透明、全屏右半、Z 序最低。
// 硬规格落实：
// - 战斗按钮/物品栏/收纳盒 Z 序都高于本区，落在按钮上的手指归按钮，
//   其余右半屏拖动转视角；按住瞄准的同时另一指滑视角靠多点触控
//   PointerIndex 区分，互不抢；
// - 本区不画任何东西（透明底只为吃触摸），不挡屏；
// - 输出已乘灵敏度的轴增量，直接喂 ALDPlayerCharacter::TouchLook。
// 无 Tick。PIE 鼠标左键拖动可测（真机验收须真实触摸）。
// ⚠️ 未编译验证（本机无 UE 环境）。
UCLASS(Blueprintable)
class LASTDAWN_API ULDLookAreaWidget : public UUserWidget
{
	GENERATED_BODY()
public:
	// 每设计单位滑动的轴增量。TouchLook 最终走 AddControllerYawInput，
	// 还会乘 PlayerController 的 InputYawScale(默认2.5)，故此处取小值；
	// 真机手感定版时与设置里的灵敏度滑杆一起调。
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "LastDawn|UI")
	float LookSensitivity = 0.045f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "LastDawn|UI")
	bool bInvertPitch = false;

	UPROPERTY(BlueprintAssignable, Category = "LastDawn|UI")
	FLDOnLookDelta OnLookDelta;

	UFUNCTION(BlueprintPure, Category = "LastDawn|UI")
	bool IsDragging() const { return ActivePointerIndex != INDEX_NONE; }

protected:
	virtual void NativeConstruct() override;
	virtual FReply NativeOnTouchStarted(const FGeometry& InGeometry, const FPointerEvent& InTouchEvent) override;
	virtual FReply NativeOnTouchMoved(const FGeometry& InGeometry, const FPointerEvent& InTouchEvent) override;
	virtual FReply NativeOnTouchEnded(const FGeometry& InGeometry, const FPointerEvent& InTouchEvent) override;
	virtual FReply NativeOnMouseButtonDown(const FGeometry& InGeometry, const FPointerEvent& InMouseEvent) override;
	virtual FReply NativeOnMouseMove(const FGeometry& InGeometry, const FPointerEvent& InMouseEvent) override;
	virtual FReply NativeOnMouseButtonUp(const FGeometry& InGeometry, const FPointerEvent& InMouseEvent) override;
	virtual void NativeOnMouseCaptureLost(const FCaptureLostEvent& CaptureLostEvent) override;

private:
	FReply BeginDrag(const FPointerEvent& Event);
	FReply UpdateDrag(const FPointerEvent& Event);
	FReply EndDrag(const FPointerEvent& Event);

	int32 ActivePointerIndex = INDEX_NONE;
	FVector2D LastScreenPos = FVector2D::ZeroVector;
};

#pragma once
#include "CoreMinimal.h"
#include "Blueprint/UserWidget.h"
#include "LDVirtualJoystickWidget.generated.h"

class UImage;
class UBorder;

DECLARE_DYNAMIC_MULTICAST_DELEGATE_OneParam(FLDOnJoystickMoved, FVector2D, MoveVector);
DECLARE_DYNAMIC_MULTICAST_DELEGATE(FLDOnJoystickReleased);

// 左虚拟摇杆（浮动原点）：左下触摸区内任意落指即为原点，拖动出方向。
// 输出 MoveVector：X=右移(-1..1)，Y=前进(-1..1)，已过死区并钳幅值，
// 直接喂 ALDPlayerCharacter::TouchMove(Y, X)。
// 多点触控：按 PointerIndex 锁定自己的手指，与右半屏视角/战斗按钮并行；
// 松开/捕获丢失必发 OnJoystickReleased，防角色自己走。
// 视觉脏刷新：摇杆头位移变化 <1 设计单位不更新 RenderTranslation。
// 无 Tick（HUD 在摇杆激活期逐帧转发 TouchMove，见 LDTouchHUDWidget）。
// PIE 鼠标左键可测同一路径（真机验收仍须真实触摸，桌面探针会假过）。
//
// WBP 可选绑定：BaseImage(Image)/KnobImage(Image)（脏污金属圈/锈钮贴图）。
// 不绑则 C++ 兜底半透明炭黑方块占位，位置逻辑一致。
// ⚠️ 未编译验证（本机无 UE 环境）。
UCLASS(Blueprintable)
class LASTDAWN_API ULDVirtualJoystickWidget : public UUserWidget
{
	GENERATED_BODY()
public:
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "LastDawn|UI", meta = (ClampMin = "0.0", ClampMax = "0.5"))
	float DeadZone = 0.12f;

	// 推满半径（设计单位）；HUD 按布局档设置（标准 170 / 紧凑 150）。
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "LastDawn|UI")
	float MaxRadius = 170.f;

	UPROPERTY(BlueprintAssignable, Category = "LastDawn|UI")
	FLDOnJoystickMoved OnJoystickMoved;

	UPROPERTY(BlueprintAssignable, Category = "LastDawn|UI")
	FLDOnJoystickReleased OnJoystickReleased;

	UFUNCTION(BlueprintPure, Category = "LastDawn|UI")
	bool IsActive() const { return ActivePointerIndex != INDEX_NONE; }

	UFUNCTION(BlueprintPure, Category = "LastDawn|UI")
	FVector2D GetMoveVector() const { return CurrentVector; }

protected:
	virtual void NativeConstruct() override;
	virtual FReply NativeOnTouchStarted(const FGeometry& InGeometry, const FPointerEvent& InTouchEvent) override;
	virtual FReply NativeOnTouchMoved(const FGeometry& InGeometry, const FPointerEvent& InTouchEvent) override;
	virtual FReply NativeOnTouchEnded(const FGeometry& InGeometry, const FPointerEvent& InTouchEvent) override;
	virtual FReply NativeOnMouseButtonDown(const FGeometry& InGeometry, const FPointerEvent& InMouseEvent) override;
	virtual FReply NativeOnMouseMove(const FGeometry& InGeometry, const FPointerEvent& InMouseEvent) override;
	virtual FReply NativeOnMouseButtonUp(const FGeometry& InGeometry, const FPointerEvent& InMouseEvent) override;
	virtual void NativeOnMouseCaptureLost(const FCaptureLostEvent& CaptureLostEvent) override;

	UPROPERTY(meta = (BindWidgetOptional)) TObjectPtr<UImage> BaseImage;
	UPROPERTY(meta = (BindWidgetOptional)) TObjectPtr<UImage> KnobImage;

private:
	FReply BeginDrag(const FGeometry& InGeometry, const FPointerEvent& Event);
	FReply UpdateDrag(const FGeometry& InGeometry, const FPointerEvent& Event);
	FReply EndDrag(const FPointerEvent& Event);
	void ResetStick(bool bBroadcast);
	void UpdateKnobVisual(const FVector2D& LocalOffset);

	int32 ActivePointerIndex = INDEX_NONE;
	FVector2D OriginLocal = FVector2D::ZeroVector;   // 落指原点（本控件本地坐标）
	FVector2D CurrentVector = FVector2D::ZeroVector; // X右 Y前
	FVector2D CachedKnobOffset = FVector2D(FLT_MAX, FLT_MAX);
};

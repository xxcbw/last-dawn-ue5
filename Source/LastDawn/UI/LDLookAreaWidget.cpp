#include "UI/LDLookAreaWidget.h"
#include "Blueprint/WidgetTree.h"
#include "Components/Border.h"
#include "InputCoreTypes.h"

void ULDLookAreaWidget::NativeConstruct()
{
	Super::NativeConstruct();
	if (WidgetTree && !WidgetTree->RootWidget)
	{
		// 全透明底：UMG 按几何命中、不按 Alpha 命中，alpha=0 仍吃触摸且不挡屏。
		UBorder* Root = WidgetTree->ConstructWidget<UBorder>(UBorder::StaticClass(), TEXT("LookRoot"));
		Root->SetBrushColor(FLinearColor(0.f, 0.f, 0.f, 0.f));
		WidgetTree->RootWidget = Root;
	}
}

FReply ULDLookAreaWidget::BeginDrag(const FPointerEvent& Event)
{
	if (IsDragging())
	{
		return FReply::Unhandled(); // 已有手指在转视角，第二指留给按钮
	}
	ActivePointerIndex = Event.GetPointerIndex();
	LastScreenPos = Event.GetScreenSpacePosition();
	return FReply::Handled().CaptureMouse(TakeWidget());
}

FReply ULDLookAreaWidget::UpdateDrag(const FPointerEvent& Event)
{
	if (Event.GetPointerIndex() != ActivePointerIndex)
	{
		return FReply::Unhandled();
	}
	const FVector2D Pos = Event.GetScreenSpacePosition();
	const FVector2D Delta = Pos - LastScreenPos;
	LastScreenPos = Pos;
	if (!Delta.IsNearlyZero(0.01f))
	{
		// 右滑右转、上滑上抬：Pitch 轴与 DefaultInput.ini 的 LookUp=-MouseY 一致。
		const float Yaw = Delta.X * LookSensitivity;
		const float Pitch = (bInvertPitch ? Delta.Y : -Delta.Y) * LookSensitivity;
		OnLookDelta.Broadcast(Yaw, Pitch);
	}
	return FReply::Handled();
}

FReply ULDLookAreaWidget::EndDrag(const FPointerEvent& Event)
{
	if (Event.GetPointerIndex() != ActivePointerIndex)
	{
		return FReply::Unhandled();
	}
	ActivePointerIndex = INDEX_NONE;
	return FReply::Handled().ReleaseMouseCapture();
}

FReply ULDLookAreaWidget::NativeOnTouchStarted(const FGeometry& /*G*/, const FPointerEvent& E)
{
	return BeginDrag(E);
}
FReply ULDLookAreaWidget::NativeOnTouchMoved(const FGeometry& /*G*/, const FPointerEvent& E)
{
	return UpdateDrag(E);
}
FReply ULDLookAreaWidget::NativeOnTouchEnded(const FGeometry& /*G*/, const FPointerEvent& E)
{
	return EndDrag(E);
}
FReply ULDLookAreaWidget::NativeOnMouseButtonDown(const FGeometry& /*G*/, const FPointerEvent& E)
{
	if (E.IsTouchEvent()) return FReply::Unhandled();
	return (E.GetEffectingButton() == EKeys::LeftMouseButton) ? BeginDrag(E)
															   : FReply::Unhandled();
}
FReply ULDLookAreaWidget::NativeOnMouseMove(const FGeometry& /*G*/, const FPointerEvent& E)
{
	return E.IsTouchEvent() ? FReply::Unhandled() : UpdateDrag(E);
}
FReply ULDLookAreaWidget::NativeOnMouseButtonUp(const FGeometry& /*G*/, const FPointerEvent& E)
{
	if (E.IsTouchEvent()) return FReply::Unhandled();
	return (E.GetEffectingButton() == EKeys::LeftMouseButton) ? EndDrag(E)
															   : FReply::Unhandled();
}
void ULDLookAreaWidget::NativeOnMouseCaptureLost(const FCaptureLostEvent& /*Event*/)
{
	ActivePointerIndex = INDEX_NONE;
}

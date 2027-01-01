#include "UI/LDVirtualJoystickWidget.h"
#include "UI/LDUICommon.h"
#include "Blueprint/WidgetTree.h"
#include "Components/Border.h"
#include "Components/CanvasPanel.h"
#include "Components/CanvasPanelSlot.h"
#include "InputCoreTypes.h"

void ULDVirtualJoystickWidget::NativeConstruct()
{
	Super::NativeConstruct();

	if (!BaseImage && !KnobImage && WidgetTree && !WidgetTree->RootWidget)
	{
		// C++ 兜底：透明底吃触摸 + 两块半透明占位（底盘/摇杆头）。
		// 正式版在 WBP 里用脏污金属圈贴图替换 BaseImage/KnobImage。
		UCanvasPanel* Root = WidgetTree->ConstructWidget<UCanvasPanel>(UCanvasPanel::StaticClass(), TEXT("StickRoot"));
		WidgetTree->RootWidget = Root;

		UBorder* Base = WidgetTree->ConstructWidget<UBorder>(UBorder::StaticClass(), TEXT("BasePlaceholder"));
		Base->SetBrushColor(FLinearColor(LDUIColors::PanelDark.R, LDUIColors::PanelDark.G,
			LDUIColors::PanelDark.B, 0.30f));
		Base->SetVisibility(ESlateVisibility::HitTestInvisible);
		if (UCanvasPanelSlot* S = Root->AddChildToCanvas(Base))
		{
			S->SetAnchors(FAnchors(0.f, 1.f, 0.f, 1.f));
			S->SetAlignment(FVector2D(0.5f, 0.5f));
			S->SetPosition(FVector2D(220.f, -220.f)); // 初始停靠位，落指后浮动跟随
			S->SetSize(FVector2D(MaxRadius * 2.f, MaxRadius * 2.f));
		}
		BaseImage = nullptr; // 占位 Border 不走 Image 路径，视觉跟随见下注
		// 注：兜底占位底盘固定停靠、不随落指浮动（仅占位）；
		// 浮动原点逻辑与输出向量不受影响，WBP 版按 OriginLocal 移底盘。
	}
}

FReply ULDVirtualJoystickWidget::BeginDrag(const FGeometry& InGeometry, const FPointerEvent& Event)
{
	if (IsActive())
	{
		return FReply::Unhandled(); // 已有一根手指在推，第二指不抢
	}
	ActivePointerIndex = Event.GetPointerIndex();
	OriginLocal = InGeometry.AbsoluteToLocal(Event.GetScreenSpacePosition());
	CurrentVector = FVector2D::ZeroVector;
	CachedKnobOffset = FVector2D(FLT_MAX, FLT_MAX);
	UpdateKnobVisual(FVector2D::ZeroVector);
	return FReply::Handled().CaptureMouse(TakeWidget());
}

FReply ULDVirtualJoystickWidget::UpdateDrag(const FGeometry& InGeometry, const FPointerEvent& Event)
{
	if (Event.GetPointerIndex() != ActivePointerIndex)
	{
		return FReply::Unhandled();
	}
	const FVector2D Local = InGeometry.AbsoluteToLocal(Event.GetScreenSpacePosition());
	FVector2D Delta = Local - OriginLocal; // 屏幕坐标：右+X，下+Y
	const float Len = Delta.Size();
	if (Len > MaxRadius)
	{
		Delta *= MaxRadius / Len;
	}
	UpdateKnobVisual(Delta);

	FVector2D Vec(Delta.X / MaxRadius, -Delta.Y / MaxRadius); // 转 X右 Y前
	const float Mag = Vec.Size();
	if (Mag < DeadZone)
	{
		Vec = FVector2D::ZeroVector;
	}
	else
	{
		// 死区外重新映射到 0..1，推满=1，避免起步跳变。
		Vec = Vec / Mag * FMath::Clamp((Mag - DeadZone) / (1.f - DeadZone), 0.f, 1.f);
	}
	if (!Vec.Equals(CurrentVector, 0.001f))
	{
		CurrentVector = Vec;
		OnJoystickMoved.Broadcast(CurrentVector);
	}
	return FReply::Handled();
}

FReply ULDVirtualJoystickWidget::EndDrag(const FPointerEvent& Event)
{
	if (Event.GetPointerIndex() != ActivePointerIndex)
	{
		return FReply::Unhandled();
	}
	ResetStick(true);
	return FReply::Handled().ReleaseMouseCapture();
}

void ULDVirtualJoystickWidget::ResetStick(bool bBroadcast)
{
	const bool bWasActive = IsActive();
	ActivePointerIndex = INDEX_NONE;
	CurrentVector = FVector2D::ZeroVector;
	UpdateKnobVisual(FVector2D::ZeroVector);
	if (bWasActive && bBroadcast)
	{
		OnJoystickReleased.Broadcast();
	}
}

void ULDVirtualJoystickWidget::UpdateKnobVisual(const FVector2D& LocalOffset)
{
	if (LocalOffset.Equals(CachedKnobOffset, 1.f))
	{
		return; // 脏刷新
	}
	CachedKnobOffset = LocalOffset;
	if (KnobImage)
	{
		KnobImage->SetRenderTranslation(LocalOffset);
	}
	// 注：底盘浮动跟随落指原点需 WBP 里把 BaseImage 锚点/停靠位与
	// OriginLocal 对齐后在蓝图里移（规格见 README）；C++ 兜底底盘固定停靠，
	// 不影响输出向量。
}

FReply ULDVirtualJoystickWidget::NativeOnTouchStarted(const FGeometry& G, const FPointerEvent& E)
{
	return BeginDrag(G, E);
}
FReply ULDVirtualJoystickWidget::NativeOnTouchMoved(const FGeometry& G, const FPointerEvent& E)
{
	return UpdateDrag(G, E);
}
FReply ULDVirtualJoystickWidget::NativeOnTouchEnded(const FGeometry& /*G*/, const FPointerEvent& E)
{
	return EndDrag(E);
}
FReply ULDVirtualJoystickWidget::NativeOnMouseButtonDown(const FGeometry& G, const FPointerEvent& E)
{
	if (E.IsTouchEvent()) return FReply::Unhandled(); // 触摸走 Touch 路径，防双发
	return (E.GetEffectingButton() == EKeys::LeftMouseButton) ? BeginDrag(G, E)
															   : FReply::Unhandled();
}
FReply ULDVirtualJoystickWidget::NativeOnMouseMove(const FGeometry& G, const FPointerEvent& E)
{
	return E.IsTouchEvent() ? FReply::Unhandled() : UpdateDrag(G, E);
}
FReply ULDVirtualJoystickWidget::NativeOnMouseButtonUp(const FGeometry& /*G*/, const FPointerEvent& E)
{
	if (E.IsTouchEvent()) return FReply::Unhandled();
	return (E.GetEffectingButton() == EKeys::LeftMouseButton) ? EndDrag(E)
															   : FReply::Unhandled();
}
void ULDVirtualJoystickWidget::NativeOnMouseCaptureLost(const FCaptureLostEvent& /*Event*/)
{
	ResetStick(true); // 捕获被系统抢走也必须停步
}

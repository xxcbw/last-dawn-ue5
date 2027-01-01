#pragma once
#include "CoreMinimal.h"
#include "Blueprint/UserWidget.h"
#include "UI/LDUICommon.h"
#include "LDHotbarSlotWidget.generated.h"

class UBorder;
class UImage;
class UTextBlock;
class UButton;

DECLARE_DYNAMIC_MULTICAST_DELEGATE_OneParam(FLDOnHotbarSlotEvent, int32, SlotIndex);
DECLARE_DYNAMIC_MULTICAST_DELEGATE_TwoParams(FLDOnHotbarSwapRequest, int32, FromIndex, int32, ToIndex);

// 快捷栏单格（《我的世界》式）：图标 + 数量角标 + 选中锈橙框 +
// 食物腐败小字（左下角，数据由 HUD 按新鲜度档位填 FreshnessLabel/
// FreshnessColor，口径同背包格：不新鲜病黄、腐败锈橙，新鲜/非
// 易腐/无数据不显示；小字 HitTestInvisible 不挡点选/拖拽）。
// 交互：点选；拖拽换位接口（NativeOnDragDetected/OnDrop，鼠标与
// 支持拖拽检测的触摸路径走 UMG DragDrop；纯触屏长按拖拽由
// RequestDragFromLongPress 触发同一套委托，见 README 待真机验证项）。
// 脏刷新：数据/选中态没变不重绘。无 Tick。
//
// WBP 可选绑定：SlotBorder(Border)/IconImage(Image)/CountText(TextBlock)/
// NameText(TextBlock)/FreshnessText(TextBlock)/SlotButton(Button)。
// 不绑则 C++ 兜底：
// 炭黑半透明格 + 锈边框（选中时锈橙加亮），脏污纸质贴图在 WBP 换。
// ⚠️ 未编译验证（本机无 UE 环境）。
UCLASS(Blueprintable)
class LASTDAWN_API ULDHotbarSlotWidget : public UUserWidget
{
	GENERATED_BODY()
public:
	UPROPERTY(BlueprintAssignable, Category = "LastDawn|UI")
	FLDOnHotbarSlotEvent OnSlotClicked;

	UPROPERTY(BlueprintAssignable, Category = "LastDawn|UI")
	FLDOnHotbarSlotEvent OnSlotDragStarted;

	// 把 From 格拖到本格放下时广播；真正交换数据由背包系统执行后回刷。
	UPROPERTY(BlueprintAssignable, Category = "LastDawn|UI")
	FLDOnHotbarSwapRequest OnSwapRequested;

	void InitSlot(int32 InIndex);
	int32 GetSlotIndex() const { return SlotIndex; }

	UFUNCTION(BlueprintCallable, Category = "LastDawn|UI")
	void SetSlotData(const FLDHotbarSlotData& InData, bool bForce = false);

	UFUNCTION(BlueprintCallable, Category = "LastDawn|UI")
	void SetSelected(bool bInSelected);

	UFUNCTION(BlueprintPure, Category = "LastDawn|UI")
	bool IsSelected() const { return bSelected; }

	UFUNCTION(BlueprintPure, Category = "LastDawn|UI")
	FLDHotbarSlotData GetSlotData() const { return Data; }

	// 长按拖拽入口（触屏）：由 HUD/背包界面长按手势调用，
	// 广播 OnSlotDragStarted，后续跟随/放下由调用方驱动 OnSwapRequested。
	UFUNCTION(BlueprintCallable, Category = "LastDawn|UI")
	void RequestDragFromLongPress();

protected:
	virtual void NativeConstruct() override;
	virtual void NativeOnDragDetected(const FGeometry& InGeometry, const FPointerEvent& InPointerEvent,
		UDragDropOperation*& OutOperation) override;
	virtual bool NativeOnDrop(const FGeometry& InGeometry, const FDragDropEvent& InDragDropEvent,
		UDragDropOperation* InOperation) override;
	virtual FReply NativeOnMouseButtonDown(const FGeometry& InGeometry, const FPointerEvent& InMouseEvent) override;

	UPROPERTY(meta = (BindWidgetOptional)) TObjectPtr<UBorder> SlotBorder;
	UPROPERTY(meta = (BindWidgetOptional)) TObjectPtr<UImage> IconImage;
	UPROPERTY(meta = (BindWidgetOptional)) TObjectPtr<UTextBlock> CountText;
	UPROPERTY(meta = (BindWidgetOptional)) TObjectPtr<UTextBlock> NameText;
	UPROPERTY(meta = (BindWidgetOptional)) TObjectPtr<UTextBlock> FreshnessText;
	UPROPERTY(meta = (BindWidgetOptional)) TObjectPtr<UButton> SlotButton;

private:
	UFUNCTION() void HandleClicked();
	void RefreshVisuals(bool bForce);

	int32 SlotIndex = -1;
	FLDHotbarSlotData Data;
	bool bSelected = false;
	bool bHasData = false;
};

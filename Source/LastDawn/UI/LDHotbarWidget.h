#pragma once
#include "CoreMinimal.h"
#include "Blueprint/UserWidget.h"
#include "UI/LDUICommon.h"
#include "LDHotbarWidget.generated.h"

class UHorizontalBox;
class ULDHotbarSlotWidget;

DECLARE_DYNAMIC_MULTICAST_DELEGATE_OneParam(FLDOnHotbarSelectionChanged, int32, SelectedIndex);
DECLARE_DYNAMIC_MULTICAST_DELEGATE_TwoParams(FLDOnHotbarSwap, int32, FromIndex, int32, ToIndex);

// 物品快捷栏：《我的世界》式横排格子，默认 8 格（沿 LDHUD.cpp 占位规格）。
// 硬规格：由 ULDTouchHUDWidget 锚在屏幕中间正下方，本控件只管格子本身。
// 脏刷新：SetSlots 逐格比较，没变的格子不重绘；选中切换只刷两格。
// 无 Tick。
//
// WBP 可选绑定：SlotBox(HorizontalBox)，且可在设计器里预放同数量
// ULDHotbarSlotWidget 子控件；不绑/数量不够则 C++ 自动补建。
// ⚠️ 未编译验证（本机无 UE 环境）。
UCLASS(Blueprintable)
class LASTDAWN_API ULDHotbarWidget : public UUserWidget
{
	GENERATED_BODY()
public:
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "LastDawn|UI", meta = (ClampMin = "1", ClampMax = "10"))
	int32 SlotCount = 8;

	// 格子控件类（WBP 子类换脏污边框贴图时指定；空=用 C++ 基类）
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "LastDawn|UI")
	TSubclassOf<ULDHotbarSlotWidget> SlotWidgetClass;

	UPROPERTY(BlueprintAssignable, Category = "LastDawn|UI")
	FLDOnHotbarSelectionChanged OnSelectionChanged;

	UPROPERTY(BlueprintAssignable, Category = "LastDawn|UI")
	FLDOnHotbarSwap OnSwapRequested;

	// 全量回刷（背包系统数据变化后调用）；内部逐格脏比较。
	UFUNCTION(BlueprintCallable, Category = "LastDawn|UI")
	void SetSlots(const TArray<FLDHotbarSlotData>& InSlots);

	UFUNCTION(BlueprintCallable, Category = "LastDawn|UI")
	void SetSlot(int32 Index, const FLDHotbarSlotData& InData);

	UFUNCTION(BlueprintCallable, Category = "LastDawn|UI")
	void SelectSlot(int32 Index);

	// 滚轮/手柄/快捷键切格（触屏点选走格子点击）。
	UFUNCTION(BlueprintCallable, Category = "LastDawn|UI")
	void CycleSelection(int32 Direction);

	UFUNCTION(BlueprintPure, Category = "LastDawn|UI")
	int32 GetSelectedIndex() const { return SelectedIndex; }

	UFUNCTION(BlueprintPure, Category = "LastDawn|UI")
	FLDHotbarSlotData GetSelectedSlotData() const;

	// 布局档切换时由 HUD 调用，改格子尺寸（标准 116 / 紧凑 96）。
	void ApplySlotSize(float SlotSize, float SlotGap);

protected:
	virtual void NativeConstruct() override;

	UPROPERTY(meta = (BindWidgetOptional))
	TObjectPtr<UHorizontalBox> SlotBox;

private:
	void EnsureSlots();
	UFUNCTION() void HandleSlotClicked(int32 Index);
	UFUNCTION() void HandleSwapRequested(int32 FromIndex, int32 ToIndex);

	UPROPERTY()
	TArray<TObjectPtr<ULDHotbarSlotWidget>> Slots;

	int32 SelectedIndex = 0;
	float CurrentSlotSize = 116.f;
	float CurrentSlotGap = 8.f;
};

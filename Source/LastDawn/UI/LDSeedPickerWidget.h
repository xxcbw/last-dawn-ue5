#pragma once
#include "CoreMinimal.h"
#include "Blueprint/UserWidget.h"
#include "LDSeedPickerWidget.generated.h"

class UBorder;
class UButton;
class UScrollBox;
class UTextBlock;
class UVerticalBox;

// 选种面板一个选项（集成方组装后传 ShowPicker）：种子物品 Id +
// 显示名 + 背包现有数量。DisplayName 留空时面板按物品表
// （LDItems::FindDef 内置默认表）自查，查不到回退 Id 文本，
// 集成方只填 Id/Count 也能用。DetailText 可选小字（如「收获
// 小麦 ×4」），留空不显示第二行。
USTRUCT(BlueprintType)
struct LASTDAWN_API FLDSeedPickerOption
{
	GENERATED_BODY()
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "LastDawn|UI")
	FName SeedItemId = NAME_None;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "LastDawn|UI")
	FText DisplayName;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "LastDawn|UI")
	int32 Count = 0;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "LastDawn|UI")
	FText DetailText;
};

// 玩家在选种面板点选了某种种子。面板广播前已自动关闭；
// 扣种子只在集成方收到本委托后走既有扣种 + TryPlantSeed，
// 面板本身绝不碰背包（取消/关闭同样不扣，见类注释）。
DECLARE_DYNAMIC_MULTICAST_DELEGATE_OneParam(FLDOnSeedChosen, FName, SeedItemId);
// 玩家点「取消」放弃播种（不扣种子、地块保持空地）。
// ClosePicker 程序化关闭不广播本委托，与玩家取消区分。
DECLARE_DYNAMIC_MULTICAST_DELEGATE(FLDOnSeedPickerCancelled);

// ============================================================================
// 播种选种面板（Docs/WheatPlanting.md §8）：空地块交互时背包
// 同时有多种可播种子才弹，轻量二选/多选，不打扰单种子玩家。
// 分流口径由集成方在 HandleCropPlantRequested 做（本控件只管
// 显示与回传选择）：
//   可播种子 0 种 -> 不弹面板，Toast GetNoSeedToastText()；
//   恰 1 种       -> 不弹面板，直接走既有扣种 + TryPlantSeed；
//   2 种及以上    -> ShowPicker(选项数组)，等 OnSeedChosen 后
//                    再扣种播种（失败全额退种口径不变），
//                    OnCancelled 则什么都不做。
// 「可播种子」= ALDCropPlot::GetRegisteredSeedItemIds() 登记表
// 内、且背包 CountItem > 0 的种子；选项顺序即按钮顺序，
// 集成方决定（如小麦在前沿旧优先序）。
//
// - 不扣种保证：本控件不引用背包/地块，取消、ClosePicker、
//   重复 ShowPicker 换选项都不产生任何扣费；只有玩家点选后
//   广播 OnSeedChosen(SeedItemId) 一次（广播前先关面板防连点
//   重复广播，集成方在委托里再开面板也安全）。
// - 布局避让（横屏全屏、设计 2772x1280）：面板居中偏上
//   （锚点正中、纵向偏移 -150），宽 780、高随选项数自适应
//   （封顶 820，超出选项区滚动）。右下战斗簇（距右约 624）
//   与底部中央物品栏（高约 156）都不与面板相交；根画布
//   SelfHitTestInvisible、文字 HitTestInvisible，只有面板
//   本体与按钮吃触摸，面板外触摸照常落到战斗钮/物品栏/
//   视角区。集成方 AddToViewport 建议 ZOrder 25（战斗 20
//   之上、收纳盒 30 之下，见 UI/LDUILayout.h Z 序）。
// - 触屏大按钮：每选项一行高 112（种子名 + 「×数量」，
//   DetailText 非空时加第二行小字），取消钮高 100；配色沿
//   UI/LDUICommon.h（炭黑面板 + 纸黄字，低饱和末世感）。
// - 事件驱动、无 Tick：只在 ShowPicker 时重建按钮行，
//   点选/取消即关。纯 C++ 自建布局，无 WBP 绑定依赖，
//   集成方 CreateWidget<ULDSeedPickerWidget> 后 AddToViewport
//   即可（默认 Collapsed，ShowPicker 才显示）。
// ⚠️ 未编译验证（本机无 UE 环境），真机触摸未验。
// ============================================================================
UCLASS(Blueprintable)
class LASTDAWN_API ULDSeedPickerWidget : public UUserWidget
{
	GENERATED_BODY()
public:
	UPROPERTY(BlueprintAssignable, Category = "LastDawn|UI")
	FLDOnSeedChosen OnSeedChosen;
	UPROPERTY(BlueprintAssignable, Category = "LastDawn|UI")
	FLDOnSeedPickerCancelled OnCancelled;

	// 打开选种面板。Options 先过滤：SeedItemId 为空、Count<=0
	// 的条目丢弃，同 Id 重复只留首条（数量以首条为准，集成方
	// 应传背包真值）。过滤后无有效选项返回 false 且不显示
	// （不广播任何委托，集成方按 0 种走 Toast）；>=1 返回 true
	// 并显示（恰 1 种时按口径集成方不应调用本函数，直接播种，
	// 本函数不强制拦截以免蓝图/调试路径被卡）。已打开时再次
	// 调用 = 换一批选项重新显示，不广播取消。
	UFUNCTION(BlueprintCallable, Category = "LastDawn|UI")
	bool ShowPicker(const TArray<FLDSeedPickerOption>& Options);

	// 程序化关闭（静默）：不广播 OnCancelled、不扣种子。
	// 集成方在地块失效/切场景/打开其他面板时调用；未打开时
	// 调用无动作。
	UFUNCTION(BlueprintCallable, Category = "LastDawn|UI")
	void ClosePicker();

	// 按玩家取消关闭：已打开才广播 OnCancelled 一次并关闭；
	// 未打开无动作。「取消」按钮走的就是本函数。
	UFUNCTION(BlueprintCallable, Category = "LastDawn|UI")
	void CancelPicker();

	UFUNCTION(BlueprintPure, Category = "LastDawn|UI")
	bool IsPickerOpen() const { return bIsOpen; }

	// 无可播种子时的 Toast 文案口径（集成方 0 种分支发，
	// 沿既有 HandleCropPlantRequested 文案逐字不变，来源
	// 明示：游商/补给箱得小麦种子、草药育种得作物种子）。
	UFUNCTION(BlueprintPure, Category = "LastDawn|UI")
	static FText GetNoSeedToastText();

protected:
	virtual void NativeConstruct() override;

private:
	// C++ 自建布局（根画布 + 居中偏上面板 + 标题 + 选项
	// 滚动区 + 取消钮），只建一次；选项行在 ShowPicker 重建。
	void BuildLayoutIfNeeded();
	// 按 CurrentOptions 重建选项按钮行并按行数定面板高
	void RebuildOptionButtons();
	// 关面板内部实现（隐藏 + 清按下记录），不广播委托
	void HidePanel();
	// 点选落定：先关面板再广播 OnSeedChosen（防连点/重入）
	void ChooseSeed(FName SeedItemId);

	// 动态按钮无载荷：OnPressed 时用 IsPressed 回查下标记下，
	// OnClicked 消费（同 LDTradeWidget/LDFastTravelWidget 口径）
	UFUNCTION() void HandleOptionPressed();
	UFUNCTION() void HandleOptionClicked();
	UFUNCTION() void HandleCancelClicked();

	UPROPERTY() TObjectPtr<UBorder> PanelBorder;
	UPROPERTY() TObjectPtr<UScrollBox> OptionScroll;
	UPROPERTY() TObjectPtr<UVerticalBox> OptionBox;
	UPROPERTY() TObjectPtr<UButton> CancelButton;
	UPROPERTY() TArray<TObjectPtr<UButton>> OptionButtons;
	// 当前展示的已过滤选项（与 OptionButtons 同下标对应）
	TArray<FLDSeedPickerOption> CurrentOptions;

	bool bIsOpen = false; // ShowPicker 可在 NativeConstruct 前调
	int32 PendingPressedIndex = -1;
};

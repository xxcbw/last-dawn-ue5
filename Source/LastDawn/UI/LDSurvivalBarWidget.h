#pragma once
#include "CoreMinimal.h"
#include "Blueprint/UserWidget.h"
#include "UI/LDUICommon.h"
#include "LDSurvivalBarWidget.generated.h"

class UProgressBar;
class UTextBlock;
class UImage;

// 单条生存数值条（生命/饱食/水分/体力/体温/感染各一）。
// 脏刷新：SetValue 内部比较缓存，比例变化 <0.1% 且显示整数不变时
// 直接返回，不 SetPercent、不改文本、不 Invalidate——绝不每帧重绘。
// 无 Tick。低值（≤25%）只在跨过阈值那一次换锈橙警示色，不闪烁不弹窗。
// 体温条两端危险：≤20%（失温扣血线）或 ≥75%（过热预警，早于 85
// 扣血线）同样换警示色，IsLow() 对体温即「危险区」语义。
// 感染条越高越危险、且阶段阈值在感染组件里可调，不在本控件硬编码
// 比例判色：HUD 按阶段调 SetFillColorOverride 覆盖填充色，覆盖
// 期间 SetValue 的低值判色不生效（防感染低值被误染警示橙）。
//
// WBP 子类可选绑定同名控件：BarFill(ProgressBar)/ValueText(TextBlock)/
// IconImage(Image)。不绑则 C++ 兜底生成一条 ProgressBar（无贴图纯色，
// 末世感脏污边框贴图在 WBP 里换 Brush）。
// ⚠️ 未编译验证（本机无 UE 环境）。
UCLASS(Blueprintable)
class LASTDAWN_API ULDSurvivalBarWidget : public UUserWidget
{
	GENERATED_BODY()
public:
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "LastDawn|UI")
	ELDSurvivalStat Stat = ELDSurvivalStat::Health;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "LastDawn|UI")
	float LowThresholdRatio = 0.25f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "LastDawn|UI")
	bool bShowValueText = true;

	// 脏刷新入口。bForce=true 时无视缓存强制刷一次（绑定/重生时用）。
	UFUNCTION(BlueprintCallable, Category = "LastDawn|UI")
	void SetValue(float Current, float Max, bool bForce = false);

	// 填充色覆盖（感染条阶段着色用）：立即落到 BarFill（构造前
	// 调用也安全，NativeConstruct 时补落），且后续 SetValue 不再
	// 按低值逻辑改色，直到 ClearFillColorOverride。颜色与上次
	// 相同则不重复 Set（脏比较，事件驱动零浪费）。
	UFUNCTION(BlueprintCallable, Category = "LastDawn|UI")
	void SetFillColorOverride(FLinearColor Color);

	UFUNCTION(BlueprintCallable, Category = "LastDawn|UI")
	void ClearFillColorOverride();

	UFUNCTION(BlueprintPure, Category = "LastDawn|UI")
	float GetCachedRatio() const { return CachedRatio; }

	UFUNCTION(BlueprintPure, Category = "LastDawn|UI")
	bool IsLow() const { return bCachedLow; }

protected:
	virtual void NativeConstruct() override;

	UPROPERTY(meta = (BindWidgetOptional))
	TObjectPtr<UProgressBar> BarFill;

	UPROPERTY(meta = (BindWidgetOptional))
	TObjectPtr<UTextBlock> ValueText;

	UPROPERTY(meta = (BindWidgetOptional))
	TObjectPtr<UImage> IconImage;

private:
	// 当前应显示的填充色：覆盖色优先，否则按低值/常规色。
	FLinearColor ResolveFillColor() const;

	float CachedRatio = -1.f;   // -1 = 从未刷过，首次必刷
	int32 CachedDisplayValue = -1;
	bool bCachedLow = false;
	bool bHasFillColorOverride = false;
	FLinearColor FillColorOverride = FLinearColor::White;
};

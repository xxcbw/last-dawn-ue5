#include "UI/LDSurvivalBarWidget.h"
#include "Styling/SlateColor.h"
#include "Blueprint/WidgetTree.h"
#include "Components/ProgressBar.h"
#include "Components/TextBlock.h"
#include "Components/Image.h"

FLinearColor ULDSurvivalBarWidget::ResolveFillColor() const
{
	if (bHasFillColorOverride)
	{
		return FillColorOverride;
	}
	return bCachedLow ? LDUIColors::LowWarning
					  : LDUIColors::SurvivalColor(Stat);
}

void ULDSurvivalBarWidget::NativeConstruct()
{
	Super::NativeConstruct();

	// 纯展示控件：永不吃触摸，不挡摇杆/视角。但尊重构造前已
	// 显式设好的 Collapsed（感染条为 0 时 HUD 先藏后构造，
	// 不能被这里顶回可见露一条空条）；默认 Visible 才转
	// HitTestInvisible（既有五条行为不变）。
	if (GetVisibility() == ESlateVisibility::Visible)
	{
		SetVisibility(ESlateVisibility::HitTestInvisible);
	}

	if (!BarFill && WidgetTree)
	{
		// C++ 兜底：无 WBP 也能用。脏污纸质/金属边框贴图在 WBP 里做。
		BarFill = WidgetTree->ConstructWidget<UProgressBar>(UProgressBar::StaticClass(), TEXT("BarFill"));
		WidgetTree->RootWidget = BarFill;
	}
	if (BarFill)
	{
		// 构造前 SetValue/SetFillColorOverride 已缓存的状态补落
		// （HUD 绑定可能早于子控件构造，如感染条先绑后建）；
		// 从未刷过则只定基准色，等首次 SetValue。
		BarFill->SetFillColorAndOpacity(ResolveFillColor());
		if (CachedRatio >= 0.f)
		{
			BarFill->SetPercent(CachedRatio);
		}
	}
}

void ULDSurvivalBarWidget::SetFillColorOverride(FLinearColor Color)
{
	if (bHasFillColorOverride && FillColorOverride.Equals(Color))
	{
		return; // 同色不重复 Set（阶段未变时事件再多也零重绘）
	}
	bHasFillColorOverride = true;
	FillColorOverride = Color;
	if (BarFill)
	{
		BarFill->SetFillColorAndOpacity(Color);
	}
	// BarFill 尚不存在（构造前）：颜色已缓存，NativeConstruct 补落。
}

void ULDSurvivalBarWidget::ClearFillColorOverride()
{
	if (!bHasFillColorOverride)
	{
		return;
	}
	bHasFillColorOverride = false;
	if (BarFill)
	{
		BarFill->SetFillColorAndOpacity(ResolveFillColor());
	}
}

void ULDSurvivalBarWidget::SetValue(float Current, float Max, bool bForce)
{
	const float Ratio = (Max > 0.f) ? FMath::Clamp(Current / Max, 0.f, 1.f) : 0.f;
	const int32 DisplayValue = FMath::CeilToInt(FMath::Max(Current, 0.f));
	// 体温两端危险（失温/过热），其余数值只有低值危险。
	// 感染条不走此判色（覆盖色期间 bLow 只影响 ValueText，
	// 且覆盖时文本不染警示色，见下；阶段色由 HUD 覆盖）。
	const bool bLow = (Stat == ELDSurvivalStat::BodyTemperature)
		? (Ratio <= 0.20f || Ratio >= 0.75f)
		: (Ratio <= LowThresholdRatio);

	// 脏检查：比例几乎没动、显示整数没变、低值状态没跨界 -> 不重绘。
	if (!bForce && CachedRatio >= 0.f
		&& FMath::Abs(Ratio - CachedRatio) < 0.001f
		&& DisplayValue == CachedDisplayValue
		&& bLow == bCachedLow)
	{
		return;
	}

	const bool bLowChanged = (bLow != bCachedLow);
	const bool bDisplayChanged = (DisplayValue != CachedDisplayValue);
	// 先更新缓存再 ResolveFillColor：覆盖色与 bLow 无关，
	// 非覆盖路径要读到新 bCachedLow。
	CachedRatio = Ratio;
	CachedDisplayValue = DisplayValue;
	bCachedLow = bLow;

	if (BarFill)
	{
		BarFill->SetPercent(Ratio);
		if (bForce || bLowChanged)
		{
			BarFill->SetFillColorAndOpacity(ResolveFillColor());
		}
	}
	if (ValueText && bShowValueText && (bForce || bDisplayChanged || bLowChanged))
	{
		ValueText->SetText(FText::AsNumber(DisplayValue));
		// 覆盖色期间（感染条）数值文本保持纸黄，阶段警示由
		// HUD 阶段标签承担，避免低感染值被低值逻辑误染橙。
		ValueText->SetColorAndOpacity(FSlateColor(
			(bLow && !bHasFillColorOverride) ? LDUIColors::LowWarning
											 : LDUIColors::PaperText));
	}
}

#include "UI/LDWeatherForecastWidget.h"
#include "Audio/LDAudioManager.h"
#include "LDPlayerCharacter.h"
#include "Styling/SlateColor.h"
#include "Styling/SlateTypes.h"
#include "Systems/LDWeatherForecastComponent.h"
#include "UI/LDUICommon.h"
#include "Blueprint/WidgetTree.h"
#include "Components/Border.h"
#include "Components/Button.h"
#include "Components/CanvasPanel.h"
#include "Components/CanvasPanelSlot.h"
#include "Components/HorizontalBox.h"
#include "Components/HorizontalBoxSlot.h"
#include "Components/ScrollBox.h"
#include "Components/ScrollBoxSlot.h"
#include "Components/SizeBox.h"
#include "Components/TextBlock.h"
#include "Components/VerticalBox.h"
#include "Components/VerticalBoxSlot.h"

namespace
{
// 尺寸（设计单位，横屏手指口径；面板 1400×880 由 HUD 落位）。
constexpr float HeaderButtonHeight = 104.f;

// 高风险行底：暗锈红半透明（与普通行炭黑底区分，一眼先看高风险）。
const FLinearColor HighRiskRowBackground(0.190f, 0.095f, 0.060f, 0.58f);
// 来源缺失文字灰：比 MutedText 再压一档，整行灰显但可读。
const FLinearColor UnknownText(0.450f, 0.425f, 0.360f, 1.0f);

// 以下三个映射只做枚举->中文展示，不算风险（风险档/区间/整行
// 文案全由预报组件给，面板不自算第二套公式）。
const TCHAR* EventName(ELDForecastEvent Event)
{
	switch (Event)
	{
	case ELDForecastEvent::AcidRain:       return TEXT("酸雨");
	case ELDForecastEvent::ColdSnap:       return TEXT("寒潮");
	case ELDForecastEvent::BloodMoon:      return TEXT("血月");
	case ELDForecastEvent::HordeMigration: return TEXT("尸潮迁徙");
	case ELDForecastEvent::DistressSignal: return TEXT("无线电求救");
	}
	return TEXT("事件");
}

const TCHAR* TodayStateName(ELDForecastTodayState State)
{
	switch (State)
	{
	case ELDForecastTodayState::None:          return TEXT("无");
	case ELDForecastTodayState::ExpectedToday: return TEXT("今日预计");
	case ELDForecastTodayState::Warning:       return TEXT("预告中");
	case ELDForecastTodayState::Active:        return TEXT("进行中");
	case ELDForecastTodayState::DoneToday:     return TEXT("今日已过");
	case ELDForecastTodayState::Unknown:       return TEXT("暂无信号");
	}
	return TEXT("暂无信号");
}

const TCHAR* RiskName(ELDForecastRisk Risk)
{
	switch (Risk)
	{
	case ELDForecastRisk::Low:     return TEXT("低");
	case ELDForecastRisk::Medium:  return TEXT("中");
	case ELDForecastRisk::High:    return TEXT("高");
	case ELDForecastRisk::Unknown: return TEXT("未知");
	}
	return TEXT("未知");
}

FLinearColor RiskColor(ELDForecastRisk Risk)
{
	switch (Risk)
	{
	case ELDForecastRisk::High:    return LDUIColors::LowWarning;
	case ELDForecastRisk::Medium:  return LDUIColors::AshYellow;
	case ELDForecastRisk::Low:     return LDUIColors::MutedText;
	case ELDForecastRisk::Unknown: return UnknownText;
	}
	return UnknownText;
}

// 明日一侧文案：确定事件写「已排定」、被守卫挡写「排期上不会
// 来」、其余风险档 + 组件区间（RangeText 为空时只给风险档，
// 不拼概率原值）。
FString TomorrowText(const FLDWeatherForecastEntry& Entry)
{
	if (Entry.TodayState == ELDForecastTodayState::Unknown
		|| Entry.TomorrowRisk == ELDForecastRisk::Unknown)
	{
		return TEXT("明日：未知（信号未接入）");
	}
	if (Entry.bDeterministic)
	{
		return Entry.TomorrowRisk == ELDForecastRisk::High
			? TEXT("明日：已排定") : TEXT("明日：未排定");
	}
	if (Entry.bBlockedByGuard)
	{
		return TEXT("明日：排期上不会来（间隔/避让期）");
	}
	FString Text = FString::Printf(TEXT("明日风险：%s"),
		RiskName(Entry.TomorrowRisk));
	if (!Entry.RangeText.IsEmpty())
	{
		Text += TEXT("（");
		Text += Entry.RangeText.ToString();
		Text += TEXT("）");
	}
	return Text;
}

// 气象站档位提示：档位只收窄区间措辞、不改概率本身（组件口径）。
// Rough 时提示建造气象站可提升精度（建造件本体与档位映射归
// 主线，本面板只读 GetForecastAccuracyTier 显示）。
FString AccuracyHint(ELDForecastAccuracyTier Tier)
{
	switch (Tier)
	{
	case ELDForecastAccuracyTier::Rough:
		return TEXT("预报精度：粗略（无气象站）· 在营地建造气象站可提升精度，风险区间更窄");
	case ELDForecastAccuracyTier::Standard:
		return TEXT("预报精度：标准（气象站已接入）· 升级气象站可进一步收窄风险区间");
	case ELDForecastAccuracyTier::Precise:
		return TEXT("预报精度：精确（升级气象站）· 区间已接近点值，仍非全知");
	}
	return TEXT("预报精度：粗略");
}

void SetFontSize(UTextBlock* Label, float Size)
{
	if (!Label) return;
	FSlateFontInfo Font = Label->GetFont();
	Font.Size = Size;
	Label->SetFont(Font);
}

UTextBlock* MakeText(UWidgetTree* Tree, const FString& Text,
	const FLinearColor& Color, float FontSize = 34.f,
	ETextJustify::Type Justify = ETextJustify::Left)
{
	UTextBlock* Label = Tree->ConstructWidget<UTextBlock>(UTextBlock::StaticClass());
	Label->SetText(FText::FromString(Text));
	Label->SetJustification(Justify);
	Label->SetColorAndOpacity(FSlateColor(Color));
	SetFontSize(Label, FontSize);
	Label->SetAutoWrapText(true);
	Label->SetVisibility(ESlateVisibility::HitTestInvisible);
	return Label;
}

UButton* MakeButton(UWidgetTree* Tree, const FName& Name, const FString& Text,
	float FontSize = 36.f)
{
	UButton* Btn = Tree->ConstructWidget<UButton>(UButton::StaticClass(), Name);
	Btn->SetBackgroundColor(LDUIColors::ButtonNormal);
	Btn->SetContent(MakeText(Tree, Text, LDUIColors::PaperText, FontSize,
		ETextJustify::Center));
	return Btn;
}

USizeBox* WrapSize(UWidgetTree* Tree, UWidget* Inner, float Width, float Height)
{
	USizeBox* Box = Tree->ConstructWidget<USizeBox>(USizeBox::StaticClass());
	if (Width > 0.f) Box->SetWidthOverride(Width);
	if (Height > 0.f) Box->SetHeightOverride(Height);
	Box->SetContent(Inner);
	return Box;
}
} // namespace

void ULDWeatherForecastWidget::NativeConstruct()
{
	Super::NativeConstruct();
	// 根不吃触摸：面板吃，空白穿透到摇杆/视角（不暂停游戏，
	// 跟随图鉴/技能面板惯例）。
	SetVisibility(ESlateVisibility::SelfHitTestInvisible);
	BuildFallbackIfNeeded();
	if (BtnClose) BtnClose->OnClicked.AddUniqueDynamic(this, &ULDWeatherForecastWidget::HandleCloseClicked);
	ResolveComponents(); // BindToPlayer 可能早于构造，这里补接委托
	RefreshAll();
}

void ULDWeatherForecastWidget::NativeDestruct()
{
	UnbindDelegates();
	Super::NativeDestruct();
}

void ULDWeatherForecastWidget::BuildFallbackIfNeeded()
{
	if (!WidgetTree)
	{
		return;
	}
	const bool bAllBound = PanelBorder && SummaryText && AccuracyText
		&& BtnClose && EntryScroll;
	if (bAllBound)
	{
		return;
	}
	UCanvasPanel* Root = WidgetTree->ConstructWidget<UCanvasPanel>(
		UCanvasPanel::StaticClass(), TEXT("WeatherForecastRoot"));
	WidgetTree->RootWidget = Root;

	// 面板占满 HUD 给的矩形（建议 1400×880 居中，见头文件注释）。
	PanelBorder = WidgetTree->ConstructWidget<UBorder>(UBorder::StaticClass(), TEXT("PanelBorder"));
	PanelBorder->SetBrushColor(LDUIColors::PanelDarkStrong);
	PanelBorder->SetPadding(FMargin(24.f));
	UVerticalBox* Content = WidgetTree->ConstructWidget<UVerticalBox>(
		UVerticalBox::StaticClass(), TEXT("ContentBox"));
	PanelBorder->SetContent(Content);
	if (UCanvasPanelSlot* S = Root->AddChildToCanvas(PanelBorder))
	{
		S->SetAnchors(FAnchors(0.f, 0.f, 1.f, 1.f));
		S->SetOffsets(FMargin(0.f));
	}

	auto AddContentRow = [Content](UWidget* Row, bool bFill, float TopPad)
	{
		if (UVerticalBoxSlot* S = Content->AddChildToVerticalBox(Row))
		{
			S->SetSize(FSlateChildSize(bFill ? ESlateSizeRule::Fill : ESlateSizeRule::Automatic));
			S->SetPadding(FMargin(0.f, TopPad, 0.f, 0.f));
		}
	};

	// 标题行：天气预报 + 日期/明日季节汇总 + 关闭
	UHorizontalBox* Header = WidgetTree->ConstructWidget<UHorizontalBox>(UHorizontalBox::StaticClass());
	UTextBlock* Title = MakeText(WidgetTree, TEXT("天气预报"), LDUIColors::PaperText, 44.f);
	if (UHorizontalBoxSlot* S = Header->AddChildToHorizontalBox(Title))
	{
		S->SetSize(FSlateChildSize(ESlateSizeRule::Automatic));
		S->SetVerticalAlignment(VAlign_Center);
		S->SetPadding(FMargin(0.f, 0.f, 32.f, 0.f));
	}
	SummaryText = MakeText(WidgetTree, TEXT(""), LDUIColors::AshYellow, 34.f);
	if (UHorizontalBoxSlot* S = Header->AddChildToHorizontalBox(SummaryText.Get()))
	{
		S->SetSize(FSlateChildSize(ESlateSizeRule::Fill));
		S->SetVerticalAlignment(VAlign_Center);
	}
	BtnClose = MakeButton(WidgetTree, TEXT("BtnClose"), TEXT("关闭"));
	if (UHorizontalBoxSlot* S = Header->AddChildToHorizontalBox(
		WrapSize(WidgetTree, BtnClose.Get(), 220.f, HeaderButtonHeight)))
	{
		S->SetSize(FSlateChildSize(ESlateSizeRule::Automatic));
		S->SetPadding(FMargin(12.f, 0.f, 0.f, 0.f));
	}
	AddContentRow(Header, false, 0.f);

	// 气象站精度提示行（无站时提示建造可提升精度）
	AccuracyText = MakeText(WidgetTree, TEXT(""), LDUIColors::MutedText, 30.f);
	AddContentRow(AccuracyText.Get(), false, 10.f);

	// 五事件条目列表（滚动；行由 RefreshAll 生成）
	EntryScroll = WidgetTree->ConstructWidget<UScrollBox>(
		UScrollBox::StaticClass(), TEXT("EntryScroll"));
	AddContentRow(EntryScroll.Get(), true, 12.f);
}

void ULDWeatherForecastWidget::BindToPlayer(ALDPlayerCharacter* InPlayer)
{
	if (Player.Get() != InPlayer)
	{
		UnbindDelegates();
		Player = InPlayer;
		Forecast.Reset();
	}
	ResolveComponents();
	RefreshAll();
}

void ULDWeatherForecastWidget::ResolveComponents()
{
	ALDPlayerCharacter* P = Player.Get();
	if (!P)
	{
		return;
	}
	if (!Forecast.IsValid())
	{
		// 优先主角字段（与 HUD 预报接线同口径），缺则按类查找。
		Forecast = P->WeatherForecast
			? P->WeatherForecast
			: P->FindComponentByClass<ULDWeatherForecastComponent>();
	}
	// 事件驱动刷新（AddUnique 防重复绑定；无 Tick 轮询）
	if (ULDWeatherForecastComponent* F = Forecast.Get())
	{
		F->OnForecastUpdated.AddUniqueDynamic(this,
			&ULDWeatherForecastWidget::HandleForecastUpdated);
	}
}

void ULDWeatherForecastWidget::UnbindDelegates()
{
	if (ULDWeatherForecastComponent* F = Forecast.Get())
	{
		F->OnForecastUpdated.RemoveDynamic(this,
			&ULDWeatherForecastWidget::HandleForecastUpdated);
	}
}

void ULDWeatherForecastWidget::RefreshAll()
{
	if (!EntryScroll || !WidgetTree)
	{
		return;
	}
	EntryScroll->ClearChildren();
	ULDWeatherForecastComponent* F = Forecast.Get();
	if (!F)
	{
		if (SummaryText)
		{
			SummaryText->SetText(FText::FromString(TEXT("预报电台：信号不稳")));
		}
		if (AccuracyText)
		{
			AccuracyText->SetText(FText::FromString(
				TEXT("未绑定玩家预报组件，打开游戏后重试。")));
		}
		EntryScroll->AddChild(MakeText(WidgetTree,
			TEXT("暂无预报数据。"), LDUIColors::MutedText, 34.f));
		return;
	}

	// 汇总行取全文首行（「第 N 天预报 · 明日{季节}」，日期/季节
	// 口径归组件，面板不另算）；全文为空退头条。
	if (SummaryText)
	{
		FString Summary = F->GetFullForecastText().ToString();
		int32 NewlineIndex = INDEX_NONE;
		if (Summary.FindChar(TEXT('\n'), NewlineIndex))
		{
			Summary = Summary.Left(NewlineIndex);
		}
		if (Summary.IsEmpty())
		{
			Summary = F->GetHeadlineText().ToString();
		}
		SummaryText->SetText(FText::FromString(Summary));
	}
	if (AccuracyText)
	{
		AccuracyText->SetText(FText::FromString(
			AccuracyHint(F->GetForecastAccuracyTier())));
	}

	// 头条行（今日/明日最高风险一句，与 HUD 小字同源同文案）
	const FText Headline = F->GetHeadlineText();
	if (!Headline.IsEmpty())
	{
		UBorder* HeadlineBorder = WidgetTree->ConstructWidget<UBorder>(UBorder::StaticClass());
		HeadlineBorder->SetBrushColor(HighRiskRowBackground);
		HeadlineBorder->SetPadding(FMargin(20.f, 14.f));
		HeadlineBorder->SetVisibility(ESlateVisibility::HitTestInvisible);
		HeadlineBorder->SetContent(MakeText(WidgetTree,
			Headline.ToString(), LDUIColors::PaperText, 36.f));
		if (UScrollBoxSlot* S = Cast<UScrollBoxSlot>(EntryScroll->AddChild(HeadlineBorder)))
		{
			S->SetPadding(FMargin(0.f, 0.f, 0.f, 10.f));
		}
	}

	// 五事件各一行（顺序由组件 GetForecastEntries 保证：酸雨/
	// 寒潮/血月/尸潮/求救）。来源缺失行灰显「暂无信号」，不
	// 藏行也不编造无风险（与全文省略缺行口径互补：面板是
	// 全文查询面，玩家能看出哪路信号没接入）。
	for (const FLDWeatherForecastEntry& Entry : F->GetForecastEntries())
	{
		const bool bUnknown = Entry.TodayState == ELDForecastTodayState::Unknown;
		const bool bHigh = Entry.TomorrowRisk == ELDForecastRisk::High;
		UBorder* RowBorder = WidgetTree->ConstructWidget<UBorder>(UBorder::StaticClass());
		RowBorder->SetBrushColor(bHigh
			? HighRiskRowBackground : LDUIColors::PanelDark);
		RowBorder->SetPadding(FMargin(20.f, 14.f));
		RowBorder->SetVisibility(ESlateVisibility::HitTestInvisible);
		UVerticalBox* RowBox = WidgetTree->ConstructWidget<UVerticalBox>(UVerticalBox::StaticClass());
		RowBorder->SetContent(RowBox);

		// 标题行：事件名 + 今日状态 + 明日风险（区间按档位）
		const FString TitleLine = FString::Printf(TEXT("%s · 今日：%s · %s"),
			EventName(Entry.Event), TodayStateName(Entry.TodayState),
			*TomorrowText(Entry));
		UTextBlock* TitleLabel = MakeText(WidgetTree, TitleLine,
			bUnknown ? UnknownText : RiskColor(Entry.TomorrowRisk), 38.f);
		RowBox->AddChildToVerticalBox(TitleLabel);

		// 正文：组件整行文案（含备战提示；来源缺失为空，不显示）
		if (!Entry.LineText.IsEmpty())
		{
			UTextBlock* BodyLabel = MakeText(WidgetTree,
				Entry.LineText.ToString(), LDUIColors::MutedText, 32.f);
			if (UVerticalBoxSlot* S = RowBox->AddChildToVerticalBox(BodyLabel))
			{
				S->SetPadding(FMargin(0.f, 6.f, 0.f, 0.f));
			}
		}
		if (UScrollBoxSlot* S = Cast<UScrollBoxSlot>(EntryScroll->AddChild(RowBorder)))
		{
			S->SetPadding(FMargin(0.f, 0.f, 0.f, 10.f));
		}
	}

	// 尾注：预报是概率估计，临场预告仍归各事件自身（防玩家把
	// 区间当全知、或以为预报替代 45~60s 临场预告）。
	EntryScroll->AddChild(MakeText(WidgetTree,
		TEXT("预报为概率估计（血月为周期排定）；事件临场预告仍以电台/警报为准。"),
		UnknownText, 28.f));
}

void ULDWeatherForecastWidget::PlayClick()
{
	if (ULDAudioManager* Audio = ULDAudioManager::Get(this)) Audio->PlayUIClick();
}

void ULDWeatherForecastWidget::HandleCloseClicked()
{
	PlayClick();
	OnClosed.Broadcast(); // HUD 收起面板（同图鉴/技能面板口径）
}

void ULDWeatherForecastWidget::HandleForecastUpdated(FText /*HeadlineText*/,
	FText /*FullText*/)
{
	// 面板开着才重建；收起时打开再 RefreshAll（预报中途重算在
	// 关面板时零重建开销，手机省电口径，与图鉴面板一致）。
	if (GetVisibility() != ESlateVisibility::Collapsed)
	{
		RefreshAll();
	}
}

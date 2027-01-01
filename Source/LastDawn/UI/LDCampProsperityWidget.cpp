#include "UI/LDCampProsperityWidget.h"
#include "Audio/LDAudioManager.h"
#include "LDPlayerCharacter.h"
#include "Styling/SlateColor.h"
#include "Styling/SlateTypes.h"
#include "Systems/LDCampProsperityComponent.h"
#include "UI/LDUICommon.h"
#include "Blueprint/WidgetTree.h"
#include "Components/Border.h"
#include "Components/Button.h"
#include "Components/CanvasPanel.h"
#include "Components/CanvasPanelSlot.h"
#include "Components/HorizontalBox.h"
#include "Components/HorizontalBoxSlot.h"
#include "Components/ProgressBar.h"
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
constexpr float ProgressBarHeight = 36.f;
// 评分构成各分项封顶（Docs/CampProsperity.md 公式表；组件未
// 暴露上限查询，改公式须同步这里）。顺序同 Rebuild 明细行：
// 建造/防御/人口/种植/设施/篝火/陷阱。
constexpr int32 kScoreCaps[7] = { 210, 60, 120, 84, 108, 30, 30 };
// 已生效增益行底：暖锈褐半透明（同成就面板已解锁行，与未生效
// 炭黑行底区分，仍低饱和不鲜艳）。
const FLinearColor ActiveRowBackground(0.170f, 0.115f, 0.070f, 0.58f);
// 未生效文字灰：比 MutedText 再压一档，整行灰显但可读。
const FLinearColor InactiveText(0.450f, 0.425f, 0.360f, 1.0f);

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

// 一行明细/增益：左标题+说明，右数值。bActive=false 整行灰显
// （增益未生效/分项为 0 时弱化，但数值照显不藏）。
UBorder* MakeRow(UWidgetTree* Tree, const FString& Title,
	const FString& Detail, const FString& Value, bool bActive)
{
	UBorder* RowBorder = Tree->ConstructWidget<UBorder>(UBorder::StaticClass());
	RowBorder->SetBrushColor(bActive ? ActiveRowBackground : LDUIColors::PanelDark);
	RowBorder->SetPadding(FMargin(20.f, 14.f));
	RowBorder->SetVisibility(ESlateVisibility::HitTestInvisible);
	UHorizontalBox* Row = Tree->ConstructWidget<UHorizontalBox>(UHorizontalBox::StaticClass());
	RowBorder->SetContent(Row);

	UVerticalBox* TextBox = Tree->ConstructWidget<UVerticalBox>(UVerticalBox::StaticClass());
	TextBox->AddChildToVerticalBox(MakeText(Tree, Title,
		bActive ? LDUIColors::PaperText : InactiveText, 36.f));
	if (!Detail.IsEmpty())
	{
		if (UVerticalBoxSlot* S = TextBox->AddChildToVerticalBox(MakeText(Tree, Detail,
			bActive ? LDUIColors::MutedText : InactiveText, 30.f)))
		{
			S->SetPadding(FMargin(0.f, 6.f, 0.f, 0.f));
		}
	}
	if (UHorizontalBoxSlot* S = Row->AddChildToHorizontalBox(TextBox))
	{
		S->SetSize(FSlateChildSize(ESlateSizeRule::Fill));
		S->SetVerticalAlignment(VAlign_Center);
		S->SetPadding(FMargin(0.f, 0.f, 24.f, 0.f));
	}
	if (UHorizontalBoxSlot* S = Row->AddChildToHorizontalBox(MakeText(Tree, Value,
		bActive ? LDUIColors::AshYellow : InactiveText, 36.f, ETextJustify::Right)))
	{
		S->SetSize(FSlateChildSize(ESlateSizeRule::Automatic));
		S->SetVerticalAlignment(VAlign_Center);
	}
	return RowBorder;
}

void AddSectionLabel(UWidgetTree* Tree, UScrollBox* Scroll, const FString& Text)
{
	UTextBlock* Label = MakeText(Tree, Text, LDUIColors::AshYellow, 38.f);
	if (UScrollBoxSlot* S = Cast<UScrollBoxSlot>(Scroll->AddChild(Label)))
	{
		S->SetPadding(FMargin(0.f, 16.f, 0.f, 8.f));
	}
}

void AddRow(UScrollBox* Scroll, UBorder* Row)
{
	if (UScrollBoxSlot* S = Cast<UScrollBoxSlot>(Scroll->AddChild(Row)))
	{
		S->SetPadding(FMargin(0.f, 0.f, 0.f, 10.f));
	}
}
} // namespace

void ULDCampProsperityWidget::NativeConstruct()
{
	Super::NativeConstruct();
	// 根不吃触摸：面板吃，空白穿透到摇杆/视角（不暂停游戏，
	// 跟随任务/背包/成就面板惯例）。
	SetVisibility(ESlateVisibility::SelfHitTestInvisible);
	BuildFallbackIfNeeded();
	if (BtnClose) BtnClose->OnClicked.AddUniqueDynamic(this, &ULDCampProsperityWidget::HandleCloseClicked);
	if (BtnRefresh) BtnRefresh->OnClicked.AddUniqueDynamic(this, &ULDCampProsperityWidget::HandleRefreshClicked);
	ResolveComponents(); // BindToPlayer 可能早于构造，这里补接委托
	Rebuild(true); // 只按缓存显示，不复算（见头文件注释）
}

void ULDCampProsperityWidget::NativeDestruct()
{
	UnbindDelegates();
	Super::NativeDestruct();
}

void ULDCampProsperityWidget::BuildFallbackIfNeeded()
{
	if (!WidgetTree)
	{
		return;
	}
	const bool bAllBound = PanelBorder && LevelSummaryText && ProgressText
		&& LevelProgressBar && BtnRefresh && BtnClose && DetailScroll;
	if (bAllBound)
	{
		return;
	}

	UCanvasPanel* Root = WidgetTree->ConstructWidget<UCanvasPanel>(
		UCanvasPanel::StaticClass(), TEXT("CampProsperityRoot"));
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

	// 标题行：营地繁荣度 + 等级/评分汇总 + 刷新 + 关闭
	UHorizontalBox* Header = WidgetTree->ConstructWidget<UHorizontalBox>(UHorizontalBox::StaticClass());
	UTextBlock* Title = MakeText(WidgetTree, TEXT("营地繁荣度"), LDUIColors::PaperText, 44.f);
	if (UHorizontalBoxSlot* S = Header->AddChildToHorizontalBox(Title))
	{
		S->SetSize(FSlateChildSize(ESlateSizeRule::Automatic));
		S->SetVerticalAlignment(VAlign_Center);
		S->SetPadding(FMargin(0.f, 0.f, 32.f, 0.f));
	}
	LevelSummaryText = MakeText(WidgetTree, TEXT(""), LDUIColors::AshYellow, 34.f);
	if (UHorizontalBoxSlot* S = Header->AddChildToHorizontalBox(LevelSummaryText.Get()))
	{
		S->SetSize(FSlateChildSize(ESlateSizeRule::Fill));
		S->SetVerticalAlignment(VAlign_Center);
	}
	BtnRefresh = MakeButton(WidgetTree, TEXT("BtnRefresh"), TEXT("刷新"));
	if (UHorizontalBoxSlot* S = Header->AddChildToHorizontalBox(
		WrapSize(WidgetTree, BtnRefresh.Get(), 180.f, HeaderButtonHeight)))
	{
		S->SetSize(FSlateChildSize(ESlateSizeRule::Automatic));
		S->SetPadding(FMargin(12.f, 0.f, 0.f, 0.f));
	}
	BtnClose = MakeButton(WidgetTree, TEXT("BtnClose"), TEXT("关闭"));
	if (UHorizontalBoxSlot* S = Header->AddChildToHorizontalBox(
		WrapSize(WidgetTree, BtnClose.Get(), 220.f, HeaderButtonHeight)))
	{
		S->SetSize(FSlateChildSize(ESlateSizeRule::Automatic));
		S->SetPadding(FMargin(12.f, 0.f, 0.f, 0.f));
	}
	AddContentRow(Header, false, 0.f);

	// 距下一级：说明文字 + 进度条（锈橙填充，灰黄低饱和口径）
	ProgressText = MakeText(WidgetTree, TEXT(""), LDUIColors::MutedText, 32.f);
	AddContentRow(ProgressText.Get(), false, 12.f);
	LevelProgressBar = WidgetTree->ConstructWidget<UProgressBar>(
		UProgressBar::StaticClass(), TEXT("LevelProgressBar"));
	LevelProgressBar->SetFillColorAndOpacity(LDUIColors::RustAccent);
	LevelProgressBar->SetPercent(0.f);
	LevelProgressBar->SetVisibility(ESlateVisibility::HitTestInvisible);
	AddContentRow(WrapSize(WidgetTree, LevelProgressBar.Get(), 0.f, ProgressBarHeight),
		false, 8.f);

	// 评分构成 + 当前增益（滚动；行由 Rebuild 生成）
	DetailScroll = WidgetTree->ConstructWidget<UScrollBox>(
		UScrollBox::StaticClass(), TEXT("DetailScroll"));
	AddContentRow(DetailScroll.Get(), true, 12.f);
}

void ULDCampProsperityWidget::BindToPlayer(ALDPlayerCharacter* InPlayer)
{
	if (Player.Get() != InPlayer)
	{
		UnbindDelegates();
		Player = InPlayer;
		Prosperity.Reset();
		LastShownLevel = -1; // 旧玩家的显示快照不串到新玩家
		LastShownScore = -1;
	}
	ResolveComponents();
	Rebuild(true); // 只按缓存显示，不复算（见头文件注释）
}

void ULDCampProsperityWidget::ResolveComponents()
{
	ALDPlayerCharacter* P = Player.Get();
	if (!P)
	{
		return;
	}
	if (!Prosperity.IsValid())
	{
		Prosperity = P->CampProsperity ? P->CampProsperity
			: P->FindComponentByClass<ULDCampProsperityComponent>();
	}
	// 事件驱动刷新（AddUnique 防重复绑定；无 Tick 轮询）
	if (ULDCampProsperityComponent* C = Prosperity.Get())
	{
		C->OnProsperityLevelChanged.AddUniqueDynamic(this,
			&ULDCampProsperityWidget::HandleLevelChanged);
		C->OnProsperityLevelUp.AddUniqueDynamic(this,
			&ULDCampProsperityWidget::HandleLevelUp);
	}
}

void ULDCampProsperityWidget::UnbindDelegates()
{
	if (ULDCampProsperityComponent* C = Prosperity.Get())
	{
		C->OnProsperityLevelChanged.RemoveDynamic(this,
			&ULDCampProsperityWidget::HandleLevelChanged);
		C->OnProsperityLevelUp.RemoveDynamic(this,
			&ULDCampProsperityWidget::HandleLevelUp);
	}
}

void ULDCampProsperityWidget::RefreshAll()
{
	ResolveComponents(); // BindToPlayer 早于组件就绪时这里补接
	if (ULDCampProsperityComponent* C = Prosperity.Get())
	{
		// 打开/手动刷新先复算一次（文档集成清单第 7 条）：同级
		// 评分变化无委托，靠这里即时；复算广播的等级委托由
		// bRecalculating 挡下，下面统一强制重建。
		bRecalculating = true;
		C->RecalculateNow();
		bRecalculating = false;
	}
	Rebuild(true);
}

void ULDCampProsperityWidget::Rebuild(bool bForce)
{
	if (!DetailScroll || !WidgetTree)
	{
		return;
	}
	ULDCampProsperityComponent* C = Prosperity.Get();
	if (!C)
	{
		if (LevelSummaryText)
		{
			LevelSummaryText->SetText(FText::FromString(TEXT("未绑定玩家营地")));
		}
		if (ProgressText) ProgressText->SetText(FText::GetEmpty());
		if (LevelProgressBar) LevelProgressBar->SetPercent(0.f);
		DetailScroll->ClearChildren();
		DetailScroll->AddChild(MakeText(WidgetTree,
			TEXT("未绑定玩家营地，打开游戏后重试。"), LDUIColors::MutedText, 34.f));
		LastShownLevel = -1;
		LastShownScore = -1;
		return;
	}

	const int32 Level = C->GetCurrentLevel();
	const int32 Score = C->GetScore();
	if (!bForce && Level == LastShownLevel && Score == LastShownScore)
	{
		return; // 升级两委托连发/同值重复通知，不重建
	}
	LastShownLevel = Level;
	LastShownScore = Score;
	const FLDCampProsperityBreakdown B = C->GetBreakdown();

	// 顶部汇总：当前等级名 + 评分（历史最高高于当前时一并标出，
	// 掉级后玩家知道奖励按历史最高算）。
	FString Summary = FString::Printf(TEXT("Lv.%d %s · %d 分"), Level,
		*ULDCampProsperityComponent::GetLevelName(Level).ToString(), Score);
	if (C->GetHighestLevel() > Level)
	{
		Summary += FString::Printf(TEXT("（历史最高 Lv.%d）"), C->GetHighestLevel());
	}
	if (LevelSummaryText) LevelSummaryText->SetText(FText::FromString(Summary));

	// 距下一级进度：本级阈值到下一级阈值之间线性；满级满格。
	const int32 ToNext = C->GetScoreToNextLevel();
	if (ToNext <= 0)
	{
		if (ProgressText)
		{
			ProgressText->SetText(FText::FromString(
				TEXT("已达最高等级，守住篝火与人口别让评分掉下去。")));
		}
		if (LevelProgressBar) LevelProgressBar->SetPercent(1.f);
	}
	else
	{
		const int32 CurThreshold = ULDCampProsperityComponent::GetLevelThreshold(Level);
		const int32 NextThreshold = C->GetNextLevelThreshold();
		if (ProgressText)
		{
			ProgressText->SetText(FText::FromString(FString::Printf(
				TEXT("距 Lv.%d %s 还差 %d 分（%d/%d）"), Level + 1,
				*ULDCampProsperityComponent::GetLevelName(Level + 1).ToString(),
				ToNext, Score, NextThreshold)));
		}
		const float Span = FMath::Max(1, NextThreshold - CurThreshold);
		if (LevelProgressBar)
		{
			LevelProgressBar->SetPercent(FMath::Clamp(
				(Score - CurThreshold) / Span, 0.f, 1.f));
		}
	}

	DetailScroll->ClearChildren();

	// 待领升级奖励提示（仅提示不在本面板发放；正常升级回调已
	// 自动发放，这里只兜旧档漏领，集成层可据此补发）。
	const TArray<int32> Claimable = C->GetClaimableRewardLevels();
	if (!Claimable.IsEmpty())
	{
		FString Levels;
		for (int32 i = 0; i < Claimable.Num(); ++i)
		{
			if (i > 0) Levels += TEXT("、");
			Levels += FString::Printf(TEXT("Lv.%d"), Claimable[i]);
		}
		UTextBlock* Hint = MakeText(WidgetTree, FString::Printf(
			TEXT("有升级奖励待发放：%s"), *Levels), LDUIColors::RustAccent, 32.f);
		if (UScrollBoxSlot* S = Cast<UScrollBoxSlot>(DetailScroll->AddChild(Hint)))
		{
			S->SetPadding(FMargin(0.f, 8.f, 0.f, 4.f));
		}
	}

	// ---- 评分构成明细（各项当前分/封顶 + 原始计数）----
	AddSectionLabel(WidgetTree, DetailScroll.Get(), TEXT("评分构成"));
	struct FScoreRow { const TCHAR* Title; FString Detail; int32 Score; };
	const FScoreRow Rows[7] = {
		{ TEXT("建造构件"), FString::Printf(TEXT("构件 %d 件 · 种类 %d 种"),
			B.PieceCount, B.PieceKindCount), B.BuildingScore },
		{ TEXT("营地防御"), FString::Printf(TEXT("防御等级 %d/5"),
			B.DefenseLevel), B.DefenseScore },
		{ TEXT("营地人口"), FString::Printf(TEXT("存活 %d 人"),
			B.AlivePopulation), B.PopulationScore },
		{ TEXT("种植"), FString::Printf(TEXT("菜地 %d 块 · 在种 %d 块"),
			B.CropPlotCount, B.GrowingPlotCount), B.FarmingScore },
		{ TEXT("生活设施"), TEXT("储物箱 / 工作台 / 净水器 / 雨水收集器"),
			B.FacilityScore },
		{ TEXT("篝火"), B.bCampfireLit ? TEXT("已点燃，营地的心脏")
			: TEXT("未点燃，点火后营地增益才生效"), B.CampfireScore },
		{ TEXT("陷阱防线"), TEXT("尖刺陷阱 / 绊索警报"), B.TrapScore },
	};
	for (int32 i = 0; i < 7; ++i)
	{
		AddRow(DetailScroll.Get(), MakeRow(WidgetTree, Rows[i].Title,
			Rows[i].Detail, FString::Printf(TEXT("%d/%d 分"),
				Rows[i].Score, kScoreCaps[i]), Rows[i].Score > 0));
	}

	// ---- 当前生效增益（实际数值；中性值=未生效整行灰显）----
	AddSectionLabel(WidgetTree, DetailScroll.Get(), TEXT("当前增益"));
	{
		// 营地内判定与回血/体力增益绑定，先标当前状态。
		UTextBlock* CampState = MakeText(WidgetTree, C->IsOwnerInCamp()
			? TEXT("当前在营地内（点燃篝火附近），回复类增益生效中。")
			: TEXT("当前不在营地内，回复类增益需回到点燃的篝火附近。"),
			LDUIColors::MutedText, 30.f);
		if (UScrollBoxSlot* S = Cast<UScrollBoxSlot>(DetailScroll->AddChild(CampState)))
		{
			S->SetPadding(FMargin(0.f, 0.f, 0.f, 10.f));
		}
	}
	const float HealthRegen = C->GetCampHealthRegenPerSec();
	AddRow(DetailScroll.Get(), MakeRow(WidgetTree, TEXT("营地生命回复"),
		TEXT("在营地内持续回复生命（饱食/水分见底时不回复）"),
		HealthRegen > 0.f
			? FString::Printf(TEXT("+%.2f 点/秒"), HealthRegen)
			: TEXT("未生效"), HealthRegen > 0.f));
	const float StaminaMult = C->GetCampStaminaRegenMultiplier();
	AddRow(DetailScroll.Get(), MakeRow(WidgetTree, TEXT("营地体力恢复"),
		TEXT("在营地内体力恢复速度提升"),
		StaminaMult > 1.f
			? FString::Printf(TEXT("×%.2f（+%d%%）"), StaminaMult,
				FMath::RoundToInt((StaminaMult - 1.f) * 100.f))
			: TEXT("未生效"), StaminaMult > 1.f));
	const float TraderMult = C->GetTraderBuyPriceMultiplier();
	AddRow(DetailScroll.Get(), MakeRow(WidgetTree, TEXT("游商买入价"),
		TEXT("向游商买东西打折，卖出价不变"),
		TraderMult < 1.f
			? FString::Printf(TEXT("×%.2f（约 %.1f 折）"), TraderMult,
				TraderMult * 10.f)
			: TEXT("未生效"), TraderMult < 1.f));
	const float CropChance = C->GetCropBonusYieldChance();
	AddRow(DetailScroll.Get(), MakeRow(WidgetTree, TEXT("作物额外产出"),
		TEXT("收获时概率多得一份主产出"),
		CropChance > 0.f
			? FString::Printf(TEXT("%d%% 概率 +1"), FMath::RoundToInt(CropChance * 100.f))
			: TEXT("未生效"), CropChance > 0.f));
}

void ULDCampProsperityWidget::PlayClick()
{
	if (ULDAudioManager* Audio = ULDAudioManager::Get(this)) Audio->PlayUIClick();
}

void ULDCampProsperityWidget::HandleCloseClicked()
{
	PlayClick();
	OnClosed.Broadcast(); // HUD 收起面板（同成就/任务面板口径）
}

void ULDCampProsperityWidget::HandleRefreshClicked()
{
	PlayClick();
	RefreshAll(); // 同级评分变化无委托，手动复算兜底
}

void ULDCampProsperityWidget::HandleLevelChanged(int32 /*OldLevel*/, int32 /*NewLevel*/)
{
	// 等级已变、组件缓存已更新；面板开着才重建，收起时打开
	// RefreshAll 覆盖（手机省电口径，同成就面板）。
	if (!bRecalculating && GetVisibility() != ESlateVisibility::Collapsed)
	{
		Rebuild(false);
	}
}

void ULDCampProsperityWidget::HandleLevelUp(int32 /*NewLevel*/,
	FText /*LevelName*/, bool /*bFirstTime*/)
{
	// 与 HandleLevelChanged 同帧连发，Rebuild 按等级+评分去重，
	// 这里只作任务口径的双绑兜底（任一委托单独触发也能刷新）。
	if (!bRecalculating && GetVisibility() != ESlateVisibility::Collapsed)
	{
		Rebuild(false);
	}
}

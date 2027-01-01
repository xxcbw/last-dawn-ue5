#include "UI/LDSkillWidget.h"
#include "Audio/LDAudioManager.h"
#include "LDPlayerCharacter.h"
#include "Styling/SlateColor.h"
#include "Styling/SlateTypes.h"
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
constexpr float XPBarHeight = 30.f;

// 满级行底：暖锈褐半透明（与图鉴已解锁行同色，未满级炭黑行底区分）。
const FLinearColor MaxedRowBackground(0.170f, 0.115f, 0.070f, 0.58f);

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

void ULDSkillWidget::NativeConstruct()
{
	Super::NativeConstruct();
	// 根不吃触摸：面板吃，空白穿透到摇杆/视角（不暂停游戏，
	// 跟随图鉴/成就/任务面板惯例）。
	SetVisibility(ESlateVisibility::SelfHitTestInvisible);
	BuildFallbackIfNeeded();
	if (BtnClose) BtnClose->OnClicked.AddUniqueDynamic(this, &ULDSkillWidget::HandleCloseClicked);
	ResolveComponents(); // BindToPlayer 可能早于构造，这里补接委托
	RefreshAll();
}

void ULDSkillWidget::NativeDestruct()
{
	UnbindDelegates();
	Super::NativeDestruct();
}

void ULDSkillWidget::BuildFallbackIfNeeded()
{
	if (!WidgetTree)
	{
		return;
	}
	const bool bAllBound = PanelBorder && SummaryText && BtnClose && SkillScroll;
	if (bAllBound)
	{
		return;
	}
	UCanvasPanel* Root = WidgetTree->ConstructWidget<UCanvasPanel>(
		UCanvasPanel::StaticClass(), TEXT("SkillRoot"));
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

	// 标题行：技能 + 总等级汇总 + 关闭
	UHorizontalBox* Header = WidgetTree->ConstructWidget<UHorizontalBox>(UHorizontalBox::StaticClass());
	UTextBlock* Title = MakeText(WidgetTree, TEXT("技能"), LDUIColors::PaperText, 44.f);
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

	// 技能列表（滚动；五行由 RefreshAll 生成。五行本就放得下，
	// 滚动只作 WBP 改小面板/放大字号时的兜底，不压行高。）
	SkillScroll = WidgetTree->ConstructWidget<UScrollBox>(
		UScrollBox::StaticClass(), TEXT("SkillScroll"));
	AddContentRow(SkillScroll.Get(), true, 12.f);

	// 底部说明一行（纯展示）：口径与组件一致——随实际行动
	// 增长、1 级无增益、10 级封顶，不承诺组件没给的数值。
	UTextBlock* Footer = MakeText(WidgetTree,
		TEXT("熟练度随实际行动增长，各练各的；1 级无增益，10 级封顶。"),
		LDUIColors::MutedText, 28.f);
	AddContentRow(Footer, false, 10.f);
}

void ULDSkillWidget::BindToPlayer(ALDPlayerCharacter* InPlayer)
{
	if (Player.Get() != InPlayer)
	{
		UnbindDelegates();
		Player = InPlayer;
		Skills.Reset();
		CachedSignature.Reset(); // 换玩家强制重建，不沿用旧签名
	}
	ResolveComponents();
	RefreshAll();
}

void ULDSkillWidget::ResolveComponents()
{
	ALDPlayerCharacter* P = Player.Get();
	if (!P)
	{
		return;
	}
	if (!Skills.IsValid())
	{
		Skills = P->Skills
			? P->Skills
			: P->FindComponentByClass<ULDSkillComponent>();
	}
	// 事件驱动刷新（AddUnique 防重复绑定；无 Tick 轮询）。
	// 经验变化与升级两条都绑：升级那次组件先广播经验变化
	// （已带新等级）再广播升级，RefreshAll 签名去重防同帧
	// 重建两次（见头文件注释）。
	if (ULDSkillComponent* S = Skills.Get())
	{
		S->OnSkillXPChanged.AddUniqueDynamic(this,
			&ULDSkillWidget::HandleSkillXPChanged);
		S->OnSkillLevelUp.AddUniqueDynamic(this,
			&ULDSkillWidget::HandleSkillLevelUp);
	}
}

void ULDSkillWidget::UnbindDelegates()
{
	if (ULDSkillComponent* S = Skills.Get())
	{
		S->OnSkillXPChanged.RemoveDynamic(this,
			&ULDSkillWidget::HandleSkillXPChanged);
		S->OnSkillLevelUp.RemoveDynamic(this,
			&ULDSkillWidget::HandleSkillLevelUp);
	}
}

void ULDSkillWidget::RefreshAll()
{
	if (!SkillScroll || !WidgetTree)
	{
		return; // 构造未完成：不缓存签名，NativeConstruct 后再建
	}
	ResolveComponents(); // 组件晚挂/换绑时补接委托
	ULDSkillComponent* S = Skills.Get();

	// 签名去重：五项等级+累计经验全同则显示内容必全同
	// （进度条/增益文案都由这两者推出），跳过重建。
	FString Signature = S ? FString() : FString(TEXT("none"));
	if (S)
	{
		for (int32 Index = 0; Index < ULDSkillComponent::SkillCount; ++Index)
		{
			const ELDSkillType Skill = static_cast<ELDSkillType>(Index);
			Signature += FString::Printf(TEXT("%d:%d;"),
				S->GetSkillLevel(Skill), S->GetTotalXP(Skill));
		}
	}
	if (Signature == CachedSignature)
	{
		return;
	}
	CachedSignature = Signature;

	SkillScroll->ClearChildren();
	if (!S)
	{
		if (SummaryText)
		{
			SummaryText->SetText(FText::FromString(TEXT("未绑定玩家技能")));
		}
		SkillScroll->AddChild(MakeText(WidgetTree,
			TEXT("未绑定玩家技能，打开游戏后重试。"), LDUIColors::MutedText, 34.f));
		return;
	}

	int32 TotalLevel = 0;
	int32 MaxedCount = 0;
	for (int32 Index = 0; Index < ULDSkillComponent::SkillCount; ++Index)
	{
		const ELDSkillType Skill = static_cast<ELDSkillType>(Index);
		const int32 Level = S->GetSkillLevel(Skill);
		const bool bMaxed = S->IsSkillMaxed(Skill);
		TotalLevel += Level;
		if (bMaxed) ++MaxedCount;

		UBorder* RowBorder = WidgetTree->ConstructWidget<UBorder>(UBorder::StaticClass());
		RowBorder->SetBrushColor(bMaxed
			? MaxedRowBackground : LDUIColors::PanelDark);
		RowBorder->SetPadding(FMargin(20.f, 14.f));
		RowBorder->SetVisibility(ESlateVisibility::HitTestInvisible);
		UVerticalBox* RowBox = WidgetTree->ConstructWidget<UVerticalBox>(UVerticalBox::StaticClass());
		RowBorder->SetContent(RowBox);

		// 标题行：技能名 + 等级（左），当前增益实数（右）。
		// 增益文案直用组件 GetBenefitSummaryText，与升级 Toast
		// 同口径（如「采集产量 +4%」），面板不自算倍率。
		UHorizontalBox* TitleRow = WidgetTree->ConstructWidget<UHorizontalBox>(UHorizontalBox::StaticClass());
		UTextBlock* NameLabel = MakeText(WidgetTree,
			ULDSkillComponent::GetSkillDisplayName(Skill).ToString(),
			LDUIColors::PaperText, 40.f);
		if (UHorizontalBoxSlot* Slot = TitleRow->AddChildToHorizontalBox(NameLabel))
		{
			Slot->SetSize(FSlateChildSize(ESlateSizeRule::Automatic));
			Slot->SetVerticalAlignment(VAlign_Center);
			Slot->SetPadding(FMargin(0.f, 0.f, 20.f, 0.f));
		}
		UTextBlock* LevelLabel = MakeText(WidgetTree,
			bMaxed
				? FString::Printf(TEXT("Lv.%d 满级"), Level)
				: FString::Printf(TEXT("Lv.%d"), Level),
			LDUIColors::RustAccent, 40.f);
		if (UHorizontalBoxSlot* Slot = TitleRow->AddChildToHorizontalBox(LevelLabel))
		{
			Slot->SetSize(FSlateChildSize(ESlateSizeRule::Automatic));
			Slot->SetVerticalAlignment(VAlign_Center);
		}
		UTextBlock* BenefitLabel = MakeText(WidgetTree,
			FString::Printf(TEXT("当前增益：%s"),
				*S->GetBenefitSummaryText(Skill).ToString()),
			LDUIColors::AshYellow, 32.f, ETextJustify::Right);
		if (UHorizontalBoxSlot* Slot = TitleRow->AddChildToHorizontalBox(BenefitLabel))
		{
			Slot->SetSize(FSlateChildSize(ESlateSizeRule::Fill));
			Slot->SetVerticalAlignment(VAlign_Center);
			Slot->SetPadding(FMargin(20.f, 0.f, 0.f, 0.f));
		}
		RowBox->AddChildToVerticalBox(TitleRow);

		// 经验进度条：本级进度 0~1（满级恒 1，组件口径）。
		UProgressBar* XPBar = WidgetTree->ConstructWidget<UProgressBar>(UProgressBar::StaticClass());
		XPBar->SetFillColorAndOpacity(LDUIColors::RustAccent);
		XPBar->SetPercent(S->GetLevelProgress01(Skill));
		XPBar->SetVisibility(ESlateVisibility::HitTestInvisible);
		if (UVerticalBoxSlot* Slot = RowBox->AddChildToVerticalBox(
			WrapSize(WidgetTree, XPBar, 0.f, XPBarHeight)))
		{
			Slot->SetPadding(FMargin(0.f, 10.f, 0.f, 0.f));
		}

		// 经验行：本级已攒/升下一级所需 + 累计（左），还差
		// 多少升级（右）；满级只显累计，不再报所需。
		UHorizontalBox* XPRow = WidgetTree->ConstructWidget<UHorizontalBox>(UHorizontalBox::StaticClass());
		const FString XPText = bMaxed
			? FString::Printf(TEXT("经验已满级 · 累计 %d"), S->GetTotalXP(Skill))
			: FString::Printf(TEXT("本级经验 %d / %d · 累计 %d"),
				S->GetXPIntoCurrentLevel(Skill),
				S->GetXPRequiredForNextLevel(Skill),
				S->GetTotalXP(Skill));
		UTextBlock* XPLabel = MakeText(WidgetTree, XPText,
			LDUIColors::MutedText, 30.f);
		if (UHorizontalBoxSlot* Slot = XPRow->AddChildToHorizontalBox(XPLabel))
		{
			Slot->SetSize(FSlateChildSize(ESlateSizeRule::Fill));
			Slot->SetVerticalAlignment(VAlign_Center);
		}
		if (!bMaxed)
		{
			const int32 Remaining = S->GetXPRequiredForNextLevel(Skill)
				- S->GetXPIntoCurrentLevel(Skill);
			UTextBlock* RemainingLabel = MakeText(WidgetTree,
				FString::Printf(TEXT("距 Lv.%d 还差 %d"), Level + 1, Remaining),
				LDUIColors::MutedText, 30.f, ETextJustify::Right);
			if (UHorizontalBoxSlot* Slot = XPRow->AddChildToHorizontalBox(RemainingLabel))
			{
				Slot->SetSize(FSlateChildSize(ESlateSizeRule::Automatic));
				Slot->SetVerticalAlignment(VAlign_Center);
				Slot->SetPadding(FMargin(20.f, 0.f, 0.f, 0.f));
			}
		}
		if (UVerticalBoxSlot* Slot = RowBox->AddChildToVerticalBox(XPRow))
		{
			Slot->SetPadding(FMargin(0.f, 8.f, 0.f, 0.f));
		}

		if (UScrollBoxSlot* Slot = Cast<UScrollBoxSlot>(SkillScroll->AddChild(RowBorder)))
		{
			Slot->SetPadding(FMargin(0.f, 0.f, 0.f, 10.f));
		}
	}

	if (SummaryText)
	{
		SummaryText->SetText(FText::FromString(FString::Printf(
			TEXT("总等级 %d/%d · 已满级 %d/%d"),
			TotalLevel,
			ULDSkillComponent::SkillCount * ULDSkillComponent::MaxSkillLevel,
			MaxedCount, ULDSkillComponent::SkillCount)));
	}
}

void ULDSkillWidget::PlayClick()
{
	if (ULDAudioManager* Audio = ULDAudioManager::Get(this)) Audio->PlayUIClick();
}

void ULDSkillWidget::HandleCloseClicked()
{
	PlayClick();
	OnClosed.Broadcast(); // HUD 收起面板（同图鉴/成就面板口径）
}

void ULDSkillWidget::HandleSkillXPChanged(ELDSkillType /*Skill*/,
	int32 /*Level*/, int32 /*XPIntoLevel*/, int32 /*XPForNextLevel*/)
{
	// 面板开着才重建；收起时打开再 RefreshAll（采集/击杀高频
	// 经验事件在关面板时零重建开销，手机省电口径，同图鉴面板）。
	if (GetVisibility() != ESlateVisibility::Collapsed)
	{
		RefreshAll();
	}
}

void ULDSkillWidget::HandleSkillLevelUp(ELDSkillType /*Skill*/,
	int32 /*NewLevel*/, FText /*SkillName*/)
{
	// 升级 Toast 由主角既有订阅负责，本面板只刷新显示；与经验
	// 变化同帧到达时签名去重，只重建一次（见头文件注释）。
	if (GetVisibility() != ESlateVisibility::Collapsed)
	{
		RefreshAll();
	}
}

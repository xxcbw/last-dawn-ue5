#include "UI/LDCodexWidget.h"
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
constexpr float TabButtonHeight = 96.f;

// 已解锁行底：暖锈褐半透明（与成就面板同色，未解锁炭黑行底区分）。
const FLinearColor UnlockedRowBackground(0.170f, 0.115f, 0.070f, 0.58f);
// 未解锁文字灰：比 MutedText 再压一档，整行灰显但可读。
const FLinearColor LockedText(0.450f, 0.425f, 0.360f, 1.0f);

const TCHAR* CategoryName(ELDCodexCategory Category)
{
	switch (Category)
	{
	case ELDCodexCategory::Infected: return TEXT("感染者");
	case ELDCodexCategory::Animal:   return TEXT("动物");
	case ELDCodexCategory::Item:     return TEXT("物品");
	case ELDCodexCategory::Location: return TEXT("地点");
	}
	return TEXT("图鉴");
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

void ULDCodexWidget::NativeConstruct()
{
	Super::NativeConstruct();
	// 根不吃触摸：面板吃，空白穿透到摇杆/视角（不暂停游戏，
	// 跟随成就/任务/背包面板惯例）。
	SetVisibility(ESlateVisibility::SelfHitTestInvisible);
	BuildFallbackIfNeeded();
	if (BtnClose) BtnClose->OnClicked.AddUniqueDynamic(this, &ULDCodexWidget::HandleCloseClicked);
	ResolveComponents(); // BindToPlayer 可能早于构造，这里补接委托
	RefreshAll();
}

void ULDCodexWidget::NativeDestruct()
{
	UnbindDelegates();
	Super::NativeDestruct();
}

void ULDCodexWidget::BuildFallbackIfNeeded()
{
	if (!WidgetTree)
	{
		return;
	}
	const bool bAllBound = PanelBorder && SummaryText && BtnClose && TabBox && EntryScroll;
	if (!bAllBound)
	{
		UCanvasPanel* Root = WidgetTree->ConstructWidget<UCanvasPanel>(
			UCanvasPanel::StaticClass(), TEXT("CodexRoot"));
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

		// 标题行：图鉴 + 完成度汇总 + 关闭
		UHorizontalBox* Header = WidgetTree->ConstructWidget<UHorizontalBox>(UHorizontalBox::StaticClass());
		UTextBlock* Title = MakeText(WidgetTree, TEXT("图鉴"), LDUIColors::PaperText, 44.f);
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

		// 分类页签行（按钮由下方统一生成进 TabBox）
		TabBox = WidgetTree->ConstructWidget<UHorizontalBox>(
			UHorizontalBox::StaticClass(), TEXT("TabBox"));
		AddContentRow(TabBox.Get(), false, 12.f);

		// 条目列表（滚动；行由 RefreshAll 生成）
		EntryScroll = WidgetTree->ConstructWidget<UScrollBox>(
			UScrollBox::StaticClass(), TEXT("EntryScroll"));
		AddContentRow(EntryScroll.Get(), true, 12.f);
	}

	// 页签按钮只生成一次（C++ 兜底与 WBP 绑 TabBox 两条路共用）。
	if (TabBox && TabButtons.IsEmpty())
	{
		static const ELDCodexCategory Categories[] = {
			ELDCodexCategory::Infected, ELDCodexCategory::Animal,
			ELDCodexCategory::Item, ELDCodexCategory::Location };
		for (const ELDCodexCategory Category : Categories)
		{
			UButton* Tab = MakeButton(WidgetTree,
				FName(FString::Printf(TEXT("BtnTab_%d"), static_cast<int32>(Category))),
				CategoryName(Category));
			switch (Category)
			{
			case ELDCodexCategory::Infected:
				Tab->OnClicked.AddUniqueDynamic(this, &ULDCodexWidget::HandleTabInfected); break;
			case ELDCodexCategory::Animal:
				Tab->OnClicked.AddUniqueDynamic(this, &ULDCodexWidget::HandleTabAnimal); break;
			case ELDCodexCategory::Item:
				Tab->OnClicked.AddUniqueDynamic(this, &ULDCodexWidget::HandleTabItem); break;
			case ELDCodexCategory::Location:
				Tab->OnClicked.AddUniqueDynamic(this, &ULDCodexWidget::HandleTabLocation); break;
			}
			TabButtons.Add(Tab);
			if (UHorizontalBoxSlot* S = TabBox->AddChildToHorizontalBox(
				WrapSize(WidgetTree, Tab, 0.f, TabButtonHeight)))
			{
				S->SetSize(FSlateChildSize(ESlateSizeRule::Fill));
				S->SetPadding(FMargin(0.f, 0.f, 10.f, 0.f));
			}
		}
	}
}

void ULDCodexWidget::BindToPlayer(ALDPlayerCharacter* InPlayer)
{
	if (Player.Get() != InPlayer)
	{
		UnbindDelegates();
		Player = InPlayer;
		Codex.Reset();
		CurrentCategory = ELDCodexCategory::Infected; // 换玩家回第一页签
	}
	ResolveComponents();
	RefreshAll();
}

void ULDCodexWidget::ResolveComponents()
{
	ALDPlayerCharacter* P = Player.Get();
	if (!P)
	{
		return;
	}
	if (!Codex.IsValid())
	{
		// 主角暂无图鉴字段（集成层挂组件时可加），按类查找即可。
		Codex = P->FindComponentByClass<ULDCodexComponent>();
	}
	// 事件驱动刷新（AddUnique 防重复绑定；无 Tick 轮询）
	if (ULDCodexComponent* C = Codex.Get())
	{
		C->OnEntryUnlocked.AddUniqueDynamic(this,
			&ULDCodexWidget::HandleEntryUnlocked);
	}
}

void ULDCodexWidget::UnbindDelegates()
{
	if (ULDCodexComponent* C = Codex.Get())
	{
		C->OnEntryUnlocked.RemoveDynamic(this,
			&ULDCodexWidget::HandleEntryUnlocked);
	}
}

void ULDCodexWidget::SetCategory(ELDCodexCategory InCategory)
{
	CurrentCategory = InCategory;
	RefreshAll();
}

void ULDCodexWidget::RefreshTabs()
{
	ULDCodexComponent* C = Codex.Get();
	for (int32 Index = 0; Index < TabButtons.Num(); ++Index)
	{
		UButton* Tab = TabButtons[Index];
		if (!Tab)
		{
			continue;
		}
		const ELDCodexCategory Category = static_cast<ELDCodexCategory>(Index);
		// 页签文案带分类完成度；选中页签锈橙底、未选中常态底。
		const FString Label = C
			? FString::Printf(TEXT("%s %d/%d"), CategoryName(Category),
				C->GetUnlockedCountByCategory(Category),
				C->GetTotalCountByCategory(Category))
			: FString(CategoryName(Category));
		if (UTextBlock* Text = Cast<UTextBlock>(Tab->GetContent()))
		{
			Text->SetText(FText::FromString(Label));
		}
		Tab->SetBackgroundColor(Category == CurrentCategory
			? LDUIColors::ButtonPressed : LDUIColors::ButtonNormal);
	}
}

void ULDCodexWidget::RefreshAll()
{
	if (!EntryScroll || !WidgetTree)
	{
		return;
	}
	RefreshTabs();
	EntryScroll->ClearChildren();
	ULDCodexComponent* C = Codex.Get();
	if (!C)
	{
		if (SummaryText)
		{
			SummaryText->SetText(FText::FromString(TEXT("未绑定玩家图鉴")));
		}
		EntryScroll->AddChild(MakeText(WidgetTree,
			TEXT("未绑定玩家图鉴，打开游戏后重试。"), LDUIColors::MutedText, 34.f));
		return;
	}
	if (SummaryText)
	{
		SummaryText->SetText(FText::FromString(FString::Printf(
			TEXT("完成度 %d/%d"), C->GetUnlockedCount(), C->GetTotalCount())));
	}

	// 当前分类全部条目都列（含未解锁，不藏条目；顺序由组件
	// GetEntryIdsByCategory 按 SortOrder 保证）。
	for (const FName Id : C->GetEntryIdsByCategory(CurrentCategory))
	{
		const FLDCodexEntryDef* Def = C->FindDef(Id);
		if (!Def)
		{
			continue;
		}
		const bool bUnlocked = C->IsUnlocked(Id);
		UBorder* RowBorder = WidgetTree->ConstructWidget<UBorder>(UBorder::StaticClass());
		RowBorder->SetBrushColor(bUnlocked
			? UnlockedRowBackground : LDUIColors::PanelDark);
		RowBorder->SetPadding(FMargin(20.f, 14.f));
		RowBorder->SetVisibility(ESlateVisibility::HitTestInvisible);
		UVerticalBox* RowBox = WidgetTree->ConstructWidget<UVerticalBox>(UVerticalBox::StaticClass());
		RowBorder->SetContent(RowBox);

		// 标题行：已解锁锈橙「✓ 名称」，未解锁只显「???」灰显
		// （不剧透名称与描述，收集感靠探索解锁）。
		const FString TitleLine = bUnlocked
			? FString::Printf(TEXT("✓ %s"),
				Def->Title.IsEmpty() ? *Id.ToString() : *Def->Title.ToString())
			: FString(TEXT("???"));
		UTextBlock* TitleLabel = MakeText(WidgetTree, TitleLine,
			bUnlocked ? LDUIColors::RustAccent : LockedText, 38.f);
		RowBox->AddChildToVerticalBox(TitleLabel);

		// 正文：已解锁才显一句话描述；未解锁整行只有「???」。
		if (bUnlocked && !Def->Description.IsEmpty())
		{
			UTextBlock* BodyLabel = MakeText(WidgetTree,
				Def->Description.ToString(), LDUIColors::MutedText, 32.f);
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
}

void ULDCodexWidget::PlayClick()
{
	if (ULDAudioManager* Audio = ULDAudioManager::Get(this)) Audio->PlayUIClick();
}

void ULDCodexWidget::HandleCloseClicked()
{
	PlayClick();
	OnClosed.Broadcast(); // HUD 收起面板（同成就/任务面板口径）
}

void ULDCodexWidget::HandleTabInfected() { PlayClick(); SetCategory(ELDCodexCategory::Infected); }
void ULDCodexWidget::HandleTabAnimal()   { PlayClick(); SetCategory(ELDCodexCategory::Animal); }
void ULDCodexWidget::HandleTabItem()     { PlayClick(); SetCategory(ELDCodexCategory::Item); }
void ULDCodexWidget::HandleTabLocation() { PlayClick(); SetCategory(ELDCodexCategory::Location); }

void ULDCodexWidget::HandleEntryUnlocked(FName /*EntryId*/,
	ELDCodexCategory /*Category*/, FText /*Title*/, FText /*Description*/)
{
	// 面板开着才重建；收起时打开再 RefreshAll（采集高频解锁在
	// 关面板时零重建开销，手机省电口径，与成就面板一致）。
	if (GetVisibility() != ESlateVisibility::Collapsed)
	{
		RefreshAll();
	}
}

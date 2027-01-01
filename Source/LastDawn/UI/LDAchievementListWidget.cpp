#include "UI/LDAchievementListWidget.h"
#include "Audio/LDAudioManager.h"
#include "LDPlayerCharacter.h"
#include "Styling/SlateColor.h"
#include "Styling/SlateTypes.h"
#include "Kismet/GameplayStatics.h"
#include "Systems/LDAchievementComponent.h"
#include "World/LDCompanionDog.h"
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

// 已解锁行底：暖锈褐半透明（比 PanelDark 暖一档，与未解锁
// 炭黑行底区分，仍低饱和不鲜艳）。
const FLinearColor UnlockedRowBackground(0.170f, 0.115f, 0.070f, 0.58f);
// 未解锁文字灰：比 MutedText 再压一档，整行灰显但可读。
const FLinearColor LockedText(0.450f, 0.425f, 0.360f, 1.0f);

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

// 已知分类的固定显示顺序；未知分类排其后（按名称稳定排序）。
int32 CategoryOrder(const FString& Category)
{
	if (Category == TEXT("战斗")) return 0;
	if (Category == TEXT("生存")) return 1;
	if (Category == TEXT("营地")) return 2;
	if (Category == TEXT("探索")) return 3;
	return 4;
}
} // namespace

void ULDAchievementListWidget::NativeConstruct()
{
	Super::NativeConstruct();
	// 根不吃触摸：面板吃，空白穿透到摇杆/视角（不暂停游戏，
	// 跟随任务/背包/制作面板惯例）。
	SetVisibility(ESlateVisibility::SelfHitTestInvisible);
	BuildFallbackIfNeeded();
	if (BtnClose) BtnClose->OnClicked.AddUniqueDynamic(this, &ULDAchievementListWidget::HandleCloseClicked);
	ResolveComponents(); // BindToPlayer 可能早于构造，这里补接委托
	RefreshAll();
}

void ULDAchievementListWidget::NativeDestruct()
{
	UnbindDelegates();
	Super::NativeDestruct();
}

void ULDAchievementListWidget::BuildFallbackIfNeeded()
{
	if (!WidgetTree)
	{
		return;
	}
	const bool bAllBound = PanelBorder && SummaryText && BtnClose && AchievementScroll;
	if (bAllBound)
	{
		return;
	}

	UCanvasPanel* Root = WidgetTree->ConstructWidget<UCanvasPanel>(
		UCanvasPanel::StaticClass(), TEXT("AchievementListRoot"));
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

	// 标题行：成就 + 已解锁汇总 + 关闭
	UHorizontalBox* Header = WidgetTree->ConstructWidget<UHorizontalBox>(UHorizontalBox::StaticClass());
	UTextBlock* Title = MakeText(WidgetTree, TEXT("成就"), LDUIColors::PaperText, 44.f);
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

	// 分组成就列表（滚动；行由 RefreshAll 生成）
	AchievementScroll = WidgetTree->ConstructWidget<UScrollBox>(
		UScrollBox::StaticClass(), TEXT("AchievementScroll"));
	AddContentRow(AchievementScroll.Get(), true, 12.f);
}

void ULDAchievementListWidget::BindToPlayer(ALDPlayerCharacter* InPlayer)
{
	if (Player.Get() != InPlayer)
	{
		UnbindDelegates();
		Player = InPlayer;
		Achievement.Reset();
		ProgressSnapshot.Reset(); // 旧玩家的进度快照不串到新玩家
	}
	ResolveComponents();
	RefreshAll();
}

void ULDAchievementListWidget::ResolveComponents()
{
	ALDPlayerCharacter* P = Player.Get();
	if (!P)
	{
		return;
	}
	if (!Achievement.IsValid())
	{
		Achievement = P->Achievement ? P->Achievement
			: P->FindComponentByClass<ULDAchievementComponent>();
	}
	// 事件驱动刷新（AddUnique 防重复绑定；无 Tick 轮询）
	if (ULDAchievementComponent* A = Achievement.Get())
	{
		A->OnAchievementUnlocked.AddUniqueDynamic(this,
			&ULDAchievementListWidget::HandleAchievementUnlocked);
		A->OnAchievementProgressChanged.AddUniqueDynamic(this,
			&ULDAchievementListWidget::HandleAchievementProgressChanged);
	}
}

void ULDAchievementListWidget::UnbindDelegates()
{
	if (ULDAchievementComponent* A = Achievement.Get())
	{
		A->OnAchievementUnlocked.RemoveDynamic(this,
			&ULDAchievementListWidget::HandleAchievementUnlocked);
		A->OnAchievementProgressChanged.RemoveDynamic(this,
			&ULDAchievementListWidget::HandleAchievementProgressChanged);
	}
}

void ULDAchievementListWidget::RefreshAll()
{
	if (!AchievementScroll || !WidgetTree)
	{
		return;
	}
	ULDAchievementComponent* A = Achievement.Get();
	if (A)
	{
		// 打开刷新前校准碎片进度：读档恢复顺序若变/其他路径恢复
		// 漏同步时，首开也不显 0/10（取最大值防回退，组件内判定）。
		A->SyncFragmentProgressFromStory();
		// 伙伴犬补解锁校准：读档已收服犬不广播 OnAdopted、本
		// 成就上线前已收服的存档无「长夜有伴」Id，打开面板时
		// 按犬当前状态静默补解锁（不弹 Toast，口径见成就组件
		// 头文件）。犬弱引用缓存，扫全图只发生在首次/犬失效
		// 后；关卡没摆犬则每次刷新扫一次、无犬不补不崩。
		if (!CachedDog.IsValid())
		{
			TArray<AActor*> DogActors;
			UGameplayStatics::GetAllActorsOfClass(this,
				ALDCompanionDog::StaticClass(), DogActors);
			for (AActor* Actor : DogActors)
			{
				if (ALDCompanionDog* Dog = Cast<ALDCompanionDog>(Actor))
				{
					if (!Dog->IsActorBeingDestroyed())
					{
						CachedDog = Dog;
						break; // 全图只放一只（存档口径），取第一只
					}
				}
			}
		}
		if (ALDCompanionDog* Dog = CachedDog.Get())
		{
			A->SyncCompanionDogAdopted(Dog->IsAdopted());
		}
		// 繁荣庄园补解锁校准：按同体繁荣度历史最高等级静默
		// 补解锁（不弹 Toast，口径见成就组件头文件）；读档
		// 静默复算已校准过一次，这里兜恢复顺序变化等漏同步。
		A->SyncProsperityManor();
	}
	AchievementScroll->ClearChildren();
	if (!A)
	{
		if (SummaryText)
		{
			SummaryText->SetText(FText::FromString(TEXT("未绑定玩家成就")));
		}
		AchievementScroll->AddChild(MakeText(WidgetTree,
			TEXT("未绑定玩家成就，打开游戏后重试。"), LDUIColors::MutedText, 34.f));
		return;
	}

	// 收集全部成就定义（16 个全列，未解锁不藏；总数动态统计，
	// 汇总 x/16 不写死，定义表加成就自动显示）。
	struct FAchievementRow
	{
		FName Id;
		const FLDAchievementDef* Def = nullptr;
		bool bUnlocked = false;
		int32 Progress = 0;
	};
	TMap<FString, TArray<FAchievementRow>> Groups;
	int32 TotalCount = 0;
	for (const FName Id : A->GetAllAchievementIds())
	{
		const FLDAchievementDef* Def = A->FindDef(Id);
		if (!Def)
		{
			continue;
		}
		FAchievementRow Row;
		Row.Id = Id;
		Row.Def = Def;
		Row.bUnlocked = A->IsUnlocked(Id);
		// 进度：组件计数与委托快照取大防回退（碎片计数已落盘+
		// 打开时校准，快照只作双保险），已解锁恒满格（钳制兜底）。
		Row.Progress = FMath::Clamp(
			FMath::Max(A->GetProgress(Id), ProgressSnapshot.FindRef(Id)),
			0, FMath::Max(Def->TargetCount, 1));
		const FString Category = Def->Category.IsEmpty()
			? FString(TEXT("其他")) : Def->Category.ToString();
		Groups.FindOrAdd(Category).Add(Row);
		++TotalCount;
	}
	if (SummaryText)
	{
		SummaryText->SetText(FText::FromString(FString::Printf(
			TEXT("已解锁 %d/%d"), A->GetUnlockedCount(), TotalCount)));
	}

	// 分组顺序：战斗/生存/营地/探索固定，未知分类在其后按名称。
	TArray<FString> Categories;
	Groups.GetKeys(Categories);
	Categories.Sort([](const FString& X, const FString& Y)
	{
		const int32 OrderX = CategoryOrder(X);
		const int32 OrderY = CategoryOrder(Y);
		return OrderX != OrderY ? OrderX < OrderY : X < Y;
	});

	for (const FString& Category : Categories)
	{
		TArray<FAchievementRow>& Rows = Groups[Category];
		// 组内：已解锁在前，其余按目标数、名称稳定排序
		// （定义表为 TMap，原始顺序不保证）。
		Rows.Sort([](const FAchievementRow& X, const FAchievementRow& Y)
		{
			if (X.bUnlocked != Y.bUnlocked) return X.bUnlocked;
			if (X.Def->TargetCount != Y.Def->TargetCount)
			{
				return X.Def->TargetCount < Y.Def->TargetCount;
			}
			return X.Def->Title.ToString() < Y.Def->Title.ToString();
		});

		UTextBlock* GroupLabel = MakeText(WidgetTree, Category,
			LDUIColors::AshYellow, 38.f);
		if (UScrollBoxSlot* S = Cast<UScrollBoxSlot>(AchievementScroll->AddChild(GroupLabel)))
		{
			S->SetPadding(FMargin(0.f, 16.f, 0.f, 8.f));
		}
		for (const FAchievementRow& Row : Rows)
		{
			UBorder* RowBorder = WidgetTree->ConstructWidget<UBorder>(UBorder::StaticClass());
			RowBorder->SetBrushColor(Row.bUnlocked
				? UnlockedRowBackground : LDUIColors::PanelDark);
			RowBorder->SetPadding(FMargin(20.f, 14.f));
			RowBorder->SetVisibility(ESlateVisibility::HitTestInvisible);
			UVerticalBox* RowBox = WidgetTree->ConstructWidget<UVerticalBox>(UVerticalBox::StaticClass());
			RowBorder->SetContent(RowBox);

			// 标题行：已解锁锈橙「✓ 名称【已解锁】」，未解锁灰显。
			const FString Title = Row.Def->Title.IsEmpty()
				? Row.Id.ToString() : Row.Def->Title.ToString();
			const FString TitleLine = Row.bUnlocked
				? FString::Printf(TEXT("✓ %s【已解锁】"), *Title)
				: FString::Printf(TEXT("%s【未解锁】"), *Title);
			UTextBlock* TitleLabel = MakeText(WidgetTree, TitleLine,
				Row.bUnlocked ? LDUIColors::RustAccent : LockedText, 38.f);
			RowBox->AddChildToVerticalBox(TitleLabel);

			// 正文：描述 + 累计型进度 x/y（一次性只靠状态标记）。
			FString Body = Row.Def->Description.ToString();
			if (Row.Def->TargetCount > 1)
			{
				if (!Body.IsEmpty()) Body += TEXT("\n");
				Body += FString::Printf(TEXT("进度 %d/%d"),
					Row.Progress, Row.Def->TargetCount);
			}
			if (!Body.IsEmpty())
			{
				UTextBlock* BodyLabel = MakeText(WidgetTree, Body,
					Row.bUnlocked ? LDUIColors::MutedText : LockedText, 32.f);
				if (UVerticalBoxSlot* S = RowBox->AddChildToVerticalBox(BodyLabel))
				{
					S->SetPadding(FMargin(0.f, 6.f, 0.f, 0.f));
				}
			}
			if (UScrollBoxSlot* S = Cast<UScrollBoxSlot>(AchievementScroll->AddChild(RowBorder)))
			{
				S->SetPadding(FMargin(0.f, 0.f, 0.f, 10.f));
			}
		}
	}
}

void ULDAchievementListWidget::PlayClick()
{
	if (ULDAudioManager* Audio = ULDAudioManager::Get(this)) Audio->PlayUIClick();
}

void ULDAchievementListWidget::HandleCloseClicked()
{
	PlayClick();
	OnClosed.Broadcast(); // HUD 收起面板（同任务/背包面板口径）
}

void ULDAchievementListWidget::HandleAchievementUnlocked(FName AchievementId,
	FText /*Title*/, FText /*Description*/)
{
	// 解锁即满格快照；面板开着才重建，收起时打开再 RefreshAll。
	if (ULDAchievementComponent* A = Achievement.Get())
	{
		if (const FLDAchievementDef* Def = A->FindDef(AchievementId))
		{
			ProgressSnapshot.Add(AchievementId, Def->TargetCount);
		}
	}
	if (GetVisibility() != ESlateVisibility::Collapsed)
	{
		RefreshAll();
	}
}

void ULDAchievementListWidget::HandleAchievementProgressChanged(FName AchievementId,
	int32 Current, int32 /*Target*/)
{
	// 只记快照防显示回退；高频计数（采集/击杀）在面板收起时
	// 不重建列表，开着才刷新（手机省电口径）。
	ProgressSnapshot.Add(AchievementId, Current);
	if (GetVisibility() != ESlateVisibility::Collapsed)
	{
		RefreshAll();
	}
}

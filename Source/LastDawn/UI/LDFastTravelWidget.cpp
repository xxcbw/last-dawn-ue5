#include "UI/LDFastTravelWidget.h"
#include "Audio/LDAudioManager.h"
#include "LDPlayerCharacter.h"
#include "Styling/SlateColor.h"
#include "Styling/SlateTypes.h"
#include "Systems/LDInventoryComponent.h"
#include "Systems/LDItemTypes.h"
#include "UI/LDUICommon.h"
#include "World/LDFastTravelSign.h"
#include "World/LDMotorcycle.h"
#include "Kismet/GameplayStatics.h"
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
constexpr float RowButtonHeight = 104.f;

// 未解锁/不可传文字灰（与图鉴面板未解锁灰同值，整行灰显可读）。
const FLinearColor LockedText(0.450f, 0.425f, 0.360f, 1.0f);

// 骑乘禁传文案（口径见头文件）：顶部提示行/点选失败 Toast 用
// 长句（说清先下车、车停路牌旁不会丢），行内原因用短句。
const TCHAR* RidingNoticeText =
	TEXT("你正骑着摩托车，先下车再赶路。摩托车会停在这块路牌旁，不会丢；下车后列表会自动恢复。");
const TCHAR* RidingRowReasonText =
	TEXT("骑乘中不能赶路，先下车再走。");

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

void ULDFastTravelWidget::NativeConstruct()
{
	Super::NativeConstruct();
	// 根不吃触摸：面板吃，空白穿透到摇杆/视角（不暂停游戏，
	// 跟随图鉴/背包面板惯例）。
	SetVisibility(ESlateVisibility::SelfHitTestInvisible);
	BuildFallbackIfNeeded();
	if (BtnClose) BtnClose->OnClicked.AddUniqueDynamic(this, &ULDFastTravelWidget::HandleCloseClicked);
	RefreshAll();
}

void ULDFastTravelWidget::BuildFallbackIfNeeded()
{
	if (!WidgetTree)
	{
		return;
	}
	const bool bAllBound = PanelBorder && SummaryText && BtnClose && DestinationScroll;
	if (bAllBound)
	{
		return;
	}
	UCanvasPanel* Root = WidgetTree->ConstructWidget<UCanvasPanel>(
		UCanvasPanel::StaticClass(), TEXT("FastTravelRoot"));
	WidgetTree->RootWidget = Root;

	// 面板占满 HUD 给的矩形（1400×880 居中，见头文件注释）。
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

	// 标题行：快速旅行 + 汇总 + 关闭
	UHorizontalBox* Header = WidgetTree->ConstructWidget<UHorizontalBox>(UHorizontalBox::StaticClass());
	UTextBlock* Title = MakeText(WidgetTree, TEXT("快速旅行"), LDUIColors::PaperText, 44.f);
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

	// 目的地列表（滚动；行由 RefreshAll 生成）
	DestinationScroll = WidgetTree->ConstructWidget<UScrollBox>(
		UScrollBox::StaticClass(), TEXT("DestinationScroll"));
	AddContentRow(DestinationScroll.Get(), true, 12.f);
}

void ULDFastTravelWidget::BindToPlayer(ALDPlayerCharacter* InPlayer)
{
	Player = InPlayer;
	RefreshAll();
}

void ULDFastTravelWidget::SetSign(ALDFastTravelSign* InSign)
{
	Sign = InSign;
	RefreshAll();
}

void ULDFastTravelWidget::CloseSession()
{
	Sign.Reset();
	RowButtons.Reset();
	RowSignIds.Reset();
}

void ULDFastTravelWidget::RefreshAll()
{
	if (!DestinationScroll || !WidgetTree)
	{
		return;
	}
	DestinationScroll->ClearChildren();
	RowButtons.Reset();
	RowSignIds.Reset();

	ALDFastTravelSign* FromSign = Sign.Get();
	ALDPlayerCharacter* P = Player.Get();
	if (!FromSign)
	{
		if (SummaryText)
		{
			SummaryText->SetText(FText::FromString(TEXT("未站在路牌旁")));
		}
		DestinationScroll->AddChild(MakeText(WidgetTree,
			TEXT("走到一块路牌旁，按交互查看可去的路。"), LDUIColors::MutedText, 34.f));
		return;
	}

	const TArray<FLDFastTravelDestination> Destinations =
		FromSign->GetTravelDestinations(P);
	int32 UnlockedCount = 0;
	for (const FLDFastTravelDestination& Dest : Destinations)
	{
		if (Dest.bUnlocked) ++UnlockedCount;
	}
	// 汇总：出发牌 + 已解锁 x/y + 身上旧世币（费用对照，币数
	// 读背包真值；无背包时不报币数，不编造）。
	FString Summary = FString::Printf(TEXT("%s · 已解锁 %d/%d"),
		*FromSign->DisplayName.ToString(), UnlockedCount, Destinations.Num());
	if (P && P->InventoryComp)
	{
		Summary += FString::Printf(TEXT(" · 旧世币 %d"),
			P->InventoryComp->CountItem(LDItems::OldCoinItemId()));
	}
	if (SummaryText)
	{
		SummaryText->SetText(FText::FromString(Summary));
	}

	// 骑乘把关（口径见头文件）：打开/刷新时查一次。骑乘中全行
	// 灰显并在列表顶部放提示行；绑该车上下车事件，面板开着
	// 下车自动刷新恢复（事件驱动，无 Tick）。骑乘时不再逐行
	// 调 CanTravelTo——原因已由骑乘短句给出，也免守卫侧写回
	// GuardBlockMessage 等副作用空跑；下车刷新后其它禁传原因
	// （夜间/战斗/币不够）照常逐行预检显出。
	ALDMotorcycle* RiddenMotorcycle = FindRiddenMotorcycle();
	const bool bRiding = RiddenMotorcycle != nullptr;
	if (RiddenMotorcycle)
	{
		RiddenMotorcycle->OnMountedChanged.AddUniqueDynamic(this,
			&ULDFastTravelWidget::HandleMotorcycleMountedChanged);
		DestinationScroll->AddChild(MakeText(WidgetTree,
			RidingNoticeText, LDUIColors::AshYellow, 34.f));
	}

	for (const FLDFastTravelDestination& Dest : Destinations)
	{
		// 每行打开时预检：不可传灰显禁用并写明原因（原因短句
		// 来自路牌侧，与点选失败 Toast 同文案，不另编一套；
		// 骑乘短句例外，见上）。
		ELDFastTravelBlockReason BlockReason = ELDFastTravelBlockReason::None;
		FText ReasonText;
		bool bCanTravel = false;
		if (Dest.bUnlocked && !Dest.bIsCurrent)
		{
			if (bRiding)
			{
				ReasonText = FText::FromString(RidingRowReasonText);
			}
			else
			{
				bCanTravel = FromSign->CanTravelTo(P, Dest.SignId,
					BlockReason, ReasonText);
			}
		}

		FString RowText;
		if (!Dest.bUnlocked)
		{
			// 未解锁遮名、不显费用/距离（不剧透区名，见头文件）
			RowText = TEXT("？？？ · 未解锁（亲自走一趟）");
		}
		else if (Dest.bIsCurrent)
		{
			RowText = FString::Printf(TEXT("%s · 当前位置"),
				*Dest.DisplayName.ToString());
		}
		else
		{
			RowText = FString::Printf(TEXT("%s · %d 米 · 旧世币 %d"),
				*Dest.DisplayName.ToString(),
				FMath::RoundToInt(Dest.DistanceMeters), Dest.TravelCost);
			if (!bCanTravel && !ReasonText.IsEmpty())
			{
				RowText += FString::Printf(TEXT("\n%s"), *ReasonText.ToString());
			}
		}

		UButton* Row = MakeButton(WidgetTree,
			FName(FString::Printf(TEXT("BtnDestination_%d"), RowButtons.Num())),
			RowText, 36.f);
		Row->SetIsEnabled(bCanTravel);
		if (!bCanTravel)
		{
			Row->SetBackgroundColor(LDUIColors::ButtonDisabled);
			if (UTextBlock* Label = Cast<UTextBlock>(Row->GetContent()))
			{
				Label->SetColorAndOpacity(FSlateColor(LockedText));
			}
		}
		Row->OnClicked.AddUniqueDynamic(this,
			&ULDFastTravelWidget::HandleDestinationClicked);
		RowButtons.Add(Row);
		RowSignIds.Add(Dest.SignId);
		if (UScrollBoxSlot* S = Cast<UScrollBoxSlot>(
			DestinationScroll->AddChild(WrapSize(WidgetTree, Row, 0.f, RowButtonHeight))))
		{
			S->SetPadding(FMargin(0.f, 0.f, 0.f, 10.f));
		}
	}
}

ALDMotorcycle* ULDFastTravelWidget::FindRiddenMotorcycle() const
{
	ALDPlayerCharacter* P = Player.Get();
	UWorld* World = GetWorld();
	if (!P || !World)
	{
		return nullptr;
	}
	// 全图摩托个位数，一次性扫描查 GetRider 真值（口径同主角
	// 死亡下车/路牌犬随传）；只在打开刷新与点选时跑，无 Tick。
	TArray<AActor*> MotorcycleActors;
	UGameplayStatics::GetAllActorsOfClass(World,
		ALDMotorcycle::StaticClass(), MotorcycleActors);
	for (AActor* Actor : MotorcycleActors)
	{
		if (ALDMotorcycle* Motorcycle = Cast<ALDMotorcycle>(Actor))
		{
			if (Motorcycle->GetRider() == P)
			{
				return Motorcycle;
			}
		}
	}
	return nullptr;
}

void ULDFastTravelWidget::HandleMotorcycleMountedChanged(
	ALDMotorcycle* /*Motorcycle*/, AActor* Rider, bool /*bMounted*/)
{
	// 只关心本玩家上下车且面板还开着（Sign 未清）；广播时车侧
	// CurrentRider 已更新（上车先设后播/下车先清后播），
	// RefreshAll 复查到的就是新状态。面板已关不动作。
	if (Rider != Player.Get() || !Sign.Get())
	{
		return;
	}
	RefreshAll();
}

void ULDFastTravelWidget::PlayClick()
{
	if (ULDAudioManager* Audio = ULDAudioManager::Get(this)) Audio->PlayUIClick();
}

void ULDFastTravelWidget::HandleCloseClicked()
{
	PlayClick();
	OnClosed.Broadcast(); // HUD 收起面板（同图鉴/储物面板口径）
}

void ULDFastTravelWidget::HandleDestinationClicked()
{
	// 找出当前被按下的行按钮（UButton::IsPressed，口径同收纳盒）。
	int32 ClickedIndex = INDEX_NONE;
	for (int32 i = 0; i < RowButtons.Num() && i < RowSignIds.Num(); ++i)
	{
		if (RowButtons[i] && RowButtons[i]->IsPressed())
		{
			ClickedIndex = i;
			break;
		}
	}
	ALDFastTravelSign* FromSign = Sign.Get();
	ALDPlayerCharacter* P = Player.Get();
	if (ClickedIndex == INDEX_NONE || !FromSign || !P)
	{
		return;
	}
	// 骑乘复查（口径见头文件）：开面板后上车、行还亮着的陈旧
	// 状态下点选到这里拦截——绝不把附着在车上的玩家交给路牌
	// 传送（会扣币却传不走、移动/碰撞/相机全错位）。播错误音、
	// 广播原因给 HUD 转 Toast，并刷新成骑乘灰显+提示行。
	if (FindRiddenMotorcycle())
	{
		if (ULDAudioManager* Audio = ULDAudioManager::Get(this))
		{
			Audio->PlayUIError();
		}
		OnTravelFailed.Broadcast(FText::FromString(RidingNoticeText));
		RefreshAll();
		return;
	}
	// 点选旅行：判定+扣币+传送全在路牌侧（打开预检与点选之间
	// 状态可能已变，判定会重跑）。成功关面板（成功 Toast 走
	// 路牌 OnTravelMessage 既有通道，HUD 已绑）；失败播错误音、
	// 广播原因给 HUD 转 Toast，并刷新列表对齐最新状态。
	FText ReasonText;
	if (FromSign->TravelToSign(P, RowSignIds[ClickedIndex], ReasonText))
	{
		if (ULDAudioManager* Audio = ULDAudioManager::Get(this))
		{
			Audio->PlayUIConfirm();
		}
		OnClosed.Broadcast();
		return;
	}
	if (ULDAudioManager* Audio = ULDAudioManager::Get(this))
	{
		Audio->PlayUIError();
	}
	OnTravelFailed.Broadcast(ReasonText.IsEmpty()
		? FText::FromString(TEXT("现在还不能赶路。")) : ReasonText);
	RefreshAll();
}

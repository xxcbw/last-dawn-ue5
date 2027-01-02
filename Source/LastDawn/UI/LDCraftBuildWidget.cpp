#include "UI/LDCraftBuildWidget.h"
#include "Audio/LDAudioManager.h"
#include "CollisionQueryParams.h"
#include "Engine/World.h"
#include "LDPlayerCharacter.h"
#include "Styling/SlateColor.h"
#include "Kismet/GameplayStatics.h"
#include "Systems/LDBuildingComponent.h"
#include "Systems/LDBuildingDemolishComponent.h"
#include "Systems/LDCraftingComponent.h"
#include "Systems/LDInventoryComponent.h"
#include "World/LDWeatherStation.h" // 气象站至多一座面板置灰（v36）
#include "World/LDRadioTower.h" // 信号塔至多一座面板置灰（v50）
#include "World/LDBatteryBank.h" // 蓄电池组至多2座面板置灰（v38）
#include "UI/LDUICommon.h"
#include "Blueprint/WidgetTree.h"
#include "Components/Border.h"
#include "Components/Button.h"
#include "Components/CanvasPanel.h"
#include "Components/CanvasPanelSlot.h"
#include "Components/HorizontalBox.h"
#include "Components/HorizontalBoxSlot.h"
#include "Components/ScrollBox.h"
#include "Components/SizeBox.h"
#include "Components/TextBlock.h"
#include "Components/VerticalBox.h"
#include "Components/VerticalBoxSlot.h"

namespace
{
// 行高/按钮高（设计单位，横屏手指口径；与收纳盒条目 104 同量级以上）。
constexpr float RowHeight = 132.f;
constexpr float HeaderButtonHeight = 104.f;

UTextBlock* MakeText(UWidgetTree* Tree, const FString& Text,
	const FLinearColor& Color, ETextJustify::Type Justify = ETextJustify::Left)
{
	UTextBlock* Label = Tree->ConstructWidget<UTextBlock>(UTextBlock::StaticClass());
	Label->SetText(FText::FromString(Text));
	Label->SetJustification(Justify);
	Label->SetColorAndOpacity(FSlateColor(Color));
	Label->SetAutoWrapText(true);
	Label->SetVisibility(ESlateVisibility::HitTestInvisible);
	return Label;
}

UButton* MakeButton(UWidgetTree* Tree, const FName& Name, const FString& Text)
{
	UButton* Btn = Tree->ConstructWidget<UButton>(UButton::StaticClass(), Name);
	Btn->SetBackgroundColor(LDUIColors::ButtonNormal);
	Btn->SetContent(MakeText(Tree, Text, LDUIColors::PaperText, ETextJustify::Center));
	return Btn;
}

// 给控件套定高 SizeBox 作大触控目标，返回 SizeBox（原控件仍可单独引用）。
USizeBox* WrapHeight(UWidgetTree* Tree, UWidget* Inner, float Height, float Width = 0.f)
{
	USizeBox* Box = Tree->ConstructWidget<USizeBox>(USizeBox::StaticClass());
	Box->SetHeightOverride(Height);
	if (Width > 0.f)
	{
		Box->SetWidthOverride(Width);
	}
	Box->SetContent(Inner);
	return Box;
}

FString StationText(FName Station)
{
	if (Station == TEXT("Campfire")) return TEXT("篝火");
	if (Station == TEXT("Workbench")) return TEXT("工作台");
	return Station.ToString();
}

FString SnapTypeText(ELDBuildSnapType Type)
{
	switch (Type)
	{
	case ELDBuildSnapType::Foundation: return TEXT("地基");
	case ELDBuildSnapType::Wall:       return TEXT("墙");
	case ELDBuildSnapType::Floor:      return TEXT("地板");
	case ELDBuildSnapType::Roof:       return TEXT("屋顶");
	case ELDBuildSnapType::Prop:       return TEXT("设施");
	}
	return TEXT("构件");
}
} // namespace

void ULDCraftBuildWidget::NativeConstruct()
{
	Super::NativeConstruct();
	// 根不吃触摸：面板/放置条吃，空白穿透到摇杆与视角区（放置模式必需）。
	SetVisibility(ESlateVisibility::SelfHitTestInvisible);
	BuildFallbackIfNeeded();
	if (BtnTabCraft) BtnTabCraft->OnClicked.AddUniqueDynamic(this, &ULDCraftBuildWidget::HandleTabCraftClicked);
	if (BtnTabBuild) BtnTabBuild->OnClicked.AddUniqueDynamic(this, &ULDCraftBuildWidget::HandleTabBuildClicked);
	if (BtnClose)    BtnClose->OnClicked.AddUniqueDynamic(this, &ULDCraftBuildWidget::HandleCloseClicked);
	if (BtnCancelQueueTail)
	{
		BtnCancelQueueTail->OnClicked.AddUniqueDynamic(this, &ULDCraftBuildWidget::HandleCancelQueueTailClicked);
	}
	if (BtnPlaceConfirm) BtnPlaceConfirm->OnClicked.AddUniqueDynamic(this, &ULDCraftBuildWidget::HandlePlaceConfirmClicked);
	if (BtnPlaceRotate)  BtnPlaceRotate->OnClicked.AddUniqueDynamic(this, &ULDCraftBuildWidget::HandlePlaceRotateClicked);
	if (BtnPlaceCancel)  BtnPlaceCancel->OnClicked.AddUniqueDynamic(this, &ULDCraftBuildWidget::HandlePlaceCancelClicked);
	if (BtnRepair)       BtnRepair->OnClicked.AddUniqueDynamic(this, &ULDCraftBuildWidget::HandleRepairClicked);
	if (BtnUpgrade)      BtnUpgrade->OnClicked.AddUniqueDynamic(this, &ULDCraftBuildWidget::HandleUpgradeClicked);
	if (BtnDemolish)
	{
		BtnDemolish->OnClicked.AddUniqueDynamic(this, &ULDCraftBuildWidget::HandleDemolishClicked);
		// 长按入口：按下起长按、松手/滑出取消（触屏与键鼠同事件）
		BtnDemolish->OnPressed.AddUniqueDynamic(this, &ULDCraftBuildWidget::HandleDemolishPressed);
		BtnDemolish->OnReleased.AddUniqueDynamic(this, &ULDCraftBuildWidget::HandleDemolishReleased);
		BtnDemolish->OnUnhovered.AddUniqueDynamic(this, &ULDCraftBuildWidget::HandleDemolishUnhovered);
	}
	ResolveComponents(); // BindToPlayer 可能早于构造，这里补接委托
	SetCraftTabActive(bCraftTabActive);
	RefreshAll();
}

void ULDCraftBuildWidget::NativeDestruct()
{
	CancelDemolishHold(false); // 面板销毁不留进行中的长按
	if (UWorld* World = GetWorld())
	{
		World->GetTimerManager().ClearTimer(PlacementStatusTimer);
	}
	if (ULDBuildingComponent* B = Building.Get())
	{
		B->EndGhostPreview(); // 面板销毁不留悬空预览
	}
	UnbindDelegates();
	Super::NativeDestruct();
}

void ULDCraftBuildWidget::BuildFallbackIfNeeded()
{
	if (!WidgetTree)
	{
		return;
	}
	const bool bAllBound = PanelBorder && BtnTabCraft && BtnTabBuild && BtnClose
		&& CraftScroll && BuildScroll && QueueText && BtnCancelQueueTail && StatusText
		&& PlacementBar && PlacementLabel && BtnPlaceConfirm && BtnPlaceRotate && BtnPlaceCancel
		&& TargetLabel && BtnRepair && BtnUpgrade && BtnDemolish;
	if (!bAllBound)
	{
		UCanvasPanel* Root = WidgetTree->ConstructWidget<UCanvasPanel>(
			UCanvasPanel::StaticClass(), TEXT("CraftBuildRoot"));
		WidgetTree->RootWidget = Root;

		// ---- 面板（占满 HUD 给的 1400×880 矩形）----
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

		// 页签行：制作 / 建造 / 关闭
		UHorizontalBox* Header = WidgetTree->ConstructWidget<UHorizontalBox>(UHorizontalBox::StaticClass());
		BtnTabCraft = MakeButton(WidgetTree, TEXT("BtnTabCraft"), TEXT("制作"));
		BtnTabBuild = MakeButton(WidgetTree, TEXT("BtnTabBuild"), TEXT("建造"));
		BtnClose = MakeButton(WidgetTree, TEXT("BtnClose"), TEXT("关闭"));
		if (UHorizontalBoxSlot* S = Header->AddChildToHorizontalBox(
			WrapHeight(WidgetTree, BtnTabCraft.Get(), HeaderButtonHeight)))
		{
			S->SetSize(FSlateChildSize(ESlateSizeRule::Fill));
		}
		if (UHorizontalBoxSlot* S = Header->AddChildToHorizontalBox(
			WrapHeight(WidgetTree, BtnTabBuild.Get(), HeaderButtonHeight)))
		{
			S->SetSize(FSlateChildSize(ESlateSizeRule::Fill));
			S->SetPadding(FMargin(12.f, 0.f, 0.f, 0.f));
		}
		if (UHorizontalBoxSlot* S = Header->AddChildToHorizontalBox(
			WrapHeight(WidgetTree, BtnClose.Get(), HeaderButtonHeight, 220.f)))
		{
			S->SetSize(FSlateChildSize(ESlateSizeRule::Automatic));
			S->SetPadding(FMargin(12.f, 0.f, 0.f, 0.f));
		}
		AddContentRow(Header, false, 0.f);

		// 两页列表（滚动区占满剩余高度，行在 RowsBox 里）
		CraftScroll = WidgetTree->ConstructWidget<UScrollBox>(UScrollBox::StaticClass(), TEXT("CraftScroll"));
		BuildScroll = WidgetTree->ConstructWidget<UScrollBox>(UScrollBox::StaticClass(), TEXT("BuildScroll"));
		AddContentRow(CraftScroll.Get(), true, 12.f);
		AddContentRow(BuildScroll.Get(), true, 12.f);

		// 制作队列行（仅制作页显示）
		UHorizontalBox* QueueRow = WidgetTree->ConstructWidget<UHorizontalBox>(UHorizontalBox::StaticClass());
		QueueText = MakeText(WidgetTree, TEXT("制作队列：空"), LDUIColors::MutedText);
		if (UHorizontalBoxSlot* S = QueueRow->AddChildToHorizontalBox(QueueText.Get()))
		{
			S->SetSize(FSlateChildSize(ESlateSizeRule::Fill));
			S->SetVerticalAlignment(VAlign_Center);
		}
		BtnCancelQueueTail = MakeButton(WidgetTree, TEXT("BtnCancelQueueTail"), TEXT("取消队尾"));
		if (UHorizontalBoxSlot* S = QueueRow->AddChildToHorizontalBox(
			WrapHeight(WidgetTree, BtnCancelQueueTail.Get(), 96.f, 260.f)))
		{
			S->SetSize(FSlateChildSize(ESlateSizeRule::Automatic));
			S->SetPadding(FMargin(12.f, 0.f, 0.f, 0.f));
		}
		AddContentRow(QueueRow, false, 10.f);

		StatusText = MakeText(WidgetTree, TEXT(""), LDUIColors::PaperText);
		AddContentRow(WrapHeight(WidgetTree, StatusText.Get(), 64.f), false, 8.f);

		// ---- 放置条（面板矩形底部居中，物品栏上方、战斗区左侧）----
		// 两行：上行放置对位，下行附近构件修理/拆除。宽度不变（右缘
		// 不进战斗区），只向上长高，下缘仍在物品栏上方。
		PlacementBar = WidgetTree->ConstructWidget<UBorder>(UBorder::StaticClass(), TEXT("PlacementBar"));
		PlacementBar->SetBrushColor(LDUIColors::PanelDarkStrong);
		PlacementBar->SetPadding(FMargin(16.f));
		UVerticalBox* BarBox = WidgetTree->ConstructWidget<UVerticalBox>(UVerticalBox::StaticClass());
		PlacementBar->SetContent(BarBox);
		UHorizontalBox* BarRow = WidgetTree->ConstructWidget<UHorizontalBox>(UHorizontalBox::StaticClass());
		BarBox->AddChildToVerticalBox(BarRow);
		PlacementLabel = MakeText(WidgetTree, TEXT(""), LDUIColors::PaperText);
		if (UHorizontalBoxSlot* S = BarRow->AddChildToHorizontalBox(PlacementLabel.Get()))
		{
			S->SetSize(FSlateChildSize(ESlateSizeRule::Fill));
			S->SetVerticalAlignment(VAlign_Center);
		}
		BtnPlaceRotate = MakeButton(WidgetTree, TEXT("BtnPlaceRotate"), TEXT("旋转"));
		BtnPlaceConfirm = MakeButton(WidgetTree, TEXT("BtnPlaceConfirm"), TEXT("确认放置"));
		BtnPlaceCancel = MakeButton(WidgetTree, TEXT("BtnPlaceCancel"), TEXT("取消"));
		struct FBarBtn { UButton* Btn; float Width; };
		const FBarBtn BarBtns[] = {
			{ BtnPlaceRotate.Get(), 200.f },
			{ BtnPlaceConfirm.Get(), 300.f },
			{ BtnPlaceCancel.Get(), 200.f },
		};
		for (const FBarBtn& B : BarBtns)
		{
			if (UHorizontalBoxSlot* S = BarRow->AddChildToHorizontalBox(
				WrapHeight(WidgetTree, B.Btn, 128.f, B.Width)))
			{
				S->SetSize(FSlateChildSize(ESlateSizeRule::Automatic));
				S->SetPadding(FMargin(12.f, 0.f, 0.f, 0.f));
				S->SetVerticalAlignment(VAlign_Center);
			}
		}
		// 第二行：附近构件信息 + 修理/升级/拆除（大触控目标，
		// 与上行同高量级；三钮各 190 宽给信息行留宽，放置条
		// 总宽不变、右缘不进战斗区、下缘不压物品栏）
		UHorizontalBox* TargetRow = WidgetTree->ConstructWidget<UHorizontalBox>(UHorizontalBox::StaticClass());
		TargetLabel = MakeText(WidgetTree, TEXT(""), LDUIColors::MutedText);
		if (UHorizontalBoxSlot* S = TargetRow->AddChildToHorizontalBox(TargetLabel.Get()))
		{
			S->SetSize(FSlateChildSize(ESlateSizeRule::Fill));
			S->SetVerticalAlignment(VAlign_Center);
		}
		BtnRepair = MakeButton(WidgetTree, TEXT("BtnRepair"), TEXT("修理"));
		BtnUpgrade = MakeButton(WidgetTree, TEXT("BtnUpgrade"), TEXT("升级"));
		BtnDemolish = MakeButton(WidgetTree, TEXT("BtnDemolish"), TEXT("拆除"));
		const FBarBtn TargetBtns[] = {
			{ BtnRepair.Get(), 190.f },
			{ BtnUpgrade.Get(), 190.f },
			{ BtnDemolish.Get(), 190.f },
		};
		for (const FBarBtn& B : TargetBtns)
		{
			if (UHorizontalBoxSlot* S = TargetRow->AddChildToHorizontalBox(
				WrapHeight(WidgetTree, B.Btn, 112.f, B.Width)))
			{
				S->SetSize(FSlateChildSize(ESlateSizeRule::Automatic));
				S->SetPadding(FMargin(12.f, 0.f, 0.f, 0.f));
				S->SetVerticalAlignment(VAlign_Center);
			}
		}
		if (UVerticalBoxSlot* S = BarBox->AddChildToVerticalBox(TargetRow))
		{
			S->SetPadding(FMargin(0.f, 12.f, 0.f, 0.f));
		}
		if (UCanvasPanelSlot* S = Root->AddChildToCanvas(PlacementBar))
		{
			S->SetAnchors(FAnchors(0.5f, 1.f, 0.5f, 1.f));
			S->SetAlignment(FVector2D(0.5f, 1.f));
			S->SetPosition(FVector2D::ZeroVector);
			S->SetSize(FVector2D(1180.f, 312.f));
		}
		PlacementBar->SetVisibility(ESlateVisibility::Collapsed);
	}

	// 行容器（WBP 绑定空 ScrollBox 时同样补建）
	if (CraftScroll && !CraftRowsBox)
	{
		CraftRowsBox = WidgetTree->ConstructWidget<UVerticalBox>(
			UVerticalBox::StaticClass(), TEXT("CraftRowsBox"));
		CraftScroll->AddChild(CraftRowsBox.Get());
	}
	if (BuildScroll && !BuildRowsBox)
	{
		BuildRowsBox = WidgetTree->ConstructWidget<UVerticalBox>(
			UVerticalBox::StaticClass(), TEXT("BuildRowsBox"));
		BuildScroll->AddChild(BuildRowsBox.Get());
	}
}

// ---------------------------------------------------------------------------
// 绑定与刷新
// ---------------------------------------------------------------------------

void ULDCraftBuildWidget::BindToPlayer(ALDPlayerCharacter* InPlayer)
{
	if (Player.Get() != InPlayer)
	{
		CancelDemolishHold(false); // 换玩家先停旧长按再解绑
		UnbindDelegates();
		Player = InPlayer;
		Crafting.Reset();
		Building.Reset();
		Demolish.Reset();
		Inventory.Reset();
	}
	ResolveComponents();
	RefreshAll();
}

void ULDCraftBuildWidget::ResolveComponents()
{
	ALDPlayerCharacter* P = Player.Get();
	if (!P)
	{
		return;
	}
	if (!Crafting.IsValid())
	{
		Crafting = P->Crafting ? P->Crafting : P->FindComponentByClass<ULDCraftingComponent>();
	}
	if (!Building.IsValid())
	{
		Building = P->Building ? P->Building : P->FindComponentByClass<ULDBuildingComponent>();
	}
	if (!Demolish.IsValid())
	{
		Demolish = P->BuildingDemolish ? P->BuildingDemolish
			: P->FindComponentByClass<ULDBuildingDemolishComponent>();
	}
	if (!Inventory.IsValid())
	{
		Inventory = P->InventoryComp ? P->InventoryComp
			: P->FindComponentByClass<ULDInventoryComponent>();
	}
	// 事件驱动刷新（AddUnique 防重复绑定；无 Tick 轮询）
	if (ULDCraftingComponent* C = Crafting.Get())
	{
		C->OnQueueChanged.AddUniqueDynamic(this, &ULDCraftBuildWidget::HandleQueueChanged);
		C->OnCraftProgress.AddUniqueDynamic(this, &ULDCraftBuildWidget::HandleCraftProgress);
		C->OnCraftFinished.AddUniqueDynamic(this, &ULDCraftBuildWidget::HandleCraftFinished);
		C->OnNearbyStationsChanged.AddUniqueDynamic(this, &ULDCraftBuildWidget::HandleNearbyStationsChanged);
	}
	if (ULDBuildingComponent* B = Building.Get())
	{
		B->OnBuildChanged.AddUniqueDynamic(this, &ULDCraftBuildWidget::HandleBuildChanged);
	}
	if (ULDBuildingDemolishComponent* D = Demolish.Get())
	{
		D->OnDemolishCompleted.AddUniqueDynamic(this, &ULDCraftBuildWidget::HandleDemolishHoldCompleted);
		D->OnDemolishFailed.AddUniqueDynamic(this, &ULDCraftBuildWidget::HandleDemolishHoldFailed);
	}
	if (ULDInventoryComponent* I = Inventory.Get())
	{
		I->OnInventoryChanged.AddUniqueDynamic(this, &ULDCraftBuildWidget::HandleInventoryChanged);
	}
}

void ULDCraftBuildWidget::UnbindDelegates()
{
	if (ULDCraftingComponent* C = Crafting.Get())
	{
		C->OnQueueChanged.RemoveDynamic(this, &ULDCraftBuildWidget::HandleQueueChanged);
		C->OnCraftProgress.RemoveDynamic(this, &ULDCraftBuildWidget::HandleCraftProgress);
		C->OnCraftFinished.RemoveDynamic(this, &ULDCraftBuildWidget::HandleCraftFinished);
		C->OnNearbyStationsChanged.RemoveDynamic(this, &ULDCraftBuildWidget::HandleNearbyStationsChanged);
	}
	if (ULDBuildingComponent* B = Building.Get())
	{
		B->OnBuildChanged.RemoveDynamic(this, &ULDCraftBuildWidget::HandleBuildChanged);
	}
	if (ULDBuildingDemolishComponent* D = Demolish.Get())
	{
		D->OnDemolishCompleted.RemoveDynamic(this, &ULDCraftBuildWidget::HandleDemolishHoldCompleted);
		D->OnDemolishFailed.RemoveDynamic(this, &ULDCraftBuildWidget::HandleDemolishHoldFailed);
	}
	if (ULDInventoryComponent* I = Inventory.Get())
	{
		I->OnInventoryChanged.RemoveDynamic(this, &ULDCraftBuildWidget::HandleInventoryChanged);
	}
}

void ULDCraftBuildWidget::RefreshAll()
{
	RebuildRowsIfNeeded();
	RefreshCraftRows();
	RefreshBuildRows();
	RefreshQueueLine();
}

void ULDCraftBuildWidget::RebuildRowsIfNeeded()
{
	if (!WidgetTree)
	{
		return;
	}
	auto SortedIds = [](TArray<FName> Ids)
	{
		// 默认表来自 TMap，顺序不稳定；按 Id 排序保证每次打开行序一致。
		Ids.Sort([](const FName& A, const FName& B)
		{
			return A.ToString() < B.ToString();
		});
		return Ids;
	};
	auto Rebuild = [this](UVerticalBox* RowsBox, const TArray<FName>& Ids,
		TArray<TObjectPtr<UButton>>& Buttons, TArray<TObjectPtr<UTextBlock>>& Labels,
		const TCHAR* NamePrefix, bool bCraftRows)
	{
		if (!RowsBox)
		{
			return;
		}
		RowsBox->ClearChildren();
		Buttons.Reset();
		Labels.Reset();
		for (int32 i = 0; i < Ids.Num(); ++i)
		{
			UButton* Btn = WidgetTree->ConstructWidget<UButton>(UButton::StaticClass(),
				*FString::Printf(TEXT("%s_%d"), NamePrefix, i));
			Btn->SetBackgroundColor(LDUIColors::ButtonNormal);
			UTextBlock* Label = MakeText(WidgetTree, TEXT(""), LDUIColors::PaperText);
			Btn->SetContent(Label);
			// AddUniqueDynamic 靠函数名字符串绑定，必须字面写成员函数
			if (bCraftRows)
			{
				Btn->OnClicked.AddUniqueDynamic(this, &ULDCraftBuildWidget::HandleCraftRowClicked);
			}
			else
			{
				Btn->OnClicked.AddUniqueDynamic(this, &ULDCraftBuildWidget::HandleBuildRowClicked);
			}
			if (UVerticalBoxSlot* S = RowsBox->AddChildToVerticalBox(
				WrapHeight(WidgetTree, Btn, RowHeight)))
			{
				S->SetPadding(FMargin(0.f, i == 0 ? 0.f : 8.f, 0.f, 0.f));
			}
			Buttons.Add(Btn);
			Labels.Add(Label);
		}
	};

	if (ULDCraftingComponent* C = Crafting.Get())
	{
		const TArray<FName> Ids = SortedIds(C->GetAllRecipeIds());
		if (Ids != CraftRowIds || CraftRowButtons.Num() != Ids.Num())
		{
			CraftRowIds = Ids;
			Rebuild(CraftRowsBox.Get(), CraftRowIds, CraftRowButtons, CraftRowLabels,
				TEXT("CraftRow"), true);
		}
	}
	if (ULDBuildingComponent* B = Building.Get())
	{
		const TArray<FName> Ids = SortedIds(B->GetAllPieceIds());
		if (Ids != BuildRowIds || BuildRowButtons.Num() != Ids.Num())
		{
			BuildRowIds = Ids;
			Rebuild(BuildRowsBox.Get(), BuildRowIds, BuildRowButtons, BuildRowLabels,
				TEXT("BuildRow"), false);
		}
	}
}

FString ULDCraftBuildWidget::ItemDisplayName(FName ItemId) const
{
	const UDataTable* Table = Inventory.IsValid() ? Inventory->ItemTable : nullptr;
	if (const FLDItemDef* Def = LDItems::FindDef(ItemId, Table))
	{
		if (!Def->DisplayName.IsEmpty())
		{
			return Def->DisplayName.ToString();
		}
	}
	return ItemId.ToString();
}

FString ULDCraftBuildWidget::CostsText(const TArray<FLDItemAmount>& Costs) const
{
	FString Text;
	for (const FLDItemAmount& Cost : Costs)
	{
		if (!Text.IsEmpty())
		{
			Text += TEXT(" · ");
		}
		if (Inventory.IsValid())
		{
			Text += FString::Printf(TEXT("%s %d/%d"), *ItemDisplayName(Cost.ItemId),
				Inventory->CountItem(Cost.ItemId), Cost.Count);
		}
		else
		{
			Text += FString::Printf(TEXT("%s ×%d"), *ItemDisplayName(Cost.ItemId), Cost.Count);
		}
	}
	return Text.IsEmpty() ? TEXT("无") : Text;
}

void ULDCraftBuildWidget::RefreshCraftRows()
{
	ULDCraftingComponent* C = Crafting.Get();
	for (int32 i = 0; i < CraftRowIds.Num() && i < CraftRowLabels.Num(); ++i)
	{
		UTextBlock* Label = CraftRowLabels[i].Get();
		UButton* Btn = CraftRowButtons.IsValidIndex(i) ? CraftRowButtons[i].Get() : nullptr;
		if (!Label)
		{
			continue;
		}
		const FLDCraftRecipe* Recipe = C ? C->FindRecipe(CraftRowIds[i]) : nullptr;
		if (!Recipe)
		{
			Label->SetText(FText::FromString(CraftRowIds[i].ToString()));
			continue;
		}
		FString Reason;
		const bool bCan = C->CanCraft(CraftRowIds[i], Reason);
		FString Text = FString::Printf(TEXT("%s ×%d · %.0f秒"),
			*Recipe->DisplayName.ToString(), Recipe->Output.Count, Recipe->CraftSeconds);
		if (!Recipe->RequiredStation.IsNone())
		{
			Text += FString::Printf(TEXT("（需在%s旁）"), *StationText(Recipe->RequiredStation));
		}
		Text += FString::Printf(TEXT("\n材料：%s\n%s"), *CostsText(Recipe->Costs),
			bCan ? TEXT("可制作（点按加入队列）") : *Reason);
		Label->SetText(FText::FromString(Text));
		Label->SetColorAndOpacity(FSlateColor(
			bCan ? LDUIColors::PaperText : LDUIColors::MutedText));
		if (Btn)
		{
			// 不可用行保持可点：点按给错误音+原因，而不是点了没反应。
			Btn->SetBackgroundColor(bCan ? LDUIColors::ButtonNormal
										 : LDUIColors::ButtonDisabled);
		}
	}
}

void ULDCraftBuildWidget::RefreshBuildRows()
{
	ULDBuildingComponent* B = Building.Get();
	for (int32 i = 0; i < BuildRowIds.Num() && i < BuildRowLabels.Num(); ++i)
	{
		UTextBlock* Label = BuildRowLabels[i].Get();
		UButton* Btn = BuildRowButtons.IsValidIndex(i) ? BuildRowButtons[i].Get() : nullptr;
		if (!Label)
		{
			continue;
		}
		const FLDBuildPieceDef* Def = B ? B->FindDef(BuildRowIds[i]) : nullptr;
		if (!Def)
		{
			Label->SetText(FText::FromString(BuildRowIds[i].ToString()));
			continue;
		}
		const TArray<FLDItemAmount> EffectiveCosts = B->GetEffectiveCosts(*Def);
		const bool bMaterials = Inventory.IsValid() && Inventory->HasItems(EffectiveCosts);
		const bool bFull = B->GetPieceCount() >= B->MaxPieces;
		// 气象站至多一座：已有座（预置/自建、破损/关机全计）
		// 本行置灰并说明原因，与 CanPlace 放置拒绝同文案；
		// 只在刷新本行时查一次全图（面板低频刷新，不逐帧）
		const bool bStationBlocked = BuildRowIds[i] == ALDWeatherStation::BuildPieceId
			&& !ALDWeatherStation::CanBuildWeatherStation(this);
		// 蓄电池组至多 2 座：已有 2 座（预置/自建、破损/空
		// 电全计）本行置灰并说明原因，与 CanPlace 放置拒绝
		// 同文案；只在刷新本行时查一次全图（同气象站口径）
		const bool bBatteryBlocked = BuildRowIds[i] == ALDBatteryBank::BuildPieceId
			&& !ALDBatteryBank::CanBuildBatteryBank(this);
		// 信号塔至多一座：同气象站置灰口径
		const bool bRadioTowerBlocked = BuildRowIds[i] == ALDRadioTower::BuildPieceId
			&& !ALDRadioTower::CanBuildRadioTower(this);
		const TCHAR* State = bStationBlocked
			? TEXT("营地已有气象站（至多一座），先修理或拆除现有气象站")
			: bRadioTowerBlocked
			? TEXT("营地已有信号塔（至多一座），先修理或拆除现有信号塔")
			: bBatteryBlocked
			? TEXT("营地已有 2 座蓄电池组（至多 2 座），先修理或拆除现有蓄电池组")
			: bFull ? TEXT("营地构件已达上限")
			: bMaterials ? TEXT("材料齐全（点按进入放置）") : TEXT("材料不足");
		Label->SetText(FText::FromString(FString::Printf(
			TEXT("%s（%s）· 已建 %d 件\n材料：%s\n%s"),
			*Def->DisplayName.ToString(), *SnapTypeText(Def->SnapType),
			B->GetPieceCount(), *CostsText(EffectiveCosts), State)));
		Label->SetColorAndOpacity(FSlateColor(
			(bMaterials && !bFull && !bStationBlocked && !bBatteryBlocked && !bRadioTowerBlocked) ? LDUIColors::PaperText : LDUIColors::MutedText));
		if (Btn)
		{
			Btn->SetBackgroundColor((bMaterials && !bFull && !bStationBlocked && !bBatteryBlocked && !bRadioTowerBlocked) ? LDUIColors::ButtonNormal
														   : LDUIColors::ButtonDisabled);
		}
	}
}

void ULDCraftBuildWidget::RefreshQueueLine()
{
	if (!QueueText)
	{
		return;
	}
	ULDCraftingComponent* C = Crafting.Get();
	if (!C || C->GetQueue().IsEmpty())
	{
		QueueText->SetText(FText::FromString(TEXT("制作队列：空")));
		return;
	}
	const FLDCraftQueueEntry& Head = C->GetQueue()[0];
	const FLDCraftRecipe* Recipe = C->FindRecipe(Head.RecipeId);
	const float Frac = Head.TotalSeconds > 0.f
		? 1.f - FMath::Clamp(Head.RemainingSeconds / Head.TotalSeconds, 0.f, 1.f) : 1.f;
	QueueText->SetText(FText::FromString(FString::Printf(
		TEXT("制作中：%s %d%% · 队列共 %d 件（材料入队已扣）"),
		Recipe ? *Recipe->DisplayName.ToString() : *Head.RecipeId.ToString(),
		FMath::RoundToInt(Frac * 100.f), C->GetQueue().Num())));
}

void ULDCraftBuildWidget::SetStatus(const FString& Text, bool bError)
{
	if (StatusText)
	{
		StatusText->SetText(FText::FromString(Text));
		StatusText->SetColorAndOpacity(FSlateColor(
			bError ? LDUIColors::LowWarning : LDUIColors::PaperText));
	}
}

void ULDCraftBuildWidget::SetCraftTabActive(bool bCraftTab)
{
	bCraftTabActive = bCraftTab;
	if (CraftScroll)
	{
		CraftScroll->SetVisibility(bCraftTab ? ESlateVisibility::Visible
											 : ESlateVisibility::Collapsed);
	}
	if (BuildScroll)
	{
		BuildScroll->SetVisibility(bCraftTab ? ESlateVisibility::Collapsed
											 : ESlateVisibility::Visible);
	}
	if (QueueText)
	{
		QueueText->SetVisibility(bCraftTab ? ESlateVisibility::HitTestInvisible
										   : ESlateVisibility::Collapsed);
	}
	if (BtnCancelQueueTail)
	{
		BtnCancelQueueTail->SetVisibility(bCraftTab ? ESlateVisibility::Visible
													: ESlateVisibility::Collapsed);
	}
	if (BtnTabCraft)
	{
		BtnTabCraft->SetBackgroundColor(bCraftTab ? LDUIColors::ButtonPressed
												  : LDUIColors::ButtonNormal);
	}
	if (BtnTabBuild)
	{
		BtnTabBuild->SetBackgroundColor(bCraftTab ? LDUIColors::ButtonNormal
												  : LDUIColors::ButtonPressed);
	}
}

// ---------------------------------------------------------------------------
// 点击处理（失败一律 PlayUIError + 原因，成功确认音；查询刷新不播音）
// ---------------------------------------------------------------------------

void ULDCraftBuildWidget::PlayError()
{
	if (ULDAudioManager* Audio = ULDAudioManager::Get(this))
	{
		Audio->PlayUIError();
	}
}

void ULDCraftBuildWidget::PlayConfirm()
{
	if (ULDAudioManager* Audio = ULDAudioManager::Get(this))
	{
		Audio->PlayUIConfirm();
	}
}

void ULDCraftBuildWidget::PlayClick()
{
	if (ULDAudioManager* Audio = ULDAudioManager::Get(this))
	{
		Audio->PlayUIClick();
	}
}

void ULDCraftBuildWidget::HandleTabCraftClicked()
{
	PlayClick();
	SetCraftTabActive(true);
	RefreshAll();
}

void ULDCraftBuildWidget::HandleTabBuildClicked()
{
	PlayClick();
	SetCraftTabActive(false);
	RefreshAll();
}

void ULDCraftBuildWidget::HandleCloseClicked()
{
	PlayClick();
	OnClosed.Broadcast(); // 显隐由 HUD 控制
}

void ULDCraftBuildWidget::HandleCraftRowClicked()
{
	for (int32 i = 0; i < CraftRowButtons.Num() && i < CraftRowIds.Num(); ++i)
	{
		if (!CraftRowButtons[i] || !CraftRowButtons[i]->IsPressed())
		{
			continue;
		}
		const FName RecipeId = CraftRowIds[i];
		ULDCraftingComponent* C = Crafting.Get();
		if (!C)
		{
			PlayError();
			SetStatus(TEXT("制作失败：未绑定玩家制作组件"), true);
			return;
		}
		FString Reason;
		if (!C->CanCraft(RecipeId, Reason))
		{
			PlayError();
			SetStatus(FString::Printf(TEXT("制作失败：%s"), *Reason), true);
			RefreshAll();
			return;
		}
		if (!C->EnqueueCraft(RecipeId))
		{
			PlayError();
			SetStatus(TEXT("制作失败：入队被拒绝（材料或队列状态刚变化）"), true);
			RefreshAll();
			return;
		}
		PlayConfirm();
		const FLDCraftRecipe* Recipe = C->FindRecipe(RecipeId);
		SetStatus(FString::Printf(TEXT("已加入制作队列：%s（队列 %d 件）"),
			Recipe ? *Recipe->DisplayName.ToString() : *RecipeId.ToString(),
			C->GetQueue().Num()), false);
		RefreshAll();
		return;
	}
}

void ULDCraftBuildWidget::HandleCancelQueueTailClicked()
{
	ULDCraftingComponent* C = Crafting.Get();
	if (!C || C->GetQueue().IsEmpty())
	{
		PlayError();
		SetStatus(TEXT("制作队列为空，无可取消"), true);
		return;
	}
	if (!C->CancelCraft(C->GetQueue().Num() - 1))
	{
		PlayError();
		SetStatus(TEXT("取消失败：队列状态刚变化"), true);
		RefreshAll();
		return;
	}
	PlayClick();
	SetStatus(TEXT("已取消队尾（未开始条目材料已返还）"), false);
	RefreshAll();
}

void ULDCraftBuildWidget::HandleBuildRowClicked()
{
	for (int32 i = 0; i < BuildRowButtons.Num() && i < BuildRowIds.Num(); ++i)
	{
		if (!BuildRowButtons[i] || !BuildRowButtons[i]->IsPressed())
		{
			continue;
		}
		const FName PieceId = BuildRowIds[i];
		ULDBuildingComponent* B = Building.Get();
		const FLDBuildPieceDef* Def = B ? B->FindDef(PieceId) : nullptr;
		if (!B || !Def)
		{
			PlayError();
			SetStatus(TEXT("建造失败：未绑定玩家建造组件"), true);
			return;
		}
		if (B->GetPieceCount() >= B->MaxPieces)
		{
			PlayError();
			SetStatus(TEXT("建造失败：营地构件已达上限"), true);
			RefreshAll();
			return;
		}
		// 气象站至多一座：置灰行仍可点，点按给错误音+原因
		// （同不可用行口径），不进放置模式；CanPlace 再兜底
		if (PieceId == ALDWeatherStation::BuildPieceId
			&& !ALDWeatherStation::CanBuildWeatherStation(this))
		{
			PlayError();
			SetStatus(TEXT("营地已有气象站（至多一座），先修理或拆除现有气象站"), true);
			RefreshAll();
			return;
		}
		// 信号塔至多一座：置灰行点按给错误音+原因（同气象站）
		if (PieceId == ALDRadioTower::BuildPieceId
			&& !ALDRadioTower::CanBuildRadioTower(this))
		{
			PlayError();
			SetStatus(TEXT("营地已有信号塔（至多一座），先修理或拆除现有信号塔"), true);
			RefreshAll();
			return;
		}
		// 蓄电池组至多 2 座：置灰行仍可点，点按给错误音+原
		// 因（同气象站口径），不进放置模式；CanPlace 再兜底
		if (PieceId == ALDBatteryBank::BuildPieceId
			&& !ALDBatteryBank::CanBuildBatteryBank(this))
		{
			PlayError();
			SetStatus(TEXT("营地已有 2 座蓄电池组（至多 2 座），先修理或拆除现有蓄电池组"), true);
			RefreshAll();
			return;
		}
		const TArray<FLDItemAmount> EffectiveCosts = B->GetEffectiveCosts(*Def);
		if (!Inventory.IsValid() || !Inventory->HasItems(EffectiveCosts))
		{
			PlayError();
			SetStatus(FString::Printf(TEXT("建造失败：材料不足（%s）"),
				*CostsText(EffectiveCosts)), true);
			RefreshAll();
			return;
		}
		EnterPlacement(PieceId);
		return;
	}
}

// ---------------------------------------------------------------------------
// 放置模式
// ---------------------------------------------------------------------------

void ULDCraftBuildWidget::EnterPlacement(FName PieceId)
{
	PlacementPieceId = PieceId;
	PlacementYawOffset = 0.f;
	bPlacementMode = true;
	if (PanelBorder)
	{
		PanelBorder->SetVisibility(ESlateVisibility::Collapsed);
	}
	if (PlacementBar)
	{
		PlacementBar->SetVisibility(ESlateVisibility::Visible);
	}
	PlayClick();
	TargetPieceId = FGuid();
	DemolishArmedPieceId = FGuid();
	CancelDemolishHold(false); // 清长按/吞点击残留状态
	PlacementFlashText.Reset();
	if (ULDBuildingComponent* B = Building.Get())
	{
		B->BeginGhostPreview(PieceId); // 半透明预览跟随落点，合法绿/非法红
	}
	// 判定文字+ghost+附近构件行 10Hz 刷新（仅放置模式开定时器，
	// 无 Tick）；CanPlace/最近构件是查询不播音。10Hz 下 ghost 跟随
	// 不跳步，单次查询 O(构件数≤500) 对默认均衡档可忽略。
	if (UWorld* World = GetWorld())
	{
		World->GetTimerManager().SetTimer(PlacementStatusTimer, this,
			&ULDCraftBuildWidget::RefreshPlacementStatus, 0.1f, true);
	}
	RefreshPlacementStatus();
	OnPlacementModeChanged.Broadcast(true);
}

void ULDCraftBuildWidget::ExitPlacement(bool bBackToBuildTab)
{
	// 关面板/退出放置先取消长按（HUD 关面板走 CancelPlacement 到这里）
	CancelDemolishHold(false);
	if (!bPlacementMode)
	{
		return;
	}
	bPlacementMode = false;
	PlacementPieceId = NAME_None;
	TargetPieceId = FGuid();
	DemolishArmedPieceId = FGuid();
	if (ULDBuildingComponent* B = Building.Get())
	{
		B->EndGhostPreview();
	}
	if (UWorld* World = GetWorld())
	{
		World->GetTimerManager().ClearTimer(PlacementStatusTimer);
	}
	if (PlacementBar)
	{
		PlacementBar->SetVisibility(ESlateVisibility::Collapsed);
	}
	if (PanelBorder)
	{
		PanelBorder->SetVisibility(ESlateVisibility::Visible);
	}
	if (bBackToBuildTab)
	{
		SetCraftTabActive(false);
	}
	RefreshAll();
	OnPlacementModeChanged.Broadcast(false);
}

void ULDCraftBuildWidget::CancelPlacement()
{
	ExitPlacement(true);
}

bool ULDCraftBuildWidget::ComputePlacementTarget(FVector& OutLocation, FRotator& OutRotation) const
{
	ALDPlayerCharacter* P = Player.Get();
	if (!P)
	{
		return false;
	}
	const float Yaw = P->GetControlRotation().Yaw;
	const FVector Forward = FRotator(0.f, Yaw, 0.f).Vector();
	OutLocation = P->GetActorLocation() + Forward * PlaceDistance;
	OutRotation = FRotator(0.f, Yaw + PlacementYawOffset, 0.f);
	// 地面定高：目标点上下射线找地面/已有构件顶面；打不到用脚下高度兜底。
	OutLocation.Z = P->GetActorLocation().Z - 90.f;
	if (UWorld* World = GetWorld())
	{
		FHitResult Hit;
		FCollisionQueryParams Params(SCENE_QUERY_STAT(LDCraftBuildPlace), false);
		Params.AddIgnoredActor(P);
		const FVector Start = OutLocation + FVector(0.f, 0.f, 490.f);
		const FVector End = OutLocation - FVector(0.f, 0.f, 510.f);
		if (World->LineTraceSingleByChannel(Hit, Start, End, ECC_Visibility, Params))
		{
			OutLocation.Z = Hit.ImpactPoint.Z;
		}
	}
	return true;
}

void ULDCraftBuildWidget::RefreshPlacementStatus()
{
	if (!bPlacementMode || !PlacementLabel)
	{
		return;
	}
	ULDBuildingComponent* B = Building.Get();
	const FLDBuildPieceDef* Def = B ? B->FindDef(PlacementPieceId) : nullptr;
	const FString Name = Def ? Def->DisplayName.ToString() : PlacementPieceId.ToString();
	FVector Location;
	FRotator Rotation;
	FString Reason;
	bool bCan = false;
	if (B && ComputePlacementTarget(Location, Rotation))
	{
		bCan = B->CanPlace(PlacementPieceId,
			B->SnapTransform(PlacementPieceId, Location, Rotation), Reason);
		B->UpdateGhostPreview(Location, Rotation); // 预览落点+绿红同步
	}
	else
	{
		Reason = TEXT("未绑定玩家");
	}
	FString Text = FString::Printf(TEXT("放置 %s\n%s"), *Name,
		bCan ? TEXT("可放置（移动/转视角对位，点确认）") : *Reason);
	if (UWorld* World = GetWorld();
		!PlacementFlashText.IsEmpty()
		&& World && World->GetTimeSeconds() < PlacementFlashUntilSeconds)
	{
		Text = PlacementFlashText + TEXT("\n") + Text;
	}
	PlacementLabel->SetText(FText::FromString(Text));
	PlacementLabel->SetColorAndOpacity(FSlateColor(
		bCan ? LDUIColors::PaperText : LDUIColors::LowWarning));
	RefreshTargetLine();
}

void ULDCraftBuildWidget::FlashPlacementMessage(const FString& Text)
{
	PlacementFlashText = Text;
	if (UWorld* World = GetWorld())
	{
		PlacementFlashUntilSeconds = World->GetTimeSeconds() + 2.0;
	}
}

FString ULDCraftBuildWidget::AmountsText(const TArray<FLDItemAmount>& Amounts) const
{
	FString Text;
	for (const FLDItemAmount& Amount : Amounts)
	{
		if (!Text.IsEmpty())
		{
			Text += TEXT(" · ");
		}
		Text += FString::Printf(TEXT("%s ×%d"),
			*ItemDisplayName(Amount.ItemId), Amount.Count);
	}
	return Text.IsEmpty() ? TEXT("无") : Text;
}

void ULDCraftBuildWidget::RefreshTargetLine()
{
	if (!TargetLabel)
	{
		return;
	}
	ULDBuildingComponent* B = Building.Get();
	ALDPlayerCharacter* P = Player.Get();
	FGuid NearestId;
	float NearestDist = 0.f;
	const bool bHasTarget = B && P && B->FindNearestPiece(
		P->GetActorLocation(), DemolishRepairRange, NearestId, NearestDist);
	const FGuid NewTarget = bHasTarget ? NearestId : FGuid();
	if (NewTarget != TargetPieceId)
	{
		TargetPieceId = NewTarget;
		DemolishArmedPieceId = FGuid(); // 目标变了，拆除待确认作废
		if (DemolishHoldPieceId.IsValid())
		{
			// 长按中目标变了（走动/构件被打塌）：取消长按防拆错件，
			// 并吞松手点击防误 arm 新目标
			CancelDemolishHold(true);
			FlashPlacementMessage(TEXT("长按拆除已取消：目标已变化"));
		}
	}
	if (DemolishHoldPieceId.IsValid() && UGameplayStatics::IsGamePaused(this))
	{
		// 暂停时取消长按（世界定时器本就暂停不执行，这里防恢复后
		// 按压状态已丢还自动拆；正常暂停下本刷新不跑，属兜底）
		CancelDemolishHold(true);
	}
	bool bCanRepair = false;
	bool bCanUpgrade = false;
	FString UpgradeButtonText = TEXT("升级");
	if (!bHasTarget)
	{
		TargetLabel->SetText(FText::FromString(
			TEXT("附近无构件（走近已建构件可修理/拆除）")));
		TargetLabel->SetColorAndOpacity(FSlateColor(LDUIColors::MutedText));
	}
	else
	{
		FLDPlacedBuildRecord Record;
		B->GetRecordCopy(TargetPieceId, Record);
		const FLDBuildPieceDef* Def = B->FindDef(Record.PieceId);
		const FString Name = Def ? Def->DisplayName.ToString()
								 : Record.PieceId.ToString();
		// 耐久%分母走档位上限（升级件不恒显 100%）
		const float PieceMaxHealth = B->GetPieceMaxHealth(TargetPieceId);
		const float HealthPct = PieceMaxHealth > 0.f
			? FMath::Clamp(Record.Health / PieceMaxHealth, 0.f, 1.f) * 100.f : 100.f;
		TArray<FLDItemAmount> RepairCosts;
		TArray<FLDItemAmount> UpgradeCosts;
		TArray<FLDItemAmount> Refund;
		B->GetRepairCost(TargetPieceId, RepairCosts);
		B->GetDemolishRefund(TargetPieceId, Refund);
		bCanRepair = !RepairCosts.IsEmpty() && Inventory.IsValid()
			&& Inventory->HasItems(RepairCosts);
		const FString RepairText = RepairCosts.IsEmpty()
			? TEXT("已完好")
			: FString::Printf(TEXT("修理需 %s"), *AmountsText(RepairCosts));
		// 升级行：下一档名+造价（与实扣同公式）；不可升级给
		// 短原因（已加固/设施不可升级），按钮文案同步
		FString UpgradeReason;
		FString UpgradeText;
		if (B->CanUpgradePiece(TargetPieceId, UpgradeReason)
			&& B->GetUpgradeCost(TargetPieceId, UpgradeCosts))
		{
			const ELDBuildUpgradeTier NextTier =
				Record.UpgradeTier == ELDBuildUpgradeTier::Wood
					? ELDBuildUpgradeTier::Stone
					: ELDBuildUpgradeTier::Reinforced;
			UpgradeText = FString::Printf(TEXT("升级%s需 %s"),
				*ULDBuildingComponent::UpgradeTierDisplayName(NextTier),
				*AmountsText(UpgradeCosts));
			bCanUpgrade = Inventory.IsValid()
				&& Inventory->HasItems(UpgradeCosts);
		}
		else
		{
			UpgradeText = UpgradeReason;
			UpgradeButtonText = Record.UpgradeTier
					>= ELDBuildUpgradeTier::Reinforced
				? TEXT("已加固") : TEXT("不可升级");
		}
		const bool bArmed = DemolishArmedPieceId == TargetPieceId;
		const bool bHolding = DemolishHoldPieceId == TargetPieceId
			&& Demolish.IsValid() && Demolish->IsHolding();
		if (bHolding)
		{
			// 长按进度（放置条 0.1s 定时器驱动，无新增 Tick）：百分比
			// + 组件口径返还 + 连锁坍塌警告，松手取消写明
			const int32 Pct = FMath::RoundToInt(
				Demolish->GetHoldProgress() * 100.f);
			TargetLabel->SetText(FText::FromString(FString::Printf(
				TEXT("长按拆除中 %d%%：%s（松手取消）\n返还 %s%s"),
				Pct, *Name, *DemolishHoldRefundText,
				DemolishHoldCollapseCount > 0
					? *FString::Printf(TEXT(" · 警告：%d 件将连锁坍塌（无返还）"),
						DemolishHoldCollapseCount)
					: TEXT(""))));
			TargetLabel->SetColorAndOpacity(FSlateColor(LDUIColors::LowWarning));
		}
		else
		{
			TargetLabel->SetText(FText::FromString(FString::Printf(
				TEXT("附近构件：%s（%s）耐久 %.0f%%\n%s · %s · 拆除返还 %s%s"),
				*Name,
				*ULDBuildingComponent::UpgradeTierDisplayName(Record.UpgradeTier),
				HealthPct, *RepairText, *UpgradeText, *AmountsText(Refund),
				bArmed ? TEXT("（再点拆除确认，或长按拆除）")
					   : TEXT("（长按拆除钮直接拆）"))));
			TargetLabel->SetColorAndOpacity(FSlateColor(
				bArmed ? LDUIColors::LowWarning : LDUIColors::PaperText));
		}
	}
	if (BtnRepair)
	{
		BtnRepair->SetBackgroundColor(bCanRepair ? LDUIColors::ButtonNormal
												 : LDUIColors::ButtonDisabled);
	}
	if (BtnUpgrade)
	{
		BtnUpgrade->SetBackgroundColor(bCanUpgrade ? LDUIColors::ButtonNormal
												   : LDUIColors::ButtonDisabled);
		SetUpgradeButtonText(UpgradeButtonText);
	}
	if (BtnDemolish)
	{
		const bool bArmed = bHasTarget && DemolishArmedPieceId == TargetPieceId;
		const bool bHolding = bHasTarget
			&& DemolishHoldPieceId == TargetPieceId
			&& Demolish.IsValid() && Demolish->IsHolding();
		BtnDemolish->SetBackgroundColor(!bHasTarget ? LDUIColors::ButtonDisabled
			: (bArmed || bHolding) ? LDUIColors::ButtonPressed
								   : LDUIColors::ButtonNormal);
		SetDemolishButtonText(bHolding
			? FString::Printf(TEXT("拆除中 %d%%"), FMath::RoundToInt(
				Demolish->GetHoldProgress() * 100.f))
			: bArmed ? TEXT("确认拆除") : TEXT("拆除"));
	}
}

void ULDCraftBuildWidget::HandleRepairClicked()
{
	ULDBuildingComponent* B = Building.Get();
	if (!B || !TargetPieceId.IsValid())
	{
		PlayError();
		FlashPlacementMessage(TEXT("修理失败：附近无构件"));
		RefreshPlacementStatus();
		return;
	}
	TArray<FLDItemAmount> Costs;
	B->GetRepairCost(TargetPieceId, Costs);
	if (Costs.IsEmpty())
	{
		PlayError();
		FlashPlacementMessage(TEXT("修理失败：构件已完好"));
		RefreshPlacementStatus();
		return;
	}
	if (!Inventory.IsValid() || !Inventory->HasItems(Costs))
	{
		PlayError();
		FlashPlacementMessage(FString::Printf(TEXT("修理失败：材料不足（需 %s）"),
			*AmountsText(Costs)));
		RefreshPlacementStatus();
		return;
	}
	if (!B->RepairPiece(TargetPieceId))
	{
		PlayError();
		FlashPlacementMessage(TEXT("修理失败：构件状态刚变化"));
		RefreshPlacementStatus();
		return;
	}
	PlayConfirm();
	FLDPlacedBuildRecord Record;
	B->GetRecordCopy(TargetPieceId, Record);
	const FLDBuildPieceDef* Def = B->FindDef(Record.PieceId);
	FlashPlacementMessage(FString::Printf(TEXT("已修理：%s（耐久回满，耗 %s）"),
		Def ? *Def->DisplayName.ToString() : *Record.PieceId.ToString(),
		*AmountsText(Costs)));
	SetStatus(PlacementFlashText, false);
	RefreshAll();
	RefreshPlacementStatus();
}

void ULDCraftBuildWidget::HandleUpgradeClicked()
{
	ULDBuildingComponent* B = Building.Get();
	if (!B || !TargetPieceId.IsValid())
	{
		PlayError();
		FlashPlacementMessage(TEXT("升级失败：附近无构件"));
		RefreshPlacementStatus();
		return;
	}
	FString Reason;
	if (!B->CanUpgradePiece(TargetPieceId, Reason))
	{
		PlayError();
		FlashPlacementMessage(FString::Printf(TEXT("升级失败：%s"), *Reason));
		RefreshPlacementStatus();
		return;
	}
	TArray<FLDItemAmount> Costs;
	B->GetUpgradeCost(TargetPieceId, Costs);
	if (!Inventory.IsValid() || !Inventory->HasItems(Costs))
	{
		PlayError();
		FlashPlacementMessage(FString::Printf(TEXT("升级失败：材料不足（需 %s）"),
			*AmountsText(Costs)));
		RefreshPlacementStatus();
		return;
	}
	if (!B->UpgradePiece(TargetPieceId))
	{
		PlayError();
		FlashPlacementMessage(TEXT("升级失败：构件状态刚变化"));
		RefreshPlacementStatus();
		return;
	}
	PlayConfirm();
	DemolishArmedPieceId = FGuid(); // 刚升级的件不留待确认拆除，防误拆
	FLDPlacedBuildRecord Record;
	B->GetRecordCopy(TargetPieceId, Record);
	const FLDBuildPieceDef* Def = B->FindDef(Record.PieceId);
	FlashPlacementMessage(FString::Printf(TEXT("已升级：%s -> %s（耐久上限 %.0f，耗 %s）"),
		Def ? *Def->DisplayName.ToString() : *Record.PieceId.ToString(),
		*ULDBuildingComponent::UpgradeTierDisplayName(Record.UpgradeTier),
		B->GetPieceMaxHealth(TargetPieceId), *AmountsText(Costs)));
	SetStatus(PlacementFlashText, false);
	RefreshAll();
	RefreshPlacementStatus();
}

void ULDCraftBuildWidget::HandleDemolishClicked()
{
	if (bSuppressNextDemolishClick)
	{
		// 长按已执行/失败/被打断后松手触发的点击：吞掉，防误 arm
		bSuppressNextDemolishClick = false;
		return;
	}
	if (!DemolishHoldFailReason.IsEmpty() && DemolishPressStartSeconds > 0.0
		&& GetWorld()
		&& GetWorld()->GetTimeSeconds() - DemolishPressStartSeconds >= 0.4)
	{
		// 长按起手就失败（不可拆/超距等）且按住够久：按长按失败
		// 反馈，不进两段确认（OnClicked 可能先于 OnReleased 到，
		// 故两处都判，任一先到都只反馈一次）
		PlayError();
		FlashPlacementMessage(FString::Printf(TEXT("拆除失败：%s"),
			*DemolishHoldFailReason));
		DemolishHoldFailReason.Reset();
		DemolishPressStartSeconds = 0.0;
		RefreshPlacementStatus();
		return;
	}
	ULDBuildingComponent* B = Building.Get();
	if (!B || !TargetPieceId.IsValid())
	{
		PlayError();
		FlashPlacementMessage(TEXT("拆除失败：附近无构件"));
		RefreshPlacementStatus();
		return;
	}
	if (DemolishArmedPieceId != TargetPieceId)
	{
		// 第一段先过拆除预检再待确认：内容非空（储物箱/净水器/
		// 围栏/有猎物捕兽陷阱）第一下就报具体原因，不让玩家
		// 点完确认才发现拆不了；确认段仍复查（两段之间状态
		// 可能变化，如陷阱刚捕获猎物）。长按路径同理由
		// LDBuildingDemolishComponent 预览/执行两处查
		// CanDemolishPiece，两条路径都挡。
		FString ArmReason;
		if (!B->CanDemolishPiece(TargetPieceId, ArmReason))
		{
			PlayError();
			FlashPlacementMessage(FString::Printf(TEXT("拆除失败：%s"),
				*ArmReason));
			RefreshPlacementStatus();
			return;
		}
		// 第一段：只待确认不真拆（防误触拆掉地基连锁坍塌）
		DemolishArmedPieceId = TargetPieceId;
		PlayClick();
		FlashPlacementMessage(TEXT("再点一次「拆除」确认（失去支撑的构件会坍塌）"));
		RefreshPlacementStatus();
		return;
	}
	FLDPlacedBuildRecord Record;
	B->GetRecordCopy(TargetPieceId, Record);
	const FLDBuildPieceDef* Def = B->FindDef(Record.PieceId);
	const FString Name = Def ? Def->DisplayName.ToString()
							 : Record.PieceId.ToString();
	TArray<FLDItemAmount> Refund;
	B->GetDemolishRefund(TargetPieceId, Refund);
	DemolishArmedPieceId = FGuid();
	// 确认段复查拆除预检给具体原因（内容非空须先取空/收获，
	// 如有猎物捕兽陷阱，见 ULDBuildingComponent::CanDemolishPiece）：
	// 失败播错误音+状态行注明，不自动返还内容物防复制
	FString DemolishReason;
	if (!B->CanDemolishPiece(TargetPieceId, DemolishReason))
	{
		PlayError();
		FlashPlacementMessage(FString::Printf(TEXT("拆除失败：%s"),
			*DemolishReason));
		RefreshPlacementStatus();
		return;
	}
	if (!B->DemolishPiece(TargetPieceId))
	{
		PlayError();
		FlashPlacementMessage(TEXT("拆除失败：构件状态刚变化"));
		RefreshPlacementStatus();
		return;
	}
	PlayConfirm();
	FlashPlacementMessage(FString::Printf(TEXT("已拆除：%s（返还 %s）"),
		*Name, *AmountsText(Refund)));
	SetStatus(PlacementFlashText, false);
	TargetPieceId = FGuid();
	RefreshAll();
	RefreshPlacementStatus(); // ghost 绿红/附近构件立即按新状态刷
}

// ---------------------------------------------------------------------------
// 拆除钮长按（触屏/键鼠同 OnPressed/OnReleased；短按两段确认不变）
// ---------------------------------------------------------------------------

void ULDCraftBuildWidget::SetUpgradeButtonText(const FString& Text)
{
	if (BtnUpgrade)
	{
		if (UTextBlock* Label = Cast<UTextBlock>(BtnUpgrade->GetContent()))
		{
			Label->SetText(FText::FromString(Text));
		}
	}
}

void ULDCraftBuildWidget::SetDemolishButtonText(const FString& Text)
{
	if (BtnDemolish)
	{
		if (UTextBlock* Label = Cast<UTextBlock>(BtnDemolish->GetContent()))
		{
			Label->SetText(FText::FromString(Text));
		}
	}
}

void ULDCraftBuildWidget::CancelDemolishHold(bool bSuppressReleaseClick)
{
	if (ULDBuildingDemolishComponent* D = Demolish.Get())
	{
		D->CancelHold(); // 无长按进行中则无事发生
	}
	DemolishHoldPieceId = FGuid();
	DemolishHoldCollapseCount = 0;
	DemolishHoldRefundText.Reset();
	DemolishHoldFailReason.Reset();
	DemolishPressStartSeconds = 0.0;
	bSuppressNextDemolishClick = bSuppressReleaseClick;
	SetDemolishButtonText(TEXT("拆除"));
}

void ULDCraftBuildWidget::HandleDemolishPressed()
{
	DemolishHoldFailReason.Reset();
	DemolishPressStartSeconds = GetWorld() ? GetWorld()->GetTimeSeconds() : 0.0;
	ULDBuildingDemolishComponent* D = Demolish.Get();
	if (!D || !TargetPieceId.IsValid() || UGameplayStatics::IsGamePaused(this))
	{
		// 无组件/无目标/暂停：不起长按，短按点击走原两段确认口径
		// （无目标的错误反馈也在点击里，不在按下时重复播）
		return;
	}
	FLDDemolishPreview Preview;
	if (D->BeginHoldById(TargetPieceId, Preview))
	{
		DemolishHoldPieceId = TargetPieceId;
		DemolishHoldCollapseCount = Preview.WouldCollapseIds.Num();
		DemolishHoldRefundText = AmountsText(Preview.Refund);
		DemolishArmedPieceId = FGuid(); // 长按接管，短按待确认作废
		RefreshPlacementStatus(); // 立刻显示 0% 进度与坍塌警告
	}
	else
	{
		// 起手失败不立刻报错：短按还要走两段确认；按住够久松手时
		// 才 PlayUIError + 原因（见 HandleDemolishReleased/Clicked）
		DemolishHoldFailReason = Preview.Reason.IsEmpty()
			? TEXT("当前构件不可拆除") : Preview.Reason;
	}
}

void ULDCraftBuildWidget::HandleDemolishReleased()
{
	if (DemolishHoldPieceId.IsValid())
	{
		// 长按中途松手/滑出：取消长按；不吞点击——短按两段确认
		// 照常生效（按满执行的情况走 Completed，已置吞点击标）
		CancelDemolishHold(false);
		RefreshPlacementStatus();
		return;
	}
	if (!DemolishHoldFailReason.IsEmpty() && DemolishPressStartSeconds > 0.0
		&& GetWorld()
		&& GetWorld()->GetTimeSeconds() - DemolishPressStartSeconds >= 0.4)
	{
		PlayError();
		FlashPlacementMessage(FString::Printf(TEXT("拆除失败：%s"),
			*DemolishHoldFailReason));
		DemolishHoldFailReason.Reset();
		DemolishPressStartSeconds = 0.0;
		bSuppressNextDemolishClick = true; // 已按长按失败反馈，吞点击
		RefreshPlacementStatus();
		return;
	}
	DemolishPressStartSeconds = 0.0;
}

void ULDCraftBuildWidget::HandleDemolishUnhovered()
{
	if (DemolishHoldPieceId.IsValid())
	{
		CancelDemolishHold(true);
		RefreshPlacementStatus();
	}
}

void ULDCraftBuildWidget::HandleDemolishHoldCompleted(
	const FLDDemolishResult& Result)
{
	if (!DemolishHoldPieceId.IsValid())
	{
		return; // 非本面板长按（如蓝图直拆），不抢反馈
	}
	CancelDemolishHold(true); // 吞松手点击，防误 arm 下一件
	PlayConfirm();
	FString Text = FString::Printf(TEXT("已拆除：%s（返还 %s）"),
		*Result.DisplayName.ToString(), *AmountsText(Result.RefundGranted));
	if (!Result.OverflowToPending.IsEmpty())
	{
		Text += TEXT("；背包已满，部分材料暂存，腾空后自动补入");
	}
	if (!Result.CollapsedIds.IsEmpty())
	{
		Text += FString::Printf(TEXT("；%d 件失去支撑已坍塌"),
			Result.CollapsedIds.Num());
	}
	FlashPlacementMessage(Text);
	SetStatus(PlacementFlashText, false);
	TargetPieceId = FGuid();
	RefreshAll();
	RefreshPlacementStatus();
}

void ULDCraftBuildWidget::HandleDemolishHoldFailed(const FString& Reason)
{
	if (!DemolishHoldPieceId.IsValid())
	{
		// 长按起手失败的广播（按下时）：不在此报错，短按点击与
		// 长按松手反馈各走各的，避免一次按压双重错误音
		return;
	}
	// 长按到点执行失败（目标刚被打塌/状态变化等）
	CancelDemolishHold(true);
	PlayError();
	FlashPlacementMessage(FString::Printf(TEXT("拆除失败：%s"), *Reason));
	RefreshPlacementStatus();
}

void ULDCraftBuildWidget::HandlePlaceConfirmClicked()
{
	ULDBuildingComponent* B = Building.Get();
	FVector Location;
	FRotator Rotation;
	if (!B || !ComputePlacementTarget(Location, Rotation))
	{
		PlayError();
		RefreshPlacementStatus();
		return;
	}
	FString Reason;
	if (!B->CanPlace(PlacementPieceId,
		B->SnapTransform(PlacementPieceId, Location, Rotation), Reason))
	{
		PlayError();
		RefreshPlacementStatus(); // 标签显示具体原因，留在放置模式调整
		return;
	}
	const FGuid PlacedId = B->PlacePiece(PlacementPieceId, Location, Rotation);
	if (!PlacedId.IsValid())
	{
		PlayError();
		RefreshPlacementStatus();
		return;
	}
	PlayConfirm();
	const FLDBuildPieceDef* Def = B->FindDef(PlacementPieceId);
	SetStatus(FString::Printf(TEXT("已放置：%s（共 %d 件）"),
		Def ? *Def->DisplayName.ToString() : *PlacementPieceId.ToString(),
		B->GetPieceCount()), false);
	RefreshAll();          // 材料数/行状态更新（面板隐藏中，回来即准）
	RefreshPlacementStatus(); // 材料耗尽时标签立刻变「材料不足」
}

void ULDCraftBuildWidget::HandlePlaceRotateClicked()
{
	PlacementYawOffset = FMath::Fmod(PlacementYawOffset + 45.f, 360.f);
	PlayClick();
	RefreshPlacementStatus();
}

void ULDCraftBuildWidget::HandlePlaceCancelClicked()
{
	PlayClick();
	ExitPlacement(true);
}

// ---------------------------------------------------------------------------
// 组件事件（面板隐藏时跳过刷新，打开时 HUD 调 RefreshAll 兜底）
// ---------------------------------------------------------------------------

void ULDCraftBuildWidget::HandleInventoryChanged()
{
	if (GetVisibility() != ESlateVisibility::Collapsed
		&& GetVisibility() != ESlateVisibility::Hidden)
	{
		RefreshAll();
	}
}

void ULDCraftBuildWidget::HandleQueueChanged()
{
	if (GetVisibility() != ESlateVisibility::Collapsed
		&& GetVisibility() != ESlateVisibility::Hidden)
	{
		RefreshAll();
	}
}

void ULDCraftBuildWidget::HandleNearbyStationsChanged()
{
	// 面板开着时走进/离开工作台（或篝火熄灭）：行内门槛提示
	// 即时刷新，不弹窗、不轮询；隐藏时跳过，打开时 RefreshAll 兜底
	if (GetVisibility() != ESlateVisibility::Collapsed
		&& GetVisibility() != ESlateVisibility::Hidden)
	{
		RefreshCraftRows();
	}
}

void ULDCraftBuildWidget::HandleCraftProgress(FName /*RecipeId*/, float /*Fraction*/)
{
	if (GetVisibility() != ESlateVisibility::Collapsed
		&& GetVisibility() != ESlateVisibility::Hidden)
	{
		RefreshQueueLine();
	}
}

void ULDCraftBuildWidget::HandleCraftFinished(FName RecipeId, FLDItemAmount Output)
{
	if (GetVisibility() == ESlateVisibility::Collapsed
		|| GetVisibility() == ESlateVisibility::Hidden)
	{
		return;
	}
	SetStatus(FString::Printf(TEXT("制作完成：%s ×%d"),
		*ItemDisplayName(Output.ItemId), Output.Count), false);
	RefreshAll();
	(void)RecipeId;
}

void ULDCraftBuildWidget::HandleBuildChanged(FGuid /*PieceId*/, bool /*bPlaced*/)
{
	if (GetVisibility() != ESlateVisibility::Collapsed
		&& GetVisibility() != ESlateVisibility::Hidden)
	{
		RefreshAll();
	}
}

#include "UI/LDWorldMapWidget.h"
#include "Audio/LDAudioManager.h"
#include "EngineUtils.h"
#include "Engine/World.h"
#include "LDPlayerCharacter.h"
#include "Styling/SlateColor.h"
#include "Styling/SlateTypes.h"
#include "UI/LDMinimapWidget.h"
#include "UI/LDUICommon.h"
#include "World/LDZoneStronghold.h"
#include "Systems/LDMapExplorationComponent.h" // 地图迷雾探索（迷雾遮罩/探索率）
#include "Blueprint/WidgetTree.h"
#include "Components/Border.h"
#include "Components/Button.h"
#include "Components/CanvasPanel.h"
#include "Components/CanvasPanelSlot.h"
#include "Components/HorizontalBox.h"
#include "Components/HorizontalBoxSlot.h"
#include "Components/SizeBox.h"
#include "Components/TextBlock.h"
#include "Components/VerticalBox.h"
#include "Components/VerticalBoxSlot.h"

namespace
{
// 尺寸（设计单位，横屏手指口径；面板 1400×880 由 HUD 落位）。
constexpr float HeaderButtonHeight = 104.f;
constexpr float MapViewSize = 700.f;   // 左侧放大地图（正方形）
constexpr float SideColumnWidth = 560.f; // 右侧八区名单+图例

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

// 八大区域（Docs/Story.md §2 定稿；ZoneId 与 ALDZoneStronghold /
// ALDReachTrigger LocationTag 同口径）。营地无清剿据点，不计清剿。
struct FZoneInfo
{
	const TCHAR* ZoneId;
	const TCHAR* DisplayName;
};
const FZoneInfo Zones[] = {
	{ TEXT("ZONE_CAMP"),     TEXT("晨光营地") },
	{ TEXT("ZONE_RUIN"),     TEXT("沉陷街区") },
	{ TEXT("ZONE_FOREST"),   TEXT("灰杉林") },
	{ TEXT("ZONE_RIVER"),    TEXT("浊水河滩") },
	{ TEXT("ZONE_FACTORY"),  TEXT("熔炉工业区") },
	{ TEXT("ZONE_HOSPITAL"), TEXT("静默医院") },
	{ TEXT("ZONE_STATION"),  TEXT("终点车站") },
	{ TEXT("ZONE_CORE"),     TEXT("尘幕之心") },
};
} // namespace

void ULDWorldMapWidget::NativeConstruct()
{
	Super::NativeConstruct();
	// 根不吃触摸：面板吃，空白穿透到摇杆/视角（不暂停游戏，
	// 跟随背包/制作/设置面板惯例）。
	SetVisibility(ESlateVisibility::SelfHitTestInvisible);
	BuildFallbackIfNeeded();
	if (BtnClose) BtnClose->OnClicked.AddUniqueDynamic(this, &ULDWorldMapWidget::HandleCloseClicked);
	// BindToPlayer 可能早于构造（MapView 当时不存在、迷雾/探索
	// 绑定没落上）：构造后补绑一次，幂等。
	if (Player.IsValid())
	{
		BindToPlayer(Player.Get());
	}
	else
	{
		RefreshAll();
	}
}

void ULDWorldMapWidget::NativeDestruct()
{
	StopPoseTimer();
	Super::NativeDestruct();
}

void ULDWorldMapWidget::BuildFallbackIfNeeded()
{
	if (!WidgetTree)
	{
		return;
	}
	const bool bAllBound = PanelBorder && MapView && ZoneList && LegendText && BtnClose;
	if (bAllBound)
	{
		return;
	}

	UCanvasPanel* Root = WidgetTree->ConstructWidget<UCanvasPanel>(
		UCanvasPanel::StaticClass(), TEXT("WorldMapRoot"));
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

	// 标题行：地图 + 关闭
	UHorizontalBox* Header = WidgetTree->ConstructWidget<UHorizontalBox>(UHorizontalBox::StaticClass());
	UTextBlock* Title = MakeText(WidgetTree, TEXT("地图"), LDUIColors::PaperText, 44.f);
	if (UHorizontalBoxSlot* S = Header->AddChildToHorizontalBox(Title))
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

	// 主体行：左放大地图 + 右八区名单/图例
	UHorizontalBox* Body = WidgetTree->ConstructWidget<UHorizontalBox>(UHorizontalBox::StaticClass());

	// 内嵌小地图放大显示（复用其标记绘制；创建方式同 HUD 子控件，
	// CreateWidget 无 UObject* 重载，保留具体类型）
	MapView = GetOwningPlayer()
		? CreateWidget<ULDMinimapWidget>(GetOwningPlayer())
		: CreateWidget<ULDMinimapWidget>(GetWorld());
	if (MapView)
	{
		// 纯展示不吃触摸（小地图自身即 HitTestInvisible 口径，
		// 这里再明确一层，防 WBP 子类改过可见性）。
		MapView->SetVisibility(ESlateVisibility::HitTestInvisible);
		if (UHorizontalBoxSlot* S = Body->AddChildToHorizontalBox(
			WrapSize(WidgetTree, MapView.Get(), MapViewSize, MapViewSize)))
		{
			S->SetSize(FSlateChildSize(ESlateSizeRule::Automatic));
			S->SetVerticalAlignment(VAlign_Center);
		}
	}

	UVerticalBox* Side = WidgetTree->ConstructWidget<UVerticalBox>(UVerticalBox::StaticClass());
	// 探索率行（名单上方）：打开/1Hz 位姿刷新时 UpdateExplorationText 写
	ExplorationText = MakeText(WidgetTree, TEXT("探索率 未探明"),
		LDUIColors::AshYellow, 38.f);
	if (UVerticalBoxSlot* S = Side->AddChildToVerticalBox(ExplorationText.Get()))
	{
		S->SetPadding(FMargin(0.f, 0.f, 0.f, 16.f));
	}
	ZoneList = WidgetTree->ConstructWidget<UVerticalBox>(
		UVerticalBox::StaticClass(), TEXT("ZoneList"));
	if (UVerticalBoxSlot* S = Side->AddChildToVerticalBox(ZoneList.Get()))
	{
		S->SetSize(FSlateChildSize(ESlateSizeRule::Fill));
	}
	// 图例：颜色口径与 LDMinimapWidget.cpp 标记色一致
	//（篝火暖琥珀/灰烬灰/暗锈褐、据点锈红/苔绿、已解锁路牌赭黄）。
	LegendText = MakeText(WidgetTree,
		TEXT("图例：暖琥珀菱形=篝火点燃，灰菱形=篝火熄灭，暗锈菱形=篝火陷落；"
			"锈红方框带叉=据点未清剿，苔绿方框带勾=据点已清剿；"
			"赭黄路牌=已解锁快速旅行路牌（未解锁不显示）；"
			"小塔=瞭望塔（苔绿平静/锈红警报/死灰停用损坏），"
			"锈红菱形带叉=瞭望塔最近威胁；"
			"补给箱=已发现搜刮点（灰白普通/赭黄优质/锈红军用，"
			"亮=可搜刮、暗=冷却中，未发现不显示）；箭头=你。"
			"暗色=未探索（走近点亮），亮色=已探索。"),
		LDUIColors::MutedText, 30.f);
	if (UVerticalBoxSlot* S = Side->AddChildToVerticalBox(LegendText.Get()))
	{
		S->SetSize(FSlateChildSize(ESlateSizeRule::Automatic));
		S->SetPadding(FMargin(0.f, 16.f, 0.f, 0.f));
	}
	if (UHorizontalBoxSlot* S = Body->AddChildToHorizontalBox(
		WrapSize(WidgetTree, Side, SideColumnWidth, 0.f)))
	{
		S->SetSize(FSlateChildSize(ESlateSizeRule::Automatic));
		S->SetPadding(FMargin(24.f, 0.f, 0.f, 0.f));
	}
	AddContentRow(Body, true, 12.f);
}

void ULDWorldMapWidget::BindToPlayer(ALDPlayerCharacter* InPlayer)
{
	Player = InPlayer;
	if (MapView)
	{
		// 大地图开迷雾遮罩且覆盖面与探索边界对齐（±96m 罩
		// 七区）；HUD 右上小地图不走这里、保持原覆盖面与无
		// 迷雾。WBP 绑定的 MapView 同样在此对齐口径。
		MapView->bShowExplorationFog = true;
		MapView->MapCenter = FVector2D::ZeroVector;
		MapView->MapExtent = FVector2D(
			ULDMapExplorationComponent::BoundsHalfCm,
			ULDMapExplorationComponent::BoundsHalfCm);
		MapView->BindExplorationComponent(InPlayer
			? (InPlayer->MapExploration
				? InPlayer->MapExploration
				: InPlayer->FindComponentByClass<ULDMapExplorationComponent>())
			: nullptr);
	}
	RefreshAll();
}

void ULDWorldMapWidget::UpdateExplorationText()
{
	if (!ExplorationText)
	{
		return; // WBP 未绑：百分比拼在 ZoneList 首行（RefreshZoneList）
	}
	const ULDMapExplorationComponent* Exploration = Player.IsValid()
		? (Player->MapExploration
			? Player->MapExploration
			: Player->FindComponentByClass<ULDMapExplorationComponent>())
		: nullptr;
	if (Exploration)
	{
		ExplorationText->SetText(FText::FromString(FString::Printf(
			TEXT("探索率 %d%%（%d/%d 格）"),
			Exploration->GetExploredPercent(),
			Exploration->GetExploredCellCount(),
			Exploration->GetTotalCellCount())));
	}
	else
	{
		ExplorationText->SetText(FText::FromString(TEXT("探索率 未探明")));
	}
}

void ULDWorldMapWidget::RefreshAll()
{
	if (MapView)
	{
		MapView->RefreshMarkers();
	}
	UpdatePlayerPose();
	UpdateExplorationText();
	RefreshZoneList();
}

void ULDWorldMapWidget::NotifyOpened()
{
	RefreshAll();
	// 打开期间 1Hz 更新玩家位姿（箭头跟随移动）；关闭即停表。
	// SetPlayerPose 内部按 ≤2Hz 节流刷新标记缓存，这里不另遍历。
	if (UWorld* World = GetWorld())
	{
		World->GetTimerManager().SetTimer(PoseTimer, this,
			&ULDWorldMapWidget::HandlePoseTimer, 1.0f, true);
	}
}

void ULDWorldMapWidget::NotifyClosed()
{
	StopPoseTimer();
}

void ULDWorldMapWidget::StopPoseTimer()
{
	if (UWorld* World = GetWorld())
	{
		World->GetTimerManager().ClearTimer(PoseTimer);
	}
}

void ULDWorldMapWidget::UpdatePlayerPose()
{
	if (MapView && Player.IsValid())
	{
		MapView->SetPlayerPose(Player->GetActorLocation(),
			Player->GetControlRotation().Yaw);
	}
}

void ULDWorldMapWidget::RefreshZoneList()
{
	if (!ZoneList || !WidgetTree)
	{
		return;
	}
	ZoneList->ClearChildren();

	// WBP 未绑 ExplorationText 时探索率拼名单首行（C++ 兜底
	// 面板有专用行，不重复显示）。
	if (!ExplorationText)
	{
		const ULDMapExplorationComponent* Exploration = Player.IsValid()
			? (Player->MapExploration
				? Player->MapExploration
				: Player->FindComponentByClass<ULDMapExplorationComponent>())
			: nullptr;
		const FString Line = Exploration
			? FString::Printf(TEXT("探索率 %d%%（%d/%d 格）"),
				Exploration->GetExploredPercent(),
				Exploration->GetExploredCellCount(),
				Exploration->GetTotalCellCount())
			: FString(TEXT("探索率 未探明"));
		UTextBlock* Row = MakeText(WidgetTree, Line, LDUIColors::AshYellow, 38.f);
		if (UVerticalBoxSlot* S = ZoneList->AddChildToVerticalBox(Row))
		{
			S->SetPadding(FMargin(0.f, 0.f, 0.f, 16.f));
		}
	}

	// 实读关卡据点：ZoneId -> 据点（同区多个时取第一个，
	// 关卡口径每区一个；查不到的区下面显示「未探明」）。
	TMap<FName, ALDZoneStronghold*> Strongholds;
	if (UWorld* World = GetWorld())
	{
		for (TActorIterator<ALDZoneStronghold> It(World); It; ++It)
		{
			if (ALDZoneStronghold* Stronghold = *It)
			{
				if (!Stronghold->ZoneId.IsNone()
					&& !Strongholds.Contains(Stronghold->ZoneId))
				{
					Strongholds.Add(Stronghold->ZoneId, Stronghold);
				}
			}
		}
	}

	for (const FZoneInfo& Zone : Zones)
	{
		const FName ZoneId(Zone.ZoneId);
		FString Line;
		FLinearColor Color = LDUIColors::PaperText;
		if (ZoneId == FName(TEXT("ZONE_CAMP")))
		{
			Line = FString::Printf(TEXT("%s · 营地"), Zone.DisplayName);
			Color = LDUIColors::AshYellow;
		}
		else if (ALDZoneStronghold* Stronghold = Strongholds.FindRef(ZoneId))
		{
			// 清剿判定与小地图标记同口径：!ShouldSpawnInfected()
			// 覆盖读档已清与本轮清完两种情形。
			if (!Stronghold->ShouldSpawnInfected())
			{
				Line = FString::Printf(TEXT("%s · 已清剿"), Zone.DisplayName);
				Color = FLinearColor(0.420f, 0.520f, 0.300f, 1.0f); // 苔绿，同标记色
			}
			else
			{
				Line = FString::Printf(TEXT("%s · 未清剿"), Zone.DisplayName);
				if (Stronghold->GetTotalCount() > 0)
				{
					Line += FString::Printf(TEXT("（感染者 %d/%d）"),
						Stronghold->GetAliveCount(), Stronghold->GetTotalCount());
				}
				Color = FLinearColor(0.620f, 0.240f, 0.180f, 1.0f); // 锈红，同标记色
			}
		}
		else
		{
			// 关卡里没有该区据点 Actor：如实写未探明，不编造状态。
			Line = FString::Printf(TEXT("%s · 未探明"), Zone.DisplayName);
			Color = LDUIColors::MutedText;
		}
		UTextBlock* Row = MakeText(WidgetTree, Line, Color, 36.f);
		if (UVerticalBoxSlot* S = ZoneList->AddChildToVerticalBox(Row))
		{
			S->SetPadding(FMargin(0.f, 0.f, 0.f, 12.f));
		}
	}
}

void ULDWorldMapWidget::PlayError()
{
	if (ULDAudioManager* Audio = ULDAudioManager::Get(this)) Audio->PlayUIError();
}

void ULDWorldMapWidget::PlayClick()
{
	if (ULDAudioManager* Audio = ULDAudioManager::Get(this)) Audio->PlayUIClick();
}

void ULDWorldMapWidget::HandleCloseClicked()
{
	PlayClick();
	OnClosed.Broadcast(); // HUD 收起面板并停位姿定时器
}

void ULDWorldMapWidget::HandlePoseTimer()
{
	// 安全兜底：面板已被收起却没走 NotifyClosed 时自停表，
	// 不留后台 1Hz 空转（手机省电口径）。
	if (GetVisibility() == ESlateVisibility::Collapsed)
	{
		StopPoseTimer();
		return;
	}
	UpdatePlayerPose();
	// 打开期间 1Hz 顺带刷探索率（走着开图也能看到百分比涨）；
	// WBP 未绑专用行时名单首行承载百分比，一并重刷名单。
	UpdateExplorationText();
	if (!ExplorationText)
	{
		RefreshZoneList();
	}
}

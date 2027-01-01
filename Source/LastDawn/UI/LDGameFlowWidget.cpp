#include "UI/LDGameFlowWidget.h"
#include "Audio/LDAudioManager.h"
#include "LDGameMode.h"
#include "LDQualitySettings.h"
#include "LDSaveGame.h"
#include "LDSettings.h"
#include "Systems/LDSaveGameEx.h"
#include "Systems/LDSaveSubsystem.h"
#include "World/LDFastTravelSign.h" // 新游戏清路牌静态解锁集（防串档）
#include "World/LDAnimalCaptureComponent.h" // 新游戏清携带动物（防串档）
#include "Systems/LDWoundComponent.h" // 新游戏清伤势（防串档）
#include "World/LDDeathCache.h" // 新游戏清遗物包（防串档，v26）+ 死亡界面提示行查询/事件
#include "UI/LDSettingsWidget.h"
#include "UI/LDUICommon.h"
#include "Styling/SlateColor.h"
#include "Blueprint/WidgetTree.h"
#include "Components/Border.h"
#include "Components/Button.h"
#include "Components/CanvasPanel.h"
#include "Components/CanvasPanelSlot.h"
#include "Components/HorizontalBox.h"
#include "Components/HorizontalBoxSlot.h"
#include "Components/TextBlock.h"
#include "Components/VerticalBox.h"
#include "Components/VerticalBoxSlot.h"
#include "GameFramework/Pawn.h"
#include "GameFramework/PlayerController.h"
#include "Kismet/GameplayStatics.h"

namespace
{
// 版本标注与 Config/DefaultEngine.ini 的 ProjectVersion 同步（改一处
// 同步另一处）；EngineSettings 模块未链接，不为读版本号加模块依赖。
const TCHAR* VersionLabel = TEXT("版本 0.1.0-ue5 · UE5 开发版");

// 遗物包提示行暗橙：与指南针/小地图遗物包标记、包体小旗同色，
// 玩家在死亡界面看到的颜色与进游戏后找的标记一致（只在本文件
// 用，不扩公共色表，同指南针/小地图口径）。
const FLinearColor DeathCacheTextColor(0.850f, 0.450f, 0.150f, 1.0f);

// 八方位名（与指南针/小地图罗盘同口径：0=北(+X)，顺时针每 45°
// 一个，东(+Y)=90°、南(-X)=180°、西(-Y)=270°）。
const TCHAR* DeathCacheDirectionNames[8] = {
	TEXT("北"), TEXT("东北"), TEXT("东"), TEXT("东南"),
	TEXT("南"), TEXT("西南"), TEXT("西"), TEXT("西北")
};

// 遗物包提示行文案：方向/距离以 FromLocation（营地重生点）为
// 参照，距离取标记查询的 DistanceCm 取整米，方向按平面方位角
// 量化到八方位；10m 内方位角不稳定且无导航意义，改写「就在
// 营地附近」。剩余时长按游戏日（剩余秒 / 一天秒数）一位小数，
// 不足 0.1 天改走遗物包既有 FormatRemainingTime 分钟/秒口径，
// 已到 0 写「即将消失」（标记仍有效但计时已尽的边缘情况）。
FString FormatDeathCacheLine(const FLDDeathCacheMarker& Marker,
	const FVector& FromLocation, bool bFromCamp, float DayLengthSeconds)
{
	const int32 DistanceMeters =
		FMath::RoundToInt(Marker.DistanceCm / 100.f); // cm -> m 取整
	FString LocationPart;
	if (DistanceMeters < 10)
	{
		LocationPart = FString::Printf(
			bFromCamp ? TEXT("遗物包就在营地附近（约 %dm）")
					  : TEXT("遗物包就在附近（约 %dm）"),
			DistanceMeters);
	}
	else
	{
		const FVector Delta = Marker.Location - FromLocation;
		float Bearing = FMath::RadiansToDegrees(
			FMath::Atan2(Delta.Y, Delta.X)); // 0=北，顺时针为正
		if (Bearing < 0.f) Bearing += 360.f;
		const int32 DirectionIndex =
			FMath::RoundToInt(Bearing / 45.f) % 8;
		LocationPart = FString::Printf(
			bFromCamp ? TEXT("遗物包在营地%s %dm")
					  : TEXT("遗物包在%s %dm"),
			DeathCacheDirectionNames[DirectionIndex], DistanceMeters);
	}

	FString RemainingPart;
	const float SafeDayLength = FMath::Max(DayLengthSeconds, 1.f);
	const float RemainingDays = Marker.RemainingSeconds / SafeDayLength;
	if (Marker.RemainingSeconds <= 0.f)
	{
		RemainingPart = TEXT("即将消失");
	}
	else if (RemainingDays >= 0.1f)
	{
		RemainingPart = FString::Printf(
			TEXT("还能保留约 %.1f 天"), RemainingDays);
	}
	else
	{
		RemainingPart =
			ALDDeathCache::FormatRemainingTime(Marker.RemainingSeconds)
				.ToString();
	}

	return FString::Printf(TEXT("%s · %d 件 · %s"),
		*LocationPart, Marker.TotalItemCount, *RemainingPart);
}

// 确认新游戏删档重开关卡后，跳过一次启动主菜单直接进游戏。进程内
// 一次性标记不落盘：重开途中进程被杀，重启后主菜单照常显示（此时
// 自动槽/0 号槽已删，继续游戏置灰，点新游戏即无存档直接开局）。
bool bSkipMainMenuOnNextStartup = false;

UTextBlock* MakeFlowText(UWidgetTree* Tree, const FString& Text,
	const FLinearColor& Color, bool bWrap = false)
{
	UTextBlock* Label = Tree->ConstructWidget<UTextBlock>(UTextBlock::StaticClass());
	Label->SetText(FText::FromString(Text));
	Label->SetJustification(ETextJustify::Center);
	Label->SetColorAndOpacity(FSlateColor(Color));
	Label->SetAutoWrapText(bWrap);
	Label->SetVisibility(ESlateVisibility::HitTestInvisible);
	return Label;
}

UButton* MakeFlowButton(UWidgetTree* Tree, const TCHAR* Name,
	const TCHAR* Title, TObjectPtr<UTextBlock>* OutLabel = nullptr)
{
	UButton* Btn = Tree->ConstructWidget<UButton>(UButton::StaticClass(), Name);
	Btn->SetBackgroundColor(LDUIColors::ButtonNormal);
	UTextBlock* Label = MakeFlowText(Tree, Title, LDUIColors::PaperText);
	Btn->SetContent(Label);
	if (OutLabel)
	{
		*OutLabel = Label;
	}
	return Btn;
}

// 画质标注：当前档实际数值 + 默认均衡档数值分清写（与
// LDSettingsWidget / LDQualitySettings 基线同步，改基线须同步改这里），
// 极致档只在玩家手动选时才是当前档，永不冒充默认。
FString QualityHintText()
{
	FString Current;
	switch (ULDQualitySettings::GetCurrentTier())
	{
	case ELDQualityTier::Smooth:
		Current = TEXT("当前画质：流畅 · 动态分辨率约 1386×640~1600×720 · 阴影 1024");
		break;
	case ELDQualityTier::Extreme:
		Current = TEXT("当前画质：极致（手动）· 原生 2772×1280 · 主角/武器贴图 4K · 阴影 4096 · Lumen 实验，接受掉帧发烫");
		break;
	case ELDQualityTier::Balanced:
	default:
		Current = TEXT("当前画质：均衡（默认）· 动态分辨率约 1920×864~2218×1024 · 近景贴图 2K · 阴影 2048 · 目标 60 帧不烫");
		break;
	}
	return Current
		+ TEXT("\n默认档为均衡（约 1920×864~2218×1024 动态 · 近景 2K · 阴影 2048）；极致需手动开启。")
		+ TEXT("\n画质档位进入游戏后，从左侧收纳盒「设置」调整。");
}

// 存档摘要一行：只拼存档头里的真实字段（天数/存档时间/已玩时长），
// 字段为 0（旧版存档合成头无时间/时长）整段省略，不编造；章节不在
// FLDSaveHeader 里，故不显示。存档时间是 UTC unix 秒，按本机当前
// 时区偏移换算显示（FDateTime 无本地换算接口，Now-UtcNow 即偏移）。
FString FormatSaveHeaderLine(const FString& Title, const FLDSaveHeader& Header)
{
	FString Line = Title;
	if (Header.DayCount > 0)
	{
		Line += FString::Printf(TEXT(" · 第 %d 天"), Header.DayCount);
	}
	if (Header.SavedAtUnixSeconds > 0)
	{
		const FDateTime Local = FDateTime::FromUnixTimestamp(
			Header.SavedAtUnixSeconds)
			+ (FDateTime::Now() - FDateTime::UtcNow());
		Line += FString::Printf(TEXT(" · %04d-%02d-%02d %02d:%02d"),
			Local.GetYear(), Local.GetMonth(), Local.GetDay(),
			Local.GetHour(), Local.GetMinute());
	}
	if (Header.PlaySeconds >= 60.f)
	{
		const int32 TotalMinutes =
			FMath::FloorToInt(Header.PlaySeconds / 60.f);
		Line += TotalMinutes >= 60
			? FString::Printf(TEXT(" · 已玩 %d 小时 %d 分"),
				TotalMinutes / 60, TotalMinutes % 60)
			: FString::Printf(TEXT(" · 已玩 %d 分钟"), TotalMinutes);
	}
	return Line;
}

// 自动槽存档头：子系统只给手动槽 GetSlotHeader，自动槽直接读档取头
// （同步读，只在主菜单/暂停打开时调，与 GetSlotHeader 同口径）。
// 旧版 ULDSaveGame 只有天数字段，合成头其余为 0、摘要自动省略。
bool ReadAutoSaveHeader(FLDSaveHeader& OutHeader)
{
	const FString Slot = ULDSaveSubsystem::AutoSaveSlotName();
	if (!UGameplayStatics::DoesSaveGameExist(Slot, LDSettings::SaveUserIndex))
	{
		return false;
	}
	USaveGame* Loaded = UGameplayStatics::LoadGameFromSlot(
		Slot, LDSettings::SaveUserIndex);
	if (const ULDSaveGameEx* Ex = Cast<ULDSaveGameEx>(Loaded))
	{
		OutHeader = Ex->Header;
		return true;
	}
	if (const ULDSaveGame* Legacy = Cast<ULDSaveGame>(Loaded))
	{
		OutHeader = FLDSaveHeader();
		OutHeader.SaveVersion = 1;
		OutHeader.DayCount = Legacy->DayCount;
		return true;
	}
	return false;
}
} // namespace

void ULDGameFlowWidget::NativeConstruct()
{
	Super::NativeConstruct();
	BuildFallbackIfNeeded();
	BindButtons();
	BindSaveFinished();
	BindDeathCacheEvents();
	// Show* 可能在构造前已调用（状态先存下）：构造时把显隐落到控件树，
	// 不覆盖已打开的主菜单/死亡界面。默认 Hidden 则整层收起不挡 HUD。
	ApplyStateVisibility();
	if (FlowState == ELDGameFlowState::MainMenu)
	{
		RefreshMainMenuState();
	}
	else if (FlowState == ELDGameFlowState::Dead)
	{
		RefreshDeathState();
	}
}

void ULDGameFlowWidget::NativeDestruct()
{
	UnbindDeathCacheEvents();
	Super::NativeDestruct();
}

void ULDGameFlowWidget::BuildFallbackIfNeeded()
{
	if (BtnContinue && BtnNewGame && BtnConfirmNewGame && BtnCancelNewGame
		&& BtnResume && BtnSave && BtnBackToMainMenu && BtnRespawn && BtnLoadSave)
	{
		return; // WBP 已全绑
	}
	if (!WidgetTree) return;

	// C++ 兜底布局：全屏压暗层 + 居中面板（横屏手机，面板 1040×840，
	// 四周留画面；配色沿 LDUIColors 末世低饱和）。本控件在 HUD Canvas
	// 里全屏锚点，根 Canvas 即全屏。
	UCanvasPanel* Root = WidgetTree->ConstructWidget<UCanvasPanel>(
		UCanvasPanel::StaticClass(), TEXT("GameFlowRoot"));
	WidgetTree->RootWidget = Root;

	UBorder* DimBorder = WidgetTree->ConstructWidget<UBorder>(
		UBorder::StaticClass(), TEXT("DimBorder"));
	DimBorder->SetBrushColor(LDUIColors::PanelDarkStrong);
	if (UCanvasPanelSlot* S = Root->AddChildToCanvas(DimBorder))
	{
		S->SetAnchors(FAnchors(0.f, 0.f, 1.f, 1.f));
		S->SetOffsets(FMargin(0.f));
	}

	PanelBorder = WidgetTree->ConstructWidget<UBorder>(
		UBorder::StaticClass(), TEXT("PanelBorder"));
	PanelBorder->SetBrushColor(LDUIColors::PanelDark);
	PanelBorder->SetPadding(FMargin(36.f, 28.f));
	if (UCanvasPanelSlot* S = Root->AddChildToCanvas(PanelBorder))
	{
		S->SetAnchors(FAnchors(0.5f, 0.5f, 0.5f, 0.5f));
		S->SetAlignment(FVector2D(0.5f, 0.5f));
		S->SetPosition(FVector2D(0.f, 0.f));
		S->SetSize(FVector2D(1040.f, 840.f));
	}

	UVerticalBox* RootBox = WidgetTree->ConstructWidget<UVerticalBox>(
		UVerticalBox::StaticClass(), TEXT("FlowRootBox"));
	PanelBorder->SetContent(RootBox);

	auto AddRow = [](UVerticalBox* Box, UWidget* Row, float TopPad, bool bFill)
	{
		if (UVerticalBoxSlot* S = Box->AddChildToVerticalBox(Row))
		{
			S->SetSize(FSlateChildSize(bFill ? ESlateSizeRule::Fill
											 : ESlateSizeRule::Automatic));
			S->SetPadding(FMargin(0.f, TopPad, 0.f, 0.f));
		}
	};

	// —— 主菜单态 ——
	MainMenuBox = WidgetTree->ConstructWidget<UVerticalBox>(
		UVerticalBox::StaticClass(), TEXT("MainMenuBox"));
	AddRow(RootBox.Get(), MainMenuBox.Get(), 0.f, true);
	AddRow(MainMenuBox.Get(), MakeFlowText(WidgetTree,
		TEXT("最后曙光 LAST DAWN"), LDUIColors::PaperText), 0.f, false);
	AddRow(MainMenuBox.Get(), MakeFlowText(WidgetTree,
		TEXT("长夜之后，守住营地，活到天亮。"), LDUIColors::MutedText), 8.f, false);

	BtnContinue = MakeFlowButton(WidgetTree, TEXT("BtnContinue"),
		TEXT("继续游戏"), &LabelContinue);
	AddRow(MainMenuBox.Get(), BtnContinue.Get(), 28.f, true);
	// 存档摘要（自动槽 + 手动槽真实存档头；无存档时整行空）
	LabelSaveSummary = MakeFlowText(WidgetTree, TEXT(""),
		LDUIColors::MutedText, /*bWrap=*/true);
	AddRow(MainMenuBox.Get(), LabelSaveSummary.Get(), 10.f, false);
	BtnNewGame = MakeFlowButton(WidgetTree, TEXT("BtnNewGame"), TEXT("新游戏"));
	AddRow(MainMenuBox.Get(), BtnNewGame.Get(), 12.f, true);

	// 新游戏二次确认（有存档时才出现，防误删）
	ConfirmBox = WidgetTree->ConstructWidget<UVerticalBox>(
		UVerticalBox::StaticClass(), TEXT("ConfirmBox"));
	AddRow(MainMenuBox.Get(), ConfirmBox.Get(), 12.f, false);
	AddRow(ConfirmBox.Get(), MakeFlowText(WidgetTree,
		TEXT("已有存档：新游戏将删除自动存档与 0 号存档并重新开始（1/2 号手动存档保留）。确定吗？"),
		LDUIColors::RustAccent, /*bWrap=*/true), 0.f, false);
	BtnConfirmNewGame = MakeFlowButton(WidgetTree, TEXT("BtnConfirmNewGame"),
		TEXT("确定新游戏"));
	AddRow(ConfirmBox.Get(), BtnConfirmNewGame.Get(), 10.f, false);
	BtnCancelNewGame = MakeFlowButton(WidgetTree, TEXT("BtnCancelNewGame"),
		TEXT("取消"));
	AddRow(ConfirmBox.Get(), BtnCancelNewGame.Get(), 8.f, false);
	ConfirmBox->SetVisibility(ESlateVisibility::Collapsed);

	LabelQualityHint = MakeFlowText(WidgetTree, QualityHintText(),
		LDUIColors::MutedText, /*bWrap=*/true);
	AddRow(MainMenuBox.Get(), LabelQualityHint.Get(), 20.f, false);
	AddRow(MainMenuBox.Get(), MakeFlowText(WidgetTree,
		VersionLabel, LDUIColors::MutedText), 8.f, false);
	LabelMainHint = MakeFlowText(WidgetTree, TEXT(""), LDUIColors::RustAccent,
		/*bWrap=*/true);
	AddRow(MainMenuBox.Get(), LabelMainHint.Get(), 8.f, false);

	// —— 暂停态 ——
	PauseBox = WidgetTree->ConstructWidget<UVerticalBox>(
		UVerticalBox::StaticClass(), TEXT("PauseBox"));
	AddRow(RootBox.Get(), PauseBox.Get(), 0.f, true);
	AddRow(PauseBox.Get(), MakeFlowText(WidgetTree,
		TEXT("暂停"), LDUIColors::PaperText), 0.f, false);
	BtnResume = MakeFlowButton(WidgetTree, TEXT("BtnResume"), TEXT("继续游戏"));
	AddRow(PauseBox.Get(), BtnResume.Get(), 28.f, true);
	BtnSave = MakeFlowButton(WidgetTree, TEXT("BtnSave"), TEXT("存档到自动槽"));
	AddRow(PauseBox.Get(), BtnSave.Get(), 12.f, true);
	// 手动存档三槽并排（点槽即写入覆盖，按钮上先显示该槽旧档摘要
	// 供玩家确认；每槽等宽大按钮，横屏触屏目标足够）
	{
		UHorizontalBox* SlotRow = WidgetTree->ConstructWidget<UHorizontalBox>(
			UHorizontalBox::StaticClass(), TEXT("SaveSlotRow"));
		BtnSaveSlot0 = MakeFlowButton(WidgetTree, TEXT("BtnSaveSlot0"),
			TEXT("手动槽 0"), &LabelSaveSlot0);
		BtnSaveSlot1 = MakeFlowButton(WidgetTree, TEXT("BtnSaveSlot1"),
			TEXT("手动槽 1"), &LabelSaveSlot1);
		BtnSaveSlot2 = MakeFlowButton(WidgetTree, TEXT("BtnSaveSlot2"),
			TEXT("手动槽 2"), &LabelSaveSlot2);
		UButton* SlotButtons[] = { BtnSaveSlot0.Get(), BtnSaveSlot1.Get(),
			BtnSaveSlot2.Get() };
		for (int32 i = 0; i < UE_ARRAY_COUNT(SlotButtons); ++i)
		{
			if (UHorizontalBoxSlot* S =
				SlotRow->AddChildToHorizontalBox(SlotButtons[i]))
			{
				S->SetSize(FSlateChildSize(ESlateSizeRule::Fill));
				S->SetPadding(FMargin(i > 0 ? 12.f : 0.f, 0.f, 0.f, 0.f));
			}
		}
		AddRow(PauseBox.Get(), SlotRow, 12.f, true);
	}
	BtnBackToMainMenu = MakeFlowButton(WidgetTree, TEXT("BtnBackToMainMenu"),
		TEXT("回主菜单（自动存档）"));
	AddRow(PauseBox.Get(), BtnBackToMainMenu.Get(), 12.f, true);
	LabelPauseHint = MakeFlowText(WidgetTree, TEXT(""), LDUIColors::MutedText,
		/*bWrap=*/true);
	AddRow(PauseBox.Get(), LabelPauseHint.Get(), 16.f, false);

	// —— 死亡态 ——
	DeathBox = WidgetTree->ConstructWidget<UVerticalBox>(
		UVerticalBox::StaticClass(), TEXT("DeathBox"));
	AddRow(RootBox.Get(), DeathBox.Get(), 0.f, true);
	AddRow(DeathBox.Get(), MakeFlowText(WidgetTree,
		TEXT("长夜吞没了你"), LDUIColors::PaperText), 0.f, false);
	LabelDeathReason = MakeFlowText(WidgetTree, TEXT(""), LDUIColors::MutedText,
		/*bWrap=*/true);
	AddRow(DeathBox.Get(), LabelDeathReason.Get(), 10.f, false);
	// 遗物包提示行：默认 Collapsed（无包不留占位），RefreshDeathState
	// 查到包才显示；暗橙与指南针/小地图标记同色
	LabelDeathCache = MakeFlowText(WidgetTree, TEXT(""),
		DeathCacheTextColor, /*bWrap=*/true);
	LabelDeathCache->SetVisibility(ESlateVisibility::Collapsed);
	AddRow(DeathBox.Get(), LabelDeathCache.Get(), 10.f, false);
	BtnRespawn = MakeFlowButton(WidgetTree, TEXT("BtnRespawn"),
		TEXT("在营地重生"));
	AddRow(DeathBox.Get(), BtnRespawn.Get(), 28.f, true);
	BtnLoadSave = MakeFlowButton(WidgetTree, TEXT("BtnLoadSave"),
		TEXT("读取存档"), &LabelLoadSave);
	AddRow(DeathBox.Get(), BtnLoadSave.Get(), 12.f, true);
	LabelDeathHint = MakeFlowText(WidgetTree, TEXT(""), LDUIColors::RustAccent,
		/*bWrap=*/true);
	AddRow(DeathBox.Get(), LabelDeathHint.Get(), 16.f, false);
}

void ULDGameFlowWidget::BindButtons()
{
	if (bButtonsBound) return;
	if (BtnContinue)
		BtnContinue->OnClicked.AddUniqueDynamic(this, &ULDGameFlowWidget::HandleContinueClicked);
	if (BtnNewGame)
		BtnNewGame->OnClicked.AddUniqueDynamic(this, &ULDGameFlowWidget::HandleNewGameClicked);
	if (BtnConfirmNewGame)
		BtnConfirmNewGame->OnClicked.AddUniqueDynamic(this, &ULDGameFlowWidget::HandleConfirmNewGameClicked);
	if (BtnCancelNewGame)
		BtnCancelNewGame->OnClicked.AddUniqueDynamic(this, &ULDGameFlowWidget::HandleCancelNewGameClicked);
	if (BtnResume)
		BtnResume->OnClicked.AddUniqueDynamic(this, &ULDGameFlowWidget::HandleResumeClicked);
	if (BtnSave)
		BtnSave->OnClicked.AddUniqueDynamic(this, &ULDGameFlowWidget::HandleSaveClicked);
	if (BtnBackToMainMenu)
		BtnBackToMainMenu->OnClicked.AddUniqueDynamic(this, &ULDGameFlowWidget::HandleBackToMainMenuClicked);
	if (BtnRespawn)
		BtnRespawn->OnClicked.AddUniqueDynamic(this, &ULDGameFlowWidget::HandleRespawnClicked);
	if (BtnLoadSave)
		BtnLoadSave->OnClicked.AddUniqueDynamic(this, &ULDGameFlowWidget::HandleLoadSaveClicked);
	if (BtnSaveSlot0)
		BtnSaveSlot0->OnClicked.AddUniqueDynamic(this, &ULDGameFlowWidget::HandleSaveSlot0Clicked);
	if (BtnSaveSlot1)
		BtnSaveSlot1->OnClicked.AddUniqueDynamic(this, &ULDGameFlowWidget::HandleSaveSlot1Clicked);
	if (BtnSaveSlot2)
		BtnSaveSlot2->OnClicked.AddUniqueDynamic(this, &ULDGameFlowWidget::HandleSaveSlot2Clicked);
	bButtonsBound = BtnContinue != nullptr && BtnNewGame != nullptr
		&& BtnConfirmNewGame != nullptr && BtnCancelNewGame != nullptr
		&& BtnResume != nullptr && BtnSave != nullptr
		&& BtnBackToMainMenu != nullptr && BtnRespawn != nullptr
		&& BtnLoadSave != nullptr;
}

void ULDGameFlowWidget::ApplyStateVisibility()
{
	SetVisibility(FlowState == ELDGameFlowState::Hidden
		? ESlateVisibility::Collapsed : ESlateVisibility::Visible);
	if (MainMenuBox)
	{
		MainMenuBox->SetVisibility(FlowState == ELDGameFlowState::MainMenu
			? ESlateVisibility::Visible : ESlateVisibility::Collapsed);
	}
	if (PauseBox)
	{
		PauseBox->SetVisibility(FlowState == ELDGameFlowState::Paused
			? ESlateVisibility::Visible : ESlateVisibility::Collapsed);
	}
	if (DeathBox)
	{
		DeathBox->SetVisibility(FlowState == ELDGameFlowState::Dead
			? ESlateVisibility::Visible : ESlateVisibility::Collapsed);
	}
	if (ConfirmBox)
	{
		ConfirmBox->SetVisibility(
			FlowState == ELDGameFlowState::MainMenu && bNewGameConfirmShown
				? ESlateVisibility::Visible : ESlateVisibility::Collapsed);
	}
}

void ULDGameFlowWidget::OpenFlowLayer()
{
	// 暂停世界：生存衰减/感染者 AI/昼夜与 GameMode 延迟重生计时器
	// 一并冻结；UMG 按钮是事件驱动、无 Tick，暂停下照常可点。
	// 切后台自动存档走 GameMode 生命周期委托，不受暂停影响。
	UGameplayStatics::SetGamePaused(this, true);
	if (APlayerController* PC = GetOwningPlayerController())
	{
		// UIOnly：触摸只进流程层，摇杆/战斗钮不吃穿透触摸防误触。
		FInputModeUIOnly InputMode;
		InputMode.SetWidgetToFocus(TakeWidget());
		InputMode.SetLockMouseToViewportBehavior(EMouseLockMode::DoNotLock);
		PC->SetInputMode(InputMode);
		// 安卓无光标此项无感；桌面 PIE 需要光标才能点按钮。
		PC->bShowMouseCursor = true;
	}
}

void ULDGameFlowWidget::EnterGame()
{
	FlowState = ELDGameFlowState::Hidden;
	bNewGameConfirmShown = false;
	DeathReasonText = FText::GetEmpty(); // 清上一条命死因，防串话
	if (LabelDeathCache)
	{
		// 遗物包提示行同清：下次死亡 ShowDeath 时重新查询刷新，
		// 不残留上一条命的方向/距离
		LabelDeathCache->SetText(FText::GetEmpty());
		LabelDeathCache->SetVisibility(ESlateVisibility::Collapsed);
	}
	ApplyStateVisibility();
	// HUD 构造会把 LookArea 灵敏度重置为基线 0.045，进游戏前重申
	// 设置里持久化的倍率（设置面板懒创建、未必已打开过）。
	ULDSettingsWidget::ApplyPersistedLookSensitivity(this);
	UGameplayStatics::SetGamePaused(this, false);
	if (APlayerController* PC = GetOwningPlayerController())
	{
		// GameAndUI：触屏 HUD 按钮/摇杆吃触摸的同时角色输入不断
		// （UI/README 规格：不锁鼠标、隐藏光标）。
		FInputModeGameAndUI InputMode;
		InputMode.SetLockMouseToViewportBehavior(EMouseLockMode::DoNotLock);
		InputMode.SetHideCursorDuringCapture(false);
		PC->SetInputMode(InputMode);
		PC->bShowMouseCursor = false;
	}
}

void ULDGameFlowWidget::SetFlowState(ELDGameFlowState NewState)
{
	FlowState = NewState;
	BuildFallbackIfNeeded();
	BindButtons();
	ApplyStateVisibility();
	OpenFlowLayer();
}

void ULDGameFlowWidget::ShowMainMenu(bool bIsStartup)
{
	if (bIsStartup && bSkipMainMenuOnNextStartup)
	{
		// 刚确认新游戏重开关卡：直接进游戏，不再让玩家点一次新游戏。
		bSkipMainMenuOnNextStartup = false;
		EnterGame();
		return;
	}
	bNewGameConfirmShown = false;
	SetFlowState(ELDGameFlowState::MainMenu);
	RefreshMainMenuState();
}

void ULDGameFlowWidget::ShowPause()
{
	// 只从游戏中开暂停；主菜单/死亡态收纳盒在本层之下本就点不到，
	// 这里再挡一层防游戏侧误调把死亡界面顶掉。
	if (FlowState != ELDGameFlowState::Hidden) return;
	SetFlowState(ELDGameFlowState::Paused);
	BindSaveFinished(); // 构造时子系统未就绪则在此补绑
	RefreshManualSlotButtons(); // 槽位摘要以盘上存档头为准
	if (LabelPauseHint)
	{
		if (IsSaveFeedbackStillPending())
		{
			LabelPauseHint->SetText(FText::FromString(FString::Printf(
				TEXT("正在写入%s…"), *PendingSaveDisplayName)));
		}
		else
		{
			// 上次请求结果未达（被后续自动存档覆盖队列等）已在
			// IsSaveFeedbackStillPending 清登记；槽位摘要即真相，
			// 不假报成功，玩家可重新点存。
			LabelPauseHint->SetText(FText::GetEmpty());
		}
	}
}

void ULDGameFlowWidget::ShowDeath(const FText& DeathReason)
{
	if (!DeathReason.IsEmpty())
	{
		DeathReasonText = DeathReason;
	}
	bNewGameConfirmShown = false;
	SetFlowState(ELDGameFlowState::Dead);
	RefreshDeathState();
}

void ULDGameFlowWidget::SetDeathReasonText(const FText& DeathReason)
{
	DeathReasonText = DeathReason;
	if (FlowState == ELDGameFlowState::Dead)
	{
		RefreshDeathState();
	}
}

bool ULDGameFlowWidget::HasAnySave() const
{
	// 自动槽是 LoadGameNow 实际读的槽；0 号槽是手动槽起点
	// （ULDSaveSubsystem::DoesSlotExist(0)）。任一存在即有存档。
	if (UGameplayStatics::DoesSaveGameExist(
			ULDSaveSubsystem::AutoSaveSlotName(), LDSettings::SaveUserIndex))
	{
		return true;
	}
	if (const ULDSaveSubsystem* SaveSub = ULDSaveSubsystem::Get(this))
	{
		return SaveSub->DoesSlotExist(0);
	}
	return UGameplayStatics::DoesSaveGameExist(
		LDSettings::SaveSlotName, LDSettings::SaveUserIndex);
}

void ULDGameFlowWidget::RefreshMainMenuState()
{
	const bool bHasSave = HasAnySave();
	if (BtnContinue)
	{
		// 无存档置灰但保持可点：点按走 PlayUIError + 提示，
		// 若 SetIsEnabled(false) 则点击无任何反馈（与任务口径不符）。
		BtnContinue->SetBackgroundColor(bHasSave
			? LDUIColors::ButtonNormal : LDUIColors::ButtonDisabled);
	}
	if (LabelContinue)
	{
		LabelContinue->SetText(FText::FromString(
			bHasSave ? TEXT("继续游戏") : TEXT("继续游戏（暂无存档）")));
		LabelContinue->SetColorAndOpacity(FSlateColor(bHasSave
			? LDUIColors::PaperText : LDUIColors::MutedText));
	}
	if (LabelQualityHint)
	{
		LabelQualityHint->SetText(FText::FromString(QualityHintText()));
	}
	if (LabelMainHint)
	{
		LabelMainHint->SetText(FText::GetEmpty());
	}
	RefreshSaveSummary();
	// 主菜单显示时 HUD 已构造完：重申持久化灵敏度（见 EnterGame）
	ULDSettingsWidget::ApplyPersistedLookSensitivity(this);
	ApplyStateVisibility(); // 确认框显隐跟 bNewGameConfirmShown 同步
}

void ULDGameFlowWidget::RefreshSaveSummary()
{
	if (!LabelSaveSummary)
	{
		return;
	}
	// 逐行列存在的槽（自动槽在前，继续游戏实际读的就是它）；
	// 全无存档则整行空，继续按钮的「暂无存档」标注已说明。
	TArray<FString> Lines;
	FLDSaveHeader Header;
	if (ReadAutoSaveHeader(Header))
	{
		Lines.Add(FormatSaveHeaderLine(TEXT("自动存档"), Header));
	}
	if (const ULDSaveSubsystem* SaveSub = ULDSaveSubsystem::Get(this))
	{
		for (int32 i = 0; i < ULDSaveSubsystem::ManualSlotCount; ++i)
		{
			if (SaveSub->GetSlotHeader(i, Header))
			{
				Lines.Add(FormatSaveHeaderLine(
					FString::Printf(TEXT("手动槽 %d"), i), Header));
			}
		}
	}
	LabelSaveSummary->SetText(FText::FromString(
		FString::Join(Lines, TEXT("\n"))));
}

void ULDGameFlowWidget::RefreshManualSlotButtons()
{
	UTextBlock* Labels[] = { LabelSaveSlot0.Get(), LabelSaveSlot1.Get(),
		LabelSaveSlot2.Get() };
	const ULDSaveSubsystem* SaveSub = ULDSaveSubsystem::Get(this);
	for (int32 i = 0; i < ULDSaveSubsystem::ManualSlotCount; ++i)
	{
		if (!Labels[i])
		{
			continue;
		}
		FLDSaveHeader Header;
		if (SaveSub && SaveSub->GetSlotHeader(i, Header))
		{
			// 第一行槽名、第二行旧档摘要：点按覆盖前玩家看得见
			Labels[i]->SetText(FText::FromString(
				FormatSaveHeaderLine(
					FString::Printf(TEXT("手动槽 %d"), i), Header)
				+ TEXT("\n点按覆盖存档")));
			Labels[i]->SetColorAndOpacity(FSlateColor(LDUIColors::PaperText));
		}
		else
		{
			Labels[i]->SetText(FText::FromString(FString::Printf(
				TEXT("手动槽 %d\n空槽 · 点按存档"), i)));
			Labels[i]->SetColorAndOpacity(FSlateColor(LDUIColors::MutedText));
		}
	}
}

void ULDGameFlowWidget::RefreshDeathState()
{
	if (LabelDeathReason)
	{
		// 死因由 HUD 从生存组件伤害来源记录传入（真实来源）；为空
		// 说明来源记录不可用，如实写未知，不编造。
		LabelDeathReason->SetText(DeathReasonText.IsEmpty()
			? FText::FromString(TEXT("你倒在了长夜里，没人看清是什么夺走了你。"))
			: DeathReasonText);
	}
	const bool bHasSave = HasAnySave();
	if (BtnLoadSave)
	{
		BtnLoadSave->SetBackgroundColor(bHasSave
			? LDUIColors::ButtonNormal : LDUIColors::ButtonDisabled);
	}
	if (LabelLoadSave)
	{
		LabelLoadSave->SetText(FText::FromString(
			bHasSave ? TEXT("读取存档") : TEXT("读取存档（暂无存档）")));
		LabelLoadSave->SetColorAndOpacity(FSlateColor(bHasSave
			? LDUIColors::PaperText : LDUIColors::MutedText));
	}
	if (LabelDeathHint)
	{
		LabelDeathHint->SetText(FText::GetEmpty());
	}
	// 遗物包提示行：死亡界面打开时查一次（无 Tick/定时器，
	// 界面打开即暂停世界，遗物包寿命随之冻结不会中途过期）
	RefreshDeathCacheLine();
}

void ULDGameFlowWidget::RefreshDeathCacheLine()
{
	if (!LabelDeathCache)
	{
		return; // WBP 未绑可选行：无此控件，其余死亡流程照常
	}
	// 参照点取营地重生点（与「在营地重生」落点同一解析口径）：
	// 尸体就在遗物包旁，以尸体为参照恒约 0m 无意义。GameMode
	// 不可用时退回玩家 Pawn 位置、文案去掉「营地」不误报参照。
	ALDGameMode* GameMode = Cast<ALDGameMode>(
		UGameplayStatics::GetGameMode(this));
	FVector FromLocation = FVector::ZeroVector;
	bool bFromCamp = false;
	// 一天秒数取 GameMode 配置（默认 1200）；拿不到时用同默认值
	float DayLengthSeconds = 1200.f;
	if (GameMode)
	{
		FromLocation = GameMode->ResolveCampRespawnLocation();
		bFromCamp = true;
		DayLengthSeconds = GameMode->DayLengthSeconds;
	}
	else if (APawn* Pawn = UGameplayStatics::GetPlayerPawn(this, 0))
	{
		FromLocation = Pawn->GetActorLocation();
	}

	// 复用指南针/小地图同一静态查询口，不另写查找：无包（空包
	// 未生成/已过期/已回收）返回 false，整行 Collapsed 不留占位
	FLDDeathCacheMarker Marker;
	if (!ALDDeathCache::GetActiveMarkerInfo(FromLocation, Marker)
		|| !Marker.bValid)
	{
		LabelDeathCache->SetText(FText::GetEmpty());
		LabelDeathCache->SetVisibility(ESlateVisibility::Collapsed);
		return;
	}
	LabelDeathCache->SetText(FText::FromString(FormatDeathCacheLine(
		Marker, FromLocation, bFromCamp, DayLengthSeconds)));
	LabelDeathCache->SetVisibility(ESlateVisibility::HitTestInvisible);
}

void ULDGameFlowWidget::BindDeathCacheEvents()
{
	if (bDeathCacheEventsBound) return;
	bDeathCacheEventsBound = true;
	ALDDeathCache::OnCacheSpawned().AddUObject(
		this, &ULDGameFlowWidget::HandleDeathCacheSpawned);
	ALDDeathCache::OnCacheExpired().AddUObject(
		this, &ULDGameFlowWidget::HandleDeathCacheExpired);
}

void ULDGameFlowWidget::UnbindDeathCacheEvents()
{
	if (!bDeathCacheEventsBound) return;
	bDeathCacheEventsBound = false;
	ALDDeathCache::OnCacheSpawned().RemoveAll(this);
	ALDDeathCache::OnCacheExpired().RemoveAll(this);
}

void ULDGameFlowWidget::HandleDeathCacheSpawned(ALDDeathCache* /*Cache*/)
{
	// HUD 开死亡界面与主角生成遗物包同绑 OnDeath、顺序无契约
	// 保证：若界面先开、打开时查不到新包，生成事件到达补刷本行
	if (FlowState == ELDGameFlowState::Dead)
	{
		RefreshDeathCacheLine();
	}
}

void ULDGameFlowWidget::HandleDeathCacheExpired(ALDDeathCache* /*Cache*/,
	const TArray<FLDItemStack>& /*LostContents*/)
{
	// 死亡界面打开即暂停世界、遗物包过期定时器随之冻结，正常
	// 不会在界面打开期间过期；此处理只覆盖世界被其他系统解除
	// 暂停的边缘情况，过期即收起本行不留假提示
	if (FlowState == ELDGameFlowState::Dead)
	{
		RefreshDeathCacheLine();
	}
}

void ULDGameFlowWidget::BindSaveFinished()
{
	if (ULDSaveSubsystem* SaveSub = ULDSaveSubsystem::Get(this))
	{
		SaveSub->OnSaveFinished.AddUniqueDynamic(
			this, &ULDGameFlowWidget::HandleSaveFinished);
	}
}

bool ULDGameFlowWidget::IsSaveFeedbackStillPending()
{
	if (!bSaveFeedbackPending)
	{
		return false;
	}
	const ULDSaveSubsystem* SaveSub = ULDSaveSubsystem::Get(this);
	if (SaveSub && SaveSub->IsSaveInProgress())
	{
		return true; // 正在写或排队等补写，广播终会到
	}
	// 子系统已不在写、广播却没到：请求多半被后续自动存档的待补写
	// 覆盖（子系统只留一个 PendingSaveSlotName）。清登记放行重试，
	// 结果以槽位摘要（盘上真相）为准，不假报成功也不永久锁死按钮。
	bSaveFeedbackPending = false;
	PendingSaveSlotName.Reset();
	PendingSaveDisplayName.Reset();
	return false;
}

int32 ULDGameFlowWidget::RequestAutoSave()
{
	// 子系统异步写自动槽优先（不卡帧，结果走 OnSaveFinished）；
	// 先登记待反馈再发起，捕获失败的同步广播也能被 HandleSaveFinished
	// 接住并清登记，调用方据此判断反馈是否已处理。
	if (ULDSaveSubsystem* SaveSub = ULDSaveSubsystem::Get(this))
	{
		BindSaveFinished();
		bSaveFeedbackPending = true;
		PendingSaveSlotName = ULDSaveSubsystem::AutoSaveSlotName();
		PendingSaveDisplayName = TEXT("自动槽");
		SaveSub->SaveAutoAsync();
		return 1;
	}
	// 子系统不可用：GameMode 旧同步路径即时落盘/失败
	if (ALDGameMode* GameMode = Cast<ALDGameMode>(
			UGameplayStatics::GetGameMode(this)))
	{
		return GameMode->SaveGameNow() ? 2 : 0;
	}
	return 0;
}

void ULDGameFlowWidget::PlayClick()
{
	if (ULDAudioManager* Audio = ULDAudioManager::Get(this))
	{
		Audio->PlayUIClick();
	}
}

void ULDGameFlowWidget::PlayConfirm()
{
	if (ULDAudioManager* Audio = ULDAudioManager::Get(this))
	{
		Audio->PlayUIConfirm();
	}
}

void ULDGameFlowWidget::PlayError()
{
	if (ULDAudioManager* Audio = ULDAudioManager::Get(this))
	{
		Audio->PlayUIError();
	}
}

void ULDGameFlowWidget::HandleContinueClicked()
{
	if (!HasAnySave())
	{
		PlayError();
		if (LabelMainHint)
		{
			LabelMainHint->SetText(FText::FromString(
				TEXT("暂无存档，点「新游戏」开始。")));
		}
		return;
	}
	// 会话已在 BeginPlay 自动读入（或暂停回主菜单时仍在内存），
	// 继续游戏只解除暂停进游戏，不重新读盘。
	PlayConfirm();
	EnterGame();
}

void ULDGameFlowWidget::HandleNewGameClicked()
{
	if (HasAnySave() && !bNewGameConfirmShown)
	{
		// 有存档先二次确认防误删，确认框展开、主菜单不离开。
		PlayClick();
		bNewGameConfirmShown = true;
		ApplyStateVisibility();
		return;
	}
	StartNewGame();
}

void ULDGameFlowWidget::HandleConfirmNewGameClicked()
{
	StartNewGame();
}

void ULDGameFlowWidget::HandleCancelNewGameClicked()
{
	PlayClick();
	bNewGameConfirmShown = false;
	ApplyStateVisibility();
}

void ULDGameFlowWidget::StartNewGame()
{
	// 先确认关卡名拿得到再删档：拿不到就中止，绝不删了档却开不了局。
	const FString LevelName =
		UGameplayStatics::GetCurrentLevelName(this, /*bRemovePrefixString=*/true);
	if (LevelName.IsEmpty())
	{
		PlayError();
		if (LabelMainHint)
		{
			LabelMainHint->SetText(FText::FromString(
				TEXT("新游戏启动失败（关卡名为空），存档未动。")));
		}
		return;
	}
	// 只删自动槽与 0 号槽（继续游戏依据的两槽），1/2 号手动槽保留。
	// 删失败即中止并如实提示，不带着旧存档假装新开局。
	const FString SlotsToDelete[] = {
		ULDSaveSubsystem::AutoSaveSlotName(),
		FString(LDSettings::SaveSlotName),
	};
	for (const FString& Slot : SlotsToDelete)
	{
		if (UGameplayStatics::DoesSaveGameExist(Slot, LDSettings::SaveUserIndex)
			&& !UGameplayStatics::DeleteGameInSlot(Slot, LDSettings::SaveUserIndex))
		{
			PlayError();
			if (LabelMainHint)
			{
				LabelMainHint->SetText(FText::FromString(
					TEXT("删除旧存档失败，新游戏未启动。")));
			}
			return;
		}
	}
	PlayConfirm();
	// 路牌已解锁集合是全图共享静态量、跨关卡重开常驻：新游戏
	// 必须清掉，否则上一局解锁的路牌在新局直接可传（串档）。
	// 图鉴/血月是实例状态，随新 Pawn/新管理器重建，无需在此清。
	ALDFastTravelSign::ResetUnlockedState();
	// 遗物包是静态登记的会话状态：新游戏清掉，防上一局遗物
	// 串进新局（不广播过期、不标脏，删档后不触发自动存）。
	ALDDeathCache::ClearActiveCacheForLoadOrNewGame();
	// 携带动物（存档 v25）是主角实例状态、随重开关卡重建本
	// 会回空手，但显式清一次防串档：万一重开路径改成不重建
	// Pawn，上一局抱着的鸡/羊不能带进新局。用
	// RestoreCarriedSpecies(None) 中性清空（不广播抓捕/放生
	// 事件、不标脏，不会在删档后又触发自动存把旧状态写回）。
	if (APawn* Pawn = UGameplayStatics::GetPlayerPawn(this, 0))
	{
		if (ULDAnimalCaptureComponent* Capture =
			Pawn->FindComponentByClass<ULDAnimalCaptureComponent>())
		{
			Capture->RestoreCarriedSpecies(ELDLivestockSpecies::None);
		}
		// 伤势同理显式清一次（出血/骨折不带进新局）：
		// ResetForRespawn 内部抑制标脏与好转 Toast，删档后
		// 不会触发自动存把旧伤势写回。食物新鲜度是平行数组
		// 实例状态、随新 Pawn 重建回空，无清状态接口不编造。
		if (ULDWoundComponent* Wound =
			Pawn->FindComponentByClass<ULDWoundComponent>())
		{
			Wound->ResetForRespawn();
		}
	}
	bSkipMainMenuOnNextStartup = true;
	// 重开前先解除暂停/恢复输入，新关卡 HUD 消费跳过标记直接进游戏；
	// BeginPlay 无自动存档可读，走新开局路径（任务自动接取等既有逻辑）。
	EnterGame();
	UGameplayStatics::OpenLevel(this, FName(*LevelName));
}

void ULDGameFlowWidget::HandleResumeClicked()
{
	PlayClick();
	EnterGame();
}

void ULDGameFlowWidget::HandleSaveClicked()
{
	if (IsSaveFeedbackStillPending())
	{
		// 上一笔还在写：拒绝并发请求（子系统待补写只留一格，
		// 再发会把上一笔顶掉且两边都收不到反馈）
		PlayError();
		if (LabelPauseHint)
		{
			LabelPauseHint->SetText(FText::FromString(FString::Printf(
				TEXT("正在写入%s，请稍候。"), *PendingSaveDisplayName)));
		}
		return;
	}
	const int32 Result = RequestAutoSave();
	if (Result == 0)
	{
		PlayError();
		if (LabelPauseHint)
		{
			LabelPauseHint->SetText(FText::FromString(
				TEXT("存档失败（存档系统不可用）。")));
		}
		return;
	}
	if (!bSaveFeedbackPending)
	{
		// 同步路径已落盘，或异步捕获失败的广播已在调用内处理完
		// 反馈（失败音/提示已播）；同步成功才在此补确认反馈。
		if (Result == 2)
		{
			PlayConfirm();
			if (LabelPauseHint)
			{
				LabelPauseHint->SetText(FText::FromString(
					TEXT("已存档到自动槽。")));
			}
		}
		return;
	}
	// 异步写入中：只播点击音，确认/错误音等 OnSaveFinished 结果
	PlayClick();
	if (LabelPauseHint)
	{
		LabelPauseHint->SetText(FText::FromString(
			TEXT("正在写入自动槽…")));
	}
}

void ULDGameFlowWidget::HandleSaveSlot0Clicked() { HandleSaveSlotClicked(0); }
void ULDGameFlowWidget::HandleSaveSlot1Clicked() { HandleSaveSlotClicked(1); }
void ULDGameFlowWidget::HandleSaveSlot2Clicked() { HandleSaveSlotClicked(2); }

void ULDGameFlowWidget::HandleSaveSlotClicked(int32 SlotIndex)
{
	ULDSaveSubsystem* SaveSub = ULDSaveSubsystem::Get(this);
	if (!SaveSub)
	{
		// 手动槽只有子系统路径（旧同步路径只写自动槽），如实报失败
		PlayError();
		if (LabelPauseHint)
		{
			LabelPauseHint->SetText(FText::FromString(
				TEXT("手动存档失败（存档系统不可用）。")));
		}
		return;
	}
	if (IsSaveFeedbackStillPending())
	{
		PlayError();
		if (LabelPauseHint)
		{
			LabelPauseHint->SetText(FText::FromString(FString::Printf(
				TEXT("正在写入%s，请稍候。"), *PendingSaveDisplayName)));
		}
		return;
	}
	BindSaveFinished();
	bSaveFeedbackPending = true;
	PendingSaveSlotName = ULDSaveSubsystem::SlotNameForIndex(SlotIndex);
	PendingSaveDisplayName = FString::Printf(TEXT("手动槽 %d"), SlotIndex);
	SaveSub->SaveToSlotAsync(SlotIndex);
	if (!bSaveFeedbackPending)
	{
		return; // 捕获失败同步广播已处理反馈（错误音/提示）
	}
	PlayClick();
	if (LabelPauseHint)
	{
		LabelPauseHint->SetText(FText::FromString(FString::Printf(
			TEXT("正在写入%s…"), *PendingSaveDisplayName)));
	}
}

void ULDGameFlowWidget::HandleSaveFinished(FString SlotName, bool bSuccess)
{
	// 只认本控件登记的那笔；后台标脏自动存档/切后台存档的广播
	// 槽名对不上或无登记，直接忽略不误报。
	if (!bSaveFeedbackPending || SlotName != PendingSaveSlotName)
	{
		return;
	}
	const FString DisplayName = PendingSaveDisplayName;
	bSaveFeedbackPending = false;
	PendingSaveSlotName.Reset();
	PendingSaveDisplayName.Reset();

	// 槽位摘要以盘上结果刷新（成功显新档头，失败仍是旧档/空槽）
	RefreshManualSlotButtons();
	RefreshSaveSummary();

	if (FlowState == ELDGameFlowState::Hidden)
	{
		return; // 已进游戏：只更新摘要，不播音不打扰战斗
	}
	if (bSuccess)
	{
		PlayConfirm();
	}
	else
	{
		PlayError();
	}
	const FString Message = bSuccess
		? FString::Printf(TEXT("已存档到%s。"), *DisplayName)
		: FString::Printf(TEXT("存档到%s失败，进度未写入该槽。"),
			*DisplayName);
	if (FlowState == ELDGameFlowState::Paused && LabelPauseHint)
	{
		LabelPauseHint->SetText(FText::FromString(Message));
	}
	else if (FlowState == ELDGameFlowState::MainMenu && LabelMainHint)
	{
		LabelMainHint->SetText(FText::FromString(Message));
	}
}

void ULDGameFlowWidget::HandleBackToMainMenuClicked()
{
	// 回主菜单前自动存档（异步写自动槽），主菜单覆盖在暂停世界之上，
	// 不卸载关卡；之后点继续游戏即回到当前会话。写入未决时也照常
	// 回主菜单（结果广播到主菜单提示行），不重复发起第二笔。
	const bool bAlreadyPending = IsSaveFeedbackStillPending();
	const int32 Result = bAlreadyPending ? 1 : RequestAutoSave();
	// 同步失败广播已播错误音时不再叠点击音
	if (!(Result == 1 && !bSaveFeedbackPending))
	{
		PlayClick();
	}
	ShowMainMenu();
	if (LabelMainHint)
	{
		if (Result == 0)
		{
			LabelMainHint->SetText(FText::FromString(
				TEXT("自动存档失败（存档系统不可用），进度可能丢失。")));
		}
		else if (bSaveFeedbackPending)
		{
			LabelMainHint->SetText(FText::FromString(
				TEXT("正在自动存档…")));
		}
		else if (Result == 2)
		{
			LabelMainHint->SetText(FText::FromString(
				TEXT("已自动存档，可继续游戏或开始新游戏。")));
		}
		// Result==1 且登记已清 = 同步失败广播已处理，提示已在
		// HandleSaveFinished 写到暂停行；主菜单补一句失败说明
		else
		{
			LabelMainHint->SetText(FText::FromString(
				TEXT("自动存档失败，进度可能丢失。")));
		}
	}
}

void ULDGameFlowWidget::HandleRespawnClicked()
{
	ALDGameMode* GameMode = Cast<ALDGameMode>(
		UGameplayStatics::GetGameMode(this));
	APlayerController* PC = GetOwningPlayerController();
	if (!GameMode || !PC)
	{
		// 重生闭环不可用时留在死亡界面如实提示，不解除暂停把玩家
		// 放回尸体状态；GameMode 延迟重生计时器仍冻结待命。
		PlayError();
		if (LabelDeathHint)
		{
			LabelDeathHint->SetText(FText::FromString(
				TEXT("重生失败（游戏模式不可用），可尝试读取存档。")));
		}
		return;
	}
	PlayConfirm();
	// 先解除暂停/恢复输入再走既有营地重生闭环（传送+数值全满+
	// 清仇恨+落盘都在 RespawnAtCamp 内）；冻结的延迟重生计时器
	// 之后触发时玩家已存活，会被 RespawnPlayerAfterDeath 挡下。
	EnterGame();
	GameMode->RespawnAtCamp(PC);
}

void ULDGameFlowWidget::HandleLoadSaveClicked()
{
	if (!HasAnySave())
	{
		PlayError();
		if (LabelDeathHint)
		{
			LabelDeathHint->SetText(FText::FromString(
				TEXT("暂无存档可读，可在营地重生。")));
		}
		return;
	}
	PlayConfirm();
	// 先解除暂停再异步读自动槽；存档若是尸体，GameMode 的
	// OnLoadFinishedForRespawn 兜底会直接营地重生防软锁。
	EnterGame();
	if (ALDGameMode* GameMode = Cast<ALDGameMode>(
			UGameplayStatics::GetGameMode(this)))
	{
		GameMode->LoadGameNow();
	}
	else if (ULDSaveSubsystem* SaveSub = ULDSaveSubsystem::Get(this))
	{
		SaveSub->LoadAutoAsync();
	}
}

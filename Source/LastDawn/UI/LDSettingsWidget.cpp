#include "UI/LDSettingsWidget.h"
#include "Audio/LDAudioManager.h"
#include "LDSettings.h"
#include "Misc/ConfigCacheIni.h"
#include "Styling/SlateColor.h"
#include "UI/LDLookAreaWidget.h"
#include "UI/LDUICommon.h"
#include "Blueprint/WidgetTree.h"
#include "Engine/World.h"
#include "EngineUtils.h" // TObjectIterator（遍历现存 LookArea 实例）
#include "Components/Border.h"
#include "Components/Button.h"
#include "Components/CanvasPanel.h"
#include "Components/CanvasPanelSlot.h"
#include "Components/HorizontalBox.h"
#include "Components/HorizontalBoxSlot.h"
#include "Components/SizeBox.h"
#include "Components/Slider.h"
#include "Components/TextBlock.h"
#include "Components/VerticalBox.h"
#include "Components/VerticalBoxSlot.h"

namespace
{
// 档位按钮文字：如实写清该档实际数值（与 LDQualitySettings 基线同步，
// 改基线须同步改这里）。默认档与极致档分清，不混报。
FString TierButtonText(ELDQualityTier Tier, bool bCurrent)
{
	FString Text;
	switch (Tier)
	{
	case ELDQualityTier::Smooth:
		Text = TEXT("流畅\n动态分辨率约 1386×640~1600×720 · 阴影 1024 · 关体积雾\n60 帧优先，凉快省电");
		break;
	case ELDQualityTier::Extreme:
		Text = TEXT("极致（手动）\n原生 2772×1280 · 主角/武器贴图 4K · 阴影 4096 · Lumen 实验\n接受掉帧发烫");
		break;
	case ELDQualityTier::Balanced:
	default:
		Text = TEXT("均衡（默认）\n动态分辨率约 1920×864~2218×1024 · 近景贴图 2K · 阴影 2048\n烘焙光 + 体积雾，目标 60 帧不烫");
		break;
	}
	if (bCurrent)
	{
		Text += TEXT("\n● 当前档位");
	}
	return Text;
}

// 难度按钮文字：如实写主要倍率（与 LDDifficultySettings 数值表
// 同步，改数值须同步改这里）。一行三钮并排，文案保持短。
FString DifficultyButtonText(ELDDifficulty Difficulty, bool bCurrent)
{
	FString Text;
	switch (Difficulty)
	{
	case ELDDifficulty::Story:
		Text = TEXT("剧情\n伤害×0.6 · 消耗×0.6\n产量×1.5");
		break;
	case ELDDifficulty::Apocalypse:
		Text = TEXT("末世\n伤害×1.5 · 消耗×1.4\n产量×0.75");
		break;
	case ELDDifficulty::Standard:
	default:
		Text = TEXT("标准（默认）\n全部 ×1.0");
		break;
	}
	if (bCurrent)
	{
		Text += TEXT("\n● 当前难度");
	}
	return Text;
}

// 操作设置持久化键（与画质档/音量同文件 GameUserSettings.ini、
// 同 [LastDawn] 节，见 LDSettings::QualityConfigSection）。
const TCHAR* LookSensitivityFactorKey = TEXT("TouchLookSensitivityFactor");
const TCHAR* CameraShakeEnabledKey = TEXT("CameraShakeEnabled");
// 灵敏度基线：与 ULDLookAreaWidget / ULDTouchHUDWidget 的
// LookSensitivity 默认值 0.045 同步（改基线须三处同步）；面板存的是
// 倍率，玩家手感不随基线微调漂移。倍率范围 0.5~2.0、默认 1.0。
constexpr float BaseLookSensitivity = 0.045f;
constexpr float MinLookSensitivityFactor = 0.5f;
constexpr float MaxLookSensitivityFactor = 2.0f;

// 把倍率落到现存 LookArea 实例（它在 HUD Canvas 内、非顶层控件，
// 不能只查视口顶层，故 TObjectIterator 遍历并按世界过滤；只在
// 打开面板/拖动/进游戏等事件点调用，不进 Tick）。无实例静默
// 返回，打开面板时会再落一次。
void ApplyLookSensitivityFactor(const UObject* WorldContext, float Factor)
{
	UWorld* World = WorldContext ? WorldContext->GetWorld() : nullptr;
	if (!World)
	{
		return;
	}
	const float Sensitivity = BaseLookSensitivity
		* FMath::Clamp(Factor, MinLookSensitivityFactor,
			MaxLookSensitivityFactor);
	for (TObjectIterator<ULDLookAreaWidget> It; It; ++It)
	{
		if (It->GetWorld() == World
			&& !It->HasAnyFlags(RF_ClassDefaultObject))
		{
			It->LookSensitivity = Sensitivity;
		}
	}
}

UTextBlock* MakePanelText(UWidgetTree* Tree, const FString& Text, const FLinearColor& Color)
{
	UTextBlock* Label = Tree->ConstructWidget<UTextBlock>(UTextBlock::StaticClass());
	Label->SetText(FText::FromString(Text));
	Label->SetJustification(ETextJustify::Center);
	Label->SetColorAndOpacity(FSlateColor(Color));
	Label->SetVisibility(ESlateVisibility::HitTestInvisible);
	return Label;
}
} // namespace

void ULDSettingsWidget::NativeConstruct()
{
	Super::NativeConstruct();
	BuildFallbackIfNeeded();
	if (BtnSmooth)   BtnSmooth->OnClicked.AddUniqueDynamic(this, &ULDSettingsWidget::HandleSmoothClicked);
	if (BtnBalanced) BtnBalanced->OnClicked.AddUniqueDynamic(this, &ULDSettingsWidget::HandleBalancedClicked);
	if (BtnExtreme)  BtnExtreme->OnClicked.AddUniqueDynamic(this, &ULDSettingsWidget::HandleExtremeClicked);
	if (BtnClose)    BtnClose->OnClicked.AddUniqueDynamic(this, &ULDSettingsWidget::HandleCloseClicked);
	// 音量滑杆：拖动中只改内存（bPersist=false），松手写盘一次
	if (SliderMasterVolume)
	{
		SliderMasterVolume->OnValueChanged.AddUniqueDynamic(this, &ULDSettingsWidget::HandleMasterVolumeChanged);
		SliderMasterVolume->OnMouseCaptureEnd.AddUniqueDynamic(this, &ULDSettingsWidget::HandleVolumeCaptureEnd);
	}
	if (SliderAmbientVolume)
	{
		SliderAmbientVolume->OnValueChanged.AddUniqueDynamic(this, &ULDSettingsWidget::HandleAmbientVolumeChanged);
		SliderAmbientVolume->OnMouseCaptureEnd.AddUniqueDynamic(this, &ULDSettingsWidget::HandleVolumeCaptureEnd);
	}
	if (SliderSFXVolume)
	{
		SliderSFXVolume->OnValueChanged.AddUniqueDynamic(this, &ULDSettingsWidget::HandleSFXVolumeChanged);
		SliderSFXVolume->OnMouseCaptureEnd.AddUniqueDynamic(this, &ULDSettingsWidget::HandleVolumeCaptureEnd);
	}
	// 操作设置：构造时读持久化值进成员（之后以成员为准，见头文件）
	LookSensitivityFactor = GetPersistedLookSensitivityFactor();
	bCameraShakeEnabled = IsCameraShakeEnabled();
	if (SliderLookSensitivity)
	{
		SliderLookSensitivity->OnValueChanged.AddUniqueDynamic(this, &ULDSettingsWidget::HandleLookSensitivityChanged);
		SliderLookSensitivity->OnMouseCaptureEnd.AddUniqueDynamic(this, &ULDSettingsWidget::HandleLookSensitivityCaptureEnd);
	}
	if (BtnCameraShake)
	{
		BtnCameraShake->OnClicked.AddUniqueDynamic(this, &ULDSettingsWidget::HandleCameraShakeClicked);
	}
	if (BtnReplayTutorial)
	{
		BtnReplayTutorial->OnClicked.AddUniqueDynamic(this, &ULDSettingsWidget::HandleReplayTutorialClicked);
	}
	if (BtnDifficultyStory)      BtnDifficultyStory->OnClicked.AddUniqueDynamic(this, &ULDSettingsWidget::HandleDifficultyStoryClicked);
	if (BtnDifficultyStandard)   BtnDifficultyStandard->OnClicked.AddUniqueDynamic(this, &ULDSettingsWidget::HandleDifficultyStandardClicked);
	if (BtnDifficultyApocalypse) BtnDifficultyApocalypse->OnClicked.AddUniqueDynamic(this, &ULDSettingsWidget::HandleDifficultyApocalypseClicked);
	RefreshTierHighlight(); // 内含音量/操作设置刷新，滑杆落到当前值
}

void ULDSettingsWidget::BuildFallbackIfNeeded()
{
	if (PanelBorder && ContentBox && BtnSmooth && BtnBalanced && BtnExtreme && BtnClose
		&& SliderMasterVolume && SliderAmbientVolume && SliderSFXVolume) return;
	if (!WidgetTree) return;

	// C++ 兜底布局：居中面板（尺寸由 HUD 按画布锚点给，见 LDTouchHUDWidget），
	// 炭黑半透明底 + 纸黄字，配色沿 LDUIColors 末世低饱和。
	UCanvasPanel* Root = WidgetTree->ConstructWidget<UCanvasPanel>(UCanvasPanel::StaticClass(), TEXT("SettingsRoot"));
	WidgetTree->RootWidget = Root;

	PanelBorder = WidgetTree->ConstructWidget<UBorder>(UBorder::StaticClass(), TEXT("PanelBorder"));
	PanelBorder->SetBrushColor(LDUIColors::PanelDarkStrong);
	PanelBorder->SetPadding(FMargin(24.f));
	ContentBox = WidgetTree->ConstructWidget<UVerticalBox>(UVerticalBox::StaticClass(), TEXT("ContentBox"));
	PanelBorder->SetContent(ContentBox);
	if (UCanvasPanelSlot* S = Root->AddChildToCanvas(PanelBorder))
	{
		S->SetAnchors(FAnchors(0.f, 0.f, 1.f, 1.f));
		S->SetOffsets(FMargin(0.f));
	}

	auto AddRow = [this](UWidget* Row, float TopPad)
	{
		if (UVerticalBoxSlot* S = ContentBox->AddChildToVerticalBox(Row))
		{
			S->SetSize(FSlateChildSize(ESlateSizeRule::Fill));
			S->SetPadding(FMargin(0.f, TopPad, 0.f, 0.f));
		}
	};

	AddRow(MakePanelText(WidgetTree, TEXT("设置 · 画质"), LDUIColors::PaperText), 0.f);

	BtnSmooth = MakeTierButton(TEXT("BtnSmooth"), ELDQualityTier::Smooth, LabelSmooth);
	BtnBalanced = MakeTierButton(TEXT("BtnBalanced"), ELDQualityTier::Balanced, LabelBalanced);
	BtnExtreme = MakeTierButton(TEXT("BtnExtreme"), ELDQualityTier::Extreme, LabelExtreme);
	AddRow(BtnSmooth.Get(), 12.f);
	AddRow(BtnBalanced.Get(), 8.f);
	AddRow(BtnExtreme.Get(), 8.f);

	// 音量三滑杆（主/环境/音效，与 ULDAudioManager 分组一一对应）
	AddRow(MakePanelText(WidgetTree, TEXT("设置 · 音量"), LDUIColors::PaperText), 14.f);
	AddRow(MakeVolumeRow(TEXT("SliderMasterVolume"), TEXT("主音量"),
		SliderMasterVolume, LabelMasterVolume), 6.f);
	AddRow(MakeVolumeRow(TEXT("SliderAmbientVolume"), TEXT("环境"),
		SliderAmbientVolume, LabelAmbientVolume), 4.f);
	AddRow(MakeVolumeRow(TEXT("SliderSFXVolume"), TEXT("音效"),
		SliderSFXVolume, LabelSFXVolume), 4.f);

	// 操作设置一行：视角灵敏度滑杆（占满）+ 画面震动开关（定宽）。
	// 面板尺寸由 HUD 固定 1100×760，只加一行防档位按钮被挤扁；
	// 震动表现已接入（Combat/LDCameraShake 读 IsCameraShakeEnabled）。
	{
		UHorizontalBox* ControlRow = WidgetTree->ConstructWidget<UHorizontalBox>(
			UHorizontalBox::StaticClass(), TEXT("ControlRow"));
		if (UHorizontalBoxSlot* S = ControlRow->AddChildToHorizontalBox(
			MakeVolumeRow(TEXT("SliderLookSensitivity"), TEXT("视角灵敏度"),
				SliderLookSensitivity, LabelLookSensitivity,
				MinLookSensitivityFactor, MaxLookSensitivityFactor, 0.05f)))
		{
			S->SetSize(FSlateChildSize(ESlateSizeRule::Fill));
			S->SetVerticalAlignment(VAlign_Center);
		}
		BtnCameraShake = WidgetTree->ConstructWidget<UButton>(
			UButton::StaticClass(), TEXT("BtnCameraShake"));
		BtnCameraShake->SetBackgroundColor(LDUIColors::ButtonNormal);
		LabelCameraShake = MakePanelText(WidgetTree, TEXT("画面震动：开"),
			LDUIColors::PaperText);
		BtnCameraShake->SetContent(LabelCameraShake);
		USizeBox* ShakeBox = WidgetTree->ConstructWidget<USizeBox>(
			USizeBox::StaticClass());
		ShakeBox->SetWidthOverride(280.f);
		ShakeBox->SetHeightOverride(64.f); // 触屏目标高度
		ShakeBox->SetContent(BtnCameraShake);
		if (UHorizontalBoxSlot* S = ControlRow->AddChildToHorizontalBox(ShakeBox))
		{
			S->SetSize(FSlateChildSize(ESlateSizeRule::Automatic));
			S->SetVerticalAlignment(VAlign_Center);
			S->SetPadding(FMargin(20.f, 0.f, 0.f, 0.f));
		}
		AddRow(ControlRow, 10.f);
	}

	// 难度一行：左标签 + 剧情/标准/末世三钮并排各占一份。
	// 面板 1100×760 固定，只加一行（与操作设置行同高口径），
	// 档位/音量/灵敏度行不被挤扁；切换即时生效+持久化。
	{
		UHorizontalBox* DifficultyRow = WidgetTree->ConstructWidget<UHorizontalBox>(
			UHorizontalBox::StaticClass(), TEXT("DifficultyRow"));
		if (UHorizontalBoxSlot* S = DifficultyRow->AddChildToHorizontalBox(
			MakePanelText(WidgetTree, TEXT("难度"), LDUIColors::PaperText)))
		{
			S->SetSize(FSlateChildSize(ESlateSizeRule::Automatic));
			S->SetVerticalAlignment(VAlign_Center);
			S->SetPadding(FMargin(0.f, 0.f, 16.f, 0.f));
		}
		BtnDifficultyStory = MakeDifficultyButton(
			TEXT("BtnDifficultyStory"), ELDDifficulty::Story, LabelDifficultyStory);
		BtnDifficultyStandard = MakeDifficultyButton(
			TEXT("BtnDifficultyStandard"), ELDDifficulty::Standard, LabelDifficultyStandard);
		BtnDifficultyApocalypse = MakeDifficultyButton(
			TEXT("BtnDifficultyApocalypse"), ELDDifficulty::Apocalypse, LabelDifficultyApocalypse);
		UButton* DifficultyButtons[] = {
			BtnDifficultyStory.Get(), BtnDifficultyStandard.Get(),
			BtnDifficultyApocalypse.Get() };
		for (int32 Index = 0; Index < 3; ++Index)
		{
			if (UHorizontalBoxSlot* S = DifficultyRow->AddChildToHorizontalBox(
				DifficultyButtons[Index]))
			{
				S->SetSize(FSlateChildSize(ESlateSizeRule::Fill));
				S->SetVerticalAlignment(VAlign_Center);
				if (Index > 0)
				{
					S->SetPadding(FMargin(8.f, 0.f, 0.f, 0.f));
				}
			}
		}
		AddRow(DifficultyRow, 10.f);
	}

	// 静默口径说明：不弹窗、不提供锁帧提示开关（用户定版）。
	AddRow(MakePanelText(WidgetTree,
		TEXT("过热时系统会静默下调分辨率/阴影保帧，不弹窗打扰；凉下来自动恢复当前档。"),
		LDUIColors::MutedText), 10.f);

	// 底部行：「重看新手引导」与「关闭」并排各占半宽，不新增行高
	// （面板 1100×760 固定，档位/音量/灵敏度行不被挤扁）。
	UHorizontalBox* BottomRow = WidgetTree->ConstructWidget<UHorizontalBox>(
		UHorizontalBox::StaticClass(), TEXT("BottomRow"));
	BtnReplayTutorial = WidgetTree->ConstructWidget<UButton>(
		UButton::StaticClass(), TEXT("BtnReplayTutorial"));
	BtnReplayTutorial->SetBackgroundColor(LDUIColors::ButtonNormal);
	BtnReplayTutorial->SetContent(MakePanelText(WidgetTree,
		TEXT("重看新手引导"), LDUIColors::PaperText));
	if (UHorizontalBoxSlot* S = BottomRow->AddChildToHorizontalBox(
		BtnReplayTutorial.Get()))
	{
		S->SetSize(FSlateChildSize(ESlateSizeRule::Fill));
	}
	BtnClose = WidgetTree->ConstructWidget<UButton>(UButton::StaticClass(), TEXT("BtnClose"));
	BtnClose->SetBackgroundColor(LDUIColors::ButtonNormal);
	BtnClose->SetContent(MakePanelText(WidgetTree, TEXT("关闭"), LDUIColors::PaperText));
	if (UHorizontalBoxSlot* S = BottomRow->AddChildToHorizontalBox(BtnClose.Get()))
	{
		S->SetSize(FSlateChildSize(ESlateSizeRule::Fill));
		S->SetPadding(FMargin(12.f, 0.f, 0.f, 0.f));
	}
	AddRow(BottomRow, 12.f);
}

UButton* ULDSettingsWidget::MakeTierButton(const FName& Name, ELDQualityTier Tier, TObjectPtr<UTextBlock>& OutLabel)
{
	UButton* Btn = WidgetTree->ConstructWidget<UButton>(UButton::StaticClass(), Name);
	Btn->SetBackgroundColor(LDUIColors::ButtonNormal);
	OutLabel = MakePanelText(WidgetTree, TierButtonText(Tier, false), LDUIColors::PaperText);
	Btn->SetContent(OutLabel);
	return Btn;
}

ELDQualityTier ULDSettingsWidget::GetSelectedTier() const
{
	return ULDQualitySettings::GetCurrentTier();
}

void ULDSettingsWidget::RefreshTierHighlight()
{
	const ELDQualityTier Current = ULDQualitySettings::GetCurrentTier();
	struct FTierRow { UButton* Button; UTextBlock* Label; ELDQualityTier Tier; };
	const FTierRow Rows[] = {
		{ BtnSmooth, LabelSmooth, ELDQualityTier::Smooth },
		{ BtnBalanced, LabelBalanced, ELDQualityTier::Balanced },
		{ BtnExtreme, LabelExtreme, ELDQualityTier::Extreme },
	};
	for (const FTierRow& Row : Rows)
	{
		const bool bCurrent = (Row.Tier == Current);
		if (Row.Button)
		{
			// 当前档锈橙高亮（低饱和），其余常规底色。
			Row.Button->SetBackgroundColor(bCurrent ? LDUIColors::ButtonPressed
													: LDUIColors::ButtonNormal);
		}
		if (Row.Label)
		{
			Row.Label->SetText(FText::FromString(TierButtonText(Row.Tier, bCurrent)));
			Row.Label->SetColorAndOpacity(FSlateColor(
				bCurrent ? LDUIColors::PaperText : LDUIColors::MutedText));
		}
	}
	// HUD 打开面板只调本函数：顺带把音量滑杆刷到当前值（音量可能被
	// 其他入口改过），免改 HUD 接线。
	RefreshVolumeSliders();
	RefreshControlSettings();
	RefreshDifficultyHighlight();
}

void ULDSettingsWidget::SelectTier(ELDQualityTier Tier)
{
	if (Tier == ULDQualitySettings::GetCurrentTier())
	{
		// 点已选中的当前档：状态没变、重复应用无意义，播错误音
		// 而非确认音，避免玩家以为刚切换成功；高亮照常刷新。
		if (ULDAudioManager* Audio = ULDAudioManager::Get(this))
		{
			Audio->PlayUIError();
		}
		RefreshTierHighlight();
		return;
	}
	// 档位选择是确认类操作：播确认音（非普通点击音）。本函数只由
	// 三个档位按钮的点击处理调用，程序刷新高亮不经此路、不会误播。
	if (ULDAudioManager* Audio = ULDAudioManager::Get(this))
	{
		Audio->PlayUIConfirm();
	}
	// 手动切档：应用 + 持久化到 GameUserSettings.ini，重启保留；
	// 切档保留当前热降级步数（ULDQualitySettings 内部处理）。
	ULDQualitySettings::ApplyTierAndPersist(Tier);
	RefreshTierHighlight();
}

void ULDSettingsWidget::HandleSmoothClicked()   { SelectTier(ELDQualityTier::Smooth); }
void ULDSettingsWidget::HandleBalancedClicked() { SelectTier(ELDQualityTier::Balanced); }
void ULDSettingsWidget::HandleExtremeClicked()  { SelectTier(ELDQualityTier::Extreme); }

UButton* ULDSettingsWidget::MakeDifficultyButton(const FName& Name,
	ELDDifficulty Difficulty, TObjectPtr<UTextBlock>& OutLabel)
{
	UButton* Btn = WidgetTree->ConstructWidget<UButton>(UButton::StaticClass(), Name);
	Btn->SetBackgroundColor(LDUIColors::ButtonNormal);
	OutLabel = MakePanelText(WidgetTree,
		DifficultyButtonText(Difficulty, false), LDUIColors::PaperText);
	Btn->SetContent(OutLabel);
	return Btn;
}

void ULDSettingsWidget::RefreshDifficultyHighlight()
{
	const ELDDifficulty Current = ULDDifficultySettings::GetDifficulty();
	struct FRow { UButton* Button; UTextBlock* Label; ELDDifficulty Difficulty; };
	const FRow Rows[] = {
		{ BtnDifficultyStory, LabelDifficultyStory, ELDDifficulty::Story },
		{ BtnDifficultyStandard, LabelDifficultyStandard, ELDDifficulty::Standard },
		{ BtnDifficultyApocalypse, LabelDifficultyApocalypse, ELDDifficulty::Apocalypse },
	};
	for (const FRow& Row : Rows)
	{
		const bool bCurrent = (Row.Difficulty == Current);
		if (Row.Button)
		{
			// 当前难度锈橙高亮（与当前画质档同口径），其余常规底色。
			Row.Button->SetBackgroundColor(bCurrent ? LDUIColors::ButtonPressed
												: LDUIColors::ButtonNormal);
		}
		if (Row.Label)
		{
			Row.Label->SetText(FText::FromString(
				DifficultyButtonText(Row.Difficulty, bCurrent)));
			Row.Label->SetColorAndOpacity(FSlateColor(
				bCurrent ? LDUIColors::PaperText : LDUIColors::MutedText));
		}
	}
}

void ULDSettingsWidget::SelectDifficulty(ELDDifficulty Difficulty)
{
	if (Difficulty == ULDDifficultySettings::GetDifficulty())
	{
		// 点已选中的当前难度：与点当前画质档同口径，播错误音
		// 而非确认音，避免玩家以为刚切换成功；高亮照常刷新。
		if (ULDAudioManager* Audio = ULDAudioManager::Get(this))
		{
			Audio->PlayUIError();
		}
		RefreshDifficultyHighlight();
		return;
	}
	if (ULDAudioManager* Audio = ULDAudioManager::Get(this))
	{
		Audio->PlayUIConfirm(); // 确认类操作，非普通点击音
	}
	// 切换即时生效（内存缓存同步更新，注入点下一次结算按新档）
	// + 持久化到 GameUserSettings.ini，重启保留；不进游戏存档。
	ULDDifficultySettings::SetDifficultyAndPersist(Difficulty);
	RefreshDifficultyHighlight();
}

void ULDSettingsWidget::HandleDifficultyStoryClicked()      { SelectDifficulty(ELDDifficulty::Story); }
void ULDSettingsWidget::HandleDifficultyStandardClicked()   { SelectDifficulty(ELDDifficulty::Standard); }
void ULDSettingsWidget::HandleDifficultyApocalypseClicked() { SelectDifficulty(ELDDifficulty::Apocalypse); }

void ULDSettingsWidget::HandleCloseClicked()
{
	// 关闭前落盘音量（兜底：拖动后未经捕获结束就关面板也不丢设置；
	// 值没变时 SaveVolumes 不写盘）；关闭是普通点击、播点击音。
	if (ULDAudioManager* Audio = ULDAudioManager::Get(this))
	{
		Audio->PlayUIClick();
		Audio->SaveVolumes();
	}
	SaveControlSettings(); // 灵敏度拖动后未经捕获结束就关面板也不丢
	// 只广播，显隐由持有者（HUD）控制，关闭后恢复战斗区常驻按钮。
	OnClosed.Broadcast();
}

void ULDSettingsWidget::HandleReplayTutorialClicked()
{
	// 关面板前同关闭钮口径落盘未存设置（拖动后未经捕获结束也不丢）。
	if (ULDAudioManager* Audio = ULDAudioManager::Get(this))
	{
		Audio->PlayUIConfirm(); // 确认类操作，非普通点击音
		Audio->SaveVolumes();
	}
	SaveControlSettings();
	// 先广播重跑请求（HUD 转发 TutorialHint->RestartTutorial()：
	// 清持久化标记、从第一步重跑），再广播关闭让引导条露出；
	// 两广播顺序固定，HUD 侧无需再关面板。无监听方（独立 WBP
	// 预览）时只关面板，不假报引导已重跑。
	OnReplayTutorialRequested.Broadcast();
	OnClosed.Broadcast();
}

// ---------------------------------------------------------------------------
// 音量滑杆
// ---------------------------------------------------------------------------

UWidget* ULDSettingsWidget::MakeVolumeRow(const FName& SliderName, const TCHAR* Title,
	TObjectPtr<USlider>& OutSlider, TObjectPtr<UTextBlock>& OutLabel,
	float MinValue, float MaxValue, float StepSize)
{
	UHorizontalBox* Row = WidgetTree->ConstructWidget<UHorizontalBox>(
		UHorizontalBox::StaticClass());
	// 名称列定宽，滑杆占满剩余，百分比定宽（数字变化不抖布局）
	if (UHorizontalBoxSlot* S = Row->AddChildToHorizontalBox(
		MakePanelText(WidgetTree, Title, LDUIColors::PaperText)))
	{
		S->SetSize(FSlateChildSize(ESlateSizeRule::Automatic));
		S->SetVerticalAlignment(VAlign_Center);
		S->SetPadding(FMargin(0.f, 0.f, 16.f, 0.f));
	}
	OutSlider = WidgetTree->ConstructWidget<USlider>(USlider::StaticClass(), SliderName);
	OutSlider->SetMinValue(MinValue);
	OutSlider->SetMaxValue(MaxValue);
	OutSlider->SetStepSize(StepSize);
	OutSlider->SetValue(1.f); // 占位（音量/灵敏度量程内），构造末尾刷新
	// 触屏目标高度：滑杆本体细，套 SizeBox 给足可拖高度（横屏手指口径）
	USizeBox* SliderBox = WidgetTree->ConstructWidget<USizeBox>(USizeBox::StaticClass());
	SliderBox->SetHeightOverride(56.f);
	SliderBox->SetContent(OutSlider);
	if (UHorizontalBoxSlot* S = Row->AddChildToHorizontalBox(SliderBox))
	{
		S->SetSize(FSlateChildSize(ESlateSizeRule::Fill));
		S->SetVerticalAlignment(VAlign_Center);
	}
	OutLabel = MakePanelText(WidgetTree, TEXT("100%"), LDUIColors::MutedText);
	USizeBox* LabelBox = WidgetTree->ConstructWidget<USizeBox>(USizeBox::StaticClass());
	LabelBox->SetWidthOverride(90.f);
	LabelBox->SetContent(OutLabel);
	if (UHorizontalBoxSlot* S = Row->AddChildToHorizontalBox(LabelBox))
	{
		S->SetSize(FSlateChildSize(ESlateSizeRule::Automatic));
		S->SetVerticalAlignment(VAlign_Center);
		S->SetPadding(FMargin(16.f, 0.f, 0.f, 0.f));
	}
	return Row;
}

void ULDSettingsWidget::RefreshVolumeSliders()
{
	ULDAudioManager* Audio = ULDAudioManager::Get(this);
	if (!Audio)
	{
		return; // 管理器不可用时滑杆保持原样，不假报数值
	}
	bRefreshingVolumeSliders = true;
	const float Master = Audio->GetGroupVolume(ELDAudioVolumeGroup::Master);
	const float Ambient = Audio->GetGroupVolume(ELDAudioVolumeGroup::Ambient);
	const float SFX = Audio->GetGroupVolume(ELDAudioVolumeGroup::SFX);
	if (SliderMasterVolume)  SliderMasterVolume->SetValue(Master);
	if (SliderAmbientVolume) SliderAmbientVolume->SetValue(Ambient);
	if (SliderSFXVolume)     SliderSFXVolume->SetValue(SFX);
	UpdateVolumeLabel(0, Master);
	UpdateVolumeLabel(1, Ambient);
	UpdateVolumeLabel(2, SFX);
	bRefreshingVolumeSliders = false;
}

void ULDSettingsWidget::UpdateVolumeLabel(int32 GroupIndex, float Value)
{
	UTextBlock* Label = GroupIndex == 0 ? LabelMasterVolume.Get()
		: GroupIndex == 1 ? LabelAmbientVolume.Get() : LabelSFXVolume.Get();
	if (Label)
	{
		Label->SetText(FText::FromString(FString::Printf(TEXT("%d%%"),
			FMath::RoundToInt(FMath::Clamp(Value, 0.f, 1.f) * 100.f))));
	}
}

void ULDSettingsWidget::ApplyVolumeFromSlider(int32 GroupIndex, float Value)
{
	if (bRefreshingVolumeSliders)
	{
		return; // 程序刷新触发的回调不回写
	}
	const ELDAudioVolumeGroup Group = GroupIndex == 0 ? ELDAudioVolumeGroup::Master
		: GroupIndex == 1 ? ELDAudioVolumeGroup::Ambient : ELDAudioVolumeGroup::SFX;
	if (ULDAudioManager* Audio = ULDAudioManager::Get(this))
	{
		// 拖动中只改内存即时生效（含正在播的循环），松手/关面板才写盘
		Audio->SetGroupVolume(Group, Value, /*bPersist=*/false);
	}
	UpdateVolumeLabel(GroupIndex, Value);
}

void ULDSettingsWidget::HandleMasterVolumeChanged(float Value)  { ApplyVolumeFromSlider(0, Value); }
void ULDSettingsWidget::HandleAmbientVolumeChanged(float Value) { ApplyVolumeFromSlider(1, Value); }
void ULDSettingsWidget::HandleSFXVolumeChanged(float Value)     { ApplyVolumeFromSlider(2, Value); }

void ULDSettingsWidget::HandleVolumeCaptureEnd()
{
	// 松手写盘一次（拖动全程不写闪存）；值没变时管理器不写
	if (ULDAudioManager* Audio = ULDAudioManager::Get(this))
	{
		Audio->SaveVolumes();
	}
}

// ---------------------------------------------------------------------------
// 操作设置（视角灵敏度 / 画面震动开关）
// ---------------------------------------------------------------------------

float ULDSettingsWidget::GetPersistedLookSensitivityFactor()
{
	float Value = 1.f;
	if (GConfig && GConfig->GetFloat(LDSettings::QualityConfigSection,
		LookSensitivityFactorKey, Value, GGameUserSettingsIni))
	{
		return FMath::Clamp(Value, MinLookSensitivityFactor,
			MaxLookSensitivityFactor);
	}
	return 1.f;
}

bool ULDSettingsWidget::IsCameraShakeEnabled()
{
	bool bValue = true;
	if (GConfig && GConfig->GetBool(LDSettings::QualityConfigSection,
		CameraShakeEnabledKey, bValue, GGameUserSettingsIni))
	{
		return bValue;
	}
	return true;
}

void ULDSettingsWidget::ApplyPersistedLookSensitivity(const UObject* WorldContext)
{
	ApplyLookSensitivityFactor(WorldContext,
		GetPersistedLookSensitivityFactor());
}

void ULDSettingsWidget::RefreshControlSettings()
{
	bRefreshingControlSettings = true;
	if (SliderLookSensitivity)
	{
		SliderLookSensitivity->SetValue(LookSensitivityFactor);
	}
	UpdateSensitivityLabel();
	UpdateCameraShakeButton();
	bRefreshingControlSettings = false;
	// 打开面板即重申：LookArea 可能在面板懒创建后被 HUD 重置过基线，
	// 以成员（拖动未落盘值优先）为准落一次，保证所见即所用。
	ApplyLookSensitivityFactor(this, LookSensitivityFactor);
}

void ULDSettingsWidget::UpdateSensitivityLabel()
{
	if (LabelLookSensitivity)
	{
		LabelLookSensitivity->SetText(FText::FromString(FString::Printf(
			TEXT("%d%%"), FMath::RoundToInt(LookSensitivityFactor * 100.f))));
	}
}

void ULDSettingsWidget::UpdateCameraShakeButton()
{
	if (BtnCameraShake)
	{
		// 开 = 锈橙高亮（与当前档同口径），关 = 常规底色
		BtnCameraShake->SetBackgroundColor(bCameraShakeEnabled
			? LDUIColors::ButtonPressed : LDUIColors::ButtonNormal);
	}
	if (LabelCameraShake)
	{
		// 震屏已接入（受伤/开火触发）：文字只报开关状态本身
		LabelCameraShake->SetText(FText::FromString(bCameraShakeEnabled
			? TEXT("画面震动：开")
			: TEXT("画面震动：关")));
	}
}

void ULDSettingsWidget::HandleLookSensitivityChanged(float Value)
{
	if (bRefreshingControlSettings)
	{
		return; // 程序刷新触发的回调不回写
	}
	// 拖动中只改内存 + 实时落 LookArea（关面板进游戏立刻是新灵敏度），
	// 写盘等松手/关面板，不高频写闪存（与音量滑杆同口径）
	LookSensitivityFactor = FMath::Clamp(Value,
		MinLookSensitivityFactor, MaxLookSensitivityFactor);
	UpdateSensitivityLabel();
	ApplyLookSensitivityFactor(this, LookSensitivityFactor);
}

void ULDSettingsWidget::HandleLookSensitivityCaptureEnd()
{
	SaveControlSettings();
}

void ULDSettingsWidget::HandleCameraShakeClicked()
{
	bCameraShakeEnabled = !bCameraShakeEnabled;
	UpdateCameraShakeButton();
	// 开关是离散操作：立即落盘一次（面板开着被杀进程也不丢选择）；
	// 震屏触发每次读 IsCameraShakeEnabled()，切换后下一次受伤/开火
	// 即按新值生效（已在播的震屏最长 0.35s 自行结束，不另做打断）。
	if (ULDAudioManager* Audio = ULDAudioManager::Get(this))
	{
		Audio->PlayUIClick();
	}
	SaveControlSettings();
}

void ULDSettingsWidget::SaveControlSettings()
{
	if (!GConfig)
	{
		return;
	}
	// 值没变不写盘（松手/关面板重复调用不磨损闪存，与 SaveVolumes 同口径）
	bool bChanged = false;
	float ExistingFactor = -1.f;
	if (!GConfig->GetFloat(LDSettings::QualityConfigSection,
			LookSensitivityFactorKey, ExistingFactor, GGameUserSettingsIni)
		|| !FMath::IsNearlyEqual(ExistingFactor, LookSensitivityFactor))
	{
		GConfig->SetFloat(LDSettings::QualityConfigSection,
			LookSensitivityFactorKey, LookSensitivityFactor,
			GGameUserSettingsIni);
		bChanged = true;
	}
	bool bExistingShake = false;
	if (!GConfig->GetBool(LDSettings::QualityConfigSection,
			CameraShakeEnabledKey, bExistingShake, GGameUserSettingsIni)
		|| bExistingShake != bCameraShakeEnabled)
	{
		GConfig->SetBool(LDSettings::QualityConfigSection,
			CameraShakeEnabledKey, bCameraShakeEnabled,
			GGameUserSettingsIni);
		bChanged = true;
	}
	if (bChanged)
	{
		GConfig->Flush(false, GGameUserSettingsIni);
	}
}

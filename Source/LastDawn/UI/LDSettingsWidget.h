#pragma once
#include "CoreMinimal.h"
#include "Blueprint/UserWidget.h"
#include "LDQualitySettings.h"
#include "Systems/LDDifficultySettings.h"
#include "LDSettingsWidget.generated.h"

class UButton;
class UBorder;
class USlider;
class UTextBlock;
class UVerticalBox;

DECLARE_DYNAMIC_MULTICAST_DELEGATE(FLDOnSettingsClosed);
DECLARE_DYNAMIC_MULTICAST_DELEGATE(FLDOnReplayTutorialRequested);

// 设置面板（画质三档）：手机架构口径，数值与 LDQualitySettings 基线一致，
// 面板文字如实分清默认档与极致档，不拿极致规格冒充默认体验：
// - 流畅：动态分辨率约 1386×640~1600×720、阴影 1024、关体积雾，60 帧优先；
// - 均衡（默认）：动态约 1920×864~2218×1024、近景贴图 2K、阴影 2048、
//   烘焙光 + 体积雾，目标 60 帧不烫；
// - 极致（手动）：原生 2772×1280、主角/武器 4K、阴影 4096、Lumen 实验，
//   接受掉帧发烫。
// 点档位调 ULDQualitySettings::ApplyTierAndPersist（应用 + 持久化，重启保留），
// 当前档按钮锈橙高亮 + 「当前」标注。热降级静默、锁帧提示默认关，面板只
// 说明不提供弹窗开关。关闭按钮广播 OnClosed，由 HUD 收起面板。
// 无 Tick：只在构造/打开/切档时刷新高亮。
//
// 音量三滑杆（主/环境/音效）接 ULDAudioManager 分组音量：拖动中
// SetGroupVolume(bPersist=false) 只改内存即时生效，松手（捕获结束）
// 与关闭面板时 SaveVolumes 写盘一次，不高频写闪存。滑杆 0~1 触屏可拖
// （USlider 原生支持触摸拖动，兜底布局给足高度作触摸目标）。
//
// 操作设置（与画质档/音量同机制：GameUserSettings.ini 的 [LastDawn]
// 节，重启保留；拖动只改内存+实时生效，松手/关面板写盘一次）：
// - 视角灵敏度倍率 0.5~2.0（默认 1.0）：主角 ALDPlayerCharacter 本身
//   无灵敏度变量（TouchLook 只转发轴增量），灵敏度实际在
//   ULDLookAreaWidget::LookSensitivity（HUD 构造时写入 0.045 基线）。
//   本面板拖动时实时把 基线×倍率 写到现存 LookArea 实例，打开面板
//   时 RefreshControlSettings 也重申一次；启动时由 LDGameFlowWidget
//   在主菜单/进游戏时调 ApplyPersistedLookSensitivity 落持久化值
//   （HUD 构造会把 LookArea 重置为基线，须在其后重申，见该处注释）。
//   待接（不在本文件范围）：HUD 构造时直接读
//   GetPersistedLookSensitivityFactor() 可省掉重申这一步。
// 难度三档（剧情/标准（默认）/末世，与画质档同排样式、锈橙
// 高亮当前档）：点按调 ULDDifficultySettings::
// SetDifficultyAndPersist（内存即时生效 + 写 GameUserSettings.ini
// [LastDawn] 节 DifficultyTier，重启保留；不进游戏存档、不升
// 存档版本）。倍率数值见 Systems/LDDifficultySettings.h 数值表，
// 按钮文案如实写主要倍率，不夸大。面板固定 1100×760，故难度
// 只占一行（左标签 + 三钮并排），不挤档位/音量/灵敏度行。
// 「重看新手引导」按钮（与关闭钮同排，不新增行高、不挤档位/
// 音量/灵敏度行）：点按先落盘未存设置，再广播
// OnReplayTutorialRequested 由 HUD 转发
// ULDTutorialHintWidget::RestartTutorial()（清持久化标记从第一步
// 重跑），随后广播 OnClosed 关面板让引导条露出。本面板不直接
// 持有引导条（HUD 持有），无监听方时只关面板、不假报已重跑。
// - 画面震动开关（默认开）：表现已接入（Combat/LDCameraShake，
//   玩家受伤 + 枪/弓开火触发，每次触发先读 IsCameraShakeEnabled()，
//   关则完全不震；流畅档/热降级静默减弱）。本面板负责持久化开关，
//   切换后下一次受伤/开火即按新值生效，不需重启。
//
// 两种用法（同 LDSideDrawerWidget 的 C++ 兜底写法）：
// ①纯 C++：CreateWidget<ULDSettingsWidget> 后挂到 HUD Canvas 居中，
//   NativeConstruct 自动拼面板（炭黑半透明 + 锈边 + 纸黄字，无需 WBP）；
// ②WBP 子类：设计器绑同名子控件换脏污纸质/金属贴图与字体。
// ⚠️ 未编译验证（本机无 UE 环境）。
UCLASS(Blueprintable)
class LASTDAWN_API ULDSettingsWidget : public UUserWidget
{
	GENERATED_BODY()
public:
	UPROPERTY(BlueprintAssignable, Category = "LastDawn|UI")
	FLDOnSettingsClosed OnClosed;

	// 「重看新手引导」点按广播（HUD 接线转发 RestartTutorial）。
	UPROPERTY(BlueprintAssignable, Category = "LastDawn|UI")
	FLDOnReplayTutorialRequested OnReplayTutorialRequested;

	// 按 ULDQualitySettings::GetCurrentTier() 刷新三档高亮/标注。
	// HUD 每次打开面板时调用（构造后切档、热降级都不经本控件时也准确）。
	UFUNCTION(BlueprintCallable, Category = "LastDawn|UI")
	void RefreshTierHighlight();

	UFUNCTION(BlueprintPure, Category = "LastDawn|UI")
	ELDQualityTier GetSelectedTier() const;

	// 按 ULDAudioManager 当前三组音量刷新滑杆位置与百分比文字。
	// RefreshTierHighlight 内会一并调用（HUD 打开面板时调它即可，
	// 无需 HUD 另加调用）；也可单独调。
	UFUNCTION(BlueprintCallable, Category = "LastDawn|UI")
	void RefreshVolumeSliders();

	// 按当前操作设置（灵敏度倍率/震动开关）刷新控件并重申灵敏度到
	// LookArea。RefreshTierHighlight 内一并调用，HUD 打开面板调它即可。
	UFUNCTION(BlueprintCallable, Category = "LastDawn|UI")
	void RefreshControlSettings();

	// 按 ULDDifficultySettings::GetDifficulty() 刷新难度三档高亮。
	// RefreshTierHighlight 内一并调用，HUD 打开面板调它即可。
	UFUNCTION(BlueprintCallable, Category = "LastDawn|UI")
	void RefreshDifficultyHighlight();

	// 持久化读数（ini [LastDawn] 节；无记录返回默认 1.0 / 开）。
	// 供 HUD 构造/战斗表现线接入时直接读，不依赖面板实例存在。
	UFUNCTION(BlueprintPure, Category = "LastDawn|UI")
	static float GetPersistedLookSensitivityFactor();
	UFUNCTION(BlueprintPure, Category = "LastDawn|UI")
	static bool IsCameraShakeEnabled();

	// 把持久化灵敏度倍率落到现存 ULDLookAreaWidget 实例
	// （基线 0.045 × 倍率）。启动/进游戏时由 LDGameFlowWidget 调用，
	// 抵消 HUD 构造把 LookArea 重置为基线；无实例时静默无操作，
	// 之后打开设置面板 RefreshControlSettings 会再落一次。
	UFUNCTION(BlueprintCallable, Category = "LastDawn|UI")
	static void ApplyPersistedLookSensitivity(const UObject* WorldContext);

protected:
	virtual void NativeConstruct() override;

	// WBP 可选绑定（同名）。不绑则 C++ 兜底生成整块面板。
	UPROPERTY(meta = (BindWidgetOptional)) TObjectPtr<UBorder> PanelBorder;
	UPROPERTY(meta = (BindWidgetOptional)) TObjectPtr<UVerticalBox> ContentBox;
	UPROPERTY(meta = (BindWidgetOptional)) TObjectPtr<UButton> BtnSmooth;
	UPROPERTY(meta = (BindWidgetOptional)) TObjectPtr<UButton> BtnBalanced;
	UPROPERTY(meta = (BindWidgetOptional)) TObjectPtr<UButton> BtnExtreme;
	UPROPERTY(meta = (BindWidgetOptional)) TObjectPtr<UButton> BtnClose;
	// 音量滑杆（WBP 同名绑定；三条全绑才走 WBP 布局，缺任一则整块
	// C++ 兜底生成，与档位按钮同口径）。百分比标签可选绑定。
	UPROPERTY(meta = (BindWidgetOptional)) TObjectPtr<USlider> SliderMasterVolume;
	UPROPERTY(meta = (BindWidgetOptional)) TObjectPtr<USlider> SliderAmbientVolume;
	UPROPERTY(meta = (BindWidgetOptional)) TObjectPtr<USlider> SliderSFXVolume;
	UPROPERTY(meta = (BindWidgetOptional)) TObjectPtr<UTextBlock> LabelMasterVolume;
	UPROPERTY(meta = (BindWidgetOptional)) TObjectPtr<UTextBlock> LabelAmbientVolume;
	UPROPERTY(meta = (BindWidgetOptional)) TObjectPtr<UTextBlock> LabelSFXVolume;
	// 操作设置（WBP 同名可选绑定；不绑不强制整块兜底，旧 WBP 无此
	// 两项时面板其余功能照常，只是没有灵敏度/震动控件）。
	UPROPERTY(meta = (BindWidgetOptional)) TObjectPtr<USlider> SliderLookSensitivity;
	UPROPERTY(meta = (BindWidgetOptional)) TObjectPtr<UTextBlock> LabelLookSensitivity;
	UPROPERTY(meta = (BindWidgetOptional)) TObjectPtr<UButton> BtnCameraShake;
	UPROPERTY(meta = (BindWidgetOptional)) TObjectPtr<UTextBlock> LabelCameraShake;
	// 重看新手引导（WBP 同名可选绑定；不绑不强制整块兜底，旧 WBP
	// 无此钮时其余设置照常，只是没有该入口，同操作设置口径）。
	UPROPERTY(meta = (BindWidgetOptional)) TObjectPtr<UButton> BtnReplayTutorial;
	// 难度三档（WBP 同名可选绑定；不绑不强制整块兜底，旧 WBP
	// 无此三钮时其余设置照常，同操作设置口径）。
	UPROPERTY(meta = (BindWidgetOptional)) TObjectPtr<UButton> BtnDifficultyStory;
	UPROPERTY(meta = (BindWidgetOptional)) TObjectPtr<UButton> BtnDifficultyStandard;
	UPROPERTY(meta = (BindWidgetOptional)) TObjectPtr<UButton> BtnDifficultyApocalypse;

private:
	void BuildFallbackIfNeeded();
	UButton* MakeTierButton(const FName& Name, ELDQualityTier Tier, TObjectPtr<UTextBlock>& OutLabel);
	void SelectTier(ELDQualityTier Tier);
	UButton* MakeDifficultyButton(const FName& Name, ELDDifficulty Difficulty,
		TObjectPtr<UTextBlock>& OutLabel);
	void SelectDifficulty(ELDDifficulty Difficulty);
	// 兜底生成一行「名称 + 滑杆 + 百分比」并登记到对应成员
	// （音量 0~1、灵敏度倍率 0.5~2.0 共用同一行布局）
	class UWidget* MakeVolumeRow(const FName& SliderName, const TCHAR* Title,
		TObjectPtr<USlider>& OutSlider, TObjectPtr<UTextBlock>& OutLabel,
		float MinValue = 0.f, float MaxValue = 1.f, float StepSize = 0.01f);
	void ApplyVolumeFromSlider(int32 GroupIndex, float Value);
	void UpdateVolumeLabel(int32 GroupIndex, float Value);
	void UpdateSensitivityLabel();
	void UpdateCameraShakeButton();
	// 灵敏度/震动写 ini（值没变不写盘，与 SaveVolumes 同口径）
	void SaveControlSettings();

	UFUNCTION() void HandleMasterVolumeChanged(float Value);
	UFUNCTION() void HandleAmbientVolumeChanged(float Value);
	UFUNCTION() void HandleSFXVolumeChanged(float Value);
	UFUNCTION() void HandleVolumeCaptureEnd(); // 松手写盘一次
	bool bRefreshingVolumeSliders = false; // 程序刷新滑杆时不回写音量

	UFUNCTION() void HandleLookSensitivityChanged(float Value);
	UFUNCTION() void HandleLookSensitivityCaptureEnd(); // 松手写盘一次
	UFUNCTION() void HandleCameraShakeClicked();
	UFUNCTION() void HandleReplayTutorialClicked();
	bool bRefreshingControlSettings = false; // 程序刷新时不回写设置
	// 构造时从 ini 读入；拖动改内存实时生效，松手/关面板落盘。
	// RefreshControlSettings 只按成员刷 UI、不重读 ini，防未落盘的
	// 拖动值被切档刷新冲掉（与音量读管理器内存同理）。
	float LookSensitivityFactor = 1.f;
	bool bCameraShakeEnabled = true;

	UFUNCTION() void HandleDifficultyStoryClicked();
	UFUNCTION() void HandleDifficultyStandardClicked();
	UFUNCTION() void HandleDifficultyApocalypseClicked();
	UFUNCTION() void HandleSmoothClicked();
	UFUNCTION() void HandleBalancedClicked();
	UFUNCTION() void HandleExtremeClicked();
	UFUNCTION() void HandleCloseClicked();

	// 兜底生成的档位按钮文字（高亮时改「当前」标注）；WBP 绑定时为空，
	// 只靠按钮底色高亮。
	UPROPERTY() TObjectPtr<UTextBlock> LabelSmooth;
	UPROPERTY() TObjectPtr<UTextBlock> LabelBalanced;
	UPROPERTY() TObjectPtr<UTextBlock> LabelExtreme;
	// 兜底生成的难度按钮文字（高亮时改「当前」标注）；WBP 绑定
	// 时为空，只靠按钮底色高亮（与档位按钮同口径）。
	UPROPERTY() TObjectPtr<UTextBlock> LabelDifficultyStory;
	UPROPERTY() TObjectPtr<UTextBlock> LabelDifficultyStandard;
	UPROPERTY() TObjectPtr<UTextBlock> LabelDifficultyApocalypse;
};

#pragma once
#include "CoreMinimal.h"
#include "Blueprint/UserWidget.h"
#include "LDGameFlowWidget.generated.h"

class UButton;
class UBorder;
class UTextBlock;
class UVerticalBox;
class ALDDeathCache;
struct FLDItemStack;

// 游戏流程三态：主菜单 / 暂停 / 死亡。Hidden = 已进入游戏（触屏 HUD 接管）。
UENUM(BlueprintType)
enum class ELDGameFlowState : uint8
{
	Hidden,
	MainMenu,
	Paused,
	Dead
};

// 游戏流程 UI（主菜单/暂停/死亡），纯 C++ UMG，写法仿 LDSettingsWidget /
// LDEndingChoiceWidget：WBP 同名绑定可选，未绑则 C++ 兜底自建整块面板，
// 配色沿 UI/LDUICommon.h（炭黑面板 + 锈边 + 纸黄字，低饱和末世感，
// 不用鲜艳网游色）。无 Tick，全部事件驱动。
//
// 接线（改动面最小的一条）：由 ULDTouchHUDWidget 持有（HUD Canvas 全屏
// 子控件，Z 高于设置/制作面板与收纳盒），不改 LDGameMode：
// - HUD 构造完成调 ShowMainMenu(bIsStartup=true) 显示主菜单并暂停世界；
// - 收纳盒新增「暂停」条目（ELDDrawerEntry::Pause，非战斗）调 ShowPause；
// - HUD 在 BindToPlayer 时绑 ULDSurvivalComponent::OnDeath 调 ShowDeath。
//   死亡界面显示即 SetGamePaused(true)，ALDGameMode 既有的延迟重生计时器
//   随世界暂停冻结，不会在死亡界面背后先把玩家重生掉；玩家点「在营地
//   重生」才解除暂停并调 ALDGameMode::RespawnAtCamp 走既有重生闭环，
//   残余计时器之后触发时因玩家已存活被 RespawnPlayerAfterDeath 挡下。
//   若本控件创建失败，HUD 不暂停，GameMode 自动重生兜底原样保留。
//
// 输入模式：流程界面打开 = UIOnly（焦点给本控件，触屏 HUD 摇杆/战斗钮
// 不吃触摸，防穿透误触）；进入游戏 = GameAndUI（不锁鼠标、隐藏光标，
// 与 UI/README 规格一致），死亡重生/读档后同样经 EnterGame 恢复。
// 切后台自动存档在 ALDGameMode，本控件不碰、不破坏；暂停中切后台仍由
// GameMode 同步存自动槽（暂停不影响生命周期委托）。
//
// 主菜单画质入口二选一取「说明从收纳盒进」：设置面板是 HUD Canvas 内的
// 居中子面板，层级在本全屏流程层之下，主菜单直接打开会被遮住且输入
// 模式打架；故主菜单只如实标注当前画质档与默认均衡档数值，并提示进入
// 游戏后从左侧收纳盒「设置」调整。不拿极致档数值冒充默认体验。
//
// 存档口径：继续游戏是否可点看自动槽（ALDGameMode::LoadGameNow 读的槽）
// 或 0 号槽是否存在；无存档时按钮置灰（仍可点，点按播 PlayUIError +
// 提示文字，不静默无反应）。继续游戏 = 进入 BeginPlay 已自动读入的会话，
// 不重新读盘；死亡界面「读取存档」才重新读自动槽。新游戏有存档时二次
// 确认，确认后只删自动槽与 0 号槽（1/2 号手动槽保留）并重开当前关卡
// 走无存档新开局路径；重开后靠进程内一次性标记跳过主菜单直接进游戏
// （标记不落盘，进程被杀重启则主菜单照常显示、且此时已无存档）。
// 回主菜单前先自动存档（异步写自动槽），主菜单是暂停世界上的覆盖层，
// 不卸载关卡。
//
// 存档摘要与手动槽：主菜单「继续游戏」下逐行列自动槽 + 0/1/2 号手动槽
// 的真实存档头（FLDSaveHeader：天数/存档时间/已玩时长，字段为 0 即
// 旧档无此数据、整段省略不编造；章节不在存档头里，故不显示）。手动槽
// 头走 ULDSaveSubsystem::GetSlotHeader，自动槽无对应只读接口、直接
// LoadGameFromSlot 读头（与 GetSlotHeader 同为同步小读，只在主菜单/
// 暂停打开时调，不在战斗帧）。暂停界面三手动槽按钮点按即
// SaveToSlotAsync 写入该槽（覆盖已有存档，按钮上先显示旧档摘要供
// 玩家确认），「存档到自动槽」保留原 BtnSave。写入结果以子系统
// OnSaveFinished 广播为准：成功播 PlayUIConfirm + 刷新槽位摘要，
// 失败播 PlayUIError + 原因提示；写入未决时再点存档播错误音拒绝，
// 不覆盖子系统待补写队列。子系统不可用时自动槽走 GameMode 旧同步
// 路径并即时反馈，手动槽无旧路径、如实报失败。
//
// 死亡界面遗物包提示行（LabelDeathCache，死因行下、重生按钮上）：
// 遗物包存在时显示「遗物包在营地东北 123m · 12 件 · 还能保留约
// 1.5 天」，无包（空包未生成/已过期/已回收）整行 Collapsed 不留
// 占位。参照点取营地重生点（ALDGameMode::ResolveCampRespawnLocation，
// 与点「在营地重生」实际落点同一口径）：死亡当刻尸体就在遗物包
// 旁、以尸体为参照方向/距离恒为约 0 无意义，玩家要规划的是重生
// 后从营地出发的跑尸路线。查询复用指南针/小地图同一静态口
// ALDDeathCache::GetActiveMarkerInfo，不另写查找；剩余时长按游戏
// 日换算（剩余秒 / GameMode.DayLengthSeconds，默认 1200 秒/日，
// 遗物包寿命 2400 秒即约 2.0 天），不足 0.1 天改走遗物包既有
// FormatRemainingTime 分钟/秒口径。刷新时机：ShowDeath 打开时刷
// 一次（RefreshDeathState 内），无常驻 Tick、无低频定时器——死亡
// 界面打开即暂停世界，遗物包过期定时器随世界冻结，界面打开期间
// 不会过期、剩余时长不变。另绑遗物包静态生成/过期事件兜底时序：
// HUD 开死亡界面与主角生成遗物包同绑生存组件 OnDeath、两者顺序
// 无契约保证，若界面先开，生成事件到达时补刷本行（过期事件同理
// 收起本行，覆盖世界被其他系统解除暂停的边缘情况）。
//
// WBP 可选绑定（九个按钮须全绑才走 WBP 布局，缺任一则整块 C++ 兜底，
// 与 LDSettingsWidget 同口径）：BtnContinue/BtnNewGame/BtnConfirmNewGame/
// BtnCancelNewGame/BtnResume/BtnSave/BtnBackToMainMenu/BtnRespawn/
// BtnLoadSave。手动槽按钮 BtnSaveSlot0/1/2、摘要标签 LabelSaveSummary、
// LabelSaveSlot0/1/2 与遗物包提示行 LabelDeathCache 为可选绑定：WBP
// 未绑时不强制整块兜底，只是没有对应控件（其余流程照常；走 C++
// 兜底布局时 LabelDeathCache 由兜底生成）。WBP 里把本控件放 HUD
// Canvas 全屏锚点（HUD 运行时也会校正为全屏，见
// ULDTouchHUDWidget::EnsureGameFlowPanel）。
// ⚠️ 未编译验证（本机无 UE 环境、无显卡，未打包 APK）。
UCLASS(Blueprintable)
class LASTDAWN_API ULDGameFlowWidget : public UUserWidget
{
	GENERATED_BODY()
public:
	// 显示主菜单并暂停世界。bIsStartup=true 仅 HUD 首次构造时传：
	// 若刚确认过新游戏并重开关卡，一次性标记会让本次直接进游戏。
	UFUNCTION(BlueprintCallable, Category = "LastDawn|UI")
	void ShowMainMenu(bool bIsStartup = false);

	// 显示暂停界面并暂停世界。仅游戏中（Hidden）可开；主菜单/死亡态忽略。
	UFUNCTION(BlueprintCallable, Category = "LastDawn|UI")
	void ShowPause();

	// 显示死亡界面并暂停世界（冻结 GameMode 延迟重生计时器）。
	// DeathReason 由 HUD 传生存组件按伤害来源生成的真实死因文本
	// （ULDSurvivalComponent::GetDeathCauseText）；为空时显示未知
	// 死因兜底。重复调用只刷新原因。
	UFUNCTION(BlueprintCallable, Category = "LastDawn|UI")
	void ShowDeath(const FText& DeathReason);

	// 伤害来源系统预留：设置下一次死亡界面显示的原因文本。
	UFUNCTION(BlueprintCallable, Category = "LastDawn|UI")
	void SetDeathReasonText(const FText& DeathReason);

	// 关闭流程界面、解除暂停、恢复 GameAndUI 输入（继续/重生/读档共用）。
	UFUNCTION(BlueprintCallable, Category = "LastDawn|UI")
	void EnterGame();

	UFUNCTION(BlueprintPure, Category = "LastDawn|UI")
	ELDGameFlowState GetFlowState() const { return FlowState; }

	UFUNCTION(BlueprintPure, Category = "LastDawn|UI")
	bool IsFlowOpen() const { return FlowState != ELDGameFlowState::Hidden; }

	// 自动槽或 0 号槽任一存在即视为有存档（继续/读档可点、新游戏需确认）。
	UFUNCTION(BlueprintPure, Category = "LastDawn|UI")
	bool HasAnySave() const;

	// 刷新主菜单存档置灰、画质档与版本号标注（每次显示主菜单时内部调用，
	// 也可由游戏侧在存档变化后手动调）。
	UFUNCTION(BlueprintCallable, Category = "LastDawn|UI")
	void RefreshMainMenuState();

protected:
	virtual void NativeConstruct() override;
	virtual void NativeDestruct() override;

	// WBP 可选绑定（同名）。不绑则 C++ 兜底生成整块面板。
	UPROPERTY(meta = (BindWidgetOptional)) TObjectPtr<UBorder> PanelBorder;
	UPROPERTY(meta = (BindWidgetOptional)) TObjectPtr<UVerticalBox> MainMenuBox;
	UPROPERTY(meta = (BindWidgetOptional)) TObjectPtr<UVerticalBox> PauseBox;
	UPROPERTY(meta = (BindWidgetOptional)) TObjectPtr<UVerticalBox> DeathBox;
	UPROPERTY(meta = (BindWidgetOptional)) TObjectPtr<UButton> BtnContinue;
	UPROPERTY(meta = (BindWidgetOptional)) TObjectPtr<UButton> BtnNewGame;
	UPROPERTY(meta = (BindWidgetOptional)) TObjectPtr<UButton> BtnConfirmNewGame;
	UPROPERTY(meta = (BindWidgetOptional)) TObjectPtr<UButton> BtnCancelNewGame;
	UPROPERTY(meta = (BindWidgetOptional)) TObjectPtr<UButton> BtnResume;
	UPROPERTY(meta = (BindWidgetOptional)) TObjectPtr<UButton> BtnSave;
	UPROPERTY(meta = (BindWidgetOptional)) TObjectPtr<UButton> BtnBackToMainMenu;
	UPROPERTY(meta = (BindWidgetOptional)) TObjectPtr<UButton> BtnRespawn;
	UPROPERTY(meta = (BindWidgetOptional)) TObjectPtr<UButton> BtnLoadSave;
	// 手动存档槽按钮（暂停界面，槽号与 ULDSaveSubsystem 槽索引一致）
	UPROPERTY(meta = (BindWidgetOptional)) TObjectPtr<UButton> BtnSaveSlot0;
	UPROPERTY(meta = (BindWidgetOptional)) TObjectPtr<UButton> BtnSaveSlot1;
	UPROPERTY(meta = (BindWidgetOptional)) TObjectPtr<UButton> BtnSaveSlot2;
	UPROPERTY(meta = (BindWidgetOptional)) TObjectPtr<UTextBlock> LabelSaveSummary;
	UPROPERTY(meta = (BindWidgetOptional)) TObjectPtr<UTextBlock> LabelSaveSlot0;
	UPROPERTY(meta = (BindWidgetOptional)) TObjectPtr<UTextBlock> LabelSaveSlot1;
	UPROPERTY(meta = (BindWidgetOptional)) TObjectPtr<UTextBlock> LabelSaveSlot2;
	// 死亡界面遗物包提示行（可选绑定，口径见类注释；C++ 兜底
	// 布局时由 BuildFallbackIfNeeded 生成并赋到此成员）
	UPROPERTY(meta = (BindWidgetOptional)) TObjectPtr<UTextBlock> LabelDeathCache;

private:
	void BuildFallbackIfNeeded();
	void BindButtons();
	// 按 FlowState 切三态盒子与根显隐（构造前调用 Show* 时状态先存下，
	// NativeConstruct 时再落到控件树，与 LDEndingChoiceWidget 同口径）。
	void ApplyStateVisibility();
	// 打开流程层：暂停世界 + UIOnly 输入。EnterGame 为其逆操作。
	void OpenFlowLayer();
	void SetFlowState(ELDGameFlowState NewState);
	void RefreshDeathState();
	// 刷新遗物包提示行（查 GetActiveMarkerInfo 一次：有包显示
	// 方向/距离/件数/剩余游戏日，无包整行 Collapsed）。只在死亡
	// 界面打开与遗物包生成/过期事件时调，无 Tick/定时器。
	void RefreshDeathCacheLine();
	// 绑/解遗物包静态生成/过期事件（构造绑、析构解，防 OnDeath
	// 顺序导致界面先开查不到新包；与 HUD BindDeathCacheEvents
	// 同口径，AddUObject/RemoveAll）
	void BindDeathCacheEvents();
	void UnbindDeathCacheEvents();
	void HandleDeathCacheSpawned(ALDDeathCache* Cache);
	void HandleDeathCacheExpired(ALDDeathCache* Cache,
		const TArray<FLDItemStack>& LostContents);
	void StartNewGame();
	// 请求写自动槽：子系统异步（结果走 OnSaveFinished，本控件登记
	// 待反馈槽名）优先；子系统不可用走 GameMode 旧同步路径即时出
	// 结果。返回 0=失败 1=异步已受理 2=同步已落盘。同步广播失败
	// （捕获不到玩家）时 OnSaveFinished 在调用内已处理反馈，
	// 调用方以 bSaveFeedbackPending 是否仍置位判断要不要再写提示。
	int32 RequestAutoSave();
	// 刷新主菜单存档摘要行（自动槽 + 手动槽真实存档头）
	void RefreshSaveSummary();
	// 刷新暂停界面三手动槽按钮上的摘要/空槽标注
	void RefreshManualSlotButtons();
	// 绑子系统 OnSaveFinished（构造/打开暂停时各试一次，AddUnique 防重）
	void BindSaveFinished();
	// 待反馈存档是否仍在写：子系统已不在写且广播未到 = 请求已被
	// 后续自动存档的待补写覆盖丢失，清登记并返回 false 供重试。
	bool IsSaveFeedbackStillPending();
	void PlayClick();
	void PlayConfirm();
	void PlayError();

	UFUNCTION() void HandleContinueClicked();
	UFUNCTION() void HandleNewGameClicked();
	UFUNCTION() void HandleConfirmNewGameClicked();
	UFUNCTION() void HandleCancelNewGameClicked();
	UFUNCTION() void HandleResumeClicked();
	UFUNCTION() void HandleSaveClicked();
	void HandleSaveSlotClicked(int32 SlotIndex);
	UFUNCTION() void HandleSaveSlot0Clicked();
	UFUNCTION() void HandleSaveSlot1Clicked();
	UFUNCTION() void HandleSaveSlot2Clicked();
	UFUNCTION() void HandleBackToMainMenuClicked();
	UFUNCTION() void HandleRespawnClicked();
	UFUNCTION() void HandleLoadSaveClicked();
	UFUNCTION() void HandleSaveFinished(FString SlotName, bool bSuccess);

	ELDGameFlowState FlowState = ELDGameFlowState::Hidden;
	bool bButtonsBound = false;
	bool bDeathCacheEventsBound = false;
	bool bNewGameConfirmShown = false;
	FText DeathReasonText; // 空 = 未知死因兜底文本
	// 本控件发起、等 OnSaveFinished 反馈的存档（后台自动存档的广播
	// 槽名对不上登记值则忽略，不误报）。PendingSaveDisplayName 是
	// 提示文字里的槽位称呼（「自动槽」/「手动槽 1」）。
	bool bSaveFeedbackPending = false;
	FString PendingSaveSlotName;
	FString PendingSaveDisplayName;

	// 兜底生成的文字控件（WBP 绑定时为空，只靠按钮底色置灰）。
	UPROPERTY() TObjectPtr<UVerticalBox> ConfirmBox;
	UPROPERTY() TObjectPtr<UTextBlock> LabelContinue;
	UPROPERTY() TObjectPtr<UTextBlock> LabelLoadSave;
	UPROPERTY() TObjectPtr<UTextBlock> LabelQualityHint;
	UPROPERTY() TObjectPtr<UTextBlock> LabelMainHint;
	UPROPERTY() TObjectPtr<UTextBlock> LabelPauseHint;
	UPROPERTY() TObjectPtr<UTextBlock> LabelDeathReason;
	UPROPERTY() TObjectPtr<UTextBlock> LabelDeathHint;
};

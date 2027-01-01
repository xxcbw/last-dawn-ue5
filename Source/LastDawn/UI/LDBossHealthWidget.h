#pragma once
#include "CoreMinimal.h"
#include "Blueprint/UserWidget.h"
#include "UI/LDUICommon.h"
#include "TimerManager.h"
#include "LDBossHealthWidget.generated.h"

class UBorder;
class UTextBlock;
class ALDBossCharacter;

// Boss 血条 HUD（纯 C++ UMG，由 ULDTouchHUDWidget 懒创建并落位；
// 此前 Boss 只有阶段/技能前摇/死亡委托、无血量委托也无血条，
// 玩家打 Boss 看不到进度）。默认均衡档直接可见（无贴图 C++
// 兜底，灰黄低饱和末世配色沿 LDUICommon.h）。
//
// 位置（HUD 负责落位，尺寸常量在本头文件，与 Toast/引导条同
// 口径不进 LDUILayout 规格表）：顶部中央、Toast 正下方固定槽。
// 标准档 2772×1280 推导：上缘 = SafeTop 28 + 天数 44 + 间隙 12
// + 引导条 84 + 间隙 12 + Toast 76 + GapBelowToast 12 = 268，
// 尺寸 1200×104，下缘 372。选这里的理由：
// - 顶中天数/引导条/Toast 已占 28~256，再往上必然叠压；
//   固定槽在 Toast 下方，引导条/Toast 显隐时本条不跳动
//   （与 Toast 固定槽同口径），Boss 战中 Toast 照常播不互遮。
// - 横向 1200 居中：标准档 x 786~1986，左上生存簇右缘 516、
//   右上小地图左缘 2416/任务追踪左缘 2196，都不碰；紧凑档
//   （2276 宽）x 538~1738，生存簇右缘 436、任务追踪左缘约
//   1780，仍不碰。不压右下战斗常驻按钮、底中物品栏、左中
//   收纳盒；下缘 372 在屏幕上三分之一内，中心画面让出。
// - 根控件 HitTestInvisible，纯展示不挡视角滑动与战斗按钮。
//
// 数据流（事件驱动、无常驻 Tick）：BindToBoss 绑 Boss 的
// OnHealthChanged（Boss 既有 0.2s 降频 Tick 脏比较广播，变化
// 才发）/ OnPhaseChanged / OnBossDefeated，绑定时立即拉一次
// 当前血量/阶段/名称覆盖「先扣血后绑 HUD」。唯一定时器是
// 受伤延迟白条（见下），只在白条追赶期间短暂运行。
//
// 受伤表现（二选一取延迟白条，不做闪烁）：血量下降时红条立即
// 落到新值，纸黄白条停在旧值 GhostDelaySeconds 后以
// GhostDrainPerSecond 比例/秒追赶到红条，一眼看清这一轮打掉
// 多少；回血/重置时白条直接跟上不滞后。血量 <=25% 红条转
// LowWarning 锈橙提亮（不闪烁、不弹窗，静默口径）。
//
// 显隐：BindToBoss（活 Boss）即显示；OnBossDefeated 自动隐藏
// 并解绑（池复用后由 HUD 重新扫描 BindToBoss 再显示，防旧
// 绑定对着尸体/新一条命串台）。脱战隐藏由 HUD 调 HideBossBar
// （本控件不判距离/仇恨，不另开扫描），重新接战调 ShowBossBar
// 或重新 BindToBoss；隐藏期间血量事件只更新缓存不自作主张
// 弹出（DoT 跳伤不把已脱战的血条顶回来）。
//
// 暂停/主菜单/死亡期间由 HUD 轮询调 SetSuspended 隐藏（与
// Toast/引导条同口径），恢复后若仍在接战继续显示；挂起只改
// 显隐、不停白条定时器，世界暂停期间定时器本身冻结。
//
// WBP 子类可选绑定同名控件：BossBorder(Border)/
// NameText(TextBlock)/PhaseText(TextBlock)/GhostBar(Border)/
// HealthBar(Border)/HealthText(TextBlock)。条体用 Border +
// RenderScale.x（枢轴左缘）而非 ProgressBar：前层 ProgressBar
// 的背景会盖住后层白条，Border 缩放与控件实际宽度无关、
// WBP 改宽也不用改代码。不绑则 C++ 兜底生成。
// ⚠️ 未编译验证（本机无 UE 环境），真机未验。
UCLASS(Blueprintable)
class LASTDAWN_API ULDBossHealthWidget : public UUserWidget
{
	GENERATED_BODY()
public:
	// HUD 落位尺寸（设计单位）：顶部中央 Toast 正下方固定槽，
	// 推导见类注释。紧凑档同尺寸（横向仍不碰两侧簇，见注释）。
	static constexpr float BossBarWidth = 1200.f;
	static constexpr float BossBarHeight = 104.f;
	// Toast（顶中 960×76）下方间隙，HUD 落位用。
	static constexpr float GapBelowToast = 12.f;

	// 延迟白条：受伤后停留秒数再开始追赶；追赶速率（比例/秒）。
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "LastDawn|UI",
		meta = (ClampMin = "0.0"))
	float GhostDelaySeconds = 0.45f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "LastDawn|UI",
		meta = (ClampMin = "0.01"))
	float GhostDrainPerSecond = 0.35f;

	// C++ 兜底文本字号（设计单位）；WBP 绑定文本时以设计器为准。
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "LastDawn|UI")
	float NameFontSize = 36.f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "LastDawn|UI")
	float PhaseFontSize = 30.f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "LastDawn|UI")
	float HealthFontSize = 28.f;

	// 绑定 Boss（HUD 扫描到活 Boss 时调用）：换绑先解旧委托；
	// 传 nullptr 解绑并隐藏。绑定后立即拉当前状态并显示
	// （Boss 已死则保持隐藏）。同 Boss 重复调用等同 Refresh
	// 并恢复显示（脱战后重新接战可走这条）。
	UFUNCTION(BlueprintCallable, Category = "LastDawn|UI")
	void BindToBoss(ALDBossCharacter* InBoss);

	// 接战显示（已绑定且 Boss 存活时）；未绑定/已死调用无效果。
	UFUNCTION(BlueprintCallable, Category = "LastDawn|UI")
	void ShowBossBar();

	// 脱战隐藏：保留绑定与血量缓存，ShowBossBar 可直接恢复。
	UFUNCTION(BlueprintCallable, Category = "LastDawn|UI")
	void HideBossBar();

	// 显式刷新（无广播路径由游戏侧调用，如读档后 Boss 状态
	// 被外部改写）：从绑定 Boss 现拉名称/血量/阶段。
	UFUNCTION(BlueprintCallable, Category = "LastDawn|UI")
	void Refresh();

	// 主菜单/暂停/死亡流程层打开时挂起隐藏，关闭后恢复。
	// HUD 在既有 10Hz 脏轮询里转发 IsGameFlowOpen，不新增 Tick。
	UFUNCTION(BlueprintCallable, Category = "LastDawn|UI")
	void SetSuspended(bool bInSuspended);

	UFUNCTION(BlueprintPure, Category = "LastDawn|UI")
	bool IsShowingBossBar() const { return bEngaged && !bSuspended; }

	UFUNCTION(BlueprintPure, Category = "LastDawn|UI")
	ALDBossCharacter* GetBoundBoss() const { return Boss.Get(); }

protected:
	virtual void NativeConstruct() override;
	virtual void NativeDestruct() override;

	UPROPERTY(meta = (BindWidgetOptional)) TObjectPtr<UBorder> BossBorder;
	UPROPERTY(meta = (BindWidgetOptional)) TObjectPtr<UTextBlock> NameText;
	UPROPERTY(meta = (BindWidgetOptional)) TObjectPtr<UTextBlock> PhaseText;
	UPROPERTY(meta = (BindWidgetOptional)) TObjectPtr<UBorder> GhostBar;
	UPROPERTY(meta = (BindWidgetOptional)) TObjectPtr<UBorder> HealthBar;
	UPROPERTY(meta = (BindWidgetOptional)) TObjectPtr<UTextBlock> HealthText;

private:
	void BuildFallbackIfNeeded();
	void UnbindBoss();
	void ClearGhostTimers();
	// 把缓存的名称/阶段/血量/白条落到控件并刷显隐（脏比较）。
	void ApplyDisplay();
	void ApplyVisibility();
	// 血量缓存更新共用口（事件与 Refresh 共用）：下降留白条、
	// 上升白条跟上、归零停白条定时器。
	void SetHealthCache(float InHealth, float InMaxHealth);

	UFUNCTION() void HandleHealthChanged(float Health, float MaxHealth);
	UFUNCTION() void HandlePhaseChanged(int32 PhaseIndex, int32 TotalPhases);
	UFUNCTION() void HandleBossDefeated();
	UFUNCTION() void HandleGhostDelayExpired();
	UFUNCTION() void HandleGhostDrainStep();

	TWeakObjectPtr<ALDBossCharacter> Boss;
	FText CachedName;
	int32 CachedPhaseIndex = 0;
	int32 CachedTotalPhases = 0;
	float CachedHealth = 0.f;
	float CachedMaxHealth = 0.f;
	float GhostFraction = 0.f; // 白条当前比例（>= 红条比例）
	bool bEngaged = false;     // 接战中（Bind/Show 置位，Hide/死亡清）
	bool bSuspended = false;   // 流程层打开时挂起（HUD 转发）

	// 脏比较缓存：与上次落到控件的内容全等则不重绘。
	FText AppliedName;
	FText AppliedPhase;
	FText AppliedHealth;
	float AppliedFraction = -1.f;
	float AppliedGhostFraction = -1.f;
	bool bAppliedLow = false;

	FTimerHandle GhostDelayTimer;
	FTimerHandle GhostDrainTimer;
};

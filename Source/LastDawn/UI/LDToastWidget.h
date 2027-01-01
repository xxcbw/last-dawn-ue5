#pragma once
#include "CoreMinimal.h"
#include "Blueprint/UserWidget.h"
#include "UI/LDUICommon.h"
#include "TimerManager.h"
#include "LDToastWidget.generated.h"

class UBorder;
class UTextBlock;

// Toast 轻提示风格：Normal 纸黄字（抛竿/渔获/成就/犬短句等
// 结果反馈）；Urgent 锈橙警示字（咬钩窗口、绊索警报这类限时
// 反应提示）。只换文字色，不闪烁、不放大、不弹窗（与锁帧提示
// 默认关的静默口径一致）。风格同时决定排队优先级，见下方队列
// 策略。
UENUM(BlueprintType)
enum class ELDToastStyle : uint8
{
	Normal,
	Urgent
};

// 通用 Toast 轻提示条（纯 C++ UMG，由 ULDTouchHUDWidget 懒创建
// 并落位；首个使用者是钓鱼反馈，见 LDTouchHUDWidget 钓鱼接线）。
//
// 位置与遮挡（HUD 负责落位）：屏幕上方中部，锚顶中、天数文本与
// 新手引导条正下方（标准档 960×76，落点约 (906,180)，下缘
// 256）。不压左上生存条、右上小地图/任务追踪、左中收纳盒、
// 底中物品栏与右下战斗常驻区；引导条收起时本条位置不变、不
// 跳动。默认均衡档直接可见（无贴图 C++ 兜底，灰黄低饱和末世
// 配色沿 LDUICommon.h）。
//
// 队列策略（旧单槽覆盖会让成就 Toast 被犬短句同槽覆盖丢失，
// 改为排队）：
// - Normal 按到达顺序排队依次显示，互不覆盖；待播队列上限
//   MaxQueuedToasts（默认 6，不含正在显示的一条），溢出时
//   丢最旧的 Normal 待播条；队列全是 Urgent 时新 Normal 直接
//   丢弃（不挤掉警报）。
// - Urgent 插队到当前条之后、所有 Normal 之前，成为下一条
//   （多条 Urgent 之间仍按到达顺序）；不打断正在显示的
//   Urgent。当前条是 Normal 时只把其剩余停留压到一小段宽限
//   再淡出，咬钩/绊索警报不用等普通条播满全程。
// - 相同文本在 DedupeWindowSeconds 内重复到达只保留一条
//   （含正在显示、待播、刚播完的）；重复条是 Urgent 而已有
//   条是 Normal 时，已有条升级为 Urgent 并移到队首段，不
//   另排一条。
//
// 显示/消失：ShowToast 后整条 HitTestInvisible 显示（不吃触摸、
// 不挡视角滑动与战斗按钮），停留 DurationSeconds 后用定时器
// 步进淡出 FadeOutSeconds 再 Collapsed。全程定时器驱动、无
// Tick，静止/隐藏时零开销（手机架构口径）。
//
// 暂停/主菜单/死亡期间由 HUD 轮询调 SetSuspended 隐藏（流程层
// 打开即挂起，与新手引导条同口径），恢复后若还没播完继续显示；
// 挂起只改显隐、不停队列与定时器（语义与单槽版一致），世界
// 暂停期间定时器本身冻结，不会偷偷播完。
//
// WBP 子类可选绑定同名控件：ToastBorder(Border)/
// ToastText(TextBlock)。不绑则 C++ 兜底生成。
// ⚠️ 未编译验证（本机无 UE 环境），真机未验。
UCLASS(Blueprintable)
class LASTDAWN_API ULDToastWidget : public UUserWidget
{
	GENERATED_BODY()
public:
	// HUD 落位尺寸（设计单位）：上方中部小条，不进 LDUILayout
	// 规格表的原因与新手引导条相同，尺寸收在本控件头文件。
	static constexpr float ToastWidth = 960.f;
	static constexpr float ToastHeight = 76.f;
	// 新手引导条（顶中天数下方 1080×84）下方间隙，HUD 落位用。
	static constexpr float GapBelowTutorialHint = 12.f;

	// ShowToast 未给时长（<=0）时的默认停留秒数（含淡出段）。
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "LastDawn|UI",
		meta = (ClampMin = "0.1"))
	float DefaultDurationSeconds = 2.5f;

	// 末尾淡出秒数（定时器步进 RenderOpacity，无 Tick）。
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "LastDawn|UI",
		meta = (ClampMin = "0.0"))
	float FadeOutSeconds = 0.4f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "LastDawn|UI")
	float ToastFontSize = 36.f;

	// 待播队列上限（不含正在显示的一条）。溢出丢最旧 Normal
	// 待播条；全 Urgent 时 Urgent 可超上限入队（警报不丢，
	// 靠去重兜底防刷屏），Normal 则丢弃新到的一条。
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "LastDawn|UI",
		meta = (ClampMin = "1"))
	int32 MaxQueuedToasts = 6;

	// 相同文本去重窗口（秒）：窗口内重复到达的同文案只保留
	// 一条。<=0 关闭去重。
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "LastDawn|UI",
		meta = (ClampMin = "0.0"))
	float DedupeWindowSeconds = 3.f;

	// 显示一条提示：空闲时立即显示，忙时按风格排队/插队（见
	// 头文件队列策略），不覆盖正在显示或待播的提示。
	// DurationSeconds<=0 用 DefaultDurationSeconds；空文本等同
	// HideToast（清当前条与整个待播队列）。构造前调用也安全：
	// 文案先存下，NativeConstruct 时落到控件上并补上停留定时
	// 器（懒创建后立即首播走这条）。
	UFUNCTION(BlueprintCallable, Category = "LastDawn|UI")
	void ShowToast(const FText& Message, float DurationSeconds = 0.f,
		ELDToastStyle Style = ELDToastStyle::Normal);

	// 立即隐藏并停定时器（无淡出），同时清空待播队列。
	UFUNCTION(BlueprintCallable, Category = "LastDawn|UI")
	void HideToast();

	// 主菜单/暂停/死亡流程层打开时挂起隐藏，关闭后恢复。
	// HUD 在既有 10Hz 脏轮询里转发 IsGameFlowOpen，不新增 Tick。
	UFUNCTION(BlueprintCallable, Category = "LastDawn|UI")
	void SetSuspended(bool bInSuspended);

	UFUNCTION(BlueprintPure, Category = "LastDawn|UI")
	bool IsShowingToast() const { return bShowing; }

	// 待播条数（不含正在显示的一条），供 HUD/调试观察积压。
	UFUNCTION(BlueprintPure, Category = "LastDawn|UI")
	int32 GetPendingToastCount() const { return PendingQueue.Num(); }

protected:
	virtual void NativeConstruct() override;
	virtual void NativeDestruct() override;

	UPROPERTY(meta = (BindWidgetOptional)) TObjectPtr<UBorder> ToastBorder;
	UPROPERTY(meta = (BindWidgetOptional)) TObjectPtr<UTextBlock> ToastText;

private:
	// 一条 Toast 的全部播出参数。待播队列与当前条共用此结构，
	// 轮到时整条搬进 Current* 字段播出。纯 C++ 结构，不反射。
	struct FLDToastEntry
	{
		FText Message;
		FString DedupeKey; // Message 纯文本，去重比较用，入队时算一次
		float DurationSeconds = 0.f; // 已解析的实际停留时长（含淡出段）
		ELDToastStyle Style = ELDToastStyle::Normal;
		double EnqueuedAtSeconds = -1.0; // 世界时间；无世界时 -1
	};

	void BuildFallbackIfNeeded();
	// 把 CurrentMessage/CurrentStyle 落到文本控件并刷显隐。
	void ApplyMessageAndVisibility();
	void ClearTimers();

	// 世界时间（秒）；无世界（构造前）返回 -1。
	double NowSeconds() const;
	// 同文案去重：命中正在显示/待播/刚播完的一条则返回 true
	// 表示已处理（丢弃新条，或把已有 Normal 条升级为 Urgent）。
	bool TryHandleDuplicate(const FLDToastEntry& Entry);
	bool IsWithinDedupeWindow(double ThenSeconds, double Now) const;
	// 队列满时腾位：丢最旧 Normal 待播条。返回 false 表示新条
	// 应被丢弃（队列全 Urgent 且新条是 Normal）。
	bool MakeQueueRoom(ELDToastStyle IncomingStyle);
	// Urgent 插入点：已有 Urgent 待播条之后、首条 Normal 之前。
	void InsertUrgentEntry(const FLDToastEntry& Entry);
	// Urgent 到达时压缩当前 Normal 条的剩余停留（不打断当前
	// Urgent 条，也不动已进入淡出段的当前条）。
	void ExpediteCurrentNormal();
	// 把一条设为当前条并开始播（重置透明度、落控件、起定时器）。
	void StartToast(const FLDToastEntry& Entry);
	void ArmHoldTimer();
	// 当前条播完：记去重尾巴，取队首续播；队列空则收起整条。
	void FinishCurrentAndAdvance();
	// 构造/重构造后若当前条在播但定时器不在跑（构造前首播、
	// 析构清过定时器），按当前段补上，避免卡死不消失。
	void ResumeTimersIfNeeded();

	UFUNCTION() void HandleHoldExpired();
	UFUNCTION() void HandleFadeStep();

	TArray<FLDToastEntry> PendingQueue; // 待播（队首在前，Urgent 段在 Normal 段前）
	FText CurrentMessage;
	FString CurrentDedupeKey;
	float CurrentDurationSeconds = 0.f;
	double CurrentEnqueuedAtSeconds = -1.0;
	ELDToastStyle CurrentStyle = ELDToastStyle::Normal;
	// 刚播完一条的去重尾巴：同文案短时间内再来不重播。
	FString LastFinishedDedupeKey;
	ELDToastStyle LastFinishedStyle = ELDToastStyle::Normal;
	double LastFinishedAtSeconds = -1.0;
	bool bShowing = false;   // 有当前条在播（含淡出段；挂起隐藏仍算播出中）
	bool bFading = false;    // 当前条已进入淡出段
	bool bSuspended = false; // 流程层打开时挂起（HUD 转发）
	float CurrentOpacity = 1.f;

	FTimerHandle HoldTimer;
	FTimerHandle FadeTimer;
};

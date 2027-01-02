#pragma once
#include "CoreMinimal.h"
#include "Blueprint/UserWidget.h"
#include "UI/LDUICommon.h"
#include "TimerManager.h"
#include "LDCompassWidget.generated.h"

class UBorder;
class UCanvasPanel;
class UTextBlock;
class ALDCampfire;
class ALDZoneStronghold;

// 顶部指南针条（横屏顶中，900×44 设计单位，纯 C++ UMG）。
// 补小地图之外的快速定向：不用开图就知道朝哪走、营地在哪个
// 方向还有多远。默认均衡档打开就能看到（无贴图 C++ 兜底，
// 灰黄低饱和末世配色沿 LDUICommon.h）。
//
// 显示口径：
// - 方位刻度随玩家朝向滚动：可见跨度 VisibleSpanDegrees
//   （默认 120°，即正前方 ±60°），每 15° 一小刻度，45° 处
//   标方位字 北/东北/东/东南/南/西南/西/西北（正方位纸黄
//   大字、斜方位灰黄小字），条顶中央锈橙小三角为当前朝向
//   准星。UE Yaw 口径与小地图一致：0=世界+X（北），俯视
//   顺时针为正（东=90°）。
// - 营地篝火标记：锈橙小三角落在刻度行，方位超出可见跨度
//   时钳到条端（变暗），转身方向始终可读；距离 >15m 时
//   三角上方标米数（如「123m」），≤15m 隐藏距离防刷屏
//   （已在营地附近，不需要数字）。多座篝火时取最近一座未
//   陷落的（优先点燃的，其次熄灭的，陷落的不标）；无篝火
//   时不画标记、不标距离。
// - 七区据点小标记（可关 bShowStrongholdMarkers）：只标未
//   清剿区（ShouldSpawnInfected），锈红小菱形点落在刻度行，
//   无距离数字；方位超出可见跨度直接隐藏不钳边——七个点
//   全钳到端上只会挤成一团，篝火一个钳边足够定向。已清剿
//   区不标（小地图上已有苔绿勾，指南针只留危险方向）。
//
// 刷新模型（手机口径）：无常驻 Tick。0.1s 重复定时器
// （10Hz，与 HUD 脏轮询同频）读玩家 Pawn 位置 +
// ControlRotation Yaw 重算刻度/标记偏移；朝向/位置/标记
// 状态都没实质变化时脏检查提前返回，不重排文本、不重绘。
// 篝火/据点 Actor 只在标记刷新时低频查找（默认 1Hz
// TActorIterator 遍历两类、缓存弱指针），10Hz 拍只读缓存
// 弱指针的位置/状态，绝不每拍遍历全场。挂起/隐藏时定时
// 器拍直接早退（零排版零绘制）；世界暂停时定时器本身随
// 世界时间冻结。无 Pawn（主菜单/死亡观战）时只滚刻度、
// 隐藏标记，不报错。
//
// 位置（HUD 负责落位，本控件不自落位）：顶中锚 (0.5,0)
// align(0.5,0)，尺寸 CompassWidth×CompassHeight（900×44），
// 占顶中纵向排布的最上槽（y=SafeTop 起）；天数文本及其下
// 引导条/Toast/Boss 血条整体下移 CompassHeight+GapBelow-
// Compass（48）——集成时这四处公式各加这一项，下缘最深的
// Boss 血条约 372+48=420，仍远在右下战斗簇上缘（约 792）
// 与底中物品栏之上。不压左上生存簇（900 宽居中，标准档
// x≈936~1836，生存簇右缘约 516、小地图左缘约 2416）、
// 不压右上小地图/任务追踪、底中物品栏与战斗常驻区。
// 根控件 HitTestInvisible，纯展示不挡视角滑动与战斗按钮。
// 不弹窗、无锁帧提示（静默口径）。
//
// 显隐接口（集成线调用）：SetCompassVisible(false) 或
// HideCompass() 隐藏、SetCompassVisible(true)/ShowCompass()
// 恢复；SetSuspended(true) 为暂停/主菜单/死亡流程层打开时
// 的挂起隐藏（与 Toast/引导条同口径，HUD 在既有轮询里转
// 发）。两者任一为隐藏即 Collapsed 不占屏，恢复时立即刷
// 一拍不留旧朝向。
//
// 构建方式：纯 C++ 兜底（CanvasPanel 根 + 半透明炭黑底 +
// 8 个方位字文本池 + 距离文本，刻度/准星/标记在
// NativePaint 线描，与小地图同做法）。WBP 子类可选绑定
// CompassCanvas(CanvasPanel)/CompassBorder(Border) 换底图；
// 方位字池由 C++ 往 CompassCanvas 里加（绑了 Canvas 就用
// 它，没绑且无根控件时 C++ 自建整套）。
// ⚠️ 未编译验证（本机无 UE 环境），真机未验。
UCLASS(Blueprintable)
class LASTDAWN_API ULDCompassWidget : public UUserWidget
{
	GENERATED_BODY()
public:
	// HUD 落位尺寸（设计单位）：顶中 900×44，不进 LDUILayout
	// 规格表，尺寸收在本控件头文件（与 Toast/引导条同口径）。
	static constexpr float CompassWidth = 900.f;
	static constexpr float CompassHeight = 44.f;
	// 指南针下缘与天数文本上缘的间隙，HUD 落位下移公式用。
	static constexpr float GapBelowCompass = 4.f;

	// 朝向/标记偏移刷新间隔（秒）：0.1s=10Hz。只读 Pawn 位姿
	// 与缓存弱指针，脏检查挡掉无变化拍。别调小（手机口径）。
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "LastDawn|UI",
		meta = (ClampMin = "0.05"))
	float RefreshIntervalSeconds = 0.1f;

	// 篝火/据点 Actor 低频查找间隔（秒）：1Hz 遍历两类 Actor
	// 重建弱指针缓存（篝火通常 1 座、据点七区各一，开销可
	// 忽略）；状态变化（熄灭/清剿）最迟 1 秒反映到条上。
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "LastDawn|UI",
		meta = (ClampMin = "0.5"))
	float MarkerRefreshIntervalSeconds = 1.0f;

	// 可见方位跨度（度）：条宽映射这么多度，默认 120°（±60°）。
	// 太小转身时方位字跳得快、太大刻度挤；60~180 钳制。
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "LastDawn|UI",
		meta = (ClampMin = "60.0", ClampMax = "180.0"))
	float VisibleSpanDegrees = 120.f;

	// 篝火距离显示门槛（米）：距离大于此值才标米数，近了
	// 隐藏防刷屏。默认 15m（营地篝火暖光/安全区半径量级）。
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "LastDawn|UI",
		meta = (ClampMin = "0.0"))
	float CampfireDistanceMinMeters = 15.f;

	// 是否显示未清剿据点小点。关掉则只剩方位+篝火，最清爽。
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "LastDawn|UI")
	bool bShowStrongholdMarkers = true;

	// 方位字字号（设计单位）：正方位/斜方位两档，距离数字
	// 一档。WBP 换底图不影响这三档（文本池恒由 C++ 建）。
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "LastDawn|UI")
	float CardinalFontSize = 32.f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "LastDawn|UI")
	float IntercardinalFontSize = 26.f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "LastDawn|UI")
	float DistanceFontSize = 22.f;

	// 显隐（HUD 集成调用）：false 时 Collapsed 不占屏、刷新
	// 拍早退；true 时立即刷一拍再显示，不留旧朝向一帧。
	UFUNCTION(BlueprintCallable, Category = "LastDawn|UI")
	void SetCompassVisible(bool bInVisible);

	UFUNCTION(BlueprintCallable, Category = "LastDawn|UI")
	void ShowCompass() { SetCompassVisible(true); }

	UFUNCTION(BlueprintCallable, Category = "LastDawn|UI")
	void HideCompass() { SetCompassVisible(false); }

	// 主菜单/暂停/死亡流程层打开时挂起隐藏，关闭后恢复。
	// 与 SetCompassVisible 独立叠加：任一隐藏即不显示，恢复
	// 需两者都放行。HUD 在既有 10Hz 脏轮询里转发
	// IsGameFlowOpen，不新增 Tick（与 Toast 同口径）。
	UFUNCTION(BlueprintCallable, Category = "LastDawn|UI")
	void SetSuspended(bool bInSuspended);

	// 当前是否实际显示（可见开关开且未挂起），验收/调试用。
	UFUNCTION(BlueprintPure, Category = "LastDawn|UI")
	bool IsCompassShowing() const { return bUserVisible && !bSuspended; }

	// 最近一拍缓存的玩家朝向 Yaw（度），验收/调试用。
	UFUNCTION(BlueprintPure, Category = "LastDawn|UI")
	float GetCachedYawDegrees() const { return CachedYaw; }

	// 当前篝火标记距离（米）；无篝火/无 Pawn 时 -1。
	UFUNCTION(BlueprintPure, Category = "LastDawn|UI")
	float GetCampfireDistanceMeters() const { return CachedCampfireDistanceMeters; }

	// 立即刷一拍（朝向+标记偏移；标记 Actor 查找仍走低频
	// 节流）。读档/传送后游戏侧想立刻对齐时调，平时不用。
	UFUNCTION(BlueprintCallable, Category = "LastDawn|UI")
	void RefreshCompass();

protected:
	virtual void NativeConstruct() override;
	virtual void NativeDestruct() override;
	virtual int32 NativePaint(const FPaintArgs& Args, const FGeometry& AllottedGeometry,
		const FSlateRect& MyCullingRect, FSlateWindowElementList& OutDrawElements,
		int32 LayerId, const FWidgetStyle& InWidgetStyle, bool bParentEnabled) const override;

	UPROPERTY(meta = (BindWidgetOptional)) TObjectPtr<UCanvasPanel> CompassCanvas;
	UPROPERTY(meta = (BindWidgetOptional)) TObjectPtr<UBorder> CompassBorder;

private:
	// 一枚据点小点的绘制缓存：只存相对朝向的方位偏移（度），
	// NativePaint 只读缓存、不碰世界。纯 C++ 结构，不反射。
	struct FStrongholdDot
	{
		float OffsetDegrees = 0.f; // 相对玩家朝向，右正左负
	};

	void BuildFallbackIfNeeded();
	// 按 bUserVisible/bSuspended 落根显隐（HitTestInvisible/
	// Collapsed）。
	void ApplyVisibility();
	// 刷新实际执行体：读位姿、算偏移、脏检查、落文本池位置
	// 并失效重绘。bForce 时跳过脏检查（显隐恢复/手动刷新）。
	void RefreshNow(bool bForce);
	// 标记 Actor 低频查找（节流内直接返回）：遍历篝火挑最近
	// 未陷落一座、遍历据点收未清剿的，缓存弱指针。玩家位置
	// 用于挑最近篝火，无 Pawn 时保留旧缓存等下一拍。
	void RefreshMarkerActorsIfDue(const FVector& PlayerLocation, bool bHasPlayer);
	// 方位字文本池落位：按 CachedYaw 把 8 个方位字摆到刻度
	// 上，超出可见跨度的隐藏，近条端淡出。
	void LayoutDirectionLabels(float Width);
	// 距离文本落位/显隐：>门槛才显示，居中压在篝火三角上方。
	void LayoutDistanceText(float Width);

	UFUNCTION() void HandleRefreshTimer();

	// 方位字文本池（北/东北/东/东南/南/西南/西/西北，固定
	// 文案建一次，刷新只改位置/透明度/显隐，不 SetText）。
	UPROPERTY() TArray<TObjectPtr<UTextBlock>> DirectionLabels;
	UPROPERTY() TObjectPtr<UTextBlock> DistanceText;

	// 标记弱指针缓存（1Hz 重建，10Hz 拍只读位置/状态）。
	TWeakObjectPtr<ALDCampfire> CachedCampfire;
	// 遗物包标记缓存（1Hz 节流查询 GetActiveMarkerInfo 更新，
	// 10Hz 拍只读位置算方位偏移；无包 bHasDeathCache=false）。
	bool bCachedDeathCacheValid = false;
	FVector CachedDeathCacheLocation = FVector::ZeroVector;
	TArray<TWeakObjectPtr<ALDZoneStronghold>> CachedStrongholds;
	double LastMarkerRefreshTime = -1.0; // 负值=从未查找，首拍立即找

	// 绘制缓存（RefreshNow 算、NativePaint 读）。
	float CachedYaw = 0.f;
	FVector CachedPlayerLocation = FVector(FLT_MAX, FLT_MAX, 0.f);
	bool bHasCampfireMarker = false;
	bool bHasDeathCacheMarker = false;
	float CachedDeathCacheOffsetDegrees = 0.f; // 相对朝向，右正左负，未钳边
	float LastDrawnDeathCacheOffset = FLT_MAX;
	bool bLastDrawnHasDeathCache = false;
	float CachedCampfireOffsetDegrees = 0.f; // 相对朝向，右正左负，未钳边
	bool bCachedCampfireLit = false;
	float CachedCampfireDistanceMeters = -1.f;
	TArray<FStrongholdDot> CachedStrongholdDots;
	// 脏检查签名：上次真正落过文本/重绘时的关键量量化值。
	float LastDrawnYaw = FLT_MAX;
	float LastDrawnCampfireOffset = FLT_MAX;
	int32 LastDrawnDistanceMeters = -2;
	int32 LastDrawnDotCount = -1;
	bool bLastDrawnHasCampfire = false;
	bool bLastDrawnCampfireLit = false;
	float LastDrawnWidth = -1.f; // 条宽变化（分辨率/紧凑档）也要重排

	bool bUserVisible = true;
	bool bSuspended = false;
	FTimerHandle RefreshTimer;
};

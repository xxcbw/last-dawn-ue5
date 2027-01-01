#pragma once
#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "Systems/LDItemTypes.h" // FLDItemAmount（救援奖励清单）
#include "TimerManager.h"
#include "LDDistressSignal.generated.h"

class UBoxComponent;
class USceneComponent;
class UStaticMeshComponent;
class UMaterialInstanceDynamic;
class ALDDayNightCycle;
class ALDBloodMoonManager;
class ALDZoneStronghold;
class ALDDistressSignal;

// 求救事件阶段：Idle 待机排期 -> Active 信号已发出（幸存者
// 被围困、限时救援）-> 救援成功/超时/幸存者死亡回 Idle。
// 同一时间至多 1 个、每日至多 1 次（见类注释）。
UENUM(BlueprintType)
enum class ELDDistressPhase : uint8
{
	Idle,   // 无事件：Actor 隐藏，只跑低频排期检查定时器
	Active  // 求救进行中：幸存者可见、地图标记上图、限时倒计时
};

// 事件结果（OnDistressFinished 参数）：救援成功 / 超时未到 /
// 幸存者死亡。失败无惩罚（不扣资源、不降声望），只 Toast 明说。
UENUM(BlueprintType)
enum class ELDDistressResult : uint8
{
	Rescued,
	TimedOut,
	SurvivorDied
};

// 事件消息（收到信号/救援成功/失败的中文短句）：集成方订阅后转
// HUD 既有单槽 Toast（ShowToast Normal，不弹窗，与空投/成就
// 消息同通道）。本类只拼文案不碰 HUD；未绑定时消息只落日志，
// 不静默吞掉（见 .cpp BroadcastMessage）。
DECLARE_DYNAMIC_MULTICAST_DELEGATE_TwoParams(FOnLDDistressMessage, ALDDistressSignal*, Event, FText, Message);
// 无线电日志行：ULDRadioLogWidget 现无追加数据入口（RefreshAll
// 按游戏状态现生成日志行，见 UI/LDRadioLogWidget.h），故预留
// 本委托——集成方（HUD）订阅后把日志行存入电台面板数据源，
// 或待电台面板补 AppendLogEntry 后在此转接。未绑定时日志行
// 只落 UE_LOG，不假装已写入面板。
DECLARE_DYNAMIC_MULTICAST_DELEGATE_TwoParams(FOnLDDistressRadioLog, ALDDistressSignal*, Event, FText, LogLine);
// 阶段变化：HUD 边缘标记等后续批次听这个显隐，不用轮询
// GetPhase（小地图标记走静态查询口，不依赖本委托）。
DECLARE_DYNAMIC_MULTICAST_DELEGATE_TwoParams(FOnLDDistressPhaseChanged, ALDDistressSignal*, Event, ELDDistressPhase, Phase);
// 救援奖励请求：救援成功那一刻广播，集成方逐项查背包
// CapacityFor 后 AddItem 入包、再回调 ConsumeReward 扣待发
// 清单——满包/超重装不下的部分留在待发清单里不吞，玩家
// 腾包后对幸存者再交互（或集成方在背包变化时）补发，直到
// 领完或事件收尾窗口结束（见 RewardClaimSeconds）。未绑定
// 监听时奖励留在待发清单并打警告日志（本类不直接碰背包，
// 与空投 OnLootRequested 同口径）。
DECLARE_DYNAMIC_MULTICAST_DELEGATE_TwoParams(FOnLDDistressRewardRequested, ALDDistressSignal*, Event, AActor*, Interactor);
// 事件结束：结果 + 所在区。集成方转成就/统计用（本类不直接
// 碰成就组件，与空投 OnLootEmptied 同口径）。
DECLARE_DYNAMIC_MULTICAST_DELEGATE_ThreeParams(FOnLDDistressFinished, ALDDistressSignal*, Event, ELDDistressResult, Result, FName, ZoneId);

// ============================================================================
// 无线电求救事件（白天随机时段、七区之一幸存者被围困求救；
// 末世生存对标《明日之后》救援类随机事件，只借玩法不抄素材）
// - 形态：关卡里只摆一个本 Actor，它同时是调度器与幸存者
//   本体——待机隐藏在锚点，事件触发时瞬移到目标区信号点
//   显示幸存者拼装件，结束再隐藏。单 Actor 复用保证同一
//   时间至多 1 个事件（不生成/销毁调度器、不走对象池）；
//   误摆第二个时后 BeginPlay 的那个自动停用并警告（同世界
//   单例守卫，同空投口径）。
// - 触发口径：白天随机时段（默认游戏时 8:00~16:00 窗口内
//   低频检查掷骰、15:00 后保底触发，保证白天有事件又不
//   固定时刻）、每日至多 1 次、血月日不触发（血月日查
//   ALDBloodMoonManager::IsBloodMoonDay；关卡无血月管理器
//   时按非血月处理并只警告一次——血月判定缺失不该把整个
//   事件系统关掉，与空投无昼夜系统「状态未知不猜、顺延」
//   不同：昼夜是触发前提，血月只是排除项）。无昼夜系统
//   时不猜白天、顺延检查并只警告一次（同空投口径）。
// - 信号点：七区据点（ALDZoneStronghold，ZoneId 非空）中
//   随机一区，据点圆心附近偏移落点（地面射线贴地）。已
//   清剿区也可触发（幸存者路过被围，与据点清剿状态无关；
//   围困怪由生成回调刷，不注册进据点、不影响清剿判定）。
//   关卡里没有据点时不触发、顺延检查并只警告一次。
// - 围困怪：ALDSpawnDirector 无公开的「指定点刷怪」接口
//   （SpawnInfectedAt 为 private），本类不自己 Spawn 感染者
//   绕过对象池——预留生成回调 SetBesiegerSpawnCallback，
//   集成方接 SpawnDirector 新增公开口或对象池 Acquire 后
//   返回刷出的 Actor 数组。回调未接时事件照常进行（幸存者
//   持续掉血、限时照走），救援只能靠到场交互，日志警告
//   一次；清围判定只认回调返回的怪（见 .cpp）。
// - 救援判定：限时默认 240s（真实时间）。玩家到场清掉全部
//   围困怪（且玩家在信号点 ClearCheckRadius 内，防环境击杀
//   隔空判成功）或与幸存者交互（Interact，射线命中 HitBox）
//   即成功；超时或幸存者血量归零失败。幸存者血量为本类
//   内部数值（不挂生存组件、不进存档）：围困怪存活期间按
//   比例持续掉血，逼玩家赶路而非挂机等清围。
// - 奖励（二选一已定：营地人口 +1，不走游商声望——声望是
//   交易专属口径，救援涨交易声望语义不对）：旧世币+材料包
//   走 OnRewardRequested 委托入包（满包溢出留待发清单不
//   吞，见上）；人口走 ULDCampPopulationComponent 既有接口
//   ——救援成功时在营地生成一名常驻居民 Actor（占位拼装
//   件+ULDCampNpcComponent，唯一 NpcId NPC_RESCUED_<天>_<序>）
//   由其自动注册进登记簿，人口 +1 随登记簿重算写入
//   camp_population。居民随存档 v32 落盘（WorldData.
//   CampResidents，见 Docs/CampResidents.md）：读档按存档
//   重建居民 Actor、人口与实体对齐，不再回落。
// - 地图标记：小地图信号标记走静态查询口
//   GetActiveSignalInfo（同遗物包 GetActiveMarkerInfo 口径），
//   搭小地图既有 ≤2Hz 节流刷新，事件结束自动消失；大地图
//   内嵌小地图控件同享。发现即上图（信号是广播的，不做
//   走近发现）。
// - 存档：事件态不进存档（与酸雨/空投一致，分钟级事件态）。
//   防读档刷：触发当日即把天数写入剧情计数器
//   distress_last_day（ULDStoryComponent::SetCounter，随
//   FLDStorySaveData.Counters 既有结构落盘，不升存档版本、
//   不改存档结构，与 npc_dead_<Id> 同套路）；读档后当日
//   计数器已是当日则不再触发。拿不到 Story 组件时只靠
//   内存锚点防同日重复并警告（读档防刷失效，如实标注）。
//   居民本体另走 v32 CampResidents 数组（上条），事件态
//   本身仍不进存档。
// - 手机架构：不开 Tick。排期检查 30s 一拍、事件进行期
//   1s 一拍（掉血/清围判定/幸存者挥手脉动），待机期除
//   30s 检查外零常驻开销；选点只在触发那一拍遍历据点
//   （至多七个）。战斗按钮/物品栏布局不受影响，Toast 走
//   既有单槽 Normal、不弹窗。
// - 占位视觉不是白膜：引擎基础形程序化拼装+末世色染色
//   ——正常人类幸存者（暖色夹克躯干+肤色头+深色裤腿，
//   与感染者明显区分，不做僵尸样）+信号橙地面标记环+
//   举手求救姿态（单臂上举，1s 拍脉动摆动）。正式 CC0
//   人物模型批次替换拼装件，数值/交互口径不变。拼装件
//   无碰撞、不投阴影（默认均衡档阴影预算留给建筑/角色）。
// ⚠️ 未编译验证（本机无 UE 环境），数值均为骨架值待真机手玩调。
// ============================================================================
UCLASS(Blueprintable)
class LASTDAWN_API ALDDistressSignal : public AActor
{
	GENERATED_BODY()
public:
	ALDDistressSignal();
	virtual void BeginPlay() override;
	virtual void EndPlay(const EEndPlayReason::Type EndPlayReason) override;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Distress")
	USceneComponent* Root = nullptr;
	// 幸存者组（躯干/头/双臂/双腿拼装件，构造期建好，
	// BeginPlay 定形染色）；待机隐藏，事件期显示
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Distress")
	USceneComponent* SurvivorGroup = nullptr;
	// 地面标记组（信号橙圆环+内圈）：事件期显示，指引落点
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Distress")
	USceneComponent* MarkerGroup = nullptr;
	// 全部拼装件（构造期建，BeginPlay 按件定形染色；蓝图已给
	// 某件指定网格时不覆盖该件）。无碰撞、不投阴影。
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Distress")
	TArray<UStaticMeshComponent*> Parts;
	// 交互/阻挡盒（罩住幸存者）：Visibility 供 Interact 射线
	// 命中、Pawn 防穿模；不挡感染者/战斗射线（幸存者不是
	// 掩体，同空投箱口径）。待机期关碰撞，事件期开启。
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Distress")
	UBoxComponent* HitBox = nullptr;

	// 总开关：关时不排期、不触发（ForceStartEventNow 也拒绝）；
	// 运行时关停不打断进行中的一轮（本轮走完后不再排期）
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Distress")
	bool bEnabled = true;
	// 触发窗口（游戏时）：白天随机时段。默认 8:00~16:00——
	// 黎明 6:00 后给玩家留出晨间整备，16:00 后不再新发信号
	// （240s 限时+赶路不该把玩家拖进夜里，入夜 19:00）
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Distress|Schedule",
		meta = (ClampMin = "0.0", ClampMax = "24.0"))
	float WindowStartHour = 8.f;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Distress|Schedule",
		meta = (ClampMin = "0.0", ClampMax = "24.0"))
	float WindowEndHour = 16.f;
	// 保底触发时刻（游戏时）：窗口内一直没掷中时，到了这个
	// 时刻当日必触发（仍受每日一次/血月日约束）。默认 15:00，
	// 留 1 游戏时（约 50s 真实时间）+240s 限时赶在入夜前收尾
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Distress|Schedule",
		meta = (ClampMin = "0.0", ClampMax = "24.0"))
	float GuaranteedHour = 15.f;
	// 排期检查间隔（秒，真实时间）：30s 一拍读昼夜/掷骰，
	// 待机期唯一常驻开销（手机省电口径，别调小）
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Distress|Schedule",
		meta = (ClampMin = "5.0"))
	float ScheduleCheckSeconds = 30.f;
	// 每次检查的触发概率（窗口内、未到保底时刻）：窗口
	// 8 游戏时≈400s 真实时间≈13 拍，0.12/拍约 81% 在保底
	// 前触发，触发时刻在白天内自然散开
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Distress|Schedule",
		meta = (ClampMin = "0.0", ClampMax = "1.0"))
	float TriggerChancePerCheck = 0.12f;
	// 救援限时（秒，真实时间）：信号发出起算，超时失败。
	// 默认 240s——七区距营地最远约 116m（尘幕之心），步行
	// 赶路+清围留足余量，又不至于拖到入夜
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Distress|Event",
		meta = (ClampMin = "10.0"))
	float RescueSeconds = 240.f;
	// 围困怪数量区间（生成回调按此刷；随天数微涨见 .cpp：
	// 每 3 天 +1，上限 BesiegerCountMax）
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Distress|Event",
		meta = (ClampMin = "1"))
	int32 BesiegerCountMin = 3;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Distress|Event",
		meta = (ClampMin = "1"))
	int32 BesiegerCountMax = 6;
	// 幸存者血量与掉血速率：满围困时 DrainPerSecond 全额
	// 掉血（默认 120 血、0.6/s≈200s 归零，早于 240s 超时
	// ——置之不理先死人再超时，失败文案分得清）；围困怪
	// 被清掉一部分后按存活比例减速，清围本身就是续命
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Distress|Event",
		meta = (ClampMin = "1.0"))
	float SurvivorMaxHealth = 120.f;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Distress|Event",
		meta = (ClampMin = "0.0"))
	float SurvivorDrainPerSecond = 0.6f;
	// 清围判成功时玩家须在信号点此半径内（cm）：防围困怪被
	// 环境因素（陷阱/其他怪）隔空清完、玩家没到场也判救援
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Distress|Event",
		meta = (ClampMin = "0.0"))
	float ClearCheckRadius = 3000.f; // 30m
	// 信号点距据点圆心的偏移半径（cm）：圆心附近随机落点，
	// 不正压据点中心（预置怪/建筑占位），也不出区太远
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Distress|Event",
		meta = (ClampMin = "0.0"))
	float SignalOffsetRadius = 800.f; // 8m
	// 交互距离（cm，与主角 InteractRange 350、搜刮点对齐）
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Distress",
		meta = (ClampMin = "0.0"))
	float InteractRange = 350.f;
	// 救援成功后待发奖励的补领窗口（秒）：满包没领完时幸存者
	// 留在原地等玩家腾包再交互，窗口结束未领部分随事件收尾
	// 消失（已入包的不受影响）；领完立即收尾不等窗口
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Distress|Reward",
		meta = (ClampMin = "0.0"))
	float RewardClaimSeconds = 120.f;
	// 营地中心（救援成功后居民生成点基准，与刷怪导演/空投
	// CampCenter 同一组值：默认原点=篝火；集成时关卡脚本
	// 显式写同一组，见 Docs/DistressSignal.md）
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Distress|Reward")
	FVector CampCenter = FVector::ZeroVector;
	// 自定义奖励表：非空时覆盖默认表（旧世币+材料包，见
	// DefaultRewardTable）；ItemId 须已在物品表登记
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Distress|Reward")
	TArray<FLDItemAmount> RewardTable;

	UPROPERTY(BlueprintAssignable, Category = "Distress")
	FOnLDDistressMessage OnDistressMessage;
	UPROPERTY(BlueprintAssignable, Category = "Distress")
	FOnLDDistressRadioLog OnRadioLogEntry;
	UPROPERTY(BlueprintAssignable, Category = "Distress")
	FOnLDDistressPhaseChanged OnPhaseChanged;
	UPROPERTY(BlueprintAssignable, Category = "Distress")
	FOnLDDistressRewardRequested OnRewardRequested;
	UPROPERTY(BlueprintAssignable, Category = "Distress")
	FOnLDDistressFinished OnDistressFinished;

	// 围困怪生成回调（集成方接线，见类注释）：参数为信号点
	// 与期望数量，返回实际刷出的感染者 Actor 数组（须走
	// SpawnDirector/对象池，不得绕过池直接 Spawn——池化怪
	// 回收后本类靠弱指针+存活判定识别，不持有所有权）。
	// 未设置时事件照常进行但无围困怪，救援靠交互。
	void SetBesiegerSpawnCallback(
		TFunction<TArray<AActor*>(const FVector& SignalLocation, int32 Count)> InCallback)
	{
		BesiegerSpawnCallback = MoveTemp(InCallback);
	}

	// 统一交互入口（主角 Interact 射线命中 HitBox 时调用，
	// 与搜刮点/空投同签名；Interactor 传空按玩家 Pawn 算距离）。
	// 事件进行中交互=救援成功（发奖励+人口+1）；奖励补领
	// 窗口内交互=再广播 OnRewardRequested 补发剩余。待机期/
	// 超距返回 false 无动作，状态看 GetInteractPrompt。
	UFUNCTION(BlueprintCallable, Category = "Distress|Interact")
	bool Interact(AActor* Interactor);
	// HUD 交互提示文案（事件期「救援幸存者」、补领期「领取
	// 剩余物资」等）；文案暂为中文直写，未接本地化表
	UFUNCTION(BlueprintPure, Category = "Distress|Interact")
	FText GetInteractPrompt() const;

	UFUNCTION(BlueprintPure, Category = "Distress")
	ELDDistressPhase GetPhase() const { return Phase; }
	// 事件进行中（信号已发出未结束；同一时间至多一个的判定
	// 口径，集成方/HUD 标记用）。奖励补领窗口不算进行中
	// （救援已成功，地图标记已撤）。
	UFUNCTION(BlueprintPure, Category = "Distress")
	bool IsActive() const { return Phase == ELDDistressPhase::Active; }
	// 某天是否已发过求救信号占当日名额（仿尸潮
	// HasMigrationOnDay 同名口）：查剧情计数器
	// distress_last_day 与内存锚点（读档后仍准）；无主
	// 实例返回 false。天气预报今日 DoneToday 判定用。
	static bool HasDistressOnDay(int32 Day);
	// 本轮信号点（地面点，Idle 时为上一轮信号点/初始位置）
	UFUNCTION(BlueprintPure, Category = "Distress")
	FVector GetSignalLocation() const { return GetActorLocation(); }
	// 本轮所在区 ZoneId（Idle 时为上一轮/NAME_None）
	UFUNCTION(BlueprintPure, Category = "Distress")
	FName GetSignalZoneId() const { return SignalZoneId; }
	// 救援剩余秒数（非 Active 时 0；提示/调试用）
	UFUNCTION(BlueprintPure, Category = "Distress")
	float GetRescueRemainingSeconds() const;
	// 幸存者当前血量占比 0~1（提示文案/调试用；非 Active 为 1）
	UFUNCTION(BlueprintPure, Category = "Distress")
	float GetSurvivorHealth01() const;
	// 待发奖励快照（集成方逐项查容量入包用；救援成功后生成）
	UFUNCTION(BlueprintPure, Category = "Distress")
	TArray<FLDItemAmount> GetPendingReward() const { return PendingReward; }
	// 扣待发奖励：集成方确认已入包 Count 件后调用，返回实际
	// 扣除件数（待发不足时只扣现有的，防串账）。扣到空自动
	// 收尾（幸存者离开、回 Idle）；部分扣除剩余留待补领。
	// 本函数不入包，入包在集成方。
	UFUNCTION(BlueprintCallable, Category = "Distress")
	int32 ConsumeReward(FName ItemId, int32 Count);
	// 立即触发一轮求救（跳过排期窗口/每日一次/血月日判定，
	// 仍走选区/刷围困怪/限时全流程）：调试/自动化验证/剧情
	// 脚本用，正常玩法不走这里。已有事件进行中或
	// bEnabled=false 或无据点可选返回 false 不打断现轮。
	// 注意：Force 触发同样写当日锚点（防调试触发后当日再
	// 自然触发双开），见 .cpp。
	UFUNCTION(BlueprintCallable, Category = "Distress")
	bool ForceStartEventNow();

	// 小地图信号标记静态查询口（同遗物包 GetActiveMarkerInfo
	// 口径）：有事件进行中时写出信号点与所在区返回 true。
	// 小地图在既有 ≤2Hz 节流刷新里调用，不遍历全场、不新增
	// 定时器；事件结束返回 false，标记下一拍自动消失。
	static bool GetActiveSignalInfo(FVector& OutLocation, FName& OutZoneId);

	// 默认奖励表（RewardTable 为空时用；静态供关卡脚本/文档
	// 核对与自动化验证读表）：旧世币+材料包，量级对标每日
	// 委托一轮（骨架值待真机手玩调）
	static TArray<FLDItemAmount> DefaultRewardTable();
	// 区显示名（Toast/日志文案用，与关卡脚本七区名单一致；
	// 未知 ZoneId 回退 Id 本身，不编造地名）
	static FText ZoneDisplayName(FName ZoneId);

private:
	// 排期检查一拍（待机期 ScheduleCheckSeconds 循环）：查
	// 窗口/每日一次/血月日，满足且掷中（或到保底时刻）则
	// 开一轮；条件不满足静默等下一拍（不重掷整段间隔）
	void HandleScheduleCheck();
	// 开一轮：选区选点、写当日锚点（防刷）、瞬移到信号点、
	// 刷围困怪、起限时与 1s 事件拍、广播信号消息+日志行。
	// 选区失败返回 false 且不改变当前状态、不写锚点（调用方
	// 等下一拍重试，当日名额不因选点失败被吞）
	bool BeginEvent();
	// 选区选点：七区据点随机一区、圆心偏移+地面射线贴地。
	// 成功写 OutZoneId/OutLocation 返回 true；无据点返回 false
	bool PickSignalLocation(FName& OutZoneId, FVector& OutLocation);
	// 事件拍（仅 Active 期 1s 一拍）：幸存者掉血、清围判定、
	// 举手脉动。限时超时走独立一次性定时器，不在本拍判
	void EventStep();
	// 限时到：救援超时失败收尾
	void HandleRescueExpired();
	// 救援成功：发奖励请求、人口+1（生成营地居民）、广播
	// 成功消息+日志行；待发奖励未领完时进补领窗口（幸存者
	// 留原地、标记撤下），领完/窗口结束收尾
	void HandleRescued(AActor* Interactor);
	// 事件失败（超时/幸存者死亡）：广播失败消息+日志行后
	// 收尾。无惩罚；围困怪留在原地成环境压力（生命周期归
	// 生成方，本类只停止跟踪）
	void HandleFailed(ELDDistressResult Result);
	// 一轮结束：隐藏 Actor、清围困怪跟踪/待发奖励/定时器、
	// 回 Idle（排期检查定时器常驻待机，不在此重启）
	void FinishEvent();
	// 阶段切换统一入口：改 Phase + 广播 OnPhaseChanged
	void SetPhase(ELDDistressPhase NewPhase);
	// 事件消息广播：有监听走委托（集成方转 Toast），无监听
	// 落日志（消息不静默吞，集成未接线时日志可见全流程）
	void BroadcastMessage(const FText& Message);
	// 无线电日志行广播：有监听走委托（集成方存电台数据源），
	// 无监听落日志（见 OnRadioLogEntry 注释）
	void BroadcastRadioLog(const FText& LogLine);
	// 当日锚点读写（防读档刷）：优先剧情计数器
	// distress_last_day（随存档落盘），拿不到 Story 时退回
	// 内存锚点 LastDistressDayMemory。读：返回最近触发天数
	// （0=从未）；写：触发时记当日
	int32 ReadLastDistressDay();
	void WriteLastDistressDay(int32 DayCount);
	// 营地居民生成（人口+1 落地）：在 CampCenter 附近落点、
	// 生成防撞唯一 NpcId 后走登记簿共用生成口
	// SpawnRescuedResidentActor（与读档重建同口径）；居民
	// 随 v32 存档落盘。登记簿未就绪时居民照常生成、组件
	// 自带重试注册（见 LDCampPopulationComponent）
	void SpawnCampResident(int32 DayCount);
	// 昼夜/血月系统弱引用解析（失效后下次检查重试；找不到
	// 只警告一次，见类注释口径）
	ALDDayNightCycle* ResolveDayNight();
	ALDBloodMoonManager* ResolveBloodMoon();
	// 程序化拼装外形（引擎基础形+染色，BeginPlay 一次；蓝图
	// 已给拼装件指定网格时不覆盖该件）
	void EnsureVisuals();
	// 占位色写入（动态材质实例 Color/BaseColor/Tint 同名
	// 参数，与空投/搜刮点占位色同口径；无 MID 时静默）
	void ApplyPlaceholderTint(UMaterialInstanceDynamic*& Mid,
		UStaticMeshComponent* MeshComp, const FLinearColor& Color);
	// 按阶段刷新显隐与 HitBox 碰撞（阶段切换/收尾/补领期调用）
	void RefreshPhaseVisuals();

	ELDDistressPhase Phase = ELDDistressPhase::Idle;
	// 本轮所在区与触发天数（文案/居民 NpcId/锚点用）
	FName SignalZoneId = NAME_None;
	int32 SignalDayCount = 0;
	// 幸存者当前血量（内部数值，不进存档；BeginEvent 重置满）
	float SurvivorHealth = 0.f;
	// 围困怪跟踪（弱指针：池回收/Destroy 自动失效；存活判定
	// 查生存组件 IsAlive，无生存组件按 Actor 有效算存活）。
	// 初始数量单独记：清围判定要求「刷出过且全清」，回调
	// 未接/刷出 0 只时不靠清围判成功（防开局即成功）
	TArray<TWeakObjectPtr<AActor>> Besiegers;
	int32 BesiegerInitialCount = 0;
	// 待发奖励（救援成功时按奖励表生成；满包剩余留在这里
	// 等补领，窗口结束随收尾清掉）
	TArray<FLDItemAmount> PendingReward;
	// 奖励补领窗口进行中（救援已成功、幸存者留原地等补领；
	// Phase 已回 Idle 但 Actor 仍显示，见 HandleRescued）
	bool bRewardClaimOpen = false;
	// 内存当日锚点（Story 不可用时的退路；Story 可用时以
	// 计数器为准，本值只作同会话快速守卫）
	int32 LastDistressDayMemory = 0;
	// 居民序号（同日多次 Force 调试触发时 NpcId 不重名；
	// 自然触发每日一次，序号主要防调试撞名）
	int32 ResidentSerial = 0;
	bool bIsPrimaryInstance = false;
	bool bDayNightMissingWarned = false;
	bool bBloodMoonMissingWarned = false;
	bool bNoStrongholdWarned = false;
	bool bNoSpawnCallbackWarned = false;
	bool bStoryMissingWarned = false;
	// 举手脉动相位（EventStep 累加，驱动上举臂摆动）
	float VisualPhaseSeconds = 0.f;
	// 上举臂静息姿态（BeginPlay 定形后捕获；脉动绕此摆动，
	// 收尾复位用）
	FRotator RaisedArmRestRotation = FRotator::ZeroRotator;

	TWeakObjectPtr<ALDDayNightCycle> DayNight;
	TWeakObjectPtr<ALDBloodMoonManager> BloodMoon;
	// 占位动态材质（每件一个，缓存复用；UPROPERTY 防 GC）
	UPROPERTY(Transient)
	TArray<UMaterialInstanceDynamic*> PartTintMaterials;
	// 围困怪生成回调（集成方设置，见 SetBesiegerSpawnCallback）
	TFunction<TArray<AActor*>(const FVector&, int32)> BesiegerSpawnCallback;

	FTimerHandle ScheduleTimer;
	FTimerHandle ExpiryTimer;
	FTimerHandle EventStepTimer;
	FTimerHandle ClaimTimer;
};

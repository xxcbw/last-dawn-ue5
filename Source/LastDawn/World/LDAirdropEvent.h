#pragma once
#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "Systems/LDItemTypes.h" // FLDItemAmount（箱内剩余物资/掉落表行）
#include "TimerManager.h"
#include "LDAirdropEvent.generated.h"

class UBoxComponent;
class USceneComponent;
class UStaticMeshComponent;
class UMaterialInstanceDynamic;
class ALDDayNightCycle;
class ALDAirdropEvent;

// 空投阶段：Idle 待机排期 -> Warning 落点标记/烟雾预警 ->
// Descending 补给箱挂伞下降 -> Landed 落地可搜刮（超时或
// 搜空回 Idle 并排下一轮）。同一时刻只存在一轮事件（见类注释）。
UENUM(BlueprintType)
enum class ELDAirdropPhase : uint8
{
	Idle,       // 无空投：Actor 隐藏，只跑排期定时器
	Warning,    // 已选落点：地面标记+信号烟雾可见，箱体未出现
	Descending, // 补给箱挂降落伞下降中，不可搜刮
	Landed      // 已落地：可交互搜刮，超时消失
};

// 掉落表一行：Chance01=1 为必出；Min/Max 为命中时数量区间。
// ItemId 必须已在物品表登记（Systems/LDItemTypes.cpp
// DefaultDefs），未登记的 Id 掷骰时跳过并警告——背包 AddItem
// 对未知物品拒收，留在箱里只会变成永远拿不走的死物（口径同
// World/LDScavengePoint.h 的 FLDScavengeLootEntry）。
USTRUCT(BlueprintType)
struct LASTDAWN_API FLDAirdropLootEntry
{
	GENERATED_BODY()
	UPROPERTY(EditAnywhere, BlueprintReadWrite) FName ItemId = NAME_None;
	UPROPERTY(EditAnywhere, BlueprintReadWrite,
		meta = (ClampMin = "0.0", ClampMax = "1.0")) float Chance01 = 1.f;
	UPROPERTY(EditAnywhere, BlueprintReadWrite,
		meta = (ClampMin = "1")) int32 MinCount = 1;
	UPROPERTY(EditAnywhere, BlueprintReadWrite,
		meta = (ClampMin = "1")) int32 MaxCount = 1;
};

// 搜刮请求：玩家交互且箱内有物资时广播，集成方（主角
// HandleAirdropLootRequested，集成批已接线）逐项查背包
// CapacityFor 后 AddItem 入包、再回调 ConsumeLoot 扣箱内
// 剩余——满包/超重装不下的部分留在箱里不吞（与搜刮点同
// 口径，箱体本身就是暂存，直到超时消失）。未绑定监听时
// Interact 返回 false 无动作（本类不直接碰背包，与
// LDScavengePoint/LDRainCollector 同口径；主角 Interact 分支
// 会先绑再调）。
DECLARE_DYNAMIC_MULTICAST_DELEGATE_TwoParams(FOnLDAirdropLootRequested, ALDAirdropEvent*, Event, AActor*, Interactor);
// 事件消息（预警/落地/超时消失的中文短句）：集成方订阅后转
// HUD 既有单槽 Toast（ShowToast Normal，不弹窗，与成就/伙伴
// 犬消息同通道）。本类只拼文案不碰 HUD；未绑定时消息只落
// 日志，不静默吞掉（见 .cpp BroadcastMessage）。
DECLARE_DYNAMIC_MULTICAST_DELEGATE_TwoParams(FOnLDAirdropMessage, ALDAirdropEvent*, Event, FText, Message);
// 阶段变化：HUD 边缘标记/小地图标记（后续批次）听这个显隐，
// 不用轮询 GetPhase。
DECLARE_DYNAMIC_MULTICAST_DELEGATE_TwoParams(FOnLDAirdropPhaseChanged, ALDAirdropEvent*, Event, ELDAirdropPhase, Phase);
// 箱内物资被搜刮一空：ConsumeLoot 把剩余扣到空的那一刻广播
// （每轮至多一次——扣空后 RemainingLoot 为空，后续 ConsumeLoot
// 扣不到东西直接返回、不重播；满包只搜走一部分不广播，落地
// 超时整箱消失也不广播）。集成方（主角
// HandleAirdropLootEmptied）订阅后转成就
// ULDAchievementComponent::NotifyAirdropLooted（「天降补给」
// 首次搜空解锁，TryUnlock 幂等防重复弹）。本类不直接碰成就
// 组件，与 OnLootRequested 同口径：搜空判定在本类（只有它
// 知道扣空瞬间）、解锁归集成方。注意广播发生在集成方逐项
// ConsumeLoot 循环内、搜刮汇总 Toast 之前，成就 Toast 会被
// 随后的汇总覆盖（单槽 Toast 已知口径，成就记录不受影响）。
DECLARE_DYNAMIC_MULTICAST_DELEGATE_OneParam(FOnLDAirdropLootEmptied, ALDAirdropEvent*, Event);

// ============================================================================
// 空投补给事件（白天随机间隔投放补给箱；末世生存对标
// 《明日之后》空投玩法，只借玩法不抄素材）
// - 形态：关卡里只摆一个本 Actor，它同时是调度器与补给箱
//   本体——待机时隐藏在原地，事件触发时瞬移到落点上方走
//   Warning/Descending/Landed，结束再隐藏排下一轮。单
//   Actor 复用保证同屏最多 1 个空投（不生成/销毁、不走
//   对象池）；误摆第二个时后 BeginPlay 的那个自动停用并
//   警告（同世界单例守卫，见 .cpp），不会双投。
// - 闭环：白天随机间隔（默认首投 4~7 分钟、之后每轮
//   7~13 分钟真实时间；一天 20 分钟、白天约 10.8 分钟，
//   大致每白天 1 次上下，骨架值待真机手玩调）-> 在玩家
//   60~120m 环带选落点（避开营地安全区，口径同
//   LDSpawnDirector 的 CampCenter/CampSafeRadius）->
//   预警期地面标记+橙色信号烟雾占位可见 -> 补给箱挂伞
//   下降 -> 落地搜刮随机物资（比补给箱搜刮点更丰厚：
//   食水/弹药/医疗必出或高概率，低概率武器配件）->
//   搜空或落地超时（默认 10 分钟）消失并排下一轮。夜里
//   不新投：排期到时若是夜晚（或无玩家/选点失败）顺延
//   短重试等到白天；已落地的箱子跨入夜不强制消失，仍按
//   落地超时走（夜里去拿是玩家自己的风险抉择）。
// - 手机架构：不开 Tick。排期/预警/超时都是一次性定时器；
//   下降与烟雾动画只在事件进行期跑低频定时器（下降
//   0.1s 一步、预警/落地 0.5s 一拍脉动），待机期零常驻
//   开销。选点至多 12 次环带采样+地面射线，只在触发那
//   一拍发生；昼夜判定只在排期到时读一次 IsNight，不
//   轮询昼夜边沿。关卡无昼夜系统时不猜白天、顺延重试并
//   只警告一次（状态未知不猜，同搜刮点无昼夜口径）。
// - 占位视觉不是白膜：引擎基础形（Cube/Cylinder/Sphere）
//   程序化拼装+末世色染色，无新素材——补给箱（军绿箱体+
//   箱盖+双绑带+暗红十字标贴片）、降落伞（压扁球体伞盖+
//   伞绳）、地面标记（信号橙圆盘+内圈）、信号烟雾（5 团
//   橙灰球体循环上升脉动，落地后继续冒烟指引位置，搜空/
//   超时才停）。正式网格/粒子待 CC0 模型批次替换拼装件，
//   数值/交互口径不变。拼装件无碰撞、不投阴影（默认均衡
//   档阴影预算留给建筑/角色），交互与防穿靠 HitBox。
// - 交互命名与主角对齐：主角 ALDPlayerCharacter::Interact()
//   射线命中 HitBox（Visibility 通道）后调本类 Interact，
//   与搜刮点/菜园/收集器同签名同口径；战斗按钮/物品栏
//   布局不受影响。未落地/已搜空 Interact 返回 false，
//   状态看 GetInteractPrompt（主角分支据此 Toast 提示）。
// - 存档：不进存档（瞬时事件）。读档后本 Actor 按首投延迟
//   重新排期，读档前未搜的空投不恢复——避免为一次性事件
//   升存档版本；已入包物资照常随背包落盘。集成细节与
//   接线点见 Docs/AirdropEvent.md。
// ⚠️ 未编译验证（本机无 UE 环境），数值均为骨架值待真机手玩调。
// ============================================================================
UCLASS(Blueprintable)
class LASTDAWN_API ALDAirdropEvent : public AActor
{
	GENERATED_BODY()
public:
	ALDAirdropEvent();
	virtual void BeginPlay() override;
	virtual void EndPlay(const EEndPlayReason::Type EndPlayReason) override;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Airdrop")
	USceneComponent* Root = nullptr;
	// 箱体组：相对 Root 的 Z 即下降高度（Root 落在目标地面
	// 点）；预警期整组隐藏，下降/落地显示。子件为箱体/箱盖/
	// 绑带/十字标/伞盖/伞绳（构造期建好，BeginPlay 定形染色）
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Airdrop")
	USceneComponent* CrateGroup = nullptr;
	// 地面标记组（信号橙圆盘+内圈）：预警/下降期显示，落地后
	// 隐藏（位置指引改由烟雾承担）
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Airdrop")
	USceneComponent* MarkerGroup = nullptr;
	// 信号烟雾组（5 团球体）：预警起冒、落地继续、搜空/超时停
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Airdrop")
	USceneComponent* SmokeGroup = nullptr;
	// 全部拼装件（构造期建，BeginPlay 按件定形染色；蓝图已给
	// 某件指定网格时不覆盖该件）。无碰撞、不投阴影。
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Airdrop")
	TArray<UStaticMeshComponent*> Parts;
	// 交互/阻挡盒（挂 CrateGroup，随箱下降）：Visibility 供
	// Interact 射线命中、Pawn 防穿模；不挡感染者/战斗射线
	// （空投箱不是掩体，同搜刮点口径）。待机/预警期关碰撞，
	// 下降/落地开启（下降期命中只回提示文案、不可搜刮）。
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Airdrop")
	UBoxComponent* HitBox = nullptr;

	// 总开关：关时不排期、不投放（ForceStartEventNow 也拒绝）；
	// 关卡/蓝图可按剧情阶段启停，运行时关停不打断进行中的
	// 一轮（本轮走完后不再排下一轮）
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Airdrop")
	bool bEnabled = true;
	// 首投延迟区间（秒，真实时间，BeginPlay 后随机取）：开局
	// 先让玩家在营地站稳，不一进游戏就刷空投
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Airdrop|Schedule",
		meta = (ClampMin = "0.0"))
	float FirstDelayMinSeconds = 240.f;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Airdrop|Schedule",
		meta = (ClampMin = "0.0"))
	float FirstDelayMaxSeconds = 420.f;
	// 每轮间隔区间（秒，真实时间，上一轮结束起算随机取）。
	// 白天约 650 秒（一天 1200 秒、6~19 时为昼），默认
	// 7~13 分钟大致每白天一次上下；间隔跨夜时顺延到次日
	// 白天（见 RetryDelaySeconds），不夜投
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Airdrop|Schedule",
		meta = (ClampMin = "0.0"))
	float IntervalMinSeconds = 420.f;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Airdrop|Schedule",
		meta = (ClampMin = "0.0"))
	float IntervalMaxSeconds = 780.f;
	// 排期到时但条件不满足（夜晚/无玩家/选点失败/无昼夜
	// 系统）时的顺延重试秒数：短重试等到白天，不重掷整段
	// 间隔（否则夜里到时会被推到次日中午以后）
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Airdrop|Schedule",
		meta = (ClampMin = "1.0"))
	float RetryDelaySeconds = 90.f;
	// 落点环带（cm，以玩家为圆心）：60~120m——太近没奔波
	// 感、太远烟雾也看不见；外圈与感染者回收距离 90m 同量
	// 级，玩家赶路途中环境怪照常刷
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Airdrop|Drop",
		meta = (ClampMin = "0.0"))
	float DropRingMin = 6000.f;  // 60m
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Airdrop|Drop",
		meta = (ClampMin = "0.0"))
	float DropRingMax = 12000.f; // 120m
	// 营地安全区（落点不进此圆，口径同 LDSpawnDirector：
	// CampCenter 默认原点=篝火、半径 25m；集成时须与关卡里
	// 刷怪导演填同一组值，见 Docs/AirdropEvent.md）
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Airdrop|Drop")
	FVector CampCenter = FVector::ZeroVector;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Airdrop|Drop",
		meta = (ClampMin = "0.0"))
	float CampSafeRadius = 2500.f; // 25m
	// 预警期秒数：标记+烟雾先行，玩家有时间抬头找方向再
	// 看箱子下降；0 = 跳过预警直接下降（标记仍随下降显示）
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Airdrop|Drop",
		meta = (ClampMin = "0.0"))
	float WarningSeconds = 25.f;
	// 下降起始高度（cm，落点地面上方）：90m 起降，远处能
	// 看见伞盖；与 DescentSeconds 共同决定下降速度
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Airdrop|Drop",
		meta = (ClampMin = "0.0"))
	float DropHeight = 9000.f; // 90m
	// 下降时长（秒）：默认 18 秒缓降（约 5m/s），够玩家
	// 朝烟雾跑一段；下降动画 0.1s 定时器步进，非 Tick
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Airdrop|Drop",
		meta = (ClampMin = "0.1"))
	float DescentSeconds = 18.f;
	// 落地可搜刮时长（秒）：超时未搜完（含满包留剩余）整箱
	// 消失。默认 10 分钟，60~120m 赶路绰绰有余，拖太久
	// 则错过（搜刮点式常驻不适合空投的限时感）
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Airdrop|Drop",
		meta = (ClampMin = "1.0"))
	float LandedSeconds = 600.f;
	// 交互距离（cm，与主角 InteractRange 350、搜刮点对齐）
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Airdrop",
		meta = (ClampMin = "0.0"))
	float InteractRange = 350.f;
	// 自定义掉落表：非空时覆盖默认表（关卡/蓝图调参）；
	// ItemId 须已在物品表登记
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Airdrop|Loot")
	TArray<FLDAirdropLootEntry> LootTable;

	UPROPERTY(BlueprintAssignable, Category = "Airdrop")
	FOnLDAirdropLootRequested OnLootRequested;
	UPROPERTY(BlueprintAssignable, Category = "Airdrop")
	FOnLDAirdropMessage OnAirdropMessage;
	UPROPERTY(BlueprintAssignable, Category = "Airdrop")
	FOnLDAirdropPhaseChanged OnPhaseChanged;
	UPROPERTY(BlueprintAssignable, Category = "Airdrop")
	FOnLDAirdropLootEmptied OnLootEmptied;

	// 统一交互入口（主角 Interact 射线命中 HitBox 时调用，
	// 与搜刮点同签名；Interactor 传空按玩家 Pawn 算距离）。
	// 仅 Landed 且箱内有物资且有监听时广播 OnLootRequested
	// 返回 true（集成方查容量入包后回调 ConsumeLoot）；
	// 其余阶段/已搜空/无监听/超距返回 false 无动作，状态
	// 看 GetInteractPrompt。
	UFUNCTION(BlueprintCallable, Category = "Airdrop|Interact")
	bool Interact(AActor* Interactor);
	// HUD 交互提示文案（按阶段：「空投补给正在降落」「搜刮
	// 空投补给箱」等）；文案暂为中文直写，未接本地化表
	UFUNCTION(BlueprintPure, Category = "Airdrop|Interact")
	FText GetInteractPrompt() const;

	UFUNCTION(BlueprintPure, Category = "Airdrop")
	ELDAirdropPhase GetPhase() const { return Phase; }
	// 事件进行中（预警/下降/落地任一阶段；同屏最多一轮的
	// 判定口径，集成方/HUD 标记用）
	UFUNCTION(BlueprintPure, Category = "Airdrop")
	bool IsActive() const { return Phase != ELDAirdropPhase::Idle; }
	// 本轮落点（地面点，Idle 时为上一轮落点/初始位置）：
	// HUD 边缘标记/距离提示后续批次读这个，不用猜 Actor
	// 位置（下降期 Actor 本体就在落点、箱体在其上方）
	UFUNCTION(BlueprintPure, Category = "Airdrop")
	FVector GetDropLocation() const { return GetActorLocation(); }
	// 箱内剩余物资快照（集成方逐项查容量入包用；预警/下降
	// 期已掷骰但不可拿，落地才开放 Interact）
	UFUNCTION(BlueprintPure, Category = "Airdrop")
	TArray<FLDItemAmount> GetRemainingLoot() const { return RemainingLoot; }
	UFUNCTION(BlueprintPure, Category = "Airdrop")
	bool HasLoot() const { return !RemainingLoot.IsEmpty(); }
	// 距下一轮排期触发的秒数（Idle 且已排期时有效，其余 0；
	// 夜里顺延时是距下一次重试的秒数，非距真正投放）
	UFUNCTION(BlueprintPure, Category = "Airdrop")
	float GetSecondsUntilNextDrop() const;
	// 落地剩余可搜刮秒数（非 Landed 时 0；提示/调试用）
	UFUNCTION(BlueprintPure, Category = "Airdrop")
	float GetLandedRemainingSeconds() const;

	// 扣箱内物资：集成方确认已入包 Count 件后调用，返回
	// 实际扣除件数（箱内不足时只扣现有的，防串账）。扣到
	// 空广播 OnLootEmptied（成就「天降补给」事件源）、自动
	// 开盖并短延迟收尾（排下一轮）；部分扣除剩余留
	// 箱等玩家腾包再来（直到落地超时）。本函数不入包，
	// 入包在集成方。
	UFUNCTION(BlueprintCallable, Category = "Airdrop")
	int32 ConsumeLoot(FName ItemId, int32 Count);
	// 立即触发一轮空投（跳过排期与白天判定，仍走选点/
	// 预警/下降全流程）：调试/自动化验证/剧情脚本用，正常
	// 玩法不走这里。已有事件进行中或 bEnabled=false 或
	// 选点失败（无玩家）返回 false 不打断现轮。
	UFUNCTION(BlueprintCallable, Category = "Airdrop")
	bool ForceStartEventNow();

	// 默认掉落表（LootTable 为空时用；静态供关卡脚本/文档
	// 核对与自动化验证读表，不掷骰）
	static TArray<FLDAirdropLootEntry> DefaultLootTable();

private:
	// 排下一轮（Idle 时调用）：DelaySeconds 后 HandleScheduleDue
	void ScheduleNextDrop(float DelaySeconds);
	// 排期到时：查白天/玩家/选点，满足则开一轮；不满足按
	// RetryDelaySeconds 顺延（夜里不投、不重掷整段间隔）
	void HandleScheduleDue();
	// 开一轮：选落点（环带+避营地+地面射线）、掷物资、瞬移
	// 到落点、进 Warning 并广播预警消息；选点失败返回 false
	// 且不改变当前状态（调用方决定顺延/放弃）
	bool BeginEvent();
	// 环带选点：至多 12 次采样，筛营地安全区、地面射线落点
	// 陡坡/高差过大（屋顶/悬崖）换点；射线无命中时退回玩家
	// 脚下高度（平地骨架关卡口径，同刷怪导演用玩家 Z）。
	// 成功写 OutLocation（地面点）返回 true
	bool PickDropLocation(const FVector& PlayerLocation,
		FVector& OutLocation) const;
	// 预警到时：箱体出现在 DropHeight 高度进 Descending，
	// 起 0.1s 步进定时器驱动下降+烟雾
	void HandleWarningFinished();
	// 落地：箱体贴地、伞盖隐藏、HitBox 开启、起落地超时
	// 定时器、广播落地消息；烟雾转 0.5s 脉动继续指引
	void HandleLanded();
	// 落地超时：未搜完的物资随箱消失，广播超时消息后收尾
	void HandleLandedExpired();
	// 搜空收尾（ConsumeLoot 扣空后短延迟触发，让玩家看清
	// 开盖空箱再消失，不在入包回调里瞬间隐藏）
	void HandleLootedFinish();
	// 一轮结束：隐藏 Actor、清物资/定时器、回 Idle、按随机
	// 间隔排下一轮（bEnabled=false 时只收尾不排期）
	void FinishEvent();
	// 阶段切换统一入口：改 Phase + 广播 OnPhaseChanged
	void SetPhase(ELDAirdropPhase NewPhase);
	// 事件消息广播：有监听走委托（集成方转 Toast），无监听
	// 落日志（消息不静默吞，集成未接线时日志可见全流程）
	void BroadcastMessage(const FText& Message);
	// 视觉步进一拍（仅事件进行期跑）：下降期推进箱体高度/
	// 摆动/伞盖姿态并判落地；预警/落地期只脉动烟雾+标记。
	// 定时器间隔按阶段切换（下降 0.1s、其余 0.5s）
	void VisualStep();
	// 按阶段刷新各组显隐与 HitBox 碰撞（阶段切换/收尾调用）
	void RefreshPhaseVisuals();
	// 按掉落表掷一批物资进 RemainingLoot（同 Id 合并；未
	// 登记物品 Id 跳过并警告）。全表没掷中时保底给首个合法
	// 行——空投跑一趟必须有收获（口径同搜刮点 RollLoot）
	void RollLoot();
	// 昼夜系统弱引用解析（失效后下次排期重试，找到为止只
	// 警告一次）
	ALDDayNightCycle* ResolveDayNight();
	// 程序化拼装外形（引擎基础形+染色，BeginPlay 一次；蓝图
	// 已给拼装件指定网格时不覆盖该件）
	void EnsureVisuals();
	// 占位色写入（动态材质实例 Color/BaseColor/Tint 同名
	// 参数，与 LDScavengePoint 占位色同口径；无 MID 时静默）
	void ApplyPlaceholderTint(UMaterialInstanceDynamic*& Mid,
		UStaticMeshComponent* MeshComp, const FLinearColor& Color);

	ELDAirdropPhase Phase = ELDAirdropPhase::Idle;
	// 箱内剩余物资（BeginEvent 掷骰生成；搜刮逐项扣除，
	// 满包剩余留在这里直到超时）
	TArray<FLDItemAmount> RemainingLoot;
	// 本轮落点距玩家的距离（m，预警消息文案用；选点时记录，
	// 玩家随后移动不回改文案）
	float DropDistanceMeters = 0.f;
	// 下降已进行秒数（VisualStep 累加；不用世界时间差，
	// 切后台暂停定时器时下降同步暂停、不落地跳变）
	float DescentElapsedSeconds = 0.f;
	// 烟雾/标记脉动相位（VisualStep 累加，驱动烟团循环
	// 上升与标记呼吸缩放）
	float VisualPhaseSeconds = 0.f;
	bool bDayNightMissingWarned = false;
	// 箱盖闭合姿态（BeginPlay 定形后捕获；搜空掀盖、下一轮
	// BeginEvent 复位用）
	FTransform LidClosedTransform;
	// 同世界单例守卫：本实例是否已认领「唯一调度器」（误摆
	// 第二个时它认领失败、停用排期，见 .cpp 静态弱指针）
	bool bIsPrimaryInstance = false;
	// 昼夜系统弱引用（关卡单例；销毁自动失效，下次排期重试）
	TWeakObjectPtr<ALDDayNightCycle> DayNight;
	// 占位动态材质（每件一个，缓存复用；UPROPERTY 防 GC）
	UPROPERTY(Transient)
	TArray<UMaterialInstanceDynamic*> PartTintMaterials;

	FTimerHandle ScheduleTimer;
	FTimerHandle WarningTimer;
	FTimerHandle ExpiryTimer;
	FTimerHandle FinishTimer;
	FTimerHandle VisualTimer;
};

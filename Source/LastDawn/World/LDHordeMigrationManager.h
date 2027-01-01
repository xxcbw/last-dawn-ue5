#pragma once
#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "Systems/LDItemTypes.h" // FLDItemAmount（清剿奖励清单）
#include "TimerManager.h"
#include "LDHordeMigrationManager.generated.h"

class ALDDayNightCycle;
class ALDBloodMoonManager;
class ALDSpawnDirector;
class ALDHordeMigrationManager;

// 尸潮迁徙阶段：Idle 待机排期 -> Warning 已预警（尸群尚在
// 地图外、给玩家避开/布防时间）-> Migrating 尸群已入图沿
// 路线穿行 -> 清剿/穿过/超时回 Idle。同一时间至多 1 股、
// 每日至多 1 次（见类注释）。
UENUM(BlueprintType)
enum class ELDHordeMigrationPhase : uint8
{
	Idle,     // 无事件：只跑低频排期检查定时器
	Warning,  // 已预警未入图：地图标记指入口方向，倒计时后刷怪
	Migrating // 尸群穿行中：沿途经点迁移，可避可打
};

// 事件结果（OnMigrationFinished 参数）：整股清剿（发奖励）/
// 尸群穿过消散（含部分击杀、其余逃出，不惩罚）/ 超时收尾
// （远处成员回收、近身成员留作环境压力）/ 生成失败（导演
// 缺失或名额被事件怪占满，一只都没刷出，无奖励不惩罚）。
UENUM(BlueprintType)
enum class ELDHordeMigrationResult : uint8
{
	Cleared,
	Passed,
	TimedOut,
	SpawnFailed
};

// 事件消息（预警/入图/清剿/穿过/超时的中文短句）：主角订阅后
// 转 HUD 既有单槽 Toast（Normal，不弹窗，与求救/空投消息同
// 通道）。本类只拼文案不碰 HUD；未绑定时消息只落日志，不
// 静默吞掉（见 .cpp BroadcastMessage）。
DECLARE_DYNAMIC_MULTICAST_DELEGATE_TwoParams(FOnLDHordeMessage, ALDHordeMigrationManager*, Event, FText, Message);
// 无线电日志行：主角订阅后转 ULDRadioLogWidget::AppendLogEntry
// （经 TouchHUD 公开入口 AppendRadioLogEntry，面板未建时先建
// 隐藏实例存行，同求救/四季口径）。未绑定时只落 UE_LOG。
DECLARE_DYNAMIC_MULTICAST_DELEGATE_TwoParams(FOnLDHordeRadioLog, ALDHordeMigrationManager*, Event, FText, LogLine);
// 阶段变化：HUD 边缘标记等后续批次听这个显隐，不用轮询
// GetPhase（地图标记走静态查询口，不依赖本委托）。
DECLARE_DYNAMIC_MULTICAST_DELEGATE_TwoParams(FOnLDHordePhaseChanged, ALDHordeMigrationManager*, Event, ELDHordeMigrationPhase, Phase);
// 清剿奖励请求：整股清剿那一刻广播（bIsRetry=false），集成方
// 逐项查背包 CapacityFor 后 AddItem 入包、再回调
// ConsumeReward 扣待发清单——满包/超重装不下的部分留在待发
// 清单不吞，本类每 RewardRetrySeconds 静默重广播
// （bIsRetry=true，集成方此时无入包不刷 Toast）直到领完。
// 未绑定监听时奖励留在待发清单并打警告日志（本类不直接碰
// 背包，与求救 OnRewardRequested 同口径）。
DECLARE_DYNAMIC_MULTICAST_DELEGATE_ThreeParams(FOnLDHordeRewardRequested, ALDHordeMigrationManager*, Event, AActor*, Interactor, bool, bIsRetry);
// 事件结束：结果 + 本股刷出数/击杀数。集成方转成就/统计用
// （本类不直接碰成就组件，与求救 OnDistressFinished 同口径；
// 累计计数器 horde_cleared_total/horde_passed_total 已由本类
// 维护并随剧情计数器落盘）。
DECLARE_DYNAMIC_MULTICAST_DELEGATE_FourParams(FOnLDHordeFinished, ALDHordeMigrationManager*, Event, ELDHordeMigrationResult, Result, int32, SpawnedCount, int32, KilledCount);

// ============================================================================
// 尸潮迁徙事件（白天一股尸群沿路线穿过地图，玩家可避可打；
// 末世生存对标《明日之后》尸潮类随机事件，只借玩法不抄素材）
// - 与既有事件的区分：夜袭/血月是夜里冲营地、求救是定点围困
//   救援；本事件是白天一股尸群从地图一侧穿到另一侧，不冲
//   营地、不锁玩家——路线与营地中心保持 RouteCampClearance
//   以上距离（默认 35~55m 偏置），玩家不招惹它就穿过去消散，
//   主动拦截清剿整股才有奖励。
// - 形态：关卡里摆一个本 Actor 即可；没摆时 ALDGameMode
//   BeginPlay 自动生成一个（同血月管理器口径），不依赖关卡
//   脚本补摆。误摆第二个时后 BeginPlay 的那个自动停用并警告
//   （同世界单例守卫，同求救/空投口径）。本 Actor 无可见
//   本体（尸群本体就是感染者），待机隐藏、不占空间。
// - 触发口径：白天窗口（默认游戏时 9:00~14:00）内 30s 一拍
//   低概率掷骰（默认 3.5%/拍，窗口约 8 拍、单日约 25%，再乘
//   四季感染者倍率修正，见下），无保底触发（低频事件不保证
//   每天有，与求救每日必有区分）；每日至多 1 次、两股之间
//   至少隔 MinDayGap-1 个完整天（默认差 >=2 天）、
//   FirstEligibleDay（默认第 3 天）前不触发、血月日不触发
//   （查 ALDBloodMoonManager::IsBloodMoonDay，无管理器按非
//   血月处理并警告一次，同求救口径）。无昼夜系统时不猜白天、
//   顺延检查并警告一次。
// - 同日互斥（实查既有口径后协调，白天大事件一天至多一场）：
//   本类触发前查——寒潮 HasColdSnapOnDay（寒潮黎明掷骰、
//   先于本窗口决定）、求救剧情计数器 distress_last_day、
//   酸雨 ALDWeatherSystem::HasAcidRainOnDay（含预告期）与
//   ULDAcidRainComponent::IsAcidRaining。反向守卫：酸雨调度
//   （LDWeatherSystem::MaybeScheduleAcidRain）与求救排期
//   （LDDistressSignal::HandleScheduleCheck）各加一行查本类
//   HasMigrationOnDay——先触发者占当日名额，后来者当日让位
//   （求救保底触发同日被尸潮占名额时当日不发信号，属互斥
//   的预期代价）。寒潮在黎明先掷、无需反向守卫。
// - 季节概率修正：复用 ULDSeasonComponent::
//   GetInfectedSpawnMultiplier（夏 1.15 躁动更频、冬 0.8
//   迟缓更稀，与刷怪补员速率同源），只缩放触发概率，不抬
//   同屏上限、不改尸群规模口径；无四季组件倍率按 1。
// - 预警：触发即进 Warning 期 WarningSeconds（默认 60s），
//   Toast + 电台日志报入口方位（北/东北/…，按入口相对营地
//   的方向），地图标记静态查询口 GetActiveMigrationInfo 在
//   预警期指入口点、穿行期指尸群质心并带行进方向（供小地图/
//   大地图画方向标记；地图 UI 接线归主线，本类只给查询口）。
// - 尸群规模：按刷怪导演当前同屏上限封顶——期望数 =
//   round(上限 x 2/3) + 每 7 天 +1（至多 +2），钳到
//   [4, 上限-2]（留 2 个环境怪名额）。均衡档白天上限 12 ->
//   8 只（后期 10 只）；流畅档 8 -> 5~6 只；极致档 16 ->
//   11~13 只。绝不 TriggerSurge 抬上限（手机预算红线）。
//   生成走 ALDSpawnDirector::SpawnInfectedAtLocation 公开口
//   （对象池、入 Active 名额、满员先回收环境怪腾位、不注册
//   据点不影响清剿判定），保护期覆盖整场并在穿行期续期
//   （RenewEventProtection），防尸群在玩家 90m 外被距离回收
//   进池复用。实际刷出少于期望时按实际数结算奖励。
// - 迁移行为：入口在地图一侧边缘、出口在对侧，中间 2 个
//   途经点（直线四等分），每只带横向散布偏移。移动复用感染
//   者 AI 既有巡逻态 + AttractToLocation（噪音吸引同口径）：
//   本类 1s 一拍给巡逻态成员续吸引到当前途经点，不改 AI
//   文件、不新增状态。巡逻态不主动锁玩家：玩家进入既有昼间
//   视距（22m x 潜行倍率）才转 Chase/Attack（既有 AI 判定）；
//   玩家开火打伤任一成员（本类 1s 拍查血量下降）整股被激怒
//   ProvokeSeconds（默认 45s，无新伤害后平息）：巡逻态成员
//   吸引目标改玩家位置（70m 内），进视距即转追击。玩家拉开
//   距离脱战后尸群恢复路线继续穿行，不死追全图。
// - 结束判定：整股击杀（击杀数 == 刷出数）= Cleared 发奖励；
//   成员到达出口（巡逻态、距出口点 15m 内）逐只回收消散，
//   全部成员或死或走 = Passed 不惩罚（部分击杀的正常掉落
//   照常，整股奖励不发）；穿行超 MaxMigrationSeconds
//   （默认 720s）= TimedOut，距玩家 60m 外的成员回收、近身
//   成员留作环境压力（保护期停续，导演按距离/尸体口径回收，
//   不占池名额泄漏）。卡住的成员（巡逻态、玩家 40m 外、
//   25s 几乎没挪动）先重吸引下一途经点，再卡住则按掉队
//   消散回收（计 Passed 侧），防单只卡地形拖死整场/占名额。
// - 奖励：旧世币+材料，按刷出数缩放（默认每只旧世币 8、
//   废铁 1、木板 0.5 取整；均衡档 8 只 = 旧世币 64/废铁 8/
//   木板 4，量级对标求救一轮）。走 OnRewardRequested 待发
//   清单（满包不吞、静默重试补发，见委托注释）；
//   RewardTable 非空时覆盖为固定表。
// - 存档：事件态不进存档、不升存档版本。防读档刷：触发当日
//   即把天数写入剧情计数器 horde_last_day（随
//   FLDStorySaveData.Counters 既有结构落盘，同
//   distress_last_day 套路）；读档后当日不再触发、间隔守卫
//   同样以计数器为准。拿不到 Story 组件时只靠内存锚点并
//   警告（读档防刷失效，如实标注）。待发奖励不进存档（同
//   求救补领窗口口径），读档未领部分丢失、已入包照常落盘。
// - 手机架构：不开 Tick。排期 30s 一拍、预警一次性定时器、
//   穿行期 1s 一拍（成员个位数~十余只，查血量/AI 态/续吸引），
//   待机期除 30s 检查外零常驻开销；不新增光源/粒子/材质，
//   Toast 走既有单槽 Normal 不弹窗，战斗按钮/物品栏布局
//   不受影响。默认均衡档（1920x864~2218x1024 动态、60 帧
//   不烫）尸群占同屏名额内的既有实体预算，不额外堆实体。
// ⚠️ 未编译验证（本机无 UE 环境），数值均为骨架值待真机手玩调。
// ============================================================================
UCLASS(Blueprintable)
class LASTDAWN_API ALDHordeMigrationManager : public AActor
{
	GENERATED_BODY()
public:
	ALDHordeMigrationManager();
	virtual void BeginPlay() override;
	virtual void EndPlay(const EEndPlayReason::Type EndPlayReason) override;

	// 总开关：关时不排期、不触发（ForceStartEventNow 也拒绝）；
	// 运行时关停不打断进行中的一股（本股走完后不再排期）
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Horde")
	bool bEnabled = true;
	// 触发窗口（游戏时）：白天时段。默认 9:00~14:00——避开
	// 黎明寒潮掷骰（6:00~8:00）与求救保底（15:00），预警
	// 60s + 穿行约 2~4 分钟真实时间（约 2.4~4.8 游戏时）赶在
	// 入夜 19:00 前收尾，不把尸群拖进夜袭时段
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Horde|Schedule",
		meta = (ClampMin = "0.0", ClampMax = "24.0"))
	float WindowStartHour = 9.f;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Horde|Schedule",
		meta = (ClampMin = "0.0", ClampMax = "24.0"))
	float WindowEndHour = 14.f;
	// 排期检查间隔（秒，真实时间）：30s 一拍读昼夜/掷骰，
	// 待机期唯一常驻开销（手机省电口径，别调小）
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Horde|Schedule",
		meta = (ClampMin = "5.0"))
	float ScheduleCheckSeconds = 30.f;
	// 每次检查的触发概率（窗口内）：窗口 5 游戏时约 250s
	// 真实时间约 8 拍，0.035/拍单日约 25%（再乘四季倍率
	// 0.8~1.15、受间隔/互斥守卫，实际更稀）；无保底
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Horde|Schedule",
		meta = (ClampMin = "0.0", ClampMax = "1.0"))
	float TriggerChancePerCheck = 0.035f;
	// 首个可触发天数：开局前两天不来尸潮（新手先站稳营地，
	// 同寒潮 FirstEligibleDay 口径）
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Horde|Schedule",
		meta = (ClampMin = "1"))
	int32 FirstEligibleDay = 3;
	// 两股最小间隔（DayCount 差须 >= 本值）：默认 2 = 中间
	// 至少隔 1 个完整天，防连着两天来尸潮
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Horde|Schedule",
		meta = (ClampMin = "1"))
	int32 MinDayGap = 2;
	// 预警时长（秒，真实时间）：Toast/电台/地图标记发出后
	// 尸群才入图，给玩家避开路线或赶去拦截的时间
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Horde|Event",
		meta = (ClampMin = "0.0"))
	float WarningSeconds = 60.f;
	// 穿行超时（秒，真实时间，自入图起算）：正常穿行约
	// 2~4 分钟，720s 是防卡死/防名额泄漏的兜底上限，不是
	// 玩法限时（超时不惩罚，见类注释收尾口径）
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Horde|Event",
		meta = (ClampMin = "60.0"))
	float MaxMigrationSeconds = 720.f;
	// 路线与营地中心的最小/最大偏置距离（cm）：路线直线距
	// CampCenter 在此区间内随机——不穿营地安全区（25m），
	// 又不远到玩家完全遇不上（地图半宽 100m）
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Horde|Route",
		meta = (ClampMin = "0.0"))
	float RouteCampClearanceMin = 3500.f; // 35m
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Horde|Route",
		meta = (ClampMin = "0.0"))
	float RouteCampClearanceMax = 5500.f; // 55m
	// 路线半长（cm）：入口/出口距路线中点的距离。默认 90m
	// 贴近 200mx200m 地图边缘（半宽 100m），尸群从一侧边缘
	// 穿到对侧；正式大地图按实际尺寸调大
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Horde|Route",
		meta = (ClampMin = "1000.0"))
	float RouteHalfLength = 9000.f; // 90m
	// 可玩区半边长（cm，以 CampCenter 为中心）：入口/出口
	// 钳在此方形边界内（L_Main 200mx200m 半宽 100m，留
	// 5m 边距防刷在边界外无导航区）；路线与边界求交取实际
	// 入口/出口，穿行长度不足 100m 的角部短线重掷方向
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Horde|Route",
		meta = (ClampMin = "1000.0"))
	float MapHalfExtent = 9500.f; // 95m
	// 营地中心（路线偏置基准，与刷怪导演/求救 CampCenter
	// 同一组值：默认原点=篝火；集成时关卡脚本显式写同一组，
	// 见 Docs/HordeMigration.md）
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Horde|Route")
	FVector CampCenter = FVector::ZeroVector;
	// 被激怒持续（秒）：任一成员掉血后整股在此期间内朝玩家
	// 位置靠拢（进视距转追击）；无新伤害到期平息、恢复路线
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Horde|Event",
		meta = (ClampMin = "0.0"))
	float ProvokeSeconds = 45.f;
	// 激怒靠拢半径（cm）：玩家在此距离外时被激怒的尸群不
	// 长途追人（狙击后跑远不被全图追杀），恢复路线穿行
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Horde|Event",
		meta = (ClampMin = "0.0"))
	float ProvokeAttractRadius = 7000.f; // 70m
	// 待发奖励静默重试间隔（秒）：满包未领完时每隔本时长
	// 重广播 OnRewardRequested（bIsRetry=true），直到领完
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Horde|Reward",
		meta = (ClampMin = "5.0"))
	float RewardRetrySeconds = 20.f;
	// 自定义奖励表：非空时覆盖默认按只数缩放表（见
	// DefaultRewardTableForCount）；ItemId 须已在物品表登记
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Horde|Reward")
	TArray<FLDItemAmount> RewardTable;

	UPROPERTY(BlueprintAssignable, Category = "Horde")
	FOnLDHordeMessage OnHordeMessage;
	UPROPERTY(BlueprintAssignable, Category = "Horde")
	FOnLDHordeRadioLog OnRadioLogEntry;
	UPROPERTY(BlueprintAssignable, Category = "Horde")
	FOnLDHordePhaseChanged OnPhaseChanged;
	UPROPERTY(BlueprintAssignable, Category = "Horde")
	FOnLDHordeRewardRequested OnRewardRequested;
	UPROPERTY(BlueprintAssignable, Category = "Horde")
	FOnLDHordeFinished OnMigrationFinished;

	UFUNCTION(BlueprintPure, Category = "Horde")
	ELDHordeMigrationPhase GetPhase() const { return Phase; }
	// 事件进行中（预警或穿行；同一时间至多一股的判定口径）
	UFUNCTION(BlueprintPure, Category = "Horde")
	bool IsActive() const { return Phase != ELDHordeMigrationPhase::Idle; }
	// 本股入口/出口（地面点，Idle 时为上一股/零向量）
	UFUNCTION(BlueprintPure, Category = "Horde")
	FVector GetEntryLocation() const { return EntryLocation; }
	UFUNCTION(BlueprintPure, Category = "Horde")
	FVector GetExitLocation() const { return ExitLocation; }
	// 本股行进方向（XY 单位向量，Idle 时零向量）
	UFUNCTION(BlueprintPure, Category = "Horde")
	FVector GetHeading() const { return Heading; }
	// 本股已刷出/已击杀/仍存活成员数（提示/调试用）
	UFUNCTION(BlueprintPure, Category = "Horde")
	int32 GetSpawnedCount() const { return SpawnedCount; }
	UFUNCTION(BlueprintPure, Category = "Horde")
	int32 GetKilledCount() const { return KilledCount; }
	UFUNCTION(BlueprintPure, Category = "Horde")
	int32 GetAliveCount() const;
	// 待发奖励快照（集成方逐项查容量入包用；清剿后生成）
	UFUNCTION(BlueprintPure, Category = "Horde")
	TArray<FLDItemAmount> GetPendingReward() const { return PendingReward; }
	// 扣待发奖励：集成方确认已入包 Count 件后调用，返回实际
	// 扣除件数（待发不足时只扣现有的，防串账）。扣到空停
	// 重试定时器。本函数不入包，入包在集成方。
	UFUNCTION(BlueprintCallable, Category = "Horde")
	int32 ConsumeReward(FName ItemId, int32 Count);
	// 立即触发一股尸潮（跳过排期窗口/概率/互斥/血月日判定，
	// 仍走选路线/预警/刷怪/迁移全流程）：调试/自动化验证/
	// 剧情脚本用，正常玩法不走这里。已有事件进行中或
	// bEnabled=false 返回 false 不打断现股。注意：Force
	// 触发同样写当日锚点（防调试触发后当日再自然触发双开，
	// 也占同日互斥名额），见 .cpp。
	UFUNCTION(BlueprintCallable, Category = "Horde")
	bool ForceStartEventNow();

	// 地图标记静态查询口（同求救 GetActiveSignalInfo 口径）：
	// 事件进行中时写出标记点（预警期=入口点，穿行期=存活
	// 成员质心、无存活成员时退回入口点）、行进方向（XY 单位
	// 向量）与存活数（预警期为计划数）返回 true。地图 UI 在
	// 既有节流刷新里调用画方向标记，不遍历全场、不新增
	// 定时器；事件结束返回 false，标记下一拍自动消失。
	// 接线归主线（小地图/大地图），见 Docs/HordeMigration.md。
	static bool GetActiveMigrationInfo(FVector& OutMarkerLocation,
		FVector& OutHeading, int32& OutAliveCount);
	// 某天是否已有尸潮占名额（同日互斥反向守卫口：酸雨调度/
	// 求救排期触发前查本函数，当日已占则让位）。查内存锚点
	// 与剧情计数器 horde_last_day（读档后仍准）；无主实例
	// （关卡未摆且 GameMode 未生成）返回 false。
	static bool HasMigrationOnDay(int32 Day);
	// 默认奖励表（按刷出数缩放，RewardTable 为空时用；静态
	// 供关卡脚本/文档核对与自动化验证读表）
	static TArray<FLDItemAmount> DefaultRewardTableForCount(int32 Spawned);
	// 入口方位文案（北/东北/东/…，按入口相对营地的方向；
	// +X 北 +Y 东，与关卡坐标约定一致）
	static FText CompassName(const FVector& FromCamp);

private:
	// 单个成员跟踪（弱指针：池回收/Destroy 自动失效；状态
	// 由本类 1s 拍维护，不持有所有权，生命周期归刷怪导演）
	struct FMember
	{
		TWeakObjectPtr<AActor> Actor;
		int32 WaypointIndex = 0;      // 当前途经点下标（1..末尾）
		float LateralOffset = 0.f;    // 横向散布偏移（cm）
		float LastHealth = -1.f;      // 上一拍血量（掉血=被激怒）
		FVector StuckAnchor = FVector::ZeroVector; // 卡住判定锚点
		float StuckSeconds = 0.f;     // 锚点附近累计停留秒数
		bool bStuckWarned = false;    // 已重吸引过一次（再卡回收）
		bool bResolved = false;       // 已结算（死/走/回收）
		bool bKilled = false;         // 结算为击杀（整股清剿判定）
	};

	// 排期检查一拍（待机期 ScheduleCheckSeconds 循环）：查
	// 窗口/每日一次/间隔/血月日/同日互斥，满足且掷中则开
	// 一股；条件不满足静默等下一拍（不重掷整段间隔）
	void HandleScheduleCheck();
	// 开一股：选路线、写当日锚点（防刷+占互斥名额）、进
	// Warning 期起预警定时器、广播预警消息+日志行。路线
	// 恒可生成（纯几何），不失败
	bool BeginWarning();
	// 预警到期：走刷怪导演在入口刷尸群、进 Migrating 期起
	// 1s 事件拍、广播入图消息。刷出 0 只按 SpawnFailed 收尾
	void SpawnHorde();
	// 事件拍（仅 Migrating 期 1s 一拍）：成员结算（死亡/到达
	// 出口/卡住）、掉血激怒、巡逻吸引续期、保护期续期、
	// 清剿/穿过/超时判定
	void EventStep();
	// 一股结束：广播结果消息+日志行（文案按 Result），清
	// 成员跟踪/定时器回 Idle（排期定时器常驻待机不重启）。
	// Cleared 时先生成待发奖励并广播奖励请求再收尾阶段
	void FinishEvent(ELDHordeMigrationResult Result);
	// 阶段切换统一入口：改 Phase + 广播 OnPhaseChanged
	void SetPhase(ELDHordeMigrationPhase NewPhase);
	// 消息/日志广播：有监听走委托，无监听落日志（不静默吞）
	void BroadcastMessage(const FText& Message);
	void BroadcastRadioLog(const FText& LogLine);
	// 选路线：随机行进方向 + 营地偏置，算入口/出口/途经点
	// 并逐点地面射线贴地（无命中退回 CampCenter 高度）
	void PickRoute();
	FVector GroundPoint(const FVector& XY) const;
	// 期望尸群规模（按导演同屏上限封顶，见类注释公式）；
	// 无导演时按均衡档白天上限 12 估算（预警文案用，实际
	// 刷怪无导演则 SpawnFailed）
	int32 PlannedHordeCount(int32 DayCount) const;
	// 同日互斥检查：寒潮/求救/酸雨当日已占名额返回 true
	bool IsDayClaimedByOtherEvent(int32 DayCount);
	// 当日锚点读写（防读档刷）：优先剧情计数器
	// horde_last_day（随存档落盘），拿不到 Story 时退回
	// 内存锚点 LastMigrationDayMemory
	int32 ReadLastMigrationDay();
	void WriteLastMigrationDay(int32 DayCount);
	// 主角委托绑定确保（消息/电台/奖励）：BeginPlay 与排期/
	// 事件拍调用，换 Pawn（重生）后自动补绑新主角，幂等
	void EnsurePlayerBinding();
	// 待发奖励重试一拍：重广播奖励请求（bIsRetry=true）；
	// 领完/无待发停表（ConsumeReward 扣空时也停）
	void HandleRewardRetry();
	// 昼夜/血月/导演弱引用解析（失效后下次检查重试；找不到
	// 只警告一次，见类注释口径）
	ALDDayNightCycle* ResolveDayNight();
	ALDBloodMoonManager* ResolveBloodMoon();
	ALDSpawnDirector* ResolveSpawnDirector();

	ELDHordeMigrationPhase Phase = ELDHordeMigrationPhase::Idle;
	// 本股触发天数/计划数/实际刷出数/击杀数
	int32 MigrationDayCount = 0;
	int32 PlannedCount = 0;
	int32 SpawnedCount = 0;
	int32 KilledCount = 0;
	// 路线：入口->途经点->出口（RoutePoints[0]=入口，
	// 末尾=出口；成员 WaypointIndex 从 1 起逐点推进）
	TArray<FVector> RoutePoints;
	FVector EntryLocation = FVector::ZeroVector;
	FVector ExitLocation = FVector::ZeroVector;
	FVector Heading = FVector::ZeroVector;
	FVector LateralDir = FVector::ZeroVector; // Heading 的 XY 垂线
	TArray<FMember> Members;
	// 被激怒截止世界时间（秒）；<= 当前时间 = 未激怒
	double ProvokedUntilTime = -1.0;
	// 穿行已持续秒数（EventStep 累加，超时判定用）
	float MigratingElapsedSeconds = 0.f;
	// 保护期续期节流（EventStep 计数，每 30 拍续一次）
	int32 StepsSinceProtectionRenew = 0;
	// 待发奖励（清剿时按奖励表生成；满包剩余留在这里等
	// 静默重试补发，领完清掉）
	TArray<FLDItemAmount> PendingReward;
	// 内存当日锚点（Story 不可用时的退路；Story 可用时以
	// 计数器为准，本值只作同会话快速守卫/互斥查询）
	int32 LastMigrationDayMemory = 0;
	bool bIsPrimaryInstance = false;
	bool bDayNightMissingWarned = false;
	bool bBloodMoonMissingWarned = false;
	bool bStoryMissingWarned = false;
	// 已绑委托的主角（弱指针：换 Pawn 后失效/不一致即补绑）
	TWeakObjectPtr<AActor> BoundPlayer;

	TWeakObjectPtr<ALDDayNightCycle> DayNight;
	TWeakObjectPtr<ALDBloodMoonManager> BloodMoon;
	TWeakObjectPtr<ALDSpawnDirector> SpawnDirector;

	FTimerHandle ScheduleTimer;
	FTimerHandle WarningTimer;
	FTimerHandle EventStepTimer;
	FTimerHandle RewardRetryTimer;
};

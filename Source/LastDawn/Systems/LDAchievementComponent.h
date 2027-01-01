#pragma once
#include "CoreMinimal.h"
#include "Components/ActorComponent.h"
#include "Systems/LDInfectionComponent.h" // ELDInfectionStage（感染治愈判定）
#include "LDAchievementComponent.generated.h"

// ============================================================================
// 成就系统（末世生存成就，16 个，全部挂真实存在的事件源）
// - 手机架构：纯事件驱动、无常驻 Tick、零定时器、零轮询。默认均衡档
//   负载为零——只有各系统主动 Notify 的那一瞬间做一次查表/计数。
// - 静默口径：本组件不弹窗、不播音、不直接依赖任何 UI 类。解锁只广播
//   OnAchievementUnlocked，集成层订阅后转发 ULDToastWidget::ShowToast
//   （单槽覆盖式 Toast，见 UI/LDToastWidget.h），与钓鱼反馈同通道。
// - 防重复解锁：已解锁集合 UnlockedIds 为唯一判据，TryUnlock 幂等；
//   读档 ImportState 只恢复集合、不广播（不重播 Toast），未知 Id
//   （旧版本成就下线/坏档）直接丢弃不崩。
// - 只挂主角（玩家）：感染者/NPC 不挂本组件。
// - 存档：已集成 v12——ULDSaveGameEx.AchievementData 字段落地；
//   第 13 个「长夜有伴」（收服伙伴犬）、第 14 个「繁荣庄园」
//   （营地繁荣度达 4 级）、第 15 个「长夜好眠」（首次在床铺
//   睡到黎明）、第 16 个「天降补给」（首次搜空空投补给箱）
//   只往定义表加一条、解锁走既有
//   UnlockedIds 数组，不新增存档字段、不升存档版本：旧档无此
//   Id 即默认未解锁（不破旧档），新档读回旧构建时未知 Id 被
//   ImportState 丢弃。读档补解锁口径见 SyncCompanionDogAdopted
//   与 SyncProsperityManor。
//   ULDSaveSubsystem 显式 ExportState 收集 / ImportState 恢复
//   （不走 ILDSystemSerializable 通用分发，避免与显式收集双写；
//   旧档默认空集合兼容，读档不重播 Toast）。
// - 未编译验证：本机无 UE5 工具链，代码按 UE5.5 API 编写，首次编译/
//   真机 Toast 呈现待构建机与真机确认。
// ============================================================================

// 一条成就的静态定义。TargetCount 为累计型成就的解锁阈值（计数键
// 见 .cpp 各 Notify 推进的 CounterId）；一次性成就 TargetCount=1，
// 由对应 Notify 直接 TryUnlock。
USTRUCT(BlueprintType)
struct LASTDAWN_API FLDAchievementDef
{
	GENERATED_BODY()
	UPROPERTY(EditAnywhere, BlueprintReadWrite) FName Id = NAME_None;
	UPROPERTY(EditAnywhere, BlueprintReadWrite) FText Title;
	UPROPERTY(EditAnywhere, BlueprintReadWrite) FText Description;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, meta = (ClampMin = "1"))
	int32 TargetCount = 1;
	// 分类文案（战斗/生存/营地/探索），成就列表 UI 分组用。
	UPROPERTY(EditAnywhere, BlueprintReadWrite) FText Category;
};

// 存档结构：ULDSaveGameEx.AchievementData（v12 新增），
// ULDSaveSubsystem 收集时 ExportState、读档时 ImportState。
// 旧档（v11 及以前）无此字段反序列化保留默认（空集合/空计数），
// 天然兼容，迁移注释见 LDSaveGameEx.cpp v11->v12。
// ProgressCounters 是累计型成就（击杀/建造/制作/采集/碎片）的进度
// 计数：只存已解锁列表的话，累计进度跨读档清零、玩家要重打（击杀
// 49 只读档归零），故一并落盘；键为内部计数 Id（Kill/Build/Craft/
// Gather/Fragment），与成就 Id 解耦，将来同计数加新档位成就不用改
// 存档结构。Fragment 键是后补的：旧档无此键时 ImportState 从同体
// ULDStoryComponent 的已收集总数同步补齐（见 SyncFragmentProgress
// FromStory），不升存档版本。
USTRUCT(BlueprintType)
struct LASTDAWN_API FLDAchievementSaveData
{
	GENERATED_BODY()
	UPROPERTY(EditAnywhere, BlueprintReadWrite) TArray<FName> UnlockedIds;
	UPROPERTY(EditAnywhere, BlueprintReadWrite) TMap<FName, int32> ProgressCounters;
	// 结构版本，预留字段演进（当前恒 1，Import 对未知高版本只读已知字段）。
	UPROPERTY(EditAnywhere, BlueprintReadWrite) int32 SaveVersion = 1;
};

// 成就解锁：Id + 标题 + 描述（按值快照，监听方回调里读档/重置本
// 组件也不会悬空）。Toast 订阅方拼文案如「成就解锁：首杀」即可，
// 本组件不拼 UI 文案、不选 Toast 风格（静默口径，风格归集成层）。
DECLARE_DYNAMIC_MULTICAST_DELEGATE_ThreeParams(FOnLDAchievementUnlocked,
	FName, AchievementId, FText, Title, FText, Description);
// 累计进度变化：成就列表 UI 可选订阅刷新进度条；未解锁才广播，
// 解锁那一次先广播本委托（Current=Target）再广播 Unlocked。
// 高频计数（采集）每次 Notify 广播一次，无订阅时零开销。
DECLARE_DYNAMIC_MULTICAST_DELEGATE_ThreeParams(FOnLDAchievementProgressChanged,
	FName, AchievementId, int32, Current, int32, Target);

UCLASS(ClassGroup = (LastDawn), meta = (BlueprintSpawnableComponent))
class LASTDAWN_API ULDAchievementComponent : public UActorComponent
{
	GENERATED_BODY()
public:
	ULDAchievementComponent();
	// BeginPlay 只做一件事：自绑同体繁荣度组件的升级委托
	// （「繁荣庄园」事件源）。两组件同在主角构造里创建，
	// BeginPlay 时必已存在、与组件 BeginPlay 先后无关；
	// 同体无繁荣度组件（独立挂载/测试）则不绑、其余成就
	// 照常。仍无 Tick/定时器。
	virtual void BeginPlay() override;

	UPROPERTY(BlueprintAssignable, Category = "Achievement")
	FOnLDAchievementUnlocked OnAchievementUnlocked;
	UPROPERTY(BlueprintAssignable, Category = "Achievement")
	FOnLDAchievementProgressChanged OnAchievementProgressChanged;

	// ---- 定义表（内置 16 个，见 .cpp DefaultDefs）----
	static const TMap<FName, FLDAchievementDef>& DefaultDefs();
	const FLDAchievementDef* FindDef(FName AchievementId) const;
	UFUNCTION(BlueprintPure, Category = "Achievement")
	TArray<FName> GetAllAchievementIds() const;

	// ---- 查询 ----
	UFUNCTION(BlueprintPure, Category = "Achievement")
	bool IsUnlocked(FName AchievementId) const { return UnlockedIds.Contains(AchievementId); }
	UFUNCTION(BlueprintPure, Category = "Achievement")
	int32 GetUnlockedCount() const { return UnlockedIds.Num(); }
	// 已解锁 Id 列表（按值返回；顺序为解锁先后，读档后为存档顺序）。
	UFUNCTION(BlueprintPure, Category = "Achievement")
	TArray<FName> GetUnlockedIds() const { return UnlockedIds; }
	// 某成就当前进度（一次性成就解锁后返回 TargetCount，未解锁 0；
	// 未知 Id 返回 0）。成就列表 UI 显示「37/50」用。
	UFUNCTION(BlueprintPure, Category = "Achievement")
	int32 GetProgress(FName AchievementId) const;

	// ---- 解锁入口 ----
	// 通用解锁：未知 Id / 已解锁返回 false（防重复，幂等）；首次解锁
	// 记录集合、标存档脏、广播 OnAchievementUnlocked 并返回 true。
	// 各 Notify 内部都走它；剧情结局等一次性事件集成层也可直调。
	UFUNCTION(BlueprintCallable, Category = "Achievement")
	bool TryUnlock(FName AchievementId);

	// ---- 事件入口（各系统调用，与 ULDQuestComponent::Notify* 同风格；
	// 集成时在既有 Notify 调用点旁并列加一行即可，见文件末尾）----
	// 击杀感染者：首杀 + 累计 50 杀。InfectedType 当前只作日志/将来
	// 分种成就预留，不参与判定（与 Quest.NotifyKilled 同入参）。
	UFUNCTION(BlueprintCallable, Category = "Achievement|Notify")
	void NotifyKilled(FName InfectedType);
	// 区域清剿完成一区（ULDStoryComponent::MarkZoneCleared 成功 /
	// ALDZoneStronghold::OnZoneStrongholdCleared 时调）。
	UFUNCTION(BlueprintCallable, Category = "Achievement|Notify")
	void NotifyZoneCleared(FName ZoneId);
	// 熬过一个夜袭夜晚（ULDQuestComponent::NotifyNightRaidSurvived
	// 同调用点并列调；DayNight 黎明结算已保证一夜只报一次且当夜
	// 死过不报，见 LDDayNightCycle 注释，本函数不重复做幂等守卫，
	// 防重复解锁由 TryUnlock 兜底）。
	UFUNCTION(BlueprintCallable, Category = "Achievement|Notify")
	void NotifyNightSurvived();
	// 收竿渔获：bIsBigFish = (Result.Tier == ELDFishingCatchTier::BigFish)，
	// 集成层在 ALDFishingSpot::OnFishingCaught 回调里映射后传入
	// （本组件不 include 钓鱼头文件，避免 Systems->World 耦合）。
	// 小鱼/杂物不解锁（bIsBigFish=false 直接无操作）。
	UFUNCTION(BlueprintCallable, Category = "Achievement|Notify")
	void NotifyFishCaught(bool bIsBigFish);
	// 作物收获一次（ALDCropPlot::OnCropHarvested 回调时调；
	// YieldCount 为产出数量，<=0 视为无效收获不解锁）。
	UFUNCTION(BlueprintCallable, Category = "Achievement|Notify")
	void NotifyCropHarvested(int32 YieldCount);
	// 放置一件建造构件：累计 10 件（Quest.NotifyBuilt 同调用点并列调；
	// 拆除/倒塌不扣减——成就是「造过 10 件」不是「现存 10 件」）。
	UFUNCTION(BlueprintCallable, Category = "Achievement|Notify")
	void NotifyBuilt(FName PieceId);
	// 感染阶段跨越：由轻度及以上回到无症状才解锁「脱离感染」
	// （ULDInfectionComponent::OnStageChanged 转发；自然衰减/篝火
	// 休息/用药压回无症状都算，死亡 ResetForRespawn 清零也会触发
	// 阶段变化——集成层若不想让死亡算治愈，转发时先查玩家存活，
	// 见文件末尾接线点）。NewStage 非 None 或 OldStage 为 None 无操作。
	UFUNCTION(BlueprintCallable, Category = "Achievement|Notify")
	void NotifyInfectionStageChanged(ELDInfectionStage OldStage, ELDInfectionStage NewStage);
	// 护甲装备状态变化后调，EquippedCount 传
	// ULDEquipmentComponent::GetEquippedCount()；三槽集齐（>=3）解锁。
	// 卸下/损坏后件数回落不收回成就（已解锁不撤销）。
	UFUNCTION(BlueprintCallable, Category = "Achievement|Notify")
	void NotifyArmorEquipped(int32 EquippedCount);
	// 制作完成：累计产出 25 件（Quest.NotifyCrafted 同调用点并列调，
	// Count 为本次产出数量，<=0 无操作）。
	UFUNCTION(BlueprintCallable, Category = "Achievement|Notify")
	void NotifyCrafted(FName RecipeId, int32 Count);
	// 采集获得：累计 100 个（Quest.NotifyGathered 同调用点并列调，
	// Count 为本次获得数量，<=0 无操作）。
	UFUNCTION(BlueprintCallable, Category = "Achievement|Notify")
	void NotifyGathered(FName ItemId, int32 Count);
	// 环境叙事碎片收集：TotalCollected 传
	// ULDStoryComponent::OnFragmentCollected 的总数参数，达 10 解锁。
	// 判定用外部权威总数，同时把总数镜像进 ProgressCounters 的
	// Fragment 键（取最大值防回退），GetProgress 才读得到——此前只
	// 广播委托不落计数，读档后首开成就面板恒显示 0/10。
	UFUNCTION(BlueprintCallable, Category = "Achievement|Notify")
	void NotifyFragmentCollected(int32 TotalCollected);
	// 收服伙伴犬（ALDCompanionDog::OnAdopted 回调时调，主角
	// HandleDogAdopted 转发）：一次性成就「长夜有伴」，直接
	// TryUnlock（广播 Toast + 标存档脏）。无入参——本组件不
	// include World/LDCompanionDog.h，避免 Systems->World 耦合
	// （与 NotifyFishCaught 传 bool 同口径）。重复收服不存在
	// （犬收服后不可逆），TryUnlock 幂等兜底。
	UFUNCTION(BlueprintCallable, Category = "Achievement|Notify")
	void NotifyCompanionDogAdopted();
	// 营地繁荣度升到 NewLevel 级（ULDCampProsperityComponent::
	// OnProsperityLevelUp 转发，本组件 BeginPlay 自绑同体繁荣度
	// 组件，见 .cpp）：达 4 级解锁「繁荣庄园」。阈值选 4 级的
	// 理由：繁荣度等级名 4 级正名为「繁荣庄园」（5 级「曙光
	// 要塞」520 分需大庄园+满人口，属终局目标，拿它当唯一
	// 繁荣成就多数玩家整局摸不到）；4 级 360 分需自建营地成型
	// +设施人口齐备，是可达成的里程碑。掉级不撤销（成就不
	// 回收），NewLevel<4 无操作，TryUnlock 幂等防重复。
	UFUNCTION(BlueprintCallable, Category = "Achievement|Notify")
	void NotifyProsperityLevelReached(int32 NewLevel);
	// 首次在床铺成功睡到黎明（ALDBedroll::Interact 成功后调）：
	// 一次性成就「长夜好眠」，直接 TryUnlock（广播 Toast + 标
	// 存档脏）。无入参——本组件不 include World/LDBedroll.h，
	// 避免 Systems->World 耦合（与 NotifyCompanionDogAdopted
	// 同口径）；重复睡眠 TryUnlock 幂等兜底。
	UFUNCTION(BlueprintCallable, Category = "Achievement|Notify")
	void NotifySlept();
	// 首次搜空空投补给箱（ALDAirdropEvent::OnLootEmptied 回调
	// 时调，主角 HandleAirdropLootEmptied 转发，集成点见文件
	// 末尾）：一次性成就「天降补给」，直接 TryUnlock（广播
	// Toast + 标存档脏）。无入参——本组件不 include
	// World/LDAirdropEvent.h，避免 Systems->World 耦合（与
	// NotifySlept 同口径）。满包只搜走一部分不触发本函数：
	// OnLootEmptied 只在 ConsumeLoot 把箱内扣到空那一刻广播，
	// 部分扣除/超时消失都不广播；重复搜空 TryUnlock 幂等
	// 兜底不重复弹。无读档补解锁：空投不进存档、搜空是一次性
	// 事件无世界真值可对账，本成就上线前搜空过的玩家下次搜空
	// 即解锁（空投每轮重投，不存在永久错过，同伙伴犬/繁荣度
	// 的不可逆达成不同，故不设 Sync 校准）。
	UFUNCTION(BlueprintCallable, Category = "Achievement|Notify")
	void NotifyAirdropLooted();

	// 碎片进度校准：从同体 ULDStoryComponent::GetCollectedFragment
	// Count() 同步初始进度，与已有 Fragment 计数取最大值防回退；
	// 达标但未解锁时静默补解锁（不广播、不标脏——正常流程收集到
	// 第 10 件时 Notify 已解锁并弹 Toast，这里只兜旧档/成就系统
	// 上线前已集齐的情况，补解锁状态下次存档落盘、读档可由剧情
	// 数据再推导，不丢）。同体无剧情组件时无操作。
	// 调用点：ImportState 恢复后（存档恢复顺序里剧情组件先于成就
	// 恢复，见 ULDSaveSubsystem::ApplyLoadedState，同步到的是读档
	// 后的真值）+ 成就面板每次打开 RefreshAll 前再校准一次（防
	// 恢复顺序将来调整/其他恢复路径漏同步，面板首开不显 0）。
	UFUNCTION(BlueprintCallable, Category = "Achievement")
	void SyncFragmentProgressFromStory();

	// 伙伴犬补解锁校准：bHasCompanionDog 为真（世界里犬已收服）
	// 且「长夜有伴」未解锁时静默补解锁——不广播 Toast、不标脏，
	// 口径同 SyncFragmentProgressFromStory 的静默补解锁。理由：
	// 本成就上线前已收服犬的存档（犬状态 v13 已落盘、成就表
	// 当时只有 12 个）里 UnlockedIds 没有此 Id，而犬收服不可逆、
	// OnAdopted 不会再触发，不补则这类玩家永久错过；补解锁只认
	// 「犬当前确实已收服」这一世界真值，防刷面为零——达成条件
	// 本身就是收服，重复读档/开面板只会幂等命中已解锁集合，
	// 无奖励可重复领取。bHasCompanionDog 为假时无操作，绝不
	// 撤销已解锁（成就不回收，与护甲件数回落同口径）。
	// 为什么不在 ImportState 里做：成就恢复在伙伴犬恢复之前
	// （见 ULDSaveSubsystem::ApplyPlayerAndWorldState 顺序），
	// 那一刻犬还是读档前状态，查它会误判（新开局读已收服档
	// 查到未收服漏补、同局读旧档查到已收服误补）；且犬
	// ImportState 不广播 OnAdopted。故校准放在犬状态已成真值
	// 之后的两处事件点：①成就面板 RefreshAll 打开时（弱引用
	// 缓存犬、只查 IsAdopted，见 LDAchievementListWidget）；
	// ②主角 BindCompanionDogDelegates 绑到已收服犬时（读档后
	// 首次与犬交互）。补解锁状态下次存档 ExportState 落盘；
	// 在此之前每次读档都可由犬状态再推导，不丢。
	UFUNCTION(BlueprintCallable, Category = "Achievement")
	void SyncCompanionDogAdopted(bool bHasCompanionDog);

	// 繁荣庄园补解锁校准：同体繁荣度组件历史最高等级
	// GetHighestLevel()>=4 且未解锁时静默补解锁——不广播
	// Toast、不标脏，口径同 SyncCompanionDogAdopted。理由：
	// 本成就上线前已把营地升到 4 级以上的存档 UnlockedIds 无
	// 此 Id，而升级委托只在跨级那一刻广播、不会重播，不补则
	// 这类玩家要等掉级再升回才解锁；历史最高等级已随繁荣度
	// 存档落盘（v17 ProsperityData），是权威真值，防刷面为
	// 零（达成条件本身就是到过 4 级）。调用点：①繁荣度组件
	// 静默复算后（RecalculateNow bSilent 分支，含读档
	// ImportState 的静默复算与开局首次静默复算——这两处不
	// 广播升级委托，正常游玩跨级走非静默广播+Toast，不经
	// 本函数抢先静默解锁）；②成就面板 RefreshAll 打开时
	// 兜底（与伙伴犬校准并列）。不在本组件 ImportState 里做：
	// 成就恢复早于繁荣度恢复（繁荣度在建造/世界之后最后
	// 恢复），那一刻历史最高还是读档前值会误判。同体无繁荣
	// 度组件时无操作；补解锁状态下次存档落盘，此前每次读档
	// 可由历史最高等级再推导，不丢。
	UFUNCTION(BlueprintCallable, Category = "Achievement")
	void SyncProsperityManor();

	// ---- 存档收集/恢复（主线集成，见文件末尾）----
	FLDAchievementSaveData ExportState() const;
	// 恢复：只保留定义表内已知 Id、去重；进度计数钳到非负。
	// 不广播解锁/进度委托（读档不重播 Toast）、不标存档脏
	// （读档本身不是状态变更，与感染/装备组件同口径）。恢复后
	// 调 SyncFragmentProgressFromStory 校准碎片进度（旧档无
	// Fragment 计数键时靠剧情已收集总数补齐，首开面板不显 0）。
	void ImportState(const FLDAchievementSaveData& Data);

private:
	// 已解锁集合（顺序=解锁先后；Contains 判定防重复，16 个量级
	// 线性查找零成本，不另建 TSet 双写）。
	TArray<FName> UnlockedIds;
	// 累计计数（Kill/Build/Craft/Gather/Fragment），随存档落盘。
	TMap<FName, int32> ProgressCounters;

	// 累计推进：CounterId 计数 += Delta 后，检查 AchievementId 是否
	// 达 TargetCount 解锁；未达标广播进度。已解锁时只更新计数不广播
	// （计数继续涨供将来同计数新档位成就/统计用）。
	void AdvanceCounter(FName CounterId, FName AchievementId, int32 Delta);
	// 繁荣度升级委托转发（签名对齐 FOnLDProsperityLevelUp）：
	// 只取 NewLevel 走 NotifyProsperityLevelReached，等级名/
	// 是否首次不参与判定（掉级升回同样达标，TryUnlock 防重复）。
	UFUNCTION() void HandleProsperityLevelUp(int32 NewLevel, FText LevelName, bool bFirstTime);
};

// ============================================================================
// 集成接线点（已集成，记录实际接线位置）：
// 1. 主角 ALDPlayerCharacter 构造里挂 ULDAchievementComponent（与任务/
//    剧情/感染/装备并列，CreateDefaultSubobject），只挂玩家。
// 2. Toast 订阅（静默口径，只走 Toast 不弹窗）：HUD 在绑钓鱼反馈的
//    同处绑 OnAchievementUnlocked，回调里调既有 Toast 通道
//    ULDToastWidget::ShowToast(FText::Format「成就解锁：{0}」, 标题)
//    ——单槽覆盖式，与钓鱼提示互覆盖可接受（成就低频）；风格用
//    Normal 即可，不要 Urgent 闪烁。成就列表 UI（将来）绑
//    OnAchievementProgressChanged 刷新进度，不绑也不影响解锁。
// 3. 各 Notify 调用方（都在既有事件点旁并列加一行，不改原逻辑）：
//    - NotifyKilled / NotifyBuilt / NotifyCrafted / NotifyGathered：
//      现有调 ULDQuestComponent 同名 Notify 的每一处旁并列调本组件
//      同名函数（入参对齐：Crafted 本组件只要 RecipeId+Count，
//      Quest 多一个 OutputItemId 不用传）。
//    - NotifyNightSurvived：调 Quest.NotifyNightRaidSurvived 处并列。
//    - NotifyZoneCleared：ULDStoryComponent::MarkZoneCleared 返回
//      true 后，或 ALDZoneStronghold::OnZoneStrongholdCleared 回调里。
//    - NotifyFishCaught：ALDFishingSpot::OnFishingCaught 回调里传
//      Result.Tier == ELDFishingCatchTier::BigFish。
//    - NotifyCropHarvested：ALDCropPlot::OnCropHarvested 回调里传
//      Result.YieldCount。
//    - NotifyInfectionStageChanged：主角绑
//      ULDInfectionComponent::OnStageChanged 转发；转发前查生存组件
//      IsAlive，死亡清零触发的那次不转发（防死亡算治愈）。
//    - NotifyArmorEquipped：主角绑 ULDEquipmentComponent::
//      OnEquipmentChanged 后传 GetEquippedCount()（损坏自动卸下
//      也会触发，件数回落无操作，安全）。
//    - NotifyFragmentCollected：主角/HUD 绑 ULDStoryComponent::
//      OnFragmentCollected，传其 TotalCollected 参数。
//    - NotifyCompanionDogAdopted：主角 HandleDogAdopted（已绑
//      ALDCompanionDog::OnAdopted）直调；读档已收服犬的静默
//      补解锁见 SyncCompanionDogAdopted 注释（面板 RefreshAll
//      与 BindCompanionDogDelegates 两处校准）。注意收服时
//      OnAdopted 先于犬侧 OnDogMessage 广播，两条都走 HUD
//      单槽 Toast，后到的犬短句会覆盖成就 Toast——成就照常
//      记录、面板可见，Toast 呈现待 HUD 队列/文案合并批次。
//    - NotifyProsperityLevelReached：本组件 BeginPlay 自绑同体
//      ULDCampProsperityComponent::OnProsperityLevelUp 转发
//      （与主角 HandleProsperityLevelUp 发奖励并列订阅，互不
//      影响）；静默补解锁见 SyncProsperityManor 注释（繁荣度
//      静默复算分支 + 面板 RefreshAll 两处校准）。
//    - NotifyAirdropLooted：主角绑 ALDAirdropEvent::
//      OnLootEmptied（与 OnLootRequested 同处 AddUniqueDynamic，
//      Interact 分支补绑 + BeginPlay 预绑），回调
//      HandleAirdropLootEmptied 里直调本函数。注意广播发生在
//      HandleAirdropLootRequested 逐项 ConsumeLoot 循环内、
//      搜刮汇总 Toast 之前，两条同走 HUD 单槽 Toast，后到的
//      汇总会覆盖成就 Toast——成就照常记录、面板可见（同
//      伙伴犬收服的已知覆盖，待 HUD 队列/文案合并批次）。
//      成就列表 UI
//      数据驱动（GetAllAchievementIds 遍历定义表、总数动态
//      统计），新成就自动显示，无需改 UI 列表逻辑。
// 4. 存档：ULDSaveGameEx.AchievementData 已落地（v12），
//    ULDSaveSubsystem 显式 ExportState/ImportState；旧档默认空
//    集合兼容。不走 ILDSystemSerializable 通用分发（防双写）。
// 5. 未验证：未编译（本机无 UE5）、Toast 文案/时长真机未验、
//    累计阈值（50 杀/10 建造/25 制作/100 采集/10 碎片）为骨架值
//    待真机手玩调；成就列表 UI 本批未做（只有数据与委托）。
// ============================================================================

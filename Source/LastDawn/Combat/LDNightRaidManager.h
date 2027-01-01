#pragma once
#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "Combat/LDCombatTypes.h"
#include "LDNightRaidManager.generated.h"

class ULDInfectedData;
class ALDObjectPool;
class ALDInfectedCharacter;
class ALDBloodMoonManager;
class ULDSurvivalComponent;

// 波次表一条：一波的预算与构成约束（数据驱动，关卡里直接填或做 DataAsset 引用）
USTRUCT(BlueprintType)
struct LASTDAWN_API FLDWaveDefinition
{
	GENERATED_BODY()

	// 本波刷怪预算点数（种类按 ULDInfectedData::SpawnBudgetCost 扣点）
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Raid") int32 Budget = 10;
	// 波次开始延迟（秒，上一波清完后）
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Raid") float DelayBeforeWave = 8.f;
	// 本波允许的种类（空 = 全部已解锁种类）
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Raid") TArray<ELDInfectedSpecies> AllowedSpecies;
	// 本波是否带 Boss（最后一波/特殊夜）
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Raid") bool bSpawnBoss = false;
};

// 夜袭结局：清完全部波次（天亮前）/ 撑到天亮退潮（EndRaid）。
// EndRaid 也可被外部强制调用，此时同样按 DawnEnd 出战报，
// 文案只写「夜袭结束」不冒充撑到天亮（见 FormatReportText）。
UENUM(BlueprintType)
enum class ELDNightRaidOutcome : uint8
{
	ClearedAllWaves UMETA(DisplayName = "清剿全部波次"),
	DawnEnd         UMETA(DisplayName = "天亮退潮")
};

// 夜袭评级（口径见 Docs/NightRaidReport.md）：
// 分数 0~100 = 波次进度 40 + 击杀占比 30 + 玩家状态 20 + 建筑完好 10，
// S>=90 / A>=75 / B>=55 / C<55；当夜玩家死过评级封顶 C（分数同步钳到 54）。
UENUM(BlueprintType)
enum class ELDNightRaidGrade : uint8
{
	S UMETA(DisplayName = "S"),
	A UMETA(DisplayName = "A"),
	B UMETA(DisplayName = "B"),
	C UMETA(DisplayName = "C")
};

// 一夜夜袭战报（纯数据，结算时按值生成并广播）。
// 重要：本结构体只统计、不发奖。存活奖励既有两条线且都不归本类：
// ①普通夜袭存活奖由 ALDDayNightCycle 黎明调
//   ULDQuestComponent::NotifyNightRaidSurvived 发放（废铁/旧世币）；
// ②血月存活奖由集成层监听 ALDBloodMoonManager::OnBloodMoonSurvived
//   发放（幂等锚点在其存档 LastSurvivedBloodMoonDay）。
// 血月夜同时是夜袭夜，两条线按既有口径各自结算；本战报只用
// bBloodMoonNight/BloodMoonDay 标注「这是血月夜」，绝不据此再发一份，
// HUD 也不要把战报当发奖入口。详见 Docs/NightRaidReport.md。
USTRUCT(BlueprintType)
struct LASTDAWN_API FLDNightRaidReport
{
	GENERATED_BODY()

	// 夜袭所属天数（StartRaid 的 DayCount，入夜那天；跨午夜不递增）
	UPROPERTY(BlueprintReadOnly, Category = "Raid|Report") int32 DayCount = 0;
	// 是否血月夜（入夜时读 ALDBloodMoonManager 判定；无管理器恒 false）
	UPROPERTY(BlueprintReadOnly, Category = "Raid|Report") bool bBloodMoonNight = false;
	// 血月天数（非血月夜为 0）
	UPROPERTY(BlueprintReadOnly, Category = "Raid|Report") int32 BloodMoonDay = 0;
	UPROPERTY(BlueprintReadOnly, Category = "Raid|Report")
	ELDNightRaidOutcome Outcome = ELDNightRaidOutcome::DawnEnd;
	UPROPERTY(BlueprintReadOnly, Category = "Raid|Report")
	ELDNightRaidGrade Grade = ELDNightRaidGrade::C;
	// 综合分 0~100（四舍五入整数，评级按未取整分判定后死过再封顶）
	UPROPERTY(BlueprintReadOnly, Category = "Raid|Report") int32 Score = 0;
	// 本夜夜袭持续时长（秒，StartRaid 到结算；清剿提前结束则更短）
	UPROPERTY(BlueprintReadOnly, Category = "Raid|Report") float DurationSeconds = 0.f;

	UPROPERTY(BlueprintReadOnly, Category = "Raid|Report") int32 WavesTotal = 0;
	// 已清完波数（清剿结局 = WavesTotal；天亮退潮 = 当前波之前已清完的）
	UPROPERTY(BlueprintReadOnly, Category = "Raid|Report") int32 WavesCompleted = 0;
	// 本夜实际刷出总数（含 Boss；天亮时还在队列里没刷出的不算）
	UPROPERTY(BlueprintReadOnly, Category = "Raid|Report") int32 SpawnedTotal = 0;
	// 本夜击杀数（夜袭刷出个体死亡数，含陷阱/建筑等非玩家击杀；
	// 死亡前已被其它路径 Destroy 的个体巡检检不出，不计，见 cpp）
	UPROPERTY(BlueprintReadOnly, Category = "Raid|Report") int32 KillCount = 0;
	// 其中精英击杀（ALDInfectedCharacter::bIsElite，血月夜才有）
	UPROPERTY(BlueprintReadOnly, Category = "Raid|Report") int32 EliteKillCount = 0;
	// 其中 Boss 击杀
	UPROPERTY(BlueprintReadOnly, Category = "Raid|Report") int32 BossKillCount = 0;
	// 结算时仍存活数（天亮退潮回池前计数；清剿结局恒 0）
	UPROPERTY(BlueprintReadOnly, Category = "Raid|Report") int32 RemainingAlive = 0;

	// 玩家本夜累计受伤（约计：现有 0.5s 巡检节拍采样血量、只累加
	// 落差，覆盖感染者直扣等不走 OnDamaged 的路径；0.5s 内先掉血
	// 后回血的部分会互相抵消，略低估。无玩家/生存组件时为 0）
	UPROPERTY(BlueprintReadOnly, Category = "Raid|Report") float PlayerDamageTaken = 0.f;
	// 采样期间玩家 MaxHealth（评级玩家状态项的分母；0 = 没采到玩家）
	UPROPERTY(BlueprintReadOnly, Category = "Raid|Report") float PlayerMaxHealth = 0.f;
	UPROPERTY(BlueprintReadOnly, Category = "Raid|Report") int32 PlayerDeathCount = 0;
	UPROPERTY(BlueprintReadOnly, Category = "Raid|Report") bool bPlayerDied = false;

	// 建筑统计（入夜快照 ALDBuildPiece 的 Health、结算时对比；
	// 夜里新建的构件不在快照内不统计，修缮会抵消部分受损）
	UPROPERTY(BlueprintReadOnly, Category = "Raid|Report") int32 BuildingCountAtStart = 0;
	// 入夜时建筑总血量（评级建筑项分母）
	UPROPERTY(BlueprintReadOnly, Category = "Raid|Report") float BuildingHealthAtStart = 0.f;
	// 本夜受损构件数（结算时血量低于入夜、或已倒塌）
	UPROPERTY(BlueprintReadOnly, Category = "Raid|Report") int32 BuildingsDamaged = 0;
	// 其中倒塌数（入夜存在、结算时已销毁或血量 <=0）
	UPROPERTY(BlueprintReadOnly, Category = "Raid|Report") int32 BuildingsCollapsed = 0;
	// 建筑总受损量（各构件血量落差之和，倒塌按入夜血量全额计）
	UPROPERTY(BlueprintReadOnly, Category = "Raid|Report") float BuildingDamageTaken = 0.f;
};

// 夜袭波次管理器：入夜刷怪、天亮退潮。预算制选怪（天数越后预算越高、种类越全），
// 全部走对象池，同屏存活上限保手机帧率（超上限排队等空位）。
// 与昼夜系统对接：ALDDayNightCycle 入夜时调 StartRaid(DayCount)，天亮调 EndRaid()。
// 手机口径：0.5s 降频 Tick 只管刷怪队列与存活计数；刷怪间隔错峰防同帧尖峰。
DECLARE_DYNAMIC_MULTICAST_DELEGATE_TwoParams(FOnLDRaidWaveStarted, int32, WaveIndex, int32, TotalWaves);
DECLARE_DYNAMIC_MULTICAST_DELEGATE(FOnLDRaidCleared);
DECLARE_DYNAMIC_MULTICAST_DELEGATE(FOnLDRaidEnded);
// 战报就绪：每夜只广播一次，在 OnRaidCleared/OnRaidEnded 之前。
// HUD 订阅本委托显示 FormatReportText(Report) 即可；不要在此发奖
// （存活奖既有两条线见 FLDNightRaidReport 注释）。
DECLARE_DYNAMIC_MULTICAST_DELEGATE_OneParam(FOnLDNightRaidReportReady,
	const FLDNightRaidReport&, Report);

UCLASS()
class LASTDAWN_API ALDNightRaidManager : public AActor
{
	GENERATED_BODY()
public:
	ALDNightRaidManager();

	// 可用种类数据（五种各一个 DataAsset，编辑器里填）
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Raid") TArray<ULDInfectedData*> SpeciesData;
	// 波次表（空则按天数自动生成：预算 = 基础 + 天数×成长，波数随天数增加）
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Raid") TArray<FLDWaveDefinition> WaveTable;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Raid") int32 BaseBudget = 8;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Raid") int32 BudgetPerDay = 4;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Raid") int32 MaxWaves = 5;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Raid|Spawn") TSubclassOf<ALDInfectedCharacter> InfectedClass;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Raid|Spawn") TSubclassOf<AActor> BossClass;
	UPROPERTY(BlueprintReadWrite, Category = "Raid|Spawn") ALDObjectPool* ObjectPool = nullptr;
	// 同屏存活上限（手机性能红线：均衡档建议 14，流畅档 10，极致档 20；画质线可动态调）
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Raid|Spawn") int32 MaxAlive = 14;
	// 刷怪环：以玩家/营地为中心，环半径内随机点（太近刷脸、太远走半天）
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Raid|Spawn") float SpawnRingMinRadius = 2600.f;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Raid|Spawn") float SpawnRingMaxRadius = 3800.f;
	// 刷怪错峰间隔（秒/只）
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Raid|Spawn") float SpawnInterval = 0.7f;
	// 尸体停留后回池（秒，留倒地表现时间）
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Raid|Spawn") float CorpseLingerSeconds = 4.f;

	UPROPERTY(BlueprintReadOnly, Category = "Raid") bool bRaidActive = false;
	UPROPERTY(BlueprintReadOnly, Category = "Raid") int32 CurrentWaveIndex = -1;
	UPROPERTY(BlueprintReadOnly, Category = "Raid") int32 AliveCount = 0;

	UPROPERTY(BlueprintAssignable, Category = "Raid") FOnLDRaidWaveStarted OnWaveStarted;
	UPROPERTY(BlueprintAssignable, Category = "Raid") FOnLDRaidCleared OnRaidCleared; // 全部波次清完（天亮前）
	UPROPERTY(BlueprintAssignable, Category = "Raid") FOnLDRaidEnded OnRaidEnded;     // 天亮退潮/强制结束
	UPROPERTY(BlueprintAssignable, Category = "Raid|Report") FOnLDNightRaidReportReady OnReportReady;

	// 最近一夜战报（结算后可读，下一夜 StartRaid 不清零、结算时覆盖；
	// bHasLastReport=false 表示本局还没结算过任何一夜）
	UPROPERTY(BlueprintReadOnly, Category = "Raid|Report") FLDNightRaidReport LastReport;
	UPROPERTY(BlueprintReadOnly, Category = "Raid|Report") bool bHasLastReport = false;

	UFUNCTION(BlueprintCallable, Category = "Raid") void StartRaid(int32 DayCount);
	UFUNCTION(BlueprintCallable, Category = "Raid") void EndRaid();
	// 战报多行文本（HUD 直接显示；血月夜标题标注血月，普通夜不提）。
	// 纯函数：同 Report 恒同文案，不读世界状态。
	UFUNCTION(BlueprintPure, Category = "Raid|Report")
	static FText FormatReportText(const FLDNightRaidReport& Report);
	// 最近一夜战报文本（无战报返回空文本，HUD 据此决定显不显示）
	UFUNCTION(BlueprintPure, Category = "Raid|Report") FText GetLastReportText() const
	{
		return bHasLastReport ? FormatReportText(LastReport) : FText::GetEmpty();
	}
	// 预热对象池（白天调用）：预先 Spawn 一批隐藏备用，夜里刷怪零 Spawn 尖峰
	UFUNCTION(BlueprintCallable, Category = "Raid") void PrewarmPool(int32 Count);

	virtual void Tick(float DeltaSeconds) override;

private:
	TArray<FLDWaveDefinition> ActiveWaves;
	TArray<ULDInfectedData*> SpawnQueue;   // 待刷队列（预算已扣、同屏满时排队）
	TArray<AActor*> AliveInfected;         // 存活追踪（死亡回调移除）
	int32 CurrentDay = 1;
	float NextSpawnTime = 0.f;
	float NextWaveTime = 0.f;
	bool bBossSpawnedThisWave = false;
	// 血月管理器缓存（精英选种用，口径同 LDSpawnDirector）
	TWeakObjectPtr<ALDBloodMoonManager> BloodMoon;
	double LastBloodMoonSearchTime = -100.0;

	void BuildWavesForDay(int32 DayCount);
	void StartNextWave();
	void FillSpawnQueue(const FLDWaveDefinition& Wave);
	ULDInfectedData* PickSpecies(int32 RemainingBudget, const FLDWaveDefinition& Wave) const;
	void SpawnOne(ULDInfectedData* Data);
	void SpawnBoss();
	FVector PickSpawnLocation() const;
	// 存活巡检（0.5s Tick 内）：死亡者记时间、停留够久回池。
	// 不用死亡委托是因为委托签名不带死者本体，巡检更稳且开销可忽略（同屏 ≤20）。
	// 弱引用键：尸体被其它路径 Destroy/GC 后键自动失效，不悬空。
	// TWeakObjectPtr 自带 GetTypeHash（WeakObjectPtrTemplates.h），可作 TMap 键；
	// 但失效键的哈希会变“逻辑空”落错桶，Contains 查不到，须迭代清理（见 cpp）。
	TMap<TWeakObjectPtr<AActor>, float> CorpseDeathTimes;
	void CheckAliveAndCorpses();
	void ReleaseCorpse(AActor* Corpse);

	// —— 战报采集（事件 + 现有 0.5s 巡检节拍，不新增 Tick/定时器）——
	// 找/缓存血月管理器（SpawnOne 精英选种与 StartRaid 标注共用，
	// 5s 搜索节流同原口径）
	ALDBloodMoonManager* ResolveBloodMoonManager();
	// 入夜重置采集器：计数清零、玩家血量基线、建筑快照、血月标注
	void ResetReportCollectors();
	// 玩家血量采样（StartRaid/现有 Tick/结算各一次）：只累加落差。
	// 不用 OnDamaged 是因为它有 0.08s 表现节流且感染者直扣路径
	// 根本不广播它，累加会系统性低估（见 Docs/NightRaidReport.md）
	void SamplePlayerHealth();
	// 玩家死亡回调（StartRaid 时绑生存组件 OnDeath，AddUniqueDynamic
	// 跨夜不重复绑；只在夜袭进行中计数）
	UFUNCTION() void HandlePlayerDeathForReport();
	// 结算战报：算分评级、写 LastReport、广播 OnReportReady。
	// 一夜只结算一次（bReportSettledThisRaid 守卫），须在退潮回池前
	// 调用以便统计 RemainingAlive 与建筑现状。本函数不发任何奖励。
	void SettleReport(ELDNightRaidOutcome Outcome);

	float RaidStartTimeSeconds = 0.f;
	bool bReportSettledThisRaid = true; // 未开袭时视为已结算，防误报
	bool bBloodMoonNightThisRaid = false;
	int32 BloodMoonDayThisRaid = 0;
	int32 SpawnedTotalThisRaid = 0;
	int32 KillCountThisRaid = 0;
	int32 EliteKillCountThisRaid = 0;
	int32 BossKillCountThisRaid = 0;
	// 本夜刷出的 Boss（弱引用集，死亡检出时判 Boss 击杀；
	// Boss 是 ALDInfectedCharacter 子类且永不精英，不能靠精英标区分）
	TSet<TWeakObjectPtr<AActor>> SpawnedBossesThisRaid;
	float PlayerDamageTakenThisRaid = 0.f;
	float PlayerMaxHealthThisRaid = 0.f;
	float PlayerLastSampledHealth = 0.f;
	bool bHasPlayerHealthSample = false;
	int32 PlayerDeathCountThisRaid = 0;
	TWeakObjectPtr<ULDSurvivalComponent> PlayerSurvivalForReport;
	// 入夜建筑快照：构件 -> 入夜血量（弱键，倒塌销毁后键失效即判倒塌）
	TMap<TWeakObjectPtr<AActor>, float> BuildingHealthSnapshot;
	float BuildingHealthAtStartThisRaid = 0.f;
};

#pragma once
#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "LDQualitySettings.h"
#include "Systems/LDItemTypes.h"      // FLDItemAmount（野生动物死亡产出委托签名）
#include "TimerManager.h"
#include "World/LDWildlifeAnimal.h"   // ELDWildlifeSpecies + OnWildlifeDied 签名
#include "LDSpawnDirector.generated.h"

class ALDInfectedCharacter;
class ALDObjectPool;
class ALDDayNightCycle;
class ALDZoneStronghold;
class ALDLootDrop;
class ALDGenerator;
class ALDBloodMoonManager;
class ULDSeasonComponent;

// 刷怪调度（手机架构）：不开 Tick，0.5s 定时器分级调度。
// - 环境感染者在玩家周围环带（35~55m）刷出（波次据点定向刷怪见下，
//   在据点圆心环带刷），>90m 回收进对象池，不常驻全图。
// - 营地安全区内不刷怪；已清剿据点（ALDZoneStronghold）抑制范围内
//   也不刷——刷怪点落入某据点半径且该据点 ShouldSpawnInfected() 为
//   false 时本拍换点重试。据点列表 BeginPlay 缓存弱指针，2Hz 调度里
//   查（每区一个、最多七个，不每帧遍历全关卡）；关卡里没放据点时
//   行为与接据点前完全一致。流式加载后新进的据点调
//   RefreshStrongholdCache() 补缓存。
// - 刷怪注册进据点的策略（防软锁，关键）：环境环带刷怪是无限补员
//   （2Hz 补到上限），绝不能把环境怪注册进已封口的预置怪据点——杀一只
//   补一只、存活永远归不了零，该区永远清不完。所以只注册进「波次
//   据点」：bAutoSealOnBeginPlay=false、尚未封口、ExpectedInfectedCount>0、
//   未清剿。环境怪还要求刷怪点落在其抑制范围内（多个重叠取圆心最近
//   者）；定向波次怪（下条）由本类选定目标据点后直接注册，不受刷怪点
//   位置限制。注册后
//   调 SealStronghold() 武装待封口：注册总数达 Expected 时据点自动
//   封口，封口后本类不再往里注册，补员就此截断，玩家杀完已注册的
//   即清剿——总量有限（约 Expected 只），不会无限补。Expected=0 的
//   未封口据点不注册（没有封口配额，注册了会随补员无限累积；想让
//   环境怪计入清剿就在关卡里给它填 Expected>0 并关 bAutoSeal）。
//   已封口/预置怪据点不注册环境怪，其清剿只认预置怪本身，环境怪
//   只是路过压力，杀不杀都不影响 zones_cleared。
// - 定向波次（修「波次几何」缺陷）：只靠环境环带时，玩家站在波次据点
//   中心，35~55m 环带全部落在据点（默认半径约 15m）之外，注册恒为
//   0、据点永远封不了口。改为：玩家进入未清剿波次据点的触发范围
//   （抑制半径 + WaveTriggerMargin，默认 15m+10m=距圆心 25m 内）且
//   该据点未封口、尚有配额缺口（注册数 < Expected，或有活怪被回收
//   解注册留下的待填补名额 UnregisteredAliveCount>0）时，本拍刷怪
//   优先定向：在据点圆心周围 WaveSpawnRingMin~Max（默认 10~18m，
//   据点内或边缘）环带刷出、避开玩家近身（距玩家 >=
//   WaveMinPlayerDistance，默认 8m），并直接注册进该据点，直到注册
//   数达 Expected 自动封口截断。定向刷怪与环境刷怪共用同一条
//   ScheduleTick：同屏上限（均衡档白天 12/夜晚 20）、每拍最多 2 只
//   的 2Hz 节流、对象池、营地安全区与已清剿据点抑制全部照常生效，
//   不另开通道。玩家离开触发范围即停止定向补员（已刷出的保留、照常
//   注册在据点名下）；定向怪被回收解注册后缺口重现，玩家回来可继续
//   补员。总量受配额约束：每次成功注册都使注册数 +1（或待填补名额
//   -1），达额封口后不再定向，不会无限刷。关卡里没有波次据点、或
//   玩家不在任何波次据点触发范围内时，行为与定向波次加入前完全一致。
// - 每只已注册感染者记录所属据点（弱指针映射）：回收进对象池/Destroy
//   前、EndPlay 时先 UnregisterInfected 解注册。池化怪被回收后会在
//   别处 RestoreFull 复活，若仍挂在原据点名下会让原区永远清不完；
//   解注册活怪会让据点重开待补员（见 LDZoneStronghold 注释），补员
//   仍受 Expected 配额约束，不会变回无限补。
// - 血月精英选种（2027-01-01 接通）：SpawnInfectedAt 每条新命
//   先判血月管理器 IsBloodMoonActive，血月夜内按
//   GetEliteChance01() 掷骰（第 1 轮 25% 逐轮 +2% 封顶 35%）
//   决定精英与否，非血月夜恒非精英；无论结果都调
//   ALDInfectedCharacter::SetEliteForNewLife（池复用防残留
//   契约），再健康重置使血量含精英倍率。环境环带与定向波次
//   共用 SpawnInfectedAt，两路新刷都参与选种；已存活个体在
//   血月开始时不追溯变精英。管理器弱指针缓存、失效时低频
//   重发现（GameMode 后生成也能接上），找不到则恒非精英。
// - 夜晚上限提高（夜袭），白天压低保帧降发热。
// - 同屏上限按画质档：流畅 8/12、均衡(默认) 12/20、极致 16/28（白天/夜晚）。
//   默认均衡档以真机 60 帧不烫为准，极致档数值不冒充默认体验。
//
// 野生动物（狩猎线，2026-12-31 并入本导演，不另摆 Actor）：
// - 独立低频定时器（默认 4s 一拍、每拍至多补 1 只），不占感染者
//   同屏名额、不走据点注册（动物不是清剿目标，注册进据点会软锁
//   清剿）；已清剿据点不抑制动物刷怪（清剿后的区域能狩猎是回报），
//   只避营地安全区。
// - 环带 30~50m：外于最警觉的鹿感知半径 26m（刷出不立刻惊逃），
//   内于动物休眠距离 60m（刷出即活跃）；>85m 或尸体超时回收进池。
//   动物本体无常驻 Tick（自带低频步进+远距休眠，见
//   LDWildlifeAnimal），本导演只做补员/回收，均衡档不烫。
// - 同屏上限按档：流畅 4、均衡(默认) 6、极致 8；夜晚 -2（下限 2，
//   只停补员、不强制回收已刷出的）。
// - 死亡掉落：刷出时绑 OnWildlifeDied，死亡产出逐件生成
//   ALDLootDrop 地面掉落（走同一对象池、InitDrop 带吸附；满包
//   只拾装得下的部分、剩余留地上，口径在 LDLootDrop 内）。
UCLASS()
class LASTDAWN_API ALDSpawnDirector : public AActor
{
	GENERATED_BODY()
public:
	ALDSpawnDirector();
	virtual void BeginPlay() override;
	virtual void EndPlay(const EEndPlayReason::Type EndPlayReason) override;

	UPROPERTY(EditAnywhere, Category="Spawn") TSubclassOf<ALDInfectedCharacter> InfectedClass;
	// 可选：关卡里放了 LDObjectPool 就走池复用，没放则直接 Spawn（首次验证用）
	UPROPERTY(EditAnywhere, Category="Spawn") ALDObjectPool* Pool = nullptr;
	// 可选：不填则 BeginPlay 时自动找关卡里的昼夜系统
	UPROPERTY(EditAnywhere, Category="Spawn") ALDDayNightCycle* DayNight = nullptr;

	UPROPERTY(EditAnywhere, Category="Spawn") ELDQualityTier QualityTier = ELDQualityTier::Balanced;
	UPROPERTY(EditAnywhere, Category="Spawn") FVector CampCenter = FVector::ZeroVector;
	UPROPERTY(EditAnywhere, Category="Spawn") float CampSafeRadius = 2500.f;   // 25m 内不刷怪
	UPROPERTY(EditAnywhere, Category="Spawn") float SpawnRingMin = 3500.f;     // 35m
	UPROPERTY(EditAnywhere, Category="Spawn") float SpawnRingMax = 5500.f;     // 55m
	UPROPERTY(EditAnywhere, Category="Spawn") float DespawnDistance = 9000.f;  // 90m 回收
	UPROPERTY(EditAnywhere, Category="Spawn") float ScheduleInterval = 0.5f;    // Tick 分级：2Hz 足够

	// 定向波次触发余量：玩家距波次据点圆心 <= 抑制半径 + 本值时开始
	// 定向补员。默认据点半径 15m + 10m = 25m：玩家刚走进据点边缘外
	// 一小段就触发、怪刷在据点内迎面而来；再大则玩家还没到据点波次
	// 就已刷满封口，再小则贴脸才刷。离开该范围停止定向（已刷保留）。
	UPROPERTY(EditAnywhere, Category="Spawn", meta=(ClampMin="0.0"))
	float WaveTriggerMargin = 1000.f;       // 10m
	// 定向波次刷怪环带（以据点圆心为中心）：默认 10~18m 覆盖据点内
	// （半径 15m）到边缘外一圈，怪从四周合围而非贴玩家刷新。环带
	// 外圈超出抑制半径的怪靠直接注册计入据点，不走环境怪的位置判定。
	UPROPERTY(EditAnywhere, Category="Spawn", meta=(ClampMin="0.0"))
	float WaveSpawnRingMin = 1000.f;        // 10m
	UPROPERTY(EditAnywhere, Category="Spawn", meta=(ClampMin="0.0"))
	float WaveSpawnRingMax = 1800.f;        // 18m
	// 定向刷怪点距玩家的最小距离（防贴脸刷怪）：玩家站在据点边缘时
	// 环带靠玩家一侧的点会被此值筛掉，换角度重试。
	UPROPERTY(EditAnywhere, Category="Spawn", meta=(ClampMin="0.0"))
	float WaveMinPlayerDistance = 800.f;    // 8m
	// 尸体停留秒数：死亡后留给玩家拾取掉落/看倒地动画，超时回池并
	// 腾出同屏名额。尸体若不清会长期占 Active 上限（均衡档白天 12），
	// 定向波次补员与环境刷怪都会被堵死。0 = 下一拍立即回收。
	UPROPERTY(EditAnywhere, Category="Spawn", meta=(ClampMin="0.0"))
	float CorpseLingerSeconds = 20.f;

	// —— 野生动物（狩猎线，口径见类注释；关卡已摆本导演即生效，
	// 不需另摆刷怪点。蓝图子类可换带正式网格的动物/掉落物类）——
	UPROPERTY(EditAnywhere, Category="Spawn|Wildlife") bool bEnableWildlife = true;
	UPROPERTY(EditAnywhere, Category="Spawn|Wildlife") TSubclassOf<ALDWildlifeAnimal> WildlifeClass;
	// 死亡产出地面掉落类；留空回退 ALDLootDrop 基类（与感染者
	// LootDropClass 未填时同口径），不因没填就吞掉产出
	UPROPERTY(EditAnywhere, Category="Spawn|Wildlife") TSubclassOf<ALDLootDrop> WildlifeLootDropClass;
	UPROPERTY(EditAnywhere, Category="Spawn|Wildlife", meta=(ClampMin="1.0"))
	float WildlifeScheduleInterval = 4.f;   // 低频补员，不与感染者 2Hz 同拍抢帧
	UPROPERTY(EditAnywhere, Category="Spawn|Wildlife") float WildlifeSpawnRingMin = 3000.f; // 30m
	UPROPERTY(EditAnywhere, Category="Spawn|Wildlife") float WildlifeSpawnRingMax = 5000.f; // 50m
	UPROPERTY(EditAnywhere, Category="Spawn|Wildlife") float WildlifeDespawnDistance = 8500.f; // 85m 回收
	// 物种权重，下标 = ELDWildlifeSpecies（兔/鸡/鹿/羊/野猪）；
	// 长度不是 5 或总和<=0 时回退内置默认权重，不崩、不刷空
	UPROPERTY(EditAnywhere, Category="Spawn|Wildlife")
	TArray<float> WildlifeSpeciesWeights = { 30.f, 25.f, 20.f, 15.f, 10.f };

	UFUNCTION(BlueprintPure, Category="Spawn") int32 GetActiveCount() const { return Active.Num(); }
	UFUNCTION(BlueprintPure, Category="Spawn") int32 GetCurrentCap() const;
	UFUNCTION(BlueprintPure, Category="Spawn|Wildlife") int32 GetWildlifeActiveCount() const { return ActiveWildlife.Num(); }
	UFUNCTION(BlueprintPure, Category="Spawn|Wildlife") int32 GetWildlifeCap() const;
	// 任务/夜袭事件可临时抬高上限（秒后自动恢复），不改默认档数值
	UFUNCTION(BlueprintCallable, Category="Spawn") void TriggerSurge(int32 ExtraCap, float DurationSeconds);

	// 重新收集关卡内据点进缓存（BeginPlay 已自动调一次；流式子关卡
	// 加载完成、据点是运行时生成时由蓝图/关卡逻辑再调）
	UFUNCTION(BlueprintCallable, Category="Spawn") void RefreshStrongholdCache();
	UFUNCTION(BlueprintPure, Category="Spawn") int32 GetCachedStrongholdCount() const { return Strongholds.Num(); }
	// 绑定发电机噪音脉冲（v17）：BeginPlay 扫描预置机、自建机
	// 由建造组件生成时调本函数。脉冲低频（发电机侧 5 秒）把
	// 半径内巡逻态感染者引向发电机；不新增刷怪、不改同屏上限。
	UFUNCTION(BlueprintCallable, Category="Spawn") void BindGeneratorNoise(ALDGenerator* Generator);

	// 指定点批量刷感染者（2027-01-01 集成批，无线电求救
	// 围困怪用，Docs/DistressSignal.md）：在 Center 周围
	// 6~10m 环带刷 Count 只，实际刷出的追加进 OutSpawned，
	// 返回本次刷出数。复用既有 SpawnInfectedAt 全套逻辑
	// （对象池 Acquire/直接 Spawn、满血清 AI、血月精英选
	// 种、入 Active 名额），不绕池；不注册进任何据点
	// （围困怪不影响清剿判定，区别于环境怪的位置注册）。
	// 同屏上限照常生效不突破：Active 已满时先回收最远的
	// 非事件环境怪腾名额（优先非据点注册、尸体优先，口径
	// 同 PruneAndRecycle 的解注册+回池；还可搜刮的尸体不
	// 回收），腾不出则少刷。ProtectionSeconds>0 时刷出的
	// 怪在保护期内免距离/尸体回收（事件怪常在玩家 90m 外
	// 刷出，不保护会被 0.5s 调度立刻回收进池复用、事件
	// 清围判定失效）；保护期过后恢复环境怪回收口径，事件
	// 失败留下的怪成环境压力、玩家走远后正常回收。营地
	// 安全区内落点换角度重试（信号区本在营地外，兜底）；
	// 已清剿据点抑制不适用（求救可在已清剿区触发）。
	int32 SpawnInfectedAtLocation(const FVector& Center, int32 Count,
		TArray<AActor*>& OutSpawned, float ProtectionSeconds = 300.f);

	// 事件怪提前回收（2027-01-01 尸潮迁徙批）：事件方确认
	// 某只指定点刷出的怪使命结束（穿过地图消散/掉队卡住/
	// 超时远处成员）时调用，立即解注册+回池/Destroy+移出
	// Active/尸体计时/保护表腾名额（口径同
	// RecycleActiveInfected）。不在 Active 名单内（已被回收/
	// 非本导演刷出）无动作，重复调用安全。不用于活怪清剿
	// 判定：回收活怪不算击杀，事件方自行结算。
	void RecycleEventInfected(AActor* Infected);
	// 事件怪保护期续期（同上批）：长时事件（尸潮穿行+战斗）
	// 周期调用，把保护截止推到当前时间 + ProtectionSeconds
	// （只延长不缩短，同 ProtectEventSpawn 口径），防保护期
	// 先到、事件怪被距离/尸体回收进池复用。非 Active 成员
	// 调用无副作用（保护表里留一条过期项，Prune 时清理）。
	void RenewEventProtection(AActor* Infected, float ProtectionSeconds);

private:
	UFUNCTION() void HandleGeneratorNoisePulse(ALDGenerator* Generator, FVector Location, float Radius);
	void ScheduleTick();
	bool TrySpawnOne(const FVector& PlayerLocation);
	// 在指定位置刷一只感染者（池复用/直接 Spawn、满血清 AI 状态、入
	// Active）：RegisterTarget 非空时直接注册进该据点（定向波次），
	// 为空时按环境怪策略按刷怪点位置尝试注册。碰撞刷不出返回 false。
	bool SpawnInfectedAt(const FVector& Location, ALDZoneStronghold* RegisterTarget);
	// SpawnInfectedAt 本体：bRegisterWithStronghold=false 时
	// 绝不注册据点（指定点事件怪用）；刷出的 Actor 经
	// OutSpawned 写出（可传 nullptr 不关心），失败写 nullptr。
	bool SpawnInfectedAtInternal(const FVector& Location,
		ALDZoneStronghold* RegisterTarget, bool bRegisterWithStronghold,
		AActor** OutSpawned);
	// 事件怪保护期判定/登记（见 SpawnInfectedAtLocation）：
	// 保护期内 PruneAndRecycle 跳过距离与尸体回收。
	bool IsEventProtected(AActor* Infected) const;
	void ProtectEventSpawn(AActor* Infected, float ProtectionSeconds);
	// 回收一只 Active 感染者腾名额（解注册+回池/Destroy+
	// 移出 Active/尸体计时/保护表，口径同 PruneAndRecycle
	// 回收分支）：指定点刷怪名额已满时回收环境怪用。
	void RecycleActiveInfected(AActor* Infected);
	// 为指定点刷怪腾一个名额：挑最远的非事件环境怪回收
	// （尸体优先、其次非据点注册、再次最远；还可搜刮尸体
	// 与保护期事件怪不回收）。腾出返回 true，无可回收
	// 返回 false（调用方少刷，不突破同屏上限）。
	bool MakeRoomForEventSpawn(const FVector& PlayerLocation);
	// 玩家触发范围内尚有配额缺口的波次据点（多个取圆心距玩家最近者，
	// 先补满一个封口再补下一个，不拆分波次）；无则返回 nullptr，调用方
	// 走环境环带、行为与定向波次加入前一致。顺带把「配额已满但未封口」
	// 的波次据点（预置怪已达 Expected、关自动封口又没人调 Seal）封口，
	// 否则它永远等不到清剿判定。
	ALDZoneStronghold* ResolveDirectedWaveTarget(const FVector& PlayerLocation);
	// 定向刷一只进 Target：圆心环带随机点，筛营地安全区/已清剿抑制/
	// 玩家近身，刷出后直接注册。返回 true=已刷出；false 且
	// bOutBlockedByCollision=true=点合法但碰撞刷不出（本拍放弃、下一
	// 拍换角度重试，不降级环境怪占同屏名额）；false 且该标志为
	// false=多次重试无合法点（环带被营地/清剿区全覆盖等摆放问题），
	// 调用方降级环境环带，不让定向几何问题拖死整拍刷怪。
	bool TrySpawnDirectedWaveOne(const FVector& PlayerLocation,
		ALDZoneStronghold* Target, bool& bOutBlockedByCollision);
	void PruneAndRecycle(const FVector& PlayerLocation);
	// 刷怪点是否被已清剿据点抑制（顺带清掉失效的弱指针缓存项）
	bool IsSuppressedByClearedStronghold(const FVector& Location);
	// 刷怪成功后按类注释的波次据点策略尝试注册；注册上则记录映射并
	// 武装据点待封口（达 Expected 自动封口截断补员）
	void TryRegisterSpawnedWithStronghold(AActor* Spawned, const FVector& SpawnLocation);
	// 直接把已刷出的感染者注册进指定据点（定向波次用，不判刷怪点
	// 位置；环境怪路径选出据点后也走这里）：记录映射并武装待封口。
	// 已有映射/据点拒绝注册（已清剿、重复）返回 false，怪保留为
	// 环境压力，名额仍受同屏上限约束、不会无限累积。
	bool RegisterSpawnedWithStronghold(AActor* Spawned, ALDZoneStronghold* Stronghold);
	// 回收/Destroy 前解注册并删映射（未注册的怪调用无副作用）
	void UnregisterFromStronghold(AActor* Infected);
	// EndPlay 时解注册全部（防关卡卸载把回收误判成清剿）
	void UnregisterAllFromStrongholds();

	// —— 野生动物调度（独立低频定时器，见类注释）——
	void WildlifeTick();
	bool TrySpawnWildlifeOne(const FVector& PlayerLocation);
	void PruneAndRecycleWildlife(const FVector& PlayerLocation);
	// 回收一只动物：先解绑死亡委托（防池复用后旧绑定重复生成
	// 掉落），DeactivateForPool 停步进，再回池/Destroy
	void RecycleWildlife(ALDWildlifeAnimal* Animal);
	ELDWildlifeSpecies PickWildlifeSpecies() const;
	// 死亡产出 -> 地面掉落（逐件 ALDLootDrop，满包不吞物口径
	// 在 LDLootDrop::Tick 内，与感染者掉落一致）
	UFUNCTION()
	void HandleWildlifeDied(ALDWildlifeAnimal* Animal, ELDWildlifeSpecies Species,
		TArray<FLDItemAmount> Loot, AActor* Killer);

	// 一只 Active 感染者 -> 它注册到的据点。数组线性查：Active 上限
	// 均衡档 12/20（极致 16/28），2Hz 调度里 O(上限) 可忽略，不上
	// TMap 避免弱指针作键的哈希/失效问题。两端都弱指针，任一端被
	// 销毁都不会悬空。
	struct FStrongholdRegistration
	{
		TWeakObjectPtr<AActor> Infected;
		TWeakObjectPtr<ALDZoneStronghold> Stronghold;
	};

	// 尸体首次被调度发现死亡的世界时间（秒），超时回收腾名额。
	// 同上用数组线性查，不上 TMap。
	struct FDeadSince
	{
		TWeakObjectPtr<AActor> Infected;
		double SinceSeconds = 0.0;
	};

	// 指定点事件怪保护期（见 SpawnInfectedAtLocation）：
	// 世界时间到达 UntilSeconds 前免距离/尸体回收。数组
	// 线性查（事件怪个位数），过期项在 Prune/登记时清理。
	struct FEventProtection
	{
		TWeakObjectPtr<AActor> Infected;
		double UntilSeconds = 0.0;
	};

	// 血月管理器缓存（精英选种用）；LastBloodMoonSearchTime
	// 节流重发现：关卡没摆管理器时不每只刷怪都全图扫描
	TWeakObjectPtr<ALDBloodMoonManager> BloodMoon;
	double LastBloodMoonSearchTime = -100.0;
	TArray<TWeakObjectPtr<AActor>> Active;
	TArray<FStrongholdRegistration> StrongholdRegistrations;
	TArray<FDeadSince> DeadSince;
	TArray<FEventProtection> EventProtections;
	TArray<TWeakObjectPtr<ALDZoneStronghold>> Strongholds;
	FTimerHandle ScheduleTimer;
	// 野生动物在册表与尸体计时（与感染者分开计名额/回收）
	TArray<TWeakObjectPtr<ALDWildlifeAnimal>> ActiveWildlife;
	TArray<FDeadSince> WildlifeDeadSince;
	FTimerHandle WildlifeTimer;
	int32 SurgeExtraCap = 0;
	FTimerHandle SurgeTimer;
	// 四季刷怪倍率（2027-01-01 集成批，见
	// Docs/SeasonSystem.md 接线点 6）：现查主角四季组件
	// （调度低频、重生换组件自动跟上；找不到倍率按 1，
	// 行为与接线前一致）。动物为上限倍率（GetWildlifeCap
	// 乘后钳 [2,8]、夜减最后不低于 2）；感染者为补员速率
	// 倍率——只缩放每拍补员额度（额度累积器，见
	// ScheduleTick），禁止乘 GetCurrentCap 抬同屏上限，
	// 画质档实体预算与 TriggerSurge 口径不变。
	ULDSeasonComponent* ResolveSeasonComponent() const;
	float InfectedSpawnCredit = 0.f;
};

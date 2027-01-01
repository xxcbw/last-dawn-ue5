#pragma once
#include "CoreMinimal.h"
#include "Components/ActorComponent.h"
#include "TimerManager.h"
#include "LDCampPopulationComponent.generated.h"

class AActor;
class UWorld;
class ULDStoryComponent;

// ============================================================================
// 营地人口登记（camp_population 的运行时调用方，Story.md §3.2/§4）
// 两个组件配合，无 Tick、全事件驱动（手机架构）：
//   ULDCampPopulationComponent —— 登记簿，只放一个：挂玩家蓝图（与 Story
//     同体最稳）或营地 Actor/GameMode 蓝图。BeginPlay 自我登记为全局
//     ActiveRegistry，NPC 组件据此找到它；写 Story 时优先找同体 Story，
//     否则找玩家 Pawn 上的 Story（LDPlayerCharacter::Story）。
//   ULDCampNpcComponent —— 挂每个 NPC 蓝图，填 NpcId（核心五人：
//     NPC_SHEN 沈伯 / NPC_TANG 阿棠 / NPC_CHUI 老锤 / NPC_LIN 林晚 /
//     NPC_MAN 小满，Story.md §4）。BeginPlay 自动注册、EndPlay 自动注销，
//     蓝图不用写接线；招募者填自有 Id 也计入人口（§3.2 未给上限）。
// 死亡感知：登记簿绑 NPC 的 ULDSurvivalComponent::OnDeath /
//   ULDDamageReceiverComponent::OnCombatDeath / AActor::OnDestroyed，
//   任一触发即重算存活数（委托不带身份，重算天然幂等）；剧情杀/离屏死
//   由蓝图调 NotifyNpcDied(NpcId) 显式标记。
// 死亡持久化：死标记写 Story 计数器 npc_dead_<NpcId>=1（与 MarkZoneCleared
//   的 zone_cleared_<ZoneId> 同套路，随存档落盘、不改存档结构）。读档后
//   已死 NPC 重新注册会被识别并抑制（默认销毁其 Actor），不会复活涨人口。
// 防误写：人口未「封口」前不写 camp_population——NPC 还在流式加载/未生成
//   时写 0 或半数会污染结局变量。ExpectedNpcIds（默认核心五人）全部
//   注册过（活的或已死标记都算）后自动封口；关卡 NPC 少于五人时改
//   ExpectedNpcIds，或蓝图调 SealPopulation() 强制封口。封口后每次
//   注册/注销/死亡重算并调 Story.SetCampPopulation（值未变不重复写）。
// 居民持久化（存档 v32，Docs/CampResidents.md）：无线电求救救回的
//   居民是运行时生成的 Actor（NpcId 前缀 NPC_RESCUED_），关卡里
//   没有预置件，不进存档读档就消失、人口回落。故登记簿负责居民
//   的收集/重建：ExportResidents 写 WorldData.CampResidents，
//   RestoreResidents 按存档重建（已在场只校位不重复生成、存档里
//   没有的本会话居民移除、已死标记的不复活）。核心五人等关卡
//   预置 NPC 不入此数组——读档靠关卡重摆+死标记抑制，重复存会
//   双生成。居民本体生成收拢在本文件 SpawnRescuedResidentActor，
//   求救事件与读档重建共用同一拼装口径，不各写一份。
// ============================================================================

// 营地居民存档条目（v32，WorldData.CampResidents 每名居民一条）。
// 只存重建必需的最小集：居民无血量/背包/日程组件（占位拼装人体
// + ULDCampNpcComponent），状态即「在营地哪儿、朝哪、哪天救回」；
// 存活与否由「在不在数组里 + npc_dead_<NpcId> 死标记」共同决定，
// 不另存 bAlive 防两处口径打架。正式 CC0 模型/居民日程批次若给
// 居民加状态，再在此结构加字段并升存档版。
USTRUCT(BlueprintType)
struct LASTDAWN_API FLDCampResidentSaveData
{
	GENERATED_BODY()
	// 唯一 Id（NPC_RESCUED_D<天>_<序>，求救成功时生成、终身不变，
	// 人口登记/死标记都按它对号）
	UPROPERTY() FName NpcId = NAME_None;
	// 营地落点（世界坐标，地面点；重建时原样落位不做地面射线，
	// 与摩托车位置恢复同口径——存的时候就是合法落点）
	UPROPERTY() FVector Location = FVector::ZeroVector;
	// 朝向只存 Yaw（居民站立、无俯仰翻滚，同遗物包 YawDegrees）
	UPROPERTY() float YawDegrees = 0.f;
	// 救回天数（DayCount，导出时从 NpcId 解析、解析失败为 0；
	// 统计/文案用，重建不依赖它）
	UPROPERTY() int32 RescuedDay = 0;
};

DECLARE_DYNAMIC_MULTICAST_DELEGATE_TwoParams(FOnLDCampPopulationChanged, int32, AliveCount, int32, RegisteredCount);
DECLARE_DYNAMIC_MULTICAST_DELEGATE_OneParam(FOnLDCampNpcDied, FName, NpcId);

UCLASS(ClassGroup = (LastDawn), meta = (BlueprintSpawnableComponent))
class LASTDAWN_API ULDCampPopulationComponent : public UActorComponent
{
	GENERATED_BODY()
public:
	ULDCampPopulationComponent();
	virtual void BeginPlay() override;
	virtual void EndPlay(const EEndPlayReason::Type EndPlayReason) override;

	// 核心五人 Id（Story.md §4），顺序即 §4.1~§4.5
	UFUNCTION(BlueprintPure, Category = "Camp")
	static TArray<FName> GetCoreNpcIds();

	// 当前登记簿（BeginPlay 后有效）；NPC 组件自动注册走这里
	UFUNCTION(BlueprintPure, Category = "Camp")
	static ULDCampPopulationComponent* GetActiveRegistry();

	// 封口门槛：这些 Id 全部注册过才开始写 camp_population。
	// 默认核心五人；构造里填（见 .cpp），关卡人数不同在蓝图里改
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Camp")
	TArray<FName> ExpectedNpcIds;

	// 读档发现 NPC 已死标记时销毁其 Actor；关掉则只隐藏+关碰撞
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Camp")
	bool bDestroyDeadNpcOnLoad = true;

	UPROPERTY(BlueprintAssignable, Category = "Camp")
	FOnLDCampPopulationChanged OnPopulationChanged;
	UPROPERTY(BlueprintAssignable, Category = "Camp")
	FOnLDCampNpcDied OnNpcDied;

	// 注册一名 NPC（ULDCampNpcComponent 自动调，也可蓝图手动调）。
	// 同 Id 重复注册以新 Actor 为准（换关卡/重生）；已死标记的 NPC
	// 注册后按死亡计并抑制其 Actor。返回是否登记成功
	UFUNCTION(BlueprintCallable, Category = "Camp")
	bool RegisterNpc(FName NpcId, AActor* NpcActor);

	// 注销（NPC 组件 EndPlay 自动调）。注销不等于死亡：不写死标记，
	// 但封口后人口按当前登记重算——关卡卸载期 EndPlay 顺序下可能短暂
	// 写低，读档/重进关卡重注册后自愈；剧情永久离队请用 NotifyNpcDied
	UFUNCTION(BlueprintCallable, Category = "Camp")
	void UnregisterNpc(FName NpcId);

	// 显式标记死亡（剧情杀/夜袭离屏死/蓝图死亡事件）：写死标记并重算
	UFUNCTION(BlueprintCallable, Category = "Camp")
	void NotifyNpcDied(FName NpcId);

	// 清除死标记（剧情复活/开发调试）；NPC 须重新注册且存活才计入人口
	UFUNCTION(BlueprintCallable, Category = "Camp")
	void ClearNpcDeathFlag(FName NpcId);

	// 强制封口（ExpectedNpcIds 凑不齐的关卡由蓝图在 NPC 摆完后调）
	UFUNCTION(BlueprintCallable, Category = "Camp")
	void SealPopulation();

	UFUNCTION(BlueprintPure, Category = "Camp")
	bool IsSealed() const { return bSealed; }
	UFUNCTION(BlueprintPure, Category = "Camp")
	int32 GetAliveCount() const { return CachedAliveCount; }
	UFUNCTION(BlueprintPure, Category = "Camp")
	int32 GetRegisteredCount() const { return Registered.Num(); }
	// 已注册且存活（未注册/已死/Actor 已销毁都返回 false）
	UFUNCTION(BlueprintPure, Category = "Camp")
	bool IsNpcAlive(FName NpcId) const;
	// 死标记查询（读 Story 计数器；拿不到 Story 时查本地标记集）
	UFUNCTION(BlueprintPure, Category = "Camp")
	bool HasNpcDeathFlag(FName NpcId) const;

	// 手动复查（读档完成已自动调：按死标记抑制 NPC 并以重算值为准
	// 覆盖 camp_population，防存档旧值与实际存活不一致）
	UFUNCTION(BlueprintCallable, Category = "Camp")
	void RefreshFromStory();

	// ---- 营地居民持久化（v32，见类注释与 Docs/CampResidents.md）----
	// 居民 Id 判定：NPC_RESCUED_ 前缀（求救救回、运行时生成）。
	// 核心五人/关卡预置招募者不算居民、不进 CampResidents 数组
	UFUNCTION(BlueprintPure, Category = "Camp")
	static bool IsRescuedResidentId(FName NpcId);

	// 该 Id 的居民是否已在场（已注册进登记簿，或已生成但其
	// ULDCampNpcComponent 还在重试注册中）。生成新居民前查它防
	// 同 Id 重复生成覆盖登记（读档后序号重置的撞名也靠它拦）
	UFUNCTION(BlueprintPure, Category = "Camp")
	bool HasCampResident(FName NpcId) const;

	// 收集当前全部存活居民写存档（ULDSaveSubsystem 写档瞬间调，
	// 无 Tick）。已死标记/Actor 已销毁的不收——死了就不该在
	// 下次读档复活；登记簿未就绪时已生成未注册的居民也收
	// （生成时即登记进居民跟踪表，见 .cpp），防漏存丢人。
	TArray<FLDCampResidentSaveData> ExportResidents() const;

	// 按存档重建居民（ULDSaveSubsystem 读档调，仅读入版本
	// >=32；旧档整段跳过由存档子系统守卫，本函数不判版本）。
	// 语义=与存档对齐：档里有、场上无的生成；档里有、场上
	// 已有的只校正位置/朝向不重复生成；场上有、档里无的
	// 本会话居民移除（同会话读另一槽/旧进度时防人口串档）；
	// 已死标记的条目不生成（死标记随 Story 计数器落盘优先）。
	// 返回实际新生成的居民数；结束重算人口（封口后写
	// camp_population，读档完成 RefreshFromStory 还会再覆盖
	// 一次，两次同值不重复写）。
	int32 RestoreResidents(const TArray<FLDCampResidentSaveData>& Residents);

	// 居民本体生成（求救成功与读档重建共用）：占位拼装人体
	// （躯干+头，无碰撞不投阴影、正常人类配色）+
	// ULDCampNpcComponent（填 NpcId 后 RegisterComponent 触发
	// 自动注册，登记簿未就绪时组件自带重试）。生成即登记进
	// 居民跟踪表（HasCampResident/ExportResidents 据此防重与
	// 防漏）。World 为空/NpcId 为空返回 nullptr 不生成。
	static AActor* SpawnRescuedResidentActor(UWorld* World, FName NpcId,
		const FVector& Location, float YawDegrees);

protected:
	UFUNCTION() void HandleNpcDeath();
	UFUNCTION() void HandleNpcCombatDeath(AActor* Killer);
	UFUNCTION() void HandleNpcDestroyed(AActor* DestroyedActor);
	UFUNCTION() void HandleLoadFinished(FString SlotName, bool bSuccess);

private:
	ULDStoryComponent* FindStory() const;
	bool IsActorAlive(AActor* Actor) const;
	void BindNpcEvents(AActor* NpcActor);
	void UnbindNpcEvents(AActor* NpcActor);
	void SuppressNpcActor(AActor* NpcActor);
	// 重算存活数：新发现的死亡写死标记+广播；封口后写 camp_population
	void RecountAndWrite();
	void MaybeAutoSeal();
	void ScheduleStoryRetry();
	void HandleStoryRetry();

	TMap<FName, TWeakObjectPtr<AActor>> Registered;
	TSet<FName> ExplicitlyDead; // 本地死标记（Story 计数器为持久化载体）
	TSet<FName> EverRegistered; // 封口判定用（注销后不回退）
	bool bSealed = false;
	int32 CachedAliveCount = 0;
	int32 LastWrittenPopulation = -1;
	int32 StoryRetryCount = 0;
	FTimerHandle StoryRetryTimer;
};

// 挂 NPC 蓝图的标记组件：填 NpcId 即可，注册/注销/死亡上报全自动
UCLASS(ClassGroup = (LastDawn), meta = (BlueprintSpawnableComponent))
class LASTDAWN_API ULDCampNpcComponent : public UActorComponent
{
	GENERATED_BODY()
public:
	ULDCampNpcComponent();
	virtual void BeginPlay() override;
	virtual void EndPlay(const EEndPlayReason::Type EndPlayReason) override;

	// NPC_SHEN/TANG/CHUI/LIN/MAN（Story.md §4）；招募者填自有 Id
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Camp")
	FName NpcId = NAME_None;

	// 蓝图死亡动画/剧情事件里可手动上报（生存/受击组件死亡已自动感知，
	// 无血量组件的纯剧情 NPC 靠这个）
	UFUNCTION(BlueprintCallable, Category = "Camp")
	void NotifyDied();

	UFUNCTION(BlueprintPure, Category = "Camp")
	bool IsRegistered() const { return bRegistered; }

private:
	void TryRegister();
	void HandleRegisterRetry();

	bool bRegistered = false;
	int32 RegisterRetryCount = 0;
	FTimerHandle RegisterRetryTimer;
};

#pragma once
#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "TimerManager.h"
#include "LDZoneStronghold.generated.h"

class UBoxComponent;
class ULDStoryComponent;

// ============================================================================
// 区域清剿据点（zones_cleared 的运行时调用方，Story.md §2/§3.2）
// - 每区放一个本 Actor（营地外七区各一：ZONE_RUIN/FOREST/RIVER/FACTORY/
//   HOSPITAL/STATION/CORE，营地 ZONE_CAMP 不计），ZoneId 在关卡里填。
// - 据点感染者来源三选一可叠加：PreplacedInfected 关卡预置引用、
//   BeginPlay 自动收集盒内重叠的 ALDInfectedCharacter（默认开）、
//   运行时刷怪后调 RegisterInfected 注册（波次刷完调 SealStronghold）。
// - 计数全事件驱动、无 Tick（手机架构）：绑每只感染者的
//   ULDSurvivalComponent::OnDeath / ULDDamageReceiverComponent::OnCombatDeath /
//   AActor::OnDestroyed，任一触发即重算存活数（委托不带身份，重算最稳，
//   且死亡/销毁/回池多路触发天然幂等）。
// - 清完（已封口 Seal 且注册总数>0 且存活=0）调玩家
//   ULDStoryComponent::MarkZoneCleared(ZoneId)，其本身幂等+白名单，
//   本类再加 bClearedReported 防重复广播。
// - 已清剿读档后不再刷怪：BeginPlay 与异步读档完成（ULDSaveSubsystem::
//   OnLoadFinished）各查一次 Story.IsZoneCleared；已清剿则销毁预置/收集到
//   的感染者并拒绝后续注册。运行时刷怪方（SpawnDirector/蓝图）刷之前应先
//   查 ShouldSpawnInfected()，不要指望注册被拒后再回收（对象池友好）。
// - 空据点不算清剿：注册总数为 0 时封口也不触发，防关卡没摆怪误涨进度。
// - UnregisterInfected 是「离开本区」不是「被清剿」：对象池回收/远距离
//   Despawn/关卡卸载前，刷怪方必须先解注册，否则池化怪在别处复活后仍
//   挂在本据点名下，存活永远归不了零（软锁）。解注册一只活怪时记
//   UnregisteredAliveCount 并重开已封口据点（bSealed=false、保留待封口），
//   清剿判定额外要求该计数为 0——这样「其余全死、最后一只活怪被回收」
//   不会误判清完；之后有新怪注册进来填补这个名额（计数减一），注册数
//   重新达标时按原待封口逻辑自动再封口，杀完才算清。解注册死怪只是
//   移除尸体记录，不重开、不记计数。
// ============================================================================

DECLARE_DYNAMIC_MULTICAST_DELEGATE_OneParam(FOnLDZoneStrongholdCleared, FName, ZoneId);
DECLARE_DYNAMIC_MULTICAST_DELEGATE_TwoParams(FOnLDZoneStrongholdAliveChanged, int32, AliveCount, int32, TotalCount);

UCLASS()
class LASTDAWN_API ALDZoneStronghold : public AActor
{
	GENERATED_BODY()
public:
	ALDZoneStronghold();
	virtual void BeginPlay() override;
	virtual void EndPlay(const EEndPlayReason::Type EndPlayReason) override;

	// 据点范围盒：自动收集重叠感染者用，关卡里按区域大小缩放
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Stronghold")
	UBoxComponent* Bounds = nullptr;

	// 七区之一（ZONE_RUIN/FOREST/RIVER/FACTORY/HOSPITAL/STATION/CORE）；
	// 填错/填营地会被 MarkZoneCleared 拒绝并打警告，不会误计数
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Stronghold")
	FName ZoneId = NAME_None;

	// 关卡预置感染者（拖引用）；与自动收集可叠加，重复注册自动去重
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Stronghold")
	TArray<AActor*> PreplacedInfected;

	// BeginPlay 时收集 Bounds 内重叠的感染者（盒须罩住预置怪的出生点）
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Stronghold")
	bool bAutoCollectOverlappingInfected = true;

	// BeginPlay 收集完自动封口（纯预置怪据点用默认 true）；
	// 运行时波次刷怪的据点关掉，刷完一波调 SealStronghold()
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Stronghold")
	bool bAutoSealOnBeginPlay = true;

	// 预期感染者总数（0=不校验）。>0 时注册数未达标封口不生效，
	// 补齐注册后自动封口——防子关卡/流式加载未齐时提前误判清完
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Stronghold", meta = (ClampMin = "0"))
	int32 ExpectedInfectedCount = 0;

	// 读档发现本区已清剿时，销毁预置/已收集的感染者（不再刷怪的落地动作）；
	// 关掉则只隐藏+关碰撞（调试看摆放时用）
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Stronghold")
	bool bDestroyInfectedWhenAlreadyCleared = true;

	// 刷怪抑制判定半径（cm，以本 Actor 位置为圆心、只看 XY）：刷怪方
	// （LDSpawnDirector）刷怪前按刷怪点查最近据点，点落在此半径内且
	// ShouldSpawnInfected() 为 false 时不刷。0 = 自动按 Bounds 盒 XY
	// 最大半边长推导（关卡里缩放盒子即同步生效）；盒子是长条形、或想让
	// 抑制范围与收集盒不一致时，在关卡里填显式值覆盖。
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Stronghold",
		meta = (ClampMin = "0.0"))
	float SpawnSuppressionRadius = 0.f;

	UPROPERTY(BlueprintAssignable, Category = "Stronghold")
	FOnLDZoneStrongholdCleared OnStrongholdCleared;
	UPROPERTY(BlueprintAssignable, Category = "Stronghold")
	FOnLDZoneStrongholdAliveChanged OnAliveCountChanged;

	// 运行时刷怪后注册一只感染者；已清剿/重复/空指针返回 false（不销毁
	// 传入 Actor，对象池回收由刷怪方负责，刷前先查 ShouldSpawnInfected）
	UFUNCTION(BlueprintCallable, Category = "Stronghold")
	bool RegisterInfected(AActor* Infected);

	// 解注册一只感染者（回收进对象池/Destroy/关卡卸载前由刷怪方调用）：
	// 从 Registered 移除、解绑死亡/销毁事件、重算存活数。语义是「该怪
	// 离开本区」，不算被击杀——解注册时仍存活的怪会记入
	// UnregisteredAliveCount 并重开已封口据点，清剿判定要求该计数为 0，
	// 所以回收最后一只活怪（其余已全死）不会误判清完；新怪注册填补
	// 名额后计数减一、达标自动再封口。解注册死怪不重开据点。
	// 空指针/未注册/重复调用安全返回 false，成功移除返回 true。
	// 本函数不销毁/不回收传入 Actor，生命周期仍归调用方。
	UFUNCTION(BlueprintCallable, Category = "Stronghold")
	bool UnregisterInfected(AActor* Infected);

	// 封口：此后存活归零即判定清剿。ExpectedInfectedCount 未达标时
	// 记为待封口，注册补齐后自动生效
	UFUNCTION(BlueprintCallable, Category = "Stronghold")
	void SealStronghold();

	// 刷怪方刷之前查：本区已清剿（读档）或本轮已清完都返回 false
	UFUNCTION(BlueprintPure, Category = "Stronghold")
	bool ShouldSpawnInfected() const { return !bAlreadyCleared && !bClearedReported; }

	// 实际生效的刷怪抑制半径（SpawnSuppressionRadius>0 用显式值，
	// =0 按 Bounds 盒推导，Bounds 缺失时兜底 2000cm）
	UFUNCTION(BlueprintPure, Category = "Stronghold")
	float GetSpawnSuppressionRadius() const;

	// 某点是否落在本据点抑制范围内（XY 平面判定，与刷怪环带同口径）；
	// 只判范围，不判清剿状态——刷怪方组合 ShouldSpawnInfected() 用
	UFUNCTION(BlueprintPure, Category = "Stronghold")
	bool IsLocationInSuppressionArea(const FVector& Location) const;

	UFUNCTION(BlueprintPure, Category = "Stronghold")
	bool IsAlreadyCleared() const { return bAlreadyCleared; }
	UFUNCTION(BlueprintPure, Category = "Stronghold")
	bool IsSealed() const { return bSealed; }
	UFUNCTION(BlueprintPure, Category = "Stronghold")
	int32 GetAliveCount() const { return CachedAliveCount; }
	UFUNCTION(BlueprintPure, Category = "Stronghold")
	int32 GetTotalCount() const { return Registered.Num(); }
	// 已解注册但当时仍存活、尚待新怪填补名额的数量；>0 时不判定清剿
	UFUNCTION(BlueprintPure, Category = "Stronghold")
	int32 GetUnregisteredAliveCount() const { return UnregisteredAliveCount; }

	// 手动复查 Story（读档后/玩家重生换 Pawn 后蓝图可调；内部读档完成
	// 事件已自动调，平时不用）
	UFUNCTION(BlueprintCallable, Category = "Stronghold")
	void RefreshFromStory();

protected:
	// 死亡/销毁回调（UFUNCTION 供动态委托绑定；不带身份，统一重算）
	UFUNCTION() void HandleInfectedDeath();
	UFUNCTION() void HandleInfectedCombatDeath(AActor* Killer);
	UFUNCTION() void HandleInfectedDestroyed(AActor* DestroyedActor);
	UFUNCTION() void HandleLoadFinished(FString SlotName, bool bSuccess);

private:
	ULDStoryComponent* FindStory() const;
	bool IsActorAlive(AActor* Actor) const;
	void CollectInitialInfected();
	void BindInfectedEvents(AActor* Infected);
	void UnbindInfectedEvents(AActor* Infected);
	// 重算存活数并广播变化；满足清完条件则上报 Story
	void RecountAndMaybeClear();
	// 查 Story 是否已清剿；是则抑制感染者。返回是否拿到 Story
	bool CheckAlreadyCleared();
	void SuppressRegisteredInfected();
	void ScheduleStoryRetry();
	void HandleStoryRetry();

	TArray<TWeakObjectPtr<AActor>> Registered;
	bool bSealed = false;
	bool bSealRequested = false;   // Expected 未达标时的待封口
	bool bAlreadyCleared = false;  // 读档已清剿（抑制刷怪）
	bool bClearedReported = false; // 本轮已上报 MarkZoneCleared
	bool bClearPendingStory = false; // 清完但当时拿不到 Story，等重试上报
	int32 CachedAliveCount = 0;
	// 解注册时仍存活、未被新注册填补的名额数（防回收误判清完，见类注释）
	int32 UnregisteredAliveCount = 0;
	int32 StoryRetryCount = 0;
	FTimerHandle StoryRetryTimer;
};

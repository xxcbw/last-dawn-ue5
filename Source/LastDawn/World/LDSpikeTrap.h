#pragma once
#include "CoreMinimal.h"
#include "LDBuildPiece.h"
#include "TimerManager.h"
#include "LDSpikeTrap.generated.h"

class UBoxComponent;
class UInstancedStaticMeshComponent;
class UMaterialInstanceDynamic;
class ALDSpikeTrap;

// 尖刺陷阱存档（纯数据，与 FLDRainCollectorSaveData 同口径）。
// 已接入存档（v11）：ULDSaveSubsystem 存档时全图收集
// ExportState 进 FLDWorldSaveData.SpikeTraps（关卡预置
// Spike_Camp_01..04 与玩家自建件同覆盖），读档在建造组件
// 重生自建件之后按 TrapId 对号 ImportState；旧档（v10 及
// 以前）无此数组，预置保持关卡满耐久、自建按建造记录
// Health 恢复。耐久口径：活的 Actor Health 是权威源、建造
// 记录 Health 是镜像（自损事件镜像回记录、建造读写走有效
// 耐久/同步口、读档恢复后 MirrorActorHealth 对齐，见
// ULDBuildingComponent 类注释与 Docs/DefenseTraps.md）；
// 本数组与存档内建造记录写档时同值。TrapId 关卡预置填
// 唯一值，留空
// BeginPlay 按落点坐标派生 SpikeTrap_Built_<X>_<Y>（同
// 收集器口径）。
USTRUCT(BlueprintType)
struct LASTDAWN_API FLDSpikeTrapSaveData
{
	GENERATED_BODY()
	UPROPERTY() FName TrapId = NAME_None;
	// 剩余耐久（即 Actor Health；<=0 为已耗尽失效）
	UPROPERTY() float Durability = 0.f;
	// 耐久上限（即 Actor MaxHealth，含建造熟练度增益抬升后的
	// 值）：只存剩余耐久时，增益座受损到基础上限以下再读档，
	// 上限会退回构造值、增益丢失，故上限单独入档。旧档无此
	// 字段 = 0，ImportState 按「不抬升」处理、再以 Durability
	// 本身兜底抬升（旧档增益值还在剩余耐久里时不钳掉）。
	UPROPERTY() float MaxDurability = 0.f;
};

// 耐久变化（每次扎伤一跳广播一次，Delta 为本跳损耗）：集成方
// 可据此同步建造记录 Health 或刷 UI；不绑也无害。注意陷阱已
// 自行扣过 Health，集成方不要再调 DamagePiece 同额扣一次。
DECLARE_DYNAMIC_MULTICAST_DELEGATE_ThreeParams(FOnLDSpikeTrapDurabilityChanged,
	ALDSpikeTrap*, Trap, float, NewDurability, float, Delta);
// 耐久耗尽失效（尖刺收起、不再扎伤；修理回耐久后自动重新武装）
DECLARE_DYNAMIC_MULTICAST_DELEGATE_OneParam(FOnLDSpikeTrapExhausted, ALDSpikeTrap*, Trap);
// 玩家交互请求修理：本类不碰背包，由 ULDBuildingComponent
// 绑定处理（自建座走 RepairPiece、预置座按同一造价公式扣
// 材料后 RepairTrap 回满，材料不足播 PlayUIError 不修理）
DECLARE_DYNAMIC_MULTICAST_DELEGATE_TwoParams(FOnLDSpikeTrapRepairRequested,
	ALDSpikeTrap*, Trap, AActor*, Interactor);

// ============================================================================
// 尖刺陷阱（营地防御构件，对标《明日之后》营地防御，只借玩法
// 不抄素材）
// - 玩法：感染者（含 Boss，ALDBossCharacter 继承感染者）踩入
//   触发盒后立即扎一跳、之后每 DamageIntervalSeconds 一跳，
//   在内期间移速乘 SlowMultiplier；每扎一跳损耗
//   DurabilityLossPerHit 耐久，耗尽失效待修理。玩家/营地 NPC
//   默认不触发（bTriggerOnPlayer/bTriggerOnNPC 可开，开了同样
//   吃扎伤+减速，误伤自负）；野生动物不触发。
// - 伤害走现有口径：组装 FLDDamageInfo 交目标
//   ULDDamageReceiverComponent::ApplyDamageInfo（吃抗性/硬直/
//   死亡掉落）；无受击组件时走其静态直扣兜底
//   ApplyDamageWithoutReceiver。Instigator=陷阱自身，故陷阱
//   击杀不计玩家参与任务击杀（参与判定只认玩家伤害，见
//   ALDInfectedCharacter 注释）；要给玩家记功须集成方改口径。
// - 减速无现成 Buff 系统：直接改 CharacterMovement
//   MaxWalkSpeed 并在离开/死亡/失效/销毁时恢复。恢复只在当前
//   速度仍约等于本陷阱设下的减速值时执行，外部系统（种类狂暴/
//   Boss 阶段）改过速度则不覆盖、下一跳重新按新基数减速。
//   已知局限：两座陷阱重叠区同时减速同一目标时恢复顺序可能
//   留下残余减速，摆放时避免陷阱触发盒互相重叠。
// - 手机架构：不开 Tick、无常驻定时器。重叠事件登记占用者，
//   占用者非空才跑 DamageIntervalSeconds 一跳的定时器，清空
//   即停。触发盒只做 QueryOnly 重叠、不阻挡移动（感染者能
//   踩着尖刺冲营，陷阱是消耗防线不是墙）。占位视觉：木板底座
//   （继承 Mesh）+ 实例化尖刺锥（InstancedStaticMesh 一次
//   DrawCall），灰黄锈色染色非白膜，全部不投阴影，默认均衡
//   档零额外阴影开销。对象池友好：ResetTrapState 清占用/恢复
//   减速/回满耐久，回收复用前调用。
// - 建造接线：继承 ALDBuildPiece，构件表 SpikeTrap 行
//   PieceClass 显式指本类（同 RainCollector 口径），造价木板+
//   废铁。耐久即继承的 Health/MaxHealth（构件表 MaxHealth
//   120 与构造一致）；建造系统生成后以记录 Health 覆盖 Actor
//   Health，修理走建造 RepairPiece（经 SyncDurability 同步
//   耐久+升尖刺）或交互修理委托（建造组件绑定扣料）。存档
//   同步口径见存档结构注释。
// ⚠️ 未编译验证（本机无 UE 环境），数值均为骨架值待真机手玩调。
// ============================================================================
UCLASS(Blueprintable)
class LASTDAWN_API ALDSpikeTrap : public ALDBuildPiece
{
	GENERATED_BODY()
public:
	ALDSpikeTrap();
	virtual void BeginPlay() override;
	virtual void EndPlay(const EEndPlayReason::Type EndPlayReason) override;

	// 尖刺实例化网格（引擎 Cone 拼装染色；蓝图指定正式网格
	// 时 BeginPlay 不覆盖实例，只补缺失）
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "SpikeTrap")
	UInstancedStaticMeshComponent* SpikeMesh = nullptr;
	// 触发盒：只重叠不阻挡（见类注释）
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "SpikeTrap")
	UBoxComponent* TriggerBox = nullptr;

	// 存档对号标记：关卡预置可填唯一值；留空按落点坐标派生
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "SpikeTrap")
	FName TrapId = NAME_None;
	// 交互距离（cm，与收集器/菜园/工作台 350 对齐）
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "SpikeTrap",
		meta = (ClampMin = "0.0"))
	float InteractRange = 350.f;

	// 每跳扎伤（骨架值：0.8 秒一跳约 10 DPS，配合减速拖住夜袭）
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "SpikeTrap|Damage",
		meta = (ClampMin = "0.0"))
	float DamagePerHit = 8.f;
	// 扎伤间隔（秒）：占用者非空时定时器以此为周期
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "SpikeTrap|Damage",
		meta = (ClampMin = "0.1"))
	float DamageIntervalSeconds = 0.8f;
	// 每跳硬直累积（小值：拖慢但不靠陷阱打出硬直锁）
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "SpikeTrap|Damage",
		meta = (ClampMin = "0.0"))
	float StaggerPowerPerHit = 2.f;
	// 在内移速倍率（0.55 = 减速 45%）
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "SpikeTrap|Damage",
		meta = (ClampMin = "0.05", ClampMax = "1.0"))
	float SlowMultiplier = 0.55f;
	// 每扎一跳损耗的耐久（多目标同踩时每目标各损一跳）
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "SpikeTrap|Damage",
		meta = (ClampMin = "0.0"))
	float DurabilityLossPerHit = 1.f;

	// 触发对象配置：感染者恒触发；玩家/NPC 默认不触发
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "SpikeTrap|Trigger")
	bool bTriggerOnPlayer = false;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "SpikeTrap|Trigger")
	bool bTriggerOnNPC = false;

	UPROPERTY(BlueprintAssignable, Category = "SpikeTrap")
	FOnLDSpikeTrapDurabilityChanged OnDurabilityChanged;
	UPROPERTY(BlueprintAssignable, Category = "SpikeTrap")
	FOnLDSpikeTrapExhausted OnTrapExhausted;
	UPROPERTY(BlueprintAssignable, Category = "SpikeTrap")
	FOnLDSpikeTrapRepairRequested OnRepairRequested;

	// 统一交互入口（主角 Interact 射线命中时调用，同收集器
	// 签名）：耐久未满且有修理监听时广播返回 true；满耐久/
	// 无监听/超距返回 false，状态看 GetInteractPrompt。
	UFUNCTION(BlueprintCallable, Category = "SpikeTrap|Interact")
	bool Interact(AActor* Interactor);
	UFUNCTION(BlueprintPure, Category = "SpikeTrap|Interact")
	FText GetInteractPrompt() const;

	// 修理：回 Amount 耐久（钳到 MaxHealth），返回修理后耐久；
	// 失效状态修到 >0 自动重新武装（尖刺升起）。材料扣除由
	// 建造组件在修理委托处理里先扣，本函数只回耐久。
	UFUNCTION(BlueprintCallable, Category = "SpikeTrap")
	float RepairTrap(float Amount);
	// 建造系统耐久同步口：外部（建造修理/承伤）改耐久时走这里，
	// 同步 Health 并按失效状态升/收尖刺；不广播、不标脏（调用方
	// 负责），避免与 OnDurabilityChanged 镜像回路互相触发。
	// DurabilityCeiling 为建造侧算出的耐久上限（含熟练度增益的
	// 绝对值，非倍率）：MaxHealth 只升不降地抬到
	// max(当前上限, DurabilityCeiling, NewDurability)，增益耐久
	// 不再被钳回构造上限；传绝对值而非倍率，重复同步/读档/
	// 池复用后重同步都幂等、不叠乘。无增益时上限 = 构造值，
	// 行为与旧口径恒等。修理上限即抬升后的 MaxHealth。
	UFUNCTION(BlueprintCallable, Category = "SpikeTrap")
	void SyncDurability(float NewDurability, float DurabilityCeiling = 0.f);
	// 对象池回收/关卡重置：清占用者并恢复其减速、停定时器、
	// 耐久回满、尖刺升起；MaxHealth 回构造标准上限（增益不随
	// 池复用带到下一座，复用时由 SyncDurability 按新座上限
	// 重新抬升）。不广播事件。
	UFUNCTION(BlueprintCallable, Category = "SpikeTrap")
	void ResetTrapState();

	UFUNCTION(BlueprintPure, Category = "SpikeTrap")
	float GetDurability() const { return Health; }
	UFUNCTION(BlueprintPure, Category = "SpikeTrap")
	float GetDurabilityFraction() const
	{
		return MaxHealth > 0.f ? FMath::Clamp(Health / MaxHealth, 0.f, 1.f) : 0.f;
	}
	// 是否已耗尽失效（耐久 <=0；建造记录覆盖 Health 后以此为准）
	UFUNCTION(BlueprintPure, Category = "SpikeTrap")
	bool IsExhausted() const { return Health <= 0.f; }
	UFUNCTION(BlueprintPure, Category = "SpikeTrap")
	int32 GetOccupantCount() const { return Occupants.Num(); }

	// 存档导出/导入（集成状态见 FLDSpikeTrapSaveData 注释）。
	// ImportState 不广播事件，只恢复耐久+刷视觉；TrapId 以本台
	// 配置/派生为准不被存档覆盖。须在 BeginPlay 之后调用。
	FLDSpikeTrapSaveData ExportState() const;
	void ImportState(const FLDSpikeTrapSaveData& Data);

private:
	// 占用者减速账本：BaseSpeed 为减速前基数，AppliedSpeed 为
	// 本陷阱设下的速度（恢复/重减速判定用，见类注释）
	struct FOccupantState
	{
		TWeakObjectPtr<AActor> Actor;
		float BaseSpeed = 0.f;
		float AppliedSpeed = 0.f;
		bool bSlowed = false;
	};

	UFUNCTION()
	void HandleTriggerBeginOverlap(UPrimitiveComponent* OverlappedComp,
		AActor* OtherActor, UPrimitiveComponent* OtherComp,
		int32 OtherBodyIndex, bool bFromSweep, const FHitResult& SweepResult);
	UFUNCTION()
	void HandleTriggerEndOverlap(UPrimitiveComponent* OverlappedComp,
		AActor* OtherActor, UPrimitiveComponent* OtherComp,
		int32 OtherBodyIndex);

	// 该 Actor 是否应触发本陷阱（感染者恒是；玩家/NPC 看开关）
	bool ShouldTrigger(AActor* Actor) const;
	// 登记占用者并立即扎一跳+减速；已登记/失效时无动作
	void AddOccupant(AActor* Actor);
	// 注销占用者并恢复其减速（离开/死亡/失效/重置共用）
	void RemoveOccupant(AActor* Actor);
	// 定时器一跳：对全体占用者扎伤+重申减速，清理失效/已死者
	void DamageTick();
	// 对单个目标扎一跳并损耗耐久；返回本跳是否实际扣血
	bool ApplySpikeHit(AActor* Target);
	// 减速/恢复（账本口径见类注释）
	void ApplySlow(FOccupantState& State);
	void RestoreSlow(const FOccupantState& State);
	// 耐久耗尽处理：停定时器、清占用恢复减速、尖刺收起、广播
	void HandleExhausted();
	// 占位视觉落地（BeginPlay 一次）：底座木板+实例化尖刺，
	// 蓝图已指定网格时不覆盖
	void EnsureVisuals();
	// 按失效状态升/收尖刺（失效时尖刺沉入底座，肉眼可辨）
	void RefreshVisual();
	// 占位色写入（与 LDRainCollector 同口径）
	void ApplyPlaceholderTint(UMaterialInstanceDynamic*& Mid,
		UPrimitiveComponent* MeshComp, const FLinearColor& Color);

	TArray<FOccupantState> Occupants;
	bool bExhaustedVisual = false;
	UPROPERTY(Transient)
	UMaterialInstanceDynamic* BaseTintMaterial = nullptr;
	UPROPERTY(Transient)
	UMaterialInstanceDynamic* SpikeTintMaterial = nullptr;
	FTimerHandle DamageTimer;
};

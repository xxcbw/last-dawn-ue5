#pragma once
#include "CoreMinimal.h"
#include "LDBuildPiece.h"
#include "TimerManager.h"
#include "World/LDGenerator.h" // ILDPowerConsumer 用电接口
#include "LDElectricFence.generated.h"

class UBoxComponent;
class UStaticMeshComponent;
class UMaterialInstanceDynamic;
class ALDElectricFence;
class ALDGenerator;

// 电网围栏存档（纯数据，与 FLDGeneratorState 同口径）。
// 已接入存档 v17：FLDWorldSaveData.ElectricFences，存档时全图收集
// ExportState、读档按 FenceId 对号 ImportState；旧档 <17 整段跳过。
// 耐久口径同尖刺陷阱：活的 Actor Health 是权威源、建造记录 Health
// 是镜像（建造组件 BindElectricFence 绑 OnDurabilityChanged 镜像、
// 修理走 SyncDurability/RepairFence，见 Docs/PowerSystem.md）。
// FenceId 关卡预置填唯一值（建议 Fence_Camp_01..），留空
// BeginPlay 按落点坐标派生 ElectricFence_Built_<X>_<Y>。
// 通电状态不存档：读档后重新向发电机注册、由发电机分配决定
// （发电机油量/运转状态在其自身存档里，两边不各存一份打架）。
USTRUCT(BlueprintType)
struct LASTDAWN_API FLDElectricFenceState
{
	GENERATED_BODY()
	UPROPERTY() FName FenceId = NAME_None;
	// 剩余耐久（即 Actor Health；<=0 为已损坏失效）
	UPROPERTY() float Durability = 0.f;
	// 耐久上限（即 Actor MaxHealth，含建造熟练度增益抬升后的
	// 值，同尖刺陷阱口径）：增益段受损到基础上限以下再读档
	// 也不丢上限。旧档无此字段 = 0，ImportState 按「不抬升」
	// 处理、再以 Durability 本身兜底抬升。
	UPROPERTY() float MaxDurability = 0.f;
};

// 耐久变化（每次电击一跳广播一次，Delta 为本跳损耗）：集成方
// 据此同步建造记录 Health 或刷 UI；不绑也无害。注意围栏已自行
// 扣过 Health，集成方不要再调 DamagePiece 同额扣一次（同尖刺
// 陷阱口径）。
DECLARE_DYNAMIC_MULTICAST_DELEGATE_ThreeParams(FOnLDElectricFenceDurabilityChanged,
	ALDElectricFence*, Fence, float, NewDurability, float, Delta);
// 耐久耗尽损坏（断电注销、不再电击，只剩物理阻挡；修理回耐久
// 后自动重新注册通电）
DECLARE_DYNAMIC_MULTICAST_DELEGATE_OneParam(FOnLDElectricFenceBroken, ALDElectricFence*, Fence);
// 玩家交互请求修理：本类不碰背包，由 ULDBuildingComponent 绑定
// 处理（同尖刺陷阱 OnRepairRequested 口径，建造组件已绑定）
DECLARE_DYNAMIC_MULTICAST_DELEGATE_TwoParams(FOnLDElectricFenceRepairRequested,
	ALDElectricFence*, Fence, AActor*, Interactor);
// 通电状态变化（蓝图接音效/粒子/UI 提示）：含超载被断电、发电
// 机停机/没油、恢复供电。只在真翻转时广播，不每拍重复。
DECLARE_DYNAMIC_MULTICAST_DELEGATE_TwoParams(FOnLDElectricFencePowerChanged,
	ALDElectricFence*, Fence, bool, bPowered);

// ============================================================================
// 电网围栏（营地防御构件，电力系统首个用电设备；末世生存对标
// 《明日之后》营地防御，只借玩法不抄素材）
// - 玩法：一段 300cm（一格建造位）围栏，通电时感染者（含 Boss）
//   贴上触发盒立即电击一跳、之后每 ShockIntervalSeconds 一跳，
//   在内期间移速乘 SlowMultiplier（电击僵直感）；每电一跳损耗
//   耐久，耗尽损坏待修理。断电（发电机停机/没油/超载被断/未连
//   发电机）时只是普通物理障碍：HitBox 照常挡 Pawn，但不电击
//   不减速。玩家/营地 NPC 默认不触发（bShockPlayer/bShockNPC
//   可开，开了同样吃电击+减速，误伤自负）；野生动物不触发。
// - 电力真实分配：功率占用 30W、优先级 100（防御最高档，见
//   ILDPowerConsumer 分档约定），BeginPlay 向 LinkSearchRadius
//   内最近的发电机注册（弱引用）；未找到/发电机被拆时 5 秒一拍
//   重试重连（bAutoLinkRetry 可关，集成放置钩子可直接调
//   TryLinkToNearestGenerator/LinkToGenerator）。注册成功不等于
//   通电：超载时发电机按优先级断电，本段 IsPowered() 为 false、
//   提示文案明说「超载断电」，不假装在工作。损坏时主动注销释
//   放 30W 给其他设备，修理后重新注册。
// - 伤害走现有口径：组装 FLDDamageInfo 交目标
//   ULDDamageReceiverComponent::ApplyDamageInfo（吃抗性/硬直/
//   死亡掉落），无受击组件走其静态直扣兜底
//   ApplyDamageWithoutReceiver（照抄 LDSpikeTrap 写法）。
//   DamageType 暂用 Environment（现有 ELDDamageType 无 Electric
//   枚举，共享文件待集成阶段加 Electric 后改此一处）；硬直值
//   StaggerPowerPerShock 较高，两跳左右打出硬直打断扑咬。
//   Instigator=围栏自身，电死不计玩家参与任务击杀（同陷阱）。
// - 减速无现成 Buff 系统：直接改 CharacterMovement MaxWalkSpeed
//   并在离开/断电/损坏/销毁时恢复，账本口径照抄尖刺陷阱（只在
//   当前速度仍约等于本围栏设下的减速值时恢复，外部改速不覆盖）。
//   已知局限同陷阱：两段围栏触发盒重叠时恢复顺序可能留残余
//   减速，摆放时避免触发盒互相重叠（并排拼接不重叠没问题）。
// - 手机架构：不开 Tick。重叠事件登记占用者，通电且占用者非空
//   才跑电击定时器；未连发电机时才跑 5 秒重连定时器，连上即停。
//   占位视觉：混凝土底座（继承 Mesh）+ 双立柱 + 三根横线 +
//   指示灯，基础形拼装染色非白膜，全部不投阴影；横线/指示灯
//   颜色随通电状态变（暗黄通电/锈色断电），只在状态翻转时刷。
// - 建造接线（待接）：继承 ALDBuildPiece，集成阶段在建造构件表
//   加 ElectricFence 行、PieceClass 显式指本类 C++ 路径（同
//   SpikeTrap 口径），造价建议见 Docs/PowerSystem.md；ghost
//   预览仍是基类占位盒。耐久即继承的 Health/MaxHealth（构件表
//   MaxHealth 建议 180 与构造一致）。
// ⚠️ 未编译验证（本机无 UE 环境），数值均为骨架值待真机手玩调。
// ============================================================================
UCLASS(Blueprintable)
class LASTDAWN_API ALDElectricFence : public ALDBuildPiece, public ILDPowerConsumer
{
	GENERATED_BODY()
public:
	ALDElectricFence();
	virtual void BeginPlay() override;
	virtual void EndPlay(const EEndPlayReason::Type EndPlayReason) override;

	// 双立柱/三根横线/指示灯：基础形拼装染色常驻（见类注释）
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "ElectricFence")
	UStaticMeshComponent* PostMeshA = nullptr;
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "ElectricFence")
	UStaticMeshComponent* PostMeshB = nullptr;
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "ElectricFence")
	UStaticMeshComponent* WireMeshA = nullptr;
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "ElectricFence")
	UStaticMeshComponent* WireMeshB = nullptr;
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "ElectricFence")
	UStaticMeshComponent* WireMeshC = nullptr;
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "ElectricFence")
	UStaticMeshComponent* LampMesh = nullptr;
	// 阻挡/交互盒：Visibility 供 Interact 射线命中、Pawn 防穿
	// （断电时仍是物理障碍）；比触发盒薄，贴栏感染者先入触发盒
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "ElectricFence")
	UBoxComponent* HitBox = nullptr;
	// 触发盒：只重叠不阻挡，罩住栏体两侧贴栏区域
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "ElectricFence")
	UBoxComponent* TriggerBox = nullptr;

	// 存档对号标记：关卡预置可填唯一值；留空按落点坐标派生
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "ElectricFence")
	FName FenceId = NAME_None;
	// 交互距离（cm，与收集器/陷阱 350 对齐）
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "ElectricFence",
		meta = (ClampMin = "0.0"))
	float InteractRange = 350.f;

	// 功率占用（W）：30W/段，100W 发电机带 3 段（90W）
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "ElectricFence|Power",
		meta = (ClampMin = "0.0"))
	float PowerDrawWatts = 30.f;
	// 供电优先级：100 = 防御最高档（分档约定见 ILDPowerConsumer）
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "ElectricFence|Power")
	int32 PowerPriority = 100;
	// 找发电机的搜索半径（cm）：与发电机 MaxCableDistance 对齐
	// 3000；两者取小生效（注册时发电机再校验一次电缆距离）
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "ElectricFence|Power",
		meta = (ClampMin = "0.0"))
	float LinkSearchRadius = 3000.f;
	// 未连发电机时是否 5 秒一拍自动重试（先建围栏后建发电机、
	// 发电机被拆后重连都靠它；集成放置钩子接好后可关掉省扫描）
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "ElectricFence|Power")
	bool bAutoLinkRetry = true;

	// 每跳电击伤害（骨架值：1 秒一跳约 12 DPS，高于尖刺陷阱
	// 10 DPS——电网要烧油+引噪音，回报须高于免费陷阱）
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "ElectricFence|Damage",
		meta = (ClampMin = "0.0"))
	float DamagePerShock = 12.f;
	// 电击间隔（秒）：通电且有占用者时定时器以此为周期
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "ElectricFence|Damage",
		meta = (ClampMin = "0.1"))
	float ShockIntervalSeconds = 1.f;
	// 每跳硬直累积（18：受击组件默认阈值 30，两跳打出硬直
	// 打断扑咬，电击僵直感主要靠它+减速）
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "ElectricFence|Damage",
		meta = (ClampMin = "0.0"))
	float StaggerPowerPerShock = 18.f;
	// 在内移速倍率（0.35 = 减速 65%，强于尖刺陷阱 0.55）
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "ElectricFence|Damage",
		meta = (ClampMin = "0.05", ClampMax = "1.0"))
	float SlowMultiplier = 0.35f;
	// 每电一跳损耗的耐久（多目标同贴时每目标各损一跳；满耐久
	// 180 约可电 360 跳，夜袭一晚多目标消耗明显，须修理维护）
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "ElectricFence|Damage",
		meta = (ClampMin = "0.0"))
	float DurabilityLossPerShock = 0.5f;

	// 触发对象配置：感染者恒触发；玩家/NPC 默认不触发
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "ElectricFence|Trigger")
	bool bShockPlayer = false;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "ElectricFence|Trigger")
	bool bShockNPC = false;

	UPROPERTY(BlueprintAssignable, Category = "ElectricFence")
	FOnLDElectricFenceDurabilityChanged OnDurabilityChanged;
	UPROPERTY(BlueprintAssignable, Category = "ElectricFence")
	FOnLDElectricFenceBroken OnFenceBroken;
	UPROPERTY(BlueprintAssignable, Category = "ElectricFence")
	FOnLDElectricFenceRepairRequested OnRepairRequested;
	UPROPERTY(BlueprintAssignable, Category = "ElectricFence")
	FOnLDElectricFencePowerChanged OnPowerChanged;

	// 统一交互入口（主角 Interact 射线命中时调用，同陷阱签名）：
	// 耐久未满且有修理监听时广播返回 true；满耐久/无监听/超距
	// 返回 false，状态看 GetInteractPrompt。
	UFUNCTION(BlueprintCallable, Category = "ElectricFence|Interact")
	bool Interact(AActor* Interactor);
	UFUNCTION(BlueprintPure, Category = "ElectricFence|Interact")
	FText GetInteractPrompt() const;

	// 修理：回 Amount 耐久（钳到 MaxHealth），返回修理后耐久；
	// 损坏状态修到 >0 自动重新向发电机注册（可能仍因超载/停机
	// 断电，IsPowered 查真实状态）。材料扣除由建造组件在修理
	// 委托处理里先扣，本函数只回耐久。
	UFUNCTION(BlueprintCallable, Category = "ElectricFence")
	float RepairFence(float Amount);
	// 建造系统耐久同步口：外部（建造修理/承伤）改耐久时走这里，
	// 同步 Health 并按损坏状态注册/注销电力；不广播耐久事件、
	// 不标脏（调用方负责），避免与 OnDurabilityChanged 镜像
	// 回路互相触发（同尖刺陷阱 SyncDurability 口径）。
	// DurabilityCeiling 为含熟练度增益的耐久上限绝对值：
	// MaxHealth 只升不降地抬到 max(当前上限, DurabilityCeiling,
	// NewDurability)，增益不被钳回构造上限；绝对值重复同步
	// 幂等不叠乘，无增益时与旧口径恒等。修理上限即抬升后的
	// MaxHealth。
	UFUNCTION(BlueprintCallable, Category = "ElectricFence")
	void SyncDurability(float NewDurability, float DurabilityCeiling = 0.f);
	// 对象池回收/关卡重置：清占用者并恢复其减速、停定时器、
	// 耐久回满、注销电力后重新注册；MaxHealth 回构造标准
	// 上限（增益不随池复用带到下一段，复用时由
	// SyncDurability 按新段上限重新抬升）。不广播事件。
	UFUNCTION(BlueprintCallable, Category = "ElectricFence")
	void ResetFenceState();

	UFUNCTION(BlueprintPure, Category = "ElectricFence")
	float GetDurability() const { return Health; }
	UFUNCTION(BlueprintPure, Category = "ElectricFence")
	float GetDurabilityFraction() const
	{
		return MaxHealth > 0.f ? FMath::Clamp(Health / MaxHealth, 0.f, 1.f) : 0.f;
	}
	// 是否已损坏失效（耐久 <=0；建造记录覆盖 Health 后以此为准）
	UFUNCTION(BlueprintPure, Category = "ElectricFence")
	bool IsBroken() const { return Health <= 0.f; }
	// 当前是否真实通电（发电机分配到功率；超载/停机/未连/损坏
	// 均为 false，区分原因看 IsLinkedToGenerator/GetInteractPrompt）
	UFUNCTION(BlueprintPure, Category = "ElectricFence|Power")
	bool IsPowered() const { return bPowered; }
	// 是否已向某台发电机注册（通电与否另看 IsPowered）
	UFUNCTION(BlueprintPure, Category = "ElectricFence|Power")
	bool IsLinkedToGenerator() const { return LinkedGenerator.IsValid(); }
	UFUNCTION(BlueprintPure, Category = "ElectricFence")
	int32 GetOccupantCount() const { return Occupants.Num(); }

	// 主动连接指定发电机（集成放置钩子/关卡蓝图接线用）：先从
	// 旧发电机注销再向新发电机注册；注册失败（超距等）保持未连
	// 状态并启动自动重试，返回 false 不假装连上。
	UFUNCTION(BlueprintCallable, Category = "ElectricFence|Power")
	bool LinkToGenerator(ALDGenerator* Generator);
	// 搜索半径内最近的发电机并连接（BeginPlay/重试/放置钩子共用）
	UFUNCTION(BlueprintCallable, Category = "ElectricFence|Power")
	bool TryLinkToNearestGenerator();

	// ---- ILDPowerConsumer（发电机回调，勿直接调用）----
	virtual float GetPowerDrawWatts() const override { return PowerDrawWatts; }
	virtual int32 GetPowerPriority() const override { return PowerPriority; }
	virtual void OnPowerSupplyChanged(bool bNewPowered) override;
	virtual void OnPowerSourceLost() override;

	// 存档导出/导入（集成状态见 FLDElectricFenceState 注释）。
	// ImportState 不广播事件，只恢复耐久+按损坏状态注册/注销
	// 电力+刷视觉；FenceId 以本段配置/派生为准不被存档覆盖。
	// 须在 BeginPlay 之后调用。
	FLDElectricFenceState ExportState() const;
	void ImportState(const FLDElectricFenceState& Data);

private:
	// 占用者减速账本（口径同尖刺陷阱）：BaseSpeed 为减速前基数，
	// AppliedSpeed 为本围栏设下的速度（恢复/重减速判定用）
	struct FFenceOccupantState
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

	// 该 Actor 是否应触发本围栏（感染者恒是；玩家/NPC 看开关）
	bool ShouldTrigger(AActor* Actor) const;
	// 登记占用者：通电时立即电击一跳+减速并启动定时器；断电时
	// 只登记（来电时对已贴栏者立即电击，见 OnPowerSupplyChanged）
	void AddOccupant(AActor* Actor);
	// 注销占用者并恢复其减速（离开/死亡/断电清理共用）
	void RemoveOccupant(AActor* Actor);
	// 电击定时器一跳：对全体占用者电击+重申减速，清理失效/已死者
	void ShockTick();
	// 对单个目标电击一跳并损耗耐久；返回本跳是否实际扣血
	bool ApplyShockHit(AActor* Target);
	// 减速/恢复（账本口径见类注释）
	void ApplySlow(FFenceOccupantState& State);
	void RestoreSlow(FFenceOccupantState& State);
	// 耐久耗尽损坏处理：停电击、恢复减速、注销电力释放功率、
	// 广播 OnFenceBroken（bBroadcast=false 时静默，读档/同步用）
	void HandleBroken(bool bBroadcast);
	// 未连发电机时的重试一拍：找到并连上即停定时器
	void LinkRetryCheck();
	// 启动/停止重连定时器（已连/损坏/关自动重试时不启动）
	void RefreshLinkRetryTimer();
	// 占位视觉落地（BeginPlay 一次）：底座+立柱+横线+指示灯，
	// 蓝图已指定网格时不覆盖
	void EnsureVisuals();
	// 按通电状态刷横线/指示灯颜色（只在状态翻转时调用）
	void RefreshVisual();
	// 占位色写入（与 LDRainCollector 同口径）
	void ApplyPlaceholderTint(UMaterialInstanceDynamic*& Mid,
		UPrimitiveComponent* MeshComp, const FLinearColor& Color);

	// 所连发电机（弱引用：发电机销毁经 OnPowerSourceLost 清理，
	// 弱引用失效兜底；本段销毁时在 EndPlay 主动注销）
	TWeakObjectPtr<ALDGenerator> LinkedGenerator;
	bool bPowered = false;
	// EndPlay 进行中标记：注销电力触发的回调不再启动重连定时器
	bool bEndingPlay = false;
	// 读档恢复/对象池重置期间抑制 OnPowerChanged 广播（状态照常
	// 落账、视觉照常刷，只是不对外发事件，同 ImportState 口径）
	bool bSuppressPowerBroadcast = false;
	TArray<FFenceOccupantState> Occupants;

	UPROPERTY(Transient)
	UMaterialInstanceDynamic* BaseTintMaterial = nullptr;
	UPROPERTY(Transient)
	UMaterialInstanceDynamic* PostTintMaterialA = nullptr;
	UPROPERTY(Transient)
	UMaterialInstanceDynamic* PostTintMaterialB = nullptr;
	UPROPERTY(Transient)
	UMaterialInstanceDynamic* WireTintMaterialA = nullptr;
	UPROPERTY(Transient)
	UMaterialInstanceDynamic* WireTintMaterialB = nullptr;
	UPROPERTY(Transient)
	UMaterialInstanceDynamic* WireTintMaterialC = nullptr;
	UPROPERTY(Transient)
	UMaterialInstanceDynamic* LampTintMaterial = nullptr;

	FTimerHandle ShockTimer;
	FTimerHandle LinkRetryTimer;
};

#pragma once
#include "CoreMinimal.h"
#include "GameFramework/Character.h"
#include "TimerManager.h"
#include "Combat/LDCombatTypes.h" // FLDDamageInfo：UFUNCTION 参数须完整类型（UHT thunk），前置声明不够
#include "LDSurvivalComponent.h" // 内联 IsAlive() 调 Survival->IsAlive()，须完整类型（仅前置声明会 C2027）
#include "LDCampNpcCharacter.generated.h"

class ULDCampNpcComponent;
class ULDDamageReceiverComponent;
class ALDDayNightCycle;
class ALDNightRaidManager;
class ALDWatchtower;

// 营地 NPC 日夜作息状态（Docs/CampNpcSchedule.md）：白天巡逻/停留、
// 夜里回篝火聚集休息、夜袭/受击警戒、对话暂停。蓝图/AnimBP 读
// ScheduleState 切站姿/坐姿占位，行走混合读 GetVelocity 即可
UENUM(BlueprintType)
enum class ELDCampNpcScheduleState : uint8
{
	DayPatrol,   // 白天走向下一巡逻点
	DayDwell,    // 白天到点停留（面朝营地中心）
	NightGather, // 入夜走向篝火休息位
	NightRest,   // 夜里篝火边休息（面朝篝火，坐/站姿蓝图占位）
	Alert,       // 夜袭/受击：先退到篝火休息位，再原地警戒面朝外
	Talking,     // 与玩家交互对话中：暂停移动，结束/超时恢复作息
	GarrisonDuty, // 瞭望塔驻守：走向塔基驻守位（尾部追加，不挪既有值）
	GarrisonHold  // 瞭望塔驻守：已到驻守位停留，面朝营地外警戒
};

// 玩家与 NPC 交互成功时广播（蓝图接对话 UI / 委托链，见 Interact 注释）
DECLARE_DYNAMIC_MULTICAST_DELEGATE_TwoParams(FOnLDNpcInteracted, FName, NpcId, AActor*, Interactor);
// NPC 死亡时广播（人口登记簿另有自己的 OnNpcDied，本委托给蓝图播倒地/收尸）
DECLARE_DYNAMIC_MULTICAST_DELEGATE_OneParam(FOnLDNpcCharacterDied, FName, NpcId);
// 作息状态变化时广播（蓝图切休息姿势占位/播提示音，见上枚举）
DECLARE_DYNAMIC_MULTICAST_DELEGATE_TwoParams(FOnLDNpcScheduleStateChanged,
	FName, NpcId, ELDCampNpcScheduleState, NewState);

// ============================================================================
// 营地 NPC 本体：核心五人（NPC_SHEN 沈伯 / NPC_TANG 阿棠 / NPC_CHUI 老锤 /
// NPC_LIN 林晚 / NPC_MAN 小满，Story.md §4）与招募者共用此基类，蓝图子类
// 一人一个（BP_NPC_Shen 等），只填 NpcId/DisplayName 并指定骨骼网格。
// 骨骼网格 C++ 里留空：蓝图子类在 Mesh 组件指定正常人类模型——
// Content/Characters/OpenSource/Quaternius_ZombieApocalypse 的幸存者
// Lis/Matt/Sam/Shaun（CC0，见 Docs/AssetManifest.md §2.1；五人四模型，
// 一人换装/换材质区分）。NPC 必须是与感染者明显区分的正常人类，
// 禁止拿同包僵尸模型（Content/Infected/...）充 NPC。
// 手机架构：Actor Tick 关闭、无 AI 控制器；日夜作息走低频定时器
// （决策 0.5Hz 按 NpcId 错峰、行走时 4Hz 覆写水平速度，移动组件
// 积分+碰撞滑动，与伙伴犬同口径；不依赖 NavMesh，巡逻点为营地内
// 开阔地直线往返，见 Docs/CampNpcSchedule.md）；面向玩家转向走
// 0.5s 低频定时器（≤2Hz）+ 距离裁剪；生存组件 Tick 关闭、
// 衰减清零（NPC 不会饿死/渴死，只会被打死——夜袭打死 NPC 是
// camp_population 的前提，见 Systems/LDCampPopulationComponent.h）。
// 人口登记：构造里自带 ULDCampNpcComponent，蓝图不用再手动挂；
// NpcId 只填本类这一处，OnConstruction/PreInitializeComponents 同步给
// 组件（组件 BeginPlay 在 Actor 的 Super::BeginPlay() 内触发，等 Actor
// BeginPlay 再同步就晚了，组件会因 NpcId 为空放弃注册）。
// ============================================================================
UCLASS(Blueprintable)
class LASTDAWN_API ALDCampNpcCharacter : public ACharacter
{
	GENERATED_BODY()
public:
	ALDCampNpcCharacter();
	virtual void OnConstruction(const FTransform& Transform) override;
	virtual void PreInitializeComponents() override;
	virtual void BeginPlay() override;
	virtual void EndPlay(const EEndPlayReason::Type EndPlayReason) override;

	// 人口登记标记（构造自带，NpcId 由本类同步，蓝图不要改组件上的值）
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "NPC")
	ULDCampNpcComponent* CampNpc;
	// 血量载体：现有战斗路径（感染者 TryAttack、玩家空手扇形、武器兜底）
	// 都按 FindComponentByClass<ULDSurvivalComponent> 找它扣血
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "NPC")
	ULDSurvivalComponent* Survival;
	// 受击结算：武器/投射物优先走它（ApplyDamageInfo 转发生存组件）；
	// 默认已调成 NPC 口径：无爆头/肢体倍率、不击退、不硬直（站桩），
	// OnDamaged 仍广播供蓝图播受击反应
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "NPC")
	ULDDamageReceiverComponent* DamageReceiver;

	// NPC_SHEN/TANG/CHUI/LIN/MAN（Story.md §4）；招募者填自有 Id。
	// 这是唯一填写处（python 属性名 npc_id），组件上的同名字段自动同步
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "NPC")
	FName NpcId = NAME_None;
	// 交互提示/对话 UI 显示名（沈伯/阿棠/老锤/林晚/小满）
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "NPC")
	FText DisplayName;
	// 血量上限（PreInitializeComponents 灌入 Survival 并回满；
	// 感染者 80、主角 100，NPC 默认 120，夜袭能扛几下但真会被打死）
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "NPC|Health",
		meta = (ClampMin = "1.0"))
	float MaxHealth = 120.f;
	// 交互距离（cm，与主角 InteractRange 350 对齐）
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "NPC|Interact",
		meta = (ClampMin = "0.0"))
	float InteractRange = 350.f;
	// 玩家靠近时缓慢转身面向玩家（低频定时器，非 Tick）
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "NPC|FacePlayer")
	bool bFacePlayerWhenNear = true;
	// 转向触发距离（cm），超出不查、不转（距离裁剪）
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "NPC|FacePlayer",
		meta = (ClampMin = "0.0"))
	float FacePlayerRange = 600.f;
	// 转向检查间隔（秒），BeginPlay 钳到 ≥0.5，即最高 2Hz
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "NPC|FacePlayer",
		meta = (ClampMin = "0.5"))
	float FaceCheckInterval = 0.5f;

	// ---- 日夜作息（Docs/CampNpcSchedule.md）----
	// 关 = 回到原地站桩（MaxWalkSpeed 清零、不起作息定时器）
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "NPC|Schedule")
	bool bEnableSchedule = true;
	// 营地中心 = 篝火位置（cm）。现有营地篝火在原点、围墙半边 1700，
	// (-1250,0) 是南门出生点不是中心（create_main_level.py 核对）；
	// 巡逻点/夜休位都是相对本点的偏移，关卡挪营地只改这一处
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "NPC|Schedule")
	FVector CampCenter = FVector::ZeroVector;
	// 巡逻/回篝火慢走速度（cm/s；主角步行远快于此，NPC 不抢镜）
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "NPC|Schedule",
		meta = (ClampMin = "10.0"))
	float ScheduleWalkSpeed = 140.f;
	// 到巡逻点停留时长随机区间（秒）
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "NPC|Schedule",
		meta = (ClampMin = "0.0"))
	float PatrolDwellMinSeconds = 6.f;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "NPC|Schedule",
		meta = (ClampMin = "0.0"))
	float PatrolDwellMaxSeconds = 14.f;
	// 作息决策间隔（秒）：默认 2s = 0.5Hz，五人按 NpcId 错峰，
	// 只查昼夜/夜袭/距离/到点，不做全图扫描（昼夜与夜袭管理器
	// 弱引用缓存，找不到按白天无夜袭处理，骨架关卡不崩）
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "NPC|Schedule",
		meta = (ClampMin = "0.5"))
	float ScheduleDecisionInterval = 2.f;
	// 行走步进间隔（秒）：仅行走状态起表，覆写水平速度+朝向；
	// 停留/休息/远距裁剪时停表，零常驻开销
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "NPC|Schedule",
		meta = (ClampMin = "0.05"))
	float ScheduleMoveStepInterval = 0.25f;
	// 距离裁剪（cm）：玩家超出此距停移动、只保留位置与状态，
	// 回到范围内下一次决策自动续走（不瞬移补位）
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "NPC|Schedule",
		meta = (ClampMin = "0.0"))
	float ScheduleCullDistance = 6000.f;
	// 夜休位距篝火半径（cm）：五人按 NpcId 分角度围坐，不重叠
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "NPC|Schedule",
		meta = (ClampMin = "100.0"))
	float NightRestRadius = 380.f;
	// 受击后警戒保持时长（秒）：夜袭进行中则整场警戒，不看此值
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "NPC|Schedule",
		meta = (ClampMin = "0.0"))
	float AlertHoldSeconds = 12.f;
	// 交互后对话暂停自动恢复时长（秒）：蓝图对话结束调 EndTalking
	// 立即恢复；不调则超时自动恢复，防对话 UI 异常把 NPC 锁死站桩
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "NPC|Schedule",
		meta = (ClampMin = "1.0"))
	float TalkPauseSeconds = 15.f;
	// 自定义巡逻点（相对 CampCenter 的 XY 偏移，cm）：非空则覆盖
	// 内置按 NpcId 的路线表；招募者/新 NPC 不填走出生点周边小环线
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "NPC|Schedule")
	TArray<FVector2D> CustomPatrolOffsets;
	// 当前作息状态（AnimBP/蓝图读它切休息姿势占位）
	UPROPERTY(BlueprintReadOnly, Category = "NPC|Schedule")
	ELDCampNpcScheduleState ScheduleState = ELDCampNpcScheduleState::DayDwell;

	UPROPERTY(BlueprintAssignable, Category = "NPC|Interact")
	FOnLDNpcInteracted OnInteract;
	UPROPERTY(BlueprintAssignable, Category = "NPC|Health")
	FOnLDNpcCharacterDied OnDied;
	UPROPERTY(BlueprintAssignable, Category = "NPC|Schedule")
	FOnLDNpcScheduleStateChanged OnScheduleStateChanged;

	// 运行时改 Id（招募者生成后赋 Id 等）：同步组件；已注册则先注销旧
	// Id 再注册新 Id。关卡摆好的核心五人不用调，编辑器填 NpcId 即可
	UFUNCTION(BlueprintCallable, Category = "NPC")
	void SetNpcId(FName NewNpcId);

	// 交互入口（玩家 Interact 射线/HUD 交互按钮命中本 NPC 时调用；
	// Interactor 传空则按玩家 Pawn 算距离）。存活且在 InteractRange 内
	// 才成功：广播 OnInteract + 调蓝图 ReceiveInteract，返回是否成功。
	// 任务逻辑不在本类硬编码：蓝图在 OnInteract/ReceiveInteract 里接
	// 主角身上的 ULDQuestComponent（每人 5 环委托，任务 Id
	// NPC_SHEN_Q1~Q5 / NPC_TANG_Q1~Q5 / NPC_CHUI_Q1~Q5 /
	// NPC_LIN_Q1~Q5 / NPC_MAN_Q1~Q5，见 Systems/LDQuestComponent.h）
	// 与 ULDStoryComponent（GetNpcChainCurrentQuest 查当前环、
	// AddNpcAffinity 加好感；AdvanceNpcChain 由任务组件自动调，
	// 蓝图不要重复调）。典型接法：查当前环 -> 未接则 AcceptQuest、
	// 待交付则 TurnInQuest -> 播对话。
	UFUNCTION(BlueprintCallable, Category = "NPC|Interact")
	bool Interact(AActor* Interactor);

	// 蓝图交互事件（与 OnInteract 委托同触发，子类重写播对话/开 UI）
	UFUNCTION(BlueprintImplementableEvent, Category = "NPC|Interact")
	void ReceiveInteract(AActor* Interactor);

	// 显式扣血入口（剧情/夜袭离屏结算/蓝图事件用；常规战斗走
	// Survival/DamageReceiver 即可，不用调这里）。返回实际扣血量，
	// 已死返回 0。血量归零走与战斗死亡相同的 HandleSurvivalDeath：
	// 调 ULDCampNpcComponent::NotifyDied 上报登记簿写死标记并重算
	// camp_population（登记簿绑的 Survival::OnDeath 也会触发重算，
	// 两条路都幂等）
	UFUNCTION(BlueprintCallable, Category = "NPC|Health")
	float ApplyNpcDamage(float Amount, AActor* Instigator = nullptr);

	UFUNCTION(BlueprintPure, Category = "NPC|Health")
	bool IsAlive() const { return !bDead && Survival && Survival->IsAlive(); }

	// 对话结束（蓝图对话 UI 关闭时调）：立即恢复作息；不调则
	// TalkPauseSeconds 后自动恢复。Interact 成功时自动进入暂停
	UFUNCTION(BlueprintCallable, Category = "NPC|Schedule")
	void EndTalking();

	// 是否正在作息行走（AnimBP 也可直接读 GetVelocity().Size2D）
	UFUNCTION(BlueprintPure, Category = "NPC|Schedule")
	bool IsScheduleMoving() const
	{
		return ScheduleState == ELDCampNpcScheduleState::DayPatrol
			|| ScheduleState == ELDCampNpcScheduleState::NightGather
			|| ScheduleState == ELDCampNpcScheduleState::GarrisonDuty
			|| (ScheduleState == ELDCampNpcScheduleState::Alert && bAlertMoving);
	}

	// ---- 瞭望塔驻守职责（Docs/Watchtower.md 集成清单第 6 项）----
	// 指派入口（HUD 驻守面板调）：记下目标塔并立即走向塔基驻守位
	// （塔基朝营地中心一侧偏移，落在塔 GarrisonRange 内），到点
	// 停留面朝营地外。驻守让位于：对话暂停（谈完再走）、本人受击
	// 警戒（退篝火，警戒结束自动回塔）；夜里不回篝火、夜袭进行中
	// 本人未受击时不离塔（驻守正是夜里给塔满半径，离塔等于白派）。
	// bEnableSchedule=false 的站桩 NPC 被指派时同样起行（玩家明确
	// 命令优先于站桩配置），撤下后回站桩。返回是否接受（塔为空/
	// 本人已死拒绝）。同一 NPC 同时只守一座塔：改派新塔直接覆盖
	// 旧职责，旧塔侧指派清理由调用方（HUD）先撤，见面板实现。
	UFUNCTION(BlueprintCallable, Category = "NPC|Garrison")
	bool SetGarrisonDuty(ALDWatchtower* Tower);
	// 撤下驻守：清职责并立即恢复日夜作息（或站桩）；对话/警戒中
	// 只清职责、不打断当前状态，结束后按作息走。无职责时无操作。
	UFUNCTION(BlueprintCallable, Category = "NPC|Garrison")
	void ClearGarrisonDuty();
	UFUNCTION(BlueprintPure, Category = "NPC|Garrison")
	bool HasGarrisonDuty() const { return bGarrisonDuty; }
	// 当前驻守的塔（未驻守/塔已销毁返回 nullptr；HUD 对账用它
	// 核对塔侧指派与 NPC 职责是否一致，含读档重绑后补派职责）
	UFUNCTION(BlueprintPure, Category = "NPC|Garrison")
	ALDWatchtower* GetGarrisonTower() const;

	// 蓝图死亡事件（播倒地动画/音效；尸体保留或销毁由蓝图决定，
	// 本类只关碰撞与移动、停转向定时器，不直接 Destroy——登记簿
	// 读档抑制已死 NPC 时会自行销毁/隐藏，见登记簿注释）
	UFUNCTION(BlueprintImplementableEvent, Category = "NPC|Health")
	void ReceiveDeath();

protected:
	UFUNCTION() void HandleSurvivalDeath();
	UFUNCTION() void HandleFacePlayerCheck();
	// 作息决策（0.5Hz 错峰）：昼夜边沿/夜袭/受击警戒/对话超时/
	// 远距裁剪/到点停留在此统一裁决，行走本身走 MoveStep 表
	UFUNCTION() void HandleScheduleDecision();
	// 行走步进（4Hz，仅行走状态）：朝当前目标覆写水平速度+朝向，
	// 到点切停留/休息；卡住（决策周期内几乎没挪动）跳过该点
	UFUNCTION() void HandleScheduleMoveStep();
	// 受击（DamageReceiver::OnDamaged）：停巡逻进警戒，退篝火边
	UFUNCTION() void HandleScheduleDamaged(float FinalDamage,
		const FLDDamageInfo& Info);

private:
	// 把本类 NpcId 同步给 CampNpc 组件；本类为空而组件已填时反向
	// 认领（兼容旧蓝图只填了组件），保证注册时 Id 已就位
	void SyncNpcIdToComponent();

	// 作息内部件（实现与路线表见 .cpp / Docs/CampNpcSchedule.md）
	void SetScheduleState(ELDCampNpcScheduleState NewState);
	void StopScheduleMovement();
	void StartScheduleMoveTimer();
	// 起作息决策表（未在跑才起，首拍按 NpcId 错峰）：BeginPlay
	// 作息开启时与 SetGarrisonDuty（站桩 NPC 被指派）共用
	void EnsureScheduleDecisionTimer();
	// 驻守裁决一拍（决策表内调用）：未到驻守位起行、到点停留
	// 面朝外、卡住等待到期重试；返回 true 表示本拍已裁决
	bool HandleGarrisonDecision(float NowSeconds);
	void EnterAlert(float NowSeconds);
	// 当前巡逻路线（世界坐标 XY）：自定义表 > 内置 NpcId 表 >
	// 出生点周边小环线（招募者）
	TArray<FVector2D> ResolvePatrolRoute() const;
	// 夜休位（世界坐标 XY）：CampCenter + 按 NpcId 分角度的半径偏移
	FVector2D ResolveNightRestSpot() const;
	ALDDayNightCycle* ResolveDayNight();
	ALDNightRaidManager* ResolveNightRaid();

	bool bDead = false;
	FTimerHandle FacePlayerTimer;
	FTimerHandle ScheduleDecisionTimer;
	FTimerHandle ScheduleMoveTimer;
	TWeakObjectPtr<ALDDayNightCycle> CachedDayNight;
	TWeakObjectPtr<ALDNightRaidManager> CachedNightRaid;
	FVector HomeLocation = FVector::ZeroVector; // BeginPlay 出生/摆放点
	int32 PatrolIndex = 0;          // 当前/下一巡逻点下标
	FVector2D MoveTargetXY = FVector2D::ZeroVector;
	float StateUntilSeconds = 0.f;  // 停留/对话暂停到期时刻（世界秒）
	float AlertUntilSeconds = 0.f;  // 受击警戒保持到期时刻
	float LastDecisionPosCheckAt = 0.f;
	FVector2D LastDecisionPosXY = FVector2D::ZeroVector;
	bool bAlertMoving = false;      // Alert 态是否还在退往篝火
	bool bScheduleCulled = false;   // 远距裁剪中（停移动保位置）
	// 瞭望塔驻守职责（SetGarrisonDuty 写入、ClearGarrisonDuty/
	// 死亡清除；不落盘——存档只存塔侧 GarrisonNpcId，读档后由
	// HUD 对账按塔侧指派补派职责，见 LDTouchHUDWidget）
	bool bGarrisonDuty = false;
	TWeakObjectPtr<ALDWatchtower> GarrisonTower;
	FVector2D GarrisonPostXY = FVector2D::ZeroVector; // 驻守位（塔基偏移）
	float GarrisonEffectiveRange = 0.f; // 塔 GarrisonRange 快照（卡住判定）
};

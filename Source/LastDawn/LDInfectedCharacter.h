#pragma once
#include "CoreMinimal.h"
#include "Combat/LDCombatTypes.h" // FLDLootEntry（精英掉落基准快照）
#include "Systems/LDItemTypes.h" // FLDItemAmount（尸体剩余战利品）
#include "GameFramework/Character.h"
#include "TimerManager.h" // FTimerHandle（尸体搜刮窗口一次性定时器）
#include "LDInfectedCharacter.generated.h"

class ULDSurvivalComponent;
class ULDDamageReceiverComponent;
class ALDPlayerCharacter;
class UMaterialInterface;
class UStaticMeshComponent;
class ALDInfectedCharacter;

// 尸体搜刮请求（口径同 ALDScavengePoint::OnScavengeRequested）：
// 玩家对可搜刮尸体 Interact 时广播，集成方（主角）逐项查背包
// CapacityFor 后 AddItem 入包、再回调 ConsumeCorpseLoot 扣尸体
// 剩余——满包/超重装不下的部分留在尸体里不吞（不走 GrantItems
// 溢出暂存，尸体本身就是暂存）。未绑监听时 Interact 返回 false
// 无动作（本类不直接碰背包）；主角 Interact 分支须先绑再调，
// 确切集成片段见 Docs/CorpseLoot.md。
DECLARE_DYNAMIC_MULTICAST_DELEGATE_TwoParams(FOnLDCorpseLootRequested, ALDInfectedCharacter*, Corpse, AActor*, Interactor);
// 尸体战利品变化（死亡开窗/被拿走一部分/搜空/窗口超时）：
// HUD 提示/标记听这个，不用轮询
DECLARE_DYNAMIC_MULTICAST_DELEGATE_OneParam(FOnLDCorpseLootChanged, ALDInfectedCharacter*, Corpse);

// 感染者：与主角明显区分的形象（模型/材质在 Content 里指定，不抄任何现成游戏素材）。
//
// 任务击杀事件源（2026-12-31 接线批）：
// - 受击组件直接挂在 C++ 构造里（此前只靠蓝图添加，纯 C++ 刷出的感染者
//   没有受击组件，武器伤害走生存组件直扣的兜底路径，弱点/抗性/掉落/
//   死亡广播全不生效；种类组件、夜袭、刷怪导演都默认它存在）。
//   蓝图子类不要再手动加第二个同名 DamageReceiver 组件，否则
//   FindComponentByClass 取到哪一个不确定。Boss 子类构造里同名
//   CreateDefaultSubobject 取到的是本组件（UE 组件覆盖语义）。
// - 死亡只认生存组件 OnDeath 一条路（受击组件扣血也转发到它，
//   直扣路径同样触发），bKillReported 保证一条命只报一次；
//   对象池回收/尸体超时不触发死亡事件，不会重复计数。
// - 只计玩家参与的击杀：NoteDamageInstigator 记录最近一次玩家伤害，
//   死亡时距最后一次玩家伤害在参与窗口内才 NotifyKilled；纯 NPC/
//   环境击杀不计，玩家打过、NPC 补刀计。参与记录在池复用重置时
//   清除（ResetKillTrackingForPool，刷怪导演/种类灌入/Boss 重置调用），
//   另在存活状态下收到玩家伤害时自动重新武装，防漏重置的复用路径
//   把上一条命的参与记录带到下一条命。
UCLASS()
class LASTDAWN_API ALDInfectedCharacter : public ACharacter
{
	GENERATED_BODY()
public:
	ALDInfectedCharacter();
	virtual void BeginPlay() override;
	virtual void EndPlay(const EEndPlayReason::Type EndPlayReason) override;
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category="Survival") ULDSurvivalComponent* Survival;
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category="Combat") ULDDamageReceiverComponent* DamageReceiver;
	UPROPERTY(EditAnywhere, Category="Combat") float AttackDamage = 12.f;
	UPROPERTY(EditAnywhere, Category="Combat") float AttackRange = 180.f;
	UPROPERTY(EditAnywhere, Category="Combat") float AttackCooldown = 1.2f;
	UFUNCTION(BlueprintCallable, Category="Combat") void TryAttack(AActor* Target);

	// 记录一次伤害来源（受击组件在扣血前调，空手攻击在玩家侧调）：
	// 只有来源是玩家时才更新参与记录，非玩家伤害不清除已有记录，
	// 这样「玩家打残、NPC/环境补刀」仍算玩家参与。
	void NoteDamageInstigator(AActor* Instigator);
	// 池复用/重新刷出时清参与记录与已报标记（与生存组件 RestoreFull、
	// 受击组件 ResetForPool 同批调用）。
	void ResetKillTrackingForPool();

	// ---- 难度血量倍率注入（ULDDifficultySettings::
	// GetInfectedHealthMultiplier，剧情 0.75 / 标准 1.0 / 末世
	// 1.40）----
	// 口径：只在「新一条命开始」时按当时难度定 MaxHealth，难度
	// 中途切换不回溯已存活个体（不改其 MaxHealth/当前血量），
	// 只影响之后刷出/复用的个体。防重复缩放靠基准值：MaxHealth
	// 恒由 BaseMaxHealth（未缩放基准）× 当前倍率绝对赋值算出，
	// 从不拿已缩放的 MaxHealth 再乘，池复用多少次都不叠乘；
	// 标准档倍率 1.0，MaxHealth 与接入前逐值相等（恒等）。
	// 种类灌入 / Boss 重置走本函数传数据表基准（每次重定基准，
	// 池复用换种类不串上一条命的血量），内部 RestoreFull 回满。
	void ApplyBaseMaxHealthForNewLife(float InBaseMaxHealth);
	// 无种类数据的刷出路径（刷怪导演环境/波次怪、夜袭与 Boss
	// 召唤的无种类组件兜底）走本函数替代直接 RestoreFull：基准
	// 未捕获时先捕获当前 MaxHealth（构造/BP 默认值，此时尚未
	// 缩放），已捕获则沿用上次基准（与此前 RestoreFull 沿用
	// MaxHealth 同口径）；随后按当前难度绝对赋值并回满。
	// 预置怪在 BeginPlay 按同一基准缩放（保血量比例，不回满，
	// 不覆盖关卡摆放的残血设定）；读档不恢复感染者个体（存档
	// 无感染者血量字段），不存在读档重复缩放。
	void ResetHealthForNewLife();

	// ---- 血月精英（2027-01-01 接通）----
	// 选种归刷怪方：血月夜新刷出时按
	// ALDBloodMoonManager::GetEliteChance01() 掷骰（第 1 轮
	// 25%、逐轮 +2% 封顶 35%，非血月夜恒不精英），三条刷怪
	// 路径均已接：刷怪导演（LDSpawnDirector::SpawnInfectedAt）、
	// 夜袭（LDNightRaidManager::SpawnOne）、Boss 召唤小怪
	// （LDBossCharacter::SkillSummon，Boss 本体不参与）。Boss 本体永不
	// 精英（setter 内强制 false，防刷怪类误填 Boss 蓝图）。
	// 调用契约（池复用防残留的核心）：每条新命刷怪方必须在
	// ResetHealthForNewLife/ApplyBaseMaxHealthForNewLife 之前
	// 调一次 SetEliteForNewLife(掷骰结果)——血量在健康重置时
	// 按「种类/构造基准 × 难度倍率 × 精英倍率」绝对赋值（乘序
	// 写死在此，标准档难度 1.0 时即基准 ×2.2）。漏调的刷怪
	// 路径（未来新增刷怪处漏调）复用池中精英时，健康重置会发现
	// 本条命无人做精英决定并自动清掉上一条命的精英标记/体型/
	// 染色/掉落加成，不残留。种类灌入（ApplySpecies）会覆盖
	// 体型与掉落表，其末尾调 ReapplyEliteAfterSpeciesData 按
	// 新基准重挂精英表现，故 setter 在灌入前/后调都成立。
	UPROPERTY(BlueprintReadOnly, Category="Combat|Elite") bool bIsElite = false;
	// 精英倍率（骨架值待真机调）：血量 ×2.2、伤害 ×1.4、
	// 体型 ×1.15（相对种类/BP 基准体型）
	UPROPERTY(EditAnywhere, Category="Combat|Elite", meta=(ClampMin="1.0"))
	float EliteHealthMultiplier = 2.2f;
	UPROPERTY(EditAnywhere, Category="Combat|Elite", meta=(ClampMin="1.0"))
	float EliteDamageMultiplier = 1.4f;
	UPROPERTY(EditAnywhere, Category="Combat|Elite", meta=(ClampMin="1.0"))
	float EliteScaleMultiplier = 1.15f;
	UFUNCTION(BlueprintPure, Category="Combat|Elite") bool IsElite() const { return bIsElite; }
	// 伤害结算点读本倍率（普攻 TryAttack、种类特殊技能）：
	// 乘序为 种类基础伤害 × 精英倍率 × 难度倍率（难度在受击
	// 组件/TryAttack 内后乘）。不把精英倍率写进 AttackDamage
	// 字段——种类 RefreshStats 会按数据表覆写该字段，写进去
	// 会被昼夜切换抹掉或重复叠乘
	float GetEliteDamageMultiplier() const
	{
		return bIsElite ? FMath::Max(EliteDamageMultiplier, 1.f) : 1.f;
	}
	// 刷怪方每条新命调一次（契约见上）。立即挂/卸体型、锈红
	// 染色、发光眼与掉落加成；血量在随后的健康重置时生效
	void SetEliteForNewLife(bool bElite);
	// 种类数据灌入后重挂（ULDInfectedSpeciesComponent 调用）：
	// 以刚灌入的体型/掉落表为新基准重算精英表现；非精英时
	// 只刷新基准快照、不改任何表现
	void ReapplyEliteAfterSpeciesData();

	// ---- 尸体搜刮（2027-01-01）----
	// 死亡（生存组件 OnDeath，与玩家参与判定无关，NPC/环境击杀
	// 的尸体同样可搜）时按种类掷一份尸体战利品并开搜刮窗口，
	// 与受击组件死亡地面掉落（SpawnLoot）并存、数值刻意更小：
	// 地面掉落是击杀奖励，搜刮是走近尸体的额外收益，不双份大额。
	// 即时搜刮（不做读条）：触屏战斗流里读条需 HUD 进度+打断
	// 规则，现无此 UI，且尸体窗口本就限时；走近按交互一次拿走
	// 装得下的部分。满包剩余留在尸体里可再交互（这不算重复
	// 搜刮）；全部拿走后窗口关闭、不可再搜。窗口超时剩余自动
	// 清理（一次性定时器，无 Tick）。尸体回收归刷怪方（夜袭/
	// 刷怪导演 CorpseLingerSeconds），本类不自行回池；窗口
	// 45 秒须与回收方对齐，否则尸体先被回收、窗口形同虚设
	// （集成待办见 Docs/CorpseLoot.md）。波次/据点清剿计数在
	// 死亡时已扣除（夜袭 AliveCount、据点存活重数），延长尸体
	// 停留不软锁推进，只占池名额。
	UPROPERTY(EditAnywhere, Category="Combat|CorpseLoot", meta=(ClampMin="1.0"))
	float CorpseLootWindowSeconds = 45.f;
	UPROPERTY(EditAnywhere, Category="Combat|CorpseLoot", meta=(ClampMin="0.0"))
	float CorpseLootInteractRange = 300.f;
	UPROPERTY(BlueprintAssignable, Category="Combat|CorpseLoot") FOnLDCorpseLootRequested OnCorpseLootRequested;
	UPROPERTY(BlueprintAssignable, Category="Combat|CorpseLoot") FOnLDCorpseLootChanged OnCorpseLootChanged;
	// 统一交互入口（主角 Interact 射线命中尸体胶囊时调用，与
	// 搜刮点同签名同口径；Interactor 传空按玩家 Pawn 算距离）。
	// 窗口开、尸体内有物资、距离内且有监听时广播请求返回
	// true；存活/已搜空/已超时/超距/无监听返回 false，状态看
	// GetCorpseLootPrompt。
	UFUNCTION(BlueprintCallable, Category="Combat|CorpseLoot") bool Interact(AActor* Interactor);
	UFUNCTION(BlueprintPure, Category="Combat|CorpseLoot") FText GetCorpseLootPrompt() const;
	UFUNCTION(BlueprintPure, Category="Combat|CorpseLoot") bool IsCorpseLootable() const;
	UFUNCTION(BlueprintPure, Category="Combat|CorpseLoot")
	TArray<FLDItemAmount> GetRemainingCorpseLoot() const { return RemainingCorpseLoot; }
	// 窗口剩余秒数（未开窗/已关 0；回收方据此推迟回池、HUD
	// 提示用）。尸体已搜空时窗口已关，回收方无需再等。
	UFUNCTION(BlueprintPure, Category="Combat|CorpseLoot") float GetCorpseLootWindowRemainingSeconds() const;
	// 扣尸体物资：集成方确认已入包 Count 件后调用，返回实际
	// 扣除件数（不足只扣现有，防串账）。扣空自动关窗+广播，
	// 之后 Interact 恒 false（搜刮一次、不可重复）。本函数不
	// 入包，入包在集成方。
	UFUNCTION(BlueprintCallable, Category="Combat|CorpseLoot") int32 ConsumeCorpseLoot(FName ItemId, int32 Count);
	// 池复用/新一条命清尸体状态（清剩余/关窗/清定时器/恢复
	// 胶囊碰撞与移动）。已由 ResetKillTrackingForPool 与健康
	// 重置（ApplyDifficultyHealthScaling 回满路）内部调用，
	// 刷怪方无需另调；公开供未来新刷怪路径兜底直调。
	UFUNCTION(BlueprintCallable, Category="Combat|CorpseLoot") void ResetCorpseLootForNewLife();


private:
	// 未缩放的最大生命基准（种类/Boss 数据表值，或首次捕获的
	// 构造/BP 默认值）；<=0 表示尚未捕获。见上方注入注释。
	float BaseMaxHealth = 0.f;
	// 按 BaseMaxHealth × 当前难度倍率 × 精英倍率绝对赋值
	// MaxHealth；bRestoreFullHealth=true 回满（新一条命，顺带
	// 消费/清理精英决定，见 SetEliteForNewLife 契约），false
	// 保当前血量比例（BeginPlay 预置怪，恒非精英）。无生存
	// 组件时无操作。
	void ApplyDifficultyHealthScaling(bool bRestoreFullHealth);
	// 精英表现挂/卸（体型/染色/发光眼/掉落）：以
	// BaseActorScale/BaseLootTable 快照为基准绝对赋值，重复
	// 调用不叠乘；ClearElitePresentation 恢复快照原值。
	// bBaseIsFresh=true 表示当前体型/掉落表就是非精英基准
	// （刚从非精英转入、或种类刚灌入新基准），先重拍快照；
	// 已是精英时传 false，防把精英体型/加成掉落拍成基准
	void ApplyElitePresentation(bool bBaseIsFresh);
	void ClearElitePresentation();
	void EnsureEliteEyeComponents();
	// 本条命是否已有刷怪方做过精英决定（防池残留，见契约）
	bool bEliteDecisionPending = false;
	// 非精英基准体型/掉落表快照（精英表现的还原锚点；
	// 种类灌入时刷新，见 ReapplyEliteAfterSpeciesData）
	FVector BaseActorScale = FVector::OneVector;
	bool bBaseActorScaleCaptured = false;
	TArray<FLDLootEntry> BaseLootTable;
	bool bBaseLootTableCaptured = false;
	// 染色前各材质槽原材质（卸精英时逐槽恢复；MID 本身由
	// 网格组件槽位引用，不另存）
	UPROPERTY() TArray<UMaterialInterface*> EliteOriginalMaterials;
	bool bEliteTintApplied = false;
	// 发光眼（懒创建一次、池复用只切显隐；无碰撞无阴影，
	// 均衡档零新增光源——自发光色块靠 HDR 颜色+后期 Bloom）
	UPROPERTY() UStaticMeshComponent* EliteEyeLeft = nullptr;
	UPROPERTY() UStaticMeshComponent* EliteEyeRight = nullptr;
	float LastAttackTime = -100.f;
	// 参与击杀的玩家（弱引用：玩家 Pawn 销毁/换 Pawn 后自动失效不误报）
	TWeakObjectPtr<ALDPlayerCharacter> ParticipatingPlayer;
	float LastPlayerDamageTime = -100000.f;
	bool bKillReported = false;
	bool bDeathBound = false;
	// 玩家参与窗口（秒）：最后一次玩家伤害后这么久内死亡才计。
	// 太长会把「打一枪跑开、半天后 NPC 清掉」也算玩家的；骨架值待真机调。
	static constexpr float ParticipationWindowSeconds = 30.f;

	UFUNCTION() void HandleSurvivalDeath();
	// 尸体搜刮内部：死亡开窗掷骰（一条命只掷一次）、窗口
	// 超时清理、按种类默认表（Boss 独立表；精英在表上加成：
	// 概率 +20 个百分点封顶 100%、数量向上取整 ×1.5，与精英
	// 地面掉落加成同口径但不另加保底条目——地面掉落已有两条）
	void BeginCorpseLootWindow();
	void ExpireCorpseLootWindow();
	void CloseCorpseLootWindow(bool bExpired);
	TArray<FLDItemAmount> RollCorpseLoot() const;
	TArray<FLDItemAmount> RemainingCorpseLoot;
	bool bCorpseLootRolledForLife = false;
	bool bCorpseLootWindowOpen = false;
	bool bCorpseLootTaken = false;   // 已全部拿走（不可重复搜刮）
	bool bCorpseLootExpired = false; // 窗口超时（提示文案区分）
	double CorpseLootWindowEndTime = 0.0;
	FTimerHandle CorpseLootTimer;
	// 任务 Kill 目标用的类型名：Boss 固定 "Boss"，其余读种类组件，
	// 无种类组件按普通感染者 "Common"（与 ELDInfectedSpecies 枚举名一致，
	// 任务表 TargetId 填枚举名即可按种过滤，填空则任意感染者都计）。
	FName GetQuestTypeName() const;
};

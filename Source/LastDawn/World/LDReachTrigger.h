#pragma once
#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "LDReachTrigger.generated.h"

class UBoxComponent;
class UPrimitiveComponent;
class ALDPlayerCharacter;
class ULDQuestComponent;

// 玩家本次进入区域、已向任务系统上报到达（LocationTag 为本触发器配置值）。
// 蓝图/HUD 可据此做区域名提示；同一玩家同一次停留只广播一次（见
// bRepeatable），提示节流仍由提示方负责。
DECLARE_DYNAMIC_MULTICAST_DELEGATE_OneParam(FLDOnReachTriggerReached,
	FName, LocationTag);

// 区域到达触发器（任务系统 Reach 目标的关卡侧调用方）：
// 此前 ULDQuestComponent::NotifyReached(FName) 无任何调用方，默认任务表里
// 全部 Reach 目标（主线穿灰杉林/抵河滩/进工业区/深入医院/夺车站/抵尘幕
// 之心，及 NPC 委托的去某区/回营地）永远推进不了；本 Actor 补上调用方。
// 摆法：八大区域各放一个（Story.md §2），LocationTag 填与任务 Reach
// 目标 TargetId 同名的区域 Id（ZONE_CAMP/RUIN/FOREST/RIVER/FACTORY/
// HOSPITAL/STATION/CORE）；create_main_level.py 已幂等摆放 8 个，位置与
// 七区据点中心/营地篝火对齐、盒半长与据点 Bounds 同为 1500/1500/500，
// 即「走进据点盒 = 抵达该区」。正式分区子关卡时随各区场景迁移，
// LocationTag/label/tag 口径不变。
//
// 重置语义（按 Reach 任务语义定，不是「一辈子只报一次」）：同一区域被
// 多个任务在不同时点复用（如 ZONE_CAMP 是沈伯/阿棠/林晚/小满多环委托的
// 回营目标，ZONE_FOREST/RIVER 等也被主线与委托先后用），且任务目标是
// 顺序推进的（ULDQuestComponent::AdvanceObjectives 只看第一个未完成
// 目标）——玩家提前探索进区时上报会被任务系统无害忽略（当前目标不是
// 该区 Reach 时不推进、不广播），若触发器只报一次就锁死，之后接了该区
// Reach 任务再进区也永远完不成。故默认 bRepeatable=false 的口径是
// 「同一次停留只报一次，离开区域后重置（EndOverlap 重新武装），下次
// 进入再报」；防的是区内多组件 overlap/边界抖动重复刷 OnQuestUpdated
// 与存档脏标记，不是防玩家正常往返。已完成目标重复上报本身幂等
// （进度封顶、已完成任务不参与），重置不会刷进度。
//
// 区内接任务/区内目标轮到 Reach：玩家已在区内时不会有新的
// BeginOverlap（如在营地 NPC 处接 Reach ZONE_CAMP 的委托、或在区内
// 完成前置目标后轮到 Reach 本区）。本 Actor 在玩家首次进区（或
// BeginPlay 时已在区内）后监听其 ULDQuestComponent::OnQuestUpdated，
// 任务状态变化时若玩家仍在区内就复查上报一次（不广播 OnReached，
// 那不是一次新抵达）；蓝图/HUD 也可手动调 TryReportReached 复查。
// 复查带重入保护：NotifyReached 引发的任务更新广播不会递归再报，
// 故「上报完成 A 任务 -> 自动接取 B 任务且 B 首目标也是 Reach 本区」
// 的连锁不会在同一次上报里自动完成 B，需下一次任务更新、手动复查
// 或离区重进（当前默认表无同区连续 Reach 连锁，此为已知口径）。
//
// 手机架构：无 Tick（overlap + 任务更新事件驱动）；不创建控件、不切
// 输入模式；只认主角 ALDPlayerCharacter，感染者/NPC 进区不触发；
// 上报后不关碰撞（与章节触发器不同：本区还要迎接后续任务的再次
// 进入，关了就软锁），常驻成本只有一个 QueryOnly 盒的 overlap 事件。
// ⚠️ 未编译验证（本机无 UE 环境）。
UCLASS(Blueprintable)
class LASTDAWN_API ALDReachTrigger : public AActor
{
	GENERATED_BODY()
public:
	ALDReachTrigger();
	virtual void BeginPlay() override;
	virtual void EndPlay(const EEndPlayReason::Type EndPlayReason) override;
	virtual void OnConstruction(const FTransform& Transform) override;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Reach")
	UBoxComponent* TriggerBox;

	// 触发盒半尺寸（cm）；编辑器里改完经 OnConstruction 同步到碰撞盒。
	// 默认与 ALDZoneStronghold Bounds 同值（1500/1500/500 = 30m×30m），
	// 关卡脚本摆放时显式写同一数值校正漂移。
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Reach")
	FVector BoxExtent = FVector(1500.f, 1500.f, 500.f);

	// 到达标记：须与任务 Reach 目标 TargetId 同名（八大区域填 ZONE_
	// 区域 Id，见类注释）。为空（NAME_None）时不上报并在 BeginPlay
	// 打警告——空标记若上报会误配 TargetId 为空的目标（任务系统把
	// 空 TargetId 当通配），宁可不报也不能误推进。
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Reach")
	FName LocationTag = NAME_None;

	// false（默认）：同一次停留只报一次，离开后重置、下次进入再报
	// （理由见类注释，八区触发器保持 false，校验脚本对此 FAIL 漂移）。
	// true：同一次停留内每次 BeginOverlap 事件都上报（多碰撞组件
	// 先后进盒各算一次），只留给将来「Reach 计数 >1 的子地点打卡」
	// 类设计；当前默认表 Reach 计数全为 1，设 true 只会多刷任务
	// 更新广播与存档脏标记，不要给八区触发器开。
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Reach")
	bool bRepeatable = false;

	// 本次进入已上报广播；蓝图在此接区域名提示/音效，C++ 不预设。
	// 区内任务更新引发的复查上报不广播此委托（非新抵达，见类注释）。
	UPROPERTY(BlueprintAssignable, Category = "Reach")
	FLDOnReachTriggerReached OnReached;

	// 手动复查（区内接任务后由蓝图/HUD 调，或开发测试用）：玩家须
	// 仍在本触发盒内才上报（不在区内返回 false，不隔空推进任务）；
	// 绕过「同一次停留只报一次」的去重，但不广播 OnReached。
	// 返回是否已向任务系统上报（不代表有任务因此推进：当前目标
	// 不是本区 Reach 时任务系统无害忽略）。
	UFUNCTION(BlueprintCallable, Category = "Reach")
	bool TryReportReached(AActor* PlayerActor);

	// 清空已上报/区内记录（读档重试/开发测试用）：只重置本触发器，
	// 不清任务进度；玩家仍在区内时下一次任务更新或手动复查仍会上报。
	UFUNCTION(BlueprintCallable, Category = "Reach")
	void ResetTrigger();

private:
	UFUNCTION()
	void HandleTriggerBeginOverlap(UPrimitiveComponent* OverlappedComponent,
		AActor* OtherActor, UPrimitiveComponent* OtherComp,
		int32 OtherBodyIndex, bool bFromSweep, const FHitResult& SweepResult);
	UFUNCTION()
	void HandleTriggerEndOverlap(UPrimitiveComponent* OverlappedComponent,
		AActor* OtherActor, UPrimitiveComponent* OtherComp,
		int32 OtherBodyIndex);
	// 任务状态变化复查：玩家仍在区内时补报（区内接任务/目标轮到
	// Reach 本区，见类注释）。QuestId 不参与判定，任一任务更新都复查。
	UFUNCTION()
	void HandleQuestUpdated(FName QuestId);

	// 上报统一入口（进区/BeginPlay 已在区内/手动复查/任务更新复查共用）：
	// bForce 绕过去重（手动与任务更新复查用），bBroadcastArrival 决定
	// 是否广播 OnReached（只有真实进入才广播）。
	bool ReportReached(ALDPlayerCharacter* Player, bool bForce,
		bool bBroadcastArrival);
	// 监听玩家任务更新（首次进区时绑定；换玩家组件时先解绑旧的）。
	void BindQuestUpdates(ULDQuestComponent* Quest);
	void UnbindQuestUpdates();

	// 当前在区内的玩家（弱引用，单机通常至多 1 个）；任务更新复查
	// 靠它判断「仍在区内」，EndOverlap 移除即重新武装（见类注释）。
	TSet<TWeakObjectPtr<AActor>> InsidePlayers;
	// 本次停留已上报过的玩家（去重用）；离开区域时与 InsidePlayers
	// 一起移除，下次进入重新上报。
	TSet<TWeakObjectPtr<AActor>> ReportedPlayers;
	// 已监听任务更新的组件（弱引用，EndPlay/换绑时解绑防悬空回调）
	TWeakObjectPtr<ULDQuestComponent> BoundQuest;
	// 上报重入保护：NotifyReached 引发的 OnQuestUpdated 回调直接返回，
	// 防递归上报（连锁口径见类注释）。
	bool bReporting = false;
};

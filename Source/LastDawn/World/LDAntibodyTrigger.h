#pragma once
#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "Systems/LDStoryComponent.h"
#include "LDAntibodyTrigger.generated.h"

class USphereComponent;
class UPrimitiveComponent;
class ULDAntibodyChoiceWidget;

// 抗体抉择落定（Choice 为带走样本/销毁原株，编码见 ELDAntibodyChoice）。
// 面板选完时广播；进区时发现已选过（读档回来）也会补广播一次，
// 之后不再重复。蓝图在此接冷库后续演出/开门等，C++ 不预设。
DECLARE_DYNAMIC_MULTICAST_DELEGATE_OneParam(FLDOnAntibodyTriggerResolved,
	ELDAntibodyChoice, Choice);

// CH4 冷库抗体抉择触发点（Story.md §3.1 CH4「静默病房」/ §3.2
// antibody_sample「带走样本 vs 销毁孢子原株，二选一」/ §2 静默医院
// 地下冷库）：把抉择面板 ULDAntibodyChoiceWidget 与剧情组件串起来的
// 触发 Actor，摆法与流程对齐 ALDFinaleTrigger。摆法：关卡里放到
// 静默医院地下冷库样本柜前，玩家走进球形范围触发。
//
// 流程：玩家进入 -> 创建并显示抉择面板（Bind 玩家 Story 组件）->
// 玩家二选一（面板内部调 SetAntibodyChoice 写 antibody_choice 并联动
// antibody_sample，广播 OnChoiceMade）-> 本 Actor 监听到后调
// TryAdvanceChapter 做章节推进检查（CH4 主线 MAIN_CH4_01 已完成才
// 推到 CH5，条件判定在剧情组件内，本 Actor 不另判）-> 隐藏并移除
// 面板 -> 广播 OnAntibodyResolved 供蓝图接后续流程。
//
// 防重复：面板打开期间不重弹；已做抉择（GetAntibodyChoice() != None，
// 含读档回来）不再弹面板，只静默做一次章节推进检查（抉择时主线未
// 完成、之后补完再回冷库，仍能在这里推进），OnAntibodyResolved 只
// 补广播一次。抉择不可逆口径在 ULDStoryComponent::SetAntibodyChoice，
// 本 Actor 不清计数器（重置走 ResetAntibodyChoice + ResetTrigger）。
//
// 手机架构：无 Tick（overlap 事件驱动）；控件只在触发时创建，抉择后
// 移除，不常驻内存；不切输入模式，与 ALDFinaleTrigger/触屏 HUD 惯例
// 一致（面板按钮走触摸，摇杆/战斗按钮仍在下层）。
// ⚠️ 未编译验证（本机无 UE 环境）。
UCLASS(Blueprintable)
class LASTDAWN_API ALDAntibodyTrigger : public AActor
{
	GENERATED_BODY()
public:
	ALDAntibodyTrigger();
	virtual void BeginPlay() override;
	virtual void EndPlay(const EEndPlayReason::Type EndPlayReason) override;
	virtual void OnConstruction(const FTransform& Transform) override;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Antibody")
	USphereComponent* TriggerSphere;

	// 触发半径（cm）；编辑器里改完经 OnConstruction 同步到碰撞球
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Antibody",
		meta = (ClampMin = "50.0"))
	float TriggerRadius = 300.f;

	// 可选的抉择面板蓝图（WBP 子类，父类 ULDAntibodyChoiceWidget）；
	// 未设置时用 C++ 类 ULDAntibodyChoiceWidget 自带兜底布局，与
	// ALDFinaleTrigger 创建终局面板的惯例一致，无蓝图也能出面板。
	UPROPERTY(EditAnywhere, Category = "Antibody")
	TSubclassOf<ULDAntibodyChoiceWidget> AntibodyChoiceWidgetClass;

	// 章节门槛：CurrentChapter < 此值不触发。默认 0 = 不设门槛，以关卡
	// 摆放位置（冷库在 CH4 解锁的静默医院内）为门槛，与
	// ALDFinaleTrigger::RequiredChapter 同口径：章节触发器
	// （ALDChapterTrigger）尚未在关卡里摆好验证前，默认设 4 有章节
	// 推不到 CH4、面板永远不弹的软锁风险；关卡线摆好 CH2~CH4 推进
	// 点并验证后，可在摆放实例上设为 4。
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Antibody",
		meta = (ClampMin = "0", ClampMax = "6"))
	int32 RequiredChapter = 0;

	// 抉择落定广播（只广播一次，见头文件说明）；蓝图接冷库后续流程。
	UPROPERTY(BlueprintAssignable, Category = "Antibody")
	FLDOnAntibodyTriggerResolved OnAntibodyResolved;

	UFUNCTION(BlueprintPure, Category = "Antibody")
	bool IsChoiceResolved() const { return bChoiceResolvedBroadcast; }

	// 手动触发/复查（蓝图或开发测试用）：与进区同一路径。
	UFUNCTION(BlueprintCallable, Category = "Antibody")
	void TryTriggerAntibody(AActor* PlayerActor);

	// 允许再次触发（读档回 CH4 前重试、开发测试用）：只重置本触发器
	// 并恢复碰撞，不清剧情计数器——已做抉择仍在 ULDStoryComponent 里，
	// 进区不会重弹面板，如需重选游戏侧另调 ResetAntibodyChoice。
	UFUNCTION(BlueprintCallable, Category = "Antibody")
	void ResetTrigger();

private:
	UFUNCTION()
	void HandleTriggerBeginOverlap(UPrimitiveComponent* OverlappedComponent,
		AActor* OtherActor, UPrimitiveComponent* OtherComp,
		int32 OtherBodyIndex, bool bFromSweep, const FHitResult& SweepResult);
	UFUNCTION()
	void HandleChoiceMade(ELDAntibodyChoice Choice);

	void CloseChoicePanel();
	// 抉择已落定时的收尾：章节推进检查 + 只广播一次 OnAntibodyResolved
	void OnChoiceSettled(ULDStoryComponent* Story, ELDAntibodyChoice Choice);

	// 触发时才创建的抉择面板；抉择后移除并置空，不常驻
	UPROPERTY(Transient)
	TObjectPtr<ULDAntibodyChoiceWidget> ChoiceWidget;
	// 面板打开期间绑定的剧情组件（推进检查用；面板移除后置空）
	UPROPERTY(Transient)
	TObjectPtr<ULDStoryComponent> BoundStory;

	bool bChoicePanelOpen = false;
	bool bChoiceResolvedBroadcast = false;
};

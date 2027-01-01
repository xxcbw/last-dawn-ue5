#pragma once
#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "Systems/LDStoryComponent.h"
#include "LDFinaleTrigger.generated.h"

class USphereComponent;
class UPrimitiveComponent;
class ULDEndingChoiceWidget;

DECLARE_DYNAMIC_MULTICAST_DELEGATE_TwoParams(FLDOnFinaleEndingResolved,
	FName, EndingId, ELDMotherChoice, Choice);

// CH6 终局触发点（Story.md §3.1 CH6「最后曙光」/ §3.3 三结局）：
// 把终局抉择面板 ULDEndingChoiceWidget 与剧情判定
// ULDStoryComponent::ResolveFinaleEnding 串起来的唯一触发 Actor。
// 摆法：关卡里放到观测站深处母体处（ZONE_CORE），玩家走进球形范围触发。
//
// 流程：玩家进入 -> 创建并显示抉择面板（Bind 玩家 Story 组件）->
// 玩家三选一（面板内部写 mother_choice 并广播 OnChoiceMade）->
// 本 Actor 监听到后调 ResolveFinaleEnding(bCampfireFell) 权威判定 ->
// 立即自动存档落盘结局标记 -> 同一面板切结局结算页（标题+收束文案，
// 点「继续」移除控件）-> 广播 OnFinaleEndingResolved(EndingId, Choice)
// 供蓝图接更完整的结局演出（过场/字幕/回标题等，可选）。
//
// 防重复：面板打开期间不重弹；已达成任一结局（读档回来也一样，
// GetAchievedEndings 非空）不再弹；判定完成后关碰撞不再触发。
// 若进触发区时 mother_choice 已选但结局未达成（如选完即崩溃/读到
// 中间档），抉择不可逆，不再弹面板，直接按已选抉择判定并广播。
//
// 篝火陷落：bCampfireFell 默认 false。篝火血量系统尚不存在，本 Actor
// 不编造它，只留属性 + SetCampfireFell 接口，将来终局防守战的篝火
// 血量归零时由那条线调 SetCampfireFell(true)（面板打开期间调也行，
// 判定读的是选择落定那一刻的值）。
//
// 手机架构：无 Tick（overlap 事件驱动）；控件只在触发时创建，
// 判定后移除，不常驻内存；不切输入模式，与现有触屏 HUD/设置面板
// 惯例一致（面板按钮走触摸，摇杆/战斗按钮仍在下层）。
// ⚠️ 未编译验证（本机无 UE 环境）。
UCLASS(Blueprintable)
class LASTDAWN_API ALDFinaleTrigger : public AActor
{
	GENERATED_BODY()
public:
	ALDFinaleTrigger();
	virtual void BeginPlay() override;
	virtual void EndPlay(const EEndPlayReason::Type EndPlayReason) override;
	virtual void OnConstruction(const FTransform& Transform) override;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Finale")
	USphereComponent* TriggerSphere;

	// 触发半径（cm）；编辑器里改完经 OnConstruction 同步到碰撞球
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Finale",
		meta = (ClampMin = "50.0"))
	float TriggerRadius = 300.f;

	// 可选的抉择面板蓝图（WBP 子类，父类 ULDEndingChoiceWidget）；
	// 未设置时用 C++ 类 ULDEndingChoiceWidget 自带兜底布局，与
	// ALDHUD 创建触屏 HUD 的惯例一致，无蓝图也能出面板。
	UPROPERTY(EditAnywhere, Category = "Finale")
	TSubclassOf<ULDEndingChoiceWidget> EndingChoiceWidgetClass;

	// 章节门槛：CurrentChapter < 此值不触发。默认 0 = 不设门槛，以关卡
	// 摆放位置为门槛（章节推进 TryAdvanceChapter 目前尚无调用方接线，
	// 默认设 6 会让触发点永远不响）；正式关卡章节线接通后可设为 6。
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Finale",
		meta = (ClampMin = "0", ClampMax = "6"))
	int32 RequiredChapter = 0;

	// 终局防守战失败（篝火血量归零）时置 true；默认 false。
	// 将来篝火系统接线时调 SetCampfireFell，不要直接改判定逻辑。
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Finale")
	bool bCampfireFell = false;

	// 结局判定完成广播：EndingId 为 ENDING_A/B/C，Choice 为玩家抉择。
	// 蓝图在此接结局演出；C++ 侧判定后不再做任何演出预设。
	UPROPERTY(BlueprintAssignable, Category = "Finale")
	FLDOnFinaleEndingResolved OnFinaleEndingResolved;

	UFUNCTION(BlueprintCallable, Category = "Finale")
	void SetCampfireFell(bool bFell) { bCampfireFell = bFell; }
	UFUNCTION(BlueprintPure, Category = "Finale")
	bool IsCampfireFell() const { return bCampfireFell; }
	UFUNCTION(BlueprintPure, Category = "Finale")
	bool IsFinaleResolved() const { return bFinaleResolved; }

	// 允许再次触发（读档回 CH6 前重试、开发测试用）：只重置本触发器
	// 并恢复碰撞，不清剧情计数器——已达成结局/已选抉择仍在
	// ULDStoryComponent 里，防重复判定照常生效，如需清零游戏侧自行处理。
	UFUNCTION(BlueprintCallable, Category = "Finale")
	void ResetTrigger();

private:
	UFUNCTION()
	void HandleTriggerBeginOverlap(UPrimitiveComponent* OverlappedComponent,
		AActor* OtherActor, UPrimitiveComponent* OtherComp,
		int32 OtherBodyIndex, bool bFromSweep, const FHitResult& SweepResult);
	UFUNCTION()
	void HandleChoiceMade(ELDMotherChoice Choice);
	UFUNCTION()
	void HandleEndingResultConfirmed();

	// 玩家进入后的统一入口（overlap 与 BeginPlay 时已在区内共用）
	void TryTriggerFinale(AActor* PlayerActor);
	// 判定 + 立即存档 + 结算页 + 广播；PlayerActor 供无现成面板时
	// （读档直接判定路径）创建结算控件，可为 nullptr。返回是否达成结局
	bool ResolveAndBroadcast(ULDStoryComponent* Story, ELDMotherChoice Choice,
		AActor* PlayerActor);
	void CloseChoicePanel();

	// 触发时才创建的抉择面板；判定后移除并置空，不常驻
	UPROPERTY(Transient)
	TObjectPtr<ULDEndingChoiceWidget> ChoiceWidget;
	// 面板打开期间绑定的剧情组件（判定用；面板移除后置空）
	UPROPERTY(Transient)
	TObjectPtr<ULDStoryComponent> BoundStory;

	bool bChoicePanelOpen = false;
	bool bFinaleResolved = false;
};

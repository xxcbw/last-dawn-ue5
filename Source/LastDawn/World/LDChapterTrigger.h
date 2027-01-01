#pragma once
#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "LDChapterTrigger.generated.h"

class UBoxComponent;
class UPrimitiveComponent;

// 章节推进成功（FromChapter -> ToChapter，可能连推多章，见 TargetChapter）
DECLARE_DYNAMIC_MULTICAST_DELEGATE_TwoParams(FLDOnChapterTriggerAdvanced,
	int32, FromChapter, int32, ToChapter);
// 进区检查未推进（条件未满足；CurrentChapter 为当前章，TargetChapter 为
// 本触发器配置值，0 = 推一章）。蓝图/HUD 可据此给「前置未完成」提示，
// 提示文案用 PrerequisiteDescription，节流由提示方负责（每次进区都广播）。
DECLARE_DYNAMIC_MULTICAST_DELEGATE_TwoParams(FLDOnChapterTriggerCheckFailed,
	int32, CurrentChapter, int32, TargetChapter);

// 通用章节推进触发器（Story.md §3.1 六章主线 / §3.2 变量 chapter）：
// 此前 ULDStoryComponent::TryAdvanceChapter 无任何调用方，章节永远停在
// CH1；本 Actor 是它的关卡侧调用方。摆法：每章末尾关键点放一个（如
// CH1 第一夜守围墙后回营地篝火旁、CH2 净水站修复点旁），TargetChapter
// 填要推进到的章号。区域解锁/流式加载不在本 Actor 内，监听
// ULDStoryComponent::OnChapterChanged 的关卡线负责。
//
// 条件判定不在触发器里重复实现：TryAdvanceChapter 内部已判——本章
// MainQuestIds 全完成（CH1: MAIN_CH1_01/02，CH2~CH6 各 MAIN_CHx_01，
// 见 LDStoryComponent 默认表 / LDQuestComponent 默认表）且本章
// RequiredCounters 达标；推进时写计数器 chapter、广播 OnChapterChanged、
// AutoAcceptMainQuests 解锁新章主线。本触发器只负责进区调用 + 反馈广播。
// TODO(Story.md 未定稿)：§3.1 只给六章大纲与章末钩子、§3.2 变量表是
// 结局判定口径，均未给「进下一章的计数器门槛」数值，故默认表
// RequiredCounters 为空；将来定稿后填 ChapterTable/默认表即可，
// 不要在本触发器里硬编码剧情条件。
//
// 防重复：已达到/超过 TargetChapter 再进区直接返回、不广播（读档回来
// 一样）；固定目标达成后关碰撞，不再产生 overlap。条件未满足不锁死，
// 补完主线后再进区仍可推进。区内完成最后一个主线目标时不会有新的
// BeginOverlap，需离区重进，或蓝图调 TryCheckAdvance 手动复查。
//
// 手机架构：无 Tick（overlap 事件驱动）；不创建控件、不切输入模式；
// 只认主角 ALDPlayerCharacter，感染者/NPC 进区不触发。
// ⚠️ 未编译验证（本机无 UE 环境）。
UCLASS(Blueprintable)
class LASTDAWN_API ALDChapterTrigger : public AActor
{
	GENERATED_BODY()
public:
	ALDChapterTrigger();
	virtual void BeginPlay() override;
	virtual void OnConstruction(const FTransform& Transform) override;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Chapter")
	UBoxComponent* TriggerBox;

	// 触发盒半尺寸（cm）；编辑器里改完经 OnConstruction 同步到碰撞盒
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Chapter")
	FVector BoxExtent = FVector(300.f, 300.f, 200.f);

	// 目标章节：2~6 = 推进到该章为止（当前章落后多章时逐章连推补齐，
	// 每章仍须各自满足 TryAdvanceChapter 的主线完成判定，不跳章）；
	// 0 = 只尝试推一章（通用点位）；1 无效（开局即 CH1，无可推进）。
	// 例：CH1->CH2 的点位填 2，CH5->CH6 的点位填 6。
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Chapter",
		meta = (ClampMin = "0", ClampMax = "6"))
	int32 TargetChapter = 0;

	// 前置条件说明（仅展示用，不参与判定）：给关卡摆放者/HUD 提示看，
	// 如「完成第一夜守围墙（MAIN_CH1_02）后回营地」。判定口径以
	// TryAdvanceChapter 为准，改文案不改条件。
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Chapter")
	FText PrerequisiteDescription;

	// 推进成功广播；蓝图在此接区域解锁提示/过场等演出，C++ 不预设。
	UPROPERTY(BlueprintAssignable, Category = "Chapter")
	FLDOnChapterTriggerAdvanced OnChapterAdvanced;
	// 进区检查未推进广播（条件未满足时）；不需要提示可不绑。
	UPROPERTY(BlueprintAssignable, Category = "Chapter")
	FLDOnChapterTriggerCheckFailed OnAdvanceCheckFailed;

	// 手动复查（区内补完主线后由蓝图/HUD 调，或开发测试用）：
	// 与进区同一路径，返回是否推进。
	UFUNCTION(BlueprintCallable, Category = "Chapter")
	bool TryCheckAdvance(AActor* PlayerActor);

	// 恢复碰撞（读档回本章前重试/开发测试用）：只重置本触发器，
	// 不清剧情进度——已达目标章时进区仍按已达成处理、不重弹。
	UFUNCTION(BlueprintCallable, Category = "Chapter")
	void ResetTrigger();

private:
	UFUNCTION()
	void HandleTriggerBeginOverlap(UPrimitiveComponent* OverlappedComponent,
		AActor* OtherActor, UPrimitiveComponent* OtherComp,
		int32 OtherBodyIndex, bool bFromSweep, const FHitResult& SweepResult);
};

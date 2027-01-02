#pragma once
#include "CoreMinimal.h"
#include "AIController.h"
#include "LDInfectedAIController.generated.h"

UENUM(BlueprintType)
enum class ELDInfectedState : uint8 { Patrol, Chase, Attack };

// 感染者 AI：巡逻 -> 发现玩家追击 -> 近身攻击。夜晚感知距离更远（夜袭）。
// 发现距离 = 昼/夜视距 x Clamp(潜行倍率 x 光源倍率, 下限, 上限)
// （潜行 ULDStealthComponent 按蹲伏/静止/疾跑分档减免，站立
// 步行恒 1.0；光源 ULDLightAttractionComponent 按夜间手电/
// 篝火加成，白天/无光恒 1.0；玩家未挂对应组件时倍率 1.0，
// 叠加口径与数值表见 Systems/LDLightAttractionComponent.h）。
// 已在追击时脱战距离再乘
// ChaseRetentionMultiplier 滞回，蹲下不让贴脸追击者当场
// 失忆。攻击距离不吃倍率。感知仍是纯距离球、无视线判定
// （与原模型一致，见 Docs/StealthSystem.md 边界）。
UCLASS()
class LASTDAWN_API ALDInfectedAIController : public AAIController
{
	GENERATED_BODY()
public:
	ALDInfectedAIController();
	virtual void Tick(float DeltaSeconds) override;
	UPROPERTY(EditAnywhere, Category="AI") float SightRangeDay = 2200.f;
	UPROPERTY(EditAnywhere, Category="AI") float SightRangeNight = 3200.f;
	UPROPERTY(EditAnywhere, Category="AI") float PatrolRadius = 1200.f;
	// 追击脱战滞回：Chase/Attack 态下有效视距再乘此倍率，
	// 玩家蹲下/拉开到滞回距离外才脱战回巡逻（防边界反复
	// 进出追击，也防蹲伏一键甩掉贴脸感染者）。
	UPROPERTY(EditAnywhere, Category="AI", meta=(ClampMin="1.0", ClampMax="2.0"))
	float ChaseRetentionMultiplier = 1.2f;
	// 潜行x光源连乘钳制上下限：下限防将来更强潜行把视距
	// 压穿底（当前最低组合 0.35 够不到），上限防疾跑+手电+
	// 篝火把夜视距放大到失控（1.35x1.75=2.36 钳到 1.90）。
	// 追击滞回在此钳制之后再乘，不受上限约束。
	UPROPERTY(EditAnywhere, Category="AI", meta=(ClampMin="0.05", ClampMax="1.0"))
	float MinCombinedPerceptionMultiplier = 0.25f;
	UPROPERTY(EditAnywhere, Category="AI", meta=(ClampMin="1.0", ClampMax="3.0"))
	float MaxCombinedPerceptionMultiplier = 1.90f;
	UPROPERTY(BlueprintReadOnly, Category="AI") ELDInfectedState State = ELDInfectedState::Patrol;
	UPROPERTY(EditAnywhere, Category="AI") bool bIsNight = false; // 由昼夜系统写入
	// 对象池复用时调用：清掉上一世的家位置/巡逻计时/状态，否则会往旧地点巡逻
	void ResetForPoolReuse(const FVector& NewHome);
	// 噪音吸引（v17 发电机）：巡逻态被引向噪音点 DurationSeconds；
	// 追击/攻击玩家优先于噪音（Tick 内判定），不传送仇恨。
	UFUNCTION(BlueprintCallable, Category="AI")
	void AttractToLocation(const FVector& Location, float DurationSeconds);
	UFUNCTION(BlueprintPure, Category="AI") bool IsAttracted() const;
private:
	FVector HomeLocation;
	float NextPatrolTime = 0.f;
	FVector AttractionLocation = FVector::ZeroVector;
	// 追击寻路节流：上次 MoveToActor 的目标点/时刻。目标移动
	// >2m 或间隔 >=0.6s 才重发，避免 20 只怪 0.2s 一拍全量寻路。
	FVector LastChaseDestination = FVector::ZeroVector;
	float LastChaseMoveTime = -10.f;
	float AttractionEndTime = -1.f;
	void PickPatrolPoint();
};

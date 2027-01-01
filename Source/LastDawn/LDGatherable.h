#pragma once
#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "TimerManager.h"
#include "LDGatherable.generated.h"

class ALDPlayerCharacter;

// 可采集节点：树/石头/废铁堆/草药等。采完隐藏，冷却后重生；
// 另有黎明再生（ForceRespawnAtDawn，昼夜系统黎明边沿全图调用）：
// 已采空的节点不等冷却、黎明直接恢复，保证每天出门有资源可采。
UCLASS()
class LASTDAWN_API ALDGatherable : public AActor
{
	GENERATED_BODY()
public:
	ALDGatherable();
	UPROPERTY(EditAnywhere, Category="Gather") FName ResourceName = TEXT("Wood");
	UPROPERTY(EditAnywhere, Category="Gather") int32 AmountPerHarvest = 3;
	UPROPERTY(EditAnywhere, Category="Gather") int32 HarvestCount = 3;
	UPROPERTY(EditAnywhere, Category="Gather") float RespawnSeconds = 300.f;
	// 桑叶附带掉落（Docs/MulberryLeaf.md）：仅 ResourceName
	// 为 Herb/Fiber 的植物节点（野桑混生灌木）每次采集按
	// 概率附带桑叶，蚕架优先饲料来源；其余节点不掷骰。
	// 入包走 AddResource 同主产出口径：满包进溢出暂存
	// PendingOverflow 随存档不丢，不吞。概率设 0 关闭。
	UPROPERTY(EditAnywhere, Category="Gather") FName MulberryLeafItemId = TEXT("MulberryLeaf");
	UPROPERTY(EditAnywhere, Category="Gather", meta=(ClampMin="0.0", ClampMax="1.0")) float MulberryLeafBonusChance01 = 0.35f;
	UPROPERTY(EditAnywhere, Category="Gather", meta=(ClampMin="0")) int32 MulberryLeafBonusCount = 1;
	UFUNCTION(BlueprintCallable, Category="Gather") void Harvest(ALDPlayerCharacter* Player);
	// 黎明再生：仅已采空（Remaining<=0、隐藏中）的节点恢复满量并
	// 显示，同时清掉冷却 RespawnTimer 防稍后双重触发（旧计时器若
	// 留着，会在玩家已采了几下后把节点又刷满）。未采空的不动：
	// 不刷满采了一半的节点——生存游戏惯例是节点按整株/整堆刷新，
	// 部分刷新会让「留一刀等黎明」成为最优解、且与冷却重生口径
	// 不一致；采一半的节点照常走自己的剩余量，采空后才进再生池。
	UFUNCTION(BlueprintCallable, Category="Gather") void ForceRespawnAtDawn();
private:
	int32 Remaining = 3;
	FTimerHandle RespawnTimer;
	void Respawn();
};

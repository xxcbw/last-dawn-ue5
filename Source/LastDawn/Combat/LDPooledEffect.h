#pragma once
#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "TimerManager.h"
#include "LDPooledEffect.generated.h"

class ALDObjectPool;

// 池化特效基类：命中火花/血雾/枪口焰/毒液溅射等短命特效统一走对象池，
// 避免战斗中频繁 Spawn/Destroy + GC 尖峰（手机发烫/掉帧主因之一）。
// 说明：工程 Build.cs 未含 Niagara 模块且本目录不改现有文件，故基类只做生命周期管理，
// 具体粒子在蓝图子类里挂 Niagara 组件，覆写 OnEffectActivated 播放；
// 若后续把 "Niagara" 加进 Build.cs，可在此加 UNiagaraComponent 成员（见 README 集成点）。
UCLASS(Blueprintable)
class LASTDAWN_API ALDPooledEffect : public AActor
{
	GENERATED_BODY()
public:
	ALDPooledEffect();

	UPROPERTY(EditAnywhere, Category = "Effect") float LifetimeSeconds = 0.6f;

	// 从池取出后调用：播表现 + 到时自动回池
	UFUNCTION(BlueprintCallable, Category = "Effect") void PlayEffect(ALDObjectPool* InPool);

	// 蓝图覆写：激活/回收时的表现开关（播粒子、播音效等）
	UFUNCTION(BlueprintNativeEvent, Category = "Effect") void OnEffectActivated();
	UFUNCTION(BlueprintNativeEvent, Category = "Effect") void OnEffectDeactivated();

private:
	ALDObjectPool* ObjectPool = nullptr;
	FTimerHandle LifetimeTimer;
	void FinishEffect();
};

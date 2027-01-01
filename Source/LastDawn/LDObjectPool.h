#pragma once
#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "LDObjectPool.generated.h"

// 对象池：感染者/子弹/掉落物复用，避免频繁 Spawn/Destroy 造成手机卡顿与 GC 压力。
UCLASS()
class LASTDAWN_API ALDObjectPool : public AActor
{
	GENERATED_BODY()
public:
	UFUNCTION(BlueprintCallable, Category="Pool") AActor* Acquire(TSubclassOf<AActor> ActorClass, const FTransform& Transform);
	UFUNCTION(BlueprintCallable, Category="Pool") void Release(AActor* Actor);
private:
	// 弱引用存放：池中 Actor 被其它路径 Destroy/GC 后自动失效，
	// Acquire 时跳过失效项另行 Spawn，不把悬空裸指针发出去。
	// 键为 UClass（TSubclassOf），类对象不随关卡 GC，哈希稳定。
	TMap<TSubclassOf<AActor>, TArray<TWeakObjectPtr<AActor>>> FreeList;
};

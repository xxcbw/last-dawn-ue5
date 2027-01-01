#include "LDObjectPool.h"
#include "Engine/World.h"

AActor* ALDObjectPool::Acquire(TSubclassOf<AActor> ActorClass, const FTransform& Transform)
{
	if (!ActorClass || !GetWorld()) return nullptr;
	TArray<TWeakObjectPtr<AActor>>& List = FreeList.FindOrAdd(ActorClass);
	// 从尾部取，顺手丢弃失效项（已被 Destroy/GC 的池化 Actor）
	while (List.Num() > 0)
	{
		AActor* Actor = List.Pop().Get();
		if (!IsValid(Actor))
		{
			continue;
		}
		Actor->SetActorTransform(Transform);
		Actor->SetActorHiddenInGame(false);
		Actor->SetActorEnableCollision(true);
		Actor->SetActorTickEnabled(true);
		return Actor;
	}
	return GetWorld()->SpawnActor<AActor>(ActorClass, Transform);
}

void ALDObjectPool::Release(AActor* Actor)
{
	// IsValid 挡 nullptr 与 PendingKill：已销毁的不入池
	if (!IsValid(Actor)) return;
	Actor->SetActorHiddenInGame(true);
	Actor->SetActorEnableCollision(false);
	Actor->SetActorTickEnabled(false);
	TArray<TWeakObjectPtr<AActor>>& List = FreeList.FindOrAdd(Actor->GetClass());
	// 防重复 Release 把同一 Actor 入池两次、之后被 Acquire 发给两个使用者；
	// 顺带清掉本类失效项，避免 FreeList 只涨不缩。
	for (int32 i = List.Num() - 1; i >= 0; --i)
	{
		if (!List[i].IsValid())
		{
			List.RemoveAt(i);
		}
		else if (List[i].Get() == Actor)
		{
			return;
		}
	}
	List.Add(TWeakObjectPtr<AActor>(Actor));
}

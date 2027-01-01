#include "Combat/LDPooledEffect.h"
#include "LDObjectPool.h"
#include "Engine/World.h"
#include "TimerManager.h"

ALDPooledEffect::ALDPooledEffect()
{
	PrimaryActorTick.bCanEverTick = false; // 生命周期走定时器
	USceneComponent* Root = CreateDefaultSubobject<USceneComponent>(TEXT("Root"));
	RootComponent = Root;
}

void ALDPooledEffect::PlayEffect(ALDObjectPool* InPool)
{
	ObjectPool = InPool;
	OnEffectActivated();
	GetWorldTimerManager().SetTimer(LifetimeTimer, this, &ALDPooledEffect::FinishEffect, FMath::Max(LifetimeSeconds, 0.05f), false);
}

void ALDPooledEffect::FinishEffect()
{
	OnEffectDeactivated();
	if (ObjectPool)
	{
		ObjectPool->Release(this);
	}
	else
	{
		Destroy();
	}
}

void ALDPooledEffect::OnEffectActivated_Implementation() {}
void ALDPooledEffect::OnEffectDeactivated_Implementation() {}

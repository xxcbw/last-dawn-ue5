#include "World/LDZoneStronghold.h"
#include "Components/BoxComponent.h"
#include "Engine/World.h"
#include "Kismet/GameplayStatics.h"
#include "LDInfectedCharacter.h"
#include "LDPlayerCharacter.h"
#include "LDSurvivalComponent.h"
#include "Combat/LDDamageReceiverComponent.h"
#include "Systems/LDSaveSubsystem.h"
#include "Systems/LDStoryComponent.h"
#include "Systems/LDAchievementComponent.h"

DEFINE_LOG_CATEGORY_STATIC(LogLDStronghold, Log, All);

namespace
{
	// 与 LDStoryComponent.cpp ClearableZoneIds 同口径（Story.md §2 七区），
	// 这里只用于摆放填错时早警告；权威白名单仍在 MarkZoneCleared。
	bool IsClearableZoneId(FName ZoneId)
	{
		static const TArray<FName> Zones = {
			TEXT("ZONE_RUIN"), TEXT("ZONE_FOREST"), TEXT("ZONE_RIVER"),
			TEXT("ZONE_FACTORY"), TEXT("ZONE_HOSPITAL"), TEXT("ZONE_STATION"),
			TEXT("ZONE_CORE"),
		};
		return Zones.Contains(ZoneId);
	}
}

ALDZoneStronghold::ALDZoneStronghold()
{
	PrimaryActorTick.bCanEverTick = false; // 事件驱动，不 Tick（手机架构）
	Bounds = CreateDefaultSubobject<UBoxComponent>(TEXT("Bounds"));
	RootComponent = Bounds;
	Bounds->InitBoxExtent(FVector(1500.f, 1500.f, 500.f)); // 默认 30m×30m，关卡里缩放
	Bounds->SetCollisionEnabled(ECollisionEnabled::QueryOnly);
	Bounds->SetCollisionObjectType(ECC_WorldDynamic);
	Bounds->SetCollisionResponseToAllChannels(ECR_Overlap);
	Bounds->SetGenerateOverlapEvents(true);
}

void ALDZoneStronghold::BeginPlay()
{
	Super::BeginPlay();
	if (!IsClearableZoneId(ZoneId))
	{
		UE_LOG(LogLDStronghold, Warning,
			TEXT("据点 %s 的 ZoneId=%s 不是营地外七区之一，清剿不会计数，请在关卡里改对。"),
			*GetName(), *ZoneId.ToString());
	}
	// 异步读档可能晚于 BeginPlay 完成：先查一次，读档完成事件再复查抑制
	if (ULDSaveSubsystem* SaveSub = ULDSaveSubsystem::Get(this))
	{
		SaveSub->OnLoadFinished.AddDynamic(this, &ALDZoneStronghold::HandleLoadFinished);
	}
	CollectInitialInfected();
	if (bAutoSealOnBeginPlay)
	{
		SealStronghold();
	}
	if (!CheckAlreadyCleared())
	{
		ScheduleStoryRetry(); // 玩家 Pawn 尚未生成，低频重试拿 Story
	}
	RecountAndMaybeClear();
}

void ALDZoneStronghold::EndPlay(const EEndPlayReason::Type EndPlayReason)
{
	if (ULDSaveSubsystem* SaveSub = ULDSaveSubsystem::Get(this))
	{
		SaveSub->OnLoadFinished.RemoveDynamic(this, &ALDZoneStronghold::HandleLoadFinished);
	}
	for (const TWeakObjectPtr<AActor>& Weak : Registered)
	{
		if (AActor* Actor = Weak.Get())
		{
			UnbindInfectedEvents(Actor);
		}
	}
	if (UWorld* World = GetWorld())
	{
		World->GetTimerManager().ClearTimer(StoryRetryTimer);
	}
	Super::EndPlay(EndPlayReason);
}

ULDStoryComponent* ALDZoneStronghold::FindStory() const
{
	// 主角身上挂着 Story（LDPlayerCharacter::Story）；兜底按组件类找，
	// 换 Pawn/蓝图子类也不断链
	if (ALDPlayerCharacter* Player = Cast<ALDPlayerCharacter>(
			UGameplayStatics::GetPlayerCharacter(this, 0)))
	{
		if (Player->Story) return Player->Story;
		return Player->FindComponentByClass<ULDStoryComponent>();
	}
	if (APawn* Pawn = UGameplayStatics::GetPlayerPawn(this, 0))
	{
		return Pawn->FindComponentByClass<ULDStoryComponent>();
	}
	return nullptr;
}

bool ALDZoneStronghold::IsActorAlive(AActor* Actor) const
{
	if (!IsValid(Actor)) return false;
	if (ULDSurvivalComponent* Survival = Actor->FindComponentByClass<ULDSurvivalComponent>())
	{
		return Survival->IsAlive();
	}
	if (ULDDamageReceiverComponent* Receiver = Actor->FindComponentByClass<ULDDamageReceiverComponent>())
	{
		return Receiver->IsAlive();
	}
	return true; // 无血量组件的占位怪：存在即存活，销毁走 OnDestroyed
}

void ALDZoneStronghold::CollectInitialInfected()
{
	for (AActor* Actor : PreplacedInfected)
	{
		RegisterInfected(Actor);
	}
	if (bAutoCollectOverlappingInfected && Bounds)
	{
		TArray<AActor*> Overlapping;
		Bounds->GetOverlappingActors(Overlapping, ALDInfectedCharacter::StaticClass());
		for (AActor* Actor : Overlapping)
		{
			RegisterInfected(Actor);
		}
	}
}

bool ALDZoneStronghold::RegisterInfected(AActor* Infected)
{
	if (!IsValid(Infected) || Infected == this) return false;
	if (bAlreadyCleared || bClearedReported)
	{
		UE_LOG(LogLDStronghold, Log,
			TEXT("据点 %s（%s）已清剿，拒绝注册感染者 %s；刷怪方应先查 ShouldSpawnInfected。"),
			*GetName(), *ZoneId.ToString(), *Infected->GetName());
		return false;
	}
	for (const TWeakObjectPtr<AActor>& Weak : Registered)
	{
		if (Weak.Get() == Infected) return false; // 去重
	}
	Registered.Add(Infected);
	BindInfectedEvents(Infected);
	// 此前有活怪解注册离开时，新注册者填补其名额（防回收误判的配对逻辑，
	// 见 UnregisterInfected）；填补完且注册数达标时下方待封口逻辑自动再封口
	if (UnregisteredAliveCount > 0)
	{
		--UnregisteredAliveCount;
	}
	// 待封口且注册补齐 -> 自动封口；仍有活怪解注册名额未填补时不封口，
	// 保持未封口让刷怪方能继续补员（封了就没人能注册进来填名额，会软锁）
	if (bSealRequested && !bSealed && UnregisteredAliveCount == 0
		&& (ExpectedInfectedCount <= 0 || Registered.Num() >= ExpectedInfectedCount))
	{
		bSealed = true;
	}
	RecountAndMaybeClear();
	return true;
}

bool ALDZoneStronghold::UnregisterInfected(AActor* Infected)
{
	if (!IsValid(Infected)) return false; // 空指针/已销毁：安全返回
	int32 Index = INDEX_NONE;
	for (int32 i = 0; i < Registered.Num(); ++i)
	{
		if (Registered[i].Get() == Infected)
		{
			Index = i;
			break;
		}
	}
	if (Index == INDEX_NONE) return false; // 未注册/重复解注册：幂等返回

	// 先判存活再移除：活怪离开 != 被清剿。若只移除后重算，「其余全死、
	// 最后一只活怪被对象池回收」会让存活归零而误判清完（总数>0 时空据点
	// 保护也拦不住）。防误判两道：记 UnregisteredAliveCount（清剿判定
	// 要求为 0）+ 重开已封口据点（保留 bSealRequested，新怪注册填补名额、
	// 注册数重新达标时自动再封口）。死怪解注册只是清尸体记录，不重开。
	const bool bWasAlive = IsActorAlive(Infected);
	Registered.RemoveAtSwap(Index);
	UnbindInfectedEvents(Infected);
	if (bWasAlive && !bAlreadyCleared && !bClearedReported)
	{
		++UnregisteredAliveCount;
		bSealed = false;
		UE_LOG(LogLDStronghold, Log,
			TEXT("据点 %s（%s）解注册活怪 %s（离开本区，不算清剿），待填补名额 %d，据点重开待补员。"),
			*GetName(), *ZoneId.ToString(), *Infected->GetName(), UnregisteredAliveCount);
	}
	RecountAndMaybeClear();
	return true;
}

void ALDZoneStronghold::SealStronghold()
{
	bSealRequested = true;
	// 有活怪解注册名额未填补时只记待封口、不真封口（理由同 RegisterInfected
	// 的自动封口条件）；名额填补后由注册逻辑自动封口
	if (UnregisteredAliveCount == 0
		&& (ExpectedInfectedCount <= 0 || Registered.Num() >= ExpectedInfectedCount))
	{
		bSealed = true;
	}
	RecountAndMaybeClear();
}

void ALDZoneStronghold::BindInfectedEvents(AActor* Infected)
{
	if (ULDSurvivalComponent* Survival = Infected->FindComponentByClass<ULDSurvivalComponent>())
	{
		Survival->OnDeath.AddDynamic(this, &ALDZoneStronghold::HandleInfectedDeath);
	}
	if (ULDDamageReceiverComponent* Receiver = Infected->FindComponentByClass<ULDDamageReceiverComponent>())
	{
		Receiver->OnCombatDeath.AddDynamic(this, &ALDZoneStronghold::HandleInfectedCombatDeath);
	}
	Infected->OnDestroyed.AddDynamic(this, &ALDZoneStronghold::HandleInfectedDestroyed);
}

void ALDZoneStronghold::UnbindInfectedEvents(AActor* Infected)
{
	if (ULDSurvivalComponent* Survival = Infected->FindComponentByClass<ULDSurvivalComponent>())
	{
		Survival->OnDeath.RemoveDynamic(this, &ALDZoneStronghold::HandleInfectedDeath);
	}
	if (ULDDamageReceiverComponent* Receiver = Infected->FindComponentByClass<ULDDamageReceiverComponent>())
	{
		Receiver->OnCombatDeath.RemoveDynamic(this, &ALDZoneStronghold::HandleInfectedCombatDeath);
	}
	Infected->OnDestroyed.RemoveDynamic(this, &ALDZoneStronghold::HandleInfectedDestroyed);
}

void ALDZoneStronghold::HandleInfectedDeath() { RecountAndMaybeClear(); }
void ALDZoneStronghold::HandleInfectedCombatDeath(AActor* /*Killer*/) { RecountAndMaybeClear(); }
void ALDZoneStronghold::HandleInfectedDestroyed(AActor* /*DestroyedActor*/)
{
	// 关卡卸载时本 Actor 也在销毁路上，不在 EndPlay 后误报清剿
	if (IsActorBeingDestroyed()) return;
	RecountAndMaybeClear();
}

void ALDZoneStronghold::HandleLoadFinished(FString /*SlotName*/, bool bSuccess)
{
	if (!bSuccess) return;
	RefreshFromStory();
}

void ALDZoneStronghold::RefreshFromStory()
{
	CheckAlreadyCleared();
	RecountAndMaybeClear();
}

bool ALDZoneStronghold::CheckAlreadyCleared()
{
	ULDStoryComponent* Story = FindStory();
	if (!Story) return false;
	if (!bAlreadyCleared && Story->IsZoneCleared(ZoneId))
	{
		bAlreadyCleared = true;
		SuppressRegisteredInfected();
		UE_LOG(LogLDStronghold, Log,
			TEXT("据点 %s（%s）读档已清剿，抑制感染者、不再刷怪。"),
			*GetName(), *ZoneId.ToString());
	}
	return true;
}

void ALDZoneStronghold::SuppressRegisteredInfected()
{
	// 先解绑再销毁，避免 OnDestroyed 回调把抑制动作误判成清完上报
	TArray<TWeakObjectPtr<AActor>> ToSuppress = Registered;
	Registered.Reset();
	CachedAliveCount = 0;
	for (const TWeakObjectPtr<AActor>& Weak : ToSuppress)
	{
		AActor* Actor = Weak.Get();
		if (!IsValid(Actor)) continue;
		UnbindInfectedEvents(Actor);
		if (bDestroyInfectedWhenAlreadyCleared)
		{
			Actor->Destroy();
		}
		else
		{
			Actor->SetActorHiddenInGame(true);
			Actor->SetActorEnableCollision(false);
			Actor->SetActorTickEnabled(false);
		}
	}
	OnAliveCountChanged.Broadcast(0, 0);
}

void ALDZoneStronghold::RecountAndMaybeClear()
{
	if (bAlreadyCleared) return;
	int32 Alive = 0;
	for (const TWeakObjectPtr<AActor>& Weak : Registered)
	{
		if (IsActorAlive(Weak.Get())) ++Alive;
	}
	if (Alive != CachedAliveCount)
	{
		CachedAliveCount = Alive;
		OnAliveCountChanged.Broadcast(Alive, Registered.Num());
	}
	if (bClearedReported || !bSealed) return;
	if (Registered.Num() == 0 || Alive > 0) return; // 空据点不算清剿
	// 有活怪解注册离开且名额未被新怪填补：存活归零也可能是回收造成的，
	// 不判定清剿（与 UnregisterInfected 重开据点互为双保险）
	if (UnregisteredAliveCount > 0) return;

	ULDStoryComponent* Story = FindStory();
	if (!Story)
	{
		bClearPendingStory = true; // 清完事实先记下，拿到 Story 再上报
		ScheduleStoryRetry();
		return;
	}
	bClearPendingStory = false;
	if (Story->MarkZoneCleared(ZoneId))
	{
		bClearedReported = true;
		// 成就「区域清剿」：MarkZoneCleared 首次成功（幂等+白名单
		// 已保证一区只成功一次）后并列报；成就组件挂在 Story 同体
		// 的主角上，经 Story 的 Owner 找（找不到静默跳过不崩）
		if (AActor* StoryOwner = Story->GetOwner())
		{
			if (ULDAchievementComponent* Achievement =
				StoryOwner->FindComponentByClass<ULDAchievementComponent>())
			{
				Achievement->NotifyZoneCleared(ZoneId);
			}
		}
		OnStrongholdCleared.Broadcast(ZoneId);
		UE_LOG(LogLDStronghold, Log, TEXT("据点 %s（%s）清剿完成，zones_cleared 已上报。"),
			*GetName(), *ZoneId.ToString());
	}
	else if (Story->IsZoneCleared(ZoneId))
	{
		// 别处已上报过同一区（如重复放了两个据点）：本据点转为已清剿态
		bAlreadyCleared = true;
		bClearedReported = true;
	}
	else
	{
		UE_LOG(LogLDStronghold, Warning,
			TEXT("据点 %s 清完但 MarkZoneCleared(%s) 被拒（ZoneId 不在七区内？）。"),
			*GetName(), *ZoneId.ToString());
		bClearedReported = true; // 不无限重试刷日志；改对 ZoneId 后重进关卡
	}
}

void ALDZoneStronghold::ScheduleStoryRetry()
{
	// 仅在拿不到 Story 时低频重试（0.5s、上限 20 次=10s），非 Tick 轮询
	if (StoryRetryTimer.IsValid() || StoryRetryCount >= 20) return;
	if (UWorld* World = GetWorld())
	{
		World->GetTimerManager().SetTimer(StoryRetryTimer, this,
			&ALDZoneStronghold::HandleStoryRetry, 0.5f, false);
	}
}

void ALDZoneStronghold::HandleStoryRetry()
{
	StoryRetryTimer.Invalidate();
	++StoryRetryCount;
	if (CheckAlreadyCleared())
	{
		RecountAndMaybeClear(); // 顺带把 bClearPendingStory 上报掉
		return;
	}
	ScheduleStoryRetry();
}

float ALDZoneStronghold::GetSpawnSuppressionRadius() const
{
	if (SpawnSuppressionRadius > 0.f)
	{
		return SpawnSuppressionRadius;
	}
	if (Bounds)
	{
		// 按盒子 XY 最大半边长推导：关卡里缩放 Bounds 即同步改抑制范围，
		// 不用两处填数。盒子带缩放时半边长要乘世界缩放，取 XY 较大者。
		const FVector Extent = Bounds->GetUnscaledBoxExtent();
		const FVector Scale = Bounds->GetComponentScale();
		return FMath::Max(Extent.X * FMath::Abs(Scale.X),
			Extent.Y * FMath::Abs(Scale.Y));
	}
	return 2000.f; // Bounds 被删的兜底（正常摆放不会走到）
}

bool ALDZoneStronghold::IsLocationInSuppressionArea(const FVector& Location) const
{
	return FVector::Dist2D(Location, GetActorLocation()) <= GetSpawnSuppressionRadius();
}

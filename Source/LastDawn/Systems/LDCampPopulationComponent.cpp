#include "Systems/LDCampPopulationComponent.h"
#include "Components/SceneComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/StaticMesh.h"
#include "Engine/World.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "GameFramework/Actor.h"
#include "Kismet/GameplayStatics.h"
#include "LDPlayerCharacter.h"
#include "LDSurvivalComponent.h"
#include "Combat/LDDamageReceiverComponent.h"
#include "Systems/LDSaveSubsystem.h"
#include "Systems/LDStoryComponent.h"

DEFINE_LOG_CATEGORY_STATIC(LogLDCampPopulation, Log, All);

namespace
{
	// 全局登记簿（单营地口径）：登记簿 BeginPlay 自我登记，NPC 组件据此
	// 自动注册，免关卡逐个拖引用。弱指针，登记簿销毁自动失效。
	TWeakObjectPtr<ULDCampPopulationComponent> ActiveRegistry;

	// 死标记的存档载体：Story 计数器 npc_dead_<NpcId>（与
	// LDStoryComponent 的 zone_cleared_<ZoneId> 同套路，随存档整体落盘）
	FName DeadFlagId(FName NpcId)
	{
		return FName(*FString::Printf(TEXT("npc_dead_%s"), *NpcId.ToString()));
	}

	// 居民跟踪表（v32）：SpawnRescuedResidentActor 生成即登记，
	// 不等 ULDCampNpcComponent 注册进登记簿。用途：①读档重建/
	// 新救援生成前防同 Id 重复生成（组件还在 0.5s 重试注册时
	// 登记簿里查不到，只查登记簿会双生成）；②写档收集兜底
	// （登记簿未就绪时已生成的居民不漏存）。弱指针，居民销毁/
	// 切关卡自动失效，访问时顺手清失效条目，不常驻轮询。
	TMap<FName, TWeakObjectPtr<AActor>> RescuedResidentActors;

	// 取跟踪表里的居民 Actor（失效条目顺手移除）；World 非空时
	// 只认同世界的（切关卡后旧世界残留弱指针即使未失效也不算
	// 本场居民，防跨关卡误判已在场而不生成）
	AActor* FindTrackedResident(FName NpcId, const UWorld* World)
	{
		TWeakObjectPtr<AActor>* Found = RescuedResidentActors.Find(NpcId);
		if (!Found) return nullptr;
		AActor* Actor = Found->Get();
		if (!IsValid(Actor) || Actor->IsActorBeingDestroyed())
		{
			RescuedResidentActors.Remove(NpcId);
			return nullptr;
		}
		if (World && Actor->GetWorld() != World) return nullptr;
		return Actor;
	}

	// 从 NPC_RESCUED_D<天>_<序> 解析救回天数（导出填 RescuedDay
	// 用）；格式不符返回 0，不猜。Id 由求救事件按此格式生成，
	// 见 LDDistressSignal::SpawnCampResident
	int32 ParseRescuedDay(FName NpcId)
	{
		const FString Id = NpcId.ToString();
		const FString Prefix = TEXT("NPC_RESCUED_D");
		if (!Id.StartsWith(Prefix)) return 0;
		const FString Rest = Id.RightChop(Prefix.Len());
		int32 Underscore = INDEX_NONE;
		if (!Rest.FindChar(TEXT('_'), Underscore) || Underscore <= 0) return 0;
		return FMath::Max(0, FCString::Atoi(*Rest.Left(Underscore)));
	}

	// 居民占位色（与求救幸存者同口径：暖赭夹克+肤色，正常
	// 人类、与感染者明显区分；FColor sRGB 转线性同空投口径）
	FLinearColor ResidentJacketColor() { return FLinearColor(FColor(150, 96, 56)); }
	FLinearColor ResidentSkinColor() { return FLinearColor(FColor(196, 152, 120)); }
}

// ---------------------------------------------------------------- 登记簿

ULDCampPopulationComponent::ULDCampPopulationComponent()
{
	PrimaryComponentTick.bCanEverTick = false; // 事件驱动，不 Tick
	ExpectedNpcIds = GetCoreNpcIds();
}

TArray<FName> ULDCampPopulationComponent::GetCoreNpcIds()
{
	// Story.md §4.1~§4.5：沈伯/阿棠/老锤/林晚/小满
	return { TEXT("NPC_SHEN"), TEXT("NPC_TANG"), TEXT("NPC_CHUI"),
		TEXT("NPC_LIN"), TEXT("NPC_MAN") };
}

ULDCampPopulationComponent* ULDCampPopulationComponent::GetActiveRegistry()
{
	return ActiveRegistry.Get();
}

void ULDCampPopulationComponent::BeginPlay()
{
	Super::BeginPlay();
	if (ActiveRegistry.IsValid() && ActiveRegistry.Get() != this)
	{
		UE_LOG(LogLDCampPopulation, Warning,
			TEXT("营地人口登记簿出现第二个实例（%s），后登记者覆盖；请只放一个。"),
			*GetOwner()->GetName());
	}
	ActiveRegistry = this;
	// 异步读档晚于 BeginPlay：完成后再按死标记复查+覆盖人口
	if (ULDSaveSubsystem* SaveSub = ULDSaveSubsystem::Get(this))
	{
		SaveSub->OnLoadFinished.AddDynamic(this, &ULDCampPopulationComponent::HandleLoadFinished);
	}
}

void ULDCampPopulationComponent::EndPlay(const EEndPlayReason::Type EndPlayReason)
{
	if (ULDSaveSubsystem* SaveSub = ULDSaveSubsystem::Get(this))
	{
		SaveSub->OnLoadFinished.RemoveDynamic(this, &ULDCampPopulationComponent::HandleLoadFinished);
	}
	for (const TPair<FName, TWeakObjectPtr<AActor>>& Pair : Registered)
	{
		if (AActor* Actor = Pair.Value.Get())
		{
			UnbindNpcEvents(Actor);
		}
	}
	if (UWorld* World = GetWorld())
	{
		World->GetTimerManager().ClearTimer(StoryRetryTimer);
	}
	if (ActiveRegistry.Get() == this)
	{
		ActiveRegistry.Reset();
	}
	Super::EndPlay(EndPlayReason);
}

ULDStoryComponent* ULDCampPopulationComponent::FindStory() const
{
	// 挂玩家蓝图时与 Story 同体；挂营地/GameMode 时去玩家 Pawn 上找
	if (AActor* Owner = GetOwner())
	{
		if (ULDStoryComponent* Story = Owner->FindComponentByClass<ULDStoryComponent>())
		{
			return Story;
		}
	}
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

bool ULDCampPopulationComponent::IsActorAlive(AActor* Actor) const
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
	return true; // 无血量组件的剧情 NPC：靠 NotifyNpcDied/销毁感知
}

bool ULDCampPopulationComponent::HasNpcDeathFlag(FName NpcId) const
{
	if (ExplicitlyDead.Contains(NpcId)) return true;
	if (ULDStoryComponent* Story = FindStory())
	{
		return Story->GetCounter(DeadFlagId(NpcId)) > 0;
	}
	return false;
}

bool ULDCampPopulationComponent::IsNpcAlive(FName NpcId) const
{
	const TWeakObjectPtr<AActor>* Found = Registered.Find(NpcId);
	if (!Found || HasNpcDeathFlag(NpcId)) return false;
	return IsActorAlive(Found->Get());
}

bool ULDCampPopulationComponent::RegisterNpc(FName NpcId, AActor* NpcActor)
{
	if (NpcId.IsNone() || !IsValid(NpcActor))
	{
		UE_LOG(LogLDCampPopulation, Warning,
			TEXT("RegisterNpc 被拒：NpcId=%s Actor=%s，NPC 蓝图请填对 NpcId。"),
			*NpcId.ToString(), NpcActor ? *NpcActor->GetName() : TEXT("null"));
		return false;
	}
	if (const TWeakObjectPtr<AActor>* Old = Registered.Find(NpcId))
	{
		if (AActor* OldActor = Old->Get())
		{
			if (OldActor != NpcActor) UnbindNpcEvents(OldActor);
		}
	}
	Registered.Add(NpcId, NpcActor);
	EverRegistered.Add(NpcId);
	BindNpcEvents(NpcActor);
	if (HasNpcDeathFlag(NpcId))
	{
		// 读档已死 NPC 又被关卡摆出来：按死亡计并抑制，不复活
		ExplicitlyDead.Add(NpcId);
		SuppressNpcActor(NpcActor);
		UE_LOG(LogLDCampPopulation, Log,
			TEXT("NPC %s 有死亡标记，注册后抑制其 Actor，人口按死亡计。"),
			*NpcId.ToString());
	}
	MaybeAutoSeal();
	RecountAndWrite();
	return true;
}

void ULDCampPopulationComponent::UnregisterNpc(FName NpcId)
{
	if (const TWeakObjectPtr<AActor>* Found = Registered.Find(NpcId))
	{
		if (AActor* Actor = Found->Get())
		{
			UnbindNpcEvents(Actor);
		}
	}
	Registered.Remove(NpcId);
	RecountAndWrite();
}

void ULDCampPopulationComponent::NotifyNpcDied(FName NpcId)
{
	if (NpcId.IsNone() || ExplicitlyDead.Contains(NpcId)) return;
	ExplicitlyDead.Add(NpcId);
	if (ULDStoryComponent* Story = FindStory())
	{
		Story->SetCounter(DeadFlagId(NpcId), 1); // 落盘死标记（广播+标脏）
	}
	OnNpcDied.Broadcast(NpcId);
	RecountAndWrite();
}

void ULDCampPopulationComponent::ClearNpcDeathFlag(FName NpcId)
{
	ExplicitlyDead.Remove(NpcId);
	if (ULDStoryComponent* Story = FindStory())
	{
		Story->SetCounter(DeadFlagId(NpcId), 0);
	}
	RecountAndWrite();
}

void ULDCampPopulationComponent::SealPopulation()
{
	if (bSealed) return;
	bSealed = true;
	RecountAndWrite();
}

void ULDCampPopulationComponent::MaybeAutoSeal()
{
	if (bSealed) return;
	for (const FName& Expected : ExpectedNpcIds)
	{
		if (!EverRegistered.Contains(Expected)) return; // 还没凑齐，不写人口
	}
	bSealed = true;
	UE_LOG(LogLDCampPopulation, Log,
		TEXT("营地人口封口（预期 %d 人已全部注册），开始写 camp_population。"),
		ExpectedNpcIds.Num());
}

void ULDCampPopulationComponent::BindNpcEvents(AActor* NpcActor)
{
	if (ULDSurvivalComponent* Survival = NpcActor->FindComponentByClass<ULDSurvivalComponent>())
	{
		Survival->OnDeath.AddDynamic(this, &ULDCampPopulationComponent::HandleNpcDeath);
	}
	if (ULDDamageReceiverComponent* Receiver = NpcActor->FindComponentByClass<ULDDamageReceiverComponent>())
	{
		Receiver->OnCombatDeath.AddDynamic(this, &ULDCampPopulationComponent::HandleNpcCombatDeath);
	}
	NpcActor->OnDestroyed.AddDynamic(this, &ULDCampPopulationComponent::HandleNpcDestroyed);
}

void ULDCampPopulationComponent::UnbindNpcEvents(AActor* NpcActor)
{
	if (ULDSurvivalComponent* Survival = NpcActor->FindComponentByClass<ULDSurvivalComponent>())
	{
		Survival->OnDeath.RemoveDynamic(this, &ULDCampPopulationComponent::HandleNpcDeath);
	}
	if (ULDDamageReceiverComponent* Receiver = NpcActor->FindComponentByClass<ULDDamageReceiverComponent>())
	{
		Receiver->OnCombatDeath.RemoveDynamic(this, &ULDCampPopulationComponent::HandleNpcCombatDeath);
	}
	NpcActor->OnDestroyed.RemoveDynamic(this, &ULDCampPopulationComponent::HandleNpcDestroyed);
}

void ULDCampPopulationComponent::SuppressNpcActor(AActor* NpcActor)
{
	if (!IsValid(NpcActor)) return;
	UnbindNpcEvents(NpcActor); // 先解绑，抑制销毁不误报新死亡
	if (bDestroyDeadNpcOnLoad)
	{
		NpcActor->Destroy();
	}
	else
	{
		NpcActor->SetActorHiddenInGame(true);
		NpcActor->SetActorEnableCollision(false);
		NpcActor->SetActorTickEnabled(false);
	}
}

void ULDCampPopulationComponent::HandleNpcDeath() { RecountAndWrite(); }
void ULDCampPopulationComponent::HandleNpcCombatDeath(AActor* /*Killer*/) { RecountAndWrite(); }
void ULDCampPopulationComponent::HandleNpcDestroyed(AActor* /*DestroyedActor*/)
{
	if (AActor* Owner = GetOwner())
	{
		if (Owner->IsActorBeingDestroyed()) return; // 关卡卸载期不误报
	}
	RecountAndWrite();
}

void ULDCampPopulationComponent::HandleLoadFinished(FString /*SlotName*/, bool bSuccess)
{
	if (!bSuccess) return;
	RefreshFromStory();
}

void ULDCampPopulationComponent::RefreshFromStory()
{
	ULDStoryComponent* Story = FindStory();
	if (!Story)
	{
		ScheduleStoryRetry();
		return;
	}
	// 读档后死标记以存档为准：补抑制读档前已注册的已死 NPC。
	// 先收集再抑制：销毁 NPC 会触发其组件 EndPlay 注销、改 Registered，
	// 不能在遍历 Registered 时直接销毁
	TArray<AActor*> ToSuppress;
	for (const TPair<FName, TWeakObjectPtr<AActor>>& Pair : Registered)
	{
		if (Story->GetCounter(DeadFlagId(Pair.Key)) > 0
			&& !ExplicitlyDead.Contains(Pair.Key))
		{
			ExplicitlyDead.Add(Pair.Key);
			if (AActor* Actor = Pair.Value.Get()) ToSuppress.Add(Actor);
		}
	}
	for (AActor* Actor : ToSuppress)
	{
		SuppressNpcActor(Actor);
	}
	LastWrittenPopulation = -1; // 强制以重算值覆盖存档旧人口
	RecountAndWrite();
}

// ------------------------------------------------- 居民持久化（v32）

bool ULDCampPopulationComponent::IsRescuedResidentId(FName NpcId)
{
	return NpcId.ToString().StartsWith(TEXT("NPC_RESCUED_"));
}

bool ULDCampPopulationComponent::HasCampResident(FName NpcId) const
{
	if (NpcId.IsNone()) return false;
	if (const TWeakObjectPtr<AActor>* Found = Registered.Find(NpcId))
	{
		if (AActor* Actor = Found->Get())
		{
			if (IsValid(Actor) && !Actor->IsActorBeingDestroyed()) return true;
		}
	}
	// 已生成未注册（组件重试中/登记簿晚到）也算在场，防双生成
	return FindTrackedResident(NpcId, GetWorld()) != nullptr;
}

TArray<FLDCampResidentSaveData> ULDCampPopulationComponent::ExportResidents() const
{
	TArray<FLDCampResidentSaveData> Out;
	TSet<FName> Seen;
	// 登记簿与跟踪表取并集：正常路径两者同集；登记簿未就绪时
	// 居民只在跟踪表，靠并集防漏存。死标记/已销毁/已死亡的
	// 不收（读档不复活，死标记本身随 Story 计数器落盘）
	auto Collect = [this, &Out, &Seen](FName NpcId, AActor* Actor)
	{
		if (!IsRescuedResidentId(NpcId) || Seen.Contains(NpcId)) return;
		if (!IsValid(Actor) || Actor->IsActorBeingDestroyed()) return;
		if (HasNpcDeathFlag(NpcId) || !IsActorAlive(Actor)) return;
		Seen.Add(NpcId);
		FLDCampResidentSaveData Data;
		Data.NpcId = NpcId;
		Data.Location = Actor->GetActorLocation();
		Data.YawDegrees = Actor->GetActorRotation().Yaw;
		Data.RescuedDay = ParseRescuedDay(NpcId);
		Out.Add(Data);
	};
	for (const TPair<FName, TWeakObjectPtr<AActor>>& Pair : Registered)
	{
		Collect(Pair.Key, Pair.Value.Get());
	}
	// 跟踪表迭代中 Collect 不改表（只读+写 Out），安全；
	// 失效条目不在此处清理（const 函数），FindTrackedResident
	// 访问时清，Collect 的 IsValid 守卫已跳过失效者
	for (const TPair<FName, TWeakObjectPtr<AActor>>& Pair : RescuedResidentActors)
	{
		AActor* Actor = Pair.Value.Get();
		if (Actor && GetWorld() && Actor->GetWorld() != GetWorld()) continue;
		Collect(Pair.Key, Actor);
	}
	return Out;
}

int32 ULDCampPopulationComponent::RestoreResidents(
	const TArray<FLDCampResidentSaveData>& Residents)
{
	UWorld* World = GetWorld();
	if (!World)
	{
		UE_LOG(LogLDCampPopulation, Warning,
			TEXT("RestoreResidents 无 World，居民重建跳过（%d 条）。"), Residents.Num());
		return 0;
	}
	// 存档侧去重+过滤：同 Id 只认第一条（防改档/双写双生成）；
	// 非居民 Id 不生成（核心五人靠关卡预置，生成会双份）；
	// 已死标记不生成（Story 已先于本函数恢复，死标记可信）
	TMap<FName, const FLDCampResidentSaveData*> Wanted;
	for (const FLDCampResidentSaveData& Data : Residents)
	{
		if (Data.NpcId.IsNone() || Wanted.Contains(Data.NpcId)) continue;
		if (!IsRescuedResidentId(Data.NpcId))
		{
			UE_LOG(LogLDCampPopulation, Warning,
				TEXT("存档居民条目 %s 非 NPC_RESCUED_ 前缀，忽略（关卡预置 NPC 不靠存档生成）。"),
				*Data.NpcId.ToString());
			continue;
		}
		if (HasNpcDeathFlag(Data.NpcId))
		{
			ExplicitlyDead.Add(Data.NpcId);
			UE_LOG(LogLDCampPopulation, Log,
				TEXT("居民 %s 有死亡标记，读档不重建，人口按死亡计。"),
				*Data.NpcId.ToString());
			continue;
		}
		Wanted.Add(Data.NpcId, &Data);
	}
	// 场上多余居民移除：同会话读另一槽/较早进度时，本会话先
	// 救回的居民不在读入档里，留着会人口串档。先收集再销毁
	// （销毁触发组件 EndPlay 注销、改 Registered，不能边遍历
	// 边销毁，同 RefreshFromStory 口径）。注销先行+解绑事件，
	// 移除不写死标记——这不是死亡，之后读回含他的档还能重建
	TArray<TPair<FName, AActor*>> ToRemove;
	for (const TPair<FName, TWeakObjectPtr<AActor>>& Pair : Registered)
	{
		if (!IsRescuedResidentId(Pair.Key) || Wanted.Contains(Pair.Key)) continue;
		if (AActor* Actor = Pair.Value.Get())
		{
			if (IsValid(Actor) && !Actor->IsActorBeingDestroyed())
			{
				ToRemove.Add(TPair<FName, AActor*>(Pair.Key, Actor));
			}
		}
	}
	for (const TPair<FName, TWeakObjectPtr<AActor>>& Pair : RescuedResidentActors)
	{
		if (Wanted.Contains(Pair.Key)) continue;
		AActor* Actor = Pair.Value.Get();
		if (!IsValid(Actor) || Actor->IsActorBeingDestroyed()) continue;
		if (Actor->GetWorld() != World) continue;
		bool bAlreadyListed = false;
		for (const TPair<FName, AActor*>& Listed : ToRemove)
		{
			if (Listed.Value == Actor) { bAlreadyListed = true; break; }
		}
		if (!bAlreadyListed) ToRemove.Add(TPair<FName, AActor*>(Pair.Key, Actor));
	}
	for (const TPair<FName, AActor*>& Pair : ToRemove)
	{
		UnregisterNpc(Pair.Key); // 解绑+注销，移除不当死亡处理
		RescuedResidentActors.Remove(Pair.Key);
		Pair.Value->Destroy();
	}
	if (!ToRemove.IsEmpty())
	{
		UE_LOG(LogLDCampPopulation, Log,
			TEXT("读档对齐居民：移除存档中没有的本会话居民 %d 名。"), ToRemove.Num());
	}
	// 生成缺失/校正在场：已在场（登记簿或跟踪表）只校位不
	// 重复生成；不在场才 Spawn，组件自动注册进登记簿
	int32 Spawned = 0;
	for (const TPair<FName, const FLDCampResidentSaveData*>& Pair : Wanted)
	{
		const FLDCampResidentSaveData& Data = *Pair.Value;
		AActor* Existing = nullptr;
		if (const TWeakObjectPtr<AActor>* Found = Registered.Find(Data.NpcId))
		{
			Existing = Found->Get();
		}
		if (!IsValid(Existing) || Existing->IsActorBeingDestroyed())
		{
			Existing = FindTrackedResident(Data.NpcId, World);
		}
		if (Existing)
		{
			Existing->SetActorLocationAndRotation(Data.Location,
				FRotator(0.f, Data.YawDegrees, 0.f),
				/*bSweep=*/false, nullptr, ETeleportType::TeleportPhysics);
			RescuedResidentActors.Add(Data.NpcId, Existing);
			continue;
		}
		if (SpawnRescuedResidentActor(World, Data.NpcId, Data.Location,
				Data.YawDegrees))
		{
			++Spawned;
		}
	}
	RecountAndWrite(); // 人口与居民实体对齐（封口后写 camp_population）
	return Spawned;
}

AActor* ULDCampPopulationComponent::SpawnRescuedResidentActor(UWorld* World,
	FName NpcId, const FVector& Location, float YawDegrees)
{
	if (!World || NpcId.IsNone()) return nullptr;
	// 防重复生成最后一道闸：同 Id 居民已在场直接返回现有的
	// （调用方一般已查 HasCampResident，此处兜底防漏查双生成）
	if (AActor* Existing = FindTrackedResident(NpcId, World))
	{
		return Existing;
	}
	FActorSpawnParameters SpawnParams;
	SpawnParams.SpawnCollisionHandlingOverride =
		ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
	AActor* Resident = World->SpawnActor<AActor>(
		AActor::StaticClass(), Location, FRotator(0.f, YawDegrees, 0.f),
		SpawnParams);
	if (!Resident) return nullptr;
	Resident->SetActorTickEnabled(false); // 静态居民不开 Tick（手机架构）
	Resident->Tags.AddUnique(FName(TEXT("LD_CampResident")));
	// 生成即登记跟踪表（不等组件注册）：防重/防漏存，见表注释
	RescuedResidentActors.Add(NpcId, Resident);
	// 裸 AActor 无根组件：先补场景根，拼装件才有挂载点
	USceneComponent* ResidentRoot = NewObject<USceneComponent>(
		Resident, TEXT("ResidentRoot"));
	Resident->AddInstanceComponent(ResidentRoot);
	Resident->SetRootComponent(ResidentRoot);
	ResidentRoot->RegisterComponent();

	// 占位外形：简化人体（躯干+头），正式 CC0 人物批次替换。
	// 无碰撞不投阴影（默认均衡档阴影预算留给建筑/角色）
	auto AddPart = [Resident](const TCHAR* Name, UStaticMesh* Mesh,
		const FVector& Scale, const FVector& PartLocation,
		const FLinearColor& Color)
	{
		if (!Mesh) return;
		UStaticMeshComponent* Part = NewObject<UStaticMeshComponent>(
			Resident, Name);
		Part->SetStaticMesh(Mesh);
		Part->SetRelativeScale3D(Scale);
		Part->SetRelativeLocation(PartLocation);
		Part->SetCollisionEnabled(ECollisionEnabled::NoCollision);
		Part->SetCastShadow(false);
		Part->SetupAttachment(Resident->GetRootComponent());
		Part->RegisterComponent();
		if (UMaterialInstanceDynamic* Mid =
				Part->CreateDynamicMaterialInstance(0))
		{
			Mid->SetVectorParameterValue(TEXT("Color"), Color);
			Mid->SetVectorParameterValue(TEXT("BaseColor"), Color);
			Mid->SetVectorParameterValue(TEXT("Tint"), Color);
		}
	};
	UStaticMesh* Cube = LoadObject<UStaticMesh>(
		nullptr, TEXT("/Engine/BasicShapes/Cube.Cube"));
	UStaticMesh* Sphere = LoadObject<UStaticMesh>(
		nullptr, TEXT("/Engine/BasicShapes/Sphere.Sphere"));
	AddPart(TEXT("ResidentTorso"), Cube, FVector(0.42f, 0.30f, 0.72f),
		FVector(0.f, 0.f, 118.f), ResidentJacketColor());
	AddPart(TEXT("ResidentHead"), Sphere, FVector(0.26f, 0.26f, 0.30f),
		FVector(0.f, 0.f, 168.f), ResidentSkinColor());

	// 人口注册：挂 ULDCampNpcComponent 并填唯一 NpcId，
	// RegisterComponent 触发其 BeginPlay 自动注册进登记簿
	// （登记簿未就绪时组件自带重试，见其 TryRegister）
	ULDCampNpcComponent* NpcComp = NewObject<ULDCampNpcComponent>(
		Resident, TEXT("CampNpc"));
	NpcComp->NpcId = NpcId;
	Resident->AddInstanceComponent(NpcComp);
	NpcComp->RegisterComponent();
	return Resident;
}

void ULDCampPopulationComponent::RecountAndWrite()
{
	// 先识别新死亡（血量归零但未显式标记）：写死标记+广播，一人一次。
	// 先收集再广播，防监听方在回调里注销 NPC 改动 Registered
	TArray<FName> NewlyDead;
	for (const TPair<FName, TWeakObjectPtr<AActor>>& Pair : Registered)
	{
		AActor* Actor = Pair.Value.Get();
		if (IsValid(Actor) && !IsActorAlive(Actor)
			&& !ExplicitlyDead.Contains(Pair.Key))
		{
			ExplicitlyDead.Add(Pair.Key);
			NewlyDead.Add(Pair.Key);
		}
	}
	for (const FName& DeadId : NewlyDead)
	{
		if (ULDStoryComponent* Story = FindStory())
		{
			Story->SetCounter(DeadFlagId(DeadId), 1);
		}
		OnNpcDied.Broadcast(DeadId);
		UE_LOG(LogLDCampPopulation, Log, TEXT("NPC %s 死亡，人口重算。"),
			*DeadId.ToString());
	}
	int32 Alive = 0;
	for (const TPair<FName, TWeakObjectPtr<AActor>>& Pair : Registered)
	{
		if (!ExplicitlyDead.Contains(Pair.Key) && IsActorAlive(Pair.Value.Get()))
		{
			++Alive;
		}
	}
	const bool bChanged = (Alive != CachedAliveCount);
	CachedAliveCount = Alive;
	if (bChanged)
	{
		OnPopulationChanged.Broadcast(Alive, Registered.Num());
	}
	if (!bSealed) return; // 未封口只登记不写，防半数人口污染结局变量
	if (Alive == LastWrittenPopulation) return;
	if (ULDStoryComponent* Story = FindStory())
	{
		Story->SetCampPopulation(Alive);
		LastWrittenPopulation = Alive;
	}
	else
	{
		ScheduleStoryRetry(); // 玩家 Pawn 未生成，稍后补写
	}
}

void ULDCampPopulationComponent::ScheduleStoryRetry()
{
	// 仅拿不到 Story 时低频重试（0.5s、上限 20 次），非 Tick 轮询
	if (StoryRetryTimer.IsValid() || StoryRetryCount >= 20) return;
	if (UWorld* World = GetWorld())
	{
		World->GetTimerManager().SetTimer(StoryRetryTimer, this,
			&ULDCampPopulationComponent::HandleStoryRetry, 0.5f, false);
	}
}

void ULDCampPopulationComponent::HandleStoryRetry()
{
	StoryRetryTimer.Invalidate();
	++StoryRetryCount;
	if (FindStory())
	{
		RefreshFromStory();
		return;
	}
	ScheduleStoryRetry();
}

// ------------------------------------------------------------- NPC 标记

ULDCampNpcComponent::ULDCampNpcComponent()
{
	PrimaryComponentTick.bCanEverTick = false;
}

void ULDCampNpcComponent::BeginPlay()
{
	Super::BeginPlay();
	if (NpcId.IsNone())
	{
		UE_LOG(LogLDCampPopulation, Warning,
			TEXT("NPC %s 的 ULDCampNpcComponent 未填 NpcId，不计入营地人口。"),
			*GetOwner()->GetName());
		return;
	}
	TryRegister();
}

void ULDCampNpcComponent::EndPlay(const EEndPlayReason::Type EndPlayReason)
{
	if (UWorld* World = GetWorld())
	{
		World->GetTimerManager().ClearTimer(RegisterRetryTimer);
	}
	if (bRegistered)
	{
		if (ULDCampPopulationComponent* Registry = ULDCampPopulationComponent::GetActiveRegistry())
		{
			Registry->UnregisterNpc(NpcId);
		}
		bRegistered = false;
	}
	Super::EndPlay(EndPlayReason);
}

void ULDCampNpcComponent::TryRegister()
{
	if (ULDCampPopulationComponent* Registry = ULDCampPopulationComponent::GetActiveRegistry())
	{
		bRegistered = Registry->RegisterNpc(NpcId, GetOwner());
		return;
	}
	// 登记簿 BeginPlay 可能晚于 NPC：0.5s 低频重试，上限 20 次（10s）
	if (RegisterRetryCount >= 20)
	{
		UE_LOG(LogLDCampPopulation, Warning,
			TEXT("NPC %s 找不到营地人口登记簿（ULDCampPopulationComponent 未放置？），未注册。"),
			*NpcId.ToString());
		return;
	}
	if (UWorld* World = GetWorld())
	{
		World->GetTimerManager().SetTimer(RegisterRetryTimer, this,
			&ULDCampNpcComponent::HandleRegisterRetry, 0.5f, false);
	}
}

void ULDCampNpcComponent::HandleRegisterRetry()
{
	RegisterRetryTimer.Invalidate();
	++RegisterRetryCount;
	TryRegister();
}

void ULDCampNpcComponent::NotifyDied()
{
	if (ULDCampPopulationComponent* Registry = ULDCampPopulationComponent::GetActiveRegistry())
	{
		Registry->NotifyNpcDied(NpcId);
	}
}

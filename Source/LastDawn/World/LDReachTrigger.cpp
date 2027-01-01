#include "World/LDReachTrigger.h"
#include "Components/BoxComponent.h"
#include "LDPlayerCharacter.h"
#include "Systems/LDQuestComponent.h"
#include "Systems/LDCodexComponent.h"

DEFINE_LOG_CATEGORY_STATIC(LogLDReachTrigger, Log, All);

ALDReachTrigger::ALDReachTrigger()
{
	PrimaryActorTick.bCanEverTick = false; // 手机架构：overlap 事件驱动，不开 Tick

	TriggerBox = CreateDefaultSubobject<UBoxComponent>(TEXT("TriggerBox"));
	TriggerBox->InitBoxExtent(BoxExtent);
	// Trigger 配置：QueryOnly、与 Pawn 重叠、不挡移动不做物理模拟
	// （与 ALDChapterTrigger 一致）
	TriggerBox->SetCollisionProfileName(TEXT("Trigger"));
	TriggerBox->SetGenerateOverlapEvents(true);
	TriggerBox->SetCastShadow(false);
	RootComponent = TriggerBox;
}

void ALDReachTrigger::OnConstruction(const FTransform& Transform)
{
	Super::OnConstruction(Transform);
	// 编辑器里改 BoxExtent 后同步碰撞盒（运行时改属性不走这里，
	// 运行时请直接调 TriggerBox->SetBoxExtent）
	if (TriggerBox)
	{
		TriggerBox->SetBoxExtent(BoxExtent);
	}
}

void ALDReachTrigger::BeginPlay()
{
	Super::BeginPlay();
	if (LocationTag.IsNone())
	{
		UE_LOG(LogLDReachTrigger, Warning,
			TEXT("到达触发器 %s 的 LocationTag 为空，不会上报任务到达，"
				"请在关卡里填 ZONE_ 区域 Id。"), *GetName());
	}
	if (TriggerBox)
	{
		TriggerBox->OnComponentBeginOverlap.AddDynamic(
			this, &ALDReachTrigger::HandleTriggerBeginOverlap);
		TriggerBox->OnComponentEndOverlap.AddDynamic(
			this, &ALDReachTrigger::HandleTriggerEndOverlap);
		// 玩家开局/读档就站在区内（如出生点在营地盒内）时不会有新的
		// BeginOverlap，一次性补查：当前目标恰是 Reach 本区时完成它，
		// 不是则任务系统无害忽略（顺序目标判定在任务组件内）。
		TArray<AActor*> Overlapping;
		TriggerBox->GetOverlappingActors(Overlapping,
			ALDPlayerCharacter::StaticClass());
		for (AActor* Actor : Overlapping)
		{
			if (ALDPlayerCharacter* Player = Cast<ALDPlayerCharacter>(Actor))
			{
				InsidePlayers.Add(Player);
				ReportReached(Player, /*bForce=*/false,
					/*bBroadcastArrival=*/true);
			}
		}
	}
}

void ALDReachTrigger::EndPlay(const EEndPlayReason::Type EndPlayReason)
{
	// 任务组件可能比本触发器活得久（流式子关卡卸载），先解绑防悬空回调
	UnbindQuestUpdates();
	InsidePlayers.Reset();
	ReportedPlayers.Reset();
	Super::EndPlay(EndPlayReason);
}

void ALDReachTrigger::ResetTrigger()
{
	InsidePlayers.Reset();
	ReportedPlayers.Reset();
}

void ALDReachTrigger::HandleTriggerBeginOverlap(
	UPrimitiveComponent* /*OverlappedComponent*/, AActor* OtherActor,
	UPrimitiveComponent* /*OtherComp*/, int32 /*OtherBodyIndex*/,
	bool /*bFromSweep*/, const FHitResult& /*SweepResult*/)
{
	ALDPlayerCharacter* Player = Cast<ALDPlayerCharacter>(OtherActor);
	if (!Player) return; // 只认主角，感染者/NPC 进区不触发
	InsidePlayers.Add(Player);
	ReportReached(Player, /*bForce=*/false, /*bBroadcastArrival=*/true);
}

void ALDReachTrigger::HandleTriggerEndOverlap(
	UPrimitiveComponent* /*OverlappedComponent*/, AActor* OtherActor,
	UPrimitiveComponent* /*OtherComp*/, int32 /*OtherBodyIndex*/)
{
	ALDPlayerCharacter* Player = Cast<ALDPlayerCharacter>(OtherActor);
	if (!Player) return;
	// 玩家多个碰撞组件先后离盒时，仍有组件在盒内就不算离开，
	// 免得刚重置又被剩余组件的 BeginOverlap 误报（或反之漏报）。
	if (TriggerBox && TriggerBox->IsOverlappingActor(Player))
	{
		return;
	}
	// 离开区域即重新武装：下次进入再报（同区多任务复用，见头文件）。
	InsidePlayers.Remove(Player);
	ReportedPlayers.Remove(Player);
}

bool ALDReachTrigger::TryReportReached(AActor* PlayerActor)
{
	ALDPlayerCharacter* Player = Cast<ALDPlayerCharacter>(PlayerActor);
	if (!Player) return false; // 只认主角
	if (!TriggerBox || !TriggerBox->IsOverlappingActor(Player))
	{
		return false; // 不在区内不隔空上报
	}
	InsidePlayers.Add(Player);
	return ReportReached(Player, /*bForce=*/true,
		/*bBroadcastArrival=*/false);
}

void ALDReachTrigger::HandleQuestUpdated(FName /*QuestId*/)
{
	if (bReporting)
	{
		return; // 本触发器上报引发的任务更新，不递归再报（见头文件）
	}
	// 拷贝一份再遍历：上报可能引发任务完成/自动接取等连锁，
	// 期间 InsidePlayers 不应被回调改动影响遍历。
	const TArray<TWeakObjectPtr<AActor>> Inside = InsidePlayers.Array();
	for (const TWeakObjectPtr<AActor>& Weak : Inside)
	{
		ALDPlayerCharacter* Player = Cast<ALDPlayerCharacter>(Weak.Get());
		if (!Player)
		{
			InsidePlayers.Remove(Weak); // 玩家已销毁，顺手清失效记录
			ReportedPlayers.Remove(Weak);
			continue;
		}
		// 区内接任务/目标轮到 Reach 本区时补报；当前目标不是本区
		// Reach 时任务系统无害忽略，不广播 OnReached（非新抵达）。
		ReportReached(Player, /*bForce=*/true,
			/*bBroadcastArrival=*/false);
	}
}

bool ALDReachTrigger::ReportReached(ALDPlayerCharacter* Player, bool bForce,
	bool bBroadcastArrival)
{
	if (!Player || LocationTag.IsNone()) return false;
	if (bReporting) return false; // 重入保护（见头文件连锁口径）
	if (!bForce && !bRepeatable && ReportedPlayers.Contains(Player))
	{
		return false; // 同一次停留只报一次，离开后重置（见头文件）
	}
	ULDQuestComponent* Quest = Player->Quest
		? Player->Quest
		: Player->FindComponentByClass<ULDQuestComponent>();
	if (!Quest) return false;

	// 首次上报时顺带监听任务更新，覆盖「区内接任务」复查（见头文件）；
	// 绑定在上报前做，上报引发的广播由 bReporting 挡住不递归。
	BindQuestUpdates(Quest);
	ReportedPlayers.Add(Player);
	bReporting = true;
	Quest->NotifyReached(LocationTag);
	bReporting = false;
	// 图鉴地点条目（v22 集成）：进区上报即解锁对应 ZONE_ 条目
	// （LocationTag 与图鉴地点 SourceId 同为八区 ZONE_ Id，未
	// 收录的标记静默无操作）。区内任务更新复查（bForce）同样
	// 走到这里，UnlockBySource 幂等不重复广播；开局营地另在
	// 主角 BeginPlay 补 ZONE_CAMP，不依赖本触发器先行上报。
	if (Player->Codex)
	{
		Player->Codex->UnlockBySource(ELDCodexCategory::Location, LocationTag);
	}
	if (bBroadcastArrival)
	{
		OnReached.Broadcast(LocationTag); // 蓝图接区域名提示/音效
	}
	return true;
}

void ALDReachTrigger::BindQuestUpdates(ULDQuestComponent* Quest)
{
	if (!Quest || BoundQuest.Get() == Quest) return;
	UnbindQuestUpdates(); // 换玩家/组件时先解绑旧的，不重复监听
	Quest->OnQuestUpdated.AddDynamic(
		this, &ALDReachTrigger::HandleQuestUpdated);
	BoundQuest = Quest;
}

void ALDReachTrigger::UnbindQuestUpdates()
{
	if (ULDQuestComponent* Quest = BoundQuest.Get())
	{
		Quest->OnQuestUpdated.RemoveDynamic(
			this, &ALDReachTrigger::HandleQuestUpdated);
	}
	BoundQuest.Reset();
}

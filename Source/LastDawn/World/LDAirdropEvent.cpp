#include "World/LDAirdropEvent.h"
#include "Components/BoxComponent.h"
#include "Components/SceneComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/StaticMesh.h"
#include "Engine/World.h"
#include "GameFramework/Pawn.h"
#include "Kismet/GameplayStatics.h"
#include "LDDayNightCycle.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "TimerManager.h"

DEFINE_LOG_CATEGORY_STATIC(LogLDAirdropEvent, Log, All);

namespace
{
// 拼装件下标（构造期按此挂组，EnsureVisuals/RefreshPhaseVisuals
// 按此定形显隐）：0~10 箱体组，11~12 标记组，13~17 烟雾组
constexpr int32 PartCrateBody = 0;
constexpr int32 PartCrateLid = 1;
constexpr int32 PartParachute = 6;
constexpr int32 PartChuteLineFirst = 7;  // 7~10 伞绳
constexpr int32 PartChuteLineLast = 10;
constexpr int32 PartMarkerFirst = 11;    // 11~12 地面标记
constexpr int32 PartSmokeFirst = 13;     // 13~17 信号烟雾团
constexpr int32 PartSmokeCount = 5;
constexpr int32 PartTotal = 18;

// 视觉步进间隔：下降期 0.1s 一步保平滑，其余阶段 0.5s
// 一拍只脉动烟雾/标记。待机期不起此定时器（零常驻开销）
constexpr float DescentStepSeconds = 0.1f;
constexpr float AmbientStepSeconds = 0.5f;
// 搜空后留给玩家看清开盖空箱的收尾延迟
constexpr float LootedFinishDelaySeconds = 2.5f;

// 占位拼装色（灰黄低饱和末世色，信号橙是唯一高饱和色、
// 专供远距离辨识；FColor 为 sRGB，构造 FLinearColor 时转
// 线性，与 LDScavengePoint 占位色同口径）
FLinearColor OliveColor() { return FLinearColor(FColor(96, 102, 72)); }     // 军绿箱体
FLinearColor WoodColor() { return FLinearColor(FColor(112, 88, 60)); }      // 旧木箱盖
FLinearColor DarkMetalColor() { return FLinearColor(FColor(74, 70, 66)); }  // 绑带/伞绳
FLinearColor CrossColor() { return FLinearColor(FColor(140, 52, 44)); }     // 暗红十字标
FLinearColor ChuteColor() { return FLinearColor(FColor(168, 84, 52)); }     // 伞盖赭橙（做旧）
FLinearColor SignalColor() { return FLinearColor(FColor(196, 96, 40)); }    // 信号橙标记
FLinearColor SignalInnerColor() { return FLinearColor(FColor(190, 150, 70)); } // 标记内圈土黄
FLinearColor SmokeColor() { return FLinearColor(FColor(176, 104, 64)); }    // 橙灰信号烟

FLDAirdropLootEntry Row(const TCHAR* ItemId, float Chance01,
	int32 MinCount, int32 MaxCount)
{
	FLDAirdropLootEntry Entry;
	Entry.ItemId = FName(ItemId);
	Entry.Chance01 = Chance01;
	Entry.MinCount = MinCount;
	Entry.MaxCount = MaxCount;
	return Entry;
}

// 同世界单例守卫：已认领调度权的实例（弱指针，销毁自动
// 失效）。误摆第二个 ALDAirdropEvent 时它认领失败停用，
// 保证同屏最多一轮空投；主实例被删后副实例不会自动接管
// （删掉多余的那个、只留一个，见 Docs/AirdropEvent.md）
TWeakObjectPtr<ALDAirdropEvent> GPrimaryAirdrop;
} // namespace

ALDAirdropEvent::ALDAirdropEvent()
{
	PrimaryActorTick.bCanEverTick = false; // 手机架构：定时器驱动，不开 Tick

	Root = CreateDefaultSubobject<USceneComponent>(TEXT("Root"));
	RootComponent = Root;
	CrateGroup = CreateDefaultSubobject<USceneComponent>(TEXT("CrateGroup"));
	CrateGroup->SetupAttachment(Root);
	MarkerGroup = CreateDefaultSubobject<USceneComponent>(TEXT("MarkerGroup"));
	MarkerGroup->SetupAttachment(Root);
	SmokeGroup = CreateDefaultSubobject<USceneComponent>(TEXT("SmokeGroup"));
	SmokeGroup->SetupAttachment(Root);

	// 拼装件池：18 件（箱体组 11 + 标记 2 + 烟雾 5），
	// BeginPlay 定形染色。无碰撞不投阴影，交互靠 HitBox
	for (int32 i = 0; i < PartTotal; ++i)
	{
		UStaticMeshComponent* Part = CreateDefaultSubobject<UStaticMeshComponent>(
			*FString::Printf(TEXT("Part%d"), i));
		USceneComponent* Parent = CrateGroup;
		if (i >= PartSmokeFirst)
		{
			Parent = SmokeGroup;
		}
		else if (i >= PartMarkerFirst)
		{
			Parent = MarkerGroup;
		}
		Part->SetupAttachment(Parent);
		Part->SetCollisionEnabled(ECollisionEnabled::NoCollision);
		Part->SetCastShadow(false); // 默认均衡档阴影预算留给建筑/角色
		Part->SetMobility(EComponentMobility::Movable); // 下降/脉动需 Movable
		Parts.Add(Part);
	}
	PartTintMaterials.SetNum(Parts.Num());

	HitBox = CreateDefaultSubobject<UBoxComponent>(TEXT("HitBox"));
	HitBox->SetupAttachment(CrateGroup); // 随箱下降，落地后罩住箱体
	HitBox->InitBoxExtent(FVector(85.f, 85.f, 60.f));
	HitBox->SetRelativeLocation(FVector(0.f, 0.f, 55.f));
	// 待机/预警期关碰撞（RefreshPhaseVisuals 按阶段开关）；
	// 响应口径同搜刮点：Visibility 供射线命中、Pawn 防穿，
	// 不挡感染者/战斗射线（不是掩体）
	HitBox->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	HitBox->SetCollisionObjectType(ECC_WorldStatic);
	HitBox->SetCollisionResponseToAllChannels(ECR_Ignore);
	HitBox->SetCollisionResponseToChannel(ECC_Visibility, ECR_Block);
	HitBox->SetCollisionResponseToChannel(ECC_Pawn, ECR_Block);
}

void ALDAirdropEvent::BeginPlay()
{
	Super::BeginPlay();
	EnsureVisuals();
	if (Parts.IsValidIndex(PartCrateLid) && Parts[PartCrateLid])
	{
		LidClosedTransform = Parts[PartCrateLid]->GetRelativeTransform();
	}
	// 待机隐藏：摆放位置只是编辑器里找得到它的锚点，事件
	// 触发时瞬移到落点，不占用关卡空间
	SetActorHiddenInGame(true);
	RefreshPhaseVisuals();

	if (ALDAirdropEvent* Existing = GPrimaryAirdrop.Get())
	{
		if (Existing != this && Existing->GetWorld() == GetWorld())
		{
			UE_LOG(LogLDAirdropEvent, Warning,
				TEXT("空投事件 %s 与已认领的 %s 重复，只保留先认领的一个调度（同屏最多一轮）；请在关卡里删掉多余的 ALDAirdropEvent"),
				*GetName(), *Existing->GetName());
			return; // 副实例停用：不排期、ForceStartEventNow 亦拒绝
		}
	}
	GPrimaryAirdrop = this;
	bIsPrimaryInstance = true;

	if (bEnabled)
	{
		const float FirstDelay = FMath::FRandRange(
			FMath::Max(0.f, FirstDelayMinSeconds),
			FMath::Max(FirstDelayMinSeconds, FirstDelayMaxSeconds));
		ScheduleNextDrop(FirstDelay);
	}
}

void ALDAirdropEvent::EndPlay(const EEndPlayReason::Type EndPlayReason)
{
	GetWorldTimerManager().ClearTimer(ScheduleTimer);
	GetWorldTimerManager().ClearTimer(WarningTimer);
	GetWorldTimerManager().ClearTimer(ExpiryTimer);
	GetWorldTimerManager().ClearTimer(FinishTimer);
	GetWorldTimerManager().ClearTimer(VisualTimer);
	if (GPrimaryAirdrop.Get() == this)
	{
		GPrimaryAirdrop.Reset();
	}
	Super::EndPlay(EndPlayReason);
}

bool ALDAirdropEvent::Interact(AActor* Interactor)
{
	if (Phase != ELDAirdropPhase::Landed || !HasLoot())
	{
		return false; // 未落地/已搜空，状态看 GetInteractPrompt
	}
	AActor* Who = Interactor;
	if (!Who)
	{
		Who = UGameplayStatics::GetPlayerPawn(this, 0);
	}
	if (!Who)
	{
		return false;
	}
	if (FVector::Dist2D(Who->GetActorLocation(), GetActorLocation()) > InteractRange)
	{
		return false; // 与搜刮点/NPC Interact 同口径：距离校验在被交互方
	}
	if (OnLootRequested.IsBound())
	{
		// 集成方逐项查背包容量入包后回调 ConsumeLoot；满包
		// 装不下的剩余留在箱里不吞（见委托注释）
		OnLootRequested.Broadcast(this, Who);
		return true;
	}
	// 无监听不做免费兜底：搜刮必须入包，本类不碰背包（主角
	// Interact 分支已绑委托，正常玩法走不到这里）
	return false;
}

FText ALDAirdropEvent::GetInteractPrompt() const
{
	switch (Phase)
	{
	case ELDAirdropPhase::Warning:
		return FText::FromString(TEXT("空投补给即将落下，看橙色烟雾"));
	case ELDAirdropPhase::Descending:
		return FText::FromString(TEXT("空投补给正在降落"));
	case ELDAirdropPhase::Landed:
		return FText::FromString(HasLoot()
			? TEXT("搜刮空投补给箱")
			: TEXT("空投补给箱已搜空"));
	case ELDAirdropPhase::Idle:
	default:
		return FText::FromString(TEXT("空投补给"));
	}
}

float ALDAirdropEvent::GetSecondsUntilNextDrop() const
{
	if (Phase != ELDAirdropPhase::Idle)
	{
		return 0.f;
	}
	// 定时器未激活（bEnabled=false/副实例）返回负值，钳到 0
	return FMath::Max(0.f,
		GetWorldTimerManager().GetTimerRemaining(ScheduleTimer));
}

float ALDAirdropEvent::GetLandedRemainingSeconds() const
{
	if (Phase != ELDAirdropPhase::Landed)
	{
		return 0.f;
	}
	return FMath::Max(0.f,
		GetWorldTimerManager().GetTimerRemaining(ExpiryTimer));
}

int32 ALDAirdropEvent::ConsumeLoot(FName ItemId, int32 Count)
{
	if (Phase != ELDAirdropPhase::Landed || ItemId.IsNone() || Count <= 0)
	{
		return 0;
	}
	int32 Removed = 0;
	for (int32 i = 0; i < RemainingLoot.Num(); ++i)
	{
		if (RemainingLoot[i].ItemId != ItemId)
		{
			continue;
		}
		Removed = FMath::Min(RemainingLoot[i].Count, Count);
		RemainingLoot[i].Count -= Removed;
		if (RemainingLoot[i].Count <= 0)
		{
			RemainingLoot.RemoveAt(i);
		}
		break;
	}
	if (Removed <= 0)
	{
		return 0; // 箱内无此物：集成方入包与扣除对不上时不假扣
	}
	if (!HasLoot())
	{
		// 搜空：先广播 OnLootEmptied（成就「天降补给」事件
		// 源；每轮只到这里一次——扣空后 RemainingLoot 为空，
		// 后续 ConsumeLoot 在上方 Removed<=0 处返回；满包
		// 部分扣除走不到这里、超时消失不经本函数，均不
		// 广播）。广播在集成方逐项扣除循环内，监听方只应
		// 做轻量转发（成就 TryUnlock），不要在此再调
		// ConsumeLoot/Interact 改箱内状态。
		OnLootEmptied.Broadcast(this);
		// 掀盖示意、停落地超时（防搜空后又报超时
		// 消失），短延迟收尾排下一轮
		if (Parts.IsValidIndex(PartCrateLid) && Parts[PartCrateLid])
		{
			FTransform Open = LidClosedTransform;
			Open.SetRotation(FRotator(-55.f, 0.f, 0.f).Quaternion()
				* LidClosedTransform.GetRotation());
			Parts[PartCrateLid]->SetRelativeTransform(Open);
		}
		GetWorldTimerManager().ClearTimer(ExpiryTimer);
		GetWorldTimerManager().SetTimer(FinishTimer, this,
			&ALDAirdropEvent::HandleLootedFinish,
			LootedFinishDelaySeconds, /*bLoop=*/false);
	}
	// 不标存档脏：空投是瞬时事件不进存档（见类注释），
	// 已入包物资由背包侧标脏落盘
	return Removed;
}

bool ALDAirdropEvent::ForceStartEventNow()
{
	if (!bEnabled || !bIsPrimaryInstance || IsActive())
	{
		return false;
	}
	GetWorldTimerManager().ClearTimer(ScheduleTimer);
	if (BeginEvent())
	{
		return true;
	}
	// 选点失败（无玩家等）：按顺延重试恢复正常排期，
	// 不让一次调试调用把事件系统停掉
	ScheduleNextDrop(FMath::Max(1.f, RetryDelaySeconds));
	return false;
}

TArray<FLDAirdropLootEntry> ALDAirdropEvent::DefaultLootTable()
{
	// 全部 Id 已核对物品表登记（Systems/LDItemTypes.cpp
	// DefaultDefs）；概率/数量为骨架值待真机手玩调。丰厚
	// 度高于补给箱搜刮点（限时+赶路的回报）：食水必出、
	// 弹药/医疗高概率、配件低概率、汽油桶 30% 补燃料线。
	// 全中时总负重偏高（废铁/汽油桶），满包留剩余、超时
	// 消失是预期取舍，预警文案已提示限时
	return {
		Row(TEXT("CookedFood"), 1.f, 1, 2),
		Row(TEXT("CleanWater"), 1.f, 2, 3),
		Row(TEXT("Bandage"), 0.90f, 2, 3),
		Row(TEXT("Ammo_556"), 0.65f, 10, 24),
		Row(TEXT("Ammo_9mm"), 0.55f, 8, 18),
		Row(TEXT("Ammo_12g"), 0.40f, 4, 8),
		Row(TEXT("DisinfectantBandage"), 0.50f, 1, 2),
		Row(TEXT("AntiInfectionSerum"), 0.35f, 1, 1),
		Row(TEXT("AntiRadPill"), 0.25f, 1, 2),
		Row(TEXT("GasCan"), 0.30f, 1, 1),
		Row(TEXT("OldCoin"), 0.60f, 8, 20),
		Row(TEXT("Scrap"), 0.65f, 5, 10),
		Row(TEXT("ExtendedMag"), 0.16f, 1, 1),
		Row(TEXT("RedDotSight"), 0.13f, 1, 1),
		Row(TEXT("Suppressor"), 0.09f, 1, 1),
		Row(TEXT("Scope4x"), 0.05f, 1, 1),
		Row(TEXT("DrumMag"), 0.04f, 1, 1),
		// 狙击线（2027-01-01）：长夜狙击步枪 3% 整枪（空投是
		// 野外最稀有来源，常规走工作台自制/游商限量），
		// 7.62 狙击弹 35% 出 3~8 发（有枪没弹时空投能补弹；
		// 两件均已登记物品表尾部，见 LDItemTypes.cpp）。
		Row(TEXT("Ammo_762"), 0.35f, 3, 8),
		Row(TEXT("SniperRifle"), 0.03f, 1, 1),
	};
}

void ALDAirdropEvent::ScheduleNextDrop(float DelaySeconds)
{
	if (!bEnabled || !bIsPrimaryInstance || IsActive())
	{
		return;
	}
	GetWorldTimerManager().SetTimer(ScheduleTimer, this,
		&ALDAirdropEvent::HandleScheduleDue,
		FMath::Max(0.1f, DelaySeconds), /*bLoop=*/false);
}

void ALDAirdropEvent::HandleScheduleDue()
{
	if (!bEnabled || !bIsPrimaryInstance || IsActive())
	{
		return;
	}
	ALDDayNightCycle* DayNightSys = ResolveDayNight();
	if (!DayNightSys)
	{
		// 无昼夜系统不猜白天：顺延重试（警告只发一次，见
		// ResolveDayNight），关卡补上昼夜系统后自动恢复
		ScheduleNextDrop(FMath::Max(1.f, RetryDelaySeconds));
		return;
	}
	if (DayNightSys->IsNight())
	{
		// 夜里不新投：短重试等到白天，不重掷整段间隔
		ScheduleNextDrop(FMath::Max(1.f, RetryDelaySeconds));
		return;
	}
	if (!BeginEvent())
	{
		// 无玩家/选点失败：顺延重试，本轮不作废
		ScheduleNextDrop(FMath::Max(1.f, RetryDelaySeconds));
	}
}

bool ALDAirdropEvent::BeginEvent()
{
	APawn* PlayerPawn = UGameplayStatics::GetPlayerPawn(this, 0);
	if (!PlayerPawn)
	{
		return false;
	}
	FVector DropLocation;
	if (!PickDropLocation(PlayerPawn->GetActorLocation(), DropLocation))
	{
		return false;
	}
	RollLoot();
	DropDistanceMeters = FVector::Dist2D(
		PlayerPawn->GetActorLocation(), DropLocation) / 100.f;
	DescentElapsedSeconds = 0.f;
	VisualPhaseSeconds = 0.f;
	// 瞬移到落点地面点，随机朝向；箱体组先抬到下降高度
	// 并在预警期整组隐藏（标记+烟雾先行）
	SetActorLocation(DropLocation, /*bSweep=*/false, nullptr,
		ETeleportType::TeleportPhysics);
	SetActorRotation(FRotator(0.f, FMath::FRandRange(0.f, 360.f), 0.f));
	if (CrateGroup)
	{
		CrateGroup->SetRelativeLocation(FVector(0.f, 0.f, DropHeight));
		CrateGroup->SetRelativeRotation(FRotator::ZeroRotator);
	}
	if (Parts.IsValidIndex(PartCrateLid) && Parts[PartCrateLid])
	{
		Parts[PartCrateLid]->SetRelativeTransform(LidClosedTransform);
	}
	SetActorHiddenInGame(false);
	SetPhase(ELDAirdropPhase::Warning);
	BroadcastMessage(FText::FromString(FString::Printf(
		TEXT("空投补给即将落下：约 %d 米外橙色烟雾处"),
		FMath::RoundToInt(DropDistanceMeters))));

	if (WarningSeconds <= 0.f)
	{
		HandleWarningFinished();
	}
	else
	{
		GetWorldTimerManager().SetTimer(WarningTimer, this,
			&ALDAirdropEvent::HandleWarningFinished,
			WarningSeconds, /*bLoop=*/false);
		GetWorldTimerManager().SetTimer(VisualTimer, this,
			&ALDAirdropEvent::VisualStep,
			AmbientStepSeconds, /*bLoop=*/true);
	}
	return true;
}

bool ALDAirdropEvent::PickDropLocation(const FVector& PlayerLocation,
	FVector& OutLocation) const
{
	UWorld* World = GetWorld();
	if (!World)
	{
		return false;
	}
	const float RingMin = FMath::Max(0.f, DropRingMin);
	const float RingMax = FMath::Max(RingMin, DropRingMax);
	// 玩家脚下高度近似：Pawn 位置在胶囊中心（半高 96cm），
	// 射线无命中时以此为地面（平地骨架关卡口径）
	const float PlayerGroundZ = PlayerLocation.Z - 96.f;
	for (int32 Attempt = 0; Attempt < 12; ++Attempt)
	{
		const float Angle = FMath::FRandRange(0.f, 2.f * PI);
		const float Radius = FMath::FRandRange(RingMin, RingMax);
		const FVector CandidateXY = PlayerLocation + FVector(
			FMath::Cos(Angle) * Radius, FMath::Sin(Angle) * Radius, 0.f);
		// 避开营地安全区（口径同刷怪导演：落点不进安全圆，
		// 逼玩家出营地奔波，不在家门口白捡）
		if (FVector::Dist2D(CandidateXY, CampCenter) < CampSafeRadius)
		{
			continue;
		}
		// 地面射线：自玩家高度上下各 60m 找地面。命中陡坡
		// （法线太斜）或高差过大（屋顶/悬崖/深谷）换点；
		// 无命中退回玩家脚下高度，不因骨架地面无碰撞就
		// 整轮作废
		const FVector TraceStart(CandidateXY.X, CandidateXY.Y,
			PlayerLocation.Z + 6000.f);
		const FVector TraceEnd(CandidateXY.X, CandidateXY.Y,
			PlayerLocation.Z - 6000.f);
		FHitResult Hit;
		FCollisionQueryParams Params;
		Params.AddIgnoredActor(this);
		if (World->LineTraceSingleByChannel(Hit, TraceStart, TraceEnd,
				ECC_Visibility, Params))
		{
			if (Hit.ImpactNormal.Z < 0.55f
				|| FMath::Abs(Hit.Location.Z - PlayerGroundZ) > 1500.f)
			{
				continue;
			}
			OutLocation = Hit.Location;
		}
		else
		{
			OutLocation = FVector(CandidateXY.X, CandidateXY.Y,
				PlayerGroundZ);
		}
		return true;
	}
	return false; // 12 次都落在安全区/陡坡：调用方顺延重试换角度
}

void ALDAirdropEvent::HandleWarningFinished()
{
	if (Phase != ELDAirdropPhase::Warning)
	{
		return;
	}
	DescentElapsedSeconds = 0.f;
	SetPhase(ELDAirdropPhase::Descending);
	// 下降步进提频到 0.1s（仅下降期，落地即降回 0.5s）
	GetWorldTimerManager().SetTimer(VisualTimer, this,
		&ALDAirdropEvent::VisualStep,
		DescentStepSeconds, /*bLoop=*/true);
}

void ALDAirdropEvent::HandleLanded()
{
	if (Phase != ELDAirdropPhase::Descending)
	{
		return;
	}
	if (CrateGroup)
	{
		CrateGroup->SetRelativeLocation(FVector::ZeroVector);
		CrateGroup->SetRelativeRotation(FRotator::ZeroRotator);
	}
	SetPhase(ELDAirdropPhase::Landed);
	BroadcastMessage(FText::FromString(
		TEXT("空投补给已落地，跟着橙色烟雾去搜刮，超时将消失")));
	GetWorldTimerManager().SetTimer(ExpiryTimer, this,
		&ALDAirdropEvent::HandleLandedExpired,
		FMath::Max(1.f, LandedSeconds), /*bLoop=*/false);
	// 烟雾脉动降回低频（落地后只需指引，不需平滑动画）
	GetWorldTimerManager().SetTimer(VisualTimer, this,
		&ALDAirdropEvent::VisualStep,
		AmbientStepSeconds, /*bLoop=*/true);
}

void ALDAirdropEvent::HandleLandedExpired()
{
	if (Phase != ELDAirdropPhase::Landed)
	{
		return;
	}
	BroadcastMessage(FText::FromString(
		TEXT("空投补给超时消失，未拿的物资没了")));
	FinishEvent();
}

void ALDAirdropEvent::HandleLootedFinish()
{
	if (Phase != ELDAirdropPhase::Landed)
	{
		return;
	}
	FinishEvent(); // 搜刮汇总 Toast 已由集成方发出，不再补消息
}

void ALDAirdropEvent::FinishEvent()
{
	GetWorldTimerManager().ClearTimer(WarningTimer);
	GetWorldTimerManager().ClearTimer(ExpiryTimer);
	GetWorldTimerManager().ClearTimer(FinishTimer);
	GetWorldTimerManager().ClearTimer(VisualTimer);
	RemainingLoot.Reset();
	SetPhase(ELDAirdropPhase::Idle);
	SetActorHiddenInGame(true);
	if (bEnabled && bIsPrimaryInstance)
	{
		const float Interval = FMath::FRandRange(
			FMath::Max(0.f, IntervalMinSeconds),
			FMath::Max(IntervalMinSeconds, IntervalMaxSeconds));
		ScheduleNextDrop(Interval);
	}
}

void ALDAirdropEvent::SetPhase(ELDAirdropPhase NewPhase)
{
	Phase = NewPhase;
	RefreshPhaseVisuals();
	OnPhaseChanged.Broadcast(this, Phase);
}

void ALDAirdropEvent::BroadcastMessage(const FText& Message)
{
	if (OnAirdropMessage.IsBound())
	{
		OnAirdropMessage.Broadcast(this, Message);
	}
	else
	{
		// 集成未接线时消息落日志：全流程可见，不静默吞掉
		UE_LOG(LogLDAirdropEvent, Display, TEXT("%s"),
			*Message.ToString());
	}
}

void ALDAirdropEvent::VisualStep()
{
	const float StepSeconds = (Phase == ELDAirdropPhase::Descending)
		? DescentStepSeconds : AmbientStepSeconds;
	VisualPhaseSeconds += StepSeconds;

	// 信号烟雾：5 团错相循环上升（地面至约 12m 高），
	// 越升越大越淡（靠缩放示意，无透明材质不硬做 alpha）；
	// 预警/下降/落地全程冒烟，远处先看到烟柱再看到箱子
	for (int32 i = 0; i < PartSmokeCount; ++i)
	{
		const int32 Index = PartSmokeFirst + i;
		if (!Parts.IsValidIndex(Index) || !Parts[Index])
		{
			continue;
		}
		const float Cycle = FMath::Fmod(
			VisualPhaseSeconds * 0.14f
				+ static_cast<float>(i) / PartSmokeCount, 1.f);
		const float Height = 80.f + Cycle * 1100.f;
		const float Scale = FMath::Lerp(0.9f, 2.6f, Cycle);
		const float Drift = FMath::Sin(
			VisualPhaseSeconds * 0.7f + i * 1.3f) * 40.f * Cycle;
		Parts[Index]->SetRelativeLocation(FVector(Drift, Drift * 0.6f, Height));
		Parts[Index]->SetRelativeScale3D(FVector(Scale, Scale, Scale * 0.8f));
	}
	// 地面标记呼吸缩放（预警/下降期；落地后标记已隐藏，
	// 缩放无-op 也无害）
	if (MarkerGroup)
	{
		const float Pulse = 1.f + 0.06f
			* FMath::Sin(VisualPhaseSeconds * 2.4f);
		MarkerGroup->SetRelativeScale3D(FVector(Pulse, Pulse, 1.f));
	}

	if (Phase != ELDAirdropPhase::Descending)
	{
		return;
	}
	DescentElapsedSeconds += DescentStepSeconds;
	const float Alpha = FMath::Clamp(
		DescentElapsedSeconds / FMath::Max(0.1f, DescentSeconds),
		0.f, 1.f);
	if (CrateGroup)
	{
		// 挂伞缓降+轻微摆动（横向漂移随高度减小，落地对准
		// 标记中心，不落到标记外让玩家找箱子）
		const float Height = DropHeight * (1.f - Alpha);
		const float Sway = (1.f - Alpha) * 60.f;
		CrateGroup->SetRelativeLocation(FVector(
			FMath::Sin(DescentElapsedSeconds * 0.9f) * Sway,
			FMath::Cos(DescentElapsedSeconds * 0.7f) * Sway,
			Height));
		CrateGroup->SetRelativeRotation(FRotator(
			FMath::Cos(DescentElapsedSeconds * 0.7f) * 3.f * (1.f - Alpha),
			0.f,
			FMath::Sin(DescentElapsedSeconds * 0.9f) * 4.f * (1.f - Alpha)));
	}
	if (Alpha >= 1.f)
	{
		HandleLanded();
	}
}

void ALDAirdropEvent::RefreshPhaseVisuals()
{
	const bool bWarning = Phase == ELDAirdropPhase::Warning;
	const bool bDescending = Phase == ELDAirdropPhase::Descending;
	const bool bLanded = Phase == ELDAirdropPhase::Landed;
	if (CrateGroup)
	{
		// 预警期箱体未出现（只有标记+烟雾），下降/落地显示
		CrateGroup->SetVisibility(bDescending || bLanded,
			/*bPropagateToChildren=*/true);
	}
	if (MarkerGroup)
	{
		// 落地后标记隐藏，指引改由烟雾承担（标记圆盘留在
		// 箱下会显得像传送点）
		MarkerGroup->SetVisibility(bWarning || bDescending,
			/*bPropagateToChildren=*/true);
	}
	if (SmokeGroup)
	{
		SmokeGroup->SetVisibility(bWarning || bDescending || bLanded,
			/*bPropagateToChildren=*/true);
	}
	// 伞盖/伞绳只在下降期显示：落地后伞塌在一旁的姿态
	// 占位拼装表达不清，直接隐藏（箱体本体不受影响）
	for (int32 i = PartParachute; i <= PartChuteLineLast; ++i)
	{
		if (Parts.IsValidIndex(i) && Parts[i])
		{
			Parts[i]->SetVisibility(bDescending);
		}
	}
	if (HitBox)
	{
		// 下降期开启供射线命中回提示文案；待机/预警关闭，
		// 不挡玩家走动与射线（标记/烟雾本就无碰撞）
		HitBox->SetCollisionEnabled(
			(bDescending || bLanded)
				? ECollisionEnabled::QueryOnly
				: ECollisionEnabled::NoCollision);
	}
}

void ALDAirdropEvent::RollLoot()
{
	const TArray<FLDAirdropLootEntry> Table =
		LootTable.IsEmpty() ? DefaultLootTable() : LootTable;
	RemainingLoot.Reset();
	for (const FLDAirdropLootEntry& Entry : Table)
	{
		if (Entry.ItemId.IsNone()
			|| !LDItems::FindDef(Entry.ItemId, nullptr))
		{
			UE_LOG(LogLDAirdropEvent, Warning,
				TEXT("空投掉落表物品 %s 未在物品表登记，跳过该行"),
				*Entry.ItemId.ToString());
			continue;
		}
		if (FMath::FRand() > FMath::Clamp(Entry.Chance01, 0.f, 1.f))
		{
			continue;
		}
		const int32 MinCount = FMath::Max(Entry.MinCount, 1);
		const int32 MaxCount = FMath::Max(Entry.MaxCount, MinCount);
		const int32 Count = FMath::RandRange(MinCount, MaxCount);
		bool bMerged = false;
		for (FLDItemAmount& Existing : RemainingLoot)
		{
			if (Existing.ItemId == Entry.ItemId)
			{
				Existing.Count += Count;
				bMerged = true;
				break;
			}
		}
		if (!bMerged)
		{
			RemainingLoot.Add(FLDItemAmount(Entry.ItemId, Count));
		}
	}
	if (RemainingLoot.IsEmpty())
	{
		// 保底：概率表全没掷中也不空投一轮空箱，取表内首个
		// 合法行的 MinCount；整表无合法行（配置错误）给废铁
		// 兜底并报错（口径同搜刮点 RollLoot）
		for (const FLDAirdropLootEntry& Entry : Table)
		{
			if (!Entry.ItemId.IsNone()
				&& LDItems::FindDef(Entry.ItemId, nullptr))
			{
				RemainingLoot.Add(FLDItemAmount(Entry.ItemId,
					FMath::Max(Entry.MinCount, 1)));
				return;
			}
		}
		UE_LOG(LogLDAirdropEvent, Error,
			TEXT("空投掉落表无合法物品行，保底废铁 x5；请检查 LootTable 配置"));
		RemainingLoot.Add(FLDItemAmount(LDItems::ScrapItemId(), 5));
	}
}

ALDDayNightCycle* ALDAirdropEvent::ResolveDayNight()
{
	if (ALDDayNightCycle* Cached = DayNight.Get())
	{
		return Cached;
	}
	// 只在未缓存/已失效时全图找一次（关卡昼夜单例）；找到后
	// 弱引用缓存，之后每次排期到时只读 IsNight 不扫描
	ALDDayNightCycle* Found = Cast<ALDDayNightCycle>(
		UGameplayStatics::GetActorOfClass(this,
			ALDDayNightCycle::StaticClass()));
	DayNight = Found;
	if (!Found && !bDayNightMissingWarned)
	{
		bDayNightMissingWarned = true;
		UE_LOG(LogLDAirdropEvent, Warning,
			TEXT("空投事件 %s 找不到 ALDDayNightCycle，不猜白天、顺延重试；请确认关卡已摆昼夜系统（create_main_level.py 骨架自带）"),
			*GetName());
	}
	return Found;
}

void ALDAirdropEvent::EnsureVisuals()
{
	// 引擎基础形拼装（Cube/Cylinder/Sphere 100cm 边长）。
	// 蓝图已给拼装件指定网格时不覆盖该件（只补缺失的）；
	// 加载失败静默（数值照常运转，HitBox 仍可交互）。
	UStaticMesh* Cube = LoadObject<UStaticMesh>(
		nullptr, TEXT("/Engine/BasicShapes/Cube.Cube"));
	UStaticMesh* Cylinder = LoadObject<UStaticMesh>(
		nullptr, TEXT("/Engine/BasicShapes/Cylinder.Cylinder"));
	UStaticMesh* Sphere = LoadObject<UStaticMesh>(
		nullptr, TEXT("/Engine/BasicShapes/Sphere.Sphere"));

	auto SetupPart = [this](int32 Index, UStaticMesh* Mesh,
		const FVector& Scale, const FVector& Location,
		const FRotator& Rotation, const FLinearColor& Color)
	{
		if (!Parts.IsValidIndex(Index) || !Parts[Index])
		{
			return;
		}
		UStaticMeshComponent* Part = Parts[Index];
		if (Part->GetStaticMesh())
		{
			return; // 蓝图/关卡已指定正式网格：以其为准
		}
		if (!Mesh)
		{
			Part->SetVisibility(false);
			return;
		}
		Part->SetStaticMesh(Mesh);
		Part->SetRelativeScale3D(Scale);
		Part->SetRelativeLocation(Location);
		Part->SetRelativeRotation(Rotation);
		Part->SetVisibility(true);
		ApplyPlaceholderTint(PartTintMaterials[Index], Part, Color);
	};

	// 箱体组：军绿箱体+旧木箱盖+双绑带+暗红十字标（+Y 面，
	// 与医疗柜同辨识口径）+伞盖+四伞绳。箱体底面贴 CrateGroup
	// 原点（落地即贴地），本地 +X 为箱体正面朝向
	SetupPart(PartCrateBody, Cube, FVector(1.3f, 1.3f, 0.9f),
		FVector(0.f, 0.f, 45.f), FRotator::ZeroRotator, OliveColor());
	SetupPart(PartCrateLid, Cube, FVector(1.36f, 1.36f, 0.18f),
		FVector(0.f, 0.f, 99.f), FRotator::ZeroRotator, WoodColor());
	SetupPart(2, Cube, FVector(1.34f, 0.2f, 0.94f),
		FVector(0.f, 0.f, 45.f), FRotator::ZeroRotator, DarkMetalColor());
	SetupPart(3, Cube, FVector(0.2f, 1.34f, 0.94f),
		FVector(0.f, 0.f, 45.f), FRotator::ZeroRotator, DarkMetalColor());
	SetupPart(4, Cube, FVector(0.16f, 0.06f, 0.56f),
		FVector(0.f, 67.f, 50.f), FRotator::ZeroRotator, CrossColor());
	SetupPart(5, Cube, FVector(0.56f, 0.06f, 0.16f),
		FVector(0.f, 67.f, 50.f), FRotator::ZeroRotator, CrossColor());
	// 伞盖：压扁球体示意张开的降落伞（赭橙做旧，非鲜艳
	// 网游色）；伞绳四根细杆自箱盖四角斜向伞盖边缘
	SetupPart(PartParachute, Sphere, FVector(3.0f, 3.0f, 1.0f),
		FVector(0.f, 0.f, 300.f), FRotator::ZeroRotator, ChuteColor());
	for (int32 i = 0; i < 4; ++i)
	{
		const float SignX = (i < 2) ? 1.f : -1.f;
		const float SignY = (i % 2 == 0) ? 1.f : -1.f;
		SetupPart(PartChuteLineFirst + i, Cube,
			FVector(0.04f, 0.04f, 2.0f),
			FVector(SignX * 80.f, SignY * 80.f, 200.f),
			FRotator(SignY * 18.f, 0.f, -SignX * 18.f),
			DarkMetalColor());
	}
	// 地面标记：信号橙大圆盘+土黄内圈（贴地薄片，预警期
	// 远处可见落点；无碰撞不挡路）
	SetupPart(11, Cylinder, FVector(6.f, 6.f, 0.08f),
		FVector(0.f, 0.f, 4.f), FRotator::ZeroRotator, SignalColor());
	SetupPart(12, Cylinder, FVector(3.6f, 3.6f, 0.1f),
		FVector(0.f, 0.f, 6.f), FRotator::ZeroRotator, SignalInnerColor());
	// 信号烟雾团：初始姿态只是占位，VisualStep 每拍按相位
	// 重算位置/缩放（循环上升）；蓝图换正式网格后动画照常
	for (int32 i = 0; i < PartSmokeCount; ++i)
	{
		SetupPart(PartSmokeFirst + i, Sphere,
			FVector(1.2f, 1.2f, 1.f),
			FVector(0.f, 0.f, 120.f + i * 200.f),
			FRotator::ZeroRotator, SmokeColor());
	}
}

void ALDAirdropEvent::ApplyPlaceholderTint(
	UMaterialInstanceDynamic*& Mid, UStaticMeshComponent* MeshComp,
	const FLinearColor& Color)
{
	if (!MeshComp)
	{
		return;
	}
	if (!Mid)
	{
		// 基础形自带 BasicShapeMaterial（Color 参数）；MID 只建
		// 一次缓存复用，不每拍新建材质（手机内存）
		Mid = MeshComp->CreateDynamicMaterialInstance(0);
	}
	if (Mid)
	{
		// 同名参数全写：BasicShapeMaterial 认 Color，带
		// BaseColor/Tint 参数的母材质也生效，无同名参数则无-op
		// （与 LDScavengePoint 占位色同口径）
		Mid->SetVectorParameterValue(TEXT("Color"), Color);
		Mid->SetVectorParameterValue(TEXT("BaseColor"), Color);
		Mid->SetVectorParameterValue(TEXT("Tint"), Color);
	}
}

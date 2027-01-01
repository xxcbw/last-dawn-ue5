#include "World/LDFastTravelSign.h"
#include "Combat/LDNightRaidManager.h"
#include "Components/BoxComponent.h"
#include "Components/SceneComponent.h"
#include "Components/SphereComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/StaticMesh.h"
#include "Engine/World.h"
#include "GameFramework/Character.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "Kismet/GameplayStatics.h"
#include "LDDayNightCycle.h"
#include "LDInfectedCharacter.h"
#include "LDPlayerCharacter.h"
#include "LDSurvivalComponent.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "Systems/LDInventoryComponent.h"
#include "Systems/LDItemTypes.h"
#include "Systems/LDSaveSubsystem.h"
#include "World/LDCompanionDog.h" // 伙伴犬随传（跟随态落到落点旁）

DEFINE_LOG_CATEGORY_STATIC(LogLDFastTravelSign, Log, All);

namespace
{
// 全局路牌注册表：SignId -> 弱指针（BeginPlay 注册/EndPlay 注销，
// 流式子关卡卸载后弱指针自动失效、查询时清理，不悬空）。
TMap<FName, TWeakObjectPtr<ALDFastTravelSign>>& SignRegistry()
{
	static TMap<FName, TWeakObjectPtr<ALDFastTravelSign>> Registry;
	return Registry;
}

// 全图共享已解锁集合（多牌共用一份，口径同床铺共享睡眠记录）。
TSet<FName>& UnlockedSignIds()
{
	static TSet<FName> Unlocked;
	return Unlocked;
}

// 占位染色（灰黄低饱和末世色，与床铺/工作台占位同口径，非白膜）：
// 木杆深褐灰；横板未解锁灰褐、已解锁暖赭黄（远看能分状态）；
// 指示牌暗橄榄、解锁后同转暖色。
const FLinearColor PostColor(0.23f, 0.18f, 0.13f);
const FLinearColor BoardLockedColor(0.36f, 0.31f, 0.24f);
const FLinearColor BoardUnlockedColor(0.62f, 0.44f, 0.18f);
const FLinearColor PointerLockedColor(0.27f, 0.30f, 0.19f);
const FLinearColor PointerUnlockedColor(0.55f, 0.40f, 0.16f);

UMaterialInstanceDynamic* ApplyPlaceholderBox(UStaticMeshComponent* Comp,
	const FVector& Scale, const FVector& Location, const FLinearColor& Color)
{
	if (!Comp || Comp->GetStaticMesh())
	{
		return nullptr; // 蓝图/关卡已指定正式网格：以其为准，不覆盖
	}
	UStaticMesh* Cube = LoadObject<UStaticMesh>(
		nullptr, TEXT("/Engine/BasicShapes/Cube.Cube"));
	if (!Cube)
	{
		return nullptr; // 引擎基础形缺失属打包异常，留空网格不崩
	}
	Comp->SetStaticMesh(Cube);
	Comp->SetRelativeScale3D(Scale); // Cube 边长 100cm
	Comp->SetRelativeLocation(Location);
	if (UMaterialInstanceDynamic* Mid = Comp->CreateDynamicMaterialInstance(0))
	{
		// 动态材质同名参数全写（与 LDWorkbench 占位染色同口径）
		Mid->SetVectorParameterValue(TEXT("Color"), Color);
		Mid->SetVectorParameterValue(TEXT("BaseColor"), Color);
		Mid->SetVectorParameterValue(TEXT("Tint"), Color);
		return Mid;
	}
	return nullptr;
}

void SetMaterialColor(UMaterialInstanceDynamic* Mid, const FLinearColor& Color)
{
	if (!Mid)
	{
		return;
	}
	Mid->SetVectorParameterValue(TEXT("Color"), Color);
	Mid->SetVectorParameterValue(TEXT("BaseColor"), Color);
	Mid->SetVectorParameterValue(TEXT("Tint"), Color);
}
} // namespace

ALDFastTravelSign::ALDFastTravelSign()
{
	PrimaryActorTick.bCanEverTick = false; // 手机架构：重叠事件驱动，不开 Tick

	Root = CreateDefaultSubobject<USceneComponent>(TEXT("Root"));
	RootComponent = Root;

	PostMesh = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("PostMesh"));
	PostMesh->SetupAttachment(Root);
	PostMesh->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	PostMesh->SetCastShadow(false); // 默认均衡档低开销，烘焙光为主

	BoardMesh = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("BoardMesh"));
	BoardMesh->SetupAttachment(Root);
	// 只供交互射线命中（Visibility 阻挡），不挡玩家移动/不参与物理
	BoardMesh->SetCollisionEnabled(ECollisionEnabled::QueryOnly);
	BoardMesh->SetCollisionObjectType(ECC_WorldStatic);
	BoardMesh->SetCollisionResponseToAllChannels(ECR_Ignore);
	BoardMesh->SetCollisionResponseToChannel(ECC_Visibility, ECR_Block);
	BoardMesh->SetCastShadow(false);

	PointerMesh = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("PointerMesh"));
	PointerMesh->SetupAttachment(Root);
	PointerMesh->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	PointerMesh->SetCastShadow(false);

	HitBox = CreateDefaultSubobject<UBoxComponent>(TEXT("HitBox"));
	HitBox->SetupAttachment(Root);
	HitBox->InitBoxExtent(FVector(40.f, 65.f, 115.f));
	HitBox->SetRelativeLocation(FVector(0.f, 0.f, 115.f));
	HitBox->SetCollisionEnabled(ECollisionEnabled::QueryOnly);
	HitBox->SetCollisionObjectType(ECC_WorldStatic);
	HitBox->SetCollisionResponseToAllChannels(ECR_Ignore);
	HitBox->SetCollisionResponseToChannel(ECC_Visibility, ECR_Block);
	HitBox->SetCollisionResponseToChannel(ECC_Pawn, ECR_Block);
	HitBox->SetCastShadow(false);

	UnlockSphere = CreateDefaultSubobject<USphereComponent>(TEXT("UnlockSphere"));
	UnlockSphere->SetupAttachment(Root);
	UnlockSphere->InitSphereRadius(UnlockRadius);
	// Trigger 配置：QueryOnly、与 Pawn 重叠、不挡移动不做物理模拟
	// （与 ALDReachTrigger 一致）
	UnlockSphere->SetCollisionProfileName(TEXT("Trigger"));
	UnlockSphere->SetGenerateOverlapEvents(true);
	UnlockSphere->SetCastShadow(false);

	GuardBlockMessage = FText::FromString(TEXT("现在还不能赶路。"));
}

void ALDFastTravelSign::OnConstruction(const FTransform& Transform)
{
	Super::OnConstruction(Transform);
	// 编辑器里改 UnlockRadius 后同步重叠球（运行时改属性不走这里，
	// 运行时请直接调 UnlockSphere->SetSphereRadius）
	if (UnlockSphere)
	{
		UnlockSphere->SetSphereRadius(UnlockRadius);
	}
}

void ALDFastTravelSign::BeginPlay()
{
	Super::BeginPlay();
	ResolvePlaceholderVisuals();
	RefreshVisualState(); // 读档已解锁的牌开局即暖色（Import 在前/在后都对齐）

	if (SignId.IsNone())
	{
		UE_LOG(LogLDFastTravelSign, Warning,
			TEXT("快速旅行路牌 %s 的 SignId 为空，不会注册/解锁，请在关卡里填唯一 Id（如 FT_RUIN）。"),
			*GetName());
	}
	else
	{
		TMap<FName, TWeakObjectPtr<ALDFastTravelSign>>& Registry = SignRegistry();
		ALDFastTravelSign* Existing = Registry.FindRef(SignId).Get();
		if (Existing && Existing != this)
		{
			// SignId 重复：先到者占册不覆盖，本牌仍可解锁/交互，
			// 但 TravelTo 按 Id 只认先到者——关卡里须改唯一
			UE_LOG(LogLDFastTravelSign, Warning,
				TEXT("快速旅行路牌 SignId 重复：%s（%s 与 %s），后到者不注册，请在关卡里改唯一。"),
				*SignId.ToString(), *Existing->GetName(), *GetName());
		}
		else
		{
			Registry.Add(SignId, this);
			bRegistered = true;
		}
	}

	if (UnlockSphere)
	{
		UnlockSphere->OnComponentBeginOverlap.AddDynamic(
			this, &ALDFastTravelSign::HandleUnlockBeginOverlap);
		// 玩家开局/读档/传送落点就站在球内时不会有新的
		// BeginOverlap，一次性补查（口径同 ALDReachTrigger）
		TArray<AActor*> Overlapping;
		UnlockSphere->GetOverlappingActors(Overlapping,
			ALDPlayerCharacter::StaticClass());
		if (Overlapping.Num() > 0)
		{
			Unlock();
		}
	}
}

void ALDFastTravelSign::EndPlay(const EEndPlayReason::Type EndPlayReason)
{
	if (bRegistered)
	{
		TMap<FName, TWeakObjectPtr<ALDFastTravelSign>>& Registry = SignRegistry();
		// 只删自己的注册项（重复 SignId 时不误删先到者）
		if (Registry.FindRef(SignId).Get() == this)
		{
			Registry.Remove(SignId);
		}
		bRegistered = false;
	}
	Super::EndPlay(EndPlayReason);
}

void ALDFastTravelSign::ResolvePlaceholderVisuals()
{
	// 木杆 14×14×190cm 立地、横板 8×120×48cm 挂杆上段（板面朝
	// +X，摆放脚本 yaw 朝营地即板面朝来路）、指示牌 6×70×26cm
	// 偏置下挂；正式网格在蓝图子类/关卡实例指定后自动跳过对应部件。
	ApplyPlaceholderBox(PostMesh, FVector(0.14f, 0.14f, 1.9f),
		FVector(0.f, 0.f, 95.f), PostColor);
	BoardMaterial = ApplyPlaceholderBox(BoardMesh, FVector(0.08f, 1.2f, 0.48f),
		FVector(6.f, 0.f, 158.f), BoardLockedColor);
	PointerMaterial = ApplyPlaceholderBox(PointerMesh, FVector(0.06f, 0.7f, 0.26f),
		FVector(5.f, 18.f, 112.f), PointerLockedColor);
}

void ALDFastTravelSign::RefreshVisualState()
{
	const bool bIsUnlocked = IsUnlocked();
	SetMaterialColor(BoardMaterial,
		bIsUnlocked ? BoardUnlockedColor : BoardLockedColor);
	SetMaterialColor(PointerMaterial,
		bIsUnlocked ? PointerUnlockedColor : PointerLockedColor);
}

void ALDFastTravelSign::NotifyMessage(const FString& Text)
{
	UE_LOG(LogLDFastTravelSign, Log, TEXT("%s"), *Text);
	OnTravelMessage.Broadcast(FText::FromString(Text));
}

bool ALDFastTravelSign::IsUnlocked() const
{
	return !SignId.IsNone() && UnlockedSignIds().Contains(SignId);
}

bool ALDFastTravelSign::Unlock()
{
	if (SignId.IsNone() || IsUnlocked())
	{
		return false;
	}
	UnlockedSignIds().Add(SignId);
	RefreshVisualState();
	ULDSaveSubsystem::MarkDirty(this); // 已解锁列表随自动存落盘（集成后）
	UE_LOG(LogLDFastTravelSign, Log, TEXT("路牌已解锁：%s（%s）。"),
		*SignId.ToString(), *DisplayName.ToString());
	OnSignUnlocked.Broadcast(this);
	NotifyMessage(FString::Printf(TEXT("已解锁路牌：%s，以后付旧世币就能从别的路牌赶来。"),
		*DisplayName.ToString()));
	return true;
}

void ALDFastTravelSign::HandleUnlockBeginOverlap(
	UPrimitiveComponent* /*OverlappedComponent*/, AActor* OtherActor,
	UPrimitiveComponent* /*OtherComp*/, int32 /*OtherBodyIndex*/,
	bool /*bFromSweep*/, const FHitResult& /*SweepResult*/)
{
	if (!Cast<ALDPlayerCharacter>(OtherActor))
	{
		return; // 只认主角，感染者/NPC 路过不解锁
	}
	Unlock();
}

bool ALDFastTravelSign::Interact(AActor* Interactor)
{
	if (!Interactor)
	{
		return false;
	}
	if (FVector::Dist2D(Interactor->GetActorLocation(), GetActorLocation())
		> InteractRange)
	{
		return false; // 距离外静默（射线分支已近距命中才转发到这里）
	}
	const ULDSurvivalComponent* Survival =
		Interactor->FindComponentByClass<ULDSurvivalComponent>();
	if (Survival && !Survival->IsAlive())
	{
		return false; // 死亡状态不赶路（重生流程接管）
	}
	Unlock(); // 兜底：重叠漏检时交互也算亲自到过（已解锁幂等无动作）
	OnTravelMenuRequested.Broadcast(this);
	return true;
}

FText ALDFastTravelSign::GetInteractPrompt() const
{
	if (IsUnlocked())
	{
		return FText::FromString(FString::Printf(
			TEXT("%s（已解锁 %d 块路牌，查看可去的路）"),
			*DisplayName.ToString(), GetUnlockedCount()));
	}
	return FText::FromString(FString::Printf(
		TEXT("%s（走近解锁，查看可去的路）"), *DisplayName.ToString()));
}

int32 ALDFastTravelSign::GetTravelCostTo(const ALDFastTravelSign* TargetSign) const
{
	if (!TargetSign)
	{
		return 0;
	}
	const float DistanceMeters =
		FVector::Dist2D(GetActorLocation(), TargetSign->GetActorLocation()) / 100.f;
	// 骨架计价：基础价 + 每 50m 加价（向上取整）；同牌距离 0 只收基础价，
	// 但同牌旅行在判定层直接拒绝，不会真扣
	return BaseTravelCost
		+ FMath::CeilToInt(DistanceMeters / 50.f) * TravelCostPer50m;
}

TArray<FLDFastTravelDestination> ALDFastTravelSign::GetTravelDestinations(
	AActor* /*Traveler*/) const
{
	TArray<FLDFastTravelDestination> Result;
	for (ALDFastTravelSign* Sign : GetAllSigns())
	{
		if (!Sign)
		{
			continue;
		}
		FLDFastTravelDestination Row;
		Row.SignId = Sign->SignId;
		Row.DisplayName = Sign->DisplayName;
		Row.ZoneId = Sign->ZoneId;
		Row.bUnlocked = Sign->IsUnlocked();
		Row.bIsCurrent = (Sign == this);
		Row.TravelCost = GetTravelCostTo(Sign);
		Row.DistanceMeters = FVector::Dist2D(
			GetActorLocation(), Sign->GetActorLocation()) / 100.f;
		Result.Add(Row);
	}
	// 按距离升序（本牌距离 0 自然排第一）；距离相同按 SignId 稳定排序
	Result.Sort([](const FLDFastTravelDestination& A,
		const FLDFastTravelDestination& B)
	{
		if (!FMath::IsNearlyEqual(A.DistanceMeters, B.DistanceMeters))
		{
			return A.DistanceMeters < B.DistanceMeters;
		}
		return A.SignId.ToString() < B.SignId.ToString();
	});
	return Result;
}

bool ALDFastTravelSign::HasLivingInfectedNear(const FVector& Origin, float Radius) const
{
	// 只在点选判定那一刻全图扫一次（感染者数量级百内，手机可
	// 接受；不开 Tick 轮询）。尸体不算战斗：生存组件判存活，
	// 无生存组件的个体按活体保守处理（宁可不让传不误放，
	// 口径同床铺危险检查）。
	TArray<AActor*> Infected;
	UGameplayStatics::GetAllActorsOfClass(
		this, ALDInfectedCharacter::StaticClass(), Infected);
	for (AActor* Actor : Infected)
	{
		if (!Actor)
		{
			continue;
		}
		if (FVector::Dist2D(Actor->GetActorLocation(), Origin) > Radius)
		{
			continue;
		}
		const ULDSurvivalComponent* Survival =
			Actor->FindComponentByClass<ULDSurvivalComponent>();
		if (!Survival || Survival->IsAlive())
		{
			return true;
		}
	}
	return false;
}

bool ALDFastTravelSign::CheckTravel(AActor* Traveler, FName TargetSignId,
	ELDFastTravelBlockReason& OutBlockReason, FText& OutReason,
	ALDFastTravelSign*& TargetSignOut) const
{
	TargetSignOut = nullptr;
	auto Reject = [&OutBlockReason, &OutReason](
		ELDFastTravelBlockReason Reason, const FString& Text) -> bool
	{
		OutBlockReason = Reason;
		OutReason = FText::FromString(Text);
		return false;
	};

	if (!Traveler)
	{
		return Reject(ELDFastTravelBlockReason::Invalid, TEXT("现在还不能赶路。"));
	}
	const ULDSurvivalComponent* Survival =
		Traveler->FindComponentByClass<ULDSurvivalComponent>();
	if (Survival && !Survival->IsAlive())
	{
		return Reject(ELDFastTravelBlockReason::Dead, TEXT("现在还不能赶路。"));
	}
	if (FVector::Dist2D(Traveler->GetActorLocation(), GetActorLocation())
		> InteractRange + 150.f)
	{
		// 面板开着时走远/被击退都算不在牌旁（150cm 余量同篝火交互）
		return Reject(ELDFastTravelBlockReason::NotAtSign,
			TEXT("得站在路牌旁才能赶路。"));
	}
	if (TargetSignId.IsNone() || TargetSignId == SignId)
	{
		return Reject(ELDFastTravelBlockReason::SameSign,
			TEXT("你就在这块路牌旁，不用赶路。"));
	}
	if (!IsSignUnlocked(TargetSignId))
	{
		return Reject(ELDFastTravelBlockReason::TargetLocked,
			TEXT("那块路牌还没解锁，得先亲自走一趟。"));
	}
	TargetSignOut = FindSign(TargetSignId);
	if (!TargetSignOut)
	{
		// 已解锁但目标牌不在册：子关卡未加载/摆放缺失，不扣钱
		return Reject(ELDFastTravelBlockReason::Invalid,
			TEXT("那条路现在走不通，稍后再试。"));
	}
	// 夜间禁传（与床铺同口径：昼夜系统缺失保守拒绝，不假放行）
	const ALDDayNightCycle* DayNight = Cast<ALDDayNightCycle>(
		UGameplayStatics::GetActorOfClass(this, ALDDayNightCycle::StaticClass()));
	if (!DayNight)
	{
		return Reject(ELDFastTravelBlockReason::Invalid, TEXT("现在还不能赶路。"));
	}
	if (DayNight->IsNight())
	{
		return Reject(ELDFastTravelBlockReason::Night,
			TEXT("夜里赶路太危险，天亮再走。"));
	}
	// 夜袭禁传（白天夜袭未退/调试开袭同样拦）
	if (const ALDNightRaidManager* Raid = Cast<ALDNightRaidManager>(
		UGameplayStatics::GetActorOfClass(this, ALDNightRaidManager::StaticClass())))
	{
		if (Raid->bRaidActive)
		{
			return Reject(ELDFastTravelBlockReason::NightRaid,
				TEXT("夜袭还没退，不能丢下营地赶路。"));
		}
	}
	// 战斗禁传第一层（近敌代理：出发点附近有活感染者；真·
	// 战斗状态由 HUD 经 TravelGuard 注入作第二层，见类注释）
	if (HasLivingInfectedNear(Traveler->GetActorLocation(), CombatCheckRadius))
	{
		return Reject(ELDFastTravelBlockReason::InCombat,
			TEXT("附近有感染者，先摆脱它们再赶路。"));
	}
	// 注入守卫（骑乘/剧情锁定/真·战斗状态等本类查不到的规则）
	if (TravelGuard.IsBound() && !TravelGuard.Execute(Traveler, TargetSignOut))
	{
		return Reject(ELDFastTravelBlockReason::GuardBlocked,
			GuardBlockMessage.IsEmpty()
				? TEXT("现在还不能赶路。") : GuardBlockMessage.ToString());
	}
	// 费用预检（实际扣除在 TravelToSign 原子执行，这里只报不够）
	const int32 Cost = GetTravelCostTo(TargetSignOut);
	const ULDInventoryComponent* Inventory =
		Traveler->FindComponentByClass<ULDInventoryComponent>();
	const int32 Coins = Inventory
		? Inventory->CountItem(LDItems::OldCoinItemId()) : 0;
	if (Coins < Cost)
	{
		return Reject(ELDFastTravelBlockReason::NotEnoughCoins,
			FString::Printf(TEXT("旧世币不够：赶路要 %d 币，你有 %d 币。"),
				Cost, Coins));
	}
	OutBlockReason = ELDFastTravelBlockReason::None;
	OutReason = FText::GetEmpty();
	return true;
}

bool ALDFastTravelSign::CanTravelTo(AActor* Traveler, FName TargetSignId,
	ELDFastTravelBlockReason& OutBlockReason, FText& OutReason) const
{
	ALDFastTravelSign* TargetSign = nullptr;
	return CheckTravel(Traveler, TargetSignId, OutBlockReason, OutReason, TargetSign);
}

bool ALDFastTravelSign::TravelToSign(AActor* Traveler, FName TargetSignId,
	FText& OutReason)
{
	ELDFastTravelBlockReason BlockReason = ELDFastTravelBlockReason::None;
	ALDFastTravelSign* TargetSign = nullptr;
	if (!CheckTravel(Traveler, TargetSignId, BlockReason, OutReason, TargetSign)
		|| !TargetSign)
	{
		if (!OutReason.IsEmpty())
		{
			NotifyMessage(OutReason.ToString());
		}
		return false;
	}

	ULDInventoryComponent* Inventory =
		Traveler->FindComponentByClass<ULDInventoryComponent>();
	const int32 Cost = GetTravelCostTo(TargetSign);
	// 原子扣除旧世币（不足不扣任何，与篝火添柴/游商交易同口径）；
	// CheckTravel 已预检，此处失败只可能是判定与扣除间余额被改
	if (!Inventory || (Cost > 0
		&& !Inventory->RemoveItem(LDItems::OldCoinItemId(), Cost)))
	{
		OutReason = FText::FromString(FString::Printf(
			TEXT("旧世币不够：赶路要 %d 币。"), Cost));
		NotifyMessage(OutReason.ToString());
		return false;
	}

	// 落点：目标牌前方（板面朝向侧）偏移防与牌体/命中盒重叠，
	// 抬高防埋地，面朝目标牌/区内（yaw 与牌相反）；清速度防带
	// 着坠落/冲刺速度落地（口径同 LDGameMode 重生传送）
	const FVector Landing = TargetSign->GetActorLocation()
		+ TargetSign->GetActorForwardVector() * TargetSign->LandingForwardOffset
		+ FVector(0.f, 0.f, TargetSign->LandingHeightOffset);
	FRotator LandingRotation = TargetSign->GetActorRotation();
	LandingRotation.Yaw += 180.f;
	LandingRotation.Pitch = 0.f;
	LandingRotation.Roll = 0.f;
	const bool bMoved = Traveler->SetActorLocationAndRotation(
		Landing, LandingRotation, /*bSweep=*/false, nullptr,
		ETeleportType::TeleportPhysics);
	if (!bMoved)
	{
		// 传送失败退回旧世币（GrantItems 满包进溢出暂存不吞钱）
		if (Cost > 0)
		{
			Inventory->GrantItems({ FLDItemAmount(LDItems::OldCoinItemId(), Cost) });
		}
		OutReason = FText::FromString(TEXT("那条路现在走不通，旧世币已退回。"));
		NotifyMessage(OutReason.ToString());
		return false;
	}
	if (ACharacter* Character = Cast<ACharacter>(Traveler))
	{
		if (UCharacterMovementComponent* Move = Character->GetCharacterMovement())
		{
			Move->StopMovementImmediately();
		}
	}
	TargetSign->Unlock(); // 判定已要求已解锁，此处幂等兜底不广播
	// 伙伴犬随传（2027-01-01 补）：已收服+跟随态的犬落到玩家
	// 落点旁安全候选位（犬侧 TeleportForFastTravel 自判资格与
	// 防卡墙）；待命守营地不传、倒地走不了赶路不传（倒地时在
	// 成功短句里明说，免得玩家以为犬丢了）。摩托车不随传。
	// 全图设计一只犬，循环只为容错；一次全图查（个位数结果），
	// 不加常驻开销。
	FString DogNote;
	{
		TArray<AActor*> Dogs;
		UGameplayStatics::GetAllActorsOfClass(
			this, ALDCompanionDog::StaticClass(), Dogs);
		for (AActor* Actor : Dogs)
		{
			ALDCompanionDog* Dog = Cast<ALDCompanionDog>(Actor);
			if (!Dog)
			{
				continue;
			}
			if (Dog->TeleportForFastTravel(Traveler))
			{
				DogNote = TEXT("伙伴犬也跟上来了。");
			}
			else if (Dog->IsAdopted()
				&& Dog->GetMode() == ELDCompanionDogMode::Follow
				&& Dog->IsDowned())
			{
				DogNote = TEXT("伙伴犬倒地，没能跟上。");
			}
		}
	}
	OutReason = FText::GetEmpty();
	UE_LOG(LogLDFastTravelSign, Log, TEXT("快速旅行：%s -> %s，花费旧世币 %d。"),
		*SignId.ToString(), *TargetSignId.ToString(), Cost);
	OnTravelCompleted.Broadcast(this, TargetSign, Traveler, Cost);
	NotifyMessage(FString::Printf(TEXT("赶到%s，花了 %d 旧世币。%s"),
		*TargetSign->DisplayName.ToString(), Cost, *DogNote));
	return true;
}

ALDFastTravelSign* ALDFastTravelSign::FindSign(FName InSignId)
{
	if (InSignId.IsNone())
	{
		return nullptr;
	}
	TMap<FName, TWeakObjectPtr<ALDFastTravelSign>>& Registry = SignRegistry();
	ALDFastTravelSign* Sign = Registry.FindRef(InSignId).Get();
	if (!Sign)
	{
		Registry.Remove(InSignId); // 顺手清失效项，防注册表只涨不消
	}
	return Sign;
}

TArray<ALDFastTravelSign*> ALDFastTravelSign::GetAllSigns()
{
	TArray<ALDFastTravelSign*> Result;
	TMap<FName, TWeakObjectPtr<ALDFastTravelSign>>& Registry = SignRegistry();
	for (auto It = Registry.CreateIterator(); It; ++It)
	{
		if (ALDFastTravelSign* Sign = It.Value().Get())
		{
			Result.Add(Sign);
		}
		else
		{
			It.RemoveCurrent(); // 子关卡卸载/销毁后的失效项顺手清
		}
	}
	return Result;
}

bool ALDFastTravelSign::IsSignUnlocked(FName InSignId)
{
	return !InSignId.IsNone() && UnlockedSignIds().Contains(InSignId);
}

int32 ALDFastTravelSign::GetUnlockedCount()
{
	return UnlockedSignIds().Num();
}

bool ALDFastTravelSign::TravelTo(AActor* Traveler, FName FromSignId,
	FName TargetSignId, FText& OutReason)
{
	ALDFastTravelSign* FromSign = FindSign(FromSignId);
	if (!FromSign)
	{
		OutReason = FText::FromString(TEXT("得站在路牌旁才能赶路。"));
		return false;
	}
	return FromSign->TravelToSign(Traveler, TargetSignId, OutReason);
}

bool ALDFastTravelSign::CanTravel(AActor* Traveler, FName FromSignId,
	FName TargetSignId, ELDFastTravelBlockReason& OutBlockReason, FText& OutReason)
{
	ALDFastTravelSign* FromSign = FindSign(FromSignId);
	if (!FromSign)
	{
		OutBlockReason = ELDFastTravelBlockReason::NotAtSign;
		OutReason = FText::FromString(TEXT("得站在路牌旁才能赶路。"));
		return false;
	}
	return FromSign->CanTravelTo(Traveler, TargetSignId, OutBlockReason, OutReason);
}

FLDFastTravelSaveData ALDFastTravelSign::ExportUnlockedState()
{
	FLDFastTravelSaveData Data;
	Data.UnlockedSignIds = UnlockedSignIds().Array();
	// 按字符串排序落盘，存档内容稳定、diff 可读
	Data.UnlockedSignIds.Sort([](const FName& A, const FName& B)
	{
		return A.ToString() < B.ToString();
	});
	return Data;
}

void ALDFastTravelSign::ImportUnlockedState(const FLDFastTravelSaveData& Data)
{
	UnlockedSignIds().Reset();
	for (const FName& Id : Data.UnlockedSignIds)
	{
		if (!Id.IsNone())
		{
			UnlockedSignIds().Add(Id);
		}
	}
	// 刷新在册路牌染色（读档后开局即对齐；不广播不标脏）
	for (ALDFastTravelSign* Sign : GetAllSigns())
	{
		if (Sign)
		{
			Sign->RefreshVisualState();
		}
	}
}

void ALDFastTravelSign::ResetUnlockedState()
{
	ImportUnlockedState(FLDFastTravelSaveData());
}

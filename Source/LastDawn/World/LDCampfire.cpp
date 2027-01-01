#include "World/LDCampfire.h"
#include "Audio/LDAudioManager.h"
#include "Components/ParticleSystemComponent.h"
#include "Components/PointLightComponent.h"
#include "Components/BoxComponent.h"
#include "Components/SceneComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/World.h"
#include "GameFramework/Pawn.h"
#include "GameFramework/PlayerController.h"
#include "Kismet/GameplayStatics.h"
#include "LDQualitySettings.h"
#include "LDSurvivalComponent.h"
#include "Systems/LDCraftingComponent.h"
#include "Systems/LDQuestComponent.h"
#include "TimerManager.h"
#include "World/LDFinaleTrigger.h"
#include "Systems/LDInfectionComponent.h"
#include "Systems/LDInventoryComponent.h"

DEFINE_LOG_CATEGORY_STATIC(LogLDCampfire, Log, All);

ALDCampfire::ALDCampfire()
{
	PrimaryActorTick.bCanEverTick = false; // 手机架构：定时器分级，不开 Tick

	Root = CreateDefaultSubobject<USceneComponent>(TEXT("Root"));
	RootComponent = Root;

	LogMesh = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("LogMesh"));
	LogMesh->SetupAttachment(Root);
	LogMesh->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	// 网格在蓝图子类/关卡实例里指定（CC0 柴堆/石圈），C++ 不绑资产路径

	FlameParticles = CreateDefaultSubobject<UParticleSystemComponent>(TEXT("FlameParticles"));
	FlameParticles->SetupAttachment(Root);
	FlameParticles->SetRelativeLocation(FVector(0.f, 0.f, 20.f));
	FlameParticles->bAutoActivate = false; // 点燃+玩家靠近才激活，见 RefreshEffects
	// 模板在编辑器指定低发射率火焰（移动端粒子预算）；工程未链接
	// Niagara 模块，蓝图子类可另挂 Niagara 组件并在此处停用本组件

	FireLight = CreateDefaultSubobject<UPointLightComponent>(TEXT("FireLight"));
	FireLight->SetupAttachment(Root);
	FireLight->SetRelativeLocation(FVector(0.f, 0.f, 60.f));
	FireLight->SetMobility(EComponentMobility::Movable); // 闪烁改强度需 Movable
	FireLight->SetLightColor(FLinearColor(FColor(255, 150, 60))); // 篝火暖橙
	FireLight->SetIntensity(BaseLightIntensity);
	FireLight->SetAttenuationRadius(1600.f); // 16m 衰减半径，局部强调不抢烘焙主光
	FireLight->SetCastShadows(false); // 默认均衡档无阴影，极致档由 ApplyQualityToLight 开

	HitBox = CreateDefaultSubobject<UBoxComponent>(TEXT("HitBox"));
	HitBox->SetupAttachment(Root);
	HitBox->InitBoxExtent(FVector(90.f, 90.f, 70.f));
	HitBox->SetRelativeLocation(FVector(0.f, 0.f, 70.f));
	HitBox->SetCollisionEnabled(ECollisionEnabled::QueryOnly);
	HitBox->SetCollisionObjectType(ECC_WorldStatic);
	HitBox->SetCollisionResponseToAllChannels(ECR_Ignore);
	HitBox->SetCollisionResponseToChannel(ECC_Visibility, ECR_Block);
	HitBox->SetCollisionResponseToChannel(ECC_Pawn, ECR_Block);
	HitBox->SetCastShadow(false);
}

void ALDCampfire::BeginPlay()
{
	Super::BeginPlay();
	Health = MaxHealth;
	if (FuelRemaining <= 0.f && bStartLit)
	{
		FuelRemaining = MaxFuelSeconds; // 开局点燃默认满燃料
	}
	ApplyQualityToLight();
	if (bStartLit)
	{
		Ignite();
	}
	else
	{
		RefreshEffects(false);
	}
	GetWorldTimerManager().SetTimer(CheckTimer, this, &ALDCampfire::ProximityCheck,
		CheckInterval, /*bLoop=*/true, /*FirstDelay=*/0.5f);
	ProximityCheck(); // 立即按玩家距离开特效，不等第一拍（玩家生在篝火边时不黑一瞬）
}

void ALDCampfire::EndPlay(const EEndPlayReason::Type EndPlayReason)
{
	// 音频：销毁/关卡卸载时注销（未登记时管理器静默无动作）
	if (ULDAudioManager* Audio = ULDAudioManager::Get(this))
	{
		Audio->UnregisterCampfireLoop(this);
	}
	GetWorldTimerManager().ClearTimer(CheckTimer);
	GetWorldTimerManager().ClearTimer(FlickerTimer);
	// 尽力清掉工作台登记，防制作组件留着已销毁篝火的 StationTag
	if (bPlayerStationNotified)
	{
		if (APlayerController* PC = UGameplayStatics::GetPlayerController(this, 0))
		{
			SetStationNotified(false, PC->GetPawn());
		}
	}
	Super::EndPlay(EndPlayReason);
}

bool ALDCampfire::Ignite()
{
	if (bLit)
	{
		return true;
	}
	if (bFell || FuelRemaining <= 0.f)
	{
		return false; // 陷落需先修复，无燃料需先添柴
	}
	bLit = true;
	RefreshEffects(bEffectsActive);
	// 音频：登记近距噼啪循环（管理器按玩家距离启停/最近2堆/无资产静默）
	if (ULDAudioManager* Audio = ULDAudioManager::Get(this))
	{
		Audio->RegisterCampfireLoop(this);
	}
	OnCampfireLit.Broadcast(this);
	return true;
}

void ALDCampfire::Extinguish()
{
	if (!bLit)
	{
		return;
	}
	bLit = false;
	RefreshEffects(false);
	// 音频：注销近距循环（陷落走 Extinguish 同样覆盖）
	if (ULDAudioManager* Audio = ULDAudioManager::Get(this))
	{
		Audio->UnregisterCampfireLoop(this);
	}
	// 工作台登记在下一次 1Hz 检查里清（CanCookHere 已先行失效）
	OnCampfireExtinguished.Broadcast(this);
}

float ALDCampfire::AddFuel(float Seconds)
{
	FuelRemaining = FMath::Clamp(FuelRemaining + Seconds, 0.f, MaxFuelSeconds);
	return FuelRemaining;
}

void ALDCampfire::ApplyCampfireDamage(float Amount)
{
	if (bFell || Amount <= 0.f)
	{
		return;
	}
	Health = FMath::Max(0.f, Health - Amount);
	if (Health > 0.f)
	{
		return;
	}
	// 陷落：熄灭 + 广播 + 同步终局触发器预留接口（判定读选择落定
	// 那一刻的 bCampfireFell，面板打开期间陷落也算数，见其头文件）
	bFell = true;
	Extinguish();
	if (FinaleTrigger)
	{
		FinaleTrigger->SetCampfireFell(true);
	}
	UE_LOG(LogLDCampfire, Log, TEXT("篝火 %s 陷落（血量归零）。"), *GetName());
	OnCampfireFell.Broadcast(this);
}

void ALDCampfire::RepairCampfire(float Amount)
{
	if (Amount <= 0.f)
	{
		return;
	}
	Health = FMath::Min(MaxHealth, Health + Amount);
	if (bFell && Health > 0.f)
	{
		bFell = false;
		if (FinaleTrigger)
		{
			FinaleTrigger->SetCampfireFell(false);
		}
		// 保持熄灭：修复后需添柴再 Ignite，不自动复燃
	}
}

bool ALDCampfire::Interact(AActor* Interactor)
{
	AActor* Who = Interactor ? Interactor
		: Cast<AActor>(UGameplayStatics::GetPlayerPawn(this, 0));
	if (!Who || FVector::Dist(GetActorLocation(), Who->GetActorLocation())
		> InteractRadius + 150.f)
	{
		return false;
	}
	ULDInventoryComponent* Inv =
		Who->FindComponentByClass<ULDInventoryComponent>();
	if (!Inv) return false;
	// 骨架数值（真机手玩调）：1 木炭续 240 秒燃料（土窑烧
	// 炭的高效燃料，v41）、无木炭时 1 木材续 120 秒；陷落
	// 修理 3 石材回满血量一半。RemoveItem 原子扣除、不足不扣
	if (bFell)
	{
		if (!Inv->RemoveItem(FName(TEXT("Stone")), 3)) return false;
		RepairCampfire(MaxHealth * 0.5f);
		return true;
	}
	if (FuelRemaining >= MaxFuelSeconds - 1.f && bLit)
	{
		return false; // 燃料已满，不白扣木炭/木材
	}
	// 木炭优先（1 件续 240 秒 = 木材 2 倍，Docs/Kiln.md 口径）；
	// 无木炭再扣木材 120 秒。顶满守卫在上，AddFuel 钳上限。
	if (Inv->RemoveItem(FName(TEXT("Charcoal")), 1))
	{
		AddFuel(240.f);
	}
	else if (Inv->RemoveItem(FName(TEXT("Wood")), 1))
	{
		AddFuel(120.f);
	}
	else
	{
		return false;
	}
	if (!bLit) Ignite();
	return true;
}

FText ALDCampfire::GetInteractPrompt() const
{
	if (bFell)
	{
		return FText::FromString(TEXT("篝火已陷落，需要 3 石材修理"));
	}
	if (!bLit)
	{
		return FText::FromString(TEXT("篝火熄了，需要 1 木炭（续 240 秒）或 1 木材（续 120 秒）添柴点燃"));
	}
	if (FuelRemaining >= MaxFuelSeconds - 1.f)
	{
		return FText::FromString(TEXT("篝火烧得正旺，燃料已满"));
	}
	return FText::FromString(FString::Printf(
		TEXT("篝火燃料 %d%%，1 木炭续 240 秒/1 木材续 120 秒"),
		FMath::RoundToInt(GetFuelFraction() * 100.f)));
}

bool ALDCampfire::IsInSafeZone(const FVector& Location) const
{
	return bLit && !bFell &&
		FVector::Dist2D(Location, GetActorLocation()) <= SafeRadius;
}

float ALDCampfire::GetWarmth01(const FVector& Location) const
{
	if (!bLit || bFell || WarmRadius <= 0.f)
	{
		return 0.f;
	}
	const float Dist = FVector::Dist2D(Location, GetActorLocation());
	return FMath::Clamp(1.f - Dist / WarmRadius, 0.f, 1.f);
}

void ALDCampfire::ProximityCheck()
{
	// 燃料燃烧（1Hz 扣一拍的量；熄火后本拍后续逻辑自然走熄灭分支）
	if (bLit)
	{
		FuelRemaining -= CheckInterval;
		if (FuelRemaining <= 0.f)
		{
			FuelRemaining = 0.f;
			Extinguish();
		}
	}

	APlayerController* PC = UGameplayStatics::GetPlayerController(this, 0);
	APawn* Pawn = PC ? PC->GetPawn() : nullptr;
	if (!Pawn)
	{
		RefreshEffects(false);
		return;
	}
	const float Dist = FVector::Dist2D(Pawn->GetActorLocation(), GetActorLocation());

	// 回营任务事件状态机（口径见头文件类注释）：借本 1Hz 检查，
	// 不新增 Tick/定时器。只看距离不看点燃/陷落。
	{
		const FVector PlayerLocation = Pawn->GetActorLocation();
		const bool bTeleported = bHasLastPlayerLocation &&
			FVector::Dist2D(PlayerLocation, LastPlayerLocation) > CampTeleportJumpDistance;
		LastPlayerLocation = PlayerLocation;
		bHasLastPlayerLocation = true;
		if (CampPresenceState < 0 || bTeleported)
		{
			// 首拍（开局/读档恢复）与传送落点（死亡重生回营等）只定
			// 状态不报：不是「走回营地」，报了会白送回营目标/曙光结算
			CampPresenceState = static_cast<int8>(Dist <= SafeRadius ? 1 : 0);
		}
		else if (CampPresenceState == 0 && Dist <= SafeRadius)
		{
			CampPresenceState = 1;
			// 活着走进来才算回营；任务组件未挂（蓝图 Pawn 未配）不报
			const ULDSurvivalComponent* Survival =
				Pawn->FindComponentByClass<ULDSurvivalComponent>();
			if (!Survival || Survival->IsAlive())
			{
				if (ULDQuestComponent* Quest =
						Pawn->FindComponentByClass<ULDQuestComponent>())
				{
					Quest->NotifyReturnedToCamp();
				}
			}
		}
		else if (CampPresenceState == 1 && Dist > SafeRadius + CampExitHysteresis)
		{
			CampPresenceState = 0; // 离开足够远才重置，边界蹭不反复刷
		}
	}

	// 特效 LOD：远处关光源/粒子/闪烁，点燃状态与安全区语义不受影响
	RefreshEffects(Dist <= EffectsCullDistance);
	ApplyQualityToLight(); // 画质档/热降级变化静默跟随（1Hz 查足够）

	// 回血+取暖：接生存组件真实接口。取暖按 GetWarmth01(Pawn 位置)
	// 调 ApplyCampfireWarmth（体温升温速率/舒适上限在生存组件内
	// 统一口径）；体力恢复无公开接口（只有 DrainStamina），不直接
	// 改只读数值。借本 1Hz 检查，不新增 Tick/全图扫描。
	if (bLit && !bFell && Dist <= WarmRadius)
	{
		if (ULDSurvivalComponent* Survival =
			Pawn->FindComponentByClass<ULDSurvivalComponent>())
		{
			if (Survival->IsAlive())
			{
				if (HealPerSecond > 0.f)
				{
					Survival->Heal(HealPerSecond * CheckInterval);
				}
				Survival->ApplyCampfireWarmth(
					GetWarmth01(Pawn->GetActorLocation()), CheckInterval);
				// 篝火休整降感染：与取暖同口径同节拍，不新增定时器
				if (ULDInfectionComponent* Infection =
						Pawn->FindComponentByClass<ULDInfectionComponent>())
				{
					Infection->ApplyCampfireRest(
						GetWarmth01(Pawn->GetActorLocation()), CheckInterval);
				}
			}
		}
	}

	// 烹饪工作台登记：进入交互半径且点燃登记，离开/熄灭注销。
	// 注意制作组件的 NearbyStations 是集合语义：多座篝火时离开一座
	// 会注销标记，哪怕还站在另一座旁——单营地主篝火场景无此问题，
	// 多篝火普及后需制作线改引用计数（已在汇报里标注）。
	SetStationNotified(bLit && !bFell && Dist <= InteractRadius, Pawn);
}

void ALDCampfire::SetStationNotified(bool bNotified, AActor* PlayerActor)
{
	if (bNotified == bPlayerStationNotified)
	{
		return;
	}
	bPlayerStationNotified = bNotified;
	if (PlayerActor)
	{
		if (ULDCraftingComponent* Crafting =
			PlayerActor->FindComponentByClass<ULDCraftingComponent>())
		{
			Crafting->SetNearbyStation(StationTag, bNotified);
		}
	}
}

void ALDCampfire::RefreshEffects(bool bPlayerNearForEffects)
{
	const bool bWantActive = bLit && bPlayerNearForEffects;
	bEffectsActive = bPlayerNearForEffects;
	if (FireLight)
	{
		FireLight->SetVisibility(bWantActive);
		if (!bWantActive)
		{
			FireLight->SetIntensity(BaseLightIntensity); // 停闪烁后强度归位
		}
	}
	if (FlameParticles)
	{
		if (bWantActive && !FlameParticles->IsActive())
		{
			FlameParticles->Activate(/*bReset=*/false);
		}
		else if (!bWantActive && FlameParticles->IsActive())
		{
			FlameParticles->Deactivate();
		}
	}
	// 闪烁定时器只在特效开启时跑：无人靠近零开销
	if (bWantActive && !FlickerTimer.IsValid())
	{
		GetWorldTimerManager().SetTimer(FlickerTimer, this,
			&ALDCampfire::FlickerTick, FlickerInterval, /*bLoop=*/true);
	}
	else if (!bWantActive && FlickerTimer.IsValid())
	{
		GetWorldTimerManager().ClearTimer(FlickerTimer);
		FlickerTimer.Invalidate();
	}
}

void ALDCampfire::FlickerTick()
{
	if (FireLight && bLit)
	{
		// 低频小幅闪烁（0.12s 一拍改强度，无 Tick、无材质参数开销）
		FireLight->SetIntensity(BaseLightIntensity * FMath::FRandRange(0.85f, 1.15f));
	}
}

void ALDCampfire::ApplyQualityToLight()
{
	if (!FireLight)
	{
		return;
	}
	// 只有手动极致档且未热降级才投影；默认均衡档（约1920×864~2218×1024
	// 动态、阴影2048、目标60帧不烫）与流畅档恒无阴影。切档/热降级
	// 由 ULDQualitySettings 统一执行，这里只读结果静默跟随。
	const bool bWantShadow = bAllowShadowOnExtreme &&
		ULDQualitySettings::GetCurrentTier() == ELDQualityTier::Extreme &&
		ULDQualitySettings::GetThermalStep() == 0;
	if (FireLight->CastShadows != bWantShadow)
	{
		FireLight->SetCastShadows(bWantShadow);
	}
}

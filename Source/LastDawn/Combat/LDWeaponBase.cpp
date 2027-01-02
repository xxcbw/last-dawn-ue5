#include "Combat/LDWeaponBase.h"
#include "Engine/StaticMesh.h"
#include "Audio/LDAudioManager.h"
#include "Combat/LDWeaponModVisuals.h"
#include "Combat/LDWeaponMeshCatalog.h"
#include "Combat/LDCameraShake.h"
#include "Combat/LDCombatData.h"
#include "Combat/LDPooledEffect.h"
#include "LDPlayerCharacter.h"
#include "Systems/LDSkillComponent.h"
#include "LDSurvivalComponent.h"
#include "LDObjectPool.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/World.h"
#include "TimerManager.h"

ALDWeaponBase::ALDWeaponBase()
{
	PrimaryActorTick.bCanEverTick = false; // 武器无 Tick：冷却靠时间戳、换弹靠定时器
	Mesh = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("Mesh"));
	Mesh->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	Mesh->SetCastShadow(false); // 手持武器不投阴影，省手机功耗（极致档可蓝图打开）
	RootComponent = Mesh;
	ModVisuals = CreateDefaultSubobject<ULDWeaponModVisualsComponent>(TEXT("ModVisuals"));
}

void ALDWeaponBase::RefreshWeaponMods()
{
	CachedMods = FLDWeaponModModifiers(); // 先恒等，无组件/无方案即此值
	FLDWeaponModLoadout Loadout;          // 空方案 = 外观挂件全隐藏
	if (Data && !Data->WeaponId.IsNone())
	{
		if (AActor* OwnerActor = GetOwner())
		{
			if (ULDWeaponModComponent* Mods = OwnerActor->FindComponentByClass<ULDWeaponModComponent>())
			{
				Mods->OnModsChanged.AddUniqueDynamic(this, &ALDWeaponBase::HandleModsChanged);
				CachedMods = Mods->GetModModifiers(Data->WeaponId);
				Loadout = Mods->GetLoadout(Data->WeaponId);
			}
		}
	}
	// 外观与修正同源重刷（§5.7）：装/卸/替换经 OnModsChanged
	// 委托、切武器 EquipSlot、读档恢复后显式刷新均汇到此处，
	// 外观恒与当前方案一致；无配件时挂件全隐藏、零额外负载。
	if (ModVisuals) ModVisuals->RefreshVisuals(Loadout);
}

void ALDWeaponBase::HandleModsChanged(FName WeaponId, ELDWeaponModSlot /*Slot*/,
	FName /*OldModItemId*/, FName /*NewModItemId*/)
{
	// 只刷本武器方案变化；装扩容不自动填弹、卸下超额子弹保留
	// 打完为止（AmmoInMagazine 不动，满仓判定用有效容量）。
	if (Data && WeaponId == Data->WeaponId) RefreshWeaponMods();
}

int32 ALDWeaponBase::GetEffectiveMagazineSize() const
{
	if (!Data) return 0;
	return ULDWeaponModComponent::ApplyToMagazineSize(Data->MagazineSize, CachedMods);
}

void ALDWeaponBase::InitWeapon(ULDWeaponData* InData, AActor* InOwner)
{
	Data = InData;
	SetOwner(InOwner);
	RefreshWeaponMods();
	if (Data)
	{
		Durability = Data->MaxDurability;
		AmmoInMagazine = GetEffectiveMagazineSize();
		if (UStaticMesh* LoadedMesh = Data->Mesh.LoadSynchronous())
		{
			// DataAsset/蓝图手填网格优先，缩放/材质以作者为准
			Mesh->SetStaticMesh(LoadedMesh);
			Mesh->SetRelativeScale3D(FVector::OneVector);
		}
		else if (!LDWeaponMeshCatalog::ApplyToComponent(Mesh,
			LDWeaponMeshCatalog::Resolve(Data->WeaponId,
				Data->WeaponType, Data->AmmoType),
			MeshTintMaterials))
		{
			// 正式网格未导入/加载失败回退占位盒（此前为空网格
			// 不可见）：不崩、不硬依赖，导入后自动换正式网格。
			if (UStaticMesh* Cube = LoadObject<UStaticMesh>(
				nullptr, TEXT("/Engine/BasicShapes/Cube.Cube")))
			{
				Mesh->SetStaticMesh(Cube);
				Mesh->SetRelativeScale3D(FVector(0.6f, 0.08f, 0.08f));
			}
		}
	}
	BroadcastAmmoChanged();
	BroadcastDurabilityChanged(true); // 新数据/满耐久对齐已绑 HUD 耐久条
}

void ALDWeaponBase::RestoreState(float InDurability, int32 InAmmoInMagazine)
{
	Durability = InDurability;
	AmmoInMagazine = InAmmoInMagazine;
	BroadcastAmmoChanged();
	BroadcastDurabilityChanged(true); // 读档/装备恢复对齐已绑 HUD 耐久条
}

bool ALDWeaponBase::IsBroken() const
{
	return Data && Data->MaxDurability > 0.f && Durability <= 0.f;
}

float ALDWeaponBase::GetDurabilityFraction() const
{
	if (!Data || Data->MaxDurability <= 0.f) return 1.f;
	return FMath::Clamp(Durability / Data->MaxDurability, 0.f, 1.f);
}

int32 ALDWeaponBase::GetReserveAmmo() const
{
	if (!Data || Data->AmmoType == ELDAmmoType::None) return 0;
	if (ALDPlayerCharacter* Player = Cast<ALDPlayerCharacter>(GetOwner()))
	{
		return Player->GetResource(LDCombatStatics::AmmoResourceName(Data->AmmoType));
	}
	return InternalReserveAmmo;
}

bool ALDWeaponBase::CheckCooldown() const
{
	if (!Data || !GetWorld()) return false;
	return GetWorld()->GetTimeSeconds() - LastFireTime >=
		ULDWeaponModComponent::ApplyToFireInterval(Data->FireInterval, CachedMods);
}

bool ALDWeaponBase::ConsumeStamina()
{
	if (!Data || Data->StaminaCost <= 0.f) return true;
	const float EffectiveStaminaCost = Data->StaminaCost * CachedMods.StaminaCostMultiplier;
	AActor* OwnerActor = GetOwner();
	if (!OwnerActor) return true;
	if (ULDSurvivalComponent* Survival = OwnerActor->FindComponentByClass<ULDSurvivalComponent>())
	{
		// 体力不足不让挥（DrainStamina 返回是否还有体力；先查后扣避免扣光还挥空）
		if (Survival->Stamina < EffectiveStaminaCost) return false;
		Survival->DrainStamina(EffectiveStaminaCost);
	}
	return true;
}

void ALDWeaponBase::ConsumeDurability()
{
	if (!Data || Data->MaxDurability <= 0.f) return;
	const bool bWasBroken = IsBroken();
	Durability = FMath::Max(Durability - Data->DurabilityPerUse * CachedMods.DurabilityPerUseMultiplier, 0.f);
	BroadcastDurabilityChanged(); // 整数百分比/状态档变化才真广播，连发不逐发刷 UI
	if (!bWasBroken && IsBroken())
	{
		OnBroken.Broadcast(); // HUD 提示武器损坏（战斗按钮旁图标变红等）
	}
}

float ALDWeaponBase::GetEffectiveDamage() const
{
	if (!Data) return 0.f;
	float Damage = ULDWeaponModComponent::ApplyToDamage(Data->BaseDamage, CachedMods);
	if (Data->WornThresholdFraction > 0.f && GetDurabilityFraction() < Data->WornThresholdFraction)
	{
		Damage *= Data->WornDamageFraction; // 钝刃打折，催玩家修理/换武器
	}
	// 战斗熟练度增益（+1%/级、10级 x1.09，与改装修正连乘）：
	// 每次从 BaseDamage 现算、不回写任何缓存，武器池复用/换
	// 持有者不叠乘；1级恒等 1.0、无技能组件行为不变。近战/
	// 远程/弓全经 MakeDamageInfo 走此口，只乘一次。
	if (AActor* OwnerActor = GetOwner())
	{
		if (const ULDSkillComponent* Skills =
			OwnerActor->FindComponentByClass<ULDSkillComponent>())
		{
			Damage *= Skills->GetCombatDamageMultiplier();
		}
	}
	return Damage;
}

FLDDamageInfo ALDWeaponBase::MakeDamageInfo() const
{
	FLDDamageInfo Info;
	if (Data)
	{
		Info.BaseDamage = GetEffectiveDamage();
		Info.DamageType = Data->DamageType;
		Info.HeadshotMultiplier = ULDWeaponModComponent::ApplyToHeadshotMultiplier(Data->HeadshotMultiplier, CachedMods);
		Info.KnockbackImpulse = Data->KnockbackImpulse * CachedMods.KnockbackMultiplier;
		Info.StaggerPower = Data->StaggerPower * CachedMods.StaggerPowerMultiplier;
	}
	Info.Instigator = GetOwner();
	return Info;
}

bool ALDWeaponBase::TryFire(const FVector& AimOrigin, const FVector& AimDirection)
{
	if (!Data || bReloading || IsBroken() || !CheckCooldown()) return false;

	// 弹药检查：有弹匣的枪看弹匣；弓逐发从背包取箭（在 DoFire 前先扣，防空放）
	if (Data->MagazineSize > 0 && AmmoInMagazine <= 0)
	{
		// 空仓咔哒经音频管理器：并发/节流/距离裁剪/切后台静音统一管辖，
		// 软引用异步加载（不再 LoadSynchronous 卡帧），无资产静默。
		if (ULDAudioManager* Audio = ULDAudioManager::Get(this))
		{
			Audio->PlayOneShotAtLocation(Data->EmptyClickSound, GetActorLocation(),
				ELDOneShotKind::Combat, TEXT("LD_WeaponEmptyClick"));
		}
		StartReload(); // 空仓自动换弹（触屏少一次操作）
		return false;
	}
	if (!ConsumeStamina()) return false;

	LastFireTime = GetWorld()->GetTimeSeconds();
	if (Data->MagazineSize > 0)
	{
		--AmmoInMagazine;
		BroadcastAmmoChanged();
	}
	ConsumeDurability();
	DoFire(AimOrigin, AimDirection);
	OnFired.Broadcast();
	// 开火震屏：只在真正出手后（空仓/冷却/体力不足已在上方返回）；
	// 枪震、近战不震，弓走 ALDBowWeapon::ReleaseArrow 单独接。
	// 开关关/持有者非本地玩家时 Statics 内部直接返回。
	ULDCameraShakeStatics::PlayWeaponFireShake(GetOwner(), Data->WeaponType);
	// 开火/挥砍声经音频管理器（同上口径；节流键与换弹/空仓分开，
	// 互不吞声）。资产未载完时管理器排队 0.5s 内补播、超时丢弃。
	if (ULDAudioManager* Audio = ULDAudioManager::Get(this))
	{
		Audio->PlayOneShotAtLocation(Data->AttackSound, GetActorLocation(),
			ELDOneShotKind::Combat, TEXT("LD_WeaponAttack"));
	}
	return true;
}

bool ALDWeaponBase::StartReload()
{
	if (!Data || bReloading || Data->MagazineSize <= 0) return false;
	if (AmmoInMagazine >= GetEffectiveMagazineSize()) return false; // 超额保留时自然不可换弹
	if (GetReserveAmmo() <= 0) return false;
	bReloading = true;
	OnReloadStarted.Broadcast();
	if (ULDAudioManager* Audio = ULDAudioManager::Get(this))
	{
		Audio->PlayOneShotAtLocation(Data->ReloadSound, GetActorLocation(),
			ELDOneShotKind::Combat, TEXT("LD_WeaponReload"));
	}
	GetWorldTimerManager().SetTimer(ReloadTimer, this, &ALDWeaponBase::FinishReload,
		ULDWeaponModComponent::ApplyToReloadSeconds(Data->ReloadSeconds, CachedMods), false);
	return true;
}

void ALDWeaponBase::FinishReload()
{
	bReloading = false;
	if (!Data) return;
	const int32 Needed = FMath::Max(0, GetEffectiveMagazineSize() - AmmoInMagazine);
	int32 Taken = 0;
	if (ALDPlayerCharacter* Player = Cast<ALDPlayerCharacter>(GetOwner()))
	{
		const FName AmmoName = LDCombatStatics::AmmoResourceName(Data->AmmoType);
		Taken = FMath::Min(Needed, Player->GetResource(AmmoName));
		if (Taken > 0) Player->SpendResource(AmmoName, Taken);
	}
	else
	{
		Taken = FMath::Min(Needed, InternalReserveAmmo);
		InternalReserveAmmo -= Taken;
	}
	AmmoInMagazine += Taken;
	BroadcastAmmoChanged();
	OnReloadFinished.Broadcast();
}

void ALDWeaponBase::CancelReload()
{
	if (!bReloading) return;
	bReloading = false;
	GetWorldTimerManager().ClearTimer(ReloadTimer);
}

float ALDWeaponBase::Repair(float Amount)
{
	if (!Data || Data->MaxDurability <= 0.f || Amount <= 0.f) return 0.f;
	const float Before = Durability;
	Durability = FMath::Min(Durability + Amount, Data->MaxDurability);
	if (Durability > Before)
	{
		BroadcastDurabilityChanged(); // 修理回满即时刷 HUD 耐久条
	}
	return Durability - Before;
}

void ALDWeaponBase::PlayPooledEffect(TSubclassOf<ALDPooledEffect> EffectClass, const FVector& Location, const FRotator& Rotation)
{
	if (!EffectClass || !ObjectPool) return; // 无池不 Spawn，特效宁缺毋滥保帧率
	const FTransform Transform(Rotation, Location);
	if (ALDPooledEffect* Effect = Cast<ALDPooledEffect>(ObjectPool->Acquire(EffectClass, Transform)))
	{
		Effect->PlayEffect(ObjectPool);
	}
}

void ALDWeaponBase::BroadcastAmmoChanged()
{
	OnAmmoChanged.Broadcast(AmmoInMagazine, GetReserveAmmo());
}

void ALDWeaponBase::BroadcastDurabilityChanged(bool bForce)
{
	const float MaxDurability = Data ? Data->MaxDurability : 0.f;
	// 状态档与 GetEffectiveDamage 的钝刃判定同源（低于阈值
	// 才钝刃）：百分比没变但跨钝刃/损坏线也要广播，HUD
	// 标色文案不滞后一档。
	int32 State = 0; // 0 正常
	if (!Data || MaxDurability <= 0.f)
	{
		State = 3; // 不损坏/无数据：HUD 隐藏耐久条
	}
	else if (IsBroken())
	{
		State = 2;
	}
	else if (Data->WornThresholdFraction > 0.f
		&& GetDurabilityFraction() < Data->WornThresholdFraction)
	{
		State = 1; // 钝刃
	}
	const int32 Percent = (MaxDurability > 0.f)
		? FMath::Clamp(FMath::RoundToInt(GetDurabilityFraction() * 100.f), 0, 100)
		: 100;
	if (!bForce && Percent == LastBroadcastDurabilityPercent
		&& State == LastBroadcastDurabilityState)
	{
		return; // 显示值没变：不广播、不刷 UI（手机口径）
	}
	LastBroadcastDurabilityPercent = Percent;
	LastBroadcastDurabilityState = State;
	OnDurabilityChanged.Broadcast(Durability, MaxDurability);
}

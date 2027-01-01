#include "Combat/LDCombatComponent.h"
#include "Combat/LDThrowable.h"
#include "Combat/LDFlare.h"
#include "World/LDNoiseDecoy.h"
#include "Audio/LDAudioManager.h"
#include "Combat/LDWeaponBase.h"
#include "Combat/LDMeleeWeapon.h"
#include "Combat/LDRangedWeapon.h"
#include "Combat/LDBowWeapon.h" // IsCurrentWeaponCharging 拉弓判定（只读 IsDrawing）
#include "Combat/LDCombatData.h"
#include "LDObjectPool.h"
#include "Systems/LDInventoryComponent.h"
#include "Systems/LDItemTypes.h"
#include "Systems/LDSaveSubsystem.h"
#include "LDInfectedCharacter.h"
#include "Systems/LDAmmoCoatingComponent.h" // 涂层命中钩子转发
#include "Camera/CameraComponent.h"
#include "GameFramework/Character.h"
#include "Kismet/GameplayStatics.h"
#include "Engine/World.h"
#include "TimerManager.h"

namespace
{
// 物品 -> 武器映射表：只登记已有 ULDWeaponData 参数工厂的
// 武器物品，参数走工厂不另编数值。不在表内即未映射、
// 装备入口明确拒绝。已登记：石斧/木棍（近战入 0 槽，
// 2027-01-01 工厂落代码后接通）、木弓（弓入 1 槽，
// 2027-01-01 弓物品登记批：物品表尾部新增 WoodenBow
// + 工作台配方 + 图标后接通）、长夜狙击步枪（枪械入
// 2 槽）。装备/卸下/读档重建全走现有通用流程（弓无
// 弹匣，弹匣装填与返还自动跳过，逐发从背包取箭；
// 耐久照常保留，存档不升版）。
struct FLDWeaponItemMapping
{
	FName ItemId;
	int32 SlotIndex; // 0 近战 / 1 弓 / 2 枪，与 WeaponSlots 下标一致
	TSubclassOf<ALDWeaponBase> WeaponClass;
	ULDWeaponData* (*CreateData)(UObject* Outer);
};

const TArray<FLDWeaponItemMapping>& WeaponItemMappings()
{
	static const TArray<FLDWeaponItemMapping> Mappings = {
		{ LDItems::StoneAxeItemId(), 0,
			TSubclassOf<ALDWeaponBase>(ALDMeleeWeapon::StaticClass()),
			&ULDWeaponData::CreateStoneAxeData },
		{ LDItems::WoodenClubItemId(), 0,
			TSubclassOf<ALDWeaponBase>(ALDMeleeWeapon::StaticClass()),
			&ULDWeaponData::CreateWoodenClubData },
		{ LDItems::WoodenBowItemId(), 1,
			TSubclassOf<ALDWeaponBase>(ALDBowWeapon::StaticClass()),
			&ULDWeaponData::CreateWoodenBowData },
		{ LDItems::SniperRifleItemId(), 2,
			TSubclassOf<ALDWeaponBase>(ALDRangedWeapon::StaticClass()),
			&ULDWeaponData::CreateSniperRifleData },
	};
	return Mappings;
}

const FLDWeaponItemMapping* FindWeaponItemMapping(FName ItemId)
{
	for (const FLDWeaponItemMapping& Mapping : WeaponItemMappings())
	{
		if (Mapping.ItemId == ItemId) return &Mapping;
	}
	return nullptr;
}
} // namespace

ULDCombatComponent::ULDCombatComponent()
{
	PrimaryComponentTick.bCanEverTick = false; // 无常驻 Tick，连发走定时器
	WeaponSlots.SetNum(3);
	EquippedItemIds.SetNum(3);
	ItemEquippedWeapons.SetNum(3);
}

void ULDCombatComponent::BeginPlay()
{
	Super::BeginPlay();
	EquipSlot(CurrentSlot);
}

void ULDCombatComponent::EndPlay(const EEndPlayReason::Type EndPlayReason)
{
	UnbindWeaponFired();
	// 持有者被销毁时回收物品装备生成的武器 Actor，防手持
	// 武器残留场景；关卡切换/退出时 Actor 随世界销毁，
	// 不在此重复 Destroy。蓝图装配武器不归本组件所有。
	if (EndPlayReason == EEndPlayReason::Destroyed)
	{
		for (const TWeakObjectPtr<ALDWeaponBase>& WeakWeapon : ItemEquippedWeapons)
		{
			if (ALDWeaponBase* Weapon = WeakWeapon.Get())
			{
				Weapon->Destroy();
			}
		}
	}
	Super::EndPlay(EndPlayReason);
}

void ULDCombatComponent::BindCurrentWeaponFired()
{
	ALDWeaponBase* Current = GetCurrentWeapon();
	if (BoundFiredWeapon.Get() == Current) return;
	UnbindWeaponFired();
	BoundFiredWeapon = Current;
	if (Current)
	{
		Current->OnFired.AddUniqueDynamic(this, &ULDCombatComponent::HandleWeaponFired);
	}
}

void ULDCombatComponent::UnbindWeaponFired()
{
	if (ALDWeaponBase* Bound = BoundFiredWeapon.Get())
	{
		Bound->OnFired.RemoveDynamic(this, &ULDCombatComponent::HandleWeaponFired);
	}
	BoundFiredWeapon.Reset();
}

void ULDCombatComponent::HandleWeaponFired()
{
	// 只绑当前武器，广播的即出手武器；按值传指针快照，监听方
	// 回调里切枪不影响本次参数。
	OnAttackPerformed.Broadcast(BoundFiredWeapon.Get());
}

void ULDCombatComponent::NotifyUnarmedAttackPerformed()
{
	// 持械攻击只走武器 OnFired 转播（HandleWeaponFired），这里
	// 守卫当前槽为空才广播，保证一次攻击动作只广播一次；
	// Weapon 传 nullptr 表示空手，订阅方须容忍空指针。
	if (GetCurrentWeapon()) return;
	OnAttackPerformed.Broadcast(nullptr);
}

ALDWeaponBase* ULDCombatComponent::GetCurrentWeapon() const
{
	return WeaponSlots.IsValidIndex(CurrentSlot) ? WeaponSlots[CurrentSlot] : nullptr;
}

void ULDCombatComponent::SetWeaponInSlot(int32 SlotIndex, ALDWeaponBase* Weapon)
{
	if (!WeaponSlots.IsValidIndex(SlotIndex)) return;
	EnsureWeaponSlotTracking();
	// 外部（蓝图）换入/清空时，该槽原有物品装备武器先返还
	// 背包并销毁，防 Actor 残留与物品被顶掉丢失；装备流
	// 自身入槽前已清槽，不会走到这里重复返还。
	if (WeaponSlots[SlotIndex] && WeaponSlots[SlotIndex] != Weapon
		&& IsItemEquippedWeapon(SlotIndex))
	{
		ReturnItemWeaponToInventory(SlotIndex);
	}
	else if (ItemEquippedWeapons[SlotIndex].Get() != Weapon)
	{
		// 装备流入槽时已先登记追踪且指针即 Weapon，不清；
		// 外部换入其它武器才清掉旧追踪防误认
		EquippedItemIds[SlotIndex] = NAME_None;
		ItemEquippedWeapons[SlotIndex].Reset();
	}
	WeaponSlots[SlotIndex] = Weapon;
	if (Weapon)
	{
		Weapon->SetOwner(GetOwner());
		Weapon->RefreshWeaponMods(); // 方案按 WeaponId 套用（v17）
		Weapon->ObjectPool = ObjectPool;
		Weapon->SetActorHiddenInGame(SlotIndex != CurrentSlot);
		// 武器挂到手部插槽（骨骼插槽名约定 WeaponSocket，模型线确认后改这里）
		if (ACharacter* Character = Cast<ACharacter>(GetOwner()))
		{
			Weapon->AttachToComponent(Character->GetMesh(),
				FAttachmentTransformRules::SnapToTargetNotIncludingScale, TEXT("WeaponSocket"));
		}
	}
	if (SlotIndex == CurrentSlot)
	{
		BindCurrentWeaponFired();
		OnWeaponEquipped.Broadcast(Weapon);
	}
}

void ULDCombatComponent::EquipSlot(int32 SlotIndex)
{
	if (!WeaponSlots.IsValidIndex(SlotIndex)) return;
	if (SlotIndex != CurrentSlot)
	{
		// 真切槽才收尾射击状态：按住连发/长按攻击不带给
		// 新武器（否则 AutoFireTick 会替新武器开火）；同槽
		// EquipSlot（BeginPlay 对齐显隐、装备流入槽后手持）
		// 不动攻击状态。取消换弹在下方旧武器处。
		CancelAttackHeld();
	}
	if (ALDWeaponBase* Old = GetCurrentWeapon())
	{
		Old->CancelReload();
		if (ALDBowWeapon* OldBow = Cast<ALDBowWeapon>(Old)) OldBow->CancelDraw(); // 拉弓中切枪/背包换枪取消拉弓，不放箭
		Old->SetActorHiddenInGame(true);
	}
	CurrentSlot = SlotIndex;
	if (ALDWeaponBase* New = GetCurrentWeapon())
	{
		New->SetActorHiddenInGame(false);
		New->RefreshWeaponMods(); // 切枪套用该武器改装方案（v17）
	}
	BindCurrentWeaponFired();
	// 瞄准镜覆盖层绑此委托复查：开镜中切到无镜武器立即
	// 收镜恢复 FOV、切到带镜武器直接换倍率（ULDScopeWidget
	// 切枪口径），本组件不直接管镜面/FOV。
	OnWeaponEquipped.Broadcast(GetCurrentWeapon());
}

int32 ULDCombatComponent::GetEquippedWeaponCount() const
{
	int32 Count = 0;
	for (const ALDWeaponBase* Weapon : WeaponSlots)
	{
		if (Weapon) ++Count;
	}
	return Count;
}

FText ULDCombatComponent::GetCurrentWeaponDisplayName() const
{
	const ALDWeaponBase* Weapon = GetCurrentWeapon();
	if (!Weapon)
	{
		return FText::FromString(TEXT("空手"));
	}
	if (Weapon->Data && !Weapon->Data->DisplayName.IsEmpty())
	{
		return Weapon->Data->DisplayName;
	}
	// 无 Data/未填名：按武器栏槽位回退（0 近战/1 弓/2 枪），
	// 蓝图把 WeaponSlots 改长时超范围槽位只报通用名。
	switch (CurrentSlot)
	{
	case 0: return FText::FromString(TEXT("近战"));
	case 1: return FText::FromString(TEXT("弓"));
	case 2: return FText::FromString(TEXT("枪械"));
	default: return FText::FromString(TEXT("武器"));
	}
}

bool ULDCombatComponent::IsCurrentWeaponCharging() const
{
	const ALDBowWeapon* Bow = Cast<ALDBowWeapon>(GetCurrentWeapon());
	return Bow && Bow->IsDrawing();
}

bool ULDCombatComponent::NotifyCoatingHit(int32 WeaponSlot, AActor* Target,
	const FVector& HitLocation, const FVector& HitDirection)
{
	// 只对感染者（含 Boss 子类）调用涂层钩子：打墙/动物/
	// NPC 不算一次攻击动作的涂层结算机会，调用方去重标记
	// 不被白占（霰弹先打中墙、后弹丸打中感染者仍生效）。
	if (!Cast<ALDInfectedCharacter>(Target)) return false;
	AActor* Owner = GetOwner();
	ULDAmmoCoatingComponent* Coating = Owner
		? Owner->FindComponentByClass<ULDAmmoCoatingComponent>() : nullptr;
	if (!Coating) return false;
	Coating->OnWeaponHitAt(Target, WeaponSlot, HitLocation, HitDirection);
	return true;
}

bool ULDCombatComponent::NotifyCoatingHitForWeapon(ALDWeaponBase* Weapon,
	AActor* Target, const FVector& HitLocation, const FVector& HitDirection)
{
	if (!Weapon) return false;
	for (int32 i = 0; i < WeaponSlots.Num(); ++i)
	{
		if (WeaponSlots[i] == Weapon)
		{
			return NotifyCoatingHit(i, Target, HitLocation, HitDirection);
		}
	}
	return false;
}

bool ULDCombatComponent::CycleWeapon(int32 Direction)
{
	const int32 NumSlots = WeaponSlots.Num();
	if (NumSlots <= 0) return false;
	// 拉弓中切枪：EquipSlot 对旧弓 CancelDraw 取消拉弓（不放箭），不再拒绝。
	const int32 Step = Direction < 0 ? -1 : 1;
	for (int32 Offset = 1; Offset <= NumSlots; ++Offset)
	{
		const int32 Candidate =
			((CurrentSlot + Step * Offset) % NumSlots + NumSlots) % NumSlots;
		if (!WeaponSlots[Candidate]) continue; // 跳过空格
		if (Candidate == CurrentSlot)
		{
			return false; // 绕一圈只有当前这一把，无可切换
		}
		EquipSlot(Candidate);
		return true;
	}
	return false; // 一把武器都没有
}

void ULDCombatComponent::CancelAttackHeld()
{
	bAttackHeld = false;
	if (GetWorld())
	{
		GetWorld()->GetTimerManager().ClearTimer(AutoFireTimer);
	}
}

void ULDCombatComponent::GetAim(FVector& OutOrigin, FVector& OutDirection) const
{
	AActor* OwnerActor = GetOwner();
	OutOrigin = OwnerActor ? OwnerActor->GetActorLocation() + FVector(0.f, 0.f, 60.f) : FVector::ZeroVector;
	OutDirection = OwnerActor ? OwnerActor->GetActorForwardVector() : FVector::ForwardVector;
	// 优先用相机方向（第三人称准星对齐），与现有 Interact() 的取向口径一致
	if (OwnerActor)
	{
		if (UCameraComponent* Camera = OwnerActor->FindComponentByClass<UCameraComponent>())
		{
			OutOrigin = Camera->GetComponentLocation();
			OutDirection = Camera->GetForwardVector();
		}
	}
	OutDirection = ApplyAimAssist(OutOrigin, OutDirection);
}

FVector ULDCombatComponent::ApplyAimAssist(const FVector& Origin, const FVector& Direction) const
{
	ALDWeaponBase* Weapon = GetCurrentWeapon();
	if (!Weapon || !Weapon->Data || AimAssistConeDegrees <= 0.f) return Direction;
	if (Weapon->Data->WeaponType == ELDWeaponType::Melee) return Direction; // 近战不吸附

	// 找准星锥角内、离准星最近的感染者（只在开火瞬间查一次，不常驻扫描）
	TArray<AActor*> Infected;
	UGameplayStatics::GetAllActorsOfClass(this, ALDInfectedCharacter::StaticClass(), Infected);
	const float CosCone = FMath::Cos(FMath::DegreesToRadians(AimAssistConeDegrees));
	AActor* Best = nullptr;
	float BestCos = CosCone;
	for (AActor* Candidate : Infected)
	{
		if (!Candidate || Candidate->IsHidden()) continue; // 池中隐藏的跳过
		const FVector ToTarget = Candidate->GetActorLocation() + FVector(0.f, 0.f, 40.f) - Origin;
		const float Dist = ToTarget.Size();
		if (Dist > AimAssistMaxRange || Dist < 1.f) continue;
		const float Cos = FVector::DotProduct(Direction, ToTarget / Dist);
		if (Cos > BestCos)
		{
			BestCos = Cos;
			Best = Candidate;
		}
	}
	if (!Best) return Direction;
	const FVector ToBest = (Best->GetActorLocation() + FVector(0.f, 0.f, 40.f) - Origin).GetSafeNormal();
	return FMath::Lerp(Direction, ToBest, AimAssistStrength).GetSafeNormal();
}

void ULDCombatComponent::PressAttack()
{
	ALDWeaponBase* Weapon = GetCurrentWeapon();
	if (!Weapon) return;
	bAttackHeld = true;
	FVector Origin, Direction;
	GetAim(Origin, Direction);
	Weapon->TryFire(Origin, Direction);
	// 连发枪：按住期间定时器反复 TryFire（射速由武器 FireInterval 节流，定时器 20Hz 足够）
	if (Weapon->Data && Weapon->Data->bAutomatic)
	{
		GetWorld()->GetTimerManager().SetTimer(AutoFireTimer, this, &ULDCombatComponent::AutoFireTick, 0.05f, true);
	}
}

void ULDCombatComponent::AutoFireTick()
{
	if (!bAttackHeld)
	{
		GetWorld()->GetTimerManager().ClearTimer(AutoFireTimer);
		return;
	}
	if (ALDWeaponBase* Weapon = GetCurrentWeapon())
	{
		FVector Origin, Direction;
		GetAim(Origin, Direction);
		Weapon->TryFire(Origin, Direction);
	}
}

void ULDCombatComponent::ReleaseAttack()
{
	bAttackHeld = false;
	GetWorld()->GetTimerManager().ClearTimer(AutoFireTimer);
	if (ALDWeaponBase* Weapon = GetCurrentWeapon())
	{
		FVector Origin, Direction;
		GetAim(Origin, Direction);
		Weapon->StopFire(Origin, Direction); // 弓松开放箭在此生效
	}
}

void ULDCombatComponent::PressReload()
{
	if (ALDWeaponBase* Weapon = GetCurrentWeapon())
	{
		Weapon->StartReload();
	}
}

// ---- 物品 -> 武器栏装备流 ----

void ULDCombatComponent::EnsureWeaponSlotTracking()
{
	// WeaponSlots 可在蓝图 Details 改长度，追踪数组跟随对齐
	if (EquippedItemIds.Num() != WeaponSlots.Num())
	{
		EquippedItemIds.SetNum(WeaponSlots.Num());
	}
	if (ItemEquippedWeapons.Num() != WeaponSlots.Num())
	{
		ItemEquippedWeapons.SetNum(WeaponSlots.Num());
	}
}

bool ULDCombatComponent::IsWeaponItem(FName ItemId) const
{
	return FindWeaponItemMapping(ItemId) != nullptr;
}

int32 ULDCombatComponent::GetWeaponSlotForItem(FName ItemId) const
{
	const FLDWeaponItemMapping* Mapping = FindWeaponItemMapping(ItemId);
	return Mapping ? Mapping->SlotIndex : -1;
}

bool ULDCombatComponent::IsItemEquippedWeapon(int32 SlotIndex) const
{
	return WeaponSlots.IsValidIndex(SlotIndex)
		&& ItemEquippedWeapons.IsValidIndex(SlotIndex)
		&& WeaponSlots[SlotIndex]
		&& ItemEquippedWeapons[SlotIndex].Get() == WeaponSlots[SlotIndex];
}

FName ULDCombatComponent::GetEquippedItemId(int32 SlotIndex) const
{
	return IsItemEquippedWeapon(SlotIndex) && EquippedItemIds.IsValidIndex(SlotIndex)
		? EquippedItemIds[SlotIndex] : NAME_None;
}

ALDWeaponBase* ULDCombatComponent::SpawnWeaponForItem(FName ItemId)
{
	const FLDWeaponItemMapping* Mapping = FindWeaponItemMapping(ItemId);
	AActor* OwnerActor = GetOwner();
	if (!Mapping || !OwnerActor || !GetWorld()) return nullptr;
	FActorSpawnParameters SpawnParams;
	SpawnParams.Owner = OwnerActor;
	SpawnParams.SpawnCollisionHandlingOverride =
		ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
	ALDWeaponBase* Weapon = GetWorld()->SpawnActor<ALDWeaponBase>(
		Mapping->WeaponClass, OwnerActor->GetActorTransform(), SpawnParams);
	if (!Weapon) return nullptr;
	// 参数走现有工厂（Outer=武器 Actor，数据随 Actor 存活）；
	// InitWeapon 给满耐久/满弹匣，调用方按格耐久与备弹覆盖
	Weapon->InitWeapon(Mapping->CreateData(Weapon), OwnerActor);
	Weapon->SetActorHiddenInGame(true); // 入槽后由 SetWeaponInSlot/EquipSlot 决定显隐
	return Weapon;
}

void ULDCombatComponent::ReturnItemWeaponToInventory(int32 SlotIndex)
{
	EnsureWeaponSlotTracking();
	ALDWeaponBase* Weapon = WeaponSlots.IsValidIndex(SlotIndex)
		? WeaponSlots[SlotIndex] : nullptr;
	const FName ItemId = EquippedItemIds.IsValidIndex(SlotIndex)
		? EquippedItemIds[SlotIndex] : NAME_None;
	WeaponSlots[SlotIndex] = nullptr;
	EquippedItemIds[SlotIndex] = NAME_None;
	ItemEquippedWeapons[SlotIndex].Reset();
	if (!Weapon) return;
	Weapon->CancelReload();
	// 拉弓中卸下/被替换：取消拉弓不放箭（箭在放箭时才
	// 扣，取消不扣箭/耐久），清体力定时器再销毁 Actor
	if (ALDBowWeapon* Bow = Cast<ALDBowWeapon>(Weapon)) Bow->CancelDraw();
	AActor* OwnerActor = GetOwner();
	ULDInventoryComponent* Inventory = OwnerActor
		? OwnerActor->FindComponentByClass<ULDInventoryComponent>() : nullptr;
	if (Inventory && !ItemId.IsNone())
	{
		// 弹匣内子弹先返还备弹（满包进溢出暂存，不吞不复制）
		if (Weapon->Data && Weapon->AmmoInMagazine > 0)
		{
			const FName AmmoName =
				LDCombatStatics::AmmoResourceName(Weapon->Data->AmmoType);
			if (!AmmoName.IsNone())
			{
				Inventory->GrantItems(
					{ FLDItemAmount(AmmoName, Weapon->AmmoInMagazine) });
			}
		}
		if (Weapon->Data && Weapon->Data->MaxDurability <= 0.f)
		{
			// 无耐久概念的武器：普通返还，不走带耐久单件口径
			Inventory->GrantItems({ FLDItemAmount(ItemId, 1) });
		}
		else if (Weapon->Durability > 0.f)
		{
			// 带当前耐久返还（独占一格/满包进带耐久溢出暂存，
			// 与护甲卸下同口径，不刷满、不合并）
			Inventory->GrantItemWithDurability(ItemId, Weapon->Durability);
		}
		// Durability<=0 已损坏：不返还物品（护甲损坏同口径），
		// 上方弹匣子弹已返还，Actor 下方销毁不残留
	}
	Weapon->Destroy();
}

bool ULDCombatComponent::EquipWeaponFromInventorySlot(int32 InventorySlotIndex)
{
	AActor* OwnerActor = GetOwner();
	ULDInventoryComponent* Inventory = OwnerActor
		? OwnerActor->FindComponentByClass<ULDInventoryComponent>() : nullptr;
	if (!Inventory) return false;
	const TArray<FLDItemStack> Slots = Inventory->GetSlots();
	if (!Slots.IsValidIndex(InventorySlotIndex) || Slots[InventorySlotIndex].IsEmpty())
	{
		return false;
	}
	const FLDItemStack Stack = Slots[InventorySlotIndex];
	const FLDWeaponItemMapping* Mapping = FindWeaponItemMapping(Stack.ItemId);
	if (!Mapping) return false; // 未映射物品明确回退，不扣物
	if (Stack.Durability == 0.f) return false; // 已损坏件不装备（护甲同口径）
	const int32 SlotIndex = Mapping->SlotIndex;
	if (!WeaponSlots.IsValidIndex(SlotIndex)) return false;
	EnsureWeaponSlotTracking();
	// 同槽被蓝图/关卡装配武器占用时拒绝，不顶掉不属于
	// 装备流的武器；同槽物品装备武器则下方替换返还
	if (WeaponSlots[SlotIndex] && !IsItemEquippedWeapon(SlotIndex))
	{
		return false;
	}
	// 先生成后取出：生成失败背包原样不动
	ALDWeaponBase* Weapon = SpawnWeaponForItem(Stack.ItemId);
	if (!Weapon) return false;
	FName TakenId = NAME_None;
	float TakenDurability = -1.f;
	if (!Inventory->TakeOneFromSlot(InventorySlotIndex, TakenId, TakenDurability)
		|| TakenId != Stack.ItemId)
	{
		Weapon->Destroy();
		return false;
	}
	// 同槽旧武器带耐久+弹匣子弹返还并销毁（其弹匣子弹
	// 回到备弹后，新武器下方装填可直接用上，净额不增）
	if (IsItemEquippedWeapon(SlotIndex))
	{
		ReturnItemWeaponToInventory(SlotIndex);
	}
	// 格耐久 >=0 用本件耐久，-1（新制作/旧档）按满耐久
	// （InitWeapon 已给满值）；弹匣从备弹装填，不白给满
	// 弹匣，防装备/卸下循环刷子弹
	const float WearDurability = TakenDurability >= 0.f
		? TakenDurability : Weapon->Durability;
	int32 LoadedAmmo = 0;
	if (Weapon->Data && Weapon->Data->MagazineSize > 0)
	{
		const FName AmmoName =
			LDCombatStatics::AmmoResourceName(Weapon->Data->AmmoType);
		if (!AmmoName.IsNone())
		{
			const int32 Want = FMath::Min(Weapon->GetEffectiveMagazineSize(),
				Inventory->CountItem(AmmoName));
			if (Want > 0 && Inventory->RemoveItem(AmmoName, Want))
			{
				LoadedAmmo = Want;
			}
		}
	}
	Weapon->RestoreState(WearDurability, LoadedAmmo);
	EquippedItemIds[SlotIndex] = Stack.ItemId;
	ItemEquippedWeapons[SlotIndex] = Weapon;
	SetWeaponInSlot(SlotIndex, Weapon);
	EquipSlot(SlotIndex); // 装备即手持（战斗按钮常驻、物品栏布局不动）
	ULDSaveSubsystem::MarkDirty(GetWorld());
	return true;
}

bool ULDCombatComponent::UnequipWeaponSlot(int32 SlotIndex)
{
	if (!IsItemEquippedWeapon(SlotIndex)) return false;
	ReturnItemWeaponToInventory(SlotIndex);
	if (SlotIndex == CurrentSlot)
	{
		BindCurrentWeaponFired();
		OnWeaponEquipped.Broadcast(nullptr);
	}
	ULDSaveSubsystem::MarkDirty(GetWorld());
	return true;
}

bool ULDCombatComponent::RestoreEquippedWeaponFromSave(int32 SlotIndex,
	FName WeaponId, float InDurability, int32 InAmmoInMagazine)
{
	// 映射以 ItemId 为键，现登记武器 ItemId 与 WeaponId
	// 同值（石斧/木棍/木弓/狙击枪）；将来两者不一致的武器须在映射表
	// 另加 WeaponId 字段再扩展此处
	const FLDWeaponItemMapping* Mapping = FindWeaponItemMapping(WeaponId);
	if (!Mapping || Mapping->SlotIndex != SlotIndex
		|| !WeaponSlots.IsValidIndex(SlotIndex))
	{
		return false;
	}
	EnsureWeaponSlotTracking();
	if (WeaponSlots[SlotIndex])
	{
		// 槽内已是同一物品武器只恢复数值；被其它武器
		// 占用不顶掉，返回 false 由调用方按原口径跳过
		if (!IsItemEquippedWeapon(SlotIndex)
			|| EquippedItemIds[SlotIndex] != WeaponId)
		{
			return false;
		}
		WeaponSlots[SlotIndex]->RestoreState(
			FMath::Max(0.f, InDurability), FMath::Max(0, InAmmoInMagazine));
		return true;
	}
	ALDWeaponBase* Weapon = SpawnWeaponForItem(WeaponId);
	if (!Weapon) return false;
	Weapon->RestoreState(
		FMath::Max(0.f, InDurability), FMath::Max(0, InAmmoInMagazine));
	EquippedItemIds[SlotIndex] = WeaponId;
	ItemEquippedWeapons[SlotIndex] = Weapon;
	SetWeaponInSlot(SlotIndex, Weapon); // 当前槽显隐由读档后 EquipSlot 统一决定
	return true;
}

// ---- 投掷物（2027-01-01）----

int32 ULDCombatComponent::GetThrowableCount(ELDThrowableKind Kind) const
{
	const AActor* OwnerActor = GetOwner();
	const ULDInventoryComponent* Inventory = OwnerActor
		? OwnerActor->FindComponentByClass<ULDInventoryComponent>() : nullptr;
	return Inventory ? Inventory->CountItem(ALDThrowable::ItemIdForKind(Kind)) : 0;
}

float ULDCombatComponent::GetThrowCooldownRemaining() const
{
	if (!GetWorld()) return 0.f;
	return FMath::Max(0.f,
		ThrowCooldownSeconds - (GetWorld()->GetTimeSeconds() - LastThrowTime));
}

bool ULDCombatComponent::TryThrowThrowable(ELDThrowableKind Kind)
{
	AActor* OwnerActor = GetOwner();
	if (!OwnerActor || !GetWorld()) return false;
	if (GetThrowCooldownRemaining() > 0.f) return false;

	ULDInventoryComponent* Inventory =
		OwnerActor->FindComponentByClass<ULDInventoryComponent>();
	const FName ItemId = ALDThrowable::ItemIdForKind(Kind);
	if (!Inventory || Inventory->CountItem(ItemId) <= 0) return false;

	// 瞄准：相机前向（与 GetAim 同取向口径）但不走瞄准辅助
	// 吸附；出生点在身前上方，避免出手即撞身前几何
	FVector Origin = OwnerActor->GetActorLocation() + FVector(0.f, 0.f, 60.f);
	FVector Direction = OwnerActor->GetActorForwardVector();
	if (UCameraComponent* Camera = OwnerActor->FindComponentByClass<UCameraComponent>())
	{
		Direction = Camera->GetForwardVector();
	}
	// 上抛角：绕相机右轴抬高方向（右轴取方向与世界上向叉乘，
	// 方向近竖直时叉乘退化则保持原方向不抬）
	const FVector Right = FVector::CrossProduct(Direction, FVector::UpVector);
	if (!Right.IsNearlyZero())
	{
		Direction = Direction.RotateAngleAxis(ThrowUpAngleDegrees,
			Right.GetSafeNormal()).GetSafeNormal();
	}
	const FVector SpawnLocation = Origin + OwnerActor->GetActorForwardVector() * 70.f
		+ FVector(0.f, 0.f, 30.f);
	const FTransform SpawnTransform(FRotator::ZeroRotator, SpawnLocation);
	const FVector Velocity = Direction * ALDThrowable::DefaultConfig(Kind).ThrowSpeed;

	// 生成：优先对象池（与投射物同口径），无池直接 Spawn 兜底
	TSubclassOf<ALDThrowable> SpawnClass = ThrowableClass
		? ThrowableClass : TSubclassOf<ALDThrowable>(ALDThrowable::StaticClass());
	ALDThrowable* Throwable = nullptr;
	if (ObjectPool)
	{
		Throwable = Cast<ALDThrowable>(ObjectPool->Acquire(SpawnClass, SpawnTransform));
	}
	else
	{
		Throwable = GetWorld()->SpawnActor<ALDThrowable>(SpawnClass, SpawnTransform);
	}
	if (!Throwable) return false; // 生成失败不扣物

	// 扣物：生成成功才扣；扣失败（并发改包等极端情况）回收
	// 投掷物不白扔、不进冷却
	if (!Inventory->RemoveItem(ItemId, 1))
	{
		if (ObjectPool) ObjectPool->Release(Throwable);
		else Throwable->Destroy();
		return false;
	}

	LastThrowTime = GetWorld()->GetTimeSeconds();
	Throwable->Launch(Kind, Velocity, OwnerActor, ObjectPool);
	return true;
}

int32 ULDCombatComponent::GetFlareCount() const
{
	const AActor* OwnerActor = GetOwner();
	const ULDInventoryComponent* Inventory = OwnerActor
		? OwnerActor->FindComponentByClass<ULDInventoryComponent>() : nullptr;
	return Inventory ? Inventory->CountItem(ALDFlare::ItemId()) : 0;
}

float ULDCombatComponent::GetFlareCooldownRemaining() const
{
	if (!GetWorld()) return 0.f;
	return FMath::Max(0.f,
		FlareCooldownSeconds - (GetWorld()->GetTimeSeconds() - LastFlareTime));
}

int32 ULDCombatComponent::GetActiveFlareCount() const
{
	int32 Count = 0;
	for (const TWeakObjectPtr<ALDFlare>& WeakFlare : ActiveFlares)
	{
		if (const ALDFlare* Flare = WeakFlare.Get())
		{
			if (Flare->IsBurning()) ++Count;
		}
	}
	return Count;
}

void ULDCombatComponent::HandleFlareLaunched(ALDFlare* Flare)
{
	if (!Flare) return;
	if (ULDAudioManager* Audio = ULDAudioManager::Get(this))
	{
		Audio->PlayFlareLaunch(Flare->GetActorLocation());
	}
}

void ULDCombatComponent::HandleFlareDeployed(ALDFlare* Flare)
{
	if (!Flare) return;
	if (ULDAudioManager* Audio = ULDAudioManager::Get(this))
	{
		Audio->PlayFlareDeploy(Flare->GetActorLocation());
	}
}

void ULDCombatComponent::HandleFlareExtinguished(ALDFlare* Flare)
{
	// 熄灭音（集成批）：广播在回池隐藏前、位置仍是熄灭点；
	// 燃烧循环已在广播前开始淡出，两声叠播即交叉淡变，
	// 不手动停循环/加延迟（见 Docs/WaterFlareAudio.md）。
	if (!Flare) return;
	if (ULDAudioManager* Audio = ULDAudioManager::Get(this))
	{
		Audio->PlayFlareExtinguish(Flare->GetActorLocation());
	}
}

bool ULDCombatComponent::TryLaunchFlare()
{
	AActor* OwnerActor = GetOwner();
	if (!OwnerActor || !GetWorld()) return false;
	if (GetFlareCooldownRemaining() > 0.f) return false;

	ULDInventoryComponent* Inventory =
		OwnerActor->FindComponentByClass<ULDInventoryComponent>();
	if (!Inventory || Inventory->CountItem(ALDFlare::ItemId()) <= 0) return false;

	// 在场上限：先清理失效/已熄灭的弱引用再计数（池回收的
	// 照明弹 IsBurning 为 false，不占名额）
	ActiveFlares.RemoveAll([](const TWeakObjectPtr<ALDFlare>& WeakFlare)
	{
		const ALDFlare* Flare = WeakFlare.Get();
		return !Flare || !Flare->IsBurning();
	});
	if (GetActiveFlareCount() >= FMath::Max(1, MaxActiveFlares)) return false;

	// 方向：相机前向（与投掷同口径，不走瞄准辅助），仰角
	// 抬至至少 55 度保证升空高度；玩家已抬更高则保留
	FVector Direction = OwnerActor->GetActorForwardVector();
	if (UCameraComponent* Camera = OwnerActor->FindComponentByClass<UCameraComponent>())
	{
		Direction = Camera->GetForwardVector();
	}
	FRotator LaunchRotation = Direction.Rotation();
	LaunchRotation.Pitch = FMath::Max(LaunchRotation.Pitch, 55.f);
	LaunchRotation.Roll = 0.f;
	Direction = LaunchRotation.Vector().GetSafeNormal();

	const FVector Origin = OwnerActor->GetActorLocation() + FVector(0.f, 0.f, 60.f);
	const FVector SpawnLocation = Origin + OwnerActor->GetActorForwardVector() * 70.f
		+ FVector(0.f, 0.f, 30.f);
	const FTransform SpawnTransform(FRotator::ZeroRotator, SpawnLocation);

	// 生成：优先对象池（与投掷物共用），无池直接 Spawn 兜底
	TSubclassOf<ALDFlare> SpawnClass = FlareClass
		? FlareClass : TSubclassOf<ALDFlare>(ALDFlare::StaticClass());
	ALDFlare* Flare = nullptr;
	if (ObjectPool)
	{
		Flare = Cast<ALDFlare>(ObjectPool->Acquire(SpawnClass, SpawnTransform));
	}
	else
	{
		Flare = GetWorld()->SpawnActor<ALDFlare>(SpawnClass, SpawnTransform);
	}
	if (!Flare) return false; // 生成失败不扣物

	// 扣物：生成成功才扣；扣失败回收照明弹不白发、不进冷却
	if (!Inventory->RemoveItem(ALDFlare::ItemId(), 1))
	{
		if (ObjectPool) ObjectPool->Release(Flare);
		else Flare->Destroy();
		return false;
	}

	// 音效委托在 BeginLaunch 前绑（发射广播在 BeginLaunch 内，
	// 绑晚了第一声就丢）；池复用的照明弹 AddUniqueDynamic
	// 防重复绑导致双声
	Flare->OnFlareLaunched.AddUniqueDynamic(
		this, &ULDCombatComponent::HandleFlareLaunched);
	Flare->OnFlareDeployed.AddUniqueDynamic(
		this, &ULDCombatComponent::HandleFlareDeployed);
	Flare->OnFlareExtinguished.AddUniqueDynamic(
		this, &ULDCombatComponent::HandleFlareExtinguished);
	ActiveFlares.Add(Flare);
	LastFlareTime = GetWorld()->GetTimeSeconds();
	Flare->BeginLaunch(Direction, FlareLaunchSpeed, OwnerActor, ObjectPool);
	return true;
}

// ---- 噪音诱饵「锈铃罐」（2027-01-01 集成批）----

int32 ULDCombatComponent::GetNoiseDecoyCount() const
{
	const AActor* OwnerActor = GetOwner();
	const ULDInventoryComponent* Inventory = OwnerActor
		? OwnerActor->FindComponentByClass<ULDInventoryComponent>() : nullptr;
	return Inventory ? Inventory->CountItem(ALDNoiseDecoy::ItemId()) : 0;
}

float ULDCombatComponent::GetNoiseDecoyCooldownRemaining() const
{
	if (!GetWorld()) return 0.f;
	return FMath::Max(0.f,
		NoiseDecoyCooldownSeconds - (GetWorld()->GetTimeSeconds() - LastNoiseDecoyTime));
}

int32 ULDCombatComponent::GetActiveNoiseDecoyCount() const
{
	int32 Count = 0;
	for (const TWeakObjectPtr<ALDNoiseDecoy>& WeakDecoy : ActiveNoiseDecoys)
	{
		if (const ALDNoiseDecoy* Decoy = WeakDecoy.Get())
		{
			if (Decoy->IsActive()) ++Count;
		}
	}
	return Count;
}

bool ULDCombatComponent::TryThrowNoiseDecoy()
{
	AActor* OwnerActor = GetOwner();
	if (!OwnerActor || !GetWorld()) return false;
	if (GetNoiseDecoyCooldownRemaining() > 0.f) return false;

	ULDInventoryComponent* Inventory =
		OwnerActor->FindComponentByClass<ULDInventoryComponent>();
	if (!Inventory || Inventory->CountItem(ALDNoiseDecoy::ItemId()) <= 0) return false;

	// 在场上限：先清理失效/已哑火的弱引用再计数（IsActive
	// 含飞行段，飞行中的罐子也占名额，防连扔三罐在空中；
	// 池回收的罐子 IsActive 为 false，不占名额，同照明弹）
	ActiveNoiseDecoys.RemoveAll([](const TWeakObjectPtr<ALDNoiseDecoy>& WeakDecoy)
	{
		const ALDNoiseDecoy* Decoy = WeakDecoy.Get();
		return !Decoy || !Decoy->IsActive();
	});
	if (GetActiveNoiseDecoyCount() >= FMath::Max(1, MaxActiveNoiseDecoys)) return false;

	// 瞄准：相机前向（与投掷物同口径，不走瞄准辅助吸附）
	// + 共用上抛角；出生点在身前上方，避免出手即撞身前几何
	FVector Origin = OwnerActor->GetActorLocation() + FVector(0.f, 0.f, 60.f);
	FVector Direction = OwnerActor->GetActorForwardVector();
	if (UCameraComponent* Camera = OwnerActor->FindComponentByClass<UCameraComponent>())
	{
		Direction = Camera->GetForwardVector();
	}
	const FVector Right = FVector::CrossProduct(Direction, FVector::UpVector);
	if (!Right.IsNearlyZero())
	{
		Direction = Direction.RotateAngleAxis(ThrowUpAngleDegrees,
			Right.GetSafeNormal()).GetSafeNormal();
	}
	const FVector SpawnLocation = Origin + OwnerActor->GetActorForwardVector() * 70.f
		+ FVector(0.f, 0.f, 30.f);
	const FTransform SpawnTransform(FRotator::ZeroRotator, SpawnLocation);

	// 生成：优先对象池（与投掷物/照明弹共用），无池直接
	// Spawn 兜底。走 Acquire+BeginThrow 两段式（不用静态
	// ThrowDecoy 一把梭）：生成成功才扣物，扣物失败回收
	// 罐子且未播出手声、不进冷却（Docs/NoiseDecoy.md §5.3）
	TSubclassOf<ALDNoiseDecoy> SpawnClass = NoiseDecoyClass
		? NoiseDecoyClass : TSubclassOf<ALDNoiseDecoy>(ALDNoiseDecoy::StaticClass());
	ALDNoiseDecoy* Decoy = nullptr;
	if (ObjectPool)
	{
		Decoy = Cast<ALDNoiseDecoy>(ObjectPool->Acquire(SpawnClass, SpawnTransform));
	}
	else
	{
		Decoy = GetWorld()->SpawnActor<ALDNoiseDecoy>(SpawnClass, SpawnTransform);
	}
	if (!Decoy) return false; // 生成失败不扣物

	// 扣物：生成成功才扣；扣失败回收罐子不白扔、不进冷却
	if (!Inventory->RemoveItem(ALDNoiseDecoy::ItemId(), 1))
	{
		if (ObjectPool) ObjectPool->Release(Decoy);
		else Decoy->Destroy();
		return false;
	}

	ActiveNoiseDecoys.Add(Decoy);
	LastNoiseDecoyTime = GetWorld()->GetTimeSeconds();
	// 初速大小取罐子自身 Config（蓝图子类改 ThrowSpeed
	// 跟随；BeginThrow 内出手破空声自播，不另绑委托）
	Decoy->BeginThrow(Direction * FMath::Max(Decoy->Config.ThrowSpeed, 1.f),
		OwnerActor, ObjectPool);
	return true;
}

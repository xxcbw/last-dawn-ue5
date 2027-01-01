#pragma once
#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "Combat/LDCombatTypes.h"
#include "Systems/LDWeaponModComponent.h" // FLDWeaponModModifiers 缓存（v17）
#include "TimerManager.h"
#include "LDWeaponBase.generated.h"

class ULDWeaponData;
class ULDWeaponModVisualsComponent;
class UStaticMeshComponent;
class UMaterialInstanceDynamic;
class ALDObjectPool;
class ALDPooledEffect;

// 武器基类：数据驱动（ULDWeaponData）、耐久、弹药/换弹、攻击冷却。
// 子类：ALDMeleeWeapon / ALDRangedWeapon（枪，即时命中）/ ALDBowWeapon（蓄力投射物）。
// 备弹存在玩家背包（ALDPlayerCharacter::Inventory，资源名见 ELDAmmoType），
// 弹匣内子弹存在武器上；无玩家背包时（NPC 持械）用内部备弹计数兜底。
// 手机口径：无 Tick，冷却/换弹全用时间戳与定时器；特效走对象池。
DECLARE_DYNAMIC_MULTICAST_DELEGATE(FOnLDWeaponFired);
DECLARE_DYNAMIC_MULTICAST_DELEGATE_TwoParams(FOnLDWeaponAmmoChanged, int32, InMagazine, int32, Reserve);
DECLARE_DYNAMIC_MULTICAST_DELEGATE(FOnLDWeaponReloadStarted);
DECLARE_DYNAMIC_MULTICAST_DELEGATE(FOnLDWeaponReloadFinished);
DECLARE_DYNAMIC_MULTICAST_DELEGATE(FOnLDWeaponBroken);
// 耐久变化（HUD 耐久条用）：当前耐久 + 上限（上限 <=0 = 不损坏）。
// 广播口径见 BroadcastDurabilityChanged：整数百分比或
// 正常/钝刃/损坏状态变化才广播，连发不逐发刷 UI。
DECLARE_DYNAMIC_MULTICAST_DELEGATE_TwoParams(FOnLDWeaponDurabilityChanged, float, InDurability, float, InMaxDurability);

UCLASS(Abstract, Blueprintable)
class LASTDAWN_API ALDWeaponBase : public AActor
{
	GENERATED_BODY()
public:
	ALDWeaponBase();

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Weapon") UStaticMeshComponent* Mesh;
	// 配件外观挂件（§5.7）：RefreshWeaponMods 按当前方案重刷四槽
	// 显形；无配件全隐藏零负载，锚点在蓝图 Details 校准。
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Weapon") ULDWeaponModVisualsComponent* ModVisuals;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Weapon") ULDWeaponData* Data = nullptr;
	// 特效池与命中特效类（枪口焰/命中火花，蓝图子类挂 Niagara）；为空跳过表现
	UPROPERTY(BlueprintReadWrite, Category = "Weapon") ALDObjectPool* ObjectPool = nullptr;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Weapon") TSubclassOf<ALDPooledEffect> MuzzleEffectClass;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Weapon") TSubclassOf<ALDPooledEffect> ImpactEffectClass;

	UPROPERTY(BlueprintReadOnly, Category = "Weapon") int32 AmmoInMagazine = 0;
	UPROPERTY(BlueprintReadOnly, Category = "Weapon") float Durability = 100.f;
	UPROPERTY(BlueprintReadOnly, Category = "Weapon") bool bReloading = false;

	UPROPERTY(BlueprintAssignable, Category = "Weapon") FOnLDWeaponFired OnFired;
	UPROPERTY(BlueprintAssignable, Category = "Weapon") FOnLDWeaponAmmoChanged OnAmmoChanged;
	UPROPERTY(BlueprintAssignable, Category = "Weapon") FOnLDWeaponReloadStarted OnReloadStarted;
	UPROPERTY(BlueprintAssignable, Category = "Weapon") FOnLDWeaponReloadFinished OnReloadFinished;
	UPROPERTY(BlueprintAssignable, Category = "Weapon") FOnLDWeaponBroken OnBroken;
	UPROPERTY(BlueprintAssignable, Category = "Weapon") FOnLDWeaponDurabilityChanged OnDurabilityChanged;

	// 装备初始化：绑定持有者、按 Data 初始化耐久/满弹匣（读档恢复走 RestoreState）
	UFUNCTION(BlueprintCallable, Category = "Weapon") virtual void InitWeapon(ULDWeaponData* InData, AActor* InOwner);
	UFUNCTION(BlueprintCallable, Category = "Weapon") void RestoreState(float InDurability, int32 InAmmoInMagazine);
	// 刷新配件修正缓存（v17）：InitWeapon/切枪/OnModsChanged
	// 时调，开火热路径只读 CachedMods 不查组件；无改装组件
	// 或无方案时缓存恒等修正，行为与集成前完全一致。
	UFUNCTION(BlueprintCallable, Category = "Weapon") void RefreshWeaponMods();
	// 有效弹匣容量（配件修正后；无弹匣武器原样返回 <=0）
	UFUNCTION(BlueprintPure, Category = "Weapon") int32 GetEffectiveMagazineSize() const;
	UFUNCTION(BlueprintPure, Category = "Weapon") FLDWeaponModModifiers GetCachedMods() const { return CachedMods; }

	// 尝试攻击：AimOrigin/AimDirection 由持有者相机给出（触屏与键鼠共用）。
	// 返回是否真正出手（冷却/没弹/损坏/体力不足返回 false，HUD 据此给反馈）
	UFUNCTION(BlueprintCallable, Category = "Weapon") virtual bool TryFire(const FVector& AimOrigin, const FVector& AimDirection);
	// 松开攻击键（弓放箭、连发枪停火）；近战/半自动枪可忽略
	UFUNCTION(BlueprintCallable, Category = "Weapon") virtual void StopFire(const FVector& AimOrigin, const FVector& AimDirection) {}
	UFUNCTION(BlueprintCallable, Category = "Weapon") virtual bool StartReload();
	UFUNCTION(BlueprintCallable, Category = "Weapon") void CancelReload();

	UFUNCTION(BlueprintPure, Category = "Weapon") bool IsBroken() const;
	UFUNCTION(BlueprintPure, Category = "Weapon") int32 GetReserveAmmo() const;
	UFUNCTION(BlueprintPure, Category = "Weapon") float GetDurabilityFraction() const;
	// 修理（制作/修理台调用）：恢复耐久，返回实际恢复量
	UFUNCTION(BlueprintCallable, Category = "Weapon") float Repair(float Amount);
	// NPC/无背包场景的内部备弹
	UFUNCTION(BlueprintCallable, Category = "Weapon") void AddReserveAmmoInternal(int32 Amount) { InternalReserveAmmo += Amount; }

protected:
	FLDWeaponModModifiers CachedMods; // 恒等默认，见 RefreshWeaponMods
	float LastFireTime = -100.f;
	int32 InternalReserveAmmo = 0;
	FTimerHandle ReloadTimer;

	// 子类实现具体出手逻辑（判定/投射物），基类已处理冷却/弹药/耐久/体力
	virtual void DoFire(const FVector& AimOrigin, const FVector& AimDirection) {}
	// 弓等蓄力武器覆写：按下开始蓄力而非立即出手
	virtual bool WantsChargeOnPress() const { return false; }

	bool CheckCooldown() const;
	bool ConsumeStamina();
	void ConsumeDurability();
	// 当前伤害（钝刃打折后）
	float GetEffectiveDamage() const;
	FLDDamageInfo MakeDamageInfo() const;
	// 池化特效播放（无池/无类则跳过）
	void PlayPooledEffect(TSubclassOf<ALDPooledEffect> EffectClass, const FVector& Location, const FRotator& Rotation);
	void BroadcastAmmoChanged();
	// 耐久变化广播（节流口径）：整数百分比（四舍五入）或
	// 状态档（0 正常/1 钝刃/2 损坏/3 不损坏或无数据）与上次
	// 广播不同才广播，攻击扣耐久的小步长不逐发刷 UI；
	// bForce=true 无条件广播（InitWeapon/RestoreState 后
	// 让已绑 HUD 对齐真值）。修理回满走非强制路径，百分比
	// 必变（满耐久修理在上层已拦截）照常广播。
	void BroadcastDurabilityChanged(bool bForce = false);
	int32 LastBroadcastDurabilityPercent = -1; // -1 = 从未广播
	int32 LastBroadcastDurabilityState = -1;

private:
	// 武器正式网格末世罩色 MID 缓存（每材质槽一个，
	// LDWeaponMeshCatalog::ApplyToComponent 维护）。UPROPERTY 保活。
	UPROPERTY() TArray<UMaterialInstanceDynamic*> MeshTintMaterials;
	void FinishReload();
	UFUNCTION() void HandleModsChanged(FName WeaponId, ELDWeaponModSlot Slot, FName OldModItemId, FName NewModItemId);
};

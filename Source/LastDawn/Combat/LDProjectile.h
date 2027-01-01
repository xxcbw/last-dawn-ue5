#pragma once
#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "Combat/LDCombatTypes.h"
#include "LDProjectile.generated.h"

class UStaticMeshComponent;
class UStaticMesh;
class UMaterialInterface;
class UMaterialInstanceDynamic;
class ALDObjectPool;

// 投射物发射参数（箭矢/喷吐毒液/Boss 弹幕共用）
USTRUCT(BlueprintType)
struct LASTDAWN_API FLDProjectileConfig
{
	GENERATED_BODY()

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Projectile") FLDDamageInfo Damage;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Projectile") float Speed = 3000.f;
	// 重力倍率：箭矢 0.55（手感抛物线别太垂），毒液 1.0，直射弹幕 0
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Projectile") float GravityScale = 0.55f;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Projectile") float LifetimeSeconds = 4.f;
	// 爆炸/溅射半径（毒液落地溅射、爆炸箭）；0 = 单体命中
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Projectile") float SplashRadius = 0.f;
	// 箭矢回收：命中后按概率在落点生成一支可拾取的箭（资源 Ammo_Arrow）
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Projectile", meta = (ClampMin = "0.0", ClampMax = "1.0")) float RecoverChance = 0.f;
};

// 池化投射物：手动弹道积分 + 线段扫掠命中（不用物理模拟，手机便宜且不穿墙）。
// 子弹走即时命中（LDRangedWeapon），只有箭/毒液/弹幕这种看得见飞的才用投射物。
// 手机口径：仅飞行中 Tick；命中检测每帧一条线段 Trace，数量受对象池上限约束。
// 外观：箭（Damage.DamageType==Arrow）挂 SM_Arrow 正式网格（224 tris、
// 无阴影无碰撞，归一化 70cm）；毒液/弹幕保持默认外观（构造为空网格，
// 蓝图子类可填），共用池复用时 RefreshVisual 互换不残留。
UCLASS()
class LASTDAWN_API ALDProjectile : public AActor
{
	GENERATED_BODY()
public:
	ALDProjectile();

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Projectile") UStaticMeshComponent* Mesh;

	// 从池取出后发射（重置速度/寿命/配置）
	UFUNCTION(BlueprintCallable, Category = "Projectile")
	void Launch(const FVector& Direction, const FLDProjectileConfig& InConfig, AActor* InOwner, ALDObjectPool* InPool);

	virtual void Tick(float DeltaSeconds) override;

private:
	FLDProjectileConfig Config;
	FVector Velocity = FVector::ZeroVector;
	float AgeSeconds = 0.f;
	bool bActive = false;
	ALDObjectPool* ObjectPool = nullptr;

	// 箭矢正式网格（SM_Arrow，LDWeaponMeshCatalog::ResolveArrowSpec）
	// 的罩色 MID 缓存，UPROPERTY 保活；池复用同网格只写参数。
	UPROPERTY(Transient) TArray<UMaterialInstanceDynamic*> ArrowTintMIDs;
	// 首次 Launch 前的默认外观快照（C++ 构造为空网格，蓝图子类
	// 可填毒液团等）：箭网格加载失败回退它，池实例被毒液/Boss
	// 弹幕复用时也恢复它，箭的样子不残留到毒液上。
	UPROPERTY(Transient) UStaticMesh* DefaultMesh = nullptr;
	UPROPERTY(Transient) TArray<UMaterialInterface*> DefaultMaterials;
	FVector DefaultMeshScale = FVector::OneVector;
	bool bDefaultVisualCaptured = false;
	bool bArrowVisualApplied = false;

	// Launch 低频时按种类装配外观：伤害类型 Arrow 挂箭网格，
	// 其余（Spit 毒液/Boss 弹幕）恢复默认外观；不每帧加载。
	void RefreshVisual();
	void RestoreDefaultVisual();
	void OnImpact(const FHitResult& Hit);
	void ApplySplash(const FVector& Center);
	void FinishFlight();
};

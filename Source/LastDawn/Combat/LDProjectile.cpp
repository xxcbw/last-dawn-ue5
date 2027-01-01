#include "Combat/LDProjectile.h"
#include "Combat/LDDamageReceiverComponent.h"
#include "Combat/LDLootDrop.h"
#include "Combat/LDWeaponMeshCatalog.h"
#include "Combat/LDCombatComponent.h" // 弓箭涂层命中钩子
#include "LDSurvivalComponent.h"
#include "LDObjectPool.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/StaticMesh.h"
#include "Engine/World.h"
#include "Materials/MaterialInterface.h"

ALDProjectile::ALDProjectile()
{
	PrimaryActorTick.bCanEverTick = true; // 仅飞行中启用（Launch 打开、回池关闭）
	PrimaryActorTick.bStartWithTickEnabled = false;

	Mesh = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("Mesh"));
	Mesh->SetCollisionEnabled(ECollisionEnabled::NoCollision); // 命中全靠线段 Trace，不走物理
	Mesh->SetCastShadow(false);
	RootComponent = Mesh;
}

void ALDProjectile::Launch(const FVector& Direction, const FLDProjectileConfig& InConfig, AActor* InOwner, ALDObjectPool* InPool)
{
	Config = InConfig;
	ObjectPool = InPool;
	SetOwner(InOwner);
	RefreshVisual(); // Launch 低频装配外观，不在 Tick 里加载网格
	Velocity = Direction.GetSafeNormal() * Config.Speed;
	AgeSeconds = 0.f;
	bActive = true;
	SetActorRotation(Velocity.Rotation());
	SetActorTickEnabled(true);
}

void ALDProjectile::RefreshVisual()
{
	if (!Mesh) return;
	// 首次 Launch 先快照默认外观（构造为空网格；蓝图子类填的
	// 毒液团等也算默认），之后箭/毒液互换都以它为回退基准。
	if (!bDefaultVisualCaptured)
	{
		DefaultMesh = Mesh->GetStaticMesh();
		DefaultMeshScale = Mesh->GetRelativeScale3D();
		DefaultMaterials.Reset();
		for (int32 i = 0; i < Mesh->GetNumMaterials(); ++i)
		{
			DefaultMaterials.Add(Mesh->GetMaterial(i));
		}
		bDefaultVisualCaptured = true;
	}

	// 种类区分复用现有字段：弓的伤害类型为 Arrow（数据工厂
	// LDCombatData 木弓填 ELDDamageType::Arrow，经 MakeDamageInfo
	// 进 Config），感染者喷吐/Boss 弹幕填 Spit。不用 RecoverChance
	// 判箭——回收概率可被数据调成 0，箭仍须有箭的样子。
	// 朝向：Launch/Tick 已把 Actor +X 对齐飞行方向，箭长轴预期
	// 朝 +X（同武器目录口径）；导入后须编辑器目视核对，若长轴
	// 不符在此给 Mesh 加相对旋转校正，不要改 Tick 朝向逻辑。
	if (Config.Damage.DamageType == ELDDamageType::Arrow)
	{
		if (LDWeaponMeshCatalog::ApplyToComponent(Mesh,
			LDWeaponMeshCatalog::ResolveArrowSpec(), ArrowTintMIDs))
		{
			bArrowVisualApplied = true;
		}
		else
		{
			// SM_Arrow 未导入/加载失败：回退默认外观（现状空网格），
			// 不崩、弹道与命中照常；导入后自动生效。
			RestoreDefaultVisual();
		}
	}
	else if (bArrowVisualApplied)
	{
		// 池复用：上一发是箭、这一发是毒液/弹幕，换回默认外观，
		// 毒液不能顶着箭网格飞。
		RestoreDefaultVisual();
	}
	// 非箭且未挂过箭网格：不动组件，保留蓝图默认外观。
	Mesh->SetCollisionEnabled(ECollisionEnabled::NoCollision); // 碰撞走线段扫掠现状
	Mesh->SetCastShadow(false);
}

void ALDProjectile::RestoreDefaultVisual()
{
	if (!Mesh) return;
	// 先清当前网格的全部材质覆写（含箭罩色 MID），再换回默认
	// 网格/缩放/材质，防箭的材质槽残留到默认网格上。
	for (int32 i = 0; i < Mesh->GetNumMaterials(); ++i)
	{
		Mesh->SetMaterial(i, nullptr);
	}
	Mesh->SetStaticMesh(DefaultMesh);
	Mesh->SetRelativeScale3D(DefaultMeshScale);
	for (int32 i = 0; i < DefaultMaterials.Num(); ++i)
	{
		Mesh->SetMaterial(i, DefaultMaterials[i]);
	}
	bArrowVisualApplied = false;
}

void ALDProjectile::Tick(float DeltaSeconds)
{
	Super::Tick(DeltaSeconds);
	if (!bActive) return;
	AgeSeconds += DeltaSeconds;
	if (AgeSeconds >= Config.LifetimeSeconds)
	{
		FinishFlight();
		return;
	}

	// 弹道积分：重力下坠（箭矢抛物线/毒液弧线）
	Velocity.Z -= 980.f * Config.GravityScale * DeltaSeconds;
	const FVector Start = GetActorLocation();
	const FVector End = Start + Velocity * DeltaSeconds;

	// 线段扫掠：本帧位移整段检测，高速箭不穿人/不穿墙
	FHitResult Hit;
	FCollisionQueryParams Params;
	Params.AddIgnoredActor(this);
	if (GetOwner()) Params.AddIgnoredActor(GetOwner());
	if (GetWorld()->LineTraceSingleByChannel(Hit, Start, End, ECC_Pawn, Params) ||
		GetWorld()->LineTraceSingleByChannel(Hit, Start, End, ECC_Visibility, Params))
	{
		SetActorLocation(Hit.ImpactPoint);
		OnImpact(Hit);
		return;
	}

	SetActorLocation(End);
	if (!Velocity.IsNearlyZero())
	{
		SetActorRotation(Velocity.Rotation()); // 箭头朝向飞行方向
	}
}

void ALDProjectile::OnImpact(const FHitResult& Hit)
{
	AActor* Target = Hit.GetActor();
	if (Config.SplashRadius > 0.f)
	{
		ApplySplash(Hit.ImpactPoint);
	}
	else if (Target && Target != GetOwner())
	{
		FLDDamageInfo Info = Config.Damage;
		Info.HitLocation = Hit.ImpactPoint;
		Info.HitDirection = Velocity.GetSafeNormal();
		Info.HitZone = LDCombatStatics::HitZoneFromBone(Hit.BoneName);
		if (ULDDamageReceiverComponent* Receiver = Target->FindComponentByClass<ULDDamageReceiverComponent>())
		{
			Receiver->ApplyDamageInfo(Info);
		}
		else
		{
			// 未挂受击组件的旧目标：直扣兜底（带来源+命中音效；
			// 喷吐毒液打中玩家时目标为玩家、不播命中声，走受伤声）
			ULDDamageReceiverComponent::ApplyDamageWithoutReceiver(Target, Info);
		}
		// 涂层钩子：仅弓箭（Arrow 型）命中调一次，槽位恒
		// 1 弓（飞行中切枪不串槽）；喷吐毒液/Boss 弹幕
		// （Spit 型）与溅射不调。发射者无涂层组件时
		// NotifyCoatingHit 内自然不生效。
		if (Config.Damage.DamageType == ELDDamageType::Arrow && GetOwner())
		{
			if (ULDCombatComponent* Combat = GetOwner()->FindComponentByClass<ULDCombatComponent>())
			{
				Combat->NotifyCoatingHit(1, Target, Hit.ImpactPoint,
					Velocity.GetSafeNormal());
			}
		}
	}

	// 箭矢回收：落点生成可拾取的箭（走池；无池则跳过，不为一支箭 Spawn 新 Actor 堆 GC）
	if (Config.RecoverChance > 0.f && ObjectPool && FMath::FRand() <= Config.RecoverChance)
	{
		const FTransform Transform(FRotator::ZeroRotator, Hit.ImpactPoint + FVector(0.f, 0.f, 30.f));
		if (ALDLootDrop* Drop = Cast<ALDLootDrop>(ObjectPool->Acquire(ALDLootDrop::StaticClass(), Transform)))
		{
			Drop->InitDrop(LDCombatStatics::AmmoResourceName(ELDAmmoType::Arrow), 1, ObjectPool);
		}
	}
	FinishFlight();
}

void ALDProjectile::ApplySplash(const FVector& Center)
{
	// 溅射：球形扫掠一次（落地瞬间单次检测，不持续 Tick 判定）
	TArray<FHitResult> Hits;
	FCollisionShape Sphere = FCollisionShape::MakeSphere(Config.SplashRadius);
	FCollisionQueryParams Params;
	Params.AddIgnoredActor(this);
	if (GetOwner()) Params.AddIgnoredActor(GetOwner());
	if (!GetWorld()->SweepMultiByChannel(Hits, Center, Center, FQuat::Identity, ECC_Pawn, Sphere, Params)) return;

	TSet<AActor*> Damaged; // 同一目标多骨骼命中只结算一次
	for (const FHitResult& Hit : Hits)
	{
		AActor* Target = Hit.GetActor();
		if (!Target || Damaged.Contains(Target)) continue;
		Damaged.Add(Target);
		// 溅射伤害按距离衰减到边缘 40%
		const float Dist = FVector::Dist(Center, Target->GetActorLocation());
		FLDDamageInfo Info = Config.Damage;
		Info.BaseDamage *= LDCombatStatics::DamageFalloff(Dist, Config.SplashRadius * 0.4f, Config.SplashRadius, 0.4f);
		Info.HitLocation = Center;
		Info.HitDirection = (Target->GetActorLocation() - Center).GetSafeNormal();
		if (ULDDamageReceiverComponent* Receiver = Target->FindComponentByClass<ULDDamageReceiverComponent>())
		{
			Receiver->ApplyDamageInfo(Info);
		}
		else
		{
			// 溅射打中无受击组件的旧目标：直扣兜底（带来源+命中音效）
			ULDDamageReceiverComponent::ApplyDamageWithoutReceiver(Target, Info);
		}
	}
}

void ALDProjectile::FinishFlight()
{
	bActive = false;
	SetActorTickEnabled(false);
	if (ObjectPool)
	{
		ObjectPool->Release(this);
	}
	else
	{
		Destroy();
	}
}

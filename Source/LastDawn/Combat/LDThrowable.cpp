#include "Combat/LDThrowable.h"
#include "Audio/LDAudioManager.h"
#include "Combat/LDDamageReceiverComponent.h"
#include "Components/PointLightComponent.h"
#include "Components/SceneComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/StaticMesh.h"
#include "Engine/World.h"
#include "Kismet/GameplayStatics.h"
#include "LDInfectedAIController.h"
#include "LDInfectedCharacter.h"
#include "LDObjectPool.h"
#include "LDQualitySettings.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "Materials/MaterialInterface.h"

namespace
{
	// 末世灰黄染色（占位非白膜）：脏玻璃/锈铁/灰布 + 篝火暖橙
	// 火焰，不用鲜艳网游色。BasicShapeMaterial 颜色参数名 Color，
	// BaseColor/Tint 一并写，母材质换名也生效（同掉落物口径）。
	void TintPiece(UMaterialInstanceDynamic* Mid, const FLinearColor& Color,
		const FLinearColor& Emissive = FLinearColor::Black)
	{
		if (!Mid) return;
		Mid->SetVectorParameterValue(TEXT("Color"), Color);
		Mid->SetVectorParameterValue(TEXT("BaseColor"), Color);
		Mid->SetVectorParameterValue(TEXT("Tint"), Color);
		Mid->SetVectorParameterValue(TEXT("EmissiveColor"), Emissive);
	}

}

UStaticMeshComponent* ALDThrowable::MakePiece(USceneComponent* Root, const TCHAR* Name)
{
	UStaticMeshComponent* Piece = CreateDefaultSubobject<UStaticMeshComponent>(Name);
	Piece->SetupAttachment(Root);
	Piece->SetCollisionEnabled(ECollisionEnabled::NoCollision); // 命中全靠线段 Trace/球扫
	Piece->SetCastShadow(false); // 默认均衡档无阴影，极致档也不为投掷物开
	Piece->SetVisibility(false);
	return Piece;
}

ALDThrowable::ALDThrowable()
{
	PrimaryActorTick.bCanEverTick = true; // 仅飞行中启用（Launch 打开、落地关闭）
	PrimaryActorTick.bStartWithTickEnabled = false;

	USceneComponent* Root = CreateDefaultSubobject<USceneComponent>(TEXT("Root"));
	RootComponent = Root;

	BodyMesh = MakePiece(Root, TEXT("BodyMesh"));
	NeckMesh = MakePiece(Root, TEXT("NeckMesh"));
	WickMesh = MakePiece(Root, TEXT("WickMesh"));
	ScorchDisc = MakePiece(Root, TEXT("ScorchDisc"));
	BlastFlashMesh = MakePiece(Root, TEXT("BlastFlashMesh"));
	FlamePieces.SetNum(MaxFlamePieces);
	for (int32 i = 0; i < MaxFlamePieces; ++i)
	{
		FlamePieces[i] = MakePiece(Root,
			*FString::Printf(TEXT("FlamePiece%d"), i));
	}

	EffectLight = CreateDefaultSubobject<UPointLightComponent>(TEXT("EffectLight"));
	EffectLight->SetupAttachment(Root);
	EffectLight->SetMobility(EComponentMobility::Movable); // 闪烁/闪光改强度需 Movable
	EffectLight->SetLightColor(FLinearColor(FColor(255, 140, 55))); // 篝火暖橙
	EffectLight->SetCastShadows(false);
	EffectLight->SetVisibility(false);
}

FName ALDThrowable::ItemIdForKind(ELDThrowableKind Kind)
{
	return Kind == ELDThrowableKind::PipeBomb ? TEXT("PipeBomb") : TEXT("Molotov");
}

bool ALDThrowable::KindForItemId(FName ItemId, ELDThrowableKind& OutKind)
{
	if (ItemId == TEXT("Molotov")) { OutKind = ELDThrowableKind::Molotov; return true; }
	if (ItemId == TEXT("PipeBomb")) { OutKind = ELDThrowableKind::PipeBomb; return true; }
	return false;
}

FLDThrowableConfig ALDThrowable::DefaultConfig(ELDThrowableKind Kind)
{
	FLDThrowableConfig C;
	if (Kind == ELDThrowableKind::PipeBomb)
	{
		C.ThrowSpeed = 1400.f; // 铁管更重，扔得稍近（换爆炸半径）
		C.EdgeDamageFraction = 0.25f;
	}
	return C;
}

float ALDThrowable::VisualScaleFactor()
{
	// 读法同 LDCameraShake::QualityScaleFactor：流畅档先减一档、
	// 热降级逐级再降，静默不弹窗。极致档可放大（手动档接受
	// 发烫）；均衡默认恒 1.0，不涨默认档负载。
	float Factor = 1.f;
	switch (ULDQualitySettings::GetCurrentTier())
	{
	case ELDQualityTier::Smooth:  Factor = 0.5f; break;
	case ELDQualityTier::Extreme: Factor = 1.6f; break;
	default: break; // Balanced
	}
	const int32 ThermalStep = ULDQualitySettings::GetThermalStep();
	if (ThermalStep > 0)
	{
		Factor *= FMath::Max(0.4f, 1.f - 0.25f * static_cast<float>(ThermalStep));
	}
	return Factor;
}

void ALDThrowable::Launch(ELDThrowableKind InKind, const FVector& InVelocity,
	AActor* InThrower, ALDObjectPool* InPool)
{
	Kind = InKind;
	Config = DefaultConfig(InKind);
	ObjectPool = InPool;
	Thrower = InThrower;
	SetOwner(InThrower);
	Velocity = InVelocity;
	AgeSeconds = 0.f;
	SpinDegrees = 0.f;
	State = EState::Flying;

	// 池复用兜底：上一轮若异常未注销燃烧循环（如回池路径被绕过），
	// 出手前先注销，防旧火焰声跟着飞行中的瓶子走
	if (ULDAudioManager* Audio = ULDAudioManager::Get(this))
	{
		Audio->UnregisterBurnLoop(this);
	}
	EnsureVisuals();
	HideAllEffects();
	RefreshBodyVisual();
	SetBodyVisible(true);
	SetActorTickEnabled(true);
	// 出手破空声（定位出手点；管理器统一管并发/节流/距离裁剪/
	// 切后台静音，无资产静默不崩）
	if (ULDAudioManager* Audio = ULDAudioManager::Get(this))
	{
		Audio->PlayThrowWhoosh(GetActorLocation());
	}
}

void ALDThrowable::Tick(float DeltaSeconds)
{
	Super::Tick(DeltaSeconds);
	if (State != EState::Flying) return;
	AgeSeconds += DeltaSeconds;
	if (AgeSeconds >= Config.MaxFlightSeconds)
	{
		// 超时兜底：在当前位置触发（手雷凌空爆、燃烧瓶凌空碎），
		// 不让投掷物永久飞/永久占池
		OnImpact(GetActorLocation());
		return;
	}

	// 抛物线积分：全量重力（投掷物手感），不用物理模拟
	Velocity.Z -= 980.f * Config.GravityScale * DeltaSeconds;
	const FVector Start = GetActorLocation();
	const FVector End = Start + Velocity * DeltaSeconds;

	// 线段扫掠：本帧位移整段检测，不穿墙/不穿人。投掷者本人
	// 忽略（出手瞬间不自撞；落回脚边靠区域伤害自伤减半结算）
	FHitResult Hit;
	FCollisionQueryParams Params;
	Params.AddIgnoredActor(this);
	if (AActor* ThrowerActor = Thrower.Get()) Params.AddIgnoredActor(ThrowerActor);
	if (GetWorld()->LineTraceSingleByChannel(Hit, Start, End, ECC_Pawn, Params) ||
		GetWorld()->LineTraceSingleByChannel(Hit, Start, End, ECC_Visibility, Params))
	{
		OnImpact(Hit.ImpactPoint);
		return;
	}

	SetActorLocation(End);
	// 翻滚表现：绕横轴转（瓶子/铁管扔出去的翻滚感），落地归零
	SpinDegrees += 540.f * DeltaSeconds;
	SetActorRotation(FRotator(SpinDegrees, GetActorRotation().Yaw, 0.f));
}

void ALDThrowable::OnImpact(const FVector& ImpactPoint)
{
	SetActorTickEnabled(false);
	SetActorLocation(ImpactPoint);
	SetActorRotation(FRotator::ZeroRotator); // 火焰区/焦痕摆正
	SetBodyVisible(false); // 瓶碎/管爆，本体不再显示
	if (Kind == ELDThrowableKind::Molotov)
	{
		IgniteBurnZone(ImpactPoint);
	}
	else
	{
		Explode(ImpactPoint);
	}
}

void ALDThrowable::IgniteBurnZone(const FVector& Center)
{
	// 碎瓶+起火声（定位落点）+ 持续燃烧循环登记（火焰区存活
	// 期间播，熄火/回池/EndPlay 注销；最近 2 处/20m 起 24m 停
	// 迟滞/切后台暂停由管理器管，碎瓶资产尾部火床与循环淡入衔接）
	if (ULDAudioManager* Audio = ULDAudioManager::Get(this))
	{
		Audio->PlayMolotovBreak(Center);
		Audio->RegisterBurnLoop(this);
	}
	State = EState::Burning;
	BurnRemainingSeconds = Config.BurnDurationSeconds;

	// 焦痕盘 + 火焰锥群 + 暖光（数量按画质/热缩放）
	if (ScorchDisc)
	{
		const float DiscScale = Config.BurnRadius * 2.f / 100.f;
		ScorchDisc->SetRelativeLocation(FVector(0.f, 0.f, 2.f));
		ScorchDisc->SetRelativeScale3D(FVector(DiscScale, DiscScale, 0.03f));
		ScorchDisc->SetVisibility(true);
	}
	RefreshFlames(true);
	if (EffectLight)
	{
		EffectLight->SetRelativeLocation(FVector(0.f, 0.f, 90.f));
		EffectLight->SetAttenuationRadius(Config.BurnRadius * 2.6f);
		EffectLight->SetIntensity(1200.f); // 与篝火 BaseLightIntensity 1500 同量级，骨架值
		EffectLight->SetVisibility(true);
	}

	// 落地首跳立即结算（砸中即烧），之后定时器跳伤
	BurnTick();
	if (State != EState::Burning) return; // 首跳已烧完的极端配置兜底
	GetWorldTimerManager().SetTimer(BurnTimer, this, &ALDThrowable::BurnTick,
		FMath::Max(Config.BurnTickInterval, 0.1f), /*bLoop=*/true);
	// 火焰闪烁独立低频定时器（仅燃烧期间，熄火即停）
	GetWorldTimerManager().SetTimer(FlickerTimer, this, &ALDThrowable::FlickerTick,
		0.15f, /*bLoop=*/true);
}

void ALDThrowable::BurnTick()
{
	if (State != EState::Burning) return;
	ApplyAreaDamage(GetActorLocation(), Config.BurnRadius,
		Config.BurnDamagePerTick, ELDDamageType::Fire,
		/*KnockbackImpulse=*/0.f, /*StaggerPower=*/3.f, /*bIsDotTick=*/true);

	BurnRemainingSeconds -= Config.BurnTickInterval;
	if (BurnRemainingSeconds <= 0.f)
	{
		// 熄火：灭焰灭光、停持续燃烧循环（淡出 0.5s），焦痕多留
		// 3 秒再回池（地面痕迹感，期间不结算伤害、只占一个池位）
		if (ULDAudioManager* Audio = ULDAudioManager::Get(this))
		{
			Audio->UnregisterBurnLoop(this);
		}
		GetWorldTimerManager().ClearTimer(BurnTimer);
		GetWorldTimerManager().ClearTimer(FlickerTimer);
		RefreshFlames(false);
		if (EffectLight) EffectLight->SetVisibility(false);
		State = EState::Lingering;
		GetWorldTimerManager().SetTimer(LingerTimer, this,
			&ALDThrowable::FinishToPool, 3.f, /*bLoop=*/false);
	}
}

void ALDThrowable::FlickerTick()
{
	if (State != EState::Burning) return;
	++FlickerPhase;
	RefreshFlames(true); // 按相位微调火焰高度/光强，低频不逐帧
	if (EffectLight)
	{
		EffectLight->SetIntensity(1200.f * ((FlickerPhase % 2 == 0) ? 0.88f : 1.12f));
	}
}

void ALDThrowable::Explode(const FVector& Center)
{
	// 爆炸声先于伤害结算播（定位爆点；Explosion 类别 70m 可闻、
	// 高优先级抢占，口径见 LDAudioManager::PlayPipeBombExplosion）
	if (ULDAudioManager* Audio = ULDAudioManager::Get(this))
	{
		Audio->PlayPipeBombExplosion(Center);
	}
	State = EState::BlastFlash;

	// 一次性范围结算 + 噪音引怪（先伤害后引怪：被炸死的巡逻怪
	// 不再被引，活着的才朝爆点来）
	ApplyAreaDamage(Center, Config.BlastRadius, Config.BlastDamage,
		ELDDamageType::Explosive, /*KnockbackImpulse=*/650.f,
		/*StaggerPower=*/45.f, /*bIsDotTick=*/false);
	AttractInfectedByNoise(Center);

	// 闪光球 + 强光一瞬，焦痕留 2.5 秒回池（同燃烧瓶焦痕口径）
	if (BlastFlashMesh)
	{
		const float FlashScale = Config.BlastRadius * 1.5f / 100.f;
		BlastFlashMesh->SetRelativeLocation(FVector(0.f, 0.f, Config.BlastRadius * 0.35f));
		BlastFlashMesh->SetRelativeScale3D(FVector(FlashScale));
		BlastFlashMesh->SetVisibility(true);
	}
	if (ScorchDisc)
	{
		const float DiscScale = Config.BlastRadius * 1.4f / 100.f;
		ScorchDisc->SetRelativeLocation(FVector(0.f, 0.f, 2.f));
		ScorchDisc->SetRelativeScale3D(FVector(DiscScale, DiscScale, 0.03f));
		ScorchDisc->SetVisibility(true);
	}
	if (EffectLight)
	{
		EffectLight->SetRelativeLocation(FVector(0.f, 0.f, 120.f));
		EffectLight->SetAttenuationRadius(Config.BlastRadius * 3.f);
		EffectLight->SetIntensity(4000.f);
		EffectLight->SetVisibility(true);
	}
	GetWorldTimerManager().SetTimer(LingerTimer, [this]()
	{
		if (BlastFlashMesh) BlastFlashMesh->SetVisibility(false);
		if (EffectLight) EffectLight->SetVisibility(false);
		State = EState::Lingering;
		GetWorldTimerManager().SetTimer(LingerTimer, this,
			&ALDThrowable::FinishToPool, 2.3f, /*bLoop=*/false);
	}, 0.18f, /*bLoop=*/false);
}

void ALDThrowable::ApplyAreaDamage(const FVector& Center, float Radius,
	float BaseDamage, ELDDamageType DamageType, float KnockbackImpulse,
	float StaggerPower, bool bIsDotTick)
{
	if (Radius <= 0.f || BaseDamage <= 0.f || !GetWorld()) return;
	// 球形扫掠一次（落地/每跳瞬间单次检测，不持续 Tick 判定；
	// 同 ALDProjectile::ApplySplash 口径）
	TArray<FHitResult> Hits;
	const FCollisionShape Sphere = FCollisionShape::MakeSphere(Radius);
	FCollisionQueryParams Params;
	Params.AddIgnoredActor(this);
	if (!GetWorld()->SweepMultiByChannel(Hits, Center, Center,
		FQuat::Identity, ECC_Pawn, Sphere, Params))
	{
		return;
	}

	AActor* ThrowerActor = Thrower.Get();
	TSet<AActor*> Damaged; // 同一目标多骨骼命中只结算一次
	for (const FHitResult& Hit : Hits)
	{
		AActor* Target = Hit.GetActor();
		if (!Target || Damaged.Contains(Target)) continue;
		// 只伤感染者（含 Boss）与投掷者本人：伙伴犬/营地 NPC
		// 友军免伤，不进结算名单（防烧自己营地）
		const bool bIsInfected = Cast<ALDInfectedCharacter>(Target) != nullptr;
		const bool bIsThrower = (Target == ThrowerActor);
		if (!bIsInfected && !bIsThrower) continue;
		Damaged.Add(Target);

		const float Dist = FVector::Dist(Center, Target->GetActorLocation());
		const float Falloff = LDCombatStatics::DamageFalloff(Dist,
			Radius * 0.35f, Radius, Config.EdgeDamageFraction);
		FLDDamageInfo Info;
		Info.BaseDamage = BaseDamage * Falloff;
		if (bIsThrower)
		{
			Info.BaseDamage *= Config.SelfDamageFraction; // 自伤减半
		}
		Info.DamageType = DamageType;
		Info.HitZone = ELDHitZone::Body; // 区域伤害不吃爆头倍率
		Info.KnockbackImpulse = KnockbackImpulse * Falloff;
		Info.StaggerPower = StaggerPower * Falloff;
		Info.HitLocation = Center;
		Info.HitDirection = (Target->GetActorLocation() - Center).GetSafeNormal();
		Info.Instigator = ThrowerActor;
		Info.bIsDotTick = bIsDotTick;
		if (ULDDamageReceiverComponent* Receiver =
			Target->FindComponentByClass<ULDDamageReceiverComponent>())
		{
			Receiver->ApplyDamageInfo(Info);
		}
		else
		{
			ULDDamageReceiverComponent::ApplyDamageWithoutReceiver(Target, Info);
		}
	}
}

void ALDThrowable::AttractInfectedByNoise(const FVector& Center)
{
	if (Config.NoiseRadius <= 0.f) return;
	// 只在爆炸瞬间遍历一次（同 ApplyAimAssist 的开火瞬间查询
	// 口径，不常驻扫描）；巡逻态才引，追击/攻击不打断
	// （同发电机噪音 HandleGeneratorNoisePulse 口径）
	TArray<AActor*> Infected;
	UGameplayStatics::GetAllActorsOfClass(this,
		ALDInfectedCharacter::StaticClass(), Infected);
	for (AActor* Candidate : Infected)
	{
		if (!Candidate || Candidate->IsHidden()) continue; // 池中隐藏的跳过
		if (FVector::Dist2D(Candidate->GetActorLocation(), Center) > Config.NoiseRadius)
		{
			continue;
		}
		APawn* Pawn = Cast<APawn>(Candidate);
		if (ALDInfectedAIController* AI = Pawn
			? Cast<ALDInfectedAIController>(Pawn->GetController()) : nullptr)
		{
			if (AI->State == ELDInfectedState::Patrol)
			{
				AI->AttractToLocation(Center, Config.NoiseAttractSeconds);
			}
		}
	}
}

void ALDThrowable::FinishToPool()
{
	// 回池必注销燃烧循环（池中 Actor 不销毁、EndPlay 不触发，
	// 只靠熄火注销会漏掉异常路径；重复注销静默无副作用）
	if (ULDAudioManager* Audio = ULDAudioManager::Get(this))
	{
		Audio->UnregisterBurnLoop(this);
	}
	State = EState::Idle;
	SetActorTickEnabled(false);
	GetWorldTimerManager().ClearTimer(BurnTimer);
	GetWorldTimerManager().ClearTimer(FlickerTimer);
	GetWorldTimerManager().ClearTimer(LingerTimer);
	HideAllEffects();
	SetBodyVisible(false);
	if (ObjectPool)
	{
		ObjectPool->Release(this);
	}
	else
	{
		Destroy(); // 无池兜底（骨架期），不留幽灵 Actor
	}
}

void ALDThrowable::EndPlay(const EEndPlayReason::Type EndPlayReason)
{
	if (ULDAudioManager* Audio = ULDAudioManager::Get(this))
	{
		Audio->UnregisterBurnLoop(this);
	}
	GetWorldTimerManager().ClearTimer(BurnTimer);
	GetWorldTimerManager().ClearTimer(FlickerTimer);
	GetWorldTimerManager().ClearTimer(LingerTimer);
	Super::EndPlay(EndPlayReason);
}

// ---- 表现（基础形拼装 + 染色占位，非白膜）----

void ALDThrowable::EnsureVisuals()
{
	if (bVisualsReady) return;
	bVisualsReady = true;
	// 网格/母材质懒加载一次（引擎内置基础形 + BasicShapeMaterial，
	// 与护甲板片/武器配件/掉落物同口径；加载失败静默无网格不崩）
	if (!BaseMaterial)
	{
		BaseMaterial = LoadObject<UMaterialInterface>(nullptr,
			TEXT("/Engine/BasicShapes/BasicShapeMaterial.BasicShapeMaterial"));
	}
	if (!CubeMesh)
	{
		CubeMesh = LoadObject<UStaticMesh>(nullptr,
			TEXT("/Engine/BasicShapes/Cube.Cube"));
	}
	if (!CylinderMesh)
	{
		CylinderMesh = LoadObject<UStaticMesh>(nullptr,
			TEXT("/Engine/BasicShapes/Cylinder.Cylinder"));
	}
	if (!ConeMesh)
	{
		ConeMesh = LoadObject<UStaticMesh>(nullptr,
			TEXT("/Engine/BasicShapes/Cone.Cone"));
	}
	if (!SphereMesh)
	{
		SphereMesh = LoadObject<UStaticMesh>(nullptr,
			TEXT("/Engine/BasicShapes/Sphere.Sphere"));
	}

	auto SetupPiece = [this](UStaticMeshComponent* Piece, UStaticMesh* Mesh,
		TObjectPtr<UMaterialInstanceDynamic>& Mid)
	{
		if (!Piece) return;
		if (Mesh && Piece->GetStaticMesh() != Mesh) Piece->SetStaticMesh(Mesh);
		if (!Mid) Mid = Piece->CreateDynamicMaterialInstance(0, BaseMaterial.Get());
	};
	SetupPiece(BodyMesh, CylinderMesh.Get(), BodyMaterial);
	SetupPiece(NeckMesh, CylinderMesh.Get(), NeckMaterial);
	SetupPiece(WickMesh, CubeMesh.Get(), WickMaterial);
	SetupPiece(ScorchDisc, CylinderMesh.Get(), ScorchMaterial);
	SetupPiece(BlastFlashMesh, SphereMesh.Get(), FlashMaterial);
	FlameMaterials.SetNum(MaxFlamePieces);
	for (int32 i = 0; i < MaxFlamePieces; ++i)
	{
		SetupPiece(FlamePieces[i].Get(), ConeMesh.Get(), FlameMaterials[i]);
	}

	// 焦痕/闪光颜色恒定，建好即染（本体/火焰按种类/相位另染）
	TintPiece(ScorchMaterial.Get(), FLinearColor(0.045f, 0.038f, 0.03f));
	TintPiece(FlashMaterial.Get(), FLinearColor(0.9f, 0.45f, 0.12f),
		FLinearColor(3.f, 1.35f, 0.35f));
}

void ALDThrowable::RefreshBodyVisual()
{
	if (Kind == ELDThrowableKind::Molotov)
	{
		// 燃烧瓶：脏琥珀绿玻璃瓶身 + 窄瓶颈 + 灰布芯（芯头带火星）
		TintPiece(BodyMaterial.Get(), FLinearColor(0.16f, 0.20f, 0.09f));
		TintPiece(NeckMaterial.Get(), FLinearColor(0.12f, 0.15f, 0.07f));
		TintPiece(WickMaterial.Get(), FLinearColor(0.42f, 0.36f, 0.24f),
			FLinearColor(0.85f, 0.32f, 0.05f));
		if (BodyMesh)
		{
			BodyMesh->SetRelativeLocation(FVector::ZeroVector);
			BodyMesh->SetRelativeRotation(FRotator::ZeroRotator);
			BodyMesh->SetRelativeScale3D(FVector(0.11f, 0.11f, 0.24f));
		}
		if (NeckMesh)
		{
			NeckMesh->SetRelativeLocation(FVector(0.f, 0.f, 15.f));
			NeckMesh->SetRelativeRotation(FRotator::ZeroRotator);
			NeckMesh->SetRelativeScale3D(FVector(0.045f, 0.045f, 0.10f));
		}
		if (WickMesh)
		{
			WickMesh->SetRelativeLocation(FVector(1.5f, 0.f, 23.f));
			WickMesh->SetRelativeRotation(FRotator(0.f, 0.f, 18.f));
			WickMesh->SetRelativeScale3D(FVector(0.05f, 0.02f, 0.10f));
		}
	}
	else
	{
		// 土制手雷：锈铁管横置 + 深铁端盖 + 灰黄引线
		TintPiece(BodyMaterial.Get(), FLinearColor(0.30f, 0.19f, 0.12f));
		TintPiece(NeckMaterial.Get(), FLinearColor(0.15f, 0.13f, 0.11f));
		TintPiece(WickMaterial.Get(), FLinearColor(0.48f, 0.40f, 0.26f),
			FLinearColor(0.7f, 0.25f, 0.04f));
		if (BodyMesh)
		{
			BodyMesh->SetRelativeLocation(FVector::ZeroVector);
			BodyMesh->SetRelativeRotation(FRotator(90.f, 0.f, 0.f));
			BodyMesh->SetRelativeScale3D(FVector(0.09f, 0.09f, 0.26f));
		}
		if (NeckMesh)
		{
			NeckMesh->SetRelativeLocation(FVector(14.f, 0.f, 0.f));
			NeckMesh->SetRelativeRotation(FRotator(90.f, 0.f, 0.f));
			NeckMesh->SetRelativeScale3D(FVector(0.10f, 0.10f, 0.03f));
		}
		if (WickMesh)
		{
			WickMesh->SetRelativeLocation(FVector(19.f, 0.f, 2.f));
			WickMesh->SetRelativeRotation(FRotator(12.f, 0.f, 0.f));
			WickMesh->SetRelativeScale3D(FVector(0.015f, 0.015f, 0.09f));
		}
	}
}

void ALDThrowable::SetBodyVisible(bool bVisible)
{
	if (BodyMesh) BodyMesh->SetVisibility(bVisible);
	if (NeckMesh) NeckMesh->SetVisibility(bVisible);
	if (WickMesh) WickMesh->SetVisibility(bVisible);
}

void ALDThrowable::RefreshFlames(bool bShow)
{
	// 点亮数：均衡默认 10 锥、流畅 5、极致 16（封顶预建数），
	// 热降级再减（VisualScaleFactor）；熄火/回池全灭零绘制
	const int32 LitCount = bShow
		? FMath::Clamp(FMath::RoundToInt(10.f * VisualScaleFactor()), 3, MaxFlamePieces)
		: 0;
	for (int32 i = 0; i < MaxFlamePieces; ++i)
	{
		UStaticMeshComponent* Flame = FlamePieces[i].Get();
		if (!Flame) continue;
		if (i >= LitCount)
		{
			Flame->SetVisibility(false);
			continue;
		}
		// 黄金角散布（确定性布局，不用随机数免池复用跳位）：
		// 中心高、边缘矮；闪烁相位让相邻锥交替伸缩
		const float Angle = static_cast<float>(i) * 2.39996f;
		const float RadiusFrac = (LitCount > 1)
			? FMath::Sqrt(static_cast<float>(i) / static_cast<float>(LitCount - 1))
			: 0.f;
		const float Dist = Config.BurnRadius * 0.72f * RadiusFrac;
		const float Flicker = ((i + FlickerPhase) % 2 == 0) ? 1.12f : 0.88f;
		const float Height = FMath::Lerp(135.f, 55.f, RadiusFrac) * Flicker;
		const float Width = FMath::Lerp(95.f, 60.f, RadiusFrac);
		Flame->SetRelativeLocation(FVector(
			FMath::Cos(Angle) * Dist, FMath::Sin(Angle) * Dist, Height * 0.5f - 4.f));
		Flame->SetRelativeRotation(FRotator(
			FMath::Sin(Angle * 3.f) * 7.f, 0.f, FMath::Cos(Angle * 2.f) * 7.f));
		Flame->SetRelativeScale3D(FVector(Width / 100.f, Width / 100.f, Height / 100.f));
		// 深橙/琥珀交替 + 自发光（BasicShapeMaterial 无自发光
		// 参数时回退纯色，仍是暖色锥群不白膜）
		if (i < FlameMaterials.Num())
		{
			const bool bAmber = (i % 2 == 0);
			TintPiece(FlameMaterials[i].Get(),
				bAmber ? FLinearColor(0.85f, 0.42f, 0.08f) : FLinearColor(0.70f, 0.24f, 0.04f),
				bAmber ? FLinearColor(2.2f, 0.95f, 0.18f) : FLinearColor(1.8f, 0.55f, 0.08f));
		}
		Flame->SetVisibility(true);
	}
}

void ALDThrowable::HideAllEffects()
{
	RefreshFlames(false);
	if (ScorchDisc) ScorchDisc->SetVisibility(false);
	if (BlastFlashMesh) BlastFlashMesh->SetVisibility(false);
	if (EffectLight) EffectLight->SetVisibility(false);
}

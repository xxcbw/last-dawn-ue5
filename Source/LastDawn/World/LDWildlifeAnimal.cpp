#include "World/LDWildlifeAnimal.h"
#include "Animation/AnimSequence.h"
#include "Components/CapsuleComponent.h"
#include "Components/SkeletalMeshComponent.h" // 传递引入 UMeshComponent（罩色 helper 用）
#include "Components/StaticMeshComponent.h"
#include "Engine/SkeletalMesh.h"
#include "Engine/StaticMesh.h"
#include "Engine/World.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "Kismet/GameplayStatics.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "Materials/MaterialInterface.h"
#include "Math/NumericLimits.h"
#include "UObject/ConstructorHelpers.h"
#include "Combat/LDDamageReceiverComponent.h"
#include "LDSurvivalComponent.h"

DEFINE_LOG_CATEGORY_STATIC(LogLDWildlife, Log, All);

namespace
{
	// 水平方向归一化（动物移动不看 Z，坡度交给 CharacterMovement）
	FVector FlatNormal(const FVector& V, const FVector& Fallback)
	{
		FVector Flat(V.X, V.Y, 0.f);
		return Flat.Normalize() ? Flat : Fallback;
	}

	// 掉落条目快捷组装（ResourceName 即 ItemId）
	FLDLootEntry MakeLoot(FName ItemId, int32 MinAmount, int32 MaxAmount, float Chance)
	{
		FLDLootEntry Entry;
		Entry.ResourceName = ItemId;
		Entry.MinAmount = MinAmount;
		Entry.MaxAmount = MaxAmount;
		Entry.Chance = Chance;
		return Entry;
	}

	// 物种网格导入约定路径（与 import_cc0_assets.py 的
	// Kenney_CubePets 规则一致：源 Models/FBX format/animal-<x>.fbx
	// 消毒后落 /Game/Wildlife/Imported/Kenney_CubePets/Models/
	// FBX_format/animal_<x>）。资产未导入时软引用加载失败，
	// ApplySpeciesMesh 回退占位盒，不硬依赖。
	TSoftObjectPtr<USkeletalMesh> SpeciesMeshRef(const TCHAR* AnimalName)
	{
		return TSoftObjectPtr<USkeletalMesh>(FSoftObjectPath(FString::Printf(
			TEXT("/Game/Wildlife/Imported/Kenney_CubePets/Models/FBX_format/animal_%s.animal_%s"),
			AnimalName, AnimalName)));
	}

	// 物种末世罩色（Cube Pets 原色鲜艳，压饱和+灰黄化）：基准
	// 灰黄罩色 (0.72,0.68,0.58)（AssetManifest §1）按毛色微调，
	// 各物种保留可辨识差异——兔灰褐偏冷、鸡米白偏亮（原色最
	// 鲜艳的嫩黄，饱和压最狠）、鹿 tan 偏暖、山羊近灰（饱和
	// 最低）、野猪深褐压暗。Saturation 0.52~0.62 与母材质默认
	// 0.6 同档（压饱和约 40%）。数值待编辑器/真机看图微调，
	// 生效条件见头文件 LDAnimalWastelandTint 三条路径。
	void SpeciesWastelandTint(ELDWildlifeSpecies InSpecies,
		FLinearColor& OutTint, float& OutSaturation)
	{
		switch (InSpecies)
		{
		case ELDWildlifeSpecies::Rabbit:
			OutTint = FLinearColor(0.68f, 0.62f, 0.55f); // 灰褐
			OutSaturation = 0.58f;
			break;
		case ELDWildlifeSpecies::Chicken:
			OutTint = FLinearColor(0.80f, 0.74f, 0.62f); // 米白褐
			OutSaturation = 0.55f;
			break;
		case ELDWildlifeSpecies::Goat:
			OutTint = FLinearColor(0.72f, 0.70f, 0.64f); // 灰白
			OutSaturation = 0.52f;
			break;
		case ELDWildlifeSpecies::Boar:
			OutTint = FLinearColor(0.58f, 0.52f, 0.46f); // 深褐灰
			OutSaturation = 0.60f;
			break;
		case ELDWildlifeSpecies::Deer:
		default:
			OutTint = FLinearColor(0.74f, 0.64f, 0.50f); // 鹿 tan 褐
			OutSaturation = 0.62f;
			break;
		}
	}
}

// 末世罩色共用 helper 实现（野生动物 + 伙伴犬，口径见头文件）。
// 参数存在性查母材质（MID->Parent）而不是 MID 本身：写过一次
// 参数后 MID 自己就有了该参数值，查 MID 会把路径 C 误判成
// 已生效。只写母材质真有的参数，不往 MID 里塞无用参数值。
void LDAnimalWastelandTint::Apply(UMeshComponent* MeshComp,
	const FLinearColor& Tint, float Saturation,
	TArray<UMaterialInstanceDynamic*>& CachedMIDs, bool bMeshChanged)
{
	if (!MeshComp)
	{
		return;
	}
	const int32 NumSlots = MeshComp->GetNumMaterials();
	if (bMeshChanged)
	{
		// 换了网格：先清组件材质覆写恢复新网格自带材质，
		// 防旧物种 MID 残留（旧 colormap 贴图串到新网格）
		for (int32 i = 0; i < NumSlots; ++i)
		{
			MeshComp->SetMaterial(i, nullptr);
		}
		CachedMIDs.Reset();
	}
	CachedMIDs.SetNum(NumSlots); // 保留已有槽位 MID，只补新槽
	for (int32 i = 0; i < NumSlots; ++i)
	{
		UMaterialInterface* Current = MeshComp->GetMaterial(i);
		if (!Current)
		{
			CachedMIDs[i] = nullptr;
			continue;
		}
		UMaterialInstanceDynamic* MID = CachedMIDs[i];
		if (!MID || Current != MID)
		{
			// 每槽只建一次；之后同网格再调（池复用）走下面
			// 只写参数，不重复建 MID、不叠 MID 链
			MID = MeshComp->CreateDynamicMaterialInstance(i);
			CachedMIDs[i] = MID;
			if (!MID)
			{
				continue;
			}
		}
		UMaterialInterface* Parent = MID->Parent;
		float DummyScalar = 0.f;
		FLinearColor DummyColor;
		const bool bHasSaturation = Parent && Parent->GetScalarParameterValue(
			FHashedMaterialParameterInfo(FMaterialParameterInfo(
				FName(TEXT("Saturation")))), DummyScalar);
		const bool bHasTint = Parent && Parent->GetVectorParameterValue(
			FHashedMaterialParameterInfo(FMaterialParameterInfo(
				FName(TEXT("Tint")))), DummyColor);
		// BaseColorTint 是 NPC 色调脚本预留的别名（与 Tint 同义
		// 乘数），母材质只有别名时退化写别名，仍属路径 B
		const bool bHasBaseColorTint = !bHasTint && Parent
			&& Parent->GetVectorParameterValue(FHashedMaterialParameterInfo(FMaterialParameterInfo(FName(TEXT("BaseColorTint")))), DummyColor);
		if (bHasSaturation)
		{
			MID->SetScalarParameterValue(TEXT("Saturation"),
				FMath::Clamp(Saturation, 0.f, 1.f));
		}
		if (bHasTint)
		{
			MID->SetVectorParameterValue(TEXT("Tint"), Tint);
		}
		else if (bHasBaseColorTint)
		{
			MID->SetVectorParameterValue(TEXT("BaseColorTint"), Tint);
		}
		// 路径日志（按母材质+路径去重，跨物种/犬只打一次）：
		// 供编辑器核对当前走 A/B/C 哪条，C 时明确说未生效
		static TSet<FString> LoggedPaths;
		const FString ParentName = Parent ? Parent->GetName() : TEXT("(无母材质)");
		const TCHAR* PathTag = (bHasSaturation && (bHasTint || bHasBaseColorTint))
			? TEXT("A") : ((bHasTint || bHasBaseColorTint) ? TEXT("B") : TEXT("C"));
		const FString LogKey = ParentName + TEXT("|") + PathTag;
		if (!LoggedPaths.Contains(LogKey))
		{
			LoggedPaths.Add(LogKey);
			if (PathTag[0] == TEXT('A'))
			{
				UE_LOG(LogLDWildlife, Log,
					TEXT("动物末世罩色路径A（Saturation+Tint 齐全，真压饱和）: 母材质 %s"),
					*ParentName);
			}
			else if (PathTag[0] == TEXT('B'))
			{
				UE_LOG(LogLDWildlife, Log,
					TEXT("动物末世罩色路径B（只有 Tint 乘数，退化罩色不能真降饱和）: 母材质 %s"),
					*ParentName);
			}
			else
			{
				UE_LOG(LogLDWildlife, Warning,
					TEXT("动物末世罩色路径C未生效（母材质无 Saturation/Tint 参数，画面不变）: %s；编辑器把材质槽换 M_Wasteland_Master 实例并挂 colormap（UseBaseColorTexture=1）后自动走路径A"),
					*ParentName);
			}
		}
	}
}

void ALDWildlifeAnimal::ApplyMeshWastelandTint(bool bMeshChanged)
{
	FLinearColor Tint;
	float Saturation = 0.6f;
	SpeciesWastelandTint(Species, Tint, Saturation);
	LDAnimalWastelandTint::Apply(GetMesh(), Tint, Saturation,
		MeshTintMaterials, bMeshChanged);
}

FLDWildlifeSpeciesProfile ALDWildlifeAnimal::DefaultProfileFor(ELDWildlifeSpecies InSpecies)
{
	// 骨架数值：血量对标感染者 80 / 主角 100；速度对标感染者
	// MaxWalkSpeed 380（鹿逃跑 700 明显快于感染者追击，狩猎靠
	// 潜行接近 + 远程/陷阱，徒步追鹿追不上是预期体验）。
	// 产出 ItemId（RawMeat/Hide/Bone/Feather）已登记物品表，
	// 死亡掉落由刷怪导演接 OnWildlifeDied 生成（见头文件）。
	FLDWildlifeSpeciesProfile P;
	switch (InSpecies)
	{
	case ELDWildlifeSpecies::Rabbit:
		P.DisplayName = FText::FromString(TEXT("野兔"));
		P.MaxHealth = 15.f;
		P.CapsuleRadius = 22.f;  P.CapsuleHalfHeight = 26.f;
		P.WanderSpeed = 120.f;   P.FleeSpeed = 620.f;
		P.SenseRadius = 1800.f;  P.WanderRadius = 1200.f;
		P.AlertSeconds = 0.4f;
		P.HeadWeaknessMultiplier = 2.0f; P.StaggerThreshold = 8.f;
		P.KnockbackResistance = 0.f;
		P.PlaceholderSize = FVector(55.f, 35.f, 40.f);
		P.PlaceholderColor = FLinearColor(0.55f, 0.48f, 0.42f); // 灰褐
		P.SpeciesMesh = SpeciesMeshRef(TEXT("bunny"));
		P.LootEntries = { MakeLoot(TEXT("RawMeat"), 1, 2, 1.0f),
			MakeLoot(TEXT("Hide"), 1, 1, 0.6f),
			MakeLoot(TEXT("Bone"), 1, 1, 0.3f) };
		break;
	case ELDWildlifeSpecies::Chicken:
		P.DisplayName = FText::FromString(TEXT("野鸡"));
		P.MaxHealth = 10.f;
		P.CapsuleRadius = 20.f;  P.CapsuleHalfHeight = 28.f;
		P.WanderSpeed = 90.f;    P.FleeSpeed = 380.f;
		P.SenseRadius = 1400.f;  P.WanderRadius = 900.f;
		P.AlertSeconds = 0.3f;
		P.HeadWeaknessMultiplier = 2.0f; P.StaggerThreshold = 8.f;
		P.KnockbackResistance = 0.f;
		P.PlaceholderSize = FVector(45.f, 35.f, 50.f);
		P.PlaceholderColor = FLinearColor(0.85f, 0.78f, 0.68f); // 米白褐
		P.SpeciesMesh = SpeciesMeshRef(TEXT("chick"));
		P.LootEntries = { MakeLoot(TEXT("RawMeat"), 1, 1, 1.0f),
			MakeLoot(TEXT("Feather"), 1, 3, 0.8f),
			MakeLoot(TEXT("Bone"), 1, 1, 0.2f) };
		break;
	case ELDWildlifeSpecies::Goat:
		P.DisplayName = FText::FromString(TEXT("山羊"));
		P.MaxHealth = 70.f;
		P.CapsuleRadius = 36.f;  P.CapsuleHalfHeight = 62.f;
		P.WanderSpeed = 140.f;   P.FleeSpeed = 560.f;
		P.SenseRadius = 2200.f;  P.WanderRadius = 2000.f;
		P.AlertSeconds = 0.6f;
		P.HeadWeaknessMultiplier = 2.0f; P.StaggerThreshold = 18.f;
		P.KnockbackResistance = 0.2f;
		P.PlaceholderSize = FVector(120.f, 55.f, 105.f);
		P.PlaceholderColor = FLinearColor(0.60f, 0.58f, 0.55f); // 灰白
		P.SpeciesMesh = SpeciesMeshRef(TEXT("goat"));
		P.LootEntries = { MakeLoot(TEXT("RawMeat"), 2, 4, 1.0f),
			MakeLoot(TEXT("Hide"), 1, 2, 0.9f),
			MakeLoot(TEXT("Bone"), 1, 1, 0.5f) };
		break;
	case ELDWildlifeSpecies::Boar:
		P.DisplayName = FText::FromString(TEXT("野猪"));
		P.MaxHealth = 140.f;
		P.CapsuleRadius = 42.f;  P.CapsuleHalfHeight = 58.f;
		P.WanderSpeed = 130.f;   P.FleeSpeed = 520.f; // 冲撞速度
		P.SenseRadius = 1600.f;  P.WanderRadius = 1600.f;
		P.AlertSeconds = 1.2f;   // 警告期更长，给玩家退开的机会
		P.HeadWeaknessMultiplier = 1.6f; P.StaggerThreshold = 45.f;
		P.KnockbackResistance = 0.7f;
		P.PlaceholderSize = FVector(140.f, 70.f, 95.f);
		P.PlaceholderColor = FLinearColor(0.32f, 0.26f, 0.22f); // 深褐灰
		P.SpeciesMesh = SpeciesMeshRef(TEXT("hog")); // 野猪（非家猪 pig）
		P.LootEntries = { MakeLoot(TEXT("RawMeat"), 4, 6, 1.0f),
			MakeLoot(TEXT("Hide"), 2, 2, 1.0f),
			MakeLoot(TEXT("Bone"), 1, 2, 0.8f) };
		break;
	case ELDWildlifeSpecies::Deer:
	default:
		P.DisplayName = FText::FromString(TEXT("鹿"));
		P.MaxHealth = 60.f;
		P.CapsuleRadius = 38.f;  P.CapsuleHalfHeight = 72.f;
		P.WanderSpeed = 160.f;   P.FleeSpeed = 700.f;
		P.SenseRadius = 2600.f;  P.WanderRadius = 1800.f;
		P.AlertSeconds = 0.6f;
		P.HeadWeaknessMultiplier = 2.0f; P.StaggerThreshold = 18.f;
		P.KnockbackResistance = 0.3f;
		P.PlaceholderSize = FVector(150.f, 60.f, 130.f);
		P.PlaceholderColor = FLinearColor(0.62f, 0.45f, 0.30f); // 鹿 tan 褐
		P.SpeciesMesh = SpeciesMeshRef(TEXT("deer"));
		P.LootEntries = { MakeLoot(TEXT("RawMeat"), 3, 5, 1.0f),
			MakeLoot(TEXT("Hide"), 2, 3, 1.0f),
			MakeLoot(TEXT("Bone"), 1, 2, 0.7f) };
		break;
	}
	return P;
}

ALDWildlifeAnimal::ALDWildlifeAnimal()
{
	// 行为走低频定时器；Actor Tick 只作距离门控的视觉更新
	// （动画槽位+程序化防滑行），默认关、30Hz，RefreshVisualGate
	// 按存活/休眠/隐藏开关，远距休眠与回池零开销。
	PrimaryActorTick.bCanEverTick = true;
	PrimaryActorTick.bStartWithTickEnabled = false;
	PrimaryActorTick.TickInterval = 1.f / 30.f;
	CachedAnims.SetNum(3); // Idle/Walk/Run，空=未解析或无资产
	BreathingPhaseOffset = FMath::FRandRange(0.f, 2.f * PI);
	// 自带行为步进，不挂 AIController（理由见头文件）
	AIControllerClass = nullptr;
	AutoPossessAI = EAutoPossessAI::Disabled;
	bUseControllerRotationPitch = false;
	bUseControllerRotationYaw = false;
	bUseControllerRotationRoll = false;

	Profile = DefaultProfileFor(Species);

	UCharacterMovementComponent* Move = GetCharacterMovement();
	Move->bOrientRotationToMovement = false; // 朝向由步进平滑转 Yaw
	Move->JumpZVelocity = 0.f;              // 动物不跳
	// 转向步进 0.1s 覆写水平速度，步进之间靠移动组件积分；
	// 关步行刹车避免速度在两次覆写间被刹掉大半（脉冲式移动）。
	// 停步由 StopMoving 显式清速度；代价是斜坡待机可能微滑，
	// 下一拍待机步进会再清零，开阔地刷怪可接受。
	Move->BrakingDecelerationWalking = 0.f;
	Move->GroundFriction = 2.f;
	Move->MaxAcceleration = 2048.f;

	// 占位盒：引擎 Cube（100cm 边长，与建造件/掉落物占位同口径），
	// 无碰撞不投阴影，纯视觉兜底；正式网格指定后自动隐藏。
	PlaceholderMesh = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("PlaceholderMesh"));
	PlaceholderMesh->SetupAttachment(RootComponent);
	PlaceholderMesh->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	PlaceholderMesh->SetCastShadow(false);
	PlaceholderMesh->SetReceivesDecals(false);
	static ConstructorHelpers::FObjectFinder<UStaticMesh> CubeMesh(
		TEXT("/Engine/BasicShapes/Cube.Cube"));
	if (CubeMesh.Succeeded())
	{
		PlaceholderMesh->SetStaticMesh(CubeMesh.Object);
	}
	// 骨骼网格不吃碰撞（命中认胶囊 ECC_Pawn，与感染者一致）
	if (GetMesh())
	{
		GetMesh()->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	}

	Survival = CreateDefaultSubobject<ULDSurvivalComponent>(TEXT("Survival"));
	// 只当血量载体：衰减清零 + 关 Tick，不会自己饿死（NPC 同口径）
	Survival->FoodDecayPerSec = 0.f;
	Survival->WaterDecayPerSec = 0.f;
	Survival->StarveDamagePerSec = 0.f;
	Survival->PrimaryComponentTick.bCanEverTick = false;

	DamageReceiver = CreateDefaultSubobject<ULDDamageReceiverComponent>(TEXT("DamageReceiver"));
	// LootTable 保持空：产出走 OnWildlifeDied 委托，防双份掉落。
	// 硬直时长略短于感染者默认，猎物被打断逃跑一瞬即可。
	DamageReceiver->StaggerDuration = 0.6f;
	DamageReceiver->LimbMultiplier = 0.7f;

	RefreshFromProfile(/*bResetHealth=*/true, /*bApplyMaterial=*/false);
}

void ALDWildlifeAnimal::OnConstruction(const FTransform& Transform)
{
	Super::OnConstruction(Transform);
	// 编辑器里改 Species 即套档案（胶囊/占位尺寸预览正确）；
	// 不建动态材质、不回满血，避免污染蓝图资产。
	if (!bUseCustomProfile)
	{
		Profile = DefaultProfileFor(Species);
	}
	RefreshFromProfile(/*bResetHealth=*/false, /*bApplyMaterial=*/false);
}

void ALDWildlifeAnimal::BeginPlay()
{
	Super::BeginPlay();
	if (HomeLocation.IsNearlyZero())
	{
		HomeLocation = GetActorLocation();
	}
	// 死亡只绑生存组件一条路（受击组件扣血转发到它），
	// bDeathBound 防池复用/重复 BeginPlay 重复绑。
	if (Survival && !bDeathBound)
	{
		Survival->OnDeath.AddDynamic(this, &ALDWildlifeAnimal::HandleSurvivalDeath);
		bDeathBound = true;
	}
	if (DamageReceiver)
	{
		// 受惊触发源；AddUniqueDynamic 防重复绑导致一次受击处理两遍
		DamageReceiver->OnDamaged.AddUniqueDynamic(this, &ALDWildlifeAnimal::HandleDamaged);
	}
	RefreshFromProfile(/*bResetHealth=*/true, /*bApplyMaterial=*/true);
	ApplySpeciesMesh();
	PrevActorYaw = GetActorRotation().Yaw;
	if (IsAlive() && !IsHidden())
	{
		EnterIdle(0.5f, 2.5f);
		ScheduleNextStep(FMath::FRandRange(0.05f, 0.4f)); // 错峰，防一群同帧步进
	}
	RefreshVisualGate();
}

void ALDWildlifeAnimal::EndPlay(const EEndPlayReason::Type EndPlayReason)
{
	if (UWorld* World = GetWorld())
	{
		World->GetTimerManager().ClearTimer(StepTimer);
	}
	if (Survival)
	{
		Survival->OnDeath.RemoveDynamic(this, &ALDWildlifeAnimal::HandleSurvivalDeath);
	}
	if (DamageReceiver)
	{
		DamageReceiver->OnDamaged.RemoveDynamic(this, &ALDWildlifeAnimal::HandleDamaged);
	}
	Super::EndPlay(EndPlayReason);
}

void ALDWildlifeAnimal::SetSpecies(ELDWildlifeSpecies InSpecies, bool bResetHealth)
{
	Species = InSpecies;
	if (!bUseCustomProfile)
	{
		Profile = DefaultProfileFor(Species);
	}
	RefreshFromProfile(bResetHealth, /*bApplyMaterial=*/true);
	ApplySpeciesMesh(); // 无 World 时内部跳过，BeginPlay 再装
}

void ALDWildlifeAnimal::ResetForPool(ELDWildlifeSpecies InSpecies, const FVector& InHome)
{
	// 池 Acquire 已做显形/开碰撞，这里再兜一遍：集成方直接
	// 复用尸体 Actor（不走池）时也能靠本函数复活启用。
	SetActorHiddenInGame(false);
	SetActorEnableCollision(true);
	if (GetCapsuleComponent())
	{
		GetCapsuleComponent()->SetCollisionEnabled(ECollisionEnabled::QueryAndPhysics);
	}
	Species = InSpecies;
	if (!bUseCustomProfile)
	{
		Profile = DefaultProfileFor(Species);
	}
	RefreshFromProfile(/*bResetHealth=*/true, /*bApplyMaterial=*/true);
	ApplySpeciesMesh(); // 同物种跳过重载、只复位姿态；换物种换网格
	if (DamageReceiver)
	{
		DamageReceiver->ResetForPool(); // 清硬直/DoT/死亡标记
	}
	ThreatActor.Reset();
	LastDamageInstigator.Reset();
	bLootBroadcast = false;
	bDormant = false;
	StuckSeconds = 0.f;
	SteeringPauseUntil = 0.f;
	LastBoarAttackAt = -100.f;
	HomeLocation = InHome.IsNearlyZero() ? GetActorLocation() : InHome;
	LastStepLocation = GetActorLocation();
	if (UCharacterMovementComponent* Move = GetCharacterMovement())
	{
		Move->SetComponentTickEnabled(true);
		Move->Velocity = FVector::ZeroVector;
	}
	SetState(ELDWildlifeState::Idle); // Dead->Idle 广播供蓝图复活动画
	EnterIdle(0.5f, 2.5f);
	// 视觉状态清零：尸体侧倒/程序化偏移已由 ApplySpeciesMesh
	// 复位，这里清速度相位，动画槽位强制重选（池里停过单节点）
	SmoothedSpeed = 0.f;
	ProceduralWeight = 0.f;
	MeshYawLag = 0.f;
	SmoothedTurnLean = 0.f;
	CurrentAnimSlot = EAnimSlot::None;
	PrevActorYaw = GetActorRotation().Yaw;
	ScheduleNextStep(FMath::FRandRange(0.05f, 0.4f));
	RefreshVisualGate();
}

void ALDWildlifeAnimal::DeactivateForPool()
{
	if (UWorld* World = GetWorld())
	{
		World->GetTimerManager().ClearTimer(StepTimer);
	}
	StopMoving();
	bDormant = true;
	if (UCharacterMovementComponent* Move = GetCharacterMovement())
	{
		Move->SetComponentTickEnabled(false);
	}
	// 回池停机：视觉 Tick 与 Mesh Tick 全关、程序化偏移复位；
	// 单节点序列保留，ResetForPool 后按槽位重播，不重复加载
	ResetProceduralPose();
	RefreshVisualGate();
}

void ALDWildlifeAnimal::Scare(AActor* Threat, const FVector& InThreatLocation)
{
	if (!IsAlive())
	{
		return;
	}
	WakeFromDormant();
	if (Species == ELDWildlifeSpecies::Boar)
	{
		// 野猪不因噪声逃跑：贴近才冲撞，否则警戒面向威胁
		const float Dist = FVector::Dist(GetActorLocation(), InThreatLocation);
		if (Threat && Dist <= BoarAttackTriggerRadius)
		{
			StartCharge(Threat);
		}
		else
		{
			ThreatActor = Threat;
			ThreatLocation = InThreatLocation;
			SetState(ELDWildlifeState::Alert);
			StateDuration = Profile.AlertSeconds;
			StopMoving();
			ScheduleNextStep(0.05f);
		}
	}
	else
	{
		StartFlee(Threat, InThreatLocation);
	}
}

void ALDWildlifeAnimal::HandleDamaged(float FinalDamage, const FLDDamageInfo& Info)
{
	if (!IsAlive() || FinalDamage <= 0.f)
	{
		return;
	}
	LastDamageInstigator = Info.Instigator;
	WakeFromDormant(); // 远距狙中也要醒来逃/反击，不能站着挨打
	// 让击退先播一小段再覆写速度，否则 0.1s 步进把击退吃掉
	SteeringPauseUntil = NowSeconds() + 0.22f;
	const FVector FromLocation = Info.Instigator
		? Info.Instigator->GetActorLocation()
		: (!Info.HitLocation.IsNearlyZero() ? Info.HitLocation
			: GetActorLocation() - GetActorForwardVector() * 100.f);
	if (Species == ELDWildlifeSpecies::Boar && Info.Instigator)
	{
		StartCharge(Info.Instigator); // 野猪反击打它的人（含感染者）
	}
	else if (Species == ELDWildlifeSpecies::Boar)
	{
		// 环境伤害（摔落等）无反击对象：只警戒，不迁怒玩家
		ThreatLocation = FromLocation;
		SetState(ELDWildlifeState::Alert);
		StateDuration = Profile.AlertSeconds;
		StopMoving();
		ScheduleNextStep(0.05f);
	}
	else
	{
		StartFlee(Info.Instigator, FromLocation);
	}
}

void ALDWildlifeAnimal::HandleSurvivalDeath()
{
	if (State == ELDWildlifeState::Dead)
	{
		return;
	}
	SetState(ELDWildlifeState::Dead);
	if (UWorld* World = GetWorld())
	{
		World->GetTimerManager().ClearTimer(StepTimer);
	}
	StopMoving();
	if (UCharacterMovementComponent* Move = GetCharacterMovement())
	{
		Move->Velocity = FVector::ZeroVector;
		Move->SetComponentTickEnabled(false);
	}
	// 尸体不挡路、不再吃命中；保留时长与回池由集成方决定
	if (GetCapsuleComponent())
	{
		GetCapsuleComponent()->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	}
	// 停单节点动画与视觉 Tick：尸体不播走动、不再程序化起伏。
	// 蓝图 AnimBP 不停（ReceiveDeath 倒地动画可能靠它驱动，
	// RefreshVisualGate 对死亡+AnimBP 不关 Mesh Tick）。
	StopSingleNodeAnim();
	SmoothedSpeed = 0.f;
	ProceduralWeight = 0.f;
	RefreshVisualGate();
	// 本类装的正式网格侧倒示意尸体（无倒地动画接线前的兜底；
	// 复位在 ApplySpeciesMesh。蓝图自带网格走 ReceiveDeath）。
	// 位置先回基准，抹掉死亡瞬间的程序化起伏偏移防尸体悬空。
	if (!AppliedSpeciesMeshPath.IsNull() && GetMesh())
	{
		GetMesh()->SetRelativeLocation(MeshBaseLocation);
		GetMesh()->SetRelativeRotation(FRotator(0.f, -90.f, 90.f));
	}
	else if (GetMesh() && GetMesh()->GetSkeletalMeshAsset() && !bExternalAnimBP)
	{
		// 蓝图自带网格无 AnimBP：抹程序化偏移回基准，尸体姿态
		// 交 ReceiveDeath；有 AnimBP 时不动，倒地动画优先
		GetMesh()->SetRelativeLocation(MeshBaseLocation);
		GetMesh()->SetRelativeRotation(MeshBaseRotation);
	}
	// 占位盒侧倒示意尸体（正式网格走 ReceiveDeath 倒地动画）
	if (PlaceholderMesh && PlaceholderMesh->IsVisible())
	{
		PlaceholderMesh->SetRelativeRotation(FRotator(0.f, 0.f, 90.f));
		PlaceholderMesh->SetRelativeLocation(FVector(0.f, 0.f,
			-Profile.CapsuleHalfHeight + Profile.PlaceholderSize.Y * 0.5f));
	}
	if (!bLootBroadcast)
	{
		bLootBroadcast = true;
		OnWildlifeDied.Broadcast(this, Species, RollLoot(),
			LastDamageInstigator.Get());
	}
	ReceiveDeath();
}

TArray<FLDItemAmount> ALDWildlifeAnimal::RollLoot() const
{
	TArray<FLDItemAmount> Result;
	for (const FLDLootEntry& Entry : Profile.LootEntries)
	{
		if (Entry.ResourceName.IsNone() || Entry.MaxAmount <= 0)
		{
			continue;
		}
		if (FMath::FRand() > FMath::Clamp(Entry.Chance, 0.f, 1.f))
		{
			continue;
		}
		const int32 Amount = FMath::RandRange(
			FMath::Max(Entry.MinAmount, 0), Entry.MaxAmount);
		if (Amount <= 0)
		{
			continue;
		}
		// 合并同 Id（档案里同 Id 写多条时产出一份）
		bool bMerged = false;
		for (FLDItemAmount& Existing : Result)
		{
			if (Existing.ItemId == Entry.ResourceName)
			{
				Existing.Count += Amount;
				bMerged = true;
				break;
			}
		}
		if (!bMerged)
		{
			Result.Add(FLDItemAmount(Entry.ResourceName, Amount));
		}
	}
	return Result;
}

void ALDWildlifeAnimal::RefreshFromProfile(bool bResetHealth, bool bApplyMaterial)
{
	if (UCapsuleComponent* Capsule = GetCapsuleComponent())
	{
		// 尺寸没变不重设，防池复用同物种时反复重建物理形状
		if (!FMath::IsNearlyEqual(Capsule->GetUnscaledCapsuleRadius(), Profile.CapsuleRadius)
			|| !FMath::IsNearlyEqual(Capsule->GetUnscaledCapsuleHalfHeight(), Profile.CapsuleHalfHeight))
		{
			Capsule->InitCapsuleSize(Profile.CapsuleRadius, Profile.CapsuleHalfHeight);
		}
	}
	if (GetMesh() && AppliedSpeciesMeshPath.IsNull())
	{
		// 蓝图自带网格脚底对齐胶囊底（相对旋转保持 Character
		// 默认 -90 Yaw）；本类按物种装的网格位置/缩放由
		// ApplySpeciesMesh 按包围盒贴地，这里不覆写。
		FVector MeshLoc = GetMesh()->GetRelativeLocation();
		MeshLoc.Z = -Profile.CapsuleHalfHeight;
		GetMesh()->SetRelativeLocation(MeshLoc);
	}
	if (UCharacterMovementComponent* Move = GetCharacterMovement())
	{
		Move->MaxWalkSpeed = FMath::Max(Profile.FleeSpeed, Profile.WanderSpeed);
	}
	if (Survival)
	{
		Survival->MaxHealth = Profile.MaxHealth;
		if (bResetHealth)
		{
			Survival->RestoreFull();
		}
		else
		{
			Survival->Health = FMath::Min(Survival->Health, Survival->MaxHealth);
		}
	}
	if (DamageReceiver)
	{
		DamageReceiver->HeadWeaknessMultiplier = Profile.HeadWeaknessMultiplier;
		DamageReceiver->StaggerThreshold = Profile.StaggerThreshold;
		DamageReceiver->KnockbackResistance = Profile.KnockbackResistance;
		// 无生存组件兜底血量与档案对齐（正常路径走 Survival）
		DamageReceiver->FallbackMaxHealth = Profile.MaxHealth;
	}
	RefreshPlaceholderVisual(bApplyMaterial);
}

void ALDWildlifeAnimal::RefreshPlaceholderVisual(bool bApplyMaterial)
{
	if (!PlaceholderMesh)
	{
		return;
	}
	const bool bHasSkeletalMesh = GetMesh() && GetMesh()->GetSkeletalMeshAsset() != nullptr;
	const bool bShow = bUsePlaceholderVisual && !bHasSkeletalMesh;
	PlaceholderMesh->SetVisibility(bShow);
	if (!bShow)
	{
		return;
	}
	// 存活姿态（死亡侧倒在 HandleSurvivalDeath 里改，复用时在此还原）
	PlaceholderMesh->SetRelativeRotation(FRotator::ZeroRotator);
	PlaceholderMesh->SetRelativeScale3D(Profile.PlaceholderSize / 100.f);
	PlaceholderMesh->SetRelativeLocation(FVector(0.f, 0.f,
		-Profile.CapsuleHalfHeight + Profile.PlaceholderSize.Z * 0.5f));
	// 程序化偏移基准（占位盒也走起伏兜底，不滑行）
	PlaceholderBaseLocation = PlaceholderMesh->GetRelativeLocation();
	if (bApplyMaterial)
	{
		if (!PlaceholderMaterial)
		{
			PlaceholderMaterial = PlaceholderMesh->CreateDynamicMaterialInstance(0);
		}
		if (PlaceholderMaterial)
		{
			// 占位材质参数名不统一，三名同写（掉落物占位同口径）；
			// 自然毛色，与感染者灰绿腐败色明显区分
			PlaceholderMaterial->SetVectorParameterValue(TEXT("Color"), Profile.PlaceholderColor);
			PlaceholderMaterial->SetVectorParameterValue(TEXT("BaseColor"), Profile.PlaceholderColor);
			PlaceholderMaterial->SetVectorParameterValue(TEXT("Tint"), Profile.PlaceholderColor);
		}
	}
}

void ALDWildlifeAnimal::ApplySpeciesMesh()
{
	USkeletalMeshComponent* MeshComp = GetMesh();
	if (!MeshComp || !GetWorld() || HasAnyFlags(RF_ClassDefaultObject))
	{
		return; // 构造/编辑器预览不硬加载，BeginPlay 后再装
	}
	// 蓝图子类自带网格（不是本类装的）：以蓝图为准不覆盖，
	// 占位盒按 RefreshPlaceholderVisual 的既有逻辑自动隐藏。
	// 捕获其当前相对变换作程序化基准；蓝图挂了 AnimBP 则
	// 动画归蓝图（不接管单节点、程序化淡出），没挂 AnimBP
	// 仍可按约定路径试单节点（候选以该网格名为前缀）。
	if (MeshComp->GetSkeletalMeshAsset() && AppliedSpeciesMeshPath.IsNull())
	{
		bExternalAnimBP = MeshComp->GetAnimClass() != nullptr;
		const bool bAssetChanged =
			VisualBaseMeshAsset.Get() != MeshComp->GetSkeletalMeshAsset();
		if (bAssetChanged)
		{
			VisualBaseMeshAsset = MeshComp->GetSkeletalMeshAsset();
			MeshBaseLocation = MeshComp->GetRelativeLocation();
			MeshBaseRotation = MeshComp->GetRelativeRotation();
			InvalidateAnimCache();
		}
		else
		{
			// 同网格池复用：回基准姿态（抹死亡侧倒/冻结偏移）
			MeshComp->SetRelativeLocation(MeshBaseLocation);
			MeshComp->SetRelativeRotation(MeshBaseRotation);
			bProceduralPoseApplied = false;
		}
		// 末世罩色：首次（缓存空）尊重蓝图覆写材质只建 MID；
		// 蓝图网格换过且已有旧 MID 时才清覆写重建
		ApplyMeshWastelandTint(bAssetChanged && MeshTintMaterials.Num() > 0);
		ResetProceduralPose();
		RefreshPlaceholderVisual(/*bApplyMaterial=*/true);
		RefreshVisualGate();
		return;
	}
	const FSoftObjectPath WantedPath = Profile.SpeciesMesh.ToSoftObjectPath();
	if (!WantedPath.IsNull() && WantedPath == AppliedSpeciesMeshPath
		&& MeshComp->GetSkeletalMeshAsset())
	{
		// 池复用同物种：网格已装，只还原存活姿态（死亡侧倒
		// 与程序化偏移复位到基准）；动画缓存保留不重复加载
		MeshComp->SetRelativeLocation(MeshBaseLocation);
		MeshComp->SetRelativeRotation(MeshBaseRotation);
		bProceduralPoseApplied = false;
		ApplyMeshWastelandTint(/*bMeshChanged=*/false); // MID 已建，只重写参数
		RefreshPlaceholderVisual(/*bApplyMaterial=*/true);
		RefreshVisualGate();
		return;
	}
	// LoadSynchronous 只发生在刷怪/换物种/池复用时（同物种资产
	// 首次加载后驻留，重复调用近乎零成本）；远距休眠逻辑不碰
	// 网格，不新增常驻 Tick。
	USkeletalMesh* LoadedMesh = WantedPath.IsNull()
		? nullptr : Profile.SpeciesMesh.LoadSynchronous();
	if (!LoadedMesh)
	{
		// 资产未导入/路径失效：清掉本类装的旧网格，回退物种
		// 毛色占位盒（非白膜）。每只动物刷出时打一条日志提醒
		// 先跑 import_cc0_assets.py 导入，不静默假装有网格。
		if (!WantedPath.IsNull())
		{
			UE_LOG(LogLDWildlife, Warning,
				TEXT("野生动物网格加载失败，回退占位盒: %s（先跑 import_cc0_assets.py 导入 Kenney_CubePets）"),
				*WantedPath.ToString());
		}
		StopSingleNodeAnim();
		MeshComp->SetSkeletalMeshAsset(nullptr);
		// 清罩色 MID 覆写与缓存：占位盒路径不变，下次装网格
		// 从新网格自带材质重建，不残留旧物种贴图
		for (int32 i = 0; i < MeshComp->GetNumMaterials(); ++i)
		{
			MeshComp->SetMaterial(i, nullptr);
		}
		MeshTintMaterials.Reset();
		AppliedSpeciesMeshPath.Reset();
		VisualBaseMeshAsset.Reset();
		bExternalAnimBP = false;
		InvalidateAnimCache();
		RefreshPlaceholderVisual(/*bApplyMaterial=*/true);
		RefreshVisualGate();
		return;
	}
	// 换网格前停旧单节点（旧序列骨骼与新网格不匹配）
	StopSingleNodeAnim();
	MeshComp->SetSkeletalMeshAsset(LoadedMesh);
	AppliedSpeciesMeshPath = WantedPath;
	// 包围盒归一化：按导入包围盒 Z 高缩放到目标身高
	// （MeshTargetHeight，0 则 PlaceholderSize.Z），脚底贴
	// 胶囊底。包围盒含动画极值时身高略偏小，真机截图后可
	// 用 MeshTargetHeight 微调。缩放钳制防坏包围盒把动物
	// 缩成点/撑爆场景。
	const FBoxSphereBounds ImportedBounds = LoadedMesh->GetImportedBounds();
	const float BoundsHeight = FMath::Max(ImportedBounds.BoxExtent.Z * 2.f, 1.f);
	const float TargetHeight = Profile.MeshTargetHeight > 0.f
		? Profile.MeshTargetHeight : Profile.PlaceholderSize.Z;
	const float UniformScale = FMath::Clamp(TargetHeight / BoundsHeight, 0.05f, 20.f);
	MeshComp->SetRelativeScale3D(FVector(UniformScale));
	const float BoundsMinZ = ImportedBounds.Origin.Z - ImportedBounds.BoxExtent.Z;
	MeshComp->SetRelativeLocation(FVector(0.f, 0.f,
		-Profile.CapsuleHalfHeight - BoundsMinZ * UniformScale));
	// Character 默认 -90 Yaw（FBX 前向对齐 Actor 前向）；
	// 死亡侧倒也在此复位。水平包围盒中心默认在原点附近
	// （Kenney 模型如此），不做 XY 居中修正。
	MeshComp->SetRelativeRotation(FRotator(0.f, -90.f, 0.f));
	MeshComp->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	MeshComp->SetCastShadow(true); // 真网格投阴影贴地；占位盒不投
	// 捕获程序化基准并失效动画缓存（新网格重新解析序列）；
	// 蓝图在组件上挂了 AnimBP 时动画归蓝图，不接管单节点。
	MeshBaseLocation = MeshComp->GetRelativeLocation();
	MeshBaseRotation = MeshComp->GetRelativeRotation();
	VisualBaseMeshAsset = LoadedMesh;
	bExternalAnimBP = MeshComp->GetAnimClass() != nullptr;
	bProceduralPoseApplied = false;
	InvalidateAnimCache();
	// 手机口径：离屏不求值骨骼姿势（同屏上限 6 只也省）
	MeshComp->VisibilityBasedAnimTickOption =
		EVisibilityBasedAnimTickOption::OnlyTickPoseWhenRendered;
	// 末世罩色压饱和+灰黄（换物种时缓存非空，清旧 MID 覆写
	// 重建；首次装尊重组件上已有覆写材质，见 helper 注释）
	ApplyMeshWastelandTint(MeshTintMaterials.Num() > 0);
	// Mesh 组件 Tick 不在此无条件开关：真有动画在播才开
	// （ApplyAnimSlot/RefreshVisualGate），无动画资产走程序化
	// 偏移、Mesh Tick 保持关，参考姿势也不滑行。
	RefreshPlaceholderVisual(/*bApplyMaterial=*/true);
	RefreshVisualGate();
}

// ============================================================================
// 走动动画：单节点尝试 + 程序化兜底（2027-01-01 新增，治参考姿势滑行）
// ============================================================================

void ALDWildlifeAnimal::InvalidateAnimCache()
{
	for (int32 i = 0; i < 3; ++i)
	{
		if (CachedAnims.IsValidIndex(i))
		{
			CachedAnims[i] = nullptr;
		}
		bAnimResolveTried[i] = false;
	}
	CurrentAnimSlot = EAnimSlot::None;
	LastAnimPlayRate = 1.f;
}

UAnimSequence* ALDWildlifeAnimal::ResolveAnimSequence(EAnimSlot Slot)
{
	if (Slot == EAnimSlot::None)
	{
		return nullptr;
	}
	const int32 Index = (Slot == EAnimSlot::Idle) ? 0
		: (Slot == EAnimSlot::Walk) ? 1 : 2;
	if (bAnimResolveTried[Index])
	{
		return CachedAnims.IsValidIndex(Index) ? CachedAnims[Index] : nullptr;
	}
	bAnimResolveTried[Index] = true; // 负缓存：载不到只试这一次
	USkeletalMeshComponent* MeshComp = GetMesh();
	USkeletalMesh* MeshAsset = MeshComp ? MeshComp->GetSkeletalMeshAsset() : nullptr;
	if (!MeshAsset || !CachedAnims.IsValidIndex(Index))
	{
		return nullptr;
	}
	// 约定路径（资产名须编辑器核对，不假装已存在）：FBX 内含
	// idle/walk/run 动画名（AssetManifest 第 12 节 strings 实测），
	// 但 UE 导入后生成的 AnimSequence 资产名未实测。按网格资产
	// 所在目录依次尝试（以鹿为例）：
	//   1. animal_deer_walk   （<网格名>_<小写状态>，FBX 导入常见）
	//   2. animal_deer_Walk   （<网格名>_<首字母大写状态>）
	//   3. walk / 4. Walk     （裸状态名；靠下方骨骼校验防串物种）
	// 全部载不到则静默回退程序化兜底；编辑器核对到真实资产名后，
	// 若不在候选内，改这里的候选表（或给档案加显式序列软引用）。
	const TCHAR* LowerName = (Slot == EAnimSlot::Idle) ? TEXT("idle")
		: (Slot == EAnimSlot::Walk) ? TEXT("walk") : TEXT("run");
	const TCHAR* UpperName = (Slot == EAnimSlot::Idle) ? TEXT("Idle")
		: (Slot == EAnimSlot::Walk) ? TEXT("Walk") : TEXT("Run");
	const FString MeshName = MeshAsset->GetName();
	// 包路径去尾段即所在目录（不用 FPackageName，少一个头依赖）
	const FString PackagePath = MeshAsset->GetOutermost()->GetName();
	const int32 LastSlash = PackagePath.Find(
		TEXT("/"), ESearchCase::IgnoreCase, ESearchDir::FromEnd);
	const FString Dir = (LastSlash > 0) ? PackagePath.Left(LastSlash) : PackagePath;
	const FString Candidates[4] = {
		FString::Printf(TEXT("%s/%s_%s.%s_%s"), *Dir, *MeshName, LowerName, *MeshName, LowerName),
		FString::Printf(TEXT("%s/%s_%s.%s_%s"), *Dir, *MeshName, UpperName, *MeshName, UpperName),
		FString::Printf(TEXT("%s/%s.%s"), *Dir, LowerName, LowerName),
		FString::Printf(TEXT("%s/%s.%s"), *Dir, UpperName, UpperName),
	};
	USkeleton* MeshSkeleton = MeshAsset->GetSkeleton();
	for (const FString& Candidate : Candidates)
	{
		UAnimSequence* Seq = Cast<UAnimSequence>(
			FSoftObjectPath(Candidate).TryLoad());
		// 骨骼必须与本网格一致才采用：裸状态名可能是别的物种
		// 先导入占的名字，串骨骼播会扭曲/报错，宁可程序化。
		if (Seq && MeshSkeleton && Seq->GetSkeleton() == MeshSkeleton)
		{
			CachedAnims[Index] = Seq;
			UE_LOG(LogLDWildlife, Log,
				TEXT("野生动物动画已接线: %s -> %s"), *MeshName, *Candidate);
			return Seq;
		}
	}
	// 每物种每状态只打一条（静态集跨实例去重），供编辑器核对
	// 资产名；游戏内静默走程序化，不弹窗不刷屏。
	static TSet<FString> LoggedMisses;
	const FString MissKey = MeshName + TEXT("_") + LowerName;
	if (!LoggedMisses.Contains(MissKey))
	{
		LoggedMisses.Add(MissKey);
		UE_LOG(LogLDWildlife, Log,
			TEXT("野生动物动画未找到（约定首选 %s），%s 走程序化兜底；导入后请在编辑器核对 AnimSequence 资产名"),
			*Candidates[0], *MissKey);
	}
	return nullptr;
}

void ALDWildlifeAnimal::ApplyAnimSlot(EAnimSlot Slot, float /*Speed*/)
{
	CurrentAnimSlot = Slot;
	USkeletalMeshComponent* MeshComp = GetMesh();
	if (!MeshComp || !MeshComp->GetSkeletalMeshAsset()
		|| bExternalAnimBP || !bEnableSingleNodeAnim)
	{
		StopSingleNodeAnim(); // 蓝图 AnimBP/占位盒/开关关：不接管
		return;
	}
	UAnimSequence* Seq = ResolveAnimSequence(Slot);
	if (!Seq)
	{
		// 该状态无动画资产：停单节点，程序化权重自动淡入接管
		StopSingleNodeAnim();
		return;
	}
	MeshComp->SetAnimationMode(EAnimationMode::AnimationSingleNode);
	MeshComp->PlayAnimation(Seq, /*bLooping=*/true);
	bSingleNodeAnimActive = true;
	LastAnimPlayRate = -1.f; // 强制下一拍按速度写播放速率
	// 动画在播才开 Mesh Tick；休眠/死亡/隐藏时保持关，
	// RefreshVisualGate 在唤醒/复用时再开。
	MeshComp->SetComponentTickEnabled(
		!bDormant && IsAlive() && !IsHidden());
}

void ALDWildlifeAnimal::StopSingleNodeAnim()
{
	if (bSingleNodeAnimActive && GetMesh())
	{
		GetMesh()->Stop();
	}
	bSingleNodeAnimActive = false;
	// 无动画在播关 Mesh Tick 省预算；蓝图 AnimBP 的 Tick 不动
	if (GetMesh() && !bExternalAnimBP)
	{
		GetMesh()->SetComponentTickEnabled(false);
	}
}

void ALDWildlifeAnimal::RefreshVisualGate()
{
	const bool bWantVisual = IsAlive() && !bDormant && !IsHidden();
	SetActorTickEnabled(bWantVisual);
	USkeletalMeshComponent* MeshComp = GetMesh();
	if (!MeshComp)
	{
		return;
	}
	if (State == ELDWildlifeState::Dead && bExternalAnimBP)
	{
		return; // 蓝图倒地动画还要 Mesh Tick，不关
	}
	const bool bWantMeshTick = bWantVisual
		&& (bSingleNodeAnimActive || bExternalAnimBP);
	if (MeshComp->IsComponentTickEnabled() != bWantMeshTick)
	{
		MeshComp->SetComponentTickEnabled(bWantMeshTick);
	}
}

void ALDWildlifeAnimal::ResetProceduralPose()
{
	if (State == ELDWildlifeState::Dead)
	{
		return; // 尸体侧倒姿态不复位（复位在 ApplySpeciesMesh）
	}
	ProceduralWeight = 0.f;
	MeshYawLag = 0.f;
	SmoothedTurnLean = 0.f;
	bProceduralPoseApplied = false;
	if (GetMesh() && GetMesh()->GetSkeletalMeshAsset())
	{
		GetMesh()->SetRelativeLocation(MeshBaseLocation);
		GetMesh()->SetRelativeRotation(MeshBaseRotation);
	}
	if (PlaceholderMesh && PlaceholderMesh->IsVisible())
	{
		PlaceholderMesh->SetRelativeLocation(PlaceholderBaseLocation);
		PlaceholderMesh->SetRelativeRotation(FRotator::ZeroRotator);
	}
}

void ALDWildlifeAnimal::Tick(float DeltaSeconds)
{
	Super::Tick(DeltaSeconds);
	UpdateVisualMotion(DeltaSeconds);
}

void ALDWildlifeAnimal::UpdateVisualMotion(float DeltaSeconds)
{
	// 自门控兜底：对象池 Acquire 无条件开 Actor Tick，集成方
	// 忘调 ResetForPool/DeactivateForPool 时这里自行停机。
	if (!IsAlive() || bDormant || IsHidden())
	{
		RefreshVisualGate();
		return;
	}
	const float Dt = FMath::Clamp(DeltaSeconds, 0.f, 0.1f);
	if (Dt <= 0.f)
	{
		return;
	}
	const float ActorYaw = GetActorRotation().Yaw;
	const float YawRate = FMath::FindDeltaAngleDegrees(PrevActorYaw, ActorYaw) / Dt;
	PrevActorYaw = ActorYaw;

	// 实际速度（击退滑行也算）：平滑防 0.1s 步进覆写速度时跳变
	const float ActualSpeed = GetVelocity().Size2D();
	SmoothedSpeed = FMath::FInterpTo(SmoothedSpeed, ActualSpeed, Dt, 6.f);
	if (bSingleNodeAnimActive && !bEnableSingleNodeAnim)
	{
		StopSingleNodeAnim(); // 面板运行时关开关也立即生效
		CurrentAnimSlot = EAnimSlot::None;
	}

	// —— 动画槽位（速度阈值带迟滞，防临界速度反复切换）——
	const float RunEnter = FMath::Max(
		Profile.WanderSpeed * 1.8f, Profile.FleeSpeed * 0.5f);
	EAnimSlot DesiredSlot;
	if ((CurrentAnimSlot == EAnimSlot::Run && SmoothedSpeed > RunEnter * 0.72f)
		|| SmoothedSpeed > RunEnter)
	{
		DesiredSlot = EAnimSlot::Run;
	}
	else if ((CurrentAnimSlot == EAnimSlot::Walk && SmoothedSpeed > 14.f)
		|| SmoothedSpeed > 30.f)
	{
		DesiredSlot = EAnimSlot::Walk;
	}
	else
	{
		DesiredSlot = EAnimSlot::Idle;
	}
	if (DesiredSlot != CurrentAnimSlot)
	{
		ApplyAnimSlot(DesiredSlot, SmoothedSpeed);
	}
	// 单节点播放速率随实际速度缩放，防脚步与位移脱节（滑步）
	if (bSingleNodeAnimActive && GetMesh())
	{
		const float Rate = (CurrentAnimSlot == EAnimSlot::Walk)
			? FMath::Clamp(SmoothedSpeed / FMath::Max(Profile.WanderSpeed, 1.f), 0.6f, 1.8f)
			: (CurrentAnimSlot == EAnimSlot::Run)
			? FMath::Clamp(SmoothedSpeed / FMath::Max(Profile.FleeSpeed, 1.f), 0.7f, 1.3f)
			: 1.f;
		if (FMath::Abs(Rate - LastAnimPlayRate) > 0.03f)
		{
			GetMesh()->SetPlayRate(Rate);
			LastAnimPlayRate = Rate;
		}
	}

	// —— 程序化兜底权重：真动画在播则淡出，不叠双份起伏 ——
	const float WeightTarget = (bEnableProceduralMotion
		&& !bSingleNodeAnimActive && !bExternalAnimBP) ? 1.f : 0.f;
	ProceduralWeight = FMath::FInterpTo(ProceduralWeight, WeightTarget, Dt, 5.f);
	if (ProceduralWeight < 0.002f)
	{
		if (bProceduralPoseApplied)
		{
			ResetProceduralPose();
		}
		return;
	}

	// 物种步态系数：兔跳跃、鸡啄食式点头、野猪沉重、鹿轻盈
	float BobAmpScale = 1.f, FreqScale = 1.f, PitchOscScale = 1.f;
	switch (Species)
	{
	case ELDWildlifeSpecies::Rabbit:  BobAmpScale = 2.1f; FreqScale = 0.55f; PitchOscScale = 1.4f; break;
	case ELDWildlifeSpecies::Chicken: BobAmpScale = 0.65f; FreqScale = 1.25f; PitchOscScale = 2.2f; break;
	case ELDWildlifeSpecies::Boar:    BobAmpScale = 0.8f; PitchOscScale = 0.8f; break;
	case ELDWildlifeSpecies::Deer:    BobAmpScale = 1.15f; break;
	case ELDWildlifeSpecies::Goat:    BobAmpScale = 0.95f; break;
	}
	const float Height = FMath::Max(Profile.PlaceholderSize.Z, 20.f);
	const float SpeedSpan = FMath::Max(Profile.FleeSpeed - Profile.WanderSpeed, 1.f);
	const float RunBlend = FMath::Clamp(
		(SmoothedSpeed - Profile.WanderSpeed) / SpeedSpan, 0.f, 1.f);
	const float MoveBlend = FMath::Clamp(SmoothedSpeed / 45.f, 0.f, 1.f);

	// 步态频率随速度缩放：步幅按身高估（走 ~1.15 倍身高、
	// 跑 ~2.25 倍），频率=速度/步幅，钳制防小动物高频抖动
	if (SmoothedSpeed > 5.f)
	{
		const float StrideLength = Height * (1.15f + 1.1f * RunBlend);
		const float FreqHz = FMath::Clamp(
			SmoothedSpeed / StrideLength, 0.8f, 3.2f) * FreqScale;
		MovePhase = FMath::Fmod(MovePhase + 2.f * PI * FreqHz * Dt, 4.f * PI);
	}
	const float SinPhase = FMath::Sin(MovePhase);
	const float BobAmp = FMath::Clamp(Height * 0.04f, 1.f, 5.5f)
		* (1.f + 0.9f * RunBlend) * BobAmpScale * ProceduralBobScale;
	// 起伏带上偏（升多沉少，脚不明显陷地）；兔为跳跃曲线
	const float MoveBob = (Species == ELDWildlifeSpecies::Rabbit)
		? BobAmp * (FMath::Pow(FMath::Max(SinPhase, 0.f), 1.5f) * 1.6f - 0.25f)
		: BobAmp * (0.65f * SinPhase + 0.35f);
	// 前倾（负 Pitch=低头向前，跑时更明显）+ 步态俯仰摆动
	const float MovePitch = -(1.5f + 4.5f * RunBlend)
		+ FMath::Sin(MovePhase + 0.6f) * (1.2f + 2.f * RunBlend) * PitchOscScale;
	// 侧倾摇摆（半频，一步一摇）+ 转弯侧倾
	const float DesiredTurnLean = FMath::Clamp(YawRate * 0.045f, -7.f, 7.f) * MoveBlend;
	SmoothedTurnLean = FMath::FInterpTo(SmoothedTurnLean, DesiredTurnLean, Dt, 5.f);
	const float MoveRoll = FMath::Sin(MovePhase * 0.5f) * (1.6f + 1.6f * RunBlend)
		+ SmoothedTurnLean;

	// 朝向滞后：网格 Yaw 向实际速度方向偏（钳 ±14°），转向/
	// 击退侧滑时身体跟速度走，不横着滑；Actor 朝向本身已由
	// 步进 FaceToward 平滑，这里只补网格子组件的滞后感。
	float DesiredYawLag = 0.f;
	FVector FlatVelocity = GetVelocity();
	FlatVelocity.Z = 0.f;
	if (FlatVelocity.SizeSquared() > 900.f)
	{
		DesiredYawLag = FMath::Clamp(
			FMath::FindDeltaAngleDegrees(ActorYaw, FlatVelocity.Rotation().Yaw),
			-14.f, 14.f) * MoveBlend;
	}
	MeshYawLag = FMath::FInterpTo(MeshYawLag, DesiredYawLag, Dt, 6.f);

	// 静止微动：呼吸起伏；待机吃草式低头摆动，警戒抬头冻结
	const float Now = NowSeconds();
	const float HeightScale = FMath::Clamp(Height / 100.f, 0.4f, 1.3f);
	float IdleBob = FMath::Sin(Now * 1.7f + BreathingPhaseOffset) * 0.35f * HeightScale;
	float IdlePitch = 0.f;
	if (State == ELDWildlifeState::Idle)
	{
		IdlePitch = -2.2f + 2.2f * FMath::Sin(Now * 0.55f + BreathingPhaseOffset);
	}
	else if (State == ELDWildlifeState::Alert)
	{
		IdlePitch = 2.5f;
		IdleBob *= 0.3f;
	}

	const float BobZ = (MoveBob * MoveBlend + IdleBob * (1.f - MoveBlend)) * ProceduralWeight;
	const float Pitch = (MovePitch * MoveBlend + IdlePitch * (1.f - MoveBlend)) * ProceduralWeight;
	const float Roll = MoveRoll * MoveBlend * ProceduralWeight;
	const float YawLag = MeshYawLag * ProceduralWeight;

	// 只偏移网格/占位盒子组件，不动胶囊/碰撞/根组件位置。
	// 旋转在父空间复合：偏移四元数 * 基准四元数（基准含
	// Character 默认 -90 Yaw），Pitch/Roll 语义与 Actor 一致。
	if (GetMesh() && GetMesh()->GetSkeletalMeshAsset())
	{
		GetMesh()->SetRelativeLocation(MeshBaseLocation + FVector(0.f, 0.f, BobZ));
		const FQuat OffsetQuat = FRotator(Pitch, YawLag, Roll).Quaternion();
		GetMesh()->SetRelativeRotation(
			(OffsetQuat * MeshBaseRotation.Quaternion()).Rotator());
	}
	else if (PlaceholderMesh && PlaceholderMesh->IsVisible())
	{
		PlaceholderMesh->SetRelativeLocation(
			PlaceholderBaseLocation + FVector(0.f, 0.f, BobZ));
		PlaceholderMesh->SetRelativeRotation(FRotator(Pitch, YawLag, Roll));
	}
	bProceduralPoseApplied = true;
}

bool ALDWildlifeAnimal::IsAlive() const
{
	return State != ELDWildlifeState::Dead && Survival && Survival->IsAlive();
}

float ALDWildlifeAnimal::NowSeconds() const
{
	return GetWorld() ? GetWorld()->GetTimeSeconds() : 0.f;
}

AActor* ALDWildlifeAnimal::ResolvePlayer()
{
	if (AActor* Cached = CachedPlayer.Get())
	{
		return Cached;
	}
	// 玩家 Pawn 销毁/换 Pawn 后弱引用失效才重新取，不每拍查
	ACharacter* Player = UGameplayStatics::GetPlayerCharacter(this, 0);
	CachedPlayer = Player;
	return Player;
}

void ALDWildlifeAnimal::ScheduleNextStep(float Interval)
{
	if (!GetWorld() || State == ELDWildlifeState::Dead)
	{
		return;
	}
	LastStepInterval = FMath::Max(Interval, 0.02f);
	GetWorld()->GetTimerManager().SetTimer(StepTimer, this,
		&ALDWildlifeAnimal::StepBehavior, LastStepInterval, /*bLoop=*/false);
}

void ALDWildlifeAnimal::SetState(ELDWildlifeState NewState)
{
	if (State == NewState)
	{
		return;
	}
	const ELDWildlifeState OldState = State;
	State = NewState;
	StateEnteredAt = NowSeconds();
	StuckSeconds = 0.f;
	OnStateChanged.Broadcast(OldState, NewState);
}

void ALDWildlifeAnimal::EnterIdle(float MinSeconds, float MaxSeconds)
{
	SetState(ELDWildlifeState::Idle);
	StateEnteredAt = NowSeconds(); // 已在 Idle 时 SetState 不更新，手动刷
	StateDuration = FMath::FRandRange(MinSeconds, MaxSeconds);
	StopMoving();
}

void ALDWildlifeAnimal::PickWanderTarget()
{
	const float Angle = FMath::FRandRange(0.f, 2.f * PI);
	// sqrt 分布让点在圆盘内均匀，不全挤在边缘
	const float Dist = Profile.WanderRadius * FMath::Sqrt(FMath::FRand());
	WanderTarget = HomeLocation + FVector(
		FMath::Cos(Angle) * Dist, FMath::Sin(Angle) * Dist, 0.f);
}

void ALDWildlifeAnimal::StartFlee(AActor* Threat, const FVector& InThreatLocation)
{
	WakeFromDormant();
	ThreatActor = Threat;
	ThreatLocation = InThreatLocation;
	FleeDirection = FlatNormal(GetActorLocation() - InThreatLocation,
		GetActorForwardVector());
	// 逃跑方向带随机偏角，防一群动物排成直线、也防直冲悬崖边
	FleeDirection = FleeDirection.RotateAngleAxis(
		FMath::FRandRange(-25.f, 25.f), FVector::UpVector);
	NextFleeRepathAt = NowSeconds() + 0.6f;
	SetState(ELDWildlifeState::Flee);
	ScheduleNextStep(0.05f);
}

void ALDWildlifeAnimal::StartCharge(AActor* Target)
{
	if (!Target)
	{
		return;
	}
	WakeFromDormant();
	ThreatActor = Target;
	ThreatLocation = Target->GetActorLocation();
	SetState(ELDWildlifeState::Charge);
	ScheduleNextStep(0.05f);
}

void ALDWildlifeAnimal::StopMoving()
{
	if (UCharacterMovementComponent* Move = GetCharacterMovement())
	{
		Move->Velocity.X = 0.f;
		Move->Velocity.Y = 0.f;
	}
}

void ALDWildlifeAnimal::WakeFromDormant()
{
	if (!bDormant)
	{
		return;
	}
	bDormant = false;
	if (UCharacterMovementComponent* Move = GetCharacterMovement())
	{
		Move->SetComponentTickEnabled(true);
	}
	PrevActorYaw = GetActorRotation().Yaw; // 防醒来首帧转弯侧倾跳变
	RefreshVisualGate(); // 恢复视觉 Tick 与在播动画的 Mesh Tick
}

void ALDWildlifeAnimal::FaceToward(const FVector& WorldPoint,
	float DeltaSeconds, float TurnInterpSpeed)
{
	const FVector To = WorldPoint - GetActorLocation();
	if (To.SizeSquared2D() < 1.f)
	{
		return;
	}
	const FRotator TargetRot(0.f, To.Rotation().Yaw, 0.f);
	SetActorRotation(FMath::RInterpTo(GetActorRotation(), TargetRot,
		DeltaSeconds, TurnInterpSpeed));
}

void ALDWildlifeAnimal::SteerToward(const FVector& Direction, float Speed,
	float DeltaSeconds)
{
	UCharacterMovementComponent* Move = GetCharacterMovement();
	if (!Move)
	{
		return;
	}
	// 击退暂停/硬直/坠落期间不覆写速度：击退与硬直表现优先，
	// 坠落时水平速度交给物理，落地后步进自动接管。
	if (NowSeconds() < SteeringPauseUntil
		|| (DamageReceiver && DamageReceiver->IsStaggered())
		|| Move->MovementMode == MOVE_Falling)
	{
		return;
	}
	const FVector Dir = FlatNormal(Direction, GetActorForwardVector());
	CurrentMoveDir = Dir;
	Move->Velocity.X = Dir.X * Speed;
	Move->Velocity.Y = Dir.Y * Speed;
	FaceToward(GetActorLocation() + Dir * 100.f, DeltaSeconds,
		State == ELDWildlifeState::Wander ? 4.f : 10.f);
}

void ALDWildlifeAnimal::StepBehavior()
{
	// 池中兜底：集成方忘调 DeactivateForPool 就 Release 时，
	// Actor 被隐藏，本拍停机不再重排，池里不空转耗电。
	if (State == ELDWildlifeState::Dead || IsHidden())
	{
		StopMoving();
		RefreshVisualGate(); // 池中/尸体视觉 Tick 一并停机
		return;
	}
	const float Dt = LastStepInterval;
	const float Now = NowSeconds();
	const FVector MyLoc = GetActorLocation();
	AActor* Player = ResolvePlayer();
	const float PlayerDistSq = Player
		? FVector::DistSquared(MyLoc, Player->GetActorLocation())
		: TNumericLimits<float>::Max();

	// —— 距离分级：远距休眠（只查距离，不做行为/移动）——
	if (bDormant)
	{
		// 唤醒距离钳到休眠距离以内，防面板误填导致边界反复开关
		if (PlayerDistSq <= FMath::Square(FMath::Min(WakeDistance, DormantDistance * 0.9f)))
		{
			WakeFromDormant();
		}
		else
		{
			ScheduleNextStep(2.0f);
			return;
		}
	}
	else if ((State == ELDWildlifeState::Idle || State == ELDWildlifeState::Wander)
		&& PlayerDistSq > FMath::Square(DormantDistance))
	{
		// 逃跑/冲撞/警戒中不休眠（受惊状态先跑完，防远距狙击后
		// 动物原地冻结）；无玩家 Pawn 时同样休眠等玩家出现。
		StopMoving();
		bDormant = true;
		if (UCharacterMovementComponent* Move = GetCharacterMovement())
		{
			Move->SetComponentTickEnabled(false);
		}
		// 远距休眠：视觉 Tick 与 Mesh Tick 全关、程序化偏移
		// 复位（60m 外起伏看不见，不白算；醒来从基准姿态续）
		ResetProceduralPose();
		RefreshVisualGate();
		ScheduleNextStep(2.0f);
		return;
	}

	// 视觉 Tick 频率按玩家距离分级（步进顺手调，不新增定时器）：
	// 28m 内 30Hz 保起伏顺滑，28m 外 15Hz（起伏细节已难分辨）
	PrimaryActorTick.TickInterval =
		PlayerDistSq <= FMath::Square(2800.f) ? (1.f / 30.f) : (1.f / 15.f);

	// —— 卡住检测（无寻路兜底）：想移动却几乎没位移 ——
	const bool bWantsMove = (State == ELDWildlifeState::Wander
		|| State == ELDWildlifeState::Flee || State == ELDWildlifeState::Charge);
	if (bWantsMove && Now >= SteeringPauseUntil)
	{
		const float Moved = FVector::Dist2D(MyLoc, LastStepLocation);
		const float Expected = Profile.WanderSpeed * Dt; // 用最低速估期望位移
		if (Moved < Expected * 0.2f)
		{
			StuckSeconds += Dt;
		}
		else
		{
			StuckSeconds = 0.f;
		}
		if (StuckSeconds >= 1.0f)
		{
			StuckSeconds = 0.f;
			if (State == ELDWildlifeState::Wander)
			{
				EnterIdle(1.f, 3.f); // 放弃这个闲逛点，稍后再换
			}
			else if (State == ELDWildlifeState::Flee)
			{
				// 贴墙了：逃跑方向转 90° 绕开，推迟下次重算
				FleeDirection = FleeDirection.RotateAngleAxis(
					FMath::RandBool() ? 90.f : -90.f, FVector::UpVector);
				NextFleeRepathAt = Now + 0.8f;
			}
			else // Charge 贴墙：侧移一步再继续追
			{
				if (UCharacterMovementComponent* Move = GetCharacterMovement())
				{
					const FVector Side = CurrentMoveDir.RotateAngleAxis(
						FMath::RandBool() ? 90.f : -90.f, FVector::UpVector);
					Move->Velocity.X = Side.X * Profile.FleeSpeed;
					Move->Velocity.Y = Side.Y * Profile.FleeSpeed;
				}
				SteeringPauseUntil = Now + 0.4f;
			}
		}
	}
	LastStepLocation = MyLoc;

	// —— 状态机 ——
	float NextInterval = 0.4f;
	switch (State)
	{
	case ELDWildlifeState::Idle:
	{
		NextInterval = 0.4f;
		if (Player && PlayerDistSq <= FMath::Square(Profile.SenseRadius))
		{
			ThreatActor = Player;
			ThreatLocation = Player->GetActorLocation();
			SetState(ELDWildlifeState::Alert);
			StateDuration = Profile.AlertSeconds;
			StopMoving();
			NextInterval = 0.15f;
		}
		else if (Now - StateEnteredAt >= StateDuration)
		{
			if (FMath::FRand() < 0.75f)
			{
				PickWanderTarget();
				SetState(ELDWildlifeState::Wander);
				NextInterval = 0.1f;
			}
			else
			{
				EnterIdle(2.f, 6.f); // 继续吃草，不必一直走
			}
		}
		break;
	}
	case ELDWildlifeState::Wander:
	{
		NextInterval = 0.1f;
		if (Player && PlayerDistSq <= FMath::Square(Profile.SenseRadius))
		{
			ThreatActor = Player;
			ThreatLocation = Player->GetActorLocation();
			SetState(ELDWildlifeState::Alert);
			StateDuration = Profile.AlertSeconds;
			StopMoving();
			NextInterval = 0.15f;
			break;
		}
		const FVector ToTarget = WanderTarget - MyLoc;
		// 到达或闲逛超时（目标在不可达处时防无限贴墙）则待机
		if (ToTarget.SizeSquared2D() <= FMath::Square(120.f)
			|| Now - StateEnteredAt > 20.f)
		{
			EnterIdle(2.f, 6.f);
			NextInterval = 0.4f;
			break;
		}
		SteerToward(ToTarget, Profile.WanderSpeed, Dt);
		break;
	}
	case ELDWildlifeState::Alert:
	{
		NextInterval = 0.15f;
		StopMoving();
		AActor* Threat = ThreatActor.Get();
		const FVector ThreatLoc = Threat ? Threat->GetActorLocation() : ThreatLocation;
		FaceToward(ThreatLoc, Dt, 8.f);
		const float ThreatDistSq = FVector::DistSquared(MyLoc, ThreatLoc);
		if (Species == ELDWildlifeSpecies::Boar)
		{
			if (Threat && ThreatDistSq <= FMath::Square(BoarAttackTriggerRadius))
			{
				StartCharge(Threat);
				NextInterval = 0.1f;
			}
			else if (ThreatDistSq > FMath::Square(Profile.SenseRadius * 1.2f))
			{
				EnterIdle(1.f, 3.f); // 玩家退开，野猪收警告
				NextInterval = 0.4f;
			}
			else if (Now - StateEnteredAt >= StateDuration)
			{
				// 玩家不退也不贴近：续警告，不主动冲（受击/贴脸才打）
				StateEnteredAt = Now;
			}
		}
		else
		{
			if (ThreatDistSq > FMath::Square(Profile.SenseRadius * 1.35f))
			{
				EnterIdle(1.f, 3.f); // 威胁走远，虚惊一场
				NextInterval = 0.4f;
			}
			else if (Now - StateEnteredAt >= StateDuration)
			{
				StartFlee(Threat, ThreatLoc);
				NextInterval = 0.1f;
			}
		}
		break;
	}
	case ELDWildlifeState::Flee:
	{
		NextInterval = 0.1f;
		AActor* Threat = ThreatActor.Get();
		if (Threat)
		{
			ThreatLocation = Threat->GetActorLocation();
		}
		if (Now >= NextFleeRepathAt)
		{
			NextFleeRepathAt = Now + 0.6f;
			FleeDirection = FlatNormal(MyLoc - ThreatLocation,
				GetActorForwardVector());
			FleeDirection = FleeDirection.RotateAngleAxis(
				FMath::FRandRange(-20.f, 20.f), FVector::UpVector);
		}
		SteerToward(FleeDirection, Profile.FleeSpeed, Dt);
		// 跑够最短时间且威胁已远才停；停下后以新位置为家，
		// 不长途跋涉回旧家（途中再撞玩家等于白跑）
		const float ThreatDistSq = FVector::DistSquared(MyLoc, ThreatLocation);
		if (Now - StateEnteredAt >= 2.5f
			&& ThreatDistSq > FMath::Square(Profile.SenseRadius * 1.4f))
		{
			HomeLocation = MyLoc;
			EnterIdle(2.f, 5.f);
			NextInterval = 0.4f;
		}
		else if (Now - StateEnteredAt > 15.f)
		{
			// 兜底：威胁一直追/位置异常时不无限跑（防跑出流式地块）
			HomeLocation = MyLoc;
			EnterIdle(2.f, 5.f);
			NextInterval = 0.4f;
		}
		break;
	}
	case ELDWildlifeState::Charge:
	{
		NextInterval = 0.1f;
		AActor* Target = ThreatActor.Get();
		ULDSurvivalComponent* TargetSurvival = Target
			? Target->FindComponentByClass<ULDSurvivalComponent>() : nullptr;
		const bool bTargetGone = !Target
			|| (TargetSurvival && !TargetSurvival->IsAlive());
		const float TargetDistSq = Target
			? FVector::DistSquared(MyLoc, Target->GetActorLocation())
			: TNumericLimits<float>::Max();
		if (bTargetGone
			|| Now - StateEnteredAt > BoarChargeMaxSeconds
			|| TargetDistSq > FMath::Square(Profile.SenseRadius * 2.f))
		{
			HomeLocation = MyLoc; // 收手后就地安家
			EnterIdle(2.f, 5.f);
			NextInterval = 0.4f;
			break;
		}
		ThreatLocation = Target->GetActorLocation();
		FaceToward(ThreatLocation, Dt, 10.f);
		if (TargetDistSq <= FMath::Square(BoarAttackRange)
			&& Now - LastBoarAttackAt >= BoarAttackCooldown)
		{
			LastBoarAttackAt = Now;
			SteeringPauseUntil = Now + 0.45f; // 攻击后摇，不贴身连打
			StopMoving();
			// 伤害走目标受击组件（吃硬直/击退/受击反应），
			// 无受击组件走现有直扣兜底，与武器命中同口径。
			// 死因分类：Instigator 是野猪（非感染者），受击组件
			// 按现有分类记环境/未知——如需死因写「野猪」，集成时
			// 在 ClassifyDamageSource 增加野生动物分支。
			FLDDamageInfo Info;
			Info.BaseDamage = BoarAttackDamage;
			Info.DamageType = ELDDamageType::Melee;
			Info.HitZone = ELDHitZone::Body;
			Info.KnockbackImpulse = 450.f;
			Info.StaggerPower = 18.f;
			Info.HitLocation = ThreatLocation;
			Info.HitDirection = FlatNormal(ThreatLocation - MyLoc,
				GetActorForwardVector());
			Info.Instigator = this;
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
		else if (Now >= SteeringPauseUntil)
		{
			SteerToward(ThreatLocation - MyLoc, Profile.FleeSpeed, Dt);
		}
		break;
	}
	case ELDWildlifeState::Dead:
	default:
		return;
	}

	// ±15% 抖动错峰：一群动物步进不齐步，手机帧耗时更平
	ScheduleNextStep(NextInterval * FMath::FRandRange(0.85f, 1.15f));
}

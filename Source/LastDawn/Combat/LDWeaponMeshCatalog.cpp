#include "Combat/LDWeaponMeshCatalog.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/StaticMesh.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "World/LDWildlifeAnimal.h" // LDAnimalWastelandTint 共用罩色 helper

DEFINE_LOG_CATEGORY_STATIC(LogLDWeaponMesh, Log, All);

namespace
{
	// 导入约定路径（与 import_cc0_assets.py PolyPizza_Weapons
	// 规则一致：源 SM_<名>.glb 落 /Game/Weapons/Imported/
	// PolyPizza_Weapons/SM_<名>）
	FLDWeaponMeshSpec MakeSpec(const TCHAR* Name, float TargetLengthCm,
		const FLinearColor& Tint, float Saturation)
	{
		FLDWeaponMeshSpec Spec;
		Spec.MeshPath = FSoftObjectPath(FString::Printf(
			TEXT("/Game/Weapons/Imported/PolyPizza_Weapons/SM_%s.SM_%s"),
			Name, Name));
		Spec.TargetLengthCm = TargetLengthCm;
		Spec.Tint = Tint;
		Spec.Saturation = Saturation;
		return Spec;
	}

	// 罩色：基准灰黄 (0.72,0.68,0.58) 按武器材质微调——
	// 木质偏暖褐、枪械金属偏冷灰（原色已是暗色平色，
	// 饱和压轻些防糊成一团）；数值待编辑器看图微调。
	FLDWeaponMeshSpec StoneAxeSpec()
	{ return MakeSpec(TEXT("StoneAxe"), 55.f, FLinearColor(0.74f, 0.66f, 0.52f), 0.58f); }
	FLDWeaponMeshSpec WoodenClubSpec()
	{ return MakeSpec(TEXT("WoodenClub"), 75.f, FLinearColor(0.76f, 0.66f, 0.50f), 0.60f); }
	FLDWeaponMeshSpec WoodenBowSpec()
	{ return MakeSpec(TEXT("WoodenBow"), 140.f, FLinearColor(0.74f, 0.64f, 0.50f), 0.58f); }
	FLDWeaponMeshSpec CrossbowSpec()
	{ return MakeSpec(TEXT("Crossbow"), 70.f, FLinearColor(0.72f, 0.66f, 0.54f), 0.58f); }
	FLDWeaponMeshSpec PistolSpec()
	{ return MakeSpec(TEXT("Pistol"), 22.f, FLinearColor(0.68f, 0.68f, 0.64f), 0.70f); }
	FLDWeaponMeshSpec AssaultRifleSpec()
	{ return MakeSpec(TEXT("AssaultRifle"), 95.f, FLinearColor(0.70f, 0.68f, 0.58f), 0.65f); }
	FLDWeaponMeshSpec ShotgunSpec()
	{ return MakeSpec(TEXT("Shotgun"), 100.f, FLinearColor(0.72f, 0.66f, 0.54f), 0.62f); }
	FLDWeaponMeshSpec SniperRifleSpec()
	{ return MakeSpec(TEXT("SniperRifle"), 120.f, FLinearColor(0.68f, 0.70f, 0.60f), 0.62f); }
	// 箭矢投射物：70cm 真实箭长量级，木质暖褐罩色同弓口径
	FLDWeaponMeshSpec ArrowSpec()
	{ return MakeSpec(TEXT("Arrow"), 70.f, FLinearColor(0.74f, 0.64f, 0.50f), 0.58f); }
}

FLDWeaponMeshSpec LDWeaponMeshCatalog::ResolveArrowSpec()
{
	return ArrowSpec();
}

FLDWeaponMeshSpec LDWeaponMeshCatalog::Resolve(FName WeaponId,
	ELDWeaponType WeaponType, ELDAmmoType AmmoType)
{
	const FString Id = WeaponId.ToString();
	// WeaponId 子串优先（大小写不敏感；顺序：狙击/霰弹在
	// 步枪前、弩在弓前，防 SniperRifle 误命中 Rifle）
	if (Id.Contains(TEXT("Sniper"), ESearchCase::IgnoreCase)) return SniperRifleSpec();
	if (Id.Contains(TEXT("Shotgun"), ESearchCase::IgnoreCase)) return ShotgunSpec();
	if (Id.Contains(TEXT("Crossbow"), ESearchCase::IgnoreCase)) return CrossbowSpec();
	if (Id.Contains(TEXT("StoneAxe"), ESearchCase::IgnoreCase)
		|| Id.Contains(TEXT("Axe"), ESearchCase::IgnoreCase)) return StoneAxeSpec();
	if (Id.Contains(TEXT("Club"), ESearchCase::IgnoreCase)
		|| Id.Contains(TEXT("Bat"), ESearchCase::IgnoreCase)) return WoodenClubSpec();
	if (Id.Contains(TEXT("Bow"), ESearchCase::IgnoreCase)) return WoodenBowSpec();
	if (Id.Contains(TEXT("Pistol"), ESearchCase::IgnoreCase)) return PistolSpec();
	if (Id.Contains(TEXT("Rifle"), ESearchCase::IgnoreCase)) return AssaultRifleSpec();

	// 弹药类型次之（WeaponId 未登记/占位名时按枪种选）
	switch (AmmoType)
	{
	case ELDAmmoType::Sniper762:  return SniperRifleSpec();
	case ELDAmmoType::Shotgun12g: return ShotgunSpec();
	case ELDAmmoType::Pistol9mm:  return PistolSpec();
	case ELDAmmoType::Rifle556:   return AssaultRifleSpec();
	case ELDAmmoType::Arrow:      return WoodenBowSpec();
	default: break;
	}

	// 武器类型兜底
	switch (WeaponType)
	{
	case ELDWeaponType::Bow: return WoodenBowSpec();
	case ELDWeaponType::Gun: return AssaultRifleSpec();
	case ELDWeaponType::Melee:
	default:                 return WoodenClubSpec();
	}
}

bool LDWeaponMeshCatalog::ApplyToComponent(UStaticMeshComponent* MeshComp,
	const FLDWeaponMeshSpec& Spec,
	TArray<UMaterialInstanceDynamic*>& CachedTintMIDs)
{
	if (!MeshComp || !Spec.MeshPath.IsValid())
	{
		return false;
	}
	UStaticMesh* Loaded = Cast<UStaticMesh>(Spec.MeshPath.TryLoad());
	if (!Loaded)
	{
		// 资产未导入（首次打包前须跑 import_cc0_assets.py）
		// 或路径对不上：只打一次警告，调用方回退占位盒。
		static TSet<FString> WarnedPaths;
		const FString PathStr = Spec.MeshPath.ToString();
		if (!WarnedPaths.Contains(PathStr))
		{
			WarnedPaths.Add(PathStr);
			UE_LOG(LogLDWeaponMesh, Warning,
				TEXT("武器正式网格未加载（未导入或路径不符），回退占位盒: %s"),
				*PathStr);
		}
		return false;
	}
	const bool bMeshChanged = MeshComp->GetStaticMesh() != Loaded;
	MeshComp->SetStaticMesh(Loaded);
	// 按导入包围盒最长边归一化到目标长度（GLB 节点 x100
	// 缩放导入后尺寸不确定，归一化后与源单位无关）；
	// 包围盒异常时保持 1.0 不乱缩。
	if (Spec.TargetLengthCm > 0.f)
	{
		const FVector Extent = Loaded->GetBounds().BoxExtent;
		const float MaxDim = FMath::Max3(Extent.X, Extent.Y, Extent.Z) * 2.f;
		if (MaxDim > KINDA_SMALL_NUMBER)
		{
			const float Scale = Spec.TargetLengthCm / MaxDim;
			MeshComp->SetRelativeScale3D(FVector(Scale));
		}
	}
	// 末世罩色：与动物同一 helper（母材质有 Saturation/Tint
	// 参数才真压饱和，否则退化罩色/未生效并打路径日志；
	// 导入网格材质槽换 M_Wasteland_Master 实例后自动生效）。
	LDAnimalWastelandTint::Apply(MeshComp, Spec.Tint, Spec.Saturation,
		CachedTintMIDs, bMeshChanged);
	return true;
}

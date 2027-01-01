#pragma once
#include "CoreMinimal.h"
#include "Combat/LDCombatTypes.h"

class UStaticMesh;
class UStaticMeshComponent;
class UMaterialInstanceDynamic;

// 武器正式网格目录（2027-01-01 武器模型批）：把 CC0 真下载网格
// （Content/_ThirdParty/PolyPizza_Weapons/，清单见
// Docs/AssetManifest.md 第 15 节）按 WeaponId/弹药/武器类型
// 选给 ALDWeaponBase。Data->Mesh（蓝图/DataAsset 手填）永远
// 优先；本目录只在 Data->Mesh 为空或加载失败时兜底，资产未
// 导入/加载失败回退基础形占位盒，不硬依赖、不崩。
// 导入路径约定与 import_cc0_assets.py 的 PolyPizza_Weapons
// 规则逐字一致（/Game/Weapons/Imported/PolyPizza_Weapons/
// SM_<名>），改一处必须同步另一处，否则回退占位盒。
// 手机口径：全部低模（224~1617 tris/件）、无 Tick、装配时
// 一次性 LoadSynchronous（切武器低频）；贴图上限沿用导入
// 脚本默认 2048（武器 4K 只极致档开关，默认关）。
struct LASTDAWN_API FLDWeaponMeshSpec
{
	// 软引用路径（空 = 无正式网格，走占位盒）
	FSoftObjectPath MeshPath;
	// 归一化目标最长边（cm）：Poly Pizza GLB 节点带 x100
	// 缩放、导入后实际尺寸不确定，按导入包围盒归一化到
	// 真实武器量级（同摩托 ResolveVisual 口径），朝向
	// 仍须编辑器目视核对（预期长轴朝 Actor +X）。
	float TargetLengthCm = 0.f;
	// 末世罩色（灰黄 0.72,0.68,0.58 基准按材质微调，
	// 同 LDAnimalWastelandTint 动物罩色口径）
	FLinearColor Tint = FLinearColor(0.72f, 0.68f, 0.58f);
	float Saturation = 0.6f;
};

namespace LDWeaponMeshCatalog
{
	// 按 WeaponId 子串优先、弹药类型次之、武器类型兜底选网格。
	// WeaponId 命名未定版（工厂/DataAsset 各线在落），子串
	// 匹配对 StoneAxe/Weapon_StoneAxe 等写法都成立。
	FLDWeaponMeshSpec Resolve(FName WeaponId, ELDWeaponType WeaponType,
		ELDAmmoType AmmoType);

	// 箭矢投射物专用规格（SM_Arrow，归一化约 70cm 真实箭长）：
	// 与 Resolve() 分开——Resolve() 的 ELDAmmoType::Arrow 返回
	// 的是弓本体网格，飞出去的箭不能误用弓网格。调用方为
	// ALDProjectile（Launch 低频时装配，池复用见其 RefreshVisual）。
	FLDWeaponMeshSpec ResolveArrowSpec();

	// 把规格装到组件上：加载成功设网格+按包围盒归一化缩放+
	// 末世罩色（MID 缓存由调用方持有、UPROPERTY 保活）；
	// 加载失败返回 false 且不动组件（调用方回退占位盒）。
	bool ApplyToComponent(UStaticMeshComponent* MeshComp,
		const FLDWeaponMeshSpec& Spec,
		TArray<UMaterialInstanceDynamic*>& CachedTintMIDs);
}

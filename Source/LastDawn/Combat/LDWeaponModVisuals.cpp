#include "Combat/LDWeaponModVisuals.h"
#include "Combat/LDCombatData.h"   // ULDWeaponData::Range（光束长度）
#include "Combat/LDWeaponBase.h"   // 拥有者武器 Data/修正缓存（仅 .cpp 引用，无循环）
#include "Components/StaticMeshComponent.h"
#include "Engine/StaticMesh.h"
#include "Engine/World.h"          // 激光束射线截断 / 定时器
#include "GameFramework/Actor.h"
#include "LDQualitySettings.h"     // 画质档/热降级步数（光束静默减弱）
#include "Materials/MaterialInstanceDynamic.h"
#include "Materials/MaterialInterface.h"
#include "TimerManager.h"

// ============================================================================
// 配件外观规格表：每件配件 = 若干基础形拼装件（相对槽位锚点的
// 偏移/尺寸/旋转/颜色）。尺寸单位 cm；Cube/Cylinder 原始边长/直径
// 高均为 100cm，缩放 = SizeCm/100（与护甲板片同口径）。圆柱默认
// 轴 +Z：Pitch 90 转轴朝 +X（镜筒/消音筒），Roll 90 转轴朝 Y
// （弹鼓盘面）。颜色末世低饱和、按配件档位区分（品质口径见
// Docs/WeaponMods.md §2）：Common 土褐布、Uncommon 橄榄、
// Rare 暗钢、Epic 暗钢+锈铁点缀；槽位默认件（未知 Id 回退）锈铁。
// 锚点与偏移均为骨架猜测值，待正式武器网格定版后校准（头文件）。
// ============================================================================
namespace
{
constexpr int32 ModShapeCube = 0;
constexpr int32 ModShapeCylinder = 1;

// 末世染色（线性色，低饱和；与护甲板片色板同族）
const FLinearColor ColorOlive(0.300f, 0.330f, 0.190f);       // Uncommon 橄榄
const FLinearColor ColorOliveDark(0.215f, 0.245f, 0.145f);   // 橄榄压暗件
const FLinearColor ColorRustIron(0.365f, 0.235f, 0.155f);    // 锈铁（默认件/Epic 点缀）
const FLinearColor ColorDarkSteel(0.160f, 0.170f, 0.180f);   // Rare/Epic 暗钢
const FLinearColor ColorDarkSteelLight(0.240f, 0.250f, 0.270f); // 暗钢提亮件
const FLinearColor ColorClothWrap(0.380f, 0.300f, 0.200f);   // Common 土褐布缠带
const FLinearColor ColorLensGlass(0.050f, 0.080f, 0.100f);   // 镜片深玻璃
const FLinearColor ColorRedDotLens(0.350f, 0.050f, 0.040f);  // 红点镜片暗红
const FLinearColor ColorLaserLens(0.800f, 0.060f, 0.050f);   // 激光镜头亮红点
// 激光束 HDR 亮红（>1 分量）：无正式半透明/自发光材质资产，
// 回退 BasicShapeMaterial 动态染色靠高亮红显形（有 Bloom 时
// 轻微溢光）；不透明细圆柱，非真半透明，正式材质落地后换母材质。
const FLinearColor ColorLaserBeam(3.000f, 0.080f, 0.060f);
// 激光束起点相对 GripAnchor 的偏移：镜头点规格（中心 3.8/轴长
// 0.8）的前端面，光束自此向 +X 发出（改镜头规格须同步此处）。
const FVector LaserBeamOriginOffset(4.2f, 3.4f, -1.f);

// 光束档位策略（读法同 LDCameraShake::QualityScaleFactor）：
// 流畅档缩短变细降频、热降级 1 级缩短降频、2 级起静默关闭，
// 均衡（默认）/极致全长全频。只减光束这一根网格+射线节拍，
// 不动静态挂件、不弹窗。
struct FLaserBeamQuality
{
	bool bShow = true;
	float LengthScale = 1.f;
	float DiameterScale = 1.f;
	int32 TraceEveryNUpdates = 1; // 每 N 次定时器回调做一次射线
};
FLaserBeamQuality LaserBeamQualityNow()
{
	FLaserBeamQuality Quality;
	const int32 ThermalStep = ULDQualitySettings::GetThermalStep();
	if (ThermalStep >= 2)
	{
		Quality.bShow = false; // 过热先保帧率/温度，光束整根关
		return Quality;
	}
	if (ULDQualitySettings::GetCurrentTier() == ELDQualityTier::Smooth)
	{
		Quality.LengthScale *= 0.5f;
		Quality.DiameterScale *= 0.8f;
		Quality.TraceEveryNUpdates = FMath::Max(Quality.TraceEveryNUpdates, 3);
	}
	if (ThermalStep == 1)
	{
		Quality.LengthScale *= 0.6f;
		Quality.TraceEveryNUpdates = FMath::Max(Quality.TraceEveryNUpdates, 2);
	}
	return Quality;
}

struct FModPieceSpec
{
	int32 Shape;
	FVector Offset;   // 相对槽位锚点（cm）
	FVector SizeCm;   // 基础形尺寸（cm）；圆柱为（直径, 直径, 轴长）
	FRotator Rotation;
	FLinearColor Color;
};

FModPieceSpec Box(const FVector& Offset, const FVector& SizeCm,
	const FLinearColor& Color, const FRotator& Rotation = FRotator::ZeroRotator)
{
	return FModPieceSpec{ ModShapeCube, Offset, SizeCm, Rotation, Color };
}
// 轴朝 +X 的圆筒（镜筒/枪口件）：Pitch 90 把 +Z 轴转到 +X
FModPieceSpec TubeX(const FVector& Offset, float Diameter, float Length,
	const FLinearColor& Color)
{
	return FModPieceSpec{ ModShapeCylinder, Offset,
		FVector(Diameter, Diameter, Length), FRotator(90.f, 0.f, 0.f), Color };
}
// 轴朝 Y 的圆盘（弹鼓）：Roll 90 把 +Z 轴转到 Y
FModPieceSpec DiscY(const FVector& Offset, float Diameter, float Thickness,
	const FLinearColor& Color)
{
	return FModPieceSpec{ ModShapeCylinder, Offset,
		FVector(Diameter, Diameter, Thickness), FRotator(0.f, 0.f, 90.f), Color };
}
// 竖直圆柱（前握把柱/旋钮）：轴保持 +Z
FModPieceSpec PostZ(const FVector& Offset, float Diameter, float Height,
	const FLinearColor& Color)
{
	return FModPieceSpec{ ModShapeCylinder, Offset,
		FVector(Diameter, Diameter, Height), FRotator::ZeroRotator, Color };
}

// ---- 10 件配件规格（ItemId 与 LDWeaponModComponent 默认表一致）----

// 红点瞄具（Uncommon 橄榄）：矮盒体 + 前镜片 + 顶旋钮，一眼是红点
const TArray<FModPieceSpec>& SpecsRedDotSight()
{
	static const TArray<FModPieceSpec> Specs = {
		Box(FVector(0.f, 0.f, 1.f), FVector(6.f, 3.f, 2.f), ColorOliveDark),       // 导轨脚
		Box(FVector(0.f, 0.f, 5.f), FVector(7.f, 4.5f, 5.5f), ColorOlive),         // 盒体
		Box(FVector(3.6f, 0.f, 5.f), FVector(0.8f, 3.4f, 4.f), ColorRedDotLens),   // 前镜片
		PostZ(FVector(-1.f, 0.f, 8.5f), 2.2f, 1.6f, ColorDarkSteel),               // 顶旋钮
	};
	return Specs;
}

// 4 倍镜（Epic 暗钢+锈铁环）：长镜筒 + 物镜筒 + 目镜 + 双脚
const TArray<FModPieceSpec>& SpecsScope4x()
{
	static const TArray<FModPieceSpec> Specs = {
		TubeX(FVector(0.f, 0.f, 5.f), 6.f, 26.f, ColorDarkSteel),                  // 主镜筒
		TubeX(FVector(11.f, 0.f, 5.f), 8.f, 6.f, ColorDarkSteelLight),             // 物镜筒
		TubeX(FVector(14.2f, 0.f, 5.f), 6.6f, 0.8f, ColorLensGlass),               // 前镜片
		TubeX(FVector(-12.f, 0.f, 5.f), 5.f, 5.f, ColorDarkSteel),                 // 目镜
		TubeX(FVector(7.5f, 0.f, 5.f), 6.8f, 1.6f, ColorRustIron),                 // 锈铁装饰环
		PostZ(FVector(-1.f, 0.f, 9.f), 3.f, 2.4f, ColorDarkSteelLight),            // 顶部旋钮
		Box(FVector(6.f, 0.f, 0.5f), FVector(3.f, 3.f, 3.f), ColorDarkSteel),      // 前镜脚
		Box(FVector(-6.f, 0.f, 0.5f), FVector(3.f, 3.f, 3.f), ColorDarkSteel),     // 后镜脚
	};
	return Specs;
}

// 消音器（Rare 暗钢）：长粗筒自枪口向 +X 延伸
const TArray<FModPieceSpec>& SpecsSuppressor()
{
	static const TArray<FModPieceSpec> Specs = {
		TubeX(FVector(0.5f, 0.f, 0.f), 6.2f, 2.f, ColorDarkSteelLight),            // 后接口环
		TubeX(FVector(9.f, 0.f, 0.f), 5.5f, 18.f, ColorDarkSteel),                 // 筒体
		TubeX(FVector(18.2f, 0.f, 0.f), 4.6f, 1.f, ColorDarkSteelLight),           // 前端盖
	};
	return Specs;
}

// 补偿器（Rare 暗钢）：短粗筒 + 顶部泄气口小块，与消音器剪影分清
const TArray<FModPieceSpec>& SpecsCompensator()
{
	static const TArray<FModPieceSpec> Specs = {
		TubeX(FVector(4.f, 0.f, 0.f), 6.4f, 8.f, ColorDarkSteel),                  // 筒体
		Box(FVector(3.f, 0.f, 3.4f), FVector(1.6f, 3.f, 1.2f), ColorRustIron),     // 泄气口 1
		Box(FVector(5.6f, 0.f, 3.4f), FVector(1.6f, 3.f, 1.2f), ColorRustIron),   // 泄气口 2
		TubeX(FVector(8.2f, 0.f, 0.f), 5.4f, 1.2f, ColorDarkSteelLight),           // 前环
	};
	return Specs;
}

// 扩容弹匣（Uncommon 橄榄）：两段微弯加长匣 + 底板
const TArray<FModPieceSpec>& SpecsExtendedMag()
{
	static const TArray<FModPieceSpec> Specs = {
		Box(FVector(0.5f, 0.f, -6.f), FVector(5.5f, 3.2f, 12.f), ColorOlive,
			FRotator(6.f, 0.f, 0.f)),                                              // 上段
		Box(FVector(2.2f, 0.f, -15.f), FVector(5.2f, 3.f, 9.f), ColorOliveDark,
			FRotator(16.f, 0.f, 0.f)),                                             // 下段（弯出弧度）
		Box(FVector(3.6f, 0.f, -19.5f), FVector(6.4f, 3.8f, 1.6f), ColorDarkSteel,
			FRotator(16.f, 0.f, 0.f)),                                             // 底板
	};
	return Specs;
}

// 快速弹匣（Uncommon 橄榄）：标准长匣 + 底部拉环（快拔剪影）
const TArray<FModPieceSpec>& SpecsQuickMag()
{
	static const TArray<FModPieceSpec> Specs = {
		Box(FVector(0.f, 0.f, -5.5f), FVector(5.5f, 3.2f, 11.f), ColorOlive,
			FRotator(6.f, 0.f, 0.f)),                                              // 匣体
		Box(FVector(1.2f, 0.f, -11.5f), FVector(6.6f, 4.f, 1.6f), ColorDarkSteel), // 底板
		Box(FVector(1.2f, -1.6f, -14.f), FVector(1.f, 0.8f, 4.f), ColorOliveDark), // 拉环左臂
		Box(FVector(1.2f, 1.6f, -14.f), FVector(1.f, 0.8f, 4.f), ColorOliveDark),  // 拉环右臂
		Box(FVector(1.2f, 0.f, -16.f), FVector(1.2f, 4.f, 1.f), ColorOliveDark),   // 拉环横杆
	};
	return Specs;
}

// 弹鼓（Epic 暗钢+锈铁轴盖）：侧向大圆盘 + 颈部
const TArray<FModPieceSpec>& SpecsDrumMag()
{
	static const TArray<FModPieceSpec> Specs = {
		Box(FVector(0.f, 0.f, -2.5f), FVector(5.f, 3.4f, 5.f), ColorDarkSteel),    // 颈部
		DiscY(FVector(0.f, 0.f, -11.f), 17.f, 7.f, ColorDarkSteel),                // 鼓体
		DiscY(FVector(0.f, 3.8f, -11.f), 6.f, 1.2f, ColorRustIron),                // 轴盖
	};
	return Specs;
}

// 垂直握把（Uncommon 橄榄）：护木下小柱
const TArray<FModPieceSpec>& SpecsVerticalGrip()
{
	static const TArray<FModPieceSpec> Specs = {
		Box(FVector(0.f, 0.f, -0.8f), FVector(5.f, 3.4f, 2.f), ColorOliveDark),    // 导轨脚
		PostZ(FVector(0.f, 0.f, -6.f), 3.6f, 11.f, ColorOlive),                    // 握把柱
		PostZ(FVector(0.f, 0.f, -11.8f), 4.2f, 1.6f, ColorDarkSteel),              // 底盖
	};
	return Specs;
}

// 激光指示器（Rare 暗钢）：侧置小盒 + 亮红镜头点（光束独立
// 单网格，见 StartLaserBeam，不占规格表件数）
const TArray<FModPieceSpec>& SpecsLaserSight()
{
	static const TArray<FModPieceSpec> Specs = {
		Box(FVector(0.f, 1.6f, -1.f), FVector(4.f, 1.6f, 2.f), ColorDarkSteel),    // 侧挂座
		Box(FVector(0.f, 3.4f, -1.f), FVector(7.f, 2.6f, 3.4f), ColorDarkSteel),    // 盒体
		TubeX(FVector(3.8f, 3.4f, -1.f), 1.6f, 0.8f, ColorLaserLens),              // 镜头点
	};
	return Specs;
}

// 防滑缠带（Common 土褐布）：后握把三道缠带（自握把锚点向后
// 偏移 -29cm 落到后握把；弓/近战同锚点猜测，待校准）
const TArray<FModPieceSpec>& SpecsGripWrap()
{
	static const TArray<FModPieceSpec> Specs = {
		Box(FVector(-29.f, 0.f, -2.f), FVector(6.5f, 4.6f, 3.f), ColorClothWrap,
			FRotator(-18.f, 0.f, 0.f)),
		Box(FVector(-30.2f, 0.f, -5.6f), FVector(6.5f, 4.6f, 3.f), ColorOliveDark,
			FRotator(-18.f, 0.f, 0.f)),
		Box(FVector(-31.4f, 0.f, -9.2f), FVector(6.5f, 4.6f, 3.f), ColorClothWrap,
			FRotator(-18.f, 0.f, 0.f)),
	};
	return Specs;
}

// ---- 槽位默认件（未知 Id 回退，锈铁基础形，不崩不留洞）----
const TArray<FModPieceSpec>& SpecsSlotDefault(ELDWeaponModSlot Slot)
{
	static const TArray<FModPieceSpec> OpticDefault = {
		Box(FVector(0.f, 0.f, 4.f), FVector(6.f, 4.f, 5.f), ColorRustIron),
	};
	static const TArray<FModPieceSpec> MuzzleDefault = {
		TubeX(FVector(4.f, 0.f, 0.f), 5.f, 8.f, ColorRustIron),
	};
	static const TArray<FModPieceSpec> MagazineDefault = {
		Box(FVector(0.f, 0.f, -7.f), FVector(5.5f, 3.2f, 14.f), ColorRustIron),
	};
	static const TArray<FModPieceSpec> GripDefault = {
		PostZ(FVector(0.f, 0.f, -5.f), 3.6f, 10.f, ColorRustIron),
	};
	switch (Slot)
	{
	case ELDWeaponModSlot::Optic:    return OpticDefault;
	case ELDWeaponModSlot::Muzzle:   return MuzzleDefault;
	case ELDWeaponModSlot::Magazine: return MagazineDefault;
	default:                         return GripDefault;
	}
}

// ItemId -> 规格表；查不到（蓝图覆盖新增件/坏数据）回退槽位默认件。
const TArray<FModPieceSpec>& SpecsForMod(ELDWeaponModSlot Slot, FName ItemId)
{
	if (ItemId == TEXT("RedDotSight"))  return SpecsRedDotSight();
	if (ItemId == TEXT("Scope4x"))      return SpecsScope4x();
	if (ItemId == TEXT("Suppressor"))   return SpecsSuppressor();
	if (ItemId == TEXT("Compensator"))  return SpecsCompensator();
	if (ItemId == TEXT("ExtendedMag"))  return SpecsExtendedMag();
	if (ItemId == TEXT("QuickMag"))     return SpecsQuickMag();
	if (ItemId == TEXT("DrumMag"))      return SpecsDrumMag();
	if (ItemId == TEXT("VerticalGrip")) return SpecsVerticalGrip();
	if (ItemId == TEXT("LaserSight"))   return SpecsLaserSight();
	if (ItemId == TEXT("GripWrap"))     return SpecsGripWrap();
	return SpecsSlotDefault(Slot);
}
} // namespace

ULDWeaponModVisualsComponent::ULDWeaponModVisualsComponent()
{
	PrimaryComponentTick.bCanEverTick = false; // 事件驱动重刷，无 Tick
}

FVector ULDWeaponModVisualsComponent::AnchorForSlot(ELDWeaponModSlot Slot) const
{
	switch (Slot)
	{
	case ELDWeaponModSlot::Optic:    return OpticAnchor;
	case ELDWeaponModSlot::Muzzle:   return MuzzleAnchor;
	case ELDWeaponModSlot::Magazine: return MagazineAnchor;
	default:                         return GripAnchor;
	}
}

UStaticMeshComponent* ULDWeaponModVisualsComponent::EnsurePiece(int32 Index)
{
	while (Pieces.Num() <= Index)
	{
		Pieces.Add(nullptr);
		PieceMaterials.Add(nullptr);
	}
	if (Pieces[Index]) return Pieces[Index];

	AActor* OwnerActor = GetOwner();
	USceneComponent* Root = OwnerActor ? OwnerActor->GetRootComponent() : nullptr;
	if (!OwnerActor || !Root) return nullptr;

	// 运行时建件（武器蓝图不用预挂）：挂拥有者根组件（武器 Mesh），
	// 相对变换由 RefreshVisuals 按规格表写。无碰撞/无阴影/不吃
	// 贴花，均衡档不涨负载（同护甲板片口径）。
	UStaticMeshComponent* Piece = NewObject<UStaticMeshComponent>(
		OwnerActor, MakeUniqueObjectName(OwnerActor,
			UStaticMeshComponent::StaticClass(), TEXT("WeaponModVisual")));
	Piece->SetMobility(EComponentMobility::Movable);
	Piece->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	Piece->SetGenerateOverlapEvents(false);
	Piece->SetCastShadow(false);
	Piece->bReceivesDecals = false;
	Piece->SetVisibility(false);
	Piece->RegisterComponent();
	Piece->AttachToComponent(Root, FAttachmentTransformRules::KeepRelativeTransform);
	Pieces[Index] = Piece;
	return Piece;
}

void ULDWeaponModVisualsComponent::RefreshVisuals(const FLDWeaponModLoadout& Loadout)
{
	// 无配件且池未建：零额外负载直接返回（从未改装的武器恒走此路）。
	// 已建池则走完整重刷把旧件全隐藏。
	if (!bVisualsEnabled || (Loadout.IsEmpty() && Pieces.Num() == 0))
	{
		HideAllVisuals();
		return;
	}

	// 网格/母材质懒加载一次（引擎内置基础形 + BasicShapeMaterial，
	// 与护甲板片/掉落物同口径；加载失败静默，挂件无网格不崩）。
	if (!BaseMaterial)
	{
		BaseMaterial = LoadObject<UMaterialInterface>(
			nullptr, TEXT("/Engine/BasicShapes/BasicShapeMaterial.BasicShapeMaterial"));
	}
	if (!CubeMesh)
	{
		CubeMesh = LoadObject<UStaticMesh>(
			nullptr, TEXT("/Engine/BasicShapes/Cube.Cube"));
	}
	if (!CylinderMesh)
	{
		CylinderMesh = LoadObject<UStaticMesh>(
			nullptr, TEXT("/Engine/BasicShapes/Cylinder.Cylinder"));
	}

	int32 PieceIndex = 0;
	const ELDWeaponModSlot Slots[4] = {
		ELDWeaponModSlot::Optic, ELDWeaponModSlot::Muzzle,
		ELDWeaponModSlot::Magazine, ELDWeaponModSlot::Grip,
	};
	for (const ELDWeaponModSlot Slot : Slots)
	{
		const FName ItemId = Loadout.GetMod(Slot);
		if (ItemId.IsNone()) continue; // 空槽不占件，旧件在下方统一隐藏
		const FVector Anchor = AnchorForSlot(Slot);
		for (const FModPieceSpec& Spec : SpecsForMod(Slot, ItemId))
		{
			UStaticMeshComponent* Piece = EnsurePiece(PieceIndex);
			if (!Piece) continue; // 无根组件等异常：跳过该件不崩
			UStaticMesh* ShapeMesh = Spec.Shape == ModShapeCylinder
				? CylinderMesh.Get() : CubeMesh.Get();
			if (ShapeMesh && Piece->GetStaticMesh() != ShapeMesh)
			{
				Piece->SetStaticMesh(ShapeMesh);
			}
			// 动态材质实例每件一个、建好复用（只改颜色参数）。
			if (!PieceMaterials[PieceIndex])
			{
				PieceMaterials[PieceIndex] = Piece->CreateDynamicMaterialInstance(
					0, BaseMaterial.Get());
			}
			if (PieceMaterials[PieceIndex])
			{
				// BasicShapeMaterial 颜色参数名 Color；BaseColor 一并
				// 写，母材质换成带 BaseColor 的也生效（同护甲口径）。
				PieceMaterials[PieceIndex]->SetVectorParameterValue(
					TEXT("Color"), Spec.Color);
				PieceMaterials[PieceIndex]->SetVectorParameterValue(
					TEXT("BaseColor"), Spec.Color);
			}
			Piece->SetRelativeLocation(Anchor + Spec.Offset);
			Piece->SetRelativeRotation(Spec.Rotation);
			Piece->SetRelativeScale3D(Spec.SizeCm / 100.f);
			Piece->SetVisibility(true);
			++PieceIndex;
		}
	}
	// 池中多余旧件（卸下/换小件后）全部隐藏，零绘制。
	for (int32 i = PieceIndex; i < Pieces.Num(); ++i)
	{
		if (Pieces[i]) Pieces[i]->SetVisibility(false);
	}
	// 激光束与握把槽方案同步：装 LaserSight 才显（其余握把件/
	// 空槽/未知 Id 回退默认件均不发光束），卸下即停表隐藏。
	if (Loadout.GetMod(ELDWeaponModSlot::Grip) == TEXT("LaserSight"))
	{
		StartLaserBeam();
	}
	else
	{
		StopLaserBeam();
	}
}

void ULDWeaponModVisualsComponent::HideAllVisuals()
{
	for (const TObjectPtr<UStaticMeshComponent>& Piece : Pieces)
	{
		if (Piece) Piece->SetVisibility(false);
	}
	StopLaserBeam();
}

int32 ULDWeaponModVisualsComponent::GetVisiblePieceCount() const
{
	int32 Count = 0;
	for (const TObjectPtr<UStaticMeshComponent>& Piece : Pieces)
	{
		if (Piece && Piece->IsVisible()) ++Count;
	}
	if (LaserBeam && LaserBeam->IsVisible()) ++Count;
	return Count;
}

// ============================================================================
// 激光束：单圆柱网格 + 低频定时器射线截断（非 Tick）。方向沿武器
// 根组件本地 +X（与挂件锚点同坐标系，光束跟枪身不跟相机；武器
// 朝向与瞄准方向是否一致待真机验）。未编译验证（本机无 UE5）。
// ============================================================================

UStaticMeshComponent* ULDWeaponModVisualsComponent::EnsureLaserBeam()
{
	if (LaserBeam) return LaserBeam;

	AActor* OwnerActor = GetOwner();
	USceneComponent* Root = OwnerActor ? OwnerActor->GetRootComponent() : nullptr;
	if (!OwnerActor || !Root) return nullptr;

	// 与挂件同口径：无碰撞（不挡开火射线/不被射线命中）、无阴影、
	// 不吃贴花、不作遮挡体，均衡档只多一根细圆柱的绘制。
	LaserBeam = NewObject<UStaticMeshComponent>(
		OwnerActor, MakeUniqueObjectName(OwnerActor,
			UStaticMeshComponent::StaticClass(), TEXT("WeaponLaserBeam")));
	LaserBeam->SetMobility(EComponentMobility::Movable);
	LaserBeam->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	LaserBeam->SetGenerateOverlapEvents(false);
	LaserBeam->SetCastShadow(false);
	LaserBeam->bReceivesDecals = false;
	LaserBeam->bUseAsOccluder = false;
	LaserBeam->SetVisibility(false);
	LaserBeam->RegisterComponent();
	LaserBeam->AttachToComponent(Root, FAttachmentTransformRules::KeepRelativeTransform);
	if (CylinderMesh && LaserBeam->GetStaticMesh() != CylinderMesh.Get())
	{
		LaserBeam->SetStaticMesh(CylinderMesh.Get());
	}
	// 动态材质建一次复用：现有染色口径写 Color/BaseColor，
	// EmissiveColor 一并写给未来自发光母材质（当前
	// BasicShapeMaterial 无此参数时为空操作，不假装已自发光）。
	if (!LaserBeamMaterial)
	{
		LaserBeamMaterial = LaserBeam->CreateDynamicMaterialInstance(
			0, BaseMaterial.Get());
	}
	if (LaserBeamMaterial)
	{
		LaserBeamMaterial->SetVectorParameterValue(TEXT("Color"), ColorLaserBeam);
		LaserBeamMaterial->SetVectorParameterValue(TEXT("BaseColor"), ColorLaserBeam);
		LaserBeamMaterial->SetVectorParameterValue(TEXT("EmissiveColor"), ColorLaserBeam);
	}
	return LaserBeam;
}

void ULDWeaponModVisualsComponent::StartLaserBeam()
{
	if (!bLaserBeamEnabled || !EnsureLaserBeam())
	{
		StopLaserBeam();
		return;
	}
	bLaserBeamActive = true;
	LaserBeamUpdateCounter = 0;
	LastLaserHitDistanceCm = ComputeLaserBeamMaxLengthCm();
	UpdateLaserBeam(); // 装上/切枪回来立即有正确长度，不等首个周期
	// 低频定时器只在装激光期间跑；非游戏世界（编辑器预览等）
	// 不启表，光束静态显全长。每次 Refresh 重启表以拾取间隔改动。
	if (UWorld* World = GetWorld(); World && World->IsGameWorld())
	{
		World->GetTimerManager().SetTimer(LaserBeamTimer, this,
			&ULDWeaponModVisualsComponent::UpdateLaserBeam,
			FMath::Max(LaserBeamUpdateIntervalSeconds, 0.05f), /*bLoop=*/true);
	}
}

void ULDWeaponModVisualsComponent::StopLaserBeam()
{
	bLaserBeamActive = false;
	if (LaserBeam) LaserBeam->SetVisibility(false);
	if (UWorld* World = GetWorld())
	{
		World->GetTimerManager().ClearTimer(LaserBeamTimer);
	}
}

float ULDWeaponModVisualsComponent::ComputeLaserBeamMaxLengthCm() const
{
	const float CapCm = FMath::Max(LaserBeamMaxLengthCm, 100.f);
	// 拥有者是武器时取有效射程（配件修正后，与开火射线同口径）；
	// 蓝图预览等非武器拥有者/无 Data 时退回上限本身。
	if (const ALDWeaponBase* Weapon = Cast<ALDWeaponBase>(GetOwner()))
	{
		if (Weapon->Data && Weapon->Data->Range > 0.f)
		{
			const float EffectiveRangeCm = ULDWeaponModComponent::ApplyToRange(
				Weapon->Data->Range, Weapon->GetCachedMods());
			return FMath::Clamp(EffectiveRangeCm, 100.f, CapCm);
		}
	}
	return CapCm;
}

void ULDWeaponModVisualsComponent::UpdateLaserBeam()
{
	if (!bLaserBeamActive || !LaserBeam) return;
	AActor* OwnerActor = GetOwner();
	USceneComponent* Root = OwnerActor ? OwnerActor->GetRootComponent() : nullptr;
	if (!OwnerActor || !Root)
	{
		LaserBeam->SetVisibility(false);
		return;
	}
	// 切武器后旧武器 Actor 隐藏：光束同步隐藏且不做射线（零
	// 负载）；切回经 RefreshVisuals 重启，或 Actor 取消隐藏后
	// 下个周期自动恢复。
	if (OwnerActor->IsHidden())
	{
		LaserBeam->SetVisibility(false);
		return;
	}
	const FLaserBeamQuality Quality = LaserBeamQualityNow();
	if (!Quality.bShow)
	{
		LaserBeam->SetVisibility(false); // 热降级 2 级起静默关闭
		return;
	}

	const float MaxLengthCm = ComputeLaserBeamMaxLengthCm();
	++LaserBeamUpdateCounter;
	const bool bTraceDue = LaserBeamUpdateCounter == 1
		|| ((LaserBeamUpdateCounter - 1) % Quality.TraceEveryNUpdates) == 0;
	UWorld* World = GetWorld();
	if (bTraceDue && World && World->IsGameWorld())
	{
		// 命中截断：与 LDRangedWeapon::FireOnePellet 同双通道
		// （Pawn 判人、Visibility 判墙，取近者），忽略武器本体
		// 与持有者，防光束打在自己身上截断。起点为镜头前端面
		// 世界位置，方向为根组件 +X 世界方向。
		const FVector Start = Root->GetComponentTransform().TransformPosition(
			GripAnchor + LaserBeamOriginOffset);
		const FVector Direction = Root->GetForwardVector().GetSafeNormal();
		if (Direction.IsNearlyZero())
		{
			LaserBeam->SetVisibility(false);
			return;
		}
		const FVector End = Start + Direction * MaxLengthCm;
		FCollisionQueryParams Params;
		Params.AddIgnoredActor(OwnerActor);
		if (OwnerActor->GetOwner()) Params.AddIgnoredActor(OwnerActor->GetOwner());
		FHitResult PawnHit, WorldHit;
		const bool bHitPawn = World->LineTraceSingleByChannel(
			PawnHit, Start, End, ECC_Pawn, Params);
		const bool bHitWorld = World->LineTraceSingleByChannel(
			WorldHit, Start, End, ECC_Visibility, Params);
		float HitDistanceCm = MaxLengthCm;
		if (bHitPawn) HitDistanceCm = FMath::Min(HitDistanceCm, PawnHit.Distance);
		if (bHitWorld) HitDistanceCm = FMath::Min(HitDistanceCm, WorldHit.Distance);
		LastLaserHitDistanceCm = HitDistanceCm;
	}
	else if (!World || !World->IsGameWorld())
	{
		LastLaserHitDistanceCm = MaxLengthCm; // 预览静态全长
	}
	// 降频跳帧回调走到这里：复用上次截断距离，只重算档位缩放。
	const float LengthCm = FMath::Clamp(
		FMath::Min(LastLaserHitDistanceCm, MaxLengthCm * Quality.LengthScale),
		10.f, MaxLengthCm);
	ApplyLaserBeamLength(LengthCm, Quality.DiameterScale);
}

void ULDWeaponModVisualsComponent::ApplyLaserBeamLength(
	float WorldLengthCm, float DiameterScale)
{
	if (!LaserBeam) return;
	// 根组件缩放非 1 时换算本地长度，使世界长度=截断距离
	// （直径同除以该缩放，均匀缩放假设；非均匀缩放待校准）。
	float RootScale = 1.f;
	if (const AActor* OwnerActor = GetOwner())
	{
		if (const USceneComponent* Root = OwnerActor->GetRootComponent())
		{
			RootScale = FMath::Max(FMath::Abs(Root->GetComponentScale().X), 0.01f);
		}
	}
	const float LocalLengthCm = WorldLengthCm / RootScale;
	const float LocalDiameterCm = FMath::Max(
		LaserBeamDiameterCm * DiameterScale, 0.05f) / RootScale;
	// 圆柱轴 +Z，Pitch 90 转轴朝 X（同 TubeX 规格）；中心落在
	// 起点 + 半长处。缩放口径同挂件：SizeCm/100。
	LaserBeam->SetRelativeLocation(GripAnchor + LaserBeamOriginOffset
		+ FVector(LocalLengthCm * 0.5f, 0.f, 0.f));
	LaserBeam->SetRelativeRotation(FRotator(90.f, 0.f, 0.f));
	LaserBeam->SetRelativeScale3D(
		FVector(LocalDiameterCm, LocalDiameterCm, LocalLengthCm) / 100.f);
	LaserBeam->SetVisibility(true);
}

void ULDWeaponModVisualsComponent::EndPlay(
	const EEndPlayReason::Type EndPlayReason)
{
	StopLaserBeam(); // 停表+隐藏；网格随武器 Actor 销毁不残留
	Super::EndPlay(EndPlayReason);
}

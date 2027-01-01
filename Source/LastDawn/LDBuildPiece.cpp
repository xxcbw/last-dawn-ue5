#include "LDBuildPiece.h"
#include "LDPlayerCharacter.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/StaticMesh.h"
#include "Engine/World.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "Materials/MaterialInterface.h"

ALDBuildPiece::ALDBuildPiece()
{
	USceneComponent* Root = CreateDefaultSubobject<USceneComponent>(TEXT("Root"));
	RootComponent = Root;
	Mesh = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("Mesh"));
	Mesh->SetupAttachment(Root);
	Health = MaxHealth;
}

bool ALDBuildPiece::HasMesh() const
{
	return Mesh && Mesh->GetStaticMesh() != nullptr;
}

void ALDBuildPiece::ApplyBoxPlaceholder(const FVector& SizeCm)
{
	if (!Mesh)
	{
		return;
	}
	ClearPreviewParts(); // 单网格占位与多件实形互斥，防残留
	Mesh->SetVisibility(true);
	// 引擎内置 Cube（100cm 边长）：无美术资产时的占位，正式模型到位后
	// 蓝图子类指定网格即不再走这里。加载失败静默（构件仍记数据不崩）。
	if (UStaticMesh* Cube = LoadObject<UStaticMesh>(
		nullptr, TEXT("/Engine/BasicShapes/Cube.Cube")))
	{
		Mesh->SetStaticMesh(Cube);
	}
	const FVector SafeSize = SizeCm.ComponentMax(FVector(10.f));
	Mesh->SetRelativeLocation(FVector(0.f, 0.f, SafeSize.Z * 0.5f));
	Mesh->SetRelativeRotation(FRotator::ZeroRotator);
	Mesh->SetRelativeScale3D(SafeSize / 100.f);
}

void ALDBuildPiece::SetPreviewAppearance(UMaterialInterface* Material)
{
	SetActorTickEnabled(false);
	SetActorEnableCollision(false);
	if (Mesh)
	{
		Mesh->SetCollisionEnabled(ECollisionEnabled::NoCollision);
		Mesh->SetCastShadow(false); // 预览不进阴影图，默认均衡档零额外开销
		if (Material)
		{
			Mesh->SetMaterial(0, Material);
		}
	}
	// 多件实形同口径：池内件与单网格共用同一 ghost 动态材质，
	// 合法绿/非法红改材质参数即全件同步，不逐件刷色
	for (const TObjectPtr<UStaticMeshComponent>& Part : PreviewParts)
	{
		if (Part)
		{
			Part->SetCollisionEnabled(ECollisionEnabled::NoCollision);
			Part->SetCastShadow(false);
			if (Material)
			{
				Part->SetMaterial(0, Material);
			}
		}
	}
}

bool ALDBuildPiece::SetPreviewParts(
	const TArray<FLDPreviewPartLayout>& Layouts,
	UMaterialInterface* Material)
{
	if (Layouts.IsEmpty() || !RootComponent)
	{
		return false;
	}
	// 引擎内置 Cube（100cm 边长，与本体占位拼装同口径）；只在
	// 换构件时走这里，LoadObject 走引擎缓存不在 10Hz 路径上
	UStaticMesh* Cube = LoadObject<UStaticMesh>(
		nullptr, TEXT("/Engine/BasicShapes/Cube.Cube"));
	if (!Cube)
	{
		return false; // 调用方回退占位盒，预览不隐形
	}
	// 池扩容到布局件数（只增不减）：新建件挂 Root、Movable
	// 随 ghost Actor 移动；无碰撞/无阴影/无重叠事件，纯视觉
	while (PreviewParts.Num() < Layouts.Num())
	{
		UStaticMeshComponent* Part = NewObject<UStaticMeshComponent>(
			this, *FString::Printf(TEXT("PreviewPart_%d"),
				PreviewParts.Num()));
		Part->SetupAttachment(RootComponent);
		Part->SetMobility(EComponentMobility::Movable);
		Part->SetCollisionEnabled(ECollisionEnabled::NoCollision);
		Part->SetGenerateOverlapEvents(false);
		Part->SetCastShadow(false); // 默认均衡档阴影预算留给建筑/角色
		Part->RegisterComponent();
		PreviewParts.Add(Part);
	}
	for (int32 Index = 0; Index < PreviewParts.Num(); ++Index)
	{
		UStaticMeshComponent* Part = PreviewParts[Index].Get();
		if (!Part)
		{
			continue;
		}
		if (Index >= Layouts.Num())
		{
			Part->SetVisibility(false); // 池比本次布局大：多余件隐藏
			continue;
		}
		const FLDPreviewPartLayout& Layout = Layouts[Index];
		Part->SetStaticMesh(Cube);
		Part->SetRelativeLocation(Layout.Location);
		Part->SetRelativeRotation(Layout.Rotation);
		Part->SetRelativeScale3D(Layout.Scale);
		if (Material)
		{
			Part->SetMaterial(0, Material);
		}
		Part->SetVisibility(true);
	}
	bPreviewPartsActive = true;
	if (Mesh)
	{
		Mesh->SetVisibility(false); // 实形期间单网格占位不叠显
	}
	SetPreviewAppearance(Material); // 统一关碰撞/阴影/Tick 口径
	return true;
}

void ALDBuildPiece::ClearPreviewParts()
{
	if (!bPreviewPartsActive)
	{
		return;
	}
	bPreviewPartsActive = false;
	for (const TObjectPtr<UStaticMeshComponent>& Part : PreviewParts)
	{
		if (Part)
		{
			Part->SetVisibility(false); // 只隐藏不销毁，池待下次复用
		}
	}
	if (Mesh)
	{
		Mesh->SetVisibility(true); // 恢复单网格原行为
	}
}

void ALDBuildPiece::ApplyUpgradeTierVisual(int32 Tier, float HealthFrac)
{
	UpgradeTier = FMath::Clamp(Tier, 0, 2);
	if (!Mesh)
	{
		return;
	}
	if (UpgradeTier <= 0)
	{
		// 回木质：恢复原材质（只在曾被本函数换过时动槽 0，
		// 避免覆盖蓝图/占位盒在生成后设置的材质）
		if (bTierMaterialApplied)
		{
			Mesh->SetMaterial(0, OriginalMaterial0.Get());
			bTierMaterialApplied = false;
		}
		return;
	}
	if (!TierMaterial)
	{
		UMaterialInterface* Parent = Mesh->GetMaterial(0);
		if (!Parent)
		{
			// 网格无材质（占位盒未套/蓝图未指定）：引擎基础材质
			// 兜底，Color 参数可染，与 ghost 回退同口径
			Parent = LoadObject<UMaterialInterface>(
				nullptr, TEXT("/Engine/BasicShapes/BasicShapeMaterial.BasicShapeMaterial"));
		}
		if (!Parent)
		{
			return; // 材质全载不到：保留原外观不崩，档位数值照常生效
		}
		OriginalMaterial0 = Parent;
		TierMaterial = UMaterialInstanceDynamic::Create(Parent, this);
		if (!TierMaterial)
		{
			return;
		}
	}
	// 低饱和末世色板（线性值）：石质灰混凝土、加固深灰蓝带金属
	// 感；受损（比例<0.5）按缺口混锈红暗色，破损一眼可辨。
	FLinearColor Base = UpgradeTier == 1
		? FLinearColor(0.40f, 0.39f, 0.36f, 1.f)
		: FLinearColor(0.16f, 0.19f, 0.23f, 1.f);
	const float DamageMix = FMath::Clamp((0.5f - HealthFrac) * 2.f, 0.f, 1.f);
	if (DamageMix > 0.f)
	{
		const FLinearColor Rust(0.30f, 0.13f, 0.08f, 1.f);
		Base = FLinearColor::LerpUsingHSV(Base, Rust, DamageMix * 0.65f);
	}
	// 三组参数名同写：废土母材质认 BaseColor/Tint、引擎
	// BasicShapeMaterial 认 Color；父材质没有的参数名写了也
	// 无副作用（动态材质只存覆盖值）。
	TierMaterial->SetVectorParameterValue(TEXT("BaseColor"), Base);
	TierMaterial->SetVectorParameterValue(TEXT("Tint"), Base);
	TierMaterial->SetVectorParameterValue(TEXT("Color"), Base);
	TierMaterial->SetScalarParameterValue(TEXT("Roughness"),
		UpgradeTier == 1 ? 0.92f : 0.62f);
	TierMaterial->SetScalarParameterValue(TEXT("Metallic"),
		UpgradeTier == 1 ? 0.f : 0.55f);
	if (!bTierMaterialApplied)
	{
		Mesh->SetMaterial(0, TierMaterial);
		bTierMaterialApplied = true;
	}
}

FVector ALDBuildPiece::SnapToGrid(const FVector& Location, float GridSize)
{
	return FVector(
		FMath::RoundToFloat(Location.X / GridSize) * GridSize,
		FMath::RoundToFloat(Location.Y / GridSize) * GridSize,
		Location.Z);
}

bool ALDBuildPiece::TryPlace(TSubclassOf<ALDBuildPiece> PieceClass, ALDPlayerCharacter* Player, const FVector& Location, const FRotator& Rotation)
{
	if (!PieceClass || !Player) return false;
	const ALDBuildPiece* Default = PieceClass->GetDefaultObject<ALDBuildPiece>();
	if (!Player->SpendResource(Default->CostResource, Default->CostAmount)) return false;
	FActorSpawnParameters Params;
	Params.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AdjustIfPossibleButDontSpawnIfColliding;
	ALDBuildPiece* Placed = Player->GetWorld()->SpawnActor<ALDBuildPiece>(PieceClass, SnapToGrid(Location), Rotation, Params);
	if (Placed && !Placed->HasMesh())
	{
		// 旧单资源路径不知道构件类型，给一格见方的占位盒避免隐形构件；
		// 正式建造走 ULDBuildingComponent（按 SnapType 给尺寸）。
		Placed->ApplyBoxPlaceholder(FVector(300.f, 300.f, 300.f));
	}
	return Placed != nullptr;
}

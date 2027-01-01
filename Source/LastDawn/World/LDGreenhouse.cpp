#include "World/LDGreenhouse.h"
#include "Components/BoxComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/StaticMesh.h"
#include "Engine/World.h"
#include "GameFramework/Pawn.h"
#include "Kismet/GameplayStatics.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "Systems/LDColdSnapComponent.h"
#include "Systems/LDSaveSubsystem.h"
#include "Systems/LDSeasonComponent.h"
#include "TimerManager.h"
#include "World/LDCropPlot.h"

DEFINE_LOG_CATEGORY_STATIC(LogLDGreenhouse, Log, All);

namespace
{
// 占位拼装色（灰黄低饱和末世色，绝不白膜；FColor 为 sRGB，
// 构造 FLinearColor 时转线性，与发酵桶占位色同口径）。正式
// 地梁网格不染色，拼装件是常驻件恒染色。
FLinearColor SlabColor() { return FLinearColor(FColor(88, 74, 58)); }        // 地梁深褐
FLinearColor PostColor() { return FLinearColor(FColor(104, 86, 62)); }       // 立柱旧木
FLinearColor RoofClosedColor() { return FLinearColor(FColor(138, 148, 122)); } // 关棚灰绿棚膜
FLinearColor RoofOpenColor() { return FLinearColor(FColor(156, 158, 118)); }   // 开棚黄灰绿
FLinearColor RoofBrokenColor() { return FLinearColor(FColor(128, 92, 70)); }   // 破损锈褐
FLinearColor VentColor() { return FLinearColor(FColor(112, 118, 96)); }      // 通风口盖板
FLinearColor ControlPostColor() { return FLinearColor(FColor(150, 98, 58)); } // 控制柱锈橙标交互点
} // namespace

ALDGreenhouse::ALDGreenhouse()
{
	PrimaryActorTick.bCanEverTick = false; // 手机架构：低频定时器，不开 Tick

	// 旧单资源放置路径（ALDBuildPiece::TryPlace）的造价兜底；
	// 正式造价在建造构件表 Greenhouse 行（木板+废铁+纤维）
	CostResource = TEXT("Plank");
	CostAmount = 12;
	MaxHealth = 260.f;
	Health = MaxHealth;

	// 地梁走继承的 Mesh 组件（建造 ghost 预览/占位盒口径与之
	// 对齐）；棚体全无碰撞，玩家可走进棚内照料作物、交互射线
	// 只认控制柱 HitBox（见类注释）。阴影关：默认均衡档阴影
	// 预算留给建筑/角色，棚顶大面积投影不值得。
	if (Mesh)
	{
		Mesh->SetCollisionEnabled(ECollisionEnabled::NoCollision);
		Mesh->SetCastShadow(false);
	}

	auto MakeAssemblyMesh = [this](const TCHAR* Name) -> UStaticMeshComponent*
	{
		UStaticMeshComponent* Comp =
			CreateDefaultSubobject<UStaticMeshComponent>(Name);
		Comp->SetupAttachment(RootComponent);
		Comp->SetCollisionEnabled(ECollisionEnabled::NoCollision);
		Comp->SetCastShadow(false);
		Comp->SetMobility(EComponentMobility::Movable); // 通风口盖板转角需 Movable
		return Comp;
	};
	// 四角立柱（组件名唯一，位置在 EnsureAssemblyVisuals 落地）
	for (int32 i = 0; i < 4; ++i)
	{
		PostMeshes.Add(MakeAssemblyMesh(
			*FString::Printf(TEXT("PostMesh%d"), i)));
		PostTintMaterials.Add(nullptr);
	}
	RoofLeftMesh = MakeAssemblyMesh(TEXT("RoofLeftMesh"));
	RoofRightMesh = MakeAssemblyMesh(TEXT("RoofRightMesh"));
	VentFlapMesh = MakeAssemblyMesh(TEXT("VentFlapMesh"));
	ControlPostMesh = MakeAssemblyMesh(TEXT("ControlPostMesh"));

	HitBox = CreateDefaultSubobject<UBoxComponent>(TEXT("HitBox"));
	HitBox->SetupAttachment(RootComponent);
	// 交互盒只罩棚外控制柱（+X 侧棚缘外 40cm）：瞄准棚内
	// 地块的射线不被棚顶截胡；只挡 Visibility 供交互射线
	// 命中，不挡 Pawn/感染者/战斗射线（温室不是掩体）
	HitBox->InitBoxExtent(FVector(45.f, 45.f, 80.f));
	HitBox->SetRelativeLocation(FVector(400.f, 0.f, 80.f));
	HitBox->SetCollisionEnabled(ECollisionEnabled::QueryOnly);
	HitBox->SetCollisionObjectType(ECC_WorldStatic);
	HitBox->SetCollisionResponseToAllChannels(ECR_Ignore);
	HitBox->SetCollisionResponseToChannel(ECC_Visibility, ECR_Block);
}

void ALDGreenhouse::BeginPlay()
{
	Super::BeginPlay();
	if (GreenhouseId.IsNone())
	{
		// 自建件/手工摆放没填 Id：按落点坐标派生（10cm 粒度，
		// 同发酵桶口径，同落点叠放才会撞，见存档结构注释）
		const FVector Loc = GetActorLocation();
		GreenhouseId = FName(*FString::Printf(TEXT("Greenhouse_Built_%d_%d"),
			FMath::RoundToInt(Loc.X / 10.f), FMath::RoundToInt(Loc.Y / 10.f)));
	}
	// 新温室通风口关闭起步（读档后以存档为准 ImportState 覆盖）
	bVentOpen = false;
	bLastShelterEffective = !IsBroken();
	ResolveBodyVisual();
	EnsureAssemblyVisuals();
	// 立即扫覆盖地块登记庇护（地块 Actor 关卡预置已存在，
	// 与其 BeginPlay 先后无关）；一块没覆盖则 RefreshTimer
	// 停表零轮询，靠交互/修理主动复查（见类注释）
	RefreshShelterNow();
}

void ALDGreenhouse::EndPlay(const EEndPlayReason::Type EndPlayReason)
{
	GetWorldTimerManager().ClearTimer(ShelterTimer);
	// 注销全部庇护登记：拆除/坍塌后棚内作物立即按露天结算，
	// 不等弱引用失效兜底（地块侧弱引用失效也会自动露天）
	for (const TWeakObjectPtr<ALDCropPlot>& WeakPlot : TrackedPlots)
	{
		if (ALDCropPlot* Plot = WeakPlot.Get())
		{
			Plot->ClearGreenhouseShelter(this);
		}
	}
	TrackedPlots.Reset();
	Super::EndPlay(EndPlayReason);
}

bool ALDGreenhouse::Interact(AActor* Interactor)
{
	AActor* Who = Interactor;
	if (!Who)
	{
		Who = UGameplayStatics::GetPlayerPawn(this, 0);
	}
	if (!Who)
	{
		LastInteractFeedback = FText::GetEmpty();
		return false;
	}
	// 距离按控制柱与棚体中心取近者：玩家站在棚内照料作物时
	// 离中心近、站在控制柱旁时离柱近，两处都能操作通风口
	const FVector WhoLoc = Who->GetActorLocation();
	const float Dist = FMath::Min(
		FVector::Dist2D(WhoLoc, GetActorLocation()),
		HitBox ? FVector::Dist2D(WhoLoc, HitBox->GetComponentLocation())
			: TNumericLimits<float>::Max());
	if (Dist > InteractRange)
	{
		LastInteractFeedback = FText::FromString(TEXT("离温室太远，走近控制柱再操作"));
		return false;
	}
	RefreshClimateCache(); // 提示/反馈文案带当前气候口径
	if (IsBroken())
	{
		if (OnRepairRequested.IsBound())
		{
			// 修理结果由建造组件 Toast（成功/材料不足），本处
			// 反馈留空防主角分支双 Toast（见头文件委托注释）
			LastInteractFeedback = FText::GetEmpty();
			OnRepairRequested.Broadcast(this, Who);
			return true;
		}
		LastInteractFeedback = FText::FromString(
			TEXT("温室棚膜破损、保温失效，先修理温室"));
		RefreshVisual();
		return false;
	}
	// 完好：切换通风口并立即把新庇护参数推给覆盖地块
	bVentOpen = !bVentOpen;
	RefreshShelterNow();
	// 通风口状态进存档 v34，标脏合并自动存（同发酵桶投料口径）
	ULDSaveSubsystem::MarkDirty(this);
	LastInteractFeedback = bVentOpen
		? FText::Format(
			FText::FromString(TEXT("温室通风口已打开（生长 +{0}%，冬季/寒潮不再防冻，覆盖 {1} 块地）")),
			FText::AsNumber(FMath::RoundToInt(
				(FMath::Max(OpenVentGrowthMultiplier, 0.1f) - 1.f) * 100.f)),
			FText::AsNumber(CoveredPlotCount))
		: FText::Format(
			FText::FromString(TEXT("温室通风口已关闭（保温防冻，生长 +{0}%，覆盖 {1} 块地）")),
			FText::AsNumber(FMath::RoundToInt(
				(FMath::Max(ClosedVentGrowthMultiplier, 0.1f) - 1.f) * 100.f)),
			FText::AsNumber(CoveredPlotCount));
	OnVentToggled.Broadcast(this, bVentOpen);
	return true;
}

FText ALDGreenhouse::GetInteractPrompt() const
{
	if (IsBroken())
	{
		const int32 HealthPct = MaxHealth > 0.f
			? FMath::RoundToInt(FMath::Clamp(Health / MaxHealth, 0.f, 1.f) * 100.f)
			: 0;
		return FText::Format(
			FText::FromString(TEXT("修理温室（耐久 {0}%，棚膜破损保温失效）")),
			FText::AsNumber(HealthPct));
	}
	if (bVentOpen)
	{
		return FText::Format(
			FText::FromString(TEXT("关闭温室通风口（防冻保温，生长 +{0}%，覆盖 {1} 块地）")),
			FText::AsNumber(FMath::RoundToInt(
				(FMath::Max(ClosedVentGrowthMultiplier, 0.1f) - 1.f) * 100.f)),
			FText::AsNumber(CoveredPlotCount));
	}
	return FText::Format(
		FText::FromString(TEXT("打开温室通风口（生长 +{0}%，不再防冻，覆盖 {1} 块地）")),
		FText::AsNumber(FMath::RoundToInt(
			(FMath::Max(OpenVentGrowthMultiplier, 0.1f) - 1.f) * 100.f)),
		FText::AsNumber(CoveredPlotCount));
}

void ALDGreenhouse::RefreshShelterNow()
{
	RefreshClimateCache();
	const bool bEffective = !IsBroken();
	// 全图扫地块按水平距离判覆盖（地块数量个位数、5 秒一拍
	// 或事件触发，手机开销可忽略；不做遮挡射线，见类注释）
	TArray<ALDCropPlot*> Covered;
	if (UWorld* World = GetWorld())
	{
		TArray<AActor*> PlotActors;
		UGameplayStatics::GetAllActorsOfClass(World,
			ALDCropPlot::StaticClass(), PlotActors);
		const FVector Center = GetActorLocation();
		for (AActor* Actor : PlotActors)
		{
			ALDCropPlot* Plot = Cast<ALDCropPlot>(Actor);
			if (!Plot || Plot->IsActorBeingDestroyed())
			{
				continue;
			}
			if (FVector::Dist2D(Plot->GetActorLocation(), Center)
				<= FMath::Max(ShelterRadiusCm, 0.f))
			{
				Covered.Add(Plot);
			}
		}
	}
	// 移出覆盖/已销毁的旧登记注销（只注销自己登记的，地块
	// 侧按 Source 对号，重叠温室庇护不误清）
	for (const TWeakObjectPtr<ALDCropPlot>& WeakPlot : TrackedPlots)
	{
		ALDCropPlot* Plot = WeakPlot.Get();
		if (Plot && !Covered.Contains(Plot))
		{
			Plot->ClearGreenhouseShelter(this);
		}
	}
	// 当前覆盖地块重推庇护参数：破损时注销（庇护失效），
	// 完好时按通风口开关推生长/保湿/防冻三参数进地块结算
	for (ALDCropPlot* Plot : Covered)
	{
		if (!bEffective)
		{
			Plot->ClearGreenhouseShelter(this);
		}
		else if (bVentOpen)
		{
			Plot->SetGreenhouseShelter(this, OpenVentGrowthMultiplier,
				/*bFrostImmune=*/false, /*MoistureMultiplier=*/1.f);
		}
		else
		{
			Plot->SetGreenhouseShelter(this, ClosedVentGrowthMultiplier,
				/*bFrostImmune=*/true, ClosedVentMoistureMultiplier);
		}
	}
	TrackedPlots.Reset();
	for (ALDCropPlot* Plot : Covered)
	{
		TrackedPlots.Add(Plot);
	}
	const int32 OldCoveredCount = CoveredPlotCount;
	CoveredPlotCount = Covered.Num();
	RefreshVisual();
	RefreshTimer();
	if (CoveredPlotCount != OldCoveredCount
		|| bEffective != bLastShelterEffective)
	{
		bLastShelterEffective = bEffective;
		OnShelterChanged.Broadcast(this);
	}
}

float ALDGreenhouse::RepairGreenhouse(float Amount)
{
	if (Amount <= 0.f || Health >= MaxHealth)
	{
		return 0.f;
	}
	const float Before = Health;
	Health = FMath::Clamp(Health + Amount, 0.f, FMath::Max(MaxHealth, 1.f));
	RefreshShelterNow(); // 修回破损线以上庇护立即恢复
	ULDSaveSubsystem::MarkDirty(this);
	return Health - Before;
}

bool ALDGreenhouse::IsBroken() const
{
	return MaxHealth > 0.f
		&& Health <= FMath::Clamp(BrokenHealthFraction, 0.f, 1.f) * MaxHealth;
}

FLDGreenhouseSaveData ALDGreenhouse::ExportState() const
{
	FLDGreenhouseSaveData Data;
	Data.GreenhouseId = GreenhouseId;
	Data.bVentOpen = bVentOpen;
	return Data;
}

void ALDGreenhouse::ImportState(const FLDGreenhouseSaveData& Data)
{
	// GreenhouseId 以本座配置/派生为准不被存档覆盖；只恢复
	// 通风口开关并复查庇护，不广播开关事件（读档不刷 Toast）
	bVentOpen = Data.bVentOpen;
	RefreshShelterNow();
}

void ALDGreenhouse::ShelterCheck()
{
	// 一拍复查覆盖/破损/气候：建造面板修理、外部伤害打到
	// 破损线、季节更替都在一拍内跟上（<=5 秒）；覆盖地块
	// 变为 0 时 RefreshTimer 停表回到零轮询
	RefreshShelterNow();
}

void ALDGreenhouse::RefreshTimer()
{
	UWorld* World = GetWorld();
	if (!World)
	{
		return;
	}
	FTimerManager& Timers = World->GetTimerManager();
	if (CoveredPlotCount <= 0)
	{
		Timers.ClearTimer(ShelterTimer); // 空闲停表，见类注释
	}
	else if (!Timers.IsTimerActive(ShelterTimer))
	{
		const float Interval = FMath::Max(CheckIntervalSeconds, 1.f);
		// 首拍随机错峰：多座温室不与菜园/发酵桶同帧齐跳
		Timers.SetTimer(ShelterTimer, this,
			&ALDGreenhouse::ShelterCheck, Interval, /*bLoop=*/true,
			/*FirstDelay=*/FMath::FRandRange(0.1f, Interval));
	}
}

void ALDGreenhouse::RefreshClimateCache()
{
	bCachedWinter = false;
	bCachedColdSnap = false;
	// 现查玩家 Pawn 组件（同 ALDSpawnDirector 口径，不缓存
	// 组件指针；找不到按非冬/无寒潮，提示文案不误报）
	if (APawn* Pawn = UGameplayStatics::GetPlayerPawn(this, 0))
	{
		if (const ULDSeasonComponent* Season =
			Pawn->FindComponentByClass<ULDSeasonComponent>())
		{
			bCachedWinter = Season->GetCurrentSeason() == ELDSeason::Winter;
		}
		if (const ULDColdSnapComponent* ColdSnap =
			Pawn->FindComponentByClass<ULDColdSnapComponent>())
		{
			bCachedColdSnap = ColdSnap->IsColdSnapActive();
		}
	}
}

void ALDGreenhouse::ResolveBodyVisual()
{
	if (!Mesh || Mesh->GetStaticMesh())
	{
		return; // 蓝图/关卡已指定正式网格：以其为准，不覆盖不染色
	}
	// 占位地梁：引擎 Cube 压扁成 720x560x12cm 地台+深褐染色，
	// 与立柱/棚顶组成整棚，不隐形不白膜。正式网格到位后蓝图
	// 指定即走上面分支。加载失败静默（庇护数值照常运转）。
	if (UStaticMesh* Cube = LoadObject<UStaticMesh>(
		nullptr, TEXT("/Engine/BasicShapes/Cube.Cube")))
	{
		Mesh->SetStaticMesh(Cube);
		Mesh->SetRelativeScale3D(FVector(7.2f, 5.6f, 0.12f));
		Mesh->SetRelativeLocation(FVector(0.f, 0.f, 6.f));
		ApplyPlaceholderTint(BodyTintMaterial, Mesh, SlabColor());
	}
}

void ALDGreenhouse::EnsureAssemblyVisuals()
{
	// 引擎基础形拼装（Cube 100cm 边长，正面朝 +X，棚体
	// 720x560cm 罩住菜园 3x2 地块）：四角立柱高 260、双坡
	// 棚顶脊高约 340、通风口盖板在 +Y 坡面、控制柱在 +X
	// 棚缘外。蓝图已给组件指定网格时不覆盖（只补缺失的）。
	// 加载失败静默（庇护数值照常运转）。
	UStaticMesh* Cube = LoadObject<UStaticMesh>(
		nullptr, TEXT("/Engine/BasicShapes/Cube.Cube"));
	if (!Cube)
	{
		return;
	}
	const FVector PostOffsets[4] = {
		FVector(330.f, 250.f, 130.f), FVector(330.f, -250.f, 130.f),
		FVector(-330.f, 250.f, 130.f), FVector(-330.f, -250.f, 130.f) };
	for (int32 i = 0; i < PostMeshes.Num() && i < 4; ++i)
	{
		UStaticMeshComponent* Post = PostMeshes[i];
		if (Post && !Post->GetStaticMesh())
		{
			Post->SetStaticMesh(Cube);
			Post->SetRelativeScale3D(FVector(0.18f, 0.18f, 2.6f));
			Post->SetRelativeLocation(PostOffsets[i]);
			if (PostTintMaterials.IsValidIndex(i))
			{
				ApplyPlaceholderTint(PostTintMaterials[i], Post, PostColor());
			}
		}
	}
	// 双坡棚顶：坡面长约 295cm（半跨 280+脊高差 80），绕 X
	// 轴倾斜约 16 度，两坡在脊线相接；状态色在 RefreshVisual
	auto SetupRoof = [this, Cube](UStaticMeshComponent* Roof,
		float CenterY, float RollDegrees,
		UMaterialInstanceDynamic*& TintMaterial)
	{
		if (Roof && !Roof->GetStaticMesh())
		{
			Roof->SetStaticMesh(Cube);
			Roof->SetRelativeScale3D(FVector(7.4f, 2.95f, 0.08f));
			Roof->SetRelativeLocation(FVector(0.f, CenterY, 300.f));
			Roof->SetRelativeRotation(FRotator(0.f, 0.f, RollDegrees));
			ApplyPlaceholderTint(TintMaterial, Roof, RoofClosedColor());
		}
	};
	SetupRoof(RoofLeftMesh, -140.f, -16.f, RoofLeftTintMaterial);
	SetupRoof(RoofRightMesh, 140.f, 16.f, RoofRightTintMaterial);
	if (VentFlapMesh && !VentFlapMesh->GetStaticMesh())
	{
		VentFlapMesh->SetStaticMesh(Cube);
		// 通风口盖板约 360x160cm 贴 +Y 坡面中段，开/关转角
		// 在 RefreshVisual 里切换（关=贴合坡面，开=外掀）
		VentFlapMesh->SetRelativeScale3D(FVector(3.6f, 1.6f, 0.06f));
		VentFlapMesh->SetRelativeLocation(FVector(0.f, 150.f, 306.f));
		VentFlapMesh->SetRelativeRotation(FRotator(0.f, 0.f, 16.f));
		ApplyPlaceholderTint(VentTintMaterial, VentFlapMesh, VentColor());
	}
	if (ControlPostMesh && !ControlPostMesh->GetStaticMesh())
	{
		ControlPostMesh->SetStaticMesh(Cube);
		// 控制柱约 50x50x140cm 立在棚缘外，锈橙标交互点，
		// 与 HitBox 同位置（盒心高 80 罩住整柱）
		ControlPostMesh->SetRelativeScale3D(FVector(0.5f, 0.5f, 1.4f));
		ControlPostMesh->SetRelativeLocation(FVector(400.f, 0.f, 70.f));
		ApplyPlaceholderTint(ControlPostTintMaterial, ControlPostMesh,
			ControlPostColor());
	}
}

void ALDGreenhouse::RefreshVisual()
{
	// 棚顶状态色：破损锈褐 > 开棚黄灰绿 > 关棚灰绿（只染
	// 本类占位棚顶，正式网格在 EnsureAssemblyVisuals 未接管
	// 时 TintMaterial 为空、ApplyPlaceholderTint 静默跳过——
	// 但蓝图给棚顶指定网格后此处仍会建 MID 染色，故先查
	// TintMaterial 是否已由占位拼装创建）
	const FLinearColor RoofColor = IsBroken() ? RoofBrokenColor()
		: (bVentOpen ? RoofOpenColor() : RoofClosedColor());
	if (RoofLeftTintMaterial)
	{
		ApplyPlaceholderTint(RoofLeftTintMaterial, RoofLeftMesh, RoofColor);
	}
	if (RoofRightTintMaterial)
	{
		ApplyPlaceholderTint(RoofRightTintMaterial, RoofRightMesh, RoofColor);
	}
	if (VentFlapMesh && VentTintMaterial)
	{
		// 通风口盖板：关=贴合坡面（Roll 16 度同坡面），
		// 开=外掀抬起（Roll 48 度+上移），远看可辨开关状态
		VentFlapMesh->SetRelativeRotation(
			FRotator(0.f, 0.f, bVentOpen ? 48.f : 16.f));
		VentFlapMesh->SetRelativeLocation(
			FVector(0.f, bVentOpen ? 168.f : 150.f, bVentOpen ? 322.f : 306.f));
	}
}

void ALDGreenhouse::ApplyPlaceholderTint(UMaterialInstanceDynamic*& Mid,
	UStaticMeshComponent* MeshComp, const FLinearColor& Color)
{
	if (!MeshComp)
	{
		return;
	}
	if (!Mid)
	{
		// 基础形自带 BasicShapeMaterial（Color 参数）；MID 只建
		// 一次缓存复用，后续只改参数，不每拍新建材质（手机内存）
		Mid = MeshComp->CreateDynamicMaterialInstance(0);
	}
	if (Mid)
	{
		// 同名参数全写：BasicShapeMaterial 认 Color，带
		// BaseColor/Tint 参数的母材质也生效，无同名参数则无-op
		// （与发酵桶占位色同口径）
		Mid->SetVectorParameterValue(TEXT("Color"), Color);
		Mid->SetVectorParameterValue(TEXT("BaseColor"), Color);
		Mid->SetVectorParameterValue(TEXT("Tint"), Color);
	}
}

#include "World/LDLivestockPen.h"
#include "Components/BoxComponent.h"
#include "Components/SceneComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/StaticMesh.h"
#include "Engine/World.h"
#include "GameFramework/Pawn.h"
#include "Kismet/GameplayStatics.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "Systems/LDSaveSubsystem.h"
#include "TimerManager.h"

DEFINE_LOG_CATEGORY_STATIC(LogLDLivestockPen, Log, All);

namespace
{
	// 占位色（灰黄低饱和，末世感兜底；FColor 为 sRGB，构造
	// FLinearColor 时转线性，与 LDCropPlot 占位色同口径）。
	// 正式网格不染色，这些颜色只出现在占位拼装上。
	FLinearColor FenceWoodColor() { return FLinearColor(FColor(110, 88, 62)); }    // 旧木栅栏
	FLinearColor ShelterRoofColor() { return FLinearColor(FColor(96, 84, 70)); }  // 灰褐棚顶
	FLinearColor TroughColor() { return FLinearColor(FColor(84, 70, 54)); }       // 深褐食槽
	FLinearColor ChickenColor() { return FLinearColor(FColor(168, 156, 138)); }   // 鸡灰白羽
	FLinearColor SheepColor() { return FLinearColor(FColor(146, 132, 114)); }     // 羊灰褐毛

	// 动物固定站位（栏内 3x2 网格，cm；栏体约 300x300，见构造）。
	// 不游走：游走要 Tick/动画，手机口径不做（见头文件类注释）
	const FVector AnimalSlots[] = {
		FVector(-80.f, -70.f, 0.f), FVector(0.f, -75.f, 0.f), FVector(80.f, -70.f, 0.f),
		FVector(-80.f, 55.f, 0.f), FVector(0.f, 60.f, 0.f), FVector(80.f, 55.f, 0.f),
	};
	constexpr int32 MaxAnimalSlots = 6; // = 鸡容量默认值，构造期件数上限
}

const TArray<FLDPreviewPartLayout>& ALDLivestockPen::GetPlaceholderPartLayouts()
{
	// 静态表只建一次：本体构造与建造 ghost 共用。栅栏四角
	// 立柱 + 四边双层横杆（横杆长 300cm 跨满一边，上下两层
	// 高 35/75cm）+ 倾斜棚顶薄板 + 栏内前侧食槽长槽，
	// Cube 100cm 边长缩放口径与原构造期拼装逐值一致。
	static const TArray<FLDPreviewPartLayout> Layouts = []()
	{
		TArray<FLDPreviewPartLayout> Table;
		const float Half = 145.f;
		const FVector PostScale(0.12f, 0.12f, 1.0f);
		auto Add = [&Table](const TCHAR* Name, const FVector& Location,
			const FVector& Scale,
			const FRotator& Rotation = FRotator::ZeroRotator)
		{
			FLDPreviewPartLayout Layout;
			Layout.PartName = FName(Name);
			Layout.Location = Location;
			Layout.Scale = Scale;
			Layout.Rotation = Rotation;
			Table.Add(Layout);
		};
		Add(TEXT("PostFL"), FVector(-Half, -Half, 50.f), PostScale);
		Add(TEXT("PostFR"), FVector(Half, -Half, 50.f), PostScale);
		Add(TEXT("PostBL"), FVector(-Half, Half, 50.f), PostScale);
		Add(TEXT("PostBR"), FVector(Half, Half, 50.f), PostScale);
		const FVector RailXScale(3.0f, 0.08f, 0.1f); // 沿 X 的横杆
		const FVector RailYScale(0.08f, 3.0f, 0.1f); // 沿 Y 的横杆
		for (const float RailZ : { 35.f, 75.f })
		{
			Add(*FString::Printf(TEXT("RailFront_%d"), FMath::RoundToInt(RailZ)),
				FVector(0.f, -Half, RailZ), RailXScale);
			Add(*FString::Printf(TEXT("RailBack_%d"), FMath::RoundToInt(RailZ)),
				FVector(0.f, Half, RailZ), RailXScale);
			Add(*FString::Printf(TEXT("RailLeft_%d"), FMath::RoundToInt(RailZ)),
				FVector(-Half, 0.f, RailZ), RailYScale);
			Add(*FString::Printf(TEXT("RailRight_%d"), FMath::RoundToInt(RailZ)),
				FVector(Half, 0.f, RailZ), RailYScale);
		}
		Add(TEXT("ShelterMesh"), FVector(0.f, 95.f, 150.f),
			FVector(2.6f, 1.1f, 0.08f), FRotator(18.f, 0.f, 0.f));
		Add(TEXT("TroughMesh"), FVector(0.f, -115.f, 18.f),
			FVector(1.8f, 0.35f, 0.36f));
		return Table;
	}();
	return Layouts;
}

ALDLivestockPen::ALDLivestockPen()
{
	PrimaryActorTick.bCanEverTick = false; // 手机架构：低频定时器，不开 Tick

	Root = CreateDefaultSubobject<USceneComponent>(TEXT("Root"));
	RootComponent = Root;

	HitBox = CreateDefaultSubobject<UBoxComponent>(TEXT("HitBox"));
	HitBox->SetupAttachment(Root);
	HitBox->SetRelativeLocation(FVector(0.f, 0.f, 55.f));
	HitBox->SetBoxExtent(FVector(150.f, 150.f, 55.f)); // 栏体约 3x3 米
	// Visibility 供主角 Interact 射线命中、Pawn 防穿栏；其余通道
	// 全忽略（不挡战斗射线/感染者寻路，感染者不进栏是寻路口径
	// 的事，不靠碰撞硬挡）
	HitBox->SetCollisionEnabled(ECollisionEnabled::QueryAndPhysics);
	HitBox->SetCollisionObjectType(ECC_WorldStatic);
	HitBox->SetCollisionResponseToAllChannels(ECR_Ignore);
	HitBox->SetCollisionResponseToChannel(ECC_Visibility, ECR_Block);
	HitBox->SetCollisionResponseToChannel(ECC_Pawn, ECR_Block);

	auto MakePart = [this](const TCHAR* Name, const FVector& Location,
		const FVector& Scale, const FRotator& Rotation = FRotator::ZeroRotator)
		-> UStaticMeshComponent*
	{
		UStaticMeshComponent* Part = CreateDefaultSubobject<UStaticMeshComponent>(Name);
		Part->SetupAttachment(Root);
		Part->SetRelativeLocation(Location);
		Part->SetRelativeScale3D(Scale);
		Part->SetRelativeRotation(Rotation);
		Part->SetCollisionEnabled(ECollisionEnabled::NoCollision); // 碰撞归 HitBox
		Part->SetCastShadow(false); // 默认均衡档阴影预算留给建筑/角色
		return Part;
	};

	// 栅栏/棚顶/食槽拼装走共享布局表（与建造 ghost 实形同表，
	// 见 GetPlaceholderPartLayouts）：棚顶/食槽单独留指针供
	// 正式网格替换与染色，其余进 FenceParts。棚舍蓝图指定
	// 正式网格优先，未指定 BeginPlay 挂 Cube 棚顶占位。
	for (const FLDPreviewPartLayout& Layout : GetPlaceholderPartLayouts())
	{
		UStaticMeshComponent* Part = MakePart(*Layout.PartName.ToString(),
			Layout.Location, Layout.Scale, Layout.Rotation);
		if (Layout.PartName == FName(TEXT("ShelterMesh")))
		{
			ShelterMesh = Part;
		}
		else if (Layout.PartName == FName(TEXT("TroughMesh")))
		{
			TroughMesh = Part;
		}
		else
		{
			FenceParts.Add(Part);
		}
	}
	FenceTintMaterials.SetNum(FenceParts.Num());

	// 动物占位：件数取站位上限，显隐/缩放/染色在 RefreshVisual
	// 按只数与物种刷；构造期先全隐藏，BeginPlay 落初始状态后刷
	for (int32 Index = 0; Index < MaxAnimalSlots; ++Index)
	{
		UStaticMeshComponent* Proxy = MakePart(
			*FString::Printf(TEXT("AnimalProxy_%d"), Index),
			AnimalSlots[Index], FVector::OneVector);
		Proxy->SetMobility(EComponentMobility::Movable); // 物种缩放需 Movable
		Proxy->SetVisibility(false);
		AnimalProxies.Add(Proxy);
	}
	AnimalTintMaterials.SetNum(AnimalProxies.Num());
}

void ALDLivestockPen::BeginPlay()
{
	Super::BeginPlay();
	EnsurePlaceholderVisuals();
	if (Species == ELDLivestockSpecies::None && InitialSpecies != ELDLivestockSpecies::None)
	{
		// 预置畜群直接落状态不走 TryAddAnimal：不广播事件，
		// 开局摆景不该触发任务/音效监听（同菜园预置作物口径）
		Species = InitialSpecies;
		AnimalCount = FMath::Clamp(InitialAnimalCount, 0, CapacityForSpecies(Species));
		if (AnimalCount <= 0)
		{
			Species = ELDLivestockSpecies::None;
		}
		SatietySecondsRemaining = FMath::Clamp(
			InitialSatietySeconds, 0.f, FMath::Max(MaxSatietySeconds, 1.f));
		StoredYieldCount = FMath::Clamp(
			InitialStoredYieldCount, 0, FMath::Max(StoredYieldCapacity, 1));
		StoredYieldItemId = StoredYieldCount > 0
			? YieldItemIdForSpecies(Species) : NAME_None;
	}
	RefreshVisual();
	RefreshTimer();
}

void ALDLivestockPen::EndPlay(const EEndPlayReason::Type EndPlayReason)
{
	GetWorldTimerManager().ClearTimer(ProductionTimer);
	Super::EndPlay(EndPlayReason);
}

bool ALDLivestockPen::Interact(AActor* Interactor)
{
	AActor* Who = Interactor;
	if (!Who)
	{
		Who = UGameplayStatics::GetPlayerPawn(this, 0);
	}
	if (!Who)
	{
		return false;
	}
	if (FVector::Dist2D(Who->GetActorLocation(), GetActorLocation()) > InteractRange)
	{
		return false; // 与 NPC/菜园 Interact 同口径：距离校验在被交互方
	}
	RefreshVisual(); // 玩家已在跟前，视觉立即对齐当前只数/物种

	// 优先级一：收获存货。无人监听收获委托时不收获、存货保留
	//（防未接线骨架吞产出，与菜园收获的一处差别，见委托注释）
	if (StoredYieldCount > 0)
	{
		if (!OnLivestockHarvested.IsBound())
		{
			UE_LOG(LogLDLivestockPen, Warning,
				TEXT("围栏 %s 有存货 %d 份但 OnLivestockHarvested 无人监听，"
					"集成方须绑委托入包（GrantItems 满包进溢出暂存），存货保留未吞。"),
				*GetName(), StoredYieldCount);
			return false;
		}
		FLDLivestockHarvestResult Result;
		return TryHarvest(Who, Result);
	}
	// 优先级二：喂食。集成方扣饲料后回调 TryFeed；扣费失败它
	// 什么都不调，围栏状态不变
	if (CanFeed())
	{
		if (OnLivestockFeedRequested.IsBound())
		{
			OnLivestockFeedRequested.Broadcast(this, Who);
			return true;
		}
		// 无集成监听的骨架兜底：免费喂食保证围栏可玩；集成接上
		// 扣费后绑 OnLivestockFeedRequested 即自动切到扣费路径
		return TryFeed();
	}
	return false; // 空栏或饱食已满且无存货，状态看提示文案
}

FText ALDLivestockPen::GetInteractPrompt() const
{
	if (StoredYieldCount > 0)
	{
		const TCHAR* YieldName = StoredYieldItemId == SheepYieldItemId
			? TEXT("羊奶") : TEXT("鸡蛋");
		return FText::Format(FText::FromString(TEXT("收获{0} x{1}")),
			FText::FromString(YieldName), FText::AsNumber(StoredYieldCount));
	}
	if (AnimalCount <= 0)
	{
		return FText::FromString(TEXT("畜牧围栏（空）"));
	}
	const TCHAR* SpeciesName = Species == ELDLivestockSpecies::Sheep
		? TEXT("羊") : TEXT("鸡");
	if (!IsProducing())
	{
		const FLDItemAmount Cost = GetFeedCost();
		return FText::Format(
			FText::FromString(TEXT("{0} x{1} · 已停产，喂食（纤维 x{2}）")),
			FText::FromString(SpeciesName), FText::AsNumber(AnimalCount),
			FText::AsNumber(Cost.Count));
	}
	if (CanFeed())
	{
		const FLDItemAmount Cost = GetFeedCost();
		return FText::Format(
			FText::FromString(TEXT("{0} x{1} · 产出中，喂食（纤维 x{2}）")),
			FText::FromString(SpeciesName), FText::AsNumber(AnimalCount),
			FText::AsNumber(Cost.Count));
	}
	return FText::Format(FText::FromString(TEXT("{0} x{1} · 产出中")),
		FText::FromString(SpeciesName), FText::AsNumber(AnimalCount));
}

bool ALDLivestockPen::TryAddAnimal(ELDLivestockSpecies InSpecies)
{
	if (InSpecies == ELDLivestockSpecies::None)
	{
		return false;
	}
	if (Species != ELDLivestockSpecies::None && Species != InSpecies)
	{
		return false; // 一栏一物种，混养不开放（见头文件枚举注释）
	}
	if (AnimalCount >= CapacityForSpecies(InSpecies))
	{
		return false; // 满栏拒绝，集成方别扣抓捕/购买代价
	}
	Species = InSpecies;
	++AnimalCount;
	RefreshTimer();
	NotifyStateChanged();
	return true;
}

ELDLivestockSpecies ALDLivestockPen::RemoveAnimal()
{
	if (AnimalCount <= 0)
	{
		return ELDLivestockSpecies::None;
	}
	const ELDLivestockSpecies RemovedSpecies = Species;
	--AnimalCount;
	if (AnimalCount <= 0)
	{
		// 最后一只移出：物种回 None 可改养，饱食/进度清零；
		// 存货保留（鸡蛋不会因为鸡走了就消失），仍可收获
		Species = ELDLivestockSpecies::None;
		SatietySecondsRemaining = 0.f;
		ProductionProgressAnimalSeconds = 0.f;
	}
	RefreshTimer();
	NotifyStateChanged();
	return RemovedSpecies;
}

bool ALDLivestockPen::CanFeed() const
{
	return AnimalCount > 0 &&
		SatietySecondsRemaining < FMath::Max(MaxSatietySeconds, 1.f);
}

FLDItemAmount ALDLivestockPen::GetFeedCost() const
{
	if (AnimalCount <= 0)
	{
		return FLDItemAmount(NAME_None, 0);
	}
	if (Species == ELDLivestockSpecies::Sheep)
	{
		return FLDItemAmount(SheepFeedItemId,
			FMath::Max(SheepFeedPerAnimal, 1) * AnimalCount);
	}
	return FLDItemAmount(ChickenFeedItemId,
		FMath::Max(ChickenFeedPerAnimal, 1) * AnimalCount);
}

bool ALDLivestockPen::TryFeed()
{
	if (!CanFeed())
	{
		return false; // 空栏/饱食已满：状态不变，不吞饲料的前提是
		// 集成方扣费前先查 CanFeed（见头文件注释）
	}
	SatietySecondsRemaining = FMath::Clamp(
		SatietySecondsRemaining + FMath::Max(SatietySecondsPerFeed, 1.f),
		0.f, FMath::Max(MaxSatietySeconds, 1.f));
	RefreshTimer(); // 停产状态喂食后重启产出定时器
	OnLivestockFed.Broadcast(this, SatietySecondsRemaining);
	NotifyStateChanged();
	return true;
}

bool ALDLivestockPen::TryHarvest(AActor* Interactor, FLDLivestockHarvestResult& OutResult)
{
	OutResult = FLDLivestockHarvestResult();
	if (StoredYieldCount <= 0)
	{
		return false;
	}
	OutResult.Species = Species;
	OutResult.YieldItemId = StoredYieldItemId;
	OutResult.YieldCount = StoredYieldCount;
	// 先清空存货再广播：监听方入包/播演出时查到的已是空存货，
	// 重入调 Interact 只会走喂食分支，不会二次收获同一批
	StoredYieldCount = 0;
	StoredYieldItemId = NAME_None;
	NotifyStateChanged();
	OnLivestockHarvested.Broadcast(this, Interactor, OutResult);
	return true;
}

void ALDLivestockPen::SimulateSeconds(float Seconds)
{
	// 按检查间隔分步：一步跨太久会跳过「饱食中途归零停产」的
	// 中间口径，分步后与真实定时器结果一致。步数上限防误传
	// 超大值卡死（5 秒一拍时上限约 5.8 天游戏时间，同菜园）
	const float Step = FMath::Max(ProductionCheckIntervalSeconds, 1.f);
	float Remaining = FMath::Max(Seconds, 0.f);
	int32 Guard = 0;
	while (Remaining > 0.f && Guard++ < 100000 && IsProducing())
	{
		const float Dt = FMath::Min(Step, Remaining);
		StepProduction(Dt);
		Remaining -= Dt;
	}
	RefreshVisual();
	RefreshTimer();
}

int32 ALDLivestockPen::GetCapacity() const
{
	return CapacityForSpecies(Species);
}

float ALDLivestockPen::GetProductionProgress01() const
{
	if (Species == ELDLivestockSpecies::None)
	{
		return 0.f;
	}
	return FMath::Clamp(ProductionProgressAnimalSeconds /
		AnimalSecondsPerYieldForSpecies(Species), 0.f, 1.f);
}

FLDLivestockPenSaveData ALDLivestockPen::ExportState() const
{
	FLDLivestockPenSaveData Data;
	Data.PenId = PenId;
	Data.Species = Species;
	Data.AnimalCount = AnimalCount;
	Data.SatietySecondsRemaining = SatietySecondsRemaining;
	Data.ProductionProgressAnimalSeconds = ProductionProgressAnimalSeconds;
	Data.StoredYieldCount = StoredYieldCount;
	Data.StoredYieldItemId = StoredYieldItemId;
	return Data;
}

void ALDLivestockPen::ImportState(const FLDLivestockPenSaveData& Data)
{
	Species = Data.Species;
	AnimalCount = FMath::Clamp(Data.AnimalCount, 0, CapacityForSpecies(Species));
	if (AnimalCount <= 0)
	{
		Species = ELDLivestockSpecies::None;
	}
	SatietySecondsRemaining = AnimalCount > 0
		? FMath::Clamp(Data.SatietySecondsRemaining, 0.f,
			FMath::Max(MaxSatietySeconds, 1.f))
		: 0.f;
	// 进度钳到一份以内：存档被改/调参变小也不会一次刷多份
	ProductionProgressAnimalSeconds = Species == ELDLivestockSpecies::None
		? 0.f
		: FMath::Clamp(Data.ProductionProgressAnimalSeconds, 0.f,
			AnimalSecondsPerYieldForSpecies(Species));
	StoredYieldCount = FMath::Clamp(
		Data.StoredYieldCount, 0, FMath::Max(StoredYieldCapacity, 1));
	StoredYieldItemId = Data.StoredYieldItemId;
	if (StoredYieldCount > 0 && StoredYieldItemId.IsNone())
	{
		// 旧档/坏档缺 Id 时按物种反推，存货不凭空消失；物种也
		// 没有则无从反推，清掉这批无主存货防入包未知物品
		StoredYieldItemId = YieldItemIdForSpecies(Species);
		if (StoredYieldItemId.IsNone())
		{
			StoredYieldCount = 0;
		}
	}
	if (StoredYieldCount <= 0)
	{
		StoredYieldItemId = NAME_None;
	}
	// 直接落状态不广播事件：读档恢复不该被任务/UI 误报成新事件
	//（同菜园 ImportState 口径），也不标脏
	RefreshVisual();
	RefreshTimer();
}

void ALDLivestockPen::ProductionCheck()
{
	StepProduction(FMath::Max(ProductionCheckIntervalSeconds, 1.f));
	// 视觉距离裁剪：远处只推进数值不刷显隐（产出照常，见头文件
	// 类注释）；玩家靠近后下一拍补刷，交互时另有强刷
	if (APawn* Pawn = UGameplayStatics::GetPlayerPawn(this, 0))
	{
		if (FVector::Dist2D(Pawn->GetActorLocation(), GetActorLocation()) <= VisualCullDistance)
		{
			RefreshVisual();
		}
	}
}

void ALDLivestockPen::StepProduction(float DeltaSeconds)
{
	if (DeltaSeconds <= 0.f || !IsProducing())
	{
		return;
	}
	// 本拍实际产出时长不超过饱食剩余：饱食中途归零就只产到
	// 归零那一刻，剩余时间停产（不死亡、不掉进度）
	const float ActiveSeconds = FMath::Min(DeltaSeconds, SatietySecondsRemaining);
	SatietySecondsRemaining = FMath::Max(SatietySecondsRemaining - DeltaSeconds, 0.f);

	const int32 YieldCap = FMath::Max(StoredYieldCapacity, 1);
	if (StoredYieldCount < YieldCap)
	{
		ProductionProgressAnimalSeconds += ActiveSeconds * AnimalCount;
		const float PerYield = AnimalSecondsPerYieldForSpecies(Species);
		bool bProduced = false;
		while (ProductionProgressAnimalSeconds >= PerYield &&
			StoredYieldCount < YieldCap)
		{
			ProductionProgressAnimalSeconds -= PerYield;
			++StoredYieldCount;
			StoredYieldItemId = YieldItemIdForSpecies(Species);
			bProduced = true;
		}
		if (StoredYieldCount >= YieldCap)
		{
			// 存货满：进度清零不攒隐形库存，收获后从头累计；
			// 饱食照常消耗（上面已扣），催玩家及时收获
			ProductionProgressAnimalSeconds = 0.f;
		}
		if (bProduced)
		{
			NotifyStateChanged(); // 新产出一份是离散变化，标脏+广播
		}
	}
	// 存货已满时进度不累计（保持 0），只耗饱食

	if (SatietySecondsRemaining <= 0.f)
	{
		UE_LOG(LogLDLivestockPen, Log,
			TEXT("围栏 %s 饱食耗尽停产（%s x%d，存货 %d 份待收），喂食后恢复。"),
			*GetName(),
			Species == ELDLivestockSpecies::Sheep ? TEXT("羊") : TEXT("鸡"),
			AnimalCount, StoredYieldCount);
		RefreshTimer(); // 停产停定时器零开销，喂食后 TryFeed 重启
		NotifyStateChanged();
	}
}

void ALDLivestockPen::RefreshTimer()
{
	UWorld* World = GetWorld();
	if (!World)
	{
		return; // 蓝图预览/CDO 上无 World，静默跳过不崩
	}
	FTimerManager& Timers = World->GetTimerManager();
	if (IsProducing() && !ProductionTimer.IsValid())
	{
		const float Interval = FMath::Max(ProductionCheckIntervalSeconds, 1.f);
		// 首拍随机错峰：多栏同一帧喂食也不会同帧齐跳，
		// 把 0.2Hz 的小开销摊匀（手机帧时间口径）
		Timers.SetTimer(ProductionTimer, this, &ALDLivestockPen::ProductionCheck,
			Interval, /*bLoop=*/true, /*FirstDelay=*/FMath::FRandRange(0.1f, Interval));
	}
	else if (!IsProducing() && ProductionTimer.IsValid())
	{
		Timers.ClearTimer(ProductionTimer);
		ProductionTimer.Invalidate();
	}
}

int32 ALDLivestockPen::CapacityForSpecies(ELDLivestockSpecies InSpecies) const
{
	switch (InSpecies)
	{
	case ELDLivestockSpecies::Chicken:
		return FMath::Max(ChickenCapacity, 1);
	case ELDLivestockSpecies::Sheep:
		return FMath::Max(SheepCapacity, 1);
	default:
		return 0;
	}
}

FName ALDLivestockPen::YieldItemIdForSpecies(ELDLivestockSpecies InSpecies) const
{
	switch (InSpecies)
	{
	case ELDLivestockSpecies::Chicken:
		return ChickenYieldItemId;
	case ELDLivestockSpecies::Sheep:
		return SheepYieldItemId;
	default:
		return NAME_None;
	}
}

float ALDLivestockPen::AnimalSecondsPerYieldForSpecies(ELDLivestockSpecies InSpecies) const
{
	switch (InSpecies)
	{
	case ELDLivestockSpecies::Chicken:
		return FMath::Max(ChickenAnimalSecondsPerYield, 1.f);
	case ELDLivestockSpecies::Sheep:
		return FMath::Max(SheepAnimalSecondsPerYield, 1.f);
	default:
		return 1.f; // 防除零，空栏不走产出
	}
}

void ALDLivestockPen::NotifyStateChanged()
{
	RefreshVisual();
	// 离散状态变化标脏合并自动存：入栏/喂食另有背包扣费标脏，
	// 但新产出/停产/移出不动背包，不标脏会漏存（进程被杀则
	// 回滚）。饱食/进度连续变化不走这里。标脏只是排一次延迟
	// 合并写，不卡帧（同菜园 SetStage 口径）。
	// ⚠️ 存档尚未接入本系统（见头文件存档结构注释），标脏先行
	// 无副作用，集成接存档后自动生效。
	ULDSaveSubsystem::MarkDirty(this);
	OnLivestockStateChanged.Broadcast(this);
}

void ALDLivestockPen::EnsurePlaceholderVisuals()
{
	// 引擎内置 Cube（100cm 边长，与 ALDCropPlot 占位同口径）：
	// 正式网格未导入/未指定时仍有实体+末世染色，不隐形不白膜。
	// 加载失败静默（围栏数值照常运转）。
	UStaticMesh* Cube = LoadObject<UStaticMesh>(
		nullptr, TEXT("/Engine/BasicShapes/Cube.Cube"));
	if (!Cube)
	{
		return;
	}
	for (int32 Index = 0; Index < FenceParts.Num(); ++Index)
	{
		UStaticMeshComponent* Part = FenceParts[Index];
		if (Part && !Part->GetStaticMesh())
		{
			Part->SetStaticMesh(Cube);
			ApplyPlaceholderTint(FenceTintMaterials[Index], Part, FenceWoodColor());
		}
	}
	if (TroughMesh && !TroughMesh->GetStaticMesh())
	{
		TroughMesh->SetStaticMesh(Cube);
		ApplyPlaceholderTint(TroughTintMaterial, TroughMesh, TroughColor());
	}
	if (ShelterMesh && !ShelterMesh->GetStaticMesh())
	{
		ShelterMesh->SetStaticMesh(Cube);
		bShelterPlaceholder = true;
		ApplyPlaceholderTint(ShelterTintMaterial, ShelterMesh, ShelterRoofColor());
	}
	for (UStaticMeshComponent* Proxy : AnimalProxies)
	{
		if (Proxy && !Proxy->GetStaticMesh())
		{
			Proxy->SetStaticMesh(Cube);
		}
	}
}

void ALDLivestockPen::RefreshVisual()
{
	// 动物占位按只数显形、按物种定尺寸与颜色：鸡约 35x25x35cm
	// 灰白、羊约 90x45x70cm 灰褐（Cube 原点居中，Z 抬半高贴地）。
	// 只数超过站位上限时多出的不显形（容量调参超过 6 的情况，
	// 数值不受影响；正式模型接入后站位由蓝图决定）
	const bool bSheep = Species == ELDLivestockSpecies::Sheep;
	const FVector AnimalScale = bSheep
		? FVector(0.9f, 0.45f, 0.7f) : FVector(0.35f, 0.25f, 0.35f);
	const FLinearColor AnimalColor = bSheep ? SheepColor() : ChickenColor();
	for (int32 Index = 0; Index < AnimalProxies.Num(); ++Index)
	{
		UStaticMeshComponent* Proxy = AnimalProxies[Index];
		if (!Proxy)
		{
			continue;
		}
		const bool bVisible = Index < AnimalCount;
		Proxy->SetVisibility(bVisible);
		if (bVisible)
		{
			Proxy->SetRelativeScale3D(AnimalScale);
			FVector Location = AnimalSlots[Index];
			Location.Z = 50.f * AnimalScale.Z; // 半高，底面贴地
			Proxy->SetRelativeLocation(Location);
			ApplyPlaceholderTint(AnimalTintMaterials[Index], Proxy, AnimalColor);
		}
	}
}

void ALDLivestockPen::ApplyPlaceholderTint(UMaterialInstanceDynamic*& Mid,
	UStaticMeshComponent* MeshComp, const FLinearColor& Color)
{
	if (!MeshComp)
	{
		return;
	}
	if (!Mid)
	{
		// 占位 Cube 自带 BasicShapeMaterial（Color 参数）；MID 只建
		// 一次缓存复用，后续只改参数，不每拍新建材质（手机内存）
		Mid = MeshComp->CreateDynamicMaterialInstance(0);
	}
	if (Mid)
	{
		// 同名参数全写：BasicShapeMaterial 认 Color，带
		// BaseColor/Tint 参数的母材质也生效，无同名参数则无-op
		// （与 LDCropPlot 占位色调同口径）
		Mid->SetVectorParameterValue(TEXT("Color"), Color);
		Mid->SetVectorParameterValue(TEXT("BaseColor"), Color);
		Mid->SetVectorParameterValue(TEXT("Tint"), Color);
	}
}

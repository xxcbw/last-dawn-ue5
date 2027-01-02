#include "World/LDRadioTower.h"
#include "Components/BoxComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/StaticMesh.h"
#include "Engine/World.h"
#include "GameFramework/Pawn.h"
#include "Kismet/GameplayStatics.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "Systems/LDSaveSubsystem.h"
#include "World/LDWeatherStation.h" // 气象站完好判定（Precise 双完好口径）

DEFINE_LOG_CATEGORY_STATIC(LogLDRadioTower, Log, All);

const FName ALDRadioTower::BuildPieceId = TEXT("RadioTower");

namespace
{
// 占位拼装色（灰黄锈色低饱和末世色，绝不白膜；同气象站/
// 染坊占位色口径）。正式基座网格不染色，拼装件恒染色。
FLinearColor BaseColor() { return FLinearColor(FColor(104, 96, 84)); }        // 石基座灰褐
FLinearColor LegWoodColor() { return FLinearColor(FColor(110, 88, 60)); }     // 塔架旧木
FLinearColor BraceColor() { return FLinearColor(FColor(96, 78, 54)); }        // 横撑暗木
FLinearColor EquipmentBoxColor() { return FLinearColor(FColor(122, 84, 56)); }// 设备箱锈褐
FLinearColor MastColor() { return FLinearColor(FColor(96, 92, 84)); }         // 桅杆灰铁
FLinearColor DishColor() { return FLinearColor(FColor(150, 138, 112)); }      // 碟形天线褪色灰黄
FLinearColor LampOperationalColor() { return FLinearColor(FColor(112, 128, 72)); } // 运行橄榄绿
FLinearColor LampDownColor() { return FLinearColor(FColor(148, 76, 52)); }    // 停机锈红

FLinearColor ColorForPart(const FName& PartName)
{
	if (PartName == FName(TEXT("EquipmentBox")))
	{
		return EquipmentBoxColor();
	}
	if (PartName == FName(TEXT("Mast"))
		|| PartName == FName(TEXT("AntennaBarTop"))
		|| PartName == FName(TEXT("AntennaBarMid")))
	{
		return MastColor();
	}
	if (PartName == FName(TEXT("Dish")))
	{
		return DishColor();
	}
	if (PartName.ToString().StartsWith(TEXT("Brace")))
	{
		return BraceColor();
	}
	if (PartName.ToString().StartsWith(TEXT("Leg")))
	{
		return LegWoodColor();
	}
	return BaseColor();
}
} // namespace

TArray<FLDItemAmount> ALDRadioTower::BuildCosts()
{
	// 木板做塔架/设备棚、废铁做桅杆/天线/拉索、电子元件
	// 作收发机核心（Id 实查物品表：Plank/Scrap/
	// ElectronicParts 均存在，电子元件来源同气象站）
	return {
		FLDItemAmount(TEXT("Plank"), 10),
		FLDItemAmount(TEXT("Scrap"), 10),
		FLDItemAmount(TEXT("ElectronicParts"), 2),
	};
}

const TArray<FLDPreviewPartLayout>& ALDRadioTower::GetPlaceholderPartLayouts()
{
	// 静态表只建一次：本体构造与建造 ghost 共用。正面朝
	// +X（设备箱在塔前）：石基座、塔架四腿（向内收分）、
	// 两层横撑、设备箱、桅杆升至约 540cm、双天线横杆、
	// 碟形天线斜置。Cube 100cm 边长缩放口径。BaseSlab 为
	// 基座，本体走继承 Mesh，ghost 按整表拼池内件。
	// 状态灯不在表内（状态件，预览不显灯色）。
	static const TArray<FLDPreviewPartLayout> Layouts = []()
	{
		TArray<FLDPreviewPartLayout> Table;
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
		// 石基座约 200x200x14cm，座心高 7cm
		Add(TEXT("BaseSlab"), FVector(0.f, 0.f, 7.f),
			FVector(2.0f, 2.0f, 0.14f));
		// 塔架四腿约 12x12x300cm，底距 ±70cm 向内收分
		// （Pitch/Roll 各约 6 度，腿顶约 ±40cm）
		Add(TEXT("LegFL"), FVector(55.f, 55.f, 160.f),
			FVector(0.12f, 0.12f, 3.0f), FRotator(6.f, 0.f, -6.f));
		Add(TEXT("LegFR"), FVector(55.f, -55.f, 160.f),
			FVector(0.12f, 0.12f, 3.0f), FRotator(6.f, 0.f, 6.f));
		Add(TEXT("LegBL"), FVector(-55.f, 55.f, 160.f),
			FVector(0.12f, 0.12f, 3.0f), FRotator(-6.f, 0.f, -6.f));
		Add(TEXT("LegBR"), FVector(-55.f, -55.f, 160.f),
			FVector(0.12f, 0.12f, 3.0f), FRotator(-6.f, 0.f, 6.f));
		// 横撑两层：下层高 110cm、上层高 240cm，四面横木
		Add(TEXT("BraceLowF"), FVector(62.f, 0.f, 110.f),
			FVector(0.08f, 1.32f, 0.08f));
		Add(TEXT("BraceLowB"), FVector(-62.f, 0.f, 110.f),
			FVector(0.08f, 1.32f, 0.08f));
		Add(TEXT("BraceLowL"), FVector(0.f, 62.f, 110.f),
			FVector(1.32f, 0.08f, 0.08f));
		Add(TEXT("BraceLowR"), FVector(0.f, -62.f, 110.f),
			FVector(1.32f, 0.08f, 0.08f));
		Add(TEXT("BraceHighF"), FVector(46.f, 0.f, 240.f),
			FVector(0.08f, 1.0f, 0.08f));
		Add(TEXT("BraceHighB"), FVector(-46.f, 0.f, 240.f),
			FVector(0.08f, 1.0f, 0.08f));
		Add(TEXT("BraceHighL"), FVector(0.f, 46.f, 240.f),
			FVector(1.0f, 0.08f, 0.08f));
		Add(TEXT("BraceHighR"), FVector(0.f, -46.f, 240.f),
			FVector(1.0f, 0.08f, 0.08f));
		// 设备箱约 70x56x90cm 立于塔前（收发机仓，交互锚点）
		Add(TEXT("EquipmentBox"), FVector(78.f, 0.f, 59.f),
			FVector(0.7f, 0.56f, 0.9f));
		// 桅杆约 9x9x260cm 自塔顶平台升至约 540cm
		Add(TEXT("Mast"), FVector(0.f, 0.f, 410.f),
			FVector(0.09f, 0.09f, 2.6f));
		// 天线横杆两根（顶 520cm 长 110、中 450cm 长 84）
		Add(TEXT("AntennaBarTop"), FVector(0.f, 0.f, 520.f),
			FVector(0.06f, 1.1f, 0.06f));
		Add(TEXT("AntennaBarMid"), FVector(0.f, 0.f, 450.f),
			FVector(0.06f, 0.84f, 0.06f));
		// 碟形天线约 64x64x8cm 薄板斜置塔身正面（朝天收发）
		Add(TEXT("Dish"), FVector(38.f, 0.f, 330.f),
			FVector(0.08f, 0.64f, 0.64f), FRotator(-32.f, 0.f, 0.f));
		return Table;
	}();
	return Layouts;
}

ALDRadioTower::ALDRadioTower()
{
	PrimaryActorTick.bCanEverTick = false; // 手机架构：无 Tick，状态惰性判定

	CostResource = TEXT("Plank");
	CostAmount = 10;
	MaxHealth = BuildMaxHealth;
	Health = MaxHealth;

	if (Mesh)
	{
		Mesh->SetCollisionEnabled(ECollisionEnabled::NoCollision);
		Mesh->SetCastShadow(false);
	}
	// 拼装件走共享布局表（与 ghost 实形同表）：BaseSlab 落
	// 继承 Mesh，其余进 AssemblyParts（同染坊口径）
	for (const FLDPreviewPartLayout& Layout : GetPlaceholderPartLayouts())
	{
		if (Layout.PartName == FName(TEXT("BaseSlab")))
		{
			if (Mesh)
			{
				Mesh->SetRelativeLocation(Layout.Location);
				Mesh->SetRelativeScale3D(Layout.Scale);
				Mesh->SetRelativeRotation(Layout.Rotation);
			}
			continue;
		}
		UStaticMeshComponent* Part =
			CreateDefaultSubobject<UStaticMeshComponent>(*Layout.PartName.ToString());
		Part->SetupAttachment(RootComponent);
		Part->SetRelativeLocation(Layout.Location);
		Part->SetRelativeScale3D(Layout.Scale);
		Part->SetRelativeRotation(Layout.Rotation);
		Part->SetCollisionEnabled(ECollisionEnabled::NoCollision);
		Part->SetCastShadow(false);
		AssemblyParts.Add(Part);
	}
	AssemblyTintMaterials.SetNum(AssemblyParts.Num());

	StatusLampMesh = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("StatusLampMesh"));
	StatusLampMesh->SetupAttachment(RootComponent);
	StatusLampMesh->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	StatusLampMesh->SetCastShadow(false);
	StatusLampMesh->SetMobility(EComponentMobility::Movable);

	HitBox = CreateDefaultSubobject<UBoxComponent>(TEXT("HitBox"));
	HitBox->SetupAttachment(RootComponent);
	// 整塔约 200cm 见方、桅杆顶约 540cm：盒体罩塔架到天线
	// 供射线命中与防穿塔，不挡感染者/战斗射线（不是掩体，
	// 同气象站口径，只多挡 Pawn）
	HitBox->InitBoxExtent(FVector(80.f, 80.f, 270.f));
	HitBox->SetRelativeLocation(FVector(0.f, 0.f, 270.f));
	HitBox->SetCollisionEnabled(ECollisionEnabled::QueryOnly);
	HitBox->SetCollisionObjectType(ECC_WorldStatic);
	HitBox->SetCollisionResponseToAllChannels(ECR_Ignore);
	HitBox->SetCollisionResponseToChannel(ECC_Visibility, ECR_Block);
	HitBox->SetCollisionResponseToChannel(ECC_Pawn, ECR_Block);
}

void ALDRadioTower::BeginPlay()
{
	Super::BeginPlay();
	if (TowerId.IsNone())
	{
		const FVector Loc = GetActorLocation();
		TowerId = FName(*FString::Printf(TEXT("RadioTower_Built_%d_%d"),
			FMath::RoundToInt(Loc.X / 10.f), FMath::RoundToInt(Loc.Y / 10.f)));
	}
	bEnabled = true; // 新塔开机起步（读档 ImportState 覆盖）
	EnsureAssemblyVisuals();
	// 立即尝试并网（发电机已在场时注册 30W；不在场等建成/
	// 交互/档位注入时点补，见类注释）。基线不广播：建成/
	// 读档时点的档位注入归集成线，避免与主角预报组件就绪
	// 时机打架（同气象站口径）；通电回调若在注册时同步翻转，
	// NotifyOperationalIfChanged 会广播一次，注入同值无副作用。
	SyncPowerRegistration();
	bLastOperational = IsOperational();
	RefreshVisual();
}

void ALDRadioTower::EndPlay(const EEndPlayReason::Type EndPlayReason)
{
	bEndingPlay = true;
	UnregisterPower(); // 拆除/重建退出电力账面（恒等口径）
	Super::EndPlay(EndPlayReason);
}

int32 ALDRadioTower::CountRadioTowers(const UObject* WorldContext)
{
	if (!WorldContext || !WorldContext->GetWorld())
	{
		return 0;
	}
	TArray<AActor*> Towers;
	UGameplayStatics::GetAllActorsOfClass(WorldContext,
		ALDRadioTower::StaticClass(), Towers);
	int32 Count = 0;
	for (const AActor* Actor : Towers)
	{
		if (Actor && !Actor->IsActorBeingDestroyed()) ++Count;
	}
	return Count;
}

bool ALDRadioTower::CanBuildRadioTower(const UObject* WorldContext)
{
	return CountRadioTowers(WorldContext) <= 0;
}

ALDRadioTower* ALDRadioTower::FindRadioTower(const UObject* WorldContext)
{
	if (!WorldContext || !WorldContext->GetWorld())
	{
		return nullptr;
	}
	TArray<AActor*> Towers;
	UGameplayStatics::GetAllActorsOfClass(WorldContext,
		ALDRadioTower::StaticClass(), Towers);
	for (AActor* Actor : Towers)
	{
		if (Actor && !Actor->IsActorBeingDestroyed())
		{
			return Cast<ALDRadioTower>(Actor);
		}
	}
	return nullptr;
}

bool ALDRadioTower::IsCampRadioTowerOperational(const UObject* WorldContext)
{
	ALDRadioTower* Tower = FindRadioTower(WorldContext);
	if (!Tower)
	{
		return false;
	}
	Tower->RefreshOperationalNow(); // 惰性补并网/注销后判定
	return Tower->IsOperational();
}

ELDForecastAccuracyTier ALDRadioTower::ResolveCampAccuracyTier(
	const UObject* WorldContext)
{
	// 气象站单完好 = Standard（其 Resolve 只发放 Standard/
	// Rough）；双完好升 Precise；只有信号塔不升档
	const bool bStationOperational =
		ALDWeatherStation::ResolveCampAccuracyTier(WorldContext)
		== ELDForecastAccuracyTier::Standard;
	if (!bStationOperational)
	{
		return ELDForecastAccuracyTier::Rough;
	}
	return IsCampRadioTowerOperational(WorldContext)
		? ELDForecastAccuracyTier::Precise
		: ELDForecastAccuracyTier::Standard;
}

bool ALDRadioTower::IsBroken() const
{
	return Health <= FMath::Clamp(BrokenHealthFraction, 0.f, 1.f)
		* FMath::Max(MaxHealth, 1.f);
}

bool ALDRadioTower::IsLinkedToGenerator() const
{
	const ALDGenerator* Generator = LinkedGenerator.Get();
	return Generator && Generator->IsConsumerRegistered(
		const_cast<ALDRadioTower*>(this));
}

void ALDRadioTower::SyncPowerRegistration()
{
	if (bEndingPlay || !bEnabled || IsBroken())
	{
		UnregisterPower(); // 停机/破损退出账面（恒等口径）
		return;
	}
	if (!IsLinkedToGenerator())
	{
		TryLinkToNearestGenerator();
	}
}

bool ALDRadioTower::LinkToGenerator(ALDGenerator* Generator)
{
	if (!Generator || bEndingPlay || !bEnabled || IsBroken())
	{
		return false;
	}
	if (LinkedGenerator.Get() == Generator
		&& Generator->IsConsumerRegistered(this))
	{
		return true;
	}
	UnregisterPower();
	LinkedGenerator = Generator;
	if (!Generator->RegisterConsumer(this))
	{
		LinkedGenerator.Reset();
		bPowered = false;
		return false;
	}
	return true;
}

bool ALDRadioTower::TryLinkToNearestGenerator()
{
	if (bEndingPlay || !bEnabled || IsBroken())
	{
		return false;
	}
	if (ALDGenerator* Current = LinkedGenerator.Get())
	{
		if (Current->IsConsumerRegistered(this))
		{
			return true; // 已并网不换台
		}
		LinkedGenerator.Reset();
		bPowered = false;
	}
	TArray<AActor*> GeneratorActors;
	UGameplayStatics::GetAllActorsOfClass(this,
		ALDGenerator::StaticClass(), GeneratorActors);
	ALDGenerator* Nearest = nullptr;
	float NearestDistSq = FMath::Square(FMath::Max(LinkSearchRadius, 0.f));
	for (AActor* Actor : GeneratorActors)
	{
		ALDGenerator* Generator = Cast<ALDGenerator>(Actor);
		if (!Generator || Generator->IsActorBeingDestroyed())
		{
			continue;
		}
		const float DistSq = FVector::DistSquared2D(
			Generator->GetActorLocation(), GetActorLocation());
		if (DistSq <= NearestDistSq)
		{
			NearestDistSq = DistSq;
			Nearest = Generator;
		}
	}
	if (!Nearest)
	{
		return false; // 附近无发电机：既有时点再重试（无 Tick）
	}
	return LinkToGenerator(Nearest);
}

void ALDRadioTower::UnregisterPower()
{
	if (ALDGenerator* Generator = LinkedGenerator.Get())
	{
		LinkedGenerator.Reset();
		Generator->UnregisterConsumer(this); // 断电回调清 bPowered
	}
	bPowered = false;
}

void ALDRadioTower::OnPowerSupplyChanged(bool bNewPowered)
{
	bPowered = bNewPowered;
	if (bEndingPlay)
	{
		return;
	}
	RefreshVisual();
	NotifyOperationalIfChanged();
}

void ALDRadioTower::OnPowerSourceLost()
{
	LinkedGenerator.Reset();
	bPowered = false;
	if (bEndingPlay)
	{
		return;
	}
	// 不在回调里立即重连（发电机销毁迭代中，同灌溉口径）；
	// 下一既有时点 RefreshOperationalNow 找其他台
	RefreshVisual();
	NotifyOperationalIfChanged();
}

bool ALDRadioTower::Interact(AActor* Interactor)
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
		return false;
	}
	RefreshOperationalNow(); // 玩家已在跟前，补并网/状态灯对齐
	if (IsBroken())
	{
		if (OnRepairRequested.IsBound())
		{
			LastInteractFeedback = FText::FromString(
				TEXT("信号塔破损，正在修理…"));
			OnRepairRequested.Broadcast(this, Who);
			return true;
		}
		LastInteractFeedback = FText::FromString(
			TEXT("信号塔破损停机，先修理（修理入口未接通）"));
		return false;
	}
	if (OnStatusViewRequested.IsBound())
	{
		const FText Summary = GetStatusSummary();
		LastInteractFeedback = Summary;
		OnStatusViewRequested.Broadcast(this, Who, Summary);
		return true;
	}
	LastInteractFeedback = FText::FromString(
		TEXT("信号塔状态查看入口未接通"));
	return false;
}

FText ALDRadioTower::GetInteractPrompt() const
{
	if (IsBroken())
	{
		return FText::FromString(TEXT("修理信号塔（破损停机）"));
	}
	if (!bEnabled)
	{
		return FText::FromString(TEXT("查看信号塔状态（已关机）"));
	}
	if (!bPowered)
	{
		return FText::FromString(TEXT("查看信号塔状态（未通电）"));
	}
	return FText::FromString(TEXT("查看信号塔状态（运行中）"));
}

FText ALDRadioTower::GetStatusSummary() const
{
	if (IsBroken())
	{
		return FText::FromString(
			TEXT("信号塔：破损停机，预报精度与求救奖励加成失效（修理后恢复）"));
	}
	if (!bEnabled)
	{
		return FText::FromString(
			TEXT("信号塔：已关机（不耗电），预报精度与求救奖励加成失效"));
	}
	if (!bPowered)
	{
		return FText::Format(
			FText::FromString(TEXT("信号塔：未通电（需发电机供电 {0}W），加成未生效")),
			FText::AsNumber(FMath::RoundToInt(FMath::Max(PowerDrawWatts, 0.f))));
	}
	// 运行中：报当刻真实档位（无气象站时预报仍粗略，如实说）
	const ELDForecastAccuracyTier Tier = ResolveCampAccuracyTier(this);
	const TCHAR* TierText = Tier == ELDForecastAccuracyTier::Precise
		? TEXT("天气预报精确精度")
		: TEXT("天气预报待气象站完好后升精确精度");
	return FText::Format(
		FText::FromString(TEXT("信号塔：运行中（耗电 {0}W）· {1} · 无线电求救奖励 +50%")),
		FText::AsNumber(FMath::RoundToInt(FMath::Max(PowerDrawWatts, 0.f))),
		FText::FromString(TierText));
}

void ALDRadioTower::SetTowerEnabled(bool bInEnabled)
{
	if (bEnabled == bInEnabled)
	{
		return;
	}
	bEnabled = bInEnabled;
	RefreshOperationalNow();
	ULDSaveSubsystem::MarkDirty(this);
}

void ALDRadioTower::RefreshOperationalNow()
{
	SyncPowerRegistration();
	RefreshVisual();
	NotifyOperationalIfChanged();
}

float ALDRadioTower::RepairTower(float Amount)
{
	if (Amount <= 0.f || Health >= MaxHealth)
	{
		return 0.f;
	}
	const float Before = Health;
	Health = FMath::Clamp(Health + Amount, 0.f, FMath::Max(MaxHealth, 1.f));
	RefreshOperationalNow(); // 修回破损线以上重新注册电力
	if (Health != Before)
	{
		ULDSaveSubsystem::MarkDirty(this);
	}
	return Health - Before;
}

void ALDRadioTower::SyncDurability(float NewHealth, float NewMaxHealth)
{
	if (NewMaxHealth > 0.f)
	{
		MaxHealth = FMath::Max(MaxHealth, NewMaxHealth);
	}
	Health = FMath::Clamp(NewHealth, 0.f, FMath::Max(MaxHealth, 1.f));
	RefreshOperationalNow();
}

FLDRadioTowerSaveData ALDRadioTower::ExportState() const
{
	FLDRadioTowerSaveData Data;
	Data.TowerId = TowerId;
	Data.Location = GetActorLocation();
	Data.Health = Health;
	Data.bEnabled = bEnabled;
	return Data;
}

void ALDRadioTower::ImportState(const FLDRadioTowerSaveData& Data)
{
	if (!Data.Location.IsNearlyZero()
		&& FVector::Dist2D(Data.Location, GetActorLocation()) > 300.f)
	{
		UE_LOG(LogLDRadioTower, Warning,
			TEXT("[LastDawn][RadioTower] ImportState 落点偏差过大（存档 %s / 当前 %s），按 TowerId 对号仍恢复开关"),
			*Data.Location.ToCompactString(),
			*GetActorLocation().ToCompactString());
	}
	if (Data.Health >= 0.f)
	{
		Health = FMath::Clamp(Data.Health, 0.f, FMath::Max(MaxHealth, 1.f));
	}
	bEnabled = Data.bEnabled;
	SyncPowerRegistration();
	RefreshVisual();
	NotifyOperationalIfChanged(/*bForceBroadcast=*/true);
}

void ALDRadioTower::NotifyOperationalIfChanged(bool bForceBroadcast)
{
	const bool bOperational = IsOperational();
	if (bForceBroadcast || bOperational != bLastOperational)
	{
		bLastOperational = bOperational;
		OnOperationalChanged.Broadcast(this, bOperational);
	}
}

void ALDRadioTower::EnsureAssemblyVisuals()
{
	UStaticMesh* Cube = LoadObject<UStaticMesh>(
		nullptr, TEXT("/Engine/BasicShapes/Cube.Cube"));
	UStaticMesh* Sphere = LoadObject<UStaticMesh>(
		nullptr, TEXT("/Engine/BasicShapes/Sphere.Sphere"));
	if (Cube && Mesh && !Mesh->GetStaticMesh())
	{
		Mesh->SetStaticMesh(Cube);
		ApplyPlaceholderTint(BodyTintMaterial, Mesh, BaseColor());
	}
	if (Cube)
	{
		int32 AssemblyIndex = 0;
		for (const FLDPreviewPartLayout& Layout : GetPlaceholderPartLayouts())
		{
			if (Layout.PartName == FName(TEXT("BaseSlab")))
			{
				continue;
			}
			if (!AssemblyParts.IsValidIndex(AssemblyIndex))
			{
				break;
			}
			UStaticMeshComponent* Part = AssemblyParts[AssemblyIndex];
			if (Part && !Part->GetStaticMesh())
			{
				Part->SetStaticMesh(Cube);
				ApplyPlaceholderTint(AssemblyTintMaterials[AssemblyIndex],
					Part, ColorForPart(Layout.PartName));
			}
			++AssemblyIndex;
		}
	}
	if (Sphere && StatusLampMesh && !StatusLampMesh->GetStaticMesh())
	{
		StatusLampMesh->SetStaticMesh(Sphere);
		// 状态灯约 10cm 小球，设备箱正面（箱正面 X=113）
		StatusLampMesh->SetRelativeScale3D(FVector(0.1f, 0.1f, 0.1f));
		StatusLampMesh->SetRelativeLocation(FVector(115.f, 0.f, 88.f));
		bStatusLampPlaceholder = true;
		ApplyPlaceholderTint(StatusLampTintMaterial, StatusLampMesh,
			IsOperational() ? LampOperationalColor() : LampDownColor());
	}
}

void ALDRadioTower::RefreshVisual()
{
	if (bStatusLampPlaceholder && StatusLampMesh)
	{
		ApplyPlaceholderTint(StatusLampTintMaterial, StatusLampMesh,
			IsOperational() ? LampOperationalColor() : LampDownColor());
	}
}

void ALDRadioTower::ApplyPlaceholderTint(UMaterialInstanceDynamic*& Mid,
	UStaticMeshComponent* MeshComp, const FLinearColor& Color)
{
	if (!MeshComp)
	{
		return;
	}
	if (!Mid)
	{
		Mid = MeshComp->CreateDynamicMaterialInstance(0);
	}
	if (Mid)
	{
		Mid->SetVectorParameterValue(TEXT("Color"), Color);
		Mid->SetVectorParameterValue(TEXT("BaseColor"), Color);
		Mid->SetVectorParameterValue(TEXT("Tint"), Color);
	}
}

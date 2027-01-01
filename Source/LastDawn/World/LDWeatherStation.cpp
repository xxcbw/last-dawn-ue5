#include "World/LDWeatherStation.h"
#include "Components/BoxComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/StaticMesh.h"
#include "Engine/World.h"
#include "GameFramework/Pawn.h"
#include "Kismet/GameplayStatics.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "Systems/LDSaveSubsystem.h"

DEFINE_LOG_CATEGORY_STATIC(LogLDWeatherStation, Log, All);

const FName ALDWeatherStation::BuildPieceId = TEXT("WeatherStation");

namespace
{
// 占位拼装色（灰黄锈色低饱和末世色，绝不白膜；FColor 为 sRGB，
// 构造 FLinearColor 时转线性，与温室/发酵桶占位色同口径）。
// 正式百叶箱网格不染色，拼装件是常驻件恒染色。
FLinearColor BodyPlaceholderColor() { return FLinearColor(FColor(168, 156, 132)); } // 灰黄旧漆百叶箱
FLinearColor LouverColor() { return FLinearColor(FColor(138, 126, 104)); }          // 百叶条暗一档
FLinearColor StandWoodColor() { return FLinearColor(FColor(110, 88, 60)); }        // 支架旧木
FLinearColor SensorBoxColor() { return FLinearColor(FColor(122, 84, 56)); }        // 传感盒锈褐
FLinearColor MastColor() { return FLinearColor(FColor(96, 92, 84)); }              // 桅杆灰铁
FLinearColor WindCupColor() { return FLinearColor(FColor(150, 138, 112)); }        // 风速杯褪色灰黄
FLinearColor LampOperationalColor() { return FLinearColor(FColor(112, 128, 72)); } // 完好开机橄榄绿
FLinearColor LampDownColor() { return FLinearColor(FColor(148, 76, 52)); }         // 破损/关机锈红
} // namespace

TArray<FLDItemAmount> ALDWeatherStation::BuildCosts()
{
	// 木板做百叶箱+支架、废铁做桅杆/风速杯/天线、电子元件
	// 作传感核心（2027-01-01 电子元件批：物品表已新增
	// ElectronicParts，替代此前暂用的激光指示器，理由见
	// 头文件类注释；建造表行引用本表、修理同公式自动跟随）
	return {
		FLDItemAmount(TEXT("Plank"), 8),
		FLDItemAmount(TEXT("Scrap"), 6),
		FLDItemAmount(TEXT("ElectronicParts"), 1),
	};
}

ALDWeatherStation::ALDWeatherStation()
{
	PrimaryActorTick.bCanEverTick = false; // 手机架构：无 Tick，状态惰性判定

	// 旧单资源放置路径（ALDBuildPiece::TryPlace）的造价兜底；
	// 正式造价在建造构件表 WeatherStation 行（BuildCosts）
	CostResource = TEXT("Plank");
	CostAmount = 8;
	MaxHealth = BuildMaxHealth;
	Health = MaxHealth;

	// 百叶箱走继承的 Mesh 组件（建造 ghost 预览/占位盒口径
	// 与之对齐）；本类无碰撞，交互与防穿靠 HitBox（同发酵桶
	// 口径：正式网格简单碰撞不可靠，不靠它挡射线）
	if (Mesh)
	{
		Mesh->SetCollisionEnabled(ECollisionEnabled::NoCollision);
		Mesh->SetCastShadow(false); // 默认均衡档阴影预算留给建筑/角色
	}

	auto MakeAssemblyMesh = [this](const TCHAR* Name) -> UStaticMeshComponent*
	{
		UStaticMeshComponent* Comp =
			CreateDefaultSubobject<UStaticMeshComponent>(Name);
		Comp->SetupAttachment(RootComponent);
		Comp->SetCollisionEnabled(ECollisionEnabled::NoCollision);
		Comp->SetCastShadow(false);
		Comp->SetMobility(EComponentMobility::Movable); // 同发酵桶口径：随建造落点移动，运行时不逐帧动
		return Comp;
	};
	LouverMeshA = MakeAssemblyMesh(TEXT("LouverMeshA"));
	LouverMeshB = MakeAssemblyMesh(TEXT("LouverMeshB"));
	LouverMeshC = MakeAssemblyMesh(TEXT("LouverMeshC"));
	StandPostMeshA = MakeAssemblyMesh(TEXT("StandPostMeshA"));
	StandPostMeshB = MakeAssemblyMesh(TEXT("StandPostMeshB"));
	CrossBraceMesh = MakeAssemblyMesh(TEXT("CrossBraceMesh"));
	SensorBoxMesh = MakeAssemblyMesh(TEXT("SensorBoxMesh"));
	MastMesh = MakeAssemblyMesh(TEXT("MastMesh"));
	AntennaBarMesh = MakeAssemblyMesh(TEXT("AntennaBarMesh"));
	CupArmMesh = MakeAssemblyMesh(TEXT("CupArmMesh"));
	WindCupMeshA = MakeAssemblyMesh(TEXT("WindCupMeshA"));
	WindCupMeshB = MakeAssemblyMesh(TEXT("WindCupMeshB"));
	WindCupMeshC = MakeAssemblyMesh(TEXT("WindCupMeshC"));
	StatusLampMesh = MakeAssemblyMesh(TEXT("StatusLampMesh"));

	HitBox = CreateDefaultSubobject<UBoxComponent>(TEXT("HitBox"));
	HitBox->SetupAttachment(RootComponent);
	// 整站约 110cm 宽、桅杆顶约 330cm 高：盒体罩住支架到
	// 天线供射线命中与防穿站，不挡感染者/战斗射线（气象站
	// 不是掩体，与发酵桶同口径，只多挡 Pawn 防玩家站进支架）
	HitBox->InitBoxExtent(FVector(55.f, 55.f, 165.f));
	HitBox->SetRelativeLocation(FVector(0.f, 0.f, 165.f));
	HitBox->SetCollisionEnabled(ECollisionEnabled::QueryOnly);
	HitBox->SetCollisionObjectType(ECC_WorldStatic);
	HitBox->SetCollisionResponseToAllChannels(ECR_Ignore);
	HitBox->SetCollisionResponseToChannel(ECC_Visibility, ECR_Block);
	HitBox->SetCollisionResponseToChannel(ECC_Pawn, ECR_Block);
}

void ALDWeatherStation::BeginPlay()
{
	Super::BeginPlay();
	if (StationId.IsNone())
	{
		// 自建件/手工摆放没填 Id：按落点坐标派生（10cm 粒度，
		// 建造吸附 300cm 网格下同点叠放才会撞，见存档结构注释）
		const FVector Loc = GetActorLocation();
		StationId = FName(*FString::Printf(TEXT("WeatherStation_Built_%d_%d"),
			FMath::RoundToInt(Loc.X / 10.f), FMath::RoundToInt(Loc.Y / 10.f)));
	}
	// 新站开机完好起步（读档后以存档为准 ImportState 覆盖；
	// 存档合并说明见存档结构注释，合并前开关读档回开机为
	// 已知缺口，耐久随建造记录走不受影响）
	bEnabled = true;
	ResolveBodyVisual();
	EnsureAssemblyVisuals();
	// 基线对齐不广播：建成/预置入场时的档位注入归集成线
	// （建成回调/读档恢复后统一注入，见 Docs §6），此处广播
	// 会与集成线注入重复且时机早于主角预报组件就绪
	bLastOperational = IsOperational();
	RefreshVisual();
}

int32 ALDWeatherStation::CountWeatherStations(const UObject* WorldContext)
{
	if (!WorldContext || !WorldContext->GetWorld())
	{
		return 0;
	}
	TArray<AActor*> Stations;
	UGameplayStatics::GetAllActorsOfClass(WorldContext,
		ALDWeatherStation::StaticClass(), Stations);
	// 拆除/读档重建同帧 Destroy 的旧座仍会被扫到（延迟销毁）：
	// 不计数，否则拆除后立即重建被守卫误拦、档位注入读到旧座
	int32 Count = 0;
	for (const AActor* Actor : Stations)
	{
		if (Actor && !Actor->IsActorBeingDestroyed()) ++Count;
	}
	return Count;
}

bool ALDWeatherStation::CanBuildWeatherStation(const UObject* WorldContext)
{
	// 营地至多一座：破损/关机座仍占名额（先修理或拆除，
	// 口径见头文件类注释）
	return CountWeatherStations(WorldContext) <= 0;
}

ALDWeatherStation* ALDWeatherStation::FindWeatherStation(const UObject* WorldContext)
{
	if (!WorldContext || !WorldContext->GetWorld())
	{
		return nullptr;
	}
	TArray<AActor*> Stations;
	UGameplayStatics::GetAllActorsOfClass(WorldContext,
		ALDWeatherStation::StaticClass(), Stations);
	for (AActor* Actor : Stations)
	{
		if (Actor && !Actor->IsActorBeingDestroyed())
		{
			return Cast<ALDWeatherStation>(Actor);
		}
	}
	return nullptr;
}

ELDForecastAccuracyTier ALDWeatherStation::ResolveCampAccuracyTier(
	const UObject* WorldContext)
{
	if (!WorldContext || !WorldContext->GetWorld())
	{
		return ELDForecastAccuracyTier::Rough;
	}
	TArray<AActor*> Stations;
	UGameplayStatics::GetAllActorsOfClass(WorldContext,
		ALDWeatherStation::StaticClass(), Stations);
	for (const AActor* Actor : Stations)
	{
		if (const ALDWeatherStation* Station =
			Cast<ALDWeatherStation>(Actor))
		{
			// 拆除同帧的旧座不提供档位（延迟销毁仍被扫到）
			if (!Station->IsActorBeingDestroyed()
				&& Station->IsOperational())
			{
				return ELDForecastAccuracyTier::Standard;
			}
		}
	}
	return ELDForecastAccuracyTier::Rough;
}

bool ALDWeatherStation::Interact(AActor* Interactor)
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
		return false; // 与温室/NPC Interact 同口径：距离校验在被交互方
	}
	RefreshOperationalNow(); // 玩家已在跟前，状态灯/翻转广播立即对齐
	if (IsBroken())
	{
		// 破损优先修理（同温室口径）：预报摘要在破损时只剩
		// 粗略档，单一交互键先给修理；想看粗略预报走 HUD
		// 头条小字，不占交互键
		if (OnRepairRequested.IsBound())
		{
			LastInteractFeedback = FText::FromString(
				TEXT("气象站破损，正在修理…"));
			OnRepairRequested.Broadcast(this, Who);
			return true;
		}
		LastInteractFeedback = FText::FromString(
			TEXT("气象站破损、预报精度下降，先修理（修理入口未接通）"));
		return false;
	}
	if (OnForecastViewRequested.IsBound())
	{
		const FText Summary = GetForecastSummary();
		LastInteractFeedback = Summary;
		OnForecastViewRequested.Broadcast(this, Who, Summary);
		return true;
	}
	// 无监听不假装已查看（主角 Interact 分支集成后正常玩法
	// 走不到这里；摘要数据口 GetForecastSummary 仍可直读）
	LastInteractFeedback = FText::FromString(
		TEXT("气象站预报查看入口未接通"));
	return false;
}

FText ALDWeatherStation::GetInteractPrompt() const
{
	if (IsBroken())
	{
		return FText::FromString(
			TEXT("修理气象站（破损、预报精度下降）"));
	}
	if (!bEnabled)
	{
		return FText::FromString(
			TEXT("查看天气预报（气象站已关机，粗略精度）"));
	}
	return FText::FromString(TEXT("查看天气预报（标准精度）"));
}

bool ALDWeatherStation::IsBroken() const
{
	// 惰性判定：现算 Health，外部伤害改耐久立即生效
	return Health <= FMath::Clamp(BrokenHealthFraction, 0.f, 1.f)
		* FMath::Max(MaxHealth, 1.f);
}

void ALDWeatherStation::SetStationEnabled(bool bInEnabled)
{
	if (bEnabled == bInEnabled)
	{
		return; // 重复设同值无副作用（不广播不标脏）
	}
	bEnabled = bInEnabled;
	RefreshVisual();
	NotifyOperationalIfChanged();
	ULDSaveSubsystem::MarkDirty(this);
}

void ALDWeatherStation::RefreshOperationalNow()
{
	RefreshVisual();
	NotifyOperationalIfChanged();
}

float ALDWeatherStation::RepairStation(float Amount)
{
	if (Amount <= 0.f || Health >= MaxHealth)
	{
		return 0.f;
	}
	const float Before = Health;
	Health = FMath::Clamp(Health + Amount, 0.f, FMath::Max(MaxHealth, 1.f));
	RefreshVisual();
	NotifyOperationalIfChanged(); // 修回破损线以上即广播恢复
	if (Health != Before)
	{
		ULDSaveSubsystem::MarkDirty(this);
	}
	return Health - Before;
}

ULDWeatherForecastComponent* ALDWeatherStation::ResolveForecastComponent() const
{
	// 现查不缓存（同温室现查季节组件口径）：主角重生换组件
	// 自动跟上，找不到返回 nullptr 由摘要口如实说明
	if (APawn* Pawn = UGameplayStatics::GetPlayerPawn(this, 0))
	{
		return Pawn->FindComponentByClass<ULDWeatherForecastComponent>();
	}
	return nullptr;
}

FText ALDWeatherStation::MakeStatusLine() const
{
	if (IsBroken())
	{
		return FText::FromString(
			TEXT("气象站：破损停机，预报粗略精度（修理后恢复标准精度）"));
	}
	if (!bEnabled)
	{
		return FText::FromString(
			TEXT("气象站：已关机，预报粗略精度（开机后恢复标准精度）"));
	}
	return FText::FromString(TEXT("气象站：运行中，预报标准精度"));
}

FText ALDWeatherStation::GetForecastSummary() const
{
	const ULDWeatherForecastComponent* Forecast = ResolveForecastComponent();
	if (!Forecast)
	{
		return FText::Format(
			FText::FromString(TEXT("{0}。暂无预报（预报电台未接通）")),
			MakeStatusLine());
	}
	return FText::Format(FText::FromString(TEXT("{0}。{1}")),
		MakeStatusLine(), Forecast->GetHeadlineText());
}

FText ALDWeatherStation::GetForecastFullText() const
{
	const ULDWeatherForecastComponent* Forecast = ResolveForecastComponent();
	if (!Forecast)
	{
		return FText::Format(
			FText::FromString(TEXT("{0}\n暂无预报（预报电台未接通）")),
			MakeStatusLine());
	}
	return FText::Format(FText::FromString(TEXT("{0}\n{1}")),
		MakeStatusLine(), Forecast->GetFullForecastText());
}

FLDWeatherStationSaveData ALDWeatherStation::ExportState() const
{
	FLDWeatherStationSaveData Data;
	Data.StationId = StationId;
	Data.Location = GetActorLocation();
	Data.Health = Health;
	Data.bEnabled = bEnabled;
	return Data;
}

void ALDWeatherStation::ImportState(const FLDWeatherStationSaveData& Data)
{
	// StationId 以本台配置/派生为准不被存档覆盖；Location
	// 只校验偏差不传送（自建座位置以建造记录为准，见存档
	// 结构注释），偏差过大说明对号错位，打 Warning 不静默
	if (!Data.Location.IsNearlyZero()
		&& FVector::Dist2D(Data.Location, GetActorLocation()) > 300.f)
	{
		UE_LOG(LogLDWeatherStation, Warning,
			TEXT("[LastDawn][WeatherStation] ImportState 落点偏差过大（存档 %s / 当前 %s），按 StationId 对号仍恢复开关，请查存档收集去重"),
			*Data.Location.ToCompactString(),
			*GetActorLocation().ToCompactString());
	}
	if (Data.Health >= 0.f)
	{
		Health = FMath::Clamp(Data.Health, 0.f, FMath::Max(MaxHealth, 1.f));
	}
	bEnabled = Data.bEnabled;
	RefreshVisual();
	// 读档恢复强制广播一次对齐档位（集成线也可统一注入，
	// 注入同值无副作用；不标脏，读档本身不触发自动存）
	NotifyOperationalIfChanged(/*bForceBroadcast=*/true);
}

void ALDWeatherStation::NotifyOperationalIfChanged(bool bForceBroadcast)
{
	const bool bOperational = IsOperational();
	if (bForceBroadcast || bOperational != bLastOperational)
	{
		bLastOperational = bOperational;
		OnOperationalChanged.Broadcast(this, bOperational,
			GetForecastAccuracyTier());
	}
}

void ALDWeatherStation::ResolveBodyVisual()
{
	if (!Mesh || Mesh->GetStaticMesh())
	{
		return; // 蓝图/关卡已指定正式网格：以其为准，不覆盖不染色
	}
	// 占位百叶箱：引擎 Cube 约 70x50x60cm 箱体、箱心高
	// 150cm（支架顶托起，箱底约 120cm 与支架柱顶对齐）+
	// 灰黄旧漆染色，与拼装件组成整站，不隐形不白膜。正式
	// 网格到位后蓝图指定即走上面分支。加载失败静默（数值
	// 照常运转，拼装件仍在）。
	if (UStaticMesh* Cube = LoadObject<UStaticMesh>(
		nullptr, TEXT("/Engine/BasicShapes/Cube.Cube")))
	{
		Mesh->SetStaticMesh(Cube);
		Mesh->SetRelativeScale3D(FVector(0.7f, 0.5f, 0.6f));
		Mesh->SetRelativeLocation(FVector(0.f, 0.f, 150.f));
		ApplyPlaceholderTint(BodyTintMaterial, Mesh, BodyPlaceholderColor());
	}
}

void ALDWeatherStation::EnsureAssemblyVisuals()
{
	// 引擎基础形拼装（Cube/Cylinder/Sphere 100cm 边长，正面
	// 朝 +X）：支架双柱托百叶箱、百叶条贴箱正面、传感盒挂
	// 箱下、桅杆自箱后升起带天线横杆与风速杯。蓝图已给组件
	// 指定网格时不覆盖（只补缺失的）。加载失败静默（数值
	// 照常运转）。
	UStaticMesh* Cube = LoadObject<UStaticMesh>(
		nullptr, TEXT("/Engine/BasicShapes/Cube.Cube"));
	UStaticMesh* Cylinder = LoadObject<UStaticMesh>(
		nullptr, TEXT("/Engine/BasicShapes/Cylinder.Cylinder"));
	UStaticMesh* Sphere = LoadObject<UStaticMesh>(
		nullptr, TEXT("/Engine/BasicShapes/Sphere.Sphere"));

	auto SetupBox = [this, Cube](UStaticMeshComponent* Comp,
		const FVector& Scale, const FVector& Location,
		const FRotator& Rotation, const FLinearColor& Color,
		UMaterialInstanceDynamic*& TintMaterial)
	{
		if (Comp && !Comp->GetStaticMesh() && Cube)
		{
			Comp->SetStaticMesh(Cube);
			Comp->SetRelativeScale3D(Scale);
			Comp->SetRelativeLocation(Location);
			Comp->SetRelativeRotation(Rotation);
			ApplyPlaceholderTint(TintMaterial, Comp, Color);
		}
	};
	// 支架双柱：约 10x10x120cm，箱体两侧下方（Y=±18）
	SetupBox(StandPostMeshA, FVector(0.1f, 0.1f, 1.2f),
		FVector(0.f, 18.f, 60.f), FRotator::ZeroRotator,
		StandWoodColor(), StandPostTintMaterialA);
	SetupBox(StandPostMeshB, FVector(0.1f, 0.1f, 1.2f),
		FVector(0.f, -18.f, 60.f), FRotator::ZeroRotator,
		StandWoodColor(), StandPostTintMaterialB);
	// 横撑：双柱中段横木约 8x44x8cm
	SetupBox(CrossBraceMesh, FVector(0.08f, 0.44f, 0.08f),
		FVector(0.f, 0.f, 55.f), FRotator::ZeroRotator,
		StandWoodColor(), CrossBraceTintMaterial);
	// 百叶三条：约 6x44x8cm 薄条贴箱正面（X=36，箱正面
	// X=35）斜置，上下排布标识百叶箱
	SetupBox(LouverMeshA, FVector(0.06f, 0.44f, 0.08f),
		FVector(36.f, 0.f, 168.f), FRotator(-24.f, 0.f, 0.f),
		LouverColor(), LouverTintMaterialA);
	SetupBox(LouverMeshB, FVector(0.06f, 0.44f, 0.08f),
		FVector(36.f, 0.f, 150.f), FRotator(-24.f, 0.f, 0.f),
		LouverColor(), LouverTintMaterialB);
	SetupBox(LouverMeshC, FVector(0.06f, 0.44f, 0.08f),
		FVector(36.f, 0.f, 132.f), FRotator(-24.f, 0.f, 0.f),
		LouverColor(), LouverTintMaterialC);
	// 传感盒：约 34x30x22cm 锈盒挂箱底前部（箱底 120cm，
	// 盒心 106cm 与箱底相接）
	SetupBox(SensorBoxMesh, FVector(0.34f, 0.3f, 0.22f),
		FVector(10.f, 0.f, 106.f), FRotator::ZeroRotator,
		SensorBoxColor(), SensorBoxTintMaterial);
	// 天线横杆：桅杆顶横杆约 6x64x6cm
	SetupBox(AntennaBarMesh, FVector(0.06f, 0.64f, 0.06f),
		FVector(-28.f, 0.f, 318.f), FRotator::ZeroRotator,
		MastColor(), AntennaBarTintMaterial);
	// 风速杯横臂：桅杆中段向侧伸约 6x52x6cm（杯组在臂端）
	SetupBox(CupArmMesh, FVector(0.06f, 0.52f, 0.06f),
		FVector(-28.f, 26.f, 262.f), FRotator::ZeroRotator,
		MastColor(), CupArmTintMaterial);

	if (MastMesh && !MastMesh->GetStaticMesh() && Cylinder)
	{
		MastMesh->SetStaticMesh(Cylinder);
		// 桅杆约 7cm 直径、230cm 高，自箱后（X=-28）地面
		// 升至约 330cm（杆心 215cm，杆底 100cm 埋入支架后）
		MastMesh->SetRelativeScale3D(FVector(0.07f, 0.07f, 2.3f));
		MastMesh->SetRelativeLocation(FVector(-28.f, 0.f, 215.f));
		ApplyPlaceholderTint(MastTintMaterial, MastMesh, MastColor());
	}
	// 风速杯三杯：Sphere 压扁约 18cm 杯，绕臂端（-28,52,262）
	// 三角排布静态姿态（不旋转，见头文件手机架构）
	auto SetupCup = [this, Sphere](UStaticMeshComponent* Comp,
		const FVector& Location,
		UMaterialInstanceDynamic*& TintMaterial)
	{
		if (Comp && !Comp->GetStaticMesh() && Sphere)
		{
			Comp->SetStaticMesh(Sphere);
			Comp->SetRelativeScale3D(FVector(0.18f, 0.18f, 0.12f));
			Comp->SetRelativeLocation(Location);
			ApplyPlaceholderTint(TintMaterial, Comp, WindCupColor());
		}
	};
	SetupCup(WindCupMeshA, FVector(-14.f, 52.f, 262.f), WindCupTintMaterialA);
	SetupCup(WindCupMeshB, FVector(-35.f, 64.f, 262.f), WindCupTintMaterialB);
	SetupCup(WindCupMeshC, FVector(-35.f, 40.f, 262.f), WindCupTintMaterialC);
	if (StatusLampMesh && !StatusLampMesh->GetStaticMesh() && Sphere)
	{
		StatusLampMesh->SetStaticMesh(Sphere);
		// 状态灯约 9cm 小球，传感盒正面（盒正面 X=27）
		StatusLampMesh->SetRelativeScale3D(FVector(0.09f, 0.09f, 0.09f));
		StatusLampMesh->SetRelativeLocation(FVector(29.f, 0.f, 112.f));
		bStatusLampPlaceholder = true;
		ApplyPlaceholderTint(StatusLampTintMaterial, StatusLampMesh,
			IsOperational() ? LampOperationalColor() : LampDownColor());
	}
}

void ALDWeatherStation::RefreshVisual()
{
	if (bStatusLampPlaceholder && StatusLampMesh)
	{
		// 状态灯：完好开机橄榄绿、破损/关机锈红（只染本类
		// 占位灯，正式网格不染）
		ApplyPlaceholderTint(StatusLampTintMaterial, StatusLampMesh,
			IsOperational() ? LampOperationalColor() : LampDownColor());
	}
}

void ALDWeatherStation::ApplyPlaceholderTint(UMaterialInstanceDynamic*& Mid,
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
		// （与温室占位色同口径）
		Mid->SetVectorParameterValue(TEXT("Color"), Color);
		Mid->SetVectorParameterValue(TEXT("BaseColor"), Color);
		Mid->SetVectorParameterValue(TEXT("Tint"), Color);
	}
}

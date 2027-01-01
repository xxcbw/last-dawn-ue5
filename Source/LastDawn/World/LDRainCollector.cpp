#include "World/LDRainCollector.h"
#include "Components/BoxComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/StaticMesh.h"
#include "Engine/World.h"
#include "GameFramework/Pawn.h"
#include "Kismet/GameplayStatics.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "Systems/LDSaveSubsystem.h"
#include "TimerManager.h"
#include "World/LDWeatherSystem.h"
// FSoftObjectPath/TSoftObjectPtr 由自身头文件链传递包含（与工程内
// LDWorkbench/LDBuildingComponent 软引用用法一致）；单独 include
// UObject/SoftObjectPath.h 会触发审计白名单 WARN，故不加。

DEFINE_LOG_CATEGORY_STATIC(LogLDRainCollector, Log, All);

namespace
{
// 桶体默认网格约定路径：Kenney SurvivalKit（CC0，License.txt 在
// Content/_ThirdParty/Kenney_SurvivalKit/）barrel_open 开口桶，
// 导入后路径按 import_cc0_assets.py SOURCE_RULES 推导（与
// LDWorkbench 同口径：Models/FBX format 消毒为 Models/FBX_format、
// 连字符消毒为下划线）。资产路径须带 .资产名 后缀才能
// LoadSynchronous 解析。
TSoftObjectPtr<UStaticMesh> DefaultTankMesh()
{
	return TSoftObjectPtr<UStaticMesh>(FSoftObjectPath(TEXT(
		"/Game/Environment/Imported/Kenney_SurvivalKit/Models/FBX_format/barrel_open.barrel_open")));
}

// 占位拼装色（灰黄低饱和末世色，绝不白膜；FColor 为 sRGB，构造
// FLinearColor 时转线性，与 LDCropPlot/LDWorkbench 占位色同口径）。
// 正式桶体网格不染色，集雨盘/支腿/水面是常驻拼装件恒染色。
FLinearColor TankPlaceholderColor() { return FLinearColor(FColor(116, 88, 66)); } // 锈褐桶体
FLinearColor PanColor() { return FLinearColor(FColor(128, 96, 68)); }             // 锈铁集雨盘
FLinearColor LegColor() { return FLinearColor(FColor(104, 84, 60)); }             // 旧木支腿
FLinearColor WaterColor() { return FLinearColor(FColor(82, 100, 106)); }          // 灰蓝浑水面
} // namespace

TArray<FLDItemAmount> ALDRainCollector::BuildCosts()
{
	// 木板做支架、废铁做集雨盘面/桶箍、纤维绑扎：总量 15
	// 介于净水器（4/6/4=14）与织布机（8/4/4=16）之间——
	// 集雨盘面积大吃木板、盘面防锈吃废铁，但无滤芯/机架
	// 精密件，纤维只绑扎故少于两者。Id 实查物品表存在。
	return { FLDItemAmount(TEXT("Plank"), 6),
		FLDItemAmount(TEXT("Scrap"), 5),
		FLDItemAmount(TEXT("Fiber"), 3) };
}

const TArray<FLDPreviewPartLayout>& ALDRainCollector::GetPlaceholderPartLayouts()
{
	// 静态表只建一次：本体拼装与建造 ghost 共用。桶体约
	// 90x90x100cm、集雨盘约 170cm 见方倾斜 10 度、双支腿
	// 8x8x130cm（Cube 100cm 边长缩放口径，与
	// EnsureAssemblyVisuals/占位桶实际尺寸一致）。水面不入
	// 表（空桶无水面）。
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
		Add(TEXT("Tank"), FVector(0.f, 0.f, 50.f),
			FVector(0.9f, 0.9f, 1.0f));
		Add(TEXT("Pan"), FVector(0.f, 0.f, 128.f),
			FVector(1.7f, 1.7f, 0.06f), FRotator(10.f, 0.f, 0.f));
		Add(TEXT("LegA"), FVector(0.f, -70.f, 65.f),
			FVector(0.08f, 0.08f, 1.3f));
		Add(TEXT("LegB"), FVector(0.f, 70.f, 65.f),
			FVector(0.08f, 0.08f, 1.3f));
		return Table;
	}();
	return Layouts;
}

ALDRainCollector::ALDRainCollector()
{
	PrimaryActorTick.bCanEverTick = false; // 手机架构：低频定时器，不开 Tick

	// 旧单资源放置路径（ALDBuildPiece::TryPlace）的造价兜底；
	// 正式造价在建造构件表 RainCollector 行（木板+废铁+纤维）
	CostResource = TEXT("Plank");
	CostAmount = 6;
	MaxHealth = SuggestedMaxHealth;
	Health = MaxHealth;

	// 桶体走继承的 Mesh 组件（建造 ghost 预览/占位盒口径与之
	// 对齐）；本类无碰撞，交互与防穿靠 HitBox（同工作台口径：
	// 正式网格简单碰撞不可靠，不靠它挡射线）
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
		Comp->SetMobility(EComponentMobility::Movable); // 水面升降需 Movable
		return Comp;
	};
	PanMesh = MakeAssemblyMesh(TEXT("PanMesh"));
	WaterMesh = MakeAssemblyMesh(TEXT("WaterMesh"));
	LegMeshA = MakeAssemblyMesh(TEXT("LegMeshA"));
	LegMeshB = MakeAssemblyMesh(TEXT("LegMeshB"));

	HitBox = CreateDefaultSubobject<UBoxComponent>(TEXT("HitBox"));
	HitBox->SetupAttachment(RootComponent);
	// 桶体+集雨盘约 110cm 见方、盘高约 130cm：盒体罩住整台供
	// 射线命中与防穿桶，不挡感染者/战斗射线（收集器不是掩体，
	// 与菜园土垄/工作台同口径，只多挡 Pawn 防玩家站进桶里）
	HitBox->InitBoxExtent(FVector(55.f, 55.f, 65.f));
	HitBox->SetRelativeLocation(FVector(0.f, 0.f, 65.f));
	HitBox->SetCollisionEnabled(ECollisionEnabled::QueryOnly);
	HitBox->SetCollisionObjectType(ECC_WorldStatic);
	HitBox->SetCollisionResponseToAllChannels(ECR_Ignore);
	HitBox->SetCollisionResponseToChannel(ECC_Visibility, ECR_Block);
	HitBox->SetCollisionResponseToChannel(ECC_Pawn, ECR_Block);
}

void ALDRainCollector::BeginPlay()
{
	Super::BeginPlay();
	if (CollectorId.IsNone())
	{
		// 自建件/手工摆放没填 Id：按落点坐标派生（10cm 粒度，
		// 建造吸附 300cm 网格下同点叠放才会撞，见存档结构注释）
		const FVector Loc = GetActorLocation();
		CollectorId = FName(*FString::Printf(TEXT("RainCollector_Built_%d_%d"),
			FMath::RoundToInt(Loc.X / 10.f), FMath::RoundToInt(Loc.Y / 10.f)));
	}
	WaterUnits = FMath::Clamp(InitialWaterUnits, 0.f,
		FMath::Max(CapacityUnits, 1.f));
	RefreshPausedCache(false);
	ResolveTankVisual();
	EnsureAssemblyVisuals();
	ResolveWeather();
	RefreshVisual();
	if (UWorld* World = GetWorld())
	{
		const float Interval = FMath::Max(CheckIntervalSeconds, 1.f);
		// 首拍随机错峰：营地两台+自建件不与菜园/篝火同帧齐跳
		World->GetTimerManager().SetTimer(WaterTimer, this,
			&ALDRainCollector::WaterCheck, Interval, /*bLoop=*/true,
			/*FirstDelay=*/FMath::FRandRange(0.1f, Interval));
	}
}

void ALDRainCollector::EndPlay(const EEndPlayReason::Type EndPlayReason)
{
	GetWorldTimerManager().ClearTimer(WaterTimer);
	Super::EndPlay(EndPlayReason);
}

bool ALDRainCollector::Interact(AActor* Interactor)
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
	RefreshVisual(); // 玩家已在跟前，水面立即对齐当前蓄水
	if (GetCollectableUnits() <= 0)
	{
		return false; // 无可取浑水，状态看 GetInteractPrompt
	}
	if (OnRainCollectRequested.IsBound())
	{
		// 集成方查背包容量后回调 TryCollectWater 入包；满包容量
		// 0 则取 0 份，浑水留桶不吞（见委托注释）
		OnRainCollectRequested.Broadcast(this, Who);
		return true;
	}
	// 无监听不做免费兜底：取水必须入包，本类不碰背包（主角
	// Interact 分支已绑委托，正常玩法走不到这里）
	return false;
}

FText ALDRainCollector::GetInteractPrompt() const
{
	const int32 Collectable = GetCollectableUnits();
	const int32 Capacity = FMath::FloorToInt(FMath::Max(CapacityUnits, 1.f));
	if (IsBroken() && Collectable <= 0)
	{
		return FText::Format(
			FText::FromString(TEXT("雨水收集器破损停集水（蓄水 0/{0}，先修理）")),
			FText::AsNumber(Capacity));
	}
	if (Collectable > 0)
	{
		return FText::Format(
			FText::FromString(TEXT("取浑水 x{0}（蓄水 {1}/{2}）")),
			FText::AsNumber(Collectable), FText::AsNumber(Collectable),
			FText::AsNumber(Capacity));
	}
	return FText::Format(
		FText::FromString(TEXT("雨水收集器（蓄水 0/{0}，下雨蓄水）")),
		FText::AsNumber(Capacity));
}

int32 ALDRainCollector::TryCollectWater(int32 MaxUnits, AActor* Interactor)
{
	const int32 Taken = FMath::Min(GetCollectableUnits(), FMath::Max(MaxUnits, 0));
	if (Taken <= 0)
	{
		return 0; // 无水/满包（容量 0）：不扣蓄水，剩余留桶
	}
	const int32 OldCollectable = GetCollectableUnits();
	WaterUnits = FMath::Max(0.f, WaterUnits - static_cast<float>(Taken));
	RefreshVisual();
	NotifyLevelIfIntegerChanged(OldCollectable);
	// 取水动了背包与蓄水，标脏合并自动存（连续蓄水不标脏，
	// 口径见存档结构注释）
	ULDSaveSubsystem::MarkDirty(this);
	OnRainWaterCollected.Broadcast(this, Interactor, Taken);
	return Taken;
}

float ALDRainCollector::AddWaterUnits(float Units)
{
	if (Units <= 0.f)
	{
		return 0.f;
	}
	const int32 OldCollectable = GetCollectableUnits();
	const float Before = WaterUnits;
	WaterUnits = FMath::Clamp(WaterUnits + Units, 0.f,
		FMath::Max(CapacityUnits, 1.f));
	RefreshVisual();
	NotifyLevelIfIntegerChanged(OldCollectable);
	return WaterUnits - Before;
}

void ALDRainCollector::SimulateSeconds(float Seconds)
{
	ALDWeatherSystem* WeatherSys = ResolveWeather();
	if (!WeatherSys)
	{
		return; // 无天气系统状态未知，不猜蓄水/蒸发（同定时器口径）
	}
	const ELDWeather Current = WeatherSys->CurrentWeather;
	const float Step = FMath::Max(CheckIntervalSeconds, 1.f);
	float Remaining = FMath::Max(Seconds, 0.f);
	int32 Guard = 0;
	while (Remaining > 0.f && Guard++ < 100000)
	{
		const float Dt = FMath::Min(Step, Remaining);
		StepWater(Dt, Current == ELDWeather::Rain,
			Current == ELDWeather::DustStorm ? 2.f
			: Current == ELDWeather::Clear ? 1.f : 0.f);
		Remaining -= Dt;
	}
	RefreshVisual();
}

int32 ALDRainCollector::GetCollectableUnits() const
{
	return FMath::FloorToInt(FMath::Max(WaterUnits, 0.f));
}

float ALDRainCollector::GetFill01() const
{
	return FMath::Clamp(WaterUnits / FMath::Max(CapacityUnits, 1.f), 0.f, 1.f);
}

bool ALDRainCollector::IsRaining() const
{
	const ALDWeatherSystem* WeatherSys = Weather.Get();
	return WeatherSys && WeatherSys->CurrentWeather == ELDWeather::Rain;
}

FLDRainCollectorSaveData ALDRainCollector::ExportState() const
{
	FLDRainCollectorSaveData Data;
	Data.CollectorId = CollectorId;
	Data.WaterUnits = WaterUnits;
	Data.Location = GetActorLocation();
	Data.Rotation = GetActorRotation();
	Data.Health = Health;
	return Data;
}

void ALDRainCollector::ImportState(const FLDRainCollectorSaveData& Data)
{
	// CollectorId 以本台配置/派生为准不被存档覆盖；蓄水钳到
	// 当前容量（调参改小容量时旧档多出的水截断，不超容量）
	WaterUnits = FMath::Clamp(Data.WaterUnits, 0.f,
		FMath::Max(CapacityUnits, 1.f));
	if (Data.Health >= 0.f)
	{
		Health = FMath::Clamp(Data.Health, 0.f,
			FMath::Max(MaxHealth, 1.f));
	}
	// Location/Rotation 不传送（落点以建造重生/关卡为准），
	// 偏差超一格（300cm）只记日志供排查对号错误
	if (!Data.Location.IsNearlyZero()
		&& FVector::Dist2D(Data.Location, GetActorLocation()) > 300.f)
	{
		UE_LOG(LogLDRainCollector, Warning,
			TEXT("雨水收集器 %s 存档落点与本台偏差过大，按本台落点恢复蓄水/耐久"),
			*CollectorId.ToString());
	}
	RefreshPausedCache(false);
	RefreshVisual();
}

bool ALDRainCollector::IsBroken() const
{
	return Health <= FMath::Max(MaxHealth, 1.f)
		* FMath::Clamp(BrokenHealthFraction, 0.f, 1.f);
}

bool ALDRainCollector::RefreshPauseState()
{
	const bool bPaused = RefreshPausedCache(true);
	RefreshVisual();
	return bPaused;
}

bool ALDRainCollector::RefreshPausedCache(bool bBroadcast)
{
	const bool bPaused = IsBroken();
	if (bPaused != bPausedCached)
	{
		bPausedCached = bPaused;
		if (bBroadcast)
		{
			OnPausedChanged.Broadcast(this, bPaused);
		}
	}
	return bPaused;
}

void ALDRainCollector::WaterCheck()
{
	ALDWeatherSystem* WeatherSys = ResolveWeather();
	if (!WeatherSys)
	{
		return; // 无天气系统：不蓄水不蒸发，下拍重试解析
	}
	const ELDWeather Current = WeatherSys->CurrentWeather;
	RefreshPausedCache(true);
	StepWater(FMath::Max(CheckIntervalSeconds, 1.f),
		Current == ELDWeather::Rain,
		Current == ELDWeather::DustStorm ? 2.f
		: Current == ELDWeather::Clear ? 1.f : 0.f);
	// 视觉距离裁剪：远处只推进数值不刷水面（蓄水照常，见类
	// 注释）；玩家靠近后下一拍补刷，交互时另有强刷
	if (APawn* Pawn = UGameplayStatics::GetPlayerPawn(this, 0))
	{
		if (FVector::Dist2D(Pawn->GetActorLocation(), GetActorLocation())
			<= VisualCullDistance)
		{
			RefreshVisual();
		}
	}
}

void ALDRainCollector::StepWater(float DeltaSeconds, bool bRaining,
	float EvapRateMultiplier)
{
	if (DeltaSeconds <= 0.f)
	{
		return;
	}
	const int32 OldCollectable = GetCollectableUnits();
	// 破损停集水：盘面破裂漏水，雨天不涨（蒸发分支照常）
	if (bRaining && !IsBroken())
	{
		WaterUnits = FMath::Clamp(
			WaterUnits + DeltaSeconds / FMath::Max(FillSecondsPerUnit, 1.f),
			0.f, FMath::Max(CapacityUnits, 1.f));
	}
	else if (EvapRateMultiplier > 0.f)
	{
		WaterUnits = FMath::Clamp(
			WaterUnits - DeltaSeconds * EvapRateMultiplier
				/ FMath::Max(EvapSecondsPerUnit, 1.f),
			0.f, FMath::Max(CapacityUnits, 1.f));
	}
	NotifyLevelIfIntegerChanged(OldCollectable);
}

ALDWeatherSystem* ALDRainCollector::ResolveWeather()
{
	if (ALDWeatherSystem* Cached = Weather.Get())
	{
		return Cached;
	}
	// 只在未缓存/已失效时全图找一次（关卡天气单例）；找到后
	// 弱引用缓存，之后每拍只读枚举不扫描
	ALDWeatherSystem* Found = Cast<ALDWeatherSystem>(
		UGameplayStatics::GetActorOfClass(this, ALDWeatherSystem::StaticClass()));
	Weather = Found;
	if (!Found && !bWeatherMissingWarned)
	{
		bWeatherMissingWarned = true;
		UE_LOG(LogLDRainCollector, Warning,
			TEXT("雨水收集器 %s 找不到 ALDWeatherSystem，不蓄水也不蒸发；请确认关卡已摆天气系统（create_main_level.py 骨架自带）"),
			*GetName());
	}
	return Found;
}

void ALDRainCollector::ResolveTankVisual()
{
	if (!Mesh || Mesh->GetStaticMesh())
	{
		return; // 蓝图/关卡已指定正式网格：以其为准，不覆盖不缩放
	}
	const TSoftObjectPtr<UStaticMesh> SoftMesh =
		TankMesh.IsNull() ? DefaultTankMesh() : TankMesh;
	if (UStaticMesh* Resolved = SoftMesh.LoadSynchronous())
	{
		Mesh->SetStaticMesh(Resolved);
		// 按包围盒最大边归一化到 TargetSizeCm（不猜 FBX 导入
		// 单位，与 LDWorkbench 同口径）；底面贴地。包围盒退化
		// 时缩放回退 1。
		const FBoxSphereBounds Bounds = Resolved->GetBounds();
		const float MaxDim = Bounds.BoxExtent.GetMax() * 2.f;
		if (MaxDim > 1.f)
		{
			const float Scale = FMath::Clamp(TargetSizeCm / MaxDim, 0.01f, 50.f);
			Mesh->SetRelativeScale3D(FVector(Scale));
			Mesh->SetRelativeLocation(FVector(
				0.f, 0.f, (Bounds.BoxExtent.Z - Bounds.Origin.Z) * Scale));
		}
		return;
	}
	// 正式网格待换：软引用网格未导入/未 Cook 进包时回退占位桶
	// （引擎 Cube 拉成约 90×90×100cm）+ 锈褐染色，与集雨盘/
	// 支腿拼装成整台，不隐形不白膜；跑 import_cc0_assets.py
	// 导入 SurvivalKit 后自动走上面的正式网格分支
	UE_LOG(LogLDRainCollector, Warning,
		TEXT("雨水收集器 %s 桶体网格载入失败（%s），回退占位桶；请确认已跑 import_cc0_assets.py 导入 Kenney_SurvivalKit 且资产已 Cook 进包"),
		*GetName(), *SoftMesh.ToSoftObjectPath().ToString());
	if (UStaticMesh* Cube = LoadObject<UStaticMesh>(
		nullptr, TEXT("/Engine/BasicShapes/Cube.Cube")))
	{
		Mesh->SetStaticMesh(Cube);
		Mesh->SetRelativeScale3D(FVector(0.9f, 0.9f, 1.0f));
		Mesh->SetRelativeLocation(FVector(0.f, 0.f, 50.f));
		bTankPlaceholder = true;
		ApplyPlaceholderTint(TankTintMaterial, Mesh, TankPlaceholderColor());
	}
}

void ALDRainCollector::EnsureAssemblyVisuals()
{
	// 引擎基础形拼装（Cylinder/Cube 100cm 边长）：集雨盘压扁
	// 倾斜导水入桶、双支腿撑盘、水面圆盘随蓄水升降。蓝图已给
	// 组件指定网格时不覆盖（只补缺失的）。加载失败静默（数值
	// 照常运转，桶体仍在）。
	UStaticMesh* Cylinder = LoadObject<UStaticMesh>(
		nullptr, TEXT("/Engine/BasicShapes/Cylinder.Cylinder"));
	UStaticMesh* Cube = LoadObject<UStaticMesh>(
		nullptr, TEXT("/Engine/BasicShapes/Cube.Cube"));
	if (PanMesh && !PanMesh->GetStaticMesh() && Cylinder)
	{
		PanMesh->SetStaticMesh(Cylinder);
		// 集雨盘约 170cm 直径、6cm 厚，盘心高 128cm、倾斜 10°
		// 朝桶口导水（桶体归一化高约 110cm，盘在桶口上方）
		PanMesh->SetRelativeScale3D(FVector(1.7f, 1.7f, 0.06f));
		PanMesh->SetRelativeLocation(FVector(0.f, 0.f, 128.f));
		PanMesh->SetRelativeRotation(FRotator(10.f, 0.f, 0.f));
		ApplyPlaceholderTint(PanTintMaterial, PanMesh, PanColor());
	}
	auto SetupLeg = [this, Cube](UStaticMeshComponent* Leg, float Y,
		UMaterialInstanceDynamic*& TintMaterial)
	{
		if (Leg && !Leg->GetStaticMesh() && Cube)
		{
			Leg->SetStaticMesh(Cube);
			// 支腿约 8×8×130cm，立在集雨盘两侧边缘下方
			Leg->SetRelativeScale3D(FVector(0.08f, 0.08f, 1.3f));
			Leg->SetRelativeLocation(FVector(0.f, Y, 65.f));
			ApplyPlaceholderTint(TintMaterial, Leg, LegColor());
		}
	};
	SetupLeg(LegMeshA, -70.f, LegTintMaterialA);
	SetupLeg(LegMeshB, 70.f, LegTintMaterialB);
	if (WaterMesh && !WaterMesh->GetStaticMesh() && Cylinder)
	{
		WaterMesh->SetStaticMesh(Cylinder);
		// 水面圆盘约 72cm 直径（桶口内径近似）、3cm 厚，高度
		// 随蓄水量在 RefreshVisual 里升降
		WaterMesh->SetRelativeScale3D(FVector(0.72f, 0.72f, 0.03f));
		ApplyPlaceholderTint(WaterTintMaterial, WaterMesh, WaterColor());
	}
}

void ALDRainCollector::RefreshVisual()
{
	if (!WaterMesh)
	{
		return;
	}
	const float Fill01 = GetFill01();
	WaterMesh->SetVisibility(Fill01 > 0.02f);
	if (Fill01 > 0.02f)
	{
		// 水面高度：桶底上方 14cm（近空）到 96cm（满，桶口下
		// 方）；正式桶体高度随归一化略有出入，待真机截图微调
		WaterMesh->SetRelativeLocation(FVector(
			0.f, 0.f, FMath::Lerp(14.f, 96.f, Fill01)));
	}
}

void ALDRainCollector::NotifyLevelIfIntegerChanged(int32 OldCollectable)
{
	if (GetCollectableUnits() != OldCollectable)
	{
		// 只广播不标脏：下雨涨份标脏会让自动存高频写盘，蓄水
		// 靠下一次存档捕获当刻值（口径同菜园湿度，见存档注释）
		OnRainWaterLevelChanged.Broadcast(this, GetFill01());
	}
}

void ALDRainCollector::ApplyPlaceholderTint(UMaterialInstanceDynamic*& Mid,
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
		// （与 LDCropPlot 占位色调同口径）
		Mid->SetVectorParameterValue(TEXT("Color"), Color);
		Mid->SetVectorParameterValue(TEXT("BaseColor"), Color);
		Mid->SetVectorParameterValue(TEXT("Tint"), Color);
	}
}

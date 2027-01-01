#include "World/LDBeehive.h"
#include "Components/BoxComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/StaticMesh.h"
#include "Engine/World.h"
#include "GameFramework/Pawn.h"
#include "Kismet/GameplayStatics.h"
#include "LDSurvivalComponent.h" // 被蛰扣血入口 + ELDDamageSource
#include "Materials/MaterialInstanceDynamic.h"
#include "Systems/LDAcidRainComponent.h"
#include "Systems/LDColdSnapComponent.h"
#include "Systems/LDEquipmentComponent.h"
#include "Systems/LDSaveSubsystem.h"
#include "TimerManager.h"
#include "World/LDWeatherSystem.h"

DEFINE_LOG_CATEGORY_STATIC(LogLDBeehive, Log, All);

namespace
{
// 占位色（灰黄低饱和末世色，绝不白膜；FColor 为 sRGB，
// 构造 FLinearColor 时转线性，与晾晒架占位色同口径）。
// 正式底箱网格不染色，拼装件是常驻件恒染色。
FLinearColor LegColor() { return FLinearColor(FColor(96, 76, 54)); }        // 支架腿深木
FLinearColor BottomBoardColor() { return FLinearColor(FColor(110, 88, 62)); } // 底板旧木
FLinearColor BoxBottomColor() { return FLinearColor(FColor(128, 102, 70)); }  // 底箱木色
FLinearColor BoxMiddleColor() { return FLinearColor(FColor(138, 112, 78)); }  // 中箱略浅
FLinearColor BoxTopColor() { return FLinearColor(FColor(120, 96, 66)); }     // 顶箱略深
FLinearColor RoofColor() { return FLinearColor(FColor(92, 82, 70)); }         // 灰褐箱盖
FLinearColor EntranceColor() { return FLinearColor(FColor(38, 32, 26)); }     // 巢门深槽
FLinearColor LandingColor() { return FLinearColor(FColor(116, 92, 62)); }     // 起降板
FLinearColor HoneyIndicatorColor() { return FLinearColor(FColor(196, 144, 52)); } // 蜜脾琥珀

// 布局表件名 -> 占位色（本体染色用；ghost 统一套绿/红
// 材质不读此表）。未知件名回退底板色不崩。
FLinearColor ColorForPart(const FName& PartName)
{
	if (PartName.ToString().StartsWith(TEXT("Leg")))
	{
		return LegColor();
	}
	if (PartName == FName(TEXT("BottomBoard")))
	{
		return BottomBoardColor();
	}
	if (PartName == FName(TEXT("BoxMiddle")))
	{
		return BoxMiddleColor();
	}
	if (PartName == FName(TEXT("BoxTop")))
	{
		return BoxTopColor();
	}
	if (PartName == FName(TEXT("Roof")))
	{
		return RoofColor();
	}
	if (PartName == FName(TEXT("Entrance")))
	{
		return EntranceColor();
	}
	if (PartName == FName(TEXT("LandingBoard")))
	{
		return LandingColor();
	}
	return BottomBoardColor();
}
} // namespace

TArray<FLDItemAmount> ALDBeehive::BuildCosts()
{
	// 木板做三层叠箱+支架、纤维封缝并做引蜂草束；无废铁
	//（木作设施定位，造价高于晾晒架 4/4、低于发酵桶
	// 6/2/2 的总价）。Id 实查物品表：Plank 木板、Fiber
	// 纤维均存在。
	return { FLDItemAmount(TEXT("Plank"), 6),
		FLDItemAmount(TEXT("Fiber"), 4) };
}

const TArray<FLDPreviewPartLayout>& ALDBeehive::GetPlaceholderPartLayouts()
{
	// 静态表只建一次：本体构造与建造 ghost 共用。正面朝
	// +X（巢门/起降板在 +X 面）：四腿支架高 35cm、底板、
	// 三层叠箱各高 22cm（层间微错位显叠层）、倾斜箱盖、
	// 正面深色巢门槽、起降板。Cube 100cm 边长缩放口径。
	// BoxBottom 为底箱，本体走继承的 Mesh 组件（见构造），
	// ghost 按整表拼池内件形状一致。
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
		const FVector LegScale(0.08f, 0.08f, 0.35f);
		Add(TEXT("LegFL"), FVector(26.f, -19.f, 17.5f), LegScale);
		Add(TEXT("LegFR"), FVector(26.f, 19.f, 17.5f), LegScale);
		Add(TEXT("LegBL"), FVector(-26.f, -19.f, 17.5f), LegScale);
		Add(TEXT("LegBR"), FVector(-26.f, 19.f, 17.5f), LegScale);
		Add(TEXT("BottomBoard"), FVector(0.f, 0.f, 38.f),
			FVector(0.70f, 0.55f, 0.06f));
		// 三层叠箱：底箱顶 63、中箱 63~85、顶箱 85~107；
		// 中箱 Y 向微错 1cm、顶箱 X 向微错 -1cm，叠层可读
		Add(TEXT("BoxBottom"), FVector(0.f, 0.f, 52.f),
			FVector(0.64f, 0.50f, 0.22f));
		Add(TEXT("BoxMiddle"), FVector(0.f, 1.f, 74.f),
			FVector(0.64f, 0.50f, 0.22f));
		Add(TEXT("BoxTop"), FVector(-1.f, 0.f, 96.f),
			FVector(0.64f, 0.50f, 0.22f));
		// 箱盖薄板倾斜排水（绕 Y 轴 pitch，正面略低）
		Add(TEXT("Roof"), FVector(0.f, 0.f, 111.f),
			FVector(0.76f, 0.62f, 0.06f), FRotator(8.f, 0.f, 0.f));
		// 巢门槽：底箱正面下沿的深色横槽（蜜蜂出入口）
		Add(TEXT("Entrance"), FVector(32.5f, 0.f, 45.f),
			FVector(0.03f, 0.30f, 0.05f));
		// 起降板：巢门外伸的小平台
		Add(TEXT("LandingBoard"), FVector(43.f, 0.f, 42.f),
			FVector(0.22f, 0.40f, 0.04f));
		return Table;
	}();
	return Layouts;
}

ALDBeehive::ALDBeehive()
{
	PrimaryActorTick.bCanEverTick = false; // 手机架构：低频定时器，不开 Tick

	// 旧单资源放置路径（ALDBuildPiece::TryPlace）的造价兜底；
	// 正式造价建议 BuildCosts()（木板+纤维），集成方登记建造表
	CostResource = TEXT("Plank");
	CostAmount = 6;
	MaxHealth = SuggestedMaxHealth;
	Health = MaxHealth;

	// 底箱走继承的 Mesh 组件（建造 ghost 预览/占位盒口径
	// 与之对齐）；本类无碰撞，交互与防穿靠 HitBox（同晾晒
	// 架口径：正式网格简单碰撞不可靠，不靠它挡射线）
	if (Mesh)
	{
		Mesh->SetCollisionEnabled(ECollisionEnabled::NoCollision);
		Mesh->SetCastShadow(false); // 默认均衡档阴影预算留给建筑/角色
	}

	// 拼装件走共享布局表（与建造 ghost 实形同表，见
	// GetPlaceholderPartLayouts）：BoxBottom 落到继承的
	// Mesh（位置/缩放按布局表），其余进 AssemblyParts。
	// 蓝图指定正式底箱网格时 BeginPlay 不覆盖 Mesh。
	for (const FLDPreviewPartLayout& Layout : GetPlaceholderPartLayouts())
	{
		if (Layout.PartName == FName(TEXT("BoxBottom")))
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
		Part->SetCollisionEnabled(ECollisionEnabled::NoCollision); // 碰撞归 HitBox
		Part->SetCastShadow(false);
		AssemblyParts.Add(Part);
	}
	AssemblyTintMaterials.SetNum(AssemblyParts.Num());

	// 蜜脾指示块：箱侧（+Y 面）琥珀小块，有蜂蜜存货才显；
	// 不在 ghost 布局表内（空箱预览无蜜，与实放一致）
	HoneyIndicatorMesh =
		CreateDefaultSubobject<UStaticMeshComponent>(TEXT("HoneyIndicatorMesh"));
	HoneyIndicatorMesh->SetupAttachment(RootComponent);
	HoneyIndicatorMesh->SetRelativeLocation(FVector(0.f, 26.f, 74.f));
	HoneyIndicatorMesh->SetRelativeScale3D(FVector(0.30f, 0.03f, 0.14f));
	HoneyIndicatorMesh->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	HoneyIndicatorMesh->SetCastShadow(false);
	HoneyIndicatorMesh->SetMobility(EComponentMobility::Movable); // 显隐需 Movable
	HoneyIndicatorMesh->SetVisibility(false);

	HitBox = CreateDefaultSubobject<UBoxComponent>(TEXT("HitBox"));
	HitBox->SetupAttachment(RootComponent);
	// 箱体约深 70cm（X，含起降板）、宽 55cm（Y）、高 115cm：
	// 盒体罩住整箱供射线命中与防穿箱，不挡感染者/战斗射线
	//（蜂箱不是掩体，与晾晒架同口径，只多挡 Pawn）
	HitBox->InitBoxExtent(FVector(38.f, 30.f, 58.f));
	HitBox->SetRelativeLocation(FVector(4.f, 0.f, 58.f));
	HitBox->SetCollisionEnabled(ECollisionEnabled::QueryOnly);
	HitBox->SetCollisionObjectType(ECC_WorldStatic);
	HitBox->SetCollisionResponseToAllChannels(ECR_Ignore);
	HitBox->SetCollisionResponseToChannel(ECC_Visibility, ECR_Block);
	HitBox->SetCollisionResponseToChannel(ECC_Pawn, ECR_Block);
}

void ALDBeehive::BeginPlay()
{
	Super::BeginPlay();
	if (HiveId.IsNone())
	{
		// 自建件/手工摆放没填 Id：按落点坐标派生（10cm 粒度，
		// 建造吸附 300cm 网格下同点叠放才会撞，见存档注释）
		const FVector Loc = GetActorLocation();
		HiveId = FName(*FString::Printf(TEXT("Beehive_Built_%d_%d"),
			FMath::RoundToInt(Loc.X / 10.f), FMath::RoundToInt(Loc.Y / 10.f)));
	}
	// 预置蜂群/存货直接落状态不广播事件（开局摆景不该触发
	// 任务/音效监听，同围栏预置畜群口径）；读档后以存档
	// 为准 ImportState 覆盖。预置蜂群视为已安家完成。
	bHasColony = bInitialColony;
	SettlingSecondsRemaining = 0.f;
	ProductionProgressSeconds = 0.f;
	StoredHoneyCount = FMath::Clamp(
		InitialStoredHoneyCount, 0, FMath::Max(StoredHoneyCapacity, 1));
	StoredBeeswaxCount = FMath::Clamp(
		InitialStoredBeeswaxCount, 0, FMath::Max(StoredBeeswaxCapacity, 1));
	AgitatedSecondsRemaining = 0.f;
	EnsurePlaceholderVisuals();
	RefreshEnvironmentCache(QueryEnvironment());
	RefreshVisual();
	RefreshTimer();
}

void ALDBeehive::EndPlay(const EEndPlayReason::Type EndPlayReason)
{
	GetWorldTimerManager().ClearTimer(HiveTimer);
	Super::EndPlay(EndPlayReason);
}

bool ALDBeehive::Interact(AActor* Interactor)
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
		return false; // 与围栏/晾晒架 Interact 同口径：距离校验在被交互方
	}
	RefreshEnvironmentCache(QueryEnvironment()); // 提示/分发前环境对齐当刻
	RefreshVisual();

	if (GetStoredTotal() <= 0)
	{
		return false; // 无存货无动作，状态看提示文案
	}
	if (!OnBeehiveHarvestRequested.IsBound())
	{
		UE_LOG(LogLDBeehive, Warning,
			TEXT("蜂箱 %s 有存货蜂蜜 %d/蜂蜡 %d 但 OnBeehiveHarvestRequested "
				"无人监听，集成方须绑委托按容量回调 TryHarvest 入包，存货保留未吞。"),
			*GetName(), StoredHoneyCount, StoredBeeswaxCount);
		return false;
	}
	OnBeehiveHarvestRequested.Broadcast(this, Who);
	return true;
}

FText ALDBeehive::GetInteractPrompt() const
{
	if (StoredHoneyCount > 0)
	{
		if (StoredBeeswaxCount > 0)
		{
			return FText::Format(
				FText::FromString(TEXT("收获蜂蜜 x{0}、蜂蜡 x{1}")),
				FText::AsNumber(StoredHoneyCount),
				FText::AsNumber(StoredBeeswaxCount));
		}
		return FText::Format(FText::FromString(TEXT("收获蜂蜜 x{0}")),
			FText::AsNumber(StoredHoneyCount));
	}
	if (StoredBeeswaxCount > 0)
	{
		return FText::Format(FText::FromString(TEXT("收获蜂蜡 x{0}")),
			FText::AsNumber(StoredBeeswaxCount));
	}
	switch (CachedPauseReason)
	{
	case ELDBeehivePauseReason::NoColony:
		return FText::FromString(bAutoAttractColony
			? TEXT("空蜂箱，等待野蜂群安家（春夏才有）")
			: TEXT("空蜂箱"));
	case ELDBeehivePauseReason::Settling:
		return FText::FromString(TEXT("蜂群安家中，筑巢认箱"));
	case ELDBeehivePauseReason::Winter:
		return FText::FromString(TEXT("冬季蜂群抱团不出巢，停产"));
	case ELDBeehivePauseReason::AcidRain:
		return FText::FromString(TEXT("酸雨中蜜蜂不出巢"));
	case ELDBeehivePauseReason::ColdSnap:
		return FText::FromString(TEXT("寒潮中蜜蜂不出巢"));
	case ELDBeehivePauseReason::Rain:
		return FText::FromString(TEXT("雨中蜜蜂不出巢"));
	case ELDBeehivePauseReason::Agitated:
		return FText::FromString(TEXT("蜂群受惊，暂不产蜜"));
	case ELDBeehivePauseReason::StorageFull:
		return FText::FromString(TEXT("蜂蜜仓已满"));
	default:
		return FText::FromString(TEXT("蜂群产蜜中"));
	}
}

bool ALDBeehive::TryInstallColony()
{
	if (bHasColony)
	{
		return false; // 已有蜂群，集成方别扣引入代价
	}
	SettleColony(/*bAutoAttracted=*/false);
	return true;
}

bool ALDBeehive::TryReleaseColony()
{
	if (!bHasColony)
	{
		return false;
	}
	bHasColony = false;
	SettlingSecondsRemaining = 0.f;
	ProductionProgressSeconds = 0.f;
	AgitatedSecondsRemaining = 0.f;
	// 存货保留（蜂蜜不会因为蜂走了就消失），仍可收获
	RefreshEnvironmentCache(QueryEnvironment());
	RefreshTimer();
	NotifyStateChanged();
	return true;
}

bool ALDBeehive::TryHarvest(AActor* Interactor, int32 MaxHoneyUnits,
	int32 MaxBeeswaxUnits, FLDBeehiveHarvestResult& OutResult)
{
	OutResult = FLDBeehiveHarvestResult();
	const int32 TakeHoney = FMath::Clamp(MaxHoneyUnits, 0, StoredHoneyCount);
	const int32 TakeWax = FMath::Clamp(MaxBeeswaxUnits, 0, StoredBeeswaxCount);
	if (TakeHoney <= 0 && TakeWax <= 0)
	{
		return false; // 无存货/满包传 0：不吞货、不掷被蛰
	}
	// 先扣存货再广播：监听方入包/播演出时查到的已是扣后
	// 存货，重入调 Interact 不会二次收获同一批（同围栏口径）
	StoredHoneyCount -= TakeHoney;
	StoredBeeswaxCount -= TakeWax;
	OutResult.HoneyItemId = HoneyItemId;
	OutResult.HoneyCount = TakeHoney;
	OutResult.BeeswaxItemId = BeeswaxItemId;
	OutResult.BeeswaxCount = TakeWax;
	// 开箱惊动蜂群：被蛰结算 + 受惊暂停（无蜂群时收获
	// 遗留存货不掷被蛰、不置受惊——蜂已不在箱里）
	if (bHasColony)
	{
		OutResult.bStung = RollSting(Interactor, OutResult.StingDamage);
		AgitatedSecondsRemaining = FMath::Max(AgitationSeconds, 0.f);
	}
	RefreshEnvironmentCache(QueryEnvironment());
	RefreshTimer(); // 受惊/仓腾位后检查间隔可能变化
	NotifyStateChanged();
	OnBeehiveHarvested.Broadcast(this, Interactor, OutResult);
	return true;
}

void ALDBeehive::SimulateSeconds(float Seconds, bool bIgnoreEnvironment)
{
	// 按产蜜检查间隔分步：一步跨太久会跳过「安家完成/
	// 受惊结束/仓满停产」的中间口径，分步后与真实定时器
	// 结果一致。步数上限防误传超大值卡死（5 秒一拍时上限
	// 约 5.8 天游戏时间，同围栏/菜园）
	FLDBeehiveEnvironment Env;
	if (!bIgnoreEnvironment)
	{
		Env = QueryEnvironment();
	}
	// bIgnoreEnvironment 时 Env 为默认春季晴天（倍率 1.0）
	const float Step = FMath::Max(ProductionCheckIntervalSeconds, 1.f);
	float Remaining = FMath::Max(Seconds, 0.f);
	int32 Guard = 0;
	while (Remaining > 0.f && Guard++ < 100000)
	{
		const float Dt = FMath::Min(Step, Remaining);
		StepHive(Dt, Env);
		Remaining -= Dt;
		if (!bHasColony && !bAutoAttractColony)
		{
			break; // 空箱且不自动吸引：再模拟也不会有变化
		}
	}
	RefreshEnvironmentCache(QueryEnvironment());
	RefreshVisual();
	RefreshTimer();
}

float ALDBeehive::GetCurrentRateMultiplier() const
{
	return RateMultiplierForSeason(CachedSeason);
}

float ALDBeehive::GetProductionProgress01() const
{
	return FMath::Clamp(ProductionProgressSeconds /
		FMath::Max(HoneyCycleSeconds, 1.f), 0.f, 1.f);
}

FLDBeehiveSaveData ALDBeehive::ExportState() const
{
	FLDBeehiveSaveData Data;
	Data.HiveId = HiveId;
	Data.Location = GetActorLocation();
	Data.Rotation = GetActorRotation();
	Data.Health = Health;
	Data.bHasColony = bHasColony;
	Data.SettlingSecondsRemaining = SettlingSecondsRemaining;
	Data.ProductionProgressSeconds = ProductionProgressSeconds;
	Data.StoredHoneyCount = StoredHoneyCount;
	Data.StoredBeeswaxCount = StoredBeeswaxCount;
	Data.AgitatedSecondsRemaining = AgitatedSecondsRemaining;
	return Data;
}

void ALDBeehive::ImportState(const FLDBeehiveSaveData& Data)
{
	bHasColony = Data.bHasColony;
	SettlingSecondsRemaining = bHasColony
		? FMath::Clamp(Data.SettlingSecondsRemaining, 0.f,
			FMath::Max(SettlingSeconds, 0.f))
		: 0.f;
	// 进度钳到一份以内：存档被改/调参变小也不会一次刷多份
	ProductionProgressSeconds = bHasColony
		? FMath::Clamp(Data.ProductionProgressSeconds, 0.f,
			FMath::Max(HoneyCycleSeconds, 1.f))
		: 0.f;
	StoredHoneyCount = FMath::Clamp(
		Data.StoredHoneyCount, 0, FMath::Max(StoredHoneyCapacity, 1));
	StoredBeeswaxCount = FMath::Clamp(
		Data.StoredBeeswaxCount, 0, FMath::Max(StoredBeeswaxCapacity, 1));
	AgitatedSecondsRemaining = bHasColony
		? FMath::Clamp(Data.AgitatedSecondsRemaining, 0.f,
			FMath::Max(AgitationSeconds, 0.f))
		: 0.f;
	if (Data.Health >= 0.f)
	{
		Health = FMath::Clamp(Data.Health, 0.f, FMath::Max(MaxHealth, 1.f));
	}
	// 直接落状态不广播事件：读档恢复不该被任务/UI 误报成
	// 新事件（同晾晒架 ImportState 口径），也不标脏
	RefreshEnvironmentCache(QueryEnvironment());
	RefreshVisual();
	RefreshTimer();
}

ALDBeehive::FLDBeehiveEnvironment ALDBeehive::QueryEnvironment() const
{
	FLDBeehiveEnvironment Env;
	if (ALDWeatherSystem* WeatherSys = ResolveWeather())
	{
		Env.bRain = WeatherSys->CurrentWeather == ELDWeather::Rain;
	}
	// 现查玩家 Pawn 组件（同菜园/晾晒架口径，不缓存组件
	// 指针防重生换组件；找不到按春季/无暂停不锁死设施）
	if (APawn* Pawn = UGameplayStatics::GetPlayerPawn(this, 0))
	{
		if (const ULDSeasonComponent* Season =
			Pawn->FindComponentByClass<ULDSeasonComponent>())
		{
			Env.Season = Season->GetCurrentSeason();
		}
		if (const ULDAcidRainComponent* AcidRain =
			Pawn->FindComponentByClass<ULDAcidRainComponent>())
		{
			Env.bAcidRain = AcidRain->IsAcidRaining();
		}
		if (const ULDColdSnapComponent* ColdSnap =
			Pawn->FindComponentByClass<ULDColdSnapComponent>())
		{
			Env.bColdSnap = ColdSnap->IsColdSnapActive();
		}
	}
	return Env;
}

float ALDBeehive::RateMultiplierForSeason(ELDSeason Season) const
{
	switch (Season)
	{
	case ELDSeason::Spring:
		return FMath::Max(SpringRateMultiplier, 0.f);
	case ELDSeason::Summer:
		return FMath::Max(SummerRateMultiplier, 0.f);
	case ELDSeason::Autumn:
		return FMath::Max(AutumnRateMultiplier, 0.f);
	case ELDSeason::Winter:
	default:
		return 0.f; // 冬季抱团停产恒 0，不设配置防误开
	}
}

ELDBeehivePauseReason ALDBeehive::EvaluatePauseReason(
	const FLDBeehiveEnvironment& Env) const
{
	if (!bHasColony)
	{
		return ELDBeehivePauseReason::NoColony;
	}
	if (SettlingSecondsRemaining > 0.f)
	{
		return ELDBeehivePauseReason::Settling;
	}
	if (Env.Season == ELDSeason::Winter)
	{
		return ELDBeehivePauseReason::Winter;
	}
	if (Env.bAcidRain)
	{
		return ELDBeehivePauseReason::AcidRain;
	}
	if (Env.bColdSnap)
	{
		return ELDBeehivePauseReason::ColdSnap;
	}
	if (Env.bRain)
	{
		return ELDBeehivePauseReason::Rain;
	}
	if (AgitatedSecondsRemaining > 0.f)
	{
		return ELDBeehivePauseReason::Agitated;
	}
	if (StoredHoneyCount >= FMath::Max(StoredHoneyCapacity, 1))
	{
		return ELDBeehivePauseReason::StorageFull;
	}
	return ELDBeehivePauseReason::None;
}

void ALDBeehive::RefreshEnvironmentCache(const FLDBeehiveEnvironment& Env)
{
	const ELDBeehivePauseReason NewReason = EvaluatePauseReason(Env);
	const bool bChanged = NewReason != CachedPauseReason
		|| Env.Season != CachedSeason;
	CachedSeason = Env.Season;
	CachedPauseReason = NewReason;
	if (bChanged && GetWorld())
	{
		// 停产原因/季节翻转是离散变化，广播让 HUD 提示刷新；
		// 不标脏（环境态不进存档）。BeginPlay 前 GetWorld
		// 可能为空，跳过广播防构造期误发
		OnBeehiveStateChanged.Broadcast(this);
	}
}

void ALDBeehive::HiveCheck()
{
	// 本拍间隔即推进秒数（产蜜 5s/空箱停产 30s，见
	// RefreshTimer）；首拍错峰的偏差一拍内不计较
	const float Dt = CurrentTimerInterval > 0.f
		? CurrentTimerInterval
		: FMath::Max(ProductionCheckIntervalSeconds, 1.f);
	StepHive(Dt, QueryEnvironment());
	RefreshTimer(); // 状态变化后调速/停表
	// 视觉距离裁剪：远处只推进数值不刷指示块（产蜜照常，
	// 见头文件类注释）；玩家靠近后下一拍补刷，交互时强刷
	if (APawn* Pawn = UGameplayStatics::GetPlayerPawn(this, 0))
	{
		if (FVector::Dist2D(Pawn->GetActorLocation(), GetActorLocation())
			<= VisualCullDistance)
		{
			RefreshVisual();
		}
	}
}

void ALDBeehive::StepHive(float DeltaSeconds,
	const FLDBeehiveEnvironment& Env)
{
	if (DeltaSeconds <= 0.f)
	{
		return;
	}
	RefreshEnvironmentCache(Env);

	if (!bHasColony)
	{
		// 空箱吸引野蜂群：仅春/夏掷（秋/冬不分蜂安家），
		// 概率按本步时长相对空箱检查间隔折算，定时器
		// 30s 一拍与 SimulateSeconds 5s 分步期望一致
		if (bAutoAttractColony
			&& (Env.Season == ELDSeason::Spring
				|| Env.Season == ELDSeason::Summer))
		{
			const float ChancePerCheck = Env.Season == ELDSeason::Spring
				? SpringAttractChancePerCheck
				: SummerAttractChancePerCheck;
			const float Chance = FMath::Clamp(ChancePerCheck
				* DeltaSeconds / FMath::Max(IdleCheckIntervalSeconds, 1.f),
				0.f, 1.f);
			if (FMath::FRand() < Chance)
			{
				SettleColony(/*bAutoAttracted=*/true);
			}
		}
		return;
	}

	// 安家适应倒计时不受季节/天气暂停影响（筑巢认箱在
	// 箱内进行）；本步剩余时长才参与产蜜
	float Remaining = DeltaSeconds;
	if (SettlingSecondsRemaining > 0.f)
	{
		const float Used = FMath::Min(Remaining, SettlingSecondsRemaining);
		SettlingSecondsRemaining -= Used;
		Remaining -= Used;
		if (SettlingSecondsRemaining <= 0.f)
		{
			UE_LOG(LogLDBeehive, Log,
				TEXT("蜂箱 %s 蜂群安家完成，开始产蜜。"), *GetName());
			NotifyStateChanged();
		}
	}
	// 受惊倒计时同理在箱内消退
	if (AgitatedSecondsRemaining > 0.f && Remaining > 0.f)
	{
		const float Used = FMath::Min(Remaining, AgitatedSecondsRemaining);
		AgitatedSecondsRemaining -= Used;
		Remaining -= Used;
	}
	if (Remaining <= 0.f)
	{
		RefreshEnvironmentCache(Env);
		return;
	}

	// 环境暂停（冬季/酸雨/寒潮/雨）：蜜蜂不出巢，进度保留
	const float Rate = RateMultiplierForSeason(Env.Season);
	if (Rate <= 0.f || Env.bAcidRain || Env.bColdSnap || Env.bRain)
	{
		RefreshEnvironmentCache(Env);
		return;
	}

	const int32 HoneyCap = FMath::Max(StoredHoneyCapacity, 1);
	if (StoredHoneyCount < HoneyCap)
	{
		ProductionProgressSeconds += Remaining * Rate;
		const float Cycle = FMath::Max(HoneyCycleSeconds, 1.f);
		bool bProduced = false;
		while (ProductionProgressSeconds >= Cycle
			&& StoredHoneyCount < HoneyCap)
		{
			ProductionProgressSeconds -= Cycle;
			++StoredHoneyCount;
			bProduced = true;
			// 蜂蜡附带产出：仓满不再产，蜂蜜不受影响
			if (StoredBeeswaxCount < FMath::Max(StoredBeeswaxCapacity, 1)
				&& FMath::FRand() < FMath::Clamp(BeeswaxChancePerCycle, 0.f, 1.f))
			{
				++StoredBeeswaxCount;
			}
		}
		if (StoredHoneyCount >= HoneyCap)
		{
			// 蜂蜜仓满：进度清零不攒隐形库存，收获后从头累计
			ProductionProgressSeconds = 0.f;
		}
		if (bProduced)
		{
			NotifyStateChanged(); // 新产出一份是离散变化，标脏+广播
		}
	}
	RefreshEnvironmentCache(Env);
}

void ALDBeehive::SettleColony(bool bAutoAttracted)
{
	bHasColony = true;
	SettlingSecondsRemaining = FMath::Max(SettlingSeconds, 0.f);
	ProductionProgressSeconds = 0.f;
	AgitatedSecondsRemaining = 0.f;
	RefreshEnvironmentCache(QueryEnvironment());
	RefreshTimer(); // 空箱 30s 拍切到安家/产蜜节奏
	NotifyStateChanged();
	OnColonyArrived.Broadcast(this, bAutoAttracted);
}

bool ALDBeehive::RollSting(AActor* Interactor, float& OutDamage)
{
	OutDamage = 0.f;
	if (!Interactor)
	{
		return false;
	}
	float Chance = FMath::Clamp(StingChance, 0.f, 1.f);
	float Damage = FMath::Max(StingDamage, 0.f);
	if (AgitatedSecondsRemaining > 0.f)
	{
		// 受惊期内再开箱：蜂群正躁，概率放大（钳 0.9 不必中）
		Chance = FMath::Min(Chance * FMath::Max(AgitatedStingChanceScale, 1.f), 0.9f);
	}
	// 防护读收获者装备组件真实接口：头部护甲减概率/伤害，
	// 密封头部护甲（RadiationProtection 达阈值）免疫
	if (const ULDEquipmentComponent* Equipment =
		Interactor->FindComponentByClass<ULDEquipmentComponent>())
	{
		if (Equipment->IsSlotOccupied(ELDArmorSlot::Head))
		{
			FLDArmorDef HeadDef;
			if (Equipment->FindArmorDef(
					Equipment->GetEquippedItemId(ELDArmorSlot::Head), HeadDef)
				&& HeadDef.RadiationProtection
					>= FMath::Clamp(SealedHeadProtectionThreshold, 0.f, 1.f))
			{
				return false; // 密封防护，蜜蜂蛰不透
			}
			Chance *= FMath::Clamp(HeadArmorStingChanceScale, 0.f, 1.f);
			Damage *= FMath::Clamp(HeadArmorStingDamageScale, 0.f, 1.f);
		}
	}
	if (Damage <= 0.f || FMath::FRand() >= Chance)
	{
		return false;
	}
	OutDamage = Damage;
	// 扣血走生存组件唯一入口（来源 Environment、明细写
	// 被蛰，死亡界面如实）；伤势系统无肿胀状态可接，
	// 只扣血不挂出血/骨折（见头文件类注释）
	if (ULDSurvivalComponent* Survival =
		Interactor->FindComponentByClass<ULDSurvivalComponent>())
	{
		Survival->ApplyDamageFromSource(Damage, /*bAudibleHurt=*/true,
			ELDDamageSource::Environment, TEXT("被蜜蜂蛰伤"));
	}
	OnBeeStung.Broadcast(this, Interactor, Damage);
	return true;
}

void ALDBeehive::RefreshTimer()
{
	UWorld* World = GetWorld();
	if (!World)
	{
		return; // 蓝图预览/CDO 上无 World，静默跳过不崩
	}
	// 期望间隔：产蜜中 5s 一拍；空箱等安家/停产（冬季/
	// 暂停/安家/受惊/仓满）30s 一拍只查翻转；空箱且关
	// 自动吸引停表零开销（人工引入时 SettleColony 重启）
	float Desired = 0.f;
	if (bHasColony)
	{
		Desired = CachedPauseReason == ELDBeehivePauseReason::None
			? FMath::Max(ProductionCheckIntervalSeconds, 1.f)
			: FMath::Max(IdleCheckIntervalSeconds, 1.f);
	}
	else if (bAutoAttractColony)
	{
		Desired = FMath::Max(IdleCheckIntervalSeconds, 1.f);
	}

	FTimerManager& Timers = World->GetTimerManager();
	if (Desired <= 0.f)
	{
		if (HiveTimer.IsValid())
		{
			Timers.ClearTimer(HiveTimer);
			HiveTimer.Invalidate();
		}
		CurrentTimerInterval = 0.f;
		return;
	}
	if (HiveTimer.IsValid() && Timers.IsTimerActive(HiveTimer)
		&& FMath::IsNearlyEqual(CurrentTimerInterval, Desired))
	{
		return; // 间隔未变，定时器照常跑不重置相位
	}
	// 首拍随机错峰：多座蜂箱不与围栏/晾晒架同帧齐跳，
	// 把低频小开销摊匀（手机帧时间口径）
	Timers.SetTimer(HiveTimer, this, &ALDBeehive::HiveCheck,
		Desired, /*bLoop=*/true,
		/*FirstDelay=*/FMath::FRandRange(0.1f, Desired));
	CurrentTimerInterval = Desired;
}

void ALDBeehive::NotifyStateChanged()
{
	RefreshVisual();
	// 离散状态变化标脏合并自动存：安家/放生/新产出/收获
	// 不动背包（收获入包另有标脏），不标脏会漏存（进程被
	// 杀则回滚）。产蜜进度连续变化不走这里。标脏只是排
	// 一次延迟合并写，不卡帧（同围栏口径）。
	// ⚠️ 存档尚未接入本系统（见头文件存档结构注释），标脏
	// 先行无副作用，集成接存档后自动生效。
	ULDSaveSubsystem::MarkDirty(this);
	OnBeehiveStateChanged.Broadcast(this);
}

void ALDBeehive::EnsurePlaceholderVisuals()
{
	// 引擎内置 Cube（100cm 边长，与晾晒架占位同口径）：
	// 正式网格未导入/未指定时仍有实体+末世染色，不隐形
	// 不白膜。加载失败静默（蜂箱数值照常运转）。
	UStaticMesh* Cube = LoadObject<UStaticMesh>(
		nullptr, TEXT("/Engine/BasicShapes/Cube.Cube"));
	if (!Cube)
	{
		return;
	}
	// 底箱：蓝图已指定正式网格不动；否则占位 Cube+木色
	// 染色（BeginPlay 先于建造组件占位盒检查，HasMesh
	// 为真不会被通用占位盒覆盖，同晾晒架口径）
	if (Mesh && !Mesh->GetStaticMesh())
	{
		Mesh->SetStaticMesh(Cube);
		ApplyPlaceholderTint(BaseTintMaterial, Mesh, BoxBottomColor());
	}
	// 拼装件与布局表同序（BoxBottom 已落 Mesh 跳过）：
	// 按件名染色，蓝图已给组件指定网格时不覆盖
	int32 AssemblyIndex = 0;
	for (const FLDPreviewPartLayout& Layout : GetPlaceholderPartLayouts())
	{
		if (Layout.PartName == FName(TEXT("BoxBottom")))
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
	if (HoneyIndicatorMesh && !HoneyIndicatorMesh->GetStaticMesh())
	{
		HoneyIndicatorMesh->SetStaticMesh(Cube);
		ApplyPlaceholderTint(IndicatorTintMaterial,
			HoneyIndicatorMesh, HoneyIndicatorColor());
	}
}

void ALDBeehive::RefreshVisual()
{
	if (HoneyIndicatorMesh)
	{
		HoneyIndicatorMesh->SetVisibility(StoredHoneyCount > 0);
	}
}

void ALDBeehive::ApplyPlaceholderTint(UMaterialInstanceDynamic*& Mid,
	UStaticMeshComponent* MeshComp, const FLinearColor& Color)
{
	if (!MeshComp)
	{
		return;
	}
	if (!Mid)
	{
		// 基础形自带 BasicShapeMaterial（Color 参数）；MID
		// 只建一次缓存复用，后续只改参数，不每拍新建材质
		//（手机内存）
		Mid = MeshComp->CreateDynamicMaterialInstance(0);
	}
	if (Mid)
	{
		// 同名参数全写：BasicShapeMaterial 认 Color，带
		// BaseColor/Tint 参数的母材质也生效，无同名参数
		// 则无-op（与晾晒架占位色同口径）
		Mid->SetVectorParameterValue(TEXT("Color"), Color);
		Mid->SetVectorParameterValue(TEXT("BaseColor"), Color);
		Mid->SetVectorParameterValue(TEXT("Tint"), Color);
	}
}

ALDWeatherSystem* ALDBeehive::ResolveWeather() const
{
	if (ALDWeatherSystem* Cached = Weather.Get())
	{
		return Cached;
	}
	// 只在未缓存/已失效时全图找一次（关卡天气单例）；找到
	// 后弱引用缓存，之后每拍只读枚举不扫描。找不到返回
	// nullptr 按无雨处理（见头文件类注释，不锁死设施）
	ALDWeatherSystem* Found = Cast<ALDWeatherSystem>(
		UGameplayStatics::GetActorOfClass(this, ALDWeatherSystem::StaticClass()));
	Weather = Found;
	return Found;
}

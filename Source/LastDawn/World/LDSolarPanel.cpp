#include "World/LDSolarPanel.h"
#include "Components/BoxComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/StaticMesh.h"
#include "Engine/World.h"
#include "GameFramework/Pawn.h"
#include "Kismet/GameplayStatics.h"
#include "LDDayNightCycle.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "Systems/LDAcidRainComponent.h"
#include "Systems/LDSaveSubsystem.h"
#include "TimerManager.h"
#include "World/LDWeatherSystem.h"

DEFINE_LOG_CATEGORY_STATIC(LogLDSolarPanel, Log, All);

const FName ALDSolarPanel::BuildPieceId = TEXT("SolarPanel");

namespace
{
// 占位拼装色（灰黄锈色低饱和末世色，绝不白膜；电池片深蓝
// 灰是光伏板识别色、压低饱和不做鲜艳网游色）。指示灯颜色
// 是状态信号：发电绿、低出力琥珀、夜间/未并网暗灰、破损锈红。
FLinearColor BasePlateColor() { return FLinearColor(FColor(104, 98, 88)); }   // 灰混凝土底板
FLinearColor WoodColor() { return FLinearColor(FColor(110, 88, 60)); }        // 支架旧木
FLinearColor FrameColor() { return FLinearColor(FColor(104, 84, 66)); }       // 板框锈铁
FLinearColor CellColor() { return FLinearColor(FColor(52, 64, 78)); }         // 电池片深蓝灰
FLinearColor JunctionBoxColor() { return FLinearColor(FColor(86, 88, 78)); }  // 接线盒灰绿旧漆
FLinearColor LampGeneratingColor() { return FLinearColor(FColor(120, 180, 90)); } // 发电绿
FLinearColor LampLowColor() { return FLinearColor(FColor(196, 150, 84)); }        // 低出力琥珀
FLinearColor LampIdleColor() { return FLinearColor(FColor(92, 90, 82)); }         // 夜间/未并网暗灰
FLinearColor LampBrokenColor() { return FLinearColor(FColor(148, 76, 52)); }      // 破损锈红
// 出力/并网检查间隔（秒）：0.2Hz，一拍现算昼夜天气+推账，
// 夜间出力恒 0 时推账自动跳过（出力未变零动作）
constexpr float OutputCheckIntervalSeconds = 5.f;
// 天气打折系数（骨架值待真机回校，口径见头文件类注释）
constexpr float FogSunlightFactor = 0.55f;
constexpr float RainSunlightFactor = 0.35f;
constexpr float DustStormSunlightFactor = 0.25f;
constexpr float AcidRainSunlightFactor = 0.15f;
// 无昼夜系统兜底日照（bAssumeDayWhenNoDayNight 时）
constexpr float AssumedDaySunlight01 = 0.75f;
} // namespace

TArray<FLDItemAmount> ALDSolarPanel::BuildCosts()
{
	// 木板做支架底座、废铁做板框接线盒、纤维绑扎（气象站
	// 量级，无电子元件：光伏板是拼凑回收件，不编造新物品）
	return {
		FLDItemAmount(TEXT("Plank"), 6),
		FLDItemAmount(TEXT("Scrap"), 6),
		FLDItemAmount(TEXT("Fiber"), 2),
	};
}

const TArray<FLDPreviewPartLayout>& ALDSolarPanel::GetPlaceholderPartLayouts()
{
	// 本体拼装与 ghost 预览共用同一张表（同瞭望塔口径）：
	// 底板走继承 Mesh，其余为拼装件。板面朝 +X 上倾约 30
	// 度（Pitch -30），低边在 +X、高边在 -X，支架前低后高。
	// 尺寸为骨架值，朝向/尺寸待首次编译真机截图确认。
	static const TArray<FLDPreviewPartLayout> Layouts = []()
	{
		TArray<FLDPreviewPartLayout> Result;
		auto AddPart = [&Result](const TCHAR* Name, const FVector& Location,
			const FVector& SizeCm, float PitchDegrees = 0.f)
		{
			FLDPreviewPartLayout Layout;
			Layout.PartName = FName(Name);
			Layout.Location = Location;
			Layout.Scale = SizeCm / 100.f; // 引擎 Cube 100cm 边长
			Layout.Rotation = FRotator(PitchDegrees, 0.f, 0.f);
			Result.Add(Layout);
		};
		AddPart(TEXT("BasePlate"), FVector(0.f, 0.f, 4.f), FVector(140.f, 156.f, 8.f));
		AddPart(TEXT("BaseFootA"), FVector(0.f, -65.f, 13.f), FVector(130.f, 16.f, 10.f));
		AddPart(TEXT("BaseFootB"), FVector(0.f, 65.f, 13.f), FVector(130.f, 16.f, 10.f));
		AddPart(TEXT("FrontPostA"), FVector(42.f, -65.f, 42.f), FVector(10.f, 10.f, 68.f));
		AddPart(TEXT("FrontPostB"), FVector(42.f, 65.f, 42.f), FVector(10.f, 10.f, 68.f));
		AddPart(TEXT("BackPostA"), FVector(-42.f, -65.f, 69.f), FVector(10.f, 10.f, 122.f));
		AddPart(TEXT("BackPostB"), FVector(-42.f, 65.f, 69.f), FVector(10.f, 10.f, 122.f));
		AddPart(TEXT("SideBraceA"), FVector(0.f, -65.f, 38.f), FVector(84.f, 6.f, 6.f));
		AddPart(TEXT("SideBraceB"), FVector(0.f, 65.f, 38.f), FVector(84.f, 6.f, 6.f));
		AddPart(TEXT("PanelFrame"), FVector(0.f, 0.f, 103.f), FVector(112.f, 172.f, 6.f), -30.f);
		AddPart(TEXT("CellStripA"), FVector(2.f, -56.f, 107.f), FVector(100.f, 50.f, 2.f), -30.f);
		AddPart(TEXT("CellStripB"), FVector(2.f, 0.f, 107.f), FVector(100.f, 50.f, 2.f), -30.f);
		AddPart(TEXT("CellStripC"), FVector(2.f, 56.f, 107.f), FVector(100.f, 50.f, 2.f), -30.f);
		AddPart(TEXT("FrameRailA"), FVector(1.f, -84.f, 105.f), FVector(114.f, 6.f, 8.f), -30.f);
		AddPart(TEXT("FrameRailB"), FVector(1.f, 84.f, 105.f), FVector(114.f, 6.f, 8.f), -30.f);
		AddPart(TEXT("JunctionBox"), FVector(-15.f, 0.f, 28.f), FVector(28.f, 34.f, 40.f));
		AddPart(TEXT("Lamp"), FVector(-15.f, 20.f, 53.f), FVector(10.f, 10.f, 10.f));
		return Result;
	}();
	return Layouts;
}

ALDSolarPanel::ALDSolarPanel()
{
	PrimaryActorTick.bCanEverTick = false; // 手机架构：0.2Hz 定时器，不开 Tick

	// 旧单资源放置路径造价兜底；正式造价在建造构件表
	// SolarPanel 行（BuildCosts）。耐久即 Health，与构件表
	// MaxHealth 200 一致。
	CostResource = TEXT("Plank");
	CostAmount = 6;
	MaxHealth = BuildMaxHealth;
	Health = MaxHealth;

	// 底板走继承 Mesh：无碰撞不挡路（阻挡靠 HitBox），不投
	// 阴影（默认均衡档阴影预算留给建筑/角色）
	if (Mesh)
	{
		Mesh->SetCollisionEnabled(ECollisionEnabled::NoCollision);
		Mesh->SetCastShadow(false);
	}

	// 按布局表定形拼装组件（BasePlate 走继承 Mesh 跳过；
	// 顺序与 EnsureVisuals 遍历一致，不可只改一处）
	for (const FLDPreviewPartLayout& Layout : GetPlaceholderPartLayouts())
	{
		if (Layout.PartName == FName(TEXT("BasePlate")))
		{
			continue;
		}
		UStaticMeshComponent* Comp =
			CreateDefaultSubobject<UStaticMeshComponent>(Layout.PartName);
		Comp->SetupAttachment(RootComponent);
		Comp->SetCollisionEnabled(ECollisionEnabled::NoCollision);
		Comp->SetCastShadow(false);
		Comp->SetMobility(EComponentMobility::Movable);
		if (Layout.PartName == FName(TEXT("Lamp")))
		{
			LampMesh = Comp;
			LampTintIndex = AssemblyParts.Num();
		}
		AssemblyParts.Add(Comp);
		AssemblyTints.Add(nullptr);
	}

	HitBox = CreateDefaultSubobject<UBoxComponent>(TEXT("HitBox"));
	HitBox->SetupAttachment(RootComponent);
	// 罩住板架+板面下沿：Visibility 供交互射线、Pawn 防穿
	// 板架；不挡战斗射线（太阳能板不是掩体，同发电机口径）
	HitBox->InitBoxExtent(FVector(70.f, 90.f, 65.f));
	HitBox->SetRelativeLocation(FVector(0.f, 0.f, 65.f));
	HitBox->SetCollisionEnabled(ECollisionEnabled::QueryOnly);
	HitBox->SetCollisionObjectType(ECC_WorldStatic);
	HitBox->SetCollisionResponseToAllChannels(ECR_Ignore);
	HitBox->SetCollisionResponseToChannel(ECC_Visibility, ECR_Block);
	HitBox->SetCollisionResponseToChannel(ECC_Pawn, ECR_Block);
}

void ALDSolarPanel::BeginPlay()
{
	Super::BeginPlay();
	if (SolarId.IsNone())
	{
		// 自建件/手工摆放没填 Id：按落点坐标派生（10cm 粒度，
		// 同气象站口径，见存档结构注释）
		const FVector Loc = GetActorLocation();
		SolarId = FName(*FString::Printf(TEXT("SolarPanel_Built_%d_%d"),
			FMath::RoundToInt(Loc.X / 10.f), FMath::RoundToInt(Loc.Y / 10.f)));
	}
	EnsureAssemblyVisuals();
	// 先现算出力再并网：注册时发电机读到的就是当刻出力，
	// 不先以 0W 进账再等下一拍纠正
	RecomputeOutput();
	TryLinkToNearestGenerator();
	RefreshVisual();
	GetWorldTimerManager().SetTimer(OutputTimer, this,
		&ALDSolarPanel::OutputCheck,
		OutputCheckIntervalSeconds, /*bLoop=*/true);
}

void ALDSolarPanel::EndPlay(const EEndPlayReason::Type EndPlayReason)
{
	bEndingPlay = true;
	GetWorldTimerManager().ClearTimer(OutputTimer);
	// 主动注销出力退出电力账（发电机重新分配，超出部分按
	// 优先级断电）；先落账清连接，注销不回调本板
	if (ALDGenerator* Generator = LinkedGenerator.Get())
	{
		LinkedGenerator.Reset();
		Generator->UnregisterSupply(this);
	}
	Super::EndPlay(EndPlayReason);
}

void ALDSolarPanel::OnPowerGridLost()
{
	// 并网的发电机被拆除：清连接，0.2Hz 检查重试找其他台
	LinkedGenerator.Reset();
	RefreshVisual();
}

bool ALDSolarPanel::Interact(AActor* Interactor)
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
		return false; // 与气象站 Interact 同口径：距离校验在被交互方
	}
	if (IsBroken())
	{
		if (!OnRepairRequested.IsBound())
		{
			LastInteractFeedback = FText::FromString(
				TEXT("太阳能板破损出力减半，需要修理（修理系统未就绪）"));
			return false; // 无监听不做免费修理（本类不碰背包）
		}
		LastInteractFeedback = FText::FromString(TEXT("正在修理太阳能板…"));
		OnRepairRequested.Broadcast(this, Who);
		return true;
	}
	if (!OnOutputViewRequested.IsBound())
	{
		LastInteractFeedback = FText::FromString(
			TEXT("太阳能板出力查看未就绪"));
		return false;
	}
	RefreshOutputNow(); // 查看前现算，摘要不报上一拍的旧出力
	LastInteractFeedback = GetOutputSummary();
	OnOutputViewRequested.Broadcast(this, Who, LastInteractFeedback);
	return true;
}

FText ALDSolarPanel::GetInteractPrompt() const
{
	const int32 Durability = FMath::CeilToInt(FMath::Max(Health, 0.f));
	const int32 MaxDurability = FMath::FloorToInt(FMath::Max(MaxHealth, 1.f));
	if (Health <= 0.f)
	{
		return FText::Format(
			FText::FromString(TEXT("修理太阳能板（已损坏不发电，耐久 0/{0}）")),
			FText::AsNumber(MaxDurability));
	}
	if (IsBroken())
	{
		return FText::Format(
			FText::FromString(TEXT("修理太阳能板（破损出力减半，耐久 {0}/{1}）")),
			FText::AsNumber(Durability), FText::AsNumber(MaxDurability));
	}
	if (!LinkedGenerator.IsValid())
	{
		return FText::Format(
			FText::FromString(TEXT("查看太阳能板（未并网，出力不进电网，耐久 {0}/{1}）")),
			FText::AsNumber(Durability), FText::AsNumber(MaxDurability));
	}
	if (CurrentOutputWatts <= 0.5f)
	{
		return FText::Format(
			FText::FromString(TEXT("查看太阳能板（夜间不发电，已并网，耐久 {0}/{1}）")),
			FText::AsNumber(Durability), FText::AsNumber(MaxDurability));
	}
	return FText::Format(
		FText::FromString(TEXT("查看太阳能板（发电中 {0}W，已并网，耐久 {1}/{2}）")),
		FText::AsNumber(FMath::RoundToInt(CurrentOutputWatts)),
		FText::AsNumber(Durability), FText::AsNumber(MaxDurability));
}

FText ALDSolarPanel::GetOutputSummary() const
{
	const int32 OutputNow = FMath::RoundToInt(CurrentOutputWatts);
	FString Text;
	if (Health <= 0.f)
	{
		Text = TEXT("太阳能板已损坏，出力 0W（修理后恢复发电）");
	}
	else if (!LinkedGenerator.IsValid())
	{
		Text = FString::Printf(
			TEXT("太阳能板出力 %dW，但未并网（附近无发电机，出力不进电网）"),
			OutputNow);
	}
	else if (CurrentOutputWatts <= 0.5f)
	{
		Text = TEXT("太阳能板夜间不发电，出力 0W（已并网，天亮自动恢复）");
	}
	else
	{
		Text = FString::Printf(TEXT("太阳能板发电中 %dW，已并网供营地电网"),
			OutputNow);
	}
	if (!LastSunlightReason.IsEmpty() && Health > 0.f)
	{
		Text += FString::Printf(TEXT("（%s）"), *LastSunlightReason);
	}
	if (IsBroken() && Health > 0.f)
	{
		Text += TEXT("（板体破损，出力减半）");
	}
	return FText::FromString(Text);
}

bool ALDSolarPanel::IsBroken() const
{
	return Health <= FMath::Max(MaxHealth, 1.f)
		* FMath::Clamp(BrokenHealthFraction, 0.f, 1.f);
}

void ALDSolarPanel::RefreshOutputNow()
{
	if (bEndingPlay)
	{
		return;
	}
	const bool bChanged = RecomputeOutput();
	if (!LinkedGenerator.IsValid())
	{
		TryLinkToNearestGenerator(); // 注册时读当刻出力，一并进账
	}
	else if (bChanged)
	{
		if (ALDGenerator* Generator = LinkedGenerator.Get())
		{
			Generator->RefreshSupply(this);
		}
	}
	RefreshVisual();
}

bool ALDSolarPanel::LinkToGenerator(ALDGenerator* Generator)
{
	if (!Generator || bEndingPlay)
	{
		return false;
	}
	if (LinkedGenerator.Get() == Generator
		&& Generator->IsSupplyRegistered(this))
	{
		Generator->RefreshSupply(this); // 已并同一台：只刷新出力
		return true;
	}
	if (ALDGenerator* OldGenerator = LinkedGenerator.Get())
	{
		LinkedGenerator.Reset();
		OldGenerator->UnregisterSupply(this);
	}
	LinkedGenerator = Generator;
	if (!Generator->RegisterSupply(this))
	{
		LinkedGenerator.Reset(); // 超距等：不留假连接
		return false;
	}
	RefreshVisual();
	return true;
}

bool ALDSolarPanel::TryLinkToNearestGenerator()
{
	if (bEndingPlay)
	{
		return false;
	}
	if (ALDGenerator* Current = LinkedGenerator.Get())
	{
		if (Current->IsSupplyRegistered(this))
		{
			// 已并网不换台（防两台之间来回跳账），但把当刻
			// 出力推一次账（BeginPlay 现算后/耐久同步后出力
			// 可能已变，RefreshSupply 内出力未变零动作）
			Current->RefreshSupply(this);
			return true;
		}
		LinkedGenerator.Reset(); // 账面连接已失效，清账重找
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
		return false; // 附近无发电机：未并网，0.2Hz 检查重试
	}
	return LinkToGenerator(Nearest);
}

float ALDSolarPanel::RepairSolarPanel(float Amount)
{
	if (Amount <= 0.f)
	{
		return Health;
	}
	// 修理上限即抬升后的 MaxHealth；存量 Health 若已超上限
	// 先把上限抬到存量，修理不反扣（同探照灯口径）
	if (FMath::IsFinite(Health) && Health > MaxHealth)
	{
		MaxHealth = Health;
	}
	Health = FMath::Clamp(Health + Amount, 0.f, FMath::Max(MaxHealth, 1.f));
	RefreshOutputNow(); // 修回破损线以上出力立即恢复进账
	// 修理动了材料与耐久，标脏合并自动存（同气象站口径）
	ULDSaveSubsystem::MarkDirty(this);
	return Health;
}

void ALDSolarPanel::SyncDurability(float NewDurability, float DurabilityCeiling)
{
	const bool bWasAlive = Health > 0.f;
	// 上限只升不降（同探照灯口径）：含增益的上限/耐久绝对值
	// 抬升 MaxHealth，不钳回构造上限；非有限入参耐久按 0
	if (FMath::IsFinite(DurabilityCeiling) && DurabilityCeiling > MaxHealth)
	{
		MaxHealth = DurabilityCeiling;
	}
	const float SafeDurability = FMath::IsFinite(NewDurability)
		? FMath::Max(NewDurability, 0.f) : 0.f;
	if (SafeDurability > MaxHealth)
	{
		MaxHealth = SafeDurability;
	}
	Health = FMath::Clamp(SafeDurability, 0.f, FMath::Max(MaxHealth, 1.f));
	RefreshOutputNow(); // 耐久跨破损线出力立即跟上账面
	if (bWasAlive && Health <= 0.f)
	{
		// 建造组件听广播把耐久镜像回建造记录；不在此标脏
		// （读档重生同步残血块也会走到这里，标脏会触发自动
		// 存；承伤路径 DamagePiece 自行标脏，同探照灯口径）
		OnSolarPanelBroken.Broadcast(this);
	}
}

FLDSolarPanelSaveData ALDSolarPanel::ExportState() const
{
	FLDSolarPanelSaveData Data;
	Data.SolarId = SolarId;
	Data.Location = GetActorLocation();
	Data.Health = Health;
	return Data;
}

void ALDSolarPanel::ImportState(const FLDSolarPanelSaveData& Data)
{
	// SolarId 以本板配置/派生为准不被存档覆盖；落点只校验
	// 不传送（自建块位置以建造记录为准，见存档结构注释）
	if (FVector::Dist2D(Data.Location, GetActorLocation()) > 300.f)
	{
		UE_LOG(LogLDSolarPanel, Warning,
			TEXT("太阳能板 %s 存档落点与当前落点偏差过大（存档 %s / 当前 %s），只恢复耐久不传送"),
			*SolarId.ToString(), *Data.Location.ToString(),
			*GetActorLocation().ToString());
	}
	if (Data.Health >= 0.f)
	{
		// 预置块耐久靠此恢复破损状态；自建块建造记录已同步
		// 同值，重复恢复同值无副作用。上限只升不降防增益被钳
		if (Data.Health > MaxHealth)
		{
			MaxHealth = Data.Health;
		}
		Health = FMath::Clamp(Data.Health, 0.f, FMath::Max(MaxHealth, 1.f));
	}
	RefreshOutputNow(); // 出力/并网不存档，按当刻昼夜天气现算进账
}

void ALDSolarPanel::OutputCheck()
{
	if (bEndingPlay)
	{
		GetWorldTimerManager().ClearTimer(OutputTimer);
		return;
	}
	RefreshOutputNow();
}

bool ALDSolarPanel::RecomputeOutput()
{
	FString Reason;
	const float Sunlight01 = ComputeSunlight01(&Reason);
	float Output = FMath::Max(PeakWatts, 0.f) * Sunlight01;
	if (Health <= 0.f)
	{
		Output = 0.f;
	}
	else if (IsBroken())
	{
		Output *= 0.5f; // 破损出力减半（耐久 <=30%）
	}
	LastSunlightReason = Reason;
	const bool bChanged = !FMath::IsNearlyEqual(
		CurrentOutputWatts, Output, 0.01f);
	CurrentOutputWatts = Output;
	return bChanged;
}

float ALDSolarPanel::ComputeSunlight01(FString* OutReason) const
{
	if (OutReason)
	{
		OutReason->Reset();
	}
	// 昼夜正弦曲线：黎明 DawnHour 到入夜 DuskHour 为白天，
	// 正午（区间中点 12:30）峰值、清晨黄昏趋零，夜间恒 0
	float Sun01 = 0.f;
	const ALDDayNightCycle* DayNight = Cast<ALDDayNightCycle>(
		UGameplayStatics::GetActorOfClass(this,
			ALDDayNightCycle::StaticClass()));
	if (DayNight)
	{
		const float Hour = DayNight->TimeOfDay;
		if (Hour > ALDDayNightCycle::DawnHour
			&& Hour < ALDDayNightCycle::DuskHour)
		{
			const float DayFrac = (Hour - ALDDayNightCycle::DawnHour)
				/ (ALDDayNightCycle::DuskHour - ALDDayNightCycle::DawnHour);
			Sun01 = FMath::Sin(PI * DayFrac);
		}
	}
	else if (bAssumeDayWhenNoDayNight)
	{
		Sun01 = AssumedDaySunlight01;
	}
	if (Sun01 <= 0.f)
	{
		return 0.f; // 夜间不发电，天气打折无意义不报原因
	}
	// 天气打折：读天气系统公开口 CurrentWeather；无天气
	// 系统按晴天（不编造打折）
	float Factor = 1.f;
	FString Reason;
	if (const ALDWeatherSystem* Weather = Cast<ALDWeatherSystem>(
		UGameplayStatics::GetActorOfClass(this,
			ALDWeatherSystem::StaticClass())))
	{
		switch (Weather->CurrentWeather)
		{
		case ELDWeather::Fog:
			Factor = FogSunlightFactor;
			Reason = TEXT("雾天日照打折");
			break;
		case ELDWeather::Rain:
			Factor = RainSunlightFactor;
			Reason = TEXT("雨天日照打折");
			break;
		case ELDWeather::DustStorm:
			Factor = DustStormSunlightFactor;
			Reason = TEXT("沙尘暴日照打折");
			break;
		default:
			break;
		}
	}
	// 酸雨进行中再压一档（酸雨状态挂主角组件，世界件现查
	// 玩家 Pawn，同尸潮迁徙口径；查不到按无酸雨）
	if (const APawn* PlayerPawn = UGameplayStatics::GetPlayerPawn(this, 0))
	{
		if (const ULDAcidRainComponent* AcidRain =
			PlayerPawn->FindComponentByClass<ULDAcidRainComponent>())
		{
			if (AcidRain->IsAcidRaining() && AcidRainSunlightFactor < Factor)
			{
				Factor = AcidRainSunlightFactor;
				Reason = TEXT("酸雨日照大打折扣");
			}
		}
	}
	if (OutReason)
	{
		*OutReason = Reason;
	}
	return FMath::Clamp(Sun01 * Factor, 0.f, 1.f);
}

void ALDSolarPanel::EnsureAssemblyVisuals()
{
	UStaticMesh* Cube = LoadObject<UStaticMesh>(
		nullptr, TEXT("/Engine/BasicShapes/Cube.Cube"));
	if (!Cube)
	{
		return; // 基础形载不到静默（数值照常运转，HitBox 仍在）
	}
	const TArray<FLDPreviewPartLayout>& Layouts = GetPlaceholderPartLayouts();
	// 底板走继承 Mesh：未指定网格时套占位底板（HasMesh 为
	// 真，建造组件不再套通用占位盒）；蓝图正式网格不覆盖
	if (Mesh && !Mesh->GetStaticMesh() && !Layouts.IsEmpty())
	{
		const FLDPreviewPartLayout& Plate = Layouts[0];
		Mesh->SetStaticMesh(Cube);
		Mesh->SetRelativeLocation(Plate.Location);
		Mesh->SetRelativeScale3D(Plate.Scale);
		Mesh->SetRelativeRotation(Plate.Rotation);
		ApplyPlaceholderTint(BodyTintMaterial, Mesh, BasePlateColor());
	}
	// 拼装件按布局表逐件落地+染色（顺序与构造一致，跳过
	// 首件 BasePlate）；蓝图已给组件指定网格时不覆盖
	int32 PartIndex = 0;
	for (const FLDPreviewPartLayout& Layout : Layouts)
	{
		if (Layout.PartName == FName(TEXT("BasePlate")))
		{
			continue;
		}
		if (!AssemblyParts.IsValidIndex(PartIndex))
		{
			break;
		}
		UStaticMeshComponent* Comp = AssemblyParts[PartIndex].Get();
		if (Comp && !Comp->GetStaticMesh())
		{
			Comp->SetStaticMesh(Cube);
			Comp->SetRelativeLocation(Layout.Location);
			Comp->SetRelativeScale3D(Layout.Scale);
			Comp->SetRelativeRotation(Layout.Rotation);
			FLinearColor Color = WoodColor();
			if (Layout.PartName == FName(TEXT("PanelFrame"))
				|| Layout.PartName == FName(TEXT("FrameRailA"))
				|| Layout.PartName == FName(TEXT("FrameRailB")))
			{
				Color = FrameColor();
			}
			else if (Layout.PartName.ToString().StartsWith(TEXT("CellStrip")))
			{
				Color = CellColor();
			}
			else if (Layout.PartName == FName(TEXT("JunctionBox")))
			{
				Color = JunctionBoxColor();
			}
			else if (Layout.PartName == FName(TEXT("Lamp")))
			{
				Color = LampIdleColor(); // 状态色由 RefreshVisual 接管
			}
			UMaterialInstanceDynamic* Tint = AssemblyTints[PartIndex].Get();
			ApplyPlaceholderTint(Tint, Comp, Color);
			AssemblyTints[PartIndex] = Tint;
		}
		++PartIndex;
	}
}

void ALDSolarPanel::RefreshVisual()
{
	// 发电状态档位：破损锈红 > 发电绿（>=15W）> 低出力琥珀
	// （>0W）> 夜间/未并网暗灰。未并网即使出力高也只显暗灰，
	// 与提示文案「未并网」一致，不假装在供电。
	int32 NewState = 0;
	if (IsBroken())
	{
		NewState = 3;
	}
	else if (LinkedGenerator.IsValid() && CurrentOutputWatts >= 15.f)
	{
		NewState = 2;
	}
	else if (LinkedGenerator.IsValid() && CurrentOutputWatts > 0.5f)
	{
		NewState = 1;
	}
	if (NewState == LampState)
	{
		return; // 档位没翻转不刷材质（手机口径）
	}
	LampState = NewState;
	if (LampMesh && AssemblyTints.IsValidIndex(LampTintIndex))
	{
		const FLinearColor Color = NewState == 3 ? LampBrokenColor()
			: NewState == 2 ? LampGeneratingColor()
			: NewState == 1 ? LampLowColor() : LampIdleColor();
		UMaterialInstanceDynamic* Tint = AssemblyTints[LampTintIndex].Get();
		ApplyPlaceholderTint(Tint, LampMesh, Color);
		AssemblyTints[LampTintIndex] = Tint;
	}
}

void ALDSolarPanel::ApplyPlaceholderTint(UMaterialInstanceDynamic*& Mid,
	UStaticMeshComponent* MeshComp, const FLinearColor& Color)
{
	if (!MeshComp)
	{
		return;
	}
	if (!Mid)
	{
		// 基础形自带 BasicShapeMaterial（Color 参数）；MID 只建
		// 一次缓存复用，后续只改参数（与气象站占位色同口径）
		Mid = MeshComp->CreateDynamicMaterialInstance(0);
	}
	if (Mid)
	{
		Mid->SetVectorParameterValue(TEXT("Color"), Color);
		Mid->SetVectorParameterValue(TEXT("BaseColor"), Color);
		Mid->SetVectorParameterValue(TEXT("Tint"), Color);
	}
}

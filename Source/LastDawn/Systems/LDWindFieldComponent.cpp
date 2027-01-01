#include "Systems/LDWindFieldComponent.h"
#include "Engine/World.h"
#include "EngineUtils.h" // TActorIterator（全图扫风机，数量少可接受，见头文件）
#include "GameFramework/Actor.h"
#include "TimerManager.h"
#include "Systems/LDColdSnapComponent.h"
#include "Systems/LDSeasonComponent.h"
#include "World/LDWindTurbine.h"

// 公式总览（数值表与推导见 Docs/WindField.md）：
//   倍率 = 季节因子（春1.10/夏0.90/秋1.00/冬1.20，读不到季节
//          组件按秋）× 高度因子（0.95 + max(Z,0)/1000×0.10，
//          上限 1.30）× 寒潮因子（进行中 1.15，否则 1），
//   乘积钳 0.5~1.6 后注入风机（风机侧再钳 0~2）。
// 5s 一拍全图扫描注入，变化 <0.01 不重复注入；不进存档，
// 读档后下一拍自动恢复。

ULDWindFieldComponent::ULDWindFieldComponent()
{
	PrimaryComponentTick.bCanEverTick = false; // 无 Tick，5s 定时器（见头文件）
}

void ULDWindFieldComponent::BeginPlay()
{
	Super::BeginPlay();
	// 先缓存同体组件，首拍前 GetWindFieldSummary 也能说清季节
	EnsureComponentsCached();
	if (UWorld* World = GetWorld())
	{
		// 首拍错峰 2.3s：避 BeginPlay 扎堆，也与风机自身
		// 0.2Hz 功率检查拍错开相位（同为 5s 周期）
		World->GetTimerManager().SetTimer(StepTimer, this,
			&ULDWindFieldComponent::Step, StepIntervalSeconds,
			/*bLoop=*/true, FirstStepDelaySeconds);
	}
}

void ULDWindFieldComponent::EndPlay(const EEndPlayReason::Type EndPlayReason)
{
	if (UWorld* World = GetWorld())
	{
		World->GetTimerManager().ClearTimer(StepTimer);
	}
	Super::EndPlay(EndPlayReason);
}

void ULDWindFieldComponent::EnsureComponentsCached()
{
	AActor* Owner = GetOwner();
	if (!Owner)
	{
		return;
	}
	// 季节/寒潮都挂主角、与本组件同体（实查 LDPlayerCharacter
	// 的 Season/ColdSnap 成员），同天气预报组件的缓存口径；
	// 组件后挂载（蓝图动态添加）也能在下一拍接上
	if (!CachedSeason.IsValid())
	{
		CachedSeason = Owner->FindComponentByClass<ULDSeasonComponent>();
	}
	if (!CachedColdSnap.IsValid())
	{
		CachedColdSnap = Owner->FindComponentByClass<ULDColdSnapComponent>();
	}
}

float ULDWindFieldComponent::ComputeSeasonFactor(bool* bOutSeasonKnown) const
{
	if (const ULDSeasonComponent* Season = CachedSeason.Get())
	{
		if (bOutSeasonKnown)
		{
			*bOutSeasonKnown = true;
		}
		switch (Season->GetCurrentSeason())
		{
		case ELDSeason::Spring: return SpringFactor;
		case ELDSeason::Summer: return SummerFactor;
		case ELDSeason::Winter: return WinterFactor;
		default:                return AutumnFactor;
		}
	}
	// 拿不到季节组件：按秋季 1.00 兜底，不编造季节
	if (bOutSeasonKnown)
	{
		*bOutSeasonKnown = false;
	}
	return AutumnFactor;
}

bool ULDWindFieldComponent::IsColdSnapActiveNow() const
{
	// 公开口 IsColdSnapActive()：只认进行中，预告期风还没到不加
	const ULDColdSnapComponent* ColdSnap = CachedColdSnap.Get();
	return ColdSnap && ColdSnap->IsColdSnapActive();
}

float ULDWindFieldComponent::ComputeMultiplierFor(
	const ALDWindTurbine* Turbine, float SeasonFactor,
	bool bColdSnapActive) const
{
	// 高度因子：Z<=0 为地面因子，往上连续线性涨到上限封顶
	const float HeightZ = Turbine->GetActorLocation().Z;
	const float HeightFactor = FMath::Min(
		GroundHeightFactor
			+ FMath::Max(HeightZ, 0.f) / 1000.f * HeightFactorPer1000Cm,
		MaxHeightFactor);
	const float Raw = SeasonFactor * HeightFactor
		* (bColdSnapActive ? ColdSnapFactor : 1.f);
	return FMath::Clamp(Raw, MinMultiplier, MaxMultiplier);
}

void ULDWindFieldComponent::Step()
{
	UWorld* World = GetWorld();
	if (!World)
	{
		return;
	}
	EnsureComponentsCached();
	const float SeasonFactor = ComputeSeasonFactor(nullptr);
	const bool bColdSnapActive = IsColdSnapActiveNow();

	// 全图扫描风机：数量少（造价即上限），TActorIterator 可
	// 接受；天然覆盖关卡预置/自建/读档重生，无注册表漏注。
	// 本拍记录表重建：拆除的风机自动出表，键指针从不解引用。
	TMap<const ALDWindTurbine*, float> NewMultipliers;
	for (TActorIterator<ALDWindTurbine> It(World); It; ++It)
	{
		ALDWindTurbine* Turbine = *It;
		if (!IsValid(Turbine))
		{
			continue;
		}
		const float Multiplier = ComputeMultiplierFor(Turbine,
			SeasonFactor, bColdSnapActive);
		const float* LastInjected = LastMultipliers.Find(Turbine);
		if (LastInjected
			&& FMath::Abs(Multiplier - *LastInjected) < InjectEpsilon)
		{
			// 变化太小不重复注入（省风机现算推账）；记录保留
			// 上次注入值，缓慢漂移累积过阈值仍会注入
			NewMultipliers.Add(Turbine, *LastInjected);
			continue;
		}
		Turbine->SetExternalWindMultiplier(Multiplier);
		NewMultipliers.Add(Turbine, Multiplier);
	}
	LastMultipliers = MoveTemp(NewMultipliers);
}

void ULDWindFieldComponent::RefreshWindFieldNow()
{
	Step();
}

// ---- 查询口 ----

float ULDWindFieldComponent::GetLastMultiplierFor(
	const ALDWindTurbine* Turbine) const
{
	if (const float* Found = LastMultipliers.Find(Turbine))
	{
		return *Found;
	}
	return 1.f; // 无记录与风机默认倍率一致，不编造
}

FText ULDWindFieldComponent::GetWindFieldSummary() const
{
	bool bSeasonKnown = false;
	const float SeasonFactor = ComputeSeasonFactor(&bSeasonKnown);
	const bool bColdSnapActive = IsColdSnapActiveNow();

	FString SeasonPart;
	if (bSeasonKnown && CachedSeason.IsValid())
	{
		const ELDSeason Season = CachedSeason->GetCurrentSeason();
		const TCHAR* Tendency = TEXT("秋风渐起");
		switch (Season)
		{
		case ELDSeason::Spring: Tendency = TEXT("春风和煦"); break;
		case ELDSeason::Summer: Tendency = TEXT("夏季闷热少风"); break;
		case ELDSeason::Winter: Tendency = TEXT("冬季风大"); break;
		default: break; // Autumn
		}
		SeasonPart = FString::Printf(TEXT("%s（季节×%.2f）"),
			Tendency, SeasonFactor);
	}
	else
	{
		// 拿不到季节组件就明说按秋季估算，不假装知道季节
		SeasonPart = FString::Printf(
			TEXT("季节未知，按秋季估算（季节×%.2f）"), SeasonFactor);
	}

	const FString ColdPart = bColdSnapActive
		? FString::Printf(TEXT("寒潮进行中再×%.2f"), ColdSnapFactor)
		: FString(TEXT("无寒潮"));

	return FText::FromString(FString::Printf(
		TEXT("风场：%s，%s，共 %d 台风机"),
		*SeasonPart, *ColdPart, LastMultipliers.Num()));
}

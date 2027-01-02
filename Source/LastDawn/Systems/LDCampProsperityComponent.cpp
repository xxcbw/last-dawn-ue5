#include "Systems/LDCampProsperityComponent.h"
#include "GameFramework/Actor.h"
#include "Engine/World.h"
#include "EngineUtils.h" // TActorIterator（低频扫描，30s 一次）
#include "Systems/LDBuildingComponent.h"
#include "Systems/LDCampPopulationComponent.h"
#include "Systems/LDSaveSubsystem.h" // MarkDirty
#include "Systems/LDStoryComponent.h"
#include "Systems/LDAchievementComponent.h" // 成就「繁荣庄园」静默补解锁校准
#include "World/LDCampfire.h"
#include "World/LDCropPlot.h"
#include "World/LDRainCollector.h"
#include "World/LDStorageChest.h"
#include "World/LDWaterPurifier.h"
#include "World/LDWorkbench.h"

// 等级阈值（下标=等级，0 号不用）：校准口径见 Docs/CampProsperity.md。
// 开局预置营地（篝火+工作台+储物箱+几块菜地、无自建构件）约 70~90 分
// 停在 1 级；自建一圈墙+设施+人口到齐进 3 级；5 级需大庄园+满人口。
namespace
{
	constexpr int32 LevelThresholds[6] = { 0, 0, 100, 220, 360, 520 };
	constexpr int32 MaxProsperityLevel = 5;
}

ULDCampProsperityComponent::ULDCampProsperityComponent()
{
	PrimaryComponentTick.bCanEverTick = false; // 无 Tick，事件+低频定时器
}

void ULDCampProsperityComponent::BeginPlay()
{
	Super::BeginPlay();
	// 事件驱动：同体建造/人口变化即复算（委托 AddUnique 防重复绑）。
	if (AActor* Owner = GetOwner())
	{
		if (ULDBuildingComponent* Building = Owner->FindComponentByClass<ULDBuildingComponent>())
		{
			Building->OnBuildChanged.AddUniqueDynamic(this, &ULDCampProsperityComponent::HandleBuildChanged);
		}
		if (ULDCampPopulationComponent* Population = Owner->FindComponentByClass<ULDCampPopulationComponent>())
		{
			Population->OnPopulationChanged.AddUniqueDynamic(this, &ULDCampProsperityComponent::HandlePopulationChanged);
		}
	}
	// 首次复算延迟 2s：等 NPC 注册/关卡 Actor 就绪，且静默——开局
	// 已是高等级营地不该弹「升级」Toast（历史最高由存档恢复）。
	if (UWorld* World = GetWorld())
	{
		World->GetTimerManager().SetTimer(RecalcTimer, this,
			&ULDCampProsperityComponent::HandleRecalcTimer,
			FMath::Max(RecalculateIntervalSeconds, 5.f), true, 2.f);
	}
}

void ULDCampProsperityComponent::EndPlay(const EEndPlayReason::Type EndPlayReason)
{
	if (UWorld* World = GetWorld())
	{
		World->GetTimerManager().ClearTimer(RecalcTimer);
	}
	Super::EndPlay(EndPlayReason);
}

void ULDCampProsperityComponent::HandleBuildChanged(FGuid /*PieceId*/, bool /*bPlaced*/)
{
	RecalculateNow();
}

void ULDCampProsperityComponent::HandlePopulationChanged(int32 /*AliveCount*/, int32 /*RegisteredCount*/)
{
	RecalculateNow();
}

void ULDCampProsperityComponent::HandleRecalcTimer()
{
	// 首次走静默（见 BeginPlay），之后正常广播。
	RecalculateNow(!bInitialRecalcDone);
	bInitialRecalcDone = true;
}

int32 ULDCampProsperityComponent::LevelForScore(int32 Score)
{
	int32 Level = 1;
	for (int32 L = 2; L <= MaxProsperityLevel; ++L)
	{
		if (Score >= LevelThresholds[L]) { Level = L; }
	}
	return Level;
}

int32 ULDCampProsperityComponent::GetLevelThreshold(int32 Level)
{
	return LevelThresholds[FMath::Clamp(Level, 1, MaxProsperityLevel)];
}

FText ULDCampProsperityComponent::GetLevelName(int32 Level)
{
	switch (FMath::Clamp(Level, 1, MaxProsperityLevel))
	{
	case 2: return FText::FromString(TEXT("临时据点"));
	case 3: return FText::FromString(TEXT("安稳营地"));
	case 4: return FText::FromString(TEXT("繁荣庄园"));
	case 5: return FText::FromString(TEXT("曙光要塞"));
	default: return FText::FromString(TEXT("废墟营地"));
	}
}

int32 ULDCampProsperityComponent::FacilityCategoryScore(int32 Count)
{
	if (Count <= 0) { return 0; }
	return 15 + 3 * FMath::Min(Count - 1, 4); // 首台 15，之后每台 +3，上限 5 台计 27
}

FLDCampProsperityBreakdown ULDCampProsperityComponent::ComputeBreakdown() const
{
	FLDCampProsperityBreakdown Out;
	AActor* Owner = GetOwner();
	UWorld* World = GetWorld();
	if (!Owner || !World) { return Out; }

	// ---- 建造：构件数/种类/设施记录/陷阱（同体建造组件）----
	TMap<FName, int32> PieceCountsById;
	if (const ULDBuildingComponent* Building = Owner->FindComponentByClass<ULDBuildingComponent>())
	{
		const TArray<FLDPlacedBuildRecord> Pieces = Building->GetPieces();
		Out.PieceCount = Pieces.Num();
		for (const FLDPlacedBuildRecord& Record : Pieces)
		{
			PieceCountsById.FindOrAdd(Record.PieceId)++;
		}
		Out.PieceKindCount = PieceCountsById.Num();
	}
	// 构件数封顶 150 防刷墙，种类封顶 10 种鼓励功能齐全。
	Out.BuildingScore = FMath::Min(Out.PieceCount, 150)
		+ 6 * FMath::Min(Out.PieceKindCount, 10);

	// ---- 防御等级：Story 计数器 camp_defense_level（0~5，建造组件
	// 同步，口径见 ULDStoryComponent::RecalculateCampDefenseLevel）----
	if (const ULDStoryComponent* Story = Owner->FindComponentByClass<ULDStoryComponent>())
	{
		Out.DefenseLevel = FMath::Clamp(Story->GetCounter(TEXT("camp_defense_level")), 0, 5);
	}
	Out.DefenseScore = 12 * Out.DefenseLevel;

	// ---- 人口：存活登记数（未封口时可能偏低，30s 复算自愈；
	// 只影响评分显示与升降级，不写任何剧情变量）----
	if (const ULDCampPopulationComponent* Population = Owner->FindComponentByClass<ULDCampPopulationComponent>())
	{
		Out.AlivePopulation = Population->GetAliveCount();
	}
	Out.PopulationScore = 15 * FMath::Min(Out.AlivePopulation, 8);

	// ---- 关卡扫描（低频）：菜地/篝火/预置设施 ----
	int32 PresetStorage = 0, PresetWorkbench = 0, PresetPurifier = 0, PresetRain = 0;
	for (TActorIterator<ALDCropPlot> It(World); It; ++It)
	{
		++Out.CropPlotCount;
		const ELDCropStage Stage = It->GetStage();
		if (Stage == ELDCropStage::Seed || Stage == ELDCropStage::Sprout
			|| Stage == ELDCropStage::Mature)
		{
			++Out.GrowingPlotCount; // 枯萎/空地不算在种
		}
	}
	Out.FarmingScore = 4 * FMath::Min(Out.CropPlotCount, 12)
		+ 3 * FMath::Min(Out.GrowingPlotCount, 12);

	float BestLitHealthRatio = 0.f;
	for (TActorIterator<ALDCampfire> It(World); It; ++It)
	{
		if (It->IsLit())
		{
			Out.bCampfireLit = true;
			if (It->MaxHealth > 0.f)
			{
				BestLitHealthRatio = FMath::Max(BestLitHealthRatio,
					FMath::Clamp(It->Health / It->MaxHealth, 0.f, 1.f));
			}
		}
	}
	// 篝火无等级：点燃 20 + 耐久比最高 +10；只有自建篝火构件记录、
	// 关卡无篝火 Actor（蓝图未接线）时给 8 分保底，不假装点燃。
	if (Out.bCampfireLit)
	{
		Out.CampfireScore = 20 + FMath::RoundToInt(10.f * BestLitHealthRatio);
	}
	else if (PieceCountsById.Contains(TEXT("Campfire")))
	{
		Out.CampfireScore = 8;
	}

	for (TActorIterator<ALDStorageChest> It(World); It; ++It) { ++PresetStorage; }
	for (TActorIterator<ALDWorkbench> It(World); It; ++It) { ++PresetWorkbench; }
	for (TActorIterator<ALDWaterPurifier> It(World); It; ++It) { ++PresetPurifier; }
	for (TActorIterator<ALDRainCollector> It(World); ++It) { ++PresetRain; }

	// 设施：建造记录数与关卡 Actor 数取大——自建设施生成的正是
	// 同类 Actor（储物箱/净水/集雨 PieceClass 直指 C++ 类），取大
	// 避免同一台双计；工作台自建走蓝图占位件、预置是 ALDWorkbench，
	// 取大近似（两边都有时少计，宁少勿刷，见文档）。
	auto FacilityCount = [&PieceCountsById](const TCHAR* PieceId, int32 ActorCount)
	{
		const int32* RecordCount = PieceCountsById.Find(FName(PieceId));
		return FMath::Max(RecordCount ? *RecordCount : 0, ActorCount);
	};
	Out.FacilityScore =
		FacilityCategoryScore(FacilityCount(TEXT("StorageBox"), PresetStorage))
		+ FacilityCategoryScore(FacilityCount(TEXT("Workbench"), PresetWorkbench))
		+ FacilityCategoryScore(FacilityCount(TEXT("WaterPurifier"), PresetPurifier))
		+ FacilityCategoryScore(FacilityCount(TEXT("RainCollector"), PresetRain));

	// ---- 陷阱构件（尖刺/绊索，建造记录口径）----
	const int32* Spike = PieceCountsById.Find(FName(TEXT("SpikeTrap")));
	const int32* Tripwire = PieceCountsById.Find(FName(TEXT("TripwireAlarm")));
	Out.TrapScore = 3 * FMath::Min((Spike ? *Spike : 0) + (Tripwire ? *Tripwire : 0), 10);

	Out.TotalScore = Out.BuildingScore + Out.DefenseScore + Out.PopulationScore
		+ Out.FarmingScore + Out.FacilityScore + Out.CampfireScore + Out.TrapScore;
	return Out;
}

void ULDCampProsperityComponent::RecalculateNow(bool bSilent)
{
	CachedBreakdown = ComputeBreakdown();

	// 缓存点燃篝火位置供 IsOwnerInCamp（与评分同一次扫描口径：
	// 这里再扫一遍篝火，个位数 Actor、事件/30s 频率，可忽略）。
	LitCampfireLocations.Reset();
	if (UWorld* World = GetWorld())
	{
		for (TActorIterator<ALDCampfire> It(World); It; ++It)
		{
			if (It->IsLit()) { LitCampfireLocations.Add(It->GetActorLocation()); }
		}
	}

	const int32 NewLevel = LevelForScore(CachedBreakdown.TotalScore);
	const int32 OldLevel = CurrentLevel;
	CurrentLevel = NewLevel;
	const bool bFirstTime = NewLevel > HighestLevel;
	if (bFirstTime)
	{
		HighestLevel = NewLevel;
		ULDSaveSubsystem::MarkDirty(GetWorld()); // 历史最高/待领奖励落盘
	}
	if (bSilent)
	{
		// 静默复算（读档 ImportState/开局首次）不广播升级委托，
		// 成就「繁荣庄园」在此按历史最高等级静默补解锁（不弹
		// Toast，口径见 ULDAchievementComponent::
		// SyncProsperityManor）；非静默跨级走下方广播+Toast，
		// 不在此抢先静默解锁。历史最高已在上方更新/恢复。
		if (AActor* Owner = GetOwner())
		{
			if (ULDAchievementComponent* Achievement =
					Owner->FindComponentByClass<ULDAchievementComponent>())
			{
				Achievement->SyncProsperityManor();
			}
		}
		return;
	}
	if (NewLevel == OldLevel) { return; }
	OnProsperityLevelChanged.Broadcast(OldLevel, NewLevel);
	if (NewLevel > OldLevel)
	{
		OnProsperityLevelUp.Broadcast(NewLevel, GetLevelName(NewLevel), bFirstTime);
	}
}

int32 ULDCampProsperityComponent::GetScoreToNextLevel() const
{
	if (CurrentLevel >= MaxProsperityLevel) { return 0; }
	return FMath::Max(0, LevelThresholds[CurrentLevel + 1] - CachedBreakdown.TotalScore);
}

int32 ULDCampProsperityComponent::GetNextLevelThreshold() const
{
	return LevelThresholds[FMath::Min(CurrentLevel + 1, MaxProsperityLevel)];
}

bool ULDCampProsperityComponent::IsOwnerInCamp() const
{
	const AActor* Owner = GetOwner();
	if (!Owner || LitCampfireLocations.IsEmpty()) { return false; }
	const FVector Loc = Owner->GetActorLocation();
	const float RadiusSq = CampRadiusCm * CampRadiusCm;
	for (const FVector& FireLoc : LitCampfireLocations)
	{
		if (FVector::DistSquared2D(Loc, FireLoc) <= RadiusSq) { return true; }
	}
	return false;
}

// ---- 增益表（下标=等级）：数值与注入点见 Docs/CampProsperity.md ----
namespace
{
	constexpr float HealthRegenByLevel[6] = { 0.f, 0.f, 0.15f, 0.30f, 0.50f, 0.80f };
	constexpr float StaminaMultByLevel[6] = { 1.f, 1.f, 1.10f, 1.20f, 1.35f, 1.50f };
	constexpr float TraderMultByLevel[6] = { 1.f, 1.f, 0.97f, 0.94f, 0.90f, 0.85f };
	constexpr float CropBonusByLevel[6] = { 0.f, 0.f, 0.05f, 0.10f, 0.15f, 0.20f };
	constexpr float RaidMultByLevel[6] = { 1.f, 1.f, 1.10f, 1.25f, 1.40f, 1.60f };
}

float ULDCampProsperityComponent::GetCampHealthRegenPerSec() const
{
	return HealthRegenByLevel[CurrentLevel];
}
float ULDCampProsperityComponent::GetCampStaminaRegenMultiplier() const
{
	return StaminaMultByLevel[CurrentLevel];
}
float ULDCampProsperityComponent::GetTraderBuyPriceMultiplier() const
{
	return TraderMultByLevel[CurrentLevel];
}
float ULDCampProsperityComponent::GetCropBonusYieldChance() const
{
	return CropBonusByLevel[CurrentLevel];
}
float ULDCampProsperityComponent::GetNightRaidRewardMultiplier() const
{
	return RaidMultByLevel[CurrentLevel];
}

// ---- 一次性奖励表：ItemId 沿用 LDItemTypes 既有口径
// （Wood/Stone/Plank/Scrap/Herb/Food/CleanWater，旧世币走
// LDItems::OldCoinItemId() 不散写字面量）----
bool ULDCampProsperityComponent::CanClaimLevelReward(int32 Level) const
{
	return Level >= 2 && Level <= HighestLevel
		&& !ClaimedRewardLevels.Contains(Level);
}

TArray<int32> ULDCampProsperityComponent::GetClaimableRewardLevels() const
{
	TArray<int32> Out;
	for (int32 Level = 2; Level <= HighestLevel; ++Level)
	{
		if (CanClaimLevelReward(Level)) { Out.Add(Level); }
	}
	return Out;
}

bool ULDCampProsperityComponent::GetLevelRewardItems(int32 Level,
	TArray<FLDItemAmount>& OutItems) const
{
	OutItems.Reset();
	if (!CanClaimLevelReward(Level)) { return false; }
	switch (Level)
	{
	case 2:
		OutItems = { FLDItemAmount(TEXT("Wood"), 50), FLDItemAmount(TEXT("Stone"), 30) };
		break;
	case 3:
		OutItems = { FLDItemAmount(TEXT("Plank"), 40), FLDItemAmount(TEXT("Scrap"), 20),
			FLDItemAmount(TEXT("Herb"), 10) };
		break;
	case 4:
		OutItems = { FLDItemAmount(LDItems::ScrapItemId(), 40),
			FLDItemAmount(TEXT("CleanWater"), 10), FLDItemAmount(TEXT("Food"), 10),
			FLDItemAmount(LDItems::OldCoinItemId(), 30) };
		break;
	case 5:
		OutItems = { FLDItemAmount(LDItems::ScrapItemId(), 80),
			FLDItemAmount(TEXT("Herb"), 20), FLDItemAmount(TEXT("CleanWater"), 20),
			FLDItemAmount(LDItems::OldCoinItemId(), 80) };
		break;
	default:
		return false;
	}
	return true;
}

bool ULDCampProsperityComponent::MarkRewardClaimed(int32 Level)
{
	if (!CanClaimLevelReward(Level)) { return false; }
	ClaimedRewardLevels.Add(Level);
	ULDSaveSubsystem::MarkDirty(GetWorld());
	return true;
}

FLDCampProsperitySaveData ULDCampProsperityComponent::ExportState() const
{
	FLDCampProsperitySaveData Data;
	Data.HighestLevel = HighestLevel;
	Data.ClaimedRewardLevels = ClaimedRewardLevels;
	Data.SaveVersion = 1;
	return Data;
}

void ULDCampProsperityComponent::ImportState(const FLDCampProsperitySaveData& Data)
{
	HighestLevel = FMath::Clamp(Data.HighestLevel, 1, MaxProsperityLevel);
	ClaimedRewardLevels.Reset();
	for (int32 Level : Data.ClaimedRewardLevels)
	{
		if (Level >= 2 && Level <= MaxProsperityLevel
			&& !ClaimedRewardLevels.Contains(Level))
		{
			ClaimedRewardLevels.Add(Level);
		}
	}
	// 静默复算当前等级（不广播、不重播 Toast）；历史最高不回退。
	RecalculateNow(true);
	bInitialRecalcDone = true;
}

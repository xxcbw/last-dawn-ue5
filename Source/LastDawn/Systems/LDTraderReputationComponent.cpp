#include "Systems/LDTraderReputationComponent.h"
#include "Systems/LDSaveSubsystem.h" // MarkDirty

// 档位门槛（下标=档序）：熟客约 3~5 天日常买卖可达，老友需持续
// 交易+委托约两周游戏天，生死之交是长线目标。骨架值待真机调。
namespace
{
	constexpr int32 TierThresholds[4] = { 0, 100, 300, 700 };
	constexpr int32 MaxReputationPoints = 9999; // 防溢出/改档天文数字
	// 增益表（下标=档序）：与繁荣度买价折扣连乘时合并最低
	// 0.85*0.88=0.748，集成方建议钳制合并倍率不低于 0.75。
	constexpr float BuyMultByTier[4] = { 1.f, 0.97f, 0.93f, 0.88f };
	constexpr float SellMultByTier[4] = { 1.f, 1.03f, 1.06f, 1.10f };
}

ULDTraderReputationComponent::ULDTraderReputationComponent()
{
	PrimaryComponentTick.bCanEverTick = false; // 纯事件驱动，无 Tick
}

int32 ULDTraderReputationComponent::GetTierThreshold(ELDTraderReputationTier Tier)
{
	return TierThresholds[FMath::Clamp(static_cast<int32>(Tier), 0, 3)];
}

FText ULDTraderReputationComponent::GetTierName(ELDTraderReputationTier Tier)
{
	switch (Tier)
	{
	case ELDTraderReputationTier::Regular: return FText::FromString(TEXT("熟客"));
	case ELDTraderReputationTier::OldFriend: return FText::FromString(TEXT("老友"));
	case ELDTraderReputationTier::Lifelong: return FText::FromString(TEXT("生死之交"));
	default: return FText::FromString(TEXT("陌生"));
	}
}

ELDTraderReputationTier ULDTraderReputationComponent::TierForPoints(int32 Points)
{
	ELDTraderReputationTier Tier = ELDTraderReputationTier::Stranger;
	for (int32 i = 1; i < 4; ++i)
	{
		if (Points >= TierThresholds[i])
		{
			Tier = static_cast<ELDTraderReputationTier>(i);
		}
	}
	return Tier;
}

ELDTraderReputationTier ULDTraderReputationComponent::GetTier() const
{
	// 档位只升不降：点数档与历史最高档取高（衰减不降档的落点）。
	const ELDTraderReputationTier PointsTier = TierForPoints(ReputationPoints);
	// 钳上限防损坏存档把 HighestTier 读成 >3 后价格表越界（2027-01-02 深查补）。
	const uint8 ClampedHighest = FMath::Min<uint8>(static_cast<uint8>(HighestTier), 3);
	return static_cast<uint8>(PointsTier) >= ClampedHighest
		? PointsTier : static_cast<ELDTraderReputationTier>(ClampedHighest);
}

int32 ULDTraderReputationComponent::GetPointsToNextTier() const
{
	const int32 TierIndex = static_cast<int32>(GetTier());
	if (TierIndex >= 3) { return 0; }
	return FMath::Max(0, TierThresholds[TierIndex + 1] - ReputationPoints);
}

float ULDTraderReputationComponent::GetBuyPriceMultiplier() const
{
	return BuyMultByTier[static_cast<int32>(GetTier())];
}

float ULDTraderReputationComponent::GetSellPriceMultiplier() const
{
	return SellMultByTier[static_cast<int32>(GetTier())];
}

int32 ULDTraderReputationComponent::AddReputation(int32 Points)
{
	if (Points <= 0) { return 0; }
	const ELDTraderReputationTier OldTier = GetTier();
	const int32 OldPoints = ReputationPoints;
	ReputationPoints = FMath::Min(ReputationPoints + Points, MaxReputationPoints);
	const int32 Gained = ReputationPoints - OldPoints;
	if (Gained <= 0) { return 0; }

	const ELDTraderReputationTier NewTier = GetTier();
	if (static_cast<uint8>(NewTier) > static_cast<uint8>(HighestTier))
	{
		HighestTier = NewTier;
	}
	ULDSaveSubsystem::MarkDirty(GetWorld());
	OnReputationChanged.Broadcast(ReputationPoints, Gained);
	if (static_cast<uint8>(NewTier) > static_cast<uint8>(OldTier))
	{
		OnTierUp.Broadcast(NewTier, GetTierName(NewTier));
	}
	return Gained;
}

int32 ULDTraderReputationComponent::AdvanceToDay(int32 DayCount)
{
	if (DayCount <= 0) { return 0; } // 天数未知不结算，宁不扣不错扣

	// 每日交易涨点计数跨天重置（同日多次调用幂等）。
	if (DayCount != LastTradeDay)
	{
		LastTradeDay = DayCount;
		DailyTradeRepEarned = 0;
	}

	// 衰减：从未打交道（锚点 0）或宽限期内不扣；只结算尚未
	// 结算过的不活跃天数，且不跌破最高档门槛（档位不降）。
	if (LastInteractionDay <= 0 || DecayPointsPerDay <= 0) { return 0; }
	const int32 DecayStartDay = LastInteractionDay + FMath::Max(DecayGraceDays, 0);
	const int32 FromDay = FMath::Max(LastDecayAppliedDay, DecayStartDay);
	if (DayCount <= FromDay) { return 0; }
	LastDecayAppliedDay = DayCount;

	const int32 Floor = GetTierThreshold(HighestTier);
	const int32 Excess = FMath::Max(0, ReputationPoints - Floor);
	const int32 Decay = FMath::Min(Excess,
		(DayCount - FromDay) * DecayPointsPerDay);
	if (Decay <= 0) { return 0; }
	ReputationPoints -= Decay;
	ULDSaveSubsystem::MarkDirty(GetWorld());
	OnReputationChanged.Broadcast(ReputationPoints, -Decay);
	return Decay;
}

void ULDTraderReputationComponent::TouchInteraction(int32 DayCount)
{
	if (DayCount > 0)
	{
		LastInteractionDay = FMath::Max(LastInteractionDay, DayCount);
		// 打过交道后旧的不活跃段已结算/作废，衰减锚点跟到今天，
		// 防下次 AdvanceToDay 把宽限期内的日子误算进衰减。
		LastDecayAppliedDay = FMath::Max(LastDecayAppliedDay, DayCount);
	}
}

int32 ULDTraderReputationComponent::NotifyTradeCompleted(bool bIsBuy,
	int32 Coins, int32 DayCount)
{
	AdvanceToDay(DayCount); // 先结算跨天衰减/上限重置，再涨本次
	TouchInteraction(DayCount);
	++TotalTradeCount;

	const int32 PerPoint = FMath::Max(bIsBuy ? BuyCoinsPerRepPoint
		: SellCoinsPerRepPoint, 1);
	// 单笔至少 1 点（小额买卖也有反馈），大额按币数比例。
	int32 Points = FMath::Max(1, FMath::Max(Coins, 0) / PerPoint);
	// 每日上限封顶（天数未知时 LastTradeDay 不推进，计数仍封顶，
	// 防集成方漏传 DayCount 时无限刷；正常接线传真天数即每日重置）。
	Points = FMath::Min(Points,
		FMath::Max(0, DailyTradeRepCap - DailyTradeRepEarned));
	if (Points <= 0)
	{
		// 已达每日上限：交易照常成交，只是声望不再涨；计数已变标脏。
		ULDSaveSubsystem::MarkDirty(GetWorld());
		return 0;
	}
	DailyTradeRepEarned += Points;
	return AddReputation(Points);
}

int32 ULDTraderReputationComponent::NotifyCommissionCompleted(FName /*QuestId*/,
	bool bIsTraderCommission, int32 DayCount)
{
	AdvanceToDay(DayCount);
	TouchInteraction(DayCount);
	++TotalCommissionCount;
	// 委托不占每日交易上限（委托有刷新/不可重复守卫防刷）。
	const int32 Points = bIsTraderCommission ? TraderCommissionRepPoints
		: CommissionRepPoints;
	if (Points <= 0)
	{
		ULDSaveSubsystem::MarkDirty(GetWorld());
		return 0;
	}
	return AddReputation(Points);
}

int32 ULDTraderReputationComponent::NotifyNewDay(int32 DayCount)
{
	return AdvanceToDay(DayCount);
}

FLDTraderReputationSaveData ULDTraderReputationComponent::ExportState() const
{
	FLDTraderReputationSaveData Data;
	Data.ReputationPoints = ReputationPoints;
	Data.HighestTier = HighestTier;
	Data.LastInteractionDay = LastInteractionDay;
	Data.LastDecayAppliedDay = LastDecayAppliedDay;
	Data.LastTradeDay = LastTradeDay;
	Data.DailyTradeRepEarned = DailyTradeRepEarned;
	Data.TotalTradeCount = TotalTradeCount;
	Data.TotalCommissionCount = TotalCommissionCount;
	Data.SaveVersion = 1;
	return Data;
}

void ULDTraderReputationComponent::ImportState(
	const FLDTraderReputationSaveData& Data)
{
	ReputationPoints = FMath::Clamp(Data.ReputationPoints, 0, MaxReputationPoints);
	// 最高档取存档与点数档较大者：防旧档/改档让已达档位回退。
	const ELDTraderReputationTier PointsTier = TierForPoints(ReputationPoints);
	HighestTier = static_cast<uint8>(Data.HighestTier)
			>= static_cast<uint8>(PointsTier)
		? Data.HighestTier : PointsTier;
	LastInteractionDay = FMath::Max(Data.LastInteractionDay, 0);
	LastDecayAppliedDay = FMath::Max(Data.LastDecayAppliedDay, 0);
	LastTradeDay = FMath::Max(Data.LastTradeDay, 0);
	DailyTradeRepEarned = FMath::Clamp(Data.DailyTradeRepEarned, 0,
		FMath::Max(DailyTradeRepCap, 0));
	TotalTradeCount = FMath::Max(Data.TotalTradeCount, 0);
	TotalCommissionCount = FMath::Max(Data.TotalCommissionCount, 0);
	// 不广播、不标脏：读档不重播升档 Toast（同繁荣度口径）。
}

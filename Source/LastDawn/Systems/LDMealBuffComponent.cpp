#include "Systems/LDMealBuffComponent.h"
#include "Engine/World.h"
#include "GameFramework/Actor.h"
#include "TimerManager.h"
#include "LDSurvivalComponent.h"
#include "Systems/LDSkillComponent.h"

ULDMealBuffComponent::ULDMealBuffComponent()
{
	PrimaryComponentTick.bCanEverTick = false; // 无 Tick，增益生效时才跑 1Hz 定时器
}

void ULDMealBuffComponent::EndPlay(const EEndPlayReason::Type EndPlayReason)
{
	if (UWorld* World = GetWorld())
	{
		World->GetTimerManager().ClearTimer(BuffTimer);
	}
	Super::EndPlay(EndPlayReason);
}

ELDMealBuffKind ULDMealBuffComponent::MealKindForItem(FName ItemId, float& OutDurationSeconds) const
{
	// 物品 Id 与 LDItemTypes 内置默认表、LDCraftingComponent
	// 内置配方产物三处一致（HerbTea / HeartyStew / FishSoup）。
	if (ItemId == TEXT("HerbTea"))
	{
		OutDurationSeconds = HerbTeaDurationSeconds;
		return ELDMealBuffKind::Warming;
	}
	if (ItemId == TEXT("HeartyStew"))
	{
		OutDurationSeconds = HeartyStewDurationSeconds;
		return ELDMealBuffKind::Satiating;
	}
	if (ItemId == TEXT("FishSoup"))
	{
		OutDurationSeconds = FishSoupDurationSeconds;
		return ELDMealBuffKind::Invigorating;
	}
	if (ItemId == TEXT("FermentedBrew"))
	{
		OutDurationSeconds = FermentedBrewDurationSeconds;
		return ELDMealBuffKind::Bracing;
	}
	// 烈酒（Docs/Still.md）：蒸馏器精馏产出，烈酒暖身
	// 体力恢复 x1.8、300 秒并回暖体温（照壮行口径）
	if (ItemId == TEXT("Spirits"))
	{
		OutDurationSeconds = SpiritsDurationSeconds;
		return ELDMealBuffKind::Fiery;
	}
	// 奶酪炖肉（Docs/CheeseRecipes.md）：复用饱腹种类与营地
	// 炖肉同数值（衰减 x0.5、300 秒），同种连吃只刷新到满
	// 时长不叠乘——奶酪的加工链贵在即时饱食与材料取舍，
	// 不靠增益数值超模。
	if (ItemId == TEXT("CheeseStew"))
	{
		OutDurationSeconds = CheeseStewDurationSeconds;
		return ELDMealBuffKind::Satiating;
	}
	OutDurationSeconds = 0.f;
	return ELDMealBuffKind::None;
}

float ULDMealBuffComponent::DefaultDurationForKind(ELDMealBuffKind Kind) const
{
	switch (Kind)
	{
	case ELDMealBuffKind::Warming:      return HerbTeaDurationSeconds;
	case ELDMealBuffKind::Satiating:    return HeartyStewDurationSeconds;
	case ELDMealBuffKind::Invigorating: return FishSoupDurationSeconds;
	case ELDMealBuffKind::Bracing:      return FermentedBrewDurationSeconds;
	case ELDMealBuffKind::Fiery:        return SpiritsDurationSeconds;
	default:                            return 0.f;
	}
}

bool ULDMealBuffComponent::IsMealItem(FName ItemId) const
{
	float UnusedDuration = 0.f;
	return MealKindForItem(ItemId, UnusedDuration) != ELDMealBuffKind::None;
}

bool ULDMealBuffComponent::NotifyItemConsumed(FName ItemId)
{
	float Duration = 0.f;
	const ELDMealBuffKind Kind = MealKindForItem(ItemId, Duration);
	if (Kind == ELDMealBuffKind::None) return false;
	ApplyBuff(Kind, Duration);
	return true;
}

void ULDMealBuffComponent::ApplyBuff(ELDMealBuffKind Kind, float DurationSeconds)
{
	if (Kind == ELDMealBuffKind::None) return;
	const float BaseDuration = DurationSeconds > 0.f
		? DurationSeconds : DefaultDurationForKind(Kind);
	if (BaseDuration <= 0.f) return;
	// 烹饪熟练度增益：餐食增益时长 +3%/级（10级 x1.27），吃下
	// 时按当时等级一次算定、不回溯已生效增益；1级/无技能组件
	// 恒等。同种刷新下方取 Max 不累加，连吃不重复叠乘。
	float Duration = BaseDuration;
	if (AActor* Owner = GetOwner())
	{
		if (const ULDSkillComponent* Skills =
			Owner->FindComponentByClass<ULDSkillComponent>())
		{
			Duration = BaseDuration
				* Skills->GetCookingBuffDurationMultiplier();
		}
	}

	for (FLDActiveMealBuff& Buff : ActiveBuffs)
	{
		if (Buff.Kind == Kind)
		{
			// 同种不叠层：剩余刷新到满时长（取较大值不累加，
			// 连吃两碗不把 5 分钟刷成 10 分钟）
			Buff.RemainingSeconds = FMath::Max(Buff.RemainingSeconds, Duration);
			Buff.TotalSeconds = FMath::Max(Buff.TotalSeconds, Duration);
			OnMealBuffStarted.Broadcast(Kind, Duration);
			OnMealBuffsChanged.Broadcast();
			RefreshTimer();
			return;
		}
	}
	FLDActiveMealBuff NewBuff;
	NewBuff.Kind = Kind;
	NewBuff.RemainingSeconds = Duration;
	NewBuff.TotalSeconds = Duration;
	ActiveBuffs.Add(NewBuff);
	OnMealBuffStarted.Broadcast(Kind, Duration);
	OnMealBuffsChanged.Broadcast();
	RefreshTimer();
}

void ULDMealBuffComponent::ClearAllBuffs()
{
	if (ActiveBuffs.IsEmpty()) return;
	ActiveBuffs.Reset();
	RefreshTimer();
	OnMealBuffsChanged.Broadcast();
}

bool ULDMealBuffComponent::HasBuff(ELDMealBuffKind Kind) const
{
	for (const FLDActiveMealBuff& Buff : ActiveBuffs)
	{
		if (Buff.Kind == Kind && Buff.RemainingSeconds > 0.f) return true;
	}
	return false;
}

float ULDMealBuffComponent::GetRemainingSeconds(ELDMealBuffKind Kind) const
{
	for (const FLDActiveMealBuff& Buff : ActiveBuffs)
	{
		if (Buff.Kind == Kind) return FMath::Max(Buff.RemainingSeconds, 0.f);
	}
	return 0.f;
}

FText ULDMealBuffComponent::GetBuffDisplayName(ELDMealBuffKind Kind)
{
	switch (Kind)
	{
	case ELDMealBuffKind::Warming:      return FText::FromString(TEXT("暖胃"));
	case ELDMealBuffKind::Satiating:    return FText::FromString(TEXT("饱腹"));
	case ELDMealBuffKind::Invigorating: return FText::FromString(TEXT("振奋"));
	case ELDMealBuffKind::Bracing:      return FText::FromString(TEXT("壮行"));
	case ELDMealBuffKind::Fiery:        return FText::FromString(TEXT("烈酒暖身"));
	default:                            return FText::GetEmpty();
	}
}

FText ULDMealBuffComponent::GetMealDisplayName(ELDMealBuffKind Kind)
{
	switch (Kind)
	{
	case ELDMealBuffKind::Warming:      return FText::FromString(TEXT("草药茶"));
	// 饱腹有两道来源菜（营地炖肉/奶酪炖肉），Toast 用通称
	// 「炖肉」避免吃奶酪炖肉却报营地炖肉。
	case ELDMealBuffKind::Satiating:    return FText::FromString(TEXT("炖肉"));
	case ELDMealBuffKind::Invigorating: return FText::FromString(TEXT("鱼汤"));
	case ELDMealBuffKind::Bracing:      return FText::FromString(TEXT("营地发酵酿"));
	case ELDMealBuffKind::Fiery:        return FText::FromString(TEXT("烈酒"));
	default:                            return FText::GetEmpty();
	}
}

void ULDMealBuffComponent::RefreshTimer()
{
	UWorld* World = GetWorld();
	if (!World) return;
	FTimerManager& Timers = World->GetTimerManager();
	if (ActiveBuffs.IsEmpty())
	{
		Timers.ClearTimer(BuffTimer);
	}
	else if (!Timers.IsTimerActive(BuffTimer))
	{
		Timers.SetTimer(BuffTimer, this, &ULDMealBuffComponent::BuffTimerTick,
			BuffTickInterval, /*bLoop=*/true);
	}
}

void ULDMealBuffComponent::BuffTimerTick()
{
	ULDSurvivalComponent* Survival = GetOwner()
		? GetOwner()->FindComponentByClass<ULDSurvivalComponent>() : nullptr;
	// 死亡即清增益（重生同 Pawn 传送回营地，增益不带进下一条命）；
	// 无生存组件时只做倒计时，不崩。
	if (Survival && !Survival->IsAlive())
	{
		ClearAllBuffs();
		return;
	}

	bool bChanged = false;
	for (int32 i = ActiveBuffs.Num() - 1; i >= 0; --i)
	{
		FLDActiveMealBuff& Buff = ActiveBuffs[i];
		// 暖胃：每拍升体温，舒适上限封顶（与篝火升温同口径，
		// 茶只抗寒不把人暖到过热）
		if ((Buff.Kind == ELDMealBuffKind::Warming
				|| Buff.Kind == ELDMealBuffKind::Fiery) && Survival
			&& Survival->BodyTemperature < Survival->ComfortHighTemperature)
		{
			Survival->AddBodyTemperature(WarmingPerSecond * BuffTickInterval);
		}
		Buff.RemainingSeconds -= BuffTickInterval;
		if (Buff.RemainingSeconds <= 0.f)
		{
			const ELDMealBuffKind ExpiredKind = Buff.Kind;
			ActiveBuffs.RemoveAt(i);
			bChanged = true;
			OnMealBuffExpired.Broadcast(ExpiredKind);
		}
	}
	if (bChanged) OnMealBuffsChanged.Broadcast();
	RefreshTimer(); // 全部到期即停表，回到零轮询
}

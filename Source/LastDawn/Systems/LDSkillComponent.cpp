#include "Systems/LDSkillComponent.h"
#include "GameFramework/Actor.h"
#include "Systems/LDBuildingComponent.h"
#include "Systems/LDCraftingComponent.h"
#include "Systems/LDStoryComponent.h"
#include "Systems/LDSaveSubsystem.h" // MarkDirty

// 累计经验阈值（下标=等级，0 号不用）：升一级所需经验逐级递增
// 约 1.3 倍（100/150/225/325/450/600/800/1050/1350），前期升得
// 快给反馈、后期拉长做长期目标。满级累计 5050 点：以采集为例
// 约采满 280 株、以战斗为例约 337 杀，属数日游玩量级，骨架值
// 待真机手玩校准。只存累计经验，改表不丢已攒进度。
namespace
{
	constexpr int32 LevelXPThresholds[ULDSkillComponent::MaxSkillLevel + 1] =
		{ 0, 0, 100, 250, 475, 800, 1250, 1850, 2650, 3700, 5050 };
	// 单次 AddSkillXP 上限：防蓝图/坏调用一次灌满，正常事件
	// 奖励远小于此（最大单次为大鱼 30 点）。
	constexpr int32 MaxXPPerAward = 1000;
}

ULDSkillComponent::ULDSkillComponent()
{
	PrimaryComponentTick.bCanEverTick = false; // 无 Tick，纯事件驱动
}

void ULDSkillComponent::BeginPlay()
{
	Super::BeginPlay();
	// 绑同体现成委托（AddUnique 防重复绑）：建造放置、篝火烹饪
	// 完成、击杀计数器增量。采集节点无委托（见头文件待集成
	// 调用点），钓鱼/收获在主角既有回调里并列 Notify。
	if (AActor* Owner = GetOwner())
	{
		if (ULDBuildingComponent* Building = Owner->FindComponentByClass<ULDBuildingComponent>())
		{
			Building->OnBuildChanged.AddUniqueDynamic(this, &ULDSkillComponent::HandleBuildChanged);
		}
		if (ULDCraftingComponent* Crafting = Owner->FindComponentByClass<ULDCraftingComponent>())
		{
			Crafting->OnCraftFinished.AddUniqueDynamic(this, &ULDSkillComponent::HandleCraftFinished);
		}
		if (ULDStoryComponent* Story = Owner->FindComponentByClass<ULDStoryComponent>())
		{
			Story->OnCounterChanged.AddUniqueDynamic(this, &ULDSkillComponent::HandleStoryCounterChanged);
			// 击杀基准对齐当前计数器：开局已有计数（读档恢复在
			// 本组件 BeginPlay 之后走 ImportState 再对齐一次）
			// 不当作新击杀发经验。
			LastSeenInfectedKilled = Story->GetCounter(TEXT("InfectedKilled"));
		}
	}
}

// ---- 经验曲线 ----

int32 ULDSkillComponent::LevelForTotalXP(int32 TotalXP)
{
	int32 Level = 1;
	for (int32 L = 2; L <= MaxSkillLevel; ++L)
	{
		if (TotalXP >= LevelXPThresholds[L]) { Level = L; }
	}
	return Level;
}

int32 ULDSkillComponent::TotalXPRequiredForLevel(int32 Level)
{
	return LevelXPThresholds[FMath::Clamp(Level, 1, MaxSkillLevel)];
}

// ---- 经验入口 ----

int32 ULDSkillComponent::AddSkillXP(ELDSkillType Skill, int32 Amount)
{
	if (!IsValidSkill(Skill) || Amount <= 0) { return 0; }
	int32& TotalXP = TotalXPBySkill[static_cast<int32>(Skill)];
	const int32 MaxTotalXP = LevelXPThresholds[MaxSkillLevel];
	if (TotalXP >= MaxTotalXP) { return 0; } // 已满级封顶，不再累积

	const int32 OldLevel = LevelForTotalXP(TotalXP);
	TotalXP = FMath::Min(TotalXP + FMath::Min(Amount, MaxXPPerAward), MaxTotalXP);
	const int32 NewLevel = LevelForTotalXP(TotalXP);

	// 先广播经验变化再逐级广播升级：HUD 条先动、Toast 后出，
	// 连升多级时每级一条 Toast 不合并（正常事件不会连升）。
	OnSkillXPChanged.Broadcast(Skill, NewLevel,
		GetXPIntoCurrentLevel(Skill), GetXPRequiredForNextLevel(Skill));
	for (int32 L = OldLevel + 1; L <= NewLevel; ++L)
	{
		OnSkillLevelUp.Broadcast(Skill, L, GetSkillDisplayName(Skill));
	}
	ULDSaveSubsystem::MarkDirty(GetWorld()); // 合并异步写，不高频写盘
	return NewLevel - OldLevel;
}

void ULDSkillComponent::NotifyGathered(FName /*ItemId*/, int32 Count)
{
	if (Count <= 0) { return; }
	AddSkillXP(ELDSkillType::Gathering, Count * GatherXPPerItem);
}

void ULDSkillComponent::NotifyCropHarvested(int32 YieldCount)
{
	if (YieldCount <= 0) { return; }
	AddSkillXP(ELDSkillType::Gathering, YieldCount * CropHarvestXPPerYield);
}

void ULDSkillComponent::NotifyKilled(FName /*InfectedType*/)
{
	AddSkillXP(ELDSkillType::Combat, CombatXPPerKill);
}

void ULDSkillComponent::NotifyBuilt(FName /*PieceId*/)
{
	AddSkillXP(ELDSkillType::Building, BuildXPPerPiece);
}

void ULDSkillComponent::NotifyFishCaught(bool bIsBigFish, bool bIsJunk)
{
	AddSkillXP(ELDSkillType::Fishing,
		bIsBigFish ? FishingXPBigFish : (bIsJunk ? FishingXPJunk : FishingXPSmallFish));
}

void ULDSkillComponent::NotifyCooked(FName /*RecipeId*/, int32 OutputCount)
{
	AddSkillXP(ELDSkillType::Cooking,
		FMath::Max(1, OutputCount) * CookingXPPerCraft);
}

// ---- 现成委托回调 ----

void ULDSkillComponent::HandleBuildChanged(FGuid PieceId, bool bPlaced)
{
	// 只认真实放置：拆除/倒塌 bPlaced=false；读档重生广播的
	// PieceId 是无效 FGuid()，一并挡掉防读档刷建造经验。
	if (!bPlaced || !PieceId.IsValid()) { return; }
	AddSkillXP(ELDSkillType::Building, BuildXPPerPiece);
}

void ULDSkillComponent::HandleCraftFinished(FName RecipeId, FLDItemAmount Output)
{
	// 只认篝火站配方（烹饪）；工作台/随身制作不给烹饪经验。
	// 配方查不到（表被蓝图改掉等）不猜、不给。
	AActor* Owner = GetOwner();
	ULDCraftingComponent* Crafting = Owner
		? Owner->FindComponentByClass<ULDCraftingComponent>() : nullptr;
	const FLDCraftRecipe* Recipe = Crafting ? Crafting->FindRecipe(RecipeId) : nullptr;
	if (!Recipe || Recipe->RequiredStation != FName(TEXT("Campfire"))) { return; }
	NotifyCooked(RecipeId, Output.Count);
}

void ULDSkillComponent::HandleStoryCounterChanged(FName CounterId, int32 NewValue)
{
	if (CounterId != FName(TEXT("InfectedKilled"))) { return; }
	const int32 Delta = NewValue - LastSeenInfectedKilled;
	LastSeenInfectedKilled = NewValue;
	// 只认正增量：计数器变小（读了更早的档）只重对基准不给
	// 经验；单次增量异常大（蓝图批量改计数器）钳到 10 杀，
	// 防一次灌满战斗熟练度。
	if (Delta <= 0) { return; }
	AddSkillXP(ELDSkillType::Combat,
		FMath::Min(Delta, 10) * CombatXPPerKill);
}

// ---- 查询 ----

int32 ULDSkillComponent::GetSkillLevel(ELDSkillType Skill) const
{
	return IsValidSkill(Skill)
		? LevelForTotalXP(TotalXPBySkill[static_cast<int32>(Skill)]) : 1;
}

int32 ULDSkillComponent::GetTotalXP(ELDSkillType Skill) const
{
	return IsValidSkill(Skill)
		? TotalXPBySkill[static_cast<int32>(Skill)] : 0;
}

int32 ULDSkillComponent::GetXPIntoCurrentLevel(ELDSkillType Skill) const
{
	if (!IsValidSkill(Skill)) { return 0; }
	const int32 Level = GetSkillLevel(Skill);
	if (Level >= MaxSkillLevel) { return 0; }
	return GetTotalXP(Skill) - LevelXPThresholds[Level];
}

int32 ULDSkillComponent::GetXPRequiredForNextLevel(ELDSkillType Skill) const
{
	if (!IsValidSkill(Skill)) { return 0; }
	const int32 Level = GetSkillLevel(Skill);
	if (Level >= MaxSkillLevel) { return 0; }
	return LevelXPThresholds[Level + 1] - LevelXPThresholds[Level];
}

float ULDSkillComponent::GetLevelProgress01(ELDSkillType Skill) const
{
	if (!IsValidSkill(Skill)) { return 0.f; }
	if (GetSkillLevel(Skill) >= MaxSkillLevel) { return 1.f; }
	const int32 Required = GetXPRequiredForNextLevel(Skill);
	return Required > 0
		? FMath::Clamp(static_cast<float>(GetXPIntoCurrentLevel(Skill))
			/ static_cast<float>(Required), 0.f, 1.f)
		: 0.f;
}

FText ULDSkillComponent::GetSkillDisplayName(ELDSkillType Skill)
{
	switch (Skill)
	{
	case ELDSkillType::Gathering: return FText::FromString(TEXT("采集"));
	case ELDSkillType::Combat:    return FText::FromString(TEXT("战斗"));
	case ELDSkillType::Building:  return FText::FromString(TEXT("建造"));
	case ELDSkillType::Fishing:   return FText::FromString(TEXT("钓鱼"));
	case ELDSkillType::Cooking:   return FText::FromString(TEXT("烹饪"));
	default:                      return FText::FromString(TEXT("熟练度"));
	}
}

FText ULDSkillComponent::GetBenefitSummaryText(ELDSkillType Skill) const
{
	const int32 Steps = BenefitSteps(Skill);
	FString Text;
	switch (Skill)
	{
	case ELDSkillType::Gathering:
		Text = FString::Printf(TEXT("采集产量 +%d%%"), Steps * 2); break;
	case ELDSkillType::Combat:
		Text = FString::Printf(TEXT("战斗伤害 +%d%%"), Steps); break;
	case ELDSkillType::Building:
		Text = FString::Printf(TEXT("建造造价 -%d%% · 构件耐久 +%d%%"),
			Steps, Steps * 2); break;
	case ELDSkillType::Fishing:
		Text = FString::Printf(TEXT("大鱼概率 +%d%%"), Steps); break;
	case ELDSkillType::Cooking:
		Text = FString::Printf(TEXT("餐食增益时长 +%d%%"), Steps * 3); break;
	default:
		break;
	}
	return FText::FromString(Text);
}

// ---- 增益数值 ----

int32 ULDSkillComponent::BenefitSteps(ELDSkillType Skill) const
{
	return FMath::Clamp(GetSkillLevel(Skill) - 1, 0, MaxSkillLevel - 1);
}

float ULDSkillComponent::GetGatherYieldMultiplier() const
{
	return 1.f + 0.02f * BenefitSteps(ELDSkillType::Gathering);
}

float ULDSkillComponent::GetGatherBonusYieldChance() const
{
	return 0.02f * BenefitSteps(ELDSkillType::Gathering);
}

float ULDSkillComponent::GetCombatDamageMultiplier() const
{
	return 1.f + 0.01f * BenefitSteps(ELDSkillType::Combat);
}

float ULDSkillComponent::GetBuildCostMultiplier() const
{
	return 1.f - 0.01f * BenefitSteps(ELDSkillType::Building);
}

float ULDSkillComponent::GetBuildDurabilityMultiplier() const
{
	return 1.f + 0.02f * BenefitSteps(ELDSkillType::Building);
}

float ULDSkillComponent::GetFishingBigFishChanceBonus() const
{
	return 0.01f * BenefitSteps(ELDSkillType::Fishing);
}

float ULDSkillComponent::GetCookingBuffDurationMultiplier() const
{
	return 1.f + 0.03f * BenefitSteps(ELDSkillType::Cooking);
}

// ---- 存档 ----

FLDSkillSaveData ULDSkillComponent::ExportState() const
{
	FLDSkillSaveData Data;
	Data.SaveVersion = 1;
	for (int32 Index = 0; Index < SkillCount; ++Index)
	{
		FLDSkillSaveEntry Entry;
		Entry.Skill = static_cast<ELDSkillType>(Index);
		Entry.TotalXP = TotalXPBySkill[Index];
		Data.Skills.Add(Entry);
	}
	return Data;
}

void ULDSkillComponent::ImportState(const FLDSkillSaveData& Data)
{
	// 逐项恢复：坏技能值/重复项跳过，缺项保留当前值——绝不拿
	// 空/残缺数据整包清零已有熟练度。不广播、不标脏（读档不
	// 重播升级 Toast，口径同成就/繁荣度）。
	bool bSeen[SkillCount] = { false, false, false, false, false };
	for (const FLDSkillSaveEntry& Entry : Data.Skills)
	{
		if (!IsValidSkill(Entry.Skill)) { continue; }
		const int32 Index = static_cast<int32>(Entry.Skill);
		if (bSeen[Index]) { continue; }
		bSeen[Index] = true;
		TotalXPBySkill[Index] = FMath::Clamp(Entry.TotalXP,
			0, LevelXPThresholds[MaxSkillLevel]);
	}
	// 击杀基准对齐 Story 当前计数器（存档子系统在 Story 恢复
	// 之后才调本函数）：读档后第一杀按真实增量给经验。
	if (AActor* Owner = GetOwner())
	{
		if (ULDStoryComponent* Story = Owner->FindComponentByClass<ULDStoryComponent>())
		{
			LastSeenInfectedKilled = Story->GetCounter(TEXT("InfectedKilled"));
		}
	}
}

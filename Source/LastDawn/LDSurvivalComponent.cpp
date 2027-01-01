#include "LDSurvivalComponent.h"
#include "Audio/LDAudioManager.h"
#include "Combat/LDCameraShake.h"
#include "Kismet/GameplayStatics.h"
#include "LDDayNightCycle.h"
#include "LDPlayerCharacter.h"
#include "World/LDWeatherSystem.h"
#include "Systems/LDInfectionComponent.h"
#include "Systems/LDWoundComponent.h"
#include "Systems/LDMealBuffComponent.h"
#include "Systems/LDCampProsperityComponent.h"
#include "Systems/LDDifficultySettings.h"
#include "Systems/LDSeasonComponent.h" // 四季体温中性点平移（只接中性点一条）

ULDSurvivalComponent::ULDSurvivalComponent()
{
	PrimaryComponentTick.bCanEverTick = true;
	// 降频 tick 省电：生存数值不需要每帧算
	PrimaryComponentTick.TickInterval = 0.25f;
}

void ULDSurvivalComponent::TickComponent(float DeltaTime, ELevelTick, FActorComponentTickFunction*)
{
	Super::TickComponent(DeltaTime, ELevelTick::LEVELTICK_All, nullptr);
	if (!IsAlive()) return;
	// 篝火餐食增益倍率（饱腹减衰减/振奋加体力恢复，纯查询）：
	// 与感染值倍率同口径在本既有降频 Tick 里相乘，不另开轮询。
	const ULDMealBuffComponent* MealBuff = GetOwner()
		? GetOwner()->FindComponentByClass<ULDMealBuffComponent>() : nullptr;
	float DecayScale = MealBuff ? MealBuff->GetFoodWaterDecayMultiplier() : 1.f;
	// 难度生存消耗倍率：只对玩家本体（感染者/NPC 共用本组件，
	// 不让难度改它们的数值）；与餐食倍率连乘。标准档 1.0 恒等。
	// 只缩放饥饿/口渴衰减，见底后掉血速率三档一致。
	if (Cast<ALDPlayerCharacter>(GetOwner()))
	{
		DecayScale *= ULDDifficultySettings::GetSurvivalDecayMultiplier();
	}
	Food = FMath::Clamp(Food - FoodDecayPerSec * DecayScale * DeltaTime, 0.f, MaxFood);
	Water = FMath::Clamp(Water - WaterDecayPerSec * DecayScale * DeltaTime, 0.f, MaxWater);
	float StaminaRegenScale = MealBuff ? MealBuff->GetStaminaRegenMultiplier() : 1.f;
	if (const ULDInfectionComponent* Infection =
			GetOwner() ? GetOwner()->FindComponentByClass<ULDInfectionComponent>() : nullptr)
	{
		StaminaRegenScale *= Infection->GetStaminaRegenMultiplier();
	}
	// 伤势体力惩罚（失血/骨折拖慢回气）与感染倍率连乘；
	// 感染者/NPC 无伤势组件跳过，行为不变（同感染接法，
	// FindComponentByClass 取拥有者组件）。
	if (const ULDWoundComponent* Wound =
			GetOwner() ? GetOwner()->FindComponentByClass<ULDWoundComponent>() : nullptr)
	{
		StaminaRegenScale *= Wound->GetStaminaRegenMultiplier();
	}
	// 营地繁荣度增益（v17）：仅营地内（点燃篝火半径内）体力
	// 恢复倍率与感染/餐食连乘、生命缓慢回复；饱食或水分见底
	// 时不回血（防饿着回血）。无繁荣度组件（感染者/NPC）跳过，
	// 行为与集成前一致。骨架值待真机回校。
	const ULDCampProsperityComponent* Prosperity = GetOwner()
		? GetOwner()->FindComponentByClass<ULDCampProsperityComponent>() : nullptr;
	const bool bInCamp = Prosperity && Prosperity->IsOwnerInCamp();
	if (bInCamp)
	{
		StaminaRegenScale *= Prosperity->GetCampStaminaRegenMultiplier();
	}
	Stamina = FMath::Clamp(Stamina + StaminaRegenPerSec * StaminaRegenScale * DeltaTime, 0.f, MaxStamina);
	if (bInCamp && Food > 0.f && Water > 0.f)
	{
		const float RegenPerSec = Prosperity->GetCampHealthRegenPerSec();
		if (RegenPerSec > 0.f) Heal(RegenPerSec * DeltaTime);
	}
	// 体温只对玩家：感染者/NPC 共用本组件，夜里不该自己冻死/过热死
	if (Cast<ALDPlayerCharacter>(GetOwner()))
	{
		UpdateBodyTemperature(DeltaTime);
	}
	if (Food <= 0.f || Water <= 0.f)
	{
		// 饥饿/口渴持续掉血不是冲击伤害：静默扣血，不播受伤音效
		//（否则每 0.25s 一跳会把受伤声刷成背景音）。来源按当前
		// 哪项见底区分（两项都见底记 HungerAndThirst），饿死/渴死
		// 时死亡界面能写真实死因。
		const ELDDamageSource Source = (Food <= 0.f && Water <= 0.f)
			? ELDDamageSource::HungerAndThirst
			: (Food <= 0.f ? ELDDamageSource::Hunger : ELDDamageSource::Thirst);
		ApplyDamageFromSource(StarveDamagePerSec * DeltaTime,
			/*bAudibleHurt=*/false, Source, FString());
	}
}

void ULDSurvivalComponent::UpdateBodyTemperature(float DeltaTime)
{
	// 昼夜/天气 Actor 弱引用缓存：找到后零查找开销；关卡未放或
	// 尚未生成时 5s 节流重试，不在 0.25s Tick 里全图扫描。
	if (!CachedDayNight.IsValid() || !CachedWeather.IsValid())
	{
		EnvLookupCooldown -= DeltaTime;
		if (EnvLookupCooldown <= 0.f)
		{
			EnvLookupCooldown = 5.f;
			if (!CachedDayNight.IsValid())
			{
				CachedDayNight = Cast<ALDDayNightCycle>(
					UGameplayStatics::GetActorOfClass(this, ALDDayNightCycle::StaticClass()));
			}
			if (!CachedWeather.IsValid())
			{
				CachedWeather = Cast<ALDWeatherSystem>(
					UGameplayStatics::GetActorOfClass(this, ALDWeatherSystem::StaticClass()));
			}
		}
	}
	const bool bNight = CachedDayNight.IsValid() && CachedDayNight->IsNight();
	const ELDWeather Weather = CachedWeather.IsValid()
		? CachedWeather->CurrentWeather : ELDWeather::Clear;

	// 四季体温基线（2027-01-01 集成批）：只接中性点偏移
	// 一条——白天回升目标与下方散热下限同步平移到
	// NeutralBodyTemperature + 偏移（冬平衡 38/夏 56，
	// 推导见 Docs/SeasonSystem.md）；禁止再接速率式
	// GetAmbientTemperatureOffsetPerSec（双接双重叠加）。
	// 本函数已有玩家守卫（TickComponent 只对主角调用），
	// 同体查找仿繁荣度口径；找不到组件偏移 0、行为与
	// 接线前一致。寒潮/湿身/淋雨降温口径全不动，季节只
	// 平移平衡点、不参与寒潮差额结算。
	const ULDSeasonComponent* Season = GetOwner()
		? GetOwner()->FindComponentByClass<ULDSeasonComponent>() : nullptr;
	const float SeasonNeutral = NeutralBodyTemperature
		+ (Season ? Season->GetSeasonNeutralTemperatureOffset() : 0.f);

	// 环境升降温（篝火升温走 ApplyCampfireWarmth，不在此查篝火）
	if (bNight)
	{
		BodyTemperature -= NightCoolingPerSec * DeltaTime;
	}
	else if (BodyTemperature < SeasonNeutral)
	{
		// 白天向季节中性回升，不越过（白天不会把人晒过热）
		BodyTemperature = FMath::Min(SeasonNeutral,
			BodyTemperature + DayRecoveryPerSec * DeltaTime);
	}
	if (Weather == ELDWeather::Rain)
	{
		BodyTemperature -= RainCoolingPerSec * DeltaTime; // 淋雨失温
	}
	else if (Weather == ELDWeather::DustStorm)
	{
		BodyTemperature -= DustCoolingPerSec * DeltaTime; // 沙尘小降
	}
	if (BodyTemperature > ComfortHighTemperature)
	{
		// 过热散热：离开篝火后向季节中性回落，不越过下限
		BodyTemperature = FMath::Max(SeasonNeutral,
			BodyTemperature - HeatDissipationPerSec * DeltaTime);
	}
	BodyTemperature = FMath::Clamp(BodyTemperature, 0.f, MaxBodyTemperature);

	// 过低/过高缓慢扣血：非冲击伤害，静默扣血不播受伤音效/不震屏
	//（与饥饿/口渴同口径）；来源分开记，死亡界面写真实死因。
	if (BodyTemperature <= ColdDamageThreshold)
	{
		ApplyDamageFromSource(ColdDamagePerSec * DeltaTime,
			/*bAudibleHurt=*/false, ELDDamageSource::Hypothermia, FString());
	}
	else if (BodyTemperature >= HeatDamageThreshold)
	{
		ApplyDamageFromSource(HeatDamagePerSec * DeltaTime,
			/*bAudibleHurt=*/false, ELDDamageSource::Hyperthermia, FString());
	}
}

void ULDSurvivalComponent::ApplyCampfireWarmth(float Warmth01, float DeltaSeconds)
{
	if (!IsAlive() || DeltaSeconds <= 0.f)
	{
		return;
	}
	// Warmth01 中心 1、边缘 0；折算保留边缘基础取暖，WarmRadius 内
	// 处处净升温。高于舒适上限后升温打折（出汗/避火），站篝火边
	// 烹饪不会被烤伤；贴中心久站仍可缓慢过热，由散热/扣血口径兜底。
	float Rate = CampfireWarmPerSec * (0.25f + 0.75f * FMath::Clamp(Warmth01, 0.f, 1.f));
	if (BodyTemperature > ComfortHighTemperature)
	{
		Rate *= 0.35f;
	}
	BodyTemperature = FMath::Clamp(
		BodyTemperature + Rate * DeltaSeconds, 0.f, MaxBodyTemperature);
}

void ULDSurvivalComponent::AddBodyTemperature(float Delta)
{
	if (!IsAlive() || Delta == 0.f) return;
	BodyTemperature = FMath::Clamp(BodyTemperature + Delta, 0.f, MaxBodyTemperature);
}

void ULDSurvivalComponent::ApplyDamage(float Amount, bool bAudibleHurt)
{
	ApplyDamageFromSource(Amount, bAudibleHurt,
		ELDDamageSource::Unknown, FString());
}

void ULDSurvivalComponent::ApplyDamageFromSource(float Amount,
	bool bAudibleHurt, ELDDamageSource Source, const FString& SourceDetail)
{
	if (Amount <= 0.f || !IsAlive()) return;
	// 先记来源再扣血：致命一击在下方同步广播 OnDeath，HUD 在广播
	// 里读 GetDeathCauseText 时拿到的必须是这一击的来源。
	LastDamageSource = Source;
	LastDamageSourceDetail = SourceDetail;
	Health = FMath::Clamp(Health - Amount, 0.f, MaxHealth);
	// 玩家受伤音效只在真实扣血后播（上方已挡 Amount<=0/已死）；
	// 节流（350ms）与并发由音频管理器负责，这里不另设计时。
	// 只认玩家角色本体：感染者/NPC 的生存组件走同一函数不播。
	// 受伤震屏与音效同门槛（bAudibleHurt）：冲击伤害才震，
	// 饥饿/口渴/DoT 跳伤不震；开关/幅度/热降级减弱在
	// ULDCameraShakeStatics 内统一处理（关开关完全不震）。
	// 所有玩家伤害路径（受击组件结算、感染者/Boss 直扣、
	// 无受击组件兜底）都汇到本函数，故只接这一处即全覆盖。
	if (ALDPlayerCharacter* Player = Cast<ALDPlayerCharacter>(GetOwner()))
	{
		if (bAudibleHurt)
		{
			if (ULDAudioManager* Audio = ULDAudioManager::Get(this))
			{
				Audio->PlayPlayerHurt();
			}
			ULDCameraShakeStatics::PlayHurtShake(Player, Amount);
		}
	}
	if (Health <= 0.f && !bDeathFired)
	{
		bDeathFired = true;
		OnDeath.Broadcast();
	}
}

FText ULDSurvivalComponent::GetDeathCauseText() const
{
	const FString& Detail = LastDamageSourceDetail;
	switch (LastDamageSource)
	{
	case ELDDamageSource::Infected:
		return FText::FromString(Detail.IsEmpty()
			? TEXT("感染者撕开了你的防线，你倒在了长夜里。")
			: FString::Printf(TEXT("%s撕开了你的防线，你倒在了长夜里。"), *Detail));
	case ELDDamageSource::EliteInfected:
		// 明细由分类层带种类（如「血月精英疾跑者」）；为空时用
		// 通用精英说法，与普通感染者文案明确区分。
		return FText::FromString(Detail.IsEmpty()
			? TEXT("被血月精英感染者撕碎，你倒在了长夜里。")
			: FString::Printf(TEXT("被%s撕碎，你倒在了长夜里。"), *Detail));
	case ELDDamageSource::Boss:
		return FText::FromString(Detail.IsEmpty()
			? TEXT("那个庞然大物碾碎了最后的防线，你倒在了长夜里。")
			: FString::Printf(TEXT("%s碾碎了最后的防线，你倒在了长夜里。"), *Detail));
	case ELDDamageSource::Poison:
		return FText::FromString(Detail.IsEmpty()
			? TEXT("毒液在血管里烧完了最后一口气，你倒在了长夜里。")
			: FString::Printf(TEXT("%s在血管里烧完了最后一口气，你倒在了长夜里。"), *Detail));
	case ELDDamageSource::Hunger:
		return FText::FromString(TEXT("饥饿先于感染者找上了你——你倒在了长夜里，胃里空空如也。"));
	case ELDDamageSource::Thirst:
		return FText::FromString(TEXT("干渴耗尽了你最后一丝力气，你倒在了长夜里。"));
	case ELDDamageSource::HungerAndThirst:
		return FText::FromString(TEXT("饥饿与干渴一起耗尽了你，你倒在了长夜里。"));
	case ELDDamageSource::Weapon:
		return FText::FromString(Detail.IsEmpty()
			? TEXT("武器夺走了你的命，你倒在了长夜里。")
			: FString::Printf(TEXT("%s夺走了你的命，你倒在了长夜里。"), *Detail));
	case ELDDamageSource::Hypothermia:
		return FText::FromString(TEXT("寒意一点点夺走了你的体温，你倒在了长夜里，再没能暖回来。"));
	case ELDDamageSource::Hyperthermia:
		return FText::FromString(TEXT("燥热耗尽了你最后一丝力气，你倒在了长夜里。"));
	case ELDDamageSource::Infection:
		return FText::FromString(TEXT("感染一点点吞没了你——你倒在了长夜里，成了自己最怕的样子。"));
	case ELDDamageSource::Radiation:
		return FText::FromString(TEXT("辐射一点点烧穿了你——你倒在了污染区里，再没能走出来。"));
	case ELDDamageSource::Fall:
		return FText::FromString(TEXT("一次坠落夺走了你的命，你倒在了长夜里，再没能爬起来。"));
	case ELDDamageSource::MotorcycleCrash:
		return FText::FromString(TEXT("摩托在废墟里翻了车，你倒在了长夜里，再没能爬起来。"));
	case ELDDamageSource::Bleeding:
		return FText::FromString(TEXT("血一点点流干了，你倒在了长夜里。"));
	case ELDDamageSource::Environment:
		return FText::FromString(TEXT("长夜的荒野吞没了你。"));
	case ELDDamageSource::Unknown:
	default:
		return FText::FromString(TEXT("你倒在了长夜里，没人看清是什么夺走了你。"));
	}
}

void ULDSurvivalComponent::Heal(float Amount)  { Health = FMath::Clamp(Health + Amount, 0.f, MaxHealth); }
void ULDSurvivalComponent::Eat(float Amount)   { Food   = FMath::Clamp(Food + Amount, 0.f, MaxFood); }
void ULDSurvivalComponent::Drink(float Amount) { Water  = FMath::Clamp(Water + Amount, 0.f, MaxWater); }
bool ULDSurvivalComponent::DrainStamina(float Amount)
{
	if (Stamina <= 0.f) return false;
	Stamina = FMath::Clamp(Stamina - Amount, 0.f, MaxStamina);
	return Stamina > 0.f;
}
void ULDSurvivalComponent::RestoreStaminaFull()
{
	if (IsAlive()) Stamina = MaxStamina;
}
void ULDSurvivalComponent::RestoreFull()
{
	Health = MaxHealth; Food = MaxFood; Water = MaxWater; Stamina = MaxStamina;
	BodyTemperature = NeutralBodyTemperature; // 重生/池复用回到中性体温
	bDeathFired = false;
	// 新的一条命：清掉上一条命的伤害来源，防死因串话。
	LastDamageSource = ELDDamageSource::Unknown;
	LastDamageSourceDetail.Empty();
}

#include "Systems/LDLightAttractionComponent.h"
#include "Engine/World.h"
#include "GameFramework/Actor.h"
#include "Kismet/GameplayStatics.h"
#include "TimerManager.h"
#include "LDDayNightCycle.h"
#include "LDPlayerCharacter.h" // IsFlashlightOn（手电状态唯一口径）
#include "LDQualitySettings.h" // 流畅档/热降级降频判定
#include "World/LDCampfire.h"
#include "World/LDCandleStand.h" // 烛光吸引扫描列（v40）
#include "World/LDKiln.h" // 窑火吸引扫描列（v41）
#include "World/LDSmokehouse.h" // 熏肉烟火吸引扫描列（v41）
#include "World/LDGlassworks.h" // 玻璃工坊炉火吸引扫描列（v44）
#include "World/LDOilPress.h" // 榨油坊油脂气味吸引扫描列（v45，取 max 不叠加）
#include "World/LDPottery.h" // 陶器坊窑火吸引扫描列（v46，取 max 不叠加）
#include "World/LDStill.h" // 蒸馏器炉火吸引扫描列（v51，取 max 不叠加）

ULDLightAttractionComponent::ULDLightAttractionComponent()
{
	PrimaryComponentTick.bCanEverTick = false; // 无 Tick，1Hz 定时器+事件即时刷新
}

void ULDLightAttractionComponent::BeginPlay()
{
	Super::BeginPlay();
	// 首拍抑制 Toast：开局/读档手电已开着时 HUD 可能还没
	// 绑上委托，提示留给下一次主动开灯的上升沿（文件头）。
	Evaluate(/*bSuppressToast=*/true);
}

void ULDLightAttractionComponent::EndPlay(const EEndPlayReason::Type EndPlayReason)
{
	if (UWorld* World = GetWorld())
	{
		World->GetTimerManager().ClearTimer(EvaluateTimer);
	}
	Super::EndPlay(EndPlayReason);
}

void ULDLightAttractionComponent::RefreshExposure()
{
	Evaluate(/*bSuppressToast=*/false);
}

float ULDLightAttractionComponent::DesiredEvaluateInterval() const
{
	// 流畅档或热降级中：评估降频，静默不弹窗（热降级
	// 口径）；判定只读画质设置静态接口，零额外开销。
	const bool bReduced = ULDQualitySettings::GetCurrentTier() == ELDQualityTier::Smooth
		|| ULDQualitySettings::GetThermalStep() > 0;
	return FMath::Max(bReduced ? ReducedEvaluateIntervalSeconds
		: EvaluateIntervalSeconds, 0.2f);
}

void ULDLightAttractionComponent::EnsureTimerInterval(float IntervalSeconds)
{
	if (FMath::IsNearlyEqual(CurrentTimerInterval, IntervalSeconds)
		&& EvaluateTimer.IsValid())
	{
		return;
	}
	UWorld* World = GetWorld();
	if (!World)
	{
		return;
	}
	CurrentTimerInterval = IntervalSeconds;
	World->GetTimerManager().SetTimer(EvaluateTimer, this,
		&ULDLightAttractionComponent::RefreshExposure,
		IntervalSeconds, /*bLoop=*/true, IntervalSeconds);
}

float ULDLightAttractionComponent::ComputeNightFactor01()
{
	if (!CachedDayNight.IsValid())
	{
		CachedDayNight = Cast<ALDDayNightCycle>(
			UGameplayStatics::GetActorOfClass(
				this, ALDDayNightCycle::StaticClass()));
	}
	const ALDDayNightCycle* DayNight = CachedDayNight.Get();
	if (!DayNight)
	{
		return bAssumeNightWhenNoDayNight ? 1.f : 0.f;
	}
	if (DayNight->IsNight())
	{
		return 1.f;
	}
	// 低光照时段：入夜前 1 游戏小时（黄昏）/黎明后 1 游戏
	// 小时（清晨），与 IsNight 共用 DawnHour/DuskHour 常量。
	const float TimeOfDay = DayNight->TimeOfDay;
	const bool bShoulder =
		(TimeOfDay >= ALDDayNightCycle::DuskHour - 1.f
			&& TimeOfDay < ALDDayNightCycle::DuskHour)
		|| (TimeOfDay >= ALDDayNightCycle::DawnHour
			&& TimeOfDay < ALDDayNightCycle::DawnHour + 1.f);
	return bShoulder ? FMath::Clamp(ShoulderFactor, 0.f, 1.f) : 0.f;
}

float ULDLightAttractionComponent::ComputeCampfireFalloff01(
	const FVector& OwnerLocation, double NowSeconds)
{
	// 位移门 + 间隔门：都没触发就只读缓存（静止守篝火时
	// 每拍只查 IsLit/距离，不全图扫描）。
	const bool bNeedRescan = !bHasCampfireScan
		|| FVector::Dist2D(OwnerLocation, LastCampfireScanLocation)
			> CampfireRescanMoveDistance
		|| NowSeconds - LastCampfireScanTimeSeconds
			>= CampfireRescanIntervalSeconds;
	if (bNeedRescan)
	{
		CachedCampfires.Reset();
		TArray<AActor*> Campfires;
		UGameplayStatics::GetAllActorsOfClass(GetWorld(),
			ALDCampfire::StaticClass(), Campfires);
		for (AActor* Actor : Campfires)
		{
			if (ALDCampfire* Campfire = Cast<ALDCampfire>(Actor))
			{
				CachedCampfires.Add(TWeakObjectPtr<ALDCampfire>(Campfire));
			}
		}
		// 同一次重扫顺带扫烛台（同一位移门/间隔门，不新增
		// 扫描频率）；ComputeCandleBonus 只读此缓存
		CachedCandleStands.Reset();
		TArray<AActor*> CandleStands;
		UGameplayStatics::GetAllActorsOfClass(GetWorld(),
			ALDCandleStand::StaticClass(), CandleStands);
		for (AActor* Actor : CandleStands)
		{
			if (ALDCandleStand* CandleStand = Cast<ALDCandleStand>(Actor))
			{
				CachedCandleStands.Add(TWeakObjectPtr<ALDCandleStand>(CandleStand));
			}
		}
		// 同一次重扫顺带扫土窑/熏肉架（v41，同一位移门/间
		// 隔门，不新增扫描频率）；ComputeKilnBonus/
		// ComputeSmokehouseBonus 只读此缓存
		CachedKilns.Reset();
		TArray<AActor*> Kilns;
		UGameplayStatics::GetAllActorsOfClass(GetWorld(),
			ALDKiln::StaticClass(), Kilns);
		for (AActor* Actor : Kilns)
		{
			if (ALDKiln* Kiln = Cast<ALDKiln>(Actor))
			{
				CachedKilns.Add(TWeakObjectPtr<ALDKiln>(Kiln));
			}
		}
		CachedSmokehouses.Reset();
		TArray<AActor*> Smokehouses;
		UGameplayStatics::GetAllActorsOfClass(GetWorld(),
			ALDSmokehouse::StaticClass(), Smokehouses);
		for (AActor* Actor : Smokehouses)
		{
			if (ALDSmokehouse* Smokehouse = Cast<ALDSmokehouse>(Actor))
			{
				CachedSmokehouses.Add(TWeakObjectPtr<ALDSmokehouse>(Smokehouse));
			}
		}
		// 同一次重扫顺带扫玻璃工坊（v44，同一位移门/间隔
		// 门，不新增扫描频率）；ComputeGlassworksBonus 只读
		// 此缓存
		CachedGlassworks.Reset();
		TArray<AActor*> GlassworksList;
		UGameplayStatics::GetAllActorsOfClass(GetWorld(),
			ALDGlassworks::StaticClass(), GlassworksList);
		for (AActor* Actor : GlassworksList)
		{
			if (ALDGlassworks* Glassworks = Cast<ALDGlassworks>(Actor))
			{
				CachedGlassworks.Add(TWeakObjectPtr<ALDGlassworks>(Glassworks));
			}
		}
		// 同一次重扫顺带扫榨油坊（v45，同一位移门/间隔
		// 门，不新增扫描频率）；ComputeOilPressScentBonus
		// 只读此缓存
		CachedOilPresses.Reset();
		TArray<AActor*> OilPressList;
		UGameplayStatics::GetAllActorsOfClass(GetWorld(),
			ALDOilPress::StaticClass(), OilPressList);
		for (AActor* Actor : OilPressList)
		{
			if (ALDOilPress* OilPress = Cast<ALDOilPress>(Actor))
			{
				CachedOilPresses.Add(TWeakObjectPtr<ALDOilPress>(OilPress));
			}
		}
		// 同一次重扫顺带扫陶器坊（v46，同一位移门/间隔
		// 门，不新增扫描频率）；ComputePotteryBonus 只读
		// 此缓存
		CachedPotteries.Reset();
		TArray<AActor*> PotteryList;
		UGameplayStatics::GetAllActorsOfClass(GetWorld(),
			ALDPottery::StaticClass(), PotteryList);
		for (AActor* Actor : PotteryList)
		{
			if (ALDPottery* Pottery = Cast<ALDPottery>(Actor))
			{
				CachedPotteries.Add(TWeakObjectPtr<ALDPottery>(Pottery));
			}
		}
		// 同一次重扫顺带扫蒸馏器（v51，同一位移门/间隔
		// 门，不新增扫描频率）；ComputeStillBonus 只读此缓存
		CachedStills.Reset();
		TArray<AActor*> StillList;
		UGameplayStatics::GetAllActorsOfClass(GetWorld(),
			ALDStill::StaticClass(), StillList);
		for (AActor* Actor : StillList)
		{
			if (ALDStill* Still = Cast<ALDStill>(Actor))
			{
				CachedStills.Add(TWeakObjectPtr<ALDStill>(Still));
			}
		}
		LastCampfireScanLocation = OwnerLocation;
		LastCampfireScanTimeSeconds = NowSeconds;
		bHasCampfireScan = true;
	}

	float BestFalloff = 0.f;
	for (const TWeakObjectPtr<ALDCampfire>& WeakCampfire : CachedCampfires)
	{
		const ALDCampfire* Campfire = WeakCampfire.Get();
		if (!Campfire || !Campfire->IsLit() || Campfire->IsFell())
		{
			continue; // 熄灭/陷落的篝火不发光、不暴露
		}
		const float Dist2D = FVector::Dist2D(
			OwnerLocation, Campfire->GetActorLocation());
		if (Dist2D >= CampfireOuterRadius)
		{
			continue;
		}
		// Full 内满额、Outer 处归零、中间线性；半径填反
		// （Outer<=Full）时按满额处理防除零/负衰减。
		const float Falloff = CampfireOuterRadius > CampfireFullRadius
			? 1.f - FMath::Clamp(
				(Dist2D - CampfireFullRadius)
					/ (CampfireOuterRadius - CampfireFullRadius),
				0.f, 1.f)
			: 1.f;
		BestFalloff = FMath::Max(BestFalloff, Falloff);
	}
	return BestFalloff;
}

float ULDLightAttractionComponent::ComputeCandleBonus(
	const FVector& OwnerLocation, double /*NowSeconds*/)
{
	// 缓存由 ComputeCampfireFalloff01 的同一重扫门维护（Evaluate
	// 每拍先调它再调本函数）；多台取 max 不叠加，未点燃恒 0
	// （GetLightAttractionBonusAt 内部判定）
	float BestBonus = 0.f;
	for (const TWeakObjectPtr<ALDCandleStand>& WeakStand : CachedCandleStands)
	{
		const ALDCandleStand* Stand = WeakStand.Get();
		if (!Stand || !Stand->IsLit())
		{
			continue;
		}
		BestBonus = FMath::Max(BestBonus,
			Stand->GetLightAttractionBonusAt(OwnerLocation));
	}
	return FMath::Max(BestBonus, 0.f);
}

float ULDLightAttractionComponent::ComputeKilnBonus(
	const FVector& OwnerLocation, double /*NowSeconds*/)
{
	// 缓存由 ComputeCampfireFalloff01 的同一重扫门维护；多座
	// 取 max 不叠加，未闷烧恒 0（GetLightAttractionBonusAt
	// 内部判定，雨天暂停期间窑火未熄加成照常）
	float BestBonus = 0.f;
	for (const TWeakObjectPtr<ALDKiln>& WeakKiln : CachedKilns)
	{
		const ALDKiln* Kiln = WeakKiln.Get();
		if (!Kiln || !Kiln->IsSmoldering())
		{
			continue;
		}
		BestBonus = FMath::Max(BestBonus,
			Kiln->GetLightAttractionBonusAt(OwnerLocation));
	}
	return FMath::Max(BestBonus, 0.f);
}

float ULDLightAttractionComponent::ComputeSmokehouseBonus(
	const FVector& OwnerLocation, double /*NowSeconds*/)
{
	// 缓存由 ComputeCampfireFalloff01 的同一重扫门维护；多座
	// 取 max 不叠加，未熏制恒 0（GetSmokeAttractionBonusAt
	// 内部判定）
	float BestBonus = 0.f;
	for (const TWeakObjectPtr<ALDSmokehouse>& WeakSmokehouse : CachedSmokehouses)
	{
		const ALDSmokehouse* Smokehouse = WeakSmokehouse.Get();
		if (!Smokehouse || !Smokehouse->IsSmoking())
		{
			continue;
		}
		BestBonus = FMath::Max(BestBonus,
			Smokehouse->GetSmokeAttractionBonusAt(OwnerLocation));
	}
	return FMath::Max(BestBonus, 0.f);
}

float ULDLightAttractionComponent::ComputeGlassworksBonus(
	const FVector& OwnerLocation, double /*NowSeconds*/)
{
	// 缓存由 ComputeCampfireFalloff01 的同一重扫门维护；多座
	// 取 max 不叠加，未烧制恒 0（GetLightAttractionBonusAt
	// 内部判定，雨天半速/酸雨破损暂停期间炉火未熄加成照常）
	float BestBonus = 0.f;
	for (const TWeakObjectPtr<ALDGlassworks>& WeakGlassworks : CachedGlassworks)
	{
		const ALDGlassworks* Glassworks = WeakGlassworks.Get();
		if (!Glassworks || !Glassworks->IsFiring())
		{
			continue;
		}
		BestBonus = FMath::Max(BestBonus,
			Glassworks->GetLightAttractionBonusAt(OwnerLocation));
	}
	return FMath::Max(BestBonus, 0.f);
}

float ULDLightAttractionComponent::ComputeOilPressScentBonus(
	const FVector& OwnerLocation, double /*NowSeconds*/)
{
	// 缓存由 ComputeCampfireFalloff01 的同一重扫门维护；多座
	// 取 max 不叠加，未压榨恒 0（GetScentAttractionBonusAt
	// 内部判定，酸雨/破损暂停油料在槽气味照常）。气味与光
	// 源各列在 Evaluate 里取 max 不叠加（0.06 弱于一切明
	// 火，只在无火夜里贴坊压榨时成立）
	float BestBonus = 0.f;
	for (const TWeakObjectPtr<ALDOilPress>& WeakOilPress : CachedOilPresses)
	{
		const ALDOilPress* OilPress = WeakOilPress.Get();
		if (!OilPress || !OilPress->IsPressing())
		{
			continue;
		}
		BestBonus = FMath::Max(BestBonus,
			OilPress->GetScentAttractionBonusAt(OwnerLocation));
	}
	return FMath::Max(BestBonus, 0.f);
}

float ULDLightAttractionComponent::ComputePotteryBonus(
	const FVector& OwnerLocation, double /*NowSeconds*/)
{
	// 缓存由 ComputeCampfireFalloff01 的同一重扫门维护；多座
	// 取 max 不叠加，未烧制恒 0（GetLightAttractionBonusAt
	// 内部判定，雨天半速/酸雨破损暂停期间窑火未熄加成照常）
	float BestBonus = 0.f;
	for (const TWeakObjectPtr<ALDPottery>& WeakPottery : CachedPotteries)
	{
		const ALDPottery* Pottery = WeakPottery.Get();
		if (!Pottery || !Pottery->IsFiring())
		{
			continue;
		}
		BestBonus = FMath::Max(BestBonus,
			Pottery->GetLightAttractionBonusAt(OwnerLocation));
	}
	return FMath::Max(BestBonus, 0.f);
}

float ULDLightAttractionComponent::ComputeStillBonus(
	const FVector& OwnerLocation, double /*NowSeconds*/)
{
	// 缓存由 ComputeCampfireFalloff01 的同一重扫门维护；多座
	// 取 max 不叠加，未蒸馏恒 0（GetLightAttractionBonusAt
	// 内部判定，酸雨/破损暂停期间炉火未熄加成照常）
	float BestBonus = 0.f;
	for (const TWeakObjectPtr<ALDStill>& WeakStill : CachedStills)
	{
		const ALDStill* Still = WeakStill.Get();
		if (!Still || !Still->IsDistilling())
		{
			continue;
		}
		BestBonus = FMath::Max(BestBonus,
			Still->GetLightAttractionBonusAt(OwnerLocation));
	}
	return FMath::Max(BestBonus, 0.f);
}

void ULDLightAttractionComponent::Evaluate(bool bSuppressToast)
{
	const AActor* Owner = GetOwner();
	UWorld* World = GetWorld();
	if (!Owner || !World)
	{
		return;
	}
	const double NowSeconds = World->GetTimeSeconds();
	const FVector OwnerLocation = Owner->GetActorLocation();

	const float NightFactor = ComputeNightFactor01();
	// 白天直接短路：不查手电不扫篝火，白天零加成零开销
	// （篝火缓存留待入夜，位移门会在入夜后首拍按需重扫）。
	float Bonus = 0.f;
	bool bFlashlightExposing = false;
	bool bCampfireExposing = false;
	bool bCandleExposing = false;
	bool bKilnExposing = false;
	bool bSmokehouseExposing = false;
	bool bGlassworksExposing = false;
	bool bOilPressScentExposing = false;
	bool bPotteryExposing = false;
	bool bStillExposing = false;
	if (NightFactor > 0.f)
	{
		if (const ALDPlayerCharacter* Player =
			Cast<ALDPlayerCharacter>(Owner))
		{
			bFlashlightExposing = Player->IsFlashlightOn();
		}
		if (bFlashlightExposing)
		{
			Bonus += FMath::Max(FlashlightBonus, 0.f);
		}
		const float CampfireFalloff =
			ComputeCampfireFalloff01(OwnerLocation, NowSeconds);
		const float CampfireBonusValue =
			FMath::Max(CampfireBonus, 0.f) * CampfireFalloff;
		// 篝火/烛光/窑火/熏肉烟火取 max 后再与手电相加（各
		// 列多座已在 Compute*Bonus 内取 max 不叠加，v41 加土
		// 窑/熏肉架两列）；套既有 MaxLightMultiplier 1.75 封
		// 顶与黄昏/黎明系数（下方）。暴露来源取最大一列
		// （并列时篝火>烛光>窑火>烟火，确定性口径）
		const float CandleBonusValue =
			ComputeCandleBonus(OwnerLocation, NowSeconds);
		const float KilnBonusValue =
			ComputeKilnBonus(OwnerLocation, NowSeconds);
		const float SmokehouseBonusValue =
			ComputeSmokehouseBonus(OwnerLocation, NowSeconds);
		const float GlassworksBonusValue =
			ComputeGlassworksBonus(OwnerLocation, NowSeconds);
		const float OilPressScentBonusValue =
			ComputeOilPressScentBonus(OwnerLocation, NowSeconds);
		const float PotteryBonusValue =
			ComputePotteryBonus(OwnerLocation, NowSeconds);
		const float StillBonusValue =
			ComputeStillBonus(OwnerLocation, NowSeconds);
		// 气味列与光源各列取 max 不叠加（v45）：0.06 恒弱
		// 于明火，有火时自动被盖过、无火贴坊压榨才成立
		const float StationBonusValue = FMath::Max(
			FMath::Max(CampfireBonusValue, CandleBonusValue),
			FMath::Max(FMath::Max(KilnBonusValue, SmokehouseBonusValue),
				FMath::Max(FMath::Max(GlassworksBonusValue,
						OilPressScentBonusValue),
					FMath::Max(PotteryBonusValue,
						StillBonusValue))));
		if (StationBonusValue > 0.f)
		{
			if (CampfireBonusValue >= StationBonusValue)
			{
				bCampfireExposing = true;
			}
			else if (CandleBonusValue >= StationBonusValue)
			{
				bCandleExposing = true;
			}
			else if (KilnBonusValue >= StationBonusValue)
			{
				bKilnExposing = true;
			}
			else if (SmokehouseBonusValue >= StationBonusValue)
			{
				bSmokehouseExposing = true;
			}
			else if (GlassworksBonusValue >= StationBonusValue)
			{
				bGlassworksExposing = true;
			}
			else if (PotteryBonusValue >= StationBonusValue)
			{
				bPotteryExposing = true;
			}
			else if (StillBonusValue >= StationBonusValue)
			{
				bStillExposing = true;
			}
			else
			{
				bOilPressScentExposing = true;
			}
			Bonus += StationBonusValue;
		}
	}

	const float NewMultiplier = FMath::Clamp(
		1.f + Bonus * NightFactor, 1.f,
		FMath::Max(MaxLightMultiplier, 1.f));
	const bool bNewExposed = NewMultiplier > 1.02f;
	ExposureSource = bFlashlightExposing && bCampfireExposing
		? ELDLightExposureSource::FlashlightAndCampfire
		: bFlashlightExposing && bCandleExposing
		? ELDLightExposureSource::FlashlightAndCandle
		: bFlashlightExposing && bKilnExposing
		? ELDLightExposureSource::FlashlightAndKiln
		: bFlashlightExposing && bSmokehouseExposing
		? ELDLightExposureSource::FlashlightAndSmokehouse
		: bFlashlightExposing && bGlassworksExposing
		? ELDLightExposureSource::FlashlightAndGlassworks
		: bFlashlightExposing && bPotteryExposing
		? ELDLightExposureSource::FlashlightAndPottery
		: bFlashlightExposing && bStillExposing
		? ELDLightExposureSource::FlashlightAndStill
		: bFlashlightExposing && bOilPressScentExposing
		? ELDLightExposureSource::FlashlightAndOilPressScent
		: bFlashlightExposing ? ELDLightExposureSource::Flashlight
		: bCampfireExposing ? ELDLightExposureSource::Campfire
		: bCandleExposing ? ELDLightExposureSource::Candle
		: bKilnExposing ? ELDLightExposureSource::Kiln
		: bSmokehouseExposing ? ELDLightExposureSource::Smokehouse
		: bGlassworksExposing ? ELDLightExposureSource::Glassworks
		: bPotteryExposing ? ELDLightExposureSource::Pottery
		: bStillExposing ? ELDLightExposureSource::Still
		: bOilPressScentExposing ? ELDLightExposureSource::OilPressScent
		: ELDLightExposureSource::None;

	// 暴露上升沿 Toast：首次必弹，之后受冷却限制防刷屏；
	// 持续暴露不重复弹（只认无光->有光的边沿）。
	if (bNewExposed && !bExposed && !bSuppressToast
		&& NowSeconds - LastToastTimeSeconds >= ToastCooldownSeconds)
	{
		LastToastTimeSeconds = NowSeconds;
		const FText Message = ExposureSource == ELDLightExposureSource::Campfire
			? FText::FromString(TEXT("篝火的光会引来附近的感染者"))
			: ExposureSource == ELDLightExposureSource::Candle
			? FText::FromString(TEXT("烛光在夜里也会被看见，只是比篝火隐蔽些"))
			: ExposureSource == ELDLightExposureSource::Kiln
			? FText::FromString(TEXT("土窑的窑火在夜里很显眼，会引来感染者"))
			: ExposureSource == ELDLightExposureSource::Smokehouse
			? FText::FromString(TEXT("熏肉架的烟火和肉香会引来感染者"))
			: ExposureSource == ELDLightExposureSource::Glassworks
			? FText::FromString(TEXT("玻璃工坊的炉火在夜里很显眼，会引来感染者"))
			: ExposureSource == ELDLightExposureSource::Pottery
			? FText::FromString(TEXT("陶器坊的窑火在夜里很显眼，会引来感染者"))
			: ExposureSource == ELDLightExposureSource::Still
			? FText::FromString(TEXT("蒸馏器的炉火在夜里很显眼，会引来感染者"))
			: ExposureSource == ELDLightExposureSource::OilPressScent
			? FText::FromString(TEXT("榨油坊的油脂气味在夜里会招来感染者"))
			: FText::FromString(TEXT("夜里开手电会引来感染者，关灯更隐蔽"));
		OnLightAttractionMessage.Broadcast(Message);
	}
	bExposed = bNewExposed;

	if (!FMath::IsNearlyEqual(NewMultiplier, CachedLightMultiplier, 0.01f))
	{
		CachedLightMultiplier = NewMultiplier;
		OnLightExposureChanged.Broadcast(CachedLightMultiplier);
	}
	else
	{
		CachedLightMultiplier = NewMultiplier;
	}

	EnsureTimerInterval(DesiredEvaluateInterval());
}

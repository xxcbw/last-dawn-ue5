#include "World/LDCropPlot.h"
#include "Components/SceneComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/StaticMesh.h"
#include "Engine/World.h"
#include "GameFramework/Pawn.h"
#include "Kismet/GameplayStatics.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "Systems/LDSaveSubsystem.h"
#include "Systems/LDColdSnapComponent.h" // 寒潮冻害现查（v34 温室批）
#include "Systems/LDSeasonComponent.h" // 冬季冻害现查（v34 温室批）
#include "TimerManager.h"

DEFINE_LOG_CATEGORY_STATIC(LogLDCropPlot, Log, All);

namespace
{
	// 占位色（灰黄低饱和，末世感兜底；FColor 为 sRGB，构造
	// FLinearColor 时转线性，与 LDCampfire 光色写法一致）。
	// 正式网格不染色，这些颜色只出现在无网格占位时。
	FLinearColor SoilDryColor() { return FLinearColor(FColor(122, 102, 78)); }   // 干土灰黄
	FLinearColor SoilWetColor() { return FLinearColor(FColor(74, 60, 46)); }     // 湿土深褐
	FLinearColor SeedColor() { return FLinearColor(FColor(96, 88, 62)); }        // 种子期土色小包
	FLinearColor SproutColor() { return FLinearColor(FColor(104, 122, 82)); }    // 幼苗灰绿
	FLinearColor MatureColor() { return FLinearColor(FColor(150, 140, 84)); }    // 成熟黄绿
	FLinearColor WitheredColor() { return FLinearColor(FColor(128, 108, 80)); }  // 枯萎灰黄

	// 作物定义表（Docs/WheatPlanting.md 数值依据）：
	// - 通用作物 CropSeed->Food x3、时长倍率 1（基准 1200 秒
	//   约一昼夜）、必返 1 种：与既有默认口径逐值一致，登记
	//   进表不改变老玩法。
	// - 小麦 WheatSeed->Wheat x4、时长倍率 1.25（基准下 1500
	//   秒）：谷物生长期长于速生通用作物，产出 4 份正好磨
	//   2 批面粉（石磨 2 麦->1 粉）烘 2 个面包；返种 85% 返
	//   1 颗，期望 0.85<1 不刷种，缺口靠游商/补给箱补种，
	//   种植链整体可持续。施肥/温室/灌溉/冻害/季节倍率在
	//   StepGrowth 既有连乘里同等作用于小麦。
	const TArray<FLDCropDef>& CropDefs()
	{
		static const TArray<FLDCropDef> Defs = []()
		{
			TArray<FLDCropDef> Table;
			FLDCropDef Generic;
			Generic.SeedItemId = TEXT("CropSeed");
			Generic.YieldItemId = TEXT("Food");
			Generic.YieldCount = 3;
			Generic.GrowthDurationMultiplier = 1.f;
			Generic.SeedReturnChance = 1.f;
			Generic.SeedReturnCount = 1;
			Table.Add(Generic);
			FLDCropDef Wheat;
			Wheat.SeedItemId = TEXT("WheatSeed");
			Wheat.YieldItemId = TEXT("Wheat");
			Wheat.YieldCount = 4;
			Wheat.GrowthDurationMultiplier = 1.25f;
			Wheat.SeedReturnChance = 0.85f;
			Wheat.SeedReturnCount = 1;
			Table.Add(Wheat);
			return Table;
		}();
		return Defs;
	}

	// 颜色分量插值（手写避免依赖 FMath::Lerp 对 FLinearColor 的重载）
	FLinearColor LerpColor(const FLinearColor& A, const FLinearColor& B, float T)
	{
		const float Alpha = FMath::Clamp(T, 0.f, 1.f);
		return FLinearColor(
			FMath::Lerp(A.R, B.R, Alpha), FMath::Lerp(A.G, B.G, Alpha),
			FMath::Lerp(A.B, B.B, Alpha), FMath::Lerp(A.A, B.A, Alpha));
	}
}

ALDCropPlot::ALDCropPlot()
{
	PrimaryActorTick.bCanEverTick = false; // 手机架构：低频定时器，不开 Tick

	Root = CreateDefaultSubobject<USceneComponent>(TEXT("Root"));
	RootComponent = Root;

	SoilMesh = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("SoilMesh"));
	SoilMesh->SetupAttachment(Root);
	// 土垄只挡交互射线（Visibility），不挡玩家/感染者移动与战斗
	// 射线：地块是可踩踏的菜地，不是掩体。主角 Interact 射线走
	// ECC_Visibility（见 LDPlayerCharacter::Interact），命中土垄
	// 即命中本块地；蓝图换正式土垄网格后碰撞口径保持不变。
	SoilMesh->SetCollisionEnabled(ECollisionEnabled::QueryOnly);
	SoilMesh->SetCollisionObjectType(ECC_WorldStatic);
	SoilMesh->SetCollisionResponseToAllChannels(ECR_Ignore);
	SoilMesh->SetCollisionResponseToChannel(ECC_Visibility, ECR_Block);
	SoilMesh->SetCastShadow(false); // 默认均衡档阴影预算留给建筑/角色
	// 网格在蓝图子类/关卡实例指定，未指定时 BeginPlay 挂 Cube 占位

	CropMesh = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("CropMesh"));
	CropMesh->SetupAttachment(Root);
	CropMesh->SetCollisionEnabled(ECollisionEnabled::NoCollision); // 不挡交互射线与移动
	CropMesh->SetCastShadow(false);
	CropMesh->SetMobility(EComponentMobility::Movable); // 阶段缩放需 Movable
}

void ALDCropPlot::BeginPlay()
{
	Super::BeginPlay();
	EnsurePlaceholderMeshes();
	// 阶段缩放基准：正式网格以蓝图/关卡摆好的初始缩放为准，
	// 占位 Cube 的基准已在 EnsurePlaceholderMeshes 里设好尺寸
	BaseCropScale = CropMesh ? CropMesh->GetRelativeScale3D() : FVector::OneVector;
	Moisture01 = FMath::Clamp(InitialMoisture01, 0.f, 1.f);
	if (bStartPlanted && Stage == ELDCropStage::Empty)
	{
		// 预置作物直接落状态不走 TryPlant：不广播播种事件，
		// 开局摆景不该触发任务/音效监听
		SeedItemId = DefaultSeedItemId;
		YieldItemId = DefaultYieldItemId;
		YieldCount = FMath::Max(DefaultYieldCount, 1);
		GrowthProgress01 = FMath::Clamp(InitialGrowthProgress01, 0.f, 1.f);
		Stage = StageFromProgress();
	}
	RefreshVisual();
	RefreshTimer();
}

void ALDCropPlot::EndPlay(const EEndPlayReason::Type EndPlayReason)
{
	GetWorldTimerManager().ClearTimer(GrowthTimer);
	Super::EndPlay(EndPlayReason);
}

bool ALDCropPlot::Interact(AActor* Interactor)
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
		return false; // 与 NPC Interact 同口径：距离校验在被交互方
	}
	RefreshVisual(); // 玩家已在跟前，视觉立即对齐当前阶段/湿度

	switch (Stage)
	{
	case ELDCropStage::Empty:
		if (OnCropPlantRequested.IsBound())
		{
			// 集成方扣种子后回调 TryPlant；扣费失败它什么都不调，
			// 本块地保持空地，不会白种
			OnCropPlantRequested.Broadcast(this, Who);
			return true;
		}
		// 无集成监听的骨架兜底：默认种子免费播种，保证地块可玩；
		// 集成接上扣费后绑 OnCropPlantRequested 即自动切到扣费路径
		return TryPlant(DefaultSeedItemId, NAME_None, 0);
	case ELDCropStage::Seed:
	case ELDCropStage::Sprout:
		if (!NeedsWater())
		{
			return false; // 生长正常，交互无动作，进度看提示文案
		}
		if (OnCropWaterRequested.IsBound())
		{
			// 集成方扣水（CleanWater/DirtyWater 口径自定）后回调 Water
			OnCropWaterRequested.Broadcast(this, Who);
			return true;
		}
		Water(); // 骨架兜底免费浇水，口径同播种兜底
		return true;
	case ELDCropStage::Mature:
	{
		FLDCropHarvestResult Result;
		// 产出经 OnCropHarvested 交集成方入包（满包口径见头文件）；
		// 无人监听时产出无人接收——集成必须绑委托或改调 TryHarvest
		// 自行入包，这是接线要求不是兜底能补的（本类不碰背包）
		return TryHarvest(Who, Result);
	}
	case ELDCropStage::Withered:
		return ClearWithered();
	}
	return false;
}

FText ALDCropPlot::GetInteractPrompt() const
{
	// 小麦地块提示带作物名，与通用作物一眼区分（6 块菜园混种时）
	const bool bWheat = SeedItemId == FName(TEXT("WheatSeed"));
	switch (Stage)
	{
	case ELDCropStage::Empty:
		return FText::FromString(TEXT("播种"));
	case ELDCropStage::Seed:
	case ELDCropStage::Sprout:
		if (NeedsWater())
		{
			return FText::FromString(TEXT("浇水"));
		}
		if (IsFrostEndangered())
		{
			// 冻害过半优先警告（浇水已在上面先报）：露天冬季/
			// 寒潮累计，建温室关棚或等回暖消退，见类注释
			return FText::Format(
				FText::FromString(TEXT("作物受冻 {0}%（建温室防冻）")),
				FText::AsNumber(FMath::RoundToInt(GetFrost01() * 100.f)));
		}
		if (IsGreenhouseSheltered())
		{
			return FText::Format(
				FText::FromString(bWheat ? TEXT("温室小麦生长中 {0}%")
					: TEXT("温室生长中 {0}%")),
				FText::AsNumber(FMath::RoundToInt(GrowthProgress01 * 100.f)));
		}
		return FText::Format(
			FText::FromString(bWheat ? TEXT("小麦生长中 {0}%")
				: TEXT("生长中 {0}%")),
			FText::AsNumber(FMath::RoundToInt(GrowthProgress01 * 100.f)));
	case ELDCropStage::Mature:
		if (IsFrostEndangered())
		{
			return FText::Format(
				FText::FromString(TEXT("收获（受冻 {0}%，尽快收）")),
				FText::AsNumber(FMath::RoundToInt(GetFrost01() * 100.f)));
		}
		return FText::FromString(bWheat ? TEXT("收获小麦") : TEXT("收获"));
	case ELDCropStage::Withered:
		return FText::FromString(TEXT("铲除枯萎作物"));
	}
	return FText::GetEmpty();
}

bool ALDCropPlot::TryPlant(FName InSeedItemId, FName InYieldItemId, int32 InYieldCount)
{
	if (Stage != ELDCropStage::Empty || InSeedItemId.IsNone())
	{
		return false;
	}
	SeedItemId = InSeedItemId;
	YieldItemId = InYieldItemId.IsNone() ? DefaultYieldItemId : InYieldItemId;
	YieldCount = InYieldCount > 0 ? InYieldCount : FMath::Max(DefaultYieldCount, 1);
	GrowthProgress01 = 0.f;
	DrySeconds = 0.f;
	FrostSeconds = 0.f;
	FertilizerGrowthMultiplier = 1.f;
	FertilizerRemainingSeconds = 0.f;
	// 湿度沿用当前土壤湿度（上一茬浇的水不浪费）；开局湿度由
	// InitialMoisture01 定。太干就靠玩家播种后浇水，提示会引导
	SetStage(ELDCropStage::Seed);
	RefreshTimer();
	OnCropPlanted.Broadcast(this, SeedItemId);
	return true;
}

bool ALDCropPlot::FindCropDef(FName InSeedItemId, FLDCropDef& OutDef)
{
	OutDef = FLDCropDef();
	for (const FLDCropDef& Def : CropDefs())
	{
		if (Def.SeedItemId == InSeedItemId)
		{
			OutDef = Def;
			return true;
		}
	}
	return false;
}

TArray<FLDCropDef> ALDCropPlot::GetCropDefs()
{
	return CropDefs(); // 只读副本，调用方改动不回写原表
}

TArray<FName> ALDCropPlot::GetRegisteredSeedItemIds()
{
	TArray<FName> SeedIds;
	SeedIds.Reserve(CropDefs().Num());
	for (const FLDCropDef& Def : CropDefs())
	{
		if (!Def.SeedItemId.IsNone())
		{
			SeedIds.Add(Def.SeedItemId);
		}
	}
	return SeedIds;
}

bool ALDCropPlot::TryPlantSeed(FName InSeedItemId)
{
	FLDCropDef Def;
	if (!FindCropDef(InSeedItemId, Def))
	{
		return false; // 未登记种子不播种，集成方据此退回已扣种子
	}
	return TryPlant(Def.SeedItemId, Def.YieldItemId, Def.YieldCount);
}

float ALDCropPlot::GetActiveGrowthDurationSeconds() const
{
	FLDCropDef Def;
	const float Multiplier = FindCropDef(SeedItemId, Def)
		? FMath::Max(Def.GrowthDurationMultiplier, 0.01f) : 1.f;
	return FMath::Max(GrowthDurationSeconds, 1.f) * Multiplier;
}

float ALDCropPlot::Water(float Amount01)
{
	if (Stage == ELDCropStage::Empty || Stage == ELDCropStage::Withered)
	{
		return Moisture01; // 无作物可浇（预浇空地不开放，防湿度白存）
	}
	Moisture01 = FMath::Clamp(Moisture01 + FMath::Max(Amount01, 0.f), 0.f, 1.f);
	if (Moisture01 > 0.f)
	{
		DrySeconds = 0.f; // 只要浇上水，枯萎倒计时清零重新算
	}
	RefreshVisual(); // 土色变深即时反馈，玩家正看着这块地
	OnCropWatered.Broadcast(this);
	return Moisture01;
}

bool ALDCropPlot::TryHarvest(AActor* Interactor, FLDCropHarvestResult& OutResult)
{
	OutResult = FLDCropHarvestResult();
	if (Stage != ELDCropStage::Mature)
	{
		return false;
	}
	OutResult.YieldItemId = YieldItemId;
	OutResult.YieldCount = YieldCount;
	OutResult.SeedItemId = SeedItemId;
	// 返种：已登记作物按定义表概率掷骰（小麦 85% 返 1 颗、
	// 期望 <1 不刷种，见 CropDefs 注释；通用作物概率 1 必返
	// 与旧口径一致）；未登记种子走地块固定 SeedReturnCount。
	// 掷不中时 SeedReturnCount=0，集成方入包跳过（既有口径）
	FLDCropDef Def;
	if (FindCropDef(SeedItemId, Def))
	{
		OutResult.SeedReturnCount =
			(FMath::FRand() < FMath::Clamp(Def.SeedReturnChance, 0.f, 1.f))
			? FMath::Max(Def.SeedReturnCount, 0) : 0;
	}
	else
	{
		OutResult.SeedReturnCount = FMath::Max(SeedReturnCount, 0);
	}
	// 先清空地块再广播：监听方入包/播演出时查到的已是空地，
	// 重入调 Interact 只会走播种分支，不会二次收获同一茬
	SeedItemId = NAME_None;
	YieldItemId = NAME_None;
	YieldCount = 0;
	GrowthProgress01 = 0.f;
	DrySeconds = 0.f;
	FrostSeconds = 0.f;
	FertilizerGrowthMultiplier = 1.f;
	FertilizerRemainingSeconds = 0.f;
	SetStage(ELDCropStage::Empty);
	RefreshTimer();
	OnCropHarvested.Broadcast(this, Interactor, OutResult);
	return true;
}

bool ALDCropPlot::ClearWithered()
{
	if (Stage != ELDCropStage::Withered)
	{
		return false;
	}
	SeedItemId = NAME_None;
	YieldItemId = NAME_None;
	YieldCount = 0;
	GrowthProgress01 = 0.f;
	DrySeconds = 0.f;
	FrostSeconds = 0.f;
	FertilizerGrowthMultiplier = 1.f;
	FertilizerRemainingSeconds = 0.f;
	SetStage(ELDCropStage::Empty);
	RefreshTimer(); // 枯萎时定时器本就停着，统一走这里防状态漂移
	return true;
}

void ALDCropPlot::ResetPlot()
{
	SeedItemId = NAME_None;
	YieldItemId = NAME_None;
	YieldCount = 0;
	GrowthProgress01 = 0.f;
	DrySeconds = 0.f;
	FrostSeconds = 0.f;
	FertilizerGrowthMultiplier = 1.f;
	FertilizerRemainingSeconds = 0.f;
	SetStage(ELDCropStage::Empty);
	RefreshTimer();
}

void ALDCropPlot::SimulateSeconds(float Seconds)
{
	// 按检查间隔分步：一步跨太久会跳过「先减速后枯萎」的中间
	// 口径（如湿度半程归零），分步后与真实定时器结果一致。
	// 步数上限防误传超大值卡死（5 秒一拍时上限约 5.8 天游戏时间）
	const float Step = FMath::Max(GrowthCheckIntervalSeconds, 1.f);
	float Remaining = FMath::Max(Seconds, 0.f);
	int32 Guard = 0;
	while (Remaining > 0.f && Guard++ < 100000 &&
		Stage != ELDCropStage::Empty && Stage != ELDCropStage::Withered)
	{
		const float Dt = FMath::Min(Step, Remaining);
		StepGrowth(Dt);
		Remaining -= Dt;
	}
	RefreshVisual();
	RefreshTimer();
}

bool ALDCropPlot::NeedsWater() const
{
	return (Stage == ELDCropStage::Seed || Stage == ELDCropStage::Sprout ||
		Stage == ELDCropStage::Mature) && Moisture01 < DryThreshold01;
}

bool ALDCropPlot::ApplyFertilizer(float GrowthMultiplier, float DurationSeconds)
{
	if ((Stage != ELDCropStage::Seed && Stage != ELDCropStage::Sprout)
		|| IsFertilized() || DurationSeconds <= 0.f)
	{
		return false;
	}
	FertilizerGrowthMultiplier = FMath::Clamp(GrowthMultiplier, 1.f, 3.f);
	FertilizerRemainingSeconds = DurationSeconds;
	ULDSaveSubsystem::MarkDirty(this); // 施肥动了背包与地块状态
	RefreshVisual();
	return true;
}

void ALDCropPlot::SetGreenhouseShelter(AActor* Source,
	float GrowthMultiplier, bool bFrostImmune, float MoistureMultiplier)
{
	if (!Source)
	{
		return;
	}
	ShelterSource = Source;
	ShelterGrowthMultiplier = FMath::Clamp(GrowthMultiplier, 0.1f, 4.f);
	ShelterMoistureMultiplier = FMath::Clamp(MoistureMultiplier, 0.1f, 2.f);
	bShelterFrostImmune = bFrostImmune;
}

void ALDCropPlot::ClearGreenhouseShelter(AActor* Source)
{
	// 只注销自己登记的庇护：重叠覆盖的另一座温室登记在册时，
	// 本座拆除/破损不误清对方庇护（对方下一拍复查也会重推）
	if (!Source || ShelterSource.Get() != Source)
	{
		return;
	}
	ShelterSource.Reset();
	ShelterGrowthMultiplier = 1.f;
	ShelterMoistureMultiplier = 1.f;
	bShelterFrostImmune = false;
}

bool ALDCropPlot::IsGreenhouseSheltered() const
{
	// 弱引用失效（温室被销毁且未走注销）即按露天，防幽灵庇护
	return ShelterSource.IsValid();
}

bool ALDCropPlot::IsFrostImmune() const
{
	return IsGreenhouseSheltered() && bShelterFrostImmune;
}

float ALDCropPlot::GetFrost01() const
{
	return FMath::Clamp(FrostSeconds / FMath::Max(FrostWitherSeconds, 1.f),
		0.f, 1.f);
}

bool ALDCropPlot::IsFrostEndangered() const
{
	return Stage != ELDCropStage::Empty && Stage != ELDCropStage::Withered
		&& GetFrost01() >= 0.5f;
}

void ALDCropPlot::RefreshClimateCache()
{
	UWorld* World = GetWorld();
	if (!World)
	{
		return;
	}
	const double Now = World->GetTimeSeconds();
	if (Now - LastClimateQueryTimeSeconds < 4.0)
	{
		return; // 缓存期内复用：SimulateSeconds 分步不重复现查
	}
	LastClimateQueryTimeSeconds = Now;
	bCachedWinter = false;
	bCachedColdSnap = false;
	// 现查玩家 Pawn 组件（同 ALDSpawnDirector 口径，不缓存
	// 组件指针防重生换组件；找不到按非冬/无寒潮不冻不崩）
	if (APawn* Pawn = UGameplayStatics::GetPlayerPawn(this, 0))
	{
		if (const ULDSeasonComponent* Season =
			Pawn->FindComponentByClass<ULDSeasonComponent>())
		{
			bCachedWinter = Season->GetCurrentSeason() == ELDSeason::Winter;
		}
		if (const ULDColdSnapComponent* ColdSnap =
			Pawn->FindComponentByClass<ULDColdSnapComponent>())
		{
			bCachedColdSnap = ColdSnap->IsColdSnapActive();
		}
	}
}

FLDCropPlotSaveData ALDCropPlot::ExportState() const
{
	FLDCropPlotSaveData Data;
	Data.PlotId = PlotId;
	Data.Stage = Stage;
	Data.SeedItemId = SeedItemId;
	Data.YieldItemId = YieldItemId;
	Data.YieldCount = YieldCount;
	Data.GrowthProgress01 = GrowthProgress01;
	Data.Moisture01 = Moisture01;
	Data.DrySeconds = DrySeconds;
	Data.FrostSeconds = FrostSeconds;
	Data.FertilizerGrowthMultiplier = FertilizerGrowthMultiplier;
	Data.FertilizerRemainingSeconds = FertilizerRemainingSeconds;
	return Data;
}

void ALDCropPlot::ImportState(const FLDCropPlotSaveData& Data)
{
	SeedItemId = Data.SeedItemId;
	YieldItemId = Data.YieldItemId;
	YieldCount = FMath::Max(Data.YieldCount, 0);
	GrowthProgress01 = FMath::Clamp(Data.GrowthProgress01, 0.f, 1.f);
	Moisture01 = FMath::Clamp(Data.Moisture01, 0.f, 1.f);
	DrySeconds = FMath::Max(Data.DrySeconds, 0.f);
	// v34 冻害累计：旧档无此字段为 0，钳到枯萎线以内防改档
	// 一读档即枯萎（真枯萎阶段走 Stage 字段恢复）
	FrostSeconds = FMath::Clamp(Data.FrostSeconds, 0.f,
		FMath::Max(FrostWitherSeconds, 1.f));
	// v39 施肥：旧档无此两字段为默认 1/0=未施肥，不整段
	// 跳过地块恢复；倍率钳 1..3、剩余钳 >=0 防改档
	FertilizerGrowthMultiplier = FMath::Clamp(
		Data.FertilizerGrowthMultiplier, 1.f, 3.f);
	FertilizerRemainingSeconds = FMath::Max(
		Data.FertilizerRemainingSeconds, 0.f);
	// Empty/Withered 以存档为准；生长中三阶段按进度重算，
	// 防存档被改/旧版本阶段与进度不一致时卡在错误阶段。
	// 直接赋 Stage 不走 SetStage：读档恢复不广播阶段变化，
	// 避免任务/UI 把恢复误报成新事件（与篝火回营首拍同口径）
	if (Data.Stage == ELDCropStage::Empty || Data.Stage == ELDCropStage::Withered)
	{
		Stage = Data.Stage;
		if (Stage == ELDCropStage::Empty)
		{
			SeedItemId = NAME_None;
			YieldItemId = NAME_None;
			YieldCount = 0;
			GrowthProgress01 = 0.f;
			DrySeconds = 0.f;
			FrostSeconds = 0.f;
	FertilizerGrowthMultiplier = 1.f;
	FertilizerRemainingSeconds = 0.f;
		}
	}
	else
	{
		Stage = StageFromProgress();
	}
	RefreshVisual();
	RefreshTimer();
}

void ALDCropPlot::GrowthCheck()
{
	StepGrowth(FMath::Max(GrowthCheckIntervalSeconds, 1.f));
	// 视觉距离裁剪：远处只推进数值不刷缩放/变色（生长照常，
	// 见类注释）；玩家靠近后下一拍补刷，交互时另有强刷
	if (APawn* Pawn = UGameplayStatics::GetPlayerPawn(this, 0))
	{
		if (FVector::Dist2D(Pawn->GetActorLocation(), GetActorLocation()) <= VisualCullDistance)
		{
			RefreshVisual();
		}
	}
}

void ALDCropPlot::StepGrowth(float DeltaSeconds)
{
	if (DeltaSeconds <= 0.f ||
		Stage == ELDCropStage::Empty || Stage == ELDCropStage::Withered)
	{
		return;
	}
	// 气候与温室庇护（v34 温室批，口径见类注释）：防冻庇护下
	// 冬季/寒潮减速与冻害全免；通风口打开的庇护只给生长倍率，
	// 气候减速与冻害照常。庇护源失效按露天（IsFrostImmune 内查）。
	RefreshClimateCache();
	const bool bFrostImmune = IsFrostImmune();
	const bool bFreezing = (bCachedWinter || bCachedColdSnap) && !bFrostImmune;
	if (bFreezing)
	{
		// 冻害累计：冬季 1 倍速、寒潮期间叠 ColdSnapFrostRate
		// 倍速；成熟久置同样累计，满线枯萎（与缺水枯萎同出口，
		// SetStage 标脏+广播，铲除后回空地）
		FrostSeconds += DeltaSeconds * (bCachedColdSnap
			? FMath::Max(ColdSnapFrostRateMultiplier, 0.f) : 1.f);
		if (FrostSeconds >= FMath::Max(FrostWitherSeconds, 1.f))
		{
			UE_LOG(LogLDCropPlot, Log, TEXT("作物 %s 冻害枯萎（种子 %s，进度 %.0f%%，冬季 %d 寒潮 %d）。"),
				*GetName(), *SeedItemId.ToString(), GrowthProgress01 * 100.f,
				bCachedWinter ? 1 : 0, bCachedColdSnap ? 1 : 0);
			SetStage(ELDCropStage::Withered);
			RefreshTimer();
			return;
		}
	}
	else if (FrostSeconds > 0.f)
	{
		// 非冰冻期/防冻棚内冻害消退（回暖或关棚后自愈，不永久
		// 背着冻害累计进下一季）
		FrostSeconds = FMath::Max(FrostSeconds
			- DeltaSeconds * FMath::Max(FrostThawRateMultiplier, 0.f), 0.f);
	}

	// 湿度蒸发（成熟后同样蒸发：久置不收会干枯，见类注释；
	// 温室关棚保湿倍率乘在这里，露天恒 1）
	const float MoistureRate = IsGreenhouseSheltered()
		? ShelterMoistureMultiplier : 1.f;
	Moisture01 = FMath::Clamp(Moisture01
		- DeltaSeconds * MoistureRate / FMath::Max(MoistureDrySeconds, 1.f),
		0.f, 1.f);

	if (Moisture01 <= 0.f)
	{
		// 完全缺水：停长 + 累计枯萎倒计时
		DrySeconds += DeltaSeconds;
		if (DrySeconds >= WitherAfterDrySeconds)
		{
			UE_LOG(LogLDCropPlot, Log, TEXT("作物 %s 缺水枯萎（种子 %s，进度 %.0f%%）。"),
				*GetName(), *SeedItemId.ToString(), GrowthProgress01 * 100.f);
			SetStage(ELDCropStage::Withered);
			RefreshTimer();
		}
		return;
	}
	DrySeconds = 0.f;

	if (Stage == ELDCropStage::Mature)
	{
		return; // 已成熟只等收获/枯萎，不再涨进度
	}
	// 生长倍率连乘：缺水减速 x 温室庇护 x 气候（冬季/寒潮，
	// 防冻庇护下气候项恒 1）。温室关棚冬季净倍率 1.5（对露天
	// 冬季 0.35 约 4.3 倍），开棚冬季净 1.25*0.35=0.4375。
	float RateMultiplier = Moisture01 < DryThreshold01
		? FMath::Clamp(DryGrowthMultiplier, 0.f, 1.f) : 1.f;
	if (IsGreenhouseSheltered())
	{
		RateMultiplier *= ShelterGrowthMultiplier;
	}
	if (!bFrostImmune)
	{
		if (bCachedWinter)
		{
			RateMultiplier *= FMath::Clamp(WinterGrowthMultiplier, 0.f, 1.f);
		}
		if (bCachedColdSnap)
		{
			RateMultiplier *= FMath::Clamp(ColdSnapGrowthMultiplier, 0.f, 1.f);
		}
	}
	// 施肥倍率连乘（v39）：本段在缺水停长 return 与成熟
	// return 之后，天然实现缺水/成熟不消耗肥效；未施肥时
	// 剩余恒 0、倍率不进连乘，既有数值逐值恒等
	if (FertilizerRemainingSeconds > 0.f)
	{
		RateMultiplier *= FMath::Clamp(FertilizerGrowthMultiplier, 1.f, 3.f);
		FertilizerRemainingSeconds = FMath::Max(
			FertilizerRemainingSeconds - DeltaSeconds, 0.f);
		if (FertilizerRemainingSeconds <= 0.f)
		{
			FertilizerGrowthMultiplier = 1.f;
		}
	}
	// 实际时长 = 地块基准 x 作物倍率（小麦 1.25）；施肥/温室/
	// 缺水/气候倍率已连乘进 RateMultiplier，小麦同通道结算
	GrowthProgress01 = FMath::Clamp(GrowthProgress01 +
		DeltaSeconds * RateMultiplier / GetActiveGrowthDurationSeconds(), 0.f, 1.f);
	const ELDCropStage NewStage = StageFromProgress();
	if (NewStage != Stage)
	{
		SetStage(NewStage);
	}
}

void ALDCropPlot::RefreshTimer()
{
	UWorld* World = GetWorld();
	if (!World)
	{
		return; // 蓝图预览/CDO 上无 World，静默跳过不崩
	}
	const bool bWantTimer = Stage == ELDCropStage::Seed ||
		Stage == ELDCropStage::Sprout || Stage == ELDCropStage::Mature;
	FTimerManager& Timers = World->GetTimerManager();
	if (bWantTimer && !GrowthTimer.IsValid())
	{
		const float Interval = FMath::Max(GrowthCheckIntervalSeconds, 1.f);
		// 首拍随机错峰：整片菜园同一帧播种也不会同帧齐跳，
		// 把 0.2Hz 的小开销摊匀（手机帧时间口径）
		Timers.SetTimer(GrowthTimer, this, &ALDCropPlot::GrowthCheck,
			Interval, /*bLoop=*/true, /*FirstDelay=*/FMath::FRandRange(0.1f, Interval));
	}
	else if (!bWantTimer && GrowthTimer.IsValid())
	{
		Timers.ClearTimer(GrowthTimer);
		GrowthTimer.Invalidate();
	}
}

void ALDCropPlot::SetStage(ELDCropStage NewStage)
{
	if (Stage == NewStage)
	{
		RefreshVisual();
		return;
	}
	Stage = NewStage;
	RefreshVisual();
	// 阶段变化标脏合并自动存：播种/收获另有背包扣费标脏，但枯萎、
	// 成熟、铲除不动背包，不标脏会漏存到下一次无关存档（进程被杀
	// 则回滚）。ImportState/BeginPlay 预置直接赋 Stage 不走这里，
	// 读档恢复不标脏。标脏只是排一次延迟合并写，不卡帧。
	ULDSaveSubsystem::MarkDirty(this);
	OnCropStageChanged.Broadcast(this, Stage);
}

ELDCropStage ALDCropPlot::StageFromProgress() const
{
	if (GrowthProgress01 >= 1.f)
	{
		return ELDCropStage::Mature;
	}
	return GrowthProgress01 >= FMath::Clamp(SproutThreshold, 0.f, 1.f)
		? ELDCropStage::Sprout : ELDCropStage::Seed;
}

void ALDCropPlot::EnsurePlaceholderMeshes()
{
	// 引擎内置 Cube（100cm 边长，与 ALDBuildPiece/ALDLootDrop
	// 占位同口径）：正式网格未导入/未指定时仍有实体+阶段色，
	// 不隐形不白膜。加载失败静默（地块数值照常运转）。
	UStaticMesh* Cube = nullptr;
	auto LoadCube = [&Cube]() -> UStaticMesh*
	{
		if (!Cube)
		{
			Cube = LoadObject<UStaticMesh>(
				nullptr, TEXT("/Engine/BasicShapes/Cube.Cube"));
		}
		return Cube;
	};
	if (SoilMesh && !SoilMesh->GetStaticMesh())
	{
		if (UStaticMesh* Mesh = LoadCube())
		{
			SoilMesh->SetStaticMesh(Mesh);
			// 土垄占位尺寸约 120x120x15cm，顶面贴地表上方
			SoilMesh->SetRelativeScale3D(FVector(1.2f, 1.2f, 0.15f));
			SoilMesh->SetRelativeLocation(FVector(0.f, 0.f, 7.5f));
			bSoilPlaceholder = true;
		}
	}
	if (CropMesh && !CropMesh->GetStaticMesh())
	{
		if (UStaticMesh* Mesh = LoadCube())
		{
			CropMesh->SetStaticMesh(Mesh);
			// 植株占位基准约 50x50x90cm（成熟全尺寸），阶段缩放
			// 在 RefreshVisual 里以此为 BaseCropScale 乘系数
			CropMesh->SetRelativeScale3D(FVector(0.5f, 0.5f, 0.9f));
			bCropPlaceholder = true;
		}
	}
}

void ALDCropPlot::RefreshVisual()
{
	// 土垄占位色随湿度深浅：干土灰黄、湿土深褐，浇水一眼可见。
	// 正式土垄不染色（湿度表现由美术材质/蓝图听 OnCropWatered）
	if (bSoilPlaceholder)
	{
		ApplyPlaceholderTint(SoilTintMaterial, SoilMesh,
			LerpColor(SoilDryColor(), SoilWetColor(), Moisture01));
	}
	if (!CropMesh)
	{
		return;
	}
	if (Stage == ELDCropStage::Empty)
	{
		CropMesh->SetVisibility(false);
		return;
	}
	CropMesh->SetVisibility(true);
	// 阶段缩放系数：种子小包 -> 幼苗随进度长高 -> 成熟全尺寸 ->
	// 枯萎塌伏（Z 压扁）。正式网格与占位共用同一套系数
	float ScaleXY = 1.f;
	float ScaleZ = 1.f;
	FLinearColor Tint = MatureColor();
	switch (Stage)
	{
	case ELDCropStage::Seed:
		ScaleXY = ScaleZ = FMath::Lerp(0.18f, 0.35f,
			FMath::Clamp(GrowthProgress01 / FMath::Max(SproutThreshold, 0.01f), 0.f, 1.f));
		Tint = SeedColor();
		break;
	case ELDCropStage::Sprout:
	{
		const float T = FMath::Clamp((GrowthProgress01 - SproutThreshold) /
			FMath::Max(1.f - SproutThreshold, 0.01f), 0.f, 1.f);
		ScaleXY = FMath::Lerp(0.4f, 0.85f, T);
		ScaleZ = FMath::Lerp(0.35f, 0.9f, T);
		Tint = LerpColor(SproutColor(), MatureColor(), T);
		break;
	}
	case ELDCropStage::Mature:
		Tint = MatureColor();
		break;
	case ELDCropStage::Withered:
		ScaleXY = 0.8f;
		ScaleZ = 0.45f;
		Tint = WitheredColor();
		break;
	default:
		break;
	}
	CropMesh->SetRelativeScale3D(FVector(
		BaseCropScale.X * ScaleXY, BaseCropScale.Y * ScaleXY, BaseCropScale.Z * ScaleZ));
	if (bCropPlaceholder)
	{
		// 占位 Cube 原点居中：按缩放后半高抬起，底面贴土垄顶面
		// （土垄占位顶面约 15cm；正式土垄+占位植株混搭时高度
		// 略有偏差，蓝图指定植株网格后即走正式网格原点口径）
		const float HalfHeightCm = 50.f * BaseCropScale.Z * ScaleZ;
		CropMesh->SetRelativeLocation(FVector(0.f, 0.f, 15.f + HalfHeightCm));
		ApplyPlaceholderTint(CropTintMaterial, CropMesh, Tint);
	}
	// 正式植株网格：只缩放不染色、不改位置（原点按美术约定在根部）
}

void ALDCropPlot::ApplyPlaceholderTint(UMaterialInstanceDynamic*& Mid,
	UStaticMeshComponent* Mesh, const FLinearColor& Color)
{
	if (!Mesh)
	{
		return;
	}
	if (!Mid)
	{
		// 占位 Cube 自带 BasicShapeMaterial（Color 参数）；MID 只建
		// 一次缓存复用，后续只改参数，不每拍新建材质（手机内存）
		Mid = Mesh->CreateDynamicMaterialInstance(0);
	}
	if (Mid)
	{
		// 同名参数全写：BasicShapeMaterial 认 Color，带
		// BaseColor/Tint 参数的母材质也生效，无同名参数则无-op
		// （与 LDLootDrop 占位色调同口径）
		Mid->SetVectorParameterValue(TEXT("Color"), Color);
		Mid->SetVectorParameterValue(TEXT("BaseColor"), Color);
		Mid->SetVectorParameterValue(TEXT("Tint"), Color);
	}
}

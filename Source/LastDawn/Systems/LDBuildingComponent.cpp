#include "Systems/LDBuildingComponent.h"
#include "GameFramework/Actor.h"
#include "Systems/LDInventoryComponent.h"
#include "Systems/LDQuestComponent.h"
#include "Systems/LDAchievementComponent.h"
#include "Systems/LDSkillComponent.h"
#include "Systems/LDStoryComponent.h"
#include "Systems/LDFoodSpoilageComponent.h" // 陷阱诱饵优先扣腐败肉查档
#include "Systems/LDSaveGameEx.h"
#include "Systems/LDSaveSubsystem.h"
#include "LDBuildPiece.h"
#include "LDPlayerCharacter.h" // 自建蜂箱绑安家/被蛰 Toast 委托（v39）
#include "LDHUD.h"
#include "UI/LDTouchHUDWidget.h"
#include "World/LDTripwireAlarm.h"
#include "World/LDSpikeTrap.h"
#include "World/LDSnareTrap.h" // 捕兽陷阱建造行/委托绑定
#include "World/LDStorageChest.h"
#include "World/LDWaterPurifier.h"
#include "World/LDFermentBarrel.h" // 发酵桶建造行/拆除守卫
#include "World/LDGreenhouse.h" // 温室大棚建造行/修理委托/拆除登记
#include "World/LDRootCellar.h" // 地窖建造行/拆除守卫/修理刷新（v35）
#include "World/LDWeatherStation.h" // 气象站建造行/至多一座守卫/修理与档位注入（v36）
#include "World/LDRadioTower.h" // 信号塔建造行/至多一座守卫/修理与档位注入（v50）
#include "World/LDSolarPanel.h" // 太阳能板建造行/修理绑定/ghost 实形（v37）
#include "World/LDBatteryBank.h" // 蓄电池组建造行/至多2座守卫/修理绑定/ghost 实形（v38）
#include "World/LDDryingRack.h" // 晾晒架建造行/拆除守卫（v38 并入）
#include "World/LDCompostBin.h" // 堆肥箱建造行/ghost 实形/拆除守卫（v39）
#include "World/LDIrrigation.h" // 灌溉塔建造行/修理绑定/ghost 实形/拆除守卫（v39）
#include "World/LDBeehive.h" // 蜂箱建造行/ghost 实形/拆除守卫（v39）
#include "World/LDCandleStand.h" // 烛台建造行/ghost 实形/拆除守卫/生成绑委托（v40）
#include "World/LDTanningRack.h" // 鞣皮架建造行/ghost 实形/拆除守卫/生成绑委托（v40）
#include "World/LDWindTurbine.h" // 风力发电机建造行/ghost 实形/拆除守卫/耐久同步/破损镜像（v41）
#include "World/LDKiln.h" // 土窑建造行/ghost 实形/拆除守卫/生成绑委托（v41）
#include "World/LDSmokehouse.h" // 熏肉架建造行/ghost 实形/拆除守卫/生成绑委托（v41）
#include "World/LDLoom.h" // 织布机建造行/ghost 实形/拆除守卫（v42）
#include "World/LDFishTrap.h" // 捕鱼笼建造行/ghost 实形/拆除守卫（v43）
#include "World/LDSaltPan.h" // 制盐盘建造行/ghost 实形/拆除守卫（v43）
#include "World/LDWaterTank.h" // 储水罐建造行/ghost 实形/拆除守卫（v43）
#include "World/LDCheesePress.h" // 奶酪压制架建造行/ghost 实形/拆除守卫（v44）
#include "World/LDGlassworks.h" // 玻璃工坊建造行/ghost 实形/拆除守卫（v44）
#include "World/LDScarecrow.h" // 稻草人诱饵建造行/ghost 实形/耐久镜像（v44）
#include "World/LDMill.h" // 石磨磨坊建造行/ghost 实形/拆除守卫（v45）
#include "World/LDOilPress.h" // 榨油坊建造行/ghost 实形/拆除守卫（v45）
#include "World/LDPottery.h" // 陶器坊建造行/ghost 实形/拆除守卫（存档字段待集成升版）
#include "World/LDClayPot.h" // 陶罐容器建造行/ghost/拆除守卫（存档 v47）
#include "World/LDSilkwormRack.h" // 蚕架建造行/ghost 实形/拆除守卫（存档 v48）
#include "World/LDDyeVat.h" // 染坊建造行/ghost 实形/拆除守卫（存档 v49）
#include "World/LDStill.h" // 蒸馏器建造行/ghost 实形/拆除守卫（存档 v51）
#include "World/LDRainCollector.h" // 雨水收集器建造行/ghost 实形/拆除守卫（升级集成）
#include "Systems/LDWeatherForecastComponent.h" // 预报档位注入目标
#include "World/LDLivestockPen.h" // ghost 实形布局表（与围栏本体同表）
#include "World/LDLivestockPenBuildPiece.h"
#include "World/LDGenerator.h"
#include "World/LDElectricFence.h"
#include "World/LDAutoTurret.h"
#include "World/LDSearchlight.h"
#include "World/LDWatchtower.h" // ghost 实形布局表（与塔本体同表）
#include "World/LDWatchtowerBuildPiece.h"
#include "World/LDSpawnDirector.h"
#include "Audio/LDAudioManager.h"
#include "Kismet/GameplayStatics.h"
#include "GameFramework/PlayerController.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/World.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "Materials/MaterialInterface.h"
// FSoftObjectPath/TSoftObjectPtr 由自身头文件链传递包含（与工程内
// LDAudioManager 等软引用用法一致）；单独 include UObject/SoftObjectPath.h
// 会触发审计白名单 WARN，故不加。

namespace
{
// 构件正式模型蓝图约定路径：与 Tools/EditorScripts/
// create_building_blueprints.py 的产物逐字一致
// （BP_DIR=/Game/Building/Blueprints，蓝图名 BP_Build_<PieceId>，
// 生成类加 _C 后缀）。改脚本命名必须同步改这里，反之亦然。
FString LDConventionPieceClassPath(const FString& PieceId)
{
	return FString::Printf(
		TEXT("/Game/Building/Blueprints/BP_Build_%s.BP_Build_%s_C"),
		*PieceId, *PieceId);
}

// 防御三件套+探照灯+太阳能板+蓄电池组（尖刺/电网/弩塔/探照灯/太阳能板/蓄电池组）的修理上限：
// Actor MaxHealth 已
// 含建造熟练度增益抬升，修理目标与造价缺口都按
// max(构件表上限, Actor 上限, 当前熟练度上限) 走，不再修回
// 基础上限把增益修没。其他构件/无活 Actor 时恒等返回构件表
// 上限，旧口径不变。
float LDDefenseRepairCeiling(const FLDBuildPieceDef& Def,
	const ALDBuildPiece* Actor, float SkillCeiling)
{
	if (!Actor
		|| (!Cast<ALDSpikeTrap>(Actor) && !Cast<ALDElectricFence>(Actor)
			&& !Cast<ALDAutoTurret>(Actor) && !Cast<ALDSearchlight>(Actor)
			&& !Cast<ALDSolarPanel>(Actor)
			&& !Cast<ALDBatteryBank>(Actor)
			&& !Cast<ALDIrrigation>(Actor)
			&& !Cast<ALDSnareTrap>(Actor)
			&& !Cast<ALDWatchtowerBuildPiece>(Actor)))
	{
		return Def.MaxHealth;
	}
	return FMath::Max(FMath::Max(Def.MaxHealth, Actor->MaxHealth),
		SkillCeiling);
}

// 合并同 ItemId 数量、去掉非正项（投入基准/修理基准拼表用）。
TArray<FLDItemAmount> LDMergeItemAmounts(const TArray<FLDItemAmount>& Amounts)
{
	TArray<FLDItemAmount> Merged;
	for (const FLDItemAmount& A : Amounts)
	{
		if (A.ItemId.IsNone() || A.Count <= 0) continue;
		if (FLDItemAmount* Found = Merged.FindByPredicate(
			[&A](const FLDItemAmount& M) { return M.ItemId == A.ItemId; }))
		{
			Found->Count += A.Count;
		}
		else
		{
			Merged.Add(A);
		}
	}
	return Merged;
}
} // namespace

ULDBuildingComponent::ULDBuildingComponent()
{
	PrimaryComponentTick.bCanEverTick = false;
	// ghost 半透明材质默认软引用（资产由编辑器脚本
	// Tools/EditorScripts/create_ghost_material.py 建；设计师可在
	// 细节面板改指别处）。只存路径不加载，进放置模式才解析一次。
	GhostParentMaterial = TSoftObjectPtr<UMaterialInterface>(
		FSoftObjectPath(TEXT("/Game/Environment/Materials/M_LD_GhostPreview.M_LD_GhostPreview")));
	GhostValidInstanceMaterial = TSoftObjectPtr<UMaterialInterface>(
		FSoftObjectPath(TEXT("/Game/Environment/Materials/MI_LD_GhostValid.MI_LD_GhostValid")));
}

void ULDBuildingComponent::BeginPlay()
{
	Super::BeginPlay();
	ValidatePieceDefs(); // 表配错早暴露在日志，运行时有兜底不崩
	// 关卡预置尖刺陷阱不在建造表内，生成时绑不到：BeginPlay
	// 全图扫一次绑交互修理委托（一次性扫描非常驻 Tick；流式
	// 加载后才出现的预置座不在此列，仍可走建造面板修理自建座）。
	TArray<AActor*> TrapActors;
	UGameplayStatics::GetAllActorsOfClass(this,
		ALDSpikeTrap::StaticClass(), TrapActors);
	for (AActor* Actor : TrapActors)
	{
		BindSpikeTrap(Cast<ALDSpikeTrap>(Actor));
	}
	// 关卡预置捕兽陷阱同口径绑放饵/修理/收获/耐久镜像
	// （一次性扫描非常驻 Tick；自建座在 SpawnActorFor 绑）
	TArray<AActor*> SnareActors;
	UGameplayStatics::GetAllActorsOfClass(this,
		ALDSnareTrap::StaticClass(), SnareActors);
	for (AActor* Actor : SnareActors)
	{
		BindSnareTrap(Cast<ALDSnareTrap>(Actor));
	}
	// 关卡预置电网围栏同口径绑耐久镜像+修理（v17，一次性扫描）
	TArray<AActor*> FenceActors;
	UGameplayStatics::GetAllActorsOfClass(this,
		ALDElectricFence::StaticClass(), FenceActors);
	for (AActor* Actor : FenceActors)
	{
		BindElectricFence(Cast<ALDElectricFence>(Actor));
	}
	// 关卡预置自动弩塔同口径绑耐久镜像+修理+装填（一次性扫描；
	// 自建塔在 SpawnActorFor 生成时绑）
	TArray<AActor*> TurretActors;
	UGameplayStatics::GetAllActorsOfClass(this,
		ALDAutoTurret::StaticClass(), TurretActors);
	for (AActor* Actor : TurretActors)
	{
		BindAutoTurret(Cast<ALDAutoTurret>(Actor));
	}
	// 关卡预置探照灯同口径绑修理+损坏镜像（v21，一次性扫描；
	// 自建灯在 SpawnActorFor 生成时绑）
	TArray<AActor*> SearchlightActors;
	UGameplayStatics::GetAllActorsOfClass(this,
		ALDSearchlight::StaticClass(), SearchlightActors);
	for (AActor* Actor : SearchlightActors)
	{
		BindSearchlight(Cast<ALDSearchlight>(Actor));
	}
	// 关卡预置温室同口径绑交互修理（v34 温室批，一次性扫描；
	// 自建座在 SpawnActorFor 生成时绑）
	TArray<AActor*> GreenhouseActors;
	UGameplayStatics::GetAllActorsOfClass(this,
		ALDGreenhouse::StaticClass(), GreenhouseActors);
	for (AActor* Actor : GreenhouseActors)
	{
		BindGreenhouse(Cast<ALDGreenhouse>(Actor));
	}
	// 关卡预置气象站同口径绑交互修理+运行翻转（v36 气象站
	// 集成，一次性扫描；自建座在 SpawnActorFor 生成时绑）。
	// 绑完立即注入一次档位：预置完好座开局即标准精度，
	// 不等第一次建成/修理/读档才对齐预报组件缓存。
	TArray<AActor*> WeatherStationActors;
	UGameplayStatics::GetAllActorsOfClass(this,
		ALDWeatherStation::StaticClass(), WeatherStationActors);
	for (AActor* Actor : WeatherStationActors)
	{
		BindWeatherStation(Cast<ALDWeatherStation>(Actor));
	}
	// 信号塔关卡不预置（玩家自建，生成时绑）；此处扫描兜底
	// 手工摆放座，绑完与气象站一并注入当刻档位（双完好
	// Precise，见 Docs/RadioTower.md）
	TArray<AActor*> RadioTowerActors;
	UGameplayStatics::GetAllActorsOfClass(this,
		ALDRadioTower::StaticClass(), RadioTowerActors);
	for (AActor* Actor : RadioTowerActors)
	{
		BindRadioTower(Cast<ALDRadioTower>(Actor));
	}
	RefreshWeatherForecastTier();
	// 关卡预置太阳能板同口径绑修理+损坏镜像（v37，一次性
	// 扫描；自建块在 SpawnActorFor 生成时绑）。本批不做关卡
	// 预置（避免与关卡脚本冲突），扫描为空时零动作，预置后
	// 自动生效。
	TArray<AActor*> SolarPanelActors;
	UGameplayStatics::GetAllActorsOfClass(this,
		ALDSolarPanel::StaticClass(), SolarPanelActors);
	for (AActor* Actor : SolarPanelActors)
	{
		BindSolarPanel(Cast<ALDSolarPanel>(Actor));
	}
	// 关卡预置蓄电池组同口径绑修理+损坏镜像（v38，一次性
	// 扫描；自建座在 SpawnActorFor 生成时绑）。本批不做关
	// 卡预置（避免与关卡脚本冲突），扫描为空时零动作，预
	// 置后自动生效。
	TArray<AActor*> BatteryBankActors;
	UGameplayStatics::GetAllActorsOfClass(this,
		ALDBatteryBank::StaticClass(), BatteryBankActors);
	for (AActor* Actor : BatteryBankActors)
	{
		BindBatteryBank(Cast<ALDBatteryBank>(Actor));
	}
	// 关卡预置灌溉塔同口径绑修理+损坏镜像（v39，一次性
	// 扫描；自建座在 SpawnActorFor 生成时绑）。本批不做关
	// 卡预置（避免与关卡脚本冲突），扫描为空时零动作，预
	// 置后自动生效。
	TArray<AActor*> IrrigationActors;
	UGameplayStatics::GetAllActorsOfClass(this,
		ALDIrrigation::StaticClass(), IrrigationActors);
	for (AActor* Actor : IrrigationActors)
	{
		BindIrrigation(Cast<ALDIrrigation>(Actor));
	}
	// 关卡预置风力发电机同口径绑损坏镜像（v41，一次性扫
	// 描；自建机在 SpawnActorFor 生成时绑）。开关/修理分发
	// 在主角侧绑（预置机由主角 BeginPlay 扫描），此处不重
	// 复绑修理委托。
	TArray<AActor*> WindTurbineActors;
	UGameplayStatics::GetAllActorsOfClass(this,
		ALDWindTurbine::StaticClass(), WindTurbineActors);
	for (AActor* Actor : WindTurbineActors)
	{
		BindWindTurbine(Cast<ALDWindTurbine>(Actor));
	}
	// 关卡预置稻草人同口径绑破损翻转耐久镜像（v44，一次
	// 性扫描；自建座在 SpawnActorFor 生成时绑）。开关/修
	// 理分发在主角侧，此处不重复绑修理委托防双扣料。
	TArray<AActor*> ScarecrowActors;
	UGameplayStatics::GetAllActorsOfClass(this,
		ALDScarecrow::StaticClass(), ScarecrowActors);
	for (AActor* Actor : ScarecrowActors)
	{
		BindScarecrow(Cast<ALDScarecrow>(Actor));
	}
}

void ULDBuildingComponent::EndPlay(const EEndPlayReason::Type EndPlayReason)
{
	if (GhostActor)
	{
		GhostActor->Destroy();
		GhostActor = nullptr;
	}
	GhostMaterial = nullptr;
	bGhostActive = false;
	bGhostMaterialResolved = false;
	bGhostTranslucent = false;
	Super::EndPlay(EndPlayReason);
}

int32 ULDBuildingComponent::ValidatePieceDefs() const
{
	int32 Issues = 0;
	for (const FName PieceId : GetAllPieceIds())
	{
		const FLDBuildPieceDef* Def = FindDef(PieceId);
		if (!Def)
		{
			++Issues;
			UE_LOG(LogTemp, Warning, TEXT("[LastDawn][Build] 构件 %s 无定义行"),
				*PieceId.ToString());
			continue;
		}
		// PieceClass 未填/填基类不是问题：ResolvePieceClass 会按约定
		// 路径 BP_Build_<PieceId> 自动接线，蓝图缺失才占位盒兜底。
		// 这里不加载蓝图验证存在（BeginPlay 不同步载构件网格，
		// 手机口径），只 Log 提示接线方式。
		if (Def->PieceClass.IsNull()
			|| Def->PieceClass.ToSoftObjectPath().ToString()
				== TEXT("/Script/LastDawn.LDBuildPiece"))
		{
			UE_LOG(LogTemp, Log,
				TEXT("[LastDawn][Build] 构件 %s 未指定正式 PieceClass，运行时按约定路径 %s 自动接线（蓝图未生成/未进包时占位盒兜底）"),
				*PieceId.ToString(),
				*LDConventionPieceClassPath(PieceId.ToString()));
		}
		if (Def->Costs.IsEmpty())
		{
			++Issues;
			UE_LOG(LogTemp, Warning, TEXT("[LastDawn][Build] 构件 %s 造价为空（免费建造？）"),
				*PieceId.ToString());
		}
		if (Def->MaxHealth <= 0.f)
		{
			++Issues;
			UE_LOG(LogTemp, Warning, TEXT("[LastDawn][Build] 构件 %s MaxHealth=%.0f 非法"),
				*PieceId.ToString(), Def->MaxHealth);
		}
	}
	return Issues;
}

UClass* ULDBuildingComponent::ResolvePieceClass(FName PieceId,
	const FLDBuildPieceDef& Def) const
{
	// 正缓存命中直接用；负缓存命中直接占位盒，不再重试同步加载
	// （失败重试每次放置都走一遍资产查找，手机上纯浪费）。
	if (const TWeakObjectPtr<UClass>* Cached = ResolvedPieceClasses.Find(PieceId))
	{
		if (UClass* Cls = Cached->Get())
		{
			return Cls;
		}
	}
	if (FailedPieceClassLoads.Contains(PieceId))
	{
		return ALDBuildPiece::StaticClass();
	}

	auto Accept = [this, PieceId](UClass* Cls) -> UClass*
	{
		// 必须是 ALDBuildPiece 子类（蓝图父类改错时不拿去 Spawn）；
		// 基类本身不算正式模型，继续走约定路径/占位盒。
		if (Cls && Cls != ALDBuildPiece::StaticClass()
			&& Cls->IsChildOf(ALDBuildPiece::StaticClass()))
		{
			ResolvedPieceClasses.Add(PieceId, Cls);
			UE_LOG(LogTemp, Log,
				TEXT("[LastDawn][Build] 构件 %s 正式模型类已接线：%s"),
				*PieceId.ToString(), *Cls->GetPathName());
			return Cls;
		}
		return nullptr;
	};

	// 1) 表里显式填的类优先（DefaultDefs 已填约定路径；DataTable
	//    行可改指别的蓝图子类，设计师意图优先于约定）。
	if (!Def.PieceClass.IsNull())
	{
		if (UClass* Cls = Accept(Def.PieceClass.LoadSynchronous()))
		{
			return Cls;
		}
	}
	// 2) 未填/填基类/显式路径失效：按约定路径自动接线
	//    BP_Build_<PieceId>（与表里已填的约定路径相同时不重复载）。
	const FString ConventionPath =
		LDConventionPieceClassPath(PieceId.ToString());
	if (Def.PieceClass.ToSoftObjectPath().ToString() != ConventionPath)
	{
		const TSoftClassPtr<ALDBuildPiece> ConventionClass(
			FSoftObjectPath(*ConventionPath));
		if (UClass* Cls = Accept(ConventionClass.LoadSynchronous()))
		{
			return Cls;
		}
	}
	// 3) 约定蓝图也载不到（脚本未跑/蓝图未生成/未 Cook 进包）：
	//    兜底基类占位盒，游戏照常能建，每构件只警告一次。
	//    LoadSynchronous 只在首次放置/读档/进预览时发生，结果已
	//    正/负缓存，不在每帧路径上。
	FailedPieceClassLoads.Add(PieceId);
	if (!WarnedMissingPieceClass.Contains(PieceId))
	{
		WarnedMissingPieceClass.Add(PieceId);
		UE_LOG(LogTemp, Warning,
			TEXT("[LastDawn][Build] 构件 %s 正式模型蓝图载入失败（约定路径 %s），兜底 ALDBuildPiece 占位盒；请确认已跑 create_building_blueprints.py 生成蓝图且目录已 Cook 进包"),
			*PieceId.ToString(), *ConventionPath);
	}
	return ALDBuildPiece::StaticClass();
}

FVector ULDBuildingComponent::PlaceholderSizeFor(ELDBuildSnapType Type)
{
	switch (Type)
	{
	case ELDBuildSnapType::Foundation: return FVector(300.f, 300.f, 40.f);
	case ELDBuildSnapType::Wall:       return FVector(300.f, 30.f, 300.f);
	case ELDBuildSnapType::Floor:      return FVector(300.f, 300.f, 30.f);
	case ELDBuildSnapType::Roof:       return FVector(300.f, 300.f, 30.f);
	case ELDBuildSnapType::Prop:       return FVector(120.f, 120.f, 120.f);
	}
	return FVector(300.f, 300.f, 300.f);
}

const TMap<FName, FLDBuildPieceDef>& ULDBuildingComponent::DefaultDefs()
{
	static const TMap<FName, FLDBuildPieceDef> Defs = []()
	{
		TMap<FName, FLDBuildPieceDef> M;
		auto Add = [&M](const TCHAR* Id, const TCHAR* Name, ELDBuildSnapType Type,
			TArray<FLDItemAmount> Costs, float Health)
		{
			FLDBuildPieceDef D;
			D.DisplayName = FText::FromString(Name);
			D.SnapType = Type; D.Costs = MoveTemp(Costs); D.MaxHealth = Health;
			// 默认映射：按约定路径软引用正式模型蓝图
			// BP_Build_<PieceId>（create_building_blueprints.py 产物，
			// 只存路径不加载，首次放置/预览才同步载并缓存）。
			// 蓝图未生成/未进包时 ResolvePieceClass 兜底基类占位盒
			// （按 SnapType 尺寸），放下去仍有实体。代码软引用
			// Cooker 不自动收集，靠 DefaultGame.ini 的
			// DirectoriesToAlwaysCook 把蓝图目录带进包。
			D.PieceClass = TSoftClassPtr<ALDBuildPiece>(FSoftObjectPath(
				*LDConventionPieceClassPath(FString(Id))));
			M.Add(FName(Id), D);
		};
		Add(TEXT("Foundation"), TEXT("地基"), ELDBuildSnapType::Foundation,
			{ FLDItemAmount(TEXT("Wood"), 10) }, 500.f);
		Add(TEXT("Wall"), TEXT("木墙"), ELDBuildSnapType::Wall,
			{ FLDItemAmount(TEXT("Plank"), 4) }, 300.f);
		Add(TEXT("Floor"), TEXT("地板"), ELDBuildSnapType::Floor,
			{ FLDItemAmount(TEXT("Plank"), 6) }, 350.f);
		Add(TEXT("Roof"), TEXT("屋顶"), ELDBuildSnapType::Roof,
			{ FLDItemAmount(TEXT("Plank"), 4), FLDItemAmount(TEXT("Fiber"), 2) }, 250.f);
		Add(TEXT("Campfire"), TEXT("篝火"), ELDBuildSnapType::Prop,
			{ FLDItemAmount(TEXT("Stone"), 5), FLDItemAmount(TEXT("Wood"), 3) }, 100.f);
		Add(TEXT("Workbench"), TEXT("工作台"), ELDBuildSnapType::Prop,
			{ FLDItemAmount(TEXT("Plank"), 6), FLDItemAmount(TEXT("Scrap"), 2) }, 200.f);
		// —— 营地储物箱（24 格仓储，与背包按格互转）：同
		// RainCollector 口径，PieceClass 显式指 C++ 本类
		// ALDStorageChest（继承 ALDBuildPiece），不走约定蓝图
		// BP_Build_StorageBox（那是占位件、无仓储逻辑）；造价即
		// 配方：木板做箱体箱盖、废铁做箍带锁扣。ghost 预览仍是
		// 基类占位盒。箱内内容存档 v12 已接入
		// （WorldData.StorageChests 按 ChestId 对号），拆除前
		// 查 CanDemolish：非空拒绝拆除（见 CanDemolishPiece）。——
		Add(TEXT("StorageBox"), TEXT("储物箱"), ELDBuildSnapType::Prop,
			{ FLDItemAmount(TEXT("Plank"), 6),
			  FLDItemAmount(TEXT("Scrap"), 2) }, 200.f);
		if (FLDBuildPieceDef* ChestDef = M.Find(FName(TEXT("StorageBox"))))
		{
			ChestDef->PieceClass = TSoftClassPtr<ALDBuildPiece>(
				FSoftObjectPath(TEXT("/Script/LastDawn.LDStorageChest")));
		}
		// —— 雨水收集器（生存补水源，Docs/RainCollector.md）：
		// 制作系统产物只能是背包物品、放不下设施，故配方走
		// 建造构件表（造价即配方，不绑 Workbench 站——建造
		// 系统无站标记概念，营地预置两台已够开局，自建是扩
		// 产）。造价/耐久引用本类静态表 BuildCosts()/
		// SuggestedMaxHealth 防两处漂移（木板 6+废铁 5+纤维
		// 3、耐久 200，同织布机行口径）。与篝火/工作台构件
		// 不同，PieceClass 不走约定蓝图 BP_Build_RainCollector
		// （那是 ALDBuildPiece 占位件、无蓄水逻辑），显式指
		// ALDRainCollector 本类（继承 ALDBuildPiece，
		// ResolvePieceClass 验收通过）：玩家自建的收集器与营地
		// 预置同类同逻辑，蓄水按落点派生 CollectorId 进存档
		// v9。ghost 按桶体/集雨盘/双支腿共享布局表拼实形
		// （见 ApplyGhostMesh）；桶内有水拒拆防吞水（见
		// CanDemolishPiece）；破损停集水、主角 Interact 无可
		// 取水时走修理。无需跑 create_building_blueprints.py
		// 为本构件建蓝图。——
		Add(TEXT("RainCollector"), TEXT("雨水收集器"), ELDBuildSnapType::Prop,
			ALDRainCollector::BuildCosts(),
			ALDRainCollector::SuggestedMaxHealth);
		if (FLDBuildPieceDef* RainDef = M.Find(FName(TEXT("RainCollector"))))
		{
			RainDef->PieceClass = TSoftClassPtr<ALDBuildPiece>(
				FSoftObjectPath(TEXT("/Script/LastDawn.LDRainCollector")));
		}
		// —— 净水器（无人值守批量过滤浑水成净水）：同
		// RainCollector 口径，PieceClass 显式指 C++ 本类
		// ALDWaterPurifier（继承 ALDBuildPiece），不走约定蓝图
		// BP_Build_WaterPurifier（那是占位件、无过滤逻辑）；
		// 造价即配方：木板做机身框架、废铁做滤筒管路、纤维做
		// 首装滤芯，耐久 180 与 ALDWaterPurifier 构造 MaxHealth
		// 一致。ghost 预览仍是基类占位盒。队列/内仓状态存档
		// v15 已接入（WorldData.WaterPurifiers 按 PurifierId
		// 对号），拆除前查 CanDemolish：非空拒绝拆除（见
		// CanDemolishPiece）。无需跑
		// create_building_blueprints.py 为本构件建蓝图。——
		Add(TEXT("WaterPurifier"), TEXT("净水器"), ELDBuildSnapType::Prop,
			{ FLDItemAmount(TEXT("Plank"), 4),
			  FLDItemAmount(TEXT("Scrap"), 6),
			  FLDItemAmount(TEXT("Fiber"), 4) }, 180.f);
		if (FLDBuildPieceDef* PurifierDef = M.Find(FName(TEXT("WaterPurifier"))))
		{
			PurifierDef->PieceClass = TSoftClassPtr<ALDBuildPiece>(
				FSoftObjectPath(TEXT("/Script/LastDawn.LDWaterPurifier")));
		}
		// —— 畜牧围栏（自建扩产）：包装件生成真围栏本体，造价/
		// 耐久与 ALDLivestockPenBuildPiece 常量一致；PieceClass
		// 显式指 C++ 本类（同 RainCollector 口径）。栏内有动物/
		// 待收存货时 CanDemolishPiece 拒绝拆除防吞。——
		Add(TEXT("LivestockPen"), TEXT("畜牧围栏"), ELDBuildSnapType::Prop,
			ALDLivestockPenBuildPiece::BuildCosts(),
			ALDLivestockPenBuildPiece::BuildMaxHealth);
		if (FLDBuildPieceDef* PenDef = M.Find(FName(TEXT("LivestockPen"))))
		{
			PenDef->PieceClass = TSoftClassPtr<ALDBuildPiece>(
				FSoftObjectPath(TEXT("/Script/LastDawn.LDLivestockPenBuildPiece")));
		}
		// —— 营地防御陷阱（尖刺陷阱+绊索警报，对标明日之后营地
		// 防御）：同 RainCollector 口径，PieceClass 显式指 C++
		// 本类（ALDSpikeTrap/ALDTripwireAlarm 均继承
		// ALDBuildPiece），不走约定蓝图；ghost 预览仍是基类占位
		// 盒。尖刺陷阱造价木板做底座+废铁做尖刺，耐久 120 与
		// ALDSpikeTrap 构造 MaxHealth 一致；绊索警报造价纤维
		// 做绊索+废铁做警报罐，耐久 60 与 ALDTripwireAlarm 构造
		// 一致。防御计数口径（SyncDefenseToStory 现只认 Wall）
		// 待集成方把两陷阱 PieceId 纳入 DefensiveCount。——
		Add(TEXT("SpikeTrap"), TEXT("尖刺陷阱"), ELDBuildSnapType::Prop,
			{ FLDItemAmount(TEXT("Plank"), 4), FLDItemAmount(TEXT("Scrap"), 6) },
			120.f);
		if (FLDBuildPieceDef* SpikeDef = M.Find(FName(TEXT("SpikeTrap"))))
		{
			SpikeDef->PieceClass = TSoftClassPtr<ALDBuildPiece>(
				FSoftObjectPath(TEXT("/Script/LastDawn.LDSpikeTrap")));
		}
		Add(TEXT("TripwireAlarm"), TEXT("绊索警报"), ELDBuildSnapType::Prop,
			{ FLDItemAmount(TEXT("Fiber"), 4), FLDItemAmount(TEXT("Scrap"), 2) },
			60.f);
		if (FLDBuildPieceDef* TripDef = M.Find(FName(TEXT("TripwireAlarm"))))
		{
			TripDef->PieceClass = TSoftClassPtr<ALDBuildPiece>(
				FSoftObjectPath(TEXT("/Script/LastDawn.LDTripwireAlarm")));
		}
		// —— 捕兽陷阱（狩猎线，Docs/SnareTrap.md）：木桩+绳套+
		// 触发簧片造价 Wood x6+Fiber x8+Scrap x2，耐久 60 与
		// ALDSnareTrap 构造 MaxHealth 一致。PieceClass 显式指
		// C++ 本类不走约定蓝图；ghost 预览基类占位盒同尖刺。
		Add(TEXT("SnareTrap"), TEXT("捕兽陷阱"), ELDBuildSnapType::Prop,
			{ FLDItemAmount(TEXT("Wood"), 6), FLDItemAmount(TEXT("Fiber"), 8),
				FLDItemAmount(TEXT("Scrap"), 2) },
			60.f);
		if (FLDBuildPieceDef* SnareDef = M.Find(FName(TEXT("SnareTrap"))))
		{
			SnareDef->PieceClass = TSoftClassPtr<ALDBuildPiece>(
				FSoftObjectPath(TEXT("/Script/LastDawn.LDSnareTrap")));
		}
		// —— 电力（v17，Docs/PowerSystem.md）：发电机 100W 核心
		// 设施造价废铁 12+木板 4、耐久 200；电网围栏 30W/段
		// 造价废铁 6+木板 2、耐久 180 与 ALDElectricFence 构造
		// MaxHealth 一致。PieceClass 显式指 C++ 本类不走约定
		// 蓝图，骨架值待真机回校。——
		Add(TEXT("Generator"), TEXT("发电机"), ELDBuildSnapType::Prop,
			{ FLDItemAmount(TEXT("Scrap"), 12), FLDItemAmount(TEXT("Plank"), 4) },
			200.f);
		if (FLDBuildPieceDef* GenDef = M.Find(FName(TEXT("Generator"))))
		{
			GenDef->PieceClass = TSoftClassPtr<ALDBuildPiece>(
				FSoftObjectPath(TEXT("/Script/LastDawn.LDGenerator")));
		}
		Add(TEXT("ElectricFence"), TEXT("电网围栏"), ELDBuildSnapType::Prop,
			{ FLDItemAmount(TEXT("Scrap"), 6), FLDItemAmount(TEXT("Plank"), 2) },
			180.f);
		if (FLDBuildPieceDef* FenceDef = M.Find(FName(TEXT("ElectricFence"))))
		{
			FenceDef->PieceClass = TSoftClassPtr<ALDBuildPiece>(
				FSoftObjectPath(TEXT("/Script/LastDawn.LDElectricFence")));
		}
		// —— 自动弩塔（营地防御，40W/座、优先级 90 低于围栏）：
		// 造价木板做弩身支架+废铁做弩机转盘+纤维做弩弦绑扎，
		// 耐久 220 与 ALDAutoTurret 构造 MaxHealth 一致。弹仓装
		// 现有物品 Ammo_Arrow（与弓共用，不另造弩箭物品）。
		// PieceClass 显式指 C++ 本类不走约定蓝图，骨架值待真机
		// 回校。——
		Add(TEXT("AutoTurret"), TEXT("自动弩塔"), ELDBuildSnapType::Prop,
			{ FLDItemAmount(TEXT("Plank"), 6),
			  FLDItemAmount(TEXT("Scrap"), 8),
			  FLDItemAmount(TEXT("Fiber"), 2) },
			220.f);
		if (FLDBuildPieceDef* TurretDef = M.Find(FName(TEXT("AutoTurret"))))
		{
			TurretDef->PieceClass = TSoftClassPtr<ALDBuildPiece>(
				FSoftObjectPath(TEXT("/Script/LastDawn.LDAutoTurret")));
		}
		// —— 探照灯（v21，Docs/PowerSystem.md）：15W/优先级 10
		// 照明最低档，造价废铁做灯杆灯头+木板做底座，耐久 120
		// 与 ALDSearchlight 构造 MaxHealth 一致。PieceClass
		// 显式指 C++ 本类不走约定蓝图，骨架值待真机回校。——
		Add(TEXT("Searchlight"), TEXT("探照灯"), ELDBuildSnapType::Prop,
			{ FLDItemAmount(TEXT("Scrap"), 4), FLDItemAmount(TEXT("Plank"), 2) },
			120.f);
		if (FLDBuildPieceDef* SearchlightDef = M.Find(FName(TEXT("Searchlight"))))
		{
			SearchlightDef->PieceClass = TSoftClassPtr<ALDBuildPiece>(
				FSoftObjectPath(TEXT("/Script/LastDawn.LDSearchlight")));
		}
		// —— 瞭望塔（营地防御预警，Docs/Watchtower.md）：包装件
		// 生成真塔本体（同畜牧围栏模式），造价/耐久与
		// ALDWatchtowerBuildPiece 常量一致（Plank14/Wood10/
		// Fiber4/Scrap2、耐久 400）；PieceClass 显式指 C++ 本类
		// 不走约定蓝图。ghost 按塔本体布局表拼实形（见
		// ApplyGhostMesh）；警报 Toast 由 HUD 绑塔本体委托
		// （SpawnActorFor 生成后补绑）；无内容物，拆除走
		// CanDemolishPiece 通用路径。存档段主线并入 v28。——
		Add(TEXT("Watchtower"), TEXT("瞭望塔"), ELDBuildSnapType::Prop,
			ALDWatchtowerBuildPiece::BuildCosts(),
			ALDWatchtowerBuildPiece::BuildMaxHealth);
		if (FLDBuildPieceDef* TowerDef = M.Find(FName(TEXT("Watchtower"))))
		{
			TowerDef->PieceClass = TSoftClassPtr<ALDBuildPiece>(
				FSoftObjectPath(TEXT("/Script/LastDawn.LDWatchtowerBuildPiece")));
		}
		// —— 发酵桶（发酵酿造线，Docs/Fermentation.md）：同
		// 净水器口径，PieceClass 显式指 C++ 本类
		// ALDFermentBarrel（继承 ALDBuildPiece），不走约定蓝图；
		// 造价即配方：木板做桶身、废铁做桶箍龙头、纤维做密封，
		// 耐久 160 与 ALDFermentBarrel 构造 MaxHealth 一致。
		// ghost 预览仍是基类占位盒。桶内批次/成酿存档字段已
		// 定义（FLDFermentBarrelSaveData），落盘待主线并入
		// v33（<33 跳过，合并说明见 Docs/Fermentation.md §6）；
		// 拆除前查 CanDemolish：非空拒绝拆除（见
		// CanDemolishPiece）。——
		Add(TEXT("FermentBarrel"), TEXT("发酵桶"), ELDBuildSnapType::Prop,
			{ FLDItemAmount(TEXT("Plank"), 6),
			  FLDItemAmount(TEXT("Scrap"), 2),
			  FLDItemAmount(TEXT("Fiber"), 2) }, 160.f);
		if (FLDBuildPieceDef* BarrelDef = M.Find(FName(TEXT("FermentBarrel"))))
		{
			BarrelDef->PieceClass = TSoftClassPtr<ALDBuildPiece>(
				FSoftObjectPath(TEXT("/Script/LastDawn.LDFermentBarrel")));
		}
		// —— 温室大棚（种植线冬季延伸，v34，Docs/Greenhouse.md）：
		// 同发酵桶口径，PieceClass 显式指 C++ 本类
		// ALDGreenhouse（继承 ALDBuildPiece），不走约定蓝图；
		// 造价即配方：木板做框架地梁、废铁做骨架铰链、纤维做
		// 棚膜绑扎保温层，耐久 260 与 ALDGreenhouse 构造
		// MaxHealth 一致。ghost 预览仍是基类占位盒。棚内作物
		// 生长加速/冬季寒潮防冻经地块庇护登记真接通；棚膜
		// 破损（耐久<=30%）庇护失效、交互走修理委托；无内容
		// 物恒可拆（CanDemolishPiece 登记口径）。通风口开关
		// 存档 v34 按 GreenhouseId 落盘。——
		Add(TEXT("Greenhouse"), TEXT("温室大棚"), ELDBuildSnapType::Prop,
			{ FLDItemAmount(TEXT("Plank"), 12),
			  FLDItemAmount(TEXT("Scrap"), 6),
			  FLDItemAmount(TEXT("Fiber"), 8) }, 260.f);
		if (FLDBuildPieceDef* GreenhouseDef = M.Find(FName(TEXT("Greenhouse"))))
		{
			GreenhouseDef->PieceClass = TSoftClassPtr<ALDBuildPiece>(
				FSoftObjectPath(TEXT("/Script/LastDawn.LDGreenhouse")));
		}
		// —— 地窖保鲜储藏（2027-01-01 集成批，v35，
		// Docs/RootCellar.md）：同温室口径，PieceClass 显式指
		// C++ 本类 ALDRootCellar（继承 ALDBuildPiece），不走
		// 约定蓝图；造价木板做窖盖木轨、废铁做拉手通风管、
		// 纤维做密封保温层，耐久 300 与 ALDRootCellar 构造
		// 一致。ghost 预览仍是基类占位盒。窖内物品/新鲜度
		// 存档 v35 按 CellarId 落盘；拆除前查 CanDemolish
		// 非空拒绝（见 CanDemolishPiece）。——
		Add(TEXT("RootCellar"), TEXT("地窖"), ELDBuildSnapType::Prop,
			{ FLDItemAmount(TEXT("Plank"), 10),
			  FLDItemAmount(TEXT("Scrap"), 4),
			  FLDItemAmount(TEXT("Fiber"), 6) }, 300.f);
		if (FLDBuildPieceDef* CellarDef = M.Find(FName(TEXT("RootCellar"))))
		{
			CellarDef->PieceClass = TSoftClassPtr<ALDBuildPiece>(
				FSoftObjectPath(TEXT("/Script/LastDawn.LDRootCellar")));
		}
		// —— 气象站（天气预报准确率档位，v36，
		// Docs/WeatherStation.md）：同地窖口径，PieceClass
		// 显式指 C++ 本类 ALDWeatherStation（继承
		// ALDBuildPiece），不走约定蓝图；造价/耐久直接引用
		// 本类静态表 BuildCosts()/BuildMaxHealth 防两处漂移
		// （木板 8+废铁 6+电子元件 1 作传感核心、耐久
		// 200）。ghost 预览仍是基类占位盒。营地至多一座
		// 守卫在 CanPlace/建造面板查 CanBuildWeatherStation；
		// 开关/预置座耐久存档 v36 按 StationId 落盘。——
		Add(TEXT("WeatherStation"), TEXT("气象站"), ELDBuildSnapType::Prop,
			ALDWeatherStation::BuildCosts(),
			ALDWeatherStation::BuildMaxHealth);
		if (FLDBuildPieceDef* StationDef = M.Find(FName(TEXT("WeatherStation"))))
		{
			StationDef->PieceClass = TSoftClassPtr<ALDBuildPiece>(
				FSoftObjectPath(TEXT("/Script/LastDawn.LDWeatherStation")));
		}
		// —— 太阳能板（无油发电并网，v37，Docs/PowerSystem.md
		// 太阳能板一节）：同气象站口径，PieceClass 显式指 C++
		// 本类 ALDSolarPanel（继承 ALDBuildPiece），不走约定
		// 蓝图；造价/耐久直接引用本类静态表 BuildCosts()/
		// BuildMaxHealth 防两处漂移（木板 6+废铁 6+纤维 2、
		// 耐久 200）。ghost 按板体共享布局表拼实形（见
		// ApplyGhostMesh）；出力并入发电机同一本电力账，不设
		// 数量上限；出力不存档，耐久存档 v37 按 SolarId 落盘
		// （预置块兜底）。——
		Add(TEXT("SolarPanel"), TEXT("太阳能板"), ELDBuildSnapType::Prop,
			ALDSolarPanel::BuildCosts(),
			ALDSolarPanel::BuildMaxHealth);
		if (FLDBuildPieceDef* SolarDef = M.Find(FName(TEXT("SolarPanel"))))
		{
			SolarDef->PieceClass = TSoftClassPtr<ALDBuildPiece>(
				FSoftObjectPath(TEXT("/Script/LastDawn.LDSolarPanel")));
		}
		// —— 蓄电池组（营地储能并网，v38，
		// Docs/BatteryBank.md）：同太阳能板口径，PieceClass
		// 显式指 C++ 本类 ALDBatteryBank（继承
		// ALDBuildPiece），不走约定蓝图；造价/耐久直接引用
		// 本类静态表 BuildCosts()/BuildMaxHealth 防两处漂移
		// （电子元件 2+废铁 8+木板 4、耐久 220）。ghost 按
		// 柜体共享布局表拼实形（见 ApplyGhostMesh）；充放并
		// 入发电机同一本电力账（只吃盈余/只补缺口），营地至
		// 多 2 座守卫在 CanPlace/建造面板查
		// CanBuildBatteryBank；电量/耐久存档 v38 按
		// BatteryId 落盘（预置座兜底）。——
		Add(TEXT("BatteryBank"), TEXT("蓄电池组"), ELDBuildSnapType::Prop,
			ALDBatteryBank::BuildCosts(),
			ALDBatteryBank::BuildMaxHealth);
		if (FLDBuildPieceDef* BatteryDef = M.Find(FName(TEXT("BatteryBank"))))
		{
			BatteryDef->PieceClass = TSoftClassPtr<ALDBuildPiece>(
				FSoftObjectPath(TEXT("/Script/LastDawn.LDBatteryBank")));
		}
		// —— 晾晒架（风干保鲜，v38 并入，Docs/DryingRack.md）：
		// 同蓄电池组口径，PieceClass 显式指 C++ 本类
		// ALDDryingRack（继承 ALDBuildPiece），不走约定蓝图；
		// 造价/耐久直接引用本类静态表 BuildCosts()/
		// SuggestedMaxHealth 防两处漂移（木板 4+纤维 4、
		// 耐久 120）。ghost 预览仍是基类占位盒。架位/成品仓
		// 存档并入 v38 按 RackId 落盘（不升版）；拆除前查
		// CanDemolish 非空拒绝（见 CanDemolishPiece）。建造
		// 面板经 GetAllPieceIds 自动收录本行，无清单需同步。——
		Add(TEXT("DryingRack"), TEXT("晾晒架"), ELDBuildSnapType::Prop,
			ALDDryingRack::BuildCosts(),
			ALDDryingRack::SuggestedMaxHealth);
		if (FLDBuildPieceDef* RackDef = M.Find(FName(TEXT("DryingRack"))))
		{
			RackDef->PieceClass = TSoftClassPtr<ALDBuildPiece>(
				FSoftObjectPath(TEXT("/Script/LastDawn.LDDryingRack")));
		}
		// —— 堆肥箱（有机废料转有机肥，v39，
		// Docs/CompostBin.md）：同晾晒架口径，PieceClass
		// 显式指 C++ 本类 ALDCompostBin（继承
		// ALDBuildPiece），不走约定蓝图；造价/耐久直接引用
		// 本类静态表 BuildCosts()/BuildMaxHealth 防两处漂移
		// （木板 6+纤维 4、耐久 140）。ghost 按箱体共享布局
		// 表拼实形（见 ApplyGhostMesh）；料仓/成肥仓存档
		// v39 按 BinId 落盘；拆除前查 CanDemolish 非空拒绝
		// （见 CanDemolishPiece）。——
		Add(TEXT("CompostBin"), TEXT("堆肥箱"), ELDBuildSnapType::Prop,
			ALDCompostBin::BuildCosts(),
			ALDCompostBin::BuildMaxHealth);
		if (FLDBuildPieceDef* CompostDef = M.Find(FName(TEXT("CompostBin"))))
		{
			CompostDef->PieceClass = TSoftClassPtr<ALDBuildPiece>(
				FSoftObjectPath(TEXT("/Script/LastDawn.LDCompostBin")));
		}
		// —— 灌溉塔（滴灌自动化，v39，Docs/Irrigation.md）：
		// 同堆肥箱口径，PieceClass 显式指 C++ 本类
		// ALDIrrigation；造价/耐久引用本类静态表
		// BuildCosts()/BuildMaxHealth（木板 8+废铁 8+纤维
		// 4、耐久 220）。ghost 按塔体共享布局表拼实形；
		// 滴灌会话中注册 20W/优先级 50 进发电机同一本账，
		// 待机注销、无需求时电力账恒等；开关/水箱余水存档
		// v39 按 IrrigationId 落盘；水箱余水 >=1 份拒拆
		// （见 CanDemolishPiece）。——
		Add(TEXT("Irrigation"), TEXT("灌溉塔"), ELDBuildSnapType::Prop,
			ALDIrrigation::BuildCosts(),
			ALDIrrigation::BuildMaxHealth);
		if (FLDBuildPieceDef* IrrigationDef = M.Find(FName(TEXT("Irrigation"))))
		{
			IrrigationDef->PieceClass = TSoftClassPtr<ALDBuildPiece>(
				FSoftObjectPath(TEXT("/Script/LastDawn.LDIrrigation")));
		}
		// —— 蜂箱（养蜂产蜜，v39，Docs/Beehive.md）：同堆肥
		// 箱口径，PieceClass 显式指 C++ 本类 ALDBeehive；
		// 造价/耐久引用本类静态表 BuildCosts()/
		// SuggestedMaxHealth（木板 6+纤维 4、耐久 140）。
		// ghost 按叠层箱体共享布局表拼实形；蜂群/存货存档
		// v39 按 HiveId 落盘（营地预置一座已安家，见关卡
		// 脚本 BEEHIVE_PLACEMENTS）；有蜂群或存货非空拒拆
		// （见 CanDemolishPiece）。——
		Add(TEXT("Beehive"), TEXT("蜂箱"), ELDBuildSnapType::Prop,
			ALDBeehive::BuildCosts(),
			ALDBeehive::SuggestedMaxHealth);
		if (FLDBuildPieceDef* BeehiveDef = M.Find(FName(TEXT("Beehive"))))
		{
			BeehiveDef->PieceClass = TSoftClassPtr<ALDBuildPiece>(
				FSoftObjectPath(TEXT("/Script/LastDawn.LDBeehive")));
		}
		// —— 烛台（蜂蜡照明，v40，Docs/CandleStand.md）：同蜂箱
		// 口径，PieceClass 显式指 C++ 本类 ALDCandleStand；造价/
		// 耐久引用本类静态表 BuildCosts()/SuggestedMaxHealth
		// （木板 4+纤维 2、耐久 120）。ghost 按台体共享布局表拼
		// 实形；燃料/点燃存档 v40 按 StandId 落盘；台内有蜂蜡拒
		// 拆（见 CanDemolishPiece）。——
		Add(TEXT("CandleStand"), TEXT("烛台"), ELDBuildSnapType::Prop,
			ALDCandleStand::BuildCosts(),
			ALDCandleStand::SuggestedMaxHealth);
		if (FLDBuildPieceDef* CandleDef = M.Find(FName(TEXT("CandleStand"))))
		{
			CandleDef->PieceClass = TSoftClassPtr<ALDBuildPiece>(
				FSoftObjectPath(TEXT("/Script/LastDawn.LDCandleStand")));
		}
		// —— 鞣皮架（兽皮鞣皮革，v40，Docs/TanningRack.md）：同
		// 蜂箱口径，PieceClass 显式指 C++ 本类 ALDTanningRack；
		// 造价/耐久引用本类静态表 BuildCosts()/
		// SuggestedMaxHealth（木板 8+纤维 6、耐久 160）。ghost
		// 按架体共享布局表拼实形；架位/成品存档 v40 按 RackId
		// 落盘；架上有皮或成品非空拒拆（见 CanDemolishPiece）。——
		Add(TEXT("TanningRack"), TEXT("鞣皮架"), ELDBuildSnapType::Prop,
			ALDTanningRack::BuildCosts(),
			ALDTanningRack::SuggestedMaxHealth);
		if (FLDBuildPieceDef* TanningDef = M.Find(FName(TEXT("TanningRack"))))
		{
			TanningDef->PieceClass = TSoftClassPtr<ALDBuildPiece>(
				FSoftObjectPath(TEXT("/Script/LastDawn.LDTanningRack")));
		}
		// —— 风力发电机（无油发电，v41，Docs/WindTurbine.md）：
		// 同太阳能板口径，PieceClass 显式指 C++ 本类
		// ALDWindTurbine；造价/耐久引用本类静态表
		// BuildCosts()/SuggestedMaxHealth（木板 8+废铁 10+
		// 纤维 4、耐久 260）。晴 60W/雾 75W/雨·沙尘 110W、
		// 夜里不归零，走 ILDPowerSupply 向最近发电机并网
		// （电力账权威在发电机，本表不另记功率）；ghost 按
		// 塔体共享布局表拼实形；开关/耐久存档 v41 按
		// TurbineId 落盘；无内容物恒可拆（见
		// CanDemolishPiece）。——
		Add(TEXT("WindTurbine"), TEXT("风力发电机"), ELDBuildSnapType::Prop,
			ALDWindTurbine::BuildCosts(),
			ALDWindTurbine::SuggestedMaxHealth);
		if (FLDBuildPieceDef* WindDef = M.Find(FName(TEXT("WindTurbine"))))
		{
			WindDef->PieceClass = TSoftClassPtr<ALDBuildPiece>(
				FSoftObjectPath(TEXT("/Script/LastDawn.LDWindTurbine")));
		}
		// —— 土窑（烧炭，v41，Docs/Kiln.md）：同鞣皮架口径，
		// PieceClass 显式指 C++ 本类 ALDKiln；造价/耐久引用
		// 本类静态表 BuildCosts()/SuggestedMaxHealth（石头
		// 12+木材 4、耐久 300）。单批 6 木闷烧 600 秒出 4
		// 木炭、雨天暂停、成品仓 12；ghost 按窑体共享布局
		// 表拼实形；批状态/成品存档 v41 按 KilnId 落盘；闷
		// 烧中或有待取炭拒拆（见 CanDemolishPiece）。——
		Add(TEXT("Kiln"), TEXT("土窑"), ELDBuildSnapType::Prop,
			ALDKiln::BuildCosts(),
			ALDKiln::SuggestedMaxHealth);
		if (FLDBuildPieceDef* KilnDef = M.Find(FName(TEXT("Kiln"))))
		{
			KilnDef->PieceClass = TSoftClassPtr<ALDBuildPiece>(
				FSoftObjectPath(TEXT("/Script/LastDawn.LDKiln")));
		}
		// —— 熏肉架（熏制保鲜，v41，Docs/Smokehouse.md）：同
		// 鞣皮架口径，PieceClass 显式指 C++ 本类
		// ALDSmokehouse；造价/耐久引用本类静态表
		// BuildCosts()/SuggestedMaxHealth（石头 6+木板 6+
		// 废铁 2、耐久 200）。6 挂位并行 50 秒/份、烧木材、
		// 雨天半速、成品仓 12；ghost 按架体共享布局表拼实
		// 形；挂位/熏料/成品存档 v41 按 SmokehouseId 落
		// 盘；挂肉或成品待取拒拆（见 CanDemolishPiece）。——
		Add(TEXT("Smokehouse"), TEXT("熏肉架"), ELDBuildSnapType::Prop,
			ALDSmokehouse::BuildCosts(),
			ALDSmokehouse::SuggestedMaxHealth);
		if (FLDBuildPieceDef* SmokeDef = M.Find(FName(TEXT("Smokehouse"))))
		{
			SmokeDef->PieceClass = TSoftClassPtr<ALDBuildPiece>(
				FSoftObjectPath(TEXT("/Script/LastDawn.LDSmokehouse")));
		}
		// —— 织布机（纤维织布，v42，Docs/Loom.md）：同熏
		// 肉架口径，PieceClass 显式指 C++ 本类 ALDLoom；
		// 造价/耐久引用本类静态表 BuildCosts()/
		// SuggestedMaxHealth（木板 8+木材 4+纤维 4、耐久
		// 180）。4 织位并行 4 纤维织 360 秒出 1 布料、雨
		// 天不暂停、成品仓 12；ghost 按机体共享布局表拼
		// 实形；织位/成品存档 v42 按 LoomId 落盘；织位有
		// 料或成品待取拒拆（见 CanDemolishPiece）。——
		Add(TEXT("Loom"), TEXT("织布机"), ELDBuildSnapType::Prop,
			ALDLoom::BuildCosts(),
			ALDLoom::SuggestedMaxHealth);
		if (FLDBuildPieceDef* LoomDef = M.Find(FName(TEXT("Loom"))))
		{
			LoomDef->PieceClass = TSoftClassPtr<ALDBuildPiece>(
				FSoftObjectPath(TEXT("/Script/LastDawn.LDLoom")));
		}
		// —— 捕鱼笼（被动捕鱼，v43，Docs/FishTrap.md）：
		// 同织布机口径，PieceClass 显式指 C++ 本类
		// ALDFishTrap；造价/耐久引用本类静态表
		// BuildCosts()/SuggestedMaxHealth（木板 6+纤维
		// 4+废铁 2、耐久 160）。投饵下笼 600 秒一轮被动
		// 判定、笼仓 6 条生鱼、酸雨作废由 GameMode 低频
		// 注入；ghost 按笼体共享布局表拼实形；饵料/笼仓
		// 存档 v43 按 TrapId 落盘；笼内有鱼或饵效未尽拒
		// 拆（见 CanDemolishPiece）。摆放不做水域校验
		// （建造系统暂无水域判定口径，先放行靠玩家自选
		// 河湾、本地 +X 朝水，关卡预置 FishTrap_River_01
		// 示范落点）。——
		Add(TEXT("FishTrap"), TEXT("捕鱼笼"), ELDBuildSnapType::Prop,
			ALDFishTrap::BuildCosts(),
			ALDFishTrap::SuggestedMaxHealth);
		if (FLDBuildPieceDef* FishTrapDef = M.Find(FName(TEXT("FishTrap"))))
		{
			FishTrapDef->PieceClass = TSoftClassPtr<ALDBuildPiece>(
				FSoftObjectPath(TEXT("/Script/LastDawn.LDFishTrap")));
		}
		// —— 制盐盘（晒盐，v43，Docs/SaltPan.md）：同织
		// 布机口径，PieceClass 显式指 C++ 本类
		// ALDSaltPan；造价/耐久引用本类静态表
		// BuildCosts()/SuggestedMaxHealth（木板 8+废铁
		// 4+石 6、耐久 180）。2 份水晒 900 秒出盐（脏水
		// 2 份/净水 3 份）、成品仓 12、雨天暂停/入夜减
		// 半由 GameMode 低频注入；ghost 按盘体共享布局
		// 表拼实形；盐水/成品存档 v43 按 SaltPanId 落
		// 盘；盘内有盐水或成品盐拒拆（见
		// CanDemolishPiece）。——
		Add(TEXT("SaltPan"), TEXT("制盐盘"), ELDBuildSnapType::Prop,
			ALDSaltPan::BuildCosts(),
			ALDSaltPan::SuggestedMaxHealth);
		if (FLDBuildPieceDef* SaltPanDef = M.Find(FName(TEXT("SaltPan"))))
		{
			SaltPanDef->PieceClass = TSoftClassPtr<ALDBuildPiece>(
				FSoftObjectPath(TEXT("/Script/LastDawn.LDSaltPan")));
		}
		// —— 储水罐（净水仓储，v43，Docs/WaterTank.md）：
		// 同织布机口径，PieceClass 显式指 C++ 本类
		// ALDWaterTank；造价/耐久引用本类静态表
		// BuildCosts()/SuggestedMaxHealth（木板 10+废
		// 铁 8+纤维 2、耐久 240）。容量净水 20 份、只存
		// 净水、破损漏水、灌溉塔小数抽水留 5 份保留线；
		// ghost 按罐体共享布局表拼实形；存水存档 v43 按
		// TankId 落盘；罐内有水拒拆（见
		// CanDemolishPiece）。——
		Add(TEXT("WaterTank"), TEXT("储水罐"), ELDBuildSnapType::Prop,
			ALDWaterTank::BuildCosts(),
			ALDWaterTank::SuggestedMaxHealth);
		if (FLDBuildPieceDef* WaterTankDef = M.Find(FName(TEXT("WaterTank"))))
		{
			WaterTankDef->PieceClass = TSoftClassPtr<ALDBuildPiece>(
				FSoftObjectPath(TEXT("/Script/LastDawn.LDWaterTank")));
		}
		// —— 奶酪压制架（畜牧深加工，v44，Docs/CheesePress.md）：
		// 同织布机口径，PieceClass 显式指 C++ 本类
		// ALDCheesePress；造价/耐久引用本类静态表
		// BuildCosts()/SuggestedMaxHealth（木板 6+石 4+废铁
		// 2、耐久 160）。4 压位各投羊奶 2 压 900 秒出奶酪
		// 1、成品仓 8、自带棚顶普通雨不停、酸雨暂停由
		// GameMode 低频只注入酸雨；ghost 按架体共享布局表
		// 拼实形；压位/成品存档 v44 按 CheesePressId 落盘；
		// 压位或成品仓非空拒拆（见 CanDemolishPiece）。——
		Add(TEXT("CheesePress"), TEXT("奶酪压制架"), ELDBuildSnapType::Prop,
			ALDCheesePress::BuildCosts(),
			ALDCheesePress::SuggestedMaxHealth);
		if (FLDBuildPieceDef* CheesePressDef = M.Find(FName(TEXT("CheesePress"))))
		{
			CheesePressDef->PieceClass = TSoftClassPtr<ALDBuildPiece>(
				FSoftObjectPath(TEXT("/Script/LastDawn.LDCheesePress")));
		}
		// —— 玻璃工坊（熔制玻璃罐，v44，Docs/Glassworks.md）：
		// 同织布机口径，PieceClass 显式指 C++ 本类
		// ALDGlassworks；造价/耐久引用本类静态表
		// BuildCosts()/SuggestedMaxHealth（石 10+废铁 4、耐久
		// 320）。单炉石头 3+木炭 1 烧 600 秒出玻璃罐 2、成品
		// 仓 12、普通雨半速/酸雨暂停由本类自查天气（不注入）；
		// 炉火夜间吸引走光源吸引组件扫描列；ghost 按炉体共
		// 享布局表拼实形；批状态/成品存档 v44 按 GlassworksId
		// 落盘；烧制中或成品仓非空拒拆（见 CanDemolishPiece）。——
		Add(TEXT("Glassworks"), TEXT("玻璃工坊"), ELDBuildSnapType::Prop,
			ALDGlassworks::BuildCosts(),
			ALDGlassworks::SuggestedMaxHealth);
		if (FLDBuildPieceDef* GlassworksDef = M.Find(FName(TEXT("Glassworks"))))
		{
			GlassworksDef->PieceClass = TSoftClassPtr<ALDBuildPiece>(
				FSoftObjectPath(TEXT("/Script/LastDawn.LDGlassworks")));
		}
		// —— 稻草人诱饵（营地防御，v44，Docs/Scarecrow.md）：
		// 同织布机口径，PieceClass 显式指 C++ 本类
		// ALDScarecrow（本体即建造件、无包装件）；造价/耐久
		// 引用本类静态表 BuildCosts()/SuggestedMaxHealth
		// （木材 6+纤维 8+布料 3、耐久 260）。1Hz 扫描引巡逻
		// 态感染者到外围撕扯、自结算掉耐久（镜像回建造记录
		// 见 BindScarecrow）、破损修理扣 RepairCosts（纤维
		// 4+布料 1）走主角分发；ghost 按假人共享布局表拼实
		// 形；开关存档 v44 按 ScarecrowId 落盘、耐久走建造
		// 记录镜像；无内容物、拆除走通用路径不设非空守卫。——
		Add(TEXT("Scarecrow"), TEXT("稻草人诱饵"), ELDBuildSnapType::Prop,
			ALDScarecrow::BuildCosts(),
			ALDScarecrow::SuggestedMaxHealth);
		if (FLDBuildPieceDef* ScarecrowDef = M.Find(FName(TEXT("Scarecrow"))))
		{
			ScarecrowDef->PieceClass = TSoftClassPtr<ALDBuildPiece>(
				FSoftObjectPath(TEXT("/Script/LastDawn.LDScarecrow")));
		}
		// —— 石磨磨坊（谷物深加工，v45，Docs/Mill.md）：同
		// 奶酪压制架口径，PieceClass 显式指 C++ 本类 ALDMill；
		// 造价/耐久引用本类静态表 BuildCosts()/
		// SuggestedMaxHealth（石 8+木板 4+废铁 2、耐久 220）。
		// 料斗 12 小麦排队、2 麦磨 240 秒出面粉 1、面粉仓
		// 8、自带棚顶普通雨不停、酸雨暂停由 GameMode 低频
		// 只注入酸雨；ghost 按磨体共享布局表拼实形；料斗/
		// 磨盘/面粉仓存档 v45 按 MillId 落盘；任一非空拒拆
		// （见 CanDemolishPiece）。——
		Add(TEXT("Mill"), TEXT("石磨磨坊"), ELDBuildSnapType::Prop,
			ALDMill::BuildCosts(),
			ALDMill::SuggestedMaxHealth);
		if (FLDBuildPieceDef* MillDef = M.Find(FName(TEXT("Mill"))))
		{
			MillDef->PieceClass = TSoftClassPtr<ALDBuildPiece>(
				FSoftObjectPath(TEXT("/Script/LastDawn.LDMill")));
		}
		// —— 榨油坊（种子冷榨食用油，v45，Docs/OilPress.md）：
		// 同玻璃工坊口径，PieceClass 显式指 C++ 本类
		// ALDOilPress；造价/耐久引用本类静态表（木板 8+废铁
		// 3+石 2、耐久 200）。单槽作物种子 3 冷榨 300 秒出
		// 食用油 1、成品仓 10、普通雨不减速/酸雨暂停由本类
		// 自查主角酸雨组件（不注入）；压榨中油脂气味吸引
		// 0.06 走光源吸引组件扫描列取 max；ghost 按坊体共
		// 享布局表拼实形；批状态/成品存档 v45 按 OilPressId
		// 落盘；压榨中或成品仓非空拒拆（见 CanDemolishPiece）。
		Add(TEXT("OilPress"), TEXT("榨油坊"), ELDBuildSnapType::Prop,
			ALDOilPress::BuildCosts(),
			ALDOilPress::SuggestedMaxHealth);
		if (FLDBuildPieceDef* OilPressDef = M.Find(FName(TEXT("OilPress"))))
		{
			OilPressDef->PieceClass = TSoftClassPtr<ALDBuildPiece>(
				FSoftObjectPath(TEXT("/Script/LastDawn.LDOilPress")));
		}
		// —— 陶器坊（黏土烧陶罐，Docs/Pottery.md）：同玻璃
		// 工坊烧制口径，PieceClass 显式指 C++ 本类
		// ALDPottery；造价/耐久引用本类静态表（石头 8+木板
		// 4、耐久 280）。单窑黏土 4+木炭 1 烧 480 秒出陶罐
		// 2、成品仓 12、普通雨半速/酸雨暂停由本类自查天气
		// 系统+主角酸雨组件（不注入）；ghost 按坊体共享布局
		// 表拼实形；批状态/成品存档字段 Potteries 按
		// PotteryId 落盘（版本号待集成线统一升，恢复守卫
		// >=46）；烧制中或成品仓非空拒拆（见
		// CanDemolishPiece）。——
		Add(TEXT("Pottery"), TEXT("陶器坊"), ELDBuildSnapType::Prop,
			ALDPottery::BuildCosts(),
			ALDPottery::SuggestedMaxHealth);
		if (FLDBuildPieceDef* PotteryDef = M.Find(FName(TEXT("Pottery"))))
		{
			PotteryDef->PieceClass = TSoftClassPtr<ALDBuildPiece>(
				FSoftObjectPath(TEXT("/Script/LastDawn.LDPottery")));
		}
		// —— 陶罐容器（腌制/储水，Docs/Pottery.md）：造价
		// 陶罐2+木板2、耐久120 引用本类静态表；单批4份
		// 360秒腌制/储水8份三态互斥；ghost 按罐体共享布局
		// 表拼实形；状态存档 ClayPots 按 ClayPotId 落盘
		// （v47，恢复守卫 >=47）；非空拒拆。——
		Add(TEXT("ClayPot"), TEXT("陶罐"), ELDBuildSnapType::Prop,
			ALDClayPot::BuildCosts(),
			ALDClayPot::SuggestedMaxHealth);
		if (FLDBuildPieceDef* ClayPotDef = M.Find(FName(TEXT("ClayPot"))))
		{
			ClayPotDef->PieceClass = TSoftClassPtr<ALDBuildPiece>(
				FSoftObjectPath(TEXT("/Script/LastDawn.LDClayPot")));
		}
		// —— 蚕架（养蚕缫丝，Docs/SilkwormRack.md）：造价
		// 木板6+纤维6+木材4、耐久160 引用本类静态表；4层
		// 并行900秒结茧产蚕丝2/层、仓8；ghost 按12件共享
		// 布局表拼实形；状态存档 SilkwormRacks 按 RackId
		// 落盘（v48，恢复守卫 >=48）；有蚕层/蚕丝拒拆。——
		Add(TEXT("SilkwormRack"), TEXT("蚕架"), ELDBuildSnapType::Prop,
			ALDSilkwormRack::BuildCosts(),
			ALDSilkwormRack::SuggestedMaxHealth);
		if (FLDBuildPieceDef* SilkwormRackDef = M.Find(FName(TEXT("SilkwormRack"))))
		{
			SilkwormRackDef->PieceClass = TSoftClassPtr<ALDBuildPiece>(
				FSoftObjectPath(TEXT("/Script/LastDawn.LDSilkwormRack")));
		}
		// —— 染坊（草木染迷彩，Docs/DyeVat.md）：造价木板6+
		// 石头6+纤维4、耐久200 引用本类静态表；布料批/丝绸批
		// 单缸排队冷浸、成品仓12；ghost 按共享布局表拼实形；
		// 状态存档 DyeVats 按 DyeVatId 落盘（v49，恢复守卫
		// >=49）；在染/排队/成品非空拒拆。——
		Add(TEXT("DyeVat"), TEXT("染坊"), ELDBuildSnapType::Prop,
			ALDDyeVat::BuildCosts(),
			ALDDyeVat::SuggestedMaxHealth);
		if (FLDBuildPieceDef* DyeVatDef = M.Find(FName(TEXT("DyeVat"))))
		{
			DyeVatDef->PieceClass = TSoftClassPtr<ALDBuildPiece>(
				FSoftObjectPath(TEXT("/Script/LastDawn.LDDyeVat")));
		}
		// —— 信号塔（预报精确档+求救奖励加成，v50，
		// Docs/RadioTower.md）：造价木板10+废铁10+电子元件2、
		// 耐久260 引用本类静态表；完好开机通电耗电30W/优先级
		// 50 并入发电机同一本账，破损/关机注销恒等；ghost 按
		// 塔体共享布局表拼实形；营地至多一座守卫在 CanPlace/
		// 建造面板查 CanBuildRadioTower；开关存档 RadioTowers
		// 按 TowerId 落盘（v50，恢复守卫 >=50）；无内容物恒
		// 可拆（见 CanDemolishPiece）。关卡不预置，玩家自建。——
		Add(TEXT("RadioTower"), TEXT("信号塔"), ELDBuildSnapType::Prop,
			ALDRadioTower::BuildCosts(),
			ALDRadioTower::BuildMaxHealth);
		if (FLDBuildPieceDef* DyeVatDef = M.Find(FName(TEXT("DyeVat"))))
		{
			DyeVatDef->PieceClass = TSoftClassPtr<ALDBuildPiece>(
				FSoftObjectPath(TEXT("/Script/LastDawn.LDDyeVat")));
		}
		// —— 蒸馏器（发酵酿精馏烈酒，Docs/Still.md）：造价
		// 木板6+废铁6+陶罐1、耐久220 引用本类静态表；单器
		// 排队4批420秒/批、成品仓8；ghost 按共享布局表拼
		// 实形；状态存档 Stills 按 StillId 落盘（v51，恢复
		// 守卫 >=51）；在蒸/排队/成品非空拒拆。——
		Add(TEXT("Still"), TEXT("蒸馏器"), ELDBuildSnapType::Prop,
			ALDStill::BuildCosts(),
			ALDStill::SuggestedMaxHealth);
		if (FLDBuildPieceDef* StillDef = M.Find(FName(TEXT("Still"))))
		{
			StillDef->PieceClass = TSoftClassPtr<ALDBuildPiece>(
				FSoftObjectPath(TEXT("/Script/LastDawn.LDStill")));
		}
		return M;
	}();
	return Defs;
}

const FLDBuildPieceDef* ULDBuildingComponent::FindDef(FName PieceId) const
{
	if (PieceTable)
	{
		if (const FLDBuildPieceDef* Row = PieceTable->FindRow<FLDBuildPieceDef>(PieceId, TEXT("FindDef"), false))
		{
			return Row;
		}
	}
	return DefaultDefs().Find(PieceId);
}

TArray<FName> ULDBuildingComponent::GetAllPieceIds() const
{
	TArray<FName> Ids;
	if (PieceTable) Ids = PieceTable->GetRowNames();
	if (Ids.IsEmpty()) DefaultDefs().GetKeys(Ids);
	return Ids;
}

ULDInventoryComponent* ULDBuildingComponent::GetInventory() const
{
	return GetOwner() ? GetOwner()->FindComponentByClass<ULDInventoryComponent>() : nullptr;
}

ULDSkillComponent* ULDBuildingComponent::GetSkills() const
{
	return GetOwner() ? GetOwner()->FindComponentByClass<ULDSkillComponent>() : nullptr;
}

TArray<FLDItemAmount> ULDBuildingComponent::ApplyBuildDiscount(
	const TArray<FLDItemAmount>& Raw) const
{
	const ULDSkillComponent* Skills = GetSkills();
	const float CostMultiplier = Skills ? Skills->GetBuildCostMultiplier() : 1.f;
	if (CostMultiplier >= 1.f) return Raw; // 1级/无组件恒等
	TArray<FLDItemAmount> Effective;
	Effective.Reserve(Raw.Num());
	for (const FLDItemAmount& C : Raw)
	{
		// 向上取整、下限 1（原造价 >0 时）：折扣不把任一项打成
		// 免费；原造价 0 的异常行保持 0，不凭空加价。
		Effective.Add(FLDItemAmount(C.ItemId, C.Count > 0
			? FMath::Max(1, FMath::CeilToInt(C.Count * CostMultiplier))
			: C.Count));
	}
	return Effective;
}

TArray<FLDItemAmount> ULDBuildingComponent::GetEffectiveCosts(
	const FLDBuildPieceDef& Def) const
{
	return ApplyBuildDiscount(Def.Costs);
}

float ULDBuildingComponent::GetDurabilityCeiling(
	const FLDBuildPieceDef& Def) const
{
	return GetDurabilityCeiling(Def, ELDBuildUpgradeTier::Wood);
}

float ULDBuildingComponent::GetDurabilityCeiling(
	const FLDBuildPieceDef& Def, ELDBuildUpgradeTier Tier) const
{
	if (Def.MaxHealth <= 0.f) return Def.MaxHealth; // 异常定义不放大
	const ULDSkillComponent* Skills = GetSkills();
	return Def.MaxHealth * UpgradeTierHealthMultiplier(Tier)
		* (Skills ? Skills->GetBuildDurabilityMultiplier() : 1.f);
}

// ---- 建筑升级阶梯（Docs/BuildingUpgrade.md）----

float ULDBuildingComponent::UpgradeTierHealthMultiplier(ELDBuildUpgradeTier Tier)
{
	switch (Tier)
	{
	case ELDBuildUpgradeTier::Stone: return 2.2f;
	case ELDBuildUpgradeTier::Reinforced: return 4.f;
	default: return 1.f;
	}
}

FString ULDBuildingComponent::UpgradeTierDisplayName(ELDBuildUpgradeTier Tier)
{
	switch (Tier)
	{
	case ELDBuildUpgradeTier::Stone: return TEXT("石质");
	case ELDBuildUpgradeTier::Reinforced: return TEXT("加固");
	default: return TEXT("木质");
	}
}

TArray<FLDItemAmount> ULDBuildingComponent::RawUpgradeCosts(
	ELDBuildSnapType Type, ELDBuildUpgradeTier FromTier)
{
	// 骨架值待真机手玩调：石质主耗 Stone（地基另耗 Wood 做
	// 模板、屋顶另耗 Fiber 绑扎），加固主耗 Scrap + Stone
	// 填缝。ItemId 均为现有物品表真实 Id（Stone/Scrap/Wood/
	// Fiber，见 LDItemTypes 内置默认表），不新造物品。
	if (FromTier == ELDBuildUpgradeTier::Wood)
	{
		switch (Type)
		{
		case ELDBuildSnapType::Foundation:
			return { FLDItemAmount(TEXT("Stone"), 16),
				FLDItemAmount(TEXT("Wood"), 4) };
		case ELDBuildSnapType::Wall:
			return { FLDItemAmount(TEXT("Stone"), 10) };
		case ELDBuildSnapType::Floor:
			return { FLDItemAmount(TEXT("Stone"), 12) };
		case ELDBuildSnapType::Roof:
			return { FLDItemAmount(TEXT("Stone"), 8),
				FLDItemAmount(TEXT("Fiber"), 2) };
		default: return {};
		}
	}
	if (FromTier == ELDBuildUpgradeTier::Stone)
	{
		switch (Type)
		{
		case ELDBuildSnapType::Foundation:
			return { FLDItemAmount(TEXT("Scrap"), 10),
				FLDItemAmount(TEXT("Stone"), 8) };
		case ELDBuildSnapType::Wall:
			return { FLDItemAmount(TEXT("Scrap"), 6),
				FLDItemAmount(TEXT("Stone"), 5) };
		case ELDBuildSnapType::Floor:
			return { FLDItemAmount(TEXT("Scrap"), 8),
				FLDItemAmount(TEXT("Stone"), 6) };
		case ELDBuildSnapType::Roof:
			return { FLDItemAmount(TEXT("Scrap"), 5),
				FLDItemAmount(TEXT("Stone"), 4) };
		default: return {};
		}
	}
	return {};
}

TArray<FLDItemAmount> ULDBuildingComponent::GetInvestedCosts(
	const FLDBuildPieceDef& Def, ELDBuildUpgradeTier Tier) const
{
	TArray<FLDItemAmount> Raw = Def.Costs;
	if (Tier >= ELDBuildUpgradeTier::Stone)
	{
		Raw.Append(RawUpgradeCosts(Def.SnapType, ELDBuildUpgradeTier::Wood));
	}
	if (Tier >= ELDBuildUpgradeTier::Reinforced)
	{
		Raw.Append(RawUpgradeCosts(Def.SnapType, ELDBuildUpgradeTier::Stone));
	}
	// 与建造造价同口径折扣：熟练度只涨不跌，拆除返还永不超过
	// 实付（防折扣升、原价拆刷 Stone/Scrap）。
	return LDMergeItemAmounts(ApplyBuildDiscount(Raw));
}

float ULDBuildingComponent::GetPieceMaxHealth(FGuid Id) const
{
	const FLDPlacedBuildRecord* Record = Pieces.FindByPredicate(
		[&Id](const FLDPlacedBuildRecord& P) { return P.Id == Id; });
	if (!Record) return 0.f;
	const FLDBuildPieceDef* Def = FindDef(Record->PieceId);
	if (!Def || Def->MaxHealth <= 0.f) return 0.f;
	return Def->MaxHealth * UpgradeTierHealthMultiplier(Record->UpgradeTier);
}

bool ULDBuildingComponent::CanUpgradePiece(FGuid Id, FString& OutReason) const
{
	const FLDPlacedBuildRecord* Record = Pieces.FindByPredicate(
		[&Id](const FLDPlacedBuildRecord& P) { return P.Id == Id; });
	if (!Record)
	{
		OutReason = TEXT("构件不存在");
		return false;
	}
	const FLDBuildPieceDef* Def = FindDef(Record->PieceId);
	if (!Def)
	{
		OutReason = TEXT("构件定义丢失，无法升级");
		return false;
	}
	if (Def->SnapType == ELDBuildSnapType::Prop)
	{
		OutReason = TEXT("设施不可升级（只有地基/墙/地板/屋顶可升级）");
		return false;
	}
	if (Record->UpgradeTier >= ELDBuildUpgradeTier::Reinforced)
	{
		OutReason = TEXT("已加固到顶");
		return false;
	}
	OutReason.Reset();
	return true;
}

bool ULDBuildingComponent::GetUpgradeCost(FGuid Id,
	TArray<FLDItemAmount>& OutCosts) const
{
	OutCosts.Reset();
	FString Reason;
	if (!CanUpgradePiece(Id, Reason)) return false;
	const FLDPlacedBuildRecord* Record = Pieces.FindByPredicate(
		[&Id](const FLDPlacedBuildRecord& P) { return P.Id == Id; });
	const FLDBuildPieceDef* Def = FindDef(Record->PieceId);
	OutCosts = ApplyBuildDiscount(
		RawUpgradeCosts(Def->SnapType, Record->UpgradeTier));
	return !OutCosts.IsEmpty();
}

bool ULDBuildingComponent::UpgradePiece(FGuid Id)
{
	FLDPlacedBuildRecord* Record = FindRecord(Id);
	if (!Record) return false;
	FString Reason;
	if (!CanUpgradePiece(Id, Reason)) return false;
	const FLDBuildPieceDef* Def = FindDef(Record->PieceId);
	TArray<FLDItemAmount> Costs;
	if (!GetUpgradeCost(Id, Costs)) return false;
	ULDInventoryComponent* Inv = GetInventory();
	// 原子扣料：ConsumeItems 先 HasItems 全量预检，材料不足
	// 一项都不扣（不吞、不半升）；无背包同样不升。
	if (!Inv || !Inv->ConsumeItems(Costs)) return false;

	// 保留耐久比例：以旧档上限（不含熟练度放置增益）算比例并
	// 钳到 [0,1]，新耐久 = 比例 x 新档上限。半血升石质仍是
	// 半血（绝对值随上限涨），不白嫖满血也不清零；放置增益
	// 使耐久超旧上限时比例按 1 算，增益并入新档不叠乘。
	const float OldMax = Def->MaxHealth
		* UpgradeTierHealthMultiplier(Record->UpgradeTier);
	const float HealthFrac = OldMax > 0.f
		? FMath::Clamp(GetEffectiveHealth(*Record) / OldMax, 0.f, 1.f) : 1.f;
	Record->UpgradeTier = Record->UpgradeTier == ELDBuildUpgradeTier::Wood
		? ELDBuildUpgradeTier::Stone : ELDBuildUpgradeTier::Reinforced;
	const float NewMax = Def->MaxHealth
		* UpgradeTierHealthMultiplier(Record->UpgradeTier);
	SetPieceHealth(*Record, HealthFrac * NewMax);
	// Actor 上限与外观同步（SetPieceHealth 已刷受损色调，
	// 这里补上限与档位色；无 Actor 时读档重建按记录补）
	if (const TWeakObjectPtr<ALDBuildPiece>* Actor = SpawnedActors.Find(Id))
	{
		if (Actor->IsValid())
		{
			(*Actor)->MaxHealth = NewMax;
		}
	}
	RefreshTierVisual(*Record);
	OnPieceUpgraded.Broadcast(Id, Record->UpgradeTier);
	OnBuildChanged.Broadcast(Id, true);
	ULDSaveSubsystem::MarkDirty(GetWorld());
	UE_LOG(LogTemp, Log,
		TEXT("[LastDawn][Build] 构件 %s 升级为%s（耐久上限 %.0f，保留比例 %.0f%%）"),
		*Record->PieceId.ToString(),
		*UpgradeTierDisplayName(Record->UpgradeTier), NewMax,
		HealthFrac * 100.f);
	return true;
}

void ULDBuildingComponent::RefreshTierVisual(const FLDPlacedBuildRecord& Record)
{
	if (Record.UpgradeTier <= ELDBuildUpgradeTier::Wood)
	{
		return; // 木质原外观不动（生成时不换材质，零开销）
	}
	const TWeakObjectPtr<ALDBuildPiece>* Actor = SpawnedActors.Find(Record.Id);
	if (!Actor || !Actor->IsValid())
	{
		return;
	}
	const float MaxHealth = GetPieceMaxHealth(Record.Id);
	const float HealthFrac = MaxHealth > 0.f
		? FMath::Clamp(GetEffectiveHealth(Record) / MaxHealth, 0.f, 1.f) : 1.f;
	(*Actor)->ApplyUpgradeTierVisual(
		static_cast<int32>(Record.UpgradeTier), HealthFrac);
}

float ULDBuildingComponent::GetEffectiveHealth(
	const FLDPlacedBuildRecord& Record) const
{
	if (const TWeakObjectPtr<ALDBuildPiece>* Actor = SpawnedActors.Find(Record.Id))
	{
		if (Actor->IsValid()) return (*Actor)->Health;
	}
	return Record.Health;
}

void ULDBuildingComponent::SetPieceHealth(
	FLDPlacedBuildRecord& Record, float NewHealth)
{
	const FLDBuildPieceDef* Def = FindDef(Record.PieceId);
	ALDBuildPiece* LiveActor = nullptr;
	if (TWeakObjectPtr<ALDBuildPiece>* Actor = SpawnedActors.Find(Record.Id))
	{
		if (Actor->IsValid()) LiveActor = Actor->Get();
	}
	// 上限含建造熟练度增益：新建构件耐久可超 Def.MaxHealth，
	// 首次受损同步不能把增益部分钳掉。熟练度只涨不跌、当前
	// 上限 >= 放置时上限，故钳制永不削已建构件；上限变高也
	// 不抬 NewHealth 本身（不回溯治疗）。防御三件套+探照灯+太阳能板再与 Actor
	// 已抬升的 MaxHealth 取大：熟练度口径变化也不削存量增益，
	// 且把上限绝对值传给 SyncDurability 抬升 Actor 上限，
	// 修理/存档上限与记录口径一致（只升不降、不叠乘）。
	float Ceiling = Def && Def->MaxHealth > 0.f
		? GetDurabilityCeiling(*Def, Record.UpgradeTier) : 0.f;
	if (LiveActor
		&& (Cast<ALDSpikeTrap>(LiveActor) || Cast<ALDElectricFence>(LiveActor)
			|| Cast<ALDAutoTurret>(LiveActor) || Cast<ALDSearchlight>(LiveActor)
			|| Cast<ALDSolarPanel>(LiveActor) || Cast<ALDBatteryBank>(LiveActor)
			|| Cast<ALDIrrigation>(LiveActor) || Cast<ALDRadioTower>(LiveActor)
			|| Cast<ALDSnareTrap>(LiveActor)
			|| Cast<ALDWindTurbine>(LiveActor)
			|| Cast<ALDWatchtowerBuildPiece>(LiveActor)
			|| Cast<ALDScarecrow>(LiveActor)))
	{
		Ceiling = FMath::Max(Ceiling, LiveActor->MaxHealth);
	}
	const float Clamped = Def && Def->MaxHealth > 0.f
		? FMath::Clamp(NewHealth, 0.f, Ceiling)
		: FMath::Max(NewHealth, 0.f);
	Record.Health = Clamped;
	if (LiveActor)
	{
		if (ALDSpikeTrap* Trap = Cast<ALDSpikeTrap>(LiveActor))
		{
			Trap->SyncDurability(Clamped, Ceiling); // 同步耐久+升/收尖刺
		}
		else if (ALDElectricFence* Fence = Cast<ALDElectricFence>(LiveActor))
		{
			Fence->SyncDurability(Clamped, Ceiling); // 同步耐久+电力注册/注销
		}
		else if (ALDAutoTurret* Turret = Cast<ALDAutoTurret>(LiveActor))
		{
			Turret->SyncDurability(Clamped, Ceiling); // 同步耐久+电力/索敌启停
		}
		else if (ALDSearchlight* Searchlight = Cast<ALDSearchlight>(LiveActor))
		{
			Searchlight->SyncDurability(Clamped, Ceiling); // 同步耐久+电力注册/注销+刷灯
		}
		else if (ALDSolarPanel* SolarPanel = Cast<ALDSolarPanel>(LiveActor))
		{
			SolarPanel->SyncDurability(Clamped, Ceiling); // 同步耐久+出力推电力账
		}
		else if (ALDBatteryBank* BatteryBank = Cast<ALDBatteryBank>(LiveActor))
		{
			BatteryBank->SyncDurability(Clamped, Ceiling); // 同步耐久+充放率推电力账结算
		}
		else if (ALDIrrigation* Irrigation = Cast<ALDIrrigation>(LiveActor))
		{
			Irrigation->SyncDurability(Clamped, Ceiling); // 同步耐久+破损停灌/修回复灌复查
		}
		else if (ALDRadioTower* RadioTower = Cast<ALDRadioTower>(LiveActor))
		{
			RadioTower->SyncDurability(Clamped, Ceiling); // 同步耐久+破损注销电力/修回注册并翻转广播
		}
		else if (ALDSnareTrap* SnareTrap = Cast<ALDSnareTrap>(LiveActor))
		{
			SnareTrap->SyncDurability(Clamped, Ceiling); // 同步耐久（修理回耐久后可重新放饵，不自动武装）
		}
		else if (ALDWatchtowerBuildPiece* TowerPiece = Cast<ALDWatchtowerBuildPiece>(LiveActor))
		{
			TowerPiece->SyncDurability(Clamped, Ceiling); // 同步耐久并转发塔本体（归零解警报/修回恢复扫描）
		}
		else if (ALDWindTurbine* WindTurbine = Cast<ALDWindTurbine>(LiveActor))
		{
			WindTurbine->SyncDurability(Clamped, Ceiling); // 同步耐久+出力推电力账（破损停发/修回恢复）
		}
		else if (ALDKiln* Kiln = Cast<ALDKiln>(LiveActor))
		{
			LiveActor->Health = Clamped;
			Kiln->RefreshPauseState(); // 受损破损暂停闷烧/修回即时恢复判定
		}
		else if (ALDSmokehouse* Smokehouse = Cast<ALDSmokehouse>(LiveActor))
		{
			LiveActor->Health = Clamped;
			Smokehouse->RefreshPauseState(); // 受损破损停工停烧/修回即时恢复判定
		}
		else if (ALDLoom* Loom = Cast<ALDLoom>(LiveActor))
		{
			LiveActor->Health = Clamped;
			Loom->RefreshPauseState(); // 受损破损暂停织造/修回即时恢复判定
		}
		else if (ALDFishTrap* FishTrap = Cast<ALDFishTrap>(LiveActor))
		{
			LiveActor->Health = Clamped;
			FishTrap->RefreshPauseState(); // 受损破损暂停判定/修回即时恢复
		}
		else if (ALDSaltPan* SaltPan = Cast<ALDSaltPan>(LiveActor))
		{
			LiveActor->Health = Clamped;
			SaltPan->RefreshPauseState(); // 受损破损暂停晒制/修回即时恢复
		}
		else if (ALDWaterTank* WaterTank = Cast<ALDWaterTank>(LiveActor))
		{
			LiveActor->Health = Clamped;
			WaterTank->RefreshLeakState(); // 修回破损线以上即时停漏/受损起漏
		}
		else if (ALDCheesePress* CheesePress = Cast<ALDCheesePress>(LiveActor))
		{
			LiveActor->Health = Clamped;
			CheesePress->RefreshPauseState(); // 受损破损暂停压制/修回即时恢复
		}
		else if (ALDGlassworks* Glassworks = Cast<ALDGlassworks>(LiveActor))
		{
			LiveActor->Health = Clamped;
			Glassworks->RefreshPauseState(); // 受损破损暂停烧制/修回即时恢复
		}
		else if (ALDScarecrow* Scarecrow = Cast<ALDScarecrow>(LiveActor))
		{
			Scarecrow->SyncDurability(Clamped, Ceiling); // 同步耐久+破损翻转即时失效/恢复引怪
		}
		else if (ALDMill* Mill = Cast<ALDMill>(LiveActor))
		{
			LiveActor->Health = Clamped;
			Mill->RefreshPauseState(); // 受损破损暂停研磨/修回即时恢复
		}
		else if (ALDOilPress* OilPress = Cast<ALDOilPress>(LiveActor))
		{
			LiveActor->Health = Clamped;
			OilPress->RefreshPauseState(); // 受损破损暂停压榨/修回即时恢复
		}
		else if (ALDPottery* Pottery = Cast<ALDPottery>(LiveActor))
		{
			LiveActor->Health = Clamped;
			Pottery->RefreshPauseState(); // 受损破损暂停烧制/修回即时恢复
		}
		else if (ALDClayPot* ClayPot = Cast<ALDClayPot>(LiveActor))
		{
			LiveActor->Health = Clamped;
			ClayPot->RefreshPauseState(); // 破损暂停腌制/修回即时恢复
		}
		else if (ALDDyeVat* DyeVat = Cast<ALDDyeVat>(LiveActor))
		{
			LiveActor->Health = Clamped;
			DyeVat->RefreshPauseState(); // 破损暂停染色/修回即时恢复
		}
		else if (ALDStill* Still = Cast<ALDStill>(LiveActor))
		{
			LiveActor->Health = Clamped;
			Still->RefreshPauseState(); // 破损暂停蒸馏/修回即时恢复
		}
		else
		{
			LiveActor->Health = Clamped;
		}
	}
	// 升级件受损/修理跨半血时刷受损色调（事件驱动：只在本
	// 写口被调用时刷，不 Tick；木质件 RefreshTierVisual 内
	// 直接跳过零开销）
	RefreshTierVisual(Record);
}

void ULDBuildingComponent::ComputeRepairCostsFromBasis(float MaxHealth,
	float CurrentHealth, const TArray<FLDItemAmount>& BasisCosts,
	TArray<FLDItemAmount>& OutCosts)
{
	OutCosts.Reset();
	if (MaxHealth <= 0.f || CurrentHealth >= MaxHealth) return;
	const float MissingFrac = FMath::Clamp(
		1.f - CurrentHealth / MaxHealth, 0.f, 1.f);
	for (const FLDItemAmount& C : BasisCosts)
	{
		const int32 Need = FMath::CeilToInt(C.Count * MissingFrac * 0.5f);
		if (Need > 0) OutCosts.Add(FLDItemAmount(C.ItemId, Need));
	}
	OutCosts = LDMergeItemAmounts(OutCosts);
}

void ULDBuildingComponent::ComputeRepairCosts(const FLDBuildPieceDef& Def,
	float CurrentHealth, TArray<FLDItemAmount>& OutCosts)
{
	ComputeRepairCostsFromBasis(Def.MaxHealth, CurrentHealth,
		Def.Costs, OutCosts);
}

bool ULDBuildingComponent::FindIdForActor(
	const ALDBuildPiece* Actor, FGuid& OutId) const
{
	if (!Actor) return false;
	for (const auto& Pair : SpawnedActors)
	{
		if (Pair.Value.Get() == Actor)
		{
			OutId = Pair.Key;
			return true;
		}
	}
	return false;
}

bool ULDBuildingComponent::MirrorActorHealth(const ALDBuildPiece* Actor)
{
	FGuid Id;
	if (!FindIdForActor(Actor, Id)) return false;
	FLDPlacedBuildRecord* Record = FindRecord(Id);
	if (!Record) return false;
	Record->Health = Actor->Health;
	return true;
}

void ULDBuildingComponent::BindSpikeTrap(ALDSpikeTrap* Trap)
{
	if (!Trap) return;
	Trap->OnDurabilityChanged.AddUniqueDynamic(this,
		&ULDBuildingComponent::HandleTrapDurabilityChanged);
	Trap->OnRepairRequested.AddUniqueDynamic(this,
		&ULDBuildingComponent::HandleTrapRepairRequested);
}

void ULDBuildingComponent::HandleTrapDurabilityChanged(
	ALDSpikeTrap* Trap, float NewDurability, float /*Delta*/)
{
	// 陷阱自损只改了 Actor（权威源），把新值镜像回记录；
	// 预置座无记录，MirrorActorHealth 返回 false 直接忽略。
	// 不标脏：逐跳损耗不写盘口径不变（失效/修理时陷阱自标脏）。
	if (Trap)
	{
		FGuid Id;
		if (FindIdForActor(Trap, Id))
		{
			if (FLDPlacedBuildRecord* Record = FindRecord(Id))
			{
				Record->Health = NewDurability;
			}
		}
	}
}

void ULDBuildingComponent::HandleTrapRepairRequested(
	ALDSpikeTrap* Trap, AActor* /*Interactor*/)
{
	if (!Trap) return;
	FGuid Id;
	bool bRepaired = false;
	if (FindIdForActor(Trap, Id))
	{
		bRepaired = RepairPiece(Id); // 自建座：造价/扣料/回满同面板路
	}
	else
	{
		// 关卡预置座无建造记录：按 SpikeTrap 构件定义同一造价
		// 公式（缺口比例 x 0.5、向上取整）扣背包材料，回满耐久。
		const FLDBuildPieceDef* Def = FindDef(FName(TEXT("SpikeTrap")));
		ULDInventoryComponent* Inv = GetInventory();
		if (Def && Inv && Trap->Health < Trap->MaxHealth)
		{
			TArray<FLDItemAmount> Costs;
			// 造价缺口按抬升后上限算（预置座上限被增益/读档
			// 抬高时，基础上限以上的缺口也要有造价可修）
			FLDBuildPieceDef CeilingDef = *Def;
			CeilingDef.MaxHealth = FMath::Max(Def->MaxHealth, Trap->MaxHealth);
			ComputeRepairCosts(CeilingDef, Trap->Health, Costs);
			// 造价表为空（配表问题）时不免费修理，按失败处理
			if (!Costs.IsEmpty() && Inv->ConsumeItems(Costs))
			{
				Trap->RepairTrap(Trap->MaxHealth - Trap->Health);
				bRepaired = Trap->Health >= Trap->MaxHealth;
			}
		}
	}
	if (ULDAudioManager* Audio = ULDAudioManager::Get(this))
	{
		if (bRepaired) Audio->PlayUIConfirm();
		else Audio->PlayUIError(); // 材料不足等：明确失败，不假成功
	}
}


void ULDBuildingComponent::BindSnareTrap(ALDSnareTrap* Trap)
{
	if (!Trap) return;
	Trap->OnDurabilityChanged.AddUniqueDynamic(this,
		&ULDBuildingComponent::HandleSnareDurabilityChanged);
	Trap->OnBaitRequested.AddUniqueDynamic(this,
		&ULDBuildingComponent::HandleSnareBaitRequested);
	Trap->OnRepairRequested.AddUniqueDynamic(this,
		&ULDBuildingComponent::HandleSnareRepairRequested);
	Trap->OnPreyHarvested.AddUniqueDynamic(this,
		&ULDBuildingComponent::HandleSnarePreyHarvested);
}

void ULDBuildingComponent::HandleSnareDurabilityChanged(
	ALDSnareTrap* Trap, float NewDurability, float /*Delta*/)
{
	// 同尖刺：Actor 为权威源，镜像回建造记录；预置座无记录
	// 忽略。不标脏口径同尖刺（触发损耗靠下次存档捕获）。
	if (Trap)
	{
		FGuid Id;
		if (FindIdForActor(Trap, Id))
		{
			if (FLDPlacedBuildRecord* Record = FindRecord(Id))
			{
				Record->Health = NewDurability;
			}
		}
	}
}

void ULDBuildingComponent::HandleSnareBaitRequested(
	ALDSnareTrap* Trap, AActor* /*Interactor*/)
{
	// 放饵扣费：先查 CanPlaceBait；有腐败/不新鲜单件肉类诱饵
	// 先扣它连档回调 TryPlaceBaitWithBand（捕获率加成），否则
	// 按 BaitOptions 顺序扣任一诱饵（Fiber x2 优先、Food x1
	// 次之）成功才回调 TryPlaceBait；扣费全失败什么都不调、
	// 状态不变，不白武装也不吞诱饵。回调失败退回已扣诱饵。
	bool bArmed = false;
	ULDInventoryComponent* Inv = GetInventory();
	if (Trap && Inv && Trap->CanPlaceBait())
	{
		// 腐败下游集成（Docs/FoodSpoilage.md 第 9 条）：背包里有
		// 腐败/不新鲜档的单件肉类诱饵时优先扣它（气味更重、
		// 捕获率加成），不先吃纤维、更不误吃鲜肉。逐格查档位
		// 精准扣选中格（TakeOneFromSlot），连档回调
		// TryPlaceBaitWithBand；回调失败退回该件（返还件新鲜度
		// 按入包对账近似，同腐败组件既有口径）。
		ULDFoodSpoilageComponent* Spoilage = GetOwner()
			? GetOwner()->FindComponentByClass<ULDFoodSpoilageComponent>()
			: nullptr;
		if (Spoilage)
		{
			const ELDFoodFreshnessBand PreferredBands[] = {
				ELDFoodFreshnessBand::Spoiled,
				ELDFoodFreshnessBand::Stale };
			const TArray<FLDItemStack> Slots = Inv->GetSlots();
			for (ELDFoodFreshnessBand Band : PreferredBands)
			{
				if (bArmed) break;
				for (const FLDItemAmount& Option : Trap->GetBaitOptions())
				{
					if (Option.Count != 1) continue;
					for (int32 i = 0; i < Slots.Num(); ++i)
					{
						if (Slots[i].IsEmpty()
							|| Slots[i].ItemId != Option.ItemId
							|| Spoilage->GetSlotBand(i) != Band)
						{
							continue;
						}
						FName TakenId;
						float TakenDurability = 0.f;
						if (!Inv->TakeOneFromSlot(i, TakenId, TakenDurability)
							|| TakenId != Option.ItemId)
						{
							continue;
						}
						if (Trap->TryPlaceBaitWithBand(Option.ItemId, Band))
						{
							bArmed = true;
						}
						else
						{
							Inv->GrantItems({ Option }); // 退回，不吞诱饵
						}
						break;
					}
					if (bArmed) break;
				}
			}
		}
		for (const FLDItemAmount& Option : Trap->GetBaitOptions())
		{
			if (bArmed) break; // 腐败诱饵已武装，不再扣第二份
			if (Option.Count <= 0) continue;
			if (!Inv->RemoveItem(Option.ItemId, Option.Count)) continue;
			if (Trap->TryPlaceBait(Option.ItemId))
			{
				bArmed = true;
			}
			else
			{
				Inv->GrantItems({ Option }); // 退回，不吞诱饵
			}
			break;
		}
	}
	if (ULDAudioManager* Audio = ULDAudioManager::Get(this))
	{
		if (bArmed) Audio->PlayUIConfirm();
		else Audio->PlayUIError(); // 无诱饵/不可武装：明确失败
	}
}

void ULDBuildingComponent::HandleSnareRepairRequested(
	ALDSnareTrap* Trap, AActor* /*Interactor*/)
{
	// 修理口径同尖刺：自建座走 RepairPiece（造价/扣料/回满
	// 同面板路，经 SetPieceHealth 同步陷阱耐久）；预置座按
	// SnareTrap 构件定义同一造价公式扣背包材料后 RepairTrap
	// 回满。材料不足/无背包不修理、不免费。
	if (!Trap) return;
	FGuid Id;
	bool bRepaired = false;
	if (FindIdForActor(Trap, Id))
	{
		bRepaired = RepairPiece(Id);
	}
	else
	{
		const FLDBuildPieceDef* Def = FindDef(FName(TEXT("SnareTrap")));
		ULDInventoryComponent* Inv = GetInventory();
		if (Def && Inv && Trap->Health < Trap->MaxHealth)
		{
			TArray<FLDItemAmount> Costs;
			FLDBuildPieceDef CeilingDef = *Def;
			CeilingDef.MaxHealth = FMath::Max(Def->MaxHealth, Trap->MaxHealth);
			ComputeRepairCosts(CeilingDef, Trap->Health, Costs);
			if (!Costs.IsEmpty() && Inv->ConsumeItems(Costs))
			{
				Trap->RepairTrap(Trap->MaxHealth - Trap->Health);
				bRepaired = Trap->Health >= Trap->MaxHealth;
			}
		}
	}
	if (ULDAudioManager* Audio = ULDAudioManager::Get(this))
	{
		if (bRepaired) Audio->PlayUIConfirm();
		else Audio->PlayUIError();
	}
}

void ULDBuildingComponent::HandleSnarePreyHarvested(
	ALDSnareTrap* /*Trap*/, AActor* /*Interactor*/,
	FLDSnareHarvestResult Result)
{
	// 收获入包：GrantItems 装不下的进 PendingOverflow 暂存
	// 随存档落盘、腾位自动补发，满包不吞产出（同畜牧围栏
	// 收获口径二）。无背包时产出已从陷阱清空属接线异常，
	// 打 Warning 不静默（正常路径背包恒在主角身上）。
	if (ULDInventoryComponent* Inv = GetInventory())
	{
		Inv->GrantItems(Result.Loot);
		if (ULDAudioManager* Audio = ULDAudioManager::Get(this))
		{
			Audio->PlayUIConfirm();
		}
	}
	else
	{
		UE_LOG(LogTemp, Warning,
			TEXT("[LastDawn][SnareTrap] 收获时找不到背包，产出无法入包"));
	}
}

void ULDBuildingComponent::BindElectricFence(ALDElectricFence* Fence)
{
	if (!Fence) return;
	Fence->OnDurabilityChanged.AddUniqueDynamic(this,
		&ULDBuildingComponent::HandleFenceDurabilityChanged);
	Fence->OnRepairRequested.AddUniqueDynamic(this,
		&ULDBuildingComponent::HandleFenceRepairRequested);
}

void ULDBuildingComponent::HandleFenceDurabilityChanged(
	ALDElectricFence* Fence, float NewDurability, float /*Delta*/)
{
	// 同尖刺：Actor 为权威源，镜像回建造记录；预置段无记录忽略。
	// 不标脏：逐跳损耗不写盘，靠下一次存档捕获当刻值（v17）。
	if (Fence)
	{
		FGuid Id;
		if (FindIdForActor(Fence, Id))
		{
			if (FLDPlacedBuildRecord* Record = FindRecord(Id))
			{
				Record->Health = NewDurability;
			}
		}
	}
}

void ULDBuildingComponent::HandleFenceRepairRequested(
	ALDElectricFence* Fence, AActor* /*Interactor*/)
{
	if (!Fence) return;
	FGuid Id;
	bool bRepaired = false;
	if (FindIdForActor(Fence, Id))
	{
		bRepaired = RepairPiece(Id); // 自建段：造价/扣料/回满同面板路（经 SetPieceHealth 同步围栏）
	}
	else
	{
		// 关卡预置段无建造记录：按 ElectricFence 定义同一造价公式扣料回满
		const FLDBuildPieceDef* Def = FindDef(FName(TEXT("ElectricFence")));
		ULDInventoryComponent* Inv = GetInventory();
		if (Def && Inv && Fence->Health < Fence->MaxHealth)
		{
			TArray<FLDItemAmount> Costs;
			// 造价缺口按抬升后上限算（同尖刺预置座口径）
			FLDBuildPieceDef CeilingDef = *Def;
			CeilingDef.MaxHealth = FMath::Max(Def->MaxHealth, Fence->MaxHealth);
			ComputeRepairCosts(CeilingDef, Fence->Health, Costs);
			if (!Costs.IsEmpty() && Inv->ConsumeItems(Costs))
			{
				Fence->RepairFence(Fence->MaxHealth - Fence->Health);
				bRepaired = Fence->Health >= Fence->MaxHealth;
			}
		}
	}
	if (ULDAudioManager* Audio = ULDAudioManager::Get(this))
	{
		if (bRepaired) Audio->PlayUIConfirm();
		else Audio->PlayUIError();
	}
}

void ULDBuildingComponent::BindAutoTurret(ALDAutoTurret* Turret)
{
	if (!Turret) return;
	Turret->OnDurabilityChanged.AddUniqueDynamic(this,
		&ULDBuildingComponent::HandleTurretDurabilityChanged);
	Turret->OnRepairRequested.AddUniqueDynamic(this,
		&ULDBuildingComponent::HandleTurretRepairRequested);
	Turret->OnReloadRequested.AddUniqueDynamic(this,
		&ULDBuildingComponent::HandleTurretReloadRequested);
}

void ULDBuildingComponent::HandleTurretDurabilityChanged(
	ALDAutoTurret* Turret, float NewDurability, float /*Delta*/)
{
	// 同电网围栏：Actor 为权威源，镜像回建造记录；预置塔无记录
	// 忽略。不标脏：逐箭损耗不写盘，靠下一次存档捕获当刻值。
	if (Turret)
	{
		FGuid Id;
		if (FindIdForActor(Turret, Id))
		{
			if (FLDPlacedBuildRecord* Record = FindRecord(Id))
			{
				Record->Health = NewDurability;
			}
		}
	}
}

void ULDBuildingComponent::HandleTurretRepairRequested(
	ALDAutoTurret* Turret, AActor* /*Interactor*/)
{
	if (!Turret) return;
	FGuid Id;
	bool bRepaired = false;
	if (FindIdForActor(Turret, Id))
	{
		bRepaired = RepairPiece(Id); // 自建塔：造价/扣料/回满同面板路（经 SetPieceHealth 同步弩塔）
	}
	else
	{
		// 关卡预置塔无建造记录：按 AutoTurret 定义同一造价公式扣料回满
		const FLDBuildPieceDef* Def = FindDef(FName(TEXT("AutoTurret")));
		ULDInventoryComponent* Inv = GetInventory();
		if (Def && Inv && Turret->Health < Turret->MaxHealth)
		{
			TArray<FLDItemAmount> Costs;
			// 造价缺口按抬升后上限算（同尖刺预置座口径）
			FLDBuildPieceDef CeilingDef = *Def;
			CeilingDef.MaxHealth = FMath::Max(Def->MaxHealth, Turret->MaxHealth);
			ComputeRepairCosts(CeilingDef, Turret->Health, Costs);
			if (!Costs.IsEmpty() && Inv->ConsumeItems(Costs))
			{
				Turret->RepairTurret(Turret->MaxHealth - Turret->Health);
				bRepaired = Turret->Health >= Turret->MaxHealth;
			}
		}
	}
	if (ULDAudioManager* Audio = ULDAudioManager::Get(this))
	{
		if (bRepaired) Audio->PlayUIConfirm();
		else Audio->PlayUIError();
	}
}

void ULDBuildingComponent::HandleTurretReloadRequested(
	ALDAutoTurret* Turret, AActor* /*Interactor*/)
{
	if (!Turret) return;
	// 装填：按弹仓空位与背包现有箭矢 Ammo_Arrow（与弓共用同一
	// 物品）取小扣物后入仓；无箭/满仓不装填、播错误音，不假成功。
	// 先查后扣：RemoveItem 原子校验，LoadAmmo 实际入仓数应与
	// 扣除数一致（空位已取小），不一致时差额退回背包不吞箭。
	bool bLoaded = false;
	ULDInventoryComponent* Inv = GetInventory();
	const int32 Space = Turret->GetAmmoSpace();
	if (Inv && Space > 0)
	{
		const int32 Take = FMath::Min(Space,
			Inv->CountItem(FName(TEXT("Ammo_Arrow"))));
		if (Take > 0 && Inv->RemoveItem(FName(TEXT("Ammo_Arrow")), Take))
		{
			const int32 Loaded = Turret->LoadAmmo(Take);
			if (Loaded < Take)
			{
				Inv->AddItem(FName(TEXT("Ammo_Arrow")), Take - Loaded);
			}
			bLoaded = Loaded > 0;
		}
	}
	if (ULDAudioManager* Audio = ULDAudioManager::Get(this))
	{
		if (bLoaded) Audio->PlayUIConfirm();
		else Audio->PlayUIError(); // 背包没箭等：明确失败，不假成功
	}
}

void ULDBuildingComponent::BindSearchlight(ALDSearchlight* Searchlight)
{
	if (!Searchlight) return;
	Searchlight->OnSearchlightBroken.AddUniqueDynamic(this,
		&ULDBuildingComponent::HandleSearchlightBroken);
	Searchlight->OnRepairRequested.AddUniqueDynamic(this,
		&ULDBuildingComponent::HandleSearchlightRepairRequested);
}

void ULDBuildingComponent::HandleSearchlightBroken(ALDSearchlight* Searchlight)
{
	// 损坏时把 Actor 耐久镜像回建造记录（预置灯无记录忽略）；
	// 探照灯无自损源，日常镜像靠 SetPieceHealth 同写，此处兜底
	// 外部路径把耐久打到 0 的情形。
	if (Searchlight)
	{
		MirrorActorHealth(Searchlight);
	}
}

void ULDBuildingComponent::HandleSearchlightRepairRequested(
	ALDSearchlight* Searchlight, AActor* /*Interactor*/)
{
	if (!Searchlight) return;
	FGuid Id;
	bool bRepaired = false;
	if (FindIdForActor(Searchlight, Id))
	{
		bRepaired = RepairPiece(Id); // 自建灯：造价/扣料/回满同面板路（经 SetPieceHealth 同步探照灯）
	}
	else
	{
		// 关卡预置灯无建造记录：按 Searchlight 定义同一造价公式扣料回满
		const FLDBuildPieceDef* Def = FindDef(FName(TEXT("Searchlight")));
		ULDInventoryComponent* Inv = GetInventory();
		if (Def && Inv && Searchlight->Health < Searchlight->MaxHealth)
		{
			TArray<FLDItemAmount> Costs;
			// 造价缺口按抬升后上限算（同尖刺预置座口径）
			FLDBuildPieceDef CeilingDef = *Def;
			CeilingDef.MaxHealth = FMath::Max(Def->MaxHealth, Searchlight->MaxHealth);
			ComputeRepairCosts(CeilingDef, Searchlight->Health, Costs);
			if (!Costs.IsEmpty() && Inv->ConsumeItems(Costs))
			{
				Searchlight->RepairSearchlight(
					Searchlight->MaxHealth - Searchlight->Health);
				bRepaired = Searchlight->Health >= Searchlight->MaxHealth;
			}
		}
	}
	if (ULDAudioManager* Audio = ULDAudioManager::Get(this))
	{
		if (bRepaired) Audio->PlayUIConfirm();
		else Audio->PlayUIError();
	}
}

void ULDBuildingComponent::BindGreenhouse(ALDGreenhouse* Greenhouse)
{
	if (!Greenhouse) return;
	Greenhouse->OnRepairRequested.AddUniqueDynamic(this,
		&ULDBuildingComponent::HandleGreenhouseRepairRequested);
}

void ULDBuildingComponent::HandleGreenhouseRepairRequested(
	ALDGreenhouse* Greenhouse, AActor* /*Interactor*/)
{
	if (!Greenhouse) return;
	FGuid Id;
	bool bRepaired = false;
	if (FindIdForActor(Greenhouse, Id))
	{
		bRepaired = RepairPiece(Id); // 自建座：造价/扣料/回满同面板路（经 SetPieceHealth 同步温室）
	}
	else
	{
		// 关卡预置座无建造记录：按 Greenhouse 构件定义同一造价
		// 公式扣背包材料，回满耐久（同探照灯预置座口径）
		const FLDBuildPieceDef* Def = FindDef(FName(TEXT("Greenhouse")));
		ULDInventoryComponent* Inv = GetInventory();
		if (Def && Inv && Greenhouse->Health < Greenhouse->MaxHealth)
		{
			TArray<FLDItemAmount> Costs;
			FLDBuildPieceDef CeilingDef = *Def;
			CeilingDef.MaxHealth = FMath::Max(Def->MaxHealth, Greenhouse->MaxHealth);
			ComputeRepairCosts(CeilingDef, Greenhouse->Health, Costs);
			// 造价表为空（配表问题）时不免费修理，按失败处理
			if (!Costs.IsEmpty() && Inv->ConsumeItems(Costs))
			{
				Greenhouse->RepairGreenhouse(
					Greenhouse->MaxHealth - Greenhouse->Health);
				bRepaired = Greenhouse->Health >= Greenhouse->MaxHealth;
			}
		}
	}
	if (bRepaired)
	{
		// 修回破损线以上立即恢复庇护登记（自建座 RepairPiece
		// 只同步耐久、不通知温室；预置座 RepairGreenhouse 已
		// 复查过，再调一次幂等）
		Greenhouse->RefreshShelterNow();
	}
	if (ULDAudioManager* Audio = ULDAudioManager::Get(this))
	{
		if (bRepaired) Audio->PlayUIConfirm();
		else Audio->PlayUIError(); // 材料不足等：明确失败，不假成功
	}
	// 结果 Toast（Normal 不弹窗）：温室 Interact 对修理请求
	// 反馈留空，这里是唯一结果提示；HUD 未就绪时落日志
	const FText Message = FText::FromString(bRepaired
		? TEXT("温室已修理，棚膜恢复保温防冻")
		: TEXT("材料不足，温室未修理（棚膜破损，保温失效）"));
	bool bToastShown = false;
	if (APlayerController* PC = GetWorld()
		? GetWorld()->GetFirstPlayerController() : nullptr)
	{
		if (ALDHUD* HUD = Cast<ALDHUD>(PC->GetHUD()))
		{
			if (HUD->TouchHUD)
			{
				HUD->TouchHUD->ShowToast(Message);
				bToastShown = true;
			}
		}
	}
	if (!bToastShown)
	{
		UE_LOG(LogTemp, Log, TEXT("[LastDawn][Greenhouse] %s"),
			*Message.ToString());
	}
}

void ULDBuildingComponent::BindWeatherStation(ALDWeatherStation* Station)
{
	if (!Station) return;
	Station->OnRepairRequested.AddUniqueDynamic(this,
		&ULDBuildingComponent::HandleWeatherStationRepairRequested);
	Station->OnOperationalChanged.AddUniqueDynamic(this,
		&ULDBuildingComponent::HandleWeatherStationOperationalChanged);
}

void ULDBuildingComponent::RefreshWeatherForecastTier()
{
	// 预报组件挂主角（建造组件同 Owner）；现查不缓存，
	// 主角重生/组件后挂自动跟上。档位现查全图气象站，
	// 注入同值无副作用（预报组件口径），各时点可重复调。
	AActor* Owner = GetOwner();
	ULDWeatherForecastComponent* Forecast = Owner
		? Owner->FindComponentByClass<ULDWeatherForecastComponent>() : nullptr;
	if (Forecast)
	{
		// 双完好判定归信号塔静态口（气象站+信号塔 Precise/
		// 只有气象站 Standard/其余 Rough，见 Docs/RadioTower.md）；
		// 判定前惰性复查信号塔并网，无 Tick 不轮询
		Forecast->SetForecastAccuracyTier(
			ALDRadioTower::ResolveCampAccuracyTier(this));
	}
}

void ULDBuildingComponent::HandleWeatherStationOperationalChanged(
	ALDWeatherStation* /*Station*/, bool /*bOperational*/,
	ELDForecastAccuracyTier /*AccuracyTier*/)
{
	// 开关/修理/破损翻转即时注入；不用委托带的单座档位，
	// 统一现查全图（至多一座守卫下等价，守卫被绕过时取
	// 任一完好座，不被单座翻转误降档）。改档静默重算
	// 区间、不补发 Toast（预报组件既有口径）。
	RefreshWeatherForecastTier();
}

void ULDBuildingComponent::HandleWeatherStationRepairRequested(
	ALDWeatherStation* Station, AActor* /*Interactor*/)
{
	if (!Station) return;
	FGuid Id;
	bool bRepaired = false;
	if (FindIdForActor(Station, Id))
	{
		bRepaired = RepairPiece(Id); // 自建座：造价/扣料/回满同面板路（内已复查+注入档位）
	}
	else
	{
		// 关卡预置座无建造记录：按 WeatherStation 构件定义
		// 同一造价公式扣背包材料，回满耐久（同温室预置座口径）
		const FLDBuildPieceDef* Def = FindDef(ALDWeatherStation::BuildPieceId);
		ULDInventoryComponent* Inv = GetInventory();
		if (Def && Inv && Station->Health < Station->MaxHealth)
		{
			TArray<FLDItemAmount> Costs;
			FLDBuildPieceDef CeilingDef = *Def;
			CeilingDef.MaxHealth = FMath::Max(Def->MaxHealth, Station->MaxHealth);
			ComputeRepairCosts(CeilingDef, Station->Health, Costs);
			// 造价表为空（配表问题）时不免费修理，按失败处理
			if (!Costs.IsEmpty() && Inv->ConsumeItems(Costs))
			{
				Station->RepairStation(
					Station->MaxHealth - Station->Health);
				bRepaired = Station->Health >= Station->MaxHealth;
			}
		}
	}
	if (bRepaired)
	{
		// 修回破损线以上立即恢复标准精度（自建座 RepairPiece
		// 已复查+注入、预置座 RepairStation 已复查，再调
		// 幂等兜底，确保状态灯/档位不滞后）
		Station->RefreshOperationalNow();
		RefreshWeatherForecastTier();
	}
	if (ULDAudioManager* Audio = ULDAudioManager::Get(this))
	{
		if (bRepaired) Audio->PlayUIConfirm();
		else Audio->PlayUIError(); // 材料不足等：明确失败，不假成功
	}
	// 结果 Toast（Normal 不弹窗）：气象站 Interact 对修理
	// 请求反馈为「正在修理…」过渡文案、主角分支不转显，
	// 这里是唯一结果提示；HUD 未就绪时落日志（同温室口径）
	const FText Message = FText::FromString(bRepaired
		? TEXT("气象站已修理，天气预报恢复标准精度")
		: TEXT("材料不足，气象站未修理（预报精度下降）"));
	bool bToastShown = false;
	if (APlayerController* PC = GetWorld()
		? GetWorld()->GetFirstPlayerController() : nullptr)
	{
		if (ALDHUD* HUD = Cast<ALDHUD>(PC->GetHUD()))
		{
			if (HUD->TouchHUD)
			{
				HUD->TouchHUD->ShowToast(Message);
				bToastShown = true;
			}
		}
	}
	if (!bToastShown)
	{
		UE_LOG(LogTemp, Log, TEXT("[LastDawn][WeatherStation] %s"),
			*Message.ToString());
	}
}

void ULDBuildingComponent::BindRadioTower(ALDRadioTower* Tower)
{
	if (!Tower) return;
	Tower->OnRepairRequested.AddUniqueDynamic(this,
		&ULDBuildingComponent::HandleRadioTowerRepairRequested);
	Tower->OnOperationalChanged.AddUniqueDynamic(this,
		&ULDBuildingComponent::HandleRadioTowerOperationalChanged);
}

void ULDBuildingComponent::HandleRadioTowerOperationalChanged(
	ALDRadioTower* /*Tower*/, bool /*bOperational*/)
{
	// 通断电/开关/修理/破损翻转即时注入；统一现查双完好
	// 判定（Precise/Standard/Rough），改档静默重算不补 Toast
	RefreshWeatherForecastTier();
}

void ULDBuildingComponent::HandleRadioTowerRepairRequested(
	ALDRadioTower* Tower, AActor* /*Interactor*/)
{
	if (!Tower) return;
	FGuid Id;
	bool bRepaired = false;
	if (FindIdForActor(Tower, Id))
	{
		bRepaired = RepairPiece(Id); // 自建座：内已复查电力+注入档位
	}
	else
	{
		// 手工摆放座无建造记录：按 RadioTower 构件定义同一
		// 造价公式扣料回满（同气象站预置座口径）
		const FLDBuildPieceDef* Def = FindDef(ALDRadioTower::BuildPieceId);
		ULDInventoryComponent* Inv = GetInventory();
		if (Def && Inv && Tower->Health < Tower->MaxHealth)
		{
			TArray<FLDItemAmount> Costs;
			FLDBuildPieceDef CeilingDef = *Def;
			CeilingDef.MaxHealth = FMath::Max(Def->MaxHealth, Tower->MaxHealth);
			ComputeRepairCosts(CeilingDef, Tower->Health, Costs);
			if (!Costs.IsEmpty() && Inv->ConsumeItems(Costs))
			{
				Tower->RepairTower(Tower->MaxHealth - Tower->Health);
				bRepaired = Tower->Health >= Tower->MaxHealth;
			}
		}
	}
	if (bRepaired)
	{
		Tower->RefreshOperationalNow();
		RefreshWeatherForecastTier();
	}
	if (ULDAudioManager* Audio = ULDAudioManager::Get(this))
	{
		if (bRepaired) Audio->PlayUIConfirm();
		else Audio->PlayUIError();
	}
	const FText Message = FText::FromString(bRepaired
		? TEXT("信号塔已修理，通电后恢复预报精确精度与求救奖励加成")
		: TEXT("材料不足，信号塔未修理（加成失效）"));
	bool bToastShown = false;
	if (APlayerController* PC = GetWorld()
		? GetWorld()->GetFirstPlayerController() : nullptr)
	{
		if (ALDHUD* HUD = Cast<ALDHUD>(PC->GetHUD()))
		{
			if (HUD->TouchHUD)
			{
				HUD->TouchHUD->ShowToast(Message);
				bToastShown = true;
			}
		}
	}
	if (!bToastShown)
	{
		UE_LOG(LogTemp, Log, TEXT("[LastDawn][RadioTower] %s"),
			*Message.ToString());
	}
}

void ULDBuildingComponent::BindSolarPanel(ALDSolarPanel* Panel)
{
	if (!Panel) return;
	Panel->OnSolarPanelBroken.AddUniqueDynamic(this,
		&ULDBuildingComponent::HandleSolarPanelBroken);
	Panel->OnRepairRequested.AddUniqueDynamic(this,
		&ULDBuildingComponent::HandleSolarPanelRepairRequested);
}

void ULDBuildingComponent::HandleSolarPanelBroken(ALDSolarPanel* Panel)
{
	// 损坏时把 Actor 耐久镜像回建造记录（预置块无记录忽略）；
	// 太阳能板无自损源，日常镜像靠 SetPieceHealth 同写，此处
	// 兜底外部路径把耐久打到 0 的情形（同探照灯口径）。
	if (Panel)
	{
		MirrorActorHealth(Panel);
	}
}

void ULDBuildingComponent::HandleSolarPanelRepairRequested(
	ALDSolarPanel* Panel, AActor* /*Interactor*/)
{
	if (!Panel) return;
	FGuid Id;
	bool bRepaired = false;
	if (FindIdForActor(Panel, Id))
	{
		bRepaired = RepairPiece(Id); // 自建块：造价/扣料/回满同面板路（经 SetPieceHealth 同步出力进账）
	}
	else
	{
		// 关卡预置块无建造记录：按 SolarPanel 构件定义同一
		// 造价公式扣背包材料，回满耐久（同气象站预置座口径）
		const FLDBuildPieceDef* Def = FindDef(ALDSolarPanel::BuildPieceId);
		ULDInventoryComponent* Inv = GetInventory();
		if (Def && Inv && Panel->Health < Panel->MaxHealth)
		{
			TArray<FLDItemAmount> Costs;
			FLDBuildPieceDef CeilingDef = *Def;
			CeilingDef.MaxHealth = FMath::Max(Def->MaxHealth, Panel->MaxHealth);
			ComputeRepairCosts(CeilingDef, Panel->Health, Costs);
			// 造价表为空（配表问题）时不免费修理，按失败处理
			if (!Costs.IsEmpty() && Inv->ConsumeItems(Costs))
			{
				Panel->RepairSolarPanel(Panel->MaxHealth - Panel->Health);
				bRepaired = Panel->Health >= Panel->MaxHealth;
			}
		}
	}
	if (bRepaired)
	{
		// 修回破损线以上出力立即恢复进账（自建块 RepairPiece
		// 经 SyncDurability 已推账、预置块 RepairSolarPanel 已
		// 推账，再调一次幂等兜底，确保账面不滞后）
		Panel->RefreshOutputNow();
	}
	if (ULDAudioManager* Audio = ULDAudioManager::Get(this))
	{
		if (bRepaired) Audio->PlayUIConfirm();
		else Audio->PlayUIError(); // 材料不足等：明确失败，不假成功
	}
	// 结果 Toast（Normal 不弹窗）：太阳能板 Interact 破损反馈
	// 是「正在修理…」过渡文案、主角分支不转显，这里是唯一
	// 结果提示；HUD 未就绪时落日志（同气象站口径）
	const FText Message = FText::FromString(bRepaired
		? TEXT("太阳能板已修理，出力恢复")
		: TEXT("材料不足，太阳能板未修理（出力减半）"));
	bool bToastShown = false;
	if (APlayerController* PC = GetWorld()
		? GetWorld()->GetFirstPlayerController() : nullptr)
	{
		if (ALDHUD* HUD = Cast<ALDHUD>(PC->GetHUD()))
		{
			if (HUD->TouchHUD)
			{
				HUD->TouchHUD->ShowToast(Message);
				bToastShown = true;
			}
		}
	}
	if (!bToastShown)
	{
		UE_LOG(LogTemp, Log, TEXT("[LastDawn][SolarPanel] %s"),
			*Message.ToString());
	}
}

void ULDBuildingComponent::BindBatteryBank(ALDBatteryBank* Bank)
{
	if (!Bank) return;
	Bank->OnBatteryBankBroken.AddUniqueDynamic(this,
		&ULDBuildingComponent::HandleBatteryBankBroken);
	Bank->OnRepairRequested.AddUniqueDynamic(this,
		&ULDBuildingComponent::HandleBatteryBankRepairRequested);
}

void ULDBuildingComponent::HandleBatteryBankBroken(ALDBatteryBank* Bank)
{
	// 损坏时把 Actor 耐久镜像回建造记录（预置座无记录忽
	// 略）；蓄电池组无自损源，日常镜像靠 SetPieceHealth 同
	// 写，此处兜底外部路径把耐久打到 0 的情形（同太阳能板
	// 口径）。
	if (Bank)
	{
		MirrorActorHealth(Bank);
	}
}

void ULDBuildingComponent::HandleBatteryBankRepairRequested(
	ALDBatteryBank* Bank, AActor* /*Interactor*/)
{
	if (!Bank) return;
	FGuid Id;
	bool bRepaired = false;
	if (FindIdForActor(Bank, Id))
	{
		bRepaired = RepairPiece(Id); // 自建座：造价/扣料/回满同面板路（经 SetPieceHealth 同步充放率结算）
	}
	else
	{
		// 关卡预置座无建造记录：按 BatteryBank 构件定义同
		// 一造价公式扣背包材料，回满耐久（同太阳能板预置块
		// 口径）
		const FLDBuildPieceDef* Def = FindDef(ALDBatteryBank::BuildPieceId);
		ULDInventoryComponent* Inv = GetInventory();
		if (Def && Inv && Bank->Health < Bank->MaxHealth)
		{
			TArray<FLDItemAmount> Costs;
			FLDBuildPieceDef CeilingDef = *Def;
			CeilingDef.MaxHealth = FMath::Max(Def->MaxHealth, Bank->MaxHealth);
			ComputeRepairCosts(CeilingDef, Bank->Health, Costs);
			// 造价表为空（配表问题）时不免费修理，按失败处理
			if (!Costs.IsEmpty() && Inv->ConsumeItems(Costs))
			{
				Bank->RepairBatteryBank(Bank->MaxHealth - Bank->Health);
				bRepaired = Bank->Health >= Bank->MaxHealth;
			}
		}
	}
	if (bRepaired)
	{
		// 修回破损线以上充放率立即恢复结算（自建座
		// RepairPiece 经 SyncDurability 已结算、预置座
		// RepairBatteryBank 已结算，再调一次幂等兜底，确保
		// 账面不滞后）
		Bank->RefreshLinkNow();
	}
	if (ULDAudioManager* Audio = ULDAudioManager::Get(this))
	{
		if (bRepaired) Audio->PlayUIConfirm();
		else Audio->PlayUIError(); // 材料不足等：明确失败，不假成功
	}
	// 结果 Toast（Normal 不弹窗）：蓄电池组 Interact 破损
	// 反馈是「正在修理…」过渡文案、主角分支不转显，这里
	// 是唯一结果提示；HUD 未就绪时落日志（同太阳能板口径）
	const FText Message = FText::FromString(bRepaired
		? TEXT("蓄电池组已修理，充放恢复")
		: TEXT("材料不足，蓄电池组未修理（充放减半）"));
	bool bToastShown = false;
	if (APlayerController* PC = GetWorld()
		? GetWorld()->GetFirstPlayerController() : nullptr)
	{
		if (ALDHUD* HUD = Cast<ALDHUD>(PC->GetHUD()))
		{
			if (HUD->TouchHUD)
			{
				HUD->TouchHUD->ShowToast(Message);
				bToastShown = true;
			}
		}
	}
	if (!bToastShown)
	{
		UE_LOG(LogTemp, Log, TEXT("[LastDawn][BatteryBank] %s"),
			*Message.ToString());
	}
}

void ULDBuildingComponent::BindIrrigation(ALDIrrigation* Irrigation)
{
	if (!Irrigation) return;
	Irrigation->OnIrrigationBroken.AddUniqueDynamic(this,
		&ULDBuildingComponent::HandleIrrigationBroken);
	Irrigation->OnRepairRequested.AddUniqueDynamic(this,
		&ULDBuildingComponent::HandleIrrigationRepairRequested);
}

void ULDBuildingComponent::HandleIrrigationBroken(ALDIrrigation* Irrigation)
{
	// 损坏时把 Actor 耐久镜像回建造记录（预置座无记录忽
	// 略）；灌溉塔无自损源，日常镜像靠 SetPieceHealth 同
	// 写，此处兜底外部路径把耐久打到破损线的情形（同蓄电
	// 池组口径）。
	if (Irrigation)
	{
		MirrorActorHealth(Irrigation);
	}
}

void ULDBuildingComponent::HandleIrrigationRepairRequested(
	ALDIrrigation* Irrigation, AActor* /*Interactor*/)
{
	if (!Irrigation) return;
	FGuid Id;
	bool bRepaired = false;
	if (FindIdForActor(Irrigation, Id))
	{
		bRepaired = RepairPiece(Id); // 自建座：造价/扣料/回满同面板路（经 SetPieceHealth 同步复灌复查）
	}
	else
	{
		// 关卡预置座无建造记录：按 Irrigation 构件定义同
		// 一造价公式扣背包材料，回满耐久（同蓄电池组预置座
		// 口径）
		const FLDBuildPieceDef* Def = FindDef(ALDIrrigation::BuildPieceId);
		ULDInventoryComponent* Inv = GetInventory();
		if (Def && Inv && Irrigation->Health < Irrigation->MaxHealth)
		{
			TArray<FLDItemAmount> Costs;
			FLDBuildPieceDef CeilingDef = *Def;
			CeilingDef.MaxHealth = FMath::Max(Def->MaxHealth, Irrigation->MaxHealth);
			ComputeRepairCosts(CeilingDef, Irrigation->Health, Costs);
			// 造价表为空（配表问题）时不免费修理，按失败处理
			if (!Costs.IsEmpty() && Inv->ConsumeItems(Costs))
			{
				Irrigation->RepairIrrigation(
					Irrigation->MaxHealth - Irrigation->Health);
				bRepaired = Irrigation->Health >= Irrigation->MaxHealth;
			}
		}
	}
	if (bRepaired)
	{
		// 修回破损线以上立即复查续灌（自建座 RepairPiece
		// 经 SyncDurability 已复查、预置座 RepairIrrigation
		// 已复查，再调一次幂等兜底，确保不滞后）
		Irrigation->RefreshIrrigationNow();
	}
	if (ULDAudioManager* Audio = ULDAudioManager::Get(this))
	{
		if (bRepaired) Audio->PlayUIConfirm();
		else Audio->PlayUIError(); // 材料不足等：明确失败，不假成功
	}
	// 结果 Toast（Normal 不弹窗）：灌溉塔 Interact 破损时
	// 反馈留空防双 Toast，这里是唯一结果提示；HUD 未就绪
	// 时落日志（同蓄电池组口径）
	const FText Message = FText::FromString(bRepaired
		? TEXT("灌溉塔已修理，滴灌恢复")
		: TEXT("材料不足，灌溉塔未修理（破损停灌）"));
	bool bToastShown = false;
	if (APlayerController* PC = GetWorld()
		? GetWorld()->GetFirstPlayerController() : nullptr)
	{
		if (ALDHUD* HUD = Cast<ALDHUD>(PC->GetHUD()))
		{
			if (HUD->TouchHUD)
			{
				HUD->TouchHUD->ShowToast(Message);
				bToastShown = true;
			}
		}
	}
	if (!bToastShown)
	{
		UE_LOG(LogTemp, Log, TEXT("[LastDawn][Irrigation] %s"),
			*Message.ToString());
	}
}

void ULDBuildingComponent::BindScarecrow(ALDScarecrow* Scarecrow)
{
	if (!Scarecrow) return;
	// 只绑破损翻转镜像：稻草人自结算撕扯掉耐久只改 Actor
	// （权威源），跌破/修回破损线翻转时把耐久镜像回建造
	// 记录；翻转之间的逐秒损耗靠存档收集时回写 + 建造导
	// 出写有效耐久 + 拆除返还现读 Actor，三路对齐不串数。
	// 开关/修理分发在主角侧（修理扣 RepairCosts），此处
	// 不绑 OnRepairRequested 防双扣料。
	Scarecrow->OnBrokenChanged.AddUniqueDynamic(this,
		&ULDBuildingComponent::HandleScarecrowBrokenChanged);
}

void ULDBuildingComponent::HandleScarecrowBrokenChanged(
	ALDScarecrow* Scarecrow, bool /*bBroken*/)
{
	// 破损翻转时镜像耐久回建造记录（预置座无记录忽略）
	if (Scarecrow)
	{
		MirrorActorHealth(Scarecrow);
	}
}

void ULDBuildingComponent::BindWindTurbine(ALDWindTurbine* Turbine)
{
	if (!Turbine) return;
	// 只绑损坏镜像：开关/修理分发在主角侧（修理走
	// RepairActorPiece），此处重复绑修理委托会双扣料
	Turbine->OnWindTurbineBroken.AddUniqueDynamic(this,
		&ULDBuildingComponent::HandleWindTurbineBroken);
}

void ULDBuildingComponent::HandleWindTurbineBroken(ALDWindTurbine* Turbine)
{
	// 损坏时把 Actor 耐久镜像回建造记录（预置机无记录忽
	// 略）；风机无自损源，日常镜像靠 SetPieceHealth 同写，
	// 此处兜底外部路径把耐久打到 0 的情形（同太阳能板口径）
	if (Turbine)
	{
		MirrorActorHealth(Turbine);
	}
}

void ULDBuildingComponent::SyncDefenseToStory()
{
	AActor* Owner = GetOwner();
	ULDStoryComponent* Story = Owner
		? Owner->FindComponentByClass<ULDStoryComponent>() : nullptr;
	if (!Story) return; // 无剧情组件（无头测试/未集成）跳过，不报错
	// 防御件口径：Wall + 尖刺陷阱/绊索警报/瞭望塔（PieceId 判定，
	// 均为 Prop 自由摆放件）。
	int32 DefensiveCount = 0;
	for (const FLDPlacedBuildRecord& P : Pieces)
	{
		const FLDBuildPieceDef* Def = FindDef(P.PieceId);
		if (Def && (Def->SnapType == ELDBuildSnapType::Wall
			|| P.PieceId == TEXT("SpikeTrap") || P.PieceId == TEXT("TripwireAlarm")
			|| P.PieceId == TEXT("ElectricFence")
			|| P.PieceId == TEXT("AutoTurret")
			|| P.PieceId == TEXT("Watchtower")))
		{
			++DefensiveCount;
		}
	}
	Story->SetCounter(TEXT("CampBuiltPieces"), Pieces.Num());
	Story->RecalculateCampDefenseLevel(Pieces.Num(), DefensiveCount);
}

FTransform ULDBuildingComponent::SnapTransform(FName PieceId, const FVector& Location,
	const FRotator& Rotation) const
{
	const FLDBuildPieceDef* Def = FindDef(PieceId);
	const bool bStructural = Def && Def->SnapType != ELDBuildSnapType::Prop;
	FVector Snapped = Location;
	if (bStructural)
	{
		Snapped = ALDBuildPiece::SnapToGrid(Location, GridSize); // 与旧口径一致
	}
	float Yaw = Rotation.Yaw;
	if (bStructural)
	{
		Yaw = FMath::RoundToFloat(Yaw / 90.f) * 90.f;
	}
	return FTransform(FRotator(0.f, Yaw, 0.f), Snapped);
}

bool ULDBuildingComponent::HasSupportAt(const FLDBuildPieceDef& Def, const FVector& Loc) const
{
	if (Def.SnapType == ELDBuildSnapType::Foundation || Def.SnapType == ELDBuildSnapType::Prop)
	{
		return true; // 地基贴地、家具自由放
	}
	// 墙/地板/屋顶：同格或相邻格（水平 <=1 格、垂直 <=1 层高 300）内须有支撑件
	for (const FLDPlacedBuildRecord& P : Pieces)
	{
		const FLDBuildPieceDef* Other = FindDef(P.PieceId);
		if (!Other) continue;
		const bool bSupporter = Other->SnapType == ELDBuildSnapType::Foundation
			|| Other->SnapType == ELDBuildSnapType::Wall
			|| Other->SnapType == ELDBuildSnapType::Floor;
		if (!bSupporter) continue;
		const FVector D = P.Transform.GetLocation() - Loc;
		if (FMath::Abs(D.X) <= GridSize && FMath::Abs(D.Y) <= GridSize
			&& D.Z <= 0.f && D.Z >= -GridSize)
		{
			return true;
		}
	}
	return false;
}

bool ULDBuildingComponent::CanPlace(FName PieceId, const FTransform& Snapped, FString& OutReason) const
{
	const FLDBuildPieceDef* Def = FindDef(PieceId);
	if (!Def) { OutReason = TEXT("未知构件"); return false; }
	if (Pieces.Num() >= MaxPieces) { OutReason = TEXT("营地构件已达上限"); return false; }
	// 同格同类型重叠检查（结构件）
	if (Def->SnapType != ELDBuildSnapType::Prop)
	{
		for (const FLDPlacedBuildRecord& P : Pieces)
		{
			const FLDBuildPieceDef* Other = FindDef(P.PieceId);
			if (!Other || Other->SnapType != Def->SnapType) continue;
			if (P.Transform.GetLocation().Equals(Snapped.GetLocation(), 1.f))
			{
				OutReason = TEXT("此处已有同类构件"); return false;
			}
		}
	}
	if (!HasSupportAt(*Def, Snapped.GetLocation()))
	{
		OutReason = TEXT("缺少支撑（先建地基/墙）"); return false;
	}
	// 气象站至多一座（预置+自建、破损/关机全计，口径见
	// Docs/WeatherStation.md §1）：已有座时拒绝放置，原因
	// 直达建造面板/放置条 Toast，不让玩家花材料建第二座
	if (PieceId == ALDWeatherStation::BuildPieceId
		&& !ALDWeatherStation::CanBuildWeatherStation(this))
	{
		OutReason = TEXT("营地已有气象站（至多一座），先修理或拆除现有气象站");
		return false;
	}
	// 蓄电池组至多 2 座（预置+自建、破损/空电全计，口径见
	// Docs/BatteryBank.md）：已有 2 座时拒绝放置，原因直达
	// 建造面板/放置条 Toast，不让玩家花电子元件建第三座
	if (PieceId == ALDBatteryBank::BuildPieceId
		&& !ALDBatteryBank::CanBuildBatteryBank(this))
	{
		OutReason = TEXT("营地已有 2 座蓄电池组（至多 2 座），先修理或拆除现有蓄电池组");
		return false;
	}
	// 信号塔至多一座（自建/手工摆放、破损/关机/未通电全
	// 计，同气象站口径）：已有座时拒绝放置
	if (PieceId == ALDRadioTower::BuildPieceId
		&& !ALDRadioTower::CanBuildRadioTower(this))
	{
		OutReason = TEXT("营地已有信号塔（至多一座），先修理或拆除现有信号塔");
		return false;
	}
	const ULDInventoryComponent* Inv = GetInventory();
	if (!Inv || !Inv->HasItems(GetEffectiveCosts(*Def))) { OutReason = TEXT("材料不足"); return false; }
	OutReason.Reset();
	return true;
}

FGuid ULDBuildingComponent::PlacePiece(FName PieceId, const FVector& Location, const FRotator& Rotation)
{
	const FTransform Snapped = SnapTransform(PieceId, Location, Rotation);
	FString Reason;
	if (!CanPlace(PieceId, Snapped, Reason)) return FGuid();
	const FLDBuildPieceDef* Def = FindDef(PieceId);
	ULDInventoryComponent* Inv = GetInventory();
	if (!Inv->ConsumeItems(GetEffectiveCosts(*Def))) return FGuid(); // 实扣与 CanPlace 检查同口径

	FLDPlacedBuildRecord Record;
	Record.Id = FGuid::NewGuid();
	Record.PieceId = PieceId;
	Record.Transform = Snapped;
	// 初始耐久含建造熟练度增益（+2%/级、10级 x1.18；1级/
	// 无技能组件 = Def.MaxHealth 恒等）。只影响新建构件；
	// 读档重生走记录 Health 不重乘，不叠乘。
	Record.Health = GetDurabilityCeiling(*Def);
	Record.Integrity = 1.f;
	Pieces.Add(Record);
	SpawnActorFor(Record, *Def);
	RecalculateIntegrity();
	OnBuildChanged.Broadcast(Record.Id, true);
	if (AActor* Owner = GetOwner())
	{
		if (ULDQuestComponent* Quest = Owner->FindComponentByClass<ULDQuestComponent>())
		{
			Quest->NotifyBuilt(PieceId);
		}
		// 成就「累计建造 10 件」与任务建造同放置成功点并列
		// （拆除/倒塌不扣减，成就组件口径）
		if (ULDAchievementComponent* Achievement = Owner->FindComponentByClass<ULDAchievementComponent>())
		{
			Achievement->NotifyBuilt(PieceId);
		}
	}
	SyncDefenseToStory(); // CampBuiltPieces + camp_defense_level（结局量化条件）
	// 气象站/信号塔建成即注入预报档位（双完好 Precise；
	// 生成时无运行翻转广播，须在此主动注入）；发电机建成
	// 同样刷新——先建信号塔后建发电机时借此补并网通电
	if (PieceId == ALDWeatherStation::BuildPieceId
		|| PieceId == ALDRadioTower::BuildPieceId
		|| PieceId == FName(TEXT("Generator")))
	{
		RefreshWeatherForecastTier();
	}
	ULDSaveSubsystem::MarkDirty(GetWorld());
	return Record.Id;
}

FLDPlacedBuildRecord* ULDBuildingComponent::FindRecord(FGuid Id)
{
	return Pieces.FindByPredicate([&Id](const FLDPlacedBuildRecord& P) { return P.Id == Id; });
}

bool ULDBuildingComponent::GetDemolishRefund(FGuid Id,
	TArray<FLDItemAmount>& OutRefund) const
{
	OutRefund.Reset();
	const FLDPlacedBuildRecord* Found = Pieces.FindByPredicate(
		[&Id](const FLDPlacedBuildRecord& P) { return P.Id == Id; });
	if (!Found) return false;
	const FLDBuildPieceDef* Def = FindDef(Found->PieceId);
	if (!Def) return true; // 定义丢失：能拆、无返还（与 DemolishPiece 一致）
	// 按剩余血量比例再乘返还比例，破损件返得少；分母是档位
	// 上限（升级件耐久可超基础上限，拿基础上限除会恒满血返）
	const float TierMax = Def->MaxHealth
		* UpgradeTierHealthMultiplier(Found->UpgradeTier);
	const float HealthFrac = TierMax > 0.f
		? FMath::Clamp(GetEffectiveHealth(*Found) / TierMax, 0.f, 1.f) : 1.f;
	// 返还基准用折扣后已投入材料（建造造价+累计升级造价）：
	// 熟练度只涨不跌，拆除时基准 <= 实付，返还永不超过实付
	// （防折扣建/升、原价拆刷材料）；木质件与原口径一致。
	const TArray<FLDItemAmount> EffectiveCosts =
		GetInvestedCosts(*Def, Found->UpgradeTier);
	for (const FLDItemAmount& C : EffectiveCosts)
	{
		const int32 Back = FMath::FloorToInt(C.Count * Def->DemolishRefundRatio * HealthFrac);
		if (Back > 0) OutRefund.Add(FLDItemAmount(C.ItemId, Back));
	}
	return true;
}

bool ULDBuildingComponent::CanDemolishPiece(FGuid Id, FString& OutReason) const
{
	const FLDPlacedBuildRecord* Found = Pieces.FindByPredicate(
		[&Id](const FLDPlacedBuildRecord& P) { return P.Id == Id; });
	if (!Found)
	{
		OutReason = TEXT("构件不存在");
		return false;
	}
	// 储物箱非空拒绝拆除：查已生成 Actor 的 CanDemolish（箱空
	// 才可拆）。不自动 TakeAllContents 返还——销毁路径分不清
	// 拆除与读档重建，无条件返还会复制物品（见 LDStorageChest.h
	// 销毁委托注释）；玩家先开箱取空再拆最直观。Actor 未生成
	// （蓝图类未载入等）时无从查内容：按可拆处理，记录拆除后
	// 内容随存档条目成孤儿被读档忽略，不复制也不返还。
	if (const TWeakObjectPtr<ALDBuildPiece>* Actor = SpawnedActors.Find(Id))
	{
		if (const ALDStorageChest* Chest = Cast<ALDStorageChest>(Actor->Get()))
		{
			if (!Chest->CanDemolish())
			{
				OutReason = TEXT("储物箱非空，先开箱取空再拆除");
				return false;
			}
		}
		// 净水器非空拒绝拆除：同储物箱口径查 CanDemolish（浑水
		// 队列与净水内仓皆空才可拆），不自动返还仓内水——销毁
		// 路径分不清拆除与读档重建，无条件返还会复制物品；玩家
		// 先取净水、等队列滤空再拆最直观。滤芯剩余次数不返还
		// （消耗品口径，见 LDWaterPurifier.h）。Actor 未生成时
		// 按可拆处理，口径同上储物箱。
		if (const ALDWaterPurifier* Purifier = Cast<ALDWaterPurifier>(Actor->Get()))
		{
			if (!Purifier->CanDemolish())
			{
				OutReason = TEXT("净水器内还有水，先取净水并等浑水滤空再拆除");
				return false;
			}
		}
		// 发酵桶非空拒绝拆除：同净水器口径查 CanDemolish（待
		// 发酵批次与成酿皆空才可拆），不自动返还原料/成酿防
		// 复制；玩家先取酿、等批次酿完取空再拆。Actor 未生成
		// 时按可拆处理，口径同上净水器。
		if (const ALDFermentBarrel* Barrel = Cast<ALDFermentBarrel>(Actor->Get()))
		{
			if (!Barrel->CanDemolish())
			{
				OutReason = TEXT("发酵桶内还有批次或成酿，先取酿并等发酵完成再拆除");
				return false;
			}
		}
		// 畜牧围栏非空拒绝拆除：栏内有动物/待收存货时拆栏
		// 会吞掉，查包装件 CanDemolish（同储物箱口径）。
		if (const ALDLivestockPenBuildPiece* PenPiece = Cast<ALDLivestockPenBuildPiece>(Actor->Get()))
		{
			if (!PenPiece->CanDemolish())
			{
				OutReason = PenPiece->GetDemolishBlockReason().ToString();
				return false;
			}
		}
		// 瞭望塔无内容物可吞（驻守 NPC 不随塔销毁）：恒可拆，
		// 走本统一预检 + DemolishPiece 通用返还；包装件 EndPlay
		// 连带销毁塔本体、警戒随之停止。此分支只作口径登记，
		// 不拦截（CanDemolish 恒真，与储物箱等拦截分支区分）。
		if (const ALDWatchtowerBuildPiece* TowerPiece = Cast<ALDWatchtowerBuildPiece>(Actor->Get()))
		{
			if (!TowerPiece->CanDemolish())
			{
				OutReason = TEXT("瞭望塔暂不可拆除");
				return false;
			}
		}
		// 捕兽陷阱非空拒绝拆除：陷阱里有捕获物/未收获产出时
		// 拆陷阱会吞产出，查陷阱 CanDemolish（同围栏口径，
		// 原因文案由陷阱自带）。已武装有诱饵未触发可拆、诱饵
		// 不返还（消耗品口径，见 LDSnareTrap.h CanDemolish）。
		// 本函数是所有拆除路径的统一预检：长按拆除起手经
		// LDBuildingDemolishComponent::BuildPreview 查这里、
		// 到点 ExecuteDemolish 复查；建造面板短按两段确认
		// 第一段与确认段都查这里；DemolishPiece 内再兜底查
		// 一遍。Actor 未生成时按可拆处理，口径同上储物箱。
		if (const ALDSnareTrap* SnareTrap = Cast<ALDSnareTrap>(Actor->Get()))
		{
			if (!SnareTrap->CanDemolish())
			{
				OutReason = SnareTrap->GetDemolishBlockReason().ToString();
				return false;
			}
		}
		// 温室无内容物可吞（棚内作物是独立地块、拆棚只失去
		// 庇护登记，温室 EndPlay 逐块注销）：恒可拆，走本
		// 统一预检 + DemolishPiece 通用返还。此分支只作口径
		// 登记、不拦截（CanDemolish 恒真，同瞭望塔分支）。
		if (const ALDGreenhouse* Greenhouse = Cast<ALDGreenhouse>(Actor->Get()))
		{
			if (!Greenhouse->CanDemolish())
			{
				OutReason = TEXT("温室暂不可拆除");
				return false;
			}
		}
		// 地窖非空拒绝拆除：同储物箱口径查 CanDemolish（窖空
		// 才可拆），不自动返还防读档重建复制；玩家先开窖
		// 取空再拆。Actor 未生成时按可拆处理，口径同储物箱。
		if (const ALDRootCellar* Cellar = Cast<ALDRootCellar>(Actor->Get()))
		{
			if (!Cellar->CanDemolish())
			{
				OutReason = TEXT("地窖里还有东西，先取空再拆");
				return false;
			}
		}
		// 气象站无内容物可吞：恒可拆，走本统一预检 +
		// DemolishPiece 通用返还，拆除后档位注入退回粗略
		// （见 DemolishPiece）。此分支只作口径登记、不拦截
		// （CanDemolish 恒真，同温室分支）。
		if (const ALDWeatherStation* Station = Cast<ALDWeatherStation>(Actor->Get()))
		{
			if (!Station->CanDemolish())
			{
				OutReason = TEXT("气象站暂不可拆除");
				return false;
			}
		}
		// 太阳能板无内容物可吞：恒可拆，走本统一预检 +
		// DemolishPiece 通用返还，拆除后出力经 EndPlay 注销
		// 退出电力账、负载按优先级重分配。此分支只作口径登
		// 记、不拦截（CanDemolish 恒真，同气象站分支）。
		if (const ALDSolarPanel* SolarPanel = Cast<ALDSolarPanel>(Actor->Get()))
		{
			if (!SolarPanel->CanDemolish())
			{
				OutReason = TEXT("太阳能板暂不可拆除");
				return false;
			}
		}
		// 蓄电池组无物品内容物可吞（存电随柜拆除消失不返还
		// 防复制）：恒可拆，走本统一预检 + DemolishPiece 通
		// 用返还，拆除后充放经 EndPlay 注销退出电力账、负载
		// 按优先级重分配。此分支只作口径登记、不拦截
		// （CanDemolish 恒真，同太阳能板分支）。
		if (const ALDBatteryBank* BatteryBank = Cast<ALDBatteryBank>(Actor->Get()))
		{
			if (!BatteryBank->CanDemolish())
			{
				OutReason = TEXT("蓄电池组暂不可拆除");
				return false;
			}
		}
		// 晾晒架非空拒绝拆除：同发酵桶口径查 CanDemolish
		// （架位与成品仓皆空才可拆），不自动返还生肉/生鱼/
		// 干货防读档重建复制；玩家先取干货、等晾成取空再
		// 拆。Actor 未生成时按可拆处理，口径同上储物箱。
		if (const ALDDryingRack* DryingRack = Cast<ALDDryingRack>(Actor->Get()))
		{
			if (!DryingRack->CanDemolish())
			{
				OutReason = TEXT("晾晒架上还有东西，先取空再拆");
				return false;
			}
		}
		// 堆肥箱非空拒绝拆除：同晾晒架口径查 CanDemolish
		// （料仓点数与成肥仓皆空才可拆），不自动返还防读档
		// 重建复制；玩家先取肥、等堆肥完成取空再拆。Actor
		// 未生成时按可拆处理，口径同上储物箱。
		if (const ALDCompostBin* CompostBin = Cast<ALDCompostBin>(Actor->Get()))
		{
			if (!CompostBin->CanDemolish())
			{
				OutReason = TEXT("堆肥箱里还有有机物或有机肥，先取肥并等堆肥完成再拆除");
				return false;
			}
		}
		// 灌溉塔水箱有整份余水拒绝拆除：同净水器口径查
		// CanDemolish（余水 <1 份才可拆），不自动返还防复
		// 制；玩家先关塔退水再拆。Actor 未生成时按可拆处理。
		if (const ALDIrrigation* Irrigation = Cast<ALDIrrigation>(Actor->Get()))
		{
			if (!Irrigation->CanDemolish())
			{
				OutReason = TEXT("灌溉塔水箱里还有水，先关塔退水再拆除");
				return false;
			}
		}
		// 蜂箱非空拒绝拆除：同晾晒架口径查 CanDemolish（无
		// 蜂群且蜂蜜/蜂蜡存货皆空才可拆），不自动返还防复
		// 制；玩家先收获存货并放生蜂群再拆。Actor 未生成时
		// 按可拆处理，口径同上储物箱。
		if (const ALDBeehive* Beehive = Cast<ALDBeehive>(Actor->Get()))
		{
			if (!Beehive->CanDemolish())
			{
				OutReason = Beehive->HasColony()
					? TEXT("蜂箱里还有蜂群，先收获蜂蜜并放生蜂群再拆除")
					: TEXT("蜂箱里还有蜂蜜或蜂蜡，先收获取空再拆除");
				return false;
			}
		}
		// 烛台有蜡拒绝拆除：同蜂箱口径查 CanDemolish（台内无
		// 蜂蜡才可拆），原因直用烛台 GetDemolishBlockReason，
		// 不自动返还防复制；玩家先取回整块蜂蜡或等烧完再拆。
		// Actor 未生成时按可拆处理，口径同上储物箱。
		if (const ALDCandleStand* CandleStand = Cast<ALDCandleStand>(Actor->Get()))
		{
			if (!CandleStand->CanDemolish())
			{
				OutReason = CandleStand->GetDemolishBlockReason();
				return false;
			}
		}
		// 鞣皮架非空拒绝拆除：同晾晒架口径查 CanDemolish（架
		// 位与成品仓皆空才可拆），不自动返还防复制；玩家先取
		// 走皮革、等鞣制完成取空再拆。Actor 未生成时按可拆。
		if (const ALDTanningRack* TanningRack = Cast<ALDTanningRack>(Actor->Get()))
		{
			if (!TanningRack->CanDemolish())
			{
				OutReason = TanningRack->GetReadyLeatherCount() > 0
					? TEXT("鞣皮架成品仓里还有皮革，先取走再拆除")
					: TEXT("鞣皮架上还有兽皮在鞣，先等鞣成取走再拆除");
				return false;
			}
		}
		// 风力发电机无内容物恒可拆：同太阳能板口径查
		// CanDemolish（恒 true），拆除后出力经 EndPlay 注销
		// 退出电力账。Actor 未生成时按可拆处理，口径同上。
		if (const ALDWindTurbine* WindTurbine = Cast<ALDWindTurbine>(Actor->Get()))
		{
			if (!WindTurbine->CanDemolish())
			{
				OutReason = WindTurbine->GetDemolishBlockReason();
				return false;
			}
		}
		// 土窑非空拒绝拆除：同鞣皮架口径查 CanDemolish（空
		// 窑且成品仓空才可拆），原因直用土窑
		// GetDemolishBlockReason，不自动返还防复制；玩家先
		// 取走木炭、等闷烧完成取空再拆。Actor 未生成时按可拆。
		if (const ALDKiln* Kiln = Cast<ALDKiln>(Actor->Get()))
		{
			if (!Kiln->CanDemolish())
			{
				OutReason = Kiln->GetDemolishBlockReason();
				return false;
			}
		}
		// 熏肉架非空拒绝拆除：同鞣皮架口径查 CanDemolish
		// （挂位与成品仓皆空才可拆；只剩熏料可拆但熏料随架
		// 消失，原因文案由熏肉架侧给出），不自动返还防复
		// 制；玩家先取走熏肉、等熏成取空再拆。Actor 未生成
		// 时按可拆处理，口径同上储物箱。
		if (const ALDSmokehouse* Smokehouse = Cast<ALDSmokehouse>(Actor->Get()))
		{
			if (!Smokehouse->CanDemolish())
			{
				OutReason = Smokehouse->GetDemolishBlockReason();
				return false;
			}
		}
		// 织布机非空拒绝拆除：同熏肉架口径查 CanDemolish
		// （织位与成品仓皆空才可拆），不自动返还防复制；
		// 玩家先取走布料、等织成取空再拆。Actor 未生成
		// 时按可拆处理，口径同上储物箱。
		if (const ALDLoom* Loom = Cast<ALDLoom>(Actor->Get()))
		{
			if (!Loom->CanDemolish())
			{
				OutReason = Loom->GetDemolishBlockReason();
				return false;
			}
		}
		// 雨水收集器桶内有水拒绝拆除：同织布机口径查
		// CanDemolish（桶空才可拆），原因直用收集器
		// GetDemolishBlockReason（含可取浑水份数），不自动
		// 返还桶内水防读档重建复制；玩家先取走浑水再拆。
		// Actor 未生成时按可拆处理，口径同上储物箱。
		if (const ALDRainCollector* RainCollector = Cast<ALDRainCollector>(Actor->Get()))
		{
			if (!RainCollector->CanDemolish())
			{
				OutReason = RainCollector->GetDemolishBlockReason();
				return false;
			}
		}
		// 捕鱼笼非空拒绝拆除：同织布机口径查 CanDemolish
		// （笼内无鱼且饵效已尽才可拆），原因直用捕鱼笼
		// GetDemolishBlockReason（含鱼数/饵效剩余），不自
		// 动返还防读档重建复制；玩家先收鱼、等饵尽再拆。
		// Actor 未生成时按可拆处理，口径同上储物箱。
		if (const ALDFishTrap* FishTrap = Cast<ALDFishTrap>(Actor->Get()))
		{
			if (!FishTrap->CanDemolish())
			{
				OutReason = FishTrap->GetDemolishBlockReason();
				return false;
			}
		}
		// 制盐盘非空拒绝拆除：同捕鱼笼口径查 CanDemolish
		// （空盘且成品仓空才可拆），原因直用制盐盘
		// GetDemolishBlockReason，不自动返还防复制；玩家
		// 先取盐、等晒成取空再拆。Actor 未生成时按可拆。
		if (const ALDSaltPan* SaltPan = Cast<ALDSaltPan>(Actor->Get()))
		{
			if (!SaltPan->CanDemolish())
			{
				OutReason = SaltPan->GetDemolishBlockReason();
				return false;
			}
		}
		// 储水罐有水拒绝拆除：同雨水收集器口径查
		// CanDemolish（罐内无水才可拆），原因直用储水罐
		// GetDemolishBlockReason（含存水份数），不自动返
		// 还罐内净水防复制；玩家先取空再拆。Actor 未生
		// 成时按可拆处理，口径同上储物箱。
		if (const ALDWaterTank* WaterTank = Cast<ALDWaterTank>(Actor->Get()))
		{
			if (!WaterTank->CanDemolish())
			{
				OutReason = WaterTank->GetDemolishBlockReason();
				return false;
			}
		}
		// 奶酪压制架非空拒绝拆除：同制盐盘口径查 CanDemolish
		// （压位与成品仓皆空才可拆），原因直用压制架
		// GetDemolishBlockReason，不自动返还防复制；玩家先
		// 取奶酪、等压成取空再拆。Actor 未生成时按可拆。
		if (const ALDCheesePress* CheesePress = Cast<ALDCheesePress>(Actor->Get()))
		{
			if (!CheesePress->CanDemolish())
			{
				OutReason = CheesePress->GetDemolishBlockReason();
				return false;
			}
		}
		// 玻璃工坊非空拒绝拆除：同奶酪压制架口径查
		// CanDemolish（空炉且成品仓空才可拆），原因直用工坊
		// GetDemolishBlockReason，不自动返还防复制；玩家先
		// 取玻璃罐、等烧成取空再拆。Actor 未生成时按可拆。
		// 稻草人无内容物、不设非空守卫，拆除走通用路径
		// （返还按有效耐久算，撕扯掉的耐久已镜像/现读）。
		if (const ALDGlassworks* Glassworks = Cast<ALDGlassworks>(Actor->Get()))
		{
			if (!Glassworks->CanDemolish())
			{
				OutReason = Glassworks->GetDemolishBlockReason();
				return false;
			}
		}
		// 石磨磨坊非空拒绝拆除：同奶酪压制架口径查
		// CanDemolish（料斗/磨盘/面粉仓皆空才可拆），原因直
		// 用磨坊 GetDemolishBlockReason，不自动返还防复制；
		// 玩家先取面粉、等磨完取空再拆。Actor 未生成时按可拆。
		if (const ALDMill* Mill = Cast<ALDMill>(Actor->Get()))
		{
			if (!Mill->CanDemolish())
			{
				OutReason = Mill->GetDemolishBlockReason();
				return false;
			}
		}
		// 榨油坊非空拒绝拆除：同玻璃工坊口径查 CanDemolish
		// （空槽且成品仓空才可拆），原因直用榨油坊
		// GetDemolishBlockReason，不自动返还防复制；玩家先
		// 取食用油、等压完取空再拆。Actor 未生成时按可拆。
		if (const ALDOilPress* OilPress = Cast<ALDOilPress>(Actor->Get()))
		{
			if (!OilPress->CanDemolish())
			{
				OutReason = OilPress->GetDemolishBlockReason();
				return false;
			}
		}
		// 陶器坊非空拒绝拆除：同玻璃工坊口径查 CanDemolish
		// （空窑且成品仓空才可拆），原因直用陶器坊
		// GetDemolishBlockReason，不自动返还防复制；玩家先
		// 取陶罐、等烧完取空再拆。Actor 未生成时按可拆。
		if (const ALDPottery* Pottery = Cast<ALDPottery>(Actor->Get()))
		{
			if (!Pottery->CanDemolish())
			{
				OutReason = Pottery->GetDemolishBlockReason();
				return false;
			}
		}
		// 陶罐非空拒绝拆除：腌制中/腌货未取/存水未空拒拆，
		// 原因直用陶罐 GetDemolishBlockReason
		if (const ALDClayPot* ClayPot = Cast<ALDClayPot>(Actor->Get()))
		{
			if (!ClayPot->CanDemolish())
			{
				OutReason = ClayPot->GetDemolishBlockReason();
				return false;
			}
		}
		// 蚕架非空拒绝拆除：有蚕层/蚕丝仓非空拒拆，原因直用
		// 蚕架 GetDemolishBlockReason
		if (const ALDSilkwormRack* SilkwormRack = Cast<ALDSilkwormRack>(Actor->Get()))
		{
			if (!SilkwormRack->CanDemolish())
			{
				OutReason = SilkwormRack->GetDemolishBlockReason();
				return false;
			}
		}
		// 染坊非空拒绝拆除：在染/排队/成品仓非空拒拆，原因
		// 直用染坊 GetDemolishBlockReason
		if (const ALDDyeVat* DyeVat = Cast<ALDDyeVat>(Actor->Get()))
		{
			if (!DyeVat->CanDemolish())
			{
				OutReason = DyeVat->GetDemolishBlockReason();
				return false;
			}
		}
		// 蒸馏器非空拒绝拆除：在蒸/排队/成品仓非空拒拆，原因
		// 直用蒸馏器 GetDemolishBlockReason
		if (const ALDStill* Still = Cast<ALDStill>(Actor->Get()))
		{
			if (!Still->CanDemolish())
			{
				OutReason = Still->GetDemolishBlockReason();
				return false;
			}
		}
		// 信号塔拆除登记（CanDemolish 恒真、无内容物不拦截，
		// 同气象站分支）：拆除后 EndPlay 注销 30W 电力、
		// DemolishPiece 重新注入预报档位退回气象站单档
		if (const ALDRadioTower* RadioTower = Cast<ALDRadioTower>(Actor->Get()))
		{
			if (!RadioTower->CanDemolish())
			{
				OutReason = TEXT("信号塔暂不可拆除");
				return false;
			}
		}
	}
	OutReason.Reset();
	return true;
}

bool ULDBuildingComponent::DemolishPiece(FGuid Id)
{
	// 拆除防护兜底（所有调用方）：内容非空（储物箱/净水器/
	// 围栏/有猎物捕兽陷阱）拒绝拆除，不返还内容物防复制
	// （口径见 CanDemolishPiece）。
	FString DemolishReason;
	if (!CanDemolishPiece(Id, DemolishReason)) return false;
	TArray<FLDItemAmount> Refund;
	if (!GetDemolishRefund(Id, Refund)) return false;
	// 气象站拆除后预报档位须退回粗略：先记下是不是气象站
	// （记录移除后无从判定），销毁后重新注入（静态查询已
	// 跳过正在销毁的旧座，同帧注入即正确）
	const FLDPlacedBuildRecord* DemolishRecord = Pieces.FindByPredicate(
		[&Id](const FLDPlacedBuildRecord& P) { return P.Id == Id; });
	const bool bWasWeatherStation = DemolishRecord
		&& DemolishRecord->PieceId == ALDWeatherStation::BuildPieceId;
	// 信号塔/发电机拆除同样影响预报档（塔拆退回气象站单档、
	// 发电机拆塔断电），销毁后统一重新注入（静态查询跳过
	// 正在销毁的旧座/旧机，同帧注入即正确）
	const bool bAffectsForecastTier = DemolishRecord
		&& (bWasWeatherStation
			|| DemolishRecord->PieceId == ALDRadioTower::BuildPieceId
			|| DemolishRecord->PieceId == FName(TEXT("Generator")));
	Pieces.RemoveAll([&Id](const FLDPlacedBuildRecord& P) { return P.Id == Id; });
	DestroyActorFor(Id);
	if (bAffectsForecastTier)
	{
		RefreshWeatherForecastTier();
	}
	if (ULDInventoryComponent* Inv = GetInventory()) Inv->GrantItems(Refund);
	RecalculateIntegrity(); // 连锁：失去支撑的坍塌
	SyncDefenseToStory(); // 拆除/连锁倒塌后防御等级随实际件数下降
	OnBuildChanged.Broadcast(Id, false);
	ULDSaveSubsystem::MarkDirty(GetWorld());
	return true;
}

bool ULDBuildingComponent::DamagePiece(FGuid Id, float Amount)
{
	FLDPlacedBuildRecord* Record = FindRecord(Id);
	if (!Record) return false;
	// 气象站承伤结算后须复查运行状态并重新注入档位（跌破
	// 破损线传感失效、被打塌退回粗略；无 Tick 不自查）。
	// 先抓活 Actor 指针，记录移除后指针仍指向待销毁 Actor
	// 只作判定用、不再读其状态。
	const TWeakObjectPtr<ALDBuildPiece>* DamageSpawned = SpawnedActors.Find(Id);
	ALDWeatherStation* DamagedStation = Cast<ALDWeatherStation>(
		DamageSpawned && DamageSpawned->IsValid() ? DamageSpawned->Get() : nullptr);
	// 信号塔承伤同理（跌破破损线注销电力停机、被打塌退回
	// 气象站单档）；发电机被打塌则塔断电，一并刷新档位
	ALDRadioTower* DamagedTower = Cast<ALDRadioTower>(
		DamageSpawned && DamageSpawned->IsValid() ? DamageSpawned->Get() : nullptr);
	const bool bDamagedGenerator = Record->PieceId == FName(TEXT("Generator"));
	// 以有效耐久为基数（陷阱自损已扣的 Actor 耐久不被记录旧值
	// 覆盖复活），再经写口同写记录+Actor
	SetPieceHealth(*Record, GetEffectiveHealth(*Record) - Amount);
	if (Record->Health <= 0.f)
	{
		Pieces.RemoveAll([&Id](const FLDPlacedBuildRecord& P) { return P.Id == Id; });
		DestroyActorFor(Id);
		OnPieceCollapsed.Broadcast(Id);
		RecalculateIntegrity();
		SyncDefenseToStory(); // 被打塌/连锁倒塌后防御等级随实际件数下降
		OnBuildChanged.Broadcast(Id, false);
	}
	else if (DamagedStation)
	{
		// 未打塌：刷状态灯、翻转广播（绑定的运行翻转处理
		// 会注入档位），下面再统一注入一次兜底无翻转情形
		DamagedStation->RefreshOperationalNow();
	}
	else if (DamagedTower)
	{
		DamagedTower->RefreshOperationalNow(); // 破损注销电力/刷灯/翻转广播
	}
	if (DamagedStation || DamagedTower || bDamagedGenerator)
	{
		RefreshWeatherForecastTier();
	}
	ULDSaveSubsystem::MarkDirty(GetWorld());
	return true;
}

bool ULDBuildingComponent::GetRepairCost(FGuid Id,
	TArray<FLDItemAmount>& OutCosts) const
{
	OutCosts.Reset();
	const FLDPlacedBuildRecord* Record = Pieces.FindByPredicate(
		[&Id](const FLDPlacedBuildRecord& P) { return P.Id == Id; });
	if (!Record) return false;
	const FLDBuildPieceDef* Def = FindDef(Record->PieceId);
	if (!Def || Def->MaxHealth <= 0.f) return false;
	// 有效耐久算缺口：陷阱自损后记录镜像即使未跟上，造价也按
	// Actor 实际耐久走；满血时 ComputeRepairCosts 给空造价。
	// 防御三件套+探照灯+太阳能板缺口按增益抬升后上限算，与 RepairPiece 修理
	// 目标同口径（基础上限以上的缺口也有造价，不修一半）。
	const TWeakObjectPtr<ALDBuildPiece>* Spawned = SpawnedActors.Find(Id);
	const ALDBuildPiece* LiveActor = Spawned && Spawned->IsValid()
		? Spawned->Get() : nullptr;
	// 修理上限取防御增益上限与档位上限较大者（结构件走档位
	// 上限、防御件走增益上限、木质结构件恒等基础上限旧口径）
	const float RepairCeiling = FMath::Max(
		LDDefenseRepairCeiling(*Def, LiveActor,
			GetDurabilityCeiling(*Def, Record->UpgradeTier)),
		Def->MaxHealth * UpgradeTierHealthMultiplier(Record->UpgradeTier));
	// 材料基准含累计升级投入（原表未折扣，与既有修理造价不
	// 吃熟练度折扣口径一致）：石墙修起来耗 Stone、加固墙耗
	// Scrap，不拿木板白修升级件。
	TArray<FLDItemAmount> Basis = Def->Costs;
	if (Record->UpgradeTier >= ELDBuildUpgradeTier::Stone)
	{
		Basis.Append(RawUpgradeCosts(Def->SnapType, ELDBuildUpgradeTier::Wood));
	}
	if (Record->UpgradeTier >= ELDBuildUpgradeTier::Reinforced)
	{
		Basis.Append(RawUpgradeCosts(Def->SnapType, ELDBuildUpgradeTier::Stone));
	}
	ComputeRepairCostsFromBasis(RepairCeiling,
		GetEffectiveHealth(*Record), LDMergeItemAmounts(Basis), OutCosts);
	return true;
}

bool ULDBuildingComponent::FindNearestPiece(const FVector& Location,
	float MaxDistance, FGuid& OutId, float& OutDistance) const
{
	OutId = FGuid();
	OutDistance = MaxDistance;
	bool bFound = false;
	for (const FLDPlacedBuildRecord& P : Pieces)
	{
		// 水平距离：记录点在地面、玩家原点在胶囊中心，含 Z 会系统性偏大
		const float Dist = FVector::Dist2D(Location, P.Transform.GetLocation());
		if (Dist <= OutDistance)
		{
			OutDistance = Dist;
			OutId = P.Id;
			bFound = true;
		}
	}
	return bFound;
}

bool ULDBuildingComponent::GetRecordCopy(FGuid Id,
	FLDPlacedBuildRecord& OutRecord) const
{
	const FLDPlacedBuildRecord* Found = Pieces.FindByPredicate(
		[&Id](const FLDPlacedBuildRecord& P) { return P.Id == Id; });
	if (!Found) return false;
	OutRecord = *Found;
	OutRecord.Health = GetEffectiveHealth(*Found); // UI 耐久%按权威源
	return true;
}

bool ULDBuildingComponent::RepairPiece(FGuid Id)
{
	FLDPlacedBuildRecord* Record = FindRecord(Id);
	if (!Record) return false;
	const FLDBuildPieceDef* Def = FindDef(Record->PieceId);
	if (!Def) return false;
	// 修理目标 = 增益抬升后上限（防御三件套+探照灯+太阳能板；其他构件恒等
	// 构件表上限）：已修到基础上限以上、未满增益上限时仍可
	// 继续修满，不把增益修没。造价 GetRepairCost 同口径。
	const TWeakObjectPtr<ALDBuildPiece>* Spawned = SpawnedActors.Find(Id);
	const ALDBuildPiece* LiveActor = Spawned && Spawned->IsValid()
		? Spawned->Get() : nullptr;
	const float RepairCeiling = FMath::Max(
		LDDefenseRepairCeiling(*Def, LiveActor,
			GetDurabilityCeiling(*Def, Record->UpgradeTier)),
		Def->MaxHealth * UpgradeTierHealthMultiplier(Record->UpgradeTier));
	if (GetEffectiveHealth(*Record) >= RepairCeiling) return false;
	TArray<FLDItemAmount> Costs;
	if (!GetRepairCost(Id, Costs)) return false;
	// 造价为空只会是构件表没配 Costs（ValidatePieceDefs 已警告）：
	// 不免费回满，按失败返回，UI 走 PlayUIError
	if (Costs.IsEmpty()) return false;
	ULDInventoryComponent* Inv = GetInventory();
	if (!Inv || !Inv->ConsumeItems(Costs)) return false; // 材料不足不修理
	SetPieceHealth(*Record, RepairCeiling); // 记录+Actor 同回满（增益上限），陷阱尖刺升起
	// 地窖修理后立即复查保鲜生效/窖盖状态色（仿温室修理
	// 后 RefreshShelterNow；预置座 RepairCellar 内部已复查，
	// 自建座走本路只同步耐久、须在此补通知）
	if (ALDRootCellar* Cellar = Cast<ALDRootCellar>(
		Spawned && Spawned->IsValid() ? Spawned->Get() : nullptr))
	{
		Cellar->RefreshPreservationNow();
	}
	// 气象站修理后立即复查运行状态并重新注入预报档位
	// （建造面板修理走本路只同步耐久、不通知气象站；无
	// Tick 不自查，不调状态灯/档位会滞后，口径同地窖上行）
	if (ALDWeatherStation* Station = Cast<ALDWeatherStation>(
		Spawned && Spawned->IsValid() ? Spawned->Get() : nullptr))
	{
		Station->RefreshOperationalNow();
		RefreshWeatherForecastTier();
	}
	// 信号塔修理后立即复查并重新注入档位（SetPieceHealth
	// 的 SyncDurability 已注册电力/翻转广播，此处幂等兜底
	// 确保双完好 Precise 不滞后，同气象站上行）
	if (ALDRadioTower* Tower = Cast<ALDRadioTower>(
		Spawned && Spawned->IsValid() ? Spawned->Get() : nullptr))
	{
		Tower->RefreshOperationalNow();
		RefreshWeatherForecastTier();
	}
	// 土窑/熏肉架修理后立即复查暂停（面板修理走本路，
	// SetPieceHealth 已 RefreshPauseState，此处幂等兜底确
	// 保闷烧/熏制判定不滞后，口径同地窖上行）
	if (ALDKiln* Kiln = Cast<ALDKiln>(
		Spawned && Spawned->IsValid() ? Spawned->Get() : nullptr))
	{
		Kiln->RefreshPauseState();
	}
	if (ALDSmokehouse* Smokehouse = Cast<ALDSmokehouse>(
		Spawned && Spawned->IsValid() ? Spawned->Get() : nullptr))
	{
		Smokehouse->RefreshPauseState();
	}
	// 织布机修理后立即复查暂停（同上土窑/熏肉架口径）
	if (ALDLoom* Loom = Cast<ALDLoom>(
		Spawned && Spawned->IsValid() ? Spawned->Get() : nullptr))
	{
		Loom->RefreshPauseState();
	}
	// 捕鱼笼/制盐盘修理后立即复查暂停、储水罐修理后立
	// 即停漏（同上织布机口径，面板修理幂等兜底）
	if (ALDFishTrap* FishTrap = Cast<ALDFishTrap>(
		Spawned && Spawned->IsValid() ? Spawned->Get() : nullptr))
	{
		FishTrap->RefreshPauseState();
	}
	if (ALDSaltPan* SaltPan = Cast<ALDSaltPan>(
		Spawned && Spawned->IsValid() ? Spawned->Get() : nullptr))
	{
		SaltPan->RefreshPauseState();
	}
	if (ALDWaterTank* WaterTank = Cast<ALDWaterTank>(
		Spawned && Spawned->IsValid() ? Spawned->Get() : nullptr))
	{
		WaterTank->RefreshLeakState();
	}
	// 奶酪压制架/玻璃工坊修理后立即复查暂停（同上织布机
	// 口径，面板修理幂等兜底；稻草人经 SetPieceHealth 的
	// SyncDurability 已翻转破损态，不另加钩子）
	if (ALDCheesePress* CheesePress = Cast<ALDCheesePress>(
		Spawned && Spawned->IsValid() ? Spawned->Get() : nullptr))
	{
		CheesePress->RefreshPauseState();
	}
	if (ALDGlassworks* Glassworks = Cast<ALDGlassworks>(
		Spawned && Spawned->IsValid() ? Spawned->Get() : nullptr))
	{
		Glassworks->RefreshPauseState();
	}
	// 石磨磨坊/榨油坊修理后立即复查暂停（同上奶酪压制架
	// 口径，面板修理幂等兜底）
	if (ALDMill* Mill = Cast<ALDMill>(
		Spawned && Spawned->IsValid() ? Spawned->Get() : nullptr))
	{
		Mill->RefreshPauseState();
	}
	if (ALDOilPress* OilPress = Cast<ALDOilPress>(
		Spawned && Spawned->IsValid() ? Spawned->Get() : nullptr))
	{
		OilPress->RefreshPauseState();
	}
	if (ALDPottery* Pottery = Cast<ALDPottery>(
		Spawned && Spawned->IsValid() ? Spawned->Get() : nullptr))
	{
		Pottery->RefreshPauseState();
	}
	if (ALDClayPot* ClayPot = Cast<ALDClayPot>(
		Spawned && Spawned->IsValid() ? Spawned->Get() : nullptr))
	{
		ClayPot->RefreshPauseState();
	}
	if (ALDDyeVat* DyeVat = Cast<ALDDyeVat>(
		Spawned && Spawned->IsValid() ? Spawned->Get() : nullptr))
	{
		DyeVat->RefreshPauseState();
	}
	if (ALDStill* Still = Cast<ALDStill>(
		Spawned && Spawned->IsValid() ? Spawned->Get() : nullptr))
	{
		Still->RefreshPauseState();
	}
	ULDSaveSubsystem::MarkDirty(GetWorld());
	return true;
}

bool ULDBuildingComponent::RepairActorPiece(ALDBuildPiece* Actor, FName PieceId)
{
	if (!Actor) return false;
	FGuid Id;
	if (FindIdForActor(Actor, Id))
	{
		return RepairPiece(Id); // 自建件：造价/扣料/回满同面板路
	}
	// 关卡预置件无建造记录：按 PieceId 构件定义同一造价公式
	// 扣背包材料，回满耐久（同灌溉塔预置座口径）
	const FLDBuildPieceDef* Def = FindDef(PieceId);
	ULDInventoryComponent* Inv = GetInventory();
	if (!Def || !Inv || Actor->Health >= Actor->MaxHealth) return false;
	TArray<FLDItemAmount> Costs;
	FLDBuildPieceDef CeilingDef = *Def;
	CeilingDef.MaxHealth = FMath::Max(Def->MaxHealth, Actor->MaxHealth);
	ComputeRepairCosts(CeilingDef, Actor->Health, Costs);
	// 造价表为空（配表问题）时不免费修理，按失败处理
	if (Costs.IsEmpty() || !Inv->ConsumeItems(Costs)) return false;
	Actor->Health = Actor->MaxHealth;
	ULDSaveSubsystem::MarkDirty(GetWorld());
	return true;
}

int32 ULDBuildingComponent::RecalculateIntegrity()
{
	int32 TotalCollapsed = 0;
	bool bChanged = true;
	while (bChanged)
	{
		bChanged = false;
		// BFS：地基为源（跳数0），相邻结构件 +1；Prop 不参与、完整性恒1
		TMap<FGuid, int32> Hops;
		TArray<FGuid> Frontier;
		for (const FLDPlacedBuildRecord& P : Pieces)
		{
			const FLDBuildPieceDef* Def = FindDef(P.PieceId);
			if (Def && Def->SnapType == ELDBuildSnapType::Foundation)
			{
				Hops.Add(P.Id, 0);
				Frontier.Add(P.Id);
			}
		}
		for (int32 Head = 0; Head < Frontier.Num(); ++Head)
		{
			const FLDPlacedBuildRecord* Cur = FindRecord(Frontier[Head]);
			if (!Cur) continue;
			const int32 CurHops = Hops[Frontier[Head]];
			if (CurHops >= MaxSupportHops) continue;
			for (const FLDPlacedBuildRecord& P : Pieces)
			{
				if (Hops.Contains(P.Id)) continue;
				const FLDBuildPieceDef* Def = FindDef(P.PieceId);
				if (!Def || Def->SnapType == ELDBuildSnapType::Prop) continue;
				const FVector D = P.Transform.GetLocation() - Cur->Transform.GetLocation();
				if (FMath::Abs(D.X) <= GridSize && FMath::Abs(D.Y) <= GridSize
					&& FMath::Abs(D.Z) <= GridSize)
				{
					Hops.Add(P.Id, CurHops + 1);
					Frontier.Add(P.Id);
				}
			}
		}
		// 无支撑结构件坍塌；有支撑的按跳数给完整性
		TArray<FGuid> ToCollapse;
		for (FLDPlacedBuildRecord& P : Pieces)
		{
			const FLDBuildPieceDef* Def = FindDef(P.PieceId);
			if (!Def || Def->SnapType == ELDBuildSnapType::Prop)
			{
				P.Integrity = 1.f;
				continue;
			}
			if (const int32* H = Hops.Find(P.Id))
			{
				P.Integrity = 1.f - 0.5f * (static_cast<float>(*H) / FMath::Max(1, MaxSupportHops));
			}
			else
			{
				ToCollapse.Add(P.Id);
			}
		}
		for (const FGuid& Id : ToCollapse)
		{
			Pieces.RemoveAll([&Id](const FLDPlacedBuildRecord& P) { return P.Id == Id; });
			DestroyActorFor(Id);
			OnPieceCollapsed.Broadcast(Id);
			++TotalCollapsed;
			bChanged = true; // 坍塌后可能连锁，重新 BFS
		}
	}
	return TotalCollapsed;
}

ALDBuildPiece* ULDBuildingComponent::SpawnActorFor(const FLDPlacedBuildRecord& Record,
	const FLDBuildPieceDef& Def)
{
	UWorld* World = GetWorld();
	if (!World) return nullptr;
	// PieceClass 未填/失效兜底基类（ResolvePieceClass 打一次日志），
	// 不再只记数据不生成实体——玩家花了材料必须看得见构件。
	UClass* Cls = ResolvePieceClass(Record.PieceId, Def);
	FActorSpawnParameters Params;
	Params.SpawnCollisionHandlingOverride =
		ESpawnActorCollisionHandlingMethod::AlwaysSpawn; // 位置已由吸附/重叠检查保证
	ALDBuildPiece* Actor = World->SpawnActor<ALDBuildPiece>(
		Cls, Record.Transform.GetLocation(), Record.Transform.Rotator(), Params);
	if (Actor)
	{
		if (!Actor->HasMesh())
		{
			// 蓝图子类没指定网格/基类兜底：占位盒按类型尺寸，带碰撞可站可挡
			Actor->ApplyBoxPlaceholder(PlaceholderSizeFor(Def.SnapType));
		}
		// 防御三件套+探照灯+太阳能板+蓄电池组走 SyncDurability 落耐久并抬升 MaxHealth：
		// 新建时上限 = 当前熟练度上限（与 Record.Health 同
		// 口径，增益不被钳回构造上限）；读档重生时熟练度可能
		// 尚未恢复、上限先抬到记录耐久，随后存档 ImportState
		// 再按存档 MaxDurability 抬到增益上限。其他构件直写。
		if (ALDSpikeTrap* Trap = Cast<ALDSpikeTrap>(Actor))
		{
			Trap->SyncDurability(Record.Health, GetDurabilityCeiling(Def));
		}
		else if (ALDElectricFence* Fence = Cast<ALDElectricFence>(Actor))
		{
			Fence->SyncDurability(Record.Health, GetDurabilityCeiling(Def));
		}
		else if (ALDAutoTurret* Turret = Cast<ALDAutoTurret>(Actor))
		{
			Turret->SyncDurability(Record.Health, GetDurabilityCeiling(Def));
		}
		else if (ALDSearchlight* Searchlight = Cast<ALDSearchlight>(Actor))
		{
			Searchlight->SyncDurability(Record.Health, GetDurabilityCeiling(Def));
		}
		else if (ALDSolarPanel* SolarPanel = Cast<ALDSolarPanel>(Actor))
		{
			SolarPanel->SyncDurability(Record.Health, GetDurabilityCeiling(Def));
		}
		else if (ALDBatteryBank* BatteryBank = Cast<ALDBatteryBank>(Actor))
		{
			BatteryBank->SyncDurability(Record.Health, GetDurabilityCeiling(Def));
		}
		else if (ALDIrrigation* Irrigation = Cast<ALDIrrigation>(Actor))
		{
			Irrigation->SyncDurability(Record.Health, GetDurabilityCeiling(Def));
		}
		else if (ALDRadioTower* RadioTower = Cast<ALDRadioTower>(Actor))
		{
			// 记录耐久同步并复查电力注册：破损座重生不占账面、
			// 完好座立即并网（BeginPlay 时耐久未同步，此处纠正）
			RadioTower->SyncDurability(Record.Health, GetDurabilityCeiling(Def));
		}
		else if (ALDSnareTrap* SnareTrap = Cast<ALDSnareTrap>(Actor))
		{
			SnareTrap->SyncDurability(Record.Health, GetDurabilityCeiling(Def));
		}
		else if (ALDWindTurbine* WindTurbine = Cast<ALDWindTurbine>(Actor))
		{
			WindTurbine->SyncDurability(Record.Health, GetDurabilityCeiling(Def));
		}
		else if (ALDScarecrow* Scarecrow = Cast<ALDScarecrow>(Actor))
		{
			Scarecrow->SyncDurability(Record.Health, GetDurabilityCeiling(Def));
		}
		else if (ALDWatchtowerBuildPiece* TowerPiece = Cast<ALDWatchtowerBuildPiece>(Actor))
		{
			// 包装件 BeginPlay 已生成塔本体，此处把记录耐久
			// （含熟练度上限）同步进包装件+塔本体，残血塔
			// 不以满血警戒、损坏塔不误报
			TowerPiece->SyncDurability(Record.Health, GetDurabilityCeiling(Def));
		}
		else
		{
			Actor->Health = Record.Health;
			if (Def.SnapType != ELDBuildSnapType::Prop)
			{
				// 结构件上限按档位（木质恒等构件表上限）；外观
				// 石质/加固色调在生成时一次套上，读档重建同路
				Actor->MaxHealth = Def.MaxHealth
					* UpgradeTierHealthMultiplier(Record.UpgradeTier);
				const float HealthFrac = Actor->MaxHealth > 0.f
					? FMath::Clamp(Record.Health / Actor->MaxHealth, 0.f, 1.f)
					: 1.f;
				Actor->ApplyUpgradeTierVisual(
					static_cast<int32>(Record.UpgradeTier), HealthFrac);
			}
		}
		SpawnedActors.Add(Record.Id, Actor);
		// 自建尖刺：绑耐久镜像+交互修理委托（放置/读档重生都走
		// 这里；读档后 SaveSubsystem ImportState 恢复耐久再经
		// MirrorActorHealth 对齐记录镜像）
		BindSpikeTrap(Cast<ALDSpikeTrap>(Actor));
		// 自建捕兽陷阱：绑放饵/修理/收获/耐久镜像（放置/读档
		// 重生都走这里，AddUnique 去重；触发 Toast 由 HUD 绑
		// OnTrapTriggered，流式补绑定时器兜底自建座）
		BindSnareTrap(Cast<ALDSnareTrap>(Actor));
		// 自建电网围栏：绑耐久镜像+交互修理委托并立即找最近
		// 发电机接线（放置/读档重生都走这里，Bind 内 AddUnique
		// 去重、防重复绑定；找不到靠围栏自身 5 秒重试，见
		// LDElectricFence，先建围栏后建发电机也能自动接上）。
		// 关卡预置段由 BeginPlay 扫描绑，不经此处。
		if (ALDElectricFence* Fence = Cast<ALDElectricFence>(Actor))
		{
			BindElectricFence(Fence);
			Fence->TryLinkToNearestGenerator();
		}
		// 自建自动弩塔：绑耐久镜像+交互修理+装填委托并立即找
		// 最近发电机接线（放置/读档重生都走这里，Bind 内
		// AddUnique 去重、防重复绑定；找不到靠弩塔自身 5 秒
		// 重试，见 LDAutoTurret）。关卡预置塔由 BeginPlay
		// 扫描绑，不经此处。
		if (ALDAutoTurret* Turret = Cast<ALDAutoTurret>(Actor))
		{
			BindAutoTurret(Turret);
			Turret->TryLinkToNearestGenerator();
		}
		// 自建发电机：绑噪音引怪委托到 SpawnDirector（放置/
		// 读档重生都走这里，BindGeneratorNoise 内 AddUnique
		// 去重、防重复绑定）。关卡预置机由 SpawnDirector 自身
		// BeginPlay 扫描绑；无导演时跳过（噪音只是接口，不
		// 影响供电）。发电机状态存档由 SaveSubsystem 存/读时
		// 全图扫描 ALDGenerator 覆盖自建机，此处无需镜像。
		// 后建发电机时已放置的围栏/弩塔/探照灯靠各自 5 秒
		// 重试接线，不在此反向扫描用电件。
		if (ALDGenerator* Generator = Cast<ALDGenerator>(Actor))
		{
			if (ALDSpawnDirector* Director = Cast<ALDSpawnDirector>(
				UGameplayStatics::GetActorOfClass(World,
					ALDSpawnDirector::StaticClass())))
			{
				Director->BindGeneratorNoise(Generator);
			}
		}
		// 自建探照灯：绑修理+损坏镜像并立即找最近发电机接线
		// （放置/读档重生都走这里，AddUnique 去重；找不到靠
		// 探照灯 5 秒重试，见 LDSearchlight）
		if (ALDSearchlight* Searchlight = Cast<ALDSearchlight>(Actor))
		{
			BindSearchlight(Searchlight);
			Searchlight->TryLinkToNearestGenerator();
		}
		// 自建温室：绑交互修理委托（放置/读档重生都走这里，
		// AddUnique 去重、防重复绑定；关卡预置座由 BeginPlay
		// 扫描绑）。庇护登记虽由温室 BeginPlay 自扫，但那时
		// 耐久还是构造满值、记录耐久在此后才同步：残血/破损
		// 座重生后立即按真实耐久复查，不留误登记窗口。
		if (ALDGreenhouse* Greenhouse = Cast<ALDGreenhouse>(Actor))
		{
			BindGreenhouse(Greenhouse);
			Greenhouse->RefreshShelterNow();
		}
		// 自建气象站：绑交互修理+运行翻转委托（放置/读档
		// 重生都走这里，AddUnique 去重、防重复绑定；关卡
		// 预置座由 BeginPlay 扫描绑）。记录耐久在此前已
		// 同步：残血/破损座重生后立即按真实耐久复查状态
		// 灯与翻转广播，不留满血误报窗口（口径同温室上行）；
		// 档位最终注入在建成/读档恢复时点统一做。
		if (ALDWeatherStation* Station = Cast<ALDWeatherStation>(Actor))
		{
			BindWeatherStation(Station);
			Station->RefreshOperationalNow();
		}
		// 自建信号塔：绑交互修理+运行翻转委托（放置/读档
		// 重生都走这里，AddUnique 去重）；记录耐久已同步，
		// 立即复查电力注册与状态灯，档位注入在建成/读档
		// 恢复时点统一做（同气象站上行）
		if (ALDRadioTower* Tower = Cast<ALDRadioTower>(Actor))
		{
			BindRadioTower(Tower);
			Tower->RefreshOperationalNow();
		}
		// 自建太阳能板：绑修理+损坏镜像并立即并网最近发电机
		// （放置/读档重生都走这里，AddUnique 去重、防重复绑
		// 定；找不到靠板体 0.2Hz 检查重试，先建板后建发电机
		// 也能自动并网）。记录耐久在此前已同步：残血/破损块
		// 出力按真实耐久进账，不留满血误报窗口。关卡预置块
		// 由 BeginPlay 扫描绑，不经此处。
		if (ALDSolarPanel* SolarPanel = Cast<ALDSolarPanel>(Actor))
		{
			BindSolarPanel(SolarPanel);
			SolarPanel->RefreshOutputNow();
			SolarPanel->TryLinkToNearestGenerator();
		}
		// 自建蓄电池组：绑修理+损坏镜像并立即并网最近发电
		// 机（放置/读档重生都走这里，AddUnique 去重、防重复
		// 绑定；找不到靠柜体 0.2Hz 检查重试，先建柜后建发电
		// 机也能自动并网）。记录耐久在此前已同步：残血/破损
		// 座充放率按真实耐久结算，不留满血误报窗口。关卡预
		// 置座由 BeginPlay 扫描绑，不经此处。
		if (ALDBatteryBank* BatteryBank = Cast<ALDBatteryBank>(Actor))
		{
			BindBatteryBank(BatteryBank);
			BatteryBank->RefreshLinkNow();
			BatteryBank->TryLinkToNearestGenerator();
		}
		// 自建灌溉塔：绑修理+损坏镜像并立即复查覆盖/滴灌
		// （放置/读档重生都走这里，AddUnique 去重、防重复绑
		// 定；电力只在滴灌会话中注册，待机不占账）。记录耐
		// 久在此前已同步：残血/破损座不误灌。关卡预置座由
		// BeginPlay 扫描绑，不经此处。
		if (ALDIrrigation* Irrigation = Cast<ALDIrrigation>(Actor))
		{
			BindIrrigation(Irrigation);
			Irrigation->RefreshIrrigationNow();
		}
		// 自建蜂箱：绑收获/安家/被蛰委托到主角（放置/读档
		// 重生都走这里，AddUnique 去重；野蜂群安家发生在玩
		// 家不在跟前时也要 Toast，不能等第一次 Interact 才
		// 绑）。关卡预置箱由主角 BeginPlay 扫描绑，不经此处。
		if (ALDBeehive* Beehive = Cast<ALDBeehive>(Actor))
		{
			if (ALDPlayerCharacter* Player = Cast<ALDPlayerCharacter>(GetOwner()))
			{
				Player->BindBeehiveDelegates(Beehive);
			}
		}
		// 自建烛台：绑交互/点燃变化委托到主角（放置/读档重生
		// 都走这里，AddUnique 去重；点燃变化要即时刷新光源吸
		// 引暴露，不能等第一次 Interact 才绑）。关卡预置台由
		// 主角 BeginPlay 扫描绑，不经此处。
		if (ALDCandleStand* CandleStand = Cast<ALDCandleStand>(Actor))
		{
			if (ALDPlayerCharacter* Player = Cast<ALDPlayerCharacter>(GetOwner()))
			{
				Player->BindCandleStandDelegates(CandleStand);
			}
		}
		// 自建鞣皮架：绑交互请求委托到主角（同烛台口径）。
		if (ALDTanningRack* TanningRack = Cast<ALDTanningRack>(Actor))
		{
			if (ALDPlayerCharacter* Player = Cast<ALDPlayerCharacter>(GetOwner()))
			{
				Player->BindTanningRackDelegates(TanningRack);
			}
		}
		// 自建风力发电机：绑损坏镜像（本组件）+开关/修理分
		// 发委托到主角，并立即现算出力尝试并网最近发电机
		// （放置/读档重生都走这里，AddUnique 去重；找不到靠
		// 风机 0.2Hz 检查重试，先建风机后建发电机也能自动并
		// 网）。记录耐久在此前已同步，破损机出力 0 不误报。
		// 关卡预置机由 BeginPlay 扫描+主角扫描绑，不经此处。
		if (ALDWindTurbine* WindTurbine = Cast<ALDWindTurbine>(Actor))
		{
			BindWindTurbine(WindTurbine);
			if (ALDPlayerCharacter* Player = Cast<ALDPlayerCharacter>(GetOwner()))
			{
				Player->BindWindTurbineDelegates(WindTurbine);
			}
			WindTurbine->RefreshOutputNow();
			WindTurbine->TryLinkToNearestGenerator();
		}
		// 自建土窑：绑交互请求委托到主角（同鞣皮架口径）。
		if (ALDKiln* Kiln = Cast<ALDKiln>(Actor))
		{
			if (ALDPlayerCharacter* Player = Cast<ALDPlayerCharacter>(GetOwner()))
			{
				Player->BindKilnDelegates(Kiln);
			}
		}
		// 自建熏肉架：绑交互请求委托到主角（同鞣皮架口径）。
		if (ALDSmokehouse* Smokehouse = Cast<ALDSmokehouse>(Actor))
		{
			if (ALDPlayerCharacter* Player = Cast<ALDPlayerCharacter>(GetOwner()))
			{
				Player->BindSmokehouseDelegates(Smokehouse);
			}
		}
		// 自建稻草人：绑破损翻转耐久镜像（放置/读档重生都走
		// 这里，AddUnique 去重；关卡预置座由 BeginPlay 扫描
		// 绑）。交互开关/破损修理分发在主角侧，不在此绑修
		// 理委托防双扣料（修理扣 RepairCosts 走主角）。
		BindScarecrow(Cast<ALDScarecrow>(Actor));
		// 自建绊索是运行时后生成的，HUD 扫描绑定扫不到：生成后
		// 立即补绑警报 Toast（放置/读档重生都走这里，AddUnique
		// 去重；HUD 未就绪时跳过，警报声仍由绊索自身负责）。
		if (Cast<ALDTripwireAlarm>(Actor))
		{
			if (APlayerController* PC = World->GetFirstPlayerController())
			{
				if (ALDHUD* HUD = Cast<ALDHUD>(PC->GetHUD()))
				{
					if (HUD->TouchHUD)
					{
						HUD->TouchHUD->RefreshTripwireAlarmBindings();
					}
				}
			}
		}
		// 自建瞭望塔同口径：塔本体是包装件运行时生成的，HUD
		// 扫描绑定扫不到，生成后立即补绑警报 Toast（放置/读档
		// 重生都走这里，AddUnique 去重；HUD 未就绪时跳过，
		// 流式补绑时器兜底，警钟声仍由塔自身负责）。
		if (Cast<ALDWatchtowerBuildPiece>(Actor))
		{
			if (APlayerController* PC = World->GetFirstPlayerController())
			{
				if (ALDHUD* HUD = Cast<ALDHUD>(PC->GetHUD()))
				{
					if (HUD->TouchHUD)
					{
						HUD->TouchHUD->RefreshWatchtowerBindings();
					}
				}
			}
		}
	}
	return Actor;
}

// ---- ghost 放置预览 ----

bool ULDBuildingComponent::EnsureGhostMaterial()
{
	if (bGhostMaterialResolved)
	{
		return GhostMaterial != nullptr;
	}
	bGhostMaterialResolved = true; // 只解析一次：失败不重试、不刷日志
	// 优先半透明父材质，其次合法实例作父级（参数同为 GhostColor/
	// Opacity，动态材质覆盖改色）。LoadSynchronous 只发生在首次进
	// 放置模式，资产小且之后进引擎缓存，不在每帧/0.1s 更新路径上。
	UMaterialInterface* Parent = GhostParentMaterial.LoadSynchronous();
	if (!Parent)
	{
		Parent = GhostValidInstanceMaterial.LoadSynchronous();
	}
	if (Parent)
	{
		GhostMaterial = UMaterialInstanceDynamic::Create(Parent, this);
		bGhostTranslucent = GhostMaterial != nullptr;
		if (bGhostTranslucent)
		{
			UE_LOG(LogTemp, Log,
				TEXT("[LastDawn][Build] ghost 半透明材质已加载：%s"),
				*Parent->GetPathName());
			return true;
		}
	}
	// 回退：引擎 BasicShapeMaterial 实色预览（Color 参数染苔绿/锈红，
	// alpha 不生效）。多半是编辑器还没跑 create_ghost_material.py
	// 或资产没打进包——预览照常可用，合法性一眼可辨，不崩。
	UE_LOG(LogTemp, Warning,
		TEXT("[LastDawn][Build] ghost 半透明材质未加载（%s），回退实色预览；"
			 "请在编辑器跑 Tools/EditorScripts/create_ghost_material.py 并确认资产进包"),
		*GhostParentMaterial.ToSoftObjectPath().ToString());
	if (UMaterialInterface* Fallback = LoadObject<UMaterialInterface>(
		nullptr, TEXT("/Engine/BasicShapes/BasicShapeMaterial.BasicShapeMaterial")))
	{
		GhostMaterial = UMaterialInstanceDynamic::Create(Fallback, this);
	}
	else
	{
		UE_LOG(LogTemp, Warning,
			TEXT("[LastDawn][Build] ghost 回退父材质也载入失败，预览保留原材质（无绿/红）"));
	}
	bGhostTranslucent = false;
	return GhostMaterial != nullptr;
}

bool ULDBuildingComponent::EnsureGhostActor()
{
	if (GhostActor)
	{
		return true;
	}
	UWorld* World = GetWorld();
	if (!World)
	{
		return false;
	}
	FActorSpawnParameters Params;
	Params.SpawnCollisionHandlingOverride =
		ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
	// 全程只 Spawn 这一次：之后换构件只换网格、移动只改 Transform，
	// 退出放置只隐藏（手机口径：不每帧/每次进放置 Spawn）。
	GhostActor = World->SpawnActor<ALDBuildPiece>(
		ALDBuildPiece::StaticClass(), FVector::ZeroVector, FRotator::ZeroRotator, Params);
	if (!GhostActor)
	{
		return false;
	}
	EnsureGhostMaterial(); // 半透明父材质优先，加载不到实色回退（只解析一次）
	GhostActor->SetPreviewAppearance(GhostMaterial.Get());
	GhostActor->SetActorHiddenInGame(true);
	return true;
}

void ULDBuildingComponent::ApplyGhostMesh(const FLDBuildPieceDef& Def)
{
	if (!GhostActor)
	{
		return;
	}
	UStaticMeshComponent* GhostMesh = GhostActor->GetMeshComponent();
	if (!GhostMesh)
	{
		return;
	}
	// 畜牧围栏是多件拼装型构件（包装件单网格恒隐藏、CDO 无
	// 网格）：ghost 按围栏本体共享布局表拼实形（栅栏+棚顶+
	// 食槽 14 件池化复用、无碰撞无阴影、同一 ghost 材质绿/
	// 红），不显示 Prop 占位盒。拼装失败（Cube 载不到）落到
	// 下面占位盒路径，预览不隐形。
	if (GhostPieceId == ALDLivestockPenBuildPiece::BuildPieceId() &&
		GhostActor->SetPreviewParts(
			ALDLivestockPen::GetPlaceholderPartLayouts(),
			GhostMaterial.Get()))
	{
		return;
	}
	// 瞭望塔同口径多件实形：按塔本体共享布局表拼四腿/平台/
	// 栏杆/斜顶/警钟（40+ 件池化复用、无碰撞无阴影、同一
	// ghost 材质绿/红），预览=实物形状；拼装失败落占位盒。
	if (GhostPieceId == ALDWatchtowerBuildPiece::BuildPieceId() &&
		GhostActor->SetPreviewParts(
			ALDWatchtower::GetPlaceholderPartLayouts(),
			GhostMaterial.Get()))
	{
		return;
	}
	// 太阳能板同口径多件实形：按板体共享布局表拼底板/支架/
	// 倾斜板面/电池条/接线盒（17 件池化复用、无碰撞无阴影、
	// 同一 ghost 材质绿/红），预览=实物形状；拼装失败落占位盒。
	if (GhostPieceId == ALDSolarPanel::BuildPieceId &&
		GhostActor->SetPreviewParts(
			ALDSolarPanel::GetPlaceholderPartLayouts(),
			GhostMaterial.Get()))
	{
		return;
	}
	// 蓄电池组同口径多件实形：按柜体共享布局表拼底座/铁
	// 柜/柜门/散热栅/指示条/端子（16 件池化复用、无碰撞
	// 无阴影、同一 ghost 材质绿/红），预览=实物形状；拼装
	// 失败落占位盒。
	if (GhostPieceId == ALDBatteryBank::BuildPieceId &&
		GhostActor->SetPreviewParts(
			ALDBatteryBank::GetPlaceholderPartLayouts(),
			GhostMaterial.Get()))
	{
		return;
	}
	// 堆肥箱同口径多件实形：按箱体共享布局表拼台板/角柱/
	// 板条/箱盖/取肥门（池化复用、无碰撞无阴影、同一
	// ghost 材质绿/红），预览=实物形状；拼装失败落占位盒。
	if (GhostPieceId == ALDCompostBin::BuildPieceId &&
		GhostActor->SetPreviewParts(
			ALDCompostBin::GetPlaceholderPartLayouts(),
			GhostMaterial.Get()))
	{
		return;
	}
	// 灌溉塔同口径多件实形：按塔体共享布局表拼底座/塔架/
	// 水箱/水泵/滴灌管/控制柱（池化复用、无碰撞无阴影、
	// 同一 ghost 材质绿/红），预览=实物形状；拼装失败落
	// 占位盒。
	if (GhostPieceId == ALDIrrigation::BuildPieceId &&
		GhostActor->SetPreviewParts(
			ALDIrrigation::GetPlaceholderPartLayouts(),
			GhostMaterial.Get()))
	{
		return;
	}
	// 蜂箱同口径多件实形：按叠层箱体共享布局表拼支架/底
	// 板/三层叠箱/箱盖/巢门/起降板（池化复用、无碰撞无
	// 阴影、同一 ghost 材质绿/红），预览=实物形状（蜂箱
	// 无 BuildPieceId 静态常量，行名与建造表 Beehive 一
	// 致）；拼装失败落占位盒。
	if (GhostPieceId == FName(TEXT("Beehive")) &&
		GhostActor->SetPreviewParts(
			ALDBeehive::GetPlaceholderPartLayouts(),
			GhostMaterial.Get()))
	{
		return;
	}
	// 烛台同口径多件实形：按台体共享布局表拼木座/立柱/蜡盘/
	// 蜡柱（池化复用、无碰撞无阴影、同一 ghost 材质绿/红），
	// 预览=实物空台形状；拼装失败落占位盒。
	if (GhostPieceId == FName(TEXT("CandleStand")) &&
		GhostActor->SetPreviewParts(
			ALDCandleStand::GetPlaceholderPartLayouts(),
			GhostMaterial.Get()))
	{
		return;
	}
	// 鞣皮架同口径多件实形：按架体共享布局表拼底座/支脚/立
	// 柱/横杆/底撑/鞣制槽（池化复用、无碰撞无阴影、同一
	// ghost 材质绿/红），预览=实物空架形状；拼装失败落占位盒。
	if (GhostPieceId == FName(TEXT("TanningRack")) &&
		GhostActor->SetPreviewParts(
			ALDTanningRack::GetPlaceholderPartLayouts(),
			GhostMaterial.Get()))
	{
		return;
	}
	// 风力发电机同口径多件实形：按塔体共享布局表拼底座/
	// 塔身/机舱/尾翼/三叶转子静止姿态（池化复用、无碰撞
	// 无阴影、同一 ghost 材质绿/红），预览=实物形状；拼装
	// 失败落占位盒。
	if (GhostPieceId == ALDWindTurbine::BuildPieceId &&
		GhostActor->SetPreviewParts(
			ALDWindTurbine::GetPlaceholderPartLayouts(),
			GhostMaterial.Get()))
	{
		return;
	}
	// 土窑同口径多件实形：按窑体共享布局表拼石基座/窑体/
	// 烟囱/窑口门楣（池化复用、无碰撞无阴影、同一 ghost
	// 材质绿/红），预览=实物空窑形状；拼装失败落占位盒。
	if (GhostPieceId == FName(TEXT("Kiln")) &&
		GhostActor->SetPreviewParts(
			ALDKiln::GetPlaceholderPartLayouts(),
			GhostMaterial.Get()))
	{
		return;
	}
	// 熏肉架同口径多件实形：按架体共享布局表拼石台板/立
	// 柱/横杆/斜屋顶/烟囱/火膛（池化复用、无碰撞无阴影、
	// 同一 ghost 材质绿/红），预览=实物空架形状；拼装失
	// 败落占位盒。
	if (GhostPieceId == FName(TEXT("Smokehouse")) &&
		GhostActor->SetPreviewParts(
			ALDSmokehouse::GetPlaceholderPartLayouts(),
			GhostMaterial.Get()))
	{
		return;
	}
	// 织布机同口径多件实形：按机体共享布局表拼木框/经
	// 线/梭杆/布卷（池化复用、无碰撞无阴影、同一 ghost
	// 材质绿/红），预览=实物空机形状；拼装失败落占位盒。
	if (GhostPieceId == FName(TEXT("Loom")) &&
		GhostActor->SetPreviewParts(
			ALDLoom::GetPlaceholderPartLayouts(),
			GhostMaterial.Get()))
	{
		return;
	}
	// 雨水收集器同口径多件实形：按桶体/集雨盘/双支腿共享
	// 布局表拼（池化复用、无碰撞无阴影、同一 ghost 材质
	// 绿/红；无水面，预览=空桶实放形状；收集器无
	// BuildPieceId 静态常量，行名与建造表 RainCollector
	// 一致）；拼装失败落占位盒。
	if (GhostPieceId == FName(TEXT("RainCollector")) &&
		GhostActor->SetPreviewParts(
			ALDRainCollector::GetPlaceholderPartLayouts(),
			GhostMaterial.Get()))
	{
		return;
	}
	// 捕鱼笼同口径多件实形：按编笼/浮标/绳索/木桩共享
	// 布局表拼（池化复用、无碰撞无阴影、同一 ghost 材
	// 质绿/红；无鱼堆/饵料块，预览=空笼实放形状；捕鱼
	// 笼无 BuildPieceId 静态常量，行名与建造表
	// FishTrap 一致）；拼装失败落占位盒。
	if (GhostPieceId == FName(TEXT("FishTrap")) &&
		GhostActor->SetPreviewParts(
			ALDFishTrap::GetPlaceholderPartLayouts(),
			GhostMaterial.Get()))
	{
		return;
	}
	// 制盐盘同口径多件实形：按浅盘/木架/盘沿/石墩共享
	// 布局表拼（无水面/盐面，预览=空盘实放形状；行名
	// 与建造表 SaltPan 一致）；拼装失败落占位盒。
	if (GhostPieceId == FName(TEXT("SaltPan")) &&
		GhostActor->SetPreviewParts(
			ALDSaltPan::GetPlaceholderPartLayouts(),
			GhostMaterial.Get()))
	{
		return;
	}
	// 储水罐同口径多件实形：按木台/支架/锈铁罐体/阀门
	// 共享布局表拼（无水位条/漏水渍，预览=空罐实放形
	// 状；行名与建造表 WaterTank 一致）；拼装失败落占
	// 位盒。
	if (GhostPieceId == FName(TEXT("WaterTank")) &&
		GhostActor->SetPreviewParts(
			ALDWaterTank::GetPlaceholderPartLayouts(),
			GhostMaterial.Get()))
	{
		return;
	}
	// 奶酪压制架同口径多件实形：按压床/立柱/棚顶/石墩共
	// 享布局表拼（无奶块/压板/成品堆，预览=空架实放形
	// 状；行名与建造表 CheesePress 一致）；拼装失败落占
	// 位盒。
	if (GhostPieceId == FName(TEXT("CheesePress")) &&
		GhostActor->SetPreviewParts(
			ALDCheesePress::GetPlaceholderPartLayouts(),
			GhostMaterial.Get()))
	{
		return;
	}
	// 玻璃工坊同口径多件实形：按熔炉膛/烟囱/吹管架共享
	// 布局表拼（无炉口熔体/烟件/罐堆，预览=空炉实放形
	// 状；行名与建造表 Glassworks 一致）；拼装失败落占
	// 位盒。
	if (GhostPieceId == FName(TEXT("Glassworks")) &&
		GhostActor->SetPreviewParts(
			ALDGlassworks::GetPlaceholderPartLayouts(),
			GhostMaterial.Get()))
	{
		return;
	}
	// 稻草人诱饵同口径多件实形：按十字木架/破布衣/草帽
	// 共享布局表拼（预览=完好启用实放形状；行名与建造表
	// Scarecrow 一致）；拼装失败落占位盒。
	if (GhostPieceId == FName(TEXT("Scarecrow")) &&
		GhostActor->SetPreviewParts(
			ALDScarecrow::GetPlaceholderPartLayouts(),
			GhostMaterial.Get()))
	{
		return;
	}
	// 石磨磨坊同口径多件实形：按磨台/立柱/棚顶/下磨盘/
	// 料斗框共享布局表拼（无上磨盘/麦堆/面粉堆，预览=空
	// 磨实放形状；行名与建造表 Mill 一致）；拼装失败落占
	// 位盒。
	if (GhostPieceId == FName(TEXT("Mill")) &&
		GhostActor->SetPreviewParts(
			ALDMill::GetPlaceholderPartLayouts(),
			GhostMaterial.Get()))
	{
		return;
	}
	// 榨油坊同口径多件实形：按石基座/木架/顶棚/压梁/螺
	// 杆/压盘/榨槽共享布局表拼（无油光面/成品油堆，预览
	// =空槽实放形状；行名与建造表 OilPress 一致）；拼装
	// 失败落占位盒。
	if (GhostPieceId == FName(TEXT("OilPress")) &&
		GhostActor->SetPreviewParts(
			ALDOilPress::GetPlaceholderPartLayouts(),
			GhostMaterial.Get()))
	{
		return;
	}
	// 陶器坊同口径多件实形：按石基座/两层陶窑膛/烟囱/晾
	// 坯架/架上晾坯罐共享布局表拼（无窑口黑洞面/窑火光/
	// 烟件/成品陶罐堆，预览=空窑实放形状；行名与建造表
	// Pottery 一致）；拼装失败落占位盒。
	if (GhostPieceId == FName(TEXT("Pottery")) &&
		GhostActor->SetPreviewParts(
			ALDPottery::GetPlaceholderPartLayouts(),
			GhostMaterial.Get()))
	{
		return;
	}
	// 陶罐同口径多件实形：石座/罐体共享布局表拼（预览=
	// 敞口空罐）；拼装失败落占位盒
	if (GhostPieceId == FName(TEXT("ClayPot")) &&
		GhostActor->SetPreviewParts(
			ALDClayPot::GetPlaceholderPartLayouts(),
			GhostMaterial.Get()))
	{
		return;
	}
	// 蚕架同口径多件实形：四立柱/四托盘/顶框四梁12件共享
	// 布局表拼（预览=空架）；拼装失败落占位盒
	if (GhostPieceId == FName(TEXT("SilkwormRack")) &&
		GhostActor->SetPreviewParts(
			ALDSilkwormRack::GetPlaceholderPartLayouts(),
			GhostMaterial.Get()))
	{
		return;
	}
	// 染坊同口径多件实形：石基座/两层缸体/缸沿/晾布架/染料
	// 桶共享布局表拼（预览=空缸，无染液无晾布）；失败落占位盒
	if (GhostPieceId == FName(TEXT("DyeVat")) &&
		GhostActor->SetPreviewParts(
			ALDDyeVat::GetPlaceholderPartLayouts(),
			GhostMaterial.Get()))
	{
		return;
	}
	// 蒸馏器同口径多件实形：石基座/灶膛/两层蒸馏锅/锅盖/
	// 冷凝管/冷却桶/支架/炭料箱共享布局表拼（预览=空器，
	// 无炉火无酒瓶堆）；失败落占位盒
	if (GhostPieceId == FName(TEXT("Still")) &&
		GhostActor->SetPreviewParts(
			ALDStill::GetPlaceholderPartLayouts(),
			GhostMaterial.Get()))
	{
		return;
	}
	// 信号塔同口径多件实形：石基座/塔架四腿/横撑/设备箱/
	// 桅杆/天线横杆/碟形天线共享布局表拼（预览=实物形状，
	// 无状态灯）；失败落占位盒
	if (GhostPieceId == ALDRadioTower::BuildPieceId &&
		GhostActor->SetPreviewParts(
			ALDRadioTower::GetPlaceholderPartLayouts(),
			GhostMaterial.Get()))
	{
		return;
	}
	// 切到其它构件：先退多件实形（隐藏池、恢复单网格），
	// 防围栏形残留叠显
	GhostActor->ClearPreviewParts();
	GhostMesh->SetVisibility(true);
	// 优先用构件类 CDO 的正式网格（含其相对变换），没有则占位盒，
	// 保证预览大小与实放一致。
	const UClass* Cls = ResolvePieceClass(GhostPieceId, Def);
	const ALDBuildPiece* Default = Cls ? Cls->GetDefaultObject<ALDBuildPiece>() : nullptr;
	const UStaticMeshComponent* DefaultMesh =
		Default ? Default->GetMeshComponent() : nullptr;
	if (DefaultMesh && DefaultMesh->GetStaticMesh())
	{
		GhostMesh->SetStaticMesh(DefaultMesh->GetStaticMesh());
		GhostMesh->SetRelativeTransform(DefaultMesh->GetRelativeTransform());
	}
	else
	{
		GhostActor->ApplyBoxPlaceholder(PlaceholderSizeFor(Def.SnapType));
	}
	// 换网格可能重置材质槽，重新套动态材质 + 关碰撞阴影
	GhostActor->SetPreviewAppearance(GhostMaterial.Get());
}

void ULDBuildingComponent::SetGhostValidColor(bool bValid)
{
	if (bGhostColorSet && bGhostValid == bValid)
	{
		return; // 状态没变不重复写材质参数
	}
	bGhostValid = bValid;
	bGhostColorSet = true;
	if (GhostMaterial)
	{
		// 低饱和末世色板（线性值）：合法苔绿 / 非法锈红，与材质实例
		// MI_LD_GhostValid/Invalid 默认值一致（create_ghost_material.py）。
		// 不用鲜艳网游绿红；合法/非法另有 UI 文字原因，不只靠颜色。
		const FLinearColor Color = bValid
			? FLinearColor(0.10f, 0.35f, 0.14f, GhostOpacity)
			: FLinearColor(0.45f, 0.10f, 0.07f, GhostOpacity);
		if (bGhostTranslucent)
		{
			GhostMaterial->SetVectorParameterValue(TEXT("GhostColor"), Color);
			GhostMaterial->SetScalarParameterValue(TEXT("Opacity"), GhostOpacity);
		}
		else
		{
			// 实色回退（BasicShapeMaterial）：只有 Color 参数，
			// alpha/Opacity 不生效，预览为不透明苔绿/锈红。
			GhostMaterial->SetVectorParameterValue(TEXT("Color"), Color);
		}
	}
}

bool ULDBuildingComponent::BeginGhostPreview(FName PieceId)
{
	const FLDBuildPieceDef* Def = FindDef(PieceId);
	if (!Def || !EnsureGhostActor())
	{
		return false;
	}
	if (GhostPieceId != PieceId || !bGhostActive)
	{
		GhostPieceId = PieceId;
		ApplyGhostMesh(*Def);
		bGhostColorSet = false; // 重开/换构件后首帧必刷色
	}
	bGhostActive = true;
	GhostActor->SetActorHiddenInGame(false);
	return true;
}

bool ULDBuildingComponent::UpdateGhostPreview(const FVector& Location,
	const FRotator& Rotation)
{
	if (!bGhostActive || !GhostActor)
	{
		return false;
	}
	const FTransform Snapped = SnapTransform(GhostPieceId, Location, Rotation);
	GhostActor->SetActorLocationAndRotation(
		Snapped.GetLocation(), Snapped.Rotator());
	FString Reason;
	const bool bCan = CanPlace(GhostPieceId, Snapped, Reason);
	SetGhostValidColor(bCan);
	return bCan;
}

void ULDBuildingComponent::EndGhostPreview()
{
	bGhostActive = false;
	bGhostColorSet = false;
	if (GhostActor)
	{
		GhostActor->SetActorHiddenInGame(true);
	}
}

void ULDBuildingComponent::DestroyActorFor(FGuid Id)
{
	if (TWeakObjectPtr<ALDBuildPiece>* Actor = SpawnedActors.Find(Id))
	{
		if (Actor->IsValid()) (*Actor)->Destroy();
		SpawnedActors.Remove(Id);
	}
}

void ULDBuildingComponent::RebuildActors()
{
	for (auto& Pair : SpawnedActors)
	{
		if (Pair.Value.IsValid()) Pair.Value->Destroy();
	}
	SpawnedActors.Reset();
	for (const FLDPlacedBuildRecord& P : Pieces)
	{
		if (const FLDBuildPieceDef* Def = FindDef(P.PieceId))
		{
			SpawnActorFor(P, *Def);
		}
	}
	RecalculateIntegrity(); // 不信任存档完整性，读档重算
	SyncDefenseToStory(); // 防御等级与读档后实际件数对齐（坍塌件已剔除）
}

TArray<FLDPlacedBuildRecord> ULDBuildingComponent::GetPieces() const
{
	TArray<FLDPlacedBuildRecord> Out = Pieces;
	for (FLDPlacedBuildRecord& Piece : Out)
	{
		Piece.Health = GetEffectiveHealth(Piece);
	}
	return Out;
}

// ---- 存档 ----

FLDBuildingSaveData ULDBuildingComponent::ExportState() const
{
	FLDBuildingSaveData Data;
	Data.Pieces = Pieces;
	// 导出即镜像对齐：记录 Health 写有效耐久，存档内建造记录
	// 与 WorldData.SpikeTraps 耐久同值（SaveSubsystem 写档镜像
	// 仍保留作第二道对齐，口径不变）
	for (FLDPlacedBuildRecord& Piece : Data.Pieces)
	{
		if (const FLDPlacedBuildRecord* Live = Pieces.FindByPredicate(
			[&Piece](const FLDPlacedBuildRecord& P) { return P.Id == Piece.Id; }))
		{
			Piece.Health = GetEffectiveHealth(*Live);
		}
	}
	return Data;
}

void ULDBuildingComponent::ImportState(const FLDBuildingSaveData& Data)
{
	Pieces = Data.Pieces;
	// 档位数据清洗（不信任存档）：Prop 设施恒木质（升级只对
	// 结构件开放，档里带档位的设施是脏数据）；结构件档位由
	// 枚举类型保证在 [木质,加固] 内。旧档 <v30 的档位已在
	// 存档子系统按读入版本整段归木质（建筑本身照常恢复）。
	for (FLDPlacedBuildRecord& Piece : Pieces)
	{
		const FLDBuildPieceDef* Def = FindDef(Piece.PieceId);
		if (!Def || Def->SnapType == ELDBuildSnapType::Prop)
		{
			Piece.UpgradeTier = ELDBuildUpgradeTier::Wood;
		}
	}
	RebuildActors();
	OnBuildChanged.Broadcast(FGuid(), true);
}

void ULDBuildingComponent::ExportToSave(ULDSaveGameEx* Save) const
{
	if (Save) Save->BuildingData = ExportState();
}

void ULDBuildingComponent::ImportFromSave(const ULDSaveGameEx* Save)
{
	if (Save) ImportState(Save->BuildingData);
}

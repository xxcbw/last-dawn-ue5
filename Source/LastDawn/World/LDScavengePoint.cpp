#include "World/LDScavengePoint.h"
#include "Components/BoxComponent.h"
#include "Components/SceneComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/StaticMesh.h"
#include "Engine/World.h"
#include "GameFramework/Pawn.h"
#include "Kismet/GameplayStatics.h"
#include "LDDayNightCycle.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "Systems/LDSaveSubsystem.h"
#include "TimerManager.h"

DEFINE_LOG_CATEGORY_STATIC(LogLDScavengePoint, Log, All);

namespace
{
// 占位拼装色（灰黄低饱和末世色，绝不白膜；FColor 为 sRGB，
// 构造 FLinearColor 时转线性，与 LDRainCollector/LDFishingSpot
// 占位色同口径）。
FLinearColor RustColor() { return FLinearColor(FColor(122, 84, 58)); }      // 锈铁
FLinearColor DarkMetalColor() { return FLinearColor(FColor(74, 70, 66)); } // 暗金属/轮胎
FLinearColor DirtColor() { return FLinearColor(FColor(104, 88, 66)); }     // 土堆
FLinearColor WoodColor() { return FLinearColor(FColor(112, 88, 60)); }     // 旧木
FLinearColor CanvasColor() { return FLinearColor(FColor(128, 116, 88)); }  // 麻袋帆布
FLinearColor OliveColor() { return FLinearColor(FColor(96, 102, 72)); }    // 军绿补给箱
FLinearColor CabinetColor() { return FLinearColor(FColor(148, 146, 138)); }// 医疗柜灰白漆（做旧）
FLinearColor CrossColor() { return FLinearColor(FColor(140, 52, 44)); }    // 暗红十字标

FLDScavengeLootEntry Row(const TCHAR* ItemId, float Chance01,
	int32 MinCount, int32 MaxCount)
{
	FLDScavengeLootEntry Entry;
	Entry.ItemId = FName(ItemId);
	Entry.Chance01 = Chance01;
	Entry.MinCount = MinCount;
	Entry.MaxCount = MaxCount;
	return Entry;
}
} // namespace

ALDScavengePoint::ALDScavengePoint()
{
	PrimaryActorTick.bCanEverTick = false; // 手机架构：低频定时器，不开 Tick

	Root = CreateDefaultSubobject<USceneComponent>(TEXT("Root"));
	RootComponent = Root;

	// 拼装件池：6 件足够四种外形（废车用满车身+车厢+四轮），
	// BeginPlay 按类型定形，未用到的隐藏。无碰撞不投阴影。
	for (int32 i = 0; i < 6; ++i)
	{
		UStaticMeshComponent* Part = CreateDefaultSubobject<UStaticMeshComponent>(
			*FString::Printf(TEXT("Part%d"), i));
		Part->SetupAttachment(Root);
		Part->SetCollisionEnabled(ECollisionEnabled::NoCollision);
		Part->SetCastShadow(false); // 默认均衡档阴影预算留给建筑/角色
		Part->SetMobility(EComponentMobility::Movable); // 顶盖开合需 Movable
		Parts.Add(Part);
	}
	PartTintMaterials.SetNum(Parts.Num());

	HitBox = CreateDefaultSubobject<UBoxComponent>(TEXT("HitBox"));
	HitBox->SetupAttachment(Root);
	// 默认盒按垃圾堆量级，BeginPlay 按类型再调；只罩本体供
	// 射线命中与防穿模，不挡感染者/战斗射线（不是掩体）
	HitBox->InitBoxExtent(FVector(120.f, 120.f, 70.f));
	HitBox->SetRelativeLocation(FVector(0.f, 0.f, 70.f));
	HitBox->SetCollisionEnabled(ECollisionEnabled::QueryOnly);
	HitBox->SetCollisionObjectType(ECC_WorldStatic);
	HitBox->SetCollisionResponseToAllChannels(ECR_Ignore);
	HitBox->SetCollisionResponseToChannel(ECC_Visibility, ECR_Block);
	HitBox->SetCollisionResponseToChannel(ECC_Pawn, ECR_Block);
}

void ALDScavengePoint::BeginPlay()
{
	Super::BeginPlay();
	if (PointId.IsNone())
	{
		// 手工摆放没填 Id：按落点坐标派生（10cm 粒度，同落点
		// 叠放两点会撞，见存档结构注释）
		const FVector Loc = GetActorLocation();
		PointId = FName(*FString::Printf(TEXT("ScavengePoint_%d_%d"),
			FMath::RoundToInt(Loc.X / 10.f), FMath::RoundToInt(Loc.Y / 10.f)));
	}
	EnsureVisuals();
	// 开局满物资；读档后 ImportState 以存档剩余物资覆盖，
	// 不会每读档刷一批（旧档 <20 跳过恢复时保持本批）
	RollLoot();
	RefreshVisual();
	// 黎明守卫先认领当前落点（开局/读档前不误判黎明），再起
	// 2 秒一拍低频检查；首拍随机错峰，全图点位不齐跳
	CheckDawnRegen();
	if (UWorld* World = GetWorld())
	{
		World->GetTimerManager().SetTimer(DawnCheckTimer, this,
			&ALDScavengePoint::CheckDawnRegen, 2.f, /*bLoop=*/true,
			/*FirstDelay=*/FMath::FRandRange(0.1f, 2.f));
	}
}

void ALDScavengePoint::EndPlay(const EEndPlayReason::Type EndPlayReason)
{
	GetWorldTimerManager().ClearTimer(CooldownTimer);
	GetWorldTimerManager().ClearTimer(DawnCheckTimer);
	Super::EndPlay(EndPlayReason);
}

bool ALDScavengePoint::Interact(AActor* Interactor)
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
		return false; // 与 NPC/菜园 Interact 同口径：距离校验在被交互方
	}
	// 同步黎明检查：睡眠跳时/读档落点刚过黎明时立刻再生，
	// 不让玩家对着搜空点等 2 秒定时器
	CheckDawnRegen();
	if (!HasLoot())
	{
		return false; // 已搜空冷却中，状态看 GetInteractPrompt
	}
	if (OnScavengeRequested.IsBound())
	{
		// 集成方逐项查背包容量入包后回调 ConsumeLoot；满包
		// 装不下的剩余留在点里不吞（见委托注释）
		OnScavengeRequested.Broadcast(this, Who);
		return true;
	}
	// 无监听不做免费兜底：搜刮必须入包，本类不碰背包（主角
	// Interact 分支已绑委托，正常玩法走不到这里）
	return false;
}

FText ALDScavengePoint::GetInteractPrompt() const
{
	if (HasLoot())
	{
		return FText::Format(FText::FromString(TEXT("搜刮{0}")),
			GetDisplayName());
	}
	return FText::Format(
		FText::FromString(TEXT("{0}已被搜空，黎明后或有新物资")),
		GetDisplayName());
}

FText ALDScavengePoint::GetDisplayName() const
{
	if (!DisplayName.IsEmpty())
	{
		return DisplayName;
	}
	switch (ScavengeType)
	{
	case ELDScavengeType::WreckCar:    return FText::FromString(TEXT("废车"));
	case ELDScavengeType::SupplyCrate: return FText::FromString(TEXT("补给箱"));
	case ELDScavengeType::MedicalCache:return FText::FromString(TEXT("医疗柜"));
	case ELDScavengeType::JunkPile:
	default:                           return FText::FromString(TEXT("垃圾堆"));
	}
}

float ALDScavengePoint::GetCooldownRemainingSeconds() const
{
	if (HasLoot())
	{
		return 0.f;
	}
	// 定时器未激活（只等黎明/已到时）GetTimerRemaining 返回
	// 负值，钳到 0
	return FMath::Max(0.f,
		GetWorldTimerManager().GetTimerRemaining(CooldownTimer));
}

int32 ALDScavengePoint::ConsumeLoot(FName ItemId, int32 Count)
{
	if (ItemId.IsNone() || Count <= 0)
	{
		return 0;
	}
	int32 Removed = 0;
	for (int32 i = 0; i < RemainingLoot.Num(); ++i)
	{
		if (RemainingLoot[i].ItemId != ItemId)
		{
			continue;
		}
		Removed = FMath::Min(RemainingLoot[i].Count, Count);
		RemainingLoot[i].Count -= Removed;
		if (RemainingLoot[i].Count <= 0)
		{
			RemainingLoot.RemoveAt(i);
		}
		break;
	}
	if (Removed <= 0)
	{
		return 0; // 点内无此物：集成方入包与扣除对不上时不假扣
	}
	if (!HasLoot())
	{
		// 搜空进冷却（与黎明再生取先到者）
		StartCooldown(RespawnCooldownSeconds);
	}
	RefreshVisual();
	// 剩余物资/冷却状态变了，标脏合并自动存（满包留剩余的
	// 状态也要落盘，读档不刷满）
	ULDSaveSubsystem::MarkDirty(this);
	OnLootChanged.Broadcast(this);
	return Removed;
}

void ALDScavengePoint::RegenerateLoot()
{
	GetWorldTimerManager().ClearTimer(CooldownTimer);
	RollLoot();
	RefreshVisual();
	// 再生是世界状态变化，标脏让下一次存档捕获新一批（黎明
	// 全图个位数点位同拍标脏，自动存节流合并为一次写盘）
	ULDSaveSubsystem::MarkDirty(this);
	OnLootChanged.Broadcast(this);
}

TArray<FLDScavengeLootEntry> ALDScavengePoint::DefaultLootTable(
	ELDScavengeType Type)
{
	// 全部 Id 已核对物品表登记（Systems/LDItemTypes.cpp）；
	// 概率/数量为骨架值待真机手玩调。汽油桶 GasCan 废车
	// 45% 是其野外来源（游商常售+工作台提炼之外第三条）。
	switch (Type)
	{
	case ELDScavengeType::WreckCar:
		return {
			Row(TEXT("Scrap"), 1.f, 3, 6),
			Row(TEXT("GasCan"), 0.45f, 1, 1),
			Row(TEXT("Ammo_9mm"), 0.40f, 4, 10),
			Row(TEXT("OldCoin"), 0.35f, 3, 9),
			Row(TEXT("Fiber"), 0.30f, 2, 5),
			Row(TEXT("Bandage"), 0.25f, 1, 2),
		};
	case ELDScavengeType::SupplyCrate:
		return {
			Row(TEXT("Food"), 1.f, 1, 3),
			Row(TEXT("Wheat"), 0.55f, 2, 5), // 小麦（石磨原料，旧世粮仓余粮；Docs/Mill.md）
			Row(TEXT("WheatSeed"), 0.35f, 1, 3), // 小麦种子（种植线开局来源，Docs/WheatPlanting.md：低于小麦本身概率，种子靠游商/返种续）
			Row(TEXT("CleanWater"), 0.80f, 1, 2),
			Row(TEXT("Bandage"), 0.60f, 1, 2),
			Row(TEXT("Ammo_Arrow"), 0.50f, 5, 12),
			Row(TEXT("Ammo_556"), 0.35f, 6, 15),
			Row(TEXT("Torch"), 0.30f, 1, 2),
			Row(TEXT("GasCan"), 0.15f, 1, 1),
			Row(TEXT("ExtendedMag"), 0.12f, 1, 1),
			Row(TEXT("RedDotSight"), 0.10f, 1, 1),
		};
	case ELDScavengeType::MedicalCache:
		return {
			Row(TEXT("Bandage"), 1.f, 2, 4),
			Row(TEXT("DisinfectantBandage"), 0.70f, 1, 2),
			Row(TEXT("Herb"), 0.50f, 2, 4),
			Row(TEXT("AntiInfectionSerum"), 0.45f, 1, 1),
			Row(TEXT("CleanWater"), 0.40f, 1, 1),
			Row(TEXT("AntiRadPill"), 0.35f, 1, 2),
		};
	case ELDScavengeType::JunkPile:
	default:
		return {
			Row(TEXT("Fiber"), 1.f, 3, 7),
			Row(TEXT("Scrap"), 0.80f, 2, 5),
			Row(TEXT("Wood"), 0.70f, 3, 6),
			Row(TEXT("Herb"), 0.35f, 1, 3),
			Row(TEXT("DirtyWater"), 0.25f, 1, 2),
			Row(TEXT("Clay"), 0.65f, 2, 4), // 黏土（陶器坊原料，土堆/河岸湿土；河湾 Scavenge_River_01 即 JunkPile，Docs/Pottery.md）
			Row(TEXT("Food"), 0.20f, 1, 1),
		};
	}
}

FLDScavengePointSaveData ALDScavengePoint::ExportState() const
{
	FLDScavengePointSaveData Data;
	Data.PointId = PointId;
	Data.RemainingLoot = RemainingLoot;
	Data.CooldownRemainingSeconds = GetCooldownRemainingSeconds();
	Data.LastDawnDay = LastDawnDay;
	return Data;
}

void ALDScavengePoint::ImportState(const FLDScavengePointSaveData& Data)
{
	// PointId 以本点配置/派生为准不被存档覆盖。剩余物资
	// 清洗：同 Id 合并、数量<=0 丢弃、未登记物品 Id 丢弃
	// 并警告（物品表改版删 Id 时不留拿不走的死物）
	RemainingLoot.Reset();
	for (const FLDItemAmount& Item : Data.RemainingLoot)
	{
		if (Item.ItemId.IsNone() || Item.Count <= 0)
		{
			continue;
		}
		if (!LDItems::FindDef(Item.ItemId, nullptr))
		{
			UE_LOG(LogLDScavengePoint, Warning,
				TEXT("搜刮点 %s 存档物资 %s 未在物品表登记，丢弃该项"),
				*PointId.ToString(), *Item.ItemId.ToString());
			continue;
		}
		bool bMerged = false;
		for (FLDItemAmount& Existing : RemainingLoot)
		{
			if (Existing.ItemId == Item.ItemId)
			{
				Existing.Count += Item.Count;
				bMerged = true;
				break;
			}
		}
		if (!bMerged)
		{
			RemainingLoot.Add(Item);
		}
	}
	GetWorldTimerManager().ClearTimer(CooldownTimer);
	if (!HasLoot())
	{
		if (Data.CooldownRemainingSeconds > 0.f)
		{
			// 离线不结算：从存档剩余秒数继续倒计时
			StartCooldown(Data.CooldownRemainingSeconds);
		}
		else
		{
			// 搜空且冷却已到时（或冷却配置为 0 且存档时已过
			// 黎明边沿未被观测）：直接再生，不留死点
			RollLoot();
		}
	}
	// 同步黎明守卫（防读档刷物资的关键一步，同游商口径）：
	// 调用前存档子系统已把 DayCount/TimeOfDay 恢复到存档
	// 值，按落点认领守卫天数与昼夜边沿——同日读档不误判
	// 跨天、夜里读档黎明边沿照常再生。无昼夜系统时守卫
	// 留未初始化，首个昼夜系统出现时只认领不再生。
	if (ALDDayNightCycle* DayNightSys = ResolveDayNight())
	{
		LastDawnDay = DayNightSys->DayCount;
		bWasNight = DayNightSys->IsNight();
		bDawnGuardInit = true;
	}
	else
	{
		LastDawnDay = FMath::Max(Data.LastDawnDay, 0);
		bDawnGuardInit = false;
	}
	RefreshVisual();
	// 读档不标脏（防自动存回环，同储物箱 ImportState 口径）
}

void ALDScavengePoint::RollLoot()
{
	const TArray<FLDScavengeLootEntry> Table =
		LootTable.IsEmpty() ? DefaultLootTable(ScavengeType) : LootTable;
	RemainingLoot.Reset();
	for (const FLDScavengeLootEntry& Entry : Table)
	{
		if (Entry.ItemId.IsNone()
			|| !LDItems::FindDef(Entry.ItemId, nullptr))
		{
			UE_LOG(LogLDScavengePoint, Warning,
				TEXT("搜刮点 %s 掉落表物品 %s 未在物品表登记，跳过该行"),
				*PointId.ToString(), *Entry.ItemId.ToString());
			continue;
		}
		if (FMath::FRand() > FMath::Clamp(Entry.Chance01, 0.f, 1.f))
		{
			continue;
		}
		const int32 MinCount = FMath::Max(Entry.MinCount, 1);
		const int32 MaxCount = FMath::Max(Entry.MaxCount, MinCount);
		const int32 Count = FMath::RandRange(MinCount, MaxCount);
		bool bMerged = false;
		for (FLDItemAmount& Existing : RemainingLoot)
		{
			if (Existing.ItemId == Entry.ItemId)
			{
				Existing.Count += Count;
				bMerged = true;
				break;
			}
		}
		if (!bMerged)
		{
			RemainingLoot.Add(FLDItemAmount(Entry.ItemId, Count));
		}
	}
	if (RemainingLoot.IsEmpty())
	{
		// 保底：概率表全没掷中也不空转一轮，取表内首个合法
		// 行的 MinCount；整表无合法行（配置错误）给废铁兜底
		// 并报错，搜刮点永不变成死点
		for (const FLDScavengeLootEntry& Entry : Table)
		{
			if (!Entry.ItemId.IsNone()
				&& LDItems::FindDef(Entry.ItemId, nullptr))
			{
				RemainingLoot.Add(FLDItemAmount(Entry.ItemId,
					FMath::Max(Entry.MinCount, 1)));
				return;
			}
		}
		UE_LOG(LogLDScavengePoint, Error,
			TEXT("搜刮点 %s 掉落表无合法物品行，保底废铁 x2；请检查 LootTable 配置"),
			*PointId.ToString());
		RemainingLoot.Add(FLDItemAmount(LDItems::ScrapItemId(), 2));
	}
}

void ALDScavengePoint::StartCooldown(float Seconds)
{
	GetWorldTimerManager().ClearTimer(CooldownTimer);
	if (Seconds > 0.f)
	{
		GetWorldTimerManager().SetTimer(CooldownTimer, this,
			&ALDScavengePoint::HandleCooldownExpired, Seconds,
			/*bLoop=*/false);
	}
	// Seconds<=0：不起冷却定时器，只等黎明再生（配置口径
	// 见 RespawnCooldownSeconds 注释）
}

void ALDScavengePoint::HandleCooldownExpired()
{
	if (!HasLoot())
	{
		RegenerateLoot();
	}
}

void ALDScavengePoint::CheckDawnRegen()
{
	ALDDayNightCycle* DayNightSys = ResolveDayNight();
	if (!DayNightSys)
	{
		return; // 无昼夜系统：只走冷却再生，不猜黎明
	}
	const bool bNight = DayNightSys->IsNight();
	const int32 Day = DayNightSys->DayCount;
	if (!bDawnGuardInit)
	{
		// 首次同步只认领落点：开局/昼夜系统晚出现不算黎明
		bDawnGuardInit = true;
		bWasNight = bNight;
		LastDawnDay = Day;
		return;
	}
	const bool bDawnEdge = (bWasNight && !bNight)
		|| (!bNight && Day != LastDawnDay);
	if (bDawnEdge)
	{
		LastDawnDay = Day;
		if (!HasLoot())
		{
			// 只再生搜空点；还剩物资的不补满（见类注释）
			RegenerateLoot();
		}
	}
	bWasNight = bNight;
}

ALDDayNightCycle* ALDScavengePoint::ResolveDayNight()
{
	if (ALDDayNightCycle* Cached = DayNight.Get())
	{
		return Cached;
	}
	// 只在未缓存/已失效时全图找一次（关卡昼夜单例）；找到后
	// 弱引用缓存，之后每拍只读枚举/天数不扫描
	ALDDayNightCycle* Found = Cast<ALDDayNightCycle>(
		UGameplayStatics::GetActorOfClass(this,
			ALDDayNightCycle::StaticClass()));
	DayNight = Found;
	if (!Found && !bDayNightMissingWarned)
	{
		bDayNightMissingWarned = true;
		UE_LOG(LogLDScavengePoint, Warning,
			TEXT("搜刮点 %s 找不到 ALDDayNightCycle，只走冷却再生、无黎明再生；请确认关卡已摆昼夜系统（create_main_level.py 骨架自带）"),
			*GetName());
	}
	return Found;
}

void ALDScavengePoint::EnsureVisuals()
{
	// 引擎基础形拼装（Cube/Cylinder/Sphere 100cm 边长）。
	// 蓝图已给拼装件指定网格时不覆盖该件（只补缺失的）；
	// 加载失败静默（数值照常运转，HitBox 仍可交互）。
	UStaticMesh* Cube = LoadObject<UStaticMesh>(
		nullptr, TEXT("/Engine/BasicShapes/Cube.Cube"));
	UStaticMesh* Cylinder = LoadObject<UStaticMesh>(
		nullptr, TEXT("/Engine/BasicShapes/Cylinder.Cylinder"));
	UStaticMesh* Sphere = LoadObject<UStaticMesh>(
		nullptr, TEXT("/Engine/BasicShapes/Sphere.Sphere"));

	auto SetupPart = [this](int32 Index, UStaticMesh* Mesh,
		const FVector& Scale, const FVector& Location,
		const FRotator& Rotation, const FLinearColor& Color)
	{
		if (!Parts.IsValidIndex(Index) || !Parts[Index])
		{
			return;
		}
		UStaticMeshComponent* Part = Parts[Index];
		if (Part->GetStaticMesh())
		{
			return; // 蓝图/关卡已指定正式网格：以其为准
		}
		if (!Mesh)
		{
			Part->SetVisibility(false);
			return;
		}
		Part->SetStaticMesh(Mesh);
		Part->SetRelativeScale3D(Scale);
		Part->SetRelativeLocation(Location);
		Part->SetRelativeRotation(Rotation);
		Part->SetVisibility(true);
		ApplyPlaceholderTint(PartTintMaterials[Index], Part, Color);
	};
	auto HidePart = [this](int32 Index)
	{
		if (Parts.IsValidIndex(Index) && Parts[Index]
			&& !Parts[Index]->GetStaticMesh())
		{
			Parts[Index]->SetVisibility(false);
		}
	};

	switch (ScavengeType)
	{
	case ELDScavengeType::WreckCar:
		// 车身+车厢+四轮，本地 +X 为车头方向；顶盖件=车厢，
		// 搜空后掀起示意已翻过
		SetupPart(0, Cube, FVector(3.2f, 1.6f, 0.65f),
			FVector(0.f, 0.f, 45.f), FRotator::ZeroRotator, RustColor());
		SetupPart(1, Cube, FVector(1.6f, 1.4f, 0.55f),
			FVector(-20.f, 0.f, 105.f), FRotator::ZeroRotator, DarkMetalColor());
		for (int32 i = 0; i < 4; ++i)
		{
			const float X = (i < 2) ? 110.f : -110.f;
			const float Y = (i % 2 == 0) ? 75.f : -75.f;
			SetupPart(2 + i, Cylinder, FVector(0.65f, 0.65f, 0.3f),
				FVector(X, Y, 33.f), FRotator(90.f, 0.f, 0.f),
				DarkMetalColor());
		}
		LidPartIndex = 1;
		if (HitBox)
		{
			HitBox->InitBoxExtent(FVector(170.f, 95.f, 80.f));
			HitBox->SetRelativeLocation(FVector(0.f, 0.f, 80.f));
		}
		break;
	case ELDScavengeType::SupplyCrate:
		// 箱体+箱盖+双绑带；顶盖件=箱盖，搜空后掀开
		SetupPart(0, Cube, FVector(1.1f, 1.1f, 0.75f),
			FVector(0.f, 0.f, 38.f), FRotator::ZeroRotator, OliveColor());
		SetupPart(1, Cube, FVector(1.16f, 1.16f, 0.16f),
			FVector(0.f, 0.f, 82.f), FRotator::ZeroRotator, WoodColor());
		SetupPart(2, Cube, FVector(1.14f, 0.18f, 0.78f),
			FVector(0.f, 0.f, 38.f), FRotator::ZeroRotator, DarkMetalColor());
		SetupPart(3, Cube, FVector(0.18f, 1.14f, 0.78f),
			FVector(0.f, 0.f, 38.f), FRotator::ZeroRotator, DarkMetalColor());
		HidePart(4);
		HidePart(5);
		LidPartIndex = 1;
		if (HitBox)
		{
			HitBox->InitBoxExtent(FVector(70.f, 70.f, 60.f));
			HitBox->SetRelativeLocation(FVector(0.f, 0.f, 55.f));
		}
		break;
	case ELDScavengeType::MedicalCache:
		// 柜体+柜门（+Y 面）+暗红十字标+底座；顶盖件=柜门，
		// 搜空后敞开。十字标贴柜体不随门动，远处可辨识
		SetupPart(0, Cube, FVector(0.9f, 0.55f, 1.5f),
			FVector(0.f, 0.f, 75.f), FRotator::ZeroRotator, CabinetColor());
		SetupPart(1, Cube, FVector(0.82f, 0.08f, 1.35f),
			FVector(0.f, 32.f, 75.f), FRotator::ZeroRotator, CanvasColor());
		SetupPart(2, Cube, FVector(0.14f, 0.05f, 0.5f),
			FVector(0.f, 30.f, 100.f), FRotator::ZeroRotator, CrossColor());
		SetupPart(3, Cube, FVector(0.5f, 0.05f, 0.14f),
			FVector(0.f, 30.f, 100.f), FRotator::ZeroRotator, CrossColor());
		SetupPart(4, Cube, FVector(1.0f, 0.65f, 0.12f),
			FVector(0.f, 0.f, 6.f), FRotator::ZeroRotator, DarkMetalColor());
		HidePart(5);
		LidPartIndex = 1;
		if (HitBox)
		{
			HitBox->InitBoxExtent(FVector(60.f, 45.f, 85.f));
			HitBox->SetRelativeLocation(FVector(0.f, 0.f, 80.f));
		}
		break;
	case ELDScavengeType::JunkPile:
	default:
		// 土堆+木箱+锈桶+麻袋+斜木板；顶盖件=麻袋，搜空后
		// 瘪下（缩放）示意翻空
		SetupPart(0, Sphere, FVector(2.2f, 2.2f, 0.9f),
			FVector(0.f, 0.f, 10.f), FRotator::ZeroRotator, DirtColor());
		SetupPart(1, Cube, FVector(0.7f, 0.7f, 0.5f),
			FVector(60.f, 40.f, 55.f), FRotator(0.f, 30.f, 0.f), WoodColor());
		SetupPart(2, Cylinder, FVector(0.55f, 0.55f, 0.85f),
			FVector(-70.f, -30.f, 42.f), FRotator::ZeroRotator, RustColor());
		SetupPart(3, Sphere, FVector(0.7f, 0.7f, 0.55f),
			FVector(20.f, -70.f, 30.f), FRotator::ZeroRotator, CanvasColor());
		SetupPart(4, Cube, FVector(1.2f, 0.25f, 0.08f),
			FVector(-30.f, 70.f, 60.f), FRotator(15.f, 40.f, 0.f), WoodColor());
		HidePart(5);
		LidPartIndex = 3;
		if (HitBox)
		{
			HitBox->InitBoxExtent(FVector(120.f, 120.f, 70.f));
			HitBox->SetRelativeLocation(FVector(0.f, 0.f, 70.f));
		}
		break;
	}
	if (Parts.IsValidIndex(LidPartIndex) && Parts[LidPartIndex])
	{
		LidClosedTransform = Parts[LidPartIndex]->GetRelativeTransform();
	}
}

void ALDScavengePoint::RefreshVisual()
{
	if (!Parts.IsValidIndex(LidPartIndex) || !Parts[LidPartIndex])
	{
		return;
	}
	UStaticMeshComponent* Lid = Parts[LidPartIndex];
	if (HasLoot())
	{
		Lid->SetRelativeTransform(LidClosedTransform);
		return;
	}
	// 搜空姿态：顶盖掀开/柜门敞开/麻袋瘪下，一眼看出搜过
	FTransform Open = LidClosedTransform;
	switch (ScavengeType)
	{
	case ELDScavengeType::WreckCar:
		Open.SetRotation(FRotator(-25.f, 0.f, 0.f).Quaternion()
			* LidClosedTransform.GetRotation());
		break;
	case ELDScavengeType::SupplyCrate:
		Open.SetRotation(FRotator(-55.f, 0.f, 0.f).Quaternion()
			* LidClosedTransform.GetRotation());
		break;
	case ELDScavengeType::MedicalCache:
		Open.SetRotation(FRotator(0.f, -65.f, 0.f).Quaternion()
			* LidClosedTransform.GetRotation());
		break;
	case ELDScavengeType::JunkPile:
	default:
		Open.SetScale3D(LidClosedTransform.GetScale3D()
			* FVector(1.f, 1.f, 0.45f));
		break;
	}
	Lid->SetRelativeTransform(Open);
}

void ALDScavengePoint::ApplyPlaceholderTint(
	UMaterialInstanceDynamic*& Mid, UStaticMeshComponent* MeshComp,
	const FLinearColor& Color)
{
	if (!MeshComp)
	{
		return;
	}
	if (!Mid)
	{
		// 基础形自带 BasicShapeMaterial（Color 参数）；MID 只建
		// 一次缓存复用，不每拍新建材质（手机内存）
		Mid = MeshComp->CreateDynamicMaterialInstance(0);
	}
	if (Mid)
	{
		// 同名参数全写：BasicShapeMaterial 认 Color，带
		// BaseColor/Tint 参数的母材质也生效，无同名参数则无-op
		// （与 LDRainCollector 占位色同口径）
		Mid->SetVectorParameterValue(TEXT("Color"), Color);
		Mid->SetVectorParameterValue(TEXT("BaseColor"), Color);
		Mid->SetVectorParameterValue(TEXT("Tint"), Color);
	}
}

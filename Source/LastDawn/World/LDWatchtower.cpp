#include "World/LDWatchtower.h"
#include "Audio/LDAudioManager.h"
#include "Components/BoxComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/StaticMesh.h"
#include "Engine/World.h"
#include "Kismet/GameplayStatics.h"
#include "LDDayNightCycle.h"
#include "LDInfectedCharacter.h"
#include "LDSurvivalComponent.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "NPC/LDCampNpcCharacter.h"
#include "Sound/SoundBase.h"
#include "Systems/LDSaveSubsystem.h"
#include "TimerManager.h"
// TSoftObjectPtr 由自身头文件链传递包含（与 LDTripwireAlarm
// 软引用用法一致，单独 include 会触发审计白名单 WARN）

DEFINE_LOG_CATEGORY_STATIC(LogLDWatchtower, Log, All);

namespace
{
// 占位色（灰黄低饱和末世色，绝不白膜；与 LDTripwireAlarm 同口径）
FLinearColor OldWoodColor() { return FLinearColor(FColor(102, 84, 60)); }   // 旧木腿/栏杆
FLinearColor DarkWoodColor() { return FLinearColor(FColor(74, 60, 44)); }   // 深色木柱/梁
FLinearColor PlankColor() { return FLinearColor(FColor(128, 106, 74)); }    // 平台/斜顶木板
FLinearColor RustIronColor() { return FLinearColor(FColor(122, 88, 66)); }  // 锈铁旗杆/箍
FLinearColor FiberColor() { return FLinearColor(FColor(140, 126, 96)); }    // 麻绳/梯档
FLinearColor BellColor() { return FLinearColor(FColor(128, 104, 84)); }     // 锈警钟（同绊索罐色）
// 信号旗状态色：平静苔绿灰 / 警报锈红 / 停用损坏死灰
FLinearColor FlagCalmColor() { return FLinearColor(FColor(96, 104, 72)); }
FLinearColor FlagAlertColor() { return FLinearColor(FColor(150, 52, 38)); }
FLinearColor FlagDisabledColor() { return FLinearColor(FColor(88, 86, 80)); }
// 灯笼状态色：白天暗赭 / 夜晚有人暖琥珀 / 夜晚无人暗琥珀 /
// 警报锈橙 / 停用损坏死灰（纯染色无真光源，见头文件注释）
FLinearColor LanternDayColor() { return FLinearColor(FColor(110, 92, 64)); }
FLinearColor LanternNightColor() { return FLinearColor(FColor(214, 150, 70)); }
FLinearColor LanternNightDimColor() { return FLinearColor(FColor(150, 108, 58)); }
FLinearColor LanternAlertColor() { return FLinearColor(FColor(196, 80, 44)); }
FLinearColor LanternDisabledColor() { return FLinearColor(FColor(70, 66, 60)); }

// 部件表颜色种类（拼装件染色查表用）
enum class EPartColor : uint8 { OldWood, DarkWood, Plank, RustIron, Fiber };

FLinearColor PartColor(EPartColor Kind)
{
	switch (Kind)
	{
	case EPartColor::DarkWood: return DarkWoodColor();
	case EPartColor::Plank: return PlankColor();
	case EPartColor::RustIron: return RustIronColor();
	case EPartColor::Fiber: return FiberColor();
	default: return OldWoodColor();
	}
}

// 占位拼装部件表：本体拼装与 ghost 多件实形共用同一张表
// （预览=实物形状不漂移，同畜牧围栏口径）。原点=塔基中心
// 地面落点，平台顶面约 444cm，塔总高约 850cm（旗杆顶）。
// Platform 走继承 Mesh、Bell/Flag/Lantern 走专用组件，其余
// 为 AssemblyParts 拼装件；ghost 里圆柱件以方盒近似。
struct FWatchtowerPartDef
{
	const TCHAR* Name;
	FVector Location;
	FVector SizeCm;
	FRotator Rotation;
	EPartColor Color;
	bool bCylinder;
};

const TArray<FWatchtowerPartDef>& GetPartDefs()
{
	static const TArray<FWatchtowerPartDef> Defs = {
		// 平台（继承 Mesh）：280x280 占满一格建造位（300cm）
		{ TEXT("Platform"), FVector(0.f, 0.f, 432.f),
			FVector(280.f, 280.f, 24.f), FRotator::ZeroRotator,
			EPartColor::Plank, false },
		// 四腿 + 脚垫（腿竖直不倾斜：占位倾斜方向易反，斜撑
		// 已足够表达结构感；正式网格再做收分）
		{ TEXT("LegA"), FVector(95.f, 95.f, 216.f),
			FVector(18.f, 18.f, 432.f), FRotator::ZeroRotator,
			EPartColor::OldWood, false },
		{ TEXT("LegB"), FVector(95.f, -95.f, 216.f),
			FVector(18.f, 18.f, 432.f), FRotator::ZeroRotator,
			EPartColor::OldWood, false },
		{ TEXT("LegC"), FVector(-95.f, 95.f, 216.f),
			FVector(18.f, 18.f, 432.f), FRotator::ZeroRotator,
			EPartColor::OldWood, false },
		{ TEXT("LegD"), FVector(-95.f, -95.f, 216.f),
			FVector(18.f, 18.f, 432.f), FRotator::ZeroRotator,
			EPartColor::OldWood, false },
		{ TEXT("FootA"), FVector(95.f, 95.f, 8.f),
			FVector(46.f, 46.f, 16.f), FRotator::ZeroRotator,
			EPartColor::DarkWood, false },
		{ TEXT("FootB"), FVector(95.f, -95.f, 8.f),
			FVector(46.f, 46.f, 16.f), FRotator::ZeroRotator,
			EPartColor::DarkWood, false },
		{ TEXT("FootC"), FVector(-95.f, 95.f, 8.f),
			FVector(46.f, 46.f, 16.f), FRotator::ZeroRotator,
			EPartColor::DarkWood, false },
		{ TEXT("FootD"), FVector(-95.f, -95.f, 8.f),
			FVector(46.f, 46.f, 16.f), FRotator::ZeroRotator,
			EPartColor::DarkWood, false },
		// 四面斜撑（单根对角，手工营地感）
		{ TEXT("BraceFront"), FVector(0.f, 95.f, 210.f),
			FVector(12.f, 12.f, 360.f), FRotator(0.f, 0.f, 34.f),
			EPartColor::OldWood, false },
		{ TEXT("BraceBack"), FVector(0.f, -95.f, 210.f),
			FVector(12.f, 12.f, 360.f), FRotator(0.f, 0.f, -34.f),
			EPartColor::OldWood, false },
		{ TEXT("BraceRight"), FVector(95.f, 0.f, 210.f),
			FVector(12.f, 12.f, 360.f), FRotator(34.f, 0.f, 0.f),
			EPartColor::OldWood, false },
		{ TEXT("BraceLeft"), FVector(-95.f, 0.f, 210.f),
			FVector(12.f, 12.f, 360.f), FRotator(-34.f, 0.f, 0.f),
			EPartColor::OldWood, false },
		// 平台四角柱（兼栏杆柱与斜顶柱，430->660）
		{ TEXT("PostA"), FVector(132.f, 132.f, 545.f),
			FVector(12.f, 12.f, 230.f), FRotator::ZeroRotator,
			EPartColor::DarkWood, false },
		{ TEXT("PostB"), FVector(132.f, -132.f, 545.f),
			FVector(12.f, 12.f, 230.f), FRotator::ZeroRotator,
			EPartColor::DarkWood, false },
		{ TEXT("PostC"), FVector(-132.f, 132.f, 545.f),
			FVector(12.f, 12.f, 230.f), FRotator::ZeroRotator,
			EPartColor::DarkWood, false },
		{ TEXT("PostD"), FVector(-132.f, -132.f, 545.f),
			FVector(12.f, 12.f, 230.f), FRotator::ZeroRotator,
			EPartColor::DarkWood, false },
		// 栏杆（顶杆+中杆；+X 面留梯子入口缺口，不设杆）
		{ TEXT("RailTopFront"), FVector(0.f, 132.f, 528.f),
			FVector(276.f, 10.f, 10.f), FRotator::ZeroRotator,
			EPartColor::OldWood, false },
		{ TEXT("RailMidFront"), FVector(0.f, 132.f, 482.f),
			FVector(276.f, 10.f, 10.f), FRotator::ZeroRotator,
			EPartColor::OldWood, false },
		{ TEXT("RailTopBack"), FVector(0.f, -132.f, 528.f),
			FVector(276.f, 10.f, 10.f), FRotator::ZeroRotator,
			EPartColor::OldWood, false },
		{ TEXT("RailMidBack"), FVector(0.f, -132.f, 482.f),
			FVector(276.f, 10.f, 10.f), FRotator::ZeroRotator,
			EPartColor::OldWood, false },
		{ TEXT("RailTopLeft"), FVector(-132.f, 0.f, 528.f),
			FVector(10.f, 276.f, 10.f), FRotator::ZeroRotator,
			EPartColor::OldWood, false },
		{ TEXT("RailMidLeft"), FVector(-132.f, 0.f, 482.f),
			FVector(10.f, 276.f, 10.f), FRotator::ZeroRotator,
			EPartColor::OldWood, false },
		// 中柱 + 斜顶（单坡木板顶，微倾排水）+ 顶梁
		{ TEXT("KingPost"), FVector(0.f, 0.f, 545.f),
			FVector(14.f, 14.f, 230.f), FRotator::ZeroRotator,
			EPartColor::DarkWood, false },
		{ TEXT("RoofBeam"), FVector(0.f, 0.f, 648.f),
			FVector(300.f, 14.f, 14.f), FRotator::ZeroRotator,
			EPartColor::DarkWood, false },
		{ TEXT("Roof"), FVector(0.f, 0.f, 674.f),
			FVector(352.f, 352.f, 16.f), FRotator(7.f, 0.f, 0.f),
			EPartColor::Plank, false },
		// 警钟横梁 + 警钟（专用组件，平台 +X 侧上方）
		{ TEXT("BellBeam"), FVector(62.f, 0.f, 622.f),
			FVector(190.f, 12.f, 12.f), FRotator::ZeroRotator,
			EPartColor::DarkWood, false },
		{ TEXT("Bell"), FVector(128.f, 0.f, 586.f),
			FVector(60.f, 60.f, 50.f), FRotator::ZeroRotator,
			EPartColor::RustIron, true },
		// 信号旗杆 + 旗布（专用组件）+ 杆顶铁球
		{ TEXT("FlagPole"), FVector(-132.f, -132.f, 748.f),
			FVector(8.f, 8.f, 196.f), FRotator::ZeroRotator,
			EPartColor::RustIron, true },
		{ TEXT("Flag"), FVector(-82.f, -132.f, 800.f),
			FVector(96.f, 4.f, 56.f), FRotator::ZeroRotator,
			EPartColor::Fiber, false },
		{ TEXT("FlagFinial"), FVector(-132.f, -132.f, 852.f),
			FVector(15.f, 15.f, 15.f), FRotator::ZeroRotator,
			EPartColor::RustIron, false },
		// 平台灯笼（专用组件，坐平台角）+ 木箱/木桶/绳圈杂物
		{ TEXT("Lantern"), FVector(112.f, 112.f, 464.f),
			FVector(27.f, 27.f, 40.f), FRotator::ZeroRotator,
			EPartColor::Fiber, true },
		{ TEXT("Crate"), FVector(-92.f, 92.f, 478.f),
			FVector(70.f, 70.f, 68.f), FRotator(0.f, 14.f, 0.f),
			EPartColor::Plank, false },
		{ TEXT("Barrel"), FVector(92.f, -92.f, 483.f),
			FVector(57.f, 57.f, 78.f), FRotator::ZeroRotator,
			EPartColor::DarkWood, true },
		{ TEXT("RopeCoil"), FVector(52.f, 112.f, 451.f),
			FVector(46.f, 46.f, 13.f), FRotator::ZeroRotator,
			EPartColor::Fiber, true },
		// 梯子（+X 面斜靠平台入口）：双侧杆 + 六档
		{ TEXT("LadderRailA"), FVector(162.f, 37.f, 224.f),
			FVector(8.f, 8.f, 472.f), FRotator(-9.f, 0.f, 0.f),
			EPartColor::OldWood, false },
		{ TEXT("LadderRailB"), FVector(162.f, -37.f, 224.f),
			FVector(8.f, 8.f, 472.f), FRotator(-9.f, 0.f, 0.f),
			EPartColor::OldWood, false },
		{ TEXT("RungA"), FVector(190.f, 0.f, 62.f),
			FVector(8.f, 80.f, 8.f), FRotator::ZeroRotator,
			EPartColor::Fiber, false },
		{ TEXT("RungB"), FVector(180.f, 0.f, 130.f),
			FVector(8.f, 80.f, 8.f), FRotator::ZeroRotator,
			EPartColor::Fiber, false },
		{ TEXT("RungC"), FVector(170.f, 0.f, 198.f),
			FVector(8.f, 80.f, 8.f), FRotator::ZeroRotator,
			EPartColor::Fiber, false },
		{ TEXT("RungD"), FVector(160.f, 0.f, 266.f),
			FVector(8.f, 80.f, 8.f), FRotator::ZeroRotator,
			EPartColor::Fiber, false },
		{ TEXT("RungE"), FVector(150.f, 0.f, 334.f),
			FVector(8.f, 80.f, 8.f), FRotator::ZeroRotator,
			EPartColor::Fiber, false },
		{ TEXT("RungF"), FVector(140.f, 0.f, 402.f),
			FVector(8.f, 80.f, 8.f), FRotator::ZeroRotator,
			EPartColor::Fiber, false },
	};
	return Defs;
}
} // namespace

TArray<FLDItemAmount> ALDWatchtower::BuildCosts()
{
	return {
		FLDItemAmount(TEXT("Plank"), 14),
		FLDItemAmount(TEXT("Wood"), 10),
		FLDItemAmount(TEXT("Fiber"), 4),
		FLDItemAmount(TEXT("Scrap"), 2),
	};
}

const TArray<FLDPreviewPartLayout>& ALDWatchtower::GetPlaceholderPartLayouts()
{
	static const TArray<FLDPreviewPartLayout> Layouts = []()
	{
		TArray<FLDPreviewPartLayout> Result;
		for (const FWatchtowerPartDef& Def : GetPartDefs())
		{
			FLDPreviewPartLayout Layout;
			Layout.PartName = FName(Def.Name);
			Layout.Location = Def.Location;
			// 引擎 Cube 100cm 边长按尺寸缩放（同 ApplyBoxPlaceholder）
			Layout.Scale = Def.SizeCm / 100.f;
			Layout.Rotation = Def.Rotation;
			Result.Add(Layout);
		}
		return Result;
	}();
	return Layouts;
}

ALDWatchtower::ALDWatchtower()
{
	PrimaryActorTick.bCanEverTick = false; // 手机架构：1Hz 定时扫描，不开 Tick

	// 旧单资源放置路径造价兜底；正式造价在建造构件表
	// Watchtower 行（BuildCosts）。耐久即 Health，与构件表
	// MaxHealth 400 一致。
	CostResource = TEXT("Plank");
	CostAmount = 14;
	// 警钟默认资产（自制程序化三声，Catalog 槽
	// WatchtowerAlarmBell 同路径预加载；蓝图可换/可清空静默）
	AlarmSound = TSoftObjectPtr<USoundBase>(FSoftObjectPath(
		TEXT("/Game/Audio/SFX/SC_WatchtowerAlarmBell.SC_WatchtowerAlarmBell")));
	MaxHealth = BuildMaxHealth;
	Health = MaxHealth;

	// 平台走继承 Mesh：无碰撞不挡路（见 HitBox 注释），不投阴影
	if (Mesh)
	{
		Mesh->SetCollisionEnabled(ECollisionEnabled::NoCollision);
		Mesh->SetCastShadow(false);
	}

	auto MakePartMesh = [this](const TCHAR* Name) -> UStaticMeshComponent*
	{
		UStaticMeshComponent* Comp =
			CreateDefaultSubobject<UStaticMeshComponent>(Name);
		Comp->SetupAttachment(RootComponent);
		Comp->SetCollisionEnabled(ECollisionEnabled::NoCollision);
		Comp->SetCastShadow(false);
		return Comp;
	};
	// 按部件表定形组件：专用件单列指针，其余进拼装数组
	// （顺序与 EnsureVisuals 遍历一致，不可只改一处）
	for (const FWatchtowerPartDef& Def : GetPartDefs())
	{
		if (FCString::Strcmp(Def.Name, TEXT("Platform")) == 0)
		{
			continue; // 继承 Mesh
		}
		UStaticMeshComponent* Comp = MakePartMesh(Def.Name);
		if (FCString::Strcmp(Def.Name, TEXT("Bell")) == 0)
		{
			BellMesh = Comp;
		}
		else if (FCString::Strcmp(Def.Name, TEXT("Flag")) == 0)
		{
			FlagMesh = Comp;
		}
		else if (FCString::Strcmp(Def.Name, TEXT("Lantern")) == 0)
		{
			LanternMesh = Comp;
		}
		else
		{
			AssemblyParts.Add(Comp);
			AssemblyTints.Add(nullptr);
		}
	}

	HitBox = CreateDefaultSubobject<UBoxComponent>(TEXT("HitBox"));
	HitBox->SetupAttachment(RootComponent);
	// 罩住塔身下半+平台（玩家站在塔边仰角射线可达）；只做
	// Visibility 阻挡供 Interact 命中，不阻挡 Pawn/投射物
	// （占位期宁可穿腿不可整塔实心堵路，见头文件注释）
	HitBox->InitBoxExtent(FVector(155.f, 155.f, 330.f));
	HitBox->SetRelativeLocation(FVector(0.f, 0.f, 330.f));
	HitBox->SetCollisionEnabled(ECollisionEnabled::QueryOnly);
	HitBox->SetCollisionObjectType(ECC_WorldStatic);
	HitBox->SetCollisionResponseToAllChannels(ECR_Ignore);
	HitBox->SetCollisionResponseToChannel(ECC_Visibility, ECR_Block);
	// Pawn Overlap 供主角近距兜底球形重叠扫到（QueryOnly 不
	// 挡路，同捕兽陷阱 TriggerSphere 口径）
	HitBox->SetCollisionResponseToChannel(ECC_Pawn, ECR_Overlap);
	HitBox->SetGenerateOverlapEvents(false);
	HitBox->SetCastShadow(false);
}

void ALDWatchtower::BeginPlay()
{
	Super::BeginPlay();
	if (WatchtowerId.IsNone())
	{
		const FVector Loc = GetActorLocation();
		WatchtowerId = FName(*FString::Printf(TEXT("Watchtower_Built_%d_%d"),
			FMath::RoundToInt(Loc.X / 10.f), FMath::RoundToInt(Loc.Y / 10.f)));
	}
	bEnabled = bStartEnabled;
	bAlertActive = false;
	ThreatCount = 0;
	NearestThreatLocation = GetActorLocation();
	EnsureVisuals();
	RefreshVisual();
	// 1Hz 扫描定时器（间隔钳制下限 1s）；首拍等满一间隔，
	// 避免多塔同帧 BeginPlay 时叠加扫描尖峰（相位天然错开）
	if (UWorld* World = GetWorld())
	{
		World->GetTimerManager().SetTimer(ScanTimer, this,
			&ALDWatchtower::ScanOnce,
			FMath::Max(ScanIntervalSeconds, 1.0f), /*bLoop=*/true);
	}
}

void ALDWatchtower::EndPlay(const EEndPlayReason::Type EndPlayReason)
{
	GetWorldTimerManager().ClearTimer(ScanTimer);
	Super::EndPlay(EndPlayReason);
}

bool ALDWatchtower::Interact(AActor* Interactor)
{
	AActor* Who = Interactor;
	if (!Who)
	{
		Who = UGameplayStatics::GetPlayerPawn(this, 0);
	}
	if (!Who || IsBroken())
	{
		return false; // 损坏时不切换，修理走建造系统通用路径
	}
	if (FVector::Dist2D(Who->GetActorLocation(), GetActorLocation()) > InteractRange)
	{
		return false;
	}
	SetEnabled(!bEnabled);
	return true;
}

FText ALDWatchtower::GetInteractPrompt() const
{
	if (IsBroken())
	{
		return FText::FromString(TEXT("瞭望塔（已损坏，修理后恢复警戒）"));
	}
	if (!bEnabled)
	{
		return FText::FromString(TEXT("启用瞭望塔警戒"));
	}
	if (bAlertActive)
	{
		return FText::FromString(FString::Printf(
			TEXT("瞭望塔警报中：%d 只感染者接近（点击停用警戒）"),
			ThreatCount));
	}
	const int32 RadiusMeters =
		FMath::RoundToInt(GetEffectiveAlertRadius() / 100.f);
	if (bRequireGarrison && !IsGarrisoned())
	{
		return FText::FromString(
			TEXT("瞭望塔（无人驻守，未警戒；指派 NPC 驻守后生效）"));
	}
	return FText::FromString(FString::Printf(
		TEXT("瞭望塔警戒中 · 半径 %d 米%s（点击停用警戒）"),
		RadiusMeters,
		IsGarrisoned() ? TEXT(" · 有人驻守")
			: (bNight ? TEXT(" · 夜晚无人，半径缩减")
				: TEXT(" · 无人驻守，半径减半"))));
}

bool ALDWatchtower::AssignGarrison(ALDCampNpcCharacter* Npc)
{
	if (Npc && !Npc->IsAlive())
	{
		return false; // 死人不驻守，拒绝假指派
	}
	AssignedGarrison = Npc;
	PendingGarrisonNpcId = NAME_None;
	ULDSaveSubsystem::MarkDirty(this);
	// 指派本身不广播：NPC 走进驻守范围生效时才广播
	// （已在范围内则本调用内立即翻转广播）
	RefreshGarrisonState();
	return true;
}

ALDCampNpcCharacter* ALDWatchtower::GetAssignedGarrison() const
{
	return AssignedGarrison.Get();
}

bool ALDWatchtower::IsGarrisoned() const
{
	const ALDCampNpcCharacter* Npc = AssignedGarrison.Get();
	if (!Npc || !Npc->IsAlive())
	{
		return false;
	}
	// 水平距平方裁剪（NPC 在塔下/平台上高度差不计）
	const float RangeSq = GarrisonRange * GarrisonRange;
	return FVector::DistSquared2D(
		Npc->GetActorLocation(), GetActorLocation()) <= RangeSq;
}

float ALDWatchtower::GetEffectiveAlertRadius() const
{
	if (bRequireGarrison && !IsGarrisoned())
	{
		return 0.f; // 必须驻守模式无人：不警戒
	}
	float Radius = BaseAlertRadius;
	if (bNight)
	{
		Radius *= NightRadiusScale;
	}
	if (!IsGarrisoned())
	{
		Radius *= UngarrisonedRadiusScale;
	}
	return Radius;
}

FVector ALDWatchtower::GetNearestThreatLocation() const
{
	return bAlertActive ? NearestThreatLocation : GetActorLocation();
}

void ALDWatchtower::SetEnabled(bool bNewEnabled)
{
	if (bEnabled == bNewEnabled)
	{
		return;
	}
	bEnabled = bNewEnabled;
	if (!bEnabled)
	{
		ClearAlert(/*bBroadcast=*/true); // 停用先解除激活中警报
	}
	ULDSaveSubsystem::MarkDirty(this);
	RefreshVisual();
}

void ALDWatchtower::ForceScan()
{
	// 对象池复用不走 BeginPlay 时，借本口重启扫描定时器
	// （集成方复用后调一次即可，平时 1Hz 自动扫）
	if (UWorld* World = GetWorld())
	{
		if (!World->GetTimerManager().IsTimerActive(ScanTimer))
		{
			World->GetTimerManager().SetTimer(ScanTimer, this,
				&ALDWatchtower::ScanOnce,
				FMath::Max(ScanIntervalSeconds, 1.0f), /*bLoop=*/true);
		}
	}
	ScanOnce();
}

void ALDWatchtower::SyncDurability(float NewDurability, float DurabilityCeiling)
{
	// 上限只升不降（同探照灯口径）：熟练度增益的绝对值重复
	// 同步幂等不叠乘
	MaxHealth = FMath::Max3(MaxHealth, DurabilityCeiling, NewDurability);
	Health = FMath::Clamp(NewDurability, 0.f, MaxHealth);
	if (Health <= 0.f)
	{
		ClearAlert(/*bBroadcast=*/true); // 损坏立即解除，不等下一拍
	}
	RefreshVisual();
}

void ALDWatchtower::ResetWatchtowerState()
{
	GetWorldTimerManager().ClearTimer(ScanTimer);
	ClearAlert(/*bBroadcast=*/false);
	AssignedGarrison.Reset();
	PendingGarrisonNpcId = NAME_None;
	bGarrisonedCached = false;
	bEnabled = bStartEnabled;
	RefreshVisual();
	// 扫描定时器已停：对象池复用后集成方调 ForceScan 重启
	// （或走正常 BeginPlay），见 ForceScan 注释
}

FLDWatchtowerSaveData ALDWatchtower::ExportState() const
{
	FLDWatchtowerSaveData Data;
	Data.WatchtowerId = WatchtowerId;
	Data.bEnabled = bEnabled;
	if (const ALDCampNpcCharacter* Npc = AssignedGarrison.Get())
	{
		Data.GarrisonNpcId = Npc->NpcId;
	}
	else
	{
		Data.GarrisonNpcId = PendingGarrisonNpcId;
	}
	return Data;
}

void ALDWatchtower::ImportState(const FLDWatchtowerSaveData& Data)
{
	ClearAlert(/*bBroadcast=*/false); // 警报状态不进存档，首拍重判
	bEnabled = Data.bEnabled;
	AssignedGarrison.Reset();
	bGarrisonedCached = false;
	// 驻守 NPC 按 NpcId 挂起解析（本体可能尚未流式加载，
	// ScanOnce 每拍重试；解析成功且走进范围时广播生效）
	PendingGarrisonNpcId = Data.GarrisonNpcId;
	RefreshVisual();
}

void ALDWatchtower::ScanOnce()
{
	bNight = ResolveIsNight();

	// 读档挂起的驻守指派解析（仅挂起期间才扫 NPC，解析完即停）
	if (!PendingGarrisonNpcId.IsNone() && !AssignedGarrison.IsValid())
	{
		TArray<AActor*> NpcActors;
		UGameplayStatics::GetAllActorsOfClass(this,
			ALDCampNpcCharacter::StaticClass(), NpcActors);
		for (AActor* Actor : NpcActors)
		{
			ALDCampNpcCharacter* Npc = Cast<ALDCampNpcCharacter>(Actor);
			if (Npc && Npc->NpcId == PendingGarrisonNpcId)
			{
				if (Npc->IsAlive())
				{
					AssignedGarrison = Npc;
				}
				// 找到本体（无论死活）即结束挂起：死者不再重试
				PendingGarrisonNpcId = NAME_None;
				break;
			}
		}
	}
	// 驻守 NPC 死亡：清指派并广播失效（尸体还在时弱引用
	// 仍有效，靠 IsAlive 判定；本体销毁则弱引用自动失效）
	if (ALDCampNpcCharacter* Npc = AssignedGarrison.Get())
	{
		if (!Npc->IsAlive())
		{
			AssignedGarrison.Reset();
			ULDSaveSubsystem::MarkDirty(this);
			if (bGarrisonedCached)
			{
				bGarrisonedCached = false;
				OnGarrisonChanged.Broadcast(this, Npc, false);
			}
		}
	}
	RefreshGarrisonState();

	// 停用/损坏/必须驻守且无人：整拍跳过感染者扫描省电，
	// 激活中的警报解除（驻守失效同理）
	const float Radius = GetEffectiveAlertRadius();
	if (!bEnabled || IsBroken() || Radius <= 0.f)
	{
		ClearAlert(/*bBroadcast=*/true);
		RefreshVisual();
		return;
	}

	// 半径扫描：只认 ALDInfectedCharacter（含 Boss 子类），
	// 玩家/NPC/动物天然不在此类内不误报。1Hz + 距离平方
	// 裁剪（不开方），候选数以刷怪上限计，手机可承受。
	const FVector TowerLoc = GetActorLocation();
	const float RadiusSq = Radius * Radius;
	TArray<AActor*> InfectedActors;
	UGameplayStatics::GetAllActorsOfClass(this,
		ALDInfectedCharacter::StaticClass(), InfectedActors);
	int32 FoundCount = 0;
	AActor* FoundNearest = nullptr;
	float FoundNearestDistSq = TNumericLimits<float>::Max();
	for (AActor* Actor : InfectedActors)
	{
		ALDInfectedCharacter* Infected = Cast<ALDInfectedCharacter>(Actor);
		if (!Infected || !Infected->Survival
			|| !Infected->Survival->IsAlive())
		{
			continue; // 尸体/对象池回收待命体不警报
		}
		const float DistSq = FVector::DistSquared2D(
			Infected->GetActorLocation(), TowerLoc);
		if (DistSq > RadiusSq)
		{
			continue;
		}
		++FoundCount;
		if (DistSq < FoundNearestDistSq)
		{
			FoundNearestDistSq = DistSq;
			FoundNearest = Infected;
		}
	}

	ThreatCount = FoundCount;
	if (FoundCount == 0)
	{
		ClearAlert(/*bBroadcast=*/true);
	}
	else
	{
		NearestThreat = FoundNearest;
		NearestThreatLocation = FoundNearest->GetActorLocation();
		const double Now = GetWorld() ? GetWorld()->GetTimeSeconds() : 0.0;
		// 边沿升起必发；持续期间威胁数增加、或满重播间隔才重发
		if (!bAlertActive || FoundCount > LastBroadcastThreatCount
			|| Now - LastAlertBroadcastTime >= ReAlertCooldownSeconds)
		{
			RaiseAlert(FoundNearest, FoundCount, NearestThreatLocation);
		}
		else
		{
			bAlertActive = true; // 持续激活但本拍不重播（防刷屏）
		}
	}
	RefreshVisual();
}

bool ALDWatchtower::ResolveIsNight()
{
	if (ALDDayNightCycle* DayNight = CachedDayNight.Get())
	{
		return DayNight->IsNight();
	}
	if (DayNightRetryCountdown > 0)
	{
		--DayNightRetryCountdown;
		return bAssumeNightWhenNoDayNight;
	}
	TArray<AActor*> DayNightActors;
	UGameplayStatics::GetAllActorsOfClass(this,
		ALDDayNightCycle::StaticClass(), DayNightActors);
	if (DayNightActors.Num() > 0)
	{
		CachedDayNight = Cast<ALDDayNightCycle>(DayNightActors[0]);
		if (CachedDayNight.IsValid())
		{
			return CachedDayNight->IsNight();
		}
	}
	// 关卡无昼夜系统：隔 10 拍（约 10 秒）才重试查找，
	// 防每拍全图扫一遍找不存在的 Actor
	DayNightRetryCountdown = 10;
	return bAssumeNightWhenNoDayNight;
}

void ALDWatchtower::RefreshGarrisonState()
{
	const bool bNow = IsGarrisoned();
	if (bNow != bGarrisonedCached)
	{
		bGarrisonedCached = bNow;
		OnGarrisonChanged.Broadcast(this, AssignedGarrison.Get(), bNow);
		RefreshVisual(); // 灯笼亮度随驻守变
	}
}

void ALDWatchtower::RaiseAlert(AActor* NearestThreatActor,
	int32 InThreatCount, const FVector& ThreatLocation)
{
	bAlertActive = true;
	LastBroadcastThreatCount = InThreatCount;
	LastAlertBroadcastTime = GetWorld() ? GetWorld()->GetTimeSeconds() : 0.0;
	RefreshVisual();
	// 警钟：只在本函数（警报边沿/威胁增加/30s 重播节流内）
	// 触发，不逐拍敲；管理器 Alarm 类别再加每塔 4s 节流，
	// 威胁数逐秒递增时 Toast 照发、钟声不刷屏。默认路径走
	// Catalog 快捷入口，蓝图改路径走通用入口同类别；清空
	// AlarmSound 或资产缺失静默，Toast 与表现走委托。
	// 声源定位警钟本体（塔顶横梁处），无钟件时退回塔原点。
	// 警报激活/解除不标脏（瞬时状态，夜袭连环标脏会高频写盘）
	if (!AlarmSound.IsNull())
	{
		if (ULDAudioManager* Audio = ULDAudioManager::Get(this))
		{
			const FVector BellLocation = BellMesh
				? BellMesh->GetComponentLocation() : GetActorLocation();
			if (AlarmSound.ToSoftObjectPath().ToString()
				== TEXT("/Game/Audio/SFX/SC_WatchtowerAlarmBell.SC_WatchtowerAlarmBell"))
			{
				Audio->PlayWatchtowerAlarmBell(BellLocation, WatchtowerId);
			}
			else
			{
				Audio->PlayOneShotAtLocation(AlarmSound, BellLocation,
					ELDOneShotKind::Alarm, WatchtowerId, 0.95f);
			}
		}
	}
	OnAlertRaised.Broadcast(this, NearestThreatActor,
		InThreatCount, ThreatLocation);
}

void ALDWatchtower::ClearAlert(bool bBroadcast)
{
	const bool bWasActive = bAlertActive;
	bAlertActive = false;
	ThreatCount = 0;
	LastBroadcastThreatCount = 0;
	NearestThreat.Reset();
	NearestThreatLocation = GetActorLocation();
	if (bWasActive && bBroadcast)
	{
		RefreshVisual();
		OnAlertCleared.Broadcast(this);
	}
}

void ALDWatchtower::EnsureVisuals()
{
	UStaticMesh* Cube = LoadObject<UStaticMesh>(
		nullptr, TEXT("/Engine/BasicShapes/Cube.Cube"));
	UStaticMesh* Cylinder = LoadObject<UStaticMesh>(
		nullptr, TEXT("/Engine/BasicShapes/Cylinder.Cylinder"));
	int32 AssemblyIndex = 0;
	for (const FWatchtowerPartDef& Def : GetPartDefs())
	{
		UStaticMeshComponent* Comp = nullptr;
		UMaterialInstanceDynamic** TintSlot = nullptr;
		if (FCString::Strcmp(Def.Name, TEXT("Platform")) == 0)
		{
			Comp = Mesh;
			TintSlot = &PlatformTintMaterial;
		}
		else if (FCString::Strcmp(Def.Name, TEXT("Bell")) == 0)
		{
			Comp = BellMesh;
			TintSlot = &BellTintMaterial;
		}
		else if (FCString::Strcmp(Def.Name, TEXT("Flag")) == 0)
		{
			Comp = FlagMesh;
			TintSlot = &FlagTintMaterial;
		}
		else if (FCString::Strcmp(Def.Name, TEXT("Lantern")) == 0)
		{
			Comp = LanternMesh;
			TintSlot = &LanternTintMaterial;
		}
		else if (AssemblyParts.IsValidIndex(AssemblyIndex))
		{
			Comp = AssemblyParts[AssemblyIndex];
			TintSlot = &AssemblyTints[AssemblyIndex];
			++AssemblyIndex;
		}
		// 蓝图已指定网格时不覆盖（正式模型接管，同绊索口径）
		if (!Comp || Comp->GetStaticMesh())
		{
			continue;
		}
		UStaticMesh* Shape = Def.bCylinder ? Cylinder : Cube;
		if (!Shape)
		{
			continue; // 引擎基础形加载失败静默，逻辑不受影响
		}
		Comp->SetStaticMesh(Shape);
		Comp->SetRelativeLocation(Def.Location);
		Comp->SetRelativeRotation(Def.Rotation);
		Comp->SetRelativeScale3D(Def.SizeCm / 100.f);
		if (TintSlot)
		{
			// 警钟固定锈色；旗/灯笼状态色在 RefreshVisual 刷，
			// 这里先给平静色兜底（RefreshVisual 紧随其后）
			const FLinearColor Color =
				(FCString::Strcmp(Def.Name, TEXT("Bell")) == 0)
					? BellColor() : PartColor(Def.Color);
			ApplyPlaceholderTint(*TintSlot, Comp, Color);
		}
	}
	// 拼装刚落地：强制下一次 RefreshVisual 真刷状态色
	// （防 BeginPlay 前的指派/开关调用已把状态码写上、
	// 旗/灯却还停在部件表兜底色）
	AppliedVisualState = -1;
}

void ALDWatchtower::RefreshVisual()
{
	// 状态元组编码：只在翻转时写材质（1Hz 扫描不重复刷色）
	const int32 StateCode = (bAlertActive ? 1 : 0)
		| (bNight ? 2 : 0)
		| (bGarrisonedCached ? 4 : 0)
		| (bEnabled ? 8 : 0)
		| (IsBroken() ? 16 : 0);
	if (StateCode == AppliedVisualState)
	{
		return;
	}
	AppliedVisualState = StateCode;

	const bool bWorking = bEnabled && !IsBroken();
	FLinearColor FlagColor = FlagCalmColor();
	FLinearColor LanternColor = bNight
		? (bGarrisonedCached ? LanternNightColor() : LanternNightDimColor())
		: LanternDayColor();
	if (!bWorking)
	{
		FlagColor = FlagDisabledColor();
		LanternColor = LanternDisabledColor();
	}
	else if (bAlertActive)
	{
		FlagColor = FlagAlertColor();
		LanternColor = LanternAlertColor();
	}
	ApplyPlaceholderTint(FlagTintMaterial, FlagMesh, FlagColor);
	ApplyPlaceholderTint(LanternTintMaterial, LanternMesh, LanternColor);
}

void ALDWatchtower::ApplyPlaceholderTint(UMaterialInstanceDynamic*& Mid,
	UStaticMeshComponent* MeshComp, const FLinearColor& Color)
{
	if (!MeshComp)
	{
		return;
	}
	if (!Mid)
	{
		Mid = MeshComp->CreateDynamicMaterialInstance(0);
	}
	if (Mid)
	{
		Mid->SetVectorParameterValue(TEXT("Color"), Color);
		Mid->SetVectorParameterValue(TEXT("BaseColor"), Color);
		Mid->SetVectorParameterValue(TEXT("Tint"), Color);
	}
}

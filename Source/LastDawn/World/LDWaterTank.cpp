#include "World/LDWaterTank.h"
#include "Components/BoxComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/StaticMesh.h"
#include "Engine/World.h"
#include "GameFramework/Pawn.h"
#include "Kismet/GameplayStatics.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "Systems/LDSaveSubsystem.h"
#include "TimerManager.h"

DEFINE_LOG_CATEGORY_STATIC(LogLDWaterTank, Log, All);

namespace
{
// 占位拼装色（灰黄低饱和末世色，绝不白膜；FColor 为 sRGB，
// 构造 FLinearColor 时转线性，与织布机/雨水收集器占位色
// 同口径）。正式底座网格不染色，拼装件是常驻件恒染色。
FLinearColor BasePlaceholderColor() { return FLinearColor(FColor(102, 82, 58)); }  // 木褐台面
FLinearColor LegColor() { return FLinearColor(FColor(96, 76, 54)); }              // 支架腿深木
FLinearColor BraceColor() { return FLinearColor(FColor(114, 90, 62)); }           // 横撑木
FLinearColor TankBodyColor() { return FLinearColor(FColor(128, 92, 64)); }        // 锈铁罐体
FLinearColor TankBodyBrokenColor() { return FLinearColor(FColor(94, 64, 46)); }  // 破损深锈
FLinearColor TankLidColor() { return FLinearColor(FColor(110, 80, 58)); }         // 罐盖锈铁
FLinearColor BandColor() { return FLinearColor(FColor(82, 74, 66)); }             // 箍带暗铁
FLinearColor PipeColor() { return FLinearColor(FColor(92, 78, 62)); }             // 出水管/阀体
FLinearColor ValveHandleColor() { return FLinearColor(FColor(150, 96, 58)); }     // 阀门手柄锈橙
FLinearColor LevelSlotColor() { return FLinearColor(FColor(58, 54, 48)); }        // 水位槽暗底
FLinearColor WaterLevelColor() { return FLinearColor(FColor(96, 124, 128)); }     // 水位条灰蓝
FLinearColor LeakStainColor() { return FLinearColor(FColor(52, 58, 54)); }        // 漏水渍暗湿

// 布局表件名 -> 占位色（本体染色用；ghost 统一套绿/红
// 材质不读此表）。未知件名回退台面色不崩。
FLinearColor ColorForPart(const FName& PartName)
{
	if (PartName.ToString().StartsWith(TEXT("Leg")))
	{
		return LegColor();
	}
	if (PartName.ToString().StartsWith(TEXT("Brace")))
	{
		return BraceColor();
	}
	if (PartName == FName(TEXT("TankBody")))
	{
		return TankBodyColor();
	}
	if (PartName == FName(TEXT("TankLid")))
	{
		return TankLidColor();
	}
	if (PartName.ToString().StartsWith(TEXT("Band")))
	{
		return BandColor();
	}
	if (PartName == FName(TEXT("OutletPipe"))
		|| PartName == FName(TEXT("ValveBody"))
		|| PartName == FName(TEXT("ValveStem")))
	{
		return PipeColor();
	}
	if (PartName == FName(TEXT("ValveHandle")))
	{
		return ValveHandleColor();
	}
	if (PartName == FName(TEXT("LevelSlot")))
	{
		return LevelSlotColor();
	}
	return BasePlaceholderColor();
}
} // namespace

TArray<FLDItemAmount> ALDWaterTank::BuildCosts()
{
	// 木板做支架台面、废铁做锈铁罐体与阀门、纤维做密封绑扎；
	// 密封净水罐造价高于开敞集雨的雨水收集器（6/5/3）。Id
	// 实查物品表（Systems/LDItemTypes.cpp）：Plank 木板、
	// Scrap 废铁、Fiber 纤维、CleanWater 净水、DirtyWater
	// 浑水均存在。
	return { FLDItemAmount(TEXT("Plank"), 10),
		FLDItemAmount(TEXT("Scrap"), 8),
		FLDItemAmount(TEXT("Fiber"), 2) };
}

const TArray<FLDPreviewPartLayout>& ALDWaterTank::GetPlaceholderPartLayouts()
{
	// 静态表只建一次：本体构造与建造 ghost 共用。正面朝
	// +X（出水阀在 +X 面）：木台面底座、四腿木支架+四面
	// 横撑、锈铁罐体/罐盖/双道箍带、正面出水管+阀门、
	// 正面侧边水位槽。Cube 100cm 边长缩放口径。
	// BasePlatform 为底座，本体走继承的 Mesh 组件（见
	// 构造），ghost 按整表拼池内件形状一致。水位条/漏水
	// 渍不在表内（空罐无水位、完好无渍，与实放一致）。
	static const TArray<FLDPreviewPartLayout> Layouts = []()
	{
		TArray<FLDPreviewPartLayout> Table;
		auto Add = [&Table](const TCHAR* Name, const FVector& Location,
			const FVector& Scale,
			const FRotator& Rotation = FRotator::ZeroRotator)
		{
			FLDPreviewPartLayout Layout;
			Layout.PartName = FName(Name);
			Layout.Location = Location;
			Layout.Scale = Scale;
			Layout.Rotation = Rotation;
			Table.Add(Layout);
		};
		// 底座台面约 130x130x10cm，板心高 5cm
		Add(TEXT("BasePlatform"), FVector(0.f, 0.f, 5.f),
			FVector(1.3f, 1.3f, 0.1f));
		// 四腿约 12x12x42cm，位于罐体四角内侧（X/Y=+-45），
		// 腿顶托罐底（42cm）
		Add(TEXT("LegPXPY"), FVector(45.f, 45.f, 21.f),
			FVector(0.12f, 0.12f, 0.42f));
		Add(TEXT("LegPXNY"), FVector(45.f, -45.f, 21.f),
			FVector(0.12f, 0.12f, 0.42f));
		Add(TEXT("LegNXPY"), FVector(-45.f, 45.f, 21.f),
			FVector(0.12f, 0.12f, 0.42f));
		Add(TEXT("LegNXNY"), FVector(-45.f, -45.f, 21.f),
			FVector(0.12f, 0.12f, 0.42f));
		// 四面横撑约 8cm 方木，撑心高 18cm，连四腿防晃
		Add(TEXT("BraceFront"), FVector(45.f, 0.f, 18.f),
			FVector(0.08f, 0.9f, 0.08f));
		Add(TEXT("BraceBack"), FVector(-45.f, 0.f, 18.f),
			FVector(0.08f, 0.9f, 0.08f));
		Add(TEXT("BraceLeft"), FVector(0.f, 45.f, 18.f),
			FVector(0.9f, 0.08f, 0.08f));
		Add(TEXT("BraceRight"), FVector(0.f, -45.f, 18.f),
			FVector(0.9f, 0.08f, 0.08f));
		// 锈铁罐体约 96x96x104cm，罐底 42cm（支架上）、
		// 罐顶 146cm，体心高 94cm
		Add(TEXT("TankBody"), FVector(0.f, 0.f, 94.f),
			FVector(0.96f, 0.96f, 1.04f));
		// 罐盖约 104x104x10cm，盖心高 151cm，略探出罐体
		Add(TEXT("TankLid"), FVector(0.f, 0.f, 151.f),
			FVector(1.04f, 1.04f, 0.1f));
		// 双道箍带约 100x100x8cm，箍心高 62/126cm
		Add(TEXT("BandLower"), FVector(0.f, 0.f, 62.f),
			FVector(1.0f, 1.0f, 0.08f));
		Add(TEXT("BandUpper"), FVector(0.f, 0.f, 126.f),
			FVector(1.0f, 1.0f, 0.08f));
		// 水位槽约 4x10x88cm，正面侧边（X+ 面、Y=-32），
		// 槽心高 94cm；水位条在其外随存量缩放（见构造）
		Add(TEXT("LevelSlot"), FVector(49.f, -32.f, 94.f),
			FVector(0.04f, 0.1f, 0.88f));
		// 出水管约 28x12x12cm，正面下部伸出（X 48..76、
		// Y=18 避开水位槽），管心高 56cm
		Add(TEXT("OutletPipe"), FVector(62.f, 18.f, 56.f),
			FVector(0.28f, 0.12f, 0.12f));
		// 阀体约 14x18x18cm，管端（X=76）
		Add(TEXT("ValveBody"), FVector(76.f, 18.f, 56.f),
			FVector(0.14f, 0.18f, 0.18f));
		// 阀杆约 6x6x14cm，阀体上方，杆心高 68cm
		Add(TEXT("ValveStem"), FVector(76.f, 18.f, 68.f),
			FVector(0.06f, 0.06f, 0.14f));
		// 阀门手柄约 6x34x6cm，横置于阀杆顶（高 76cm），
		// 锈橙标交互点
		Add(TEXT("ValveHandle"), FVector(76.f, 18.f, 76.f),
			FVector(0.06f, 0.34f, 0.06f));
		return Table;
	}();
	return Layouts;
}

ALDWaterTank::ALDWaterTank()
{
	PrimaryActorTick.bCanEverTick = false; // 手机架构：低频定时器，不开 Tick

	// 旧单资源放置路径（ALDBuildPiece::TryPlace）的造价兜底；
	// 正式造价建议 BuildCosts()（木板+废铁+纤维），集成方登记建造表
	CostResource = TEXT("Plank");
	CostAmount = 10;
	MaxHealth = SuggestedMaxHealth;
	Health = MaxHealth;

	// 底座台面走继承的 Mesh 组件（建造 ghost 预览/占位盒口径
	// 与之对齐）；本类无碰撞，交互与防穿靠 HitBox（同织布机
	// 口径：正式网格简单碰撞不可靠，不靠它挡射线）
	if (Mesh)
	{
		Mesh->SetCollisionEnabled(ECollisionEnabled::NoCollision);
		Mesh->SetCastShadow(false); // 默认均衡档阴影预算留给建筑/角色
	}

	// 拼装件走共享布局表（与建造 ghost 实形同表，见
	// GetPlaceholderPartLayouts）：BasePlatform 落到继承的
	// Mesh（位置/缩放按布局表），其余进 AssemblyParts。
	// 蓝图指定正式底座网格时 BeginPlay 不覆盖 Mesh。
	for (const FLDPreviewPartLayout& Layout : GetPlaceholderPartLayouts())
	{
		if (Layout.PartName == FName(TEXT("BasePlatform")))
		{
			if (Mesh)
			{
				Mesh->SetRelativeLocation(Layout.Location);
				Mesh->SetRelativeScale3D(Layout.Scale);
				Mesh->SetRelativeRotation(Layout.Rotation);
			}
			continue;
		}
		UStaticMeshComponent* Part =
			CreateDefaultSubobject<UStaticMeshComponent>(*Layout.PartName.ToString());
		Part->SetupAttachment(RootComponent);
		Part->SetRelativeLocation(Layout.Location);
		Part->SetRelativeScale3D(Layout.Scale);
		Part->SetRelativeRotation(Layout.Rotation);
		Part->SetCollisionEnabled(ECollisionEnabled::NoCollision); // 碰撞归 HitBox
		Part->SetCastShadow(false);
		if (Layout.PartName == FName(TEXT("TankBody")))
		{
			TankBodyMesh = Part; // 破损改色单列指针
			TankBodyTintIndex = AssemblyParts.Num();
		}
		AssemblyParts.Add(Part);
	}
	AssemblyTintMaterials.SetNum(AssemblyParts.Num());

	// 水位条：水位槽外侧灰蓝竖条，高度随存量缩放（满高
	// 84cm、底高 52cm，见 RefreshVisual）；不在 ghost 布局
	// 表内（空罐无水位，与实放一致）
	WaterLevelMesh =
		CreateDefaultSubobject<UStaticMeshComponent>(TEXT("WaterLevelMesh"));
	WaterLevelMesh->SetupAttachment(RootComponent);
	WaterLevelMesh->SetRelativeLocation(FVector(51.5f, -32.f, 52.f));
	WaterLevelMesh->SetRelativeScale3D(FVector(0.03f, 0.07f, 0.01f));
	WaterLevelMesh->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	WaterLevelMesh->SetCastShadow(false);
	WaterLevelMesh->SetMobility(EComponentMobility::Movable); // 缩放/显隐需 Movable
	WaterLevelMesh->SetVisibility(false);

	// 漏水渍条：阀门下方罐面深色竖条，仅漏水时显示（静态
	// 显隐无粒子）；不在 ghost 布局表内（完好无渍）
	LeakStainMesh =
		CreateDefaultSubobject<UStaticMeshComponent>(TEXT("LeakStainMesh"));
	LeakStainMesh->SetupAttachment(RootComponent);
	LeakStainMesh->SetRelativeLocation(FVector(50.f, 18.f, 39.f));
	LeakStainMesh->SetRelativeScale3D(FVector(0.03f, 0.08f, 0.38f));
	LeakStainMesh->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	LeakStainMesh->SetCastShadow(false);
	LeakStainMesh->SetMobility(EComponentMobility::Movable); // 显隐需 Movable
	LeakStainMesh->SetVisibility(false);

	HitBox = CreateDefaultSubobject<UBoxComponent>(TEXT("HitBox"));
	HitBox->SetupAttachment(RootComponent);
	// 罐体约宽 130cm（台面）、高 156cm（含罐盖）、深含阀门
	// 约 140cm：盒体罩住整罐供射线命中与防穿罐，不挡感染者/
	// 战斗射线（储水罐不是掩体，与织布机同口径，只多挡 Pawn
	// 防玩家站进罐体）
	HitBox->InitBoxExtent(FVector(70.f, 68.f, 82.f));
	HitBox->SetRelativeLocation(FVector(10.f, 0.f, 82.f));
	HitBox->SetCollisionEnabled(ECollisionEnabled::QueryOnly);
	HitBox->SetCollisionObjectType(ECC_WorldStatic);
	HitBox->SetCollisionResponseToAllChannels(ECR_Ignore);
	HitBox->SetCollisionResponseToChannel(ECC_Visibility, ECR_Block);
	HitBox->SetCollisionResponseToChannel(ECC_Pawn, ECR_Block);
}

void ALDWaterTank::BeginPlay()
{
	Super::BeginPlay();
	if (TankId.IsNone())
	{
		// 自建件/手工摆放没填 Id：按落点坐标派生（10cm 粒度，
		// 建造吸附 300cm 网格下同点叠放才会撞，见存档结构注释）
		const FVector Loc = GetActorLocation();
		TankId = FName(*FString::Printf(TEXT("WaterTank_Built_%d_%d"),
			FMath::RoundToInt(Loc.X / 10.f), FMath::RoundToInt(Loc.Y / 10.f)));
	}
	// 新罐按 InitialWaterUnits 起步（读档后以存档为准
	// ImportState 覆盖；存档接入说明见存档结构注释，接入前
	// 读档回初始值为已知缺口）
	StoredWaterUnits = FMath::Clamp(InitialWaterUnits, 0.f,
		FMath::Max(CapacityUnits, 1.f));
	LeakProgress01 = 0.f;
	bLeakingCached = false;
	EnsurePlaceholderVisuals();
	RefreshLeakingCache(/*bBroadcast=*/false);
	RefreshVisual();
	RefreshTimer(); // 空罐不启表，注水后 ApplyStoredWater 再启
}

void ALDWaterTank::EndPlay(const EEndPlayReason::Type EndPlayReason)
{
	GetWorldTimerManager().ClearTimer(LeakTimer);
	Super::EndPlay(EndPlayReason);
}

bool ALDWaterTank::Interact(AActor* Interactor)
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
		return false; // 与织布机/雨水收集器 Interact 同口径：距离校验在被交互方
	}
	RefreshLeakingCache(/*bBroadcast=*/true); // 提示/分发前漏水状态对齐当刻
	RefreshVisual(); // 玩家已在跟前，水位条/漏水渍立即对齐当前状态
	if (OnTankInteractRequested.IsBound())
	{
		// 集成方按修理/注水/取水优先级分发（见委托注释）；
		// 无可做动作时由集成方 Toast 说明（无净水可存/满包
		// 等），本类不碰背包也无法判断玩家带了什么
		OnTankInteractRequested.Broadcast(this, Who);
		return true;
	}
	// 无监听不做免费兜底：注水/取水都要动背包（主角 Interact
	// 分支绑委托后正常玩法走不到这里）
	return false;
}

FText ALDWaterTank::GetStatusText() const
{
	// 优先级与集成方分发一致：破损漏水修理 > 存取水量
	if (IsBroken() && !IsEmpty())
	{
		return FText::FromString(FString::Printf(
			TEXT("储水罐破损漏水中，修理止漏（净水 %.1f/%.0f 份）"),
			StoredWaterUnits, FMath::Max(CapacityUnits, 1.f)));
	}
	if (IsBroken())
	{
		return FText::FromString(FString::Printf(
			TEXT("储水罐破损，修理后存水不漏（净水 %.1f/%.0f 份）"),
			StoredWaterUnits, FMath::Max(CapacityUnits, 1.f)));
	}
	if (IsFull())
	{
		return FText::FromString(FString::Printf(
			TEXT("储水罐已满，交互取净水（净水 %.0f/%.0f 份）"),
			StoredWaterUnits, FMath::Max(CapacityUnits, 1.f)));
	}
	if (IsEmpty())
	{
		return FText::FromString(FString::Printf(
			TEXT("储水罐（空罐，交互存入净水，容量 %.0f 份）"),
			FMath::Max(CapacityUnits, 1.f)));
	}
	return FText::FromString(FString::Printf(
		TEXT("储水罐（净水 %.1f/%.0f 份，交互存取净水）"),
		StoredWaterUnits, FMath::Max(CapacityUnits, 1.f)));
}

ELDWaterTankWaterKind ALDWaterTank::ClassifyWaterItemId(FName ItemId) const
{
	if (!ItemId.IsNone() && ItemId == CleanWaterItemId)
	{
		return ELDWaterTankWaterKind::Clean;
	}
	if (!ItemId.IsNone() && ItemId == DirtyWaterItemId)
	{
		return ELDWaterTankWaterKind::Dirty;
	}
	return ELDWaterTankWaterKind::Unknown;
}

FText ALDWaterTank::GetFillRejectReasonText(ELDWaterTankFillRejectReason Reason)
{
	switch (Reason)
	{
	case ELDWaterTankFillRejectReason::Full:
		return FText::FromString(TEXT("储水罐已满，注不进净水"));
	case ELDWaterTankFillRejectReason::DirtyWaterNotAllowed:
		return FText::FromString(TEXT("储水罐只存净水，浑水先净化再存"));
	case ELDWaterTankFillRejectReason::UnknownWaterKind:
		return FText::FromString(TEXT("这不是能存入储水罐的净水"));
	case ELDWaterTankFillRejectReason::InvalidAmount:
		return FText::FromString(TEXT("没有可存入的净水"));
	default:
		return FText::GetEmpty();
	}
}

int32 ALDWaterTank::TryFillCleanWater(int32 Units, AActor* Interactor)
{
	const int32 Added = FMath::Min(FMath::Max(Units, 0), GetFreeWholeUnits());
	if (Added <= 0)
	{
		return 0; // 满罐/请求<=0：不注入，集成方不扣包不吞水
	}
	ApplyStoredWater(StoredWaterUnits + static_cast<float>(Added),
		/*bBroadcastEvents=*/true);
	// 注水动了背包与罐内水量，标脏合并自动存（漏水推进不
	// 标脏，口径见存档结构注释）
	ULDSaveSubsystem::MarkDirty(this);
	OnWaterDeposited.Broadcast(this, Interactor, Added);
	return Added;
}

FLDWaterTankFillResult ALDWaterTank::TryFillByItemId(FName ItemId, int32 Units,
	AActor* Interactor)
{
	FLDWaterTankFillResult Result;
	if (Units <= 0)
	{
		Result.RejectReason = ELDWaterTankFillRejectReason::InvalidAmount;
		return Result;
	}
	// 水质守卫：只存净水，浑水/未知 Id 拒绝且不改罐内水量
	//（防一桶浑水污染整罐净水，见类注释）
	switch (ClassifyWaterItemId(ItemId))
	{
	case ELDWaterTankWaterKind::Dirty:
		Result.RejectReason = ELDWaterTankFillRejectReason::DirtyWaterNotAllowed;
		return Result;
	case ELDWaterTankWaterKind::Unknown:
		Result.RejectReason = ELDWaterTankFillRejectReason::UnknownWaterKind;
		return Result;
	default:
		break;
	}
	Result.AddedUnits = TryFillCleanWater(Units, Interactor);
	if (Result.AddedUnits <= 0)
	{
		Result.RejectReason = ELDWaterTankFillRejectReason::Full;
	}
	return Result;
}

int32 ALDWaterTank::TryTakeCleanWater(int32 MaxUnits, AActor* Interactor)
{
	const int32 Taken = FMath::Min(GetTakeableUnits(),
		FMath::Max(MaxUnits, 0));
	if (Taken <= 0)
	{
		return 0; // 空罐/满包（容量 0）：不扣罐内水，剩余留罐
	}
	ApplyStoredWater(StoredWaterUnits - static_cast<float>(Taken),
		/*bBroadcastEvents=*/true);
	ULDSaveSubsystem::MarkDirty(this);
	OnWaterTaken.Broadcast(this, Interactor, Taken);
	return Taken;
}

float ALDWaterTank::TryDrawWater(float Units)
{
	// 设施小数抽水（灌溉塔口径对齐见头文件）：抽多少扣多少，
	// 不广播取水事件、不标脏，跨整数份由 ApplyStoredWater
	// 广播水位事件
	const float Drawn = FMath::Min(FMath::Max(Units, 0.f),
		FMath::Max(StoredWaterUnits, 0.f));
	if (Drawn <= 0.f)
	{
		return 0.f; // 空罐/请求<=0：不编造水量
	}
	ApplyStoredWater(StoredWaterUnits - Drawn, /*bBroadcastEvents=*/true);
	return Drawn;
}

float ALDWaterTank::TryAddWater(float Units)
{
	// 设施小数注水（净水专用口，来源水质由调用方保证，见
	// 头文件）：注到容量上限为止，满罐返回 0 不吞
	const float Free = FMath::Max(
		FMath::Max(CapacityUnits, 1.f) - StoredWaterUnits, 0.f);
	const float Added = FMath::Min(FMath::Max(Units, 0.f), Free);
	if (Added <= 0.f)
	{
		return 0.f;
	}
	ApplyStoredWater(StoredWaterUnits + Added, /*bBroadcastEvents=*/true);
	return Added;
}

void ALDWaterTank::SimulateSeconds(float Seconds, bool bIgnoreBroken)
{
	const bool bBroken = bIgnoreBroken ? false : IsBroken();
	const float Step = FMath::Max(CheckIntervalSeconds, 1.f);
	float Remaining = FMath::Max(Seconds, 0.f);
	int32 Guard = 0;
	while (Remaining > 0.f && Guard++ < 100000)
	{
		const float Dt = FMath::Min(Step, Remaining);
		StepLeak(Dt, bBroken);
		Remaining -= Dt;
		if (!bBroken || IsEmpty())
		{
			break; // 未破损只清进度/已漏空，后续步进无事可做
		}
	}
	RefreshLeakingCache(/*bBroadcast=*/true);
	RefreshTimer();
	RefreshVisual();
}

bool ALDWaterTank::RefreshLeakState()
{
	if (!IsBroken())
	{
		LeakProgress01 = 0.f; // 修回破损线以上：裂口已封，清进度
	}
	const bool bLeaking = RefreshLeakingCache(/*bBroadcast=*/true);
	RefreshTimer(); // 破损起漏时保证跑表推进，漏空自动停表
	RefreshVisual();
	return bLeaking;
}

void ALDWaterTank::SetStoredWaterUnits(float Units)
{
	// 存档/集成直写口：不广播注水/取水/水位事件、不标脏
	//（口径见头文件），视觉与定时器照常对齐
	ApplyStoredWater(Units, /*bBroadcastEvents=*/false);
}

int32 ALDWaterTank::GetTakeableUnits() const
{
	// 小数余量不算一份净水；加小 epsilon 防浮点误差把
	// 19.999999 误判成 19 份
	return FMath::Max(FMath::FloorToInt(StoredWaterUnits + 0.0001f), 0);
}

int32 ALDWaterTank::GetFreeWholeUnits() const
{
	const float Free = FMath::Max(
		FMath::Max(CapacityUnits, 1.f) - StoredWaterUnits, 0.f);
	return FMath::Max(FMath::FloorToInt(Free + 0.0001f), 0);
}

float ALDWaterTank::GetFill01() const
{
	return FMath::Clamp(StoredWaterUnits
		/ FMath::Max(CapacityUnits, 1.f), 0.f, 1.f);
}

bool ALDWaterTank::IsBroken() const
{
	// 破损线同织布机/雨水收集器口径：耐久 <= 上限 30% 漏水。
	// MaxHealth 异常（<=0）时按未破损处理不锁死设施
	return MaxHealth > 0.f
		&& Health <= MaxHealth * FMath::Clamp(BrokenHealthFraction, 0.f, 1.f);
}

FLDWaterTankSaveData ALDWaterTank::ExportState() const
{
	FLDWaterTankSaveData Data;
	Data.TankId = TankId;
	Data.Location = GetActorLocation();
	Data.Rotation = GetActorRotation();
	Data.Health = Health;
	Data.StoredWaterUnits = StoredWaterUnits;
	Data.LeakProgress01 = LeakProgress01;
	return Data;
}

void ALDWaterTank::ImportState(const FLDWaterTankSaveData& Data)
{
	// TankId 以本罐配置/派生为准不被存档覆盖；Location/
	// Rotation 不传送（落点以建造重生/关卡为准，同织布机
	// 口径），只校验偏差：存档落点与本罐相距超一格
	//（300cm 建造网格）多半是对错号/关卡改版，记日志
	// 供排查，状态照常恢复不丢水；Health >=0 才钳制恢复
	//（-1 未记录不覆盖）
	if (!Data.Location.IsNearlyZero()
		&& FVector::Dist2D(Data.Location, GetActorLocation()) > 300.f)
	{
		UE_LOG(LogLDWaterTank, Warning,
			TEXT("WaterTank %s ImportState location deviation %.0fcm (save %s, actor %s), state applied without teleport"),
			*TankId.ToString(),
			FVector::Dist2D(Data.Location, GetActorLocation()),
			*Data.Location.ToString(), *GetActorLocation().ToString());
	}
	if (Data.Health >= 0.f)
	{
		Health = FMath::Clamp(Data.Health, 0.f, FMath::Max(MaxHealth, 1.f));
	}
	LeakProgress01 = FMath::Clamp(Data.LeakProgress01, 0.f, 1.f);
	// 直接落状态不广播事件：读档恢复不该被任务/UI 误报成
	// 新事件（同织布机 ImportState 口径），也不标脏；
	// ApplyStoredWater 内含钳制/刷视觉/启停定时器
	ApplyStoredWater(Data.StoredWaterUnits, /*bBroadcastEvents=*/false);
	RefreshVisual(); // 耐久恢复后罐体破损色对齐（Apply 只刷水位）
}

void ALDWaterTank::LeakCheck()
{
	const bool bWasLeaking = bLeakingCached;
	StepLeak(FMath::Max(CheckIntervalSeconds, 1.f), IsBroken());
	const bool bNowLeaking = RefreshLeakingCache(/*bBroadcast=*/true);
	if (bNowLeaking != bWasLeaking)
	{
		RefreshVisual(); // 漏水渍/罐体色随状态翻转对齐
	}
	RefreshTimer(); // 漏空即停表，回到零轮询
}

void ALDWaterTank::StepLeak(float DeltaSeconds, bool bBroken)
{
	if (DeltaSeconds <= 0.f)
	{
		return;
	}
	if (!bBroken)
	{
		LeakProgress01 = 0.f; // 修好停漏：未攒满的进度清零
		return;
	}
	if (IsEmpty())
	{
		LeakProgress01 = 0.f; // 无水可漏，不攒进度等注水后连漏
		return;
	}
	// 攒满 1 游戏小时漏 1 份（只扣罐内、钳到余量不外溢；
	// 余量不足 1 份时漏光余量）。漏水扣份不标脏（见存档
	// 注释），靠下一次存档捕获当刻值
	LeakProgress01 += DeltaSeconds / FMath::Max(GameHourSeconds, 1.f);
	while (LeakProgress01 >= 1.f && !IsEmpty())
	{
		LeakProgress01 -= 1.f;
		const float Leaked = FMath::Min(1.f, StoredWaterUnits);
		ApplyStoredWater(StoredWaterUnits - Leaked,
			/*bBroadcastEvents=*/true);
	}
	if (IsEmpty())
	{
		LeakProgress01 = 0.f;
	}
}

bool ALDWaterTank::RefreshLeakingCache(bool bBroadcast)
{
	const bool bLeaking = IsLeaking();
	if (bLeaking != bLeakingCached)
	{
		bLeakingCached = bLeaking;
		if (bBroadcast)
		{
			OnLeakingChanged.Broadcast(this, bLeakingCached);
		}
	}
	return bLeakingCached;
}

void ALDWaterTank::RefreshTimer()
{
	UWorld* World = GetWorld();
	if (!World)
	{
		return;
	}
	FTimerManager& Timers = World->GetTimerManager();
	if (IsEmpty())
	{
		Timers.ClearTimer(LeakTimer);
	}
	else if (!Timers.IsTimerActive(LeakTimer))
	{
		const float Interval = FMath::Max(CheckIntervalSeconds, 1.f);
		// 首拍随机错峰：多台储水罐不与雨水收集器/织布机同帧齐跳
		Timers.SetTimer(LeakTimer, this,
			&ALDWaterTank::LeakCheck, Interval, /*bLoop=*/true,
			/*FirstDelay=*/FMath::FRandRange(0.1f, Interval));
	}
}

void ALDWaterTank::ApplyStoredWater(float NewUnits, bool bBroadcastEvents)
{
	const int32 OldWholeUnits = GetTakeableUnits();
	StoredWaterUnits = FMath::Clamp(NewUnits, 0.f,
		FMath::Max(CapacityUnits, 1.f));
	if (bBroadcastEvents && GetTakeableUnits() != OldWholeUnits)
	{
		// 整数份变化才广播水位事件（小数变化不刷屏，同雨水
		// 收集器口径）；注水/取水事件由各自入口另行广播
		OnWaterLevelChanged.Broadcast(this, GetFill01());
	}
	RefreshLeakingCache(bBroadcastEvents);
	RefreshVisual(); // 存取时刷新水位条（纯静态缩放，无 Tick）
	RefreshTimer();
}

void ALDWaterTank::EnsurePlaceholderVisuals()
{
	// 引擎内置 Cube（100cm 边长，与织布机占位同口径）：
	// 正式网格未导入/未指定时仍有实体+末世染色，不隐形
	// 不白膜。加载失败静默（储水罐数值照常运转）。
	UStaticMesh* Cube = LoadObject<UStaticMesh>(
		nullptr, TEXT("/Engine/BasicShapes/Cube.Cube"));
	if (!Cube)
	{
		return;
	}
	// 底座台面：蓝图已指定正式网格不动；否则占位 Cube+木褐
	// 染色（BeginPlay 先于建造组件占位盒检查，HasMesh 为真
	// 不会被通用占位盒覆盖，同织布机口径）
	if (Mesh && !Mesh->GetStaticMesh())
	{
		Mesh->SetStaticMesh(Cube);
		ApplyPlaceholderTint(BaseTintMaterial, Mesh, BasePlaceholderColor());
	}
	// 拼装件与布局表同序（BasePlatform 已落 Mesh 跳过）：
	// 按件名染色，蓝图已给组件指定网格时不覆盖
	int32 AssemblyIndex = 0;
	for (const FLDPreviewPartLayout& Layout : GetPlaceholderPartLayouts())
	{
		if (Layout.PartName == FName(TEXT("BasePlatform")))
		{
			continue;
		}
		if (!AssemblyParts.IsValidIndex(AssemblyIndex))
		{
			break;
		}
		UStaticMeshComponent* Part = AssemblyParts[AssemblyIndex];
		if (Part && !Part->GetStaticMesh())
		{
			Part->SetStaticMesh(Cube);
			ApplyPlaceholderTint(AssemblyTintMaterials[AssemblyIndex],
				Part, ColorForPart(Layout.PartName));
		}
		++AssemblyIndex;
	}
	if (WaterLevelMesh && !WaterLevelMesh->GetStaticMesh())
	{
		WaterLevelMesh->SetStaticMesh(Cube);
		ApplyPlaceholderTint(LevelTintMaterial,
			WaterLevelMesh, WaterLevelColor());
	}
	if (LeakStainMesh && !LeakStainMesh->GetStaticMesh())
	{
		LeakStainMesh->SetStaticMesh(Cube);
		ApplyPlaceholderTint(StainTintMaterial,
			LeakStainMesh, LeakStainColor());
	}
}

void ALDWaterTank::RefreshVisual()
{
	if (WaterLevelMesh)
	{
		// 水位条随存量缩放：满高 84cm（底高 52cm、顶高
		// 136cm，在水位槽 88cm 内），中心高随高度上移使
		// 底边钉在 52cm；空罐隐藏。纯静态缩放，只在存取/
		// 抽注/漏水扣份时刷新，无 Tick
		const float Fill = GetFill01();
		WaterLevelMesh->SetVisibility(Fill > 0.001f);
		if (Fill > 0.001f)
		{
			const float HeightCm = 84.f * Fill;
			WaterLevelMesh->SetRelativeScale3D(
				FVector(0.03f, 0.07f, HeightCm / 100.f));
			WaterLevelMesh->SetRelativeLocation(
				FVector(51.5f, -32.f, 52.f + HeightCm * 0.5f));
		}
	}
	if (LeakStainMesh)
	{
		LeakStainMesh->SetVisibility(IsLeaking());
	}
	// 罐体破损转深锈色（只染占位罐体：AssemblyTintMaterials
	// 对应项为空说明蓝图给了正式网格，不覆盖其材质）
	if (TankBodyMesh && AssemblyTintMaterials.IsValidIndex(TankBodyTintIndex)
		&& AssemblyTintMaterials[TankBodyTintIndex])
	{
		ApplyPlaceholderTint(AssemblyTintMaterials[TankBodyTintIndex],
			TankBodyMesh,
			IsBroken() ? TankBodyBrokenColor() : TankBodyColor());
	}
}

void ALDWaterTank::ApplyPlaceholderTint(UMaterialInstanceDynamic*& Mid,
	UStaticMeshComponent* MeshComp, const FLinearColor& Color)
{
	if (!MeshComp)
	{
		return;
	}
	if (!Mid)
	{
		// 基础形自带 BasicShapeMaterial（Color 参数）；MID 只建
		// 一次缓存复用，后续只改参数，不每拍新建材质（手机内存）
		Mid = MeshComp->CreateDynamicMaterialInstance(0);
	}
	if (Mid)
	{
		// 同名参数全写：BasicShapeMaterial 认 Color，带
		// BaseColor/Tint 参数的母材质也生效，无同名参数则无-op
		// （与织布机占位色同口径）
		Mid->SetVectorParameterValue(TEXT("Color"), Color);
		Mid->SetVectorParameterValue(TEXT("BaseColor"), Color);
		Mid->SetVectorParameterValue(TEXT("Tint"), Color);
	}
}

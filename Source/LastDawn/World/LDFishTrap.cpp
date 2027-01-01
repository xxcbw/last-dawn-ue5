#include "World/LDFishTrap.h"
#include "Components/BoxComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/StaticMesh.h"
#include "Engine/World.h"
#include "GameFramework/Pawn.h"
#include "Kismet/GameplayStatics.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "Systems/LDSaveSubsystem.h"
#include "TimerManager.h"

DEFINE_LOG_CATEGORY_STATIC(LogLDFishTrap, Log, All);

namespace
{
// 占位拼装色（灰黄低饱和末世色，绝不白膜；FColor 为 sRGB，
// 构造 FLinearColor 时转线性，与织布机/钓点占位色同口径）。
// 正式笼底网格不染色，拼装件是常驻件恒染色。
FLinearColor BasePlaceholderColor() { return FLinearColor(FColor(132, 112, 76)); }  // 竹黄笼底
FLinearColor RibColor() { return FLinearColor(FColor(150, 132, 92)); }              // 编笼竖条竹篾
FLinearColor HoopColor() { return FLinearColor(FColor(118, 98, 66)); }              // 横箍深竹
FLinearColor FunnelColor() { return FLinearColor(FColor(140, 122, 86)); }           // 漏斗口斜条
FLinearColor BuoyColor() { return FLinearColor(FColor(156, 96, 64)); }              // 浮标锈橙
FLinearColor RopeColor() { return FLinearColor(FColor(168, 152, 120)); }            // 绳索浅麻
FLinearColor StakeColor() { return FLinearColor(FColor(96, 76, 54)); }              // 岸边木桩深木
FLinearColor FishPileColor() { return FLinearColor(FColor(128, 138, 140)); }        // 鱼堆灰银低饱和
FLinearColor MeatBaitColor() { return FLinearColor(FColor(138, 84, 72)); }          // 生肉饵暗红褐
FLinearColor HerbBaitColor() { return FLinearColor(FColor(110, 122, 78)); }         // 草药饵橄榄绿
FLinearColor BrokenBaitColor() { return FLinearColor(FColor(126, 116, 100)); }      // 破损停工灰褐

// 布局表件名 -> 占位色（本体染色用；ghost 统一套绿/红
// 材质不读此表）。未知件名回退笼底色不崩。
FLinearColor ColorForPart(const FName& PartName)
{
	const FString Name = PartName.ToString();
	if (Name.StartsWith(TEXT("Rib")))
	{
		return RibColor();
	}
	if (Name.StartsWith(TEXT("Hoop")))
	{
		return HoopColor();
	}
	if (Name.StartsWith(TEXT("FunnelSlat")))
	{
		return FunnelColor();
	}
	if (PartName == FName(TEXT("Buoy")))
	{
		return BuoyColor();
	}
	if (PartName == FName(TEXT("Rope")) || PartName == FName(TEXT("TieRope")))
	{
		return RopeColor();
	}
	if (PartName == FName(TEXT("Stake")))
	{
		return StakeColor();
	}
	return BasePlaceholderColor();
}
} // namespace

TArray<FLDItemAmount> ALDFishTrap::BuildCosts()
{
	// 木板做笼框、纤维编笼绳、废铁做坠石扣/铰链；造价与
	// 织布机同档加工设施。Id 实查物品表（Systems/
	// LDItemTypes.cpp）：Plank 木板、Fiber 纤维、Scrap
	// 废铁均存在；渔获 RawFish 与饵料 RawMeat/Herb 同表已有。
	return { FLDItemAmount(TEXT("Plank"), 6),
		FLDItemAmount(TEXT("Fiber"), 4),
		FLDItemAmount(TEXT("Scrap"), 2) };
}

const TArray<FLDPreviewPartLayout>& ALDFishTrap::GetPlaceholderPartLayouts()
{
	// 静态表只建一次：本体构造与建造 ghost 共用。正面朝
	// +X（水面方向，浮标在 +X 前方）：竹木笼底、编笼竖条
	// 围一圈、两道横箍、+X 面漏斗口斜条、浮标+绳索、-X
	// 岸边木桩。Cube 100cm 边长缩放口径。CageBase 为笼底，
	// 本体走继承的 Mesh 组件（见构造），ghost 按整表拼
	// 池内件形状一致。鱼堆/饵料块不在表内（空笼无鱼无饵，
	// 与实放一致）。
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
		// 笼底约 90x70x8cm，底心高 4cm（笼体约 90 深 x 70 宽 x 55 高）
		Add(TEXT("CageBase"), FVector(0.f, 0.f, 4.f),
			FVector(0.9f, 0.7f, 0.08f));
		// 编笼竖条：前后两面（X=+-42）各 5 条、左右两面
		//（Y=+-32）各 3 条，约 3x3x50cm，条心高 30cm
		for (int32 Index = 0; Index < 5; ++Index)
		{
			const float Y = -28.f + 14.f * static_cast<float>(Index);
			Add(*FString::Printf(TEXT("RibFront%d"), Index),
				FVector(42.f, Y, 30.f), FVector(0.03f, 0.03f, 0.5f));
			Add(*FString::Printf(TEXT("RibBack%d"), Index),
				FVector(-42.f, Y, 30.f), FVector(0.03f, 0.03f, 0.5f));
		}
		for (int32 Index = 0; Index < 3; ++Index)
		{
			const float X = -28.f + 28.f * static_cast<float>(Index);
			Add(*FString::Printf(TEXT("RibLeft%d"), Index),
				FVector(X, -32.f, 30.f), FVector(0.03f, 0.03f, 0.5f));
			Add(*FString::Printf(TEXT("RibRight%d"), Index),
				FVector(X, 32.f, 30.f), FVector(0.03f, 0.03f, 0.5f));
		}
		// 横箍两道（高 18/48cm）：前后左右四边细条围笼
		for (int32 Level = 0; Level < 2; ++Level)
		{
			const float Z = Level == 0 ? 18.f : 48.f;
			Add(*FString::Printf(TEXT("HoopFront%d"), Level),
				FVector(42.f, 0.f, Z), FVector(0.04f, 0.68f, 0.04f));
			Add(*FString::Printf(TEXT("HoopBack%d"), Level),
				FVector(-42.f, 0.f, Z), FVector(0.04f, 0.68f, 0.04f));
			Add(*FString::Printf(TEXT("HoopLeft%d"), Level),
				FVector(0.f, -32.f, Z), FVector(0.88f, 0.04f, 0.04f));
			Add(*FString::Printf(TEXT("HoopRight%d"), Level),
				FVector(0.f, 32.f, Z), FVector(0.88f, 0.04f, 0.04f));
		}
		// 漏斗口斜条 4 条：+X 面向笼内收口（鱼进得来出不去），
		// 绕 Y 轴倾斜约 35 度，条心在笼口内侧
		for (int32 Index = 0; Index < 4; ++Index)
		{
			const float Y = -21.f + 14.f * static_cast<float>(Index);
			Add(*FString::Printf(TEXT("FunnelSlat%d"), Index),
				FVector(30.f, Y, 30.f), FVector(0.03f, 0.03f, 0.42f),
				FRotator(35.f, 0.f, 0.f));
		}
		// 浮标约 22x22x18cm，+X 水面处（笼口前方约 70cm），
		// 标心高 26cm（半浮水面口径，岸边摆放近似）
		Add(TEXT("Buoy"), FVector(115.f, 0.f, 26.f),
			FVector(0.22f, 0.22f, 0.18f));
		// 绳索：笼口到浮标的细长条（约 70cm，略下垂倾斜）
		Add(TEXT("Rope"), FVector(78.f, 0.f, 34.f),
			FVector(0.72f, 0.025f, 0.025f), FRotator(-8.f, 0.f, 0.f));
		// 岸边木桩约 10x10x70cm，-X 后方，桩心高 35cm
		Add(TEXT("Stake"), FVector(-72.f, 0.f, 35.f),
			FVector(0.1f, 0.1f, 0.7f));
		// 系笼绳：木桩到笼背的细长条
		Add(TEXT("TieRope"), FVector(-57.f, 0.f, 44.f),
			FVector(0.32f, 0.025f, 0.025f), FRotator(12.f, 0.f, 0.f));
		return Table;
	}();
	return Layouts;
}

ALDFishTrap::ALDFishTrap()
{
	PrimaryActorTick.bCanEverTick = false; // 手机架构：低频定时器，不开 Tick

	// 旧单资源放置路径（ALDBuildPiece::TryPlace）的造价兜底；
	// 正式造价建议 BuildCosts()（木板+纤维+废铁），集成方登记建造表
	CostResource = TEXT("Plank");
	CostAmount = 6;
	MaxHealth = SuggestedMaxHealth;
	Health = MaxHealth;

	// 笼底走继承的 Mesh 组件（建造 ghost 预览/占位盒口径与之
	// 对齐）；本类无碰撞，交互与防穿靠 HitBox（同织布机口径：
	// 正式网格简单碰撞不可靠，不靠它挡射线）
	if (Mesh)
	{
		Mesh->SetCollisionEnabled(ECollisionEnabled::NoCollision);
		Mesh->SetCastShadow(false); // 默认均衡档阴影预算留给建筑/角色
	}

	// 拼装件走共享布局表（与建造 ghost 实形同表，见
	// GetPlaceholderPartLayouts）：CageBase 落到继承的
	// Mesh（位置/缩放按布局表），其余进 AssemblyParts。
	// 蓝图指定正式笼底网格时 BeginPlay 不覆盖 Mesh。
	for (const FLDPreviewPartLayout& Layout : GetPlaceholderPartLayouts())
	{
		if (Layout.PartName == FName(TEXT("CageBase")))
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
		AssemblyParts.Add(Part);
	}
	AssemblyTintMaterials.SetNum(AssemblyParts.Num());

	// 笼内鱼堆：笼底上方灰银扁堆，有鱼才显；不在 ghost
	// 布局表内（空笼无鱼，与实放一致）
	FishPileMesh =
		CreateDefaultSubobject<UStaticMeshComponent>(TEXT("FishPileMesh"));
	FishPileMesh->SetupAttachment(RootComponent);
	FishPileMesh->SetRelativeLocation(FVector(-8.f, 0.f, 14.f));
	FishPileMesh->SetRelativeScale3D(FVector(0.44f, 0.36f, 0.12f));
	FishPileMesh->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	FishPileMesh->SetCastShadow(false);
	FishPileMesh->SetMobility(EComponentMobility::Movable); // 显隐需 Movable
	FishPileMesh->SetVisibility(false);

	// 饵料块：笼心小块，饵效未尽才显、颜色按饵种变；不在
	// ghost 布局表内（空笼无饵，与实放一致）
	BaitMesh =
		CreateDefaultSubobject<UStaticMeshComponent>(TEXT("BaitMesh"));
	BaitMesh->SetupAttachment(RootComponent);
	BaitMesh->SetRelativeLocation(FVector(12.f, 0.f, 16.f));
	BaitMesh->SetRelativeScale3D(FVector(0.16f, 0.16f, 0.1f));
	BaitMesh->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	BaitMesh->SetCastShadow(false);
	BaitMesh->SetMobility(EComponentMobility::Movable); // 显隐需 Movable
	BaitMesh->SetVisibility(false);

	HitBox = CreateDefaultSubobject<UBoxComponent>(TEXT("HitBox"));
	HitBox->SetupAttachment(RootComponent);
	// 笼体约深 90cm（X，含浮标绳索伸到 +126）、宽 70cm、
	// 高 55cm，木桩在 -72：盒体罩住笼体与浮标供射线命中
	// 与防穿笼，不挡感染者/战斗射线（捕鱼笼不是掩体，与
	// 织布机同口径，只多挡 Pawn 防玩家站进笼体）
	HitBox->InitBoxExtent(FVector(95.f, 40.f, 40.f));
	HitBox->SetRelativeLocation(FVector(25.f, 0.f, 40.f));
	HitBox->SetCollisionEnabled(ECollisionEnabled::QueryOnly);
	HitBox->SetCollisionObjectType(ECC_WorldStatic);
	HitBox->SetCollisionResponseToAllChannels(ECR_Ignore);
	HitBox->SetCollisionResponseToChannel(ECC_Visibility, ECR_Block);
	HitBox->SetCollisionResponseToChannel(ECC_Pawn, ECR_Block);
}

void ALDFishTrap::BeginPlay()
{
	Super::BeginPlay();
	if (TrapId.IsNone())
	{
		// 自建件/手工摆放没填 Id：按落点坐标派生（10cm 粒度，
		// 建造吸附 300cm 网格下同点叠放才会撞，见存档结构注释）
		const FVector Loc = GetActorLocation();
		TrapId = FName(*FString::Printf(TEXT("FishTrap_Built_%d_%d"),
			FMath::RoundToInt(Loc.X / 10.f), FMath::RoundToInt(Loc.Y / 10.f)));
	}
	// 新笼空笼未下笼起步（读档后以存档为准 ImportState 覆盖；
	// 存档接入说明见存档结构注释，接入前读档清零为已知缺口）
	StoredFishCount = 0;
	BaitType = ELDFishTrapBaitType::None;
	BaitRemainingSeconds = 0.f;
	CatchProgressSeconds = 0.f;
	bDeployed = false;
	bPausedCached = false;
	EnsurePlaceholderVisuals();
	RefreshPausedCache(/*bBroadcast=*/false);
	RefreshVisual();
	RefreshTimer(); // 空笼无饵未下笼不启表，投饵/下笼后再启
}

void ALDFishTrap::EndPlay(const EEndPlayReason::Type EndPlayReason)
{
	GetWorldTimerManager().ClearTimer(CatchTimer);
	Super::EndPlay(EndPlayReason);
}

bool ALDFishTrap::Interact(AActor* Interactor)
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
		return false; // 与织布机/钓点 Interact 同口径：距离校验在被交互方
	}
	RefreshPausedCache(/*bBroadcast=*/true); // 提示/分发前破损/满仓状态对齐当刻
	RefreshVisual(); // 玩家已在跟前，鱼堆/饵料块立即对齐当前状态
	if (OnTrapInteractRequested.IsBound())
	{
		// 集成方按修理/收鱼/投饵/下笼优先级分发（见委托注释）；
		// 无可做动作时由集成方 Toast 说明（无饵料/满仓等），
		// 本类不碰背包也无法判断玩家带了什么
		OnTrapInteractRequested.Broadcast(this, Who);
		return true;
	}
	// 无监听不做免费兜底：投饵/收鱼都要动背包（主角 Interact
	// 分支绑委托后正常玩法走不到这里）
	return false;
}

FText ALDFishTrap::GetStatusText() const
{
	// 优先级与集成方分发一致：破损修理 > 收鱼 > 投饵/下笼 >
	// 等待判定（酸雨作废在等待文案标注）
	if (IsBroken())
	{
		return FText::Format(
			FText::FromString(TEXT("捕鱼笼破损，修理后继续捕鱼（笼内生鱼 x{0}）")),
			FText::AsNumber(StoredFishCount));
	}
	if (StoredFishCount > 0)
	{
		return FText::Format(
			FText::FromString(TEXT("收生鱼 x{0}（笼仓 {1}/{2}{3}）")),
			FText::AsNumber(StoredFishCount),
			FText::AsNumber(StoredFishCount),
			FText::AsNumber(FMath::Max(MaxStoredFish, 1)),
			FText::FromString(IsFull() ? TEXT("，已满仓暂停") : TEXT("")));
	}
	if (!bDeployed)
	{
		return FText::Format(
			FText::FromString(TEXT("投饵下笼（生肉 x{0} 或草药 x{1}，无饵也可空笼下水）")),
			FText::AsNumber(FMath::Max(MeatBaitCount, 1)),
			FText::AsNumber(FMath::Max(HerbBaitCount, 1)));
	}
	const int32 MinutesLeft = FMath::CeilToInt(
		FMath::Max(GetSecondsUntilNextCatch(), 0.f) / 60.f);
	if (HasBait())
	{
		return FText::Format(
			FText::FromString(TEXT("捕鱼中（{0}饵剩约 {1} 分钟，下一轮约 {2} 分钟后{3}）")),
			FText::FromString(BaitType == ELDFishTrapBaitType::RawMeat
				? TEXT("生肉") : TEXT("草药")),
			FText::AsNumber(FMath::CeilToInt(GetBaitRemainingSeconds() / 60.f)),
			FText::AsNumber(MinutesLeft),
			FText::FromString(bAcidRainActive ? TEXT("，酸雨中渔获作废") : TEXT("")));
	}
	return FText::Format(
		FText::FromString(TEXT("无饵捕鱼中（下一轮约 {0} 分钟后，投饵概率更高{1}）")),
		FText::AsNumber(MinutesLeft),
		FText::FromString(bAcidRainActive ? TEXT("，酸雨中渔获作废") : TEXT("")));
}

bool ALDFishTrap::TryLoadBait(ELDFishTrapBaitType NewBaitType, AActor* Interactor)
{
	if (NewBaitType == ELDFishTrapBaitType::None || HasBait() || IsFull())
	{
		// 已有饵不叠加、满仓拒投（防饵效白耗）：不改状态，
		// 集成方退回已扣饵料
		return false;
	}
	BaitType = NewBaitType;
	BaitRemainingSeconds = BaitDurationSeconds(NewBaitType);
	bDeployed = true; // 投饵自动下笼
	RefreshPausedCache(/*bBroadcast=*/true);
	RefreshTimer();
	RefreshVisual();
	// 投饵动了背包与笼状态，标脏合并自动存（渔获推进
	// 不标脏，口径见存档结构注释）
	ULDSaveSubsystem::MarkDirty(this);
	OnBaitLoaded.Broadcast(this, Interactor, BaitType);
	OnTrapStateChanged.Broadcast(this);
	return true;
}

bool ALDFishTrap::TryDeploy(AActor* Interactor)
{
	if (bDeployed)
	{
		return false;
	}
	bDeployed = true;
	RefreshPausedCache(/*bBroadcast=*/true);
	RefreshTimer();
	RefreshVisual();
	ULDSaveSubsystem::MarkDirty(this);
	OnTrapStateChanged.Broadcast(this);
	return true;
}

bool ALDFishTrap::TryStow(AActor* Interactor)
{
	if (!bDeployed || StoredFishCount > 0 || HasBait())
	{
		return false; // 有鱼/有饵拒收防吞物，未下笼无事可做
	}
	bDeployed = false;
	CatchProgressSeconds = 0.f;
	RefreshPausedCache(/*bBroadcast=*/true);
	RefreshTimer(); // 收笼即停表，回到零轮询
	RefreshVisual();
	ULDSaveSubsystem::MarkDirty(this);
	OnTrapStateChanged.Broadcast(this);
	return true;
}

int32 ALDFishTrap::TryTakeFish(int32 MaxUnits, AActor* Interactor)
{
	const int32 Taken = FMath::Min(FMath::Max(StoredFishCount, 0),
		FMath::Max(MaxUnits, 0));
	if (Taken <= 0)
	{
		return 0; // 笼仓空/满包（容量 0）：不扣鱼，剩余留笼
	}
	StoredFishCount -= Taken;
	if (StoredFishCount <= 0 && !HasBait())
	{
		// 收空且无饵自动收笼停表（空笼无饵零轮询；想无饵
		// 继续捕须重新下笼，见类注释）
		bDeployed = false;
		CatchProgressSeconds = 0.f;
	}
	RefreshPausedCache(/*bBroadcast=*/true);
	RefreshTimer(); // 满仓收走后恢复跑表；收空无饵则停表
	RefreshVisual();
	ULDSaveSubsystem::MarkDirty(this);
	OnFishTaken.Broadcast(this, Interactor, Taken);
	OnTrapStateChanged.Broadcast(this);
	return Taken;
}

int32 ALDFishTrap::AddStoredFish(int32 Units)
{
	if (Units <= 0)
	{
		return 0;
	}
	const int32 Before = StoredFishCount;
	StoredFishCount = FMath::Clamp(StoredFishCount + Units, 0,
		FMath::Max(MaxStoredFish, 1));
	RefreshPausedCache(/*bBroadcast=*/true);
	RefreshTimer(); // 退回后满仓则停表暂停
	RefreshVisual();
	if (StoredFishCount != Before)
	{
		OnTrapStateChanged.Broadcast(this);
	}
	return StoredFishCount - Before;
}

void ALDFishTrap::SimulateSeconds(float Seconds, bool bIgnoreBroken)
{
	const bool bPaused = bIgnoreBroken
		? IsFull() : RefreshPausedCache(/*bBroadcast=*/true);
	const float Step = FMath::Max(CheckIntervalSeconds, 1.f);
	float Remaining = FMath::Max(Seconds, 0.f);
	int32 Guard = 0;
	while (Remaining > 0.f && Guard++ < 100000)
	{
		const float Dt = FMath::Min(Step, Remaining);
		StepCatch(Dt, bPaused || IsFull());
		Remaining -= Dt;
		if (!bDeployed || bPaused || IsFull())
		{
			break; // 未下笼/暂停/满仓，后续步进无事可做
		}
	}
	RefreshPausedCache(/*bBroadcast=*/true);
	RefreshTimer();
	RefreshVisual();
}

bool ALDFishTrap::RefreshPauseState()
{
	const bool bPaused = RefreshPausedCache(/*bBroadcast=*/true);
	RefreshTimer(); // 修理后已下笼时保证跑表恢复推进
	RefreshVisual();
	return bPaused;
}

void ALDFishTrap::SetAcidRainActive(bool bActive)
{
	if (bAcidRainActive == bActive)
	{
		return;
	}
	bAcidRainActive = bActive;
	// 酸雨只作废到轮渔获、不暂停不改概率：不启停定时器，
	// 只刷状态文案相关视觉（等待文案现查开关）
	RefreshVisual();
}

void ALDFishTrap::SetCatchChanceMultiplier(float Multiplier)
{
	// 钳 0..3 防集成方脏值把概率打爆（实际概率再钳 0..1）
	CatchChanceMultiplier = FMath::Clamp(Multiplier, 0.f, 3.f);
}

float ALDFishTrap::GetEffectiveCatchChance01() const
{
	return FMath::Clamp(BaseCatchChance01(BaitType)
		* FMath::Clamp(CatchChanceMultiplier, 0.f, 3.f), 0.f, 1.f);
}

float ALDFishTrap::GetCatchProgress01() const
{
	if (!bDeployed)
	{
		return 0.f;
	}
	return FMath::Clamp(CatchProgressSeconds
		/ FMath::Max(CatchIntervalSeconds, 1.f), 0.f, 1.f);
}

float ALDFishTrap::GetSecondsUntilNextCatch() const
{
	if (!bDeployed)
	{
		return -1.f;
	}
	return FMath::Max(FMath::Max(CatchIntervalSeconds, 1.f)
		- CatchProgressSeconds, 0.f);
}

bool ALDFishTrap::IsBroken() const
{
	// 破损线同织布机/鞣皮架/温室口径：耐久 <= 上限 30% 停工。
	// MaxHealth 异常（<=0）时按未破损处理不锁死设施
	return MaxHealth > 0.f
		&& Health <= MaxHealth * FMath::Clamp(BrokenHealthFraction, 0.f, 1.f);
}

FLDFishTrapSaveData ALDFishTrap::ExportState() const
{
	FLDFishTrapSaveData Data;
	Data.TrapId = TrapId;
	Data.Location = GetActorLocation();
	Data.Rotation = GetActorRotation();
	Data.Health = Health;
	Data.BaitType = BaitType;
	Data.BaitRemainingSeconds = HasBait()
		? FMath::Max(BaitRemainingSeconds, 0.f) : 0.f;
	Data.CatchProgressSeconds = FMath::Max(CatchProgressSeconds, 0.f);
	Data.StoredFishCount = StoredFishCount;
	Data.bDeployed = bDeployed;
	return Data;
}

void ALDFishTrap::ImportState(const FLDFishTrapSaveData& Data)
{
	// TrapId 以本机配置/派生为准不被存档覆盖；Location/
	// Rotation 不传送（落点以建造重生/关卡为准，同织布机
	// 口径），只校验偏差：存档落点与本机相距超一格
	//（300cm 建造网格）多半是对错号/关卡改版，记日志
	// 供排查，状态照常恢复不丢物；Health >=0 才钳制恢复
	//（-1 未记录不覆盖）
	if (!Data.Location.IsNearlyZero()
		&& FVector::Dist2D(Data.Location, GetActorLocation()) > 300.f)
	{
		UE_LOG(LogLDFishTrap, Warning,
			TEXT("FishTrap %s ImportState location deviation %.0fcm (save %s, actor %s), state applied without teleport"),
			*TrapId.ToString(),
			FVector::Dist2D(Data.Location, GetActorLocation()),
			*Data.Location.ToString(), *GetActorLocation().ToString());
	}
	if (Data.Health >= 0.f)
	{
		Health = FMath::Clamp(Data.Health, 0.f, FMath::Max(MaxHealth, 1.f));
	}
	BaitType = Data.BaitType;
	BaitRemainingSeconds = HasBait()
		? FMath::Clamp(Data.BaitRemainingSeconds, 0.f,
			BaitDurationSeconds(BaitType))
		: 0.f;
	if (HasBait() && BaitRemainingSeconds <= 0.f)
	{
		BaitType = ELDFishTrapBaitType::None; // 脏值：有饵种无时长按无饵
	}
	CatchProgressSeconds = FMath::Clamp(Data.CatchProgressSeconds, 0.f,
		FMath::Max(CatchIntervalSeconds, 1.f));
	StoredFishCount = FMath::Clamp(Data.StoredFishCount, 0,
		FMath::Max(MaxStoredFish, 1));
	bDeployed = Data.bDeployed;
	// 直接落状态不广播事件：读档恢复不该被任务/UI 误报成
	// 新事件（同织布机 ImportState 口径），也不标脏；
	// 酸雨/倍率注入不入档，集成方读档后重新注入
	RefreshPausedCache(/*bBroadcast=*/false);
	RefreshTimer();
	RefreshVisual();
}

float ALDFishTrap::BaseCatchChance01(ELDFishTrapBaitType Type) const
{
	switch (Type)
	{
	case ELDFishTrapBaitType::RawMeat:
		return FMath::Clamp(MeatBaitCatchChance01, 0.f, 1.f);
	case ELDFishTrapBaitType::Herb:
		return FMath::Clamp(HerbBaitCatchChance01, 0.f, 1.f);
	default:
		return FMath::Clamp(NoBaitCatchChance01, 0.f, 1.f);
	}
}

float ALDFishTrap::BaitDurationSeconds(ELDFishTrapBaitType Type) const
{
	switch (Type)
	{
	case ELDFishTrapBaitType::RawMeat:
		return FMath::Max(MeatBaitDurationSeconds, 1.f);
	case ELDFishTrapBaitType::Herb:
		return FMath::Max(HerbBaitDurationSeconds, 1.f);
	default:
		return 0.f;
	}
}

bool ALDFishTrap::RefreshPausedCache(bool bBroadcast)
{
	// 暂停源：破损或满仓。酸雨不暂停（只作废到轮渔获，
	// 与满仓/破损口径区分），本类不查天气系统
	const bool bPaused = IsPaused();
	if (bPaused != bPausedCached)
	{
		bPausedCached = bPaused;
		if (bBroadcast)
		{
			OnPausedChanged.Broadcast(this, bPausedCached);
		}
	}
	return bPausedCached;
}

void ALDFishTrap::CatchCheck()
{
	const bool bPaused = RefreshPausedCache(/*bBroadcast=*/true);
	StepCatch(FMath::Max(CheckIntervalSeconds, 1.f), bPaused);
	RefreshPausedCache(/*bBroadcast=*/true); // 本拍中鱼满仓即翻暂停
	RefreshTimer(); // 满仓即停表，回到零轮询（收鱼重启）
	// 视觉距离裁剪：远处只推进数值不刷鱼堆/饵料（判定照常，
	// 见类注释）；玩家靠近后下一拍补刷，交互时另有强刷
	if (APawn* Pawn = UGameplayStatics::GetPlayerPawn(this, 0))
	{
		if (FVector::Dist2D(Pawn->GetActorLocation(), GetActorLocation())
			<= VisualCullDistance)
		{
			RefreshVisual();
		}
	}
}

void ALDFishTrap::StepCatch(float DeltaSeconds, bool bPaused)
{
	if (DeltaSeconds <= 0.f || !bDeployed)
	{
		return;
	}
	if (bPaused)
	{
		return; // 破损/满仓暂停：进度与饵效保留、不吞饵不吞鱼
	}
	// 本步饵档先捕获：饵在本步内耗尽时，到轮判定仍按本步
	// 开始时的饵档算（饵效覆盖了这一小步，5 秒粒度误差可忽略）
	const ELDFishTrapBaitType StepBaitType = BaitType;
	if (HasBait())
	{
		BaitRemainingSeconds = FMath::Max(
			BaitRemainingSeconds - DeltaSeconds, 0.f);
		if (BaitRemainingSeconds <= 0.f)
		{
			BaitType = ELDFishTrapBaitType::None;
			// 饵尽回无饵低概率继续判定（笼仍下着不自动收笼）；
			// 只广播状态不标脏，靠下一次存档捕获当刻值
			OnTrapStateChanged.Broadcast(this);
		}
	}
	CatchProgressSeconds += DeltaSeconds;
	const float Interval = FMath::Max(CatchIntervalSeconds, 1.f);
	while (CatchProgressSeconds >= Interval)
	{
		CatchProgressSeconds -= Interval;
		if (IsFull())
		{
			break; // 本步内已满仓：余下轮次暂停，不吞饵（饵已按步消耗）
		}
		if (bAcidRainActive)
		{
			// 酸雨轮次渔获作废：不中鱼，饵效照常消耗（见类注释）
			OnCatchVoidedAcidRain.Broadcast(this);
			continue;
		}
		const float Chance = FMath::Clamp(BaseCatchChance01(StepBaitType)
			* FMath::Clamp(CatchChanceMultiplier, 0.f, 3.f), 0.f, 1.f);
		if (FMath::FRand() < Chance)
		{
			++StoredFishCount;
			// 只广播不标脏：中鱼标脏会让自动存周期写盘，
			// 笼内状态靠下一次存档捕获当刻值（见存档注释）
			OnFishCaught.Broadcast(this, StoredFishCount);
			OnTrapStateChanged.Broadcast(this);
		}
	}
}

void ALDFishTrap::RefreshTimer()
{
	UWorld* World = GetWorld();
	if (!World)
	{
		return;
	}
	FTimerManager& Timers = World->GetTimerManager();
	if (!bDeployed || IsFull())
	{
		// 未下笼空笼无饵、满仓：停表零轮询（投饵/下笼/收鱼重启；
		// 破损暂停保持跑表查修理恢复，不在此停）
		Timers.ClearTimer(CatchTimer);
	}
	else if (!Timers.IsTimerActive(CatchTimer))
	{
		const float Interval = FMath::Max(CheckIntervalSeconds, 1.f);
		// 首拍随机错峰：多台捕鱼笼不与织布机/晾晒架同帧齐跳
		Timers.SetTimer(CatchTimer, this,
			&ALDFishTrap::CatchCheck, Interval, /*bLoop=*/true,
			/*FirstDelay=*/FMath::FRandRange(0.1f, Interval));
	}
}

void ALDFishTrap::EnsurePlaceholderVisuals()
{
	// 引擎内置 Cube（100cm 边长，与织布机占位同口径）：
	// 正式网格未导入/未指定时仍有实体+末世染色，不隐形
	// 不白膜。加载失败静默（捕鱼笼数值照常运转）。
	UStaticMesh* Cube = LoadObject<UStaticMesh>(
		nullptr, TEXT("/Engine/BasicShapes/Cube.Cube"));
	if (!Cube)
	{
		return;
	}
	// 笼底：蓝图已指定正式网格不动；否则占位 Cube+竹黄
	// 染色（BeginPlay 先于建造组件占位盒检查，HasMesh
	// 为真不会被通用占位盒覆盖，同织布机口径）
	if (Mesh && !Mesh->GetStaticMesh())
	{
		Mesh->SetStaticMesh(Cube);
		ApplyPlaceholderTint(BaseTintMaterial, Mesh, BasePlaceholderColor());
	}
	// 拼装件与布局表同序（CageBase 已落 Mesh 跳过）：
	// 按件名染色，蓝图已给组件指定网格时不覆盖
	int32 AssemblyIndex = 0;
	for (const FLDPreviewPartLayout& Layout : GetPlaceholderPartLayouts())
	{
		if (Layout.PartName == FName(TEXT("CageBase")))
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
	if (FishPileMesh && !FishPileMesh->GetStaticMesh())
	{
		FishPileMesh->SetStaticMesh(Cube);
		ApplyPlaceholderTint(FishPileTintMaterial,
			FishPileMesh, FishPileColor());
	}
	if (BaitMesh && !BaitMesh->GetStaticMesh())
	{
		BaitMesh->SetStaticMesh(Cube);
		ApplyPlaceholderTint(BaitTintMaterial,
			BaitMesh, MeatBaitColor());
	}
}

void ALDFishTrap::RefreshVisual()
{
	if (FishPileMesh)
	{
		FishPileMesh->SetVisibility(StoredFishCount > 0);
	}
	if (BaitMesh)
	{
		BaitMesh->SetVisibility(HasBait());
		if (HasBait())
		{
			// 饵料块状态色：破损灰褐 > 生肉暗红褐 / 草药橄榄绿
			const FLinearColor Color = IsBroken() ? BrokenBaitColor()
				: (BaitType == ELDFishTrapBaitType::RawMeat
					? MeatBaitColor() : HerbBaitColor());
			ApplyPlaceholderTint(BaitTintMaterial, BaitMesh, Color);
		}
	}
}

void ALDFishTrap::ApplyPlaceholderTint(UMaterialInstanceDynamic*& Mid,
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

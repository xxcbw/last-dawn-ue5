#include "World/LDSilkwormRack.h"
#include "Components/BoxComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/StaticMesh.h"
#include "Engine/World.h"
#include "GameFramework/Pawn.h"
#include "Kismet/GameplayStatics.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "Systems/LDAcidRainComponent.h"
#include "Systems/LDColdSnapComponent.h"
#include "Systems/LDSaveSubsystem.h"
#include "TimerManager.h"

DEFINE_LOG_CATEGORY_STATIC(LogLDSilkwormRack, Log, All);

namespace
{
// 占位拼装色（灰黄低饱和末世色，绝不白膜；FColor 为 sRGB，
// 构造 FLinearColor 时转线性，与织布机/蜂箱占位色同口径）。
// 正式底托盘网格不染色，拼装件是常驻件恒染色。
FLinearColor TrayColor() { return FLinearColor(FColor(124, 100, 68)); }       // 托盘木色
FLinearColor PostColor() { return FLinearColor(FColor(96, 76, 54)); }        // 立柱深木
FLinearColor TopRailColor() { return FLinearColor(FColor(110, 88, 62)); }    // 顶框旧木
FLinearColor FeedingMatColor() { return FLinearColor(FColor(112, 118, 84)); } // 结茧中饲料灰绿
FLinearColor FinishedMatColor() { return FLinearColor(FColor(216, 204, 172)); } // 已结茧茧白
FLinearColor DormantMatColor() { return FLinearColor(FColor(150, 158, 160)); }  // 冬季休眠灰蓝
FLinearColor BrokenMatColor() { return FLinearColor(FColor(126, 116, 100)); }   // 破损停工灰褐
FLinearColor SilkPileColor() { return FLinearColor(FColor(224, 212, 182)); }    // 蚕丝堆茧白

// 布局表件名 -> 占位色（本体染色用；ghost 统一套绿/红
// 材质不读此表）。未知件名回退托盘色不崩。
FLinearColor ColorForPart(const FName& PartName)
{
	if (PartName.ToString().StartsWith(TEXT("Post")))
	{
		return PostColor();
	}
	if (PartName.ToString().StartsWith(TEXT("TopRail")))
	{
		return TopRailColor();
	}
	return TrayColor();
}

// 蚕层托盘中心高（cm）：四层均布，层垫在其上 4cm。
// 构造层垫与布局表共用同一组数防漂移。
constexpr float LayerTrayZ[4] = { 30.f, 65.f, 100.f, 135.f };
} // namespace

TArray<FLDItemAmount> ALDSilkwormRack::BuildCosts()
{
	// 木板做四层托盘、纤维编层垫并绑扎、原木做立柱；
	// 无废铁（木作养殖设施定位，造价高于蜂箱 6/4、与
	// 织布机 8/4/4 同档）。Id 实查物品表（Systems/
	// LDItemTypes.cpp）：Plank 木板、Fiber 纤维、Wood
	// 木材均存在；SilkThread 蚕丝为新物品由主线登记。
	return { FLDItemAmount(TEXT("Plank"), 6),
		FLDItemAmount(TEXT("Fiber"), 6),
		FLDItemAmount(TEXT("Wood"), 4) };
}

const TArray<FLDPreviewPartLayout>& ALDSilkwormRack::GetPlaceholderPartLayouts()
{
	// 静态表只建一次：本体构造与建造 ghost 共用。正面朝
	// +X：四立柱、四层托盘（层心高 30/65/100/135cm）、
	// 顶框四梁。Cube 100cm 边长缩放口径。Tray0 为底托盘，
	// 本体走继承的 Mesh 组件（见构造），ghost 按整表拼
	// 池内件形状一致。层垫/蚕丝堆不在表内（空架无蚕无丝，
	// 与实放一致）。共 12 件。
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
		// 立柱约 8x8x150cm，四角（X=+-30、Y=+-72）
		const FVector PostScale(0.08f, 0.08f, 1.5f);
		Add(TEXT("PostFL"), FVector(30.f, -72.f, 75.f), PostScale);
		Add(TEXT("PostFR"), FVector(30.f, 72.f, 75.f), PostScale);
		Add(TEXT("PostBL"), FVector(-30.f, -72.f, 75.f), PostScale);
		Add(TEXT("PostBR"), FVector(-30.f, 72.f, 75.f), PostScale);
		// 四层托盘约 68x152x5cm，盘心高见 LayerTrayZ
		for (int32 Index = 0; Index < 4; ++Index)
		{
			Add(*FString::Printf(TEXT("Tray%d"), Index),
				FVector(0.f, 0.f, LayerTrayZ[Index]),
				FVector(0.68f, 1.52f, 0.05f));
		}
		// 顶框四梁：两侧梁沿 X（约 68x6x6cm）、前后梁沿 Y
		//（约 6x150x6cm），梁心高 152cm 压住立柱顶
		Add(TEXT("TopRailLeft"), FVector(0.f, -72.f, 152.f),
			FVector(0.68f, 0.06f, 0.06f));
		Add(TEXT("TopRailRight"), FVector(0.f, 72.f, 152.f),
			FVector(0.68f, 0.06f, 0.06f));
		Add(TEXT("TopRailFront"), FVector(30.f, 0.f, 152.f),
			FVector(0.06f, 1.5f, 0.06f));
		Add(TEXT("TopRailBack"), FVector(-30.f, 0.f, 152.f),
			FVector(0.06f, 1.5f, 0.06f));
		return Table;
	}();
	return Layouts;
}

ALDSilkwormRack::ALDSilkwormRack()
{
	PrimaryActorTick.bCanEverTick = false; // 手机架构：低频定时器，不开 Tick

	// 旧单资源放置路径（ALDBuildPiece::TryPlace）的造价兜底；
	// 正式造价建议 BuildCosts()（木板+纤维+原木），集成方登记建造表
	CostResource = TEXT("Plank");
	CostAmount = 6;
	MaxHealth = SuggestedMaxHealth;
	Health = MaxHealth;

	Layers.SetNum(FMath::Max(MaxLayers, 1));

	// 底托盘走继承的 Mesh 组件（建造 ghost 预览/占位盒口径
	// 与之对齐）；本类无碰撞，交互与防穿靠 HitBox（同织布机
	// 口径：正式网格简单碰撞不可靠，不靠它挡射线）
	if (Mesh)
	{
		Mesh->SetCollisionEnabled(ECollisionEnabled::NoCollision);
		Mesh->SetCastShadow(false); // 默认均衡档阴影预算留给建筑/角色
	}

	// 拼装件走共享布局表（与建造 ghost 实形同表，见
	// GetPlaceholderPartLayouts）：Tray0 落到继承的 Mesh
	//（位置/缩放按布局表），其余进 AssemblyParts。蓝图指定
	// 正式底托盘网格时 BeginPlay 不覆盖 Mesh。
	for (const FLDPreviewPartLayout& Layout : GetPlaceholderPartLayouts())
	{
		if (Layout.PartName == FName(TEXT("Tray0")))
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

	auto MakeMatMesh = [this](const TCHAR* Name) -> UStaticMeshComponent*
	{
		UStaticMeshComponent* Comp =
			CreateDefaultSubobject<UStaticMeshComponent>(Name);
		Comp->SetupAttachment(RootComponent);
		Comp->SetCollisionEnabled(ECollisionEnabled::NoCollision);
		Comp->SetCastShadow(false);
		Comp->SetMobility(EComponentMobility::Movable); // 层垫显隐需 Movable
		Comp->SetVisibility(false);
		return Comp;
	};
	// 层垫组件固定建 4 层（与 MaxLayers 默认一致；蓝图改大
	// MaxLayers 时多出层无层垫视觉，数值照常，见头文件）
	for (int32 Index = 0; Index < 4; ++Index)
	{
		LayerMatMeshes.Add(MakeMatMesh(
			*FString::Printf(TEXT("LayerMatMesh%d"), Index)));
	}
	MatTintMaterials.SetNum(LayerMatMeshes.Num());

	// 蚕丝堆：架前茧白小堆，有蚕丝才显；不在 ghost 布局表
	// 内（空架无丝，与实放一致）
	SilkPileMesh =
		CreateDefaultSubobject<UStaticMeshComponent>(TEXT("SilkPileMesh"));
	SilkPileMesh->SetupAttachment(RootComponent);
	SilkPileMesh->SetRelativeLocation(FVector(42.f, 48.f, 10.f));
	SilkPileMesh->SetRelativeScale3D(FVector(0.24f, 0.4f, 0.2f));
	SilkPileMesh->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	SilkPileMesh->SetCastShadow(false);
	SilkPileMesh->SetMobility(EComponentMobility::Movable); // 显隐需 Movable
	SilkPileMesh->SetVisibility(false);

	HitBox = CreateDefaultSubobject<UBoxComponent>(TEXT("HitBox"));
	HitBox->SetupAttachment(RootComponent);
	// 架体约宽 152cm（Y）、高 155cm、深 68cm（含蚕丝堆）：
	// 盒体罩住整架供射线命中与防穿架，不挡感染者/战斗射线
	//（蚕架不是掩体，与织布机同口径，只多挡 Pawn 防玩家
	// 站进架体）
	HitBox->InitBoxExtent(FVector(40.f, 80.f, 80.f));
	HitBox->SetRelativeLocation(FVector(2.f, 0.f, 80.f));
	HitBox->SetCollisionEnabled(ECollisionEnabled::QueryOnly);
	HitBox->SetCollisionObjectType(ECC_WorldStatic);
	HitBox->SetCollisionResponseToAllChannels(ECR_Ignore);
	HitBox->SetCollisionResponseToChannel(ECC_Visibility, ECR_Block);
	HitBox->SetCollisionResponseToChannel(ECC_Pawn, ECR_Block);
}

void ALDSilkwormRack::BeginPlay()
{
	Super::BeginPlay();
	if (RackId.IsNone())
	{
		// 自建件/手工摆放没填 Id：按落点坐标派生（10cm 粒度，
		// 建造吸附 300cm 网格下同点叠放才会撞，见存档结构注释）
		const FVector Loc = GetActorLocation();
		RackId = FName(*FString::Printf(TEXT("SilkwormRack_Built_%d_%d"),
			FMath::RoundToInt(Loc.X / 10.f), FMath::RoundToInt(Loc.Y / 10.f)));
	}
	// 新架空架起步（读档后以存档为准 ImportState 覆盖；存档
	// 接入说明见存档结构注释，接入前读档清零为已知缺口）。
	// 蚕层数组按当前 MaxLayers 定长（蓝图改过层数时对齐）
	Layers.Reset();
	Layers.SetNum(FMath::Max(MaxLayers, 1));
	StoredSilkCount = 0;
	EnsurePlaceholderVisuals();
	RefreshEnvironmentCache(QueryEnvironment());
	RefreshVisual();
	RefreshTimer(); // 空架不启表，投料后 TryLoadFeed 再启
}

void ALDSilkwormRack::EndPlay(const EEndPlayReason::Type EndPlayReason)
{
	GetWorldTimerManager().ClearTimer(RackTimer);
	Super::EndPlay(EndPlayReason);
}

bool ALDSilkwormRack::Interact(AActor* Interactor)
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
		return false; // 与织布机/蜂箱 Interact 同口径：距离校验在被交互方
	}
	RefreshEnvironmentCache(QueryEnvironment()); // 提示/分发前停产状态对齐当刻
	RefreshVisual(); // 玩家已在跟前，层垫/蚕丝堆立即对齐当前状态
	if (OnSilkwormRackInteractRequested.IsBound())
	{
		// 集成方按修理/取丝/投饲料优先级分发（见委托注释）；
		// 无可做动作时由集成方 Toast 说明（饲料不足/满架等），
		// 本类不碰背包也无法判断玩家带了什么
		OnSilkwormRackInteractRequested.Broadcast(this, Who);
		return true;
	}
	// 无监听不做免费兜底：投料/取货都要动背包（主角 Interact
	// 分支绑委托后正常玩法走不到这里）
	return false;
}

FText ALDSilkwormRack::GetStatusText() const
{
	// 优先级与集成方分发一致：破损修理 > 取丝 > 暂停原因 >
	// 投饲料 > 结茧中（文案暂为中文直写，未接本地化表）
	if (IsBroken())
	{
		return FText::Format(
			FText::FromString(TEXT("蚕架破损，修理后继续结茧（蚕层 {0}/{1}，蚕丝仓 x{2}）")),
			FText::AsNumber(GetOccupiedLayers()),
			FText::AsNumber(FMath::Max(MaxLayers, 1)),
			FText::AsNumber(StoredSilkCount));
	}
	if (StoredSilkCount > 0)
	{
		return FText::Format(
			FText::FromString(TEXT("取蚕丝 x{0}（养蚕中 {1}/{2} 层）")),
			FText::AsNumber(StoredSilkCount),
			FText::AsNumber(GetOccupiedLayers()),
			FText::AsNumber(FMath::Max(MaxLayers, 1)));
	}
	switch (CachedPauseReason)
	{
	case ELDSilkwormPauseReason::Winter:
		return FText::FromString(TEXT("冬季蚕卵休眠，停产（春来自动恢复）"));
	case ELDSilkwormPauseReason::AcidRain:
		return FText::FromString(TEXT("酸雨中暂停结茧"));
	case ELDSilkwormPauseReason::ColdSnap:
		return FText::FromString(TEXT("寒潮中暂停结茧"));
	case ELDSilkwormPauseReason::StorageFull:
		return FText::FromString(TEXT("蚕丝仓已满，茧暂留蚕层"));
	default:
		break;
	}
	if (GetFreeLayers() > 0)
	{
		// 两种饲料都写清（桑叶优先用量少结茧快、纤维退路），
		// 与主角分发优先级一致，提示不误导玩家只备一种
		return FText::Format(
			FText::FromString(TEXT("投饲料养蚕（空层 {0}/{1}，优先桑叶每层 x{2} 约 {3} 秒结茧，无桑叶用纤维 x{4} 约 {5} 秒，产蚕丝 x{6}）")),
			FText::AsNumber(GetFreeLayers()),
			FText::AsNumber(FMath::Max(MaxLayers, 1)),
			FText::AsNumber(GetFeedCostPerLayer(
				ELDSilkwormFeedKind::MulberryLeaf)),
			FText::AsNumber(FMath::RoundToInt(
				FMath::Max(CocoonCycleSeconds, 1.f)
				* FMath::Clamp(MulberryCycleMultiplier, 0.1f, 1.f))),
			FText::AsNumber(GetFeedCostPerLayer(
				ELDSilkwormFeedKind::Fiber)),
			FText::AsNumber(FMath::RoundToInt(
				FMath::Max(CocoonCycleSeconds, 1.f))),
			FText::AsNumber(FMath::Max(SilkPerBatch, 1)));
	}
	return FText::Format(
		FText::FromString(TEXT("养蚕结茧中（{0} 层投满，结茧后取蚕丝）")),
		FText::AsNumber(GetOccupiedLayers()));
}

bool ALDSilkwormRack::TryLoadFeedKind(AActor* Interactor,
	ELDSilkwormFeedKind Kind)
{
	for (FLDSilkwormLayerState& Layer : Layers)
	{
		if (!Layer.bOccupied)
		{
			Layer.bOccupied = true;
			// 桑叶加成（结茧更快）直接写进该层剩余秒数：
			// RemainingSeconds 已在存档结构内，饲料种类
			// 不另设字段、不升存档版本，读档加成不丢
			//（ImportState 钳到 [0, 标准周期]，桑叶层
			// 720 秒在界内）。产丝量两种饲料一致。
			Layer.RemainingSeconds = FMath::Max(CocoonCycleSeconds, 1.f)
				* (Kind == ELDSilkwormFeedKind::MulberryLeaf
					? FMath::Clamp(MulberryCycleMultiplier, 0.1f, 1.f)
					: 1.f);
			RefreshEnvironmentCache(QueryEnvironment());
			RefreshTimer();
			RefreshVisual();
			// 投料动了背包与蚕层，标脏合并自动存（结茧推进
			// 不标脏，口径见存档结构注释）
			ULDSaveSubsystem::MarkDirty(this);
			OnFeedLoaded.Broadcast(this, Interactor,
				GetFeedCostPerLayer(Kind), GetOccupiedLayers());
			OnSilkwormRackStateChanged.Broadcast(this);
			return true;
		}
	}
	return false; // 满架拒投：不改状态，集成方退回已扣饲料
}

bool ALDSilkwormRack::TryLoadFeed(AActor* Interactor)
{
	return TryLoadFeedKind(Interactor, ELDSilkwormFeedKind::Fiber);
}

int32 ALDSilkwormRack::TryTakeSilk(int32 MaxUnits, AActor* Interactor)
{
	const int32 Taken = FMath::Min(FMath::Max(StoredSilkCount, 0),
		FMath::Max(MaxUnits, 0));
	if (Taken <= 0)
	{
		return 0; // 蚕丝仓空/满包（容量 0）：不扣蚕丝，剩余留架
	}
	StoredSilkCount -= Taken;
	CollectFinishedToStorage(); // 腾出仓位后暂留蚕层的结成茧入仓
	RefreshEnvironmentCache(QueryEnvironment());
	RefreshTimer();
	RefreshVisual();
	ULDSaveSubsystem::MarkDirty(this);
	OnSilkTaken.Broadcast(this, Interactor, Taken);
	OnSilkwormRackStateChanged.Broadcast(this);
	return Taken;
}

int32 ALDSilkwormRack::AddReadySilk(int32 Units)
{
	if (Units <= 0)
	{
		return 0;
	}
	const int32 Before = StoredSilkCount;
	StoredSilkCount = FMath::Clamp(StoredSilkCount + Units, 0,
		FMath::Max(StoredSilkCapacity, 1));
	RefreshVisual();
	if (StoredSilkCount != Before)
	{
		OnSilkwormRackStateChanged.Broadcast(this);
	}
	return StoredSilkCount - Before;
}

void ALDSilkwormRack::SimulateSeconds(float Seconds,
	bool bIgnoreEnvironment, bool bIgnoreBroken)
{
	// 按检查间隔分步：一步跨太久会跳过「结茧入仓/仓满暂留」
	// 的中间口径，分步后与真实定时器结果一致。步数上限防
	// 误传超大值卡死（5 秒一拍时上限约 5.8 天游戏时间，
	// 同蜂箱/织布机）
	FLDSilkwormEnvironment Env;
	if (!bIgnoreEnvironment)
	{
		Env = QueryEnvironment();
	}
	// bIgnoreEnvironment 时 Env 为默认春季无暂停（倍率 1.0）
	const float Step = FMath::Max(CheckIntervalSeconds, 1.f);
	float Remaining = FMath::Max(Seconds, 0.f);
	int32 Guard = 0;
	while (Remaining > 0.f && Guard++ < 100000)
	{
		const float Dt = FMath::Min(Step, Remaining);
		StepRack(Dt, Env, bIgnoreBroken);
		Remaining -= Dt;
		if (GetOccupiedLayers() <= 0)
		{
			break; // 空架：再模拟也不会有变化
		}
		// 暂停中（冬季/酸雨/寒潮/破损且未忽略）后续步进
		// 同样停产，提前结束（环境在模拟期间不变）
		const ELDSilkwormPauseReason Reason =
			EvaluatePauseReason(Env, bIgnoreBroken);
		if (Reason == ELDSilkwormPauseReason::Broken
			|| Reason == ELDSilkwormPauseReason::Winter
			|| Reason == ELDSilkwormPauseReason::AcidRain
			|| Reason == ELDSilkwormPauseReason::ColdSnap)
		{
			break;
		}
	}
	RefreshEnvironmentCache(QueryEnvironment());
	RefreshVisual();
	RefreshTimer();
}

ELDSilkwormPauseReason ALDSilkwormRack::RefreshPauseState()
{
	RefreshEnvironmentCache(QueryEnvironment());
	RefreshTimer(); // 修理后架上有蚕时保证跑表恢复推进
	RefreshVisual();
	return CachedPauseReason;
}

int32 ALDSilkwormRack::GetOccupiedLayers() const
{
	int32 Count = 0;
	for (const FLDSilkwormLayerState& Layer : Layers)
	{
		if (Layer.bOccupied)
		{
			++Count;
		}
	}
	return Count;
}

int32 ALDSilkwormRack::GetFreeLayers() const
{
	return FMath::Max(FMath::Max(MaxLayers, 1) - GetOccupiedLayers(), 0);
}

float ALDSilkwormRack::GetLayerRemainingSeconds(int32 LayerIndex) const
{
	if (!Layers.IsValidIndex(LayerIndex) || !Layers[LayerIndex].bOccupied)
	{
		return -1.f;
	}
	return FMath::Max(Layers[LayerIndex].RemainingSeconds, 0.f);
}

float ALDSilkwormRack::GetLayerProgress01(int32 LayerIndex) const
{
	if (!Layers.IsValidIndex(LayerIndex) || !Layers[LayerIndex].bOccupied)
	{
		return 0.f;
	}
	return FMath::Clamp(1.f - Layers[LayerIndex].RemainingSeconds
		/ FMath::Max(CocoonCycleSeconds, 1.f), 0.f, 1.f);
}

bool ALDSilkwormRack::IsBroken() const
{
	// 破损线同织布机口径：耐久 <= 上限 30% 停工。
	// MaxHealth 异常（<=0）时按未破损处理不锁死设施
	return MaxHealth > 0.f
		&& Health <= MaxHealth * FMath::Clamp(BrokenHealthFraction, 0.f, 1.f);
}

float ALDSilkwormRack::GetCurrentRateMultiplier() const
{
	return RateMultiplierForSeason(CachedSeason);
}

FLDSilkwormRackSaveData ALDSilkwormRack::ExportState() const
{
	FLDSilkwormRackSaveData Data;
	Data.RackId = RackId;
	Data.Location = GetActorLocation();
	Data.Rotation = GetActorRotation();
	Data.Health = Health;
	Data.Layers.Reserve(Layers.Num());
	for (const FLDSilkwormLayerState& Layer : Layers)
	{
		FLDSilkwormLayerSaveData LayerData;
		LayerData.bOccupied = Layer.bOccupied;
		LayerData.RemainingSeconds = Layer.bOccupied
			? FMath::Max(Layer.RemainingSeconds, 0.f) : 0.f;
		Data.Layers.Add(LayerData);
	}
	Data.StoredSilkCount = StoredSilkCount;
	return Data;
}

void ALDSilkwormRack::ImportState(const FLDSilkwormRackSaveData& Data)
{
	// RackId 以本架配置/派生为准不被存档覆盖；Location/
	// Rotation 不传送（落点以建造重生/关卡为准，同织布机
	// 口径），只校验偏差：存档落点与本架相距超一格
	//（300cm 建造网格）多半是对错号/关卡改版，记日志
	// 供排查，状态照常恢复不丢蚕；Health >=0 才钳制恢复
	//（-1 未记录不覆盖）
	if (!Data.Location.IsNearlyZero()
		&& FVector::Dist2D(Data.Location, GetActorLocation()) > 300.f)
	{
		UE_LOG(LogLDSilkwormRack, Warning,
			TEXT("SilkwormRack %s ImportState location deviation %.0fcm (save %s, actor %s), state applied without teleport"),
			*RackId.ToString(),
			FVector::Dist2D(Data.Location, GetActorLocation()),
			*Data.Location.ToString(), *GetActorLocation().ToString());
	}
	if (Data.Health >= 0.f)
	{
		Health = FMath::Clamp(Data.Health, 0.f, FMath::Max(MaxHealth, 1.f));
	}
	Layers.Reset();
	Layers.SetNum(FMath::Max(MaxLayers, 1));
	for (int32 Index = 0; Index < Layers.Num(); ++Index)
	{
		if (!Data.Layers.IsValidIndex(Index))
		{
			break; // 存档层数少于当前层数：余层保持空
		}
		const FLDSilkwormLayerSaveData& LayerData = Data.Layers[Index];
		if (!LayerData.bOccupied)
		{
			continue; // 空层（剩余秒数忽略，见存档结构注释）
		}
		Layers[Index].bOccupied = true;
		Layers[Index].RemainingSeconds = FMath::Clamp(
			LayerData.RemainingSeconds, 0.f,
			FMath::Max(CocoonCycleSeconds, 1.f));
	}
	StoredSilkCount = FMath::Clamp(Data.StoredSilkCount, 0,
		FMath::Max(StoredSilkCapacity, 1));
	// 直接落状态不广播事件：读档恢复不该被任务/UI 误报成
	// 新事件（同织布机 ImportState 口径），也不标脏
	RefreshEnvironmentCache(QueryEnvironment());
	RefreshTimer();
	RefreshVisual();
}

ALDSilkwormRack::FLDSilkwormEnvironment
ALDSilkwormRack::QueryEnvironment() const
{
	FLDSilkwormEnvironment Env;
	// 现查玩家 Pawn 组件（同蜂箱口径，不缓存组件指针防
	// 重生换组件；找不到按春季/无暂停不锁死设施）。
	// 普通雨不暂停，不查天气系统（见头文件类注释）
	if (APawn* Pawn = UGameplayStatics::GetPlayerPawn(this, 0))
	{
		if (const ULDSeasonComponent* Season =
			Pawn->FindComponentByClass<ULDSeasonComponent>())
		{
			Env.Season = Season->GetCurrentSeason();
		}
		if (const ULDAcidRainComponent* AcidRain =
			Pawn->FindComponentByClass<ULDAcidRainComponent>())
		{
			Env.bAcidRain = AcidRain->IsAcidRaining();
		}
		if (const ULDColdSnapComponent* ColdSnap =
			Pawn->FindComponentByClass<ULDColdSnapComponent>())
		{
			Env.bColdSnap = ColdSnap->IsColdSnapActive();
		}
	}
	return Env;
}

float ALDSilkwormRack::RateMultiplierForSeason(ELDSeason Season) const
{
	switch (Season)
	{
	case ELDSeason::Spring:
		return FMath::Max(SpringRateMultiplier, 0.f);
	case ELDSeason::Summer:
		return FMath::Max(SummerRateMultiplier, 0.f);
	case ELDSeason::Autumn:
		return FMath::Max(AutumnRateMultiplier, 0.f);
	case ELDSeason::Winter:
	default:
		return 0.f; // 冬季蚕卵休眠停产恒 0，不设配置防误开
	}
}

ELDSilkwormPauseReason ALDSilkwormRack::EvaluatePauseReason(
	const FLDSilkwormEnvironment& Env, bool bIgnoreBroken) const
{
	if (GetOccupiedLayers() <= 0)
	{
		return ELDSilkwormPauseReason::Empty;
	}
	if (!bIgnoreBroken && IsBroken())
	{
		return ELDSilkwormPauseReason::Broken;
	}
	if (Env.Season == ELDSeason::Winter)
	{
		return ELDSilkwormPauseReason::Winter;
	}
	if (Env.bAcidRain)
	{
		return ELDSilkwormPauseReason::AcidRain;
	}
	if (Env.bColdSnap)
	{
		return ELDSilkwormPauseReason::ColdSnap;
	}
	// 仓满只在无层推进时报停产：还有层在结茧时结成的茧
	// 暂留等取丝，整架仍在产出（同织布机暂留口径）
	bool bAnyGrowing = false;
	bool bAnyFinished = false;
	for (const FLDSilkwormLayerState& Layer : Layers)
	{
		if (!Layer.bOccupied)
		{
			continue;
		}
		if (Layer.RemainingSeconds > 0.f)
		{
			bAnyGrowing = true;
		}
		else
		{
			bAnyFinished = true;
		}
	}
	if (bAnyFinished && !bAnyGrowing)
	{
		return ELDSilkwormPauseReason::StorageFull;
	}
	return ELDSilkwormPauseReason::None;
}

void ALDSilkwormRack::RefreshEnvironmentCache(
	const FLDSilkwormEnvironment& Env)
{
	const ELDSilkwormPauseReason NewReason = EvaluatePauseReason(Env);
	const bool bChanged = NewReason != CachedPauseReason
		|| Env.Season != CachedSeason;
	CachedSeason = Env.Season;
	CachedPauseReason = NewReason;
	if (bChanged && GetWorld())
	{
		// 停产原因/季节翻转是离散变化，广播让 HUD 提示刷新；
		// 不标脏（环境态不进存档）。BeginPlay 前 GetWorld
		// 可能为空，跳过广播防构造期误发（同蜂箱口径）
		OnSilkwormRackStateChanged.Broadcast(this);
	}
}

int32 ALDSilkwormRack::CollectFinishedToStorage()
{
	int32 Collected = 0;
	const int32 Batch = FMath::Max(SilkPerBatch, 1);
	const int32 Capacity = FMath::Max(StoredSilkCapacity, 1);
	for (FLDSilkwormLayerState& Layer : Layers)
	{
		if (!Layer.bOccupied || Layer.RemainingSeconds > 0.f)
		{
			continue; // 空层/未结茧
		}
		if (StoredSilkCount + Batch > Capacity)
		{
			continue; // 仓位装不下整批：茧暂留本层，不拆批不吞料
		}
		StoredSilkCount += Batch;
		Layer.bOccupied = false;
		Layer.RemainingSeconds = 0.f;
		++Collected;
	}
	return Collected;
}

void ALDSilkwormRack::RackCheck()
{
	StepRack(FMath::Max(CheckIntervalSeconds, 1.f), QueryEnvironment());
	RefreshTimer(); // 蚕层投空即停表，回到零轮询
	// 视觉距离裁剪：远处只推进数值不刷层垫（结茧照常，见
	// 类注释）；玩家靠近后下一拍补刷，交互时另有强刷
	if (APawn* Pawn = UGameplayStatics::GetPlayerPawn(this, 0))
	{
		if (FVector::Dist2D(Pawn->GetActorLocation(), GetActorLocation())
			<= VisualCullDistance)
		{
			RefreshVisual();
		}
	}
}

void ALDSilkwormRack::StepRack(float DeltaSeconds,
	const FLDSilkwormEnvironment& Env, bool bIgnoreBroken)
{
	if (DeltaSeconds <= 0.f)
	{
		return;
	}
	RefreshEnvironmentCache(Env);
	// 先入仓此前暂留的结成茧（蚕丝仓腾出后暂停期也能入仓，
	// 入仓不算结茧进度，暂停不挡，同织布机口径）
	CollectFinishedToStorage();

	// 暂停（破损/冬季休眠/酸雨/寒潮）：进度保留不吞，
	// 物品不丢，恢复自动继续
	const ELDSilkwormPauseReason Reason =
		EvaluatePauseReason(Env, bIgnoreBroken);
	if (Reason == ELDSilkwormPauseReason::Empty
		|| Reason == ELDSilkwormPauseReason::Broken
		|| Reason == ELDSilkwormPauseReason::Winter
		|| Reason == ELDSilkwormPauseReason::AcidRain
		|| Reason == ELDSilkwormPauseReason::ColdSnap)
	{
		RefreshEnvironmentCache(Env);
		return;
	}

	const float Rate = RateMultiplierForSeason(Env.Season);
	if (Rate <= 0.f)
	{
		RefreshEnvironmentCache(Env);
		return;
	}
	for (int32 Index = 0; Index < Layers.Num(); ++Index)
	{
		FLDSilkwormLayerState& Layer = Layers[Index];
		if (!Layer.bOccupied || Layer.RemainingSeconds <= 0.f)
		{
			continue; // 空层/已结茧暂留（等蚕丝仓腾位）
		}
		Layer.RemainingSeconds = FMath::Max(
			Layer.RemainingSeconds - DeltaSeconds * Rate, 0.f);
		if (Layer.RemainingSeconds <= 0.f)
		{
			// 只广播不标脏：一层结茧标脏会让自动存周期写盘，
			// 架内状态靠下一次存档捕获当刻值（见存档注释）
			OnCocoonFinished.Broadcast(this, Index);
			OnSilkwormRackStateChanged.Broadcast(this);
		}
	}
	CollectFinishedToStorage();
	RefreshEnvironmentCache(Env);
}

void ALDSilkwormRack::RefreshTimer()
{
	UWorld* World = GetWorld();
	if (!World)
	{
		return; // 蓝图预览/CDO 上无 World，静默跳过不崩
	}
	FTimerManager& Timers = World->GetTimerManager();
	if (GetOccupiedLayers() <= 0)
	{
		Timers.ClearTimer(RackTimer); // 空架停表零轮询
	}
	else if (!Timers.IsTimerActive(RackTimer))
	{
		const float Interval = FMath::Max(CheckIntervalSeconds, 1.f);
		// 首拍随机错峰：多座蚕架不与织布机/蜂箱同帧齐跳，
		// 把低频小开销摊匀（手机帧时间口径）
		Timers.SetTimer(RackTimer, this,
			&ALDSilkwormRack::RackCheck, Interval, /*bLoop=*/true,
			/*FirstDelay=*/FMath::FRandRange(0.1f, Interval));
	}
}

void ALDSilkwormRack::EnsurePlaceholderVisuals()
{
	// 引擎内置 Cube（100cm 边长，与织布机占位同口径）：
	// 正式网格未导入/未指定时仍有实体+末世染色，不隐形
	// 不白膜。加载失败静默（蚕架数值照常运转）。
	UStaticMesh* Cube = LoadObject<UStaticMesh>(
		nullptr, TEXT("/Engine/BasicShapes/Cube.Cube"));
	if (!Cube)
	{
		return;
	}
	// 底托盘：蓝图已指定正式网格不动；否则占位 Cube+木色
	// 染色（BeginPlay 先于建造组件占位盒检查，HasMesh
	// 为真不会被通用占位盒覆盖，同织布机口径）
	if (Mesh && !Mesh->GetStaticMesh())
	{
		Mesh->SetStaticMesh(Cube);
		ApplyPlaceholderTint(BaseTintMaterial, Mesh, TrayColor());
	}
	// 拼装件与布局表同序（Tray0 已落 Mesh 跳过）：
	// 按件名染色，蓝图已给组件指定网格时不覆盖
	int32 AssemblyIndex = 0;
	for (const FLDPreviewPartLayout& Layout : GetPlaceholderPartLayouts())
	{
		if (Layout.PartName == FName(TEXT("Tray0")))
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
	for (int32 Index = 0; Index < LayerMatMeshes.Num(); ++Index)
	{
		UStaticMeshComponent* Mat = LayerMatMeshes[Index];
		if (Mat && !Mat->GetStaticMesh())
		{
			Mat->SetStaticMesh(Cube);
			// 层垫约 56x136x3cm 扁盒，铺在托盘上 4cm
			//（托盘顶 +2.5cm、垫心 +4cm）；显隐/颜色在
			// RefreshVisual 按蚕层刷
			Mat->SetRelativeScale3D(FVector(0.56f, 1.36f, 0.03f));
			Mat->SetRelativeLocation(
				FVector(0.f, 0.f, LayerTrayZ[Index] + 4.f));
			Mat->SetVisibility(false);
		}
	}
	if (SilkPileMesh && !SilkPileMesh->GetStaticMesh())
	{
		SilkPileMesh->SetStaticMesh(Cube);
		ApplyPlaceholderTint(PileTintMaterial,
			SilkPileMesh, SilkPileColor());
	}
}

void ALDSilkwormRack::RefreshVisual()
{
	const bool bBroken = IsBroken();
	const bool bDormant = CachedSeason == ELDSeason::Winter;
	for (int32 Index = 0; Index < LayerMatMeshes.Num(); ++Index)
	{
		UStaticMeshComponent* Mat = LayerMatMeshes[Index];
		if (!Mat)
		{
			continue;
		}
		const bool bOccupied = Layers.IsValidIndex(Index)
			&& Layers[Index].bOccupied;
		// 占用层数与可见层垫数一一对应：空层隐藏对应层垫
		Mat->SetVisibility(bOccupied);
		if (bOccupied && MatTintMaterials.IsValidIndex(Index))
		{
			// 层垫状态色：破损灰褐 > 已结茧茧白 > 冬季休眠
			// 灰蓝 > 结茧中饲料灰绿（只染占位层垫，正式网格
			// 同口径恒染色）
			const FLDSilkwormLayerState& Layer = Layers[Index];
			const FLinearColor Color = bBroken ? BrokenMatColor()
				: (Layer.RemainingSeconds <= 0.f ? FinishedMatColor()
					: (bDormant ? DormantMatColor() : FeedingMatColor()));
			ApplyPlaceholderTint(MatTintMaterials[Index], Mat, Color);
		}
	}
	if (SilkPileMesh)
	{
		SilkPileMesh->SetVisibility(StoredSilkCount > 0);
	}
}

void ALDSilkwormRack::ApplyPlaceholderTint(UMaterialInstanceDynamic*& Mid,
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

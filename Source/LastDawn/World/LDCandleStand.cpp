#include "World/LDCandleStand.h"
#include "Components/BoxComponent.h"
#include "Components/PointLightComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/StaticMesh.h"
#include "Engine/World.h"
#include "GameFramework/Pawn.h"
#include "Kismet/GameplayStatics.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "Systems/LDSaveSubsystem.h"
#include "TimerManager.h"

DEFINE_LOG_CATEGORY_STATIC(LogLDCandleStand, Log, All);

namespace
{
// 占位色（灰黄低饱和末世色，绝不白膜；FColor 为 sRGB，
// 构造 FLinearColor 时转线性，与晾晒架/蜂箱占位色同口径）。
// 正式底盘网格不染色，拼装件是常驻件恒染色；破损时木件
// 转焦暗色提示（见 RefreshVisual）。
FLinearColor BaseColor() { return FLinearColor(FColor(104, 84, 58)); }        // 底盘木褐
FLinearColor StemColor() { return FLinearColor(FColor(116, 92, 62)); }        // 立柱旧木
FLinearColor DishColor() { return FLinearColor(FColor(128, 104, 70)); }       // 蜡盘浅木
FLinearColor BrokenWoodColor() { return FLinearColor(FColor(62, 52, 44)); }   // 破损焦暗
FLinearColor WaxColor() { return FLinearColor(FColor(214, 196, 158)); }       // 燃料柱暖米（烧蜡）
FLinearColor OilColor() { return FLinearColor(FColor(198, 148, 74)); }        // 燃料柱琥珀（烧油）
FLinearColor WickColor() { return FLinearColor(FColor(38, 32, 26)); }         // 烛芯深褐
FLinearColor FlameOuterColor() { return FLinearColor(FColor(255, 140, 40)); } // 外焰橙
FLinearColor FlameInnerColor() { return FLinearColor(FColor(255, 214, 120)); }// 内焰 pale 黄

// 燃料柱几何口径（与布局表 WaxColumn 一致）：底面贴蜡盘
// 顶 66cm，满仓高 30cm；占位柱高度随燃料总份数缩放
constexpr float WaxBaseZ = 66.f;
constexpr float WaxFullHeight = 30.f;
constexpr float WaxFullScaleXY = 0.16f;

// 布局表件名 -> 占位色（本体染色用；ghost 统一套绿/红
// 材质不读此表）。未知件名回退底盘色不崩。
FLinearColor ColorForPart(const FName& PartName)
{
	if (PartName == FName(TEXT("Stem")))
	{
		return StemColor();
	}
	if (PartName == FName(TEXT("Dish")))
	{
		return DishColor();
	}
	return BaseColor();
}
} // namespace

TArray<FLDItemAmount> ALDCandleStand::BuildCosts()
{
	// 木板做木座立柱、纤维做蜡盘衬垫绑扎；无废铁（低成本
	// 小件定位，造价低于蜂箱 6/4、晾晒架 4/4）。Id 实查
	// 物品表：Plank 木板、Fiber 纤维均存在。
	return { FLDItemAmount(TEXT("Plank"), 4),
		FLDItemAmount(TEXT("Fiber"), 2) };
}

const TArray<FLDPreviewPartLayout>& ALDCandleStand::GetPlaceholderPartLayouts()
{
	// 静态表只建一次：本体构造与建造 ghost 共用。圆形木座
	// 烛台（Cube 拼装近似）：底盘、立柱、蜡盘、蜡柱、烛芯，
	// 总高约 100cm（腰高小台，烛光在玩家腰腹高度照台周）。
	// BaseBoard 为底盘，本体走继承的 Mesh 组件（见构造）；
	// WaxColumn 本体换圆柱、Wick 本体单独组件，ghost 按
	// 整表拼池内件形状一致。不含火焰（空台未点燃无火焰）。
	static const TArray<FLDPreviewPartLayout> Layouts = []()
	{
		TArray<FLDPreviewPartLayout> Table;
		auto Add = [&Table](const TCHAR* Name, const FVector& Location,
			const FVector& Scale)
		{
			FLDPreviewPartLayout Layout;
			Layout.PartName = FName(Name);
			Layout.Location = Location;
			Layout.Scale = Scale;
			Layout.Rotation = FRotator::ZeroRotator;
			Table.Add(Layout);
		};
		Add(TEXT("BaseBoard"), FVector(0.f, 0.f, 3.f),
			FVector(0.44f, 0.44f, 0.06f));
		Add(TEXT("Stem"), FVector(0.f, 0.f, 33.5f),
			FVector(0.10f, 0.10f, 0.55f));
		Add(TEXT("Dish"), FVector(0.f, 0.f, 63.5f),
			FVector(0.30f, 0.30f, 0.05f));
		// 蜡柱：底 66 顶 96（满仓高），本体圆柱同缩放口径
		Add(TEXT("WaxColumn"), FVector(0.f, 0.f, 81.f),
			FVector(WaxFullScaleXY, WaxFullScaleXY, 0.30f));
		Add(TEXT("Wick"), FVector(0.f, 0.f, 98.f),
			FVector(0.02f, 0.02f, 0.04f));
		return Table;
	}();
	return Layouts;
}

ALDCandleStand::ALDCandleStand()
{
	PrimaryActorTick.bCanEverTick = false; // 手机架构：低频定时器，不开 Tick

	// 旧单资源放置路径（ALDBuildPiece::TryPlace）的造价兜底；
	// 正式造价建议 BuildCosts()（木板+纤维），集成方登记建造表
	CostResource = TEXT("Plank");
	CostAmount = 4;
	MaxHealth = SuggestedMaxHealth;
	Health = MaxHealth;

	// 底盘走继承的 Mesh 组件（建造 ghost 预览/占位盒口径
	// 与之对齐）；本类无碰撞，交互与防穿靠 HitBox（同晾晒
	// 架口径：正式网格简单碰撞不可靠，不靠它挡射线）
	if (Mesh)
	{
		Mesh->SetCollisionEnabled(ECollisionEnabled::NoCollision);
		Mesh->SetCastShadow(false); // 默认均衡档阴影预算留给建筑/角色
	}

	// 拼装件走共享布局表（与建造 ghost 实形同表，见
	// GetPlaceholderPartLayouts）：BaseBoard 落到继承的
	// Mesh、WaxColumn/Wick 落到单独组件（显隐/缩放需
	// Movable），其余进 AssemblyParts。蓝图指定正式底盘
	// 网格时 BeginPlay 不覆盖 Mesh。
	for (const FLDPreviewPartLayout& Layout : GetPlaceholderPartLayouts())
	{
		UStaticMeshComponent* Part = nullptr;
		if (Layout.PartName == FName(TEXT("BaseBoard")))
		{
			Part = Mesh.Get();
		}
		else if (Layout.PartName == FName(TEXT("WaxColumn")))
		{
			WaxMesh = CreateDefaultSubobject<UStaticMeshComponent>(
				TEXT("WaxMesh"));
			Part = WaxMesh;
		}
		else if (Layout.PartName == FName(TEXT("Wick")))
		{
			WickMesh = CreateDefaultSubobject<UStaticMeshComponent>(
				TEXT("WickMesh"));
			Part = WickMesh;
		}
		else
		{
			Part = CreateDefaultSubobject<UStaticMeshComponent>(
				*Layout.PartName.ToString());
			AssemblyParts.Add(Part);
		}
		if (Part)
		{
			if (Part != Mesh.Get())
			{
				Part->SetupAttachment(RootComponent);
			}
			Part->SetRelativeLocation(Layout.Location);
			Part->SetRelativeScale3D(Layout.Scale);
			Part->SetRelativeRotation(Layout.Rotation);
			Part->SetCollisionEnabled(ECollisionEnabled::NoCollision);
			Part->SetCastShadow(false);
		}
	}
	AssemblyTintMaterials.SetNum(AssemblyParts.Num());
	// 蜡柱/烛芯随燃料显隐、蜡柱高度随余量缩放：需 Movable
	if (WaxMesh)
	{
		WaxMesh->SetMobility(EComponentMobility::Movable);
		WaxMesh->SetVisibility(false); // 空仓起步，BeginPlay 按预置刷
	}
	if (WickMesh)
	{
		WickMesh->SetMobility(EComponentMobility::Movable);
		WickMesh->SetVisibility(false);
	}

	// 火焰双锥体（不在 ghost 布局表内，点燃才显）：外焰
	// 高约 26cm、内焰高约 16cm，锥底贴烛芯顶（满仓蜡柱
	// 顶 96cm，占位蜡柱变矮时 RefreshVisual 跟随升降）
	auto MakeFlameMesh = [this](const TCHAR* Name, float ScaleXY,
		float ScaleZ, float CenterZ) -> UStaticMeshComponent*
	{
		UStaticMeshComponent* Comp =
			CreateDefaultSubobject<UStaticMeshComponent>(Name);
		Comp->SetupAttachment(RootComponent);
		Comp->SetRelativeLocation(FVector(0.f, 0.f, CenterZ));
		Comp->SetRelativeScale3D(FVector(ScaleXY, ScaleXY, ScaleZ));
		Comp->SetCollisionEnabled(ECollisionEnabled::NoCollision);
		Comp->SetCastShadow(false);
		Comp->SetMobility(EComponentMobility::Movable); // 显隐/升降需 Movable
		Comp->SetVisibility(false);
		return Comp;
	};
	FlameOuterMesh = MakeFlameMesh(TEXT("FlameOuterMesh"), 0.09f, 0.26f, 109.f);
	FlameInnerMesh = MakeFlameMesh(TEXT("FlameInnerMesh"), 0.05f, 0.16f, 104.f);

	// 暖色小点光源：无阴影恒定（全档不开，见头文件类注释），
	// 强度/半径在 RefreshVisual 按配置同步（蓝图改配置即生效）
	CandleLight = CreateDefaultSubobject<UPointLightComponent>(
		TEXT("CandleLight"));
	CandleLight->SetupAttachment(RootComponent);
	CandleLight->SetRelativeLocation(FVector(0.f, 0.f, 111.f));
	CandleLight->SetMobility(EComponentMobility::Movable); // 显隐/升降需 Movable
	CandleLight->SetLightColor(FLinearColor(FColor(255, 176, 92))); // 烛光暖黄
	CandleLight->SetIntensity(LightIntensity);
	CandleLight->SetAttenuationRadius(LightRadius);
	CandleLight->SetCastShadows(false);
	CandleLight->SetVisibility(false);

	HitBox = CreateDefaultSubobject<UBoxComponent>(TEXT("HitBox"));
	HitBox->SetupAttachment(RootComponent);
	// 台体约宽 44cm、高 100cm：盒体罩住整台供射线命中与
	// 防穿台，不挡感染者/战斗射线（烛台不是掩体，与晾晒
	// 架同口径，只多挡 Pawn）
	HitBox->InitBoxExtent(FVector(26.f, 26.f, 55.f));
	HitBox->SetRelativeLocation(FVector(0.f, 0.f, 55.f));
	HitBox->SetCollisionEnabled(ECollisionEnabled::QueryOnly);
	HitBox->SetCollisionObjectType(ECC_WorldStatic);
	HitBox->SetCollisionResponseToAllChannels(ECR_Ignore);
	HitBox->SetCollisionResponseToChannel(ECC_Visibility, ECR_Block);
	HitBox->SetCollisionResponseToChannel(ECC_Pawn, ECR_Block);
	HitBox->SetCastShadow(false);
}

void ALDCandleStand::BeginPlay()
{
	Super::BeginPlay();
	if (StandId.IsNone())
	{
		// 自建件/手工摆放没填 Id：按落点坐标派生（10cm 粒度，
		// 建造吸附 300cm 网格下同点叠放才会撞，见存档注释）
		const FVector Loc = GetActorLocation();
		StandId = FName(*FString::Printf(TEXT("CandleStand_Built_%d_%d"),
			FMath::RoundToInt(Loc.X / 10.f), FMath::RoundToInt(Loc.Y / 10.f)));
	}
	// 预置燃料/点燃直接落状态不广播事件（开局摆景不该触发
	// 任务/音效监听，同蜂箱预置口径）；读档后以存档为准
	// ApplySave 覆盖。破损台预置点燃不生效（与 ToggleLit
	// 口径一致，不留破损燃烧的活状态）。共享仓先钳蜂蜡、
	// 食用油按剩余仓位钳（与 ApplySave 同口径）；当前种
	// 有蜡先烧蜡、只有油烧油。
	FuelBlocks = FMath::Clamp(InitialFuelBlocks, 0,
		FMath::Max(FuelCapacityBlocks, 1));
	OilPortions = FMath::Clamp(InitialOilPortions, 0,
		FMath::Max(FuelCapacityBlocks, 1) - FuelBlocks);
	CurrentFuelType = FuelBlocks > 0 ? ELDCandleFuelType::Beeswax
		: (OilPortions > 0 ? ELDCandleFuelType::CookingOil
			: ELDCandleFuelType::None);
	CurrentBlockRemainingSeconds = CurrentFuelType != ELDCandleFuelType::None
		? BurnSecondsPerUnit(CurrentFuelType) : 0.f;
	bLit = bInitialLit && GetTotalFuelCount() > 0 && !IsBroken();
	EnsurePlaceholderVisuals();
	RefreshVisual();
	RefreshTimer();
}

void ALDCandleStand::EndPlay(const EEndPlayReason::Type EndPlayReason)
{
	GetWorldTimerManager().ClearTimer(BurnTimer);
	Super::EndPlay(EndPlayReason);
}

bool ALDCandleStand::Interact(AActor* Interactor)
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
		return false; // 与晾晒架/蜂箱 Interact 同口径：距离校验在被交互方
	}
	RefreshBrokenState(); // 分发前破损自动熄灭对齐当刻
	RefreshVisual(); // 玩家已在跟前，火焰/蜡柱立即对齐当前状态
	if (!OnCandleInteractRequested.IsBound())
	{
		UE_LOG(LogLDCandleStand, Warning,
			TEXT("烛台 %s 被交互但 OnCandleInteractRequested 无人监听，"
				"集成方须绑委托按修理/熄灭/点燃/加料分发（或直接调 "
				"ToggleLit/AddFuel/AddOilFuel），本次无动作。"),
			*GetName());
		return false;
	}
	OnCandleInteractRequested.Broadcast(this, Who);
	return true;
}

FText ALDCandleStand::GetInteractPrompt() const
{
	if (IsBroken())
	{
		return FText::Format(
			FText::FromString(TEXT("烛台破损，需修理（耐久 {0}/{1}）")),
			FText::AsNumber(FMath::RoundToInt(FMath::Max(Health, 0.f))),
			FText::AsNumber(FMath::RoundToInt(FMath::Max(MaxHealth, 1.f))));
	}
	if (bLit)
	{
		// 与集成方分流一致（Docs/CandleStand.md §5.7）：满仓
		// 无料可加，交互直接熄灭；未满交互开加料面板（补料/
		// 熄灭都在面板里），提示明说不冒充一键熄灭
		return FText::Format(
			FText::FromString(GetFreeFuelCapacity() > 0
				? TEXT("烛台燃料（{0}，还可燃约 {1} 分钟，可补料或熄灭）")
				: TEXT("熄灭烛台（{0}，还可燃约 {1} 分钟）")),
			FText::FromString(FuelSummaryText()),
			FText::AsNumber(FMath::RoundToInt(
				GetTotalBurnSecondsRemaining() / 60.f)));
	}
	if (GetTotalFuelCount() > 0)
	{
		return FText::Format(
			FText::FromString(TEXT("点燃烛台（{0}）")),
			FText::FromString(FuelSummaryText()));
	}
	return FText::FromString(TEXT("添加蜂蜡或食用油点亮烛台"));
}

FString ALDCandleStand::GetStatusText() const
{
	const int32 HealthNow = FMath::RoundToInt(FMath::Max(Health, 0.f));
	const int32 HealthMax = FMath::RoundToInt(FMath::Max(MaxHealth, 1.f));
	if (IsBroken())
	{
		return FString::Printf(
			TEXT("烛台·破损 %s 耐久 %d/%d（修理后才能点燃）"),
			*FuelSummaryText(), HealthNow, HealthMax);
	}
	if (bLit)
	{
		return FString::Printf(
			TEXT("烛台·燃烧中（烧%s）%s（还可燃约 %d 分钟）耐久 %d/%d"),
			CurrentFuelType == ELDCandleFuelType::CookingOil
				? TEXT("食用油") : TEXT("蜂蜡"),
			*FuelSummaryText(),
			FMath::RoundToInt(GetTotalBurnSecondsRemaining() / 60.f),
			HealthNow, HealthMax);
	}
	if (GetTotalFuelCount() > 0)
	{
		return FString::Printf(
			TEXT("烛台·未点燃 %s（还可燃约 %d 分钟）耐久 %d/%d"),
			*FuelSummaryText(),
			FMath::RoundToInt(GetTotalBurnSecondsRemaining() / 60.f),
			HealthNow, HealthMax);
	}
	return FString::Printf(
		TEXT("烛台·未点燃 无燃料（需添加蜂蜡或食用油）耐久 %d/%d"),
		HealthNow, HealthMax);
}

ELDCandleToggleResult ALDCandleStand::ToggleLit(FString& OutReason)
{
	if (bLit)
	{
		Extinguish(ELDCandleExtinguishReason::Manual);
		OutReason = TEXT("已熄灭烛台");
		return ELDCandleToggleResult::Extinguished;
	}
	if (IsBroken())
	{
		OutReason = TEXT("烛台已破损，需先修理才能点燃");
		return ELDCandleToggleResult::Broken;
	}
	if (GetTotalFuelCount() <= 0)
	{
		OutReason = TEXT("烛台里没有燃料，先添加蜂蜡或食用油");
		return ELDCandleToggleResult::NoFuel;
	}
	LightUp();
	OutReason = TEXT("已点燃烛台");
	return ELDCandleToggleResult::Lit;
}

int32 ALDCandleStand::AddFuel(int32 RequestedBlocks)
{
	return AddFuelOfType(ELDCandleFuelType::Beeswax, RequestedBlocks);
}

int32 ALDCandleStand::AddOilFuel(int32 RequestedPortions)
{
	return AddFuelOfType(ELDCandleFuelType::CookingOil, RequestedPortions);
}

int32 ALDCandleStand::AddFuelOfType(ELDCandleFuelType Type, int32 Requested)
{
	const int32 Added = FMath::Min(FMath::Max(Requested, 0),
		GetFreeFuelCapacity());
	if (Added <= 0)
	{
		return 0; // 满仓/请求无效：不改状态，集成方别扣背包
	}
	if (GetTotalFuelCount() <= 0)
	{
		// 空仓加料：先加的种类成为当前种，第一份余量按
		// 该种类整份起算
		CurrentFuelType = Type;
		CurrentBlockRemainingSeconds = BurnSecondsPerUnit(Type);
	}
	if (Type == ELDCandleFuelType::CookingOil)
	{
		OilPortions += Added;
		OnCandleOilChanged.Broadcast(this, OilPortions);
	}
	else
	{
		FuelBlocks += Added;
		OnCandleFuelChanged.Broadcast(this, FuelBlocks);
	}
	NotifyStateChanged();
	return Added;
}

int32 ALDCandleStand::RetrieveFuel(ELDCandleFuelType Type, int32 MaxCount)
{
	if (Type != ELDCandleFuelType::Beeswax
		&& Type != ELDCandleFuelType::CookingOil)
	{
		return 0; // None 不是可取种类，不改状态
	}
	return RemoveFuelOfType(Type, MaxCount);
}

int32 ALDCandleStand::RemoveFuel(int32 MaxBlocks)
{
	return RemoveFuelOfType(ELDCandleFuelType::Beeswax, MaxBlocks);
}

int32 ALDCandleStand::RemoveOilFuel(int32 MaxPortions)
{
	return RemoveFuelOfType(ELDCandleFuelType::CookingOil, MaxPortions);
}

int32 ALDCandleStand::RemoveFuelOfType(ELDCandleFuelType Type, int32 MaxCount)
{
	const int32 Removable = Type == ELDCandleFuelType::CookingOil
		? GetRemovableOilPortions() : GetRemovableFuelBlocks();
	const int32 Removed = FMath::Min(FMath::Max(MaxCount, 0), Removable);
	if (Removed <= 0)
	{
		return 0; // 无整份可取（空仓/只剩燃烧中或部分烧过的当前份）
	}
	if (Type == ELDCandleFuelType::CookingOil)
	{
		OilPortions -= Removed;
		OnCandleOilChanged.Broadcast(this, OilPortions);
	}
	else
	{
		FuelBlocks -= Removed;
		OnCandleFuelChanged.Broadcast(this, FuelBlocks);
	}
	if (GetTotalFuelCount() <= 0)
	{
		// 仓内取空：正常取料取不走燃烧中的当前份，点燃中
		// 走到这里只剩防御情形（状态被外部改动）；无料自动
		// 熄灭，Extinguish 内含标脏+状态广播，未点燃则普通
		// 状态收尾
		CurrentFuelType = ELDCandleFuelType::None;
		CurrentBlockRemainingSeconds = 0.f;
		if (bLit)
		{
			Extinguish(ELDCandleExtinguishReason::FuelRemoved);
		}
		else
		{
			NotifyStateChanged();
		}
		return Removed;
	}
	if (FuelCountOfType(CurrentFuelType) <= 0)
	{
		// 当前种被取空、仓内还剩另一种：自动切到另一种
		// 整份（未点燃时下一份换种；燃烧中的当前份取不走，
		// 点燃中正常不会走到这里，属防御路径，无余量损失）
		CurrentFuelType = FuelBlocks > 0 ? ELDCandleFuelType::Beeswax
			: ELDCandleFuelType::CookingOil;
		CurrentBlockRemainingSeconds = BurnSecondsPerUnit(CurrentFuelType);
	}
	NotifyStateChanged();
	return Removed;
}

void ALDCandleStand::SimulateSeconds(float Seconds)
{
	if (!bLit)
	{
		return; // 未点燃无燃烧可模拟（蜡/油不自燃不挥发）
	}
	if (IsBroken())
	{
		Extinguish(ELDCandleExtinguishReason::Broken);
		return;
	}
	// 按燃烧检查间隔分步：一步跨太久会跳过「一块烧完滚
	// 下一块」的中间口径，分步后与真实定时器结果一致。
	// 步数上限防误传超大值卡死（5 秒一拍时上限约 5.8 天
	// 游戏时间，同蜂箱/晾晒架）
	const float Step = FMath::Max(BurnCheckIntervalSeconds, 1.f);
	float Remaining = FMath::Max(Seconds, 0.f);
	int32 Guard = 0;
	while (Remaining > 0.f && Guard++ < 100000 && bLit)
	{
		const float Dt = FMath::Min(Step, Remaining);
		StepBurn(Dt);
		Remaining -= Dt;
	}
	RefreshTimer();
	RefreshVisual();
}

void ALDCandleStand::RefreshBrokenState()
{
	if (bLit && IsBroken())
	{
		Extinguish(ELDCandleExtinguishReason::Broken);
		return;
	}
	RefreshVisual(); // 破损染色/修理恢复染色同步
}

bool ALDCandleStand::IsBroken() const
{
	return Health <= FMath::Clamp(BrokenHealthFraction, 0.f, 1.f)
		* FMath::Max(MaxHealth, 1.f);
}

int32 ALDCandleStand::GetFreeFuelCapacity() const
{
	return FMath::Max(FMath::Max(FuelCapacityBlocks, 1)
		- GetTotalFuelCount(), 0);
}

FLDCandleFuelSnapshot ALDCandleStand::GetFuelSnapshot() const
{
	FLDCandleFuelSnapshot Snapshot;
	Snapshot.WaxBlocks = FuelBlocks;
	Snapshot.OilPortions = OilPortions;
	Snapshot.CapacityBlocks = FMath::Max(FuelCapacityBlocks, 1);
	Snapshot.FreeCapacity = GetFreeFuelCapacity();
	Snapshot.CurrentFuelType = CurrentFuelType;
	Snapshot.bLit = bLit;
	Snapshot.bBroken = IsBroken();
	Snapshot.CurrentUnitRemainingSeconds =
		GetTotalFuelCount() > 0 ? CurrentBlockRemainingSeconds : 0.f;
	Snapshot.TotalBurnSecondsRemaining = GetTotalBurnSecondsRemaining();
	Snapshot.BurnSecondsPerWaxBlock =
		BurnSecondsPerUnit(ELDCandleFuelType::Beeswax);
	Snapshot.BurnSecondsPerOilPortion =
		BurnSecondsPerUnit(ELDCandleFuelType::CookingOil);
	Snapshot.RemovableWaxBlocks = GetRemovableFuelBlocks();
	Snapshot.RemovableOilPortions = GetRemovableOilPortions();
	Snapshot.bCurrentUnitPartial = IsCurrentUnitPartial();
	return Snapshot;
}

float ALDCandleStand::BurnSecondsPerUnit(ELDCandleFuelType Type) const
{
	return FMath::Max(Type == ELDCandleFuelType::CookingOil
		? BurnSecondsPerOilPortion : BurnSecondsPerBlock, 1.f);
}

int32 ALDCandleStand::FuelCountOfType(ELDCandleFuelType Type) const
{
	if (Type == ELDCandleFuelType::CookingOil)
	{
		return OilPortions;
	}
	if (Type == ELDCandleFuelType::Beeswax)
	{
		return FuelBlocks;
	}
	return 0;
}

bool ALDCandleStand::IsCurrentUnitPartial() const
{
	return CurrentFuelType != ELDCandleFuelType::None
		&& CurrentBlockRemainingSeconds > 0.f
		&& CurrentBlockRemainingSeconds
			< BurnSecondsPerUnit(CurrentFuelType) - KINDA_SMALL_NUMBER;
}

int32 ALDCandleStand::GetRemovableFuelBlocks() const
{
	// 当前份若为蜂蜡：正在燃烧不可取（须先熄灭），部分
	// 烧过熄灭后也取不回（余量只能烧完或留台）；当前种
	// 为食用油时蜂蜡全是排队整块，点燃中也可取
	const int32 Locked = CurrentFuelType == ELDCandleFuelType::Beeswax
		&& (bLit || IsCurrentUnitPartial()) ? 1 : 0;
	return FMath::Max(FuelBlocks - Locked, 0);
}

int32 ALDCandleStand::GetRemovableOilPortions() const
{
	const int32 Locked = CurrentFuelType == ELDCandleFuelType::CookingOil
		&& (bLit || IsCurrentUnitPartial()) ? 1 : 0;
	return FMath::Max(OilPortions - Locked, 0);
}

int32 ALDCandleStand::GetRemovableFuelCount(ELDCandleFuelType Type) const
{
	if (Type == ELDCandleFuelType::CookingOil)
	{
		return GetRemovableOilPortions();
	}
	if (Type == ELDCandleFuelType::Beeswax)
	{
		return GetRemovableFuelBlocks();
	}
	return 0;
}

float ALDCandleStand::GetTotalBurnSecondsRemaining() const
{
	if (GetTotalFuelCount() <= 0)
	{
		return 0.f;
	}
	// 当前份余量 + 其余整份按各自种类加权（当前种的其余
	// 份数 = 该种总数 - 1）
	const int32 WaxWhole = FuelBlocks
		- (CurrentFuelType == ELDCandleFuelType::Beeswax ? 1 : 0);
	const int32 OilWhole = OilPortions
		- (CurrentFuelType == ELDCandleFuelType::CookingOil ? 1 : 0);
	return CurrentBlockRemainingSeconds
		+ static_cast<float>(FMath::Max(WaxWhole, 0))
			* BurnSecondsPerUnit(ELDCandleFuelType::Beeswax)
		+ static_cast<float>(FMath::Max(OilWhole, 0))
			* BurnSecondsPerUnit(ELDCandleFuelType::CookingOil);
}

FString ALDCandleStand::FuelSummaryText() const
{
	if (FuelBlocks > 0 && OilPortions > 0)
	{
		return FString::Printf(TEXT("蜂蜡 x%d · 食用油 x%d"),
			FuelBlocks, OilPortions);
	}
	if (OilPortions > 0)
	{
		return FString::Printf(TEXT("食用油 x%d"), OilPortions);
	}
	if (FuelBlocks > 0)
	{
		return FString::Printf(TEXT("蜂蜡 x%d"), FuelBlocks);
	}
	return TEXT("无燃料");
}

float ALDCandleStand::GetLightAttractionBonusAt(const FVector& Location) const
{
	if (!bLit)
	{
		return 0.f; // 未点燃无光，不暴露（昼夜系数归吸引组件）
	}
	// 油焰更亮：满额/外半径按当前燃料种类取值（烧油
	// 0.12/550cm、烧蜡 0.10/500cm，满额半径共用）
	const bool bOil = CurrentFuelType == ELDCandleFuelType::CookingOil;
	const float Bonus = FMath::Clamp(
		bOil ? OilAttractionBonus : AttractionBonus, 0.f, 1.f);
	const float Full = FMath::Max(AttractionFullRadius, 0.f);
	// 外半径填反/等于满额半径时钳到满额+1 防除零（不按
	// 全图满额处理，避免配置错误变成全图暴露）
	const float Outer = FMath::Max(
		bOil ? OilAttractionOuterRadius : AttractionOuterRadius,
		Full + 1.f);
	const float Dist = FVector::Dist2D(Location, GetActorLocation());
	if (Dist <= Full)
	{
		return Bonus;
	}
	if (Dist >= Outer)
	{
		return 0.f;
	}
	return Bonus * (1.f - (Dist - Full) / (Outer - Full));
}

FString ALDCandleStand::GetDemolishBlockReason() const
{
	if (CanDemolish())
	{
		return FString();
	}
	return FString::Printf(
		TEXT("烛台里还有%s，先取回或烧完再拆除"), *FuelSummaryText());
}

FLDCandleStandSave ALDCandleStand::ExportSave() const
{
	FLDCandleStandSave Data;
	Data.StandId = StandId;
	Data.Location = GetActorLocation();
	Data.Rotation = GetActorRotation();
	Data.Health = Health;
	Data.FuelBlocks = FuelBlocks;
	Data.OilPortions = OilPortions;
	Data.CurrentFuelType = CurrentFuelType;
	Data.CurrentBlockRemainingSeconds = CurrentBlockRemainingSeconds;
	Data.bLit = bLit;
	return Data;
}

void ALDCandleStand::ApplySave(const FLDCandleStandSave& Data)
{
	// StandId 以本台配置/派生为准不被存档覆盖；Location/
	// Rotation 不传送（落点以建造重生/关卡为准，同晾晒架
	// 口径）；Health >=0 才钳制恢复（-1 未记录不覆盖）
	if (Data.Health >= 0.f)
	{
		Health = FMath::Clamp(Data.Health, 0.f, FMath::Max(MaxHealth, 1.f));
	}
	// 共享仓钳制：蜂蜡先钳、食用油按剩余仓位钳。旧档
	// （v40..v45）无 OilPortions/CurrentFuelType 字段反序
	// 列化为 0/None：蜡量按旧口径原样恢复不重置、油量
	// 为 0，当前种下方按仓内燃料推断（有蜡推蜂蜡）。
	FuelBlocks = FMath::Clamp(Data.FuelBlocks, 0,
		FMath::Max(FuelCapacityBlocks, 1));
	OilPortions = FMath::Clamp(Data.OilPortions, 0,
		FMath::Max(FuelCapacityBlocks, 1) - FuelBlocks);
	CurrentFuelType = Data.CurrentFuelType;
	if (FuelCountOfType(CurrentFuelType) <= 0)
	{
		// 当前种未记录（旧档 None）或与仓内燃料对不上
		// （坏档）：按仓内实际燃料推断，有蜡先烧蜡
		CurrentFuelType = FuelBlocks > 0 ? ELDCandleFuelType::Beeswax
			: (OilPortions > 0 ? ELDCandleFuelType::CookingOil
				: ELDCandleFuelType::None);
	}
	CurrentBlockRemainingSeconds = FMath::Clamp(
		Data.CurrentBlockRemainingSeconds, 0.f,
		CurrentFuelType != ELDCandleFuelType::None
			? BurnSecondsPerUnit(CurrentFuelType) : 0.f);
	if (GetTotalFuelCount() <= 0)
	{
		CurrentBlockRemainingSeconds = 0.f;
	}
	else if (CurrentBlockRemainingSeconds <= 0.f)
	{
		// 有燃料但当前份余量未记录（坏档/旧档）：按该种类
		// 整份恢复，不让整份燃料凭空消失（与空仓加料同口径）
		CurrentBlockRemainingSeconds = BurnSecondsPerUnit(CurrentFuelType);
	}
	// 破损或无燃料时存档点燃态不恢复（与 ToggleLit 口径
	// 一致，不留破损燃烧/无料燃烧的活状态）
	bLit = Data.bLit && GetTotalFuelCount() > 0 && !IsBroken();
	// 直接落状态不广播事件：读档恢复不该被任务/UI 误报成
	// 新事件（同晾晒架 ImportState 口径），也不标脏
	RefreshTimer();
	RefreshVisual();
}

void ALDCandleStand::BurnCheck()
{
	if (bLit && IsBroken())
	{
		// 耐久被外部打到破损线：下一拍自动熄灭（本类无受击
		// 回调，靠燃烧拍轮询，见头文件类注释）
		Extinguish(ELDCandleExtinguishReason::Broken);
		return;
	}
	StepBurn(FMath::Max(BurnCheckIntervalSeconds, 1.f));
	RefreshTimer(); // 燃料烧完熄灭后停表，回到零轮询
	RefreshVisual(); // 光源/火焰距离裁剪每拍对齐（靠近补显）
}

void ALDCandleStand::StepBurn(float DeltaSeconds)
{
	if (!bLit || DeltaSeconds <= 0.f)
	{
		return;
	}
	CurrentBlockRemainingSeconds -= DeltaSeconds;
	bool bWaxConsumed = false;
	bool bOilConsumed = false;
	while (CurrentBlockRemainingSeconds <= 0.f
		&& GetTotalFuelCount() > 0)
	{
		// 当前份烧完：滚下一份，余量结转不吞秒（一步跨份
		// 时多烧的秒数从下一份扣，与真实定时器口径一致）。
		// 先烧完当前种类，该种无份再切另一种（不交替）。
		if (CurrentFuelType == ELDCandleFuelType::CookingOil)
		{
			--OilPortions;
			bOilConsumed = true;
		}
		else
		{
			--FuelBlocks;
			bWaxConsumed = true;
		}
		if (FuelCountOfType(CurrentFuelType) <= 0
			&& GetTotalFuelCount() > 0)
		{
			CurrentFuelType = FuelBlocks > 0
				? ELDCandleFuelType::Beeswax
				: ELDCandleFuelType::CookingOil;
		}
		if (GetTotalFuelCount() > 0)
		{
			CurrentBlockRemainingSeconds
				+= BurnSecondsPerUnit(CurrentFuelType);
		}
		else
		{
			CurrentFuelType = ELDCandleFuelType::None;
			CurrentBlockRemainingSeconds = 0.f;
		}
	}
	if (bWaxConsumed || bOilConsumed)
	{
		// 一份烧完是离散变化广播让 UI 刷新，但不标脏（同
		// 晾晒架一件晾成口径，靠下一次存档捕获当刻值；全部
		// 烧完熄灭时 Extinguish 会标脏）
		if (bWaxConsumed)
		{
			OnCandleFuelChanged.Broadcast(this, FuelBlocks);
		}
		if (bOilConsumed)
		{
			OnCandleOilChanged.Broadcast(this, OilPortions);
		}
		RefreshVisual(); // 燃料柱高度/染色随余量与当前种下降/切换
	}
	if (GetTotalFuelCount() <= 0)
	{
		Extinguish(ELDCandleExtinguishReason::FuelExhausted);
	}
}

void ALDCandleStand::LightUp()
{
	bLit = true;
	RefreshTimer();
	NotifyStateChanged(); // 刷火焰/光源 + 标脏 + 状态广播
	OnCandleLitChanged.Broadcast(this, true,
		ELDCandleExtinguishReason::None);
}

void ALDCandleStand::Extinguish(ELDCandleExtinguishReason Reason)
{
	if (!bLit)
	{
		return;
	}
	bLit = false;
	RefreshTimer();
	NotifyStateChanged(); // 藏火焰/光源 + 标脏 + 状态广播
	OnCandleLitChanged.Broadcast(this, false, Reason);
}

void ALDCandleStand::RefreshTimer()
{
	UWorld* World = GetWorld();
	if (!World)
	{
		return; // 蓝图预览/CDO 上无 World，静默跳过不崩
	}
	FTimerManager& Timers = World->GetTimerManager();
	if (!bLit)
	{
		Timers.ClearTimer(BurnTimer);
	}
	else if (!Timers.IsTimerActive(BurnTimer))
	{
		const float Interval = FMath::Max(BurnCheckIntervalSeconds, 1.f);
		// 首拍随机错峰：多座烛台不与蜂箱/晾晒架同帧齐跳，
		// 把低频小开销摊匀（手机帧时间口径）
		Timers.SetTimer(BurnTimer, this, &ALDCandleStand::BurnCheck,
			Interval, /*bLoop=*/true,
			/*FirstDelay=*/FMath::FRandRange(0.1f, Interval));
	}
}

void ALDCandleStand::NotifyStateChanged()
{
	RefreshVisual();
	// 离散状态变化标脏合并自动存：点燃/熄灭/加料/取料不动
	// 背包的部分（加料扣包另有标脏），不标脏会漏存（进程被
	// 杀则回滚）。燃烧进度连续变化不走这里。标脏只是排一
	// 次延迟合并写，不卡帧（同蜂箱口径）。
	// 存档已接入（v40，见头文件存档结构注释）。
	ULDSaveSubsystem::MarkDirty(this);
	OnCandleStateChanged.Broadcast(this);
}

void ALDCandleStand::EnsurePlaceholderVisuals()
{
	// 引擎内置基础形（Cube/Cylinder/Cone 100cm 口径，与
	// 晾晒架/蜂箱占位同口径）：正式网格未导入/未指定时仍
	// 有实体+末世染色，不隐形不白膜。加载失败静默（烛台
	// 数值照常运转）。
	UStaticMesh* Cube = LoadObject<UStaticMesh>(
		nullptr, TEXT("/Engine/BasicShapes/Cube.Cube"));
	UStaticMesh* Cylinder = LoadObject<UStaticMesh>(
		nullptr, TEXT("/Engine/BasicShapes/Cylinder.Cylinder"));
	UStaticMesh* Cone = LoadObject<UStaticMesh>(
		nullptr, TEXT("/Engine/BasicShapes/Cone.Cone"));
	if (!Cube)
	{
		return;
	}
	// 底盘：蓝图已指定正式网格不动；否则占位 Cube+木色
	// 染色（BeginPlay 先于建造组件占位盒检查，HasMesh
	// 为真不会被通用占位盒覆盖，同晾晒架口径）
	if (Mesh && !Mesh->GetStaticMesh())
	{
		Mesh->SetStaticMesh(Cube);
		ApplyPlaceholderTint(BaseTintMaterial, Mesh, BaseColor());
	}
	// 拼装件与布局表同序（BaseBoard/WaxColumn/Wick 已落
	// 单独组件跳过）：按件名染色，蓝图已给组件指定网格时
	// 不覆盖
	int32 AssemblyIndex = 0;
	for (const FLDPreviewPartLayout& Layout : GetPlaceholderPartLayouts())
	{
		if (Layout.PartName == FName(TEXT("BaseBoard"))
			|| Layout.PartName == FName(TEXT("WaxColumn"))
			|| Layout.PartName == FName(TEXT("Wick")))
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
	// 蜡柱圆柱占位（正式网格指定时不覆盖、也不缩放当油量表）
	if (WaxMesh && !WaxMesh->GetStaticMesh() && Cylinder)
	{
		WaxMesh->SetStaticMesh(Cylinder);
		bPlaceholderWax = true;
		ApplyPlaceholderTint(WaxTintMaterial, WaxMesh, WaxColor());
	}
	if (WickMesh && !WickMesh->GetStaticMesh())
	{
		WickMesh->SetStaticMesh(Cube);
		ApplyPlaceholderTint(WickTintMaterial, WickMesh, WickColor());
	}
	// 火焰双锥体 emissive 占位（母材质无 emissive 参数时
	// 只剩亮色染色，正式火焰材质到位后蓝图指定网格/材质）
	if (Cone)
	{
		if (FlameOuterMesh && !FlameOuterMesh->GetStaticMesh())
		{
			FlameOuterMesh->SetStaticMesh(Cone);
			ApplyPlaceholderTint(FlameOuterTintMaterial,
				FlameOuterMesh, FlameOuterColor(), /*bEmissive=*/true);
		}
		if (FlameInnerMesh && !FlameInnerMesh->GetStaticMesh())
		{
			FlameInnerMesh->SetStaticMesh(Cone);
			ApplyPlaceholderTint(FlameInnerTintMaterial,
				FlameInnerMesh, FlameInnerColor(), /*bEmissive=*/true);
		}
	}
}

void ALDCandleStand::RefreshVisual()
{
	// 燃料柱显隐与高度（油量表）：高度按总份数占满仓比例
	// 缩放（当前份按其余量比例计，蜡/油每份秒数不同也不
	// 歪：满仓恒满高），有燃料时保底一小截可见；烛芯/
	// 火焰/光源跟随柱顶升降。正式网格不缩放，火焰位置
	// 保持构造名义值（满仓顶 96cm）。
	const bool bHasFuel = GetTotalFuelCount() > 0;
	float WaxTopZ = WaxBaseZ + WaxFullHeight; // 满仓顶 96cm
	if (bPlaceholderWax && WaxMesh)
	{
		float Frac = 0.f;
		if (bHasFuel)
		{
			const float CurrentFrac = FMath::Clamp(
				CurrentBlockRemainingSeconds
					/ BurnSecondsPerUnit(CurrentFuelType), 0.f, 1.f);
			Frac = FMath::Clamp(
				(static_cast<float>(GetTotalFuelCount() - 1)
					+ CurrentFrac)
					/ static_cast<float>(
						FMath::Max(FuelCapacityBlocks, 1)),
				0.f, 1.f);
			Frac = FMath::Max(Frac, 0.12f); // 有燃料保底可见一截
		}
		const float Height = WaxFullHeight * Frac;
		WaxMesh->SetRelativeScale3D(FVector(WaxFullScaleXY,
			WaxFullScaleXY, Height / 100.f));
		WaxMesh->SetRelativeLocation(
			FVector(0.f, 0.f, WaxBaseZ + Height * 0.5f));
		WaxTopZ = WaxBaseZ + Height;
		if (WickMesh)
		{
			WickMesh->SetRelativeLocation(FVector(0.f, 0.f, WaxTopZ + 2.f));
		}
		if (FlameOuterMesh)
		{
			FlameOuterMesh->SetRelativeLocation(
				FVector(0.f, 0.f, WaxTopZ + 13.f));
		}
		if (FlameInnerMesh)
		{
			FlameInnerMesh->SetRelativeLocation(
				FVector(0.f, 0.f, WaxTopZ + 8.f));
		}
		if (CandleLight)
		{
			CandleLight->SetRelativeLocation(
				FVector(0.f, 0.f, WaxTopZ + 15.f));
		}
	}
	if (WaxMesh)
	{
		WaxMesh->SetVisibility(bHasFuel);
	}
	if (WickMesh)
	{
		WickMesh->SetVisibility(bHasFuel);
	}
	// 燃料柱染色随当前种翻转：烧蜡暖米、烧油琥珀（只在
	// 翻转时写材质参数；正式网格无占位 MID 跳过）
	const int32 FuelTintState = !bHasFuel ? 0
		: (CurrentFuelType == ELDCandleFuelType::CookingOil ? 2 : 1);
	if (FuelTintState != LastFuelTintState)
	{
		LastFuelTintState = FuelTintState;
		if (WaxTintMaterial && WaxMesh && FuelTintState != 0)
		{
			ApplyPlaceholderTint(WaxTintMaterial, WaxMesh,
				FuelTintState == 2 ? OilColor() : WaxColor());
		}
	}

	// 光源/火焰距离裁剪：玩家远于裁剪距离隐藏（燃烧照常，
	// 见头文件类注释）；找不到玩家 Pawn 时按近距显示不锁死
	bool bNearPlayer = true;
	if (APawn* Pawn = UGameplayStatics::GetPlayerPawn(this, 0))
	{
		bNearPlayer = FVector::Dist2D(Pawn->GetActorLocation(),
			GetActorLocation()) <= VisualCullDistance;
	}
	const bool bShowFlame = bLit && bNearPlayer;
	if (FlameOuterMesh)
	{
		FlameOuterMesh->SetVisibility(bShowFlame);
	}
	if (FlameInnerMesh)
	{
		FlameInnerMesh->SetVisibility(bShowFlame);
	}
	if (CandleLight)
	{
		CandleLight->SetVisibility(bShowFlame);
		// 配置同步（蓝图改强度/半径即生效；烧油时取油焰
		// 参数 380/500cm、烧蜡 320/450cm）；阴影恒关不在此
		// 打开（全档无阴影，见头文件类注释）
		const bool bOil = CurrentFuelType == ELDCandleFuelType::CookingOil;
		CandleLight->SetIntensity(FMath::Max(
			bOil ? OilLightIntensity : LightIntensity, 0.f));
		CandleLight->SetAttenuationRadius(FMath::Max(
			bOil ? OilLightRadius : LightRadius, 0.f));
	}

	// 破损染色：占位木件转焦暗提示修理，修理恢复后还原；
	// 只在破损状态翻转时写材质参数（燃烧拍不重复写）。
	// 正式网格无占位 MID，跳过不染色。
	const int32 BrokenState = IsBroken() ? 1 : 0;
	if (BrokenState != LastBrokenVisualState)
	{
		LastBrokenVisualState = BrokenState;
		const bool bBroken = BrokenState != 0;
		if (BaseTintMaterial && Mesh)
		{
			ApplyPlaceholderTint(BaseTintMaterial, Mesh,
				bBroken ? BrokenWoodColor() : BaseColor());
		}
		int32 AssemblyIndex = 0;
		for (const FLDPreviewPartLayout& Layout : GetPlaceholderPartLayouts())
		{
			if (Layout.PartName == FName(TEXT("BaseBoard"))
				|| Layout.PartName == FName(TEXT("WaxColumn"))
				|| Layout.PartName == FName(TEXT("Wick")))
			{
				continue;
			}
			if (!AssemblyParts.IsValidIndex(AssemblyIndex))
			{
				break;
			}
			if (AssemblyTintMaterials.IsValidIndex(AssemblyIndex)
				&& AssemblyTintMaterials[AssemblyIndex])
			{
				ApplyPlaceholderTint(
					AssemblyTintMaterials[AssemblyIndex],
					AssemblyParts[AssemblyIndex],
					bBroken ? BrokenWoodColor()
						: ColorForPart(Layout.PartName));
			}
			++AssemblyIndex;
		}
	}
}

void ALDCandleStand::ApplyPlaceholderTint(UMaterialInstanceDynamic*& Mid,
	UStaticMeshComponent* MeshComp, const FLinearColor& Color,
	bool bEmissive)
{
	if (!MeshComp)
	{
		return;
	}
	if (!Mid)
	{
		// 基础形自带 BasicShapeMaterial（Color 参数）；MID
		// 只建一次缓存复用，后续只改参数，不每拍新建材质
		//（手机内存）
		Mid = MeshComp->CreateDynamicMaterialInstance(0);
	}
	if (Mid)
	{
		// 同名参数全写：BasicShapeMaterial 认 Color，带
		// BaseColor/Tint 参数的母材质也生效，无同名参数
		// 则无-op（与晾晒架占位色同口径）。火焰另写
		// EmissiveColor/EmissiveIntensity，正式火焰母材质
		// 有 emissive 参数即发光，没有只剩亮色染色。
		Mid->SetVectorParameterValue(TEXT("Color"), Color);
		Mid->SetVectorParameterValue(TEXT("BaseColor"), Color);
		Mid->SetVectorParameterValue(TEXT("Tint"), Color);
		if (bEmissive)
		{
			Mid->SetVectorParameterValue(TEXT("EmissiveColor"), Color);
			Mid->SetScalarParameterValue(TEXT("EmissiveIntensity"), 2.f);
		}
	}
}

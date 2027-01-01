#include "World/LDSmokehouse.h"
#include "Components/BoxComponent.h"
#include "Components/PointLightComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/StaticMesh.h"
#include "Engine/World.h"
#include "GameFramework/Pawn.h"
#include "Kismet/GameplayStatics.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "Systems/LDAcidRainComponent.h"
#include "Systems/LDSaveSubsystem.h"
#include "TimerManager.h"
#include "World/LDWeatherSystem.h"

DEFINE_LOG_CATEGORY_STATIC(LogLDSmokehouse, Log, All);

namespace
{
// 占位拼装色（灰黄低饱和末世色，绝不白膜；FColor 为 sRGB，
// 构造 FLinearColor 时转线性，与晾晒架/鞣皮架占位色同
// 口径）。正式底座网格不染色，拼装件是常驻件恒染色。
FLinearColor BasePlaceholderColor() { return FLinearColor(FColor(102, 96, 86)); }   // 石台板灰
FLinearColor PostColor() { return FLinearColor(FColor(104, 80, 56)); }              // 熏黑木立柱
FLinearColor CrossbarColor() { return FLinearColor(FColor(116, 90, 62)); }          // 横杆
FLinearColor RoofColor() { return FLinearColor(FColor(128, 92, 66)); }              // 锈褐斜屋顶
FLinearColor ChimneyColor() { return FLinearColor(FColor(92, 84, 78)); }            // 烟囱石灰
FLinearColor FireboxColor() { return FLinearColor(FColor(78, 72, 66)); }            // 火膛熏黑石
FLinearColor SidePanelColor() { return FLinearColor(FColor(112, 88, 60)); }         // 侧挡板
FLinearColor RawMeatChunkColor() { return FLinearColor(FColor(150, 84, 68)); }      // 生肉块暗红
FLinearColor RawFishChunkColor() { return FLinearColor(FColor(110, 128, 132)); }    // 生鱼灰蓝
FLinearColor SmokingChunkColor() { return FLinearColor(FColor(122, 76, 56)); }      // 熏制中深褐
FLinearColor SmokedChunkColor() { return FLinearColor(FColor(104, 58, 44)); }       // 熏成深红褐
FLinearColor WetChunkColor() { return FLinearColor(FColor(96, 94, 86)); }           // 雨天湿灰
FLinearColor BrokenChunkColor() { return FLinearColor(FColor(118, 104, 88)); }      // 破损停工灰褐
FLinearColor EmberColor() { return FLinearColor(FColor(196, 102, 48)); }            // 余烬橙红
FLinearColor FuelPileColor() { return FLinearColor(FColor(120, 94, 62)); }          // 柴堆
FLinearColor BasketColor() { return FLinearColor(FColor(140, 114, 74)); }           // 成品筐

// 布局表件名 -> 占位色（本体染色用；ghost 统一套绿/红
// 材质不读此表）。未知件名回退石台板色不崩。
FLinearColor ColorForPart(const FName& PartName)
{
	if (PartName == FName(TEXT("PostFL")) || PartName == FName(TEXT("PostFR"))
		|| PartName == FName(TEXT("PostBL")) || PartName == FName(TEXT("PostBR")))
	{
		return PostColor();
	}
	if (PartName == FName(TEXT("Crossbar")))
	{
		return CrossbarColor();
	}
	if (PartName == FName(TEXT("Roof")))
	{
		return RoofColor();
	}
	if (PartName == FName(TEXT("Chimney")))
	{
		return ChimneyColor();
	}
	if (PartName == FName(TEXT("Firebox")))
	{
		return FireboxColor();
	}
	if (PartName == FName(TEXT("SidePanelLeft"))
		|| PartName == FName(TEXT("SidePanelRight")))
	{
		return SidePanelColor();
	}
	return BasePlaceholderColor();
}
} // namespace

TArray<FLDItemAmount> ALDSmokehouse::BuildCosts()
{
	// 石头砌火膛、木板做架体、废铁做烟囱火门（石木混合
	// 重件，造价高于鞣皮架 8/6、晾晒架 4/4）。Id 实查
	// 物品表：Stone 石头、Plank 木板、Scrap 废铁均存在。
	return { FLDItemAmount(TEXT("Stone"), 6),
		FLDItemAmount(TEXT("Plank"), 6),
		FLDItemAmount(TEXT("Scrap"), 2) };
}

const TArray<FLDPreviewPartLayout>& ALDSmokehouse::GetPlaceholderPartLayouts()
{
	// 静态表只建一次：本体构造与建造 ghost 共用。正面朝
	// +X（敞口挂肉、火膛在 +X 面）：石台板底座、四立柱、
	// 顶部横杆（挂肉）、斜屋顶、烟囱、底部石火膛、两端
	// 侧挡板。Cube 100cm 边长缩放口径。BaseBoard 为底座，
	// 本体走继承的 Mesh 组件（见构造），ghost 按整表拼
	// 池内件形状一致。挂肉/余烬/柴堆/成品筐不在表内
	// （空架无此四者，预览与实放一致）。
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
		// 底座石台板约 110x210x12cm，板心高 6cm
		Add(TEXT("BaseBoard"), FVector(0.f, 0.f, 6.f),
			FVector(1.1f, 2.1f, 0.12f));
		// 四立柱约 12x12x180cm（X=+-45 前后、Y=+-95 两端），
		// 柱心高 90cm，撑起横杆与屋顶
		Add(TEXT("PostFL"), FVector(45.f, -95.f, 90.f),
			FVector(0.12f, 0.12f, 1.8f));
		Add(TEXT("PostFR"), FVector(45.f, 95.f, 90.f),
			FVector(0.12f, 0.12f, 1.8f));
		Add(TEXT("PostBL"), FVector(-45.f, -95.f, 90.f),
			FVector(0.12f, 0.12f, 1.8f));
		Add(TEXT("PostBR"), FVector(-45.f, 95.f, 90.f),
			FVector(0.12f, 0.12f, 1.8f));
		// 横杆约 10x200x10cm，杆心高 168cm（挂肉垂在其下，
		// 正面敞口默认档可见）
		Add(TEXT("Crossbar"), FVector(20.f, 0.f, 168.f),
			FVector(0.1f, 2.0f, 0.1f));
		// 斜屋顶约 140x230x8cm，顶心高 198cm，前低后高
		// （Pitch 14 度向正面排水排烟）
		Add(TEXT("Roof"), FVector(0.f, 0.f, 198.f),
			FVector(1.4f, 2.3f, 0.08f), FRotator(14.f, 0.f, 0.f));
		// 烟囱约 30x30x70cm，架后顶部（X=-30），囱心高 215cm
		Add(TEXT("Chimney"), FVector(-30.f, 0.f, 215.f),
			FVector(0.3f, 0.3f, 0.7f));
		// 石火膛约 80x160x55cm，架底（烟自下而上熏挂肉），
		// 膛心高 40cm，正面余烬口见 EmberMesh
		Add(TEXT("Firebox"), FVector(0.f, 0.f, 40.f),
			FVector(0.8f, 1.6f, 0.55f));
		// 两端侧挡板约 90x6x110cm（Y=+-95），板心高 115cm，
		// 挡风聚烟、正面不挡视线
		Add(TEXT("SidePanelLeft"), FVector(0.f, -95.f, 115.f),
			FVector(0.9f, 0.06f, 1.1f));
		Add(TEXT("SidePanelRight"), FVector(0.f, 95.f, 115.f),
			FVector(0.9f, 0.06f, 1.1f));
		return Table;
	}();
	return Layouts;
}

ALDSmokehouse::ALDSmokehouse()
{
	PrimaryActorTick.bCanEverTick = false; // 手机架构：低频定时器，不开 Tick

	// 旧单资源放置路径（ALDBuildPiece::TryPlace）的造价兜底；
	// 正式造价建议 BuildCosts()（石头+木板+废铁），主线登记建造表
	CostResource = TEXT("Stone");
	CostAmount = 6;
	MaxHealth = SuggestedMaxHealth;
	Health = MaxHealth;

	Slots.SetNum(FMath::Max(MaxSlots, 1));

	// 底座走继承的 Mesh 组件（建造 ghost 预览/占位盒口径与之
	// 对齐）；本类无碰撞，交互与防穿靠 HitBox（同晾晒架口径：
	// 正式网格简单碰撞不可靠，不靠它挡射线）
	if (Mesh)
	{
		Mesh->SetCollisionEnabled(ECollisionEnabled::NoCollision);
		Mesh->SetCastShadow(false); // 默认均衡档阴影预算留给建筑/角色
	}

	// 拼装件走共享布局表（与建造 ghost 实形同表，见
	// GetPlaceholderPartLayouts）：BaseBoard 落到继承的
	// Mesh（位置/缩放按布局表），其余进 AssemblyParts。
	// 蓝图指定正式底座网格时 BeginPlay 不覆盖 Mesh。
	for (const FLDPreviewPartLayout& Layout : GetPlaceholderPartLayouts())
	{
		if (Layout.PartName == FName(TEXT("BaseBoard")))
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

	auto MakeDynamicMesh = [this](const TCHAR* Name) -> UStaticMeshComponent*
	{
		UStaticMeshComponent* Comp =
			CreateDefaultSubobject<UStaticMeshComponent>(Name);
		Comp->SetupAttachment(RootComponent);
		Comp->SetCollisionEnabled(ECollisionEnabled::NoCollision);
		Comp->SetCastShadow(false);
		Comp->SetMobility(EComponentMobility::Movable); // 显隐需 Movable
		Comp->SetVisibility(false);
		return Comp;
	};
	// 挂肉组件固定建 6 块（与 MaxSlots 默认一致；蓝图改大
	// MaxSlots 时多出挂位无挂肉视觉，数值照常，见头文件）
	for (int32 Index = 0; Index < 6; ++Index)
	{
		MeatMeshes.Add(MakeDynamicMesh(
			*FString::Printf(TEXT("MeatMesh%d"), Index)));
	}
	MeatTintMaterials.SetNum(MeatMeshes.Num());

	// 余烬块：火膛正面（X+）橙红扁块，熏制中才显；不在
	// ghost 布局表内（空架未点火，与实放一致）
	EmberMesh = MakeDynamicMesh(TEXT("EmberMesh"));
	EmberMesh->SetRelativeLocation(FVector(42.f, 0.f, 36.f));
	EmberMesh->SetRelativeScale3D(FVector(0.06f, 0.9f, 0.3f));
	// 柴堆：架侧地面（Y+ 端外），架内有木材时显示
	FuelPileMesh = MakeDynamicMesh(TEXT("FuelPileMesh"));
	FuelPileMesh->SetRelativeLocation(FVector(30.f, 118.f, 14.f));
	FuelPileMesh->SetRelativeScale3D(FVector(0.5f, 0.36f, 0.28f));
	// 成品筐：架底正面（X+ 向玩家侧），成品仓非空时显示
	BasketMesh = MakeDynamicMesh(TEXT("BasketMesh"));
	BasketMesh->SetRelativeLocation(FVector(62.f, 0.f, 20.f));
	BasketMesh->SetRelativeScale3D(FVector(0.44f, 0.7f, 0.26f));

	// 火膛余烬小光源：无阴影（全档不开，移动端前向渲染
	// 阴影光源预算留给建筑/角色，同烛台口径），熏制中+
	// 玩家近距才显（RefreshVisual 判，状态仍熏制）
	EmberLight = CreateDefaultSubobject<UPointLightComponent>(TEXT("EmberLight"));
	EmberLight->SetupAttachment(RootComponent);
	EmberLight->SetRelativeLocation(FVector(55.f, 0.f, 55.f));
	EmberLight->SetIntensity(LightIntensity);
	EmberLight->SetAttenuationRadius(LightRadius);
	EmberLight->SetLightColor(FLinearColor(FColor(255, 166, 88)));
	EmberLight->SetCastShadows(false);
	EmberLight->SetVisibility(false);

	HitBox = CreateDefaultSubobject<UBoxComponent>(TEXT("HitBox"));
	HitBox->SetupAttachment(RootComponent);
	// 架体约宽 210cm（Y）、高 250cm（含烟囱）、深 120cm：
	// 盒体罩住整架供射线命中与防穿架，不挡感染者/战斗
	// 射线（熏肉架不是掩体，与晾晒架同口径，只多挡 Pawn
	// 防玩家站进架体）
	HitBox->InitBoxExtent(FVector(60.f, 105.f, 125.f));
	HitBox->SetRelativeLocation(FVector(0.f, 0.f, 125.f));
	HitBox->SetCollisionEnabled(ECollisionEnabled::QueryOnly);
	HitBox->SetCollisionObjectType(ECC_WorldStatic);
	HitBox->SetCollisionResponseToAllChannels(ECR_Ignore);
	HitBox->SetCollisionResponseToChannel(ECC_Visibility, ECR_Block);
	HitBox->SetCollisionResponseToChannel(ECC_Pawn, ECR_Block);
}

void ALDSmokehouse::BeginPlay()
{
	Super::BeginPlay();
	if (SmokehouseId.IsNone())
	{
		// 自建件/手工摆放没填 Id：按落点坐标派生（10cm 粒度，
		// 建造吸附 300cm 网格下同点叠放才会撞，见存档注释）
		const FVector Loc = GetActorLocation();
		SmokehouseId = FName(*FString::Printf(TEXT("Smokehouse_Built_%d_%d"),
			FMath::RoundToInt(Loc.X / 10.f), FMath::RoundToInt(Loc.Y / 10.f)));
	}
	// 新架空架起步（读档后以存档为准 ApplySave 覆盖；存档
	// 接入说明见存档结构注释，接入前读档清零为已知缺口）。
	// 挂位数组按当前 MaxSlots 定长（蓝图改过挂位数时对齐）
	Slots.Reset();
	Slots.SetNum(FMath::Max(MaxSlots, 1));
	FuelWoodCount = 0;
	CurrentWoodRemainingSeconds = 0.f;
	ReadySmokedMeatCount = 0;
	bWeatherSlowed = false;
	bSmoking = false;
	EnsurePlaceholderVisuals();
	RefreshStateCache(/*bBroadcast=*/false);
	RefreshVisual();
	RefreshTimer(); // 空架不启表，挂肉后 TryLoadItem 再启
}

void ALDSmokehouse::EndPlay(const EEndPlayReason::Type EndPlayReason)
{
	GetWorldTimerManager().ClearTimer(SmokingTimer);
	Super::EndPlay(EndPlayReason);
}

bool ALDSmokehouse::Interact(AActor* Interactor)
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
		return false; // 与晾晒架/鞣皮架 Interact 同口径：距离校验在被交互方
	}
	RefreshStateCache(/*bBroadcast=*/true); // 提示/分发前状态对齐当刻
	RefreshVisual(); // 玩家已在跟前，挂肉/余烬立即对齐当前状态
	if (OnSmokehouseInteractRequested.IsBound())
	{
		// 集成方按修理/取货/投柴/挂肉优先级分发（见委托
		// 注释）；无可做动作时由集成方 Toast 说明（无生食/
		// 无木材/满架等），本类不碰背包也无法判断玩家带了什么
		OnSmokehouseInteractRequested.Broadcast(this, Who);
		return true;
	}
	// 无监听不做免费兜底：挂肉/投柴/取货都要动背包（主角
	// Interact 分支绑委托后正常玩法走不到这里）
	return false;
}

FText ALDSmokehouse::GetStatusText() const
{
	// 优先级与集成方分发一致：破损修理 > 取货 > 缺柴投柴 >
	// 挂肉 > 熏制中
	if (IsBroken())
	{
		return FText::Format(
			FText::FromString(TEXT("熏肉架破损，修理后继续熏制（架上 {0}/{1} 份，熏肉 x{2}，木材 x{3}）")),
			FText::AsNumber(GetOccupiedSlots()),
			FText::AsNumber(FMath::Max(MaxSlots, 1)),
			FText::AsNumber(ReadySmokedMeatCount),
			FText::AsNumber(FuelWoodCount));
	}
	if (ReadySmokedMeatCount > 0)
	{
		return FText::Format(
			FText::FromString(TEXT("取熏肉 x{0}（熏制中 {1}/{2} 份，木材 x{3}）")),
			FText::AsNumber(ReadySmokedMeatCount),
			FText::AsNumber(GetOccupiedSlots()),
			FText::AsNumber(FMath::Max(MaxSlots, 1)),
			FText::AsNumber(FuelWoodCount));
	}
	if (HasUnfinishedSlots() && FuelWoodCount <= 0)
	{
		return FText::Format(
			FText::FromString(TEXT("缺木材暂停熏制，投柴继续（架上 {0}/{1} 份）")),
			FText::AsNumber(GetOccupiedSlots()),
			FText::AsNumber(FMath::Max(MaxSlots, 1)));
	}
	if (GetFreeSlots() > 0)
	{
		return FText::Format(
			FText::FromString(TEXT("挂生肉/生鱼熏制（空位 {0}/{1}，约 {2} 秒一份，木材 x{3}）")),
			FText::AsNumber(GetFreeSlots()),
			FText::AsNumber(FMath::Max(MaxSlots, 1)),
			FText::AsNumber(FMath::RoundToInt(
				FMath::Max(SmokeSecondsPerItem, 1.f))),
			FText::AsNumber(FuelWoodCount));
	}
	if (bWeatherSlowed)
	{
		return FText::Format(
			FText::FromString(TEXT("下雨熏制变慢（{0} 份挂满，木材 x{1}）")),
			FText::AsNumber(GetOccupiedSlots()),
			FText::AsNumber(FuelWoodCount));
	}
	return FText::Format(
		FText::FromString(TEXT("熏制中（{0} 份挂满，木材 x{1}，熏成后取熏肉）")),
		FText::AsNumber(GetOccupiedSlots()),
		FText::AsNumber(FuelWoodCount));
}

bool ALDSmokehouse::TryLoadItem(FName InputItemId, AActor* Interactor)
{
	if (!IsValidInput(InputItemId))
	{
		return false; // 只认生肉/生鱼：不改状态，集成方退回已扣原料
	}
	for (FLDSmokehouseSlotState& Slot : Slots)
	{
		if (!Slot.IsOccupied())
		{
			Slot.InputItemId = InputItemId;
			Slot.ProgressSeconds = 0.f;
			RefreshStateCache(/*bBroadcast=*/true);
			RefreshTimer();
			RefreshVisual();
			// 挂肉动了背包与挂位，标脏合并自动存（熏制推进
			// 不标脏，口径见存档结构注释）
			ULDSaveSubsystem::MarkDirty(this);
			OnMeatLoaded.Broadcast(this, Interactor, InputItemId,
				GetOccupiedSlots());
			OnSmokehouseStateChanged.Broadcast(this);
			return true;
		}
	}
	return false; // 满架拒挂：不改状态，集成方退回已扣原料
}

int32 ALDSmokehouse::AddFuelWood(int32 Count, AActor* Interactor)
{
	const int32 Added = FMath::Min(FMath::Max(Count, 0),
		GetFreeFuelCapacity());
	if (Added <= 0)
	{
		return 0; // 熏料仓满/Count<=0：不改状态，集成方不扣包
	}
	if (FuelWoodCount <= 0)
	{
		// 空仓投柴：当前根为新投的第一根，余量满格起算
		CurrentWoodRemainingSeconds = FMath::Max(BurnSecondsPerWood, 1.f);
	}
	FuelWoodCount += Added;
	RefreshStateCache(/*bBroadcast=*/true); // 缺柴暂停的架补柴即复燃
	RefreshTimer();
	RefreshVisual();
	ULDSaveSubsystem::MarkDirty(this);
	OnFuelAdded.Broadcast(this, Interactor, Added, FuelWoodCount);
	OnSmokehouseStateChanged.Broadcast(this);
	return Added;
}

int32 ALDSmokehouse::RemoveFuelWood(int32 MaxWood)
{
	const int32 Removed = FMath::Min(FMath::Max(MaxWood, 0),
		GetRemovableFuelWood());
	if (Removed <= 0)
	{
		return 0; // 无整根可取（空仓/只剩部分烧过的当前根）
	}
	FuelWoodCount -= Removed;
	if (FuelWoodCount <= 0)
	{
		CurrentWoodRemainingSeconds = 0.f;
	}
	RefreshStateCache(/*bBroadcast=*/true); // 取空熏料熏制随之停
	RefreshVisual();
	ULDSaveSubsystem::MarkDirty(this);
	OnSmokehouseStateChanged.Broadcast(this);
	return Removed;
}

int32 ALDSmokehouse::TakeSmokedMeat(int32 Count, AActor* Interactor)
{
	const int32 Taken = FMath::Min(FMath::Max(ReadySmokedMeatCount, 0),
		FMath::Max(Count, 0));
	if (Taken <= 0)
	{
		return 0; // 成品仓空/满包（容量 0）：不扣成品，剩余留架
	}
	ReadySmokedMeatCount -= Taken;
	CollectFinishedToReady(); // 腾出仓位后暂留挂位的熏成份入仓
	RefreshStateCache(/*bBroadcast=*/true);
	RefreshTimer();
	RefreshVisual();
	ULDSaveSubsystem::MarkDirty(this);
	OnSmokedMeatTaken.Broadcast(this, Interactor, Taken);
	OnSmokehouseStateChanged.Broadcast(this);
	return Taken;
}

int32 ALDSmokehouse::AddReadySmokedMeat(int32 Units)
{
	if (Units <= 0)
	{
		return 0;
	}
	const int32 Before = ReadySmokedMeatCount;
	ReadySmokedMeatCount = FMath::Clamp(ReadySmokedMeatCount + Units, 0,
		FMath::Max(ReadyCapacity, 1));
	RefreshVisual();
	if (ReadySmokedMeatCount != Before)
	{
		OnSmokehouseStateChanged.Broadcast(this);
	}
	return ReadySmokedMeatCount - Before;
}

float ALDSmokehouse::RepairSmokehouse(float Amount)
{
	if (Amount <= 0.f || Health >= MaxHealth)
	{
		return 0.f;
	}
	const float Before = Health;
	Health = FMath::Clamp(Health + Amount, 0.f, FMath::Max(MaxHealth, 1.f));
	RefreshStateCache(/*bBroadcast=*/true); // 修回破损线以上立即恢复判定
	RefreshTimer();
	RefreshVisual();
	ULDSaveSubsystem::MarkDirty(this);
	OnSmokehouseStateChanged.Broadcast(this);
	return Health - Before;
}

void ALDSmokehouse::SimulateSeconds(float Seconds, bool bIgnorePauses)
{
	const float Step = FMath::Max(CheckIntervalSeconds, 1.f);
	float Remaining = FMath::Max(Seconds, 0.f);
	int32 Guard = 0;
	while (Remaining > 0.f && Guard++ < 100000)
	{
		const float Dt = FMath::Min(Step, Remaining);
		StepSmoking(Dt, bIgnorePauses);
		Remaining -= Dt;
		if (!HasUnfinishedSlots())
		{
			break; // 无未熏成挂肉，后续步进无事可做
		}
		if (!bIgnorePauses && (IsBroken() || FuelWoodCount <= 0))
		{
			break; // 破损/缺柴暂停，后续步进不涨进度不烧柴
		}
	}
	RefreshStateCache(/*bBroadcast=*/true);
	RefreshTimer();
	RefreshVisual();
}

bool ALDSmokehouse::RefreshPauseState()
{
	const bool bNowSmoking = RefreshStateCache(/*bBroadcast=*/true);
	RefreshTimer(); // 修理/补柴后架上有肉时保证跑表恢复推进
	RefreshVisual();
	return bNowSmoking;
}

int32 ALDSmokehouse::GetOccupiedSlots() const
{
	int32 Count = 0;
	for (const FLDSmokehouseSlotState& Slot : Slots)
	{
		if (Slot.IsOccupied())
		{
			++Count;
		}
	}
	return Count;
}

int32 ALDSmokehouse::GetFreeSlots() const
{
	return FMath::Max(FMath::Max(MaxSlots, 1) - GetOccupiedSlots(), 0);
}

float ALDSmokehouse::GetSlotRemainingSeconds(int32 SlotIndex) const
{
	if (!Slots.IsValidIndex(SlotIndex) || !Slots[SlotIndex].IsOccupied())
	{
		return -1.f;
	}
	return FMath::Max(FMath::Max(SmokeSecondsPerItem, 1.f)
		- Slots[SlotIndex].ProgressSeconds, 0.f);
}

float ALDSmokehouse::GetSlotProgress01(int32 SlotIndex) const
{
	if (!Slots.IsValidIndex(SlotIndex) || !Slots[SlotIndex].IsOccupied())
	{
		return 0.f;
	}
	return FMath::Clamp(Slots[SlotIndex].ProgressSeconds
		/ FMath::Max(SmokeSecondsPerItem, 1.f), 0.f, 1.f);
}

int32 ALDSmokehouse::GetFreeFuelCapacity() const
{
	return FMath::Max(FMath::Max(FuelCapacityWood, 1) - FuelWoodCount, 0);
}

int32 ALDSmokehouse::GetRemovableFuelWood() const
{
	// 当前根部分烧过（余量 < 每根秒数）时不可取，其余整根
	// 可取；当前根未动过（余量满格）整仓可取（同烛台口径）
	if (FuelWoodCount <= 0)
	{
		return 0;
	}
	const bool bCurrentPartial = CurrentWoodRemainingSeconds
		< FMath::Max(BurnSecondsPerWood, 1.f) - KINDA_SMALL_NUMBER;
	return bCurrentPartial ? FuelWoodCount - 1 : FuelWoodCount;
}

float ALDSmokehouse::GetTotalFuelSecondsRemaining() const
{
	if (FuelWoodCount <= 0)
	{
		return 0.f;
	}
	return FMath::Max(CurrentWoodRemainingSeconds, 0.f)
		+ static_cast<float>(FuelWoodCount - 1)
			* FMath::Max(BurnSecondsPerWood, 1.f);
}

bool ALDSmokehouse::IsBroken() const
{
	// 破损线同鞣皮架/烛台口径：耐久 <= 上限 30% 停工。
	// MaxHealth 异常（<=0）时按未破损处理不锁死设施
	return MaxHealth > 0.f
		&& Health <= MaxHealth * FMath::Clamp(BrokenHealthFraction, 0.f, 1.f);
}

float ALDSmokehouse::GetSmokeAttractionBonusAt(const FVector& Location) const
{
	if (!bSmoking)
	{
		return 0.f; // 未熏制无烟无火光，不引怪
	}
	const float Distance = FVector::Dist2D(Location, GetActorLocation());
	const float Full = FMath::Max(AttractionFullRadius, 0.f);
	const float Outer = FMath::Max(AttractionOuterRadius, Full + 1.f);
	if (Distance <= Full)
	{
		return FMath::Max(AttractionBonus, 0.f);
	}
	if (Distance >= Outer)
	{
		return 0.f;
	}
	const float Alpha = 1.f - (Distance - Full) / (Outer - Full);
	return FMath::Max(AttractionBonus, 0.f) * Alpha;
}

FString ALDSmokehouse::GetDemolishBlockReason() const
{
	if (CanDemolish())
	{
		return FString();
	}
	return FString::Printf(
		TEXT("熏肉架上还有挂肉 %d 份、待取熏肉 x%d，先取空再拆除"),
		GetOccupiedSlots(), ReadySmokedMeatCount);
}

FLDSmokehouseSave ALDSmokehouse::ExportSave() const
{
	FLDSmokehouseSave Data;
	Data.SmokehouseId = SmokehouseId;
	Data.Location = GetActorLocation();
	Data.Rotation = GetActorRotation();
	Data.Health = Health;
	Data.Slots.Reserve(Slots.Num());
	for (const FLDSmokehouseSlotState& Slot : Slots)
	{
		FLDSmokehouseSlotSave SlotData;
		SlotData.InputItemId = Slot.InputItemId;
		SlotData.ProgressSeconds = Slot.ProgressSeconds;
		Data.Slots.Add(SlotData);
	}
	Data.FuelWoodCount = FuelWoodCount;
	Data.CurrentWoodRemainingSeconds = CurrentWoodRemainingSeconds;
	Data.ReadySmokedMeatCount = ReadySmokedMeatCount;
	return Data;
}

void ALDSmokehouse::ApplySave(const FLDSmokehouseSave& Data)
{
	// SmokehouseId 以本架配置/派生为准不被存档覆盖；
	// Location/Rotation 不传送（落点以建造重生/关卡为准，
	// 同晾晒架口径）；Health >=0 才钳制恢复（-1 未记录不覆盖）
	if (Data.Health >= 0.f)
	{
		Health = FMath::Clamp(Data.Health, 0.f, FMath::Max(MaxHealth, 1.f));
	}
	Slots.Reset();
	Slots.SetNum(FMath::Max(MaxSlots, 1));
	for (int32 Index = 0; Index < Slots.Num(); ++Index)
	{
		if (!Data.Slots.IsValidIndex(Index))
		{
			break; // 存档挂位少于当前挂位数：余位保持空
		}
		const FLDSmokehouseSlotSave& SlotData = Data.Slots[Index];
		if (!IsValidInput(SlotData.InputItemId))
		{
			continue; // 空位/脏 Id：按空位处理，不生成未知熏肉
		}
		Slots[Index].InputItemId = SlotData.InputItemId;
		Slots[Index].ProgressSeconds = FMath::Clamp(
			SlotData.ProgressSeconds, 0.f,
			FMath::Max(SmokeSecondsPerItem, 1.f));
	}
	FuelWoodCount = FMath::Clamp(Data.FuelWoodCount, 0,
		FMath::Max(FuelCapacityWood, 1));
	CurrentWoodRemainingSeconds = FuelWoodCount > 0
		? FMath::Clamp(Data.CurrentWoodRemainingSeconds, 0.f,
			FMath::Max(BurnSecondsPerWood, 1.f))
		: 0.f;
	ReadySmokedMeatCount = FMath::Clamp(Data.ReadySmokedMeatCount, 0,
		FMath::Max(ReadyCapacity, 1));
	// 直接落状态不广播事件：读档恢复不该被任务/UI 误报成
	// 新事件（同晾晒架 ImportState 口径），也不标脏
	RefreshStateCache(/*bBroadcast=*/false);
	RefreshTimer();
	RefreshVisual();
}

bool ALDSmokehouse::HasUnfinishedSlots() const
{
	const float Need = FMath::Max(SmokeSecondsPerItem, 1.f);
	for (const FLDSmokehouseSlotState& Slot : Slots)
	{
		if (Slot.IsOccupied() && Slot.ProgressSeconds < Need)
		{
			return true;
		}
	}
	return false;
}

int32 ALDSmokehouse::CollectFinishedToReady()
{
	const float Need = FMath::Max(SmokeSecondsPerItem, 1.f);
	int32 Collected = 0;
	for (FLDSmokehouseSlotState& Slot : Slots)
	{
		if (!Slot.IsOccupied() || Slot.ProgressSeconds < Need)
		{
			continue; // 空位/未熏成
		}
		if (ReadySmokedMeatCount >= FMath::Max(ReadyCapacity, 1))
		{
			continue; // 成品仓满：熏成份暂留挂位，不溢出不吞料
		}
		++ReadySmokedMeatCount;
		Slot.InputItemId = NAME_None;
		Slot.ProgressSeconds = 0.f;
		++Collected;
	}
	return Collected;
}

bool ALDSmokehouse::QueryWeatherSlowed()
{
	bool bSlowed = false;
	if (ALDWeatherSystem* WeatherSys = ResolveWeather())
	{
		bSlowed = WeatherSys->CurrentWeather == ELDWeather::Rain;
	}
	// 酸雨未必伴随普通雨（天气系统调度酸雨时普通雨可能已停），
	// 再查主角酸雨组件；找不到主角/组件按无酸雨处理
	if (!bSlowed)
	{
		if (APawn* Pawn = UGameplayStatics::GetPlayerPawn(this, 0))
		{
			if (const ULDAcidRainComponent* AcidRain =
				Pawn->FindComponentByClass<ULDAcidRainComponent>())
			{
				bSlowed = AcidRain->IsAcidRaining();
			}
		}
	}
	return bSlowed;
}

bool ALDSmokehouse::RefreshStateCache(bool bBroadcast)
{
	const bool bSlowed = QueryWeatherSlowed();
	if (bSlowed != bWeatherSlowed)
	{
		bWeatherSlowed = bSlowed;
		if (bBroadcast)
		{
			OnWeatherSlowedChanged.Broadcast(this, bWeatherSlowed);
		}
	}
	const bool bNowSmoking = HasUnfinishedSlots()
		&& FuelWoodCount > 0 && !IsBroken();
	if (bNowSmoking != bSmoking)
	{
		bSmoking = bNowSmoking;
		if (bBroadcast)
		{
			OnSmokingChanged.Broadcast(this, bSmoking);
		}
	}
	return bSmoking;
}

ALDWeatherSystem* ALDSmokehouse::ResolveWeather()
{
	if (ALDWeatherSystem* Cached = Weather.Get())
	{
		return Cached;
	}
	// 只在未缓存/已失效时全图找一次（关卡天气单例）；找到后
	// 弱引用缓存，之后每拍只读枚举不扫描。找不到返回
	// nullptr 按无雨处理（见头文件类注释，不锁死设施）
	ALDWeatherSystem* Found = Cast<ALDWeatherSystem>(
		UGameplayStatics::GetActorOfClass(this, ALDWeatherSystem::StaticClass()));
	Weather = Found;
	return Found;
}

void ALDSmokehouse::BurnFuel(float Seconds)
{
	// 调用方保证 Seconds <= 总可燃秒数；当前根烧完滚下一根
	float Remaining = FMath::Max(Seconds, 0.f);
	while (Remaining > 0.f && FuelWoodCount > 0)
	{
		const float Burned = FMath::Min(Remaining,
			FMath::Max(CurrentWoodRemainingSeconds, 0.f));
		CurrentWoodRemainingSeconds -= Burned;
		Remaining -= Burned;
		if (CurrentWoodRemainingSeconds <= KINDA_SMALL_NUMBER)
		{
			--FuelWoodCount;
			CurrentWoodRemainingSeconds = FuelWoodCount > 0
				? FMath::Max(BurnSecondsPerWood, 1.f) : 0.f;
		}
	}
}

void ALDSmokehouse::SmokingCheck()
{
	StepSmoking(FMath::Max(CheckIntervalSeconds, 1.f),
		/*bIgnorePauses=*/false);
	RefreshStateCache(/*bBroadcast=*/true); // 熏料烧完/破损停熏翻转广播
	RefreshTimer(); // 无未熏成挂肉即停表，回到零轮询
	// 视觉距离裁剪：远处只推进数值不刷挂肉（熏制照常，见
	// 类注释）；玩家靠近后下一拍补刷，交互时另有强刷。
	// 余烬光源显隐也在 RefreshVisual 内按距离判，远处
	// 熏制中的架光源保持上次状态——熏制翻转时强刷一次
	// 防远处光源残留
	if (APawn* Pawn = UGameplayStatics::GetPlayerPawn(this, 0))
	{
		if (FVector::Dist2D(Pawn->GetActorLocation(), GetActorLocation())
			<= VisualCullDistance)
		{
			RefreshVisual();
		}
		else if (EmberLight && !bSmoking)
		{
			EmberLight->SetVisibility(false);
			if (EmberMesh)
			{
				EmberMesh->SetVisibility(false);
			}
		}
	}
}

void ALDSmokehouse::StepSmoking(float DeltaSeconds, bool bIgnorePauses)
{
	if (DeltaSeconds <= 0.f)
	{
		return;
	}
	// 先入仓此前暂留的熏成份（成品仓腾出后暂停期也能入仓，
	// 入仓不算熏制进度，暂停不挡）
	CollectFinishedToReady();
	if (!HasUnfinishedSlots())
	{
		return; // 空架/全熏成：停烧保柴，不白烧熏料
	}
	if (!bIgnorePauses && IsBroken())
	{
		return; // 破损停工：进度/挂肉/熏料全保留，修好自动继续
	}
	if (FuelWoodCount <= 0)
	{
		return; // 熏料烧完暂停：不毁料，补柴自动继续
	}
	// 熏料中途烧完只推进有柴的那段（不免费熏完剩余时间）
	const float BurnSeconds = FMath::Min(DeltaSeconds,
		GetTotalFuelSecondsRemaining());
	if (BurnSeconds <= 0.f)
	{
		return;
	}
	BurnFuel(BurnSeconds);
	// 雨天半速进度但柴照烧（BurnSeconds 已按真实秒扣柴）；
	// bIgnorePauses 时假定晴天全速
	const float SpeedFactor = (!bIgnorePauses && QueryWeatherSlowed())
		? FMath::Clamp(RainSpeedFactor, 0.f, 1.f) : 1.f;
	const float ProgressGain = BurnSeconds * SpeedFactor;
	const float Need = FMath::Max(SmokeSecondsPerItem, 1.f);
	for (FLDSmokehouseSlotState& Slot : Slots)
	{
		if (!Slot.IsOccupied() || Slot.ProgressSeconds >= Need)
		{
			continue; // 空位/已熏成暂留（等成品仓腾位）
		}
		Slot.ProgressSeconds = FMath::Min(
			Slot.ProgressSeconds + ProgressGain, Need);
		if (Slot.ProgressSeconds >= Need)
		{
			// 只广播不标脏：一份熏成标脏会让自动存周期写盘，
			// 架内状态靠下一次存档捕获当刻值（见存档注释）
			OnSmokedMeatFinished.Broadcast(this);
			OnSmokehouseStateChanged.Broadcast(this);
		}
	}
	CollectFinishedToReady();
}

void ALDSmokehouse::RefreshTimer()
{
	UWorld* World = GetWorld();
	if (!World)
	{
		return;
	}
	FTimerManager& Timers = World->GetTimerManager();
	if (!HasUnfinishedSlots())
	{
		Timers.ClearTimer(SmokingTimer);
	}
	else if (!Timers.IsTimerActive(SmokingTimer))
	{
		const float Interval = FMath::Max(CheckIntervalSeconds, 1.f);
		// 首拍随机错峰：多座熏肉架不与晾晒架/鞣皮架同帧齐跳
		Timers.SetTimer(SmokingTimer, this,
			&ALDSmokehouse::SmokingCheck, Interval, /*bLoop=*/true,
			/*FirstDelay=*/FMath::FRandRange(0.1f, Interval));
	}
}

void ALDSmokehouse::EnsurePlaceholderVisuals()
{
	// 引擎内置 Cube（100cm 边长，与晾晒架占位同口径）：
	// 正式网格未导入/未指定时仍有实体+末世染色，不隐形
	// 不白膜。加载失败静默（熏肉架数值照常运转）。
	UStaticMesh* Cube = LoadObject<UStaticMesh>(
		nullptr, TEXT("/Engine/BasicShapes/Cube.Cube"));
	if (!Cube)
	{
		return;
	}
	// 底座：蓝图已指定正式网格不动；否则占位 Cube+石灰
	// 染色（BeginPlay 先于建造组件占位盒检查，HasMesh
	// 为真不会被通用占位盒覆盖，同晾晒架口径）
	if (Mesh && !Mesh->GetStaticMesh())
	{
		Mesh->SetStaticMesh(Cube);
		ApplyPlaceholderTint(BaseTintMaterial, Mesh, BasePlaceholderColor());
	}
	// 拼装件与布局表同序（BaseBoard 已落 Mesh 跳过）：
	// 按件名染色，蓝图已给组件指定网格时不覆盖
	int32 AssemblyIndex = 0;
	for (const FLDPreviewPartLayout& Layout : GetPlaceholderPartLayouts())
	{
		if (Layout.PartName == FName(TEXT("BaseBoard")))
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
	for (int32 Index = 0; Index < MeatMeshes.Num(); ++Index)
	{
		UStaticMeshComponent* Chunk = MeatMeshes[Index];
		if (Chunk && !Chunk->GetStaticMesh())
		{
			Chunk->SetStaticMesh(Cube);
			// 挂肉块约 10x18x42cm，沿横杆均布（Y=-62.5..62.5，
			// X=20 正面敞口），顶贴横杆下沿（中心高 142cm）；
			// 显隐/颜色在 RefreshVisual 按挂位刷
			const float Y = -62.5f + 25.f * static_cast<float>(Index);
			Chunk->SetRelativeScale3D(FVector(0.1f, 0.18f, 0.42f));
			Chunk->SetRelativeLocation(FVector(20.f, Y, 142.f));
			Chunk->SetVisibility(false);
		}
	}
	if (EmberMesh && !EmberMesh->GetStaticMesh())
	{
		EmberMesh->SetStaticMesh(Cube);
		ApplyPlaceholderTint(EmberTintMaterial, EmberMesh, EmberColor());
	}
	if (FuelPileMesh && !FuelPileMesh->GetStaticMesh())
	{
		FuelPileMesh->SetStaticMesh(Cube);
		ApplyPlaceholderTint(FuelPileTintMaterial, FuelPileMesh, FuelPileColor());
	}
	if (BasketMesh && !BasketMesh->GetStaticMesh())
	{
		BasketMesh->SetStaticMesh(Cube);
		ApplyPlaceholderTint(BasketTintMaterial, BasketMesh, BasketColor());
	}
}

void ALDSmokehouse::RefreshVisual()
{
	const bool bBroken = IsBroken();
	const float Need = FMath::Max(SmokeSecondsPerItem, 1.f);
	for (int32 Index = 0; Index < MeatMeshes.Num(); ++Index)
	{
		UStaticMeshComponent* Chunk = MeatMeshes[Index];
		if (!Chunk)
		{
			continue;
		}
		const bool bOccupied = Slots.IsValidIndex(Index)
			&& Slots[Index].IsOccupied();
		// 挂载数与可见肉块数一一对应：空位隐藏对应肉块，
		// 默认档打开就能数清挂了几份
		Chunk->SetVisibility(bOccupied);
		if (bOccupied && MeatTintMaterials.IsValidIndex(Index))
		{
			// 挂肉状态色：破损灰褐 > 雨天湿灰 > 熏成深红褐 >
			// 熏制中深褐（进度过半）> 生肉暗红/生鱼灰蓝
			// （只染占位肉块，正式网格同口径恒染色）
			const FLDSmokehouseSlotState& Slot = Slots[Index];
			const FLinearColor Color = bBroken ? BrokenChunkColor()
				: (bWeatherSlowed ? WetChunkColor()
				: (Slot.ProgressSeconds >= Need ? SmokedChunkColor()
				: (Slot.ProgressSeconds >= Need * 0.5f ? SmokingChunkColor()
				: (Slot.InputItemId == RawFishItemId
					? RawFishChunkColor() : RawMeatChunkColor()))));
			ApplyPlaceholderTint(MeatTintMaterials[Index], Chunk, Color);
		}
	}
	// 余烬+光源：熏制中且玩家在裁剪距离内才显（远处只
	// 推进数值不点光，默认均衡档不白付光源负载；找不到
	// 玩家 Pawn 时按近距处理不锁死表现）
	bool bNearPlayer = true;
	if (APawn* Pawn = UGameplayStatics::GetPlayerPawn(this, 0))
	{
		bNearPlayer = FVector::Dist2D(Pawn->GetActorLocation(),
			GetActorLocation()) <= VisualCullDistance;
	}
	if (EmberMesh)
	{
		EmberMesh->SetVisibility(bSmoking && bNearPlayer);
	}
	if (EmberLight)
	{
		EmberLight->SetIntensity(FMath::Max(LightIntensity, 0.f));
		EmberLight->SetAttenuationRadius(FMath::Max(LightRadius, 0.f));
		EmberLight->SetVisibility(bSmoking && bNearPlayer);
	}
	if (FuelPileMesh)
	{
		FuelPileMesh->SetVisibility(FuelWoodCount > 0);
	}
	if (BasketMesh)
	{
		BasketMesh->SetVisibility(ReadySmokedMeatCount > 0);
	}
}

void ALDSmokehouse::ApplyPlaceholderTint(UMaterialInstanceDynamic*& Mid,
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
		// （与晾晒架占位色同口径）
		Mid->SetVectorParameterValue(TEXT("Color"), Color);
		Mid->SetVectorParameterValue(TEXT("BaseColor"), Color);
		Mid->SetVectorParameterValue(TEXT("Tint"), Color);
	}
}

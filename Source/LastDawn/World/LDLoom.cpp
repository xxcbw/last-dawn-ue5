#include "World/LDLoom.h"
#include "Components/BoxComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/StaticMesh.h"
#include "Engine/World.h"
#include "GameFramework/Pawn.h"
#include "Kismet/GameplayStatics.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "Systems/LDSaveSubsystem.h"
#include "TimerManager.h"

DEFINE_LOG_CATEGORY_STATIC(LogLDLoom, Log, All);

namespace
{
// 占位拼装色（灰黄低饱和末世色，绝不白膜；FColor 为 sRGB，
// 构造 FLinearColor 时转线性，与晾晒架/鞣皮架占位色同口径）。
// 正式底座网格不染色，拼装件是常驻件恒染色。
FLinearColor BasePlaceholderColor() { return FLinearColor(FColor(102, 82, 58)); }  // 木褐台板
FLinearColor PostColor() { return FLinearColor(FColor(114, 90, 62)); }             // 木立柱
FLinearColor BeamColor() { return FLinearColor(FColor(128, 104, 70)); }            // 顶梁/底梁
FLinearColor FootColor() { return FLinearColor(FColor(96, 76, 54)); }              // 支脚深木
FLinearColor WarpColor() { return FLinearColor(FColor(168, 152, 120)); }           // 经线浅麻
FLinearColor ShuttleColor() { return FLinearColor(FColor(140, 112, 74)); }         // 梭杆
FLinearColor ClothRollColor() { return FLinearColor(FColor(186, 170, 138)); }      // 卷布轴布卷
FLinearColor WeavingPanelColor() { return FLinearColor(FColor(172, 156, 124)); }   // 织造中浅米灰
FLinearColor FinishedPanelColor() { return FLinearColor(FColor(198, 182, 146)); }  // 织成浅布黄
FLinearColor BrokenPanelColor() { return FLinearColor(FColor(126, 116, 100)); }    // 破损停工灰褐
FLinearColor ClothPileColor() { return FLinearColor(FColor(192, 176, 140)); }      // 成品布堆

// 布局表件名 -> 占位色（本体染色用；ghost 统一套绿/红
// 材质不读此表）。未知件名回退台板色不崩。
FLinearColor ColorForPart(const FName& PartName)
{
	if (PartName == FName(TEXT("FootLeft")) || PartName == FName(TEXT("FootRight")))
	{
		return FootColor();
	}
	if (PartName == FName(TEXT("PostLeft")) || PartName == FName(TEXT("PostRight")))
	{
		return PostColor();
	}
	if (PartName == FName(TEXT("TopBeam")) || PartName == FName(TEXT("BottomBeam")))
	{
		return BeamColor();
	}
	if (PartName.ToString().StartsWith(TEXT("WarpStrip")))
	{
		return WarpColor();
	}
	if (PartName == FName(TEXT("ShuttleBar")))
	{
		return ShuttleColor();
	}
	if (PartName == FName(TEXT("ClothRoll")))
	{
		return ClothRollColor();
	}
	return BasePlaceholderColor();
}
} // namespace

TArray<FLDItemAmount> ALDLoom::BuildCosts()
{
	// 木板做机架、原木做卷布轴/支脚、纤维做经线引线；
	// 无废铁（木作加工设施定位，造价与鞣皮架 8/6 同档、
	// 高于晾晒架 4/4）。Id 实查物品表（Systems/
	// LDItemTypes.cpp）：Plank 木板、Wood 木材、Fiber
	// 纤维均存在；Cloth 布料为新物品由主线登记。
	return { FLDItemAmount(TEXT("Plank"), 8),
		FLDItemAmount(TEXT("Wood"), 4),
		FLDItemAmount(TEXT("Fiber"), 4) };
}

const TArray<FLDPreviewPartLayout>& ALDLoom::GetPlaceholderPartLayouts()
{
	// 静态表只建一次：本体构造与建造 ghost 共用。正面朝
	// +X（布卷在 +X 面）：木台板底座、两端支脚、双立柱、
	// 顶梁/底梁木框、8 条经线竖条、梭杆横杆、正面卷布
	// 轴布卷。Cube 100cm 边长缩放口径。BaseBoard 为底座，
	// 本体走继承的 Mesh 组件（见构造），ghost 按整表拼
	// 池内件形状一致。布面/成品布堆不在表内（空机无布，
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
		// 底座台板约 80x190x10cm，板心高 5cm
		Add(TEXT("BaseBoard"), FVector(0.f, 0.f, 5.f),
			FVector(0.8f, 1.9f, 0.1f));
		// 两端支脚约 100x12x12cm（沿 X 伸出防倾倒），脚心高 6cm
		Add(TEXT("FootLeft"), FVector(0.f, -82.f, 6.f),
			FVector(1.0f, 0.12f, 0.12f));
		Add(TEXT("FootRight"), FVector(0.f, 82.f, 6.f),
			FVector(1.0f, 0.12f, 0.12f));
		// 立柱约 12x12x150cm，位于木框两端（Y=+-82）
		Add(TEXT("PostLeft"), FVector(0.f, -82.f, 75.f),
			FVector(0.12f, 0.12f, 1.5f));
		Add(TEXT("PostRight"), FVector(0.f, 82.f, 75.f),
			FVector(0.12f, 0.12f, 1.5f));
		// 顶梁约 10x176x10cm，梁心高 142cm（经线挂在其下）
		Add(TEXT("TopBeam"), FVector(0.f, 0.f, 142.f),
			FVector(0.1f, 1.76f, 0.1f));
		// 底梁约 8x164x8cm，梁心高 20cm（经线下端收束）
		Add(TEXT("BottomBeam"), FVector(0.f, 0.f, 20.f),
			FVector(0.08f, 1.64f, 0.08f));
		// 经线竖条 8 条：约 2x3x114cm，框内均布
		//（Y=-63..63），略靠后（X=-6，布面在其前）
		for (int32 Index = 0; Index < 8; ++Index)
		{
			const float Y = -63.f + 18.f * static_cast<float>(Index);
			Add(*FString::Printf(TEXT("WarpStrip%d"), Index),
				FVector(-6.f, Y, 81.f), FVector(0.02f, 0.03f, 1.14f));
		}
		// 梭杆横杆约 6x160x6cm，框前中高（X=10、杆心高 81cm）
		Add(TEXT("ShuttleBar"), FVector(10.f, 0.f, 81.f),
			FVector(0.06f, 1.6f, 0.06f));
		// 卷布轴布卷约 22x130x22cm，机底正面（X+ 向玩家侧）
		Add(TEXT("ClothRoll"), FVector(26.f, 0.f, 28.f),
			FVector(0.22f, 1.3f, 0.22f));
		return Table;
	}();
	return Layouts;
}

ALDLoom::ALDLoom()
{
	PrimaryActorTick.bCanEverTick = false; // 手机架构：低频定时器，不开 Tick

	// 旧单资源放置路径（ALDBuildPiece::TryPlace）的造价兜底；
	// 正式造价建议 BuildCosts()（木板+原木+纤维），集成方登记建造表
	CostResource = TEXT("Plank");
	CostAmount = 8;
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

	auto MakePanelMesh = [this](const TCHAR* Name) -> UStaticMeshComponent*
	{
		UStaticMeshComponent* Comp =
			CreateDefaultSubobject<UStaticMeshComponent>(Name);
		Comp->SetupAttachment(RootComponent);
		Comp->SetCollisionEnabled(ECollisionEnabled::NoCollision);
		Comp->SetCastShadow(false);
		Comp->SetMobility(EComponentMobility::Movable); // 布面显隐需 Movable
		Comp->SetVisibility(false);
		return Comp;
	};
	// 布面组件固定建 4 面（与 MaxSlots 默认一致；蓝图改大
	// MaxSlots 时多出织位无布面视觉，数值照常，见头文件）
	for (int32 Index = 0; Index < 4; ++Index)
	{
		ClothPanelMeshes.Add(MakePanelMesh(
			*FString::Printf(TEXT("ClothPanelMesh%d"), Index)));
	}
	PanelTintMaterials.SetNum(ClothPanelMeshes.Num());

	// 成品布堆：布卷旁浅布黄扁堆，有成品才显；不在 ghost
	// 布局表内（空机无成品，与实放一致）
	ClothPileMesh =
		CreateDefaultSubobject<UStaticMeshComponent>(TEXT("ClothPileMesh"));
	ClothPileMesh->SetupAttachment(RootComponent);
	ClothPileMesh->SetRelativeLocation(FVector(26.f, 58.f, 45.f));
	ClothPileMesh->SetRelativeScale3D(FVector(0.3f, 0.36f, 0.12f));
	ClothPileMesh->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	ClothPileMesh->SetCastShadow(false);
	ClothPileMesh->SetMobility(EComponentMobility::Movable); // 显隐需 Movable
	ClothPileMesh->SetVisibility(false);

	HitBox = CreateDefaultSubobject<UBoxComponent>(TEXT("HitBox"));
	HitBox->SetupAttachment(RootComponent);
	// 机体约宽 190cm（Y）、高 150cm、深 100cm（含支脚/布
	// 卷）：盒体罩住整机供射线命中与防穿机，不挡感染者/
	// 战斗射线（织布机不是掩体，与晾晒架同口径，只多挡
	// Pawn 防玩家站进机体）
	HitBox->InitBoxExtent(FVector(50.f, 95.f, 78.f));
	HitBox->SetRelativeLocation(FVector(2.f, 0.f, 78.f));
	HitBox->SetCollisionEnabled(ECollisionEnabled::QueryOnly);
	HitBox->SetCollisionObjectType(ECC_WorldStatic);
	HitBox->SetCollisionResponseToAllChannels(ECR_Ignore);
	HitBox->SetCollisionResponseToChannel(ECC_Visibility, ECR_Block);
	HitBox->SetCollisionResponseToChannel(ECC_Pawn, ECR_Block);
}

void ALDLoom::BeginPlay()
{
	Super::BeginPlay();
	if (LoomId.IsNone())
	{
		// 自建件/手工摆放没填 Id：按落点坐标派生（10cm 粒度，
		// 建造吸附 300cm 网格下同点叠放才会撞，见存档结构注释）
		const FVector Loc = GetActorLocation();
		LoomId = FName(*FString::Printf(TEXT("Loom_Built_%d_%d"),
			FMath::RoundToInt(Loc.X / 10.f), FMath::RoundToInt(Loc.Y / 10.f)));
	}
	// 新机空机起步（读档后以存档为准 ImportState 覆盖；存档
	// v42 接入说明见存档结构注释，接入前读档清零为已知缺口）。
	// 织位数组按当前 MaxSlots 定长（蓝图改过织位数时对齐）
	Slots.Reset();
	Slots.SetNum(FMath::Max(MaxSlots, 1));
	ReadyClothCount = 0;
	bPausedCached = false;
	EnsurePlaceholderVisuals();
	RefreshPausedCache(/*bBroadcast=*/false);
	RefreshVisual();
	RefreshTimer(); // 空机不启表，投料后 TryLoadFiber 再启
}

void ALDLoom::EndPlay(const EEndPlayReason::Type EndPlayReason)
{
	GetWorldTimerManager().ClearTimer(WeavingTimer);
	Super::EndPlay(EndPlayReason);
}

bool ALDLoom::Interact(AActor* Interactor)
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
	RefreshPausedCache(/*bBroadcast=*/true); // 提示/分发前破损状态对齐当刻
	RefreshVisual(); // 玩家已在跟前，布面/成品布堆立即对齐当前状态
	if (OnLoomInteractRequested.IsBound())
	{
		// 集成方按修理/取布/投纤维优先级分发（见委托注释）；
		// 无可做动作时由集成方 Toast 说明（纤维不足/满机等），
		// 本类不碰背包也无法判断玩家带了什么
		OnLoomInteractRequested.Broadcast(this, Who);
		return true;
	}
	// 无监听不做免费兜底：投料/取货都要动背包（主角 Interact
	// 分支绑委托后正常玩法走不到这里）
	return false;
}

FText ALDLoom::GetStatusText() const
{
	// 优先级与集成方分发一致：破损修理 > 取布 > 投纤维 >
	// 织造中（雨天不暂停，无雨天文案，与晾晒架区分）
	if (IsBroken())
	{
		return FText::Format(
			FText::FromString(TEXT("织布机破损，修理后继续织造（织位 {0}/{1}，成品布料 x{2}）")),
			FText::AsNumber(GetOccupiedSlots()),
			FText::AsNumber(FMath::Max(MaxSlots, 1)),
			FText::AsNumber(ReadyClothCount));
	}
	if (ReadyClothCount > 0)
	{
		return FText::Format(
			FText::FromString(TEXT("取布料 x{0}（织造中 {1}/{2} 位）")),
			FText::AsNumber(ReadyClothCount),
			FText::AsNumber(GetOccupiedSlots()),
			FText::AsNumber(FMath::Max(MaxSlots, 1)));
	}
	if (GetFreeSlots() > 0)
	{
		return FText::Format(
			FText::FromString(TEXT("投纤维织布（空位 {0}/{1}，每位 {2} 纤维约 {3} 秒织成一匹）")),
			FText::AsNumber(GetFreeSlots()),
			FText::AsNumber(FMath::Max(MaxSlots, 1)),
			FText::AsNumber(FMath::Max(FiberPerSlot, 1)),
			FText::AsNumber(FMath::RoundToInt(
				FMath::Max(WeaveSecondsPerCloth, 1.f))));
	}
	return FText::Format(
		FText::FromString(TEXT("织造中（{0} 位投满，织成后取布料）")),
		FText::AsNumber(GetOccupiedSlots()));
}

bool ALDLoom::TryLoadFiber(AActor* Interactor)
{
	for (FLDLoomSlotState& Slot : Slots)
	{
		if (!Slot.bOccupied)
		{
			Slot.bOccupied = true;
			Slot.RemainingSeconds = FMath::Max(WeaveSecondsPerCloth, 1.f);
			RefreshPausedCache(/*bBroadcast=*/true);
			RefreshTimer();
			RefreshVisual();
			// 投料动了背包与织位，标脏合并自动存（织造推进
			// 不标脏，口径见存档结构注释）
			ULDSaveSubsystem::MarkDirty(this);
			OnFiberLoaded.Broadcast(this, Interactor,
				FMath::Max(FiberPerSlot, 1), GetOccupiedSlots());
			OnLoomStateChanged.Broadcast(this);
			return true;
		}
	}
	return false; // 满机拒投：不改状态，集成方退回已扣纤维
}

int32 ALDLoom::TryTakeCloth(int32 MaxUnits, AActor* Interactor)
{
	const int32 Taken = FMath::Min(FMath::Max(ReadyClothCount, 0),
		FMath::Max(MaxUnits, 0));
	if (Taken <= 0)
	{
		return 0; // 成品仓空/满包（容量 0）：不扣成品，剩余留机
	}
	ReadyClothCount -= Taken;
	CollectFinishedToReady(); // 腾出仓位后暂留织位的织成布入仓
	RefreshTimer();
	RefreshVisual();
	ULDSaveSubsystem::MarkDirty(this);
	OnClothTaken.Broadcast(this, Interactor, Taken);
	OnLoomStateChanged.Broadcast(this);
	return Taken;
}

int32 ALDLoom::AddReadyCloth(int32 Units)
{
	if (Units <= 0)
	{
		return 0;
	}
	const int32 Before = ReadyClothCount;
	ReadyClothCount = FMath::Clamp(ReadyClothCount + Units, 0,
		FMath::Max(ReadyCapacity, 1));
	RefreshVisual();
	if (ReadyClothCount != Before)
	{
		OnLoomStateChanged.Broadcast(this);
	}
	return ReadyClothCount - Before;
}

void ALDLoom::SimulateSeconds(float Seconds, bool bIgnoreBroken)
{
	const bool bPaused = bIgnoreBroken
		? false : RefreshPausedCache(/*bBroadcast=*/true);
	const float Step = FMath::Max(CheckIntervalSeconds, 1.f);
	float Remaining = FMath::Max(Seconds, 0.f);
	int32 Guard = 0;
	while (Remaining > 0.f && Guard++ < 100000)
	{
		const float Dt = FMath::Min(Step, Remaining);
		StepWeaving(Dt, bPaused);
		Remaining -= Dt;
		if (GetOccupiedSlots() <= 0 || bPaused)
		{
			break; // 无占用/破损暂停，后续步进无事可做
		}
	}
	RefreshTimer();
	RefreshVisual();
}

bool ALDLoom::RefreshPauseState()
{
	const bool bPaused = RefreshPausedCache(/*bBroadcast=*/true);
	RefreshTimer(); // 修理后机上有料时保证跑表恢复推进
	RefreshVisual();
	return bPaused;
}

int32 ALDLoom::GetOccupiedSlots() const
{
	int32 Count = 0;
	for (const FLDLoomSlotState& Slot : Slots)
	{
		if (Slot.bOccupied)
		{
			++Count;
		}
	}
	return Count;
}

int32 ALDLoom::GetFreeSlots() const
{
	return FMath::Max(FMath::Max(MaxSlots, 1) - GetOccupiedSlots(), 0);
}

float ALDLoom::GetSlotRemainingSeconds(int32 SlotIndex) const
{
	if (!Slots.IsValidIndex(SlotIndex) || !Slots[SlotIndex].bOccupied)
	{
		return -1.f;
	}
	return FMath::Max(Slots[SlotIndex].RemainingSeconds, 0.f);
}

float ALDLoom::GetSlotProgress01(int32 SlotIndex) const
{
	if (!Slots.IsValidIndex(SlotIndex) || !Slots[SlotIndex].bOccupied)
	{
		return 0.f;
	}
	return FMath::Clamp(1.f - Slots[SlotIndex].RemainingSeconds
		/ FMath::Max(WeaveSecondsPerCloth, 1.f), 0.f, 1.f);
}

bool ALDLoom::IsBroken() const
{
	// 破损线同鞣皮架/温室口径：耐久 <= 上限 30% 停工。
	// MaxHealth 异常（<=0）时按未破损处理不锁死设施
	return MaxHealth > 0.f
		&& Health <= MaxHealth * FMath::Clamp(BrokenHealthFraction, 0.f, 1.f);
}

FLDLoomSaveData ALDLoom::ExportState() const
{
	FLDLoomSaveData Data;
	Data.LoomId = LoomId;
	Data.Location = GetActorLocation();
	Data.Rotation = GetActorRotation();
	Data.Health = Health;
	Data.Slots.Reserve(Slots.Num());
	for (const FLDLoomSlotState& Slot : Slots)
	{
		FLDLoomSlotSaveData SlotData;
		SlotData.bOccupied = Slot.bOccupied;
		SlotData.RemainingSeconds = Slot.bOccupied
			? FMath::Max(Slot.RemainingSeconds, 0.f) : 0.f;
		Data.Slots.Add(SlotData);
	}
	Data.ReadyClothCount = ReadyClothCount;
	return Data;
}

void ALDLoom::ImportState(const FLDLoomSaveData& Data)
{
	// LoomId 以本机配置/派生为准不被存档覆盖；Location/
	// Rotation 不传送（落点以建造重生/关卡为准，同晾晒架
	// 口径），只校验偏差：存档落点与本机相距超一格
	//（300cm 建造网格）多半是对错号/关卡改版，记日志
	// 供排查，状态照常恢复不丢料；Health >=0 才钳制恢复
	//（-1 未记录不覆盖）
	if (!Data.Location.IsNearlyZero()
		&& FVector::Dist2D(Data.Location, GetActorLocation()) > 300.f)
	{
		UE_LOG(LogLDLoom, Warning,
			TEXT("Loom %s ImportState location deviation %.0fcm (save %s, actor %s), state applied without teleport"),
			*LoomId.ToString(),
			FVector::Dist2D(Data.Location, GetActorLocation()),
			*Data.Location.ToString(), *GetActorLocation().ToString());
	}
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
			break; // 存档织位少于当前织位数：余位保持空
		}
		const FLDLoomSlotSaveData& SlotData = Data.Slots[Index];
		if (!SlotData.bOccupied)
		{
			continue; // 空位（剩余秒数忽略，见存档结构注释）
		}
		Slots[Index].bOccupied = true;
		Slots[Index].RemainingSeconds = FMath::Clamp(
			SlotData.RemainingSeconds, 0.f,
			FMath::Max(WeaveSecondsPerCloth, 1.f));
	}
	ReadyClothCount = FMath::Clamp(Data.ReadyClothCount, 0,
		FMath::Max(ReadyCapacity, 1));
	// 直接落状态不广播事件：读档恢复不该被任务/UI 误报成
	// 新事件（同晾晒架 ImportState 口径），也不标脏
	RefreshPausedCache(/*bBroadcast=*/false);
	RefreshTimer();
	RefreshVisual();
}

int32 ALDLoom::CollectFinishedToReady()
{
	int32 Collected = 0;
	for (FLDLoomSlotState& Slot : Slots)
	{
		if (!Slot.bOccupied || Slot.RemainingSeconds > 0.f)
		{
			continue; // 空位/未织成
		}
		if (ReadyClothCount >= FMath::Max(ReadyCapacity, 1))
		{
			continue; // 成品仓满：织成布暂留织位，不溢出不吞料
		}
		++ReadyClothCount;
		Slot.bOccupied = false;
		Slot.RemainingSeconds = 0.f;
		++Collected;
	}
	return Collected;
}

bool ALDLoom::RefreshPausedCache(bool bBroadcast)
{
	// 唯一暂停源是破损：雨天/酸雨不暂停（室内手艺，
	// 与晾晒架区分），本类不查天气系统
	const bool bPaused = IsBroken();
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

void ALDLoom::WeavingCheck()
{
	const bool bPaused = RefreshPausedCache(/*bBroadcast=*/true);
	StepWeaving(FMath::Max(CheckIntervalSeconds, 1.f), bPaused);
	RefreshTimer(); // 织位投空即停表，回到零轮询
	// 视觉距离裁剪：远处只推进数值不刷布面（织造照常，见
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

void ALDLoom::StepWeaving(float DeltaSeconds, bool bPaused)
{
	if (DeltaSeconds <= 0.f)
	{
		return;
	}
	// 先入仓此前暂留的织成布（成品仓腾出后破损期也能入仓，
	// 入仓不算织造进度，暂停不挡）
	CollectFinishedToReady();
	if (bPaused)
	{
		return; // 破损暂停：进度保留、不吞料，修好自动继续
	}
	for (FLDLoomSlotState& Slot : Slots)
	{
		if (!Slot.bOccupied || Slot.RemainingSeconds <= 0.f)
		{
			continue; // 空位/已织成暂留（等成品仓腾位）
		}
		Slot.RemainingSeconds = FMath::Max(
			Slot.RemainingSeconds - DeltaSeconds, 0.f);
		if (Slot.RemainingSeconds <= 0.f)
		{
			// 只广播不标脏：一匹织成标脏会让自动存周期写盘，
			// 机内状态靠下一次存档捕获当刻值（见存档注释）
			OnClothFinished.Broadcast(this);
			OnLoomStateChanged.Broadcast(this);
		}
	}
	CollectFinishedToReady();
}

void ALDLoom::RefreshTimer()
{
	UWorld* World = GetWorld();
	if (!World)
	{
		return;
	}
	FTimerManager& Timers = World->GetTimerManager();
	if (GetOccupiedSlots() <= 0)
	{
		Timers.ClearTimer(WeavingTimer);
	}
	else if (!Timers.IsTimerActive(WeavingTimer))
	{
		const float Interval = FMath::Max(CheckIntervalSeconds, 1.f);
		// 首拍随机错峰：多台织布机不与晾晒架/鞣皮架同帧齐跳
		Timers.SetTimer(WeavingTimer, this,
			&ALDLoom::WeavingCheck, Interval, /*bLoop=*/true,
			/*FirstDelay=*/FMath::FRandRange(0.1f, Interval));
	}
}

void ALDLoom::EnsurePlaceholderVisuals()
{
	// 引擎内置 Cube（100cm 边长，与晾晒架占位同口径）：
	// 正式网格未导入/未指定时仍有实体+末世染色，不隐形
	// 不白膜。加载失败静默（织布机数值照常运转）。
	UStaticMesh* Cube = LoadObject<UStaticMesh>(
		nullptr, TEXT("/Engine/BasicShapes/Cube.Cube"));
	if (!Cube)
	{
		return;
	}
	// 底座：蓝图已指定正式网格不动；否则占位 Cube+木褐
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
	for (int32 Index = 0; Index < ClothPanelMeshes.Num(); ++Index)
	{
		UStaticMeshComponent* Panel = ClothPanelMeshes[Index];
		if (Panel && !Panel->GetStaticMesh())
		{
			Panel->SetStaticMesh(Cube);
			// 布面约 3x30x105cm 浅米灰扁盒，经线前均布
			//（Y=-49.5..49.5），顶贴顶梁下沿（中心高
			// 81cm）；显隐/颜色在 RefreshVisual 按织位刷
			const float Y = -49.5f + 33.f * static_cast<float>(Index);
			Panel->SetRelativeScale3D(FVector(0.03f, 0.3f, 1.05f));
			Panel->SetRelativeLocation(FVector(2.f, Y, 81.f));
			Panel->SetVisibility(false);
		}
	}
	if (ClothPileMesh && !ClothPileMesh->GetStaticMesh())
	{
		ClothPileMesh->SetStaticMesh(Cube);
		ApplyPlaceholderTint(PileTintMaterial,
			ClothPileMesh, ClothPileColor());
	}
}

void ALDLoom::RefreshVisual()
{
	const bool bBroken = IsBroken();
	for (int32 Index = 0; Index < ClothPanelMeshes.Num(); ++Index)
	{
		UStaticMeshComponent* Panel = ClothPanelMeshes[Index];
		if (!Panel)
		{
			continue;
		}
		const bool bOccupied = Slots.IsValidIndex(Index)
			&& Slots[Index].bOccupied;
		// 占用数与可见布面数一一对应：空位隐藏对应布面
		Panel->SetVisibility(bOccupied);
		if (bOccupied && PanelTintMaterials.IsValidIndex(Index))
		{
			// 布面状态色：破损灰褐 > 织成浅布黄 > 织造中
			// 浅米灰（只染占位布面，正式网格同口径恒染色；
			// 雨天不暂停故无湿灰色，与晾晒架区分）
			const FLDLoomSlotState& Slot = Slots[Index];
			const FLinearColor Color = bBroken ? BrokenPanelColor()
				: (Slot.RemainingSeconds <= 0.f ? FinishedPanelColor()
					: WeavingPanelColor());
			ApplyPlaceholderTint(PanelTintMaterials[Index], Panel, Color);
		}
	}
	if (ClothPileMesh)
	{
		ClothPileMesh->SetVisibility(ReadyClothCount > 0);
	}
}

void ALDLoom::ApplyPlaceholderTint(UMaterialInstanceDynamic*& Mid,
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

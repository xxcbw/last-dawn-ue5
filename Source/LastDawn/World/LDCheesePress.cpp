#include "World/LDCheesePress.h"
#include "Components/BoxComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/StaticMesh.h"
#include "Engine/World.h"
#include "GameFramework/Pawn.h"
#include "Kismet/GameplayStatics.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "Systems/LDAcidRainComponent.h"
#include "Systems/LDSaveSubsystem.h"
#include "TimerManager.h"

DEFINE_LOG_CATEGORY_STATIC(LogLDCheesePress, Log, All);

namespace
{
// 占位拼装色（灰黄低饱和末世色，架体绝不白膜；只有奶块/
// 成品奶酪用乳白到深黄的奶酪色。FColor 为 sRGB，构造
// FLinearColor 时转线性，与制盐盘/晾晒架占位色同口径）。
// 正式压床网格不染色，拼装件是常驻件恒染色。
FLinearColor BedColor() { return FLinearColor(FColor(92, 72, 50)); }         // 压床深木褐（非白兜底）
FLinearColor PostColor() { return FLinearColor(FColor(104, 84, 58)); }       // 立柱木架
FLinearColor RailColor() { return FLinearColor(FColor(118, 96, 66)); }       // 横档/托条
FLinearColor RoofColor() { return FLinearColor(FColor(110, 92, 64)); }       // 棚顶风化木板
FLinearColor MouldTrayColor() { return FLinearColor(FColor(84, 66, 48)); }   // 模具托盘深木
FLinearColor StoneFootColor() { return FLinearColor(FColor(118, 110, 96)); } // 石墩灰黄
FLinearColor PressPlateColor() { return FLinearColor(FColor(96, 76, 52)); }  // 压板木
FLinearColor StoneWeightColor() { return FLinearColor(FColor(122, 114, 100)); } // 石重锤
FLinearColor FreshCurdColor() { return FLinearColor(FColor(214, 202, 170)); }   // 鲜奶块乳白低饱和
FLinearColor CheeseDoneColor() { return FLinearColor(FColor(196, 164, 96)); }   // 压成奶酪深黄
FLinearColor PausedCurdColor() { return FLinearColor(FColor(150, 140, 120)); }  // 破损/酸雨暂停灰奶块
FLinearColor CheeseStackColor() { return FLinearColor(FColor(200, 170, 102)); } // 成品奶酪堆

// 布局表件名 -> 占位色（本体染色用；ghost 统一套绿/红
// 材质不读此表）。未知件名回退压床色不崩。
FLinearColor ColorForPart(const FName& PartName)
{
	const FString Name = PartName.ToString();
	if (Name.StartsWith(TEXT("Post")))
	{
		return PostColor();
	}
	if (Name.StartsWith(TEXT("Rail")) || Name.StartsWith(TEXT("Slat"))
		|| Name.StartsWith(TEXT("Ridge")))
	{
		return RailColor();
	}
	if (Name.StartsWith(TEXT("Roof")))
	{
		return RoofColor();
	}
	if (Name.StartsWith(TEXT("MouldTray")))
	{
		return MouldTrayColor();
	}
	if (Name.StartsWith(TEXT("StoneFoot")))
	{
		return StoneFootColor();
	}
	return BedColor();
}

// 压位横向位置（cm，沿 Y 等距排 4 位；构造固定 4 套
// 奶块/压板/石重锤，MaxSlots 改大时超出部分无单压位
// 视觉但数值照常，见头文件 MaxSlots 注释）
float SlotOffsetY(int32 SlotIndex)
{
	return -66.f + 44.f * static_cast<float>(SlotIndex);
}
} // namespace

TArray<FLDItemAmount> ALDCheesePress::BuildCosts()
{
	// 木板做架体/压板/棚顶、石头做石重锤与墩脚、废铁做压
	// 杆箍件；造价中档加工设施（重于晾晒架、轻于制盐盘）。
	// Id 实查物品表（Systems/LDItemTypes.cpp）：Plank 木板、
	// Stone 石头、Scrap 废铁、SheepMilk 羊奶均存在；Cheese
	// 奶酪为新物品由主线登记，本类只引用 FName("Cheese")
	// 产出（见 CheeseItemId）。
	return { FLDItemAmount(TEXT("Plank"), 6),
		FLDItemAmount(TEXT("Stone"), 4),
		FLDItemAmount(TEXT("Scrap"), 2) };
}

const TArray<FLDPreviewPartLayout>& ALDCheesePress::GetPlaceholderPartLayouts()
{
	// 静态表只建一次：本体构造与建造 ghost 共用。正面朝
	// +X（成品奶酪堆在 +X 侧地面）：压床架在四立柱上（床
	// 面高约 75cm，站着投奶取酪顺手）、立柱撑起斜棚顶
	// （棚下作业、普通雨不停的视觉依据，棚顶高约 190cm）、
	// 床面 4 个模具托盘对应 4 压位、柱脚石墩。Cube 100cm
	// 边长缩放口径。PressBed 为压床，本体走继承的 Mesh
	// 组件（见构造），ghost 按整表拼池内件形状一致。奶块/
	// 压板/石重锤/成品堆不在表内（空架无奶无成品，与实放
	// 一致）。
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
		// 压床约 90x190x10cm，床心高 70cm（床面约 75cm）
		Add(TEXT("PressBed"), FVector(0.f, 0.f, 70.f),
			FVector(0.9f, 1.9f, 0.1f));
		// 床下托条两根约 84x8x8cm（沿 X，托住压床防塌）
		Add(TEXT("SlatLeft"), FVector(0.f, -60.f, 62.f),
			FVector(0.84f, 0.08f, 0.08f));
		Add(TEXT("SlatRight"), FVector(0.f, 60.f, 62.f),
			FVector(0.84f, 0.08f, 0.08f));
		// 四立柱约 10x10x180cm，柱心高 90cm（既撑压床又撑棚顶）
		Add(TEXT("PostFrontLeft"), FVector(38.f, -85.f, 90.f),
			FVector(0.1f, 0.1f, 1.8f));
		Add(TEXT("PostFrontRight"), FVector(38.f, 85.f, 90.f),
			FVector(0.1f, 0.1f, 1.8f));
		Add(TEXT("PostBackLeft"), FVector(-38.f, -85.f, 90.f),
			FVector(0.1f, 0.1f, 1.8f));
		Add(TEXT("PostBackRight"), FVector(-38.f, 85.f, 90.f),
			FVector(0.1f, 0.1f, 1.8f));
		// 长横档两根约 8x170x8cm（沿 Y，连前后柱防晃）
		Add(TEXT("RailFront"), FVector(38.f, 0.f, 35.f),
			FVector(0.08f, 1.7f, 0.08f));
		Add(TEXT("RailBack"), FVector(-38.f, 0.f, 35.f),
			FVector(0.08f, 1.7f, 0.08f));
		// 短横档两根约 76x8x8cm（沿 X，连左右柱）
		Add(TEXT("RailLeft"), FVector(0.f, -85.f, 35.f),
			FVector(0.76f, 0.08f, 0.08f));
		Add(TEXT("RailRight"), FVector(0.f, 85.f, 35.f),
			FVector(0.76f, 0.08f, 0.08f));
		// 棚顶横梁约 8x200x8cm（沿 Y，托棚顶板）
		Add(TEXT("RidgeBeam"), FVector(0.f, 0.f, 182.f),
			FVector(0.08f, 2.0f, 0.08f));
		// 斜棚顶约 130x220x6cm，顶心高 188cm、倾斜排水
		// （棚下作业：普通雨不停、只有酸雨暂停，见类注释）
		Add(TEXT("RoofSlab"), FVector(0.f, 0.f, 188.f),
			FVector(1.3f, 2.2f, 0.06f), FRotator(10.f, 0.f, 0.f));
		// 模具托盘 4 个约 42x42x4cm（床面沿 Y 等距，对应
		// 4 压位，盘心高 77cm）
		for (int32 Index = 0; Index < 4; ++Index)
		{
			Add(*FString::Printf(TEXT("MouldTray%d"), Index),
				FVector(0.f, SlotOffsetY(Index), 77.f),
				FVector(0.42f, 0.42f, 0.04f));
		}
		// 柱脚石墩四块约 24x24x10cm（配重防风掀架）
		Add(TEXT("StoneFootFrontLeft"), FVector(38.f, -85.f, 5.f),
			FVector(0.24f, 0.24f, 0.1f));
		Add(TEXT("StoneFootFrontRight"), FVector(38.f, 85.f, 5.f),
			FVector(0.24f, 0.24f, 0.1f));
		Add(TEXT("StoneFootBackLeft"), FVector(-38.f, -85.f, 5.f),
			FVector(0.24f, 0.24f, 0.1f));
		Add(TEXT("StoneFootBackRight"), FVector(-38.f, 85.f, 5.f),
			FVector(0.24f, 0.24f, 0.1f));
		return Table;
	}();
	return Layouts;
}

ALDCheesePress::ALDCheesePress()
{
	PrimaryActorTick.bCanEverTick = false; // 手机架构：低频定时器，不开 Tick

	// 旧单资源放置路径（ALDBuildPiece::TryPlace）的造价兜底；
	// 正式造价建议 BuildCosts()（木板+石头+废铁），集成方登记建造表
	CostResource = TEXT("Plank");
	CostAmount = 6;
	MaxHealth = SuggestedMaxHealth;
	Health = MaxHealth;

	// 压床走继承的 Mesh 组件（建造 ghost 预览/占位盒口径与之
	// 对齐）；本类无碰撞，交互与防穿靠 HitBox（同制盐盘口径：
	// 正式网格简单碰撞不可靠，不靠它挡射线）
	if (Mesh)
	{
		Mesh->SetCollisionEnabled(ECollisionEnabled::NoCollision);
		Mesh->SetCastShadow(false); // 默认均衡档阴影预算留给建筑/角色
	}

	// 拼装件走共享布局表（与建造 ghost 实形同表，见
	// GetPlaceholderPartLayouts）：PressBed 落到继承的
	// Mesh（位置/缩放按布局表），其余进 AssemblyParts。
	// 蓝图指定正式压床网格时 BeginPlay 不覆盖 Mesh。
	for (const FLDPreviewPartLayout& Layout : GetPlaceholderPartLayouts())
	{
		if (Layout.PartName == FName(TEXT("PressBed")))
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

	auto MakeDynamicMesh = [this](const FString& Name) -> UStaticMeshComponent*
	{
		UStaticMeshComponent* Comp =
			CreateDefaultSubobject<UStaticMeshComponent>(*Name);
		Comp->SetupAttachment(RootComponent);
		Comp->SetCollisionEnabled(ECollisionEnabled::NoCollision);
		Comp->SetCastShadow(false);
		Comp->SetMobility(EComponentMobility::Movable); // 显隐/升降需 Movable
		Comp->SetVisibility(false);
		return Comp;
	};
	// 4 套奶块/压板/石重锤（下标 = 压位号）：奶块坐模具托盘
	// 上，压板+石重锤压在其上并随进度缓降（RefreshVisual
	// 刷显隐/高度/颜色，构造只定初始形）。不在 ghost 布局表
	// 内（空架无奶，与实放一致）
	for (int32 Index = 0; Index < 4; ++Index)
	{
		UStaticMeshComponent* Curd =
			MakeDynamicMesh(FString::Printf(TEXT("CurdMesh%d"), Index));
		Curd->SetRelativeLocation(FVector(0.f, SlotOffsetY(Index), 86.f));
		Curd->SetRelativeScale3D(FVector(0.32f, 0.32f, 0.14f));
		CurdMeshes.Add(Curd);

		UStaticMeshComponent* Plate =
			MakeDynamicMesh(FString::Printf(TEXT("PressPlateMesh%d"), Index));
		Plate->SetRelativeLocation(FVector(0.f, SlotOffsetY(Index), 104.f));
		Plate->SetRelativeScale3D(FVector(0.36f, 0.36f, 0.05f));
		PressPlateMeshes.Add(Plate);

		UStaticMeshComponent* Weight =
			MakeDynamicMesh(FString::Printf(TEXT("StoneWeightMesh%d"), Index));
		Weight->SetRelativeLocation(FVector(0.f, SlotOffsetY(Index), 116.5f));
		Weight->SetRelativeScale3D(FVector(0.26f, 0.26f, 0.2f));
		StoneWeightMeshes.Add(Weight);
	}
	CurdTintMaterials.SetNum(CurdMeshes.Num());
	PressPlateTintMaterials.SetNum(PressPlateMeshes.Num());
	StoneWeightTintMaterials.SetNum(StoneWeightMeshes.Num());

	// 成品奶酪堆：架前地面深黄奶酪堆，有成品才显；不在 ghost
	// 布局表内（空架无成品，与实放一致）
	CheeseStackMesh = MakeDynamicMesh(TEXT("CheeseStackMesh"));
	CheeseStackMesh->SetRelativeLocation(FVector(80.f, 55.f, 9.f));
	CheeseStackMesh->SetRelativeScale3D(FVector(0.44f, 0.44f, 0.18f));

	HitBox = CreateDefaultSubobject<UBoxComponent>(TEXT("HitBox"));
	HitBox->SetupAttachment(RootComponent);
	// 架体约宽 220cm（Y，含棚顶）、高 195cm、深 130cm（含
	// 棚顶）：盒体罩住整架供射线命中与防穿架，不挡感染者/
	// 战斗射线（压制架不是掩体，与制盐盘同口径，只多挡
	// Pawn 防玩家站进架体）
	HitBox->InitBoxExtent(FVector(65.f, 110.f, 97.f));
	HitBox->SetRelativeLocation(FVector(0.f, 0.f, 97.f));
	HitBox->SetCollisionEnabled(ECollisionEnabled::QueryOnly);
	HitBox->SetCollisionObjectType(ECC_WorldStatic);
	HitBox->SetCollisionResponseToAllChannels(ECR_Ignore);
	HitBox->SetCollisionResponseToChannel(ECC_Visibility, ECR_Block);
	HitBox->SetCollisionResponseToChannel(ECC_Pawn, ECR_Block);
}

void ALDCheesePress::BeginPlay()
{
	Super::BeginPlay();
	if (CheesePressId.IsNone())
	{
		// 自建件/手工摆放没填 Id：按落点坐标派生（10cm 粒度，
		// 建造吸附 300cm 网格下同点叠放才会撞，见存档结构注释）
		const FVector Loc = GetActorLocation();
		CheesePressId = FName(*FString::Printf(TEXT("CheesePress_Built_%d_%d"),
			FMath::RoundToInt(Loc.X / 10.f), FMath::RoundToInt(Loc.Y / 10.f)));
	}
	// 新架空架起步（读档后以存档为准 ImportState 覆盖；存档
	// 接入说明见存档结构注释，接入前读档清零为已知缺口）。
	// 酸雨注入态不入档：注入开关回默认，集成方 BeginPlay 后
	// 重新注入（自查主角酸雨组件不依赖注入）。
	Slots.Reset();
	Slots.SetNum(FMath::Max(MaxSlots, 1));
	ReadyCheeseCount = 0;
	bAcidRainPaused = false;
	bAcidRainDetected = false;
	bPausedCached = false;
	bPendingNotified = false;
	EnsurePlaceholderVisuals();
	RefreshPausedCache(/*bBroadcast=*/false);
	RefreshVisual();
	RefreshTimer(); // 空架不启表，投奶后 TryLoadMilk 再启
}

void ALDCheesePress::EndPlay(const EEndPlayReason::Type EndPlayReason)
{
	GetWorldTimerManager().ClearTimer(PressTimer);
	Super::EndPlay(EndPlayReason);
}

bool ALDCheesePress::Interact(AActor* Interactor)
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
		return false; // 与制盐盘/晾晒架 Interact 同口径：距离校验在被交互方
	}
	RefreshPausedCache(/*bBroadcast=*/true); // 提示/分发前暂停状态对齐当刻
	RefreshVisual(); // 玩家已在跟前，奶块/压板立即对齐当前状态
	if (OnCheesePressInteractRequested.IsBound())
	{
		// 集成方按修理/取货/投奶优先级分发（见委托注释）；
		// 无可做动作时由集成方 Toast 说明（羊奶不足/压位全满
		// 等），本类不碰背包也无法判断玩家带了什么
		OnCheesePressInteractRequested.Broadcast(this, Who);
		return true;
	}
	// 无监听不做免费兜底：投奶/取货都要动背包（主角 Interact
	// 分支绑委托后正常玩法走不到这里）
	return false;
}

FText ALDCheesePress::GetStatusText() const
{
	// 优先级与集成方分发一致：破损修理 > 取货 > 满仓暂留 >
	// 酸雨暂停 > 压制中 > 投奶
	if (IsBroken())
	{
		return FText::Format(
			FText::FromString(TEXT("奶酪压制架破损，修理后继续压制（成品奶酪 x{0}）")),
			FText::AsNumber(ReadyCheeseCount));
	}
	if (ReadyCheeseCount > 0)
	{
		return FText::Format(
			FText::FromString(TEXT("取奶酪 x{0}")),
			FText::AsNumber(ReadyCheeseCount));
	}
	if (HasFinishedPending())
	{
		return FText::Format(
			FText::FromString(TEXT("奶酪已压成，成品仓满（{0}/{1}），先取奶酪腾仓")),
			FText::AsNumber(ReadyCheeseCount),
			FText::AsNumber(FMath::Max(ReadyCapacity, 1)));
	}
	const int32 Occupied = GetOccupiedSlots();
	if (Occupied > 0 && IsAcidRainPaused())
	{
		return FText::FromString(
			TEXT("酸雨暂停压制（进度保留，雨停继续；普通雨棚下照常压）"));
	}
	if (Occupied > 0)
	{
		float Fastest01 = 0.f;
		for (int32 Index = 0; Index < Slots.Num(); ++Index)
		{
			Fastest01 = FMath::Max(Fastest01, GetSlotProgress01(Index));
		}
		return FText::Format(
			FText::FromString(TEXT("压制奶酪中（{0}/{1} 压位，最快一块进度 {2}%）")),
			FText::AsNumber(Occupied),
			FText::AsNumber(FMath::Max(MaxSlots, 1)),
			FText::AsNumber(FMath::RoundToInt(Fastest01 * 100.f)));
	}
	return FText::Format(
		FText::FromString(TEXT("投羊奶压奶酪（每压位羊奶 x{0} 压奶酪 x{1}，约 {2} 秒，{3} 压位并行）")),
		FText::AsNumber(FMath::Max(MilkPerSlot, 1)),
		FText::AsNumber(FMath::Max(CheesePerSlot, 1)),
		FText::AsNumber(FMath::RoundToInt(
			FMath::Max(PressSecondsPerSlot, 1.f))),
		FText::AsNumber(FMath::Max(MaxSlots, 1)));
}

bool ALDCheesePress::CanLoadMilk(FString& OutReason) const
{
	OutReason.Reset();
	if (IsBroken())
	{
		OutReason = TEXT("奶酪压制架破损，先修理再投奶");
		return false;
	}
	if (GetFreeSlots() <= 0)
	{
		OutReason = HasFinishedPending()
			? TEXT("奶酪已压成但成品仓满，先取奶酪腾仓")
			: TEXT("压位全满，等这一批奶酪压成");
		return false;
	}
	// 满仓不吞料：成品仓余量装不下「在压压位产出 + 本压位
	// 产出」就不许投奶，先取奶酪腾仓（与制盐盘 CanAddWater
	// 同口径；压成暂留只作外部注货塞满时的兜底）
	const int32 YieldPerSlot = FMath::Max(CheesePerSlot, 1);
	const int32 Committed = ReadyCheeseCount
		+ GetOccupiedSlots() * YieldPerSlot;
	if (Committed + YieldPerSlot > FMath::Max(ReadyCapacity, 1))
	{
		OutReason = FString::Printf(
			TEXT("成品仓快满了（奶酪 %d/%d），先取奶酪腾仓再投奶"),
			ReadyCheeseCount, FMath::Max(ReadyCapacity, 1));
		return false;
	}
	return true;
}

bool ALDCheesePress::TryLoadMilk(AActor* Interactor)
{
	FString Reason;
	if (!CanLoadMilk(Reason))
	{
		return false; // 拒投不改状态，集成方退回已扣的羊奶
	}
	if (Slots.Num() < FMath::Max(MaxSlots, 1))
	{
		Slots.SetNum(FMath::Max(MaxSlots, 1));
	}
	for (FLDCheesePressSlotState& Slot : Slots)
	{
		if (!Slot.bOccupied)
		{
			Slot.bOccupied = true;
			Slot.ProgressSeconds = 0.f;
			break;
		}
	}
	bPendingNotified = false;
	RefreshPausedCache(/*bBroadcast=*/true);
	RefreshTimer();
	RefreshVisual();
	// 投奶动了背包与架内状态，标脏合并自动存（压制推进
	// 不标脏，口径见存档结构注释）
	ULDSaveSubsystem::MarkDirty(this);
	OnMilkLoaded.Broadcast(this, Interactor,
		FMath::Max(MilkPerSlot, 1), GetOccupiedSlots());
	OnCheesePressStateChanged.Broadcast(this);
	return true;
}

int32 ALDCheesePress::TryCollectCheese(int32 MaxUnits, AActor* Interactor)
{
	const int32 Taken = FMath::Min(FMath::Max(ReadyCheeseCount, 0),
		FMath::Max(MaxUnits, 0));
	if (Taken <= 0)
	{
		return 0; // 成品仓空/满包（容量 0）：不扣成品，剩余留架
	}
	ReadyCheeseCount -= Taken;
	CollectFinishedToReady(/*bBroadcast=*/true); // 腾仓后暂留的奶酪入仓
	RefreshTimer();
	RefreshVisual();
	ULDSaveSubsystem::MarkDirty(this);
	OnCheeseCollected.Broadcast(this, Interactor, Taken);
	OnCheesePressStateChanged.Broadcast(this);
	return Taken;
}

int32 ALDCheesePress::AddReadyCheese(int32 Units)
{
	if (Units <= 0)
	{
		return 0;
	}
	const int32 Before = ReadyCheeseCount;
	ReadyCheeseCount = FMath::Clamp(ReadyCheeseCount + Units, 0,
		FMath::Max(ReadyCapacity, 1));
	RefreshVisual();
	if (ReadyCheeseCount != Before)
	{
		OnCheesePressStateChanged.Broadcast(this);
	}
	return ReadyCheeseCount - Before;
}

void ALDCheesePress::SimulateSeconds(float Seconds, bool bIgnorePauses)
{
	const bool bPaused = bIgnorePauses
		? false : RefreshPausedCache(/*bBroadcast=*/true);
	const float Step = FMath::Max(CheckIntervalSeconds, 1.f);
	float Remaining = FMath::Max(Seconds, 0.f);
	int32 Guard = 0;
	while (Remaining > 0.f && Guard++ < 100000)
	{
		const float Dt = FMath::Min(Step, Remaining);
		StepPressing(Dt, bPaused);
		Remaining -= Dt;
		if (GetOccupiedSlots() <= 0 || bPaused)
		{
			break; // 空架/暂停，后续步进无事可做
		}
		// 全部压位都已压成（入仓或暂留）也无事可做
		bool bAnyPressing = false;
		for (const FLDCheesePressSlotState& Slot : Slots)
		{
			if (Slot.bOccupied
				&& Slot.ProgressSeconds < FMath::Max(PressSecondsPerSlot, 1.f))
			{
				bAnyPressing = true;
				break;
			}
		}
		if (!bAnyPressing)
		{
			break;
		}
	}
	RefreshTimer();
	RefreshVisual();
}

bool ALDCheesePress::RefreshPauseState()
{
	const bool bPaused = RefreshPausedCache(/*bBroadcast=*/true);
	RefreshTimer(); // 修理后有在压压位时保证跑表恢复推进
	RefreshVisual();
	return bPaused;
}

void ALDCheesePress::SetAcidRainPaused(bool bPaused)
{
	if (bAcidRainPaused == bPaused)
	{
		return;
	}
	bAcidRainPaused = bPaused;
	RefreshPausedCache(/*bBroadcast=*/true);
	RefreshTimer(); // 酸雨停后有在压压位时保证跑表恢复推进
	RefreshVisual();
}

int32 ALDCheesePress::GetOccupiedSlots() const
{
	int32 Count = 0;
	for (const FLDCheesePressSlotState& Slot : Slots)
	{
		if (Slot.bOccupied)
		{
			++Count;
		}
	}
	return Count;
}

int32 ALDCheesePress::GetFreeSlots() const
{
	return FMath::Max(FMath::Max(MaxSlots, 1) - GetOccupiedSlots(), 0);
}

bool ALDCheesePress::IsSlotOccupied(int32 SlotIndex) const
{
	return Slots.IsValidIndex(SlotIndex) && Slots[SlotIndex].bOccupied;
}

float ALDCheesePress::GetSlotProgress01(int32 SlotIndex) const
{
	if (!IsSlotOccupied(SlotIndex))
	{
		return 0.f;
	}
	return FMath::Clamp(Slots[SlotIndex].ProgressSeconds
		/ FMath::Max(PressSecondsPerSlot, 1.f), 0.f, 1.f);
}

bool ALDCheesePress::HasFinishedPending() const
{
	for (const FLDCheesePressSlotState& Slot : Slots)
	{
		if (Slot.bOccupied
			&& Slot.ProgressSeconds >= FMath::Max(PressSecondsPerSlot, 1.f))
		{
			return true;
		}
	}
	return false;
}

bool ALDCheesePress::IsBroken() const
{
	// 破损线同制盐盘/织布机口径：耐久 <= 上限 30% 停产。
	// MaxHealth 异常（<=0）时按未破损处理不锁死设施
	return MaxHealth > 0.f
		&& Health <= MaxHealth * FMath::Clamp(BrokenHealthFraction, 0.f, 1.f);
}

FString ALDCheesePress::GetDemolishBlockReason() const
{
	if (HasFinishedPending())
	{
		return TEXT("奶酪压制架里有压成的奶酪暂留，先取走再拆");
	}
	if (GetOccupiedSlots() > 0)
	{
		return TEXT("奶酪压制架里还有羊奶在压，先等压成取走再拆");
	}
	if (ReadyCheeseCount > 0)
	{
		return FString::Printf(
			TEXT("奶酪压制架成品仓还有奶酪 x%d，先取走再拆"),
			ReadyCheeseCount);
	}
	return FString();
}

FLDCheesePressSaveData ALDCheesePress::ExportState() const
{
	FLDCheesePressSaveData Data;
	Data.CheesePressId = CheesePressId;
	Data.Location = GetActorLocation();
	Data.Rotation = GetActorRotation();
	Data.Health = Health;
	Data.Slots.Reserve(Slots.Num());
	for (const FLDCheesePressSlotState& Slot : Slots)
	{
		FLDCheesePressSlotSaveData SlotData;
		SlotData.bOccupied = Slot.bOccupied;
		SlotData.ProgressSeconds = Slot.bOccupied
			? FMath::Max(Slot.ProgressSeconds, 0.f) : 0.f;
		Data.Slots.Add(SlotData);
	}
	Data.ReadyCheeseCount = ReadyCheeseCount;
	return Data;
}

void ALDCheesePress::ImportState(const FLDCheesePressSaveData& Data)
{
	// CheesePressId 以本架配置/派生为准不被存档覆盖；
	// Location/Rotation 不传送（落点以建造重生/关卡为准，
	// 同制盐盘口径），只校验偏差：存档落点与本架相距超一格
	//（300cm 建造网格）多半是对错号/关卡改版，记日志供排
	// 查，状态照常恢复不丢物；Health >=0 才钳制恢复
	//（-1 未记录不覆盖）
	if (!Data.Location.IsNearlyZero()
		&& FVector::Dist2D(Data.Location, GetActorLocation()) > 300.f)
	{
		UE_LOG(LogLDCheesePress, Warning,
			TEXT("CheesePress %s ImportState location deviation %.0fcm (save %s, actor %s), state applied without teleport"),
			*CheesePressId.ToString(),
			FVector::Dist2D(Data.Location, GetActorLocation()),
			*Data.Location.ToString(), *GetActorLocation().ToString());
	}
	if (Data.Health >= 0.f)
	{
		Health = FMath::Clamp(Data.Health, 0.f, FMath::Max(MaxHealth, 1.f));
	}
	Slots.Reset();
	Slots.SetNum(FMath::Max(MaxSlots, 1));
	const int32 Count = FMath::Min(Data.Slots.Num(), Slots.Num());
	for (int32 Index = 0; Index < Count; ++Index)
	{
		Slots[Index].bOccupied = Data.Slots[Index].bOccupied;
		Slots[Index].ProgressSeconds = Slots[Index].bOccupied
			? FMath::Clamp(Data.Slots[Index].ProgressSeconds, 0.f,
				FMath::Max(PressSecondsPerSlot, 1.f))
			: 0.f;
	}
	ReadyCheeseCount = FMath::Clamp(Data.ReadyCheeseCount, 0,
		FMath::Max(ReadyCapacity, 1));
	bPendingNotified = false;
	// 直接落状态不广播事件：读档恢复不该被任务/UI 误报成
	// 新事件（同制盐盘 ImportState 口径），也不标脏。存档
	// 里压成暂留且仓有空位（正常流程不会出现）静默入仓。
	CollectFinishedToReady(/*bBroadcast=*/false);
	RefreshPausedCache(/*bBroadcast=*/false);
	RefreshTimer();
	RefreshVisual();
}

bool ALDCheesePress::RefreshPausedCache(bool bBroadcast)
{
	// 酸雨自查：查主角酸雨组件（酸雨未必伴随普通雨，且本
	// 设施普通雨不停、只认酸雨）；找不到主角/组件按无酸雨
	// 处理，不锁死设施。与集成注入开关取或。
	bAcidRainDetected = false;
	if (APawn* Pawn = UGameplayStatics::GetPlayerPawn(this, 0))
	{
		if (const ULDAcidRainComponent* AcidRain =
			Pawn->FindComponentByClass<ULDAcidRainComponent>())
		{
			bAcidRainDetected = AcidRain->IsAcidRaining();
		}
	}
	// 暂停源：酸雨（注入或自查）或破损停产。普通雨不暂停
	//（棚下作业）；满仓暂留不算暂停（已压成待入仓）
	const bool bPaused = IsAcidRainPaused() || IsBroken();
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

int32 ALDCheesePress::CollectFinishedToReady(bool bBroadcast)
{
	const int32 YieldPerSlot = FMath::Max(CheesePerSlot, 1);
	int32 Collected = 0;
	for (FLDCheesePressSlotState& Slot : Slots)
	{
		if (!Slot.bOccupied
			|| Slot.ProgressSeconds < FMath::Max(PressSecondsPerSlot, 1.f))
		{
			continue;
		}
		if (GetFreeReadyCapacity() < YieldPerSlot)
		{
			continue; // 成品仓满：压成的奶酪暂留压位，不溢出不吞成品
		}
		ReadyCheeseCount += YieldPerSlot;
		Slot.bOccupied = false;
		Slot.ProgressSeconds = 0.f;
		Collected += YieldPerSlot;
		if (bBroadcast)
		{
			OnCheeseFinished.Broadcast(this, ReadyCheeseCount);
		}
	}
	if (Collected > 0)
	{
		bPendingNotified = false;
		if (bBroadcast)
		{
			OnCheesePressStateChanged.Broadcast(this);
		}
	}
	return Collected;
}

void ALDCheesePress::PressCheck()
{
	const bool bPaused = RefreshPausedCache(/*bBroadcast=*/true);
	StepPressing(FMath::Max(CheckIntervalSeconds, 1.f), bPaused);
	RefreshTimer(); // 无在压压位即停表，回到零轮询
	// 视觉距离裁剪：远处只推进数值不刷奶块/压板（压制照
	// 常，见类注释）；玩家靠近后下一拍补刷，交互时另有强刷
	if (APawn* Pawn = UGameplayStatics::GetPlayerPawn(this, 0))
	{
		if (FVector::Dist2D(Pawn->GetActorLocation(), GetActorLocation())
			<= VisualCullDistance)
		{
			RefreshVisual();
		}
	}
}

void ALDCheesePress::StepPressing(float DeltaSeconds, bool bPaused)
{
	if (DeltaSeconds <= 0.f || GetOccupiedSlots() <= 0)
	{
		return;
	}
	// 先入仓此前暂留的奶酪（成品仓腾出后暂停期也能入仓，
	// 入仓不算压制进度，暂停不挡）
	CollectFinishedToReady(/*bBroadcast=*/true);
	if (bPaused)
	{
		return; // 酸雨/破损暂停：进度保留、不吞奶，恢复后继续
	}
	for (FLDCheesePressSlotState& Slot : Slots)
	{
		if (Slot.bOccupied)
		{
			Slot.ProgressSeconds = FMath::Min(
				Slot.ProgressSeconds + DeltaSeconds,
				FMath::Max(PressSecondsPerSlot, 1.f));
		}
	}
	// 只广播不标脏：一块压成标脏会让自动存周期写盘，架内
	// 状态靠下一次存档捕获当刻值（见存档注释）。仓满入不了
	// 仓时压成件暂留压位，只在进入暂留那刻广播一次状态
	// 变化，之后停表等取货腾仓（RefreshTimer 处理停表）。
	CollectFinishedToReady(/*bBroadcast=*/true);
	if (HasFinishedPending() && !bPendingNotified)
	{
		bPendingNotified = true;
		OnCheesePressStateChanged.Broadcast(this);
	}
}

void ALDCheesePress::RefreshTimer()
{
	UWorld* World = GetWorld();
	if (!World)
	{
		return;
	}
	FTimerManager& Timers = World->GetTimerManager();
	bool bAnyPressing = false;
	for (const FLDCheesePressSlotState& Slot : Slots)
	{
		if (Slot.bOccupied
			&& Slot.ProgressSeconds < FMath::Max(PressSecondsPerSlot, 1.f))
		{
			bAnyPressing = true;
			break;
		}
	}
	if (!bAnyPressing)
	{
		// 空架停表零轮询；全部压成暂留也停表（入仓只可能由
		// 取货腾仓触发，TryCollectCheese 同步 Collect，不靠轮询）
		Timers.ClearTimer(PressTimer);
	}
	else if (!Timers.IsTimerActive(PressTimer))
	{
		const float Interval = FMath::Max(CheckIntervalSeconds, 1.f);
		// 首拍随机错峰：多座压制架不与制盐盘/晾晒架同帧齐跳。
		// 暂停期间保持跑表：查酸雨停/修理恢复（bAcidRainPaused
		// 直接写属性也能被下一拍发现）
		Timers.SetTimer(PressTimer, this,
			&ALDCheesePress::PressCheck, Interval, /*bLoop=*/true,
			/*FirstDelay=*/FMath::FRandRange(0.1f, Interval));
	}
}

void ALDCheesePress::EnsurePlaceholderVisuals()
{
	// 引擎内置 Cube（100cm 边长，与制盐盘占位同口径）：
	// 正式网格未导入/未指定时仍有实体+末世染色，不隐形
	// 不白膜。加载失败静默（压制架数值照常运转）。
	UStaticMesh* Cube = LoadObject<UStaticMesh>(
		nullptr, TEXT("/Engine/BasicShapes/Cube.Cube"));
	if (!Cube)
	{
		return;
	}
	// 压床：蓝图已指定正式网格不动；否则占位 Cube+深木褐
	// 染色（非白兜底；BeginPlay 先于建造组件占位盒检查，
	// HasMesh 为真不会被通用占位盒覆盖，同制盐盘口径）
	if (Mesh && !Mesh->GetStaticMesh())
	{
		Mesh->SetStaticMesh(Cube);
		ApplyPlaceholderTint(BaseTintMaterial, Mesh, BedColor());
	}
	// 拼装件与布局表同序（PressBed 已落 Mesh 跳过）：按件名
	// 染色，蓝图已给组件指定网格时不覆盖
	int32 AssemblyIndex = 0;
	for (const FLDPreviewPartLayout& Layout : GetPlaceholderPartLayouts())
	{
		if (Layout.PartName == FName(TEXT("PressBed")))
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
	for (int32 Index = 0; Index < CurdMeshes.Num(); ++Index)
	{
		if (CurdMeshes[Index] && !CurdMeshes[Index]->GetStaticMesh())
		{
			CurdMeshes[Index]->SetStaticMesh(Cube);
		}
		if (PressPlateMeshes.IsValidIndex(Index)
			&& PressPlateMeshes[Index]
			&& !PressPlateMeshes[Index]->GetStaticMesh())
		{
			PressPlateMeshes[Index]->SetStaticMesh(Cube);
			ApplyPlaceholderTint(PressPlateTintMaterials[Index],
				PressPlateMeshes[Index], PressPlateColor());
		}
		if (StoneWeightMeshes.IsValidIndex(Index)
			&& StoneWeightMeshes[Index]
			&& !StoneWeightMeshes[Index]->GetStaticMesh())
		{
			StoneWeightMeshes[Index]->SetStaticMesh(Cube);
			ApplyPlaceholderTint(StoneWeightTintMaterials[Index],
				StoneWeightMeshes[Index], StoneWeightColor());
		}
	}
	if (CheeseStackMesh && !CheeseStackMesh->GetStaticMesh())
	{
		CheeseStackMesh->SetStaticMesh(Cube);
		ApplyPlaceholderTint(StackTintMaterial,
			CheeseStackMesh, CheeseStackColor());
	}
}

void ALDCheesePress::RefreshVisual()
{
	const bool bPaused = IsPaused();
	for (int32 Index = 0; Index < CurdMeshes.Num(); ++Index)
	{
		const bool bOccupied = IsSlotOccupied(Index);
		const float Progress01 = GetSlotProgress01(Index);
		if (CurdMeshes[Index])
		{
			// 奶块：占用时显示，颜色随进度由乳白转深黄；压成
			// 暂留整块深黄，破损/酸雨暂停转灰提示停工
			CurdMeshes[Index]->SetVisibility(bOccupied);
			if (bOccupied)
			{
				FLinearColor Color;
				if (Progress01 >= 1.f)
				{
					Color = CheeseDoneColor();
				}
				else if (bPaused)
				{
					Color = PausedCurdColor();
				}
				else
				{
					const FLinearColor Fresh = FreshCurdColor();
					const FLinearColor Done = CheeseDoneColor();
					Color = FLinearColor(
						FMath::Lerp(Fresh.R, Done.R, Progress01),
						FMath::Lerp(Fresh.G, Done.G, Progress01),
						FMath::Lerp(Fresh.B, Done.B, Progress01));
				}
				ApplyPlaceholderTint(CurdTintMaterials[Index],
					CurdMeshes[Index], Color);
			}
		}
		// 压板+石重锤：占用时显示，压板随进度缓降约 8cm
		//（压实感），石重锤坐在压板上同升降
		const float PlateZ = 104.f - 8.f * Progress01;
		if (PressPlateMeshes.IsValidIndex(Index) && PressPlateMeshes[Index])
		{
			PressPlateMeshes[Index]->SetVisibility(bOccupied);
			if (bOccupied)
			{
				FVector Loc = PressPlateMeshes[Index]->GetRelativeLocation();
				Loc.Z = PlateZ;
				PressPlateMeshes[Index]->SetRelativeLocation(Loc);
			}
		}
		if (StoneWeightMeshes.IsValidIndex(Index) && StoneWeightMeshes[Index])
		{
			StoneWeightMeshes[Index]->SetVisibility(bOccupied);
			if (bOccupied)
			{
				FVector Loc = StoneWeightMeshes[Index]->GetRelativeLocation();
				Loc.Z = PlateZ + 12.5f;
				StoneWeightMeshes[Index]->SetRelativeLocation(Loc);
			}
		}
	}
	if (CheeseStackMesh)
	{
		// 成品堆随成品仓显隐，堆高随份数略增（封顶防穿床）
		const bool bShowStack = ReadyCheeseCount > 0;
		CheeseStackMesh->SetVisibility(bShowStack);
		if (bShowStack)
		{
			const float ScaleZ = 0.12f
				+ 0.02f * static_cast<float>(FMath::Min(ReadyCheeseCount, 8));
			CheeseStackMesh->SetRelativeScale3D(
				FVector(0.44f, 0.44f, ScaleZ));
			FVector Loc = CheeseStackMesh->GetRelativeLocation();
			Loc.Z = ScaleZ * 50.f;
			CheeseStackMesh->SetRelativeLocation(Loc);
		}
	}
}

void ALDCheesePress::ApplyPlaceholderTint(UMaterialInstanceDynamic*& Mid,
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
		// （与制盐盘占位色同口径）
		Mid->SetVectorParameterValue(TEXT("Color"), Color);
		Mid->SetVectorParameterValue(TEXT("BaseColor"), Color);
		Mid->SetVectorParameterValue(TEXT("Tint"), Color);
	}
}

#include "World/LDMill.h"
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

DEFINE_LOG_CATEGORY_STATIC(LogLDMill, Log, All);

namespace
{
// 占位拼装色（灰黄低饱和末世色，磨体绝不白膜；只有麦堆用
// 麦黄、面粉堆用灰白粉色。FColor 为 sRGB，构造 FLinearColor
// 时转线性，与奶酪压制架占位色同口径）。正式磨台网格不染色，
// 拼装件是常驻件恒染色。
FLinearColor BaseColor() { return FLinearColor(FColor(112, 102, 86)); }      // 磨台石灰黄（非白兜底）
FLinearColor PostColor() { return FLinearColor(FColor(104, 84, 58)); }       // 立柱木架
FLinearColor RailColor() { return FLinearColor(FColor(118, 96, 66)); }       // 横档/托条
FLinearColor RoofColor() { return FLinearColor(FColor(110, 92, 64)); }       // 棚顶风化木板
FLinearColor LowerStoneColor() { return FLinearColor(FColor(122, 114, 100)); } // 下磨盘石
FLinearColor UpperStoneColor() { return FLinearColor(FColor(130, 120, 104)); } // 上磨盘石（略浅区分转动件）
FLinearColor HopperColor() { return FLinearColor(FColor(96, 76, 52)); }      // 料斗木
FLinearColor StoneFootColor() { return FLinearColor(FColor(118, 110, 96)); } // 石墩灰黄
FLinearColor WheatPileColor() { return FLinearColor(FColor(186, 158, 96)); } // 麦堆麦黄低饱和
FLinearColor PausedWheatColor() { return FLinearColor(FColor(150, 138, 112)); } // 破损/酸雨暂停灰麦堆
FLinearColor FlourStackColor() { return FLinearColor(FColor(208, 198, 176)); } // 面粉堆灰白粉

// 布局表件名 -> 占位色（本体染色用；ghost 统一套绿/红材质不
// 读此表）。未知件名回退磨台色不崩。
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
	if (Name.StartsWith(TEXT("LowerStone")))
	{
		return LowerStoneColor();
	}
	if (Name.StartsWith(TEXT("Hopper")))
	{
		return HopperColor();
	}
	if (Name.StartsWith(TEXT("StoneFoot")))
	{
		return StoneFootColor();
	}
	return BaseColor();
}
} // namespace

TArray<FLDItemAmount> ALDMill::BuildCosts()
{
	// 石头做上下磨盘与磨台、木板做架体/料斗/棚顶、废铁做转轴
	// 箍件与摇柄；造价中档加工设施（重于奶酪压制架、轻于玻璃
	// 工坊）。Id 实查物品表（Systems/LDItemTypes.cpp）：Stone
	// 石头、Plank 木板、Scrap 废铁均存在；Wheat 小麦 / Flour
	// 面粉 / Bread 面包为新物品由主线登记（实查物品表无任何
	// 谷物类物品），本类只引用 FName("Wheat")/FName("Flour")
	// 投料产出（见 WheatItemId/FlourItemId）。
	return { FLDItemAmount(TEXT("Stone"), 8),
		FLDItemAmount(TEXT("Plank"), 4),
		FLDItemAmount(TEXT("Scrap"), 2) };
}

const TArray<FLDPreviewPartLayout>& ALDMill::GetPlaceholderPartLayouts()
{
	// 静态表只建一次：本体构造与建造 ghost 共用。正面朝 +X
	// （面粉堆在 +X 侧地面）：石磨台居中（台面高约 70cm，站着
	// 投麦取粉顺手）、下磨盘坐台面上、料斗架在磨盘上方偏后、
	// 四立柱撑起斜棚顶（棚下作业、普通雨不停的视觉依据，棚顶
	// 高约 190cm）、柱脚石墩。Cube 100cm 边长缩放口径。
	// MillBase 为磨台，本体走继承的 Mesh 组件（见构造），ghost
	// 按整表拼池内件形状一致。上磨盘/麦堆/面粉堆不在表内（空磨
	// 无麦无粉，与实放一致）。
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
		// 磨台约 110x110x70cm，台心高 35cm（台面约 70cm）
		Add(TEXT("MillBase"), FVector(0.f, 0.f, 35.f),
			FVector(1.1f, 1.1f, 0.7f));
		// 台面托条两根约 100x8x8cm（沿 X，托住下磨盘防晃）
		Add(TEXT("SlatLeft"), FVector(0.f, -42.f, 72.f),
			FVector(1.0f, 0.08f, 0.08f));
		Add(TEXT("SlatRight"), FVector(0.f, 42.f, 72.f),
			FVector(1.0f, 0.08f, 0.08f));
		// 下磨盘约 84x84x12cm，盘心高 82cm（坐台面上，上磨盘
		// 动态件压其上，见构造 UpperStoneMesh）
		Add(TEXT("LowerStone"), FVector(0.f, 0.f, 82.f),
			FVector(0.84f, 0.84f, 0.12f));
		// 料斗框约 44x44x36cm，斗心高 138cm 偏后（-X 侧，麦从
		// 斗底漏入磨盘中心；麦堆动态件坐在斗内）
		Add(TEXT("HopperBox"), FVector(-18.f, 0.f, 138.f),
			FVector(0.44f, 0.44f, 0.36f));
		// 料斗支架两根约 6x6x44cm（沿 Z，撑住料斗框）
		Add(TEXT("HopperLegLeft"), FVector(-18.f, -26.f, 98.f),
			FVector(0.06f, 0.06f, 0.44f));
		Add(TEXT("HopperLegRight"), FVector(-18.f, 26.f, 98.f),
			FVector(0.06f, 0.06f, 0.44f));
		// 四立柱约 10x10x180cm，柱心高 90cm（撑棚顶）
		Add(TEXT("PostFrontLeft"), FVector(52.f, -62.f, 90.f),
			FVector(0.1f, 0.1f, 1.8f));
		Add(TEXT("PostFrontRight"), FVector(52.f, 62.f, 90.f),
			FVector(0.1f, 0.1f, 1.8f));
		Add(TEXT("PostBackLeft"), FVector(-52.f, -62.f, 90.f),
			FVector(0.1f, 0.1f, 1.8f));
		Add(TEXT("PostBackRight"), FVector(-52.f, 62.f, 90.f),
			FVector(0.1f, 0.1f, 1.8f));
		// 长横档两根约 8x124x8cm（沿 Y，连前后柱防晃）
		Add(TEXT("RailFront"), FVector(52.f, 0.f, 35.f),
			FVector(0.08f, 1.24f, 0.08f));
		Add(TEXT("RailBack"), FVector(-52.f, 0.f, 35.f),
			FVector(0.08f, 1.24f, 0.08f));
		// 短横档两根约 104x8x8cm（沿 X，连左右柱）
		Add(TEXT("RailLeft"), FVector(0.f, -62.f, 35.f),
			FVector(1.04f, 0.08f, 0.08f));
		Add(TEXT("RailRight"), FVector(0.f, 62.f, 35.f),
			FVector(1.04f, 0.08f, 0.08f));
		// 棚顶横梁约 8x150x8cm（沿 Y，托棚顶板）
		Add(TEXT("RidgeBeam"), FVector(0.f, 0.f, 182.f),
			FVector(0.08f, 1.5f, 0.08f));
		// 斜棚顶约 150x170x6cm，顶心高 188cm、倾斜排水（棚下
		// 作业：普通雨不停、只有酸雨暂停，见类注释）
		Add(TEXT("RoofSlab"), FVector(0.f, 0.f, 188.f),
			FVector(1.5f, 1.7f, 0.06f), FRotator(10.f, 0.f, 0.f));
		// 柱脚石墩四块约 24x24x10cm（配重防风掀棚）
		Add(TEXT("StoneFootFrontLeft"), FVector(52.f, -62.f, 5.f),
			FVector(0.24f, 0.24f, 0.1f));
		Add(TEXT("StoneFootFrontRight"), FVector(52.f, 62.f, 5.f),
			FVector(0.24f, 0.24f, 0.1f));
		Add(TEXT("StoneFootBackLeft"), FVector(-52.f, -62.f, 5.f),
			FVector(0.24f, 0.24f, 0.1f));
		Add(TEXT("StoneFootBackRight"), FVector(-52.f, 62.f, 5.f),
			FVector(0.24f, 0.24f, 0.1f));
		return Table;
	}();
	return Layouts;
}

ALDMill::ALDMill()
{
	PrimaryActorTick.bCanEverTick = false; // 手机架构：低频定时器，不开 Tick

	// 旧单资源放置路径（ALDBuildPiece::TryPlace）的造价兜底；
	// 正式造价建议 BuildCosts()（石头+木板+废铁），集成方登记建造表
	CostResource = TEXT("Stone");
	CostAmount = 8;
	MaxHealth = SuggestedMaxHealth;
	Health = MaxHealth;

	// 磨台走继承的 Mesh 组件（建造 ghost 预览/占位盒口径与之
	// 对齐）；本类无碰撞，交互与防穿靠 HitBox（同奶酪压制架口径：
	// 正式网格简单碰撞不可靠，不靠它挡射线）
	if (Mesh)
	{
		Mesh->SetCollisionEnabled(ECollisionEnabled::NoCollision);
		Mesh->SetCastShadow(false); // 默认均衡档阴影预算留给建筑/角色
	}

	// 拼装件走共享布局表（与建造 ghost 实形同表，见
	// GetPlaceholderPartLayouts）：MillBase 落到继承的 Mesh
	// （位置/缩放按布局表），其余进 AssemblyParts。蓝图指定正式
	// 磨台网格时 BeginPlay 不覆盖 Mesh。
	for (const FLDPreviewPartLayout& Layout : GetPlaceholderPartLayouts())
	{
		if (Layout.PartName == FName(TEXT("MillBase")))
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
		Comp->SetMobility(EComponentMobility::Movable); // 显隐/转动需 Movable
		Comp->SetVisibility(false);
		return Comp;
	};
	// 上磨盘约 76x76x12cm，压在下磨盘上（盘心高 94cm），随本批
	// 占用显隐、随进度步进转动（RefreshVisual 刷转角）。不在
	// ghost 布局表内（空磨无本批，与实放一致）
	UpperStoneMesh = MakeDynamicMesh(TEXT("UpperStoneMesh"));
	UpperStoneMesh->SetRelativeLocation(FVector(0.f, 0.f, 94.f));
	UpperStoneMesh->SetRelativeScale3D(FVector(0.76f, 0.76f, 0.12f));
	// 料斗麦堆：坐在料斗框内，料斗排队非空时显示、堆高随份数略增
	WheatPileMesh = MakeDynamicMesh(TEXT("WheatPileMesh"));
	WheatPileMesh->SetRelativeLocation(FVector(-18.f, 0.f, 150.f));
	WheatPileMesh->SetRelativeScale3D(FVector(0.36f, 0.36f, 0.12f));
	// 面粉堆：磨前地面灰白粉堆，有面粉才显；不在 ghost 布局表内
	FlourStackMesh = MakeDynamicMesh(TEXT("FlourStackMesh"));
	FlourStackMesh->SetRelativeLocation(FVector(88.f, 40.f, 9.f));
	FlourStackMesh->SetRelativeScale3D(FVector(0.44f, 0.44f, 0.18f));

	HitBox = CreateDefaultSubobject<UBoxComponent>(TEXT("HitBox"));
	HitBox->SetupAttachment(RootComponent);
	// 磨体约宽 170cm（Y，含棚顶）、高 195cm、深 150cm（含棚顶）：
	// 盒体罩住整磨供射线命中与防穿磨，不挡感染者/战斗射线（磨坊
	// 不是掩体，与奶酪压制架同口径，只多挡 Pawn 防玩家站进磨体）
	HitBox->InitBoxExtent(FVector(75.f, 85.f, 97.f));
	HitBox->SetRelativeLocation(FVector(0.f, 0.f, 97.f));
	HitBox->SetCollisionEnabled(ECollisionEnabled::QueryOnly);
	HitBox->SetCollisionObjectType(ECC_WorldStatic);
	HitBox->SetCollisionResponseToAllChannels(ECR_Ignore);
	HitBox->SetCollisionResponseToChannel(ECC_Visibility, ECR_Block);
	HitBox->SetCollisionResponseToChannel(ECC_Pawn, ECR_Block);
}

void ALDMill::BeginPlay()
{
	Super::BeginPlay();
	if (MillId.IsNone())
	{
		// 自建件/手工摆放没填 Id：按落点坐标派生（10cm 粒度，
		// 建造吸附 300cm 网格下同点叠放才会撞，见存档结构注释）
		const FVector Loc = GetActorLocation();
		MillId = FName(*FString::Printf(TEXT("Mill_Built_%d_%d"),
			FMath::RoundToInt(Loc.X / 10.f), FMath::RoundToInt(Loc.Y / 10.f)));
	}
	// 新磨空磨起步（读档后以存档为准 ImportState 覆盖；存档
	// 接入说明见存档结构注释，接入前读档清零为已知缺口）。
	// 酸雨注入态不入档：注入开关回默认，集成方 BeginPlay 后
	// 重新注入（自查主角酸雨组件不依赖注入）。
	HopperWheatCount = 0;
	bHasCurrentBatch = false;
	CurrentProgressSeconds = 0.f;
	ReadyFlourCount = 0;
	bAcidRainPaused = false;
	bAcidRainDetected = false;
	bPausedCached = false;
	bPendingNotified = false;
	EnsurePlaceholderVisuals();
	RefreshPausedCache(/*bBroadcast=*/false);
	RefreshVisual();
	RefreshTimer(); // 空磨不启表，投麦后 TryLoadWheat 再启
}

void ALDMill::EndPlay(const EEndPlayReason::Type EndPlayReason)
{
	GetWorldTimerManager().ClearTimer(MillTimer);
	Super::EndPlay(EndPlayReason);
}

bool ALDMill::Interact(AActor* Interactor)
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
		return false; // 与奶酪压制架 Interact 同口径：距离校验在被交互方
	}
	RefreshPausedCache(/*bBroadcast=*/true); // 提示/分发前暂停状态对齐当刻
	RefreshVisual(); // 玩家已在跟前，上磨盘/麦堆立即对齐当前状态
	if (OnMillInteractRequested.IsBound())
	{
		// 集成方按修理/取货/投麦优先级分发（见委托注释）；无可做
		// 动作时由集成方 Toast 说明（小麦不足/料斗满/面粉仓将满
		// 等），本类不碰背包也无法判断玩家带了什么
		OnMillInteractRequested.Broadcast(this, Who);
		return true;
	}
	// 无监听不做免费兜底：投麦/取粉都要动背包（主角 Interact
	// 分支绑委托后正常玩法走不到这里）
	return false;
}

FText ALDMill::GetStatusText() const
{
	// 优先级与集成方分发一致：破损修理 > 取货 > 满仓暂留 >
	// 酸雨暂停 > 研磨中 > 投麦
	if (IsBroken())
	{
		return FText::Format(
			FText::FromString(TEXT("石磨磨坊破损，修理后继续磨粉（面粉 x{0}）")),
			FText::AsNumber(ReadyFlourCount));
	}
	if (ReadyFlourCount > 0)
	{
		return FText::Format(
			FText::FromString(TEXT("取面粉 x{0}")),
			FText::AsNumber(ReadyFlourCount));
	}
	if (HasFinishedPending())
	{
		return FText::Format(
			FText::FromString(TEXT("面粉已磨成，面粉仓满（{0}/{1}），先取面粉腾仓")),
			FText::AsNumber(ReadyFlourCount),
			FText::AsNumber(FMath::Max(ReadyCapacity, 1)));
	}
	if (bHasCurrentBatch && IsAcidRainPaused())
	{
		return FText::FromString(
			TEXT("酸雨暂停磨粉（进度保留，雨停继续；普通雨棚下照常磨）"));
	}
	if (bHasCurrentBatch || HopperWheatCount > 0)
	{
		return FText::Format(
			FText::FromString(TEXT("磨粉中（本批进度 {0}%，料斗排队小麦 x{1}）")),
			FText::AsNumber(FMath::RoundToInt(GetCurrentProgress01() * 100.f)),
			FText::AsNumber(HopperWheatCount));
	}
	return FText::Format(
		FText::FromString(TEXT("投小麦磨粉（每批小麦 x{0} 磨面粉 x{1}，约 {2} 秒/批，料斗可排队 x{3}）")),
		FText::AsNumber(FMath::Max(WheatPerBatch, 1)),
		FText::AsNumber(FMath::Max(FlourPerBatch, 1)),
		FText::AsNumber(FMath::RoundToInt(
			FMath::Max(MillSecondsPerBatch, 1.f))),
		FText::AsNumber(FMath::Max(HopperCapacity, 1)));
}

int32 ALDMill::GetMaxLoadableWheat() const
{
	if (IsBroken())
	{
		return 0;
	}
	const int32 PerBatch = FMath::Max(WheatPerBatch, 1);
	const int32 YieldPerBatch = FMath::Max(FlourPerBatch, 1);
	// 约束一：料斗余量（排队上限）
	const int32 HopperFree = FMath::Max(
		FMath::Max(HopperCapacity, 1) - HopperWheatCount, 0);
	// 约束二：面粉仓产出预留——仓内已有 + 在磨本批产出 + 料斗
	// 排队产出已占用仓位，剩余仓位还能接几批（满仓不吞料）
	const int32 CommittedFlour = ReadyFlourCount
		+ (bHasCurrentBatch ? YieldPerBatch : 0)
		+ (HopperWheatCount / PerBatch) * YieldPerBatch;
	const int32 FreeBatches = FMath::Max(
		(FMath::Max(ReadyCapacity, 1) - CommittedFlour) / YieldPerBatch, 0);
	const int32 Loadable = FMath::Min(HopperFree, FreeBatches * PerBatch);
	// 向下取整批（奇数份小麦磨不完一批不装，防料斗留单份死等）
	return (Loadable / PerBatch) * PerBatch;
}

bool ALDMill::CanLoadWheat(FString& OutReason) const
{
	OutReason.Reset();
	if (IsBroken())
	{
		OutReason = TEXT("石磨磨坊破损，先修理再投麦");
		return false;
	}
	if (GetMaxLoadableWheat() < FMath::Max(WheatPerBatch, 1))
	{
		// 分因提示：料斗满 vs 面粉仓预留满（同奶酪压制架 CanLoadMilk
		// 给中文原因口径）
		OutReason = (HopperWheatCount >= FMath::Max(HopperCapacity, 1))
			? TEXT("料斗满了，等这一斗小麦磨完")
			: FString::Printf(
				TEXT("面粉仓快满了（面粉 %d/%d），先取面粉腾仓再投麦"),
				ReadyFlourCount, FMath::Max(ReadyCapacity, 1));
		return false;
	}
	return true;
}

int32 ALDMill::TryLoadWheat(int32 Units, AActor* Interactor)
{
	const int32 PerBatch = FMath::Max(WheatPerBatch, 1);
	const int32 Loaded = FMath::Min(FMath::Max(Units, 0),
		GetMaxLoadableWheat());
	const int32 LoadedWholeBatches = (Loaded / PerBatch) * PerBatch;
	if (LoadedWholeBatches <= 0)
	{
		return 0; // 拒投不改状态，集成方退回已扣的小麦
	}
	HopperWheatCount += LoadedWholeBatches;
	bPendingNotified = false;
	RefreshPausedCache(/*bBroadcast=*/true);
	// 磨盘空闲立即开磨第一批（暂停中也先占盘，进度等恢复后涨）
	TryStartNextBatch();
	RefreshTimer();
	RefreshVisual();
	// 投麦动了背包与磨内状态，标脏合并自动存（研磨推进不标脏，
	// 口径见存档结构注释）
	ULDSaveSubsystem::MarkDirty(this);
	OnWheatLoaded.Broadcast(this, Interactor,
		LoadedWholeBatches, HopperWheatCount);
	OnMillStateChanged.Broadcast(this);
	return LoadedWholeBatches;
}

int32 ALDMill::TryCollectFlour(int32 MaxUnits, AActor* Interactor)
{
	const int32 Taken = FMath::Min(FMath::Max(ReadyFlourCount, 0),
		FMath::Max(MaxUnits, 0));
	if (Taken <= 0)
	{
		return 0; // 面粉仓空/满包（容量 0）：不扣面粉，剩余留磨
	}
	ReadyFlourCount -= Taken;
	CollectFinishedToReady(/*bBroadcast=*/true); // 腾仓后暂留的面粉入仓
	TryStartNextBatch(); // 入仓后磨盘空闲则续磨下一批
	RefreshTimer();
	RefreshVisual();
	ULDSaveSubsystem::MarkDirty(this);
	OnFlourCollected.Broadcast(this, Interactor, Taken);
	OnMillStateChanged.Broadcast(this);
	return Taken;
}

int32 ALDMill::AddReadyFlour(int32 Units)
{
	if (Units <= 0)
	{
		return 0;
	}
	const int32 Before = ReadyFlourCount;
	ReadyFlourCount = FMath::Clamp(ReadyFlourCount + Units, 0,
		FMath::Max(ReadyCapacity, 1));
	RefreshVisual();
	if (ReadyFlourCount != Before)
	{
		OnMillStateChanged.Broadcast(this);
	}
	return ReadyFlourCount - Before;
}

void ALDMill::SimulateSeconds(float Seconds, bool bIgnorePauses)
{
	const bool bPaused = bIgnorePauses
		? false : RefreshPausedCache(/*bBroadcast=*/true);
	const float Step = FMath::Max(CheckIntervalSeconds, 1.f);
	float Remaining = FMath::Max(Seconds, 0.f);
	int32 Guard = 0;
	while (Remaining > 0.f && Guard++ < 100000)
	{
		const float Dt = FMath::Min(Step, Remaining);
		StepMilling(Dt, bPaused);
		Remaining -= Dt;
		if (bPaused || HasFinishedPending())
		{
			break; // 暂停/满仓暂留，后续步进无事可做
		}
		if (!bHasCurrentBatch && HopperWheatCount < FMath::Max(WheatPerBatch, 1))
		{
			break; // 空磨，后续步进无事可做
		}
	}
	RefreshTimer();
	RefreshVisual();
}

bool ALDMill::RefreshPauseState()
{
	const bool bPaused = RefreshPausedCache(/*bBroadcast=*/true);
	RefreshTimer(); // 修理后有本批在磨时保证跑表恢复推进
	RefreshVisual();
	return bPaused;
}

void ALDMill::SetAcidRainPaused(bool bPaused)
{
	if (bAcidRainPaused == bPaused)
	{
		return;
	}
	bAcidRainPaused = bPaused;
	RefreshPausedCache(/*bBroadcast=*/true);
	RefreshTimer(); // 酸雨停后有本批在磨时保证跑表恢复推进
	RefreshVisual();
}

float ALDMill::GetCurrentProgress01() const
{
	if (!bHasCurrentBatch)
	{
		return 0.f;
	}
	return FMath::Clamp(CurrentProgressSeconds
		/ FMath::Max(MillSecondsPerBatch, 1.f), 0.f, 1.f);
}

bool ALDMill::IsBroken() const
{
	// 破损线同奶酪压制架口径：耐久 <= 上限 30% 停产。MaxHealth
	// 异常（<=0）时按未破损处理不锁死设施
	return MaxHealth > 0.f
		&& Health <= MaxHealth * FMath::Clamp(BrokenHealthFraction, 0.f, 1.f);
}

FString ALDMill::GetDemolishBlockReason() const
{
	if (HasFinishedPending())
	{
		return TEXT("石磨磨坊里有磨成的面粉暂留，先取走再拆");
	}
	if (bHasCurrentBatch || HopperWheatCount > 0)
	{
		return TEXT("石磨磨坊里还有小麦没磨完，先等磨成取走再拆");
	}
	if (ReadyFlourCount > 0)
	{
		return FString::Printf(
			TEXT("石磨磨坊面粉仓还有面粉 x%d，先取走再拆"),
			ReadyFlourCount);
	}
	return FString();
}

FLDMillSaveData ALDMill::ExportState() const
{
	FLDMillSaveData Data;
	Data.MillId = MillId;
	Data.Location = GetActorLocation();
	Data.Rotation = GetActorRotation();
	Data.Health = Health;
	Data.HopperWheatCount = HopperWheatCount;
	Data.bHasCurrentBatch = bHasCurrentBatch;
	Data.CurrentProgressSeconds = bHasCurrentBatch
		? FMath::Max(CurrentProgressSeconds, 0.f) : 0.f;
	Data.ReadyFlourCount = ReadyFlourCount;
	return Data;
}

void ALDMill::ImportState(const FLDMillSaveData& Data)
{
	// MillId 以本磨配置/派生为准不被存档覆盖；Location/Rotation
	// 不传送（落点以建造重生/关卡为准，同奶酪压制架口径），只校验
	// 偏差：存档落点与本磨相距超一格（300cm 建造网格）多半是对错
	// 号/关卡改版，记日志供排查，状态照常恢复不丢物；Health >=0
	// 才钳制恢复（-1 未记录不覆盖）
	if (!Data.Location.IsNearlyZero()
		&& FVector::Dist2D(Data.Location, GetActorLocation()) > 300.f)
	{
		UE_LOG(LogLDMill, Warning,
			TEXT("Mill %s ImportState location deviation %.0fcm (save %s, actor %s), state applied without teleport"),
			*MillId.ToString(),
			FVector::Dist2D(Data.Location, GetActorLocation()),
			*Data.Location.ToString(), *GetActorLocation().ToString());
	}
	if (Data.Health >= 0.f)
	{
		Health = FMath::Clamp(Data.Health, 0.f, FMath::Max(MaxHealth, 1.f));
	}
	HopperWheatCount = FMath::Clamp(Data.HopperWheatCount, 0,
		FMath::Max(HopperCapacity, 1));
	bHasCurrentBatch = Data.bHasCurrentBatch;
	CurrentProgressSeconds = bHasCurrentBatch
		? FMath::Clamp(Data.CurrentProgressSeconds, 0.f,
			FMath::Max(MillSecondsPerBatch, 1.f))
		: 0.f;
	ReadyFlourCount = FMath::Clamp(Data.ReadyFlourCount, 0,
		FMath::Max(ReadyCapacity, 1));
	bPendingNotified = false;
	// 直接落状态不广播事件：读档恢复不该被任务/UI 误报成新事件
	// （同奶酪压制架 ImportState 口径），也不标脏。存档里磨成暂留
	// 且仓有空位（正常流程不会出现）静默入仓并续磨下一批。
	CollectFinishedToReady(/*bBroadcast=*/false);
	TryStartNextBatch();
	RefreshPausedCache(/*bBroadcast=*/false);
	RefreshTimer();
	RefreshVisual();
}

bool ALDMill::RefreshPausedCache(bool bBroadcast)
{
	// 酸雨自查：查主角酸雨组件（酸雨未必伴随普通雨，且本设施
	// 普通雨不停、只认酸雨）；找不到主角/组件按无酸雨处理，不
	// 锁死设施。与集成注入开关取或。
	bAcidRainDetected = false;
	if (APawn* Pawn = UGameplayStatics::GetPlayerPawn(this, 0))
	{
		if (const ULDAcidRainComponent* AcidRain =
			Pawn->FindComponentByClass<ULDAcidRainComponent>())
		{
			bAcidRainDetected = AcidRain->IsAcidRaining();
		}
	}
	// 暂停源：酸雨（注入或自查）或破损停产。普通雨不暂停（棚下
	// 作业）；满仓暂留不算暂停（已磨成待入仓）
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

int32 ALDMill::CollectFinishedToReady(bool bBroadcast)
{
	if (!HasFinishedPending())
	{
		return 0;
	}
	const int32 YieldPerBatch = FMath::Max(FlourPerBatch, 1);
	if (GetFreeReadyCapacity() < YieldPerBatch)
	{
		return 0; // 面粉仓满：磨成的面粉暂留磨盘，不溢出不吞成品
	}
	ReadyFlourCount += YieldPerBatch;
	bHasCurrentBatch = false;
	CurrentProgressSeconds = 0.f;
	bPendingNotified = false;
	if (bBroadcast)
	{
		OnFlourFinished.Broadcast(this, ReadyFlourCount);
		OnMillStateChanged.Broadcast(this);
	}
	return YieldPerBatch;
}

bool ALDMill::TryStartNextBatch()
{
	if (bHasCurrentBatch
		|| HopperWheatCount < FMath::Max(WheatPerBatch, 1))
	{
		return false;
	}
	HopperWheatCount -= FMath::Max(WheatPerBatch, 1);
	bHasCurrentBatch = true;
	CurrentProgressSeconds = 0.f;
	return true;
}

void ALDMill::MillCheck()
{
	const bool bPaused = RefreshPausedCache(/*bBroadcast=*/true);
	StepMilling(FMath::Max(CheckIntervalSeconds, 1.f), bPaused);
	RefreshTimer(); // 无在磨本批即停表，回到零轮询
	// 视觉距离裁剪：远处只推进数值不刷上磨盘/麦堆（研磨照常，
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

void ALDMill::StepMilling(float DeltaSeconds, bool bPaused)
{
	if (DeltaSeconds <= 0.f)
	{
		return;
	}
	// 先入仓此前暂留的面粉（面粉仓腾出后暂停期也能入仓，入仓
	// 不算研磨进度，暂停不挡），入仓后磨盘空闲续磨下一批
	CollectFinishedToReady(/*bBroadcast=*/true);
	TryStartNextBatch();
	if (bPaused || !bHasCurrentBatch)
	{
		return; // 酸雨/破损暂停或空磨：进度保留、不吞麦，恢复后继续
	}
	// 一步内可能磨完一批并续磨下一批（步长 5 秒 << 批时长 240
	// 秒，正常只推进本批；循环防 SimulateSeconds 大步长口径漂移）
	float Remaining = DeltaSeconds;
	int32 Guard = 0;
	while (Remaining > 0.f && bHasCurrentBatch && Guard++ < 1000)
	{
		const float BatchTotal = FMath::Max(MillSecondsPerBatch, 1.f);
		const float Advance = FMath::Min(Remaining,
			BatchTotal - CurrentProgressSeconds);
		CurrentProgressSeconds += Advance;
		Remaining -= Advance;
		if (CurrentProgressSeconds < BatchTotal)
		{
			break;
		}
		// 本批磨成：入仓（仓满暂留磨盘停表等取货，见下）；入仓
		// 成功续磨下一批。只广播不标脏：一批磨成标脏会让自动存
		// 周期写盘，磨内状态靠下一次存档捕获当刻值（见存档注释）。
		if (CollectFinishedToReady(/*bBroadcast=*/true) <= 0)
		{
			break; // 满仓暂留：进度钳满占盘，不再推进
		}
		TryStartNextBatch();
	}
	if (HasFinishedPending() && !bPendingNotified)
	{
		bPendingNotified = true;
		OnMillStateChanged.Broadcast(this);
	}
}

void ALDMill::RefreshTimer()
{
	UWorld* World = GetWorld();
	if (!World)
	{
		return;
	}
	FTimerManager& Timers = World->GetTimerManager();
	const bool bAnyMilling = bHasCurrentBatch && !HasFinishedPending();
	if (!bAnyMilling)
	{
		// 空磨停表零轮询；磨成暂留也停表（入仓只可能由取货腾仓
		// 触发，TryCollectFlour 同步 Collect 并续磨，不靠轮询）
		Timers.ClearTimer(MillTimer);
	}
	else if (!Timers.IsTimerActive(MillTimer))
	{
		const float Interval = FMath::Max(CheckIntervalSeconds, 1.f);
		// 首拍随机错峰：多座磨坊不与奶酪压制架/制盐盘同帧齐跳。
		// 暂停期间保持跑表：查酸雨停/修理恢复（bAcidRainPaused
		// 直接写属性也能被下一拍发现）
		Timers.SetTimer(MillTimer, this,
			&ALDMill::MillCheck, Interval, /*bLoop=*/true,
			/*FirstDelay=*/FMath::FRandRange(0.1f, Interval));
	}
}

void ALDMill::EnsurePlaceholderVisuals()
{
	// 引擎内置 Cube（100cm 边长，与奶酪压制架占位同口径）：正式
	// 网格未导入/未指定时仍有实体+末世染色，不隐形不白膜。加载
	// 失败静默（磨坊数值照常运转）。
	UStaticMesh* Cube = LoadObject<UStaticMesh>(
		nullptr, TEXT("/Engine/BasicShapes/Cube.Cube"));
	if (!Cube)
	{
		return;
	}
	// 磨台：蓝图已指定正式网格不动；否则占位 Cube+石灰黄染色
	// （非白兜底；BeginPlay 先于建造组件占位盒检查，HasMesh 为真
	// 不会被通用占位盒覆盖，同奶酪压制架口径）
	if (Mesh && !Mesh->GetStaticMesh())
	{
		Mesh->SetStaticMesh(Cube);
		ApplyPlaceholderTint(BaseTintMaterial, Mesh, BaseColor());
	}
	// 拼装件与布局表同序（MillBase 已落 Mesh 跳过）：按件名染色，
	// 蓝图已给组件指定网格时不覆盖
	int32 AssemblyIndex = 0;
	for (const FLDPreviewPartLayout& Layout : GetPlaceholderPartLayouts())
	{
		if (Layout.PartName == FName(TEXT("MillBase")))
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
	if (UpperStoneMesh && !UpperStoneMesh->GetStaticMesh())
	{
		UpperStoneMesh->SetStaticMesh(Cube);
		ApplyPlaceholderTint(UpperStoneTintMaterial,
			UpperStoneMesh, UpperStoneColor());
	}
	if (WheatPileMesh && !WheatPileMesh->GetStaticMesh())
	{
		WheatPileMesh->SetStaticMesh(Cube);
		ApplyPlaceholderTint(WheatPileTintMaterial,
			WheatPileMesh, WheatPileColor());
	}
	if (FlourStackMesh && !FlourStackMesh->GetStaticMesh())
	{
		FlourStackMesh->SetStaticMesh(Cube);
		ApplyPlaceholderTint(FlourStackTintMaterial,
			FlourStackMesh, FlourStackColor());
	}
}

void ALDMill::RefreshVisual()
{
	const bool bPaused = IsPaused();
	if (UpperStoneMesh)
	{
		// 上磨盘：磨盘上有本批时显示，转角随本批进度步进两圈
		// （5 秒一拍跳变，无 Tick 不连续转；磨成暂留停在整圈处）
		UpperStoneMesh->SetVisibility(bHasCurrentBatch);
		if (bHasCurrentBatch)
		{
			FRotator Rot = UpperStoneMesh->GetRelativeRotation();
			Rot.Yaw = GetCurrentProgress01() * 720.f;
			UpperStoneMesh->SetRelativeRotation(Rot);
		}
	}
	if (WheatPileMesh)
	{
		// 麦堆：料斗排队非空时显示，堆高随份数略增（封顶防穿棚）；
		// 破损/酸雨暂停转灰提示停工
		const bool bShowPile = HopperWheatCount > 0;
		WheatPileMesh->SetVisibility(bShowPile);
		if (bShowPile)
		{
			const float ScaleZ = 0.08f
				+ 0.015f * static_cast<float>(FMath::Min(HopperWheatCount, 12));
			WheatPileMesh->SetRelativeScale3D(
				FVector(0.36f, 0.36f, ScaleZ));
			FVector Loc = WheatPileMesh->GetRelativeLocation();
			Loc.Z = 132.f + ScaleZ * 50.f;
			WheatPileMesh->SetRelativeLocation(Loc);
			ApplyPlaceholderTint(WheatPileTintMaterial, WheatPileMesh,
				bPaused ? PausedWheatColor() : WheatPileColor());
		}
	}
	if (FlourStackMesh)
	{
		// 面粉堆随面粉仓显隐，堆高随份数略增（封顶防穿台）
		const bool bShowStack = ReadyFlourCount > 0;
		FlourStackMesh->SetVisibility(bShowStack);
		if (bShowStack)
		{
			const float ScaleZ = 0.12f
				+ 0.02f * static_cast<float>(FMath::Min(ReadyFlourCount, 8));
			FlourStackMesh->SetRelativeScale3D(
				FVector(0.44f, 0.44f, ScaleZ));
			FVector Loc = FlourStackMesh->GetRelativeLocation();
			Loc.Z = ScaleZ * 50.f;
			FlourStackMesh->SetRelativeLocation(Loc);
		}
	}
}

void ALDMill::ApplyPlaceholderTint(UMaterialInstanceDynamic*& Mid,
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
		// （与奶酪压制架占位色同口径）
		Mid->SetVectorParameterValue(TEXT("Color"), Color);
		Mid->SetVectorParameterValue(TEXT("BaseColor"), Color);
		Mid->SetVectorParameterValue(TEXT("Tint"), Color);
	}
}

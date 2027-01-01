#include "World/LDSaltPan.h"
#include "Components/BoxComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/StaticMesh.h"
#include "Engine/World.h"
#include "GameFramework/Pawn.h"
#include "Kismet/GameplayStatics.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "Systems/LDSaveSubsystem.h"
#include "TimerManager.h"

DEFINE_LOG_CATEGORY_STATIC(LogLDSaltPan, Log, All);

namespace
{
// 占位拼装色（灰黄低饱和末世色，盘体绝不白膜；只有盐晶面/
// 成品盐堆用暖白，盐面可白。FColor 为 sRGB，构造
// FLinearColor 时转线性，与织布机/土窑占位色同口径）。
// 正式盘底网格不染色，拼装件是常驻件恒染色。
FLinearColor PanBaseColor() { return FLinearColor(FColor(92, 80, 66)); }      // 深灰褐铁皮盘底（非白兜底）
FLinearColor LegColor() { return FLinearColor(FColor(104, 84, 58)); }         // 木架腿
FLinearColor RailColor() { return FLinearColor(FColor(118, 96, 66)); }        // 木横档
FLinearColor RimColor() { return FLinearColor(FColor(122, 96, 74)); }         // 废铁盘沿（锈褐）
FLinearColor StoneFootColor() { return FLinearColor(FColor(118, 110, 96)); }  // 石墩灰黄
FLinearColor DirtyWaterColor() { return FLinearColor(FColor(100, 90, 56)); }  // 脏水浑黄褐
FLinearColor CleanWaterColor() { return FLinearColor(FColor(90, 106, 108)); } // 净水灰青低饱和
FLinearColor SaltCrustColor() { return FLinearColor(FColor(226, 220, 204)); } // 盐晶暖白（盐面可白）
FLinearColor BrokenCrustColor() { return FLinearColor(FColor(150, 140, 120)); } // 破损停晒灰盐面
FLinearColor SaltPileColor() { return FLinearColor(FColor(222, 214, 196)); }  // 成品盐堆暖白

// 布局表件名 -> 占位色（本体染色用；ghost 统一套绿/红
// 材质不读此表）。未知件名回退盘底色不崩。
FLinearColor ColorForPart(const FName& PartName)
{
	const FString Name = PartName.ToString();
	if (Name.StartsWith(TEXT("Leg")))
	{
		return LegColor();
	}
	if (Name.StartsWith(TEXT("Rail")) || Name.StartsWith(TEXT("Slat")))
	{
		return RailColor();
	}
	if (Name.StartsWith(TEXT("Rim")))
	{
		return RimColor();
	}
	if (Name.StartsWith(TEXT("StoneFoot")))
	{
		return StoneFootColor();
	}
	return PanBaseColor();
}
} // namespace

TArray<FLDItemAmount> ALDSaltPan::BuildCosts()
{
	// 木板做盘底衬板与木架、废铁做盘沿箍边、石头做配重
	// 墩脚；造价与织布机 8/4/4 同档加工设施。Id 实查物品表
	// （Systems/LDItemTypes.cpp）：Plank 木板、Scrap 废铁、
	// Stone 石头均存在；Salt 盐为新物品由主线登记，本类只
	// 引用 FName("Salt") 产出（见 SaltItemId）。
	return { FLDItemAmount(TEXT("Plank"), 8),
		FLDItemAmount(TEXT("Scrap"), 4),
		FLDItemAmount(TEXT("Stone"), 6) };
}

const TArray<FLDPreviewPartLayout>& ALDSaltPan::GetPlaceholderPartLayouts()
{
	// 静态表只建一次：本体构造与建造 ghost 共用。正面朝
	// +X（成品盐堆在 +X 侧地面）：浅盘盘底架在木架上
	//（盘面高约 72cm，站着注水取盐顺手）、四腿+横档木架、
	// 废铁盘沿四边、腿脚石墩。Cube 100cm 边长缩放口径。
	// PanBase 为盘底，本体走继承的 Mesh 组件（见构造），
	// ghost 按整表拼池内件形状一致。水面/盐晶面/成品盐堆
	// 不在表内（空盘无水无盐，与实放一致）。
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
		// 浅盘盘底约 120x180x8cm，盘心高 72cm（盘面约 76cm）
		Add(TEXT("PanBase"), FVector(0.f, 0.f, 72.f),
			FVector(1.2f, 1.8f, 0.08f));
		// 盘下托条两根约 110x8x8cm（沿 X，托住盘底防塌）
		Add(TEXT("SlatLeft"), FVector(0.f, -60.f, 64.f),
			FVector(1.1f, 0.08f, 0.08f));
		Add(TEXT("SlatRight"), FVector(0.f, 60.f, 64.f),
			FVector(1.1f, 0.08f, 0.08f));
		// 木架四腿约 10x10x68cm，腿心高 34cm
		Add(TEXT("LegFrontLeft"), FVector(45.f, -75.f, 34.f),
			FVector(0.1f, 0.1f, 0.68f));
		Add(TEXT("LegFrontRight"), FVector(45.f, 75.f, 34.f),
			FVector(0.1f, 0.1f, 0.68f));
		Add(TEXT("LegBackLeft"), FVector(-45.f, -75.f, 34.f),
			FVector(0.1f, 0.1f, 0.68f));
		Add(TEXT("LegBackRight"), FVector(-45.f, 75.f, 34.f),
			FVector(0.1f, 0.1f, 0.68f));
		// 长横档两根约 8x160x8cm（沿 Y，连前后腿防晃）
		Add(TEXT("RailFront"), FVector(45.f, 0.f, 28.f),
			FVector(0.08f, 1.6f, 0.08f));
		Add(TEXT("RailBack"), FVector(-45.f, 0.f, 28.f),
			FVector(0.08f, 1.6f, 0.08f));
		// 短横档两根约 100x8x8cm（沿 X，连左右腿）
		Add(TEXT("RailLeft"), FVector(0.f, -75.f, 28.f),
			FVector(1.0f, 0.08f, 0.08f));
		Add(TEXT("RailRight"), FVector(0.f, 75.f, 28.f),
			FVector(1.0f, 0.08f, 0.08f));
		// 废铁盘沿四边高约 14cm（箍住浅盘防盐水外溢）：
		// 前后沿沿 Y、左右沿沿 X，沿心高 79cm
		Add(TEXT("RimFront"), FVector(58.f, 0.f, 79.f),
			FVector(0.06f, 1.8f, 0.14f));
		Add(TEXT("RimBack"), FVector(-58.f, 0.f, 79.f),
			FVector(0.06f, 1.8f, 0.14f));
		Add(TEXT("RimLeft"), FVector(0.f, -88.f, 79.f),
			FVector(1.2f, 0.06f, 0.14f));
		Add(TEXT("RimRight"), FVector(0.f, 88.f, 79.f),
			FVector(1.2f, 0.06f, 0.14f));
		// 腿脚石墩四块约 24x24x10cm（配重防风掀盘）
		Add(TEXT("StoneFootFrontLeft"), FVector(45.f, -75.f, 5.f),
			FVector(0.24f, 0.24f, 0.1f));
		Add(TEXT("StoneFootFrontRight"), FVector(45.f, 75.f, 5.f),
			FVector(0.24f, 0.24f, 0.1f));
		Add(TEXT("StoneFootBackLeft"), FVector(-45.f, -75.f, 5.f),
			FVector(0.24f, 0.24f, 0.1f));
		Add(TEXT("StoneFootBackRight"), FVector(-45.f, 75.f, 5.f),
			FVector(0.24f, 0.24f, 0.1f));
		return Table;
	}();
	return Layouts;
}

ALDSaltPan::ALDSaltPan()
{
	PrimaryActorTick.bCanEverTick = false; // 手机架构：低频定时器，不开 Tick

	// 旧单资源放置路径（ALDBuildPiece::TryPlace）的造价兜底；
	// 正式造价建议 BuildCosts()（木板+废铁+石头），集成方登记建造表
	CostResource = TEXT("Plank");
	CostAmount = 8;
	MaxHealth = SuggestedMaxHealth;
	Health = MaxHealth;

	// 盘底走继承的 Mesh 组件（建造 ghost 预览/占位盒口径与之
	// 对齐）；本类无碰撞，交互与防穿靠 HitBox（同织布机口径：
	// 正式网格简单碰撞不可靠，不靠它挡射线）
	if (Mesh)
	{
		Mesh->SetCollisionEnabled(ECollisionEnabled::NoCollision);
		Mesh->SetCastShadow(false); // 默认均衡档阴影预算留给建筑/角色
	}

	// 拼装件走共享布局表（与建造 ghost 实形同表，见
	// GetPlaceholderPartLayouts）：PanBase 落到继承的
	// Mesh（位置/缩放按布局表），其余进 AssemblyParts。
	// 蓝图指定正式盘底网格时 BeginPlay 不覆盖 Mesh。
	for (const FLDPreviewPartLayout& Layout : GetPlaceholderPartLayouts())
	{
		if (Layout.PartName == FName(TEXT("PanBase")))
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

	auto MakeSurfaceMesh = [this](const TCHAR* Name) -> UStaticMeshComponent*
	{
		UStaticMeshComponent* Comp =
			CreateDefaultSubobject<UStaticMeshComponent>(Name);
		Comp->SetupAttachment(RootComponent);
		Comp->SetCollisionEnabled(ECollisionEnabled::NoCollision);
		Comp->SetCastShadow(false);
		Comp->SetMobility(EComponentMobility::Movable); // 显隐/缩放需 Movable
		Comp->SetVisibility(false);
		return Comp;
	};
	// 盘内水面/盐晶面：盘内约 105x165cm 扁面，显隐/缩放/
	// 颜色在 RefreshVisual 按水源与进度刷（构造只定初始形）
	WaterSurfaceMesh = MakeSurfaceMesh(TEXT("WaterSurfaceMesh"));
	WaterSurfaceMesh->SetRelativeLocation(FVector(0.f, 0.f, 77.f));
	WaterSurfaceMesh->SetRelativeScale3D(FVector(1.05f, 1.65f, 0.03f));
	SaltCrustMesh = MakeSurfaceMesh(TEXT("SaltCrustMesh"));
	SaltCrustMesh->SetRelativeLocation(FVector(0.f, 0.f, 78.f));
	SaltCrustMesh->SetRelativeScale3D(FVector(0.5f, 0.8f, 0.03f));

	// 成品盐堆：盘前地面暖白盐堆，有成品才显；不在 ghost
	// 布局表内（空盘无成品，与实放一致）
	SaltPileMesh = MakeSurfaceMesh(TEXT("SaltPileMesh"));
	SaltPileMesh->SetRelativeLocation(FVector(85.f, 55.f, 10.f));
	SaltPileMesh->SetRelativeScale3D(FVector(0.36f, 0.36f, 0.2f));

	HitBox = CreateDefaultSubobject<UBoxComponent>(TEXT("HitBox"));
	HitBox->SetupAttachment(RootComponent);
	// 盘体约宽 190cm（Y）、高 86cm、深 130cm（含盘沿）：
	// 盒体罩住整盘供射线命中与防穿盘，不挡感染者/战斗射线
	//（制盐盘不是掩体，与织布机同口径，只多挡 Pawn 防玩家
	// 站进盘体）
	HitBox->InitBoxExtent(FVector(65.f, 95.f, 45.f));
	HitBox->SetRelativeLocation(FVector(0.f, 0.f, 45.f));
	HitBox->SetCollisionEnabled(ECollisionEnabled::QueryOnly);
	HitBox->SetCollisionObjectType(ECC_WorldStatic);
	HitBox->SetCollisionResponseToAllChannels(ECR_Ignore);
	HitBox->SetCollisionResponseToChannel(ECC_Visibility, ECR_Block);
	HitBox->SetCollisionResponseToChannel(ECC_Pawn, ECR_Block);
}

void ALDSaltPan::BeginPlay()
{
	Super::BeginPlay();
	if (SaltPanId.IsNone())
	{
		// 自建件/手工摆放没填 Id：按落点坐标派生（10cm 粒度，
		// 建造吸附 300cm 网格下同点叠放才会撞，见存档结构注释）
		const FVector Loc = GetActorLocation();
		SaltPanId = FName(*FString::Printf(TEXT("SaltPan_Built_%d_%d"),
			FMath::RoundToInt(Loc.X / 10.f), FMath::RoundToInt(Loc.Y / 10.f)));
	}
	// 新盘空盘起步（读档后以存档为准 ImportState 覆盖；存档
	// 接入说明见存档结构注释，接入前读档清零为已知缺口）。
	// 环境注入态不入档：雨天开关/昼夜倍率回默认，集成方
	// BeginPlay 后重新注入。
	WaterSource = ELDSaltPanWaterSource::None;
	ProgressSeconds = 0.f;
	ReadySaltCount = 0;
	bRainPaused = false;
	DayNightRateMultiplier = 1.f;
	bPausedCached = false;
	bPendingNotified = false;
	EnsurePlaceholderVisuals();
	RefreshPausedCache(/*bBroadcast=*/false);
	RefreshVisual();
	RefreshTimer(); // 空盘不启表，注水后 TryAddWater 再启
}

void ALDSaltPan::EndPlay(const EEndPlayReason::Type EndPlayReason)
{
	GetWorldTimerManager().ClearTimer(EvaporationTimer);
	Super::EndPlay(EndPlayReason);
}

bool ALDSaltPan::Interact(AActor* Interactor)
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
		return false; // 与织布机/土窑 Interact 同口径：距离校验在被交互方
	}
	RefreshPausedCache(/*bBroadcast=*/true); // 提示/分发前暂停状态对齐当刻
	RefreshVisual(); // 玩家已在跟前，水面/盐面立即对齐当前状态
	if (OnSaltPanInteractRequested.IsBound())
	{
		// 集成方按修理/取盐/注水优先级分发（见委托注释）；
		// 无可做动作时由集成方 Toast 说明（水不足/晒制中等），
		// 本类不碰背包也无法判断玩家带了什么
		OnSaltPanInteractRequested.Broadcast(this, Who);
		return true;
	}
	// 无监听不做免费兜底：注水/取盐都要动背包（主角 Interact
	// 分支绑委托后正常玩法走不到这里）
	return false;
}

FText ALDSaltPan::GetStatusText() const
{
	// 优先级与集成方分发一致：破损修理 > 取盐 > 满仓暂留 >
	// 雨天暂停 > 晒制中 > 注水
	if (IsBroken())
	{
		return FText::Format(
			FText::FromString(TEXT("制盐盘破损，修理后继续晒盐（成品盐 x{0}）")),
			FText::AsNumber(ReadySaltCount));
	}
	if (ReadySaltCount > 0)
	{
		return FText::Format(
			FText::FromString(TEXT("取盐 x{0}")),
			FText::AsNumber(ReadySaltCount));
	}
	if (IsFinishedPending())
	{
		return FText::Format(
			FText::FromString(TEXT("盐已晒成，成品仓满（{0}/{1}），先取盐腾仓")),
			FText::AsNumber(ReadySaltCount),
			FText::AsNumber(FMath::Max(ReadyCapacity, 1)));
	}
	if (HasWater() && bRainPaused)
	{
		return FText::Format(
			FText::FromString(TEXT("雨天暂停晒盐（进度 {0}%，雨停继续）")),
			FText::AsNumber(FMath::RoundToInt(GetProgress01() * 100.f)));
	}
	if (HasWater())
	{
		return FText::Format(
			FText::FromString(TEXT("晒盐中（{0}，进度 {1}%，预计产盐 x{2}）")),
			FText::FromString(WaterSource == ELDSaltPanWaterSource::Clean
				? TEXT("净水") : TEXT("脏水")),
			FText::AsNumber(FMath::RoundToInt(GetProgress01() * 100.f)),
			FText::AsNumber(GetExpectedSaltYield()));
	}
	return FText::Format(
		FText::FromString(TEXT("注水晒盐（{0} 份脏水产盐 x{1} / {0} 份净水产盐 x{2}，晴天约 {3} 秒）")),
		FText::AsNumber(FMath::Max(WaterPerBatch, 1)),
		FText::AsNumber(FMath::Max(SaltPerDirtyBatch, 1)),
		FText::AsNumber(FMath::Max(SaltPerCleanBatch, 1)),
		FText::AsNumber(FMath::RoundToInt(
			FMath::Max(EvaporateSeconds, 1.f))));
}

bool ALDSaltPan::CanAddWater(FName WaterItemId, FString& OutReason) const
{
	OutReason.Reset();
	const bool bDirty = WaterItemId == DirtyWaterItemId;
	const bool bClean = WaterItemId == CleanWaterItemId;
	if (!bDirty && !bClean)
	{
		OutReason = TEXT("只能注脏水或净水晒盐");
		return false;
	}
	if (IsBroken())
	{
		OutReason = TEXT("制盐盘破损，先修理再注水");
		return false;
	}
	if (HasWater())
	{
		OutReason = IsFinishedPending()
			? TEXT("盐已晒成但成品仓满，先取盐腾仓")
			: TEXT("盘里正在晒盐，等这一批晒成");
		return false;
	}
	// 满仓暂停不吞水：仓内余量装不下本批产盐就不许注水，
	// 先取盐腾仓（与土窑 CanStartBatch 同口径）
	const int32 Yield = bClean
		? FMath::Max(SaltPerCleanBatch, 1)
		: FMath::Max(SaltPerDirtyBatch, 1);
	if (GetFreeReadyCapacity() < Yield)
	{
		OutReason = FString::Printf(
			TEXT("成品仓快满了（盐 %d/%d），先取盐腾仓再注水"),
			ReadySaltCount, FMath::Max(ReadyCapacity, 1));
		return false;
	}
	return true;
}

bool ALDSaltPan::TryAddWater(FName WaterItemId, AActor* Interactor)
{
	FString Reason;
	if (!CanAddWater(WaterItemId, Reason))
	{
		return false; // 拒注不改状态，集成方退回已扣的水
	}
	WaterSource = WaterItemId == CleanWaterItemId
		? ELDSaltPanWaterSource::Clean
		: ELDSaltPanWaterSource::Dirty;
	ProgressSeconds = 0.f;
	bPendingNotified = false;
	RefreshPausedCache(/*bBroadcast=*/true);
	RefreshTimer();
	RefreshVisual();
	// 注水动了背包与盘内状态，标脏合并自动存（晒制推进
	// 不标脏，口径见存档结构注释）
	ULDSaveSubsystem::MarkDirty(this);
	OnWaterAdded.Broadcast(this, Interactor, WaterItemId,
		FMath::Max(WaterPerBatch, 1));
	OnSaltPanStateChanged.Broadcast(this);
	return true;
}

int32 ALDSaltPan::TryTakeSalt(int32 MaxUnits, AActor* Interactor)
{
	const int32 Taken = FMath::Min(FMath::Max(ReadySaltCount, 0),
		FMath::Max(MaxUnits, 0));
	if (Taken <= 0)
	{
		return 0; // 成品仓空/满包（容量 0）：不扣成品，剩余留盘
	}
	ReadySaltCount -= Taken;
	CollectFinishedToReady(/*bBroadcast=*/true); // 腾仓后暂留的盐入仓
	RefreshTimer();
	RefreshVisual();
	ULDSaveSubsystem::MarkDirty(this);
	OnSaltTaken.Broadcast(this, Interactor, Taken);
	OnSaltPanStateChanged.Broadcast(this);
	return Taken;
}

int32 ALDSaltPan::AddReadySalt(int32 Units)
{
	if (Units <= 0)
	{
		return 0;
	}
	const int32 Before = ReadySaltCount;
	ReadySaltCount = FMath::Clamp(ReadySaltCount + Units, 0,
		FMath::Max(ReadyCapacity, 1));
	RefreshVisual();
	if (ReadySaltCount != Before)
	{
		OnSaltPanStateChanged.Broadcast(this);
	}
	return ReadySaltCount - Before;
}

void ALDSaltPan::SimulateSeconds(float Seconds, bool bIgnorePauses)
{
	const bool bPaused = bIgnorePauses
		? false : RefreshPausedCache(/*bBroadcast=*/true);
	const float Step = FMath::Max(CheckIntervalSeconds, 1.f);
	float Remaining = FMath::Max(Seconds, 0.f);
	int32 Guard = 0;
	while (Remaining > 0.f && Guard++ < 100000)
	{
		const float Dt = FMath::Min(Step, Remaining);
		StepEvaporation(Dt, bPaused);
		Remaining -= Dt;
		if (!HasWater() || IsFinishedPending() || bPaused)
		{
			break; // 空盘/满仓暂留/暂停，后续步进无事可做
		}
	}
	RefreshTimer();
	RefreshVisual();
}

bool ALDSaltPan::RefreshPauseState()
{
	const bool bPaused = RefreshPausedCache(/*bBroadcast=*/true);
	RefreshTimer(); // 修理后盘内有水时保证跑表恢复推进
	RefreshVisual();
	return bPaused;
}

void ALDSaltPan::SetRainPaused(bool bPaused)
{
	if (bRainPaused == bPaused)
	{
		return;
	}
	bRainPaused = bPaused;
	RefreshPausedCache(/*bBroadcast=*/true);
	RefreshTimer(); // 雨停后盘内有水时保证跑表恢复推进
	RefreshVisual();
}

void ALDSaltPan::SetDayNightRateMultiplier(float Multiplier)
{
	DayNightRateMultiplier = FMath::Clamp(Multiplier, 0.f, 2.f);
}

float ALDSaltPan::GetProgress01() const
{
	if (!HasWater())
	{
		return 0.f;
	}
	return FMath::Clamp(ProgressSeconds
		/ FMath::Max(EvaporateSeconds, 1.f), 0.f, 1.f);
}

int32 ALDSaltPan::GetExpectedSaltYield() const
{
	switch (WaterSource)
	{
	case ELDSaltPanWaterSource::Clean:
		return FMath::Max(SaltPerCleanBatch, 1);
	case ELDSaltPanWaterSource::Dirty:
		return FMath::Max(SaltPerDirtyBatch, 1);
	default:
		return 0;
	}
}

bool ALDSaltPan::IsBroken() const
{
	// 破损线同织布机/土窑口径：耐久 <= 上限 30% 停产。
	// MaxHealth 异常（<=0）时按未破损处理不锁死设施
	return MaxHealth > 0.f
		&& Health <= MaxHealth * FMath::Clamp(BrokenHealthFraction, 0.f, 1.f);
}

FString ALDSaltPan::GetDemolishBlockReason() const
{
	if (IsFinishedPending())
	{
		return FString::Printf(
			TEXT("制盐盘里有晒成的盐 x%d 暂留，先取走再拆"),
			GetExpectedSaltYield());
	}
	if (HasWater())
	{
		return TEXT("制盐盘里还有盐水在晒，先等晒成取走再拆");
	}
	if (ReadySaltCount > 0)
	{
		return FString::Printf(
			TEXT("制盐盘成品仓还有盐 x%d，先取走再拆"),
			ReadySaltCount);
	}
	return FString();
}

void ALDSaltPan::SetWaterSource(ELDSaltPanWaterSource Source)
{
	WaterSource = Source;
	if (!HasWater())
	{
		ProgressSeconds = 0.f; // 空盘进度恒 0，防两处状态漂移
	}
	bPendingNotified = false;
	RefreshPausedCache(/*bBroadcast=*/false);
	RefreshTimer();
	RefreshVisual();
}

void ALDSaltPan::SetProgressSeconds(float Seconds)
{
	ProgressSeconds = HasWater()
		? FMath::Clamp(Seconds, 0.f, FMath::Max(EvaporateSeconds, 1.f))
		: 0.f;
	RefreshTimer();
	RefreshVisual();
}

void ALDSaltPan::SetReadySaltCount(int32 Count)
{
	ReadySaltCount = FMath::Clamp(Count, 0,
		FMath::Max(ReadyCapacity, 1));
	RefreshVisual();
}

FLDSaltPanSaveData ALDSaltPan::ExportState() const
{
	FLDSaltPanSaveData Data;
	Data.SaltPanId = SaltPanId;
	Data.Location = GetActorLocation();
	Data.Rotation = GetActorRotation();
	Data.Health = Health;
	Data.WaterSource = WaterSource;
	Data.ProgressSeconds = GetProgressSeconds();
	Data.ReadySaltCount = ReadySaltCount;
	return Data;
}

void ALDSaltPan::ImportState(const FLDSaltPanSaveData& Data)
{
	// SaltPanId 以本盘配置/派生为准不被存档覆盖；Location/
	// Rotation 不传送（落点以建造重生/关卡为准，同织布机
	// 口径），只校验偏差：存档落点与本盘相距超一格
	//（300cm 建造网格）多半是对错号/关卡改版，记日志
	// 供排查，状态照常恢复不丢物；Health >=0 才钳制恢复
	//（-1 未记录不覆盖）
	if (!Data.Location.IsNearlyZero()
		&& FVector::Dist2D(Data.Location, GetActorLocation()) > 300.f)
	{
		UE_LOG(LogLDSaltPan, Warning,
			TEXT("SaltPan %s ImportState location deviation %.0fcm (save %s, actor %s), state applied without teleport"),
			*SaltPanId.ToString(),
			FVector::Dist2D(Data.Location, GetActorLocation()),
			*Data.Location.ToString(), *GetActorLocation().ToString());
	}
	if (Data.Health >= 0.f)
	{
		Health = FMath::Clamp(Data.Health, 0.f, FMath::Max(MaxHealth, 1.f));
	}
	// 水源枚举脏值（未来版本新增种类读旧版）按空盘处理，
	// 不拿未知状态锁死设施
	WaterSource = (Data.WaterSource == ELDSaltPanWaterSource::Dirty
		|| Data.WaterSource == ELDSaltPanWaterSource::Clean)
		? Data.WaterSource
		: ELDSaltPanWaterSource::None;
	ProgressSeconds = HasWater()
		? FMath::Clamp(Data.ProgressSeconds, 0.f,
			FMath::Max(EvaporateSeconds, 1.f))
		: 0.f;
	ReadySaltCount = FMath::Clamp(Data.ReadySaltCount, 0,
		FMath::Max(ReadyCapacity, 1));
	bPendingNotified = false;
	// 直接落状态不广播事件：读档恢复不该被任务/UI 误报成
	// 新事件（同织布机 ImportState 口径），也不标脏。存档
	// 里晒成暂留且仓有空位（正常流程不会出现）静默入仓。
	CollectFinishedToReady(/*bBroadcast=*/false);
	RefreshPausedCache(/*bBroadcast=*/false);
	RefreshTimer();
	RefreshVisual();
}

bool ALDSaltPan::RefreshPausedCache(bool bBroadcast)
{
	// 暂停源：雨天/酸雨注入开关（集成方查天气注入，本类
	// 不自查）或破损停产。满仓暂留不算暂停（已晒成待入仓）
	const bool bPaused = bRainPaused || IsBroken();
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

int32 ALDSaltPan::CollectFinishedToReady(bool bBroadcast)
{
	if (!IsFinishedPending())
	{
		return 0;
	}
	const int32 Yield = GetExpectedSaltYield();
	if (GetFreeReadyCapacity() < Yield)
	{
		return 0; // 成品仓满：晒成的盐暂留盘内，不溢出不吞盐
	}
	ReadySaltCount += Yield;
	WaterSource = ELDSaltPanWaterSource::None;
	ProgressSeconds = 0.f;
	bPendingNotified = false;
	if (bBroadcast)
	{
		OnSaltFinished.Broadcast(this, Yield, ReadySaltCount);
		OnSaltPanStateChanged.Broadcast(this);
	}
	return Yield;
}

void ALDSaltPan::EvaporationCheck()
{
	const bool bPaused = RefreshPausedCache(/*bBroadcast=*/true);
	StepEvaporation(FMath::Max(CheckIntervalSeconds, 1.f), bPaused);
	RefreshTimer(); // 空盘/满仓暂留即停表，回到零轮询
	// 视觉距离裁剪：远处只推进数值不刷水面/盐面（晒制照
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

void ALDSaltPan::StepEvaporation(float DeltaSeconds, bool bPaused)
{
	if (DeltaSeconds <= 0.f || !HasWater())
	{
		return;
	}
	// 先入仓此前暂留的盐（成品仓腾出后暂停期也能入仓，
	// 入仓不算晒制进度，暂停不挡）
	if (CollectFinishedToReady(/*bBroadcast=*/true) > 0)
	{
		return;
	}
	if (IsFinishedPending())
	{
		// 满仓暂留：只在进入暂留那刻广播一次状态变化，
		// 之后停表等取盐腾仓（RefreshTimer 处理停表）
		if (!bPendingNotified)
		{
			bPendingNotified = true;
			OnSaltPanStateChanged.Broadcast(this);
		}
		return;
	}
	if (bPaused)
	{
		return; // 雨天/破损暂停：进度保留、不吞水，恢复后继续
	}
	// 昼夜倍率：白天 1.0、入夜集成注入 0.5 速率减半
	ProgressSeconds = FMath::Min(
		ProgressSeconds + DeltaSeconds * GetDayNightRateMultiplier(),
		FMath::Max(EvaporateSeconds, 1.f));
	if (IsFinishedPending())
	{
		// 只广播不标脏：一批晒成标脏会让自动存周期写盘，
		// 盘内状态靠下一次存档捕获当刻值（见存档注释）。
		// 仓满入不了仓时 Collect 返回 0，下一拍/取盐时
		// 走满仓暂留分支。
		if (CollectFinishedToReady(/*bBroadcast=*/true) <= 0
			&& !bPendingNotified)
		{
			bPendingNotified = true;
			OnSaltPanStateChanged.Broadcast(this);
		}
	}
}

void ALDSaltPan::RefreshTimer()
{
	UWorld* World = GetWorld();
	if (!World)
	{
		return;
	}
	FTimerManager& Timers = World->GetTimerManager();
	if (!HasWater() || IsFinishedPending())
	{
		// 空盘停表零轮询；满仓暂留也停表（入仓只可能由取盐
		// 腾仓触发，TryTakeSalt 同步 Collect，不靠轮询）
		Timers.ClearTimer(EvaporationTimer);
	}
	else if (!Timers.IsTimerActive(EvaporationTimer))
	{
		const float Interval = FMath::Max(CheckIntervalSeconds, 1.f);
		// 首拍随机错峰：多座制盐盘不与织布机/土窑同帧齐跳。
		// 暂停期间保持跑表：查雨停注入/修理恢复（bRainPaused
		// 直接写属性也能被下一拍发现）
		Timers.SetTimer(EvaporationTimer, this,
			&ALDSaltPan::EvaporationCheck, Interval, /*bLoop=*/true,
			/*FirstDelay=*/FMath::FRandRange(0.1f, Interval));
	}
}

void ALDSaltPan::EnsurePlaceholderVisuals()
{
	// 引擎内置 Cube（100cm 边长，与织布机占位同口径）：
	// 正式网格未导入/未指定时仍有实体+末世染色，不隐形
	// 不白膜。加载失败静默（制盐盘数值照常运转）。
	UStaticMesh* Cube = LoadObject<UStaticMesh>(
		nullptr, TEXT("/Engine/BasicShapes/Cube.Cube"));
	if (!Cube)
	{
		return;
	}
	// 盘底：蓝图已指定正式网格不动；否则占位 Cube+深灰褐
	// 铁皮染色（非白兜底；BeginPlay 先于建造组件占位盒检
	// 查，HasMesh 为真不会被通用占位盒覆盖，同织布机口径）
	if (Mesh && !Mesh->GetStaticMesh())
	{
		Mesh->SetStaticMesh(Cube);
		ApplyPlaceholderTint(BaseTintMaterial, Mesh, PanBaseColor());
	}
	// 拼装件与布局表同序（PanBase 已落 Mesh 跳过）：按件名
	// 染色，蓝图已给组件指定网格时不覆盖
	int32 AssemblyIndex = 0;
	for (const FLDPreviewPartLayout& Layout : GetPlaceholderPartLayouts())
	{
		if (Layout.PartName == FName(TEXT("PanBase")))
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
	if (WaterSurfaceMesh && !WaterSurfaceMesh->GetStaticMesh())
	{
		WaterSurfaceMesh->SetStaticMesh(Cube);
	}
	if (SaltCrustMesh && !SaltCrustMesh->GetStaticMesh())
	{
		SaltCrustMesh->SetStaticMesh(Cube);
	}
	if (SaltPileMesh && !SaltPileMesh->GetStaticMesh())
	{
		SaltPileMesh->SetStaticMesh(Cube);
		ApplyPlaceholderTint(PileTintMaterial,
			SaltPileMesh, SaltPileColor());
	}
}

void ALDSaltPan::RefreshVisual()
{
	const float Progress01 = GetProgress01();
	if (WaterSurfaceMesh)
	{
		// 水面：有水且未晒成暂留时显示，颜色随水源（脏水浑
		// 黄褐/净水灰青），面积随进度收缩（水晒干盐析出）
		const bool bShowWater = HasWater() && !IsFinishedPending();
		WaterSurfaceMesh->SetVisibility(bShowWater);
		if (bShowWater)
		{
			const float Shrink = 1.f - 0.55f * Progress01;
			WaterSurfaceMesh->SetRelativeScale3D(
				FVector(1.05f * Shrink, 1.65f * Shrink, 0.03f));
			ApplyPlaceholderTint(WaterTintMaterial, WaterSurfaceMesh,
				WaterSource == ELDSaltPanWaterSource::Clean
					? CleanWaterColor() : DirtyWaterColor());
		}
	}
	if (SaltCrustMesh)
	{
		// 盐晶面：进度过四分之一后析出显示，面积随进度扩张，
		// 满仓暂留时整面盐晶；破损停晒转灰（盐面可白，破损
		// 灰面提示停工）
		const bool bShowCrust = HasWater() && Progress01 > 0.25f;
		SaltCrustMesh->SetVisibility(bShowCrust);
		if (bShowCrust)
		{
			const float Grow = 0.45f + 0.55f * Progress01;
			SaltCrustMesh->SetRelativeScale3D(
				FVector(1.05f * Grow, 1.65f * Grow, 0.03f));
			ApplyPlaceholderTint(CrustTintMaterial, SaltCrustMesh,
				IsBroken() ? BrokenCrustColor() : SaltCrustColor());
		}
	}
	if (SaltPileMesh)
	{
		SaltPileMesh->SetVisibility(ReadySaltCount > 0);
	}
}

void ALDSaltPan::ApplyPlaceholderTint(UMaterialInstanceDynamic*& Mid,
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

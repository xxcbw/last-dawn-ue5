#include "World/LDDyeVat.h"
#include "Components/BoxComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/StaticMesh.h"
#include "Engine/World.h"
#include "GameFramework/Pawn.h"
#include "Kismet/GameplayStatics.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "Systems/LDSaveSubsystem.h"
#include "TimerManager.h"

DEFINE_LOG_CATEGORY_STATIC(LogLDDyeVat, Log, All);

namespace
{
// 占位拼装色（灰黄/锈褐/灰绿低饱和末世色，绝不白膜；
// FColor 为 sRGB，构造 FLinearColor 时转线性，与陶器坊
// 占位色同口径）。正式基座网格不染色，拼装件是常驻件
// 恒染色。染缸不发光，无 emissive 件。
FLinearColor BasePlaceholderColor() { return FLinearColor(FColor(104, 96, 84)); }  // 石基座灰褐
FLinearColor VatLowerColor() { return FLinearColor(FColor(110, 88, 62)); }        // 缸体下层旧木（染液浸渍发暗）
FLinearColor VatUpperColor() { return FLinearColor(FColor(96, 78, 56)); }          // 缸体上层（木箍收分）
FLinearColor VatRimColor() { return FLinearColor(FColor(78, 64, 46)); }             // 缸沿深木
FLinearColor RackColor() { return FLinearColor(FColor(102, 84, 62)); }               // 晾布架旧木
FLinearColor BucketColor() { return FLinearColor(FColor(92, 74, 52)); }              // 缸侧染料桶
FLinearColor DyeLiquidColor() { return FLinearColor(FColor(62, 78, 54)); }           // 草木染液深灰绿（不发光）
FLinearColor CamoClothColor() { return FLinearColor(FColor(96, 108, 72)); }          // 晾架迷彩布灰绿
FLinearColor CamoClothDarkColor() { return FLinearColor(FColor(74, 84, 58)); }       // 晾架迷彩布暗斑块

// 布局表件名 -> 占位色（本体染色用；ghost 统一套绿/红
// 材质不读此表）。未知件名回退基座色不崩。
FLinearColor ColorForPart(const FName& PartName)
{
	if (PartName == FName(TEXT("VatLower")))
	{
		return VatLowerColor();
	}
	if (PartName == FName(TEXT("VatUpper")))
	{
		return VatUpperColor();
	}
	if (PartName == FName(TEXT("VatRim")))
	{
		return VatRimColor();
	}
	if (PartName == FName(TEXT("RackPostL"))
		|| PartName == FName(TEXT("RackPostR"))
		|| PartName == FName(TEXT("RackCrossbar")))
	{
		return RackColor();
	}
	if (PartName == FName(TEXT("DyeBucket")))
	{
		return BucketColor();
	}
	return BasePlaceholderColor();
}
} // namespace

TArray<FLDItemAmount> ALDDyeVat::BuildCosts()
{
	// 木板做染缸缸体/晾布架、石头砌基座、纤维做滤布/绑绳。
	// Id 实查物品表：Plank 木板、Stone 石头、Fiber 纤维
	// 均存在。
	return { FLDItemAmount(TEXT("Plank"), 6),
		FLDItemAmount(TEXT("Stone"), 6),
		FLDItemAmount(TEXT("Fiber"), 4) };
}

const TArray<FLDPreviewPartLayout>& ALDDyeVat::GetPlaceholderPartLayouts()
{
	// 静态表只建一次：本体构造与建造 ghost 共用。正面朝
	// +X（染缸在后、晾布架在缸前）：石基座、两层木箍染缸
	// 缸体、缸沿、晾布架双立柱+横杆、缸侧染料桶。Cube
	// 100cm 边长缩放口径。BaseSlab 为基座，本体走继承的
	// Mesh 组件（见构造），ghost 按整表拼池内件形状一致。
	// 缸内染液面/晾架迷彩布片不在表内（空缸无液无布，
	// 预览与实放一致）。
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
		// 石基座约 180x150x12cm，座心高 6cm
		Add(TEXT("BaseSlab"), FVector(0.f, 0.f, 6.f),
			FVector(1.8f, 1.5f, 0.12f));
		// 染缸缸体下层约 96x96x52cm，层心高 38cm（座上起缸，
		// 缸体偏后 X- 向给晾布架留缸前空地）
		Add(TEXT("VatLower"), FVector(-24.f, 0.f, 38.f),
			FVector(0.96f, 0.96f, 0.52f));
		// 染缸缸体上层约 84x84x34cm，层心高 81cm（木箍收分）
		Add(TEXT("VatUpper"), FVector(-24.f, 0.f, 81.f),
			FVector(0.84f, 0.84f, 0.34f));
		// 缸沿约 92x92x8cm，沿心高 102cm（压住缸口一圈）
		Add(TEXT("VatRim"), FVector(-24.f, 0.f, 102.f),
			FVector(0.92f, 0.92f, 0.08f));
		// 晾布架双立柱约 8x8x130cm，缸前（X+ 向）两侧
		Add(TEXT("RackPostL"), FVector(58.f, -52.f, 65.f),
			FVector(0.08f, 0.08f, 1.3f));
		Add(TEXT("RackPostR"), FVector(58.f, 52.f, 65.f),
			FVector(0.08f, 0.08f, 1.3f));
		// 晾布架横杆约 8x112x8cm，柱顶横跨挂布
		Add(TEXT("RackCrossbar"), FVector(58.f, 0.f, 126.f),
			FVector(0.08f, 1.12f, 0.08f));
		// 缸侧染料桶约 36x36x42cm，基座边角放草药染料
		Add(TEXT("DyeBucket"), FVector(30.f, -56.f, 33.f),
			FVector(0.36f, 0.36f, 0.42f));
		return Table;
	}();
	return Layouts;
}

ALDDyeVat::ALDDyeVat()
{
	PrimaryActorTick.bCanEverTick = false; // 手机架构：低频定时器，不开 Tick

	// 旧单资源放置路径（ALDBuildPiece::TryPlace）的造价兜底；
	// 正式造价建议 BuildCosts()（木板+石头+纤维），待主线
	// 登记建造表
	CostResource = TEXT("Plank");
	CostAmount = 6;
	MaxHealth = SuggestedMaxHealth;
	Health = MaxHealth;

	// 基座走继承的 Mesh 组件（建造 ghost 预览/占位盒口径与之
	// 对齐）；本类无碰撞，交互与防穿靠 HitBox（同陶器坊口径：
	// 正式网格简单碰撞不可靠，不靠它挡射线）
	if (Mesh)
	{
		Mesh->SetCollisionEnabled(ECollisionEnabled::NoCollision);
		Mesh->SetCastShadow(false); // 默认均衡档阴影预算留给建筑/角色
	}

	// 拼装件走共享布局表（与建造 ghost 实形同表，见
	// GetPlaceholderPartLayouts）：BaseSlab 落到继承的
	// Mesh（位置/缩放按布局表），其余进 AssemblyParts。
	// 蓝图指定正式基座网格时 BeginPlay 不覆盖 Mesh。
	for (const FLDPreviewPartLayout& Layout : GetPlaceholderPartLayouts())
	{
		if (Layout.PartName == FName(TEXT("BaseSlab")))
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

	auto MakeStateMesh = [this](const TCHAR* Name) -> UStaticMeshComponent*
	{
		UStaticMeshComponent* Comp =
			CreateDefaultSubobject<UStaticMeshComponent>(Name);
		Comp->SetupAttachment(RootComponent);
		Comp->SetCollisionEnabled(ECollisionEnabled::NoCollision);
		Comp->SetCastShadow(false);
		Comp->SetMobility(EComponentMobility::Movable); // 状态显隐需 Movable
		return Comp;
	};
	// 缸内染液面：缸口内深灰绿扁块（约 72x72x6cm，液面心高
	// 96cm 略低于缸沿），缸内有本批/排队批次才显；不发光
	DyeLiquidMesh = MakeStateMesh(TEXT("DyeLiquidMesh"));
	DyeLiquidMesh->SetRelativeLocation(FVector(-24.f, 0.f, 96.f));
	DyeLiquidMesh->SetRelativeScale3D(FVector(0.72f, 0.72f, 0.06f));
	DyeLiquidMesh->SetVisibility(false);
	// 晾架迷彩布片两块：横杆下垂挂示意（约 6x44x62cm），
	// 有成品待取才显；不在 ghost 布局表内（空缸无布）
	for (int32 Index = 0; Index < 2; ++Index)
	{
		UStaticMeshComponent* ClothPiece = MakeStateMesh(
			*FString::Printf(TEXT("HangingClothMesh%d"), Index));
		const float Y = Index == 0 ? -26.f : 26.f;
		ClothPiece->SetRelativeLocation(FVector(58.f, Y, 92.f));
		ClothPiece->SetRelativeScale3D(FVector(0.06f, 0.44f, 0.62f));
		ClothPiece->SetVisibility(false);
		HangingClothMeshes.Add(ClothPiece);
	}
	HangingClothTintMaterials.SetNum(HangingClothMeshes.Num());

	HitBox = CreateDefaultSubobject<UBoxComponent>(TEXT("HitBox"));
	HitBox->SetupAttachment(RootComponent);
	// 染坊约宽 180cm、深 150cm、高 140cm（含晾布架）：盒体罩住
	// 整座染坊供射线命中与防穿缸，不挡感染者/战斗射线（染坊
	// 不是掩体，与陶器坊同口径，只多挡 Pawn 防玩家站进缸体）
	HitBox->InitBoxExtent(FVector(90.f, 75.f, 70.f));
	HitBox->SetRelativeLocation(FVector(0.f, 0.f, 70.f));
	HitBox->SetCollisionEnabled(ECollisionEnabled::QueryOnly);
	HitBox->SetCollisionObjectType(ECC_WorldStatic);
	HitBox->SetCollisionResponseToAllChannels(ECR_Ignore);
	HitBox->SetCollisionResponseToChannel(ECC_Visibility, ECR_Block);
	HitBox->SetCollisionResponseToChannel(ECC_Pawn, ECR_Block);
}

void ALDDyeVat::BeginPlay()
{
	Super::BeginPlay();
	if (DyeVatId.IsNone())
	{
		// 自建件/手工摆放没填 Id：按落点坐标派生（10cm 粒度，
		// 建造吸附 300cm 网格下同点叠放才会撞，见存档注释）
		const FVector Loc = GetActorLocation();
		DyeVatId = FName(*FString::Printf(TEXT("DyeVat_Built_%d_%d"),
			FMath::RoundToInt(Loc.X / 10.f), FMath::RoundToInt(Loc.Y / 10.f)));
	}
	// 新染坊空缸起步（读档后以存档为准 ApplySave 覆盖；存档
	// 字段/守卫见存档结构注释，集成升版前读档清零为已知缺口）
	CurrentKind = ELDDyeKind::None;
	CurrentRemainingSeconds = 0.f;
	QueuedKinds.Reset();
	ReadyDyedClothCount = 0;
	ReadyDyedSilkCount = 0;
	bPausedCached = false;
	EnsurePlaceholderVisuals();
	RefreshPausedCache(/*bBroadcast=*/false);
	RefreshVisual();
	RefreshTimer(); // 空缸不启表，投料后 LoadBatch 再启
}

void ALDDyeVat::EndPlay(const EEndPlayReason::Type EndPlayReason)
{
	GetWorldTimerManager().ClearTimer(DyeingTimer);
	Super::EndPlay(EndPlayReason);
}

bool ALDDyeVat::Interact(AActor* Interactor)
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
		return false; // 与陶器坊 Interact 同口径：距离校验在被交互方
	}
	RefreshPausedCache(/*bBroadcast=*/true); // 提示/分发前破损状态对齐当刻
	RefreshVisual(); // 玩家已在跟前，染液面/晾布片立即对齐当前状态
	if (OnDyeVatInteractRequested.IsBound())
	{
		// 集成方按修理/取货/投料优先级分发（见委托注释）；
		// 无可做动作时由集成方 Toast 说明（料不足/料仓满等），
		// 本类不碰背包也无法判断玩家带了什么
		OnDyeVatInteractRequested.Broadcast(this, Who);
		return true;
	}
	// 无监听不做免费兜底：投料/取货都要动背包（主角 Interact
	// 分支绑委托后正常玩法走不到这里）
	return false;
}

FText ALDDyeVat::GetStatusText() const
{
	// 优先级与集成方分发一致：破损修理 > 取成品 > 染色中/排队 > 投料
	if (IsBroken())
	{
		return FText::Format(
			FText::FromString(TEXT("染坊破损，修理后才能染色（待取迷彩布 x{0}、染色丝绸 x{1}）")),
			FText::AsNumber(ReadyDyedClothCount),
			FText::AsNumber(ReadyDyedSilkCount));
	}
	if (GetTotalReadyCount() > 0)
	{
		return FText::Format(
			FText::FromString(TEXT("取迷彩布 x{0}、染色丝绸 x{1}{2}")),
			FText::AsNumber(ReadyDyedClothCount),
			FText::AsNumber(ReadyDyedSilkCount),
			FText::FromString(HasCurrentBatch()
				? TEXT("（缸内染色中）") : TEXT("")));
	}
	if (IsWaitingForReadySpace())
	{
		return FText::FromString(TEXT("成品染好了，缸边堆满了，先取走成品"));
	}
	if (HasCurrentBatch())
	{
		return FText::Format(
			FText::FromString(TEXT("染色中（还剩约 {0} 秒，排队 {1} 批）")),
			FText::AsNumber(FMath::CeilToInt(GetCurrentRemainingSeconds())),
			FText::AsNumber(GetQueuedBatchCount()));
	}
	if (!QueuedKinds.IsEmpty())
	{
		return FText::Format(
			FText::FromString(TEXT("排队待染 {0} 批")),
			FText::AsNumber(GetQueuedBatchCount()));
	}
	return FText::Format(
		FText::FromString(TEXT("投布料 x{0} + 草药 x{1} 染迷彩布（约 {2} 秒出迷彩布 x{3}）")),
		FText::AsNumber(FMath::Max(ClothPerBatch, 1)),
		FText::AsNumber(FMath::Max(HerbPerClothBatch, 1)),
		FText::AsNumber(FMath::RoundToInt(FMath::Max(ClothDyeSeconds, 1.f))),
		FText::AsNumber(FMath::Max(DyedClothPerBatch, 1)));
}

bool ALDDyeVat::GetBatchRecipe(ELDDyeKind Kind, FName& OutInputItemId,
	int32& OutInputCount, int32& OutHerbCount,
	FName& OutOutputItemId, int32& OutOutputCount) const
{
	switch (Kind)
	{
	case ELDDyeKind::Cloth:
		OutInputItemId = ClothItemId;
		OutInputCount = FMath::Max(ClothPerBatch, 1);
		OutHerbCount = FMath::Max(HerbPerClothBatch, 1);
		OutOutputItemId = DyedClothItemId;
		OutOutputCount = FMath::Max(DyedClothPerBatch, 1);
		return true;
	case ELDDyeKind::Silk:
		OutInputItemId = SilkClothItemId;
		OutInputCount = FMath::Max(SilkPerBatch, 1);
		OutHerbCount = FMath::Max(HerbPerSilkBatch, 1);
		OutOutputItemId = DyedSilkItemId;
		OutOutputCount = FMath::Max(DyedSilkPerBatch, 1);
		return true;
	default:
		OutInputItemId = NAME_None;
		OutInputCount = 0;
		OutHerbCount = 0;
		OutOutputItemId = NAME_None;
		OutOutputCount = 0;
		return false;
	}
}

int32 ALDDyeVat::OutputCountForKind(ELDDyeKind Kind) const
{
	FName InputId;
	FName OutputId;
	int32 InputCount = 0;
	int32 HerbCount = 0;
	int32 OutputCount = 0;
	GetBatchRecipe(Kind, InputId, InputCount, HerbCount,
		OutputId, OutputCount);
	return OutputCount;
}

float ALDDyeVat::DyeSecondsForKind(ELDDyeKind Kind) const
{
	switch (Kind)
	{
	case ELDDyeKind::Cloth:
		return FMath::Max(ClothDyeSeconds, 1.f);
	case ELDDyeKind::Silk:
		return FMath::Max(SilkDyeSeconds, 1.f);
	default:
		return 0.f;
	}
}

int32 ALDDyeVat::GetReadyCount(ELDDyeKind Kind) const
{
	switch (Kind)
	{
	case ELDDyeKind::Cloth:
		return ReadyDyedClothCount;
	case ELDDyeKind::Silk:
		return ReadyDyedSilkCount;
	default:
		return GetTotalReadyCount();
	}
}

int32 ALDDyeVat::GetReservedReadyCount() const
{
	int32 Reserved = GetTotalReadyCount()
		+ OutputCountForKind(CurrentKind);
	for (ELDDyeKind Queued : QueuedKinds)
	{
		Reserved += OutputCountForKind(Queued);
	}
	return Reserved;
}

bool ALDDyeVat::CanLoadBatch(ELDDyeKind Kind, FString& OutReason) const
{
	if (Kind == ELDDyeKind::None)
	{
		OutReason = TEXT("没有可染的料");
		return false;
	}
	if (IsBroken())
	{
		OutReason = TEXT("染坊破损，修理后才能染色");
		return false;
	}
	if (QueuedKinds.Num() >= FMath::Max(QueueCapacity, 0)
		&& HasCurrentBatch())
	{
		// 缸空时投料直接开染不占排队位（QueueCapacity=0 也能
		// 单批直染）；缸内有本批时排队位满才拒绝
		OutReason = TEXT("染缸排队料仓满了，等染完一批再投");
		return false;
	}
	if (GetReservedReadyCount() + OutputCountForKind(Kind)
		> FMath::Max(ReadyCapacity, 1))
	{
		OutReason = TEXT("缸边成品堆满了，先取走成品再投料");
		return false;
	}
	OutReason.Reset();
	return true;
}

bool ALDDyeVat::LoadBatch(ELDDyeKind Kind, AActor* Interactor)
{
	FString Reason;
	if (!CanLoadBatch(Kind, Reason))
	{
		return false; // 破损/料仓满/成品仓预留满：不改状态，集成方退回已扣主料/草药
	}
	QueuedKinds.Add(Kind);
	StartNextBatchIfIdle(); // 缸空立即开染，本批离开队列
	RefreshPausedCache(/*bBroadcast=*/true);
	RefreshTimer();
	RefreshVisual();
	// 投料动了背包与料仓状态，标脏合并自动存（染色推进不
	// 标脏，口径见存档结构注释）
	ULDSaveSubsystem::MarkDirty(this);
	OnBatchLoaded.Broadcast(this, Interactor, Kind,
		GetQueuedBatchCount());
	OnDyeVatStateChanged.Broadcast(this);
	return true;
}

int32 ALDDyeVat::TakeReady(ELDDyeKind Kind, int32 Count, AActor* Interactor)
{
	int32& ReadyRef = Kind == ELDDyeKind::Silk
		? ReadyDyedSilkCount : ReadyDyedClothCount;
	if (Kind == ELDDyeKind::None)
	{
		return 0;
	}
	const int32 Taken = FMath::Min(FMath::Max(ReadyRef, 0),
		FMath::Max(Count, 0));
	if (Taken <= 0)
	{
		return 0; // 成品仓空/满包（容量 0）：不扣成品，剩余留缸
	}
	ReadyRef -= Taken;
	// 腾仓后染成待入仓的本批自动入仓续染（满仓暂停不吞料）
	CollectFinishedBatch();
	RefreshTimer();
	RefreshVisual();
	ULDSaveSubsystem::MarkDirty(this);
	OnReadyTaken.Broadcast(this, Interactor, Kind, Taken);
	OnDyeVatStateChanged.Broadcast(this);
	return Taken;
}

int32 ALDDyeVat::AddReady(ELDDyeKind Kind, int32 Units)
{
	if (Kind == ELDDyeKind::None || Units <= 0)
	{
		return 0;
	}
	int32& ReadyRef = Kind == ELDDyeKind::Silk
		? ReadyDyedSilkCount : ReadyDyedClothCount;
	const int32 FreeSpace = FMath::Max(
		FMath::Max(ReadyCapacity, 1) - GetTotalReadyCount(), 0);
	const int32 Added = FMath::Min(Units, FreeSpace);
	if (Added <= 0)
	{
		return 0;
	}
	ReadyRef += Added;
	RefreshVisual();
	OnDyeVatStateChanged.Broadcast(this);
	return Added;
}

void ALDDyeVat::SimulateSeconds(float Seconds, bool bIgnorePauses)
{
	const bool bPaused = bIgnorePauses
		? false : RefreshPausedCache(/*bBroadcast=*/true);
	const float Step = FMath::Max(CheckIntervalSeconds, 1.f);
	float Remaining = FMath::Max(Seconds, 0.f);
	int32 Guard = 0;
	while (Remaining > 0.f && Guard++ < 100000)
	{
		const float Dt = FMath::Min(Step, Remaining);
		StepDyeing(Dt, bPaused);
		Remaining -= Dt;
		if (bPaused || IsWaitingForReadySpace()
			|| (!HasCurrentBatch() && QueuedKinds.IsEmpty()))
		{
			break; // 破损暂停/成品仓满待入仓/缸空，后续步进无事可做
		}
	}
	RefreshTimer();
	RefreshVisual();
}

bool ALDDyeVat::RefreshPauseState()
{
	const bool bPaused = RefreshPausedCache(/*bBroadcast=*/true);
	if (!bPaused)
	{
		StartNextBatchIfIdle(); // 修理后排队批次立即开染
	}
	RefreshTimer();
	RefreshVisual();
	return bPaused;
}

float ALDDyeVat::GetCurrentProgress01() const
{
	if (!HasCurrentBatch())
	{
		return 0.f;
	}
	return FMath::Clamp(1.f - CurrentRemainingSeconds
		/ FMath::Max(DyeSecondsForKind(CurrentKind), 1.f), 0.f, 1.f);
}

bool ALDDyeVat::IsBroken() const
{
	// 破损线同陶器坊口径：耐久 <= 上限 30% 停工。
	// MaxHealth 异常（<=0）时按未破损处理不锁死设施
	return MaxHealth > 0.f
		&& Health <= MaxHealth * FMath::Clamp(BrokenHealthFraction, 0.f, 1.f);
}

FString ALDDyeVat::GetDemolishBlockReason() const
{
	if (HasCurrentBatch())
	{
		return IsWaitingForReadySpace()
			? TEXT("染缸里有染好的成品，先取走再拆除")
			: TEXT("染缸染色中，不能拆除（等这一批染完）");
	}
	if (!QueuedKinds.IsEmpty())
	{
		return FString::Printf(
			TEXT("染缸排队料仓还有 %d 批料，先染完再拆除"),
			QueuedKinds.Num());
	}
	if (GetTotalReadyCount() > 0)
	{
		return FString::Printf(
			TEXT("缸边还有成品 x%d，先取走再拆除"),
			GetTotalReadyCount());
	}
	return FString();
}

FLDDyeVatSaveData ALDDyeVat::ExportSave() const
{
	FLDDyeVatSaveData Data;
	Data.DyeVatId = DyeVatId;
	Data.Location = GetActorLocation();
	Data.Rotation = GetActorRotation();
	Data.Health = Health;
	Data.CurrentKind = CurrentKind;
	Data.CurrentRemainingSeconds = GetCurrentRemainingSeconds();
	Data.QueuedKinds = QueuedKinds;
	Data.ReadyDyedClothCount = ReadyDyedClothCount;
	Data.ReadyDyedSilkCount = ReadyDyedSilkCount;
	return Data;
}

void ALDDyeVat::ApplySave(const FLDDyeVatSaveData& Data)
{
	// DyeVatId 以本染坊配置/派生为准不被存档覆盖；
	// Location/Rotation 不传送（落点以建造重生/关卡为准，
	// 同陶器坊口径）；Health >=0 才钳制恢复（-1 未记录不覆盖）
	if (Data.Health >= 0.f)
	{
		Health = FMath::Clamp(Data.Health, 0.f, FMath::Max(MaxHealth, 1.f));
	}
	CurrentKind = Data.CurrentKind;
	CurrentRemainingSeconds = HasCurrentBatch()
		? FMath::Clamp(Data.CurrentRemainingSeconds, 0.f,
			FMath::Max(DyeSecondsForKind(CurrentKind), 1.f))
		: 0.f;
	QueuedKinds.Reset();
	for (ELDDyeKind Queued : Data.QueuedKinds)
	{
		if (Queued != ELDDyeKind::None
			&& QueuedKinds.Num() < FMath::Max(QueueCapacity, 0))
		{
			QueuedKinds.Add(Queued);
		}
	}
	ReadyDyedClothCount = FMath::Clamp(Data.ReadyDyedClothCount, 0,
		FMath::Max(ReadyCapacity, 1));
	ReadyDyedSilkCount = FMath::Clamp(Data.ReadyDyedSilkCount, 0,
		FMath::Max(ReadyCapacity, 1) - ReadyDyedClothCount);
	// 直接落状态不广播事件：读档恢复不该被任务/UI 误报成
	// 新事件（同陶器坊 ApplySave 口径），也不标脏。染成待
	// 入仓且仓内装得下时静默入仓（CollectFinishedBatch 会
	// 广播完成事件，读档路径不用它），再开染排队首批
	if (IsWaitingForReadySpace()
		&& GetTotalReadyCount() + OutputCountForKind(CurrentKind)
			<= FMath::Max(ReadyCapacity, 1))
	{
		if (CurrentKind == ELDDyeKind::Silk)
		{
			ReadyDyedSilkCount += OutputCountForKind(CurrentKind);
		}
		else
		{
			ReadyDyedClothCount += OutputCountForKind(CurrentKind);
		}
		CurrentKind = ELDDyeKind::None;
		CurrentRemainingSeconds = 0.f;
	}
	RefreshPausedCache(/*bBroadcast=*/false);
	StartNextBatchIfIdle();
	RefreshTimer();
	RefreshVisual();
}

bool ALDDyeVat::RefreshPausedCache(bool bBroadcast)
{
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

bool ALDDyeVat::StartNextBatchIfIdle()
{
	if (HasCurrentBatch() || QueuedKinds.IsEmpty() || IsBroken())
	{
		return false;
	}
	CurrentKind = QueuedKinds[0];
	QueuedKinds.RemoveAt(0);
	CurrentRemainingSeconds = DyeSecondsForKind(CurrentKind);
	return true;
}

bool ALDDyeVat::CollectFinishedBatch()
{
	if (!IsWaitingForReadySpace())
	{
		return false;
	}
	const int32 Produced = OutputCountForKind(CurrentKind);
	if (GetTotalReadyCount() + Produced
		> FMath::Max(ReadyCapacity, 1))
	{
		return false; // 成品仓满：本批留缸等待取货腾仓，不吞成品
	}
	const ELDDyeKind FinishedKind = CurrentKind;
	if (FinishedKind == ELDDyeKind::Silk)
	{
		ReadyDyedSilkCount += Produced;
	}
	else
	{
		ReadyDyedClothCount += Produced;
	}
	CurrentKind = ELDDyeKind::None;
	CurrentRemainingSeconds = 0.f;
	StartNextBatchIfIdle(); // 排队下一批自动续染
	// 只广播不标脏：一批完成标脏会让自动存周期写盘，缸内
	// 状态靠下一次存档捕获当刻值（见存档注释）
	OnBatchFinished.Broadcast(this, FinishedKind, Produced,
		ReadyDyedClothCount, ReadyDyedSilkCount);
	OnDyeVatStateChanged.Broadcast(this);
	return true;
}

void ALDDyeVat::DyeingCheck()
{
	const bool bPaused = RefreshPausedCache(/*bBroadcast=*/true);
	StepDyeing(FMath::Max(CheckIntervalSeconds, 1.f), bPaused);
	RefreshTimer(); // 缸空且排队空即停表，回到零轮询
	RefreshVisual();
}

void ALDDyeVat::StepDyeing(float DeltaSeconds, bool bPaused)
{
	if (DeltaSeconds <= 0.f || bPaused)
	{
		return; // 破损暂停：进度保留、不吞料，修理后自动继续
	}
	if (!HasCurrentBatch())
	{
		StartNextBatchIfIdle(); // 修理恢复/排队首批开染，本拍不计时
		return;
	}
	if (IsWaitingForReadySpace())
	{
		CollectFinishedBatch(); // 腾仓后入仓；仍满则留缸等待
		return;
	}
	CurrentRemainingSeconds = FMath::Max(
		CurrentRemainingSeconds - DeltaSeconds, 0.f);
	if (CurrentRemainingSeconds <= 0.f)
	{
		CollectFinishedBatch(); // 染成入仓+续染；仓满留缸
	}
}

void ALDDyeVat::RefreshTimer()
{
	UWorld* World = GetWorld();
	if (!World)
	{
		return;
	}
	// 跑表条件：在染本批未染成（破损暂停含在内，现查修理
	// 恢复）或排队待染（破损时等修理开染）。染成待入仓停表
	// 等取货腾仓触发 CollectFinishedBatch；空缸零轮询。
	const bool bShouldRun =
		(HasCurrentBatch() && !IsWaitingForReadySpace())
		|| (!HasCurrentBatch() && !QueuedKinds.IsEmpty());
	FTimerManager& Timers = World->GetTimerManager();
	if (!bShouldRun)
	{
		Timers.ClearTimer(DyeingTimer);
	}
	else if (!Timers.IsTimerActive(DyeingTimer))
	{
		const float Interval = FMath::Max(CheckIntervalSeconds, 1.f);
		// 首拍随机错峰：多座染坊不与陶器坊/织布机同帧齐跳
		Timers.SetTimer(DyeingTimer, this,
			&ALDDyeVat::DyeingCheck, Interval, /*bLoop=*/true,
			/*FirstDelay=*/FMath::FRandRange(0.1f, Interval));
	}
}

void ALDDyeVat::EnsurePlaceholderVisuals()
{
	// 引擎内置 Cube（100cm 边长，与陶器坊占位同口径）：正式
	// 网格未导入/未指定时仍有实体+末世染色，不隐形不白膜。
	// 加载失败静默（染坊数值照常运转）。
	UStaticMesh* Cube = LoadObject<UStaticMesh>(
		nullptr, TEXT("/Engine/BasicShapes/Cube.Cube"));
	if (!Cube)
	{
		return;
	}
	// 基座：蓝图已指定正式网格不动；否则占位 Cube+石灰褐
	// 染色（BeginPlay 先于建造组件占位盒检查，HasMesh 为真
	// 不会被通用占位盒覆盖，同陶器坊口径）
	if (Mesh && !Mesh->GetStaticMesh())
	{
		Mesh->SetStaticMesh(Cube);
		ApplyPlaceholderTint(BaseTintMaterial, Mesh, BasePlaceholderColor());
	}
	// 拼装件与布局表同序（BaseSlab 已落 Mesh 跳过）：按件名
	// 染色，蓝图已给组件指定网格时不覆盖
	int32 AssemblyIndex = 0;
	for (const FLDPreviewPartLayout& Layout : GetPlaceholderPartLayouts())
	{
		if (Layout.PartName == FName(TEXT("BaseSlab")))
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
	if (DyeLiquidMesh && !DyeLiquidMesh->GetStaticMesh())
	{
		DyeLiquidMesh->SetStaticMesh(Cube);
		ApplyPlaceholderTint(LiquidTintMaterial, DyeLiquidMesh,
			DyeLiquidColor());
	}
	for (int32 Index = 0; Index < HangingClothMeshes.Num(); ++Index)
	{
		UStaticMeshComponent* ClothPiece = HangingClothMeshes[Index];
		if (ClothPiece && !ClothPiece->GetStaticMesh())
		{
			ClothPiece->SetStaticMesh(Cube);
			ApplyPlaceholderTint(HangingClothTintMaterials[Index],
				ClothPiece,
				Index == 0 ? CamoClothColor() : CamoClothDarkColor());
		}
	}
}

void ALDDyeVat::RefreshVisual()
{
	if (DyeLiquidMesh)
	{
		// 缸内有本批或排队批次才有染液；空缸无液
		DyeLiquidMesh->SetVisibility(
			HasCurrentBatch() || !QueuedKinds.IsEmpty());
	}
	for (UStaticMeshComponent* ClothPiece : HangingClothMeshes)
	{
		if (ClothPiece)
		{
			ClothPiece->SetVisibility(GetTotalReadyCount() > 0);
		}
	}
}

void ALDDyeVat::ApplyPlaceholderTint(UMaterialInstanceDynamic*& Mid,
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
		// （与陶器坊占位色同口径；染液/布片不写 emissive，
		// 染缸不发光）
		Mid->SetVectorParameterValue(TEXT("Color"), Color);
		Mid->SetVectorParameterValue(TEXT("BaseColor"), Color);
		Mid->SetVectorParameterValue(TEXT("Tint"), Color);
	}
}

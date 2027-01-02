#include "World/LDStill.h"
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

DEFINE_LOG_CATEGORY_STATIC(LogLDStill, Log, All);

namespace
{
// 占位拼装色（灰黄/锈褐/旧木低饱和末世色，绝不白膜；
// FColor 为 sRGB，构造 FLinearColor 时转线性，与染坊
// 占位色同口径）。正式基座网格不染色，拼装件是常驻件
// 恒染色。
FLinearColor BasePlaceholderColor() { return FLinearColor(FColor(104, 96, 84)); }  // 石基座灰褐
FLinearColor FireboxColor() { return FLinearColor(FColor(92, 82, 72)); }           // 灶膛石砌灰
FLinearColor BoilerLowerColor() { return FLinearColor(FColor(118, 96, 70)); }      // 蒸馏锅下层锈铜褐
FLinearColor BoilerUpperColor() { return FLinearColor(FColor(104, 86, 64)); }      // 蒸馏锅上层收分
FLinearColor DomeCapColor() { return FLinearColor(FColor(88, 72, 54)); }           // 锅盖深褐
FLinearColor PipeColor() { return FLinearColor(FColor(128, 112, 84)); }            // 冷凝管旧铜灰
FLinearColor BarrelColor() { return FLinearColor(FColor(110, 88, 62)); }           // 冷却桶旧木
FLinearColor HoopColor() { return FLinearColor(FColor(78, 64, 46)); }              // 桶箍深木
FLinearColor TapColor() { return FLinearColor(FColor(96, 90, 82)); }               // 出酒嘴废铁灰
FLinearColor RackColor() { return FLinearColor(FColor(102, 84, 62)); }             // 支架旧木
FLinearColor CharcoalBinColor() { return FLinearColor(FColor(84, 72, 56)); }       // 炭料箱暗木
FLinearColor EmberGlowColor() { return FLinearColor(FColor(214, 128, 58)); }       // 炉火橙黄（emissive）
FLinearColor EmberGlowPausedColor() { return FLinearColor(FColor(138, 66, 48)); }  // 暂停暗红（火被压）
FLinearColor SmokeColor() { return FLinearColor(FColor(128, 124, 116)); }          // 烟件灰
FLinearColor BottlePileColor() { return FLinearColor(FColor(150, 108, 62)); }      // 成品酒瓶琥珀褐

// 布局表件名 -> 占位色（本体染色用；ghost 统一套绿/红
// 材质不读此表）。未知件名回退基座色不崩。
FLinearColor ColorForPart(const FName& PartName)
{
	if (PartName == FName(TEXT("Firebox")))
	{
		return FireboxColor();
	}
	if (PartName == FName(TEXT("BoilerLower")))
	{
		return BoilerLowerColor();
	}
	if (PartName == FName(TEXT("BoilerUpper")))
	{
		return BoilerUpperColor();
	}
	if (PartName == FName(TEXT("DomeCap")))
	{
		return DomeCapColor();
	}
	if (PartName == FName(TEXT("CondenserPipe")))
	{
		return PipeColor();
	}
	if (PartName == FName(TEXT("CondenserBarrel")))
	{
		return BarrelColor();
	}
	if (PartName == FName(TEXT("CondenserHoop")))
	{
		return HoopColor();
	}
	if (PartName == FName(TEXT("OutletTap")))
	{
		return TapColor();
	}
	if (PartName == FName(TEXT("SupportPostL"))
		|| PartName == FName(TEXT("SupportPostR")))
	{
		return RackColor();
	}
	if (PartName == FName(TEXT("CharcoalBin")))
	{
		return CharcoalBinColor();
	}
	return BasePlaceholderColor();
}
} // namespace

TArray<FLDItemAmount> ALDStill::BuildCosts()
{
	// 木板做木架/冷却桶、废铁做蒸馏锅/冷凝管、陶罐作
	// 接酒罐。Id 实查物品表：Plank 木板、Scrap 废铁、
	// ClayPot 陶罐（陶器坊成品）均存在。
	return { FLDItemAmount(TEXT("Plank"), 6),
		FLDItemAmount(TEXT("Scrap"), 6),
		FLDItemAmount(TEXT("ClayPot"), 1) };
}

const TArray<FLDPreviewPartLayout>& ALDStill::GetPlaceholderPartLayouts()
{
	// 静态表只建一次：本体构造与建造 ghost 共用。正面朝
	// +X（蒸馏锅在后、冷却桶在前侧）：石基座、灶膛、两层
	// 蒸馏锅、锅盖、斜置冷凝管、冷却桶+桶箍、出酒嘴、支架
	// 双柱、炭料箱。Cube 100cm 边长缩放口径。BaseSlab 为
	// 基座，本体走继承的 Mesh 组件（见构造），ghost 按整表
	// 拼池内件形状一致。灶口炉火光/烟件/成品酒瓶堆不在表
	// 内（空器无火无酒，预览与实放一致）。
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
		// 灶膛约 84x84x32cm，膛心高 28cm（座上起灶，偏后
		// X- 向给冷却桶留器前空地）
		Add(TEXT("Firebox"), FVector(-30.f, 0.f, 28.f),
			FVector(0.84f, 0.84f, 0.32f));
		// 蒸馏锅下层约 78x78x48cm，层心高 68cm（坐灶膛上）
		Add(TEXT("BoilerLower"), FVector(-30.f, 0.f, 68.f),
			FVector(0.78f, 0.78f, 0.48f));
		// 蒸馏锅上层约 64x64x24cm，层心高 104cm（收分）
		Add(TEXT("BoilerUpper"), FVector(-30.f, 0.f, 104.f),
			FVector(0.64f, 0.64f, 0.24f));
		// 锅盖约 44x44x12cm，盖心高 122cm（压住锅口）
		Add(TEXT("DomeCap"), FVector(-30.f, 0.f, 122.f),
			FVector(0.44f, 0.44f, 0.12f));
		// 冷凝管约 95x10x10cm，锅盖斜向冷却桶（pitch 斜置，
		// 蒸汽冷凝顺管下流）
		Add(TEXT("CondenserPipe"), FVector(12.f, -18.f, 116.f),
			FVector(0.95f, 0.10f, 0.10f), FRotator(-12.f, -18.f, 0.f));
		// 冷却桶约 52x52x80cm，桶心高 52cm（器前侧冷水桶）
		Add(TEXT("CondenserBarrel"), FVector(58.f, -34.f, 52.f),
			FVector(0.52f, 0.52f, 0.80f));
		// 冷却桶箍约 56x56x6cm，箍心高 78cm（套桶身上部）
		Add(TEXT("CondenserHoop"), FVector(58.f, -34.f, 78.f),
			FVector(0.56f, 0.56f, 0.06f));
		// 出酒嘴约 18x8x8cm，冷却桶正面下部接酒口
		Add(TEXT("OutletTap"), FVector(88.f, -34.f, 30.f),
			FVector(0.18f, 0.08f, 0.08f));
		// 支架双立柱约 7x7x110cm，冷凝管下两侧撑管
		Add(TEXT("SupportPostL"), FVector(18.f, -44.f, 55.f),
			FVector(0.07f, 0.07f, 1.10f));
		Add(TEXT("SupportPostR"), FVector(18.f, 8.f, 55.f),
			FVector(0.07f, 0.07f, 1.10f));
		// 炭料箱约 44x36x24cm，基座边角放木炭燃料
		Add(TEXT("CharcoalBin"), FVector(34.f, 52.f, 24.f),
			FVector(0.44f, 0.36f, 0.24f));
		return Table;
	}();
	return Layouts;
}

ALDStill::ALDStill()
{
	PrimaryActorTick.bCanEverTick = false; // 手机架构：低频定时器，不开 Tick

	// 旧单资源放置路径（ALDBuildPiece::TryPlace）的造价兜底；
	// 正式造价 BuildCosts()（木板+废铁+陶罐）
	CostResource = TEXT("Plank");
	CostAmount = 6;
	MaxHealth = SuggestedMaxHealth;
	Health = MaxHealth;

	// 基座走继承的 Mesh 组件（建造 ghost 预览/占位盒口径与之
	// 对齐）；本类无碰撞，交互与防穿靠 HitBox（同染坊口径：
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
	// 灶口炉火光：灶膛正面 emissive 扁块（约 6x50x20cm），
	// 蒸馏中才显；不在 ghost 布局表内（空器无火）
	EmberGlowMesh = MakeStateMesh(TEXT("EmberGlowMesh"));
	EmberGlowMesh->SetRelativeLocation(FVector(14.f, 0.f, 28.f));
	EmberGlowMesh->SetRelativeScale3D(FVector(0.06f, 0.50f, 0.20f));
	EmberGlowMesh->SetVisibility(false);
	// 烟件三块：锅盖上方升腾示意，蒸馏中+玩家近距才显
	for (int32 Index = 0; Index < 3; ++Index)
	{
		UStaticMeshComponent* Smoke = MakeStateMesh(
			*FString::Printf(TEXT("SmokeMesh%d"), Index));
		const float F = static_cast<float>(Index);
		Smoke->SetRelativeLocation(FVector(-30.f - 6.f * F, 4.f * F,
			142.f + 30.f * F));
		const float S = 0.20f + 0.09f * F;
		Smoke->SetRelativeScale3D(FVector(S, S, S * 0.8f));
		Smoke->SetVisibility(false);
		SmokeMeshes.Add(Smoke);
	}
	SmokeTintMaterials.SetNum(SmokeMeshes.Num());
	// 成品酒瓶堆：器侧琥珀瓶堆，有待取烈酒才显；不在 ghost
	// 布局表内（空器无酒，与实放一致）
	BottlePileMesh = MakeStateMesh(TEXT("BottlePileMesh"));
	BottlePileMesh->SetRelativeLocation(FVector(58.f, 42.f, 18.f));
	BottlePileMesh->SetRelativeScale3D(FVector(0.40f, 0.30f, 0.24f));
	BottlePileMesh->SetVisibility(false);

	// 炉火点光源：灶口前方暖光，无阴影全档不开（见头文件
	// 类注释）；默认隐藏，RefreshVisual 按蒸馏+距离开关
	StillLight = CreateDefaultSubobject<UPointLightComponent>(TEXT("StillLight"));
	StillLight->SetupAttachment(RootComponent);
	StillLight->SetRelativeLocation(FVector(30.f, 0.f, 60.f));
	StillLight->SetMobility(EComponentMobility::Movable);
	StillLight->SetCastShadows(false);
	StillLight->SetIntensity(LightIntensity);
	StillLight->SetAttenuationRadius(LightRadius);
	StillLight->SetLightColor(FLinearColor(FColor(255, 160, 75)));
	StillLight->SetVisibility(false);

	HitBox = CreateDefaultSubobject<UBoxComponent>(TEXT("HitBox"));
	HitBox->SetupAttachment(RootComponent);
	// 蒸馏器约宽 180cm、深 150cm、高 150cm（含烟件下沿）：
	// 盒体罩住整座蒸馏器供射线命中与防穿器，不挡感染者/
	// 战斗射线（蒸馏器不是掩体，与染坊同口径，只多挡 Pawn
	// 防玩家站进器体）
	HitBox->InitBoxExtent(FVector(90.f, 75.f, 75.f));
	HitBox->SetRelativeLocation(FVector(0.f, 0.f, 75.f));
	HitBox->SetCollisionEnabled(ECollisionEnabled::QueryOnly);
	HitBox->SetCollisionObjectType(ECC_WorldStatic);
	HitBox->SetCollisionResponseToAllChannels(ECR_Ignore);
	HitBox->SetCollisionResponseToChannel(ECC_Visibility, ECR_Block);
	HitBox->SetCollisionResponseToChannel(ECC_Pawn, ECR_Block);
}

void ALDStill::BeginPlay()
{
	Super::BeginPlay();
	if (StillId.IsNone())
	{
		// 自建件/手工摆放没填 Id：按落点坐标派生（10cm 粒度，
		// 建造吸附 300cm 网格下同点叠放才会撞，见存档注释）
		const FVector Loc = GetActorLocation();
		StillId = FName(*FString::Printf(TEXT("Still_Built_%d_%d"),
			FMath::RoundToInt(Loc.X / 10.f), FMath::RoundToInt(Loc.Y / 10.f)));
	}
	// 新蒸馏器空器起步（读档后以存档为准 ApplySave 覆盖）
	bHasCurrentBatch = false;
	CurrentRemainingSeconds = 0.f;
	QueuedBatches = 0;
	ReadySpiritsCount = 0;
	bAcidRainPaused = false;
	bPausedCached = false;
	EnsurePlaceholderVisuals();
	RefreshPausedCache(/*bBroadcast=*/false);
	RefreshVisual();
	RefreshTimer(); // 空器不启表，投料后 LoadBatch 再启
}

void ALDStill::EndPlay(const EEndPlayReason::Type EndPlayReason)
{
	GetWorldTimerManager().ClearTimer(DistillingTimer);
	Super::EndPlay(EndPlayReason);
}

bool ALDStill::Interact(AActor* Interactor)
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
		return false; // 与染坊 Interact 同口径：距离校验在被交互方
	}
	RefreshPausedCache(/*bBroadcast=*/true); // 提示/分发前破损/酸雨状态对齐当刻
	RefreshVisual(); // 玩家已在跟前，炉火光/酒瓶堆立即对齐当前状态
	if (OnStillInteractRequested.IsBound())
	{
		// 集成方按修理/取酒/投料优先级分发（见委托注释）；
		// 无可做动作时由集成方 Toast 说明（料不足/料仓满等），
		// 本类不碰背包也无法判断玩家带了什么
		OnStillInteractRequested.Broadcast(this, Who);
		return true;
	}
	// 无监听不做免费兜底：投料/取酒都要动背包（主角 Interact
	// 分支绑委托后正常玩法走不到这里）
	return false;
}

FText ALDStill::GetStatusText() const
{
	// 优先级与集成方分发一致：破损修理 > 取烈酒 > 蒸馏中/排队 > 投料
	if (IsBroken())
	{
		return FText::Format(
			FText::FromString(TEXT("蒸馏器破损，修理后才能蒸馏（待取烈酒 x{0}）")),
			FText::AsNumber(ReadySpiritsCount));
	}
	if (ReadySpiritsCount > 0)
	{
		return FText::Format(
			FText::FromString(TEXT("取烈酒 x{0}{1}")),
			FText::AsNumber(ReadySpiritsCount),
			FText::FromString(bHasCurrentBatch
				? TEXT("（器内蒸馏中）") : TEXT("")));
	}
	if (IsWaitingForReadySpace())
	{
		return FText::FromString(TEXT("烈酒蒸好了，器边堆满了，先取走烈酒"));
	}
	if (bHasCurrentBatch)
	{
		if (bAcidRainPaused)
		{
			return FText::Format(
				FText::FromString(TEXT("酸雨暂停蒸馏（还剩约 {0} 秒，排队 {1} 批，雨停自动继续）")),
				FText::AsNumber(FMath::CeilToInt(GetCurrentRemainingSeconds())),
				FText::AsNumber(GetQueuedBatchCount()));
		}
		return FText::Format(
			FText::FromString(TEXT("蒸馏中（还剩约 {0} 秒，排队 {1} 批）")),
			FText::AsNumber(FMath::CeilToInt(GetCurrentRemainingSeconds())),
			FText::AsNumber(GetQueuedBatchCount()));
	}
	if (QueuedBatches > 0)
	{
		return FText::Format(
			FText::FromString(TEXT("排队待蒸 {0} 批{1}")),
			FText::AsNumber(GetQueuedBatchCount()),
			FText::FromString(bAcidRainPaused
				? TEXT("（酸雨暂停，雨停开蒸）") : TEXT("")));
	}
	return FText::Format(
		FText::FromString(TEXT("投发酵酿 x{0} + 木炭 x{1} 蒸烈酒（约 {2} 秒出烈酒 x{3}）")),
		FText::AsNumber(FMath::Max(BrewPerBatch, 1)),
		FText::AsNumber(FMath::Max(CharcoalPerBatch, 1)),
		FText::AsNumber(FMath::RoundToInt(FMath::Max(DistillSeconds, 1.f))),
		FText::AsNumber(FMath::Max(SpiritsPerBatch, 1)));
}

int32 ALDStill::GetReservedReadyCount() const
{
	const int32 PerBatch = FMath::Max(SpiritsPerBatch, 1);
	return ReadySpiritsCount
		+ (bHasCurrentBatch ? PerBatch : 0)
		+ FMath::Max(QueuedBatches, 0) * PerBatch;
}

bool ALDStill::CanLoadBatch(FString& OutReason) const
{
	if (IsBroken())
	{
		OutReason = TEXT("蒸馏器破损，修理后才能蒸馏");
		return false;
	}
	if (QueuedBatches >= FMath::Max(QueueCapacity, 0)
		&& bHasCurrentBatch)
	{
		// 器空时投料直接开蒸不占排队位（QueueCapacity=0 也能
		// 单批直蒸）；器内有本批时排队位满才拒绝。酸雨时器空
		// 投料先入排队（StartNextBatchIfIdle 暂停不开蒸），
		// 排队位按 QueuedBatches 计、满则拒绝（见 LoadBatch）
		OutReason = TEXT("蒸馏器排队料仓满了，等蒸完一批再投");
		return false;
	}
	if (!bHasCurrentBatch && IsPaused()
		&& QueuedBatches >= FMath::Max(QueueCapacity, 0))
	{
		// 酸雨暂停且器空：投料只能入排队，排队满（含容量 0）
		// 拒绝，防投料入队超容
		OutReason = TEXT("酸雨暂停蒸馏，排队料仓也满了，等雨停再投");
		return false;
	}
	if (GetReservedReadyCount() + FMath::Max(SpiritsPerBatch, 1)
		> FMath::Max(ReadyCapacity, 1))
	{
		OutReason = TEXT("器边烈酒堆满了，先取走烈酒再投料");
		return false;
	}
	OutReason.Reset();
	return true;
}

bool ALDStill::LoadBatch(AActor* Interactor)
{
	RefreshPausedCache(/*bBroadcast=*/true); // 预检/开蒸判定前酸雨状态对齐当刻
	FString Reason;
	if (!CanLoadBatch(Reason))
	{
		return false; // 破损/料仓满/成品仓预留满：不改状态，集成方退回已扣发酵酿/木炭
	}
	++QueuedBatches;
	StartNextBatchIfIdle(); // 器空且未暂停立即开蒸，本批离开队列
	RefreshTimer();
	RefreshVisual();
	// 投料动了背包与料仓状态，标脏合并自动存（蒸馏推进不
	// 标脏，口径见存档结构注释）
	ULDSaveSubsystem::MarkDirty(this);
	OnBatchLoaded.Broadcast(this, Interactor, GetQueuedBatchCount());
	OnStillStateChanged.Broadcast(this);
	return true;
}

int32 ALDStill::TakeReady(int32 Count, AActor* Interactor)
{
	const int32 Taken = FMath::Min(FMath::Max(ReadySpiritsCount, 0),
		FMath::Max(Count, 0));
	if (Taken <= 0)
	{
		return 0; // 成品仓空/满包（容量 0）：不扣烈酒，剩余留器
	}
	ReadySpiritsCount -= Taken;
	// 腾仓后蒸成待入仓的本批自动入仓续蒸（满仓暂停不吞料）
	CollectFinishedBatch();
	RefreshTimer();
	RefreshVisual();
	ULDSaveSubsystem::MarkDirty(this);
	OnReadyTaken.Broadcast(this, Interactor, Taken);
	OnStillStateChanged.Broadcast(this);
	return Taken;
}

int32 ALDStill::AddReady(int32 Units)
{
	if (Units <= 0)
	{
		return 0;
	}
	const int32 FreeSpace = FMath::Max(
		FMath::Max(ReadyCapacity, 1) - ReadySpiritsCount, 0);
	const int32 Added = FMath::Min(Units, FreeSpace);
	if (Added <= 0)
	{
		return 0;
	}
	ReadySpiritsCount += Added;
	RefreshVisual();
	OnStillStateChanged.Broadcast(this);
	return Added;
}

void ALDStill::SimulateSeconds(float Seconds, bool bIgnorePauses)
{
	const bool bPaused = bIgnorePauses
		? false : RefreshPausedCache(/*bBroadcast=*/true);
	if (bIgnorePauses)
	{
		// 假定完好无酸雨：排队首批先开蒸（StartNextBatchIfIdle
		// 查 IsPaused 含破损，忽略暂停模拟直接落状态）
		if (!bHasCurrentBatch && QueuedBatches > 0)
		{
			--QueuedBatches;
			bHasCurrentBatch = true;
			CurrentRemainingSeconds = FMath::Max(DistillSeconds, 1.f);
		}
	}
	const float Step = FMath::Max(CheckIntervalSeconds, 1.f);
	float Remaining = FMath::Max(Seconds, 0.f);
	int32 Guard = 0;
	while (Remaining > 0.f && Guard++ < 100000)
	{
		const float Dt = FMath::Min(Step, Remaining);
		StepDistilling(Dt, bPaused);
		Remaining -= Dt;
		if (bPaused || IsWaitingForReadySpace()
			|| (!bHasCurrentBatch && QueuedBatches <= 0))
		{
			break; // 破损/酸雨暂停/成品仓满待入仓/器空，后续步进无事可做
		}
		if (bIgnorePauses && !bHasCurrentBatch && QueuedBatches > 0)
		{
			--QueuedBatches;
			bHasCurrentBatch = true;
			CurrentRemainingSeconds = FMath::Max(DistillSeconds, 1.f);
		}
	}
	RefreshTimer();
	RefreshVisual();
}

bool ALDStill::RefreshPauseState()
{
	const bool bPaused = RefreshPausedCache(/*bBroadcast=*/true);
	if (!bPaused)
	{
		StartNextBatchIfIdle(); // 修理/酸雨停后排队批次立即开蒸
	}
	RefreshTimer();
	RefreshVisual();
	return bPaused;
}

float ALDStill::GetCurrentProgress01() const
{
	if (!bHasCurrentBatch)
	{
		return 0.f;
	}
	return FMath::Clamp(1.f - CurrentRemainingSeconds
		/ FMath::Max(DistillSeconds, 1.f), 0.f, 1.f);
}

bool ALDStill::IsBroken() const
{
	// 破损线同染坊口径：耐久 <= 上限 30% 停工。
	// MaxHealth 异常（<=0）时按未破损处理不锁死设施
	return MaxHealth > 0.f
		&& Health <= MaxHealth * FMath::Clamp(BrokenHealthFraction, 0.f, 1.f);
}

float ALDStill::GetLightAttractionBonusAt(const FVector& Location) const
{
	const float Bonus = GetAttractionBonus();
	if (Bonus <= 0.f)
	{
		return 0.f;
	}
	const float Dist = FVector::Dist2D(Location, GetActorLocation());
	const float Full = FMath::Max(AttractionFullRadius, 0.f);
	// 外半径填反（<= 满额半径）时钳到满额+1 防除零/负衰减
	const float Outer = FMath::Max(AttractionOuterRadius, Full + 1.f);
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

FString ALDStill::GetDemolishBlockReason() const
{
	if (bHasCurrentBatch)
	{
		return IsWaitingForReadySpace()
			? TEXT("蒸馏器里有蒸好的烈酒，先取走再拆除")
			: TEXT("蒸馏器蒸馏中，不能拆除（等这一批蒸完）");
	}
	if (QueuedBatches > 0)
	{
		return FString::Printf(
			TEXT("蒸馏器排队料仓还有 %d 批料，先蒸完再拆除"),
			QueuedBatches);
	}
	if (ReadySpiritsCount > 0)
	{
		return FString::Printf(
			TEXT("器边还有烈酒 x%d，先取走再拆除"),
			ReadySpiritsCount);
	}
	return FString();
}

FLDStillSaveData ALDStill::ExportSave() const
{
	FLDStillSaveData Data;
	Data.StillId = StillId;
	Data.Location = GetActorLocation();
	Data.Rotation = GetActorRotation();
	Data.Health = Health;
	Data.bHasCurrentBatch = bHasCurrentBatch;
	Data.CurrentRemainingSeconds = GetCurrentRemainingSeconds();
	Data.QueuedBatches = QueuedBatches;
	Data.ReadySpiritsCount = ReadySpiritsCount;
	return Data;
}

void ALDStill::ApplySave(const FLDStillSaveData& Data)
{
	// StillId 以本蒸馏器配置/派生为准不被存档覆盖；
	// Location/Rotation 不传送（落点以建造重生/关卡为准，
	// 同染坊口径）；Health >=0 才钳制恢复（-1 未记录不覆盖）
	if (Data.Health >= 0.f)
	{
		Health = FMath::Clamp(Data.Health, 0.f, FMath::Max(MaxHealth, 1.f));
	}
	bHasCurrentBatch = Data.bHasCurrentBatch;
	CurrentRemainingSeconds = bHasCurrentBatch
		? FMath::Clamp(Data.CurrentRemainingSeconds, 0.f,
			FMath::Max(DistillSeconds, 1.f))
		: 0.f;
	QueuedBatches = FMath::Clamp(Data.QueuedBatches, 0,
		FMath::Max(QueueCapacity, 0));
	ReadySpiritsCount = FMath::Clamp(Data.ReadySpiritsCount, 0,
		FMath::Max(ReadyCapacity, 1));
	// 直接落状态不广播事件：读档恢复不该被任务/UI 误报成
	// 新事件（同染坊 ApplySave 口径），也不标脏。蒸成待
	// 入仓且仓内装得下时静默入仓（CollectFinishedBatch 会
	// 广播完成事件，读档路径不用它），再开蒸排队首批
	if (IsWaitingForReadySpace()
		&& ReadySpiritsCount + FMath::Max(SpiritsPerBatch, 1)
			<= FMath::Max(ReadyCapacity, 1))
	{
		ReadySpiritsCount += FMath::Max(SpiritsPerBatch, 1);
		bHasCurrentBatch = false;
		CurrentRemainingSeconds = 0.f;
	}
	RefreshPausedCache(/*bBroadcast=*/false);
	StartNextBatchIfIdle();
	RefreshTimer();
	RefreshVisual();
}

bool ALDStill::RefreshPausedCache(bool bBroadcast)
{
	// 酸雨自查（同陶器坊口径）：查主角酸雨组件，普通雨不
	// 暂停、不查天气系统；找不到主角/组件按无酸雨处理
	bAcidRainPaused = false;
	if (APawn* Pawn = UGameplayStatics::GetPlayerPawn(this, 0))
	{
		if (const ULDAcidRainComponent* AcidRain =
			Pawn->FindComponentByClass<ULDAcidRainComponent>())
		{
			bAcidRainPaused = AcidRain->IsAcidRaining();
		}
	}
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

bool ALDStill::StartNextBatchIfIdle()
{
	if (bHasCurrentBatch || QueuedBatches <= 0 || IsPaused())
	{
		return false;
	}
	--QueuedBatches;
	bHasCurrentBatch = true;
	CurrentRemainingSeconds = FMath::Max(DistillSeconds, 1.f);
	return true;
}

bool ALDStill::CollectFinishedBatch()
{
	if (!IsWaitingForReadySpace())
	{
		return false;
	}
	const int32 Produced = FMath::Max(SpiritsPerBatch, 1);
	if (ReadySpiritsCount + Produced
		> FMath::Max(ReadyCapacity, 1))
	{
		return false; // 成品仓满：本批留器等待取酒腾仓，不吞成品
	}
	ReadySpiritsCount += Produced;
	bHasCurrentBatch = false;
	CurrentRemainingSeconds = 0.f;
	StartNextBatchIfIdle(); // 排队下一批自动续蒸（暂停时不开蒸）
	// 只广播不标脏：一批完成标脏会让自动存周期写盘，器内
	// 状态靠下一次存档捕获当刻值（见存档注释）
	OnBatchFinished.Broadcast(this, Produced, ReadySpiritsCount);
	OnStillStateChanged.Broadcast(this);
	return true;
}

void ALDStill::DistillingCheck()
{
	const bool bPaused = RefreshPausedCache(/*bBroadcast=*/true);
	StepDistilling(FMath::Max(CheckIntervalSeconds, 1.f), bPaused);
	RefreshTimer(); // 器空且排队空即停表，回到零轮询
	RefreshVisual();
}

void ALDStill::StepDistilling(float DeltaSeconds, bool bPaused)
{
	if (DeltaSeconds <= 0.f || bPaused)
	{
		return; // 破损/酸雨暂停：进度保留、不吞料，恢复自动继续
	}
	if (!bHasCurrentBatch)
	{
		StartNextBatchIfIdle(); // 修理/酸雨停恢复/排队首批开蒸，本拍不计时
		return;
	}
	if (IsWaitingForReadySpace())
	{
		CollectFinishedBatch(); // 腾仓后入仓；仍满则留器等待
		return;
	}
	CurrentRemainingSeconds = FMath::Max(
		CurrentRemainingSeconds - DeltaSeconds, 0.f);
	if (CurrentRemainingSeconds <= 0.f)
	{
		CollectFinishedBatch(); // 蒸成入仓+续蒸；仓满留器
	}
}

void ALDStill::RefreshTimer()
{
	UWorld* World = GetWorld();
	if (!World)
	{
		return;
	}
	// 跑表条件：在蒸本批未蒸成（破损/酸雨暂停含在内，现查
	// 修理/雨停恢复）或排队待蒸（暂停时等恢复开蒸）。蒸成
	// 待入仓停表等取酒腾仓触发 CollectFinishedBatch；空器
	// 零轮询。
	const bool bShouldRun =
		(bHasCurrentBatch && !IsWaitingForReadySpace())
		|| (!bHasCurrentBatch && QueuedBatches > 0);
	FTimerManager& Timers = World->GetTimerManager();
	if (!bShouldRun)
	{
		Timers.ClearTimer(DistillingTimer);
	}
	else if (!Timers.IsTimerActive(DistillingTimer))
	{
		const float Interval = FMath::Max(CheckIntervalSeconds, 1.f);
		// 首拍随机错峰：多座蒸馏器不与染坊/陶器坊同帧齐跳
		Timers.SetTimer(DistillingTimer, this,
			&ALDStill::DistillingCheck, Interval, /*bLoop=*/true,
			/*FirstDelay=*/FMath::FRandRange(0.1f, Interval));
	}
}

void ALDStill::EnsurePlaceholderVisuals()
{
	// 引擎内置 Cube（100cm 边长，与染坊占位同口径）：正式
	// 网格未导入/未指定时仍有实体+末世染色，不隐形不白膜。
	// 加载失败静默（蒸馏器数值照常运转）。
	UStaticMesh* Cube = LoadObject<UStaticMesh>(
		nullptr, TEXT("/Engine/BasicShapes/Cube.Cube"));
	if (!Cube)
	{
		return;
	}
	// 基座：蓝图已指定正式网格不动；否则占位 Cube+石灰褐
	// 染色（BeginPlay 先于建造组件占位盒检查，HasMesh 为真
	// 不会被通用占位盒覆盖，同染坊口径）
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
	if (EmberGlowMesh && !EmberGlowMesh->GetStaticMesh())
	{
		EmberGlowMesh->SetStaticMesh(Cube);
		ApplyPlaceholderTint(EmberGlowTintMaterial, EmberGlowMesh,
			EmberGlowColor(), /*bEmissive=*/true);
	}
	for (int32 Index = 0; Index < SmokeMeshes.Num(); ++Index)
	{
		UStaticMeshComponent* Smoke = SmokeMeshes[Index];
		if (Smoke && !Smoke->GetStaticMesh())
		{
			Smoke->SetStaticMesh(Cube);
			ApplyPlaceholderTint(SmokeTintMaterials[Index],
				Smoke, SmokeColor());
		}
	}
	if (BottlePileMesh && !BottlePileMesh->GetStaticMesh())
	{
		BottlePileMesh->SetStaticMesh(Cube);
		ApplyPlaceholderTint(BottlePileTintMaterial, BottlePileMesh,
			BottlePileColor());
	}
}

void ALDStill::RefreshVisual()
{
	const bool bDistilling = IsDistilling();
	// 玩家距离裁剪：远于 VisualCullDistance 关光源+烟件
	// （蒸馏照常）；找不到玩家按远距处理（光源不常亮）
	bool bPlayerNear = false;
	if (APawn* Pawn = UGameplayStatics::GetPlayerPawn(this, 0))
	{
		bPlayerNear = FVector::Dist2D(Pawn->GetActorLocation(),
			GetActorLocation()) <= VisualCullDistance;
	}
	if (EmberGlowMesh)
	{
		EmberGlowMesh->SetVisibility(bDistilling);
		if (bDistilling)
		{
			// 炉火状态色：酸雨/破损暂停暗红（火被压）> 蒸馏
			// 橙黄（普通雨不停、火还在烧、保持橙黄）
			ApplyPlaceholderTint(EmberGlowTintMaterial, EmberGlowMesh,
				IsPaused() ? EmberGlowPausedColor() : EmberGlowColor(),
				/*bEmissive=*/true);
		}
	}
	for (UStaticMeshComponent* Smoke : SmokeMeshes)
	{
		if (Smoke)
		{
			Smoke->SetVisibility(bDistilling && bPlayerNear);
		}
	}
	if (StillLight)
	{
		// 光源参数按当前属性对齐（蓝图改过强度/半径时生效）；
		// 只在可见时写，远距不做无用功。仅蒸馏中亮（暂停含
		// 在蒸馏内、炉火未熄，同陶器坊口径）
		const bool bLightOn = bDistilling && bPlayerNear;
		StillLight->SetVisibility(bLightOn);
		if (bLightOn)
		{
			StillLight->SetIntensity(LightIntensity);
			StillLight->SetAttenuationRadius(LightRadius);
		}
	}
	if (BottlePileMesh)
	{
		BottlePileMesh->SetVisibility(ReadySpiritsCount > 0);
	}
}

void ALDStill::ApplyPlaceholderTint(UMaterialInstanceDynamic*& Mid,
	UStaticMeshComponent* MeshComp, const FLinearColor& Color,
	bool bEmissive)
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
		// （与染坊占位色同口径）
		Mid->SetVectorParameterValue(TEXT("Color"), Color);
		Mid->SetVectorParameterValue(TEXT("BaseColor"), Color);
		Mid->SetVectorParameterValue(TEXT("Tint"), Color);
		if (bEmissive)
		{
			// 炉火自发光：母材质带同名参数才生效，无则靠 Color
			// 橙黄本身示意（不依赖 emissive 也不白膜）
			Mid->SetVectorParameterValue(TEXT("EmissiveColor"), Color);
			Mid->SetScalarParameterValue(TEXT("EmissiveIntensity"), 2.f);
		}
	}
}

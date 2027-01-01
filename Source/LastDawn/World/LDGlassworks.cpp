#include "World/LDGlassworks.h"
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

DEFINE_LOG_CATEGORY_STATIC(LogLDGlassworks, Log, All);

namespace
{
// 占位拼装色（灰黄/锈褐低饱和末世色，绝不白膜；FColor 为
// sRGB，构造 FLinearColor 时转线性，与土窑占位色同口径）。
// 正式基座网格不染色，拼装件是常驻件恒染色。
FLinearColor BasePlaceholderColor() { return FLinearColor(FColor(104, 96, 84)); }  // 石基座灰褐
FLinearColor FurnaceLowerColor() { return FLinearColor(FColor(108, 94, 78)); }     // 熔炉膛下层土石
FLinearColor FurnaceUpperColor() { return FLinearColor(FColor(94, 84, 70)); }      // 熔炉膛上层（烟熏渐深）
FLinearColor ChimneyColor() { return FLinearColor(FColor(82, 74, 62)); }           // 烟囱深灰褐
FLinearColor RackColor() { return FLinearColor(FColor(96, 78, 62)); }              // 吹管架锈褐废铁
FLinearColor BlowpipeColor() { return FLinearColor(FColor(70, 68, 66)); }          // 吹管暗钢灰
FLinearColor MouthColor() { return FLinearColor(FColor(24, 20, 16)); }             // 炉口黑洞面
FLinearColor MeltGlowColor() { return FLinearColor(FColor(240, 140, 40)); }        // 熔体橙黄
FLinearColor MeltGlowPausedColor() { return FLinearColor(FColor(128, 52, 30)); }   // 酸雨/破损暂停暗红
FLinearColor SmokeColor() { return FLinearColor(FColor(128, 124, 116)); }          // 烟件灰
FLinearColor JarPileColor() { return FLinearColor(FColor(106, 124, 112)); }        // 玻璃罐堆灰绿（低饱和）

// 布局表件名 -> 占位色（本体染色用；ghost 统一套绿/红
// 材质不读此表）。未知件名回退基座色不崩。
FLinearColor ColorForPart(const FName& PartName)
{
	if (PartName == FName(TEXT("FurnaceLower")))
	{
		return FurnaceLowerColor();
	}
	if (PartName == FName(TEXT("FurnaceUpper")))
	{
		return FurnaceUpperColor();
	}
	if (PartName == FName(TEXT("Chimney")))
	{
		return ChimneyColor();
	}
	if (PartName == FName(TEXT("RackPostL"))
		|| PartName == FName(TEXT("RackPostR"))
		|| PartName == FName(TEXT("RackCrossbar")))
	{
		return RackColor();
	}
	if (PartName == FName(TEXT("BlowpipeA"))
		|| PartName == FName(TEXT("BlowpipeB")))
	{
		return BlowpipeColor();
	}
	return BasePlaceholderColor();
}
} // namespace

TArray<FLDItemAmount> ALDGlassworks::BuildCosts()
{
	// 石头砌熔炉膛、废铁做吹管架/炉门。Id 实查物品表：
	// Stone 石头、Scrap 废铁均存在。
	return { FLDItemAmount(TEXT("Stone"), 10),
		FLDItemAmount(TEXT("Scrap"), 4) };
}

const TArray<FLDPreviewPartLayout>& ALDGlassworks::GetPlaceholderPartLayouts()
{
	// 静态表只建一次：本体构造与建造 ghost 共用。正面朝
	// +X（炉口在 +X 面、吹管架在炉前）：石基座、两层收分
	// 熔炉膛、后置烟囱、吹管架双立柱+横杆+两根斜靠吹管。
	// Cube 100cm 边长缩放口径。BaseSlab 为基座，本体走继承
	// 的 Mesh 组件（见构造），ghost 按整表拼池内件形状一致。
	// 炉口黑洞面/熔体光/烟件/玻璃罐堆不在表内（空炉无火无
	// 罐，预览与实放一致）。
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
		// 熔炉膛下层约 110x110x60cm，层心高 42cm（座上起砌，
		// 炉体偏后 X- 向给吹管架留炉前空地）
		Add(TEXT("FurnaceLower"), FVector(-20.f, 0.f, 42.f),
			FVector(1.1f, 1.1f, 0.6f));
		// 熔炉膛上层约 88x88x40cm，层心高 92cm（收分示意穹顶）
		Add(TEXT("FurnaceUpper"), FVector(-20.f, 0.f, 92.f),
			FVector(0.88f, 0.88f, 0.4f));
		// 烟囱约 28x28x56cm，后置立于上层顶，囱心高 140cm
		Add(TEXT("Chimney"), FVector(-45.f, 0.f, 140.f),
			FVector(0.28f, 0.28f, 0.56f));
		// 吹管架双立柱约 8x8x110cm，炉前（X+ 向）两侧
		Add(TEXT("RackPostL"), FVector(55.f, -45.f, 55.f),
			FVector(0.08f, 0.08f, 1.1f));
		Add(TEXT("RackPostR"), FVector(55.f, 45.f, 55.f),
			FVector(0.08f, 0.08f, 1.1f));
		// 吹管架横杆约 8x100x8cm，柱顶横跨
		Add(TEXT("RackCrossbar"), FVector(55.f, 0.f, 108.f),
			FVector(0.08f, 1.0f, 0.08f));
		// 斜靠吹管两根约 5x5x95cm，靠横杆倾斜（Pitch 绕 Y 轴
		// 在 XZ 面内倾，管头搭横杆、管尾落基座）
		Add(TEXT("BlowpipeA"), FVector(55.f, -18.f, 78.f),
			FVector(0.05f, 0.05f, 0.95f), FRotator(18.f, 0.f, 0.f));
		Add(TEXT("BlowpipeB"), FVector(55.f, 18.f, 78.f),
			FVector(0.05f, 0.05f, 0.95f), FRotator(18.f, 0.f, 0.f));
		return Table;
	}();
	return Layouts;
}

ALDGlassworks::ALDGlassworks()
{
	PrimaryActorTick.bCanEverTick = false; // 手机架构：低频定时器，不开 Tick

	// 旧单资源放置路径（ALDBuildPiece::TryPlace）的造价兜底；
	// 正式造价建议 BuildCosts()（石头+废铁），集成方登记建造表
	CostResource = TEXT("Stone");
	CostAmount = 10;
	MaxHealth = SuggestedMaxHealth;
	Health = MaxHealth;

	// 基座走继承的 Mesh 组件（建造 ghost 预览/占位盒口径与之
	// 对齐）；本类无碰撞，交互与防穿靠 HitBox（同土窑口径：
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
	// 炉口黑洞面：炉膛正面（X+ 面约在 x=35）内凹示意
	// （约 8x50x44cm），常驻
	MouthMesh = MakeStateMesh(TEXT("MouthMesh"));
	MouthMesh->SetRelativeLocation(FVector(36.f, 0.f, 42.f));
	MouthMesh->SetRelativeScale3D(FVector(0.08f, 0.5f, 0.44f));
	// 熔体光：炉口内橙黄扁块（约 6x38x18cm），烧制中才显
	MeltGlowMesh = MakeStateMesh(TEXT("MeltGlowMesh"));
	MeltGlowMesh->SetRelativeLocation(FVector(38.f, 0.f, 30.f));
	MeltGlowMesh->SetRelativeScale3D(FVector(0.06f, 0.38f, 0.18f));
	MeltGlowMesh->SetVisibility(false);
	// 烟件三块：烟囱口上方逐块变大上飘示意（静态拼装，
	// 无粒子/无动画定时器，显隐在 RefreshVisual）
	for (int32 Index = 0; Index < 3; ++Index)
	{
		UStaticMeshComponent* Smoke = MakeStateMesh(
			*FString::Printf(TEXT("SmokeMesh%d"), Index));
		const float F = static_cast<float>(Index);
		Smoke->SetRelativeLocation(FVector(-45.f - 6.f * F, 4.f * F,
			185.f + 34.f * F));
		const float S = 0.22f + 0.1f * F;
		Smoke->SetRelativeScale3D(FVector(S, S, S * 0.8f));
		Smoke->SetVisibility(false);
		SmokeMeshes.Add(Smoke);
	}
	SmokeTintMaterials.SetNum(SmokeMeshes.Num());
	// 成品玻璃罐堆：炉侧灰绿扁堆，有待取罐才显；不在 ghost
	// 布局表内（空炉无罐，与实放一致）
	JarPileMesh = MakeStateMesh(TEXT("JarPileMesh"));
	JarPileMesh->SetRelativeLocation(FVector(28.f, -60.f, 16.f));
	JarPileMesh->SetRelativeScale3D(FVector(0.36f, 0.34f, 0.2f));
	JarPileMesh->SetVisibility(false);

	// 炉火点光源：炉口前方暖光，无阴影全档不开（见头文件
	// 类注释）；默认隐藏，RefreshVisual 按烧制+距离开关
	FurnaceLight = CreateDefaultSubobject<UPointLightComponent>(TEXT("FurnaceLight"));
	FurnaceLight->SetupAttachment(RootComponent);
	FurnaceLight->SetRelativeLocation(FVector(60.f, 0.f, 55.f));
	FurnaceLight->SetMobility(EComponentMobility::Movable);
	FurnaceLight->SetCastShadows(false);
	FurnaceLight->SetIntensity(LightIntensity);
	FurnaceLight->SetAttenuationRadius(LightRadius);
	FurnaceLight->SetLightColor(FLinearColor(FColor(255, 160, 75)));
	FurnaceLight->SetVisibility(false);

	HitBox = CreateDefaultSubobject<UBoxComponent>(TEXT("HitBox"));
	HitBox->SetupAttachment(RootComponent);
	// 工坊约宽 180cm、深 150cm、高 170cm（含烟囱）：盒体罩住
	// 整座工坊供射线命中与防穿炉，不挡感染者/战斗射线（工坊
	// 不是掩体，与土窑同口径，只多挡 Pawn 防玩家站进炉体）
	HitBox->InitBoxExtent(FVector(90.f, 75.f, 85.f));
	HitBox->SetRelativeLocation(FVector(0.f, 0.f, 85.f));
	HitBox->SetCollisionEnabled(ECollisionEnabled::QueryOnly);
	HitBox->SetCollisionObjectType(ECC_WorldStatic);
	HitBox->SetCollisionResponseToAllChannels(ECR_Ignore);
	HitBox->SetCollisionResponseToChannel(ECC_Visibility, ECR_Block);
	HitBox->SetCollisionResponseToChannel(ECC_Pawn, ECR_Block);
}

void ALDGlassworks::BeginPlay()
{
	Super::BeginPlay();
	if (GlassworksId.IsNone())
	{
		// 自建件/手工摆放没填 Id：按落点坐标派生（10cm 粒度，
		// 建造吸附 300cm 网格下同点叠放才会撞，见存档注释）
		const FVector Loc = GetActorLocation();
		GlassworksId = FName(*FString::Printf(TEXT("Glassworks_Built_%d_%d"),
			FMath::RoundToInt(Loc.X / 10.f), FMath::RoundToInt(Loc.Y / 10.f)));
	}
	// 新工坊空炉起步（读档后以存档为准 ApplySave 覆盖；存档
	// 接入说明见存档结构注释，接入前读档清零为已知缺口）
	BatchState = ELDGlassworksBatchState::Idle;
	BatchRemainingSeconds = 0.f;
	ReadyGlassJarCount = 0;
	bRainSlowed = false;
	bAcidRainPaused = false;
	bPausedCached = false;
	EnsurePlaceholderVisuals();
	RefreshPausedCache(/*bBroadcast=*/false);
	RefreshVisual();
	RefreshTimer(); // 空炉不启表，开炉后 StartBatch 再启
}

void ALDGlassworks::EndPlay(const EEndPlayReason::Type EndPlayReason)
{
	GetWorldTimerManager().ClearTimer(FiringTimer);
	Super::EndPlay(EndPlayReason);
}

bool ALDGlassworks::Interact(AActor* Interactor)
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
		return false; // 与土窑 Interact 同口径：距离校验在被交互方
	}
	RefreshPausedCache(/*bBroadcast=*/true); // 提示/分发前天气状态对齐当刻
	RefreshVisual(); // 玩家已在跟前，熔体光/罐堆/光源立即对齐当前状态
	if (OnGlassworksInteractRequested.IsBound())
	{
		// 集成方按修理/取货/开炉优先级分发（见委托注释）；
		// 无可做动作时由集成方 Toast 说明（烧制中/料不足等），
		// 本类不碰背包也无法判断玩家带了什么
		OnGlassworksInteractRequested.Broadcast(this, Who);
		return true;
	}
	// 无监听不做免费兜底：开炉/取货都要动背包（主角 Interact
	// 分支绑委托后正常玩法走不到这里）
	return false;
}

FText ALDGlassworks::GetStatusText() const
{
	// 优先级与集成方分发一致：破损修理 > 取罐 > 烧制中 > 开炉
	if (IsBroken())
	{
		return FText::Format(
			FText::FromString(TEXT("玻璃工坊破损，修理后才能开炉（待取玻璃罐 x{0}）")),
			FText::AsNumber(ReadyGlassJarCount));
	}
	if (ReadyGlassJarCount > 0)
	{
		return FText::Format(
			FText::FromString(TEXT("取玻璃罐 x{0}{1}")),
			FText::AsNumber(ReadyGlassJarCount),
			FText::FromString(IsFiring()
				? TEXT("（下一批烧制中）") : TEXT("")));
	}
	if (IsFiring())
	{
		if (bAcidRainPaused)
		{
			return FText::Format(
				FText::FromString(TEXT("酸雨暂停烧制（还剩约 {0} 秒，酸雨停继续）")),
				FText::AsNumber(FMath::CeilToInt(GetBatchRemainingSeconds())));
		}
		if (bRainSlowed)
		{
			return FText::Format(
				FText::FromString(TEXT("下雨烧制半速（还剩约 {0} 秒进度）")),
				FText::AsNumber(FMath::CeilToInt(GetBatchRemainingSeconds())));
		}
		return FText::Format(
			FText::FromString(TEXT("烧制中（还剩约 {0} 秒，出玻璃罐 x{1}）")),
			FText::AsNumber(FMath::CeilToInt(GetBatchRemainingSeconds())),
			FText::AsNumber(FMath::Max(GlassJarsPerBatch, 1)));
	}
	return FText::Format(
		FText::FromString(TEXT("投石头 x{0} + 木炭 x{1} 开炉烧玻璃罐（约 {2} 秒出玻璃罐 x{3}）")),
		FText::AsNumber(FMath::Max(StonePerBatch, 1)),
		FText::AsNumber(FMath::Max(CharcoalPerBatch, 1)),
		FText::AsNumber(FMath::RoundToInt(FMath::Max(FiringSeconds, 1.f))),
		FText::AsNumber(FMath::Max(GlassJarsPerBatch, 1)));
}

bool ALDGlassworks::CanStartBatch(FString& OutReason) const
{
	if (IsBroken())
	{
		OutReason = TEXT("玻璃工坊破损，修理后才能开炉");
		return false;
	}
	if (IsFiring())
	{
		OutReason = FString::Printf(
			TEXT("玻璃工坊烧制中，还剩约 %d 秒"), FMath::CeilToInt(GetBatchRemainingSeconds()));
		return false;
	}
	if (GetFreeReadyCapacity() < FMath::Max(GlassJarsPerBatch, 1))
	{
		OutReason = TEXT("炉边玻璃罐堆满了，先取走玻璃罐再开炉");
		return false;
	}
	OutReason.Reset();
	return true;
}

bool ALDGlassworks::StartBatch(AActor* Interactor)
{
	FString Reason;
	if (!CanStartBatch(Reason))
	{
		return false; // 破损/烧制中/成品仓满：不改状态，集成方退回已扣石头/木炭
	}
	BatchState = ELDGlassworksBatchState::Firing;
	BatchRemainingSeconds = FMath::Max(FiringSeconds, 1.f);
	RefreshPausedCache(/*bBroadcast=*/true);
	RefreshTimer();
	RefreshVisual();
	// 开炉动了背包与批状态，标脏合并自动存（烧制推进不标脏，
	// 口径见存档结构注释）
	ULDSaveSubsystem::MarkDirty(this);
	OnBatchStarted.Broadcast(this, Interactor,
		FMath::Max(StonePerBatch, 1), FMath::Max(CharcoalPerBatch, 1));
	OnGlassworksStateChanged.Broadcast(this);
	return true;
}

int32 ALDGlassworks::TakeGlassJars(int32 Count, AActor* Interactor)
{
	const int32 Taken = FMath::Min(FMath::Max(ReadyGlassJarCount, 0),
		FMath::Max(Count, 0));
	if (Taken <= 0)
	{
		return 0; // 成品仓空/满包（容量 0）：不扣成品，剩余留炉
	}
	ReadyGlassJarCount -= Taken;
	RefreshVisual();
	ULDSaveSubsystem::MarkDirty(this);
	OnGlassJarsTaken.Broadcast(this, Interactor, Taken);
	OnGlassworksStateChanged.Broadcast(this);
	return Taken;
}

int32 ALDGlassworks::AddReadyGlassJars(int32 Units)
{
	if (Units <= 0)
	{
		return 0;
	}
	const int32 Before = ReadyGlassJarCount;
	ReadyGlassJarCount = FMath::Clamp(ReadyGlassJarCount + Units, 0,
		FMath::Max(ReadyCapacity, 1));
	RefreshVisual();
	if (ReadyGlassJarCount != Before)
	{
		OnGlassworksStateChanged.Broadcast(this);
	}
	return ReadyGlassJarCount - Before;
}

void ALDGlassworks::SimulateSeconds(float Seconds, bool bIgnorePauses)
{
	float SpeedFactor = 1.f;
	if (!bIgnorePauses)
	{
		RefreshPausedCache(/*bBroadcast=*/true);
		SpeedFactor = GetSpeedFactor();
	}
	const float Step = FMath::Max(CheckIntervalSeconds, 1.f);
	float Remaining = FMath::Max(Seconds, 0.f);
	int32 Guard = 0;
	while (Remaining > 0.f && Guard++ < 100000)
	{
		const float Dt = FMath::Min(Step, Remaining);
		StepFiring(Dt, SpeedFactor);
		Remaining -= Dt;
		if (!IsFiring() || SpeedFactor <= 0.f)
		{
			break; // 空炉/暂停中，后续步进无事可做
		}
	}
	RefreshTimer();
	RefreshVisual();
}

bool ALDGlassworks::RefreshPauseState()
{
	const bool bPaused = RefreshPausedCache(/*bBroadcast=*/true);
	RefreshTimer(); // 修理后烧制中保证跑表恢复推进
	RefreshVisual();
	return bPaused;
}

float ALDGlassworks::GetBatchProgress01() const
{
	if (!IsFiring())
	{
		return 0.f;
	}
	return FMath::Clamp(1.f - BatchRemainingSeconds
		/ FMath::Max(FiringSeconds, 1.f), 0.f, 1.f);
}

bool ALDGlassworks::IsBroken() const
{
	// 破损线同土窑口径：耐久 <= 上限 30% 停工。
	// MaxHealth 异常（<=0）时按未破损处理不锁死设施
	return MaxHealth > 0.f
		&& Health <= MaxHealth * FMath::Clamp(BrokenHealthFraction, 0.f, 1.f);
}

float ALDGlassworks::GetSpeedFactor() const
{
	if (bAcidRainPaused || IsBroken())
	{
		return 0.f; // 酸雨/破损暂停优先于雨天半速
	}
	if (bRainSlowed)
	{
		return FMath::Clamp(RainSpeedFactor, 0.f, 1.f);
	}
	return 1.f;
}

float ALDGlassworks::GetLightAttractionBonusAt(const FVector& Location) const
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

FString ALDGlassworks::GetDemolishBlockReason() const
{
	if (IsFiring())
	{
		return TEXT("玻璃工坊烧制中，不能拆除（等这一批烧完）");
	}
	if (ReadyGlassJarCount > 0)
	{
		return FString::Printf(
			TEXT("炉边还有玻璃罐 x%d，先取走再拆除"), ReadyGlassJarCount);
	}
	return FString();
}

FLDGlassworksSaveData ALDGlassworks::ExportSave() const
{
	FLDGlassworksSaveData Data;
	Data.GlassworksId = GlassworksId;
	Data.Location = GetActorLocation();
	Data.Rotation = GetActorRotation();
	Data.Health = Health;
	Data.BatchState = BatchState;
	Data.BatchRemainingSeconds = GetBatchRemainingSeconds();
	Data.ReadyGlassJarCount = ReadyGlassJarCount;
	return Data;
}

void ALDGlassworks::ApplySave(const FLDGlassworksSaveData& Data)
{
	// GlassworksId 以本工坊配置/派生为准不被存档覆盖；
	// Location/Rotation 不传送（落点以建造重生/关卡为准，
	// 同土窑口径）；Health >=0 才钳制恢复（-1 未记录不覆盖）
	if (Data.Health >= 0.f)
	{
		Health = FMath::Clamp(Data.Health, 0.f, FMath::Max(MaxHealth, 1.f));
	}
	BatchState = Data.BatchState;
	BatchRemainingSeconds = IsFiring()
		? FMath::Clamp(Data.BatchRemainingSeconds, 0.f,
			FMath::Max(FiringSeconds, 1.f))
		: 0.f;
	ReadyGlassJarCount = FMath::Clamp(Data.ReadyGlassJarCount, 0,
		FMath::Max(ReadyCapacity, 1));
	// 存档烧制剩余 0（坏档/恰在完成刻存档）：按一批完成结算
	// 入仓防卡死在「烧制中还剩 0 秒」；开炉时已保证成品仓
	// 装得下，钳制兜底不溢出
	if (IsFiring() && BatchRemainingSeconds <= 0.f)
	{
		BatchState = ELDGlassworksBatchState::Idle;
		ReadyGlassJarCount = FMath::Clamp(
			ReadyGlassJarCount + FMath::Max(GlassJarsPerBatch, 1), 0,
			FMath::Max(ReadyCapacity, 1));
	}
	// 直接落状态不广播事件：读档恢复不该被任务/UI 误报成
	// 新事件（同土窑 ApplySave 口径），也不标脏
	RefreshPausedCache(/*bBroadcast=*/false);
	RefreshTimer();
	RefreshVisual();
}

bool ALDGlassworks::RefreshWeatherCache()
{
	bRainSlowed = false;
	if (ALDWeatherSystem* WeatherSys = ResolveWeather())
	{
		bRainSlowed = WeatherSys->CurrentWeather == ELDWeather::Rain;
	}
	// 酸雨未必伴随普通雨（天气系统调度酸雨时普通雨可能已停），
	// 再查主角酸雨组件；找不到主角/组件按无酸雨处理
	bAcidRainPaused = false;
	if (APawn* Pawn = UGameplayStatics::GetPlayerPawn(this, 0))
	{
		if (const ULDAcidRainComponent* AcidRain =
			Pawn->FindComponentByClass<ULDAcidRainComponent>())
		{
			bAcidRainPaused = AcidRain->IsAcidRaining();
		}
	}
	return bAcidRainPaused || IsBroken();
}

bool ALDGlassworks::RefreshPausedCache(bool bBroadcast)
{
	const bool bPaused = RefreshWeatherCache();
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

ALDWeatherSystem* ALDGlassworks::ResolveWeather()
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

void ALDGlassworks::FiringCheck()
{
	RefreshPausedCache(/*bBroadcast=*/true);
	StepFiring(FMath::Max(CheckIntervalSeconds, 1.f), GetSpeedFactor());
	RefreshTimer(); // 一批完成即停表，回到零轮询
	// 视觉距离裁剪：远处只推进数值不刷熔体光/光源（烧制照常，
	// 见类注释）；玩家靠近后下一拍补刷，交互时另有强刷。
	// 例外：一批完成时光源必须关（不看距离），故完成拍无条件
	// 刷一次防远距留一盏无主光源（同土窑口径）
	if (!IsFiring())
	{
		RefreshVisual();
		return;
	}
	if (APawn* Pawn = UGameplayStatics::GetPlayerPawn(this, 0))
	{
		if (FVector::Dist2D(Pawn->GetActorLocation(), GetActorLocation())
			<= VisualCullDistance)
		{
			RefreshVisual();
		}
	}
}

void ALDGlassworks::StepFiring(float DeltaSeconds, float SpeedFactor)
{
	if (DeltaSeconds <= 0.f || !IsFiring() || SpeedFactor <= 0.f)
	{
		return; // 空炉/酸雨破损暂停：进度保留、不吞料，恢复自动继续
	}
	// 普通雨 SpeedFactor = RainSpeedFactor（0.5）半速推进
	BatchRemainingSeconds = FMath::Max(
		BatchRemainingSeconds - DeltaSeconds * SpeedFactor, 0.f);
	if (BatchRemainingSeconds > 0.f)
	{
		return;
	}
	// 一批完成：入成品仓（开炉时已保证装得下，钳制兜底防
	// 蓝图改小 ReadyCapacity 后溢出）。只广播不标脏：一批
	// 完成标脏会让自动存周期写盘，炉内状态靠下一次存档捕获
	// 当刻值（见存档注释）
	BatchState = ELDGlassworksBatchState::Idle;
	const int32 Before = ReadyGlassJarCount;
	ReadyGlassJarCount = FMath::Clamp(
		ReadyGlassJarCount + FMath::Max(GlassJarsPerBatch, 1), 0,
		FMath::Max(ReadyCapacity, 1));
	OnBatchFinished.Broadcast(this, ReadyGlassJarCount - Before,
		ReadyGlassJarCount);
	OnGlassworksStateChanged.Broadcast(this);
}

void ALDGlassworks::RefreshTimer()
{
	UWorld* World = GetWorld();
	if (!World)
	{
		return;
	}
	FTimerManager& Timers = World->GetTimerManager();
	if (!IsFiring())
	{
		Timers.ClearTimer(FiringTimer);
	}
	else if (!Timers.IsTimerActive(FiringTimer))
	{
		const float Interval = FMath::Max(CheckIntervalSeconds, 1.f);
		// 首拍随机错峰：多座工坊不与土窑/鞣皮架同帧齐跳
		Timers.SetTimer(FiringTimer, this,
			&ALDGlassworks::FiringCheck, Interval, /*bLoop=*/true,
			/*FirstDelay=*/FMath::FRandRange(0.1f, Interval));
	}
}

void ALDGlassworks::EnsurePlaceholderVisuals()
{
	// 引擎内置 Cube（100cm 边长，与土窑占位同口径）：正式
	// 网格未导入/未指定时仍有实体+末世染色，不隐形不白膜。
	// 加载失败静默（工坊数值照常运转）。
	UStaticMesh* Cube = LoadObject<UStaticMesh>(
		nullptr, TEXT("/Engine/BasicShapes/Cube.Cube"));
	if (!Cube)
	{
		return;
	}
	// 基座：蓝图已指定正式网格不动；否则占位 Cube+石灰褐
	// 染色（BeginPlay 先于建造组件占位盒检查，HasMesh 为真
	// 不会被通用占位盒覆盖，同土窑口径）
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
	if (MouthMesh && !MouthMesh->GetStaticMesh())
	{
		MouthMesh->SetStaticMesh(Cube);
		ApplyPlaceholderTint(MouthTintMaterial, MouthMesh, MouthColor());
	}
	if (MeltGlowMesh && !MeltGlowMesh->GetStaticMesh())
	{
		MeltGlowMesh->SetStaticMesh(Cube);
		ApplyPlaceholderTint(MeltGlowTintMaterial, MeltGlowMesh,
			MeltGlowColor(), /*bEmissive=*/true);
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
	if (JarPileMesh && !JarPileMesh->GetStaticMesh())
	{
		JarPileMesh->SetStaticMesh(Cube);
		ApplyPlaceholderTint(PileTintMaterial,
			JarPileMesh, JarPileColor());
	}
}

void ALDGlassworks::RefreshVisual()
{
	const bool bFiring = IsFiring();
	// 玩家距离裁剪：远于 VisualCullDistance 关光源+烟件
	// （烧制照常）；找不到玩家按远距处理（光源不常亮）
	bool bPlayerNear = false;
	if (APawn* Pawn = UGameplayStatics::GetPlayerPawn(this, 0))
	{
		bPlayerNear = FVector::Dist2D(Pawn->GetActorLocation(),
			GetActorLocation()) <= VisualCullDistance;
	}
	if (MeltGlowMesh)
	{
		MeltGlowMesh->SetVisibility(bFiring);
		if (bFiring)
		{
			// 熔体状态色：酸雨/破损暂停暗红（火被压）> 烧制
			// 橙黄（普通雨半速火还在烧、保持橙黄）
			ApplyPlaceholderTint(MeltGlowTintMaterial, MeltGlowMesh,
				IsPaused() ? MeltGlowPausedColor() : MeltGlowColor(),
				/*bEmissive=*/true);
		}
	}
	for (UStaticMeshComponent* Smoke : SmokeMeshes)
	{
		if (Smoke)
		{
			Smoke->SetVisibility(bFiring && bPlayerNear);
		}
	}
	if (FurnaceLight)
	{
		// 光源参数按当前属性对齐（蓝图改过强度/半径时生效）；
		// 只在可见时写，远距不做无用功。仅烧制中亮（暂停含
		// 在烧制内、炉火未熄，同土窑口径）
		const bool bLightOn = bFiring && bPlayerNear;
		FurnaceLight->SetVisibility(bLightOn);
		if (bLightOn)
		{
			FurnaceLight->SetIntensity(LightIntensity);
			FurnaceLight->SetAttenuationRadius(LightRadius);
		}
	}
	if (JarPileMesh)
	{
		JarPileMesh->SetVisibility(ReadyGlassJarCount > 0);
	}
}

void ALDGlassworks::ApplyPlaceholderTint(UMaterialInstanceDynamic*& Mid,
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
		// （与土窑占位色同口径）
		Mid->SetVectorParameterValue(TEXT("Color"), Color);
		Mid->SetVectorParameterValue(TEXT("BaseColor"), Color);
		Mid->SetVectorParameterValue(TEXT("Tint"), Color);
		if (bEmissive)
		{
			// 熔体自发光：母材质带同名参数才生效，无则靠 Color
			// 橙黄本身示意（不依赖 emissive 也不白膜）
			Mid->SetVectorParameterValue(TEXT("EmissiveColor"), Color);
			Mid->SetScalarParameterValue(TEXT("EmissiveIntensity"), 2.f);
		}
	}
}

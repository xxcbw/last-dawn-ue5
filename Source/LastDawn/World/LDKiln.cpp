#include "World/LDKiln.h"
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

DEFINE_LOG_CATEGORY_STATIC(LogLDKiln, Log, All);

namespace
{
// 占位拼装色（灰黄低饱和末世色，绝不白膜；FColor 为 sRGB，
// 构造 FLinearColor 时转线性，与鞣皮架/烛台占位色同口径）。
// 正式基座网格不染色，拼装件是常驻件恒染色。
FLinearColor BasePlaceholderColor() { return FLinearColor(FColor(104, 96, 84)); }  // 石基座灰褐
FLinearColor DomeLowerColor() { return FLinearColor(FColor(112, 98, 80)); }        // 窑体下层土石
FLinearColor DomeMiddleColor() { return FLinearColor(FColor(102, 90, 74)); }       // 窑体中层
FLinearColor DomeUpperColor() { return FLinearColor(FColor(92, 82, 68)); }         // 窑体上层（烟熏渐深）
FLinearColor ChimneyColor() { return FLinearColor(FColor(84, 76, 64)); }           // 烟囱深灰褐
FLinearColor LintelColor() { return FLinearColor(FColor(96, 88, 76)); }            // 窑口门楣石
FLinearColor MouthColor() { return FLinearColor(FColor(26, 22, 18)); }             // 窑口黑洞面
FLinearColor EmberColor() { return FLinearColor(FColor(232, 116, 36)); }           // 闷烧余烬橙
FLinearColor EmberPausedColor() { return FLinearColor(FColor(128, 52, 30)); }      // 雨天暂停暗红余烬
FLinearColor SmokeColor() { return FLinearColor(FColor(128, 124, 116)); }          // 烟件灰
FLinearColor CharcoalPileColor() { return FLinearColor(FColor(34, 32, 30)); }      // 木炭堆近黑

// 布局表件名 -> 占位色（本体染色用；ghost 统一套绿/红
// 材质不读此表）。未知件名回退基座色不崩。
FLinearColor ColorForPart(const FName& PartName)
{
	if (PartName == FName(TEXT("DomeLower")))
	{
		return DomeLowerColor();
	}
	if (PartName == FName(TEXT("DomeMiddle")))
	{
		return DomeMiddleColor();
	}
	if (PartName == FName(TEXT("DomeUpper")))
	{
		return DomeUpperColor();
	}
	if (PartName == FName(TEXT("Chimney")))
	{
		return ChimneyColor();
	}
	if (PartName == FName(TEXT("Lintel")))
	{
		return LintelColor();
	}
	return BasePlaceholderColor();
}
} // namespace

TArray<FLDItemAmount> ALDKiln::BuildCosts()
{
	// 石头砌窑体、木材做窑门支架；无废铁（土石加工设施
	// 定位，造价高于鞣皮架）。Id 实查物品表：Stone 石头、
	// Wood 木材均存在。
	return { FLDItemAmount(TEXT("Stone"), 12),
		FLDItemAmount(TEXT("Wood"), 4) };
}

const TArray<FLDPreviewPartLayout>& ALDKiln::GetPlaceholderPartLayouts()
{
	// 静态表只建一次：本体构造与建造 ghost 共用。正面朝
	// +X（窑口在 +X 面）：石基座、三层收分窑体、后置烟囱、
	// 窑口门楣。Cube 100cm 边长缩放口径。BaseSlab 为基座，
	// 本体走继承的 Mesh 组件（见构造），ghost 按整表拼池
	// 内件形状一致。窑口黑洞面/余烬/烟件/木炭堆不在表内
	// （空窑无火无炭，预览与实放一致）。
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
		// 石基座约 170x170x12cm，座心高 6cm
		Add(TEXT("BaseSlab"), FVector(0.f, 0.f, 6.f),
			FVector(1.7f, 1.7f, 0.12f));
		// 窑体下层约 140x140x52cm，层心高 38cm（座上起砌）
		Add(TEXT("DomeLower"), FVector(0.f, 0.f, 38.f),
			FVector(1.4f, 1.4f, 0.52f));
		// 窑体中层约 110x110x46cm，层心高 87cm（收分示意穹顶）
		Add(TEXT("DomeMiddle"), FVector(0.f, 0.f, 87.f),
			FVector(1.1f, 1.1f, 0.46f));
		// 窑体上层约 78x78x40cm，层心高 130cm
		Add(TEXT("DomeUpper"), FVector(0.f, 0.f, 130.f),
			FVector(0.78f, 0.78f, 0.4f));
		// 烟囱约 26x26x52cm，后置（X- 向）立于上层顶，囱心高 168cm
		Add(TEXT("Chimney"), FVector(-22.f, 0.f, 168.f),
			FVector(0.26f, 0.26f, 0.52f));
		// 窑口门楣约 16x64x14cm，正面（X+ 向玩家侧）窑口上方
		Add(TEXT("Lintel"), FVector(66.f, 0.f, 62.f),
			FVector(0.16f, 0.64f, 0.14f));
		return Table;
	}();
	return Layouts;
}

ALDKiln::ALDKiln()
{
	PrimaryActorTick.bCanEverTick = false; // 手机架构：低频定时器，不开 Tick

	// 旧单资源放置路径（ALDBuildPiece::TryPlace）的造价兜底；
	// 正式造价建议 BuildCosts()（石头+木材），集成方登记建造表
	CostResource = TEXT("Stone");
	CostAmount = 12;
	MaxHealth = SuggestedMaxHealth;
	Health = MaxHealth;

	// 基座走继承的 Mesh 组件（建造 ghost 预览/占位盒口径与之
	// 对齐）；本类无碰撞，交互与防穿靠 HitBox（同鞣皮架口径：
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
	// 窑口黑洞面：正面窑体表面内凹示意（约 8x46x42cm），常驻
	MouthMesh = MakeStateMesh(TEXT("MouthMesh"));
	MouthMesh->SetRelativeLocation(FVector(68.f, 0.f, 34.f));
	MouthMesh->SetRelativeScale3D(FVector(0.08f, 0.46f, 0.42f));
	// 余烬：窑口内橙色扁块（约 6x36x16cm），闷烧中才显
	EmberMesh = MakeStateMesh(TEXT("EmberMesh"));
	EmberMesh->SetRelativeLocation(FVector(70.f, 0.f, 22.f));
	EmberMesh->SetRelativeScale3D(FVector(0.06f, 0.36f, 0.16f));
	EmberMesh->SetVisibility(false);
	// 烟件三块：烟囱口上方逐块变大上飘示意（静态拼装，
	// 无粒子/无动画定时器，显隐在 RefreshVisual）
	for (int32 Index = 0; Index < 3; ++Index)
	{
		UStaticMeshComponent* Smoke = MakeStateMesh(
			*FString::Printf(TEXT("SmokeMesh%d"), Index));
		const float F = static_cast<float>(Index);
		Smoke->SetRelativeLocation(FVector(-22.f - 6.f * F, 4.f * F,
			210.f + 34.f * F));
		const float S = 0.22f + 0.1f * F;
		Smoke->SetRelativeScale3D(FVector(S, S, S * 0.8f));
		Smoke->SetVisibility(false);
		SmokeMeshes.Add(Smoke);
	}
	SmokeTintMaterials.SetNum(SmokeMeshes.Num());
	// 成品木炭堆：窑口旁近黑扁堆，有待取炭才显；不在 ghost
	// 布局表内（空窑无炭，与实放一致）
	CharcoalPileMesh = MakeStateMesh(TEXT("CharcoalPileMesh"));
	CharcoalPileMesh->SetRelativeLocation(FVector(78.f, 52.f, 18.f));
	CharcoalPileMesh->SetRelativeScale3D(FVector(0.34f, 0.36f, 0.18f));
	CharcoalPileMesh->SetVisibility(false);

	// 窑火点光源：窑口前方暖光，无阴影全档不开（见头文件
	// 类注释）；默认隐藏，RefreshVisual 按闷烧+距离开关
	KilnLight = CreateDefaultSubobject<UPointLightComponent>(TEXT("KilnLight"));
	KilnLight->SetupAttachment(RootComponent);
	KilnLight->SetRelativeLocation(FVector(86.f, 0.f, 44.f));
	KilnLight->SetMobility(EComponentMobility::Movable);
	KilnLight->SetCastShadows(false);
	KilnLight->SetIntensity(LightIntensity);
	KilnLight->SetAttenuationRadius(LightRadius);
	KilnLight->SetLightColor(FLinearColor(FColor(255, 150, 70)));
	KilnLight->SetVisibility(false);

	HitBox = CreateDefaultSubobject<UBoxComponent>(TEXT("HitBox"));
	HitBox->SetupAttachment(RootComponent);
	// 窑体约宽 170cm、深 170cm、高 195cm（含烟囱）：盒体罩住
	// 整窑供射线命中与防穿窑，不挡感染者/战斗射线（土窑不是
	// 掩体，与鞣皮架同口径，只多挡 Pawn 防玩家站进窑体）
	HitBox->InitBoxExtent(FVector(85.f, 85.f, 98.f));
	HitBox->SetRelativeLocation(FVector(0.f, 0.f, 98.f));
	HitBox->SetCollisionEnabled(ECollisionEnabled::QueryOnly);
	HitBox->SetCollisionObjectType(ECC_WorldStatic);
	HitBox->SetCollisionResponseToAllChannels(ECR_Ignore);
	HitBox->SetCollisionResponseToChannel(ECC_Visibility, ECR_Block);
	HitBox->SetCollisionResponseToChannel(ECC_Pawn, ECR_Block);
}

void ALDKiln::BeginPlay()
{
	Super::BeginPlay();
	if (KilnId.IsNone())
	{
		// 自建件/手工摆放没填 Id：按落点坐标派生（10cm 粒度，
		// 建造吸附 300cm 网格下同点叠放才会撞，见存档注释）
		const FVector Loc = GetActorLocation();
		KilnId = FName(*FString::Printf(TEXT("Kiln_Built_%d_%d"),
			FMath::RoundToInt(Loc.X / 10.f), FMath::RoundToInt(Loc.Y / 10.f)));
	}
	// 新窑空窑起步（读档后以存档为准 ApplySave 覆盖；存档
	// 接入说明见存档结构注释，接入前读档清零为已知缺口）
	BatchState = ELDKilnBatchState::Idle;
	BatchRemainingSeconds = 0.f;
	ReadyCharcoalCount = 0;
	bWeatherPaused = false;
	bPausedCached = false;
	EnsurePlaceholderVisuals();
	RefreshPausedCache(/*bBroadcast=*/false);
	RefreshVisual();
	RefreshTimer(); // 空窑不启表，开窑后 StartBatch 再启
}

void ALDKiln::EndPlay(const EEndPlayReason::Type EndPlayReason)
{
	GetWorldTimerManager().ClearTimer(SmolderTimer);
	Super::EndPlay(EndPlayReason);
}

bool ALDKiln::Interact(AActor* Interactor)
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
		return false; // 与鞣皮架/烛台 Interact 同口径：距离校验在被交互方
	}
	RefreshPausedCache(/*bBroadcast=*/true); // 提示/分发前暂停状态对齐当刻
	RefreshVisual(); // 玩家已在跟前，余烬/炭堆/光源立即对齐当前状态
	if (OnKilnInteractRequested.IsBound())
	{
		// 集成方按修理/取货/开窑优先级分发（见委托注释）；
		// 无可做动作时由集成方 Toast 说明（闷烧中/无木材等），
		// 本类不碰背包也无法判断玩家带了什么
		OnKilnInteractRequested.Broadcast(this, Who);
		return true;
	}
	// 无监听不做免费兜底：开窑/取货都要动背包（主角 Interact
	// 分支绑委托后正常玩法走不到这里）
	return false;
}

FText ALDKiln::GetStatusText() const
{
	// 优先级与集成方分发一致：破损修理 > 取炭 > 闷烧中 > 开窑
	if (IsBroken())
	{
		return FText::Format(
			FText::FromString(TEXT("土窑破损，修理后才能开窑（待取木炭 x{0}）")),
			FText::AsNumber(ReadyCharcoalCount));
	}
	if (ReadyCharcoalCount > 0)
	{
		return FText::Format(
			FText::FromString(TEXT("取木炭 x{0}{1}")),
			FText::AsNumber(ReadyCharcoalCount),
			FText::FromString(IsSmoldering()
				? TEXT("（下一批闷烧中）") : TEXT("")));
	}
	if (IsSmoldering())
	{
		if (bWeatherPaused)
		{
			return FText::Format(
				FText::FromString(TEXT("下雨暂停闷烧（还剩约 {0} 秒，雨停继续）")),
				FText::AsNumber(FMath::CeilToInt(GetBatchRemainingSeconds())));
		}
		return FText::Format(
			FText::FromString(TEXT("闷烧中（还剩约 {0} 秒，出木炭 x{1}）")),
			FText::AsNumber(FMath::CeilToInt(GetBatchRemainingSeconds())),
			FText::AsNumber(FMath::Max(CharcoalPerBatch, 1)));
	}
	return FText::Format(
		FText::FromString(TEXT("投木材 x{0} 开窑烧炭（约 {1} 秒出木炭 x{2}）")),
		FText::AsNumber(FMath::Max(WoodPerBatch, 1)),
		FText::AsNumber(FMath::RoundToInt(FMath::Max(SmolderSeconds, 1.f))),
		FText::AsNumber(FMath::Max(CharcoalPerBatch, 1)));
}

bool ALDKiln::CanStartBatch(FString& OutReason) const
{
	if (IsBroken())
	{
		OutReason = TEXT("土窑破损，修理后才能开窑");
		return false;
	}
	if (IsSmoldering())
	{
		OutReason = FString::Printf(
			TEXT("土窑闷烧中，还剩约 %d 秒"), FMath::CeilToInt(GetBatchRemainingSeconds()));
		return false;
	}
	if (GetFreeReadyCapacity() < FMath::Max(CharcoalPerBatch, 1))
	{
		OutReason = TEXT("窑边木炭堆满了，先取走木炭再开窑");
		return false;
	}
	OutReason.Reset();
	return true;
}

bool ALDKiln::StartBatch(AActor* Interactor)
{
	FString Reason;
	if (!CanStartBatch(Reason))
	{
		return false; // 破损/闷烧中/成品仓满：不改状态，集成方退回已扣木材
	}
	BatchState = ELDKilnBatchState::Smoldering;
	BatchRemainingSeconds = FMath::Max(SmolderSeconds, 1.f);
	RefreshPausedCache(/*bBroadcast=*/true);
	RefreshTimer();
	RefreshVisual();
	// 开窑动了背包与批状态，标脏合并自动存（闷烧推进不标脏，
	// 口径见存档结构注释）
	ULDSaveSubsystem::MarkDirty(this);
	OnBatchStarted.Broadcast(this, Interactor, FMath::Max(WoodPerBatch, 1));
	OnKilnStateChanged.Broadcast(this);
	return true;
}

int32 ALDKiln::TakeCharcoal(int32 Count, AActor* Interactor)
{
	const int32 Taken = FMath::Min(FMath::Max(ReadyCharcoalCount, 0),
		FMath::Max(Count, 0));
	if (Taken <= 0)
	{
		return 0; // 成品仓空/满包（容量 0）：不扣成品，剩余留窑
	}
	ReadyCharcoalCount -= Taken;
	RefreshVisual();
	ULDSaveSubsystem::MarkDirty(this);
	OnCharcoalTaken.Broadcast(this, Interactor, Taken);
	OnKilnStateChanged.Broadcast(this);
	return Taken;
}

int32 ALDKiln::AddReadyCharcoal(int32 Units)
{
	if (Units <= 0)
	{
		return 0;
	}
	const int32 Before = ReadyCharcoalCount;
	ReadyCharcoalCount = FMath::Clamp(ReadyCharcoalCount + Units, 0,
		FMath::Max(ReadyCapacity, 1));
	RefreshVisual();
	if (ReadyCharcoalCount != Before)
	{
		OnKilnStateChanged.Broadcast(this);
	}
	return ReadyCharcoalCount - Before;
}

void ALDKiln::SimulateSeconds(float Seconds, bool bIgnorePauses)
{
	const bool bPaused = bIgnorePauses
		? false : RefreshPausedCache(/*bBroadcast=*/true);
	const float Step = FMath::Max(CheckIntervalSeconds, 1.f);
	float Remaining = FMath::Max(Seconds, 0.f);
	int32 Guard = 0;
	while (Remaining > 0.f && Guard++ < 100000)
	{
		const float Dt = FMath::Min(Step, Remaining);
		StepSmolder(Dt, bPaused);
		Remaining -= Dt;
		if (!IsSmoldering() || bPaused)
		{
			break; // 空窑/暂停中，后续步进无事可做
		}
	}
	RefreshTimer();
	RefreshVisual();
}

bool ALDKiln::RefreshPauseState()
{
	const bool bPaused = RefreshPausedCache(/*bBroadcast=*/true);
	RefreshTimer(); // 修理后闷烧中保证跑表恢复推进
	RefreshVisual();
	return bPaused;
}

float ALDKiln::GetBatchProgress01() const
{
	if (!IsSmoldering())
	{
		return 0.f;
	}
	return FMath::Clamp(1.f - BatchRemainingSeconds
		/ FMath::Max(SmolderSeconds, 1.f), 0.f, 1.f);
}

bool ALDKiln::IsBroken() const
{
	// 破损线同鞣皮架/烛台口径：耐久 <= 上限 30% 停工。
	// MaxHealth 异常（<=0）时按未破损处理不锁死设施
	return MaxHealth > 0.f
		&& Health <= MaxHealth * FMath::Clamp(BrokenHealthFraction, 0.f, 1.f);
}

float ALDKiln::GetLightAttractionBonusAt(const FVector& Location) const
{
	if (!IsSmoldering() || AttractionBonus <= 0.f)
	{
		return 0.f;
	}
	const float Dist = FVector::Dist2D(Location, GetActorLocation());
	const float Full = FMath::Max(AttractionFullRadius, 0.f);
	// 外半径填反（<= 满额半径）时钳到满额+1 防除零/负衰减
	const float Outer = FMath::Max(AttractionOuterRadius, Full + 1.f);
	if (Dist <= Full)
	{
		return AttractionBonus;
	}
	if (Dist >= Outer)
	{
		return 0.f;
	}
	return AttractionBonus * (1.f - (Dist - Full) / (Outer - Full));
}

FString ALDKiln::GetDemolishBlockReason() const
{
	if (IsSmoldering())
	{
		return TEXT("土窑闷烧中，不能拆除（等这一批烧完）");
	}
	if (ReadyCharcoalCount > 0)
	{
		return FString::Printf(
			TEXT("窑边还有木炭 x%d，先取走再拆除"), ReadyCharcoalCount);
	}
	return FString();
}

FLDKilnSave ALDKiln::ExportSave() const
{
	FLDKilnSave Data;
	Data.KilnId = KilnId;
	Data.Location = GetActorLocation();
	Data.Rotation = GetActorRotation();
	Data.Health = Health;
	Data.BatchState = BatchState;
	Data.BatchRemainingSeconds = GetBatchRemainingSeconds();
	Data.ReadyCharcoalCount = ReadyCharcoalCount;
	return Data;
}

void ALDKiln::ApplySave(const FLDKilnSave& Data)
{
	// KilnId 以本窑配置/派生为准不被存档覆盖；Location/
	// Rotation 不传送（落点以建造重生/关卡为准，同鞣皮架
	// 口径）；Health >=0 才钳制恢复（-1 未记录不覆盖）
	if (Data.Health >= 0.f)
	{
		Health = FMath::Clamp(Data.Health, 0.f, FMath::Max(MaxHealth, 1.f));
	}
	BatchState = Data.BatchState;
	BatchRemainingSeconds = IsSmoldering()
		? FMath::Clamp(Data.BatchRemainingSeconds, 0.f,
			FMath::Max(SmolderSeconds, 1.f))
		: 0.f;
	ReadyCharcoalCount = FMath::Clamp(Data.ReadyCharcoalCount, 0,
		FMath::Max(ReadyCapacity, 1));
	// 存档闷烧剩余 0（坏档/恰在完成刻存档）：按一批完成结算
	// 入仓防卡死在「闷烧中还剩 0 秒」；开窑时已保证成品仓
	// 装得下，钳制兜底不溢出
	if (IsSmoldering() && BatchRemainingSeconds <= 0.f)
	{
		BatchState = ELDKilnBatchState::Idle;
		ReadyCharcoalCount = FMath::Clamp(
			ReadyCharcoalCount + FMath::Max(CharcoalPerBatch, 1), 0,
			FMath::Max(ReadyCapacity, 1));
	}
	// 直接落状态不广播事件：读档恢复不该被任务/UI 误报成
	// 新事件（同鞣皮架 ApplySave 口径），也不标脏
	RefreshPausedCache(/*bBroadcast=*/false);
	RefreshTimer();
	RefreshVisual();
}

bool ALDKiln::QueryWeatherPaused()
{
	bool bPaused = false;
	if (ALDWeatherSystem* WeatherSys = ResolveWeather())
	{
		bPaused = WeatherSys->CurrentWeather == ELDWeather::Rain;
	}
	// 酸雨未必伴随普通雨（天气系统调度酸雨时普通雨可能已停），
	// 再查主角酸雨组件；找不到主角/组件按无酸雨处理
	if (!bPaused)
	{
		if (APawn* Pawn = UGameplayStatics::GetPlayerPawn(this, 0))
		{
			if (const ULDAcidRainComponent* AcidRain =
				Pawn->FindComponentByClass<ULDAcidRainComponent>())
			{
				bPaused = AcidRain->IsAcidRaining();
			}
		}
	}
	return bPaused;
}

bool ALDKiln::RefreshPausedCache(bool bBroadcast)
{
	bWeatherPaused = QueryWeatherPaused();
	const bool bPaused = bWeatherPaused || IsBroken();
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

ALDWeatherSystem* ALDKiln::ResolveWeather()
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

void ALDKiln::SmolderCheck()
{
	const bool bPaused = RefreshPausedCache(/*bBroadcast=*/true);
	StepSmolder(FMath::Max(CheckIntervalSeconds, 1.f), bPaused);
	RefreshTimer(); // 一批完成即停表，回到零轮询
	// 视觉距离裁剪：远处只推进数值不刷余烬/光源（闷烧照常，
	// 见类注释）；玩家靠近后下一拍补刷，交互时另有强刷。
	// 例外：一批完成时光源必须关（不看距离），RefreshVisual
	// 内按闷烧状态判、远距调用也只关光源不费事，故完成拍
	// 无条件刷一次防远距留一盏无主光源
	if (!IsSmoldering())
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

void ALDKiln::StepSmolder(float DeltaSeconds, bool bPaused)
{
	if (DeltaSeconds <= 0.f || !IsSmoldering() || bPaused)
	{
		return; // 空窑/雨天破损暂停：进度保留、不吞料，恢复自动继续
	}
	BatchRemainingSeconds = FMath::Max(
		BatchRemainingSeconds - DeltaSeconds, 0.f);
	if (BatchRemainingSeconds > 0.f)
	{
		return;
	}
	// 一批完成：入成品仓（开窑时已保证装得下，钳制兜底防
	// 蓝图改小 ReadyCapacity 后溢出）。只广播不标脏：一批
	// 完成标脏会让自动存周期写盘，窑内状态靠下一次存档
	// 捕获当刻值（见存档注释）
	BatchState = ELDKilnBatchState::Idle;
	const int32 Before = ReadyCharcoalCount;
	ReadyCharcoalCount = FMath::Clamp(
		ReadyCharcoalCount + FMath::Max(CharcoalPerBatch, 1), 0,
		FMath::Max(ReadyCapacity, 1));
	OnBatchFinished.Broadcast(this, ReadyCharcoalCount - Before,
		ReadyCharcoalCount);
	OnKilnStateChanged.Broadcast(this);
}

void ALDKiln::RefreshTimer()
{
	UWorld* World = GetWorld();
	if (!World)
	{
		return;
	}
	FTimerManager& Timers = World->GetTimerManager();
	if (!IsSmoldering())
	{
		Timers.ClearTimer(SmolderTimer);
	}
	else if (!Timers.IsTimerActive(SmolderTimer))
	{
		const float Interval = FMath::Max(CheckIntervalSeconds, 1.f);
		// 首拍随机错峰：多座土窑不与鞣皮架/蜂箱同帧齐跳
		Timers.SetTimer(SmolderTimer, this,
			&ALDKiln::SmolderCheck, Interval, /*bLoop=*/true,
			/*FirstDelay=*/FMath::FRandRange(0.1f, Interval));
	}
}

void ALDKiln::EnsurePlaceholderVisuals()
{
	// 引擎内置 Cube（100cm 边长，与鞣皮架占位同口径）：
	// 正式网格未导入/未指定时仍有实体+末世染色，不隐形
	// 不白膜。加载失败静默（土窑数值照常运转）。
	UStaticMesh* Cube = LoadObject<UStaticMesh>(
		nullptr, TEXT("/Engine/BasicShapes/Cube.Cube"));
	if (!Cube)
	{
		return;
	}
	// 基座：蓝图已指定正式网格不动；否则占位 Cube+石灰褐
	// 染色（BeginPlay 先于建造组件占位盒检查，HasMesh
	// 为真不会被通用占位盒覆盖，同鞣皮架口径）
	if (Mesh && !Mesh->GetStaticMesh())
	{
		Mesh->SetStaticMesh(Cube);
		ApplyPlaceholderTint(BaseTintMaterial, Mesh, BasePlaceholderColor());
	}
	// 拼装件与布局表同序（BaseSlab 已落 Mesh 跳过）：
	// 按件名染色，蓝图已给组件指定网格时不覆盖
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
	if (EmberMesh && !EmberMesh->GetStaticMesh())
	{
		EmberMesh->SetStaticMesh(Cube);
		ApplyPlaceholderTint(EmberTintMaterial, EmberMesh,
			EmberColor(), /*bEmissive=*/true);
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
	if (CharcoalPileMesh && !CharcoalPileMesh->GetStaticMesh())
	{
		CharcoalPileMesh->SetStaticMesh(Cube);
		ApplyPlaceholderTint(PileTintMaterial,
			CharcoalPileMesh, CharcoalPileColor());
	}
}

void ALDKiln::RefreshVisual()
{
	const bool bSmoldering = IsSmoldering();
	// 玩家距离裁剪：远于 VisualCullDistance 关光源+烟件
	// （闷烧照常）；找不到玩家按远距处理（光源不常亮）
	bool bPlayerNear = false;
	if (APawn* Pawn = UGameplayStatics::GetPlayerPawn(this, 0))
	{
		bPlayerNear = FVector::Dist2D(Pawn->GetActorLocation(),
			GetActorLocation()) <= VisualCullDistance;
	}
	if (EmberMesh)
	{
		EmberMesh->SetVisibility(bSmoldering);
		if (bSmoldering)
		{
			// 余烬状态色：雨天暂停暗红（火被浇压）> 闷烧橙
			ApplyPlaceholderTint(EmberTintMaterial, EmberMesh,
				bWeatherPaused ? EmberPausedColor() : EmberColor(),
				/*bEmissive=*/true);
		}
	}
	for (UStaticMeshComponent* Smoke : SmokeMeshes)
	{
		if (Smoke)
		{
			Smoke->SetVisibility(bSmoldering && bPlayerNear);
		}
	}
	if (KilnLight)
	{
		// 光源参数按当前属性对齐（蓝图改过强度/半径时生效）；
		// 只在可见时写，远距不做无用功
		const bool bLightOn = bSmoldering && bPlayerNear;
		KilnLight->SetVisibility(bLightOn);
		if (bLightOn)
		{
			KilnLight->SetIntensity(LightIntensity);
			KilnLight->SetAttenuationRadius(LightRadius);
		}
	}
	if (CharcoalPileMesh)
	{
		CharcoalPileMesh->SetVisibility(ReadyCharcoalCount > 0);
	}
}

void ALDKiln::ApplyPlaceholderTint(UMaterialInstanceDynamic*& Mid,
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
		// （与鞣皮架占位色同口径）
		Mid->SetVectorParameterValue(TEXT("Color"), Color);
		Mid->SetVectorParameterValue(TEXT("BaseColor"), Color);
		Mid->SetVectorParameterValue(TEXT("Tint"), Color);
		if (bEmissive)
		{
			// 余烬自发光：母材质带同名参数才生效，无则靠
			// Color 橙色本身示意（不依赖 emissive 也不白膜）
			Mid->SetVectorParameterValue(TEXT("EmissiveColor"), Color);
			Mid->SetScalarParameterValue(TEXT("EmissiveIntensity"), 2.f);
		}
	}
}

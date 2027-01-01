#include "World/LDWaterPurifier.h"
#include "Components/BoxComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/StaticMesh.h"
#include "Engine/World.h"
#include "GameFramework/Pawn.h"
#include "Kismet/GameplayStatics.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "Systems/LDSaveSubsystem.h"
#include "TimerManager.h"

DEFINE_LOG_CATEGORY_STATIC(LogLDWaterPurifier, Log, All);

namespace
{
// 占位拼装色（灰黄低饱和末世色，绝不白膜；FColor 为 sRGB，构造
// FLinearColor 时转线性，与 LDRainCollector/LDCropPlot 占位色同
// 口径）。正式机身网格不染色，拼装件是常驻件恒染色。
FLinearColor BodyPlaceholderColor() { return FLinearColor(FColor(110, 92, 72)); }  // 锈褐机身
FLinearColor HopperColor() { return FLinearColor(FColor(96, 84, 66)); }            // 旧铁进水斗
FLinearColor FiberDrumColor() { return FLinearColor(FColor(122, 110, 78)); }       // 纤维滤芯筒灰黄
FLinearColor CharcoalDrumColor() { return FLinearColor(FColor(48, 46, 44)); }      // 木炭滤芯筒深灰黑
FLinearColor DrumExhaustedColor() { return FLinearColor(FColor(128, 72, 52)); }    // 耗尽锈红提示（优先于种类色）

// 滤芯种类中文名（交互提示文案用，未接本地化表口径同 GetInteractPrompt）
const TCHAR* FilterKindDisplayName(ELDPurifierFilterKind Kind)
{
	return Kind == ELDPurifierFilterKind::Charcoal
		? TEXT("木炭滤芯") : TEXT("纤维滤芯");
}
FLinearColor PipeColor() { return FLinearColor(FColor(90, 88, 80)); }              // 灰铁导水管
FLinearColor SpoutColor() { return FLinearColor(FColor(116, 88, 66)); }            // 锈褐出水嘴
FLinearColor BaseColor() { return FLinearColor(FColor(88, 72, 54)); }              // 旧木底座
FLinearColor DirtySightColor() { return FLinearColor(FColor(82, 100, 106)); }      // 灰蓝浑水位
FLinearColor CleanSightColor() { return FLinearColor(FColor(126, 150, 148)); }     // 浅灰青净水位
} // namespace

ALDWaterPurifier::ALDWaterPurifier()
{
	PrimaryActorTick.bCanEverTick = false; // 手机架构：低频定时器，不开 Tick

	// 旧单资源放置路径（ALDBuildPiece::TryPlace）的造价兜底；
	// 正式造价在建造构件表 WaterPurifier 行（木板+废铁+纤维）
	CostResource = TEXT("Scrap");
	CostAmount = 6;
	MaxHealth = 180.f;
	Health = MaxHealth;

	// 机身走继承的 Mesh 组件（建造 ghost 预览/占位盒口径与之
	// 对齐）；本类无碰撞，交互与防穿靠 HitBox（同收集器口径：
	// 正式网格简单碰撞不可靠，不靠它挡射线）
	if (Mesh)
	{
		Mesh->SetCollisionEnabled(ECollisionEnabled::NoCollision);
		Mesh->SetCastShadow(false); // 默认均衡档阴影预算留给建筑/角色
	}

	auto MakeAssemblyMesh = [this](const TCHAR* Name) -> UStaticMeshComponent*
	{
		UStaticMeshComponent* Comp =
			CreateDefaultSubobject<UStaticMeshComponent>(Name);
		Comp->SetupAttachment(RootComponent);
		Comp->SetCollisionEnabled(ECollisionEnabled::NoCollision);
		Comp->SetCastShadow(false);
		Comp->SetMobility(EComponentMobility::Movable); // 水位管升降需 Movable
		return Comp;
	};
	HopperMesh = MakeAssemblyMesh(TEXT("HopperMesh"));
	FilterDrumMesh = MakeAssemblyMesh(TEXT("FilterDrumMesh"));
	PipeMesh = MakeAssemblyMesh(TEXT("PipeMesh"));
	SpoutMesh = MakeAssemblyMesh(TEXT("SpoutMesh"));
	BaseMesh = MakeAssemblyMesh(TEXT("BaseMesh"));
	DirtySightMesh = MakeAssemblyMesh(TEXT("DirtySightMesh"));
	CleanSightMesh = MakeAssemblyMesh(TEXT("CleanSightMesh"));

	HitBox = CreateDefaultSubobject<UBoxComponent>(TEXT("HitBox"));
	HitBox->SetupAttachment(RootComponent);
	// 机身约 90×80cm、进水斗顶约 147cm：盒体罩住整台供射线
	// 命中与防穿机，不挡感染者/战斗射线（净水器不是掩体，与
	// 收集器/工作台同口径，只多挡 Pawn 防玩家站进机身）
	HitBox->InitBoxExtent(FVector(60.f, 50.f, 75.f));
	HitBox->SetRelativeLocation(FVector(0.f, 0.f, 75.f));
	HitBox->SetCollisionEnabled(ECollisionEnabled::QueryOnly);
	HitBox->SetCollisionObjectType(ECC_WorldStatic);
	HitBox->SetCollisionResponseToAllChannels(ECR_Ignore);
	HitBox->SetCollisionResponseToChannel(ECC_Visibility, ECR_Block);
	HitBox->SetCollisionResponseToChannel(ECC_Pawn, ECR_Block);
}

void ALDWaterPurifier::BeginPlay()
{
	Super::BeginPlay();
	if (PurifierId.IsNone())
	{
		// 自建件/手工摆放没填 Id：按落点坐标派生（10cm 粒度，
		// 建造吸附 300cm 网格下同点叠放才会撞，见存档结构注释）
		const FVector Loc = GetActorLocation();
		PurifierId = FName(*FString::Printf(TEXT("WaterPurifier_Built_%d_%d"),
			FMath::RoundToInt(Loc.X / 10.f), FMath::RoundToInt(Loc.Y / 10.f)));
	}
	// 新机自带满纤维滤芯、空仓（读档后以存档为准 ImportState
	// 覆盖种类与耐久，不会每读档刷满滤芯）
	DirtyUnits = 0;
	CleanUnits = 0;
	FilterKind = ELDPurifierFilterKind::Fiber;
	FilterCharges = GetMaxFilterCharges();
	FilterProgressSeconds = 0.f;
	ResolveBodyVisual();
	EnsureAssemblyVisuals();
	RefreshVisual();
	if (UWorld* World = GetWorld())
	{
		const float Interval = FMath::Max(CheckIntervalSeconds, 1.f);
		// 首拍随机错峰：预置台+自建件不与菜园/收集器同帧齐跳
		World->GetTimerManager().SetTimer(FilterTimer, this,
			&ALDWaterPurifier::FilterCheck, Interval, /*bLoop=*/true,
			/*FirstDelay=*/FMath::FRandRange(0.1f, Interval));
	}
}

void ALDWaterPurifier::EndPlay(const EEndPlayReason::Type EndPlayReason)
{
	GetWorldTimerManager().ClearTimer(FilterTimer);
	Super::EndPlay(EndPlayReason);
}

bool ALDWaterPurifier::Interact(AActor* Interactor)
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
		return false; // 与收集器/NPC Interact 同口径：距离校验在被交互方
	}
	RefreshVisual(); // 玩家已在跟前，水位管/滤芯筒立即对齐当前状态
	if (OnPurifierInteractRequested.IsBound())
	{
		// 集成方按取净水/换滤芯/放浑水优先级分发（见委托注释）；
		// 无可做动作时由集成方 Toast 说明（无浑水/队列满等），
		// 本类不碰背包也无法判断玩家带了什么
		OnPurifierInteractRequested.Broadcast(this, Who);
		return true;
	}
	// 无监听不做免费兜底：放入/取出/换芯都要动背包（主角
	// Interact 分支已绑委托，正常玩法走不到这里）
	return false;
}

FText ALDWaterPurifier::GetInteractPrompt() const
{
	// 优先级与集成方分发一致：取净水 > 换滤芯 > 放浑水/过滤中；
	// 文案带当前滤芯种类中文名与该种类上限
	const FText KindName = FText::FromString(FilterKindDisplayName(FilterKind));
	if (CleanUnits > 0)
	{
		return FText::Format(
			FText::FromString(TEXT("取净水 x{0}（内仓 {0}/{1}，浑水队列 {2}，{3} {4}/{5}）")),
			FText::AsNumber(CleanUnits),
			FText::AsNumber(FMath::Max(CleanCapacity, 1)),
			FText::AsNumber(DirtyUnits), KindName,
			FText::AsNumber(FilterCharges),
			FText::AsNumber(GetMaxFilterCharges()));
	}
	if (IsFilterExhausted())
	{
		// 两条换芯路径都报：集成方建议背包有木炭优先炭滤芯
		// （更耐用更快），无木炭走纤维（见 Docs/CharcoalFilter.md）
		return FText::Format(
			FText::FromString(TEXT("更换滤芯（{0}已耗尽；需木炭 x{1} 或纤维 x{2}，浑水队列 {3}）")),
			KindName,
			FText::AsNumber(GetFilterMaterialCostForKind(
				ELDPurifierFilterKind::Charcoal)),
			FText::AsNumber(GetFilterMaterialCostForKind(
				ELDPurifierFilterKind::Fiber)),
			FText::AsNumber(DirtyUnits));
	}
	if (GetDirtySpace() > 0)
	{
		return FText::Format(
			FText::FromString(TEXT("放入浑水（队列 {0}/{1}，{2} {3}/{4}）")),
			FText::AsNumber(DirtyUnits),
			FText::AsNumber(FMath::Max(DirtyCapacity, 1)), KindName,
			FText::AsNumber(FilterCharges),
			FText::AsNumber(GetMaxFilterCharges()));
	}
	return FText::Format(
		FText::FromString(TEXT("净水器过滤中（队列 {0}/{1}，{2} {3}/{4}）")),
		FText::AsNumber(DirtyUnits),
		FText::AsNumber(FMath::Max(DirtyCapacity, 1)), KindName,
		FText::AsNumber(FilterCharges),
		FText::AsNumber(GetMaxFilterCharges()));
}

int32 ALDWaterPurifier::TryLoadDirtyWater(int32 MaxUnits, AActor* Interactor)
{
	const int32 Loaded = FMath::Min(GetDirtySpace(), FMath::Max(MaxUnits, 0));
	if (Loaded <= 0)
	{
		return 0; // 队列满/无可放：不改状态，集成方不扣包或退回
	}
	DirtyUnits += Loaded;
	RefreshVisual();
	// 放入动了背包与队列，标脏合并自动存（过滤转换不标脏，
	// 口径见存档结构注释）
	ULDSaveSubsystem::MarkDirty(this);
	OnDirtyWaterLoaded.Broadcast(this, Interactor, Loaded);
	OnPurifierStateChanged.Broadcast(this);
	return Loaded;
}

int32 ALDWaterPurifier::TryTakeCleanWater(int32 MaxUnits, AActor* Interactor)
{
	const int32 Taken = FMath::Min(FMath::Max(CleanUnits, 0),
		FMath::Max(MaxUnits, 0));
	if (Taken <= 0)
	{
		return 0; // 内仓空/满包（容量 0）：不扣内仓，剩余留仓
	}
	CleanUnits -= Taken;
	RefreshVisual();
	ULDSaveSubsystem::MarkDirty(this);
	OnCleanWaterTaken.Broadcast(this, Interactor, Taken);
	OnPurifierStateChanged.Broadcast(this);
	return Taken;
}

int32 ALDWaterPurifier::AddCleanUnits(int32 Units)
{
	if (Units <= 0)
	{
		return 0;
	}
	const int32 Before = CleanUnits;
	CleanUnits = FMath::Clamp(CleanUnits + Units, 0,
		FMath::Max(CleanCapacity, 1));
	RefreshVisual();
	if (CleanUnits != Before)
	{
		OnPurifierStateChanged.Broadcast(this);
	}
	return CleanUnits - Before;
}

bool ALDWaterPurifier::TryReplaceFilter(AActor* Interactor)
{
	// 旧接口保留转纤维，保证旧调用不破
	return TryReplaceFilterWithKind(ELDPurifierFilterKind::Fiber, Interactor);
}

bool ALDWaterPurifier::TryReplaceFilterWithKind(ELDPurifierFilterKind Kind,
	AActor* Interactor)
{
	if (!IsFilterExhausted())
	{
		return false; // 滤芯未耗尽不换，集成方据此不扣/退回材料
	}
	FilterKind = Kind;
	FilterCharges = GetMaxFilterCharges(); // 按新种类上限回满
	// 换种类时已累积进度秒数钳到新种类每份秒数内（纤维 30 秒
	// 进度换木炭 20 秒不超限），队列原样保留不丢
	FilterProgressSeconds = FMath::Clamp(FilterProgressSeconds, 0.f,
		GetEffectiveFilterSecondsPerUnit());
	RefreshVisual(); // 滤芯筒颜色随种类切换（耗尽锈红解除）
	ULDSaveSubsystem::MarkDirty(this);
	OnFilterReplaced.Broadcast(this, Interactor);
	OnPurifierStateChanged.Broadcast(this);
	return true;
}

ELDPurifierFilterKind ALDWaterPurifier::GetFilterKind() const
{
	return FilterKind;
}

float ALDWaterPurifier::GetEffectiveFilterSecondsPerUnit() const
{
	return FMath::Max(FilterKind == ELDPurifierFilterKind::Charcoal
		? CharcoalFilterSecondsPerUnit : FilterSecondsPerUnit, 1.f);
}

int32 ALDWaterPurifier::GetMaxFilterCharges() const
{
	return FMath::Max(FilterKind == ELDPurifierFilterKind::Charcoal
		? CharcoalMaxFilterCharges : MaxFilterCharges, 1);
}

int32 ALDWaterPurifier::GetCurrentMaxFilterCharges() const
{
	return GetMaxFilterCharges(); // 别名同义，见头文件注释
}

FName ALDWaterPurifier::GetFilterMaterialItemIdForKind(
	ELDPurifierFilterKind Kind) const
{
	return Kind == ELDPurifierFilterKind::Charcoal
		? CharcoalFilterMaterialItemId : FilterMaterialItemId;
}

int32 ALDWaterPurifier::GetFilterMaterialCostForKind(
	ELDPurifierFilterKind Kind) const
{
	return FMath::Max(Kind == ELDPurifierFilterKind::Charcoal
		? CharcoalFilterMaterialCost : FilterMaterialCost, 1);
}

void ALDWaterPurifier::SimulateSeconds(float Seconds)
{
	const float Step = FMath::Max(CheckIntervalSeconds, 1.f);
	float Remaining = FMath::Max(Seconds, 0.f);
	int32 Guard = 0;
	while (Remaining > 0.f && Guard++ < 100000)
	{
		const float Dt = FMath::Min(Step, Remaining);
		StepFilter(Dt);
		Remaining -= Dt;
		if (!IsFiltering() && DirtyUnits <= 0)
		{
			break; // 队列滤空，后续步进无事可做
		}
	}
	RefreshVisual();
}

int32 ALDWaterPurifier::GetDirtySpace() const
{
	return FMath::Max(FMath::Max(DirtyCapacity, 1) - DirtyUnits, 0);
}

float ALDWaterPurifier::GetFilterProgress01() const
{
	// 按当前种类每份秒数算进度（木炭 20 秒/份分母更小）
	return FMath::Clamp(FilterProgressSeconds
		/ GetEffectiveFilterSecondsPerUnit(), 0.f, 1.f);
}

bool ALDWaterPurifier::IsFiltering() const
{
	return DirtyUnits > 0 && FilterCharges > 0
		&& CleanUnits < FMath::Max(CleanCapacity, 1);
}

FLDWaterPurifierSaveData ALDWaterPurifier::ExportState() const
{
	FLDWaterPurifierSaveData Data;
	Data.PurifierId = PurifierId;
	Data.DirtyUnits = DirtyUnits;
	Data.CleanUnits = CleanUnits;
	Data.FilterCharges = FilterCharges;
	Data.FilterProgressSeconds = FilterProgressSeconds;
	Data.FilterKind = static_cast<int32>(FilterKind);
	return Data;
}

void ALDWaterPurifier::ImportState(const FLDWaterPurifierSaveData& Data)
{
	// PurifierId 以本台配置/派生为准不被存档覆盖；各量钳到当前
	// 容量/上限（调参改小容量时旧档多出的水截断，不超容量）
	DirtyUnits = FMath::Clamp(Data.DirtyUnits, 0,
		FMath::Max(DirtyCapacity, 1));
	CleanUnits = FMath::Clamp(Data.CleanUnits, 0,
		FMath::Max(CleanCapacity, 1));
	// 滤芯种类先恢复（旧档无字段默认 0=纤维；非法值钳回 0），
	// 耐久/进度再按该种类上限钳（木炭档 40 次不被纤维 20 截断）
	FilterKind = Data.FilterKind
		== static_cast<int32>(ELDPurifierFilterKind::Charcoal)
		? ELDPurifierFilterKind::Charcoal : ELDPurifierFilterKind::Fiber;
	FilterCharges = FMath::Clamp(Data.FilterCharges, 0,
		GetMaxFilterCharges());
	FilterProgressSeconds = FMath::Clamp(Data.FilterProgressSeconds, 0.f,
		GetEffectiveFilterSecondsPerUnit());
	RefreshVisual();
}

void ALDWaterPurifier::FilterCheck()
{
	StepFilter(FMath::Max(CheckIntervalSeconds, 1.f));
	// 视觉距离裁剪：远处只推进数值不刷水位管（过滤照常，见类
	// 注释）；玩家靠近后下一拍补刷，交互时另有强刷
	if (APawn* Pawn = UGameplayStatics::GetPlayerPawn(this, 0))
	{
		if (FVector::Dist2D(Pawn->GetActorLocation(), GetActorLocation())
			<= VisualCullDistance)
		{
			RefreshVisual();
		}
	}
}

void ALDWaterPurifier::StepFilter(float DeltaSeconds)
{
	if (DeltaSeconds <= 0.f)
	{
		return;
	}
	float Remaining = DeltaSeconds;
	int32 Guard = 0;
	// 一拍可能跨多份（SimulateSeconds 大步/调参后间隔变大）：
	// 逐份结算，任一暂停条件（队列空/内仓满/滤芯耗尽）即停，
	// 已累积进度保留不丢
	while (Remaining > 0.f && Guard++ < 10000)
	{
		if (!IsFiltering())
		{
			break;
		}
		// 按当前种类每份秒数推进；进度先钳到上限内防调参/换芯
		// 后 Need 为负（换芯与读档已钳，此处兜底）
		const float SecondsPerUnit = GetEffectiveFilterSecondsPerUnit();
		FilterProgressSeconds = FMath::Clamp(FilterProgressSeconds,
			0.f, SecondsPerUnit);
		const float Need = SecondsPerUnit - FilterProgressSeconds;
		if (Remaining < Need)
		{
			FilterProgressSeconds += Remaining;
			Remaining = 0.f;
			break;
		}
		Remaining -= Need;
		FilterProgressSeconds = 0.f;
		--DirtyUnits;
		++CleanUnits;
		--FilterCharges;
		// 只广播不标脏：过滤转换标脏会让自动存周期写盘，仓内
		// 水量靠下一次存档捕获当刻值（口径见存档结构注释）
		OnPurifierStateChanged.Broadcast(this);
	}
}

void ALDWaterPurifier::ResolveBodyVisual()
{
	if (!Mesh || Mesh->GetStaticMesh())
	{
		return; // 蓝图/关卡已指定正式网格：以其为准，不覆盖不染色
	}
	// 占位机身：引擎 Cube 拉成约 90×80×110cm 箱体+锈褐染色，
	// 与拼装件组成整台，不隐形不白膜。正式网格到位后蓝图指定
	// 即走上面分支。加载失败静默（数值照常运转，拼装件仍在）。
	if (UStaticMesh* Cube = LoadObject<UStaticMesh>(
		nullptr, TEXT("/Engine/BasicShapes/Cube.Cube")))
	{
		Mesh->SetStaticMesh(Cube);
		Mesh->SetRelativeScale3D(FVector(0.9f, 0.8f, 1.1f));
		Mesh->SetRelativeLocation(FVector(0.f, 0.f, 55.f));
		ApplyPlaceholderTint(BodyTintMaterial, Mesh, BodyPlaceholderColor());
	}
}

void ALDWaterPurifier::EnsureAssemblyVisuals()
{
	// 引擎基础形拼装（Cube/Cylinder 100cm 边长，正面朝 +X）：
	// 进水斗压扁置顶、滤芯筒横置正面、导水管竖置、出水嘴斜置、
	// 底座垫底、双水位管贴正面两侧。蓝图已给组件指定网格时不
	// 覆盖（只补缺失的）。加载失败静默（数值照常运转）。
	UStaticMesh* Cylinder = LoadObject<UStaticMesh>(
		nullptr, TEXT("/Engine/BasicShapes/Cylinder.Cylinder"));
	UStaticMesh* Cube = LoadObject<UStaticMesh>(
		nullptr, TEXT("/Engine/BasicShapes/Cube.Cube"));
	if (HopperMesh && !HopperMesh->GetStaticMesh() && Cylinder)
	{
		HopperMesh->SetStaticMesh(Cylinder);
		// 进水斗约 65cm 直径、30cm 高，斗心高 132cm（机身顶上方）
		HopperMesh->SetRelativeScale3D(FVector(0.65f, 0.65f, 0.3f));
		HopperMesh->SetRelativeLocation(FVector(0.f, 0.f, 132.f));
		ApplyPlaceholderTint(HopperTintMaterial, HopperMesh, HopperColor());
	}
	if (FilterDrumMesh && !FilterDrumMesh->GetStaticMesh() && Cylinder)
	{
		FilterDrumMesh->SetStaticMesh(Cylinder);
		// 滤芯筒约 45cm 直径、80cm 长横置正面（绕 X 轴转 90° 使
		// 圆柱轴沿 Y），筒心高 105cm、探出机身正面
		FilterDrumMesh->SetRelativeScale3D(FVector(0.45f, 0.45f, 0.8f));
		FilterDrumMesh->SetRelativeLocation(FVector(38.f, 0.f, 105.f));
		FilterDrumMesh->SetRelativeRotation(FRotator(0.f, 0.f, 90.f));
		bDrumPlaceholder = true;
		ApplyPlaceholderTint(DrumTintMaterial, FilterDrumMesh,
			FilterKind == ELDPurifierFilterKind::Charcoal
				? CharcoalDrumColor() : FiberDrumColor());
	}
	if (PipeMesh && !PipeMesh->GetStaticMesh() && Cylinder)
	{
		PipeMesh->SetStaticMesh(Cylinder);
		// 导水管约 12cm 直径、70cm 长，贴机身正面竖置连接滤芯
		// 筒与出水嘴
		PipeMesh->SetRelativeScale3D(FVector(0.12f, 0.12f, 0.7f));
		PipeMesh->SetRelativeLocation(FVector(48.f, 0.f, 62.f));
		ApplyPlaceholderTint(PipeTintMaterial, PipeMesh, PipeColor());
	}
	if (SpoutMesh && !SpoutMesh->GetStaticMesh() && Cube)
	{
		SpoutMesh->SetStaticMesh(Cube);
		// 出水嘴约 35×16×12cm，导水管下端斜置朝外下方
		SpoutMesh->SetRelativeScale3D(FVector(0.35f, 0.16f, 0.12f));
		SpoutMesh->SetRelativeLocation(FVector(58.f, 0.f, 30.f));
		SpoutMesh->SetRelativeRotation(FRotator(-18.f, 0.f, 0.f));
		ApplyPlaceholderTint(SpoutTintMaterial, SpoutMesh, SpoutColor());
	}
	if (BaseMesh && !BaseMesh->GetStaticMesh() && Cube)
	{
		BaseMesh->SetStaticMesh(Cube);
		// 底座约 100×90×12cm 垫底，略宽于机身
		BaseMesh->SetRelativeScale3D(FVector(1.0f, 0.9f, 0.12f));
		BaseMesh->SetRelativeLocation(FVector(0.f, 0.f, 6.f));
		ApplyPlaceholderTint(BaseTintMaterial, BaseMesh, BaseColor());
	}
	auto SetupSightTube = [this, Cylinder](UStaticMeshComponent* Tube, float Y,
		UMaterialInstanceDynamic*& TintMaterial, const FLinearColor& Color)
	{
		if (Tube && !Tube->GetStaticMesh() && Cylinder)
		{
			Tube->SetStaticMesh(Cylinder);
			// 水位管约 12cm 直径，高度随水量在 RefreshVisual 里
			// 升降（此处先给满高占位，BeginPlay 随即强刷对齐）
			Tube->SetRelativeScale3D(FVector(0.12f, 0.12f, 0.6f));
			Tube->SetRelativeLocation(FVector(46.f, Y, 50.f));
			ApplyPlaceholderTint(TintMaterial, Tube, Color);
		}
	};
	SetupSightTube(DirtySightMesh, -22.f, DirtySightTintMaterial,
		DirtySightColor());
	SetupSightTube(CleanSightMesh, 22.f, CleanSightTintMaterial,
		CleanSightColor());
}

void ALDWaterPurifier::RefreshVisual()
{
	RefreshSightTube(DirtySightMesh,
		static_cast<float>(DirtyUnits) / FMath::Max(DirtyCapacity, 1), -22.f);
	RefreshSightTube(CleanSightMesh,
		static_cast<float>(CleanUnits) / FMath::Max(CleanCapacity, 1), 22.f);
	if (bDrumPlaceholder && FilterDrumMesh)
	{
		// 滤芯筒按种类染色（纤维灰黄/木炭深灰黑），耗尽锈红
		// 提示优先于种类色，换芯后恢复种类色（只染本类占位
		// 筒，正式网格不染）
		ApplyPlaceholderTint(DrumTintMaterial, FilterDrumMesh,
			IsFilterExhausted() ? DrumExhaustedColor()
			: FilterKind == ELDPurifierFilterKind::Charcoal
				? CharcoalDrumColor() : FiberDrumColor());
	}
}

void ALDWaterPurifier::RefreshSightTube(UStaticMeshComponent* Tube,
	float Fill01, float Y)
{
	if (!Tube)
	{
		return;
	}
	const float Fill = FMath::Clamp(Fill01, 0.f, 1.f);
	Tube->SetVisibility(Fill > 0.01f);
	if (Fill > 0.01f)
	{
		// 水位管底锚定：管底 20cm、满高 60cm，高度随水量缩放、
		// 中心随之抬升（正式机身尺寸随网格略有出入，待真机
		// 截图微调）
		Tube->SetRelativeScale3D(FVector(0.12f, 0.12f, 0.6f * Fill));
		Tube->SetRelativeLocation(FVector(46.f, Y, 20.f + 30.f * Fill));
	}
}

void ALDWaterPurifier::ApplyPlaceholderTint(UMaterialInstanceDynamic*& Mid,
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
		// （与 LDRainCollector 占位色同口径）
		Mid->SetVectorParameterValue(TEXT("Color"), Color);
		Mid->SetVectorParameterValue(TEXT("BaseColor"), Color);
		Mid->SetVectorParameterValue(TEXT("Tint"), Color);
	}
}

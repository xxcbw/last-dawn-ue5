#include "World/LDFermentBarrel.h"
#include "Components/BoxComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/StaticMesh.h"
#include "Engine/World.h"
#include "GameFramework/Pawn.h"
#include "Kismet/GameplayStatics.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "Systems/LDSaveSubsystem.h"
#include "TimerManager.h"

DEFINE_LOG_CATEGORY_STATIC(LogLDFermentBarrel, Log, All);

namespace
{
// 占位拼装色（灰黄低饱和末世色，绝不白膜；FColor 为 sRGB，构造
// FLinearColor 时转线性，与净水器/收集器占位色同口径）。正式
// 桶身网格不染色，拼装件是常驻件恒染色。
FLinearColor BodyPlaceholderColor() { return FLinearColor(FColor(116, 92, 62)); }  // 木褐桶身
FLinearColor LidIdleColor() { return FLinearColor(FColor(104, 84, 58)); }          // 空桶桶盖
FLinearColor LidFermentingColor() { return FLinearColor(FColor(104, 108, 72)); }   // 发酵中橄榄灰
FLinearColor LidReadyColor() { return FLinearColor(FColor(146, 96, 54)); }         // 酿成待取锈橙
FLinearColor HoopColor() { return FLinearColor(FColor(92, 88, 80)); }              // 灰铁桶箍
FLinearColor TapColor() { return FLinearColor(FColor(128, 104, 64)); }             // 旧黄铜龙头
FLinearColor BrewSightColor() { return FLinearColor(FColor(152, 116, 66)); }       // 琥珀酿液位
} // namespace

ALDFermentBarrel::ALDFermentBarrel()
{
	PrimaryActorTick.bCanEverTick = false; // 手机架构：低频定时器，不开 Tick

	// 旧单资源放置路径（ALDBuildPiece::TryPlace）的造价兜底；
	// 正式造价在建造构件表 FermentBarrel 行（木板+废铁+纤维）
	CostResource = TEXT("Plank");
	CostAmount = 6;
	MaxHealth = 160.f;
	Health = MaxHealth;

	// 桶身走继承的 Mesh 组件（建造 ghost 预览/占位盒口径与之
	// 对齐）；本类无碰撞，交互与防穿靠 HitBox（同净水器口径：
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
		Comp->SetMobility(EComponentMobility::Movable); // 液位管升降需 Movable
		return Comp;
	};
	LidMesh = MakeAssemblyMesh(TEXT("LidMesh"));
	HoopTopMesh = MakeAssemblyMesh(TEXT("HoopTopMesh"));
	HoopBottomMesh = MakeAssemblyMesh(TEXT("HoopBottomMesh"));
	TapMesh = MakeAssemblyMesh(TEXT("TapMesh"));
	BrewSightMesh = MakeAssemblyMesh(TEXT("BrewSightMesh"));

	HitBox = CreateDefaultSubobject<UBoxComponent>(TEXT("HitBox"));
	HitBox->SetupAttachment(RootComponent);
	// 桶身约 85cm 直径、桶盖顶约 112cm：盒体罩住整桶供射线
	// 命中与防穿桶，不挡感染者/战斗射线（发酵桶不是掩体，与
	// 净水器/收集器同口径，只多挡 Pawn 防玩家站进桶身）
	HitBox->InitBoxExtent(FVector(50.f, 50.f, 58.f));
	HitBox->SetRelativeLocation(FVector(0.f, 0.f, 58.f));
	HitBox->SetCollisionEnabled(ECollisionEnabled::QueryOnly);
	HitBox->SetCollisionObjectType(ECC_WorldStatic);
	HitBox->SetCollisionResponseToAllChannels(ECR_Ignore);
	HitBox->SetCollisionResponseToChannel(ECC_Visibility, ECR_Block);
	HitBox->SetCollisionResponseToChannel(ECC_Pawn, ECR_Block);
}

void ALDFermentBarrel::BeginPlay()
{
	Super::BeginPlay();
	if (BarrelId.IsNone())
	{
		// 自建件/手工摆放没填 Id：按落点坐标派生（10cm 粒度，
		// 建造吸附 300cm 网格下同点叠放才会撞，见存档结构注释）
		const FVector Loc = GetActorLocation();
		BarrelId = FName(*FString::Printf(TEXT("FermentBarrel_Built_%d_%d"),
			FMath::RoundToInt(Loc.X / 10.f), FMath::RoundToInt(Loc.Y / 10.f)));
	}
	// 新桶空桶起步（读档后以存档为准 ImportState 覆盖；存档
	// 合并说明见存档结构注释，合并前读档清零为已知缺口）
	PendingBatches = 0;
	ReadyBrew = 0;
	ProgressSeconds = 0.f;
	ResolveBodyVisual();
	EnsureAssemblyVisuals();
	RefreshVisual();
	RefreshTimer(); // 空桶不启表，投料后 TryLoadBatch 再启
}

void ALDFermentBarrel::EndPlay(const EEndPlayReason::Type EndPlayReason)
{
	GetWorldTimerManager().ClearTimer(FermentTimer);
	Super::EndPlay(EndPlayReason);
}

bool ALDFermentBarrel::Interact(AActor* Interactor)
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
		return false; // 与净水器/NPC Interact 同口径：距离校验在被交互方
	}
	RefreshVisual(); // 玩家已在跟前，液位管/桶盖色立即对齐当前状态
	if (OnFermentInteractRequested.IsBound())
	{
		// 集成方按取酿/投料优先级分发（见委托注释）；无可做
		// 动作时由集成方 Toast 说明（原料不足/批次已满等），
		// 本类不碰背包也无法判断玩家带了什么
		OnFermentInteractRequested.Broadcast(this, Who);
		return true;
	}
	// 无监听不做免费兜底：投料/取酿都要动背包（主角 Interact
	// 分支已绑委托，正常玩法走不到这里）
	return false;
}

FText ALDFermentBarrel::GetInteractPrompt() const
{
	// 优先级与集成方分发一致：取酿 > 投料/发酵中
	if (ReadyBrew > 0)
	{
		return FText::Format(
			FText::FromString(TEXT("取发酵酿 x{0}（成酿仓 {0}/{1}，待发酵 {2} 批）")),
			FText::AsNumber(ReadyBrew),
			FText::AsNumber(FMath::Max(ReadyCapacity, 1)),
			FText::AsNumber(PendingBatches));
	}
	if (GetBatchSpace() > 0)
	{
		return FText::Format(
			FText::FromString(TEXT("投料发酵（食料 x{0}+净水 x{1}，待发酵 {2}/{3} 批）")),
			FText::AsNumber(FMath::Max(FoodPerBatch, 1)),
			FText::AsNumber(FMath::Max(WaterPerBatch, 1)),
			FText::AsNumber(PendingBatches),
			FText::AsNumber(FMath::Max(MaxPendingBatches, 1)));
	}
	return FText::Format(
		FText::FromString(TEXT("发酵中（{0} 批排队，当前一批 {1}%）")),
		FText::AsNumber(PendingBatches),
		FText::AsNumber(FMath::RoundToInt(GetFermentProgress01() * 100.f)));
}

bool ALDFermentBarrel::TryLoadBatch(AActor* Interactor)
{
	if (GetBatchSpace() <= 0)
	{
		return false; // 批次已满：不改状态，集成方退回已扣原料
	}
	++PendingBatches;
	RefreshTimer();
	RefreshVisual();
	// 投料动了背包与桶内批次，标脏合并自动存（发酵推进不
	// 标脏，口径见存档结构注释）
	ULDSaveSubsystem::MarkDirty(this);
	OnBatchLoaded.Broadcast(this, Interactor, PendingBatches);
	OnFermentStateChanged.Broadcast(this);
	return true;
}

int32 ALDFermentBarrel::TryTakeBrew(int32 MaxUnits, AActor* Interactor)
{
	const int32 Taken = FMath::Min(FMath::Max(ReadyBrew, 0),
		FMath::Max(MaxUnits, 0));
	if (Taken <= 0)
	{
		return 0; // 成酿仓空/满包（容量 0）：不扣成酿，剩余留桶
	}
	ReadyBrew -= Taken;
	RefreshVisual();
	ULDSaveSubsystem::MarkDirty(this);
	OnBrewTaken.Broadcast(this, Interactor, Taken);
	OnFermentStateChanged.Broadcast(this);
	return Taken;
}

int32 ALDFermentBarrel::AddReadyBrew(int32 Units)
{
	if (Units <= 0)
	{
		return 0;
	}
	const int32 Before = ReadyBrew;
	ReadyBrew = FMath::Clamp(ReadyBrew + Units, 0,
		FMath::Max(ReadyCapacity, 1));
	RefreshVisual();
	if (ReadyBrew != Before)
	{
		OnFermentStateChanged.Broadcast(this);
	}
	return ReadyBrew - Before;
}

void ALDFermentBarrel::SimulateSeconds(float Seconds)
{
	const float Step = FMath::Max(CheckIntervalSeconds, 1.f);
	float Remaining = FMath::Max(Seconds, 0.f);
	int32 Guard = 0;
	while (Remaining > 0.f && Guard++ < 100000)
	{
		const float Dt = FMath::Min(Step, Remaining);
		StepFerment(Dt);
		Remaining -= Dt;
		if (!IsFermenting())
		{
			break; // 无批次/成酿仓暂停，后续步进无事可做
		}
	}
	RefreshTimer();
	RefreshVisual();
}

int32 ALDFermentBarrel::GetBatchSpace() const
{
	return FMath::Max(FMath::Max(MaxPendingBatches, 1) - PendingBatches, 0);
}

float ALDFermentBarrel::GetFermentProgress01() const
{
	return FMath::Clamp(ProgressSeconds
		/ FMath::Max(FermentSecondsPerBatch, 1.f), 0.f, 1.f);
}

bool ALDFermentBarrel::IsFermenting() const
{
	// 成酿仓装不下下一批产出时暂停（进度保留，取走成酿后
	// 自动继续，不溢出不吞原料）
	return PendingBatches > 0
		&& ReadyBrew + FMath::Max(BrewPerBatch, 1)
			<= FMath::Max(ReadyCapacity, 1);
}

FLDFermentBarrelSaveData ALDFermentBarrel::ExportState() const
{
	FLDFermentBarrelSaveData Data;
	Data.BarrelId = BarrelId;
	Data.PendingBatches = PendingBatches;
	Data.ReadyBrew = ReadyBrew;
	Data.ProgressSeconds = ProgressSeconds;
	return Data;
}

void ALDFermentBarrel::ImportState(const FLDFermentBarrelSaveData& Data)
{
	// BarrelId 以本桶配置/派生为准不被存档覆盖；各量钳到当前
	// 容量/上限（调参改小容量时旧档多出的批次/成酿截断）
	PendingBatches = FMath::Clamp(Data.PendingBatches, 0,
		FMath::Max(MaxPendingBatches, 1));
	ReadyBrew = FMath::Clamp(Data.ReadyBrew, 0,
		FMath::Max(ReadyCapacity, 1));
	ProgressSeconds = FMath::Clamp(Data.ProgressSeconds, 0.f,
		FMath::Max(FermentSecondsPerBatch, 1.f));
	RefreshTimer();
	RefreshVisual();
}

void ALDFermentBarrel::FermentCheck()
{
	StepFerment(FMath::Max(CheckIntervalSeconds, 1.f));
	RefreshTimer(); // 批次酿空即停表，回到零轮询
	// 视觉距离裁剪：远处只推进数值不刷液位管（发酵照常，见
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

void ALDFermentBarrel::StepFerment(float DeltaSeconds)
{
	if (DeltaSeconds <= 0.f)
	{
		return;
	}
	float Remaining = DeltaSeconds;
	int32 Guard = 0;
	// 一拍可能跨多批（SimulateSeconds 大步/调参后间隔变大）：
	// 逐批结算，任一暂停条件（无批次/成酿仓装不下）即停，
	// 已累积进度保留不丢
	while (Remaining > 0.f && Guard++ < 10000)
	{
		if (!IsFermenting())
		{
			break;
		}
		const float Need = FMath::Max(FermentSecondsPerBatch, 1.f)
			- ProgressSeconds;
		if (Remaining < Need)
		{
			ProgressSeconds += Remaining;
			Remaining = 0.f;
			break;
		}
		Remaining -= Need;
		ProgressSeconds = 0.f;
		--PendingBatches;
		ReadyBrew += FMath::Max(BrewPerBatch, 1);
		// 只广播不标脏：一批酿成标脏会让自动存周期写盘，桶内
		// 状态靠下一次存档捕获当刻值（口径见存档结构注释）
		OnBatchFinished.Broadcast(this);
		OnFermentStateChanged.Broadcast(this);
	}
}

void ALDFermentBarrel::RefreshTimer()
{
	UWorld* World = GetWorld();
	if (!World)
	{
		return;
	}
	FTimerManager& Timers = World->GetTimerManager();
	if (PendingBatches <= 0)
	{
		Timers.ClearTimer(FermentTimer);
	}
	else if (!Timers.IsTimerActive(FermentTimer))
	{
		const float Interval = FMath::Max(CheckIntervalSeconds, 1.f);
		// 首拍随机错峰：多只发酵桶不与净水器/菜园同帧齐跳
		Timers.SetTimer(FermentTimer, this,
			&ALDFermentBarrel::FermentCheck, Interval, /*bLoop=*/true,
			/*FirstDelay=*/FMath::FRandRange(0.1f, Interval));
	}
}

void ALDFermentBarrel::ResolveBodyVisual()
{
	if (!Mesh || Mesh->GetStaticMesh())
	{
		return; // 蓝图/关卡已指定正式网格：以其为准，不覆盖不染色
	}
	// 占位桶身：引擎 Cylinder 约 85cm 直径、105cm 高木桶形+
	// 木褐染色，与拼装件组成整桶，不隐形不白膜。正式网格到位
	// 后蓝图指定即走上面分支。加载失败静默（数值照常运转，
	// 拼装件仍在）。
	if (UStaticMesh* Cylinder = LoadObject<UStaticMesh>(
		nullptr, TEXT("/Engine/BasicShapes/Cylinder.Cylinder")))
	{
		Mesh->SetStaticMesh(Cylinder);
		Mesh->SetRelativeScale3D(FVector(0.85f, 0.85f, 1.05f));
		Mesh->SetRelativeLocation(FVector(0.f, 0.f, 52.5f));
		ApplyPlaceholderTint(BodyTintMaterial, Mesh, BodyPlaceholderColor());
	}
}

void ALDFermentBarrel::EnsureAssemblyVisuals()
{
	// 引擎基础形拼装（Cube/Cylinder 100cm 边长，正面朝 +X）：
	// 桶盖压扁置顶、双桶箍套桶身、龙头斜置正面下部、液位管
	// 贴正面。蓝图已给组件指定网格时不覆盖（只补缺失的）。
	// 加载失败静默（数值照常运转）。
	UStaticMesh* Cylinder = LoadObject<UStaticMesh>(
		nullptr, TEXT("/Engine/BasicShapes/Cylinder.Cylinder"));
	UStaticMesh* Cube = LoadObject<UStaticMesh>(
		nullptr, TEXT("/Engine/BasicShapes/Cube.Cube"));
	if (LidMesh && !LidMesh->GetStaticMesh() && Cylinder)
	{
		LidMesh->SetStaticMesh(Cylinder);
		// 桶盖约 90cm 直径、10cm 厚，盖心高 107cm（桶身顶上方）
		LidMesh->SetRelativeScale3D(FVector(0.9f, 0.9f, 0.1f));
		LidMesh->SetRelativeLocation(FVector(0.f, 0.f, 107.f));
		bLidPlaceholder = true;
		ApplyPlaceholderTint(LidTintMaterial, LidMesh, LidIdleColor());
	}
	auto SetupHoop = [this, Cylinder](UStaticMeshComponent* Hoop, float Z,
		UMaterialInstanceDynamic*& TintMaterial)
	{
		if (Hoop && !Hoop->GetStaticMesh() && Cylinder)
		{
			Hoop->SetStaticMesh(Cylinder);
			// 桶箍约 88cm 直径、8cm 高薄环，略探出桶身
			Hoop->SetRelativeScale3D(FVector(0.88f, 0.88f, 0.08f));
			Hoop->SetRelativeLocation(FVector(0.f, 0.f, Z));
			ApplyPlaceholderTint(TintMaterial, Hoop, HoopColor());
		}
	};
	SetupHoop(HoopTopMesh, 86.f, HoopTopTintMaterial);
	SetupHoop(HoopBottomMesh, 20.f, HoopBottomTintMaterial);
	if (TapMesh && !TapMesh->GetStaticMesh() && Cube)
	{
		TapMesh->SetStaticMesh(Cube);
		// 龙头约 30×14×14cm，桶身正面下部斜置朝外下方（取酿口）
		TapMesh->SetRelativeScale3D(FVector(0.3f, 0.14f, 0.14f));
		TapMesh->SetRelativeLocation(FVector(48.f, 0.f, 30.f));
		TapMesh->SetRelativeRotation(FRotator(-14.f, 0.f, 0.f));
		ApplyPlaceholderTint(TapTintMaterial, TapMesh, TapColor());
	}
	if (BrewSightMesh && !BrewSightMesh->GetStaticMesh() && Cylinder)
	{
		BrewSightMesh->SetStaticMesh(Cylinder);
		// 液位管约 12cm 直径，高度随成酿仓在 RefreshVisual 里
		// 升降（此处先给满高占位，BeginPlay 随即强刷对齐）
		BrewSightMesh->SetRelativeScale3D(FVector(0.12f, 0.12f, 0.6f));
		BrewSightMesh->SetRelativeLocation(FVector(44.f, 24.f, 50.f));
		ApplyPlaceholderTint(BrewSightTintMaterial, BrewSightMesh,
			BrewSightColor());
	}
}

void ALDFermentBarrel::RefreshVisual()
{
	if (BrewSightMesh)
	{
		const float Fill = FMath::Clamp(
			static_cast<float>(ReadyBrew) / FMath::Max(ReadyCapacity, 1),
			0.f, 1.f);
		BrewSightMesh->SetVisibility(Fill > 0.01f);
		if (Fill > 0.01f)
		{
			// 液位管底锚定：管底 20cm、满高 60cm，高度随成酿
			// 缩放、中心随之抬升（待真机截图微调）
			BrewSightMesh->SetRelativeScale3D(FVector(0.12f, 0.12f, 0.6f * Fill));
			BrewSightMesh->SetRelativeLocation(FVector(44.f, 24.f, 20.f + 30.f * Fill));
		}
	}
	if (bLidPlaceholder && LidMesh)
	{
		// 桶盖状态色：有成酿待取锈橙 > 发酵中橄榄灰 > 空桶木色
		// （只染本类占位盖，正式网格不染）
		ApplyPlaceholderTint(LidTintMaterial, LidMesh,
			ReadyBrew > 0 ? LidReadyColor()
			: (PendingBatches > 0 ? LidFermentingColor() : LidIdleColor()));
	}
}

void ALDFermentBarrel::ApplyPlaceholderTint(UMaterialInstanceDynamic*& Mid,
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
		// （与净水器占位色同口径）
		Mid->SetVectorParameterValue(TEXT("Color"), Color);
		Mid->SetVectorParameterValue(TEXT("BaseColor"), Color);
		Mid->SetVectorParameterValue(TEXT("Tint"), Color);
	}
}

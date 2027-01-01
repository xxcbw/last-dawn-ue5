#include "World/LDCompostBin.h"
#include "Components/BoxComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/StaticMesh.h"
#include "Engine/World.h"
#include "GameFramework/Pawn.h"
#include "Kismet/GameplayStatics.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "Systems/LDSaveSubsystem.h"
#include "TimerManager.h"

DEFINE_LOG_CATEGORY_STATIC(LogLDCompostBin, Log, All);

const FName ALDCompostBin::BuildPieceId = TEXT("CompostBin");

namespace
{
// 占位拼装色（灰黄低饱和末世色，绝不白膜；FColor 为 sRGB，
// 构造 FLinearColor 时转线性，与发酵桶/蓄电池组占位色同口
// 径）。正式底座网格不染色，拼装件是常驻件恒染色；土堆色
// 是状态信号（堆肥中橄榄褐/成肥待取深褐），压低饱和不做
// 鲜艳网游色。
FLinearColor PlinthColor() { return FLinearColor(FColor(104, 84, 58)); }       // 木褐台板
FLinearColor PostColor() { return FLinearColor(FColor(96, 74, 50)); }         // 角柱深木
FLinearColor SlatColor() { return FLinearColor(FColor(122, 96, 64)); }        // 板条木
FLinearColor SlatAltColor() { return FLinearColor(FColor(110, 86, 58)); }     // 板条隔行深一档
FLinearColor LidColor() { return FLinearColor(FColor(104, 82, 56)); }         // 后半箱盖
FLinearColor HatchColor() { return FLinearColor(FColor(88, 68, 46)); }        // 取肥小门深木
FLinearColor HandleColor() { return FLinearColor(FColor(92, 88, 80)); }       // 灰铁门把
FLinearColor SoilCompostingColor() { return FLinearColor(FColor(96, 88, 58)); } // 堆肥中橄榄褐
FLinearColor SoilReadyColor() { return FLinearColor(FColor(74, 58, 40)); }      // 成肥待取深褐
} // namespace

TArray<FLDItemAmount> ALDCompostBin::BuildCosts()
{
	// 木板做箱体板条、纤维做绑扎与箱底透气层；无废铁
	// （低成本农具定位，造价高于晾晒架 4+4、低于发酵桶
	// 6+2+2）。Id 实查物品表：Plank 木板、Fiber 纤维均存在。
	return { FLDItemAmount(TEXT("Plank"), 6),
		FLDItemAmount(TEXT("Fiber"), 4) };
}

TArray<FLDItemAmount> ALDCompostBin::DefaultInputPoints()
{
	// 投料点数表（Count = 一件折算点数）：生肉/生鱼高氮最
	// 易腐 3 点，食料/烤食/烤鱼/兽骨 2 点，纤维/鸡蛋 1
	// 点凑点保底。Id 均实查物品表存在（见头文件类注释）；
	// 草药 Herb 是药品原料不收，防误投。
	return {
		FLDItemAmount(TEXT("RawMeat"), 3),
		FLDItemAmount(TEXT("RawFish"), 3),
		FLDItemAmount(TEXT("Food"), 2),
		FLDItemAmount(TEXT("CookedFood"), 2),
		FLDItemAmount(TEXT("CookedFish"), 2),
		FLDItemAmount(TEXT("Bone"), 2),
		FLDItemAmount(TEXT("Fiber"), 1),
		FLDItemAmount(TEXT("Egg"), 1),
	};
}

const TArray<FLDPreviewPartLayout>& ALDCompostBin::GetPlaceholderPartLayouts()
{
	// 本体拼装与 ghost 预览共用同一张表（同蓄电池组口
	// 径）：底座走继承 Mesh，其余为拼装件。取肥小门朝 +Y
	// （正面），后半箱盖盖住 -Y 半边、前半敞口露土堆。尺
	// 寸为骨架值，朝向/尺寸待首次编译真机截图确认。
	static const TArray<FLDPreviewPartLayout> Layouts = []()
	{
		TArray<FLDPreviewPartLayout> Result;
		auto AddPart = [&Result](const TCHAR* Name, const FVector& Location,
			const FVector& SizeCm)
		{
			FLDPreviewPartLayout Layout;
			Layout.PartName = FName(Name);
			Layout.Location = Location;
			Layout.Scale = SizeCm / 100.f; // 引擎 Cube 100cm 边长
			Layout.Rotation = FRotator::ZeroRotator;
			Result.Add(Layout);
		};
		AddPart(TEXT("BasePlinth"), FVector(0.f, 0.f, 5.f), FVector(132.f, 102.f, 10.f));
		// 土堆色罩：名义尺寸为半满档，实际高度随料量在
		// RefreshVisual 里升降（底锚定箱底上方），空箱隐藏
		AddPart(TEXT("SoilMound"), FVector(0.f, 0.f, 30.f), FVector(104.f, 74.f, 36.f));
		// 四角柱（F = 正面 +Y，B = 背面 -Y）
		AddPart(TEXT("PostFL"), FVector(-55.f, 40.f, 45.f), FVector(10.f, 10.f, 80.f));
		AddPart(TEXT("PostFR"), FVector(55.f, 40.f, 45.f), FVector(10.f, 10.f, 80.f));
		AddPart(TEXT("PostBL"), FVector(-55.f, -40.f, 45.f), FVector(10.f, 10.f, 80.f));
		AddPart(TEXT("PostBR"), FVector(55.f, -40.f, 45.f), FVector(10.f, 10.f, 80.f));
		// 前后板条三行留缝透气（堆肥箱标志性外观）
		AddPart(TEXT("SlatFrontLow"), FVector(0.f, 43.f, 22.f), FVector(120.f, 6.f, 16.f));
		AddPart(TEXT("SlatFrontMid"), FVector(0.f, 43.f, 44.f), FVector(120.f, 6.f, 16.f));
		AddPart(TEXT("SlatFrontHigh"), FVector(0.f, 43.f, 66.f), FVector(120.f, 6.f, 16.f));
		AddPart(TEXT("SlatBackLow"), FVector(0.f, -43.f, 22.f), FVector(120.f, 6.f, 16.f));
		AddPart(TEXT("SlatBackMid"), FVector(0.f, -43.f, 44.f), FVector(120.f, 6.f, 16.f));
		AddPart(TEXT("SlatBackHigh"), FVector(0.f, -43.f, 66.f), FVector(120.f, 6.f, 16.f));
		// 左右板条三行
		AddPart(TEXT("SlatLeftLow"), FVector(-58.f, 0.f, 22.f), FVector(6.f, 80.f, 16.f));
		AddPart(TEXT("SlatLeftMid"), FVector(-58.f, 0.f, 44.f), FVector(6.f, 80.f, 16.f));
		AddPart(TEXT("SlatLeftHigh"), FVector(-58.f, 0.f, 66.f), FVector(6.f, 80.f, 16.f));
		AddPart(TEXT("SlatRightLow"), FVector(58.f, 0.f, 22.f), FVector(6.f, 80.f, 16.f));
		AddPart(TEXT("SlatRightMid"), FVector(58.f, 0.f, 44.f), FVector(6.f, 80.f, 16.f));
		AddPart(TEXT("SlatRightHigh"), FVector(58.f, 0.f, 66.f), FVector(6.f, 80.f, 16.f));
		// 后半箱盖（前半敞口投料/看土堆）
		AddPart(TEXT("LidBack"), FVector(0.f, -24.f, 88.f), FVector(124.f, 44.f, 6.f));
		// 正面取肥小门 + 灰铁门把（凸出板条面）
		AddPart(TEXT("HatchPanel"), FVector(0.f, 47.f, 30.f), FVector(64.f, 5.f, 36.f));
		AddPart(TEXT("HatchHandle"), FVector(0.f, 51.f, 30.f), FVector(20.f, 4.f, 6.f));
		return Result;
	}();
	return Layouts;
}

ALDCompostBin::ALDCompostBin()
{
	PrimaryActorTick.bCanEverTick = false; // 手机架构：低频定时器，不开 Tick

	// 旧单资源放置路径造价兜底；正式造价在建造构件表
	// CompostBin 行（BuildCosts）。耐久即 Health，与构件表
	// MaxHealth 140 一致。
	CostResource = TEXT("Plank");
	CostAmount = 6;
	MaxHealth = BuildMaxHealth;
	Health = MaxHealth;

	InputPointTable = DefaultInputPoints();

	// 底座走继承 Mesh：无碰撞不挡路（阻挡靠 HitBox），不投
	// 阴影（默认均衡档阴影预算留给建筑/角色）
	if (Mesh)
	{
		Mesh->SetCollisionEnabled(ECollisionEnabled::NoCollision);
		Mesh->SetCastShadow(false);
	}

	// 按布局表定形拼装组件（BasePlinth 走继承 Mesh 跳过；
	// 顺序与 EnsureAssemblyVisuals 遍历一致，不可只改一处）
	for (const FLDPreviewPartLayout& Layout : GetPlaceholderPartLayouts())
	{
		if (Layout.PartName == FName(TEXT("BasePlinth")))
		{
			continue;
		}
		UStaticMeshComponent* Comp =
			CreateDefaultSubobject<UStaticMeshComponent>(Layout.PartName);
		Comp->SetupAttachment(RootComponent);
		Comp->SetCollisionEnabled(ECollisionEnabled::NoCollision);
		Comp->SetCastShadow(false);
		Comp->SetMobility(EComponentMobility::Movable); // 土堆升降需 Movable
		if (Layout.PartName == FName(TEXT("SoilMound")))
		{
			SoilMoundMesh = Comp;
			SoilTintIndex = AssemblyParts.Num();
		}
		AssemblyParts.Add(Comp);
		AssemblyTints.Add(nullptr);
	}

	HitBox = CreateDefaultSubobject<UBoxComponent>(TEXT("HitBox"));
	HitBox->SetupAttachment(RootComponent);
	// 罩住箱体+箱盖：Visibility 供交互射线、Pawn 防穿箱；
	// 不挡感染者/战斗射线（堆肥箱不是掩体，与发酵桶同口
	// 径，只多挡 Pawn 防玩家站进箱体）
	HitBox->InitBoxExtent(FVector(66.f, 52.f, 46.f));
	HitBox->SetRelativeLocation(FVector(0.f, 0.f, 46.f));
	HitBox->SetCollisionEnabled(ECollisionEnabled::QueryOnly);
	HitBox->SetCollisionObjectType(ECC_WorldStatic);
	HitBox->SetCollisionResponseToAllChannels(ECR_Ignore);
	HitBox->SetCollisionResponseToChannel(ECC_Visibility, ECR_Block);
	HitBox->SetCollisionResponseToChannel(ECC_Pawn, ECR_Block);
}

void ALDCompostBin::BeginPlay()
{
	Super::BeginPlay();
	if (BinId.IsNone())
	{
		// 自建件/手工摆放没填 Id：按落点坐标派生（10cm 粒度，
		// 同晾晒架口径，见存档结构注释）
		const FVector Loc = GetActorLocation();
		BinId = FName(*FString::Printf(TEXT("CompostBin_Built_%d_%d"),
			FMath::RoundToInt(Loc.X / 10.f), FMath::RoundToInt(Loc.Y / 10.f)));
	}
	// 新箱空箱起步（读档后以存档为准 ImportState 覆盖；存档
	// 合并说明见存档结构注释，合并前读档清零为已知缺口）
	CompostPoints = 0;
	ReadyFertilizer = 0;
	ProgressSeconds = 0.f;
	SoilVisualState = -1;
	EnsureAssemblyVisuals();
	RefreshVisual();
	RefreshTimer(); // 空箱不启表，投料够一轮后 TryLoadItem 再启
}

void ALDCompostBin::EndPlay(const EEndPlayReason::Type EndPlayReason)
{
	GetWorldTimerManager().ClearTimer(CompostTimer);
	Super::EndPlay(EndPlayReason);
}

bool ALDCompostBin::Interact(AActor* Interactor)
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
		return false; // 与发酵桶/NPC Interact 同口径：距离校验在被交互方
	}
	RefreshVisual(); // 玩家已在跟前，土堆高度/颜色立即对齐当前状态
	if (OnCompostInteractRequested.IsBound())
	{
		// 集成方按 GetSuggestedInteractAction 分发（见委托
		// 注释）；无可投有机物时由集成方 Toast 说明，本类不
		// 碰背包也无法判断玩家带了什么
		OnCompostInteractRequested.Broadcast(this, Who);
		return true;
	}
	// 无监听不做免费兜底：投料/取肥都要动背包（主角
	// Interact 分支已绑委托，正常玩法走不到这里）
	return false;
}

ELDCompostInteractAction ALDCompostBin::GetSuggestedInteractAction() const
{
	// 优先级与提示文案一致：取肥 > 投料 > 料仓满
	if (ReadyFertilizer > 0)
	{
		return ELDCompostInteractAction::TakeFertilizer;
	}
	if (GetFreePoints() > 0)
	{
		return ELDCompostInteractAction::LoadOrganic;
	}
	return ELDCompostInteractAction::BinFull;
}

FText ALDCompostBin::GetInteractPrompt() const
{
	switch (GetSuggestedInteractAction())
	{
	case ELDCompostInteractAction::TakeFertilizer:
		return FText::Format(
			FText::FromString(TEXT("取有机肥 x{0}（成肥仓 {0}/{1}，料仓 {2} 点）")),
			FText::AsNumber(ReadyFertilizer),
			FText::AsNumber(FMath::Max(ReadyCapacity, 1)),
			FText::AsNumber(CompostPoints));
	case ELDCompostInteractAction::BinFull:
		return FText::Format(
			FText::FromString(TEXT("堆肥箱料仓已满（{0} 点，堆肥中 {1}%）")),
			FText::AsNumber(CompostPoints),
			FText::AsNumber(FMath::RoundToInt(GetCompostProgress01() * 100.f)));
	case ELDCompostInteractAction::LoadOrganic:
	default:
		if (GetPointsToNextCycle() > 0)
		{
			// 点数不足一轮：明说还差几点，不假装已在堆肥
			return FText::Format(
				FText::FromString(TEXT("投有机物堆肥（料仓 {0}/{1} 点，还差 {2} 点开始堆肥）")),
				FText::AsNumber(CompostPoints),
				FText::AsNumber(FMath::Max(MaxCompostPoints, 1)),
				FText::AsNumber(GetPointsToNextCycle()));
		}
		return FText::Format(
			FText::FromString(TEXT("投有机物堆肥（料仓 {0}/{1} 点，本轮 {2}%）")),
			FText::AsNumber(CompostPoints),
			FText::AsNumber(FMath::Max(MaxCompostPoints, 1)),
			FText::AsNumber(FMath::RoundToInt(GetCompostProgress01() * 100.f)));
	}
}

int32 ALDCompostBin::GetCompostPointsFor(FName InputItemId) const
{
	for (const FLDItemAmount& Row : InputPointTable)
	{
		if (Row.ItemId == InputItemId)
		{
			return FMath::Max(Row.Count, 0);
		}
	}
	return 0; // 不在投料表：不收（不编造表外有机物）
}

bool ALDCompostBin::TryLoadItem(FName InputItemId, AActor* Interactor)
{
	const int32 Points = GetCompostPointsFor(InputItemId);
	if (Points <= 0)
	{
		return false; // 表外有机物：不改状态，集成方退回已扣物品
	}
	if (CompostPoints + Points > FMath::Max(MaxCompostPoints, 1))
	{
		return false; // 投后超料仓上限：整件拒绝，不部分吞件
	}
	CompostPoints += Points;
	RefreshTimer();
	RefreshVisual();
	// 投料动了背包与箱内点数，标脏合并自动存（堆肥推进不
	// 标脏，口径见存档结构注释）
	ULDSaveSubsystem::MarkDirty(this);
	OnOrganicLoaded.Broadcast(this, Interactor, InputItemId, Points, CompostPoints);
	OnCompostStateChanged.Broadcast(this);
	return true;
}

int32 ALDCompostBin::TryTakeFertilizer(int32 MaxUnits, AActor* Interactor)
{
	const int32 Taken = FMath::Min(FMath::Max(ReadyFertilizer, 0),
		FMath::Max(MaxUnits, 0));
	if (Taken <= 0)
	{
		return 0; // 成肥仓空/满包（容量 0）：不扣成肥，剩余留箱
	}
	ReadyFertilizer -= Taken;
	RefreshVisual();
	ULDSaveSubsystem::MarkDirty(this);
	OnFertilizerTaken.Broadcast(this, Interactor, Taken);
	OnCompostStateChanged.Broadcast(this);
	return Taken;
}

int32 ALDCompostBin::AddReadyFertilizer(int32 Units)
{
	if (Units <= 0)
	{
		return 0;
	}
	const int32 Before = ReadyFertilizer;
	ReadyFertilizer = FMath::Clamp(ReadyFertilizer + Units, 0,
		FMath::Max(ReadyCapacity, 1));
	RefreshVisual();
	if (ReadyFertilizer != Before)
	{
		OnCompostStateChanged.Broadcast(this);
	}
	return ReadyFertilizer - Before;
}

void ALDCompostBin::SimulateSeconds(float Seconds)
{
	const float Step = FMath::Max(CheckIntervalSeconds, 1.f);
	float Remaining = FMath::Max(Seconds, 0.f);
	int32 Guard = 0;
	while (Remaining > 0.f && Guard++ < 100000)
	{
		const float Dt = FMath::Min(Step, Remaining);
		StepCompost(Dt);
		Remaining -= Dt;
		if (!IsComposting())
		{
			break; // 点数不足一轮/成肥仓暂停，后续步进无事可做
		}
	}
	RefreshTimer();
	RefreshVisual();
}

int32 ALDCompostBin::GetFreePoints() const
{
	return FMath::Max(FMath::Max(MaxCompostPoints, 1) - CompostPoints, 0);
}

int32 ALDCompostBin::GetPointsToNextCycle() const
{
	return FMath::Max(FMath::Max(PointsPerFertilizer, 1) - CompostPoints, 0);
}

float ALDCompostBin::GetCompostProgress01() const
{
	return FMath::Clamp(ProgressSeconds
		/ FMath::Max(CompostSecondsPerFertilizer, 1.f), 0.f, 1.f);
}

bool ALDCompostBin::IsComposting() const
{
	// 点数够一轮且成肥仓装得下下一份产出才堆；成肥仓满
	// 暂停（进度保留，取走有机肥后自动继续，不溢出不吞料）
	return CompostPoints >= FMath::Max(PointsPerFertilizer, 1)
		&& ReadyFertilizer < FMath::Max(ReadyCapacity, 1);
}

FLDCompostBinSaveData ALDCompostBin::ExportState() const
{
	FLDCompostBinSaveData Data;
	Data.BinId = BinId;
	Data.Location = GetActorLocation();
	Data.Rotation = GetActorRotation();
	Data.Health = Health;
	Data.CompostPoints = CompostPoints;
	Data.ReadyFertilizer = ReadyFertilizer;
	Data.ProgressSeconds = ProgressSeconds;
	return Data;
}

void ALDCompostBin::ImportState(const FLDCompostBinSaveData& Data)
{
	// BinId 以本箱配置/派生为准不被存档覆盖；Location/
	// Rotation 不传送（落点以建造重生/关卡为准）；Health
	// 仅在记录过（>=0）时钳制恢复（预置箱无建造记录靠它
	// 恢复破损状态，自建箱与建造记录同刻导出一致）；各量
	// 钳到当前容量/上限（调参改小容量时旧档多出的点数/
	// 成肥截断）
	if (Data.Health >= 0.f)
	{
		Health = FMath::Clamp(Data.Health, 0.f, FMath::Max(MaxHealth, 1.f));
	}
	CompostPoints = FMath::Clamp(Data.CompostPoints, 0,
		FMath::Max(MaxCompostPoints, 1));
	ReadyFertilizer = FMath::Clamp(Data.ReadyFertilizer, 0,
		FMath::Max(ReadyCapacity, 1));
	ProgressSeconds = FMath::Clamp(Data.ProgressSeconds, 0.f,
		FMath::Max(CompostSecondsPerFertilizer, 1.f));
	RefreshTimer();
	RefreshVisual();
}

void ALDCompostBin::CompostCheck()
{
	StepCompost(FMath::Max(CheckIntervalSeconds, 1.f));
	RefreshTimer(); // 点数不足一轮即停表，回到零轮询
	// 视觉距离裁剪：远处只推进数值不刷土堆（堆肥照常，见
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

void ALDCompostBin::StepCompost(float DeltaSeconds)
{
	if (DeltaSeconds <= 0.f)
	{
		return;
	}
	float Remaining = DeltaSeconds;
	int32 Guard = 0;
	// 一拍可能跨多轮（SimulateSeconds 大步/调参后间隔变
	// 大）：逐轮结算，任一暂停条件（点数不足一轮/成肥仓
	// 满）即停，已累积进度保留不丢
	while (Remaining > 0.f && Guard++ < 10000)
	{
		if (!IsComposting())
		{
			break;
		}
		const float Need = FMath::Max(CompostSecondsPerFertilizer, 1.f)
			- ProgressSeconds;
		if (Remaining < Need)
		{
			ProgressSeconds += Remaining;
			Remaining = 0.f;
			break;
		}
		Remaining -= Need;
		ProgressSeconds = 0.f;
		CompostPoints -= FMath::Max(PointsPerFertilizer, 1);
		++ReadyFertilizer;
		// 只广播不标脏：一轮堆成标脏会让自动存周期写盘，箱
		// 内状态靠下一次存档捕获当刻值（口径见存档结构注释）
		OnFertilizerFinished.Broadcast(this);
		OnCompostStateChanged.Broadcast(this);
	}
}

void ALDCompostBin::RefreshTimer()
{
	UWorld* World = GetWorld();
	if (!World)
	{
		return;
	}
	FTimerManager& Timers = World->GetTimerManager();
	if (CompostPoints < FMath::Max(PointsPerFertilizer, 1))
	{
		// 空箱/点数不足一轮：停表零轮询（只有成肥待取也停表）
		Timers.ClearTimer(CompostTimer);
	}
	else if (!Timers.IsTimerActive(CompostTimer))
	{
		const float Interval = FMath::Max(CheckIntervalSeconds, 1.f);
		// 首拍随机错峰：多座堆肥箱不与发酵桶/菜园同帧齐跳
		Timers.SetTimer(CompostTimer, this,
			&ALDCompostBin::CompostCheck, Interval, /*bLoop=*/true,
			/*FirstDelay=*/FMath::FRandRange(0.1f, Interval));
	}
}

void ALDCompostBin::EnsureAssemblyVisuals()
{
	UStaticMesh* Cube = LoadObject<UStaticMesh>(
		nullptr, TEXT("/Engine/BasicShapes/Cube.Cube"));
	if (!Cube)
	{
		return; // 基础形载不到静默（数值照常运转，HitBox 仍在）
	}
	const TArray<FLDPreviewPartLayout>& Layouts = GetPlaceholderPartLayouts();
	// 底座走继承 Mesh：未指定网格时套占位底座（HasMesh 为
	// 真，建造组件不再套通用占位盒）；蓝图正式网格不覆盖
	if (Mesh && !Mesh->GetStaticMesh() && !Layouts.IsEmpty())
	{
		const FLDPreviewPartLayout& Plinth = Layouts[0];
		Mesh->SetStaticMesh(Cube);
		Mesh->SetRelativeLocation(Plinth.Location);
		Mesh->SetRelativeScale3D(Plinth.Scale);
		Mesh->SetRelativeRotation(Plinth.Rotation);
		ApplyPlaceholderTint(BodyTintMaterial, Mesh, PlinthColor());
	}
	// 拼装件按布局表逐件落地+染色（顺序与构造一致，跳过
	// 首件 BasePlinth）；蓝图已给组件指定网格时不覆盖
	int32 PartIndex = 0;
	for (const FLDPreviewPartLayout& Layout : Layouts)
	{
		if (Layout.PartName == FName(TEXT("BasePlinth")))
		{
			continue;
		}
		if (!AssemblyParts.IsValidIndex(PartIndex))
		{
			break;
		}
		UStaticMeshComponent* Comp = AssemblyParts[PartIndex].Get();
		if (Comp && !Comp->GetStaticMesh())
		{
			Comp->SetStaticMesh(Cube);
			Comp->SetRelativeLocation(Layout.Location);
			Comp->SetRelativeScale3D(Layout.Scale);
			Comp->SetRelativeRotation(Layout.Rotation);
			const FString PartName = Layout.PartName.ToString();
			FLinearColor Color = SlatColor();
			if (PartName.StartsWith(TEXT("Post")))
			{
				Color = PostColor();
			}
			else if (PartName.EndsWith(TEXT("Mid")))
			{
				Color = SlatAltColor(); // 中行板条深一档，拼板感
			}
			else if (Layout.PartName == FName(TEXT("LidBack")))
			{
				Color = LidColor();
			}
			else if (Layout.PartName == FName(TEXT("HatchPanel")))
			{
				Color = HatchColor();
			}
			else if (Layout.PartName == FName(TEXT("HatchHandle")))
			{
				Color = HandleColor();
			}
			else if (Layout.PartName == FName(TEXT("SoilMound")))
			{
				Color = SoilCompostingColor(); // 状态色由 RefreshVisual 接管
			}
			UMaterialInstanceDynamic* Tint = AssemblyTints[PartIndex].Get();
			ApplyPlaceholderTint(Tint, Comp, Color);
			AssemblyTints[PartIndex] = Tint;
		}
		++PartIndex;
	}
}

void ALDCompostBin::RefreshVisual()
{
	if (!SoilMoundMesh)
	{
		return;
	}
	// 土堆占用：料仓点数 + 成肥折算点数，占总容量的比例
	// 决定土堆高度（空箱隐藏）；状态色：有成肥待取深褐 >
	// 堆肥中橄榄褐，只在档位翻转时写材质（手机口径）
	const int32 PerFertilizer = FMath::Max(PointsPerFertilizer, 1);
	const int32 OccupiedPoints = CompostPoints + ReadyFertilizer * PerFertilizer;
	const int32 CapacityPoints = FMath::Max(MaxCompostPoints, 1)
		+ FMath::Max(ReadyCapacity, 1) * PerFertilizer;
	const int32 NewState = OccupiedPoints <= 0 ? 0
		: (ReadyFertilizer > 0 ? 2 : 1);
	SoilMoundMesh->SetVisibility(NewState > 0);
	if (NewState > 0)
	{
		// 土堆底锚定箱底上方 12cm，高度 8..58cm 随料量升
		// 降（满仓不溢出箱口 85cm，待真机截图微调）
		const float Fill01 = FMath::Clamp(
			static_cast<float>(OccupiedPoints)
				/ FMath::Max(CapacityPoints, 1),
			0.f, 1.f);
		const float HeightCm = 8.f + 50.f * Fill01;
		SoilMoundMesh->SetRelativeScale3D(FVector(1.04f, 0.74f, HeightCm / 100.f));
		SoilMoundMesh->SetRelativeLocation(FVector(0.f, 0.f, 12.f + HeightCm * 0.5f));
	}
	if (NewState != SoilVisualState)
	{
		SoilVisualState = NewState;
		if (NewState > 0 && AssemblyTints.IsValidIndex(SoilTintIndex))
		{
			UMaterialInstanceDynamic* Tint = AssemblyTints[SoilTintIndex].Get();
			ApplyPlaceholderTint(Tint, SoilMoundMesh,
				NewState == 2 ? SoilReadyColor() : SoilCompostingColor());
			AssemblyTints[SoilTintIndex] = Tint;
		}
	}
}

void ALDCompostBin::ApplyPlaceholderTint(UMaterialInstanceDynamic*& Mid,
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
		// （与发酵桶占位色同口径）
		Mid->SetVectorParameterValue(TEXT("Color"), Color);
		Mid->SetVectorParameterValue(TEXT("BaseColor"), Color);
		Mid->SetVectorParameterValue(TEXT("Tint"), Color);
	}
}

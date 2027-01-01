#include "World/LDOilPress.h"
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

DEFINE_LOG_CATEGORY_STATIC(LogLDOilPress, Log, All);

namespace
{
// 占位拼装色（灰黄/锈褐低饱和末世色，绝不白膜；FColor 为
// sRGB，构造 FLinearColor 时转线性，与玻璃工坊占位色同
// 口径）。正式基座网格不染色，拼装件是常驻件恒染色。
FLinearColor BasePlaceholderColor() { return FLinearColor(FColor(104, 96, 84)); }  // 石基座灰褐
FLinearColor PostColor() { return FLinearColor(FColor(102, 84, 62)); }             // 木架立柱旧木
FLinearColor RoofColor() { return FLinearColor(FColor(88, 76, 60)); }              // 顶棚深木（防雨示意）
FLinearColor BeamColor() { return FLinearColor(FColor(96, 78, 58)); }              // 压梁木
FLinearColor ScrewColor() { return FLinearColor(FColor(70, 68, 66)); }             // 螺杆暗钢灰
FLinearColor PressPlateColor() { return FLinearColor(FColor(92, 74, 60)); }        // 压盘锈褐废铁
FLinearColor TroughColor() { return FLinearColor(FColor(110, 96, 78)); }           // 榨槽石木
FLinearColor OilGlowColor() { return FLinearColor(FColor(122, 88, 34)); }          // 槽内油光深琥珀（低饱和）
FLinearColor OilPileColor() { return FLinearColor(FColor(110, 84, 40)); }          // 成品油堆深琥珀

// 布局表件名 -> 占位色（本体染色用；ghost 统一套绿/红
// 材质不读此表）。未知件名回退基座色不崩。
FLinearColor ColorForPart(const FName& PartName)
{
	if (PartName == FName(TEXT("PostL"))
		|| PartName == FName(TEXT("PostR")))
	{
		return PostColor();
	}
	if (PartName == FName(TEXT("RoofSlab")))
	{
		return RoofColor();
	}
	if (PartName == FName(TEXT("PressBeam")))
	{
		return BeamColor();
	}
	if (PartName == FName(TEXT("ScrewRod")))
	{
		return ScrewColor();
	}
	if (PartName == FName(TEXT("PressPlate")))
	{
		return PressPlateColor();
	}
	if (PartName == FName(TEXT("Trough")))
	{
		return TroughColor();
	}
	return BasePlaceholderColor();
}
} // namespace

TArray<FLDItemAmount> ALDOilPress::BuildCosts()
{
	// 木板做木架压梁/槽体、废铁做螺杆压盘、石头做压重
	// 磨盘。Id 实查物品表：Plank 木板、Scrap 废铁、Stone
	// 石头均存在。
	return { FLDItemAmount(TEXT("Plank"), 8),
		FLDItemAmount(TEXT("Scrap"), 3),
		FLDItemAmount(TEXT("Stone"), 2) };
}

const TArray<FLDPreviewPartLayout>& ALDOilPress::GetPlaceholderPartLayouts()
{
	// 静态表只建一次：本体构造与建造 ghost 共用。正面朝
	// +X（榨槽在 +X 面敞口）：石基座、木架双立柱+顶棚、
	// 压梁、螺杆、压盘、榨槽。Cube 100cm 边长缩放口径。
	// BaseSlab 为基座，本体走继承的 Mesh 组件（见构造），
	// ghost 按整表拼池内件形状一致。槽内油光面/成品油堆
	// 不在表内（空槽无油，预览与实放一致）。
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
		// 石基座约 170x140x12cm，座心高 6cm
		Add(TEXT("BaseSlab"), FVector(0.f, 0.f, 6.f),
			FVector(1.7f, 1.4f, 0.12f));
		// 木架双立柱约 12x12x160cm，槽体两侧（Y 向）立柱
		Add(TEXT("PostL"), FVector(-10.f, -55.f, 92.f),
			FVector(0.12f, 0.12f, 1.6f));
		Add(TEXT("PostR"), FVector(-10.f, 55.f, 92.f),
			FVector(0.12f, 0.12f, 1.6f));
		// 顶棚约 150x150x8cm，柱顶微倾（Pitch 绕 Y 轴排水
		// 示意，普通雨不减速的视觉依据）
		Add(TEXT("RoofSlab"), FVector(-10.f, 0.f, 176.f),
			FVector(1.5f, 1.5f, 0.08f), FRotator(6.f, 0.f, 0.f));
		// 压梁约 16x122x16cm，立柱上部横跨（螺杆吊点）
		Add(TEXT("PressBeam"), FVector(-10.f, 0.f, 148.f),
			FVector(0.16f, 1.22f, 0.16f));
		// 螺杆约 8x8x70cm，压梁中心垂下连压盘
		Add(TEXT("ScrewRod"), FVector(-10.f, 0.f, 108.f),
			FVector(0.08f, 0.08f, 0.7f));
		// 压盘约 60x60x10cm，螺杆下端压入榨槽上方
		Add(TEXT("PressPlate"), FVector(-10.f, 0.f, 70.f),
			FVector(0.6f, 0.6f, 0.1f));
		// 榨槽约 90x80x55cm，基座上槽体（槽心高 40cm，
		// 正面 +X 敞口接油）
		Add(TEXT("Trough"), FVector(-10.f, 0.f, 40.f),
			FVector(0.9f, 0.8f, 0.55f));
		return Table;
	}();
	return Layouts;
}

ALDOilPress::ALDOilPress()
{
	PrimaryActorTick.bCanEverTick = false; // 手机架构：低频定时器，不开 Tick

	// 旧单资源放置路径（ALDBuildPiece::TryPlace）的造价兜底；
	// 正式造价建议 BuildCosts()（木板+废铁+石头），集成方登记建造表
	CostResource = TEXT("Plank");
	CostAmount = 8;
	MaxHealth = SuggestedMaxHealth;
	Health = MaxHealth;

	// 基座走继承的 Mesh 组件（建造 ghost 预览/占位盒口径与之
	// 对齐）；本类无碰撞，交互与防穿靠 HitBox（同玻璃工坊
	// 口径：正式网格简单碰撞不可靠，不靠它挡射线）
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
	// 槽内油光面：榨槽顶面深琥珀扁块（约 70x60x4cm），
	// 压榨中才显（出油示意）
	OilGlowMesh = MakeStateMesh(TEXT("OilGlowMesh"));
	OilGlowMesh->SetRelativeLocation(FVector(-10.f, 0.f, 64.f));
	OilGlowMesh->SetRelativeScale3D(FVector(0.7f, 0.6f, 0.04f));
	OilGlowMesh->SetVisibility(false);
	// 成品油堆：坊侧深琥珀扁堆，有待取油才显；不在 ghost
	// 布局表内（空槽无油，与实放一致）
	OilPileMesh = MakeStateMesh(TEXT("OilPileMesh"));
	OilPileMesh->SetRelativeLocation(FVector(45.f, -48.f, 14.f));
	OilPileMesh->SetRelativeScale3D(FVector(0.34f, 0.32f, 0.2f));
	OilPileMesh->SetVisibility(false);

	HitBox = CreateDefaultSubobject<UBoxComponent>(TEXT("HitBox"));
	HitBox->SetupAttachment(RootComponent);
	// 榨油坊约宽 170cm、深 150cm、高 180cm（含顶棚）：盒体
	// 罩住整座榨油坊供射线命中与防穿坊，不挡感染者/战斗
	// 射线（榨油坊不是掩体，与玻璃工坊同口径，只多挡 Pawn
	// 防玩家站进坊体）
	HitBox->InitBoxExtent(FVector(85.f, 75.f, 90.f));
	HitBox->SetRelativeLocation(FVector(0.f, 0.f, 90.f));
	HitBox->SetCollisionEnabled(ECollisionEnabled::QueryOnly);
	HitBox->SetCollisionObjectType(ECC_WorldStatic);
	HitBox->SetCollisionResponseToAllChannels(ECR_Ignore);
	HitBox->SetCollisionResponseToChannel(ECC_Visibility, ECR_Block);
	HitBox->SetCollisionResponseToChannel(ECC_Pawn, ECR_Block);
}

void ALDOilPress::BeginPlay()
{
	Super::BeginPlay();
	if (OilPressId.IsNone())
	{
		// 自建件/手工摆放没填 Id：按落点坐标派生（10cm 粒度，
		// 建造吸附 300cm 网格下同点叠放才会撞，见存档注释）
		const FVector Loc = GetActorLocation();
		OilPressId = FName(*FString::Printf(TEXT("OilPress_Built_%d_%d"),
			FMath::RoundToInt(Loc.X / 10.f), FMath::RoundToInt(Loc.Y / 10.f)));
	}
	// 新榨油坊空槽起步（读档后以存档为准 ApplySave 覆盖；
	// 存档接入前读档清零为已知缺口，见 Docs/OilPress.md）
	BatchState = ELDOilPressBatchState::Idle;
	BatchRemainingSeconds = 0.f;
	ReadyOilCount = 0;
	bAcidRainPaused = false;
	bPausedCached = false;
	EnsurePlaceholderVisuals();
	RefreshPausedCache(/*bBroadcast=*/false);
	RefreshVisual();
	RefreshTimer(); // 空槽不启表，投料后 StartBatch 再启
}

void ALDOilPress::EndPlay(const EEndPlayReason::Type EndPlayReason)
{
	GetWorldTimerManager().ClearTimer(PressingTimer);
	Super::EndPlay(EndPlayReason);
}

bool ALDOilPress::Interact(AActor* Interactor)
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
		return false; // 与玻璃工坊 Interact 同口径：距离校验在被交互方
	}
	RefreshPausedCache(/*bBroadcast=*/true); // 提示/分发前酸雨状态对齐当刻
	RefreshVisual(); // 玩家已在跟前，油光面/成品油堆立即对齐当前状态
	if (OnOilPressInteractRequested.IsBound())
	{
		// 集成方按修理/取油/投料优先级分发（见委托注释）；
		// 无可做动作时由集成方 Toast 说明（压榨中/种子不足等），
		// 本类不碰背包也无法判断玩家带了什么
		OnOilPressInteractRequested.Broadcast(this, Who);
		return true;
	}
	// 无监听不做免费兜底：投料/取油都要动背包（主角 Interact
	// 分支绑委托后正常玩法走不到这里）
	return false;
}

FText ALDOilPress::GetStatusText() const
{
	// 优先级与集成方分发一致：破损修理 > 取油 > 压榨中 > 投料
	if (IsBroken())
	{
		return FText::Format(
			FText::FromString(TEXT("榨油坊破损，修理后才能投料（待取食用油 x{0}）")),
			FText::AsNumber(ReadyOilCount));
	}
	if (ReadyOilCount > 0)
	{
		return FText::Format(
			FText::FromString(TEXT("取食用油 x{0}{1}")),
			FText::AsNumber(ReadyOilCount),
			FText::FromString(IsPressing()
				? TEXT("（下一批压榨中）") : TEXT("")));
	}
	if (IsPressing())
	{
		if (bAcidRainPaused)
		{
			return FText::Format(
				FText::FromString(TEXT("酸雨暂停压榨（还剩约 {0} 秒，酸雨停继续）")),
				FText::AsNumber(FMath::CeilToInt(GetBatchRemainingSeconds())));
		}
		return FText::Format(
			FText::FromString(TEXT("压榨中（还剩约 {0} 秒，出食用油 x{1}）")),
			FText::AsNumber(FMath::CeilToInt(GetBatchRemainingSeconds())),
			FText::AsNumber(FMath::Max(OilPerBatch, 1)));
	}
	return FText::Format(
		FText::FromString(TEXT("投作物种子 x{0} 冷榨食用油（约 {1} 秒出食用油 x{2}）")),
		FText::AsNumber(FMath::Max(SeedsPerBatch, 1)),
		FText::AsNumber(FMath::RoundToInt(FMath::Max(PressingSeconds, 1.f))),
		FText::AsNumber(FMath::Max(OilPerBatch, 1)));
}

bool ALDOilPress::CanStartBatch(FString& OutReason) const
{
	if (IsBroken())
	{
		OutReason = TEXT("榨油坊破损，修理后才能投料");
		return false;
	}
	if (IsPressing())
	{
		OutReason = FString::Printf(
			TEXT("榨油坊压榨中，还剩约 %d 秒"), FMath::CeilToInt(GetBatchRemainingSeconds()));
		return false;
	}
	if (GetFreeReadyCapacity() < FMath::Max(OilPerBatch, 1))
	{
		OutReason = TEXT("坊边食用油堆满了，先取走食用油再投料");
		return false;
	}
	OutReason.Reset();
	return true;
}

bool ALDOilPress::StartBatch(AActor* Interactor)
{
	FString Reason;
	if (!CanStartBatch(Reason))
	{
		return false; // 破损/压榨中/成品仓满：不改状态，集成方退回已扣种子
	}
	BatchState = ELDOilPressBatchState::Pressing;
	BatchRemainingSeconds = FMath::Max(PressingSeconds, 1.f);
	RefreshPausedCache(/*bBroadcast=*/true);
	RefreshTimer();
	RefreshVisual();
	// 投料动了背包与批状态，标脏合并自动存（压榨推进不标脏，
	// 口径见存档结构注释）
	ULDSaveSubsystem::MarkDirty(this);
	OnBatchStarted.Broadcast(this, Interactor,
		FMath::Max(SeedsPerBatch, 1));
	OnOilPressStateChanged.Broadcast(this);
	return true;
}

int32 ALDOilPress::TakeOil(int32 Count, AActor* Interactor)
{
	const int32 Taken = FMath::Min(FMath::Max(ReadyOilCount, 0),
		FMath::Max(Count, 0));
	if (Taken <= 0)
	{
		return 0; // 成品仓空/满包（容量 0）：不扣成品，剩余留坊
	}
	ReadyOilCount -= Taken;
	RefreshVisual();
	ULDSaveSubsystem::MarkDirty(this);
	OnOilTaken.Broadcast(this, Interactor, Taken);
	OnOilPressStateChanged.Broadcast(this);
	return Taken;
}

int32 ALDOilPress::AddReadyOil(int32 Units)
{
	if (Units <= 0)
	{
		return 0;
	}
	const int32 Before = ReadyOilCount;
	ReadyOilCount = FMath::Clamp(ReadyOilCount + Units, 0,
		FMath::Max(ReadyCapacity, 1));
	RefreshVisual();
	if (ReadyOilCount != Before)
	{
		OnOilPressStateChanged.Broadcast(this);
	}
	return ReadyOilCount - Before;
}

void ALDOilPress::SimulateSeconds(float Seconds, bool bIgnorePauses)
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
		StepPressing(Dt, SpeedFactor);
		Remaining -= Dt;
		if (!IsPressing() || SpeedFactor <= 0.f)
		{
			break; // 空槽/暂停中，后续步进无事可做
		}
	}
	RefreshTimer();
	RefreshVisual();
}

bool ALDOilPress::RefreshPauseState()
{
	const bool bPaused = RefreshPausedCache(/*bBroadcast=*/true);
	RefreshTimer(); // 修理后压榨中保证跑表恢复推进
	RefreshVisual();
	return bPaused;
}

float ALDOilPress::GetBatchProgress01() const
{
	if (!IsPressing())
	{
		return 0.f;
	}
	return FMath::Clamp(1.f - BatchRemainingSeconds
		/ FMath::Max(PressingSeconds, 1.f), 0.f, 1.f);
}

bool ALDOilPress::IsBroken() const
{
	// 破损线同玻璃工坊口径：耐久 <= 上限 30% 停工。
	// MaxHealth 异常（<=0）时按未破损处理不锁死设施
	return MaxHealth > 0.f
		&& Health <= MaxHealth * FMath::Clamp(BrokenHealthFraction, 0.f, 1.f);
}

float ALDOilPress::GetSpeedFactor() const
{
	// 冷榨普通雨不减速（顶棚防雨、无炉温可压，见头文件
	// 类注释）；只有酸雨/破损暂停
	if (bAcidRainPaused || IsBroken())
	{
		return 0.f;
	}
	return 1.f;
}

float ALDOilPress::GetScentAttractionBonusAt(const FVector& Location) const
{
	const float Bonus = GetScentAttractionBonus();
	if (Bonus <= 0.f)
	{
		return 0.f;
	}
	const float Dist = FVector::Dist2D(Location, GetActorLocation());
	const float Full = FMath::Max(ScentFullRadius, 0.f);
	// 外半径填反（<= 满额半径）时钳到满额+1 防除零/负衰减
	const float Outer = FMath::Max(ScentOuterRadius, Full + 1.f);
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

FString ALDOilPress::GetDemolishBlockReason() const
{
	if (IsPressing())
	{
		return TEXT("榨油坊压榨中，不能拆除（等这一批压完）");
	}
	if (ReadyOilCount > 0)
	{
		return FString::Printf(
			TEXT("坊边还有食用油 x%d，先取走再拆除"), ReadyOilCount);
	}
	return FString();
}

FLDOilPressSaveData ALDOilPress::ExportSave() const
{
	FLDOilPressSaveData Data;
	Data.OilPressId = OilPressId;
	Data.Location = GetActorLocation();
	Data.Rotation = GetActorRotation();
	Data.Health = Health;
	Data.BatchState = BatchState;
	Data.BatchRemainingSeconds = GetBatchRemainingSeconds();
	Data.ReadyOilCount = ReadyOilCount;
	return Data;
}

void ALDOilPress::ApplySave(const FLDOilPressSaveData& Data)
{
	// OilPressId 以本坊配置/派生为准不被存档覆盖；
	// Location/Rotation 不传送（落点以建造重生/关卡为准，
	// 同玻璃工坊口径）；Health >=0 才钳制恢复（-1 未记录不覆盖）
	if (Data.Health >= 0.f)
	{
		Health = FMath::Clamp(Data.Health, 0.f, FMath::Max(MaxHealth, 1.f));
	}
	BatchState = Data.BatchState;
	BatchRemainingSeconds = IsPressing()
		? FMath::Clamp(Data.BatchRemainingSeconds, 0.f,
			FMath::Max(PressingSeconds, 1.f))
		: 0.f;
	ReadyOilCount = FMath::Clamp(Data.ReadyOilCount, 0,
		FMath::Max(ReadyCapacity, 1));
	// 存档压榨剩余 0（坏档/恰在完成刻存档）：按一批完成结算
	// 入仓防卡死在「压榨中还剩 0 秒」；投料时已保证成品仓
	// 装得下，钳制兜底不溢出
	if (IsPressing() && BatchRemainingSeconds <= 0.f)
	{
		BatchState = ELDOilPressBatchState::Idle;
		ReadyOilCount = FMath::Clamp(
			ReadyOilCount + FMath::Max(OilPerBatch, 1), 0,
			FMath::Max(ReadyCapacity, 1));
	}
	// 直接落状态不广播事件：读档恢复不该被任务/UI 误报成
	// 新事件（同玻璃工坊 ApplySave 口径），也不标脏
	RefreshPausedCache(/*bBroadcast=*/false);
	RefreshTimer();
	RefreshVisual();
}

bool ALDOilPress::RefreshAcidRainCache()
{
	// 酸雨未必伴随普通雨，查主角酸雨组件；找不到主角/组件
	// 按无酸雨处理。本类不查普通雨（冷榨不减速），故不持有
	// 天气系统引用（见头文件类注释）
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

bool ALDOilPress::RefreshPausedCache(bool bBroadcast)
{
	const bool bPaused = RefreshAcidRainCache();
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

void ALDOilPress::PressingCheck()
{
	RefreshPausedCache(/*bBroadcast=*/true);
	StepPressing(FMath::Max(CheckIntervalSeconds, 1.f), GetSpeedFactor());
	RefreshTimer(); // 一批完成即停表，回到零轮询
	// 视觉距离裁剪：远处只推进数值不刷油光面（压榨照常，
	// 见头文件类注释）；玩家靠近后下一拍补刷，交互时另有
	// 强刷。一批完成拍无条件刷一次防远距留状态件（同玻璃
	// 工坊口径）
	if (!IsPressing())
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

void ALDOilPress::StepPressing(float DeltaSeconds, float SpeedFactor)
{
	if (DeltaSeconds <= 0.f || !IsPressing() || SpeedFactor <= 0.f)
	{
		return; // 空槽/酸雨破损暂停：进度保留、不吞料，恢复自动继续
	}
	BatchRemainingSeconds = FMath::Max(
		BatchRemainingSeconds - DeltaSeconds * SpeedFactor, 0.f);
	if (BatchRemainingSeconds > 0.f)
	{
		return;
	}
	// 一批完成：入成品仓（投料时已保证装得下，钳制兜底防
	// 蓝图改小 ReadyCapacity 后溢出）。只广播不标脏：一批
	// 完成标脏会让自动存周期写盘，坊内状态靠下一次存档捕获
	// 当刻值（见存档注释）
	BatchState = ELDOilPressBatchState::Idle;
	const int32 Before = ReadyOilCount;
	ReadyOilCount = FMath::Clamp(
		ReadyOilCount + FMath::Max(OilPerBatch, 1), 0,
		FMath::Max(ReadyCapacity, 1));
	OnBatchFinished.Broadcast(this, ReadyOilCount - Before,
		ReadyOilCount);
	OnOilPressStateChanged.Broadcast(this);
}

void ALDOilPress::RefreshTimer()
{
	UWorld* World = GetWorld();
	if (!World)
	{
		return;
	}
	FTimerManager& Timers = World->GetTimerManager();
	if (!IsPressing())
	{
		Timers.ClearTimer(PressingTimer);
	}
	else if (!Timers.IsTimerActive(PressingTimer))
	{
		const float Interval = FMath::Max(CheckIntervalSeconds, 1.f);
		// 首拍随机错峰：多座榨油坊不与玻璃工坊/土窑同帧齐跳
		Timers.SetTimer(PressingTimer, this,
			&ALDOilPress::PressingCheck, Interval, /*bLoop=*/true,
			/*FirstDelay=*/FMath::FRandRange(0.1f, Interval));
	}
}

void ALDOilPress::EnsurePlaceholderVisuals()
{
	// 引擎内置 Cube（100cm 边长，与玻璃工坊占位同口径）：
	// 正式网格未导入/未指定时仍有实体+末世染色，不隐形不
	// 白膜。加载失败静默（榨油坊数值照常运转）。
	UStaticMesh* Cube = LoadObject<UStaticMesh>(
		nullptr, TEXT("/Engine/BasicShapes/Cube.Cube"));
	if (!Cube)
	{
		return;
	}
	// 基座：蓝图已指定正式网格不动；否则占位 Cube+石灰褐
	// 染色（BeginPlay 先于建造组件占位盒检查，HasMesh 为真
	// 不会被通用占位盒覆盖，同玻璃工坊口径）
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
	if (OilGlowMesh && !OilGlowMesh->GetStaticMesh())
	{
		OilGlowMesh->SetStaticMesh(Cube);
		ApplyPlaceholderTint(OilGlowTintMaterial, OilGlowMesh,
			OilGlowColor());
	}
	if (OilPileMesh && !OilPileMesh->GetStaticMesh())
	{
		OilPileMesh->SetStaticMesh(Cube);
		ApplyPlaceholderTint(PileTintMaterial,
			OilPileMesh, OilPileColor());
	}
}

void ALDOilPress::RefreshVisual()
{
	// 玩家距离裁剪：远于 VisualCullDistance 关状态件
	// （压榨照常）；找不到玩家按远距处理
	bool bPlayerNear = false;
	if (APawn* Pawn = UGameplayStatics::GetPlayerPawn(this, 0))
	{
		bPlayerNear = FVector::Dist2D(Pawn->GetActorLocation(),
			GetActorLocation()) <= VisualCullDistance;
	}
	if (OilGlowMesh)
	{
		OilGlowMesh->SetVisibility(IsPressing() && bPlayerNear);
	}
	if (OilPileMesh)
	{
		OilPileMesh->SetVisibility(ReadyOilCount > 0 && bPlayerNear);
	}
}

void ALDOilPress::ApplyPlaceholderTint(UMaterialInstanceDynamic*& Mid,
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
		// （与玻璃工坊占位色同口径）
		Mid->SetVectorParameterValue(TEXT("Color"), Color);
		Mid->SetVectorParameterValue(TEXT("BaseColor"), Color);
		Mid->SetVectorParameterValue(TEXT("Tint"), Color);
	}
}

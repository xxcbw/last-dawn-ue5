#include "World/LDTanningRack.h"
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
#include "World/LDWeatherSystem.h"

DEFINE_LOG_CATEGORY_STATIC(LogLDTanningRack, Log, All);

namespace
{
// 占位拼装色（灰黄低饱和末世色，绝不白膜；FColor 为 sRGB，
// 构造 FLinearColor 时转线性，与晾晒架/蜂箱占位色同口径）。
// 正式底座网格不染色，拼装件是常驻件恒染色。
FLinearColor BasePlaceholderColor() { return FLinearColor(FColor(100, 80, 56)); }  // 木褐台板
FLinearColor PostColor() { return FLinearColor(FColor(112, 88, 60)); }             // 木立柱
FLinearColor CrossbarColor() { return FLinearColor(FColor(126, 102, 68)); }        // 横杆
FLinearColor FootColor() { return FLinearColor(FColor(96, 76, 54)); }              // 支脚深木
FLinearColor TroughColor() { return FLinearColor(FColor(88, 70, 52)); }            // 鞣制槽槽体
FLinearColor TroughLiquidColor() { return FLinearColor(FColor(74, 58, 40)); }      // 鞣液深褐
FLinearColor RawHideColor() { return FLinearColor(FColor(148, 106, 70)); }         // 鞣制中生皮棕褐
FLinearColor FinishedLeatherColor() { return FLinearColor(FColor(176, 138, 92)); } // 鞣成浅 tan
FLinearColor WetHideColor() { return FLinearColor(FColor(104, 88, 70)); }          // 雨天湿皮灰褐
FLinearColor BrokenHideColor() { return FLinearColor(FColor(118, 104, 88)); }      // 破损停工灰褐
FLinearColor LeatherPileColor() { return FLinearColor(FColor(168, 128, 84)); }     // 成品皮革堆

// 布局表件名 -> 占位色（本体染色用；ghost 统一套绿/红
// 材质不读此表）。未知件名回退台板色不崩。
FLinearColor ColorForPart(const FName& PartName)
{
	if (PartName == FName(TEXT("FootLeft")) || PartName == FName(TEXT("FootRight")))
	{
		return FootColor();
	}
	if (PartName == FName(TEXT("PostLeft")) || PartName == FName(TEXT("PostRight")))
	{
		return PostColor();
	}
	if (PartName == FName(TEXT("Crossbar")) || PartName == FName(TEXT("LowerBar")))
	{
		return CrossbarColor();
	}
	if (PartName == FName(TEXT("Trough")))
	{
		return TroughColor();
	}
	if (PartName == FName(TEXT("TroughLiquid")))
	{
		return TroughLiquidColor();
	}
	return BasePlaceholderColor();
}
} // namespace

TArray<FLDItemAmount> ALDTanningRack::BuildCosts()
{
	// 木板做重木架+鞣制槽、纤维做绑皮绳；无废铁（木作加工
	// 设施定位，造价高于晾晒架 4/4、蜂箱 6/4）。Id 实查
	// 物品表：Plank 木板、Fiber 纤维均存在。
	return { FLDItemAmount(TEXT("Plank"), 8),
		FLDItemAmount(TEXT("Fiber"), 6) };
}

const TArray<FLDPreviewPartLayout>& ALDTanningRack::GetPlaceholderPartLayouts()
{
	// 静态表只建一次：本体构造与建造 ghost 共用。正面朝
	// +X（鞣制槽在 +X 面）：木台板底座、两端支脚、双立柱、
	// 顶部横杆（挂皮）、底部横撑、正面鞣制槽+鞣液面。
	// Cube 100cm 边长缩放口径。BaseBoard 为底座，本体走
	// 继承的 Mesh 组件（见构造），ghost 按整表拼池内件
	// 形状一致。皮张/成品堆不在表内（空架预览无皮，
	// 与实放一致）。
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
		// 底座台板约 70x200x10cm，板心高 5cm
		Add(TEXT("BaseBoard"), FVector(0.f, 0.f, 5.f),
			FVector(0.7f, 2.0f, 0.1f));
		// 两端支脚约 90x12x12cm（沿 X 伸出防倾倒），脚心高 6cm
		Add(TEXT("FootLeft"), FVector(0.f, -92.f, 6.f),
			FVector(0.9f, 0.12f, 0.12f));
		Add(TEXT("FootRight"), FVector(0.f, 92.f, 6.f),
			FVector(0.9f, 0.12f, 0.12f));
		// 立柱约 12x12x170cm，位于横杆两端（Y=+-92）
		Add(TEXT("PostLeft"), FVector(0.f, -92.f, 85.f),
			FVector(0.12f, 0.12f, 1.7f));
		Add(TEXT("PostRight"), FVector(0.f, 92.f, 85.f),
			FVector(0.12f, 0.12f, 1.7f));
		// 横杆约 10x200x10cm，杆心高 166cm（皮张垂在其下）
		Add(TEXT("Crossbar"), FVector(0.f, 0.f, 166.f),
			FVector(0.1f, 2.0f, 0.1f));
		// 底部横撑约 8x184x8cm，撑心高 32cm
		Add(TEXT("LowerBar"), FVector(0.f, 0.f, 32.f),
			FVector(0.08f, 1.84f, 0.08f));
		// 鞣制槽约 36x150x30cm，架底正面（X+ 向玩家侧）
		Add(TEXT("Trough"), FVector(28.f, 0.f, 25.f),
			FVector(0.36f, 1.5f, 0.3f));
		// 鞣液面约 32x142x4cm，槽口内深褐液面
		Add(TEXT("TroughLiquid"), FVector(28.f, 0.f, 39.f),
			FVector(0.32f, 1.42f, 0.04f));
		return Table;
	}();
	return Layouts;
}

ALDTanningRack::ALDTanningRack()
{
	PrimaryActorTick.bCanEverTick = false; // 手机架构：低频定时器，不开 Tick

	// 旧单资源放置路径（ALDBuildPiece::TryPlace）的造价兜底；
	// 正式造价建议 BuildCosts()（木板+纤维），集成方登记建造表
	CostResource = TEXT("Plank");
	CostAmount = 8;
	MaxHealth = SuggestedMaxHealth;
	Health = MaxHealth;

	Slots.SetNum(FMath::Max(MaxSlots, 1));

	// 底座走继承的 Mesh 组件（建造 ghost 预览/占位盒口径与之
	// 对齐）；本类无碰撞，交互与防穿靠 HitBox（同晾晒架口径：
	// 正式网格简单碰撞不可靠，不靠它挡射线）
	if (Mesh)
	{
		Mesh->SetCollisionEnabled(ECollisionEnabled::NoCollision);
		Mesh->SetCastShadow(false); // 默认均衡档阴影预算留给建筑/角色
	}

	// 拼装件走共享布局表（与建造 ghost 实形同表，见
	// GetPlaceholderPartLayouts）：BaseBoard 落到继承的
	// Mesh（位置/缩放按布局表），其余进 AssemblyParts。
	// 蓝图指定正式底座网格时 BeginPlay 不覆盖 Mesh。
	for (const FLDPreviewPartLayout& Layout : GetPlaceholderPartLayouts())
	{
		if (Layout.PartName == FName(TEXT("BaseBoard")))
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

	auto MakeHideMesh = [this](const TCHAR* Name) -> UStaticMeshComponent*
	{
		UStaticMeshComponent* Comp =
			CreateDefaultSubobject<UStaticMeshComponent>(Name);
		Comp->SetupAttachment(RootComponent);
		Comp->SetCollisionEnabled(ECollisionEnabled::NoCollision);
		Comp->SetCastShadow(false);
		Comp->SetMobility(EComponentMobility::Movable); // 皮张显隐需 Movable
		Comp->SetVisibility(false);
		return Comp;
	};
	// 挂皮组件固定建 6 张（与 MaxSlots 默认一致；蓝图改大
	// MaxSlots 时多出架位无皮张视觉，数值照常，见头文件）
	for (int32 Index = 0; Index < 6; ++Index)
	{
		HideMeshes.Add(MakeHideMesh(
			*FString::Printf(TEXT("HideMesh%d"), Index)));
	}
	HideTintMaterials.SetNum(HideMeshes.Num());

	// 成品皮革堆：鞣制槽旁浅 tan 扁堆，有成品才显；不在
	// ghost 布局表内（空架无成品，与实放一致）
	LeatherPileMesh =
		CreateDefaultSubobject<UStaticMeshComponent>(TEXT("LeatherPileMesh"));
	LeatherPileMesh->SetupAttachment(RootComponent);
	LeatherPileMesh->SetRelativeLocation(FVector(28.f, 62.f, 46.f));
	LeatherPileMesh->SetRelativeScale3D(FVector(0.3f, 0.34f, 0.1f));
	LeatherPileMesh->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	LeatherPileMesh->SetCastShadow(false);
	LeatherPileMesh->SetMobility(EComponentMobility::Movable); // 显隐需 Movable
	LeatherPileMesh->SetVisibility(false);

	HitBox = CreateDefaultSubobject<UBoxComponent>(TEXT("HitBox"));
	HitBox->SetupAttachment(RootComponent);
	// 架体约宽 200cm（Y）、高 175cm、深 90cm（含支脚/鞣制
	// 槽）：盒体罩住整架供射线命中与防穿架，不挡感染者/
	// 战斗射线（鞣皮架不是掩体，与晾晒架同口径，只多挡
	// Pawn 防玩家站进架体）
	HitBox->InitBoxExtent(FVector(45.f, 100.f, 88.f));
	HitBox->SetRelativeLocation(FVector(4.f, 0.f, 88.f));
	HitBox->SetCollisionEnabled(ECollisionEnabled::QueryOnly);
	HitBox->SetCollisionObjectType(ECC_WorldStatic);
	HitBox->SetCollisionResponseToAllChannels(ECR_Ignore);
	HitBox->SetCollisionResponseToChannel(ECC_Visibility, ECR_Block);
	HitBox->SetCollisionResponseToChannel(ECC_Pawn, ECR_Block);
}

void ALDTanningRack::BeginPlay()
{
	Super::BeginPlay();
	if (RackId.IsNone())
	{
		// 自建件/手工摆放没填 Id：按落点坐标派生（10cm 粒度，
		// 建造吸附 300cm 网格下同点叠放才会撞，见存档注释）
		const FVector Loc = GetActorLocation();
		RackId = FName(*FString::Printf(TEXT("TanningRack_Built_%d_%d"),
			FMath::RoundToInt(Loc.X / 10.f), FMath::RoundToInt(Loc.Y / 10.f)));
	}
	// 新架空架起步（读档后以存档为准 ApplySave 覆盖；存档
	// 接入说明见存档结构注释，接入前读档清零为已知缺口）。
	// 架位数组按当前 MaxSlots 定长（蓝图改过架位数时对齐）
	Slots.Reset();
	Slots.SetNum(FMath::Max(MaxSlots, 1));
	ReadyLeatherCount = 0;
	bWeatherPaused = false;
	bPausedCached = false;
	EnsurePlaceholderVisuals();
	RefreshPausedCache(/*bBroadcast=*/false);
	RefreshVisual();
	RefreshTimer(); // 空架不启表，投料后 AddHide 再启
}

void ALDTanningRack::EndPlay(const EEndPlayReason::Type EndPlayReason)
{
	GetWorldTimerManager().ClearTimer(TanningTimer);
	Super::EndPlay(EndPlayReason);
}

bool ALDTanningRack::Interact(AActor* Interactor)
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
		return false; // 与晾晒架/蜂箱 Interact 同口径：距离校验在被交互方
	}
	RefreshPausedCache(/*bBroadcast=*/true); // 提示/分发前暂停状态对齐当刻
	RefreshVisual(); // 玩家已在跟前，皮张/成品堆立即对齐当前状态
	if (OnTanningInteractRequested.IsBound())
	{
		// 集成方按修理/取货/投料优先级分发（见委托注释）；
		// 无可做动作时由集成方 Toast 说明（无兽皮/满架等），
		// 本类不碰背包也无法判断玩家带了什么
		OnTanningInteractRequested.Broadcast(this, Who);
		return true;
	}
	// 无监听不做免费兜底：投料/取货都要动背包（主角 Interact
	// 分支绑委托后正常玩法走不到这里）
	return false;
}

FText ALDTanningRack::GetStatusText() const
{
	// 优先级与集成方分发一致：破损修理 > 取货 > 雨天暂停 >
	// 投料 > 鞣制中
	if (IsBroken())
	{
		return FText::Format(
			FText::FromString(TEXT("鞣皮架破损，修理后继续鞣制（架上 {0}/{1} 张，成品皮革 x{2}）")),
			FText::AsNumber(GetOccupiedSlots()),
			FText::AsNumber(FMath::Max(MaxSlots, 1)),
			FText::AsNumber(ReadyLeatherCount));
	}
	if (ReadyLeatherCount > 0)
	{
		return FText::Format(
			FText::FromString(TEXT("取皮革 x{0}（鞣制中 {1}/{2} 张）")),
			FText::AsNumber(ReadyLeatherCount),
			FText::AsNumber(GetOccupiedSlots()),
			FText::AsNumber(FMath::Max(MaxSlots, 1)));
	}
	if (bWeatherPaused && GetOccupiedSlots() > 0)
	{
		return FText::Format(
			FText::FromString(TEXT("下雨暂停鞣制（{0}/{1} 张挂着，雨停继续）")),
			FText::AsNumber(GetOccupiedSlots()),
			FText::AsNumber(FMath::Max(MaxSlots, 1)));
	}
	if (GetFreeSlots() > 0)
	{
		return FText::Format(
			FText::FromString(TEXT("挂兽皮鞣制皮革（空位 {0}/{1}，约 {2} 秒鞣成一张）")),
			FText::AsNumber(GetFreeSlots()),
			FText::AsNumber(FMath::Max(MaxSlots, 1)),
			FText::AsNumber(FMath::RoundToInt(
				FMath::Max(TanSecondsPerHide, 1.f))));
	}
	return FText::Format(
		FText::FromString(TEXT("鞣制中（{0} 张挂满，鞣成后取皮革）")),
		FText::AsNumber(GetOccupiedSlots()));
}

int32 ALDTanningRack::AddHide(int32 Count, AActor* Interactor)
{
	int32 Added = 0;
	for (FLDTanningSlotState& Slot : Slots)
	{
		if (Added >= Count)
		{
			break;
		}
		if (!Slot.bOccupied)
		{
			Slot.bOccupied = true;
			Slot.RemainingSeconds = FMath::Max(TanSecondsPerHide, 1.f);
			++Added;
		}
	}
	if (Added <= 0)
	{
		return 0; // 满架/Count<=0 拒投：不改状态，集成方退回已扣兽皮
	}
	RefreshPausedCache(/*bBroadcast=*/true);
	RefreshTimer();
	RefreshVisual();
	// 投料动了背包与架位，标脏合并自动存（鞣制推进不标脏，
	// 口径见存档结构注释）
	ULDSaveSubsystem::MarkDirty(this);
	OnHideAdded.Broadcast(this, Interactor, Added, GetOccupiedSlots());
	OnTanningStateChanged.Broadcast(this);
	return Added;
}

int32 ALDTanningRack::TakeLeather(int32 Count, AActor* Interactor)
{
	const int32 Taken = FMath::Min(FMath::Max(ReadyLeatherCount, 0),
		FMath::Max(Count, 0));
	if (Taken <= 0)
	{
		return 0; // 成品仓空/满包（容量 0）：不扣成品，剩余留架
	}
	ReadyLeatherCount -= Taken;
	CollectFinishedToReady(); // 腾出仓位后暂留架位的鞣成皮入仓
	RefreshTimer();
	RefreshVisual();
	ULDSaveSubsystem::MarkDirty(this);
	OnLeatherTaken.Broadcast(this, Interactor, Taken);
	OnTanningStateChanged.Broadcast(this);
	return Taken;
}

int32 ALDTanningRack::AddReadyLeather(int32 Units)
{
	if (Units <= 0)
	{
		return 0;
	}
	const int32 Before = ReadyLeatherCount;
	ReadyLeatherCount = FMath::Clamp(ReadyLeatherCount + Units, 0,
		FMath::Max(ReadyCapacity, 1));
	RefreshVisual();
	if (ReadyLeatherCount != Before)
	{
		OnTanningStateChanged.Broadcast(this);
	}
	return ReadyLeatherCount - Before;
}

void ALDTanningRack::SimulateSeconds(float Seconds, bool bIgnorePauses)
{
	const bool bPaused = bIgnorePauses
		? false : RefreshPausedCache(/*bBroadcast=*/true);
	const float Step = FMath::Max(CheckIntervalSeconds, 1.f);
	float Remaining = FMath::Max(Seconds, 0.f);
	int32 Guard = 0;
	while (Remaining > 0.f && Guard++ < 100000)
	{
		const float Dt = FMath::Min(Step, Remaining);
		StepTanning(Dt, bPaused);
		Remaining -= Dt;
		if (GetOccupiedSlots() <= 0 || bPaused)
		{
			break; // 无占用/暂停中，后续步进无事可做
		}
	}
	RefreshTimer();
	RefreshVisual();
}

bool ALDTanningRack::RefreshPauseState()
{
	const bool bPaused = RefreshPausedCache(/*bBroadcast=*/true);
	RefreshTimer(); // 修理后架上有皮时保证跑表恢复推进
	RefreshVisual();
	return bPaused;
}

int32 ALDTanningRack::GetOccupiedSlots() const
{
	int32 Count = 0;
	for (const FLDTanningSlotState& Slot : Slots)
	{
		if (Slot.bOccupied)
		{
			++Count;
		}
	}
	return Count;
}

int32 ALDTanningRack::GetFreeSlots() const
{
	return FMath::Max(FMath::Max(MaxSlots, 1) - GetOccupiedSlots(), 0);
}

float ALDTanningRack::GetSlotRemainingSeconds(int32 SlotIndex) const
{
	if (!Slots.IsValidIndex(SlotIndex) || !Slots[SlotIndex].bOccupied)
	{
		return -1.f;
	}
	return FMath::Max(Slots[SlotIndex].RemainingSeconds, 0.f);
}

float ALDTanningRack::GetSlotProgress01(int32 SlotIndex) const
{
	if (!Slots.IsValidIndex(SlotIndex) || !Slots[SlotIndex].bOccupied)
	{
		return 0.f;
	}
	return FMath::Clamp(1.f - Slots[SlotIndex].RemainingSeconds
		/ FMath::Max(TanSecondsPerHide, 1.f), 0.f, 1.f);
}

bool ALDTanningRack::IsBroken() const
{
	// 破损线同温室/气象站口径：耐久 <= 上限 30% 停工。
	// MaxHealth 异常（<=0）时按未破损处理不锁死设施
	return MaxHealth > 0.f
		&& Health <= MaxHealth * FMath::Clamp(BrokenHealthFraction, 0.f, 1.f);
}

FLDTanningRackSave ALDTanningRack::ExportSave() const
{
	FLDTanningRackSave Data;
	Data.RackId = RackId;
	Data.Location = GetActorLocation();
	Data.Rotation = GetActorRotation();
	Data.Health = Health;
	Data.SlotRemainingSeconds.Reserve(Slots.Num());
	for (const FLDTanningSlotState& Slot : Slots)
	{
		Data.SlotRemainingSeconds.Add(Slot.bOccupied
			? FMath::Max(Slot.RemainingSeconds, 0.f) : -1.f);
	}
	Data.ReadyLeatherCount = ReadyLeatherCount;
	return Data;
}

void ALDTanningRack::ApplySave(const FLDTanningRackSave& Data)
{
	// RackId 以本架配置/派生为准不被存档覆盖；Location/
	// Rotation 不传送（落点以建造重生/关卡为准，同晾晒架
	// 口径）；Health >=0 才钳制恢复（-1 未记录不覆盖）
	if (Data.Health >= 0.f)
	{
		Health = FMath::Clamp(Data.Health, 0.f, FMath::Max(MaxHealth, 1.f));
	}
	Slots.Reset();
	Slots.SetNum(FMath::Max(MaxSlots, 1));
	for (int32 Index = 0; Index < Slots.Num(); ++Index)
	{
		if (!Data.SlotRemainingSeconds.IsValidIndex(Index))
		{
			break; // 存档架位少于当前架位数：余位保持空
		}
		const float Remaining = Data.SlotRemainingSeconds[Index];
		if (Remaining < 0.f)
		{
			continue; // 空位（-1 口径，见存档结构注释）
		}
		Slots[Index].bOccupied = true;
		Slots[Index].RemainingSeconds = FMath::Clamp(Remaining, 0.f,
			FMath::Max(TanSecondsPerHide, 1.f));
	}
	ReadyLeatherCount = FMath::Clamp(Data.ReadyLeatherCount, 0,
		FMath::Max(ReadyCapacity, 1));
	// 直接落状态不广播事件：读档恢复不该被任务/UI 误报成
	// 新事件（同晾晒架 ImportState 口径），也不标脏
	RefreshPausedCache(/*bBroadcast=*/false);
	RefreshTimer();
	RefreshVisual();
}

int32 ALDTanningRack::CollectFinishedToReady()
{
	int32 Collected = 0;
	for (FLDTanningSlotState& Slot : Slots)
	{
		if (!Slot.bOccupied || Slot.RemainingSeconds > 0.f)
		{
			continue; // 空位/未鞣成
		}
		if (ReadyLeatherCount >= FMath::Max(ReadyCapacity, 1))
		{
			continue; // 成品仓满：鞣成皮暂留架位，不溢出不吞料
		}
		++ReadyLeatherCount;
		Slot.bOccupied = false;
		Slot.RemainingSeconds = 0.f;
		++Collected;
	}
	return Collected;
}

bool ALDTanningRack::QueryWeatherPaused()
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

bool ALDTanningRack::RefreshPausedCache(bool bBroadcast)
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

ALDWeatherSystem* ALDTanningRack::ResolveWeather()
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

void ALDTanningRack::TanningCheck()
{
	const bool bPaused = RefreshPausedCache(/*bBroadcast=*/true);
	StepTanning(FMath::Max(CheckIntervalSeconds, 1.f), bPaused);
	RefreshTimer(); // 架位挂空即停表，回到零轮询
	// 视觉距离裁剪：远处只推进数值不刷皮张（鞣制照常，见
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

void ALDTanningRack::StepTanning(float DeltaSeconds, bool bPaused)
{
	if (DeltaSeconds <= 0.f)
	{
		return;
	}
	// 先入仓此前暂留的鞣成皮（成品仓腾出后暂停期也能入仓，
	// 入仓不算鞣制进度，暂停不挡）
	CollectFinishedToReady();
	if (bPaused)
	{
		return; // 雨天/破损暂停：进度保留、不吞料，恢复自动继续
	}
	for (FLDTanningSlotState& Slot : Slots)
	{
		if (!Slot.bOccupied || Slot.RemainingSeconds <= 0.f)
		{
			continue; // 空位/已鞣成暂留（等成品仓腾位）
		}
		Slot.RemainingSeconds = FMath::Max(
			Slot.RemainingSeconds - DeltaSeconds, 0.f);
		if (Slot.RemainingSeconds <= 0.f)
		{
			// 只广播不标脏：一张鞣成标脏会让自动存周期写盘，
			// 架内状态靠下一次存档捕获当刻值（见存档注释）
			OnLeatherFinished.Broadcast(this);
			OnTanningStateChanged.Broadcast(this);
		}
	}
	CollectFinishedToReady();
}

void ALDTanningRack::RefreshTimer()
{
	UWorld* World = GetWorld();
	if (!World)
	{
		return;
	}
	FTimerManager& Timers = World->GetTimerManager();
	if (GetOccupiedSlots() <= 0)
	{
		Timers.ClearTimer(TanningTimer);
	}
	else if (!Timers.IsTimerActive(TanningTimer))
	{
		const float Interval = FMath::Max(CheckIntervalSeconds, 1.f);
		// 首拍随机错峰：多座鞣皮架不与晾晒架/蜂箱同帧齐跳
		Timers.SetTimer(TanningTimer, this,
			&ALDTanningRack::TanningCheck, Interval, /*bLoop=*/true,
			/*FirstDelay=*/FMath::FRandRange(0.1f, Interval));
	}
}

void ALDTanningRack::EnsurePlaceholderVisuals()
{
	// 引擎内置 Cube（100cm 边长，与晾晒架占位同口径）：
	// 正式网格未导入/未指定时仍有实体+末世染色，不隐形
	// 不白膜。加载失败静默（鞣皮架数值照常运转）。
	UStaticMesh* Cube = LoadObject<UStaticMesh>(
		nullptr, TEXT("/Engine/BasicShapes/Cube.Cube"));
	if (!Cube)
	{
		return;
	}
	// 底座：蓝图已指定正式网格不动；否则占位 Cube+木褐
	// 染色（BeginPlay 先于建造组件占位盒检查，HasMesh
	// 为真不会被通用占位盒覆盖，同晾晒架口径）
	if (Mesh && !Mesh->GetStaticMesh())
	{
		Mesh->SetStaticMesh(Cube);
		ApplyPlaceholderTint(BaseTintMaterial, Mesh, BasePlaceholderColor());
	}
	// 拼装件与布局表同序（BaseBoard 已落 Mesh 跳过）：
	// 按件名染色，蓝图已给组件指定网格时不覆盖
	int32 AssemblyIndex = 0;
	for (const FLDPreviewPartLayout& Layout : GetPlaceholderPartLayouts())
	{
		if (Layout.PartName == FName(TEXT("BaseBoard")))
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
	for (int32 Index = 0; Index < HideMeshes.Num(); ++Index)
	{
		UStaticMeshComponent* Hide = HideMeshes[Index];
		if (Hide && !Hide->GetStaticMesh())
		{
			Hide->SetStaticMesh(Cube);
			// 皮张约 3x24x95cm 棕褐扁盒，沿横杆均布
			//（Y=-72.5..72.5），顶贴横杆下沿（中心高
			// 113.5cm）；显隐/颜色在 RefreshVisual 按架位刷
			const float Y = -72.5f + 29.f * static_cast<float>(Index);
			Hide->SetRelativeScale3D(FVector(0.03f, 0.24f, 0.95f));
			Hide->SetRelativeLocation(FVector(0.f, Y, 113.5f));
			Hide->SetVisibility(false);
		}
	}
	if (LeatherPileMesh && !LeatherPileMesh->GetStaticMesh())
	{
		LeatherPileMesh->SetStaticMesh(Cube);
		ApplyPlaceholderTint(PileTintMaterial,
			LeatherPileMesh, LeatherPileColor());
	}
}

void ALDTanningRack::RefreshVisual()
{
	const bool bBroken = IsBroken();
	for (int32 Index = 0; Index < HideMeshes.Num(); ++Index)
	{
		UStaticMeshComponent* Hide = HideMeshes[Index];
		if (!Hide)
		{
			continue;
		}
		const bool bOccupied = Slots.IsValidIndex(Index)
			&& Slots[Index].bOccupied;
		// 占用数与可见皮张数一一对应：空位隐藏对应皮张
		Hide->SetVisibility(bOccupied);
		if (bOccupied && HideTintMaterials.IsValidIndex(Index))
		{
			// 皮张状态色：破损灰褐 > 雨天湿灰 > 鞣成浅 tan >
			// 鞣制中生皮棕褐（只染占位皮张，正式网格同口径恒染色）
			const FLDTanningSlotState& Slot = Slots[Index];
			const FLinearColor Color = bBroken ? BrokenHideColor()
				: (bWeatherPaused ? WetHideColor()
				: (Slot.RemainingSeconds <= 0.f ? FinishedLeatherColor()
					: RawHideColor()));
			ApplyPlaceholderTint(HideTintMaterials[Index], Hide, Color);
		}
	}
	if (LeatherPileMesh)
	{
		LeatherPileMesh->SetVisibility(ReadyLeatherCount > 0);
	}
}

void ALDTanningRack::ApplyPlaceholderTint(UMaterialInstanceDynamic*& Mid,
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
		// （与晾晒架占位色同口径）
		Mid->SetVectorParameterValue(TEXT("Color"), Color);
		Mid->SetVectorParameterValue(TEXT("BaseColor"), Color);
		Mid->SetVectorParameterValue(TEXT("Tint"), Color);
	}
}

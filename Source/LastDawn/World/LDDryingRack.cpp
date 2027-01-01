#include "World/LDDryingRack.h"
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

DEFINE_LOG_CATEGORY_STATIC(LogLDDryingRack, Log, All);

namespace
{
// 占位拼装色（灰黄低饱和末世色，绝不白膜；FColor 为 sRGB，
// 构造 FLinearColor 时转线性，与发酵桶/净水器占位色同口径）。
// 正式底座网格不染色，拼装件是常驻件恒染色。
FLinearColor BasePlaceholderColor() { return FLinearColor(FColor(104, 84, 58)); }   // 木褐台板
FLinearColor PostColor() { return FLinearColor(FColor(116, 92, 62)); }              // 木立柱
FLinearColor CrossbarColor() { return FLinearColor(FColor(128, 104, 70)); }         // 横杆
FLinearColor BasketColor() { return FLinearColor(FColor(140, 114, 74)); }           // 成品筐
FLinearColor RawMeatStripColor() { return FLinearColor(FColor(150, 84, 68)); }      // 生肉条暗红
FLinearColor RawFishStripColor() { return FLinearColor(FColor(110, 128, 132)); }    // 生鱼灰蓝
FLinearColor DriedStripColor() { return FLinearColor(FColor(118, 80, 54)); }        // 晾成深褐
FLinearColor WetStripColor() { return FLinearColor(FColor(96, 94, 86)); }           // 雨天湿灰
} // namespace

TArray<FLDItemAmount> ALDDryingRack::BuildCosts()
{
	// 木板做架体、纤维做挂肉麻绳；无废铁（低成本保鲜定位，
	// 造价低于发酵桶 6/2/2、地窖 10/4/6）。Id 实查物品表：
	// Plank 木板、Fiber 纤维均存在。
	return { FLDItemAmount(TEXT("Plank"), 4),
		FLDItemAmount(TEXT("Fiber"), 4) };
}

ALDDryingRack::ALDDryingRack()
{
	PrimaryActorTick.bCanEverTick = false; // 手机架构：低频定时器，不开 Tick

	// 旧单资源放置路径（ALDBuildPiece::TryPlace）的造价兜底；
	// 正式造价建议 BuildCosts()（木板+纤维），集成方登记建造表
	CostResource = TEXT("Plank");
	CostAmount = 4;
	MaxHealth = SuggestedMaxHealth;
	Health = MaxHealth;

	Slots.SetNum(FMath::Max(MaxSlots, 1));

	// 底座走继承的 Mesh 组件（建造 ghost 预览/占位盒口径与之
	// 对齐）；本类无碰撞，交互与防穿靠 HitBox（同发酵桶口径：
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
		Comp->SetMobility(EComponentMobility::Movable); // 挂条显隐需 Movable
		return Comp;
	};
	PostLeftMesh = MakeAssemblyMesh(TEXT("PostLeftMesh"));
	PostRightMesh = MakeAssemblyMesh(TEXT("PostRightMesh"));
	CrossbarMesh = MakeAssemblyMesh(TEXT("CrossbarMesh"));
	BraceMesh = MakeAssemblyMesh(TEXT("BraceMesh"));
	BasketMesh = MakeAssemblyMesh(TEXT("BasketMesh"));
	// 挂条组件固定建 6 条（与 MaxSlots 默认一致；蓝图改大
	// MaxSlots 时多出架位无挂条视觉，数值照常，见头文件）
	for (int32 Index = 0; Index < 6; ++Index)
	{
		StripMeshes.Add(MakeAssemblyMesh(
			*FString::Printf(TEXT("StripMesh%d"), Index)));
	}

	HitBox = CreateDefaultSubobject<UBoxComponent>(TEXT("HitBox"));
	HitBox->SetupAttachment(RootComponent);
	// 架体约宽 190cm（Y）、高 165cm、深 60cm：盒体罩住整架
	// 供射线命中与防穿架，不挡感染者/战斗射线（晾晒架不是
	// 掩体，与发酵桶同口径，只多挡 Pawn 防玩家站进架体）
	HitBox->InitBoxExtent(FVector(35.f, 95.f, 85.f));
	HitBox->SetRelativeLocation(FVector(0.f, 0.f, 85.f));
	HitBox->SetCollisionEnabled(ECollisionEnabled::QueryOnly);
	HitBox->SetCollisionObjectType(ECC_WorldStatic);
	HitBox->SetCollisionResponseToAllChannels(ECR_Ignore);
	HitBox->SetCollisionResponseToChannel(ECC_Visibility, ECR_Block);
	HitBox->SetCollisionResponseToChannel(ECC_Pawn, ECR_Block);
}

void ALDDryingRack::BeginPlay()
{
	Super::BeginPlay();
	if (RackId.IsNone())
	{
		// 自建件/手工摆放没填 Id：按落点坐标派生（10cm 粒度，
		// 建造吸附 300cm 网格下同点叠放才会撞，见存档结构注释）
		const FVector Loc = GetActorLocation();
		RackId = FName(*FString::Printf(TEXT("DryingRack_Built_%d_%d"),
			FMath::RoundToInt(Loc.X / 10.f), FMath::RoundToInt(Loc.Y / 10.f)));
	}
	// 新架空架起步（读档后以存档为准 ImportState 覆盖；存档
	// 合并说明见存档结构注释，合并前读档清零为已知缺口）。
	// 架位数组按当前 MaxSlots 定长（蓝图改过架位数时对齐）
	Slots.Reset();
	Slots.SetNum(FMath::Max(MaxSlots, 1));
	ReadyDriedMeat = 0;
	ReadyDriedFish = 0;
	bWeatherPaused = false;
	ResolveBaseVisual();
	EnsureAssemblyVisuals();
	RefreshVisual();
	RefreshTimer(); // 空架不启表，投料后 TryLoadItem 再启
}

void ALDDryingRack::EndPlay(const EEndPlayReason::Type EndPlayReason)
{
	GetWorldTimerManager().ClearTimer(DryingTimer);
	Super::EndPlay(EndPlayReason);
}

bool ALDDryingRack::Interact(AActor* Interactor)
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
	RefreshWeatherPaused(); // 提示/分发前雨天状态对齐当刻
	RefreshVisual(); // 玩家已在跟前，挂条/成品筐立即对齐当前状态
	if (OnDryingInteractRequested.IsBound())
	{
		// 集成方按取货/投料优先级分发（见委托注释）；无可做
		// 动作时由集成方 Toast 说明（无原料/满架等），本类
		// 不碰背包也无法判断玩家带了什么
		OnDryingInteractRequested.Broadcast(this, Who);
		return true;
	}
	// 无监听不做免费兜底：投料/取货都要动背包（主角 Interact
	// 分支已绑委托，正常玩法走不到这里）
	return false;
}

FText ALDDryingRack::GetInteractPrompt() const
{
	// 优先级与集成方分发一致：取货 > 投料；雨天暂停明说
	if (GetReadyTotal() > 0)
	{
		return FText::Format(
			FText::FromString(TEXT("取干货（肉干 x{0}、鱼干 x{1}，晾晒中 {2}/{3}）")),
			FText::AsNumber(ReadyDriedMeat),
			FText::AsNumber(ReadyDriedFish),
			FText::AsNumber(GetOccupiedSlots()),
			FText::AsNumber(FMath::Max(MaxSlots, 1)));
	}
	if (bWeatherPaused && GetOccupiedSlots() > 0)
	{
		return FText::Format(
			FText::FromString(TEXT("下雨暂停晾晒（{0}/{1} 件挂着，雨停继续）")),
			FText::AsNumber(GetOccupiedSlots()),
			FText::AsNumber(FMath::Max(MaxSlots, 1)));
	}
	if (GetFreeSlots() > 0)
	{
		return FText::Format(
			FText::FromString(TEXT("挂生肉/生鱼晾晒（空位 {0}/{1}，约 {2} 秒晾成）")),
			FText::AsNumber(GetFreeSlots()),
			FText::AsNumber(FMath::Max(MaxSlots, 1)),
			FText::AsNumber(FMath::RoundToInt(
				FMath::Max(DrySecondsPerItem, 1.f))));
	}
	return FText::Format(
		FText::FromString(TEXT("晾晒中（{0} 件挂满，晾成后取货）")),
		FText::AsNumber(GetOccupiedSlots()));
}

bool ALDDryingRack::TryLoadItem(FName InputItemId, AActor* Interactor)
{
	if (OutputForInput(InputItemId).IsNone())
	{
		return false; // 只认生肉/生鱼：不改状态，集成方退回已扣原料
	}
	for (FLDDryingSlotState& Slot : Slots)
	{
		if (!Slot.IsOccupied())
		{
			Slot.InputItemId = InputItemId;
			Slot.ProgressSeconds = 0.f;
			RefreshWeatherPaused();
			RefreshTimer();
			RefreshVisual();
			// 投料动了背包与架位，标脏合并自动存（晾晒推进
			// 不标脏，口径见存档结构注释）
			ULDSaveSubsystem::MarkDirty(this);
			OnItemLoaded.Broadcast(this, Interactor, InputItemId,
				GetOccupiedSlots());
			OnDryingStateChanged.Broadcast(this);
			return true;
		}
	}
	return false; // 满架拒投：不改状态，集成方退回已扣原料
}

int32 ALDDryingRack::TryTakeReady(FName OutputItemId, int32 MaxUnits,
	AActor* Interactor)
{
	int32* ReadyPtr = ReadyCountPtr(OutputItemId);
	if (!ReadyPtr)
	{
		return 0; // 未知成品 Id
	}
	const int32 Taken = FMath::Min(FMath::Max(*ReadyPtr, 0),
		FMath::Max(MaxUnits, 0));
	if (Taken <= 0)
	{
		return 0; // 成品仓空/满包（容量 0）：不扣成品，剩余留架
	}
	*ReadyPtr -= Taken;
	CollectFinishedToReady(); // 腾出仓位后暂留架位的晾成件入仓
	RefreshTimer();
	RefreshVisual();
	ULDSaveSubsystem::MarkDirty(this);
	OnReadyTaken.Broadcast(this, Interactor, OutputItemId, Taken);
	OnDryingStateChanged.Broadcast(this);
	return Taken;
}

int32 ALDDryingRack::AddReadyItem(FName OutputItemId, int32 Units)
{
	int32* ReadyPtr = ReadyCountPtr(OutputItemId);
	if (!ReadyPtr || Units <= 0)
	{
		return 0;
	}
	const int32 Before = *ReadyPtr;
	*ReadyPtr = FMath::Clamp(*ReadyPtr + Units, 0,
		FMath::Max(ReadyCapacityPerType, 1));
	RefreshVisual();
	if (*ReadyPtr != Before)
	{
		OnDryingStateChanged.Broadcast(this);
	}
	return *ReadyPtr - Before;
}

void ALDDryingRack::SimulateSeconds(float Seconds, bool bIgnoreWeather)
{
	const bool bPaused = bIgnoreWeather ? false : RefreshWeatherPaused();
	const float Step = FMath::Max(CheckIntervalSeconds, 1.f);
	float Remaining = FMath::Max(Seconds, 0.f);
	int32 Guard = 0;
	while (Remaining > 0.f && Guard++ < 100000)
	{
		const float Dt = FMath::Min(Step, Remaining);
		StepDrying(Dt, bPaused);
		Remaining -= Dt;
		if (GetOccupiedSlots() <= 0 || bPaused)
		{
			break; // 无占用/雨天暂停，后续步进无事可做
		}
	}
	RefreshTimer();
	RefreshVisual();
}

int32 ALDDryingRack::GetOccupiedSlots() const
{
	int32 Count = 0;
	for (const FLDDryingSlotState& Slot : Slots)
	{
		if (Slot.IsOccupied())
		{
			++Count;
		}
	}
	return Count;
}

int32 ALDDryingRack::GetFreeSlots() const
{
	return FMath::Max(FMath::Max(MaxSlots, 1) - GetOccupiedSlots(), 0);
}

int32 ALDDryingRack::GetReadyCount(FName OutputItemId) const
{
	const int32* ReadyPtr = ReadyCountPtr(OutputItemId);
	return ReadyPtr ? FMath::Max(*ReadyPtr, 0) : 0;
}

float ALDDryingRack::GetSlotProgress01(int32 SlotIndex) const
{
	if (!Slots.IsValidIndex(SlotIndex) || !Slots[SlotIndex].IsOccupied())
	{
		return 0.f;
	}
	return FMath::Clamp(Slots[SlotIndex].ProgressSeconds
		/ FMath::Max(DrySecondsPerItem, 1.f), 0.f, 1.f);
}

FLDDryingRackSaveData ALDDryingRack::ExportState() const
{
	FLDDryingRackSaveData Data;
	Data.RackId = RackId;
	Data.Location = GetActorLocation();
	Data.Rotation = GetActorRotation();
	Data.Health = Health;
	Data.Slots.Reserve(Slots.Num());
	for (const FLDDryingSlotState& Slot : Slots)
	{
		FLDDryingSlotSaveData SlotData;
		SlotData.InputItemId = Slot.InputItemId;
		SlotData.ProgressSeconds = Slot.ProgressSeconds;
		Data.Slots.Add(SlotData);
	}
	Data.ReadyDriedMeat = ReadyDriedMeat;
	Data.ReadyDriedFish = ReadyDriedFish;
	return Data;
}

void ALDDryingRack::ImportState(const FLDDryingRackSaveData& Data)
{
	// RackId 以本架配置/派生为准不被存档覆盖；Location/
	// Rotation 不传送（落点以建造重生/关卡为准，同地窖口径）；
	// Health >=0 才钳制恢复（-1 未记录不覆盖）
	if (Data.Health >= 0.f)
	{
		Health = FMath::Clamp(Data.Health, 0.f, FMath::Max(MaxHealth, 1.f));
	}
	Slots.Reset();
	Slots.SetNum(FMath::Max(MaxSlots, 1));
	for (int32 Index = 0; Index < Slots.Num(); ++Index)
	{
		if (!Data.Slots.IsValidIndex(Index))
		{
			break; // 存档架位少于当前架位数：余位保持空
		}
		const FLDDryingSlotSaveData& SlotData = Data.Slots[Index];
		if (OutputForInput(SlotData.InputItemId).IsNone())
		{
			continue; // 空位/脏 Id：按空位处理，不生成未知干货
		}
		Slots[Index].InputItemId = SlotData.InputItemId;
		Slots[Index].ProgressSeconds = FMath::Clamp(
			SlotData.ProgressSeconds, 0.f,
			FMath::Max(DrySecondsPerItem, 1.f));
	}
	ReadyDriedMeat = FMath::Clamp(Data.ReadyDriedMeat, 0,
		FMath::Max(ReadyCapacityPerType, 1));
	ReadyDriedFish = FMath::Clamp(Data.ReadyDriedFish, 0,
		FMath::Max(ReadyCapacityPerType, 1));
	RefreshTimer();
	RefreshVisual();
}

FName ALDDryingRack::OutputForInput(FName InputItemId) const
{
	if (InputItemId == RawMeatItemId)
	{
		return DriedMeatItemId;
	}
	if (InputItemId == RawFishItemId)
	{
		return DriedFishItemId;
	}
	return NAME_None;
}

int32* ALDDryingRack::ReadyCountPtr(FName OutputItemId)
{
	if (OutputItemId == DriedMeatItemId)
	{
		return &ReadyDriedMeat;
	}
	if (OutputItemId == DriedFishItemId)
	{
		return &ReadyDriedFish;
	}
	return nullptr;
}

const int32* ALDDryingRack::ReadyCountPtr(FName OutputItemId) const
{
	if (OutputItemId == DriedMeatItemId)
	{
		return &ReadyDriedMeat;
	}
	if (OutputItemId == DriedFishItemId)
	{
		return &ReadyDriedFish;
	}
	return nullptr;
}

int32 ALDDryingRack::CollectFinishedToReady()
{
	const float Need = FMath::Max(DrySecondsPerItem, 1.f);
	int32 Collected = 0;
	for (FLDDryingSlotState& Slot : Slots)
	{
		if (!Slot.IsOccupied() || Slot.ProgressSeconds < Need)
		{
			continue; // 空位/未晾成
		}
		const FName OutputId = OutputForInput(Slot.InputItemId);
		int32* ReadyPtr = ReadyCountPtr(OutputId);
		if (!ReadyPtr || *ReadyPtr >= FMath::Max(ReadyCapacityPerType, 1))
		{
			continue; // 成品仓满：晾成件暂留架位，不溢出不吞料
		}
		++(*ReadyPtr);
		Slot.InputItemId = NAME_None;
		Slot.ProgressSeconds = 0.f;
		++Collected;
	}
	return Collected;
}

bool ALDDryingRack::RefreshWeatherPaused()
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
	if (bPaused != bWeatherPaused)
	{
		bWeatherPaused = bPaused;
		OnPausedChanged.Broadcast(this, bWeatherPaused);
	}
	return bWeatherPaused;
}

ALDWeatherSystem* ALDDryingRack::ResolveWeather()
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

void ALDDryingRack::DryingCheck()
{
	const bool bPaused = RefreshWeatherPaused();
	StepDrying(FMath::Max(CheckIntervalSeconds, 1.f), bPaused);
	RefreshTimer(); // 架位挂空即停表，回到零轮询
	// 视觉距离裁剪：远处只推进数值不刷挂条（晾晒照常，见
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

void ALDDryingRack::StepDrying(float DeltaSeconds, bool bPaused)
{
	if (DeltaSeconds <= 0.f)
	{
		return;
	}
	// 先入仓此前暂留的晾成件（成品仓腾出后雨天也能入仓，
	// 入仓不算晾晒进度，暂停不挡）
	CollectFinishedToReady();
	if (bPaused)
	{
		return; // 雨天暂停：进度保留、不吞料，雨停自动继续
	}
	const float Need = FMath::Max(DrySecondsPerItem, 1.f);
	for (FLDDryingSlotState& Slot : Slots)
	{
		if (!Slot.IsOccupied() || Slot.ProgressSeconds >= Need)
		{
			continue; // 空位/已晾成暂留（等成品仓腾位）
		}
		Slot.ProgressSeconds = FMath::Min(
			Slot.ProgressSeconds + DeltaSeconds, Need);
		if (Slot.ProgressSeconds >= Need)
		{
			// 只广播不标脏：一件晾成标脏会让自动存周期写盘，
			// 架内状态靠下一次存档捕获当刻值（见存档注释）
			OnItemFinished.Broadcast(this,
				OutputForInput(Slot.InputItemId));
			OnDryingStateChanged.Broadcast(this);
		}
	}
	CollectFinishedToReady();
}

void ALDDryingRack::RefreshTimer()
{
	UWorld* World = GetWorld();
	if (!World)
	{
		return;
	}
	FTimerManager& Timers = World->GetTimerManager();
	if (GetOccupiedSlots() <= 0)
	{
		Timers.ClearTimer(DryingTimer);
	}
	else if (!Timers.IsTimerActive(DryingTimer))
	{
		const float Interval = FMath::Max(CheckIntervalSeconds, 1.f);
		// 首拍随机错峰：多座晾晒架不与发酵桶/净水器同帧齐跳
		Timers.SetTimer(DryingTimer, this,
			&ALDDryingRack::DryingCheck, Interval, /*bLoop=*/true,
			/*FirstDelay=*/FMath::FRandRange(0.1f, Interval));
	}
}

void ALDDryingRack::ResolveBaseVisual()
{
	if (!Mesh || Mesh->GetStaticMesh())
	{
		return; // 蓝图/关卡已指定正式网格：以其为准，不覆盖不染色
	}
	// 占位底座：引擎 Cube 约 60x190x10cm 木台板+木褐染色，
	// 与拼装件组成整架，不隐形不白膜。正式网格到位后蓝图
	// 指定即走上面分支。加载失败静默（数值照常运转，拼装
	// 件仍在）。
	if (UStaticMesh* Cube = LoadObject<UStaticMesh>(
		nullptr, TEXT("/Engine/BasicShapes/Cube.Cube")))
	{
		Mesh->SetStaticMesh(Cube);
		Mesh->SetRelativeScale3D(FVector(0.6f, 1.9f, 0.1f));
		Mesh->SetRelativeLocation(FVector(0.f, 0.f, 5.f));
		ApplyPlaceholderTint(BaseTintMaterial, Mesh, BasePlaceholderColor());
	}
}

void ALDDryingRack::EnsureAssemblyVisuals()
{
	// 引擎基础形拼装（Cube 100cm 边长，正面朝 +X、横杆沿 Y）：
	// 双立柱竖置两端、横杆架顶、底部横撑、成品筐置架底前、
	// 6 条挂肉条垂在横杆下。蓝图已给组件指定网格时不覆盖
	// （只补缺失的）。加载失败静默（数值照常运转）。
	UStaticMesh* Cube = LoadObject<UStaticMesh>(
		nullptr, TEXT("/Engine/BasicShapes/Cube.Cube"));
	if (!Cube)
	{
		return;
	}
	AssemblyTintMaterials.SetNum(5);
	auto SetupPart = [this, Cube](UStaticMeshComponent* Comp, int32 TintIndex,
		const FVector& Scale, const FVector& Location,
		const FLinearColor& Color)
	{
		if (Comp && !Comp->GetStaticMesh())
		{
			Comp->SetStaticMesh(Cube);
			Comp->SetRelativeScale3D(Scale);
			Comp->SetRelativeLocation(Location);
			ApplyPlaceholderTint(AssemblyTintMaterials[TintIndex], Comp, Color);
		}
	};
	// 立柱约 10x10x160cm，位于横杆两端（Y=+-85）
	SetupPart(PostLeftMesh, 0, FVector(0.1f, 0.1f, 1.6f),
		FVector(0.f, -85.f, 80.f), PostColor());
	SetupPart(PostRightMesh, 1, FVector(0.1f, 0.1f, 1.6f),
		FVector(0.f, 85.f, 80.f), PostColor());
	// 横杆约 8x190x8cm，杆心高 156cm（挂条垂在其下）
	SetupPart(CrossbarMesh, 2, FVector(0.08f, 1.9f, 0.08f),
		FVector(0.f, 0.f, 156.f), CrossbarColor());
	// 底部横撑约 6x170x6cm，撑心高 30cm
	SetupPart(BraceMesh, 3, FVector(0.06f, 1.7f, 0.06f),
		FVector(0.f, 0.f, 30.f), PostColor());
	// 成品筐约 44x70x26cm，架底正面（X+ 向玩家侧）
	SetupPart(BasketMesh, 4, FVector(0.44f, 0.7f, 0.26f),
		FVector(18.f, 0.f, 23.f), BasketColor());

	StripTintMaterials.SetNum(StripMeshes.Num());
	for (int32 Index = 0; Index < StripMeshes.Num(); ++Index)
	{
		UStaticMeshComponent* Strip = StripMeshes[Index];
		if (Strip && !Strip->GetStaticMesh())
		{
			Strip->SetStaticMesh(Cube);
			// 挂肉条约 4x16x58cm，沿横杆均布（Y=-62.5..62.5），
			// 顶贴横杆下沿（中心高 123cm）；显隐/颜色在
			// RefreshVisual 按架位刷
			const float Y = -62.5f + 25.f * static_cast<float>(Index);
			Strip->SetRelativeScale3D(FVector(0.04f, 0.16f, 0.58f));
			Strip->SetRelativeLocation(FVector(0.f, Y, 123.f));
			Strip->SetVisibility(false);
		}
	}
}

void ALDDryingRack::RefreshVisual()
{
	const float Need = FMath::Max(DrySecondsPerItem, 1.f);
	for (int32 Index = 0; Index < StripMeshes.Num(); ++Index)
	{
		UStaticMeshComponent* Strip = StripMeshes[Index];
		if (!Strip)
		{
			continue;
		}
		const bool bOccupied = Slots.IsValidIndex(Index)
			&& Slots[Index].IsOccupied();
		Strip->SetVisibility(bOccupied);
		if (bOccupied && StripTintMaterials.IsValidIndex(Index))
		{
			// 挂条状态色：雨天湿灰 > 晾成深褐 > 生肉暗红/生鱼
			// 灰蓝（只染占位挂条，正式网格同口径恒染色）
			const FLDDryingSlotState& Slot = Slots[Index];
			const FLinearColor Color = bWeatherPaused ? WetStripColor()
				: (Slot.ProgressSeconds >= Need ? DriedStripColor()
				: (Slot.InputItemId == RawFishItemId
					? RawFishStripColor() : RawMeatStripColor()));
			ApplyPlaceholderTint(StripTintMaterials[Index], Strip, Color);
		}
	}
	if (BasketMesh)
	{
		BasketMesh->SetVisibility(GetReadyTotal() > 0);
	}
}

void ALDDryingRack::ApplyPlaceholderTint(UMaterialInstanceDynamic*& Mid,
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

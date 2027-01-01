#include "World/LDGenerator.h"
#include "Audio/LDAudioManager.h"
#include "Components/BoxComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/StaticMesh.h"
#include "Engine/World.h"
#include "GameFramework/Pawn.h"
#include "Kismet/GameplayStatics.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "Systems/LDSaveSubsystem.h"
#include "TimerManager.h"

DEFINE_LOG_CATEGORY_STATIC(LogLDGenerator, Log, All);

namespace
{
// 占位拼装色（灰黄低饱和末世色，绝不白膜；与 LDRainCollector
// 同口径）。正式网格不染色，拼装件恒染色；指示灯颜色随运转
// 状态切换，是状态信号不是装饰。
FLinearColor BodyColor() { return FLinearColor(FColor(96, 92, 64)); }      // 军绿锈机身
FLinearColor TankColor() { return FLinearColor(FColor(116, 80, 58)); }     // 锈褐油箱
FLinearColor ExhaustColor() { return FLinearColor(FColor(70, 64, 58)); }   // 熏黑排气管
FLinearColor PanelColor() { return FLinearColor(FColor(88, 84, 76)); }     // 灰旧控制面板
FLinearColor LampOnColor() { return FLinearColor(FColor(120, 180, 90)); }  // 运转绿灯
FLinearColor LampOffColor() { return FLinearColor(FColor(110, 52, 44)); }  // 停机暗红灯
// 蓄电池结算间隔（秒）：0.2Hz，有柜注册才跑（v38）；与
// 太阳能板出力检查同节奏，盈余/缺口变化最迟一拍跟上，
// 设备/供电/开关机事件另有即时结算不等拍。
constexpr float BatterySettlementIntervalSeconds = 5.f;
// 游戏时钟换算：昼夜 DayLengthSeconds=1200 真实秒 = 24
// 游戏小时（ALDDayNightCycle 默认值），电量 Wh 按
// W x 游戏小时累计，即每真实秒 24/1200 游戏小时；一拍
// 结算 5 真实秒 = 0.1 游戏小时。口径见 LDBatteryBank 类注释。
constexpr float GameHoursPerRealSecond = 24.f / 1200.f;
// 蓄电池充/放功率分摊（v38）：把 TargetWatts 按各柜权重
// （有效率上限）比例分给各柜，单柜不超其 Limit（率上限
// 与存电/余量够撑一拍的较小者，结算侧算好传入），被上限
// 卡住的柜让出的份额再分给其余柜（水位填充，柜数至多
// 2 座量级、循环至多柜数轮）。返回与 Limits 等长的分摊表。
TArray<float> DistributeBatteryWatts(float TargetWatts,
	const TArray<float>& Limits, const TArray<float>& Weights)
{
	TArray<float> Result;
	Result.Init(0.f, Limits.Num());
	float Remaining = FMath::Max(TargetWatts, 0.f);
	TArray<int32> Active;
	for (int32 Index = 0; Index < Limits.Num(); ++Index)
	{
		if (Limits[Index] > 0.01f && Weights[Index] > 0.01f)
		{
			Active.Add(Index);
		}
	}
	while (Remaining > 0.01f && !Active.IsEmpty())
	{
		float TotalWeight = 0.f;
		for (int32 Index : Active)
		{
			TotalWeight += Weights[Index];
		}
		if (TotalWeight <= 0.01f)
		{
			break;
		}
		bool bAnyCapped = false;
		TArray<int32> StillActive;
		float DistributedThisPass = 0.f;
		for (int32 Index : Active)
		{
			const float Share = Remaining * Weights[Index] / TotalWeight;
			const float Headroom = Limits[Index] - Result[Index];
			const float Give = FMath::Min(Share, Headroom);
			Result[Index] += Give;
			DistributedThisPass += Give;
			if (Give < Share - 0.01f)
			{
				bAnyCapped = true; // 被上限卡住，本轮后退出分摊
			}
			else if (Headroom - Give > 0.01f)
			{
				StillActive.Add(Index);
			}
		}
		Remaining -= DistributedThisPass;
		if (!bAnyCapped)
		{
			break; // 无柜被卡：比例分摊已分完
		}
		Active = StillActive;
	}
	return Result;
}
} // namespace

ALDGenerator::ALDGenerator()
{
	PrimaryActorTick.bCanEverTick = false; // 手机架构：运转 1Hz 定时器、停机零开销，不开 Tick

	// 旧单资源放置路径（ALDBuildPiece::TryPlace）的造价兜底；
	// 正式造价在建造构件表 Generator 行（待集成，见
	// Docs/PowerSystem.md 建议值：废铁为主+木板底座）
	CostResource = TEXT("Scrap");
	CostAmount = 6;
	MaxHealth = 200.f;
	Health = MaxHealth;

	// 机身走继承的 Mesh 组件；本类无碰撞，交互与防穿靠 HitBox
	// （同收集器口径：正式网格简单碰撞不可靠，不靠它挡射线）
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
		Comp->SetMobility(EComponentMobility::Movable);
		return Comp;
	};
	TankMesh = MakeAssemblyMesh(TEXT("TankMesh"));
	ExhaustMesh = MakeAssemblyMesh(TEXT("ExhaustMesh"));
	PanelMesh = MakeAssemblyMesh(TEXT("PanelMesh"));
	LampMesh = MakeAssemblyMesh(TEXT("LampMesh"));

	HitBox = CreateDefaultSubobject<UBoxComponent>(TEXT("HitBox"));
	HitBox->SetupAttachment(RootComponent);
	// 机身约 110x70cm、油箱顶约 105cm：盒体罩住整机供射线命中
	// 与防穿机身，不挡感染者/战斗射线（发电机不是掩体，与收集
	// 器/工作台同口径，只多挡 Pawn 防玩家站进机身里）
	HitBox->InitBoxExtent(FVector(60.f, 45.f, 55.f));
	HitBox->SetRelativeLocation(FVector(0.f, 0.f, 55.f));
	HitBox->SetCollisionEnabled(ECollisionEnabled::QueryOnly);
	HitBox->SetCollisionObjectType(ECC_WorldStatic);
	HitBox->SetCollisionResponseToAllChannels(ECR_Ignore);
	HitBox->SetCollisionResponseToChannel(ECC_Visibility, ECR_Block);
	HitBox->SetCollisionResponseToChannel(ECC_Pawn, ECR_Block);
}

void ALDGenerator::BeginPlay()
{
	Super::BeginPlay();
	if (GeneratorId.IsNone())
	{
		// 自建件/手工摆放没填 Id：按落点坐标派生（10cm 粒度，
		// 同收集器口径，见存档结构注释）
		const FVector Loc = GetActorLocation();
		GeneratorId = FName(*FString::Printf(TEXT("Generator_Built_%d_%d"),
			FMath::RoundToInt(Loc.X / 10.f), FMath::RoundToInt(Loc.Y / 10.f)));
	}
	Fuel = FMath::Clamp(InitialFuelUnits, 0.f, FMath::Max(MaxFuelUnits, 1.f));
	bRunning = false; // 开机须玩家交互或读档恢复，不自动运转烧油
	EnsureAssemblyVisuals();
	RefreshVisual();
}

void ALDGenerator::EndPlay(const EEndPlayReason::Type EndPlayReason)
{
	GetWorldTimerManager().ClearTimer(RunningTimer);
	GetWorldTimerManager().ClearTimer(BatteryTimer);
	if (ULDAudioManager* Audio = ULDAudioManager::Get(this))
	{
		Audio->UnregisterGeneratorLoop(this); // 拆除即停声，不等看门狗清理
	}
	// 拆除/销毁：先断全部供电、再通知电源丢失，设备据此清连接
	// 并重连其他发电机（见 ILDPowerConsumer 注释）。先落账清空
	// 注册表再回调，回调里设备注销/重注册不串账。
	bRunning = false;
	AllocatedWatts = 0.f;
	TArray<TWeakObjectPtr<AActor>> LostConsumers;
	for (const FConsumerEntry& Entry : Consumers)
	{
		if (Entry.Actor.IsValid())
		{
			LostConsumers.Add(Entry.Actor);
		}
	}
	Consumers.Reset();
	for (const TWeakObjectPtr<AActor>& WeakConsumer : LostConsumers)
	{
		if (ILDPowerConsumer* Consumer =
			Cast<ILDPowerConsumer>(WeakConsumer.Get()))
		{
			Consumer->OnPowerSupplyChanged(false);
			Consumer->OnPowerSourceLost();
		}
	}
	// 太阳能板等供电方同样通知电网丢失（v37）：先落账清空
	// 注册表再回调，回调里供电方改并其他发电机不串账
	TArray<TWeakObjectPtr<AActor>> LostSuppliers;
	for (const FSupplyEntry& Entry : Supplies)
	{
		if (Entry.Actor.IsValid())
		{
			LostSuppliers.Add(Entry.Actor);
		}
	}
	Supplies.Reset();
	for (const TWeakObjectPtr<AActor>& WeakSupplier : LostSuppliers)
	{
		if (ILDPowerSupply* Supplier =
			Cast<ILDPowerSupply>(WeakSupplier.Get()))
		{
			Supplier->OnPowerGridLost();
		}
	}
	// 蓄电池组同样通知电网丢失（v38）：先落账清空注册表与
	// 充放合计再回调，回调里柜体改并其他发电机不串账；电
	// 量保留在柜体侧不丢
	BatteryChargeWatts = 0.f;
	BatteryDischargeWatts = 0.f;
	TArray<TWeakObjectPtr<AActor>> LostBatteries;
	for (const FBatteryEntry& Entry : Batteries)
	{
		if (Entry.Actor.IsValid())
		{
			LostBatteries.Add(Entry.Actor);
		}
	}
	Batteries.Reset();
	for (const TWeakObjectPtr<AActor>& WeakBattery : LostBatteries)
	{
		if (ILDPowerStorage* Battery =
			Cast<ILDPowerStorage>(WeakBattery.Get()))
		{
			Battery->OnPowerGridLost();
		}
	}
	Super::EndPlay(EndPlayReason);
}

bool ALDGenerator::Interact(AActor* Interactor)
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
		return false; // 与收集器/净水器 Interact 同口径：距离校验在被交互方
	}
	if (OnGeneratorInteractRequested.IsBound())
	{
		// 集成方按状态分发停机/加油/开机（见委托注释）
		OnGeneratorInteractRequested.Broadcast(this, Who);
		return true;
	}
	// 无监听兜底：开关机不碰背包，直接切换；无油开机失败返回
	// false，状态看 GetInteractPrompt（加油无监听做不了，不假装）
	const bool bWasRunning = bRunning;
	TogglePower();
	return bWasRunning || bRunning; // 停机成功或开机成功才算已处理
}

FText ALDGenerator::GetInteractPrompt() const
{
	const int32 FuelNow = FMath::FloorToInt(FMath::Max(Fuel, 0.f));
	const int32 FuelMax = FMath::FloorToInt(FMath::Max(MaxFuelUnits, 1.f));
	// 太阳能并网出力（v37）：>0 时提示里明说供电构成，负载
	// 分母改总供电；无供电方/夜间出力 0 时文案与旧口径逐字一致
	const float ExternalWatts = GetExternalSupplyWatts();
	FText Result;
	if (bRunning)
	{
		if (ExternalWatts > 0.5f)
		{
			Result = FText::Format(
				FText::FromString(TEXT("关闭发电机（运转中，负载 {0}/{1}W，太阳能 +{2}W，油量 {3}/{4}）")),
				FText::AsNumber(FMath::RoundToInt(AllocatedWatts)),
				FText::AsNumber(FMath::RoundToInt(GetTotalSupplyWatts())),
				FText::AsNumber(FMath::RoundToInt(ExternalWatts)),
				FText::AsNumber(FuelNow), FText::AsNumber(FuelMax));
		}
		else
		{
			Result = FText::Format(
				FText::FromString(TEXT("关闭发电机（运转中，负载 {0}/{1}W，油量 {2}/{3}）")),
				FText::AsNumber(FMath::RoundToInt(AllocatedWatts)),
				FText::AsNumber(FMath::RoundToInt(FMath::Max(CapacityWatts, 1.f))),
				FText::AsNumber(FuelNow), FText::AsNumber(FuelMax));
		}
	}
	else if (ExternalWatts > 0.5f)
	{
		// 停机但太阳能正供电：明说电网没全断，开机只是补容量
		if (Fuel <= 0.f)
		{
			Result = FText::Format(
				FText::FromString(TEXT("发电机（太阳能供电中 {0}W，负载 {1}/{2}W，没油了，需要汽油桶）")),
				FText::AsNumber(FMath::RoundToInt(ExternalWatts)),
				FText::AsNumber(FMath::RoundToInt(AllocatedWatts)),
				FText::AsNumber(FMath::RoundToInt(ExternalWatts)));
		}
		else
		{
			Result = FText::Format(
				FText::FromString(TEXT("启动发电机（太阳能供电中 {0}W，负载 {1}/{2}W，油量 {3}/{4}）")),
				FText::AsNumber(FMath::RoundToInt(ExternalWatts)),
				FText::AsNumber(FMath::RoundToInt(AllocatedWatts)),
				FText::AsNumber(FMath::RoundToInt(GetTotalSupplyWatts())),
				FText::AsNumber(FuelNow), FText::AsNumber(FuelMax));
		}
	}
	else if (Fuel <= 0.f)
	{
		Result = FText::FromString(TEXT("发电机（没油了，需要汽油桶）"));
	}
	else
	{
		Result = FText::Format(
			FText::FromString(TEXT("启动发电机（油量 {0}/{1}，已接设备 {2} 台）")),
			FText::AsNumber(FuelNow), FText::AsNumber(FuelMax),
			FText::AsNumber(GetConsumerCount()));
	}
	// 蓄电池段（v38）：有柜并网才追加电量/充放，无柜时文
	// 案与 v37 逐字一致（恒等回归）
	if (GetBatteryCount() > 0)
	{
		const float Capacity = GetBatteryCapacityWh();
		const int32 Percent = Capacity > 0.5f
			? FMath::FloorToInt(FMath::Clamp(
				GetBatteryStoredWh() / Capacity, 0.f, 1.f) * 100.f)
			: 0;
		FString BatteryText = FString::Printf(
			TEXT(" · 蓄电池 %d%%"), Percent);
		if (BatteryChargeWatts > 0.5f)
		{
			BatteryText += FString::Printf(TEXT(" 充电+%dW"),
				FMath::RoundToInt(BatteryChargeWatts));
		}
		else if (BatteryDischargeWatts > 0.5f)
		{
			BatteryText += FString::Printf(TEXT(" 放电%dW"),
				FMath::RoundToInt(BatteryDischargeWatts));
		}
		Result = FText::FromString(Result.ToString() + BatteryText);
	}
	return Result;
}

bool ALDGenerator::SetRunning(bool bNewRunning)
{
	if (bNewRunning == bRunning)
	{
		return true; // 幂等：已是目标状态无动作
	}
	if (bNewRunning && Fuel <= 0.f)
	{
		return false; // 无油不开机，不假成功（集成方 Toast 缺油）
	}
	bRunning = bNewRunning;
	if (UWorld* World = GetWorld())
	{
		if (bRunning)
		{
			NoisePulseAccumulator = 0.f;
			World->GetTimerManager().SetTimer(RunningTimer, this,
				&ALDGenerator::RunningCheck,
				FMath::Max(CheckIntervalSeconds, 0.2f), /*bLoop=*/true);
		}
		else
		{
			World->GetTimerManager().ClearTimer(RunningTimer);
		}
	}
	ReallocatePower(); // 开机按优先级供电、停机只剩太阳能出力（回调设备）
	NotifySupplyChangedIfNeeded(); // 总供电随开关机变化，同步广播账
	RefreshGeneratorAudio(); // 开机登记运转循环、停机（含没油）注销
	RefreshVisual();
	// 开关机是玩家动作/关键状态，标脏合并自动存（连续耗油不
	// 标脏，口径见存档结构注释）
	ULDSaveSubsystem::MarkDirty(this);
	OnPowerChanged.Broadcast(this, bRunning);
	return true;
}

bool ALDGenerator::TogglePower()
{
	SetRunning(!bRunning);
	return bRunning;
}

float ALDGenerator::AddFuel(float Amount)
{
	if (Amount <= 0.f)
	{
		return 0.f;
	}
	const float Before = Fuel;
	Fuel = FMath::Clamp(Fuel + Amount, 0.f, FMath::Max(MaxFuelUnits, 1.f));
	const float Added = Fuel - Before;
	if (Added > 0.f)
	{
		// 加油动了背包与油量，标脏合并自动存（同取水口径）
		ULDSaveSubsystem::MarkDirty(this);
		OnFuelChanged.Broadcast(this, GetFuel01());
	}
	return Added;
}

float ALDGenerator::GetEstimatedRuntimeSeconds() const
{
	if (!bRunning || Fuel <= 0.f)
	{
		return 0.f;
	}
	const float Rate = CurrentFuelPerSecond();
	return Rate > 0.f ? Fuel / Rate : 0.f;
}

bool ALDGenerator::RegisterConsumer(AActor* Consumer)
{
	ILDPowerConsumer* PowerConsumer = Cast<ILDPowerConsumer>(Consumer);
	if (!Consumer || !PowerConsumer)
	{
		return false; // 未实现用电接口：不登记假占用
	}
	if (FVector::Dist2D(Consumer->GetActorLocation(), GetActorLocation())
		> FMath::Max(MaxCableDistance, 0.f))
	{
		return false; // 超电缆距离：设备应改连更近的发电机
	}
	const float Draw = FMath::Max(PowerConsumer->GetPowerDrawWatts(), 0.f);
	const int32 Priority = PowerConsumer->GetPowerPriority();
	for (FConsumerEntry& Entry : Consumers)
	{
		if (Entry.Actor.Get() == Consumer)
		{
			// 重复注册 = 刷新缓存并重新分配（功率/优先级可能已变）
			Entry.DrawWatts = Draw;
			Entry.Priority = Priority;
			ReallocatePower();
			return true;
		}
	}
	FConsumerEntry NewEntry;
	NewEntry.Actor = Consumer;
	NewEntry.DrawWatts = Draw;
	NewEntry.Priority = Priority;
	NewEntry.Sequence = NextConsumerSequence++;
	Consumers.Add(NewEntry);
	ReallocatePower();
	return true;
}

void ALDGenerator::UnregisterConsumer(AActor* Consumer)
{
	if (!Consumer)
	{
		return;
	}
	bool bWasPowered = false;
	bool bFound = false;
	for (int32 Index = Consumers.Num() - 1; Index >= 0; --Index)
	{
		if (Consumers[Index].Actor.Get() == Consumer)
		{
			bWasPowered = Consumers[Index].bPowered;
			Consumers.RemoveAt(Index);
			bFound = true;
		}
	}
	if (!bFound)
	{
		return;
	}
	// 先落账移除再回调：回调里设备查 IsConsumerPowered 已是
	// false；之后重新分配，释放的功率可能恢复其他被断电设备
	if (bWasPowered)
	{
		if (ILDPowerConsumer* PowerConsumer = Cast<ILDPowerConsumer>(Consumer))
		{
			PowerConsumer->OnPowerSupplyChanged(false);
		}
	}
	ReallocatePower();
}

void ALDGenerator::RefreshConsumer(AActor* Consumer)
{
	if (IsConsumerRegistered(Consumer))
	{
		RegisterConsumer(Consumer);
	}
}

bool ALDGenerator::IsConsumerRegistered(AActor* Consumer) const
{
	if (!Consumer)
	{
		return false;
	}
	for (const FConsumerEntry& Entry : Consumers)
	{
		if (Entry.Actor.Get() == Consumer)
		{
			return true;
		}
	}
	return false;
}

bool ALDGenerator::IsConsumerPowered(AActor* Consumer) const
{
	// 只认分配账（Entry.bPowered）：停机只靠太阳能供电时
	// 分配为真即通电；无供电方时分配为真必然在运转，
	// 与旧「运转且分配」口径恒等（v37）
	if (!Consumer)
	{
		return false;
	}
	for (const FConsumerEntry& Entry : Consumers)
	{
		if (Entry.Actor.Get() == Consumer)
		{
			return Entry.bPowered;
		}
	}
	return false;
}

int32 ALDGenerator::GetConsumerCount() const
{
	int32 Count = 0;
	for (const FConsumerEntry& Entry : Consumers)
	{
		if (Entry.Actor.IsValid())
		{
			++Count;
		}
	}
	return Count;
}

float ALDGenerator::GetRequestedWatts() const
{
	float Total = 0.f;
	for (const FConsumerEntry& Entry : Consumers)
	{
		if (Entry.Actor.IsValid())
		{
			Total += Entry.DrawWatts;
		}
	}
	return Total;
}

// ---- 供电方注册（太阳能并网，v37；账仍只有一本，见头文件
// ILDPowerSupply 注释）----

bool ALDGenerator::RegisterSupply(AActor* Supplier)
{
	ILDPowerSupply* PowerSupply = Cast<ILDPowerSupply>(Supplier);
	if (!Supplier || !PowerSupply)
	{
		return false; // 未实现供电接口：不登记假出力
	}
	if (FVector::Dist2D(Supplier->GetActorLocation(), GetActorLocation())
		> FMath::Max(MaxCableDistance, 0.f))
	{
		return false; // 超电缆距离：供电方应改并更近的发电机
	}
	const float Supply = FMath::Max(PowerSupply->GetSupplyWatts(), 0.f);
	for (FSupplyEntry& Entry : Supplies)
	{
		if (Entry.Actor.Get() == Supplier)
		{
			// 重复注册 = 刷新出力缓存；没变不重分配不广播
			if (FMath::IsNearlyEqual(Entry.SupplyWatts, Supply, 0.01f))
			{
				return true;
			}
			Entry.SupplyWatts = Supply;
			ReallocatePower();
			NotifySupplyChangedIfNeeded();
			return true;
		}
	}
	FSupplyEntry NewEntry;
	NewEntry.Actor = Supplier;
	NewEntry.SupplyWatts = Supply;
	Supplies.Add(NewEntry);
	ReallocatePower(); // 新增出力立即进账（停机时也能供电）
	NotifySupplyChangedIfNeeded();
	return true;
}

void ALDGenerator::UnregisterSupply(AActor* Supplier)
{
	if (!Supplier)
	{
		return;
	}
	bool bFound = false;
	for (int32 Index = Supplies.Num() - 1; Index >= 0; --Index)
	{
		if (Supplies[Index].Actor.Get() == Supplier)
		{
			Supplies.RemoveAt(Index);
			bFound = true;
		}
	}
	if (!bFound)
	{
		return;
	}
	// 先落账移除再重新分配：超出剩余供电的负载按优先级断电
	ReallocatePower();
	NotifySupplyChangedIfNeeded();
}

void ALDGenerator::RefreshSupply(AActor* Supplier)
{
	if (IsSupplyRegistered(Supplier))
	{
		RegisterSupply(Supplier);
	}
}

bool ALDGenerator::IsSupplyRegistered(AActor* Supplier) const
{
	if (!Supplier)
	{
		return false;
	}
	for (const FSupplyEntry& Entry : Supplies)
	{
		if (Entry.Actor.Get() == Supplier)
		{
			return true;
		}
	}
	return false;
}

int32 ALDGenerator::GetSupplyCount() const
{
	int32 Count = 0;
	for (const FSupplyEntry& Entry : Supplies)
	{
		if (Entry.Actor.IsValid())
		{
			++Count;
		}
	}
	return Count;
}

float ALDGenerator::GetExternalSupplyWatts() const
{
	float Total = 0.f;
	for (const FSupplyEntry& Entry : Supplies)
	{
		if (Entry.Actor.IsValid())
		{
			Total += Entry.SupplyWatts;
		}
	}
	return Total;
}

float ALDGenerator::GetTotalSupplyWatts() const
{
	const float OwnWatts = (bRunning && Fuel > 0.f)
		? FMath::Max(CapacityWatts, 0.f) : 0.f;
	// 蓄电池放电补进总供电（v38）；无柜时 BatteryDischarge
	// Watts 恒 0，与 v37 逐值恒等。充电不进总供电（它吃盈
	// 余、是负载不是供电，见 SettleBatteryStorage）
	return OwnWatts + GetExternalSupplyWatts() + BatteryDischargeWatts;
}

// ---- 蓄电池注册与结算（v38；账仍只有一本，见头文件
// ILDPowerStorage 注释）----

bool ALDGenerator::RegisterBattery(AActor* Bank)
{
	ILDPowerStorage* Storage = Cast<ILDPowerStorage>(Bank);
	if (!Bank || !Storage)
	{
		return false; // 未实现储能接口：不登记假储能
	}
	if (FVector::Dist2D(Bank->GetActorLocation(), GetActorLocation())
		> FMath::Max(MaxCableDistance, 0.f))
	{
		return false; // 超电缆距离：柜体应改并更近的发电机
	}
	for (const FBatteryEntry& Entry : Batteries)
	{
		if (Entry.Actor.Get() == Bank)
		{
			SettleBatteryStorage(); // 重复注册 = 请立即结算一次
			return true;
		}
	}
	FBatteryEntry NewEntry;
	NewEntry.Actor = Bank;
	Batteries.Add(NewEntry);
	RefreshBatteryTimer();
	SettleBatteryStorage(); // 新增储能立即进账（缺口当场补电）
	return true;
}

void ALDGenerator::UnregisterBattery(AActor* Bank)
{
	if (!Bank)
	{
		return;
	}
	bool bFound = false;
	for (int32 Index = Batteries.Num() - 1; Index >= 0; --Index)
	{
		if (Batteries[Index].Actor.Get() == Bank)
		{
			Batteries.RemoveAt(Index);
			bFound = true;
		}
	}
	if (!bFound)
	{
		return;
	}
	// 先落账移除再结算+重分配：放电缺口按优先级断电、充
	// 电盈余释放；末座注销后停结算定时器、充放合计归零
	RefreshBatteryTimer();
	SettleBatteryStorage();
	ReallocatePower();
	NotifySupplyChangedIfNeeded();
}

void ALDGenerator::RefreshBattery(AActor* Bank)
{
	if (IsBatteryRegistered(Bank))
	{
		SettleBatteryStorage();
	}
}

bool ALDGenerator::IsBatteryRegistered(AActor* Bank) const
{
	if (!Bank)
	{
		return false;
	}
	for (const FBatteryEntry& Entry : Batteries)
	{
		if (Entry.Actor.Get() == Bank)
		{
			return true;
		}
	}
	return false;
}

int32 ALDGenerator::GetBatteryCount() const
{
	int32 Count = 0;
	for (const FBatteryEntry& Entry : Batteries)
	{
		if (Entry.Actor.IsValid())
		{
			++Count;
		}
	}
	return Count;
}

float ALDGenerator::GetBatteryStoredWh() const
{
	float Total = 0.f;
	for (const FBatteryEntry& Entry : Batteries)
	{
		if (ILDPowerStorage* Storage =
			Cast<ILDPowerStorage>(Entry.Actor.Get()))
		{
			Total += FMath::Max(Storage->GetStoredEnergyWh(), 0.f);
		}
	}
	return Total;
}

float ALDGenerator::GetBatteryCapacityWh() const
{
	float Total = 0.f;
	for (const FBatteryEntry& Entry : Batteries)
	{
		if (ILDPowerStorage* Storage =
			Cast<ILDPowerStorage>(Entry.Actor.Get()))
		{
			Total += FMath::Max(Storage->GetCapacityWh(), 0.f);
		}
	}
	return Total;
}

void ALDGenerator::RefreshBatteryTimer()
{
	UWorld* World = GetWorld();
	if (!World)
	{
		return;
	}
	if (GetBatteryCount() > 0)
	{
		if (!World->GetTimerManager().IsTimerActive(BatteryTimer))
		{
			World->GetTimerManager().SetTimer(BatteryTimer, this,
				&ALDGenerator::SettleBatteryStorage,
				BatterySettlementIntervalSeconds, /*bLoop=*/true);
		}
	}
	else
	{
		World->GetTimerManager().ClearTimer(BatteryTimer);
		LastBatterySettleTimeSeconds = -1.0; // 下次首座注册 dt=0 起算
	}
}

void ALDGenerator::SettleBatteryStorage()
{
	if (bSettlingBattery)
	{
		return; // 结算->重分配->结算只跑一层，防递归串账
	}
	// 清失效条目（柜体已销毁未注销：弱引用失效，直接移除
	// 不回调；正常拆除走 UnregisterBattery 已先移除）
	for (int32 Index = Batteries.Num() - 1; Index >= 0; --Index)
	{
		if (!Batteries[Index].Actor.IsValid())
		{
			Batteries.RemoveAt(Index);
		}
	}
	if (Batteries.IsEmpty())
	{
		// 无柜恒等回归：充放合计归零（末座失效移除时放电退
		// 出总供电，调用方 Unregister/Reallocate 随后重分配
		// 落账）、停定时器，不做任何其他动作
		BatteryChargeWatts = 0.f;
		BatteryDischargeWatts = 0.f;
		RefreshBatteryTimer();
		return;
	}
	UWorld* World = GetWorld();
	if (!World)
	{
		return;
	}
	bSettlingBattery = true;
	const double NowSeconds = World->GetTimeSeconds();
	// dt 钳到 30 真实秒：长卡顿/调试跳时不一拍灌满或放空
	// （游戏暂停时世界时刻本就不走，dt 自然为 0）
	const float DeltaRealSeconds = LastBatterySettleTimeSeconds >= 0.0
		? FMath::Clamp(static_cast<float>(
			NowSeconds - LastBatterySettleTimeSeconds), 0.f, 30.f)
		: 0.f;
	LastBatterySettleTimeSeconds = NowSeconds;
	const float DeltaGameHours =
		DeltaRealSeconds * GameHoursPerRealSecond;
	// 一拍结算间隔的游戏小时（单柜充/放功率的存电/余量上
	// 限基准：功率须够撑满一拍，防空柜虚放出免费电、满柜
	// 虚吃盈余）
	const float IntervalGameHours =
		BatterySettlementIntervalSeconds * GameHoursPerRealSecond;
	// 1) 按上拍落账的充/放功率积分电量（充电入柜、放电出
	// 柜；柜体钳到 [0, 容量]，积分不标脏同连续耗油口径）
	if (DeltaGameHours > 0.f)
	{
		for (const FBatteryEntry& Entry : Batteries)
		{
			if (ILDPowerStorage* Storage =
				Cast<ILDPowerStorage>(Entry.Actor.Get()))
			{
				Storage->ApplyStorageDeltaWh(
					(Entry.ChargeWatts - Entry.DischargeWatts)
					* DeltaGameHours);
			}
		}
	}
	// 2) 算当刻盈余/缺口：基础供电不含蓄电池放电（防自
	// 己补的电把自己算成盈余来回振荡），需求含全部已注册
	// 设备（含被超载断电的——缺口正是要补给它们的）
	const float BaseSupplyWatts = ((bRunning && Fuel > 0.f)
		? FMath::Max(CapacityWatts, 0.f) : 0.f)
		+ GetExternalSupplyWatts();
	const float RequestedWatts = GetRequestedWatts();
	TArray<float> ChargeLimits;
	TArray<float> ChargeWeights;
	TArray<float> DischargeLimits;
	TArray<float> DischargeWeights;
	ChargeLimits.Reserve(Batteries.Num());
	ChargeWeights.Reserve(Batteries.Num());
	DischargeLimits.Reserve(Batteries.Num());
	DischargeWeights.Reserve(Batteries.Num());
	for (const FBatteryEntry& Entry : Batteries)
	{
		ILDPowerStorage* Storage =
			Cast<ILDPowerStorage>(Entry.Actor.Get());
		const float MaxCharge = Storage
			? FMath::Max(Storage->GetEffectiveMaxChargeWatts(), 0.f) : 0.f;
		const float MaxDischarge = Storage
			? FMath::Max(Storage->GetEffectiveMaxDischargeWatts(), 0.f) : 0.f;
		const float Stored = Storage
			? FMath::Clamp(Storage->GetStoredEnergyWh(), 0.f,
				FMath::Max(Storage->GetCapacityWh(), 0.f)) : 0.f;
		const float Headroom = Storage
			? FMath::Max(Storage->GetCapacityWh() - Stored, 0.f) : 0.f;
		ChargeWeights.Add(MaxCharge);
		DischargeWeights.Add(MaxDischarge);
		ChargeLimits.Add(FMath::Min(MaxCharge,
			Headroom / FMath::Max(IntervalGameHours, 0.001f)));
		DischargeLimits.Add(FMath::Min(MaxDischarge,
			Stored / FMath::Max(IntervalGameHours, 0.001f)));
	}
	TArray<float> NewCharge;
	TArray<float> NewDischarge;
	NewCharge.Init(0.f, Batteries.Num());
	NewDischarge.Init(0.f, Batteries.Num());
	if (BaseSupplyWatts > RequestedWatts + 0.01f)
	{
		// 盈余充电：只吃盈余（用电设备先吃饱，充电优先级恒
		// 最低），分摊到各柜充率/余量上限
		NewCharge = DistributeBatteryWatts(
			BaseSupplyWatts - RequestedWatts,
			ChargeLimits, ChargeWeights);
	}
	else if (RequestedWatts > BaseSupplyWatts + 0.01f)
	{
		// 缺口放电：只补缺口（补满需求即停，不多放浪费存
		// 电），分摊到各柜放率/存电上限；补不完的缺口照旧
		// 按用电优先级断电
		NewDischarge = DistributeBatteryWatts(
			RequestedWatts - BaseSupplyWatts,
			DischargeLimits, DischargeWeights);
	}
	// 3) 落账新功率并通知柜体（只通知变化的柜，防逐拍刷
	// 视觉）；合计变化才重分配+广播总供电（HUD 跟随）
	float NewChargeTotal = 0.f;
	float NewDischargeTotal = 0.f;
	for (int32 Index = 0; Index < Batteries.Num(); ++Index)
	{
		NewChargeTotal += NewCharge[Index];
		NewDischargeTotal += NewDischarge[Index];
	}
	const bool bFlowChanged =
		!FMath::IsNearlyEqual(BatteryChargeWatts, NewChargeTotal, 0.01f)
		|| !FMath::IsNearlyEqual(
			BatteryDischargeWatts, NewDischargeTotal, 0.01f);
	for (int32 Index = 0; Index < Batteries.Num(); ++Index)
	{
		FBatteryEntry& Entry = Batteries[Index];
		const bool bEntryChanged =
			!FMath::IsNearlyEqual(Entry.ChargeWatts, NewCharge[Index], 0.01f)
			|| !FMath::IsNearlyEqual(
				Entry.DischargeWatts, NewDischarge[Index], 0.01f);
		Entry.ChargeWatts = NewCharge[Index];
		Entry.DischargeWatts = NewDischarge[Index];
		if (bEntryChanged)
		{
			if (ILDPowerStorage* Storage =
				Cast<ILDPowerStorage>(Entry.Actor.Get()))
			{
				Storage->OnStorageFlowChanged(
					Entry.ChargeWatts, Entry.DischargeWatts);
			}
		}
	}
	BatteryChargeWatts = NewChargeTotal;
	BatteryDischargeWatts = NewDischargeTotal;
	if (bFlowChanged)
	{
		// 放电变化改总供电分配、充电变化改发电机自担负载
		// （耗油/运转音经 ReallocatePower 同步）；重分配末尾
		// 的结算调用被 bSettlingBattery 守卫挡住不递归（守卫
		// 在重分配返回后才放开）
		ReallocatePower();
		NotifySupplyChangedIfNeeded();
	}
	bSettlingBattery = false;
}

void ALDGenerator::NotifySupplyChangedIfNeeded()
{
	const int32 TotalNow = FMath::RoundToInt(GetTotalSupplyWatts());
	if (TotalNow == LastBroadcastSupplyWatts)
	{
		return; // 整数瓦没变不广播，防太阳能曲线逐拍刷 HUD
	}
	LastBroadcastSupplyWatts = TotalNow;
	OnSupplyChanged.Broadcast(this, GetTotalSupplyWatts());
}

float ALDGenerator::GeneratorBorneLoad01() const
{
	// 太阳能与蓄电池放电先覆盖负载、蓄电池充电算真实负载：
	// 白天太阳能带满时运转只烧空载油（催关机省油+免噪
	// 音），烧油给蓄电池充电按满负载耗油不免费，夜里蓄电
	// 池放电补缺口时发电机只担自己那份。无供电方且无蓄电
	// 池时三项修正恒 0、与旧 Allocated/Capacity 口径逐值恒等
	const float BorneWatts = FMath::Clamp(
		AllocatedWatts + BatteryChargeWatts
			- GetExternalSupplyWatts() - BatteryDischargeWatts,
		0.f, FMath::Max(CapacityWatts, 0.f));
	return FMath::Clamp(
		BorneWatts / FMath::Max(CapacityWatts, 1.f), 0.f, 1.f);
}

FLDGeneratorState ALDGenerator::ExportState() const
{
	FLDGeneratorState Data;
	Data.GeneratorId = GeneratorId;
	Data.Fuel = Fuel;
	Data.bRunning = bRunning;
	return Data;
}

void ALDGenerator::ImportState(const FLDGeneratorState& Data)
{
	// GeneratorId 以本机配置/派生为准不被存档覆盖；燃料钳到当前
	// 油箱（调参改小容量时旧档多出的油截断，不超容量）
	Fuel = FMath::Clamp(Data.Fuel, 0.f, FMath::Max(MaxFuelUnits, 1.f));
	const bool bWantRunning = Data.bRunning && Fuel > 0.f;
	if (bWantRunning != bRunning)
	{
		// 不走 SetRunning：读档恢复不广播 OnPowerChanged、不标脏
		// （同其他设施 ImportState 口径），但定时器/分配/指示灯
		// 必须与恢复后的状态一致
		bRunning = bWantRunning;
		if (UWorld* World = GetWorld())
		{
			if (bRunning)
			{
				NoisePulseAccumulator = 0.f;
				World->GetTimerManager().SetTimer(RunningTimer, this,
					&ALDGenerator::RunningCheck,
					FMath::Max(CheckIntervalSeconds, 0.2f), /*bLoop=*/true);
			}
			else
			{
				World->GetTimerManager().ClearTimer(RunningTimer);
			}
		}
	}
	ReallocatePower(); // 设备经 OnPowerSupplyChanged 收到真实供电
	RefreshGeneratorAudio(); // 读档恢复运转也要有声、恢复停机确保无声
	RefreshVisual();
}

void ALDGenerator::RunningCheck()
{
	if (!bRunning)
	{
		GetWorldTimerManager().ClearTimer(RunningTimer);
		return;
	}
	const float Interval = FMath::Max(CheckIntervalSeconds, 0.2f);
	const int32 OldFuelInt = FMath::FloorToInt(FMath::Max(Fuel, 0.f));
	Fuel -= CurrentFuelPerSecond() * Interval;
	if (Fuel <= 0.f)
	{
		Fuel = 0.f;
		HandleFuelEmpty();
		return;
	}
	if (FMath::FloorToInt(Fuel) != OldFuelInt)
	{
		// 只广播不标脏：每秒耗油标脏会让自动存高频写盘，燃料
		// 靠下一次存档捕获当刻值（口径同收集器蓄水）
		OnFuelChanged.Broadcast(this, GetFuel01());
	}
	NoisePulseAccumulator += Interval;
	if (NoisePulseAccumulator >= FMath::Max(NoisePulseIntervalSeconds, 1.f))
	{
		NoisePulseAccumulator = 0.f;
		// 噪音吸引感染者的接线口（SpawnDirector 未接前无监听、
		// 广播无-op，不假报已引怪，见委托注释）
		OnNoisePulse.Broadcast(this, GetActorLocation(), NoiseRadius);
	}
}

void ALDGenerator::HandleFuelEmpty()
{
	UE_LOG(LogLDGenerator, Log,
		TEXT("发电机 %s 燃料耗尽自动停机，全部用电设备断电"), *GetName());
	OnFuelChanged.Broadcast(this, 0.f);
	SetRunning(false); // 停定时器+重分配（太阳能仍供电）+广播 OnPowerChanged+标脏
}

void ALDGenerator::ReallocatePower()
{
	// 清失效条目（设备已销毁未注销：弱引用失效，直接移除不回调）
	for (int32 Index = Consumers.Num() - 1; Index >= 0; --Index)
	{
		if (!Consumers[Index].Actor.IsValid())
		{
			Consumers.RemoveAt(Index);
		}
	}
	// 供电方失效条目同口径清理（太阳能板销毁未注销时出力
	// 不残留账面；正常拆除走 UnregisterSupply 已先移除）
	for (int32 Index = Supplies.Num() - 1; Index >= 0; --Index)
	{
		if (!Supplies[Index].Actor.IsValid())
		{
			Supplies.RemoveAt(Index);
		}
	}
	// 分配顺序：优先级高者先保电，同优先级先注册者先保电
	// （后注册先断）。贪心装箱：某设备装不进剩余容量时断它的
	// 电、继续看更低优先级的小设备能否装进（照明可能挤进去，
	// 防御大件装不下时不浪费剩余容量）。
	TArray<int32> Order;
	Order.Reserve(Consumers.Num());
	for (int32 Index = 0; Index < Consumers.Num(); ++Index)
	{
		Order.Add(Index);
	}
	Order.Sort([this](int32 A, int32 B)
	{
		if (Consumers[A].Priority != Consumers[B].Priority)
		{
			return Consumers[A].Priority > Consumers[B].Priority;
		}
		return Consumers[A].Sequence < Consumers[B].Sequence;
	});
	TArray<bool> DesiredPowered;
	DesiredPowered.Init(false, Consumers.Num());
	// 分配容量 = 总供电（运转容量 + 太阳能并网出力，v37）；
	// 无供电方时与旧口径恒等，停机/没油只剩太阳能部分
	float Remaining = GetTotalSupplyWatts();
	AllocatedWatts = 0.f;
	for (int32 Index : Order)
	{
		const float Draw = Consumers[Index].DrawWatts;
		if (Remaining >= Draw)
		{
			DesiredPowered[Index] = true;
			Remaining -= Draw;
			AllocatedWatts += Draw;
		}
	}
	// 先把全部条目落账，再统一回调翻转的设备：回调里设备可能
	// 注销/重注册（触发嵌套 ReallocatePower），落账在先保证
	// 嵌套分配看到的是最新状态，不串账
	struct FPowerNotification
	{
		TWeakObjectPtr<AActor> Actor;
		bool bPowered = false;
	};
	TArray<FPowerNotification> Notifications;
	for (int32 Index = 0; Index < Consumers.Num(); ++Index)
	{
		if (Consumers[Index].bPowered != DesiredPowered[Index])
		{
			Consumers[Index].bPowered = DesiredPowered[Index];
			Notifications.Add({ Consumers[Index].Actor, DesiredPowered[Index] });
		}
	}
	for (const FPowerNotification& Notification : Notifications)
	{
		if (ILDPowerConsumer* Consumer =
			Cast<ILDPowerConsumer>(Notification.Actor.Get()))
		{
			Consumer->OnPowerSupplyChanged(Notification.bPowered);
		}
	}
	// 负载变化同步运转音音量/音高（未登记/停机时管理器静默忽略；
	// 开关机路径随后 RefreshGeneratorAudio 会带最新负载登记）
	if (bRunning)
	{
		if (ULDAudioManager* Audio = ULDAudioManager::Get(this))
		{
			// 运转音负载按发电机自担部分（太阳能覆盖不抬音高，v37）
			Audio->SetGeneratorLoopLoad(this, GeneratorBorneLoad01());
		}
	}
	// 蓄电池结算跟上本次分配变化（v38）：设备注册/注销、
	// 太阳能出力、开关机/油尽后盈余/缺口当场重算，不等下
	// 一拍 5 秒。结算内重分配时 bSettlingBattery 守卫防递
	// 归；无柜时直接跳过，行为与 v37 恒等。
	if (!Batteries.IsEmpty() && !bSettlingBattery)
	{
		SettleBatteryStorage();
	}
}

void ALDGenerator::RefreshGeneratorAudio()
{
	ULDAudioManager* Audio = ULDAudioManager::Get(this);
	if (!Audio)
	{
		return; // 世界/GameInstance 未就绪：静默，下次开关机再登记
	}
	if (bRunning)
	{
		Audio->RegisterGeneratorLoop(this, GeneratorBorneLoad01());
	}
	else
	{
		Audio->UnregisterGeneratorLoop(this);
	}
}

float ALDGenerator::CurrentFuelPerSecond() const
{
	// 耗油负载按发电机自担部分（太阳能覆盖部分不烧油，v37；
	// 无供电方时与旧口径逐值恒等）
	const float Load01 = GeneratorBorneLoad01();
	return FMath::Lerp(FMath::Max(IdleFuelPerSecond, 0.f),
		FMath::Max(FullLoadFuelPerSecond, 0.f), Load01);
}

void ALDGenerator::EnsureAssemblyVisuals()
{
	// 机身：继承 Mesh 未指定网格时套占位机身（约 110x70x70cm）；
	// 蓝图已指定正式网格不覆盖不染色
	if (Mesh && !Mesh->GetStaticMesh())
	{
		if (UStaticMesh* Cube = LoadObject<UStaticMesh>(
			nullptr, TEXT("/Engine/BasicShapes/Cube.Cube")))
		{
			Mesh->SetStaticMesh(Cube);
			Mesh->SetRelativeScale3D(FVector(1.1f, 0.7f, 0.7f));
			Mesh->SetRelativeLocation(FVector(0.f, 0.f, 35.f));
			ApplyPlaceholderTint(BodyTintMaterial, Mesh, BodyColor());
		}
	}
	// 拼装件：引擎基础形（Cube/Cylinder/Sphere 100cm 边长）。
	// 蓝图已给组件指定网格时不覆盖（只补缺失的）；加载失败静默
	// （数值照常运转，机身仍在）。
	UStaticMesh* Cube = LoadObject<UStaticMesh>(
		nullptr, TEXT("/Engine/BasicShapes/Cube.Cube"));
	UStaticMesh* Cylinder = LoadObject<UStaticMesh>(
		nullptr, TEXT("/Engine/BasicShapes/Cylinder.Cylinder"));
	UStaticMesh* Sphere = LoadObject<UStaticMesh>(
		nullptr, TEXT("/Engine/BasicShapes/Sphere.Sphere"));
	if (TankMesh && !TankMesh->GetStaticMesh() && Cylinder)
	{
		TankMesh->SetStaticMesh(Cylinder);
		// 油箱横卧机身顶部：长约 90cm、径约 35cm（圆柱轴转到 X）
		TankMesh->SetRelativeScale3D(FVector(0.35f, 0.35f, 0.9f));
		TankMesh->SetRelativeLocation(FVector(0.f, 0.f, 88.f));
		TankMesh->SetRelativeRotation(FRotator(90.f, 0.f, 0.f));
		ApplyPlaceholderTint(TankTintMaterial, TankMesh, TankColor());
	}
	if (ExhaustMesh && !ExhaustMesh->GetStaticMesh() && Cylinder)
	{
		ExhaustMesh->SetStaticMesh(Cylinder);
		// 排气竖管：机身后角立起，高约 60cm、径约 8cm
		ExhaustMesh->SetRelativeScale3D(FVector(0.08f, 0.08f, 0.6f));
		ExhaustMesh->SetRelativeLocation(FVector(-40.f, -25.f, 95.f));
		ApplyPlaceholderTint(ExhaustTintMaterial, ExhaustMesh, ExhaustColor());
	}
	if (PanelMesh && !PanelMesh->GetStaticMesh() && Cube)
	{
		PanelMesh->SetStaticMesh(Cube);
		// 控制面板：机身正面（+Y）薄盒，约 50x6x40cm
		PanelMesh->SetRelativeScale3D(FVector(0.5f, 0.06f, 0.4f));
		PanelMesh->SetRelativeLocation(FVector(0.f, 38.f, 45.f));
		ApplyPlaceholderTint(PanelTintMaterial, PanelMesh, PanelColor());
	}
	if (LampMesh && !LampMesh->GetStaticMesh() && Sphere)
	{
		LampMesh->SetStaticMesh(Sphere);
		// 指示灯：面板右上小球，径约 12cm（颜色见 RefreshVisual）
		LampMesh->SetRelativeScale3D(FVector(0.12f));
		LampMesh->SetRelativeLocation(FVector(18.f, 42.f, 58.f));
	}
}

void ALDGenerator::RefreshVisual()
{
	if (LampMesh)
	{
		// 指示灯是状态信号：运转绿、停机暗红。只在状态变化时
		// 调用本函数，不每拍改材质参数（手机口径）
		ApplyPlaceholderTint(LampTintMaterial, LampMesh,
			bRunning ? LampOnColor() : LampOffColor());
	}
}

void ALDGenerator::ApplyPlaceholderTint(UMaterialInstanceDynamic*& Mid,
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
		// （与 LDRainCollector 占位色调同口径）
		Mid->SetVectorParameterValue(TEXT("Color"), Color);
		Mid->SetVectorParameterValue(TEXT("BaseColor"), Color);
		Mid->SetVectorParameterValue(TEXT("Tint"), Color);
	}
}

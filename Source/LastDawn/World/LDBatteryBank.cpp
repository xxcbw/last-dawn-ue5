#include "World/LDBatteryBank.h"
#include "Components/BoxComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/StaticMesh.h"
#include "Engine/World.h"
#include "GameFramework/Pawn.h"
#include "Kismet/GameplayStatics.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "Systems/LDSaveSubsystem.h"
#include "TimerManager.h"

DEFINE_LOG_CATEGORY_STATIC(LogLDBatteryBank, Log, All);

const FName ALDBatteryBank::BuildPieceId = TEXT("BatteryBank");

namespace
{
// 占位拼装色（灰黄锈色低饱和末世色，绝不白膜；指示条橄
// 榄绿/低电锈橙是电量信号、端子锈红/熏黑是极性信号，压
// 低饱和不做鲜艳网游色）。
FLinearColor PlinthColor() { return FLinearColor(FColor(104, 98, 88)); }      // 灰混凝土底座
FLinearColor CabinetColor() { return FLinearColor(FColor(92, 94, 72)); }      // 橄榄灰铁柜
FLinearColor DoorColor() { return FLinearColor(FColor(78, 80, 64)); }         // 柜门深橄榄
FLinearColor VentColor() { return FLinearColor(FColor(58, 56, 50)); }         // 散热栅熏黑
FLinearColor IndicatorBackColor() { return FLinearColor(FColor(52, 52, 48)); } // 指示条背板
FLinearColor SegmentLitColor() { return FLinearColor(FColor(124, 168, 92)); } // 电量格点亮橄榄绿
FLinearColor SegmentLowColor() { return FLinearColor(FColor(186, 118, 62)); } // 低电格锈橙
FLinearColor SegmentDarkColor() { return FLinearColor(FColor(64, 64, 58)); }  // 电量格熄灭暗灰
FLinearColor TerminalPosColor() { return FLinearColor(FColor(150, 72, 54)); } // 正极端子锈红
FLinearColor TerminalNegColor() { return FLinearColor(FColor(48, 46, 44)); }  // 负极端子熏黑
FLinearColor LampChargingColor() { return FLinearColor(FColor(196, 150, 84)); } // 充电琥珀
FLinearColor LampDischargingColor() { return FLinearColor(FColor(120, 180, 90)); } // 放电绿
FLinearColor LampIdleColor() { return FLinearColor(FColor(92, 90, 82)); }     // 待机/未并网暗灰
FLinearColor LampBrokenColor() { return FLinearColor(FColor(148, 76, 52)); }  // 破损锈红
// 并网重试/视觉检查间隔（秒）：0.2Hz，未并网时重试找发电
// 机，已并网时只查指示档位（没翻转零动作）
constexpr float LinkCheckIntervalSeconds = 5.f;
} // namespace

TArray<FLDItemAmount> ALDBatteryBank::BuildCosts()
{
	// 电子元件做充放电控制/逆变核心、废铁做柜体电极板、
	// 木板做底座隔板（物品表已有，不编造新物品；造价高于
	// 太阳能板——储能是营地电力质变件，至多 2 座守卫见类注释）
	return {
		FLDItemAmount(TEXT("ElectronicParts"), 2),
		FLDItemAmount(TEXT("Scrap"), 8),
		FLDItemAmount(TEXT("Plank"), 4),
	};
}

const TArray<FLDPreviewPartLayout>& ALDBatteryBank::GetPlaceholderPartLayouts()
{
	// 本体拼装与 ghost 预览共用同一张表（同太阳能板口
	// 径）：底座走继承 Mesh，其余为拼装件。柜门朝 +Y（正
	// 面），四格电量指示条在柜门上部横排、正负端子在柜顶
	// 两侧。尺寸为骨架值，朝向/尺寸待首次编译真机截图确认。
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
		AddPart(TEXT("BasePlinth"), FVector(0.f, 0.f, 5.f), FVector(132.f, 82.f, 10.f));
		AddPart(TEXT("Cabinet"), FVector(0.f, 0.f, 58.f), FVector(116.f, 64.f, 96.f));
		AddPart(TEXT("TopLid"), FVector(0.f, 0.f, 110.f), FVector(122.f, 70.f, 8.f));
		AddPart(TEXT("DoorPanel"), FVector(0.f, 34.f, 58.f), FVector(100.f, 4.f, 76.f));
		AddPart(TEXT("VentSlatA"), FVector(0.f, 37.f, 34.f), FVector(76.f, 3.f, 5.f));
		AddPart(TEXT("VentSlatB"), FVector(0.f, 37.f, 43.f), FVector(76.f, 3.f, 5.f));
		AddPart(TEXT("VentSlatC"), FVector(0.f, 37.f, 52.f), FVector(76.f, 3.f, 5.f));
		AddPart(TEXT("IndicatorBack"), FVector(0.f, 37.f, 88.f), FVector(80.f, 3.f, 15.f));
		AddPart(TEXT("IndicatorSegA"), FVector(-27.f, 39.f, 88.f), FVector(15.f, 3.f, 9.f));
		AddPart(TEXT("IndicatorSegB"), FVector(-9.f, 39.f, 88.f), FVector(15.f, 3.f, 9.f));
		AddPart(TEXT("IndicatorSegC"), FVector(9.f, 39.f, 88.f), FVector(15.f, 3.f, 9.f));
		AddPart(TEXT("IndicatorSegD"), FVector(27.f, 39.f, 88.f), FVector(15.f, 3.f, 9.f));
		AddPart(TEXT("TerminalPos"), FVector(-32.f, 0.f, 121.f), FVector(11.f, 11.f, 14.f));
		AddPart(TEXT("TerminalNeg"), FVector(32.f, 0.f, 121.f), FVector(11.f, 11.f, 14.f));
		AddPart(TEXT("CableBridge"), FVector(0.f, -18.f, 117.f), FVector(64.f, 7.f, 6.f));
		AddPart(TEXT("Lamp"), FVector(48.f, 37.f, 96.f), FVector(10.f, 4.f, 10.f));
		return Result;
	}();
	return Layouts;
}

int32 ALDBatteryBank::CountBatteryBanks(const UObject* WorldContext)
{
	if (!WorldContext)
	{
		return 0;
	}
	TArray<AActor*> BankActors;
	UGameplayStatics::GetAllActorsOfClass(WorldContext,
		ALDBatteryBank::StaticClass(), BankActors);
	int32 Count = 0;
	for (AActor* Actor : BankActors)
	{
		// 破损/空电座仍占名额（先修理或拆除，同气象站口径）；
		// 正在销毁的不计，拆除后立即能再建
		if (Actor && !Actor->IsActorBeingDestroyed())
		{
			++Count;
		}
	}
	return Count;
}

bool ALDBatteryBank::CanBuildBatteryBank(const UObject* WorldContext)
{
	return CountBatteryBanks(WorldContext) < MaxBatteryBanks;
}

ALDBatteryBank::ALDBatteryBank()
{
	PrimaryActorTick.bCanEverTick = false; // 手机架构：0.2Hz 定时器，不开 Tick

	// 旧单资源放置路径造价兜底；正式造价在建造构件表
	// BatteryBank 行（BuildCosts）。耐久即 Health，与构件表
	// MaxHealth 220 一致。
	CostResource = TEXT("Scrap");
	CostAmount = 8;
	MaxHealth = BuildMaxHealth;
	Health = MaxHealth;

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
		Comp->SetMobility(EComponentMobility::Movable);
		if (Layout.PartName.ToString().StartsWith(TEXT("IndicatorSeg")))
		{
			SegmentPartIndices.Add(AssemblyParts.Num());
		}
		if (Layout.PartName == FName(TEXT("Lamp")))
		{
			LampMesh = Comp;
			LampTintIndex = AssemblyParts.Num();
		}
		AssemblyParts.Add(Comp);
		AssemblyTints.Add(nullptr);
	}

	HitBox = CreateDefaultSubobject<UBoxComponent>(TEXT("HitBox"));
	HitBox->SetupAttachment(RootComponent);
	// 罩住柜体+端子：Visibility 供交互射线、Pawn 防穿柜体；
	// 不挡战斗射线（蓄电池组不是掩体，同发电机口径）
	HitBox->InitBoxExtent(FVector(66.f, 45.f, 64.f));
	HitBox->SetRelativeLocation(FVector(0.f, 0.f, 64.f));
	HitBox->SetCollisionEnabled(ECollisionEnabled::QueryOnly);
	HitBox->SetCollisionObjectType(ECC_WorldStatic);
	HitBox->SetCollisionResponseToAllChannels(ECR_Ignore);
	HitBox->SetCollisionResponseToChannel(ECC_Visibility, ECR_Block);
	HitBox->SetCollisionResponseToChannel(ECC_Pawn, ECR_Block);
}

void ALDBatteryBank::BeginPlay()
{
	Super::BeginPlay();
	if (BatteryId.IsNone())
	{
		// 自建件/手工摆放没填 Id：按落点坐标派生（10cm 粒度，
		// 同太阳能板口径，见存档结构注释）
		const FVector Loc = GetActorLocation();
		BatteryId = FName(*FString::Printf(TEXT("BatteryBank_Built_%d_%d"),
			FMath::RoundToInt(Loc.X / 10.f), FMath::RoundToInt(Loc.Y / 10.f)));
	}
	StoredWh = FMath::Clamp(InitialStoredWh, 0.f, GetCapacityWh());
	CurrentChargeWatts = 0.f;
	CurrentDischargeWatts = 0.f;
	EnsureAssemblyVisuals();
	TryLinkToNearestGenerator(); // 注册即结算，缺口时当场补电
	RefreshVisual();
	GetWorldTimerManager().SetTimer(LinkTimer, this,
		&ALDBatteryBank::LinkCheck,
		LinkCheckIntervalSeconds, /*bLoop=*/true);
}

void ALDBatteryBank::EndPlay(const EEndPlayReason::Type EndPlayReason)
{
	bEndingPlay = true;
	GetWorldTimerManager().ClearTimer(LinkTimer);
	// 主动注销储能退出电力账（发电机结算+重分配，放电缺口
	// 按优先级断电、充电盈余释放）；先落账清连接，注销不
	// 回调本柜。存电随柜拆除消失不返还（防复制，见头文件
	// CanDemolish 注释）。
	if (ALDGenerator* Generator = LinkedGenerator.Get())
	{
		LinkedGenerator.Reset();
		CurrentChargeWatts = 0.f;
		CurrentDischargeWatts = 0.f;
		Generator->UnregisterBattery(this);
	}
	Super::EndPlay(EndPlayReason);
}

float ALDBatteryBank::GetEffectiveMaxChargeWatts() const
{
	if (Health <= 0.f)
	{
		return 0.f; // 耐久归零充放全停，电量保留待修理
	}
	const float Rate = FMath::Max(MaxChargeWatts, 0.f);
	return IsBroken() ? Rate * 0.5f : Rate;
}

float ALDBatteryBank::GetEffectiveMaxDischargeWatts() const
{
	if (Health <= 0.f)
	{
		return 0.f;
	}
	const float Rate = FMath::Max(MaxDischargeWatts, 0.f);
	return IsBroken() ? Rate * 0.5f : Rate;
}

float ALDBatteryBank::ApplyStorageDeltaWh(float DeltaWh)
{
	if (!FMath::IsFinite(DeltaWh) || DeltaWh == 0.f)
	{
		return 0.f;
	}
	const float Before = StoredWh;
	StoredWh = FMath::Clamp(StoredWh + DeltaWh, 0.f, GetCapacityWh());
	RefreshVisual(); // 指示格档位翻转才真刷材质（函数内守卫）
	return StoredWh - Before;
}

void ALDBatteryBank::OnStorageFlowChanged(float ChargeWatts, float DischargeWatts)
{
	CurrentChargeWatts = FMath::Max(ChargeWatts, 0.f);
	CurrentDischargeWatts = FMath::Max(DischargeWatts, 0.f);
	RefreshVisual();
}

void ALDBatteryBank::OnPowerGridLost()
{
	// 并网的发电机被拆除：清连接与充放缓存，0.2Hz 检查重
	// 试找其他台；电量保留不丢
	LinkedGenerator.Reset();
	CurrentChargeWatts = 0.f;
	CurrentDischargeWatts = 0.f;
	RefreshVisual();
}

bool ALDBatteryBank::Interact(AActor* Interactor)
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
		return false; // 与太阳能板 Interact 同口径：距离校验在被交互方
	}
	if (IsBroken())
	{
		if (!OnRepairRequested.IsBound())
		{
			LastInteractFeedback = FText::FromString(
				TEXT("蓄电池组破损充放减半，需要修理（修理系统未就绪）"));
			return false; // 无监听不做免费修理（本类不碰背包）
		}
		LastInteractFeedback = FText::FromString(TEXT("正在修理蓄电池组…"));
		OnRepairRequested.Broadcast(this, Who);
		return true;
	}
	if (!OnChargeViewRequested.IsBound())
	{
		LastInteractFeedback = FText::FromString(
			TEXT("蓄电池组电量查看未就绪"));
		return false;
	}
	RefreshLinkNow(); // 查看前结算，摘要不报上一拍的旧充放
	LastInteractFeedback = GetChargeSummary();
	OnChargeViewRequested.Broadcast(this, Who, LastInteractFeedback);
	return true;
}

FText ALDBatteryBank::GetInteractPrompt() const
{
	const int32 Durability = FMath::CeilToInt(FMath::Max(Health, 0.f));
	const int32 MaxDurability = FMath::FloorToInt(FMath::Max(MaxHealth, 1.f));
	if (Health <= 0.f)
	{
		return FText::Format(
			FText::FromString(TEXT("修理蓄电池组（已损坏停充停放，电量 {0}%，耐久 0/{1}）")),
			FText::AsNumber(GetChargePercent()),
			FText::AsNumber(MaxDurability));
	}
	if (IsBroken())
	{
		return FText::Format(
			FText::FromString(TEXT("修理蓄电池组（破损充放减半，电量 {0}%，耐久 {1}/{2}）")),
			FText::AsNumber(GetChargePercent()),
			FText::AsNumber(Durability), FText::AsNumber(MaxDurability));
	}
	if (!LinkedGenerator.IsValid())
	{
		return FText::Format(
			FText::FromString(TEXT("查看蓄电池组（未并网，电量 {0}%，耐久 {1}/{2}）")),
			FText::AsNumber(GetChargePercent()),
			FText::AsNumber(Durability), FText::AsNumber(MaxDurability));
	}
	if (CurrentChargeWatts > 0.5f)
	{
		return FText::Format(
			FText::FromString(TEXT("查看蓄电池组（电量 {0}%，充电中 +{1}W）")),
			FText::AsNumber(GetChargePercent()),
			FText::AsNumber(FMath::RoundToInt(CurrentChargeWatts)));
	}
	if (CurrentDischargeWatts > 0.5f)
	{
		return FText::Format(
			FText::FromString(TEXT("查看蓄电池组（电量 {0}%，放电中 {1}W）")),
			FText::AsNumber(GetChargePercent()),
			FText::AsNumber(FMath::RoundToInt(CurrentDischargeWatts)));
	}
	return FText::Format(
		FText::FromString(TEXT("查看蓄电池组（电量 {0}%，待机）")),
		FText::AsNumber(GetChargePercent()));
}

FText ALDBatteryBank::GetChargeSummary() const
{
	FString Text = FString::Printf(TEXT("蓄电池组电量 %d%%（%d/%dWh）"),
		GetChargePercent(), FMath::FloorToInt(StoredWh),
		FMath::FloorToInt(GetCapacityWh()));
	if (Health <= 0.f)
	{
		Text += TEXT("，已损坏停充停放（修理后电量接着用）");
	}
	else if (!LinkedGenerator.IsValid())
	{
		Text += TEXT("，未并网（附近无发电机，不充不放）");
	}
	else if (CurrentChargeWatts > 0.5f)
	{
		const float HoursToFull = (GetCapacityWh() - StoredWh)
			/ FMath::Max(CurrentChargeWatts, 1.f);
		Text += FString::Printf(TEXT("，充电中 +%dW（吃电网盈余，约 %.1f 游戏小时充满）"),
			FMath::RoundToInt(CurrentChargeWatts), HoursToFull);
	}
	else if (CurrentDischargeWatts > 0.5f)
	{
		const float HoursLeft = StoredWh
			/ FMath::Max(CurrentDischargeWatts, 1.f);
		Text += FString::Printf(TEXT("，放电中 %dW（补电网缺口，约还能撑 %.1f 游戏小时）"),
			FMath::RoundToInt(CurrentDischargeWatts), HoursLeft);
	}
	else if (StoredWh >= GetCapacityWh() - 0.5f)
	{
		Text += TEXT("，已满电待机");
	}
	else if (StoredWh <= 0.5f)
	{
		Text += TEXT("，空电待机（等电网有盈余充电）");
	}
	else
	{
		Text += TEXT("，待机（电网无盈余也无缺口）");
	}
	if (IsBroken() && Health > 0.f)
	{
		Text += TEXT("（柜体破损，充放减半）");
	}
	return FText::FromString(Text);
}

bool ALDBatteryBank::IsBroken() const
{
	return Health <= FMath::Max(MaxHealth, 1.f)
		* FMath::Clamp(BrokenHealthFraction, 0.f, 1.f);
}

void ALDBatteryBank::RefreshLinkNow()
{
	if (bEndingPlay)
	{
		return;
	}
	if (!LinkedGenerator.IsValid())
	{
		TryLinkToNearestGenerator();
	}
	else if (ALDGenerator* Generator = LinkedGenerator.Get())
	{
		Generator->RefreshBattery(this);
	}
	RefreshVisual();
}

bool ALDBatteryBank::LinkToGenerator(ALDGenerator* Generator)
{
	if (!Generator || bEndingPlay)
	{
		return false;
	}
	if (LinkedGenerator.Get() == Generator
		&& Generator->IsBatteryRegistered(this))
	{
		Generator->RefreshBattery(this); // 已并同一台：只结算
		return true;
	}
	if (ALDGenerator* OldGenerator = LinkedGenerator.Get())
	{
		LinkedGenerator.Reset();
		CurrentChargeWatts = 0.f;
		CurrentDischargeWatts = 0.f;
		OldGenerator->UnregisterBattery(this);
	}
	LinkedGenerator = Generator;
	if (!Generator->RegisterBattery(this))
	{
		LinkedGenerator.Reset(); // 超距等：不留假连接
		return false;
	}
	RefreshVisual();
	return true;
}

bool ALDBatteryBank::TryLinkToNearestGenerator()
{
	if (bEndingPlay)
	{
		return false;
	}
	if (ALDGenerator* Current = LinkedGenerator.Get())
	{
		if (Current->IsBatteryRegistered(this))
		{
			return true; // 已并网不换台（防两台之间来回跳账）
		}
		LinkedGenerator.Reset(); // 账面连接已失效，清账重找
		CurrentChargeWatts = 0.f;
		CurrentDischargeWatts = 0.f;
	}
	TArray<AActor*> GeneratorActors;
	UGameplayStatics::GetAllActorsOfClass(this,
		ALDGenerator::StaticClass(), GeneratorActors);
	ALDGenerator* Nearest = nullptr;
	float NearestDistSq = FMath::Square(FMath::Max(LinkSearchRadius, 0.f));
	for (AActor* Actor : GeneratorActors)
	{
		ALDGenerator* Generator = Cast<ALDGenerator>(Actor);
		if (!Generator || Generator->IsActorBeingDestroyed())
		{
			continue;
		}
		const float DistSq = FVector::DistSquared2D(
			Generator->GetActorLocation(), GetActorLocation());
		if (DistSq <= NearestDistSq)
		{
			NearestDistSq = DistSq;
			Nearest = Generator;
		}
	}
	if (!Nearest)
	{
		return false; // 附近无发电机：未并网，0.2Hz 检查重试
	}
	return LinkToGenerator(Nearest);
}

float ALDBatteryBank::RepairBatteryBank(float Amount)
{
	if (Amount <= 0.f)
	{
		return Health;
	}
	// 修理上限即抬升后的 MaxHealth；存量 Health 若已超上限
	// 先把上限抬到存量，修理不反扣（同太阳能板口径）
	if (FMath::IsFinite(Health) && Health > MaxHealth)
	{
		MaxHealth = Health;
	}
	Health = FMath::Clamp(Health + Amount, 0.f, FMath::Max(MaxHealth, 1.f));
	RefreshLinkNow(); // 修回破损线以上充放率立即恢复结算
	// 修理动了材料与耐久，标脏合并自动存（同太阳能板口径）
	ULDSaveSubsystem::MarkDirty(this);
	return Health;
}

void ALDBatteryBank::SyncDurability(float NewDurability, float DurabilityCeiling)
{
	const bool bWasAlive = Health > 0.f;
	// 上限只升不降（同太阳能板口径）：含增益的上限/耐久绝
	// 对值抬升 MaxHealth，不钳回构造上限；非有限入参按 0
	if (FMath::IsFinite(DurabilityCeiling) && DurabilityCeiling > MaxHealth)
	{
		MaxHealth = DurabilityCeiling;
	}
	const float SafeDurability = FMath::IsFinite(NewDurability)
		? FMath::Max(NewDurability, 0.f) : 0.f;
	if (SafeDurability > MaxHealth)
	{
		MaxHealth = SafeDurability;
	}
	Health = FMath::Clamp(SafeDurability, 0.f, FMath::Max(MaxHealth, 1.f));
	RefreshLinkNow(); // 耐久跨破损线充放率立即跟上账面
	if (bWasAlive && Health <= 0.f)
	{
		// 建造组件听广播把耐久镜像回建造记录；不在此标脏
		// （读档重生同步残血座也会走到这里，标脏会触发自动
		// 存；承伤路径 DamagePiece 自行标脏，同太阳能板口径）
		OnBatteryBankBroken.Broadcast(this);
	}
}

FLDBatteryBankSaveData ALDBatteryBank::ExportState() const
{
	FLDBatteryBankSaveData Data;
	Data.BatteryId = BatteryId;
	Data.Location = GetActorLocation();
	Data.Yaw = GetActorRotation().Yaw;
	Data.Health = Health;
	Data.StoredWh = StoredWh;
	return Data;
}

void ALDBatteryBank::ImportState(const FLDBatteryBankSaveData& Data)
{
	// BatteryId 以本柜配置/派生为准不被存档覆盖；落点/朝向
	// 只校验不传送不转身（自建座以建造记录为准，见存档注释）
	if (FVector::Dist2D(Data.Location, GetActorLocation()) > 300.f)
	{
		UE_LOG(LogLDBatteryBank, Warning,
			TEXT("蓄电池组 %s 存档落点与当前落点偏差过大（存档 %s / 当前 %s），只恢复电量耐久不传送"),
			*BatteryId.ToString(), *Data.Location.ToString(),
			*GetActorLocation().ToString());
	}
	if (Data.Health >= 0.f)
	{
		// 预置座耐久靠此恢复破损状态；自建座建造记录已同步
		// 同值，重复恢复同值无副作用。上限只升不降防增益被钳
		if (Data.Health > MaxHealth)
		{
			MaxHealth = Data.Health;
		}
		Health = FMath::Clamp(Data.Health, 0.f, FMath::Max(MaxHealth, 1.f));
	}
	if (Data.StoredWh >= 0.f)
	{
		// 电量钳到当前容量（调参改小容量时旧档多出的电截
		// 断，不超容量）；-1 未知不恢复、保持当刻电量
		StoredWh = FMath::Clamp(Data.StoredWh, 0.f, GetCapacityWh());
	}
	RefreshLinkNow(); // 充放/并网不存档，按当刻盈余缺口结算
}

void ALDBatteryBank::LinkCheck()
{
	if (bEndingPlay)
	{
		GetWorldTimerManager().ClearTimer(LinkTimer);
		return;
	}
	if (!LinkedGenerator.IsValid())
	{
		TryLinkToNearestGenerator();
	}
	RefreshVisual();
}

void ALDBatteryBank::EnsureAssemblyVisuals()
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
			FLinearColor Color = CabinetColor();
			if (Layout.PartName == FName(TEXT("DoorPanel")))
			{
				Color = DoorColor();
			}
			else if (Layout.PartName.ToString().StartsWith(TEXT("VentSlat"))
				|| Layout.PartName == FName(TEXT("CableBridge")))
			{
				Color = VentColor();
			}
			else if (Layout.PartName == FName(TEXT("IndicatorBack")))
			{
				Color = IndicatorBackColor();
			}
			else if (Layout.PartName.ToString().StartsWith(TEXT("IndicatorSeg")))
			{
				Color = SegmentDarkColor(); // 点亮状态由 RefreshVisual 接管
			}
			else if (Layout.PartName == FName(TEXT("TerminalPos")))
			{
				Color = TerminalPosColor();
			}
			else if (Layout.PartName == FName(TEXT("TerminalNeg")))
			{
				Color = TerminalNegColor();
			}
			else if (Layout.PartName == FName(TEXT("Lamp")))
			{
				Color = LampIdleColor(); // 状态色由 RefreshVisual 接管
			}
			UMaterialInstanceDynamic* Tint = AssemblyTints[PartIndex].Get();
			ApplyPlaceholderTint(Tint, Comp, Color);
			AssemblyTints[PartIndex] = Tint;
		}
		++PartIndex;
	}
}

void ALDBatteryBank::RefreshVisual()
{
	// 电量格数：0 电 0 格、>0 至少 1 格、满电 4 格（向上
	// 取整，玩家一眼能分空/低/半/满）；低电（<=25%）点亮
	// 格锈橙、其余橄榄绿。状态档：破损锈红 > 充电琥珀 >
	// 放电绿 > 待机/未并网暗灰。
	const float Charge01 = GetCharge01();
	const int32 NewLit = StoredWh <= 0.5f ? 0
		: FMath::Clamp(FMath::CeilToInt(Charge01 * 4.f), 1, 4);
	int32 NewState = 0;
	if (IsBroken())
	{
		NewState = 3;
	}
	else if (LinkedGenerator.IsValid() && CurrentChargeWatts > 0.5f)
	{
		NewState = 1;
	}
	else if (LinkedGenerator.IsValid() && CurrentDischargeWatts > 0.5f)
	{
		NewState = 2;
	}
	if (NewLit == LitSegments && NewState == LampState)
	{
		return; // 档位没翻转不刷材质（手机口径）
	}
	const bool bLowCharge = Charge01 <= 0.25f;
	LitSegments = NewLit;
	LampState = NewState;
	for (int32 SegOrder = 0; SegOrder < SegmentPartIndices.Num(); ++SegOrder)
	{
		const int32 PartIndex = SegmentPartIndices[SegOrder];
		if (!AssemblyParts.IsValidIndex(PartIndex)
			|| !AssemblyTints.IsValidIndex(PartIndex))
		{
			continue;
		}
		const FLinearColor Color = SegOrder < NewLit
			? (bLowCharge ? SegmentLowColor() : SegmentLitColor())
			: SegmentDarkColor();
		UMaterialInstanceDynamic* Tint = AssemblyTints[PartIndex].Get();
		ApplyPlaceholderTint(Tint, AssemblyParts[PartIndex].Get(), Color);
		AssemblyTints[PartIndex] = Tint;
	}
	if (LampMesh && AssemblyTints.IsValidIndex(LampTintIndex))
	{
		const FLinearColor Color = NewState == 3 ? LampBrokenColor()
			: NewState == 1 ? LampChargingColor()
			: NewState == 2 ? LampDischargingColor() : LampIdleColor();
		UMaterialInstanceDynamic* Tint = AssemblyTints[LampTintIndex].Get();
		ApplyPlaceholderTint(Tint, LampMesh, Color);
		AssemblyTints[LampTintIndex] = Tint;
	}
}

void ALDBatteryBank::ApplyPlaceholderTint(UMaterialInstanceDynamic*& Mid,
	UStaticMeshComponent* MeshComp, const FLinearColor& Color)
{
	if (!MeshComp)
	{
		return;
	}
	if (!Mid)
	{
		// 基础形自带 BasicShapeMaterial（Color 参数）；MID 只建
		// 一次缓存复用，后续只改参数（与太阳能板占位色同口径）
		Mid = MeshComp->CreateDynamicMaterialInstance(0);
	}
	if (Mid)
	{
		Mid->SetVectorParameterValue(TEXT("Color"), Color);
		Mid->SetVectorParameterValue(TEXT("BaseColor"), Color);
		Mid->SetVectorParameterValue(TEXT("Tint"), Color);
	}
}

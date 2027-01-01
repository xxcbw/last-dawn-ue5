#include "World/LDIrrigation.h"
#include "Components/BoxComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/StaticMesh.h"
#include "Engine/World.h"
#include "GameFramework/Pawn.h"
#include "Kismet/GameplayStatics.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "Systems/LDSaveSubsystem.h"
#include "TimerManager.h"
#include "World/LDCropPlot.h"
#include "World/LDRainCollector.h"
#include "World/LDWaterPurifier.h"
#include "World/LDWaterTank.h" // 储水罐小数抽水（v43）
#include "World/LDClayPot.h" // 陶罐整份抽水（储水罐之后、净水器之前）

DEFINE_LOG_CATEGORY_STATIC(LogLDIrrigation, Log, All);

const FName ALDIrrigation::BuildPieceId = TEXT("Irrigation");

namespace
{
// 占位拼装色（灰黄低饱和末世色，绝不白膜；FColor 为 sRGB，
// 构造 FLinearColor 时转线性，与太阳能板占位色同口径）。滴灌
// 管罩灰蓝低饱和是水路识别色、压低饱和不做鲜艳网游色；控制柱
// 锈橙标交互点。指示灯颜色是状态信号，见 RefreshVisual。
FLinearColor BaseSlabColor() { return FLinearColor(FColor(96, 88, 74)); }      // 底座灰褐
FLinearColor LegColor() { return FLinearColor(FColor(104, 86, 62)); }          // 塔架旧木
FLinearColor TankColor() { return FLinearColor(FColor(112, 104, 88)); }        // 水箱旧铁皮灰黄
FLinearColor TankLidColor() { return FLinearColor(FColor(128, 96, 68)); }      // 箱盖锈褐
FLinearColor PumpColor() { return FLinearColor(FColor(96, 92, 80)); }          // 水泵灰绿旧漆
FLinearColor PipeColor() { return FLinearColor(FColor(88, 96, 98)); }          // 竖管灰蓝铁管
FLinearColor ManifoldColor() { return FLinearColor(FColor(74, 96, 104)); }     // 滴灌管色罩灰蓝
FLinearColor NozzleColor() { return FLinearColor(FColor(64, 84, 92)); }        // 滴头深灰蓝
FLinearColor ControlPostColor() { return FLinearColor(FColor(150, 98, 58)); } // 控制柱锈橙标交互点
FLinearColor LampIrrigatingColor() { return FLinearColor(FColor(96, 168, 150)); } // 滴灌中蓝绿
FLinearColor LampIdleColor() { return FLinearColor(FColor(92, 90, 82)); }         // 待机/关闭暗灰
FLinearColor LampWarningColor() { return FLinearColor(FColor(196, 150, 84)); }    // 缺水/断电琥珀
FLinearColor LampBrokenColor() { return FLinearColor(FColor(148, 76, 52)); }      // 破损锈红

// 拼装件占位色按部件名取（布局表与本体共用部件名，不另维护
// 一张颜色表防漂移；未知部件名回退底座色不白膜）
FLinearColor PartColor(const FName& PartName)
{
	const FString Name = PartName.ToString();
	if (Name.StartsWith(TEXT("Leg")) || Name == TEXT("ArmPost"))
	{
		return LegColor();
	}
	if (Name == TEXT("TankBody"))
	{
		return TankColor();
	}
	if (Name == TEXT("TankLid"))
	{
		return TankLidColor();
	}
	if (Name == TEXT("PumpBox"))
	{
		return PumpColor();
	}
	if (Name == TEXT("VerticalPipe"))
	{
		return PipeColor();
	}
	if (Name == TEXT("DripManifold"))
	{
		return ManifoldColor();
	}
	if (Name.StartsWith(TEXT("Nozzle")))
	{
		return NozzleColor();
	}
	if (Name == TEXT("ControlPost"))
	{
		return ControlPostColor();
	}
	if (Name == TEXT("Lamp"))
	{
		return LampIdleColor();
	}
	return BaseSlabColor();
}
} // namespace

TArray<FLDItemAmount> ALDIrrigation::BuildCosts()
{
	// 木板做塔架底座、废铁做水箱泵体滴灌管、纤维做软管绑扎
	// 滤布（温室/太阳能板量级，不编造新物品；物品 Id 均已核
	// Systems/LDItemTypes 物品表存在）
	return {
		FLDItemAmount(TEXT("Plank"), 8),
		FLDItemAmount(TEXT("Scrap"), 8),
		FLDItemAmount(TEXT("Fiber"), 4),
	};
}

const TArray<FLDPreviewPartLayout>& ALDIrrigation::GetPlaceholderPartLayouts()
{
	// 本体拼装与 ghost 预览共用同一张表（同太阳能板口径）：
	// 底座走继承 Mesh，其余为拼装件。滴灌臂朝 +X 伸出塔外
	// （臂下三滴头），玩家摆放时朝向菜园一侧；覆盖判定是
	// 半径圆、与臂朝向无关，臂只是视觉识别。尺寸为骨架值，
	// 朝向/尺寸待首次编译真机截图确认。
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
			Result.Add(Layout);
		};
		AddPart(TEXT("BaseSlab"), FVector(0.f, 0.f, 5.f), FVector(150.f, 150.f, 10.f));
		AddPart(TEXT("LegA"), FVector(55.f, 55.f, 70.f), FVector(12.f, 12.f, 130.f));
		AddPart(TEXT("LegB"), FVector(55.f, -55.f, 70.f), FVector(12.f, 12.f, 130.f));
		AddPart(TEXT("LegC"), FVector(-55.f, 55.f, 70.f), FVector(12.f, 12.f, 130.f));
		AddPart(TEXT("LegD"), FVector(-55.f, -55.f, 70.f), FVector(12.f, 12.f, 130.f));
		AddPart(TEXT("TankBody"), FVector(0.f, 0.f, 185.f), FVector(130.f, 130.f, 110.f));
		AddPart(TEXT("TankLid"), FVector(0.f, 0.f, 245.f), FVector(140.f, 140.f, 10.f));
		AddPart(TEXT("PumpBox"), FVector(95.f, -35.f, 30.f), FVector(60.f, 50.f, 60.f));
		AddPart(TEXT("VerticalPipe"), FVector(72.f, -35.f, 115.f), FVector(10.f, 10.f, 150.f));
		AddPart(TEXT("DripManifold"), FVector(160.f, 0.f, 215.f), FVector(220.f, 12.f, 12.f));
		AddPart(TEXT("ArmPost"), FVector(260.f, 0.f, 105.f), FVector(10.f, 10.f, 210.f));
		AddPart(TEXT("NozzleA"), FVector(120.f, 0.f, 200.f), FVector(14.f, 14.f, 26.f));
		AddPart(TEXT("NozzleB"), FVector(190.f, 0.f, 200.f), FVector(14.f, 14.f, 26.f));
		AddPart(TEXT("NozzleC"), FVector(260.f, 0.f, 200.f), FVector(14.f, 14.f, 26.f));
		AddPart(TEXT("ControlPost"), FVector(95.f, 60.f, 60.f), FVector(36.f, 36.f, 120.f));
		AddPart(TEXT("Lamp"), FVector(95.f, 60.f, 128.f), FVector(12.f, 12.f, 12.f));
		return Result;
	}();
	return Layouts;
}

ALDIrrigation::ALDIrrigation()
{
	PrimaryActorTick.bCanEverTick = false; // 手机架构：低频定时器，不开 Tick

	// 旧单资源放置路径造价兜底；正式造价在建造构件表
	// Irrigation 行（BuildCosts）。耐久即 Health，与构件表
	// MaxHealth 220 一致。
	CostResource = TEXT("Plank");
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

	// 按布局表定形拼装组件（BaseSlab 走继承 Mesh 跳过；
	// 顺序与 EnsureAssemblyVisuals 遍历一致，不可只改一处）
	for (const FLDPreviewPartLayout& Layout : GetPlaceholderPartLayouts())
	{
		if (Layout.PartName == FName(TEXT("BaseSlab")))
		{
			continue;
		}
		UStaticMeshComponent* Comp =
			CreateDefaultSubobject<UStaticMeshComponent>(Layout.PartName);
		Comp->SetupAttachment(RootComponent);
		Comp->SetCollisionEnabled(ECollisionEnabled::NoCollision);
		Comp->SetCastShadow(false);
		Comp->SetMobility(EComponentMobility::Movable);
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
	// 罩住塔架+水箱+水泵/控制柱一侧：Visibility 供交互射线、
	// Pawn 防穿塔架；不挡战斗射线（灌溉塔不是掩体，同发电机
	// 口径）。滴灌臂伸出盒外不挡射线，玩家可走进臂下照料作物
	HitBox->InitBoxExtent(FVector(85.f, 85.f, 130.f));
	HitBox->SetRelativeLocation(FVector(10.f, 0.f, 130.f));
	HitBox->SetCollisionEnabled(ECollisionEnabled::QueryOnly);
	HitBox->SetCollisionObjectType(ECC_WorldStatic);
	HitBox->SetCollisionResponseToAllChannels(ECR_Ignore);
	HitBox->SetCollisionResponseToChannel(ECC_Visibility, ECR_Block);
	HitBox->SetCollisionResponseToChannel(ECC_Pawn, ECR_Block);
}

void ALDIrrigation::BeginPlay()
{
	Super::BeginPlay();
	if (IrrigationId.IsNone())
	{
		// 自建件/手工摆放没填 Id：按落点坐标派生（10cm 粒度，
		// 同温室口径，同落点叠放才会撞，见存档结构注释）
		const FVector Loc = GetActorLocation();
		IrrigationId = FName(*FString::Printf(TEXT("Irrigation_Built_%d_%d"),
			FMath::RoundToInt(Loc.X / 10.f), FMath::RoundToInt(Loc.Y / 10.f)));
	}
	EnsureAssemblyVisuals();
	// 立即扫覆盖地块并判定会话（地块 Actor 关卡预置已存在，
	// 与其 BeginPlay 先后无关）；一块没覆盖则 RefreshTimer
	// 停表零轮询，靠交互/开关主动复查（见类注释）。本拍只
	// 判定不滴灌（Evaluate 传 0），首滴等定时器一拍。
	Evaluate(0.f);
}

void ALDIrrigation::EndPlay(const EEndPlayReason::Type EndPlayReason)
{
	bEndingPlay = true;
	GetWorldTimerManager().ClearTimer(IrrigationTimer);
	// 主动注销电力需求退出账面（发电机重新分配，超出部分按
	// 优先级恢复）；先落账清连接，注销回调不再启动任何逻辑
	UnregisterPower();
	Super::EndPlay(EndPlayReason);
}

void ALDIrrigation::OnPowerSupplyChanged(bool bNewPowered)
{
	bPowered = bNewPowered;
	if (bEndingPlay)
	{
		return;
	}
	// 只即时降级报断电（超载/停机/没油时 UI 当场跟上）；
	// 恢复通电的升级由下一拍检查确认水量后报滴灌中，
	// 不在回调里直接补水（防注册回调重入滴灌结算）
	if (!bPowered && bSessionActive && bEnabled && !IsBroken())
	{
		SetState(ELDIrrigationState::NoPower);
	}
}

void ALDIrrigation::OnPowerSourceLost()
{
	// 所连发电机被拆除：清连接，0.2Hz 检查重试找其他台
	LinkedGenerator.Reset();
	bPowered = false;
	if (!bEndingPlay && bSessionActive && bEnabled && !IsBroken())
	{
		SetState(ELDIrrigationState::NoPower);
	}
}

bool ALDIrrigation::Interact(AActor* Interactor)
{
	AActor* Who = Interactor;
	if (!Who)
	{
		Who = UGameplayStatics::GetPlayerPawn(this, 0);
	}
	if (!Who)
	{
		LastInteractFeedback = FText::GetEmpty();
		return false;
	}
	if (FVector::Dist2D(Who->GetActorLocation(), GetActorLocation()) > InteractRange)
	{
		LastInteractFeedback = FText::FromString(TEXT("离灌溉塔太远，走近控制柱再操作"));
		return false;
	}
	if (IsBroken())
	{
		if (OnRepairRequested.IsBound())
		{
			// 修理结果由建造组件 Toast（成功/材料不足），本处
			// 反馈留空防主角分支双 Toast（见头文件委托注释）
			LastInteractFeedback = FText::GetEmpty();
			OnRepairRequested.Broadcast(this, Who);
			return true;
		}
		LastInteractFeedback = FText::FromString(
			TEXT("灌溉塔破损停灌，先修理灌溉塔"));
		RefreshVisual();
		return false;
	}
	// 完好：切换开关。关塔时 SetEnabled 退回水箱整数余水，
	// 退水份数按开关前后水箱整数差报（不另设出参）
	const int32 StoredBefore = FMath::FloorToInt(FMath::Max(StoredWaterUnits, 0.f));
	SetEnabled(!bEnabled);
	if (bEnabled)
	{
		LastInteractFeedback = FText::Format(
			FText::FromString(TEXT("灌溉塔已开启（自动补水，覆盖 {0} 块地，滴灌耗电 {1}W）")),
			FText::AsNumber(CoveredPlotCount),
			FText::AsNumber(FMath::RoundToInt(FMath::Max(PowerDrawWatts, 0.f))));
	}
	else
	{
		const int32 Drained = FMath::Max(StoredBefore
			- FMath::FloorToInt(FMath::Max(StoredWaterUnits, 0.f)), 0);
		LastInteractFeedback = Drained > 0
			? FText::Format(
				FText::FromString(TEXT("灌溉塔已关闭（水箱退回 {0} 份水）")),
				FText::AsNumber(Drained))
			: FText::FromString(TEXT("灌溉塔已关闭"));
	}
	return true;
}

FText ALDIrrigation::GetInteractPrompt() const
{
	const int32 HealthPct = MaxHealth > 0.f
		? FMath::RoundToInt(FMath::Clamp(Health / MaxHealth, 0.f, 1.f) * 100.f)
		: 0;
	if (IsBroken())
	{
		return FText::Format(
			FText::FromString(TEXT("修理灌溉塔（耐久 {0}%，破损停灌）")),
			FText::AsNumber(HealthPct));
	}
	if (!bEnabled)
	{
		return FText::Format(
			FText::FromString(TEXT("开启灌溉塔（覆盖 {0} 块地，滴灌耗电 {1}W）")),
			FText::AsNumber(CoveredPlotCount),
			FText::AsNumber(FMath::RoundToInt(FMath::Max(PowerDrawWatts, 0.f))));
	}
	switch (State)
	{
	case ELDIrrigationState::Irrigating:
		return FText::Format(
			FText::FromString(TEXT("关闭灌溉塔（滴灌中，覆盖 {0} 块地）")),
			FText::AsNumber(CoveredPlotCount));
	case ELDIrrigationState::NoPower:
		return FText::FromString(
			TEXT("关闭灌溉塔（作物缺水但没电：查发电机/超载）"));
	case ELDIrrigationState::NoWater:
		return FText::FromString(
			TEXT("关闭灌溉塔（作物缺水但无水可抽：查雨水收集器/储水罐/陶罐）"));
	case ELDIrrigationState::NoCoverage:
		return FText::FromString(
			TEXT("关闭灌溉塔（附近无种植地块，建在菜园旁）"));
	default:
		return FText::Format(
			FText::FromString(TEXT("关闭灌溉塔（待机，覆盖 {0} 块地）")),
			FText::AsNumber(CoveredPlotCount));
	}
}

void ALDIrrigation::RefreshIrrigationNow()
{
	// 主动复查只判定不滴灌（滴灌量按定时器拍结算，防反复
	// 开关/修理调用刷补水量）；会话启动/状态/并网当场跟上，
	// 首滴等下一拍（<=5 秒）
	Evaluate(0.f);
}

void ALDIrrigation::SetEnabled(bool bNewEnabled)
{
	if (bEnabled == bNewEnabled)
	{
		Evaluate(0.f); // 幂等：状态不变只复查，集成方不用先查
		return;
	}
	bEnabled = bNewEnabled;
	if (!bEnabled)
	{
		EndSession(); // 注销电力需求退出账面
		DrainStoredWater(); // 整数余水退回水源，不囤在塔里
		SetState(ELDIrrigationState::Off);
		RefreshTimer(); // 覆盖地块还在则定时器继续（破损自查）
	}
	else
	{
		Evaluate(0.f); // 立即判定会话/状态，首滴等下一拍
	}
	// 开关进存档（待主线分配版本），标脏合并自动存
	ULDSaveSubsystem::MarkDirty(this);
	if (!bSuppressBroadcast)
	{
		OnToggled.Broadcast(this, bEnabled);
	}
}

int32 ALDIrrigation::DrainStoredWater()
{
	const int32 WholeUnits = FMath::FloorToInt(FMath::Max(StoredWaterUnits, 0.f));
	if (WholeUnits <= 0)
	{
		return 0; // 小数余水不退（同收集器小数进度口径）
	}
	const FVector Center = GetActorLocation();
	const float RadiusSq = FMath::Square(FMath::Max(SupplyRadiusCm, 0.f));
	int32 Returned = 0;
	if (bStoredWaterIsClean)
	{
		// 净水退回半径内最近的净水器内仓（AddCleanUnits 真实
		// 接口，内仓满时只退得进空位，剩余留水箱不吞）
		ALDWaterPurifier* Nearest = nullptr;
		float NearestDistSq = RadiusSq;
		TArray<AActor*> Actors;
		UGameplayStatics::GetAllActorsOfClass(this,
			ALDWaterPurifier::StaticClass(), Actors);
		for (AActor* Actor : Actors)
		{
			ALDWaterPurifier* Purifier = Cast<ALDWaterPurifier>(Actor);
			if (!Purifier || Purifier->IsActorBeingDestroyed())
			{
				continue;
			}
			const float DistSq = FVector::DistSquared2D(
				Purifier->GetActorLocation(), Center);
			if (DistSq <= NearestDistSq)
			{
				NearestDistSq = DistSq;
				Nearest = Purifier;
			}
		}
		if (Nearest)
		{
			Returned = Nearest->AddCleanUnits(WholeUnits);
		}
	}
	else
	{
		// 浑水退回半径内最近的雨水收集器（AddWaterUnits 真实
		// 接口，桶满时只退得进空位，剩余留水箱不吞）
		ALDRainCollector* Nearest = nullptr;
		float NearestDistSq = RadiusSq;
		TArray<AActor*> Actors;
		UGameplayStatics::GetAllActorsOfClass(this,
			ALDRainCollector::StaticClass(), Actors);
		for (AActor* Actor : Actors)
		{
			ALDRainCollector* Collector = Cast<ALDRainCollector>(Actor);
			if (!Collector || Collector->IsActorBeingDestroyed())
			{
				continue;
			}
			const float DistSq = FVector::DistSquared2D(
				Collector->GetActorLocation(), Center);
			if (DistSq <= NearestDistSq)
			{
				NearestDistSq = DistSq;
				Nearest = Collector;
			}
		}
		if (Nearest)
		{
			Returned = FMath::FloorToInt(
				FMath::Max(Nearest->AddWaterUnits(
					static_cast<float>(WholeUnits)), 0.f));
		}
	}
	if (Returned > 0)
	{
		StoredWaterUnits = FMath::Max(
			StoredWaterUnits - static_cast<float>(Returned), 0.f);
		if (StoredWaterUnits <= 0.001f)
		{
			StoredWaterUnits = 0.f;
			bStoredWaterIsClean = false;
		}
	}
	return Returned;
}

float ALDIrrigation::RepairIrrigation(float Amount)
{
	if (Amount <= 0.f || Health >= MaxHealth)
	{
		return 0.f;
	}
	const float Before = Health;
	Health = FMath::Clamp(Health + Amount, 0.f, FMath::Max(MaxHealth, 1.f));
	Evaluate(0.f); // 修回破损线以上立即恢复判定（首滴等下一拍）
	ULDSaveSubsystem::MarkDirty(this);
	return Health - Before;
}

void ALDIrrigation::SyncDurability(float NewDurability, float DurabilityCeiling)
{
	const bool bWasBroken = IsBroken();
	// 上限只升不降：含增益的上限/耐久绝对值抬升 MaxHealth，
	// 不钳回构造上限；非有限入参耐久按 0 处理（同太阳能板口径）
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
	Evaluate(0.f); // 破损跨线停灌/修理恢复当场跟上判定
	if (!bWasBroken && IsBroken() && !bSuppressBroadcast)
	{
		// 建造组件听广播把耐久镜像回建造记录；不在此标脏
		// （读档重生同步残血座也会走到这里，标脏会触发自动
		// 存；承伤路径 DamagePiece 自行标脏，同太阳能板口径）
		OnIrrigationBroken.Broadcast(this);
	}
}

bool ALDIrrigation::IsBroken() const
{
	return MaxHealth > 0.f
		&& Health <= FMath::Clamp(BrokenHealthFraction, 0.f, 1.f) * MaxHealth;
}

bool ALDIrrigation::LinkToGenerator(ALDGenerator* Generator)
{
	if (!Generator || bEndingPlay || !bSessionActive)
	{
		return false; // 无滴灌需求不占账面（恒等口径，见类注释）
	}
	if (LinkedGenerator.Get() == Generator
		&& Generator->IsConsumerRegistered(this))
	{
		return true; // 已连同一台，幂等
	}
	UnregisterPower(); // 先从旧发电机注销（断电回调在此发生）
	// 先落账连接再注册：注册触发的通电回调里查
	// IsLinkedToGenerator 已为 true；注册失败再清账
	LinkedGenerator = Generator;
	if (!Generator->RegisterConsumer(this))
	{
		LinkedGenerator.Reset(); // 超距等：不留假连接
		bPowered = false;
		return false;
	}
	return true;
}

bool ALDIrrigation::TryLinkToNearestGenerator()
{
	if (bEndingPlay || !bSessionActive)
	{
		return false;
	}
	if (ALDGenerator* Current = LinkedGenerator.Get())
	{
		if (Current->IsConsumerRegistered(this))
		{
			return true; // 已并网不换台（防两台之间来回跳账）
		}
		LinkedGenerator.Reset(); // 账面连接已失效，清账重找
		bPowered = false;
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
		return false; // 附近无发电机：0.2Hz 检查重试
	}
	return LinkToGenerator(Nearest);
}

FLDIrrigationSaveData ALDIrrigation::ExportState() const
{
	FLDIrrigationSaveData Data;
	Data.IrrigationId = IrrigationId;
	Data.Location = GetActorLocation();
	Data.Health = Health;
	Data.bEnabled = bEnabled;
	Data.StoredWaterUnits = StoredWaterUnits;
	Data.bStoredWaterIsClean = bStoredWaterIsClean;
	return Data;
}

void ALDIrrigation::ImportState(const FLDIrrigationSaveData& Data)
{
	// IrrigationId 以本座配置/派生为准不被存档覆盖；落点只
	// 校验不传送（自建座位置以建造记录为准，见存档结构注释）
	if (FVector::Dist2D(Data.Location, GetActorLocation()) > 300.f)
	{
		UE_LOG(LogLDIrrigation, Warning,
			TEXT("灌溉塔 %s 存档落点与当前落点偏差过大（存档 %s / 当前 %s），只恢复开关/水箱/耐久不传送"),
			*IrrigationId.ToString(), *Data.Location.ToString(),
			*GetActorLocation().ToString());
	}
	bSuppressBroadcast = true; // 读档不刷 Toast/事件（同探照灯口径）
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
	bEnabled = Data.bEnabled;
	StoredWaterUnits = FMath::Clamp(Data.StoredWaterUnits, 0.f,
		FMath::Max(TankCapacityUnits, 1.f));
	bStoredWaterIsClean = Data.bStoredWaterIsClean && StoredWaterUnits > 0.001f;
	Evaluate(0.f); // 会话/通电不存档，按当刻覆盖与湿度现算
	bSuppressBroadcast = false;
}

void ALDIrrigation::IrrigationCheck()
{
	// 一拍复查覆盖/湿度/破损/水源/并网并结算本拍滴灌量：
	// 建造面板修理、外部伤害打到破损线、作物湿度跌破触发线
	// 都在一拍内跟上（<=5 秒）；覆盖地块变为 0 时
	// RefreshTimer 停表回到零轮询
	Evaluate(FMath::Max(CheckIntervalSeconds, 1.f));
}

void ALDIrrigation::Evaluate(float DripDeltaSeconds)
{
	if (bEndingPlay)
	{
		return;
	}
	// 全图扫地块按水平距离判覆盖（地块数量个位数、5 秒一拍
	// 或事件触发，手机开销可忽略；不做遮挡射线，见类注释）
	TArray<ALDCropPlot*> Covered;
	if (UWorld* World = GetWorld())
	{
		TArray<AActor*> PlotActors;
		UGameplayStatics::GetAllActorsOfClass(World,
			ALDCropPlot::StaticClass(), PlotActors);
		const FVector Center = GetActorLocation();
		for (AActor* Actor : PlotActors)
		{
			ALDCropPlot* Plot = Cast<ALDCropPlot>(Actor);
			if (!Plot || Plot->IsActorBeingDestroyed())
			{
				continue;
			}
			if (FVector::Dist2D(Plot->GetActorLocation(), Center)
				<= FMath::Max(IrrigationRadiusCm, 0.f))
			{
				Covered.Add(Plot);
			}
		}
	}
	CoveredPlotCount = Covered.Num();
	RefreshTimer();

	if (!bEnabled)
	{
		EndSession();
		SetState(ELDIrrigationState::Off);
		return;
	}
	if (IsBroken())
	{
		EndSession(); // 破损停灌并注销电力，不占账面
		SetState(ELDIrrigationState::Broken);
		return;
	}
	if (CoveredPlotCount <= 0)
	{
		EndSession();
		SetState(ELDIrrigationState::NoCoverage);
		return;
	}

	// 覆盖内生长中/成熟作物（空地/枯萎不浇，Water 对其无效）；
	// 触发线与目标线钳制防配表把目标配到触发线以下死循环
	const float Trigger = FMath::Clamp(TriggerMoisture01, 0.f, 1.f);
	const float Target = FMath::Clamp(
		FMath::Max(TargetMoisture01, Trigger), 0.f, 1.f);
	TArray<ALDCropPlot*> Growing;
	bool bAnyThirsty = false;
	bool bAllAtTarget = true;
	for (ALDCropPlot* Plot : Covered)
	{
		const ELDCropStage Stage = Plot->GetStage();
		if (Stage == ELDCropStage::Empty || Stage == ELDCropStage::Withered)
		{
			continue;
		}
		Growing.Add(Plot);
		const float Moisture = Plot->GetMoisture01();
		if (Moisture < Trigger)
		{
			bAnyThirsty = true;
		}
		if (Moisture < Target - 0.001f)
		{
			bAllAtTarget = false;
		}
	}
	if (Growing.IsEmpty())
	{
		EndSession();
		SetState(ELDIrrigationState::Idle);
		return;
	}
	if (!bSessionActive && bAnyThirsty)
	{
		bSessionActive = true; // 启动滴灌会话（本拍起注册需求）
	}
	if (!bSessionActive)
	{
		SetState(ELDIrrigationState::Idle); // 湿度充足，泵停转
		return;
	}
	if (bAllAtTarget)
	{
		EndSession(); // 全部补到目标，停泵注销需求
		SetState(ELDIrrigationState::Idle);
		return;
	}

	// 本拍期望补水量与耗水（主动复查 DripDeltaSeconds=0 只
	// 判定不补水，期望量按一拍估算供缺水/断电状态判定）
	const float StepSeconds = DripDeltaSeconds > 0.f
		? DripDeltaSeconds : FMath::Max(CheckIntervalSeconds, 1.f);
	const float MoistureStep = FMath::Max(DripMoisturePerSecond, 0.f)
		* StepSeconds;
	float TotalMoistureAdd = 0.f;
	for (ALDCropPlot* Plot : Growing)
	{
		const float Moisture = Plot->GetMoisture01();
		if (Moisture < Target)
		{
			TotalMoistureAdd += FMath::Min(MoistureStep, Target - Moisture);
		}
	}
	const float WaterNeeded = TotalMoistureAdd
		* FMath::Max(WaterUnitsPerFullMoisture, 0.f);
	const float WaterAvailable = StoredWaterUnits
		+ GetAvailableSourceUnits();
	if (WaterAvailable <= 0.001f && WaterNeeded > 0.f)
	{
		// 无水可抽：注销电力需求（泵转不了不占账），会话保留
		// 待水源恢复后下一拍自动续灌；不编造水量假装在浇
		UnregisterPower();
		SetState(ELDIrrigationState::NoWater);
		return;
	}

	// 并网注册需求（仅会话中，见类注释恒等口径）；注册成功
	// 不等于通电，超载/停机没油时分配为断电报 NoPower，
	// 需求留在账面等供电恢复回调，不补水不假成功
	if (!LinkedGenerator.IsValid()
		|| !LinkedGenerator->IsConsumerRegistered(this))
	{
		TryLinkToNearestGenerator();
	}
	if (!bPowered)
	{
		SetState(ELDIrrigationState::NoPower);
		return;
	}

	SetState(ELDIrrigationState::Irrigating);
	if (DripDeltaSeconds <= 0.f)
	{
		return; // 主动复查只判定，滴灌量等定时器拍结算
	}

	// 水量不足本拍全量时按比例缩放各块补水量（共享余水，
	// 不先浇满一块饿死其余）；抽水向上取整进水箱后按实耗扣，
	// 余水留水箱（正常流程 <1 份）
	const float Scale = WaterNeeded > 0.001f
		? FMath::Clamp(WaterAvailable / WaterNeeded, 0.f, 1.f) : 1.f;
	RefillTank(WaterNeeded * Scale);
	bool bAllReached = Scale >= 1.f;
	for (ALDCropPlot* Plot : Growing)
	{
		const float Moisture = Plot->GetMoisture01();
		if (Moisture >= Target)
		{
			continue;
		}
		const float Add = FMath::Min(MoistureStep, Target - Moisture) * Scale;
		if (Add > 0.f)
		{
			// Water 真进地块湿度结算并清缺水累计（真实接口）；
			// 每拍每块广播 OnCropWatered，集成方音效监听须
			// 节流（见 Docs/Irrigation.md 未接事项）
			Plot->Water(Add);
		}
		if (Plot->GetMoisture01() < Target - 0.001f)
		{
			bAllReached = false;
		}
	}
	StoredWaterUnits = FMath::Max(
		StoredWaterUnits - WaterNeeded * Scale, 0.f);
	if (StoredWaterUnits <= 0.001f)
	{
		StoredWaterUnits = 0.f;
		bStoredWaterIsClean = false;
	}
	if (bAllReached)
	{
		EndSession(); // 本拍已全部补到目标，立即停泵注销
		SetState(ELDIrrigationState::Idle);
	}
}

void ALDIrrigation::RefreshTimer()
{
	UWorld* World = GetWorld();
	if (!World)
	{
		return;
	}
	FTimerManager& Timers = World->GetTimerManager();
	if (CoveredPlotCount <= 0)
	{
		Timers.ClearTimer(IrrigationTimer); // 空闲停表，见类注释
	}
	else if (!Timers.IsTimerActive(IrrigationTimer))
	{
		const float Interval = FMath::Max(CheckIntervalSeconds, 1.f);
		// 首拍随机错峰：多座灌溉塔不与菜园/温室同帧齐跳
		Timers.SetTimer(IrrigationTimer, this,
			&ALDIrrigation::IrrigationCheck, Interval, /*bLoop=*/true,
			/*FirstDelay=*/FMath::FRandRange(0.1f, Interval));
	}
}

void ALDIrrigation::EndSession()
{
	bSessionActive = false;
	UnregisterPower();
}

void ALDIrrigation::UnregisterPower()
{
	if (ALDGenerator* Generator = LinkedGenerator.Get())
	{
		LinkedGenerator.Reset();
		Generator->UnregisterConsumer(this); // 断电回调清 bPowered
	}
	bPowered = false;
}

void ALDIrrigation::SetState(ELDIrrigationState NewState)
{
	if (State == NewState)
	{
		return;
	}
	State = NewState;
	RefreshVisual();
	if (!bSuppressBroadcast)
	{
		OnStateChanged.Broadcast(this);
	}
}

float ALDIrrigation::GetAvailableSourceUnits() const
{
	// 水箱有余水时只计同类水源（不混浑水/净水，退水对号才
	// 不串账）；水箱空时两类都计（抽水时雨水优先、净水兜底）
	const bool bTankHasWater = StoredWaterUnits > 0.001f;
	const FVector Center = GetActorLocation();
	const float RadiusSq = FMath::Square(FMath::Max(SupplyRadiusCm, 0.f));
	float Total = 0.f;
	if (!bTankHasWater || !bStoredWaterIsClean)
	{
		TArray<AActor*> Actors;
		UGameplayStatics::GetAllActorsOfClass(this,
			ALDRainCollector::StaticClass(), Actors);
		for (AActor* Actor : Actors)
		{
			const ALDRainCollector* Collector = Cast<ALDRainCollector>(Actor);
			if (Collector && !Collector->IsActorBeingDestroyed()
				&& FVector::DistSquared2D(
					Collector->GetActorLocation(), Center) <= RadiusSq)
			{
				Total += static_cast<float>(
					FMath::Max(Collector->GetCollectableUnits(), 0));
			}
		}
	}
	if (!bTankHasWater || bStoredWaterIsClean)
	{
		// 储水罐净水（v43）：只计保留线以上部分（小数
		// 份，灌溉可精确抽走；保留线内是玩家饮水储备
		// 不算可用水源）。无罐/罐内不超保留线时本段加
		// 0，与旧版逐值恒等。
		TArray<AActor*> TankActors;
		UGameplayStatics::GetAllActorsOfClass(this,
			ALDWaterTank::StaticClass(), TankActors);
		for (AActor* Actor : TankActors)
		{
			const ALDWaterTank* Tank = Cast<ALDWaterTank>(Actor);
			if (Tank && !Tank->IsActorBeingDestroyed()
				&& FVector::DistSquared2D(
					Tank->GetActorLocation(), Center) <= RadiusSq)
			{
				Total += FMath::Max(Tank->GetStoredWaterUnits()
					- FMath::Max(WaterTankReserveUnits, 0.f), 0.f);
			}
		}
		// 陶罐净水（整份）：只计可抽量（完好罐保留线以上、
		// 破损罐全量、仅储水态，口径在陶罐侧
		// GetIrrigationDrawableUnits）。无陶罐/无可抽量时
		// 本段加 0，与旧版逐值恒等。
		TArray<AActor*> PotActors;
		UGameplayStatics::GetAllActorsOfClass(this,
			ALDClayPot::StaticClass(), PotActors);
		for (AActor* Actor : PotActors)
		{
			const ALDClayPot* Pot = Cast<ALDClayPot>(Actor);
			if (Pot && !Pot->IsActorBeingDestroyed()
				&& FVector::DistSquared2D(
					Pot->GetActorLocation(), Center) <= RadiusSq)
			{
				Total += static_cast<float>(
					Pot->GetIrrigationDrawableUnits(ClayPotReserveUnits));
			}
		}
		TArray<AActor*> Actors;
		UGameplayStatics::GetAllActorsOfClass(this,
			ALDWaterPurifier::StaticClass(), Actors);
		for (AActor* Actor : Actors)
		{
			const ALDWaterPurifier* Purifier = Cast<ALDWaterPurifier>(Actor);
			if (Purifier && !Purifier->IsActorBeingDestroyed()
				&& FVector::DistSquared2D(
					Purifier->GetActorLocation(), Center) <= RadiusSq)
			{
				Total += static_cast<float>(
					FMath::Max(Purifier->GetCleanUnits(), 0));
			}
		}
	}
	return Total;
}

float ALDIrrigation::RefillTank(float NeededUnits)
{
	// 逐份整数抽水进水箱（水源只有整数接口，见类注释）；
	// 每份重选最近有水水源（多台收集器时先抽最近的）。
	// 循环上界为水箱容量，防配表异常死循环。
	int32 Guard = FMath::CeilToInt(FMath::Max(TankCapacityUnits, 1.f)) + 1;
	while (StoredWaterUnits < NeededUnits
		&& StoredWaterUnits < FMath::Max(TankCapacityUnits, 1.f)
		&& Guard-- > 0)
	{
		const bool bTankHasWater = StoredWaterUnits > 0.001f;
		const FVector Center = GetActorLocation();
		const float RadiusSq = FMath::Square(FMath::Max(SupplyRadiusCm, 0.f));
		int32 Taken = 0;
		bool bTakenClean = false;
		// 雨水收集器优先（浑水浇地足够）；水箱已有净水时跳过
		// 浑水防混账（见 GetAvailableSourceUnits 口径）
		if (!bTankHasWater || !bStoredWaterIsClean)
		{
			ALDRainCollector* Nearest = nullptr;
			float NearestDistSq = RadiusSq;
			TArray<AActor*> Actors;
			UGameplayStatics::GetAllActorsOfClass(this,
				ALDRainCollector::StaticClass(), Actors);
			for (AActor* Actor : Actors)
			{
				ALDRainCollector* Collector = Cast<ALDRainCollector>(Actor);
				if (!Collector || Collector->IsActorBeingDestroyed()
					|| Collector->GetCollectableUnits() < 1)
				{
					continue;
				}
				const float DistSq = FVector::DistSquared2D(
					Collector->GetActorLocation(), Center);
				if (DistSq <= NearestDistSq)
				{
					NearestDistSq = DistSq;
					Nearest = Collector;
				}
			}
			if (Nearest)
			{
				// 真实整数取水接口；广播 OnRainWaterCollected
				// （Interactor 为本塔），集成方须确认不刷 Toast
				Taken = Nearest->TryCollectWater(1, this);
				bTakenClean = false;
			}
		}
		// 储水罐净水次之（v43，Docs/WaterTank.md §5.4
		// 顺序：收集器浑水 > 储水罐净水 > 陶罐净水 >
		// 净水器兜底）：
		// 按本拍还差的量精确抽小数份（不走整数取整+水
		// 箱缓冲、不广播取水事件），但只抽保留线以上部
		// 分、留饮水储备。抽到即补满本拍需求并结束本轮
		// 循环（continue 后 while 条件不成立自然退出；
		// 若多罐合计才够，下一轮先重试浑水再抽下一罐，
		// 顺序不漂移）。无罐/罐内不超保留线时本段不抽、
		// 行为与旧版逐值恒等。水箱已有浑水时跳过净水
		// 防混账（同净水器口径）。
		if (Taken <= 0 && (!bTankHasWater || bStoredWaterIsClean))
		{
			ALDWaterTank* NearestTank = nullptr;
			float NearestTankDistSq = RadiusSq;
			TArray<AActor*> TankActors;
			UGameplayStatics::GetAllActorsOfClass(this,
				ALDWaterTank::StaticClass(), TankActors);
			for (AActor* Actor : TankActors)
			{
				ALDWaterTank* Tank = Cast<ALDWaterTank>(Actor);
				if (!Tank || Tank->IsActorBeingDestroyed()
					|| Tank->GetStoredWaterUnits()
						<= FMath::Max(WaterTankReserveUnits, 0.f) + 0.001f)
				{
					continue;
				}
				const float DistSq = FVector::DistSquared2D(
					Tank->GetActorLocation(), Center);
				if (DistSq <= NearestTankDistSq)
				{
					NearestTankDistSq = DistSq;
					NearestTank = Tank;
				}
			}
			if (NearestTank)
			{
				const float Drawable = FMath::Max(
					NearestTank->GetStoredWaterUnits()
						- FMath::Max(WaterTankReserveUnits, 0.f), 0.f);
				// Want 三重钳：本拍还差量/保留线以上可抽量/
				// 水箱剩余容量，防抽超容量被钳掉吞水
				const float Want = FMath::Min3(
					NeededUnits - StoredWaterUnits, Drawable,
					FMath::Max(TankCapacityUnits, 1.f) - StoredWaterUnits);
				const float Drawn = NearestTank->TryDrawWater(Want);
				if (Drawn > 0.001f)
				{
					if (!bTankHasWater)
					{
						bStoredWaterIsClean = true;
					}
					StoredWaterUnits = FMath::Min(
						StoredWaterUnits + Drawn,
						FMath::Max(TankCapacityUnits, 1.f));
					continue;
				}
			}
		}
		// 陶罐净水（储水罐之后、净水器兜底之前）：小容量
		// 应急水，整份抽 1 份进水箱小数缓冲、按小数实耗扣
		// 水箱，守恒不造水（同雨水/净水器整数源口径）。只
		// 抽储水态（腌制/待取不抽）、完好罐留保留线、破损
		// 罐可抽干抢救，口径全在陶罐侧
		// TryDrawWaterForIrrigation，本处只选最近可抽罐。
		// 水箱剩余容量不足整份时跳过陶罐（防抽入被容量钳
		// 掉吞水；正常流程余水 <1 份、容量 6 份恒够，此为
		// 读档异常值兜底），落到净水器段按旧口径处理。无
		// 陶罐/无可抽量时本段不抽、行为与旧版逐值恒等。
		// 抽水广播 OnWaterTaken（Interactor 为本塔）+ 陶罐
		// 自行刷水位/标脏，监听方按类型过滤防刷 Toast。
		if (Taken <= 0 && (!bTankHasWater || bStoredWaterIsClean)
			&& StoredWaterUnits + 1.f
				<= FMath::Max(TankCapacityUnits, 1.f) + 0.001f)
		{
			ALDClayPot* NearestPot = nullptr;
			float NearestPotDistSq = RadiusSq;
			TArray<AActor*> PotActors;
			UGameplayStatics::GetAllActorsOfClass(this,
				ALDClayPot::StaticClass(), PotActors);
			for (AActor* Actor : PotActors)
			{
				ALDClayPot* Pot = Cast<ALDClayPot>(Actor);
				if (!Pot || Pot->IsActorBeingDestroyed()
					|| Pot->GetIrrigationDrawableUnits(
						ClayPotReserveUnits) < 1)
				{
					continue;
				}
				const float DistSq = FVector::DistSquared2D(
					Pot->GetActorLocation(), Center);
				if (DistSq <= NearestPotDistSq)
				{
					NearestPotDistSq = DistSq;
					NearestPot = Pot;
				}
			}
			if (NearestPot)
			{
				Taken = NearestPot->TryDrawWaterForIrrigation(
					1, ClayPotReserveUnits, this);
				bTakenClean = true;
			}
		}
		// 净水器兜底（雨水/储水罐/陶罐全空或水箱已是净水时）
		if (Taken <= 0 && (!bTankHasWater || bStoredWaterIsClean))
		{
			ALDWaterPurifier* Nearest = nullptr;
			float NearestDistSq = RadiusSq;
			TArray<AActor*> Actors;
			UGameplayStatics::GetAllActorsOfClass(this,
				ALDWaterPurifier::StaticClass(), Actors);
			for (AActor* Actor : Actors)
			{
				ALDWaterPurifier* Purifier = Cast<ALDWaterPurifier>(Actor);
				if (!Purifier || Purifier->IsActorBeingDestroyed()
					|| Purifier->GetCleanUnits() < 1)
				{
					continue;
				}
				const float DistSq = FVector::DistSquared2D(
					Purifier->GetActorLocation(), Center);
				if (DistSq <= NearestDistSq)
				{
					NearestDistSq = DistSq;
					Nearest = Purifier;
				}
			}
			if (Nearest)
			{
				Taken = Nearest->TryTakeCleanWater(1, this);
				bTakenClean = true;
			}
		}
		if (Taken <= 0)
		{
			break; // 水源抽干，余量靠水箱存量缩放滴灌
		}
		if (!bTankHasWater)
		{
			bStoredWaterIsClean = bTakenClean;
		}
		StoredWaterUnits = FMath::Min(
			StoredWaterUnits + static_cast<float>(Taken),
			FMath::Max(TankCapacityUnits, 1.f));
	}
	return StoredWaterUnits;
}

void ALDIrrigation::EnsureAssemblyVisuals()
{
	// 按共享布局表套引擎 Cube+染色（BeginPlay 一次）：底座
	// 走继承 Mesh，其余拼装件顺序与构造期 AssemblyParts
	// 一致。蓝图已给组件指定网格时不覆盖（只补缺失的）。
	// 加载失败静默（灌溉数值照常运转）。
	UStaticMesh* Cube = LoadObject<UStaticMesh>(
		nullptr, TEXT("/Engine/BasicShapes/Cube.Cube"));
	if (!Cube)
	{
		return;
	}
	const TArray<FLDPreviewPartLayout>& Layouts = GetPlaceholderPartLayouts();
	int32 PartIndex = 0;
	for (const FLDPreviewPartLayout& Layout : Layouts)
	{
		if (Layout.PartName == FName(TEXT("BaseSlab")))
		{
			if (Mesh && !Mesh->GetStaticMesh())
			{
				Mesh->SetStaticMesh(Cube);
				Mesh->SetRelativeScale3D(Layout.Scale);
				Mesh->SetRelativeLocation(Layout.Location);
				ApplyPlaceholderTint(BodyTintMaterial, Mesh, BaseSlabColor());
			}
			continue;
		}
		if (!AssemblyParts.IsValidIndex(PartIndex))
		{
			break;
		}
		UStaticMeshComponent* Part = AssemblyParts[PartIndex].Get();
		if (Part && !Part->GetStaticMesh())
		{
			Part->SetStaticMesh(Cube);
			Part->SetRelativeScale3D(Layout.Scale);
			Part->SetRelativeLocation(Layout.Location);
			Part->SetRelativeRotation(Layout.Rotation);
			if (AssemblyTints.IsValidIndex(PartIndex))
			{
				UMaterialInstanceDynamic* Tint =
					AssemblyTints[PartIndex].Get();
				ApplyPlaceholderTint(Tint, Part, PartColor(Layout.PartName));
				AssemblyTints[PartIndex] = Tint;
			}
		}
		++PartIndex;
	}
	RefreshVisual();
}

void ALDIrrigation::RefreshVisual()
{
	// 指示灯状态色（只染本类占位指示灯；正式网格未接管时
	// LampTintIndex 处材质为空、ApplyPlaceholderTint 静默
	// 跳过——但蓝图给指示灯指定网格后此处仍会建 MID 染色，
	// 故先查占位材质是否已由拼装创建，同温室棚顶口径）
	if (!LampMesh || !AssemblyTints.IsValidIndex(LampTintIndex)
		|| !AssemblyTints[LampTintIndex])
	{
		return;
	}
	FLinearColor Color = LampIdleColor();
	switch (State)
	{
	case ELDIrrigationState::Irrigating:
		Color = LampIrrigatingColor();
		break;
	case ELDIrrigationState::NoPower:
	case ELDIrrigationState::NoWater:
		Color = LampWarningColor();
		break;
	case ELDIrrigationState::Broken:
		Color = LampBrokenColor();
		break;
	default:
		Color = LampIdleColor();
		break;
	}
	UMaterialInstanceDynamic* Tint = AssemblyTints[LampTintIndex].Get();
	ApplyPlaceholderTint(Tint, LampMesh, Color);
	AssemblyTints[LampTintIndex] = Tint;
}

void ALDIrrigation::ApplyPlaceholderTint(UMaterialInstanceDynamic*& Mid,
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
		// （与太阳能板占位色同口径）
		Mid->SetVectorParameterValue(TEXT("Color"), Color);
		Mid->SetVectorParameterValue(TEXT("BaseColor"), Color);
		Mid->SetVectorParameterValue(TEXT("Tint"), Color);
	}
}

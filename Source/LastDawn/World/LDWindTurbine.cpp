#include "World/LDWindTurbine.h"
#include "Components/BoxComponent.h"
#include "Components/SceneComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/StaticMesh.h"
#include "Engine/World.h"
#include "GameFramework/Pawn.h"
#include "Kismet/GameplayStatics.h"
#include "LDQualitySettings.h" // 流畅档/热降级转子降频判定
#include "Materials/MaterialInstanceDynamic.h"
#include "Systems/LDSaveSubsystem.h"
#include "TimerManager.h"
#include "World/LDWeatherSystem.h"

DEFINE_LOG_CATEGORY_STATIC(LogLDWindTurbine, Log, All);

const FName ALDWindTurbine::BuildPieceId = TEXT("WindTurbine");

namespace
{
// 占位拼装色（灰黄锈色低饱和末世色，绝不白膜；叶片旧漆白
// 压低饱和、带灰黄脏色，不做崭新风机亮白）。指示灯颜色是
// 状态信号：发电绿、未并网琥珀、关停暗灰、破损锈红。
FLinearColor BasePlateColor() { return FLinearColor(FColor(104, 98, 88)); }   // 灰混凝土底座
FLinearColor TowerColor() { return FLinearColor(FColor(112, 96, 78)); }       // 塔身锈钢管
FLinearColor CollarColor() { return FLinearColor(FColor(84, 72, 58)); }       // 塔箍深锈
FLinearColor NacelleColor() { return FLinearColor(FColor(96, 102, 92)); }     // 机舱灰绿旧漆
FLinearColor BladeColor() { return FLinearColor(FColor(198, 192, 176)); }     // 叶片旧漆灰白
FLinearColor HubColor() { return FLinearColor(FColor(104, 84, 66)); }         // 轮毂锈铁
FLinearColor TailFinColor() { return FLinearColor(FColor(128, 84, 62)); }     // 尾翼锈红旧漆
FLinearColor ControlBoxColor() { return FLinearColor(FColor(86, 88, 78)); }   // 控制盒灰绿旧漆
FLinearColor LampGeneratingColor() { return FLinearColor(FColor(120, 180, 90)); } // 发电绿
FLinearColor LampUnlinkedColor() { return FLinearColor(FColor(196, 150, 84)); }   // 未并网琥珀
FLinearColor LampIdleColor() { return FLinearColor(FColor(92, 90, 82)); }         // 关停暗灰
FLinearColor LampBrokenColor() { return FLinearColor(FColor(148, 76, 52)); }      // 破损锈红
// 功率/并网检查间隔（秒）：0.2Hz，与太阳能板同一拍口径
constexpr float PowerCheckIntervalSeconds = 5.f;
// 转子旋转间隔（秒）：正常 0.1s（10Hz 推进角度，叶片转动
// 平滑）；流畅档/热降级/强制开关时降频 0.25s（步长同步
// 放大、转速不变）。远距直接停表，见 RefreshRotorTimer。
constexpr float RotorIntervalSeconds = 0.1f;
constexpr float RotorReducedIntervalSeconds = 0.25f;
// 转子根（轮毂中心）相对 Actor 原点位置：塔高约 5.3m，
// 叶片半径约 1.8m，最低叶尖离地约 3.5m 不扫人头
const FVector RotorRootLocation(70.f, 0.f, 530.f);
// 是否转子件（挂 RotorRoot 随转，其余拼装件挂 Actor 根）
bool IsRotorPart(const FName& PartName)
{
	return PartName == FName(TEXT("RotorHub"))
		|| PartName == FName(TEXT("BladeA"))
		|| PartName == FName(TEXT("BladeB"))
		|| PartName == FName(TEXT("BladeC"));
}
} // namespace

TArray<FLDItemAmount> ALDWindTurbine::BuildCosts()
{
	// 木板做塔身支撑、废铁做转子叶片/机舱/轴承（金属件占
	// 比最高，是它比太阳能板贵的原因）、纤维绑扎与尾翼蒙
	// 皮。Id 实查物品表：Plank 木板、Scrap 废铁、Fiber
	// 纤维均存在，不编造新物品。
	return {
		FLDItemAmount(TEXT("Plank"), 8),
		FLDItemAmount(TEXT("Scrap"), 10),
		FLDItemAmount(TEXT("Fiber"), 4),
	};
}

const TArray<FLDPreviewPartLayout>& ALDWindTurbine::GetPlaceholderPartLayouts()
{
	// 本体拼装与 ghost 预览共用同一张表（同太阳能板口径）：
	// 底座走继承 Mesh，叶片/轮毂本体挂 RotorRoot 旋转、
	// ghost 按静止姿态拼实形。迎风面朝 +X，塔高约 5.3m、
	// 转子直径约 3.6m。尺寸为骨架值，朝向/尺寸待首次编译
	// 真机截图确认。
	static const TArray<FLDPreviewPartLayout> Layouts = []()
	{
		TArray<FLDPreviewPartLayout> Result;
		auto AddPart = [&Result](const TCHAR* Name, const FVector& Location,
			const FVector& SizeCm, float RollDegrees = 0.f)
		{
			FLDPreviewPartLayout Layout;
			Layout.PartName = FName(Name);
			Layout.Location = Location;
			Layout.Scale = SizeCm / 100.f; // 引擎 Cube 100cm 边长
			Layout.Rotation = FRotator(0.f, 0.f, RollDegrees);
			Result.Add(Layout);
		};
		AddPart(TEXT("BasePlate"), FVector(0.f, 0.f, 6.f), FVector(160.f, 160.f, 12.f));
		// 塔身两段（下粗上细近似锥塔）：12..272 / 272..512
		AddPart(TEXT("TowerLower"), FVector(0.f, 0.f, 142.f), FVector(40.f, 40.f, 260.f));
		AddPart(TEXT("TowerUpper"), FVector(0.f, 0.f, 392.f), FVector(28.f, 28.f, 240.f));
		AddPart(TEXT("CollarMid"), FVector(0.f, 0.f, 272.f), FVector(48.f, 48.f, 12.f));
		AddPart(TEXT("CollarTop"), FVector(0.f, 0.f, 486.f), FVector(36.f, 36.f, 10.f));
		// 机舱沿 X 向：尾在 -X、轮毂在 +X；尾翼在舱尾竖置
		AddPart(TEXT("Nacelle"), FVector(-5.f, 0.f, 530.f), FVector(110.f, 44.f, 44.f));
		AddPart(TEXT("TailFin"), FVector(-88.f, 0.f, 548.f), FVector(56.f, 4.f, 64.f));
		// 转子：轮毂 + 三叶（叶长 170、叶根距轴心约 10，叶尖
		// 半径约 180；三叶绕 X 轴 0/120/240 度均布）
		AddPart(TEXT("RotorHub"), FVector(55.f, 0.f, 530.f), FVector(30.f, 36.f, 36.f));
		AddPart(TEXT("BladeA"), FVector(70.f, 0.f, 625.f), FVector(6.f, 20.f, 170.f), 0.f);
		AddPart(TEXT("BladeB"), FVector(70.f, 82.f, 482.f), FVector(6.f, 20.f, 170.f), 120.f);
		AddPart(TEXT("BladeC"), FVector(70.f, -82.f, 482.f), FVector(6.f, 20.f, 170.f), 240.f);
		// 塔基控制盒（交互点视觉锚）+ 指示灯
		AddPart(TEXT("ControlBox"), FVector(32.f, 0.f, 120.f), FVector(24.f, 44.f, 64.f));
		AddPart(TEXT("Lamp"), FVector(46.f, 16.f, 140.f), FVector(10.f, 10.f, 10.f));
		return Result;
	}();
	return Layouts;
}

ALDWindTurbine::ALDWindTurbine()
{
	PrimaryActorTick.bCanEverTick = false; // 手机架构：低频定时器，不开 Tick

	// 旧单资源放置路径造价兜底；正式造价在建造构件表
	// WindTurbine 行（BuildCosts）。耐久即 Health，与构件表
	// SuggestedMaxHealth 260 一致。
	CostResource = TEXT("Scrap");
	CostAmount = 10;
	MaxHealth = SuggestedMaxHealth;
	Health = MaxHealth;

	// 底座走继承 Mesh：无碰撞不挡路（阻挡靠 HitBox），不投
	// 阴影（默认均衡档阴影预算留给建筑/角色）
	if (Mesh)
	{
		Mesh->SetCollisionEnabled(ECollisionEnabled::NoCollision);
		Mesh->SetCastShadow(false);
	}

	RotorRoot = CreateDefaultSubobject<USceneComponent>(TEXT("RotorRoot"));
	RotorRoot->SetupAttachment(RootComponent);
	RotorRoot->SetRelativeLocation(RotorRootLocation);
	RotorRoot->SetMobility(EComponentMobility::Movable); // 旋转需 Movable

	// 按布局表定形拼装组件（BasePlate 走继承 Mesh 跳过；
	// 叶片/轮毂挂 RotorRoot 且相对位置扣除转子根偏移，
	// 顺序与 EnsureAssemblyVisuals 遍历一致，不可只改一处）
	for (const FLDPreviewPartLayout& Layout : GetPlaceholderPartLayouts())
	{
		if (Layout.PartName == FName(TEXT("BasePlate")))
		{
			if (Mesh)
			{
				Mesh->SetRelativeLocation(Layout.Location);
				Mesh->SetRelativeScale3D(Layout.Scale);
				Mesh->SetRelativeRotation(Layout.Rotation);
			}
			continue;
		}
		UStaticMeshComponent* Comp =
			CreateDefaultSubobject<UStaticMeshComponent>(Layout.PartName);
		if (IsRotorPart(Layout.PartName))
		{
			Comp->SetupAttachment(RotorRoot);
			Comp->SetRelativeLocation(Layout.Location - RotorRootLocation);
		}
		else
		{
			Comp->SetupAttachment(RootComponent);
			Comp->SetRelativeLocation(Layout.Location);
		}
		Comp->SetRelativeScale3D(Layout.Scale);
		Comp->SetRelativeRotation(Layout.Rotation);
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
	// 罩住塔基+控制盒：Visibility 供交互射线、Pawn 防穿塔
	// 基；不挡战斗射线（风机不是掩体，同发电机口径）
	HitBox->InitBoxExtent(FVector(55.f, 55.f, 110.f));
	HitBox->SetRelativeLocation(FVector(0.f, 0.f, 110.f));
	HitBox->SetCollisionEnabled(ECollisionEnabled::QueryOnly);
	HitBox->SetCollisionObjectType(ECC_WorldStatic);
	HitBox->SetCollisionResponseToAllChannels(ECR_Ignore);
	HitBox->SetCollisionResponseToChannel(ECC_Visibility, ECR_Block);
	HitBox->SetCollisionResponseToChannel(ECC_Pawn, ECR_Block);
}

void ALDWindTurbine::BeginPlay()
{
	Super::BeginPlay();
	if (TurbineId.IsNone())
	{
		// 自建件/手工摆放没填 Id：按落点坐标派生（10cm 粒度，
		// 同太阳能板口径，见存档结构注释）
		const FVector Loc = GetActorLocation();
		TurbineId = FName(*FString::Printf(TEXT("WindTurbine_Built_%d_%d"),
			FMath::RoundToInt(Loc.X / 10.f), FMath::RoundToInt(Loc.Y / 10.f)));
	}
	bPowerEnabled = bInitialPowerEnabled;
	EnsureAssemblyVisuals();
	// 先现算出力再并网：注册时发电机读到的就是当刻出力，
	// 不先以 0W 进账再等下一拍纠正（RefreshOutputNow 内含
	// 现算+并网+指示灯+转子定时器复核）
	RefreshOutputNow();
	GetWorldTimerManager().SetTimer(PowerTimer, this,
		&ALDWindTurbine::PowerCheck,
		PowerCheckIntervalSeconds, /*bLoop=*/true);
}

void ALDWindTurbine::EndPlay(const EEndPlayReason::Type EndPlayReason)
{
	bEndingPlay = true;
	GetWorldTimerManager().ClearTimer(PowerTimer);
	GetWorldTimerManager().ClearTimer(RotorTimer);
	CurrentRotorIntervalSeconds = 0.f;
	// 主动注销出力退出电力账（发电机重新分配，超出部分按
	// 优先级断电）；先落账清连接，注销不回调本机
	if (ALDGenerator* Generator = LinkedGenerator.Get())
	{
		LinkedGenerator.Reset();
		Generator->UnregisterSupply(this);
	}
	Super::EndPlay(EndPlayReason);
}

void ALDWindTurbine::OnPowerGridLost()
{
	// 并网的发电机被拆除：清连接，0.2Hz 检查重试找其他台
	LinkedGenerator.Reset();
	RefreshVisual();
}

bool ALDWindTurbine::Interact(AActor* Interactor)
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
				TEXT("风力发电机破损停转，需要修理（修理系统未就绪）"));
			return false; // 无监听不做免费修理（本类不碰背包）
		}
		LastInteractFeedback = FText::FromString(TEXT("正在修理风力发电机…"));
		OnRepairRequested.Broadcast(this, Who);
		return true;
	}
	if (OnWindTurbineInteractRequested.IsBound())
	{
		RefreshOutputNow(); // 分发前现算，提示/摘要不报旧出力
		LastInteractFeedback = GetOutputSummary();
		OnWindTurbineInteractRequested.Broadcast(this, Who);
		return true;
	}
	// 无监听兜底：直接开关（不碰背包，同发电机口径）
	TogglePower();
	LastInteractFeedback = bPowerEnabled
		? FText::FromString(TEXT("风力发电机已开启"))
		: FText::FromString(TEXT("风力发电机已关停"));
	return true;
}

FText ALDWindTurbine::GetInteractPrompt() const
{
	const int32 Durability = FMath::CeilToInt(FMath::Max(Health, 0.f));
	const int32 MaxDurability = FMath::FloorToInt(FMath::Max(MaxHealth, 1.f));
	if (Health <= 0.f)
	{
		return FText::Format(
			FText::FromString(TEXT("修理风力发电机（已损坏停转，耐久 0/{0}）")),
			FText::AsNumber(MaxDurability));
	}
	if (IsBroken())
	{
		return FText::Format(
			FText::FromString(TEXT("修理风力发电机（破损停转不发电，耐久 {0}/{1}）")),
			FText::AsNumber(Durability), FText::AsNumber(MaxDurability));
	}
	if (!bPowerEnabled)
	{
		return FText::Format(
			FText::FromString(TEXT("开启风力发电机（已关停，耐久 {0}/{1}）")),
			FText::AsNumber(Durability), FText::AsNumber(MaxDurability));
	}
	if (!LinkedGenerator.IsValid())
	{
		return FText::Format(
			FText::FromString(TEXT("关闭风力发电机（未并网，出力不进电网，耐久 {0}/{1}）")),
			FText::AsNumber(Durability), FText::AsNumber(MaxDurability));
	}
	return FText::Format(
		FText::FromString(TEXT("关闭风力发电机（发电中 {0}W，已并网，耐久 {1}/{2}）")),
		FText::AsNumber(FMath::RoundToInt(CurrentOutputWatts)),
		FText::AsNumber(Durability), FText::AsNumber(MaxDurability));
}

FText ALDWindTurbine::GetOutputSummary() const
{
	const int32 OutputNow = FMath::RoundToInt(CurrentOutputWatts);
	FString Text;
	if (Health <= 0.f)
	{
		Text = TEXT("风力发电机已损坏，出力 0W（修理后恢复发电）");
	}
	else if (IsBroken())
	{
		Text = TEXT("风力发电机破损停转，出力 0W（修理回过破损线后自动恢复）");
	}
	else if (!bPowerEnabled)
	{
		Text = TEXT("风力发电机已关停，出力 0W");
	}
	else if (!LinkedGenerator.IsValid())
	{
		Text = FString::Printf(
			TEXT("风力发电机出力 %dW，但未并网（附近无发电机，出力不进电网）"),
			OutputNow);
	}
	else
	{
		Text = FString::Printf(TEXT("风力发电机发电中 %dW，已并网供营地电网"),
			OutputNow);
	}
	if (!LastWeatherReason.IsEmpty() && bPowerEnabled && !IsBroken())
	{
		Text += FString::Printf(TEXT("（%s）"), *LastWeatherReason);
	}
	return FText::FromString(Text);
}

FString ALDWindTurbine::GetStatusText() const
{
	return FString::Printf(TEXT("风力发电机：%s，出力 %dW，%s，耐久 %d/%d"),
		bPowerEnabled ? TEXT("开启") : TEXT("关停"),
		FMath::RoundToInt(CurrentOutputWatts),
		LinkedGenerator.IsValid() ? TEXT("已并网") : TEXT("未并网"),
		FMath::CeilToInt(FMath::Max(Health, 0.f)),
		FMath::FloorToInt(FMath::Max(MaxHealth, 1.f)));
}

bool ALDWindTurbine::SetPowerEnabled(bool bNewEnabled)
{
	if (bPowerEnabled == bNewEnabled)
	{
		return true; // 幂等：重复设置同一状态无动作
	}
	bPowerEnabled = bNewEnabled;
	const int32 BroadcastBefore = LastBroadcastWatts;
	RefreshOutputNow(); // 出力立即归零/恢复推账，转子缓停/缓起
	if (LastBroadcastWatts == BroadcastBefore)
	{
		// 出力整数瓦没变（如破损时开关）RefreshOutputNow 未
		// 广播，开关翻转本身也要通知监听方
		LastBroadcastWatts = FMath::RoundToInt(CurrentOutputWatts);
		OnPowerChanged.Broadcast(this, bPowerEnabled, CurrentOutputWatts);
	}
	// 开关是玩家动作，标脏合并自动存（同发电机开关机口径）
	ULDSaveSubsystem::MarkDirty(this);
	return true;
}

bool ALDWindTurbine::TogglePower()
{
	SetPowerEnabled(!bPowerEnabled);
	return bPowerEnabled;
}

void ALDWindTurbine::SetExternalWindMultiplier(float Multiplier)
{
	const float Safe = FMath::IsFinite(Multiplier)
		? FMath::Clamp(Multiplier, 0.f, 2.f) : 1.f;
	if (FMath::IsNearlyEqual(ExternalWindMultiplier, Safe, 0.001f))
	{
		return;
	}
	ExternalWindMultiplier = Safe;
	RefreshOutputNow();
}

bool ALDWindTurbine::IsBroken() const
{
	return Health <= FMath::Max(MaxHealth, 1.f)
		* FMath::Clamp(BrokenHealthFraction, 0.f, 1.f);
}

void ALDWindTurbine::RefreshOutputNow()
{
	if (bEndingPlay)
	{
		return;
	}
	const bool bChanged = RecomputeOutput();
	if (!LinkedGenerator.IsValid())
	{
		TryLinkToNearestGenerator(); // 注册时读当刻出力，一并进账
	}
	else if (bChanged)
	{
		if (ALDGenerator* Generator = LinkedGenerator.Get())
		{
			Generator->RefreshSupply(this);
		}
	}
	RefreshVisual();
	RefreshRotorTimer();
	// 出力整数瓦变化才广播（天气切换/破损停发/修理恢复都
	// 经这里，连续微变不刷屏）
	const int32 WattsNow = FMath::RoundToInt(CurrentOutputWatts);
	if (WattsNow != LastBroadcastWatts)
	{
		LastBroadcastWatts = WattsNow;
		OnPowerChanged.Broadcast(this, bPowerEnabled, CurrentOutputWatts);
	}
}

bool ALDWindTurbine::LinkToGenerator(ALDGenerator* Generator)
{
	if (!Generator || bEndingPlay)
	{
		return false;
	}
	if (LinkedGenerator.Get() == Generator
		&& Generator->IsSupplyRegistered(this))
	{
		Generator->RefreshSupply(this); // 已并同一台：只刷新出力
		return true;
	}
	if (ALDGenerator* OldGenerator = LinkedGenerator.Get())
	{
		LinkedGenerator.Reset();
		OldGenerator->UnregisterSupply(this);
	}
	LinkedGenerator = Generator;
	if (!Generator->RegisterSupply(this))
	{
		LinkedGenerator.Reset(); // 超距等：不留假连接
		return false;
	}
	RefreshVisual();
	return true;
}

bool ALDWindTurbine::TryLinkToNearestGenerator()
{
	if (bEndingPlay)
	{
		return false;
	}
	if (ALDGenerator* Current = LinkedGenerator.Get())
	{
		if (Current->IsSupplyRegistered(this))
		{
			// 已并网不换台（防两台之间来回跳账），但把当刻
			// 出力推一次账（出力未变时 RefreshSupply 内零动作）
			Current->RefreshSupply(this);
			return true;
		}
		LinkedGenerator.Reset(); // 账面连接已失效，清账重找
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

float ALDWindTurbine::RepairWindTurbine(float Amount)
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
	RefreshOutputNow(); // 修回破损线以上出力立即恢复进账、转子缓起
	// 修理动了材料与耐久，标脏合并自动存（同太阳能板口径）
	ULDSaveSubsystem::MarkDirty(this);
	return Health;
}

void ALDWindTurbine::SyncDurability(float NewDurability, float DurabilityCeiling)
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
	RefreshOutputNow(); // 耐久跨破损线出力/转子立即跟上
	if (bWasAlive && Health <= 0.f)
	{
		// 建造组件听广播把耐久镜像回建造记录；不在此标脏
		// （承伤路径自标脏，同太阳能板口径）
		OnWindTurbineBroken.Broadcast(this);
	}
}

FLDWindTurbineSave ALDWindTurbine::ExportSave() const
{
	FLDWindTurbineSave Data;
	Data.TurbineId = TurbineId;
	Data.Location = GetActorLocation();
	Data.Rotation = GetActorRotation();
	Data.Health = Health;
	Data.bPowerEnabled = bPowerEnabled;
	return Data;
}

void ALDWindTurbine::ApplySave(const FLDWindTurbineSave& Data)
{
	// TurbineId 以本机配置/派生为准不被存档覆盖；落点只校验
	// 不传送（自建机位置以建造记录为准，见存档结构注释）
	if (FVector::Dist2D(Data.Location, GetActorLocation()) > 300.f)
	{
		UE_LOG(LogLDWindTurbine, Warning,
			TEXT("风力发电机 %s 存档落点与当前落点偏差过大（存档 %s / 当前 %s），只恢复开关/耐久不传送"),
			*TurbineId.ToString(), *Data.Location.ToString(),
			*GetActorLocation().ToString());
	}
	if (Data.Health >= 0.f)
	{
		// 预置机耐久靠此恢复破损状态；自建机建造记录已同步
		// 同值，重复恢复同值无副作用。上限只升不降防增益被钳
		if (Data.Health > MaxHealth)
		{
			MaxHealth = Data.Health;
		}
		Health = FMath::Clamp(Data.Health, 0.f, FMath::Max(MaxHealth, 1.f));
	}
	bPowerEnabled = Data.bPowerEnabled;
	RefreshOutputNow(); // 出力/并网不存档，按当刻天气现算进账
}

void ALDWindTurbine::PowerCheck()
{
	if (bEndingPlay)
	{
		GetWorldTimerManager().ClearTimer(PowerTimer);
		return;
	}
	RefreshOutputNow();
}

bool ALDWindTurbine::RecomputeOutput()
{
	FString Reason;
	const float WeatherWatts = ComputeWeatherWatts(&Reason);
	float Output = 0.f;
	if (bPowerEnabled && !IsBroken())
	{
		// 破损停发（归零不减半，口径见类注释）；夜里不打折
		Output = FMath::Max(WeatherWatts, 0.f) * ExternalWindMultiplier;
	}
	LastWeatherReason = Reason;
	const bool bChanged = !FMath::IsNearlyEqual(
		CurrentOutputWatts, Output, 0.01f);
	CurrentOutputWatts = Output;
	return bChanged;
}

float ALDWindTurbine::ComputeWeatherWatts(FString* OutReason) const
{
	if (OutReason)
	{
		OutReason->Reset();
	}
	// 天气查表：读天气系统公开口 CurrentWeather（ELDWeather
	// 四档，与太阳能板同一读法、曲线反着来）；无天气系统按
	// 晴天基础风。昼夜不参与——夜里出力与白天同表，这是
	// 风机补太阳能夜间空缺的定位，不读昼夜系统。
	const ALDWeatherSystem* Weather = Cast<ALDWeatherSystem>(
		UGameplayStatics::GetActorOfClass(this,
			ALDWeatherSystem::StaticClass()));
	if (!Weather)
	{
		return FMath::Max(ClearWatts, 0.f);
	}
	switch (Weather->CurrentWeather)
	{
	case ELDWeather::Fog:
		if (OutReason)
		{
			*OutReason = TEXT("雾天起风");
		}
		return FMath::Max(FogWatts, 0.f);
	case ELDWeather::Rain:
		if (OutReason)
		{
			*OutReason = TEXT("雨天大风");
		}
		return FMath::Max(RainWatts, 0.f);
	case ELDWeather::DustStorm:
		if (OutReason)
		{
			*OutReason = TEXT("沙尘暴大风");
		}
		return FMath::Max(DustStormWatts, 0.f);
	default:
		return FMath::Max(ClearWatts, 0.f);
	}
}

float ALDWindTurbine::TargetRotorSpeedDegPerSec() const
{
	if (!bPowerEnabled || IsBroken() || CurrentOutputWatts <= 0.5f)
	{
		return 0.f;
	}
	// 出力映射转速（纯表现）：60W 约 222 度/秒、110W 约
	// 332 度/秒，封顶 360（1 转/秒，再快叶片糊成盘且费电
	// 表现预算）
	return FMath::Min(90.f + CurrentOutputWatts * 2.2f, 360.f);
}

bool ALDWindTurbine::IsPlayerWithinVisualRange() const
{
	const APawn* PlayerPawn = UGameplayStatics::GetPlayerPawn(this, 0);
	if (!PlayerPawn)
	{
		return true; // 无玩家（摆景/调试）叶片照转，功率账不依赖此判定
	}
	return FVector::Dist(PlayerPawn->GetActorLocation(),
		GetActorLocation()) <= FMath::Max(VisualCullDistance, 0.f);
}

void ALDWindTurbine::RefreshRotorTimer()
{
	const bool bWantSpin = !bEndingPlay
		&& (TargetRotorSpeedDegPerSec() > 0.f || RotorSpeedDegPerSec > 2.f)
		&& IsPlayerWithinVisualRange();
	if (!bWantSpin)
	{
		if (GetWorldTimerManager().IsTimerActive(RotorTimer))
		{
			GetWorldTimerManager().ClearTimer(RotorTimer);
		}
		CurrentRotorIntervalSeconds = 0.f;
		if (TargetRotorSpeedDegPerSec() <= 0.f
			&& !IsPlayerWithinVisualRange())
		{
			// 远距且目标停转：转速直接落 0，不留「远处还在
			// 缓停」的假状态（靠近时从静止缓起）
			RotorSpeedDegPerSec = 0.f;
		}
		return;
	}
	// 流畅档/热降级/强制开关降频（静默降级不弹窗，口径同
	// 光源吸引组件的降频判定）
	const bool bReduced = bForceReducedRotorAnimation
		|| ULDQualitySettings::GetCurrentTier() == ELDQualityTier::Smooth
		|| ULDQualitySettings::GetThermalStep() > 0;
	const float DesiredInterval = bReduced
		? RotorReducedIntervalSeconds : RotorIntervalSeconds;
	if (!GetWorldTimerManager().IsTimerActive(RotorTimer)
		|| !FMath::IsNearlyEqual(CurrentRotorIntervalSeconds,
			DesiredInterval, 0.001f))
	{
		CurrentRotorIntervalSeconds = DesiredInterval;
		GetWorldTimerManager().SetTimer(RotorTimer, this,
			&ALDWindTurbine::RotorTick, DesiredInterval,
			/*bLoop=*/true);
	}
}

void ALDWindTurbine::RotorTick()
{
	if (bEndingPlay || CurrentRotorIntervalSeconds <= 0.f)
	{
		GetWorldTimerManager().ClearTimer(RotorTimer);
		CurrentRotorIntervalSeconds = 0.f;
		return;
	}
	const float DeltaSeconds = CurrentRotorIntervalSeconds;
	const float TargetSpeed = TargetRotorSpeedDegPerSec();
	// 缓起缓停：转速向目标插值（关停/破损后滑行停转，不
	// 瞬停；天气切换转速平滑跟上）
	RotorSpeedDegPerSec = FMath::FInterpTo(RotorSpeedDegPerSec,
		TargetSpeed, DeltaSeconds, 1.2f);
	if (TargetSpeed <= 0.f && RotorSpeedDegPerSec < 2.f)
	{
		RotorSpeedDegPerSec = 0.f; // 完全停转，停表零轮询
		GetWorldTimerManager().ClearTimer(RotorTimer);
		CurrentRotorIntervalSeconds = 0.f;
		return;
	}
	RotorAngleDegrees = FMath::Fmod(
		RotorAngleDegrees + RotorSpeedDegPerSec * DeltaSeconds, 360.f);
	if (RotorRoot)
	{
		// 绕 X 轴（Roll）旋转：转子平面为 YZ、迎风面朝 +X
		RotorRoot->SetRelativeRotation(
			FRotator(0.f, 0.f, RotorAngleDegrees));
	}
	if (!IsPlayerWithinVisualRange())
	{
		// 玩家走远：停表只算功率（角度冻结，靠近由 0.2Hz
		// 功率检查拍的 RefreshRotorTimer 重启续转）
		GetWorldTimerManager().ClearTimer(RotorTimer);
		CurrentRotorIntervalSeconds = 0.f;
	}
}

void ALDWindTurbine::EnsureAssemblyVisuals()
{
	UStaticMesh* Cube = LoadObject<UStaticMesh>(
		nullptr, TEXT("/Engine/BasicShapes/Cube.Cube"));
	if (!Cube)
	{
		return; // 基础形载不到静默（数值照常运转，HitBox 仍在）
	}
	// 底座走继承 Mesh：未指定网格时套占位底座（HasMesh 为
	// 真，建造组件不再套通用占位盒）；蓝图正式网格不覆盖
	if (Mesh && !Mesh->GetStaticMesh())
	{
		Mesh->SetStaticMesh(Cube);
		ApplyPlaceholderTint(BodyTintMaterial, Mesh, BasePlateColor());
	}
	// 拼装件按布局表逐件落地+染色（顺序与构造一致，跳过
	// 首件 BasePlate）；蓝图已给组件指定网格时不覆盖
	int32 PartIndex = 0;
	for (const FLDPreviewPartLayout& Layout : GetPlaceholderPartLayouts())
	{
		if (Layout.PartName == FName(TEXT("BasePlate")))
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
			FLinearColor Color = TowerColor();
			if (Layout.PartName == FName(TEXT("CollarMid"))
				|| Layout.PartName == FName(TEXT("CollarTop")))
			{
				Color = CollarColor();
			}
			else if (Layout.PartName == FName(TEXT("Nacelle")))
			{
				Color = NacelleColor();
			}
			else if (Layout.PartName.ToString().StartsWith(TEXT("Blade")))
			{
				Color = BladeColor();
			}
			else if (Layout.PartName == FName(TEXT("RotorHub")))
			{
				Color = HubColor();
			}
			else if (Layout.PartName == FName(TEXT("TailFin")))
			{
				Color = TailFinColor();
			}
			else if (Layout.PartName == FName(TEXT("ControlBox")))
			{
				Color = ControlBoxColor();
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

void ALDWindTurbine::RefreshVisual()
{
	// 发电状态档位：破损锈红 > 发电绿（已并网且出力 >0）>
	// 未并网琥珀（在转但出力不进账）> 关停暗灰。
	int32 NewState = 0;
	if (IsBroken())
	{
		NewState = 3;
	}
	else if (bPowerEnabled && LinkedGenerator.IsValid()
		&& CurrentOutputWatts > 0.5f)
	{
		NewState = 2;
	}
	else if (bPowerEnabled && CurrentOutputWatts > 0.5f)
	{
		NewState = 1;
	}
	if (NewState == LampState)
	{
		return; // 档位没翻转不刷材质（手机口径）
	}
	LampState = NewState;
	if (LampMesh && AssemblyTints.IsValidIndex(LampTintIndex))
	{
		const FLinearColor Color = NewState == 3 ? LampBrokenColor()
			: NewState == 2 ? LampGeneratingColor()
			: NewState == 1 ? LampUnlinkedColor() : LampIdleColor();
		UMaterialInstanceDynamic* Tint = AssemblyTints[LampTintIndex].Get();
		ApplyPlaceholderTint(Tint, LampMesh, Color);
		AssemblyTints[LampTintIndex] = Tint;
	}
}

void ALDWindTurbine::ApplyPlaceholderTint(UMaterialInstanceDynamic*& Mid,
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

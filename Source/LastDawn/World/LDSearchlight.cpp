#include "World/LDSearchlight.h"
#include "Components/BoxComponent.h"
#include "Components/SpotLightComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/StaticMesh.h"
#include "Engine/World.h"
#include "Kismet/GameplayStatics.h"
#include "LDDayNightCycle.h"
#include "LDQualitySettings.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "Systems/LDSaveSubsystem.h"
#include "TimerManager.h"

DEFINE_LOG_CATEGORY_STATIC(LogLDSearchlight, Log, All);

namespace
{
// 占位色（灰黄低饱和末世色，绝不白膜；与 LDElectricFence 同口径）。
// 灯镜/指示灯颜色是状态信号：亮灯暖黄灯镜、通电绿指示灯，
// 灭灯暗灰灯镜、断电暗红指示灯。
FLinearColor BaseColor() { return FLinearColor(FColor(104, 98, 88)); }        // 灰混凝土底座
FLinearColor PoleColor() { return FLinearColor(FColor(110, 84, 64)); }        // 锈铁灯杆
FLinearColor HeadColor() { return FLinearColor(FColor(86, 88, 78)); }         // 灰绿旧漆灯头外壳
FLinearColor LensOnColor() { return FLinearColor(FColor(255, 214, 130)); }    // 亮灯暖黄灯镜
FLinearColor LensOffColor() { return FLinearColor(FColor(92, 90, 82)); }      // 灭灯暗灰灯镜
FLinearColor LampOnColor() { return FLinearColor(FColor(120, 180, 90)); }     // 通电绿灯
FLinearColor LampOffColor() { return FLinearColor(FColor(110, 52, 44)); }     // 断电暗红灯
// 未连发电机时的重连间隔（秒）：0.2Hz 低频扫描，连上即停（同围栏）
constexpr float LinkRetryIntervalSeconds = 5.f;
// 昼夜/画质检查间隔（秒）：0.5Hz，入夜亮灯延迟最多 2 秒可接受，
// 不为照明设备开 Tick（手机架构 Tick 分级口径）
constexpr float DayNightCheckIntervalSeconds = 2.f;
// 灯头中心高度（cm）：灯杆约 2.4m + 灯头，照过围栏（1.8m）上方
constexpr float HeadHeightCm = 265.f;
} // namespace

ALDSearchlight::ALDSearchlight()
{
	PrimaryActorTick.bCanEverTick = false; // 手机架构：昼夜/重连定时器，不开 Tick

	// 旧单资源放置路径造价兜底；正式造价在建造构件表
	// Searchlight 行（已集成，见 Docs/PowerSystem.md：
	// 废铁灯杆灯头+木板底座）。耐久即 Health，与构件表建议
	// MaxHealth 120 一致（低于围栏 180：灯杆细高、更易被打坏）。
	CostResource = TEXT("Scrap");
	CostAmount = 4;
	MaxHealth = 120.f;
	Health = MaxHealth;

	// 底座走继承 Mesh：无碰撞不挡路（阻挡靠 HitBox），不投阴影
	// （默认均衡档阴影预算留给建筑/角色）
	if (Mesh)
	{
		Mesh->SetCollisionEnabled(ECollisionEnabled::NoCollision);
		Mesh->SetCastShadow(false);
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
	PoleMesh = MakeAssemblyMesh(TEXT("PoleMesh"));
	HeadMesh = MakeAssemblyMesh(TEXT("HeadMesh"));
	LensMesh = MakeAssemblyMesh(TEXT("LensMesh"));
	LampMesh = MakeAssemblyMesh(TEXT("LampMesh"));

	SpotLight = CreateDefaultSubobject<USpotLightComponent>(TEXT("SpotLight"));
	SpotLight->SetupAttachment(RootComponent);
	// 灯头处朝 Actor 前方（+X）斜下照：俯角在 BeginPlay 按
	// HeadPitchDegrees 落地（编辑器改属性即生效），构造先给默认值
	SpotLight->SetRelativeLocation(FVector(30.f, 0.f, HeadHeightCm));
	SpotLight->SetRelativeRotation(FRotator(-HeadPitchDegrees, 0.f, 0.f));
	SpotLight->SetMobility(EComponentMobility::Movable); // 切档改光强/射程需 Movable
	SpotLight->SetLightColor(FLinearColor(FColor(255, 224, 168))); // 暖白光，末世篝火同色系
	SpotLight->SetIntensity(0.f); // 默认灭：BeginPlay 判定通电+夜间后才亮
	SpotLight->SetAttenuationRadius(LightRange);
	SpotLight->SetInnerConeAngle(InnerConeAngle);
	SpotLight->SetOuterConeAngle(OuterConeAngle);
	SpotLight->SetCastShadows(false); // 默认均衡档无阴影，极致档由 ApplyQualityToLight 开
	SpotLight->SetVisibility(false);

	HitBox = CreateDefaultSubobject<UBoxComponent>(TEXT("HitBox"));
	HitBox->SetupAttachment(RootComponent);
	// 包住底座+灯杆下段：Visibility 供交互射线、Pawn 防穿灯杆；
	// 不挡战斗射线（探照灯不是掩体，同围栏口径）。高度只到
	// 2.8m 全高会挡玩家头顶移动，故盒高 280cm 罩满灯杆属预期
	// （灯杆本就是实体障碍）。
	HitBox->InitBoxExtent(FVector(45.f, 45.f, 140.f));
	HitBox->SetRelativeLocation(FVector(0.f, 0.f, 140.f));
	HitBox->SetCollisionEnabled(ECollisionEnabled::QueryOnly);
	HitBox->SetCollisionObjectType(ECC_WorldStatic);
	HitBox->SetCollisionResponseToAllChannels(ECR_Ignore);
	HitBox->SetCollisionResponseToChannel(ECC_Visibility, ECR_Block);
	HitBox->SetCollisionResponseToChannel(ECC_Pawn, ECR_Block);
}

void ALDSearchlight::BeginPlay()
{
	Super::BeginPlay();
	if (SearchlightId.IsNone())
	{
		const FVector Loc = GetActorLocation();
		SearchlightId = FName(*FString::Printf(TEXT("Searchlight_Built_%d_%d"),
			FMath::RoundToInt(Loc.X / 10.f), FMath::RoundToInt(Loc.Y / 10.f)));
	}
	EnsureVisuals();
	// 灯头俯角/锥角以编辑器属性为准落地一次（构造值只是默认）
	if (SpotLight)
	{
		SpotLight->SetRelativeRotation(FRotator(-HeadPitchDegrees, 0.f, 0.f));
		SpotLight->SetInnerConeAngle(FMath::Clamp(InnerConeAngle, 0.f, 89.f));
		SpotLight->SetOuterConeAngle(FMath::Clamp(
			FMath::Max(OuterConeAngle, InnerConeAngle), 0.f, 89.f));
	}
	// 先判一次昼夜再注册电力：注册触发的通电回调里 RefreshLampState
	// 需要正确的 bNight，否则白天通电会误亮一瞬（下拍才纠正）
	DayNightCheck();
	// 向最近发电机注册功率占用（损坏状态不注册，见
	// TryLinkToNearestGenerator）；没连上则低频重试（先建探照灯
	// 后建发电机的顺序也能自动接上）
	TryLinkToNearestGenerator();
	RefreshLinkRetryTimer();
	RefreshVisual();
	RefreshLampState();
	GetWorldTimerManager().SetTimer(DayNightTimer, this,
		&ALDSearchlight::DayNightCheck,
		DayNightCheckIntervalSeconds, /*bLoop=*/true);
}

void ALDSearchlight::EndPlay(const EEndPlayReason::Type EndPlayReason)
{
	bEndingPlay = true;
	GetWorldTimerManager().ClearTimer(DayNightTimer);
	GetWorldTimerManager().ClearTimer(LinkRetryTimer);
	// 主动注销电力释放功率（发电机重新分配给其他设备）；先落账
	// bPowered/bLampOn=false，注销触发的断电回调见同状态直接
	// 返回，不在销毁期对外广播
	bPowered = false;
	bLampOn = false;
	if (ALDGenerator* Generator = LinkedGenerator.Get())
	{
		LinkedGenerator.Reset();
		Generator->UnregisterConsumer(this);
	}
	Super::EndPlay(EndPlayReason);
}

bool ALDSearchlight::Interact(AActor* Interactor)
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
		return false;
	}
	if (IsBroken())
	{
		if (!OnRepairRequested.IsBound())
		{
			return false; // 无监听不做免费修理（本类不碰背包）
		}
		OnRepairRequested.Broadcast(this, Who);
		return true;
	}
	ToggleManualOverride();
	return true;
}

FText ALDSearchlight::GetInteractPrompt() const
{
	const int32 Durability = FMath::CeilToInt(FMath::Max(Health, 0.f));
	const int32 MaxDurability = FMath::FloorToInt(FMath::Max(MaxHealth, 1.f));
	if (IsBroken())
	{
		return FText::Format(
			FText::FromString(TEXT("修理探照灯（已损坏，耐久 0/{0}）")),
			FText::AsNumber(MaxDurability));
	}
	if (bLampOn)
	{
		return FText::Format(
			FText::FromString(ManualOverride > 0 && !bNight
				? TEXT("关闭探照灯（手动开启中，耐久 {0}/{1}）")
				: TEXT("关闭探照灯（照亮中，耐久 {0}/{1}）")),
			FText::AsNumber(Durability), FText::AsNumber(MaxDurability));
	}
	if (ManualOverride < 0)
	{
		return FText::Format(
			FText::FromString(TEXT("开启探照灯（已手动关闭，黎明恢复自动，耐久 {0}/{1}）")),
			FText::AsNumber(Durability), FText::AsNumber(MaxDurability));
	}
	if (bPowered)
	{
		// 通电但灯灭且无手动覆盖：只剩白天自动灭一种原因
		return FText::Format(
			FText::FromString(TEXT("开启探照灯（白天自动熄灭，耐久 {0}/{1}）")),
			FText::AsNumber(Durability), FText::AsNumber(MaxDurability));
	}
	if (const ALDGenerator* Generator = LinkedGenerator.Get())
	{
		// 已连发电机但没电：明说原因（优先级最低，超载先断本灯）
		return FText::Format(
			FText::FromString(Generator->GetTotalSupplyWatts() > 0.5f
				? TEXT("探照灯（超载断电，先保防御，耐久 {0}/{1}）")
				: TEXT("探照灯（发电机未启动，耐久 {0}/{1}）")),
			FText::AsNumber(Durability), FText::AsNumber(MaxDurability));
	}
	return FText::Format(
		FText::FromString(TEXT("探照灯（未连接发电机，耐久 {0}/{1}）")),
		FText::AsNumber(Durability), FText::AsNumber(MaxDurability));
}

bool ALDSearchlight::ToggleManualOverride()
{
	if (bLampOn)
	{
		// 白天强制亮时关灯 = 撤销强制开回自动；夜间关灯 = 强制关
		// （当夜不自动亮，黎明复位）。两种情况都不该在白天留下
		// 强制关覆盖，否则会误挡当晚自动亮（黎明复位已过）。
		ManualOverride = bNight ? -1 : 0;
	}
	else
	{
		ManualOverride = 1; // 强制开（没电/损坏时只记意图，灯仍灭）
	}
	RefreshLampState();
	return bLampOn;
}

bool ALDSearchlight::SetManualOverride(bool bOn)
{
	// 显式强制关在白天同样只记当夜意图：黎明复位在夜->昼边沿，
	// 白天设的强制关会挡住当晚自动亮——这是调用方显式要求，
	// 与 Toggle 的防误挡口径不同，蓝图/主线按需选用。
	ManualOverride = bOn ? 1 : -1;
	RefreshLampState();
	return bLampOn;
}

void ALDSearchlight::ClearManualOverride()
{
	ManualOverride = 0;
	RefreshLampState();
}

float ALDSearchlight::RepairSearchlight(float Amount)
{
	if (Amount <= 0.f)
	{
		return Health;
	}
	const bool bWasBroken = IsBroken();
	// 修理上限即抬升后的 MaxHealth；存量 Health 若已超上限
	// （旧路径直写增益耐久）先把上限抬到存量，修理不反扣。
	if (FMath::IsFinite(Health) && Health > MaxHealth)
	{
		MaxHealth = Health;
	}
	Health = FMath::Clamp(Health + Amount, 0.f, FMath::Max(MaxHealth, 1.f));
	if (bWasBroken && !IsBroken())
	{
		// 修好重新注册电力（损坏时已注销释放功率）；能否通电由
		// 发电机分配决定（超载/停机仍断电，不假成功）
		TryLinkToNearestGenerator();
		RefreshLinkRetryTimer();
		RefreshLampState();
	}
	// 修理动了材料与耐久，标脏合并自动存（同围栏口径）
	ULDSaveSubsystem::MarkDirty(this);
	return Health;
}

void ALDSearchlight::SyncDurability(float NewDurability, float DurabilityCeiling)
{
	const bool bWasBroken = IsBroken();
	// 上限只升不降：含增益的上限/耐久绝对值抬升 MaxHealth，
	// 不钳回构造上限；绝对值重复同步幂等，不叠乘。非有限
	// 入参不参与抬升，耐久按 0 处理（同围栏口径）。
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
	if (!bWasBroken && IsBroken())
	{
		HandleBroken(/*bBroadcast=*/false);
	}
	else if (bWasBroken && !IsBroken())
	{
		TryLinkToNearestGenerator();
		RefreshLinkRetryTimer();
		RefreshLampState();
	}
}

void ALDSearchlight::ResetSearchlightState()
{
	bSuppressBroadcast = true;
	ManualOverride = 0;
	MaxHealth = 120.f; // 回构造标准上限，增益不随池复用残留/叠乘
	Health = MaxHealth;
	if (ALDGenerator* Generator = LinkedGenerator.Get())
	{
		LinkedGenerator.Reset();
		Generator->UnregisterConsumer(this);
	}
	bPowered = false;
	TryLinkToNearestGenerator();
	RefreshLinkRetryTimer();
	RefreshVisual();
	RefreshLampState();
	bSuppressBroadcast = false;
}

bool ALDSearchlight::LinkToGenerator(ALDGenerator* Generator)
{
	if (!Generator || IsBroken() || bEndingPlay)
	{
		return false; // 损坏探照灯不占功率，修理后走 TryLink 重新注册
	}
	if (LinkedGenerator.Get() == Generator
		&& Generator->IsConsumerRegistered(this))
	{
		return true; // 已连同一台，幂等
	}
	if (ALDGenerator* OldGenerator = LinkedGenerator.Get())
	{
		LinkedGenerator.Reset();
		OldGenerator->UnregisterConsumer(this); // 断电回调在此发生
	}
	// 先落账连接再注册：注册触发的通电回调里查
	// IsLinkedToGenerator 已为 true；注册失败再清账
	LinkedGenerator = Generator;
	if (!Generator->RegisterConsumer(this))
	{
		LinkedGenerator.Reset();
		RefreshLinkRetryTimer();
		return false; // 超距等原因未连上，不假装
	}
	GetWorldTimerManager().ClearTimer(LinkRetryTimer);
	return true;
}

bool ALDSearchlight::TryLinkToNearestGenerator()
{
	if (IsBroken() || bEndingPlay)
	{
		return false;
	}
	if (ALDGenerator* Current = LinkedGenerator.Get())
	{
		if (Current->IsConsumerRegistered(this))
		{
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
		ALDGenerator* Candidate = Cast<ALDGenerator>(Actor);
		if (!Candidate)
		{
			continue;
		}
		const float DistSq = FVector::DistSquared2D(
			Candidate->GetActorLocation(), GetActorLocation());
		if (DistSq <= NearestDistSq)
		{
			NearestDistSq = DistSq;
			Nearest = Candidate;
		}
	}
	if (!Nearest)
	{
		return false; // 半径内无发电机：保持未连，靠重试/放置钩子
	}
	return LinkToGenerator(Nearest);
}

void ALDSearchlight::OnPowerSupplyChanged(bool bNewPowered)
{
	if (bPowered == bNewPowered)
	{
		return; // 只在真翻转时动作（发电机保证，本地再兜底）
	}
	bPowered = bNewPowered;
	RefreshVisual();
	if (!bSuppressBroadcast)
	{
		OnPowerChanged.Broadcast(this, bPowered);
	}
	RefreshLampState(); // 真开关灯：通电+夜间/强制开才亮，断电立即灭
}

void ALDSearchlight::OnPowerSourceLost()
{
	// 发电机被拆/销毁：清连接并低频重试找其他发电机（本盏也在
	// 销毁中时不启动定时器，见 RefreshLinkRetryTimer 守卫）
	LinkedGenerator.Reset();
	RefreshLinkRetryTimer();
}

FLDSearchlightState ALDSearchlight::ExportState() const
{
	FLDSearchlightState Data;
	Data.SearchlightId = SearchlightId;
	Data.Durability = Health;
	Data.MaxDurability = FMath::IsFinite(MaxHealth) ? MaxHealth : 0.f;
	return Data;
}

void ALDSearchlight::ImportState(const FLDSearchlightState& Data)
{
	// SearchlightId 以本盏配置/派生为准不被存档覆盖；读档恢复不
	// 广播事件（电力注册/注销照常，通电状态由发电机分配决定）
	bSuppressBroadcast = true;
	// 先抬上限再恢复耐久（同围栏 ImportState 口径）：上限取存档
	// MaxDurability 与剩余耐久的较大者、只升不降；电力注册/
	// 注销由 SyncDurability 按损坏状态翻转处理。
	SyncDurability(Data.Durability, Data.MaxDurability);
	RefreshVisual();
	RefreshLampState();
	bSuppressBroadcast = false;
}

void ALDSearchlight::DayNightCheck()
{
	ALDDayNightCycle* DayNight = CachedDayNight.Get();
	if (!DayNight)
	{
		DayNight = Cast<ALDDayNightCycle>(
			UGameplayStatics::GetActorOfClass(this, ALDDayNightCycle::StaticClass()));
		CachedDayNight = DayNight;
	}
	const bool bWasNight = bNight;
	// 读昼夜系统现有接口 IsNight（DawnHour=6/DuskHour=19）；
	// 关卡无昼夜系统时按 bAssumeNightWhenNoDayNight 兜底，
	// 不让设备因缺系统永远不亮/永远亮且无从解释
	bNight = DayNight ? DayNight->IsNight() : bAssumeNightWhenNoDayNight;
	if (bWasNight && !bNight)
	{
		// 黎明边沿（夜->昼）：手动覆盖复位回自动，当夜手动关/
		// 白天强制开都不带到下一夜。睡眠跳时（SkipToDawn）与
		// 读档落白天同样经此边沿复位（最多延迟一拍 2 秒）。
		ManualOverride = 0;
	}
	ApplyQualityToLight(); // 画质档/热降级变化静默跟随（0.5Hz 查足够）
	RefreshLampState();
}

void ALDSearchlight::RefreshLampState()
{
	const bool bWantOn = !IsBroken() && bPowered
		&& (ManualOverride > 0 || (bNight && ManualOverride >= 0));
	if (bLampOn == bWantOn)
	{
		return; // 只在真翻转时开关光源/刷材质/广播
	}
	bLampOn = bWantOn;
	if (SpotLight)
	{
		SpotLight->SetVisibility(bLampOn);
		if (bLampOn)
		{
			ApplyQualityToLight(); // 亮灯前按当前档位落光强/射程/阴影
		}
		else
		{
			SpotLight->SetIntensity(0.f);
			AppliedIntensity = 0.f;
		}
	}
	RefreshVisual();
	if (!bSuppressBroadcast)
	{
		OnLampStateChanged.Broadcast(this, bLampOn);
	}
}

void ALDSearchlight::ApplyQualityToLight()
{
	if (!SpotLight)
	{
		return;
	}
	// 只有手动极致档且未热降级才投影；默认均衡档（约
	// 1920×864~2218×1024 动态、阴影 2048、目标 60 帧不烫）与
	// 流畅档恒无阴影（照 LDCampfire::ApplyQualityToLight 口径）。
	// 流畅档另降光强/射程保帧。切档/热降级由
	// ULDQualitySettings 统一执行，这里只读结果静默跟随。
	const ELDQualityTier Tier = ULDQualitySettings::GetCurrentTier();
	const bool bSmooth = Tier == ELDQualityTier::Smooth;
	const bool bWantShadow = bAllowShadowOnExtreme
		&& Tier == ELDQualityTier::Extreme
		&& ULDQualitySettings::GetThermalStep() == 0;
	const float WantIntensity = bLampOn
		? BaseLightIntensity * (bSmooth
			? FMath::Clamp(SmoothIntensityScale, 0.05f, 1.f) : 1.f)
		: 0.f;
	const float WantRange = LightRange * (bSmooth
		? FMath::Clamp(SmoothRangeScale, 0.05f, 1.f) : 1.f);
	if (!FMath::IsNearlyEqual(AppliedIntensity, WantIntensity, 0.01f))
	{
		AppliedIntensity = WantIntensity;
		SpotLight->SetIntensity(WantIntensity);
	}
	if (!FMath::IsNearlyEqual(AppliedRange, WantRange, 0.01f))
	{
		AppliedRange = WantRange;
		SpotLight->SetAttenuationRadius(WantRange);
	}
	if (bAppliedCastShadow != bWantShadow)
	{
		bAppliedCastShadow = bWantShadow;
		SpotLight->SetCastShadows(bWantShadow);
	}
}

void ALDSearchlight::HandleBroken(bool bBroadcast)
{
	// 注销电力释放 15W 给其他设备（发电机重新分配，可能恢复
	// 此前被超载断电的设备）；注销触发的断电回调会把 bPowered
	// 落账为 false 并经 RefreshLampState 灭灯。
	if (ALDGenerator* Generator = LinkedGenerator.Get())
	{
		LinkedGenerator.Reset();
		Generator->UnregisterConsumer(this);
	}
	bPowered = false;
	RefreshLampState();
	RefreshVisual();
	if (bBroadcast)
	{
		// 损坏是关键状态变化，标脏合并自动存（同围栏口径）
		ULDSaveSubsystem::MarkDirty(this);
		OnSearchlightBroken.Broadcast(this);
	}
}

void ALDSearchlight::LinkRetryCheck()
{
	if (LinkedGenerator.IsValid() || IsBroken() || bEndingPlay)
	{
		GetWorldTimerManager().ClearTimer(LinkRetryTimer);
		return;
	}
	TryLinkToNearestGenerator();
	RefreshLinkRetryTimer();
}

void ALDSearchlight::RefreshLinkRetryTimer()
{
	UWorld* World = GetWorld();
	if (!World || bEndingPlay || IsActorBeingDestroyed())
	{
		return;
	}
	if (bAutoLinkRetry && !LinkedGenerator.IsValid() && !IsBroken())
	{
		if (!World->GetTimerManager().IsTimerActive(LinkRetryTimer))
		{
			World->GetTimerManager().SetTimer(LinkRetryTimer, this,
				&ALDSearchlight::LinkRetryCheck,
				LinkRetryIntervalSeconds, /*bLoop=*/true);
		}
	}
	else
	{
		World->GetTimerManager().ClearTimer(LinkRetryTimer);
	}
}

void ALDSearchlight::EnsureVisuals()
{
	// 底座：继承 Mesh 未指定网格时套混凝土块（约 90x90x12cm）；
	// 蓝图已指定正式网格不覆盖
	if (Mesh && !Mesh->GetStaticMesh())
	{
		if (UStaticMesh* Cube = LoadObject<UStaticMesh>(
			nullptr, TEXT("/Engine/BasicShapes/Cube.Cube")))
		{
			Mesh->SetStaticMesh(Cube);
			Mesh->SetRelativeScale3D(FVector(0.9f, 0.9f, 0.12f));
			Mesh->SetRelativeLocation(FVector(0.f, 0.f, 6.f));
			ApplyPlaceholderTint(BaseTintMaterial, Mesh, BaseColor());
		}
	}
	// 灯杆/灯头/灯镜/指示灯：引擎基础形拼装。蓝图已给组件指定
	// 网格时不覆盖（只补缺失的）；加载失败静默（数值照常运转）。
	UStaticMesh* Cube = LoadObject<UStaticMesh>(
		nullptr, TEXT("/Engine/BasicShapes/Cube.Cube"));
	UStaticMesh* Cylinder = LoadObject<UStaticMesh>(
		nullptr, TEXT("/Engine/BasicShapes/Cylinder.Cylinder"));
	UStaticMesh* Sphere = LoadObject<UStaticMesh>(
		nullptr, TEXT("/Engine/BasicShapes/Sphere.Sphere"));
	if (PoleMesh && !PoleMesh->GetStaticMesh() && Cylinder)
	{
		PoleMesh->SetStaticMesh(Cylinder);
		// 灯杆径约 12cm、高约 240cm，立在底座中心
		PoleMesh->SetRelativeScale3D(FVector(0.12f, 0.12f, 2.4f));
		PoleMesh->SetRelativeLocation(FVector(0.f, 0.f, 132.f));
		ApplyPlaceholderTint(PoleTintMaterial, PoleMesh, PoleColor());
	}
	if (HeadMesh && !HeadMesh->GetStaticMesh() && Cube)
	{
		HeadMesh->SetStaticMesh(Cube);
		// 灯头外壳约 55x42x42cm，随俯角朝前方斜下（与 SpotLight
		// 同俯角，灯镜贴在其前脸，见下）
		HeadMesh->SetRelativeScale3D(FVector(0.55f, 0.42f, 0.42f));
		HeadMesh->SetRelativeLocation(FVector(8.f, 0.f, HeadHeightCm));
		HeadMesh->SetRelativeRotation(FRotator(-HeadPitchDegrees, 0.f, 0.f));
		ApplyPlaceholderTint(HeadTintMaterial, HeadMesh, HeadColor());
	}
	if (LensMesh && !LensMesh->GetStaticMesh() && Cylinder)
	{
		LensMesh->SetStaticMesh(Cylinder);
		// 灯镜：径约 34cm、厚约 4cm 的圆盘贴灯头前脸，轴线沿
		// 光照方向（圆柱轴 Z 转到前方斜下）；颜色由
		// RefreshVisual 按亮灯状态刷。朝向待真机截图校。
		LensMesh->SetRelativeScale3D(FVector(0.34f, 0.34f, 0.04f));
		const float PitchRad = FMath::DegreesToRadians(HeadPitchDegrees);
		LensMesh->SetRelativeLocation(FVector(
			8.f + FMath::Cos(PitchRad) * 29.f, 0.f,
			HeadHeightCm - FMath::Sin(PitchRad) * 29.f));
		LensMesh->SetRelativeRotation(
			FRotator(90.f - HeadPitchDegrees, 0.f, 0.f));
	}
	if (LampMesh && !LampMesh->GetStaticMesh() && Sphere)
	{
		LampMesh->SetStaticMesh(Sphere);
		// 指示灯：灯杆中段小球，径约 10cm（颜色见 RefreshVisual）
		LampMesh->SetRelativeScale3D(FVector(0.1f));
		LampMesh->SetRelativeLocation(FVector(10.f, 0.f, 150.f));
	}
}

void ALDSearchlight::RefreshVisual()
{
	// 灯镜/指示灯是状态信号：亮灯暖黄灯镜、通电绿指示灯，灭灯
	// 暗灰灯镜、断电暗红指示灯。只在状态翻转/读档恢复时调用，
	// 不每拍改材质（手机口径）
	ApplyPlaceholderTint(LensTintMaterial, LensMesh,
		bLampOn ? LensOnColor() : LensOffColor());
	ApplyPlaceholderTint(LampTintMaterial, LampMesh,
		bPowered ? LampOnColor() : LampOffColor());
}

void ALDSearchlight::ApplyPlaceholderTint(UMaterialInstanceDynamic*& Mid,
	UPrimitiveComponent* MeshComp, const FLinearColor& Color)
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

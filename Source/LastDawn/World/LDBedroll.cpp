#include "World/LDBedroll.h"
#include "Combat/LDNightRaidManager.h"
#include "Components/SceneComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/StaticMesh.h"
#include "Engine/World.h"
#include "Kismet/GameplayStatics.h"
#include "LDDayNightCycle.h"
#include "LDInfectedCharacter.h"
#include "LDSurvivalComponent.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "Systems/LDAchievementComponent.h"
#include "Systems/LDSaveSubsystem.h"
#include "World/LDBloodMoonManager.h"

DEFINE_LOG_CATEGORY_STATIC(LogLDBedroll, Log, All);

namespace
{
// 全图共享睡眠记录（多床共用一份，口径同辐射共享值）：
// 最近一次睡眠醒来那天的 DayCount，0 = 从未睡过。
int32 SharedLastSleptDay = 0;

// 黑屏演出进行中标记（全图共享，多床共用）：判定通过且演出
// 起播成功后置位、全黑结算后清；期间任何床铺 Interact 都
// 拒绝，防演出中重复交互重复结算/重复跳时。
bool SharedSleepFadeInProgress = false;

// 占位染色（灰黄低饱和末世色，与工作台占位盒同口径，非白膜）：
// 床垫脏灰布、枕头褪色米灰、毯子暗橄榄。
const FLinearColor MattressColor(0.32f, 0.29f, 0.24f);
const FLinearColor PillowColor(0.55f, 0.50f, 0.42f);
const FLinearColor BlanketColor(0.28f, 0.32f, 0.20f);

void ApplyPlaceholderBox(UStaticMeshComponent* Comp,
	const FVector& Scale, const FVector& Location,
	const FLinearColor& Color)
{
	if (!Comp || Comp->GetStaticMesh())
	{
		return; // 蓝图/关卡已指定正式网格：以其为准，不覆盖
	}
	UStaticMesh* Cube = LoadObject<UStaticMesh>(
		nullptr, TEXT("/Engine/BasicShapes/Cube.Cube"));
	if (!Cube)
	{
		return; // 引擎基础形缺失属打包异常，留空网格不崩
	}
	Comp->SetStaticMesh(Cube);
	Comp->SetRelativeScale3D(Scale); // Cube 边长 100cm
	Comp->SetRelativeLocation(Location);
	if (UMaterialInstanceDynamic* Mid = Comp->CreateDynamicMaterialInstance(0))
	{
		// 动态材质同名参数全写（与 LDWorkbench 占位染色同口径）
		Mid->SetVectorParameterValue(TEXT("Color"), Color);
		Mid->SetVectorParameterValue(TEXT("BaseColor"), Color);
		Mid->SetVectorParameterValue(TEXT("Tint"), Color);
	}
}
} // namespace

ALDBedroll::ALDBedroll()
{
	PrimaryActorTick.bCanEverTick = false; // 手机架构：纯交互驱动，不开 Tick

	Root = CreateDefaultSubobject<USceneComponent>(TEXT("Root"));
	RootComponent = Root;

	MattressMesh = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("MattressMesh"));
	MattressMesh->SetupAttachment(Root);
	// 只供交互射线命中（Visibility 阻挡），不挡玩家移动/不参与物理
	MattressMesh->SetCollisionEnabled(ECollisionEnabled::QueryOnly);
	MattressMesh->SetCollisionObjectType(ECC_WorldStatic);
	MattressMesh->SetCollisionResponseToAllChannels(ECR_Ignore);
	MattressMesh->SetCollisionResponseToChannel(ECC_Visibility, ECR_Block);
	MattressMesh->SetCastShadow(false); // 默认均衡档低开销，烘焙光为主

	PillowMesh = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("PillowMesh"));
	PillowMesh->SetupAttachment(Root);
	PillowMesh->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	PillowMesh->SetCastShadow(false);

	BlanketMesh = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("BlanketMesh"));
	BlanketMesh->SetupAttachment(Root);
	BlanketMesh->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	BlanketMesh->SetCastShadow(false);
}

void ALDBedroll::BeginPlay()
{
	Super::BeginPlay();
	ResolvePlaceholderVisuals();
}

void ALDBedroll::ResolvePlaceholderVisuals()
{
	// 床垫 200×90×18cm 贴地、枕头在床头（-X 端）、毯子盖后半段；
	// 正式网格在蓝图子类/关卡实例指定后自动跳过对应部件。
	ApplyPlaceholderBox(MattressMesh, FVector(2.0f, 0.9f, 0.18f),
		FVector(0.f, 0.f, 9.f), MattressColor);
	ApplyPlaceholderBox(PillowMesh, FVector(0.45f, 0.65f, 0.14f),
		FVector(-72.f, 0.f, 25.f), PillowColor);
	ApplyPlaceholderBox(BlanketMesh, FVector(1.25f, 0.95f, 0.08f),
		FVector(32.f, 0.f, 22.f), BlanketColor);
}

int32 ALDBedroll::NightKeyFor(float TimeOfDay, int32 DayCount)
{
	// 傍晚入睡跨午夜醒来是次日；午夜后入睡醒来仍是当日。
	// DayCount 在午夜递增（昼夜系统口径），故两段夜晚的醒来日
	// 分别为 DayCount+1 与 DayCount，同一夜只对应一个键。
	return TimeOfDay >= ALDDayNightCycle::DuskHour ? DayCount + 1 : DayCount;
}

int32 ALDBedroll::GetLastSleptDay()
{
	return SharedLastSleptDay;
}

FLDSleepSaveData ALDBedroll::ExportSharedState()
{
	FLDSleepSaveData Data;
	Data.LastSleptDay = SharedLastSleptDay;
	return Data;
}

void ALDBedroll::ImportSharedState(const FLDSleepSaveData& Data)
{
	SharedLastSleptDay = FMath::Max(0, Data.LastSleptDay);
}

bool ALDBedroll::HasLivingInfectedNearby() const
{
	// 只在按下交互那一刻全图扫一次（感染者数量级百内，手机可
	// 接受；不开 Tick 轮询）。尸体不算危险：生存组件判存活，
	// 无生存组件的个体按活体保守处理（宁可不让睡不误放）。
	TArray<AActor*> Infected;
	UGameplayStatics::GetAllActorsOfClass(
		this, ALDInfectedCharacter::StaticClass(), Infected);
	const FVector Origin = GetActorLocation();
	for (AActor* Actor : Infected)
	{
		if (!Actor) continue;
		if (FVector::Dist2D(Actor->GetActorLocation(), Origin) > DangerRadius)
		{
			continue;
		}
		const ULDSurvivalComponent* Survival =
			Actor->FindComponentByClass<ULDSurvivalComponent>();
		if (!Survival || Survival->IsAlive())
		{
			return true;
		}
	}
	return false;
}

void ALDBedroll::NotifyMessage(const FString& Text)
{
	UE_LOG(LogLDBedroll, Log, TEXT("%s"), *Text);
	OnSleepMessage.Broadcast(FText::FromString(Text));
}

FText ALDBedroll::GetInteractPrompt() const
{
	const ALDDayNightCycle* DayNight = Cast<ALDDayNightCycle>(
		UGameplayStatics::GetActorOfClass(this, ALDDayNightCycle::StaticClass()));
	if (!DayNight || !DayNight->IsNight())
	{
		return FText::FromString(TEXT("床铺（天亮了，晚上再睡）"));
	}
	if (SharedLastSleptDay >= NightKeyFor(DayNight->TimeOfDay, DayNight->DayCount))
	{
		return FText::FromString(TEXT("床铺（今晚已经睡过了）"));
	}
	return FText::FromString(TEXT("睡觉（睡到黎明）"));
}

bool ALDBedroll::Interact(AActor* Interactor)
{
	if (!Interactor)
	{
		return false;
	}
	if (SharedSleepFadeInProgress)
	{
		// 黑屏演出进行中：拒绝重复交互（结算已挂起等全黑，
		// 再判定会重复跳时/重复恢复）
		NotifyMessage(TEXT("正在入睡……"));
		return false;
	}
	if (FVector::Dist2D(Interactor->GetActorLocation(), GetActorLocation())
		> InteractRange)
	{
		return false; // 距离外静默（射线分支已近距命中才转发到这里）
	}
	ULDSurvivalComponent* Survival =
		Interactor->FindComponentByClass<ULDSurvivalComponent>();
	if (Survival && !Survival->IsAlive())
	{
		return false; // 死亡状态不睡（重生流程接管）
	}
	ALDDayNightCycle* DayNight = Cast<ALDDayNightCycle>(
		UGameplayStatics::GetActorOfClass(this, ALDDayNightCycle::StaticClass()));
	if (!DayNight)
	{
		NotifyMessage(TEXT("现在还不能睡。"));
		return false;
	}
	if (!DayNight->IsNight())
	{
		NotifyMessage(TEXT("天亮了，晚上再睡。"));
		return false;
	}
	const int32 NightKey = NightKeyFor(DayNight->TimeOfDay, DayNight->DayCount);
	if (SharedLastSleptDay >= NightKey)
	{
		NotifyMessage(TEXT("今晚已经睡过了，明晚再休息。"));
		return false;
	}
	if (const ALDNightRaidManager* Raid = Cast<ALDNightRaidManager>(
		UGameplayStatics::GetActorOfClass(this, ALDNightRaidManager::StaticClass())))
	{
		if (Raid->bRaidActive)
		{
			NotifyMessage(TEXT("夜袭还没退，不能睡——先守住营地。"));
			return false;
		}
	}
	// 血月夜拒绝睡眠（v22 集成）：SkipToDawn 跳过血月夜会走
	// 黎明结算，玩家睡一觉白拿存活奖励且躲开整夜尸潮，故血月
	// 进行中直接拒绝并说明放弃奖励/危险。找不到管理器（测试
	// 关卡未摆/GameMode 未生成）不拒绝，睡眠行为与接入前一致；
	// 判定只在按下交互那一刻查一次，无 Tick。
	if (const ALDBloodMoonManager* BloodMoon = Cast<ALDBloodMoonManager>(
		UGameplayStatics::GetActorOfClass(this, ALDBloodMoonManager::StaticClass())))
	{
		if (BloodMoon->IsBloodMoonActive())
		{
			NotifyMessage(TEXT("血月当空，尸潮正盛——今晚不能睡，熬过去才有奖励，睡了等于放弃。"));
			return false;
		}
	}
	if (HasLivingInfectedNearby())
	{
		NotifyMessage(TEXT("附近有感染者游荡，太危险了，不能睡。"));
		return false;
	}

	// 判定全部通过：先请求黑屏演出，起播成功则挂起结算等全黑
	// 回调（玩家看不见 SkipToDawn 时间跳变）；无监听/起播失败
	// （暂停死亡界面/控件不可用等）直接结算兜底，行为不回退。
	if (OnSleepFadeRequested.IsBound())
	{
		bSleepFadePending = true;
		PendingInteractor = Interactor;
		PendingNightKey = NightKey;
		SharedSleepFadeInProgress = true;
		if (OnSleepFadeRequested.Execute(this, Interactor))
		{
			return true; // 结算在 OnSleepFadeBlackReached 执行
		}
		// 起播失败：清挂起状态，走下方直接结算兜底
		bSleepFadePending = false;
		PendingInteractor.Reset();
		PendingNightKey = 0;
		SharedSleepFadeInProgress = false;
	}
	return CompleteSleepSettlement(Interactor, NightKey);
}

void ALDBedroll::OnSleepFadeBlackReached()
{
	if (!bSleepFadePending)
	{
		return; // 无挂起结算（重复回调/已兜底结算）：忽略防重复
	}
	AActor* Interactor = PendingInteractor.Get();
	const int32 NightKey = PendingNightKey;
	bSleepFadePending = false;
	PendingInteractor.Reset();
	PendingNightKey = 0;
	SharedSleepFadeInProgress = false;
	if (!Interactor)
	{
		return; // 交互者已销毁：放弃结算，不跳时不恢复
	}
	CompleteSleepSettlement(Interactor, NightKey);
}

bool ALDBedroll::CompleteSleepSettlement(AActor* Interactor, int32 NightKey)
{
	ALDDayNightCycle* DayNight = Cast<ALDDayNightCycle>(
		UGameplayStatics::GetActorOfClass(this, ALDDayNightCycle::StaticClass()));
	if (!Interactor || !DayNight)
	{
		NotifyMessage(TEXT("现在还不能睡。"));
		return false;
	}
	ULDSurvivalComponent* Survival =
		Interactor->FindComponentByClass<ULDSurvivalComponent>();
	if (Survival && !Survival->IsAlive())
	{
		// 演出期间死亡（暂停/死亡界面 HideImmediately 补发全黑
		// 回调走到这里）：放弃结算，不跳时不恢复不记账，
		// 死亡/重生流程接管
		return false;
	}
	// 跳到黎明：走昼夜系统公开接口，与自然黎明边沿同一套结算
	// （曙光一日/夜袭存活/采集再生），不直接改时刻绕过结算。
	const float HoursSlept = DayNight->SkipToDawn();
	if (HoursSlept <= 0.f)
	{
		// 理论上 IsNight 已保证 >0；跳时失败不结算数值不记账
		NotifyMessage(TEXT("现在还不能睡。"));
		return false;
	}
	SharedLastSleptDay = NightKey;

	// 恢复与代价（实际增减按钳制后差值汇报，不假报满额）
	float Healed = 0.f;
	float FoodSpent = 0.f;
	float WaterSpent = 0.f;
	if (Survival)
	{
		const float HealthBefore = Survival->Health;
		Survival->Heal(Survival->MaxHealth * HealFractionOfMax);
		Healed = Survival->Health - HealthBefore;
		Survival->RestoreStaminaFull();
		Survival->AddBodyTemperature(
			Survival->NeutralBodyTemperature - Survival->BodyTemperature);
		const float FoodBefore = Survival->Food;
		Survival->Eat(-FoodCost); // 负增量钳 0，不致死
		FoodSpent = FoodBefore - Survival->Food;
		const float WaterBefore = Survival->Water;
		Survival->Drink(-WaterCost);
		WaterSpent = WaterBefore - Survival->Water;
	}

	// 首次睡眠成就（TryUnlock 幂等，重复睡不重复弹 Toast）
	if (ULDAchievementComponent* Achievement =
		Interactor->FindComponentByClass<ULDAchievementComponent>())
	{
		Achievement->NotifySlept();
	}
	ULDSaveSubsystem::MarkDirty(this); // LastSleptDay 随自动存落盘

	OnSlept.Broadcast(this);
	NotifyMessage(FString::Printf(
		TEXT("睡了 %.1f 小时，天亮了。生命 +%d，体力回满；饱食 -%d，水分 -%d。"),
		HoursSlept, FMath::RoundToInt(Healed),
		FMath::RoundToInt(FoodSpent), FMath::RoundToInt(WaterSpent)));
	return true;
}

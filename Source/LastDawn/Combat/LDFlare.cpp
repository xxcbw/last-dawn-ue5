#include "Combat/LDFlare.h"
#include "Audio/LDAudioManager.h"
#include "Components/AudioComponent.h"
#include "Components/PointLightComponent.h"
#include "Components/SceneComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/StaticMesh.h"
#include "Engine/World.h"
#include "GameFramework/Pawn.h"
#include "Kismet/GameplayStatics.h"
#include "LDDayNightCycle.h"
#include "LDInfectedAIController.h"
#include "LDInfectedCharacter.h"
#include "LDObjectPool.h"
#include "LDQualitySettings.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "Materials/MaterialInterface.h"
#include "Sound/SoundBase.h"

namespace
{
	// 末世灰黄染色（占位非白膜）：锈铁弹体/灰黄伞面 + 篝火暖橙
	// 发光芯，不用鲜艳网游色。BasicShapeMaterial 颜色参数名
	// Color，BaseColor/Tint 一并写，母材质换名也生效
	// （同 ALDThrowable 口径）。
	void TintPiece(UMaterialInstanceDynamic* Mid, const FLinearColor& Color,
		const FLinearColor& Emissive = FLinearColor::Black)
	{
		if (!Mid) return;
		Mid->SetVectorParameterValue(TEXT("Color"), Color);
		Mid->SetVectorParameterValue(TEXT("BaseColor"), Color);
		Mid->SetVectorParameterValue(TEXT("Tint"), Color);
		Mid->SetVectorParameterValue(TEXT("EmissiveColor"), Emissive);
	}
}

UStaticMeshComponent* ALDFlare::MakePiece(USceneComponent* Root, const TCHAR* Name)
{
	UStaticMeshComponent* Piece = CreateDefaultSubobject<UStaticMeshComponent>(Name);
	Piece->SetupAttachment(Root);
	Piece->SetCollisionEnabled(ECollisionEnabled::NoCollision); // 命中全靠线段 Trace
	Piece->SetCastShadow(false); // 表现件永不投影（极致档只光源投影）
	Piece->SetVisibility(false);
	return Piece;
}

ALDFlare::ALDFlare()
{
	// 无常驻 Tick：全程定时器步进（上升 30Hz / 缓降落地 10Hz），
	// 池中零 Tick 零定时器。bCanEverTick=false 时对象池
	// Acquire 的 SetActorTickEnabled(true) 也不会点亮 Tick。
	PrimaryActorTick.bCanEverTick = false;
	PrimaryActorTick.bStartWithTickEnabled = false;

	USceneComponent* Root = CreateDefaultSubobject<USceneComponent>(TEXT("Root"));
	RootComponent = Root;

	BodyMesh = MakePiece(Root, TEXT("BodyMesh"));
	GlowMesh = MakePiece(Root, TEXT("GlowMesh"));
	CanopyMesh = MakePiece(Root, TEXT("CanopyMesh"));
	CordMesh = MakePiece(Root, TEXT("CordMesh"));

	FlareLight = CreateDefaultSubobject<UPointLightComponent>(TEXT("FlareLight"));
	FlareLight->SetupAttachment(Root);
	FlareLight->SetMobility(EComponentMobility::Movable); // 闪烁/衰减改强度需 Movable
	FlareLight->SetLightColor(FLinearColor(FColor(255, 140, 55))); // 篝火暖橙
	FlareLight->SetCastShadows(false); // 默认均衡档无阴影，极致档由 RefreshLight 开
	FlareLight->SetVisibility(false);

	// 燃烧循环音：挂 Root 随弹体走（缓降/落地位置即声源），
	// 不自启、不带 Attenuation 资产（距离衰减 StepTick 手算，
	// 与管理器手动衰减口径一致，防双衰减）。资产约定路径
	// Ambient/（导入默认开 Looping）；未导入时开伞静默。
	BurnAudio = CreateDefaultSubobject<UAudioComponent>(TEXT("BurnAudio"));
	BurnAudio->SetupAttachment(Root);
	BurnAudio->bAutoActivate = false;
	BurnAudio->SetVolumeMultiplier(0.f);
	BurnLoopSound = TSoftObjectPtr<USoundBase>(FSoftObjectPath(
		TEXT("/Game/Audio/Ambient/SC_FlareBurnLoop.SC_FlareBurnLoop")));
}

ALDFlare* ALDFlare::LaunchFlare(UObject* WorldContextObject,
	const FVector& StartLocation, const FVector& Direction,
	float InitialSpeed, AActor* InLauncher, ALDObjectPool* InPool)
{
	UWorld* World = WorldContextObject ? WorldContextObject->GetWorld() : nullptr;
	if (!World || Direction.IsNearlyZero())
	{
		return nullptr; // 无世界/无方向不发射，调用方据此不扣物
	}
	const FTransform SpawnTransform(FRotator::ZeroRotator, StartLocation);
	ALDFlare* Flare = nullptr;
	if (InPool)
	{
		Flare = Cast<ALDFlare>(InPool->Acquire(
			ALDFlare::StaticClass(), SpawnTransform));
	}
	else
	{
		Flare = World->SpawnActor<ALDFlare>(
			ALDFlare::StaticClass(), SpawnTransform);
	}
	if (!Flare)
	{
		return nullptr;
	}
	Flare->BeginLaunch(Direction, InitialSpeed, InLauncher, InPool);
	return Flare;
}

void ALDFlare::BeginLaunch(const FVector& Direction, float InitialSpeed,
	AActor* InLauncher, ALDObjectPool* InPool)
{
	// 池复用兜底：上一轮定时器若异常残留先清掉，防双拍推进；
	// 燃烧循环音同理先注销停播（上升段不播，开伞才登记）
	if (GetWorld())
	{
		GetWorldTimerManager().ClearTimer(StepTimer);
	}
	UnregisterBurnAudio(false);
	ObjectPool = InPool;
	Launcher = InLauncher;
	SetOwner(InLauncher);
	LaunchLocation = GetActorLocation();
	AgeSeconds = 0.f;
	DescentPhaseSeconds = 0.f;
	HorizontalDrift = FVector::ZeroVector;
	AttractCooldownSeconds = 0.f; // 开伞后第一拍即引怪
	AppliedRange = -1.f;
	bAppliedCastShadow = false;
	bNight = QueryIsNight();
	DayScaleCurrent = bNight ? 1.f : Config.DayIntensityScale;

	FVector Dir = Direction.GetSafeNormal();
	if (Dir.IsNearlyZero())
	{
		Dir = GetActorForwardVector(); // 零方向兜底（静态口已拦截）
	}
	const float Speed = (InitialSpeed > 0.f)
		? FMath::Clamp(InitialSpeed, 300.f, 5000.f)
		: FMath::Max(Config.DefaultInitialSpeed, 1.f);
	Velocity = Dir * Speed;

	// 摆动轴：水平面内垂直于初始水平方向；近竖直发射时
	// 叉乘退化，取世界 Y 轴保证摆动方向稳定
	const FVector HorizontalDir(Dir.X, Dir.Y, 0.f);
	SwayAxis = HorizontalDir.IsNearlyZero()
		? FVector::RightVector
		: FVector::CrossProduct(FVector::UpVector,
			HorizontalDir.GetSafeNormal()).GetSafeNormal();

	State = ELDFlareState::Rising;
	SetActorRotation(FRotator::ZeroRotator);
	SetActorTickEnabled(false); // 池 Acquire 会打开 Tick，这里关回
	EnsureVisuals();
	SetAllVisible(true);
	if (CanopyMesh) CanopyMesh->SetVisibility(false); // 上升段未开伞
	if (CordMesh) CordMesh->SetVisibility(false);
	if (FlareLight) FlareLight->SetVisibility(true);
	RefreshLight();
	OnFlareLaunched.Broadcast(this);
	if (State == ELDFlareState::Idle)
	{
		return; // 监听方在回调里已 ExtinguishNow 回收，不再挂定时器
	}

	// 上升段 30Hz 步进（约 2 秒防高速跳步），开伞时换 10Hz
	GetWorldTimerManager().SetTimer(StepTimer, this, &ALDFlare::StepTick,
		RiseStepInterval, /*bLoop=*/true);
}

float ALDFlare::GetRemainingSeconds() const
{
	if (State == ELDFlareState::Idle)
	{
		return 0.f;
	}
	return FMath::Max(Config.BurnDurationSeconds - AgeSeconds, 0.f);
}

void ALDFlare::ExtinguishNow()
{
	if (State == ELDFlareState::Idle)
	{
		return;
	}
	FinishToPool();
}

void ALDFlare::StepTick()
{
	if (State == ELDFlareState::Idle || !GetWorld())
	{
		return;
	}
	const float Dt = (State == ELDFlareState::Rising)
		? RiseStepInterval : DescentStepInterval;
	AgeSeconds += Dt;

	// 寿命到时熄灭回收（45 秒自发射起算，含落地续烧）
	if (AgeSeconds >= Config.BurnDurationSeconds)
	{
		FinishToPool();
		return;
	}

	if (State == ELDFlareState::Rising)
	{
		// 抛物线积分：全量重力，不用物理模拟（同投掷物口径）
		Velocity.Z -= 980.f * Config.GravityScale * Dt;
		if (Velocity.Z <= Config.DeployVelocityZ
			|| AgeSeconds >= Config.MaxRiseSeconds)
		{
			DeployParachute();
		}
	}
	else if (State == ELDFlareState::Descending)
	{
		DescentPhaseSeconds += Dt;
		// 缓降：垂直速度向稳态慢落收敛（开伞瞬间不急停），
		// 水平前冲指数衰减后只剩正弦摆动漂移
		const float Blend = FMath::Clamp(Dt * 2.5f, 0.f, 1.f);
		Velocity.Z = FMath::Lerp(Velocity.Z,
			-FMath::Max(Config.DescentSpeed, 1.f), Blend);
		const float Damp = FMath::Exp(-Config.HorizontalDamping * Dt);
		HorizontalDrift *= Damp;
		const float SwayPhase = DescentPhaseSeconds
			* 2.f * PI / FMath::Max(Config.SwayPeriodSeconds, 0.1f);
		const FVector SwayVelocity = SwayAxis
			* (FMath::Cos(SwayPhase) * Config.SwaySpeed);
		Velocity.X = HorizontalDrift.X + SwayVelocity.X;
		Velocity.Y = HorizontalDrift.Y + SwayVelocity.Y;
		// 本体钟摆倾斜（绕摆动轴的水平垂线摆，伞在上弹在下）
		const float Tilt = FMath::Sin(SwayPhase) * Config.SwayTiltDegrees;
		SetActorRotation(FRotator(
			Tilt * SwayAxis.Y, 0.f, -Tilt * SwayAxis.X));
	}
	// Landed：位置不动，同拍只做闪烁/寿命/引怪

	if (State == ELDFlareState::Rising || State == ELDFlareState::Descending)
	{
		// 线段扫掠本拍位移整段：不穿墙/不穿屋顶。只扫
		// Visibility（照明弹不该被感染者身体挡停，零伤害
		// 也不结算命中）；发射者本人忽略防出手自撞。
		const FVector Start = GetActorLocation();
		const FVector End = Start + Velocity * Dt;
		FHitResult Hit;
		FCollisionQueryParams Params;
		Params.AddIgnoredActor(this);
		if (AActor* LauncherActor = Launcher.Get())
		{
			Params.AddIgnoredActor(LauncherActor);
		}
		if (GetWorld()->LineTraceSingleByChannel(
			Hit, Start, End, ECC_Visibility, Params))
		{
			if (Hit.ImpactNormal.Z > 0.35f)
			{
				// 地面/屋顶/台面：落地（或屋顶）续烧
				LandOnGround(Hit.ImpactPoint);
			}
			else if (Hit.ImpactNormal.Z < -0.35f)
			{
				// 撞天花板/桥底：停在撞点下方立即开伞缓降，
				// 不卡进几何、不凌空熄灭
				SetActorLocation(Hit.ImpactPoint
					+ Hit.ImpactNormal * 10.f);
				Velocity.Z = FMath::Min(Velocity.Z, 0.f);
				if (State == ELDFlareState::Rising)
				{
					DeployParachute();
				}
			}
			else
			{
				// 撞墙：沿法线推出并消掉朝墙的水平速度分量，
				// 继续缓降贴墙滑下（上升段撞墙同样转缓降）
				SetActorLocation(Hit.ImpactPoint
					+ Hit.ImpactNormal * 10.f);
				const float IntoWall = FVector::DotProduct(
					FVector(Velocity.X, Velocity.Y, 0.f),
					Hit.ImpactNormal);
				if (IntoWall < 0.f)
				{
					Velocity.X -= Hit.ImpactNormal.X * IntoWall;
					Velocity.Y -= Hit.ImpactNormal.Y * IntoWall;
					// 同步回前冲残量，防下一拍摆动合成把
					// 朝墙速度加回来反复撞墙
					HorizontalDrift = FVector(Velocity.X, Velocity.Y, 0.f);
				}
				if (State == ELDFlareState::Rising)
				{
					DeployParachute();
				}
			}
		}
		else
		{
			SetActorLocation(End);
		}
	}

	// 引怪节拍：开伞后才开始（上升段光点未定型不引），
	// 熄灭衰减期停引（光已弱，最后一拍自然过期）
	if (State == ELDFlareState::Descending || State == ELDFlareState::Landed)
	{
		AttractCooldownSeconds -= Dt;
		if (AttractCooldownSeconds <= 0.f
			&& GetRemainingSeconds() > Config.FadeOutSeconds)
		{
			AttractCooldownSeconds =
				FMath::Max(Config.AttractIntervalSeconds, 0.5f);
			AttractPulse();
		}
	}

	RefreshLight();
	// 燃烧循环音音量/排名（10Hz 同拍，不加 Tick/定时器；
	// 上升段未登记时函数内直接返回）
	UpdateBurnAudio(Dt);
}

void ALDFlare::DeployParachute()
{
	if (State != ELDFlareState::Rising)
	{
		return;
	}
	State = ELDFlareState::Descending;
	DescentPhaseSeconds = 0.f;
	HorizontalDrift = FVector(Velocity.X, Velocity.Y, 0.f);
	AttractCooldownSeconds = 0.f; // 下一拍立即引怪
	if (CanopyMesh) CanopyMesh->SetVisibility(true);
	if (CordMesh) CordMesh->SetVisibility(true);
	// 开伞即起燃烧循环音（与开伞一次性嘶声衔接：Deploy 资产
	// 尾部嘶声衰减、循环淡入接上，见 Docs/Flare.md）
	RegisterBurnAudio();
	OnFlareDeployed.Broadcast(this);
	if (State == ELDFlareState::Idle)
	{
		return; // 监听方在回调里已回收，防给池中 Actor 挂定时器
	}
	// 换 10Hz 步进：缓降慢速 10Hz 足够，省移动端负载
	GetWorldTimerManager().SetTimer(StepTimer, this, &ALDFlare::StepTick,
		DescentStepInterval, /*bLoop=*/true);
}

void ALDFlare::LandOnGround(const FVector& HitPoint)
{
	State = ELDFlareState::Landed;
	Velocity = FVector::ZeroVector;
	HorizontalDrift = FVector::ZeroVector;
	// 弹体躺倒在地面上续烧（抬高半个弹长防陷进地面），
	// 伞面塌下隐藏，只剩发光芯 + 点光
	SetActorLocation(HitPoint + FVector(0.f, 0.f, 8.f));
	SetActorRotation(FRotator(0.f, GetActorRotation().Yaw, 78.f));
	if (CanopyMesh) CanopyMesh->SetVisibility(false);
	if (CordMesh) CordMesh->SetVisibility(false);
	// 上升段直接落地（向下打、未开伞）同样起燃烧循环音；
	// 已开伞登记过的重复调用无动作
	RegisterBurnAudio();
	// 上升段直接落地（向下打）时定时器还是 30Hz，统一降 10Hz
	GetWorldTimerManager().SetTimer(StepTimer, this, &ALDFlare::StepTick,
		DescentStepInterval, /*bLoop=*/true);
}

bool ALDFlare::QueryIsNight() const
{
	if (!CachedDayNight.IsValid())
	{
		CachedDayNight = Cast<ALDDayNightCycle>(
			UGameplayStatics::GetActorOfClass(
				this, ALDDayNightCycle::StaticClass()));
	}
	if (const ALDDayNightCycle* DayNight = CachedDayNight.Get())
	{
		return DayNight->IsNight();
	}
	return Config.bAssumeNightWhenNoDayNight;
}

void ALDFlare::AttractPulse()
{
	// 引怪目标：照明弹正下方地面点（感染者能走到的位置，
	// 不是空中弹体本身）。每拍一次向下追踪（3 秒一次，
	// 便宜）；追踪失败（弹在深坑/无地面上方）兜底用发射点
	// 高度近似地面层。
	bNight = QueryIsNight();
	const float Radius = bNight
		? Config.AttractRadiusNight : Config.AttractRadiusDay;
	if (Radius <= 0.f || !GetWorld())
	{
		return;
	}
	const FVector FlareLocation = GetActorLocation();
	FVector AttractPoint(FlareLocation.X, FlareLocation.Y,
		LaunchLocation.Z - 100.f);
	FHitResult GroundHit;
	FCollisionQueryParams Params;
	Params.AddIgnoredActor(this);
	if (GetWorld()->LineTraceSingleByChannel(GroundHit,
		FlareLocation, FlareLocation - FVector(0.f, 0.f, 6000.f),
		ECC_Visibility, Params))
	{
		AttractPoint = GroundHit.ImpactPoint;
	}

	// 只在节拍瞬间遍历一次（同手雷噪音引怪口径，不常驻
	// 扫描）；巡逻态才引，追击/攻击不打断。零伤害：本函数
	// 只调 AttractToLocation，不走任何伤害结算。
	TArray<AActor*> Infected;
	UGameplayStatics::GetAllActorsOfClass(this,
		ALDInfectedCharacter::StaticClass(), Infected);
	for (AActor* Candidate : Infected)
	{
		if (!Candidate || Candidate->IsHidden()) continue; // 池中隐藏的跳过
		if (FVector::Dist2D(Candidate->GetActorLocation(), AttractPoint) > Radius)
		{
			continue;
		}
		APawn* Pawn = Cast<APawn>(Candidate);
		if (ALDInfectedAIController* AI = Pawn
			? Cast<ALDInfectedAIController>(Pawn->GetController()) : nullptr)
		{
			if (AI->State == ELDInfectedState::Patrol)
			{
				AI->AttractToLocation(AttractPoint,
					FMath::Max(Config.AttractDurationSeconds, 0.5f));
			}
		}
	}
}

void ALDFlare::RefreshLight()
{
	if (!FlareLight)
	{
		return;
	}
	// 昼夜缩放平滑过渡（昼夜翻转时光效渐变不跳变）；夜间
	// 判定走 CachedDayNight 弱引用缓存，不每拍全场扫描
	bNight = QueryIsNight();
	const float DayTarget = bNight ? 1.f : Config.DayIntensityScale;
	DayScaleCurrent = FMath::FInterpTo(DayScaleCurrent, DayTarget,
		DescentStepInterval, 0.8f);

	// 画质/热缩放（照 LDCampfire/LDSearchlight 口径）：只有
	// 手动极致档且未热降级才投影；默认均衡档（约
	// 1920×864~2218×1024 动态、阴影 2048、目标 60 帧不烫）
	// 与流畅档恒无阴影。流畅档降光强/射程，热降级每步再缩
	// 光强并关阴影，静默不弹窗；只缩表现，不动寿命/引怪半径。
	const ELDQualityTier Tier = ULDQualitySettings::GetCurrentTier();
	const int32 ThermalStep = ULDQualitySettings::GetThermalStep();
	const bool bSmooth = Tier == ELDQualityTier::Smooth;
	const bool bWantShadow = Config.bAllowShadowOnExtreme
		&& Tier == ELDQualityTier::Extreme
		&& ThermalStep == 0;
	const float ThermalScale = (ThermalStep > 0)
		? FMath::Max(0.55f, 1.f - 0.15f * static_cast<float>(ThermalStep))
		: 1.f;

	// 寿命包络：点火渐亮 -> 全量 -> 最后 FadeOutSeconds 衰减
	float Envelope = 1.f;
	if (AgeSeconds < Config.FadeInSeconds)
	{
		Envelope = AgeSeconds / FMath::Max(Config.FadeInSeconds, 0.01f);
	}
	const float Remaining = GetRemainingSeconds();
	if (Remaining < Config.FadeOutSeconds)
	{
		Envelope *= Remaining / FMath::Max(Config.FadeOutSeconds, 0.01f);
	}

	// 镁光闪烁：两个不同频正弦叠加的确定性伪噪声（10Hz
	// 步进足够表现闪烁，不逐帧算、不用随机数）
	const float Flicker = 1.f + Config.FlickerAmplitude
		* (0.6f * FMath::Sin(AgeSeconds * 23.f)
			+ 0.4f * FMath::Sin(AgeSeconds * 41.f + 1.7f));

	const float WantIntensity = Config.BaseLightIntensity
		* DayScaleCurrent
		* (bSmooth ? FMath::Clamp(Config.SmoothIntensityScale, 0.05f, 1.f) : 1.f)
		* ThermalScale * Envelope * Flicker;
	FlareLight->SetIntensity(FMath::Max(WantIntensity, 0.f));

	const float WantRange = Config.LightRange
		* (bNight ? 1.f : Config.DayRangeScale)
		* (bSmooth ? FMath::Clamp(Config.SmoothRangeScale, 0.05f, 1.f) : 1.f);
	if (!FMath::IsNearlyEqual(AppliedRange, WantRange, 1.f))
	{
		AppliedRange = WantRange;
		FlareLight->SetAttenuationRadius(WantRange);
	}
	if (bAppliedCastShadow != bWantShadow)
	{
		bAppliedCastShadow = bWantShadow;
		FlareLight->SetCastShadows(bWantShadow);
	}
}

void ALDFlare::FinishToPool()
{
	// 先置 Idle 再广播（监听方拿到的是仍可见的弹体，音效/
	// 演出钩子在此接；回调里再调 ExtinguishNow 由 State
	// 守卫挡住，不重入广播）
	State = ELDFlareState::Idle;
	// 熄灭停循环音：0.8s 淡出（组件自身淡出计时，回池隐藏
	// 不影响淡出；寿命尾段音量已随光强包络衰减，淡出只是
	// 防硬切）。注销后其余在场照明弹下一拍自动补位出声。
	UnregisterBurnAudio(true);
	OnFlareExtinguished.Broadcast(this);
	Velocity = FVector::ZeroVector;
	if (GetWorld())
	{
		GetWorldTimerManager().ClearTimer(StepTimer);
	}
	SetAllVisible(false);
	if (FlareLight)
	{
		FlareLight->SetVisibility(false);
		FlareLight->SetCastShadows(false); // 回池必关阴影，防池中投影
	}
	bAppliedCastShadow = false;
	AppliedRange = -1.f;
	if (ObjectPool)
	{
		ObjectPool->Release(this);
	}
	else
	{
		Destroy(); // 无池兜底（骨架期），不留幽灵 Actor
	}
}

void ALDFlare::EndPlay(const EEndPlayReason::Type EndPlayReason)
{
	GetWorldTimerManager().ClearTimer(StepTimer);
	UnregisterBurnAudio(false); // 销毁/切关卡立即停，不留幽灵声
	Super::EndPlay(EndPlayReason);
}

// ---- 燃烧循环音（开伞后至熄灭；无 Tick，复用 10Hz StepTick）----

namespace
{
	// 在场燃烧照明弹登记表（同时最多最近 2 枚出声，同篝火/
	// 燃烧瓶循环上限口径；战斗组件在场上限本就是 2 枚，此表
	// 防其它发射方绕过上限叠声道）。弱引用，销毁自动失效，
	// UpdateBurnAudio 顺手清失效项。
	TArray<TWeakObjectPtr<ALDFlare>>& FlareBurnRegistry()
	{
		static TArray<TWeakObjectPtr<ALDFlare>> Registry;
		return Registry;
	}
	constexpr int32 MaxAudibleFlares = 2;
}

void ALDFlare::RegisterBurnAudio()
{
	if (bBurnAudioRegistered || !BurnAudio)
	{
		return;
	}
	bBurnAudioRegistered = true;
	BurnAudioVolumeCurrent = 0.f;
	// 每枚随机音高：两枚同烧时错开循环相位感（同燃烧瓶口径）
	BurnAudioPitch = FMath::FRandRange(0.96f, 1.04f);
	FlareBurnRegistry().AddUnique(this);
	// 资产首次解析（小资产、只在开伞时一次；未导入静默，
	// 下一拍 UpdateBurnAudio 不播、等下次开伞再试）
	if (!ResolvedBurnSound && !BurnLoopSound.IsNull())
	{
		ResolvedBurnSound = BurnLoopSound.LoadSynchronous();
	}
	if (ResolvedBurnSound)
	{
		BurnAudio->Stop(); // 清上一轮可能未完的淡出，防状态串扰
		BurnAudio->SetSound(ResolvedBurnSound.Get());
		BurnAudio->SetPitchMultiplier(BurnAudioPitch);
		BurnAudio->SetVolumeMultiplier(0.f); // 音量由 UpdateBurnAudio 平滑拉起
	}
}

void ALDFlare::UnregisterBurnAudio(bool bFadeOut)
{
	if (bBurnAudioRegistered)
	{
		bBurnAudioRegistered = false;
		FlareBurnRegistry().Remove(this);
	}
	BurnAudioVolumeCurrent = 0.f;
	if (BurnAudio && BurnAudio->IsPlaying())
	{
		if (bFadeOut)
		{
			BurnAudio->FadeOut(0.8f, 0.f); // 淡完自动停播
		}
		else
		{
			BurnAudio->Stop();
		}
	}
}

void ALDFlare::UpdateBurnAudio(float Dt)
{
	if (!bBurnAudioRegistered || !BurnAudio || !ResolvedBurnSound)
	{
		return; // 未开伞/资产未导入：静默（同其它音效槽位口径）
	}
	// 听者位置：玩家 Pawn（同管理器 GetListenerLocation 口径）；
	// 无 Pawn（过场/结算）按超距处理静默
	const APawn* Listener = UGameplayStatics::GetPlayerPawn(this, 0);
	const float MaxDistance = FMath::Max(Config.BurnLoopMaxAudibleDistance, 1.f);
	const float MyDistance = Listener
		? FVector::Dist(Listener->GetActorLocation(), GetActorLocation())
		: TNumericLimits<float>::Max();

	// 排名：登记表内按距听者排序，本枚在最近 2 枚内才出声
	// （表通常 ≤2 枚，10Hz 遍历无压力；顺手清失效弱引用）
	int32 Rank = 0;
	TArray<TWeakObjectPtr<ALDFlare>>& Registry = FlareBurnRegistry();
	for (int32 i = Registry.Num() - 1; i >= 0; --i)
	{
		ALDFlare* Other = Registry[i].Get();
		if (!Other)
		{
			Registry.RemoveAtSwap(i);
			continue;
		}
		if (Other == this || !Listener)
		{
			continue;
		}
		if (FVector::Dist(Listener->GetActorLocation(),
			Other->GetActorLocation()) < MyDistance)
		{
			++Rank;
		}
	}

	// 目标音量 = 基准 × 距离衰减（Full 内满、Max 处 0，平方
	// 衰减近似声压）× 寿命包络（最后 FadeOutSeconds 随光强
	// 一同衰减）× 主×环境组倍率（只读管理器，不改其状态；
	// 管理器不存在时按 1 处理）。超距/排名外目标为 0。
	float TargetVolume = 0.f;
	if (Rank < MaxAudibleFlares && MyDistance < MaxDistance)
	{
		const float FullDistance = FMath::Clamp(
			Config.BurnLoopFullVolumeDistance, 0.f, MaxDistance);
		const float Falloff01 = (MyDistance <= FullDistance)
			? 1.f
			: 1.f - (MyDistance - FullDistance)
				/ FMath::Max(MaxDistance - FullDistance, 1.f);
		float Envelope = 1.f;
		const float Remaining = GetRemainingSeconds();
		if (Remaining < Config.FadeOutSeconds)
		{
			Envelope = Remaining / FMath::Max(Config.FadeOutSeconds, 0.01f);
		}
		float GroupVolume = 1.f;
		if (const ULDAudioManager* Audio = ULDAudioManager::Get(this))
		{
			GroupVolume = Audio->GetGroupVolume(ELDAudioVolumeGroup::Master)
				* Audio->GetGroupVolume(ELDAudioVolumeGroup::Ambient);
		}
		TargetVolume = FMath::Clamp(Config.BurnLoopVolume, 0.f, 1.f)
			* Falloff01 * Falloff01 * Envelope * GroupVolume;
	}

	// 音量平滑（约 0.3s 时间常数）：开伞淡入、距离变化、
	// 排名进出都不跳变；不抢 FadeOut（注销后本函数不再跑）
	BurnAudioVolumeCurrent = FMath::FInterpTo(
		BurnAudioVolumeCurrent, TargetVolume, Dt, 3.f);
	if (TargetVolume > 0.f || BurnAudioVolumeCurrent > 0.001f)
	{
		if (!BurnAudio->IsPlaying())
		{
			// 起播；资产若没开 Looping 播完会在此被看门狗重播
			// （小间隔兜底，同管理器循环口径），正常导入为
			// Ambient 默认 Looping 无缝循环
			BurnAudio->Play();
		}
		BurnAudio->SetVolumeMultiplier(BurnAudioVolumeCurrent);
	}
	else if (BurnAudio->IsPlaying())
	{
		BurnAudio->Stop(); // 超距/排名外且已淡到近零：停播省声道
		BurnAudioVolumeCurrent = 0.f;
	}
}

// ---- 表现（基础形拼装 + 染色占位，非白膜）----

void ALDFlare::EnsureVisuals()
{
	if (bVisualsReady) return;
	bVisualsReady = true;
	// 网格/母材质懒加载一次（引擎内置基础形 + BasicShapeMaterial，
	// 与投掷物/掉落物同口径；加载失败静默无网格不崩）
	if (!BaseMaterial)
	{
		BaseMaterial = LoadObject<UMaterialInterface>(nullptr,
			TEXT("/Engine/BasicShapes/BasicShapeMaterial.BasicShapeMaterial"));
	}
	if (!CubeMesh)
	{
		CubeMesh = LoadObject<UStaticMesh>(nullptr,
			TEXT("/Engine/BasicShapes/Cube.Cube"));
	}
	if (!CylinderMesh)
	{
		CylinderMesh = LoadObject<UStaticMesh>(nullptr,
			TEXT("/Engine/BasicShapes/Cylinder.Cylinder"));
	}
	if (!ConeMesh)
	{
		ConeMesh = LoadObject<UStaticMesh>(nullptr,
			TEXT("/Engine/BasicShapes/Cone.Cone"));
	}
	if (!SphereMesh)
	{
		SphereMesh = LoadObject<UStaticMesh>(nullptr,
			TEXT("/Engine/BasicShapes/Sphere.Sphere"));
	}

	auto SetupPiece = [this](UStaticMeshComponent* Piece, UStaticMesh* Mesh,
		TObjectPtr<UMaterialInstanceDynamic>& Mid)
	{
		if (!Piece) return;
		if (Mesh && Piece->GetStaticMesh() != Mesh) Piece->SetStaticMesh(Mesh);
		if (!Mid) Mid = Piece->CreateDynamicMaterialInstance(0, BaseMaterial.Get());
	};
	SetupPiece(BodyMesh, CylinderMesh.Get(), BodyMaterial);
	SetupPiece(GlowMesh, SphereMesh.Get(), GlowMaterial);
	SetupPiece(CanopyMesh, ConeMesh.Get(), CanopyMaterial);
	SetupPiece(CordMesh, CubeMesh.Get(), CordMaterial);

	// 锈铁弹体（竖置圆筒）+ 暖橙发光芯（弹体下端，燃烧点）
	// + 灰黄伞面（压扁的锥，缓降段在弹体上方）+ 深色伞绳。
	// 颜色恒定建好即染，池复用不重染。
	TintPiece(BodyMaterial.Get(), FLinearColor(0.32f, 0.20f, 0.12f));
	TintPiece(GlowMaterial.Get(), FLinearColor(0.95f, 0.50f, 0.12f),
		FLinearColor(3.2f, 1.45f, 0.35f));
	TintPiece(CanopyMaterial.Get(), FLinearColor(0.45f, 0.38f, 0.24f));
	TintPiece(CordMaterial.Get(), FLinearColor(0.16f, 0.14f, 0.11f));

	if (BodyMesh)
	{
		BodyMesh->SetRelativeLocation(FVector::ZeroVector);
		BodyMesh->SetRelativeRotation(FRotator::ZeroRotator);
		BodyMesh->SetRelativeScale3D(FVector(0.07f, 0.07f, 0.22f));
	}
	if (GlowMesh)
	{
		GlowMesh->SetRelativeLocation(FVector(0.f, 0.f, -13.f));
		GlowMesh->SetRelativeScale3D(FVector(0.16f));
	}
	if (CanopyMesh)
	{
		// 伞面在弹体上方约 55cm，压扁锥模拟张开的伞盖
		CanopyMesh->SetRelativeLocation(FVector(0.f, 0.f, 55.f));
		CanopyMesh->SetRelativeRotation(FRotator::ZeroRotator);
		CanopyMesh->SetRelativeScale3D(FVector(0.85f, 0.85f, 0.28f));
	}
	if (CordMesh)
	{
		CordMesh->SetRelativeLocation(FVector(0.f, 0.f, 30.f));
		CordMesh->SetRelativeScale3D(FVector(0.015f, 0.015f, 0.42f));
	}
}

void ALDFlare::SetAllVisible(bool bVisible)
{
	if (BodyMesh) BodyMesh->SetVisibility(bVisible);
	if (GlowMesh) GlowMesh->SetVisibility(bVisible);
	if (CanopyMesh) CanopyMesh->SetVisibility(bVisible);
	if (CordMesh) CordMesh->SetVisibility(bVisible);
}

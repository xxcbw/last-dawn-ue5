#include "World/LDNoiseDecoy.h"
#include "Audio/LDAudioManager.h"
#include "Components/AudioComponent.h"
#include "Components/SceneComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/StaticMesh.h"
#include "Engine/World.h"
#include "GameFramework/Pawn.h"
#include "Kismet/GameplayStatics.h"
#include "LDInfectedAIController.h"
#include "LDInfectedCharacter.h"
#include "LDObjectPool.h"
#include "LDQualitySettings.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "Materials/MaterialInterface.h"
#include "Misc/CoreDelegates.h"
#include "Sound/SoundBase.h"

namespace
{
	// 末世灰黄染色（占位非白膜）：锈铁罐身/暗红漆盖/灰黄铜
	// 铃铛，不用鲜艳网游色。BasicShapeMaterial 颜色参数名
	// Color，BaseColor/Tint 一并写，母材质换名也生效
	// （同 ALDThrowable/ALDFlare 口径）。
	void TintPiece(UMaterialInstanceDynamic* Mid, const FLinearColor& Color,
		const FLinearColor& Emissive = FLinearColor::Black)
	{
		if (!Mid) return;
		Mid->SetVectorParameterValue(TEXT("Color"), Color);
		Mid->SetVectorParameterValue(TEXT("BaseColor"), Color);
		Mid->SetVectorParameterValue(TEXT("Tint"), Color);
		Mid->SetVectorParameterValue(TEXT("EmissiveColor"), Emissive);
	}

	// 定时器步进间隔：飞行 30Hz 防高速跳步穿墙，落地 10Hz
	// 够抖动/声波环/音量平滑（同照明弹上升/缓降口径）。
	// 步进积分用固定间隔而非真实帧时，定时器漂移不影响
	// 轨迹确定性，池复用每扔手感一致。
	constexpr float FlightStepInterval = 1.f / 30.f;
	constexpr float RingStepInterval = 0.1f;
	// 同时出声的铃声循环上限（最近两罐，同照明弹燃烧循环/
	// 篝火/发电机口径；与 Config.MaxActiveDecoys 对齐）
	constexpr int32 MaxAudibleDecoys = 2;
	// 声波环表现半径上限（cm）：真半径 32m 画满屏不透明盘
	// 会糊住画面，只画罐边一圈扩散环示意「在响」，半径
	// 信息靠怪的走向与 HUD 标记传达，不靠环的大小。
	constexpr float PulseRingVisualRadius = 600.f;
	constexpr float PulseRingVisualSeconds = 0.7f;

	// 发声中罐子登记表（铃声排名用）：弱引用，罐子销毁/回池
	// 后由 UpdateRingAudio 顺手清理，不悬空。文件内静态，
	// 不进存档、不跨关卡保留有效项（切关卡后弱引用自动失效）。
	TArray<TWeakObjectPtr<ALDNoiseDecoy>>& RingRegistry()
	{
		static TArray<TWeakObjectPtr<ALDNoiseDecoy>> Registry;
		return Registry;
	}
}

UStaticMeshComponent* ALDNoiseDecoy::MakePiece(USceneComponent* Root, const TCHAR* Name)
{
	UStaticMeshComponent* Piece = CreateDefaultSubobject<UStaticMeshComponent>(Name);
	Piece->SetupAttachment(Root);
	Piece->SetCollisionEnabled(ECollisionEnabled::NoCollision); // 命中全靠线段 Trace
	Piece->SetCastShadow(false); // 表现件永不投影，默认均衡档不涨负载
	Piece->SetVisibility(false);
	return Piece;
}

ALDNoiseDecoy::ALDNoiseDecoy()
{
	// 无常驻 Tick：全程定时器步进（飞行 30Hz / 发声 10Hz），
	// 池中零 Tick 零定时器。bCanEverTick=false 时对象池
	// Acquire 的 SetActorTickEnabled(true) 也不会点亮 Tick。
	PrimaryActorTick.bCanEverTick = false;
	PrimaryActorTick.bStartWithTickEnabled = false;

	USceneComponent* Root = CreateDefaultSubobject<USceneComponent>(TEXT("Root"));
	RootComponent = Root;

	CanMesh = MakePiece(Root, TEXT("CanMesh"));
	LidMesh = MakePiece(Root, TEXT("LidMesh"));
	BellLeftMesh = MakePiece(Root, TEXT("BellLeftMesh"));
	BellRightMesh = MakePiece(Root, TEXT("BellRightMesh"));
	WindupKeyMesh = MakePiece(Root, TEXT("WindupKeyMesh"));
	PulseRingMesh = MakePiece(Root, TEXT("PulseRingMesh"));

	// 铃声循环音：挂 Root 随罐子走（落点即声源），不自启、
	// 不带 Attenuation 资产（距离衰减 10Hz 拍手算，与管理
	// 器手动衰减口径一致，防双衰减）。资产约定路径
	// Ambient/（导入默认开 Looping）；未导入时落地静默。
	RingAudio = CreateDefaultSubobject<UAudioComponent>(TEXT("RingAudio"));
	RingAudio->SetupAttachment(Root);
	RingAudio->bAutoActivate = false;
	RingAudio->SetVolumeMultiplier(0.f);
	RingLoopSound = TSoftObjectPtr<USoundBase>(FSoftObjectPath(
		TEXT("/Game/Audio/Ambient/SC_NoiseDecoyRingLoop.SC_NoiseDecoyRingLoop")));
	LandingClatterSound = TSoftObjectPtr<USoundBase>(FSoftObjectPath(
		TEXT("/Game/Audio/SFX/SC_NoiseDecoyClatter.SC_NoiseDecoyClatter")));
}

ALDNoiseDecoy* ALDNoiseDecoy::ThrowDecoy(UObject* WorldContextObject,
	const FVector& StartLocation, const FVector& Velocity,
	AActor* InThrower, ALDObjectPool* InPool)
{
	UWorld* World = WorldContextObject ? WorldContextObject->GetWorld() : nullptr;
	if (!World || Velocity.IsNearlyZero())
	{
		return nullptr; // 无世界/无初速不投，调用方据此不扣物
	}
	const FTransform SpawnTransform(FRotator::ZeroRotator, StartLocation);
	ALDNoiseDecoy* Decoy = nullptr;
	if (InPool)
	{
		Decoy = Cast<ALDNoiseDecoy>(InPool->Acquire(
			ALDNoiseDecoy::StaticClass(), SpawnTransform));
	}
	else
	{
		Decoy = World->SpawnActor<ALDNoiseDecoy>(
			ALDNoiseDecoy::StaticClass(), SpawnTransform);
	}
	if (!Decoy)
	{
		return nullptr;
	}
	Decoy->BeginThrow(Velocity, InThrower, InPool);
	return Decoy;
}

void ALDNoiseDecoy::BeginThrow(const FVector& InVelocity, AActor* InThrower,
	ALDObjectPool* InPool)
{
	// 池复用兜底：上一轮定时器/铃声登记若异常残留先清掉，
	// 防双拍推进与旧铃声跟着飞行中的罐子走
	if (GetWorld())
	{
		GetWorldTimerManager().ClearTimer(StepTimer);
	}
	UnregisterRingAudio(false);
	ObjectPool = InPool;
	Thrower = InThrower;
	SetOwner(InThrower);
	Velocity = InVelocity.IsNearlyZero()
		? GetActorForwardVector() * FMath::Max(Config.ThrowSpeed, 1.f)
		: InVelocity;
	FlightAgeSeconds = 0.f;
	SpinDegrees = 0.f;
	RingAgeSeconds = 0.f;
	PulseAccumulatorSeconds = 0.f;
	PulseRingAgeSeconds = PulseRingVisualSeconds;
	LastPulseAttractedCount = 0;
	State = ELDNoiseDecoyState::Flying;

	EnsureVisuals();
	RefreshBodyVisual();
	SetBodyVisible(true);
	if (PulseRingMesh) PulseRingMesh->SetVisibility(false);
	StartStepTimer(FlightStepInterval);
	// 出手破空声复用投掷物现成槽位（同为扔出去的东西，
	// 管理器统一管并发/节流/距离裁剪，无资产静默）
	if (ULDAudioManager* Audio = ULDAudioManager::Get(this))
	{
		Audio->PlayThrowWhoosh(GetActorLocation());
	}
	OnDecoyThrown.Broadcast(this);
}

void ALDNoiseDecoy::BeginRingingInPlace(AActor* InOwner, ALDObjectPool* InPool)
{
	if (GetWorld())
	{
		GetWorldTimerManager().ClearTimer(StepTimer);
	}
	UnregisterRingAudio(false);
	ObjectPool = InPool;
	Thrower = InOwner;
	SetOwner(InOwner);
	Velocity = FVector::ZeroVector;
	FlightAgeSeconds = 0.f;
	SpinDegrees = 0.f;
	EnsureVisuals();
	RefreshBodyVisual();
	SetBodyVisible(true);
	// 无落地哐啷放大：原地开响第一拍按常态半径
	OnLanded(GetActorLocation(), /*bClatter=*/false);
}

void ALDNoiseDecoy::SilenceNow()
{
	if (State == ELDNoiseDecoyState::Idle)
	{
		return;
	}
	// 广播在回收前：监听方还能读到落点与最后一拍引怪数
	OnDecoySilenced.Broadcast(this);
	FinishToPool();
}

float ALDNoiseDecoy::GetRemainingRingSeconds() const
{
	if (State == ELDNoiseDecoyState::Flying)
	{
		return FMath::Max(Config.RingDurationSeconds, 0.f);
	}
	if (State == ELDNoiseDecoyState::Ringing)
	{
		return FMath::Max(Config.RingDurationSeconds - RingAgeSeconds, 0.f);
	}
	return 0.f;
}

void ALDNoiseDecoy::StartStepTimer(float IntervalSeconds)
{
	if (!GetWorld())
	{
		return;
	}
	GetWorldTimerManager().SetTimer(StepTimer, this,
		&ALDNoiseDecoy::StepTick, IntervalSeconds, /*bLoop=*/true);
}

void ALDNoiseDecoy::StepTick()
{
	if (State == ELDNoiseDecoyState::Flying)
	{
		FlightAgeSeconds += FlightStepInterval;
		if (FlightAgeSeconds >= FMath::Max(Config.MaxFlightSeconds, 0.1f))
		{
			// 超时兜底：在当前位置落地开响（扔下悬崖也响在
			// 崖下勾怪，不永久飞、不永久占池）
			OnLanded(GetActorLocation(), /*bClatter=*/true);
			return;
		}

		// 抛物线积分：全量重力（投掷手感），不用物理模拟
		Velocity.Z -= 980.f * Config.GravityScale * FlightStepInterval;
		const FVector Start = GetActorLocation();
		const FVector End = Start + Velocity * FlightStepInterval;

		// 线段扫掠：本步位移整段检测，不穿墙/不穿人。投掷者
		// 本人忽略（出手瞬间不自撞）；砸中感染者也算落地
		// （罐子掉它脚边开响，正是想要的效果，不造成伤害）
		FHitResult Hit;
		FCollisionQueryParams Params;
		Params.AddIgnoredActor(this);
		if (AActor* ThrowerActor = Thrower.Get()) Params.AddIgnoredActor(ThrowerActor);
		if (GetWorld()->LineTraceSingleByChannel(Hit, Start, End, ECC_Pawn, Params) ||
			GetWorld()->LineTraceSingleByChannel(Hit, Start, End, ECC_Visibility, Params))
		{
			OnLanded(Hit.ImpactPoint, /*bClatter=*/true);
			return;
		}

		SetActorLocation(End);
		// 翻滚表现：绕横轴转（铁罐扔出去的翻滚感），落地归位
		SpinDegrees += 540.f * FlightStepInterval;
		SetActorRotation(FRotator(SpinDegrees, GetActorRotation().Yaw, 0.f));
		return;
	}

	if (State != ELDNoiseDecoyState::Ringing)
	{
		return;
	}

	// —— 发声段 10Hz 拍 ——
	RingAgeSeconds += RingStepInterval;
	const float Duration = FMath::Max(Config.RingDurationSeconds, 0.1f);
	if (RingAgeSeconds >= Duration)
	{
		// 发条走完哑火：最后一拍吸引自然过期，怪再停留
		// AttractDurationPerPulseSeconds 才散（脱身尾巴）
		OnDecoySilenced.Broadcast(this);
		FinishToPool();
		return;
	}

	// 发条渐弱系数：剩余进入 WindDownSeconds 后 1->0，
	// 驱动脉冲间隔拉长、抖动/音量衰减（听觉+视觉双提示）
	const float Remaining = Duration - RingAgeSeconds;
	const float WindDown01 = (Config.WindDownSeconds > 0.f)
		? FMath::Clamp(Remaining / Config.WindDownSeconds, 0.f, 1.f)
		: 1.f;

	// 引怪脉冲计时：渐弱段间隔最多拉长到 1.8 倍（铃声
	// 变疏），但不断拍——哑火前最后一拍仍能续住怪
	PulseAccumulatorSeconds += RingStepInterval;
	const float PulseInterval = FMath::Max(Config.PulseIntervalSeconds, 0.1f)
		* FMath::Lerp(1.8f, 1.f, WindDown01);
	if (PulseAccumulatorSeconds >= PulseInterval)
	{
		PulseAccumulatorSeconds = 0.f;
		RingPulse(1.f);
	}

	// 罐身抖动：铃铛机芯震得罐子在地上嗡嗡颤，确定性正弦
	// 不用随机数（池复用不跳位）；渐弱段幅度同步变小。
	// 落地姿势为侧躺（Pitch 82），抖动叠在 Roll 上。
	const float JitterDegrees = 2.5f * WindDown01
		* FMath::Sin(RingAgeSeconds * 55.f);
	SetActorRotation(FRotator(82.f, GetActorRotation().Yaw, JitterDegrees));
	// 发条钥匙转动：约 1 转/秒，渐弱段变慢（10Hz 步进下
	// 每拍转 36 度×渐弱系数，肉眼是断续转动，够示意）
	if (WindupKeyMesh)
	{
		FRotator KeyRotation = WindupKeyMesh->GetRelativeRotation();
		KeyRotation.Yaw += 36.f * WindDown01;
		WindupKeyMesh->SetRelativeRotation(KeyRotation);
	}

	// 声波环扩张：每拍重置后 0.7 秒扩到表现半径上限再隐藏。
	// 流畅档/热降级直接不画（静默降级，只缩表现不动玩法；
	// 均衡默认档画，极致档同均衡——环不值得为它加件）
	PulseRingAgeSeconds += RingStepInterval;
	if (PulseRingMesh)
	{
		const bool bShowRing = PulseRingAgeSeconds < PulseRingVisualSeconds
			&& ULDQualitySettings::GetCurrentTier() != ELDQualityTier::Smooth
			&& ULDQualitySettings::GetThermalStep() == 0;
		if (bShowRing)
		{
			const float RingScale = PulseRingVisualRadius
				* (PulseRingAgeSeconds / PulseRingVisualSeconds) / 50.f;
			PulseRingMesh->SetRelativeScale3D(
				FVector(RingScale, RingScale, 0.02f));
			PulseRingMesh->SetVisibility(true);
		}
		else
		{
			PulseRingMesh->SetVisibility(false);
		}
	}

	UpdateRingAudio(RingStepInterval);
}

void ALDNoiseDecoy::OnLanded(const FVector& ImpactPoint, bool bClatter)
{
	State = ELDNoiseDecoyState::Ringing;
	RingAgeSeconds = 0.f;
	PulseAccumulatorSeconds = 0.f;
	LastPulseAttractedCount = 0;
	// 落点抬高罐身半径侧躺（罐身半径约 11cm，见
	// RefreshBodyVisual），不半埋进地面；朝向取飞行方向
	// 的 Yaw（原地开响时 Velocity 为零，保留当前朝向）
	const float LandedYaw = Velocity.IsNearlyZero()
		? GetActorRotation().Yaw
		: Velocity.Rotation().Yaw;
	SetActorLocation(ImpactPoint + FVector(0.f, 0.f, 11.f));
	SetActorRotation(FRotator(82.f, LandedYaw, 0.f));
	Velocity = FVector::ZeroVector;
	SetBodyVisible(true);

	if (bClatter)
	{
		// 落地哐啷一次性声（默认路径走 Catalog 快捷入口
		// PlayNoiseDecoyClatter，蓝图改了资产路径走通用入口
		// 播自有资产；独立节流键不与铃声循环互吃，资产缺失
		// 静默，引怪首拍放大不受影响）
		if (ULDAudioManager* Audio = ULDAudioManager::Get(this))
		{
			if (LandingClatterSound.ToSoftObjectPath().ToString()
				== TEXT("/Game/Audio/SFX/SC_NoiseDecoyClatter.SC_NoiseDecoyClatter"))
			{
				Audio->PlayNoiseDecoyClatter(GetActorLocation());
			}
			else
			{
				Audio->PlayOneShotAtLocation(LandingClatterSound,
					GetActorLocation(), ELDOneShotKind::Generic,
					TEXT("LD_NoiseDecoyClatter"), 0.9f, 1.f);
			}
		}
	}
	RegisterRingAudio();
	StartStepTimer(RingStepInterval);
	OnDecoyLanded.Broadcast(this);
	// 落地即响第一拍：哐啷拍半径放大（原地开响常态半径），
	// 不等 1.5 秒——扔出去立刻见怪回头，反馈才跟手
	RingPulse(bClatter
		? FMath::Max(Config.LandingClatterRadiusMultiplier, 1.f)
		: 1.f);
}

int32 ALDNoiseDecoy::RingPulse(float RadiusScale)
{
	PulseRingAgeSeconds = 0.f; // 声波环从这一拍开始扩张
	const float Radius = Config.NoiseRadius * RadiusScale;
	int32 AttractedCount = 0;
	if (Radius > 0.f && GetWorld())
	{
		// 只在脉冲瞬间遍历一次（同手雷噪音/照明弹口径，
		// 不常驻扫描）；复用成员数组，容量保留不反复分配。
		// 巡逻态才引，追击/攻击不打断（控制器 Tick 内玩家
		// 感知优先，AttractToLocation 只改巡逻目标点）。
		const FVector Center = GetActorLocation();
		UGameplayStatics::GetAllActorsOfClass(this,
			ALDInfectedCharacter::StaticClass(), ScratchInfected);
		for (AActor* Candidate : ScratchInfected)
		{
			if (!Candidate || Candidate->IsHidden()) continue; // 池中隐藏的跳过
			if (FVector::Dist2D(Candidate->GetActorLocation(), Center) > Radius)
			{
				continue;
			}
			APawn* Pawn = Cast<APawn>(Candidate);
			if (ALDInfectedAIController* AI = Pawn
				? Cast<ALDInfectedAIController>(Pawn->GetController()) : nullptr)
			{
				if (AI->State == ELDInfectedState::Patrol)
				{
					AI->AttractToLocation(Center,
						FMath::Max(Config.AttractDurationPerPulseSeconds, 0.1f));
					++AttractedCount;
				}
			}
		}
	}
	LastPulseAttractedCount = AttractedCount;
	OnRingPulse.Broadcast(this, AttractedCount);
	return AttractedCount;
}

void ALDNoiseDecoy::FinishToPool()
{
	if (GetWorld())
	{
		GetWorldTimerManager().ClearTimer(StepTimer);
	}
	// 回池必注销铃声（池中 Actor 不销毁、EndPlay 不触发；
	// 淡出停播防哑火瞬间断声，重复注销静默无副作用）
	UnregisterRingAudio(true);
	State = ELDNoiseDecoyState::Idle;
	Velocity = FVector::ZeroVector;
	SetBodyVisible(false);
	if (PulseRingMesh) PulseRingMesh->SetVisibility(false);
	if (ObjectPool)
	{
		ObjectPool->Release(this);
	}
	else
	{
		Destroy();
	}
}

void ALDNoiseDecoy::EndPlay(const EEndPlayReason::Type EndPlayReason)
{
	// 销毁/切关卡立即停铃，不留幽灵声（同照明弹口径）
	UnregisterRingAudio(false);
	Super::EndPlay(EndPlayReason);
}

// ---- 铃声循环音（落地开响至哑火；无 Tick，复用 10Hz 拍）----

void ALDNoiseDecoy::RegisterRingAudio()
{
	if (bRingAudioRegistered || !RingAudio)
	{
		return;
	}
	bRingAudioRegistered = true;
	bRingAudioPausedForBackground = false;
	RingAudioVolumeCurrent = 0.f;
	// 每罐随机音高防两罐同循环同相位叠成机械合唱
	// （同燃烧循环登记口径）
	RingAudioPitch = FMath::FRandRange(0.96f, 1.04f);
	RingRegistry().AddUnique(TWeakObjectPtr<ALDNoiseDecoy>(this));
	// 切后台暂停/回前台恢复（同管理器循环口径，静默不弹窗；
	// 注销时解绑，池中罐子不挂委托）
	RingBackgroundDelegateHandle = FCoreDelegates::
		ApplicationWillEnterBackgroundDelegate.AddUObject(
			this, &ALDNoiseDecoy::OnRingAudioEnterBackground);
	RingForegroundDelegateHandle = FCoreDelegates::
		ApplicationHasEnteredForegroundDelegate.AddUObject(
			this, &ALDNoiseDecoy::OnRingAudioEnterForeground);
	// 资产异步取（Catalog 预加载命中即用；未载完 UpdateRingAudio
	// 下一拍重试，资产导入后自动生效，不 LoadSynchronous 卡帧）
	TryResolveRingSound();
}

bool ALDNoiseDecoy::TryResolveRingSound()
{
	if (!RingAudio)
	{
		return false;
	}
	if (!ResolvedRingSound)
	{
		ULDAudioManager* Audio = ULDAudioManager::Get(this);
		if (!Audio)
		{
			return false; // 无管理器（过场/编辑器预览）静默
		}
		// 默认路径优先取 Catalog 槽（SetCatalog 换资产跟随），
		// 蓝图改了 RingLoopSound 路径则取自有资产
		const TSoftObjectPtr<USoundBase>& Source =
			(RingLoopSound.ToSoftObjectPath().ToString()
				== TEXT("/Game/Audio/Ambient/SC_NoiseDecoyRingLoop.SC_NoiseDecoyRingLoop")
				&& !Audio->Catalog.NoiseDecoyRingLoop.IsNull())
			? Audio->Catalog.NoiseDecoyRingLoop : RingLoopSound;
		ResolvedRingSound = Audio->ResolveSoundAsync(Source);
		if (!ResolvedRingSound)
		{
			return false; // 未载完/资产不存在：下一拍再试（失败集内不再发请求）
		}
	}
	RingAudio->Stop(); // 清上一轮可能未完的淡出，防状态串扰
	RingAudio->SetSound(ResolvedRingSound.Get());
	RingAudio->SetPitchMultiplier(RingAudioPitch);
	RingAudio->SetVolumeMultiplier(0.f); // 音量由 UpdateRingAudio 平滑拉起
	return true;
}

void ALDNoiseDecoy::OnRingAudioEnterBackground()
{
	if (RingAudio && RingAudio->IsPlaying())
	{
		RingAudio->SetPaused(true);
		bRingAudioPausedForBackground = true;
	}
}

void ALDNoiseDecoy::OnRingAudioEnterForeground()
{
	if (bRingAudioPausedForBackground && RingAudio)
	{
		RingAudio->SetPaused(false);
	}
	bRingAudioPausedForBackground = false;
	// 音量/距离/排名由下一拍 UpdateRingAudio 重新算（后台期间
	// 玩家位置不变、发条计时随游戏线程暂停，不补播不跳变）
}

void ALDNoiseDecoy::UnregisterRingAudio(bool bFadeOut)
{
	if (bRingAudioRegistered)
	{
		bRingAudioRegistered = false;
		RingRegistry().Remove(TWeakObjectPtr<ALDNoiseDecoy>(this));
		FCoreDelegates::ApplicationWillEnterBackgroundDelegate
			.Remove(RingBackgroundDelegateHandle);
		FCoreDelegates::ApplicationHasEnteredForegroundDelegate
			.Remove(RingForegroundDelegateHandle);
	}
	RingAudioVolumeCurrent = 0.f;
	if (RingAudio && bRingAudioPausedForBackground)
	{
		RingAudio->SetPaused(false); // 暂停态下 FadeOut 不推进，先解除
		bRingAudioPausedForBackground = false;
	}
	if (RingAudio && RingAudio->IsPlaying())
	{
		if (bFadeOut)
		{
			RingAudio->FadeOut(0.6f, 0.f); // 淡完自动停播
		}
		else
		{
			RingAudio->Stop();
		}
	}
}

void ALDNoiseDecoy::UpdateRingAudio(float Dt)
{
	if (!bRingAudioRegistered || !RingAudio)
	{
		return; // 未落地：静默
	}
	if (!ResolvedRingSound && !TryResolveRingSound())
	{
		return; // 资产异步加载中/未导入：静默，下一拍重试
	}
	ULDAudioManager* Audio = ULDAudioManager::Get(this);
	if (Audio && Audio->IsSuspended())
	{
		// 切后台静默（委托已暂停组件，这里兜底登记时已在后台
		// 的边角；回前台委托解除暂停后本拍恢复正常音量计算）
		if (RingAudio->IsPlaying() && !bRingAudioPausedForBackground)
		{
			RingAudio->SetPaused(true);
			bRingAudioPausedForBackground = true;
		}
		return;
	}
	// 听者位置：玩家 Pawn（同管理器口径）；无 Pawn（过场/
	// 结算）按超距处理静默
	const APawn* Listener = UGameplayStatics::GetPlayerPawn(this, 0);
	const float MaxDistance = FMath::Max(Config.RingLoopMaxAudibleDistance, 1.f);
	const float MyDistance = Listener
		? FVector::Dist(Listener->GetActorLocation(), GetActorLocation())
		: TNumericLimits<float>::Max();

	// 排名：登记表内按距听者排序，本罐在最近 2 罐内才出声
	// （表通常 ≤2 罐，10Hz 遍历无压力；顺手清失效弱引用）
	int32 Rank = 0;
	TArray<TWeakObjectPtr<ALDNoiseDecoy>>& Registry = RingRegistry();
	for (int32 i = Registry.Num() - 1; i >= 0; --i)
	{
		ALDNoiseDecoy* Other = Registry[i].Get();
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

	// 热降级静默降载：步数 >0 时只出声最近 1 罐（不弹窗，
	// 引怪脉冲与声波环口径不变；铃声是表现不是玩法判定）
	const int32 AudibleCap = (ULDQualitySettings::GetThermalStep() > 0)
		? 1 : MaxAudibleDecoys;

	// 目标音量 = 基准 × 距离衰减（Full 内满、Max 处 0，平方
	// 衰减近似声压）× 发条渐弱包络 × 主×音效组倍率（只读
	// 管理器，不改其状态；管理器不存在时按 1 处理）。铃声
	// 归音效组（是玩家扔的工具声，不是环境声，设置界面
	// 拉音效滑杆应能压住它）。超距/排名外目标为 0。
	float TargetVolume = 0.f;
	if (Rank < AudibleCap && MyDistance < MaxDistance)
	{
		const float FullDistance = FMath::Clamp(
			Config.RingLoopFullVolumeDistance, 0.f, MaxDistance);
		const float Falloff01 = (MyDistance <= FullDistance)
			? 1.f
			: 1.f - (MyDistance - FullDistance)
				/ FMath::Max(MaxDistance - FullDistance, 1.f);
		const float Remaining = GetRemainingRingSeconds();
		const float Envelope = (Config.WindDownSeconds > 0.f)
			? FMath::Clamp(Remaining / Config.WindDownSeconds, 0.f, 1.f)
			: 1.f;
		float GroupVolume = 1.f;
		if (Audio)
		{
			GroupVolume = Audio->GetGroupVolume(ELDAudioVolumeGroup::Master)
				* Audio->GetGroupVolume(ELDAudioVolumeGroup::SFX);
		}
		TargetVolume = FMath::Clamp(Config.RingLoopVolume, 0.f, 1.f)
			* Falloff01 * Falloff01 * Envelope * GroupVolume;
	}

	// 音量平滑（约 0.3s 时间常数）：落地淡入、距离变化、
	// 排名进出都不跳变；不抢 FadeOut（注销后本函数不再跑）
	RingAudioVolumeCurrent = FMath::FInterpTo(
		RingAudioVolumeCurrent, TargetVolume, Dt, 3.f);
	if (TargetVolume > 0.f || RingAudioVolumeCurrent > 0.001f)
	{
		if (!RingAudio->IsPlaying())
		{
			// 起播；资产若没开 Looping 播完会在此被重播
			// （小间隔兜底，同管理器循环口径），正常导入为
			// Ambient 默认 Looping 无缝循环
			RingAudio->Play();
		}
		RingAudio->SetVolumeMultiplier(RingAudioVolumeCurrent);
	}
	else if (RingAudio->IsPlaying())
	{
		RingAudio->Stop(); // 超距/排名外且已淡到近零：停播省声道
		RingAudioVolumeCurrent = 0.f;
	}
}

// ---- 表现（基础形拼装 + 染色占位，非白膜）----

void ALDNoiseDecoy::EnsureVisuals()
{
	if (bVisualsReady) return;
	bVisualsReady = true;
	// 网格/母材质懒加载一次（引擎内置基础形 +
	// BasicShapeMaterial，与投掷物/照明弹同口径；加载失败
	// 静默无网格不崩）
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
	SetupPiece(CanMesh, CylinderMesh.Get(), CanMaterial);
	SetupPiece(LidMesh, CylinderMesh.Get(), LidMaterial);
	SetupPiece(BellLeftMesh, SphereMesh.Get(), BellMaterial);
	// 右铃与左铃共用同一 MID（同色同材质，少一份材质实例；
	// SetupPiece 只在 Mid 为空时新建，这里直接挂左铃的）
	if (BellRightMesh)
	{
		if (SphereMesh && BellRightMesh->GetStaticMesh() != SphereMesh.Get())
		{
			BellRightMesh->SetStaticMesh(SphereMesh.Get());
		}
		if (BellMaterial) BellRightMesh->SetMaterial(0, BellMaterial.Get());
	}
	SetupPiece(WindupKeyMesh, CubeMesh.Get(), KeyMaterial);
	SetupPiece(PulseRingMesh, CylinderMesh.Get(), PulseRingMaterial);

	// 染色恒定，建好即染（池复用不重染）：锈铁罐身、暗红
	// 漆盖（末世里褪了色的红，不鲜艳）、灰黄铜铃、深铁
	// 发条钥匙；声波环灰黄微自发光（BasicShapeMaterial 无
	// 自发光参数时回退纯色，仍看得见扩散环）
	TintPiece(CanMaterial.Get(), FLinearColor(0.32f, 0.22f, 0.15f));
	TintPiece(LidMaterial.Get(), FLinearColor(0.38f, 0.13f, 0.10f));
	TintPiece(BellMaterial.Get(), FLinearColor(0.45f, 0.36f, 0.18f));
	TintPiece(KeyMaterial.Get(), FLinearColor(0.16f, 0.15f, 0.14f));
	TintPiece(PulseRingMaterial.Get(), FLinearColor(0.55f, 0.44f, 0.26f),
		FLinearColor(0.55f, 0.40f, 0.18f));
}

void ALDNoiseDecoy::RefreshBodyVisual()
{
	// 竖罐本体（飞行翻滚/落地侧躺靠 Actor 旋转，件相对
	// 位置不变）：罐身直径 22cm 高 30cm（罐头罐放大版，
	// 塞得下闹钟机芯的量级），盖在顶、双铃挂盖边、发条
	// 钥匙插罐身侧面。基础形原始尺寸 100cm，缩放即比例。
	if (CanMesh)
	{
		CanMesh->SetRelativeLocation(FVector::ZeroVector);
		CanMesh->SetRelativeRotation(FRotator::ZeroRotator);
		CanMesh->SetRelativeScale3D(FVector(0.22f, 0.22f, 0.30f));
	}
	if (LidMesh)
	{
		LidMesh->SetRelativeLocation(FVector(0.f, 0.f, 16.f));
		LidMesh->SetRelativeRotation(FRotator::ZeroRotator);
		LidMesh->SetRelativeScale3D(FVector(0.23f, 0.23f, 0.04f));
	}
	if (BellLeftMesh)
	{
		BellLeftMesh->SetRelativeLocation(FVector(-9.f, 0.f, 21.f));
		BellLeftMesh->SetRelativeScale3D(FVector(0.09f));
	}
	if (BellRightMesh)
	{
		BellRightMesh->SetRelativeLocation(FVector(9.f, 0.f, 21.f));
		BellRightMesh->SetRelativeScale3D(FVector(0.09f));
	}
	if (WindupKeyMesh)
	{
		// 钥匙柄横出罐身侧面，StepTick 里绕自身 Yaw 转动
		// （相对旋转被抖动覆盖的是 Actor 旋转，不冲突）
		WindupKeyMesh->SetRelativeLocation(FVector(0.f, 14.f, 2.f));
		WindupKeyMesh->SetRelativeRotation(FRotator::ZeroRotator);
		WindupKeyMesh->SetRelativeScale3D(FVector(0.10f, 0.03f, 0.06f));
	}
	if (PulseRingMesh)
	{
		// 声波环贴罐底地面层（落地侧躺后 Actor 原点在罐心，
		// 环件相对位置随 Actor 倾倒——环面会斜贴地面而非
		// 完全水平，10Hz 扩张下可接受；要严格水平环须把环
		// 件改为世界对齐，列入 Docs 未验证项真机看效果）
		PulseRingMesh->SetRelativeLocation(FVector(0.f, 0.f, -10.f));
		PulseRingMesh->SetRelativeRotation(FRotator::ZeroRotator);
		PulseRingMesh->SetRelativeScale3D(FVector(0.01f, 0.01f, 0.02f));
	}
}

void ALDNoiseDecoy::SetBodyVisible(bool bVisible)
{
	if (CanMesh) CanMesh->SetVisibility(bVisible);
	if (LidMesh) LidMesh->SetVisibility(bVisible);
	if (BellLeftMesh) BellLeftMesh->SetVisibility(bVisible);
	if (BellRightMesh) BellRightMesh->SetVisibility(bVisible);
	if (WindupKeyMesh) WindupKeyMesh->SetVisibility(bVisible);
}

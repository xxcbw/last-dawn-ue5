#include "World/LDWeatherVisuals.h"
#include "Components/ExponentialHeightFogComponent.h"
#include "Components/InstancedStaticMeshComponent.h"
#include "Components/SceneComponent.h"
#include "Engine/ExponentialHeightFog.h"
#include "Engine/StaticMesh.h"
#include "Engine/Texture2D.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "GameFramework/Pawn.h"
#include "Kismet/GameplayStatics.h"
#include "LDQualitySettings.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "Materials/MaterialInterface.h"
#include "Misc/CoreDelegates.h"
#include "Systems/LDAcidRainComponent.h"
#include "Systems/LDColdSnapComponent.h" // 寒潮雾色强度 GetVisualTint01
#include "Systems/LDSeasonComponent.h" // 四季雾色底色（色/已缩放混合比/基线密度倍率）
#include "TimerManager.h"

DEFINE_LOG_CATEGORY_STATIC(LogLDWeatherVisuals, Log, All);

namespace
{
// 30Hz 更新：雨丝 950cm/s 下每步约 32cm，配合 60cm 长雨丝不断裂；
// ISM 批量更新 <=560 实例，手机 CPU 预算可控。晴天过渡完即停表。
constexpr float UpdateIntervalSeconds = 1.f / 30.f;
constexpr float SlowPollIntervalSeconds = 2.f;
}

ALDWeatherVisuals::ALDWeatherVisuals()
{
	PrimaryActorTick.bCanEverTick = false; // 手机架构：定时器驱动，不开 Tick

	SceneRoot = CreateDefaultSubobject<USceneComponent>(TEXT("SceneRoot"));
	RootComponent = SceneRoot;

	auto MakeParticleMesh = [this](const TCHAR* Name)
	{
		UInstancedStaticMeshComponent* Mesh =
			CreateDefaultSubobject<UInstancedStaticMeshComponent>(Name);
		Mesh->SetupAttachment(SceneRoot);
		Mesh->SetCollisionEnabled(ECollisionEnabled::NoCollision);
		Mesh->SetCastShadow(false); // 阴影预算留给建筑/角色（均衡档 2048）
		Mesh->SetReceivesDecals(false);
		Mesh->SetMobility(EComponentMobility::Movable);
		Mesh->SetVisibility(false);
		return Mesh;
	};
	RainMesh = MakeParticleMesh(TEXT("RainMesh"));
	DustMesh = MakeParticleMesh(TEXT("DustMesh"));
}

void ALDWeatherVisuals::BeginPlay()
{
	Super::BeginPlay();
	BackgroundDelegateHandle =
		FCoreDelegates::ApplicationWillEnterBackgroundDelegate
			.AddUObject(this, &ALDWeatherVisuals::OnApplicationWillEnterBackground);
	ForegroundDelegateHandle =
		FCoreDelegates::ApplicationHasEnteredForegroundDelegate
			.AddUObject(this, &ALDWeatherVisuals::OnApplicationHasEnteredForeground);

	EnsureBoundAndFog();
	RefreshAcidRainTarget(); // 中途生成且酸雨进行中：初始对齐即带染黄绿
	RefreshColdSnapTint(); // 中途生成且寒潮进行中：初始对齐即带冷灰蓝
	RefreshSeasonFog(); // 初始对齐即带当季雾色底色（开局秋季）
	// 初始对齐：已绑到天气系统就按其当前天气（读档/中途生成不闪晴天），
	// 没绑到先按晴天基线，SlowPoll 发现后自动对齐
	if (ALDWeatherSystem* System = WeatherSystem.Get())
	{
		ApplyWeatherVisuals(System->CurrentWeather, /*bInstant=*/true);
	}
	else
	{
		ApplyWeatherVisuals(ELDWeather::Clear, /*bInstant=*/true);
	}
	SetActorLocation(FollowLocation());
	GetWorldTimerManager().SetTimer(SlowPollTimer, this,
		&ALDWeatherVisuals::SlowPoll, SlowPollIntervalSeconds,
		/*bLoop=*/true, SlowPollIntervalSeconds);
}

void ALDWeatherVisuals::EndPlay(const EEndPlayReason::Type EndPlayReason)
{
	GetWorldTimerManager().ClearTimer(SlowPollTimer);
	GetWorldTimerManager().ClearTimer(UpdateTimer);
	FCoreDelegates::ApplicationWillEnterBackgroundDelegate
		.Remove(BackgroundDelegateHandle);
	FCoreDelegates::ApplicationHasEnteredForegroundDelegate
		.Remove(ForegroundDelegateHandle);
	if (ALDWeatherSystem* System = WeatherSystem.Get())
	{
		System->OnWeatherChanged.RemoveDynamic(
			this, &ALDWeatherVisuals::HandleWeatherChanged);
	}
	// 恢复关卡雾基线：本 Actor 销毁/切关后不把恶劣天气雾留给关卡
	// （血月染红/酸雨染黄绿同理清零；基线本身不含染色，WriteFog
	// 直接恢复。雨丝 MID 随本 Actor 销毁，不用恢复颜色）
	BloodMoonFogTint01 = 0.f;
	AcidRainTint01 = 0.f;
	AcidRainTintTarget = 0.f;
	ColdSnapTint01 = 0.f;
	SeasonFogBlend01 = 0.f;
	SeasonFogDensityScale = 1.f;
	if (bFogBaselineCaptured)
	{
		WriteFog(FogBaseline);
	}
	Super::EndPlay(EndPlayReason);
}

void ALDWeatherVisuals::BindWeatherSystem(ALDWeatherSystem* InWeatherSystem)
{
	if (ALDWeatherSystem* Old = WeatherSystem.Get())
	{
		Old->OnWeatherChanged.RemoveDynamic(
			this, &ALDWeatherVisuals::HandleWeatherChanged);
	}
	WeatherSystem = InWeatherSystem;
	if (InWeatherSystem)
	{
		InWeatherSystem->OnWeatherChanged.AddDynamic(
			this, &ALDWeatherVisuals::HandleWeatherChanged);
		ApplyWeatherVisuals(InWeatherSystem->CurrentWeather, /*bInstant=*/false);
	}
}

void ALDWeatherVisuals::SetFollowTarget(AActor* InTarget)
{
	FollowTarget = InTarget;
	SetActorLocation(FollowLocation());
}

void ALDWeatherVisuals::ApplyWeatherVisuals(ELDWeather NewWeather, bool bInstant)
{
	VisualWeather = NewWeather;
	// 酸雨进行中强制雨丝（普通天气转晴/雾酸雨也不停，见类注释）
	ParticleIntensityTarget =
		(NewWeather == ELDWeather::Rain || NewWeather == ELDWeather::DustStorm
			|| AcidRainTintTarget > 0.f)
			? 1.f : 0.f;
	if (bInstant)
	{
		ParticleIntensity = ParticleIntensityTarget;
		AcidRainTint01 = AcidRainTintTarget; // 即时对齐不走淡入淡出
		FogCurrent = FogTargetFor(NewWeather);
		WriteFog(FogCurrent);
		ApplyAcidRainRainMaterial();
	}
	if (ParticleIntensityTarget > 0.f)
	{
		EnsureParticleAssets();
	}
	RebuildInstances();
	RefreshTimerState();
}

void ALDWeatherVisuals::HandleWeatherChanged(ELDWeather /*OldWeather*/,
	ELDWeather NewWeather)
{
	ApplyWeatherVisuals(NewWeather, /*bInstant=*/false);
}

void ALDWeatherVisuals::EnsureBoundAndFog()
{
	if (!WeatherSystem.IsValid())
	{
		for (TActorIterator<ALDWeatherSystem> It(GetWorld()); It; ++It)
		{
			BindWeatherSystem(*It);
			break;
		}
	}
	if (!FogComponent.IsValid())
	{
		for (TActorIterator<AExponentialHeightFog> It(GetWorld()); It; ++It)
		{
			if (UExponentialHeightFogComponent* Fog =
				It->FindComponentByClass<UExponentialHeightFogComponent>())
			{
				FogComponent = Fog;
				CaptureFogBaseline(Fog);
				break;
			}
		}
		if (!FogComponent.IsValid())
		{
			// 关卡没摆雾：只剩粒子表现，不崩；create_main_level.py
			// 正常会摆 LD_DustFog，缺了多半是关卡没跑装配
			UE_LOG(LogLDWeatherVisuals, Warning,
				TEXT("[LastDawn][WeatherVisuals] 关卡内未找到 ExponentialHeightFog，天气只剩粒子表现"));
		}
	}
}

void ALDWeatherVisuals::CaptureFogBaseline(UExponentialHeightFogComponent* Fog)
{
	if (bFogBaselineCaptured || !Fog)
	{
		return;
	}
	FogBaseline.Density = Fog->FogDensity;
	FogBaseline.Color = Fog->FogInscatteringColor;
	FogBaseline.MaxOpacity = Fog->FogMaxOpacity;
	FogBaseline.StartDistance = Fog->StartDistance;
	FogCurrent = FogBaseline;
	bFogBaselineCaptured = true;
}

ALDWeatherVisuals::FFogState ALDWeatherVisuals::FogTargetFor(ELDWeather Weather) const
{
	FFogState Target = FogBaseline;
	switch (Weather)
	{
	case ELDWeather::Rain:
		Target.Density = FMath::Max(FogBaseline.Density, RainFogDensity);
		Target.Color = RainFogColor;
		Target.MaxOpacity = BadWeatherFogMaxOpacity;
		Target.StartDistance = BadWeatherFogStartDistance;
		break;
	case ELDWeather::Fog:
		Target.Density = FMath::Max(FogBaseline.Density, FogWeatherDensity);
		Target.Color = FogWeatherColor;
		Target.MaxOpacity = BadWeatherFogMaxOpacity;
		Target.StartDistance = BadWeatherFogStartDistance;
		break;
	case ELDWeather::DustStorm:
		Target.Density = FMath::Max(FogBaseline.Density, DustStormFogDensity);
		Target.Color = DustStormFogColor;
		Target.MaxOpacity = BadWeatherFogMaxOpacity;
		Target.StartDistance = BadWeatherFogStartDistance;
		break;
	default:
		break; // Clear = 关卡基线（尘霾），不另设数值
	}
	// 四季底色（混色优先序最前面：季节 -> 天气 -> 寒潮 ->
	// 酸雨 -> 血月，后混优先）：晴天基线色向季节雾色混全额
	// 已缩放混合比（组件已乘档位/热因子，绝不再缩放），
	// 非晴天天气色只混 0.3 倍（冬雨更冷、夏尘更燥，天气
	// 身份不被季节吞掉）；晴天基线密度乘季节倍率（冬雾
	// 更沉/夏更透），恶劣天气密度绝对值不动，下方寒潮/
	// 酸雨密度地板亦不动（地板靠 Max 兜底、不乘倍率）。
	if (SeasonFogBlend01 > 0.f)
	{
		const float SeasonBlend = FMath::Clamp(SeasonFogBlend01, 0.f, 1.f)
			* (Weather == ELDWeather::Clear ? 1.f : 0.3f);
		Target.Color = FMath::Lerp(Target.Color, SeasonFogColor,
			SeasonBlend);
	}
	if (Weather == ELDWeather::Clear)
	{
		Target.Density = FogBaseline.Density
			* FMath::Max(SeasonFogDensityScale, 0.1f);
	}
	// 寒潮染冷灰蓝（混色优先序：天气色 -> 寒潮 -> 酸雨 ->
	// 血月，后混优先，见头文件）：强度为组件 GetVisualTint01
	// 缓存原值（已含档位/热缩放，绝不再缩放）；颜色按强度
	// 向 ColdSnapFogColor 混合，密度按强度向地板靠拢（只升
	// 不降，天气晴朗而寒潮未停时雾不塌回尘霾基线）。不改
	// 最大不透明度/起始距离（寒潮是冷雾压境、不是恶劣天气
	// 能见度口径，数值见 Docs/ColdSnap.md 接线点 5）。
	if (ColdSnapTint01 > 0.f)
	{
		const float ColdTint = FMath::Clamp(ColdSnapTint01, 0.f, 1.f);
		Target.Color = FMath::Lerp(Target.Color, ColdSnapFogColor,
			ColdTint * FMath::Clamp(ColdSnapFogBlend, 0.f, 1.f));
		Target.Density = FMath::Max(Target.Density,
			FMath::Lerp(FogBaseline.Density, ColdSnapFogDensity, ColdTint));
	}
	// 酸雨染黄绿灰（本类仍是雾唯一写入方，口径见头文件）：颜色
	// 按有效强度向 AcidRainFogColor 混合；密度/最大不透明度/
	// 起始距离按强度向恶劣天气值靠拢（只升不降），天气已转晴而
	// 酸雨未停时雾不塌回尘霾基线。有效强度已含档位/热降级缩放，
	// 流畅档与热降级时染色与雾量同步静默减弱。
	const float AcidTint = AcidRainEffectiveTint01();
	if (AcidTint > 0.f)
	{
		Target.Color = FMath::Lerp(Target.Color, AcidRainFogColor,
			AcidTint * FMath::Clamp(AcidRainFogBlend, 0.f, 1.f));
		Target.Density = FMath::Max(Target.Density,
			FMath::Lerp(FogBaseline.Density, AcidRainFogDensity, AcidTint));
		Target.MaxOpacity = FMath::Max(Target.MaxOpacity,
			FMath::Lerp(FogBaseline.MaxOpacity,
				BadWeatherFogMaxOpacity, AcidTint));
		Target.StartDistance = FMath::Min(Target.StartDistance,
			FMath::Lerp(FogBaseline.StartDistance,
				BadWeatherFogStartDistance, AcidTint));
	}
	// 血月只染颜色（权威划分见头文件）：密度/不透明度/起始距离
	// 保持天气目标不变，颜色按强度向暗红混合。强度为 0 时恒等，
	// 非血月夜行为与接入前逐值一致。
	if (BloodMoonFogTint01 > 0.f)
	{
		const float Blend = FMath::Clamp(BloodMoonFogTint01, 0.f, 1.f)
			* FMath::Clamp(BloodMoonFogBlend, 0.f, 1.f);
		Target.Color = FMath::Lerp(Target.Color, BloodMoonFogColor, Blend);
	}
	return Target;
}

void ALDWeatherVisuals::SetBloodMoonFogTint01(float Intensity01)
{
	const float Clamped = FMath::Clamp(Intensity01, 0.f, 1.f);
	if (FMath::IsNearlyEqual(Clamped, BloodMoonFogTint01, 0.001f))
	{
		return; // 同值重复写（管理器 2s 节拍）不重启过渡定时器
	}
	BloodMoonFogTint01 = Clamped;
	// 雾颜色目标已变：按需启 30Hz 过渡（RefreshTimerState 内含
	// 颜色未 settled 判定），过渡完自动停表，不常驻
	if (GetWorld())
	{
		RefreshTimerState();
	}
}

void ALDWeatherVisuals::RefreshAcidRainTarget()
{
	// 发现主角酸雨组件（弱引用失效/主角重生后自动重找；找不到
	// 时目标保持 0，酸雨视觉静默不启用）。只读 IsAcidRaining，
	// 不绑委托：SlowPoll 2s 发现开始、30Hz 更新中复查结束，
	// 延迟远小于 5s 淡入淡出时间常数，体感无差。
	if (!AcidRainComponent.IsValid())
	{
		if (APawn* Pawn = UGameplayStatics::GetPlayerPawn(this, 0))
		{
			AcidRainComponent =
				Pawn->FindComponentByClass<ULDAcidRainComponent>();
		}
	}
	const float NewTarget = (AcidRainComponent.IsValid()
		&& AcidRainComponent->IsAcidRaining()) ? 1.f : 0.f;
	if (NewTarget == AcidRainTintTarget)
	{
		return;
	}
	AcidRainTintTarget = NewTarget;
	if (NewTarget > 0.f)
	{
		EnsureParticleAssets(); // 酸雨强制雨丝，粒子资产提前备好
		ParticleIntensityTarget = 1.f;
		RebuildInstances();
	}
	else if (VisualWeather != ELDWeather::Rain
		&& VisualWeather != ELDWeather::DustStorm)
	{
		// 酸雨结束且普通天气无粒子：雨丝随强度淡出后停（雾色
		// 淡出由 RefreshTimerState 的强度未 settled 判定保活）
		ParticleIntensityTarget = 0.f;
	}
	if (GetWorld())
	{
		RefreshTimerState();
	}
}

void ALDWeatherVisuals::RefreshColdSnapTint()
{
	// 发现主角寒潮组件（弱引用失效/主角重生后自动重找；
	// 找不到时强度保持 0，寒潮雾色静默不启用）。只读
	// GetVisualTint01 原值缓存——组件已乘档位/热缩放并做
	// 强度平滑（预告预爬升/开场爬升/收尾淡出），本类不再
	// 缩放、不再平滑，雾过渡的指数趋近只做最后一层柔化。
	// SlowPoll 2s 发现变化、30Hz 更新中复查跟随爬升。
	if (!ColdSnapComponent.IsValid())
	{
		if (APawn* Pawn = UGameplayStatics::GetPlayerPawn(this, 0))
		{
			ColdSnapComponent =
				Pawn->FindComponentByClass<ULDColdSnapComponent>();
		}
	}
	const float NewTint = ColdSnapComponent.IsValid()
		? FMath::Clamp(ColdSnapComponent->GetVisualTint01(), 0.f, 1.f)
		: 0.f;
	if (FMath::Abs(NewTint - ColdSnapTint01) < 0.005f)
	{
		// 微小变化不重启过渡；但归零必须落到真 0，防残留
		// 一丝冷色停在雾上（同酸雨 settled 口径）
		if (NewTint <= 0.f) ColdSnapTint01 = 0.f;
		return;
	}
	ColdSnapTint01 = NewTint;
	if (GetWorld())
	{
		RefreshTimerState(); // 雾色目标已变，启 30Hz 过渡
	}
}

void ALDWeatherVisuals::RefreshSeasonFog()
{
	// 发现主角四季组件（弱引用失效/主角重生后自动重找；
	// 找不到时混合比保持 0、密度倍率保持 1，季节底色
	// 静默不启用、行为与接线前一致）。只读三件查询原值
	// 缓存——混合比已含档位/热缩放、换季过渡已在组件内
	// 插值，本类不再缩放、不再平滑，雾过渡的指数趋近只
	// 做最后一层柔化。SlowPoll 2s 发现换季/档位变化、
	// 30Hz 更新中复查跟随过渡插值。
	if (!SeasonComponent.IsValid())
	{
		if (APawn* Pawn = UGameplayStatics::GetPlayerPawn(this, 0))
		{
			SeasonComponent =
				Pawn->FindComponentByClass<ULDSeasonComponent>();
		}
	}
	FLinearColor NewColor = SeasonFogColor;
	float NewBlend = 0.f;
	float NewDensityScale = 1.f;
	if (ULDSeasonComponent* Season = SeasonComponent.Get())
	{
		NewColor = Season->GetSeasonFogColor();
		NewBlend = FMath::Clamp(Season->GetSeasonFogBlend01(), 0.f, 1.f);
		NewDensityScale = FMath::Max(Season->GetSeasonFogDensityScale(), 0.1f);
	}
	const float ColorDelta = FMath::Max3(
		FMath::Abs(NewColor.R - SeasonFogColor.R),
		FMath::Abs(NewColor.G - SeasonFogColor.G),
		FMath::Abs(NewColor.B - SeasonFogColor.B));
	if (ColorDelta < 0.002f
		&& FMath::Abs(NewBlend - SeasonFogBlend01) < 0.002f
		&& FMath::Abs(NewDensityScale - SeasonFogDensityScale) < 0.002f)
	{
		return; // 微小变化不重启过渡（换季插值靠累计差触发）
	}
	SeasonFogColor = NewColor;
	SeasonFogBlend01 = NewBlend;
	SeasonFogDensityScale = NewDensityScale;
	if (GetWorld())
	{
		RefreshTimerState(); // 雾色目标已变，启 30Hz 过渡
	}
}

float ALDWeatherVisuals::AcidRainEffectiveTint01() const
{
	// 档位缩放：流畅档减弱保帧、极致档略强（手动档才成立）；
	// 热降级静默减弱（不弹窗，同粒子预算口径）。均衡档=1，
	// 默认档口径不变（1920x864~2218x1024 动态、60 帧不烫）。
	float Factor = 1.f;
	switch (ULDQualitySettings::GetCurrentTier())
	{
	case ELDQualityTier::Smooth:  Factor = 0.6f;  break;
	case ELDQualityTier::Extreme: Factor = 1.15f; break;
	default: break;
	}
	switch (ULDQualitySettings::GetThermalStep())
	{
	case 1: Factor *= 0.85f; break;
	case 2: Factor *= 0.7f;  break;
	case 3: Factor *= 0.55f; break;
	default: break;
	}
	return FMath::Clamp(AcidRainTint01 * Factor, 0.f, 1.f);
}

void ALDWeatherVisuals::ApplyAcidRainRainMaterial()
{
	if (!RainMaterial)
	{
		return; // 粒子资产未就绪/回退只调雾：染色跳过，雾色照常
	}
	const float Tint = AcidRainEffectiveTint01();
	if (FMath::Abs(Tint - AppliedAcidRainMaterialTint) < 0.01f)
	{
		return; // 变化太小不写材质参数（30Hz 更新中调用）
	}
	AppliedAcidRainMaterialTint = Tint;
	RainMaterial->SetVectorParameterValue(TEXT("GhostColor"),
		FMath::Lerp(RainColor, AcidRainColor, Tint));
	RainMaterial->SetScalarParameterValue(TEXT("Opacity"),
		FMath::Lerp(RainOpacity, AcidRainOpacity, Tint));
}

void ALDWeatherVisuals::WriteFog(const FFogState& State)
{
	UExponentialHeightFogComponent* Fog = FogComponent.Get();
	if (!Fog)
	{
		return;
	}
	Fog->FogDensity = State.Density;
	Fog->FogInscatteringColor = State.Color;
	Fog->FogMaxOpacity = State.MaxOpacity;
	Fog->StartDistance = State.StartDistance;
	Fog->MarkRenderStateDirty();
}

void ALDWeatherVisuals::EnsureParticleAssets()
{
	if (bParticleAssetsTried)
	{
		return;
	}
	bParticleAssetsTried = true; // 只试一次：失败不重试、不刷日志

	// 引擎 Cube 拉长成雨丝/尘线（100cm 立方体，实例缩放定形）；
	// 不依赖导入网格，首包零新增
	UStaticMesh* Cube = LoadObject<UStaticMesh>(
		nullptr, TEXT("/Engine/BasicShapes/Cube.Cube"));
	UMaterialInterface* Parent = ParticleParentMaterial.LoadSynchronous();
	if (!Cube || !Parent)
	{
		UE_LOG(LogLDWeatherVisuals, Warning,
			TEXT("[LastDawn][WeatherVisuals] 粒子网格/半透明材质未加载（Cube=%s 材质=%s），回退只调雾参数"),
			Cube ? TEXT("ok") : TEXT("missing"),
			*ParticleParentMaterial.ToSoftObjectPath().ToString());
		return;
	}
	RainMesh->SetStaticMesh(Cube);
	DustMesh->SetStaticMesh(Cube);
	RainMaterial = UMaterialInstanceDynamic::Create(Parent, this);
	DustMaterial = UMaterialInstanceDynamic::Create(Parent, this);
	if (!RainMaterial || !DustMaterial)
	{
		return;
	}
	// 雨丝颜色/不透明度按当前酸雨强度写入（无酸雨即普通雨色；
	// 中途生成且酸雨进行中直接带黄绿，不闪一帧普通雨色）
	AppliedAcidRainMaterialTint = -1.f;
	ApplyAcidRainRainMaterial();
	DustMaterial->SetVectorParameterValue(TEXT("GhostColor"), DustColor);
	DustMaterial->SetScalarParameterValue(TEXT("Opacity"), DustOpacity);
	// Kenney CC0 粒子贴图软引用：材质带同名贴图参数才生效（现 ghost
	// 母材质无贴图参数，写入无副作用）；资产未导入时静默跳过
	auto TrySetTexture = [](UMaterialInstanceDynamic* Mid,
		TSoftObjectPtr<UTexture2D>& SoftTex)
	{
		if (UTexture2D* Tex = SoftTex.LoadSynchronous())
		{
			Mid->SetTextureParameterValue(TEXT("ParticleTexture"), Tex);
			Mid->SetTextureParameterValue(TEXT("BaseColorTexture"), Tex);
			Mid->SetTextureParameterValue(TEXT("DiffuseTexture"), Tex);
		}
	};
	TrySetTexture(RainMaterial, RainTexture);
	TrySetTexture(DustMaterial, DustTexture);
	RainMesh->SetMaterial(0, RainMaterial);
	DustMesh->SetMaterial(0, DustMaterial);
	bParticlesUsable = true;
}

int32 ALDWeatherVisuals::BudgetFor(bool bRain) const
{
	float Factor = 1.f;
	switch (ULDQualitySettings::GetCurrentTier())
	{
	case ELDQualityTier::Smooth:  Factor = 0.5f; break; // 流畅档减半
	case ELDQualityTier::Extreme: Factor = 1.6f; break; // 极致档手动
	default: break;                                     // 均衡档基数
	}
	// 热降级静默减量（不弹窗）：步数越高粒子越少，雾参数不动
	switch (ULDQualitySettings::GetThermalStep())
	{
	case 1: Factor *= 0.75f; break;
	case 2: Factor *= 0.5f;  break;
	case 3: Factor *= 0.3f;  break;
	default: break;
	}
	const int32 Base = bRain ? RainCountBalanced : DustCountBalanced;
	const int32 Cap = bRain ? RainCountHardCap : DustCountHardCap;
	return FMath::Clamp(FMath::RoundToInt(Base * Factor), 0, Cap);
}

void ALDWeatherVisuals::RebuildInstances()
{
	if (!bParticlesUsable)
	{
		return;
	}
	const int32 RainBudget = BudgetFor(true);
	const int32 DustBudget = BudgetFor(false);
	if (RainBudget == AppliedRainBudget && DustBudget == AppliedDustBudget
		&& RainParticles.Num() == RainBudget)
	{
		return; // 预算没变不重建（SlowPoll 每 2s 会走到这里）
	}
	AppliedRainBudget = RainBudget;
	AppliedDustBudget = DustBudget;

	auto SeedParticles = [this](TArray<FParticleState>& Particles, int32 Count,
		bool bRain)
	{
		Particles.Reset(Count);
		for (int32 i = 0; i < Count; ++i)
		{
			FParticleState P;
			P.Pos = FVector(
				FMath::FRandRange(-ParticleBoxRadius, ParticleBoxRadius),
				FMath::FRandRange(-ParticleBoxRadius, ParticleBoxRadius),
				bRain ? FMath::FRandRange(-100.f, RainBoxHeight)
					  : FMath::FRandRange(-40.f, 520.f));
			P.SpeedScale = FMath::FRandRange(0.8f, 1.25f);
			P.SizeScale = FMath::FRandRange(0.7f, 1.4f);
			P.Phase = FMath::FRandRange(0.f, 2.f * PI);
			Particles.Add(P);
		}
	};
	SeedParticles(RainParticles, RainBudget, true);
	SeedParticles(DustParticles, DustBudget, false);
	RainMesh->ClearInstances();
	DustMesh->ClearInstances();
	TArray<FTransform> Identity;
	Identity.Init(FTransform(FVector(0.f, 0.f, -100000.f)), FMath::Max(RainBudget, DustBudget));
	if (RainBudget > 0)
	{
		RainMesh->AddInstances(
			TArray<FTransform>(Identity.GetData(), RainBudget), false);
	}
	if (DustBudget > 0)
	{
		DustMesh->AddInstances(
			TArray<FTransform>(Identity.GetData(), DustBudget), false);
	}
	StepParticles(0.f); // 立即摆到种子位置，避免首帧全堆在地下
}

void ALDWeatherVisuals::StepParticles(float DeltaSeconds)
{
	if (!bParticlesUsable || bInBackground)
	{
		return;
	}
	// 酸雨期间强制雨丝（普通天气转晴/雾也不停）；沙尘暴粒子在
	// 酸雨强度未退时让位，避免雨尘同屏。避雨隐藏口径不变。
	const bool bShowRain = (VisualWeather == ELDWeather::Rain
		|| AcidRainTint01 > 0.01f)
		&& ParticleIntensity > 0.01f && !bSheltered;
	const bool bShowDust = VisualWeather == ELDWeather::DustStorm
		&& AcidRainTint01 <= 0.01f
		&& ParticleIntensity > 0.01f && !bSheltered;
	RainMesh->SetVisibility(bShowRain);
	DustMesh->SetVisibility(bShowDust);
	if (!bShowRain && !bShowDust)
	{
		return;
	}
	FVector2D Wind = WindDirection;
	if (!Wind.Normalize())
	{
		Wind = FVector2D(1.f, 0.f);
	}
	const float Radius = ParticleBoxRadius;

	if (bShowRain && RainParticles.Num() > 0)
	{
		const int32 Active = FMath::Clamp(
			FMath::RoundToInt(RainParticles.Num() * ParticleIntensity),
			0, RainParticles.Num());
		// 雨丝倾角：风速分量/落速，约 10~15 度
		const float PitchDeg = FMath::RadiansToDegrees(
			FMath::Atan2(RainFallSpeed * 0.22f, RainFallSpeed));
		const FRotator RainRot(-PitchDeg,
			FMath::RadiansToDegrees(FMath::Atan2(Wind.Y, Wind.X)), 0.f);
		TArray<FTransform> Transforms;
		Transforms.Reserve(RainParticles.Num());
		for (int32 i = 0; i < RainParticles.Num(); ++i)
		{
			FParticleState& P = RainParticles[i];
			if (DeltaSeconds > 0.f)
			{
				P.Pos.Z -= RainFallSpeed * P.SpeedScale * DeltaSeconds;
				P.Pos.X += Wind.X * RainFallSpeed * 0.22f * DeltaSeconds;
				P.Pos.Y += Wind.Y * RainFallSpeed * 0.22f * DeltaSeconds;
				if (P.Pos.Z < -120.f)
				{
					P.Pos.Z = RainBoxHeight;
					P.Pos.X = FMath::FRandRange(-Radius, Radius);
					P.Pos.Y = FMath::FRandRange(-Radius, Radius);
				}
				if (P.Pos.X > Radius) P.Pos.X -= 2.f * Radius;
				if (P.Pos.X < -Radius) P.Pos.X += 2.f * Radius;
				if (P.Pos.Y > Radius) P.Pos.Y -= 2.f * Radius;
				if (P.Pos.Y < -Radius) P.Pos.Y += 2.f * Radius;
			}
			const float S = (i < Active) ? P.SizeScale : 0.f;
			Transforms.Add(FTransform(RainRot, P.Pos,
				FVector(0.016f * S, 0.016f * S, 0.62f * S)));
		}
		RainMesh->BatchUpdateInstancesTransforms(0, Transforms,
			/*bWorldSpace=*/false, /*bMarkRenderStateDirty=*/true,
			/*bTeleport=*/true);
	}

	if (bShowDust && DustParticles.Num() > 0)
	{
		const int32 Active = FMath::Clamp(
			FMath::RoundToInt(DustParticles.Num() * ParticleIntensity),
			0, DustParticles.Num());
		const float YawDeg =
			FMath::RadiansToDegrees(FMath::Atan2(Wind.Y, Wind.X));
		const double Now = GetWorld()->GetTimeSeconds();
		TArray<FTransform> Transforms;
		Transforms.Reserve(DustParticles.Num());
		for (int32 i = 0; i < DustParticles.Num(); ++i)
		{
			FParticleState& P = DustParticles[i];
			if (DeltaSeconds > 0.f)
			{
				const float Speed = DustWindSpeed * P.SpeedScale;
				P.Pos.X += Wind.X * Speed * DeltaSeconds;
				P.Pos.Y += Wind.Y * Speed * DeltaSeconds;
				// 沿风向回卷到上风侧，盒内密度恒定
				const float Along = P.Pos.X * Wind.X + P.Pos.Y * Wind.Y;
				if (Along > Radius)
				{
					P.Pos.X -= Wind.X * 2.f * Radius;
					P.Pos.Y -= Wind.Y * 2.f * Radius;
					P.Pos.Z = FMath::FRandRange(-40.f, 520.f);
				}
			}
			// 上下浮动：尘线不是贴地滑行
			FVector Pos = P.Pos;
			Pos.Z += FMath::Sin(static_cast<float>(Now) * 1.7f + P.Phase) * 26.f;
			const float S = (i < Active) ? P.SizeScale : 0.f;
			Transforms.Add(FTransform(FRotator(0.f, YawDeg, 0.f), Pos,
				FVector(1.15f * S, 0.055f * S, 0.055f * S)));
		}
		DustMesh->BatchUpdateInstancesTransforms(0, Transforms,
			/*bWorldSpace=*/false, /*bMarkRenderStateDirty=*/true,
			/*bTeleport=*/true);
	}
}

void ALDWeatherVisuals::UpdateVisuals()
{
	UWorld* World = GetWorld();
	if (!World || World->IsPaused() || bInBackground)
	{
		return; // 暂停/后台：画面冻结口径，恢复后 LastUpdateTime 重置防跳变
	}
	const double Now = World->GetTimeSeconds();
	const float Delta = (LastUpdateTime > 0.0)
		? FMath::Clamp(static_cast<float>(Now - LastUpdateTime), 0.f, 0.1f)
		: UpdateIntervalSeconds;
	LastUpdateTime = Now;

	SetActorLocation(FollowLocation());

	// 酸雨目标复查（雨停即时收尾，不等 SlowPoll）+ 强度指数
	// 趋近目标平滑淡入淡出；雨丝染色随有效强度同步混合
	RefreshAcidRainTarget();
	const float AcidAlpha = 1.f - FMath::Exp(
		-Delta / FMath::Max(AcidRainTransitionTauSeconds, 0.1f));
	AcidRainTint01 = FMath::Lerp(AcidRainTint01, AcidRainTintTarget, AcidAlpha);
	if (FMath::Abs(AcidRainTint01 - AcidRainTintTarget) < 0.005f)
	{
		AcidRainTint01 = AcidRainTintTarget;
	}
	ApplyAcidRainRainMaterial();
	// 寒潮强度复查（跟随组件强度爬升/收尾，不等 SlowPoll；
	// 只读缓存组件的已缩放原值，见 RefreshColdSnapTint）
	RefreshColdSnapTint();
	// 四季底色复查（换季过渡插值跟随，不等 SlowPoll；
	// 组件查询读缓存+常数次插值，30Hz 复查零负担）
	RefreshSeasonFog();

	// 雾/粒子强度指数趋近目标（帧率无关）
	const float Alpha = 1.f - FMath::Exp(-Delta / FMath::Max(TransitionTauSeconds, 0.1f));
	const FFogState Target = FogTargetFor(VisualWeather);
	FogCurrent.Density = FMath::Lerp(FogCurrent.Density, Target.Density, Alpha);
	FogCurrent.Color = FMath::Lerp(FogCurrent.Color, Target.Color, Alpha);
	FogCurrent.MaxOpacity = FMath::Lerp(FogCurrent.MaxOpacity, Target.MaxOpacity, Alpha);
	FogCurrent.StartDistance = FMath::Lerp(FogCurrent.StartDistance, Target.StartDistance, Alpha);
	WriteFog(FogCurrent);
	ParticleIntensity = FMath::Lerp(
		ParticleIntensity, ParticleIntensityTarget, Alpha);
	if (FMath::Abs(ParticleIntensity - ParticleIntensityTarget) < 0.005f)
	{
		ParticleIntensity = ParticleIntensityTarget;
	}
	StepParticles(Delta);
	RefreshTimerState();
}

void ALDWeatherVisuals::RefreshTimerState()
{
	// 雾 settled 须含颜色：血月染红是纯颜色变化，密度不变，
	// 只看密度会在染红中途误停 30Hz 过渡、雾色停在半途
	const FFogState FogTarget = FogTargetFor(VisualWeather);
	const float ColorDelta = FMath::Max3(
		FMath::Abs(FogCurrent.Color.R - FogTarget.Color.R),
		FMath::Abs(FogCurrent.Color.G - FogTarget.Color.G),
		FMath::Abs(FogCurrent.Color.B - FogTarget.Color.B));
	const bool bFogSettled =
		FMath::Abs(FogCurrent.Density - FogTarget.Density) < 0.0002f
		&& ColorDelta < 0.01f;
	const bool bIntensitySettled =
		FMath::Abs(ParticleIntensity - ParticleIntensityTarget) < 0.005f;
	const bool bParticlesActive = ParticleIntensityTarget > 0.f
		|| ParticleIntensity > 0.01f;
	// 酸雨强度未追上目标（淡入/淡出中）也要保活 30Hz：纯雾色
	// 变化时粒子可能已停，只看雾 settled 会在染色半途停表
	const bool bAcidSettled =
		FMath::Abs(AcidRainTint01 - AcidRainTintTarget) < 0.005f;
	const bool bNeedUpdate = !bInBackground
		&& (bParticlesActive || !bFogSettled || !bIntensitySettled
			|| !bAcidSettled);
	FTimerManager& Timers = GetWorldTimerManager();
	if (bNeedUpdate && !Timers.IsTimerActive(UpdateTimer))
	{
		LastUpdateTime = 0.0;
		Timers.SetTimer(UpdateTimer, this, &ALDWeatherVisuals::UpdateVisuals,
			UpdateIntervalSeconds, /*bLoop=*/true, 0.f);
	}
	else if (!bNeedUpdate && Timers.IsTimerActive(UpdateTimer))
	{
		// 晴天/雾天且过渡完成：停 30Hz，只剩 2s 巡检（手机省电）
		Timers.ClearTimer(UpdateTimer);
		RainMesh->SetVisibility(false);
		DustMesh->SetVisibility(false);
	}
}

void ALDWeatherVisuals::SlowPoll()
{
	EnsureBoundAndFog();
	RefreshAcidRainTarget(); // 酸雨开始靠这里发现（2s 内），结束另有 30Hz 复查
	RefreshColdSnapTint(); // 寒潮开始/预告靠这里发现（2s 内），爬升另有 30Hz 复查
	RefreshSeasonFog(); // 换季/档位热缩放变化靠这里发现（2s 内），过渡另有 30Hz 复查
	// 画质档/热降级变化：预算变了才重建实例（RebuildInstances 内判等）；
	// 酸雨染色缩放同理顺带刷新（有效强度变了才写材质参数）
	if (ParticleIntensityTarget > 0.f)
	{
		EnsureParticleAssets();
	}
	ApplyAcidRainRainMaterial();
	RebuildInstances();
	const FVector Follow = FollowLocation();
	SetActorLocation(Follow);
	const bool bWasSheltered = bSheltered;
	bSheltered = IsSheltered(Follow);
	if (bSheltered != bWasSheltered)
	{
		StepParticles(0.f); // 进屋/出屋立即显隐，不等下一拍更新
	}
	RefreshTimerState();
}

FVector ALDWeatherVisuals::FollowLocation() const
{
	if (AActor* Target = FollowTarget.Get())
	{
		return Target->GetActorLocation();
	}
	if (APawn* Pawn = UGameplayStatics::GetPlayerPawn(this, 0))
	{
		return Pawn->GetActorLocation();
	}
	return GetActorLocation(); // 玩家未生成：原地等 SlowPoll 对齐
}

bool ALDWeatherVisuals::IsSheltered(const FVector& PawnLocation) const
{
	// 头顶 15m 内有静态遮挡视为室内/棚下：雨尘粒子隐藏，雾照常。
	// 2s 一次单射线，手机开销可忽略；误判（桥下/树冠）只影响粒子
	FHitResult Hit;
	FCollisionQueryParams Params(SCENE_QUERY_STAT(LDWeatherShelter), false);
	if (APawn* Pawn = UGameplayStatics::GetPlayerPawn(this, 0))
	{
		Params.AddIgnoredActor(Pawn);
	}
	Params.AddIgnoredActor(this);
	return GetWorld()->LineTraceSingleByChannel(Hit,
		PawnLocation + FVector(0.f, 0.f, 220.f),
		PawnLocation + FVector(0.f, 0.f, 1500.f),
		ECC_WorldStatic, Params);
}

void ALDWeatherVisuals::OnApplicationWillEnterBackground()
{
	bInBackground = true;
	GetWorldTimerManager().ClearTimer(UpdateTimer);
	RainMesh->SetVisibility(false);
	DustMesh->SetVisibility(false);
}

void ALDWeatherVisuals::OnApplicationHasEnteredForeground()
{
	bInBackground = false;
	LastUpdateTime = 0.0; // 防后台时长被算进过渡/粒子步进
	RefreshAcidRainTarget(); // 回前台对齐酸雨状态（后台定时器暂停，一般不变）
	RefreshColdSnapTint(); // 回前台对齐寒潮雾色（同上）
	RefreshSeasonFog(); // 回前台对齐四季底色（同上）
	// 后台期间天气可能已变（定时器暂停口径下一般不变，仍对齐一次）
	if (ALDWeatherSystem* System = WeatherSystem.Get())
	{
		if (System->CurrentWeather != VisualWeather)
		{
			ApplyWeatherVisuals(System->CurrentWeather, /*bInstant=*/true);
		}
	}
	SetActorLocation(FollowLocation());
	StepParticles(0.f);
	RefreshTimerState();
}

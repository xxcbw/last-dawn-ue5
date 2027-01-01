#pragma once
#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "TimerManager.h"
#include "World/LDWeatherSystem.h"
#include "LDWeatherVisuals.generated.h"

class ALDWeatherSystem;
class ULDAcidRainComponent;
class ULDColdSnapComponent;
class ULDSeasonComponent;
class UExponentialHeightFogComponent;
class UInstancedStaticMeshComponent;
class UMaterialInstanceDynamic;
class UMaterialInterface;
class USceneComponent;
class UTexture2D;

// ============================================================================
// 天气视觉表现（手机架构，UE5.5 代码，未编译验证——本机无 UE）
// - 只读监听 ALDWeatherSystem::OnWeatherChanged（该类已有动态多播委托，
//   不改 WeatherSystem 文件、不轮询天气状态）；找不到天气系统时由 2s
//   低频定时器重试发现，找到后绑定并按当前天气立即对齐。
// - 不引入 Niagara（工程故意不加 Niagara 插件保首包）：雨丝/尘粒用
//   InstancedStaticMesh 轻量粒子（引擎 Cube 拉长成雨丝/尘线，一次
//   BatchUpdateInstancesTransforms 批量更新），雾用关卡现成
//   ExponentialHeightFog（create_main_level.py 摆的 LD_DustFog）的
//   密度/内散射色/最大不透明度/起始距离平滑过渡。
// - 本 Actor 跟随玩家 Pawn 位置（不跟旋转，风向世界恒定），粒子只在
//   玩家周围盒内循环，不铺满全图。头顶有遮挡（1 次/2s 向上射线）时
//   隐藏粒子（进屋不下雨），雾参数照常（室内雾感由关卡雾决定）。
// - 粒子预算封顶：均衡档雨 320 / 尘 200（默认值，EditAnywhere 可调），
//   流畅档减半，极致档 x1.6 且不超硬上限；热降级步数 1/2/3 再乘
//   0.75/0.5/0.3 静默减量（读 ULDQualitySettings 现有接口，2s 一拍
//   检查变化，无弹窗）。默认均衡档口径不变：1920x864~2218x1024
//   动态、近景 2K、阴影 2048、60 帧不烫；本类不改分辨率/阴影 CVar。
// - 无 Tick：粒子/雾过渡进行时才开 30Hz 定时器，晴天且过渡完成即停，
//   只剩 2s 低频巡检（发现天气系统/雾、画质热档变化、遮挡检测）。
//   游戏暂停时定时器随 World 暂停；切后台隐藏粒子并停更新定时器，
//   回前台按当前天气恢复（口径同 LDAudioManager 切后台静音）。
// - 资产缺失静默回退：天气专用半透明父材质
//   M_Weather_Particle（create_weather_material.py 生成，装配
//   第 12 步；Translucent/Unlit/双面，参数 GhostColor/Opacity/
//   ParticleTexture，参数名沿用 ghost 口径代码零改动）或引擎
//   Cube 加载失败时只调雾参数、不显示粒子、不崩。Kenney
//   Particle/Smoke 贴图走软引用写入 ParticleTexture 参数
//   （另写 BaseColorTexture/DiffuseTexture 两个别名，无同名参数
//   时 MID 写入无副作用）；Kenney 贴图未导入时材质默认软边贴图
//   T_LD_WeatherSoftDot 兜底，粒子为软边色块、不棋盘格。
// - EndPlay 恢复雾基线（关卡原值），避免 Actor 销毁/切关后雾停在
//   恶劣天气数值上。雾基线在首次找到雾组件时捕获，假定当时为关卡
//   晴天尘霾基线（LD_DustFog 密度 0.0040 灰黄）；若集成方在恶劣
//   天气中途才生成本 Actor，基线会被污染，晴天回不到原尘霾——
//   集成时应在关卡开始/晴天生成（见返回的集成说明）。
// 集成（主线做，本类不自生成）：GameMode 或关卡摆放 1 个本 Actor，
// 位置任意（运行时跟随玩家）；可选调 BindWeatherSystem/SetFollowTarget
// 显式指定，不调则自动发现关卡内第一个 ALDWeatherSystem 与玩家 Pawn。
//
// 血月雾色（2027-01-01 血月视觉批，唯一新增的外部接口）：
// ALDBloodMoonManager 以 2s 节拍调 SetBloodMoonFogTint01(强度)，
// 本类仍是雾的唯一写入方——权威划分写死：雾密度/最大不透明度/
// 起始距离恒由天气决定（血月不改，能见度口径不变），雾颜色 =
// 天气目标色按强度向 BloodMoonFogColor 混合（满强度混
// BloodMoonFogBlend，保留一点天气色身份）。只改颜色参数、不加
// 粒子/光源，流畅档与热降级零新增负载；强度回 0 即平滑恢复天气
// 色/尘霾基线。环境光（SkyLight/DirectionalLight 颜色）不在本类
// 管辖，由血月管理器直接染（昼夜系统只写光强不写颜色，不打架）。
//
// 酸雨视觉（2027-01-01 酸雨视觉/音效批）：酸雨事件逻辑在主角
// ULDAcidRainComponent（Systems/LDAcidRainComponent.h），本类在既有
// 2s SlowPoll 里发现主角该组件并读 IsAcidRaining（30Hz 更新运行中
// 顺带复查，雨停即时收尾），不新增定时器/Tick、不绑委托（主角
// 重生换组件也不用重绑）。表现三件：①雾染黄绿灰（仍由本类唯一
// 写入雾，与血月染红同口径：酸雨先混、血月后混，两者调度互斥
// 白天/血月夜，万一同现血月色优先；酸雨另把雾密度/不透明度/
// 起始距离按强度向恶劣天气值靠拢，天气已转晴而酸雨未停时雾不
// 塌回尘霾基线）；②雨幕复用既有雨丝 ISM 粒子并改黄绿色+略提
// 不透明度，酸雨期间强制显示雨丝（普通天气转晴/雾也不停，沙尘
// 暴粒子让位），预算仍走 BudgetFor 档位/热降级缩放；③强度
// AcidRainTint01 向目标指数趋近（tau 约 5s）平滑淡入淡出，结束
// 自动恢复天气色/普通雨色。档位缩放：流畅档染雾/染色强度 x0.6、
// 极致档 x1.15（钳 1），热降级步数 1/2/3 再乘 0.85/0.7/0.55 静默
// 减弱（粒子数另有既有缩放），不弹窗。地面腐蚀水洼反光未做
// （需地面高度/材质配合，性价比低，见 Docs/AcidRain.md 未接项）；
// 环境光颜色不染（血月管理器是光色写入方，避免双写，雾色+雨丝
// 已够辨识）。音效走 LDAudioManager 酸雨循环层，不在本类。
//
// 寒潮雾色（2027-01-01 集成批）：寒潮逻辑在主角
// ULDColdSnapComponent，本类在既有 2s SlowPoll（30Hz 更新运行中
// 顺带复查）读其 GetVisualTint01——该值已含档位/热降级缩放与
// 强度平滑，本类绝不再缩放一遍。雾混冷灰蓝、密度地板略高于
// 酸雨（寒潮雾更沉），不加粒子（寒风尘粒未做）、不染环境光。
// 混色优先序写死：天气色 -> 寒潮 -> 酸雨 -> 血月（后混优先；
// 三者调度互斥，万一同现血月最优先，与既有酸雨先混血月后混
// 一致）。风声走 LDAudioManager::SetWindIntensity（GameMode
// 节拍驱动），不在本类。
//
// 四季雾色底色（2027-01-01 集成批）：季节逻辑在主角
// ULDSeasonComponent，本类既有 2s SlowPoll（30Hz 更新运行中
// 顺带复查）缓存其 GetSeasonFogColor/GetSeasonFogBlend01
// （已含档位/热缩放，绝不再缩放）/GetSeasonFogDensityScale，
// 不绑委托（重生换组件自查口径同酸雨/寒潮）。完整优先序：
// 季节底色 -> 天气 -> 寒潮 -> 酸雨 -> 血月（后混优先）。
// 季节只染晴天基线全额、非晴天天气色只混 Blend*0.3（天气
// 身份不被季节吞掉）；晴天基线密度乘密度倍率，恶劣天气
// 绝对值与寒潮/酸雨密度地板不动。换季过渡已在组件内插值，
// 本类不另平滑。找不到组件时混合比 0/倍率 1，行为与接线前
// 一致。太阳光色温不在本类（昼夜系统白天写、血月夜覆盖）。
// ============================================================================
UCLASS()
class LASTDAWN_API ALDWeatherVisuals : public AActor
{
	GENERATED_BODY()
public:
	ALDWeatherVisuals();
	virtual void BeginPlay() override;
	virtual void EndPlay(const EEndPlayReason::Type EndPlayReason) override;

	// 显式指定天气系统（集成方已有引用时调，免自动发现；可重复调，
	// 旧绑定自动解绑）。传 nullptr 等于解绑并回到自动发现。
	UFUNCTION(BlueprintCallable, Category="WeatherVisuals")
	void BindWeatherSystem(ALDWeatherSystem* InWeatherSystem);
	// 显式指定跟随目标（默认玩家 Pawn 0 号）；传 nullptr 恢复默认。
	UFUNCTION(BlueprintCallable, Category="WeatherVisuals")
	void SetFollowTarget(AActor* InTarget);
	// 立即按某天气对齐视觉（调试/过场用；bInstant=true 跳过过渡）。
	// 正常流程由 OnWeatherChanged 驱动，不要用它改玩法天气。
	UFUNCTION(BlueprintCallable, Category="WeatherVisuals")
	void ApplyWeatherVisuals(ELDWeather NewWeather, bool bInstant);
	UFUNCTION(BlueprintPure, Category="WeatherVisuals")
	ELDWeather GetVisualWeather() const { return VisualWeather; }
	// 血月雾色强度 0~1（血月管理器 2s 节拍写入，见类注释权威
	// 划分）：只影响雾颜色目标，实际颜色在既有 30Hz 过渡里指数
	// 趋近（与天气雾同一 TransitionTauSeconds），过渡完停表。
	// 重复写同值无副作用；写 0 恢复天气色/尘霾基线。
	UFUNCTION(BlueprintCallable, Category="WeatherVisuals")
	void SetBloodMoonFogTint01(float Intensity01);
	UFUNCTION(BlueprintPure, Category="WeatherVisuals")
	float GetBloodMoonFogTint01() const { return BloodMoonFogTint01; }
	// 酸雨视觉强度 0~1（当前平滑值，目标由主角酸雨组件状态决定，
	// 见类注释；调试/HUD 可读，正常流程不用外部写入）
	UFUNCTION(BlueprintPure, Category="WeatherVisuals")
	float GetAcidRainTint01() const { return AcidRainTint01; }
	// 寒潮视觉强度 0~1（主角组件 GetVisualTint01 的缓存值，
	// 已含档位/热缩放；调试/HUD 可读，不用外部写入）
	UFUNCTION(BlueprintPure, Category="WeatherVisuals")
	float GetColdSnapTint01() const { return ColdSnapTint01; }

	// ---- 粒子预算（均衡档基数；流畅减半、极致 x1.6、热降级再乘）----
	UPROPERTY(EditAnywhere, Category="WeatherVisuals|Budget") int32 RainCountBalanced = 320;
	UPROPERTY(EditAnywhere, Category="WeatherVisuals|Budget") int32 DustCountBalanced = 200;
	UPROPERTY(EditAnywhere, Category="WeatherVisuals|Budget") int32 RainCountHardCap = 560;
	UPROPERTY(EditAnywhere, Category="WeatherVisuals|Budget") int32 DustCountHardCap = 360;

	// ---- 粒子盒（跟随玩家，cm）----
	UPROPERTY(EditAnywhere, Category="WeatherVisuals|Particles") float ParticleBoxRadius = 1800.f;
	UPROPERTY(EditAnywhere, Category="WeatherVisuals|Particles") float RainBoxHeight = 1400.f;
	UPROPERTY(EditAnywhere, Category="WeatherVisuals|Particles") float RainFallSpeed = 950.f;
	UPROPERTY(EditAnywhere, Category="WeatherVisuals|Particles") float DustWindSpeed = 650.f;
	// 风向（世界 XY，内部归一化）；雨丝倾斜与尘粒漂移共用
	UPROPERTY(EditAnywhere, Category="WeatherVisuals|Particles") FVector2D WindDirection = FVector2D(1.f, 0.35f);
	UPROPERTY(EditAnywhere, Category="WeatherVisuals|Particles") FLinearColor RainColor = FLinearColor(0.62f, 0.70f, 0.78f, 1.f);
	UPROPERTY(EditAnywhere, Category="WeatherVisuals|Particles") float RainOpacity = 0.34f;
	UPROPERTY(EditAnywhere, Category="WeatherVisuals|Particles") FLinearColor DustColor = FLinearColor(0.58f, 0.48f, 0.33f, 1.f);
	UPROPERTY(EditAnywhere, Category="WeatherVisuals|Particles") float DustOpacity = 0.20f;

	// ---- 雾目标（晴天=捕获的关卡基线；其余为绝对值，可调）----
	// 能见度口径对齐 LDWeatherSystem::GetVisibilityMeters：
	// 雨 120m / 雾 45m / 沙尘暴 30m（密度为高度雾经验值，真机校准）
	UPROPERTY(EditAnywhere, Category="WeatherVisuals|Fog") float RainFogDensity = 0.011f;
	UPROPERTY(EditAnywhere, Category="WeatherVisuals|Fog") FLinearColor RainFogColor = FLinearColor(0.36f, 0.40f, 0.42f, 1.f);
	UPROPERTY(EditAnywhere, Category="WeatherVisuals|Fog") float FogWeatherDensity = 0.032f;
	UPROPERTY(EditAnywhere, Category="WeatherVisuals|Fog") FLinearColor FogWeatherColor = FLinearColor(0.52f, 0.53f, 0.50f, 1.f);
	UPROPERTY(EditAnywhere, Category="WeatherVisuals|Fog") float DustStormFogDensity = 0.048f;
	UPROPERTY(EditAnywhere, Category="WeatherVisuals|Fog") FLinearColor DustStormFogColor = FLinearColor(0.55f, 0.44f, 0.28f, 1.f);
	UPROPERTY(EditAnywhere, Category="WeatherVisuals|Fog") float BadWeatherFogMaxOpacity = 0.97f;
	UPROPERTY(EditAnywhere, Category="WeatherVisuals|Fog") float BadWeatherFogStartDistance = 600.f;
	// 雾/粒子强度过渡时间常数（秒，指数趋近；越大越慢）
	UPROPERTY(EditAnywhere, Category="WeatherVisuals|Fog") float TransitionTauSeconds = 6.f;
	// 血月雾色（暗红，灰黄低饱和基调上叠、不做鲜艳网游色）与
	// 满强度混合比：0.85 = 雾色以暗红为主、留 15% 天气色，
	// 沙尘暴/浓雾夜仍能分辨天气。密度等参数不归血月（见类注释）
	UPROPERTY(EditAnywhere, Category="WeatherVisuals|Fog")
	FLinearColor BloodMoonFogColor = FLinearColor(0.30f, 0.045f, 0.035f, 1.f);
	UPROPERTY(EditAnywhere, Category="WeatherVisuals|Fog",
		meta=(ClampMin="0.0", ClampMax="1.0"))
	float BloodMoonFogBlend = 0.85f;
	// 酸雨雾色（黄绿灰：灰黄尘霾基调上偏绿，不做鲜艳毒绿网游色）
	// 与满强度混合比 0.75（留 25% 天气色分辨雨/雾/沙尘）；密度
	// 地板 0.014 略高于普通雨 0.011（酸雨雾更闷），天气转晴而
	// 酸雨未停时按强度靠拢、不塌回基线
	UPROPERTY(EditAnywhere, Category="WeatherVisuals|Fog")
	FLinearColor AcidRainFogColor = FLinearColor(0.38f, 0.42f, 0.26f, 1.f);
	UPROPERTY(EditAnywhere, Category="WeatherVisuals|Fog",
		meta=(ClampMin="0.0", ClampMax="1.0"))
	float AcidRainFogBlend = 0.75f;
	UPROPERTY(EditAnywhere, Category="WeatherVisuals|Fog")
	float AcidRainFogDensity = 0.014f;
	// 酸雨雨丝色（黄绿）与不透明度（略高于普通雨 0.34，酸雨
	// 雨幕更「稠」可辨）；实际写入值按当前强度在普通雨色与
	// 本色之间混合，并乘档位/热降级缩放（见类注释）
	UPROPERTY(EditAnywhere, Category="WeatherVisuals|Particles")
	FLinearColor AcidRainColor = FLinearColor(0.66f, 0.72f, 0.38f, 1.f);
	UPROPERTY(EditAnywhere, Category="WeatherVisuals|Particles",
		meta=(ClampMin="0.0", ClampMax="1.0"))
	float AcidRainOpacity = 0.42f;
	// 酸雨强度过渡时间常数（秒，指数趋近；开始/结束都平滑）
	UPROPERTY(EditAnywhere, Category="WeatherVisuals|Fog")
	float AcidRainTransitionTauSeconds = 5.f;
	// 寒潮雾色（冷灰蓝：灰黄尘霾基调上压冷，不做鲜艳冰蓝
	// 网游色）与满强度混合比 0.7；密度地板 0.016 略高于
	// 酸雨 0.014（寒潮雾更沉）。强度取组件 GetVisualTint01
	// 原值（已缩放，勿再乘档位/热因子），见类注释优先序
	UPROPERTY(EditAnywhere, Category="WeatherVisuals|Fog")
	FLinearColor ColdSnapFogColor = FLinearColor(0.34f, 0.42f, 0.52f, 1.f);
	UPROPERTY(EditAnywhere, Category="WeatherVisuals|Fog",
		meta=(ClampMin="0.0", ClampMax="1.0"))
	float ColdSnapFogBlend = 0.7f;
	UPROPERTY(EditAnywhere, Category="WeatherVisuals|Fog")
	float ColdSnapFogDensity = 0.016f;

	// ---- 资产软引用（缺失静默回退只调雾）----
	// 天气专用半透明父材质（create_weather_material.py 生成，
	// 装配第 12 步；ghost 材质只供建造预览，不再借用）
	UPROPERTY(EditAnywhere, Category="WeatherVisuals|Assets")
	TSoftObjectPtr<UMaterialInterface> ParticleParentMaterial =
		TSoftObjectPtr<UMaterialInterface>(FSoftObjectPath(
			TEXT("/Game/VFX/Materials/M_Weather_Particle.M_Weather_Particle")));
	// Kenney Particle Pack（CC0）烟雾贴图：尘粒优先；导入路径由
	// import_cc0_assets.py 规则推导（/Game/VFX/Imported/<包>/<子目录
	// 消毒后>/<名>，"PNG (Transparent)" -> PNG__Transparent_）
	UPROPERTY(EditAnywhere, Category="WeatherVisuals|Assets")
	TSoftObjectPtr<UTexture2D> DustTexture =
		TSoftObjectPtr<UTexture2D>(FSoftObjectPath(
			TEXT("/Game/VFX/Imported/Kenney_ParticlePack/PNG__Transparent_/smoke_05.smoke_05")));
	// Kenney Particle Pack（CC0）泥土贴图：雨丝无专用贴图（包内无雨），
	// 预留 trace 长条贴图作雨丝纹理，材质无贴图参数时不生效
	UPROPERTY(EditAnywhere, Category="WeatherVisuals|Assets")
	TSoftObjectPtr<UTexture2D> RainTexture =
		TSoftObjectPtr<UTexture2D>(FSoftObjectPath(
			TEXT("/Game/VFX/Imported/Kenney_ParticlePack/PNG__Transparent_/trace_01.trace_01")));

private:
	struct FParticleState
	{
		FVector Pos = FVector::ZeroVector; // 本地坐标（相对本 Actor）
		float SpeedScale = 1.f;
		float SizeScale = 1.f;
		float Phase = 0.f;
	};
	struct FFogState
	{
		float Density = 0.004f;
		FLinearColor Color = FLinearColor(0.48f, 0.44f, 0.35f, 1.f);
		float MaxOpacity = 0.92f;
		float StartDistance = 1200.f;
	};

	UFUNCTION() void HandleWeatherChanged(ELDWeather OldWeather, ELDWeather NewWeather);
	void SlowPoll();          // 2s：发现系统/雾、画质热档、遮挡、跟随对齐
	void UpdateVisuals();     // 30Hz：仅过渡/粒子活跃时运行
	void EnsureBoundAndFog(); // 自动发现天气系统与雾组件（幂等）
	void CaptureFogBaseline(UExponentialHeightFogComponent* Fog);
	FFogState FogTargetFor(ELDWeather Weather) const;
	void WriteFog(const FFogState& State);
	void EnsureParticleAssets(); // 首次需要粒子时懒加载网格/材质（只试一次）
	void RebuildInstances();     // 按当前预算重建实例数组
	int32 BudgetFor(bool bRain) const;
	void StepParticles(float DeltaSeconds);
	void RefreshTimerState();    // 按需启停 30Hz 更新定时器
	void RefreshAcidRainTarget(); // 发现主角酸雨组件并同步强度目标（幂等）
	void RefreshColdSnapTint(); // 发现主角寒潮组件并缓存 GetVisualTint01（幂等，不再缩放）
	void RefreshSeasonFog(); // 发现主角四季组件并缓存雾色底色三件（幂等，混合比已缩放不再缩放）
	float AcidRainEffectiveTint01() const; // 当前强度×档位/热降级缩放
	void ApplyAcidRainRainMaterial(); // 按有效强度写雨丝 MID 颜色/不透明度
	void OnApplicationWillEnterBackground();
	void OnApplicationHasEnteredForeground();
	FVector FollowLocation() const;
	bool IsSheltered(const FVector& PawnLocation) const;

	UPROPERTY(VisibleAnywhere, Category="WeatherVisuals")
	USceneComponent* SceneRoot = nullptr;
	UPROPERTY(VisibleAnywhere, Category="WeatherVisuals")
	UInstancedStaticMeshComponent* RainMesh = nullptr;
	UPROPERTY(VisibleAnywhere, Category="WeatherVisuals")
	UInstancedStaticMeshComponent* DustMesh = nullptr;

	TWeakObjectPtr<ALDWeatherSystem> WeatherSystem;
	TWeakObjectPtr<ULDAcidRainComponent> AcidRainComponent;
	TWeakObjectPtr<ULDColdSnapComponent> ColdSnapComponent;
	TWeakObjectPtr<ULDSeasonComponent> SeasonComponent;
	TWeakObjectPtr<AActor> FollowTarget;
	TWeakObjectPtr<UExponentialHeightFogComponent> FogComponent;
	UPROPERTY() UMaterialInstanceDynamic* RainMaterial = nullptr;
	UPROPERTY() UMaterialInstanceDynamic* DustMaterial = nullptr;

	ELDWeather VisualWeather = ELDWeather::Clear;
	// 血月雾色强度（外部写入的目标值，0 = 无血月染红）
	float BloodMoonFogTint01 = 0.f;
	// 酸雨视觉强度：目标 0/1 由主角酸雨组件状态决定（SlowPoll/
	// 30Hz 更新复查），当前值指数趋近目标实现平滑淡入淡出
	float AcidRainTint01 = 0.f;
	float AcidRainTintTarget = 0.f;
	// 寒潮视觉强度缓存（组件 GetVisualTint01 原值，已含
	// 档位/热缩放与强度平滑；SlowPoll/30Hz 复查刷新）
	float ColdSnapTint01 = 0.f;
	// 四季雾色底色缓存（组件查询原值：混合比已含档位/热
	// 缩放、换季过渡已插值；SlowPoll/30Hz 复查刷新）。
	// 无组件时混合比 0/倍率 1 = 接线前行为
	FLinearColor SeasonFogColor = FLinearColor(0.48f, 0.40f, 0.30f, 1.f);
	float SeasonFogBlend01 = 0.f;
	float SeasonFogDensityScale = 1.f;
	// 上次写入雨丝 MID 的有效强度（-1=未写过）：变化超阈值才写
	// 材质参数，不每拍写；档位/热降级变化经 SlowPoll 顺带刷新
	float AppliedAcidRainMaterialTint = -1.f;
	FFogState FogBaseline;
	FFogState FogCurrent;
	bool bFogBaselineCaptured = false;
	float ParticleIntensity = 0.f;       // 0~1 当前强度（过渡中）
	float ParticleIntensityTarget = 0.f;
	TArray<FParticleState> RainParticles;
	TArray<FParticleState> DustParticles;
	int32 AppliedRainBudget = -1;
	int32 AppliedDustBudget = -1;
	bool bParticleAssetsTried = false;
	bool bParticlesUsable = false;
	bool bSheltered = false;
	bool bInBackground = false;
	double LastUpdateTime = 0.0;

	FTimerHandle SlowPollTimer;
	FTimerHandle UpdateTimer;
	FDelegateHandle BackgroundDelegateHandle;
	FDelegateHandle ForegroundDelegateHandle;
};

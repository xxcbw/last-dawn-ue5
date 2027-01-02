#pragma once
#include "CoreMinimal.h"
#include "UObject/SoftObjectPtr.h"
#include "GameFramework/Actor.h"
#include "TimerManager.h"
#include "LDFlare.generated.h"

class UStaticMeshComponent;
class UPointLightComponent;
class UAudioComponent;
class USoundBase;
class UMaterialInstanceDynamic;
class UMaterialInterface;
class UStaticMesh;
class ALDObjectPool;
class ALDDayNightCycle;
class ALDFlare;

// 照明弹事件广播（发射/开伞缓降/熄灭共用一个签名，参数为照明弹
// 自身）：发射/开伞一次性音效由战斗组件绑委托调 ULDAudioManager
// 槽位；燃烧循环音由本类自带组件播放（见下方燃烧循环音说明与
// Docs/Flare.md）。不借用投掷物音效冒充（口径同投掷物线：
// 真实事件点接真实槽位）。
DECLARE_DYNAMIC_MULTICAST_DELEGATE_OneParam(FOnLDFlareEvent, ALDFlare*, Flare);

// ============================================================================
// 照明弹 Flare（2027-01-01 照明弹线）：夜间照明 + 引怪 diversion，
// 不是武器——不造成任何伤害、不击退、不硬直。
// - 轨迹：手动抛物线积分上升（同 ALDThrowable 口径，不用物理
//   引擎模拟，手机便宜且不穿墙），到达顶点附近开伞转入降落伞
//   式缓降（慢落 + 横向摆动 + 本体钟摆倾斜）；落到地面/屋顶后
//   伞面塌下、弹体躺倒继续燃烧到熄灭。总燃烧约 45 秒（自发射
//   点火起算），最后 3 秒光强衰减熄灭后回收。
// - 光源：单盏暖橙点光（与篝火同色温口径），场景主照明仍走烘焙
//   光照，照明弹只是局部强调。默认均衡档（约 1920×864~2218×1024
//   动态、阴影 2048、目标 60 帧不烫）与流畅档恒无阴影；只有
//   手动极致档（原生 2772×1280）且热降级步数为 0 才投影，读
//   ULDQualitySettings 现成接口（GetCurrentTier/GetThermalStep，
//   与 LDCampfire/LDSearchlight 的 ApplyQualityToLight 同口径），
//   热降级静默关阴影并缩光强/射程，不弹窗。点光阴影是立方体
//   阴影、开销远高于聚光，极致档也可用 bAllowShadowOnExtreme 关。
// - 引怪：燃烧期间每 3 秒一拍，把半径内巡逻态感染者经现成
//   ALDInfectedAIController::AttractToLocation 引向照明弹正下方
//   的地面点（与手雷噪音/发电机噪音同口径，追击/攻击态不打断、
//   不传送仇恨）。夜间吸引半径大、白天大幅缩小；白天光效同样
//   减弱（光强/射程缩放）但仍可用——白天打照明弹主要是引怪
//   标记，夜里才是照明主力。
// - 手机架构：不开常驻 Tick（PrimaryActorTick.bCanEverTick=false，
//   对象池 Acquire 的 SetActorTickEnabled(true) 也点不亮它）。
//   上升段约 2 秒用 30Hz 定时器步进防高速跳步，开伞后降到
//   10Hz（物理步进 + 光强闪烁 + 摆动同一拍），落地后同拍只做
//   闪烁/寿命/引怪节拍；池中零 Tick 零定时器。表现件全部
//   NoCollision、CastShadow=false，默认均衡档新增负载 = 1 盏
//   无阴影点光 + 4 个基础形件 + 10Hz 定时器。
// - 对象池：适配现成 ALDObjectPool（Acquire/Release 按类分桶，
//   与 ALDThrowable 同用法）；无池时兜底直接 Spawn/Destroy。
//   并发上限由调用方节流（发射冷却 + 背包消耗），本类不另设
//   全局计数；建议同时在场上限见 Docs/Flare.md。
// - 燃烧循环音（2027-01-01 燃烧音批）：开伞后本类自带
//   UAudioComponent 播镁光嘶嘶循环（资产约定路径
//   /Game/Audio/Ambient/SC_FlareBurnLoop，程序化自制见
//   Tools/generate_flare_sfx.py），熄灭/回池/销毁淡出停止；
//   距离衰减与同时最多 2 枚（最近两枚出声）在既有 10Hz
//   StepTick 内算，不加 Tick/定时器；音量乘 ULDAudioManager
//   主×环境组倍率（只读 GetGroupVolume，不改管理器）。
//   资产未导入时静默（同其它槽位口径）。将来若管理器开
//   FlareBurnLoop Catalog 槽位 + Register 接口，可迁过去
//   统一管声道预算，见 Docs/Flare.md。
// - 集成状态：2027-01-01 集成批已接通物品登记（ItemId
//   Flare）、工作台配方、战斗组件 TryLaunchFlare、HUD 常驻
//   钮+T 键、发射/开伞音效槽位与图标（见 Docs/Flare.md）；
//   燃烧循环+熄灭音已接。不升存档版本（消耗品
//   随背包格存档，在场照明弹为瞬态不入存档）。
// ⚠️ 未编译验证（本机无 UE5），数值是骨架值待真机回校，见
// Docs/Flare.md 未验证项。
// ============================================================================

// 照明弹数值（数据驱动，蓝图子类可改）。距离单位 cm、时间秒、
// 光强 candela（与篝火 BaseLightIntensity 1500 / 探照灯 8000
// 同口径，骨架值须真机截图校过曝/太暗）。
USTRUCT(BlueprintType)
struct LASTDAWN_API FLDFlareConfig
{
	GENERATED_BODY()

	// 建议初速（cm/s）：HUD/武器不传速或传 <=0 时用此值。
	// 2600 以约 60° 仰角发射顶点高约 26m、上升约 2.3s；平射
	// 则低空开伞缓降，仍可用。调用方传速钳到 [300, 5000]。
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Flare")
	float DefaultInitialSpeed = 2600.f;
	// 上升段重力倍率：全量 1.0 真抛物线（同投掷物手感）
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Flare")
	float GravityScale = 1.f;
	// 开伞条件（任一满足）：垂直速度降到此值以下（cm/s，接近
	// 顶点即开伞，不等完全下坠），或上升时长达到 MaxRiseSeconds
	// （竖直向上打/初速异常时的兜底，防冲太高飘出地图）
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Flare")
	float DeployVelocityZ = 150.f;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Flare")
	float MaxRiseSeconds = 3.f;

	// —— 缓降（降落伞式）——
	// 稳态下降速度（cm/s）：110 ≈ 1.1m/s 慢落，26m 顶点约飘
	// 23s 落地，余下寿命在地面继续烧；太慢会飘出引怪半径、
	// 太快失去「挂在天上照明」的定位
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Flare|Descent")
	float DescentSpeed = 110.f;
	// 水平速度衰减率（1/s 指数衰减）：开伞后前冲迅速收掉，
	// 只剩摆动漂移，不横穿半个营地
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Flare|Descent")
	float HorizontalDamping = 1.6f;
	// 摆动：横向漂移速度幅值（cm/s）与周期（s），本体钟摆
	// 倾斜角幅值（度）。确定性正弦摆动，不用随机数免池复用跳位
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Flare|Descent")
	float SwaySpeed = 70.f;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Flare|Descent")
	float SwayPeriodSeconds = 3.2f;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Flare|Descent")
	float SwayTiltDegrees = 7.f;

	// —— 燃烧寿命 ——
	// 总燃烧秒数（自发射点火起算，含上升/缓降/落地续烧）
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Flare|Burn")
	float BurnDurationSeconds = 45.f;
	// 熄灭衰减时长（s）：最后这段时间光强线性衰减到 0 并停引怪
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Flare|Burn")
	float FadeOutSeconds = 3.f;
	// 点火渐亮时长（s）：发射瞬间光强从 0 渐到全量，防一帧爆亮
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Flare|Burn")
	float FadeInSeconds = 0.25f;

	// —— 光源 ——
	// 夜间基准光强（candela，均衡/极致档）：强于篝火 1500 的
	// 大范围强调、弱于探照灯聚光 8000 的定向强度；点光全向
	// 衰减，骨架值 12000 待真机截图校
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Flare|Light",
		meta = (ClampMin = "0.0"))
	float BaseLightIntensity = 12000.f;
	// 衰减射程（cm）：45m 罩住一片营地/街口，边缘自然衰减
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Flare|Light",
		meta = (ClampMin = "0.0"))
	float LightRange = 4500.f;
	// 白天光效缩放：光强/射程各乘此系数（白天仍看得见暖光点
	// 与引怪作用，但不与日光抢画面）
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Flare|Light",
		meta = (ClampMin = "0.0", ClampMax = "1.0"))
	float DayIntensityScale = 0.35f;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Flare|Light",
		meta = (ClampMin = "0.0", ClampMax = "1.0"))
	float DayRangeScale = 0.6f;
	// 流畅档光强/射程缩放（保帧降负载，静默跟随不弹窗，
	// 同探照灯 SmoothIntensityScale/SmoothRangeScale 口径）
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Flare|Light",
		meta = (ClampMin = "0.05", ClampMax = "1.0"))
	float SmoothIntensityScale = 0.6f;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Flare|Light",
		meta = (ClampMin = "0.05", ClampMax = "1.0"))
	float SmoothRangeScale = 0.75f;
	// 极致档是否允许照明弹投影（默认均衡档恒无阴影，不受此
	// 开关影响；点光立方体阴影贵，极致档发烫时可关）
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Flare|Light")
	bool bAllowShadowOnExtreme = true;
	// 光强闪烁幅值（相对基准的 ±比例）：镁光式不规则闪烁，
	// 10Hz 步进内用确定性正弦组合，不逐帧算
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Flare|Light",
		meta = (ClampMin = "0.0", ClampMax = "0.5"))
	float FlickerAmplitude = 0.08f;

	// —— 引怪（只吸引注意，零伤害）——
	// 夜间/白天吸引半径（cm，XY 平面）：夜间 40m 内巡逻态
	// 感染者被引向弹下地面点；白天光不显眼只剩 15m
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Flare|Attract",
		meta = (ClampMin = "0.0"))
	float AttractRadiusNight = 4000.f;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Flare|Attract",
		meta = (ClampMin = "0.0"))
	float AttractRadiusDay = 1500.f;
	// 引怪节拍（s）与单次吸引时长（s）：时长须大于节拍，
	// 燃烧期间靠周期刷新维持吸引；熄灭后最后一拍自然过期，
	// 感染者在弹下停留数秒再回巡逻（给玩家脱身窗口）
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Flare|Attract",
		meta = (ClampMin = "0.5"))
	float AttractIntervalSeconds = 3.f;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Flare|Attract",
		meta = (ClampMin = "0.5"))
	float AttractDurationSeconds = 4.f;

	// 关卡无 ALDDayNightCycle 时是否按夜间处理（默认 true：
	// 测试关卡里光效/引怪全量，玩家能验证；正式关卡有昼夜
	// 系统时此开关不生效，同探照灯口径）
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Flare|DayNight")
	bool bAssumeNightWhenNoDayNight = true;

	// —— 燃烧循环音（开伞后至熄灭）——
	// 基准音量（再乘距离衰减与主×环境组倍率）：资产 RMS
	// -19 dBFS，0.6 约与燃烧瓶循环 0.75 同档略低（照明弹多
	// 在高空，不盖战斗声）；骨架值待真机试听回校
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Flare|Audio",
		meta = (ClampMin = "0.0", ClampMax = "1.0"))
	float BurnLoopVolume = 0.6f;
	// 距离衰减（cm）：Full 内满音量、Max 处衰减到 0 并停播
	// （迟滞见 cpp）；默认 10m 满 / 45m 停，与光源射程同界，
	// 开伞点约 26m 高空在玩家头顶时约四成音量
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Flare|Audio",
		meta = (ClampMin = "0.0"))
	float BurnLoopFullVolumeDistance = 1000.f;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Flare|Audio",
		meta = (ClampMin = "0.0"))
	float BurnLoopMaxAudibleDistance = 4500.f;
};

UCLASS(Blueprintable)
class LASTDAWN_API ALDFlare : public AActor
{
	GENERATED_BODY()
public:
	ALDFlare();

	// 本体/发光芯/伞面/伞绳：基础形拼装染色占位（非白膜），
	// 蓝图子类可换正式网格。伞面/伞绳仅缓降段可见。
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Flare")
	UStaticMeshComponent* BodyMesh = nullptr;
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Flare")
	UStaticMeshComponent* GlowMesh = nullptr;
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Flare")
	UStaticMeshComponent* CanopyMesh = nullptr;
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Flare")
	UStaticMeshComponent* CordMesh = nullptr;
	// 唯一光源：暖橙点光，默认无阴影，极致档且热步数 0 才投影
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Flare")
	UPointLightComponent* FlareLight = nullptr;
	// 燃烧循环音组件（挂 Root 随弹体移动，3D 定位；不带资产
	// Attenuation，距离衰减由 StepTick 手算，同管理器口径）
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Flare")
	UAudioComponent* BurnAudio = nullptr;
	// 燃烧循环资产（软引用约定路径，Ambient/ 下导入默认开
	// Looping；蓝图子类可换。未导入时静默不崩）
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Flare|Audio")
	TSoftObjectPtr<USoundBase> BurnLoopSound;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Flare")
	FLDFlareConfig Config;

	UPROPERTY(BlueprintAssignable, Category = "Flare")
	FOnLDFlareEvent OnFlareLaunched;
	UPROPERTY(BlueprintAssignable, Category = "Flare")
	FOnLDFlareEvent OnFlareDeployed;
	UPROPERTY(BlueprintAssignable, Category = "Flare")
	FOnLDFlareEvent OnFlareExtinguished;

	// 物品 Id（唯一口径）：物品表/配方/HUD 扣物统一用这个
	// 名字，已登记默认物品表（见 Docs/Flare.md）
	static FName ItemId() { return TEXT("Flare"); }

	// 静态发射接口（HUD 按钮/武器/战斗组件调用）：在
	// StartLocation 沿 Direction（内部归一化，零向量返回
	// nullptr 不发射）以 InitialSpeed（cm/s，<=0 用
	// Config.DefaultInitialSpeed，钳 [300,5000]）发射一枚
	// 照明弹并返回它；生成失败返回 nullptr，调用方据此决定
	// 是否扣物（同 TryThrowThrowable「生成成功才扣物」口径）。
	// ObjectPool 非空走池复用、为空直接 Spawn 兜底。
	// 注意：静态口生成的是 ALDFlare 基类；要蓝图子类外观时
	// 由调用方自行 Acquire/Spawn 子类后调 BeginLaunch。
	UFUNCTION(BlueprintCallable, Category = "Flare",
		meta = (WorldContext = "WorldContextObject"))
	static ALDFlare* LaunchFlare(UObject* WorldContextObject,
		const FVector& StartLocation, const FVector& Direction,
		float InitialSpeed, AActor* InLauncher = nullptr,
		ALDObjectPool* InPool = nullptr);

	// 实例发射（从池取出/Spawn 后调用，重置全部状态）：Actor
	// 位置由池的 Acquire Transform 或 Spawn 位置决定，本函数
	// 不挪位。Direction 零向量时按 Actor 前向发射兜底。
	UFUNCTION(BlueprintCallable, Category = "Flare")
	void BeginLaunch(const FVector& Direction, float InitialSpeed,
		AActor* InLauncher, ALDObjectPool* InPool);

	// 提前熄灭并回收（切关卡/调试/集成方强制清理用；正常
	// 寿命到时自动走同一路径）。池中/未发射时无动作。
	UFUNCTION(BlueprintCallable, Category = "Flare")
	void ExtinguishNow();

	// 是否正在燃烧（上升/缓降/落地续烧；池中恒 false）
	UFUNCTION(BlueprintPure, Category = "Flare")
	bool IsBurning() const { return State != ELDFlareState::Idle; }
	// 是否已开伞缓降（落地续烧后为 false，看 IsBurning 判存活）
	UFUNCTION(BlueprintPure, Category = "Flare")
	bool IsDescending() const { return State == ELDFlareState::Descending; }
	// 剩余燃烧秒数（未发射/已熄灭为 0）
	UFUNCTION(BlueprintPure, Category = "Flare")
	float GetRemainingSeconds() const;

protected:
	virtual void EndPlay(const EEndPlayReason::Type EndPlayReason) override;

private:
	enum class ELDFlareState : uint8 { Idle, Rising, Descending, Landed };

	ELDFlareState State = ELDFlareState::Idle;
	FVector Velocity = FVector::ZeroVector;
	// 发射点（引怪地面点向下追踪失败时的 Z 兜底：发射者
	// 身高附近近似地面层，感染者能走到）
	FVector LaunchLocation = FVector::ZeroVector;
	// 摆动轴（水平面内垂直于初始水平方向；竖直发射时取 X 轴）
	FVector SwayAxis = FVector::RightVector;
	// 缓降水平前冲残量（开伞时从 Velocity 水平分量接管，
	// 指数衰减；每拍水平速度 = 此残量 + 正弦摆动速度）
	FVector HorizontalDrift = FVector::ZeroVector;
	// 昼夜系统缓存（弱引用，失效时重新查找；关卡通常只有一个，
	// 避免每拍 GetActorOfClass 全场扫描，同探照灯口径）
	mutable TWeakObjectPtr<ALDDayNightCycle> CachedDayNight;
	float AgeSeconds = 0.f;
	float DescentPhaseSeconds = 0.f;
	float AttractCooldownSeconds = 0.f;
	// 昼夜光效缩放当前值（向目标平滑过渡，昼夜翻转不跳变）
	float DayScaleCurrent = 1.f;
	bool bNight = true;
	// 发射者弱引用：线段扫掠忽略本人（出手不自撞）；照明弹
	// 零伤害，不需要伤害 Instigator 语义
	TWeakObjectPtr<AActor> Launcher;
	ALDObjectPool* ObjectPool = nullptr;

	FTimerHandle StepTimer;

	// 动态材质缓存（建好复用只改颜色参数，池复用不重建 MID）
	UPROPERTY() TObjectPtr<UMaterialInstanceDynamic> BodyMaterial;
	UPROPERTY() TObjectPtr<UMaterialInstanceDynamic> GlowMaterial;
	UPROPERTY() TObjectPtr<UMaterialInstanceDynamic> CanopyMaterial;
	UPROPERTY() TObjectPtr<UMaterialInstanceDynamic> CordMaterial;
	UPROPERTY() TObjectPtr<UMaterialInterface> BaseMaterial;
	UPROPERTY() TObjectPtr<UStaticMesh> CubeMesh;
	UPROPERTY() TObjectPtr<UStaticMesh> CylinderMesh;
	UPROPERTY() TObjectPtr<UStaticMesh> ConeMesh;
	UPROPERTY() TObjectPtr<UStaticMesh> SphereMesh;
	bool bVisualsReady = false;
	// 上次已应用到光源组件的画质参数（避免每拍重复写组件，
	// 同探照灯 AppliedIntensity 口径；闪烁光强每拍必变单独写）
	float AppliedRange = -1.f;
	bool bAppliedCastShadow = false;

	UStaticMeshComponent* MakePiece(USceneComponent* Root, const TCHAR* Name);
	void EnsureVisuals();
	void SetAllVisible(bool bVisible);
	// 定时器一拍：按状态推进轨迹/闪烁/寿命/引怪节拍。
	// 上升段 30Hz、开伞后 10Hz（DeployParachute 时换拍频）
	void StepTick();
	void DeployParachute();
	void LandOnGround(const FVector& HitPoint);
	// 燃烧循环音：开伞时登记进全局在场表（同时最多最近 2 枚
	// 出声），StepTick 内 UpdateBurnAudio 算距离衰减/排名/
	// 音量平滑，熄灭回池与 EndPlay 时注销并淡出/停止。
	// 无额外 Tick/定时器（复用 10Hz StepTick）。
	void RegisterBurnAudio();
	void UnregisterBurnAudio(bool bFadeOut);
	void UpdateBurnAudio(float Dt);
	// 已解析的循环资产缓存（首次开伞 LoadSynchronous 一次，
	// 资产小；池复用不重载。解析失败保持空、静默，下次
	// 开伞再试——资产后导入也能生效）
	UPROPERTY() TObjectPtr<USoundBase> ResolvedBurnSound;
	bool bBurnAudioRegistered = false;
	float BurnAudioVolumeCurrent = 0.f; // 当前实际音量（平滑用）
	float BurnAudioPitch = 1.f; // 每枚随机，防两枚同相位叠播
	// 按画质档/热降级/昼夜/寿命衰减/闪烁刷新光强与射程/阴影
	// （静默，不弹窗；只在射程/阴影真变化时写对应属性）
	void RefreshLight();
	// 引怪一拍：半径内巡逻态感染者引向弹下地面点（零伤害）
	void AttractPulse();
	// 当前是否夜间（读 ALDDayNightCycle::IsNight 现有接口；
	// 无昼夜系统按 Config.bAssumeNightWhenNoDayNight）
	bool QueryIsNight() const;
	void FinishToPool();

	// 步进拍频：上升段短时 30Hz 防跳步，缓降/落地 10Hz
	static constexpr float RiseStepInterval = 1.f / 30.f;
	static constexpr float DescentStepInterval = 0.1f;
};

#pragma once
#include "CoreMinimal.h"
#include "UObject/SoftObjectPtr.h"
#include "GameFramework/Actor.h"
#include "TimerManager.h"
#include "LDNoiseDecoy.generated.h"

class UStaticMeshComponent;
class UAudioComponent;
class USoundBase;
class UMaterialInstanceDynamic;
class UMaterialInterface;
class UStaticMesh;
class ALDObjectPool;
class ALDNoiseDecoy;

// 噪音诱饵事件广播（出手/落地开响/哑火共用一个签名，参数为
// 诱饵自身）：出手破空与落地哐啷由本类直接调 ULDAudioManager
// 现成入口/通用入口，委托留给 HUD 标记、新手引导与成就线订阅，
// 不用轮询 IsRinging。
DECLARE_DYNAMIC_MULTICAST_DELEGATE_OneParam(FOnLDNoiseDecoyEvent, ALDNoiseDecoy*, Decoy);
// 每拍铃声脉冲广播：本拍实际引到的巡逻态感染者数（0 也广播，
// HUD 可据此闪标记、调试可看半径是否够）。1.5 秒一拍，不是逐帧事件。
DECLARE_DYNAMIC_MULTICAST_DELEGATE_TwoParams(FOnLDNoiseDecoyPulse, ALDNoiseDecoy*, Decoy, int32, AttractedCount);

// ============================================================================
// 噪音诱饵「锈铃罐」NoiseDecoy（2027-01-01 噪音诱饵线）：
// 铁皮罐里塞旧闹钟机芯+碎玻璃，拧上发条扔出去，落地哐啷一声
// 后持续叮铃作响，把半径内巡逻态感染者引到罐子跟前聚堆，给
// 玩家绕路/搜刮/脱身的窗口。纯引怪工具：零伤害、不击退、不
// 硬直，不传送仇恨（与手雷噪音/发电机噪音/照明弹引怪同口径）。
// - 与既有引怪的区别：手雷噪音是爆炸瞬间一拍（35m/6 秒，
//   ALDThrowable::AttractInfectedByNoise）；照明弹是光引怪
//   （夜间 40m/白天 15m，ALDFlare::AttractPulse）；本类是
//   持续声源——落地后整段 RingDurationSeconds 内每
//   PulseIntervalSeconds 一拍刷新吸引，后到/新刷出的巡逻怪
//   也会被下一拍勾走，这是它比手雷贵在「持续」的地方。
// - 引怪走现成接口不新造 AI：每拍遍历 ALDInfectedCharacter，
//   半径内且控制器 State==Patrol 的调
//   ALDInfectedAIController::AttractToLocation(罐子位置,
//   AttractDurationPerPulseSeconds)。追击/攻击态不打断——
//   控制器 Tick 里玩家感知分支优先于吸引分支，贴脸追击者
//   不会被铃声拐走；玩家须先拉开到脱战距离（配合
//   ULDStealthComponent 蹲伏缩小视距）再扔罐子才成立，
//   这是刻意的玩法边界，不是 bug。感染者到罐子 150cm 外
//   停步围观（控制器既有口径），不会攻击/摧毁罐子（AI 只
//   认玩家为攻击目标），罐子靠发条走完自行哑火。
// - 飞行：手动抛物线积分 + 线段扫掠命中（同 ALDThrowable
//   口径，不用物理引擎模拟，手机便宜且不穿墙）；落地即
//   开响，第一拍用 LandingClatterRadiusMultiplier 放大
//   半径模拟铁罐砸地的哐啷声，之后恢复常态铃声半径。
// - 手机架构：不开 Tick（PrimaryActorTick.bCanEverTick=false，
//   对象池 Acquire 的 SetActorTickEnabled(true) 也点不亮它，
//   同 ALDFlare）。飞行段 30Hz 定时器步进防高速跳步，落地
//   后降到 10Hz（罐身抖动+声波环扩张+铃声音量同一拍），
//   引怪脉冲在 10Hz 拍内按累计时间触发、不另开定时器；
//   池中零 Tick 零定时器。表现件全部 NoCollision、
//   CastShadow=false、无光源（铃声罐不发光，夜里靠声音
//   定位也是玩法），默认均衡档新增负载 = 5 个基础形件 +
//   10Hz 定时器 + 每 1.5 秒一次全场感染者遍历（同手雷/
//   照明弹口径，遍历数组复用成员 ScratchInfected 不反复
//   分配）。声波环表现件按画质档缩放（流畅档/热降级直接
//   不画，读 ULDQualitySettings 现成接口，静默不弹窗；
//   只缩表现，不动半径/时长）。
// - 对象池：适配现成 ALDObjectPool（Acquire/Release 按类
//   分桶，与 ALDThrowable/ALDFlare 同用法）；无池时兜底
//   直接 Spawn/Destroy。冷却/在场上限由调用方节流（建议值
//   见 Config.ThrowCooldownSeconds / MaxActiveDecoys），
//   本类不另设全局计数（同投掷物/照明弹口径）。
// - 铃声循环音：本类自带 UAudioComponent 播发条铃循环
//   （自制程序化资产已落盘 Content/Audio/Ambient/
//   SC_NoiseDecoyRingLoop.ogg，3s 无缝循环，Catalog 槽
//   NoiseDecoyRingLoop 预加载，见 LICENSES/SC_BellSFX_
//   SelfMade.txt；Ambient/ 导入默认开 Looping，同照明弹
//   燃烧循环口径）。选循环而非每 1.5s 脉冲触发一次性声：
//   单声道持续解码比反复 Spawn 声道起播更省电，音量可随
//   距离/发条渐弱连续平滑。距离衰减与同时最多 2 罐出声
//   （最近两罐；热降级步数 >0 时静默降为 1 罐、不弹窗，
//   引怪脉冲不变）在既有 10Hz 拍内算，不加 Tick/定时器；
//   音量乘 ULDAudioManager 主×音效组倍率（只读
//   GetGroupVolume）；资产经管理器 ResolveSoundAsync 异步
//   取（预加载命中即用，未载完下一拍重试，不同步加载卡
//   帧）；切后台经 FCoreDelegates 暂停组件、回前台恢复
//   （同管理器循环口径）。资产未导入时静默，引怪逻辑不
//   受影响（声音是给玩家听的，感染者认的是脉冲半径，
//   两者解耦）。落地哐啷走管理器 PlayNoiseDecoyClatter
//   Catalog 入口（蓝图改了 LandingClatterSound 路径时走
//   通用入口播自有资产），同样缺失静默。
// - 存档：不进存档、不升存档版本。消耗品随背包格存档，
//   在场罐子为瞬态（读档后消失，与照明弹/投掷物同口径）。
// - 集成状态：已集成（2027-01-01）——物品登记（ItemId
//   NoiseDecoy「锈铃罐」）、随身配方、战斗组件
//   TryThrowNoiseDecoy、HUD 常驻钮/键鼠 V 键与图标均已
//   接通，接线口径见 Docs/NoiseDecoy.md §5。
// ⚠️ 未编译验证（本机无 UE5），数值是骨架值待真机回校，见
// Docs/NoiseDecoy.md 未验证项。
// ============================================================================

// 噪音诱饵数值（数据驱动，蓝图子类可改）。距离单位 cm、
// 时间秒。半径对照：感染者昼视距 2200/夜视距 3200、手雷
// 噪音 3500 一拍、照明弹夜引 4000——铃声半径 3200 持续
// 刷新，量级介于其间，不做全图召唤。
USTRUCT(BlueprintType)
struct LASTDAWN_API FLDNoiseDecoyConfig
{
	GENERATED_BODY()

	// 建议初速（cm/s）：调用方不传速/传 <=0 时用此值组装
	// 方向向量。1350 比燃烧瓶 1500 略慢（铁罐沉），平视
	// 上抛约飞 10~15m，够把怪引离搜刮点又不至于扔没影。
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "NoiseDecoy")
	float ThrowSpeed = 1350.f;
	// 重力倍率：全量 1.0 真抛物线（同投掷物手感）
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "NoiseDecoy")
	float GravityScale = 1.f;
	// 飞行超时兜底（扔下悬崖/卡进几何时在当前位置落地开响，
	// 不永久飞、不永久占池）
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "NoiseDecoy")
	float MaxFlightSeconds = 4.f;

	// —— 铃声（落地后）——
	// 持续发声总时长（s）：12 秒够巡逻怪从半径边缘走拢
	// （感染者步速骨架值下 32m 约需 8~10 秒）并围观数秒，
	// 玩家趁这段绕路/开箱；太长会把一整片怪钉死在原地
	// 变成免费控场。最后 WindDownSeconds 发条渐弱（脉冲
	// 间隔拉长、音量衰减），给玩家「快哑了」的听觉提示。
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "NoiseDecoy|Ring",
		meta = (ClampMin = "1.0"))
	float RingDurationSeconds = 12.f;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "NoiseDecoy|Ring",
		meta = (ClampMin = "0.0"))
	float WindDownSeconds = 2.5f;
	// 铃声吸引半径（cm，XY 平面）：32m。昼夜同半径（声音
	// 不吃昼夜，不像照明弹光引怪白天打折）；夜里感染者
	// 视距 3200 与本半径同界，扔罐子前先确认自己不在
	// 怪的视距里，否则怪先追人、不理罐子（追击优先口径）。
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "NoiseDecoy|Ring",
		meta = (ClampMin = "0.0"))
	float NoiseRadius = 3200.f;
	// 落地第一拍半径倍率：铁罐砸地哐啷比铃声响，第一拍
	// 1.25 倍（40m）把稍远的巡逻怪也勾动，之后回常态。
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "NoiseDecoy|Ring",
		meta = (ClampMin = "1.0", ClampMax = "2.0"))
	float LandingClatterRadiusMultiplier = 1.25f;
	// 引怪脉冲间隔（s）与单拍吸引时长（s）：时长须大于
	// 间隔，靠周期刷新维持吸引；哑火后最后一拍自然过期，
	// 怪在罐边再停留数秒才散回巡逻（脱身窗口的尾巴）。
	// 1.5 秒一拍比照明弹 3 秒密——铃声是连续声源，新怪
	// 走进半径最多等 1.5 秒就被勾，符合「持续发声」预期；
	// 遍历成本同手雷单拍，1.5 秒一次对手机可忽略。
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "NoiseDecoy|Ring",
		meta = (ClampMin = "0.5"))
	float PulseIntervalSeconds = 1.5f;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "NoiseDecoy|Ring",
		meta = (ClampMin = "0.5"))
	float AttractDurationPerPulseSeconds = 2.5f;

	// —— 调用方节流建议值（本类不强制，父级集成时读）——
	// 投掷冷却（s）：独立于投掷物 0.9 秒/照明弹 1.5 秒，
	// 2 秒防连扔三罐把全图怪聚成一团也防池尖峰。
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "NoiseDecoy|Throttle",
		meta = (ClampMin = "0.0"))
	float ThrowCooldownSeconds = 2.f;
	// 同时在场发声上限（罐）：铃声循环音同时最多 2 罐出声
	// 的声道口径与此对齐；第 3 罐起引怪仍生效但不出声
	// 会让玩家误判，不如在入口直接拦（同照明弹上限口径）。
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "NoiseDecoy|Throttle",
		meta = (ClampMin = "1"))
	int32 MaxActiveDecoys = 2;

	// —— 铃声循环音 ——
	// 基准音量（再乘距离衰减与主×音效组倍率）：骨架值
	// 待真机试听回校，铃声要穿透环境声但不盖战斗声。
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "NoiseDecoy|Audio",
		meta = (ClampMin = "0.0", ClampMax = "1.0"))
	float RingLoopVolume = 0.7f;
	// 距离衰减（cm）：Full 内满音量、Max 处衰减到 0 并停播。
	// Max 40m 略超吸引半径 32m——玩家在半径外扔罐子仍能
	// 听见它响、判断怪是否被勾走，听得见才用得明白。
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "NoiseDecoy|Audio",
		meta = (ClampMin = "0.0"))
	float RingLoopFullVolumeDistance = 800.f;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "NoiseDecoy|Audio",
		meta = (ClampMin = "0.0"))
	float RingLoopMaxAudibleDistance = 4000.f;
};

UCLASS(Blueprintable)
class LASTDAWN_API ALDNoiseDecoy : public AActor
{
	GENERATED_BODY()
public:
	ALDNoiseDecoy();

	// 罐身/罐盖/双铃铛/发条钥匙/声波环：基础形拼装染色
	// 占位（非白膜，锈铁+暗红漆环+灰黄铜铃），蓝图子类可
	// 换正式网格。声波环仅每拍脉冲后短暂扩张可见。
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "NoiseDecoy")
	UStaticMeshComponent* CanMesh = nullptr;
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "NoiseDecoy")
	UStaticMeshComponent* LidMesh = nullptr;
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "NoiseDecoy")
	UStaticMeshComponent* BellLeftMesh = nullptr;
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "NoiseDecoy")
	UStaticMeshComponent* BellRightMesh = nullptr;
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "NoiseDecoy")
	UStaticMeshComponent* WindupKeyMesh = nullptr;
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "NoiseDecoy")
	UStaticMeshComponent* PulseRingMesh = nullptr;
	// 铃声循环音组件（挂 Root 随罐子走，3D 定位；不带资产
	// Attenuation，距离衰减由 10Hz 拍手算，同照明弹口径）
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "NoiseDecoy")
	UAudioComponent* RingAudio = nullptr;
	// 铃声循环资产（软引用约定路径 = Catalog 槽
	// NoiseDecoyRingLoop，Ambient/ 下导入默认开 Looping；
	// 蓝图子类可换，换后经管理器异步解析同口径。未导入
	// 时静默不崩）
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "NoiseDecoy|Audio")
	TSoftObjectPtr<USoundBase> RingLoopSound;
	// 落地哐啷一次性资产（软引用约定路径 = Catalog 槽
	// NoiseDecoyClatter，SFX/ 下不循环；默认路径经管理器
	// PlayNoiseDecoyClatter 播、蓝图改路径后走通用入口，
	// 节流键同为 LD_NoiseDecoyClatter。未导入时静默）
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "NoiseDecoy|Audio")
	TSoftObjectPtr<USoundBase> LandingClatterSound;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "NoiseDecoy")
	FLDNoiseDecoyConfig Config;

	UPROPERTY(BlueprintAssignable, Category = "NoiseDecoy")
	FOnLDNoiseDecoyEvent OnDecoyThrown;
	UPROPERTY(BlueprintAssignable, Category = "NoiseDecoy")
	FOnLDNoiseDecoyEvent OnDecoyLanded;
	UPROPERTY(BlueprintAssignable, Category = "NoiseDecoy")
	FOnLDNoiseDecoyEvent OnDecoySilenced;
	UPROPERTY(BlueprintAssignable, Category = "NoiseDecoy")
	FOnLDNoiseDecoyPulse OnRingPulse;

	// 物品 Id（唯一口径）：物品表/配方/HUD 扣物统一用这个
	// 名字；已登记默认物品表（「锈铃罐」），见 Docs/NoiseDecoy.md
	static FName ItemId() { return TEXT("NoiseDecoy"); }

	// 静态投掷接口（战斗组件/HUD 调用）：在 StartLocation
	// 以完整初速向量 Velocity（方向×Config.ThrowSpeed 由
	// 调用方组装，便于上抛角/蓄力扩展；零向量返回 nullptr
	// 不投）扔出一罐并返回它；生成失败返回 nullptr，调用方
	// 据此决定是否扣物（同 TryThrowThrowable「生成成功才
	// 扣物」口径）。ObjectPool 非空走池复用、为空直接
	// Spawn 兜底。注意：静态口生成的是 ALDNoiseDecoy 基类；
	// 要蓝图子类外观时由调用方自行 Acquire/Spawn 子类后调
	// BeginThrow。
	UFUNCTION(BlueprintCallable, Category = "NoiseDecoy",
		meta = (WorldContext = "WorldContextObject"))
	static ALDNoiseDecoy* ThrowDecoy(UObject* WorldContextObject,
		const FVector& StartLocation, const FVector& Velocity,
		AActor* InThrower = nullptr, ALDObjectPool* InPool = nullptr);

	// 实例投掷（从池取出/Spawn 后调用，重置全部状态）：Actor
	// 位置由池的 Acquire Transform 或 Spawn 位置决定，本函数
	// 不挪位。Velocity 零向量时按 Actor 前向×ThrowSpeed 兜底。
	UFUNCTION(BlueprintCallable, Category = "NoiseDecoy")
	void BeginThrow(const FVector& Velocity, AActor* InThrower,
		ALDObjectPool* InPool);

	// 原地开响（不经投掷）：关卡预置罐子/玩家弯腰放下/陷阱
	// 联动用。在当前 Actor 位置直接进入发声状态，第一拍按
	// 常态半径（无落地哐啷放大）。InPool 非空时哑火后回池。
	UFUNCTION(BlueprintCallable, Category = "NoiseDecoy")
	void BeginRingingInPlace(AActor* InOwner, ALDObjectPool* InPool);

	// 提前哑火并回收（切关卡/调试/集成方强制清理用；正常
	// 发条走完自动走同一路径）。池中/未投掷时无动作。
	// 注意：已引到的感染者吸引计时不撤销，最后一拍自然
	// 过期（同哑火口径，不瞬间放怪回巡逻）。
	UFUNCTION(BlueprintCallable, Category = "NoiseDecoy")
	void SilenceNow();

	// 是否正在飞行或发声（池中恒 false；上限计数用这个）
	UFUNCTION(BlueprintPure, Category = "NoiseDecoy")
	bool IsActive() const { return State != ELDNoiseDecoyState::Idle; }
	// 是否已落地持续发声中
	UFUNCTION(BlueprintPure, Category = "NoiseDecoy")
	bool IsRinging() const { return State == ELDNoiseDecoyState::Ringing; }
	// 剩余发声秒数（飞行中返回整段 RingDurationSeconds，
	// 未投掷/已哑火为 0）
	UFUNCTION(BlueprintPure, Category = "NoiseDecoy")
	float GetRemainingRingSeconds() const;
	// 上一拍实际引到的巡逻态感染者数（HUD 标记/调试用；
	// 尚未落地为 0）
	UFUNCTION(BlueprintPure, Category = "NoiseDecoy")
	int32 GetLastPulseAttractedCount() const { return LastPulseAttractedCount; }

protected:
	virtual void EndPlay(const EEndPlayReason::Type EndPlayReason) override;

private:
	enum class ELDNoiseDecoyState : uint8 { Idle, Flying, Ringing };

	ELDNoiseDecoyState State = ELDNoiseDecoyState::Idle;
	FVector Velocity = FVector::ZeroVector;
	float FlightAgeSeconds = 0.f;
	float SpinDegrees = 0.f;
	// 发声已持续秒数与距下一拍的累计（10Hz 拍内推进；
	// 发条渐弱段脉冲间隔按剩余比例拉长，见 StepTick）
	float RingAgeSeconds = 0.f;
	float PulseAccumulatorSeconds = 0.f;
	// 声波环扩张进度（每拍重置，10Hz 拍内推进到 1 后隐藏）
	float PulseRingAgeSeconds = 1.f;
	int32 LastPulseAttractedCount = 0;
	// 投掷者弱引用：飞行扫掠忽略本人（出手不自撞）用；
	// 投掷者先死不悬空
	TWeakObjectPtr<AActor> Thrower;
	ALDObjectPool* ObjectPool = nullptr;

	FTimerHandle StepTimer;
	// 引怪遍历复用数组（容量保留，脉冲热路径不反复分配；
	// GetAllActorsOfClass 填充前会清空内容但保留容量）
	TArray<AActor*> ScratchInfected;

	// 铃声循环音状态（同照明弹燃烧循环口径：登记表排名
	// 最近 2 罐出声、音量平滑、资产懒解析一次）
	bool bRingAudioRegistered = false;
	// 切后台暂停中（回前台/注销时解除，防暂停态残留到下一轮）
	bool bRingAudioPausedForBackground = false;
	FDelegateHandle RingBackgroundDelegateHandle;
	FDelegateHandle RingForegroundDelegateHandle;
	float RingAudioVolumeCurrent = 0.f;
	float RingAudioPitch = 1.f;
	UPROPERTY() TObjectPtr<USoundBase> ResolvedRingSound;

	// 动态材质缓存（建好复用只改颜色参数，池复用不重建 MID）
	UPROPERTY() TObjectPtr<UMaterialInstanceDynamic> CanMaterial;
	UPROPERTY() TObjectPtr<UMaterialInstanceDynamic> LidMaterial;
	UPROPERTY() TObjectPtr<UMaterialInstanceDynamic> BellMaterial;
	UPROPERTY() TObjectPtr<UMaterialInstanceDynamic> KeyMaterial;
	UPROPERTY() TObjectPtr<UMaterialInstanceDynamic> PulseRingMaterial;
	UPROPERTY() TObjectPtr<UMaterialInterface> BaseMaterial;
	UPROPERTY() TObjectPtr<UStaticMesh> CubeMesh;
	UPROPERTY() TObjectPtr<UStaticMesh> CylinderMesh;
	UPROPERTY() TObjectPtr<UStaticMesh> SphereMesh;
	bool bVisualsReady = false;

	UStaticMeshComponent* MakePiece(USceneComponent* Root, const TCHAR* Name);
	void EnsureVisuals();
	// 摆罐子本体（竖罐+盖+双铃+发条钥匙）并染色；落地时
	// 整体倾倒的姿势由 Actor 旋转给，件相对位置不变
	void RefreshBodyVisual();
	void SetBodyVisible(bool bVisible);

	// 定时器步进：飞行 30Hz 抛物线+扫掠，落地 10Hz 抖动/
	// 声波环/音量/脉冲计时（间隔切换见 StartStepTimer）
	void StepTick();
	void StartStepTimer(float IntervalSeconds);
	void OnLanded(const FVector& ImpactPoint, bool bClatter);
	// 一拍铃声引怪：半径内巡逻态感染者引向罐子（RadiusScale
	// 落地首拍传 LandingClatterRadiusMultiplier，其余传 1）；
	// 返回实际引到数并广播 OnRingPulse
	int32 RingPulse(float RadiusScale);
	void FinishToPool();

	// 铃声循环音登记/注销/音量更新（同照明弹口径）
	void RegisterRingAudio();
	void UnregisterRingAudio(bool bFadeOut);
	void UpdateRingAudio(float Dt);
	// 异步取铃声资产并挂到组件（已取到直接返回 true；未载完
	// 返回 false，UpdateRingAudio 下一拍重试；不 LoadSynchronous）
	bool TryResolveRingSound();
	void OnRingAudioEnterBackground();
	void OnRingAudioEnterForeground();
};

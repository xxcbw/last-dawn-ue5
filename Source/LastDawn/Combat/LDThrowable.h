#pragma once
#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "Combat/LDCombatTypes.h"
#include "TimerManager.h"
#include "LDThrowable.generated.h"

class UStaticMeshComponent;
class UPointLightComponent;
class UMaterialInstanceDynamic;
class UMaterialInterface;
class UStaticMesh;
class ALDObjectPool;

// ============================================================================
// 投掷物（2027-01-01 投掷物线）：燃烧瓶 Molotov / 土制手雷 PipeBomb。
// - 飞行走手动抛物线积分 + 线段扫掠命中（同 ALDProjectile 口径，不用
//   物理引擎高频模拟，手机便宜且不穿墙）；仅飞行中 Tick，落地后
//   燃烧区/闪光/焦痕全走定时器，空闲（池中）零 Tick 零定时器。
// - 伤害走 ULDDamageReceiverComponent::ApplyDamageInfo（无受击组件
//   回退 ApplyDamageWithoutReceiver，与投射物溅射同口径）：只伤
//   感染者（含 Boss 子类）与投掷者本人，友军（伙伴犬/营地 NPC）
//   免伤；投掷者自伤减半（见 SelfDamageFraction 注释）。
// - 视觉是基础形拼装 + 末世灰黄染色占位（非白膜）：瓶身/管体 +
//   瓶颈/引线 + 火焰锥群/爆炸闪光球/焦痕盘 + 一盏无阴影点光。
//   全部 NoCollision、CastShadow=false，默认均衡档不涨负载；
//   火焰件数量按画质档/热降级缩放（VisualScaleFactor，读
//   ULDQualitySettings 现成接口，静默降级不弹窗）。
// - 对象池：适配现成 ALDObjectPool（Acquire/Release 按类分桶，
//   与 ALDProjectile 同用法）；无池时兜底直接 Spawn/Destroy，
//   保证骨架期无池也能投。池上限由调用方节流（投掷冷却 +
//   背包消耗），本类不另设全局计数。
// - 音效：出手破空/碎瓶起火/爆炸三声 + 火焰区持续燃烧循环走
//   ULDAudioManager 目录槽（Launch/IgniteBurnZone/Explode 真实
//   事件点；燃烧循环 IgniteBurnZone 登记、熄火/回池/EndPlay
//   注销），并发/节流/距离裁剪/切后台静音统一管辖，无资产
//   静默；资产为程序化自制（见 Content/Audio/LICENSES/
//   SC_ThrowableSFX_SelfMade.txt 与 SC_MolotovBurnLoop_SelfMade.txt）。
// - 物品/配方：ItemId Molotov / PipeBomb 已登记 LDItemTypes
//   默认表，配方见 LDCraftingComponent；投掷入口在
//   ULDCombatComponent::TryThrowThrowable，HUD 接线点注释在那边。
// ⚠️ 未编译验证（本机无 UE5），数值是骨架值待真机回校，见
// Docs/Throwable.md 未验证项。
// ============================================================================

UENUM(BlueprintType)
enum class ELDThrowableKind : uint8
{
	Molotov  UMETA(DisplayName = "燃烧瓶"),
	PipeBomb UMETA(DisplayName = "土制手雷")
};

// 投掷物数值（数据驱动，蓝图子类可改；两种的骨架默认值见
// ALDThrowable::DefaultConfig）。距离单位 cm、时间秒、伤害为
// FLDDamageInfo.BaseDamage 口径（感染者血量/武器伤害同尺度）。
USTRUCT(BlueprintType)
struct LASTDAWN_API FLDThrowableConfig
{
	GENERATED_BODY()

	// 初速（cm/s）：投掷方向由战斗组件给（相机前向 + 上抛角），
	// 这里只定大小。1500 ≈ 平抛 15m/s，重力全量下约飞 12~18m。
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Throwable") float ThrowSpeed = 1500.f;
	// 重力倍率：投掷物要真抛物线手感，用全量 1.0（箭矢 0.55 是
	// 为不垂，投掷物垂下来才像扔出去的瓶子/手雷）
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Throwable") float GravityScale = 1.f;
	// 飞行超时兜底（扔下悬崖/卡进几何时在当前位置触发，不永久飞）
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Throwable") float MaxFlightSeconds = 4.f;

	// —— 燃烧瓶火焰区 ——
	// 火焰区半径 260cm（5.2m 直径）：堵门/守篝火一圈的量级
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Throwable|Molotov") float BurnRadius = 260.f;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Throwable|Molotov") float BurnDurationSeconds = 6.f;
	// 跳伤间隔 0.5s（与受击组件 DoT 跳伤同节拍）：每跳一次球形
	// 扫掠结算，6 秒共 13 跳（含落地首跳），不是每帧判定
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Throwable|Molotov") float BurnTickInterval = 0.5f;
	// 每跳伤害：中心 9、边缘衰减到 40%（≈3.6）。站满 6 秒中心
	// 累计约 117，够烧死普通感染者（骨架血量口径）但要站得住；
	// 穿火而过只吃 1~2 跳，不做瞬杀。
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Throwable|Molotov") float BurnDamagePerTick = 9.f;

	// —— 土制手雷爆炸 ——
	// 爆炸半径 420cm（8.4m 直径）：比火焰区大一圈，一次性结算
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Throwable|PipeBomb") float BlastRadius = 420.f;
	// 中心伤害 90、边缘衰减到 25%（≈22.5）：中心近杀普通感染者、
	// 边缘补刀；对坦克/Boss 是打硬直+削血，不是秒杀键。
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Throwable|PipeBomb") float BlastDamage = 90.f;
	// 爆炸噪音引怪半径 3500cm（35m）：半径内巡逻态感染者经
	// ALDInfectedAIController::AttractToLocation 引向爆点 6 秒
	// （与发电机噪音同口径，追击/攻击态不打断）。手雷是「清一波
	// 但招来一波」的取舍，不是无声清场。
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Throwable|PipeBomb") float NoiseRadius = 3500.f;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Throwable|PipeBomb") float NoiseAttractSeconds = 6.f;

	// 投掷者自伤倍率 0.5：站在自己火里/贴脸炸自己要疼（防无脑
	// 脚下扔），但减半不至于一次失误直接暴毙；火焰每跳自伤
	// 中心 4.5、手雷贴脸 45（玩家满血 100 口径）。友军免伤不
	// 受此影响（根本不进结算名单）。
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Throwable", meta = (ClampMin = "0.0", ClampMax = "1.0")) float SelfDamageFraction = 0.5f;
	// 区域伤害边缘衰减下限（中心全伤 -> 边缘此比例，线性）
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Throwable", meta = (ClampMin = "0.0", ClampMax = "1.0")) float EdgeDamageFraction = 0.4f;
};

UCLASS(Blueprintable)
class LASTDAWN_API ALDThrowable : public AActor
{
	GENERATED_BODY()
public:
	ALDThrowable();

	// 本体拼装件（蓝图子类可换正式网格；C++ 占位在 Launch 时
	// 按种类摆姿势/染色，见 RefreshBodyVisual）
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Throwable") UStaticMeshComponent* BodyMesh;
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Throwable") UStaticMeshComponent* NeckMesh;
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Throwable") UStaticMeshComponent* WickMesh;
	// 燃烧/爆炸共用一盏无阴影点光（暖橙，末世篝火同色温口径）
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Throwable") UPointLightComponent* EffectLight;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Throwable") FLDThrowableConfig Config;

	// 种类 -> 背包 ItemId（唯一口径，战斗组件扣物/配方产物同名）
	static FName ItemIdForKind(ELDThrowableKind Kind);
	// ItemId -> 种类（非投掷物返回 false，OutKind 不动）
	static bool KindForItemId(FName ItemId, ELDThrowableKind& OutKind);
	// 两种投掷物的骨架默认数值（Config 的初值来源）
	static FLDThrowableConfig DefaultConfig(ELDThrowableKind Kind);
	// 火焰件数量缩放：流畅档 0.5 / 均衡（默认）1.0 / 极致 1.6，
	// 热降级每步再乘 0.75（下限 0.4）。读 ULDQualitySettings
	// 现成接口（GetCurrentTier/GetThermalStep），静默不弹窗；
	// 只缩表现件数量，不动伤害/半径（降级不改玩法数值）。
	static float VisualScaleFactor();

	// 从池取出后投掷（重置状态/速度/外观；Actor 位置由池的
	// Acquire Transform 或调用方 Spawn 位置决定，本函数不挪位）。
	// Velocity 为完整初速向量（方向 x Config.ThrowSpeed 由
	// 调用方组装，便于长按蓄力等后续扩展改大小）。
	UFUNCTION(BlueprintCallable, Category = "Throwable")
	void Launch(ELDThrowableKind InKind, const FVector& InVelocity, AActor* InThrower, ALDObjectPool* InPool);

	UFUNCTION(BlueprintPure, Category = "Throwable") ELDThrowableKind GetKind() const { return Kind; }
	// 是否正在飞行/燃烧/爆炸表现中（池外查询用；池中恒 false）
	UFUNCTION(BlueprintPure, Category = "Throwable") bool IsActive() const { return State != EState::Idle; }

	virtual void Tick(float DeltaSeconds) override;

protected:
	virtual void EndPlay(const EEndPlayReason::Type EndPlayReason) override;

private:
	enum class EState : uint8 { Idle, Flying, Burning, BlastFlash, Lingering };

	ELDThrowableKind Kind = ELDThrowableKind::Molotov;
	EState State = EState::Idle;
	FVector Velocity = FVector::ZeroVector;
	float AgeSeconds = 0.f;
	float SpinDegrees = 0.f;
	// 投掷者弱引用：自伤判定/伤害 Instigator 用，投掷者先死
	// 不悬空（Instigator 传 nullptr 时死因记 Unknown，不编造）
	TWeakObjectPtr<AActor> Thrower;
	ALDObjectPool* ObjectPool = nullptr;

	FTimerHandle BurnTimer;
	FTimerHandle FlickerTimer;
	FTimerHandle LingerTimer;
	float BurnRemainingSeconds = 0.f;
	int32 FlickerPhase = 0;

	// 表现件池（构造时预建、隐藏待用，池复用不重建组件）：
	// 火焰锥上限 16，实际点亮数按 VisualScaleFactor 缩放
	static constexpr int32 MaxFlamePieces = 16;
	UPROPERTY() TArray<TObjectPtr<UStaticMeshComponent>> FlamePieces;
	UPROPERTY() TObjectPtr<UStaticMeshComponent> ScorchDisc;
	UPROPERTY() TObjectPtr<UStaticMeshComponent> BlastFlashMesh;
	// 动态材质缓存（建好复用只改颜色参数，池复用不重建 MID）
	UPROPERTY() TObjectPtr<UMaterialInstanceDynamic> BodyMaterial;
	UPROPERTY() TObjectPtr<UMaterialInstanceDynamic> NeckMaterial;
	UPROPERTY() TObjectPtr<UMaterialInstanceDynamic> WickMaterial;
	UPROPERTY() TObjectPtr<UMaterialInstanceDynamic> ScorchMaterial;
	UPROPERTY() TObjectPtr<UMaterialInstanceDynamic> FlashMaterial;
	UPROPERTY() TArray<TObjectPtr<UMaterialInstanceDynamic>> FlameMaterials;
	UPROPERTY() TObjectPtr<UMaterialInterface> BaseMaterial;
	UPROPERTY() TObjectPtr<UStaticMesh> CubeMesh;
	UPROPERTY() TObjectPtr<UStaticMesh> CylinderMesh;
	UPROPERTY() TObjectPtr<UStaticMesh> ConeMesh;
	UPROPERTY() TObjectPtr<UStaticMesh> SphereMesh;
	bool bVisualsReady = false;

	UStaticMeshComponent* MakePiece(USceneComponent* Root, const TCHAR* Name);
	void EnsureVisuals();
	// 按种类摆本体（燃烧瓶竖瓶+布芯 / 手雷横管+引线）并染色
	void RefreshBodyVisual();
	void SetBodyVisible(bool bVisible);
	// 点亮火焰锥群（数量/大小按画质缩放；bShow=false 全灭）
	void RefreshFlames(bool bShow);
	void HideAllEffects();

	void OnImpact(const FVector& ImpactPoint);
	void IgniteBurnZone(const FVector& Center);
	void Explode(const FVector& Center);
	void BurnTick();
	void FlickerTick();
	void FinishToPool();

	// 区域伤害一次结算：球形扫掠 ECC_Pawn、去重、只伤感染者
	// 与投掷者（自伤减半）、距离衰减到 EdgeDamageFraction。
	// bIsDotTick=true 时走 DoT 跳伤口径（不播命中/受伤音效）。
	void ApplyAreaDamage(const FVector& Center, float Radius, float BaseDamage,
		ELDDamageType DamageType, float KnockbackImpulse, float StaggerPower, bool bIsDotTick);
	// 爆炸噪音引怪：半径内巡逻态感染者引向爆点（同发电机口径）
	void AttractInfectedByNoise(const FVector& Center);
};

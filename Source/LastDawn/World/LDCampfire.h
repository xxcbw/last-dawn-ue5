#pragma once
#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "TimerManager.h"
#include "LDCampfire.generated.h"

class USceneComponent;
class UStaticMeshComponent;
class UPointLightComponent;
class UParticleSystemComponent;
class UBoxComponent;
class ALDFinaleTrigger;

// 篝火事件广播（点燃/熄灭/陷落共用一个签名，参数为篝火自身，
// 蓝图接演出/音效/UI 提示用；C++ 侧不预设演出内容）
DECLARE_DYNAMIC_MULTICAST_DELEGATE_OneParam(FOnLDCampfireEvent, ALDCampfire*, Campfire);

// ============================================================================
// 营地篝火（安全区核心，末世感的暖光锚点）
// - 安全区语义与 LDSpawnDirector 营地安全区对齐：SafeRadius 默认 2500cm
//   与其 CampSafeRadius 默认值一致，关卡里两边填同一数值即同一范围。
//   本类只提供 IsInSafeZone() 查询，刷怪抑制仍由 SpawnDirector 的
//   CampCenter/CampSafeRadius 执行（篝火摆在营地中心时天然重合）；
//   将来要多篝火各自抑制刷怪，再把本类列表接进 SpawnDirector。
//   安全区只在点燃且未陷落时成立——燃料烧完/被攻陷，安全区即失效。
// - 回血接现有生存组件真实接口 ULDSurvivalComponent::Heal()；
//   取暖已接体温系统：1Hz 检查按 GetWarmth01(玩家位置) 调
//   ULDSurvivalComponent::ApplyCampfireWarmth 升体温。
// - 烹饪接现有制作系统真实接口：玩家进入交互半径且篝火点燃时调
//   ULDCraftingComponent::SetNearbyStation(StationTag, true)，离开/
//   熄灭时调 false——制作组件注释即约定「靠近工作台的 Actor 告知」，
//   配方 RequiredStation="Campfire" 由此解锁。不另造烹饪队列。
// - 夜间光源：单个点光源低开销。场景主照明走烘焙光照，篝火光只是
//   局部暖色强调，不驱动全局光；默认均衡档/流畅档无阴影，只有手动
//   极致档（且热降级步数为 0）才开阴影，读 ULDQualitySettings 现有
//   档位接口判定，热降级时静默关阴影、不弹窗。
// - 火焰粒子：占位组件（工程 Build.cs 未链接 Niagara 模块，与
//   LDPooledEffect 同口径，蓝图子类可换 Niagara 组件）；模板在编辑器
//   里指定低发射率资产。无人靠近时粒子与光源动画全关。
// - 手机架构：不开 Tick。1Hz 定时器查玩家距离（回血/燃料/工作台
//   通知/特效 LOD 都在这拍）；光源闪烁是独立 0.12s 定时器，只在
//   玩家靠近且点燃时运行，离开即停。
// - 篝火陷落：终局防守战打篝火血量，归零即陷落——熄灭、广播
//   OnCampfireFell，并调 ALDFinaleTrigger 预留的 SetCampfireFell(true)
//   （FinaleTrigger 属性在关卡里拖引用；不拖则只广播，蓝图自行接线）。
// - 回营任务事件（2026-12-31 接线批）：借已有 1Hz ProximityCheck 做
//   进出营地状态机，玩家从营地外走进 SafeRadius（默认 2500cm，与安全区
//   同半径）时调 ULDQuestComponent::NotifyReturnedToCamp()。带滞回：
//   离开到 SafeRadius+ExitHysteresis 之外才重置为「在外」，边界来回
//   蹭不反复刷。首拍只定状态不报（开局生在营地/读档恢复在营地不算
//   「回营」）；两拍间位移异常大按传送处理（死亡重生回营/读档落点
//   不算走回营地）。判定只看距离、不看点燃/陷落：回营汇报/交付是
//   地点语义，篝火熄了营地还是营地，要求点燃会让燃料烧完时任务
//   目标永远完不成。多篝火时每座各记状态（与工作台登记同口径，
//   单主营地场景无此问题；重复报对 ReturnToCamp 目标与曙光一日
//   结算均幂等）。
// ⚠️ 未编译验证（本机无 UE 环境），数值均为骨架值待真机手玩调。
// ============================================================================
UCLASS(Blueprintable)
class LASTDAWN_API ALDCampfire : public AActor
{
	GENERATED_BODY()
public:
	ALDCampfire();
	virtual void BeginPlay() override;
	virtual void EndPlay(const EEndPlayReason::Type EndPlayReason) override;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Campfire")
	USceneComponent* Root = nullptr;
	// 柴堆/石圈网格占位：蓝图子类或关卡实例指定静态网格，无碰撞
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Campfire")
	UStaticMeshComponent* LogMesh = nullptr;
	// 火焰粒子占位（低发射率模板在编辑器指定；无人靠近时停用）
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Campfire")
	UParticleSystemComponent* FlameParticles = nullptr;
	// 暖色点光源：默认无阴影，极致档才开（见类注释）
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Campfire")
	UPointLightComponent* FireLight = nullptr;
	// 交互命中盒（QueryOnly，Visibility/Pawn Block，同探照灯口径）：
	// 无此盒主角 Interact 射线永远命中不了篝火、添柴无入口
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Campfire")
	UBoxComponent* HitBox = nullptr;

	// 安全区半径（cm）：与 LDSpawnDirector.CampSafeRadius 默认同值对齐
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Campfire",
		meta = (ClampMin = "0.0"))
	float SafeRadius = 2500.f;
	// 取暖/回血半径（cm）：玩家在此内每秒回 HealPerSecond 并升体温
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Campfire",
		meta = (ClampMin = "0.0"))
	float WarmRadius = 700.f;
	// 烹饪交互半径（cm）：进入即向制作组件登记 Campfire 工作台
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Campfire",
		meta = (ClampMin = "0.0"))
	float InteractRadius = 400.f;
	// 特效裁剪距离（cm）：玩家远于此关光源+粒子+闪烁（状态仍点燃）
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Campfire",
		meta = (ClampMin = "0.0"))
	float EffectsCullDistance = 6000.f;

	// 制作系统工作台标记，须与配方 RequiredStation 一致
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Campfire|Cooking")
	FName StationTag = TEXT("Campfire");

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Campfire|Fuel")
	bool bStartLit = true;
	// 满燃料可烧秒数（骨架值：一夜约 8 分钟游戏时间量级，真机调）
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Campfire|Fuel",
		meta = (ClampMin = "1.0"))
	float MaxFuelSeconds = 600.f;
	// 当前燃料秒数；<=0 且 bStartLit 时 BeginPlay 按满燃料处理，
	// 想开局半燃料就填正数
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Campfire|Fuel",
		meta = (ClampMin = "0.0"))
	float FuelRemaining = 0.f;

	// 篝火血量（终局防守战被感染者攻击的目标）
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Campfire|Health",
		meta = (ClampMin = "1.0"))
	float MaxHealth = 500.f;
	UPROPERTY(BlueprintReadOnly, Category = "Campfire|Health")
	float Health = 500.f;

	// 靠近回血速率（每秒，骨架值）
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Campfire|Warmth",
		meta = (ClampMin = "0.0"))
	float HealPerSecond = 1.5f;

	// 光源基准强度（candela，闪烁在此上下浮动；编辑器里按场景调）
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Campfire|Light",
		meta = (ClampMin = "0.0"))
	float BaseLightIntensity = 1500.f;
	// 极致档是否允许篝火光投影（默认均衡档恒无阴影，不受此开关影响）
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Campfire|Light")
	bool bAllowShadowOnExtreme = true;

	// 终局触发器（可选拖引用）：陷落/修复时同步 SetCampfireFell，
	// 不拖则只广播 OnCampfireFell 由蓝图接线
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Campfire|Finale")
	ALDFinaleTrigger* FinaleTrigger = nullptr;

	UPROPERTY(BlueprintAssignable, Category = "Campfire")
	FOnLDCampfireEvent OnCampfireLit;
	UPROPERTY(BlueprintAssignable, Category = "Campfire")
	FOnLDCampfireEvent OnCampfireExtinguished;
	UPROPERTY(BlueprintAssignable, Category = "Campfire")
	FOnLDCampfireEvent OnCampfireFell;

	// 点燃（无燃料/已陷落返回 false）；熄灭（未点燃时无动作）
	UFUNCTION(BlueprintCallable, Category = "Campfire")
	bool Ignite();
	UFUNCTION(BlueprintCallable, Category = "Campfire")
	void Extinguish();
	// 添柴：增加燃料秒数（木材件数换算待背包线接，接口先按秒），
	// 返回添后燃料；不自动点燃，熄火后添柴需再调 Ignite
	UFUNCTION(BlueprintCallable, Category = "Campfire")
	float AddFuel(float Seconds);

	// 终局防守战扣血入口；归零陷落（熄灭+广播+通知 FinaleTrigger）
	UFUNCTION(BlueprintCallable, Category = "Campfire")
	void ApplyCampfireDamage(float Amount);
	// 修复：回血，陷落状态下修到 >0 即解除陷落并同步 FinaleTrigger
	//（仍保持熄灭，需添柴点燃）
	UFUNCTION(BlueprintCallable, Category = "Campfire")
	void RepairCampfire(float Amount);

	// 玩家交互（主角 Interact 射线分发调用）：陷落扣 Stone 修理、
	// 熄火/点燃中优先扣 Charcoal 木炭续 240 秒、无木炭扣
	// Wood 木材续 120 秒（v41 土窑烧炭闭环）。扣料走背包
	// RemoveItem 原子扣除（不足不扣）；返回是否实际做了事，
	// 失败原因看 GetInteractPrompt（与陷阱/电网同口径）
	UFUNCTION(BlueprintCallable, Category = "Campfire")
	bool Interact(AActor* Interactor);
	UFUNCTION(BlueprintPure, Category = "Campfire")
	FText GetInteractPrompt() const;

	UFUNCTION(BlueprintPure, Category = "Campfire")
	bool IsLit() const { return bLit; }
	UFUNCTION(BlueprintPure, Category = "Campfire")
	bool IsFell() const { return bFell; }
	UFUNCTION(BlueprintPure, Category = "Campfire")
	float GetFuelFraction() const
	{
		return MaxFuelSeconds > 0.f ? FMath::Clamp(FuelRemaining / MaxFuelSeconds, 0.f, 1.f) : 0.f;
	}
	// 某点是否在有效安全区内（点燃且未陷落才成立，XY 平面判定）
	UFUNCTION(BlueprintPure, Category = "Campfire")
	bool IsInSafeZone(const FVector& Location) const;
	// 某点取暖强度 0~1（中心 1、WarmRadius 边缘 0，熄灭恒 0）；
	// 体温系统按此值升温（见 ProximityCheck），也可供蓝图表现用
	UFUNCTION(BlueprintPure, Category = "Campfire")
	float GetWarmth01(const FVector& Location) const;
	// 当前是否可烹饪（点燃且玩家在交互半径内，以最近一次 1Hz 检查为准）
	UFUNCTION(BlueprintPure, Category = "Campfire")
	bool CanCookHere() const { return bLit && !bFell && bPlayerStationNotified; }

private:
	// 1Hz 主检查：燃料燃烧、玩家距离、回血、工作台登记、特效 LOD、画质档
	void ProximityCheck();
	// 光源闪烁（仅玩家靠近且点燃时由独立定时器驱动）
	void FlickerTick();
	// 按当前画质档/热降级步数设置光源阴影（静默，不弹窗）
	void ApplyQualityToLight();
	// 按点燃状态+玩家距离开关光源/粒子/闪烁定时器
	void RefreshEffects(bool bPlayerNearForEffects);
	// 工作台登记状态切换（进出交互半径/熄灭时统一走这里防漏清）
	void SetStationNotified(bool bNotified, AActor* PlayerActor);

	bool bLit = false;
	bool bFell = false;
	bool bPlayerStationNotified = false;
	bool bEffectsActive = false;
	// 回营状态机：-1 未定（首拍只定状态不报）/ 0 在营地外 / 1 在营地内
	int8 CampPresenceState = -1;
	// 上一拍玩家位置（传送判定用；首拍无上一拍时不判）
	FVector LastPlayerLocation = FVector::ZeroVector;
	bool bHasLastPlayerLocation = false;
	FTimerHandle CheckTimer;
	FTimerHandle FlickerTimer;
	// 检查间隔（秒）：1Hz 足够，Tick 分级口径
	static constexpr float CheckInterval = 1.f;
	static constexpr float FlickerInterval = 0.12f;
	// 回营滞回（cm）：进 SafeRadius 算回营，离开到 SafeRadius+此值
	// 之外才算离营，防在边界来回蹭反复触发
	static constexpr float CampExitHysteresis = 500.f;
	// 两拍（1s）间位移超过此值按传送处理（玩家疾跑 720cm/s，
	// 1200 留足帧率/地形余量）：死亡重生/读档落点不算走回营地
	static constexpr float CampTeleportJumpDistance = 1200.f;
};

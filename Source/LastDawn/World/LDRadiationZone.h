#pragma once
#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "Engine/World.h" // UWorld（静态 ImportSharedState 参数）
#include "TimerManager.h"
#include "LDSurvivalComponent.h" // ELDDamageSource（伤害委托的建议来源类型）
#include "LDRadiationZone.generated.h"

class USceneComponent;
class UBoxComponent;
class USphereComponent;
class UStaticMeshComponent;
class UPrimitiveComponent;
class UMaterialInterface;
class UMaterialInstanceDynamic;
class ALDPlayerCharacter;

// ============================================================================
// 辐射区 / 污染区探索系统（原创数值与文案）
// - 关卡里每片污染区放一个本 Actor：球形（默认，ZoneRadius）或盒形
//   （bUseBoxShape + BoxExtent）触发体积 + 强度等级 1~3。玩家在区内
//   按强度累积辐射值，离开后自然衰减；辐射值 0~100 四阶段：
//   <25 安全；25~50 轻微（仅提示）；50~75 中度（持续掉血）；
//   >=75 重度（掉血加速）。掉血不直接改主角/生存组件，经
//   OnRadiationDamage 委托广播，由集成层落到
//   ULDSurvivalComponent::ApplyDamageFromSource（见文末接线点）。
// - 辐射 != 感染：辐射是环境剂量（进区累积、离区衰减、靠防辐射服/
//   抗辐射药减免与净化），感染是病原载量（被咬/浑水/生肉累积、靠
//   抗感染药剂/篝火休息消退，见 Systems/LDInfectionComponent）。
//   两套数值、阈值、药物互不共用、互不清零；同处中/重度时两边掉血
//   会叠加，平衡时注意（本系统速率已按可叠加保守取值）。
// - 辐射值是玩家身体的全局量，不是某一片区的属性：多区重叠/先后
//   进出若各记一份会出现「离 A 区进 B 区辐射清零」与双份掉血。
//   故当前值/阶段/防护系数存于进程内共享状态（.cpp 静态结构），
//   所有区实例读写同一份；重叠时只按最高强度累积，掉血只由一个
//   「驱动区」广播（区内最高强度者，离区衰减期为最后驱动区，
//   其卸载则移交任一在册区）。值/阶段/盖革委托在所有在册区实例上
//   同步广播，HUD 绑任意一个实例即可（只绑一个，勿全绑，见文末）。
//   共享状态按 World 归属：换 World（PIE 重开/切图）自动清零，
//   读档 ImportState 先于区 BeginPlay 时保留导入值不清零；
//   子关卡流式卸载全部区时衰减暂停、数值保留，任一区重新加载后
//   继续衰减（存档值不受影响）。
// - 手机架构：无常驻 Tick。进/出区走 BeginOverlap/EndOverlap 事件
//   （不做每帧距离轮询、不全开 Overlap 扫描）；累积/衰减/掉血结算
//   走 0.5Hz 低频定时器（默认 2s 一拍），且只在玩家在任一区内或
//   辐射值 >0 时运行，无人在区且归零即停表，零轮询。盖革滴答是
//   独立低频定时器，仅玩家在区内时运行，间隔随强度缩短。
//   视觉占位远距隐藏靠一圈更大的 VisualRange 球的 overlap 事件
//   开关显隐，同样不轮询距离。
// - 视觉：边界警示标记柱（8 根，黄绿低饱和染色占位柱，非白膜、
//   无碰撞无阴影无粒子）+ 可选单层半透明壳（须集成层在
//   ShellMaterial 指定半透明黄绿材质，未指定时壳隐藏、只靠标记柱，
//   避免不透明大球遮挡画面）。均衡档即此规格，不挂粒子重载。
// - 只认主角 ALDPlayerCharacter：感染者/NPC 进区不累积、不触发。
// - 未编译验证：本机无 UE5 工具链，代码按 UE5.5 保守 API 编写，
//   首次编译/真机手感（累积/衰减/掉血速率、盖革节奏）待构建机
//   与真机确认。不要据此宣称已可玩。
// ============================================================================

// 辐射阶段。数值顺序即严重程度，勿重排（HUD 按序着色/存档兼容）。
UENUM(BlueprintType)
enum class ELDRadiationStage : uint8
{
	Safe     UMETA(DisplayName = "安全"), // < MildThreshold
	Mild     UMETA(DisplayName = "轻微"), // 仅 HUD/盖革提示，不掉血
	Moderate UMETA(DisplayName = "中度"), // 持续掉血
	Severe   UMETA(DisplayName = "重度")  // 掉血加速
};

// 存档结构：已集成进 FLDWorldSaveData.RadiationData（存档 v16，
// 与摩托数组同一次升版）。收集/恢复走下方静态
// ExportSharedState/ImportSharedState（无区实例在册也能用，
// 解决读档时区未流式加载的暂存问题）；实例 Export/ImportState
// 保留兼容。防护系数不入档：防辐射服/药效由装备/药物系统
// 读档后重新 SetProtectionContribution。旧档（<v16）恢复侧
// 按版本守卫整段跳过，不拿默认 0 覆盖活状态。
USTRUCT(BlueprintType)
struct LASTDAWN_API FLDRadiationSaveData
{
	GENERATED_BODY()
	UPROPERTY(EditAnywhere, BlueprintReadWrite) float RadiationValue = 0.f;
	// 结构版本，预留字段演进（当前恒 1，Import 对未知高版本只读已知字段）。
	UPROPERTY(EditAnywhere, BlueprintReadWrite) int32 SaveVersion = 1;
};

// 辐射值变化：当前值 + 阶段。定时器结算带节流（累计变化
// >= BroadcastMinDelta 才广播，阶段变化必广播），HUD 不刷屏。
// 所有在册区实例同步广播同一份共享状态，HUD 只绑一个实例。
DECLARE_DYNAMIC_MULTICAST_DELEGATE_TwoParams(FOnLDRadiationChanged,
	float, RadiationValue, ELDRadiationStage, Stage);
// 阶段跨越：旧阶段 -> 新阶段。HUD 变色/图标、音效层可绑它；
// 本类自身不弹窗（静默口径，与感染系统一致）。
DECLARE_DYNAMIC_MULTICAST_DELEGATE_TwoParams(FOnLDRadiationStageChanged,
	ELDRadiationStage, OldStage, ELDRadiationStage, NewStage);
// 阶段掉血一拍：集成层绑它落血，建议
//   Player->FindComponentByClass<ULDSurvivalComponent>()
//     ->ApplyDamageFromSource(DamageAmount, false, SuggestedSource,
//                             TEXT("辐射污染"));
// SuggestedSource 为 ELDDamageSource::Radiation（集成批尾部追加，
// 死因文本写辐射专属句）。只由驱动区广播一次，
// 绑任意一个实例都不会漏（驱动区移交时广播随之移交到新驱动区，
// 故集成层须绑全部实例或绑一个常驻实例，见文末接线点第 2 条）。
DECLARE_DYNAMIC_MULTICAST_DELEGATE_ThreeParams(FOnLDRadiationDamage,
	AActor*, Player, float, DamageAmount, ELDDamageSource, SuggestedSource);
// 盖革计数器滴答：仅玩家在区内时按强度间隔广播（强度越高间隔
// 越短）。音频已接：GameMode 全绑 -> ULDAudioManager::
// PlayGeigerClick（50ms 节流去重同拍多区广播），不要在回调里
// 另开循环音效（离区即停表，天然收尾）。
DECLARE_DYNAMIC_MULTICAST_DELEGATE_TwoParams(FOnLDGeigerTick,
	int32, IntensityLevel, float, ClickIntervalSeconds);
// 玩家进/出本区：ZoneActor 为触发的区实例，IntensityLevel 为该区
// 强度。HUD 可据此做「进入污染区」区域提示（节流由提示方负责）。
DECLARE_DYNAMIC_MULTICAST_DELEGATE_TwoParams(FOnLDRadiationZonePlayerEvent,
	AActor*, ZoneActor, int32, IntensityLevel);

UCLASS(Blueprintable)
class LASTDAWN_API ALDRadiationZone : public AActor
{
	GENERATED_BODY()
public:
	ALDRadiationZone();
	virtual void BeginPlay() override;
	virtual void EndPlay(const EEndPlayReason::Type EndPlayReason) override;
	virtual void OnConstruction(const FTransform& Transform) override;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Radiation")
	USceneComponent* Root = nullptr;

	// ---- 触发体积（二选一，bUseBoxShape 切换，另一个关碰撞）----
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Radiation")
	USphereComponent* TriggerSphere = nullptr;
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Radiation")
	UBoxComponent* TriggerBox = nullptr;
	// 视觉显隐圈（半径 = 区半径 + VisualShowMargin）：玩家进圈才显示
	// 标记柱/壳，出圈隐藏。只做 overlap 事件，不轮询距离。
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Radiation")
	USphereComponent* VisualRangeSphere = nullptr;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Radiation")
	bool bUseBoxShape = false;
	// 球形半径（cm）；盒形时用作视觉圈/标记的等效半径基准。
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Radiation",
		meta = (ClampMin = "100.0"))
	float ZoneRadius = 2000.f;
	// 盒形半尺寸（cm），仅 bUseBoxShape 时生效。
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Radiation")
	FVector BoxExtent = FVector(2000.f, 2000.f, 500.f);
	// 强度等级 1~3（1 弱污染/2 中污染/3 强污染核心区），
	// 累积速率与盖革间隔按等级取下表，超界自动钳制。
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Radiation",
		meta = (ClampMin = "1", ClampMax = "3"))
	int32 IntensityLevel = 1;

	// ---- 阈值（骨架数值，真机手玩后调）----
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Radiation|Stage",
		meta = (ClampMin = "0", ClampMax = "100"))
	float MaxRadiation = 100.f;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Radiation|Stage",
		meta = (ClampMin = "0", ClampMax = "100"))
	float MildThreshold = 25.f;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Radiation|Stage",
		meta = (ClampMin = "0", ClampMax = "100"))
	float ModerateThreshold = 50.f;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Radiation|Stage",
		meta = (ClampMin = "0", ClampMax = "100"))
	float SevereThreshold = 75.f;

	// ---- 累积 / 衰减（每秒，未计防护减免）----
	// 1 级：约 71s 进轻微、143s 进中度——弱污染区可短时搜刮。
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Radiation|Gain",
		meta = (ClampMin = "0"))
	float GainPerSecLevel1 = 0.35f;
	// 2 级：约 31s 进轻微、63s 进中度——无防护只能快进快出。
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Radiation|Gain",
		meta = (ClampMin = "0"))
	float GainPerSecLevel2 = 0.8f;
	// 3 级：约 16s 进轻微、31s 进中度、47s 进重度——核心区须防护。
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Radiation|Gain",
		meta = (ClampMin = "0"))
	float GainPerSecLevel3 = 1.6f;
	// 离区自然衰减：0.15/s，50 点约 5.5 分钟消退——逼玩家用净化
	// 手段或回营休整，而不是站门口等它自己好。区内不衰减（只累积）。
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Radiation|Decay",
		meta = (ClampMin = "0"))
	float DecayPerSec = 0.15f;

	// ---- 阶段掉血（每秒，经 OnRadiationDamage 广播，不直接扣血）----
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Radiation|Damage",
		meta = (ClampMin = "0"))
	float ModerateDamagePerSec = 0.12f;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Radiation|Damage",
		meta = (ClampMin = "0"))
	float SevereDamagePerSec = 0.4f;

	// ---- 定时器 / 盖革 ----
	// 结算间隔（秒），默认 2s = 0.5Hz：累积/衰减/掉血按拍乘间隔。
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Radiation|Timer",
		meta = (ClampMin = "0.5"))
	float UpdateIntervalSeconds = 2.f;
	// 定时器结算广播节流：距上次广播累计变化小于此值且阶段未变
	// 则不广播（净化/导入等事件驱动改值恒广播，不受节流）。
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Radiation|Timer",
		meta = (ClampMin = "0"))
	float BroadcastMinDelta = 0.1f;
	// 盖革滴答间隔（秒）按强度：1 级稀疏、3 级急促。
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Radiation|Geiger",
		meta = (ClampMin = "0.05"))
	float GeigerIntervalLevel1 = 1.0f;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Radiation|Geiger",
		meta = (ClampMin = "0.05"))
	float GeigerIntervalLevel2 = 0.5f;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Radiation|Geiger",
		meta = (ClampMin = "0.05"))
	float GeigerIntervalLevel3 = 0.25f;

	// ---- 视觉占位 ----
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Radiation|Visual")
	bool bShowVisuals = true;
	// 视觉圈超出区半径的余量（cm）：玩家走进此范围才显示标记/壳。
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Radiation|Visual",
		meta = (ClampMin = "0"))
	float VisualShowMargin = 2500.f;
	// 半透明壳材质（集成层指定：黄绿低饱和、半透明、双面、无光照
	// 或弱光照，移动端单层）。未指定时壳隐藏，只显示标记柱——
	// 宁可没有壳，也不放不透明白球遮挡画面。
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Radiation|Visual")
	UMaterialInterface* ShellMaterial = nullptr;
	// 标记柱颜色（末世黄绿低饱和，与感染毒雾/篝火暖光区分）。
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Radiation|Visual")
	FLinearColor MarkerColor = FLinearColor(0.45f, 0.55f, 0.18f, 1.f);
	// 显示的标记柱数量 0~8（构造固定 8 根，超出的隐藏）。
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Radiation|Visual",
		meta = (ClampMin = "0", ClampMax = "8"))
	int32 VisibleMarkerCount = 8;

	UPROPERTY(BlueprintAssignable, Category = "Radiation")
	FOnLDRadiationChanged OnRadiationChanged;
	UPROPERTY(BlueprintAssignable, Category = "Radiation")
	FOnLDRadiationStageChanged OnRadiationStageChanged;
	UPROPERTY(BlueprintAssignable, Category = "Radiation")
	FOnLDRadiationDamage OnRadiationDamage;
	UPROPERTY(BlueprintAssignable, Category = "Radiation")
	FOnLDGeigerTick OnGeigerTick;
	UPROPERTY(BlueprintAssignable, Category = "Radiation")
	FOnLDRadiationZonePlayerEvent OnPlayerEnteredZone;
	UPROPERTY(BlueprintAssignable, Category = "Radiation")
	FOnLDRadiationZonePlayerEvent OnPlayerExitedZone;

	// ---- 查询（共享状态，调哪个实例结果相同）----
	UFUNCTION(BlueprintPure, Category = "Radiation")
	float GetRadiationValue() const;
	UFUNCTION(BlueprintPure, Category = "Radiation")
	float GetRadiation01() const;
	UFUNCTION(BlueprintPure, Category = "Radiation")
	ELDRadiationStage GetStage() const;
	// 阶段中文名（HUD 文案直接用，避免各处再写一遍映射）。
	UFUNCTION(BlueprintPure, Category = "Radiation")
	FText GetStageDisplayName() const;
	// 本区强度钳制后的有效等级 1~3。
	UFUNCTION(BlueprintPure, Category = "Radiation")
	int32 GetEffectiveIntensityLevel() const;
	// 玩家当前所在区的最高强度（不在任何区为 0）；重叠取最高。
	UFUNCTION(BlueprintPure, Category = "Radiation")
	int32 GetActiveIntensityLevel() const;
	// 玩家是否在本区内（本实例口径）。
	UFUNCTION(BlueprintPure, Category = "Radiation")
	bool IsPlayerInsideThisZone() const { return bPlayerInside; }
	// 本区当前每秒累积速率（未计防护；按本区强度取表）。
	UFUNCTION(BlueprintPure, Category = "Radiation")
	float GetGainPerSec() const;

	// ---- 防护减免（装备/药物集成调用）----
	// 防护系数 0~1 = 阻挡比例：实际累积 = 速率 * (1 - 系数)。
	// 1 = 全防护不累积（但已累积值仍按衰减/净化消退，不瞬间清零）。
	// 简单口径：直接设定总系数（等价于名为 Manual 的一份贡献）。
	// 防辐射服与抗辐射药同时生效时请用带来源的贡献接口叠加，
	// 避免一方到期清零时误清另一方（见下）。
	UFUNCTION(BlueprintCallable, Category = "Radiation")
	void SetProtectionFactor(float Factor);
	// 带来源的防护贡献：SourceId 区分来源（如 "HazmatSuit" 防辐射服、
	// "AntiRadDrug" 抗辐射药），Factor 0~1；多来源按
	// 总阻挡 = 1 - Π(1 - 各贡献) 合成（边际递减，防叠满无敌）。
	// Factor<=0 等价于移除该来源贡献。
	UFUNCTION(BlueprintCallable, Category = "Radiation")
	void SetProtectionContribution(FName SourceId, float Factor);
	UFUNCTION(BlueprintCallable, Category = "Radiation")
	void ClearProtectionContribution(FName SourceId);
	// 当前合成防护系数 0~1。
	UFUNCTION(BlueprintPure, Category = "Radiation")
	float GetProtectionFactor() const;

	// ---- 净化 / 直接增减（药物、事件、污染食物集成调用）----
	// 净化：辐射值直接清零并广播（强效净化针/回营医疗等）。
	// 不动感染值（辐射 != 感染）。玩家仍在区内时清零后继续累积。
	UFUNCTION(BlueprintCallable, Category = "Radiation")
	void ClearRadiation();
	// 部分降低（普通抗辐射药一次降 Amount 点）；返回实际降低量。
	// 本函数只降辐射值，不扣背包——物品消耗由集成层决定，
	// 建议辐射为 0 时不消耗药品（先查 GetRadiationValue）。
	UFUNCTION(BlueprintCallable, Category = "Radiation")
	float ReduceRadiation(float Amount);
	// 直接增加（吃污染食物/喝污染水等事件）；返回实际增加量。
	// 不经防护减免（已入口的剂量防护服挡不住，口径由调用方定）。
	UFUNCTION(BlueprintCallable, Category = "Radiation")
	float AddRadiation(float Amount);
	// 死亡/重生重置：清零 + 清防护贡献 + 停表广播。集成层在重生
	// 流程与 ULDSurvivalComponent::RestoreFull 并列调用（幂等）。
	// 注意：防护贡献清掉后，仍穿着的防辐射服须由装备系统重新
	// SetProtectionContribution，否则重生后防护失效。
	UFUNCTION(BlueprintCallable, Category = "Radiation")
	void ResetForRespawn();

	// ---- 运行时调整 ----
	// 运行时改区半径并同步触发球/视觉圈/标记/壳（编辑器里改属性
	// 走 OnConstruction，运行时改属性不自动同步，请调本函数）。
	UFUNCTION(BlueprintCallable, Category = "Radiation")
	void SetZoneRadius(float NewRadius);

	// ---- 存档（已集成：FLDWorldSaveData.RadiationData，v16）----
	FLDRadiationSaveData ExportState() const;
	// 导入：钳制到 0..MaxRadiation 后广播一次并按需启表；
	// 可先于区 BeginPlay 调用（共享状态保留导入值，见类注释）。
	void ImportState(const FLDRadiationSaveData& Data);
	// 静态共享状态出入口（集成批新增）：辐射值是全局量，存档/
	// 重生不该依赖关卡里恰好有区实例在册（流式未加载/关卡未摆
	// 区时实例方法无从调用）。Export 直接读共享值；Import 在有
	// 在册区时转调其 ImportState（阈值/广播/启表口径一致），
	// 无区时直接写共享状态并按默认阈值 25/50/75 定阶段、标记
	// 待导入，首个区 BeginPlay 时保留该值并接管结算/衰减；
	// World 传调用方当前游戏 World（可空，空则走待导入标记）。
	// ResetSharedForRespawn 同理：有区转调实例版，无区直接清
	// 共享值+防护贡献。GameMode 重生与存档子系统走这三个。
	static FLDRadiationSaveData ExportSharedState();
	static void ImportSharedState(const FLDRadiationSaveData& Data,
		UWorld* World);
	static void ResetSharedForRespawn();
	// 静态共享口（防辐射物品批新增）：背包用药/装备防护不依赖
	// 关卡里恰好有区实例在册（流式未加载/关卡未摆区时实例方法
	// 无从调用，与存档静态口同理）。有在册区时转调实例版
	// （广播/启表口径一致）；无区时直接读写共享状态，阶段按
	// 默认阈值 25/50/75 判定，首个区 BeginPlay 接管后下一拍
	// 按其配置重算。防护贡献不入档（见存档结构注释）。
	static float GetSharedRadiationValue();
	static float ReduceSharedRadiation(float Amount);
	static void SetSharedProtectionContribution(FName SourceId,
		float Factor);
	// 抗辐射片（AntiRadPill）一次降低量：35 点约把中度（50~75）
	// 拉回轻微、重度（75+）拉回中度，一片不清空，逼玩家备
	// 两片进核心区或穿防辐射服（防护 0.65 见装备表）。物品
	// 登记/配方/图标见 LDItemTypes / LDCraftingComponent /
	// Tools/generate_item_icons.py；背包 UseItemInSlot 辐射
	// 为 0 时不消耗（对齐抗感染药剂口径）。
	static constexpr float AntiRadPillReduceAmount = 35.f;

private:
	UFUNCTION()
	void HandleTriggerBeginOverlap(UPrimitiveComponent* OverlappedComponent,
		AActor* OtherActor, UPrimitiveComponent* OtherComp,
		int32 OtherBodyIndex, bool bFromSweep, const FHitResult& SweepResult);
	UFUNCTION()
	void HandleTriggerEndOverlap(UPrimitiveComponent* OverlappedComponent,
		AActor* OtherActor, UPrimitiveComponent* OtherComp,
		int32 OtherBodyIndex);
	UFUNCTION()
	void HandleVisualBeginOverlap(UPrimitiveComponent* OverlappedComponent,
		AActor* OtherActor, UPrimitiveComponent* OtherComp,
		int32 OtherBodyIndex, bool bFromSweep, const FHitResult& SweepResult);
	UFUNCTION()
	void HandleVisualEndOverlap(UPrimitiveComponent* OverlappedComponent,
		AActor* OtherActor, UPrimitiveComponent* OtherComp,
		int32 OtherBodyIndex);

	ELDRadiationStage ComputeStage(float Value) const;
	// 共享辐射值统一改值入口：钳制、阶段判定、向所有在册区广播。
	// 阈值/上限/速率取调用（驱动）实例的配置，各区实例请保持一致
	// （默认即一致；关卡里只改强度与半径，不要逐区改阈值表）。
	void SetRadiationValue(float NewValue, bool bForceBroadcast);
	void HandlePlayerEnter(ALDPlayerCharacter* Player);
	void HandlePlayerExit(ALDPlayerCharacter* Player);
	// 驱动区选举：区内最高强度者 > 最后驱动区 > 任一在册区。
	ALDRadiationZone* ResolveDriverZone();
	// 保证只有驱动区跑结算/盖革定时器；无人在区且辐射归零全停表。
	void RefreshDriverAndTimers();
	void StopOwnTimers();
	void UpdateGeigerTimer();
	void ApplyMarkerTint();
	float GetGainPerSecForLevel(int32 Level) const;

	// 0.5Hz 结算一拍（仅驱动区运行）：累积/衰减/阶段掉血/广播。
	void RadiationUpdateTick();
	// 盖革滴答一拍（仅驱动区、玩家在区内时运行）。
	void GeigerTick();
	// 同步触发体积形状/半径/视觉圈/标记位置/壳缩放与材质。
	void SyncShapeAndVisuals();
	void RefreshVisualVisibility();
	UPrimitiveComponent* GetActiveTrigger() const;
	float GetGeigerIntervalForLevel(int32 Level) const;

	bool bPlayerInside = false;
	bool bPlayerInVisualRange = false;
	FTimerHandle UpdateTimerHandle;
	FTimerHandle GeigerTimerHandle;
	// 当前盖革表间隔（强度变化时据此判断是否重设定时器）。
	float ActiveGeigerInterval = 0.f;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Radiation|Visual",
		meta = (AllowPrivateAccess = "true"))
	UStaticMeshComponent* ShellMesh = nullptr;
	// 边界标记柱（构造固定 8 根，VisibleMarkerCount 控制显示数）。
	UPROPERTY()
	TArray<UStaticMeshComponent*> MarkerMeshes;
	// 标记柱染色 MID（只建一次缓存复用，手机内存口径同 CropPlot）。
	UPROPERTY()
	UMaterialInstanceDynamic* MarkerMaterial = nullptr;
};

// ============================================================================
// 集成状态（已接通 1/2/3/4/5/6/7/8，9 待做）：
// 1. 【已接】关卡已幂等摆工厂辐射区示例×1（熔炉工业区据点
//    中心、强度 2、半径 2000 球形，create_main_level.py
//    RADIATION_ZONE_PLACEMENTS + 校验 + 重建保留）。正式标记
//    柱/雾墙美术资产就绪后替换占位柱网格与 ShellMaterial。
// 2. 【已接】HUD 值/阶段委托只绑一个区（多区同步广播防重复
//    刷新，该区卸载后补绑改绑）、进区提示绑全部区并节流；
//    GameMode 绑全部区 OnRadiationDamage（驱动区移交不漏播、
//    AddUnique 防重复），流式后生成的区靠 1s 节拍/HUD 补绑
//    定时器补绑。切勿对值/阶段委托全绑后做累加类处理。
// 3. 【已接】掉血落地：GameMode 绑 OnRadiationDamage 调
//    ApplyDamageFromSource(Amount, false, Radiation,
//    TEXT("辐射污染"))；ELDDamageSource 已尾部追加 Radiation，
//    死因文本辐射专属。
// 4. 【已接】HUD 辐射条（感染条正下方条件槽、为 0 隐藏、
//    阶段色+标签事件驱动）+ 进区 Toast（10 秒节流）。与感染
//    条并列独立、未合并。
// 5. 【已接】防护接线（防辐射物品批）：抗辐射片 AntiRadPill
//    背包 UseItemInSlot 走静态 ReduceSharedRadiation（辐射为
//    0 不消耗、失败 UI 播错误音）；防辐射服 HazmatSuit 复用
//    Body 护甲槽（FLDArmorDef.RadiationProtection=0.65），
//    装备组件在穿/卸/损坏/读档时经静态
//    SetSharedProtectionContribution 上报。两件物品/工作台
//    配方/图标已补；掉落来源与净化针仍待做。
// 6. 【已接】盖革音频：GameMode 绑全部区 OnGeigerTick 调
//    PlayGeigerClick，Catalog.GeigerClick 槽位
//    /Game/Audio/SFX/SC_GeigerClick（自制程序化 WAV，见
//    Content/Audio/LICENSES/SC_GeigerClick_SelfMade.txt）；
//    频率 1/2/4 声每秒由本类定时器保证，离区停表即停。
// 7. 【已接】存档 v16 WorldData.RadiationData（与摩托同一次
//    升版，旧档整段跳过）；收集/恢复走静态 ExportSharedState/
//    ImportSharedState，无区在册也能暂存、首个区 BeginPlay
//    接管。防护不入档，读档后装备组件 ImportState 重报
//    （第 5 点已接）。
// 8. 【已接】重生调 ResetSharedForRespawn()（GameMode 与感染
//    ResetForRespawn 并列），其后 GameMode 调装备组件
//    RefreshRadiationProtection 重报仍穿着的防辐射服。
// 9. 【待做】污染食物/水（若做）：食用时调 AddRadiation，
//    与感染系统分开判定、分开文案。
// ============================================================================

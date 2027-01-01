#pragma once
#include "CoreMinimal.h"
#include "LDBuildPiece.h"
#include "TimerManager.h"
#include "LDTripwireAlarm.generated.h"

class UBoxComponent;
class UStaticMeshComponent;
class UMaterialInstanceDynamic;
class USoundBase;
class ALDTripwireAlarm;

// 绊索警报存档（纯数据，与 FLDRainCollectorSaveData 同口径）。
// 已接入存档（v11）：ULDSaveSubsystem 存档时全图收集
// ExportState 进 FLDWorldSaveData.TripwireAlarms（关卡预置
// Tripwire_Camp_01/02 与玩家自建件同覆盖），读档在建造组件
// 重生自建件之后按 AlarmId 对号 ImportState，一次性已触发
// （bArmed=false）读档不重新武装、冷却不进存档；旧档（v10
// 及以前）无此数组，保持关卡初始武装。AlarmId 关卡预置填
// 唯一值，留空 BeginPlay 按落点坐标派生
// TripwireAlarm_Built_<X>_<Y>（同收集器口径）。
USTRUCT(BlueprintType)
struct LASTDAWN_API FLDTripwireAlarmSaveData
{
	GENERATED_BODY()
	UPROPERTY() FName AlarmId = NAME_None;
	// 是否仍武装（一次性触发后为 false，待玩家重新布置）
	UPROPERTY() bool bArmed = true;
};

// 警报触发：集成方绑此委托上 Toast（ULDTouchHUDWidget::
// ShowToast，如「绊索警报：营地东侧有感染者」）/小地图标记/
// NPC 警戒。本类不直接碰 HUD（HUD 由主角侧持有，耦合方向与
// 雨水收集器取水委托一致：设施广播、集成方表现）。
DECLARE_DYNAMIC_MULTICAST_DELEGATE_TwoParams(FOnLDTripwireTriggered,
	ALDTripwireAlarm*, Alarm, AActor*, TriggerActor);
// 重新武装（冷却结束自动恢复/玩家交互重新布置时广播，蓝图
// 接绷紧音效/视觉恢复用）
DECLARE_DYNAMIC_MULTICAST_DELEGATE_OneParam(FOnLDTripwireRearmed,
	ALDTripwireAlarm*, Alarm);

// ============================================================================
// 绊索警报（营地防御预警构件，对标《明日之后》营地防御，只借
// 玩法不抄素材）
// - 玩法：两根木桩间拉一根纤维绊索挂废铁罐，感染者（含 Boss）
//   穿过触发盒即触发警报：广播 OnTripwireTriggered（Toast 接口
//   预留见委托注释）+ 若配了 AlarmSound 走 ULDAudioManager
//   PlayOneShotAtLocation 播罐子哐当声（资产缺失/未配静默，
//   不编造音效资产）。玩家/营地 NPC 默认不触发（开关可开，
//   开了玩家自己进出营地也会响，慎开）；野生动物不触发。
// - 防刷屏：触发后进 CooldownSeconds 冷却，冷却内再踩不广播
//   不播声，绊索视觉垂落示意已触发；冷却结束自动重新武装。
//   bOneShot=true 时触发后永久解除（绊索垂落+罐子落地视觉），
//   须玩家走近交互重新布置（Interact 免费重新武装，纤维重绑
//   不耗材料，骨架口径待真机调）或集成方调 RearmAlarm()。
// - 手机架构：不开 Tick、无常驻定时器。重叠事件驱动触发，
//   冷却用一次性定时器。触发盒只做 QueryOnly 重叠、不阻挡
//   移动。占位视觉：双木桩+三段垂索+废铁罐（引擎 Cube/
//   Cylinder 染色拼装，灰黄低饱和非白膜），全部不投阴影，
//   默认均衡档零额外阴影开销。对象池友好：ResetAlarmState
//   清冷却恢复武装，回收复用前调用。
// - 建造接线：继承 ALDBuildPiece，构件表 TripwireAlarm 行
//   PieceClass 显式指本类（同 RainCollector 口径），造价
//   纤维+废铁。耐久走继承 Health（构件表 MaxHealth 60），
//   触发不损耗耐久（绊索可重复用，损耗只来自被攻击/拆除）；
//   存档同步口径见存档结构注释。
// ⚠️ 未编译验证（本机无 UE 环境），数值均为骨架值待真机手玩调。
// ============================================================================
UCLASS(Blueprintable)
class LASTDAWN_API ALDTripwireAlarm : public ALDBuildPiece
{
	GENERATED_BODY()
public:
	ALDTripwireAlarm();
	virtual void BeginPlay() override;
	virtual void EndPlay(const EEndPlayReason::Type EndPlayReason) override;

	// 双木桩（Cube 染色拼装，蓝图可换正式网格）
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "TripwireAlarm")
	UStaticMeshComponent* PostMeshA = nullptr;
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "TripwireAlarm")
	UStaticMeshComponent* PostMeshB = nullptr;
	// 废铁罐（Cylinder 挂在 A 桩顶旁，触发时垂落，见 RefreshVisual）
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "TripwireAlarm")
	UStaticMeshComponent* CanMesh = nullptr;
	// 触发盒：横跨双桩之间，只重叠不阻挡
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "TripwireAlarm")
	UBoxComponent* TriggerBox = nullptr;
	// 绊索本体走继承 Mesh（三段垂索的中间段，见 EnsureVisuals；
	// 两侧斜段为 WireMeshA/B）

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "TripwireAlarm")
	UStaticMeshComponent* WireMeshA = nullptr;
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "TripwireAlarm")
	UStaticMeshComponent* WireMeshB = nullptr;

	// 存档对号标记：关卡预置可填唯一值；留空按落点坐标派生
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "TripwireAlarm")
	FName AlarmId = NAME_None;
	// 交互距离（cm，与收集器/尖刺陷阱 350 对齐）
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "TripwireAlarm",
		meta = (ClampMin = "0.0"))
	float InteractRange = 350.f;
	// 布置位置名（Toast 文案用，如「营地东侧」；留空集成方用
	// 通用文案。本类只透传不拼文案，本地化在集成方）
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "TripwireAlarm")
	FText LocationLabel;

	// 一次性：true 触发后解除须手动重新布置；false 冷却后自动恢复
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "TripwireAlarm|Alarm")
	bool bOneShot = false;
	// 触发后冷却秒数（防一群感染者连环刷屏；骨架值 25 秒）
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "TripwireAlarm|Alarm",
		meta = (ClampMin = "0.0"))
	float CooldownSeconds = 25.f;
	// 开局是否武装（关卡预置已触发的残骸可填 false）
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "TripwireAlarm|Alarm")
	bool bStartArmed = true;
	// 警报音效（废铁罐哐当声，软引用只存路径；留空只广播委托，
	// 集成方也可在委托里播自己的音。正式 CC0 音频槽位待音频线
	// 分配，本类不编造资产路径）
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "TripwireAlarm|Alarm")
	TSoftObjectPtr<USoundBase> AlarmSound;

	// 触发对象配置：感染者恒触发；玩家/NPC 默认不触发
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "TripwireAlarm|Trigger")
	bool bTriggerOnPlayer = false;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "TripwireAlarm|Trigger")
	bool bTriggerOnNPC = false;

	UPROPERTY(BlueprintAssignable, Category = "TripwireAlarm")
	FOnLDTripwireTriggered OnTripwireTriggered;
	UPROPERTY(BlueprintAssignable, Category = "TripwireAlarm")
	FOnLDTripwireRearmed OnTripwireRearmed;

	// 统一交互入口（主角 Interact 射线命中时调用，同收集器
	// 签名）：未武装（一次性已触发）时重新布置返回 true；
	// 已武装/冷却中/超距返回 false，状态看 GetInteractPrompt。
	UFUNCTION(BlueprintCallable, Category = "TripwireAlarm|Interact")
	bool Interact(AActor* Interactor);
	UFUNCTION(BlueprintPure, Category = "TripwireAlarm|Interact")
	FText GetInteractPrompt() const;

	// 重新武装（清冷却、绊索绷紧视觉、广播 OnTripwireRearmed）；
	// 已武装且不在冷却时无动作不广播
	UFUNCTION(BlueprintCallable, Category = "TripwireAlarm")
	void RearmAlarm();
	// 对象池回收/关卡重置：清冷却、恢复开局武装状态与视觉。
	// 不广播事件。
	UFUNCTION(BlueprintCallable, Category = "TripwireAlarm")
	void ResetAlarmState();

	// 当前是否武装且不在冷却（踩入会触发）
	UFUNCTION(BlueprintPure, Category = "TripwireAlarm")
	bool IsArmed() const { return bArmed && !bCoolingDown; }
	UFUNCTION(BlueprintPure, Category = "TripwireAlarm")
	bool IsCoolingDown() const { return bCoolingDown; }

	// 存档导出/导入（集成状态见 FLDTripwireAlarmSaveData 注释）。
	// ImportState 不广播事件；AlarmId 以本台配置/派生为准不被
	// 存档覆盖。须在 BeginPlay 之后调用。
	FLDTripwireAlarmSaveData ExportState() const;
	void ImportState(const FLDTripwireAlarmSaveData& Data);

private:
	UFUNCTION()
	void HandleTriggerBeginOverlap(UPrimitiveComponent* OverlappedComp,
		AActor* OtherActor, UPrimitiveComponent* OtherComp,
		int32 OtherBodyIndex, bool bFromSweep, const FHitResult& SweepResult);

	bool ShouldTrigger(AActor* Actor) const;
	// 触发结算：广播+播声+进冷却/一次性解除+视觉垂落
	void TriggerAlarm(AActor* TriggerActor);
	// 冷却结束：自动重新武装（非一次性）
	void HandleCooldownFinished();
	// 占位拼装（BeginPlay 一次）：木桩/三段垂索/废铁罐，
	// 蓝图已指定网格时不覆盖
	void EnsureVisuals();
	// 按武装状态刷视觉：武装=绊索绷紧罐子高挂；触发/冷却=
	// 绊索垂落罐子落地（肉眼可辨状态）
	void RefreshVisual();
	void ApplyPlaceholderTint(UMaterialInstanceDynamic*& Mid,
		UStaticMeshComponent* MeshComp, const FLinearColor& Color);

	bool bArmed = true;
	bool bCoolingDown = false;
	UPROPERTY(Transient)
	UMaterialInstanceDynamic* PostTintMaterialA = nullptr;
	UPROPERTY(Transient)
	UMaterialInstanceDynamic* PostTintMaterialB = nullptr;
	UPROPERTY(Transient)
	UMaterialInstanceDynamic* WireTintMaterial = nullptr;
	UPROPERTY(Transient)
	UMaterialInstanceDynamic* WireTintMaterialA = nullptr;
	UPROPERTY(Transient)
	UMaterialInstanceDynamic* WireTintMaterialB = nullptr;
	UPROPERTY(Transient)
	UMaterialInstanceDynamic* CanTintMaterial = nullptr;
	FTimerHandle CooldownTimer;
};

#pragma once
#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "LDBedroll.generated.h"

class USceneComponent;
class UStaticMeshComponent;
class ALDBedroll;

// 睡眠存档数据（ULDSaveGameEx.SleepData，存档 v19 新增）：
// LastSleptDay 为「最近一次睡眠醒来那天的 DayCount」（傍晚入睡
// 醒来是次日、午夜后入睡醒来是当日，统一按醒来日记，见 .cpp
// NightKeyFor）。0 = 从未睡过。旧档（<19）无此字段，读档按
// LoadedSaveVersion < 19 整段跳过恢复、保持默认 0，不把当前
// 会话已睡记录清掉（与伙伴犬/技能同口径）。
USTRUCT(BlueprintType)
struct LASTDAWN_API FLDSleepSaveData
{
	GENERATED_BODY()
	UPROPERTY(EditAnywhere, BlueprintReadWrite) int32 LastSleptDay = 0;
	// 结构版本，预留字段演进（当前恒 1）。
	UPROPERTY(EditAnywhere, BlueprintReadWrite) int32 SaveVersion = 1;
};

// 睡眠结果/拒绝原因中文短句（转 HUD 既有单槽 Toast，与伙伴犬
// OnDogMessage 同通道；本类不直接依赖 UI 类）。
DECLARE_DYNAMIC_MULTICAST_DELEGATE_OneParam(FOnLDBedrollMessage, FText, Message);
// 成功睡到黎明时广播（蓝图接音效等演出用；C++ 侧时间跳变与
// 数值结算已在广播前完成，黑屏演出在结算前走
// OnSleepFadeRequested，见下）。
DECLARE_DYNAMIC_MULTICAST_DELEGATE_OneParam(FOnLDBedrollSlept, ALDBedroll*, Bedroll);
// 黑屏演出请求（单播带返回值）：判定通过、结算前同步调用。
// 监听方（主角转发 TouchHUD 懒创建 ULDSleepFadeWidget）起播
// 成功返回 true，本类挂起结算等全黑回调
// OnSleepFadeBlackReached 再结算，玩家看不见时间跳变；无监听
// 或返回 false（已在播放/暂停死亡界面/控件不可用）时本类
// 直接结算兜底，行为不回退。监听方须保证返回 true 后全黑
// 回调恰好到达一次（ULDSleepFadeWidget 不变量：自然播完/
// 跳过/HideImmediately 三路都补发）。
DECLARE_DYNAMIC_DELEGATE_RetVal_TwoParams(bool, FOnLDBedrollSleepFadeRequested,
	ALDBedroll*, Bedroll, AActor*, Interactor);

// ============================================================================
// 床铺（睡眠系统，末世营地休息点）
// - 规则：仅夜晚可睡（ALDDayNightCycle::IsNight）；夜袭进行中
//   （ALDNightRaidManager::bRaidActive）或 DangerRadius 内有活
//   感染者不能睡，Toast 说明原因；每夜只能睡一次（按醒来日
//   DayCount 记 LastSleptDay，全图共享静态量，多张床共用同一
//   记录，口径同 ALDRadiationZone 共享辐射值）；睡后经昼夜系统
//   公开接口 ALDDayNightCycle::SkipToDawn 跳到次日黎明——走
//   自然黎明边沿同一套结算（曙光一日/夜袭存活/采集再生），
//   不直接改 TimeOfDay 绕过结算。白天交互只提示不跳时。
// - 恢复/代价（骨架值待真机手玩调）：体力回满、生命 +25% 上限
//   （钳上限）、体温回中性；饱食 -12、水分 -15（钳 0 不致死，
//   走 Eat/Drink 负增量钳制，不触发饥饿扣血）。
// - 外观：程序化低模三件（床垫+枕头+毯子，引擎 Cube 拉伸 +
//   灰黄低饱和染色，非白兜底，与 LDWorkbench 占位盒同口径）；
//   蓝图子类/关卡实例指定正式网格后以其为准（BeginPlay 只在
//   网格为空时填占位，不覆盖）。床垫开 QueryOnly 碰撞供玩家
//   交互射线命中（ECC_Visibility 阻挡），不挡移动。
// - 手机架构：不开 Tick、无定时器。危险检查（全图感染者扫描）
//   只在玩家按下交互那一刻做一次；默认均衡档打开就能用，
//   不挂极致档。交互入口由 ALDPlayerCharacter::Interact 射线
//   分支转发（与工作台/储物箱同口径）。
// - 成就：首次成功睡眠调 ULDAchievementComponent::NotifySlept
//   解锁「长夜好眠」（TryUnlock 幂等，重复睡不重复弹）。
// - 黑屏演出：Interact 只做判定，判定通过后经
//   OnSleepFadeRequested 请求播放黑屏（主角绑、转发 TouchHUD
//   的 ULDSleepFadeWidget，ZOrder 40 高于战斗区），全黑回调
//   OnSleepFadeBlackReached 里执行原结算（SkipToDawn+恢复+
//   成就+MarkDirty+OnSlept+消息）；无监听/起播失败直接结算
//   兜底。演出期间全图共享防重复交互（再 Interact 拒绝并
//   Toast 说明），防重复结算/重复跳时。
// ⚠️ 未编译验证（本机无 UE 环境），数值均为骨架值待真机手玩调。
// ============================================================================
UCLASS(Blueprintable)
class LASTDAWN_API ALDBedroll : public AActor
{
	GENERATED_BODY()
public:
	ALDBedroll();
	virtual void BeginPlay() override;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Bedroll")
	USceneComponent* Root = nullptr;
	// 床垫（交互射线命中体）；网格为空时 BeginPlay 填占位盒
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Bedroll")
	UStaticMeshComponent* MattressMesh = nullptr;
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Bedroll")
	UStaticMeshComponent* PillowMesh = nullptr;
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Bedroll")
	UStaticMeshComponent* BlanketMesh = nullptr;

	// 交互半径（cm）：玩家在此内按交互才判定睡眠（与工作台同值）
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Bedroll",
		meta = (ClampMin = "0.0"))
	float InteractRange = 350.f;
	// 危险半径（cm）：此内有活感染者不能睡（默认 18m）
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Bedroll",
		meta = (ClampMin = "0.0"))
	float DangerRadius = 1800.f;

	// 睡眠恢复/代价（骨架值，见类注释）
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Bedroll|Sleep",
		meta = (ClampMin = "0.0", ClampMax = "1.0"))
	float HealFractionOfMax = 0.25f;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Bedroll|Sleep",
		meta = (ClampMin = "0.0"))
	float FoodCost = 12.f;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Bedroll|Sleep",
		meta = (ClampMin = "0.0"))
	float WaterCost = 15.f;

	UPROPERTY(BlueprintAssignable, Category = "Bedroll")
	FOnLDBedrollMessage OnSleepMessage;
	UPROPERTY(BlueprintAssignable, Category = "Bedroll")
	FOnLDBedrollSlept OnSlept;
	// 黑屏演出请求（单播，BindDynamic 绑定；见委托注释。
	// 单播动态委托不能用 BlueprintAssignable，UHT 只许 multicast）
	UPROPERTY(Category = "Bedroll")
	FOnLDBedrollSleepFadeRequested OnSleepFadeRequested;

	// 交互入口（玩家 Interact 射线分支转发）：距离/存活/昼夜/
	// 每夜一次/夜袭/附近感染者逐项判定，拒绝原因经 OnSleepMessage
	// Toast 说明；判定通过后先请求黑屏演出（起播成功挂起结算
	// 等全黑回调、无监听/起播失败直接结算兜底），判定通过
	// 返回 true（演出路径结算在全黑时完成），其余返回 false。
	// 演出进行中再 Interact 直接拒绝（防重复结算）。
	UFUNCTION(BlueprintCallable, Category = "Bedroll")
	bool Interact(AActor* Interactor);
	// 全黑回调（TouchHUD 在 ULDSleepFadeWidget
	// OnFadeBlackReached 时调用）：执行挂起的睡眠结算
	// （SkipToDawn+恢复+成就+MarkDirty+OnSlept+消息）。无挂起
	// 结算时忽略，防重复回调重复结算。
	UFUNCTION(BlueprintCallable, Category = "Bedroll")
	void OnSleepFadeBlackReached();
	// 黑屏演出是否进行中（判定通过已起播、全黑结算未到）
	UFUNCTION(BlueprintPure, Category = "Bedroll")
	bool IsSleepFadeInProgress() const { return bSleepFadePending; }
	// 交互提示文案（HUD 准星提示/蓝图用）：按当前昼夜与今晚
	// 是否已睡给出中文短句，不做危险扫描（提示刷新可能高频，
	// 全图扫描只在 Interact 那一刻做）。
	UFUNCTION(BlueprintPure, Category = "Bedroll")
	FText GetInteractPrompt() const;

	// ---- 全图共享睡眠记录（多床共用，存档 v19 SleepData）----
	UFUNCTION(BlueprintPure, Category = "Bedroll")
	static int32 GetLastSleptDay();
	static FLDSleepSaveData ExportSharedState();
	// 读档恢复（仅 LoadedSaveVersion >= 19 时由存档子系统调用；
	// 负值钳 0，不广播、不标脏）。
	static void ImportSharedState(const FLDSleepSaveData& Data);

private:
	// 执行睡眠结算（原 Interact 后半段）：全黑回调或无演出兜底
	// 共用；结算前复查存活（演出期间死亡则放弃结算、不跳时
	// 不恢复，死亡流程接管）。NightKey 为判定时的醒来日键。
	bool CompleteSleepSettlement(AActor* Interactor, int32 NightKey);
	// 挂起的演出结算状态（起播成功时置、全黑结算时清）
	bool bSleepFadePending = false;
	TWeakObjectPtr<AActor> PendingInteractor;
	int32 PendingNightKey = 0;
	// 当前夜晚的「醒来日」键：傍晚（>=DuskHour）入睡醒来是
	// DayCount+1，午夜后（<DawnHour）入睡醒来是 DayCount 本身。
	// 每夜一次判定与 LastSleptDay 落盘共用此口径。
	static int32 NightKeyFor(float TimeOfDay, int32 DayCount);
	// DangerRadius 内是否有活感染者（只在 Interact 时调用一次）
	bool HasLivingInfectedNearby() const;
	// 占位外观：网格为空的部件填引擎 Cube + 灰黄染色
	void ResolvePlaceholderVisuals();
	void NotifyMessage(const FString& Text);
};

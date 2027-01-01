#pragma once
#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "LDFastTravelSign.generated.h"

class USceneComponent;
class UStaticMeshComponent;
class UBoxComponent;
class USphereComponent;
class UMaterialInstanceDynamic;
class ALDFastTravelSign;

// 快速旅行存档数据（已解锁路牌列表）：本类只提供 Export/Import，
// 落盘由存档集成层把本结构体挂进 ULDSaveGameEx 的新字段（须升
// 存档版本、旧档整段跳过恢复，口径同 FLDSleepSaveData v19），
// 本批不改 LDSaveGame/LDSaveGameEx。
USTRUCT(BlueprintType)
struct LASTDAWN_API FLDFastTravelSaveData
{
	GENERATED_BODY()
	// 已解锁 SignId 列表（Export 时按字符串排序，落盘内容稳定）
	UPROPERTY(EditAnywhere, BlueprintReadWrite) TArray<FName> UnlockedSignIds;
	// 结构版本，预留字段演进（当前恒 1）。
	UPROPERTY(EditAnywhere, BlueprintReadWrite) int32 SaveVersion = 1;
};

// 旅行目的地一行（面板列表数据源，GetTravelDestinations 填充）：
// 未解锁行也返回（bUnlocked=false），面板应把 DisplayName 遮成
// 「？？？」不剧透区名，只显已解锁目的地名与费用。
USTRUCT(BlueprintType)
struct LASTDAWN_API FLDFastTravelDestination
{
	GENERATED_BODY()
	UPROPERTY(BlueprintReadOnly) FName SignId = NAME_None;
	UPROPERTY(BlueprintReadOnly) FText DisplayName;
	UPROPERTY(BlueprintReadOnly) FName ZoneId = NAME_None;
	UPROPERTY(BlueprintReadOnly) bool bUnlocked = false;
	// 是否就是出发路牌本身（面板灰显/不可选）
	UPROPERTY(BlueprintReadOnly) bool bIsCurrent = false;
	// 旧世币费用（按两牌直线距离计，见 GetTravelCostTo）
	UPROPERTY(BlueprintReadOnly) int32 TravelCost = 0;
	// 两牌直线距离（米，面板显示用；未解锁行同样给出，面板可遮）
	UPROPERTY(BlueprintReadOnly) float DistanceMeters = 0.f;
};

// 不能旅行的原因（CanTravel 输出，面板按此灰显/提示；中文短句
// 同时经 OutReason 给出，Toast 直接用短句即可）。
UENUM(BlueprintType)
enum class ELDFastTravelBlockReason : uint8
{
	None,           // 可以旅行
	Invalid,        // 参数无效（无旅行者/出发牌不在册/目标牌未加载）
	Dead,           // 旅行者已死亡
	NotAtSign,      // 不在出发路牌旁（面板开着时走远了等）
	TargetLocked,   // 目标路牌未解锁（没亲自走到过）
	SameSign,       // 目标就是出发路牌
	Night,          // 夜里不赶路
	NightRaid,      // 夜袭进行中
	InCombat,       // 附近有活感染者（战斗代理判定，见类注释）
	GuardBlocked,   // 注入守卫委托拒绝（集成层自定义规则）
	NotEnoughCoins, // 旧世币不够
};

// 路牌解锁广播（参数为路牌自身；HUD 绑此弹 Toast/刷新大地图标记，
// 蓝图接音效演出）。只在首次解锁时广播，读档 Import 不广播。
DECLARE_DYNAMIC_MULTICAST_DELEGATE_OneParam(FOnLDFastTravelSignUnlocked, ALDFastTravelSign*, Sign);
// 交互请求打开旅行选择（参数为出发路牌）：面板集成层监听本委托
// 打开列表（数据走 Sign->GetTravelDestinations(玩家)，点选后调
// ALDFastTravelSign::TravelTo(玩家, Sign->SignId, 目标SignId, OutReason)）。
// 本类不自带 Widget：面板须与背包/地图等既有面板互斥、懒创建归
// TouchHUD 所有（同储物箱/游商开面板口径），自带控件会绕开互斥。
DECLARE_DYNAMIC_MULTICAST_DELEGATE_OneParam(FOnLDFastTravelMenuRequested, ALDFastTravelSign*, Sign);
// 中文短句消息（解锁/旅行成功/拒绝原因，转 HUD 既有单槽 Toast，
// 与床铺 OnSleepMessage 同通道；本类不直接依赖 UI 类）。
DECLARE_DYNAMIC_MULTICAST_DELEGATE_OneParam(FOnLDFastTravelMessage, FText, Message);
// 旅行成功广播（挂在出发路牌上广播；HUD/蓝图接黑屏淡入淡出、
// 音效、大地图刷新等演出，传送本身已在广播前完成）。
DECLARE_DYNAMIC_MULTICAST_DELEGATE_FourParams(FOnLDFastTravelCompleted,
	ALDFastTravelSign*, FromSign, ALDFastTravelSign*, ToSign, AActor*, Traveler, int32, CostPaid);
// 可注入守卫委托（挂在出发路牌上，TravelGuard 属性）：内置判定
// （夜间/夜袭/附近感染者等）全过后调用，返回 true 放行、false
// 拒绝（拒绝短句用 GuardBlockMessage）。集成层用它接本类查不到
// 的状态：真·战斗状态已由 HUD 注入本委托（锁定追击/最近受击
// /出手窗口，见类注释）；骑乘中、剧情锁定、终局防守战等若要
// 再加规则，须与 HUD 守卫合并判定（单播委托只能绑一个，蓝图
// 子类 Class Defaults 预绑会让 HUD 跳过注入、真战斗守卫失效）。
// 未绑定 = 放行（只走内置判定）。
DECLARE_DYNAMIC_DELEGATE_RetVal_TwoParams(bool, FLDFastTravelGuard,
	AActor*, Traveler, ALDFastTravelSign*, TargetSign);

// ============================================================================
// 快速旅行路牌（营地一牌 + 七区区口各一，走到解锁、付旧世币互传，
// 可从任意已解锁区牌直传回营）
// - 身份：SignId 全图唯一（存档对号，如 FT_RUIN，营地牌 FT_CAMP）；
//   ZoneId 填所属区域（ZONE_CAMP/RUIN/FOREST/RIVER/FACTORY/
//   HOSPITAL/STATION/CORE，口径同 LDZoneStronghold/
//   LDWorldMapWidget 八区名单）；DisplayName 面板/提示显示名。
// - 解锁：玩家走进 UnlockRadius 重叠球自动解锁（overlap 事件驱动，
//   口径同 LDReachTrigger；BeginPlay 补查已在球内、Interact 兜底），
//   广播 OnSignUnlocked 并标脏存档。已解锁集合全图共享静态量
//   （口径同 ALDBedroll 共享睡眠记录），Export/Import 进存档。
// - 注册表：静态 TMap<SignId, 弱指针>，BeginPlay 注册、EndPlay
//   注销，查询时顺手清失效项，防流式子关卡卸载后悬空。SignId
//   重复时先到者占册、后到者打警告不覆盖（关卡摆放须保证唯一，
//   Tools/Level/place_fast_travel_signs.py 按表保证）。
// - 旅行规则（TravelTo/CanTravel 同一套判定）：只能去已解锁路牌；
//   夜里（ALDDayNightCycle::IsNight，与床铺同口径，昼夜系统缺失
//   时保守拒绝）、夜袭进行中（ALDNightRaidManager::bRaidActive）、
//   战斗中禁止。战斗判定两层：本类用 CombatCheckRadius 内有活
//   感染者作近敌代理（同床铺危险半径做法，只在点选那一刻全图
//   扫一次）；真·战斗状态（35m 内有感染者 Chase/Attack 锁定
//   玩家、最近 5 秒受击/出手）由 HUD 经 TravelGuard 注入补齐
//   （ULDTouchHUDWidget::HandleFastTravelGuard，事件记时+判定
//   那一刻扫描，无常驻 Tick）。
// - 费用：旧世币 LDItems::OldCoinItemId()（唯一口径，不散写字面
//   量），背包 ULDInventoryComponent::RemoveItem 原子扣除（不足
//   不扣、与篝火添柴同口径）；费用 = BaseTravelCost + 按距离
//   每 50m 加 TravelCostPer50m（骨架值待真机手玩调）。
// - 落点：目标牌前方 LandingForwardOffset 处、抬高
//   LandingHeightOffset（胶囊半高 96 之上防埋地）、面朝目标牌/
//   区内方向；SetActorLocation(TeleportPhysics) + 清移动速度
//   （口径同 LDGameMode 重生传送）。传送失败退回旧世币不吞钱。
//   伙伴犬随传：已收服+跟随态的犬传送成功后落到玩家落点旁
//   安全候选位（ALDCompanionDog::TeleportForFastTravel）；待命
//   守营地不传、倒地走不了赶路不传（成功短句明说）。摩托车
//   不随传，留在原地符合常理。
// - 外观：程序化低模三件（木杆+横板+小指示牌，引擎 Cube 拉伸 +
//   灰黄低饱和染色，非白膜，与 LDBedroll 占位同口径）；未解锁
//   横板灰褐、已解锁转暖赭黄（远看能分）；蓝图子类/关卡实例
//   指定正式网格后以其为准（BeginPlay 只填空网格部件），此时
//   染色不生效，解锁表现改绑 OnSignUnlocked 在蓝图里做。
// - 手机架构：不开 Tick、无定时器。解锁靠重叠事件；判定/费用/
//   目的地列表只在交互与点选那一刻算；默认均衡档打开就能用。
// - 交互入口待集成：ALDPlayerCharacter::Interact 射线分支尚未加
//   路牌分支（本批不改已有文件），集成方法见 Docs/FastTravel.md
//   §集成清单（照床铺/储物箱分支写法：先绑委托再调 Interact，
//   另加近距兜底候选）。在集成前路牌靠重叠解锁、靠蓝图/面板调
//   TravelTo，规则本体完整可用。
// ⚠️ 未编译验证（本机无 UE 环境），数值均为骨架值待真机手玩调。
// ============================================================================
UCLASS(Blueprintable)
class LASTDAWN_API ALDFastTravelSign : public AActor
{
	GENERATED_BODY()
public:
	ALDFastTravelSign();
	virtual void BeginPlay() override;
	virtual void EndPlay(const EEndPlayReason::Type EndPlayReason) override;
	virtual void OnConstruction(const FTransform& Transform) override;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "FastTravel")
	USceneComponent* Root = nullptr;
	// 木杆/横板/指示牌（占位外观；横板开 QueryOnly 碰撞供交互
	// 射线命中，口径同床垫）
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "FastTravel")
	UStaticMeshComponent* PostMesh = nullptr;
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "FastTravel")
	UStaticMeshComponent* BoardMesh = nullptr;
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "FastTravel")
	UStaticMeshComponent* PointerMesh = nullptr;
	// 交互命中盒（QueryOnly，Visibility/Pawn Block，同篝火口径）：
	// 横板太薄射线易漏，命中盒罩住整牌保交互可选、近距兜底可扫
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "FastTravel")
	UBoxComponent* HitBox = nullptr;
	// 解锁重叠球（Trigger 口径，只认主角，见 HandleUnlockBeginOverlap）
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "FastTravel")
	USphereComponent* UnlockSphere = nullptr;

	// 全图唯一 Id（存档对号，如 FT_RUIN；空 = 不注册不解锁并警告）
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "FastTravel")
	FName SignId = NAME_None;
	// 显示名（如「沉陷街区路牌」；面板/提示/Toast 用）
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "FastTravel")
	FText DisplayName;
	// 所属区域（ZONE_RUIN 等八区口径；仅作分类/大地图标记对齐，
	// 不参与旅行判定，填错不影响互传但面板分组会错）
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "FastTravel")
	FName ZoneId = NAME_None;

	// 解锁半径（cm）：玩家走进此范围自动解锁
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "FastTravel",
		meta = (ClampMin = "0.0"))
	float UnlockRadius = 600.f;
	// 交互半径（cm）：玩家在此内按交互打开旅行选择（与床铺同值）
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "FastTravel",
		meta = (ClampMin = "0.0"))
	float InteractRange = 350.f;
	// 战斗代理半径（cm）：出发时此内有活感染者视为战斗中禁传
	// （与床铺 DangerRadius 同值；真·战斗状态经 TravelGuard 注入）
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "FastTravel",
		meta = (ClampMin = "0.0"))
	float CombatCheckRadius = 2000.f;

	// 旅行费用（旧世币，骨架值）：基础价 + 每 50m 加价（向上取整）
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "FastTravel|Cost",
		meta = (ClampMin = "0"))
	int32 BaseTravelCost = 5;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "FastTravel|Cost",
		meta = (ClampMin = "0"))
	int32 TravelCostPer50m = 1;

	// 传送落点：目标牌前方偏移（cm，防与牌体/命中盒重叠卡住）
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "FastTravel|Landing",
		meta = (ClampMin = "0.0"))
	float LandingForwardOffset = 220.f;
	// 落点抬高（cm）：胶囊半高 96 之上留余量，落地由重力贴地
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "FastTravel|Landing",
		meta = (ClampMin = "0.0"))
	float LandingHeightOffset = 120.f;

	// 可注入守卫（见 FLDFastTravelGuard 注释；BindDynamic 绑定，
	// 蓝图子类可在 Class Defaults 里接事件图）
	UPROPERTY(BlueprintAssignable, Category = "FastTravel")
	FLDFastTravelGuard TravelGuard;
	// 守卫拒绝时的 Toast 短句（集成层绑守卫时可改成贴合原因的文案）
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "FastTravel")
	FText GuardBlockMessage;

	UPROPERTY(BlueprintAssignable, Category = "FastTravel")
	FOnLDFastTravelSignUnlocked OnSignUnlocked;
	UPROPERTY(BlueprintAssignable, Category = "FastTravel")
	FOnLDFastTravelMenuRequested OnTravelMenuRequested;
	UPROPERTY(BlueprintAssignable, Category = "FastTravel")
	FOnLDFastTravelMessage OnTravelMessage;
	UPROPERTY(BlueprintAssignable, Category = "FastTravel")
	FOnLDFastTravelCompleted OnTravelCompleted;

	// 交互入口（玩家 Interact 射线/近距兜底分支转发，待集成）：
	// 距离/存活校验后先解锁本牌（兜底重叠漏检），再广播
	// OnTravelMenuRequested 给面板集成层。判定通过返回 true；
	// 距离外/已死亡静默返回 false（口径同床铺）。
	UFUNCTION(BlueprintCallable, Category = "FastTravel")
	bool Interact(AActor* Interactor);
	// 交互提示文案（HUD 准星提示/蓝图用）：只读本牌状态与已解锁
	// 计数，不做全图扫描（提示刷新可能高频）。
	UFUNCTION(BlueprintPure, Category = "FastTravel")
	FText GetInteractPrompt() const;

	// 本牌是否已解锁（读全图共享已解锁集合）
	UFUNCTION(BlueprintPure, Category = "FastTravel")
	bool IsUnlocked() const;
	// 解锁本牌（首次解锁广播 OnSignUnlocked + 消息 + 标脏存档；
	// 已解锁/ SignId 为空返回 false 幂等）。重叠/交互自动调，
	// 蓝图剧情也可手动调（如 NPC 指路直接解锁某牌）。
	UFUNCTION(BlueprintCallable, Category = "FastTravel")
	bool Unlock();

	// 到目标牌的旧世币费用（只算距离，不查解锁/余额）
	UFUNCTION(BlueprintPure, Category = "FastTravel")
	int32 GetTravelCostTo(const ALDFastTravelSign* TargetSign) const;
	// 目的地列表（面板数据源）：在册全部路牌按距离升序，
	// 含本牌（bIsCurrent）与未解锁行（面板遮名，见结构体注释）。
	// Traveler 目前只作预留（将来按人过滤），可传空。
	UFUNCTION(BlueprintCallable, Category = "FastTravel")
	TArray<FLDFastTravelDestination> GetTravelDestinations(AActor* Traveler) const;
	// 能否从本牌传到目标牌（全套判定，不扣钱不传送；面板点选前
	// 灰显/预检用）。OutReason 中文短句可直接 Toast。
	UFUNCTION(BlueprintCallable, Category = "FastTravel")
	bool CanTravelTo(AActor* Traveler, FName TargetSignId,
		ELDFastTravelBlockReason& OutBlockReason, FText& OutReason) const;
	// 从本牌旅行到目标牌（判定+扣旧世币+传送+广播，见类注释）；
	// 失败不扣钱，OutReason 说明原因。面板点选调这里或静态版。
	UFUNCTION(BlueprintCallable, Category = "FastTravel")
	bool TravelToSign(AActor* Traveler, FName TargetSignId, FText& OutReason);

	// ---- 全局注册表 / 已解锁集合（静态，面板与集成层入口）----
	// 按 SignId 查在册路牌（未摆放/子关卡未加载/已卸载返回空）
	UFUNCTION(BlueprintPure, Category = "FastTravel")
	static ALDFastTravelSign* FindSign(FName InSignId);
	// 在册全部路牌（顺手清失效项；顺序不定，面板用
	// GetTravelDestinations 的距离序，不要依赖本序）
	UFUNCTION(BlueprintCallable, Category = "FastTravel")
	static TArray<ALDFastTravelSign*> GetAllSigns();
	UFUNCTION(BlueprintPure, Category = "FastTravel")
	static bool IsSignUnlocked(FName InSignId);
	UFUNCTION(BlueprintPure, Category = "FastTravel")
	static int32 GetUnlockedCount();
	// 静态旅行入口（面板只存 SignId 时用）：FromSignId 须在册且
	// 旅行者在出发牌旁，其余规则同 TravelToSign。
	UFUNCTION(BlueprintCallable, Category = "FastTravel")
	static bool TravelTo(AActor* Traveler, FName FromSignId, FName TargetSignId,
		FText& OutReason);
	// 静态判定入口（同 TravelTo 的判定部分，不扣钱不传送）
	UFUNCTION(BlueprintCallable, Category = "FastTravel")
	static bool CanTravel(AActor* Traveler, FName FromSignId, FName TargetSignId,
		ELDFastTravelBlockReason& OutBlockReason, FText& OutReason);

	// ---- 存档 Export/Import（不改 LDSaveGame，集成见文件头）----
	static FLDFastTravelSaveData ExportUnlockedState();
	// 读档恢复：整体替换已解锁集合并刷新在册路牌染色；不广播、
	// 不标脏（口径同 ALDBedroll::ImportSharedState）。新游戏开局
	// 集成层须 Import 空数据或调 ResetUnlockedState 清上一局残留
	// （静态集合跨 PIE/关卡常驻，不清会串档）。
	static void ImportUnlockedState(const FLDFastTravelSaveData& Data);
	UFUNCTION(BlueprintCallable, Category = "FastTravel")
	static void ResetUnlockedState();

protected:
	// 解锁重叠回调（UFUNCTION 供动态委托绑定；只认主角）
	UFUNCTION() void HandleUnlockBeginOverlap(UPrimitiveComponent* OverlappedComponent,
		AActor* OtherActor, UPrimitiveComponent* OtherComp, int32 OtherBodyIndex,
		bool bFromSweep, const FHitResult& SweepResult);

private:
	// 占位外观：网格为空的部件填引擎 Cube + 末世染色（同床铺口径）
	void ResolvePlaceholderVisuals();
	// 按解锁状态刷新横板/指示牌染色（占位材质存在时才生效）
	void RefreshVisualState();
	void NotifyMessage(const FString& Text);
	// 战斗代理判定：Radius 内是否有活感染者（只在判定那一刻扫）
	bool HasLivingInfectedNear(const FVector& Origin, float Radius) const;
	// 判定本体（CanTravelTo/TravelToSign 共用；TargetSignOut 回填
	// 目标牌指针供传送用，判定失败时可能为空）
	bool CheckTravel(AActor* Traveler, FName TargetSignId,
		ELDFastTravelBlockReason& OutBlockReason, FText& OutReason,
		ALDFastTravelSign*& TargetSignOut) const;

	// 占位动态材质（染色刷新用；正式网格部件无此材质、刷新跳过）
	UPROPERTY() TObjectPtr<UMaterialInstanceDynamic> BoardMaterial;
	UPROPERTY() TObjectPtr<UMaterialInstanceDynamic> PointerMaterial;
	// 本牌是否成功占册（重复 SignId 的后到者为 false，EndPlay
	// 不误删先到者的注册项）
	bool bRegistered = false;
};

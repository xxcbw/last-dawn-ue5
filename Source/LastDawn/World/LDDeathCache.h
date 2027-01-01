#pragma once
#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "Systems/LDItemTypes.h"
#include "TimerManager.h"
#include "LDDeathCache.generated.h"

class UBoxComponent;
class UStaticMeshComponent;
class UMaterialInstanceDynamic;
class ULDInventoryComponent;
class ALDObjectPool;
class ALDDeathCache;

// 遗物包存档（纯数据，无 UObject 引用，与 LDStorageChest 的
// FLDStorageChestSaveData 同口径）。【已集成：存档 v26 WorldData.DeathCache】
// 建议集成方在 FLDWorldSaveData 加单个 FLDDeathCacheSaveData
// DeathCache 字段（同时只保留最新 1 个，不需要数组），
// CurrentSaveVersion 升一版并写迁移注释：旧档无此字段反序列化
// 为默认值（bHasCache=false），读档不生成遗物包、行为与现在
// 完全一致。StructVersion 是本结构自身的版本，与全局存档版本
// 分开：将来本结构加字段时只升它，ImportState 按它做兼容
// （见 ImportState 注释）。
// RemainingSeconds 存「导出当刻还剩多少秒」而非绝对时刻：读档
// 后从剩余时长继续倒数，离线/切后台时间不扣遗物包寿命
// （手机切后台被杀是常态，扣离线时长等于惩罚玩家，口径定死）。
USTRUCT(BlueprintType)
struct LASTDAWN_API FLDDeathCacheSaveData
{
	GENERATED_BODY()
	// 本结构版本（当前 1）。0/负数视为早期草稿按 v1 字段读；
	// 大于当前版本仍读已知字段并打 Warning（向前兼容降级读）。
	UPROPERTY() int32 StructVersion = 1;
	// 是否存在遗物包（false = 无包，读档不生成；旧档默认 false）
	UPROPERTY() bool bHasCache = false;
	UPROPERTY() FVector Location = FVector::ZeroVector;
	UPROPERTY() float YawDegrees = 0.f;
	// 包内物品：直接复用 FLDItemStack（ItemId + Count + 单件
	// Durability，带耐久护甲回收不重置，格子语义与背包一致）
	UPROPERTY() TArray<FLDItemStack> Items;
	// 导出当刻剩余存在时长（秒）；<=0 视为已过期，读档不生成
	UPROPERTY() float RemainingSeconds = 0.f;
};

// 指南针/小地图标记查询结果（GetMarkerInfo 输出，纯数据拷贝，
// UI 节流刷新时取一次即可，不持有 Actor 引用防悬空）。
USTRUCT(BlueprintType)
struct LASTDAWN_API FLDDeathCacheMarker
{
	GENERATED_BODY()
	UPROPERTY(BlueprintReadOnly) bool bValid = false;
	UPROPERTY(BlueprintReadOnly) FVector Location = FVector::ZeroVector;
	// 与查询点（玩家位置）的直线距离（cm）；UI 显示米时 /100
	UPROPERTY(BlueprintReadOnly) float DistanceCm = 0.f;
	UPROPERTY(BlueprintReadOnly) float RemainingSeconds = 0.f;
	// 包内物品种类数 / 总件数（标记旁显示「遗物包 · 12 件」用）
	UPROPERTY(BlueprintReadOnly) int32 ItemKindCount = 0;
	UPROPERTY(BlueprintReadOnly) int32 TotalItemCount = 0;
	// 标记文案（中文直写，未接本地化表，与储物箱提示同口径）
	UPROPERTY(BlueprintReadOnly) FText Label;
};

// 一键回收结果（RecoverAll 返回值，HUD 据此出 Toast）。
USTRUCT(BlueprintType)
struct LASTDAWN_API FLDDeathCacheRecoverResult
{
	GENERATED_BODY()
	// 本次真正进背包的件数（带耐久单件按 1 件计）
	UPROPERTY(BlueprintReadOnly) int32 RecoveredPieces = 0;
	// 回收后仍留在包内的种类数（满包/超重装不下的部分）
	UPROPERTY(BlueprintReadOnly) int32 RemainingKinds = 0;
	UPROPERTY(BlueprintReadOnly) bool bFullyRecovered = false;
};

// 实例事件：回收（部分/全部都广播，参数为本次结果拆分）。
// 全部回收后本 Actor 随即回池/销毁，监听方不要缓存指针。
DECLARE_DYNAMIC_MULTICAST_DELEGATE_ThreeParams(FOnLDDeathCacheRecovered,
	ALDDeathCache*, Cache, int32, RecoveredPieces, int32, RemainingKinds);
// 实例事件：超时过期消失，带消失内容快照（HUD 出「遗物包已
// 消失」Toast / 日志用；内容已真正丢失，不可返还防复制）。
DECLARE_DYNAMIC_MULTICAST_DELEGATE_TwoParams(FOnLDDeathCacheExpired,
	ALDDeathCache*, Cache, TArray<FLDItemStack>, LostContents);

// 全局静态事件（C++ 原生多播）：生成发生在死亡结算同步期间、
// 实例委托来不及绑，故生成/过期/合并另走静态口，HUD/指南针在
// 初始化时绑一次即可，不必每次死亡重新绑新 Actor。
DECLARE_MULTICAST_DELEGATE_OneParam(FOnLDDeathCacheSpawnedNative, ALDDeathCache*);
DECLARE_MULTICAST_DELEGATE_TwoParams(FOnLDDeathCacheExpiredNative,
	ALDDeathCache*, const TArray<FLDItemStack>&);
DECLARE_MULTICAST_DELEGATE_TwoParams(FOnLDDeathCacheMergedNative,
	ALDDeathCache*, int32);

// ============================================================================
// 玩家死亡遗物包（末世生存对标《明日之后》死亡掉落找回，只借
// 玩法不抄素材）：玩家死亡时背包物品掉在死亡点成一个遗物包，
// 重生后跑回去一键回收；超时未回收消失。同时只保留最新 1 个。
// - 内容口径：TArray<FLDItemStack> 清单（ItemId+数量+单件耐久，
//   复用背包格子结构）。普通堆叠回收走背包 AddItem（先填已有
//   堆叠再开新格），带耐久单件走 AddItemWithDurability 独占一
//   格且耐久原样保留。满包/超重装不下的剩余留在包内不吞物
//   （与地面掉落物/储物箱同硬口径），腾出负重再来回收即可。
// - 只保留最新 1 个（静态登记口 GetActiveCache）：新包生成时若
//   已有旧包，旧包内容【合并进新包】（普通堆叠按 MaxStack 压
//   缩、带耐久件逐件保留），旧包 Actor 移除并广播合并事件——
//   不直接销毁旧包内容防「连死两次东西全没」的吞物感；代价是
//   合并后整包按新包寿命重新计时（单机生存向宽容，写死口径，
//   见 Docs/DeathCache.md）。登记口是静态弱引用，旧包被外部
//   Destroy/GC 后自动失效，不发悬空指针。
// - 存在时限：默认 2400 秒 = 2 个游戏日（LDGameMode/
//   LDDayNightCycle DayLengthSeconds 默认 1200 秒/日）；
//   LifetimeSeconds 可配（想要更紧可填 1800）。单发定时器到点
//   过期：广播 OnExpired（实例+静态，带内容快照）后回池/销毁。
//   倒数只在游戏运行时走（定时器随暂停停、存档存剩余秒数），
//   离线不扣寿命（见存档结构注释）。
// - 手机架构：不开常驻 Tick（PrimaryActorTick.bCanEverTick=
//   false），全程只有 1 个过期单发定时器；标记查询是纯读函数
//   供指南针/小地图节流调用（GetMarkerInfo / 静态
//   GetActiveMarkerInfo），本类不轮询玩家位置。对象池友好：
//   InitializeCache 可复用同一 Actor 重新装包，回收完/过期后
//   有池回池、无池 Destroy（同 ALDLootDrop 口径）；同时最多
//   1 个在场，默认均衡档负载 = 5 个基础形件 + 1 个定时器。
// - 占位视觉基础形拼装染末世色（非白膜）：压扁球体旧帆布包体
//   （灰黄）+ 深色翻盖 + 锈铁绑带 + 竖杆小旗（暗橙，远处认
//   标记；篝火暖光对冷灰外界的暖色锚点，不做鲜艳网游色）。
//   全部无碰撞不挡路（HitBox 只挡 Visibility 供 Interact 射线
//   命中、不挡 Pawn，玩家可穿过包体）、无阴影、距离裁剪
//   CullDistanceCm 外不绘制。正式网格批次可换软引用网格，
//   本批不假填不存在的资产路径。
// - 交互命名与主角对齐：Interact(AActor*) 同储物箱/菜园签名，
//   距离内一键回收进交互者背包；战斗按钮常驻、物品栏屏幕中
//   间正下方布局不受影响（本类不碰 HUD，提示文案走
//   GetInteractPrompt / 静态事件，Toast 归集成方）。
// 【集成接线（已接通，详见 Docs/DeathCache.md）】
// 1. 死亡时生成：主角/GameMode 死亡结算处收集背包格子 ->
//    ALDDeathCache::SpawnDeathCache(...) 放在死亡点，并清空
//    背包（掉什么/留什么的规则归集成方，本类只管装包）。
// 2. 回收：主角 Interact 射线分支加 Cast<ALDDeathCache> ->
//    Interact(this)；或走距离判定直接调 RecoverAll。
// 3. 标记：指南针/小地图节流刷新时调 GetActiveMarkerInfo。
// 4. 存档升版：FLDWorldSaveData 加 DeathCache 字段 + 收集/
//    恢复 + 版本号迁移（字段建议见存档结构注释）。
// ⚠️ 未编译验证（本机无 UE 环境），数值均为骨架值待真机手玩调。
// ============================================================================
UCLASS(Blueprintable)
class LASTDAWN_API ALDDeathCache : public AActor
{
	GENERATED_BODY()
public:
	ALDDeathCache();
	virtual void BeginPlay() override;
	virtual void EndPlay(const EEndPlayReason::Type EndPlayReason) override;

	// 占位拼装件（构造期定形，BeginPlay 上基础形+染色）
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "DeathCache")
	UStaticMeshComponent* BagMesh = nullptr;   // 包体（压扁球，旧帆布灰黄）
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "DeathCache")
	UStaticMeshComponent* FlapMesh = nullptr;  // 翻盖（深一号帆布，斜搭）
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "DeathCache")
	UStaticMeshComponent* StrapMesh = nullptr; // 绑带（锈铁色横箍）
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "DeathCache")
	UStaticMeshComponent* PoleMesh = nullptr;  // 标记竖杆（细圆柱）
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "DeathCache")
	UStaticMeshComponent* FlagMesh = nullptr;  // 标记小旗（暗橙，远处认点）
	// 交互盒：只挡 Visibility 供 Interact 射线命中，不挡 Pawn
	// 不挡路（遗物包不是掩体，玩家可直接穿过站到包上回收）
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "DeathCache")
	UBoxComponent* HitBox = nullptr;

	// 存在时限（秒）：默认 2400 = 2 个游戏日（1200 秒/日）；
	// 想要更紧的尸体跑压力可配 1800。InitializeCache 传
	// InLifetimeSeconds>0 时以传入值为准（读档恢复剩余时长）。
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "DeathCache",
		meta = (ClampMin = "1.0"))
	float LifetimeSeconds = 2400.f;
	// 交互距离（cm，与主角 InteractRange 350、储物箱对齐）
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "DeathCache",
		meta = (ClampMin = "0.0"))
	float InteractRange = 350.f;
	// 占位视觉距离裁剪（cm）：超出不绘制，标记靠指南针/
	// 小地图不靠远景模型；60m 外包体本就看不清，省移动端批次
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "DeathCache|Visual",
		meta = (ClampMin = "0.0"))
	float CullDistanceCm = 6000.f;

	UPROPERTY(BlueprintAssignable, Category = "DeathCache")
	FOnLDDeathCacheRecovered OnDeathCacheRecovered;
	UPROPERTY(BlueprintAssignable, Category = "DeathCache")
	FOnLDDeathCacheExpired OnDeathCacheExpired;

	// ---- 生成/装包 ----
	// 死亡点生成遗物包的推荐入口（集成方死亡结算调用）：在
	// Location 生成（或从池取）并装包登记为唯一遗物包，旧包
	// 内容合并进来（见类注释）。Items 规整后为空（死亡时背包
	// 本就空）返回 nullptr 不生成空包。WorldContext 传主角/
	// GameMode 均可。生成成功广播静态 OnCacheSpawned。
	static ALDDeathCache* SpawnDeathCache(UObject* WorldContext,
		const FVector& Location, const TArray<FLDItemStack>& Items,
		ALDObjectPool* InPool = nullptr);
	// 装包（池复用/手工 Spawn 后调用）：规整清单（去空格、带
	// 耐久件 Count 钳 1 且多出件数转普通堆叠、已损坏耐久 0 件
	// 丢弃并打日志、普通堆叠按 MaxStack 压缩），登记为唯一
	// 遗物包（合并旧包），启动过期定时器，标脏合并自动存。
	// InLifetimeSeconds>0 用它计时（读档恢复），否则用
	// LifetimeSeconds。规整后为空返回 false 且不登记不计时
	// （调用方据此销毁/回池本 Actor）。重复调用 = 整包重置。
	UFUNCTION(BlueprintCallable, Category = "DeathCache")
	bool InitializeCache(const TArray<FLDItemStack>& InItems,
		ALDObjectPool* InPool = nullptr, float InLifetimeSeconds = -1.f);

	// ---- 唯一遗物包静态登记口 ----
	// 当前唯一遗物包（无包/已回收/已过期返回 nullptr）
	static ALDDeathCache* GetActiveCache();
	// 读档/新游戏清理（集成批）：无条件移除当前会话遗物包
	//（不广播过期、不标脏），防读档恢复时旧包合并进读档包
	// 造成复制、或新游戏串上一局遗物。读 v26 档时先清后按
	// 存档恢复（存档无包则保持无包，与存档状态一致）；旧档
	// <v26 不调用（整段跳过、不重置活包）。
	static void ClearActiveCacheForLoadOrNewGame();
	UFUNCTION(BlueprintPure, Category = "DeathCache")
	static bool HasActiveCache() { return GetActiveCache() != nullptr; }
	UFUNCTION(BlueprintPure, Category = "DeathCache")
	bool IsActiveCache() const { return GetActiveCache() == this; }

	// ---- 静态事件（HUD Toast/指南针初始化绑一次）----
	static FOnLDDeathCacheSpawnedNative& OnCacheSpawned();
	static FOnLDDeathCacheExpiredNative& OnCacheExpired();
	static FOnLDDeathCacheMergedNative& OnCacheMergedIntoNew();

	// ---- 查询（纯读，UI/标记节流刷新用）----
	UFUNCTION(BlueprintPure, Category = "DeathCache")
	TArray<FLDItemStack> GetItems() const { return Items; }
	UFUNCTION(BlueprintPure, Category = "DeathCache")
	int32 GetItemKindCount() const { return Items.Num(); }
	UFUNCTION(BlueprintPure, Category = "DeathCache")
	int32 GetTotalItemCount() const;
	UFUNCTION(BlueprintPure, Category = "DeathCache")
	bool IsEmpty() const { return Items.IsEmpty(); }
	// 剩余存在时长（秒）：定时器在跑取其剩余，未计时（未装包/
	// 已结束）返回 0。存档导出与标记文案共用这一口径。
	UFUNCTION(BlueprintPure, Category = "DeathCache")
	float GetRemainingSeconds() const;
	// 标记信息（位置/距离/剩余时长/件数/文案）；本包已结束
	// （空包/已回收）时 bValid=false。
	UFUNCTION(BlueprintPure, Category = "DeathCache")
	FLDDeathCacheMarker GetMarkerInfo(const FVector& FromLocation) const;
	// 静态版：无遗物包返回 false 且 Out.bValid=false，指南针/
	// 小地图每拍节流调这一个即可，不必先查 GetActiveCache。
	static bool GetActiveMarkerInfo(const FVector& FromLocation,
		FLDDeathCacheMarker& OutMarker);

	// ---- 交互/回收 ----
	// HUD 交互提示文案（如「回收遗物包（12 件 · 还剩 38 分钟）」
	// 「遗物包已空」）；中文直写未接本地化表，同储物箱口径。
	UFUNCTION(BlueprintPure, Category = "DeathCache|Interact")
	FText GetInteractPrompt() const;
	// 统一交互入口（主角 Interact 射线命中本包时调用，与储物箱
	// 同签名）：距离内把包内物品一键回收进交互者背包（找其
	// ULDInventoryComponent），有任何一件进包返回 true；超距/
	// 无背包/满包一件都装不下返回 false 且包内不动（提示看
	// GetInteractPrompt）。Interactor 传空按玩家 Pawn 算。
	UFUNCTION(BlueprintCallable, Category = "DeathCache|Interact")
	bool Interact(AActor* Interactor);
	// 一键回收全部进指定背包：逐项入包，装不下的剩余留在包内
	// 不吞物（普通堆叠部分入包、带耐久件整件留包）。全部回收
	// 后广播并回池/销毁本 Actor（返回值拷贝安全，指针失效）；
	// 部分回收广播后包继续存在等腾负重。Inventory 为空返回
	// 全零结果且不动包内。
	UFUNCTION(BlueprintCallable, Category = "DeathCache|Interact")
	FLDDeathCacheRecoverResult RecoverAll(ULDInventoryComponent* Inventory);

	// ---- 存档（v26 已接，结构口径见 FLDDeathCacheSaveData）----
	// 导出当前包状态；空包/已结束导出 bHasCache=false。
	FLDDeathCacheSaveData ExportState() const;
	// 导入恢复：整包覆盖并按剩余时长续计时、登记为唯一遗物包
	// （已有其他遗物包时按合并口径处理，正常读档不应发生）。
	// bHasCache=false / 物品为空 / 剩余时长<=0 返回 false 不
	// 生成（调用方据此销毁本 Actor）。StructVersion 兼容：
	// <=0 按 v1 读；>1 读已知字段并 Warning。须在 Spawn 后调用
	// （位置/朝向由本函数按存档摆）。不标脏（读档不触发自动存，
	// 同储物箱 ImportState 口径）。
	bool ImportState(const FLDDeathCacheSaveData& Data,
		ALDObjectPool* InPool = nullptr);

	// 剩余时长中文文案（「还剩 38 分钟」「还剩 45 秒」「即将
	// 消失」），提示/标记/Toast 共用，集成方也可直接调。
	static FText FormatRemainingTime(float Seconds);

private:
	// 规整物品清单（去空/钳耐久件/丢损坏件/压缩普通堆叠），
	// InitializeCache 与合并旧包共用，保证口径只有一份。
	static TArray<FLDItemStack> SanitizeItems(const TArray<FLDItemStack>& InItems);
	// 登记为唯一遗物包：已有旧包（非自身）时把旧包内容合并进
	// 本包并移除旧包、广播合并事件；自身重复登记无副作用。
	void RegisterAsActiveCache();
	// 过期到点（定时器回调）：广播过期（带内容快照）后结束。
	UFUNCTION() void HandleExpired();
	// 结束本包：清定时器、注销登记、有池回池无池 Destroy。
	// bBroadcastExpired 时先广播过期事件（仅 HandleExpired 用）。
	void FinishCache(bool bBroadcastExpired);
	// 占位视觉落地（BeginPlay 一次：基础形+染色+裁剪距离）
	void EnsurePlaceholderVisuals();
	void ApplyPlaceholderTint(UMaterialInstanceDynamic*& Mid,
		UStaticMeshComponent* MeshComp, const FLinearColor& Color);

	TArray<FLDItemStack> Items;
	ALDObjectPool* ObjectPool = nullptr;
	FTimerHandle ExpiryTimer;
	bool bFinished = false;
	// 占位动态材质（每件一个，UPROPERTY 防 GC，同储物箱口径）
	UPROPERTY(Transient) UMaterialInstanceDynamic* BagTintMaterial = nullptr;
	UPROPERTY(Transient) UMaterialInstanceDynamic* FlapTintMaterial = nullptr;
	UPROPERTY(Transient) UMaterialInstanceDynamic* StrapTintMaterial = nullptr;
	UPROPERTY(Transient) UMaterialInstanceDynamic* PoleTintMaterial = nullptr;
	UPROPERTY(Transient) UMaterialInstanceDynamic* FlagTintMaterial = nullptr;
};

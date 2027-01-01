#pragma once
#include "CoreMinimal.h"
#include "LDBuildPiece.h" // FLDPreviewPartLayout（占位拼装/ghost 共用布局表）
#include "Systems/LDItemTypes.h" // FLDItemAmount（建造造价）
#include "TimerManager.h"
#include "LDClayPot.generated.h"

class UBoxComponent;
class UStaticMeshComponent;
class UMaterialInstanceDynamic;
class ALDClayPot;

// 陶罐容器当前用途（单容器三态互斥，见类注释）：由罐内状态
// 派生、不单独存储，防模式标记与内容物漂移。
UENUM(BlueprintType)
enum class ELDClayPotMode : uint8
{
	Empty  UMETA(DisplayName = "空罐"),
	Curing UMETA(DisplayName = "腌制中"),
	Ready  UMETA(DisplayName = "腌货待取"),
	Water  UMETA(DisplayName = "储水")
};

// 取腌货结果（纯数据）：实际取走的肉干/鱼干件数，满包时
// 集成方传容量 0、对应项为 0、剩余留罐不吞。
USTRUCT(BlueprintType)
struct LASTDAWN_API FLDClayPotTakeResult
{
	GENERATED_BODY()
	UPROPERTY(BlueprintReadOnly) int32 DriedMeatTaken = 0;
	UPROPERTY(BlueprintReadOnly) int32 DriedFishTaken = 0;
};

// 陶罐容器存档（纯数据，无 UObject 引用，与陶器坊
// FLDPotterySaveData 同口径）。
// ⚠️ 尚未接入存档（协调者集成）：升存档版本（现行 v46，
// 预计 v47，以协调者定版为准）并在 FLDWorldSaveData 加
// TArray<FLDClayPotSaveData> ClayPots，ULDSaveSubsystem
// 收集侧全图按 ClayPotId 去重 ExportSave、恢复侧仅当
// LoadedSaveVersion >= 新版本且数组非空才按 ClayPotId
// 对号 ApplySave（旧档整段跳过、陶罐保持关卡初始空罐，
// 不拿默认值覆盖活状态），恢复在建造组件 ImportFromSave
// 之后（自建件按建造记录同坐标重生、派生同一 ClayPotId）。
// 空罐同样入档防预置罐初始内容读档刷回。
// Location/Rotation/Health 与建造记录重叠仍登记：关卡预置
// 陶罐无建造记录靠它恢复耐久（ApplySave 不传送、只钳
// Health，同陶器坊口径）；自建件同刻导出一致。
// ClayPotId 唯一标记：关卡预置填 ClayPot_Camp_01；玩家
// 自建件 BeginPlay 按落点派生 ClayPot_Built_<X>_<Y>（同
// 陶器坊口径，同落点叠放撞 Id 只捕获第一只）。
// 腌制剩余秒数本身入档，离线腌制不结算、读档后从原值继续
// （同陶器坊烧制口径）；腌制推进不标脏，靠下一次存档捕获
// 当刻值，开腌/取货/存取水动了背包、由各自路径标脏。
// 三态互斥（见类注释）：正常存档至多一组内容非空；坏档多组
// 非空时 ApplySave 按腌制 > 待取 > 存水优先级保留一组、其余
// 清零，防状态互吞/双份产出。
USTRUCT(BlueprintType)
struct LASTDAWN_API FLDClayPotSaveData
{
	GENERATED_BODY()
	UPROPERTY() FName ClayPotId = NAME_None;
	UPROPERTY() FVector Location = FVector::ZeroVector;
	UPROPERTY() FRotator Rotation = FRotator::ZeroRotator;
	// -1 = 未记录（ApplySave 不覆盖当前耐久）
	UPROPERTY() float Health = -1.f;
	// 是否一批腌制中（true 时下面三项有效）
	UPROPERTY() bool bCuring = false;
	// 本批腌制剩余秒数（非腌制时恒 0）
	UPROPERTY() float CureRemainingSeconds = 0.f;
	// 本批生肉/生鱼份数（腌成分别出肉干/鱼干，1:1）
	UPROPERTY() int32 CuringMeatPortions = 0;
	UPROPERTY() int32 CuringFishPortions = 0;
	// 成品仓待取肉干/鱼干件数
	UPROPERTY() int32 ReadyDriedMeat = 0;
	UPROPERTY() int32 ReadyDriedFish = 0;
	// 存水量（整份，1 份 = 1 个 CleanWater；陶罐只走整份
	// 存取，灌溉抽水亦整份进其水箱缓冲、不做小数抽水，
	// 与储水罐分工见类注释）
	UPROPERTY() int32 StoredWaterUnits = 0;
};

// 交互请求：玩家在距离内交互时广播，集成方（主角交互分发）
// 按状态分发单一交互键，建议优先级（与 GetStatusText 一致，
// 详见 Docs/Pottery.md「陶罐容器」）：
// 1) 破损且有待取腌货/存水 -> 先抢救取走（取货/取水不被
//    破损挡），取空后再按走修理；破损且腌制中/空罐 -> 修理
//    （建造组件 RepairActorPiece，查 IsBroken，修好后调
//    RefreshPauseState 立即恢复腌制）；
// 2) 有待取腌货 -> 取货（逐 Id 查背包
//    CapacityFor(DriedMeatItemId/DriedFishItemId) 再回调
//    TakeReadyCured，满包传 0 件、剩余留罐不吞，入包剩余经
//    AddReadyCured 退回）；
// 3) 腌制中 -> Toast 剩余时间（GetCureRemainingSeconds）；
// 4) 存水中 -> 身带净水且未满先存水（查 CountItem 后回调
//    TryDepositCleanWater，按返回实际份数扣包），否则取水
//    （查 CapacityFor(CleanWaterItemId) 再回调
//    TryTakeCleanWater，满包传 0 份水留罐）；
// 5) 空罐 -> 先腌制后存水：PlanCuringBatch(身带生肉/生鱼/
//    盐) 规划成功则三料原子扣除（ConsumeItems 口径）后回调
//    StartCuring，返回 false 时三料全部退回；规划失败（无
//    生料/无盐）且身带净水则存水；都没有 Toast
//    GetStatusText。腌制优先于存水的理由：生肉/生鱼腐败快、
//    净水不腐，单键先救易腐料（取舍见 Docs）。
// 未绑定监听时 Interact 返回 false 无动作（本类不直接碰
// 背包，与陶器坊同口径）。
DECLARE_DYNAMIC_MULTICAST_DELEGATE_TwoParams(FOnLDClayPotInteractRequested, ALDClayPot*, ClayPot, AActor*, Interactor);
// 开腌成功：MeatPortions/FishPortions 为本批生料份数，
// SaltSpent 为本批盐耗（GetSaltCostForPortions 口径）
DECLARE_DYNAMIC_MULTICAST_DELEGATE_FiveParams(FOnLDClayPotCuringStarted, ALDClayPot*, ClayPot, AActor*, Interactor, int32, MeatPortions, int32, FishPortions, int32, SaltSpent);
// 一批腌成入成品仓：DriedMeatReady/DriedFishReady 为本批
// 入仓件数。UI/音效提示听这个，不轮询
DECLARE_DYNAMIC_MULTICAST_DELEGATE_ThreeParams(FOnLDClayPotCuringFinished, ALDClayPot*, ClayPot, int32, DriedMeatReady, int32, DriedFishReady);
// 取腌货成功：实际取走的肉干/鱼干件数
DECLARE_DYNAMIC_MULTICAST_DELEGATE_FourParams(FOnLDClayPotReadyTaken, ALDClayPot*, ClayPot, AActor*, Interactor, int32, DriedMeatTaken, int32, DriedFishTaken);
// 存水成功（整份）：AddedUnits 为实际存入份数
DECLARE_DYNAMIC_MULTICAST_DELEGATE_ThreeParams(FOnLDClayPotWaterDeposited, ALDClayPot*, ClayPot, AActor*, Interactor, int32, AddedUnits);
// 取水成功（整份）：TakenUnits 为实际取走份数
DECLARE_DYNAMIC_MULTICAST_DELEGATE_ThreeParams(FOnLDClayPotWaterTaken, ALDClayPot*, ClayPot, AActor*, Interactor, int32, TakenUnits);
// 腌制暂停状态翻转（true=破损暂停腌制；陶罐带盖密封，
// 普通雨/酸雨不暂停、不触发本委托）：HUD 小字听这个
DECLARE_DYNAMIC_MULTICAST_DELEGATE_TwoParams(FOnLDClayPotPausedChanged, ALDClayPot*, ClayPot, bool, bPaused);
// 陶罐状态整数变化（开腌/腌成/取货/存取水）：UI 提示听
// 这个，腌制小数进度不广播防刷屏
DECLARE_DYNAMIC_MULTICAST_DELEGATE_OneParam(FOnLDClayPotStateChanged, ALDClayPot*, ClayPot);

// ============================================================================
// 陶罐容器（营地可放置设施，陶器坊下游；末世生存借玩法不抄素材）
// - 定位：陶器坊烧的陶罐 ClayPot（物品表已有）不再只是一次性
//   炖肉容器——两只陶罐拼一口大陶罐立在营地（建造造价见
//   BuildCosts），双用途：批量盐腌（生肉/生鱼+盐 -> 肉干/
//   鱼干）或储净水扩容。产物全部复用既有物品、不新增物品：
//   腌成出 DriedMeat 肉干 / DriedFish 鱼干（物品表已有，
//   与工作台盐腌配方 SaltCuredMeat/SaltCuredFish 同产物、
//   同腐败档；注意 SaltCuredMeat/Fish 是配方 Id 不是物品
//   Id），存水走 CleanWater 净水（物品表已有）。浑水
//   DirtyWater 无入口、不许入罐（防污染，与储水罐水质守卫
//   同口径）。
// - 三态互斥（明确口径，防状态互吞）：单容器同一时刻只做一
//   件事——腌制中不可存水、存水 >0 不可腌制、腌货待取未取
//   空不可存水也不可开新腌（成品仓即罐身，不另设仓）。模式
//   由内容派生（GetMode），无独立模式标记可漂移。想要一罐
//   腌一罐存就放两口（造价便宜、占地小，见下）。
// - 腌制数值：单批上限 MaxCurePortions 4 份（生肉/生鱼可混
//   批，1:1 出肉干/鱼干），整批 CureSeconds 360 秒（不按
//   份数拉长，卤水整罐一起入味）；盐耗省盐批量：每 2 份
//   1 盐向上取整（1 份 1 盐、2 份 1 盐、3~4 份 2 盐，卤水
//   复用）。对照既有通道：工作台盐腌 15 秒/份但 1 盐 1 份
//   且占玩家手工，晾晒架 600 秒/份免费但看天，熏肉架
//   50 秒/份耗柴——陶罐腌制卖点是省一半盐+整批托管不占
//   人，代价慢且占罐。开腌后不可加料/退料/中途取料（同
//   陶器坊单批口径），腌成进待取态、取空才回空罐。
// - 储水数值：容量 WaterCapacityUnits 8 份（储水罐
//   LDWaterTank 20 份的四成：陶罐是廉价扩容/分点备水，
//   不取代铁罐）。存水扣 CleanWater、取水给 CleanWater，
//   满/空返回 0 不扣不吞（见 TryDepositCleanWater/
//   TryTakeCleanWater），状态文案明示满/空与当前份数。
//   灌溉抽水已接入（整份口，见 TryDrawWaterForIrrigation）：
//   顺序雨水收集器浑水 > 储水罐净水（留 5 份）> 陶罐净水
//   （完好罐留 1 份/罐饮水保留线、破损罐可抽干抢救）>
//   净水器兜底；只抽储水态，腌制/待取不抽；整份进灌溉塔
//   水箱小数缓冲守恒，抽干回空态。储水罐仍是唯一小数抽水
//   口，陶罐定位小容量应急水、不取代铁罐。
// - 破损：耐久 <= BrokenHealthFraction（30%，同陶器坊/储水
//   罐破损线）时罐体开裂——不能开腌、不能存水（裂罐存不住，
//   存入直接拒绝不扣包）、腌制中破损则暂停腌制（进度保留、
//   不吞料，修理回线以上自动继续，定时器每拍现查耐久，
//   集成方修理后也可调 RefreshPauseState）；取腌货/取水
//   破损时照常（先抢救内容物）。破损不漏水扣存量（与储水
//   罐漏水不同：陶罐存量小、开裂即拒存，存量靠玩家取走，
//   不做静默损失）。修理走建造组件，本类不另设 Repair 入口。
// - 天气：带盖密封，普通雨/酸雨均不影响腌制与存取（与陶器
//   坊露天窑火半速/暂停对照，盖子就是为这个）；不查天气
//   系统、无天气依赖。
// - 手机架构：不开 Tick。仅腌制中跑 5 秒一拍（0.2Hz）定时
//   器，首拍随机错峰；空罐/待取/储水停表零轮询。无光源、
//   无夜间吸引（无火）。静默降级、不弹窗；默认均衡档新增
//   负载为零（静态拼装件+状态显隐）。
// - 建造接线（协调者集成）：继承 ALDBuildPiece，造价
//   BuildCosts() 陶罐 ClayPot x2 + 木板 Plank x2（两罐拼
//   大罐+木盖/木架）、耐久 SuggestedMaxHealth 120（陶器
//   脆，远低于陶器坊 280/储水罐 240，破损线 36）。建造表
//   加 ClayPot 行引用上述静态表、PieceClass 显式指本类
//   C++ 路径；拆除守卫查 CanDemolish（非空拒拆，防拆罐吞
//   料/吞货/吞水，原因走 GetDemolishBlockReason）；ghost
//   实形布局走 GetPlaceholderPartLayouts 共用表；主角分发
//   按委托注释优先级接线；关卡可预置一口空罐作教学锚点
//   （ClayPot_Camp_01，位置协调者定）。
// - 占位视觉不是白膜：石座走继承的 Mesh 组件（石板+灰褐染
//   色，蓝图指定正式网格则不覆盖，也保证自建件 HasMesh 为
//   真不被通用占位盒覆盖，同陶器坊口径）；罐腹/罐肩/罐颈/
//   罐口/双耳为引擎基础形染色拼装常驻（赭褐低饱和末世
//   色，破损转深褐+裂纹条显形）；木盖随状态开合（腌制/储
//   水盖严、空罐/待取掀开斜靠），罐口盐霜环（腌制中显、
//   盐白低饱和，盖严也看得见）、罐前水位条（储水时按份数缩放显隐、灰蓝低饱
//   和）、罐口肉干条（待取时显）随状态变化，默认档打开就
//   能一眼分清三态。正式网格不染色（拼装件恒染色）。
// - 交互命名与主角对齐：主角 Interact 射线命中 HitBox
//   （Visibility 通道）后调本类 Interact，与陶器坊同签名
//   同口径；战斗按钮常驻、物品栏布局不受影响，反馈走
//   Toast Normal 不弹窗。
// ⚠️ 未编译验证（本机无 UE 环境），数值均为骨架值待真机手玩调。
// ============================================================================
UCLASS(Blueprintable)
class LASTDAWN_API ALDClayPot : public ALDBuildPiece
{
	GENERATED_BODY()
public:
	ALDClayPot();
	virtual void BeginPlay() override;
	virtual void EndPlay(const EEndPlayReason::Type EndPlayReason) override;

	// 建议建造造价（建造表行引用防漂移）：陶罐拼大罐、木板
	// 做木盖/木架；Id 均实查物品表存在（ClayPot/Plank）
	static TArray<FLDItemAmount> BuildCosts();
	// 建议耐久（与构造 MaxHealth 一致，建造表行用）：陶器
	// 脆，120 远低于陶器坊 280/储水罐 240
	static constexpr float SuggestedMaxHealth = 120.f;

	// 占位拼装布局表（石座+罐腹/罐肩/罐颈/罐口/双耳，Cube
	// 缩放口径）：本体构造期与建造 ghost 实形预览共用同一
	// 张表，预览形状与实放空罐一致不漂移。不含木盖/盐霜环/
	// 水位条/肉干条/裂纹条（空罐无内容，预览与实放一致；
	// 木盖为状态件，ghost 预览为敞口空罐）。静态表只建一次，
	// ghost 换构件时读表拼池内件、不新建 Actor。
	static const TArray<FLDPreviewPartLayout>& GetPlaceholderPartLayouts();

	// 拼装件（罐腹/罐肩/罐颈/罐口/双耳，构造期按布局表定
	// 形、BeginPlay 挂 Cube 染色；石座走继承的 Mesh 不在
	// 此数组）
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "ClayPot")
	TArray<UStaticMeshComponent*> AssemblyParts;
	// 木盖（状态件：腌制/储水盖严，空罐/待取掀开斜靠罐口，
	// 见 RefreshVisual）
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "ClayPot")
	UStaticMeshComponent* LidMesh = nullptr;
	// 罐口盐霜环（盐白扁环箍罐口，腌制中才显；破损暂停转暗）
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "ClayPot")
	UStaticMeshComponent* BrineMesh = nullptr;
	// 罐前水位条（灰蓝竖条，储水时按份数缩放高度、非储水
	// 态隐藏；纯静态缩放、无 Tick）
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "ClayPot")
	UStaticMeshComponent* WaterLevelMesh = nullptr;
	// 罐口肉干条三块（待取时显，掀盖可见腌货）
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "ClayPot")
	TArray<UStaticMeshComponent*> ReadyStripMeshes;
	// 裂纹条（罐腹正面深色竖条，仅破损时显）
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "ClayPot")
	UStaticMeshComponent* CrackMesh = nullptr;
	// 交互/阻挡盒：Visibility 供 Interact 射线命中、Pawn 防穿罐
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "ClayPot")
	UBoxComponent* HitBox = nullptr;

	// 存档对号标记：关卡预置填唯一值（ClayPot_Camp_01）；
	// 留空则 BeginPlay 按落点坐标派生（自建件口径，见存档注释）
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "ClayPot")
	FName ClayPotId = NAME_None;
	// 交互距离（cm，与主角 InteractRange 350、陶器坊对齐）
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "ClayPot",
		meta = (ClampMin = "0.0"))
	float InteractRange = 350.f;
	// 破损阈值（耐久比例）：<= 本值不能开腌/存水、腌制暂停
	// （同陶器坊/储水罐 0.3 破损线口径）
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "ClayPot",
		meta = (ClampMin = "0.0", ClampMax = "1.0"))
	float BrokenHealthFraction = 0.3f;

	// 原料/产物/存水物品 Id（全部实查物品表已有，不新增
	// 物品：RawMeat 生肉/RawFish 生鱼/Salt 盐/DriedMeat
	// 肉干/DriedFish 鱼干/CleanWater 净水）
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "ClayPot|Curing")
	FName RawMeatItemId = FName(TEXT("RawMeat"));
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "ClayPot|Curing")
	FName RawFishItemId = FName(TEXT("RawFish"));
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "ClayPot|Curing")
	FName SaltItemId = FName(TEXT("Salt"));
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "ClayPot|Curing")
	FName DriedMeatItemId = FName(TEXT("DriedMeat"));
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "ClayPot|Curing")
	FName DriedFishItemId = FName(TEXT("DriedFish"));
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "ClayPot|Water")
	FName CleanWaterItemId = FName(TEXT("CleanWater"));
	// 单批腌制上限（份，生肉+生鱼合计）
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "ClayPot|Curing",
		meta = (ClampMin = "1"))
	int32 MaxCurePortions = 4;
	// 整批腌制秒数（360 秒，不按份数拉长；对照工作台盐腌
	// 15 秒/份 1 盐、晾晒架 600 秒/份免费，见类注释）
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "ClayPot|Curing",
		meta = (ClampMin = "1.0"))
	float CureSeconds = 360.f;
	// 腌制检查间隔（秒）：默认 5 秒 = 0.2Hz，手机低频口径
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "ClayPot|Curing",
		meta = (ClampMin = "1.0"))
	float CheckIntervalSeconds = 5.f;
	// 储水容量（整份）：8 = 储水罐 20 份的四成（廉价扩容/
	// 分点备水，不取代铁罐，见类注释）
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "ClayPot|Water",
		meta = (ClampMin = "1"))
	int32 WaterCapacityUnits = 8;

	UPROPERTY(BlueprintAssignable, Category = "ClayPot")
	FOnLDClayPotInteractRequested OnClayPotInteractRequested;
	UPROPERTY(BlueprintAssignable, Category = "ClayPot")
	FOnLDClayPotCuringStarted OnCuringStarted;
	UPROPERTY(BlueprintAssignable, Category = "ClayPot")
	FOnLDClayPotCuringFinished OnCuringFinished;
	UPROPERTY(BlueprintAssignable, Category = "ClayPot")
	FOnLDClayPotReadyTaken OnReadyTaken;
	UPROPERTY(BlueprintAssignable, Category = "ClayPot")
	FOnLDClayPotWaterDeposited OnWaterDeposited;
	UPROPERTY(BlueprintAssignable, Category = "ClayPot")
	FOnLDClayPotWaterTaken OnWaterTaken;
	UPROPERTY(BlueprintAssignable, Category = "ClayPot")
	FOnLDClayPotPausedChanged OnPausedChanged;
	UPROPERTY(BlueprintAssignable, Category = "ClayPot")
	FOnLDClayPotStateChanged OnClayPotStateChanged;

	// 统一交互入口（主角 Interact 射线命中本陶罐时调用，与
	// 陶器坊同签名；Interactor 传空按玩家 Pawn 算距离）。距离
	// 内且有监听时广播 OnClayPotInteractRequested 返回 true
	// （集成方按委托注释优先级分发）；超距/无监听返回 false
	// 无动作，状态看 GetStatusText。
	UFUNCTION(BlueprintCallable, Category = "ClayPot|Interact")
	bool Interact(AActor* Interactor);
	// HUD 状态行（中文，与集成方分发优先级一致：破损抢救/
	// 修理 > 取腌货 > 腌制中 > 存取水（含满/空明示）> 空罐
	// 双用途说明）；文案暂为中文直写，未接本地化表
	UFUNCTION(BlueprintPure, Category = "ClayPot|Interact")
	FText GetStatusText() const;
	// HUD 交互提示（与 GetStatusText 同文案，方便主角按既有
	// 建造件 GetInteractPrompt 命名统一调用）
	UFUNCTION(BlueprintPure, Category = "ClayPot|Interact")
	FText GetInteractPrompt() const { return GetStatusText(); }

	// 盐耗口径：每 2 份 1 盐向上取整（卤水复用，1 份 1 盐、
	// 2 份 1 盐、3~4 份 2 盐）；Portions<=0 返回 0
	UFUNCTION(BlueprintPure, Category = "ClayPot|Curing")
	int32 GetSaltCostForPortions(int32 Portions) const;
	// 按身带量规划一批（集成方空罐分发用，规划口径写死防
	// 漂移）：份数 = min(MaxCurePortions, 生肉+生鱼, 盐x2)
	// （盐不够腌满就少腌，不浪费盐的省盐档），生鱼优先装批
	// （生鱼腐败速率 4.5/游戏小时高于生肉 4.0、先救鱼；
	// 肉补足剩余份数）。
	// 规划成功（份数>=1）返回 true 并填 Out 三项（OutSalt
	// = GetSaltCostForPortions(份数)，恒 <= CarriedSalt）；
	// 无生料或无盐返回 false、Out 全 0。不查罐状态/破损，
	// 开腌前另查 CanStartCuring。
	UFUNCTION(BlueprintPure, Category = "ClayPot|Curing")
	bool PlanCuringBatch(int32 CarriedRawMeat, int32 CarriedRawFish,
		int32 CarriedSalt, int32& OutMeatPortions,
		int32& OutFishPortions, int32& OutSaltCost) const;
	// 开腌预检：空罐、未破损、份数 1..MaxCurePortions 才为
	// true；OutReason 恒填中文原因（可开腌时为空串）供 Toast
	// 直用。不查背包生料/盐数（集成方查 CountItem/
	// PlanCuringBatch）。
	UFUNCTION(BlueprintCallable, Category = "ClayPot|Curing")
	bool CanStartCuring(int32 MeatPortions, int32 FishPortions,
		FString& OutReason) const;
	// 开腌：投入一批（MeatPortions 生肉 + FishPortions 生鱼
	// + GetSaltCostForPortions(合计) 盐）开始腌制，返回是否
	// 成功。本函数不扣背包，集成方先规划/查数、三料原子扣除
	// 后调用，返回 false 时三料全部退回背包（预检过
	// CanStartCuring 后正常不会失败，防竞态兜底）。成功开腌
	// 标脏合并自动存。
	UFUNCTION(BlueprintCallable, Category = "ClayPot|Curing")
	bool StartCuring(int32 MeatPortions, int32 FishPortions,
		AActor* Interactor = nullptr);
	// 取腌货：实际取走 min(待取, Max) 件肉干/鱼干并从罐内
	// 扣除，返回实际取出数（待取空/Max<=0 对应项为 0，满包
	// 时集成方传 CapacityFor 结果 0 即不吞货、剩余留罐）。
	// 本函数不入包，集成方拿到返回值后逐 Id AddItem；万一入
	// 包仍有剩余，把剩余经 AddReadyCured 退回罐内。破损时
	// 也可取。成功取走标脏。
	UFUNCTION(BlueprintCallable, Category = "ClayPot|Curing")
	FLDClayPotTakeResult TakeReadyCured(int32 MaxDriedMeat,
		int32 MaxDriedFish, AActor* Interactor = nullptr);
	// 往待取仓加货（入包剩余退回/调试注货）：仅待取态/空罐
	// 可加（腌制中/储水中拒绝、返回全 0，防三态互吞），钳到
	// 单批上限；返回结构两字段为实际加入件数（复用取货结构）
	UFUNCTION(BlueprintCallable, Category = "ClayPot|Curing")
	FLDClayPotTakeResult AddReadyCured(int32 DriedMeatUnits,
		int32 DriedFishUnits);

	// 存净水（整份）：实际存入 min(请求份数, 剩余容量) 并
	// 返回存入份数（满罐/请求<=0/腌制中/待取未空/破损返回
	// 0 不扣包，部分存满只存到上限、剩余留背包不吞）。本
	// 函数不扣背包，集成方按返回值扣 CleanWaterItemId 件数
	// （或先扣后调、差额退回，同储水罐分发口径）。浑水无入
	// 口。成功存入标脏合并自动存。
	UFUNCTION(BlueprintCallable, Category = "ClayPot|Water")
	int32 TryDepositCleanWater(int32 Units, AActor* Interactor = nullptr);
	// 取净水（整份）：实际取走 min(存量, MaxUnits) 并从罐内
	// 扣除，返回取走份数（空罐/MaxUnits<=0 返回 0，满包时
	// 集成方传 CapacityFor(CleanWaterItemId) 结果 0 即不吞
	// 水、剩余留罐）。本函数不入包，集成方拿到返回值后
	// AddItem(CleanWaterItemId, 返回值)；万一入包仍有剩余，
	// 把剩余经 TryDepositCleanWater 退回罐内（破损时退回会
	// 被拒，集成方须先查容量传准、防抢救取水退不回——见
	// Docs）。破损时也可取。成功取走标脏。
	UFUNCTION(BlueprintCallable, Category = "ClayPot|Water")
	int32 TryTakeCleanWater(int32 MaxUnits, AActor* Interactor = nullptr);
	// 灌溉可抽量（整份，只读）：仅储水态可抽（腌制/待取/
	// 空罐恒 0，三态互斥不被灌溉打破）；完好罐留 ReserveUnits
	// 份饮水保留线、只抽线以上部分；破损罐不留保留线、可抽
	// 干（抢救语义：裂罐拒存、存量无处周转，浇地用掉胜过
	// 困在罐里；灌溉不回注破损罐，存水入口仍拒破损）。
	// ReserveUnits 由灌溉塔配置传入（默认 1 份/罐，见
	// ALDIrrigation::ClayPotReserveUnits），本类不另存一份防漂移。
	UFUNCTION(BlueprintPure, Category = "ClayPot|Water")
	int32 GetIrrigationDrawableUnits(int32 ReserveUnits) const;
	// 灌溉抽水（整份）：实际抽走 min(MaxUnits, 可抽量) 并从
	// 罐内扣除，返回抽走份数；非储水态/只剩保留线/MaxUnits
	// <=0 返回 0 不扣。整份进灌溉塔内置水箱小数缓冲、按小数
	// 实耗扣水箱，守恒不造水（陶罐侧只认整份账）。抽后即时
	// RefreshVisual（水位条/木盖随存量更新，抽干回空态：
	// 模式由内容派生、木盖自动掀开）+ 标脏 + 广播
	// OnWaterTaken/OnClayPotStateChanged（Interactor 传灌溉塔，
	// 监听方按类型过滤防刷 Toast，同雨水收集器取水口径）。
	// 无常驻 Tick：由灌溉塔既有 0.2Hz 节拍驱动。
	UFUNCTION(BlueprintCallable, Category = "ClayPot|Water")
	int32 TryDrawWaterForIrrigation(int32 MaxUnits, int32 ReserveUnits,
		AActor* Interactor = nullptr);

	// 快进模拟若干真实秒（按检查间隔分步）：离线结算/调试/
	// 自动化验证用。bIgnoreBroken=false 时破损暂停（与定时
	// 器口径一致）；true 时假定罐体完好全速推进。
	UFUNCTION(BlueprintCallable, Category = "ClayPot|Curing")
	void SimulateSeconds(float Seconds, bool bIgnoreBroken = false);
	// 立即重查破损暂停状态并刷视觉：集成方修理/造成耐久变化
	// 后调用可即时恢复/暂停腌制，不必等下一拍；不调也行，
	// 定时器每拍现查。返回当前是否暂停（破损且腌制中）。
	UFUNCTION(BlueprintCallable, Category = "ClayPot|Curing")
	bool RefreshPauseState();

	// 当前用途（由内容派生：腌制中 > 待取 > 储水 > 空罐）
	UFUNCTION(BlueprintPure, Category = "ClayPot")
	ELDClayPotMode GetMode() const;
	UFUNCTION(BlueprintPure, Category = "ClayPot|Curing")
	bool IsCuring() const { return bCuring; }
	// 本批腌制剩余秒数（非腌制恒 0）
	UFUNCTION(BlueprintPure, Category = "ClayPot|Curing")
	float GetCureRemainingSeconds() const
	{
		return bCuring ? FMath::Max(CureRemainingSeconds, 0.f) : 0.f;
	}
	// 本批腌制进度 0..1（非腌制返回 0）
	UFUNCTION(BlueprintPure, Category = "ClayPot|Curing")
	float GetCureProgress01() const;
	UFUNCTION(BlueprintPure, Category = "ClayPot|Curing")
	int32 GetCuringMeatPortions() const { return bCuring ? CuringMeatPortions : 0; }
	UFUNCTION(BlueprintPure, Category = "ClayPot|Curing")
	int32 GetCuringFishPortions() const { return bCuring ? CuringFishPortions : 0; }
	UFUNCTION(BlueprintPure, Category = "ClayPot|Curing")
	int32 GetReadyDriedMeat() const { return ReadyDriedMeat; }
	UFUNCTION(BlueprintPure, Category = "ClayPot|Curing")
	int32 GetReadyDriedFish() const { return ReadyDriedFish; }
	UFUNCTION(BlueprintPure, Category = "ClayPot|Curing")
	int32 GetReadyTotal() const { return ReadyDriedMeat + ReadyDriedFish; }
	// 存水量（整份）/剩余容量/满空判定（集成方存取判定与
	// 提示用）
	UFUNCTION(BlueprintPure, Category = "ClayPot|Water")
	int32 GetStoredWaterUnits() const { return StoredWaterUnits; }
	UFUNCTION(BlueprintPure, Category = "ClayPot|Water")
	int32 GetFreeWaterCapacity() const
	{
		return FMath::Max(FMath::Max(WaterCapacityUnits, 1) - StoredWaterUnits, 0);
	}
	UFUNCTION(BlueprintPure, Category = "ClayPot|Water")
	bool IsWaterFull() const { return GetFreeWaterCapacity() <= 0; }
	UFUNCTION(BlueprintPure, Category = "ClayPot|Water")
	bool IsWaterEmpty() const { return StoredWaterUnits <= 0; }
	// 罐内是否有任何内容（腌制/待取/存水任一）
	UFUNCTION(BlueprintPure, Category = "ClayPot")
	bool HasAnyContent() const
	{
		return bCuring || GetReadyTotal() > 0 || StoredWaterUnits > 0;
	}
	// 罐体是否破损（耐久 <= 破损线；现查耐久，修理后即恢复）
	UFUNCTION(BlueprintPure, Category = "ClayPot")
	bool IsBroken() const;
	// 是否暂停腌制（破损且腌制中；雨天不暂停，见类注释）
	UFUNCTION(BlueprintPure, Category = "ClayPot|Curing")
	bool IsPaused() const { return bCuring && IsBroken(); }
	// 拆除守卫：空罐才可拆（建造组件 CanDemolishPiece 查，
	// 腌制中/待取未空/存水未空拒绝拆除防吞料吞货吞水）
	UFUNCTION(BlueprintPure, Category = "ClayPot")
	bool CanDemolish() const { return !HasAnyContent(); }
	// 拆除被拒中文原因（可拆时为空串，集成方 Toast 直用）
	UFUNCTION(BlueprintPure, Category = "ClayPot")
	FString GetDemolishBlockReason() const;

	// 存档导出/导入（结构与接入说明见 FLDClayPotSaveData
	// 注释）。ApplySave 不广播开腌/取货/存取水/状态事件，
	// 只恢复内容/耐久+重启定时器+刷视觉；ClayPotId 以本陶
	// 罐配置/派生为准不被存档覆盖，Location/Rotation 不传送
	// （落点以建造重生/关卡为准）。须在 BeginPlay 之后调用
	// （占位视觉在 BeginPlay 落地）。
	FLDClayPotSaveData ExportSave() const;
	void ApplySave(const FLDClayPotSaveData& Data);

private:
	// 刷新暂停缓存（破损现查），翻转时按 bBroadcast 广播
	// OnPausedChanged。返回当前是否暂停
	bool RefreshPausedCache(bool bBroadcast);
	// 腌制定时器一拍：刷新暂停状态、推进 StepCuring 并刷
	// 视觉；一批腌成即停表（零轮询）
	void CuringCheck();
	// 推进 DeltaSeconds 的腌制（定时器与 SimulateSeconds
	// 共用，保证两条路径口径一致）：bPaused 时不减剩余秒数
	// （破损暂停、进度保留不吞料）；一批腌成入待取仓并广
	// 播、不标脏（见存档注释）
	void StepCuring(float DeltaSeconds, bool bPaused);
	// 按腌制状态启停 5 秒定时器（非腌制零轮询；破损暂停期
	// 间保持跑表查修理恢复）
	void RefreshTimer();
	// 占位拼装落地：未指定正式网格的组件挂引擎基础形并染色
	// （BeginPlay 一次；石座 Mesh 正式网格不动）
	void EnsurePlaceholderVisuals();
	// 按模式/存量/破损刷木盖开合+盐霜环/水位条/肉干条/裂纹
	// 条显隐与罐体色（交互/存取/定时器调用；纯静态显隐缩放
	// 无 Tick、无光源故不做距离裁剪）
	void RefreshVisual();
	// 占位色写入（动态材质实例 Color/BaseColor/Tint 同名
	// 参数，与陶器坊占位色同口径；无 MID 时静默）
	void ApplyPlaceholderTint(UMaterialInstanceDynamic*& Mid,
		UStaticMeshComponent* MeshComp, const FLinearColor& Color);

	bool bCuring = false;
	float CureRemainingSeconds = 0.f;
	int32 CuringMeatPortions = 0;
	int32 CuringFishPortions = 0;
	int32 ReadyDriedMeat = 0;
	int32 ReadyDriedFish = 0;
	int32 StoredWaterUnits = 0;
	// 暂停状态缓存（= 破损且腌制中），翻转判定用
	bool bPausedCached = false;
	// 罐腹拼装件单列指针（破损改色用）与其实体材质在
	// AssemblyTintMaterials 中的下标
	UStaticMeshComponent* PotBellyMesh = nullptr;
	int32 PotBellyTintIndex = INDEX_NONE;
	// 占位动态材质（仅占位件创建；UPROPERTY 防 GC）。拼装件
	// 数组与布局表同序对应（石座 Mesh/木盖/盐霜环/水位条/
	// 肉干条/裂纹条各一份）
	UPROPERTY(Transient)
	UMaterialInstanceDynamic* BaseTintMaterial = nullptr;
	UPROPERTY(Transient)
	TArray<UMaterialInstanceDynamic*> AssemblyTintMaterials;
	UPROPERTY(Transient)
	UMaterialInstanceDynamic* LidTintMaterial = nullptr;
	UPROPERTY(Transient)
	UMaterialInstanceDynamic* BrineTintMaterial = nullptr;
	UPROPERTY(Transient)
	UMaterialInstanceDynamic* WaterLevelTintMaterial = nullptr;
	UPROPERTY(Transient)
	TArray<UMaterialInstanceDynamic*> ReadyStripTintMaterials;
	UPROPERTY(Transient)
	UMaterialInstanceDynamic* CrackTintMaterial = nullptr;

	FTimerHandle CuringTimer;
};

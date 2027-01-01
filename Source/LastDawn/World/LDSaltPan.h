#pragma once
#include "CoreMinimal.h"
#include "LDBuildPiece.h" // FLDPreviewPartLayout（占位拼装/ghost 共用布局表）
#include "Systems/LDItemTypes.h" // FLDItemAmount（建造造价）
#include "TimerManager.h"
#include "LDSaltPan.generated.h"

class UBoxComponent;
class UStaticMeshComponent;
class UMaterialInstanceDynamic;
class ALDSaltPan;

// 盘内水源种类（单批制，见类注释）：None 空盘可注水；
// Dirty 脏水（出盐少一档）；Clean 净水（满额出盐）
UENUM(BlueprintType)
enum class ELDSaltPanWaterSource : uint8
{
	None  UMETA(DisplayName = "空盘"),
	Dirty UMETA(DisplayName = "脏水"),
	Clean UMETA(DisplayName = "净水")
};

// 制盐盘存档（纯数据，无 UObject 引用，与织布机
// FLDLoomSaveData / 土窑 FLDKilnSave 同口径）。
// ⚠️ 尚未接入存档：主线集成时在 FLDWorldSaveData 加
// TArray<FLDSaltPanSaveData> SaltPans 并升版（版本号以
// 主线当期为准），ULDSaveSubsystem 收集侧全图按
// SaltPanId 去重 ExportState、恢复侧仅当存档版本含本
// 数组且非空才按 SaltPanId 对号 ImportState（旧档整段
// 跳过、制盐盘保持关卡初始空盘，不拿默认值覆盖活状态，
// 旧档兼容口径见 Docs/SaltPan.md），恢复在建造组件
// ImportFromSave 之后（自建盘按建造记录同坐标重生、派生
// 同一 SaltPanId）。空盘同样入档防预置盘初始内容读档刷回。
// Location/Rotation/Health 与建造记录重叠仍登记：关卡
// 预置盘无建造记录靠它恢复耐久（ImportState 不传送、只
// 校验落点偏差并钳 Health，同织布机口径）；自建盘同刻
// 导出一致。
// SaltPanId 唯一标记：关卡预置填 SaltPan_Camp_01；玩家
// 自建件 BeginPlay 按落点派生 SaltPan_Built_<X>_<Y>（同
// 织布机/土窑口径，同落点叠放撞 Id 只捕获第一座）。
// WaterSource/ProgressSeconds：晒制进度秒数本身入档
//（0..EvaporateSeconds，None 时恒 0；=EvaporateSeconds
// 且水源非空 = 已晒成但成品仓满暂留盘内），离线晒制不
// 结算、读档后从原值继续（同织布机/土窑口径）。雨天
// 暂停开关与昼夜倍率是集成注入的环境态、不入档，读档
// 后由集成方重新注入。
// 晒制进度推进不标脏（5 秒一拍，标脏会让自动存周期写
// 盘，同织布机口径），靠下一次存档捕获当刻值；注水/取
// 盐动了背包、由各自路径标脏。
USTRUCT(BlueprintType)
struct LASTDAWN_API FLDSaltPanSaveData
{
	GENERATED_BODY()
	UPROPERTY() FName SaltPanId = NAME_None;
	UPROPERTY() FVector Location = FVector::ZeroVector;
	UPROPERTY() FRotator Rotation = FRotator::ZeroRotator;
	// -1 = 未记录（ImportState 不覆盖当前耐久）
	UPROPERTY() float Health = -1.f;
	UPROPERTY() ELDSaltPanWaterSource WaterSource =
		ELDSaltPanWaterSource::None;
	// 本批晒制进度秒数（None 时恒 0，见结构注释）
	UPROPERTY() float ProgressSeconds = 0.f;
	// 成品仓盐待取份数
	UPROPERTY() int32 ReadySaltCount = 0;
};

// 交互请求：玩家在距离内交互时广播，集成方（主角交互
// 分发）按状态分发单一交互键，建议优先级：破损走修理
// （查 IsBroken）> 有待取盐先取盐（查背包
// CapacityFor(SaltItemId) 再回调 TryTakeSalt，满包传
// 0 份、剩余留盘不吞）> 空盘注水（背包 DirtyWater 或
// CleanWater >= WaterPerBatch 时二选一：建议优先用脏水
// 省净水、或弹选择，RemoveItem 原子扣除 WaterPerBatch
// 后回调 TryAddWater(所选水 Id)，返回 false 时把扣除的
// 水全额退回背包；注水前也可先查 CanAddWater 拿中文
// 原因 Toast）。晒制中无可做动作，集成方 Toast 进度/
// 暂停原因（GetStatusText）。未绑定监听时 Interact 返回
// false 无动作（本类不直接碰背包，与织布机/土窑同口径）。
DECLARE_DYNAMIC_MULTICAST_DELEGATE_TwoParams(FOnLDSaltPanInteractRequested, ALDSaltPan*, SaltPan, AActor*, Interactor);
// 注水成功：WaterItemId 为注入的水 Id（DirtyWater/
// CleanWater），WaterCount 为本批注水份数（= WaterPerBatch）
DECLARE_DYNAMIC_MULTICAST_DELEGATE_FourParams(FOnLDSaltPanWaterAdded, ALDSaltPan*, SaltPan, AActor*, Interactor, FName, WaterItemId, int32, WaterCount);
// 一批晒成入成品仓：SaltProduced 为本批入仓盐份数（净水
// 3/脏水 2），ReadySaltCount 为入仓后待取总数。成品仓满
// 暂留盘内时不广播、取盐腾仓入仓那刻才广播。UI/音效提示
// 听这个，不轮询
DECLARE_DYNAMIC_MULTICAST_DELEGATE_ThreeParams(FOnLDSaltPanSaltFinished, ALDSaltPan*, SaltPan, int32, SaltProduced, int32, ReadySaltCount);
// 取盐成功：TakenCount 为实际取走的盐份数
DECLARE_DYNAMIC_MULTICAST_DELEGATE_ThreeParams(FOnLDSaltPanSaltTaken, ALDSaltPan*, SaltPan, AActor*, Interactor, int32, TakenCount);
// 暂停状态翻转（true=雨天/酸雨注入暂停或破损暂停晒制）：
// HUD 小字/提示听这个，不轮询
DECLARE_DYNAMIC_MULTICAST_DELEGATE_TwoParams(FOnLDSaltPanPausedChanged, ALDSaltPan*, SaltPan, bool, bPaused);
// 盘状态整数变化（注水/一批晒成/取盐/满仓暂留）：UI 提示
// 听这个，晒制小数进度不广播防刷屏
DECLARE_DYNAMIC_MULTICAST_DELEGATE_OneParam(FOnLDSaltPanStateChanged, ALDSaltPan*, SaltPan);

// ============================================================================
// 制盐盘（营地设施，晒盐；末世生存对标《明日之后》盐/腌制
// 食物保鲜玩法，只借玩法不抄素材）
// - 定位：盐 Salt（新物品，由主线在物品表登记+图标，本类只
//   引用 Id 字符串 FName("Salt")）是腌制保鲜原料（腌制配方
//   建议 Salt+RawMeat->DriedMeat、Salt+RawFish->DriedFish
//   见 Docs/SaltPan.md，本线不改配方）。制盐盘把水晒成盐：
//   水源二选一——脏水 DirtyWater 便宜易得但出盐少一档，
//   净水 CleanWater 满额出盐（净水本身是生存资源，注净水
//   晒盐是拿饮水换保鲜，取舍交给玩家）。代价是等待、看天、
//   占营地一块地，不是随身秒搓。
// - 单批制（与土窑同口径）：一盘同时只晒一批，晒制中不可
//   追加注水、不可中途取水/退水；一批 WaterPerBatch 2 份水
//   -> 净水 SaltPerCleanBatch 3 份盐 / 脏水 SaltPerDirtyBatch
//   2 份盐（脏水出盐率低一档：杂质多、结晶少），晴天晒制
//   EvaporateSeconds 900 秒（一天 20 分钟口径约 3/4 个昼夜：
//   清晨注水、傍晚收盐；与鞣皮架单张 900 秒同一量级，露天
//   慢加工定位）。成品仓上限 ReadyCapacity 12 份（= 四批
//   净水产出）；仓内余量不足再装一批时不许注水（CanAddWater
//   拒绝并给中文原因），先取盐腾仓——满仓暂停不吞水。晒成
//   那刻若仓被外部注货塞满，盐暂留盘内（进度钳满、水源保
//   留），取盐腾仓后自动入仓，不溢出不吞盐。取盐不必等下
//   一批，晒制中也可取走仓内已有盐。
// - 天气暂停（注入式，本类不自查天气系统）：雨天/酸雨暂停
//   晒制（露天浅盘淋雨等于白晒，与晾晒架/鞣皮架怕雨同口径
//   暂停而非变慢），进度保留、不吞水、雨停自动继续；注水/
//   取盐雨天照常。暂停只认集成注入的 bRainPaused 开关
//   （SetRainPaused 或直接写属性，定时器每拍现读）：集成方
//   查天气系统（普通雨+酸雨任一成立）后注入，本类不依赖
//   天气系统类、关卡无天气系统时默认不暂停照常晒。沙尘暴/
//   雾是否暂停由集成方口径决定（建议不暂停）。
// - 昼夜速率（注入式）：入夜晒制速率减半——集成方按昼夜
//   系统注入 DayNightRateMultiplier（白天 1.0、夜晚 0.5，
//   SetDayNightRateMultiplier），进度推进 = 真实秒 x 倍率，
//   本类不自查昼夜系统。倍率钳 0..2（0 = 完全停滞，集成方
//   特殊时段可用；正常只注入 1.0/0.5 两档）。
// - 破损停产：耐久 <= BrokenHealthFraction（30%，同织布机/
//   土窑破损线口径）时盘体开裂漏水——暂停晒制（进度保留、
//   不吞水）、不许注新水（CanAddWater 拒绝），修理回破损线
//   以上后自动恢复（定时器每拍现查耐久，集成方修理后也可
//   调 RefreshPauseState 立即对齐）。取盐破损时照常（先把
//   成品取走不受盘体状态挡）。修理走建造组件 RepairPiece/
//   RepairActorPiece，本类不另设 Repair 入口防双通道扣料。
// - 手机架构：不开 Tick、无动态光。仅盘内有水且未晒成暂留
//   时跑 5 秒一拍（0.2Hz）定时器，首拍随机错峰；空盘停表
//   零轮询（只有成品待取/满仓暂留也停表，取盐时同步入仓）。
//   暂停期间保持跑表查雨停/修理恢复（bRainPaused 直接写属
//   性也能被下一拍发现）。数值远距照常推进（同织布机口径），
//   距离裁剪只裁视觉刷新（水面/盐面显隐缩放，玩家远于
//   VisualCullDistance 不刷、靠近补刷、交互强刷）。静默降
//   级、不弹窗；默认均衡档新增负载可忽略。
// - 建造接线（待主线集成）：继承 ALDBuildPiece，造价
//   BuildCosts() 木板 Plank x8 + 废铁 Scrap x4 + 石头
//   Stone x6（木板做盘底衬板/木架、废铁做盘沿箍边、石头
//   做配重墩脚；与织布机 8/4/4 同档加工设施、略重于晾晒
//   架）、耐久 SuggestedMaxHealth 180（木架+铁箍，与织布
//   机同档）。主线在建造构件表加 SaltPan 行引用上述静态表、
//   PieceClass 显式指本类 C++ 路径；拆除守卫查 CanDemolish
//   （盘内有盐水或成品盐时拒绝拆除，防拆盘吞物，原因走
//   GetDemolishBlockReason）；ghost 实形布局走
//   GetPlaceholderPartLayouts 共用表。
// - 占位视觉不是白膜：浅盘盘底走继承的 Mesh 组件（深灰褐
//   铁皮染色、非白兜底，蓝图指定正式网格则不覆盖，也保证
//   自建件 HasMesh 为真不被通用占位盒覆盖，同织布机口径）；
//   木架四腿/横档、废铁盘沿、石墩为引擎基础形染色拼装常驻
//   （灰黄低饱和末世色）；盘内水面随水源显隐变色（脏水浑
//   黄褐/净水灰青低饱和）并随进度收缩，盐晶面（暖白，盐面
//   可白）随进度扩张，成品盐堆随成品仓显隐。正式网格不染
//   色（拼装件恒染色，同织布机口径）。
// - 交互命名与主角对齐：主角 ALDPlayerCharacter::Interact()
//   射线命中 HitBox（Visibility 通道）后调本类 Interact，
//   与织布机/土窑同签名同口径；战斗按钮常驻、物品栏布局不
//   受影响，反馈走 Toast Normal 不弹窗。
// ⚠️ 未编译验证（本机无 UE 环境），数值均为骨架值待真机手玩调。
// ============================================================================
UCLASS(Blueprintable)
class LASTDAWN_API ALDSaltPan : public ALDBuildPiece
{
	GENERATED_BODY()
public:
	ALDSaltPan();
	virtual void BeginPlay() override;
	virtual void EndPlay(const EEndPlayReason::Type EndPlayReason) override;

	// 建议建造造价（主线建造表行引用防漂移）：木板做盘底
	// 衬板与木架、废铁做盘沿箍边、石头做配重墩脚；Id 均实查
	// 物品表存在（Plank 木板 / Scrap 废铁 / Stone 石头）
	static TArray<FLDItemAmount> BuildCosts();
	// 建议耐久（与构造 MaxHealth 一致，主线建造表行用）
	static constexpr float SuggestedMaxHealth = 180.f;

	// 占位拼装布局表（浅盘盘底+木架四腿/横档+废铁盘沿+
	// 石墩，Cube 缩放口径）：本体构造期与建造 ghost 实形
	// 预览共用同一张表，预览形状与实放空盘一致不漂移。不含
	// 水面/盐晶面/成品盐堆（空盘无水无盐，预览与实放一致）。
	// 静态表只建一次，ghost 换构件时读表拼池内件、不新建
	// Actor。
	static const TArray<FLDPreviewPartLayout>& GetPlaceholderPartLayouts();

	// 拼装件（木腿/横档/盘沿/石墩，构造期按布局表定形、
	// BeginPlay 挂 Cube 染色；盘底走继承的 Mesh 不在此数组）
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "SaltPan")
	TArray<UStaticMeshComponent*> AssemblyParts;
	// 盘内水面（有水时显示，颜色随水源、面积随进度收缩）
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "SaltPan")
	UStaticMeshComponent* WaterSurfaceMesh = nullptr;
	// 盐晶面（暖白，进度过四分之一后显示并随进度扩张；
	// 盐面可白，盘体非白兜底）
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "SaltPan")
	UStaticMeshComponent* SaltCrustMesh = nullptr;
	// 成品盐堆（盘旁暖白盐堆，成品仓非空时显示）
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "SaltPan")
	UStaticMeshComponent* SaltPileMesh = nullptr;
	// 交互/阻挡盒：Visibility 供 Interact 射线命中、Pawn 防穿盘
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "SaltPan")
	UBoxComponent* HitBox = nullptr;

	// 存档对号标记：关卡预置填唯一值（SaltPan_Camp_01）；
	// 留空则 BeginPlay 按落点坐标派生（自建件口径，见存档注释）
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "SaltPan")
	FName SaltPanId = NAME_None;
	// 交互距离（cm，与主角 InteractRange 350、织布机对齐）
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "SaltPan",
		meta = (ClampMin = "0.0"))
	float InteractRange = 350.f;
	// 视觉刷新裁剪距离（cm）：玩家远于此不刷水面/盐面
	// （晒制照常）
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "SaltPan",
		meta = (ClampMin = "0.0"))
	float VisualCullDistance = 6000.f;
	// 破损阈值（耐久比例）：<= 本值暂停晒制且不许注水
	// （同织布机/土窑 0.3 破损线口径）
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "SaltPan",
		meta = (ClampMin = "0.0", ClampMax = "1.0"))
	float BrokenHealthFraction = 0.3f;

	// 雨天/酸雨暂停注入开关（集成方查天气系统后注入，本类
	// 不自查天气，见类注释）：可直接写本属性（定时器每拍
	// 现读、下一拍生效），也可调 SetRainPaused 立即对齐
	// 暂停缓存与视觉。true 时晒制暂停、进度保留、不吞水。
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "SaltPan|Environment")
	bool bRainPaused = false;
	// 昼夜晒制倍率注入（集成方按昼夜系统注入：白天 1.0、
	// 入夜 0.5 速率减半，本类不自查昼夜，见类注释）；调
	// SetDayNightRateMultiplier 带钳制，直接写属性时推进
	// 侧同样钳 0..2
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "SaltPan|Environment",
		meta = (ClampMin = "0.0", ClampMax = "2.0"))
	float DayNightRateMultiplier = 1.f;

	// 注水/产出物品 Id（DirtyWater/CleanWater 物品表已有；
	// Salt 为新物品，由主线在物品表登记+图标，本类只引用
	// Id 字符串 FName("Salt")）
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "SaltPan|Recipe")
	FName DirtyWaterItemId = TEXT("DirtyWater");
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "SaltPan|Recipe")
	FName CleanWaterItemId = TEXT("CleanWater");
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "SaltPan|Recipe")
	FName SaltItemId = TEXT("Salt");
	// 每批注水份数（脏水/净水二选一，同为 2 份，见类注释）
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "SaltPan|Recipe",
		meta = (ClampMin = "1"))
	int32 WaterPerBatch = 2;
	// 每批净水产盐份数（满额）
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "SaltPan|Recipe",
		meta = (ClampMin = "1"))
	int32 SaltPerCleanBatch = 3;
	// 每批脏水产盐份数（低一档：杂质多结晶少，见类注释）
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "SaltPan|Recipe",
		meta = (ClampMin = "1"))
	int32 SaltPerDirtyBatch = 2;
	// 每批晴天晒制秒数（900 秒约 3/4 个昼夜，见类注释；
	// 雨天暂停、入夜倍率减半时实际墙钟更长）
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "SaltPan|Recipe",
		meta = (ClampMin = "1.0"))
	float EvaporateSeconds = 900.f;
	// 成品仓容量（份）：仓内余量不足装下一批时不许注水
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "SaltPan|Recipe",
		meta = (ClampMin = "1"))
	int32 ReadyCapacity = 12;
	// 晒制检查间隔（秒）：默认 5 秒 = 0.2Hz，手机低频口径
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "SaltPan|Recipe",
		meta = (ClampMin = "1.0"))
	float CheckIntervalSeconds = 5.f;

	UPROPERTY(BlueprintAssignable, Category = "SaltPan")
	FOnLDSaltPanInteractRequested OnSaltPanInteractRequested;
	UPROPERTY(BlueprintAssignable, Category = "SaltPan")
	FOnLDSaltPanWaterAdded OnWaterAdded;
	UPROPERTY(BlueprintAssignable, Category = "SaltPan")
	FOnLDSaltPanSaltFinished OnSaltFinished;
	UPROPERTY(BlueprintAssignable, Category = "SaltPan")
	FOnLDSaltPanSaltTaken OnSaltTaken;
	UPROPERTY(BlueprintAssignable, Category = "SaltPan")
	FOnLDSaltPanPausedChanged OnPausedChanged;
	UPROPERTY(BlueprintAssignable, Category = "SaltPan")
	FOnLDSaltPanStateChanged OnSaltPanStateChanged;

	// 统一交互入口（主角 Interact 射线命中本盘时调用，与
	// 织布机/土窑同签名；Interactor 传空按玩家 Pawn 算距离）。
	// 距离内且有监听时广播 OnSaltPanInteractRequested 返回
	// true（集成方按修理/取盐/注水优先级分发，见委托注释）；
	// 超距/无监听返回 false 无动作，状态看 GetStatusText。
	UFUNCTION(BlueprintCallable, Category = "SaltPan|Interact")
	bool Interact(AActor* Interactor);
	// HUD 状态行（中文，与集成方分发优先级一致：破损修理 >
	// 取盐 > 满仓暂留 > 雨天暂停 > 晒制中 > 注水）；文案暂为
	// 中文直写，未接本地化表
	UFUNCTION(BlueprintPure, Category = "SaltPan|Interact")
	FText GetStatusText() const;
	// HUD 交互提示（与 GetStatusText 同文案，方便主角按
	// 既有建造件 GetInteractPrompt 命名统一调用）
	UFUNCTION(BlueprintPure, Category = "SaltPan|Interact")
	FText GetInteractPrompt() const { return GetStatusText(); }

	// 注水预检：空盘、未破损、成品仓装得下本批产盐才为
	// true；WaterItemId 须为 DirtyWaterItemId 或
	// CleanWaterItemId 之一。OutReason 恒填中文原因（可注水
	// 时为空串）供 Toast 直用。不查背包水量（集成方查
	// CountItem(WaterItemId) >= WaterPerBatch）。雨天可注水
	// （注后暂停等雨停），预检不挡雨天。
	UFUNCTION(BlueprintCallable, Category = "SaltPan")
	bool CanAddWater(FName WaterItemId, FString& OutReason) const;
	// 注水：注入一批（WaterPerBatch 份 WaterItemId 的水）
	// 开始晒制，返回是否成功。本函数不扣背包，集成方先查
	// 水量、RemoveItem 原子扣除后调用，返回 false 时把扣除
	// 的水全额退回背包（预检过 CanAddWater 后正常不会失败，
	// 防竞态兜底）。成功注水标脏合并自动存。
	UFUNCTION(BlueprintCallable, Category = "SaltPan")
	bool TryAddWater(FName WaterItemId, AActor* Interactor = nullptr);
	// 取盐：实际取走 min(成品仓, MaxUnits) 份盐并从仓内扣
	// 除，返回实际取走份数（仓空/MaxUnits<=0 返回 0，满包
	// 时集成方传 CapacityFor(SaltItemId) 结果 0 即不吞货、
	// 剩余留盘）。本函数不入包，集成方拿到返回值后
	// AddItem(SaltItemId, 返回值)；万一入包仍有剩余，把剩
	// 余经 AddReadySalt 退回成品仓。晒制中/破损/雨天也可
	// 取；取盐腾仓后满仓暂留的盐自动入仓。成功取走标脏。
	UFUNCTION(BlueprintCallable, Category = "SaltPan")
	int32 TryTakeSalt(int32 MaxUnits, AActor* Interactor = nullptr);
	// 往成品仓加盐（入包剩余退回/调试注货）：钳到成品仓
	// 容量，返回实际加入份数
	UFUNCTION(BlueprintCallable, Category = "SaltPan")
	int32 AddReadySalt(int32 Units);
	// 快进模拟若干真实秒（按检查间隔分步，昼夜倍率照常
	// 生效）：离线结算/调试/自动化验证用。bIgnorePauses=
	// false 时按当前雨天注入/破损状态暂停（与定时器口径
	// 一致）；true 时假定晴天完好推进（倍率仍生效，想纯
	// 晴天白天口径先 SetDayNightRateMultiplier(1)）。
	UFUNCTION(BlueprintCallable, Category = "SaltPan")
	void SimulateSeconds(float Seconds, bool bIgnorePauses = false);
	// 立即重查暂停状态（雨天注入+破损）并刷视觉：集成方
	// 修理/造成耐久变化后调用可即时恢复/暂停，不必等下一
	// 拍；不调也行，定时器每拍现查。返回当前是否暂停。
	UFUNCTION(BlueprintCallable, Category = "SaltPan")
	bool RefreshPauseState();

	// 环境注入（集成方调用，见类注释）：雨天/酸雨暂停开关
	// 立即对齐暂停缓存/定时器/视觉，状态翻转广播
	// OnPausedChanged。直接写 bRainPaused 属性亦可（下一拍
	// 生效），本函数是立即生效版。
	UFUNCTION(BlueprintCallable, Category = "SaltPan|Environment")
	void SetRainPaused(bool bPaused);
	// 环境注入：昼夜晒制倍率（白天 1.0/入夜 0.5），钳 0..2
	UFUNCTION(BlueprintCallable, Category = "SaltPan|Environment")
	void SetDayNightRateMultiplier(float Multiplier);

	UFUNCTION(BlueprintPure, Category = "SaltPan")
	ELDSaltPanWaterSource GetWaterSource() const { return WaterSource; }
	// 盘内是否有盐水在晒（含晒成满仓暂留）
	UFUNCTION(BlueprintPure, Category = "SaltPan")
	bool HasWater() const
	{
		return WaterSource != ELDSaltPanWaterSource::None;
	}
	// 本批晒制进度秒数（空盘恒 0；=EvaporateSeconds 且有水
	// = 晒成满仓暂留）
	UFUNCTION(BlueprintPure, Category = "SaltPan")
	float GetProgressSeconds() const
	{
		return HasWater() ? FMath::Max(ProgressSeconds, 0.f) : 0.f;
	}
	// 本批晒制剩余秒数（晴天白天口径的进度秒数差；实际
	// 墙钟受雨天暂停/昼夜倍率影响，空盘恒 0）
	UFUNCTION(BlueprintPure, Category = "SaltPan")
	float GetRemainingSeconds() const
	{
		return HasWater()
			? FMath::Max(FMath::Max(EvaporateSeconds, 1.f)
				- ProgressSeconds, 0.f)
			: 0.f;
	}
	// 本批晒制进度 0..1（空盘返回 0）
	UFUNCTION(BlueprintPure, Category = "SaltPan")
	float GetProgress01() const;
	// 本批预计产盐份数（净水 3/脏水 2，空盘 0；集成方注水
	// 前提示/满仓预检用）
	UFUNCTION(BlueprintPure, Category = "SaltPan")
	int32 GetExpectedSaltYield() const;
	// 是否已晒成但成品仓满暂留盘内（取盐腾仓后自动入仓）
	UFUNCTION(BlueprintPure, Category = "SaltPan")
	bool IsFinishedPending() const
	{
		return HasWater()
			&& ProgressSeconds >= FMath::Max(EvaporateSeconds, 1.f);
	}
	// 成品仓盐待取份数
	UFUNCTION(BlueprintPure, Category = "SaltPan")
	int32 GetReadySaltCount() const { return ReadySaltCount; }
	// 成品仓还能再装几份（集成方注水前判定/提示用）
	UFUNCTION(BlueprintPure, Category = "SaltPan")
	int32 GetFreeReadyCapacity() const
	{
		return FMath::Max(FMath::Max(ReadyCapacity, 1) - ReadySaltCount, 0);
	}
	// 盘体是否破损（耐久 <= 破损线；现查耐久，修理后即恢复）
	UFUNCTION(BlueprintPure, Category = "SaltPan")
	bool IsBroken() const;
	// 是否正被雨天/酸雨注入暂停（现读 bRainPaused 注入开关）
	UFUNCTION(BlueprintPure, Category = "SaltPan")
	bool IsRainPaused() const { return bRainPaused; }
	// 是否暂停晒制（雨天注入或破损任一成立；满仓暂留是已
	// 晒成待入仓、不算暂停，查 IsFinishedPending）
	UFUNCTION(BlueprintPure, Category = "SaltPan")
	bool IsPaused() const { return bRainPaused || IsBroken(); }
	// 当前昼夜晒制倍率（钳后值，白天 1.0/入夜 0.5）
	UFUNCTION(BlueprintPure, Category = "SaltPan")
	float GetDayNightRateMultiplier() const
	{
		return FMath::Clamp(DayNightRateMultiplier, 0.f, 2.f);
	}
	// 拆除守卫：空盘且成品仓空才可拆（建造组件
	// CanDemolishPiece 查，盘内有盐水或成品盐拒绝拆除防
	// 拆盘吞物）
	UFUNCTION(BlueprintPure, Category = "SaltPan")
	bool CanDemolish() const
	{
		return !HasWater() && ReadySaltCount <= 0;
	}
	// 拆除被拒中文原因（可拆时为空串，集成方 Toast 直用，
	// 同土窑 GetDemolishBlockReason 口径）
	UFUNCTION(BlueprintPure, Category = "SaltPan")
	FString GetDemolishBlockReason() const;

	// 存档字段 Setter（供集成方逐字段恢复/调试，与
	// ImportState 整包恢复二选一）：均钳合法范围、刷新定时
	// 器与视觉，不广播注水/取盐事件、不标脏。SetWaterSource
	// (None) 清进度；SetProgressSeconds 在空盘时强制归 0；
	// 位置/朝向/耐久走 Actor 与建造件既有字段（GetActor
	// Location/Rotation、Health），整包口径见 ExportState。
	UFUNCTION(BlueprintCallable, Category = "SaltPan|Save")
	void SetWaterSource(ELDSaltPanWaterSource Source);
	UFUNCTION(BlueprintCallable, Category = "SaltPan|Save")
	void SetProgressSeconds(float Seconds);
	UFUNCTION(BlueprintCallable, Category = "SaltPan|Save")
	void SetReadySaltCount(int32 Count);

	// 存档导出/导入（结构与未接入说明见 FLDSaltPanSaveData
	// 注释）。ImportState 不广播注水/取盐/状态事件，只恢复
	// 水源/进度/成品/耐久+重启定时器+刷视觉；SaltPanId 以
	// 本盘配置/派生为准不被存档覆盖，Location/Rotation 不
	// 传送（落点以建造重生/关卡为准，只校验偏差记日志）。
	// 须在 BeginPlay 之后调用（占位视觉在 BeginPlay 落地）；
	// 雨天/昼夜注入态不入档，导入后由集成方重新注入。
	FLDSaltPanSaveData ExportState() const;
	void ImportState(const FLDSaltPanSaveData& Data);

private:
	// 刷新暂停缓存（雨天注入现读 + 破损现查），合并暂停
	// 状态翻转时按 bBroadcast 广播 OnPausedChanged。返回
	// 当前是否暂停
	bool RefreshPausedCache(bool bBroadcast);
	// 把晒成暂留的盐入成品仓（仓装得下整批才入）：入仓成
	// 功清盘并按 bBroadcast 广播 OnSaltFinished/状态变化，
	// 返回入仓份数（未晒成/仓满返回 0 不吞盐）
	int32 CollectFinishedToReady(bool bBroadcast);

	// 晒制定时器一拍：刷新暂停状态、推进 StepEvaporation
	// 并按距离裁剪刷视觉；空盘/满仓暂留即停表（零轮询）
	void EvaporationCheck();
	// 推进 DeltaSeconds 真实秒的晒制（定时器与
	// SimulateSeconds 共用，保证两条路径口径一致）：进度
	// 增量 = DeltaSeconds x 昼夜倍率；bPaused 时不推进；
	// 一批晒成入成品仓并广播、不标脏（见存档注释）
	void StepEvaporation(float DeltaSeconds, bool bPaused);
	// 按盘内状态启停 5 秒定时器（空盘/满仓暂留零轮询；
	// 暂停期间保持跑表查雨停/修理恢复）
	void RefreshTimer();
	// 占位拼装落地：未指定正式网格的组件挂引擎 Cube 并染色
	//（BeginPlay 一次；盘底 Mesh 正式网格不动）
	void EnsurePlaceholderVisuals();
	// 按水源/进度/成品仓/破损状态刷水面盐面显隐缩放颜色+
	// 成品盐堆显隐（交互/存取/近距定时器调用）
	void RefreshVisual();
	// 占位色写入（动态材质实例 Color/BaseColor/Tint 同名
	// 参数，与织布机占位色同口径；无 MID 时静默）
	void ApplyPlaceholderTint(UMaterialInstanceDynamic*& Mid,
		UStaticMeshComponent* MeshComp, const FLinearColor& Color);

	ELDSaltPanWaterSource WaterSource = ELDSaltPanWaterSource::None;
	float ProgressSeconds = 0.f;
	int32 ReadySaltCount = 0;
	// 合并暂停状态缓存（雨天注入或破损），翻转判定用
	bool bPausedCached = false;
	// 满仓暂留已广播过状态变化（防每拍重复广播；入仓/注水
	// 时清零）
	bool bPendingNotified = false;
	// 占位动态材质（仅占位件创建；UPROPERTY 防 GC）。拼装件
	// 数组与布局表同序对应（盘底 Mesh/水面/盐晶面/盐堆各一份）
	UPROPERTY(Transient)
	UMaterialInstanceDynamic* BaseTintMaterial = nullptr;
	UPROPERTY(Transient)
	TArray<UMaterialInstanceDynamic*> AssemblyTintMaterials;
	UPROPERTY(Transient)
	UMaterialInstanceDynamic* WaterTintMaterial = nullptr;
	UPROPERTY(Transient)
	UMaterialInstanceDynamic* CrustTintMaterial = nullptr;
	UPROPERTY(Transient)
	UMaterialInstanceDynamic* PileTintMaterial = nullptr;

	FTimerHandle EvaporationTimer;
};

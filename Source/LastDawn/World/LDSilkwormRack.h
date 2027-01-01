#pragma once
#include "CoreMinimal.h"
#include "LDBuildPiece.h" // FLDPreviewPartLayout（占位拼装/ghost 共用布局表）
#include "Systems/LDItemTypes.h" // FLDItemAmount（建造造价）
#include "Systems/LDSeasonComponent.h" // ELDSeason（季节倍率口径）
#include "TimerManager.h"
#include "LDSilkwormRack.generated.h"

class UBoxComponent;
class UStaticMeshComponent;
class UMaterialInstanceDynamic;
class ALDSilkwormRack;

// 蚕架停产原因（HUD 提示/调试查询；优先级即判定顺序：
// 空架 > 破损 > 冬季休眠 > 酸雨 > 寒潮 > 蚕丝仓满。
// 多个原因叠加只报最靠前的一个，提示不刷屏，同蜂箱口径）
UENUM(BlueprintType)
enum class ELDSilkwormPauseReason : uint8
{
	None,        // 结茧推进中
	Empty,       // 空架（无蚕层），等投饲料
	Broken,      // 破损（耐久 <=30%），修理后恢复
	Winter,      // 冬季蚕卵休眠，停产不死亡
	AcidRain,    // 酸雨中暂停（蚕忌酸雾/湿叶）
	ColdSnap,    // 寒潮中暂停（蚕忌骤冷）
	StorageFull  // 蚕丝仓已满，结成的茧暂留蚕层等取丝腾位
};

// 蚕架单层存档（纯数据，无 UObject 引用）：
// bOccupied=false 为空层（RemainingSeconds 忽略，导出恒 0）；
// 占用时 RemainingSeconds 0 = 已结茧但蚕丝仓满/装不下整批
// 暂留本层，>0 = 结茧剩余等效秒（ImportState 按当前层数钳、
// 脏值钳到合法范围，同织布机织位口径）。
USTRUCT(BlueprintType)
struct LASTDAWN_API FLDSilkwormLayerSaveData
{
	GENERATED_BODY()
	UPROPERTY() bool bOccupied = false;
	UPROPERTY() float RemainingSeconds = 0.f;
};

// 蚕架存档（纯数据，与 FLDLoomSaveData / FLDBeehiveSaveData
// 同口径）。⚠️ 尚未接入存档：主线集成时并入下一存档版，
// 在 FLDWorldSaveData 加 TArray<FLDSilkwormRackSaveData>
// SilkwormRacks 并升存档版本，ULDSaveSubsystem 收集侧全图
// 按 RackId 去重 ExportState、恢复侧仅当 LoadedSaveVersion
// >= 该版且数组非空才按 RackId 对号 ImportState（旧档整段
// 跳过、蚕架保持关卡初始空架，不拿默认值覆盖活状态），
// 恢复在建造组件 ImportFromSave 之后（自建架按建造记录同
// 坐标重生、派生同一 RackId）。空架同样入档，防预置架
// 初始内容读档刷回。
// RackId 唯一标记：关卡预置填 SilkwormRack_Camp_01；玩家
// 自建件 BeginPlay 按落点派生 SilkwormRack_Built_<X>_<Y>
//（同织布机/蜂箱口径，同落点叠放撞 Id 只捕获第一台）。
// Location/Rotation/Health 与建造记录重叠仍登记：关卡预置
// 架无建造记录靠它恢复耐久（ImportState 不传送、只校验落点
// 偏差并钳 Health，同织布机口径）；自建架同刻导出一致。
// 结茧进度推进不标脏（5 秒一拍，标脏会让自动存周期写盘，
// 同织布机口径），靠下一次存档捕获当刻值；投料/取丝动了
// 背包、由各自路径标脏。离线结茧不结算：存剩余秒数本身，
// 读档后从原值继续（同织布机/蜂箱口径；若要离线结算读档后
// 调 SimulateSeconds(离线秒数)，但季节/天气按当刻状态算，
// 不回溯离线期间的季节变化）。调参不进存档。
USTRUCT(BlueprintType)
struct LASTDAWN_API FLDSilkwormRackSaveData
{
	GENERATED_BODY()
	UPROPERTY() FName RackId = NAME_None;
	UPROPERTY() FVector Location = FVector::ZeroVector;
	UPROPERTY() FRotator Rotation = FRotator::ZeroRotator;
	// -1 = 未记录（ImportState 不覆盖当前耐久）
	UPROPERTY() float Health = -1.f;
	// 各蚕层（长度应 = MaxLayers，ImportState 按当前层数钳；
	// 占用层数即蚕量，结茧进度见各层 RemainingSeconds）
	UPROPERTY() TArray<FLDSilkwormLayerSaveData> Layers;
	// 蚕丝仓待取件数
	UPROPERTY() int32 StoredSilkCount = 0;
};

// 蚕架饲料种类（投料优先级：桑叶 > 纤维，见
// Docs/MulberryLeaf.md）：桑叶每层 MulberryFeedPerLayer
//（2）片、结茧周期 xMulberryCycleMultiplier（0.8）；
// 无桑叶退回纤维 FeedPerLayer（4）份、标准周期。
UENUM(BlueprintType)
enum class ELDSilkwormFeedKind : uint8
{
	Fiber,        // 纤维（退路饲料）
	MulberryLeaf  // 桑叶（优先饲料，用量少、结茧快）
};

// 交互请求：玩家在距离内交互时广播，集成方（主角交互
// 分发）按状态分发单一交互键：仓内有蚕丝先取丝（查背包
// CapacityFor(SilkItemId) 再回调 TryTakeSilk，满包传 0 件、
// 剩余留架不吞）；其余投饲料（优先桑叶：背包桑叶 >=
// MulberryFeedPerLayer 扣桑叶回调 TryLoadFeedKind(MulberryLeaf)，
// 否则纤维 >= FeedPerLayer 扣纤维回调 TryLoadFeedKind(Fiber)；
// 返回 false 把所扣饲料全额退回不吞料；想一次投满多层就
// 循环扣+投，任一轮失败退回该轮）。
// 破损时集成方应优先走修理分发（查 IsBroken）。未绑定监听
// 时 Interact 返回 false 无动作（本类不直接碰背包，与织布机
// 同口径）。
DECLARE_DYNAMIC_MULTICAST_DELEGATE_TwoParams(FOnLDSilkwormRackInteractRequested, ALDSilkwormRack*, Rack, AActor*, Interactor);
// 投饲料成功（一层）：FeedCount 为本层投的饲料数，OccupiedLayers 为投后占用层数
DECLARE_DYNAMIC_MULTICAST_DELEGATE_FourParams(FOnLDSilkwormFeedLoaded, ALDSilkwormRack*, Rack, AActor*, Interactor, int32, FeedCount, int32, OccupiedLayers);
// 取丝成功：TakenCount 为实际取走的蚕丝数
DECLARE_DYNAMIC_MULTICAST_DELEGATE_ThreeParams(FOnLDSilkwormSilkTaken, ALDSilkwormRack*, Rack, AActor*, Interactor, int32, TakenCount);
// 一层结茧完成（蚕丝进仓，或仓满暂留本层，见类注释）：UI/音效提示听这个，不轮询
DECLARE_DYNAMIC_MULTICAST_DELEGATE_TwoParams(FOnLDSilkwormCocoonFinished, ALDSilkwormRack*, Rack, int32, LayerIndex);
// 架状态整数变化（投料/取丝/一层结茧/停产原因翻转）：UI 提示听这个，结茧小数进度不广播防刷屏
DECLARE_DYNAMIC_MULTICAST_DELEGATE_OneParam(FOnLDSilkwormRackStateChanged, ALDSilkwormRack*, Rack);

// ============================================================================
// 蚕架（营地设施，养蚕缫丝线；末世自给自足的高级纺织原料，
// 对标《明日之后》养殖/纺织玩法，只借玩法不抄素材）
// - 玩法闭环：建造四层蚕架 -> 投饲料上层（蚕卵随饲料入架，
//   一层一批）-> 按季节倍率结茧 -> 蚕丝进仓 -> 玩家交互取丝
//   入包。蚕不会饿死/冻死：冬季蚕卵休眠停产、春来自动恢复
//   （同蜂箱「长期资产，不做饿死惩罚」口径），酸雨/寒潮暂停
//   进度保留。
// - 饲料口径（2027-01-02 桑叶线，Docs/MulberryLeaf.md）：
//   桑叶 MulberryLeaf 已登记物品表，投料优先吃桑叶（每层
//   2 片、结茧周期 x0.8 即春夏约 720 秒），无桑叶退回
//   纤维 Fiber（每层 4 份、900 秒）。加成选结茧更快而非
//   产丝+1：周期缩短在投料时直接写进该层 RemainingSeconds，
//   该字段已在存档结构内（FLDSilkwormLayerSaveData），
//   饲料种类不另设字段、不升存档版本，读档后加成不丢；
//   产丝+1 需逐层饲料标记持久化，故不选。
// - 产出物品待主线登记：SilkThread 蚕丝（材料类、堆叠 20，
//   集成数值见 Docs/SilkwormRack.md），本类只引用 Id 字符串；
//   图标待主线生成。下游建议丝绸 SilkCloth 配方见文档，
//   本线不改织布机/配方文件。
// - 转化口径：4 层并行（与织布机 4 织位同口径，投上的层同时
//   结茧），每层投 FeedPerLayer（4）饲料，CocoonCycleSeconds
//   （900 等效秒）结茧一批产 SilkPerBatch（2）蚕丝。蚕丝仓
//   上限 StoredSilkCapacity（8 = 一满架四层产出）；仓满（或
//   剩余仓位装不下整批 2 件）时结成的茧暂留本层（剩余秒数钳
//   0、占层不释放），取丝腾位后自动入仓，不溢出不吞料、
//   不拆批。
// - 季节倍率读主角 ULDSeasonComponent::GetCurrentSeason()
//   真实接口（同蜂箱口径）：春 1.0、夏 1.0（春夏正常，约
//   15 分钟/批）、秋 0.5（半速，约 30 分钟）、冬 0（蚕卵
//   休眠停产不死亡，不设配置防误开）。进度按等效秒累计：
//   剩余秒数每真实秒减季节倍率点。
// - 环境暂停（进度保留不吞、恢复自动继续）：酸雨进行中
//   （主角 ULDAcidRainComponent::IsAcidRaining）/ 寒潮进行中
//   （ULDColdSnapComponent::IsColdSnapActive）。普通雨不暂停
//   （蚕架有顶框遮蔽、非露天风干，与织布机同理；本类不查天气
//   系统）。找不到主角/组件时按无暂停/春季倍率 1.0 处理
//   （不因缺单例锁死设施，同蜂箱口径）。投料/取丝在暂停期
//   照常（冬季投的层休眠等春）。
// - 破损暂停：耐久 <= BrokenHealthFraction（30%，同织布机/
//   奶酪压制架破损线口径）时架体松散、暂停结茧（进度保留、
//   物品不丢），修理回破损线以上后自动恢复（定时器每拍现查
//   耐久，集成方修理后也可调 RefreshPauseState 立即对齐）。
//   投料/取丝破损时照常。
// - 手机架构：不开 Tick。仅架上有占用层时跑 5 秒一拍
//   （0.2Hz）定时器，首拍随机错峰；空架停表零轮询（只有
//   蚕丝待取也停表）。数值远距照常推进（同织布机/蜂箱口径），
//   距离裁剪只裁视觉刷新（层垫显隐/颜色，玩家远于
//   VisualCullDistance 不刷、靠近补刷、交互强刷）。无蚕实体/
//   粒子/AI（蚕是数值状态），静默降级不弹窗；默认均衡档
//   新增负载可忽略。
// - 建造接线（待主线集成，精确代码见 Docs/SilkwormRack.md）：
//   继承 ALDBuildPiece，造价 BuildCosts() 木板 Plank x6 +
//   纤维 Fiber x6 + 木材 Wood x4（木板做四层托盘、纤维编
//   层垫/绑扎、原木做立柱）、耐久 SuggestedMaxHealth 160
//   （四层木架，与发酵桶同档、高于蜂箱 140）。主线在建造
//   构件表加 SilkwormRack 行引用上述静态表、PieceClass 显式
//   指本类 C++ 路径；拆除守卫查 CanDemolish（有蚕层或蚕丝仓
//   非空拒绝拆除，防拆架吞蚕吞丝）；ghost 实形布局走
//   GetPlaceholderPartLayouts 共用表。
// - 占位视觉不是白膜：底托盘走继承的 Mesh 组件（木色染色，
//   蓝图指定正式网格则不覆盖，也保证自建件 HasMesh 为真不被
//   通用占位盒覆盖，同织布机口径）；四立柱/上三层托盘/顶框
//   为引擎基础形染色拼装常驻（灰黄低饱和末世色），4 层层垫
//   随蚕层占用显隐——占用层数与可见层垫数一一对应（结茧中
//   饲料灰绿/已结茧茧白/冬季休眠灰蓝/破损灰褐），蚕丝堆随
//   蚕丝仓显隐。正式网格不染色（拼装件恒染色，同织布机口径）。
// - 交互命名与主角对齐：主角 ALDPlayerCharacter::Interact()
//   射线命中 HitBox（Visibility 通道）后调本类 Interact，
//   与织布机/蜂箱同签名同口径；HitBox 同时挡 Pawn 防穿架。
//   战斗按钮常驻、物品栏布局不受影响，反馈走 Toast Normal
//   不弹窗。
// ⚠️ 未编译验证（本机无 UE 环境），数值均为骨架值待真机手玩调。
// ============================================================================
UCLASS(Blueprintable)
class LASTDAWN_API ALDSilkwormRack : public ALDBuildPiece
{
	GENERATED_BODY()
public:
	ALDSilkwormRack();
	virtual void BeginPlay() override;
	virtual void EndPlay(const EEndPlayReason::Type EndPlayReason) override;

	// 建议建造造价（主线建造表行引用防漂移）：木板做四层
	// 托盘、纤维编层垫绑扎、原木做立柱；Id 均实查物品表
	// 存在（Plank 木板 / Fiber 纤维 / Wood 木材）
	static TArray<FLDItemAmount> BuildCosts();
	// 建议耐久（与构造 MaxHealth 一致，主线建造表行用）
	static constexpr float SuggestedMaxHealth = 160.f;

	// 占位拼装布局表（四立柱+四层托盘+顶框四梁，Cube 缩放
	// 口径，共 12 件）：本体构造期与建造 ghost 实形预览共用
	// 同一张表，预览形状与实放空架一致不漂移。不含层垫/
	// 蚕丝堆（空架无蚕无丝，预览与实放一致）。静态表只建
	// 一次，ghost 换构件时读表拼池内件、不新建 Actor。
	static const TArray<FLDPreviewPartLayout>& GetPlaceholderPartLayouts();

	// 拼装件（立柱/上三层托盘/顶框，构造期按布局表定形、
	// BeginPlay 挂 Cube 染色；底托盘走继承的 Mesh 组件
	// 不在此数组）
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "SilkwormRack")
	TArray<UStaticMeshComponent*> AssemblyParts;
	// 4 层层垫（下标 = 蚕层号，空层隐藏；颜色随结茧/结成/
	// 休眠/破损变，见 RefreshVisual）
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "SilkwormRack")
	TArray<UStaticMeshComponent*> LayerMatMeshes;
	// 蚕丝堆（架前茧白小堆，蚕丝仓非空时显示）
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "SilkwormRack")
	UStaticMeshComponent* SilkPileMesh = nullptr;
	// 交互/阻挡盒：Visibility 供 Interact 射线命中、Pawn 防穿架
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "SilkwormRack")
	UBoxComponent* HitBox = nullptr;

	// 存档对号标记：关卡预置填唯一值（SilkwormRack_Camp_01）；
	// 留空则 BeginPlay 按落点坐标派生（自建件口径，见存档注释）
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "SilkwormRack")
	FName RackId = NAME_None;
	// 交互距离（cm，与主角 InteractRange 350、织布机对齐）
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "SilkwormRack",
		meta = (ClampMin = "0.0"))
	float InteractRange = 350.f;
	// 视觉刷新裁剪距离（cm）：玩家远于此不刷层垫（结茧照常）
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "SilkwormRack",
		meta = (ClampMin = "0.0"))
	float VisualCullDistance = 6000.f;

	// 蚕层数（并行结茧层；改此值须同步 LayerMatMeshes
	// 构造数，构造固定建 4 层垫，超出部分无层垫视觉但数值照常）
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "SilkwormRack|Recipe",
		meta = (ClampMin = "1"))
	int32 MaxLayers = 4;
	// 每层投纤维数（退路饲料，4 Fiber 养一批蚕，见类注释
	// 饲料口径；桑叶优先见 MulberryFeedPerLayer）
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "SilkwormRack|Recipe",
		meta = (ClampMin = "1"))
	int32 FeedPerLayer = 4;
	// 每层投桑叶数（优先饲料，2 片养一批蚕，少于纤维 4 份）
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "SilkwormRack|Recipe",
		meta = (ClampMin = "1"))
	int32 MulberryFeedPerLayer = 2;
	// 桑叶层结茧周期倍率（0.8 = 春夏约 720 秒，快 20%；
	// 投料时乘进该层 RemainingSeconds 落存档既有字段，
	// 不另存饲料种类，见类注释）
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "SilkwormRack|Recipe",
		meta = (ClampMin = "0.1", ClampMax = "1.0"))
	float MulberryCycleMultiplier = 0.8f;
	// 每批结茧等效秒（900 秒春夏约 15 分钟，见类注释）
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "SilkwormRack|Recipe",
		meta = (ClampMin = "1.0"))
	float CocoonCycleSeconds = 900.f;
	// 每批产蚕丝件数
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "SilkwormRack|Recipe",
		meta = (ClampMin = "1"))
	int32 SilkPerBatch = 2;
	// 蚕丝仓容量（件）：8 = 一满架产出；满仓时结成茧暂留
	// 蚕层（见类注释）。须 >= SilkPerBatch，否则整批永不入仓
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "SilkwormRack|Recipe",
		meta = (ClampMin = "1"))
	int32 StoredSilkCapacity = 8;
	// 结茧检查间隔（秒）：默认 5 秒 = 0.2Hz，手机低频口径
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "SilkwormRack|Recipe",
		meta = (ClampMin = "1.0"))
	float CheckIntervalSeconds = 5.f;
	// 破损阈值（耐久比例）：<= 本值暂停结茧、交互走修理
	// 分发（同织布机 0.3 破损线口径）
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "SilkwormRack",
		meta = (ClampMin = "0.0", ClampMax = "1.0"))
	float BrokenHealthFraction = 0.3f;
	// 饲料/产出物品 Id（Fiber 纤维退路饲料、MulberryLeaf
	// 桑叶优先饲料、SilkThread 蚕丝产出，均已登记物品表，
	// 本类只引用 Id 字符串）
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "SilkwormRack|Recipe")
	FName FeedItemId = TEXT("Fiber");
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "SilkwormRack|Recipe")
	FName MulberryFeedItemId = TEXT("MulberryLeaf");
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "SilkwormRack|Recipe")
	FName SilkItemId = TEXT("SilkThread");

	// 季节结茧倍率（冬季恒 0 蚕卵休眠，不设配置防误开）：
	// 春 1.0 / 夏 1.0 / 秋 0.5，推导见 Docs/SilkwormRack.md
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "SilkwormRack|Season",
		meta = (ClampMin = "0.0"))
	float SpringRateMultiplier = 1.f;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "SilkwormRack|Season",
		meta = (ClampMin = "0.0"))
	float SummerRateMultiplier = 1.f;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "SilkwormRack|Season",
		meta = (ClampMin = "0.0"))
	float AutumnRateMultiplier = 0.5f;

	UPROPERTY(BlueprintAssignable, Category = "SilkwormRack")
	FOnLDSilkwormRackInteractRequested OnSilkwormRackInteractRequested;
	UPROPERTY(BlueprintAssignable, Category = "SilkwormRack")
	FOnLDSilkwormFeedLoaded OnFeedLoaded;
	UPROPERTY(BlueprintAssignable, Category = "SilkwormRack")
	FOnLDSilkwormSilkTaken OnSilkTaken;
	UPROPERTY(BlueprintAssignable, Category = "SilkwormRack")
	FOnLDSilkwormCocoonFinished OnCocoonFinished;
	UPROPERTY(BlueprintAssignable, Category = "SilkwormRack")
	FOnLDSilkwormRackStateChanged OnSilkwormRackStateChanged;

	// 统一交互入口（主角 Interact 射线命中本架时调用，与
	// 织布机同签名；Interactor 传空按玩家 Pawn 算距离）。
	// 距离内且有监听时广播 OnSilkwormRackInteractRequested
	// 返回 true（集成方按修理/取丝/投饲料优先级分发，见委托
	// 注释）；超距/无监听返回 false 无动作，状态看
	// GetStatusText。
	UFUNCTION(BlueprintCallable, Category = "SilkwormRack|Interact")
	bool Interact(AActor* Interactor);
	// HUD 状态行（中文，与集成方分发优先级一致：破损修理 >
	// 取丝 > 冬季休眠/酸雨/寒潮暂停 > 蚕丝仓满 > 投饲料 >
	// 结茧中）；文案暂为中文直写，未接本地化表
	UFUNCTION(BlueprintPure, Category = "SilkwormRack|Interact")
	FText GetStatusText() const;
	// HUD 交互提示（与 GetStatusText 同文案，方便主角按
	// 既有建造件 GetInteractPrompt 命名统一调用）
	UFUNCTION(BlueprintPure, Category = "SilkwormRack|Interact")
	FText GetInteractPrompt() const { return GetStatusText(); }

	// 某饲料每层用量（集成方扣包/提示共用同一口径防漂移）：
	// 桑叶 MulberryFeedPerLayer、纤维 FeedPerLayer，均钳 >=1
	UFUNCTION(BlueprintPure, Category = "SilkwormRack")
	int32 GetFeedCostPerLayer(ELDSilkwormFeedKind Kind) const
	{
		return FMath::Max(Kind == ELDSilkwormFeedKind::MulberryLeaf
			? MulberryFeedPerLayer : FeedPerLayer, 1);
	}
	// 某饲料物品 Id（集成方查包/扣包/退包共用）
	UFUNCTION(BlueprintPure, Category = "SilkwormRack")
	FName GetFeedItemId(ELDSilkwormFeedKind Kind) const
	{
		return Kind == ELDSilkwormFeedKind::MulberryLeaf
			? MulberryFeedItemId : FeedItemId;
	}
	// 投饲料（一层，按种类）：有空层时投上并启动定时器
	// 返回 true；满架返回 false 不改状态。桑叶层结茧剩余
	// 秒数 = CocoonCycleSeconds x MulberryCycleMultiplier
	//（加成写进既有 RemainingSeconds，不另存饲料种类）；
	// 纤维层为标准周期。本函数不扣背包，集成方按
	// GetFeedItemId/GetFeedCostPerLayer 查数、扣包后调用，
	// 调用失败把所扣饲料全额退回背包不吞料（同织布机
	// TryLoadFiber 口径）。投料优先级（桑叶 > 纤维）由
	// 集成方按背包存量选 Kind，本类不碰背包。冬季/酸雨/
	// 寒潮/破损可投（投上休眠/等恢复）。成功投料标脏
	// 合并自动存；OnFeedLoaded 的 FeedCount 为本层实际
	// 用量（桑叶 2 / 纤维 4）。
	UFUNCTION(BlueprintCallable, Category = "SilkwormRack")
	bool TryLoadFeedKind(AActor* Interactor, ELDSilkwormFeedKind Kind);
	// 投纤维饲料（一层，兼容旧调用）：等价
	// TryLoadFeedKind(Interactor, Fiber)
	UFUNCTION(BlueprintCallable, Category = "SilkwormRack")
	bool TryLoadFeed(AActor* Interactor);
	// 取丝：实际取走 min(蚕丝仓, MaxUnits) 件蚕丝并从仓内
	// 扣除，返回取走件数（仓空/MaxUnits<=0 返回 0，满包时
	// 集成方传 CapacityFor 结果 0 即不吞货、剩余留架）。
	// 本函数不入包，集成方拿到返回值后
	// AddItem(SilkItemId, 返回值)；万一入包仍有剩余，把剩余
	// 经 AddReadySilk 退回蚕丝仓。取丝后自动把暂留蚕层的
	// 结成茧入仓。成功取走标脏。
	UFUNCTION(BlueprintCallable, Category = "SilkwormRack")
	int32 TryTakeSilk(int32 MaxUnits, AActor* Interactor);
	// 往蚕丝仓加货（入包剩余退回/调试注货）：钳到蚕丝仓
	// 容量，返回实际加入件数
	UFUNCTION(BlueprintCallable, Category = "SilkwormRack")
	int32 AddReadySilk(int32 Units);
	// 快进模拟若干真实秒（按检查间隔分步，季节/环境/破损
	// 口径与正常定时器一致）：离线结算/调试催茧/自动化验证
	// 用。bIgnoreEnvironment=true 时假定春季无暂停（倍率取
	// SpringRateMultiplier）；false 时按当前环境状态推进
	// （冬季/酸雨/寒潮暂停期间模拟同样停产）。bIgnoreBroken
	// =true 时假定架体完好推进（同织布机 SimulateSeconds
	// 破损参数口径）。
	UFUNCTION(BlueprintCallable, Category = "SilkwormRack")
	void SimulateSeconds(float Seconds, bool bIgnoreEnvironment = false,
		bool bIgnoreBroken = false);
	// 立即重查停产原因（破损/环境现查）并刷视觉：集成方修理/
	// 造成耐久变化后调用可即时恢复/暂停，不必等下一拍；不调
	// 也行，定时器每拍现查。返回当前停产原因。
	UFUNCTION(BlueprintCallable, Category = "SilkwormRack")
	ELDSilkwormPauseReason RefreshPauseState();

	UFUNCTION(BlueprintPure, Category = "SilkwormRack")
	int32 GetOccupiedLayers() const;
	// 还能再投几层（集成方投料前判定/提示用）
	UFUNCTION(BlueprintPure, Category = "SilkwormRack")
	int32 GetFreeLayers() const;
	// 蚕丝仓蚕丝件数
	UFUNCTION(BlueprintPure, Category = "SilkwormRack")
	int32 GetStoredSilkCount() const { return StoredSilkCount; }
	// 某层剩余等效秒（空层/越界返回 -1，0 = 结茧暂留本层）
	UFUNCTION(BlueprintPure, Category = "SilkwormRack")
	float GetLayerRemainingSeconds(int32 LayerIndex) const;
	// 某层结茧进度 0..1（空层/越界返回 0；分母恒标准周期，
	// 桑叶层起始进度约 20%，与周期 x0.8 同口径不另存种类）
	UFUNCTION(BlueprintPure, Category = "SilkwormRack")
	float GetLayerProgress01(int32 LayerIndex) const;
	// 架体是否破损（耐久 <= 破损线；现查耐久，修理后即恢复）
	UFUNCTION(BlueprintPure, Category = "SilkwormRack")
	bool IsBroken() const;
	// 当前停产原因（缓存值，定时器/交互时刷新；None=结茧中）
	UFUNCTION(BlueprintPure, Category = "SilkwormRack")
	ELDSilkwormPauseReason GetPauseReason() const { return CachedPauseReason; }
	UFUNCTION(BlueprintPure, Category = "SilkwormRack")
	bool IsProducing() const
	{
		return CachedPauseReason == ELDSilkwormPauseReason::None;
	}
	// 当前季节结茧倍率（缓存季节推导；冬季 0）
	UFUNCTION(BlueprintPure, Category = "SilkwormRack")
	float GetCurrentRateMultiplier() const;
	// 拆除守卫：蚕层与蚕丝仓皆空才可拆（建造组件
	// CanDemolishPiece 查，非空拒绝拆除防吞蚕吞丝）
	UFUNCTION(BlueprintPure, Category = "SilkwormRack")
	bool CanDemolish() const
	{
		return GetOccupiedLayers() <= 0 && StoredSilkCount <= 0;
	}
	// 拆除被拒原因（建造组件 CanDemolishPiece 转文案，
	// 同织布机 GetDemolishBlockReason 口径；可拆时为空）
	FString GetDemolishBlockReason() const
	{
		if (GetOccupiedLayers() > 0)
		{
			return FString::Printf(
				TEXT("蚕架上还有 %d 层蚕，先等结茧取丝再拆"),
				GetOccupiedLayers());
		}
		if (StoredSilkCount > 0)
		{
			return FString::Printf(
				TEXT("蚕架蚕丝仓还有蚕丝 x%d，先取走再拆"),
				StoredSilkCount);
		}
		return FString();
	}

	// 存档导出/导入（结构与接入说明见 FLDSilkwormRackSaveData
	// 注释）。ImportState 不广播投料/取丝/状态事件，只恢复
	// 蚕层/蚕丝仓/耐久+重启定时器+刷视觉；RackId 以本架
	// 配置/派生为准不被存档覆盖，Location/Rotation 不传送
	//（只校验落点偏差、超一格记日志，落点以建造重生/关卡
	// 为准）。须在 BeginPlay 之后调用（占位视觉在 BeginPlay
	// 落地）。
	FLDSilkwormRackSaveData ExportState() const;
	void ImportState(const FLDSilkwormRackSaveData& Data);

private:
	// 单层运行态：bOccupied=false 为空层；占用时
	// RemainingSeconds 0 = 已结茧暂留本层（蚕丝仓满/装不下
	// 整批），>0 = 结茧剩余等效秒。不另设结成标志防两处
	// 状态漂移（同织布机织位口径）。
	struct FLDSilkwormLayerState
	{
		bool bOccupied = false;
		float RemainingSeconds = 0.f;
	};

	// 环境快照（季节+两类暂停）：定时器每拍现查主角组件
	//（同蜂箱口径，不缓存组件指针防重生换组件；找不到按
	// 春季/无暂停兜底，见类注释）。普通雨不暂停，不查天气。
	struct FLDSilkwormEnvironment
	{
		ELDSeason Season = ELDSeason::Spring;
		bool bAcidRain = false;
		bool bColdSnap = false;
	};
	FLDSilkwormEnvironment QueryEnvironment() const;
	// 季节倍率（冬季恒 0；其余读配置）
	float RateMultiplierForSeason(ELDSeason Season) const;
	// 按当前状态+环境判定停产原因（优先级见枚举注释；
	// bIgnoreBroken 时跳过破损判定，SimulateSeconds 用）
	ELDSilkwormPauseReason EvaluatePauseReason(
		const FLDSilkwormEnvironment& Env, bool bIgnoreBroken = false) const;
	// 刷新缓存季节/停产原因，翻转时广播状态变化
	void RefreshEnvironmentCache(const FLDSilkwormEnvironment& Env);

	// 把结成暂留蚕层的茧尽量入蚕丝仓（取丝/每拍调用）；
	// 入仓成功的层清空。整批入仓不拆批（仓位不足整批时
	// 暂留）。返回入仓批数
	int32 CollectFinishedToStorage();
	// 结茧定时器一拍：查环境、推进 StepRack 并按距离裁剪
	// 刷视觉；蚕层投空后停表（零轮询）
	void RackCheck();
	// 推进 DeltaSeconds（定时器与 SimulateSeconds 共用，
	// 保证两条路径口径一致）：bPaused 时只尝试入仓暂留茧、
	// 不减剩余秒数；结茧广播不标脏（见存档注释）
	void StepRack(float DeltaSeconds, const FLDSilkwormEnvironment& Env,
		bool bIgnoreBroken = false);
	// 按占用层启停 5 秒定时器（无占用零轮询；暂停期间
	// 保持跑表查恢复）
	void RefreshTimer();
	// 占位拼装落地：未指定正式网格的组件挂引擎 Cube 并染色
	//（BeginPlay 一次；底托盘 Mesh 正式网格不动）
	void EnsurePlaceholderVisuals();
	// 按蚕层/蚕丝仓/停产状态刷层垫显隐颜色+蚕丝堆显隐
	//（交互/存取/近距定时器调用）
	void RefreshVisual();
	// 占位色写入（动态材质实例 Color/BaseColor/Tint 同名
	// 参数，与织布机占位色同口径；无 MID 时静默）
	void ApplyPlaceholderTint(UMaterialInstanceDynamic*& Mid,
		UStaticMeshComponent* MeshComp, const FLinearColor& Color);

	TArray<FLDSilkwormLayerState> Layers;
	int32 StoredSilkCount = 0;
	// 环境缓存（提示/查询读缓存，定时器/交互时刷新）
	ELDSeason CachedSeason = ELDSeason::Spring;
	ELDSilkwormPauseReason CachedPauseReason = ELDSilkwormPauseReason::Empty;
	// 占位动态材质（仅占位件创建；UPROPERTY 防 GC）。拼装件
	// 数组与布局表同序对应（底托盘 Mesh 单独一份）
	UPROPERTY(Transient)
	UMaterialInstanceDynamic* BaseTintMaterial = nullptr;
	UPROPERTY(Transient)
	UMaterialInstanceDynamic* PileTintMaterial = nullptr;
	UPROPERTY(Transient)
	TArray<UMaterialInstanceDynamic*> AssemblyTintMaterials;
	UPROPERTY(Transient)
	TArray<UMaterialInstanceDynamic*> MatTintMaterials;

	FTimerHandle RackTimer;
};

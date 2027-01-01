#pragma once
#include "CoreMinimal.h"
#include "LDBuildPiece.h" // FLDPreviewPartLayout（占位拼装/ghost 共用布局表）
#include "Systems/LDItemTypes.h" // FLDItemAmount（建造造价）
#include "TimerManager.h"
#include "LDMill.generated.h"

class UBoxComponent;
class UStaticMeshComponent;
class UMaterialInstanceDynamic;
class ALDMill;

// 石磨磨坊存档（纯数据，与奶酪压制架 FLDCheesePressSaveData /
// 制盐盘 FLDSaltPanSaveData 同口径）。
// 待集成（本批预计存档 v45）：FLDWorldSaveData 加
// TArray<FLDMillSaveData> Mills，ULDSaveSubsystem 收集侧全图按
// MillId 去重 ExportState、恢复侧仅当 LoadedSaveVersion >= 45
// 且数组非空才按 MillId 对号 ImportState（旧档整段跳过、磨坊
// 保持关卡初始空磨，不拿默认值覆盖活状态），恢复在建造组件
// ImportFromSave 之后（自建磨按建造记录同坐标重生、派生同一
// MillId）。空磨同样入档防预置磨初始内容读档刷回。
// Location/Rotation/Health 与建造记录重叠仍登记：关卡预置磨
// 无建造记录靠它恢复耐久（ImportState 不传送、只校验落点偏差
// 并钳 Health，同奶酪压制架口径）；自建磨同刻导出一致。
// MillId 唯一标记：关卡预置填 Mill_Camp_01；玩家自建件
// BeginPlay 按落点派生 Mill_Built_<X>_<Y>（同奶酪压制架口径，
// 同落点叠放撞 Id 只捕获第一座）。
// 研磨进度推进不标脏（5 秒一拍，标脏会让自动存周期写盘，同
// 奶酪压制架口径），靠下一次存档捕获当刻值；投麦/取面粉动了
// 背包、由各自路径标脏。离线研磨不结算：存进度本身，读档后
// 从原值继续。酸雨暂停注入态不入档，读档后由集成方重新注入
// （本类亦自查主角酸雨组件，见类注释）。
// 字段语义：HopperWheatCount 为料斗里排队待磨的小麦份数（不含
// 正在磨的本批）；bHasCurrentBatch=true 表示磨盘上有一批
// （WheatPerBatch 份小麦已从料斗扣除、不可退回），
// CurrentProgressSeconds 为本批已磨秒数（0..MillSecondsPerBatch，
// =MillSecondsPerBatch 且占用 = 已磨成但面粉仓满暂留磨盘）。
USTRUCT(BlueprintType)
struct LASTDAWN_API FLDMillSaveData
{
	GENERATED_BODY()
	UPROPERTY() FName MillId = NAME_None;
	UPROPERTY() FVector Location = FVector::ZeroVector;
	UPROPERTY() FRotator Rotation = FRotator::ZeroRotator;
	// -1 = 未记录（ImportState 不覆盖当前耐久）
	UPROPERTY() float Health = -1.f;
	// 料斗排队小麦份数（不含正在磨的本批）
	UPROPERTY() int32 HopperWheatCount = 0;
	// 磨盘上是否有一批在磨/磨成暂留
	UPROPERTY() bool bHasCurrentBatch = false;
	// 本批已磨秒数（无本批时恒 0）
	UPROPERTY() float CurrentProgressSeconds = 0.f;
	// 面粉仓待取份数
	UPROPERTY() int32 ReadyFlourCount = 0;
};

// 交互请求：玩家在距离内交互时广播，集成方（主角交互分发）
// 按状态分发单一交互键，建议优先级：破损走修理（查 IsBroken）
// > 有待取面粉先取货（查背包 CapacityFor(FlourItemId) 再回调
// TryCollectFlour，满包传 0 份、剩余留磨不吞）> 投小麦（按
// GetMaxLoadableWheat 与背包 Wheat 存量取小并取偶数，
// RemoveItem 原子扣除后回调 TryLoadWheat，实际装入少于扣除
// 时把差额全额退回背包；投麦前也可先查 CanLoadWheat 拿中文
// 原因 Toast）。料斗/面粉仓将满时无可做动作，集成方 Toast
// 状态（GetStatusText）。未绑定监听时 Interact 返回 false 无
// 动作（本类不直接碰背包，与奶酪压制架同口径）。
DECLARE_DYNAMIC_MULTICAST_DELEGATE_TwoParams(FOnLDMillInteractRequested, ALDMill*, Mill, AActor*, Interactor);
// 投麦成功：LoadedWheat 为本次实际装入料斗的小麦份数，
// HopperWheatCount 为投后料斗排队总数
DECLARE_DYNAMIC_MULTICAST_DELEGATE_FourParams(FOnLDMillWheatLoaded, ALDMill*, Mill, AActor*, Interactor, int32, LoadedWheat, int32, HopperWheatCount);
// 一批面粉磨成入面粉仓：ReadyFlourCount 为入仓后待取总数。
// 面粉仓满暂留磨盘时不广播、取货腾仓入仓那刻才广播。UI/音效
// 提示听这个，不轮询
DECLARE_DYNAMIC_MULTICAST_DELEGATE_TwoParams(FOnLDMillFlourFinished, ALDMill*, Mill, int32, ReadyFlourCount);
// 取面粉成功：TakenCount 为实际取走的面粉份数
DECLARE_DYNAMIC_MULTICAST_DELEGATE_ThreeParams(FOnLDMillFlourCollected, ALDMill*, Mill, AActor*, Interactor, int32, TakenCount);
// 暂停状态翻转（true=酸雨暂停或破损暂停研磨）：HUD 小字/提示
// 听这个，不轮询。普通雨不暂停、不触发本委托
DECLARE_DYNAMIC_MULTICAST_DELEGATE_TwoParams(FOnLDMillPausedChanged, ALDMill*, Mill, bool, bPaused);
// 磨状态整数变化（投麦/一批磨成/取货/满仓暂留）：UI 提示听
// 这个，研磨小数进度不广播防刷屏
DECLARE_DYNAMIC_MULTICAST_DELEGATE_OneParam(FOnLDMillStateChanged, ALDMill*, Mill);

// ============================================================================
// 石磨磨坊（营地设施，谷物深加工；末世生存对标《明日之后》
// 磨粉/烘焙玩法，只借玩法不抄素材）
// - 定位：小麦 Wheat（新物品，实查物品表无任何谷物类物品——
//   只有通用 CropSeed->Food 种植线；来源先走游商库存/采集点，
//   种植线后续加 WheatSeed 时 CropPlot 已支持任意 YieldItemId，
//   见 Docs/Mill.md）在石磨上磨成面粉 Flour（新物品），面粉
//   再加净水 CleanWater 在篝火烘成面包 Bread（新物品，配方只
//   写集成清单）。面粉本身不可直接吃（Resource 类），面包是
//   这一链的食用出口。代价是 2 份小麦换 1 份面粉、每批等
//   240 秒、占营地一块地，不是随身秒搓；与奶酪压制架（畜牧
//   保鲜链）并列为营地主食加工一环。
// - 单盘排队（与奶酪压制架多压位并行区分）：一座磨只有一副
//   磨盘，一次磨一批（WheatPerBatch 2 份小麦 -> FlourPerBatch
//   1 份面粉，MillSecondsPerBatch 240 秒——研磨是机械活、快于
//   压酪 900 秒的发酵等待，约 1/5 个昼夜）；料斗 HopperCapacity
//   12 份小麦排队（= 6 批，满斗约 24 分钟磨完，玩家投一次麦
//   可离场干活、回来收粉），投麦一次装满料斗（偶数份，见
//   GetMaxLoadableWheat），不用一批一批点。面粉仓上限
//   ReadyCapacity 8 份；面粉仓余量装不下「仓内 + 在磨本批 +
//   料斗排队产出 + 本次投麦产出」时限制可投量（满仓不吞料、
//   不停表吞麦）。磨成那刻若仓被外部注货塞满，面粉暂留磨盘
//   （进度钳满、本批不释放、停表等取货），取货腾仓后自动入仓
//   并续磨下一批，不溢出不吞成品。研磨中也可取走仓内已有面粉。
// - 天气口径（与奶酪压制架同口径）：磨坊自带棚顶、石磨在棚下
//   作业，普通雨不暂停研磨（雨淋不到磨盘与面粉）；只有酸雨
//   暂停（酸液溅入面粉整批报废，进度保留、不吞麦、酸雨停自动
//   继续；投麦/取粉酸雨中照常）。酸雨状态两路取或：集成注入
//   开关 bAcidRainPaused（SetAcidRainPaused，主线
//   SyncFacilityEnvironment 只注入酸雨、不要把普通雨算进来）
//   或本类自查主角 ULDAcidRainComponent::IsAcidRaining（同奶酪
//   压制架自查口径，集成未注入时也不漏停）；找不到主角/组件按
//   无酸雨处理，不锁死设施。沙尘暴/雾不暂停。
// - 破损停产：耐久 <= BrokenHealthFraction（30%，同奶酪压制架
//   破损线口径）时磨盘开裂错位——暂停研磨（进度保留、不吞麦）、
//   不许投新麦（CanLoadWheat 拒绝），修理回破损线以上后自动
//   恢复（定时器每拍现查耐久，集成方修理后也可调
//   RefreshPauseState 立即对齐）。取面粉破损时照常。修理走建造
//   组件 RepairPiece/RepairActorPiece，本类不另设 Repair 入口
//   防双通道扣料。
// - 手机架构：不开 Tick、无动态光。仅有本批在磨（未磨成暂留）
//   时跑 5 秒一拍（0.2Hz）定时器，首拍随机错峰；空磨/磨成暂留
//   停表零轮询（只有面粉待取也停表，取货时同步入仓续磨）。暂停
//   期间保持跑表查酸雨停/修理恢复（bAcidRainPaused 直接写属性
//   也能被下一拍发现）。数值远距照常推进（同奶酪压制架口径），
//   距离裁剪只裁视觉刷新（上磨盘转角/麦堆/粉堆显隐，玩家远于
//   VisualCullDistance 不刷、靠近补刷、交互强刷）。拼装件无阴影、
//   无碰撞（碰撞归 HitBox），静默降级、不弹窗；默认均衡档新增
//   负载可忽略。
// - 建造接线（待集成）：继承 ALDBuildPiece，造价 BuildCosts()
//   石头 Stone x8 + 木板 Plank x4 + 废铁 Scrap x2（石头做上下
//   磨盘与磨台、木板做架体/料斗/棚顶、废铁做转轴箍件与摇柄；
//   重于奶酪压制架 6/4/2、轻于玻璃工坊石 10+废铁 4 的中档加工
//   设施）、耐久 SuggestedMaxHealth 220（石盘+木架，介于奶酪
//   压制架 160 与玻璃工坊 320 之间）。主线在建造构件表加 Mill
//   行引用上述静态表、PieceClass 显式指本类 C++ 路径；拆除守卫
//   查 CanDemolish（料斗/磨盘/面粉仓任一非空拒绝拆除，防拆磨
//   吞料吞货，原因走 GetDemolishBlockReason）；ghost 实形布局
//   走 GetPlaceholderPartLayouts 共用表。
// - 占位视觉不是白膜：磨台走继承的 Mesh 组件（石灰黄染色、非
//   白兜底，蓝图指定正式网格则不覆盖，也保证自建件 HasMesh 为
//   真不被通用占位盒覆盖，同奶酪压制架口径）；四立柱/横档/棚顶/
//   下磨盘/料斗框为引擎基础形染色拼装常驻（灰黄低饱和末世色，
//   棚顶即「棚下作业」普通雨不停的视觉依据）；上磨盘随本批占用
//   显隐并随进度步进转动（5 秒一拍转角，无 Tick 不连续转）、
//   料斗麦堆随排队量显隐、面粉堆随面粉仓显隐。正式网格不染色
//   （拼装件恒染色，同奶酪压制架口径）。
// - 交互命名与主角对齐：主角 ALDPlayerCharacter::Interact() 射线
//   命中 HitBox（Visibility 通道）后调本类 Interact，与奶酪压制
//   架同签名同口径；战斗按钮常驻、物品栏布局不受影响，反馈走
//   Toast Normal 不弹窗。
// ⚠️ 未编译验证（本机无 UE 环境），数值均为骨架值待真机手玩调。
// ============================================================================
UCLASS(Blueprintable)
class LASTDAWN_API ALDMill : public ALDBuildPiece
{
	GENERATED_BODY()
public:
	ALDMill();
	virtual void BeginPlay() override;
	virtual void EndPlay(const EEndPlayReason::Type EndPlayReason) override;

	// 建议建造造价（主线建造表行引用防漂移）：石头做上下磨盘与
	// 磨台、木板做架体/料斗/棚顶、废铁做转轴箍件与摇柄；Id 均
	// 实查物品表存在（Stone 石头 / Plank 木板 / Scrap 废铁）。
	// Wheat 小麦 / Flour 面粉 / Bread 面包为新物品由主线登记，
	// 本类只引用 FName 字符串（见 WheatItemId/FlourItemId）
	static TArray<FLDItemAmount> BuildCosts();
	// 建议耐久（与构造 MaxHealth 一致，主线建造表行用）
	static constexpr float SuggestedMaxHealth = 220.f;

	// 占位拼装布局表（磨台+四立柱/横档/棚顶/下磨盘/料斗框，Cube
	// 缩放口径）：本体构造期与建造 ghost 实形预览共用同一张表，
	// 预览形状与实放空磨一致不漂移。不含上磨盘/麦堆/面粉堆（空磨
	// 无麦无粉，预览与实放一致）。静态表只建一次，ghost 换构件时
	// 读表拼池内件、不新建 Actor。
	static const TArray<FLDPreviewPartLayout>& GetPlaceholderPartLayouts();

	// 拼装件（立柱/横档/棚顶/下磨盘/料斗框等，构造期按布局表
	// 定形、BeginPlay 挂 Cube 染色；磨台走继承的 Mesh 不在此数组）
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Mill")
	TArray<UStaticMeshComponent*> AssemblyParts;
	// 上磨盘（磨盘上有本批时显示并随进度步进转动）
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Mill")
	UStaticMeshComponent* UpperStoneMesh = nullptr;
	// 料斗麦堆（料斗排队小麦非空时显示，堆高随份数略增）
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Mill")
	UStaticMeshComponent* WheatPileMesh = nullptr;
	// 面粉堆（磨前地面，面粉仓非空时显示）
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Mill")
	UStaticMeshComponent* FlourStackMesh = nullptr;
	// 交互/阻挡盒：Visibility 供 Interact 射线命中、Pawn 防穿磨
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Mill")
	UBoxComponent* HitBox = nullptr;

	// 存档对号标记：关卡预置填唯一值（Mill_Camp_01）；留空则
	// BeginPlay 按落点坐标派生（自建件口径，见存档注释）
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Mill")
	FName MillId = NAME_None;
	// 交互距离（cm，与主角 InteractRange 350、奶酪压制架对齐）
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Mill",
		meta = (ClampMin = "0.0"))
	float InteractRange = 350.f;
	// 视觉刷新裁剪距离（cm）：玩家远于此不刷上磨盘/麦堆（研磨照常）
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Mill",
		meta = (ClampMin = "0.0"))
	float VisualCullDistance = 6000.f;
	// 破损阈值（耐久比例）：<= 本值暂停研磨且不许投麦（同奶酪
	// 压制架 0.3 破损线口径）
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Mill",
		meta = (ClampMin = "0.0", ClampMax = "1.0"))
	float BrokenHealthFraction = 0.3f;

	// 酸雨暂停注入开关（集成方查酸雨状态后注入，只认酸雨、普通
	// 雨不要注入 true，棚下作业普通雨不停，见类注释）：可直接写
	// 本属性（定时器每拍现读、下一拍生效），也可调
	// SetAcidRainPaused 立即对齐暂停缓存与视觉。本类同时自查主角
	// 酸雨组件，两路取或，任一成立即暂停。
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Mill|Environment")
	bool bAcidRainPaused = false;

	// 投料/产出物品 Id（Wheat 小麦 / Flour 面粉均为新物品，由主线
	// 在物品表登记+图标，本类只引用 Id 字符串；Bread 面包不经本类，
	// 走篝火配方 Flour+CleanWater+Wood，见 Docs/Mill.md 集成清单）
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Mill|Recipe")
	FName WheatItemId = TEXT("Wheat");
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Mill|Recipe")
	FName FlourItemId = TEXT("Flour");
	// 每批投小麦份数（2 份小麦磨 1 份面粉，见类注释）
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Mill|Recipe",
		meta = (ClampMin = "1"))
	int32 WheatPerBatch = 2;
	// 每批产面粉份数
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Mill|Recipe",
		meta = (ClampMin = "1"))
	int32 FlourPerBatch = 1;
	// 每批研磨秒数（240 秒约 1/5 个昼夜，见类注释；酸雨/破损暂停
	// 时实际墙钟更长，普通雨不停）
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Mill|Recipe",
		meta = (ClampMin = "1.0"))
	float MillSecondsPerBatch = 240.f;
	// 料斗容量（小麦份数）：排队上限，满斗 12 份 = 6 批约 24 分钟
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Mill|Recipe",
		meta = (ClampMin = "1"))
	int32 HopperCapacity = 12;
	// 面粉仓容量（份）：仓余量装不下在磨+排队产出时限制可投麦量
	// （满仓不吞料，见类注释）
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Mill|Recipe",
		meta = (ClampMin = "1"))
	int32 ReadyCapacity = 8;
	// 研磨检查间隔（秒）：默认 5 秒 = 0.2Hz，手机低频口径
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Mill|Recipe",
		meta = (ClampMin = "1.0"))
	float CheckIntervalSeconds = 5.f;

	UPROPERTY(BlueprintAssignable, Category = "Mill")
	FOnLDMillInteractRequested OnMillInteractRequested;
	UPROPERTY(BlueprintAssignable, Category = "Mill")
	FOnLDMillWheatLoaded OnWheatLoaded;
	UPROPERTY(BlueprintAssignable, Category = "Mill")
	FOnLDMillFlourFinished OnFlourFinished;
	UPROPERTY(BlueprintAssignable, Category = "Mill")
	FOnLDMillFlourCollected OnFlourCollected;
	UPROPERTY(BlueprintAssignable, Category = "Mill")
	FOnLDMillPausedChanged OnPausedChanged;
	UPROPERTY(BlueprintAssignable, Category = "Mill")
	FOnLDMillStateChanged OnMillStateChanged;

	// 统一交互入口（主角 Interact 射线命中本磨时调用，与奶酪压制
	// 架同签名；Interactor 传空按玩家 Pawn 算距离）。距离内且有
	// 监听时广播 OnMillInteractRequested 返回 true（集成方按修理/
	// 取货/投麦优先级分发，见委托注释）；超距/无监听返回 false
	// 无动作，状态看 GetStatusText。
	UFUNCTION(BlueprintCallable, Category = "Mill|Interact")
	bool Interact(AActor* Interactor);
	// HUD 状态行（中文，与集成方分发优先级一致：破损修理 > 取货 >
	// 满仓暂留 > 酸雨暂停 > 研磨中 > 投麦）；文案暂为中文直写，
	// 未接本地化表
	UFUNCTION(BlueprintPure, Category = "Mill|Interact")
	FText GetStatusText() const;
	// HUD 交互提示（与 GetStatusText 同文案，方便主角按既有建造件
	// GetInteractPrompt 命名统一调用）
	UFUNCTION(BlueprintPure, Category = "Mill|Interact")
	FText GetInteractPrompt() const { return GetStatusText(); }

	// 本次最多可投小麦份数（偶数口径：料斗余量与面粉仓产出预留
	// 两约束取小，再向下取到 WheatPerBatch 的整数倍）：集成方投麦
	// 量 = min(背包 Wheat 存量, 本值) 向下取偶。破损时返回 0。
	// 面粉仓预留：仓内已有 + 在磨本批产出 + 料斗排队产出 + 本次
	// 投麦产出 <= ReadyCapacity，满仓不吞料。
	UFUNCTION(BlueprintPure, Category = "Mill")
	int32 GetMaxLoadableWheat() const;
	// 投麦预检：未破损且 GetMaxLoadableWheat() >= WheatPerBatch
	// 才为 true。OutReason 恒填中文原因（可投麦时为空串）供 Toast
	// 直用。不查背包小麦量（集成方查 CountItem(WheatItemId)）。
	// 酸雨/普通雨均可投麦（投后酸雨暂停等雨停、普通雨照常磨），
	// 预检不挡天气。
	UFUNCTION(BlueprintCallable, Category = "Mill")
	bool CanLoadWheat(FString& OutReason) const;
	// 投麦：把 Units 份小麦装入料斗排队（实际装入钳到
	// GetMaxLoadableWheat 且向下取 WheatPerBatch 整数倍，余数不
	// 装），返回实际装入份数。本函数不扣背包，集成方先按
	// GetMaxLoadableWheat 算投量、RemoveItem 原子扣除后调用，
	// 返回值小于扣除量时把差额全额退回背包（预检过 CanLoadWheat
	// 后正常不会少装，防竞态兜底）。磨盘空闲时立即开磨第一批。
	// 成功投麦标脏合并自动存。
	UFUNCTION(BlueprintCallable, Category = "Mill")
	int32 TryLoadWheat(int32 Units, AActor* Interactor = nullptr);
	// 取面粉：实际取走 min(面粉仓, MaxUnits) 份并从仓内扣除，返回
	// 实际取走份数（仓空/MaxUnits<=0 返回 0，满包时集成方传
	// CapacityFor(FlourItemId) 结果 0 即不吞成品、剩余留磨）。本
	// 函数不入包，集成方拿到返回值后 AddItem(FlourItemId, 返回值)；
	// 万一入包仍有剩余，把剩余经 AddReadyFlour 退回面粉仓。研磨中/
	// 破损/酸雨中也可取；取货腾仓后满仓暂留的面粉自动入仓并续磨。
	// 成功取走标脏。
	UFUNCTION(BlueprintCallable, Category = "Mill")
	int32 TryCollectFlour(int32 MaxUnits, AActor* Interactor = nullptr);
	// 往面粉仓加面粉（入包剩余退回/调试注货）：钳到面粉仓容量，
	// 返回实际加入份数
	UFUNCTION(BlueprintCallable, Category = "Mill")
	int32 AddReadyFlour(int32 Units);
	// 快进模拟若干真实秒（按检查间隔分步）：离线结算/调试/自动化
	// 验证用。bIgnorePauses=false 时按当前酸雨/破损状态暂停（与
	// 定时器口径一致）；true 时假定无酸雨完好推进。
	UFUNCTION(BlueprintCallable, Category = "Mill")
	void SimulateSeconds(float Seconds, bool bIgnorePauses = false);
	// 立即重查暂停状态（酸雨注入+自查+破损）并刷视觉：集成方修理/
	// 造成耐久变化后调用可即时恢复/暂停，不必等下一拍；不调也行，
	// 定时器每拍现查。返回当前是否暂停。
	UFUNCTION(BlueprintCallable, Category = "Mill")
	bool RefreshPauseState();

	// 环境注入（集成方调用，见类注释）：酸雨暂停开关立即对齐暂停
	// 缓存/定时器/视觉，状态翻转广播 OnPausedChanged。只注入酸雨、
	// 普通雨不注入（棚下作业）。直接写 bAcidRainPaused 属性亦可
	// （下一拍生效），本函数是立即生效版。
	UFUNCTION(BlueprintCallable, Category = "Mill|Environment")
	void SetAcidRainPaused(bool bPaused);

	// 料斗排队小麦份数（不含正在磨的本批）
	UFUNCTION(BlueprintPure, Category = "Mill")
	int32 GetHopperWheatCount() const { return HopperWheatCount; }
	// 磨盘上是否有本批（在磨或磨成满仓暂留）
	UFUNCTION(BlueprintPure, Category = "Mill")
	bool HasCurrentBatch() const { return bHasCurrentBatch; }
	// 本批研磨进度 0..1（无本批返回 0）
	UFUNCTION(BlueprintPure, Category = "Mill")
	float GetCurrentProgress01() const;
	// 是否有一批已磨成但面粉仓满暂留（取货腾仓后自动入仓续磨）
	UFUNCTION(BlueprintPure, Category = "Mill")
	bool HasFinishedPending() const
	{
		return bHasCurrentBatch
			&& CurrentProgressSeconds >= FMath::Max(MillSecondsPerBatch, 1.f);
	}
	// 面粉仓待取份数
	UFUNCTION(BlueprintPure, Category = "Mill")
	int32 GetReadyFlourCount() const { return ReadyFlourCount; }
	// 面粉仓还能再装几份（集成方投麦前判定/提示用）
	UFUNCTION(BlueprintPure, Category = "Mill")
	int32 GetFreeReadyCapacity() const
	{
		return FMath::Max(FMath::Max(ReadyCapacity, 1) - ReadyFlourCount, 0);
	}
	// 磨体是否破损（耐久 <= 破损线；现查耐久，修理后即恢复）
	UFUNCTION(BlueprintPure, Category = "Mill")
	bool IsBroken() const;
	// 是否正被酸雨暂停（注入开关或自查缓存任一成立；普通雨恒不暂停）
	UFUNCTION(BlueprintPure, Category = "Mill")
	bool IsAcidRainPaused() const
	{
		return bAcidRainPaused || bAcidRainDetected;
	}
	// 是否暂停研磨（酸雨或破损任一成立；满仓暂留是已磨成待入仓、
	// 不算暂停，查 HasFinishedPending）
	UFUNCTION(BlueprintPure, Category = "Mill")
	bool IsPaused() const { return IsAcidRainPaused() || IsBroken(); }
	// 拆除守卫：料斗、磨盘、面粉仓皆空才可拆（建造组件
	// CanDemolishPiece 查，非空拒绝拆除防拆磨吞料吞货）
	UFUNCTION(BlueprintPure, Category = "Mill")
	bool CanDemolish() const
	{
		return HopperWheatCount <= 0 && !bHasCurrentBatch
			&& ReadyFlourCount <= 0;
	}
	// 拆除被拒中文原因（可拆时为空串，集成方 Toast 直用，同奶酪
	// 压制架 GetDemolishBlockReason 口径）
	UFUNCTION(BlueprintPure, Category = "Mill")
	FString GetDemolishBlockReason() const;

	// 存档导出/导入（结构与待集成说明见 FLDMillSaveData 注释）。
	// ImportState 不广播投麦/取货/状态事件，只恢复料斗/本批/面粉/
	// 耐久+重启定时器+刷视觉；MillId 以本磨配置/派生为准不被存档
	// 覆盖，Location/Rotation 不传送（落点以建造重生/关卡为准，只
	// 校验偏差记日志）。须在 BeginPlay 之后调用（占位视觉在
	// BeginPlay 落地）；酸雨注入态不入档，导入后由集成方重新注入。
	FLDMillSaveData ExportState() const;
	void ImportState(const FLDMillSaveData& Data);

private:
	// 刷新暂停缓存（酸雨注入现读 + 自查主角酸雨组件 + 破损现查），
	// 合并暂停状态翻转时按 bBroadcast 广播 OnPausedChanged。返回
	// 当前是否暂停
	bool RefreshPausedCache(bool bBroadcast);
	// 把磨成暂留本批的面粉入面粉仓（仓有空位才入，入仓后清空本批
	// 并按 bBroadcast 广播 OnFlourFinished）；入仓成功返回
	// FlourPerBatch，否则 0。取货/每拍调用
	int32 CollectFinishedToReady(bool bBroadcast);
	// 磨盘空闲且料斗有整批小麦时开磨下一批（料斗扣 WheatPerBatch、
	// 本批进度清零）；已开磨返回 true
	bool TryStartNextBatch();

	// 研磨定时器一拍：刷新暂停状态、推进 StepMilling 并按距离裁剪
	// 刷视觉；无在磨本批即停表（零轮询）
	void MillCheck();
	// 推进 DeltaSeconds 的研磨（定时器与 SimulateSeconds 共用，
	// 保证两条路径口径一致）：先入仓此前暂留的面粉（暂停期也能入
	// 仓）；bPaused 时不涨进度；磨成入仓广播、不标脏（见存档注释）
	void StepMilling(float DeltaSeconds, bool bPaused);
	// 按本批状态启停 5 秒定时器（空磨/磨成暂留零轮询；暂停期间
	// 保持跑表查酸雨停/修理恢复）
	void RefreshTimer();
	// 占位拼装落地：未指定正式网格的组件挂引擎 Cube 并染色
	// （BeginPlay 一次；磨台 Mesh 正式网格不动）
	void EnsurePlaceholderVisuals();
	// 按料斗/本批/面粉仓/暂停状态刷上磨盘显隐转角+麦堆+面粉堆
	// （交互/存取/近距定时器调用）
	void RefreshVisual();
	// 占位色写入（动态材质实例 Color/BaseColor/Tint 同名参数，与
	// 奶酪压制架占位色同口径；无 MID 时静默）
	void ApplyPlaceholderTint(UMaterialInstanceDynamic*& Mid,
		UStaticMeshComponent* MeshComp, const FLinearColor& Color);

	int32 HopperWheatCount = 0;
	bool bHasCurrentBatch = false;
	float CurrentProgressSeconds = 0.f;
	int32 ReadyFlourCount = 0;
	// 自查酸雨缓存（主角 ULDAcidRainComponent 现查结果，定时器/
	// 交互/投麦时刷新；与注入开关取或）
	bool bAcidRainDetected = false;
	// 合并暂停状态缓存（酸雨或破损），翻转判定用
	bool bPausedCached = false;
	// 满仓暂留已广播过状态变化（防每拍重复广播；入仓/投麦时清零）
	bool bPendingNotified = false;
	// 占位动态材质（仅占位件创建；UPROPERTY 防 GC）。拼装件数组与
	// 布局表同序对应（磨台 Mesh/上磨盘/麦堆/面粉堆各一份）
	UPROPERTY(Transient)
	UMaterialInstanceDynamic* BaseTintMaterial = nullptr;
	UPROPERTY(Transient)
	TArray<UMaterialInstanceDynamic*> AssemblyTintMaterials;
	UPROPERTY(Transient)
	UMaterialInstanceDynamic* UpperStoneTintMaterial = nullptr;
	UPROPERTY(Transient)
	UMaterialInstanceDynamic* WheatPileTintMaterial = nullptr;
	UPROPERTY(Transient)
	UMaterialInstanceDynamic* FlourStackTintMaterial = nullptr;

	FTimerHandle MillTimer;
};

#pragma once
#include "CoreMinimal.h"
#include "LDBuildPiece.h" // FLDPreviewPartLayout（占位拼装/ghost 共用布局表）
#include "Systems/LDItemTypes.h" // FLDItemAmount（建造造价）
#include "TimerManager.h"
#include "LDGlassworks.generated.h"

class UBoxComponent;
class UPointLightComponent;
class UStaticMeshComponent;
class UMaterialInstanceDynamic;
class ALDWeatherSystem;
class ALDGlassworks;

// 炉批状态（单炉一批，见类注释）：Idle 空炉可开炉；
// Firing 一批烧制中（不可中途加料/退料/取料）
UENUM(BlueprintType)
enum class ELDGlassworksBatchState : uint8
{
	Idle   UMETA(DisplayName = "空炉"),
	Firing UMETA(DisplayName = "烧制中")
};

// 玻璃工坊存档（纯数据，无 UObject 引用，与土窑 FLDKilnSave
// 同口径）。
// 已接入存档 v44（集成批）：FLDWorldSaveData 加
// TArray<FLDGlassworksSaveData> Glassworks，
// ULDSaveSubsystem 收集侧全图按
// GlassworksId 去重 ExportSave、恢复侧仅当存档版本含本数组
// 且非空才按 GlassworksId 对号 ApplySave（旧档整段跳过、
// 工坊保持关卡初始空炉，不拿默认值覆盖活状态），恢复在建造
// 组件 ImportFromSave 之后（自建件按建造记录同坐标重生、
// 派生同一 GlassworksId）。空炉同样入档防预置工坊初始内容
// 读档刷回。
// Location/Rotation/Health 与建造记录重叠仍登记：关卡预置
// 工坊无建造记录靠它恢复耐久（ApplySave 不传送、只钳
// Health，同土窑口径）；自建件同刻导出一致。
// GlassworksId 唯一标记：关卡预置填 Glassworks_Camp_01；
// 玩家自建件 BeginPlay 按落点派生
// Glassworks_Built_<X>_<Y>（同土窑口径，同落点叠放撞 Id
// 只捕获第一座）。
// BatchState/BatchRemainingSeconds：烧制剩余秒数本身入档，
// 离线烧制不结算、读档后从原值继续（同土窑口径）。烧制
// 进度推进不标脏（5 秒一拍，标脏会让自动存周期写盘），
// 靠下一次存档捕获当刻值；开炉/取罐动了背包、由各自路径标脏。
USTRUCT(BlueprintType)
struct LASTDAWN_API FLDGlassworksSaveData
{
	GENERATED_BODY()
	UPROPERTY() FName GlassworksId = NAME_None;
	UPROPERTY() FVector Location = FVector::ZeroVector;
	UPROPERTY() FRotator Rotation = FRotator::ZeroRotator;
	// -1 = 未记录（ApplySave 不覆盖当前耐久）
	UPROPERTY() float Health = -1.f;
	UPROPERTY() ELDGlassworksBatchState BatchState =
		ELDGlassworksBatchState::Idle;
	// 本批烧制剩余秒数（Idle 时恒 0）
	UPROPERTY() float BatchRemainingSeconds = 0.f;
	// 成品仓玻璃罐待取件数
	UPROPERTY() int32 ReadyGlassJarCount = 0;
};

// 交互请求：玩家在距离内交互时广播，集成方（主角交互分发）
// 按状态分发单一交互键，建议优先级：破损走修理（建造组件
// RepairPiece/RepairActorPiece，查 IsBroken）> 有待取玻璃罐
// 先取货（查背包 CapacityFor(GlassJarItemId) 再回调
// TakeGlassJars，满包传 0 件、剩余留炉不吞）> 空炉开炉
// （背包 Stone >= StonePerBatch 且 Charcoal >=
// CharcoalPerBatch 时 RemoveItem 原子扣除两样后回调
// StartBatch，StartBatch 返回 false 时把扣除的石头/木炭
// 全部退回背包；开炉前也可先查 CanStartBatch 拿中文原因
// Toast）。烧制中无可做动作，集成方 Toast 剩余时间
// （GetBatchRemainingSeconds，雨天半速/酸雨暂停文案看
// GetStatusText）。未绑定监听时 Interact 返回 false 无
// 动作（本类不直接碰背包，与土窑同口径）。
DECLARE_DYNAMIC_MULTICAST_DELEGATE_TwoParams(FOnLDGlassworksInteractRequested, ALDGlassworks*, Glassworks, AActor*, Interactor);
// 开炉成功：StoneSpent/CharcoalSpent 为本批投入数
DECLARE_DYNAMIC_MULTICAST_DELEGATE_FourParams(FOnLDGlassworksBatchStarted, ALDGlassworks*, Glassworks, AActor*, Interactor, int32, StoneSpent, int32, CharcoalSpent);
// 一批烧制完成：GlassJarsProduced 为入成品仓玻璃罐数，
// ReadyGlassJarCount 为入仓后待取总数。UI/音效提示听这个，
// 不轮询
DECLARE_DYNAMIC_MULTICAST_DELEGATE_ThreeParams(FOnLDGlassworksBatchFinished, ALDGlassworks*, Glassworks, int32, GlassJarsProduced, int32, ReadyGlassJarCount);
// 取货成功：TakenCount 为实际取走的玻璃罐数
DECLARE_DYNAMIC_MULTICAST_DELEGATE_ThreeParams(FOnLDGlassworksGlassJarsTaken, ALDGlassworks*, Glassworks, AActor*, Interactor, int32, TakenCount);
// 暂停状态翻转（true=酸雨或破损暂停烧制；普通雨半速不算
// 暂停、不触发本委托）：HUD 小字/提示听这个，不轮询
DECLARE_DYNAMIC_MULTICAST_DELEGATE_TwoParams(FOnLDGlassworksPausedChanged, ALDGlassworks*, Glassworks, bool, bPaused);
// 工坊状态整数变化（开炉/一批完成/取货）：UI 提示听这个，
// 烧制小数进度不广播防刷屏
DECLARE_DYNAMIC_MULTICAST_DELEGATE_OneParam(FOnLDGlassworksStateChanged, ALDGlassworks*, Glassworks);

// ============================================================================
// 玻璃工坊（营地设施，容器加工链；末世生存借玩法不抄素材）
// - 定位：石头 Stone（物品表已有，实查 Id "Stone"）在熔炉
//   里熔成玻璃、吹制成玻璃罐 GlassJar（新物品，由主线在
//   物品表登记，本类只引用 FName("GlassJar")，集成点见
//   Docs/Glassworks.md），木炭 Charcoal（物品表已有，土窑
//   产出）作高温燃料。一批 StonePerBatch 3 石头 +
//   CharcoalPerBatch 1 木炭 -> GlassJarsPerBatch 2 玻璃罐，
//   烧制 FiringSeconds 600 秒（与土窑闷烧同量级，约半个
//   昼夜）。玻璃罐的下游用途（腌制/储水/灯罩等）由主线
//   规划，本类只负责产出，不预设配方。
// - 单炉一批（明确口径）：一炉同时只烧一批，烧制中不可
//   加料续批、不可中途取料/退料。成品仓上限 ReadyCapacity
//   12 件（= 六批产出）；仓内余量不足再装一批（< 2）时
//   不许开炉（CanStartBatch 拒绝并给中文原因），先取罐腾
//   仓——满仓不吞料、不溢出。取罐不必等下一批，烧制中也
//   可取走仓内已有玻璃罐；满包取货不吞成品（见
//   TakeGlassJars）。
// - 天气口径（与土窑不同，写死防漂移）：普通雨（ALDWeather
//   System::CurrentWeather == Rain）烧制半速（炉温被雨压，
//   速度系数 RainSpeedFactor 0.5）；酸雨进行中（主角
//   ULDAcidRainComponent::IsAcidRaining，酸雨未必伴随普通
//   雨故两处都查）暂停烧制（酸雨腐蚀炉膛/污染熔体，进度
//   保留、不吞料，酸雨停自动继续，恢复后若仍在下普通雨
//   按半速）。开炉/取罐雨天照常。关卡无天气系统时按无雨
//   处理照常烧制（不因缺天气单例锁死设施，同土窑口径）。
//   沙尘暴/雾不影响。
// - 破损：耐久 <= BrokenHealthFraction（30%，同土窑/鞣皮架
//   破损线口径）时炉体破损——不能开炉（CanStartBatch/
//   StartBatch 拒绝）、烧制中破损则暂停烧制（进度保留、
//   不吞料），修理回破损线以上后自动恢复（定时器每拍现查
//   耐久，集成方修理后也可调 RefreshPauseState 立即对齐）。
//   修理走建造组件 RepairPiece/RepairActorPiece，本类不另
//   设 Repair 入口防双通道扣料。取罐破损时照常。
// - 炉火表现与夜间吸引：烧制中炉口熔体件 emissive 橙黄光
//   + 单个 PointLightComponent 暖光（衰减半径 LightRadius
//   650cm、CastShadows 恒 false 全档不开阴影，同土窑口径）
//   + 三块灰烟占位件升腾示意（静态拼装、无粒子、无闪烁
//   定时器）；酸雨/破损暂停时熔体转暗红、普通雨半速时
//   保持橙黄（火还在烧、只是慢）。玩家远于
//   VisualCullDistance 时光源+烟件隐藏（烧制照常，靠近
//   补显，同土窑特效裁剪口径）。
//   夜间光源吸引公开查询：IsFiring()（本批烧制中，含雨天
//   半速与酸雨/破损暂停——炉火未熄，只是进度停/慢，吸引
//   照常，与土窑「暂停只停进度不停火光」同口径）、
//   GetAttractionBonus()（本炉原始吸引加成上限，烧制中
//   返回 AttractionBonus 0.18、空炉恒 0；介于土窑 0.15 与
//   篝火 0.30 之间——玻璃熔炉火更亮、比篝火收敛）、
//   GetLightAttractionBonusAt(位置)（同土窑同名接口，按
//   距离衰减）。主线在 ULDLightAttractionComponent 照土窑
//   同法加一列玻璃工坊扫描并取 max 不叠加，见 Docs。
// - 手机架构：不开 Tick。仅烧制中跑 5 秒一拍（0.2Hz）
//   定时器，首拍随机错峰；空炉停表零轮询（只有成品待取
//   也停表）。数值远距照常推进，距离裁剪只裁光源/烟件
//   显隐。静默降级、不弹窗；默认均衡档新增负载为一盏无
//   阴影点光源（烧制时）。
// - 建造接线（v44 已集成）：继承 ALDBuildPiece，造价
//   BuildCosts() 石头 Stone x10 + 废铁 Scrap x4（石砌熔炉
//   膛 + 废铁吹管架/炉门）、耐久 SuggestedMaxHealth 320
//   （石砌件，与土窑 300 同档略高）。主线在建造构件表加
//   Glassworks 行引用上述静态表、PieceClass 显式指本类
//   C++ 路径；拆除守卫查 CanDemolish（烧制中或成品仓非空
//   拒绝拆除，防拆炉吞料吞货，原因走
//   GetDemolishBlockReason）；ghost 实形布局走
//   GetPlaceholderPartLayouts 共用表。
// - 占位视觉不是白膜：石基座走继承的 Mesh 组件（石板+灰褐
//   染色，蓝图指定正式网格则不覆盖，也保证自建件 HasMesh
//   为真不被通用占位盒覆盖，同土窑口径）；熔炉膛（两层收
//   分石体）、烟囱、吹管架（双立柱+横杆+两根斜靠吹管）为
//   引擎基础形染色拼装常驻（灰黄/锈褐低饱和末世色），炉口
//   黑洞面、熔体光、烟件、成品玻璃罐堆随状态显隐。正式
//   网格不染色（拼装件恒染色，同土窑口径）。
// - 交互命名与主角对齐：主角 Interact 射线命中 HitBox
//   （Visibility 通道）后调本类 Interact，与土窑同签名同
//   口径；战斗按钮常驻、物品栏布局不受影响，反馈走 Toast
//   Normal 不弹窗。
// ⚠️ 未编译验证（本机无 UE 环境），数值均为骨架值待真机手玩调。
// ============================================================================
UCLASS(Blueprintable)
class LASTDAWN_API ALDGlassworks : public ALDBuildPiece
{
	GENERATED_BODY()
public:
	ALDGlassworks();
	virtual void BeginPlay() override;
	virtual void EndPlay(const EEndPlayReason::Type EndPlayReason) override;

	// 建议建造造价（主线建造表行引用防漂移）：石头砌熔炉膛、
	// 废铁做吹管架/炉门；Id 均实查物品表存在（Stone/Scrap）
	static TArray<FLDItemAmount> BuildCosts();
	// 建议耐久（与构造 MaxHealth 一致，主线建造表行用）
	static constexpr float SuggestedMaxHealth = 320.f;

	// 占位拼装布局表（石基座+两层熔炉膛+烟囱+吹管架，Cube
	// 缩放口径）：本体构造期与建造 ghost 实形预览共用同一
	// 张表，预览形状与实放空炉一致不漂移。不含炉口黑洞面/
	// 熔体光/烟件/玻璃罐堆（空炉无火无罐，预览与实放一致）。
	// 静态表只建一次，ghost 换构件时读表拼池内件、不新建
	// Actor。
	static const TArray<FLDPreviewPartLayout>& GetPlaceholderPartLayouts();

	// 拼装件（两层炉膛/烟囱/吹管架立柱横杆吹管，构造期按
	// 布局表定形、BeginPlay 挂 Cube 染色；基座走继承的 Mesh
	// 不在此数组）
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Glassworks")
	TArray<UStaticMeshComponent*> AssemblyParts;
	// 炉口黑洞面（正面深色内凹面，常驻显示炉口；不在 ghost
	// 布局表内，预览炉口靠炉膛正面示意）
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Glassworks")
	UStaticMeshComponent* MouthMesh = nullptr;
	// 炉口熔体光（emissive 橙黄占位，烧制中显示、酸雨/破损
	// 暂停转暗红）
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Glassworks")
	UStaticMeshComponent* MeltGlowMesh = nullptr;
	// 烟件三块（灰色升腾示意，烧制中+玩家近距才显）
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Glassworks")
	TArray<UStaticMeshComponent*> SmokeMeshes;
	// 成品玻璃罐堆（炉侧灰绿罐堆，成品仓非空时显示）
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Glassworks")
	UStaticMeshComponent* JarPileMesh = nullptr;
	// 炉火暖色点光源（无阴影，仅烧制中+玩家近距才显，见类注释）
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Glassworks")
	UPointLightComponent* FurnaceLight = nullptr;
	// 交互/阻挡盒：Visibility 供 Interact 射线命中、Pawn 防穿炉
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Glassworks")
	UBoxComponent* HitBox = nullptr;

	// 存档对号标记：关卡预置填唯一值（Glassworks_Camp_01）；
	// 留空则 BeginPlay 按落点坐标派生（自建件口径，见存档注释）
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Glassworks")
	FName GlassworksId = NAME_None;
	// 交互距离（cm，与主角 InteractRange 350、土窑对齐）
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Glassworks",
		meta = (ClampMin = "0.0"))
	float InteractRange = 350.f;
	// 光源/烟件裁剪距离（cm）：玩家远于此隐藏光源+烟件
	// （烧制照常，靠近补显；同土窑特效裁剪口径）
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Glassworks",
		meta = (ClampMin = "0.0"))
	float VisualCullDistance = 6000.f;
	// 破损阈值（耐久比例）：<= 本值不能开炉、烧制暂停
	// （同土窑 0.3 破损线口径）
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Glassworks",
		meta = (ClampMin = "0.0", ClampMax = "1.0"))
	float BrokenHealthFraction = 0.3f;

	// 投料/产出物品 Id（Stone/Charcoal 物品表已有，实查确认；
	// GlassJar 为新物品，由主线在物品表登记，本类只引用
	// FName("GlassJar")，集成点见 Docs/Glassworks.md）
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Glassworks|Recipe")
	FName StoneItemId = FName(TEXT("Stone"));
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Glassworks|Recipe")
	FName CharcoalItemId = FName(TEXT("Charcoal"));
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Glassworks|Recipe")
	FName GlassJarItemId = FName(TEXT("GlassJar"));
	// 每批投入石头数（单炉一批固定投料，见类注释）
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Glassworks|Recipe",
		meta = (ClampMin = "1"))
	int32 StonePerBatch = 3;
	// 每批投入木炭数（高温燃料）
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Glassworks|Recipe",
		meta = (ClampMin = "1"))
	int32 CharcoalPerBatch = 1;
	// 每批产出玻璃罐数
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Glassworks|Recipe",
		meta = (ClampMin = "1"))
	int32 GlassJarsPerBatch = 2;
	// 每批烧制秒数（600 秒约半个昼夜，雨天半速另计）
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Glassworks|Recipe",
		meta = (ClampMin = "1.0"))
	float FiringSeconds = 600.f;
	// 成品仓容量（件）：仓内余量不足装下一批时不许开炉
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Glassworks|Recipe",
		meta = (ClampMin = "1"))
	int32 ReadyCapacity = 12;
	// 普通雨烧制速度系数（0.5 = 半速；酸雨暂停不走本系数）
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Glassworks|Recipe",
		meta = (ClampMin = "0.0", ClampMax = "1.0"))
	float RainSpeedFactor = 0.5f;
	// 烧制检查间隔（秒）：默认 5 秒 = 0.2Hz，手机低频口径
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Glassworks|Recipe",
		meta = (ClampMin = "1.0"))
	float CheckIntervalSeconds = 5.f;

	// 点光源强度（骨架值：土窑 520/半径 600、篝火 1500/1600，
	// 玻璃熔炉火更亮压在土窑之上；真机夜景手玩后调）
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Glassworks|Light",
		meta = (ClampMin = "0.0"))
	float LightIntensity = 600.f;
	// 点光源衰减半径（cm）：约 6.5m，只照亮炉周一圈
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Glassworks|Light",
		meta = (ClampMin = "0.0"))
	float LightRadius = 650.f;
	// 夜间光源吸引加成上限（烧制中+满额距离内，感知倍率
	// = 1 + 此值 x 距离衰减；0.18 介于土窑 0.15 与篝火
	// 0.30 之间，见类注释）
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Glassworks|Light",
		meta = (ClampMin = "0.0", ClampMax = "1.0"))
	float AttractionBonus = 0.18f;
	// 吸引满额半径（cm）：此内加成满额（贴着炉口才最显眼）
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Glassworks|Light",
		meta = (ClampMin = "0.0"))
	float AttractionFullRadius = 200.f;
	// 吸引衰减外半径（cm）：此外加成为 0（略大于光照半径，
	// 暗夜里炉火可见范围比照亮范围大一圈；须大于
	// FullRadius，填反时钳到满额半径+1 防除零）
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Glassworks|Light",
		meta = (ClampMin = "0.0"))
	float AttractionOuterRadius = 750.f;

	UPROPERTY(BlueprintAssignable, Category = "Glassworks")
	FOnLDGlassworksInteractRequested OnGlassworksInteractRequested;
	UPROPERTY(BlueprintAssignable, Category = "Glassworks")
	FOnLDGlassworksBatchStarted OnBatchStarted;
	UPROPERTY(BlueprintAssignable, Category = "Glassworks")
	FOnLDGlassworksBatchFinished OnBatchFinished;
	UPROPERTY(BlueprintAssignable, Category = "Glassworks")
	FOnLDGlassworksGlassJarsTaken OnGlassJarsTaken;
	UPROPERTY(BlueprintAssignable, Category = "Glassworks")
	FOnLDGlassworksPausedChanged OnPausedChanged;
	UPROPERTY(BlueprintAssignable, Category = "Glassworks")
	FOnLDGlassworksStateChanged OnGlassworksStateChanged;

	// 统一交互入口（主角 Interact 射线命中本工坊时调用，与
	// 土窑同签名；Interactor 传空按玩家 Pawn 算距离）。距离
	// 内且有监听时广播 OnGlassworksInteractRequested 返回
	// true（集成方按修理/取货/开炉优先级分发，见委托注释）；
	// 超距/无监听返回 false 无动作，状态看 GetStatusText。
	UFUNCTION(BlueprintCallable, Category = "Glassworks|Interact")
	bool Interact(AActor* Interactor);
	// HUD 状态行（中文，与集成方分发优先级一致：破损修理 >
	// 取罐 > 烧制中（含酸雨暂停/雨天半速）> 开炉）；文案暂
	// 为中文直写，未接本地化表
	UFUNCTION(BlueprintPure, Category = "Glassworks|Interact")
	FText GetStatusText() const;
	// HUD 交互提示（与 GetStatusText 同文案，方便主角按既有
	// 建造件 GetInteractPrompt 命名统一调用）
	UFUNCTION(BlueprintPure, Category = "Glassworks|Interact")
	FText GetInteractPrompt() const { return GetStatusText(); }

	// 开炉预检：空炉、未破损、成品仓装得下下一批才为 true；
	// OutReason 恒填中文原因（可开炉时为空串）供 Toast 直用。
	// 不查背包石头/木炭数（集成方查 CountItem）。
	UFUNCTION(BlueprintCallable, Category = "Glassworks")
	bool CanStartBatch(FString& OutReason) const;
	// 开炉：投入一批（StonePerBatch 石头 + CharcoalPerBatch
	// 木炭）开始烧制，返回是否成功。本函数不扣背包，集成方
	// 先查两样数量、RemoveItem 原子扣除后调用，返回 false
	// 时把扣除的石头/木炭全部退回背包（预检过
	// CanStartBatch 后正常不会失败，防竞态兜底）。雨天/酸雨
	// 可开炉（开后半速/暂停等天气过去）。成功开炉标脏合并
	// 自动存。
	UFUNCTION(BlueprintCallable, Category = "Glassworks")
	bool StartBatch(AActor* Interactor = nullptr);
	// 取货：实际取走 min(成品仓, Count) 件玻璃罐并从仓内扣
	// 除，返回实际取出数（仓空/Count<=0 返回 0，满包时集成
	// 方传 CapacityFor(GlassJarItemId) 结果 0 即不吞成品、
	// 剩余留炉）。本函数不入包，集成方拿到返回值后
	// AddItem(GlassJarItemId, 返回值)；万一入包仍有剩余，
	// 把剩余经 AddReadyGlassJars 退回成品仓。烧制中/破损时
	// 也可取。成功取走标脏。
	UFUNCTION(BlueprintCallable, Category = "Glassworks")
	int32 TakeGlassJars(int32 Count, AActor* Interactor = nullptr);
	// 往成品仓加货（入包剩余退回/调试注货）：钳到成品仓
	// 容量，返回实际加入件数
	UFUNCTION(BlueprintCallable, Category = "Glassworks")
	int32 AddReadyGlassJars(int32 Units);
	// 快进模拟若干真实秒（按检查间隔分步）：离线结算/调试/
	// 自动化验证用。bIgnorePauses=false 时按当前天气/破损
	// 状态半速或暂停（与定时器口径一致）；true 时假定晴天
	// 完好全速推进。
	UFUNCTION(BlueprintCallable, Category = "Glassworks")
	void SimulateSeconds(float Seconds, bool bIgnorePauses = false);
	// 立即重查天气/破损状态并刷视觉：集成方修理/造成耐久
	// 变化后调用可即时恢复/暂停，不必等下一拍；不调也行，
	// 定时器每拍现查。返回当前是否暂停（酸雨或破损）。
	UFUNCTION(BlueprintCallable, Category = "Glassworks")
	bool RefreshPauseState();

	UFUNCTION(BlueprintPure, Category = "Glassworks")
	ELDGlassworksBatchState GetBatchState() const { return BatchState; }
	// 是否烧制中（炉火未熄：含雨天半速与酸雨/破损暂停，
	// 夜间吸引与光源以此为准，见类注释）
	UFUNCTION(BlueprintPure, Category = "Glassworks")
	bool IsFiring() const
	{
		return BatchState == ELDGlassworksBatchState::Firing;
	}
	// 本批烧制剩余秒数（空炉恒 0；雨天半速时实际等待约为
	// 本值的两倍，状态文案已注明）
	UFUNCTION(BlueprintPure, Category = "Glassworks")
	float GetBatchRemainingSeconds() const
	{
		return IsFiring() ? FMath::Max(BatchRemainingSeconds, 0.f) : 0.f;
	}
	// 本批烧制进度 0..1（空炉返回 0）
	UFUNCTION(BlueprintPure, Category = "Glassworks")
	float GetBatchProgress01() const;
	// 成品仓玻璃罐待取件数
	UFUNCTION(BlueprintPure, Category = "Glassworks")
	int32 GetReadyGlassJarCount() const { return ReadyGlassJarCount; }
	// 成品仓还能再装几件（集成方开炉前判定/提示用）
	UFUNCTION(BlueprintPure, Category = "Glassworks")
	int32 GetFreeReadyCapacity() const
	{
		return FMath::Max(FMath::Max(ReadyCapacity, 1) - ReadyGlassJarCount, 0);
	}
	// 炉体是否破损（耐久 <= 破损线；现查耐久，修理后即恢复）
	UFUNCTION(BlueprintPure, Category = "Glassworks")
	bool IsBroken() const;
	// 是否正被酸雨暂停（缓存值，定时器/交互/开炉时刷新）
	UFUNCTION(BlueprintPure, Category = "Glassworks")
	bool IsAcidRainPaused() const { return bAcidRainPaused; }
	// 是否正被普通雨半速（缓存值；酸雨暂停时本项不单独成立，
	// 暂停优先，见 GetSpeedFactor）
	UFUNCTION(BlueprintPure, Category = "Glassworks")
	bool IsRainSlowed() const { return bRainSlowed && !bAcidRainPaused; }
	// 是否暂停烧制（酸雨或破损任一成立；普通雨半速不算暂停）
	UFUNCTION(BlueprintPure, Category = "Glassworks")
	bool IsPaused() const { return bAcidRainPaused || IsBroken(); }
	// 当前烧制速度系数：暂停 0、普通雨 RainSpeedFactor、
	// 其余 1（缓存天气 + 现查破损）
	UFUNCTION(BlueprintPure, Category = "Glassworks")
	float GetSpeedFactor() const;
	// 本炉夜间吸引加成上限（供主线光源吸引集成时调用，见
	// 类注释）：烧制中返回 AttractionBonus（满额 0.18），
	// 空炉恒 0。不含距离衰减与昼夜系数——距离衰减版见
	// GetLightAttractionBonusAt，昼夜系数/与篝火土窑烛台
	// 的叠加封顶归光源吸引组件；多座玻璃工坊集成方取 max
	// 不叠加。
	UFUNCTION(BlueprintPure, Category = "Glassworks|Light")
	float GetAttractionBonus() const
	{
		return IsFiring() ? FMath::Max(AttractionBonus, 0.f) : 0.f;
	}
	// 夜间光源吸引加成（同土窑同名接口）：未烧制恒 0；烧制
	// 中按 Location 与本工坊的水平距离在
	// AttractionFullRadius..AttractionOuterRadius 间线性衰减，
	// 返回 GetAttractionBonus() x 衰减系数。
	UFUNCTION(BlueprintPure, Category = "Glassworks|Light")
	float GetLightAttractionBonusAt(const FVector& Location) const;
	// 拆除守卫：空炉且成品仓空才可拆（建造组件
	// CanDemolishPiece 查，烧制中/有待取罐拒绝拆除防吞料吞货）
	UFUNCTION(BlueprintPure, Category = "Glassworks")
	bool CanDemolish() const
	{
		return !IsFiring() && ReadyGlassJarCount <= 0;
	}
	// 拆除被拒中文原因（可拆时为空串，集成方 Toast 直用）
	UFUNCTION(BlueprintPure, Category = "Glassworks")
	FString GetDemolishBlockReason() const;

	// 存档导出/导入（结构与未接入说明见
	// FLDGlassworksSaveData 注释）。ApplySave 不广播开炉/
	// 取货/状态事件，只恢复批状态/成品/耐久+重启定时器+刷
	// 视觉；GlassworksId 以本工坊配置/派生为准不被存档覆盖，
	// Location/Rotation 不传送（落点以建造重生/关卡为准）。
	// 须在 BeginPlay 之后调用（占位视觉在 BeginPlay 落地）。
	FLDGlassworksSaveData ExportSave() const;
	void ApplySave(const FLDGlassworksSaveData& Data);

private:
	// 现查天气影响并写缓存（普通雨半速/酸雨暂停两标记），
	// 不广播；返回当前是否暂停（酸雨或破损）
	bool RefreshWeatherCache();
	// 刷新合并暂停状态（天气缓存 + 破损现查），翻转时按
	// bBroadcast 广播 OnPausedChanged。返回当前是否暂停
	bool RefreshPausedCache(bool bBroadcast);
	// 解析关卡天气系统（弱引用缓存，同土窑口径；找不到返回
	// nullptr 按无雨处理，见类注释）
	ALDWeatherSystem* ResolveWeather();

	// 烧制定时器一拍：刷新天气/暂停状态、按速度系数推进
	// StepFiring 并按距离裁剪刷视觉；一批完成即停表（零轮询）
	void FiringCheck();
	// 推进 DeltaSeconds 的烧制（定时器与 SimulateSeconds
	// 共用，保证两条路径口径一致）：SpeedFactor 为 0（酸雨/
	// 破损暂停）不减剩余秒数，普通雨传 RainSpeedFactor 半速；
	// 一批完成入成品仓并广播、不标脏（见存档注释）
	void StepFiring(float DeltaSeconds, float SpeedFactor);
	// 按烧制状态启停 5 秒定时器（空炉零轮询；暂停期间保持
	// 跑表查酸雨停/修理恢复）
	void RefreshTimer();
	// 占位拼装落地：未指定正式网格的组件挂引擎基础形并染色
	//（BeginPlay 一次；基座 Mesh 正式网格不动）
	void EnsurePlaceholderVisuals();
	// 按批状态/成品仓/暂停/玩家距离刷熔体光/烟件/罐堆显隐与
	// 光源（交互/存取/近距定时器调用）
	void RefreshVisual();
	// 占位色写入（动态材质实例 Color/BaseColor/Tint 同名
	// 参数，与土窑占位色同口径；熔体光另写 EmissiveColor/
	// EmissiveIntensity，母材质无同名参数则无-op）
	void ApplyPlaceholderTint(UMaterialInstanceDynamic*& Mid,
		UStaticMeshComponent* MeshComp, const FLinearColor& Color,
		bool bEmissive = false);

	ELDGlassworksBatchState BatchState = ELDGlassworksBatchState::Idle;
	float BatchRemainingSeconds = 0.f;
	int32 ReadyGlassJarCount = 0;
	bool bRainSlowed = false;
	bool bAcidRainPaused = false;
	// 合并暂停状态缓存（酸雨或破损），翻转判定用
	bool bPausedCached = false;
	// 天气系统弱引用缓存（关卡单例，只在失效时全图找一次）
	TWeakObjectPtr<ALDWeatherSystem> Weather;
	// 占位动态材质（仅占位件创建；UPROPERTY 防 GC）。拼装件
	// 数组与布局表同序对应（基座 Mesh/炉口/熔体光/烟件/罐堆
	// 各一份）
	UPROPERTY(Transient)
	UMaterialInstanceDynamic* BaseTintMaterial = nullptr;
	UPROPERTY(Transient)
	TArray<UMaterialInstanceDynamic*> AssemblyTintMaterials;
	UPROPERTY(Transient)
	UMaterialInstanceDynamic* MouthTintMaterial = nullptr;
	UPROPERTY(Transient)
	UMaterialInstanceDynamic* MeltGlowTintMaterial = nullptr;
	UPROPERTY(Transient)
	TArray<UMaterialInstanceDynamic*> SmokeTintMaterials;
	UPROPERTY(Transient)
	UMaterialInstanceDynamic* PileTintMaterial = nullptr;

	FTimerHandle FiringTimer;
};

#pragma once
#include "CoreMinimal.h"
#include "LDBuildPiece.h" // FLDPreviewPartLayout（占位拼装/ghost 共用布局表）
#include "Systems/LDItemTypes.h" // FLDItemAmount（建造造价）
#include "TimerManager.h"
#include "LDStill.generated.h"

class UBoxComponent;
class UStaticMeshComponent;
class UMaterialInstanceDynamic;
class UPointLightComponent;
class ALDStill;

// 蒸馏器存档（纯数据，无 UObject 引用，与染坊
// FLDDyeVatSaveData 同口径，存档 v51 新增）：
// FLDWorldSaveData 加 TArray<FLDStillSaveData> Stills，
// ULDSaveSubsystem 收集侧全图按 StillId 去重 ExportSave、
// 恢复侧仅当 LoadedSaveVersion >= 51 且数组非空才按
// StillId 对号 ApplySave（旧档 <51 整段跳过、不拿默认值
// 覆盖活状态），恢复在建造组件 ImportFromSave 之后
// （自建件按建造记录同坐标重生、派生同一 StillId）。
// 空器同样入档防预置蒸馏器初始内容读档刷回。
// Location/Rotation/Health 与建造记录重叠仍登记：关卡
// 预置蒸馏器无建造记录靠它恢复耐久（ApplySave 不传送、
// 只钳 Health，同染坊口径）；自建件同刻导出一致。
// StillId 唯一标记：关卡预置填 Still_Camp_01；玩家自建
// 件 BeginPlay 按落点派生 Still_Built_<X>_<Y>（同染坊
// 口径，同落点叠放撞 Id 只捕获第一座）。
// bHasCurrentBatch/CurrentRemainingSeconds：本批剩余秒数
// 本身入档，离线蒸馏不结算、读档后从原值继续（同染坊
// 口径；剩余 0 且有本批 = 已蒸成但成品仓满暂留器内，
// 读档后取酒腾仓即入仓）。QueuedBatches 为排队批次数
// （不含在蒸本批；单配方无需存种类）。蒸馏进度推进不
// 标脏（5 秒一拍，标脏会让自动存周期写盘），靠下一次
// 存档捕获当刻值；投料/取酒动了背包、由各自路径标脏。
USTRUCT(BlueprintType)
struct LASTDAWN_API FLDStillSaveData
{
	GENERATED_BODY()
	UPROPERTY() FName StillId = NAME_None;
	UPROPERTY() FVector Location = FVector::ZeroVector;
	UPROPERTY() FRotator Rotation = FRotator::ZeroRotator;
	// -1 = 未记录（ApplySave 不覆盖当前耐久）
	UPROPERTY() float Health = -1.f;
	// 器内是否有在蒸本批
	UPROPERTY() bool bHasCurrentBatch = false;
	// 本批蒸馏剩余秒数（无本批恒 0；0 且有本批 = 蒸成待入仓）
	UPROPERTY() float CurrentRemainingSeconds = 0.f;
	// 排队批次数（不含在蒸本批）
	UPROPERTY() int32 QueuedBatches = 0;
	// 成品仓烈酒待取件数
	UPROPERTY() int32 ReadySpiritsCount = 0;
};

// 交互请求：玩家在距离内交互时广播，集成方（主角交互
// 分发）按状态分发单一交互键，优先级：破损走修理（建造
// 组件 RepairActorPiece，查 IsBroken）> 有待取烈酒先取酒
// （查背包 CapacityFor(SpiritsItemId) 再回调 TakeReady，
// 满包传 0 件、剩余留器不吞）> 投料（背包
// FermentedBrew >= BrewPerBatch 且 Charcoal >=
// CharcoalPerBatch 时 RemoveItem/ConsumeItems 原子扣除
// 后回调 LoadBatch，返回 false 时把扣除的发酵酿/木炭
// 全部退回背包；投料前也可先查 CanLoadBatch 拿中文
// 原因 Toast）> 状态 Toast。未绑定监听时 Interact 返回
// false 无动作（本类不直接碰背包，与染坊同口径）。
DECLARE_DYNAMIC_MULTICAST_DELEGATE_TwoParams(FOnLDStillInteractRequested, ALDStill*, Still, AActor*, Interactor);
// 投料成功：QueuedBatchCount 为投后排队批次数（不含在
// 蒸本批；投料即开蒸时本批不在队列内）
DECLARE_DYNAMIC_MULTICAST_DELEGATE_ThreeParams(FOnLDStillBatchLoaded, ALDStill*, Still, AActor*, Interactor, int32, QueuedBatchCount);
// 一批蒸馏完成入成品仓：ProducedCount 为本批入仓件数，
// ReadySpiritsCount 为入仓后待取总数。UI/音效提示听
// 这个，不轮询。成品仓满暂留器内时不广播，腾仓入仓
// 那一刻才广播。
DECLARE_DYNAMIC_MULTICAST_DELEGATE_ThreeParams(FOnLDStillBatchFinished, ALDStill*, Still, int32, ProducedCount, int32, ReadySpiritsCount);
// 取酒成功：TakenCount 为实际取走件数
DECLARE_DYNAMIC_MULTICAST_DELEGATE_ThreeParams(FOnLDStillReadyTaken, ALDStill*, Still, AActor*, Interactor, int32, TakenCount);
// 暂停状态翻转（true=破损/酸雨暂停蒸馏）：HUD 小字/提示
// 听这个，不轮询。
DECLARE_DYNAMIC_MULTICAST_DELEGATE_TwoParams(FOnLDStillPausedChanged, ALDStill*, Still, bool, bPaused);
// 蒸馏器状态整数变化（投料/一批完成/取酒）：UI 提示听
// 这个，蒸馏小数进度不广播防刷屏
DECLARE_DYNAMIC_MULTICAST_DELEGATE_OneParam(FOnLDStillStateChanged, ALDStill*, Still);

// ============================================================================
// 蒸馏器（营地设施，酿造下游；末世生存借玩法不抄素材）
// - 定位：发酵桶发酵酿 FermentedBrew（物品表已有）的
//   下游精馏：发酵酿 x2 + 木炭 Charcoal（物品表已有，
//   土窑产出）x1 炉火蒸馏 DistillSeconds 420 秒 -> 烈酒
//   Spirits x1（新物品，本批表尾登记）。两份浊酿蒸成一
//   份烈酒，木炭是炉火燃料（与陶器坊烧窑同燃料口径）。
//   烈酒饮用走既有餐食增益通道 ULDMealBuffComponent 新
//   种类 Fiery「烈酒暖身」：体力恢复 x1.8、300 秒并持续
//   回暖体温（照发酵酿壮行口径、强于壮行 x1.6，与壮行/
//   振奋取 max 不叠乘），即时回复走物品表 Restore* 由
//   既有 UseItemInSlot 结算；本类只管蒸馏、不另起增益
//   系统。腐败登记见 LDFoodSpoilageComponent（烈酒耐储
//   0.1/游戏小时，慢于发酵酿 0.3）。
// - 单器一批+排队料仓（染坊口径）：一器同时只蒸一批，
//   排队料仓 QueueCapacity 4 批（不含在蒸本批）自动
//   续蒸，投料不必等上一批蒸完。成品仓 ReadyCapacity
//   8 件；投料预留校验：现有成品 + 在蒸产出 + 排队
//   产出 + 新批产出 > 8 时拒绝投料（CanLoadBatch 给
//   中文原因），满仓不吞料、不溢出。蓝图改小容量等
//   异常下蒸成时仓内装不下，本批成品暂留器内
//   （IsWaitingForReadySpace），取酒腾仓后自动入仓续
//   蒸，不吞成品。取酒不必等蒸馏，蒸中/排队中也可取
//   走仓内已有烈酒；满包取酒不吞成品（见 TakeReady）。
// - 天气口径：普通雨不停（蒸馏器有顶盖冷凝管、炉火在
//   灶膛内，不套陶器坊雨天半速）；酸雨进行中（主角
//   ULDAcidRainComponent::IsAcidRaining，自查同陶器坊
//   口径）暂停蒸馏（酸雨腐蚀冷凝管/浇裂热陶罐，进度
//   保留、不吞料，酸雨停自动继续）。投料/取酒酸雨中
//   照常（投料先入排队、酸雨停才开蒸）。关卡无酸雨
//   组件时按无酸雨处理照常蒸馏（不锁死设施）。
// - 破损：耐久 <= BrokenHealthFraction（30%，同染坊破损
//   线口径）时蒸馏器破损——不能投料（CanLoadBatch/
//   LoadBatch 拒绝）、在蒸本批暂停（进度保留、不吞
//   料）、排队批次不开蒸，修理回破损线以上后自动恢复
//   （定时器每拍现查耐久，集成方修理后也可调
//   RefreshPauseState 立即对齐）。修理走建造组件
//   RepairPiece/RepairActorPiece，本类不另设 Repair
//   入口防双通道扣料。取酒破损时照常。
// - 炉火表现与夜间吸引：蒸馏中灶口炉火件 emissive 橙黄
//   + 单个 PointLightComponent 暖光（衰减半径
//   LightRadius 600cm、CastShadows 恒 false 全档不开
//   阴影，同陶器坊口径）+ 三块灰烟占位件（静态拼装、
//   无粒子、无闪烁定时器）；酸雨/破损暂停时炉火转暗红
//   （火未熄、只是进度停）。玩家远于 VisualCullDistance
//   时光源+烟件隐藏（蒸馏照常，靠近补显）。
//   夜间光源吸引已接入 ULDLightAttractionComponent 扫描
//   列（与篝火/烛光/窑火/烟火/玻璃工坊/榨油坊气味/陶
//   器坊各列取 max 不叠加，再加手电、1.75 封顶）：
//   IsDistilling()（本批蒸馏中，含酸雨/破损暂停——炉火
//   未熄吸引照常）、GetAttractionBonus()（蒸馏中返回
//   AttractionBonus 0.16、空器恒 0；介于陶器坊/土窑
//   0.15 与玻璃工坊 0.18 之间——小灶火略亮于陶窑）、
//   GetLightAttractionBonusAt(位置)（同陶器坊同名接口，
//   按距离衰减）。
// - 手机架构：不开 Tick。仅器内有本批或排队批次时跑
//   5 秒一拍（0.2Hz）定时器，首拍随机错峰；空器停表
//   零轮询（只有成品待取、蒸成待入仓也停表）。酸雨/
//   破损暂停期间保持跑表现查恢复。静默降级、不弹窗；
//   默认均衡档新增负载为蒸馏时一盏无阴影点光源+0.2Hz
//   定时器，战斗按钮/物品栏布局不动。
// - 建造接线：继承 ALDBuildPiece，造价 BuildCosts()
//   木板 Plank x6 + 废铁 Scrap x6 + 陶罐 ClayPot x1
//   （木架/冷却桶、废铁蒸馏锅与冷凝管、陶罐作接酒罐；
//   Id 均实查物品表存在，ClayPot 为陶器坊成品）、耐久
//   SuggestedMaxHealth 220（木铁件，高于染坊 200、
//   低于石砌陶器坊 280）。建造构件表 Still 行引用上述
//   静态表、PieceClass 显式指本类 C++ 路径；拆除守卫
//   查 CanDemolish（在蒸/排队/成品仓非空拒绝拆除，防
//   拆器吞料吞酒，原因走 GetDemolishBlockReason）；
//   ghost 实形布局走 GetPlaceholderPartLayouts 共用表。
// - 占位视觉不是白膜：石基座走继承的 Mesh 组件（石板+
//   灰褐染色，蓝图指定正式网格则不覆盖，也保证自建件
//   HasMesh 为真不被通用占位盒覆盖，同染坊口径）；
//   灶膛、两层蒸馏锅、锅盖、斜置冷凝管、冷却桶+桶箍、
//   出酒嘴、支架双柱、炭料箱为引擎基础形染色拼装常驻
//   （灰黄/锈褐/旧木低饱和末世色），灶口炉火光、烟件、
//   成品酒瓶堆随状态显隐。正式网格不染色（拼装件恒
//   染色，同染坊口径）。
// - 交互命名与主角对齐：主角 Interact 射线命中 HitBox
//   （Visibility 通道）后调本类 Interact，与染坊同签名
//   同口径；战斗按钮常驻、物品栏布局不受影响，反馈走
//   Toast Normal 不弹窗。
// ⚠️ 未编译验证（本机无 UE 环境），数值均为骨架值待真机手玩调。
// ============================================================================
UCLASS(Blueprintable)
class LASTDAWN_API ALDStill : public ALDBuildPiece
{
	GENERATED_BODY()
public:
	ALDStill();
	virtual void BeginPlay() override;
	virtual void EndPlay(const EEndPlayReason::Type EndPlayReason) override;

	// 建议建造造价（建造表行引用防漂移）：木板做木架/
	// 冷却桶、废铁做蒸馏锅/冷凝管、陶罐作接酒罐；Id 均
	// 实查物品表存在（Plank/Scrap/ClayPot）
	static TArray<FLDItemAmount> BuildCosts();
	// 建议耐久（与构造 MaxHealth 一致，建造表行用）
	static constexpr float SuggestedMaxHealth = 220.f;

	// 占位拼装布局表（石基座+灶膛+两层蒸馏锅+锅盖+冷凝
	// 管+冷却桶/桶箍+出酒嘴+支架+炭料箱，Cube 缩放口径）：
	// 本体构造期与建造 ghost 实形预览共用同一张表，预览
	// 形状与实放空器一致不漂移。不含灶口炉火光/烟件/成品
	// 酒瓶堆（空器无火无酒，预览与实放一致）。静态表只建
	// 一次，ghost 换构件时读表拼池内件、不新建 Actor。
	static const TArray<FLDPreviewPartLayout>& GetPlaceholderPartLayouts();

	// 拼装件（灶膛/蒸馏锅/锅盖/冷凝管/冷却桶等，构造期按
	// 布局表定形、BeginPlay 挂 Cube 染色；基座走继承的
	// Mesh 不在此数组）
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Still")
	TArray<UStaticMeshComponent*> AssemblyParts;
	// 灶口炉火光（emissive 橙黄占位，蒸馏中显示、酸雨/
	// 破损暂停转暗红；不在 ghost 布局表内）
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Still")
	UStaticMeshComponent* EmberGlowMesh = nullptr;
	// 烟件三块（灰色升腾示意，蒸馏中+玩家近距才显）
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Still")
	TArray<UStaticMeshComponent*> SmokeMeshes;
	// 成品酒瓶堆（器侧琥珀瓶堆，成品仓非空时显示）
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Still")
	UStaticMeshComponent* BottlePileMesh = nullptr;
	// 炉火暖色点光源（无阴影，仅蒸馏中+玩家近距才显）
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Still")
	UPointLightComponent* StillLight = nullptr;
	// 交互/阻挡盒：Visibility 供 Interact 射线命中、Pawn 防穿器
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Still")
	UBoxComponent* HitBox = nullptr;

	// 存档对号标记：关卡预置填唯一值（Still_Camp_01）；
	// 留空则 BeginPlay 按落点坐标派生（自建件口径，见存档注释）
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Still")
	FName StillId = NAME_None;
	// 交互距离（cm，与主角 InteractRange 350、染坊对齐）
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Still",
		meta = (ClampMin = "0.0"))
	float InteractRange = 350.f;
	// 光源/烟件裁剪距离（cm）：玩家远于此隐藏光源+烟件
	// （蒸馏照常，靠近补显；同陶器坊特效裁剪口径）
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Still",
		meta = (ClampMin = "0.0"))
	float VisualCullDistance = 6000.f;
	// 破损阈值（耐久比例）：<= 本值不能投料、蒸馏暂停
	// （同染坊 0.3 破损线口径）
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Still",
		meta = (ClampMin = "0.0", ClampMax = "1.0"))
	float BrokenHealthFraction = 0.3f;

	// 投料/产出物品 Id（FermentedBrew/Charcoal 物品表
	// 已有，Spirits 本批新登记物品表尾，见 Docs/Still.md）
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Still|Recipe")
	FName BrewItemId = FName(TEXT("FermentedBrew"));
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Still|Recipe")
	FName CharcoalItemId = FName(TEXT("Charcoal"));
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Still|Recipe")
	FName SpiritsItemId = FName(TEXT("Spirits"));
	// 每批投入发酵酿数
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Still|Recipe",
		meta = (ClampMin = "1"))
	int32 BrewPerBatch = 2;
	// 每批投入木炭数（炉火燃料）
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Still|Recipe",
		meta = (ClampMin = "1"))
	int32 CharcoalPerBatch = 1;
	// 每批产出烈酒数
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Still|Recipe",
		meta = (ClampMin = "1"))
	int32 SpiritsPerBatch = 1;
	// 每批蒸馏秒数（420 秒，压在发酵桶 480 秒之下：精馏
	// 比发酵快一档，见类注释）
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Still|Recipe",
		meta = (ClampMin = "1.0"))
	float DistillSeconds = 420.f;
	// 排队料仓容量（批，不含在蒸本批）
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Still|Recipe",
		meta = (ClampMin = "0"))
	int32 QueueCapacity = 4;
	// 成品仓容量（件）：投料预留校验见类注释
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Still|Recipe",
		meta = (ClampMin = "1"))
	int32 ReadyCapacity = 8;
	// 蒸馏检查间隔（秒）：默认 5 秒 = 0.2Hz，手机低频口径
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Still|Recipe",
		meta = (ClampMin = "1.0"))
	float CheckIntervalSeconds = 5.f;

	// 点光源强度（骨架值：陶器坊 480/半径 600，小灶火
	// 同档；真机夜景手玩后调）
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Still|Light",
		meta = (ClampMin = "0.0"))
	float LightIntensity = 500.f;
	// 点光源衰减半径（cm）：约 6m，只照亮器周一圈
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Still|Light",
		meta = (ClampMin = "0.0"))
	float LightRadius = 600.f;
	// 夜间光源吸引加成上限（蒸馏中+满额距离内，感知倍率
	// = 1 + 此值 x 距离衰减；0.16 介于陶器坊 0.15 与
	// 玻璃工坊 0.18 之间，见类注释）
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Still|Light",
		meta = (ClampMin = "0.0", ClampMax = "1.0"))
	float AttractionBonus = 0.16f;
	// 吸引满额半径（cm）：此内加成满额（贴着灶口才最显眼）
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Still|Light",
		meta = (ClampMin = "0.0"))
	float AttractionFullRadius = 200.f;
	// 吸引衰减外半径（cm）：此外加成为 0（略大于光照半径；
	// 须大于 FullRadius，填反时钳到满额半径+1 防除零）
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Still|Light",
		meta = (ClampMin = "0.0"))
	float AttractionOuterRadius = 750.f;

	UPROPERTY(BlueprintAssignable, Category = "Still")
	FOnLDStillInteractRequested OnStillInteractRequested;
	UPROPERTY(BlueprintAssignable, Category = "Still")
	FOnLDStillBatchLoaded OnBatchLoaded;
	UPROPERTY(BlueprintAssignable, Category = "Still")
	FOnLDStillBatchFinished OnBatchFinished;
	UPROPERTY(BlueprintAssignable, Category = "Still")
	FOnLDStillReadyTaken OnReadyTaken;
	UPROPERTY(BlueprintAssignable, Category = "Still")
	FOnLDStillPausedChanged OnPausedChanged;
	UPROPERTY(BlueprintAssignable, Category = "Still")
	FOnLDStillStateChanged OnStillStateChanged;

	// 统一交互入口（主角 Interact 射线命中本蒸馏器时调用，
	// 与染坊同签名；Interactor 传空按玩家 Pawn 算距离）。
	// 距离内且有监听时广播 OnStillInteractRequested 返回
	// true（集成方按修理/取酒/投料优先级分发，见委托
	// 注释）；超距/无监听返回 false 无动作，状态看
	// GetStatusText。
	UFUNCTION(BlueprintCallable, Category = "Still|Interact")
	bool Interact(AActor* Interactor);
	// HUD 状态行（中文，与集成方分发优先级一致：破损修理 >
	// 取烈酒 > 蒸馏中/排队（含酸雨暂停）> 投料）；文案暂为
	// 中文直写，未接本地化表
	UFUNCTION(BlueprintPure, Category = "Still|Interact")
	FText GetStatusText() const;
	// HUD 交互提示（与 GetStatusText 同文案，方便主角按既有
	// 建造件 GetInteractPrompt 命名统一调用）
	UFUNCTION(BlueprintPure, Category = "Still|Interact")
	FText GetInteractPrompt() const { return GetStatusText(); }

	// 投料预检：未破损、排队料仓未满、成品仓预留装得下
	// （现有+在蒸+排队+新批产出 <= ReadyCapacity）才为
	// true；OutReason 恒填中文原因（可投时为空串）供
	// Toast 直用。酸雨不拦投料（先排队、雨停开蒸）。不查
	// 背包发酵酿/木炭数（集成方查 CountItem）。
	UFUNCTION(BlueprintCallable, Category = "Still")
	bool CanLoadBatch(FString& OutReason) const;
	// 投料：一批入排队料仓（器空且未暂停时立即开蒸），返回
	// 是否成功。本函数不扣背包，集成方先查发酵酿/木炭
	// 数量、原子扣除后调用，返回 false 时把扣除的发酵酿/
	// 木炭全部退回背包（预检过 CanLoadBatch 后正常不会
	// 失败，防竞态兜底）。成功投料标脏合并自动存。
	UFUNCTION(BlueprintCallable, Category = "Still")
	bool LoadBatch(AActor* Interactor = nullptr);
	// 取酒：实际取走 min(成品仓内数, Count) 件并从仓内
	// 扣除，返回实际取出数（仓空/Count<=0 返回 0，满包时
	// 集成方传 CapacityFor(SpiritsItemId) 结果 0 即不吞
	// 烈酒、剩余留器）。本函数不入包，集成方拿到返回值后
	// AddItem(SpiritsItemId, 返回值)；万一入包仍有剩余，
	// 把剩余经 AddReady 退回成品仓。蒸馏中/破损时也可取；
	// 取酒腾仓后若有蒸成待入仓的本批，自动入仓续蒸。
	// 成功取走标脏。
	UFUNCTION(BlueprintCallable, Category = "Still")
	int32 TakeReady(int32 Count, AActor* Interactor = nullptr);
	// 往成品仓加酒（入包剩余退回/调试注酒）：钳到成品仓
	// 容量，返回实际加入件数
	UFUNCTION(BlueprintCallable, Category = "Still")
	int32 AddReady(int32 Units);
	// 快进模拟若干真实秒（按检查间隔分步）：离线结算/调试/
	// 自动化验证用。bIgnorePauses=false 时按当前破损/酸雨
	// 状态暂停（与定时器口径一致）；true 时假定完好无酸雨
	// 全速推进。排队批次在模拟内自动续蒸，成品仓满暂留
	// 器内则停步。
	UFUNCTION(BlueprintCallable, Category = "Still")
	void SimulateSeconds(float Seconds, bool bIgnorePauses = false);
	// 立即重查破损/酸雨状态并刷视觉：集成方修理/造成耐久
	// 变化后调用可即时恢复/暂停并开蒸排队批次，不必等下一
	// 拍；不调也行，定时器每拍现查。返回当前是否暂停。
	UFUNCTION(BlueprintCallable, Category = "Still")
	bool RefreshPauseState();

	// 是否器内有本批（蒸馏中或蒸成待入仓；破损/酸雨暂停含
	// 在内，进度停、料不退）
	UFUNCTION(BlueprintPure, Category = "Still")
	bool HasCurrentBatch() const { return bHasCurrentBatch; }
	// 是否正在蒸馏（本批在器内，含酸雨/破损暂停——炉火未
	// 熄，光源吸引扫描列查此口径，同陶器坊 IsFiring）
	UFUNCTION(BlueprintPure, Category = "Still")
	bool IsDistilling() const { return bHasCurrentBatch; }
	// 本批是否已蒸成但成品仓满暂留器内（取酒腾仓后自动入仓）
	UFUNCTION(BlueprintPure, Category = "Still")
	bool IsWaitingForReadySpace() const
	{
		return bHasCurrentBatch && CurrentRemainingSeconds <= 0.f;
	}
	// 本批蒸馏剩余秒数（无本批恒 0）
	UFUNCTION(BlueprintPure, Category = "Still")
	float GetCurrentRemainingSeconds() const
	{
		return bHasCurrentBatch
			? FMath::Max(CurrentRemainingSeconds, 0.f) : 0.f;
	}
	// 本批蒸馏进度 0..1（无本批返回 0）
	UFUNCTION(BlueprintPure, Category = "Still")
	float GetCurrentProgress01() const;
	// 排队料仓批次数（不含在蒸本批）
	UFUNCTION(BlueprintPure, Category = "Still")
	int32 GetQueuedBatchCount() const { return QueuedBatches; }
	// 成品仓待取烈酒件数
	UFUNCTION(BlueprintPure, Category = "Still")
	int32 GetReadyCount() const { return ReadySpiritsCount; }
	// 成品仓已预留件数（现有成品 + 在蒸本批产出 + 排队
	// 各批产出）：投料预检以此 + 新批产出 <= ReadyCapacity
	// 为准
	UFUNCTION(BlueprintPure, Category = "Still")
	int32 GetReservedReadyCount() const;
	// 器体是否破损（耐久 <= 破损线；现查耐久，修理后即恢复）
	UFUNCTION(BlueprintPure, Category = "Still")
	bool IsBroken() const;
	// 是否酸雨暂停（缓存值，定时器/交互/RefreshPauseState
	// 每拍现查主角酸雨组件对齐；普通雨不暂停）
	UFUNCTION(BlueprintPure, Category = "Still")
	bool IsAcidRainPaused() const { return bAcidRainPaused; }
	// 是否暂停蒸馏（破损或酸雨）
	UFUNCTION(BlueprintPure, Category = "Still")
	bool IsPaused() const { return bAcidRainPaused || IsBroken(); }
	// 本器原始吸引加成上限（蒸馏中 AttractionBonus、空器
	// 恒 0；光源吸引扫描列取 max 用）
	UFUNCTION(BlueprintPure, Category = "Still")
	float GetAttractionBonus() const
	{
		return IsDistilling()
			? FMath::Clamp(AttractionBonus, 0.f, 1.f) : 0.f;
	}
	// 按距离衰减后的吸引加成（同陶器坊同名接口：满额半径
	// 内满额、外半径处归零、中间线性）
	UFUNCTION(BlueprintPure, Category = "Still")
	float GetLightAttractionBonusAt(const FVector& Location) const;
	// 拆除守卫：器内无本批、排队料仓空、成品仓空才可拆
	// （建造组件 CanDemolishPiece 查，防拆器吞料吞酒）
	UFUNCTION(BlueprintPure, Category = "Still")
	bool CanDemolish() const
	{
		return !bHasCurrentBatch && QueuedBatches <= 0
			&& ReadySpiritsCount <= 0;
	}
	// 拆除被拒中文原因（可拆时为空串，集成方 Toast 直用）
	UFUNCTION(BlueprintPure, Category = "Still")
	FString GetDemolishBlockReason() const;

	// 存档导出/导入（结构见 FLDStillSaveData 注释）。
	// ApplySave 不广播投料/取酒/状态事件，只恢复本批/排队/
	// 成品/耐久+重启定时器+刷视觉；StillId 以本蒸馏器
	// 配置/派生为准不被存档覆盖，Location/Rotation 不
	// 传送（落点以建造重生/关卡为准）。须在 BeginPlay
	// 之后调用（占位视觉在 BeginPlay 落地）。
	FLDStillSaveData ExportSave() const;
	void ApplySave(const FLDStillSaveData& Data);

private:
	// 刷新合并暂停状态（破损现查+酸雨自查主角组件），翻转
	// 时按 bBroadcast 广播 OnPausedChanged。返回当前是否暂停
	bool RefreshPausedCache(bool bBroadcast);
	// 器空、未暂停、排队非空时取一批开蒸；返回是否开蒸了
	// 一批。开蒸不广播（投料/完成事件已覆盖状态变化）
	bool StartNextBatchIfIdle();
	// 本批蒸成入成品仓：仓内装得下才入仓并续蒸下一批，装
	// 不下留器等待（返回 false，不吞成品）。入仓广播
	// OnBatchFinished，不标脏（见存档注释）
	bool CollectFinishedBatch();

	// 蒸馏定时器一拍：刷新暂停状态、推进 StepDistilling 并
	// 刷视觉；器空且排队空即停表（零轮询）
	void DistillingCheck();
	// 推进 DeltaSeconds 的蒸馏（定时器与 SimulateSeconds
	// 共用，保证两条路径口径一致）：bPaused 时不减剩余
	// 秒数；本批蒸成入仓并自动续蒸下一批（剩余步进时长不
	// 带入下一批，与染坊单批口径一致、排队批次从下一拍计时）
	void StepDistilling(float DeltaSeconds, bool bPaused);
	// 按器内/排队状态启停 5 秒定时器（空器零轮询；破损/酸雨
	// 暂停期间保持跑表现查恢复，蒸成待入仓且无排队时停表
	// 等取酒腾仓）
	void RefreshTimer();
	// 占位拼装落地：未指定正式网格的组件挂引擎基础形并染色
	//（BeginPlay 一次；基座 Mesh 正式网格不动）
	void EnsurePlaceholderVisuals();
	// 按本批/排队/成品仓状态刷炉火光/烟件/酒瓶堆/点光源显隐
	void RefreshVisual();
	// 占位色写入（动态材质实例 Color/BaseColor/Tint 同名
	// 参数，与染坊占位色同口径；炉火光另写 EmissiveColor/
	// EmissiveIntensity，母材质无同名参数则无-op）
	void ApplyPlaceholderTint(UMaterialInstanceDynamic*& Mid,
		UStaticMeshComponent* MeshComp, const FLinearColor& Color,
		bool bEmissive = false);

	bool bHasCurrentBatch = false;
	float CurrentRemainingSeconds = 0.f;
	int32 QueuedBatches = 0;
	int32 ReadySpiritsCount = 0;
	// 酸雨暂停缓存（每拍自查主角酸雨组件对齐）
	bool bAcidRainPaused = false;
	// 合并暂停状态缓存（破损或酸雨），翻转判定用
	bool bPausedCached = false;
	// 占位动态材质（仅占位件创建；UPROPERTY 防 GC）。拼装件
	// 数组与布局表同序对应（基座 Mesh/炉火光/酒瓶堆各一份）
	UPROPERTY(Transient)
	UMaterialInstanceDynamic* BaseTintMaterial = nullptr;
	UPROPERTY(Transient)
	TArray<UMaterialInstanceDynamic*> AssemblyTintMaterials;
	UPROPERTY(Transient)
	UMaterialInstanceDynamic* EmberGlowTintMaterial = nullptr;
	UPROPERTY(Transient)
	TArray<UMaterialInstanceDynamic*> SmokeTintMaterials;
	UPROPERTY(Transient)
	UMaterialInstanceDynamic* BottlePileTintMaterial = nullptr;

	FTimerHandle DistillingTimer;
};

#pragma once
#include "CoreMinimal.h"
#include "LDBuildPiece.h" // FLDPreviewPartLayout（占位拼装/ghost 共用布局表）
#include "Systems/LDItemTypes.h" // FLDItemAmount（建造造价）
#include "TimerManager.h"
#include "LDOilPress.generated.h"

class UBoxComponent;
class UStaticMeshComponent;
class UMaterialInstanceDynamic;
class ALDOilPress;

// 压榨批状态（单槽一批，见类注释）：Idle 空槽可投料；
// Pressing 一批压榨中（不可中途加料/退料/取料）
UENUM(BlueprintType)
enum class ELDOilPressBatchState : uint8
{
	Idle     UMETA(DisplayName = "空槽"),
	Pressing UMETA(DisplayName = "压榨中")
};

// 榨油坊存档（纯数据，无 UObject 引用，与玻璃工坊
// FLDGlassworksSaveData 同口径）。待主线集成（建议存档
// v45）：FLDWorldSaveData 加 TArray<FLDOilPressSaveData>
// OilPresses，ULDSaveSubsystem 收集侧全图按 OilPressId
// 去重 ExportSave、恢复侧仅当 LoadedSaveVersion >= 45
// 且数组非空才按 OilPressId 对号 ApplySave（旧档整段
// 跳过、榨油坊保持关卡初始空槽，不拿默认值覆盖活状态），
// 恢复在建造组件 ImportFromSave 之后（自建件按建造记录
// 同坐标重生、派生同一 OilPressId）。空槽同样入档防预置
// 榨油坊初始内容读档刷回。
// Location/Rotation/Health 与建造记录重叠仍登记：关卡
// 预置榨油坊无建造记录靠它恢复耐久（ApplySave 不传送、
// 只钳 Health，同玻璃工坊口径）；自建件同刻导出一致。
// OilPressId 唯一标记：关卡预置填 OilPress_Camp_01；
// 玩家自建件 BeginPlay 按落点派生
// OilPress_Built_<X>_<Y>（同玻璃工坊口径，同落点叠放
// 撞 Id 只捕获第一座）。
// BatchState/BatchRemainingSeconds：压榨剩余秒数本身
// 入档，离线压榨不结算、读档后从原值继续（同玻璃工坊
// 口径）。压榨进度推进不标脏（5 秒一拍，标脏会让自动存
// 周期写盘），靠下一次存档捕获当刻值；投料/取油动了
// 背包、由各自路径标脏。
USTRUCT(BlueprintType)
struct LASTDAWN_API FLDOilPressSaveData
{
	GENERATED_BODY()
	UPROPERTY() FName OilPressId = NAME_None;
	UPROPERTY() FVector Location = FVector::ZeroVector;
	UPROPERTY() FRotator Rotation = FRotator::ZeroRotator;
	// -1 = 未记录（ApplySave 不覆盖当前耐久）
	UPROPERTY() float Health = -1.f;
	UPROPERTY() ELDOilPressBatchState BatchState =
		ELDOilPressBatchState::Idle;
	// 本批压榨剩余秒数（Idle 时恒 0）
	UPROPERTY() float BatchRemainingSeconds = 0.f;
	// 成品仓食用油待取件数
	UPROPERTY() int32 ReadyOilCount = 0;
};

// 交互请求：玩家在距离内交互时广播，集成方（主角交互分发）
// 按状态分发单一交互键，建议优先级：破损走修理（建造组件
// RepairPiece/RepairActorPiece，查 IsBroken）> 有待取食用油
// 先取货（查背包 CapacityFor(OilItemId) 再回调 TakeOil，
// 满包传 0 件、剩余留坊不吞）> 空槽投料（背包 CropSeed
// >= SeedsPerBatch 时 RemoveItem 扣除后回调 StartBatch，
// StartBatch 返回 false 时把扣除的种子全部退回背包；投料
// 前也可先查 CanStartBatch 拿中文原因 Toast）。压榨中无
// 可做动作，集成方 Toast 剩余时间（GetBatchRemainingSeconds，
// 酸雨暂停文案看 GetStatusText）。未绑定监听时 Interact
// 返回 false 无动作（本类不直接碰背包，与玻璃工坊同口径）。
DECLARE_DYNAMIC_MULTICAST_DELEGATE_TwoParams(FOnLDOilPressInteractRequested, ALDOilPress*, OilPress, AActor*, Interactor);
// 投料成功：SeedsSpent 为本批投入种子数
DECLARE_DYNAMIC_MULTICAST_DELEGATE_ThreeParams(FOnLDOilPressBatchStarted, ALDOilPress*, OilPress, AActor*, Interactor, int32, SeedsSpent);
// 一批压榨完成：OilProduced 为入成品仓食用油数，
// ReadyOilCount 为入仓后待取总数。UI/音效提示听这个，不轮询
DECLARE_DYNAMIC_MULTICAST_DELEGATE_ThreeParams(FOnLDOilPressBatchFinished, ALDOilPress*, OilPress, int32, OilProduced, int32, ReadyOilCount);
// 取货成功：TakenCount 为实际取走的食用油数
DECLARE_DYNAMIC_MULTICAST_DELEGATE_ThreeParams(FOnLDOilPressOilTaken, ALDOilPress*, OilPress, AActor*, Interactor, int32, TakenCount);
// 暂停状态翻转（true=酸雨或破损暂停压榨）：HUD 小字/提示
// 听这个，不轮询
DECLARE_DYNAMIC_MULTICAST_DELEGATE_TwoParams(FOnLDOilPressPausedChanged, ALDOilPress*, OilPress, bool, bPaused);
// 榨油坊状态整数变化（投料/一批完成/取油）：UI 提示听这个，
// 压榨小数进度不广播防刷屏
DECLARE_DYNAMIC_MULTICAST_DELEGATE_OneParam(FOnLDOilPressStateChanged, ALDOilPress*, OilPress);

// ============================================================================
// 榨油坊（营地设施，容器加工链；末世生存借玩法不抄素材）
// - 定位：作物种子 CropSeed（物品表已有，实查 Id
//   "CropSeed"，Resource/堆叠 50/0.05kg；来源草药育种配方
//   Herb x2 -> CropSeed x2、作物收获返种、游商常售）冷榨
//   成食用油 CookingOil（新物品，由主线在物品表登记，本类
//   只引用 FName("CookingOil")，集成点见 Docs/OilPress.md）。
//   实查物品表无油/脂肪类既有物品（只有汽油桶 GasCan 是
//   摩托燃料、不可食用不可榨），故产出新增不复用；原料也
//   无种子/坚果/脂肪掉落可选，CropSeed 是唯一既有种子类。
//   一批 SeedsPerBatch 3 种子 -> OilPerBatch 1 食用油，
//   压榨 PressingSeconds 300 秒（冷榨无燃料，时长压在玻璃
//   工坊 600 秒一半：无木炭成本、靠种子本身的机会成本——
//   3 种子本可播三茬，榨油与种植抢同一原料）。下游用途
//   （油炸食物/燃烧瓶油料变体）由主线按 Docs 集成清单落
//   配方，本类只负责产出。
// - 单槽一批（明确口径，选单槽不做多槽排队）：一坊同时只
//   压一批，压榨中不可加料续批、不可中途取料/退料——与
//   玻璃工坊单炉一批同口径，状态机/存档/拆除守卫全可照抄
//   既有设施，不为排队多养一层队列状态。成品仓上限
//   ReadyCapacity 10 件（= 十批产出）；仓内余量不足再装
//   一批（< 1）时不许投料（CanStartBatch 拒绝并给中文
//   原因），先取油腾仓——满仓停表不吞料、不溢出。取油不
//   必等下一批，压榨中也可取走仓内已有食用油；满包取货
//   不吞成品（见 TakeOil）。
// - 天气口径（与玻璃工坊不同，写死防漂移）：冷榨是木石
//   机械压榨、无火无炉温，普通雨不减速（坊体带顶棚示意，
//   雨淋不进压榨槽）；酸雨进行中（主角
//   ULDAcidRainComponent::IsAcidRaining）暂停压榨（酸雨
//   混入油料即整批报废，进度保留、不吞料，酸雨停自动
//   继续）。投料/取油雨天照常。关卡无酸雨组件时按无酸雨
//   处理照常压榨（不因缺组件锁死设施，同玻璃工坊口径）。
//   沙尘暴/雾不影响。本类不查普通雨天气系统，故不持有
//   ALDWeatherSystem 弱引用（比玻璃工坊少一处注入）。
// - 破损：耐久 <= BrokenHealthFraction（30%，同玻璃工坊/
//   土窑破损线口径）时坊体破损——不能投料（CanStartBatch/
//   StartBatch 拒绝）、压榨中破损则暂停压榨（进度保留、
//   不吞料），修理回破损线以上后自动恢复（定时器每拍现查
//   耐久，集成方修理后也可调 RefreshPauseState 立即对齐）。
//   修理走建造组件 RepairPiece/RepairActorPiece，本类不另
//   设 Repair 入口防双通道扣料。取油破损时照常。
// - 气味吸引（弱于炉火，评估结论）：冷榨无火无光，不进
//   光源吸引；但压榨中油脂气味外溢，感染者嗅觉可闻——
//   公开查询 IsPressing()、GetScentAttractionBonus()（本坊
//   原始气味吸引上限，压榨中返回 ScentAttractionBonus
//   0.06、空槽恒 0；弱于烛台光 0.10、土窑火 0.15、玻璃
//   工坊 0.18、篝火 0.30——油脂气味弱于明火，只在贴身
//   一圈成立）、GetScentAttractionBonusAt(位置)（按距离
//   衰减，满额 150cm/外沿 500cm，比炉火 200/750 更收敛）。
//   暂停（酸雨/破损）时油料仍在槽内敞着，气味照常（同
//   玻璃工坊「暂停只停进度不停火光」口径）。主线集成时在
//   ULDLightAttractionComponent 旁加一列气味扫描、与光源
//   加成取 max 不叠加（不与篝火双算），见 Docs；不集成
//   也不影响压榨玩法本身。
// - 手机架构：不开 Tick、无光源（冷榨零新增光源负载，
//   默认均衡档只多几块静态拼装件）。仅压榨中跑 5 秒一拍
//   （0.2Hz）定时器，首拍随机错峰；空槽停表零轮询（只有
//   成品待取也停表）。数值远距照常推进，距离裁剪只裁
//   油光/成品油堆显隐。静默降级、不弹窗。
// - 建造接线（待主线集成）：继承 ALDBuildPiece，造价
//   BuildCosts() 木板 Plank x8 + 废铁 Scrap x3 + 石头
//   Stone x2（木架压梁/槽体 + 废铁螺杆压盘 + 石磨盘压重）、
//   耐久 SuggestedMaxHealth 200（木石机械件，介于织布机
//   180 与熏肉架 200 同档，低于石砌玻璃工坊 320）。主线在
//   建造构件表加 OilPress 行引用上述静态表、PieceClass
//   显式指本类 C++ 路径；拆除守卫查 CanDemolish（压榨中或
//   成品仓非空拒绝拆除，防拆坊吞料吞货，原因走
//   GetDemolishBlockReason）；ghost 实形布局走
//   GetPlaceholderPartLayouts 共用表。
// - 占位视觉不是白膜：石基座走继承的 Mesh 组件（石板+
//   灰褐染色，蓝图指定正式网格则不覆盖，也保证自建件
//   HasMesh 为真不被通用占位盒覆盖，同玻璃工坊口径）；
//   木架双立柱+顶棚、压梁、螺杆、压盘、榨槽为引擎基础形
//   染色拼装常驻（灰黄/锈褐低饱和末世色），压榨槽油光面、
//   成品油堆随状态显隐。正式网格不染色（拼装件恒染色，
//   同玻璃工坊口径）。
// - 交互命名与主角对齐：主角 Interact 射线命中 HitBox
//   （Visibility 通道）后调本类 Interact，与玻璃工坊同
//   签名同口径；战斗按钮常驻、物品栏布局不受影响，反馈
//   走 Toast Normal 不弹窗。
// ⚠️ 未编译验证（本机无 UE 环境），数值均为骨架值待真机手玩调。
// ============================================================================
UCLASS(Blueprintable)
class LASTDAWN_API ALDOilPress : public ALDBuildPiece
{
	GENERATED_BODY()
public:
	ALDOilPress();
	virtual void BeginPlay() override;
	virtual void EndPlay(const EEndPlayReason::Type EndPlayReason) override;

	// 建议建造造价（主线建造表行引用防漂移）：木板做木架
	// 压梁/槽体、废铁做螺杆压盘、石头做压重磨盘；Id 均
	// 实查物品表存在（Plank/Scrap/Stone）
	static TArray<FLDItemAmount> BuildCosts();
	// 建议耐久（与构造 MaxHealth 一致，主线建造表行用）
	static constexpr float SuggestedMaxHealth = 200.f;

	// 占位拼装布局表（石基座+木架双立柱+顶棚+压梁+螺杆+
	// 压盘+榨槽，Cube 缩放口径）：本体构造期与建造 ghost
	// 实形预览共用同一张表，预览形状与实放空槽一致不漂移。
	// 不含槽内油光面/成品油堆（空槽无油，预览与实放一致）。
	// 静态表只建一次，ghost 换构件时读表拼池内件、不新建
	// Actor。
	static const TArray<FLDPreviewPartLayout>& GetPlaceholderPartLayouts();

	// 拼装件（木架立柱/顶棚/压梁/螺杆/压盘/榨槽，构造期按
	// 布局表定形、BeginPlay 挂 Cube 染色；基座走继承的 Mesh
	// 不在此数组）
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "OilPress")
	TArray<UStaticMeshComponent*> AssemblyParts;
	// 榨槽油光面（槽内深琥珀扁块，压榨中显示示意出油；
	// 不在 ghost 布局表内）
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "OilPress")
	UStaticMeshComponent* OilGlowMesh = nullptr;
	// 成品油堆（坊侧深琥珀油罐堆，成品仓非空时显示）
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "OilPress")
	UStaticMeshComponent* OilPileMesh = nullptr;
	// 交互/阻挡盒：Visibility 供 Interact 射线命中、Pawn 防穿坊
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "OilPress")
	UBoxComponent* HitBox = nullptr;

	// 存档对号标记：关卡预置填唯一值（OilPress_Camp_01）；
	// 留空则 BeginPlay 按落点坐标派生（自建件口径，见存档注释）
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "OilPress")
	FName OilPressId = NAME_None;
	// 交互距离（cm，与主角 InteractRange 350、玻璃工坊对齐）
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "OilPress",
		meta = (ClampMin = "0.0"))
	float InteractRange = 350.f;
	// 油光/成品油堆裁剪距离（cm）：玩家远于此隐藏状态件
	// （压榨照常，靠近补显；同玻璃工坊特效裁剪口径）
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "OilPress",
		meta = (ClampMin = "0.0"))
	float VisualCullDistance = 6000.f;
	// 破损阈值（耐久比例）：<= 本值不能投料、压榨暂停
	// （同玻璃工坊 0.3 破损线口径）
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "OilPress",
		meta = (ClampMin = "0.0", ClampMax = "1.0"))
	float BrokenHealthFraction = 0.3f;

	// 投料/产出物品 Id（CropSeed 物品表已有，实查确认；
	// CookingOil 为新物品，由主线在物品表登记，本类只引用
	// FName("CookingOil")，集成点见 Docs/OilPress.md）
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "OilPress|Recipe")
	FName SeedItemId = FName(TEXT("CropSeed"));
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "OilPress|Recipe")
	FName OilItemId = FName(TEXT("CookingOil"));
	// 每批投入作物种子数（单槽一批固定投料，见类注释）
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "OilPress|Recipe",
		meta = (ClampMin = "1"))
	int32 SeedsPerBatch = 3;
	// 每批产出食用油数
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "OilPress|Recipe",
		meta = (ClampMin = "1"))
	int32 OilPerBatch = 1;
	// 每批压榨秒数（300 秒冷榨，酸雨/破损暂停另计；
	// 普通雨不减速，见类注释）
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "OilPress|Recipe",
		meta = (ClampMin = "1.0"))
	float PressingSeconds = 300.f;
	// 成品仓容量（件）：仓内余量不足装下一批时不许投料
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "OilPress|Recipe",
		meta = (ClampMin = "1"))
	int32 ReadyCapacity = 10;
	// 压榨检查间隔（秒）：默认 5 秒 = 0.2Hz，手机低频口径
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "OilPress|Recipe",
		meta = (ClampMin = "1.0"))
	float CheckIntervalSeconds = 5.f;

	// 气味吸引加成上限（压榨中+满额距离内，感知倍率
	// = 1 + 此值 x 距离衰减；0.06 弱于烛台 0.10/土窑
	// 0.15/玻璃工坊 0.18/篝火 0.30，见类注释）
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "OilPress|Scent",
		meta = (ClampMin = "0.0", ClampMax = "1.0"))
	float ScentAttractionBonus = 0.06f;
	// 气味满额半径（cm）：此内加成满额（贴着榨槽才闻得清）
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "OilPress|Scent",
		meta = (ClampMin = "0.0"))
	float ScentFullRadius = 150.f;
	// 气味衰减外半径（cm）：此外加成为 0（比炉火可见
	// 范围 750 更收敛；须大于 FullRadius，填反时钳到
	// 满额半径+1 防除零）
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "OilPress|Scent",
		meta = (ClampMin = "0.0"))
	float ScentOuterRadius = 500.f;

	UPROPERTY(BlueprintAssignable, Category = "OilPress")
	FOnLDOilPressInteractRequested OnOilPressInteractRequested;
	UPROPERTY(BlueprintAssignable, Category = "OilPress")
	FOnLDOilPressBatchStarted OnBatchStarted;
	UPROPERTY(BlueprintAssignable, Category = "OilPress")
	FOnLDOilPressBatchFinished OnBatchFinished;
	UPROPERTY(BlueprintAssignable, Category = "OilPress")
	FOnLDOilPressOilTaken OnOilTaken;
	UPROPERTY(BlueprintAssignable, Category = "OilPress")
	FOnLDOilPressPausedChanged OnPausedChanged;
	UPROPERTY(BlueprintAssignable, Category = "OilPress")
	FOnLDOilPressStateChanged OnOilPressStateChanged;

	// 统一交互入口（主角 Interact 射线命中本榨油坊时调用，
	// 与玻璃工坊同签名；Interactor 传空按玩家 Pawn 算距离）。
	// 距离内且有监听时广播 OnOilPressInteractRequested 返回
	// true（集成方按修理/取油/投料优先级分发，见委托注释）；
	// 超距/无监听返回 false 无动作，状态看 GetStatusText。
	UFUNCTION(BlueprintCallable, Category = "OilPress|Interact")
	bool Interact(AActor* Interactor);
	// HUD 状态行（中文，与集成方分发优先级一致：破损修理 >
	// 取油 > 压榨中（含酸雨暂停）> 投料）；文案暂为中文
	// 直写，未接本地化表
	UFUNCTION(BlueprintPure, Category = "OilPress|Interact")
	FText GetStatusText() const;
	// HUD 交互提示（与 GetStatusText 同文案，方便主角按既有
	// 建造件 GetInteractPrompt 命名统一调用）
	UFUNCTION(BlueprintPure, Category = "OilPress|Interact")
	FText GetInteractPrompt() const { return GetStatusText(); }

	// 投料预检：空槽、未破损、成品仓装得下下一批才为 true；
	// OutReason 恒填中文原因（可投料时为空串）供 Toast 直用。
	// 不查背包种子数（集成方查 CountItem）。
	UFUNCTION(BlueprintCallable, Category = "OilPress")
	bool CanStartBatch(FString& OutReason) const;
	// 投料：投入一批（SeedsPerBatch 种子）开始压榨，返回
	// 是否成功。本函数不扣背包，集成方先查种子数、
	// RemoveItem 扣除后调用，返回 false 时把扣除的种子全部
	// 退回背包（预检过 CanStartBatch 后正常不会失败，防竞态
	// 兜底）。酸雨可投料（开后暂停等酸雨过去）。成功投料
	// 标脏合并自动存。
	UFUNCTION(BlueprintCallable, Category = "OilPress")
	bool StartBatch(AActor* Interactor = nullptr);
	// 取货：实际取走 min(成品仓, Count) 件食用油并从仓内
	// 扣除，返回实际取出数（仓空/Count<=0 返回 0，满包时
	// 集成方传 CapacityFor(OilItemId) 结果 0 即不吞成品、
	// 剩余留坊）。本函数不入包，集成方拿到返回值后
	// AddItem(OilItemId, 返回值)；万一入包仍有剩余，把剩余
	// 经 AddReadyOil 退回成品仓。压榨中/破损时也可取。
	// 成功取走标脏。
	UFUNCTION(BlueprintCallable, Category = "OilPress")
	int32 TakeOil(int32 Count, AActor* Interactor = nullptr);
	// 往成品仓加货（入包剩余退回/调试注货）：钳到成品仓
	// 容量，返回实际加入件数
	UFUNCTION(BlueprintCallable, Category = "OilPress")
	int32 AddReadyOil(int32 Units);
	// 快进模拟若干真实秒（按检查间隔分步）：离线结算/调试/
	// 自动化验证用。bIgnorePauses=false 时按当前酸雨/破损
	// 状态暂停（与定时器口径一致）；true 时假定无酸雨完好
	// 全速推进。
	UFUNCTION(BlueprintCallable, Category = "OilPress")
	void SimulateSeconds(float Seconds, bool bIgnorePauses = false);
	// 立即重查酸雨/破损状态并刷视觉：集成方修理/造成耐久
	// 变化后调用可即时恢复/暂停，不必等下一拍；不调也行，
	// 定时器每拍现查。返回当前是否暂停（酸雨或破损）。
	UFUNCTION(BlueprintCallable, Category = "OilPress")
	bool RefreshPauseState();

	UFUNCTION(BlueprintPure, Category = "OilPress")
	ELDOilPressBatchState GetBatchState() const { return BatchState; }
	// 是否压榨中（含酸雨/破损暂停——油料仍在槽内，气味
	// 吸引以此为准，见类注释）
	UFUNCTION(BlueprintPure, Category = "OilPress")
	bool IsPressing() const
	{
		return BatchState == ELDOilPressBatchState::Pressing;
	}
	// 本批压榨剩余秒数（空槽恒 0）
	UFUNCTION(BlueprintPure, Category = "OilPress")
	float GetBatchRemainingSeconds() const
	{
		return IsPressing() ? FMath::Max(BatchRemainingSeconds, 0.f) : 0.f;
	}
	// 本批压榨进度 0..1（空槽返回 0）
	UFUNCTION(BlueprintPure, Category = "OilPress")
	float GetBatchProgress01() const;
	// 成品仓食用油待取件数
	UFUNCTION(BlueprintPure, Category = "OilPress")
	int32 GetReadyOilCount() const { return ReadyOilCount; }
	// 成品仓还能再装几件（集成方投料前判定/提示用）
	UFUNCTION(BlueprintPure, Category = "OilPress")
	int32 GetFreeReadyCapacity() const
	{
		return FMath::Max(FMath::Max(ReadyCapacity, 1) - ReadyOilCount, 0);
	}
	// 坊体是否破损（耐久 <= 破损线；现查耐久，修理后即恢复）
	UFUNCTION(BlueprintPure, Category = "OilPress")
	bool IsBroken() const;
	// 是否正被酸雨暂停（缓存值，定时器/交互/投料时刷新）
	UFUNCTION(BlueprintPure, Category = "OilPress")
	bool IsAcidRainPaused() const { return bAcidRainPaused; }
	// 是否暂停压榨（酸雨或破损任一成立）
	UFUNCTION(BlueprintPure, Category = "OilPress")
	bool IsPaused() const { return bAcidRainPaused || IsBroken(); }
	// 当前压榨速度系数：暂停 0、其余 1（冷榨普通雨不
	// 减速，见类注释；缓存酸雨 + 现查破损）
	UFUNCTION(BlueprintPure, Category = "OilPress")
	float GetSpeedFactor() const;
	// 本坊气味吸引加成上限（供主线气味吸引集成时调用，见
	// 类注释）：压榨中返回 ScentAttractionBonus（满额
	// 0.06），空槽恒 0。不含距离衰减与昼夜系数——距离衰减
	// 版见 GetScentAttractionBonusAt，昼夜系数/与光源加成
	// 的取 max 归吸引组件；多座榨油坊集成方取 max 不叠加。
	UFUNCTION(BlueprintPure, Category = "OilPress|Scent")
	float GetScentAttractionBonus() const
	{
		return IsPressing() ? FMath::Max(ScentAttractionBonus, 0.f) : 0.f;
	}
	// 气味吸引加成（按距离衰减）：未压榨恒 0；压榨中按
	// Location 与本榨油坊的水平距离在
	// ScentFullRadius..ScentOuterRadius 间线性衰减，返回
	// GetScentAttractionBonus() x 衰减系数。
	UFUNCTION(BlueprintPure, Category = "OilPress|Scent")
	float GetScentAttractionBonusAt(const FVector& Location) const;
	// 拆除守卫：空槽且成品仓空才可拆（建造组件
	// CanDemolishPiece 查，压榨中/有待取油拒绝拆除防吞料吞货）
	UFUNCTION(BlueprintPure, Category = "OilPress")
	bool CanDemolish() const
	{
		return !IsPressing() && ReadyOilCount <= 0;
	}
	// 拆除被拒中文原因（可拆时为空串，集成方 Toast 直用）
	UFUNCTION(BlueprintPure, Category = "OilPress")
	FString GetDemolishBlockReason() const;

	// 存档导出/导入（结构与待接入说明见 FLDOilPressSaveData
	// 注释）。ApplySave 不广播投料/取货/状态事件，只恢复批
	// 状态/成品/耐久+重启定时器+刷视觉；OilPressId 以本坊
	// 配置/派生为准不被存档覆盖，Location/Rotation 不传送
	// （落点以建造重生/关卡为准）。须在 BeginPlay 之后调用
	// （占位视觉在 BeginPlay 落地）。
	FLDOilPressSaveData ExportSave() const;
	void ApplySave(const FLDOilPressSaveData& Data);

private:
	// 现查酸雨并写缓存，不广播；返回当前是否暂停（酸雨
	// 或破损）
	bool RefreshAcidRainCache();
	// 刷新合并暂停状态（酸雨缓存 + 破损现查），翻转时按
	// bBroadcast 广播 OnPausedChanged。返回当前是否暂停
	bool RefreshPausedCache(bool bBroadcast);

	// 压榨定时器一拍：刷新酸雨/暂停状态、按速度系数推进
	// StepPressing 并按距离裁剪刷视觉；一批完成即停表
	// （零轮询）
	void PressingCheck();
	// 推进 DeltaSeconds 的压榨（定时器与 SimulateSeconds
	// 共用，保证两条路径口径一致）：SpeedFactor 为 0（酸雨/
	// 破损暂停）不减剩余秒数；一批完成入成品仓并广播、
	// 不标脏（见存档注释）
	void StepPressing(float DeltaSeconds, float SpeedFactor);
	// 按批状态启停 5 秒定时器（空槽零轮询；暂停期间保持
	// 跑表查酸雨停/修理恢复）
	void RefreshTimer();
	// 占位拼装落地：未指定正式网格的组件挂引擎基础形并染色
	//（BeginPlay 一次；基座 Mesh 正式网格不动）
	void EnsurePlaceholderVisuals();
	// 按批状态/成品仓/玩家距离刷油光面/成品油堆显隐
	// （交互/存取/近距定时器调用）
	void RefreshVisual();
	// 占位色写入（动态材质实例 Color/BaseColor/Tint 同名
	// 参数，与玻璃工坊占位色同口径）
	void ApplyPlaceholderTint(UMaterialInstanceDynamic*& Mid,
		UStaticMeshComponent* MeshComp, const FLinearColor& Color);

	ELDOilPressBatchState BatchState = ELDOilPressBatchState::Idle;
	float BatchRemainingSeconds = 0.f;
	int32 ReadyOilCount = 0;
	bool bAcidRainPaused = false;
	// 合并暂停状态缓存（酸雨或破损），翻转判定用
	bool bPausedCached = false;
	// 占位动态材质（仅占位件创建；UPROPERTY 防 GC）。拼装件
	// 数组与布局表同序对应（基座 Mesh/油光面/成品油堆各一份）
	UPROPERTY(Transient)
	UMaterialInstanceDynamic* BaseTintMaterial = nullptr;
	UPROPERTY(Transient)
	TArray<UMaterialInstanceDynamic*> AssemblyTintMaterials;
	UPROPERTY(Transient)
	UMaterialInstanceDynamic* OilGlowTintMaterial = nullptr;
	UPROPERTY(Transient)
	UMaterialInstanceDynamic* PileTintMaterial = nullptr;

	FTimerHandle PressingTimer;
};

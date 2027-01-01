#pragma once
#include "CoreMinimal.h"
#include "LDBuildPiece.h" // FLDPreviewPartLayout（占位拼装/ghost 共用布局表）
#include "Systems/LDItemTypes.h" // FLDItemAmount（建造造价）
#include "TimerManager.h"
#include "LDDyeVat.generated.h"

class UBoxComponent;
class UStaticMeshComponent;
class UMaterialInstanceDynamic;
class ALDDyeVat;

// 染色批次种类：None 空缸/无此批；Cloth 布料批（Cloth+Herb
// -> DyedCloth 迷彩布）；Silk 丝绸批（SilkCloth+Herb ->
// DyedSilk 染色丝绸）。排队料仓与在染本批共用本枚举。
UENUM(BlueprintType)
enum class ELDDyeKind : uint8
{
	None  UMETA(DisplayName = "无"),
	Cloth UMETA(DisplayName = "布料染色"),
	Silk  UMETA(DisplayName = "丝绸染色")
};

// 染坊存档（纯数据，无 UObject 引用，与陶器坊
// FLDPotterySaveData 同口径）。
// ⚠️ 存档字段尚未接入、版本号未升（当前 CurrentSaveVersion
// 48，主线集成时预计升 v49，本批不擅自升版、不改存档文件）：
// 主线须在 FLDWorldSaveData 加
// TArray<FLDDyeVatSaveData> DyeVats，ULDSaveSubsystem 收集侧
// 全图按 DyeVatId 去重 ExportSave、恢复侧仅当
// LoadedSaveVersion >= 49 且数组非空才按 DyeVatId 对号
// ApplySave（旧档整段跳过、不拿默认值覆盖活状态），恢复在
// 建造组件 ImportFromSave 之后（自建件按建造记录同坐标重生、
// 派生同一 DyeVatId）。空缸同样入档防预置染坊初始内容读档
// 刷回。清单见 Docs/DyeVat.md §集成清单。
// Location/Rotation/Health 与建造记录重叠仍登记：关卡预置
// 染坊无建造记录靠它恢复耐久（ApplySave 不传送、只钳
// Health，同陶器坊口径）；自建件同刻导出一致。
// DyeVatId 唯一标记：关卡预置填 DyeVat_Camp_01；玩家自建件
// BeginPlay 按落点派生 DyeVat_Built_<X>_<Y>（同陶器坊口径，
// 同落点叠放撞 Id 只捕获第一座）。
// CurrentKind/CurrentRemainingSeconds：本批剩余秒数本身入档，
// 离线染色不结算、读档后从原值继续（同陶器坊口径；
// CurrentRemainingSeconds=0 且 CurrentKind!=None = 已染成但
// 成品仓满暂留缸内，读档后取货腾仓即入仓）。QueuedKinds 为
// 排队料仓批次顺序（不含在染本批）。染色进度推进不标脏
// （5 秒一拍，标脏会让自动存周期写盘），靠下一次存档捕获
// 当刻值；投料/取货动了背包、由各自路径标脏。
USTRUCT(BlueprintType)
struct LASTDAWN_API FLDDyeVatSaveData
{
	GENERATED_BODY()
	UPROPERTY() FName DyeVatId = NAME_None;
	UPROPERTY() FVector Location = FVector::ZeroVector;
	UPROPERTY() FRotator Rotation = FRotator::ZeroRotator;
	// -1 = 未记录（ApplySave 不覆盖当前耐久）
	UPROPERTY() float Health = -1.f;
	// 在染本批种类（None = 缸内无本批）
	UPROPERTY() ELDDyeKind CurrentKind = ELDDyeKind::None;
	// 本批染色剩余秒数（无本批恒 0；0 且有本批 = 染成待入仓）
	UPROPERTY() float CurrentRemainingSeconds = 0.f;
	// 排队料仓批次（按投料顺序，不含在染本批）
	UPROPERTY() TArray<ELDDyeKind> QueuedKinds;
	// 成品仓迷彩布待取件数
	UPROPERTY() int32 ReadyDyedClothCount = 0;
	// 成品仓染色丝绸待取件数
	UPROPERTY() int32 ReadyDyedSilkCount = 0;
};

// 交互请求：玩家在距离内交互时广播，集成方（主角交互分发）
// 按状态分发单一交互键，建议优先级：破损走修理（建造组件
// RepairPiece/RepairActorPiece，查 IsBroken）> 有待取成品先
// 取货（迷彩布、染色丝绸各查背包 CapacityFor(对应 Id) 再
// 回调 TakeReady，满包传 0 件、剩余留缸不吞；一键先取迷彩
// 布、再按一次取染色丝绸，或集成方一次两样都取）> 投料
// （背包 Cloth >= ClothPerBatch 且 Herb >= HerbPerClothBatch
// 时 RemoveItem 原子扣除后回调 LoadBatch(Cloth)，返回 false
// 时把扣除的布料/草药全部退回背包；无布料但有丝绸时同理走
// Silk 批——单键下丝绸批在无布料可投时才轮到，见
// Docs/DyeVat.md；投料前也可先查 CanLoadBatch 拿中文原因
// Toast）。未绑定监听时 Interact 返回 false 无动作（本类不
// 直接碰背包，与陶器坊同口径）。
DECLARE_DYNAMIC_MULTICAST_DELEGATE_TwoParams(FOnLDDyeVatInteractRequested, ALDDyeVat*, DyeVat, AActor*, Interactor);
// 投料成功：Kind 为本批种类，QueuedBatchCount 为投后排队
// 料仓批次数（不含在染本批；投料即开染时本批不在队列内）
DECLARE_DYNAMIC_MULTICAST_DELEGATE_FourParams(FOnLDDyeVatBatchLoaded, ALDDyeVat*, DyeVat, AActor*, Interactor, ELDDyeKind, Kind, int32, QueuedBatchCount);
// 一批染色完成入成品仓：Kind 为本批种类，ProducedCount 为
// 本批入仓件数，ReadyDyedClothCount/ReadyDyedSilkCount 为
// 入仓后两样待取总数。UI/音效提示听这个，不轮询。成品仓满
// 暂留缸内时不广播，腾仓入仓那一刻才广播。
DECLARE_DYNAMIC_MULTICAST_DELEGATE_FiveParams(FOnLDDyeVatBatchFinished, ALDDyeVat*, DyeVat, ELDDyeKind, Kind, int32, ProducedCount, int32, ReadyDyedClothCount, int32, ReadyDyedSilkCount);
// 取货成功：Kind 为取走的成品种类，TakenCount 为实际取走件数
DECLARE_DYNAMIC_MULTICAST_DELEGATE_FourParams(FOnLDDyeVatReadyTaken, ALDDyeVat*, DyeVat, AActor*, Interactor, ELDDyeKind, Kind, int32, TakenCount);
// 暂停状态翻转（true=破损暂停染色）：HUD 小字/提示听这个，
// 不轮询。染缸不发光、无天气口径，暂停只有破损一因。
DECLARE_DYNAMIC_MULTICAST_DELEGATE_TwoParams(FOnLDDyeVatPausedChanged, ALDDyeVat*, DyeVat, bool, bPaused);
// 染坊状态整数变化（投料/一批完成/取货）：UI 提示听这个，
// 染色小数进度不广播防刷屏
DECLARE_DYNAMIC_MULTICAST_DELEGATE_OneParam(FOnLDDyeVatStateChanged, ALDDyeVat*, DyeVat);

// ============================================================================
// 染坊（营地设施，纺织加工链；末世生存借玩法不抄素材）
// - 定位：织布机布料 Cloth（物品表已有）/丝绸 SilkCloth
//   （物品表已有）浸草药 Herb（物品表已有，草木染料）染成
//   迷彩布 DyedCloth / 染色丝绸 DyedSilk（新物品，本批表尾
//   登记）。布料批 ClothPerBatch 2 布 + HerbPerClothBatch 2
//   草药 -> DyedClothPerBatch 2 迷彩布，染 ClothDyeSeconds
//   300 秒；丝绸批 SilkPerBatch 1 丝绸 + HerbPerSilkBatch 2
//   草药 -> DyedSilkPerBatch 1 染色丝绸，染 SilkDyeSeconds
//   360 秒（丝绸贵重、浸染更久；压在织布机一织位 360 秒
//   同档、陶器坊烧制 480 秒之下——冷浸不烧窑）。无专用染料
//   物品，草药即染料，不新造染料 Id 抢草药的医疗用途之外
//   再给它纺织出口。下游已接通一条：迷彩布做迷彩外套
//   CamoJacket 配方（工作台，见 LDCraftingComponent）+
//   护甲表 Body 槽防御 8.5/耐久 100（介于布夹克 7/80 与
//   皮夹克 10/120，见 LDEquipmentComponent）。
//   ⚠️ 隐蔽加成未接：潜行系统 ULDStealthComponent 只有姿态
//   感知倍率（GetPerceptionMultiplier），无外部修正接口
//   （实查 LDStealthComponent.h，无 AddModifier 类入口），
//   本批不编造接口，迷彩外套先只做防御定位；待接方案见
//   Docs/DyeVat.md §隐蔽加成待接。染色丝绸下游（高级衣物/
//   游商高价）待办见 Docs，不假接。
// - 单缸一批+排队料仓（石磨磨坊料斗口径）：一缸同时只染一
//   批，排队料仓 QueueCapacity 4 批按投料顺序自动续染，
//   投料不必等上一批染完。成品仓 ReadyCapacity 12 件两样
//   成品共用；投料预留校验：成品仓现有 + 在染本批产出 +
//   排队各批产出 + 新批产出 > ReadyCapacity 时拒绝投料
//   （CanLoadBatch 给中文原因），满仓不吞料、不溢出。蓝图
//   改小容量等异常下染成时仓内装不下，本批成品暂留缸内
//   （IsWaitingForReadySpace），取货腾仓后自动入仓续染，
//   不吞成品。取货不必等染色，染中/排队中也可取走仓内
//   已有成品；满包取货不吞成品（见 TakeReady）。
// - 破损：耐久 <= BrokenHealthFraction（30%，同陶器坊破损
//   线口径）时染缸破损——不能投料（CanLoadBatch/LoadBatch
//   拒绝）、在染本批暂停（进度保留、不吞料）、排队批次不
//   开染，修理回破损线以上后自动恢复（定时器每拍现查耐久，
//   集成方修理后也可调 RefreshPauseState 立即对齐）。修理
//   走建造组件 RepairPiece/RepairActorPiece，本类不另设
//   Repair 入口防双通道扣料。取货破损时照常。天气不影响
//   冷浸染色（雨天/酸雨照常，不套陶器坊窑火口径）。
// - 手机架构：不开 Tick、无光源（染缸不发光，夜间不吸引
//   感染者，不接光源吸引扫描）。仅缸内有本批或排队批次时
//   跑 5 秒一拍（0.2Hz）定时器，首拍随机错峰；空缸停表零
//   轮询（只有成品待取也停表）。静默降级、不弹窗；默认
//   均衡档新增负载为零常驻（染中一台 0.2Hz 定时器）。
// - 建造接线（待主线集成，本批只给静态表）：继承
//   ALDBuildPiece，造价 BuildCosts() 木板 Plank x6 + 石头
//   Stone x6 + 纤维 Fiber x4（木箍染缸+晾布架、石基座、
//   纤维滤布/绑绳；量级与织布机 8/4/4、陶器坊石 8+板 4
//   同档）、耐久 SuggestedMaxHealth 200（木石件，高于织布
//   机 180、低于石砌陶器坊 280）。主线建造构件表加 DyeVat
//   行引用上述静态表、PieceClass 显式指本类 C++ 路径；拆除
//   守卫查 CanDemolish（在染/排队/成品仓非空拒绝拆除，防拆
//   缸吞料吞货，原因走 GetDemolishBlockReason）；ghost 实形
//   布局走 GetPlaceholderPartLayouts 共用表。清单见
//   Docs/DyeVat.md §集成清单。
// - 占位视觉不是白膜：石基座走继承的 Mesh 组件（石板+灰褐
//   染色，蓝图指定正式网格则不覆盖，也保证自建件 HasMesh
//   为真不被通用占位盒覆盖，同陶器坊口径）；染缸缸体（两层
//   木箍收分）、缸沿、晾布架（双立柱+横杆）、缸侧染料桶为
//   引擎基础形染色拼装常驻（灰黄/锈褐/灰绿低饱和末世色），
//   缸内染液面、晾架上迷彩布片随状态显隐。正式网格不染色
//   （拼装件恒染色，同陶器坊口径）。
// - 交互命名与主角对齐：主角 Interact 射线命中 HitBox
//   （Visibility 通道）后调本类 Interact，与陶器坊同签名同
//   口径；战斗按钮常驻、物品栏布局不受影响，反馈走 Toast
//   Normal 不弹窗。
// ⚠️ 未编译验证（本机无 UE 环境），数值均为骨架值待真机手玩调。
// ============================================================================
UCLASS(Blueprintable)
class LASTDAWN_API ALDDyeVat : public ALDBuildPiece
{
	GENERATED_BODY()
public:
	ALDDyeVat();
	virtual void BeginPlay() override;
	virtual void EndPlay(const EEndPlayReason::Type EndPlayReason) override;

	// 建议建造造价（建造表行引用防漂移）：木板做染缸缸体/
	// 晾布架、石头砌基座、纤维做滤布/绑绳；Id 均实查物品
	// 表存在（Plank/Stone/Fiber）
	static TArray<FLDItemAmount> BuildCosts();
	// 建议耐久（与构造 MaxHealth 一致，主线建造表行用）
	static constexpr float SuggestedMaxHealth = 200.f;

	// 占位拼装布局表（石基座+两层染缸缸体+缸沿+晾布架+
	// 染料桶，Cube 缩放口径）：本体构造期与建造 ghost 实形
	// 预览共用同一张表，预览形状与实放空缸一致不漂移。不含
	// 缸内染液面/晾架迷彩布片（空缸无液无布，预览与实放
	// 一致）。静态表只建一次，ghost 换构件时读表拼池内件、
	// 不新建 Actor。
	static const TArray<FLDPreviewPartLayout>& GetPlaceholderPartLayouts();

	// 拼装件（两层缸体/缸沿/晾布架立柱横杆/染料桶，构造期
	// 按布局表定形、BeginPlay 挂 Cube 染色；基座走继承的
	// Mesh 不在此数组）
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "DyeVat")
	TArray<UStaticMeshComponent*> AssemblyParts;
	// 缸内染液面（缸口内深灰绿液面，缸内有本批/排队批次时
	// 显示；不在 ghost 布局表内，预览空缸无液）
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "DyeVat")
	UStaticMeshComponent* DyeLiquidMesh = nullptr;
	// 晾架迷彩布片两块（灰绿迷彩色，有成品待取时显示；
	// 不在 ghost 布局表内，空缸无布）
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "DyeVat")
	TArray<UStaticMeshComponent*> HangingClothMeshes;
	// 交互/阻挡盒：Visibility 供 Interact 射线命中、Pawn 防穿缸
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "DyeVat")
	UBoxComponent* HitBox = nullptr;

	// 存档对号标记：关卡预置填唯一值（DyeVat_Camp_01）；
	// 留空则 BeginPlay 按落点坐标派生（自建件口径，见存档注释）
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "DyeVat")
	FName DyeVatId = NAME_None;
	// 交互距离（cm，与主角 InteractRange 350、陶器坊对齐）
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "DyeVat",
		meta = (ClampMin = "0.0"))
	float InteractRange = 350.f;
	// 破损阈值（耐久比例）：<= 本值不能投料、染色暂停
	// （同陶器坊 0.3 破损线口径）
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "DyeVat",
		meta = (ClampMin = "0.0", ClampMax = "1.0"))
	float BrokenHealthFraction = 0.3f;

	// 投料/产出物品 Id（Cloth/SilkCloth/Herb 物品表已有，
	// DyedCloth/DyedSilk 本批新登记物品表尾，见
	// Docs/DyeVat.md）
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "DyeVat|Recipe")
	FName ClothItemId = FName(TEXT("Cloth"));
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "DyeVat|Recipe")
	FName SilkClothItemId = FName(TEXT("SilkCloth"));
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "DyeVat|Recipe")
	FName HerbItemId = FName(TEXT("Herb"));
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "DyeVat|Recipe")
	FName DyedClothItemId = FName(TEXT("DyedCloth"));
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "DyeVat|Recipe")
	FName DyedSilkItemId = FName(TEXT("DyedSilk"));
	// 布料批投入布料数
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "DyeVat|Recipe",
		meta = (ClampMin = "1"))
	int32 ClothPerBatch = 2;
	// 布料批投入草药数（草木染料）
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "DyeVat|Recipe",
		meta = (ClampMin = "1"))
	int32 HerbPerClothBatch = 2;
	// 布料批产出迷彩布数
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "DyeVat|Recipe",
		meta = (ClampMin = "1"))
	int32 DyedClothPerBatch = 2;
	// 布料批染色秒数（300 秒冷浸，见类注释）
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "DyeVat|Recipe",
		meta = (ClampMin = "1.0"))
	float ClothDyeSeconds = 300.f;
	// 丝绸批投入丝绸数
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "DyeVat|Recipe",
		meta = (ClampMin = "1"))
	int32 SilkPerBatch = 1;
	// 丝绸批投入草药数（草木染料）
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "DyeVat|Recipe",
		meta = (ClampMin = "1"))
	int32 HerbPerSilkBatch = 2;
	// 丝绸批产出染色丝绸数
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "DyeVat|Recipe",
		meta = (ClampMin = "1"))
	int32 DyedSilkPerBatch = 1;
	// 丝绸批染色秒数（360 秒，贵重浸染更久，见类注释）
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "DyeVat|Recipe",
		meta = (ClampMin = "1.0"))
	float SilkDyeSeconds = 360.f;
	// 排队料仓容量（批，不含在染本批）
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "DyeVat|Recipe",
		meta = (ClampMin = "0"))
	int32 QueueCapacity = 4;
	// 成品仓容量（件，两样成品共用）：投料预留校验见类注释
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "DyeVat|Recipe",
		meta = (ClampMin = "1"))
	int32 ReadyCapacity = 12;
	// 染色检查间隔（秒）：默认 5 秒 = 0.2Hz，手机低频口径
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "DyeVat|Recipe",
		meta = (ClampMin = "1.0"))
	float CheckIntervalSeconds = 5.f;

	UPROPERTY(BlueprintAssignable, Category = "DyeVat")
	FOnLDDyeVatInteractRequested OnDyeVatInteractRequested;
	UPROPERTY(BlueprintAssignable, Category = "DyeVat")
	FOnLDDyeVatBatchLoaded OnBatchLoaded;
	UPROPERTY(BlueprintAssignable, Category = "DyeVat")
	FOnLDDyeVatBatchFinished OnBatchFinished;
	UPROPERTY(BlueprintAssignable, Category = "DyeVat")
	FOnLDDyeVatReadyTaken OnReadyTaken;
	UPROPERTY(BlueprintAssignable, Category = "DyeVat")
	FOnLDDyeVatPausedChanged OnPausedChanged;
	UPROPERTY(BlueprintAssignable, Category = "DyeVat")
	FOnLDDyeVatStateChanged OnDyeVatStateChanged;

	// 统一交互入口（主角 Interact 射线命中本染坊时调用，与
	// 陶器坊同签名；Interactor 传空按玩家 Pawn 算距离）。
	// 距离内且有监听时广播 OnDyeVatInteractRequested 返回
	// true（集成方按修理/取货/投料优先级分发，见委托注释）；
	// 超距/无监听返回 false 无动作，状态看 GetStatusText。
	UFUNCTION(BlueprintCallable, Category = "DyeVat|Interact")
	bool Interact(AActor* Interactor);
	// HUD 状态行（中文，与集成方分发优先级一致：破损修理 >
	// 取成品 > 染色中/排队 > 投料）；文案暂为中文直写，未接
	// 本地化表
	UFUNCTION(BlueprintPure, Category = "DyeVat|Interact")
	FText GetStatusText() const;
	// HUD 交互提示（与 GetStatusText 同文案，方便主角按既有
	// 建造件 GetInteractPrompt 命名统一调用）
	UFUNCTION(BlueprintPure, Category = "DyeVat|Interact")
	FText GetInteractPrompt() const { return GetStatusText(); }

	// 某批种类的投料/产出规格（集成方扣料/提示用，单一
	// 数据源防漂移）：OutInputItemId/OutInputCount 为主料
	// （布料或丝绸）、OutHerbCount 为草药数、
	// OutOutputItemId/OutOutputCount 为产出。Kind=None 返回
	// false 且出参清零。
	UFUNCTION(BlueprintPure, Category = "DyeVat")
	bool GetBatchRecipe(ELDDyeKind Kind, FName& OutInputItemId,
		int32& OutInputCount, int32& OutHerbCount,
		FName& OutOutputItemId, int32& OutOutputCount) const;
	// 投料预检：Kind 合法、未破损、排队料仓未满、成品仓
	// 预留装得下（现有+在染+排队+新批产出 <= ReadyCapacity）
	// 才为 true；OutReason 恒填中文原因（可投时为空串）供
	// Toast 直用。不查背包布料/丝绸/草药数（集成方查
	// CountItem）。
	UFUNCTION(BlueprintCallable, Category = "DyeVat")
	bool CanLoadBatch(ELDDyeKind Kind, FString& OutReason) const;
	// 投料：一批入排队料仓（缸空且未破损时立即开染），返回
	// 是否成功。本函数不扣背包，集成方先查主料/草药数量、
	// RemoveItem 原子扣除后调用，返回 false 时把扣除的
	// 主料/草药全部退回背包（预检过 CanLoadBatch 后正常
	// 不会失败，防竞态兜底）。成功投料标脏合并自动存。
	UFUNCTION(BlueprintCallable, Category = "DyeVat")
	bool LoadBatch(ELDDyeKind Kind, AActor* Interactor = nullptr);
	// 取货：实际取走 min(该成品仓内数, Count) 件并从仓内
	// 扣除，返回实际取出数（仓空/Count<=0/Kind=None 返回
	// 0，满包时集成方传 CapacityFor(对应成品 Id) 结果 0 即
	// 不吞成品、剩余留缸）。本函数不入包，集成方拿到返回值
	// 后 AddItem(对应成品 Id, 返回值)；万一入包仍有剩余，
	// 把剩余经 AddReady 退回成品仓。染色中/破损时也可取；
	// 取货腾仓后若有染成待入仓的本批，自动入仓续染。
	// 成功取走标脏。
	UFUNCTION(BlueprintCallable, Category = "DyeVat")
	int32 TakeReady(ELDDyeKind Kind, int32 Count, AActor* Interactor = nullptr);
	// 往成品仓加货（入包剩余退回/调试注货）：钳到成品仓
	// 共用容量，返回实际加入件数
	UFUNCTION(BlueprintCallable, Category = "DyeVat")
	int32 AddReady(ELDDyeKind Kind, int32 Units);
	// 快进模拟若干真实秒（按检查间隔分步）：离线结算/调试/
	// 自动化验证用。bIgnorePauses=false 时按当前破损状态
	// 暂停（与定时器口径一致）；true 时假定完好全速推进。
	// 排队批次在模拟内自动续染，成品仓满暂留缸内则停步。
	UFUNCTION(BlueprintCallable, Category = "DyeVat")
	void SimulateSeconds(float Seconds, bool bIgnorePauses = false);
	// 立即重查破损状态并刷视觉：集成方修理/造成耐久变化后
	// 调用可即时恢复/暂停并开染排队批次，不必等下一拍；不调
	// 也行，定时器每拍现查。返回当前是否暂停（破损）。
	UFUNCTION(BlueprintCallable, Category = "DyeVat")
	bool RefreshPauseState();

	// 在染本批种类（None = 缸内无本批）
	UFUNCTION(BlueprintPure, Category = "DyeVat")
	ELDDyeKind GetCurrentKind() const { return CurrentKind; }
	// 是否缸内有本批（染色中或染成待入仓；破损暂停含在内，
	// 进度停、料不退）
	UFUNCTION(BlueprintPure, Category = "DyeVat")
	bool HasCurrentBatch() const { return CurrentKind != ELDDyeKind::None; }
	// 本批是否已染成但成品仓满暂留缸内（取货腾仓后自动入仓）
	UFUNCTION(BlueprintPure, Category = "DyeVat")
	bool IsWaitingForReadySpace() const
	{
		return HasCurrentBatch() && CurrentRemainingSeconds <= 0.f;
	}
	// 本批染色剩余秒数（无本批恒 0）
	UFUNCTION(BlueprintPure, Category = "DyeVat")
	float GetCurrentRemainingSeconds() const
	{
		return HasCurrentBatch()
			? FMath::Max(CurrentRemainingSeconds, 0.f) : 0.f;
	}
	// 本批染色进度 0..1（无本批返回 0）
	UFUNCTION(BlueprintPure, Category = "DyeVat")
	float GetCurrentProgress01() const;
	// 排队料仓批次数（不含在染本批）
	UFUNCTION(BlueprintPure, Category = "DyeVat")
	int32 GetQueuedBatchCount() const { return QueuedKinds.Num(); }
	// 成品仓待取件数（按种类；Kind=None 返回两样合计）
	UFUNCTION(BlueprintPure, Category = "DyeVat")
	int32 GetReadyCount(ELDDyeKind Kind) const;
	// 成品仓两样合计待取件数
	UFUNCTION(BlueprintPure, Category = "DyeVat")
	int32 GetTotalReadyCount() const
	{
		return ReadyDyedClothCount + ReadyDyedSilkCount;
	}
	// 成品仓已预留件数（现有成品 + 在染本批产出 + 排队各批
	// 产出）：投料预检以此 + 新批产出 <= ReadyCapacity 为准
	UFUNCTION(BlueprintPure, Category = "DyeVat")
	int32 GetReservedReadyCount() const;
	// 缸体是否破损（耐久 <= 破损线；现查耐久，修理后即恢复）
	UFUNCTION(BlueprintPure, Category = "DyeVat")
	bool IsBroken() const;
	// 是否暂停染色（破损；染液不发光、无天气暂停）
	UFUNCTION(BlueprintPure, Category = "DyeVat")
	bool IsPaused() const { return IsBroken(); }
	// 拆除守卫：缸内无本批、排队料仓空、成品仓空才可拆
	// （建造组件 CanDemolishPiece 查，防拆缸吞料吞货）
	UFUNCTION(BlueprintPure, Category = "DyeVat")
	bool CanDemolish() const
	{
		return !HasCurrentBatch() && QueuedKinds.IsEmpty()
			&& GetTotalReadyCount() <= 0;
	}
	// 拆除被拒中文原因（可拆时为空串，集成方 Toast 直用）
	UFUNCTION(BlueprintPure, Category = "DyeVat")
	FString GetDemolishBlockReason() const;

	// 存档导出/导入（结构与未接入说明见
	// FLDDyeVatSaveData 注释）。ApplySave 不广播投料/取货/
	// 状态事件，只恢复本批/排队/成品/耐久+重启定时器+刷
	// 视觉；DyeVatId 以本染坊配置/派生为准不被存档覆盖，
	// Location/Rotation 不传送（落点以建造重生/关卡为准）。
	// 须在 BeginPlay 之后调用（占位视觉在 BeginPlay 落地）。
	FLDDyeVatSaveData ExportSave() const;
	void ApplySave(const FLDDyeVatSaveData& Data);

private:
	// 某批种类的产出件数（None 恒 0）
	int32 OutputCountForKind(ELDDyeKind Kind) const;
	// 某批种类的染色总秒数（None 恒 0）
	float DyeSecondsForKind(ELDDyeKind Kind) const;
	// 刷新合并暂停状态（破损现查），翻转时按 bBroadcast
	// 广播 OnPausedChanged。返回当前是否暂停
	bool RefreshPausedCache(bool bBroadcast);
	// 缸空、未破损、排队非空时取队首开染；返回是否开染了
	// 一批。开染不广播（投料/完成事件已覆盖状态变化）
	bool StartNextBatchIfIdle();
	// 本批染成入成品仓：仓内装得下才入仓并续染下一批，
	// 装不下留缸等待（返回 false，不吞成品）。入仓广播
	// OnBatchFinished，不标脏（见存档注释）
	bool CollectFinishedBatch();

	// 染色定时器一拍：刷新暂停状态、推进 StepDyeing 并刷
	// 视觉；缸空且排队空即停表（零轮询）
	void DyeingCheck();
	// 推进 DeltaSeconds 的染色（定时器与 SimulateSeconds
	// 共用，保证两条路径口径一致）：bPaused 时不减剩余秒数；
	// 本批染成入仓并自动续染下一批（剩余步进时长不带入
	// 下一批，与陶器坊单批口径一致、排队批次从下一拍计时）
	void StepDyeing(float DeltaSeconds, bool bPaused);
	// 按缸内/排队状态启停 5 秒定时器（空缸零轮询；破损暂停
	// 期间保持跑表现查修理恢复，染成待入仓且无排队时停表
	// 等取货腾仓）
	void RefreshTimer();
	// 占位拼装落地：未指定正式网格的组件挂引擎基础形并染色
	//（BeginPlay 一次；基座 Mesh 正式网格不动）
	void EnsurePlaceholderVisuals();
	// 按本批/排队/成品仓状态刷染液面/晾布片显隐
	void RefreshVisual();
	// 占位色写入（动态材质实例 Color/BaseColor/Tint 同名
	// 参数，与陶器坊占位色同口径；无同名参数则无-op）
	void ApplyPlaceholderTint(UMaterialInstanceDynamic*& Mid,
		UStaticMeshComponent* MeshComp, const FLinearColor& Color);

	ELDDyeKind CurrentKind = ELDDyeKind::None;
	float CurrentRemainingSeconds = 0.f;
	TArray<ELDDyeKind> QueuedKinds;
	int32 ReadyDyedClothCount = 0;
	int32 ReadyDyedSilkCount = 0;
	// 合并暂停状态缓存（破损），翻转判定用
	bool bPausedCached = false;
	// 占位动态材质（仅占位件创建；UPROPERTY 防 GC）。拼装件
	// 数组与布局表同序对应（基座 Mesh/染液面/晾布片各一份）
	UPROPERTY(Transient)
	UMaterialInstanceDynamic* BaseTintMaterial = nullptr;
	UPROPERTY(Transient)
	TArray<UMaterialInstanceDynamic*> AssemblyTintMaterials;
	UPROPERTY(Transient)
	UMaterialInstanceDynamic* LiquidTintMaterial = nullptr;
	UPROPERTY(Transient)
	TArray<UMaterialInstanceDynamic*> HangingClothTintMaterials;

	FTimerHandle DyeingTimer;
};

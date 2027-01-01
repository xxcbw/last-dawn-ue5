#pragma once
#include "CoreMinimal.h"
#include "LDBuildPiece.h" // FLDPreviewPartLayout（占位拼装/ghost 共用布局表）
#include "Systems/LDItemTypes.h" // FLDItemAmount（建造造价）
#include "TimerManager.h"
#include "LDWaterTank.generated.h"

class UBoxComponent;
class UStaticMeshComponent;
class UMaterialInstanceDynamic;
class ALDWaterTank;

// 注水水质分类（按物品 Id 判定，见 ClassifyWaterItemId）：
// 储水罐只存净水，浑水/未知物品注入口一律拒绝（见类注释）。
UENUM(BlueprintType)
enum class ELDWaterTankWaterKind : uint8
{
	Clean,  // 净水（CleanWater，可入罐）
	Dirty,  // 浑水（DirtyWater，拒绝：先净化再存）
	Unknown // 非水物品/未知 Id（拒绝）
};

// 注水拒绝原因（TryFillByItemId 返回结构里带，集成方转 Toast
// 文案用 GetFillRejectReasonText，不各自编文案）。
UENUM(BlueprintType)
enum class ELDWaterTankFillRejectReason : uint8
{
	None,                 // 未拒绝（已注水，含部分注满）
	Full,                 // 罐已满，1 份也注不进
	DirtyWaterNotAllowed, // 浑水不许入罐（防污染整罐净水）
	UnknownWaterKind,     // 非水物品/未知 Id
	InvalidAmount         // 注水份数 <= 0
};

// 按物品 Id 注水的结果（纯数据）：AddedUnits 为实际注入的整数
// 份（满罐/拒绝时 0，部分注满时 < 请求份数，剩余留背包不吞）；
// RejectReason 仅在 AddedUnits==0 时有意义，部分注满为 None。
USTRUCT(BlueprintType)
struct LASTDAWN_API FLDWaterTankFillResult
{
	GENERATED_BODY()
	UPROPERTY(BlueprintReadOnly) int32 AddedUnits = 0;
	UPROPERTY(BlueprintReadOnly)
	ELDWaterTankFillRejectReason RejectReason =
		ELDWaterTankFillRejectReason::None;
};

// 储水罐存档（纯数据，无 UObject 引用，与织布机
// FLDLoomSaveData / 雨水收集器 FLDRainCollectorSaveData 同口径）。
// ⚠️ 尚未接入存档：主线集成时升存档版本，在 FLDWorldSaveData
// 加 TArray<FLDWaterTankSaveData> WaterTanks，ULDSaveSubsystem
// 收集侧全图按 TankId 去重 ExportState、恢复侧仅当
// LoadedSaveVersion >= 新版本且数组非空才按 TankId 对号
// ImportState（旧档整段跳过、储水罐保持关卡初始状态，不拿默认
// 值覆盖活状态），恢复在建造组件 ImportFromSave 之后（自建罐
// 按建造记录同坐标重生、派生同一 TankId）。空罐同样入档防预置
// 罐初始存水读档刷回。
// Location/Rotation/Health 与建造记录重叠仍登记：关卡预置罐无
// 建造记录靠它恢复耐久（ImportState 不传送、只校验落点偏差并
// 钳 Health，同织布机口径）；自建罐同刻导出一致。
// TankId 唯一标记：关卡预置填 WaterTank_Camp_01；玩家自建件
// BeginPlay 按落点派生 WaterTank_Built_<X>_<Y>（同织布机口径，
// 同落点叠放撞 Id 只捕获第一台）。
// 存水量 StoredWaterUnits 为小数份（1 份 = 1 个 CleanWater
// 物品量，同雨水收集器/灌溉塔水量口径）：玩家存取走整数份、
// 灌溉抽水走小数份，罐内余量可以是小数，存档原样存小数不取整
// （取整会凭空吞/涨水）。漏水连续推进不标脏（破损时每小时游戏
// 时扣 1 份，标脏会让自动存周期写盘，同雨水收集器蓄水口径），
// 靠下一次存档捕获当刻值；玩家注水/取水动了背包、由各自路径
// 标脏。离线漏水不结算：存存水量与漏水进度本身，读档后从原值
// 继续（同织布机离线织造口径）。
USTRUCT(BlueprintType)
struct LASTDAWN_API FLDWaterTankSaveData
{
	GENERATED_BODY()
	UPROPERTY() FName TankId = NAME_None;
	UPROPERTY() FVector Location = FVector::ZeroVector;
	UPROPERTY() FRotator Rotation = FRotator::ZeroRotator;
	// -1 = 未记录（ImportState 不覆盖当前耐久）
	UPROPERTY() float Health = -1.f;
	// 存水量（份，小数；1 份 = 1 个 CleanWater，钳 0..容量恢复）
	UPROPERTY() float StoredWaterUnits = 0.f;
	// 漏水进度 0..1（攒满 1 漏 1 份，见类注释；旧档无此字段
	// 取默认 0，最多多漏/少漏不到 1 份，不影响存水量本身）
	UPROPERTY() float LeakProgress01 = 0.f;
};

// 交互请求：玩家在距离内交互时广播，集成方（主角交互分发）按
// 状态分发单一交互键（建议优先级见 Docs/WaterTank.md §5.2：
// 破损修理 > 身带净水且罐未满先注水 > 取水）。注水：集成方查
// 背包 CleanWater 件数后回调 TryFillCleanWater（或按 Id 走
// TryFillByItemId，水质判定在本类），按返回实际份数扣包——满罐
// 返回 0 不扣、部分注满只扣实际注入份数，剩余留背包不吞。取水：
// 先查背包 CapacityFor(CleanWaterItemId) 再回调
// TryTakeCleanWater（容量），满包传 0 份、罐内水留罐不吞。未
// 绑定监听时 Interact 返回 false 无动作（本类不直接碰背包，
// 与织布机同口径）。
DECLARE_DYNAMIC_MULTICAST_DELEGATE_TwoParams(FOnLDWaterTankInteractRequested, ALDWaterTank*, Tank, AActor*, Interactor);
// 注水成功（整数份）：AddedUnits 为实际注入份数
DECLARE_DYNAMIC_MULTICAST_DELEGATE_ThreeParams(FOnLDWaterTankWaterDeposited, ALDWaterTank*, Tank, AActor*, Interactor, int32, AddedUnits);
// 取水成功（整数份）：TakenUnits 为实际取走份数
DECLARE_DYNAMIC_MULTICAST_DELEGATE_ThreeParams(FOnLDWaterTankWaterTaken, ALDWaterTank*, Tank, AActor*, Interactor, int32, TakenUnits);
// 存水整数份变化（注水/取水/灌溉抽水跨整数/漏水扣份）：UI 水位
// 提示听这个，不轮询；小数变化不广播防刷屏（同雨水收集器口径）
DECLARE_DYNAMIC_MULTICAST_DELEGATE_TwoParams(FOnLDWaterTankLevelChanged, ALDWaterTank*, Tank, float, Fill01);
// 漏水状态翻转（true=破损漏水中）：HUD 小字/提示听这个，不轮询
DECLARE_DYNAMIC_MULTICAST_DELEGATE_TwoParams(FOnLDWaterTankLeakingChanged, ALDWaterTank*, Tank, bool, bLeaking);

// ============================================================================
// 储水罐（营地蓄水设施，净水仓储；末世生存对标《明日之后》
// 营地储水玩法，只借玩法不抄素材）
// - 定位：净水 CleanWater（物品表已有，篝火烧开/净水器产出）
//   原本只能堆背包/箱子，储水罐给营地一个 20 份净水蓄水池
//   （= CleanWater 一格堆叠上限，同雨水收集器容量口径）：
//   玩家把净水整份存入、整份取走；灌溉塔可按小数份精确抽水
//   （TryDrawWater），不再被整数抽水口逼着带内置缓冲水箱。
//   本类不产水、不净化：雨水收集器的浑水、净水器的产出都要
//   经玩家/集成方转运入罐（灌溉抽水顺序建议见 Docs §5.4）。
// - 水质守卫：只存净水。按物品 Id 注水的入口 TryFillByItemId
//   对 DirtyWater 浑水与未知 Id 一律拒绝并返回原因枚举
//   （FLDWaterTankFillResult.RejectReason + 说明文案接口
//   GetFillRejectReasonText），防一桶浑水污染整罐净水。小数
//   接口 TryAddWater(float) 是净水专用口（调用方保证来源是
//   净水，如灌溉塔退回净水余水），雨水收集器的浑水不得直接
//   调它灌入（须先净化，见 Docs §4 对齐点）。
// - 存取口径（不吞不扣）：注水/取水都返回实际份数。满罐注水
//   返回 0（集成方不扣包）、部分注满只注到容量上限（剩余留
//   背包）；空罐取水返回 0、满包时集成方传容量 0 同样返回 0
//   （水留罐）。小数抽/注同样钳到罐内余量/剩余容量返回实际值。
// - 破损漏水：耐久 <= BrokenHealthFraction（30%，同织布机/
//   雨水收集器破损线）时罐体开裂漏水：每 GameHourSeconds
//   （默认 50 秒 = 一天 20 分钟口径下的 1 游戏小时）漏 1 份，
//   只扣罐内存水、不外溢（不生成地面水洼/不污染周边，漏掉的
//   水直接损失）；修回破损线以上停漏并清零未攒满的漏水进度
//   （裂口已封）。破损时注水/取水照常（先把水取走不受罐体
//   状态挡），交互优先走修理分发（查 IsBroken）。
// - 手机架构：不开 Tick。仅罐内有水时跑 10 秒一拍（0.1Hz，
//   同雨水收集器）定时器查破损并推进漏水进度，首拍随机错峰；
//   空罐停表零轮询。水位条是罐体侧面静态缩放件，只在存取/
//   抽水/漏水扣份时刷新（无 Tick、无动态光、无阴影），数值
//   远距照常推进（漏水不因玩家走远暂停，同雨水收集器蓄水
//   口径），静默降级不弹窗；默认均衡档新增负载可忽略。
// - 建造接线（待主线集成）：继承 ALDBuildPiece，造价
//   BuildCosts() 木板 Plank x10 + 废铁 Scrap x8 + 纤维
//   Fiber x2（木板做支架台面、废铁做锈铁罐体与阀门、纤维做
//   密封绑扎；高于雨水收集器 6/5/3——这是密封净水罐不是开敞
//   集雨桶）、耐久 240（厚铁罐体+木支架，营地重型仓储设施，
//   高于灌溉塔 220）。主线在建造构件表加 WaterTank 行引用
//   上述静态表、PieceClass 显式指本类 C++ 路径；拆除守卫查
//   CanDemolish（罐内有水拒绝拆除，防拆罐吞水）；ghost 实形
//   布局走 GetPlaceholderPartLayouts 共用表。
// - 占位视觉不是白膜：底座台面走继承的 Mesh 组件（木台板+
//   木褐染色，蓝图指定正式网格则不覆盖，也保证自建件
//   HasMesh 为真不被通用占位盒覆盖，同织布机口径）；锈铁
//   罐体/罐盖/双道箍带、四腿木支架+横撑、出水管+阀门为引擎
//   基础形染色拼装常驻（灰黄低饱和末世色，罐体锈褐、破损时
//   转深锈色）；正面侧边水位条随存量缩放显隐（灰蓝低饱和，
//   空罐隐藏），阀门下漏水渍条仅漏水时显示。正式网格不染色
//   （拼装件恒染色，同织布机口径）。
// - 交互命名与主角对齐：主角 ALDPlayerCharacter::Interact()
//   射线命中 HitBox（Visibility 通道）后调本类 Interact，与
//   织布机/雨水收集器同签名同口径；战斗按钮常驻、物品栏布局
//   不受影响，反馈走 Toast Normal 不弹窗。
// ⚠️ 未编译验证（本机无 UE 环境），数值均为骨架值待真机手玩调。
// ============================================================================
UCLASS(Blueprintable)
class LASTDAWN_API ALDWaterTank : public ALDBuildPiece
{
	GENERATED_BODY()
public:
	ALDWaterTank();
	virtual void BeginPlay() override;
	virtual void EndPlay(const EEndPlayReason::Type EndPlayReason) override;

	// 建议建造造价（主线建造表行引用防漂移）：木板做支架台面、
	// 废铁做锈铁罐体/阀门、纤维做密封绑扎；Id 均实查物品表
	// 存在（Plank 木板 / Scrap 废铁 / Fiber 纤维）
	static TArray<FLDItemAmount> BuildCosts();
	// 建议耐久（与构造 MaxHealth 一致，主线建造表行用）
	static constexpr float SuggestedMaxHealth = 240.f;

	// 占位拼装布局表（底座台面+四腿支架+横撑+锈铁罐体/罐盖/
	// 双箍带+出水管/阀门/水位槽，Cube 缩放口径）：本体构造期
	// 与建造 ghost 实形预览共用同一张表，预览形状与实放空罐
	// 一致不漂移。不含水位条/漏水渍（空罐无水位、完好无渍，
	// 预览与实放一致）。静态表只建一次，ghost 换构件时读表
	// 拼池内件、不新建 Actor。
	static const TArray<FLDPreviewPartLayout>& GetPlaceholderPartLayouts();

	// 拼装件（支架/罐体/箍带/阀门等，构造期按布局表定形、
	// BeginPlay 挂 Cube 染色；底座台面走继承的 Mesh 组件
	// 不在此数组）
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "WaterTank")
	TArray<UStaticMeshComponent*> AssemblyParts;
	// 水位条（罐体正面侧边竖条，随存量缩放高度、空罐隐藏，
	// 见 RefreshVisual；纯静态缩放、无 Tick）
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "WaterTank")
	UStaticMeshComponent* WaterLevelMesh = nullptr;
	// 漏水渍条（阀门下方深色竖条，仅破损漏水且罐内有水时
	// 显示，静态显隐无粒子，手机口径）
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "WaterTank")
	UStaticMeshComponent* LeakStainMesh = nullptr;
	// 交互/阻挡盒：Visibility 供 Interact 射线命中、Pawn 防穿罐
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "WaterTank")
	UBoxComponent* HitBox = nullptr;

	// 存档对号标记：关卡预置填唯一值（WaterTank_Camp_01）；
	// 留空则 BeginPlay 按落点坐标派生（自建件口径，见存档注释）
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "WaterTank")
	FName TankId = NAME_None;
	// 交互距离（cm，与主角 InteractRange 350、织布机对齐）
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "WaterTank",
		meta = (ClampMin = "0.0"))
	float InteractRange = 350.f;

	// 容量上限（份）：20 = CleanWater 一格堆叠上限（同雨水
	// 收集器容量口径，存满一罐正好一格净水）
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "WaterTank|Water",
		meta = (ClampMin = "1.0"))
	float CapacityUnits = 20.f;
	// 开局预置存水（份）：关卡预置罐可预置少量净水作教学锚点；
	// 读档后以存档为准不重刷
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "WaterTank|Water",
		meta = (ClampMin = "0.0"))
	float InitialWaterUnits = 0.f;
	// 存取的净水物品 Id（物品表已有 CleanWater）
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "WaterTank|Water")
	FName CleanWaterItemId = TEXT("CleanWater");
	// 拒绝入罐的浑水物品 Id（物品表已有 DirtyWater，水质判定用）
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "WaterTank|Water")
	FName DirtyWaterItemId = TEXT("DirtyWater");
	// 漏水检查间隔（秒）：默认 10 秒 = 0.1Hz，手机低频口径
	//（同雨水收集器 CheckIntervalSeconds）
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "WaterTank|Water",
		meta = (ClampMin = "1.0"))
	float CheckIntervalSeconds = 10.f;
	// 1 游戏小时的真实秒数：一天 20 分钟（1200 秒）/24 = 50 秒。
	// 破损漏水每攒满 1 游戏小时漏 1 份（见类注释）
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "WaterTank|Water",
		meta = (ClampMin = "1.0"))
	float GameHourSeconds = 50.f;
	// 破损阈值（耐久比例）：<= 本值漏水、交互走修理分发
	//（同织布机/雨水收集器 0.3 破损线口径）
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "WaterTank",
		meta = (ClampMin = "0.0", ClampMax = "1.0"))
	float BrokenHealthFraction = 0.3f;

	UPROPERTY(BlueprintAssignable, Category = "WaterTank")
	FOnLDWaterTankInteractRequested OnTankInteractRequested;
	UPROPERTY(BlueprintAssignable, Category = "WaterTank")
	FOnLDWaterTankWaterDeposited OnWaterDeposited;
	UPROPERTY(BlueprintAssignable, Category = "WaterTank")
	FOnLDWaterTankWaterTaken OnWaterTaken;
	UPROPERTY(BlueprintAssignable, Category = "WaterTank")
	FOnLDWaterTankLevelChanged OnWaterLevelChanged;
	UPROPERTY(BlueprintAssignable, Category = "WaterTank")
	FOnLDWaterTankLeakingChanged OnLeakingChanged;

	// 统一交互入口（主角 Interact 射线命中本罐时调用，与织布机
	// 同签名；Interactor 传空按玩家 Pawn 算距离）。距离内且有
	// 监听时广播 OnTankInteractRequested 返回 true（集成方按
	// 修理/注水/取水优先级分发，见委托注释）；超距/无监听返回
	// false 无动作，状态看 GetStatusText。
	UFUNCTION(BlueprintCallable, Category = "WaterTank|Interact")
	bool Interact(AActor* Interactor);
	// HUD 状态行（中文，与集成方分发优先级一致：破损漏水修理 >
	// 存取水量；含存量/容量与漏水警告）；文案暂为中文直写，
	// 未接本地化表
	UFUNCTION(BlueprintPure, Category = "WaterTank|Interact")
	FText GetStatusText() const;
	// HUD 交互提示（与 GetStatusText 同文案，方便主角按既有
	// 建造件 GetInteractPrompt 命名统一调用）
	UFUNCTION(BlueprintPure, Category = "WaterTank|Interact")
	FText GetInteractPrompt() const { return GetStatusText(); }

	// 水质判定：物品 Id 是净水/浑水/未知（集成方注水前可先查，
	// TryFillByItemId 内部也走这里，两处口径一致）
	UFUNCTION(BlueprintPure, Category = "WaterTank|Water")
	ELDWaterTankWaterKind ClassifyWaterItemId(FName ItemId) const;
	// 注水拒绝原因说明文案（集成方转 Toast 用；None 时为空）
	UFUNCTION(BlueprintPure, Category = "WaterTank|Water")
	static FText GetFillRejectReasonText(ELDWaterTankFillRejectReason Reason);

	// 注净水（整数份，玩家存水口）：实际注入
	// min(请求份数, 剩余容量整数份) 并返回注入份数（满罐/
	// 请求<=0 返回 0 不扣包，部分注满只注到上限、剩余留背包
	// 不吞）。本函数不扣背包，集成方按返回值扣
	// CleanWaterItemId 件数。破损时可注（注进去会漏，状态
	// 文案已警告）。成功注入标脏合并自动存。
	UFUNCTION(BlueprintCallable, Category = "WaterTank|Water")
	int32 TryFillCleanWater(int32 Units, AActor* Interactor);
	// 按物品 Id 注水（水质守卫口）：净水走 TryFillCleanWater
	// 语义；浑水/未知 Id 一律拒绝（AddedUnits=0 + 原因枚举，
	// 罐内水量不变、不扣包）；满罐注净水返回 Full 原因。
	// 集成方拿着任意水物品交互时走这里，不必自己判水质。
	UFUNCTION(BlueprintCallable, Category = "WaterTank|Water")
	FLDWaterTankFillResult TryFillByItemId(FName ItemId, int32 Units,
		AActor* Interactor);
	// 取净水（整数份，玩家取水口）：实际取走
	// min(可取整数份, MaxUnits) 并从罐内扣除，返回取走份数
	//（空罐/MaxUnits<=0 返回 0，满包时集成方传 CapacityFor
	// 结果 0 即不吞水、剩余留罐）。本函数不入包，集成方拿到
	// 返回值后 AddItem(CleanWaterItemId, 返回值)；万一入包
	// 仍有剩余，把剩余经 TryFillCleanWater 退回罐内。成功
	// 取走标脏合并自动存。
	UFUNCTION(BlueprintCallable, Category = "WaterTank|Water")
	int32 TryTakeCleanWater(int32 MaxUnits, AActor* Interactor);

	// 小数抽水（灌溉塔等设施抽水口，净水）：实际抽走
	// min(请求份数, 罐内余量) 并从罐内扣除，返回实际抽走
	// 份数（小数，空罐/请求<=0 返回 0）。与灌溉塔现有抽水
	// 口径对齐点：1 份 = 1 个 CleanWater 物品量（同
	// FLDIrrigationSaveData.StoredWaterUnits 注释口径）、
	// 返回实际值不编造水量、抽多少扣多少；灌溉塔可按本拍
	// 实耗精确抽小数份，不必再向上取整抽整数份进内置水箱
	// 缓冲（其 RefillTank 整数抽水口径可保留作雨水收集器/
	// 净水器兜底）。不广播取水事件、不标脏（设施连续抽水
	// 同雨水收集器蓄水/灌溉塔耗水口径，靠下一次存档捕获
	// 当刻值；跨整数份时广播 OnWaterLevelChanged 供 UI）。
	// 破损漏水时照常可抽（先把水用掉好过漏掉）。
	UFUNCTION(BlueprintCallable, Category = "WaterTank|Water")
	float TryDrawWater(float Units);
	// 小数注水（设施退水/转运口，净水专用）：实际注入
	// min(请求份数, 剩余容量) 并返回实际注入份数（小数，
	// 满罐/请求<=0 返回 0 不吞）。⚠️ 调用方保证来源是净水
	//（如灌溉塔 DrainStoredWater 退回净水余水）；雨水收集器
	// 的浑水禁止直接调本口灌入，须先经净化（水质守卫在
	// TryFillByItemId，本口不查来源）。不广播注水事件、
	// 不标脏（口径同 TryDrawWater）。
	UFUNCTION(BlueprintCallable, Category = "WaterTank|Water")
	float TryAddWater(float Units);

	// 快进模拟若干真实秒（按检查间隔分步推进漏水）：离线
	// 结算/调试/自动化验证用。bIgnoreBroken=false 时按当前
	// 破损状态漏水（与定时器口径一致）；true 时假定罐体完好
	// 不漏（并清漏水进度，同修理口径）。
	UFUNCTION(BlueprintCallable, Category = "WaterTank|Water")
	void SimulateSeconds(float Seconds, bool bIgnoreBroken = false);
	// 立即重查漏水状态（破损现查）并刷视觉：集成方修理/造成
	// 耐久变化后调用可即时停漏/起漏，不必等下一拍；不调也行，
	// 定时器每拍现查。返回当前是否漏水中。
	UFUNCTION(BlueprintCallable, Category = "WaterTank|Water")
	bool RefreshLeakState();

	// 存水量（份，小数；存档/集成 Getter）
	UFUNCTION(BlueprintPure, Category = "WaterTank|Water")
	float GetStoredWaterUnits() const { return StoredWaterUnits; }
	// 存水量直写（存档恢复/集成/调试 Setter）：钳到 0..容量，
	// 刷水位视觉并按有无水启停漏水定时器；不广播注水/取水
	// 事件、不标脏（调用方负责，防读档直写触发自动存，同
	// 灌溉塔 SyncDurability 口径）。正常玩法存取走
	// TryFillCleanWater/TryTakeCleanWater/TryDrawWater/
	// TryAddWater，不要拿本口绕过实际份数语义。
	UFUNCTION(BlueprintCallable, Category = "WaterTank|Water")
	void SetStoredWaterUnits(float Units);
	// 可取整数份（小数余量不算一份净水，玩家取水判定用）
	UFUNCTION(BlueprintPure, Category = "WaterTank|Water")
	int32 GetTakeableUnits() const;
	// 还能注几整份（玩家注水判定/提示用；小数抽水后剩余容量
	// 可能带小数，整份注水只认整数部分）
	UFUNCTION(BlueprintPure, Category = "WaterTank|Water")
	int32 GetFreeWholeUnits() const;
	UFUNCTION(BlueprintPure, Category = "WaterTank|Water")
	float GetFill01() const;
	UFUNCTION(BlueprintPure, Category = "WaterTank|Water")
	bool IsFull() const
	{
		return StoredWaterUnits >= FMath::Max(CapacityUnits, 1.f);
	}
	UFUNCTION(BlueprintPure, Category = "WaterTank|Water")
	bool IsEmpty() const { return StoredWaterUnits <= 0.01f; }
	// 罐体是否破损（耐久 <= 破损线；现查耐久，修理后即恢复）
	UFUNCTION(BlueprintPure, Category = "WaterTank")
	bool IsBroken() const;
	// 是否漏水中（破损且罐内有水；空罐破损无水可漏不算漏）
	UFUNCTION(BlueprintPure, Category = "WaterTank|Water")
	bool IsLeaking() const { return IsBroken() && !IsEmpty(); }
	// 拆除守卫：罐内无水才可拆（建造组件 CanDemolishPiece
	// 查，非空拒绝拆除防拆罐吞水，同雨水收集器口径）
	UFUNCTION(BlueprintPure, Category = "WaterTank")
	bool CanDemolish() const { return IsEmpty(); }
	// 拆除被拒原因（建造组件 CanDemolishPiece 转文案，同织布机
	// GetDemolishBlockReason 口径；可拆时为空）
	FString GetDemolishBlockReason() const
	{
		if (!CanDemolish())
		{
			return FString::Printf(
				TEXT("储水罐里还有净水 %.1f 份，先取走再拆"),
				StoredWaterUnits);
		}
		return FString();
	}

	// 存档导出/导入（结构与接入说明见 FLDWaterTankSaveData
	// 注释）。ImportState 不广播注水/取水/水位事件，只恢复
	// 存水/漏水进度/耐久+重启定时器+刷视觉；TankId 以本罐
	// 配置/派生为准不被存档覆盖，Location/Rotation 不传送
	//（只校验落点偏差、超一格记日志，落点以建造重生/关卡
	// 为准）。须在 BeginPlay 之后调用（占位视觉在 BeginPlay
	// 落地）。
	FLDWaterTankSaveData ExportState() const;
	void ImportState(const FLDWaterTankSaveData& Data);

private:
	// 漏水定时器一拍：现查破损推进 StepLeak 并刷视觉
	//（罐内有水才跑表，漏空/取空即停表零轮询）
	void LeakCheck();
	// 推进 DeltaSeconds 的漏水（定时器与 SimulateSeconds
	// 共用，保证两条路径口径一致）：bBroken 时攒漏水进度，
	// 攒满 1 游戏小时扣 1 份（只扣罐内、钳到余量不外溢）；
	// 未破损时清零进度（裂口已封，见类注释）。漏水扣份不
	// 标脏（见存档注释），跨整数份广播水位事件。
	void StepLeak(float DeltaSeconds, bool bBroken);
	// 刷新漏水缓存（破损现查+有水判定），状态翻转时按
	// bBroadcast 广播 OnLeakingChanged。返回当前是否漏水
	bool RefreshLeakingCache(bool bBroadcast);
	// 按罐内有无水启停 10 秒定时器（空罐零轮询；完好有水也
	// 跑表查破损起漏，单拍只是现查耐久+浮点运算）
	void RefreshTimer();
	// 存水量统一落账口（存取/抽注/漏水/直写共用）：钳到
	// 0..容量、跨整数份广播水位事件、刷水位视觉、启停
	// 定时器、刷新漏水缓存。bBroadcastLevel=false 时不广播
	// 水位事件（读档恢复用）。
	void ApplyStoredWater(float NewUnits, bool bBroadcastLevel);
	// 占位拼装落地：未指定正式网格的组件挂引擎 Cube 并染色
	//（BeginPlay 一次；底座台面正式网格不动）
	void EnsurePlaceholderVisuals();
	// 按存量/破损/漏水状态刷水位条缩放显隐+罐体色+漏水渍
	// 显隐（存取/抽注/漏水/交互调用；纯静态缩放无 Tick）
	void RefreshVisual();
	// 占位色写入（动态材质实例 Color/BaseColor/Tint 同名
	// 参数，与织布机占位色同口径；无 MID 时静默）
	void ApplyPlaceholderTint(UMaterialInstanceDynamic*& Mid,
		UStaticMeshComponent* MeshComp, const FLinearColor& Color);

	float StoredWaterUnits = 0.f;
	// 漏水进度 0..1（攒满 1 扣 1 份；修好清零，见类注释）
	float LeakProgress01 = 0.f;
	// 漏水状态缓存（= 破损且有水），翻转判定用
	bool bLeakingCached = false;
	// 罐体拼装件单列指针（破损改色用）与其实体材质在
	// AssemblyTintMaterials 中的下标
	UStaticMeshComponent* TankBodyMesh = nullptr;
	int32 TankBodyTintIndex = INDEX_NONE;
	// 占位动态材质（仅占位件创建；UPROPERTY 防 GC）。拼装件
	// 数组与布局表同序对应（底座台面 Mesh 单独一份）
	UPROPERTY(Transient)
	UMaterialInstanceDynamic* BaseTintMaterial = nullptr;
	UPROPERTY(Transient)
	UMaterialInstanceDynamic* LevelTintMaterial = nullptr;
	UPROPERTY(Transient)
	UMaterialInstanceDynamic* StainTintMaterial = nullptr;
	UPROPERTY(Transient)
	TArray<UMaterialInstanceDynamic*> AssemblyTintMaterials;

	FTimerHandle LeakTimer;
};

#pragma once
#include "CoreMinimal.h"
#include "LDBuildPiece.h"
#include "Systems/LDFoodSpoilageComponent.h"
#include "Systems/LDItemTypes.h"
#include "TimerManager.h"
#include "LDRootCellar.generated.h"

class ALDDayNightCycle;
class ALDRootCellar;
class UBoxComponent;
class UDataTable;
class UMaterialInstanceDynamic;
class UStaticMeshComponent;
class ULDInventoryComponent;

// 地窖存档（纯数据，无 UObject 引用，与储物箱
// FLDStorageChestSaveData 同口径）。
// ⚠️ 尚未接入存档落盘（2027-01-01 地窖保鲜储藏批）：本批不
// 擅自升全局存档版本（当前 v34 温室批），字段已定义好，建议
// 主线并入存档 v35，合并说明见 Docs/RootCellar.md §5：
// FLDWorldSaveData 尾部加 TArray<FLDRootCellarSaveData>
// RootCellars、ULDSaveSubsystem 收集侧全图 ExportState（空窖
// 同样入档防初始内容刷回、按 CellarId 去重只捕获第一座）、
// 恢复侧仅当 LoadedSaveVersion >= 35 才在建造重生后按
// CellarId 对号 ImportState（<35 整段跳过、地窖保持关卡/
// 建造初始状态，不拿默认值覆盖活状态）。
// CellarId 唯一标记：关卡预置填 RootCellar_Camp_01；玩家
// 自建件 BeginPlay 按落点派生 RootCellar_Built_<X>_<Y>
// （同储物箱口径，同落点叠放撞 Id 只捕获第一座）。
// Location/Health 与既有建造记录有重叠：自建件位置/耐久以
// 建造记录为准（ImportState 不传送、只校验落点偏差并打
// Warning，Health 仅在 >=0 时钳制恢复，预置座无建造记录时
// 靠它恢复破损状态）；两处同刻导出数值一致，不会互相打架。
// 新鲜度锚点（上次结算的游戏时钟）不存：读档重置锚点、
// 离线时长不补算（同食物腐败组件口径，关游戏不烂食物）。
USTRUCT(BlueprintType)
struct LASTDAWN_API FLDRootCellarSaveData
{
	GENERATED_BODY()
	UPROPERTY() FName CellarId = NAME_None;
	// 落点（校验/对号兜底用，ImportState 不据此传送，见上）
	UPROPERTY() FVector Location = FVector::ZeroVector;
	// 耐久（-1 = 未知不恢复；导出时写当刻 Health）
	UPROPERTY() float Health = -1.f;
	// 全部格子（含空格，长度 = 存档当刻 SlotCount；读档时按
	// 当前 SlotCount 对齐，见 ImportState）
	UPROPERTY() TArray<FLDItemStack> Slots;
	// 与格子平行的新鲜度（-1 = 无新鲜度概念：空格/非易腐物；
	// 易腐物 0~100，与腐败组件平行数组同口径）
	UPROPERTY() TArray<float> SlotFreshness;
};

// 开窖请求：玩家交互且在距离内时广播，集成方（主角 Interact
// 分支先绑本委托、HUD 打开地窖面板）收到后用 GetSlots +
// GetSlotFreshness 渲染窖格、点格调 TransferToCellar/
// TransferToBackpack、关面板时调 CloseCellar 合盖。未绑定
// 监听时 Interact 返回 false 无动作（本类不直接碰 HUD，
// 与储物箱同口径）。破损时照常广播开窖（食物要取得出来），
// 保鲜失效状态看 GetInteractPrompt/IsPreservationEffective。
DECLARE_DYNAMIC_MULTICAST_DELEGATE_TwoParams(FOnLDRootCellarOpenRequested, ALDRootCellar*, Cellar, AActor*, Interactor);
// 窖内物品变化（存入/取出/AddItem/读档恢复后）：地窖面板听
// 这个事件驱动回刷，不轮询；背包侧变化走背包自己的
// OnInventoryChanged，面板两个都绑。
DECLARE_DYNAMIC_MULTICAST_DELEGATE_OneParam(FOnLDRootCellarContentsChanged, ALDRootCellar*, Cellar);
// 保鲜生效翻转（耐久跌破/修回破损线）：RateMultiplier 为翻转
// 后当刻倍率，UI 提示/窖盖状态色听这个，不轮询。
DECLARE_DYNAMIC_MULTICAST_DELEGATE_ThreeParams(FOnLDRootCellarPreservationChanged, ALDRootCellar*, Cellar, bool, bPreservationEffective, float, RateMultiplier);
// 窖内一格新鲜度档位跨越（仅档位变化才发，数值滑动不发，
// 同腐败组件 OnFreshnessBandChanged 口径）：面板标色回刷用，
// 静默结算不弹窗不播音。
DECLARE_DYNAMIC_MULTICAST_DELEGATE_FiveParams(FOnLDRootCellarFreshnessBandChanged, ALDRootCellar*, Cellar, int32, SlotIndex, FName, ItemId, ELDFoodFreshnessBand, OldBand, ELDFoodFreshnessBand, NewBand);
// 地窖被 Destroy 且窖内非空时广播内容快照（拆除/被打塌/读档
// 重建都会走到，EndPlayReason 同为 Destroyed，本类分不清）：
// 监听方【不可无条件把内容返还玩家】——读档重建时旧窖销毁、
// 新窖随后 ImportState 恢复同一批内容，无条件返还会复制
// 物品。正确口径：拆除入口先查 CanDemolish（非空拒绝拆除，
// 或先 TakeAllContents 返还再拆）；本委托只作观测/兜底。
// 未绑定时内容随窖消失并打 Warning 日志（不静默吞物）。
DECLARE_DYNAMIC_MULTICAST_DELEGATE_ThreeParams(FOnLDRootCellarDestroyedWithContents, ALDRootCellar*, Cellar, TArray<FLDItemStack>, Contents, TArray<float>, Freshness);

// ============================================================================
// 地窖保鲜储藏（营地设施，末世生存对标《明日之后》式食物
// 储藏，只借玩法不抄素材）：挖进地下的阴凉储藏窖，24 格仓储
// 与储物箱同口径，但窖内食物腐败速率大幅减速——解决囤熟食/
// 生肉过冬、种植收获盈余放背包/箱子烂掉的问题。
// - 保鲜核心（GetSpoilageRateMultiplier）：完好时按季节
//   春/秋 x0.25、夏 x0.35、冬 x0.15（地下恒温：冬季更冷、
//   夏季略升，远慢于储物箱阴凉储藏 x0.5 与背包 x1）；窖体
//   破损（耐久 <= 上限 30%，同温室破损线）保鲜整体失效
//   x1.0（窖盖漏气进水，与背包同速率），但物品不丢、照常
//   存取，修回 30% 以上自动恢复保鲜。倍率现查玩家 Pawn 的
//   ULDSeasonComponent（同温室/刷怪导演口径，不缓存组件
//   指针，找不到按春/秋基准 x0.25 不崩）。
// - 新鲜度归属：腐败组件的平行新鲜度数组只登记背包/储物箱/
//   鞍袋（RegisterChest 类型写死 ALDStorageChest），地窖
//   无法登记，故窖内新鲜度住本类平行数组（同鞍袋新鲜度住
//   犬装备组件的先例），存取互转精确交接不洗白、同档才
//   合并（判定走腐败组件 CanMergeStacks，无组件时按默认
//   阈值分档兜底）。结算自带：惰性按游戏时钟差结算
//   （ALDDayNightCycle DayCount/TimeOfDay 锚点，口径同腐败
//   组件：单次补算封顶、时钟倒退不结算、离线/读档不补算），
//   触发点只有存取/交互/新鲜度查询与低频定时器（默认 30 秒
//   一拍、仅窖内有易腐物时跑表，空窖/无易腐物停表零轮询）。
//   主线若把地窖并入腐败组件统一结算，须把
//   bSelfSettleFreshness 关掉防双重腐败（最小钩子见
//   Docs/RootCellar.md §4，本类不改腐败组件）。
// - 格子语义与储物箱/背包完全一致（复用 FLDItemStack +
//   LDItems 物品表）：普通物按 MaxStack 堆叠、先填已有堆叠
//   再开新格；带耐久单件恒 1 件独占一格、存取保留耐久；
//   未知物品拒绝入窖；不设负重上限，只受格数限。互转不
//   吞物：满窖/满包返回 0 且源格不动，部分可容纳只转可
//   容纳部分、余量留源格，异常路径剩余退回源侧/溢出暂存
//   （细节见各函数注释，口径同储物箱）。
// - 手机架构：不开 Tick、无光源（窖口不开灯，默认均衡档
//   零常驻负载）、占位拼装 6 个静态网格组件无阴影无碰撞
//   （HitBox 除外）。开盖是瞬时姿态切换不做逐帧动画；
//   季节/温度只在存取与 30 秒定时器时惰性计算，不逐帧查。
// - 建造接线（待主线登记，见 Docs §6）：继承 ALDBuildPiece，
//   建造构件表建议新增 RootCellar 行（造价木板 10 + 废铁 4
//   + 纤维 6、耐久 300 与本类构造一致，量级对齐温室
//   12/6/8 与储物箱 6/2），PieceClass 显式指本类 C++ 路径；
//   ghost 预览仍是基类占位盒（同其他构件）。拆除非空拒绝
//   （CanDemolish，建造组件 CanDemolishPiece 查）。
// - 占位视觉不是白膜：土台走继承的 Mesh 组件（引擎 Cube
//   压扁+深褐土色染色，蓝图指定正式网格则不覆盖）；木窖盖
//   （可开合，破损转锈褐提示保鲜失效）、双侧木轨、铁环
//   拉手、通风管为引擎基础形染色拼装常驻（灰黄低饱和末世
//   色）。正式网格不染色（拼装件恒染色，同温室口径）。
// - 交互命名与主角对齐：主角 ALDPlayerCharacter::Interact()
//   射线命中 HitBox（Visibility 通道）后调本类 Interact，
//   与储物箱/发酵桶同签名同口径；战斗按钮常驻、物品栏屏幕
//   中间正下方布局不受影响（地窖面板归 HUD，复用储物箱
//   面板接法见 Docs §6）。
// ⚠️ 未编译验证（本机无 UE 环境），数值均为骨架值待真机手玩调。
// ============================================================================
UCLASS(Blueprintable)
class LASTDAWN_API ALDRootCellar : public ALDBuildPiece
{
	GENERATED_BODY()
public:
	ALDRootCellar();
	virtual void BeginPlay() override;
	virtual void EndPlay(const EEndPlayReason::Type EndPlayReason) override;

	// 木窖盖（占位拼装件，可开合；破损时转锈褐，见 RefreshVisual）
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "RootCellar")
	UStaticMeshComponent* HatchMesh = nullptr;
	// 窖口双侧木轨（Cube 拉长压在土台两侧，标识窖口范围）
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "RootCellar")
	UStaticMeshComponent* RailMeshA = nullptr;
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "RootCellar")
	UStaticMeshComponent* RailMeshB = nullptr;
	// 铁环拉手（窖盖正面小铁牌，标识开盖面朝向）
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "RootCellar")
	UStaticMeshComponent* HandleMesh = nullptr;
	// 通风管（Cylinder 立于土台后角，地窖换气口的视觉锚点）
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "RootCellar")
	UStaticMeshComponent* VentPipeMesh = nullptr;
	// 交互/阻挡盒：Visibility 供 Interact 射线命中、Pawn 防穿窖
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "RootCellar")
	UBoxComponent* HitBox = nullptr;

	// 存档对号标记：关卡预置填唯一值（RootCellar_Camp_01）；
	// 留空则 BeginPlay 按落点坐标派生（自建件口径，见存档注释）
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "RootCellar")
	FName CellarId = NAME_None;
	// 窖格数（24 格与储物箱同档：地窖的价值在保鲜不在扩容，
	// 不取代储物箱的建材仓储规划；骨架值）
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "RootCellar",
		meta = (ClampMin = "1", ClampMax = "64"))
	int32 SlotCount = 24;
	// 交互半径（cm，与主角 InteractRange 350、储物箱对齐；
	// 地窖是点设施、无温室式面积覆盖，保鲜只作用窖内物品）
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "RootCellar",
		meta = (ClampMin = "0.0"))
	float InteractRange = 350.f;
	// 物品定义表（可选；未配则用内置默认表，与背包组件同口径。
	// 若背包配了外部表，本窖应配同一张表，否则堆叠上限按
	// 默认表算、与背包侧口径不一致）
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "RootCellar")
	UDataTable* ItemTable = nullptr;
	// 关卡预置窖的初始内容（BeginPlay 窖空时装入，新鲜度按
	// 100 计；读档 ImportState 后以存档为准整表覆盖，旧档无
	// 地窖数据时保留初始内容）。自建件不填（CDO 默认空）。
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "RootCellar")
	TArray<FLDItemAmount> InitialContents;
	// 新鲜度结算定时器间隔（真实秒）：默认 30 秒低频一拍，
	// 仅窖内有易腐物时跑表；下限 5 秒防误配高频轮询
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "RootCellar",
		meta = (ClampMin = "5.0"))
	float CheckIntervalSeconds = 30.f;
	// 是否由本类自带惰性结算窖内新鲜度（默认开，地窖独立
	// 可玩不依赖腐败组件改造）。主线把地窖并入腐败组件统一
	// 结算时必须关掉，否则同一段时长被结两次（见类注释）。
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "RootCellar")
	bool bSelfSettleFreshness = true;
	// 单次结算补算封顶（游戏小时）：整夜睡眠约 11 小时全额
	// 计入；超出（读档跳变/调试改时）不补，防食物一次烂光，
	// 与腐败组件 MaxCatchUpGameHours 同口径同默认值
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "RootCellar",
		meta = (ClampMin = "0.0"))
	float MaxCatchUpGameHours = 12.f;

	// ---- 保鲜倍率（窖内腐败速率 = 物品基础速率 x 本倍率）----
	// 春季倍率（基准档）
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "RootCellar|Preservation",
		meta = (ClampMin = "0.0", ClampMax = "2.0"))
	float SpringRateScale = 0.25f;
	// 夏季倍率（地下略升温，仍远慢于储物箱 x0.5）
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "RootCellar|Preservation",
		meta = (ClampMin = "0.0", ClampMax = "2.0"))
	float SummerRateScale = 0.35f;
	// 秋季倍率（同春季基准）
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "RootCellar|Preservation",
		meta = (ClampMin = "0.0", ClampMax = "2.0"))
	float AutumnRateScale = 0.25f;
	// 冬季倍率（地下最冷，囤粮过冬的主力档）
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "RootCellar|Preservation",
		meta = (ClampMin = "0.0", ClampMax = "2.0"))
	float WinterRateScale = 0.15f;
	// 破损时倍率（保鲜失效，与背包同速率；物品不丢）
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "RootCellar|Preservation",
		meta = (ClampMin = "0.0", ClampMax = "2.0"))
	float BrokenRateScale = 1.f;
	// 破损阈值（耐久比例）：<= 本值窖盖漏气、保鲜失效待修理
	// （同温室 BrokenHealthFraction 0.3 口径）
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "RootCellar|Preservation",
		meta = (ClampMin = "0.0", ClampMax = "1.0"))
	float BrokenHealthFraction = 0.3f;

	UPROPERTY(BlueprintAssignable, Category = "RootCellar")
	FOnLDRootCellarOpenRequested OnCellarOpenRequested;
	UPROPERTY(BlueprintAssignable, Category = "RootCellar")
	FOnLDRootCellarContentsChanged OnCellarContentsChanged;
	UPROPERTY(BlueprintAssignable, Category = "RootCellar")
	FOnLDRootCellarPreservationChanged OnPreservationChanged;
	UPROPERTY(BlueprintAssignable, Category = "RootCellar")
	FOnLDRootCellarFreshnessBandChanged OnFreshnessBandChanged;
	UPROPERTY(BlueprintAssignable, Category = "RootCellar")
	FOnLDRootCellarDestroyedWithContents OnCellarDestroyedWithContents;

	// 统一交互入口（主角 Interact 射线命中本窖时调用，与储物
	// 箱同签名；Interactor 传空按玩家 Pawn 算距离）。距离内
	// 且有监听时先惰性结算新鲜度、开盖并广播
	// OnCellarOpenRequested 返回 true（集成方开地窖面板）；
	// 破损时照常开窖取物（保鲜失效不锁窖）。超距/无监听返回
	// false 无动作，状态看 GetInteractPrompt。无监听不假装
	// 开窖（面板不开、盖不开），与储物箱同口径。
	UFUNCTION(BlueprintCallable, Category = "RootCellar|Interact")
	bool Interact(AActor* Interactor);
	// HUD 交互提示文案（如「打开地窖（已用 3/24 格，保鲜
	// x0.25）」「地窖破损、保鲜失效（已用 3/24 格，先修理）」）；
	// 文案暂为中文直写，未接本地化表。本函数纯读不结算
	// （提示可能高频刷新），倍率现查季节、格数取当刻值。
	UFUNCTION(BlueprintPure, Category = "RootCellar|Interact")
	FText GetInteractPrompt() const;
	// 合盖（地窖面板关闭时集成方调用；重复调用无副作用）
	UFUNCTION(BlueprintCallable, Category = "RootCellar|Interact")
	void CloseCellar();
	UFUNCTION(BlueprintPure, Category = "RootCellar|Interact")
	bool IsHatchOpen() const { return bHatchOpen; }

	// ---- 保鲜状态查询（主线腐败结算/HUD 用，纯读不结算）----
	// 窖体是否破损（耐久 <= 破损阈值）：破损时保鲜失效
	UFUNCTION(BlueprintPure, Category = "RootCellar|Preservation")
	bool IsBroken() const;
	// 保鲜当前是否生效（未破损）
	UFUNCTION(BlueprintPure, Category = "RootCellar|Preservation")
	bool IsPreservationEffective() const { return !IsBroken(); }
	// 当刻窖内腐败速率倍率（破损取 BrokenRateScale，完好按
	// 当前季节取四季倍率；季节现查玩家 Pawn、找不到按春季
	// 基准）。供主线在腐败结算时查询：窖内一格的衰减 =
	// ULDFoodSpoilageComponent::GetDecayPerGameHour(ItemId)
	// x 本倍率 x 流逝游戏小时。本类自带结算也走本函数，
	// 两条路径倍率只有一份实现不漂移。
	UFUNCTION(BlueprintPure, Category = "RootCellar|Preservation")
	float GetSpoilageRateMultiplier() const;
	// 立即复查破损/保鲜生效状态并刷窖盖状态色（建造面板修理/
	// 外部伤害后主线调用；定时器与存取路径也会顺带复查）。
	// 生效翻转时广播 OnPreservationChanged。
	UFUNCTION(BlueprintCallable, Category = "RootCellar|Preservation")
	void RefreshPreservationNow();
	// 预置座修理回耐久（建造组件扣料后调用，钳到上限）；
	// 返回实际回复量。修理后立即复查保鲜（破损恢复生效）
	// 并标脏合并自动存。自建座走建造 RepairPiece 后调
	// RefreshPreservationNow，不走这里（同温室口径）。
	UFUNCTION(BlueprintCallable, Category = "RootCellar|Preservation")
	float RepairCellar(float Amount);

	// ---- 格子查询（地窖面板渲染/预检用）----
	// 全部格子按值返回（与背包/储物箱 GetSlots 同口径）
	UFUNCTION(BlueprintPure, Category = "RootCellar")
	TArray<FLDItemStack> GetSlots() const { return Slots; }
	// 指定格（越界返回空格）
	UFUNCTION(BlueprintPure, Category = "RootCellar")
	FLDItemStack GetSlot(int32 SlotIndex) const;
	UFUNCTION(BlueprintPure, Category = "RootCellar")
	int32 GetUsedSlotCount() const;
	UFUNCTION(BlueprintPure, Category = "RootCellar")
	bool IsEmpty() const { return GetUsedSlotCount() == 0; }
	// 无空格（已有堆叠仍可能并入同种物品，见 CapacityFor）
	UFUNCTION(BlueprintPure, Category = "RootCellar")
	bool IsFull() const { return GetUsedSlotCount() >= FMath::Max(SlotCount, 1); }
	UFUNCTION(BlueprintPure, Category = "RootCellar")
	int32 CountItem(FName ItemId) const;
	// 还能装多少件该物品（已有同档堆叠余量 + 空格整格，带
	// 耐久格不接受并入；未知物品返回 0）。入窖件按新鲜 100
	// 计合并判定（采集/制作口径，同背包 CapacityFor）。
	UFUNCTION(BlueprintPure, Category = "RootCellar")
	int32 CapacityFor(FName ItemId) const;

	// ---- 新鲜度查询（先惰性结算到当刻再返回，故非 Pure）----
	// 指定格新鲜度（-1 = 空格/非易腐/越界，0~100 = 易腐物）
	UFUNCTION(BlueprintCallable, Category = "RootCellar|Freshness")
	float GetSlotFreshness(int32 SlotIndex);
	// 指定格新鲜度档位（阈值走腐败组件实例，无组件按默认
	// 阈值；面板标色与背包格同口径）
	UFUNCTION(BlueprintCallable, Category = "RootCellar|Freshness")
	ELDFoodFreshnessBand GetSlotBand(int32 SlotIndex);
	// 窖内最快腐败件距「腐败档」的剩余游戏小时估算（按当刻
	// 倍率与物品基础速率线性外推；已腐败返回 0，窖内无易腐
	// 物返回 -1）。OutSlotIndex 输出该格索引（无则 -1）。
	// HUD 面板头行「最快约 X 游戏小时后腐败」用；季节更替/
	// 破损会改变实际速率，估算只代表当刻口径。
	UFUNCTION(BlueprintCallable, Category = "RootCellar|Freshness")
	float GetFastestSpoilingRemainingGameHours(int32& OutSlotIndex);
	// 立即按流逝游戏时钟惰性结算窖内新鲜度（存取/交互/查询
	// 内部已调；主线睡眠跳时后也可手动调）。返回实际结算的
	// 游戏小时（无昼夜 Actor/首拍记锚点/时钟倒退/
	// bSelfSettleFreshness 关时返回 0）。档位跨越广播并标脏，
	// 数值滑动不标脏（同腐败组件口径）。
	UFUNCTION(BlueprintCallable, Category = "RootCellar|Freshness")
	float SettleFreshnessNow();
	// 直接推进若干游戏小时的窖内腐败（调试/自动化验证用，
	// 口径与惰性结算一致；推进后同步时钟锚点防定时器把同一
	// 段时长重复结算，同腐败组件 AdvanceSpoilage 口径）。
	UFUNCTION(BlueprintCallable, Category = "RootCellar|Freshness")
	void AdvanceFreshness(float GameHours);

	// ---- 直接入窖（关卡预置/任务奖励直存/调试用；玩家存物走
	// TransferToCellar 按格互转）----
	// 入窖：先填已有同档堆叠再开新格，只受格数限，新入件
	// 新鲜度按 100 计并与落格加权。返回未能入窖的剩余数量
	// （0 = 全入；未知物品全额返回）。成功入窖广播
	// OnCellarContentsChanged 并标脏合并自动存。
	UFUNCTION(BlueprintCallable, Category = "RootCellar")
	int32 AddItem(FName ItemId, int32 Count);
	// 带耐久单件入窖并保留耐久：独占第一个空格，永不合并；
	// 无空格返回 false 且不改任何数据。Durability<0 退化为
	// 普通入窖 1 件；Durability==0（已损坏）拒绝入窖。
	UFUNCTION(BlueprintCallable, Category = "RootCellar")
	bool AddItemWithDurability(FName ItemId, float Durability);

	// ---- 与背包按格互转（地窖面板点格调用，口径同储物箱）----
	// 背包指定格 -> 本窖：Count<=0 转整格，Count>0 最多转
	// Count 件；实际转入量 = min(源格现有, Count, 窖内
	// CapacityFor（按源新鲜度档判定）)，返回实际转入件数。
	// 满窖/源格空/越界/背包为空返回 0 且背包一格不动（不
	// 吞物）。带耐久单件整件转（Count 忽略）：窖内无空格
	// 返回 0 不动背包。源格新鲜度精确交接进窖（腐败食物
	// 进窖不洗白），转入成功广播并标脏。
	UFUNCTION(BlueprintCallable, Category = "RootCellar|Transfer")
	int32 TransferToCellar(ULDInventoryComponent* Inventory, int32 BackpackSlotIndex, int32 Count);
	// 本窖指定格 -> 背包：Count<=0 转整格，Count>0 最多转
	// Count 件；实际转入量 = min(窖格现有, Count, 背包
	// CapacityFor（含负重、按源新鲜度档判定）)，返回实际
	// 转入件数。满包/超重/窖格空/越界/背包为空返回 0 且窖格
	// 不动（不吞物、不进背包溢出暂存）。带耐久单件整件转：
	// 背包无空格/超重返回 0 留窖，成功耐久原样入包。窖格
	// 新鲜度精确交接回背包（放久的食物取回不洗白）。
	UFUNCTION(BlueprintCallable, Category = "RootCellar|Transfer")
	int32 TransferToBackpack(ULDInventoryComponent* Inventory, int32 CellarSlotIndex, int32 Count);

	// 拆除前置检查：窖空才可拆（集成方 DemolishPiece 前查，
	// 非空拒绝拆除防吞物；本函数只查不拆）
	UFUNCTION(BlueprintPure, Category = "RootCellar")
	bool CanDemolish() const { return IsEmpty(); }
	// 取空全部内容并返回（拆除返还/搬家用）：返回非空格快照
	// （含耐久），OutFreshness 与返回数组平行输出各格新鲜度
	// （-1 = 无概念）；窖内清空、广播变化并标脏。集成方逐项
	// GrantItemWithDurability（带耐久）/ GrantItems（普通）
	// 返还玩家，装不下进背包溢出暂存不丢物；新鲜度经
	// GrantItems 返还时无法精确落格（合并近似），精确交接
	// 须逐格 TransferToBackpack（见 Docs §6）。
	UFUNCTION(BlueprintCallable, Category = "RootCellar")
	TArray<FLDItemStack> TakeAllContents(TArray<float>& OutFreshness);

	// 存档导出/导入（结构与未接入说明见
	// FLDRootCellarSaveData 注释，建议并入 v35）。
	// ExportState 先惰性结算新鲜度到当刻再导出（故非 const，
	// 与储物箱 ExportState 的差异仅此）。ImportState 整表
	// 覆盖当前内容：按当前 SlotCount 对齐格数（存档格多于
	// 当前容量时截断尾部并打 Warning，不静默丢物），耐久
	// 负值统一 -1，新鲜度钳制/归一化（空格/非易腐强制 -1、
	// 易腐物未追踪按新鲜 100），广播内容变化但不标脏（读档
	// 本身不该触发自动存），并重置结算锚点（离线不补算）。
	// CellarId 以本窖配置/派生为准不被存档覆盖；Location
	// 只校验偏差不传送、Health >=0 时恢复（见存档结构注释）。
	// 须在 BeginPlay 之后调用（初始内容在 BeginPlay 装入，
	// ImportState 覆盖之）。
	FLDRootCellarSaveData ExportState();
	void ImportState(const FLDRootCellarSaveData& Data);

private:
	// 格数组与新鲜度数组按 SlotCount 定长（BeginPlay/Import/
	// 互转前调用；改大补空格、改小不截断已有内容——截断只在
	// ImportState 对齐存档时发生并警告，运行时改小不丢物）
	void EnsureSlots();
	// 新鲜度归一化：空格/非易腐强制 -1，易腐物未追踪（-1）
	// 按新鲜 100 计（同腐败组件对账口径）
	void NormalizeFreshness();
	// 入窖核心（不广播不标脏）：返回剩余未入窖数量，AddItem
	// 与互转共用。IncomingFreshness 为入窖件新鲜度：易腐
	// 食物只并入同档堆叠，落格后按落格 diff 加权精确写入
	// 平行新鲜度数组。
	int32 AddToSlots(FName ItemId, int32 Count, float IncomingFreshness = 100.f);
	// 新鲜度感知容量（与 AddToSlots 同合并判定，互转预检用）
	int32 CapacityForWithFreshness(FName ItemId, float IncomingFreshness) const;
	// 同 Id 两堆可否合并：非易腐恒 true；有腐败组件走其
	// CanMergeStacks（阈值随组件配置），无组件按默认阈值
	// 分档兜底（新鲜度 <0 按新鲜档）。
	bool CanMergeWithFreshness(FName ItemId, float FreshnessA, float FreshnessB) const;
	// 玩家身上的食物腐败组件（合并判定/背包新鲜度交接用；
	// 无玩家或未挂组件返回 nullptr，旧行为不变）
	ULDFoodSpoilageComponent* ResolveSpoilage() const;
	// 昼夜 Actor（弱引用缓存，找不到全图查找一次；结算锚点
	// 与流逝游戏小时计算用，找不到不结算不崩）
	ALDDayNightCycle* ResolveDayNight();
	// 推进 GameHours 的窖内腐败（惰性结算与 AdvanceFreshness
	// 共用）：倍率取当刻 GetSpoilageRateMultiplier，档位
	// 跨越逐格广播；返回是否有档位跨越。
	bool AdvanceFreshnessInternal(float GameHours);
	// 窖内是否有易腐物（定时器启停判定）
	bool HasPerishableContents() const;
	// 按易腐物有无启停低频结算定时器（无易腐物零轮询）
	void RefreshTimer();
	// 定时器一拍：惰性结算 + 复查保鲜生效/窖盖状态色
	void SettlementCheck();
	// 内容变化通知：广播 + （可选）标脏合并自动存 + 启停表
	void NotifyContentsChanged(bool bMarkDirty = true);
	// 土台视觉落地：蓝图已指定网格不动；否则占位土台+深褐
	// 染色（BeginPlay 一次；自建件 BeginPlay 先于建造组件
	// 占位盒检查，HasMesh 为真不会被通用占位盒覆盖）
	void ResolveBodyVisual();
	// 窖盖/木轨/拉手/通风管占位拼装（引擎基础形+染色，
	// BeginPlay 一次；蓝图已给组件指定网格时不覆盖）
	void EnsureAssemblyVisuals();
	// 按开盖/破损刷窖盖姿态与状态色（绕后缘铰链瞬时开合，
	// 无逐帧动画；破损锈褐提示保鲜失效）
	void RefreshVisual();
	// 占位色写入（动态材质实例 Color/BaseColor/Tint 同名
	// 参数，与温室占位色同口径；无 MID 时静默）
	void ApplyPlaceholderTint(UMaterialInstanceDynamic*& Mid,
		UStaticMeshComponent* MeshComp, const FLinearColor& Color);

	TArray<FLDItemStack> Slots;
	// 与 Slots 平行的新鲜度（-1 = 无概念，见存档结构注释）
	TArray<float> SlotFreshness;
	bool bHatchOpen = false;
	// 上次保鲜生效状态（翻转时广播 OnPreservationChanged）
	bool bLastPreservationEffective = true;
	// 游戏时钟结算锚点（上次结算的 DayCount/TimeOfDay）；
	// 无效时首拍只记锚点不结算（新局/读档不补算）
	bool bClockAnchorValid = false;
	int32 AnchorDayCount = 0;
	float AnchorTimeOfDay = 0.f;
	TWeakObjectPtr<ALDDayNightCycle> CachedDayNight;
	// 占位动态材质（仅占位件创建；UPROPERTY 防 GC）
	UPROPERTY(Transient)
	UMaterialInstanceDynamic* BodyTintMaterial = nullptr;
	UPROPERTY(Transient)
	UMaterialInstanceDynamic* HatchTintMaterial = nullptr;
	UPROPERTY(Transient)
	UMaterialInstanceDynamic* RailTintMaterialA = nullptr;
	UPROPERTY(Transient)
	UMaterialInstanceDynamic* RailTintMaterialB = nullptr;
	UPROPERTY(Transient)
	UMaterialInstanceDynamic* HandleTintMaterial = nullptr;
	UPROPERTY(Transient)
	UMaterialInstanceDynamic* VentPipeTintMaterial = nullptr;

	FTimerHandle SettlementTimer;
};

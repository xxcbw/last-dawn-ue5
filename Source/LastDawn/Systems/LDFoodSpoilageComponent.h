#pragma once
#include "CoreMinimal.h"
#include "Components/ActorComponent.h"
#include "GameFramework/Actor.h"
#include "TimerManager.h"
#include "Systems/LDItemTypes.h"
#include "LDFoodSpoilageComponent.generated.h"

class ALDDayNightCycle;
class ALDStorageChest;
class ULDDogGearComponent;
class ULDInfectionComponent;
class ULDInventoryComponent;

// ============================================================================
// 食物腐败系统（对标《明日之后》食物新鲜度，只借玩法、数值文案原创）
// - 易腐食物按游戏时长掉新鲜度（0~100）：生食快、熟食中、餐食偏快、
//   食料极慢、净水不腐；新鲜度分三档（新鲜/不新鲜/腐败），吃
//   不新鲜小概率、腐败大概率触发感染累积且饱食收益打折（与
//   ULDInfectionComponent::EatRawFood 的生食固定增量叠加，见
//   ResolveEating 注释）。分类表见 .cpp DefaultTable()，物品 Id
//   全部对齐 LDItemTypes 内置默认表；工程现无罐头/干粮类物品，
//   新增时在分类表加一行速率 0（不腐）或极慢即可，见 Docs/
//   FoodSpoilage.md。
// - 新鲜度存哪：本组件维护与背包格/储物箱格平行的新鲜度数组
//   （下标 = 格子索引，-1 = 无新鲜度概念：空格/非易腐物），不复用
//   FLDItemStack::Durability——耐久是带耐久单件（护甲）语义：
//   >=0 独占一格恒 1 件、AddItem 永不并入、0 = 已损坏拒绝入包；
//   食物是可堆叠消耗品，复用会让一格烤肉被当护甲独占、堆叠与
//   合并全乱，且「新鲜度 0」会被读成「已损坏」。推荐终态是给
//   FLDItemStack 加平行字段 Freshness（同 -1 哨兵口径），届时
//   背包/箱子/互转/死亡遗物包/存档自动携带，本组件平行数组可
//   删；该字段与存档升版由主线集成做（最小改法见 Docs），本
//   文件不改任何现有文件，故先用平行数组自洽落地。
// - 平行数组与格子的对齐：BeginPlay 绑背包 OnInventoryChanged、
//   RegisterChest 绑箱子 OnChestContentsChanged，每次变化按格子
//   快照（ItemId+Count）对账（ReconcileSet）：同 Id 件数增加按
//   「新增件新鲜 100」加权平均（采集/制作/拾取新食物口径）；
//   件数减少新鲜度不变；换 Id/空格变有物按新物 100。已知局限：
//   同 Id 不同新鲜度两堆之间互转/整理合并时对账看不出件的来源，
//   会按加权/新物口径近似——集成层在互转处调 SetSlotFreshness /
//   SetChestSlotFreshness 精确交接可消除（集成批已接，见 Docs/FoodSpoilage.md）；
//   终态字段方案无此问题。
// - 合并规则：同 Id 不同新鲜度档不合并（CanMergeStacks，同档才
//   合并、合并值按件数加权平均）——与带耐久「不同耐久不合并」
//   同精神，但食物按档而非精确值判，否则每次采集时刻不同都
//   永不合并、40 格背包被同种食物碎片占满。本组件只给判定与
//   加权函数，背包/箱子 AddItem 与 SortInventory 的合并条件
//   改造由主线集成（见 Docs）。
// - 储物箱减速：箱内食物腐败速率 x ChestRateScale（默认 0.5，
//   阴凉储藏）。箱子格子同为 FLDItemStack、同样没有新鲜度字段，
//   故箱内新鲜度也走本组件平行数组（RegisterChest 登记后才
//   结算；未登记的箱子不结算、不报错）。缺口与最小改法见 Docs。
// - 伙伴犬鞍袋（v31 补齐）：平行新鲜度数组与储物格同住犬装备
//   组件（ULDDogGearComponent::StorageFreshness，存取/扩容/
//   存档同处对齐，不在本组件再存一份对账漂移），本组件
//   RegisterSaddlebag 登记后按 SaddlebagRateScale（默认 x1，
//   犬在户外、鞍袋非阴凉储藏，与背包同速率）结算，档位跨越
//   广播 Container = 犬 Actor。存入同档才合并、互转精确交接
//   不洗白，与背包/储物箱同口径。离线不补算同既有口径。
// - 结算节奏：无常驻 Tick。低频定时器默认 25s 真实时间一拍
//   （默认 DayLengthSeconds=1200 时恰为游戏内 30 分钟），每拍
//   读 ALDDayNightCycle 的 DayCount/TimeOfDay 与上拍锚点作差，
//   按实际流逝游戏小时结算——改昼夜时长、睡眠跳时
//   （SkipToDawn 跳过的小时）都自动计入，不假设固定换算。
//   仅当背包或已登记箱子存在易腐食物时才跑表，无易腐物自动
//   停表零轮询（与感染/餐食增益组件同口径）。静默结算：不
//   弹窗、不播音，仅档位跨越时广播 OnFreshnessBandChanged 供
//   背包/储物 UI 标色。
// - 离线/读档口径：只按游戏时钟流逝结算，真实离线时长不计
//   （关游戏不烂食物）；单拍补算封顶 MaxCatchUpGameHours
//   （默认 12 游戏小时，覆盖整夜睡眠约 11 小时），时钟倒退/
//   读档跳变（差为负或超封顶）按封顶或零处理，绝不因读档把
//   食物一次烂光；集成层读档后调 NotifyLoaded() 重置锚点，
//   首拍只记锚点不结算。存档字段建议与版本守卫见 Docs（本
//   组件提供 Export/Import 数组接口供集成落盘）。
// - 只挂主角（玩家）：感染者/NPC 不挂。未编译验证（本机无 UE5
//   工具链），按 UE5.5 API 编写，数值骨架值待真机手玩调。
// ============================================================================

// 新鲜度档。数值顺序即腐败程度，勿重排（UI 按序着色）。
// NotPerishable = 非易腐物/空格/未追踪，UI 不标色、食用无修正。
UENUM(BlueprintType)
enum class ELDFoodFreshnessBand : uint8
{
	NotPerishable UMETA(DisplayName = "不腐"),
	Fresh         UMETA(DisplayName = "新鲜"),   // >= FreshThreshold
	Stale         UMETA(DisplayName = "不新鲜"), // >= SpoiledThreshold
	Spoiled       UMETA(DisplayName = "腐败")    // < SpoiledThreshold
};

// 一类易腐食物的腐败参数（分类表行；速率单位：新鲜度/游戏小时）。
USTRUCT(BlueprintType)
struct LASTDAWN_API FLDFoodSpoilageDef
{
	GENERATED_BODY()
	UPROPERTY(EditAnywhere, BlueprintReadWrite) FName ItemId = NAME_None;
	// 每游戏小时掉的新鲜度；0 = 登记为食物但不腐（如净水、将来罐头）。
	UPROPERTY(EditAnywhere, BlueprintReadWrite, meta = (ClampMin = "0"))
	float DecayPerGameHour = 0.f;
	// 生食（生肉/生鱼）：食用另有感染组件 EatRawFood 固定增量，
	// 本系统腐败增量在其之上叠加；UI 可据此标「生」。
	UPROPERTY(EditAnywhere, BlueprintReadWrite) bool bRaw = false;
};

// 一次食用的腐败修正结果（集成层注入 UseItemInSlot 食用路径）：
// RestoreMultiplier 乘到物品表 RestoreFood（建议同乘 RestoreHealth，
// 腐败餐食回血同样打折；RestoreWater 不乘，净水不腐恒 1）；
// InfectionGain >0 时调感染组件 AddInfection（或本组件
// ApplyEatingInfection 代劳）。非易腐/新鲜恒 {x1, 0}，旧路径无感。
USTRUCT(BlueprintType)
struct LASTDAWN_API FLDEatSpoilageResult
{
	GENERATED_BODY()
	UPROPERTY(BlueprintReadOnly) ELDFoodFreshnessBand Band = ELDFoodFreshnessBand::NotPerishable;
	UPROPERTY(BlueprintReadOnly) float Freshness = -1.f; // -1 = 无新鲜度概念
	UPROPERTY(BlueprintReadOnly) float RestoreMultiplier = 1.f;
	UPROPERTY(BlueprintReadOnly) float InfectionGain = 0.f;
	UPROPERTY(BlueprintReadOnly) bool bInfectionTriggered = false;
};

// 储物箱新鲜度存档行（集成层落盘用：与 FLDStorageChestSaveData
// 同以 ChestId 对号；结构只在本头定义，存档字段/升版主线做）。
USTRUCT(BlueprintType)
struct LASTDAWN_API FLDChestFreshnessSaveData
{
	GENERATED_BODY()
	UPROPERTY() FName ChestId = NAME_None;
	// 与箱格平行的新鲜度（长度 = 存档当刻箱 SlotCount，-1 = 无概念）
	UPROPERTY() TArray<float> SlotFreshness;
};

// 档位跨越广播（仅档位变化才发，数值滑动不发）：Container 为空
// = 玩家背包，非空 = 该储物箱或伙伴犬（鞍袋）。背包/储物/
// 鞍袋 UI 据此标色回刷，不轮询；静默口径，本组件不弹窗不播音。
DECLARE_DYNAMIC_MULTICAST_DELEGATE_FiveParams(FOnLDFreshnessBandChanged,
	AActor*, Container, int32, SlotIndex, FName, ItemId,
	ELDFoodFreshnessBand, OldBand, ELDFoodFreshnessBand, NewBand);

UCLASS(ClassGroup = (LastDawn), meta = (BlueprintSpawnableComponent))
class LASTDAWN_API ULDFoodSpoilageComponent : public UActorComponent
{
	GENERATED_BODY()
public:
	ULDFoodSpoilageComponent();
	virtual void EndPlay(const EEndPlayReason::Type EndPlayReason) override;

	// ---- 分档阈值（新鲜度 0~100）----
	// 默认阈值常量：无腐败组件实例时（鞍袋合并判定兜底）静态
	// 判定与实例默认同源，防两处数值漂移。
	static constexpr float DefaultFreshThreshold = 60.f;
	static constexpr float DefaultSpoiledThreshold = 25.f;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "FoodSpoilage", meta = (ClampMin = "0", ClampMax = "100"))
	float FreshThreshold = DefaultFreshThreshold;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "FoodSpoilage", meta = (ClampMin = "0", ClampMax = "100"))
	float SpoiledThreshold = DefaultSpoiledThreshold;

	// ---- 食用惩罚（骨架数值，真机手玩后调）----
	// 不新鲜：饱食 x0.75，15% 概率 +6 感染（约一次浑水量）。
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "FoodSpoilage|Eating", meta = (ClampMin = "0", ClampMax = "1"))
	float StaleRestoreMultiplier = 0.75f;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "FoodSpoilage|Eating", meta = (ClampMin = "0", ClampMax = "1"))
	float StaleInfectionChance = 0.15f;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "FoodSpoilage|Eating", meta = (ClampMin = "0"))
	float StaleInfectionGain = 6.f;
	// 腐败：饱食 x0.4，70% 概率 +14 感染（约半程进轻度，逼玩家
	// 扔掉或拿去做诱饵/喂狗，而不是硬吃囤积的烂肉）。
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "FoodSpoilage|Eating", meta = (ClampMin = "0", ClampMax = "1"))
	float SpoiledRestoreMultiplier = 0.4f;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "FoodSpoilage|Eating", meta = (ClampMin = "0", ClampMax = "1"))
	float SpoiledInfectionChance = 0.7f;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "FoodSpoilage|Eating", meta = (ClampMin = "0"))
	float SpoiledInfectionGain = 14.f;

	// ---- 结算 ----
	// 储物箱内腐败速率倍率（阴凉储藏减速）。
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "FoodSpoilage|Settlement", meta = (ClampMin = "0", ClampMax = "1"))
	float ChestRateScale = 0.5f;
	// 伙伴犬鞍袋内腐败速率倍率。默认 x1 与背包同速率：犬在
	// 户外活动、鞍袋贴身暴晒，不享储物箱阴凉储藏的 x0.5 减速
	// （把食物塞鞍袋不是保鲜手段，只是扩容）；骨架值待真机调。
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "FoodSpoilage|Settlement", meta = (ClampMin = "0", ClampMax = "2"))
	float SaddlebagRateScale = 1.f;
	// 低频结算间隔（真实秒）。默认 25s：默认昼夜 1200s/天时
	// 恰为游戏内 30 分钟一拍；实际结算量按游戏时钟差算，
	// 改 DayLengthSeconds 不影响正确性，只影响刷新粒度。
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "FoodSpoilage|Settlement", meta = (ClampMin = "1"))
	float SettlementIntervalSeconds = 25.f;
	// 单拍补算封顶（游戏小时）：整夜睡眠约 11 小时全额计入；
	// 超出部分（读档跳变/调试改时/长卡顿）不补，防食物一次烂光。
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "FoodSpoilage|Settlement", meta = (ClampMin = "0"))
	float MaxCatchUpGameHours = 12.f;

	UPROPERTY(BlueprintAssignable, Category = "FoodSpoilage")
	FOnLDFreshnessBandChanged OnFreshnessBandChanged;

	// ---- 食物分类查询（静态表，不依赖组件实例）----
	// 易腐分类表（ItemId -> 速率/bRaw）；未登记 Id 视为非食物不腐。
	static const TArray<FLDFoodSpoilageDef>& DefaultTable();
	static const FLDFoodSpoilageDef* FindSpoilageDef(FName ItemId);
	UFUNCTION(BlueprintPure, Category = "FoodSpoilage")
	static bool IsPerishable(FName ItemId); // 登记且速率 >0
	UFUNCTION(BlueprintPure, Category = "FoodSpoilage")
	static bool IsRawFood(FName ItemId);
	UFUNCTION(BlueprintPure, Category = "FoodSpoilage")
	static float GetDecayPerGameHour(FName ItemId); // 未登记/不腐返回 0
	// 新鲜度数值 -> 档位（Freshness<0 返回 NotPerishable）。
	UFUNCTION(BlueprintPure, Category = "FoodSpoilage")
	ELDFoodFreshnessBand BandForFreshness(float Freshness) const;
	// 按默认阈值的静态档位判定（无组件实例时的兜底口径，
	// 如鞍袋合并判定找不到主角腐败组件时）。
	static ELDFoodFreshnessBand BandForFreshnessDefault(float Freshness);
	// 档位中文名（背包 UI 标色文案直接用）。
	UFUNCTION(BlueprintPure, Category = "FoodSpoilage")
	static FText GetBandDisplayName(ELDFoodFreshnessBand Band);

	// ---- 背包格新鲜度读写（下标 = 背包格索引）----
	// -1 = 空格/非易腐/未对账；UI 标色与食用修正都以它为准。
	UFUNCTION(BlueprintPure, Category = "FoodSpoilage")
	float GetSlotFreshness(int32 SlotIndex) const;
	UFUNCTION(BlueprintPure, Category = "FoodSpoilage")
	ELDFoodFreshnessBand GetSlotBand(int32 SlotIndex) const;
	// 精确写入（集成层互转/拾取交接用：把来源格新鲜度原样带到
	// 目标格，防腐败食物经箱子/掉落「洗白」）。非易腐物写入
	// 被忽略并保持 -1；档位变化广播。须在物品已落入该格后调
	// （对账快照以当刻格子为准，顺序反了会被下一次对账覆盖）。
	UFUNCTION(BlueprintCallable, Category = "FoodSpoilage")
	void SetSlotFreshness(int32 SlotIndex, float Freshness);

	// ---- 储物箱登记与格新鲜度 ----
	// 登记后箱内食物按 ChestRateScale 减速结算，并绑箱子内容
	// 变化委托自动对账；重复登记幂等。集成层在箱子 BeginPlay
	// 后/开箱时登记即可（未登记不结算，见类注释缺口说明）。
	UFUNCTION(BlueprintCallable, Category = "FoodSpoilage")
	void RegisterChest(ALDStorageChest* Chest);
	UFUNCTION(BlueprintCallable, Category = "FoodSpoilage")
	void UnregisterChest(ALDStorageChest* Chest);
	UFUNCTION(BlueprintPure, Category = "FoodSpoilage")
	float GetChestSlotFreshness(ALDStorageChest* Chest, int32 SlotIndex) const;
	UFUNCTION(BlueprintCallable, Category = "FoodSpoilage")
	void SetChestSlotFreshness(ALDStorageChest* Chest, int32 SlotIndex, float Freshness);

	// ---- 伙伴犬鞍袋登记与格新鲜度 ----
	// 登记后鞍袋食物按 SaddlebagRateScale 结算，并绑鞍袋储物
	// 变化委托做新鲜度归一化/启停表；重复登记幂等，换犬先
	// 解旧绑。全图一只犬，只追踪一件犬装备组件。BeginPlay
	// 扫描、存档收集/恢复前、鞍袋面板打开时均会登记兜底；
	// 未登记不结算、不报错（同储物箱口径）。
	UFUNCTION(BlueprintCallable, Category = "FoodSpoilage")
	void RegisterSaddlebag(ULDDogGearComponent* Gear);
	UFUNCTION(BlueprintCallable, Category = "FoodSpoilage")
	void UnregisterSaddlebag(ULDDogGearComponent* Gear);
	// 鞍袋格新鲜度/档位（数值存犬装备组件平行数组，本函数
	// 按本组件阈值分档，UI 标色与背包格同口径）。
	UFUNCTION(BlueprintPure, Category = "FoodSpoilage")
	float GetSaddlebagSlotFreshness(ULDDogGearComponent* Gear, int32 SlotIndex) const;
	UFUNCTION(BlueprintPure, Category = "FoodSpoilage")
	ELDFoodFreshnessBand GetSaddlebagSlotBand(ULDDogGearComponent* Gear, int32 SlotIndex) const;

	// ---- 腐败优先扣除（堆肥投料用，Docs/CompostBin.md §5.8）----
	// 背包里该物品新鲜度最低（最快腐败）的格子索引，无此物品
	// 返回 -1。排序口径与 ConsumeOldestFirst 一致：无耐久格
	// 优先（同 RemoveItem 两趟口径，不先吃带耐久单件）、新鲜
	// 度低者优先（未追踪 -1/非易腐按新鲜 100 计、排最后）、
	// 同新鲜度靠后格优先（保快捷栏靠前堆，同 RemoveItem）。
	// 调用前先对账，返回值是当刻快照，扣料后即失效。
	UFUNCTION(BlueprintCallable, Category = "FoodSpoilage")
	int32 FindMostSpoiledBackpackSlot(FName ItemId);
	// 从背包扣除 Count 件该物品，优先扣新鲜度最低（最快腐败）
	// 的格子，跨格按新鲜度升序逐格扣（排序口径同上）。堆肥
	// 投料用它替代 Inventory->RemoveItem，同类食物先消耗快坏
	// 的那批、新鲜的留着吃。原子性同 RemoveItem：总数不足返
	// 回 false 且不扣任何；Count<=0 返回 true。非易腐物
	// （兽骨/纤维等）新鲜度恒 -1，退化为 RemoveItem 的后排
	// 优先口径，行为不回退。粒度说明：新鲜度是按格（整堆
	// 加权值）记的、不是逐件，同一格内扣哪件无区别，剩余件
	// 新鲜度不变（对账件数减少口径）。扣料走背包
	// RemoveFromSlot，变化委托/溢出补入/标脏与 RemoveItem
	// 同路，不进存档格式变更。
	UFUNCTION(BlueprintCallable, Category = "FoodSpoilage")
	bool ConsumeOldestFirst(FName ItemId, int32 Count);

	// ---- 合并判定（供背包/箱子 AddItem、SortInventory 集成）----
	// 同 Id 两堆可否合并：非易腐恒 true；任一新鲜度 <0（旧档/
	// 未追踪）按新鲜档处理；同档 true、跨档 false。
	UFUNCTION(BlueprintPure, Category = "FoodSpoilage")
	bool CanMergeStacks(FName ItemId, float FreshnessA, float FreshnessB) const;
	// 合并后新鲜度（按件数加权平均；任一 <0 按 100 计）。
	UFUNCTION(BlueprintPure, Category = "FoodSpoilage")
	static float MergedFreshness(int32 CountA, float FreshnessA, int32 CountB, float FreshnessB);

	// ---- 食用结算修正 ----
	// 按物品与新鲜度结算一次食用（内部掷感染概率，每次调用
	// 独立掷骰——集成层每吃一件调一次，不要预掷缓存结果）。
	// 生食基础感染不在此内：RawMeat/RawFish 既有 EatRawFood
	// (+5) 照常调用，本结果 InfectionGain 是腐败额外量，
	// 腐败生肉总增量 = 5 + 本结果（大概率再 +14）。
	UFUNCTION(BlueprintCallable, Category = "FoodSpoilage")
	FLDEatSpoilageResult ResolveEating(FName ItemId, float Freshness) const;
	// 背包指定格食用修正（UseItemInSlot 注入点：扣格前先查本
	// 函数拿到修正，再扣格、按倍率结算回复、加感染）。
	UFUNCTION(BlueprintCallable, Category = "FoodSpoilage")
	FLDEatSpoilageResult ResolveEatingInSlot(int32 SlotIndex) const;
	// 把修正结果的感染量加到感染组件（InfectionGain<=0 或组件
	// 为空无操作，返回实际增加量）。来源暂借 Environment，
	// 集成建议给 ELDInfectionSource 尾部追加 SpoiledFood 后
	// 改走专属来源（见 Docs）。
	UFUNCTION(BlueprintCallable, Category = "FoodSpoilage")
	float ApplyEatingInfection(ULDInfectionComponent* Infection,
		const FLDEatSpoilageResult& Result) const;

	// ---- 结算驱动 ----
	// 立即按流逝游戏小时结算一轮（背包 x1、已登记箱子
	// xChestRateScale、已登记鞍袋 xSaddlebagRateScale）。
	// 定时器内部调用；集成层也可手动调
	// （如睡眠 SkipToDawn 后立刻结算跳过的小时，不等下一拍）。
	// GameHours<=0 无操作；档位跨越广播并标存档脏（数值滑动
	// 不标脏，避免每拍触发自动存；下一次任意标脏的自动存会
	// 带上最新新鲜度）。
	UFUNCTION(BlueprintCallable, Category = "FoodSpoilage")
	void AdvanceSpoilage(float GameHours);
	// 读档后调用：重置游戏时钟锚点，下一拍只记锚点不结算
	// （离线/读档不补算口径）；同时立即对账背包与已登记箱子。
	UFUNCTION(BlueprintCallable, Category = "FoodSpoilage")
	void NotifyLoaded();
	// 昼夜 Actor 显式注入（可选；不注入则结算时全图查找一次
	// 并缓存弱引用，找不到时定时器只对账不结算、不崩）。
	UFUNCTION(BlueprintCallable, Category = "FoodSpoilage")
	void SetDayNightCycle(ALDDayNightCycle* Cycle);

	// ---- 存档数组接口（集成层落盘/恢复，字段与升版见 Docs）----
	TArray<float> ExportBackpackFreshness() const;
	// 恢复背包新鲜度：按当前背包格数对齐（多截断少补 -1），
	// 非易腐格强制 -1；不标脏（读档本身不是状态变更）。
	void ImportBackpackFreshness(const TArray<float>& Data);
	TArray<FLDChestFreshnessSaveData> ExportChestFreshness() const;
	// 按 ChestId 对号恢复已登记箱子（未登记/对不上号的条目
	// 跳过不报错，与储物箱存档对号口径一致）。
	void ImportChestFreshness(const TArray<FLDChestFreshnessSaveData>& Data);

protected:
	virtual void BeginPlay() override;

private:
	// 一组格子的平行新鲜度 + 对账快照（背包一组、每台登记箱子一组）。
	struct FTrackedSlots
	{
		TWeakObjectPtr<AActor> Container; // 空 = 背包；非空 = 储物箱
		TArray<float> Freshness;          // 与格子平行，-1 = 无概念
		TArray<FName> SnapshotIds;        // 上次对账的格子物品
		TArray<int32> SnapshotCounts;     // 上次对账的格子件数
	};
	FTrackedSlots BackpackSet;
	TArray<FTrackedSlots> ChestSets;
	// 已登记的伙伴犬装备组件（鞍袋新鲜度数组住组件内，本处
	// 只持弱引用做结算/委托绑定，全图一只犬）。
	TWeakObjectPtr<ULDDogGearComponent> SaddlebagGear;

	TWeakObjectPtr<ULDInventoryComponent> CachedInventory;
	TWeakObjectPtr<ALDDayNightCycle> CachedDayNight;
	FTimerHandle SettlementTimerHandle;
	// 游戏时钟锚点（上拍 DayCount/TimeOfDay）；无效时首拍只记不结。
	bool bClockAnchorValid = false;
	int32 AnchorDayCount = 0;
	float AnchorTimeOfDay = 0.f;

	ULDInventoryComponent* ResolveInventory();
	ALDDayNightCycle* ResolveDayNight();
	FTrackedSlots* FindChestSet(ALDStorageChest* Chest);
	const FTrackedSlots* FindChestSet(ALDStorageChest* Chest) const;
	// 按当前格子对账一组平行数组（规则见类注释）；对账后按需启停表。
	void ReconcileSet(FTrackedSlots& Set, const TArray<FLDItemStack>& Slots);
	void ReconcileBackpack();
	// 一组格子推进 GameHours（RateScale 已含箱子减速）；返回是否有档位跨越。
	bool AdvanceSet(FTrackedSlots& Set, const TArray<FLDItemStack>& Slots,
		float GameHours, float RateScale);
	bool HasAnyPerishable() const;
	void EnsureTimerRunning();
	void StopTimerIfIdle();
	void SettlementTick();

	// 鞍袋新鲜度归一化：空格/非易腐强制 -1，易腐物未追踪
	// （-1，旧档/旧路径存入）按新鲜 100 计，与背包对账同口径。
	void NormalizeSaddlebagFreshness(ULDDogGearComponent* Gear);
	// 鞍袋一组格推进 GameHours（速率 SaddlebagRateScale）；
	// 返回是否有档位跨越（广播 Container = 犬 Actor）。
	bool AdvanceSaddlebag(ULDDogGearComponent* Gear, float GameHours);

	UFUNCTION() void HandleInventoryChanged();
	UFUNCTION() void HandleChestContentsChanged(ALDStorageChest* Chest);
	UFUNCTION() void HandleSaddlebagStorageChanged();
};

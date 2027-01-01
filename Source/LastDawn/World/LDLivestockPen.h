#pragma once
#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "LDBuildPiece.h" // FLDPreviewPartLayout（占位拼装/ghost 共用布局表）
#include "Systems/LDItemTypes.h" // FLDItemAmount（饲料造价/收获产出）
#include "TimerManager.h"
#include "LDLivestockPen.generated.h"

class USceneComponent;
class UStaticMeshComponent;
class UBoxComponent;
class UMaterialInstanceDynamic;
class ALDLivestockPen;

// 围栏畜种：一栏只养一种（混养会让饲料/产出口径与容量都含糊，
// 末世营地小围栏也确实分栏）。None = 空栏，首只入栏动物定种，
// 最后一只移出后回 None 可改养另一种。
UENUM(BlueprintType)
enum class ELDLivestockSpecies : uint8
{
	None,    // 空栏
	Chicken, // 鸡：产鸡蛋，容量大、单产快
	Sheep    // 羊：产羊奶，容量小、单产慢但单份价值高
};

// 一次收获的产出包（与 FLDCropHarvestResult 同口径）：经
// OnLivestockHarvested 委托 / TryHarvest 出参交给集成方入包，
// 本类不直接碰背包。
USTRUCT(BlueprintType)
struct LASTDAWN_API FLDLivestockHarvestResult
{
	GENERATED_BODY()
	UPROPERTY(BlueprintReadOnly, Category = "Livestock") ELDLivestockSpecies Species = ELDLivestockSpecies::None;
	UPROPERTY(BlueprintReadOnly, Category = "Livestock") FName YieldItemId = NAME_None;
	UPROPERTY(BlueprintReadOnly, Category = "Livestock") int32 YieldCount = 0;
};

// 畜牧围栏存档（纯数据，无 UObject 引用，与 FLDCropPlotSaveData
// 同口径）。⚠️ 尚未接入存档：集成方需在 FLDWorldSaveData 加
// TArray<FLDLivestockPenSaveData> 并升存档版本（旧档无此数组时
// 围栏保持关卡初始状态），ULDSaveSubsystem 存档全图收集
// ExportState、读档按 PenId 对号 ImportState。PenId 是关卡里
// 每栏的唯一标记（如 Pen_Camp_01），为空不入档；调参不进存档。
// 离线不结算：存的是饱食剩余/产出进度本身，读档后从原值继续
//（口径同种植地块离线生长；若要离线结算读档后调
// SimulateSeconds(离线秒数)，但饱食耗尽即停产、不会饿死）。
// 饱食/进度连续变化不标脏，靠下一次存档捕获当刻值；喂食/收获/
// 入栏/新产出一份这类离散变化标脏合并自动存。
USTRUCT(BlueprintType)
struct LASTDAWN_API FLDLivestockPenSaveData
{
	GENERATED_BODY()
	UPROPERTY() FName PenId = NAME_None;
	UPROPERTY() ELDLivestockSpecies Species = ELDLivestockSpecies::None;
	UPROPERTY() int32 AnimalCount = 0;
	// 饱食剩余秒数（>0 才产出；归零停产不死亡，见类注释）
	UPROPERTY() float SatietySecondsRemaining = 0.f;
	// 当前这一份产出的累计进度（动物·秒，见类注释产出口径）
	UPROPERTY() float ProductionProgressAnimalSeconds = 0.f;
	// 已产出待收获份数与其物品 Id（动物全移出后存货仍可收，
	// 故 Id 独立存，不靠 Species 反推）
	UPROPERTY() int32 StoredYieldCount = 0;
	UPROPERTY() FName StoredYieldItemId = NAME_None;
};

// 喂食请求：玩家交互且需要喂食时广播，集成方先查 CanFeed +
// GetFeedCost、从背包 RemoveItem 扣饲料成功再回调 TryFeed
//（扣费失败什么都不调，围栏状态不变，不白喂也不吞饲料）。
// 未绑定监听时 Interact 走骨架兜底免费喂食（与菜园播种兜底
// 同口径），集成绑上即自动切到扣费路径。
DECLARE_DYNAMIC_MULTICAST_DELEGATE_TwoParams(FOnLDLivestockFeedRequested, ALDLivestockPen*, Pen, AActor*, Interactor);
// 喂食成功（蓝图接音效/粒子/UI 提示）：SatietySeconds 为喂后饱食剩余
DECLARE_DYNAMIC_MULTICAST_DELEGATE_TwoParams(FOnLDLivestockFed, ALDLivestockPen*, Pen, float, SatietySeconds);
// 收获成功：产出包交给集成方入包。满包不吞二选一（同菜园收获）：
// ① 收获前查 ULDInventoryComponent::CapacityFor(GetStoredYieldItemId())
//    （GetStoredYieldCount 可预读），装不下就别调 TryHarvest，
//    存货留在栏里；
// ② 直接 GrantItems 入包，装不下的进 PendingOverflow 暂存随存档
//    落盘、腾位自动补发。广播时存货已清空，不做入包失败回滚。
// 与菜园的一处差别：Interact 收获分支发现本委托无人监听时
// 返回 false 且存货保留（不让未接线的骨架把产出吞掉）。
DECLARE_DYNAMIC_MULTICAST_DELEGATE_ThreeParams(FOnLDLivestockHarvested, ALDLivestockPen*, Pen, AActor*, Interactor, FLDLivestockHarvestResult, Result);
// 状态变化（入栏/移出/喂食/新产出/收获/停产）：UI 提示听这个，
// 不用轮询；饱食与进度的连续变化不广播防刷屏
DECLARE_DYNAMIC_MULTICAST_DELEGATE_OneParam(FOnLDLivestockStateChanged, ALDLivestockPen*, Pen);

// ============================================================================
// 畜牧围栏（营地设施，末世自给自足的养殖线；对标《明日之后》
// 养殖玩法，只借玩法不抄素材）
// - 玩法闭环：抓/买动物入栏（TryAddAnimal，来源归集成方：野外
//   抓捕、游商购买、任务奖励均可）-> 喂食（消耗纤维，见下）->
//   饱食期间按周期产出鸡蛋/羊奶存入栏内 -> 玩家交互收获入包。
//   未喂食（饱食归零）只停产、不死亡、不掉膘：末世生存压力给
//   到「没产出」为止，不做饿死惩罚（与作物枯萎的区别是故意的：
//   动物是长期资产，饿死会让玩家不敢养；作物是一茬的）。
// - 饲料口径：物品表（Systems/LDItemTypes.cpp 内置默认表）无
//   专用饲料/草料 Id，真实存在的纤维 Fiber、草药 Herb 中选
//   Fiber 代草料（Herb 是药品原料，拿去喂羊太贵也违和）。鸡
//   每只 1 纤维、羊每只 2 纤维喂一次，饱食 +1200 秒（约一昼夜，
//   与 ALDCropPlot 生长 1200 秒同量级），饱食上限 2400 秒可预喂
//   两顿。集成方若以后登记专用饲料 Id，改 ChickenFeedItemId /
//   SheepFeedItemId 两个配置即可，本类不硬编码。
// - 产出口径：进度按「动物·秒」累计——饱食期间每真实秒涨
//   AnimalCount 点，攒满 ProductionAnimalSecondsPerYield 产 1 份
//   进存货。鸡 1800（满栏 6 只约 300 秒一蛋、单只 1800 秒）、
//   羊 2400（满栏 4 只约 600 秒一份奶）。存货上限 20 份（= 建议
//   堆叠上限，一次收满正好一格）；存货满时进度不再累计（不攒
//   隐形库存）但饱食照常消耗，催玩家及时收获。产出物品 Egg /
//   SheepMilk 已于 2027-01-01 集成批登记默认物品表（见
//   Docs/LivestockPen.md），收获 GrantItems 正常入包。
// - 容量：鸡栏 6 只、羊栏 4 只（栏体约 3x3 米，羊体型大）。
//   容量是物种相关的，混养不开放（见枚举注释）。
// - 手机架构：不开 Tick。5 秒一拍（0.2Hz）定时器推进饱食/产出，
//   首拍随机错峰；空栏或饱食归零（停产）时定时器停掉零开销，
//   喂食后重启。数值远距照常推进（远处停产与玩家预期不符，
//   同菜园生长口径），距离裁剪只裁视觉刷新。单 Actor，动物是
//   本 Actor 内的占位组件不是独立 Pawn，无 AI/动画开销。
// - 占位视觉不是白膜：木栅栏（立柱+双层横杆）+ 食槽 + 棚顶
//   基础形拼装、灰黄低饱和末世染色；动物占位按只数显形（鸡
//   小体灰白、羊大体灰褐，固定站位不游走——游走要 Tick/动画，
//   手机口径不做，正式模型接入后由蓝图/动画系统接管）。正式
//   棚舍网格可在蓝图指定 ShelterMesh（不染色）；栅栏/动物占位
//   的替换口径见 Docs/LivestockPen.md。
// - 交互命名与主角对齐：主角 ALDPlayerCharacter::Interact()
//   射线命中 HitBox（Visibility 通道）后调本类 Interact，与
//   菜园/雨水收集器同签名同口径；HitBox 同时挡 Pawn 防穿栏。
//   战斗按钮/物品栏布局不受本类影响。
// ⚠️ 未编译验证（本机无 UE 环境），数值均为骨架值待真机手玩调。
// ============================================================================
UCLASS(Blueprintable)
class LASTDAWN_API ALDLivestockPen : public AActor
{
	GENERATED_BODY()
public:
	ALDLivestockPen();
	virtual void BeginPlay() override;
	virtual void EndPlay(const EEndPlayReason::Type EndPlayReason) override;

	// 占位拼装布局表（四角立柱+四边双层横杆+棚顶+食槽，
	// Cube 缩放口径）：本体构造期与建造 ghost 实形预览共用
	// 同一张表，预览形状与实放空栏一致不漂移。不含动物占位
	//（自建栏空栏开局，预览无动物与实放一致）。静态表只建
	// 一次，ghost 换构件时读表拼池内件、不新建 Actor。
	static const TArray<FLDPreviewPartLayout>& GetPlaceholderPartLayouts();

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Livestock")
	USceneComponent* Root = nullptr;
	// 交互/阻挡盒：Visibility 供 Interact 射线命中、Pawn 防穿栏
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Livestock")
	UBoxComponent* HitBox = nullptr;
	// 棚舍网格占位：蓝图/关卡指定正式网格（不染色）；未指定则
	// BeginPlay 用引擎 Cube 拼棚顶占位（见类注释）
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Livestock")
	UStaticMeshComponent* ShelterMesh = nullptr;
	// 食槽（Cube 染色拼装常驻，饱食状态靠提示文案不靠食槽显隐）
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Livestock")
	UStaticMeshComponent* TroughMesh = nullptr;
	// 栅栏拼装件（立柱+横杆，构造期定形、BeginPlay 挂 Cube 染色）
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Livestock")
	TArray<UStaticMeshComponent*> FenceParts;
	// 动物占位件（上限 = 两物种容量较大者，构造期定形；按只数
	// 显隐、按物种缩放染色，固定站位）
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Livestock")
	TArray<UStaticMeshComponent*> AnimalProxies;

	// 存档对号标记：关卡里每栏填唯一值（如 Pen_Camp_01），集成
	// 存档按此匹配 FLDLivestockPenSaveData；留空则无法按 Id 恢复
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Livestock")
	FName PenId = NAME_None;
	// 交互距离（cm，与主角 InteractRange 350、菜园/收集器对齐）
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Livestock",
		meta = (ClampMin = "0.0"))
	float InteractRange = 350.f;
	// 视觉刷新裁剪距离（cm）：玩家远于此不刷动物显隐（产出照常）
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Livestock",
		meta = (ClampMin = "0.0"))
	float VisualCullDistance = 6000.f;

	// 容量上限（只）：鸡小羊大，见类注释
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Livestock|Capacity",
		meta = (ClampMin = "1"))
	int32 ChickenCapacity = 6;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Livestock|Capacity",
		meta = (ClampMin = "1"))
	int32 SheepCapacity = 4;
	// 存货上限（份）：20 = 建议产出堆叠上限，一次收满正好一格
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Livestock|Capacity",
		meta = (ClampMin = "1"))
	int32 StoredYieldCapacity = 20;

	// 饲料物品 Id：物品表无专用饲料，用 Fiber 代草料（见类注释）
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Livestock|Feed")
	FName ChickenFeedItemId = TEXT("Fiber");
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Livestock|Feed")
	FName SheepFeedItemId = TEXT("Fiber");
	// 喂一次每只消耗的饲料数（整栏一次喂，造价 = 此值 x 只数）
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Livestock|Feed",
		meta = (ClampMin = "1"))
	int32 ChickenFeedPerAnimal = 1;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Livestock|Feed",
		meta = (ClampMin = "1"))
	int32 SheepFeedPerAnimal = 2;
	// 喂一次增加的饱食秒数（约一昼夜）与饱食上限（可预喂两顿）
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Livestock|Feed",
		meta = (ClampMin = "1.0"))
	float SatietySecondsPerFeed = 1200.f;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Livestock|Feed",
		meta = (ClampMin = "1.0"))
	float MaxSatietySeconds = 2400.f;

	// 产出物品 Id：Egg / SheepMilk 已于 2027-01-01 集成批
	// 登记默认物品表（鸡蛋/羊奶，见 Docs/LivestockPen.md）
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Livestock|Yield")
	FName ChickenYieldItemId = TEXT("Egg");
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Livestock|Yield")
	FName SheepYieldItemId = TEXT("SheepMilk");
	// 产 1 份所需的动物·秒（满栏鸡约 300 秒/蛋、满栏羊约
	// 600 秒/奶，口径见类注释）
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Livestock|Yield",
		meta = (ClampMin = "1.0"))
	float ChickenAnimalSecondsPerYield = 1800.f;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Livestock|Yield",
		meta = (ClampMin = "1.0"))
	float SheepAnimalSecondsPerYield = 2400.f;
	// 产出检查间隔（秒）：默认 5 秒 = 0.2Hz，手机低频口径
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Livestock|Yield",
		meta = (ClampMin = "1.0"))
	float ProductionCheckIntervalSeconds = 5.f;

	// 开局预置（关卡摆景/营地初始栏）：BeginPlay 直接落状态不
	// 广播事件；正常玩法空栏由玩家抓/买动物入栏
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Livestock|Initial")
	ELDLivestockSpecies InitialSpecies = ELDLivestockSpecies::None;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Livestock|Initial",
		meta = (ClampMin = "0"))
	int32 InitialAnimalCount = 0;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Livestock|Initial",
		meta = (ClampMin = "0.0"))
	float InitialSatietySeconds = 0.f;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Livestock|Initial",
		meta = (ClampMin = "0"))
	int32 InitialStoredYieldCount = 0;

	UPROPERTY(BlueprintAssignable, Category = "Livestock")
	FOnLDLivestockFeedRequested OnLivestockFeedRequested;
	UPROPERTY(BlueprintAssignable, Category = "Livestock")
	FOnLDLivestockFed OnLivestockFed;
	UPROPERTY(BlueprintAssignable, Category = "Livestock")
	FOnLDLivestockHarvested OnLivestockHarvested;
	UPROPERTY(BlueprintAssignable, Category = "Livestock")
	FOnLDLivestockStateChanged OnLivestockStateChanged;

	// 统一交互入口（主角 Interact 射线命中本栏时集成方调用，
	// 与菜园/收集器同签名；Interactor 传空按玩家 Pawn 算距离）。
	// 优先级：有存货->收获（无人监听收获委托则返回 false 存货
	// 保留，防未接线吞产出）；否则可喂食->请求喂食（无监听则
	// 骨架兜底免费喂）；空栏/饱食已满且无存货返回 false 无动作。
	// 超出 InteractRange 返回 false。返回 true = 本次已被处理。
	UFUNCTION(BlueprintCallable, Category = "Livestock|Interact")
	bool Interact(AActor* Interactor);
	// HUD 交互提示文案（如「收获鸡蛋 x3」「喂食（纤维 x6）」
	// 「鸡 x6 · 产出中」「羊 x4 · 已停产，需喂食」「畜牧围栏（空）」）；
	// 文案暂为中文直写，未接本地化表
	UFUNCTION(BlueprintPure, Category = "Livestock|Interact")
	FText GetInteractPrompt() const;

	// 动物入栏：空栏定种、异种拒绝、满栏拒绝，返回是否入栏。
	// 本函数不扣任何物品/货币——抓捕/购买的代价由集成方在调用
	// 前处理，失败不要调（与 TryPlant 不扣种子同口径）。
	UFUNCTION(BlueprintCallable, Category = "Livestock")
	bool TryAddAnimal(ELDLivestockSpecies InSpecies);
	// 移出一只（放生/屠宰/出售由集成方决定后续产出）：返回移出
	// 前的物种，空栏返回 None。最后一只移出后物种回 None、饱食
	// 与产出进度清零，存货保留可继续收获。
	UFUNCTION(BlueprintCallable, Category = "Livestock")
	ELDLivestockSpecies RemoveAnimal();
	// 当前是否可喂食（有动物且饱食未满）：集成方扣饲料前先查，
	// 不可喂就别扣（防饱食已满还吞饲料）
	UFUNCTION(BlueprintPure, Category = "Livestock")
	bool CanFeed() const;
	// 喂一次的饲料造价（物品 Id x 总数；空栏返回 None x0）
	UFUNCTION(BlueprintPure, Category = "Livestock")
	FLDItemAmount GetFeedCost() const;
	// 喂食：饱食 += SatietySecondsPerFeed（钳到上限）并重启产出
	// 定时器。本函数不扣饲料——集成方先 RemoveItem 扣成功再调
	//（或听 OnLivestockFeedRequested 后扣费回调）。不可喂返回
	// false 且状态不变（集成方若已误扣需自行 GrantItems 退回，
	// 正常路径先查 CanFeed 不会走到这里）。
	UFUNCTION(BlueprintCallable, Category = "Livestock")
	bool TryFeed();
	// 收获：取走全部存货。成功时存货清空、产出包写 OutResult 并
	// 广播 OnLivestockHarvested，返回 true；无存货返回 false 且
	// OutResult 清空。满包不吞的保证方式见委托注释（收获前
	// CapacityFor 预检，或 GrantItems 溢出暂存）。
	UFUNCTION(BlueprintCallable, Category = "Livestock")
	bool TryHarvest(AActor* Interactor, FLDLivestockHarvestResult& OutResult);
	// 快进模拟若干真实秒（按检查间隔分步，饱食/产出口径与正常
	// 定时器完全一致）：离线结算、调试催产、自动化验证用。
	// 空栏/停产时无动作（饱食归零后剩余秒数不再推进）。
	UFUNCTION(BlueprintCallable, Category = "Livestock")
	void SimulateSeconds(float Seconds);

	UFUNCTION(BlueprintPure, Category = "Livestock")
	ELDLivestockSpecies GetSpecies() const { return Species; }
	UFUNCTION(BlueprintPure, Category = "Livestock")
	int32 GetAnimalCount() const { return AnimalCount; }
	// 当前物种容量（空栏返回 0；入栏前预判用 TryAddAnimal 返回值）
	UFUNCTION(BlueprintPure, Category = "Livestock")
	int32 GetCapacity() const;
	UFUNCTION(BlueprintPure, Category = "Livestock")
	bool IsFull() const { return AnimalCount > 0 && AnimalCount >= GetCapacity(); }
	UFUNCTION(BlueprintPure, Category = "Livestock")
	float GetSatietySecondsRemaining() const { return SatietySecondsRemaining; }
	// 是否在产出（有动物且饱食 >0）；false 且有动物 = 已停产需喂食
	UFUNCTION(BlueprintPure, Category = "Livestock")
	bool IsProducing() const { return AnimalCount > 0 && SatietySecondsRemaining > 0.f; }
	UFUNCTION(BlueprintPure, Category = "Livestock")
	int32 GetStoredYieldCount() const { return StoredYieldCount; }
	// 存货物品 Id（无存货为 None；收获前满包预检用）
	UFUNCTION(BlueprintPure, Category = "Livestock")
	FName GetStoredYieldItemId() const { return StoredYieldItemId; }
	// 下一份产出进度 0~1（HUD/提示用；存货满或停产时为当前值不涨）
	UFUNCTION(BlueprintPure, Category = "Livestock")
	float GetProductionProgress01() const;

	// 存档导出/导入（结构口径见 FLDLivestockPenSaveData 注释，
	// 含尚未接入存档的集成说明）。ImportState 不广播事件，只
	// 恢复状态、重启定时器、刷视觉；数值全部钳到合法范围防坏档；
	// PenId 以本栏配置为准不被存档覆盖。须在 BeginPlay 之后调用。
	FLDLivestockPenSaveData ExportState() const;
	void ImportState(const FLDLivestockPenSaveData& Data);

private:
	// 产出定时器一拍：推进 StepProduction 并按距离裁剪刷视觉
	void ProductionCheck();
	// 推进 DeltaSeconds 的饱食消耗/产出累计（定时器与
	// SimulateSeconds 共用，保证两条路径口径一致）
	void StepProduction(float DeltaSeconds);
	// 按当前状态启停产出定时器（产出中跑，空栏/停产停）
	void RefreshTimer();
	// 物种容量（None 返回 0）；GetCapacity 与钳制共用
	int32 CapacityForSpecies(ELDLivestockSpecies InSpecies) const;
	// 物种产出物品 Id / 每份动物·秒（None 返回 None / 1 防除零）
	FName YieldItemIdForSpecies(ELDLivestockSpecies InSpecies) const;
	float AnimalSecondsPerYieldForSpecies(ELDLivestockSpecies InSpecies) const;
	// 状态变化统一收尾：刷视觉 + 标脏 + 广播（监听方看到新状态）
	void NotifyStateChanged();
	// 占位拼装落地：未指定正式网格的组件挂引擎 Cube 并染色
	//（BeginPlay 一次；正式 ShelterMesh 不动）
	void EnsurePlaceholderVisuals();
	// 按只数/物种刷动物占位显隐与缩放染色（交互/近距定时器调用）
	void RefreshVisual();
	// 占位色写入（动态材质实例 Color/BaseColor/Tint 同名参数，
	// 与 LDCropPlot 占位色调同口径；无 MID 时静默）
	void ApplyPlaceholderTint(UMaterialInstanceDynamic*& Mid,
		UStaticMeshComponent* MeshComp, const FLinearColor& Color);

	ELDLivestockSpecies Species = ELDLivestockSpecies::None;
	int32 AnimalCount = 0;
	float SatietySecondsRemaining = 0.f;
	float ProductionProgressAnimalSeconds = 0.f;
	int32 StoredYieldCount = 0;
	FName StoredYieldItemId = NAME_None;

	bool bShelterPlaceholder = false;
	// 占位动态材质（仅占位件创建；UPROPERTY 防 GC）。栅栏/动物
	// 件数构造期固定，数组与组件数组同下标对应
	UPROPERTY(Transient)
	UMaterialInstanceDynamic* ShelterTintMaterial = nullptr;
	UPROPERTY(Transient)
	UMaterialInstanceDynamic* TroughTintMaterial = nullptr;
	UPROPERTY(Transient)
	TArray<UMaterialInstanceDynamic*> FenceTintMaterials;
	UPROPERTY(Transient)
	TArray<UMaterialInstanceDynamic*> AnimalTintMaterials;

	FTimerHandle ProductionTimer;
};

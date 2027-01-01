#pragma once
#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "TimerManager.h"
#include "LDCropPlot.generated.h"

class USceneComponent;
class UStaticMeshComponent;
class UMaterialInstanceDynamic;
class ALDCropPlot;

// 作物生长阶段：空地 -> 种子 -> 幼苗 -> 成熟；缺水太久 -> 枯萎
//（铲除后回空地）。阶段由生长进度推导（见 SproutThreshold），
// 只有 Empty / Withered 是独立状态，不看进度。
UENUM(BlueprintType)
enum class ELDCropStage : uint8
{
	Empty,    // 空地，可播种
	Seed,     // 已播种，进度 < SproutThreshold
	Sprout,   // 幼苗，SproutThreshold <= 进度 < 1
	Mature,   // 成熟，可收获（久置缺水同样会枯萎，催玩家及时收）
	Withered  // 枯萎，交互铲除后回空地，无产出
};

// 一次收获的产出包：主产出 + 返还种子。经 OnCropHarvested 委托 /
// TryHarvest 出参交给集成方入包，本类不直接碰背包（与背包组件
// OnItemDiscarded 不耦合场景同一口径，方向相反）。
USTRUCT(BlueprintType)
struct LASTDAWN_API FLDCropHarvestResult
{
	GENERATED_BODY()
	UPROPERTY(BlueprintReadOnly, Category = "Crop") FName YieldItemId = NAME_None;
	UPROPERTY(BlueprintReadOnly, Category = "Crop") int32 YieldCount = 0;
	// 返还的种子（SeedItemId + SeedReturnCount），可再播下一茬
	UPROPERTY(BlueprintReadOnly, Category = "Crop") FName SeedItemId = NAME_None;
	UPROPERTY(BlueprintReadOnly, Category = "Crop") int32 SeedReturnCount = 0;
};

// 种植地块存档（纯数据，无 UObject 引用，与 Systems/LDSystemSaveData.h
// 各结构同口径）。已接入存档（v7）：ULDSaveSubsystem 存档时全图
// 收集 ExportState 进 FLDWorldSaveData.CropPlots，读档按 PlotId
// 对号 ImportState；旧档（v6 及以前）无此数组，地块保持关卡初始
// 状态。PlotId 是关卡里每块地的唯一标记（营地菜园 Plot_Camp_01
// ..06，见 create_main_level.py CROP_PLOT_PLACEMENTS），为空不
// 入档；生长/浇水等调参不进存档，仍以关卡/蓝图配置为准。离线
// 生长不结算：存的是进度与湿度本身，读档后从原进度继续（若要
// 离线结算，读档后调 SimulateSeconds(离线秒数) 即可，口径自定）。
// 阶段变化经 SetStage 标脏触发合并自动存（枯萎/成熟/铲除这类
// 不动背包的变化也不会漏存）；湿度/进度连续变化不标脏，靠下一次
// 存档捕获当刻值。
USTRUCT(BlueprintType)
struct LASTDAWN_API FLDCropPlotSaveData
{
	GENERATED_BODY()
	UPROPERTY() FName PlotId = NAME_None;
	UPROPERTY() ELDCropStage Stage = ELDCropStage::Empty;
	UPROPERTY() FName SeedItemId = NAME_None;
	UPROPERTY() FName YieldItemId = NAME_None;
	UPROPERTY() int32 YieldCount = 0;
	UPROPERTY() float GrowthProgress01 = 0.f;
	UPROPERTY() float Moisture01 = 0.f;
	// 已连续缺水（湿度为 0）秒数，枯萎判定靠它，读档不能清零
	UPROPERTY() float DrySeconds = 0.f;
	// 已累计冻害秒数（v34 温室批新增，见类注释冻害口径）：
	// 旧档无此字段反序列化为 0（无冻害累计，与旧档无冻害
	// 系统的实际状态一致），读档不整段跳过地块恢复；之后
	// 写档开始捕获，防读档清零冻害倒计时刷冬季生存。
	UPROPERTY() float FrostSeconds = 0.f;
	// 施肥状态（v39 堆肥批新增，Docs/CompostBin.md §4）：
	// 旧档无此两字段反序列化为默认 1/0（未施肥，与旧档无
	// 施肥系统的实际状态一致），读档不整段跳过地块恢复、
	// 同 FrostSeconds 口径；之后写档开始捕获，防读档清掉
	// 已消耗有机肥换来的肥效。
	UPROPERTY() float FertilizerGrowthMultiplier = 1.f;
	UPROPERTY() float FertilizerRemainingSeconds = 0.f;
};

// 作物定义（种子 -> 产出对照表，Docs/WheatPlanting.md）：
// 已登记作物走本表（TryPlantSeed 按种子查表播种），未登记
// 种子仍可经 TryPlant 自定义产出、走地块默认时长/固定返种
// 兜底。生长时长用相对地块 GrowthDurationSeconds 的倍率，
// 关卡/蓝图改基准时长时各作物同比例缩放；返种为概率返还
// （SeedReturnChance 掷中才返 SeedReturnCount 颗），期望
// 返种 <1 的作物靠游商补种维持、不指数刷种。作物种类不
// 新增存档字段：SeedItemId/YieldItemId/YieldCount 本就进
// FLDCropPlotSaveData（v7 起），读档按 SeedItemId 查本表
// 还原时长倍率/返种概率，旧档无小麦地块不受影响、不升版。
USTRUCT(BlueprintType)
struct LASTDAWN_API FLDCropDef
{
	GENERATED_BODY()
	UPROPERTY(BlueprintReadOnly, Category = "Crop") FName SeedItemId = NAME_None;
	UPROPERTY(BlueprintReadOnly, Category = "Crop") FName YieldItemId = NAME_None;
	UPROPERTY(BlueprintReadOnly, Category = "Crop") int32 YieldCount = 0;
	// 相对地块 GrowthDurationSeconds 的生长时长倍率（1=同基准）
	UPROPERTY(BlueprintReadOnly, Category = "Crop") float GrowthDurationMultiplier = 1.f;
	// 收获返种概率 0~1（1=必返，通用作物旧口径）
	UPROPERTY(BlueprintReadOnly, Category = "Crop") float SeedReturnChance = 1.f;
	UPROPERTY(BlueprintReadOnly, Category = "Crop") int32 SeedReturnCount = 1;
};

// 播种/浇水请求：空地/缺水时玩家交互触发，集成方监听后自行扣
// 种子/水并回调 TryPlant / Water（扣费失败就什么都不调，地块
// 状态不变）。未绑定监听时 Interact 走骨架兜底：按默认种子免费
// 播种、免费浇水，保证无集成时地块也能玩（见 Interact 注释）。
DECLARE_DYNAMIC_MULTICAST_DELEGATE_TwoParams(FOnLDCropInteractRequest, ALDCropPlot*, Plot, AActor*, Interactor);
// 播种成功 / 浇水成功（蓝图接音效/粒子/UI 提示）
DECLARE_DYNAMIC_MULTICAST_DELEGATE_TwoParams(FOnLDCropPlanted, ALDCropPlot*, Plot, FName, SeedItemId);
DECLARE_DYNAMIC_MULTICAST_DELEGATE_OneParam(FOnLDCropWatered, ALDCropPlot*, Plot);
// 阶段变化（含枯萎、收获后回空地）：UI/蓝图演出统一听这个
DECLARE_DYNAMIC_MULTICAST_DELEGATE_TwoParams(FOnLDCropStageChanged, ALDCropPlot*, Plot, ELDCropStage, NewStage);
// 收获成功：产出包交给集成方入包。满包不吞由集成方保证，二选一：
// ① 收获前先查 ULDInventoryComponent::CapacityFor(YieldItemId)
//    （GetYieldItemId/GetYieldCount 可预读），装不下就别调
//    TryHarvest，作物留在地里保持成熟；
// ② 直接 GrantItems 入包，装不下的部分进 PendingOverflow 暂存
//    随存档落盘、腾位自动补发，不丢失。
// 本类广播时地块已经清空，不做「入包失败退回地里」的回滚。
DECLARE_DYNAMIC_MULTICAST_DELEGATE_ThreeParams(FOnLDCropHarvested, ALDCropPlot*, Plot, AActor*, Interactor, FLDCropHarvestResult, Result);

// ============================================================================
// 种植地块（菜园一块地一株作物，末世自给自足的种植线）
// - 生长计时口径：真实秒。GrowthDurationSeconds 默认 1200 秒，
//   与 ALDDayNightCycle.DayLengthSeconds 默认值同量级，即「种下
//   约一昼夜成熟」；不直接读昼夜 Actor（免全图查找、读档口径
//   简单），关卡改昼夜长度时把本值同步改即可。湿度充足时全速
//   生长；湿度低于 DryThreshold01 降为 DryGrowthMultiplier 倍速；
//   湿度归零停止生长并累计缺水秒数，超过 WitherAfterDrySeconds
//   枯萎。浇水 Water() 把湿度补满并清缺水累计。
// - 手机架构：不开 Tick。生长/湿度走 5 秒一拍（0.2Hz）定时器，
//   首拍随机错峰防全菜园同帧齐跳；空地/枯萎时定时器停掉零开销。
//   生长本身只是几次浮点运算，距离再远也照常推进（裁掉生长会
//   让远处作物停长，与玩家预期不符）；距离裁剪只裁视觉刷新：
//   玩家远于 VisualCullDistance 时不刷缩放/变色，靠近后下一拍
//   （<=5 秒）自动补刷，交互时立即强刷。
// - 占位视觉：SoilMesh（土垄）/ CropMesh（植株）网格在蓝图子类
//   或关卡实例指定，C++ 不绑资产路径（与 LDCampfire.LogMesh 同
//   口径）。未指定网格时 BeginPlay 用引擎 Cube 占位并按阶段
//   缩放+变色，颜色走灰黄低饱和兜底（末世感，不做鲜艳网游色，
//   绝不白膜）；指定了正式网格只按阶段缩放（以 BeginPlay 时的
//   初始缩放为基准），不染色、不动美术原色。土垄占位色随湿度
//   变深浅，一眼看出要不要浇水。
// - 交互命名与主角对齐：主角 ALDPlayerCharacter::Interact() 是
//   统一入口（键鼠/手柄/触屏 HUD 交互按钮共用），射线命中本
//   地块后由集成方调本类 Interact(Interactor)（与 NPC 的
//   ALDCampNpcCharacter::Interact(AActor*) 同签名同口径）。
//   土垄组件带 Visibility 通道碰撞供交互射线命中，植株无碰撞
//   不挡射线。战斗按钮/物品栏布局不受本类影响。
// - 物品 Id 口径：种子/产出都是 FName 物品 Id，与背包
//   ULDInventoryComponent 的 ItemId 一致。"CropSeed"/"WheatSeed"
//   与产出 "Food"/"Wheat" 均已登记内置物品表
//   （Systems/LDItemTypes.cpp）。已登记作物（通用作物/小麦）
//   的种子->产出/时长/返种对照见 FLDCropDef 定义表，集成方
//   扣种子后调 TryPlantSeed(SeedItemId) 即可；未登记种子仍可
//   经 TryPlant 自带产出播种（走地块默认时长/固定返种）。
//   施肥/温室/灌溉/冻害/季节倍率全部走 StepGrowth 既有连乘
//   通道，小麦不另开结算（Docs/WheatPlanting.md）。
// - 雨天自动浇水不在本类硬编码：集成方听天气系统
//   （World/LDWeatherSystem.h 的 ELDWeather::Rain）后对地块调
//   Water() 即可，避免每块地各自全图找天气 Actor。
// - 冬季/寒潮冻害与温室庇护（v34 温室批，World/LDGreenhouse）：
//   露天作物冬季（ULDSeasonComponent 当前季=冬）生长
//   xWinterGrowthMultiplier 并累计冻害，寒潮进行中
//   （ULDColdSnapComponent::IsColdSnapActive）生长再
//   xColdSnapGrowthMultiplier 且冻害累计 xColdSnapFrostRate
//   倍速；冻害累计满 FrostWitherSeconds 枯萎（成熟久置同样
//   适用，催冬季及时收获/建温室），非冰冻期冻害以
//   FrostThawRate 倍速消退。气候现查玩家 Pawn 季节/寒潮
//   组件（同 ALDSpawnDirector 口径，4 秒缓存防 SimulateSeconds
//   分步重复查，找不到按非冬/无寒潮不冻）。温室经
//   SetGreenhouseShelter 登记庇护参数：生长倍率/湿度蒸发
//   倍率直接乘进 StepGrowth，防冻标记为真时冬季/寒潮减速
//   与冻害累计全免（冻害转消退）；庇护源弱引用失效自动按
//   露天算，温室拆除/破损由其 ClearGreenhouseShelter 注销。
// ⚠️ 未编译验证（本机无 UE 环境），数值均为骨架值待真机手玩调。
// ============================================================================
UCLASS(Blueprintable)
class LASTDAWN_API ALDCropPlot : public AActor
{
	GENERATED_BODY()
public:
	ALDCropPlot();
	virtual void BeginPlay() override;
	virtual void EndPlay(const EEndPlayReason::Type EndPlayReason) override;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Crop")
	USceneComponent* Root = nullptr;
	// 土垄网格占位：蓝图/关卡指定正式网格；未指定则 Cube 占位。
	// 带 Visibility 碰撞供主角 Interact 射线命中（见类注释）
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Crop")
	UStaticMeshComponent* SoilMesh = nullptr;
	// 植株网格占位：按阶段缩放；未指定则 Cube 占位并按阶段变色
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Crop")
	UStaticMeshComponent* CropMesh = nullptr;

	// 存档对号标记：关卡里每块地填唯一值（如 Plot_Camp_01），
	// 集成存档按此匹配 FLDCropPlotSaveData；留空则无法按 Id 恢复
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Crop")
	FName PlotId = NAME_None;
	// 交互距离（cm，与主角 InteractRange 350、NPC InteractRange 对齐）
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Crop",
		meta = (ClampMin = "0.0"))
	float InteractRange = 350.f;
	// 视觉刷新裁剪距离（cm）：玩家远于此不刷缩放/变色（生长照常）
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Crop",
		meta = (ClampMin = "0.0"))
	float VisualCullDistance = 6000.f;

	// 默认种子物品 Id（骨架兜底播种用；集成扣种子时以实际种子为准，
	// 经 TryPlant 传入）。"CropSeed" 已登记进物品表，见类注释
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Crop|Planting")
	FName DefaultSeedItemId = TEXT("CropSeed");
	// 默认产出（TryPlant 未传产出时用）：Food 已在内置物品表内
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Crop|Planting")
	FName DefaultYieldItemId = TEXT("Food");
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Crop|Planting",
		meta = (ClampMin = "1"))
	int32 DefaultYieldCount = 3;
	// 收获返还种子数（0 = 不返还）；返还的种子 Id 即播种时的种子。
	// 已登记作物以 FLDCropDef 的概率返种为准，本值只作未登记
	// 种子的固定返还兜底
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Crop|Planting",
		meta = (ClampMin = "0"))
	int32 SeedReturnCount = 1;

	// 湿度充足时从播种到成熟的真实秒数（默认约一昼夜，见类注释）
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Crop|Growth",
		meta = (ClampMin = "1.0"))
	float GrowthDurationSeconds = 1200.f;
	// 幼苗阶段起点（生长进度 0~1）
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Crop|Growth",
		meta = (ClampMin = "0.0", ClampMax = "1.0"))
	float SproutThreshold = 0.35f;
	// 湿度从满到干的秒数（默认半个昼夜：一茬作物约浇两次水）
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Crop|Growth",
		meta = (ClampMin = "1.0"))
	float MoistureDrySeconds = 600.f;
	// 湿度低于此值（0~1）生长减速，且 NeedsWater() 为真
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Crop|Growth",
		meta = (ClampMin = "0.0", ClampMax = "1.0"))
	float DryThreshold01 = 0.25f;
	// 缺水（湿度低于阈值但未归零）时的生长倍率
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Crop|Growth",
		meta = (ClampMin = "0.0", ClampMax = "1.0"))
	float DryGrowthMultiplier = 0.25f;
	// 湿度归零后连续缺水多久枯萎（秒；成熟久置缺水同样适用）
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Crop|Growth",
		meta = (ClampMin = "1.0"))
	float WitherAfterDrySeconds = 300.f;
	// 生长检查间隔（秒）：默认 5 秒 = 0.2Hz，手机低频口径
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Crop|Growth",
		meta = (ClampMin = "1.0"))
	float GrowthCheckIntervalSeconds = 5.f;
	// 露天冬季生长倍率（温室防冻庇护下不适用，见类注释）
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Crop|Frost",
		meta = (ClampMin = "0.0", ClampMax = "1.0"))
	float WinterGrowthMultiplier = 0.35f;
	// 露天寒潮进行中生长倍率（与冬季倍率连乘；防冻庇护下不适用）
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Crop|Frost",
		meta = (ClampMin = "0.0", ClampMax = "1.0"))
	float ColdSnapGrowthMultiplier = 0.5f;
	// 冻害累计满多少秒枯萎（冬季露天 1 秒计 1 秒：默认 1800
	// 约 1.5 个游戏日，冬季种下露天作物基本熬不到成熟，建
	// 温室或抢收成熟作物才是正解；骨架值待真机手玩调）
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Crop|Frost",
		meta = (ClampMin = "1.0"))
	float FrostWitherSeconds = 1800.f;
	// 寒潮期间冻害累计倍速（300 秒寒潮约计 1200 秒冻害，
	// 秋季单场寒潮冻不死、冬季叠寒潮接近枯萎线）
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Crop|Frost",
		meta = (ClampMin = "0.0"))
	float ColdSnapFrostRateMultiplier = 4.f;
	// 非冰冻期（或防冻庇护下）冻害消退倍速
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Crop|Frost",
		meta = (ClampMin = "0.0"))
	float FrostThawRateMultiplier = 2.f;

	// 开局预置作物（关卡摆景/演示菜园）：BeginPlay 按默认种子播下，
	// 进度/湿度取下面两值；正常玩法地块留空由玩家播种
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Crop|Initial")
	bool bStartPlanted = false;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Crop|Initial",
		meta = (ClampMin = "0.0", ClampMax = "1.0"))
	float InitialGrowthProgress01 = 0.f;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Crop|Initial",
		meta = (ClampMin = "0.0", ClampMax = "1.0"))
	float InitialMoisture01 = 0.6f;

	UPROPERTY(BlueprintAssignable, Category = "Crop")
	FOnLDCropInteractRequest OnCropPlantRequested;
	UPROPERTY(BlueprintAssignable, Category = "Crop")
	FOnLDCropInteractRequest OnCropWaterRequested;
	UPROPERTY(BlueprintAssignable, Category = "Crop")
	FOnLDCropPlanted OnCropPlanted;
	UPROPERTY(BlueprintAssignable, Category = "Crop")
	FOnLDCropWatered OnCropWatered;
	UPROPERTY(BlueprintAssignable, Category = "Crop")
	FOnLDCropStageChanged OnCropStageChanged;
	UPROPERTY(BlueprintAssignable, Category = "Crop")
	FOnLDCropHarvested OnCropHarvested;

	// 统一交互入口（主角 Interact 射线命中本块地时集成方调用，
	// 与 NPC Interact 同签名；Interactor 传空按玩家 Pawn 算距离）。
	// 按阶段分发：空地->请求播种（无监听则默认种子兜底播种）；
	// 生长中且缺水->请求浇水（无监听则兜底浇水），不缺水返回
	// false 无动作（进度看 GetInteractPrompt）；成熟->收获；
	// 枯萎->铲除回空地。超出 InteractRange 返回 false。
	// 返回 true 表示本次交互已被处理（含已发出请求委托）。
	UFUNCTION(BlueprintCallable, Category = "Crop|Interact")
	bool Interact(AActor* Interactor);
	// HUD 交互提示文案（按阶段/湿度生成，如「播种」「浇水」
	// 「收获」「铲除枯萎作物」「生长中 45%」）；空地/枯萎也可
	// 供准星提示直接显示。文案暂为中文直写，未接本地化表。
	UFUNCTION(BlueprintPure, Category = "Crop|Interact")
	FText GetInteractPrompt() const;

	// 播种：仅空地可播，SeedItemId 为空返回 false。YieldItemId
	// 为空或 YieldCount<=0 时用 DefaultYield*。本函数不扣种子——
	// 集成方先从背包 RemoveItem 扣种子成功再调这里（或听
	// OnCropPlantRequested 后扣费回调），扣费失败不要调。
	UFUNCTION(BlueprintCallable, Category = "Crop")
	bool TryPlant(FName SeedItemId, FName YieldItemId, int32 YieldCount);
	// 按作物定义表播种：查 FLDCropDef 得产出后走 TryPlant，
	// 未登记种子返回 false（不播种、集成方不要扣种子或扣后
	// 全额退回）。本函数同样不扣种子，口径同 TryPlant。
	UFUNCTION(BlueprintCallable, Category = "Crop")
	bool TryPlantSeed(FName SeedItemId);
	// 查作物定义（未登记返回 false，OutDef 清空）：集成方播种
	// 前预检/提示文案用，表内容见 .cpp CropDefs()
	UFUNCTION(BlueprintPure, Category = "Crop")
	static bool FindCropDef(FName SeedItemId, FLDCropDef& OutDef);
	// 已登记作物定义表只读副本（顺序即表内登记顺序）：选种
	// 面板/图鉴等需要枚举全部作物时用，改返回值不影响原表。
	// 表很小（当前 2 条），按值返回免暴露内部存储。
	UFUNCTION(BlueprintPure, Category = "Crop")
	static TArray<FLDCropDef> GetCropDefs();
	// 已登记可播种子 Id 列表（登记顺序，当前 CropSeed/
	// WheatSeed）：集成方播种分流时逐个查背包 CountItem 组装
	// 可播选项（0 种 Toast / 1 种直播 / 多种弹选种面板，
	// Docs/WheatPlanting.md §8），新作物登记进表自动纳入，
	// 分流处不用再写死种子 Id。
	UFUNCTION(BlueprintPure, Category = "Crop")
	static TArray<FName> GetRegisteredSeedItemIds();
	// 当前作物实际生长时长（秒）：地块基准 x 定义表倍率；
	// 空地/未登记种子为基准时长本身。HUD 预计成熟提示用
	UFUNCTION(BlueprintPure, Category = "Crop")
	float GetActiveGrowthDurationSeconds() const;
	// 浇水：湿度补 Amount01（钳到 1）并清缺水累计。仅生长中/
	// 成熟可浇，空地/枯萎返回当前湿度不变。雨天集成方调这里。
	UFUNCTION(BlueprintCallable, Category = "Crop")
	float Water(float Amount01 = 1.f);
	// 收获：仅成熟可收。成功时地块清空回空地、产出包写 OutResult
	// 并广播 OnCropHarvested，返回 true；未成熟返回 false 且
	// OutResult 清空。满包不吞的保证方式见 OnCropHarvested 注释
	// （收获前 CapacityFor 预检，或 GrantItems 溢出暂存）。
	UFUNCTION(BlueprintCallable, Category = "Crop")
	bool TryHarvest(AActor* Interactor, FLDCropHarvestResult& OutResult);
	// 铲除枯萎作物回空地（仅枯萎阶段有效，返回是否铲除）
	UFUNCTION(BlueprintCallable, Category = "Crop")
	bool ClearWithered();
	// 强制重置为空地（调试/剧情清场用；不广播收获，阶段变化照常广播）
	UFUNCTION(BlueprintCallable, Category = "Crop")
	void ResetPlot();
	// 快进模拟若干真实秒（按检查间隔分步推进，枯萎/阶段口径与
	// 正常定时器完全一致）：离线结算、调试催熟、自动化验证用。
	// 空地/枯萎时无动作。
	UFUNCTION(BlueprintCallable, Category = "Crop")
	void SimulateSeconds(float Seconds);

	UFUNCTION(BlueprintPure, Category = "Crop")
	ELDCropStage GetStage() const { return Stage; }
	UFUNCTION(BlueprintPure, Category = "Crop")
	bool IsEmpty() const { return Stage == ELDCropStage::Empty; }
	UFUNCTION(BlueprintPure, Category = "Crop")
	bool IsMature() const { return Stage == ELDCropStage::Mature; }
	UFUNCTION(BlueprintPure, Category = "Crop")
	bool IsWithered() const { return Stage == ELDCropStage::Withered; }
	// 是否缺水（生长中/成熟且湿度低于阈值）：HUD 浇水提示/任务判定用
	UFUNCTION(BlueprintPure, Category = "Crop")
	bool NeedsWater() const;
	// 温室庇护登记（World/LDGreenhouse 低频复查时调用）：
	// GrowthMultiplier 乘生长速率、MoistureMultiplier 乘湿度
	// 蒸发速率（<1 保湿）、bFrostImmune 为真免冬季/寒潮减速
	// 与冻害累计。多座温室重叠覆盖时后登记者为准，先登记者
	// 注销不影响后者（按 Source 对号注销）；Source 弱引用
	// 失效（温室被销毁未注销）自动按露天结算。参数钳制防
	// 配表异常把生长乘成 0/负数。
	UFUNCTION(BlueprintCallable, Category = "Crop|Greenhouse")
	void SetGreenhouseShelter(AActor* Source, float GrowthMultiplier,
		bool bFrostImmune, float MoistureMultiplier);
	// 注销温室庇护（仅 Source 与当前登记者一致时生效）
	UFUNCTION(BlueprintCallable, Category = "Crop|Greenhouse")
	void ClearGreenhouseShelter(AActor* Source);
	// 施肥（v39 堆肥批，Docs/CompostBin.md §4）：仅生长中
	// （Seed/Sprout）可施，已施肥返回 false 不叠加（集成方
	// 据此不扣肥）；倍率钳 1..3、时长为真实秒，剩余时长只
	// 在生长推进时消耗（缺水停长/成熟不耗，见 StepGrowth）。
	// 与温室庇护是两条独立倍率、连乘生效，不借庇护单槽。
	UFUNCTION(BlueprintCallable, Category = "Crop|Fertilizer")
	bool ApplyFertilizer(float GrowthMultiplier, float DurationSeconds);
	UFUNCTION(BlueprintPure, Category = "Crop|Fertilizer")
	bool IsFertilized() const { return FertilizerRemainingSeconds > 0.f; }
	UFUNCTION(BlueprintPure, Category = "Crop|Fertilizer")
	float GetFertilizerRemainingSeconds() const { return FertilizerRemainingSeconds; }
	// 当前是否在温室庇护下（登记在册且庇护源存活）
	UFUNCTION(BlueprintPure, Category = "Crop|Greenhouse")
	bool IsGreenhouseSheltered() const;
	// 当前庇护是否防冻（通风口关闭的温室；露天恒 false）
	UFUNCTION(BlueprintPure, Category = "Crop|Greenhouse")
	bool IsFrostImmune() const;
	// 冻害累计比例 0~1（1=枯萎）：HUD 受冻警告/任务判定用
	UFUNCTION(BlueprintPure, Category = "Crop|Frost")
	float GetFrost01() const;
	// 是否冻害告急（有作物且冻害累计过半）：提示文案优先用
	UFUNCTION(BlueprintPure, Category = "Crop|Frost")
	bool IsFrostEndangered() const;
	UFUNCTION(BlueprintPure, Category = "Crop")
	float GetGrowthProgress01() const { return GrowthProgress01; }
	UFUNCTION(BlueprintPure, Category = "Crop")
	float GetMoisture01() const { return Moisture01; }
	// 当前种的种子 / 将产出的物品（空地为 None/0；收获前满包预检用）
	UFUNCTION(BlueprintPure, Category = "Crop")
	FName GetSeedItemId() const { return SeedItemId; }
	UFUNCTION(BlueprintPure, Category = "Crop")
	FName GetYieldItemId() const { return YieldItemId; }
	UFUNCTION(BlueprintPure, Category = "Crop")
	int32 GetYieldCount() const { return YieldCount; }

	// 存档导出/导入（结构口径见 FLDCropPlotSaveData 注释）。
	// ImportState 不广播收获/播种，只恢复状态、重启定时器、刷视觉；
	// Seed/Sprout/Mature 阶段按进度重算防存档不一致，Empty/
	// Withered 以存档为准。PlotId 以本块地配置为准不被存档覆盖。
	// 须在 BeginPlay 之后调用（阶段缩放基准在 BeginPlay 捕获，
	// 提前导入会让正式网格缩放基准带上阶段系数）。
	FLDCropPlotSaveData ExportState() const;
	void ImportState(const FLDCropPlotSaveData& Data);

private:
	// 生长定时器一拍：推进 StepGrowth 并按距离裁剪刷视觉
	void GrowthCheck();
	// 推进 DeltaSeconds 的湿度/生长/缺水枯萎（定时器与
	// SimulateSeconds 共用，保证两条路径口径一致）
	void StepGrowth(float DeltaSeconds);
	// 按当前阶段启停生长定时器（空地/枯萎停，生长中/成熟跑）
	void RefreshTimer();
	// 阶段切换统一入口：改状态、刷视觉、广播（监听方看到的已是新状态）
	void SetStage(ELDCropStage NewStage);
	// 按生长进度推导 Seed/Sprout/Mature（Empty/Withered 不走这里）
	ELDCropStage StageFromProgress() const;
	// 现查玩家 Pawn 季节/寒潮组件刷新气候缓存（4 秒内复用，
	// 防 SimulateSeconds 分步重复 FindComponentByClass；找不
	// 到按非冬/无寒潮，口径同 ALDSpawnDirector 现查）
	void RefreshClimateCache();
	// 占位网格兜底：未指定正式网格的组件挂引擎 Cube（BeginPlay 一次）
	void EnsurePlaceholderMeshes();
	// 按阶段/进度/湿度刷植株缩放与占位变色（正式网格只缩放不染色）
	void RefreshVisual();
	// 占位色写入（动态材质实例 Color/BaseColor/Tint 同名参数，
	// 与 LDLootDrop 占位色调同口径；无 MID 时静默）
	void ApplyPlaceholderTint(UMaterialInstanceDynamic*& Mid,
		UStaticMeshComponent* Mesh, const FLinearColor& Color);

	ELDCropStage Stage = ELDCropStage::Empty;
	FName SeedItemId = NAME_None;
	FName YieldItemId = NAME_None;
	int32 YieldCount = 0;
	float GrowthProgress01 = 0.f;
	float Moisture01 = 0.f;
	float DrySeconds = 0.f;
	// 已累计冻害秒数（满 FrostWitherSeconds 枯萎，见类注释）
	float FrostSeconds = 0.f;
	// 温室庇护登记（SetGreenhouseShelter 写入；源弱引用失效
	// 即按露天，参数保留不影响结算）
	TWeakObjectPtr<AActor> ShelterSource;
	float ShelterGrowthMultiplier = 1.f;
	float ShelterMoistureMultiplier = 1.f;
	bool bShelterFrostImmune = false;
	// 施肥登记（ApplyFertilizer 写入；剩余归零倍率回 1，
	// 新一茬播种/收获/铲除/重置清零不继承，见 .cpp）
	float FertilizerGrowthMultiplier = 1.f;
	float FertilizerRemainingSeconds = 0.f;
	// 气候缓存（RefreshClimateCache 维护）
	bool bCachedWinter = false;
	bool bCachedColdSnap = false;
	double LastClimateQueryTimeSeconds = -100.0;

	// BeginPlay 时植株初始缩放（正式网格阶段缩放的基准）与占位标记
	FVector BaseCropScale = FVector::OneVector;
	bool bSoilPlaceholder = false;
	bool bCropPlaceholder = false;
	// 占位动态材质（仅占位网格创建；UPROPERTY 防 GC）
	UPROPERTY(Transient)
	UMaterialInstanceDynamic* SoilTintMaterial = nullptr;
	UPROPERTY(Transient)
	UMaterialInstanceDynamic* CropTintMaterial = nullptr;

	FTimerHandle GrowthTimer;
};

#pragma once
#include "CoreMinimal.h"
#include "LDBuildPiece.h" // FLDPreviewPartLayout（占位拼装/ghost 共用布局表）
#include "Systems/LDItemTypes.h" // FLDItemAmount（建造造价静态表）
#include "TimerManager.h"
#include "World/LDGenerator.h" // ILDPowerConsumer（用电接口，电力账权威在发电机）
#include "LDIrrigation.generated.h"

class ALDCropPlot;
class ALDIrrigation;
class UBoxComponent;
class UMaterialInstanceDynamic;
class UStaticMeshComponent;

// 灌溉塔运行状态（提示文案/指示灯/UI 统一读这个，不各自推导）。
// 由 0.2Hz 检查与交互/供电回调维护缓存，翻转时广播
// OnIrrigationStateChanged。
UENUM(BlueprintType)
enum class ELDIrrigationState : uint8
{
	Off,        // 玩家手动关闭（Interact 开关）
	Broken,     // 耐久 <= 破损线，停灌待修理
	NoCoverage, // 覆盖半径内无种植地块（定时器停表）
	Idle,       // 开启且覆盖内作物湿度充足，泵停转不耗电不耗水
	Irrigating, // 正在滴灌（通电+有水+有作物低于目标湿度）
	NoPower,    // 作物缺水但未通电（未连发电机/停机没油/超载被断）
	NoWater     // 作物缺水但水箱与水源都无水可抽
};

// 灌溉塔存档（纯数据，无 UObject 引用，与温室
// FLDGreenhouseSaveData / 太阳能板 FLDSolarPanelSaveData 同口径）。
// 已接入存档 v39：主线已在
// FLDWorldSaveData 加 Irrigations 数组、分配下一个存档版本（现行
// 至少 v38 蓄电池组，版本号由主线定、勿在本文件写死），存档时
// 全图收集 ExportState（按 IrrigationId 去重只捕获第一座），读档
// 仅当 LoadedSaveVersion >= 新版本才在建造重生后按 IrrigationId
// 对号 ImportState；旧档整段跳过、灌溉塔保持关卡/建造初始状态
// （默认开启、空水箱），不拿默认值覆盖活状态。IrrigationId 唯一
// 标记：关卡预置填 Irrigation_Camp_01；玩家自建件 BeginPlay 按
// 落点派生 Irrigation_Built_<X>_<Y>（同温室口径，同落点叠放撞
// Id 只捕获第一座）。Location/Health 与建造记录有重叠：自建座
// 位置/耐久以建造记录为准（ImportState 不传送、只校验落点偏差
// 并打 Warning，Health 仅在 >=0 时钳制恢复，预置座无建造记录时
// 靠它恢复破损状态，同太阳能板口径）。开关与水箱余水是建造记录
// 没有的内容，必须存；覆盖地块数/通电/滴灌会话是运行时推导量，
// 不存（读档后 0.2Hz 检查现算，同探照灯通电状态不存档口径）。
// 水箱连续消耗不标脏（滴灌每 5 秒扣小数份，标脏会让自动存高频
// 写盘，口径同雨水收集器蓄水）；开关切换是玩家动作、由 Interact
// 路径标脏，靠下一次存档捕获当刻水箱值。离线不灌溉：存的是开关
// 与余水本身，读档后从原值继续（口径同种植地块离线生长）。
USTRUCT(BlueprintType)
struct LASTDAWN_API FLDIrrigationSaveData
{
	GENERATED_BODY()
	UPROPERTY() FName IrrigationId = NAME_None;
	// 落点（校验/对号兜底用，ImportState 不据此传送，见上）
	UPROPERTY() FVector Location = FVector::ZeroVector;
	// 耐久（-1 = 未知不恢复；导出时写当刻 Health）
	UPROPERTY() float Health = -1.f;
	// 开关（true = 自动灌溉开启，默认开，见类注释）
	UPROPERTY() bool bEnabled = true;
	// 水箱余水（份，小数；1 份 = 1 个 DirtyWater/CleanWater 物品量）
	UPROPERTY() float StoredWaterUnits = 0.f;
	// 余水来源是否为净水器净水（退水回仓时对号，见 DrainStoredWater）
	UPROPERTY() bool bStoredWaterIsClean = false;
};

// 修理请求：塔体破损（耐久 <= BrokenHealthFraction*上限，停灌）
// 时玩家交互广播，建造组件绑定处理（自建座走 RepairPiece、预置
// 座按 Irrigation 构件定义同一造价公式扣料后 RepairIrrigation
// 回满，材料不足播 PlayUIError + Toast 说明，不假成功；同温室/
// 太阳能板口径）。未绑定监听时 Interact 返回 false 并给出失败
// 反馈文案（主角分支转 Toast + PlayUIError）。
DECLARE_DYNAMIC_MULTICAST_DELEGATE_TwoParams(FOnLDIrrigationRepairRequested,
	ALDIrrigation*, Irrigation, AActor*, Interactor);
// 开关切换成功（蓝图接音效/粒子；Toast 由主角交互分支读
// GetLastInteractFeedback 转既有单槽 Toast）
DECLARE_DYNAMIC_MULTICAST_DELEGATE_TwoParams(FOnLDIrrigationToggled,
	ALDIrrigation*, Irrigation, bool, bEnabled);
// 运行状态翻转（开/关/破损/缺水/断电/滴灌中/待机）：UI 提示与
// 指示灯听这个，不轮询；只在真翻转时广播
DECLARE_DYNAMIC_MULTICAST_DELEGATE_OneParam(FOnLDIrrigationStateChanged,
	ALDIrrigation*, Irrigation);
// 塔体跨入破损线（耐久 <= 破损线，停灌）：建造组件可听这个把
// Actor 耐久镜像回建造记录（预置座无记录忽略，同太阳能板口径）
DECLARE_DYNAMIC_MULTICAST_DELEGATE_OneParam(FOnLDIrrigationBroken,
	ALDIrrigation*, Irrigation);

// ============================================================================
// 灌溉塔（滴灌塔/水泵，营地设施，种植线自动化延伸；末世生存对标
// 《明日之后》式营地设施，只借玩法不抄素材）
// - 作用对象是既有种植地块 ALDCropPlot（真实接口已核：
//   GetMoisture01/GetStage 读湿度与阶段、Water(Amount01) 补湿度
//   并清缺水累计；地块无 WaterLevel 命名，湿度口径即 Moisture01）。
//   本类低频扫描覆盖半径内地块：任一生长中/成熟作物湿度低于
//   TriggerMoisture01 时启动一次滴灌会话，每拍把覆盖内低于
//   TargetMoisture01 的作物按 DripMoisturePerSecond 补水（调
//   Water 真进地块湿度结算，不是只留接口），全部补到目标即停泵。
//   空地/枯萎不浇（Water 对其本就无效，本类先过滤不白耗水）。
// - 耗水接真实储水接口：雨水收集器
//   ALDRainCollector::TryCollectWater(整数份) / 净水器
//   ALDWaterPurifier::TryTakeCleanWater(整数份) 只有整数口，
//   储水罐 ALDWaterTank::TryDrawWater(float) 是小数口（v43
//   接入）。故本类带内置水箱（小数余水）做缓冲：整数源滴灌
//   前按本拍所需向上取整抽整数份进水箱、再按小数实耗扣水箱，
//   正常流程水箱余水恒 <1 份，不囤水；储水罐按本拍实耗精确
//   抽小数份、不走取整缓冲。水源优先级（Docs/WaterTank.md
//   §5.4）：半径内最近的有水雨水收集器（浑水浇地足够、免费
//   再生）> 储水罐净水（仓储、留 WaterTankReserveUnits 饮水
//   保留线默认 5 份）> 陶罐净水（小容量应急水、整份抽进
//   水箱缓冲，完好罐留 ClayPotReserveUnits 默认 1 份/罐、
//   破损罐可抽干抢救，只抽储水态、腌制/待取不抽，见
//   ALDClayPot::TryDrawWaterForIrrigation）> 净水器内仓
//   （生产端兜底，提示文案不掩盖在用净水浇地）。无储水罐/
//   无陶罐时抽水行为与旧版逐值恒等。
//   水源全空则停泵报 NoWater，不编造水量、不假装在浇。注意
//   TryCollectWater/TryTakeCleanWater 会广播各自的取水事件
//   （Interactor 传本塔）：集成方须确认主角侧监听不会因此刷
//   Toast（见 Docs/Irrigation.md 未接事项）；储水罐小数抽水
//   不广播取水事件。关塔退水 DrainStoredWater 仍只退净水器/
//   雨水收集器整数口（储水罐退水未接，见 Docs/WaterTank.md
//   集成记录取舍）。
// - 耗电并入发电机同一本账：实现 ILDPowerConsumer，向半径内最近
//   的 ALDGenerator 注册（同探照灯用电件口径；太阳能/蓄电池是供
//   电方、经发电机账面供到本塔，本塔不感知电来自油/太阳/电池）。
//   只在滴灌会话进行中（作物真缺水）才注册 20W 需求，待机/关闭/
//   破损/无覆盖时注销退出账面——无灌溉需求时电力账与没有本塔时
//   逐值恒等（恒等回归口径同蓄电池组无柜时）。优先级 50（生产
//   设施档，见 ILDPowerConsumer 分档约定）：超载时先断照明（10）、
//   再断本塔、保电网围栏（100）。注册成功不等于通电：超载/停机
//   没油时分配为断电，状态报 NoPower、作物不补水，不假成功；
//   供电恢复经 OnPowerSupplyChanged 回调后下一拍自动续灌。
// - 破损停灌：耐久 <= 上限 30%（BrokenHealthFraction，同温室/
//   太阳能板破损线）泵停转、注销电力、交互改为修理请求；修回
//   破损线以上自动恢复（建造组件修理后调 RefreshIrrigationNow
//   或 SyncDurability，建造面板修理靠本类 5 秒一拍自查跟上）。
//   拆除守卫：水箱余水 >=1 份时拒绝拆除（防拆塔吞水，同净水器
//   非空拒拆口径）；关塔时自动把整数余水退回水源（见
//   DrainStoredWater），正常流程余水 <1 份恒可拆，<1 份小数
//   拆除不返还（同收集器小数蓄水进度口径）。
// - 覆盖半径 IrrigationRadiusCm 默认 420cm：与温室同半径，营地
//   菜园 6 块地 280cm 间距 3x2 排布、塔建菜园中心全覆盖（同
//   温室类注释的落点测算）。覆盖判定只看水平距离，不做遮挡射线。
//   水源/电缆距离另计：抽水软管 SupplyRadiusCm 1200cm、电缆
//   LinkSearchRadius 3000cm 与发电机 MaxCableDistance 对齐。
// - 手机架构：不开 Tick。仅覆盖到地块时跑 5 秒一拍（0.2Hz）
//   定时器复查覆盖/湿度/破损/水源/并网，首拍随机错峰；一块地
//   都没覆盖到时停表零轮询（地块是关卡预置静态件、塔落点静态，
//   覆盖关系只随建造/拆除/修理/开关变化，这些路径都主动
//   RefreshIrrigationNow，不靠轮询发现，同温室口径）。流式子
//   关卡晚加载的地块在停表时不会被自动发现，交互/开关时复查
//   补上（已知口径，同温室）。指示灯只在状态翻转时改色；占位
//   拼装全不投阴影、无碰撞（HitBox 除外），默认均衡档零常驻
//   负载；横屏全屏、战斗按钮常驻、物品栏布局本类不碰，无弹窗。
// - 建造接线（已集成 v39，见 Docs/Irrigation.md）：继承
//   ALDBuildPiece，配方走建造构件表 Irrigation 行（造价静态表
//   BuildCosts：木板做塔架、废铁做水箱泵体滴灌管、纤维做软管
//   绑扎滤布），PieceClass 显式指本类 C++ 路径；ghost 预览按
//   GetPlaceholderPartLayouts 共享布局表拼实形（同太阳能板
//   口径），本体拼装与预览同表不漂移。默认开启：建好即自动
//   灌溉，玩家交互关塔省水省电。
// - 占位视觉不是白膜：底座走继承 Mesh（引擎 Cube 压扁+灰褐染
//   色，蓝图指定正式网格则不覆盖）；塔架四腿、水箱、箱盖、水泵、
//   竖管、横置滴灌管色罩（灰蓝低饱和管罩+三滴头）、控制柱、
//   指示灯为引擎基础形染色拼装常驻（灰黄低饱和末世色，控制柱
//   锈橙标交互点，指示灯随状态变色）。正式网格不染色（拼装件
//   恒染色，同太阳能板）。
// - 交互命名与主角对齐：主角 ALDPlayerCharacter::Interact()
//   射线命中 HitBox（Visibility 通道）后调本类 Interact，与
//   温室/太阳能板同签名同口径；反馈走 Toast Normal 不弹窗，
//   失败走 PlayUIError（主角分支 ShowMotorcycleActionFeedback）。
// ⚠️ 未编译验证（本机无 UE 环境），数值均为骨架值待真机手玩调。
// ============================================================================
UCLASS(Blueprintable)
class LASTDAWN_API ALDIrrigation : public ALDBuildPiece, public ILDPowerConsumer
{
	GENERATED_BODY()
public:
	ALDIrrigation();
	virtual void BeginPlay() override;
	virtual void EndPlay(const EEndPlayReason::Type EndPlayReason) override;

	// 建造构件 Id（ULDBuildingComponent::DefaultDefs Irrigation
	// 行行名，同太阳能板 BuildPieceId 口径）
	static const FName BuildPieceId;
	// 建造耐久（与构造 MaxHealth、建造表行耐久三处一致）
	static constexpr float BuildMaxHealth = 220.f;
	// 建造造价静态表（木板 8 + 废铁 8 + 纤维 4，理由见类注释；
	// 建造表行直接引用本表防两处漂移）
	static TArray<FLDItemAmount> BuildCosts();
	// ghost 多件实形布局表（本体拼装同表，见类注释手机架构）
	static const TArray<FLDPreviewPartLayout>& GetPlaceholderPartLayouts();

	// 交互/阻挡盒：Visibility 供 Interact 射线命中、Pawn 防穿塔架
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Irrigation")
	UBoxComponent* HitBox = nullptr;

	// 存档对号标记：关卡预置填唯一值（Irrigation_Camp_01）；留空
	// 则 BeginPlay 按落点坐标派生（自建件口径，见存档结构注释）
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Irrigation")
	FName IrrigationId = NAME_None;
	// 交互距离（cm，与主角 InteractRange 350、温室/太阳能板对齐）
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Irrigation",
		meta = (ClampMin = "0.0"))
	float InteractRange = 350.f;
	// 覆盖半径（cm，水平距离）：420 覆盖营地菜园全园，见类注释
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Irrigation",
		meta = (ClampMin = "0.0"))
	float IrrigationRadiusCm = 420.f;
	// 抽水软管半径（cm）：水源（雨水收集器/净水器）须在此距离内
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Irrigation",
		meta = (ClampMin = "0.0"))
	float SupplyRadiusCm = 1200.f;
	// 储水罐饮水保留线（份，v43）：灌溉从储水罐抽净水
	// 时罐内留到本值不再抽，防自动灌溉把玩家存的饮用
	// 水浇光（Docs/WaterTank.md §5.4）。设 0 即不保留、
	// 可抽干储水罐。无储水罐时本值不参与任何结算。
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Irrigation|Water",
		meta = (ClampMin = "0.0"))
	float WaterTankReserveUnits = 5.f;
	// 陶罐饮水保留线（整份/罐）：灌溉从完好陶罐抽净水时
	// 每罐留到本值不再抽（陶罐是小容量应急水，留 1 份给
	// 玩家喝，口径同储水罐保留线但按罐计、与储水罐逐罐
	// 留 5 份一致）。破损陶罐不留保留线、可抽干抢救（见
	// ALDClayPot::GetIrrigationDrawableUnits）。设 0 即完好
	// 罐也可抽干。无陶罐时本值不参与任何结算。
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Irrigation|Water",
		meta = (ClampMin = "0"))
	int32 ClayPotReserveUnits = 1;
	// 复查间隔（秒）：默认 5 秒 = 0.2Hz，手机低频口径
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Irrigation",
		meta = (ClampMin = "1.0"))
	float CheckIntervalSeconds = 5.f;

	// 滴灌触发湿度（0~1）：任一覆盖作物湿度低于此值启动会话。
	// 地块缺水减速线 DryThreshold01=0.25、湿度满到干 600 秒
	// （LDCropPlot 默认），0.45 触发留足余量不让作物进减速区
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Irrigation|Water",
		meta = (ClampMin = "0.0", ClampMax = "1.0"))
	float TriggerMoisture01 = 0.45f;
	// 滴灌目标湿度（0~1）：会话把覆盖作物补到此值停泵。0.85 不
	// 补满防浪费；0.85->0.45 按地块蒸发约 240 秒一轮（温室保湿
	// x0.7 时约 343 秒），骨架值待真机手玩调
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Irrigation|Water",
		meta = (ClampMin = "0.0", ClampMax = "1.0"))
	float TargetMoisture01 = 0.85f;
	// 滴灌速率（湿度/秒/块）：0.01 即每 5 秒一拍补 0.05，
	// 0.45->0.85 一轮约 40 秒泵转（耗电时长真实存在，非瞬时）
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Irrigation|Water",
		meta = (ClampMin = "0.001"))
	float DripMoisturePerSecond = 0.01f;
	// 耗水系数（份/块/湿度 1.0）：0.5 即一块地补满一轮
	// （0.4 湿度）耗 0.2 份；6 块地一轮 1.2 份、约 240 秒一轮，
	// 一茬 1200 秒生长全程约 6 份（约一场雨一台收集器的量）
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Irrigation|Water",
		meta = (ClampMin = "0.0"))
	float WaterUnitsPerFullMoisture = 0.5f;
	// 内置水箱容量（份）：整数抽水的小数缓冲上限，正常流程
	// 余水 <1 份；6 份容一轮 6 块地所需有余，不囤水源的水
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Irrigation|Water",
		meta = (ClampMin = "1.0"))
	float TankCapacityUnits = 6.f;

	// 功率占用（W）：20W 水泵，100W 发电机带 2 段电网围栏
	// （30W/段）+探照灯 15W+本塔 20W=95W 恰好满载（功率表见
	// Docs/PowerSystem.md 与 Docs/Irrigation.md）
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Irrigation|Power",
		meta = (ClampMin = "0.0"))
	float PowerDrawWatts = 20.f;
	// 供电优先级：50 = 生产设施档（分档约定见 ILDPowerConsumer），
	// 超载先断照明、再断本塔、保防御
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Irrigation|Power")
	int32 PowerPriority = 50;
	// 找发电机的搜索半径（cm）：与发电机 MaxCableDistance 对齐
	// 3000；两者取小生效（注册时发电机再校验一次电缆距离）
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Irrigation|Power",
		meta = (ClampMin = "0.0"))
	float LinkSearchRadius = 3000.f;
	// 破损阈值（耐久比例）：<= 本值停灌、交互走修理请求
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Irrigation",
		meta = (ClampMin = "0.0", ClampMax = "1.0"))
	float BrokenHealthFraction = 0.3f;

	UPROPERTY(BlueprintAssignable, Category = "Irrigation")
	FOnLDIrrigationRepairRequested OnRepairRequested;
	UPROPERTY(BlueprintAssignable, Category = "Irrigation")
	FOnLDIrrigationToggled OnToggled;
	UPROPERTY(BlueprintAssignable, Category = "Irrigation")
	FOnLDIrrigationStateChanged OnStateChanged;
	UPROPERTY(BlueprintAssignable, Category = "Irrigation")
	FOnLDIrrigationBroken OnIrrigationBroken;

	// ---- ILDPowerConsumer（发电机回调，勿直接调用）----
	virtual float GetPowerDrawWatts() const override { return PowerDrawWatts; }
	virtual int32 GetPowerPriority() const override { return PowerPriority; }
	virtual void OnPowerSupplyChanged(bool bNewPowered) override;
	virtual void OnPowerSourceLost() override;

	// 统一交互入口（主角 Interact 射线命中本塔时调用，与温室/
	// 太阳能板同签名；Interactor 传空按玩家 Pawn 算距离）。
	// 分发：塔体破损 -> 广播修理请求（建造组件扣料修理并
	// Toast 结果，本函数反馈文案留空防双 Toast）；完好 ->
	// 切换开关（关塔时退回水箱整数余水）并立即复查。返回 true
	// 表示已处理；超距/破损但无修理监听返回 false，反馈文案
	// 看 GetLastInteractFeedback（主角分支转 Toast +
	// PlayUIError），状态看 GetInteractPrompt。
	UFUNCTION(BlueprintCallable, Category = "Irrigation|Interact")
	bool Interact(AActor* Interactor);
	// HUD 交互提示文案（与 Interact 分发一致：破损修理 > 开/
	// 关灌溉，含覆盖地块数与缺水/断电原因）；中文直写未接本地化表
	UFUNCTION(BlueprintPure, Category = "Irrigation|Interact")
	FText GetInteractPrompt() const;
	// 最近一次 Interact 的结果反馈文案（开关成功/失败原因；
	// 修理请求已广播时为空，结果由建造组件 Toast）
	UFUNCTION(BlueprintPure, Category = "Irrigation|Interact")
	FText GetLastInteractFeedback() const { return LastInteractFeedback; }

	// 立即复查覆盖地块并推进一次灌溉判定（建造/修理/开关/
	// 读档恢复后调用；定时器一拍也走这里）
	UFUNCTION(BlueprintCallable, Category = "Irrigation")
	void RefreshIrrigationNow();
	// 显式开关（主线/蓝图也可直接调；Interact 切换走这里）。
	// 关塔退回水箱整数余水、注销电力；开塔立即复查。状态真
	// 变化时广播 OnToggled 并标脏合并自动存。
	UFUNCTION(BlueprintCallable, Category = "Irrigation")
	void SetEnabled(bool bNewEnabled);
	// 把水箱整数余水退回半径内最近的同类水源（浑水回雨水收集
	// 器 AddWaterUnits、净水回净水器 AddCleanUnits），返回实际
	// 退回份数；水源满/无水源时余水留在水箱（不吞、不编造）。
	// 陶罐不作退水目标（破损罐拒存、完好罐可能腌制/待取占用，
	// 自动注水会撞三态互斥）；自陶罐抽的整份余水退回净水器
	// 仍是净水守恒，只是换了存放点。
	// 关塔自动调用，拆除前集成方也可主动调。
	UFUNCTION(BlueprintCallable, Category = "Irrigation")
	int32 DrainStoredWater();
	// 预置座修理回耐久（建造组件扣料后调用，钳到上限）；
	// 返回实际回复量。修理后立即复查（破损恢复自动续灌）
	// 并标脏合并自动存。自建座走建造 RepairPiece 后调
	// RefreshIrrigationNow 或 SyncDurability，不走这里
	// （防双写建造记录，同温室口径）。
	UFUNCTION(BlueprintCallable, Category = "Irrigation")
	float RepairIrrigation(float Amount);
	// 建造系统耐久同步口（SetPieceHealth/SpawnActorFor 调用，
	// 同太阳能板 SyncDurability 口径）：上限只升不降（熟练度
	// 增益不被钳回构造上限），同步后立即复查灌溉；跨入破损
	// 线时广播 OnIrrigationBroken 供建造记录镜像、停灌注销
	// 电力。不标脏（调用方负责，防读档同步触发自动存）。
	void SyncDurability(float NewDurability, float DurabilityCeiling);
	// 拆除守卫：水箱余水 <1 份才可拆（>=1 份拒绝防吞水，
	// 关塔退水或 DrainStoredWater 后可拆；建造组件
	// CanDemolishPiece 登记口径同净水器）
	UFUNCTION(BlueprintPure, Category = "Irrigation")
	bool CanDemolish() const { return StoredWaterUnits < 1.f; }

	UFUNCTION(BlueprintPure, Category = "Irrigation")
	bool IsEnabled() const { return bEnabled; }
	// 塔体是否破损（耐久 <= 破损线）：破损时停灌
	UFUNCTION(BlueprintPure, Category = "Irrigation")
	bool IsBroken() const;
	// 当前运行状态（最近一次复查/回调维护的缓存，见枚举注释）
	UFUNCTION(BlueprintPure, Category = "Irrigation")
	ELDIrrigationState GetState() const { return State; }
	// 是否正在滴灌（会话进行中且真实通电补水）
	UFUNCTION(BlueprintPure, Category = "Irrigation")
	bool IsIrrigating() const { return State == ELDIrrigationState::Irrigating; }
	// 当前是否真实通电（发电机分配到功率；未注册需求/超载/
	// 停机均为 false，区分原因看 GetState/GetInteractPrompt）
	UFUNCTION(BlueprintPure, Category = "Irrigation|Power")
	bool IsPowered() const { return bPowered; }
	// 是否已向某台发电机注册需求（仅滴灌会话中为真）
	UFUNCTION(BlueprintPure, Category = "Irrigation|Power")
	bool IsLinkedToGenerator() const { return LinkedGenerator.IsValid(); }
	// 当前覆盖半径内的地块数（最近一次复查结果）
	UFUNCTION(BlueprintPure, Category = "Irrigation")
	int32 GetCoveredPlotCount() const { return CoveredPlotCount; }
	// 水箱余水（份，小数）
	UFUNCTION(BlueprintPure, Category = "Irrigation|Water")
	float GetStoredWaterUnits() const { return StoredWaterUnits; }

	// 并网到指定发电机并注册本塔需求（集成放置钩子可直接调；
	// 仅滴灌会话有需求时才注册，待机/关闭/破损时返回 false
	// 不占账面）。返回 false = 空指针/超距/无需求/正在销毁。
	bool LinkToGenerator(ALDGenerator* Generator);
	// 找半径内最近发电机并网（会话启动/0.2Hz 检查调用）；已
	// 并网且连接有效时直接返回 true 不换台（防两台发电机之
	// 间来回跳账）。找不到返回 false，靠检查重试。
	bool TryLinkToNearestGenerator();

	// 存档导出/导入（结构口径见 FLDIrrigationSaveData 注释，
	// 已接入存档 v39）。ImportState 只恢复开关/
	// 水箱/预置座耐久并复查，不广播开关/状态事件（读档不刷
	// Toast）；IrrigationId 以本座配置/派生为准不被存档覆盖。
	// 须在 BeginPlay 之后调用（占位视觉在 BeginPlay 落地）。
	FLDIrrigationSaveData ExportState() const;
	void ImportState(const FLDIrrigationSaveData& Data);

private:
	// 定时器一拍：复查覆盖/湿度/破损/水源/并网并推进滴灌
	// （见 RefreshIrrigationNow）
	void IrrigationCheck();
	// 灌溉判定与滴灌结算统一入口：DripDeltaSeconds>0 为定时
	// 器拍（按拍结算补水量），=0 为主动复查（只判定会话/
	// 状态/并网不补水，防反复开关刷补水量）
	void Evaluate(float DripDeltaSeconds);
	// 注销电力需求退出账面并清连接（会话结束/缺水/拆除共用；
	// 注销回调清 bPowered，此处再兜底清零）
	void UnregisterPower();
	// 按覆盖地块数启停 5 秒定时器（一块没覆盖停表零轮询）
	void RefreshTimer();
	// 结束滴灌会话：注销电力需求退出账面（待机不占账，见类
	// 注释恒等口径）；bPowered 由注销回调清零
	void EndSession();
	// 状态缓存更新：真翻转时刷指示灯并广播 OnStateChanged
	// （读档恢复期间 bSuppressBroadcast 抑制广播、视觉照常刷）
	void SetState(ELDIrrigationState NewState);
	// 水源可抽总量（份）：半径内雨水收集器可取整数份 +
	// 储水罐保留线以上小数份 + 陶罐可抽整份（完好留保留
	// 线/破损可抽干、仅储水态）+ 净水器内仓整数份（只读
	// 查询，不抽水；无储水罐/无陶罐时与旧版合计逐值恒等）
	float GetAvailableSourceUnits() const;
	// 按需抽水进水箱：水箱不足 NeededUnits 时抽水（雨水
	// 收集器浑水优先、储水罐净水次之按实耗小数抽且留
	// 保留线、陶罐净水整份抽且留保留线/破损抽干、净水
	// 器内仓兜底，见类注释），返回抽后水箱量。整数源走
	// 真实整数接口 Interactor 传本塔，储水罐走
	// TryDrawWater 小数口不广播取水事件。
	float RefillTank(float NeededUnits);
	// 占位拼装落地（BeginPlay 一次）：按共享布局表套引擎
	// Cube+染色；布局表首件 BaseSlab 走继承 Mesh（同太阳能板
	// BasePlate 口径，HasMesh 为真防建造组件套通用占位盒），
	// 蓝图指定正式网格时不覆盖
	void EnsureAssemblyVisuals();
	// 按运行状态刷指示灯颜色（滴灌蓝绿/待机暗灰/缺水断电琥珀/
	// 破损锈红/关闭暗灰；只在状态翻转时调用）
	void RefreshVisual();
	// 占位色写入（动态材质实例 Color/BaseColor/Tint 同名
	// 参数，与太阳能板占位色同口径；无 MID 时静默）
	void ApplyPlaceholderTint(UMaterialInstanceDynamic*& Mid,
		UStaticMeshComponent* MeshComp, const FLinearColor& Color);

	// 已并网的发电机（弱引用，拆除经 OnPowerSourceLost 清账；
	// 本塔销毁时在 EndPlay 主动注销）
	TWeakObjectPtr<ALDGenerator> LinkedGenerator;
	bool bEnabled = true;
	bool bPowered = false;
	// 滴灌会话进行中（有作物低于触发湿度且未补到目标；会话中
	// 注册电力需求，结束即注销）
	bool bSessionActive = false;
	ELDIrrigationState State = ELDIrrigationState::Idle;
	int32 CoveredPlotCount = 0;
	float StoredWaterUnits = 0.f;
	bool bStoredWaterIsClean = false;
	bool bEndingPlay = false;
	// 读档恢复期间抑制事件广播（状态照常落账、视觉照常刷，
	// 只是不对外发事件，同探照灯 ImportState 口径）
	bool bSuppressBroadcast = false;
	FText LastInteractFeedback;
	// 拼装件组件（构造期按布局表建，顺序与布局表一致）与
	// 各自占位动态材质（Transient 防 GC，只建一次复用）
	UPROPERTY(Transient)
	UMaterialInstanceDynamic* BodyTintMaterial = nullptr;
	UPROPERTY(Transient)
	TArray<TObjectPtr<UStaticMeshComponent>> AssemblyParts;
	UPROPERTY(Transient)
	TArray<TObjectPtr<UMaterialInstanceDynamic>> AssemblyTints;
	// 指示灯组件（拼装件中单列指针，状态改色用）与其实体
	// 材质在 AssemblyTints 中的下标
	UStaticMeshComponent* LampMesh = nullptr;
	int32 LampTintIndex = INDEX_NONE;

	FTimerHandle IrrigationTimer;
};

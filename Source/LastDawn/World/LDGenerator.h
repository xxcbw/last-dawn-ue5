#pragma once
#include "CoreMinimal.h"
#include "LDBuildPiece.h"
#include "TimerManager.h"
#include "UObject/Interface.h"
#include "LDGenerator.generated.h"

class UBoxComponent;
class UStaticMeshComponent;
class UMaterialInstanceDynamic;
class ALDGenerator;

// ============================================================================
// 用电设备接口：一切吃电的营地设施（电网围栏、未来探照灯/净水器
// 电动版等）实现它，向 ALDGenerator 注册功率占用。发电机只认本
// 接口，不耦合具体设备类；设备只认「有没有电」，不自己算预算。
// - GetPowerDrawWatts：额定功率占用（W），注册时缓存；运行中改
//   功率须调 ALDGenerator::RefreshConsumer 重新分配，不自动感知。
// - GetPowerPriority：供电优先级，数值越大越优先保电；总负载超
//   发电机容量时低优先级先断电（同优先级后注册先断，见
//   ALDGenerator::ReallocatePower）。约定分档：防御设施 100、
//   生产设施 50、照明 10（电网围栏 100，见 LDElectricFence）。
// - OnPowerSupplyChanged：实际供电状态变化时回调（开机/停机/
//   燃料耗尽/超载断电/恢复供电都走这里），只在状态真变化时调，
//   不每拍重复通知。设备在此启停自身逻辑与视觉。
// - OnPowerSourceLost：所连发电机被销毁/拆除时回调（默认空实现，
//   不关心的设备不用覆写）；需要重新找发电机的设备（如围栏）
//   在此清连接并重试。回调前供电已先经 OnPowerSupplyChanged
//   (false) 断开。
// ============================================================================
UINTERFACE(MinimalAPI, Blueprintable)
class ULDPowerConsumer : public UInterface
{
	GENERATED_BODY()
};

class LASTDAWN_API ILDPowerConsumer
{
	GENERATED_BODY()
public:
	virtual float GetPowerDrawWatts() const = 0;
	virtual int32 GetPowerPriority() const = 0;
	virtual void OnPowerSupplyChanged(bool bPowered) = 0;
	virtual void OnPowerSourceLost() {}
};

// ============================================================================
// 供电方接口（v37 太阳能板并网）：无油发电来源（太阳能板
// ALDSolarPanel）实现它，向 ALDGenerator 注册当前出力。
// 电力账仍只有一本、权威仍是发电机：总供电 = 发电机运转时
// 的 CapacityWatts + 全部已注册供电方的出力之和，用电设备
// 照旧只向发电机注册、按优先级贪心分配，设备侧不感知电是
// 油发的还是太阳发的。发电机停机/没油时太阳能出力照常供
// 电（白天可关机省油只靠太阳能带低优先级负载）；夜间太阳
// 能出力为 0，账面与无太阳能板时恒等。供电方出力变化时调
// ALDGenerator::RefreshSupply 重新分配，不自动感知。
// - GetSupplyWatts：当前出力（W），注册/刷新时缓存。
// - OnPowerGridLost：所并网的发电机被销毁/拆除时回调（默认
//   空实现）；太阳能板在此清连接并重试找其他发电机。
// ============================================================================
UINTERFACE(MinimalAPI, Blueprintable)
class ULDPowerSupply : public UInterface
{
	GENERATED_BODY()
};

class LASTDAWN_API ILDPowerSupply
{
	GENERATED_BODY()
public:
	virtual float GetSupplyWatts() const = 0;
	virtual void OnPowerGridLost() {}
};

// ============================================================================
// 储能接口（v38 蓄电池组并网）：蓄电池组 ALDBatteryBank 实现
// 它，向 ALDGenerator 注册储能。电力账仍只有一本、权威仍是
// 发电机：发电机每 5 秒（0.2Hz，有蓄电池注册才跑结算定时
// 器）统一结算全部蓄电池——充电只吃电网盈余（基础供电 =
// 发电机运转容量 + 太阳能出力 > 全部用电需求时，盈余按各
// 柜充率上限分摊入柜，优先级恒低于一切用电设备）、放电只
// 补缺口（需求 > 基础供电时按各柜放率上限分摊补进总供
// 电），用电设备照旧只向发电机注册、按优先级贪心分配，设
// 备侧不感知电来自油/太阳/蓄电池。两座柜由发电机统一分摊
// 不重复记账（柜体自己不算盈余/缺口）。无蓄电池注册时结
// 算不跑、充/放电恒 0，总供电/分配/耗油负载/提示文案与
// v37 逐值不变（恒等回归）。
// - GetStoredEnergyWh/GetCapacityWh：当刻电量/容量（Wh，
//   游戏时钟口径见 LDBatteryBank 类注释：1 游戏小时 = 50
//   真实秒，电量按 W x 游戏小时累计）。
// - GetEffectiveMaxCharge/DischargeWatts：有效充/放率上限
//   （破损减半、耐久 0 为 0 由柜体判定，发电机只读结果）。
// - ApplyStorageDeltaWh：电量增减落账（充电正/放电负，钳
//   到 [0, 容量]，返回实际增减）；连续充放不标脏（同连续
//   耗油口径）。
// - OnStorageFlowChanged：结算后充/放电功率通知（至多一
//   个 >0，默认空实现）；柜体缓存供提示/指示灯读。
// - OnPowerGridLost：所并网发电机被销毁/拆除时回调（默认
//   空实现）；柜体在此清连接与充放缓存并重试找其他台，
//   电量保留。
// ============================================================================
UINTERFACE(MinimalAPI, Blueprintable)
class ULDPowerStorage : public UInterface
{
	GENERATED_BODY()
};

class LASTDAWN_API ILDPowerStorage
{
	GENERATED_BODY()
public:
	virtual float GetStoredEnergyWh() const = 0;
	virtual float GetCapacityWh() const = 0;
	virtual float GetEffectiveMaxChargeWatts() const = 0;
	virtual float GetEffectiveMaxDischargeWatts() const = 0;
	virtual float ApplyStorageDeltaWh(float DeltaWh) = 0;
	virtual void OnStorageFlowChanged(float ChargeWatts, float DischargeWatts) {}
	virtual void OnPowerGridLost() {}
};

// 发电机存档（纯数据，无 UObject 引用，与 FLDRainCollectorSaveData
// 同口径）。已接入存档 v17：FLDWorldSaveData.Generators，存档时
// 全图收集 ExportState、读档按 GeneratorId 对号 ImportState，旧档
// <17 整段跳过。接线记录见
// Docs/PowerSystem.md。GeneratorId 是唯一标记：关卡预置填唯一值
// （建议 Gen_Camp_01）；玩家自建件留空，BeginPlay 按落点坐标派生
// Generator_Built_<X>_<Y>（同收集器口径，同落点叠放两台会撞 Id）。
// 燃料连续消耗不标脏（运行时每秒都在变，标脏会让自动存高频写
// 盘，口径同收集器蓄水），靠下一次存档捕获当刻值；加油/开关机
// 是玩家动作、由对应路径标脏。离线不结算：存的是燃料本身，读档
// 后从原值继续（bRunning=true 且有油则恢复运转继续耗油）。
USTRUCT(BlueprintType)
struct LASTDAWN_API FLDGeneratorState
{
	GENERATED_BODY()
	UPROPERTY() FName GeneratorId = NAME_None;
	// 燃料（点，0..MaxFuelUnits；1 桶汽油 GasCan = FuelPerGasCan 点）
	UPROPERTY() float Fuel = 0.f;
	// 存档时是否在运转（读档时燃料为 0 则不恢复运转，不假成功）
	UPROPERTY() bool bRunning = false;
};

// 交互请求：玩家在距离内交互时广播，集成方（主角
// HandleGeneratorInteractRequested，待接）按状态分发单一交互键：
// 运转中 -> SetRunning(false) 停机；停机且油量不足一桶且背包有
// GasCan -> 扣 1 桶后 AddFuel(FuelPerGasCan)（扣物口径照抄主角
// TryRefuelMotorcycle：先查 GetResource、SpendResource 原子扣、
// AddFuel 返回 0 退桶）；其余 -> SetRunning(true) 开机（无油时
// 返回 false，集成方 Toast 提示缺油）。未绑定监听时 Interact
// 退化为直接 TogglePower（开关机不碰背包，可以无监听兜底；加油
// 必须经集成方扣物，本类不直接碰背包，与收集器/净水器同口径）。
DECLARE_DYNAMIC_MULTICAST_DELEGATE_TwoParams(FOnLDGeneratorInteractRequested, ALDGenerator*, Generator, AActor*, Interactor);
// 运转状态变化（开机/停机/燃料耗尽自动停机）：UI/音效听这个。
// ImportState 恢复状态不广播（同其他设施存档口径），但用电设备
// 的供电回调照常发（见 ImportState 注释）。
DECLARE_DYNAMIC_MULTICAST_DELEGATE_TwoParams(FOnLDGeneratorPowerChanged, ALDGenerator*, Generator, bool, bRunning);
// 燃料整数点变化/加油成功：UI 油量提示听这个，不用轮询；小数
// 消耗进度不广播防刷屏（同收集器水位口径）。Fuel01 为 0~1。
DECLARE_DYNAMIC_MULTICAST_DELEGATE_TwoParams(FOnLDGeneratorFuelChanged, ALDGenerator*, Generator, float, Fuel01);
// 噪音脉冲：运转期间每 NoisePulseIntervalSeconds 广播一次，
// SpawnDirector 已绑定（BindGeneratorNoise/HandleGeneratorNoisePulse）：
// 按 Location/Radius 把半径内巡逻态感染者引向发电机。
DECLARE_DYNAMIC_MULTICAST_DELEGATE_ThreeParams(FOnLDGeneratorNoisePulse, ALDGenerator*, Generator, FVector, Location, float, Radius);
// 外部供电（太阳能并网）变化：总供电整数瓦变化时广播，HUD
// 负载条听这个跟上太阳能出力曲线（停机只靠太阳能时无噪音
// 脉冲可借，见 LDTouchHUDWidget）。TotalSupplyWatts 为
// GetTotalSupplyWatts 当刻值（含发电机自身容量）。
DECLARE_DYNAMIC_MULTICAST_DELEGATE_TwoParams(FOnLDGeneratorSupplyChanged, ALDGenerator*, Generator, float, TotalSupplyWatts);

// ============================================================================
// 发电机（营地电力核心，末世生存对标《明日之后》营地电力，只借
// 玩法不抄素材）
// - 燃料闭环：烧汽油桶 GasCan（物品表已有，与摩托车共用同一油
//   品、同一 FuelPerGasCan=40 点/桶口径，逼玩家在出行与营地
//   防御之间分油）。油箱 100 点 = 2.5 桶。耗油随实际供电负载
//   变化：空载 0.02 点/秒、满载 0.05 点/秒（线性插值），满箱
//   满载约跑 33 分钟、一桶满载约 13 分钟（骨架值待真机手玩调；
//   夜长未定版前先按「一夜两桶」量级给）。
// - 功率预算是真账：容量 CapacityWatts=100W，用电设备经
//   RegisterConsumer 注册（弱引用+注册时缓存功率/优先级），
//   ReallocatePower 按优先级从高到低贪心分配，装不下的设备断
//   电并回调 OnPowerSupplyChanged(false)；停机/没油只剩太阳
//   能并网出力（ILDPowerSupply，v37；无供电方时停机全断，
//   与旧口径恒等）。不是
//   「注册了就有电」的假成功：IsConsumerPowered 查真实分配。
//   典型负载：电网围栏 30W/段，100W 可带 3 段围栏（90W）或
//   2 段围栏+照明（未来探照灯建议 15W、优先级 10）。
// - 噪音代价：运转噪音半径 2500cm（25m），经 OnNoisePulse /
//   IsRunning+GetNoiseRadius 暴露给 SpawnDirector（已接，见
//   委托注释）；开电网守夜 = 持续引怪，是本系统的核心取舍。
// - 手机架构：不开 Tick。运转期间 1Hz 定时器推进耗油/噪音脉冲
//   （一拍几次浮点运算+一次分配检查）；停机即停定时器，零常驻
//   开销。分配只在注册/注销/开关机/油尽时重算，不每拍扫描。
//   占位视觉基础形拼装染色（机身/油箱/排气管/控制面板/指示
//   灯），全部不投阴影、无碰撞（交互/防穿靠 HitBox），默认均衡
//   档零额外阴影开销；指示灯颜色随运转状态变（绿/暗红），只在
//   状态变化时刷，不每拍刷材质。
// - 建造接线（待接）：继承 ALDBuildPiece，集成阶段在建造构件表
//   加 Generator 行、PieceClass 显式指本类 C++ 路径（同
//   RainCollector 口径），造价建议见 Docs/PowerSystem.md；
//   ghost 预览仍是基类占位盒。拆除时 EndPlay 通知全部用电设备
//   断电+电源丢失，设备自行重连其他发电机。
// - 交互命名与主角对齐：主角 ALDPlayerCharacter::Interact()
//   射线命中 HitBox（Visibility 通道）后调本类 Interact，与
//   收集器/净水器同签名同口径；战斗按钮/物品栏布局不受影响。
// ⚠️ 未编译验证（本机无 UE 环境），数值均为骨架值待真机手玩调。
// ============================================================================
UCLASS(Blueprintable)
class LASTDAWN_API ALDGenerator : public ALDBuildPiece
{
	GENERATED_BODY()
public:
	ALDGenerator();
	virtual void BeginPlay() override;
	virtual void EndPlay(const EEndPlayReason::Type EndPlayReason) override;

	// 油箱（机身上方圆筒）/排气管（竖管）/控制面板（正面方盒）/
	// 指示灯（小球，绿=运转、暗红=停机）：基础形拼装染色常驻
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Generator")
	UStaticMeshComponent* TankMesh = nullptr;
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Generator")
	UStaticMeshComponent* ExhaustMesh = nullptr;
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Generator")
	UStaticMeshComponent* PanelMesh = nullptr;
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Generator")
	UStaticMeshComponent* LampMesh = nullptr;
	// 交互/阻挡盒：Visibility 供 Interact 射线命中、Pawn 防穿机身
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Generator")
	UBoxComponent* HitBox = nullptr;

	// 存档对号标记：关卡预置填唯一值（Gen_Camp_01）；留空则
	// BeginPlay 按落点坐标派生（自建件口径，见存档结构注释）
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Generator")
	FName GeneratorId = NAME_None;
	// 交互距离（cm，与主角 InteractRange 350、收集器/净水器对齐）
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Generator",
		meta = (ClampMin = "0.0"))
	float InteractRange = 350.f;

	// 发电功率容量（W）：100W 带 3 段电网围栏（30W/段）余 10W，
	// 或 2 段围栏+探照灯；超载按优先级断电（见类注释功率表）
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Generator|Power",
		meta = (ClampMin = "1.0"))
	float CapacityWatts = 100.f;
	// 用电设备注册距离上限（cm）：电缆长度概念，超距注册失败
	// 返回 false（设备应改连更近的发电机）；30m 覆盖一个营地
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Generator|Power",
		meta = (ClampMin = "0.0"))
	float MaxCableDistance = 3000.f;

	// 油箱容量（点）：100 点 = 2.5 桶汽油
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Generator|Fuel",
		meta = (ClampMin = "1.0"))
	float MaxFuelUnits = 100.f;
	// 开局预置燃料（点）：营地预置机建议填 40（一桶量，兼教学），
	// 自建件 0 靠玩家加油；读档后以存档为准不重刷
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Generator|Fuel",
		meta = (ClampMin = "0.0"))
	float InitialFuelUnits = 0.f;
	// 一桶汽油（物品 GasCan）加的燃料点数：40 与摩托车
	// ALDMotorcycle::FuelPerGasCan 一致，同一桶油两处等值
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Generator|Fuel",
		meta = (ClampMin = "0.0"))
	float FuelPerGasCan = 40.f;
	// 空载耗油（点/秒）：开机不带负载也烧油，催玩家不用就关
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Generator|Fuel",
		meta = (ClampMin = "0.0"))
	float IdleFuelPerSecond = 0.02f;
	// 满载耗油（点/秒）：实际耗油在空载~满载间按已分配功率
	// 占比线性插值；满箱满载约 2000 秒（约 33 分钟）
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Generator|Fuel",
		meta = (ClampMin = "0.0"))
	float FullLoadFuelPerSecond = 0.05f;
	// 运转检查间隔（秒）：默认 1 秒 = 1Hz，停机即停定时器
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Generator|Fuel",
		meta = (ClampMin = "0.2", ClampMax = "5.0"))
	float CheckIntervalSeconds = 1.f;

	// 运转噪音半径（cm）：停机时 GetNoiseRadius 返回 0。
	// 25m 约覆盖营地周边，夜里开电网等于持续报点（见类注释）
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Generator|Noise",
		meta = (ClampMin = "0.0"))
	float NoiseRadius = 2500.f;
	// 噪音脉冲广播间隔（秒）：运转期间每此间隔广播 OnNoisePulse
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Generator|Noise",
		meta = (ClampMin = "1.0"))
	float NoisePulseIntervalSeconds = 5.f;

	UPROPERTY(BlueprintAssignable, Category = "Generator")
	FOnLDGeneratorInteractRequested OnGeneratorInteractRequested;
	UPROPERTY(BlueprintAssignable, Category = "Generator")
	FOnLDGeneratorPowerChanged OnPowerChanged;
	UPROPERTY(BlueprintAssignable, Category = "Generator")
	FOnLDGeneratorFuelChanged OnFuelChanged;
	UPROPERTY(BlueprintAssignable, Category = "Generator")
	FOnLDGeneratorNoisePulse OnNoisePulse;
	UPROPERTY(BlueprintAssignable, Category = "Generator")
	FOnLDGeneratorSupplyChanged OnSupplyChanged;

	// 统一交互入口（主角 Interact 射线命中本机时调用，与收集器/
	// 净水器同签名；Interactor 传空按玩家 Pawn 算距离）。距离内
	// 且有监听时广播 OnGeneratorInteractRequested 返回 true
	// （集成方按状态分发停机/加油/开机，见委托注释）；无监听时
	// 直接 TogglePower 并返回其结果（无油开机失败返回 false）；
	// 超距返回 false 无动作，状态看 GetInteractPrompt。
	UFUNCTION(BlueprintCallable, Category = "Generator|Interact")
	bool Interact(AActor* Interactor);
	// HUD 交互提示文案（如「发电机（运转中，负载 60/100W，
	// 油量 72/100）」「启动发电机（油量 40/100）」「发电机
	// （没油了，需要汽油桶）」）；文案暂为中文直写，未接本地化表
	UFUNCTION(BlueprintPure, Category = "Generator|Interact")
	FText GetInteractPrompt() const;

	// 开关机：开机要求燃料 >0，无油返回 false 且不运转（不假
	// 成功）；停机恒成功。状态真变化时重分配功率（停机只剩太阳能出力、
	// 开机按优先级恢复）、广播 OnPowerChanged 并标脏。重复设置
	// 同一状态返回 true 无动作（幂等，集成方不用先查状态）。
	UFUNCTION(BlueprintCallable, Category = "Generator|Power")
	bool SetRunning(bool bNewRunning);
	// 切换开关机，返回切换后是否在运转（无油时尝试开机失败、
	// 返回 false 仍停机）
	UFUNCTION(BlueprintCallable, Category = "Generator|Power")
	bool TogglePower();
	UFUNCTION(BlueprintPure, Category = "Generator|Power")
	bool IsRunning() const { return bRunning; }
	// 当前噪音半径（cm）：运转中为 NoiseRadius，停机为 0。
	// SpawnDirector 轮询口径（委托口径见 OnNoisePulse 注释）
	UFUNCTION(BlueprintPure, Category = "Generator|Noise")
	float GetNoiseRadius() const { return bRunning ? NoiseRadius : 0.f; }

	// 加燃料：钳到油箱容量，返回实际加入点数（满箱返回 0，
	// 集成方据此退桶不吞物，口径同摩托车 AddFuel）。本函数不
	// 扣背包，扣 GasCan 在集成方。加油成功标脏+广播油量事件；
	// 运转中加油不中断供电（边跑边加，末世营地不讲究）。
	UFUNCTION(BlueprintCallable, Category = "Generator|Fuel")
	float AddFuel(float Amount);
	UFUNCTION(BlueprintPure, Category = "Generator|Fuel")
	float GetFuel() const { return Fuel; }
	UFUNCTION(BlueprintPure, Category = "Generator|Fuel")
	float GetFuel01() const
	{
		return FMath::Clamp(Fuel / FMath::Max(MaxFuelUnits, 1.f), 0.f, 1.f);
	}
	// 按当前负载估算剩余运转秒数（停机/无油返回 0；UI 显示用，
	// 负载变化后估算随之变化，不是承诺值）
	UFUNCTION(BlueprintPure, Category = "Generator|Fuel")
	float GetEstimatedRuntimeSeconds() const;

	// ---- 用电设备注册（ILDPowerConsumer 实现方调用）----
	// 注册功率占用：Consumer 须实现 ILDPowerConsumer 且在
	// MaxCableDistance 内；重复注册同一设备视为刷新功率/优先级
	// 缓存并重新分配。注册成功不等于有电（超载/停机时分配为
	// 断电，查 IsConsumerPowered 或等 OnPowerSupplyChanged）。
	// 返回 false = 未实现接口/超距/空指针，未登记任何占用。
	bool RegisterConsumer(AActor* Consumer);
	// 注销占用（设备拆除/损坏/改连其他发电机时调用）：释放其
	// 功率并重新分配（可能让此前被断电的低优先级设备恢复）。
	// 注销前若该设备正通电，先回调 OnPowerSupplyChanged(false)。
	void UnregisterConsumer(AActor* Consumer);
	// 设备功率/优先级变化后刷新缓存并重新分配（等价重复注册）
	void RefreshConsumer(AActor* Consumer);
	UFUNCTION(BlueprintPure, Category = "Generator|Power")
	bool IsConsumerRegistered(AActor* Consumer) const;
	// 该设备当前是否真实通电（已注册且分配到功率；供电可来
	// 自发电机运转或太阳能并网，停机只靠太阳能时照样为真。
	// 无供电方注册时与旧口径恒等：分配到功率必然在运转）
	UFUNCTION(BlueprintPure, Category = "Generator|Power")
	bool IsConsumerPowered(AActor* Consumer) const;
	UFUNCTION(BlueprintPure, Category = "Generator|Power")
	int32 GetConsumerCount() const;
	// 已注册设备总需求功率（W，含被断电的；> CapacityWatts 即超载）
	UFUNCTION(BlueprintPure, Category = "Generator|Power")
	float GetRequestedWatts() const;
	// 当前实际分配出去的功率（W；无供电时为 0。耗油负载占
	// 比按其中发电机自担部分算，太阳能覆盖部分不烧油）
	UFUNCTION(BlueprintPure, Category = "Generator|Power")
	float GetAllocatedWatts() const { return AllocatedWatts; }

	// ---- 供电方注册（ILDPowerSupply 实现方调用，v37）----
	// 注册外部出力：Supplier 须实现 ILDPowerSupply 且在
	// MaxCableDistance 内；重复注册视为刷新出力缓存。注册
	// 后立即重新分配（停机时太阳能也能给设备供电）。
	// 返回 false = 未实现接口/超距/空指针，未登记。
	bool RegisterSupply(AActor* Supplier);
	// 注销外部出力（供电方拆除/改并其他发电机时调用）：
	// 释放其出力并重新分配，超出的负载按优先级断电。
	void UnregisterSupply(AActor* Supplier);
	// 供电方出力变化后刷新缓存并重新分配（等价重复注册；
	// 出力未变时无动作，不刷分配不广播）
	void RefreshSupply(AActor* Supplier);
	UFUNCTION(BlueprintPure, Category = "Generator|Power")
	bool IsSupplyRegistered(AActor* Supplier) const;
	UFUNCTION(BlueprintPure, Category = "Generator|Power")
	int32 GetSupplyCount() const;
	// 已注册供电方出力合计（W，太阳能并网部分，不含蓄电池
	// 放电——放电单列 GetBatteryDischargeWatts；无供电方为 0）
	UFUNCTION(BlueprintPure, Category = "Generator|Power")
	float GetExternalSupplyWatts() const;
	// 总供电（W）：发电机运转且有油时 CapacityWatts + 外部
	// 出力 + 蓄电池放电（v38）；停机/没油时只剩外部出力+
	// 蓄电池放电。用电分配的容量口径，超载判定（需求 >
	// 总供电）以此为准。无蓄电池时放电恒 0、与旧口径恒等。
	UFUNCTION(BlueprintPure, Category = "Generator|Power")
	float GetTotalSupplyWatts() const;

	// ---- 蓄电池注册（ILDPowerStorage 实现方调用，v38）----
	// 注册储能：Bank 须实现 ILDPowerStorage 且在
	// MaxCableDistance 内；重复注册视为请立即结算一次（电
	// 量/有效率上限可能已变）。注册后立即结算（停机缺口时
	// 蓄电池当场补电，不等下一拍）。返回 false = 未实现接
	// 口/超距/空指针，未登记。
	bool RegisterBattery(AActor* Bank);
	// 注销储能（蓄电池拆除/改并其他发电机时调用）：其充放
	// 退出账面并立即结算+重分配（放电缺口可能让低优先级
	// 设备断电、充电盈余释放）。注销不回调柜体（柜体主动
	// 注销时已自清连接）。
	void UnregisterBattery(AActor* Bank);
	// 蓄电池电量/有效率上限变化后请立即结算（修理/破损跨
	// 线/读档恢复时柜体调用；未注册时无动作）
	void RefreshBattery(AActor* Bank);
	UFUNCTION(BlueprintPure, Category = "Generator|Power")
	bool IsBatteryRegistered(AActor* Bank) const;
	UFUNCTION(BlueprintPure, Category = "Generator|Power")
	int32 GetBatteryCount() const;
	// 全部蓄电池当刻充电/放电功率合计（W，结算落账；无蓄
	// 电池恒 0。充电只吃盈余、放电只补缺口，两者至多一个
	// >0）
	UFUNCTION(BlueprintPure, Category = "Generator|Power")
	float GetBatteryChargeWatts() const { return BatteryChargeWatts; }
	UFUNCTION(BlueprintPure, Category = "Generator|Power")
	float GetBatteryDischargeWatts() const { return BatteryDischargeWatts; }
	// 全部蓄电池存电量/容量合计（Wh，HUD/提示汇总口；无蓄
	// 电池为 0）
	UFUNCTION(BlueprintPure, Category = "Generator|Power")
	float GetBatteryStoredWh() const;
	UFUNCTION(BlueprintPure, Category = "Generator|Power")
	float GetBatteryCapacityWh() const;

	// 存档导出/导入（结构口径见 FLDGeneratorState 注释）。
	// ImportState 不广播 OnPowerChanged/OnFuelChanged，只恢复
	// 燃料/运转+刷指示灯；但功率重新分配照常执行、用电设备经
	// OnPowerSupplyChanged 收到真实供电变化（否则读档后围栏
	// 状态与发电机脱节）。存档 bRunning=true 但燃料为 0 时不
	// 恢复运转。GeneratorId 以本机配置/派生为准不被存档覆盖。
	// 须在 BeginPlay 之后调用（视觉与定时器在 BeginPlay 落地）。
	FLDGeneratorState ExportState() const;
	void ImportState(const FLDGeneratorState& Data);

private:
	// 注册表一条：弱引用防设备销毁后悬空；功率/优先级注册时
	// 缓存（设备改功率走 RefreshConsumer）；Sequence 为注册
	// 顺序（同优先级先注册先保电、后注册先断）；bPowered 为
	// 当前真实分配结果（回调只在它翻转时发）
	struct FConsumerEntry
	{
		TWeakObjectPtr<AActor> Actor;
		float DrawWatts = 0.f;
		int32 Priority = 0;
		int32 Sequence = 0;
		bool bPowered = false;
	};

	// 供电方注册表一条（v37）：弱引用防太阳能板销毁后悬空；
	// 出力注册/刷新时缓存（变化走 RefreshSupply）
	struct FSupplyEntry
	{
		TWeakObjectPtr<AActor> Actor;
		float SupplyWatts = 0.f;
	};
	// 蓄电池注册表一条（v38）：弱引用防柜体销毁后悬空；
	// Charge/DischargeWatts 为结算落账的当刻充/放电功率
	// （至多一个 >0，电量积分按此功率乘结算间隔游戏小时）
	struct FBatteryEntry
	{
		TWeakObjectPtr<AActor> Actor;
		float ChargeWatts = 0.f;
		float DischargeWatts = 0.f;
	};
	// 蓄电池统一结算（v38）：先按上拍充/放功率积分电量
	// （dt 真实秒换游戏小时），再按当刻基础供电（运转容量
	// +太阳能）与全部用电需求算盈余/缺口，分摊各柜新充/
	// 放功率（单柜另受存电/余量够撑一拍结算间隔的上限，
	// 防空柜虚放/满柜虚充），功率变化时重分配+广播总供
	// 电。调用点：结算定时器 0.2Hz（有柜才跑）+ 每次
	// ReallocatePower 末尾（设备/供电/开关机变化当场跟上，
	// bSettlingBattery 防递归）+ 注册/注销/刷新。无柜时
	// 直接返回且不跑定时器，行为与 v37 恒等。
	void SettleBatteryStorage();
	// 结算定时器启停：首座柜注册时启动 0.2Hz、末座注销/
	// EndPlay 时停（停机也跑：夜里靠蓄电池放电守夜正是结
	// 算存在的意义；无柜零开销）
	void RefreshBatteryTimer();
	// 外部供电整数瓦变化时广播 OnSupplyChanged（HUD 跟随用；
	// 分配本身在 ReallocatePower 已落账，广播只作刷新信号）
	void NotifySupplyChangedIfNeeded();
	// 发电机自担负载占比 0~1：已分配功率 + 蓄电池充电（充
	// 电是真实负载，烧油充电不免费）扣掉太阳能覆盖与蓄电
	// 池放电部分再除容量（耗油/运转音负载口径；无供电方
	// 且无蓄电池时与旧口径逐值恒等）
	float GeneratorBorneLoad01() const;

	// 运转定时器一拍：耗油、油尽自动停机、噪音脉冲、油量整数
	// 变化广播。停机后定时器自停（见 SetRunning/HandleFuelEmpty）
	void RunningCheck();
	// 燃料耗尽：停机+按剩余供电重分配+广播（与手动停机同一路径，区别只
	// 在日志；玩家靠指示灯/提示文案区分没油还是手动关的）
	void HandleFuelEmpty();
	// 功率重新分配：清失效条目后按优先级降序、注册顺序升序
	// 贪心分配容量，装不下的断电；停机/无油全断。只对供电状态
	// 翻转的设备回调（先落账再回调，回调里注销/重注册不串账）
	void ReallocatePower();
	// 当前耗油速率（点/秒）：空载~满载按已分配功率占比插值
	float CurrentFuelPerSecond() const;
	// 占位视觉落地（BeginPlay 一次）：机身走继承 Mesh，油箱/
	// 排气管/面板/指示灯基础形拼装；蓝图已指定网格时不覆盖
	void EnsureAssemblyVisuals();
	// 按运转状态刷指示灯颜色（只在状态变化时调用）
	void RefreshVisual();
	// 运转音登记同步：运转中向 LDAudioManager 登记循环（负载占比
	// 随行）、停机注销；管理器不存在/资产缺失时静默（见 cpp）。
	// 调用点：SetRunning/ImportState 状态落地后、EndPlay 注销。
	void RefreshGeneratorAudio();
	// 占位色写入（与 LDRainCollector 同口径）
	void ApplyPlaceholderTint(UMaterialInstanceDynamic*& Mid,
		UStaticMeshComponent* MeshComp, const FLinearColor& Color);

	float Fuel = 0.f;
	bool bRunning = false;
	float AllocatedWatts = 0.f;
	float NoisePulseAccumulator = 0.f;
	int32 NextConsumerSequence = 0;
	TArray<FConsumerEntry> Consumers;
	TArray<FSupplyEntry> Supplies;
	TArray<FBatteryEntry> Batteries;
	// 蓄电池充/放电功率合计缓存（W，结算落账；无柜恒 0）
	float BatteryChargeWatts = 0.f;
	float BatteryDischargeWatts = 0.f;
	// 上次结算的世界时刻（秒，-1 = 未结算过，首次 dt=0
	// 不积分）；结算递归守卫（结算->重分配->结算只跑一层）
	double LastBatterySettleTimeSeconds = -1.0;
	bool bSettlingBattery = false;
	// 上次广播的总供电整数瓦（-1 = 未广播过，首次必广播）
	int32 LastBroadcastSupplyWatts = -1;

	UPROPERTY(Transient)
	UMaterialInstanceDynamic* BodyTintMaterial = nullptr;
	UPROPERTY(Transient)
	UMaterialInstanceDynamic* TankTintMaterial = nullptr;
	UPROPERTY(Transient)
	UMaterialInstanceDynamic* ExhaustTintMaterial = nullptr;
	UPROPERTY(Transient)
	UMaterialInstanceDynamic* PanelTintMaterial = nullptr;
	UPROPERTY(Transient)
	UMaterialInstanceDynamic* LampTintMaterial = nullptr;

	FTimerHandle RunningTimer;
	FTimerHandle BatteryTimer;
};

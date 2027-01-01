#pragma once
#include "CoreMinimal.h"
#include "LDBuildPiece.h"
#include "Systems/LDItemTypes.h"
#include "TimerManager.h"
#include "LDDryingRack.generated.h"

class UBoxComponent;
class UStaticMeshComponent;
class UMaterialInstanceDynamic;
class ALDWeatherSystem;
class ALDDryingRack;

// 晾晒架单个架位存档（纯数据，无 UObject 引用）：
// InputItemId=None 表示空位；非空只认 RawMeat/RawFish
// （ImportState 校验，脏 Id 按空位处理不生成未知干货）。
// ProgressSeconds 为已晾秒数（0..DrySecondsPerItem，
// 雨天暂停期间不增长，读档从原值继续）。
USTRUCT(BlueprintType)
struct LASTDAWN_API FLDDryingSlotSaveData
{
	GENERATED_BODY()
	UPROPERTY() FName InputItemId = NAME_None;
	UPROPERTY() float ProgressSeconds = 0.f;
};

// 晾晒架存档（纯数据，与发酵桶 FLDFermentBarrelSaveData /
// 地窖 FLDRootCellarSaveData 同口径）。
// 存档已并入 v38 落盘（2027-01-01 集成批，不另升版）：
// FLDWorldSaveData.DryingRacks，LDSaveSubsystem 收集侧
// 全图按 RackId 去重 ExportState、恢复侧仅当
// LoadedSaveVersion >= 38 且数组非空才按 RackId 对号
// ImportState（旧档整段跳过、架保持关卡初始空架，不拿
// 默认值覆盖活状态），恢复在建造组件 ImportFromSave
// 之后（自建架按建造记录同坐标重生、派生同一 RackId）。
// 空架同样入档防预置架初始内容读档刷回。
// Location/Rotation/Health 与建造记录重叠仍登记：
// 关卡预置架无建造记录靠它恢复耐久（ImportState 不传送、
// 只钳 Health，同地窖口径）；自建架同刻导出一致。
// RackId 唯一标记：关卡预置填 DryingRack_Camp_01；玩家
// 自建件 BeginPlay 按落点派生 DryingRack_Built_<X>_<Y>
// （同发酵桶/净水器口径，同落点叠放撞 Id 只捕获第一台）。
// 晾晒进度推进不标脏（5 秒一拍，标脏会让自动存周期写盘，
// 同发酵桶口径），靠下一次存档捕获当刻值；投料/取货动了
// 背包、由各自路径标脏。离线晾晒不结算：存进度本身，
// 读档后从原值继续（同发酵桶/净水器口径）。
USTRUCT(BlueprintType)
struct LASTDAWN_API FLDDryingRackSaveData
{
	GENERATED_BODY()
	UPROPERTY() FName RackId = NAME_None;
	UPROPERTY() FVector Location = FVector::ZeroVector;
	UPROPERTY() FRotator Rotation = FRotator::ZeroRotator;
	// -1 = 未记录（ImportState 不覆盖当前耐久）
	UPROPERTY() float Health = -1.f;
	// 各架位（长度应 = MaxSlots，ImportState 按当前架位数钳）
	UPROPERTY() TArray<FLDDryingSlotSaveData> Slots;
	// 成品仓：肉干/鱼干待取件数（分开记，取货按 Id 分发）
	UPROPERTY() int32 ReadyDriedMeat = 0;
	UPROPERTY() int32 ReadyDriedFish = 0;
};

// 交互请求：玩家在距离内交互时广播，集成方（主角
// HandleDryingInteractRequested）按状态分发单一交互键：
// 有成品先取货（逐 Id 查背包 CapacityFor 再回调
// TryTakeReady，满包取 0 件、剩余留架不吞）；其余投料
// 一件（背包有生肉/生鱼时扣 1 件后回调 TryLoadItem，
// 失败退回原料；两种都有时集成方定优先序，建议先投
// 腐败更快的生鱼）。未绑定监听时 Interact 返回 false
// 无动作（本类不直接碰背包，与发酵桶同口径；主角
// Interact 分支会先绑再调）。
DECLARE_DYNAMIC_MULTICAST_DELEGATE_TwoParams(FOnLDDryingInteractRequested, ALDDryingRack*, Rack, AActor*, Interactor);
// 投料一件成功：InputItemId 为投的生肉/生鱼，OccupiedSlots 为投后占用架位数
DECLARE_DYNAMIC_MULTICAST_DELEGATE_FourParams(FOnLDDryingItemLoaded, ALDDryingRack*, Rack, AActor*, Interactor, FName, InputItemId, int32, OccupiedSlots);
// 取货成功：OutputItemId 为肉干/鱼干，Count 为实际取走件数
DECLARE_DYNAMIC_MULTICAST_DELEGATE_FourParams(FOnLDDryingReadyTaken, ALDDryingRack*, Rack, AActor*, Interactor, FName, OutputItemId, int32, Count);
// 一件晾成进成品仓（或成品仓满暂留架位，见类注释）：UI/音效提示听这个，不轮询
DECLARE_DYNAMIC_MULTICAST_DELEGATE_TwoParams(FOnLDDryingItemFinished, ALDDryingRack*, Rack, FName, OutputItemId);
// 雨天暂停状态翻转（true=下雨/酸雨暂停晾晒）：HUD 小字/提示听这个，不轮询
DECLARE_DYNAMIC_MULTICAST_DELEGATE_TwoParams(FOnLDDryingPausedChanged, ALDDryingRack*, Rack, bool, bPaused);
// 架状态整数变化（投料/取货/一件晾成）：UI 提示听这个，晾晒小数进度不广播防刷屏
DECLARE_DYNAMIC_MULTICAST_DELEGATE_OneParam(FOnLDDryingStateChanged, ALDDryingRack*, Rack);

// ============================================================================
// 晾晒架（营地设施，食物保鲜链；末世生存对标《明日之后》
// 晾晒/风干玩法，只借玩法不抄素材）
// - 定位：无电无窖的低成本保鲜。地窖是「存进去慢腐」
//   （×0.15~0.35、造价高、占 24 格仓储），发酵是「食料
//   盈余换增益饮品」；晾晒是把最易腐的生肉（4.0/游戏
//   小时）/生鱼（4.5）转化成极慢腐的干货（建议腐败
//   0.1/游戏小时，已在腐败组件 DefaultTable 登记，见
//   Docs/DryingRack.md），代价是饱食低于烤食/烤鱼、
//   不回血不解渴、要等 600 秒且怕雨。造价最低一档。
// - 转化口径（实查物品表 Systems/LDItemTypes.cpp）：
//   RawMeat -> DriedMeat、RawFish -> DriedFish，1:1
//   不增不减。6 个架位并行晾晒（与发酵桶串行批次区分：
//   挂上去的肉条同时风干），每件 DrySecondsPerItem
//   600 秒（一天 20 分钟口径约半个昼夜：早上挂、傍晚
//   收；满架 6 件并行约 10 分钟全成）。成品仓肉干/鱼干
//   各 ReadyCapacityPerType 12 件（= 两满架产出）；
//   成品仓满时晾成的件暂留架位（进度钳满、占位不释放），
//   取走成品后自动入仓，不溢出不吞料。
// - 雨天暂停：普通雨（ALDWeatherSystem::CurrentWeather
//   == Rain）或酸雨进行中（主角 ULDAcidRainComponent::
//   IsAcidRaining，酸雨未必伴随普通雨故两处都查）暂停
//   全部架位进度，进度保留、不吞料、雨停自动继续；
//   投料/取货雨天照常。关卡无天气系统时按无雨处理照常
//   晾（不因缺天气单例把设施锁死，与雨水收集器「未知
//   不蓄水」区分：晾晒缺省晴天无副作用）。沙尘暴/雾
//   不暂停（风干反而快，数值上不另加速，骨架口径）。
// - 手机架构：不开 Tick。仅架上有占用架位时跑 5 秒一拍
//   （0.2Hz）定时器，首拍随机错峰；空架停表零轮询
//   （只有成品待取也停表）。数值远距照常推进（同发酵
//   桶口径），距离裁剪只裁视觉刷新（挂条显隐/颜色，
//   玩家远于 VisualCullDistance 不刷、靠近补刷、交互
//   强刷）。静默降级、不弹窗；默认均衡档新增负载可忽略。
// - 建造接线（已集成）：继承 ALDBuildPiece，造价
//   BuildCosts() 木板 Plank x4 + 纤维 Fiber x4（木架
//   横杆 + 挂肉麻绳，无废铁、低成本定位）、耐久 120
//   （轻木架，低于发酵桶 160）。建造构件表 DryingRack
//   行引用上述静态表、PieceClass 显式指本类 C++ 路径；
//   拆除守卫查 CanDemolish（架上有料/成品仓非空拒绝
//   拆除，防拆架吞料）。
// - 占位视觉不是白膜：底座走继承的 Mesh 组件（木台板+
//   木褐染色，蓝图指定正式网格则不覆盖，也保证自建件
//   HasMesh 为真不被通用占位盒覆盖，同发酵桶口径）；
//   双立柱、横杆、斜撑、成品筐为引擎基础形染色拼装
//   常驻（灰黄低饱和末世色），6 条挂肉条随架位占用
//   显隐（生肉暗红/生鱼灰蓝 -> 晾成深褐/灰褐，雨天
//   暂停染湿灰提示），成品筐随成品仓显隐。正式网格
//   不染色（拼装件恒染色，同发酵桶口径）。
// - 交互命名与主角对齐：主角 ALDPlayerCharacter::
//   Interact() 射线命中 HitBox（Visibility 通道）后调
//   本类 Interact，与发酵桶/净水器同签名同口径；战斗
//   按钮常驻、物品栏布局不受影响，反馈走 Toast Normal
//   不弹窗。
// ⚠️ 未编译验证（本机无 UE 环境），数值均为骨架值待真机手玩调。
// ============================================================================
UCLASS(Blueprintable)
class LASTDAWN_API ALDDryingRack : public ALDBuildPiece
{
	GENERATED_BODY()
public:
	ALDDryingRack();
	virtual void BeginPlay() override;
	virtual void EndPlay(const EEndPlayReason::Type EndPlayReason) override;

	// 建议建造造价（集成方建造表行引用防漂移）：木板做
	// 架体、纤维做挂肉麻绳；Id 均实查物品表存在
	static TArray<FLDItemAmount> BuildCosts();
	// 建议耐久（与构造 MaxHealth 一致，集成方建造表行用）
	static constexpr float SuggestedMaxHealth = 120.f;

	// 双立柱（Cube 竖置，蓝图可换正式网格）
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "DryingRack")
	UStaticMeshComponent* PostLeftMesh = nullptr;
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "DryingRack")
	UStaticMeshComponent* PostRightMesh = nullptr;
	// 顶部横杆（挂肉条的杆）
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "DryingRack")
	UStaticMeshComponent* CrossbarMesh = nullptr;
	// 底部横撑（架体稳定杆）
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "DryingRack")
	UStaticMeshComponent* BraceMesh = nullptr;
	// 成品筐（架底，成品仓非空时显示）
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "DryingRack")
	UStaticMeshComponent* BasketMesh = nullptr;
	// 6 条挂肉条（下标 = 架位号，空位隐藏；颜色随原料/
	// 晾成/雨天暂停变，见 RefreshVisual）
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "DryingRack")
	TArray<UStaticMeshComponent*> StripMeshes;
	// 交互/阻挡盒：Visibility 供 Interact 射线命中、Pawn 防穿架
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "DryingRack")
	UBoxComponent* HitBox = nullptr;

	// 存档对号标记：关卡预置填唯一值（DryingRack_Camp_01）；
	// 留空则 BeginPlay 按落点坐标派生（自建件口径，见存档注释）
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "DryingRack")
	FName RackId = NAME_None;
	// 交互距离（cm，与主角 InteractRange 350、发酵桶对齐）
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "DryingRack",
		meta = (ClampMin = "0.0"))
	float InteractRange = 350.f;
	// 视觉刷新裁剪距离（cm）：玩家远于此不刷挂条（晾晒照常）
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "DryingRack",
		meta = (ClampMin = "0.0"))
	float VisualCullDistance = 6000.f;

	// 架位数（并行晾晒位；改此值须同步 StripMeshes 构造数，
	// 构造固定建 6 条，超出部分无挂条视觉但数值照常）
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "DryingRack|Recipe",
		meta = (ClampMin = "1"))
	int32 MaxSlots = 6;
	// 每件晾晒秒数（600 秒约半个昼夜，见类注释）
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "DryingRack|Recipe",
		meta = (ClampMin = "1.0"))
	float DrySecondsPerItem = 600.f;
	// 成品仓每种容量（件）：满仓时晾成件暂留架位（见类注释）
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "DryingRack|Recipe",
		meta = (ClampMin = "1"))
	int32 ReadyCapacityPerType = 12;
	// 晾晒检查间隔（秒）：默认 5 秒 = 0.2Hz，手机低频口径
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "DryingRack|Recipe",
		meta = (ClampMin = "1.0"))
	float CheckIntervalSeconds = 5.f;
	// 投料/产出物品 Id（物品表已有 RawMeat/RawFish，
	// DriedMeat/DriedFish 为本线表尾新增）
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "DryingRack|Recipe")
	FName RawMeatItemId = TEXT("RawMeat");
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "DryingRack|Recipe")
	FName RawFishItemId = TEXT("RawFish");
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "DryingRack|Recipe")
	FName DriedMeatItemId = TEXT("DriedMeat");
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "DryingRack|Recipe")
	FName DriedFishItemId = TEXT("DriedFish");

	UPROPERTY(BlueprintAssignable, Category = "DryingRack")
	FOnLDDryingInteractRequested OnDryingInteractRequested;
	UPROPERTY(BlueprintAssignable, Category = "DryingRack")
	FOnLDDryingItemLoaded OnItemLoaded;
	UPROPERTY(BlueprintAssignable, Category = "DryingRack")
	FOnLDDryingReadyTaken OnReadyTaken;
	UPROPERTY(BlueprintAssignable, Category = "DryingRack")
	FOnLDDryingItemFinished OnItemFinished;
	UPROPERTY(BlueprintAssignable, Category = "DryingRack")
	FOnLDDryingPausedChanged OnPausedChanged;
	UPROPERTY(BlueprintAssignable, Category = "DryingRack")
	FOnLDDryingStateChanged OnDryingStateChanged;

	// 统一交互入口（主角 Interact 射线命中本架时调用，与
	// 发酵桶同签名；Interactor 传空按玩家 Pawn 算距离）。
	// 距离内且有监听时广播 OnDryingInteractRequested 返回
	// true（集成方按取货/投料优先级分发，见委托注释）；
	// 超距/无监听返回 false 无动作，状态看 GetInteractPrompt。
	UFUNCTION(BlueprintCallable, Category = "DryingRack|Interact")
	bool Interact(AActor* Interactor);
	// HUD 交互提示文案（与集成方分发优先级一致：取货 >
	// 投料；雨天暂停明说）；文案暂为中文直写，未接本地化表
	UFUNCTION(BlueprintPure, Category = "DryingRack|Interact")
	FText GetInteractPrompt() const;

	// 投料一件：InputItemId 只认 RawMeatItemId/RawFishItemId，
	// 有空架位时挂上并启动定时器返回 true；满架/未知 Id
	// 返回 false 不改状态。本函数不扣背包，集成方先查
	// 原料数、扣包后调用，调用失败把原料退回背包。雨天
	// 可投（挂上等雨停）。成功投料标脏合并自动存。
	UFUNCTION(BlueprintCallable, Category = "DryingRack")
	bool TryLoadItem(FName InputItemId, AActor* Interactor);
	// 取货：实际取走 min(该种成品仓, MaxUnits) 件并从仓内
	// 扣除，返回取走件数（0 = 该种仓空/未知 Id/MaxUnits
	// <=0，满包时集成方传 CapacityFor 结果 0 即不吞货、
	// 剩余留架）。本函数不入包，集成方拿到返回值后
	// AddItem(OutputItemId, 返回值)；万一入包仍有剩余，
	// 把剩余经 AddReadyItem 退回成品仓。取货后自动把
	// 暂留架位的晾成件入仓。成功取走标脏。
	UFUNCTION(BlueprintCallable, Category = "DryingRack")
	int32 TryTakeReady(FName OutputItemId, int32 MaxUnits, AActor* Interactor);
	// 往成品仓加货（入包剩余退回/调试注货）：钳到每种
	// 容量，返回实际加入件数；未知 Id 返回 0
	UFUNCTION(BlueprintCallable, Category = "DryingRack")
	int32 AddReadyItem(FName OutputItemId, int32 Units);
	// 快进模拟若干真实秒（按检查间隔分步）：离线结算/调试/
	// 自动化验证用。bIgnoreWeather=false 时按当前雨天状态
	// 暂停（与定时器口径一致）；true 时假定晴天推进。
	UFUNCTION(BlueprintCallable, Category = "DryingRack")
	void SimulateSeconds(float Seconds, bool bIgnoreWeather = false);

	UFUNCTION(BlueprintPure, Category = "DryingRack")
	int32 GetOccupiedSlots() const;
	// 还能再挂几件（集成方投料前判定/提示用）
	UFUNCTION(BlueprintPure, Category = "DryingRack")
	int32 GetFreeSlots() const;
	// 该种成品仓件数（未知 Id 返回 0）
	UFUNCTION(BlueprintPure, Category = "DryingRack")
	int32 GetReadyCount(FName OutputItemId) const;
	UFUNCTION(BlueprintPure, Category = "DryingRack")
	int32 GetReadyTotal() const { return ReadyDriedMeat + ReadyDriedFish; }
	// 某架位晾晒进度 0..1（空位/越界返回 0）
	UFUNCTION(BlueprintPure, Category = "DryingRack")
	float GetSlotProgress01(int32 SlotIndex) const;
	// 是否正被雨天暂停（缓存值，定时器/交互/投料时刷新；
	// 无占用架位时恒 false 的语义由调用方结合占用数判）
	UFUNCTION(BlueprintPure, Category = "DryingRack")
	bool IsWeatherPaused() const { return bWeatherPaused; }
	// 拆除守卫：架位与成品仓皆空才可拆（建造组件
	// CanDemolishPiece 查，非空拒绝拆除防吞料吞货）
	UFUNCTION(BlueprintPure, Category = "DryingRack")
	bool CanDemolish() const
	{
		return GetOccupiedSlots() <= 0 && GetReadyTotal() <= 0;
	}

	// 存档导出/导入（结构与未接入说明见
	// FLDDryingRackSaveData 注释）。ImportState 不广播投料/
	// 取货/状态事件，只恢复架位/成品/耐久+重启定时器+刷
	// 视觉；RackId 以本架配置/派生为准不被存档覆盖，
	// Location/Rotation 不传送（落点以建造重生/关卡为准）。
	// 须在 BeginPlay 之后调用（占位视觉在 BeginPlay 落地）。
	FLDDryingRackSaveData ExportState() const;
	void ImportState(const FLDDryingRackSaveData& Data);

private:
	// 单个架位运行态（与存档结构同字段，运行期另判晾成
	// 暂留：ProgressSeconds >= DrySecondsPerItem 即晾成
	// 待入仓，不另设标志防两处状态漂移）
	struct FLDDryingSlotState
	{
		FName InputItemId = NAME_None;
		float ProgressSeconds = 0.f;
		bool IsOccupied() const { return !InputItemId.IsNone(); }
	};

	// 原料 -> 成品 Id 映射（未知原料返回 NAME_None）
	FName OutputForInput(FName InputItemId) const;
	// 成品仓件数引用（未知成品返回 nullptr）
	int32* ReadyCountPtr(FName OutputItemId);
	const int32* ReadyCountPtr(FName OutputItemId) const;
	// 把晾成暂留架位的件尽量入成品仓（取货/每拍调用）；
	// 入仓成功的架位清空。返回入仓件数
	int32 CollectFinishedToReady();
	// 刷新雨天暂停缓存（查天气系统 + 主角酸雨组件）；
	// 状态翻转时广播 OnPausedChanged。返回当前是否暂停
	bool RefreshWeatherPaused();
	// 解析关卡天气系统（弱引用缓存，同雨水收集器口径；
	// 找不到返回 nullptr 按无雨处理，见类注释）
	ALDWeatherSystem* ResolveWeather();

	// 晾晒定时器一拍：刷新雨天状态、推进 StepDrying 并按
	// 距离裁剪刷视觉；架位挂空后停表（零轮询）
	void DryingCheck();
	// 推进 DeltaSeconds 的晾晒（定时器与 SimulateSeconds
	// 共用，保证两条路径口径一致）：bPaused 时只尝试
	// 入仓暂留件、不涨进度；晾成入仓广播（一件晾成不
	// 标脏，见存档结构注释）
	void StepDrying(float DeltaSeconds, bool bPaused);
	// 按占用架位启停 5 秒定时器（无占用零轮询）
	void RefreshTimer();
	// 占位拼装（引擎基础形+染色，BeginPlay 一次；蓝图已给
	// 组件指定网格时不覆盖）
	void EnsureAssemblyVisuals();
	// 底座视觉落地：蓝图已指定网格不动；否则占位木台板+
	// 木褐染色（BeginPlay 一次；自建件 BeginPlay 先于建造
	// 组件占位盒检查，HasMesh 为真不会被通用占位盒覆盖）
	void ResolveBaseVisual();
	// 按架位/成品仓/雨天刷挂条显隐颜色+成品筐显隐（交互/
	// 存取/近距定时器调用）
	void RefreshVisual();
	// 占位色写入（动态材质实例 Color/BaseColor/Tint 同名
	// 参数，与发酵桶占位色同口径；无 MID 时静默）
	void ApplyPlaceholderTint(UMaterialInstanceDynamic*& Mid,
		UStaticMeshComponent* MeshComp, const FLinearColor& Color);

	TArray<FLDDryingSlotState> Slots;
	int32 ReadyDriedMeat = 0;
	int32 ReadyDriedFish = 0;
	bool bWeatherPaused = false;
	// 天气系统弱引用缓存（关卡单例，只在失效时全图找一次）
	TWeakObjectPtr<ALDWeatherSystem> Weather;
	// 占位动态材质（仅占位件创建；UPROPERTY 防 GC）
	UPROPERTY(Transient)
	UMaterialInstanceDynamic* BaseTintMaterial = nullptr;
	UPROPERTY(Transient)
	TArray<UMaterialInstanceDynamic*> AssemblyTintMaterials;
	UPROPERTY(Transient)
	TArray<UMaterialInstanceDynamic*> StripTintMaterials;

	FTimerHandle DryingTimer;
};

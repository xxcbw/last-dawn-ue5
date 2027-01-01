#pragma once
#include "CoreMinimal.h"
#include "LDBuildPiece.h" // FLDPreviewPartLayout（占位拼装/ghost 共用布局表）
#include "Systems/LDItemTypes.h" // FLDItemAmount（建造造价）
#include "TimerManager.h"
#include "LDLoom.generated.h"

class UBoxComponent;
class UStaticMeshComponent;
class UMaterialInstanceDynamic;
class ALDLoom;

// 织布机单个织位存档（纯数据，无 UObject 引用）：
// bOccupied=false 为空位（RemainingSeconds 忽略，导出恒 0）；
// 占用时 RemainingSeconds 0 = 已织成但成品仓满暂留织位，
// >0 = 织造剩余秒数（ImportState 按当前织位数钳、脏值钳到
// 合法范围）。
USTRUCT(BlueprintType)
struct LASTDAWN_API FLDLoomSlotSaveData
{
	GENERATED_BODY()
	UPROPERTY() bool bOccupied = false;
	UPROPERTY() float RemainingSeconds = 0.f;
};

// 织布机存档（纯数据，与晾晒架 FLDDryingRackSaveData /
// 鞣皮架 FLDTanningRackSave 同口径）。
// ⚠️ 尚未接入存档：主线集成时升存档 v42，在
// FLDWorldSaveData 加 TArray<FLDLoomSaveData> Looms，
// ULDSaveSubsystem 收集侧全图按 LoomId 去重 ExportState、
// 恢复侧仅当 LoadedSaveVersion >= 42 且数组非空才按
// LoomId 对号 ImportState（旧档整段跳过、织布机保持关卡
// 初始空机，不拿默认值覆盖活状态），恢复在建造组件
// ImportFromSave 之后（自建机按建造记录同坐标重生、派生
// 同一 LoomId）。空机同样入档防预置机初始内容读档刷回。
// Location/Rotation/Health 与建造记录重叠仍登记：关卡
// 预置机无建造记录靠它恢复耐久（ImportState 不传送、
// 只校验落点偏差并钳 Health，同晾晒架口径）；自建机同刻
// 导出一致。
// LoomId 唯一标记：关卡预置填 Loom_Camp_01；玩家自建件
// BeginPlay 按落点派生 Loom_Built_<X>_<Y>（同晾晒架/鞣皮
// 架口径，同落点叠放撞 Id 只捕获第一台）。
// 织造进度推进不标脏（5 秒一拍，标脏会让自动存周期写盘，
// 同晾晒架口径），靠下一次存档捕获当刻值；投料/取货动了
// 背包、由各自路径标脏。离线织造不结算：存剩余秒数本身，
// 读档后从原值继续（同晾晒架/鞣皮架口径）。
USTRUCT(BlueprintType)
struct LASTDAWN_API FLDLoomSaveData
{
	GENERATED_BODY()
	UPROPERTY() FName LoomId = NAME_None;
	UPROPERTY() FVector Location = FVector::ZeroVector;
	UPROPERTY() FRotator Rotation = FRotator::ZeroRotator;
	// -1 = 未记录（ImportState 不覆盖当前耐久）
	UPROPERTY() float Health = -1.f;
	// 各织位（长度应 = MaxSlots，ImportState 按当前织位数钳）
	UPROPERTY() TArray<FLDLoomSlotSaveData> Slots;
	// 成品仓布料待取件数
	UPROPERTY() int32 ReadyClothCount = 0;
};

// 交互请求：玩家在距离内交互时广播，集成方（主角交互
// 分发）按状态分发单一交互键：有成品先取布（查背包
// CapacityFor(ClothItemId) 再回调 TryTakeCloth，满包传
// 0 件、剩余留机不吞）；其余投纤维（背包纤维 >=
// FiberPerSlot 时扣 FiberPerSlot 后回调 TryLoadFiber，
// 返回 false 把纤维全额退回；想一次投满多个织位就循环
// 扣+投，任一轮失败退回该轮）。破损时集成方应优先走
// 修理分发（查 IsBroken）。未绑定监听时 Interact 返回
// false 无动作（本类不直接碰背包，与晾晒架同口径）。
DECLARE_DYNAMIC_MULTICAST_DELEGATE_TwoParams(FOnLDLoomInteractRequested, ALDLoom*, Loom, AActor*, Interactor);
// 投纤维成功（一个织位）：FiberCount 为本织位投的纤维数，OccupiedSlots 为投后占用织位数
DECLARE_DYNAMIC_MULTICAST_DELEGATE_FourParams(FOnLDLoomFiberLoaded, ALDLoom*, Loom, AActor*, Interactor, int32, FiberCount, int32, OccupiedSlots);
// 取布成功：TakenCount 为实际取走的布料数
DECLARE_DYNAMIC_MULTICAST_DELEGATE_ThreeParams(FOnLDLoomClothTaken, ALDLoom*, Loom, AActor*, Interactor, int32, TakenCount);
// 一匹布织成（进成品仓，或成品仓满暂留织位，见类注释）：UI/音效提示听这个，不轮询
DECLARE_DYNAMIC_MULTICAST_DELEGATE_OneParam(FOnLDLoomClothFinished, ALDLoom*, Loom);
// 暂停状态翻转（true=破损暂停织造）：HUD 小字/提示听这个，不轮询
DECLARE_DYNAMIC_MULTICAST_DELEGATE_TwoParams(FOnLDLoomPausedChanged, ALDLoom*, Loom, bool, bPaused);
// 机状态整数变化（投料/取货/一匹织成）：UI 提示听这个，织造小数进度不广播防刷屏
DECLARE_DYNAMIC_MULTICAST_DELEGATE_OneParam(FOnLDLoomStateChanged, ALDLoom*, Loom);

// ============================================================================
// 织布机（营地设施，纤维加工链；末世生存对标《明日之后》
// 纺织/布料加工玩法，只借玩法不抄素材）
// - 定位：纤维 Fiber（物品表已有，采集掉落）是散纤维，
//   直接搓绷带/缝布衣粗糙费料；织布机把散纤维织成整匹
//   布料 Cloth（新物品，由主线在物品表登记，本类只引用
//   Id 字符串），供绷带/布衣等配方改吃布（配方改用建议
//   见 Docs/Loom.md，本线不改配方）。代价是等待时间、占
//   营地一块地，不是随身秒搓。
// - 转化口径：4 Fiber -> 1 Cloth。4 个织位并行织造
//   （与晾晒架/鞣皮架同口径，投上的织位同时织），每位
//   WeaveSecondsPerCloth 360 秒（一天 20 分钟口径约
//   3/10 个昼夜：投上 16 纤维约 6 分钟收 4 匹布）。成品
//   仓上限 ReadyCapacity 12 件（= 三满机产出）；成品仓
//   满时织成的布暂留织位（剩余秒数钳 0、占位不释放），
//   取走成品后自动入仓，不溢出不吞料。
// - 天气不暂停：织造是室内手艺，普通雨/酸雨都不暂停
//   （与晾晒架/鞣皮架怕雨明确区分：那两件是露天风干，
//   织布机投上料就不用看天）。本类不查天气系统、无天气
//   依赖，雨天投料/取货/织造全部照常。
// - 破损暂停：耐久 <= BrokenHealthFraction（30%，同鞣皮
//   架/温室破损线口径）时木框松散、暂停织造（进度保留、
//   不吞料），修理回破损线以上后自动恢复（定时器每拍
//   现查耐久，集成方修理后也可调 RefreshPauseState 立即
//   对齐）。投料/取货破损时照常（先把纤维投上/把成品
//   取走不受机体状态挡）。
// - 手机架构：不开 Tick。仅机上有占用织位时跑 5 秒一拍
//   （0.2Hz）定时器，首拍随机错峰；空机停表零轮询
//   （只有成品待取也停表）。数值远距照常推进（同晾晒架
//   口径），距离裁剪只裁视觉刷新（布面显隐/颜色，玩家
//   远于 VisualCullDistance 不刷、靠近补刷、交互强刷）。
//   静默降级、不弹窗；默认均衡档新增负载可忽略。
// - 建造接线（待主线集成）：继承 ALDBuildPiece，造价
//   BuildCosts() 木板 Plank x8 + 木材 Wood x4 + 纤维
//   Fiber x4（木板做机架、原木做卷布轴/支脚、纤维做
//   经线引线，高于晾晒架 4/4、与鞣皮架 8/6 同档加工
//   设施）、耐久 180（重木机架，高于鞣皮架 160）。主线
//   在建造构件表加 Loom 行引用上述静态表、PieceClass
//   显式指本类 C++ 路径；拆除守卫查 CanDemolish（织位
//   有料或成品仓非空拒绝拆除，防拆机吞料）；ghost 实形
//   布局走 GetPlaceholderPartLayouts 共用表。
// - 占位视觉不是白膜：底座走继承的 Mesh 组件（木台板+
//   木褐染色，蓝图指定正式网格则不覆盖，也保证自建件
//   HasMesh 为真不被通用占位盒覆盖，同晾晒架口径）；
//   木框双立柱/顶梁/底梁、支脚、8 条经线竖条、梭杆
//   横杆、卷布轴布卷为引擎基础形染色拼装常驻（灰黄低
//   饱和末世色），4 面布面随织位占用显隐——占用数与
//   可见布面数一一对应，空位隐藏对应布面（织造中浅
//   米灰/织成浅布黄/破损灰褐），成品布堆随成品仓显隐。
//   正式网格不染色（拼装件恒染色，同晾晒架口径）。
// - 交互命名与主角对齐：主角 ALDPlayerCharacter::
//   Interact() 射线命中 HitBox（Visibility 通道）后调
//   本类 Interact，与晾晒架/鞣皮架同签名同口径；战斗
//   按钮常驻、物品栏布局不受影响，反馈走 Toast Normal
//   不弹窗。
// ⚠️ 未编译验证（本机无 UE 环境），数值均为骨架值待真机手玩调。
// ============================================================================
UCLASS(Blueprintable)
class LASTDAWN_API ALDLoom : public ALDBuildPiece
{
	GENERATED_BODY()
public:
	ALDLoom();
	virtual void BeginPlay() override;
	virtual void EndPlay(const EEndPlayReason::Type EndPlayReason) override;

	// 建议建造造价（主线建造表行引用防漂移）：木板做机架、
	// 原木做卷布轴与支脚、纤维做经线引线；Id 均实查物品
	// 表存在（Plank 木板 / Wood 木材 / Fiber 纤维）
	static TArray<FLDItemAmount> BuildCosts();
	// 建议耐久（与构造 MaxHealth 一致，主线建造表行用）
	static constexpr float SuggestedMaxHealth = 180.f;

	// 占位拼装布局表（底座+双支脚+双立柱+顶梁+底梁+
	// 8 条经线竖条+梭杆+布卷，Cube 缩放口径）：本体构造期
	// 与建造 ghost 实形预览共用同一张表，预览形状与实放
	// 空机一致不漂移。不含布面/成品布堆（空机无布，预览
	// 与实放一致）。静态表只建一次，ghost 换构件时读表
	// 拼池内件、不新建 Actor。
	static const TArray<FLDPreviewPartLayout>& GetPlaceholderPartLayouts();

	// 拼装件（支脚/立柱/横梁/经线/梭杆/布卷，构造期按
	// 布局表定形、BeginPlay 挂 Cube 染色；底座走继承的
	// Mesh 组件不在此数组）
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Loom")
	TArray<UStaticMeshComponent*> AssemblyParts;
	// 4 面布面（下标 = 织位号，空位隐藏；颜色随织造/织成/
	// 破损变，见 RefreshVisual）
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Loom")
	TArray<UStaticMeshComponent*> ClothPanelMeshes;
	// 成品布堆（布卷旁，成品仓非空时显示）
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Loom")
	UStaticMeshComponent* ClothPileMesh = nullptr;
	// 交互/阻挡盒：Visibility 供 Interact 射线命中、Pawn 防穿机
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Loom")
	UBoxComponent* HitBox = nullptr;

	// 存档对号标记：关卡预置填唯一值（Loom_Camp_01）；
	// 留空则 BeginPlay 按落点坐标派生（自建件口径，见存档注释）
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Loom")
	FName LoomId = NAME_None;
	// 交互距离（cm，与主角 InteractRange 350、晾晒架对齐）
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Loom",
		meta = (ClampMin = "0.0"))
	float InteractRange = 350.f;
	// 视觉刷新裁剪距离（cm）：玩家远于此不刷布面（织造照常）
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Loom",
		meta = (ClampMin = "0.0"))
	float VisualCullDistance = 6000.f;

	// 织位数（并行织造位；改此值须同步 ClothPanelMeshes
	// 构造数，构造固定建 4 面，超出部分无布面视觉但数值照常）
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Loom|Recipe",
		meta = (ClampMin = "1"))
	int32 MaxSlots = 4;
	// 每织位投纤维数（4 Fiber 织 1 Cloth，见类注释）
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Loom|Recipe",
		meta = (ClampMin = "1"))
	int32 FiberPerSlot = 4;
	// 每匹布织造秒数（360 秒约 3/10 个昼夜，见类注释）
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Loom|Recipe",
		meta = (ClampMin = "1.0"))
	float WeaveSecondsPerCloth = 360.f;
	// 成品仓容量（件）：满仓时织成布暂留织位（见类注释）
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Loom|Recipe",
		meta = (ClampMin = "1"))
	int32 ReadyCapacity = 12;
	// 织造检查间隔（秒）：默认 5 秒 = 0.2Hz，手机低频口径
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Loom|Recipe",
		meta = (ClampMin = "1.0"))
	float CheckIntervalSeconds = 5.f;
	// 破损阈值（耐久比例）：<= 本值暂停织造、交互走修理
	// 分发（同鞣皮架/温室 0.3 破损线口径）
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Loom",
		meta = (ClampMin = "0.0", ClampMax = "1.0"))
	float BrokenHealthFraction = 0.3f;
	// 投料/产出物品 Id（Fiber 物品表已有；Cloth 为新物品，
	// 由主线在物品表登记，本类只引用 Id 字符串）
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Loom|Recipe")
	FName FiberItemId = TEXT("Fiber");
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Loom|Recipe")
	FName ClothItemId = TEXT("Cloth");

	UPROPERTY(BlueprintAssignable, Category = "Loom")
	FOnLDLoomInteractRequested OnLoomInteractRequested;
	UPROPERTY(BlueprintAssignable, Category = "Loom")
	FOnLDLoomFiberLoaded OnFiberLoaded;
	UPROPERTY(BlueprintAssignable, Category = "Loom")
	FOnLDLoomClothTaken OnClothTaken;
	UPROPERTY(BlueprintAssignable, Category = "Loom")
	FOnLDLoomClothFinished OnClothFinished;
	UPROPERTY(BlueprintAssignable, Category = "Loom")
	FOnLDLoomPausedChanged OnPausedChanged;
	UPROPERTY(BlueprintAssignable, Category = "Loom")
	FOnLDLoomStateChanged OnLoomStateChanged;

	// 统一交互入口（主角 Interact 射线命中本机时调用，与
	// 晾晒架同签名；Interactor 传空按玩家 Pawn 算距离）。
	// 距离内且有监听时广播 OnLoomInteractRequested 返回
	// true（集成方按修理/取布/投纤维优先级分发，见委托
	// 注释）；超距/无监听返回 false 无动作，状态看
	// GetStatusText。
	UFUNCTION(BlueprintCallable, Category = "Loom|Interact")
	bool Interact(AActor* Interactor);
	// HUD 状态行（中文，与集成方分发优先级一致：破损修理 >
	// 取布 > 投纤维 > 织造中；雨天不暂停故无雨天文案）；
	// 文案暂为中文直写，未接本地化表
	UFUNCTION(BlueprintPure, Category = "Loom|Interact")
	FText GetStatusText() const;
	// HUD 交互提示（与 GetStatusText 同文案，方便主角按
	// 既有建造件 GetInteractPrompt 命名统一调用）
	UFUNCTION(BlueprintPure, Category = "Loom|Interact")
	FText GetInteractPrompt() const { return GetStatusText(); }

	// 投纤维（一个织位）：有空织位时投上 FiberPerSlot
	// 纤维并启动定时器返回 true；满机返回 false 不改状态。
	// 本函数不扣背包，集成方先查纤维数 >= FiberPerSlot、
	// 扣包后调用，调用失败把 FiberPerSlot 纤维全额退回
	// 背包（同晾晒架 TryLoadItem 口径）。雨天/破损可投
	// （投上等修好，雨天织造照常）。成功投料标脏合并
	// 自动存。
	UFUNCTION(BlueprintCallable, Category = "Loom")
	bool TryLoadFiber(AActor* Interactor);
	// 取布：实际取走 min(成品仓, MaxUnits) 件布料并从仓内
	// 扣除，返回取走件数（仓空/MaxUnits<=0 返回 0，满包
	// 时集成方传 CapacityFor 结果 0 即不吞货、剩余留机）。
	// 本函数不入包，集成方拿到返回值后
	// AddItem(ClothItemId, 返回值)；万一入包仍有剩余，
	// 把剩余经 AddReadyCloth 退回成品仓。取货后自动把
	// 暂留织位的织成布入仓。成功取走标脏。
	UFUNCTION(BlueprintCallable, Category = "Loom")
	int32 TryTakeCloth(int32 MaxUnits, AActor* Interactor);
	// 往成品仓加货（入包剩余退回/调试注货）：钳到成品仓
	// 容量，返回实际加入件数
	UFUNCTION(BlueprintCallable, Category = "Loom")
	int32 AddReadyCloth(int32 Units);
	// 快进模拟若干真实秒（按检查间隔分步）：离线结算/调试/
	// 自动化验证用。bIgnoreBroken=false 时按当前破损状态
	// 暂停（与定时器口径一致）；true 时假定机体完好推进。
	// 雨天从不暂停，故无天气参数（与晾晒架区分）。
	UFUNCTION(BlueprintCallable, Category = "Loom")
	void SimulateSeconds(float Seconds, bool bIgnoreBroken = false);
	// 立即重查暂停状态（破损现查）并刷视觉：集成方修理/
	// 造成耐久变化后调用可即时恢复/暂停，不必等下一拍；
	// 不调也行，定时器每拍现查。返回当前是否暂停。
	UFUNCTION(BlueprintCallable, Category = "Loom")
	bool RefreshPauseState();

	UFUNCTION(BlueprintPure, Category = "Loom")
	int32 GetOccupiedSlots() const;
	// 还能再投几个织位（集成方投料前判定/提示用）
	UFUNCTION(BlueprintPure, Category = "Loom")
	int32 GetFreeSlots() const;
	// 成品仓布料件数
	UFUNCTION(BlueprintPure, Category = "Loom")
	int32 GetReadyClothCount() const { return ReadyClothCount; }
	// 某织位剩余秒数（空位/越界返回 -1，0 = 织成暂留织位）
	UFUNCTION(BlueprintPure, Category = "Loom")
	float GetSlotRemainingSeconds(int32 SlotIndex) const;
	// 某织位织造进度 0..1（空位/越界返回 0）
	UFUNCTION(BlueprintPure, Category = "Loom")
	float GetSlotProgress01(int32 SlotIndex) const;
	// 机体是否破损（耐久 <= 破损线；现查耐久，修理后即恢复）
	UFUNCTION(BlueprintPure, Category = "Loom")
	bool IsBroken() const;
	// 是否暂停织造（仅破损一种暂停源，雨天不暂停）
	UFUNCTION(BlueprintPure, Category = "Loom")
	bool IsPaused() const { return IsBroken(); }
	// 拆除守卫：织位与成品仓皆空才可拆（建造组件
	// CanDemolishPiece 查，非空拒绝拆除防吞料吞货）
	UFUNCTION(BlueprintPure, Category = "Loom")
	bool CanDemolish() const
	{
		return GetOccupiedSlots() <= 0 && ReadyClothCount <= 0;
	}
	// 拆除被拒原因（建造组件 CanDemolishPiece 转文案，
	// 同熏肉架 GetDemolishBlockReason 口径；可拆时为空）
	FString GetDemolishBlockReason() const
	{
		if (GetOccupiedSlots() > 0)
		{
			return FString::Printf(
				TEXT("织布机上还有 %d 个织位在织，先等织成取走再拆"),
				GetOccupiedSlots());
		}
		if (ReadyClothCount > 0)
		{
			return FString::Printf(
				TEXT("织布机成品仓还有布料 x%d，先取走再拆"),
				ReadyClothCount);
		}
		return FString();
	}

	// 存档导出/导入（结构与 v42 接入说明见 FLDLoomSaveData
	// 注释）。ImportState 不广播投料/取货/状态事件，只恢复
	// 织位/成品/耐久+重启定时器+刷视觉；LoomId 以本机
	// 配置/派生为准不被存档覆盖，Location/Rotation 不
	// 传送（只校验落点偏差、超一格记日志，落点以建造
	// 重生/关卡为准）。须在 BeginPlay 之后调用（占位视觉
	// 在 BeginPlay 落地）。
	FLDLoomSaveData ExportState() const;
	void ImportState(const FLDLoomSaveData& Data);

private:
	// 单个织位运行态：bOccupied=false 为空位；占用时
	// RemainingSeconds 0 = 已织成暂留织位（成品仓满），
	// >0 = 织造剩余秒数。不另设织成标志防两处状态漂移。
	struct FLDLoomSlotState
	{
		bool bOccupied = false;
		float RemainingSeconds = 0.f;
	};

	// 把织成暂留织位的布尽量入成品仓（取货/每拍调用）；
	// 入仓成功的织位清空。返回入仓件数
	int32 CollectFinishedToReady();
	// 刷新暂停缓存（破损现查），状态翻转时按 bBroadcast
	// 广播 OnPausedChanged。返回当前是否暂停
	bool RefreshPausedCache(bool bBroadcast);

	// 织造定时器一拍：刷新暂停状态、推进 StepWeaving 并按
	// 距离裁剪刷视觉；织位投空后停表（零轮询）
	void WeavingCheck();
	// 推进 DeltaSeconds 的织造（定时器与 SimulateSeconds
	// 共用，保证两条路径口径一致）：bPaused 时只尝试入仓
	// 暂留布、不减剩余秒数；织成广播不标脏（见存档注释）
	void StepWeaving(float DeltaSeconds, bool bPaused);
	// 按占用织位启停 5 秒定时器（无占用零轮询；破损暂停
	// 期间保持跑表查修理恢复）
	void RefreshTimer();
	// 占位拼装落地：未指定正式网格的组件挂引擎 Cube 并染色
	//（BeginPlay 一次；底座 Mesh 正式网格不动）
	void EnsurePlaceholderVisuals();
	// 按织位/成品仓/破损状态刷布面显隐颜色+成品布堆显隐
	//（交互/存取/近距定时器调用）
	void RefreshVisual();
	// 占位色写入（动态材质实例 Color/BaseColor/Tint 同名
	// 参数，与晾晒架占位色同口径；无 MID 时静默）
	void ApplyPlaceholderTint(UMaterialInstanceDynamic*& Mid,
		UStaticMeshComponent* MeshComp, const FLinearColor& Color);

	TArray<FLDLoomSlotState> Slots;
	int32 ReadyClothCount = 0;
	// 暂停状态缓存（= 破损），翻转判定用
	bool bPausedCached = false;
	// 占位动态材质（仅占位件创建；UPROPERTY 防 GC）。拼装件
	// 数组与布局表同序对应（底座 Mesh 单独一份）
	UPROPERTY(Transient)
	UMaterialInstanceDynamic* BaseTintMaterial = nullptr;
	UPROPERTY(Transient)
	UMaterialInstanceDynamic* PileTintMaterial = nullptr;
	UPROPERTY(Transient)
	TArray<UMaterialInstanceDynamic*> AssemblyTintMaterials;
	UPROPERTY(Transient)
	TArray<UMaterialInstanceDynamic*> PanelTintMaterials;

	FTimerHandle WeavingTimer;
};

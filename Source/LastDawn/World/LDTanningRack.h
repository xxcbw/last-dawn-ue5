#pragma once
#include "CoreMinimal.h"
#include "LDBuildPiece.h" // FLDPreviewPartLayout（占位拼装/ghost 共用布局表）
#include "Systems/LDItemTypes.h" // FLDItemAmount（建造造价）
#include "TimerManager.h"
#include "LDTanningRack.generated.h"

class UBoxComponent;
class UStaticMeshComponent;
class UMaterialInstanceDynamic;
class ALDWeatherSystem;
class ALDTanningRack;

// 鞣皮架存档（纯数据，无 UObject 引用，与晾晒架
// FLDDryingRackSaveData / 蜂箱 FLDBeehiveSaveData 同口径）。
// ⚠️ 尚未接入存档：主线集成时在 FLDWorldSaveData 加
// TArray<FLDTanningRackSave> 并按当期口径决定是否升版，
// ULDSaveSubsystem 收集侧全图按 RackId 去重 ExportSave、
// 恢复侧仅当存档版本含本数组且非空才按 RackId 对号
// ApplySave（旧档整段跳过、架保持关卡初始空架，不拿默认
// 值覆盖活状态），恢复在建造组件 ImportFromSave 之后
// （自建架按建造记录同坐标重生、派生同一 RackId）。
// 空架同样入档防预置架初始内容读档刷回。
// Location/Rotation/Health 与建造记录重叠仍登记：关卡
// 预置架无建造记录靠它恢复耐久（ApplySave 不传送、只钳
// Health，同晾晒架口径）；自建架同刻导出一致。
// RackId 唯一标记：关卡预置填 TanningRack_Camp_01；玩家
// 自建件 BeginPlay 按落点派生 TanningRack_Built_<X>_<Y>
// （同晾晒架口径，同落点叠放撞 Id 只捕获第一台）。
// SlotRemainingSeconds 长度应 = MaxSlots：-1 = 空位，
// 0 = 已鞣成但成品仓满暂留架位，>0 = 鞣制剩余秒数
// （ApplySave 按当前架位数钳、脏值钳到合法范围）。
// 鞣制进度推进不标脏（5 秒一拍，标脏会让自动存周期写盘，
// 同晾晒架口径），靠下一次存档捕获当刻值；投料/取货动了
// 背包、由各自路径标脏。离线鞣制不结算：存剩余秒数本身，
// 读档后从原值继续（同晾晒架/蜂箱口径）。
USTRUCT(BlueprintType)
struct LASTDAWN_API FLDTanningRackSave
{
	GENERATED_BODY()
	UPROPERTY() FName RackId = NAME_None;
	UPROPERTY() FVector Location = FVector::ZeroVector;
	UPROPERTY() FRotator Rotation = FRotator::ZeroRotator;
	// -1 = 未记录（ApplySave 不覆盖当前耐久）
	UPROPERTY() float Health = -1.f;
	// 各架位剩余秒数（-1 空位 / 0 鞣成暂留 / >0 鞣制中）
	UPROPERTY() TArray<float> SlotRemainingSeconds;
	// 成品仓皮革待取件数
	UPROPERTY() int32 ReadyLeatherCount = 0;
};

// 交互请求：玩家在距离内交互时广播，集成方（主角交互
// 分发）按状态分发单一交互键：有成品先取货（查背包
// CapacityFor(LeatherItemId) 再回调 TakeLeather，满包传
// 0 件、剩余留架不吞）；其余投料（背包有兽皮时按
// min(背包兽皮数, GetFreeSlots()) 扣包后回调 AddHide，
// 实际加入少于扣除数时把差额退回背包）。破损时集成方
// 应优先走修理分发（查 IsBroken）。未绑定监听时 Interact
// 返回 false 无动作（本类不直接碰背包，与晾晒架同口径）。
DECLARE_DYNAMIC_MULTICAST_DELEGATE_TwoParams(FOnLDTanningInteractRequested, ALDTanningRack*, Rack, AActor*, Interactor);
// 投料成功：AddedCount 为实际挂上架的兽皮数，OccupiedSlots 为投后占用架位数
DECLARE_DYNAMIC_MULTICAST_DELEGATE_FourParams(FOnLDTanningHideAdded, ALDTanningRack*, Rack, AActor*, Interactor, int32, AddedCount, int32, OccupiedSlots);
// 取货成功：TakenCount 为实际取走的皮革数
DECLARE_DYNAMIC_MULTICAST_DELEGATE_ThreeParams(FOnLDTanningLeatherTaken, ALDTanningRack*, Rack, AActor*, Interactor, int32, TakenCount);
// 一张皮鞣成（进成品仓，或成品仓满暂留架位，见类注释）：UI/音效提示听这个，不轮询
DECLARE_DYNAMIC_MULTICAST_DELEGATE_OneParam(FOnLDTanningLeatherFinished, ALDTanningRack*, Rack);
// 暂停状态翻转（true=雨天/酸雨或破损暂停鞣制）：HUD 小字/提示听这个，不轮询
DECLARE_DYNAMIC_MULTICAST_DELEGATE_TwoParams(FOnLDTanningPausedChanged, ALDTanningRack*, Rack, bool, bPaused);
// 架状态整数变化（投料/取货/一张鞣成）：UI 提示听这个，鞣制小数进度不广播防刷屏
DECLARE_DYNAMIC_MULTICAST_DELEGATE_OneParam(FOnLDTanningStateChanged, ALDTanningRack*, Rack);

// ============================================================================
// 鞣皮架（营地设施，狩猎产出加工链；末世生存对标《明日
// 之后》皮革加工玩法，只借玩法不抄素材）
// - 定位：兽皮 Hide（物品表已有，狩猎掉落）是生皮，直接
//   缝护甲粗糙易烂；鞣皮架把生皮鞣成耐用的皮革 Leather
//   （新物品，由主线在物品表登记，本类只引用 Id 字符串），
//   供中后期护甲/鞍袋/绑带等配方使用（配方改用建议见
//   Docs/TanningRack.md）。代价是等待时间与怕雨、占营地
//   一块地，不是随身秒搓。
// - 转化口径：Hide -> Leather，1:1 不增不减。6 个架位
//   并行鞣制（与晾晒架同口径，挂上去的皮张同时鞣），
//   每张 TanSecondsPerHide 900 秒（一天 20 分钟口径约
//   3/4 个昼夜：早上挂、入夜前后收；满架 6 张并行约
//   15 分钟全成）。成品仓上限 ReadyCapacity 12 件
//   （= 两满架产出）；成品仓满时鞣成的皮暂留架位（剩余
//   秒数钳 0、占位不释放），取走成品后自动入仓，不溢出
//   不吞料。
// - 天气暂停：普通雨（ALDWeatherSystem::CurrentWeather
//   == Rain）或酸雨进行中（主角 ULDAcidRainComponent::
//   IsAcidRaining，酸雨未必伴随普通雨故两处都查）暂停
//   全部架位进度，进度保留、不吞料、雨停自动继续；
//   投料/取货雨天照常。关卡无天气系统时按无雨处理照常
//   鞣（不因缺天气单例把设施锁死，同晾晒架口径）。
//   沙尘暴/雾不暂停（数值上不另加速，骨架口径）。
// - 破损暂停：耐久 <= BrokenHealthFraction（30%，同温室/
//   气象站破损线口径）时架体破损、暂停鞣制（进度保留、
//   不吞料），修理回破损线以上后自动恢复（定时器每拍
//   现查耐久，集成方修理后也可调 RefreshPauseState 立即
//   对齐）。投料/取货破损时照常（先把皮挂上/把成品取走
//   不受架体状态挡）。
// - 手机架构：不开 Tick。仅架上有占用架位时跑 5 秒一拍
//   （0.2Hz）定时器，首拍随机错峰；空架停表零轮询
//   （只有成品待取也停表）。数值远距照常推进（同晾晒架
//   口径），距离裁剪只裁视觉刷新（皮张显隐/颜色，玩家
//   远于 VisualCullDistance 不刷、靠近补刷、交互强刷）。
//   静默降级、不弹窗；默认均衡档新增负载可忽略。
// - 建造接线（待主线集成）：继承 ALDBuildPiece，造价
//   BuildCosts() 木板 Plank x8 + 纤维 Fiber x6（重木架
//   + 鞣制槽 + 绑皮绳，高于晾晒架 4/4、蜂箱 6/4，加工
//   设施定位）、耐久 160（重木架，与发酵桶同档）。主线
//   在建造构件表加 TanningRack 行引用上述静态表、
//   PieceClass 显式指本类 C++ 路径；拆除守卫查
//   CanDemolish（架上有皮或成品仓非空拒绝拆除，防拆架
//   吞料）；ghost 实形布局走 GetPlaceholderPartLayouts
//   共用表。
// - 占位视觉不是白膜：底座走继承的 Mesh 组件（木台板+
//   木褐染色，蓝图指定正式网格则不覆盖，也保证自建件
//   HasMesh 为真不被通用占位盒覆盖，同晾晒架口径）；
//   双立柱、横杆、底撑、支脚、鞣制槽为引擎基础形染色
//   拼装常驻（灰黄低饱和末世色），6 张皮张（棕褐色扁盒）
//   随架位占用显隐——占用数与可见皮张数一一对应，空位
//   隐藏对应皮张（鞣制中深棕褐/鞣成浅 tan/雨天湿灰/
//   破损灰褐），成品皮革堆随成品仓显隐。正式网格不染色
//   （拼装件恒染色，同晾晒架口径）。
// - 交互命名与主角对齐：主角 ALDPlayerCharacter::
//   Interact() 射线命中 HitBox（Visibility 通道）后调
//   本类 Interact，与晾晒架/蜂箱同签名同口径；战斗按钮
//   常驻、物品栏布局不受影响，反馈走 Toast Normal 不弹窗。
// ⚠️ 未编译验证（本机无 UE 环境），数值均为骨架值待真机手玩调。
// ============================================================================
UCLASS(Blueprintable)
class LASTDAWN_API ALDTanningRack : public ALDBuildPiece
{
	GENERATED_BODY()
public:
	ALDTanningRack();
	virtual void BeginPlay() override;
	virtual void EndPlay(const EEndPlayReason::Type EndPlayReason) override;

	// 建议建造造价（主线建造表行引用防漂移）：木板做重木架
	// 与鞣制槽、纤维做绑皮绳；Id 均实查物品表存在
	static TArray<FLDItemAmount> BuildCosts();
	// 建议耐久（与构造 MaxHealth 一致，主线建造表行用）
	static constexpr float SuggestedMaxHealth = 160.f;

	// 占位拼装布局表（底座+双支脚+双立柱+横杆+底撑+
	// 鞣制槽，Cube 缩放口径）：本体构造期与建造 ghost 实形
	// 预览共用同一张表，预览形状与实放空架一致不漂移。
	// 不含皮张/成品堆（空架无皮，预览与实放一致）。静态表
	// 只建一次，ghost 换构件时读表拼池内件、不新建 Actor。
	static const TArray<FLDPreviewPartLayout>& GetPlaceholderPartLayouts();

	// 拼装件（支脚/立柱/横杆/底撑/鞣制槽，构造期按布局表
	// 定形、BeginPlay 挂 Cube 染色；底座走继承的 Mesh
	// 组件不在此数组）
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "TanningRack")
	TArray<UStaticMeshComponent*> AssemblyParts;
	// 6 张挂皮（下标 = 架位号，空位隐藏；颜色随鞣制/鞣成/
	// 雨天/破损变，见 RefreshVisual）
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "TanningRack")
	TArray<UStaticMeshComponent*> HideMeshes;
	// 成品皮革堆（鞣制槽旁，成品仓非空时显示）
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "TanningRack")
	UStaticMeshComponent* LeatherPileMesh = nullptr;
	// 交互/阻挡盒：Visibility 供 Interact 射线命中、Pawn 防穿架
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "TanningRack")
	UBoxComponent* HitBox = nullptr;

	// 存档对号标记：关卡预置填唯一值（TanningRack_Camp_01）；
	// 留空则 BeginPlay 按落点坐标派生（自建件口径，见存档注释）
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "TanningRack")
	FName RackId = NAME_None;
	// 交互距离（cm，与主角 InteractRange 350、晾晒架对齐）
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "TanningRack",
		meta = (ClampMin = "0.0"))
	float InteractRange = 350.f;
	// 视觉刷新裁剪距离（cm）：玩家远于此不刷皮张（鞣制照常）
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "TanningRack",
		meta = (ClampMin = "0.0"))
	float VisualCullDistance = 6000.f;

	// 架位数（并行鞣制位；改此值须同步 HideMeshes 构造数，
	// 构造固定建 6 张，超出部分无皮张视觉但数值照常）
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "TanningRack|Recipe",
		meta = (ClampMin = "1"))
	int32 MaxSlots = 6;
	// 每张兽皮鞣制秒数（900 秒约 3/4 个昼夜，见类注释）
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "TanningRack|Recipe",
		meta = (ClampMin = "1.0"))
	float TanSecondsPerHide = 900.f;
	// 成品仓容量（件）：满仓时鞣成皮暂留架位（见类注释）
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "TanningRack|Recipe",
		meta = (ClampMin = "1"))
	int32 ReadyCapacity = 12;
	// 鞣制检查间隔（秒）：默认 5 秒 = 0.2Hz，手机低频口径
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "TanningRack|Recipe",
		meta = (ClampMin = "1.0"))
	float CheckIntervalSeconds = 5.f;
	// 破损阈值（耐久比例）：<= 本值暂停鞣制、交互走修理
	// 分发（同温室/气象站 0.3 破损线口径）
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "TanningRack",
		meta = (ClampMin = "0.0", ClampMax = "1.0"))
	float BrokenHealthFraction = 0.3f;
	// 投料/产出物品 Id（Hide 物品表已有；Leather 为新物品，
	// 由主线在物品表登记，本类只引用 Id 字符串）
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "TanningRack|Recipe")
	FName HideItemId = TEXT("Hide");
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "TanningRack|Recipe")
	FName LeatherItemId = TEXT("Leather");

	UPROPERTY(BlueprintAssignable, Category = "TanningRack")
	FOnLDTanningInteractRequested OnTanningInteractRequested;
	UPROPERTY(BlueprintAssignable, Category = "TanningRack")
	FOnLDTanningHideAdded OnHideAdded;
	UPROPERTY(BlueprintAssignable, Category = "TanningRack")
	FOnLDTanningLeatherTaken OnLeatherTaken;
	UPROPERTY(BlueprintAssignable, Category = "TanningRack")
	FOnLDTanningLeatherFinished OnLeatherFinished;
	UPROPERTY(BlueprintAssignable, Category = "TanningRack")
	FOnLDTanningPausedChanged OnPausedChanged;
	UPROPERTY(BlueprintAssignable, Category = "TanningRack")
	FOnLDTanningStateChanged OnTanningStateChanged;

	// 统一交互入口（主角 Interact 射线命中本架时调用，与
	// 晾晒架同签名；Interactor 传空按玩家 Pawn 算距离）。
	// 距离内且有监听时广播 OnTanningInteractRequested 返回
	// true（集成方按修理/取货/投料优先级分发，见委托注释）；
	// 超距/无监听返回 false 无动作，状态看 GetStatusText。
	UFUNCTION(BlueprintCallable, Category = "TanningRack|Interact")
	bool Interact(AActor* Interactor);
	// HUD 状态行（中文，与集成方分发优先级一致：破损修理 >
	// 取货 > 雨天暂停 > 投料 > 鞣制中）；文案暂为中文直写，
	// 未接本地化表
	UFUNCTION(BlueprintPure, Category = "TanningRack|Interact")
	FText GetStatusText() const;
	// HUD 交互提示（与 GetStatusText 同文案，方便主角按
	// 既有建造件 GetInteractPrompt 命名统一调用）
	UFUNCTION(BlueprintPure, Category = "TanningRack|Interact")
	FText GetInteractPrompt() const { return GetStatusText(); }

	// 投料：把至多 Count 张兽皮挂上空架位并启动定时器，
	// 返回实际加入数（满架/Count<=0 返回 0 不改状态）。
	// 本函数不扣背包，集成方先查兽皮数、扣包后调用，
	// 实际加入少于扣除数时把差额退回背包。雨天/破损可投
	// （挂上等雨停/修好）。成功投料标脏合并自动存。
	UFUNCTION(BlueprintCallable, Category = "TanningRack")
	int32 AddHide(int32 Count, AActor* Interactor = nullptr);
	// 取货：实际取走 min(成品仓, Count) 件皮革并从仓内
	// 扣除，返回实际取出数（仓空/Count<=0 返回 0，满包时
	// 集成方传 CapacityFor 结果 0 即不吞货、剩余留架）。
	// 本函数不入包，集成方拿到返回值后 AddItem(Leather,
	// 返回值)；万一入包仍有剩余，把剩余经 AddReadyLeather
	// 退回成品仓。取货后自动把暂留架位的鞣成皮入仓。
	// 成功取走标脏。
	UFUNCTION(BlueprintCallable, Category = "TanningRack")
	int32 TakeLeather(int32 Count, AActor* Interactor = nullptr);
	// 往成品仓加货（入包剩余退回/调试注货）：钳到成品仓
	// 容量，返回实际加入件数
	UFUNCTION(BlueprintCallable, Category = "TanningRack")
	int32 AddReadyLeather(int32 Units);
	// 快进模拟若干真实秒（按检查间隔分步）：离线结算/调试/
	// 自动化验证用。bIgnorePauses=false 时按当前雨天/破损
	// 状态暂停（与定时器口径一致）；true 时假定晴天完好推进。
	UFUNCTION(BlueprintCallable, Category = "TanningRack")
	void SimulateSeconds(float Seconds, bool bIgnorePauses = false);
	// 立即重查暂停状态（天气+破损）并刷视觉：集成方修理/
	// 造成耐久变化后调用可即时恢复/暂停，不必等下一拍；
	// 不调也行，定时器每拍现查。返回当前是否暂停。
	UFUNCTION(BlueprintCallable, Category = "TanningRack")
	bool RefreshPauseState();

	UFUNCTION(BlueprintPure, Category = "TanningRack")
	int32 GetOccupiedSlots() const;
	// 还能再挂几张（集成方投料前判定/提示用）
	UFUNCTION(BlueprintPure, Category = "TanningRack")
	int32 GetFreeSlots() const;
	// 成品仓皮革件数
	UFUNCTION(BlueprintPure, Category = "TanningRack")
	int32 GetReadyLeatherCount() const { return ReadyLeatherCount; }
	// 某架位剩余秒数（空位/越界返回 -1，0 = 鞣成暂留架位）
	UFUNCTION(BlueprintPure, Category = "TanningRack")
	float GetSlotRemainingSeconds(int32 SlotIndex) const;
	// 某架位鞣制进度 0..1（空位/越界返回 0）
	UFUNCTION(BlueprintPure, Category = "TanningRack")
	float GetSlotProgress01(int32 SlotIndex) const;
	// 架体是否破损（耐久 <= 破损线；现查耐久，修理后即恢复）
	UFUNCTION(BlueprintPure, Category = "TanningRack")
	bool IsBroken() const;
	// 是否正被雨天/酸雨暂停（缓存值，定时器/交互/投料时刷新）
	UFUNCTION(BlueprintPure, Category = "TanningRack")
	bool IsWeatherPaused() const { return bWeatherPaused; }
	// 是否暂停鞣制（雨天/酸雨或破损任一成立）
	UFUNCTION(BlueprintPure, Category = "TanningRack")
	bool IsPaused() const { return bWeatherPaused || IsBroken(); }
	// 拆除守卫：架位与成品仓皆空才可拆（建造组件
	// CanDemolishPiece 查，非空拒绝拆除防吞料吞货）
	UFUNCTION(BlueprintPure, Category = "TanningRack")
	bool CanDemolish() const
	{
		return GetOccupiedSlots() <= 0 && ReadyLeatherCount <= 0;
	}

	// 存档导出/导入（结构与未接入说明见 FLDTanningRackSave
	// 注释）。ApplySave 不广播投料/取货/状态事件，只恢复
	// 架位/成品/耐久+重启定时器+刷视觉；RackId 以本架
	// 配置/派生为准不被存档覆盖，Location/Rotation 不传送
	// （落点以建造重生/关卡为准）。须在 BeginPlay 之后调用
	// （占位视觉在 BeginPlay 落地）。
	FLDTanningRackSave ExportSave() const;
	void ApplySave(const FLDTanningRackSave& Data);

private:
	// 单个架位运行态：bOccupied=false 为空位；占用时
	// RemainingSeconds 0 = 已鞣成暂留架位（成品仓满），
	// >0 = 鞣制剩余秒数。不另设鞣成标志防两处状态漂移。
	struct FLDTanningSlotState
	{
		bool bOccupied = false;
		float RemainingSeconds = 0.f;
	};

	// 把鞣成暂留架位的皮尽量入成品仓（取货/每拍调用）；
	// 入仓成功的架位清空。返回入仓件数
	int32 CollectFinishedToReady();
	// 现查雨天/酸雨暂停（查天气系统 + 主角酸雨组件），
	// 不改缓存不广播
	bool QueryWeatherPaused();
	// 刷新暂停缓存（雨天缓存 + 破损现查），合并暂停状态
	// 翻转时按 bBroadcast 广播 OnPausedChanged。返回当前
	// 是否暂停
	bool RefreshPausedCache(bool bBroadcast);
	// 解析关卡天气系统（弱引用缓存，同晾晒架口径；找不到
	// 返回 nullptr 按无雨处理，见类注释）
	ALDWeatherSystem* ResolveWeather();

	// 鞣制定时器一拍：刷新暂停状态、推进 StepTanning 并按
	// 距离裁剪刷视觉；架位挂空后停表（零轮询）
	void TanningCheck();
	// 推进 DeltaSeconds 的鞣制（定时器与 SimulateSeconds
	// 共用，保证两条路径口径一致）：bPaused 时只尝试入仓
	// 暂留皮、不减剩余秒数；鞣成广播不标脏（见存档注释）
	void StepTanning(float DeltaSeconds, bool bPaused);
	// 按占用架位启停 5 秒定时器（无占用零轮询；暂停期间
	// 保持跑表查雨停/修理恢复）
	void RefreshTimer();
	// 占位拼装落地：未指定正式网格的组件挂引擎 Cube 并染色
	//（BeginPlay 一次；底座 Mesh 正式网格不动）
	void EnsurePlaceholderVisuals();
	// 按架位/成品仓/暂停状态刷皮张显隐颜色+成品堆显隐
	//（交互/存取/近距定时器调用）
	void RefreshVisual();
	// 占位色写入（动态材质实例 Color/BaseColor/Tint 同名
	// 参数，与晾晒架占位色同口径；无 MID 时静默）
	void ApplyPlaceholderTint(UMaterialInstanceDynamic*& Mid,
		UStaticMeshComponent* MeshComp, const FLinearColor& Color);

	TArray<FLDTanningSlotState> Slots;
	int32 ReadyLeatherCount = 0;
	bool bWeatherPaused = false;
	// 合并暂停状态缓存（雨天或破损），翻转判定用
	bool bPausedCached = false;
	// 天气系统弱引用缓存（关卡单例，只在失效时全图找一次）
	TWeakObjectPtr<ALDWeatherSystem> Weather;
	// 占位动态材质（仅占位件创建；UPROPERTY 防 GC）。拼装件
	// 数组与布局表同序对应（底座 Mesh 单独一份）
	UPROPERTY(Transient)
	UMaterialInstanceDynamic* BaseTintMaterial = nullptr;
	UPROPERTY(Transient)
	UMaterialInstanceDynamic* PileTintMaterial = nullptr;
	UPROPERTY(Transient)
	TArray<UMaterialInstanceDynamic*> AssemblyTintMaterials;
	UPROPERTY(Transient)
	TArray<UMaterialInstanceDynamic*> HideTintMaterials;

	FTimerHandle TanningTimer;
};

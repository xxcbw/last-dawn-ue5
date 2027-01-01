#pragma once
#include "CoreMinimal.h"
#include "LDBuildPiece.h"
#include "Systems/LDItemTypes.h"
#include "LDStorageChest.generated.h"

class UBoxComponent;
class UDataTable;
class UStaticMeshComponent;
class UStaticMesh;
class UMaterialInstanceDynamic;
class ULDInventoryComponent;
class ULDFoodSpoilageComponent;
class ALDStorageChest;

// 储物箱存档（纯数据，无 UObject 引用，与 Systems/
// LDSystemSaveData.h 各结构同口径）。【已集成：存档 v12】
// FLDWorldSaveData.StorageChests 已落地，ULDSaveSubsystem
// 存档时全图收集（口径同 RainCollectors：按 ChestId 去重、
// 只捕获第一台，空箱同样入档防初始内容刷回）、读档在建造
// 重生后按 ChestId 对号 ImportState，CurrentSaveVersion 已
// 升 v12 并写 v11->v12 迁移注释（旧档无此数组反序列化为
// 空、箱子保持关卡初始内容 InitialContents）。
// ChestId 是唯一标记：关卡预置填 Chest_Camp_01（建议摆晨光营地
// 工作台旁，见类注释）；玩家自建件（建造构件 StorageBox）关卡
// 里没填 Id，BeginPlay 按落点坐标派生
// StorageChest_Built_<X>_<Y>（读档时建造系统按 BuildingData 同
// 坐标重生、派生出同一 Id 对号恢复内容；同落点叠放两台会撞
// Id，存档只捕获第一台，与收集器/陷阱同已知局限）。
// Slots 直接复用 FLDItemStack（含单件耐久字段）：带耐久护甲存
// 箱/取回不重置耐久，格子语义与背包完全一致（见类注释）。
USTRUCT(BlueprintType)
struct LASTDAWN_API FLDStorageChestSaveData
{
	GENERATED_BODY()
	UPROPERTY() FName ChestId = NAME_None;
	// 全部格子（含空格，长度 = 存档当刻 SlotCount；读档时按当前
	// SlotCount 对齐，见 ImportState）
	UPROPERTY() TArray<FLDItemStack> Slots;
};

// 开箱请求：玩家交互且在距离内时广播，集成方（主角 Interact
// 分支先绑本委托、HUD 打开储物面板）收到后用 GetSlots 渲染箱
// 格、点格调 TransferToChest/TransferToBackpack、关面板时调
// CloseChest 合盖。未绑定监听时 Interact 返回 false 无动作
// （本类不直接碰 HUD/背包 UI，与 LDRainCollector 同口径）。
DECLARE_DYNAMIC_MULTICAST_DELEGATE_TwoParams(FOnLDChestOpenRequested, ALDStorageChest*, Chest, AActor*, Interactor);
// 箱内物品变化（存入/取出/AddItem/读档恢复后）：储物面板听这个
// 事件驱动回刷，不轮询；背包侧变化走背包自己的
// OnInventoryChanged，面板两个都绑。
DECLARE_DYNAMIC_MULTICAST_DELEGATE_OneParam(FOnLDChestContentsChanged, ALDStorageChest*, Chest);
// 箱子被 Destroy 且箱内非空时广播内容快照（拆除/被打塌/读档
// RebuildActors 重建都会走到，EndPlayReason 同为 Destroyed，
// 本类分不清是哪一种）：监听方【不可无条件把内容返还玩家】——
// 读档重建时旧箱销毁、新箱随后 ImportState 恢复同一批内容，
// 无条件返还会复制物品。正确口径：拆除入口先查 CanDemolish
// （非空拒绝拆除，或先 TakeAllContents 返还再拆）；本委托只作
// 观测/日志与集成方自带上下文判断时的兜底。未绑定时内容随箱
// 消失并打 Warning 日志（不静默吞物，见 EndPlay）。
DECLARE_DYNAMIC_MULTICAST_DELEGATE_TwoParams(FOnLDChestDestroyedWithContents, ALDStorageChest*, Chest, TArray<FLDItemStack>, Contents);

// ============================================================================
// 营地储物箱（营地设施，末世生存对标《明日之后》储物箱，只借
// 玩法不抄素材）：24 格独立仓储，与背包按格互转，解决负重/格数
// 上限下囤建材与备用护甲无处放的问题。
// - 格子语义与背包完全一致（复用 FLDItemStack + LDItems 物品
//   表）：普通物按 MaxStack 堆叠、先填已有堆叠再开新格；带耐久
//   单件（护甲）恒 1 件独占一格、永不与任何堆叠合并，存箱/取回
//   保留原耐久。未知物品（物品表无定义）拒绝入箱。箱子不设负重
//   上限（仓储本职），只受格数限。
// - 互转不吞物（硬口径）：TransferToChest 先算箱内可容纳量、
//   TransferToBackpack 先算背包 CapacityFor（含负重），满箱/满
//   包返回 0 且源格一格不动；部分可容纳只转可容纳部分、余量留
//   源格。实现顺序是先从源侧取出再入目标侧，入目标侧若仍有剩
//   余（容量预检与入箱之间被事件监听改动等异常路径）把剩余退
//   回源侧/溢出暂存，任何路径不丢物（细节见各函数注释）。
// - 手机架构：不开 Tick、无定时器，纯事件驱动（交互开箱、点格
//   互转、内容变化广播）。默认均衡档零常驻负载：占位拼装 5 个
//   静态网格组件、无阴影无碰撞（HitBox 除外），不增加阴影/
//   渲染批次预算外开销。开盖是瞬时姿态切换不做逐帧动画。
// - 建造接线：继承 ALDBuildPiece，建造构件表 StorageBox 行
//   （ULDBuildingComponent::DefaultDefs，配方木板 6 + 废铁 2）
//   PieceClass 显式指本类 C++ 路径，玩家自建箱与营地预置箱同类
//   同逻辑；ghost 预览仍是基类占位盒（同其他构件）。拆除返还走
//   建造系统通用口径，但箱内非空时集成方须先处理内容（见
//   CanDemolish/TakeAllContents 与销毁委托注释）。
// - 占位视觉不是白膜：箱体走继承的 Mesh 组件，软引用 Kenney
//   SurvivalKit（CC0）chest（导入路径按 import_cc0_assets.py
//   推导，与 ALDRainCollector 同口径）归一化到约 140cm；网格未
//   导入/未 Cook 时回退 Cube 箱体 + 旧木灰褐染色，并拼装深色
//   箱盖（可开合）+ 铁箍带 + 锁扣牌区分「箱」而非普通盒子，
//   末世灰黄低饱和。正式网格自带箱盖，拼装件自动隐藏（开盖
//   姿态只对占位拼装生效，正式网格开盖动画待骨骼网格批次）。
// - 交互命名与主角对齐：主角 ALDPlayerCharacter::Interact()
//   射线命中 HitBox（Visibility 通道）后调本类 Interact，与
//   菜园/收集器/工作台同签名同口径；战斗按钮常驻、物品栏屏幕
//   中间正下方布局不受影响（储物面板归 HUD，见开箱委托注释）。
// 【集成接线点（已集成，记录实际接线位置）】
// 1. 主角 Interact 射线分支：在 RainCollector 分支旁加
//    Cast<ALDStorageChest> 分支，先
//    Chest->OnChestOpenRequested.AddUniqueDynamic(...) 绑开箱
//    处理（开 HUD 储物面板并传入本箱），再 Chest->Interact(this)
//    并 return 不回落采集（口径同收集器分支）。
// 2. 存档 v12：见 FLDStorageChestSaveData 注释（WorldData 加
//    StorageChests 数组 + 收集/恢复 + 版本号与迁移）。
// 3. 关卡摆放：create_main_level.py STORAGE_CHEST_PLACEMENTS
//    幂等摆 1 台于工作台旁（560,-620，yaw=135），ChestId=
//    Chest_Camp_01，InitialContents 不写（空箱开局）；
//    ld_validate_camp01 校验、ld_generate_camp01 重建保留。
// 4. 拆除入口：ULDBuildingComponent::CanDemolishPiece 查
//    CanDemolish，非空拒绝拆除且不自动返还（防读档重建
//    复制），制作/建造面板给具体失败反馈。
// ⚠️ 未编译验证（本机无 UE 环境），数值均为骨架值待真机手玩调。
// ============================================================================
UCLASS(Blueprintable)
class LASTDAWN_API ALDStorageChest : public ALDBuildPiece
{
	GENERATED_BODY()
public:
	ALDStorageChest();
	virtual void BeginPlay() override;
	virtual void EndPlay(const EEndPlayReason::Type EndPlayReason) override;

	// 箱盖（占位拼装件，构造期定形；正式网格时隐藏，见类注释）
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "StorageChest")
	UStaticMeshComponent* LidMesh = nullptr;
	// 箱体正面双铁箍带（Cube 染色拼装，压在箱体正面上）
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "StorageChest")
	UStaticMeshComponent* BandMeshA = nullptr;
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "StorageChest")
	UStaticMeshComponent* BandMeshB = nullptr;
	// 锁扣牌（箱体正面中央小铁牌，标识开箱面朝向）
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "StorageChest")
	UStaticMeshComponent* LockMesh = nullptr;
	// 交互/阻挡盒：Visibility 供 Interact 射线命中、Pawn 防穿箱
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "StorageChest")
	UBoxComponent* HitBox = nullptr;

	// 存档对号标记：关卡预置填唯一值（Chest_Camp_01）；留空则
	// BeginPlay 按落点坐标派生（自建件口径，见存档结构注释）
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "StorageChest")
	FName ChestId = NAME_None;
	// 箱格数（24 格：背包 40 格的六成，囤一类建材约两千件量级
	// 够营地周转，又不至于一台箱子取代全部仓储规划；骨架值）
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "StorageChest",
		meta = (ClampMin = "1", ClampMax = "64"))
	int32 SlotCount = 24;
	// 交互距离（cm，与主角 InteractRange 350、菜园/收集器对齐）
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "StorageChest",
		meta = (ClampMin = "0.0"))
	float InteractRange = 350.f;
	// 物品定义表（可选；未配则用内置默认表，与背包组件同口径。
	// 若背包配了外部表，本箱应配同一张表，否则堆叠上限按默认表
	// 算、与背包侧口径不一致）
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "StorageChest")
	UDataTable* ItemTable = nullptr;
	// 关卡预置箱的初始内容（BeginPlay 箱空时装入；读档 ImportState
	// 后以存档为准整表覆盖，旧档无箱子数据时保留初始内容，口径
	// 同收集器 InitialWaterUnits）。自建件不填（CDO 默认空）。
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "StorageChest")
	TArray<FLDItemAmount> InitialContents;

	// 箱体网格软引用（只存路径不加载，BeginPlay 解析一次）；
	// 留空用 Kenney SurvivalKit chest 默认路径
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "StorageChest|Visual")
	TSoftObjectPtr<UStaticMesh> ChestMesh;
	// 箱体归一化目标最大边长（cm，软引用网格按包围盒缩放；
	// 140 与建造蓝图 StorageBox 目标尺寸一致）
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "StorageChest|Visual",
		meta = (ClampMin = "30.0", ClampMax = "300.0"))
	float TargetSizeCm = 140.f;

	UPROPERTY(BlueprintAssignable, Category = "StorageChest")
	FOnLDChestOpenRequested OnChestOpenRequested;
	UPROPERTY(BlueprintAssignable, Category = "StorageChest")
	FOnLDChestContentsChanged OnChestContentsChanged;
	UPROPERTY(BlueprintAssignable, Category = "StorageChest")
	FOnLDChestDestroyedWithContents OnChestDestroyedWithContents;

	// 统一交互入口（主角 Interact 射线命中本箱时调用，与菜园/
	// 收集器/工作台同签名；Interactor 传空按玩家 Pawn 算距离）。
	// 距离内且有监听时开盖并广播 OnChestOpenRequested 返回 true
	// （集成方开储物面板）；超距/无监听返回 false 无动作，状态
	// 看 GetInteractPrompt。无监听不假装开箱（面板不开、盖不
	// 开），与收集器无监听不取水同口径。
	UFUNCTION(BlueprintCallable, Category = "StorageChest|Interact")
	bool Interact(AActor* Interactor);
	// HUD 交互提示文案（如「打开储物箱（已用 3/24 格）」「储物箱
	// 已满（24/24 格）」）；文案暂为中文直写，未接本地化表。
	// 「已满」指无空格（已有堆叠仍可并入，精确可容纳量看
	// CapacityFor）。
	UFUNCTION(BlueprintPure, Category = "StorageChest|Interact")
	FText GetInteractPrompt() const;
	// 合盖（储物面板关闭时集成方调用；重复调用无副作用）
	UFUNCTION(BlueprintCallable, Category = "StorageChest|Interact")
	void CloseChest();
	UFUNCTION(BlueprintPure, Category = "StorageChest|Interact")
	bool IsLidOpen() const { return bLidOpen; }

	// ---- 查询（储物面板渲染/预检用，全部纯读不改状态）----
	// 全部格子按值返回（与背包 GetSlots 同口径，面板拷贝渲染）
	UFUNCTION(BlueprintPure, Category = "StorageChest")
	TArray<FLDItemStack> GetSlots() const { return Slots; }
	// 指定格（越界返回空格）
	UFUNCTION(BlueprintPure, Category = "StorageChest")
	FLDItemStack GetSlot(int32 SlotIndex) const;
	UFUNCTION(BlueprintPure, Category = "StorageChest")
	int32 GetUsedSlotCount() const;
	UFUNCTION(BlueprintPure, Category = "StorageChest")
	bool IsEmpty() const { return GetUsedSlotCount() == 0; }
	// 无空格（已有堆叠仍可能并入同种物品，见 CapacityFor）
	UFUNCTION(BlueprintPure, Category = "StorageChest")
	bool IsFull() const { return GetUsedSlotCount() >= FMath::Max(SlotCount, 1); }
	UFUNCTION(BlueprintPure, Category = "StorageChest")
	int32 CountItem(FName ItemId) const;
	// 还能装多少件该物品（已有堆叠余量 + 空格整格，带耐久格不
	// 接受并入；未知物品返回 0）。存入前预检/面板灰显用。
	UFUNCTION(BlueprintPure, Category = "StorageChest")
	int32 CapacityFor(FName ItemId) const;

	// ---- 直接入箱（关卡预置/任务奖励直存/调试用；玩家存物走
	// TransferToChest 按格互转）----
	// 入箱：先填已有堆叠再开新格，只受格数限。返回未能入箱的
	// 剩余数量（0 = 全入；未知物品全额返回）。成功入箱广播
	// OnChestContentsChanged 并标脏合并自动存。
	UFUNCTION(BlueprintCallable, Category = "StorageChest")
	int32 AddItem(FName ItemId, int32 Count);
	// 带耐久单件入箱并保留耐久：独占第一个空格，永不合并；无空
	// 格返回 false 且不改任何数据。Durability<0 退化为普通入箱
	// 1 件；Durability==0（已损坏）拒绝入箱（与背包同口径）。
	UFUNCTION(BlueprintCallable, Category = "StorageChest")
	bool AddItemWithDurability(FName ItemId, float Durability);

	// ---- 与背包按格互转（储物面板点格调用）----
	// 背包指定格 -> 本箱：Count<=0 转整格，Count>0 最多转 Count
	// 件；实际转入量 = min(源格现有, Count, 箱内 CapacityFor)，
	// 返回实际转入件数。满箱（CapacityFor=0）/源格空/越界/背包
	// 为空返回 0 且背包一格不动（不吞物）。带耐久单件整件转
	// （Count 忽略）：箱内无空格返回 0 不动背包，有空格独占一格
	// 且耐久原样保留。只动指定源格、不跨背包堆叠扣（玩家点哪格
	// 转哪格，快捷栏绑定指向的格不被误扣）。转入成功广播
	// OnChestContentsChanged 并标脏（背包侧变化由背包组件自己
	// 广播 OnInventoryChanged + 标脏）。
	UFUNCTION(BlueprintCallable, Category = "StorageChest|Transfer")
	int32 TransferToChest(ULDInventoryComponent* Inventory, int32 BackpackSlotIndex, int32 Count);
	// 本箱指定格 -> 背包：Count<=0 转整格，Count>0 最多转 Count
	// 件；实际转入量 = min(箱格现有, Count, 背包 CapacityFor
	// （含负重）)，返回实际转入件数。满包/超重（CapacityFor=0）/
	// 箱格空/越界/背包为空返回 0 且箱格不动（不吞物、不进背包
	// 溢出暂存——留在箱里最直观，口径同收集器满包留桶）。带耐久
	// 单件整件转：背包无空格/超重返回 0 留箱，成功耐久原样入包。
	// 转入背包走背包 AddItem/AddItemWithDurability（先填已有堆叠
	// 再开新格，落点格由背包规则决定，不保证回到原背包格）。
	UFUNCTION(BlueprintCallable, Category = "StorageChest|Transfer")
	int32 TransferToBackpack(ULDInventoryComponent* Inventory, int32 ChestSlotIndex, int32 Count);

	// 拆除前置检查：箱空才可拆（集成方 DemolishPiece 前查，见类
	// 注释接线点 4；本函数只查不拆）
	UFUNCTION(BlueprintPure, Category = "StorageChest")
	bool CanDemolish() const { return IsEmpty(); }
	// 取空全部内容并返回（拆除返还/搬家用）：返回非空格快照
	// （含耐久），箱内清空、广播变化并标脏；集成方逐项
	// GrantItemWithDurability（带耐久）/ GrantItems（普通）返还
	// 玩家，装不下进背包溢出暂存不丢物。
	UFUNCTION(BlueprintCallable, Category = "StorageChest")
	TArray<FLDItemStack> TakeAllContents();

	// 存档导出/导入（结构口径见 FLDStorageChestSaveData 注释，
	// v12 已集成）。ImportState 整表覆盖当前内容：按当前
	// SlotCount 对齐格数（存档格多于当前容量时截断尾部并打
	// Warning——调参缩小容量属开发期变更，不静默丢物），耐久
	// 负值统一 -1（同背包读档规整），广播内容变化但不标脏（读档
	// 本身不该触发自动存）。ChestId 以本箱配置/派生为准不被存
	// 档覆盖。须在 BeginPlay 之后调用（初始内容在 BeginPlay 装
	// 入，ImportState 覆盖之）。
	FLDStorageChestSaveData ExportState() const;
	void ImportState(const FLDStorageChestSaveData& Data);

private:
	// 格数组按 SlotCount 定长（BeginPlay/ImportState/互转前调用；
	// SlotCount 被改大时补空格、改小时不截断已有内容——截断只在
	// ImportState 对齐存档时发生并警告，运行时改小不丢物）
	void EnsureSlots();
	// 入箱核心（不广播不标脏）：返回剩余未入箱数量，AddItem 与
	// 互转共用，保证堆叠口径只有一份实现。IncomingFreshness
	// 为入箱件新鲜度（食物腐败集成批）：易腐食物只并入同
	// 新鲜度档堆叠、跨档另开新格；落格后新鲜度由互转交接
	// 按落格 diff 加权精确写入平行数组。
	int32 AddToSlots(FName ItemId, int32 Count, float IncomingFreshness = 100.f);
	// 新鲜度感知容量（与 AddToSlots 同合并判定，互转预检用）。
	int32 CapacityForWithFreshness(FName ItemId, float IncomingFreshness) const;
	// 玩家身上的食物腐败组件（登记/合并判定/互转交接用；
	// 无玩家或未挂组件返回 nullptr，旧行为不变）。
	ULDFoodSpoilageComponent* ResolveSpoilage() const;
	// 内容变化通知：广播 + （可选）标脏合并自动存
	void NotifyContentsChanged(bool bMarkDirty = true);
	// 箱体视觉落地：蓝图已指定网格不动；否则软引用加载+归一化，
	// 失败回退占位箱体+旧木染色（BeginPlay 一次）。正式网格时
	// 隐藏占位拼装件（盖/箍带/锁扣），占位时显示。
	void ResolveBodyVisual();
	// 盖/箍带/锁扣占位拼装（引擎 Cube+染色，BeginPlay 一次）
	void EnsureAssemblyVisuals();
	// 按 bLidOpen 摆箱盖姿态（绕后缘铰链瞬时开/合，无逐帧动画）
	void RefreshLidVisual();
	// 占位色写入（动态材质实例 Color/BaseColor/Tint 同名参数，
	// 与 LDRainCollector/LDCropPlot 占位色调同口径；无 MID 时静默）
	void ApplyPlaceholderTint(UMaterialInstanceDynamic*& Mid,
		UStaticMeshComponent* MeshComp, const FLinearColor& Color);

	TArray<FLDItemStack> Slots;
	bool bPlaceholderBody = false;
	bool bLidOpen = false;
	// 占位动态材质（仅占位件创建；UPROPERTY 防 GC）
	UPROPERTY(Transient)
	UMaterialInstanceDynamic* BodyTintMaterial = nullptr;
	UPROPERTY(Transient)
	UMaterialInstanceDynamic* LidTintMaterial = nullptr;
	UPROPERTY(Transient)
	UMaterialInstanceDynamic* BandTintMaterialA = nullptr;
	UPROPERTY(Transient)
	UMaterialInstanceDynamic* BandTintMaterialB = nullptr;
	UPROPERTY(Transient)
	UMaterialInstanceDynamic* LockTintMaterial = nullptr;
};

#pragma once
#include "CoreMinimal.h"
#include "Components/ActorComponent.h"
#include "Systems/LDItemTypes.h" // FLDItemStack / FLDItemAmount（鞍袋储物格）
#include "LDDogGearComponent.generated.h"

// ============================================================================
// 伙伴犬装备组件（2027-01-01 新增）：项圈 / 背包鞍袋 / 护甲背心三槽，
// 每槽一件，装备/卸下、效果查询、耐久与损坏、变更委托、存档导出/导入。
// 挂在 ALDCompanionDog 身上（集成时构造自带，见文件末尾接线点）；
// 本组件不改伙伴犬现有文件、不直接碰 HUD/背包/存档文件。
//
// 手机架构口径：无 Tick、纯事件驱动。效果全是纯函数查询（警戒倍率 /
// 储物容量 / 受伤倍率），由犬的 4Hz 决策拍与受击结算在既有调用点顺带
// 读一次，不新增轮询、不扫全图、不持有场景引用，默认均衡档零常驻负载。
//
// 物品表现状（重要，勿误报）：以下 6 个犬用装备 Id 尚未登记进
// LDItemTypes 内置默认表（2027-01-01 grep 核实：物品表无项圈/鞍袋/
// 犬用护甲行），属「待新增」——本组件先按约定 Id 建静态定义表（与
// ULDEquipmentComponent 当年先行约定护甲 Id 同范式），物品行/配方/
// 图标的登记建议见 Docs/DogGear.md 第 3 节，登记前玩家拿不到这些
// 物品、背包也装不下，装备入口只能由集成/测试代码直调。配方材料
// 引用的 Fiber/Hide/Scrap/Bone 均为物品表已存在的真实 Id。
//
// 与玩家护甲（ULDEquipmentComponent）的口径差异（有意为之）：
// - 损坏不消失：耐久耗尽后装备仍留在槽里、效果归零（IsBroken），
//   不自动卸下、不返还背包；玩家可修理恢复，或手动卸下换新。
//   原因：犬装备是伙伴养成投入，损坏即消失挫败感太强（与犬
//   「不真死」同口径）。因此 EquipGearWithDurability 接受耐久 0
//   的已损坏件上身（效果关、修好再开），玩家护甲则拒绝。
// - 减伤用直白倍率（背心定义 DamageTakenMultiplier）而非防御点
//   递减公式：只有一件背心在生效，没有三槽叠加问题，倍率对
//   玩家/HUD 更可读（「受伤 -25%」）。
// - 本组件只管「已装备状态 + 鞍袋储物」，不扣/不返玩家背包物品：
//   装备前从背包扣除、卸下/替换后返还由集成层负责（同装备组件
//   口径，耐久经 FLDItemStack::Durability 随格保留）。
// ============================================================================

// 犬装备槽位。Collar/Saddlebag/Vest 的数值即内部数组与存档数组
// 下标，勿重排。None = 非犬装备 / 无槽位（校验失败时用）。
UENUM(BlueprintType)
enum class ELDDogGearSlot : uint8
{
	Collar,    // 项圈（警戒半径 / 提前预警）
	Saddlebag, // 背包鞍袋（额外储物格）
	Vest,      // 护甲背心（减伤）
	None       // 非犬装备 / 无槽位
};

// 一件犬装备的静态定义。槽位由定义决定，装备时自动落到对应槽，
// 不接受调用方指定槽位，避免项圈穿到背上。三类效果字段只对
// 对应槽有意义，其余槽留默认（倍率 1 / 容量 0），查询时按槽读。
USTRUCT(BlueprintType)
struct LASTDAWN_API FLDDogGearDef
{
	GENERATED_BODY()
	UPROPERTY(EditAnywhere, BlueprintReadWrite) ELDDogGearSlot Slot = ELDDogGearSlot::None;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, meta = (ClampMin = "1")) float MaxDurability = 100.f;
	// —— 项圈：警戒半径倍率（乘到犬的索敌/守卫半径上，见
	// GetAlertRadiusMultiplier）与提前预警秒数（集成层据此在
	// 感染者进入警戒半径时提前给玩家提示，见 Docs/DogGear.md）。
	UPROPERTY(EditAnywhere, BlueprintReadWrite, meta = (ClampMin = "1.0")) float AlertRadiusMultiplier = 1.f;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, meta = (ClampMin = "0.0")) float EarlyWarningSeconds = 0.f;
	// —— 鞍袋：额外储物格数（每格一堆，堆叠上限认物品定义）。
	UPROPERTY(EditAnywhere, BlueprintReadWrite, meta = (ClampMin = "0")) int32 StorageSlots = 0;
	// —— 背心：受伤倍率（0.75 = 受伤 -25%）。钳制见
	// GetDamageTakenMultiplier，硬下限防无敌。
	UPROPERTY(EditAnywhere, BlueprintReadWrite, meta = (ClampMin = "0.1", ClampMax = "1.0")) float DamageTakenMultiplier = 1.f;
};

// 某槽当前装备状态（空槽 ItemId=None、耐久 0）。
// CurrentDurability<=0 且非空 = 已损坏（仍在槽里、效果关）。
USTRUCT(BlueprintType)
struct LASTDAWN_API FLDEquippedDogGear
{
	GENERATED_BODY()
	UPROPERTY(BlueprintReadOnly) FName ItemId = NAME_None;
	UPROPERTY(BlueprintReadOnly) float CurrentDurability = 0.f;
	UPROPERTY(BlueprintReadOnly) float MaxDurability = 0.f;
	bool IsEmpty() const { return ItemId.IsNone(); }
	bool IsBroken() const { return !IsEmpty() && CurrentDurability <= 0.f; }
	// 效果是否生效：已装备且未损坏。
	bool IsEffective() const { return !IsEmpty() && CurrentDurability > 0.f; }
};

// —— 存档结构（设计落点见 Docs/DogGear.md 第 5 节；本批不改存档
// 文件、不升版，集成时挂到 WorldData 并按版本守卫恢复）——
// 单槽：当前装备 Id + 当前耐久（上限不入档，读档按定义表重算，
// 与玩家护甲存档同口径；耐久 0 = 已损坏件照常恢复，不丢装备）。
USTRUCT(BlueprintType)
struct LASTDAWN_API FLDDogGearSlotSaveData
{
	GENERATED_BODY()
	UPROPERTY() FName ItemId = NAME_None;
	UPROPERTY() float Durability = 0.f;
};

// 整套：三槽（下标 = ELDDogGearSlot）+ 鞍袋储物格内容
// （FLDItemStack 数组，空格 ItemId=None；长度随鞍袋容量，
// 读档时按当前容量截断/补空，见 ImportState）+ 鞍袋食物
// 新鲜度平行数组（v31，与 Storage 同下标同长度、-1 = 空格/
// 非易腐；旧档无此字段反序列化为空数组，恢复侧按读入版本
// <31 整段剥离本字段再 ImportState，鞍袋物品本身照常恢复、
// 易腐物按新鲜计，绝不因缺新鲜度重置已存物品）。
USTRUCT(BlueprintType)
struct LASTDAWN_API FLDDogGearSaveData
{
	GENERATED_BODY()
	UPROPERTY() TArray<FLDDogGearSlotSaveData> Slots;
	UPROPERTY() TArray<FLDItemStack> Storage;
	UPROPERTY() TArray<float> StorageFreshness;
};

// 装备变更：槽位 + 旧物品 + 新物品（任一可为 None，如卸下时新=None）。
// HUD/外观层绑它刷新，不轮询。损坏不触发本委托（装备没离槽，
// 见 OnDogGearBroken），只有效果开关变化。
DECLARE_DYNAMIC_MULTICAST_DELEGATE_ThreeParams(FOnLDDogGearChanged, ELDDogGearSlot, Slot, FName, OldItemId, FName, NewItemId);
// 装备耐久耗尽损坏（仍留在槽里、效果归零，不消失）。HUD 提示
// 「护甲背心损坏了，修理后恢复」/播损坏音绑它。
DECLARE_DYNAMIC_MULTICAST_DELEGATE_TwoParams(FOnLDDogGearBroken, ELDDogGearSlot, Slot, FName, ItemId);
// 耐久变化（受击损耗/修理）：当前值 + 上限，HUD 耐久条事件驱动刷新。
DECLARE_DYNAMIC_MULTICAST_DELEGATE_ThreeParams(FOnLDDogGearDurabilityChanged, ELDDogGearSlot, Slot, float, CurrentDurability, float, MaxDurability);
// 鞍袋储物内容变化（存入/取出/容量变化），储物面板绑它刷新。
DECLARE_DYNAMIC_MULTICAST_DELEGATE(FOnLDDogStorageChanged);

UCLASS(ClassGroup = (LastDawn), meta = (BlueprintSpawnableComponent))
class LASTDAWN_API ULDDogGearComponent : public UActorComponent
{
	GENERATED_BODY()
public:
	ULDDogGearComponent();

	// 受伤倍率硬下限：无论背心定义怎么配，倍率不低于它
	// （最多减伤 60%），防蓝图误配出无敌犬。纯函数内部强制钳制。
	static constexpr float HardMinDamageTakenMultiplier = 0.4f;
	// 警戒倍率硬上限（最多 ×2.5）：防误配让犬 4Hz 扫描半径
	// 爆炸涨负载（扫描面积随半径平方涨，手机口径）。
	static constexpr float HardMaxAlertRadiusMultiplier = 2.5f;

	// 犬装备定义覆盖/新增（键=物品 Id）：优先于内置默认表。
	// 定义不合法（Slot=None / MaxDurability<=0）时该物品视为
	// 非犬装备，装备返回 false，不崩。
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "DogGear")
	TMap<FName, FLDDogGearDef> GearDefOverrides;
	// 背心受击耐久损耗系数：每点被吸收伤害扣的耐久
	// （见 ApplyHitDurabilityLoss）。默认 0.6：兽皮背心吸收
	// 约 42 点伤害后损坏（耐久 60、减伤 25% 口径下约挨
	// 167 点入射伤害，犬血 120——即背心大概率撑过犬倒地
	// 一次，修一修还能用；骨架值，待真机手玩调）。
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "DogGear", meta = (ClampMin = "0"))
	float VestDurabilityLossPerAbsorbedPoint = 0.6f;

	UPROPERTY(BlueprintAssignable, Category = "DogGear") FOnLDDogGearChanged OnDogGearChanged;
	UPROPERTY(BlueprintAssignable, Category = "DogGear") FOnLDDogGearBroken OnDogGearBroken;
	UPROPERTY(BlueprintAssignable, Category = "DogGear") FOnLDDogGearDurabilityChanged OnDogGearDurabilityChanged;
	UPROPERTY(BlueprintAssignable, Category = "DogGear") FOnLDDogStorageChanged OnDogStorageChanged;

	// ---- 定义查询 ----
	// 内置默认定义表（6 件约定 Id，物品行待新增，见文件头）。
	static const TMap<FName, FLDDogGearDef>& DefaultGearDefs();
	// 查定义：GearDefOverrides 优先，其次内置默认表。
	// 未知 Id / 非犬装备 / 定义不合法返回 false，OutDef 不保证有效。
	UFUNCTION(BlueprintPure, Category = "DogGear")
	bool FindGearDef(FName ItemId, FLDDogGearDef& OutDef) const;
	UFUNCTION(BlueprintPure, Category = "DogGear")
	bool IsDogGearItem(FName ItemId) const;
	// 该物品应落的槽位；非犬装备返回 false 且 OutSlot=None。
	UFUNCTION(BlueprintPure, Category = "DogGear")
	bool GetGearSlotForItem(FName ItemId, ELDDogGearSlot& OutSlot) const;

	// ---- 装备 / 卸下 ----
	// 按物品 Id 装备（满耐久），自动落到定义槽位；同槽已有装备
	// 则替换（旧件去向由集成层经 OnDogGearChanged 的 OldItemId
	// 处理，本组件不返还背包）。非犬装备/未知 Id 返回 false 且
	// 不改任何状态。注意：同 Id 重复装备等于换一件新的满耐久，
	// 集成层须先从背包扣除该物品再调用，防止免费刷新耐久。
	// 鞍袋槽特殊：储物非空时拒绝替换（先取空再换，防物品被
	// 换袋吞掉），返回 false 且不改状态。
	UFUNCTION(BlueprintCallable, Category = "DogGear")
	bool EquipGear(FName ItemId);
	// 同上，但指定起始耐久（钳到 0..上限；耐久 0 = 已损坏件
	// 上身，效果关、修理后恢复，见文件头口径差异）。读档/从
	// 背包拿回旧装备时用：背包格耐久 -1（无耐久概念/新制作）
	// 时集成层传满耐久或直接调 EquipGear，不要传 -1（会被钳
	// 成 0 当损坏件）。
	UFUNCTION(BlueprintCallable, Category = "DogGear")
	bool EquipGearWithDurability(FName ItemId, float Durability);
	// 卸下指定槽（空槽返回 false）。卸下物品的 Id/耐久请在调用
	// 前用 GetEquippedGear 取，返还背包由集成层负责。鞍袋储物
	// 非空时拒绝卸下（返回 false），先取空。
	UFUNCTION(BlueprintCallable, Category = "DogGear")
	bool UnequipGear(ELDDogGearSlot Slot);
	// 卸下全部（重置用），逐槽广播 OnDogGearChanged；鞍袋非空
	// 时该槽跳过（不强卸），其余槽照卸。
	UFUNCTION(BlueprintCallable, Category = "DogGear")
	void UnequipAllGear();

	UFUNCTION(BlueprintPure, Category = "DogGear")
	FLDEquippedDogGear GetEquippedGear(ELDDogGearSlot Slot) const;
	UFUNCTION(BlueprintPure, Category = "DogGear")
	FName GetEquippedItemId(ELDDogGearSlot Slot) const;
	UFUNCTION(BlueprintPure, Category = "DogGear")
	bool IsSlotOccupied(ELDDogGearSlot Slot) const;
	// 该槽装备是否已损坏（空槽返回 false）。
	UFUNCTION(BlueprintPure, Category = "DogGear")
	bool IsSlotBroken(ELDDogGearSlot Slot) const;
	UFUNCTION(BlueprintPure, Category = "DogGear")
	int32 GetEquippedCount() const;

	// ---- 项圈效果（供犬决策拍/HUD 查询，纯函数）----
	// 警戒半径倍率：无项圈/项圈损坏返回 1。集成口径：犬的
	// AssistScanRadius（1800）/ StayGuardRadius（800）乘本值
	// 后再做既有 4Hz 扫描，不新增扫描次数。
	UFUNCTION(BlueprintPure, Category = "DogGear|Collar")
	float GetAlertRadiusMultiplier() const;
	// 把基础半径（cm）按项圈倍率放大（钳到硬上限，见常量）。
	UFUNCTION(BlueprintPure, Category = "DogGear|Collar")
	float ApplyAlertRadius(float BaseRadiusCm) const;
	// 提前预警秒数：无项圈/损坏返回 0。集成层在感染者进入
	// 警戒半径时据此提前提示玩家（提示时机/文案归集成层，
	// 本组件只给数值，见 Docs/DogGear.md 第 4 节）。
	UFUNCTION(BlueprintPure, Category = "DogGear|Collar")
	float GetEarlyWarningSeconds() const;

	// ---- 背心效果（供犬受击结算调用，纯函数）----
	// 受伤倍率：无背心/背心损坏返回 1；钳到
	// [HardMinDamageTakenMultiplier, 1]。
	UFUNCTION(BlueprintPure, Category = "DogGear|Vest")
	float GetDamageTakenMultiplier() const;
	// 把一次入射伤害折算为实际伤害，不扣耐久、不改状态。
	// 集成顺序（同玩家护甲）：Final = MitigateDogDamage(Raw);
	// 扣血 Final; ApplyHitDurabilityLoss(Raw)。
	UFUNCTION(BlueprintPure, Category = "DogGear|Vest")
	float MitigateDogDamage(float IncomingDamage) const;

	// ---- 耐久 ----
	// 背心受击结算：按被吸收伤害（入射 - 折算后）× 系数扣
	// 背心耐久；耗尽广播 OnDogGearBroken（装备留槽、效果关）。
	// 返回本次是否刚损坏。无背心/已损坏/入射<=0 返回 false。
	UFUNCTION(BlueprintCallable, Category = "DogGear")
	bool ApplyHitDurabilityLoss(float IncomingDamage);
	// 直接损耗指定槽耐久（环境伤害/剧情用；项圈/鞍袋平时不
	// 掉耐久，只走这里）。耗尽广播 OnDogGearBroken。
	// 空槽/Amount<=0 返回 false；返回是否产生了损耗。
	UFUNCTION(BlueprintCallable, Category = "DogGear")
	bool DamageGearSlot(ELDDogGearSlot Slot, float Amount);
	// 修理指定槽（钳到上限；损坏件修到 >0 效果自动恢复）。
	// 空槽/Amount<=0/已满返回 false。
	UFUNCTION(BlueprintCallable, Category = "DogGear")
	bool RepairGearSlot(ELDDogGearSlot Slot, float Amount);
	// 修理全部已装备件（每件 Amount 点），返回实际修理件数。
	UFUNCTION(BlueprintCallable, Category = "DogGear")
	int32 RepairAllGear(float AmountPerPiece);

	// ---- 鞍袋储物（容量查询 + 存取；不改玩家背包系统）----
	// 当前可用格数：无鞍袋/鞍袋损坏返回 0（损坏时不能存入，
	// 但已存物品仍可取出，见 TakeFromStorage）。
	UFUNCTION(BlueprintPure, Category = "DogGear|Storage")
	int32 GetStorageCapacity() const;
	// 已占用格数（含损坏时滞留的物品格）。
	UFUNCTION(BlueprintPure, Category = "DogGear|Storage")
	int32 GetStorageUsedSlots() const;
	UFUNCTION(BlueprintPure, Category = "DogGear|Storage")
	bool IsStorageEmpty() const { return GetStorageUsedSlots() == 0; }
	// 某物品在鞍袋中的总件数。
	UFUNCTION(BlueprintPure, Category = "DogGear|Storage")
	int32 CountInStorage(FName ItemId) const;
	// 取第 Index 格（越界返回空格）。面板逐格渲染用。
	UFUNCTION(BlueprintPure, Category = "DogGear|Storage")
	FLDItemStack GetStorageSlot(int32 Index) const;
	// 全部格快照（长度 = max(容量, 已占用跨度)，空格保留
	// 位置；存档/面板批量刷新用）。
	UFUNCTION(BlueprintPure, Category = "DogGear|Storage")
	TArray<FLDItemStack> GetStorageSlots() const;
	// 鞍袋格食物新鲜度（与储物格平行数组，-1 = 空格/非易腐/
	// 越界；口径同背包/储物箱新鲜度，档位判定认主角腐败
	// 组件 ULDFoodSpoilageComponent）。平行数组随储物格同
	// 生命周期维护在本组件（存取/扩容/存档同处对齐，不与
	// 腐败组件各存一份对账漂移）；腐败结算由腐败组件登记
	// 本组件后推进（RegisterSaddlebag，速率按背包 x1，见
	// Docs/DogGear.md 第 7 节）。
	UFUNCTION(BlueprintPure, Category = "DogGear|Storage")
	float GetStorageSlotFreshness(int32 Index) const;
	// 全部格新鲜度快照（与 GetStorageSlots 同序同长）。
	UFUNCTION(BlueprintPure, Category = "DogGear|Storage")
	TArray<float> GetStorageFreshness() const;
	// 精确写入某格新鲜度（腐败组件结算/归一化用；钳 0..100，
	// 传 -1 清除）。不广播 OnDogStorageChanged、不标脏——
	// 数值滑动由腐败组件档位委托驱动 UI、档位跨越才标脏，
	// 与背包/储物箱新鲜度同口径，防每拍结算刷面板/触发自动存。
	UFUNCTION(BlueprintCallable, Category = "DogGear|Storage")
	void SetStorageSlotFreshness(int32 Index, float Freshness);
	// 存入：先并入同 Id 未满堆（堆叠上限认 LDItems::FindDef
	// 内置默认表，查不到按 1 格 1 件保守处理），再占空格。
	// 返回实际存入件数（0 = 无鞍袋/损坏/已满/入参非法）。
	// 带耐久的单件（Durability>=0）不走这里，用
	// AddDurableItemToStorage。集成层须先从玩家背包扣除成功
	// 存入的件数（本组件不碰玩家背包）。
	UFUNCTION(BlueprintCallable, Category = "DogGear|Storage")
	int32 AddToStorage(FName ItemId, int32 Count);
	// 带新鲜度存入（背包->鞍袋互转精确交接）：易腐食物只并入
	// 同新鲜度档堆叠（认腐败组件 CanMergeStacks 同档口径，
	// 跨档另开新格，腐败堆不污染新鲜堆），合并值按件数加权
	// 平均；新开格新鲜度 = 入参原样，存入不洗白。非易腐物
	// 新鲜度恒 -1；易腐物入参 <0（未追踪）按新鲜 100 计。
	// AddToStorage 即本函数传 100（新获得物品口径，同背包
	// AddItem）。返回实际存入件数，其余口径同 AddToStorage。
	UFUNCTION(BlueprintCallable, Category = "DogGear|Storage")
	int32 AddToStorageWithFreshness(FName ItemId, int32 Count, float Freshness);
	// 存入一件带耐久单件（独占一格、不与堆叠合并，与背包
	// FLDItemStack 耐久口径一致）。无空格/无鞍袋/损坏返回 false。
	UFUNCTION(BlueprintCallable, Category = "DogGear|Storage")
	bool AddDurableItemToStorage(FName ItemId, float Durability);
	// 取出：按格序扣减（先扣普通堆、后扣带耐久单件——耐久件
	// 是玩家特意存的，普通取物不先动它）。返回实际取出件数；
	// 集成层把取出件数返还玩家背包（GrantItems，满了进溢出
	// 暂存不丢）。鞍袋损坏时仍可取出（不锁死玩家物品）。
	// 注意：本接口不返还带耐久单件的耐久值，整格取耐久件走
	// TakeStorageSlot。
	UFUNCTION(BlueprintCallable, Category = "DogGear|Storage")
	int32 TakeFromStorage(FName ItemId, int32 Count);
	// 整格取出（面板点格取物）：输出该格 Id/件数/耐久并清空格。
	// 空格/越界返回 false。集成层按输出返还背包（耐久>=0 用
	// GrantItemWithDurability，其余 GrantItems）。
	UFUNCTION(BlueprintCallable, Category = "DogGear|Storage")
	bool TakeStorageSlot(int32 Index, FName& OutItemId, int32& OutCount, float& OutDurability);
	// 逐格部分取出（鞍袋面板满包不吞口径）：只动指定格，
	// Count<=0 或 >=该格件数时整格取出（同 TakeStorageSlot），
	// 否则取 Count 件、余量留原格。带耐久单件恒整件取出
	// （OutDurability 输出其耐久），不拆耐久。空格/越界返回
	// false 且输出清零。鞍袋损坏时仍可取出（同整格口径）。
	// 集成层先按背包 CapacityFor 算可容纳件数再调本函数，
	// 取出件数入包失败的兜底由集成层负责（见面板实现）。
	UFUNCTION(BlueprintCallable, Category = "DogGear|Storage")
	bool TakeFromStorageSlot(int32 Index, int32 Count,
		FName& OutItemId, int32& OutCount, float& OutDurability);
	// 同上并输出该格新鲜度（鞍袋->背包互转精确交接，取出
	// 保留原新鲜度不洗白；-1 = 非易腐）。部分取出时余量
	// 留原格、新鲜度不变。
	bool TakeFromStorageSlotWithFreshness(int32 Index, int32 Count,
		FName& OutItemId, int32& OutCount, float& OutDurability,
		float& OutFreshness);

	// ---- 存档（结构与版本守卫见 Docs/DogGear.md 第 5 节）----
	FLDDogGearSaveData ExportState() const;
	// 导入：先清空再逐槽校验恢复（未知 Id/槽位与定义不符的
	// 条目跳过，防坏档串槽；耐久 0 的损坏件照常恢复）。储物
	// 按恢复后鞍袋容量截断，超容部分丢弃并警告（正常流程
	// 卸袋前已取空、不会超容，只有坏档/定义改小才触发）。
	// 只广播实际变化，不标存档脏（读档本身不是状态变更）。
	void ImportState(const FLDDogGearSaveData& Data);

private:
	// 下标 = ELDDogGearSlot（Collar/Saddlebag/Vest），恒 3 项。
	TArray<FLDEquippedDogGear> Equipped;
	// 鞍袋储物格：长度随容量伸缩（装备大鞍袋扩容补空格；
	// 卸下/损坏不缩——损坏时物品滞留可取，卸下已被非空拦截，
	// 空袋卸下后清零）。空格 ItemId=None。
	TArray<FLDItemStack> Storage;
	// 鞍袋格新鲜度平行数组：恒与 Storage 同长（SyncStorageCapacity
	// 与各存取口同步维护），-1 = 空格/非易腐。见
	// GetStorageSlotFreshness 注释。
	TArray<float> StorageFreshness;

	static bool IsValidSlot(ELDDogGearSlot Slot);
	static int32 SlotIndex(ELDDogGearSlot Slot);
	void EnsureInitialized();
	// 统一改槽入口：广播 OnDogGearChanged，bMarkDirty 时标存档
	// 脏；鞍袋槽变化时同步储物容量并广播 OnDogStorageChanged。
	void SetSlotState(ELDDogGearSlot Slot, const FLDEquippedDogGear& NewState, bool bMarkDirty);
	// 扣耐久共用：钳到 0、广播耐久变化、刚损坏时广播
	// OnDogGearBroken 并标脏。返回是否刚损坏。
	bool ApplyDurabilityLoss(ELDDogGearSlot Slot, float Loss);
	// 按当前鞍袋状态对齐 Storage 长度（扩容补空；缩容只在
	// 储物全空时清零，非空绝不截断丢物）。StorageFreshness
	// 同步对齐同长（新增格补 -1）。
	void SyncStorageCapacity();
	// 把 StorageFreshness 对齐到 Storage 长度（新增补 -1，
	// 不用 SetNum 的 0 值填充——0 是「已腐败」不是「无概念」）。
	void EnsureFreshnessAligned();
	// 某物品单格堆叠上限（查内置默认表，查不到按 1）。
	static int32 MaxStackFor(FName ItemId);
};

// ============================================================================
// 集成接线点（主线做，本文件不改其他文件；细节见 Docs/DogGear.md）：
// 1. 物品登记：6 件犬装备按 Docs 第 3 节登记进 LDItemTypes 内置
//    默认表（Category=Tool、MaxStack=1）+ LDCraftingComponent
//    配方 + T_Icon_<ItemId> 图标；登记前玩家拿不到，本组件
//    只能被测试/集成代码直调。
// 2. ALDCompanionDog 构造自带 ULDDogGearComponent（与 Survival/
//    DamageReceiver 并列，蓝图不要再手动加第二个）。
// 3. 警戒：犬决策拍索敌/守卫半径乘 GetAlertRadiusMultiplier()
//    （AssistScanRadius/StayGuardRadius 两处），扫描频率不变；
//    提前预警提示由集成层在新目标进入警戒半径时按
//    GetEarlyWarningSeconds() 决定提示时机（见 Docs 第 4 节）。
// 4. 减伤：犬受击扣血前 Final = MitigateDogDamage(Raw)，扣血后
//    ApplyHitDurabilityLoss(Raw)。注意感染者普攻若直扣犬的
//    Survival 组件不经 DamageReceiver，须在该直扣点同样接入
//    或明确接受背心只挡经受击组件的伤害（同玩家护甲注意事项）。
// 5. 存档：FLDDogGearSaveData 挂 WorldData（建议字段名
//    CompanionDogGear，与 CompanionDog 并列），SaveVersion
//    升一版（当前 v28 -> v29），恢复用迁移前 LoadedSaveVersion
//    >= 29 守卫（旧档整段跳过，犬装备保持空槽，与旧档语义
//    一致）；收集/恢复与伙伴犬同处 GetAllActorsOfClass 找犬
//    后调 ExportState/ImportState。见 Docs 第 5 节。
// 6. UI：背包/犬面板绑 OnDogGearChanged/OnDogGearBroken/
//    OnDogGearDurabilityChanged/OnDogStorageChanged 刷新三槽
//    与储物格；装备/卸下走背包扣/返（TakeOneFromSlot 取耐久、
//    GrantItemWithDurability 返还，鞍袋非空时先提示取空）。
// ============================================================================

#pragma once
#include "CoreMinimal.h"
#include "Components/ActorComponent.h"
#include "Systems/LDItemTypes.h"
#include "Systems/LDSystemSaveData.h"
#include "Systems/LDSystemSerializable.h"
#include "LDInventoryComponent.generated.h"

DECLARE_DYNAMIC_MULTICAST_DELEGATE(FOnLDInventoryChanged);
DECLARE_DYNAMIC_MULTICAST_DELEGATE_TwoParams(FOnLDItemDelta, FName, ItemId, int32, Delta);
DECLARE_DYNAMIC_MULTICAST_DELEGATE_TwoParams(FOnLDWeightChanged, float, CurrentWeight, float, MaxWeight);
DECLARE_DYNAMIC_MULTICAST_DELEGATE_OneParam(FOnLDHotbarChanged, int32, SelectedIndex);
// 背包丢弃成功（已扣格）后广播：ItemId + 实际丢弃数。世界层（主角）
// 监听它生成地面掉落物，背包组件本身不耦合场景/掉落物类。
// 带耐久单件丢弃时耐久不走本委托（签名已被主角绑定，不改）：丢弃方
// 在广播前把耐久登记为「待交接」，掉落物在广播同步期间经
// ULDInventoryComponent::ClaimDiscardedDurability 领取（见该函数注释）。
DECLARE_DYNAMIC_MULTICAST_DELEGATE_TwoParams(FOnLDItemDiscarded, FName, ItemId, int32, Count);

// ============================================================================
// 背包组件：格子 + 堆叠 + 负重 + 快捷栏。
// - 单件耐久（FLDItemStack::Durability）：>=0 的格子是带耐久单件
//   （护甲），恒 1 件独占一格；AddItem 普通入包永不并入带耐久格、
//   带耐久入包走 AddItemWithDurability 独占空格，不同耐久永不合并。
//   <0（默认 -1）为无耐久概念，普通堆叠物行为与此前完全一致。
// - 事件通知代替轮询：UI 只绑 OnInventoryChanged / OnWeightChanged 刷新，
//   组件本身不 Tick（手机省电）。
// - 与旧 ALDPlayerCharacter.Inventory(TMap) 双向桥接，旧采集/建造代码不改也能跑：
//   集成时把旧 AddResource/SpendResource 转发到本组件即可（见 Systems/README.md）。
// ============================================================================
UCLASS(ClassGroup = (LastDawn), meta = (BlueprintSpawnableComponent))
class ULDFoodSpoilageComponent;

class LASTDAWN_API ULDInventoryComponent : public UActorComponent, public ILDSystemSerializable
{
	GENERATED_BODY()
public:
	ULDInventoryComponent();

	// 物品定义表（可选；未配则用内置默认表）
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Inventory")
	UDataTable* ItemTable = nullptr;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Inventory", meta = (ClampMin = "1"))
	int32 SlotCount = 40;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Inventory", meta = (ClampMin = "1"))
	int32 HotbarCount = 8; // 屏幕中间正下方物品栏（用户定版布局）
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Inventory", meta = (ClampMin = "1"))
	float MaxWeight = 60.f;

	UPROPERTY(BlueprintAssignable, Category = "Inventory") FOnLDInventoryChanged OnInventoryChanged;
	UPROPERTY(BlueprintAssignable, Category = "Inventory") FOnLDItemDelta OnItemAdded;
	UPROPERTY(BlueprintAssignable, Category = "Inventory") FOnLDItemDelta OnItemRemoved;
	UPROPERTY(BlueprintAssignable, Category = "Inventory") FOnLDWeightChanged OnWeightChanged;
	UPROPERTY(BlueprintAssignable, Category = "Inventory") FOnLDHotbarChanged OnHotbarChanged;
	UPROPERTY(BlueprintAssignable, Category = "Inventory") FOnLDItemDiscarded OnItemDiscarded;

	// 入包：先填已有堆叠再开新格，受格数与负重双限。返回未能入包的剩余数量（0=全入）。
	UFUNCTION(BlueprintCallable, Category = "Inventory")
	int32 AddItem(FName ItemId, int32 Count);
	// 扣除：不足返回 false 且不扣任何（原子）。
	UFUNCTION(BlueprintCallable, Category = "Inventory")
	bool RemoveItem(FName ItemId, int32 Count);
	UFUNCTION(BlueprintPure, Category = "Inventory") int32 CountItem(FName ItemId) const;
	UFUNCTION(BlueprintPure, Category = "Inventory") float CurrentWeight() const { return CachedWeight; }
	UFUNCTION(BlueprintPure, Category = "Inventory") bool IsOverweight() const { return CachedWeight > MaxWeight; }
	// 还能装多少件该物品（格子与负重取小），采集/制作前预检用。
	// 入包件按新鲜 100 计合并判定（采集/制作/拾取口径）：
	// 易腐食物只并入同档（新鲜/未追踪）堆叠，跨档堆叠余量
	// 不计（食物腐败集成批，见 CapacityForWithFreshness）。
	UFUNCTION(BlueprintPure, Category = "Inventory") int32 CapacityFor(FName ItemId) const;
	// 新鲜度感知版容量/入包（储物箱互转交接用，非蓝图接口）：
	// IncomingFreshness 为入包件真实新鲜度（-1=无概念按新鲜
	// 档），合并条件加腐败组件 CanMergeStacks 同档判定；
	// AddItemWithFreshness 落格后由调用方按落格 diff 精确
	// SetSlotFreshness 交接（平行数组口径，见 Docs/FoodSpoilage.md）。
	int32 CapacityForWithFreshness(FName ItemId, float IncomingFreshness) const;
	int32 AddItemWithFreshness(FName ItemId, int32 Count, float IncomingFreshness);
	// 最近一次 UseItemInSlot 被伤势预判拦截的原因（骨折需
	// 夹板/已在恢复期不消耗时写入，成功或其它失败清空）：
	// 背包面板状态行与快捷栏 Toast 共用此文案，不各编一份。
	UFUNCTION(BlueprintPure, Category = "Inventory")
	FString GetLastUseFailureMessage() const { return LastUseFailureMessage; }
	// 最近一次 UseItemInSlot 成功文案（涂层剂涂覆、罐头
	// 空罐回收等非常规消耗品写入，如「已涂毒涂层（12 击）」
	// 「空罐已回收：玻璃罐 x1」；普通消耗品
	// 成功为空、失败清空）：背包状态行与快捷栏 Toast 共用。
	UFUNCTION(BlueprintPure, Category = "Inventory")
	FString GetLastUseSuccessMessage() const { return LastUseSuccessMessage; }

	// 一组材料是否齐全 / 原子扣除（制作、建造共用，失败不扣任何一项）。
	UFUNCTION(BlueprintPure, Category = "Inventory")
	bool HasItems(const TArray<FLDItemAmount>& Costs) const;
	UFUNCTION(BlueprintCallable, Category = "Inventory")
	bool ConsumeItems(const TArray<FLDItemAmount>& Costs);
	UFUNCTION(BlueprintCallable, Category = "Inventory")
	void GrantItems(const TArray<FLDItemAmount>& Items); // 奖励/返还：装不下的部分进 PendingOverflow
	UFUNCTION(BlueprintPure, Category = "Inventory")
	TArray<FLDItemAmount> GetPendingOverflow() const { return PendingOverflow; }

	// ---- 带耐久单件（护甲卸下返还 / 地面掉落拾回）----
	// 单件入包并保留耐久：独占第一个空格（Count=1），永不与已有
	// 堆叠/不同耐久合并；受空格与负重双限，装不下返回 false 且
	// 不改任何数据。Durability<0 退化为普通入包 1 件（无耐久概念）；
	// Durability==0（已损坏）拒绝入包返回 false，损坏件不进背包。
	UFUNCTION(BlueprintCallable, Category = "Inventory")
	bool AddItemWithDurability(FName ItemId, float Durability);
	// 返还专用：装不下进带耐久溢出暂存（随存档 v8 落盘、腾空自动
	// 补发，耐久不丢）。返回 true=已直接入包，false=已暂存待补发
	// （UI 据此提示「背包已满」）；Durability<=0 时不返还也不暂存，
	// 返回 false（损坏自动卸下不返还的口径在调用方已保证，此为兜底）。
	UFUNCTION(BlueprintCallable, Category = "Inventory")
	bool GrantItemWithDurability(FName ItemId, float Durability);
	// 从指定格取出 1 件（穿戴护甲用）：输出物品与该格耐久
	// （-1=无耐久概念，穿戴按满耐久）。只动指定格、不跨堆叠，
	// 保证穿上的正是玩家选中的那件及其耐久。空格/越界返回 false。
	// 脏数据下带耐久格 Count>1 时取出件耐久输出 -1、耐久留在原格，
	// 防同一耐久复制成两件（正常写入恒 Count==1，不会走到）。
	UFUNCTION(BlueprintCallable, Category = "Inventory")
	bool TakeOneFromSlot(int32 SlotIndex, FName& OutItemId, float& OutDurability);
	// 领取丢弃交接耐久（地面掉落物 InitDiscardedDrop/MergeAmount 在
	// OnItemDiscarded 广播同步期间调用）：命中同 ItemId 的待交接项
	// 则移除并输出耐久返回 true。待交接项只在丢弃广播期间存在，
	// 广播结束未被领取即清除（生成失败时主角 GrantItems 返还会
	// 自动带回耐久，见 GrantItems 实现），不会串到下一次丢弃。
	static bool ClaimDiscardedDurability(FName ItemId, float& OutDurability);

	UFUNCTION(BlueprintPure, Category = "Inventory")
	TArray<FLDItemStack> GetSlots() const { return Slots; } // 按值返回：BlueprintPure const 引用返回 UHT 把握低，蓝图侧本就拷贝

	// 死亡遗物包抽取（集成批）：把全部背包格子 + 两种溢出暂存
	// 一次性抽进 OutItems 并清空本组件（格子全空、快捷栏绑定
	// 全清 -1、溢出暂存清零），防死亡掉落与背包残留复制同一批
	// 物品；溢出暂存是玩家已拥有但未进格的物品，一并入包不吞、
	// 也不在清包后被 TryFlushOverflow 自动补回。死亡规则：背包
	// 全部物品掉落（含任务物品/带耐久件，耐久原样保留），已穿
	// 护甲与手持武器不在背包格内、不在此抽取范围。返回是否抽到
	// 任何物品（空包返回 false 且不广播）。抽取后广播背包/快捷
	// 栏变化并标存档脏，HUD 事件驱动回刷。
	bool ExtractAllItemsForDeathCache(TArray<FLDItemStack>& OutItems);

	// ---- 按格操作（背包面板用；只动指定格，不跨堆叠扣）----
	// 使用指定格消耗品：扣该格 1 并把效果加到拥有者的生存组件。
	// 非 bUsableFromHotbar / 空格 / 无生存组件返回 false 且不扣。
	UFUNCTION(BlueprintCallable, Category = "Inventory")
	bool UseItemInSlot(int32 SlotIndex);
	// 从指定格丢弃 Count 件（钳到该格现有数量），返回实际移除数。
	// 不可丢弃物品（FLDItemDef::bDroppable=false，如任务物品）返回 0 且不扣。
	// 移除成功后广播 OnItemDiscarded(ItemId, 实际数)：主角监听它在身前
	// 生成地面掉落物（ALDPlayerCharacter::SpawnDiscardedDrop），UI 调用点
	// 无需改；本组件仍不直接耦合场景/掉落物类。带耐久单件整格丢弃时
	// 耐久经 ClaimDiscardedDurability 交接给掉落物，拾回不重置。
	UFUNCTION(BlueprintCallable, Category = "Inventory")
	int32 DiscardFromSlot(int32 SlotIndex, int32 Count);
	// 从指定格扣除 Count 件（钳到该格现有数量），返回实际扣
	// 除数。只动指定格、不跨堆叠（与 RemoveItem 全包扣除不
	// 同），不广播 OnItemDiscarded、不生成掉落物——鞍袋/储物
	// 互转等「物品去向已由调用方落定」的按格扣除用它，保证
	// 扣的正是玩家点的那一格（快捷栏绑定的靠前堆不被误扣）。
	// 带耐久单件整格扣完时耐久随格清除（调用方须已把耐久
	// 交接出去，如先 TakeOneFromSlot）；部分扣带耐久格（脏
	// 数据 Count>1）耐久留原格。空格/越界/Count<=0 返回 0。
	UFUNCTION(BlueprintCallable, Category = "Inventory")
	int32 RemoveFromSlot(int32 SlotIndex, int32 Count);
	// 拆分堆叠：从源格拆 Amount 件到第一个空格，返回新堆所在格（失败 -1）。
	// 带耐久单件不可拆（恒 1 件，拆分会复制耐久），直接返回 -1。
	// 源格至少留 1（Amount 须 1..源格数量-1，且不超过单格上限）；
	// 无空格/数量非法/空格或越界返回 -1 且不改任何数据（原子校验后才动）。
	// 快捷栏绑定存的是背包格子索引（HotbarSlots，下标->格，-1 空），
	// 本操作不移动源格，故指向源格的已有绑定原样有效、不串格；
	// 新堆不自动绑快捷栏（若目标空格此前被显式 BindHotbar 绑过，
	// 新堆会经该绑定显形，与 AddItem 填空格口径一致）。
	// 总件数/负重不变，不触发溢出补入。
	UFUNCTION(BlueprintCallable, Category = "Inventory")
	int32 SplitStack(int32 SlotIndex, int32 Amount);
	// 一键整理全包：先合并同种可堆叠（按单格上限重新分堆），再按
	// 分类（ELDItemCategory 枚举序：原材料/消耗品/工具武器/建造
	// 套件/任务物品/杂项，未知定义垫底）→物品 Id→数量降序排到
	// 前部，空格全部沉底。带耐久单件（Durability>=0）永不合并、
	// 保持独立格（同 Id 不同耐久各占一格，耐久高者靠前）；
	// 未知定义堆叠不合并、原样保留（防脏数据被整理吞掉）。
	// 任务物品（bDroppable=false）只挪位置、不改不可丢规则。
	// 快捷栏绑定存的是格子索引（HotbarSlots），整理会移动物品，
	// 故绑定按物品跟随重映射：绑定的格整理后指向同物品所在格
	// （被合并掉的堆指向合并后的主堆；带耐久件指向其本身那格；
	// 绑定空格指向整理后的空格，不串到别的物品上）。选中格
	// （SelectedHotbar）不变，手边物品随绑定走。
	// 合并腾出的空格会触发溢出暂存补入（同 RemoveItem 口径）。
	// 返回是否真的变动了格子顺序/堆叠：空包、单格、或整理后与
	// 现状完全一致时返回 false 且不广播、不动绑定；变动时广播
	// OnInventoryChanged（Delta 0，不发增减事件），绑定索引有变
	// 再广播 OnHotbarChanged 供 HUD 回刷，并标存档脏。存档不升版：
	// 格子顺序与绑定本就在现有落盘字段内。
	UFUNCTION(BlueprintCallable, Category = "Inventory")
	bool SortInventory();

	// ---- 快捷栏 ----
	UFUNCTION(BlueprintCallable, Category = "Inventory|Hotbar")
	bool BindHotbar(int32 HotbarIndex, int32 SlotIndex);
	UFUNCTION(BlueprintCallable, Category = "Inventory|Hotbar")
	void SelectHotbar(int32 HotbarIndex);
	// 交换两个快捷格的背包格绑定（触屏快捷栏拖拽换位落点）：
	// 只换 HotbarSlots 两项，选中格位置不变（手边物品随绑定走）；
	// 越界/同格返回 false 且不广播，成功广播 OnHotbarChanged
	// （带当前选中格）供 HUD 事件驱动回刷，并标存档脏。
	UFUNCTION(BlueprintCallable, Category = "Inventory|Hotbar")
	bool SwapHotbarBindings(int32 HotbarIndexA, int32 HotbarIndexB);
	UFUNCTION(BlueprintPure, Category = "Inventory|Hotbar")
	int32 GetSelectedHotbar() const { return SelectedHotbar; }
	UFUNCTION(BlueprintPure, Category = "Inventory|Hotbar")
	FLDItemStack GetHotbarStack(int32 HotbarIndex) const;
	// 快捷格绑定的背包格索引（-1 = 未绑/越界）。HUD 快捷栏
	// 腐败标色按此格查腐败组件 GetSlotBand，同一背包格绑多处
	// 时每处都查得到（FindHotbarIndexForSlot 反查只给首处）。
	UFUNCTION(BlueprintPure, Category = "Inventory|Hotbar")
	int32 GetHotbarBoundSlot(int32 HotbarIndex) const;
	// 使用当前选中格物品：消耗品扣 1 并把效果加到拥有者的生存组件。
	UFUNCTION(BlueprintCallable, Category = "Inventory|Hotbar")
	bool UseSelectedHotbarItem();
	// 反查：背包格绑在哪个快捷格（-1 = 未绑/空格）；同一格绑多处时返回首个。
	// 背包 UI 标「已装备/已在快捷栏」用；与 GetSelectedHotbar() 相等即当前手边。
	UFUNCTION(BlueprintPure, Category = "Inventory|Hotbar")
	int32 FindHotbarIndexForSlot(int32 SlotIndex) const;

	// ---- 旧口径桥接（ALDPlayerCharacter.Inventory / 旧存档 TMap）----
	TMap<FName, int32> ExportToLegacyMap() const;
	void ImportFromLegacyMap(const TMap<FName, int32>& Legacy);

	// ---- 存档 ----
	FLDInventorySaveData ExportState() const;
	void ImportState(const FLDInventorySaveData& Data);
	virtual void ExportToSave(ULDSaveGameEx* Save) const override;
	virtual void ImportFromSave(const ULDSaveGameEx* Save) override;

protected:
	virtual void BeginPlay() override;

private:
	TArray<FLDItemStack> Slots;
	TArray<int32> HotbarSlots; // 下标->背包格，-1 空
	int32 SelectedHotbar = 0;
	float CachedWeight = 0.f;
	TArray<FLDItemAmount> PendingOverflow;
	// 带耐久单件溢出暂存（每项恒 Count==1、Durability>=0）：
	// 与 PendingOverflow 分开存，FLDItemAmount 无耐久字段，混存会丢耐久。
	TArray<FLDItemStack> PendingOverflowStacks;

	void EnsureInitialized();
	void RecalcWeight();
	void NotifyChanged(FName ItemId, int32 Delta);
	void TryFlushOverflow(); // 腾出空间后把溢出补进背包
	// 拥有者的食物腐败组件（合并同档判定/食用修正用；
	// 无组件返回 nullptr，旧行为不变）。每次查不缓存：
	// AddItem 非高频路径，FindComponentByClass 开销可忽略。
	ULDFoodSpoilageComponent* ResolveSpoilage() const;
	FString LastUseFailureMessage;
	FString LastUseSuccessMessage;
};

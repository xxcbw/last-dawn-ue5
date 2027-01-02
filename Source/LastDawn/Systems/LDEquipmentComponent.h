#pragma once
#include "CoreMinimal.h"
#include "Components/ActorComponent.h"
#include "Systems/LDItemTypes.h"
#include "Systems/LDSystemSaveData.h"
#include "Systems/LDSystemSerializable.h"
#include "LDEquipmentComponent.generated.h"

// ============================================================================
// 护甲装备组件：头 / 身 / 腿三槽，装备/卸下、总防御减伤、耐久损耗与损坏、
// 装备变更委托、存档导出/导入。
// - 手机口径：无 Tick，纯事件驱动（装备/卸下/损坏/耐久变化才广播），
//   减伤是纯函数计算，受击时由 ULDDamageReceiverComponent 集成调用，
//   不常驻轮询、不持有场景引用。
// - 物品表现状：LDItemTypes 内置默认表已按本组件
//   约定 Id 补齐 16 件护甲行（布衣/皮革/丝绸内衬皮甲/废铁四件套 + 防辐射服
//   HazmatSuit + 迷彩套 CamoCap/CamoJacket/CamoPants，Category=Tool、
//   MaxStack=1），护甲可正常入背包；FLDItemDef 仍无护甲类别/槽位/
//   防御字段，槽位/防御/耐久上限以本组件静态默认护甲表为准（见
//   LDEquipmentComponent.cpp DefaultArmorDefs）。策划也可在蓝图上用
//   ArmorDefOverrides 覆盖/新增护甲定义，不必改代码。
// - 本组件只管「已装备状态」，不扣/不返背包物品：装备前从背包扣除、
//   卸下/替换后返还背包由集成层（主角/UI）负责；返还耐久经背包格
//   单件耐久字段保留（FLDItemStack::Durability，存档 v8），穿戴时
//   集成层读格子耐久传入 EquipArmorWithDurability，见文件末尾接线。
// ============================================================================

// 护甲槽位。Head/Body/Legs 的数值即内部数组与存档数组的下标，勿重排。
UENUM(BlueprintType)
enum class ELDArmorSlot : uint8
{
	Head, // 头
	Body, // 身
	Legs, // 腿
	None  // 非护甲 / 无槽位（校验失败时用）
};

// 一件护甲的静态定义（防御与耐久上限）。槽位由定义决定，
// 装备时自动落到对应槽，不接受调用方指定槽位，避免头盔穿到腿上。
USTRUCT(BlueprintType)
struct LASTDAWN_API FLDArmorDef
{
	GENERATED_BODY()
	UPROPERTY(EditAnywhere, BlueprintReadWrite) ELDArmorSlot Slot = ELDArmorSlot::None;
	// 防御点数（不是百分比）：三槽相加为总防御，减伤比例见
	// ULDEquipmentComponent::ComputeReductionFraction 的递减公式。
	UPROPERTY(EditAnywhere, BlueprintReadWrite, meta = (ClampMin = "0")) float Defense = 0.f;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, meta = (ClampMin = "1")) float MaxDurability = 100.f;
	// 辐射防护系数 0~1（防辐射服 HazmatSuit=0.65，其余护甲 0）：
	// 穿戴期间经 RefreshRadiationProtection 上报辐射区共享
	// 防护（ALDRadiationZone 静态口，来源 EquipmentArmor），
	// 实际累积 = 速率 * (1 - 合成系数)。超界值上报时钳制。
	UPROPERTY(EditAnywhere, BlueprintReadWrite, meta = (ClampMin = "0.0", ClampMax = "1.0")) float RadiationProtection = 0.f;
};

// 某槽当前装备状态（空槽 ItemId=None、耐久 0）。
USTRUCT(BlueprintType)
struct LASTDAWN_API FLDEquippedArmor
{
	GENERATED_BODY()
	UPROPERTY(BlueprintReadOnly) FName ItemId = NAME_None;
	UPROPERTY(BlueprintReadOnly) float CurrentDurability = 0.f;
	UPROPERTY(BlueprintReadOnly) float MaxDurability = 0.f;
	bool IsEmpty() const { return ItemId.IsNone(); }
};

// 存档结构 FLDArmorSlotSaveData / FLDEquipmentSaveData 在
// LDSystemSaveData.h（v6 起 ULDSaveGameEx.EquipmentData 落盘，
// 旧档无字段反序列化保留默认空槽，兼容旧档）。

// 装备变更：槽位 + 旧物品 + 新物品（任一可为 None，如卸下时新=None、
// 损坏自动卸下时新=None）。UI/外观层绑它刷新，不轮询。
DECLARE_DYNAMIC_MULTICAST_DELEGATE_ThreeParams(FOnLDEquipmentChanged, ELDArmorSlot, Slot, FName, OldItemId, FName, NewItemId);
// 护甲耐久耗尽损坏并已自动卸下（在对应的 OnEquipmentChanged 之前广播；
// 物品不返还背包，损坏即消失）。已接线（2027-01-01）：主角据此播
// 损坏音（复用音频目录 CombatHit 槽降调）、背包面板状态行警示提示，
// 随后 OnEquipmentChanged 隐藏主角身上该槽护甲表现件。
DECLARE_DYNAMIC_MULTICAST_DELEGATE_TwoParams(FOnLDArmorBroken, ELDArmorSlot, Slot, FName, ItemId);
// 耐久变化（受击损耗/修理）：当前值 + 上限，UI 耐久条事件驱动刷新。
DECLARE_DYNAMIC_MULTICAST_DELEGATE_ThreeParams(FOnLDArmorDurabilityChanged, ELDArmorSlot, Slot, float, CurrentDurability, float, MaxDurability);

UCLASS(ClassGroup = (LastDawn), meta = (BlueprintSpawnableComponent))
class LASTDAWN_API ULDEquipmentComponent : public UActorComponent, public ILDSystemSerializable
{
	GENERATED_BODY()
public:
	ULDEquipmentComponent();

	// 减伤硬上限：无论防御堆多高、MaxDamageReductionFraction 配多大，
	// 减伤比例都不超过它，避免无敌。纯函数内部强制钳制。
	static constexpr float HardMaxReductionFraction = 0.9f;

	// 物品定义表（可选，与背包组件共用同一张）：预留字段，当前不参与
	// 判定——FLDItemDef 尚无护甲字段，护甲定义以 ArmorDefOverrides 与
	// 内置默认表为准；物品表补齐护甲字段后在此处接入查表。
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Equipment")
	UDataTable* ItemTable = nullptr;

	// 护甲定义覆盖/新增（键=物品 Id）：优先于内置默认表。
	// 定义不合法（Slot=None / MaxDurability<=0 / Defense<0）时该物品
	// 视为非护甲，装备返回 false，不崩。
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Equipment")
	TMap<FName, FLDArmorDef> ArmorDefOverrides;

	// 减伤公式常数：减伤比例 = 总防御 / (总防御 + 本值)，边际递减。
	// 默认 60：布衣三件套（总防御 16）约减伤 21%，皮革三件套（24）
	// 约 29%，废铁三件套（32）约 35%。
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Equipment", meta = (ClampMin = "1"))
	float DefenseScaleConstant = 60.f;
	// 减伤比例上限（默认档口径 0.75；再被 HardMaxReductionFraction 钳制）。
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Equipment", meta = (ClampMin = "0.0", ClampMax = "0.9"))
	float MaxDamageReductionFraction = 0.75f;
	// 受击耐久损耗系数：每件已装备护甲损耗 =
	// 被吸收伤害 * 本系数 / 已装备件数（见 ApplyHitDurabilityLoss）。
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Equipment", meta = (ClampMin = "0"))
	float DurabilityLossPerAbsorbedPoint = 0.5f;

	UPROPERTY(BlueprintAssignable, Category = "Equipment") FOnLDEquipmentChanged OnEquipmentChanged;
	UPROPERTY(BlueprintAssignable, Category = "Equipment") FOnLDArmorBroken OnArmorBroken;
	UPROPERTY(BlueprintAssignable, Category = "Equipment") FOnLDArmorDurabilityChanged OnArmorDurabilityChanged;

	// ---- 护甲定义查询 ----
	// 内置默认护甲表（约定 Id 已登记物品表，见文件头说明）。
	static const TMap<FName, FLDArmorDef>& DefaultArmorDefs();
	// 查护甲定义：ArmorDefOverrides 优先，其次内置默认表。
	// 未知 Id / 非护甲物品 / 定义不合法返回 false，OutDef 不保证有效。
	UFUNCTION(BlueprintPure, Category = "Equipment")
	bool FindArmorDef(FName ItemId, FLDArmorDef& OutDef) const;
	UFUNCTION(BlueprintPure, Category = "Equipment")
	bool IsArmorItem(FName ItemId) const;
	// 该物品应落的槽位；非护甲返回 false 且 OutSlot=None。
	UFUNCTION(BlueprintPure, Category = "Equipment")
	bool GetArmorSlotForItem(FName ItemId, ELDArmorSlot& OutSlot) const;

	// ---- 装备 / 卸下 ----
	// 按物品 Id 装备（满耐久），自动落到定义槽位；同槽已有护甲则替换
	// （旧件去向由集成层经 OnEquipmentChanged 的 OldItemId 处理，
	// 本组件不返还背包）。非护甲/未知 Id 返回 false 且不改任何状态。
	// 注意：同 Id 重复装备等于换一件新的满耐久，集成层须先从背包
	// 扣除该物品再调用，防止免费刷新耐久。
	UFUNCTION(BlueprintCallable, Category = "Equipment")
	bool EquipArmor(FName ItemId);
	// 同上，但指定起始耐久（钳到 0..上限；<=0 视为已损坏，返回 false）。
	// 读档/从背包拿回旧护甲时用。
	UFUNCTION(BlueprintCallable, Category = "Equipment")
	bool EquipArmorWithDurability(FName ItemId, float Durability);
	// 卸下指定槽（空槽返回 false）。卸下物品的 Id/耐久请在调用前用
	// GetEquippedArmor 取，返还背包由集成层负责。
	UFUNCTION(BlueprintCallable, Category = "Equipment")
	bool UnequipArmor(ELDArmorSlot Slot);
	// 卸下全部（死亡/重置用），逐槽广播 OnEquipmentChanged。
	UFUNCTION(BlueprintCallable, Category = "Equipment")
	void UnequipAllArmor();

	UFUNCTION(BlueprintPure, Category = "Equipment")
	FLDEquippedArmor GetEquippedArmor(ELDArmorSlot Slot) const;
	UFUNCTION(BlueprintPure, Category = "Equipment")
	FName GetEquippedItemId(ELDArmorSlot Slot) const;
	UFUNCTION(BlueprintPure, Category = "Equipment")
	bool IsSlotOccupied(ELDArmorSlot Slot) const;
	UFUNCTION(BlueprintPure, Category = "Equipment")
	int32 GetEquippedCount() const;

	// ---- 防御 / 减伤（供 ULDDamageReceiverComponent 集成调用）----
	// 三槽防御之和（耐久未耗尽前全额生效，损坏自动卸下后即失效）。
	UFUNCTION(BlueprintPure, Category = "Equipment")
	float GetTotalDefense() const;
	// 当前减伤比例 0..HardMaxReductionFraction。
	UFUNCTION(BlueprintPure, Category = "Equipment")
	float GetDamageReductionFraction() const;
	// 纯函数：按当前装备把一次入射伤害折算为实际伤害，不扣耐久、
	// 不改状态。DamageReceiver 在扣血前调用它，再调用
	// ApplyHitDurabilityLoss(入射伤害) 结算耐久。
	UFUNCTION(BlueprintPure, Category = "Equipment")
	float MitigateDamage(float IncomingDamage) const;
	// 把当前三槽辐射防护合成（1 - Π(1 - 各件)，与辐射区多
	// 来源合成同口径）上报辐射区共享状态。穿/卸/损坏/读档
	// 内部自动调用；重生清防护后由 GameMode 再调一次重报
	// 仍穿着的防辐射服。无防护时上报 0 即移除本来源贡献。
	UFUNCTION(BlueprintCallable, Category = "Equipment")
	void RefreshRadiationProtection();

	// 纯函数式减伤公式（无组件状态，可单测/供其他系统复用）：
	// 比例 = TotalDefense / (TotalDefense + DefenseScale)，
	// 再钳到 [0, min(MaxReduction, HardMaxReductionFraction)]。
	// 入参异常（负防御/非正 Scale/负伤害）一律钳到安全值，不崩、不无敌。
	UFUNCTION(BlueprintPure, Category = "Equipment")
	static float ComputeReductionFraction(float TotalDefense, float DefenseScale, float MaxReductionFraction);
	UFUNCTION(BlueprintPure, Category = "Equipment")
	static float ComputeMitigatedDamage(float IncomingDamage, float TotalDefense, float DefenseScale, float MaxReductionFraction);

	// ---- 耐久 ----
	// 受击结算：按被吸收的伤害（入射 - 折算后）均摊损耗到每件
	// 已装备护甲，耗尽者自动卸下并广播 OnArmorBroken。
	// 返回本次损坏件数。无护甲/入射<=0 时返回 0 且不改状态。
	// 集成顺序：Final = MitigateDamage(Raw); 扣血 Final;
	// ApplyHitDurabilityLoss(Raw)。
	UFUNCTION(BlueprintCallable, Category = "Equipment")
	int32 ApplyHitDurabilityLoss(float IncomingDamage);
	// 直接损耗指定槽耐久（环境伤害/技能用）；耗尽自动卸下。
	// 空槽/Amount<=0 返回 false。
	UFUNCTION(BlueprintCallable, Category = "Equipment")
	bool DamageArmorSlot(ELDArmorSlot Slot, float Amount);
	// 修理指定槽（钳到上限）；空槽/Amount<=0/已满返回 false。
	UFUNCTION(BlueprintCallable, Category = "Equipment")
	bool RepairArmorSlot(ELDArmorSlot Slot, float Amount);
	// 修理全部已装备护甲（每件 Amount 点），返回实际修理件数。
	UFUNCTION(BlueprintCallable, Category = "Equipment")
	int32 RepairAllArmor(float AmountPerPiece);

	// ---- 存档 ----
	FLDEquipmentSaveData ExportState() const;
	// 导入：先清空再逐槽校验恢复（未知 Id/槽位与定义不符/耐久<=0
	// 的条目跳过，防坏档串槽）；只广播实际变化的槽，不标存档脏
	// （读档本身不是状态变更）。
	void ImportState(const FLDEquipmentSaveData& Data);
	// ILDSystemSerializable：存档子系统统一收集/分发（与背包等组件
	// 同口径，读档顺序在背包之后由子系统其余组件统一分发保证，
	// 本组件恢复不依赖背包内容）。
	virtual void ExportToSave(ULDSaveGameEx* Save) const override;
	virtual void ImportFromSave(const ULDSaveGameEx* Save) override;

protected:
	virtual void BeginPlay() override;

private:
	// 下标 = ELDArmorSlot（Head/Body/Legs），恒 3 项。
	TArray<FLDEquippedArmor> Equipped;

	static bool IsValidSlot(ELDArmorSlot Slot);
	static int32 SlotIndex(ELDArmorSlot Slot);
	void EnsureInitialized();
	// 统一改槽入口：广播 OnEquipmentChanged，bMarkDirty 时标存档脏。
	void SetSlotState(ELDArmorSlot Slot, const FLDEquippedArmor& NewState, bool bMarkDirty);
};

// ============================================================================
// 集成接线点（主线做，本文件不改其他文件）：
// 1. 主角 ALDPlayerCharacter 挂 ULDEquipmentComponent（与背包/生存/
//    DamageReceiver 并列），ItemTable 与背包共用同一张表。
// 2. ULDDamageReceiverComponent::ApplyDamageInfo 扣血前：若拥有者有
//    本组件，FinalDamage = Equipment->MitigateDamage(FinalDamage)
//    （放在弱点/抗性之后、扣血之前；DoT 是否吃护甲由集成决定，
//    建议 DoT 不吃、只吃直击），扣血后调
//    Equipment->ApplyHitDurabilityLoss(减伤前伤害)。
//    注意 ApplyDamageWithoutReceiver 直扣路径不经此组件，玩家被
//    感染者直扣时护甲不生效，集成时需一并处理或明确接受。
// 3. 存档：已接通（2026-12-31）。ULDSaveGameEx.EquipmentData +
//    SaveVersion v6，本组件实现 ILDSystemSerializable，存档子系统
//    自动收集/分发，旧档默认空槽兼容。
// 4. 物品表已按约定 Id 补 FLDItemDef 行（图标走 T_Icon_<ItemId>
//    约定路径）；制作配方/掉落来源仍待补，否则玩家拿不到护甲。
// 5. UI：已接通（背包面板 ULDBackpackWidget 顶部护甲条三槽 +
//    详情「穿戴护甲」）。穿戴 TakeOneFromSlot 取选中格及其耐久、
//    EquipArmorWithDurability 穿上（格耐久 -1 按满耐久）；替换/卸下
//    旧件 GrantItemWithDurability 带当前耐久返还（背包满进带耐久
//    溢出暂存不丢、耐久不刷满）；损坏自动卸下不返还（物品消失）。
// 6. 外观与损坏反馈已接通（2027-01-01）：主角 ALDPlayerCharacter
//    绑 OnEquipmentChanged 按槽显隐/染色身上片体护甲表现件（布衣
//    橄榄布色/废铁锈铁色+额前板；防辐射服躯干改染暗黄并叠头罩/
//    面罩/滤毒罐/密封条/背部气瓶专属件、头罩盖住头槽表现件，
//    卸下/损坏整套消失；无碰撞无阴影、根组件相对偏移、
//    待骨骼网格导入后蓝图改挂骨骼校准），绑 OnArmorBroken 播
//    损坏音（CombatHit 槽降调、独立节流键）；背包面板绑
//    OnArmorBroken 在状态行警示提示。未编译、未真机验。
// ============================================================================

#pragma once
#include "CoreMinimal.h"
#include "Components/ActorComponent.h"
#include "Combat/LDCombatTypes.h" // ELDWeaponType（枪/弓/近战适用性判定）
#include "Systems/LDItemTypes.h" // FLDItemAmount（修理造价）/ LDItems 材料 Id
#include "LDWeaponModComponent.generated.h"

class ALDWeaponBase;

// ============================================================================
// 武器配件改装组件（对标《明日之后》武器配件）：瞄具/枪口/弹匣/握把四槽，
// 按 WeaponId 保存改装方案，切武器自动套用对应方案（方案跟武器走、不跟槽位走）。
// - 手机口径：无 Tick、纯事件驱动；汇总修正只在装/卸/查询时算（四槽乘加，
//   开销可忽略），不常驻轮询、不持有场景/武器 Actor 引用。
// - 属性口径：修正字段只映射 ULDWeaponData 真实存在的字段（BaseDamage /
//   HeadshotMultiplier / FireInterval / ReloadSeconds / MagazineSize /
//   SpreadDegrees / Range / FullDamageRange / StaggerPower /
//   KnockbackImpulse / StaminaCost / DurabilityPerUse / MeleeArcHalfAngle）。
//   工程现无暴击率、后坐力、枪声警戒半径字段，本系统不编造：
//   「后坐」手感以 SpreadDegrees（散布）承载，「暴击」以 HeadshotMultiplier
//   加区承载；消音器降噪待对应字段落地后再加（见
//   Docs/WeaponMods.md「未做/待字段」）。瞄具开镜倍率已落地
//   （FLDWeaponModDef::OpticMagnification，ULDScopeWidget 消费）。
// - 适用性：枪械四槽全开；弓与近战只允许握把槽的缠带类配件
//   （FLDWeaponModDef::bAllowBow / bAllowMelee），瞄具/枪口/弹匣对弓与
//   近战一律拒绝安装，不出现「石斧装 4 倍镜」。
// - 背包口径：装配件从拥有者背包（ULDInventoryComponent）扣 1 件，卸下/
//   替换旧件经 GrantItems 返还（背包满进 PendingOverflow 暂存、腾空自动
//   补发，不吞物）；拥有者无背包组件时装/卸直接失败，不凭空变出/吞掉配件。
//   同一配件装到多把武器需多件实物（每把武器方案各占 1 件），与《明日
//   之后》配件跟枪走的口径一致。
// - 物品表：10 件配件已登记 LDItemTypes 内置默认表（v17 集成，
//   配方/游商/图标同批）；本组件定义表（DefaultModDefs）管槽位/数值。
// - 存档：v17 ULDSaveGameEx.WeaponModData，存档子系统显式收集/恢复
//   （不实现 ILDSystemSerializable，防双写；旧档 <17 跳过）。
// - 武器修理（工作台修当前武器耐久，Docs/WeaponRepair.md）：武器
//   耐久本体在 ALDWeaponBase::Durability / ULDWeaponData::MaxDurability
//   （归零损坏不可用、低于钝刃阈值伤害打折，均已实现），本组件只
//   管计价与扣料回满：须在工作台旁（制作组件站登记）、材料按耐久
//   缺口比例向上取整、ConsumeItems 原子扣（不足不扣不假成功）、
//   ALDWeaponBase::Repair 回满。耐久随既有武器槽存档落盘
//   （FLDWeaponSlotSaveData::Durability），修理不新增存档字段、
//   只标脏。入口在改装面板修理行（ULDWeaponModWidget）。
// ⚠️ 未编译验证（本机无 UE5/无显卡），首次在装有 UE5.5 的电脑上编译时
// 需修可能的报错；数值未经真机手玩。
// ============================================================================

// 配件槽位。Optic/Muzzle/Magazine/Grip 的数值即方案数组与存档数组的
// 下标（0/1/2/3），勿重排。
UENUM(BlueprintType)
enum class ELDWeaponModSlot : uint8
{
	Optic,    // 瞄具（红点/4 倍镜）
	Muzzle,   // 枪口（消音器/补偿器）
	Magazine, // 弹匣（扩容/快速/弹鼓）
	Grip,     // 握把（垂直握把/激光指示器/防滑缠带；弓与近战唯一开放槽）
	None      // 非配件 / 无槽位（校验失败时用）
};

// 一组属性修正（单件配件的修正与四槽汇总共用同一结构）。
// 乘区字段默认 1.0（多件相乘），加区字段默认 0（多件相加）；汇总后统一
// 钳制（见 ULDWeaponModComponent::AggregateModifiers 与各 Hard* 常量），
// 防止配件叠出无敌数值。每个字段注释标明落到 ULDWeaponData 的哪个字段。
USTRUCT(BlueprintType)
struct LASTDAWN_API FLDWeaponModModifiers
{
	GENERATED_BODY()
	// 乘区 -> ULDWeaponData::BaseDamage（经 ALDWeaponBase::GetEffectiveDamage 注入）
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "WeaponMod") float DamageMultiplier = 1.f;
	// 加区 -> ULDWeaponData::HeadshotMultiplier（爆头倍率直接加，如 +0.25）
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "WeaponMod") float HeadshotMultiplierAdd = 0.f;
	// 乘区 -> ULDWeaponData::FireInterval（<1 更快；射速的真实承载字段）
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "WeaponMod") float FireIntervalMultiplier = 1.f;
	// 乘区 -> ULDWeaponData::ReloadSeconds（<1 换弹更快）
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "WeaponMod") float ReloadSecondsMultiplier = 1.f;
	// 乘区 -> ULDWeaponData::MagazineSize（与下方加区同用：先加后乘再取整）
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "WeaponMod") float MagazineSizeMultiplier = 1.f;
	// 加区 -> ULDWeaponData::MagazineSize（发数，如扩容 +10）
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "WeaponMod") int32 MagazineSizeAdd = 0;
	// 乘区 -> ULDWeaponData::SpreadDegrees（<1 更聚拢；「后坐/稳定性」手感承载）
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "WeaponMod") float SpreadDegreesMultiplier = 1.f;
	// 乘区 -> ULDWeaponData::Range 与 FullDamageRange（同倍率缩放，衰减形状不变）
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "WeaponMod") float RangeMultiplier = 1.f;
	// 乘区 -> ULDWeaponData::StaggerPower（硬直值）
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "WeaponMod") float StaggerPowerMultiplier = 1.f;
	// 乘区 -> ULDWeaponData::KnockbackImpulse（击退冲量）
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "WeaponMod") float KnockbackMultiplier = 1.f;
	// 乘区 -> ULDWeaponData::StaminaCost（近战/拉弓体力，<1 更省）
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "WeaponMod") float StaminaCostMultiplier = 1.f;
	// 乘区 -> ULDWeaponData::DurabilityPerUse（<1 更耐用）
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "WeaponMod") float DurabilityPerUseMultiplier = 1.f;
	// 加区 -> ULDWeaponData::MeleeArcHalfAngle（度，近战挥砍扇形半角）
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "WeaponMod") float MeleeArcHalfAngleAdd = 0.f;

	// 是否为恒等修正（无配件/方案为空）：武器集成可据此跳过注入分支。
	bool IsIdentity() const
	{
		return DamageMultiplier == 1.f && HeadshotMultiplierAdd == 0.f
			&& FireIntervalMultiplier == 1.f && ReloadSecondsMultiplier == 1.f
			&& MagazineSizeMultiplier == 1.f && MagazineSizeAdd == 0
			&& SpreadDegreesMultiplier == 1.f && RangeMultiplier == 1.f
			&& StaggerPowerMultiplier == 1.f && KnockbackMultiplier == 1.f
			&& StaminaCostMultiplier == 1.f && DurabilityPerUseMultiplier == 1.f
			&& MeleeArcHalfAngleAdd == 0.f;
	}
};

// 一件配件的静态定义（槽位 + 适用武器类型 + 属性修正）。
// 槽位由定义决定，安装时自动落到对应槽，不接受调用方指定槽位，
// 避免弹匣装到瞄具位。ItemId 同时是背包物品 Id（集成阶段登记物品表）。
USTRUCT(BlueprintType)
struct LASTDAWN_API FLDWeaponModDef
{
	GENERATED_BODY()
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "WeaponMod") FName ItemId = NAME_None;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "WeaponMod") FText DisplayName;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "WeaponMod") ELDWeaponModSlot Slot = ELDWeaponModSlot::None;
	// 适用武器类型：枪械默认全开；弓/近战只给握把缠带类开 true。
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "WeaponMod") bool bAllowGun = true;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "WeaponMod") bool bAllowBow = false;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "WeaponMod") bool bAllowMelee = false;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "WeaponMod") FLDWeaponModModifiers Modifiers;
	// 瞄具开镜倍率（仅 Optic 槽有意义）：红点 1.0 不进镜面遮罩
	// （保持普通开镜准星），>=1.5 进 ULDScopeWidget 圆形镜面，
	// FOV 按 2*atan(tan(基础FOV/2)/倍率) 换算（单一权威，不叠
	// 其它缩放）。未来 2x/8x 瞄具只填本字段。非瞄具恒 1.0。
	// 不进存档（存档只存配件 Id，倍率读档按定义表重算，同数值口径）。
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "WeaponMod",
		meta = (ClampMin = "1.0", ClampMax = "12.0")) float OpticMagnification = 1.f;

	bool AllowsWeaponType(ELDWeaponType WeaponType) const
	{
		switch (WeaponType)
		{
		case ELDWeaponType::Gun:   return bAllowGun;
		case ELDWeaponType::Bow:   return bAllowBow;
		case ELDWeaponType::Melee: return bAllowMelee;
		default:                   return false;
		}
	}
};

// 一把武器的改装方案（运行时）：下标 = ELDWeaponModSlot（0 瞄具 /
// 1 枪口 / 2 弹匣 / 3 握把），恒 4 项，空槽 = NAME_None。
// WeaponType 随方案记录：安装/读档时校验配件适用性，防近战方案混入枪械件。
USTRUCT(BlueprintType)
struct LASTDAWN_API FLDWeaponModLoadout
{
	GENERATED_BODY()
	UPROPERTY(BlueprintReadOnly, Category = "WeaponMod") ELDWeaponType WeaponType = ELDWeaponType::Gun;
	UPROPERTY(BlueprintReadOnly, Category = "WeaponMod") TArray<FName> ModItemIds;

	FLDWeaponModLoadout() { ModItemIds.Init(NAME_None, 4); }

	FName GetMod(ELDWeaponModSlot Slot) const
	{
		const int32 Index = static_cast<int32>(Slot);
		return (Index >= 0 && Index < ModItemIds.Num()) ? ModItemIds[Index] : NAME_None;
	}
	bool IsEmpty() const
	{
		for (const FName& Id : ModItemIds) { if (!Id.IsNone()) return false; }
		return true;
	}
	int32 InstalledCount() const
	{
		int32 Count = 0;
		for (const FName& Id : ModItemIds) { if (!Id.IsNone()) ++Count; }
		return Count;
	}
};

// ---- 存档结构（v17 建议字段，见 Docs/WeaponMods.md；旧档无此数据时
// ImportState 传默认空结构即恢复为无改装，与旧档实际状态一致）----
// 只存 WeaponId + 武器类型 + 四槽配件 Id，数值读档时按定义表重算
// （平衡调整后旧档自动跟新口径，与护甲存档同口径）。
USTRUCT(BlueprintType)
struct LASTDAWN_API FLDWeaponModLoadoutSaveData
{
	GENERATED_BODY()
	UPROPERTY() FName WeaponId = NAME_None; // ULDWeaponData::WeaponId
	UPROPERTY() ELDWeaponType WeaponType = ELDWeaponType::Gun;
	UPROPERTY() TArray<FName> ModItemIds; // 下标 = ELDWeaponModSlot，恒 4 项
};

USTRUCT(BlueprintType)
struct LASTDAWN_API FLDWeaponModSaveData
{
	GENERATED_BODY()
	UPROPERTY() TArray<FLDWeaponModLoadoutSaveData> Loadouts; // 每把有改装的武器一条，空方案不入档
};

// 改装变更：武器 + 槽位 + 旧配件 + 新配件（任一可为 None，如卸下时
// 新=None）。UI/武器表现层绑它刷新，不轮询；读档恢复同样广播实际变化槽。
DECLARE_DYNAMIC_MULTICAST_DELEGATE_FourParams(FOnLDWeaponModsChanged, FName, WeaponId, ELDWeaponModSlot, Slot, FName, OldModItemId, FName, NewModItemId);

// 武器修理成功（已扣料、耐久回满后广播）：武器 + 实际恢复量。
// HUD/Toast 可绑它报「已修理」；改装面板状态行已直显，不依赖它。
DECLARE_DYNAMIC_MULTICAST_DELEGATE_TwoParams(FOnLDWeaponRepaired, FName, WeaponId, float, RestoredDurability);

UCLASS(ClassGroup = (LastDawn), meta = (BlueprintSpawnableComponent))
class LASTDAWN_API ULDWeaponModComponent : public UActorComponent
{
	GENERATED_BODY()
public:
	ULDWeaponModComponent();

	// ---- 汇总钳制硬上限（防无敌/防负数；AggregateModifiers 内部强制，
	// 蓝图覆盖定义也突破不了）----
	static constexpr float HardMinDamageMultiplier = 0.5f;
	static constexpr float HardMaxDamageMultiplier = 1.6f;
	static constexpr float HardMinHeadshotMultiplierAdd = -0.5f;
	static constexpr float HardMaxHeadshotMultiplierAdd = 1.0f;
	static constexpr float HardMinFireIntervalMultiplier = 0.7f;  // 射速最多快约 43%
	static constexpr float HardMaxFireIntervalMultiplier = 1.3f;
	static constexpr float HardMinReloadSecondsMultiplier = 0.5f;
	static constexpr float HardMaxReloadSecondsMultiplier = 1.5f;
	static constexpr float HardMinMagazineSizeMultiplier = 1.0f;  // 弹匣只增不减（加区可为负时仍钳到不低于原容量，见 ApplyToMagazineSize）
	static constexpr float HardMaxMagazineSizeMultiplier = 2.5f;
	static constexpr int32 HardMaxMagazineSizeAdd = 30;
	static constexpr float HardMinSpreadDegreesMultiplier = 0.4f;  // 散布最多收窄 60%，不归零
	static constexpr float HardMaxSpreadDegreesMultiplier = 1.5f;
	static constexpr float HardMinRangeMultiplier = 0.8f;
	static constexpr float HardMaxRangeMultiplier = 1.4f;
	static constexpr float HardMinStaggerKnockbackMultiplier = 0.7f;
	static constexpr float HardMaxStaggerKnockbackMultiplier = 1.5f;
	static constexpr float HardMinStaminaCostMultiplier = 0.6f;
	static constexpr float HardMaxStaminaCostMultiplier = 1.2f;
	static constexpr float HardMinDurabilityPerUseMultiplier = 0.6f;
	static constexpr float HardMaxDurabilityPerUseMultiplier = 1.3f;
	static constexpr float HardMaxMeleeArcHalfAngleAdd = 15.f;

	// 配件定义覆盖/新增（键=物品 Id）：优先于内置默认表。定义不合法
	// （Slot=None / 三类武器全不允许 / 任一乘区 <=0 或非有限值）时该
	// 物品视为非配件，安装返回 false，不崩。
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "WeaponMod")
	TMap<FName, FLDWeaponModDef> ModDefOverrides;

	UPROPERTY(BlueprintAssignable, Category = "WeaponMod") FOnLDWeaponModsChanged OnModsChanged;
	UPROPERTY(BlueprintAssignable, Category = "WeaponMod|Repair") FOnLDWeaponRepaired OnWeaponRepaired;

	// ---- 配件定义查询 ----
	// 内置默认配件表（10 件，数值与获取途径见 Docs/WeaponMods.md）。
	static const TMap<FName, FLDWeaponModDef>& DefaultModDefs();
	// 查配件定义：ModDefOverrides 优先，其次内置默认表。未知 Id / 非
	// 配件物品 / 定义不合法返回 false，OutDef 不保证有效。
	UFUNCTION(BlueprintPure, Category = "WeaponMod")
	bool FindModDef(FName ItemId, FLDWeaponModDef& OutDef) const;
	UFUNCTION(BlueprintPure, Category = "WeaponMod")
	bool IsModItem(FName ItemId) const;
	// 该物品应落的槽位；非配件返回 false 且 OutSlot=None。
	UFUNCTION(BlueprintPure, Category = "WeaponMod")
	bool GetModSlotForItem(FName ItemId, ELDWeaponModSlot& OutSlot) const;

	// ---- 安装 / 卸下（扣/返拥有者背包，口径见文件头）----
	// 安装预检（不改任何状态）：WeaponId 非空、配件存在、适用该武器
	// 类型、未与现方案同槽同件、背包里有该配件。OutReason 为中文
	// 失败原因（UI 状态行直显），成功时为空。
	UFUNCTION(BlueprintPure, Category = "WeaponMod")
	bool CanInstallMod(FName WeaponId, ELDWeaponType WeaponType, FName ModItemId, FString& OutReason) const;
	// 安装：从背包扣 1 件落到定义槽位；同槽已有配件则替换，旧件经
	// GrantItems 返还背包（满包进溢出暂存不吞物）。任一步失败返回
	// false 且不改任何状态（背包不扣、方案不变）。同一 WeaponId 已有
	// 方案且武器类型不一致时拒绝（防串方案）。
	UFUNCTION(BlueprintCallable, Category = "WeaponMod")
	bool InstallMod(FName WeaponId, ELDWeaponType WeaponType, FName ModItemId);
	// 卸下指定槽并返还背包（满包进溢出暂存不吞物）。空槽/无方案/
	// 拥有者无背包返回 false 且不改状态。
	UFUNCTION(BlueprintCallable, Category = "WeaponMod")
	bool UninstallMod(FName WeaponId, ELDWeaponModSlot Slot);
	// 卸下该武器全部配件并逐件返还背包，返回实际卸下件数。
	UFUNCTION(BlueprintCallable, Category = "WeaponMod")
	int32 UninstallAllMods(FName WeaponId);

	// ---- 方案查询（切武器时武器集成按当前 WeaponId 查询即自动套用）----
	UFUNCTION(BlueprintPure, Category = "WeaponMod")
	FLDWeaponModLoadout GetLoadout(FName WeaponId) const;
	UFUNCTION(BlueprintPure, Category = "WeaponMod")
	FName GetInstalledMod(FName WeaponId, ELDWeaponModSlot Slot) const;
	UFUNCTION(BlueprintPure, Category = "WeaponMod")
	bool HasAnyMod(FName WeaponId) const;
	// 所有有改装方案的 WeaponId（UI 列表/调试用）。
	UFUNCTION(BlueprintPure, Category = "WeaponMod")
	TArray<FName> GetModdedWeaponIds() const;

	// ---- 属性汇总（供武器集成读取的唯一入口）----
	// 该武器四槽修正汇总：乘区连乘、加区连加、最后统一钳制。
	// 无方案/未知 WeaponId 返回恒等修正（全 1 / 全 0），武器侧可无条件
	// 注入，不必先判有没有改装。
	UFUNCTION(BlueprintPure, Category = "WeaponMod")
	FLDWeaponModModifiers GetModModifiers(FName WeaponId) const;

	// 纯函数汇总（无组件状态，可单测）：一组单件修正 -> 钳制后总修正。
	UFUNCTION(BlueprintPure, Category = "WeaponMod")
	static FLDWeaponModModifiers AggregateModifiers(const TArray<FLDWeaponModModifiers>& Parts);

	// 纯函数注入换算（武器集成在对应读取点调用，公式见 Docs/WeaponMods.md）：
	// 伤害 = BaseDamage * DamageMultiplier（钝刃打折在武器侧另乘，顺序无关）
	UFUNCTION(BlueprintPure, Category = "WeaponMod")
	static float ApplyToDamage(float BaseDamage, const FLDWeaponModModifiers& Mods);
	// 爆头倍率 = max(1.0, HeadshotMultiplier + HeadshotMultiplierAdd)
	UFUNCTION(BlueprintPure, Category = "WeaponMod")
	static float ApplyToHeadshotMultiplier(float BaseHeadshotMultiplier, const FLDWeaponModModifiers& Mods);
	// 攻击间隔 = max(0.03, FireInterval * FireIntervalMultiplier)（下限防零间隔刷屏）
	UFUNCTION(BlueprintPure, Category = "WeaponMod")
	static float ApplyToFireInterval(float BaseFireInterval, const FLDWeaponModModifiers& Mods);
	// 换弹秒数 = max(0.1, ReloadSeconds * ReloadSecondsMultiplier)（与武器侧现下限一致）
	UFUNCTION(BlueprintPure, Category = "WeaponMod")
	static float ApplyToReloadSeconds(float BaseReloadSeconds, const FLDWeaponModModifiers& Mods);
	// 弹匣容量 = Base<=0 时原样返回（近战/弓无弹匣）；否则
	// max(Base, round((Base + MagazineSizeAdd) * MagazineSizeMultiplier))
	UFUNCTION(BlueprintPure, Category = "WeaponMod")
	static int32 ApplyToMagazineSize(int32 BaseMagazineSize, const FLDWeaponModModifiers& Mods);
	// 散布 = SpreadDegrees * SpreadDegreesMultiplier（0 散布武器保持 0）
	UFUNCTION(BlueprintPure, Category = "WeaponMod")
	static float ApplyToSpreadDegrees(float BaseSpreadDegrees, const FLDWeaponModModifiers& Mods);
	// 射程类 = Range * RangeMultiplier（Range 与 FullDamageRange 同倍率调用）
	UFUNCTION(BlueprintPure, Category = "WeaponMod")
	static float ApplyToRange(float BaseRange, const FLDWeaponModModifiers& Mods);

	// ---- 武器修理（工作台修耐久回满，Docs/WeaponRepair.md）----
	// 计价（唯一出处，预览与实际扣除同公式）：缺口比例
	// f = (MaxDurability - 当前耐久) / MaxDurability（钳 [0,1]），
	// 每种材料 = ceil(满缺口用量 × f)，f>0 时每项至少 1：
	//   枪械：废铁 ceil(8f)（金属件为主，不吃木板）
	//   近战：废铁 ceil(4f) + 木板 ceil(3f)（刃口+柄）
	//   弓：  废铁 ceil(2f) + 木板 ceil(4f)（弓臂+金属件）
	// 例：耐久 50/100 的枪 f=0.5 需废铁 4；损坏（0）枪需废铁 8，
	// 低于重做一把的造价；轻微磨损也至少收 1 件（向上取整口径）。
	static constexpr int32 GunRepairScrapAtFullMissing = 8;
	static constexpr int32 MeleeRepairScrapAtFullMissing = 4;
	static constexpr int32 MeleeRepairPlankAtFullMissing = 3;
	static constexpr int32 BowRepairScrapAtFullMissing = 2;
	static constexpr int32 BowRepairPlankAtFullMissing = 4;
	// 满耐久判定容差：缺口 <= 此值视为已满、不修不扣料。
	static constexpr float RepairFullEpsilon = 0.01f;

	// 纯函数计价（无组件状态，可单测）：满耐久/不损坏武器
	// （MaxDurability<=0）/坏数据（非有限值）返回空数组。
	UFUNCTION(BlueprintPure, Category = "WeaponMod|Repair")
	static TArray<FLDItemAmount> ComputeRepairCosts(ELDWeaponType WeaponType,
		float CurrentDurability, float MaxDurability);
	// 修理预检（不改任何状态）：OutCosts 恒为按当前缺口算出的
	// 造价（无武器/已满/不损坏时为空），供 UI 显示消耗与持有量；
	// OutReason 为中文不可修原因（UI 状态行直显），可修时为空。
	// 判定序：无武器/无数据 -> 不损坏 -> 已满 -> 不在工作台旁
	// （制作组件站登记 IsNearStation，站标记走
	// ALDWorkbench::WorkbenchStationTag）-> 无背包 -> 材料不足
	// （原因里逐项写缺多少）。损坏武器（耐久 0）可修，正是修理
	// 的主要场景，不因 IsBroken 拒绝。
	UFUNCTION(BlueprintPure, Category = "WeaponMod|Repair")
	bool CanRepairWeapon(ALDWeaponBase* Weapon,
		TArray<FLDItemAmount>& OutCosts, FString& OutReason) const;
	// 执行修理：预检不过直接返回 false 且不扣任何材料（OutReason
	// 同预检）；预检过后 ConsumeItems 原子扣料（扣失败同样不修、
	// 不假成功），再 ALDWeaponBase::Repair(缺口) 回满；Repair
	// 意外恢复 0 时全额退回材料并返回 false。成功标存档脏
	// （耐久走既有武器槽存档，不新增字段）并广播 OnWeaponRepaired。
	UFUNCTION(BlueprintCallable, Category = "WeaponMod|Repair")
	bool TryRepairWeapon(ALDWeaponBase* Weapon, FString& OutReason);

	// ---- 存档（v17 字段接线见 Docs/WeaponMods.md）----
	FLDWeaponModSaveData ExportState() const;
	// 导入：先清空再逐条校验恢复（WeaponId 空、未知配件、槽位与定义
	// 不符、武器类型不适用、同武器重复条目的条目跳过，防坏档串槽）；
	// 只广播实际变化的槽，不标存档脏（读档本身不是状态变更），
	// 不扣/不返背包（配件实物已在方案里，背包里不应再有一份）。
	void ImportState(const FLDWeaponModSaveData& Data);

private:
	// WeaponId -> 方案。空方案不保留（卸空即移除键）。
	TMap<FName, FLDWeaponModLoadout> Loadouts;

	static bool IsValidSlot(ELDWeaponModSlot Slot);
	static int32 SlotIndex(ELDWeaponModSlot Slot);
	static bool IsValidDef(const FLDWeaponModDef& Def);
	class ULDInventoryComponent* FindInventory() const;
	// 统一改槽入口：更新方案（空方案删键）、广播 OnModsChanged，
	// bMarkDirty 时标存档脏。调用方须已完成背包扣/返。
	void SetSlotState(FName WeaponId, ELDWeaponType WeaponType, ELDWeaponModSlot Slot, FName NewModItemId, bool bMarkDirty);
};

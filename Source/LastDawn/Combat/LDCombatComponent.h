#pragma once
#include "CoreMinimal.h"
#include "Components/ActorComponent.h"
#include "Combat/LDCombatTypes.h"
#include "Combat/LDThrowable.h" // ELDThrowableKind / ALDThrowable（投掷入口签名）
#include "Combat/LDFlare.h" // ALDFlare（照明弹入口签名）
#include "World/LDNoiseDecoy.h" // ALDNoiseDecoy（噪音诱饵入口签名）
#include "TimerManager.h"
#include "LDCombatComponent.generated.h"

class ALDWeaponBase;
class ALDObjectPool;

// 玩家战斗组件：武器栏（快捷栏 3 格：近战/弓/枪）、攻击/换弹/切枪输入转发、
// 触屏瞄准辅助（准星附近敌人轻微吸附，手机射击手感关键）。
// 挂到 ALDPlayerCharacter 上后，现有 Attack() 改为转发到本组件（见 README 集成点），
// 触屏 HUD 战斗按钮（常驻右下）调 PressAttack/ReleaseAttack，与键鼠同一套。
// 手机口径：无常驻 Tick；连发与瞄准辅助只在按住攻击/瞄准时用定时器驱动。
DECLARE_DYNAMIC_MULTICAST_DELEGATE_OneParam(FOnLDWeaponEquipped, ALDWeaponBase*, Weapon);
// 玩家一次攻击动作真正出手：持械转播当前武器的 OnFired（冷却/
// 没弹/体力不足/损坏被 TryFire 拒绝时不广播；弓在松开放箭时
// 广播、拉弓不算；连发每发一次）；空手挥击经
// NotifyUnarmedAttackPerformed 广播、Weapon 为 nullptr（订阅方
// 须容忍空指针；空手无冷却/体力拒绝，每次挥击广播一次、打空
// 也算，与近战挥空同口径）。触屏按钮与键鼠/手柄同走
// ALDPlayerCharacter::Attack，订阅方不用区分输入来源。
DECLARE_DYNAMIC_MULTICAST_DELEGATE_OneParam(FOnLDAttackPerformed, ALDWeaponBase*, Weapon);

UCLASS(ClassGroup = (LastDawn), meta = (BlueprintSpawnableComponent))
class LASTDAWN_API ULDCombatComponent : public UActorComponent
{
	GENERATED_BODY()
public:
	ULDCombatComponent();

	// 快捷栏武器（下标 0=近战 1=弓 2=枪，与屏幕中间正下方物品栏对应）
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Combat") TArray<ALDWeaponBase*> WeaponSlots;
	UPROPERTY(BlueprintReadOnly, Category = "Combat") int32 CurrentSlot = 0;
	UPROPERTY(BlueprintReadWrite, Category = "Combat") ALDObjectPool* ObjectPool = nullptr;

	// 瞄准辅助：准星锥角内最近敌人吸附（度/最大距离），0 度 = 关闭
	UPROPERTY(EditAnywhere, Category = "Combat|AimAssist") float AimAssistConeDegrees = 6.f;
	UPROPERTY(EditAnywhere, Category = "Combat|AimAssist") float AimAssistMaxRange = 4000.f;
	// 吸附强度 0~1（1 = 直接锁中心，太强会像外挂；默认 0.55 轻推）
	UPROPERTY(EditAnywhere, Category = "Combat|AimAssist", meta = (ClampMin = "0.0", ClampMax = "1.0")) float AimAssistStrength = 0.55f;

	UPROPERTY(BlueprintAssignable, Category = "Combat") FOnLDWeaponEquipped OnWeaponEquipped;
	UPROPERTY(BlueprintAssignable, Category = "Combat") FOnLDAttackPerformed OnAttackPerformed;

	UFUNCTION(BlueprintCallable, Category = "Combat") ALDWeaponBase* GetCurrentWeapon() const;
	UFUNCTION(BlueprintCallable, Category = "Combat") void EquipSlot(int32 SlotIndex);
	UFUNCTION(BlueprintCallable, Category = "Combat") void SetWeaponInSlot(int32 SlotIndex, ALDWeaponBase* Weapon);
	// ---- 切枪（2027-01-01 切枪钮批）----
	// 武器栏 3 格（0 近战/1 弓/2 枪）中已装备（非空）的格数，
	// HUD 切枪钮置灰判定/失败文案用。蓝图改 WeaponSlots
	// 长度时按实际数组数，不写死 3。
	UFUNCTION(BlueprintPure, Category = "Combat")
	int32 GetEquippedWeaponCount() const;
	// 当前手持武器显示名（HUD 切枪钮钮面）：Data.DisplayName
	// 非空用它；无 Data/名为空按槽位回退「近战/弓/枪械」；
	// 当前槽为空返回「空手」。不另编武器名，正式名以
	// ULDWeaponData 工厂/DataAsset 为准。
	UFUNCTION(BlueprintPure, Category = "Combat")
	FText GetCurrentWeaponDisplayName() const;
	// 当前武器是否处于蓄力中（现仅弓拉弓）：切枪守卫用，
	// 拉弓中切枪会让隐藏的弓继续耗体力/自动放箭，弓尚无
	// 取消拉弓接口（ALDWeaponBase 无 CancelDraw），故
	// CycleWeapon 在此状态明确拒绝、由调用方提示松开攻击。
	UFUNCTION(BlueprintPure, Category = "Combat")
	bool IsCurrentWeaponCharging() const;
	// 循环切到下一把已装备武器：Direction>0 向后（近战->
	// 弓->枪->近战）、<0 向前，跳过空格；当前槽为空时切到
	// 顺位第一把已装备武器。无武器/只有当前这一把/拉弓中
	// 返回 false 且不改状态（调用方据 GetEquippedWeaponCount
	// /IsCurrentWeaponCharging 分清失败文案）。成功走
	// EquipSlot：旧武器取消换弹、连发/按住攻击状态清掉
	// （不把按住状态带给新武器），OnWeaponEquipped 广播
	// 驱动 HUD 钮面与瞄准镜覆盖层复查（开镜中切到无镜
	// 武器收镜、切到带镜武器换倍率，见 ULDScopeWidget）。
	UFUNCTION(BlueprintCallable, Category = "Combat")
	bool CycleWeapon(int32 Direction = 1);
	// 清按住攻击状态（连发定时器停、bAttackHeld 清）：切枪/
	// 暂停/死亡收尾用，与 ReleaseAttack 的区别是不调当前
	// 武器 StopFire（弓不会因此放箭）。注：弓拉弓状态本身
	// 无取消接口，本函数不清拉弓（见 IsCurrentWeaponCharging）。
	UFUNCTION(BlueprintCallable, Category = "Combat")
	void CancelAttackHeld();
	// 攻击键按下/松开（触屏按钮与键鼠共用）；瞄准方向由相机给出
	UFUNCTION(BlueprintCallable, Category = "Combat") void PressAttack();
	UFUNCTION(BlueprintCallable, Category = "Combat") void ReleaseAttack();
	UFUNCTION(BlueprintCallable, Category = "Combat") void PressReload();

	// ---- 武器涂层命中钩子（2027-01-01 涂层集成批）----
	// 武器命中结算后统一转发涂层组件 OnWeaponHitAt：槽位
	// 与 WeaponSlots 同序（0 近战/1 弓/2 枪）。只对存活
	// 感染者（含 Boss）真正调用并返回 true（调用方据此
	// 做一次攻击动作去重：近战多目标只首个、霰弹多弹丸
	// 只首个命中感染者）；目标非感染者/无涂层组件返回
	// false 不算已调用。空手/投掷/陷阱不走这里。
	bool NotifyCoatingHit(int32 WeaponSlot, AActor* Target,
		const FVector& HitLocation, const FVector& HitDirection);
	// 按武器 Actor 反查所在槽后转发（近战/枪械武器自报；
	// 武器不在槽内返回 false 不调用）。
	bool NotifyCoatingHitForWeapon(ALDWeaponBase* Weapon, AActor* Target,
		const FVector& HitLocation, const FVector& HitDirection);

	// ---- 物品 -> 武器栏装备流（2027-01-01 接通）----
	// 路线与护甲穿戴同口径：背包选中格经 TakeOneFromSlot 取出
	// 单件（含其耐久）-> 本组件按映射生成武器 Actor 入对应
	// 类型槽（0 近战/1 弓/2 枪）并切为当前手持；卸下/被同槽
	// 新武器替换时带当前耐久 GrantItemWithDurability 返还
	// 背包（满包进带耐久溢出暂存）、弹匣内子弹 GrantItems
	// 返还备弹，Actor 销毁不残留，物品不复制。切到其它武器
	// 槽只是隐藏（EquipSlot），不卸下、不丢弹匣/耐久。
	// 不走「快捷栏选中即手持」：物品栏 8 格与武器栏 3 格是
	// 两套槽位，物品留包内镜像生成 Actor 会有耐久回写与
	// 弹匣子弹复制的口子，护甲式取出/返还无此问题。
	// 映射表只登记已有参数工厂的武器物品（石斧 StoneAxe/
	// 木棍 WoodenClub -> ALDMeleeWeapon 入 0 号近战槽，
	// 木弓 WoodenBow -> ALDBowWeapon 入 1 号弓槽，
	// 长夜狙击步枪 SniperRifle -> ALDRangedWeapon 入 2 号
	// 枪械槽，参数走 ULDWeaponData 工厂不另编）；未登记
	// 物品视为未映射、明确拒绝装备。近战/弓无弹匣（弓
	// 逐发从背包取 Ammo_Arrow）：装备装填与卸下弹匣
	// 返还自动跳过，耐久保留口径与枪械一致；卸下/替换
	// 拉弓中的弓先 CancelDraw，不放箭不扣箭。
	// 存档不升版：已装备武器随现有 FLDWeaponSlotSaveData
	// （WeaponId/耐久/弹匣）落盘，读档经
	// RestoreEquippedWeaponFromSave 按映射重建 Actor；
	// 背包里已无此物（装备时已取出），不会双份。
	UFUNCTION(BlueprintPure, Category = "Combat|WeaponItem")
	bool IsWeaponItem(FName ItemId) const;
	// 物品对应的武器槽下标（0 近战/1 弓/2 枪）；未映射 -1
	UFUNCTION(BlueprintPure, Category = "Combat|WeaponItem")
	int32 GetWeaponSlotForItem(FName ItemId) const;
	// 该槽当前武器是否由物品装备流生成（蓝图/关卡装配的
	// 武器为 false，装备流不会动它、卸下入口对其无效）
	UFUNCTION(BlueprintPure, Category = "Combat|WeaponItem")
	bool IsItemEquippedWeapon(int32 SlotIndex) const;
	// 该槽物品装备武器的来源 ItemId（非物品装备返回 None）
	UFUNCTION(BlueprintPure, Category = "Combat|WeaponItem")
	FName GetEquippedItemId(int32 SlotIndex) const;
	// 从背包指定格装备武器到手持：未映射/空格/耐久 0 已
	// 损坏/同槽被蓝图武器占用/生成失败返回 false 且不扣
	// 物品（先生成后取出，失败不留半截状态）。成功后切到
	// 该槽；弹匣从背包备弹装填（InitWeapon 的满弹匣不白
	// 给，防装备/卸下刷子弹），备弹不足则装多少算多少。
	UFUNCTION(BlueprintCallable, Category = "Combat|WeaponItem")
	bool EquipWeaponFromInventorySlot(int32 InventorySlotIndex);
	// 卸下该槽物品装备武器返还背包并销毁 Actor；该槽为空
	// 或为蓝图武器返回 false。耐久已归零的损坏件不返还
	// 物品（与护甲损坏不返还同口径），弹匣子弹照常返还。
	UFUNCTION(BlueprintCallable, Category = "Combat|WeaponItem")
	bool UnequipWeaponSlot(int32 SlotIndex);
	// 读档重建：槽为空且 WeaponId 有映射时生成 Actor 并
	// 恢复耐久/弹匣（不扣背包，物品装备时已取出）；槽内
	// 已是同一物品武器则只恢复数值；槽被其它武器占用或
	// 未映射返回 false（调用方保留原有核对跳过口径）。
	bool RestoreEquippedWeaponFromSave(int32 SlotIndex, FName WeaponId,
		float InDurability, int32 InAmmoInMagazine);

	// ---- 投掷物（2027-01-01，Combat/LDThrowable）----
	// 投掷冷却（秒，两种共用）：防连点刷屏+对象池尖峰，骨架值
	UPROPERTY(EditAnywhere, Category = "Combat|Throwable") float ThrowCooldownSeconds = 0.9f;
	// 上抛角（度）：在相机前向基础上抬高，抛物线落点在准星
	// 前方一段距离；平视时约飞 12~18m，低头可扔脚边堵门
	UPROPERTY(EditAnywhere, Category = "Combat|Throwable") float ThrowUpAngleDegrees = 14.f;
	// 投掷物 Actor 类（蓝图子类可换正式模型；为空用 C++ 类）
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Combat|Throwable") TSubclassOf<ALDThrowable> ThrowableClass;

	// 尝试投掷：冷却未到/背包无此物/生成失败返回 false 且
	// 不扣物（生成成功才扣 1 件，扣物失败则回收刚生成的
	// 投掷物不白扔）。瞄准取相机前向（GetAim 同口径，但
	// 不走瞄准辅助吸附——投掷是面杀伤，吸附会改落点手感）
	// + 上抛角，初速大小取 ALDThrowable::DefaultConfig。
	// 【集成接线点（HUD 线）】触屏 HUD 战斗区（常驻右下、
	// 不进侧边收纳盒，与攻击钮同区）加两个投掷钮或一个
	// 切换钮：点按调 TryThrowThrowable(Kind)，钮面显示
	// 背包计数（ULDInventoryComponent::CountItem(
	// ALDThrowable::ItemIdForKind(Kind))，绑 OnInventoryChanged
	// 事件刷新不轮询）；无物时钮置灰但不隐藏（战斗按钮
	// 常驻口径）。长按瞄准线为可选增强：长按期间按
	// 初速/重力画抛物线预览（纯表现，松手仍调本入口），
	// 本线未做。键鼠 G=燃烧瓶 / H=土制手雷已由主角输入
	// 线绑定（ALDPlayerCharacter::TryThrowThrowableInput，
	// 与触屏钮同一入口），不在本组件内绑键；手柄肩键已
	// 占切枪，无空闲肩键未绑。
	UFUNCTION(BlueprintCallable, Category = "Combat|Throwable")
	bool TryThrowThrowable(ELDThrowableKind Kind);
	// 背包里该投掷物数量（HUD 钮面计数/置灰判定；无背包 0）
	UFUNCTION(BlueprintPure, Category = "Combat|Throwable")
	int32 GetThrowableCount(ELDThrowableKind Kind) const;
	// 投掷冷却剩余秒数（HUD 钮面冷却罩；0 = 可投）
	UFUNCTION(BlueprintPure, Category = "Combat|Throwable")
	float GetThrowCooldownRemaining() const;
	// ---- 照明弹（2027-01-01 集成批，Combat/LDFlare）----
	// 发射冷却（秒，独立于投掷冷却）：防连点刷屏
	UPROPERTY(EditAnywhere, Category = "Combat|Flare") float FlareCooldownSeconds = 1.5f;
	// 初速 cm/s（与 ALDFlare 默认口径一致：仰角 55 度约升 26m）
	UPROPERTY(EditAnywhere, Category = "Combat|Flare") float FlareLaunchSpeed = 2600.f;
	// 在场燃烧上限（枚）：点光源预算口径，默认均衡档每枚
	// 1 盏无阴影点光，2 枚封顶不涨常驻负载
	UPROPERTY(EditAnywhere, Category = "Combat|Flare") int32 MaxActiveFlares = 2;
	// 照明弹 Actor 类（蓝图子类可换正式模型；为空用 C++ 类）
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Combat|Flare") TSubclassOf<ALDFlare> FlareClass;

	// 尝试发射照明弹：照 TryThrowThrowable 口径——冷却未到/
	// 背包无 Flare/在场已达上限/生成失败返回 false 且不扣物
	// （生成成功才扣 1 件，扣物失败回收刚生成的照明弹不白
	// 发）。方向取相机前向（不走瞄准辅助）并把仰角抬至
	// 至少 55 度（玩家已抬更高则保留其仰角），共用
	// ObjectPool。发射/开伞委托在本组件内绑音效
	// （PlayFlareLaunch/PlayFlareDeploy），HUD 钮与键鼠 T
	// 键均调本入口，失败反馈由调用方按计数/冷却/上限判定。
	UFUNCTION(BlueprintCallable, Category = "Combat|Flare")
	bool TryLaunchFlare();
	// 背包里照明弹数量（HUD 钮面计数/置灰判定；无背包 0）
	UFUNCTION(BlueprintPure, Category = "Combat|Flare")
	int32 GetFlareCount() const;
	// 照明弹冷却剩余秒数（HUD 钮面冷却罩；0 = 可发）
	UFUNCTION(BlueprintPure, Category = "Combat|Flare")
	float GetFlareCooldownRemaining() const;
	// 在场燃烧中的照明弹数（上限判定/HUD 置灰；熄灭自动不计）
	UFUNCTION(BlueprintPure, Category = "Combat|Flare")
	int32 GetActiveFlareCount() const;
	// ---- 噪音诱饵「锈铃罐」（2027-01-01 集成批，World/LDNoiseDecoy）----
	// 投掷冷却（秒，独立于投掷物/照明弹冷却；取
	// FLDNoiseDecoyConfig.ThrowCooldownSeconds 建议值 2s）
	UPROPERTY(EditAnywhere, Category = "Combat|NoiseDecoy") float NoiseDecoyCooldownSeconds = 2.f;
	// 在场上限（罐，飞行+发声都占名额；取 Config
	// MaxActiveDecoys 建议值 2，与铃声循环同时出声上限对齐）
	UPROPERTY(EditAnywhere, Category = "Combat|NoiseDecoy") int32 MaxActiveNoiseDecoys = 2;
	// 噪音诱饵 Actor 类（蓝图子类可换正式模型；为空用 C++ 类）
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Combat|NoiseDecoy") TSubclassOf<ALDNoiseDecoy> NoiseDecoyClass;

	// 尝试投掷锈铃罐：照 TryThrowThrowable/TryLaunchFlare
	// 口径——冷却未到/背包无 NoiseDecoy/在场已达上限/生成
	// 失败返回 false 且不扣物（生成成功才扣 1 件，扣物失败
	// 回收刚生成的罐子不白扔、不进冷却；走 Acquire+
	// BeginThrow 两段式，不用静态 ThrowDecoy 一把梭，见
	// Docs/NoiseDecoy.md §5.3）。瞄准取相机前向（不走瞄准
	// 辅助）+ 共用 ThrowUpAngleDegrees 上抛角，初速大小取
	// 生成罐子自身 Config.ThrowSpeed（蓝图子类改速跟随）。
	// 骑乘禁投不在本组件判（同投掷物：键鼠入口
	// ALDPlayerCharacter::TryThrowNoiseDecoyInput 与 HUD
	// TryThrowNoiseDecoyFromHUD 先查 RejectAttackIfRiding/
	// IsRidingMotorcycle 给节流反馈，本入口只管扣物/冷却/
	// 上限/生成）。出手破空声由罐子 BeginThrow 自播
	// （PlayThrowWhoosh），本组件不另绑音效委托。
	UFUNCTION(BlueprintCallable, Category = "Combat|NoiseDecoy")
	bool TryThrowNoiseDecoy();
	// 背包里锈铃罐数量（HUD 钮面计数/置灰判定；无背包 0）
	UFUNCTION(BlueprintPure, Category = "Combat|NoiseDecoy")
	int32 GetNoiseDecoyCount() const;
	// 噪音诱饵冷却剩余秒数（HUD 钮面冷却罩；0 = 可投）
	UFUNCTION(BlueprintPure, Category = "Combat|NoiseDecoy")
	float GetNoiseDecoyCooldownRemaining() const;
	// 在场锈铃罐数（飞行+发声，上限判定/HUD 置灰；哑火/
	// 回池后 IsActive 为 false 自动不计）
	UFUNCTION(BlueprintPure, Category = "Combat|NoiseDecoy")
	int32 GetActiveNoiseDecoyCount() const;

	// 空手挥击出手通知：ALDPlayerCharacter::Attack 的空手兜底路径在
	// 挥击开始时调用，广播 OnAttackPerformed(nullptr)，与持械同一
	// 事件、同一语义（一次攻击动作开始），供新手引导等订阅方统一
	// 推进、不用区分键鼠/手柄/触屏。当前槽有武器时直接返回：
	// 持械只由武器 OnFired 转播一次，本入口不会造成重复广播。
	UFUNCTION(BlueprintCallable, Category = "Combat") void NotifyUnarmedAttackPerformed();

protected:
	virtual void BeginPlay() override;
	virtual void EndPlay(const EEndPlayReason::Type EndPlayReason) override;

private:
	bool bAttackHeld = false;
	FTimerHandle AutoFireTimer;
	float LastThrowTime = -100.f;
	float LastFlareTime = -100.f;
	float LastNoiseDecoyTime = -100.f;
	// 在场锈铃罐弱引用（上限计数；哑火/回收后 IsActive
	// 为 false 自动不计，投掷前顺手清理失效项，同照明弹）
	TArray<TWeakObjectPtr<ALDNoiseDecoy>> ActiveNoiseDecoys;
	// 在场照明弹弱引用（上限计数；熄灭/回收后 IsBurning
	// 为 false 自动不计，发射前顺手清理失效项）
	TArray<TWeakObjectPtr<ALDFlare>> ActiveFlares;
	UFUNCTION() void HandleFlareLaunched(ALDFlare* Flare);
	UFUNCTION() void HandleFlareDeployed(ALDFlare* Flare);
	UFUNCTION() void HandleFlareExtinguished(ALDFlare* Flare);
	// 取相机瞄准原点/方向（含瞄准辅助修正）
	void GetAim(FVector& OutOrigin, FVector& OutDirection) const;
	FVector ApplyAimAssist(const FVector& Origin, const FVector& Direction) const;
	void AutoFireTick();
	// 当前武器 OnFired 的转播绑定（切枪/换槽内武器时跟随当前武器，
	// 只绑一把，不常驻扫描；弱引用防武器先销毁）
	TWeakObjectPtr<ALDWeaponBase> BoundFiredWeapon;
	void BindCurrentWeaponFired();
	void UnbindWeaponFired();
	UFUNCTION() void HandleWeaponFired();
	// 物品装备流追踪（与 WeaponSlots 同序）：来源 ItemId 与
	// 生成的 Actor 弱引用；指针与槽内武器一致才算物品装备，
	// 蓝图经 SetWeaponInSlot 换入的武器不会被误认/误回收。
	TArray<FName> EquippedItemIds;
	TArray<TWeakObjectPtr<ALDWeaponBase>> ItemEquippedWeapons;
	void EnsureWeaponSlotTracking();
	// 按映射生成并初始化武器 Actor（不入槽）；失败返回 nullptr
	ALDWeaponBase* SpawnWeaponForItem(FName ItemId);
	// 把物品装备武器返还背包（物品带耐久+弹匣子弹）并销毁
	// Actor、清该槽与追踪；调用方保证该槽确为物品装备武器
	void ReturnItemWeaponToInventory(int32 SlotIndex);
};

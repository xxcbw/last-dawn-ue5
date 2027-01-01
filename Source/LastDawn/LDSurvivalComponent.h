#pragma once
#include "CoreMinimal.h"
#include "Components/ActorComponent.h"
#include "LDSurvivalComponent.generated.h"

class ALDDayNightCycle;
class ALDWeatherSystem;

DECLARE_DYNAMIC_MULTICAST_DELEGATE(FOnSurvivalDeath);

// 最近一次实际扣血的来源（死亡界面死因文本的依据）。
// 只收录现有伤害入口真能区分的来源，不编造：
// - Infected/Boss/Poison/Weapon/Environment 由受击组件按
//   FLDDamageInfo 的 Instigator + DamageType 分类
//   （ULDDamageReceiverComponent::ClassifyDamageSource）；
// - Hunger/Thirst/HungerThirst 由本组件衰减 tick 按 Food/Water 区分；
// - Hypothermia/Hyperthermia 由本组件体温 tick 按体温阈值区分；
// - 夜袭感染者与野外夜行感染者在现有数据上无标记可区分（夜袭管理器
//   不给刷出个体打标），故不单设「夜袭」来源，死因只写感染者种类；
// - 血月精英有 ALDInfectedCharacter::bIsElite 标记可区分，单设
//   EliteInfected 来源（尾部追加），死因写「血月精英…撕碎」；
// - 走旧 ApplyDamage 直扣且未报来源的路径记 Unknown，死因如实写未知。
UENUM(BlueprintType)
enum class ELDDamageSource : uint8
{
	Unknown        UMETA(DisplayName = "未知"),
	Infected       UMETA(DisplayName = "感染者"),
	Boss           UMETA(DisplayName = "首领级感染者"),
	Poison         UMETA(DisplayName = "毒液"),
	Hunger         UMETA(DisplayName = "饥饿"),
	Thirst         UMETA(DisplayName = "口渴"),
	HungerAndThirst UMETA(DisplayName = "饥饿与口渴"),
	Weapon         UMETA(DisplayName = "武器"),
	Environment    UMETA(DisplayName = "环境"),
	// 体温来源追加在枚举尾部，不动既有枚举值（蓝图引脚/已序列化引用稳定）
	Hypothermia    UMETA(DisplayName = "失温"),
	Hyperthermia   UMETA(DisplayName = "过热"),
	Infection      UMETA(DisplayName = "感染"), // 感染值中/重度周期掉血（尾部追加）
	Radiation      UMETA(DisplayName = "辐射"), // 辐射值中/重度周期掉血（尾部追加，不动既有值）
	// 血月精英感染者（尾部追加，不动既有枚举值、存档格式不受影响：
	// 本枚举不进存档，只作运行时死因分类；Boss 永不精英，见
	// ALDInfectedCharacter::SetEliteForNewLife，故与 Boss 不重叠）
	EliteInfected  UMETA(DisplayName = "血月精英感染者"),
	// 出血持续掉血（尾部追加，不动既有值；伤势组件
	// ULDWoundComponent 低频结算走此来源，死因写失血）
	Bleeding       UMETA(DisplayName = "失血"),
	// 坠落（尾部追加，不动既有值、不进存档：本枚举只作运行时
	// 死因分类；主角落地结算经受击组件分类落到此来源）
	Fall           UMETA(DisplayName = "坠落"),
	// 摩托车祸（尾部追加，不动既有值、不进存档：骑乘高速碰撞
	// 经受击组件按 Instigator 为摩托本体分类，见
	// ULDDamageReceiverComponent::ClassifyDamageSource）
	MotorcycleCrash UMETA(DisplayName = "摩托车祸")
};

// 生存数值：生命/饱食/水分/体力/体温。数值按“游戏内一天”尺度衰减，昼夜系统可调倍率。
// 体温 0~100（与其它数值同为百分制风格），中性 50：夜里/雨/沙尘降温，
// 白天向中性回升，篝火近距升温（ALDCampfire 1Hz 检查按 GetWarmth01
// 调 ApplyCampfireWarmth，不另开 Tick/全图扫描）；≤20 失温、≥85 过热
// 缓慢扣血。速率按手机节奏保守：一整夜（约 550s）无火只降约 16 点，
// 不会一夜冻死；长夜淋雨/多日不回营才逼近危险区。体温只对玩家生效
// （感染者/NPC 共用本组件，不让它们夜里自己冻死）。随存档落盘
// （FLDPlayerStateSaveData.BodyTemperature，存档 v5，旧档默认中性 50）。
UCLASS(ClassGroup=(LastDawn), meta=(BlueprintSpawnableComponent))
class LASTDAWN_API ULDSurvivalComponent : public UActorComponent
{
	GENERATED_BODY()
public:
	ULDSurvivalComponent();

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Survival") float MaxHealth = 100.f;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Survival") float MaxFood = 100.f;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Survival") float MaxWater = 100.f;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Survival") float MaxStamina = 100.f;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Survival") float MaxBodyTemperature = 100.f;

	UPROPERTY(BlueprintReadOnly, Category="Survival") float Health = 100.f;
	UPROPERTY(BlueprintReadOnly, Category="Survival") float Food = 100.f;
	UPROPERTY(BlueprintReadOnly, Category="Survival") float Water = 100.f;
	UPROPERTY(BlueprintReadOnly, Category="Survival") float Stamina = 100.f;
	// 当前体温（0~MaxBodyTemperature，中性见 NeutralBodyTemperature）。
	// BlueprintReadOnly 与其它数值同口径：外部只读，改值走本组件接口
	// （存档恢复由存档子系统直接写字段，与 Stamina 同例）。
	UPROPERTY(BlueprintReadOnly, Category="Survival") float BodyTemperature = 50.f;

	// 每秒衰减（骨架数值，真机手玩后调）
	UPROPERTY(EditAnywhere, Category="Survival|Decay") float FoodDecayPerSec = 0.08f;
	UPROPERTY(EditAnywhere, Category="Survival|Decay") float WaterDecayPerSec = 0.12f;
	UPROPERTY(EditAnywhere, Category="Survival|Decay") float StarveDamagePerSec = 0.5f;
	UPROPERTY(EditAnywhere, Category="Survival|Stamina") float StaminaRegenPerSec = 12.f;

	// 体温口径（骨架数值，真机手玩后调；推导见类注释）
	UPROPERTY(EditAnywhere, Category="Survival|Temperature") float NeutralBodyTemperature = 50.f;
	UPROPERTY(EditAnywhere, Category="Survival|Temperature") float ColdDamageThreshold = 20.f;
	UPROPERTY(EditAnywhere, Category="Survival|Temperature") float HeatDamageThreshold = 85.f;
	// 舒适上限：高于此值篝火升温打折且开始自然散热，防站篝火边烹饪被烤伤
	UPROPERTY(EditAnywhere, Category="Survival|Temperature") float ComfortHighTemperature = 70.f;
	UPROPERTY(EditAnywhere, Category="Survival|Temperature") float NightCoolingPerSec = 0.03f;
	UPROPERTY(EditAnywhere, Category="Survival|Temperature") float RainCoolingPerSec = 0.04f;
	UPROPERTY(EditAnywhere, Category="Survival|Temperature") float DustCoolingPerSec = 0.015f;
	// 白天低于中性时向中性回升速率（不越过中性）
	UPROPERTY(EditAnywhere, Category="Survival|Temperature") float DayRecoveryPerSec = 0.02f;
	// 高于舒适上限时向中性散热速率（不越过中性）
	UPROPERTY(EditAnywhere, Category="Survival|Temperature") float HeatDissipationPerSec = 0.04f;
	// 篝火中心（Warmth01=1）升温速率；边缘按 0.25+0.75*Warmth01 折算，
	// 保证 WarmRadius 内处处净升温（边缘 0.075 > 夜降 0.03）
	UPROPERTY(EditAnywhere, Category="Survival|Temperature") float CampfireWarmPerSec = 0.30f;
	UPROPERTY(EditAnywhere, Category="Survival|Temperature") float ColdDamagePerSec = 0.20f;
	UPROPERTY(EditAnywhere, Category="Survival|Temperature") float HeatDamagePerSec = 0.15f;

	UPROPERTY(BlueprintAssignable, Category="Survival") FOnSurvivalDeath OnDeath;

	// 最近一次实际扣血的来源与明细（如「夜里的疾跑者」「子弹」，
	// 明细为空则死因文本用该来源的通用说法）。只在真实扣血时更新，
	// RestoreFull（重生/池复用/读档恢复）时清零，防上一条命的死因
	// 串到下一条命。伤害来源追踪无 Tick、零额外轮询。
	UPROPERTY(BlueprintReadOnly, Category="Survival|DamageSource")
	ELDDamageSource LastDamageSource = ELDDamageSource::Unknown;
	UPROPERTY(BlueprintReadOnly, Category="Survival|DamageSource")
	FString LastDamageSourceDetail;

	// 实际扣血的唯一入口。bAudibleHurt=false 用于非冲击性扣血（饥饿/
	// 口渴衰减、DoT 跳伤）：不播玩家受伤音效、不震屏，避免持续掉血
	// 时反复播/抖；战斗命中等冲击伤害保持默认 true。仅当挂在玩家
	// 角色身上才播/震，感染者/NPC 走同一函数不会误播玩家受伤声
	// 或震到玩家镜头（震屏开关见 Combat/LDCameraShake）。
	// 本重载不报来源：来源记 Unknown（覆盖旧记录——致命一击来源不明
	// 时宁可如实写未知，也不拿更早的伤害冒充死因）。知道来源的
	// 调用方请走 ApplyDamageFromSource。
	UFUNCTION(BlueprintCallable, Category="Survival") void ApplyDamage(float Amount, bool bAudibleHurt = true);
	// 带来源扣血：受击组件结算、感染者/Boss 直扣、武器直扣兜底、
	// 饥饿/口渴衰减都走这里，死亡时 GetDeathCauseText 据此生成死因。
	UFUNCTION(BlueprintCallable, Category="Survival")
	void ApplyDamageFromSource(float Amount, bool bAudibleHurt,
		ELDDamageSource Source, const FString& SourceDetail);
	// 按最近伤害来源生成死亡原因文本（中文、末世语气），供流程 UI
	// 死亡界面显示；来源未知时如实写未知，不编造。
	UFUNCTION(BlueprintPure, Category="Survival") FText GetDeathCauseText() const;
	// 篝火取暖入口：由 ALDCampfire 既有 1Hz ProximityCheck 调用，
	// Warmth01 为其 GetWarmth01(玩家位置)（中心 1、WarmRadius 边缘 0），
	// DeltaSeconds 为检查间隔。复用篝火半径判定，本组件不查篝火位置。
	UFUNCTION(BlueprintCallable, Category="Survival")
	void ApplyCampfireWarmth(float Warmth01, float DeltaSeconds);
	// 直接增减体温（钳到 0..MaxBodyTemperature）：篝火餐食「暖胃」
	// 增益（ULDMealBuffComponent 1Hz 结算拍）等小额持续升温走
	// 这里，外部不直接写 BodyTemperature 字段。
	UFUNCTION(BlueprintCallable, Category="Survival")
	void AddBodyTemperature(float Delta);
	UFUNCTION(BlueprintPure, Category="Survival")
	float GetBodyTemperature01() const
	{
		return MaxBodyTemperature > 0.f
			? FMath::Clamp(BodyTemperature / MaxBodyTemperature, 0.f, 1.f) : 0.f;
	}
	UFUNCTION(BlueprintPure, Category="Survival")
	bool IsCold() const { return BodyTemperature <= ColdDamageThreshold; }
	UFUNCTION(BlueprintPure, Category="Survival")
	bool IsOverheated() const { return BodyTemperature >= HeatDamageThreshold; }
	UFUNCTION(BlueprintCallable, Category="Survival") void Heal(float Amount);
	UFUNCTION(BlueprintCallable, Category="Survival") void Eat(float Amount);
	UFUNCTION(BlueprintCallable, Category="Survival") void Drink(float Amount);
	// 疾跑消耗体力，返回是否还有体力继续跑
	UFUNCTION(BlueprintCallable, Category="Survival") bool DrainStamina(float Amount);
	// 体力回满（睡眠恢复用，钳到 MaxStamina）；死亡状态不回
	// （重生走 RestoreFull），防睡死/尸体回体力串状态
	UFUNCTION(BlueprintCallable, Category="Survival") void RestoreStaminaFull();
	UFUNCTION(BlueprintPure, Category="Survival") bool IsAlive() const { return Health > 0.f; }
	UFUNCTION(BlueprintCallable, Category="Survival") void RestoreFull();

protected:
	virtual void TickComponent(float DeltaTime, ELevelTick TickType, FActorComponentTickFunction* ThisTickFunction) override;
private:
	// 环境驱动体温（昼夜/天气），只在既有 0.25s 降频 Tick 里跑；
	// 昼夜/天气 Actor 弱引用缓存，缺失时 5s 节流重试查找（关卡未放
	// 这两个 Actor 时体温只受篝火影响，不崩、不每拍全图扫描）。
	void UpdateBodyTemperature(float DeltaTime);
	TWeakObjectPtr<ALDDayNightCycle> CachedDayNight;
	TWeakObjectPtr<ALDWeatherSystem> CachedWeather;
	float EnvLookupCooldown = 0.f;
	bool bDeathFired = false;
};

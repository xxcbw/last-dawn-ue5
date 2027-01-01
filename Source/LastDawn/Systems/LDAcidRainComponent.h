#pragma once
#include "CoreMinimal.h"
#include "Components/ActorComponent.h"
#include "TimerManager.h"
#include "LDAcidRainComponent.generated.h"

class ULDEquipmentComponent;
class ULDSurvivalComponent;
class ULDWetnessComponent;

// ============================================================================
// 酸雨事件（2027-01-01，只挂主角；手机架构，无 Tick）
//
// 定位：低频天气事件，不是常驻天气状态。本组件只管「酸雨进行中」
// 这一段的玩法结算与查询，不自发触发、不改昼夜/天气系统：由集成方
// （昼夜/天气/剧情事件，时机建议见 Docs/AcidRain.md）在合适时机调
// StartAcidRain(DurationSeconds) / StopAcidRain()。普通雨仍走既有
// ALDWeatherSystem + ULDWetnessComponent，酸雨与普通雨可叠加（酸雨
// 期间天气系统是否同时下雨由集成方决定，本组件不读天气状态）。
//
// 实查既有实现后新增（不重复造）：
// - ULDEquipmentComponent：三槽护甲（Head/Body/Legs）、单件耐久、
//   DamageArmorSlot(Slot, Amount) 环境损耗入口（耗尽自动卸下并广播
//   OnArmorBroken）、FindArmorDef 可查单件 RadiationProtection
//   （防辐射服 HazmatSuit=0.65）。酸雨腐蚀直接走 DamageArmorSlot，
//   不另记耐久账；密封防护借 RadiationProtection 折算（见下）。
// - ULDSurvivalComponent：生命 0~100，扣血唯一入口
//   ApplyDamageFromSource(Amount, bAudibleHurt, Source, Detail)。
//   酸雨皮肤腐蚀走 ELDDamageSource::Environment + 明细「酸雨腐蚀」，
//   bAudibleHurt=false（持续掉血不反复播受伤音/震屏，同感染/伤势
//   DoT 口径），死亡界面死因如实写环境来源。
// - ULDWetnessComponent：湿身值 Wetness01 只读查询
//   GetWetness01()/IsWet()。本组件只读联动（湿身时酸液附着更久、
//   皮肤腐蚀略加快），不改湿身组件、不写湿身值。避雨判定复用其
//   口径：头顶 +220~+1500cm、ECC_WorldStatic 射线（同
//   LDWeatherVisuals / LDWetnessComponent 参数）；湿身组件的
//   IsShelteredFromRain 只在下雨/湿身拍更新，酸雨未必伴随普通雨，
//   故本组件同参数自查，不读它的缓存值防陈旧。集成方若有更准的
//   室内判定（如建筑体积），可用 SetSheltered 注入覆盖射线结果。
// - ALDRainCollector：下雨蓄浑水 DirtyWater（本就不可直接饮用，
//   须篝火烧开/净水器）。酸雨期间收集的雨水变酸：本组件只提供
//   IsRainWaterSafe() 查询供取水/饮用处拦截，不改收集器与物品表。
//
// 玩法（数值推导见 Docs/AcidRain.md 数值表）：
// - 露天淋酸雨：已装备护甲耐久缓慢腐蚀（头>身>腿，雨从头顶落）；
//   皮肤接触扣血很慢且有 15s 宽限期（先 Toast 警告、给玩家找
//   屋檐的反应时间，宽限内只腐蚀护甲不扣血）；穿戴护甲按覆盖
//   槽数减皮肤腐蚀，防辐射服等密封护甲再折算一层。
// - 避雨（屋檐/室内）：腐蚀与扣血全停，暴露计时快速衰减清零；
//   酸雨本身继续倒计时，雨停广播委托。
// - 酸雨期间及雨停后一段时间内，露天雨水/收集雨水变酸不可直接
//   饮用（IsRainWaterSafe=false），雨停后径流冲刷完自动恢复。
//
// 手机架构：无 Tick、无常驻定时器。非酸雨期间零负载（连心跳都
// 没有，雨水安全查询按世界时间惰性推导）；酸雨进行中才跑 1Hz
// 结算定时器（1 次避雨射线 + 三槽耐久 + 一次扣血），雨停即停表。
// 无粒子/材质/光源（视觉由集成方绑委托做，见文档），默认均衡档
// （1920x864~2218x1024 动态、60 帧不烫）新增负载可忽略，热降级
// 无需处理；战斗按钮/HUD 布局本组件不碰，只给委托与查询。
//
// 存档：不进存档、不升存档版本。酸雨是分钟级事件态（默认 240s），
// 同湿身/餐食增益口径：读档/重生当无酸雨，雨水安全查询随之恢复；
// 护甲耐久与生命的既有存档照常落盘，腐蚀结果不会丢。
//
// 集成（主线做，本组件不自挂载）：主角 CreateDefaultSubobject 挂载
// + 昼夜/天气侧触发 + HUD 绑委托/轮询小字 + 取水处查
// IsRainWaterSafe，步骤见 Docs/AcidRain.md。
// ⚠️ 未编译验证（本机无 UE 环境），数值待真机手玩回校。
// ============================================================================

// 酸雨开始（本次总时长秒）：HUD/视觉/音效集成订阅，本组件不播表现。
DECLARE_DYNAMIC_MULTICAST_DELEGATE_OneParam(FOnLDAcidRainStarted,
	float, DurationSeconds);
// 酸雨结束（实际持续秒 + 是否自然下完；被 StopAcidRain 提前停为
// false）：雨停 Toast/视觉收尾/成就统计订阅这个。
DECLARE_DYNAMIC_MULTICAST_DELEGATE_TwoParams(FOnLDAcidRainEnded,
	float, ActualDurationSeconds, bool, bEndedNaturally);
// 露天暴露状态翻转（酸雨中 true=正在淋、false=已避雨）：HUD 小字
// 事件驱动刷新，不轮询；酸雨开始/结束时也会按当前状态补发一次。
DECLARE_DYNAMIC_MULTICAST_DELEGATE_OneParam(FOnLDAcidRainExposureChanged,
	bool, bExposed);
// Toast 文案（酸雨将至/开始/腐蚀警告/雨停，带节流）：集成层转既有
// ULDToastWidget::ShowToast（Normal，不弹窗），本组件不拼 UI 风格。
DECLARE_DYNAMIC_MULTICAST_DELEGATE_OneParam(FOnLDAcidRainMessage, FText, Message);

UCLASS(ClassGroup = (LastDawn), meta = (BlueprintSpawnableComponent))
class LASTDAWN_API ULDAcidRainComponent : public UActorComponent
{
	GENERATED_BODY()
public:
	ULDAcidRainComponent();
	virtual void BeginPlay() override;
	virtual void EndPlay(const EEndPlayReason::Type EndPlayReason) override;

	// ---- 事件参数（蓝图可调，待真机手玩校准）----
	// StartAcidRain 传 <=0 时的默认时长：240s（普通雨 180~420s，
	// 酸雨取中段偏短，低频事件不拖太久）
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "AcidRain",
		meta = (ClampMin = "1.0"))
	float DefaultDurationSeconds = 240.f;
	// 单次时长硬上限（防集成方误传超长值把玩家锁在屋里）
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "AcidRain",
		meta = (ClampMin = "1.0"))
	float MaxDurationSeconds = 900.f;
	// 雨停后雨水仍变酸的径流冲刷期：雨停 120s 内收集/露天雨水
	// 仍不可直接饮用，之后自动恢复（IsRainWaterSafe 惰性推导）
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "AcidRain",
		meta = (ClampMin = "0.0"))
	float RainWaterUnsafeAfterSeconds = 120.f;

	// ---- 露天腐蚀数值 ----
	// 护甲耐久腐蚀速率（点/秒/件，乘槽位系数）：0.04 = 2.4 点/分钟，
	// 一场 240s 酸雨全程露天约蚀掉头部 9.6 点（护甲耐久量级
	// 60~100），是「心疼但不毁装」的慢腐蚀，逼避雨不逼脱装
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "AcidRain|Corrosion",
		meta = (ClampMin = "0.0"))
	float ArmorCorrosionPerSec = 0.04f;
	// 槽位暴露系数（雨从头顶落：头全额、身次之、腿最少）
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "AcidRain|Corrosion",
		meta = (ClampMin = "0.0", ClampMax = "1.0"))
	float HeadExposureFactor = 1.f;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "AcidRain|Corrosion",
		meta = (ClampMin = "0.0", ClampMax = "1.0"))
	float BodyExposureFactor = 0.75f;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "AcidRain|Corrosion",
		meta = (ClampMin = "0.0", ClampMax = "1.0"))
	float LegsExposureFactor = 0.5f;
	// 皮肤腐蚀扣血（点/秒，无护甲裸露基准）：0.08 = 4.8 点/分钟，
	// 满血全程硬扛一场 240s 酸雨约掉 18 点（扣宽限期），足够疼
	// 到必须避雨、又不至于来不及反应就死
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "AcidRain|Corrosion",
		meta = (ClampMin = "0.0"))
	float SkinDamagePerSec = 0.08f;
	// 暴露宽限期（秒）：连续露天淋酸雨先警告不扣血，给玩家找
	// 屋檐的反应时间；护甲腐蚀宽限期内照常（酸先咬装备）
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "AcidRain|Corrosion",
		meta = (ClampMin = "0.0"))
	float ExposureGraceSeconds = 15.f;
	// 避雨后暴露计时衰减倍率（避雨 1s 抵露天 2s，短暂探头不
	// 立刻吃满宽限、回屋躲一下就能重置节奏）
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "AcidRain|Corrosion",
		meta = (ClampMin = "0.0"))
	float ExposureDecayMultiplier = 2.f;
	// 穿满三槽护甲时皮肤腐蚀的减免上限（按已装备槽数/3 线性
	// 折算：单件约减 25%、三件减 75%）；密封护甲在此之外再乘
	// (1 - 最高 RadiationProtection)，防辐射服几乎免疫皮肤腐蚀
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "AcidRain|Corrosion",
		meta = (ClampMin = "0.0", ClampMax = "1.0"))
	float ArmorSkinProtectionMax = 0.75f;
	// 湿身联动：皮肤腐蚀乘 (1 + 本值 * Wetness01)，湿透时 +50%
	// （酸液附着湿衣服持续接触皮肤）；无湿身组件时按干身算
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "AcidRain|Corrosion",
		meta = (ClampMin = "0.0"))
	float WetnessDamageBonusMax = 0.5f;
	// 密封护甲自身腐蚀减免：单件腐蚀乘
	// (1 - 本值 * 该件 RadiationProtection)，防辐射服（0.65）
	// 自身约少蚀 32%，但不是免蚀（酸雨仍咬密封层）
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "AcidRain|Corrosion",
		meta = (ClampMin = "0.0", ClampMax = "1.0"))
	float SealedArmorCorrosionReduction = 0.5f;

	// 避雨射线高度（cm，与 LDWetnessComponent 同参数）：头顶上方
	// 此范围内有 WorldStatic 遮挡视为屋檐/室内。桥下/树冠误判
	// 只影响本事件结算，代价低；玩家自建屋顶默认 WorldStatic
	// 碰撞即可被检出（待真机确认，见文档未验项）
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "AcidRain",
		meta = (ClampMin = "100.0"))
	float ShelterTraceHeightCm = 1500.f;

	UPROPERTY(BlueprintAssignable, Category = "AcidRain")
	FOnLDAcidRainStarted OnAcidRainStarted;
	UPROPERTY(BlueprintAssignable, Category = "AcidRain")
	FOnLDAcidRainEnded OnAcidRainEnded;
	UPROPERTY(BlueprintAssignable, Category = "AcidRain")
	FOnLDAcidRainExposureChanged OnExposureChanged;
	UPROPERTY(BlueprintAssignable, Category = "AcidRain")
	FOnLDAcidRainMessage OnAcidRainMessage;

	// ---- 事件入口（集成方调用，本组件不自发触发）----
	// 开始一场酸雨：DurationSeconds<=0 用 DefaultDurationSeconds，
	// 钳到 MaxDurationSeconds。已在下酸雨时只延长剩余时长到
	// max(剩余, 传入) 并返回 false（不重复广播开始、不重置暴露
	// 计时）；新开始返回 true 并广播 OnAcidRainStarted。
	UFUNCTION(BlueprintCallable, Category = "AcidRain")
	bool StartAcidRain(float DurationSeconds);
	// 提前停雨（剧情/调试/天气系统接管）：广播 OnAcidRainEnded
	// (bEndedNaturally=false)；没在下时无动作返回 false。
	UFUNCTION(BlueprintCallable, Category = "AcidRain")
	bool StopAcidRain();
	// 酸雨将至预告（集成方在 StartAcidRain 前 LeadSeconds 秒调，
	// 给玩家回营/找屋檐的时间）：广播 Toast 文案并置待落标记，
	// 不调也行（开始 Toast + 15s 宽限期仍给反应时间）。
	UFUNCTION(BlueprintCallable, Category = "AcidRain")
	void NotifyAcidRainApproaching(float LeadSeconds);

	// ---- 查询（读缓存/惰性推导，HUD 每帧读也零成本）----
	UFUNCTION(BlueprintPure, Category = "AcidRain")
	bool IsAcidRaining() const { return bAcidRaining; }
	// 酸雨已排定待落（预告期）：NotifyAcidRainApproaching
	// 置位、StartAcidRain/雨停清零。天气预报区分今日
	// Warning/DoneToday 用（Docs/WeatherForecast.md §7）。
	UFUNCTION(BlueprintPure, Category = "AcidRain")
	bool IsAcidRainPending() const { return bAcidRainPending; }
	// 本场剩余秒数（没在下返回 0）
	UFUNCTION(BlueprintPure, Category = "AcidRain")
	float GetAcidRainRemainingSeconds() const;
	// 本场已持续秒数（没在下返回 0）
	UFUNCTION(BlueprintPure, Category = "AcidRain")
	float GetAcidRainElapsedSeconds() const;
	// 当前是否露天淋酸雨（酸雨中且未避雨；最近一拍判定）
	UFUNCTION(BlueprintPure, Category = "AcidRain")
	bool IsExposedToAcidRain() const { return bAcidRaining && !bSheltered; }
	// 当前是否判定为避雨中（屋檐/室内；非酸雨期间返回最近一次
	// 判定或注入值，不保证实时，HUD 只在酸雨期间读它）
	UFUNCTION(BlueprintPure, Category = "AcidRain")
	bool IsSheltered() const { return bSheltered; }
	// 连续暴露计时（秒，避雨衰减）；超过 ExposureGraceSeconds
	// 后开始扣皮肤血，HUD 可据此做警告强度
	UFUNCTION(BlueprintPure, Category = "AcidRain")
	float GetExposureSeconds() const { return ExposureSeconds; }
	// 是否已过宽限期正在扣皮肤血（露天且暴露超宽限）
	UFUNCTION(BlueprintPure, Category = "AcidRain")
	bool IsTakingSkinDamage() const
	{
		return IsExposedToAcidRain() && ExposureSeconds > ExposureGraceSeconds;
	}
	// 露天雨水/雨水收集是否可直接饮用：酸雨中与雨停后
	// RainWaterUnsafeAfterSeconds 内为 false（变酸），其余 true。
	// 取水/饮用处集成查它拦截；浑水 DirtyWater 本就不可直饮，
	// 本查询管的是「酸雨把雨水进一步变酸」这一层（见文档）。
	UFUNCTION(BlueprintPure, Category = "AcidRain")
	bool IsRainWaterSafe() const;
	// 雨水恢复安全还剩几秒（已安全返回 0）：HUD/收集器提示用
	UFUNCTION(BlueprintPure, Category = "AcidRain")
	float GetRainWaterUnsafeSecondsRemaining() const;
	// HUD 小字提示整句（无酸雨返回空文本，HUD 据此隐藏小字）：
	// 如「酸雨 · 露天腐蚀中，找屋檐避雨」「酸雨 · 避雨中」
	UFUNCTION(BlueprintPure, Category = "AcidRain")
	FText GetStatusHintText() const;

	// ---- 避雨判定注入（可选，集成方有更准室内判定才用）----
	// 注入后覆盖头顶射线结果，直到 ClearShelteredOverride；
	// 酸雨中注入立即刷新暴露状态并广播翻转。默认不注入走射线。
	UFUNCTION(BlueprintCallable, Category = "AcidRain")
	void SetSheltered(bool bInSheltered);
	UFUNCTION(BlueprintCallable, Category = "AcidRain")
	void ClearShelteredOverride();

private:
	// 结算拍：仅酸雨进行中 1Hz 跑（见类注释手机架构）
	void Step();
	// 自然下完/提前停的统一收尾：停表、记雨水变酸截止、广播
	void FinishAcidRain(bool bEndedNaturally);
	// 避雨判定：注入优先，否则头顶射线（同湿身口径）
	bool ResolveSheltered() const;
	bool TraceSheltered() const;
	// 刷新 bSheltered 并在酸雨中广播暴露翻转
	void UpdateSheltered(bool bNewSheltered);
	// 露天一拍结算：护甲腐蚀 + 宽限后皮肤扣血（DeltaSeconds 秒）
	void ApplyExposure(float DeltaSeconds);
	void MaybeSendMessage(const FText& Message, bool bForce = false);
	// 懒缓存同体组件（主角身上找，找不到对应结算跳过不崩）
	void EnsureComponentsCached();

	bool bAcidRaining = false;
	bool bAcidRainPending = false; // 预告期（见 IsAcidRainPending）
	bool bSheltered = false;
	bool bHasShelterOverride = false;
	bool bShelterOverrideValue = false;
	// 本场腐蚀警告 Toast 是否已发（每场至多一次，防刷屏）
	bool bCorrosionWarnedThisEvent = false;
	float RemainingSeconds = 0.f;
	float ElapsedSeconds = 0.f;
	float ExposureSeconds = 0.f;
	double LastStepTimeSeconds = -1.0;
	double LastMessageTimeSeconds = -100.0;
	// 雨水变酸截止的世界时间（秒）；-1 = 从未下过/已过期口径，
	// IsRainWaterSafe 与世界时间比较惰性推导，不开定时器
	double RainWaterUnsafeUntilTimeSeconds = -1.0;

	TWeakObjectPtr<ULDSurvivalComponent> CachedSurvival;
	TWeakObjectPtr<ULDEquipmentComponent> CachedEquipment;
	TWeakObjectPtr<ULDWetnessComponent> CachedWetness;
	FTimerHandle StepTimer;

	static constexpr float StepIntervalSeconds = 1.f;
	static constexpr float MessageCooldownSeconds = 20.f;
};

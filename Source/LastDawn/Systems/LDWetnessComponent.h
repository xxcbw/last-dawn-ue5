#pragma once
#include "CoreMinimal.h"
#include "Components/ActorComponent.h"
#include "TimerManager.h"
#include "World/LDWeatherSystem.h" // ELDWeather（委托处理函数参数，UHT 需完整定义）
#include "LDWetnessComponent.generated.h"

class ALDCampfire;
class ULDSurvivalComponent;

// ============================================================================
// 雨天湿身系统（2027-01-01，只挂主角；手机架构，无 Tick）
//
// 实查既有实现后新增（不重复造）：
// - ALDWeatherSystem：天气状态机 + OnWeatherChanged 委托，本组件只读监听，
//   不改天气文件。雨持续 180~420s。
// - ULDSurvivalComponent：下雨恒降温 RainCoolingPerSec=0.04/s（不分室内外）、
//   夜降 0.03/s；体温 0~100、中性 50、<=20 失温扣血。本组件不改生存文件，
//   湿身降温经其既有 AddBodyTemperature 入口结算。
// - ALDWaterVolume：涉水出水湿身 60s、湿身降温 0.03/s、篝火旁干燥 x4
//   （约 15s 干透），且有静态查询 GetPlayerWadingDepth /
//   GetPlayerWetRemainingSeconds。本组件把涉水并入同一条湿身值，
//   降温取上限不双重叠加（见下「降温统一口径」）。
// - ALDCampfire：本身不烘干，只提供 GetWarmth01（点燃取暖半径内 >0）；
//   烘干判定复用它，与涉水湿身同口径。
// - ALDWeatherVisuals：室内判定是其私有头顶射线（+220~+1500cm、
//   ECC_WorldStatic、2s 一次）；本组件用同参数自查，不依赖视觉 Actor
//   是否存在（视觉可关、玩法不能跟着关）。
//
// 玩法：湿身值 Wetness01 连续 0~1（干爽 -> 微湿 -> 湿透 -> 浑身湿透，
// 带滞回防边界抖动）。下雨露天逐渐打湿（约 75s 湿透）；涉水快速打湿
// （浅水目标 0.7、深水 1.0，约 4s 到顶）；无雨自然变干（湿透约 60s，
// 与涉水湿身 60s 同口径）；头顶有遮挡（室内/棚下）加速变干（约 40s）；
// 点燃篝火取暖半径内烘干最快（约 15s，与涉水湿身篝火 x4 同口径，
// 雨中站在篝火旁净变干约 19s）。室内与篝火干燥取较快者、不叠乘。
//
// 降温统一口径（防双重叠加，核心）：湿身降温目标值 = Wetness01 *
// MaxWetCoolingPerSec（0.03/s，与涉水湿身 WetCoolingPerSec 同值）。
// 本组件每拍只补「目标值 - 其它系统本拍已施加的同类降温」：
// - 涉水中（水域降温 0.06/0.12/s）或出水湿身计时中（0.03/s）：
//   已覆盖目标值，本组件补 0——雨淋湿身与涉水湿身永不叠加；
// - 露天淋雨：生存组件已施加 0.04/s >= 目标值上限，本组件补 0；
// - 雨停后 / 避雨时衣服还湿：无人施加，本组件按目标值全额降温
//   （湿衣服贴身持续失温，逼玩家回营烤干，这正是湿身的代价）；
// - 避雨（室内）时生存组件仍无差别施加淋雨 0.04/s，本组件按
//   bOffsetSurvivalRainCoolingWhenSheltered 抵消它，再按湿身目标值
//   降温，净效果 = 只剩湿衣服的失温。将来主线把生存组件改成
//   避雨感知后，把该开关关掉即可（见 Docs/WetnessSystem.md）。
// 镜像值 AssumedSurvivalRainCoolingPerSec / AssumedWadingWetCoolingPerSec
// 须与生存/水域默认值保持一致，改那边同步改这里（或蓝图实例覆写）。
//
// 手机架构：无 Tick。1Hz 定时器只在下雨/湿身/涉水时跑，干爽晴天
// 降为 2s 心跳（只查天气引用与涉水静态状态，零射线零扫描）；
// 避雨射线 1 次/拍（仅下雨或湿身时）、篝火列表 4s 缓存刷新
// （同涉水湿身口径）。默认均衡档（1920x864~2218x1024 动态、
// 60 帧不烫）新增负载可忽略；无粒子无材质无新光源，热降级无需处理。
//
// 存档：不进存档、不升存档版本。湿身是分钟级瞬时状态，与涉水湿身、
// 餐食增益同口径：读档/重生当干身（死亡时本组件自动清零，
// 主线重生流程也可显式调 ClearWetness）。
//
// 集成（主线做，本组件不自挂载）：主角 CreateDefaultSubobject 挂载 +
// HUD 绑 OnWetnessLevelChanged / OnWetnessMessage 并轮询
// GetStatusHintText 小字提示，步骤见 Docs/WetnessSystem.md。
// ⚠️ 未编译验证（本机无 UE 环境），数值待真机手玩回校。
// ============================================================================

// 湿身分档（数值顺序即湿重顺序，HUD 可按序着色/选图标）
UENUM(BlueprintType)
enum class ELDWetnessLevel : uint8
{
	Dry    UMETA(DisplayName = "干爽"),     // Wetness01 < 0.18（滞回下限）
	Damp   UMETA(DisplayName = "微湿"),     // >= 0.25
	Wet    UMETA(DisplayName = "湿透"),     // >= 0.60
	Soaked UMETA(DisplayName = "浑身湿透")  // >= 0.95
};

// 分档变化（旧档 -> 新档 + 当前湿身值）：HUD 小字/图标事件驱动刷新，
// 不轮询。逐拍湿身值不广播（防刷屏），实时值调 GetWetness01。
DECLARE_DYNAMIC_MULTICAST_DELEGATE_ThreeParams(FOnLDWetnessLevelChanged,
	ELDWetnessLevel, OldLevel, ELDWetnessLevel, NewLevel, float, Wetness01);
// Toast 文案（微湿/浑身湿透/干了，带 20s 节流）：集成层转既有
// ULDToastWidget::ShowToast（Normal，不弹窗），本组件不拼 UI 风格。
DECLARE_DYNAMIC_MULTICAST_DELEGATE_OneParam(FOnLDWetnessMessage, FText, Message);

UCLASS(ClassGroup = (LastDawn), meta = (BlueprintSpawnableComponent))
class LASTDAWN_API ULDWetnessComponent : public UActorComponent
{
	GENERATED_BODY()
public:
	ULDWetnessComponent();
	virtual void BeginPlay() override;
	virtual void EndPlay(const EEndPlayReason::Type EndPlayReason) override;

	// ---- 打湿/变干速率（Wetness01 每秒，推导见类注释）----
	// 露天淋雨打湿：1/75，约 75s 从干爽到浑身湿透（雨持续 180~420s，
	// 一场雨足够湿透，但躲进屋里能截断）
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Wetness",
		meta = (ClampMin = "0.0"))
	float RainWetRatePerSec = 1.f / 75.f;
	// 涉水打湿趋近速率：约 4s 到达水深目标（浅 0.7 / 深 1.0）
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Wetness",
		meta = (ClampMin = "0.0"))
	float WadingWetRatePerSec = 0.25f;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Wetness",
		meta = (ClampMin = "0.0", ClampMax = "1.0"))
	float ShallowWadingWetTarget = 0.7f;
	// 自然变干：1/60，湿透约 60s 干透（与涉水湿身 60s 同口径）
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Wetness",
		meta = (ClampMin = "0.0"))
	float NaturalDryRatePerSec = 1.f / 60.f;
	// 避雨（室内/棚下）变干：1/40，湿透约 40s
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Wetness",
		meta = (ClampMin = "0.0"))
	float ShelteredDryRatePerSec = 1.f / 40.f;
	// 篝火烘干：4/60，湿透约 15s（与涉水湿身篝火干燥 x4 同口径；
	// 与避雨干燥取较快者、不叠乘）
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Wetness",
		meta = (ClampMin = "0.0"))
	float CampfireDryRatePerSec = 4.f / 60.f;

	// ---- 降温（统一口径见类注释）----
	// 浑身湿透（Wetness01=1）时的湿身降温上限，与涉水湿身
	// WetCoolingPerSec 同值；实际施加只补差额、不与雨/涉水叠加
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Wetness|Cooling",
		meta = (ClampMin = "0.0"))
	float MaxWetCoolingPerSec = 0.03f;
	// 镜像值：生存组件 RainCoolingPerSec 默认 0.04，改那边同步改这里
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Wetness|Cooling",
		meta = (ClampMin = "0.0"))
	float AssumedSurvivalRainCoolingPerSec = 0.04f;
	// 镜像值：水域 WetCoolingPerSec 默认 0.03，改那边同步改这里
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Wetness|Cooling",
		meta = (ClampMin = "0.0"))
	float AssumedWadingWetCoolingPerSec = 0.03f;
	// 避雨时抵消生存组件无差别淋雨降温（见类注释）；主线把生存
	// 组件改成避雨感知后关掉，防双重抵消
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Wetness|Cooling")
	bool bOffsetSurvivalRainCoolingWhenSheltered = true;

	// 避雨射线高度（cm，与 LDWeatherVisuals 同参数）：头顶上方
	// 此范围内有 WorldStatic 遮挡视为室内/棚下。桥下/树冠误判
	// 只影响变干速度与淋雨抵消，代价低；玩家自建屋顶默认
	// WorldStatic 碰撞即可被检出（待真机确认，见文档未验项）
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Wetness",
		meta = (ClampMin = "100.0"))
	float ShelterTraceHeightCm = 1500.f;

	UPROPERTY(BlueprintAssignable, Category = "Wetness")
	FOnLDWetnessLevelChanged OnWetnessLevelChanged;
	UPROPERTY(BlueprintAssignable, Category = "Wetness")
	FOnLDWetnessMessage OnWetnessMessage;

	// ---- HUD 可读接口 ----
	UFUNCTION(BlueprintPure, Category = "Wetness")
	float GetWetness01() const { return Wetness01; }
	UFUNCTION(BlueprintPure, Category = "Wetness")
	ELDWetnessLevel GetWetnessLevel() const { return Level; }
	UFUNCTION(BlueprintPure, Category = "Wetness")
	bool IsWet() const { return Level != ELDWetnessLevel::Dry; }
	UFUNCTION(BlueprintPure, Category = "Wetness")
	bool IsSoaked() const { return Level == ELDWetnessLevel::Soaked; }
	// 最近一拍的处境（HUD 小字与调试用）：是否避雨中/篝火烘干中/
	// 露天淋雨打湿中
	UFUNCTION(BlueprintPure, Category = "Wetness")
	bool IsShelteredFromRain() const { return bSheltered; }
	UFUNCTION(BlueprintPure, Category = "Wetness")
	bool IsDryingByCampfire() const { return bNearLitCampfire && Wetness01 > 0.f; }
	UFUNCTION(BlueprintPure, Category = "Wetness")
	bool IsGettingWetFromRain() const { return bRaining && !bSheltered; }
	// 按最近一拍净速率估算干透剩余秒数；正在变湿或已干返回 -1
	UFUNCTION(BlueprintPure, Category = "Wetness")
	float GetEstimatedDrySecondsRemaining() const;
	// 分档中文名（干爽/微湿/湿透/浑身湿透）
	UFUNCTION(BlueprintPure, Category = "Wetness")
	static FText GetLevelDisplayName(ELDWetnessLevel InLevel);
	// HUD 小字提示整句（干爽时返回空文本，HUD 据此隐藏小字）：
	// 如「衣服湿透 · 体温流失加快，找篝火烤干」「避雨中 · 衣服渐干」
	UFUNCTION(BlueprintPure, Category = "Wetness")
	FText GetStatusHintText() const;

	// ---- 外部注入（瀑布/任务剧情等未来来源；钳到 0~1）----
	UFUNCTION(BlueprintCallable, Category = "Wetness")
	void AddWetness01(float Delta);
	UFUNCTION(BlueprintCallable, Category = "Wetness")
	void SetWetness01(float NewWetness01);
	// 清零（重生/读档/换装）：不广播 Toast，分档变化照常广播
	UFUNCTION(BlueprintCallable, Category = "Wetness")
	void ClearWetness();

private:
	UFUNCTION()
	void HandleWeatherChanged(ELDWeather OldWeather, ELDWeather NewWeather);
	// 结算拍：活跃 1Hz / 干爽晴天 2s 心跳（见类注释手机架构）
	void Step();
	void EnsureTimerInterval(float IntervalSeconds);
	// 发现并绑定天气系统（幂等；关卡未放时心跳节流重试，
	// 找不到则按晴天处理、湿身只受涉水驱动，不崩）
	void EnsureWeatherBound();
	bool TraceSheltered() const;
	void RefreshCampfireCache();
	bool CheckNearLitCampfire() const;
	// 按滞回阈值算新分档；变化时广播 + 节流 Toast
	void UpdateLevel();
	void MaybeSendMessage(const FText& Message);

	float Wetness01 = 0.f;
	ELDWetnessLevel Level = ELDWetnessLevel::Dry;
	bool bRaining = false;
	bool bSheltered = false;
	bool bNearLitCampfire = false;
	// 最近一拍湿身净速率（正=变湿、负=变干），估算干透时间用
	float LastNetRatePerSec = 0.f;
	double LastStepTimeSeconds = -1.0;
	double LastMessageTimeSeconds = -100.0;
	float WeatherLookupCooldown = 0.f;
	float CampfireCacheAgeSeconds = 100.f; // 首拍即刷新
	float CurrentTimerInterval = 0.f;

	TWeakObjectPtr<ALDWeatherSystem> CachedWeather;
	TWeakObjectPtr<ULDSurvivalComponent> CachedSurvival;
	TArray<TWeakObjectPtr<ALDCampfire>> CachedCampfires;
	FTimerHandle StepTimer;

	static constexpr float ActiveIntervalSeconds = 1.f;
	static constexpr float IdleIntervalSeconds = 2.f;
	static constexpr float MessageCooldownSeconds = 20.f;
};

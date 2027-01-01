#pragma once
#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "TimerManager.h"
#include "LDWeatherSystem.generated.h"

// 天气系统（手机架构）：不开 Tick，30s 定时器推进状态机。
// 本类只产出玩法倍率与事件；雾效/雨粒子/音效由蓝图监听 OnWeatherChanged 后
// 用 Niagara + ExponentialHeightFog 参数实现，粒子密度随画质档与热降级缩放，
// 默认均衡档不堆粒子。倍率口径：
// - 雨：水分衰减降低、感染者感知略降；雾：能见度大降、感染者感知降；
// - 沙尘暴：能见度最低、生存衰减升高、感染者感知升高（靠声音/气味）。
UENUM(BlueprintType)
enum class ELDWeather : uint8 { Clear, Rain, Fog, DustStorm };

DECLARE_DYNAMIC_MULTICAST_DELEGATE_TwoParams(FOnLDWeatherChanged, ELDWeather, OldWeather, ELDWeather, NewWeather);

UCLASS()
class LASTDAWN_API ALDWeatherSystem : public AActor
{
	GENERATED_BODY()
public:
	ALDWeatherSystem();
	virtual void BeginPlay() override;
	virtual void EndPlay(const EEndPlayReason::Type EndPlayReason) override;

	UPROPERTY(BlueprintReadOnly, Category="Weather") ELDWeather CurrentWeather = ELDWeather::Clear;
	UPROPERTY(BlueprintAssignable, Category="Weather") FOnLDWeatherChanged OnWeatherChanged;

	// 每种天气持续时长范围（真实秒）；晴天最长，恶劣天气短时压迫
	UPROPERTY(EditAnywhere, Category="Weather") float ClearMinSeconds = 600.f;
	UPROPERTY(EditAnywhere, Category="Weather") float ClearMaxSeconds = 1200.f;
	UPROPERTY(EditAnywhere, Category="Weather") float BadMinSeconds = 180.f;
	UPROPERTY(EditAnywhere, Category="Weather") float BadMaxSeconds = 420.f;
	UPROPERTY(EditAnywhere, Category="Weather") float CheckIntervalSeconds = 30.f;

	// 酸雨调度（2027-01-01 集成批，Docs/AcidRain.md）：白天
	// 转入普通雨时小概率转酸雨——每游戏日至多一场、提前
	// AcidRainWarningSeconds 预告（Toast 文案组件侧）、只在
	// 上午至傍晚前触发保证酸雨在入夜前结束，避开夜袭/血月夜
	// 同晚叠加（血月日当天也不触发）。骨架值待真机手玩调。
	UPROPERTY(EditAnywhere, Category="Weather|AcidRain", meta=(ClampMin="0.0", ClampMax="1.0"))
	float AcidRainChancePerRain = 0.20f;
	UPROPERTY(EditAnywhere, Category="Weather|AcidRain", meta=(ClampMin="0.0"))
	float AcidRainWarningSeconds = 45.f;
	UPROPERTY(EditAnywhere, Category="Weather|AcidRain", meta=(ClampMin="0.0"))
	float AcidRainDurationSeconds = 240.f;

	UFUNCTION(BlueprintCallable, Category="Weather") void ForceWeather(ELDWeather NewWeather, float DurationSeconds);
	// 某天是否已调度/下过酸雨（同日互斥查询口，2027-01-01
	// 尸潮迁徙批）：预告期即记 LastAcidRainDay，故预告中也
	// 返回 true。尸潮排期触发前查本函数，当日已占则让位
	UFUNCTION(BlueprintPure, Category="Weather|AcidRain")
	bool HasAcidRainOnDay(int32 Day) const
	{
		return Day > 0 && Day == LastAcidRainDay;
	}
	UFUNCTION(BlueprintPure, Category="Weather") float GetSurvivalDrainMultiplier() const;
	UFUNCTION(BlueprintPure, Category="Weather") float GetWaterDrainMultiplier() const;
	UFUNCTION(BlueprintPure, Category="Weather") float GetInfectedSenseMultiplier() const;
	UFUNCTION(BlueprintPure, Category="Weather") float GetVisibilityMeters() const;

private:
	void AdvanceWeather();
	ELDWeather RollNextWeather() const;
	void SetWeather(ELDWeather NewWeather, float DurationSeconds);
	// 转入普通雨时掷酸雨（守卫见头文件 AcidRainChancePerRain
	// 注释）；命中先预告、WarningSeconds 后正式下（定时器
	// 一次性，无常驻 Tick）。ForceWeather 手动切雨不掷（调试/
	// 剧情切天气不该顺带酸雨），只认自然 AdvanceWeather 转入。
	void MaybeScheduleAcidRain();
	void StartScheduledAcidRain();

	float WeatherEndsAt = 0.f;
	FTimerHandle CheckTimer;
	FTimerHandle AcidRainTimer;
	int32 LastAcidRainDay = 0; // 最近一场酸雨的 DayCount（每日至多一场）
	bool bAcidRainPending = false;
};

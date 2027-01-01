#pragma once
#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "LDThermalMonitor.generated.h"

// 热状态监控：安卓端读 PowerManager 热状态（getCurrentThermalStatus，
// API 29+）与热余量预测（getThermalHeadroom，API 30+），映射到 0-3 级后
// 经 ULDQualitySettings::ApplyThermalStepDown 静默降级：
// 分辨率下限 -> 阴影/体积雾 -> 分辨率上限 + 粒子/视距/植被。
// 不弹任何提示（用户定版，锁帧提示默认关）。分级表见
// Docs/MobileArchitecture.md 第 5 节。
// 轮询：TickInterval 5 秒一次 JNI 调用（热状态变化慢，禁止每帧 JNI）。
// 防抖滞回：变热立即降级（可跨级）；变凉需连续 2 次轮询（约 10 秒）
// 都更低才回升一级，逐级恢复不跳档，避免温度临界点来回跳。
// API 26-28 无 Thermal API：返回 0 级（Nominal），靠默认均衡档负载
// 控制温度，不报错。非安卓平台（编辑器调试）恒为 0 级。
// 由 LDGameMode 在 BeginPlay 自动生成（关卡已手动放置则不重复生成）。
UCLASS()
class LASTDAWN_API ALDThermalMonitor : public AActor
{
	GENERATED_BODY()
public:
	ALDThermalMonitor();
	virtual void Tick(float DeltaSeconds) override;

	// 本次轮询读到的热等级：0=正常 1=微热 2=热 3=过热
	UPROPERTY(BlueprintReadOnly, Category="Thermal") int32 ThermalLevel = 0;
	// 已实际应用的降级等级（滞回后可能与 ThermalLevel 不同，恢复期更高）
	UPROPERTY(BlueprintReadOnly, Category="Thermal") int32 AppliedThermalLevel = 0;
	// 调试/真机验收用：安卓原始 THERMAL_STATUS_*（0-6），不可用为 -1
	UPROPERTY(BlueprintReadOnly, Category="Thermal") int32 LastRawThermalStatus = -1;
	// 调试/真机验收用：getThermalHeadroom(10) 原始值（>=0），不可用/不支持为 -1
	UPROPERTY(BlueprintReadOnly, Category="Thermal") float LastThermalHeadroom = -1.f;
	// 安卓 Thermal API 是否已成功解析（API<29 或解析失败为 false）
	UPROPERTY(BlueprintReadOnly, Category="Thermal") bool bThermalApiAvailable = false;

private:
	int32 LowerReadStreak = 0; // 连续读到更低等级的次数（恢复滞回）
	int32 ReadAndroidThermalLevel();
};

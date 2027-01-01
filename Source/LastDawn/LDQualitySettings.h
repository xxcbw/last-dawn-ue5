#pragma once
#include "CoreMinimal.h"
#include "Kismet/BlueprintFunctionLibrary.h"
#include "LDQualitySettings.generated.h"

// 画质三档（目标机 REDMI K90 Max / 天玑9500 / 屏幕 2772x1280）：
// - 流畅档：动态分辨率约 1386x640 ~ 1600x720（50%~58%），60 帧优先。
// - 均衡档（默认）：动态分辨率约 1920x864 ~ 2218x1024（69%~80%），近景贴图 2K，
//   阴影 2048，烘焙全局光 + 动态太阳光，体积雾，Niagara 粒子，目标 60 帧不烫。
// - 极致档（手动）：原生 2772x1280，主角/武器 4K 贴图，阴影 4096，
//   Lumen 实验性开启（安卓 Vulkan），接受掉帧发烫。
// Nanite 只作英雄资产实验，不作默认。热降级静默下调（分辨率 -> 阴影/雾 ->
// 粒子/视距），不弹窗；锁帧/降级提示默认关（LDSettings）。
// 本类是运行时唯一入口：DeviceProfiles 只管启动初值，玩家在设置里切档、
// 热监控降级都走这里，避免两套数值打架。切档时保留当前热降级步数，
// 热降级恢复（Step=0）时精确回到当前档基线。
// CVar 写入用 ECVF_SetByCode（见 .cpp SetCVar 注释）：优先级须高于
// ini / DeviceProfile 已写的同名变量，否则切档与热降级会静默不生效
// （默认均衡档数值与 ini 基线相同，曾掩盖此问题）。
UENUM(BlueprintType)
enum class ELDQualityTier : uint8 { Smooth, Balanced, Extreme };

UCLASS()
class LASTDAWN_API ULDQualitySettings : public UBlueprintFunctionLibrary
{
	GENERATED_BODY()
public:
	UFUNCTION(BlueprintCallable, Category="Quality") static void ApplyTier(ELDQualityTier Tier);
	// 玩家在设置里手动切档走这个：应用并持久化到 GameUserSettings.ini
	// 并标记为手动档，重启后保留、开机自动分档永不覆盖。
	// ApplyTier 本身不写盘（开机/热降级恢复不该冒充手动选择）。
	UFUNCTION(BlueprintCallable, Category="Quality") static void ApplyTierAndPersist(ELDQualityTier Tier);
	// 开机选档，优先级：
	// 1) 玩家已保存的手动档（无来源标记的旧记录也按手动算，防覆盖）；
	// 2) 按设备能力自动分档：DeviceProfile Low -> 流畅档，
	//    Mid/High -> 均衡档，极致永不自动选；结果作为初始档
	//    持久化并标记为自动分档，下次开机无手动记录时重新判定；
	// 3) 无设备信号时用 DefaultGame.ini DefaultQualityTier
	//    （封顶均衡档），再兜底均衡档。
	// 热降级步数清零回基线（不持久化）。返回实际应用的档。
	// 设备信号来源与待编辑器确认的引擎 API 见 .cpp 判定函数注释。
	UFUNCTION(BlueprintCallable, Category="Quality") static ELDQualityTier ApplyStartupTier();
	// 当前档是否为开机自动分档（设置界面可据此显示「自动」；
	// 玩家手动切档后为 false）
	UFUNCTION(BlueprintPure, Category="Quality") static bool IsCurrentTierAutoAssigned();
	// 热降级 0-3 级（0=恢复当前档基线）：静默执行，不弹任何提示
	UFUNCTION(BlueprintCallable, Category="Quality") static void ApplyThermalStepDown(int32 Step);
	UFUNCTION(BlueprintPure, Category="Quality") static ELDQualityTier GetCurrentTier();
	UFUNCTION(BlueprintPure, Category="Quality") static int32 GetThermalStep();
};

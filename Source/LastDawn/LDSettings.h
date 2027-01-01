#pragma once
#include "CoreMinimal.h"

// 全局口径（用户定版，不得回退）：
// - 锁帧/保帧/热降级提示默认关闭，静默降级，不弹 toast/横幅。
// - 默认均衡档以手机不发烫为准；极致 2K 只在玩家手动选择时开启。
// - 存档与网页版 lastdawn_dev60__ / 公众 v58 完全隔离。
namespace LDSettings
{
	inline constexpr bool bShowThermalHints = false;
	inline constexpr bool bShowFrameLockHints = false;
	inline const TCHAR* SaveSlotName = TEXT("LastDawnUE5_Save01");
	inline constexpr int32 SaveUserIndex = 0;
	// 画质档持久化：玩家手动切档写 GameUserSettings.ini（安卓应用私有目录，
	// 重启保留）；无记录时才用 DefaultGame.ini 的 DefaultQualityTier。
	// 热降级步数不持久化，重启回当前档基线。
	inline const TCHAR* QualityConfigSection = TEXT("LastDawn");
	inline const TCHAR* PersistedQualityTierKey = TEXT("QualityTier");
	inline const TCHAR* DefaultQualityTierKey = TEXT("DefaultQualityTier");
	// 新手引导完成标记：与画质档同文件（GameUserSettings.ini）同
	// [LastDawn] 节，LDTutorialHintWidget 完成/跳过时写 true。
	// 新游戏删自动槽+0 号槽后无存档，引导据此清标记重跑；
	// 读档（有存档）不重弹已完成引导。
	inline const TCHAR* TutorialCompletedKey = TEXT("TutorialCompleted");
	// 切后台自动存档节流：5 秒内重复进后台不重复写盘
	inline constexpr double BackgroundSaveThrottleSeconds = 5.0;
	// 死亡到营地重生的延迟（留死亡表现/UI 的时间）
	inline constexpr float RespawnDelaySeconds = 2.5f;
}

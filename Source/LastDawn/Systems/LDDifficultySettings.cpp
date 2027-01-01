#include "Systems/LDDifficultySettings.h"
#include "LDSettings.h"
#include "Misc/ConfigCacheIni.h"

// 难度三档实现。手机口径：纯静态查询、无 Tick/定时器；当前档
// 内存缓存，首次查询才读 ini，切档同步更新缓存即时生效。
// 未编译验证（本机无 UE 工具链），按 UE5.5 API 编写。

namespace
{
// 持久化键（与画质档/灵敏度同文件 GameUserSettings.ini、
// 同 [LastDawn] 节，见 LDSettings::QualityConfigSection）。
// 存整型枚举值；读到越界值（手改 ini/版本回退）钳回标准档，
// 不让坏记录把游戏带进未知难度。
const TCHAR* DifficultyTierKey = TEXT("DifficultyTier");

ELDDifficulty GCachedDifficulty = ELDDifficulty::Standard;
bool GbDifficultyLoaded = false;

ELDDifficulty LoadDifficulty()
{
	if (GbDifficultyLoaded)
	{
		return GCachedDifficulty;
	}
	GbDifficultyLoaded = true;
	GCachedDifficulty = ELDDifficulty::Standard;
	int32 Stored = INDEX_NONE;
	if (GConfig && GConfig->GetInt(LDSettings::QualityConfigSection,
		DifficultyTierKey, Stored, GGameUserSettingsIni))
	{
		if (Stored >= static_cast<int32>(ELDDifficulty::Story)
			&& Stored <= static_cast<int32>(ELDDifficulty::Apocalypse))
		{
			GCachedDifficulty = static_cast<ELDDifficulty>(Stored);
		}
		// 越界记录：保持标准档（不回写修正，下次切档自然覆盖）
	}
	return GCachedDifficulty;
}
} // namespace

ELDDifficulty ULDDifficultySettings::GetDifficulty()
{
	return LoadDifficulty();
}

void ULDDifficultySettings::SetDifficultyAndPersist(ELDDifficulty Difficulty)
{
	// 先更新缓存：注入点下一次查询即按新档结算（切换即时生效），
	// 写盘失败也不影响本局难度（与灵敏度「内存先行」同口径）。
	GbDifficultyLoaded = true;
	GCachedDifficulty = Difficulty;
	if (!GConfig)
	{
		return;
	}
	// 值没变不写盘（重复点当前档不磨损闪存，与 SaveVolumes 同口径）
	int32 Existing = INDEX_NONE;
	const int32 NewValue = static_cast<int32>(Difficulty);
	if (GConfig->GetInt(LDSettings::QualityConfigSection,
			DifficultyTierKey, Existing, GGameUserSettingsIni)
		&& Existing == NewValue)
	{
		return;
	}
	GConfig->SetInt(LDSettings::QualityConfigSection,
		DifficultyTierKey, NewValue, GGameUserSettingsIni);
	GConfig->Flush(false, GGameUserSettingsIni);
}

// 数值表见头文件注释（剧情/标准/末世）；标准档全 1.0 恒等。
float ULDDifficultySettings::GetInfectedDamageMultiplierFor(ELDDifficulty Difficulty)
{
	switch (Difficulty)
	{
	case ELDDifficulty::Story:      return 0.60f;
	case ELDDifficulty::Apocalypse: return 1.50f;
	case ELDDifficulty::Standard:
	default:                        return 1.00f;
	}
}

float ULDDifficultySettings::GetInfectedHealthMultiplierFor(ELDDifficulty Difficulty)
{
	switch (Difficulty)
	{
	case ELDDifficulty::Story:      return 0.75f;
	case ELDDifficulty::Apocalypse: return 1.40f;
	case ELDDifficulty::Standard:
	default:                        return 1.00f;
	}
}

float ULDDifficultySettings::GetSurvivalDecayMultiplierFor(ELDDifficulty Difficulty)
{
	switch (Difficulty)
	{
	case ELDDifficulty::Story:      return 0.60f;
	case ELDDifficulty::Apocalypse: return 1.40f;
	case ELDDifficulty::Standard:
	default:                        return 1.00f;
	}
}

float ULDDifficultySettings::GetYieldMultiplierFor(ELDDifficulty Difficulty)
{
	switch (Difficulty)
	{
	case ELDDifficulty::Story:      return 1.50f;
	case ELDDifficulty::Apocalypse: return 0.75f;
	case ELDDifficulty::Standard:
	default:                        return 1.00f;
	}
}

float ULDDifficultySettings::GetInfectionGainMultiplierFor(ELDDifficulty Difficulty)
{
	switch (Difficulty)
	{
	case ELDDifficulty::Story:      return 0.50f;
	case ELDDifficulty::Apocalypse: return 1.60f;
	case ELDDifficulty::Standard:
	default:                        return 1.00f;
	}
}

float ULDDifficultySettings::GetInfectedDamageMultiplier()
{
	return GetInfectedDamageMultiplierFor(GetDifficulty());
}

float ULDDifficultySettings::GetInfectedHealthMultiplier()
{
	return GetInfectedHealthMultiplierFor(GetDifficulty());
}

float ULDDifficultySettings::GetSurvivalDecayMultiplier()
{
	return GetSurvivalDecayMultiplierFor(GetDifficulty());
}

float ULDDifficultySettings::GetYieldMultiplier()
{
	return GetYieldMultiplierFor(GetDifficulty());
}

float ULDDifficultySettings::GetInfectionGainMultiplier()
{
	return GetInfectionGainMultiplierFor(GetDifficulty());
}

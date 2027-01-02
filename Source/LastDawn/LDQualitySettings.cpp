#include "LDQualitySettings.h"
#include "Engine/Engine.h"
#include "HAL/IConsoleManager.h"
#include "LDSettings.h"
#include "Misc/ConfigCacheIni.h"

DEFINE_LOG_CATEGORY_STATIC(LogLDQuality, Log, All);

namespace
{
ELDQualityTier GCurrentTier = ELDQualityTier::Balanced; // 默认均衡档
int32 GThermalStep = 0;
bool GCurrentTierAutoAssigned = false; // 当前档是否开机自动分档（手动切档后清）

// 持久化来源标记（与 LDSettings::PersistedQualityTierKey 同节同文件）：
// 手动档 = QualityTier + QualityTierSource=Manual；
// 自动档 = QualityTier + QualityTierSource=Auto。
// 无来源标记的旧记录按手动算（本标记上线前只有手动切档会写
// QualityTier），开机自动分档永不覆盖手动档。
const TCHAR* QualityTierSourceKey = TEXT("QualityTierSource");
const TCHAR* QualityTierSourceManual = TEXT("Manual");
const TCHAR* QualityTierSourceAuto = TEXT("Auto");
// 可配置的 profile 名覆盖（QA/编辑器模拟机型用，见下方判定函数）：
// 在 GameUserSettings.ini 或 DefaultGame.ini 的 [LastDawn] 节写
// DeviceProfileNameOverride=Android_Low 即可模拟低端机开机分档。
const TCHAR* DeviceProfileNameOverrideKey = TEXT("DeviceProfileNameOverride");

// 全部 CVar 写入只走这两个 helper（基线 ApplyBaseline、热降级叠加
// ApplyThermalOverlay、Step=0 恢复都经此，无第二条写入路径），
// 因此切档/降级/恢复的优先级口径天然一致，不会出现一处盖得过、
// 一处盖不过的半失效。
//
// 必须用 ECVF_SetByCode，不能用 ECVF_SetByGameSetting：CVar 按
// SetBy 优先级裁决，后写不等于生效。GameSetting 优先级低于
// ProjectSetting / SystemSettings / DeviceProfile，而本工程 ini
// 已写过同一批变量（DefaultDeviceProfiles.ini 的分辨率/阴影/雾/
// sg.* 与 r.DynamicGlobalIlluminationMethod、DefaultEngine.ini
// 等），用 GameSetting 写会被 ini 基线静默压住——切流畅/极致档、
// 热降级都可能“调了没反应”。默认均衡档与 ini 基线数值相同，
// 恰好掩盖了这个问题，所以平时看不出来。
// SetByCode 高于上述 ini 来源，能盖过启动基线；代价是此后 ini /
// DeviceProfile 再写同一变量也不会盖回来——这正是想要的：本类是
// 运行时唯一入口（见头文件），DeviceProfile 只管开机初值，运行时
// 数值一律以本类当前档 + 热降级步数为准。
void SetCVar(const TCHAR* Name, float Value)
{
	if (IConsoleVariable* CVar = IConsoleManager::Get().FindConsoleVariable(Name))
	{
		CVar->Set(Value, ECVF_SetByCode);
	}
}
void SetCVarInt(const TCHAR* Name, int32 Value)
{
	if (IConsoleVariable* CVar = IConsoleManager::Get().FindConsoleVariable(Name))
	{
		CVar->Set(Value, ECVF_SetByCode);
	}
}
// ---- 开机自动分档判定（无手动记录时）：Low -> 流畅，Mid/High -> 均衡，
// 极致永不自动选。判定结果只作初始档持久化并标记 Auto，玩家手动
// 改档后以手动为准（ApplyTierAndPersist 写 Manual），此后开机不再
// 自动判定覆盖。热降级叠加在选定档基线之上，不受判定影响。
//
// 待编辑器确认API：引擎当前 Device Profile 名的公开读法拟用
// UDeviceProfileManager（疑似头文件 DeviceProfiles/DeviceProfileManager.h，
// 疑似签名 Get().GetActiveDeviceProfileName()），但本机无 UE5.5、
// 无法核实头文件路径与签名，按“不臆造 API”口径不落该调用。
// 备选方案（已落地，见 DetectAutoTier）：
// 1) 可配置 profile 名匹配：先读 ini 覆盖名（QA 模拟/将来 API
//    确认后把引擎返回的名字喂进同一个 MatchProfileName 即可，
//    匹配表不用改）；
// 2) 无覆盖名时用引擎开机已应用的 DeviceProfile CVar 基线推断：
//    本工程 DefaultDeviceProfiles.ini 三档数值互不重叠
//    （Low=58%/阴影1024，Mid/High=80%/阴影2048），且 GPU 专用
//    子 profile 继承父档 CVar——子 profile 名字不带 Low 标记时
//    名字匹配会漏判，CVar 推断反而覆盖这种情况。
// 首次在装 UE5.5 的电脑上确认 UDeviceProfileManager 头文件/签名
// 与真机 ActiveProfileName 实际形态后，把引擎名字作为
// DetectAutoTier 的第一信号接上（排在 ini 覆盖名之后、便于 QA
// 强制模拟），并给审计脚本白名单补该头。

// profile 名 -> 自动档。名字形态不确定（GPU 子 profile 可能不带
// Low/Mid/High 标记），故用包含匹配而非全等；认不出返回 false
// 交给下一信号，不猜。Extreme 名字也只落均衡：极致永不自动选。
bool MatchProfileName(const FString& ProfileName, ELDQualityTier& OutTier)
{
	if (ProfileName.IsEmpty())
	{
		return false;
	}
	if (ProfileName.Contains(TEXT("Low"), ESearchCase::IgnoreCase) ||
		ProfileName.Contains(TEXT("Smooth"), ESearchCase::IgnoreCase))
	{
		OutTier = ELDQualityTier::Smooth;
		return true;
	}
	if (ProfileName.Contains(TEXT("Mid"), ESearchCase::IgnoreCase) ||
		ProfileName.Contains(TEXT("High"), ESearchCase::IgnoreCase) ||
		ProfileName.Contains(TEXT("Extreme"), ESearchCase::IgnoreCase))
	{
		OutTier = ELDQualityTier::Balanced; // High=均衡封顶，非极致
		return true;
	}
	return false;
}

// 用引擎已应用的 DeviceProfile CVar 基线推断档位。必须在
// ApplyTier 覆写 CVar 之前读（ApplyStartupTier 保证顺序），
// 且只读进程内第一次判定并缓存：PIE 重开时 CVar 已被上一轮
// SetByCode 改成我们自己的档位值，再读只会自我确认。
// 阈值取两档基线之间留间隔（58 vs 80、1024 vs 2048），
// 两信号不一致（子 profile 单独覆写其一）时返回 false 不猜，
// 交给 ini 默认/均衡兜底，不会误落流畅。
bool InferTierFromStartupCVars(ELDQualityTier& OutTier)
{
	const IConsoleVariable* ScreenPctVar =
		IConsoleManager::Get().FindConsoleVariable(TEXT("r.ScreenPercentage"));
	const IConsoleVariable* ShadowVar =
		IConsoleManager::Get().FindConsoleVariable(TEXT("r.Shadow.MaxResolution"));
	if (!ScreenPctVar || !ShadowVar)
	{
		return false;
	}
	const float ScreenPct = ScreenPctVar->GetFloat();
	const int32 ShadowMaxRes = ShadowVar->GetInt();
	if (ScreenPct <= 62.f && ShadowMaxRes <= 1024)
	{
		OutTier = ELDQualityTier::Smooth; // Android_Low 基线 58%/1024
		return true;
	}
	if (ScreenPct >= 69.f && ShadowMaxRes >= 2048)
	{
		OutTier = ELDQualityTier::Balanced; // Android_Mid/High 基线 80%/2048
		return true;
	}
	return false;
}

// 自动分档判定入口：ini 覆盖名 -> CVar 基线推断。
// OutReason 供开机日志核对判定来源。结果进程内缓存（理由见上）。
bool DetectAutoTier(ELDQualityTier& OutTier, FString& OutReason)
{
	static bool bCached = false;
	static bool bCachedFound = false;
	static ELDQualityTier CachedTier = ELDQualityTier::Balanced;
	static FString CachedReason;
	if (bCached)
	{
		OutTier = CachedTier;
		OutReason = CachedReason;
		return bCachedFound;
	}
	bCached = true;

	if (GConfig)
	{
		FString OverrideName;
		// GameUserSettings 优先（真机 QA 改私有目录 ini 即可模拟，
		// 不用重打包）；其次 DefaultGame.ini（工程级模拟）。
		const bool bHasOverride =
			GConfig->GetString(LDSettings::QualityConfigSection,
				DeviceProfileNameOverrideKey, OverrideName, GGameUserSettingsIni) ||
			GConfig->GetString(LDSettings::QualityConfigSection,
				DeviceProfileNameOverrideKey, OverrideName, GGameIni);
		if (bHasOverride && MatchProfileName(OverrideName, CachedTier))
		{
			CachedReason = FString::Printf(
				TEXT("profile名覆盖=%s"), *OverrideName);
			bCachedFound = true;
		}
	}
	if (!bCachedFound && InferTierFromStartupCVars(CachedTier))
	{
		CachedReason = TEXT("DeviceProfile CVar基线推断");
		bCachedFound = true;
	}
	if (!bCachedFound)
	{
		CachedReason = TEXT("无设备信号");
	}
	OutTier = CachedTier;
	OutReason = CachedReason;
	return bCachedFound;
}

// 写档位 + 来源标记到 GameUserSettings.ini。值与来源都没变时
// 不写盘：自动分档每次开机都判定，避免无谓写闪存。
void PersistTier(ELDQualityTier Tier, bool bAutoAssigned)
{
	if (!GConfig)
	{
		return;
	}
	const TCHAR* Source = bAutoAssigned
		? QualityTierSourceAuto : QualityTierSourceManual;
	int32 ExistingTier = -1;
	FString ExistingSource;
	const bool bHasTier = GConfig->GetInt(LDSettings::QualityConfigSection,
		LDSettings::PersistedQualityTierKey, ExistingTier, GGameUserSettingsIni);
	const bool bHasSource = GConfig->GetString(LDSettings::QualityConfigSection,
		QualityTierSourceKey, ExistingSource, GGameUserSettingsIni);
	if (bHasTier && ExistingTier == static_cast<int32>(Tier) &&
		bHasSource && ExistingSource.Equals(Source, ESearchCase::IgnoreCase))
	{
		return;
	}
	GConfig->SetInt(LDSettings::QualityConfigSection,
		LDSettings::PersistedQualityTierKey,
		static_cast<int32>(Tier), GGameUserSettingsIni);
	GConfig->SetString(LDSettings::QualityConfigSection,
		QualityTierSourceKey, Source, GGameUserSettingsIni);
	GConfig->Flush(false, GGameUserSettingsIni);
}

// 每档基线（与 Config/DefaultDeviceProfiles.ini 启动初值保持一致，
// 改一处必须同步另一处）。ScreenPct 为动态分辨率上限，MinPct 为下限。
struct FTierBaseline
{
	float ScreenPct;
	float MinPct;
	bool bDynamicRes;
	int32 ShadowMaxRes;
	int32 VolumetricFog;
	int32 TextureQuality;
	int32 ViewDistanceQuality;
	int32 EffectsQuality;
	int32 FoliageQuality;
	// sg.* 完整封顶表：此前只写上面四项，阴影/抗锯齿/后处理/
	// GI/反射/着色实际跑引擎 AndroidScalability 默认值，均衡档
	// 可能在这些项上跑高档，与 60 帧不烫口径脱节。补全后三档
	// 全部由本表决定（纯封顶，不增加功耗）。
	int32 ShadowQuality;
	int32 AntiAliasingQuality;
	int32 PostProcessQuality;
	int32 GlobalIlluminationQuality;
	int32 ReflectionQuality;
	int32 ShadingQuality;
};

FTierBaseline GetBaseline(ELDQualityTier Tier)
{
	switch (Tier)
	{
	case ELDQualityTier::Smooth:
		// 约 1386x640 ~ 1600x720（原生 50%~58%），60 帧优先，烘焙光
		return { 58.f, 50.f, true, 1024, 0, 2, 1, 1, 1, 1, 1, 1, 0, 0, 1 };
	case ELDQualityTier::Extreme:
		// 手动极致档：原生 2772x1280、阴影 4096、Lumen 实验（Vulkan），
		// 接受掉帧发烫；平时关动态分辨率，真过热时热降级会临时打开保命
		return { 100.f, 100.f, false, 4096, 1, 3, 3, 3, 3, 3, 3, 3, 3, 3, 3 };
	case ELDQualityTier::Balanced:
	default:
		// 默认档：动态 1920x864 ~ 2218x1024（69%~80%），近景 2K、阴影 2048，
		// 烘焙全局光 + 动态太阳，目标 60 帧不烫。体积雾关：移动前向
		// 渲染里最重的全屏项之一，末世尘霾靠指数高度雾已成立；
		// 体积雾只留手动极致档。
		return { 80.f, 69.f, true, 2048, 0, 3, 2, 2, 2, 2, 2, 2, 1, 1, 2 };
	}
}

void ApplyBaseline(ELDQualityTier Tier)
{
	const FTierBaseline B = GetBaseline(Tier);
	SetCVar(TEXT("r.ScreenPercentage"), B.ScreenPct);
	// OperationMode=2 才是无条件开启；=1 是"按 GameUserSettings
	// 决定"，工程从未打开 bUseDynamicResolution，写 1 等于动态
	// 分辨率没开（固定跑上限、热降级压下限无效）。帧预算 15.5ms
	// 给 60 帧留余量。
	SetCVarInt(TEXT("r.DynamicRes.OperationMode"), B.bDynamicRes ? 2 : 0);
	SetCVar(TEXT("r.DynamicRes.FrameTimeBudget"), 15.5f);
	SetCVar(TEXT("r.DynamicRes.MinScreenPercentage"), B.MinPct);
	SetCVar(TEXT("r.DynamicRes.MaxScreenPercentage"), B.ScreenPct);
	SetCVarInt(TEXT("r.Shadow.MaxResolution"), B.ShadowMaxRes);
	// Lumen 只在极致档实验开关，其余档烘焙光（手机架构口径）
	SetCVarInt(TEXT("r.DynamicGlobalIlluminationMethod"),
		Tier == ELDQualityTier::Extreme ? 1 : 0);
	SetCVarInt(TEXT("r.VolumetricFog"), B.VolumetricFog);
	SetCVarInt(TEXT("sg.TextureQuality"), B.TextureQuality);
	SetCVarInt(TEXT("sg.ViewDistanceQuality"), B.ViewDistanceQuality);
	SetCVarInt(TEXT("sg.EffectsQuality"), B.EffectsQuality);
	SetCVarInt(TEXT("sg.FoliageQuality"), B.FoliageQuality);
	SetCVarInt(TEXT("sg.ShadowQuality"), B.ShadowQuality);
	SetCVarInt(TEXT("sg.AntiAliasingQuality"), B.AntiAliasingQuality);
	SetCVarInt(TEXT("sg.PostProcessQuality"), B.PostProcessQuality);
	SetCVarInt(TEXT("sg.GlobalIlluminationQuality"),
		B.GlobalIlluminationQuality);
	SetCVarInt(TEXT("sg.ReflectionQuality"), B.ReflectionQuality);
	SetCVarInt(TEXT("sg.ShadingQuality"), B.ShadingQuality);
	SetCVarInt(TEXT("t.MaxFPS"), 60);
}

// 在当前档基线之上叠加热降级（静默，不弹锁帧/降级提示，用户定版）：
// 1 级压动态分辨率下限；2 级阴影减半 + 关体积雾；
// 3 级再压分辨率上限 + 粒子/视距/植被各降一档。Step=0 即纯基线。
void ApplyThermalOverlay(int32 Step)
{
	if (Step <= 0)
	{
		return;
	}
	const FTierBaseline B = GetBaseline(GCurrentTier);

	// 1 级：分辨率先行。极致档平时关动态分辨率，过热时临时打开保命，
	// 凉下来 Step=0 自动恢复原生（玩家手动选极致的意愿不被永久改掉）
	SetCVarInt(TEXT("r.DynamicRes.OperationMode"), 2); // 无条件开，理由见 ApplyBaseline
	const float MinPct = (GCurrentTier == ELDQualityTier::Extreme)
		? 85.f
		: FMath::Max(B.MinPct - 8.f, 40.f);
	SetCVar(TEXT("r.DynamicRes.MinScreenPercentage"), MinPct);

	if (Step >= 2)
	{
		SetCVarInt(TEXT("r.Shadow.MaxResolution"), FMath::Max(B.ShadowMaxRes / 2, 512));
		SetCVarInt(TEXT("r.VolumetricFog"), 0);
		// 阴影/后处理各降一档；GI 强制关（极致档 Lumen 实验
		// 过热必须能降掉最重的一项，凉后回基线自动恢复）。
		SetCVarInt(TEXT("sg.ShadowQuality"),
			FMath::Max(B.ShadowQuality - 1, 0));
		SetCVarInt(TEXT("sg.PostProcessQuality"),
			FMath::Max(B.PostProcessQuality - 1, 0));
		SetCVarInt(TEXT("r.DynamicGlobalIlluminationMethod"), 0);
		SetCVarInt(TEXT("sg.GlobalIlluminationQuality"), 0);
	}
	if (Step >= 3)
	{
		// 过热：上限也压下来（均衡 80->69、流畅 58->50、极致 100->85），
		// 粒子/视距/植被各降一档，先保住不被系统限频/杀进程
		const float CapPct = (GCurrentTier == ELDQualityTier::Extreme) ? 85.f : B.MinPct;
		SetCVar(TEXT("r.ScreenPercentage"), CapPct);
		SetCVar(TEXT("r.DynamicRes.MaxScreenPercentage"), CapPct);
		SetCVar(TEXT("r.DynamicRes.MinScreenPercentage"),
			FMath::Max(MinPct - 8.f, 40.f));
		SetCVarInt(TEXT("sg.EffectsQuality"), FMath::Max(B.EffectsQuality - 1, 0));
		SetCVarInt(TEXT("sg.ViewDistanceQuality"), FMath::Max(B.ViewDistanceQuality - 1, 0));
		SetCVarInt(TEXT("sg.FoliageQuality"), FMath::Max(B.FoliageQuality - 1, 0));
	}
}
} // namespace

void ULDQualitySettings::ApplyTier(ELDQualityTier Tier)
{
	GCurrentTier = Tier;
	ApplyBaseline(Tier);
	ApplyThermalOverlay(GThermalStep); // 切档不丢当前热降级
}

void ULDQualitySettings::ApplyThermalStepDown(int32 Step)
{
	GThermalStep = FMath::Clamp(Step, 0, 3);
	ApplyBaseline(GCurrentTier);       // 先回基线，保证恢复精确、不残留
	ApplyThermalOverlay(GThermalStep);
}

ELDQualityTier ULDQualitySettings::GetCurrentTier()
{
	return GCurrentTier;
}

int32 ULDQualitySettings::GetThermalStep()
{
	return GThermalStep;
}

bool ULDQualitySettings::IsCurrentTierAutoAssigned()
{
	return GCurrentTierAutoAssigned;
}

void ULDQualitySettings::ApplyTierAndPersist(ELDQualityTier Tier)
{
	ApplyTier(Tier);
	GCurrentTierAutoAssigned = false;
	// 写用户设置 ini 而非 DefaultGame.ini：打包后 Default 只读，
	// GameUserSettings 落在安卓应用私有目录，重启/更新保留。
	// 标记 Manual：此后开机自动分档不再覆盖玩家选择。
	PersistTier(Tier, false);
}

ELDQualityTier ULDQualitySettings::ApplyStartupTier()
{
	// 热降级步数不持久化：每次开机回当前档基线
	// （打包版进程重启本就清零，此处保证编辑器 PIE 重开也不残留）。
	// 判定与选档都在 ApplyTier 覆写 CVar 之前完成，CVar 基线
	// 推断读到的才是引擎 DeviceProfile 的开机值。
	GThermalStep = 0;

	int32 TierValue = static_cast<int32>(ELDQualityTier::Balanced);
	bool bHasPersistedTier = false;
	FString PersistedSource;
	if (GConfig)
	{
		bHasPersistedTier = GConfig->GetInt(LDSettings::QualityConfigSection,
			LDSettings::PersistedQualityTierKey, TierValue, GGameUserSettingsIni);
		GConfig->GetString(LDSettings::QualityConfigSection,
			QualityTierSourceKey, PersistedSource, GGameUserSettingsIni);
	}

	// 1) 手动档优先、永不被自动分档覆盖：有档位记录且来源不是
	// Auto 即手动（无来源标记的旧记录只有手动切档会写，按手动算）。
	// 哪怕弱机型手动选了极致也尊重玩家选择，热降级兜底。
	const bool bHasManualTier = bHasPersistedTier &&
		!PersistedSource.Equals(QualityTierSourceAuto, ESearchCase::IgnoreCase);
	if (bHasManualTier)
	{
		const ELDQualityTier Tier =
			static_cast<ELDQualityTier>(FMath::Clamp(TierValue, 0, 2));
		GCurrentTierAutoAssigned = false;
		UE_LOG(LogLDQuality, Log,
			TEXT("开机选档: Tier=%d (0流畅/1均衡/2极致) 来源=手动记录"),
			static_cast<int32>(Tier));
		ApplyTier(Tier);
		return Tier;
	}

	// 2) 无手动记录：按设备能力自动分档（Low->流畅、Mid/High->均衡，
	// 极致永不自动选）。旧的 Auto 记录不算手动，每次开机重新判定，
	// 判定结果作为初始档写回并保持 Auto 标记。
	ELDQualityTier AutoTier = ELDQualityTier::Balanced;
	FString AutoReason;
	if (DetectAutoTier(AutoTier, AutoReason))
	{
		GCurrentTierAutoAssigned = true;
		PersistTier(AutoTier, true);
		UE_LOG(LogLDQuality, Log,
			TEXT("开机选档: Tier=%d (0流畅/1均衡/2极致) 来源=自动分档(%s)"),
			static_cast<int32>(AutoTier), *AutoReason);
		ApplyTier(AutoTier);
		return AutoTier;
	}

	// 3) 无设备信号：DefaultGame.ini 默认档，封顶均衡
	// （极致只手动选，ini 默认写 2 也不自动进极致），
	// 再兜底均衡。同样标记 Auto，下次开机仍可重新判定。
	int32 DefaultTierValue = static_cast<int32>(ELDQualityTier::Balanced);
	if (GConfig)
	{
		GConfig->GetInt(LDSettings::QualityConfigSection,
			LDSettings::DefaultQualityTierKey, DefaultTierValue, GGameIni);
	}
	const ELDQualityTier Tier = static_cast<ELDQualityTier>(FMath::Clamp(
		DefaultTierValue,
		static_cast<int32>(ELDQualityTier::Smooth),
		static_cast<int32>(ELDQualityTier::Balanced)));
	GCurrentTierAutoAssigned = true;
	PersistTier(Tier, true);
	UE_LOG(LogLDQuality, Log,
		TEXT("开机选档: Tier=%d (0流畅/1均衡/2极致) 来源=ini默认(%s)"),
		static_cast<int32>(Tier), *AutoReason);
	ApplyTier(Tier);
	return Tier;
}

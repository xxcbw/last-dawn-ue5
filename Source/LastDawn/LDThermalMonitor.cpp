#include "LDThermalMonitor.h"
#include "LDQualitySettings.h"

#if PLATFORM_ANDROID
#include "Android/AndroidApplication.h"
#include "Android/AndroidJNI.h"
#endif

DEFINE_LOG_CATEGORY_STATIC(LogLDThermal, Log, All);

namespace
{
// 轮询周期（秒）：热状态变化慢，5 秒一次 JNI 足够，禁止每帧调用。
constexpr float ThermalPollIntervalSeconds = 5.f;
// 恢复滞回：连续读到更低等级的轮询次数，达标只回升一级（约 10 秒一级）。
constexpr int32 RecoveryPollsPerStep = 2;
} // namespace

ALDThermalMonitor::ALDThermalMonitor()
{
	PrimaryActorTick.bCanEverTick = true;
	PrimaryActorTick.TickInterval = ThermalPollIntervalSeconds;
	// 纯逻辑 Actor：不参与渲染/碰撞，关卡流式时常驻
	SetActorHiddenInGame(true);
}

#if PLATFORM_ANDROID
namespace
{
// JNI 缓存：PowerManager 全局引用、其类全局引用与方法 ID 只解析一次，
// 之后每 5 秒轮询只做一到两次方法调用，不反复 FindClass/GetMethodID。
// 类全局引用保证方法 ID 在进程生命周期内有效（系统类本不卸载，双保险）。
// 解析失败分两类：
// - 确定性不可用（API<29、方法不存在）：bUnavailable 置位，不再重试，
//   恒返回 0 级（Nominal），行为与未接 JNI 时一致；
// - 瞬时失败（Activity 尚未就绪、取服务返回 null）：不置位，下一轮
//   轮询重试，最多 MaxResolveAttempts 次后放弃，避免每 5 秒反复查类。
struct FThermalJNI
{
	bool bResolved = false;
	bool bUnavailable = false;
	int32 ResolveAttempts = 0;
	int32 SdkInt = 0;
	jobject PowerManager = nullptr;   // 全局引用，进程生命周期内持有
	jclass PowerManagerClass = nullptr; // 全局引用，保方法 ID 有效
	jmethodID GetCurrentThermalStatus = nullptr; // API 29+
	jmethodID GetThermalHeadroom = nullptr;      // API 30+，可为 null
};
constexpr int32 MaxResolveAttempts = 3;

bool ClearJNIException(JNIEnv* Env)
{
	if (Env->ExceptionCheck())
	{
		Env->ExceptionClear();
		return true;
	}
	return false;
}

// 本次解析失败的收尾：确定性失败直接放弃；瞬时失败计数，超限放弃。
FThermalJNI& FailResolve(FThermalJNI& Cache, bool bDeterministic)
{
	if (bDeterministic || ++Cache.ResolveAttempts >= MaxResolveAttempts)
	{
		Cache.bUnavailable = true;
	}
	return Cache;
}

FThermalJNI& GetThermalJNI(JNIEnv* Env)
{
	static FThermalJNI Cache;
	if (Cache.bResolved || Cache.bUnavailable)
	{
		return Cache;
	}

	// 先读 SDK 版本：低版本直接调不存在的方法会抛 NoSuchMethodError，
	// 必须在解析方法 ID 之前按版本分流（工程 MinSDK 26）。
	jclass VersionClass = Env->FindClass("android/os/Build$VERSION");
	if (!VersionClass || ClearJNIException(Env))
	{
		return FailResolve(Cache, false);
	}
	jfieldID SdkField = Env->GetStaticFieldID(VersionClass, "SDK_INT", "I");
	if (!SdkField || ClearJNIException(Env))
	{
		Env->DeleteLocalRef(VersionClass);
		return FailResolve(Cache, false);
	}
	Cache.SdkInt = Env->GetStaticIntField(VersionClass, SdkField);
	Env->DeleteLocalRef(VersionClass);
	if (ClearJNIException(Env))
	{
		return FailResolve(Cache, false);
	}
	if (Cache.SdkInt < 29)
	{
		// API 26-28 无 Thermal API：返回 Nominal，不降级也不报错，
		// 靠默认均衡档负载控制温度（帧率启发式会与动态分辨率互相
		// 干扰，暂不做；真机若有老机型发烫反馈再加）。
		Cache.bUnavailable = true;
		return Cache;
	}

	// GameActivity 的全局引用由引擎持有，这里不 DeleteLocalRef。
	jobject Activity = FAndroidApplication::GetGameActivityThis();
	if (!Activity)
	{
		return FailResolve(Cache, false); // Activity 可能尚未就绪，下轮重试
	}
	jclass ActivityClass = Env->GetObjectClass(Activity);
	jmethodID GetSystemService = ActivityClass
		? Env->GetMethodID(ActivityClass, "getSystemService",
			"(Ljava/lang/String;)Ljava/lang/Object;")
		: nullptr;
	if (!GetSystemService || ClearJNIException(Env))
	{
		if (ActivityClass) Env->DeleteLocalRef(ActivityClass);
		return FailResolve(Cache, false);
	}
	jstring PowerName = Env->NewStringUTF("power"); // Context.POWER_SERVICE
	if (!PowerName || ClearJNIException(Env))
	{
		Env->DeleteLocalRef(ActivityClass);
		return FailResolve(Cache, false);
	}
	jobject PowerManagerLocal = Env->CallObjectMethod(Activity, GetSystemService, PowerName);
	Env->DeleteLocalRef(PowerName);
	Env->DeleteLocalRef(ActivityClass);
	if (!PowerManagerLocal || ClearJNIException(Env))
	{
		return FailResolve(Cache, false);
	}

	jclass PowerManagerClassLocal = Env->GetObjectClass(PowerManagerLocal);
	if (!PowerManagerClassLocal || ClearJNIException(Env))
	{
		Env->DeleteLocalRef(PowerManagerLocal);
		return FailResolve(Cache, false);
	}
	Cache.PowerManager = Env->NewGlobalRef(PowerManagerLocal);
	Cache.PowerManagerClass =
		static_cast<jclass>(Env->NewGlobalRef(PowerManagerClassLocal));
	Env->DeleteLocalRef(PowerManagerLocal);
	Env->DeleteLocalRef(PowerManagerClassLocal);
	if (!Cache.PowerManager || !Cache.PowerManagerClass || ClearJNIException(Env))
	{
		return FailResolve(Cache, false);
	}

	Cache.GetCurrentThermalStatus =
		Env->GetMethodID(Cache.PowerManagerClass, "getCurrentThermalStatus", "()I");
	if (ClearJNIException(Env))
	{
		Cache.GetCurrentThermalStatus = nullptr;
	}
	if (Cache.SdkInt >= 30)
	{
		Cache.GetThermalHeadroom =
			Env->GetMethodID(Cache.PowerManagerClass, "getThermalHeadroom", "(I)F");
		if (ClearJNIException(Env))
		{
			Cache.GetThermalHeadroom = nullptr; // 部分机型不支持，退回只看状态
		}
	}

	if (!Cache.GetCurrentThermalStatus && !Cache.GetThermalHeadroom)
	{
		// API>=29 却两个方法都解析不到：确定性不可用，不再重试
		Cache.bUnavailable = true;
		return Cache;
	}
	Cache.bResolved = true;
	UE_LOG(LogLDThermal, Log,
		TEXT("Thermal API 已接入: SDK=%d Status=%d Headroom=%d"),
		Cache.SdkInt,
		Cache.GetCurrentThermalStatus ? 1 : 0,
		Cache.GetThermalHeadroom ? 1 : 0);
	return Cache;
}
} // namespace
#endif // PLATFORM_ANDROID

int32 ALDThermalMonitor::ReadAndroidThermalLevel()
{
#if PLATFORM_ANDROID
	JNIEnv* Env = FAndroidApplication::GetJavaEnv();
	if (!Env)
	{
		return 0;
	}
	FThermalJNI& JNI = GetThermalJNI(Env);
	bThermalApiAvailable = JNI.bResolved;
	if (JNI.bUnavailable || !JNI.PowerManager)
	{
		LastRawThermalStatus = -1;
		LastThermalHeadroom = -1.f;
		return 0;
	}

	int32 Level = 0;

	if (JNI.GetCurrentThermalStatus)
	{
		// THERMAL_STATUS_NONE=0 LIGHT=1 MODERATE=2 SEVERE=3
		// CRITICAL=4 EMERGENCY=5 SHUTDOWN=6
		const int32 Status = Env->CallIntMethod(JNI.PowerManager, JNI.GetCurrentThermalStatus);
		if (!ClearJNIException(Env))
		{
			LastRawThermalStatus = Status;
			const int32 StatusLevel = (Status <= 0) ? 0 : (Status == 1) ? 1 : (Status == 2) ? 2 : 3;
			Level = FMath::Max(Level, StatusLevel);
		}
	}

	if (JNI.GetThermalHeadroom)
	{
		// 预测 10 秒后的热余量：1.0 为严重限频阈值，NaN 表示设备不支持。
		// 状态接口是"已经热了"，headroom 能提前一档降级，压住升温曲线。
		const float Headroom = Env->CallFloatMethod(
			JNI.PowerManager, JNI.GetThermalHeadroom, static_cast<jint>(10));
		if (!ClearJNIException(Env) && !FMath::IsNaN(Headroom))
		{
			LastThermalHeadroom = Headroom;
			const int32 HeadroomLevel =
				(Headroom >= 1.0f) ? 3 : (Headroom >= 0.85f) ? 2 : (Headroom >= 0.70f) ? 1 : 0;
			Level = FMath::Max(Level, HeadroomLevel);
		}
		else
		{
			LastThermalHeadroom = -1.f;
		}
	}

	return Level;
#else
	// 非安卓（编辑器/桌面调试）：恒 Nominal，不报错、不降级
	bThermalApiAvailable = false;
	LastRawThermalStatus = -1;
	LastThermalHeadroom = -1.f;
	return 0;
#endif
}

void ALDThermalMonitor::Tick(float DeltaSeconds)
{
	Super::Tick(DeltaSeconds);
	ThermalLevel = ReadAndroidThermalLevel();

	if (ThermalLevel > AppliedThermalLevel)
	{
		// 变热：立即静默降级（可跨级），不等滞回；全程无弹窗
		AppliedThermalLevel = ThermalLevel;
		LowerReadStreak = 0;
		ULDQualitySettings::ApplyThermalStepDown(AppliedThermalLevel);
		UE_LOG(LogLDThermal, Log,
			TEXT("热降级 -> %d 级 (rawStatus=%d headroom=%.2f)"),
			AppliedThermalLevel, LastRawThermalStatus, LastThermalHeadroom);
	}
	else if (ThermalLevel < AppliedThermalLevel)
	{
		// 变凉滞回：连续 RecoveryPollsPerStep 次轮询（约 10 秒）都更低
		// 才回升一级，逐级恢复（3->2->1->0），不整级跳回基线；
		// 仍未凉透时下一窗口继续回升，防温度临界点来回跳档。
		if (++LowerReadStreak >= RecoveryPollsPerStep)
		{
			--AppliedThermalLevel;
			LowerReadStreak = 0;
			ULDQualitySettings::ApplyThermalStepDown(AppliedThermalLevel);
			UE_LOG(LogLDThermal, Log,
				TEXT("热恢复 -> %d 级 (rawStatus=%d headroom=%.2f)"),
				AppliedThermalLevel, LastRawThermalStatus, LastThermalHeadroom);
		}
	}
	else
	{
		LowerReadStreak = 0;
	}
}

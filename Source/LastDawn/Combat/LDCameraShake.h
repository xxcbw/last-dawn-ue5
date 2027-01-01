#pragma once
#include "CoreMinimal.h"
// UE5.5 起震屏类从 Engine 模块迁到 EngineCameras 插件，头文件
// 路径为 Shakes/LegacyCameraShake.h，且 Build.cs 必须依赖
// "EngineCameras" 模块（.uproject 已启用同名插件），否则链接报错。
#include "Shakes/LegacyCameraShake.h"
#include "Combat/LDCombatTypes.h"
#include "Kismet/BlueprintFunctionLibrary.h"
#include "LDCameraShake.generated.h"

class AActor;

// 震屏表现（2026-12-31 接入）：设置面板「画面震动」开关的实际表现层。
// 此前 ULDSettingsWidget 只持久化开关并标注「表现待接入」，本文件补上
// 触发：玩家真实受伤、武器开火（枪/弓）。近战挥砍不震（不是开火，
// 且挥砍频率高、手机上易晕），空手攻击同理不震。
//
// 手机口径：
// - 无 Tick、无定时器、无新插件：只在受伤/开火事件里调一次
//   APlayerCameraManager::StartCameraShake（引擎相机修饰器驱动），
//   震完自停；bSingleInstance 防连发/连挨打时多实例叠加放大。
// - 幅度刻意压小（第三人称 + 横屏触屏，震大了晕且挡瞄准）：
//   受伤约 0.35s、旋转振幅 ~1.2°；开火约 0.12s、~0.45°，
//   Scale 再按伤害/武器类型微调并封顶。
// - 每次触发先读 ULDSettingsWidget::IsCameraShakeEnabled()（ini
//   内存读数，非读盘）：关则完全不震，连相机管理器都不碰；
//   开关在设置面板切换后立即生效，不需重启。
// - 流畅档与热降级静默减弱（Scale×0.6 起、热降级每步再降，
//   见 .cpp），不弹窗、不改战斗按钮/物品栏布局。
// ⚠️ 未编译验证（本机无 UE 环境）：ULegacyCameraShake 振荡字段与
// StartCameraShake 签名按 UE5.5 标准 API 写，首次编译需确认。

// 玩家受伤震屏：短促一记，伤害越大 Scale 越高（封顶，见 Statics）。
UCLASS(Blueprintable)
class LASTDAWN_API ULDHurtCameraShake : public ULegacyCameraShake
{
	GENERATED_BODY()
public:
	ULDHurtCameraShake();
};

// 武器开火震屏：极短极小，只给枪/弓一个「出手了」的确认感，
// 连发时靠 bSingleInstance 顶替上一发、不叠加。
UCLASS(Blueprintable)
class LASTDAWN_API ULDWeaponFireCameraShake : public ULegacyCameraShake
{
	GENERATED_BODY()
public:
	ULDWeaponFireCameraShake();
};

// 震屏统一入口：调用方只报事件，不各自碰相机/开关/画质档。
// 两个入口内部都先查 IsCameraShakeEnabled()，且只认本地玩家本体
// （ALDPlayerCharacter + 本地 PlayerController），感染者/NPC 受伤
// 或持械开火不会震到玩家镜头。
UCLASS()
class LASTDAWN_API ULDCameraShakeStatics : public UBlueprintFunctionLibrary
{
	GENERATED_BODY()
public:
	// 玩家真实受伤时调（生存组件实际扣血后；饥饿/口渴/DoT 等
	// 非冲击扣血不要调，与受伤音效 bAudibleHurt 同口径）。
	// DamageAmount < 1 的刮蹭不震，避免持续小额掉血把镜头抖成背景。
	UFUNCTION(BlueprintCallable, Category = "LastDawn|Camera")
	static void PlayHurtShake(AActor* PlayerActor, float DamageAmount);

	// 武器真正出手时调（TryFire 成功/弓放箭后；空仓、冷却中、
	// 拉弓未放不调）。只震枪与弓，近战直接返回。
	UFUNCTION(BlueprintCallable, Category = "LastDawn|Camera")
	static void PlayWeaponFireShake(AActor* WeaponOwner, ELDWeaponType WeaponType);

private:
	// 开关检查 + 本地玩家相机定位 + StartCameraShake 的唯一实现。
	// 返回是否真的播了（关开关/非本地玩家/无相机管理器都为 false）。
	static bool PlayShake(AActor* PlayerActor,
		TSubclassOf<UCameraShakeBase> ShakeClass, float Scale);
	// 画质/热状态减弱系数（流畅档、热降级步数；极致档不放大）。
	static float QualityScaleFactor();
};

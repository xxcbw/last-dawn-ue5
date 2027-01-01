#include "Combat/LDCameraShake.h"
#include "Camera/PlayerCameraManager.h"
#include "GameFramework/PlayerController.h"
#include "LDPlayerCharacter.h"
#include "LDQualitySettings.h"
#include "UI/LDSettingsWidget.h"

ULDHurtCameraShake::ULDHurtCameraShake()
{
	// 单实例：连挨打时新一记顶替旧的，不叠加放大（防晕 + 省开销）
	bSingleInstance = true;
	OscillationDuration = 0.35f;
	OscillationBlendInTime = 0.03f;
	OscillationBlendOutTime = 0.22f;
	// 旋转为主、位置只给一点（第三人称位置震多了像镜头松动）；
	// 随机初相位，避免每次受伤抖法一模一样
	RotOscillation.Pitch.Amplitude = 1.2f;
	RotOscillation.Pitch.Frequency = 18.f;
	RotOscillation.Pitch.InitialOffset = EInitialOscillatorOffset::EOO_OffsetRandom;
	RotOscillation.Yaw.Amplitude = 0.8f;
	RotOscillation.Yaw.Frequency = 15.f;
	RotOscillation.Yaw.InitialOffset = EInitialOscillatorOffset::EOO_OffsetRandom;
	RotOscillation.Roll.Amplitude = 0.6f;
	RotOscillation.Roll.Frequency = 13.f;
	RotOscillation.Roll.InitialOffset = EInitialOscillatorOffset::EOO_OffsetRandom;
	LocOscillation.Z.Amplitude = 2.5f;
	LocOscillation.Z.Frequency = 16.f;
	LocOscillation.Z.InitialOffset = EInitialOscillatorOffset::EOO_OffsetRandom;
}

ULDWeaponFireCameraShake::ULDWeaponFireCameraShake()
{
	// 单实例：连发枪每发顶替上一发，幅度恒定不累积
	bSingleInstance = true;
	OscillationDuration = 0.12f;
	OscillationBlendInTime = 0.01f;
	OscillationBlendOutTime = 0.08f;
	// 开火只给极小的俯仰回跳感，不做横向乱抖（挡瞄准、易晕）
	RotOscillation.Pitch.Amplitude = 0.45f;
	RotOscillation.Pitch.Frequency = 22.f;
	RotOscillation.Pitch.InitialOffset = EInitialOscillatorOffset::EOO_OffsetZero;
	RotOscillation.Yaw.Amplitude = 0.15f;
	RotOscillation.Yaw.Frequency = 20.f;
	RotOscillation.Yaw.InitialOffset = EInitialOscillatorOffset::EOO_OffsetRandom;
	LocOscillation.Z.Amplitude = 0.8f;
	LocOscillation.Z.Frequency = 20.f;
	LocOscillation.Z.InitialOffset = EInitialOscillatorOffset::EOO_OffsetZero;
}

float ULDCameraShakeStatics::QualityScaleFactor()
{
	// 流畅档先减弱一档；热降级每步再降 20%、下限 0.4（静默，
	// 与画质热降级同口径，不弹窗）。极致档不放大：震屏是手感
	// 不是画质，手动极致也不该更晕。
	float Factor = (ULDQualitySettings::GetCurrentTier() == ELDQualityTier::Smooth)
		? 0.6f : 1.f;
	const int32 ThermalStep = ULDQualitySettings::GetThermalStep();
	if (ThermalStep > 0)
	{
		Factor *= FMath::Max(0.4f, 1.f - 0.2f * static_cast<float>(ThermalStep));
	}
	return Factor;
}

bool ULDCameraShakeStatics::PlayShake(AActor* PlayerActor,
	TSubclassOf<UCameraShakeBase> ShakeClass, float Scale)
{
	// 开关先行：关则完全不震，连相机都不查（设置面板切换立即生效）
	if (!ULDSettingsWidget::IsCameraShakeEnabled())
	{
		return false;
	}
	// 只震本地玩家自己的镜头：NPC/感染者走同一代码路径不误震
	ALDPlayerCharacter* Player = Cast<ALDPlayerCharacter>(PlayerActor);
	if (!Player || !ShakeClass || Scale <= 0.f)
	{
		return false;
	}
	APlayerController* PC = Cast<APlayerController>(Player->GetController());
	if (!PC || !PC->IsLocalController() || !PC->PlayerCameraManager)
	{
		return false;
	}
	PC->PlayerCameraManager->StartCameraShake(ShakeClass, Scale,
		ECameraShakePlaySpace::CameraLocal, FRotator::ZeroRotator);
	return true;
}

void ULDCameraShakeStatics::PlayHurtShake(AActor* PlayerActor, float DamageAmount)
{
	// 刮蹭级小额扣血不震（持续掉血靠血条/音效提示，不抖镜头）
	if (DamageAmount < 1.f)
	{
		return;
	}
	// 伤害 -> 幅度：普通感染者一击（约 12）≈0.85，Boss 重击封顶 1.15
	const float BaseScale = FMath::Clamp(0.55f + DamageAmount / 40.f, 0.55f, 1.15f);
	PlayShake(PlayerActor, ULDHurtCameraShake::StaticClass(),
		BaseScale * QualityScaleFactor());
}

void ULDCameraShakeStatics::PlayWeaponFireShake(AActor* WeaponOwner,
	ELDWeaponType WeaponType)
{
	float BaseScale = 0.f;
	switch (WeaponType)
	{
	case ELDWeaponType::Gun:
		BaseScale = 1.f;
		break;
	case ELDWeaponType::Bow:
		BaseScale = 0.55f; // 放箭回跳弱于枪械
		break;
	case ELDWeaponType::Melee:
	default:
		return; // 近战挥砍不震（见头文件口径）
	}
	PlayShake(WeaponOwner, ULDWeaponFireCameraShake::StaticClass(),
		BaseScale * QualityScaleFactor());
}

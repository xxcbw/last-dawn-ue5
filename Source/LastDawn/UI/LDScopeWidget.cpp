#include "UI/LDScopeWidget.h"
#include "Blueprint/WidgetTree.h"
#include "Camera/CameraComponent.h"
#include "Combat/LDCombatComponent.h"
#include "Combat/LDCombatData.h"
#include "Combat/LDWeaponBase.h"
#include "Components/Border.h"
#include "Components/CanvasPanel.h"
#include "Components/CanvasPanelSlot.h"
#include "Components/TextBlock.h"
#include "Engine/World.h"
#include "LDPlayerCharacter.h"
#include "LDQualitySettings.h"
#include "LDSurvivalComponent.h"
#include "Rendering/DrawElements.h"
#include "Styling/SlateColor.h"
#include "Styling/SlateTypes.h" // FSlateFontInfo（刻度/倍率标签字号）
#include "Systems/LDWeaponModComponent.h"
#include "UI/LDUICommon.h"
#include "Widgets/SWidget.h" // SWidget::Invalidate + EInvalidateWidgetReason

namespace
{
	// 镜外遮罩：近黑不透明（正式镜面贴图未做，基础形兜底，
	// 见头文件）。不透明也让面板/弧线重叠处无接缝。
	const FLinearColor ScopeMaskColor(0.008f, 0.008f, 0.007f, 1.0f);
	// 镜圈金属环（暗锈铁，与武器改装件同色系）。
	const FLinearColor ScopeRingColor(0.160f, 0.130f, 0.100f, 1.0f);
	// 分划线近黑；下衬一层纸黄半透明，暗场景（夜里/室内）
	// 里黑线不至于消失，亮场景衬边不抢眼。
	const FLinearColor ReticleColor(0.015f, 0.015f, 0.015f, 0.92f);
	const FLinearColor ReticleUnderlayColor(0.850f, 0.800f, 0.680f, 0.30f);

	TArray<FVector2D> CirclePoints(const FVector2D& Center, float Radius, int32 Segments)
	{
		TArray<FVector2D> Points;
		Points.Reserve(Segments + 1);
		for (int32 Index = 0; Index <= Segments; ++Index)
		{
			const float Angle = 2.f * PI * static_cast<float>(Index)
				/ static_cast<float>(Segments);
			Points.Add(Center + FVector2D(FMath::Cos(Angle), FMath::Sin(Angle)) * Radius);
		}
		return Points;
	}

	void DrawLine(FSlateWindowElementList& OutDrawElements, int32 LayerId,
		const FPaintGeometry& PaintGeometry, const FVector2D& From,
		const FVector2D& To, const FLinearColor& Color, float Thickness)
	{
		const TArray<FVector2D> Line = { From, To };
		FSlateDrawElement::MakeLines(OutDrawElements, LayerId, PaintGeometry,
			Line, ESlateDrawEffect::None, Color, true, Thickness);
	}

	// 分划线双层画法：纸黄衬边（粗 +3）+ 近黑芯线。
	void DrawReticleLine(FSlateWindowElementList& OutDrawElements, int32 LayerId,
		const FPaintGeometry& PaintGeometry, const FVector2D& From,
		const FVector2D& To, float Thickness)
	{
		DrawLine(OutDrawElements, LayerId, PaintGeometry, From, To,
			ReticleUnderlayColor, Thickness + 3.f);
		DrawLine(OutDrawElements, LayerId + 1, PaintGeometry, From, To,
			ReticleColor, Thickness);
	}

	void ApplyFontSize(UTextBlock* Text, float Size)
	{
		if (!Text || Size <= 0.f) return;
		FSlateFontInfo Font = Text->GetFont();
		Font.Size = Size;
		Text->SetFont(Font);
	}

	FString MagnificationText(float InMagnification)
	{
		const float Rounded = FMath::RoundToFloat(InMagnification);
		if (FMath::Abs(InMagnification - Rounded) < 0.01f)
		{
			return FString::Printf(TEXT("%d×"), FMath::RoundToInt(InMagnification));
		}
		return FString::Printf(TEXT("%.1f×"), InMagnification);
	}
}

float ULDScopeWidget::ComputeScopedFOV(float BaseFOVDegrees, float InMagnification)
{
	if (!FMath::IsFinite(BaseFOVDegrees) || BaseFOVDegrees <= 1.f
		|| BaseFOVDegrees >= 179.f || !FMath::IsFinite(InMagnification)
		|| InMagnification <= 1.f)
	{
		return BaseFOVDegrees;
	}
	const float Magnification = FMath::Min(InMagnification, MaxScopeMagnification);
	const float HalfBaseRadians = FMath::DegreesToRadians(BaseFOVDegrees * 0.5f);
	return 2.f * FMath::RadiansToDegrees(
		FMath::Atan(FMath::Tan(HalfBaseRadians) / Magnification));
}

float ULDScopeWidget::ResolveMagnification(ALDPlayerCharacter* Player)
{
	if (!Player) return 0.f;
	ULDCombatComponent* Combat = Player->Combat
		? Player->Combat : Player->FindComponentByClass<ULDCombatComponent>();
	ALDWeaponBase* Weapon = Combat ? Combat->GetCurrentWeapon() : nullptr;
	if (!Weapon || !Weapon->Data) return 0.f;
	// 瞄具只装枪械（改装组件同口径拒绝弓/近战），本体镜同样
	// 只认枪械，防数据误填让石斧开镜。
	if (Weapon->Data->WeaponType != ELDWeaponType::Gun) return 0.f;

	ULDWeaponModComponent* WeaponMods = Player->WeaponMods
		? Player->WeaponMods
		: Player->FindComponentByClass<ULDWeaponModComponent>();
	if (WeaponMods && !Weapon->Data->WeaponId.IsNone())
	{
		const FName OpticItemId = WeaponMods->GetInstalledMod(
			Weapon->Data->WeaponId, ELDWeaponModSlot::Optic);
		if (!OpticItemId.IsNone())
		{
			FLDWeaponModDef OpticDef;
			if (WeaponMods->FindModDef(OpticItemId, OpticDef))
			{
				// 装了瞄具以瞄具倍率为准（红点 1.0 不进镜面）；
				// 定义查不到（坏覆盖数据）才回落武器本体倍率。
				return FMath::Clamp(OpticDef.OpticMagnification,
					0.f, MaxScopeMagnification);
			}
		}
	}
	return FMath::Clamp(Weapon->Data->ScopeMagnification,
		0.f, MaxScopeMagnification);
}

void ULDScopeWidget::NativeConstruct()
{
	Super::NativeConstruct();
	BuildFallbackIfNeeded();
	// 根恒 HitTestInvisible（显示时）/ Collapsed（隐藏时）：
	// 遮罩永不吃触摸，战斗钮与物品栏可点区不被拦截。
	SetVisibility(bScopeShown ? ESlateVisibility::HitTestInvisible
		: ESlateVisibility::Collapsed);
}

void ULDScopeWidget::NativeDestruct()
{
	// 销毁（切关卡/HUD 重建）立即恢复相机，不把缩放 FOV 与
	// 晃动旋转留给下一场景。
	HideScope(true);
	UnbindDelegates();
	Super::NativeDestruct();
}

void ULDScopeWidget::BuildFallbackIfNeeded()
{
	if (!WidgetTree || ScopeCanvas) return;
	if (!WidgetTree->RootWidget)
	{
		ScopeCanvas = WidgetTree->ConstructWidget<UCanvasPanel>(
			UCanvasPanel::StaticClass(), TEXT("ScopeCanvas"));
		ScopeCanvas->SetVisibility(ESlateVisibility::HitTestInvisible);
		WidgetTree->RootWidget = ScopeCanvas;
	}
	else
	{
		// WBP 已有根控件时不抢：只剩 NativePaint 遮罩弧线与
		// 分划（面板/标签无处落），正式 WBP 请留空根或同名画布。
		ScopeCanvas = Cast<UCanvasPanel>(WidgetTree->RootWidget);
		if (!ScopeCanvas) return;
	}

	const float R = ScopeRadiusDesignUnits;
	auto AddMaskPanel = [this](const TCHAR* Name, const FAnchors& Anchors,
		const FMargin& Offsets)
	{
		UBorder* Panel = WidgetTree->ConstructWidget<UBorder>(
			UBorder::StaticClass(), Name);
		Panel->SetBrushColor(ScopeMaskColor);
		Panel->SetVisibility(ESlateVisibility::HitTestInvisible);
		if (UCanvasPanelSlot* Slot = ScopeCanvas->AddChildToCanvas(Panel))
		{
			Slot->SetAnchors(Anchors);
			Slot->SetOffsets(Offsets);
			Slot->SetZOrder(0);
		}
	};
	// 左右面板全高、上下只盖镜圈正上方/正下方一段，四角的
	// 圆外区域由 NativePaint 同心弧线填满（同色不透明无接缝）。
	AddMaskPanel(TEXT("ScopeMaskLeft"), FAnchors(0.f, 0.f, 0.5f, 1.f),
		FMargin(0.f, 0.f, R, 0.f));
	AddMaskPanel(TEXT("ScopeMaskRight"), FAnchors(0.5f, 0.f, 1.f, 1.f),
		FMargin(R, 0.f, 0.f, 0.f));
	AddMaskPanel(TEXT("ScopeMaskTop"), FAnchors(0.5f, 0.f, 0.5f, 0.5f),
		FMargin(-R, 0.f, -R, R));
	AddMaskPanel(TEXT("ScopeMaskBottom"), FAnchors(0.5f, 0.5f, 0.5f, 1.f),
		FMargin(-R, R, -R, 0.f));

	// 距离刻度数字（分划参考刻度，非测距读数）：与 NativePaint
	// 下方刻度线同偏移，数字在刻度线右侧。
	const float TickOffsets[] = { 90.f, 180.f, 270.f, 360.f };
	const TCHAR* TickLabels[] = { TEXT("100"), TEXT("200"), TEXT("300"), TEXT("400") };
	for (int32 Index = 0; Index < 4; ++Index)
	{
		UTextBlock* Label = WidgetTree->ConstructWidget<UTextBlock>(
			UTextBlock::StaticClass(),
			*FString::Printf(TEXT("ScopeRangeLabel%d"), Index));
		Label->SetText(FText::FromString(TickLabels[Index]));
		Label->SetJustification(ETextJustify::Left);
		Label->SetColorAndOpacity(FSlateColor(LDUIColors::MutedText));
		Label->SetVisibility(ESlateVisibility::HitTestInvisible);
		ApplyFontSize(Label, 24.f);
		if (UCanvasPanelSlot* Slot = ScopeCanvas->AddChildToCanvas(Label))
		{
			Slot->SetAnchors(FAnchors(0.5f, 0.5f, 0.5f, 0.5f));
			Slot->SetAlignment(FVector2D(0.f, 0.5f));
			Slot->SetPosition(FVector2D(56.f, TickOffsets[Index]));
			Slot->SetSize(FVector2D(90.f, 30.f));
			Slot->SetZOrder(2);
		}
	}

	// 倍率 + 屏息操作标签（镜圈内下缘）：开镜即明示屏息按法，
	// 不靠玩家猜疾跑钮复用。
	InfoLabel = WidgetTree->ConstructWidget<UTextBlock>(
		UTextBlock::StaticClass(), TEXT("ScopeInfoLabel"));
	InfoLabel->SetJustification(ETextJustify::Center);
	InfoLabel->SetColorAndOpacity(FSlateColor(LDUIColors::PaperText));
	InfoLabel->SetVisibility(ESlateVisibility::HitTestInvisible);
	ApplyFontSize(InfoLabel, 30.f);
	if (UCanvasPanelSlot* Slot = ScopeCanvas->AddChildToCanvas(InfoLabel))
	{
		Slot->SetAnchors(FAnchors(0.5f, 0.5f, 0.5f, 0.5f));
		Slot->SetAlignment(FVector2D(0.5f, 0.5f));
		Slot->SetPosition(FVector2D(0.f, R - 64.f));
		Slot->SetSize(FVector2D(640.f, 40.f));
		Slot->SetZOrder(2);
	}
}

void ULDScopeWidget::BindToPlayer(ALDPlayerCharacter* InPlayer)
{
	if (Player.Get() != InPlayer)
	{
		// 换玩家先收旧镜恢复旧相机，再解绑防旧 Pawn 事件串台。
		HideScope(true);
		UnbindDelegates();
		Player = InPlayer;
	}
	if (ALDPlayerCharacter* P = Player.Get())
	{
		BoundCombat = P->Combat ? P->Combat
			: P->FindComponentByClass<ULDCombatComponent>();
		BoundWeaponMods = P->WeaponMods ? P->WeaponMods
			: P->FindComponentByClass<ULDWeaponModComponent>();
		BoundSurvival = P->Survival ? P->Survival
			: P->FindComponentByClass<ULDSurvivalComponent>();
		if (ULDCombatComponent* Combat = BoundCombat.Get())
		{
			Combat->OnWeaponEquipped.AddUniqueDynamic(
				this, &ULDScopeWidget::HandleWeaponEquipped);
		}
		if (ULDWeaponModComponent* Mods = BoundWeaponMods.Get())
		{
			Mods->OnModsChanged.AddUniqueDynamic(
				this, &ULDScopeWidget::HandleModsChanged);
		}
		if (ULDSurvivalComponent* Survival = BoundSurvival.Get())
		{
			Survival->OnDeath.AddUniqueDynamic(
				this, &ULDScopeWidget::HandlePlayerDeath);
		}
		// 键鼠 Shift/手柄疾跑键屏息注入（触屏疾跑钮走 HUD
		// 转发 SetBreathHoldHeld，两条来源在控件内合并）
		P->OnSprintKeyHeldChanged.AddUniqueDynamic(
			this, &ULDScopeWidget::HandleSprintKeyHeld);
	}
	RefreshScopeState(false);
}

void ULDScopeWidget::UnbindDelegates()
{
	if (ULDCombatComponent* Combat = BoundCombat.Get())
	{
		Combat->OnWeaponEquipped.RemoveDynamic(
			this, &ULDScopeWidget::HandleWeaponEquipped);
	}
	if (ULDWeaponModComponent* Mods = BoundWeaponMods.Get())
	{
		Mods->OnModsChanged.RemoveDynamic(
			this, &ULDScopeWidget::HandleModsChanged);
	}
	if (ULDSurvivalComponent* Survival = BoundSurvival.Get())
	{
		Survival->OnDeath.RemoveDynamic(
			this, &ULDScopeWidget::HandlePlayerDeath);
	}
	if (ALDPlayerCharacter* P = Player.Get())
	{
		P->OnSprintKeyHeldChanged.RemoveDynamic(
			this, &ULDScopeWidget::HandleSprintKeyHeld);
	}
	BoundCombat.Reset();
	BoundWeaponMods.Reset();
	BoundSurvival.Reset();
}

void ULDScopeWidget::SetAiming(bool bInAiming)
{
	bAiming = bInAiming;
	if (!bAiming)
	{
		ClearBreathSources();
	}
	RefreshScopeState(false);
}

void ULDScopeWidget::SetSuspended(bool bInSuspended)
{
	if (bSuspended == bInSuspended) return;
	bSuspended = bInSuspended;
	if (bSuspended)
	{
		ClearBreathSources();
	}
	// 挂起立即恢复（暂停期世界定时器冻结，过渡走不完）；
	// 解除挂起后若仍在开镜状态重新判定进镜。
	RefreshScopeState(bSuspended);
}

void ULDScopeWidget::SetBreathHoldHeld(bool bHeld)
{
	// 触屏来源（HUD 开镜期疾跑钮转发，路径不变）
	if (!bHeld)
	{
		bBreathHeldTouch = false;
		RefreshBreathHeld();
		return;
	}
	// 未开镜不预存屏息：先按疾跑再开镜须松开重按，避免开镜
	// 瞬间无意扣体力（标签已明示按法）。
	if (bScopeShown)
	{
		bBreathHeldTouch = true;
		RefreshBreathHeld();
	}
}

void ULDScopeWidget::SetExternalBreathHoldHeld(bool bHeld)
{
	// 外部来源（键鼠 Shift/手柄疾跑键）：与触屏同口径，
	// 未开镜不预存、镜内按住屏息且不疾跑。
	if (!bHeld)
	{
		bBreathHeldExternal = false;
		RefreshBreathHeld();
		return;
	}
	if (bScopeShown)
	{
		bBreathHeldExternal = true;
		RefreshBreathHeld();
		// 镜内 Shift 改作屏息、不触发疾跑（与触屏疾跑钮同
		// 口径）：IA_Sprint 的 StartSprint 先于屏息广播执行
		// （绑定顺序见主角 SetupPlayerInputComponent），此处
		// 清掉刚置上的疾跑；松开 Shift 不恢复疾跑，须重新
		// 按（防松息瞬间窜出去）。
		if (ALDPlayerCharacter* P = Player.Get())
		{
			P->SetSprinting(false);
		}
	}
}

void ULDScopeWidget::HandleSprintKeyHeld(bool bHeld)
{
	SetExternalBreathHoldHeld(bHeld);
}

void ULDScopeWidget::RefreshBreathHeld()
{
	bBreathHeld = bBreathHeldTouch || bBreathHeldExternal;
	if (!bBreathHeld)
	{
		// 全部来源松开才清闩锁：一处还按着时另一处松开不清，
		// 防体力见底后靠交替松按绕过闩锁反复进屏息。
		bBreathExhaustedLatch = false;
		if (bBreathActive)
		{
			bBreathActive = false;
			UpdateInfoLabel();
		}
	}
}

void ULDScopeWidget::ClearBreathSources()
{
	bBreathHeldTouch = false;
	bBreathHeldExternal = false;
	RefreshBreathHeld();
}

void ULDScopeWidget::RefreshScopeState(bool bImmediateHide)
{
	ALDPlayerCharacter* P = Player.Get();
	const bool bAlive = P && P->Survival && P->Survival->IsAlive();
	if (!bAiming || bSuspended || !bAlive || P->IsClimbing())
	{
		HideScope(bImmediateHide || bSuspended || !bAlive);
		return;
	}
	const float Resolved = ResolveMagnification(P);
	if (Resolved < MinScopeMagnification)
	{
		// 无瞄具/红点/近战弓开镜：保持普通准星原样，本控件不露。
		HideScope(bImmediateHide);
		return;
	}
	ShowScope(Resolved);
}

void ULDScopeWidget::ShowScope(float InMagnification)
{
	ALDPlayerCharacter* P = Player.Get();
	UCameraComponent* Camera = P ? P->FollowCamera : nullptr;
	if (!Camera)
	{
		HideScope(true);
		return;
	}
	if (!bCameraCaptured)
	{
		// 只在未捕获时记基础值：FOV 回落过渡中重新开镜不把
		// 已缩放的 FOV 当基础叠乘（防双重缩放）。
		BaseFOV = FMath::Clamp(Camera->FieldOfView, 30.f, 140.f);
		CurrentFOV = Camera->FieldOfView;
		BaseCameraRelativeRotation = Camera->GetRelativeRotation();
		CurrentSwayRotation = FRotator::ZeroRotator;
		bCameraCaptured = true;
	}
	Magnification = InMagnification;
	TargetFOV = ComputeScopedFOV(BaseFOV, Magnification);
	const bool bWasShown = bScopeShown;
	bScopeShown = true;
	SetVisibility(ESlateVisibility::HitTestInvisible);
	UpdateInfoLabel();
	InvalidatePaint();
	EnsureUpdateTimer();
	if (!bWasShown)
	{
		OnScopeActiveChanged.Broadcast(true);
	}
}

void ULDScopeWidget::HideScope(bool bImmediate)
{
	const bool bWasShown = bScopeShown;
	bScopeShown = false;
	bBreathActive = false;
	SetVisibility(ESlateVisibility::Collapsed);
	if (bImmediate || !bCameraCaptured)
	{
		RestoreCameraImmediate();
		StopUpdateTimer();
	}
	else
	{
		// 遮罩立即消失不残留，FOV/晃动平滑回落（定时器继续
		// 跑到恢复完成才停表）。
		TargetFOV = BaseFOV;
		EnsureUpdateTimer();
	}
	if (bWasShown)
	{
		OnScopeActiveChanged.Broadcast(false);
	}
}

void ULDScopeWidget::RestoreCameraImmediate()
{
	if (bCameraCaptured)
	{
		if (ALDPlayerCharacter* P = Player.Get())
		{
			if (UCameraComponent* Camera = P->FollowCamera)
			{
				Camera->SetFieldOfView(BaseFOV);
				Camera->SetRelativeRotation(BaseCameraRelativeRotation);
			}
		}
	}
	bCameraCaptured = false;
	CurrentFOV = BaseFOV;
	TargetFOV = BaseFOV;
	CurrentSwayRotation = FRotator::ZeroRotator;
	LastUpdateTime = -1.0;
}

void ULDScopeWidget::ApplyCameraState()
{
	ALDPlayerCharacter* P = Player.Get();
	UCameraComponent* Camera = P ? P->FollowCamera : nullptr;
	if (!Camera || !bCameraCaptured) return;
	Camera->SetFieldOfView(CurrentFOV);
	Camera->SetRelativeRotation(
		BaseCameraRelativeRotation + CurrentSwayRotation);
}

float ULDScopeWidget::DesiredUpdateInterval() const
{
	// 均衡/极致 30Hz；流畅档或热降级 >=2 步降 20Hz 静默省电，
	// 晃动本身是慢变量，20Hz 观感无差。
	const bool bReduced = ULDQualitySettings::GetCurrentTier()
			== ELDQualityTier::Smooth
		|| ULDQualitySettings::GetThermalStep() >= 2;
	return bReduced ? 0.05f : (1.f / 30.f);
}

void ULDScopeWidget::EnsureUpdateTimer()
{
	UWorld* World = GetWorld();
	if (!World) return;
	const float Interval = DesiredUpdateInterval();
	if (World->GetTimerManager().IsTimerActive(UpdateTimer)
		&& FMath::IsNearlyEqual(ActiveUpdateInterval, Interval))
	{
		return;
	}
	if (!World->GetTimerManager().IsTimerActive(UpdateTimer))
	{
		LastUpdateTime = -1.0;
	}
	ActiveUpdateInterval = Interval;
	World->GetTimerManager().SetTimer(UpdateTimer, this,
		&ULDScopeWidget::HandleUpdateTimer, Interval, true);
}

void ULDScopeWidget::StopUpdateTimer()
{
	if (UWorld* World = GetWorld())
	{
		World->GetTimerManager().ClearTimer(UpdateTimer);
	}
	ActiveUpdateInterval = 0.f;
	LastUpdateTime = -1.0;
}

float ULDScopeWidget::QualitySwayScale()
{
	float Factor = (ULDQualitySettings::GetCurrentTier()
		== ELDQualityTier::Smooth) ? 0.6f : 1.f;
	const int32 ThermalStep = ULDQualitySettings::GetThermalStep();
	if (ThermalStep > 0)
	{
		Factor *= FMath::Max(0.4f, 1.f - 0.2f * static_cast<float>(ThermalStep));
	}
	return Factor;
}

void ULDScopeWidget::HandleUpdateTimer()
{
	UWorld* World = GetWorld();
	if (!World) return;
	const double Now = World->GetTimeSeconds();
	const float DeltaSeconds = (LastUpdateTime >= 0.0)
		? FMath::Clamp(static_cast<float>(Now - LastUpdateTime), 0.f, 0.1f)
		: ActiveUpdateInterval;
	LastUpdateTime = Now;
	if (DeltaSeconds <= 0.f) return;

	// FOV 指数趋近目标（开镜约 0.15s 到位，收镜同速回落）。
	const float Alpha = 1.f - FMath::Exp(-12.f * DeltaSeconds);
	CurrentFOV += (TargetFOV - CurrentFOV) * Alpha;
	if (FMath::Abs(TargetFOV - CurrentFOV) < 0.05f)
	{
		CurrentFOV = TargetFOV;
	}

	if (bScopeShown)
	{
		UpdateBreathAndSway(DeltaSeconds);
	}
	else
	{
		// 收镜过渡：晃动快速衰减到零，与 FOV 回落同步收尾。
		const float Decay = FMath::Exp(-10.f * DeltaSeconds);
		CurrentSwayRotation = CurrentSwayRotation * Decay;
	}
	ApplyCameraState();

	if (!bScopeShown && CurrentFOV == BaseFOV
		&& CurrentSwayRotation.IsNearlyZero(0.01f))
	{
		RestoreCameraImmediate();
		StopUpdateTimer();
		return;
	}
	// 画质档/热降级变化时静默调整更新频率（Ensure 内脏比较）。
	EnsureUpdateTimer();
}

void ULDScopeWidget::UpdateBreathAndSway(float DeltaSeconds)
{
	ALDPlayerCharacter* P = Player.Get();
	ULDSurvivalComponent* Survival = P ? P->Survival : nullptr;

	// 屏息结算：按住且未见底闩锁时扣体力；DrainStamina 在
	// 体力归零时返回 false，即刻松息并闩锁到松开疾跑钮为止。
	const bool bWasBreathActive = bBreathActive;
	if (bBreathHeld && !bBreathExhaustedLatch && Survival)
	{
		if (Survival->DrainStamina(BreathStaminaPerSec * DeltaSeconds))
		{
			bBreathActive = true;
		}
		else
		{
			bBreathActive = false;
			bBreathExhaustedLatch = true;
		}
	}
	else
	{
		bBreathActive = false;
	}
	if (bBreathActive != bWasBreathActive || bBreathExhaustedLatch)
	{
		UpdateInfoLabel();
	}

	// 晃动幅度合成：倍率放大，体力/血量越低越大，移动加剧，
	// 屏息压到 18%，流畅/热降级静默减弱。全部读现成数值，
	// 不新增轮询源。
	const float StaminaFraction = (Survival && Survival->MaxStamina > 0.f)
		? FMath::Clamp(Survival->Stamina / Survival->MaxStamina, 0.f, 1.f) : 1.f;
	const float HealthFraction = (Survival && Survival->MaxHealth > 0.f)
		? FMath::Clamp(Survival->Health / Survival->MaxHealth, 0.f, 1.f) : 1.f;
	const float SpeedFraction = P
		? FMath::Clamp(P->GetVelocity().Size2D() / 450.f, 0.f, 1.f) : 0.f;
	float Amplitude = BaseSwayDegreesPerMagnification * Magnification;
	Amplitude *= 1.f + (1.f - StaminaFraction) * 0.8f;
	Amplitude *= 1.f + (1.f - HealthFraction) * 0.6f;
	Amplitude *= 1.f + SpeedFraction * 0.7f;
	Amplitude *= bBreathActive ? 0.18f : 1.f;
	Amplitude *= QualitySwayScale();
	Amplitude = FMath::Min(Amplitude, MaxSwayDegrees);

	// 慢速呼吸式晃动（约 0.55Hz，屏息时相位推进减半）；
	// 俯仰/偏航不同频不同相，避免画正圆的机械感。
	SwayPhase += DeltaSeconds * 2.f * PI * 0.55f
		* (bBreathActive ? 0.5f : 1.f);
	CurrentSwayRotation = FRotator(
		FMath::Sin(SwayPhase) * Amplitude,
		FMath::Sin(SwayPhase * 0.83f + 1.3f) * Amplitude * 0.8f,
		0.f);
}

void ULDScopeWidget::UpdateInfoLabel()
{
	if (!InfoLabel) return;
	FString Text = MagnificationText(Magnification);
	if (bBreathActive)
	{
		Text += TEXT(" · 屏息中");
	}
	else if (bBreathExhaustedLatch)
	{
		Text += TEXT(" · 体力不足，松开疾跑/Shift恢复");
	}
	else
	{
		Text += TEXT(" · 按住疾跑/Shift屏息");
	}
	if (Text != CachedInfoText)
	{
		CachedInfoText = Text;
		InfoLabel->SetText(FText::FromString(Text));
	}
}

void ULDScopeWidget::InvalidatePaint()
{
	if (TSharedPtr<SWidget> SlateWidget = GetCachedWidget())
	{
		SlateWidget->Invalidate(EInvalidateWidgetReason::Paint);
	}
}

void ULDScopeWidget::HandleWeaponEquipped(ALDWeaponBase* /*Weapon*/)
{
	// 切枪事件驱动复查：切到无镜武器收镜，切到带镜武器换
	// 倍率（ShowScope 内只改目标 FOV，不闪遮罩）。
	RefreshScopeState(false);
}

void ULDScopeWidget::HandleModsChanged(FName /*WeaponId*/,
	ELDWeaponModSlot Slot, FName /*OldModItemId*/, FName /*NewModItemId*/)
{
	// 只有瞄具槽变化影响倍率，其余槽不惊动镜面。
	if (Slot == ELDWeaponModSlot::Optic)
	{
		RefreshScopeState(false);
	}
}

void ULDScopeWidget::HandlePlayerDeath()
{
	// 死亡立即收镜恢复相机，不等 HUD 流程层打开（两者绑同一
	// OnDeath，顺序不定，本控件自守）。
	RefreshScopeState(true);
}

int32 ULDScopeWidget::NativePaint(const FPaintArgs& Args,
	const FGeometry& AllottedGeometry, const FSlateRect& MyCullingRect,
	FSlateWindowElementList& OutDrawElements, int32 LayerId,
	const FWidgetStyle& InWidgetStyle, bool bParentEnabled) const
{
	const int32 MaxLayer = Super::NativePaint(Args, AllottedGeometry,
		MyCullingRect, OutDrawElements, LayerId, InWidgetStyle, bParentEnabled);
	if (!bScopeShown) return MaxLayer;

	const FVector2D Size = AllottedGeometry.GetLocalSize();
	if (Size.X <= 0.f || Size.Y <= 0.f) return MaxLayer;
	const FVector2D Center = Size * 0.5f;
	const float Radius = FMath::Min(Size.X, Size.Y) * 0.43f;
	const float Scale = Radius / ScopeRadiusDesignUnits;
	const FPaintGeometry PaintGeometry = AllottedGeometry.ToPaintGeometry();
	// 流畅档弧线分段减半（静态绘制，省顶点；观感差可忽略）。
	const int32 Segments = (ULDQualitySettings::GetCurrentTier()
		== ELDQualityTier::Smooth) ? 48 : 72;

	// 圆外四角填充：同心粗弧线从镜圈向外步进到包围方块角
	// 距离，与四块 Border 面板同色拼成完整遮罩。
	for (float ArcRadius = Radius + 13.f * Scale;
		ArcRadius < Radius * 1.45f; ArcRadius += 26.f * Scale)
	{
		FSlateDrawElement::MakeLines(OutDrawElements, MaxLayer + 1,
			PaintGeometry, CirclePoints(Center, ArcRadius, Segments),
			ESlateDrawEffect::None, ScopeMaskColor, true, 28.f * Scale);
	}

	// 镜圈：暗锈铁粗环 + 内侧锈橙细线（末世配色，不做鲜艳
	// 网游色；正式镜面贴图到位后替换本段绘制）。
	FSlateDrawElement::MakeLines(OutDrawElements, MaxLayer + 2,
		PaintGeometry, CirclePoints(Center, Radius, Segments),
		ESlateDrawEffect::None, ScopeRingColor, true, 14.f * Scale);
	FSlateDrawElement::MakeLines(OutDrawElements, MaxLayer + 3,
		PaintGeometry, CirclePoints(Center, Radius - 10.f * Scale, Segments),
		ESlateDrawEffect::None, LDUIColors::RustBorder, true, 2.5f * Scale);

	// 十字分划（duplex 式：外段粗、内段细、中心留空 + 中心点）。
	const float InnerRadius = Radius - 16.f * Scale;
	const float ThickStart = 150.f * Scale;
	const float CenterGap = 22.f * Scale;
	const int32 ReticleLayer = MaxLayer + 4;
	// 水平线左右两段。
	DrawReticleLine(OutDrawElements, ReticleLayer, PaintGeometry,
		Center + FVector2D(-InnerRadius, 0.f),
		Center + FVector2D(-ThickStart, 0.f), 7.f * Scale);
	DrawReticleLine(OutDrawElements, ReticleLayer, PaintGeometry,
		Center + FVector2D(-ThickStart, 0.f),
		Center + FVector2D(-CenterGap, 0.f), 2.5f * Scale);
	DrawReticleLine(OutDrawElements, ReticleLayer, PaintGeometry,
		Center + FVector2D(CenterGap, 0.f),
		Center + FVector2D(ThickStart, 0.f), 2.5f * Scale);
	DrawReticleLine(OutDrawElements, ReticleLayer, PaintGeometry,
		Center + FVector2D(ThickStart, 0.f),
		Center + FVector2D(InnerRadius, 0.f), 7.f * Scale);
	// 垂直线上段（粗细同水平）；下段细线贯穿距离刻度到圈底。
	DrawReticleLine(OutDrawElements, ReticleLayer, PaintGeometry,
		Center + FVector2D(0.f, -InnerRadius),
		Center + FVector2D(0.f, -ThickStart), 7.f * Scale);
	DrawReticleLine(OutDrawElements, ReticleLayer, PaintGeometry,
		Center + FVector2D(0.f, -ThickStart),
		Center + FVector2D(0.f, -CenterGap), 2.5f * Scale);
	DrawReticleLine(OutDrawElements, ReticleLayer, PaintGeometry,
		Center + FVector2D(0.f, CenterGap),
		Center + FVector2D(0.f, InnerRadius), 2.5f * Scale);
	// 中心点：短十字粗线，晃动时仍可读落点中心。
	DrawReticleLine(OutDrawElements, ReticleLayer, PaintGeometry,
		Center + FVector2D(-7.f * Scale, 0.f),
		Center + FVector2D(7.f * Scale, 0.f), 4.f * Scale);
	DrawReticleLine(OutDrawElements, ReticleLayer, PaintGeometry,
		Center + FVector2D(0.f, -7.f * Scale),
		Center + FVector2D(0.f, 7.f * Scale), 4.f * Scale);

	// 距离刻度：下方四档（数字标签在子控件，100/200/300/400
	// 参考刻度），上方与左右各两三档短刻度辅助测距估算。
	const float RangeTickOffsets[] = { 90.f, 180.f, 270.f, 360.f };
	const float RangeTickHalfWidths[] = { 26.f, 34.f, 42.f, 50.f };
	for (int32 Index = 0; Index < 4; ++Index)
	{
		const float Y = RangeTickOffsets[Index] * Scale;
		const float HalfWidth = RangeTickHalfWidths[Index] * Scale;
		DrawReticleLine(OutDrawElements, ReticleLayer, PaintGeometry,
			Center + FVector2D(-HalfWidth, Y),
			Center + FVector2D(HalfWidth, Y), 3.f * Scale);
	}
	const float SideTickOffsets[] = { 90.f, 180.f, 270.f };
	for (float Offset : SideTickOffsets)
	{
		const float X = Offset * Scale;
		const float HalfHeight = 20.f * Scale;
		DrawReticleLine(OutDrawElements, ReticleLayer, PaintGeometry,
			Center + FVector2D(-X, -HalfHeight),
			Center + FVector2D(-X, HalfHeight), 3.f * Scale);
		DrawReticleLine(OutDrawElements, ReticleLayer, PaintGeometry,
			Center + FVector2D(X, -HalfHeight),
			Center + FVector2D(X, HalfHeight), 3.f * Scale);
		DrawReticleLine(OutDrawElements, ReticleLayer, PaintGeometry,
			Center + FVector2D(-HalfHeight, -X),
			Center + FVector2D(HalfHeight, -X), 3.f * Scale);
	}

	return MaxLayer + 6;
}

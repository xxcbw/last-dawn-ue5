#include "UI/LDCompassWidget.h"
#include "Blueprint/WidgetTree.h"
#include "Components/Border.h"
#include "Components/CanvasPanel.h"
#include "Components/CanvasPanelSlot.h"
#include "Components/TextBlock.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "GameFramework/Pawn.h"
#include "GameFramework/PlayerController.h"
#include "Rendering/DrawElements.h"
#include "Styling/SlateColor.h"
#include "Styling/SlateTypes.h" // FSlateFontInfo（方位字字号）
#include "Widgets/SWidget.h" // SWidget::Invalidate + EInvalidateWidgetReason
#include "World/LDCampfire.h"
#include "World/LDZoneStronghold.h"
#include "World/LDDeathCache.h" // 遗物包方向点（GetActiveMarkerInfo 节流查询）

namespace
{
	// 方位字（与小地图罗盘同口径：0=北，顺时针每 45° 一个）。
	const TCHAR* DirectionNames[8] = {
		TEXT("北"), TEXT("东北"), TEXT("东"), TEXT("东南"),
		TEXT("南"), TEXT("西南"), TEXT("西"), TEXT("西北")
	};

	// 据点未清剿锈红（与小地图标记同色，只在本文件用）。
	const FLinearColor StrongholdHostileColor(0.620f, 0.240f, 0.180f, 1.0f);
	// 遗物包暗橙（与小地图标记/包体小旗同色）。
	const FLinearColor DeathCacheColor(0.850f, 0.450f, 0.150f, 1.0f);
	// 指南针底：比通用面板更透，条子常驻顶中不压画面。
	const FLinearColor CompassPanelColor(0.090f, 0.082f, 0.066f, 0.38f);

	// 方位差归一到 [-180,180)：右正左负，自己算不依赖
	// FindDeltaAngleDegrees 的参数顺序记忆。
	float WrapDeltaDegrees(float Degrees)
	{
		float Wrapped = FMath::Fmod(Degrees + 180.f, 360.f);
		if (Wrapped < 0.f) Wrapped += 360.f;
		return Wrapped - 180.f;
	}

	// 世界方位角（度）：目标相对玩家，0=北(+X) 顺时针为正。
	// 东(+Y)=90、南(-X)=180、西(-Y)=270，与 Yaw 同口径。
	float BearingDegrees(const FVector& From, const FVector& To)
	{
		const FVector Delta = To - From;
		return FMath::RadiansToDegrees(FMath::Atan2(Delta.Y, Delta.X));
	}

	void ApplyFontSize(UTextBlock* Text, float Size)
	{
		if (!Text || Size <= 0.f) return;
		FSlateFontInfo Font = Text->GetFont();
		Font.Size = Size;
		Text->SetFont(Font);
	}
}

void ULDCompassWidget::NativeConstruct()
{
	Super::NativeConstruct();
	BuildFallbackIfNeeded();
	ApplyVisibility();

	// 10Hz 重复定时器（无常驻 Tick）：挂起/隐藏时拍内早退，
	// 世界暂停时随世界时间冻结。间隔改动在下次构造时生效。
	if (UWorld* World = GetWorld())
	{
		World->GetTimerManager().SetTimer(RefreshTimer, this,
			&ULDCompassWidget::HandleRefreshTimer,
			FMath::Max(RefreshIntervalSeconds, 0.05f), true);
	}
	RefreshNow(true); // 首帧就对齐朝向，不等第一拍
}

void ULDCompassWidget::NativeDestruct()
{
	if (UWorld* World = GetWorld())
	{
		World->GetTimerManager().ClearTimer(RefreshTimer);
	}
	Super::NativeDestruct();
}

void ULDCompassWidget::BuildFallbackIfNeeded()
{
	if (!WidgetTree) return;
	if (DirectionLabels.Num() > 0) return; // 重构造不重复建池

	// 根：绑了 CompassCanvas 用它；没绑且无根控件时 C++ 自建
	// CanvasPanel 根 + 半透明炭黑底。WBP 已有别的根时不抢，
	// 此时只剩 NativePaint 刻度/标记（方位字池无处落，见头文件）。
	if (!CompassCanvas && !WidgetTree->RootWidget)
	{
		CompassCanvas = WidgetTree->ConstructWidget<UCanvasPanel>(
			UCanvasPanel::StaticClass(), TEXT("CompassCanvas"));
		CompassCanvas->SetVisibility(ESlateVisibility::HitTestInvisible);
		WidgetTree->RootWidget = CompassCanvas;
	}
	if (!CompassCanvas) return;

	if (!CompassBorder)
	{
		CompassBorder = WidgetTree->ConstructWidget<UBorder>(
			UBorder::StaticClass(), TEXT("CompassBorder"));
		CompassBorder->SetBrushColor(CompassPanelColor);
		CompassBorder->SetVisibility(ESlateVisibility::HitTestInvisible);
		if (UCanvasPanelSlot* Slot = CompassCanvas->AddChildToCanvas(CompassBorder))
		{
			Slot->SetAnchors(FAnchors(0.f, 0.f, 1.f, 1.f));
			Slot->SetOffsets(FMargin(0.f));
			Slot->SetZOrder(0);
		}
	}

	// 方位字文本池：固定文案建一次，刷新只改位置/透明度/显隐。
	for (int32 Index = 0; Index < 8; ++Index)
	{
		const bool bCardinal = (Index % 2 == 0);
		UTextBlock* Label = WidgetTree->ConstructWidget<UTextBlock>(
			UTextBlock::StaticClass(),
			*FString::Printf(TEXT("DirectionLabel%d"), Index));
		Label->SetText(FText::FromString(DirectionNames[Index]));
		Label->SetJustification(ETextJustify::Center);
		Label->SetColorAndOpacity(FSlateColor(bCardinal
			? LDUIColors::PaperText : LDUIColors::MutedText));
		Label->SetVisibility(ESlateVisibility::HitTestInvisible);
		ApplyFontSize(Label, bCardinal ? CardinalFontSize : IntercardinalFontSize);
		if (UCanvasPanelSlot* Slot = CompassCanvas->AddChildToCanvas(Label))
		{
			Slot->SetAnchors(FAnchors(0.f, 0.f, 0.f, 0.f));
			Slot->SetAlignment(FVector2D(0.f, 0.f));
			Slot->SetPosition(FVector2D(-200.f, 0.f)); // 首拍 RefreshNow 落位前先藏条外
			Slot->SetSize(FVector2D(90.f, 32.f));
			Slot->SetZOrder(1);
		}
		DirectionLabels.Add(Label);
	}

	// 篝火距离文本（锈橙，压在标记上方，Z 高于方位字）。
	DistanceText = WidgetTree->ConstructWidget<UTextBlock>(
		UTextBlock::StaticClass(), TEXT("CampfireDistanceText"));
	DistanceText->SetJustification(ETextJustify::Center);
	DistanceText->SetColorAndOpacity(FSlateColor(LDUIColors::RustAccent));
	DistanceText->SetVisibility(ESlateVisibility::Collapsed);
	ApplyFontSize(DistanceText, DistanceFontSize);
	if (UCanvasPanelSlot* Slot = CompassCanvas->AddChildToCanvas(DistanceText))
	{
		Slot->SetAnchors(FAnchors(0.f, 0.f, 0.f, 0.f));
		Slot->SetAlignment(FVector2D(0.f, 0.f));
		Slot->SetSize(FVector2D(120.f, 24.f));
		Slot->SetZOrder(2);
	}
}

void ULDCompassWidget::SetCompassVisible(bool bInVisible)
{
	if (bUserVisible == bInVisible) return;
	bUserVisible = bInVisible;
	ApplyVisibility();
	if (IsCompassShowing())
	{
		RefreshNow(true); // 恢复显示立即对齐，不留旧朝向一帧
	}
}

void ULDCompassWidget::SetSuspended(bool bInSuspended)
{
	if (bSuspended == bInSuspended) return;
	bSuspended = bInSuspended;
	ApplyVisibility();
	if (IsCompassShowing())
	{
		RefreshNow(true);
	}
}

void ULDCompassWidget::ApplyVisibility()
{
	// 根 HitTestInvisible：整条不吃触摸；隐藏时 Collapsed 不占屏。
	SetVisibility(IsCompassShowing()
		? ESlateVisibility::HitTestInvisible
		: ESlateVisibility::Collapsed);
}

void ULDCompassWidget::RefreshCompass()
{
	RefreshNow(true);
}

void ULDCompassWidget::HandleRefreshTimer()
{
	if (!IsCompassShowing()) return; // 挂起/隐藏零开销
	RefreshNow(false);
}

void ULDCompassWidget::RefreshNow(bool bForce)
{
	UWorld* World = GetWorld();
	if (!World) return;

	// 朝向取 ControlRotation Yaw（视角朝向，不是 Pawn 身体
	// 朝向，站着转视角时指南针跟着转）；位置取 Pawn。
	APlayerController* PC = GetOwningPlayer();
	APawn* Pawn = PC ? PC->GetPawn() : nullptr;
	if (PC)
	{
		CachedYaw = PC->GetControlRotation().Yaw;
	}
	const bool bHasPlayer = (Pawn != nullptr);
	if (bHasPlayer)
	{
		CachedPlayerLocation = Pawn->GetActorLocation();
	}

	RefreshMarkerActorsIfDue(CachedPlayerLocation, bHasPlayer);

	// 篝火标记偏移/距离（只读弱指针缓存，不遍历全场）。
	bHasCampfireMarker = false;
	CachedCampfireDistanceMeters = -1.f;
	bCachedCampfireLit = false;
	if (bHasPlayer)
	{
		if (const ALDCampfire* Fire = CachedCampfire.Get())
		{
			if (!Fire->IsFell())
			{
				bHasCampfireMarker = true;
				bCachedCampfireLit = Fire->IsLit();
				CachedCampfireOffsetDegrees = WrapDeltaDegrees(
					BearingDegrees(CachedPlayerLocation, Fire->GetActorLocation())
					- CachedYaw);
				CachedCampfireDistanceMeters =
					FVector::Dist2D(CachedPlayerLocation, Fire->GetActorLocation())
					/ 100.f; // cm -> m
			}
		}
	}

	// 遗物包方向点：位置来自 1Hz 节流查询缓存（见
	// RefreshMarkerActorsIfDue），本拍只算方位偏移；方位超出
	// 可见跨度时钳到条端变暗（同篝火，一个点钳边足够定向，
	// 跑尸找包不能因背对就丢方向）。
	bHasDeathCacheMarker = bHasPlayer && bCachedDeathCacheValid;
	if (bHasDeathCacheMarker)
	{
		CachedDeathCacheOffsetDegrees = WrapDeltaDegrees(
			BearingDegrees(CachedPlayerLocation, CachedDeathCacheLocation)
			- CachedYaw);
	}

	// 据点小点：只标未清剿，状态每拍复查缓存弱指针（清完
	// 立刻消失，不等 1Hz 重查找）；超出可见跨度不入绘制缓存。
	CachedStrongholdDots.Reset();
	if (bHasPlayer && bShowStrongholdMarkers)
	{
		const float HalfSpan = VisibleSpanDegrees * 0.5f;
		for (const TWeakObjectPtr<ALDZoneStronghold>& Weak : CachedStrongholds)
		{
			const ALDZoneStronghold* Stronghold = Weak.Get();
			if (!Stronghold || !Stronghold->ShouldSpawnInfected()) continue;
			const float Offset = WrapDeltaDegrees(
				BearingDegrees(CachedPlayerLocation, Stronghold->GetActorLocation())
				- CachedYaw);
			if (FMath::Abs(Offset) <= HalfSpan)
			{
				FStrongholdDot Dot;
				Dot.OffsetDegrees = Offset;
				CachedStrongholdDots.Add(Dot);
			}
		}
	}

	// 脏检查：朝向动 <0.1°、篝火偏移/距离整数/点数/状态/条宽
	// 都没变则不重排文本不重绘（站着不动时 10Hz 拍近乎零开销；
	// 据点点位随朝向动，朝向阈值已覆盖其位移量级）。
	const float Width = GetCachedGeometry().GetLocalSize().X > 0.f
		? GetCachedGeometry().GetLocalSize().X : CompassWidth;
	const int32 DistanceMetersInt = CachedCampfireDistanceMeters >= 0.f
		? FMath::RoundToInt(CachedCampfireDistanceMeters) : -1;
	const bool bDirty = bForce
		|| FMath::Abs(WrapDeltaDegrees(CachedYaw - LastDrawnYaw)) > 0.1f
		|| bHasCampfireMarker != bLastDrawnHasCampfire
		|| bCachedCampfireLit != bLastDrawnCampfireLit
		|| (bHasCampfireMarker
			&& FMath::Abs(WrapDeltaDegrees(
				CachedCampfireOffsetDegrees - LastDrawnCampfireOffset)) > 0.1f)
		|| bHasDeathCacheMarker != bLastDrawnHasDeathCache
		|| (bHasDeathCacheMarker
			&& FMath::Abs(WrapDeltaDegrees(
				CachedDeathCacheOffsetDegrees - LastDrawnDeathCacheOffset)) > 0.1f)
		|| DistanceMetersInt != LastDrawnDistanceMeters
		|| CachedStrongholdDots.Num() != LastDrawnDotCount
		|| !FMath::IsNearlyEqual(Width, LastDrawnWidth, 1.f);
	if (!bDirty) return;

	LastDrawnYaw = CachedYaw;
	LastDrawnCampfireOffset = CachedCampfireOffsetDegrees;
	LastDrawnDistanceMeters = DistanceMetersInt;
	LastDrawnDotCount = CachedStrongholdDots.Num();
	bLastDrawnHasCampfire = bHasCampfireMarker;
	bLastDrawnCampfireLit = bCachedCampfireLit;
	LastDrawnDeathCacheOffset = CachedDeathCacheOffsetDegrees;
	bLastDrawnHasDeathCache = bHasDeathCacheMarker;
	LastDrawnWidth = Width;

	LayoutDirectionLabels(Width);
	LayoutDistanceText(Width);
	// 经 Slate 控件失效重绘（同小地图口径）
	if (TSharedPtr<SWidget> SlateWidget = GetCachedWidget())
	{
		SlateWidget->Invalidate(EInvalidateWidgetReason::Paint);
	}
}

void ULDCompassWidget::RefreshMarkerActorsIfDue(
	const FVector& PlayerLocation, bool bHasPlayer)
{
	UWorld* World = GetWorld();
	if (!World || !bHasPlayer) return; // 无玩家保留旧缓存等下一拍
	const double Now = World->GetTimeSeconds();
	// Now < 上次时间 = 世界重载/时间重置，直接查找不节流。
	if (LastMarkerRefreshTime >= 0.0 && Now >= LastMarkerRefreshTime
		&& Now - LastMarkerRefreshTime
			< (double)FMath::Max(MarkerRefreshIntervalSeconds, 0.5f))
	{
		return; // 节流：距上次查找不足间隔，不遍历全场
	}
	LastMarkerRefreshTime = Now;

	// 篝火：最近未陷落一座，点燃优先于熄灭（同类取近）。
	ALDCampfire* BestLit = nullptr;
	ALDCampfire* BestUnlit = nullptr;
	float BestLitDistSq = FLT_MAX;
	float BestUnlitDistSq = FLT_MAX;
	for (TActorIterator<ALDCampfire> It(World); It; ++It)
	{
		ALDCampfire* Fire = *It;
		if (!Fire || Fire->IsFell()) continue;
		const float DistSq = FVector::DistSquared2D(
			PlayerLocation, Fire->GetActorLocation());
		if (Fire->IsLit())
		{
			if (DistSq < BestLitDistSq) { BestLitDistSq = DistSq; BestLit = Fire; }
		}
		else if (DistSq < BestUnlitDistSq)
		{
			BestUnlitDistSq = DistSq;
			BestUnlit = Fire;
		}
	}
	CachedCampfire = BestLit ? BestLit : BestUnlit;

	// 据点：只缓存未清剿的（清剿判定与小地图同口径，覆盖
	// 读档已清与本轮清完）；关显示时不遍历，省一类查找。
	// 遗物包：静态标记口节流查询（本函数 1Hz 节流内），
	// 不遍历全场；无包清缓存、方向点随之消失。
	{
		FLDDeathCacheMarker CacheMarker;
		bCachedDeathCacheValid =
			ALDDeathCache::GetActiveMarkerInfo(PlayerLocation, CacheMarker)
			&& CacheMarker.bValid;
		if (bCachedDeathCacheValid)
		{
			CachedDeathCacheLocation = CacheMarker.Location;
		}
	}

	CachedStrongholds.Reset();
	if (bShowStrongholdMarkers)
	{
		for (TActorIterator<ALDZoneStronghold> It(World); It; ++It)
		{
			if (ALDZoneStronghold* Stronghold = *It)
			{
				if (Stronghold->ShouldSpawnInfected())
				{
					CachedStrongholds.Add(Stronghold);
				}
			}
		}
	}
}

void ULDCompassWidget::LayoutDirectionLabels(float Width)
{
	const float HalfSpan = VisibleSpanDegrees * 0.5f;
	const float PixelsPerDegree = Width / FMath::Max(VisibleSpanDegrees, 1.f);
	const float CenterX = Width * 0.5f;

	for (int32 Index = 0; Index < DirectionLabels.Num() && Index < 8; ++Index)
	{
		UTextBlock* Label = DirectionLabels[Index].Get();
		if (!Label) continue;
		const float Offset = WrapDeltaDegrees(Index * 45.f - CachedYaw);
		if (FMath::Abs(Offset) > HalfSpan)
		{
			Label->SetVisibility(ESlateVisibility::Collapsed);
			continue;
		}
		Label->SetVisibility(ESlateVisibility::HitTestInvisible);
		// 近条端 10° 内淡出，方位字不硬切进出。
		Label->SetRenderOpacity(FMath::Clamp(
			(HalfSpan - FMath::Abs(Offset)) / 10.f, 0.f, 1.f));
		if (UCanvasPanelSlot* Slot = Cast<UCanvasPanelSlot>(Label->Slot.Get()))
		{
			// 斜方位字号小一档，下沉 3 单位与正方位基线对齐。
			const float LabelY = (Index % 2 == 0) ? 0.f : 3.f;
			Slot->SetPosition(FVector2D(
				CenterX + Offset * PixelsPerDegree - 45.f, LabelY));
		}
	}
}

void ULDCompassWidget::LayoutDistanceText(float Width)
{
	if (!DistanceText) return;
	// >15m 才标距离，近了隐藏防刷屏（门槛可调）。
	if (!bHasCampfireMarker
		|| CachedCampfireDistanceMeters <= CampfireDistanceMinMeters)
	{
		DistanceText->SetVisibility(ESlateVisibility::Collapsed);
		return;
	}
	const float HalfSpan = VisibleSpanDegrees * 0.5f;
	const float PixelsPerDegree = Width / FMath::Max(VisibleSpanDegrees, 1.f);
	// 标记方位钳边时距离数字跟着钳到条内，不飘出条外。
	const float ClampedOffset = FMath::Clamp(
		CachedCampfireOffsetDegrees, -HalfSpan, HalfSpan);
	const float MarkerX = Width * 0.5f + ClampedOffset * PixelsPerDegree;

	DistanceText->SetText(FText::Format(
		NSLOCTEXT("LastDawnUI", "CompassCampfireDistance", "{0}m"),
		FText::AsNumber(FMath::RoundToInt(CachedCampfireDistanceMeters))));
	DistanceText->SetVisibility(ESlateVisibility::HitTestInvisible);
	if (UCanvasPanelSlot* Slot = Cast<UCanvasPanelSlot>(DistanceText->Slot.Get()))
	{
		Slot->SetPosition(FVector2D(
			FMath::Clamp(MarkerX - 60.f, 0.f, FMath::Max(Width - 120.f, 0.f)),
			10.f));
	}
}

int32 ULDCompassWidget::NativePaint(const FPaintArgs& Args,
	const FGeometry& AllottedGeometry, const FSlateRect& MyCullingRect,
	FSlateWindowElementList& OutDrawElements, int32 LayerId,
	const FWidgetStyle& InWidgetStyle, bool bParentEnabled) const
{
	const int32 MaxLayer = Super::NativePaint(Args, AllottedGeometry,
		MyCullingRect, OutDrawElements, LayerId, InWidgetStyle, bParentEnabled);

	const FVector2D Size = AllottedGeometry.GetLocalSize();
	if (Size.X <= 0.f || Size.Y <= 0.f) return MaxLayer;
	const float HalfSpan = VisibleSpanDegrees * 0.5f;
	const float PixelsPerDegree = Size.X / FMath::Max(VisibleSpanDegrees, 1.f);
	const float CenterX = Size.X * 0.5f;
	const float BottomY = Size.Y - 2.f;
	const FPaintGeometry PaintGeometry = AllottedGeometry.ToPaintGeometry();

	// 底边锈线（条的下边界，与天数文本分隔）。
	{
		const TArray<FVector2D> BottomLine = {
			FVector2D(0.f, Size.Y - 1.f), FVector2D(Size.X, Size.Y - 1.f) };
		FSlateDrawElement::MakeLines(OutDrawElements, MaxLayer + 1,
			PaintGeometry, BottomLine, ESlateDrawEffect::None,
			LDUIColors::RustBorder, true, 2.f);
	}

	// 方位刻度：每 15° 小刻度、45° 长刻度，随朝向滚动。
	// 从可见跨度左端外第一个 15° 整数方位起逐个画。
	const float FirstBearing = FMath::FloorToFloat(
		(CachedYaw - HalfSpan) / 15.f) * 15.f;
	for (float Bearing = FirstBearing;
		Bearing <= CachedYaw + HalfSpan + 0.01f; Bearing += 15.f)
	{
		const float Offset = Bearing - CachedYaw;
		const float X = CenterX + Offset * PixelsPerDegree;
		if (X < 0.f || X > Size.X) continue;
		const bool bMajor = (FMath::RoundToInt(Bearing / 15.f) % 3 == 0);
		const float TickHeight = bMajor ? 12.f : 7.f;
		FLinearColor TickColor = bMajor
			? LDUIColors::PaperText : LDUIColors::MutedText;
		// 近条端淡出，与方位字同口径不硬切。
		TickColor.A *= FMath::Clamp(
			(HalfSpan - FMath::Abs(Offset)) / 10.f, 0.f, 1.f);
		const TArray<FVector2D> Tick = {
			FVector2D(X, BottomY - TickHeight), FVector2D(X, BottomY) };
		FSlateDrawElement::MakeLines(OutDrawElements, MaxLayer + 1,
			PaintGeometry, Tick, ESlateDrawEffect::None,
			TickColor, true, bMajor ? 2.5f : 1.5f);
	}

	// 据点小点：锈红菱形落在刻度行（只读绘制缓存）。
	for (const FStrongholdDot& Dot : CachedStrongholdDots)
	{
		const float X = CenterX + Dot.OffsetDegrees * PixelsPerDegree;
		const FVector2D DotCenter(X, BottomY - 5.f);
		const float Half = 4.5f;
		const TArray<FVector2D> Diamond = {
			DotCenter + FVector2D(0.f, -Half), DotCenter + FVector2D(Half, 0.f),
			DotCenter + FVector2D(0.f, Half), DotCenter + FVector2D(-Half, 0.f),
			DotCenter + FVector2D(0.f, -Half)
		};
		FSlateDrawElement::MakeLines(OutDrawElements, MaxLayer + 2,
			PaintGeometry, Diamond, ESlateDrawEffect::None,
			StrongholdHostileColor, true, 2.f);
	}

	// 篝火标记：锈橙倒三角（点燃亮锈橙、熄灭灰黄），方位
	// 超出跨度钳到条端并变暗，转身方向始终可读。
	if (bHasCampfireMarker)
	{
		const bool bClamped =
			FMath::Abs(CachedCampfireOffsetDegrees) > HalfSpan;
		const float ClampedOffset = FMath::Clamp(
			CachedCampfireOffsetDegrees, -HalfSpan, HalfSpan);
		const float X = FMath::Clamp(
			CenterX + ClampedOffset * PixelsPerDegree, 10.f, Size.X - 10.f);
		FLinearColor MarkerColor = bCachedCampfireLit
			? LDUIColors::RustAccent : LDUIColors::MutedText;
		if (bClamped) MarkerColor.A *= 0.55f;
		const TArray<FVector2D> Triangle = {
			FVector2D(X - 8.f, BottomY - 16.f),
			FVector2D(X + 8.f, BottomY - 16.f),
			FVector2D(X, BottomY - 4.f),
			FVector2D(X - 8.f, BottomY - 16.f)
		};
		FSlateDrawElement::MakeLines(OutDrawElements, MaxLayer + 3,
			PaintGeometry, Triangle, ESlateDrawEffect::None,
			MarkerColor, true, 2.5f);
	}

	// 遗物包标记：暗橙菱形落在刻度行（与据点锈红小菱形同形
	// 不同色、略大一号；方位超出跨度钳到条端并变暗，同篝火）。
	if (bHasDeathCacheMarker)
	{
		const bool bClamped =
			FMath::Abs(CachedDeathCacheOffsetDegrees) > HalfSpan;
		const float ClampedOffset = FMath::Clamp(
			CachedDeathCacheOffsetDegrees, -HalfSpan, HalfSpan);
		const float X = FMath::Clamp(
			CenterX + ClampedOffset * PixelsPerDegree, 10.f, Size.X - 10.f);
		FLinearColor MarkerColor = DeathCacheColor;
		if (bClamped) MarkerColor.A *= 0.55f;
		const FVector2D DotCenter(X, BottomY - 7.f);
		const float Half = 6.5f;
		const TArray<FVector2D> Diamond = {
			DotCenter + FVector2D(0.f, -Half), DotCenter + FVector2D(Half, 0.f),
			DotCenter + FVector2D(0.f, Half), DotCenter + FVector2D(-Half, 0.f),
			DotCenter + FVector2D(0.f, -Half)
		};
		FSlateDrawElement::MakeLines(OutDrawElements, MaxLayer + 3,
			PaintGeometry, Diamond, ESlateDrawEffect::None,
			MarkerColor, true, 2.5f);
	}

	// 当前朝向准星：条底中央锈橙正三角（与篝火倒三角方向
	// 相反不混淆），恒在正中指示「正前方」。
	{
		const TArray<FVector2D> Caret = {
			FVector2D(CenterX, BottomY - 14.f),
			FVector2D(CenterX + 7.f, BottomY),
			FVector2D(CenterX - 7.f, BottomY),
			FVector2D(CenterX, BottomY - 14.f)
		};
		FSlateDrawElement::MakeLines(OutDrawElements, MaxLayer + 4,
			PaintGeometry, Caret, ESlateDrawEffect::None,
			LDUIColors::RustAccent, true, 2.5f);
	}

	return MaxLayer + 4;
}

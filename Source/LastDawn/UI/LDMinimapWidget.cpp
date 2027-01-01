#include "UI/LDMinimapWidget.h"
#include "Styling/SlateColor.h"
#include "Blueprint/WidgetTree.h"
#include "Components/Border.h"
#include "Components/TextBlock.h"
#include "Rendering/DrawElements.h"
#include "Widgets/SWidget.h" // SWidget::Invalidate + EInvalidateWidgetReason
#include "Engine/World.h"
#include "EngineUtils.h"
#include "World/LDCampfire.h"
#include "World/LDZoneStronghold.h"
#include "World/LDDeathCache.h" // 遗物包标记（GetActiveMarkerInfo 节流查询）
#include "World/LDFastTravelSign.h" // 已解锁路牌标记（注册表查询）
#include "World/LDWatchtower.h" // 瞭望塔/威胁点标记
#include "World/LDLootRefreshPoint.h" // 已发现搜刮刷新点标记（注册表查询）
#include "World/LDDistressSignal.h" // 无线电求救信号标记（静态查询口）
#include "World/LDHordeMigrationManager.h" // 尸潮迁徙标记（静态查询口）
#include "World/LDScarecrow.h" // 稻草人标记（GetHUDInfo 数据口）
#include "Systems/LDMapExplorationComponent.h" // 地图迷雾探索（标记过滤+迷雾遮罩）

namespace
{
	// 标记色（压饱和末世色，与 LDUICommon 同色系；只在本文件用，不扩公共色表）。
	// 篝火点燃：暖琥珀（安全区暖光锚点）；熄灭：灰烬灰；陷落：暗锈褐。
	const FLinearColor CampfireLitColor(0.780f, 0.480f, 0.200f, 1.0f);
	const FLinearColor CampfireUnlitColor(0.450f, 0.420f, 0.360f, 0.85f);
	const FLinearColor CampfireFellColor(0.350f, 0.200f, 0.160f, 0.90f);
	// 据点未清剿：锈红（危险）；已清剿：苔绿（与生存条体力色同族）。
	const FLinearColor StrongholdHostileColor(0.620f, 0.240f, 0.180f, 1.0f);
	const FLinearColor StrongholdClearedColor(0.420f, 0.520f, 0.300f, 1.0f);
	// 遗物包：暗橙（与包体标记杆小旗同色，暖色锚点找包用）。
	const FLinearColor DeathCacheColor(0.850f, 0.450f, 0.150f, 1.0f);
	// 已解锁路牌：赭黄（与路牌横板已解锁暖赭黄同族，图上略提亮）。
	const FLinearColor FastTravelSignColor(0.850f, 0.620f, 0.250f, 1.0f);
	// 瞭望塔：平静苔绿灰（与塔信号旗平静色同族）；警报锈红；
	// 停用/损坏死灰。威胁点锈红（与据点未清剿同色系、形状区分）。
	const FLinearColor WatchtowerCalmColor(0.450f, 0.520f, 0.380f, 1.0f);
	const FLinearColor WatchtowerAlertColor(0.680f, 0.220f, 0.140f, 1.0f);
	const FLinearColor WatchtowerDeadColor(0.380f, 0.360f, 0.330f, 0.85f);
	// 搜刮刷新点（补给箱形）：可搜刮亮显按档位分色——普通
	// 灰白（药柜灰白漆同族）、优质赭黄（与路牌同族、形状
	// 区分）、军用锈红（与据点未清剿同族、形状区分）；冷却
	// 中同色压暗（RGB×0.45、alpha 0.55）暗显，不消失——
	// 玩家靠暗标记规划明日路线，消失反而记不住点位。
	const FLinearColor LootCommonColor(0.780f, 0.760f, 0.700f, 1.0f);
	const FLinearColor LootQualityColor(0.800f, 0.580f, 0.220f, 1.0f);
	const FLinearColor LootMilitaryColor(0.660f, 0.260f, 0.180f, 1.0f);
	// 求救信号：信号橙（与信号点地面标记同色，唯一高饱和
	// 色专供限时事件辨识；同心菱形+中心点与遗物包暗橙
	// 菱形形状区分）。
	const FLinearColor DistressSignalColor(0.820f, 0.420f, 0.160f, 1.0f);
	// 尸潮迁徙：暗血红（比据点锈红更深更暗，方向箭头形状
	// 与求救信号橙菱形区分；整股移动的危险情报）。
	const FLinearColor HordeMigrationColor(0.560f, 0.120f, 0.100f, 1.0f);
	// 稻草人（十字假人形）：生效麦秸黄（与假人草帽/麦秸束
	// 同族）；被撕扯锈红（与瞭望塔警报同色系、靠十字人形+
	// 外环形状区分）；已撕烂/彻底损坏死灰（带叉）；停用暗
	// 灰蓝（完好但关了，不误报损坏）。
	const FLinearColor ScarecrowFunctioningColor(0.720f, 0.580f, 0.280f, 1.0f);
	const FLinearColor ScarecrowTearingColor(0.680f, 0.240f, 0.140f, 1.0f);
	const FLinearColor ScarecrowBrokenColor(0.400f, 0.370f, 0.330f, 0.90f);
	const FLinearColor ScarecrowDisabledColor(0.420f, 0.460f, 0.500f, 0.85f);
	// 迷雾遮罩（大地图）：未探索压暗成近黑灰烬色、已探索亮显
	// 为暖灰纸色（压饱和末世色；已探索只提亮底色不抢标记色）。
	const FLinearColor FogUnexploredColor(0.050f, 0.045f, 0.040f, 0.88f);
	const FLinearColor FogExploredColor(0.230f, 0.200f, 0.150f, 0.55f);
	FLinearColor LootMarkerColor(int32 Tier, bool bHasLoot)
	{
		FLinearColor Color = (Tier >= 2) ? LootMilitaryColor
			: (Tier == 1) ? LootQualityColor : LootCommonColor;
		if (!bHasLoot)
		{
			Color.R *= 0.45f; Color.G *= 0.45f; Color.B *= 0.45f;
			Color.A = 0.55f;
		}
		return Color;
	}

	// 以 Center 为心、Half 为半边长的菱形/方框闭合线圈。
	TArray<FVector2D> DiamondPoints(const FVector2D& Center, float Half)
	{
		return {
			Center + FVector2D(0.f, -Half), Center + FVector2D(Half, 0.f),
			Center + FVector2D(0.f, Half), Center + FVector2D(-Half, 0.f),
			Center + FVector2D(0.f, -Half)
		};
	}
	TArray<FVector2D> SquarePoints(const FVector2D& Center, float Half)
	{
		return {
			Center + FVector2D(-Half, -Half), Center + FVector2D(Half, -Half),
			Center + FVector2D(Half, Half), Center + FVector2D(-Half, Half),
			Center + FVector2D(-Half, -Half)
		};
	}
}

void ULDMinimapWidget::NativeConstruct()
{
	Super::NativeConstruct();
	SetVisibility(ESlateVisibility::HitTestInvisible);

	if (!FrameBorder && WidgetTree && !WidgetTree->RootWidget)
	{
		// C++ 兜底：半透明炭黑底（脏污圆框/箭头在 NativePaint 画）。
		FrameBorder = WidgetTree->ConstructWidget<UBorder>(UBorder::StaticClass(), TEXT("FrameBorder"));
		FrameBorder->SetBrushColor(LDUIColors::PanelDark);
		WidgetTree->RootWidget = FrameBorder;
	}
	if (CompassText)
	{
		CompassText->SetColorAndOpacity(FSlateColor(LDUIColors::PaperText));
	}
}

void ULDMinimapWidget::BindExplorationComponent(
	ULDMapExplorationComponent* InExploration)
{
	if (BoundExploration.Get() == InExploration)
	{
		return;
	}
	BoundExploration = InExploration;
	CachedExplorationVersion = -1; // 首拍必刷（过滤/迷雾立即生效）
	LastMarkerRefreshTime = -1.0;  // 绕过节流，下一拍 SetPlayerPose 即刷
	if (TSharedPtr<SWidget> SlateWidget = GetCachedWidget()) { SlateWidget->Invalidate(EInvalidateWidgetReason::Paint); }
}

FVector2D ULDMinimapWidget::WorldToMapUV(const FVector& WorldLocation) const
{
	const float U = (MapExtent.Y > 0.f)
		? 0.5f + (WorldLocation.Y - MapCenter.Y) / (2.f * MapExtent.Y) : 0.5f;
	const float V = (MapExtent.X > 0.f)
		? 0.5f - (WorldLocation.X - MapCenter.X) / (2.f * MapExtent.X) : 0.5f;
	return FVector2D(FMath::Clamp(U, 0.f, 1.f), FMath::Clamp(V, 0.f, 1.f));
}

FText ULDMinimapWidget::GetCompassText() const
{
	static const TCHAR* Names[8] = {
		TEXT("北"), TEXT("东北"), TEXT("东"), TEXT("东南"),
		TEXT("南"), TEXT("西南"), TEXT("西"), TEXT("西北")
	};
	// UE Yaw：0=世界+X(北)，顺时针为正（俯视）。
	float Yaw = FMath::Fmod(CachedYaw == FLT_MAX ? 0.f : CachedYaw, 360.f);
	if (Yaw < 0.f) Yaw += 360.f;
	const int32 Index = FMath::RoundToInt(Yaw / 45.f) % 8;
	return FText::FromString(Names[Index]);
}

void ULDMinimapWidget::SetPlayerPose(const FVector& WorldLocation, float YawDegrees)
{
	// 标记低频刷新（≤2Hz，内部节流）：放在位姿脏检查之前，站着不动
	// 时篝火熄灭/据点清完也能反映；缓存没变不触发重绘。
	const bool bMarkersChanged = RefreshMarkersIfDue();

	const bool bMoved = FVector::DistSquared2D(WorldLocation, CachedLocation) > FMath::Square(50.f);
	float YawDelta = FMath::Abs(FMath::FindDeltaAngleDegrees(YawDegrees, CachedYaw));
	const bool bTurned = (CachedYaw == FLT_MAX) || YawDelta > 0.5f;
	if (!bMoved && !bTurned)
	{
		if (bMarkersChanged)
		{
			// 经 Slate 控件失效重绘：UWidget::Invalidate 签名把握低，SWidget::Invalidate 为标准 API
			if (TSharedPtr<SWidget> SlateWidget = GetCachedWidget()) { SlateWidget->Invalidate(EInvalidateWidgetReason::Paint); }
		}
		return; // 脏刷新：站着不动不重绘小地图（标记变化除外）
	}
	CachedLocation = WorldLocation;
	CachedYaw = YawDegrees;

	if (CompassText)
	{
		float Yaw = FMath::Fmod(YawDegrees, 360.f);
		if (Yaw < 0.f) Yaw += 360.f;
		const int32 Index = FMath::RoundToInt(Yaw / 45.f) % 8;
		if (Index != CachedCompassIndex)
		{
			CachedCompassIndex = Index;
			CompassText->SetText(GetCompassText());
		}
	}
	// 经 Slate 控件失效重绘（同上）
	if (TSharedPtr<SWidget> SlateWidget = GetCachedWidget()) { SlateWidget->Invalidate(EInvalidateWidgetReason::Paint); }
}

bool ULDMinimapWidget::RefreshMarkersIfDue()
{
	UWorld* World = GetWorld();
	if (!World)
	{
		return false;
	}
	const double Now = World->GetTimeSeconds();
	// Now < 上次时间 = 世界重载/时间重置，直接刷新不节流。
	if (LastMarkerRefreshTime >= 0.0 && Now >= LastMarkerRefreshTime
		&& Now - LastMarkerRefreshTime < (double)FMath::Max(MarkerRefreshInterval, 0.5f))
	{
		return false; // 节流：距上次遍历不足 0.5s，不遍历全场
	}
	LastMarkerRefreshTime = Now;

	TArray<FMarker> NewMarkers;
	// 只遍历两类标记 Actor（篝火通常 1 座、据点七区各一），2Hz 下
	// 开销可忽略；不做每帧全场遍历（手机架构口径）。
	for (TActorIterator<ALDCampfire> It(World); It; ++It)
	{
		if (const ALDCampfire* Fire = *It)
		{
			FMarker Marker;
			Marker.WorldLocation = Fire->GetActorLocation();
			Marker.Kind = EMarkerKind::Campfire;
			Marker.bActive = Fire->IsLit();
			Marker.bFell = Fire->IsFell();
			NewMarkers.Add(Marker);
		}
	}
	for (TActorIterator<ALDZoneStronghold> It(World); It; ++It)
	{
		if (const ALDZoneStronghold* Stronghold = *It)
		{
			FMarker Marker;
			Marker.WorldLocation = Stronghold->GetActorLocation();
			Marker.Kind = EMarkerKind::Stronghold;
			// !ShouldSpawnInfected() 同时覆盖「读档已清剿」与「本轮
			// 清完已上报」；未清剿（含空据点未封口）一律锈红。
			Marker.bActive = !Stronghold->ShouldSpawnInfected();
			NewMarkers.Add(Marker);
		}
	}

	// 遗物包（同时最多 1 个）：走静态标记口节流查询（本函数
	// 已 ≤2Hz 节流），不遍历全场；无包不画。查询点用缓存玩家
	// 位置（未喂位姿时用原点，标记位置本身与查询点无关）。
	{
		FLDDeathCacheMarker CacheMarker;
		const FVector From = (CachedLocation.X == FLT_MAX)
			? FVector::ZeroVector : CachedLocation;
		if (ALDDeathCache::GetActiveMarkerInfo(From, CacheMarker)
			&& CacheMarker.bValid)
		{
			FMarker Marker;
			Marker.WorldLocation = CacheMarker.Location;
			Marker.Kind = EMarkerKind::DeathCache;
			Marker.bActive = true;
			NewMarkers.Add(Marker);
		}
	}

	// 已解锁快速旅行路牌（八牌封顶）：走路牌静态注册表，不
	// 遍历全场；未解锁不入缓存、不画（不剧透区位，与旅行
	// 面板未解锁遮名同口径）。解锁后 ≤0.5s 随本节流刷新出现。
	for (const ALDFastTravelSign* Sign : ALDFastTravelSign::GetAllSigns())
	{
		if (Sign && Sign->IsUnlocked())
		{
			FMarker Marker;
			Marker.WorldLocation = Sign->GetActorLocation();
			Marker.Kind = EMarkerKind::FastTravelSign;
			Marker.bActive = true;
			NewMarkers.Add(Marker);
		}
	}

	// 瞭望塔（自建+预置，个位数）：本函数已 ≤2Hz 节流，遍历
	// 塔本体读警报/开关/损坏状态；警报中另加最近威胁点标记
	// （落点随塔 1Hz 扫描更新，威胁清零下一拍自动撤点）。
	// 不新增定时器、不进 NativePaint 遍历（守现有口径）。
	for (TActorIterator<ALDWatchtower> It(World); It; ++It)
	{
		if (const ALDWatchtower* Tower = *It)
		{
			FMarker Marker;
			Marker.WorldLocation = Tower->GetActorLocation();
			Marker.Kind = EMarkerKind::Watchtower;
			Marker.bActive = Tower->IsAlertActive();
			Marker.bFell = !Tower->IsEnabled() || Tower->IsBroken();
			NewMarkers.Add(Marker);
			if (Tower->IsAlertActive() && Tower->GetThreatCount() > 0)
			{
				FMarker Threat;
				Threat.WorldLocation = Tower->GetNearestThreatLocation();
				Threat.Kind = EMarkerKind::WatchtowerThreat;
				Threat.bActive = true;
				Threat.ThreatCount = Tower->GetThreatCount();
				NewMarkers.Add(Threat);
			}
		}
	}

	// 已发现搜刮刷新点（关卡预置 6 点，注册表查询不遍历
	// 全场）：未发现不入缓存不画（不剧透，同未解锁路牌）。
	// 发现判定顺带在本节流刷新做：玩家位姿已知且走近点位
	// DiscoveryRadiusCm（默认 60m）内即 MarkDiscovered
	// （标脏+广播只在首次），无 Tick/新定时器；位姿未知
	// （首拍未喂）只画存档已恢复的已发现点。已发现点刷新
	// 前先 RefreshIfDue：黎明 AdvanceAllToDay 已接时为
	// 无操作，未接/睡眠跳时也能让标记到期转亮不滞后。
	// 上限 MaxLootMarkers 封顶防刷屏，超限按距玩家近保留。
	if (MaxLootMarkers > 0)
	{
		const bool bPoseKnown = CachedLocation.X != FLT_MAX;
		struct FLootCandidate { ALDLootRefreshPoint* Point = nullptr; float DistSq = FLT_MAX; };
		TArray<FLootCandidate> Candidates;
		for (ALDLootRefreshPoint* Point : ALDLootRefreshPoint::GetAllPoints())
		{
			if (!Point)
			{
				continue;
			}
			float DistSq = FLT_MAX;
			if (bPoseKnown)
			{
				DistSq = FVector::DistSquared2D(CachedLocation,
					Point->GetActorLocation());
				if (!Point->IsDiscovered()
					&& DistSq <= FMath::Square(Point->DiscoveryRadiusCm))
				{
					Point->MarkDiscovered();
				}
			}
			if (Point->IsDiscovered())
			{
				Point->RefreshIfDue();
				FLootCandidate Candidate;
				Candidate.Point = Point;
				Candidate.DistSq = DistSq;
				Candidates.Add(Candidate);
			}
		}
		if (Candidates.Num() > MaxLootMarkers)
		{
			Candidates.Sort([](const FLootCandidate& A, const FLootCandidate& B)
			{
				return A.DistSq < B.DistSq;
			});
			Candidates.SetNum(MaxLootMarkers);
		}
		for (const FLootCandidate& Candidate : Candidates)
		{
			FMarker Marker;
			Marker.WorldLocation = Candidate.Point->GetActorLocation();
			Marker.Kind = EMarkerKind::LootRefresh;
			Marker.bActive = Candidate.Point->HasLoot();
			Marker.LootTier = (int32)Candidate.Point->Tier;
			NewMarkers.Add(Marker);
		}
	}

	// 无线电求救信号（同时最多 1 个）：走静态查询口（同
	// 遗物包口径），本函数已 ≤2Hz 节流，不遍历全场、不新增
	// 定时器。发现即上图（信号是广播的）；事件结束查询返回
	// false，标记下一拍自动消失。
	{
		FVector SignalLocation;
		FName SignalZoneId;
		if (ALDDistressSignal::GetActiveSignalInfo(SignalLocation, SignalZoneId))
		{
			FMarker Marker;
			Marker.WorldLocation = SignalLocation;
			Marker.Kind = EMarkerKind::DistressSignal;
			Marker.bActive = true;
			NewMarkers.Add(Marker);
		}
	}

	// 尸潮迁徙（同时最多 1 股）：走静态查询口（同求救口径），
	// 本函数已 ≤2Hz 节流。预警期标入口点、穿行期标存活质心，
	// 行进方向存 HeadingWorld 供绘制箭头；事件结束查询返回
	// false，标记下一拍自动消失。广播情报豁免迷雾过滤（同
	// 求救信号，见下方过滤 switch 默认分支）。
	{
		FVector HordeLocation;
		FVector HordeHeading;
		int32 HordeAliveCount = 0;
		if (ALDHordeMigrationManager::GetActiveMigrationInfo(
				HordeLocation, HordeHeading, HordeAliveCount))
		{
			FMarker Marker;
			Marker.WorldLocation = HordeLocation;
			Marker.Kind = EMarkerKind::HordeMigration;
			Marker.bActive = true;
			Marker.HeadingWorld = HordeHeading;
			Marker.ThreatCount = HordeAliveCount;
			NewMarkers.Add(Marker);
		}
	}

	// 稻草人（自建+营地预置，个位数）：本函数已 ≤2Hz 节流，
	// 遍历本体读 GetHUDInfo 数据口（状态/耐久%/撕扯数）。
	// 耐久百分比入缓存前量化到三段档位边界（>66=100 /
	// >33=66 / >0=33 / 0=0）：撕扯掉耐久时百分比逐点变，
	// 不量化会让标记缓存每拍不等、小地图每 0.5s 无谓重绘；
	// 精确百分比看 HUD 状态小字，图上只认档位刻度。
	for (TActorIterator<ALDScarecrow> It(World); It; ++It)
	{
		if (const ALDScarecrow* Scarecrow = *It)
		{
			const FLDScarecrowHUDInfo Info = Scarecrow->GetHUDInfo();
			FMarker Marker;
			Marker.WorldLocation = Scarecrow->GetActorLocation();
			Marker.Kind = EMarkerKind::Scarecrow;
			Marker.ScarecrowState = (int32)Info.State;
			Marker.ThreatCount = Info.TearingCount;
			Marker.DurabilityPercent = Info.DurabilityPercent > 66 ? 100
				: Info.DurabilityPercent > 33 ? 66
				: Info.DurabilityPercent > 0 ? 33 : 0;
			NewMarkers.Add(Marker);
		}
	}

	// 地图迷雾过滤（绑了探索组件才生效）：结构类标记只留已
	// 探索格内的，未探索区的据点/篝火/路牌/瞭望塔/稻草人不剧透
	// （路牌本就只画已解锁、解锁即到访过，过滤为双保险）。
	// 豁免（已知情报，藏了反而坑玩家）：已发现搜刮点——其
	// 发现判定（60m）是唯一口径、本处不双写状态，且发现
	// 半径大于点亮半径，按格过滤会把刚发现的点藏掉；遗物包
	// ——自己的尸体必须能找回；求救信号——电台广播的位置；
	// 瞭望塔威胁点——自家塔的实时警报情报；尸潮迁徙——
	// 电台广播的整股动向。
	if (const ULDMapExplorationComponent* Exploration = BoundExploration.Get())
	{
		NewMarkers.RemoveAll([Exploration](const FMarker& Marker)
		{
			switch (Marker.Kind)
			{
			case EMarkerKind::Campfire:
			case EMarkerKind::Stronghold:
			case EMarkerKind::FastTravelSign:
			case EMarkerKind::Watchtower:
			case EMarkerKind::Scarecrow:
				return !Exploration->IsExploredAtLocation(Marker.WorldLocation);
			default:
				return false;
			}
		});
	}

	// 顺序由迭代器决定、可能逐拍微变：按种类+坐标排序后比对，
	// 避免顺序抖动导致无谓重绘。
	auto MarkerLess = [](const FMarker& A, const FMarker& B)
	{
		if (A.Kind != B.Kind) return A.Kind < B.Kind;
		if (!FMath::IsNearlyEqual(A.WorldLocation.X, B.WorldLocation.X, 1.f))
			return A.WorldLocation.X < B.WorldLocation.X;
		return A.WorldLocation.Y < B.WorldLocation.Y;
	};
	NewMarkers.Sort(MarkerLess);

	// 探索版本号脏检查：点亮新格即使标记集没变（迷雾遮罩
	// 变了/过滤结果恰好相同）也要重绘一拍。
	bool bExplorationChanged = false;
	if (const ULDMapExplorationComponent* Exploration = BoundExploration.Get())
	{
		bExplorationChanged =
			Exploration->GetExplorationVersion() != CachedExplorationVersion;
		CachedExplorationVersion = Exploration->GetExplorationVersion();
	}
	if (NewMarkers == CachedMarkers)
	{
		return bExplorationChanged;
	}
	CachedMarkers = MoveTemp(NewMarkers);
	return true;
}

void ULDMinimapWidget::RefreshMarkers()
{
	LastMarkerRefreshTime = -1.0; // 绕过节流立即刷一拍
	if (RefreshMarkersIfDue())
	{
		// 经 Slate 控件失效重绘（同上）
	if (TSharedPtr<SWidget> SlateWidget = GetCachedWidget()) { SlateWidget->Invalidate(EInvalidateWidgetReason::Paint); }
	}
}

FVector2D ULDMinimapWidget::WorldToMapPoint(const FVector& WorldLocation,
	const FVector2D& Size) const
{
	// 与 WorldToMapUV 同映射但不钳制：图外点保留真实方向，
	// 由 NativePaint 沿方向钳到圆框边缘。
	const float U = (MapExtent.Y > 0.f)
		? 0.5f + (WorldLocation.Y - MapCenter.Y) / (2.f * MapExtent.Y) : 0.5f;
	const float V = (MapExtent.X > 0.f)
		? 0.5f - (WorldLocation.X - MapCenter.X) / (2.f * MapExtent.X) : 0.5f;
	FVector2D Point(U * Size.X, V * Size.Y);

	if (Mode == ELDMinimapMode::RotateWithPlayer && CachedYaw != FLT_MAX)
	{
		// 绕图心旋转 -Yaw（屏幕坐标 y 向下，与北向标记同口径：
		// 朝东时世界北方的点落到左侧）。
		const FVector2D Center = Size * 0.5f;
		const float Rad = FMath::DegreesToRadians(-CachedYaw);
		const float Cos = FMath::Cos(Rad);
		const float Sin = FMath::Sin(Rad);
		const FVector2D Rel = Point - Center;
		Point = Center + FVector2D(Rel.X * Cos - Rel.Y * Sin,
			Rel.X * Sin + Rel.Y * Cos);
	}
	return Point;
}

int32 ULDMinimapWidget::NativePaint(const FPaintArgs& Args, const FGeometry& AllottedGeometry,
	const FSlateRect& MyCullingRect, FSlateWindowElementList& OutDrawElements,
	int32 LayerId, const FWidgetStyle& InWidgetStyle, bool bParentEnabled) const
{
	const int32 MaxLayer = Super::NativePaint(Args, AllottedGeometry, MyCullingRect,
		OutDrawElements, LayerId, InWidgetStyle, bParentEnabled);

	const FVector2D Size = AllottedGeometry.GetLocalSize();
	const FVector2D Center = Size * 0.5f;
	const float Radius = FMath::Min(Size.X, Size.Y) * 0.5f - 4.f;
	if (Radius <= 0.f) return MaxLayer;

	// 迷雾遮罩（仅大地图内嵌实例 bShowExplorationFog 开且绑了
	// 探索组件）：逐格粗线填充——未探索压暗、已探索亮显，格间
	// 留细缝呈手绘网格感。只读组件位图（144 格），不遍历全场；
	// 与标记同一 WorldToMapPoint 映射（RotateWithPlayer 同步
	// 旋转）。探索边界外不画（大地图 MapExtent 与探索边界
	// 对齐，见 LDWorldMapWidget；小地图不开本层）。
	if (bShowExplorationFog)
	{
		if (const ULDMapExplorationComponent* Exploration = BoundExploration.Get())
		{
			const float Half = ULDMapExplorationComponent::BoundsHalfCm;
			const float Cell = ULDMapExplorationComponent::CellSizeCm;
			for (int32 Row = 0; Row < ULDMapExplorationComponent::GridRows; ++Row)
			{
				for (int32 Col = 0; Col < ULDMapExplorationComponent::GridCols; ++Col)
				{
					const float X0 = -Half + Col * Cell;
					const float Y0 = -Half + Row * Cell;
					// 格两条 Y 边（东/西边）的中点连线作填充段，
					// 线宽取格高像素的 0.96（留网格细缝）。
					const FVector2D WestMid = (WorldToMapPoint(
						FVector(X0, Y0, 0.f), Size) + WorldToMapPoint(
						FVector(X0 + Cell, Y0, 0.f), Size)) * 0.5f;
					const FVector2D EastMid = (WorldToMapPoint(
						FVector(X0, Y0 + Cell, 0.f), Size) + WorldToMapPoint(
						FVector(X0 + Cell, Y0 + Cell, 0.f), Size)) * 0.5f;
					const float CellHeightPx = (WorldToMapPoint(
						FVector(X0 + Cell, Y0, 0.f), Size) - WorldToMapPoint(
						FVector(X0, Y0, 0.f), Size)).Size();
					if (CellHeightPx <= 1.f)
					{
						continue;
					}
					const TArray<FVector2D> Fill = { WestMid, EastMid };
					FSlateDrawElement::MakeLines(OutDrawElements, MaxLayer + 1,
						AllottedGeometry.ToPaintGeometry(), Fill,
						ESlateDrawEffect::None,
						Exploration->IsCellExplored(Col, Row)
							? FogExploredColor : FogUnexploredColor,
						true, CellHeightPx * 0.96f);
				}
			}
		}
	}

	// 脏污锈边圆框（占位；正式版换烘焙地图贴图+边框图）
	TArray<FVector2D> Circle;
	const int32 Segments = 48;
	Circle.Reserve(Segments + 1);
	for (int32 i = 0; i <= Segments; ++i)
	{
		const float A = (float)i / (float)Segments * 2.f * PI;
		Circle.Add(Center + FVector2D(FMath::Cos(A), FMath::Sin(A)) * Radius);
	}
	FSlateDrawElement::MakeLines(OutDrawElements, MaxLayer + 1,
		AllottedGeometry.ToPaintGeometry(), Circle,
		ESlateDrawEffect::None, LDUIColors::RustBorder, true, 3.f);

	// 北向标记（NorthUp 时恒在上；RotateWithPlayer 时随朝向反转）
	const float NorthAngleDeg = (Mode == ELDMinimapMode::RotateWithPlayer && CachedYaw != FLT_MAX)
		? -CachedYaw : 0.f;
	const float NorthRad = FMath::DegreesToRadians(NorthAngleDeg - 90.f);
	const FVector2D NorthPos = Center + FVector2D(FMath::Cos(NorthRad), FMath::Sin(NorthRad)) * (Radius - 14.f);
	TArray<FVector2D> NorthTick = {
		NorthPos + FVector2D(0.f, -8.f), NorthPos + FVector2D(6.f, 6.f),
		NorthPos + FVector2D(-6.f, 6.f), NorthPos + FVector2D(0.f, -8.f)
	};
	FSlateDrawElement::MakeLines(OutDrawElements, MaxLayer + 1,
		AllottedGeometry.ToPaintGeometry(), NorthTick,
		ESlateDrawEffect::None, LDUIColors::AshYellow, true, 2.5f);

	// 真实标记层（只读 ≤2Hz 缓存，不遍历全场）：篝火菱形、据点方框。
	// 图外标记沿方向钳到圆框内边缘并缩小一号，保留方位提示。
	for (const FMarker& Marker : CachedMarkers)
	{
		FVector2D Pos = WorldToMapPoint(Marker.WorldLocation, Size);
		const FVector2D Rel = Pos - Center;
		const float Dist = Rel.Size();
		const float MaxDist = Radius - 12.f;
		const bool bOnRim = Dist > MaxDist && Dist > KINDA_SMALL_NUMBER;
		if (bOnRim)
		{
			Pos = Center + Rel * (MaxDist / Dist);
		}
		const float Half = bOnRim ? 6.f : 9.f;

		if (Marker.Kind == EMarkerKind::Campfire)
		{
			const FLinearColor Color = Marker.bFell ? CampfireFellColor
				: (Marker.bActive ? CampfireLitColor : CampfireUnlitColor);
			FSlateDrawElement::MakeLines(OutDrawElements, MaxLayer + 2,
				AllottedGeometry.ToPaintGeometry(), DiamondPoints(Pos, Half),
				ESlateDrawEffect::None, Color, true, 2.5f);
			if (Marker.bActive && !Marker.bFell)
			{
				// 点燃：内芯小菱形（火苗），与熄灭的空心菱形区分。
				FSlateDrawElement::MakeLines(OutDrawElements, MaxLayer + 2,
					AllottedGeometry.ToPaintGeometry(),
					DiamondPoints(Pos, Half * 0.45f),
					ESlateDrawEffect::None, Color, true, 2.f);
			}
		}
		else if (Marker.Kind == EMarkerKind::DeathCache)
		{
			// 遗物包：暗橙菱形+内芯小菱形（与篝火同形不同色，
			// 形状+颜色双区分；图外钳边缩小同其他标记）。
			FSlateDrawElement::MakeLines(OutDrawElements, MaxLayer + 2,
				AllottedGeometry.ToPaintGeometry(), DiamondPoints(Pos, Half),
				ESlateDrawEffect::None, DeathCacheColor, true, 3.f);
			FSlateDrawElement::MakeLines(OutDrawElements, MaxLayer + 2,
				AllottedGeometry.ToPaintGeometry(),
				DiamondPoints(Pos, Half * 0.45f),
				ESlateDrawEffect::None, DeathCacheColor, true, 2.5f);
		}
		else if (Marker.Kind == EMarkerKind::FastTravelSign)
		{
			// 已解锁路牌：赭黄路牌形（上横板+下立杆，形状与
			// 菱形/方框都不同，不只靠颜色区分）。
			const TArray<FVector2D> Board = {
				Pos + FVector2D(-Half, -Half),
				Pos + FVector2D(Half, -Half),
				Pos + FVector2D(Half, -Half * 0.15f),
				Pos + FVector2D(-Half, -Half * 0.15f),
				Pos + FVector2D(-Half, -Half)
			};
			FSlateDrawElement::MakeLines(OutDrawElements, MaxLayer + 2,
				AllottedGeometry.ToPaintGeometry(), Board,
				ESlateDrawEffect::None, FastTravelSignColor, true, 2.5f);
			const TArray<FVector2D> Post = {
				Pos + FVector2D(0.f, -Half * 0.15f),
				Pos + FVector2D(0.f, Half)
			};
			FSlateDrawElement::MakeLines(OutDrawElements, MaxLayer + 2,
				AllottedGeometry.ToPaintGeometry(), Post,
				ESlateDrawEffect::None, FastTravelSignColor, true, 2.5f);
		}
		else if (Marker.Kind == EMarkerKind::Watchtower)
		{
			// 瞭望塔：小塔形（斜顶+平台横杆+双腿，形状与菱形/
			// 方框/路牌都不同）；警报锈红、平静苔绿灰、停用/
			// 损坏死灰（bFell 优先，停用塔不误报警报色）。
			const FLinearColor Color = Marker.bFell ? WatchtowerDeadColor
				: (Marker.bActive ? WatchtowerAlertColor : WatchtowerCalmColor);
			const TArray<FVector2D> Roof = {
				Pos + FVector2D(-Half, -Half * 0.35f),
				Pos + FVector2D(0.f, -Half),
				Pos + FVector2D(Half, -Half * 0.35f)
			};
			FSlateDrawElement::MakeLines(OutDrawElements, MaxLayer + 2,
				AllottedGeometry.ToPaintGeometry(), Roof,
				ESlateDrawEffect::None, Color, true, 2.5f);
			const TArray<FVector2D> Platform = {
				Pos + FVector2D(-Half * 0.8f, -Half * 0.1f),
				Pos + FVector2D(Half * 0.8f, -Half * 0.1f)
			};
			FSlateDrawElement::MakeLines(OutDrawElements, MaxLayer + 2,
				AllottedGeometry.ToPaintGeometry(), Platform,
				ESlateDrawEffect::None, Color, true, 2.5f);
			const TArray<FVector2D> LegL = {
				Pos + FVector2D(-Half * 0.55f, -Half * 0.1f),
				Pos + FVector2D(-Half * 0.8f, Half)
			};
			const TArray<FVector2D> LegR = {
				Pos + FVector2D(Half * 0.55f, -Half * 0.1f),
				Pos + FVector2D(Half * 0.8f, Half)
			};
			FSlateDrawElement::MakeLines(OutDrawElements, MaxLayer + 2,
				AllottedGeometry.ToPaintGeometry(), LegL,
				ESlateDrawEffect::None, Color, true, 2.5f);
			FSlateDrawElement::MakeLines(OutDrawElements, MaxLayer + 2,
				AllottedGeometry.ToPaintGeometry(), LegR,
				ESlateDrawEffect::None, Color, true, 2.5f);
		}
		else if (Marker.Kind == EMarkerKind::WatchtowerThreat)
		{
			// 威胁点：锈红菱形+叉（最近威胁落点；数量不画线描
			// 数字，靠 Toast/塔提示，见 FMarker.ThreatCount）。
			FSlateDrawElement::MakeLines(OutDrawElements, MaxLayer + 2,
				AllottedGeometry.ToPaintGeometry(), DiamondPoints(Pos, Half),
				ESlateDrawEffect::None, WatchtowerAlertColor, true, 3.f);
			const float In = Half * 0.5f;
			const TArray<FVector2D> CrossA = {
				Pos + FVector2D(-In, -In), Pos + FVector2D(In, In) };
			const TArray<FVector2D> CrossB = {
				Pos + FVector2D(In, -In), Pos + FVector2D(-In, In) };
			FSlateDrawElement::MakeLines(OutDrawElements, MaxLayer + 2,
				AllottedGeometry.ToPaintGeometry(), CrossA,
				ESlateDrawEffect::None, WatchtowerAlertColor, true, 2.5f);
			FSlateDrawElement::MakeLines(OutDrawElements, MaxLayer + 2,
				AllottedGeometry.ToPaintGeometry(), CrossB,
				ESlateDrawEffect::None, WatchtowerAlertColor, true, 2.5f);
		}
		else if (Marker.Kind == EMarkerKind::LootRefresh)
		{
			// 搜刮点：补给箱形（箱体方框+箱盖横线，与据点
			// 方框带叉/勾、路牌形都不同）；可搜刮亮显+内芯
			// 小方框，冷却中压暗空心（颜色见 LootMarkerColor）。
			const FLinearColor Color = LootMarkerColor(Marker.LootTier,
				Marker.bActive);
			const float BoxHalf = Half * 0.85f;
			FSlateDrawElement::MakeLines(OutDrawElements, MaxLayer + 2,
				AllottedGeometry.ToPaintGeometry(), SquarePoints(Pos, BoxHalf),
				ESlateDrawEffect::None, Color, true, 2.5f);
			const TArray<FVector2D> Lid = {
				Pos + FVector2D(-BoxHalf, -BoxHalf * 0.35f),
				Pos + FVector2D(BoxHalf, -BoxHalf * 0.35f)
			};
			FSlateDrawElement::MakeLines(OutDrawElements, MaxLayer + 2,
				AllottedGeometry.ToPaintGeometry(), Lid,
				ESlateDrawEffect::None, Color, true, 2.5f);
			if (Marker.bActive)
			{
				FSlateDrawElement::MakeLines(OutDrawElements, MaxLayer + 2,
					AllottedGeometry.ToPaintGeometry(),
					SquarePoints(Pos + FVector2D(0.f, BoxHalf * 0.3f),
						BoxHalf * 0.32f),
					ESlateDrawEffect::None, Color, true, 2.f);
			}
		}
		else if (Marker.Kind == EMarkerKind::DistressSignal)
		{
			// 求救信号：信号橙同心菱形+中心点（外菱形略大、
			// 线宽加粗，限时事件在图上最醒目；与遗物包暗橙
			// 菱形靠同心双环+中心点形状区分）。
			FSlateDrawElement::MakeLines(OutDrawElements, MaxLayer + 2,
				AllottedGeometry.ToPaintGeometry(),
				DiamondPoints(Pos, Half * 1.15f),
				ESlateDrawEffect::None, DistressSignalColor, true, 3.f);
			FSlateDrawElement::MakeLines(OutDrawElements, MaxLayer + 2,
				AllottedGeometry.ToPaintGeometry(),
				DiamondPoints(Pos, Half * 0.62f),
				ESlateDrawEffect::None, DistressSignalColor, true, 2.5f);
			FSlateDrawElement::MakeLines(OutDrawElements, MaxLayer + 2,
				AllottedGeometry.ToPaintGeometry(),
				DiamondPoints(Pos, Half * 0.18f),
				ESlateDrawEffect::None, DistressSignalColor, true, 2.5f);
		}
		else if (Marker.Kind == EMarkerKind::HordeMigration)
		{
			// 尸潮迁徙：暗血红方向箭头（箭头指向行进方向、
			// 尾部两点示意整股拖尾，与求救信号橙菱形形状+颜色
			// 双区分）。世界方向换屏幕：屏幕 x=世界 Y、屏幕
			// y=-世界 X（同 WorldToMapPoint 映射）；RotateWithPlayer
			// 时再绕图心转 -Yaw 与标记位置同口径。方向退化
			// （零向量）时退回朝北画，不崩不消失。
			FVector2D Dir(Marker.HeadingWorld.Y, -Marker.HeadingWorld.X);
			if (Dir.SizeSquared() < KINDA_SMALL_NUMBER)
			{
				Dir = FVector2D(0.f, -1.f);
			}
			Dir.Normalize();
			if (Mode == ELDMinimapMode::RotateWithPlayer && CachedYaw != FLT_MAX)
			{
				const float Rad = FMath::DegreesToRadians(-CachedYaw);
				const float Cos = FMath::Cos(Rad);
				const float Sin = FMath::Sin(Rad);
				Dir = FVector2D(Dir.X * Cos - Dir.Y * Sin,
					Dir.X * Sin + Dir.Y * Cos);
			}
			const FVector2D Perp(-Dir.Y, Dir.X);
			const FVector2D Tip = Pos + Dir * (Half * 1.35f);
			const FVector2D Tail = Pos - Dir * (Half * 0.9f);
			const TArray<FVector2D> Shaft = { Tail, Tip };
			FSlateDrawElement::MakeLines(OutDrawElements, MaxLayer + 2,
				AllottedGeometry.ToPaintGeometry(), Shaft,
				ESlateDrawEffect::None, HordeMigrationColor, true, 3.f);
			const TArray<FVector2D> HeadA = {
				Tip, Tip - Dir * (Half * 0.75f) + Perp * (Half * 0.5f) };
			const TArray<FVector2D> HeadB = {
				Tip, Tip - Dir * (Half * 0.75f) - Perp * (Half * 0.5f) };
			FSlateDrawElement::MakeLines(OutDrawElements, MaxLayer + 2,
				AllottedGeometry.ToPaintGeometry(), HeadA,
				ESlateDrawEffect::None, HordeMigrationColor, true, 3.f);
			FSlateDrawElement::MakeLines(OutDrawElements, MaxLayer + 2,
				AllottedGeometry.ToPaintGeometry(), HeadB,
				ESlateDrawEffect::None, HordeMigrationColor, true, 3.f);
			// 尾迹两点（整股拖尾，越靠后越小）
			FSlateDrawElement::MakeLines(OutDrawElements, MaxLayer + 2,
				AllottedGeometry.ToPaintGeometry(),
				DiamondPoints(Tail - Dir * (Half * 0.55f), Half * 0.28f),
				ESlateDrawEffect::None, HordeMigrationColor, true, 2.5f);
			FSlateDrawElement::MakeLines(OutDrawElements, MaxLayer + 2,
				AllottedGeometry.ToPaintGeometry(),
				DiamondPoints(Tail - Dir * (Half * 1.15f), Half * 0.18f),
				ESlateDrawEffect::None, HordeMigrationColor, true, 2.5f);
		}
		else if (Marker.Kind == EMarkerKind::Scarecrow)
		{
			// 稻草人：十字假人形（头小菱形+横臂+竖杆，形状与
			// 菱形/方框/路牌/塔形都不同）；生效麦秸黄、被撕扯
			// 锈红+外环菱形（正在掉耐久最醒目）、已撕烂/彻底
			// 损坏死灰+叉、停用暗灰蓝。图标下三段耐久档刻度
			// （量化档位见刷新段：满格 3 段、>33 两段、>0 一
			// 段、归零无段），精确百分比看 HUD 状态小字。
			// 状态值与 ELDScarecrowHUDState 对齐（0 停用 /
			// 1 生效 / 2 撕扯 / 3 撕烂 / 4 彻底损坏）。
			const bool bTearing = Marker.ScarecrowState == 2;
			const bool bBroken = Marker.ScarecrowState >= 3;
			const FLinearColor Color = bTearing ? ScarecrowTearingColor
				: bBroken ? ScarecrowBrokenColor
				: Marker.ScarecrowState == 1
					? ScarecrowFunctioningColor
					: ScarecrowDisabledColor;
			if (bTearing)
			{
				FSlateDrawElement::MakeLines(OutDrawElements, MaxLayer + 2,
					AllottedGeometry.ToPaintGeometry(),
					DiamondPoints(Pos, Half * 1.25f),
					ESlateDrawEffect::None, Color, true, 2.5f);
			}
			// 头（小菱形）+ 横臂 + 竖杆
			FSlateDrawElement::MakeLines(OutDrawElements, MaxLayer + 2,
				AllottedGeometry.ToPaintGeometry(),
				DiamondPoints(Pos + FVector2D(0.f, -Half * 0.62f),
					Half * 0.34f),
				ESlateDrawEffect::None, Color, true, 2.5f);
			const TArray<FVector2D> Arms = {
				Pos + FVector2D(-Half * 0.85f, -Half * 0.1f),
				Pos + FVector2D(Half * 0.85f, -Half * 0.1f) };
			FSlateDrawElement::MakeLines(OutDrawElements, MaxLayer + 2,
				AllottedGeometry.ToPaintGeometry(), Arms,
				ESlateDrawEffect::None, Color, true, 2.5f);
			const TArray<FVector2D> Pole = {
				Pos + FVector2D(0.f, -Half * 0.28f),
				Pos + FVector2D(0.f, Half * 0.75f) };
			FSlateDrawElement::MakeLines(OutDrawElements, MaxLayer + 2,
				AllottedGeometry.ToPaintGeometry(), Pole,
				ESlateDrawEffect::None, Color, true, 2.5f);
			if (bBroken)
			{
				const float In = Half * 0.55f;
				const TArray<FVector2D> CrossA = {
					Pos + FVector2D(-In, -In), Pos + FVector2D(In, In) };
				const TArray<FVector2D> CrossB = {
					Pos + FVector2D(In, -In), Pos + FVector2D(-In, In) };
				FSlateDrawElement::MakeLines(OutDrawElements, MaxLayer + 2,
					AllottedGeometry.ToPaintGeometry(), CrossA,
					ESlateDrawEffect::None, Color, true, 2.5f);
				FSlateDrawElement::MakeLines(OutDrawElements, MaxLayer + 2,
					AllottedGeometry.ToPaintGeometry(), CrossB,
					ESlateDrawEffect::None, Color, true, 2.5f);
			}
			// 耐久档刻度：图标正下方三段短线，亮段数=档位
			const int32 LitSegments = Marker.DurabilityPercent >= 100 ? 3
				: Marker.DurabilityPercent >= 66 ? 2
				: Marker.DurabilityPercent > 0 ? 1 : 0;
			for (int32 Seg = 0; Seg < LitSegments; ++Seg)
			{
				const float SegX = Pos.X + (Seg - 1) * Half * 0.62f;
				const TArray<FVector2D> Tick = {
					FVector2D(SegX - Half * 0.24f, Pos.Y + Half * 1.05f),
					FVector2D(SegX + Half * 0.24f, Pos.Y + Half * 1.05f) };
				FSlateDrawElement::MakeLines(OutDrawElements, MaxLayer + 2,
					AllottedGeometry.ToPaintGeometry(), Tick,
					ESlateDrawEffect::None, Color, true, 2.5f);
			}
		}
		else
		{
			const FLinearColor Color = Marker.bActive
				? StrongholdClearedColor : StrongholdHostileColor;
			FSlateDrawElement::MakeLines(OutDrawElements, MaxLayer + 2,
				AllottedGeometry.ToPaintGeometry(), SquarePoints(Pos, Half),
				ESlateDrawEffect::None, Color, true, 2.5f);
			if (Marker.bActive)
			{
				// 已清剿：勾。未清剿：叉（形状区分，不只靠颜色）。
				const TArray<FVector2D> Check = {
					Pos + FVector2D(-Half * 0.55f, 0.f),
					Pos + FVector2D(-Half * 0.15f, Half * 0.5f),
					Pos + FVector2D(Half * 0.6f, -Half * 0.5f)
				};
				FSlateDrawElement::MakeLines(OutDrawElements, MaxLayer + 2,
					AllottedGeometry.ToPaintGeometry(), Check,
					ESlateDrawEffect::None, Color, true, 2.5f);
			}
			else
			{
				const float In = Half * 0.55f;
				const TArray<FVector2D> CrossA = {
					Pos + FVector2D(-In, -In), Pos + FVector2D(In, In) };
				const TArray<FVector2D> CrossB = {
					Pos + FVector2D(In, -In), Pos + FVector2D(-In, In) };
				FSlateDrawElement::MakeLines(OutDrawElements, MaxLayer + 2,
					AllottedGeometry.ToPaintGeometry(), CrossA,
					ESlateDrawEffect::None, Color, true, 2.5f);
				FSlateDrawElement::MakeLines(OutDrawElements, MaxLayer + 2,
					AllottedGeometry.ToPaintGeometry(), CrossB,
					ESlateDrawEffect::None, Color, true, 2.5f);
			}
		}
	}

	// 玩家箭头：位置按 WorldToMapPoint 落点（与标记同一映射/旋转口径，
	// RotateWithPlayer 时箭头随地图一起绕图心转、朝向恒朝上；
	// 地图贴图接入后箭头位置/地图偏移二选一，见 README）。
	FVector2D PlayerPos = (CachedLocation.X == FLT_MAX)
		? Center : WorldToMapPoint(CachedLocation, Size);
	{
		// 玩家走到地图覆盖外时钳到圆框内边缘，不画出框外。
		const FVector2D Rel = PlayerPos - Center;
		const float Dist = Rel.Size();
		const float MaxDist = Radius - 16.f;
		if (Dist > MaxDist && Dist > KINDA_SMALL_NUMBER)
		{
			PlayerPos = Center + Rel * (MaxDist / Dist);
		}
	}
	const float ArrowDeg = (Mode == ELDMinimapMode::RotateWithPlayer)
		? -90.f : ((CachedYaw == FLT_MAX ? 0.f : CachedYaw) - 90.f);
	const float ArrowRad = FMath::DegreesToRadians(ArrowDeg);
	const FVector2D Fwd(FMath::Cos(ArrowRad), FMath::Sin(ArrowRad));
	const FVector2D Right(-Fwd.Y, Fwd.X);
	TArray<FVector2D> Arrow = {
		PlayerPos + Fwd * 16.f,
		PlayerPos - Fwd * 11.f + Right * 10.f,
		PlayerPos - Fwd * 5.f,
		PlayerPos - Fwd * 11.f - Right * 10.f,
		PlayerPos + Fwd * 16.f
	};
	FSlateDrawElement::MakeLines(OutDrawElements, MaxLayer + 3,
		AllottedGeometry.ToPaintGeometry(), Arrow,
		ESlateDrawEffect::None, LDUIColors::RustAccent, true, 3.f);

	return MaxLayer + 3;
}

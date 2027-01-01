#pragma once
#include "CoreMinimal.h"
#include "Blueprint/UserWidget.h"
#include "UI/LDUICommon.h"
#include "LDMinimapWidget.generated.h"

class UImage;
class UTextBlock;
class UBorder;
class ULDMapExplorationComponent;

UENUM(BlueprintType)
enum class ELDMinimapMode : uint8
{
	NorthUp,      // 北朝上，玩家箭头转
	RotateWithPlayer // 地图随玩家转，箭头恒朝上
};

// 小地图控件（右上，300×300 设计单位）。
// 现阶段无地图贴图/场景捕获：NativePaint 画脏污圆框 + 真实标记 +
// 玩家箭头 + 罗盘方位字（脏刷新：朝向变化 <0.5° 不重绘、方位字变化才改文本）。
// 真实标记（2026-12-31）：篝火 ALDCampfire（点燃暖琥珀菱形/熄灭灰菱形/
// 陷落暗锈菱形）、七区据点 ALDZoneStronghold 中心（未清剿锈红方框带叉/
// 已清剿苔绿方框带勾，清剿判定 = !ShouldSpawnInfected()，覆盖读档已清
// 与本轮清完两种情形）、已解锁快速旅行路牌 ALDFastTravelSign（赭黄
// 路牌形，未解锁不画不剧透，2027-01-01 补；大地图内嵌本控件同享）、
// 瞭望塔 ALDWatchtower（小塔形：警报锈红/平静苔绿灰/停用损坏死灰，
// 警报中另在最近威胁落点画锈红威胁点，大地图内嵌本控件同享）、
// 已发现搜刮刷新点 ALDLootRefreshPoint（补给箱形：可搜刮亮显按档位
// 分色普通灰白/优质赭黄/军用锈红，冷却中同色压暗暗显供规划路线，
// 未发现不画不剧透；走近 60m 发现判定在本控件标记刷新顺带做，
// 大地图内嵌本控件同享）、
// 稻草人诱饵 ALDScarecrow（十字假人形：生效麦秸黄/被撕扯
// 锈红带外环/已撕烂死灰带叉/停用暗灰，图标下三段耐久档
// 刻度，状态读本体 GetHUDInfo 数据口，2027-01-01 HUD 角标
// 批 Docs/Scarecrow.md §8，大地图内嵌本控件同享）、
// 无线电求救信号 ALDDistressSignal（信号橙同心菱形+中心点，
// 发现即上图、事件结束消失，走静态查询口 GetActiveSignalInfo，
// 大地图内嵌本控件同享）、尸潮迁徙 ALDHordeMigrationManager
// （暗红方向箭头+尾迹点，预警期标入口、穿行期标存活质心，
// 走静态查询口 GetActiveMigrationInfo，广播情报豁免迷雾过滤，
// 大地图内嵌本控件同享）、
// 玩家箭头按朝向旋转。标记全用 NativePaint 的
// MakeLines 线描（压饱和末世色，见 cpp），不引入新资产/贴图。
// 地图迷雾探索（2027-01-01，Systems/LDMapExplorationComponent，
// Docs/MapExploration.md）：HUD/大地图 BindExplorationComponent
// 绑主角探索组件后，结构类标记（篝火/据点/已解锁路牌/瞭望塔/稻草人）
// 只画已探索格内的，未探索不剧透；已发现搜刮点（自身 60m 发现
// 判定唯一负责，本控件不双写其状态）/遗物包/求救信号/瞭望塔
// 威胁点为已知情报豁免（理由见 cpp 过滤处）。未绑组件时不
// 过滤、不画迷雾（旧行为兜底，测试关卡不黑图）。大地图内嵌
// 实例另开 bShowExplorationFog 画迷雾遮罩（未探索压暗、已探索
// 亮显，NativePaint 只读组件位图、144 格线描填充无贴图）；
// HUD 右上小地图不开迷雾（小尺寸保标记可读），只吃标记过滤。
// 探索变化靠组件版本号脏检查：借既有 ≤2Hz 标记刷新比对，
// 变化才重过滤/重绘，不新增定时器/Tick。
// 标记刷新低频缓存：借 HUD 已有 10Hz SetPlayerPose 轮询，内部按世界时间
// 节流到 ≤2Hz（MarkerRefreshInterval=0.5s）才遍历篝火/据点 Actor 与路牌注册表重建缓存；NativePaint 只读缓存、绝不遍历全场。本控件
// 无 Tick、无自有定时器——站着不动时 SetPlayerPose 的脏检查提前返回之前
// 先做节流检查，篝火熄灭/据点清完仍能在 0.5s 内反映到图上。
// 正式版二选一（README 集成点）：①烘焙地图贴图 + 图标层（省电，推荐手机）
// ②SceneCapture2D 俯视渲染目标（贵，默认档禁用）。
// 纯展示 HitTestInvisible，不挡视角滑动。无 Tick，由 HUD 10Hz 脏轮询喂位姿。
//
// 世界→地图映射：MapCenter/MapExtent 定义世界矩形（cm），
// WorldToMapUV 为纯函数可单测；超出范围钳到边缘。
// WBP 可选绑定：MapImage(Image,正式贴图)/CompassText(TextBlock)/FrameBorder(Border)。
// ⚠️ 未编译验证（本机无 UE 环境）。
UCLASS(Blueprintable)
class LASTDAWN_API ULDMinimapWidget : public UUserWidget
{
	GENERATED_BODY()
public:
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "LastDawn|UI")
	ELDMinimapMode Mode = ELDMinimapMode::NorthUp;

	// 地图覆盖的世界范围中心与半边长（cm）。默认 800m×800m 营地+近郊，
	// 关卡定版后按真实地图改。
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "LastDawn|UI")
	FVector2D MapCenter = FVector2D::ZeroVector;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "LastDawn|UI")
	FVector2D MapExtent = FVector2D(40000.f, 40000.f);

	// HUD 脏轮询调用（建议 10Hz）。位姿几乎没变时内部直接返回。
	UFUNCTION(BlueprintCallable, Category = "LastDawn|UI")
	void SetPlayerPose(const FVector& WorldLocation, float YawDegrees);

	// 世界坐标 -> 地图 UV(0..1，左上原点)。X=世界X(北)，Y=世界Y(东)。
	UFUNCTION(BlueprintPure, Category = "LastDawn|UI")
	FVector2D WorldToMapUV(const FVector& WorldLocation) const;

	UFUNCTION(BlueprintPure, Category = "LastDawn|UI")
	FText GetCompassText() const;

	// 绑主角地图探索组件（标记过滤+迷雾数据源）；HUD 绑小地图、
	// 大地图绑内嵌实例时调用。传 nullptr 解绑回旧行为（不
	// 过滤不画迷雾）。绑定即失效标记缓存，下一拍刷新生效。
	UFUNCTION(BlueprintCallable, Category = "LastDawn|UI")
	void BindExplorationComponent(ULDMapExplorationComponent* InExploration);

	// 是否画迷雾遮罩（大地图内嵌实例开、HUD 小地图关，见文件头）。
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "LastDawn|UI")
	bool bShowExplorationFog = false;

	// 立即重建标记缓存（遍历篝火/据点）。平时不用调：SetPlayerPose
	// 内部已按 ≤2Hz 节流自动刷新；关卡流式加载完/蓝图想强制同步时调。
	UFUNCTION(BlueprintCallable, Category = "LastDawn|UI")
	void RefreshMarkers();

	// 当前缓存标记数（篝火+据点+遗物包+已解锁路牌+瞭望塔/威胁点
	// +已发现搜刮点+求救信号+尸潮迁徙+稻草人），验收/调试用。
	UFUNCTION(BlueprintPure, Category = "LastDawn|UI")
	int32 GetCachedMarkerCount() const { return CachedMarkers.Num(); }

	// 标记刷新间隔（秒）：0.5s = 2Hz 上限，手机架构口径，别调小。
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "LastDawn|UI",
		meta = (ClampMin = "0.5"))
	float MarkerRefreshInterval = 0.5f;

	// 搜刮点标记上限（防点位铺密后刷屏）：已发现点超过上限时
	// 按距玩家近优先保留（小地图看近处、大地图同享同一缓存；
	// 关卡预置 6 点远未触顶）。0 = 不画搜刮点标记。
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "LastDawn|UI",
		meta = (ClampMin = "0", ClampMax = "64"))
	int32 MaxLootMarkers = 24;

protected:
	virtual void NativeConstruct() override;
	virtual int32 NativePaint(const FPaintArgs& Args, const FGeometry& AllottedGeometry,
		const FSlateRect& MyCullingRect, FSlateWindowElementList& OutDrawElements,
		int32 LayerId, const FWidgetStyle& InWidgetStyle, bool bParentEnabled) const override;

	UPROPERTY(meta = (BindWidgetOptional)) TObjectPtr<UImage> MapImage;
	UPROPERTY(meta = (BindWidgetOptional)) TObjectPtr<UTextBlock> CompassText;
	UPROPERTY(meta = (BindWidgetOptional)) TObjectPtr<UBorder> FrameBorder;

private:
	// 标记种类与状态。普通结构体不进反射：只作 NativePaint 绘制缓存，
	// 不需要蓝图可见（计数走 GetCachedMarkerCount）。
	// 尾部追加，不改旧值（FastTravelSign 只画已解锁路牌）
	enum class EMarkerKind : uint8 { Campfire, Stronghold, DeathCache, FastTravelSign, Watchtower, WatchtowerThreat, LootRefresh, DistressSignal, HordeMigration, Scarecrow };
	struct FMarker
	{
		FVector WorldLocation = FVector::ZeroVector;
		EMarkerKind Kind = EMarkerKind::Campfire;
		// 篝火：bActive=点燃，bFell=已陷落；据点：bActive=已清剿；
		// 路牌：只入已解锁，bActive 恒 true；瞭望塔：bActive=警报中，
		// bFell=停用/损坏（死灰）；威胁点：bActive 恒 true；
		// 搜刮点：只入已发现，bActive=有物资可搜刮（亮显），
		// !bActive=冷却中（压暗暗显，规划路线用）。
		bool bActive = false;
		bool bFell = false;
		// 搜刮点专用：档位 0=普通/1=优质/2=军用（分色用，
		// 与 ELDLootRefreshTier 枚举值对齐，绘制侧不 include
		// 世界头文件枚举转换之外的耦合）。
		int32 LootTier = 0;
		// 威胁点专用：半径内威胁总数（计数变化触发重绘；线描
		// 数字成本高，绘制只画点，数量靠 Toast/塔提示文案）。
		int32 ThreatCount = 0;
		// 尸潮迁徙专用：行进方向（世界 XY 单位向量，绘制侧
		// 换算屏幕方向画箭头）；存活/计划数复用 ThreatCount。
		FVector HeadingWorld = FVector::ZeroVector;
		// 稻草人专用：ELDScarecrowHUDState 枚举值（分色/形状
		// 用，绘制侧不 include 本体头文件之外的耦合）+ 耐久
		// 百分比整数（图标下三段档位刻度用；百分比逐点变化
		// 会让缓存每拍不等触发重绘，故入缓存前已量化到档位
		// 边界值，见 RefreshMarkersIfDue 稻草人段）。
		int32 ScarecrowState = 0;
		int32 DurabilityPercent = 100;
		bool operator==(const FMarker& Other) const
		{
			return Kind == Other.Kind && bActive == Other.bActive
				&& bFell == Other.bFell && ThreatCount == Other.ThreatCount
				&& LootTier == Other.LootTier
				&& ScarecrowState == Other.ScarecrowState
				&& DurabilityPercent == Other.DurabilityPercent
				&& HeadingWorld.Equals(Other.HeadingWorld, 0.01f)
				&& WorldLocation.Equals(Other.WorldLocation, 1.f);
		}
	};

	// 节流检查：距上次刷新 >= MarkerRefreshInterval 才真正遍历。
	// 返回缓存是否变化（变化才需要重绘）。
	bool RefreshMarkersIfDue();
	// 世界坐标 -> 小地图本地坐标（未钳制的 UV 换算，RotateWithPlayer
	// 时绕图心按 -Yaw 旋转，与北向标记/玩家箭头同口径；超出圆框的
	// 点由调用方沿方向钳到框内边缘，保留方位提示）。
	FVector2D WorldToMapPoint(const FVector& WorldLocation,
		const FVector2D& Size) const;

	TArray<FMarker> CachedMarkers;
	// 已绑探索组件（弱引用，主角销毁自动失效回旧行为）与上次
	// 标记刷新时见到的探索版本号（-1=未见，首拍必刷）。
	TWeakObjectPtr<ULDMapExplorationComponent> BoundExploration;
	int32 CachedExplorationVersion = -1;
	// 上次标记刷新时的世界时间（秒）；负值=从未刷新，首拍立即刷。
	double LastMarkerRefreshTime = -1.0;

	FVector CachedLocation = FVector(FLT_MAX, FLT_MAX, 0.f);
	float CachedYaw = FLT_MAX;
	int32 CachedCompassIndex = -1;
};

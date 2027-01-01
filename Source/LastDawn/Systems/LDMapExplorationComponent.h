#pragma once
#include "CoreMinimal.h"
#include "Components/ActorComponent.h"
#include "TimerManager.h"
#include "LDMapExplorationComponent.generated.h"

// ============================================================================
// 地图迷雾探索（2027-01-01 新系统，Docs/MapExploration.md）
// - 网格尺度按关卡实查定，不套 64m 示例：正式骨架关卡 L_Main 为
//   200m×200m（Tools/EditorScripts/create_main_level.py，地面
//   ±100m），七区据点压缩摆在 ±82m 内（ZONE_CORE 82,82 最远），
//   据点盒半长 15m；LD_Camp01 地面 400m×400m 但可玩/Nav 约
//   260m、七区坐标同口径。64m 一格在 192m 图上只有 3×3=9 格、
//   里程碑粒度太粗且营地预亮即近全图，故取 16m 一格：探索
//   边界 ±96m（192m×192m，罩住七区+据点盒），12×12=144 格。
//   小地图默认 MapExtent ±400m 是旧占位覆盖面，不作探索边界
//   （按它算探索率永远到不了 100%）。正式流式大地图定版后改
//   下方三个常量即可，存档带网格几何、读档按世界坐标重映射，
//   不丢已探索（见 ImportState）。
// - 点亮：玩家所在格恒亮 + 格心距玩家 ≤RevealRadiusCm（24m）
//   的格点亮。检查 1Hz 低频定时器（无 Tick），且玩家自上次
//   检查移动 <MinMoveCm（4m）直接跳过扫描（站着不动零扫描）；
//   扫描只看半径包围盒内的候选格（≤4×4=16 格）、距离平方
//   裁剪，不遍历全网格、不遍历全场 Actor。快速旅行/重生等
//   传送由下一次 1Hz 检查的位移门自然捕获（≤1s 点亮落点）。
// - 营地预亮：BeginPlay 静默点亮营地中心（世界原点，篝火）
//   半径 CampPrelightRadiusCm（40m，营地围墙半边 17m 的一圈
//   外扩）内格心，共 16 格 ≈11.1%，不播里程碑、不标脏（新开局
//   初始态；读档 ImportState 会整表覆盖并同样并入预亮圈）。
// - 里程碑：探索率跨 25/50/75/100% 时各播一次——只广播委托，
//   集成层（HUD）转既有 Toast Normal（不弹窗）+ 电台日志
//   AppendLogEntry，仿四季 OnSeasonMessage/OnSeasonRadioLog
//   双通道口径；本组件不依赖任何 UI 类、不拼 Toast 风格。
//   已播掩码进存档，读档静默恢复不重播（见 ImportState 的
//   掩码对齐口径）。普通点亮不播报、不刷屏。
// - 标记口径（与小地图协调、不双写）：搜刮刷新点「已发现」
//   仍由其自身 60m 发现判定唯一负责（LDMinimapWidget 标记
//   刷新顺带 MarkDiscovered），本组件不写搜刮点状态；小地图
//   只是额外按 IsExploredAtLocation 过滤结构类标记（据点/
//   篝火/路牌/瞭望塔），已发现搜刮点/遗物包/求救信号/瞭望塔
//   威胁点为已知情报豁免过滤（理由见 LDMinimapWidget.cpp）。
// - 存档 v33：FLDMapExplorationSaveData 位图紧凑存储（144 格
//   =18 字节，见 Docs/MapExploration.md 体积估算），挂
//   ULDSaveGameEx.MapExplorationData 显式 Export/Import（同
//   图鉴 v22 口径，不走 ILDSystemSerializable 防双写）。旧档
//   <33 恢复侧整段跳过（不拿空位图清当前会话探索），之后
//   写档开始捕获。点亮新格标存档脏（MarkDirty 合并自动存）。
// - 只挂主角。未编译验证（本机无 UE5 工具链），按 UE5.5 API 写。
// ============================================================================

// 存档结构（v33）：位图 + 网格几何 + 里程碑掩码。几何字段使
// 将来改网格尺度/边界时读档能按世界坐标重映射而非整表作废。
USTRUCT(BlueprintType)
struct LASTDAWN_API FLDMapExplorationSaveData
{
	GENERATED_BODY()
	// 已探索位图：下标 = Row*GridCols+Col（Col 沿世界 X 北、
	// Row 沿世界 Y 东），每格 1 bit，低位在前。144 格 = 18 字节。
	UPROPERTY(EditAnywhere, BlueprintReadWrite) TArray<uint8> ExploredBitmap;
	UPROPERTY(EditAnywhere, BlueprintReadWrite) int32 GridCols = 0;
	UPROPERTY(EditAnywhere, BlueprintReadWrite) int32 GridRows = 0;
	// 写档时的格边长/边界半长（cm）：重映射按格心世界坐标对齐。
	UPROPERTY(EditAnywhere, BlueprintReadWrite) float CellSizeCm = 0.f;
	UPROPERTY(EditAnywhere, BlueprintReadWrite) float BoundsHalfCm = 0.f;
	// 已播里程碑掩码：bit0=25% bit1=50% bit2=75% bit3=100%。
	UPROPERTY(EditAnywhere, BlueprintReadWrite) int32 AnnouncedMilestoneMask = 0;
	// 结构版本，预留字段演进（当前恒 1，Import 只读已知字段）。
	UPROPERTY(EditAnywhere, BlueprintReadWrite) int32 SaveVersion = 1;
};

// 里程碑消息（Toast 文案）与电台日志行分开广播，HUD 分别转
// ShowToast Normal 与电台面板 AppendLogEntry（仿四季口径）。
DECLARE_DYNAMIC_MULTICAST_DELEGATE_OneParam(FOnLDMapExplorationMessage, FText, Message);
DECLARE_DYNAMIC_MULTICAST_DELEGATE_OneParam(FOnLDMapExplorationRadioLog, FText, LogLine);
// 探索率变化（新格点亮/读档恢复后广播，参数为 0~100 整数百分比）。
// 大地图百分比行靠打开/1Hz 位姿刷新读当前值，本委托供 HUD/蓝图
// 即时响应，不要求订阅。
DECLARE_DYNAMIC_MULTICAST_DELEGATE_OneParam(FOnLDMapExplorationChanged, int32, ExploredPercent);

UCLASS(ClassGroup = (LastDawn), meta = (BlueprintSpawnableComponent))
class LASTDAWN_API ULDMapExplorationComponent : public UActorComponent
{
	GENERATED_BODY()
public:
	ULDMapExplorationComponent();

	// ---- 网格几何（唯一出处；改尺度只改这里，存档自动重映射）----
	static constexpr float BoundsHalfCm = 9600.f;  // 探索边界半长 ±96m
	static constexpr float CellSizeCm = 1600.f;    // 格边长 16m
	static constexpr int32 GridCols = 12;          // 沿世界 X（北）
	static constexpr int32 GridRows = 12;          // 沿世界 Y（东）
	static constexpr int32 TotalCells = GridCols * GridRows; // 144
	// 点亮半径：格心距玩家 ≤24m 点亮（站在格心亮 3×3、站在
	// 格角亮 2×2，行走形成约 3 格宽已探索带）。
	static constexpr float RevealRadiusCm = 2400.f;
	// 营地预亮半径（原点篝火为心，40m 共 16 格 ≈11.1%）。
	static constexpr float CampPrelightRadiusCm = 4000.f;
	// 检查节律：1Hz 定时器 + 位移门（移动 <4m 跳过扫描）。
	static constexpr float CheckIntervalSeconds = 1.0f;
	static constexpr float MinMoveCm = 400.f;

	UPROPERTY(BlueprintAssignable, Category = "MapExploration")
	FOnLDMapExplorationMessage OnExplorationMessage;
	UPROPERTY(BlueprintAssignable, Category = "MapExploration")
	FOnLDMapExplorationRadioLog OnExplorationRadioLog;
	UPROPERTY(BlueprintAssignable, Category = "MapExploration")
	FOnLDMapExplorationChanged OnExplorationChanged;

	// ---- 查询（大地图迷雾/小地图标记过滤/百分比行共用）----
	UFUNCTION(BlueprintPure, Category = "MapExploration")
	int32 GetExploredCellCount() const { return ExploredCount; }
	UFUNCTION(BlueprintPure, Category = "MapExploration")
	int32 GetTotalCellCount() const { return TotalCells; }
	// 探索率整数百分比 0~100（向下取整；144/144 才显示 100）。
	UFUNCTION(BlueprintPure, Category = "MapExploration")
	int32 GetExploredPercent() const
	{
		return TotalCells > 0 ? (ExploredCount * 100) / TotalCells : 0;
	}
	// 世界坐标所在格是否已探索；边界外恒 false（未探索口径，
	// 标记过滤据此隐藏界外结构标记，玩家箭头不走本查询）。
	UFUNCTION(BlueprintPure, Category = "MapExploration")
	bool IsExploredAtLocation(const FVector& WorldLocation) const;
	UFUNCTION(BlueprintPure, Category = "MapExploration")
	bool IsCellExplored(int32 Col, int32 Row) const;
	// 世界坐标 -> 格下标（Col 沿 X、Row 沿 Y）；界外返回 false。
	bool WorldToCell(const FVector& WorldLocation, int32& OutCol, int32& OutRow) const;
	// 格心世界坐标（Z=0，迷雾绘制/重映射用）。
	FVector GetCellCenter(int32 Col, int32 Row) const;
	// 探索状态版本号：每次点亮新格/读档恢复递增。小地图借其
	// ≤2Hz 标记刷新比对，变化才重过滤标记/重绘迷雾（脏检查）。
	UFUNCTION(BlueprintPure, Category = "MapExploration")
	int32 GetExplorationVersion() const { return ExplorationVersion; }

	// ---- 点亮入口 ----
	// 以 Center 为心、RadiusCm 为半径点亮（格心判定 + Center
	// 所在格恒亮）。bAnnounce=true 时跨里程碑广播消息/日志并
	// 标存档脏；false 为静默（预亮/读档对齐）。返回新点亮格数。
	// 登顶瞭望/剧情解锁区域地图等外部事件可直接调本口（如
	// Story.md §2 登顶解锁该区地图），不必等玩家走遍。
	UFUNCTION(BlueprintCallable, Category = "MapExploration")
	int32 RevealRadiusAtLocation(const FVector& Center, float RadiusCm,
		bool bAnnounce = true);
	// 按玩家点亮半径点亮一处（等价 RevealRadiusAtLocation +
	// RevealRadiusCm），供蓝图/传送落点手动补亮。
	UFUNCTION(BlueprintCallable, Category = "MapExploration")
	int32 RevealAtLocation(const FVector& WorldLocation, bool bAnnounce = true)
	{
		return RevealRadiusAtLocation(WorldLocation, RevealRadiusCm, bAnnounce);
	}

	// ---- 存档收集/恢复（v33，集成层显式接，见文件头）----
	FLDMapExplorationSaveData ExportState() const;
	// 恢复：按存档网格几何把每个已探索格心映射到当前网格点亮
	// （同几何时即原样恢复），并入营地预亮圈；里程碑掩码取
	// 存档值并与当前探索率对齐（已达成的档位静默置位，读档
	// 绝不误弹里程碑 Toast/日志）。不标脏（读档不是状态变更，
	// 同图鉴口径）。坏档（几何非法/位图过短）整段忽略、保留
	// 当前会话探索并打警告，不清图。
	void ImportState(const FLDMapExplorationSaveData& Data);

protected:
	virtual void BeginPlay() override;
	virtual void EndPlay(const EEndPlayReason::Type EndPlayReason) override;

private:
	// 1Hz 检查：位移门 + 以 Owner（主角）位置点亮。
	UFUNCTION() void CheckPlayerCell();
	// 点亮单格（已亮/界外返回 false）；只改位图与计数，广播/
	// 标脏由调用方在整批点亮后统一做（防逐格刷委托）。
	bool LightCell(int32 Col, int32 Row);
	// 整批点亮后统一收尾：版本号++、广播探索率、标脏（静默
	// 批不标脏）、里程碑判定（bAnnounce 才广播消息/日志，
	// 静默批只对齐掩码不播）。
	void FinishRevealBatch(int32 NewlyLit, bool bAnnounce);
	// 里程碑掩码与当前探索率对齐：已达成档位置位。bAnnounce
	// 时对新跨档位逐档广播（一次跨多档依次播，Toast 队列串行）。
	void SyncMilestones(bool bAnnounce);

	// 已探索位图（与存档同布局，144 格 18 字节常驻内存可忽略）。
	TArray<uint8> ExploredBitmap;
	int32 ExploredCount = 0;
	int32 AnnouncedMilestoneMask = 0;
	int32 ExplorationVersion = 0;
	// 上次检查时的 Owner 位置（位移门）；bHasLastCheckLocation
	// 为假时首拍必查（开局出生点即点亮，不等走满 4m）。
	FVector LastCheckLocation = FVector::ZeroVector;
	bool bHasLastCheckLocation = false;
	FTimerHandle CheckTimer;
};

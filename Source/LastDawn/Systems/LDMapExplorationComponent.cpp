#include "Systems/LDMapExplorationComponent.h"
#include "Engine/World.h"
#include "GameFramework/Actor.h"
#include "Systems/LDSaveSubsystem.h" // 点亮新格标存档脏（MarkDirty 合并自动存）

// 地图迷雾探索实现。手机口径：无 Tick，1Hz 定时器 + 4m 位移门，
// 每拍只扫点亮半径包围盒内 ≤16 个候选格、距离平方裁剪；站着
// 不动只剩一次位置比较。网格尺度/存档口径见头文件与
// Docs/MapExploration.md。未编译验证（本机无 UE5 工具链），
// 按 UE5.5 API 编写。

namespace
{
// 里程碑档位（百分比，bit 序即数组序）。
constexpr int32 MilestonePercents[] = { 25, 50, 75, 100 };
constexpr int32 MilestoneCount =
	sizeof(MilestonePercents) / sizeof(MilestonePercents[0]);
// 里程碑文案：Toast 短句 + 电台日志行（末世灰黄口径，不弹窗）。
// 100% 单独措辞（全图探明），其余档位拼百分比。
FText MilestoneMessage(int32 Percent)
{
	if (Percent >= 100)
	{
		return FText::FromString(TEXT("地图探索完成：这片土地已全部探明"));
	}
	return FText::Format(
		NSLOCTEXT("LastDawn", "MapExplorationMilestone",
			"地图探索 {0}%：尘幕又退了一截"),
		FText::AsNumber(Percent));
}
FText MilestoneRadioLog(int32 Percent)
{
	if (Percent >= 100)
	{
		return FText::FromString(
			TEXT("营地日志：周边地图全部探明，路都记下了。"));
	}
	return FText::Format(
		NSLOCTEXT("LastDawn", "MapExplorationMilestoneLog",
			"营地日志：地图探索推进到 {0}%，新走通的路已记上图。"),
		FText::AsNumber(Percent));
}
} // namespace

ULDMapExplorationComponent::ULDMapExplorationComponent()
{
	PrimaryComponentTick.bCanEverTick = false; // 无 Tick，1Hz 定时器（见头文件）
	ExploredBitmap.SetNumZeroed((TotalCells + 7) / 8);
}

void ULDMapExplorationComponent::BeginPlay()
{
	Super::BeginPlay();
	// 营地预亮一圈（静默）：新开局大地图先有营地及周边，不播
	// 里程碑、不标脏。读档时 ImportState 整表覆盖并同样并入
	// 预亮圈，故此处预亮不与存档打架。出生点在营地内，随后
	// 首拍检查再按玩家位置补亮（同样静默首拍见 CheckPlayerCell）。
	RevealRadiusAtLocation(FVector::ZeroVector, CampPrelightRadiusCm,
		/*bAnnounce=*/false);
	if (UWorld* World = GetWorld())
	{
		World->GetTimerManager().SetTimer(CheckTimer, this,
			&ULDMapExplorationComponent::CheckPlayerCell,
			CheckIntervalSeconds, /*bLoop=*/true, CheckIntervalSeconds);
	}
}

void ULDMapExplorationComponent::EndPlay(const EEndPlayReason::Type EndPlayReason)
{
	if (UWorld* World = GetWorld())
	{
		World->GetTimerManager().ClearTimer(CheckTimer);
	}
	Super::EndPlay(EndPlayReason);
}

bool ULDMapExplorationComponent::WorldToCell(const FVector& WorldLocation,
	int32& OutCol, int32& OutRow) const
{
	// Col 沿世界 X（北）、Row 沿世界 Y（东），与小地图映射
	// （X 北上、Y 东右）同口径。边界外不钳制、直接判界外。
	if (WorldLocation.X < -BoundsHalfCm || WorldLocation.X >= BoundsHalfCm
		|| WorldLocation.Y < -BoundsHalfCm || WorldLocation.Y >= BoundsHalfCm)
	{
		return false;
	}
	OutCol = FMath::FloorToInt((WorldLocation.X + BoundsHalfCm) / CellSizeCm);
	OutRow = FMath::FloorToInt((WorldLocation.Y + BoundsHalfCm) / CellSizeCm);
	OutCol = FMath::Clamp(OutCol, 0, GridCols - 1);
	OutRow = FMath::Clamp(OutRow, 0, GridRows - 1);
	return true;
}

FVector ULDMapExplorationComponent::GetCellCenter(int32 Col, int32 Row) const
{
	return FVector(
		-BoundsHalfCm + (Col + 0.5f) * CellSizeCm,
		-BoundsHalfCm + (Row + 0.5f) * CellSizeCm,
		0.f);
}

bool ULDMapExplorationComponent::IsCellExplored(int32 Col, int32 Row) const
{
	if (Col < 0 || Col >= GridCols || Row < 0 || Row >= GridRows)
	{
		return false;
	}
	const int32 Index = Row * GridCols + Col;
	return ExploredBitmap.IsValidIndex(Index / 8)
		&& (ExploredBitmap[Index / 8] & (1u << (Index % 8))) != 0;
}

bool ULDMapExplorationComponent::IsExploredAtLocation(
	const FVector& WorldLocation) const
{
	int32 Col = 0, Row = 0;
	return WorldToCell(WorldLocation, Col, Row) && IsCellExplored(Col, Row);
}

bool ULDMapExplorationComponent::LightCell(int32 Col, int32 Row)
{
	if (Col < 0 || Col >= GridCols || Row < 0 || Row >= GridRows)
	{
		return false;
	}
	const int32 Index = Row * GridCols + Col;
	uint8& Byte = ExploredBitmap[Index / 8];
	const uint8 Bit = static_cast<uint8>(1u << (Index % 8));
	if ((Byte & Bit) != 0)
	{
		return false; // 已亮幂等，不重复计数
	}
	Byte |= Bit;
	++ExploredCount;
	return true;
}

int32 ULDMapExplorationComponent::RevealRadiusAtLocation(
	const FVector& Center, float RadiusCm, bool bAnnounce)
{
	const float Radius = FMath::Max(RadiusCm, 0.f);
	// 候选格范围：半径包围盒与网格求交，只扫这一小块
	// （点亮半径 24m 时 ≤4×4 格），不遍历全网格。
	const int32 MinCol = FMath::Clamp(FMath::FloorToInt(
		(Center.X - Radius + BoundsHalfCm) / CellSizeCm), 0, GridCols - 1);
	const int32 MaxCol = FMath::Clamp(FMath::FloorToInt(
		(Center.X + Radius + BoundsHalfCm) / CellSizeCm), 0, GridCols - 1);
	const int32 MinRow = FMath::Clamp(FMath::FloorToInt(
		(Center.Y - Radius + BoundsHalfCm) / CellSizeCm), 0, GridRows - 1);
	const int32 MaxRow = FMath::Clamp(FMath::FloorToInt(
		(Center.Y + Radius + BoundsHalfCm) / CellSizeCm), 0, GridRows - 1);
	// 中心在界外远处时包围盒钳到边缘格、距离判定自然全否，
	// 不误亮边缘（下方距离平方裁剪兜底）。
	const float RadiusSq = FMath::Square(Radius);
	int32 NewlyLit = 0;
	for (int32 Row = MinRow; Row <= MaxRow; ++Row)
	{
		for (int32 Col = MinCol; Col <= MaxCol; ++Col)
		{
			const FVector CellCenter = GetCellCenter(Col, Row);
			if (FVector::DistSquared2D(Center, CellCenter) <= RadiusSq
				&& LightCell(Col, Row))
			{
				++NewlyLit;
			}
		}
	}
	// 中心所在格恒亮：站在格角时格心距可达 ~11.3m 仍在 24m
	// 半径内本就亮，此条兜底小半径外部调用（如只亮落点格）。
	int32 CenterCol = 0, CenterRow = 0;
	if (WorldToCell(Center, CenterCol, CenterRow)
		&& LightCell(CenterCol, CenterRow))
	{
		++NewlyLit;
	}
	FinishRevealBatch(NewlyLit, bAnnounce);
	return NewlyLit;
}

void ULDMapExplorationComponent::FinishRevealBatch(int32 NewlyLit, bool bAnnounce)
{
	if (NewlyLit <= 0)
	{
		return; // 无新格零广播零标脏（1Hz 检查常态走这里）
	}
	++ExplorationVersion;
	OnExplorationChanged.Broadcast(GetExploredPercent());
	if (bAnnounce)
	{
		// 真探索进展才标脏走合并自动存；预亮/读档对齐不标脏
		//（读档本身不是状态变更，同图鉴口径）。
		ULDSaveSubsystem::MarkDirty(GetWorld());
	}
	SyncMilestones(bAnnounce);
}

void ULDMapExplorationComponent::SyncMilestones(bool bAnnounce)
{
	const int32 Percent = GetExploredPercent();
	for (int32 i = 0; i < MilestoneCount; ++i)
	{
		const int32 Bit = 1 << i;
		if (Percent >= MilestonePercents[i]
			&& (AnnouncedMilestoneMask & Bit) == 0)
		{
			AnnouncedMilestoneMask |= Bit;
			if (bAnnounce)
			{
				// 只广播，HUD 转 Toast Normal + 电台日志（不弹窗）。
				OnExplorationMessage.Broadcast(
					MilestoneMessage(MilestonePercents[i]));
				OnExplorationRadioLog.Broadcast(
					MilestoneRadioLog(MilestonePercents[i]));
			}
		}
	}
}

void ULDMapExplorationComponent::CheckPlayerCell()
{
	const AActor* Owner = GetOwner();
	if (!Owner)
	{
		return;
	}
	const FVector Location = Owner->GetActorLocation();
	// 位移门：自上次检查移动 <4m 跳过扫描（站着不动/原地战斗
	// 零扫描）；传送/快速旅行位移远超门限，下一拍即点亮落点。
	if (bHasLastCheckLocation
		&& FVector::DistSquared2D(Location, LastCheckLocation)
			< FMath::Square(MinMoveCm))
	{
		return;
	}
	const bool bFirstCheck = !bHasLastCheckLocation;
	LastCheckLocation = Location;
	bHasLastCheckLocation = true;
	// 首拍静默：出生点/读档落点补亮不播里程碑（读档恢复在
	// ImportState 已对齐掩码，首拍再静默兜底防开局误弹）。
	RevealRadiusAtLocation(Location, RevealRadiusCm,
		/*bAnnounce=*/!bFirstCheck);
}

FLDMapExplorationSaveData ULDMapExplorationComponent::ExportState() const
{
	FLDMapExplorationSaveData Data;
	Data.ExploredBitmap = ExploredBitmap;
	Data.GridCols = GridCols;
	Data.GridRows = GridRows;
	Data.CellSizeCm = CellSizeCm;
	Data.BoundsHalfCm = BoundsHalfCm;
	Data.AnnouncedMilestoneMask = AnnouncedMilestoneMask;
	Data.SaveVersion = 1;
	return Data;
}

void ULDMapExplorationComponent::ImportState(
	const FLDMapExplorationSaveData& Data)
{
	// 坏档守卫：几何非法或位图装不下声明的格数，整段忽略保留
	// 当前会话探索（不清图），只打警告方便定位坏档来源。
	const int32 SavedCells = Data.GridCols * Data.GridRows;
	if (Data.GridCols <= 0 || Data.GridRows <= 0
		|| Data.CellSizeCm <= 0.f || Data.BoundsHalfCm <= 0.f
		|| Data.ExploredBitmap.Num() < (SavedCells + 7) / 8)
	{
		UE_LOG(LogTemp, Warning,
			TEXT("[LastDawn][MapExploration] 存档网格几何/位图非法"
				"（%dx%d 格、位图 %d 字节），跳过恢复保留当前探索"),
			Data.GridCols, Data.GridRows, Data.ExploredBitmap.Num());
		return;
	}
	// 整表重建：每个已探索格按其格心世界坐标映射到当前网格
	//（同几何即原样恢复；将来改格尺/边界时旧探索按位置对齐
	// 保留，界外格心自然丢弃）。不走 RevealRadius 避免半径
	// 外扩把探索率越读越大。
	ExploredBitmap.SetNumZeroed((TotalCells + 7) / 8);
	ExploredCount = 0;
	for (int32 Row = 0; Row < Data.GridRows; ++Row)
	{
		for (int32 Col = 0; Col < Data.GridCols; ++Col)
		{
			const int32 Index = Row * Data.GridCols + Col;
			if ((Data.ExploredBitmap[Index / 8] & (1u << (Index % 8))) == 0)
			{
				continue;
			}
			const FVector SavedCenter(
				-Data.BoundsHalfCm + (Col + 0.5f) * Data.CellSizeCm,
				-Data.BoundsHalfCm + (Row + 0.5f) * Data.CellSizeCm,
				0.f);
			int32 NewCol = 0, NewRow = 0;
			if (WorldToCell(SavedCenter, NewCol, NewRow))
			{
				LightCell(NewCol, NewRow);
			}
		}
	}
	// 并入营地预亮圈（静默）：合法存档本就含预亮格，此条兜底
	// 外部改档/几何重映射后营地变黑。直接点亮不走整批收尾，
	// 统一在下方递增版本/广播一次。
	{
		const float RadiusSq = FMath::Square(CampPrelightRadiusCm);
		for (int32 Row = 0; Row < GridRows; ++Row)
		{
			for (int32 Col = 0; Col < GridCols; ++Col)
			{
				if (FVector::DistSquared2D(FVector::ZeroVector,
						GetCellCenter(Col, Row)) <= RadiusSq)
				{
					LightCell(Col, Row);
				}
			}
		}
	}
	// 里程碑掩码：取存档值再与当前探索率对齐（已达成档位
	// 静默置位），读档绝不误弹；之后真跨新档才播。
	AnnouncedMilestoneMask = Data.AnnouncedMilestoneMask;
	SyncMilestones(/*bAnnounce=*/false);
	++ExplorationVersion;
	OnExplorationChanged.Broadcast(GetExploredPercent());
	// 读档后首拍检查按新位置静默补亮（防读档落点格未亮且
	// 位移门因旧位置接近而跳过）。
	bHasLastCheckLocation = false;
}

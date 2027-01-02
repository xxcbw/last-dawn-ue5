#include "Systems/LDBuildingDemolishComponent.h"
#include "GameFramework/Actor.h"
#include "LDBuildPiece.h"
#include "Systems/LDBuildingComponent.h"
#include "Systems/LDInventoryComponent.h"
#include "Engine/World.h"
#include "Kismet/GameplayStatics.h"
#include "Sound/SoundBase.h"
#include "TimerManager.h"

namespace
{
// 合并同 ItemId 数量（造价表可能重复列同一材料），去掉非正项。
void MergeAmounts(TArray<FLDItemAmount>& Amounts)
{
	TArray<FLDItemAmount> Merged;
	for (const FLDItemAmount& A : Amounts)
	{
		if (A.ItemId.IsNone() || A.Count <= 0)
		{
			continue;
		}
		if (FLDItemAmount* Found = Merged.FindByPredicate(
			[&A](const FLDItemAmount& M) { return M.ItemId == A.ItemId; }))
		{
			Found->Count += A.Count;
		}
		else
		{
			Merged.Add(A);
		}
	}
	Amounts = MoveTemp(Merged);
}

int32 AmountOf(const TArray<FLDItemAmount>& Amounts, FName ItemId)
{
	int32 Total = 0;
	for (const FLDItemAmount& A : Amounts)
	{
		if (A.ItemId == ItemId)
		{
			Total += A.Count;
		}
	}
	return Total;
}
} // namespace

ULDBuildingDemolishComponent::ULDBuildingDemolishComponent()
{
	PrimaryComponentTick.bCanEverTick = false; // 事件+一次性定时器，不 Tick
}

ULDBuildingComponent* ULDBuildingDemolishComponent::GetBuilding() const
{
	const AActor* Owner = GetOwner();
	return Owner ? Owner->FindComponentByClass<ULDBuildingComponent>() : nullptr;
}

ULDInventoryComponent* ULDBuildingDemolishComponent::GetInventory() const
{
	const AActor* Owner = GetOwner();
	return Owner ? Owner->FindComponentByClass<ULDInventoryComponent>() : nullptr;
}

void ULDBuildingDemolishComponent::EnsureCollapseBinding()
{
	ULDBuildingComponent* Building = GetBuilding();
	if (BoundBuilding.Get() == Building)
	{
		return;
	}
	if (ULDBuildingComponent* Old = BoundBuilding.Get())
	{
		Old->OnPieceCollapsed.RemoveDynamic(
			this, &ULDBuildingDemolishComponent::HandlePieceCollapsed);
	}
	BoundBuilding = Building;
	if (Building)
	{
		Building->OnPieceCollapsed.AddUniqueDynamic(
			this, &ULDBuildingDemolishComponent::HandlePieceCollapsed);
	}
}

void ULDBuildingDemolishComponent::HandlePieceCollapsed(FGuid PieceId)
{
	// 只记录本组件执行拆除期间的连锁坍塌；被感染者打塌等外部
	// 坍塌不串进拆除结果。
	if (bCapturingCollapse)
	{
		CapturedCollapsedIds.AddUnique(PieceId);
	}
}

FGuid ULDBuildingDemolishComponent::TracePieceId(const FVector& Start,
	const FVector& Direction, FString& OutReason) const
{
	ULDBuildingComponent* Building = GetBuilding();
	if (!Building)
	{
		OutReason = TEXT("无建造组件");
		return FGuid();
	}
	UWorld* World = GetWorld();
	if (!World || Direction.IsNearlyZero())
	{
		OutReason = TEXT("瞄准方向无效");
		return FGuid();
	}
	FHitResult Hit;
	FCollisionQueryParams Params(SCENE_QUERY_STAT(LDDemolishTrace), false);
	if (AActor* Owner = GetOwner())
	{
		Params.AddIgnoredActor(Owner);
	}
	const FVector End = Start + Direction.GetSafeNormal() * TraceRange;
	if (!World->LineTraceSingleByChannel(Hit, Start, End, ECC_Visibility, Params))
	{
		OutReason = TEXT("未瞄准构件");
		return FGuid();
	}
	const ALDBuildPiece* Piece = Cast<ALDBuildPiece>(Hit.GetActor());
	if (!Piece)
	{
		OutReason = TEXT("未瞄准构件");
		return FGuid();
	}
	// Actor 位置对号记录：SpawnActorFor 以记录 Transform 生成，
	// 位置精确对应；取容差内最近记录（容差 < 半格，防串到邻件）。
	// 容差内无记录 = 关卡预置件（营地设施等），不在建造表内不可拆。
	const float Tolerance = FMath::Min(150.f, Building->GridSize * 0.5f);
	FGuid BestId;
	float BestDist = Tolerance;
	for (const FLDPlacedBuildRecord& Record : Building->GetPieces())
	{
		const float Dist = FVector::Dist(
			Piece->GetActorLocation(), Record.Transform.GetLocation());
		if (Dist <= BestDist)
		{
			BestDist = Dist;
			BestId = Record.Id;
		}
	}
	if (!BestId.IsValid())
	{
		OutReason = TEXT("该构件不可拆除（非自建）");
		return FGuid();
	}
	OutReason.Reset();
	return BestId;
}

TArray<FGuid> ULDBuildingDemolishComponent::SimulateWouldCollapse(
	ULDBuildingComponent* Building, FGuid TargetId) const
{
	TArray<FGuid> WouldCollapse;
	if (!Building)
	{
		return WouldCollapse;
	}
	const TArray<FLDPlacedBuildRecord> Pieces = Building->GetPieces();
	// 与 RecalculateIntegrity 同规则 BFS：地基为源（跳数 0），
	// 相邻结构件 +1（|Δ|<=GridSize 三轴），超过 MaxSupportHops
	// 不再传播；Prop 与定义丢失件不参与、不坍塌。唯一区别：
	// 目标件假装已拆除（不作源、不作中间节点）。
	TMap<FGuid, int32> Hops;
	TArray<FGuid> Frontier;
	for (const FLDPlacedBuildRecord& P : Pieces)
	{
		if (P.Id == TargetId)
		{
			continue;
		}
		const FLDBuildPieceDef* Def = Building->FindDef(P.PieceId);
		if (Def && Def->SnapType == ELDBuildSnapType::Foundation)
		{
			Hops.Add(P.Id, 0);
			Frontier.Add(P.Id);
		}
	}
	for (int32 Head = 0; Head < Frontier.Num(); ++Head)
	{
		const int32 CurHops = Hops[Frontier[Head]];
		if (CurHops >= Building->MaxSupportHops)
		{
			continue;
		}
		const FLDPlacedBuildRecord* Cur = Pieces.FindByPredicate(
			[&Frontier, Head](const FLDPlacedBuildRecord& P)
			{ return P.Id == Frontier[Head]; });
		if (!Cur)
		{
			continue;
		}
		for (const FLDPlacedBuildRecord& P : Pieces)
		{
			if (P.Id == TargetId || Hops.Contains(P.Id))
			{
				continue;
			}
			const FLDBuildPieceDef* Def = Building->FindDef(P.PieceId);
			if (!Def || Def->SnapType == ELDBuildSnapType::Prop)
			{
				continue;
			}
			const FVector D = P.Transform.GetLocation()
				- Cur->Transform.GetLocation();
			if (FMath::Abs(D.X) <= Building->GridSize
				&& FMath::Abs(D.Y) <= Building->GridSize
				&& FMath::Abs(D.Z) <= Building->GridSize)
			{
				Hops.Add(P.Id, CurHops + 1);
				Frontier.Add(P.Id);
			}
		}
	}
	for (const FLDPlacedBuildRecord& P : Pieces)
	{
		if (P.Id == TargetId)
		{
			continue;
		}
		const FLDBuildPieceDef* Def = Building->FindDef(P.PieceId);
		if (!Def || Def->SnapType == ELDBuildSnapType::Prop)
		{
			continue;
		}
		if (!Hops.Contains(P.Id))
		{
			WouldCollapse.Add(P.Id);
		}
	}
	return WouldCollapse;
}

void ULDBuildingDemolishComponent::ComputeRefundPlan(
	ULDBuildingComponent* Building, FGuid PieceId,
	TArray<FLDItemAmount>& OutTotalRefund,
	TArray<FLDItemAmount>& OutTopUp) const
{
	OutTotalRefund.Reset();
	OutTopUp.Reset();
	if (!Building)
	{
		return;
	}
	// 既有公式返还（造价 x 比例 x 血量比例取整，可能为 0）。
	TArray<FLDItemAmount> BaseRefund;
	Building->GetDemolishRefund(PieceId, BaseRefund);
	MergeAmounts(BaseRefund);
	OutTotalRefund = BaseRefund;
	if (!bTopUpRefundToHalfCost)
	{
		return;
	}
	FLDPlacedBuildRecord Record;
	if (!Building->GetRecordCopy(PieceId, Record))
	{
		return;
	}
	const FLDBuildPieceDef* Def = Building->FindDef(Record.PieceId);
	if (!Def)
	{
		return; // 定义丢失：无造价可算，只拆不返（既有口径）
	}
	// 目标返还：已投入材料（建造造价+累计升级造价，折扣后）
	// x 比例向下取整、每项至少 1；差额为补齐量。升级件拆
	// 掉 Stone/Scrap 投入同口径返，不白升。
	for (const FLDItemAmount& Cost :
		Building->GetInvestedCosts(*Def, Record.UpgradeTier))
	{
		if (Cost.ItemId.IsNone() || Cost.Count <= 0)
		{
			continue;
		}
		const int32 Desired = FMath::Max(1,
			FMath::FloorToInt(Cost.Count * Def->DemolishRefundRatio));
		const int32 Base = AmountOf(BaseRefund, Cost.ItemId);
		if (Desired > Base)
		{
			OutTopUp.Add(FLDItemAmount(Cost.ItemId, Desired - Base));
		}
	}
	MergeAmounts(OutTopUp);
	OutTotalRefund.Append(OutTopUp);
	MergeAmounts(OutTotalRefund);
}

bool ULDBuildingDemolishComponent::BuildPreview(FGuid PieceId,
	FLDDemolishPreview& OutPreview) const
{
	OutPreview = FLDDemolishPreview();
	ULDBuildingComponent* Building = GetBuilding();
	if (!Building)
	{
		OutPreview.Reason = TEXT("无建造组件");
		return false;
	}
	FLDPlacedBuildRecord Record;
	if (!Building->GetRecordCopy(PieceId, Record))
	{
		OutPreview.Reason = TEXT("构件不存在");
		return false;
	}
	const FLDBuildPieceDef* Def = Building->FindDef(Record.PieceId);
	OutPreview.bHasTarget = true;
	OutPreview.PieceId = Record.Id;
	OutPreview.PieceDefId = Record.PieceId;
	OutPreview.DisplayName = Def ? Def->DisplayName
		: FText::FromName(Record.PieceId);
	// 健康比例分母走档位上限（升级件耐久超基础上限，见
	// ULDBuildingComponent::GetPieceMaxHealth）
	const float PieceMaxHealth = Building->GetPieceMaxHealth(PieceId);
	OutPreview.HealthFrac = PieceMaxHealth > 0.f
		? FMath::Clamp(Record.Health / PieceMaxHealth, 0.f, 1.f) : 1.f;
	OutPreview.PieceLocation = Record.Transform.GetLocation();
	TArray<FLDItemAmount> TopUp;
	ComputeRefundPlan(Building, PieceId, OutPreview.Refund, TopUp);
	OutPreview.WouldCollapseIds = SimulateWouldCollapse(Building, PieceId);

	FString Reason;
	if (!Building->CanDemolishPiece(PieceId, Reason))
	{
		OutPreview.Reason = Reason; // 内容非空（储物箱/净水器/围栏/有猎物陷阱等）
		return true;
	}
	if (const AActor* Owner = GetOwner())
	{
		const float Dist2D = FVector::Dist2D(
			Owner->GetActorLocation(), OutPreview.PieceLocation);
		if (Dist2D > MaxDemolishDistance)
		{
			OutPreview.Reason = TEXT("距离太远，走近再拆除");
			return true;
		}
	}
	if (SupportPolicy == ELDDemolishSupportPolicy::BlockIfWouldCollapse
		&& !OutPreview.WouldCollapseIds.IsEmpty())
	{
		OutPreview.Reason = FString::Printf(
			TEXT("拆掉它会让 %d 件构件失去支撑坍塌，先拆上方构件"),
			OutPreview.WouldCollapseIds.Num());
		return true;
	}
	OutPreview.bCanDemolish = true;
	OutPreview.Reason.Reset();
	return true;
}

bool ULDBuildingDemolishComponent::GetPreviewByRay(const FVector& Start,
	const FVector& Direction, FLDDemolishPreview& OutPreview) const
{
	FString Reason;
	const FGuid Id = TracePieceId(Start, Direction, Reason);
	if (!Id.IsValid())
	{
		OutPreview = FLDDemolishPreview();
		OutPreview.Reason = Reason;
		return false;
	}
	return BuildPreview(Id, OutPreview);
}

bool ULDBuildingDemolishComponent::GetPreviewById(FGuid PieceId,
	FLDDemolishPreview& OutPreview) const
{
	return BuildPreview(PieceId, OutPreview);
}

bool ULDBuildingDemolishComponent::GetPreviewNearest(
	FLDDemolishPreview& OutPreview) const
{
	ULDBuildingComponent* Building = GetBuilding();
	const AActor* Owner = GetOwner();
	if (!Building || !Owner)
	{
		OutPreview = FLDDemolishPreview();
		OutPreview.Reason = TEXT("无建造组件");
		return false;
	}
	FGuid Id;
	float Dist = 0.f;
	if (!Building->FindNearestPiece(Owner->GetActorLocation(),
		MaxDemolishDistance, Id, Dist))
	{
		OutPreview = FLDDemolishPreview();
		OutPreview.Reason = TEXT("附近无构件");
		return false;
	}
	return BuildPreview(Id, OutPreview);
}

bool ULDBuildingDemolishComponent::ExecuteDemolish(FGuid PieceId,
	FLDDemolishResult& OutResult)
{
	OutResult = FLDDemolishResult();
	FLDDemolishPreview Preview;
	if (!BuildPreview(PieceId, Preview) || !Preview.bCanDemolish)
	{
		FailWith(Preview.Reason.IsEmpty()
			? TEXT("拆除失败：构件状态刚变化") : Preview.Reason, &OutResult);
		return false;
	}
	ULDBuildingComponent* Building = GetBuilding();
	ULDInventoryComponent* Inventory = GetInventory();
	TArray<FLDItemAmount> TotalRefund;
	TArray<FLDItemAmount> TopUp;
	ComputeRefundPlan(Building, PieceId, TotalRefund, TopUp);
	// 溢出差额基准：拆除前暂存量（返还装不下的部分会进暂存）。
	const TArray<FLDItemAmount> OverflowBefore = Inventory
		? Inventory->GetPendingOverflow() : TArray<FLDItemAmount>();

	EnsureCollapseBinding();
	CapturedCollapsedIds.Reset();
	bCapturingCollapse = true;
	const bool bDemolished = Building->DemolishPiece(PieceId);
	bCapturingCollapse = false;
	if (!bDemolished)
	{
		// 预览刚过又失败：多半状态被并发改动（箱子刚被塞东西等）。
		FailWith(TEXT("拆除失败：构件状态刚变化"), &OutResult);
		return false;
	}
	// 补齐差额（至少 1 口径）：GrantItems 装不下进暂存，不吞。
	if (Inventory && !TopUp.IsEmpty())
	{
		Inventory->GrantItems(TopUp);
	}

	OutResult.bSuccess = true;
	OutResult.PieceId = Preview.PieceId;
	OutResult.PieceDefId = Preview.PieceDefId;
	OutResult.DisplayName = Preview.DisplayName;
	OutResult.RefundGranted = TotalRefund;
	OutResult.CollapsedIds = CapturedCollapsedIds;
	OutResult.PieceLocation = Preview.PieceLocation;
	if (Inventory)
	{
		for (const FLDItemAmount& After : Inventory->GetPendingOverflow())
		{
			const int32 Delta = After.Count
				- AmountOf(OverflowBefore, After.ItemId);
			if (Delta > 0)
			{
				OutResult.OverflowToPending.Add(
					FLDItemAmount(After.ItemId, Delta));
			}
		}
		MergeAmounts(OutResult.OverflowToPending);
	}
	if (DemolishSound)
	{
		UGameplayStatics::PlaySoundAtLocation(this, DemolishSound,
			OutResult.PieceLocation);
	}
	OnDemolishFxRequested.Broadcast(OutResult.PieceLocation,
		OutResult.PieceDefId, OutResult.CollapsedIds.Num());
	OnDemolishCompleted.Broadcast(OutResult);
	UE_LOG(LogTemp, Log,
		TEXT("[LastDawn][Demolish] 已拆除 %s，返还 %d 项，溢出暂存 %d 项，连锁坍塌 %d 件"),
		*OutResult.PieceDefId.ToString(), OutResult.RefundGranted.Num(),
		OutResult.OverflowToPending.Num(), OutResult.CollapsedIds.Num());
	return true;
}

void ULDBuildingDemolishComponent::FailWith(const FString& Reason,
	FLDDemolishResult* OutResult)
{
	if (OutResult)
	{
		OutResult->bSuccess = false;
		OutResult->Reason = Reason;
	}
	OnDemolishFailed.Broadcast(Reason);
}

bool ULDBuildingDemolishComponent::TryDemolish(const FVector& Start,
	const FVector& Direction, FLDDemolishResult& OutResult)
{
	OutResult = FLDDemolishResult();
	FString Reason;
	const FGuid Id = TracePieceId(Start, Direction, Reason);
	if (!Id.IsValid())
	{
		FailWith(Reason, &OutResult);
		return false;
	}
	return ExecuteDemolish(Id, OutResult);
}

bool ULDBuildingDemolishComponent::TryDemolishById(FGuid PieceId,
	FLDDemolishResult& OutResult)
{
	return ExecuteDemolish(PieceId, OutResult);
}

bool ULDBuildingDemolishComponent::BeginHold(const FVector& Start,
	const FVector& Direction, FLDDemolishPreview& OutPreview)
{
	CancelHold();
	if (!GetPreviewByRay(Start, Direction, OutPreview)
		|| !OutPreview.bCanDemolish)
	{
		FailWith(OutPreview.Reason.IsEmpty()
			? TEXT("未瞄准构件") : OutPreview.Reason);
		return false;
	}
	return StartHold(OutPreview);
}

bool ULDBuildingDemolishComponent::BeginHoldById(FGuid PieceId,
	FLDDemolishPreview& OutPreview)
{
	CancelHold();
	if (!BuildPreview(PieceId, OutPreview) || !OutPreview.bCanDemolish)
	{
		FailWith(OutPreview.Reason.IsEmpty()
			? TEXT("构件不存在") : OutPreview.Reason);
		return false;
	}
	return StartHold(OutPreview);
}

bool ULDBuildingDemolishComponent::StartHold(const FLDDemolishPreview& Preview)
{
	UWorld* World = GetWorld();
	if (!World)
	{
		FailWith(TEXT("拆除失败：世界未就绪"));
		return false;
	}
	bHolding = true;
	HoldPieceId = Preview.PieceId;
	HoldStartTimeSeconds = World->GetTimeSeconds();
	World->GetTimerManager().SetTimer(HoldTimer, this,
		&ULDBuildingDemolishComponent::HandleHoldTimerFired,
		HoldDurationSeconds, false);
	OnHoldStarted.Broadcast(Preview);
	return true;
}

bool ULDBuildingDemolishComponent::RefreshHoldAim(const FVector& Start,
	const FVector& Direction)
{
	if (!bHolding)
	{
		return false;
	}
	FString Reason;
	const FGuid Id = TracePieceId(Start, Direction, Reason);
	if (Id != HoldPieceId)
	{
		CancelHold(); // 瞄丢/换目标：取消，防按住转身拆错件
		return false;
	}
	return true;
}

void ULDBuildingDemolishComponent::CancelHold()
{
	if (!bHolding)
	{
		return;
	}
	bHolding = false;
	if (UWorld* World = GetWorld())
	{
		World->GetTimerManager().ClearTimer(HoldTimer);
	}
	FLDDemolishPreview Preview;
	BuildPreview(HoldPieceId, Preview); // 目标可能已没，预览尽力而为
	HoldPieceId = FGuid();
	OnHoldCancelled.Broadcast(Preview);
}

float ULDBuildingDemolishComponent::GetHoldProgress() const
{
	if (!bHolding || HoldDurationSeconds <= 0.f)
	{
		return 0.f;
	}
	const UWorld* World = GetWorld();
	if (!World)
	{
		return 0.f;
	}
	return FMath::Clamp(static_cast<float>(
		(World->GetTimeSeconds() - HoldStartTimeSeconds)
		/ HoldDurationSeconds), 0.f, 1.f);
}

void ULDBuildingDemolishComponent::HandleHoldTimerFired()
{
	if (!bHolding)
	{
		return;
	}
	const FGuid Id = HoldPieceId;
	bHolding = false;
	HoldPieceId = FGuid();
	FLDDemolishResult Result;
	ExecuteDemolish(Id, Result); // 内含存在/可拆/距离复检
}

bool ULDBuildingDemolishComponent::ArmDemolishByRay(const FVector& Start,
	const FVector& Direction, FLDDemolishPreview& OutPreview)
{
	if (!GetPreviewByRay(Start, Direction, OutPreview)
		|| !OutPreview.bCanDemolish)
	{
		CancelArmed();
		FailWith(OutPreview.Reason.IsEmpty()
			? TEXT("未瞄准构件") : OutPreview.Reason);
		return false;
	}
	return ArmDemolishById(OutPreview.PieceId, OutPreview);
}

bool ULDBuildingDemolishComponent::ArmDemolishById(FGuid PieceId,
	FLDDemolishPreview& OutPreview)
{
	if (!BuildPreview(PieceId, OutPreview) || !OutPreview.bCanDemolish)
	{
		CancelArmed();
		FailWith(OutPreview.Reason.IsEmpty()
			? TEXT("构件不存在") : OutPreview.Reason);
		return false;
	}
	ArmedPieceId = PieceId;
	if (UWorld* World = GetWorld())
	{
		World->GetTimerManager().SetTimer(ArmTimer, this,
			&ULDBuildingDemolishComponent::HandleArmTimerFired,
			ArmTimeoutSeconds, false);
	}
	return true;
}

bool ULDBuildingDemolishComponent::ConfirmArmedDemolish(
	FLDDemolishResult& OutResult)
{
	OutResult = FLDDemolishResult();
	if (!ArmedPieceId.IsValid())
	{
		FailWith(TEXT("拆除待确认已失效，重新点拆除"), &OutResult);
		return false;
	}
	const FGuid Id = ArmedPieceId;
	CancelArmed();
	return ExecuteDemolish(Id, OutResult);
}

void ULDBuildingDemolishComponent::CancelArmed()
{
	ArmedPieceId = FGuid();
	if (UWorld* World = GetWorld())
	{
		World->GetTimerManager().ClearTimer(ArmTimer);
	}
}

void ULDBuildingDemolishComponent::HandleArmTimerFired()
{
	ArmedPieceId = FGuid(); // 超时自动解除待确认，不广播（HUD 下次刷新自然回正）
}

void ULDBuildingDemolishComponent::CancelAll()
{
	CancelHold();
	CancelArmed();
}

void ULDBuildingDemolishComponent::EndPlay(
	const EEndPlayReason::Type EndPlayReason)
{
	CancelAll();
	if (ULDBuildingComponent* Old = BoundBuilding.Get())
	{
		Old->OnPieceCollapsed.RemoveDynamic(
			this, &ULDBuildingDemolishComponent::HandlePieceCollapsed);
	}
	BoundBuilding.Reset();
	Super::EndPlay(EndPlayReason);
}

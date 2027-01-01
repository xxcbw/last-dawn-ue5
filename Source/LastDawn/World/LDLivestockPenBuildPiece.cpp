#include "World/LDLivestockPenBuildPiece.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/StaticMesh.h"
#include "Engine/World.h"
#include "World/LDLivestockPen.h"

DEFINE_LOG_CATEGORY_STATIC(LogLDLivestockPenBuildPiece, Log, All);

ALDLivestockPenBuildPiece::ALDLivestockPenBuildPiece()
{
	PrimaryActorTick.bCanEverTick = false; // 手机架构：无 Tick、无定时器

	// 旧单资源放置路径（ALDBuildPiece::TryPlace）的造价兜底；
	// 正式造价在建造构件表 LivestockPen 行（见 BuildCosts）
	CostResource = TEXT("Plank");
	CostAmount = 8;
	MaxHealth = BuildMaxHealth;
	Health = MaxHealth;

	// 继承 Mesh 只作标记用（BeginPlay 挂 Cube 后隐藏，见头文件
	// 类注释）：先关碰撞/阴影，防它挡 Interact 射线或进阴影图
	if (Mesh)
	{
		Mesh->SetCollisionEnabled(ECollisionEnabled::NoCollision);
		Mesh->SetCastShadow(false); // 默认均衡档阴影预算留给建筑/角色
		Mesh->SetVisibility(false);
	}
}

TArray<FLDItemAmount> ALDLivestockPenBuildPiece::BuildCosts()
{
	return {
		FLDItemAmount(TEXT("Plank"), 8), // 栅栏横杆+棚顶
		FLDItemAmount(TEXT("Wood"), 6),  // 四角立柱+食槽
		FLDItemAmount(TEXT("Fiber"), 4), // 绑扎
	};
}

FName ALDLivestockPenBuildPiece::DerivePenId(const FVector& Location)
{
	return FName(*FString::Printf(TEXT("LivestockPen_Built_%d_%d"),
		FMath::RoundToInt(Location.X / 10.f),
		FMath::RoundToInt(Location.Y / 10.f)));
}

void ALDLivestockPenBuildPiece::BeginPlay()
{
	Super::BeginPlay();
	// 给继承 Mesh 挂引擎 Cube 作「已有网格」标记：建造系统
	// SpawnActorFor 在 Spawn 后查 HasMesh()，无网格会套 Prop
	// 占位盒（120cm 实心盒堵栏中央）；挂上后隐藏，零渲染开销。
	// 加载失败静默（最坏退回占位盒，围栏数值照常运转）。
	if (Mesh && !Mesh->GetStaticMesh())
	{
		if (UStaticMesh* Cube = LoadObject<UStaticMesh>(
			nullptr, TEXT("/Engine/BasicShapes/Cube.Cube")))
		{
			Mesh->SetStaticMesh(Cube);
		}
		Mesh->SetVisibility(false);
		Mesh->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	}
	SpawnPen();
}

void ALDLivestockPenBuildPiece::EndPlay(const EEndPlayReason::Type EndPlayReason)
{
	// 拆除/坍塌/读档重建销毁包装件时连带销毁围栏本体，不留
	// 无主围栏继续产出或进存档（存货/动物的防吞靠拆除预检
	// CanDemolish 在拆除入口拦截，销毁路径本身不返还任何东西，
	// 防读档重建复制物品，同储物箱口径）。关卡卸载时本体可能
	// 已先销毁，弱引用判空即可。
	if (ALDLivestockPen* PenActor = Pen.Get())
	{
		if (!PenActor->IsActorBeingDestroyed())
		{
			PenActor->Destroy();
		}
		Pen.Reset();
	}
	Super::EndPlay(EndPlayReason);
}

void ALDLivestockPenBuildPiece::SpawnPen()
{
	if (Pen.IsValid())
	{
		return; // 重入保护：一个包装件只生成一栏
	}
	UWorld* World = GetWorld();
	if (!World)
	{
		return;
	}
	// Deferred Spawn：先写 PenId 再 FinishSpawning 触发本体
	// BeginPlay，保证存档收集/读档对号时 Id 已就位（本体
	// BeginPlay 不派生 Id，空 Id 不入档）。落点/朝向与包装件
	// 完全一致（建造吸附后的 Transform），空栏开局、初始饱食
	// 0，玩家抓/买动物入栏后喂食才产出（同营地预置栏玩法）。
	// AlwaysSpawn：落点已由建造重叠检查保证，不因贴墙判定失败
	ALDLivestockPen* PenActor = World->SpawnActorDeferred<ALDLivestockPen>(
		ALDLivestockPen::StaticClass(), GetActorTransform(), this,
		nullptr, ESpawnActorCollisionHandlingMethod::AlwaysSpawn);
	if (!PenActor)
	{
		UE_LOG(LogLDLivestockPenBuildPiece, Warning,
			TEXT("畜牧围栏建造件 %s 生成围栏本体失败（落点 %s），"
				"建造记录仍在、拆除可返还材料。"),
			*GetName(), *GetActorLocation().ToCompactString());
		return;
	}
	PenActor->PenId = DerivePenId(GetActorLocation());
	PenActor->FinishSpawning(GetActorTransform());
	Pen = PenActor;
}

bool ALDLivestockPenBuildPiece::CanDemolish() const
{
	const ALDLivestockPen* PenActor = Pen.Get();
	if (!PenActor)
	{
		return true; // 本体未生成/已销毁：无内容可吞，口径同储物箱未生成
	}
	return PenActor->GetAnimalCount() <= 0 &&
		PenActor->GetStoredYieldCount() <= 0;
}

FText ALDLivestockPenBuildPiece::GetDemolishBlockReason() const
{
	const ALDLivestockPen* PenActor = Pen.Get();
	if (!PenActor || CanDemolish())
	{
		return FText::GetEmpty();
	}
	if (PenActor->GetAnimalCount() > 0)
	{
		return FText::FromString(TEXT("围栏里还有动物，先移出再拆除"));
	}
	return FText::FromString(TEXT("围栏里还有待收获产出，先收获再拆除"));
}

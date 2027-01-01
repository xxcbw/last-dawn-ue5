#include "World/LDWatchtowerBuildPiece.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/StaticMesh.h"
#include "Engine/World.h"
#include "World/LDWatchtower.h"

DEFINE_LOG_CATEGORY_STATIC(LogLDWatchtowerBuildPiece, Log, All);

ALDWatchtowerBuildPiece::ALDWatchtowerBuildPiece()
{
	PrimaryActorTick.bCanEverTick = false; // 手机架构：无 Tick、无定时器

	// 旧单资源放置路径（ALDBuildPiece::TryPlace）的造价兜底；
	// 正式造价在建造构件表 Watchtower 行（见 BuildCosts）
	CostResource = TEXT("Plank");
	CostAmount = 14;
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

TArray<FLDItemAmount> ALDWatchtowerBuildPiece::BuildCosts()
{
	return ALDWatchtower::BuildCosts(); // 单源：Plank14/Wood10/Fiber4/Scrap2
}

FName ALDWatchtowerBuildPiece::DeriveWatchtowerId(const FVector& Location)
{
	// 与 ALDWatchtower::BeginPlay 空 Id 派生同公式，改一处须同步另一处
	return FName(*FString::Printf(TEXT("Watchtower_Built_%d_%d"),
		FMath::RoundToInt(Location.X / 10.f),
		FMath::RoundToInt(Location.Y / 10.f)));
}

void ALDWatchtowerBuildPiece::BeginPlay()
{
	Super::BeginPlay();
	// 给继承 Mesh 挂引擎 Cube 作「已有网格」标记：建造系统
	// SpawnActorFor 在 Spawn 后查 HasMesh()，无网格会套 Prop
	// 占位盒（120cm 实心盒堵塔下）；挂上后隐藏，零渲染开销。
	// 加载失败静默（最坏退回占位盒，警戒数值照常运转）。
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
	SpawnWatchtower();
	// 初始耐久对齐：建造系统 SpawnActorFor 随后经 SyncDurability
	// 把记录耐久（含熟练度增益上限）同步进来；此处先按包装件
	// 当前 Health 对齐，防塔本体以满血 400 抢先一拍警戒
	// （读档重生残血塔同理）。
	SyncDurability(Health, MaxHealth);
}

void ALDWatchtowerBuildPiece::EndPlay(const EEndPlayReason::Type EndPlayReason)
{
	// 拆除/坍塌/读档重建销毁包装件时连带销毁塔本体，不留无主
	// 塔继续警戒或进存档收集（销毁路径本身不返还任何东西，
	// 返还只走 DemolishPiece，防读档重建复制材料，同围栏口径）。
	// 关卡卸载时本体可能已先销毁，弱引用判空即可。
	if (ALDWatchtower* Tower = Watchtower.Get())
	{
		if (!Tower->IsActorBeingDestroyed())
		{
			Tower->Destroy();
		}
		Watchtower.Reset();
	}
	Super::EndPlay(EndPlayReason);
}

void ALDWatchtowerBuildPiece::SpawnWatchtower()
{
	if (Watchtower.IsValid())
	{
		return; // 重入保护：一个包装件只生成一座塔
	}
	UWorld* World = GetWorld();
	if (!World)
	{
		return;
	}
	// Deferred Spawn：先写 WatchtowerId 再 FinishSpawning 触发
	// 本体 BeginPlay（起 1Hz 警戒扫描），保证存档收集/读档对号
	// 时 Id 已就位。落点/朝向与包装件完全一致（建造吸附后的
	// Transform）。AlwaysSpawn：落点已由建造重叠检查保证。
	ALDWatchtower* Tower = World->SpawnActorDeferred<ALDWatchtower>(
		ALDWatchtower::StaticClass(), GetActorTransform(), this,
		nullptr, ESpawnActorCollisionHandlingMethod::AlwaysSpawn);
	if (!Tower)
	{
		UE_LOG(LogLDWatchtowerBuildPiece, Warning,
			TEXT("瞭望塔建造件 %s 生成塔本体失败（落点 %s），"
				"建造记录仍在、拆除可返还材料。"),
			*GetName(), *GetActorLocation().ToCompactString());
		return;
	}
	Tower->WatchtowerId = DeriveWatchtowerId(GetActorLocation());
	Tower->FinishSpawning(GetActorTransform());
	Watchtower = Tower;
}

void ALDWatchtowerBuildPiece::SyncDurability(float NewDurability,
	float DurabilityCeiling)
{
	// 上限只升不降（同探照灯口径）：熟练度增益绝对值重复同步
	// 幂等不叠乘；包装件与塔本体同写，GetEffectiveHealth 取
	// 包装件 Health 与塔 IsBroken 判定永不打架。
	MaxHealth = FMath::Max3(MaxHealth, DurabilityCeiling, NewDurability);
	Health = FMath::Clamp(NewDurability, 0.f, MaxHealth);
	if (ALDWatchtower* Tower = Watchtower.Get())
	{
		// 塔侧归零立即解除警报、修回 >0 下一拍恢复扫描
		// （ALDWatchtower::SyncDurability 内含）
		Tower->SyncDurability(Health, MaxHealth);
	}
}

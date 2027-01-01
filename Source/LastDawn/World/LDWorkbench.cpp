#include "World/LDWorkbench.h"
#include "Components/BoxComponent.h"
#include "Components/SceneComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/StaticMesh.h"
#include "Engine/World.h"
#include "GameFramework/Pawn.h"
#include "GameFramework/PlayerController.h"
#include "Kismet/GameplayStatics.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "Systems/LDCraftingComponent.h"
#include "TimerManager.h"
// FSoftObjectPath/TSoftObjectPtr 由自身头文件链传递包含（与工程内
// LDLootDrop/LDBuildingComponent 软引用用法一致）；单独 include
// UObject/SoftObjectPath.h 会触发审计白名单 WARN，故不加。

DEFINE_LOG_CATEGORY_STATIC(LogLDWorkbench, Log, All);

namespace
{
// 站类型默认网格约定路径：Kenney SurvivalKit（CC0，License.txt
// 在 Content/_ThirdParty/Kenney_SurvivalKit/）workbench 系列，
// 导入后路径按 import_cc0_assets.py SOURCE_RULES 推导（与
// LDLootDrop kSurvivalDir 同口径：Models/FBX format 消毒为
// Models/FBX_format、连字符消毒为下划线）。资产路径须带
// .资产名 后缀才能 LoadSynchronous 解析。
TSoftObjectPtr<UStaticMesh> DefaultStationMesh(ELDWorkbenchStationType Type)
{
	const TCHAR* Name = TEXT("workbench");
	if (Type == ELDWorkbenchStationType::Anvil) Name = TEXT("workbench_anvil");
	else if (Type == ELDWorkbenchStationType::Grind) Name = TEXT("workbench_grind");
	return TSoftObjectPtr<UStaticMesh>(FSoftObjectPath(FString::Printf(
		TEXT("/Game/Environment/Imported/Kenney_SurvivalKit/Models/FBX_format/%s.%s"),
		Name, Name)));
}

// 占位盒色（灰黄低饱和旧木色，末世感兜底、绝不白膜；FColor 为
// sRGB，构造 FLinearColor 时转线性，与 LDCropPlot 占位色同口径）。
// 正式网格不染色，此颜色只出现在无网格占位时。
FLinearColor PlaceholderColor() { return FLinearColor(FColor(122, 102, 78)); }
} // namespace

ALDWorkbench::ALDWorkbench()
{
	PrimaryActorTick.bCanEverTick = false; // 手机架构：1Hz 定时器，不开 Tick

	Root = CreateDefaultSubobject<USceneComponent>(TEXT("Root"));
	RootComponent = Root;

	BenchMesh = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("BenchMesh"));
	BenchMesh->SetupAttachment(Root);
	BenchMesh->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	// 网格在 BeginPlay 按软引用解析（或蓝图/关卡直接指定），
	// 构造期不加载资产（CDO 构造不该拉 Cook 内容）

	HitBox = CreateDefaultSubobject<UBoxComponent>(TEXT("HitBox"));
	HitBox->SetupAttachment(Root);
	// 台体约 180×90×95cm：盒体罩住台面供射线命中与防穿台，
	// 不挡感染者/战斗射线（工作台不是掩体，与菜园土垄口径一致，
	// 只多挡 Pawn 防玩家穿模站进台子里）
	HitBox->InitBoxExtent(FVector(90.f, 45.f, 47.5f));
	HitBox->SetRelativeLocation(FVector(0.f, 0.f, 47.5f));
	HitBox->SetCollisionEnabled(ECollisionEnabled::QueryOnly);
	HitBox->SetCollisionObjectType(ECC_WorldStatic);
	HitBox->SetCollisionResponseToAllChannels(ECR_Ignore);
	HitBox->SetCollisionResponseToChannel(ECC_Visibility, ECR_Block);
	HitBox->SetCollisionResponseToChannel(ECC_Pawn, ECR_Block);
}

void ALDWorkbench::BeginPlay()
{
	Super::BeginPlay();
	ResolveBenchVisual();
	GetWorldTimerManager().SetTimer(CheckTimer, this, &ALDWorkbench::ProximityCheck,
		CheckInterval, /*bLoop=*/true, /*FirstDelay=*/0.5f);
	ProximityCheck(); // 立即登记一次：玩家生在台边时不等第一拍
}

void ALDWorkbench::EndPlay(const EEndPlayReason::Type EndPlayReason)
{
	GetWorldTimerManager().ClearTimer(CheckTimer);
	// 尽力清掉站登记，防制作组件留着已销毁工作台的标记
	if (bPlayerStationNotified)
	{
		if (APlayerController* PC = UGameplayStatics::GetPlayerController(this, 0))
		{
			SetStationNotified(false, PC->GetPawn());
		}
	}
	Super::EndPlay(EndPlayReason);
}

FName ALDWorkbench::WorkbenchStationTag()
{
	static const FName Tag(TEXT("Workbench"));
	return Tag;
}

FName ALDWorkbench::GetStationTag() const
{
	// 三种站类型当前都映射 "Workbench"（配方 RequiredStation
	// 同名）；将来独立站配方出现时在此按 StationType 分开，
	// 静态口 WorkbenchStationTag 届时须同步分开（见头文件）。
	return WorkbenchStationTag();
}

bool ALDWorkbench::Interact(AActor* Interactor)
{
	AActor* Who = Interactor;
	if (!Who)
	{
		Who = UGameplayStatics::GetPlayerPawn(this, 0);
	}
	if (!Who)
	{
		return false;
	}
	if (FVector::Dist2D(Who->GetActorLocation(), GetActorLocation()) > InteractRange)
	{
		return false; // 与 NPC/菜园 Interact 同口径：距离校验在被交互方
	}
	// 立即登记站标记：面板随即打开时高级配方已解锁，不等 1Hz 下一拍；
	// 离开半径后由 ProximityCheck 注销
	SetStationNotified(true, Who);
	OnWorkbenchUsed.Broadcast(this, Who);
	return true;
}

FText ALDWorkbench::GetInteractPrompt() const
{
	return FText::FromString(TEXT("使用工作台"));
}

void ALDWorkbench::ProximityCheck()
{
	APlayerController* PC = UGameplayStatics::GetPlayerController(this, 0);
	APawn* Pawn = PC ? PC->GetPawn() : nullptr;
	if (!Pawn)
	{
		return; // 无玩家 Pawn（主菜单/过场）保持现状，下一拍再查
	}
	const float Dist = FVector::Dist2D(Pawn->GetActorLocation(), GetActorLocation());
	SetStationNotified(Dist <= StationRadius, Pawn);
}

void ALDWorkbench::SetStationNotified(bool bNotified, AActor* PlayerActor)
{
	if (bNotified == bPlayerStationNotified)
	{
		return;
	}
	bPlayerStationNotified = bNotified;
	if (PlayerActor)
	{
		if (ULDCraftingComponent* Crafting =
			PlayerActor->FindComponentByClass<ULDCraftingComponent>())
		{
			Crafting->SetNearbyStation(GetStationTag(), bNotified);
		}
	}
}

void ALDWorkbench::ResolveBenchVisual()
{
	if (!BenchMesh || BenchMesh->GetStaticMesh())
	{
		return; // 蓝图/关卡已指定正式网格：以其为准，不覆盖不缩放
	}
	const TSoftObjectPtr<UStaticMesh> SoftMesh =
		StationMesh.IsNull() ? DefaultStationMesh(StationType) : StationMesh;
	UStaticMesh* Resolved = SoftMesh.LoadSynchronous();
	if (Resolved)
	{
		BenchMesh->SetStaticMesh(Resolved);
		// 按包围盒最大边归一化到 TargetWidthCm（不猜 FBX 导入
		// 单位，与 LDLootDrop 同口径）；底面贴地：原点在底部时
		// 偏移为 0、居中时抬半高。包围盒退化时缩放回退 1。
		const FBoxSphereBounds Bounds = Resolved->GetBounds();
		const float MaxDim = Bounds.BoxExtent.GetMax() * 2.f;
		if (MaxDim > 1.f)
		{
			const float Scale = FMath::Clamp(TargetWidthCm / MaxDim, 0.01f, 50.f);
			BenchMesh->SetRelativeScale3D(FVector(Scale));
			BenchMesh->SetRelativeLocation(FVector(
				0.f, 0.f, (Bounds.BoxExtent.Z - Bounds.Origin.Z) * Scale));
		}
		return;
	}
	// 正式网格待换：软引用网格未导入/未 Cook 进包时回退归一化
	// 占位盒（引擎 Cube 100cm 边长拉成 180×90×95cm 台体）+
	// 灰黄低饱和染色，不隐形不白膜；跑 import_cc0_assets.py
	// 导入 SurvivalKit 后自动走上面的正式网格分支
	UE_LOG(LogLDWorkbench, Warning,
		TEXT("工作台 %s 网格载入失败（%s），回退占位盒；请确认已跑 import_cc0_assets.py 导入 Kenney_SurvivalKit 且资产已 Cook 进包"),
		*GetName(), *SoftMesh.ToSoftObjectPath().ToString());
	if (UStaticMesh* Cube = LoadObject<UStaticMesh>(
			nullptr, TEXT("/Engine/BasicShapes/Cube.Cube")))
	{
		BenchMesh->SetStaticMesh(Cube);
		BenchMesh->SetRelativeScale3D(FVector(1.8f, 0.9f, 0.95f));
		BenchMesh->SetRelativeLocation(FVector(0.f, 0.f, 47.5f));
		// 占位色写入（动态材质实例同名参数全写，与 LDCropPlot
		// ApplyPlaceholderTint 同口径；MID 只建一次）
		if (!PlaceholderTintMaterial)
		{
			PlaceholderTintMaterial = BenchMesh->CreateDynamicMaterialInstance(0);
		}
		if (PlaceholderTintMaterial)
		{
			const FLinearColor Color = PlaceholderColor();
			PlaceholderTintMaterial->SetVectorParameterValue(TEXT("Color"), Color);
			PlaceholderTintMaterial->SetVectorParameterValue(TEXT("BaseColor"), Color);
			PlaceholderTintMaterial->SetVectorParameterValue(TEXT("Tint"), Color);
		}
	}
}

#include "World/LDFishingSpot.h"
#include "Components/BoxComponent.h"
#include "Components/SceneComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/StaticMesh.h"
#include "Engine/World.h"
#include "GameFramework/Pawn.h"
#include "Kismet/GameplayStatics.h"
#include "Systems/LDSkillComponent.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "TimerManager.h"

DEFINE_LOG_CATEGORY_STATIC(LogLDFishingSpot, Log, All);

namespace
{
	// 占位色（灰黄低饱和，末世感兜底；FColor 为 sRGB，构造
	// FLinearColor 时转线性，与 LDCropPlot 占位色同口径）。正式
	// 网格不染色，这些颜色只出现在无网格占位时。咬钩锈橙是全场
	// 唯一暖色强调，隔着水岸也看得出浮标动了。
	FLinearColor PostColor() { return FLinearColor(FColor(110, 88, 60)); }    // 旧木桩
	FLinearColor LineColor() { return FLinearColor(FColor(160, 146, 116)); }  // 麻线
	FLinearColor BuoyIdleColor() { return FLinearColor(FColor(150, 138, 96)); }    // 空闲灰黄
	FLinearColor BuoyWaitingColor() { return FLinearColor(FColor(122, 106, 70)); } // 等待浑水土黄
	FLinearColor BuoyBitingColor() { return FLinearColor(FColor(196, 110, 56)); }  // 咬钩锈橙
}

ALDFishingSpot::ALDFishingSpot()
{
	PrimaryActorTick.bCanEverTick = false; // 手机架构：一次性定时器，不开 Tick

	Root = CreateDefaultSubobject<USceneComponent>(TEXT("Root"));
	RootComponent = Root;

	PostMesh = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("PostMesh"));
	PostMesh->SetupAttachment(Root);
	PostMesh->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	PostMesh->SetCastShadow(false); // 默认均衡档阴影预算留给建筑/角色
	// 网格在蓝图子类/关卡实例指定，未指定时 BeginPlay 挂 Cube 占位

	BuoyMesh = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("BuoyMesh"));
	BuoyMesh->SetupAttachment(Root);
	BuoyMesh->SetCollisionEnabled(ECollisionEnabled::NoCollision); // 不挡交互射线与移动
	BuoyMesh->SetCastShadow(false);
	BuoyMesh->SetMobility(EComponentMobility::Movable); // 咬钩放大需 Movable

	LineMesh = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("LineMesh"));
	LineMesh->SetupAttachment(Root);
	LineMesh->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	LineMesh->SetCastShadow(false);

	HitBox = CreateDefaultSubobject<UBoxComponent>(TEXT("HitBox"));
	HitBox->SetupAttachment(Root);
	// 盒体罩住木桩供射线命中与防穿桩（浮标在水面方向不罩，站岸边
	// 瞄木桩即可交互）；不挡感染者/战斗射线，钓点不是掩体
	HitBox->InitBoxExtent(FVector(45.f, 45.f, 70.f));
	HitBox->SetRelativeLocation(FVector(0.f, 0.f, 70.f));
	HitBox->SetCollisionEnabled(ECollisionEnabled::QueryOnly);
	HitBox->SetCollisionObjectType(ECC_WorldStatic);
	HitBox->SetCollisionResponseToAllChannels(ECR_Ignore);
	HitBox->SetCollisionResponseToChannel(ECC_Visibility, ECR_Block);
	HitBox->SetCollisionResponseToChannel(ECC_Pawn, ECR_Block);
}

void ALDFishingSpot::BeginPlay()
{
	Super::BeginPlay();
	EnsurePlaceholderMeshes();
	// 咬钩放大基准：正式浮标以蓝图/关卡摆好的初始缩放为准，
	// 占位 Sphere 的基准已在 EnsurePlaceholderMeshes 里设好尺寸
	BaseBuoyScale = BuoyMesh ? BuoyMesh->GetRelativeScale3D() : FVector::OneVector;
	RefreshVisual();
}

void ALDFishingSpot::EndPlay(const EEndPlayReason::Type EndPlayReason)
{
	GetWorldTimerManager().ClearTimer(BiteTimer);
	GetWorldTimerManager().ClearTimer(EscapeTimer);
	Super::EndPlay(EndPlayReason);
}

bool ALDFishingSpot::Interact(AActor* Interactor)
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
		return false; // 与菜园/工作台 Interact 同口径：距离校验在被交互方
	}

	switch (State)
	{
	case ELDFishingState::Idle:
	{
		Fisher = Who;
		SetState(ELDFishingState::Waiting);
		const float WaitSeconds = FMath::FRandRange(
			FMath::Max(MinWaitSeconds, 0.1f),
			FMath::Max(MaxWaitSeconds, MinWaitSeconds));
		GetWorldTimerManager().SetTimer(BiteTimer, this,
			&ALDFishingSpot::HandleBiteTimer, WaitSeconds, /*bLoop=*/false);
		OnFishingStarted.Broadcast(this, Who);
		OnFishingPrompt.Broadcast(this,
			FText::FromString(TEXT("抛竿入水，等待咬钩…")));
		return true;
	}
	case ELDFishingState::Waiting:
		if (Fisher.Get() != Who)
		{
			return false; // 钓点正被占用（单机口径下只防误触）
		}
		// 提前收竿取消：无渔获，立即回空闲可再抛
		ResetToIdle();
		OnFishingEscaped.Broadcast(this, Who);
		OnFishingPrompt.Broadcast(this,
			FText::FromString(TEXT("收竿了，什么也没钓到")));
		return true;
	case ELDFishingState::Biting:
	{
		if (Fisher.Get() != Who)
		{
			return false;
		}
		const FLDFishingCatchResult Result = RollCatch();
		// 先回空闲再广播：监听方入包/播演出时查到的已是空闲，
		// 重入调 Interact 只会开始新一竿，不会二次收同一竿
		ResetToIdle();
		OnFishingCaught.Broadcast(this, Who, Result);
		OnFishingPrompt.Broadcast(this, FText::Format(
			Result.Tier == ELDFishingCatchTier::Junk
				? FText::FromString(TEXT("捞上一件杂物 x{0}"))
				: Result.Tier == ELDFishingCatchTier::BigFish
					? FText::FromString(TEXT("大鱼上钩！生鱼 x{0}"))
					: FText::FromString(TEXT("钓到小鱼，生鱼 x{0}")),
			FText::AsNumber(Result.Count)));
		return true;
	}
	}
	return false;
}

FText ALDFishingSpot::GetInteractPrompt() const
{
	switch (State)
	{
	case ELDFishingState::Idle:
		return FText::FromString(TEXT("垂钓"));
	case ELDFishingState::Waiting:
		return FText::FromString(TEXT("等待咬钩…再按收竿"));
	case ELDFishingState::Biting:
		return FText::FromString(TEXT("咬钩了！快收竿"));
	}
	return FText::GetEmpty();
}

void ALDFishingSpot::CancelFishing()
{
	ResetToIdle();
}

void ALDFishingSpot::HandleBiteTimer()
{
	if (State != ELDFishingState::Waiting)
	{
		return; // 已被取消/收竿，过期定时器不动作
	}
	AActor* Who = Fisher.Get();
	// 垂钓者失效（死亡重生换 Pawn/被销毁）或走远：自动取消本竿，
	// 不隔空进入咬钩窗口等人回来收（提示只发给还在场的人看）
	if (!Who || FVector::Dist2D(Who->GetActorLocation(), GetActorLocation())
		> FMath::Max(CancelDistance, InteractRange))
	{
		ResetToIdle();
		if (Who)
		{
			OnFishingEscaped.Broadcast(this, Who);
			OnFishingPrompt.Broadcast(this,
				FText::FromString(TEXT("离钓点太远，收竿了")));
		}
		return;
	}
	SetState(ELDFishingState::Biting);
	GetWorldTimerManager().SetTimer(EscapeTimer, this,
		&ALDFishingSpot::HandleEscapeTimer,
		FMath::Max(BiteWindowSeconds, 0.1f), /*bLoop=*/false);
	OnFishingBite.Broadcast(this, Who);
	OnFishingPrompt.Broadcast(this,
		FText::FromString(TEXT("咬钩了！快按交互收竿")));
}

void ALDFishingSpot::HandleEscapeTimer()
{
	if (State != ELDFishingState::Biting)
	{
		return; // 已收竿，过期定时器不动作
	}
	AActor* Who = Fisher.Get();
	ResetToIdle();
	OnFishingEscaped.Broadcast(this, Who);
	OnFishingPrompt.Broadcast(this,
		FText::FromString(TEXT("脱钩了，鱼跑了…")));
}

void ALDFishingSpot::SetState(ELDFishingState NewState)
{
	State = NewState;
	RefreshVisual();
}

void ALDFishingSpot::ResetToIdle()
{
	if (UWorld* World = GetWorld())
	{
		World->GetTimerManager().ClearTimer(BiteTimer);
		World->GetTimerManager().ClearTimer(EscapeTimer);
	}
	Fisher.Reset();
	SetState(ELDFishingState::Idle);
}

FLDFishingCatchResult ALDFishingSpot::RollCatch() const
{
	FLDFishingCatchResult Result;
	const float Roll = FMath::FRand(); // [0,1)
	float BigChance = FMath::Clamp(BigFishChance01, 0.f, 1.f);
	// 钓鱼熟练度增益：大鱼概率 +1%/级（10级 +9 个百分点），
	// 按垂钓者当时等级在收竿掷档位时一次算定。增益为 0（1级/
	// 无技能组件/垂钓者失效）时不触碰原概率恒等；有增益时
	// 封顶 0.95（原概率本身更高时不反降，封顶取两者较大）。
	if (AActor* Who = Fisher.Get())
	{
		if (const ULDSkillComponent* Skills =
			Who->FindComponentByClass<ULDSkillComponent>())
		{
			const float Bonus = Skills->GetFishingBigFishChanceBonus();
			if (Bonus > 0.f)
			{
				BigChance = FMath::Clamp(BigChance + Bonus, 0.f,
					FMath::Max(0.95f, BigChance));
			}
		}
	}
	const float JunkChance = FMath::Clamp(JunkChance01, 0.f, 1.f - BigChance);
	if (Roll < BigChance)
	{
		Result.Tier = ELDFishingCatchTier::BigFish;
		Result.ItemId = FishItemId;
		Result.Count = FMath::Max(BigFishCount, 1);
	}
	else if (Roll < BigChance + JunkChance)
	{
		Result.Tier = ELDFishingCatchTier::Junk;
		Result.ItemId = JunkItemId;
		Result.Count = FMath::Max(JunkCount, 1);
	}
	else
	{
		Result.Tier = ELDFishingCatchTier::SmallFish;
		Result.ItemId = FishItemId;
		Result.Count = FMath::Max(SmallFishCount, 1);
	}
	return Result;
}

void ALDFishingSpot::EnsurePlaceholderMeshes()
{
	// 引擎内置 Cube/Sphere（100cm，与 LDCropPlot 占位同口径）：
	// 正式网格未导入/未指定时仍有木桩+浮标+钓线实体与状态色，
	// 不隐形不白膜。加载失败静默（垂钓数值照常运转）。
	auto LoadShape = [](const TCHAR* Path) -> UStaticMesh*
	{
		return LoadObject<UStaticMesh>(nullptr, Path);
	};
	if (PostMesh && !PostMesh->GetStaticMesh())
	{
		if (UStaticMesh* Mesh = LoadShape(TEXT("/Engine/BasicShapes/Cube.Cube")))
		{
			PostMesh->SetStaticMesh(Mesh);
			// 木桩占位约 18x18x110cm，顶面约 110cm 高，略向水面倾
			PostMesh->SetRelativeScale3D(FVector(0.18f, 0.18f, 1.1f));
			PostMesh->SetRelativeLocation(FVector(0.f, 0.f, 55.f));
			PostMesh->SetRelativeRotation(FRotator(-8.f, 0.f, 0.f));
			bPostPlaceholder = true;
			ApplyPlaceholderTint(PostTintMaterial, PostMesh, PostColor());
		}
	}
	if (BuoyMesh && !BuoyMesh->GetStaticMesh())
	{
		if (UStaticMesh* Mesh = LoadShape(TEXT("/Engine/BasicShapes/Sphere.Sphere")))
		{
			BuoyMesh->SetStaticMesh(Mesh);
			// 浮标占位约 35cm 球，摆在本地 +X（朝水面）140cm 处、
			// 半浮水面；关卡 yaw 朝河湾时即落在水里
			BuoyMesh->SetRelativeScale3D(FVector(0.35f));
			BuoyMesh->SetRelativeLocation(FVector(140.f, 0.f, 18.f));
			bBuoyPlaceholder = true;
		}
	}
	if (LineMesh && !LineMesh->GetStaticMesh())
	{
		if (UStaticMesh* Mesh = LoadShape(TEXT("/Engine/BasicShapes/Cube.Cube")))
		{
			LineMesh->SetStaticMesh(Mesh);
			// 钓线占位：桩顶 (0,0,110) 到浮标 (140,0,25) 的细长盒，
			// 长约 164cm、俯角约 -31 度，中点 (70,0,67.5)
			LineMesh->SetRelativeScale3D(FVector(1.64f, 0.03f, 0.03f));
			LineMesh->SetRelativeLocation(FVector(70.f, 0.f, 67.5f));
			LineMesh->SetRelativeRotation(FRotator(-31.f, 0.f, 0.f));
			bLinePlaceholder = true;
			ApplyPlaceholderTint(LineTintMaterial, LineMesh, LineColor());
		}
	}
}

void ALDFishingSpot::RefreshVisual()
{
	if (!BuoyMesh)
	{
		return;
	}
	// 咬钩放大 1.5 倍（正式/占位共用）；颜色只染占位浮标，
	// 正式网格不染色（咬钩提示靠放大 + OnFishingBite 委托）
	const float ScaleFactor = State == ELDFishingState::Biting ? 1.5f : 1.f;
	BuoyMesh->SetRelativeScale3D(BaseBuoyScale * ScaleFactor);
	if (bBuoyPlaceholder)
	{
		ApplyPlaceholderTint(BuoyTintMaterial, BuoyMesh,
			State == ELDFishingState::Biting ? BuoyBitingColor()
			: State == ELDFishingState::Waiting ? BuoyWaitingColor()
			: BuoyIdleColor());
	}
}

void ALDFishingSpot::ApplyPlaceholderTint(UMaterialInstanceDynamic*& Mid,
	UStaticMeshComponent* Mesh, const FLinearColor& Color)
{
	if (!Mesh)
	{
		return;
	}
	if (!Mid)
	{
		// 占位形状自带 BasicShapeMaterial（Color 参数）；MID 只建
		// 一次缓存复用，后续只改参数，不每状态新建材质（手机内存）
		Mid = Mesh->CreateDynamicMaterialInstance(0);
	}
	if (Mid)
	{
		// 同名参数全写：BasicShapeMaterial 认 Color，带
		// BaseColor/Tint 参数的母材质也生效，无同名参数则无-op
		// （与 LDCropPlot 占位色调同口径）
		Mid->SetVectorParameterValue(TEXT("Color"), Color);
		Mid->SetVectorParameterValue(TEXT("BaseColor"), Color);
		Mid->SetVectorParameterValue(TEXT("Tint"), Color);
	}
}

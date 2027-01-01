#include "World/LDClayPot.h"
#include "Components/BoxComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/StaticMesh.h"
#include "Engine/World.h"
#include "GameFramework/Pawn.h"
#include "Kismet/GameplayStatics.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "Systems/LDSaveSubsystem.h"
#include "TimerManager.h"

DEFINE_LOG_CATEGORY_STATIC(LogLDClayPot, Log, All);

namespace
{
// 占位拼装色（赭褐/灰黄低饱和末世色，绝不白膜；FColor 为
// sRGB，构造 FLinearColor 时转线性，与陶器坊占位色同口径）。
// 正式石座网格不染色，拼装件是常驻件恒染色。
FLinearColor BasePlaceholderColor() { return FLinearColor(FColor(104, 96, 84)); }  // 石座灰褐
FLinearColor PotBellyColor() { return FLinearColor(FColor(140, 96, 64)); }         // 罐腹赭褐
FLinearColor PotBellyBrokenColor() { return FLinearColor(FColor(96, 66, 46)); }    // 破损罐腹深褐
FLinearColor PotShoulderColor() { return FLinearColor(FColor(132, 90, 60)); }      // 罐肩（向上渐深）
FLinearColor PotNeckColor() { return FLinearColor(FColor(124, 84, 56)); }          // 罐颈
FLinearColor PotRimColor() { return FLinearColor(FColor(116, 78, 52)); }           // 罐口
FLinearColor PotHandleColor() { return FLinearColor(FColor(108, 72, 50)); }        // 双耳
FLinearColor LidColor() { return FLinearColor(FColor(102, 84, 62)); }               // 木盖旧木
FLinearColor SaltCrustColor() { return FLinearColor(FColor(198, 190, 170)); }      // 罐口盐霜（腌制中）
FLinearColor SaltCrustPausedColor() { return FLinearColor(FColor(150, 140, 124)); } // 破损暂停盐霜受潮转暗
FLinearColor WaterLevelColor() { return FLinearColor(FColor(96, 118, 128)); }      // 水位条灰蓝（低饱和）
FLinearColor ReadyStripColor() { return FLinearColor(FColor(112, 72, 48)); }       // 肉干条暗褐
FLinearColor CrackColor() { return FLinearColor(FColor(30, 24, 20)); }              // 裂纹深色

// 布局表件名 -> 占位色（本体染色用；ghost 统一套绿/红
// 材质不读此表）。未知件名回退石座色不崩。
FLinearColor ColorForPart(const FName& PartName)
{
	if (PartName == FName(TEXT("PotBelly")))
	{
		return PotBellyColor();
	}
	if (PartName == FName(TEXT("PotShoulder")))
	{
		return PotShoulderColor();
	}
	if (PartName == FName(TEXT("PotNeck")))
	{
		return PotNeckColor();
	}
	if (PartName == FName(TEXT("PotRim")))
	{
		return PotRimColor();
	}
	if (PartName == FName(TEXT("HandleL"))
		|| PartName == FName(TEXT("HandleR")))
	{
		return PotHandleColor();
	}
	return BasePlaceholderColor();
}
} // namespace

TArray<FLDItemAmount> ALDClayPot::BuildCosts()
{
	// 两只陶罐拼一口大罐、木板做木盖/木架。Id 实查物品表：
	// ClayPot 陶罐、Plank 木板均存在。
	return { FLDItemAmount(TEXT("ClayPot"), 2),
		FLDItemAmount(TEXT("Plank"), 2) };
}

const TArray<FLDPreviewPartLayout>& ALDClayPot::GetPlaceholderPartLayouts()
{
	// 静态表只建一次：本体构造与建造 ghost 共用。正面朝
	// +X（水位条/裂纹条在 +X 面）：石座、大肚罐腹、收分
	// 罐肩/罐颈/罐口、双耳。Cube 100cm 边长缩放口径。
	// BaseSlab 为石座，本体走继承的 Mesh 组件（见构造），
	// ghost 按整表拼池内件形状一致。木盖/盐霜/水位条/肉干
	// 条/裂纹条不在表内（空罐无内容，预览与实放一致）。
	static const TArray<FLDPreviewPartLayout> Layouts = []()
	{
		TArray<FLDPreviewPartLayout> Table;
		auto Add = [&Table](const TCHAR* Name, const FVector& Location,
			const FVector& Scale,
			const FRotator& Rotation = FRotator::ZeroRotator)
		{
			FLDPreviewPartLayout Layout;
			Layout.PartName = FName(Name);
			Layout.Location = Location;
			Layout.Scale = Scale;
			Layout.Rotation = Rotation;
			Table.Add(Layout);
		};
		// 石座约 90x90x10cm，座心高 5cm
		Add(TEXT("BaseSlab"), FVector(0.f, 0.f, 5.f),
			FVector(0.9f, 0.9f, 0.1f));
		// 罐腹约 68x68x42cm，腹心高 31cm（座上起罐，大肚
		// 示意容积；整罐约 96cm 高，占地远小于陶器坊/储水罐）
		Add(TEXT("PotBelly"), FVector(0.f, 0.f, 31.f),
			FVector(0.68f, 0.68f, 0.42f));
		// 罐肩约 52x52x22cm，肩心高 63cm（收分示意）
		Add(TEXT("PotShoulder"), FVector(0.f, 0.f, 63.f),
			FVector(0.52f, 0.52f, 0.22f));
		// 罐颈约 38x38x14cm，颈心高 81cm
		Add(TEXT("PotNeck"), FVector(0.f, 0.f, 81.f),
			FVector(0.38f, 0.38f, 0.14f));
		// 罐口约 46x46x8cm，口心高 92cm（口沿外翻一圈）
		Add(TEXT("PotRim"), FVector(0.f, 0.f, 92.f),
			FVector(0.46f, 0.46f, 0.08f));
		// 双耳约 10x14x18cm，罐肩两侧提耳
		Add(TEXT("HandleL"), FVector(0.f, -38.f, 58.f),
			FVector(0.1f, 0.14f, 0.18f));
		Add(TEXT("HandleR"), FVector(0.f, 38.f, 58.f),
			FVector(0.1f, 0.14f, 0.18f));
		return Table;
	}();
	return Layouts;
}

ALDClayPot::ALDClayPot()
{
	PrimaryActorTick.bCanEverTick = false; // 手机架构：低频定时器，不开 Tick

	// 旧单资源放置路径（ALDBuildPiece::TryPlace）的造价兜底；
	// 正式造价建议 BuildCosts()（陶罐+木板），建造表集成时登记
	CostResource = TEXT("ClayPot");
	CostAmount = 2;
	MaxHealth = SuggestedMaxHealth;
	Health = MaxHealth;

	// 石座走继承的 Mesh 组件（建造 ghost 预览/占位盒口径与之
	// 对齐）；本类无碰撞，交互与防穿靠 HitBox（同陶器坊口径）
	if (Mesh)
	{
		Mesh->SetCollisionEnabled(ECollisionEnabled::NoCollision);
		Mesh->SetCastShadow(false); // 默认均衡档阴影预算留给建筑/角色
	}

	// 拼装件走共享布局表（与建造 ghost 实形同表，见
	// GetPlaceholderPartLayouts）：BaseSlab 落到继承的
	// Mesh（位置/缩放按布局表），其余进 AssemblyParts。
	// 蓝图指定正式石座网格时 BeginPlay 不覆盖 Mesh。
	for (const FLDPreviewPartLayout& Layout : GetPlaceholderPartLayouts())
	{
		if (Layout.PartName == FName(TEXT("BaseSlab")))
		{
			if (Mesh)
			{
				Mesh->SetRelativeLocation(Layout.Location);
				Mesh->SetRelativeScale3D(Layout.Scale);
				Mesh->SetRelativeRotation(Layout.Rotation);
			}
			continue;
		}
		UStaticMeshComponent* Part =
			CreateDefaultSubobject<UStaticMeshComponent>(*Layout.PartName.ToString());
		Part->SetupAttachment(RootComponent);
		Part->SetRelativeLocation(Layout.Location);
		Part->SetRelativeScale3D(Layout.Scale);
		Part->SetRelativeRotation(Layout.Rotation);
		Part->SetCollisionEnabled(ECollisionEnabled::NoCollision); // 碰撞归 HitBox
		Part->SetCastShadow(false);
		AssemblyParts.Add(Part);
		if (Layout.PartName == FName(TEXT("PotBelly")))
		{
			// 罐腹单列（破损改色用），下标与 AssemblyParts 同序
			PotBellyMesh = Part;
			PotBellyTintIndex = AssemblyParts.Num() - 1;
		}
	}
	AssemblyTintMaterials.SetNum(AssemblyParts.Num());

	auto MakeStateMesh = [this](const TCHAR* Name) -> UStaticMeshComponent*
	{
		UStaticMeshComponent* Comp =
			CreateDefaultSubobject<UStaticMeshComponent>(Name);
		Comp->SetupAttachment(RootComponent);
		Comp->SetCollisionEnabled(ECollisionEnabled::NoCollision);
		Comp->SetCastShadow(false);
		Comp->SetMobility(EComponentMobility::Movable); // 状态显隐/开合需 Movable
		return Comp;
	};
	// 木盖约 50x50x7cm：盖严位置在罐口顶（口顶 96cm），
	// 掀开位置/角度在 RefreshVisual 按模式切换
	LidMesh = MakeStateMesh(TEXT("LidMesh"));
	LidMesh->SetRelativeLocation(FVector(0.f, 0.f, 99.5f));
	LidMesh->SetRelativeScale3D(FVector(0.5f, 0.5f, 0.07f));
	// 罐口盐霜环约 48x48x6cm，箍在罐口外沿（腌制中才显，
	// 木盖盖严也看得见盐霜外溢，一眼认出腌制态）
	BrineMesh = MakeStateMesh(TEXT("BrineMesh"));
	BrineMesh->SetRelativeLocation(FVector(0.f, 0.f, 88.f));
	BrineMesh->SetRelativeScale3D(FVector(0.48f, 0.48f, 0.06f));
	BrineMesh->SetVisibility(false);
	// 水位条：罐腹正面（X+ 面约在 x=34）灰蓝竖条，高度/
	// 位置随存量在 RefreshVisual 缩放，储水态才显
	WaterLevelMesh = MakeStateMesh(TEXT("WaterLevelMesh"));
	WaterLevelMesh->SetRelativeLocation(FVector(35.f, 0.f, 12.f));
	WaterLevelMesh->SetRelativeScale3D(FVector(0.04f, 0.14f, 0.01f));
	WaterLevelMesh->SetVisibility(false);
	// 罐口肉干条三块约 36x8x4cm，横搭罐口（待取时显，
	// 木盖掀开可见腌货）
	for (int32 Index = 0; Index < 3; ++Index)
	{
		UStaticMeshComponent* Strip = MakeStateMesh(
			*FString::Printf(TEXT("ReadyStripMesh%d"), Index));
		Strip->SetRelativeLocation(FVector(0.f,
			-12.f + 12.f * static_cast<float>(Index), 98.f));
		Strip->SetRelativeScale3D(FVector(0.36f, 0.08f, 0.04f));
		Strip->SetRelativeRotation(FRotator(0.f,
			-20.f + 20.f * static_cast<float>(Index), 0.f));
		Strip->SetVisibility(false);
		ReadyStripMeshes.Add(Strip);
	}
	ReadyStripTintMaterials.SetNum(ReadyStripMeshes.Num());
	// 裂纹条：罐腹正面深色竖条（约 3x6x34cm），仅破损时显
	CrackMesh = MakeStateMesh(TEXT("CrackMesh"));
	CrackMesh->SetRelativeLocation(FVector(34.5f, 10.f, 32.f));
	CrackMesh->SetRelativeScale3D(FVector(0.03f, 0.06f, 0.34f));
	CrackMesh->SetVisibility(false);

	HitBox = CreateDefaultSubobject<UBoxComponent>(TEXT("HitBox"));
	HitBox->SetupAttachment(RootComponent);
	// 陶罐约宽 90cm、深 90cm、高 103cm（含木盖）：盒体罩住
	// 整罐供射线命中与防穿罐，不挡感染者/战斗射线（陶罐
	// 不是掩体，与陶器坊同口径，只多挡 Pawn 防玩家站进罐体）
	HitBox->InitBoxExtent(FVector(48.f, 48.f, 52.f));
	HitBox->SetRelativeLocation(FVector(0.f, 0.f, 52.f));
	HitBox->SetCollisionEnabled(ECollisionEnabled::QueryOnly);
	HitBox->SetCollisionObjectType(ECC_WorldStatic);
	HitBox->SetCollisionResponseToAllChannels(ECR_Ignore);
	HitBox->SetCollisionResponseToChannel(ECC_Visibility, ECR_Block);
	HitBox->SetCollisionResponseToChannel(ECC_Pawn, ECR_Block);
}

void ALDClayPot::BeginPlay()
{
	Super::BeginPlay();
	if (ClayPotId.IsNone())
	{
		// 自建件/手工摆放没填 Id：按落点坐标派生（10cm 粒度，
		// 建造吸附 300cm 网格下同点叠放才会撞，见存档注释）
		const FVector Loc = GetActorLocation();
		ClayPotId = FName(*FString::Printf(TEXT("ClayPot_Built_%d_%d"),
			FMath::RoundToInt(Loc.X / 10.f), FMath::RoundToInt(Loc.Y / 10.f)));
	}
	// 新陶罐空罐起步（读档后以存档为准 ApplySave 覆盖；存档
	// 接入前读档清零为已知缺口，见存档结构注释）
	bCuring = false;
	CureRemainingSeconds = 0.f;
	CuringMeatPortions = 0;
	CuringFishPortions = 0;
	ReadyDriedMeat = 0;
	ReadyDriedFish = 0;
	StoredWaterUnits = 0;
	bPausedCached = false;
	EnsurePlaceholderVisuals();
	RefreshPausedCache(/*bBroadcast=*/false);
	RefreshVisual();
	RefreshTimer(); // 空罐不启表，开腌后 StartCuring 再启
}

void ALDClayPot::EndPlay(const EEndPlayReason::Type EndPlayReason)
{
	GetWorldTimerManager().ClearTimer(CuringTimer);
	Super::EndPlay(EndPlayReason);
}

bool ALDClayPot::Interact(AActor* Interactor)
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
		return false; // 与陶器坊 Interact 同口径：距离校验在被交互方
	}
	RefreshPausedCache(/*bBroadcast=*/true); // 提示/分发前破损状态对齐当刻
	RefreshVisual(); // 玩家已在跟前，木盖/水位/盐霜立即对齐当前状态
	if (OnClayPotInteractRequested.IsBound())
	{
		// 集成方按委托注释优先级分发（抢救/修理/取货/腌制/
		// 存取水/开腌）；无可做动作时由集成方 Toast 说明，
		// 本类不碰背包也无法判断玩家带了什么
		OnClayPotInteractRequested.Broadcast(this, Who);
		return true;
	}
	// 无监听不做免费兜底：开腌/取货/存取水都要动背包（主角
	// Interact 分支绑委托后正常玩法走不到这里）
	return false;
}

FText ALDClayPot::GetStatusText() const
{
	// 优先级与集成方分发一致：破损抢救/修理 > 取腌货 >
	// 腌制中 > 存取水（满/空明示）> 空罐双用途
	if (IsBroken())
	{
		if (GetReadyTotal() > 0)
		{
			return FText::Format(
				FText::FromString(TEXT("陶罐破损，先取走腌货 x{0} 再修理")),
				FText::AsNumber(GetReadyTotal()));
		}
		if (StoredWaterUnits > 0)
		{
			return FText::Format(
				FText::FromString(TEXT("陶罐破损，先取走净水 x{0} 份再修理（裂罐不能存水）")),
				FText::AsNumber(StoredWaterUnits));
		}
		if (bCuring)
		{
			return FText::Format(
				FText::FromString(TEXT("陶罐破损，腌制暂停（还剩约 {0} 秒，修理后继续）")),
				FText::AsNumber(FMath::CeilToInt(GetCureRemainingSeconds())));
		}
		return FText::FromString(TEXT("陶罐破损，修理后才能腌制/存水"));
	}
	if (GetReadyTotal() > 0)
	{
		return FText::Format(
			FText::FromString(TEXT("取腌货：肉干 x{0}、鱼干 x{1}")),
			FText::AsNumber(ReadyDriedMeat),
			FText::AsNumber(ReadyDriedFish));
	}
	if (bCuring)
	{
		return FText::Format(
			FText::FromString(TEXT("腌制中（还剩约 {0} 秒，出肉干 x{1}、鱼干 x{2}）")),
			FText::AsNumber(FMath::CeilToInt(GetCureRemainingSeconds())),
			FText::AsNumber(CuringMeatPortions),
			FText::AsNumber(CuringFishPortions));
	}
	if (StoredWaterUnits > 0)
	{
		if (IsWaterFull())
		{
			return FText::Format(
				FText::FromString(TEXT("陶罐存水已满（{0}/{1} 份），取净水")),
				FText::AsNumber(StoredWaterUnits),
				FText::AsNumber(FMath::Max(WaterCapacityUnits, 1)));
		}
		return FText::Format(
			FText::FromString(TEXT("陶罐存水 {0}/{1} 份：存净水或取净水")),
			FText::AsNumber(StoredWaterUnits),
			FText::AsNumber(FMath::Max(WaterCapacityUnits, 1)));
	}
	return FText::Format(
		FText::FromString(TEXT("空陶罐：腌制生肉/生鱼+盐（{0} 份省盐）或存净水（{1} 份）")),
		FText::AsNumber(FMath::Max(MaxCurePortions, 1)),
		FText::AsNumber(FMath::Max(WaterCapacityUnits, 1)));
}

int32 ALDClayPot::GetSaltCostForPortions(int32 Portions) const
{
	if (Portions <= 0)
	{
		return 0;
	}
	// 每 2 份 1 盐向上取整（卤水复用）
	return (Portions + 1) / 2;
}

bool ALDClayPot::PlanCuringBatch(int32 CarriedRawMeat, int32 CarriedRawFish,
	int32 CarriedSalt, int32& OutMeatPortions,
	int32& OutFishPortions, int32& OutSaltCost) const
{
	OutMeatPortions = 0;
	OutFishPortions = 0;
	OutSaltCost = 0;
	const int32 Meat = FMath::Max(CarriedRawMeat, 0);
	const int32 Fish = FMath::Max(CarriedRawFish, 0);
	const int32 Salt = FMath::Max(CarriedSalt, 0);
	// 份数受三重上限：单批上限、生料总量、盐能腌的份数
	// （1 盐腌 2 份）；盐不够腌满就少腌，不浪费省盐档
	const int32 Portions = FMath::Min3(FMath::Max(MaxCurePortions, 1),
		Meat + Fish, Salt * 2);
	if (Portions <= 0)
	{
		return false; // 无生料或无盐
	}
	// 生鱼优先装批（腐败更快先救鱼），生肉补足
	OutFishPortions = FMath::Min(Fish, Portions);
	OutMeatPortions = Portions - OutFishPortions;
	OutSaltCost = GetSaltCostForPortions(Portions);
	return true;
}

bool ALDClayPot::CanStartCuring(int32 MeatPortions, int32 FishPortions,
	FString& OutReason) const
{
	if (IsBroken())
	{
		OutReason = TEXT("陶罐破损，修理后才能腌制");
		return false;
	}
	if (bCuring)
	{
		OutReason = FString::Printf(
			TEXT("陶罐腌制中，还剩约 %d 秒"), FMath::CeilToInt(GetCureRemainingSeconds()));
		return false;
	}
	if (GetReadyTotal() > 0)
	{
		OutReason = TEXT("罐里还有腌货，先取走再腌下一批");
		return false;
	}
	if (StoredWaterUnits > 0)
	{
		OutReason = TEXT("罐里存着净水，先取走再腌制");
		return false;
	}
	const int32 Portions = FMath::Max(MeatPortions, 0)
		+ FMath::Max(FishPortions, 0);
	if (Portions <= 0)
	{
		OutReason = TEXT("腌制需要生肉或生鱼加盐");
		return false;
	}
	if (Portions > FMath::Max(MaxCurePortions, 1))
	{
		OutReason = FString::Printf(TEXT("一罐最多腌 %d 份"),
			FMath::Max(MaxCurePortions, 1));
		return false;
	}
	OutReason.Reset();
	return true;
}

bool ALDClayPot::StartCuring(int32 MeatPortions, int32 FishPortions,
	AActor* Interactor)
{
	FString Reason;
	if (!CanStartCuring(MeatPortions, FishPortions, Reason))
	{
		return false; // 破损/非空/份数非法：不改状态，集成方退回已扣三料
	}
	CuringMeatPortions = FMath::Max(MeatPortions, 0);
	CuringFishPortions = FMath::Max(FishPortions, 0);
	bCuring = true;
	CureRemainingSeconds = FMath::Max(CureSeconds, 1.f);
	RefreshPausedCache(/*bBroadcast=*/true);
	RefreshTimer();
	RefreshVisual();
	// 开腌动了背包与批状态，标脏合并自动存（腌制推进不标
	// 脏，口径见存档结构注释）
	ULDSaveSubsystem::MarkDirty(this);
	OnCuringStarted.Broadcast(this, Interactor, CuringMeatPortions,
		CuringFishPortions,
		GetSaltCostForPortions(CuringMeatPortions + CuringFishPortions));
	OnClayPotStateChanged.Broadcast(this);
	return true;
}

FLDClayPotTakeResult ALDClayPot::TakeReadyCured(int32 MaxDriedMeat,
	int32 MaxDriedFish, AActor* Interactor)
{
	FLDClayPotTakeResult Result;
	Result.DriedMeatTaken = FMath::Min(FMath::Max(ReadyDriedMeat, 0),
		FMath::Max(MaxDriedMeat, 0));
	Result.DriedFishTaken = FMath::Min(FMath::Max(ReadyDriedFish, 0),
		FMath::Max(MaxDriedFish, 0));
	if (Result.DriedMeatTaken <= 0 && Result.DriedFishTaken <= 0)
	{
		return Result; // 待取空/满包（容量 0）：不扣腌货，剩余留罐
	}
	ReadyDriedMeat -= Result.DriedMeatTaken;
	ReadyDriedFish -= Result.DriedFishTaken;
	RefreshVisual();
	ULDSaveSubsystem::MarkDirty(this);
	OnReadyTaken.Broadcast(this, Interactor, Result.DriedMeatTaken,
		Result.DriedFishTaken);
	OnClayPotStateChanged.Broadcast(this);
	return Result;
}

FLDClayPotTakeResult ALDClayPot::AddReadyCured(int32 DriedMeatUnits,
	int32 DriedFishUnits)
{
	FLDClayPotTakeResult Result;
	// 三态互斥：腌制中/储水中不许塞腌货（防状态互吞）；空罐/
	// 待取态可加（入包剩余退回走这里），总量钳单批上限
	if (bCuring || StoredWaterUnits > 0)
	{
		return Result;
	}
	const int32 FreeTotal = FMath::Max(
		FMath::Max(MaxCurePortions, 1) - GetReadyTotal(), 0);
	Result.DriedMeatTaken = FMath::Min(FMath::Max(DriedMeatUnits, 0),
		FreeTotal);
	Result.DriedFishTaken = FMath::Min(FMath::Max(DriedFishUnits, 0),
		FreeTotal - Result.DriedMeatTaken);
	if (Result.DriedMeatTaken <= 0 && Result.DriedFishTaken <= 0)
	{
		return Result;
	}
	ReadyDriedMeat += Result.DriedMeatTaken;
	ReadyDriedFish += Result.DriedFishTaken;
	RefreshVisual();
	OnClayPotStateChanged.Broadcast(this);
	return Result;
}

int32 ALDClayPot::TryDepositCleanWater(int32 Units, AActor* Interactor)
{
	// 三态互斥+破损拒存：腌制中/待取未空/裂罐一律返回 0
	// 不扣包（裂罐存不住，不做静默漏水损失，见类注释）
	if (bCuring || GetReadyTotal() > 0 || IsBroken())
	{
		return 0;
	}
	const int32 Added = FMath::Min(FMath::Max(Units, 0),
		GetFreeWaterCapacity());
	if (Added <= 0)
	{
		return 0; // 满罐/请求<=0：不扣包，剩余留背包
	}
	StoredWaterUnits += Added;
	RefreshVisual();
	ULDSaveSubsystem::MarkDirty(this);
	OnWaterDeposited.Broadcast(this, Interactor, Added);
	OnClayPotStateChanged.Broadcast(this);
	return Added;
}

int32 ALDClayPot::TryTakeCleanWater(int32 MaxUnits, AActor* Interactor)
{
	const int32 Taken = FMath::Min(FMath::Max(StoredWaterUnits, 0),
		FMath::Max(MaxUnits, 0));
	if (Taken <= 0)
	{
		return 0; // 空罐/满包（容量 0）：不扣存水，剩余留罐
	}
	StoredWaterUnits -= Taken;
	RefreshVisual();
	ULDSaveSubsystem::MarkDirty(this);
	OnWaterTaken.Broadcast(this, Interactor, Taken);
	OnClayPotStateChanged.Broadcast(this);
	return Taken;
}

int32 ALDClayPot::GetIrrigationDrawableUnits(int32 ReserveUnits) const
{
	// 只抽储水态：腌制/待取/空罐恒 0（三态互斥，灌溉不碰
	// 腌货）。模式由内容派生，储水态即 StoredWaterUnits > 0
	// 且无腌制/待取内容。
	if (GetMode() != ELDClayPotMode::Water)
	{
		return 0;
	}
	if (IsBroken())
	{
		// 破损罐可抽干（抢救语义，见头文件）：不留保留线
		return FMath::Max(StoredWaterUnits, 0);
	}
	return FMath::Max(StoredWaterUnits - FMath::Max(ReserveUnits, 0), 0);
}

int32 ALDClayPot::TryDrawWaterForIrrigation(int32 MaxUnits,
	int32 ReserveUnits, AActor* Interactor)
{
	const int32 Taken = FMath::Min(
		GetIrrigationDrawableUnits(ReserveUnits),
		FMath::Max(MaxUnits, 0));
	if (Taken <= 0)
	{
		return 0; // 非储水态/只剩保留线：不扣、不广播
	}
	StoredWaterUnits -= Taken;
	// 抽后即时刷视觉：水位条按新存量缩放，抽干（破损罐抽
	// 干/保留线设 0 时）回空态、木盖掀开（模式派生无标记）
	RefreshVisual();
	// 整份状态变化标脏合并自动存（抽水至多整份低频发生，
	// 同玩家取水口径；灌溉塔水箱小数余水不标脏是另一本账）
	ULDSaveSubsystem::MarkDirty(this);
	OnWaterTaken.Broadcast(this, Interactor, Taken);
	OnClayPotStateChanged.Broadcast(this);
	return Taken;
}

void ALDClayPot::SimulateSeconds(float Seconds, bool bIgnoreBroken)
{
	bool bPaused = false;
	if (!bIgnoreBroken)
	{
		bPaused = RefreshPausedCache(/*bBroadcast=*/true);
	}
	const float Step = FMath::Max(CheckIntervalSeconds, 1.f);
	float Remaining = FMath::Max(Seconds, 0.f);
	int32 Guard = 0;
	while (Remaining > 0.f && Guard++ < 100000)
	{
		const float Dt = FMath::Min(Step, Remaining);
		StepCuring(Dt, bPaused);
		Remaining -= Dt;
		if (!bCuring || bPaused)
		{
			break; // 非腌制/破损暂停中，后续步进无事可做
		}
	}
	RefreshTimer();
	RefreshVisual();
}

bool ALDClayPot::RefreshPauseState()
{
	const bool bPaused = RefreshPausedCache(/*bBroadcast=*/true);
	RefreshTimer(); // 修理后腌制中保证跑表恢复推进
	RefreshVisual();
	return bPaused;
}

ELDClayPotMode ALDClayPot::GetMode() const
{
	if (bCuring)
	{
		return ELDClayPotMode::Curing;
	}
	if (GetReadyTotal() > 0)
	{
		return ELDClayPotMode::Ready;
	}
	if (StoredWaterUnits > 0)
	{
		return ELDClayPotMode::Water;
	}
	return ELDClayPotMode::Empty;
}

float ALDClayPot::GetCureProgress01() const
{
	if (!bCuring)
	{
		return 0.f;
	}
	return FMath::Clamp(1.f - CureRemainingSeconds
		/ FMath::Max(CureSeconds, 1.f), 0.f, 1.f);
}

bool ALDClayPot::IsBroken() const
{
	// 破损线同陶器坊口径：耐久 <= 上限 30% 停工。
	// MaxHealth 异常（<=0）时按未破损处理不锁死设施
	return MaxHealth > 0.f
		&& Health <= MaxHealth * FMath::Clamp(BrokenHealthFraction, 0.f, 1.f);
}

FString ALDClayPot::GetDemolishBlockReason() const
{
	if (bCuring)
	{
		return TEXT("陶罐腌制中，不能拆除（等这一批腌完）");
	}
	if (GetReadyTotal() > 0)
	{
		return FString::Printf(
			TEXT("罐里还有腌货 x%d，先取走再拆除"), GetReadyTotal());
	}
	if (StoredWaterUnits > 0)
	{
		return FString::Printf(
			TEXT("罐里还有净水 x%d 份，先取走再拆除"), StoredWaterUnits);
	}
	return FString();
}

FLDClayPotSaveData ALDClayPot::ExportSave() const
{
	FLDClayPotSaveData Data;
	Data.ClayPotId = ClayPotId;
	Data.Location = GetActorLocation();
	Data.Rotation = GetActorRotation();
	Data.Health = Health;
	Data.bCuring = bCuring;
	Data.CureRemainingSeconds = GetCureRemainingSeconds();
	Data.CuringMeatPortions = GetCuringMeatPortions();
	Data.CuringFishPortions = GetCuringFishPortions();
	Data.ReadyDriedMeat = ReadyDriedMeat;
	Data.ReadyDriedFish = ReadyDriedFish;
	Data.StoredWaterUnits = StoredWaterUnits;
	return Data;
}

void ALDClayPot::ApplySave(const FLDClayPotSaveData& Data)
{
	// ClayPotId 以本陶罐配置/派生为准不被存档覆盖；
	// Location/Rotation 不传送（落点以建造重生/关卡为准，
	// 同陶器坊口径）；Health >=0 才钳制恢复（-1 未记录不覆盖）
	if (Data.Health >= 0.f)
	{
		Health = FMath::Clamp(Data.Health, 0.f, FMath::Max(MaxHealth, 1.f));
	}
	const int32 MaxPortions = FMath::Max(MaxCurePortions, 1);
	int32 Meat = FMath::Clamp(Data.CuringMeatPortions, 0, MaxPortions);
	int32 Fish = FMath::Clamp(Data.CuringFishPortions, 0,
		MaxPortions - Meat);
	ReadyDriedMeat = FMath::Clamp(Data.ReadyDriedMeat, 0, MaxPortions);
	ReadyDriedFish = FMath::Clamp(Data.ReadyDriedFish, 0,
		MaxPortions - ReadyDriedMeat);
	StoredWaterUnits = FMath::Clamp(Data.StoredWaterUnits, 0,
		FMath::Max(WaterCapacityUnits, 1));
	// 三态互斥兜底：坏档多组内容非空时按腌制 > 待取 > 存水
	// 保留一组、其余清零（见存档结构注释）
	bCuring = Data.bCuring && (Meat + Fish) > 0;
	if (bCuring)
	{
		CuringMeatPortions = Meat;
		CuringFishPortions = Fish;
		CureRemainingSeconds = FMath::Clamp(Data.CureRemainingSeconds,
			0.f, FMath::Max(CureSeconds, 1.f));
		ReadyDriedMeat = 0;
		ReadyDriedFish = 0;
		StoredWaterUnits = 0;
		// 存档剩余 0（坏档/恰在完成刻存档）：按一批腌成结算
		// 入待取防卡死在「腌制中还剩 0 秒」
		if (CureRemainingSeconds <= 0.f)
		{
			bCuring = false;
			ReadyDriedMeat = CuringMeatPortions;
			ReadyDriedFish = CuringFishPortions;
			CuringMeatPortions = 0;
			CuringFishPortions = 0;
		}
	}
	else
	{
		CuringMeatPortions = 0;
		CuringFishPortions = 0;
		CureRemainingSeconds = 0.f;
		if (GetReadyTotal() > 0)
		{
			StoredWaterUnits = 0;
		}
	}
	// 直接落状态不广播事件：读档恢复不该被任务/UI 误报成
	// 新事件（同陶器坊 ApplySave 口径），也不标脏
	RefreshPausedCache(/*bBroadcast=*/false);
	RefreshTimer();
	RefreshVisual();
}

bool ALDClayPot::RefreshPausedCache(bool bBroadcast)
{
	const bool bPaused = IsPaused();
	if (bPaused != bPausedCached)
	{
		bPausedCached = bPaused;
		if (bBroadcast)
		{
			OnPausedChanged.Broadcast(this, bPausedCached);
		}
	}
	return bPausedCached;
}

void ALDClayPot::CuringCheck()
{
	RefreshPausedCache(/*bBroadcast=*/true);
	StepCuring(FMath::Max(CheckIntervalSeconds, 1.f), bPausedCached);
	RefreshTimer(); // 一批腌成即停表，回到零轮询
	RefreshVisual(); // 无光源/特效，状态件显隐直接刷（静态件开销可忽略）
}

void ALDClayPot::StepCuring(float DeltaSeconds, bool bPaused)
{
	if (DeltaSeconds <= 0.f || !bCuring || bPaused)
	{
		return; // 非腌制/破损暂停：进度保留、不吞料，恢复自动继续
	}
	CureRemainingSeconds = FMath::Max(CureRemainingSeconds - DeltaSeconds, 0.f);
	if (CureRemainingSeconds > 0.f)
	{
		return;
	}
	// 一批腌成：入待取仓（开腌时已保证罐空、三态互斥，待取
	// 仓即罐身不溢出）。只广播不标脏：一批完成标脏会让自动
	// 存周期写盘，罐内状态靠下一次存档捕获当刻值（见存档注释）
	bCuring = false;
	ReadyDriedMeat = CuringMeatPortions;
	ReadyDriedFish = CuringFishPortions;
	CuringMeatPortions = 0;
	CuringFishPortions = 0;
	OnCuringFinished.Broadcast(this, ReadyDriedMeat, ReadyDriedFish);
	OnClayPotStateChanged.Broadcast(this);
}

void ALDClayPot::RefreshTimer()
{
	UWorld* World = GetWorld();
	if (!World)
	{
		return;
	}
	FTimerManager& Timers = World->GetTimerManager();
	if (!bCuring)
	{
		Timers.ClearTimer(CuringTimer);
	}
	else if (!Timers.IsTimerActive(CuringTimer))
	{
		const float Interval = FMath::Max(CheckIntervalSeconds, 1.f);
		// 首拍随机错峰：多口陶罐不与陶器坊/晾晒架同帧齐跳
		Timers.SetTimer(CuringTimer, this,
			&ALDClayPot::CuringCheck, Interval, /*bLoop=*/true,
			/*FirstDelay=*/FMath::FRandRange(0.1f, Interval));
	}
}

void ALDClayPot::EnsurePlaceholderVisuals()
{
	// 引擎内置 Cube（100cm 边长，与陶器坊占位同口径）：正式
	// 网格未导入/未指定时仍有实体+末世染色，不隐形不白膜。
	// 加载失败静默（陶罐数值照常运转）。
	UStaticMesh* Cube = LoadObject<UStaticMesh>(
		nullptr, TEXT("/Engine/BasicShapes/Cube.Cube"));
	if (!Cube)
	{
		return;
	}
	// 石座：蓝图已指定正式网格不动；否则占位 Cube+灰褐染色
	// （BeginPlay 先于建造组件占位盒检查，HasMesh 为真不会
	// 被通用占位盒覆盖，同陶器坊口径）
	if (Mesh && !Mesh->GetStaticMesh())
	{
		Mesh->SetStaticMesh(Cube);
		ApplyPlaceholderTint(BaseTintMaterial, Mesh, BasePlaceholderColor());
	}
	// 拼装件与布局表同序（BaseSlab 已落 Mesh 跳过）：按件名
	// 染色，蓝图已给组件指定网格时不覆盖
	int32 AssemblyIndex = 0;
	for (const FLDPreviewPartLayout& Layout : GetPlaceholderPartLayouts())
	{
		if (Layout.PartName == FName(TEXT("BaseSlab")))
		{
			continue;
		}
		if (!AssemblyParts.IsValidIndex(AssemblyIndex))
		{
			break;
		}
		UStaticMeshComponent* Part = AssemblyParts[AssemblyIndex];
		if (Part && !Part->GetStaticMesh())
		{
			Part->SetStaticMesh(Cube);
			ApplyPlaceholderTint(AssemblyTintMaterials[AssemblyIndex],
				Part, ColorForPart(Layout.PartName));
		}
		++AssemblyIndex;
	}
	if (LidMesh && !LidMesh->GetStaticMesh())
	{
		LidMesh->SetStaticMesh(Cube);
		ApplyPlaceholderTint(LidTintMaterial, LidMesh, LidColor());
	}
	if (BrineMesh && !BrineMesh->GetStaticMesh())
	{
		BrineMesh->SetStaticMesh(Cube);
		ApplyPlaceholderTint(BrineTintMaterial, BrineMesh, SaltCrustColor());
	}
	if (WaterLevelMesh && !WaterLevelMesh->GetStaticMesh())
	{
		WaterLevelMesh->SetStaticMesh(Cube);
		ApplyPlaceholderTint(WaterLevelTintMaterial, WaterLevelMesh,
			WaterLevelColor());
	}
	for (int32 Index = 0; Index < ReadyStripMeshes.Num(); ++Index)
	{
		UStaticMeshComponent* Strip = ReadyStripMeshes[Index];
		if (Strip && !Strip->GetStaticMesh())
		{
			Strip->SetStaticMesh(Cube);
			ApplyPlaceholderTint(ReadyStripTintMaterials[Index],
				Strip, ReadyStripColor());
		}
	}
	if (CrackMesh && !CrackMesh->GetStaticMesh())
	{
		CrackMesh->SetStaticMesh(Cube);
		ApplyPlaceholderTint(CrackTintMaterial, CrackMesh, CrackColor());
	}
}

void ALDClayPot::RefreshVisual()
{
	const bool bBroken = IsBroken();
	// 木盖：腌制/储水盖严密封，空罐/待取掀开斜靠罐口后侧
	// （待取掀盖露腌货、空罐敞口示意可用，默认档一眼分态）
	if (LidMesh)
	{
		if (bCuring || StoredWaterUnits > 0)
		{
			LidMesh->SetRelativeLocation(FVector(0.f, 0.f, 99.5f));
			LidMesh->SetRelativeRotation(FRotator::ZeroRotator);
		}
		else
		{
			LidMesh->SetRelativeLocation(FVector(-30.f, 0.f, 82.f));
			LidMesh->SetRelativeRotation(FRotator(65.f, 0.f, 0.f));
		}
	}
	// 罐口盐霜：腌制中显，破损暂停转暗（受潮），盖严也看得见
	if (BrineMesh)
	{
		BrineMesh->SetVisibility(bCuring);
		if (bCuring)
		{
			ApplyPlaceholderTint(BrineTintMaterial, BrineMesh,
				IsPaused() ? SaltCrustPausedColor() : SaltCrustColor());
		}
	}
	// 水位条：储水时按份数缩放（满罐高 40cm、底贴罐腹下沿
	// 12cm），非储水态隐藏
	if (WaterLevelMesh)
	{
		const bool bShowWater = StoredWaterUnits > 0;
		WaterLevelMesh->SetVisibility(bShowWater);
		if (bShowWater)
		{
			const float Fill01 = FMath::Clamp(
				static_cast<float>(StoredWaterUnits)
					/ static_cast<float>(FMath::Max(WaterCapacityUnits, 1)),
				0.f, 1.f);
			WaterLevelMesh->SetRelativeScale3D(
				FVector(0.04f, 0.14f, FMath::Max(0.4f * Fill01, 0.01f)));
			WaterLevelMesh->SetRelativeLocation(
				FVector(35.f, 0.f, 12.f + 20.f * Fill01));
		}
	}
	// 罐口肉干条：待取时显
	for (UStaticMeshComponent* Strip : ReadyStripMeshes)
	{
		if (Strip)
		{
			Strip->SetVisibility(GetReadyTotal() > 0);
		}
	}
	// 裂纹条+罐腹改色：破损显形（罐腹只在占位染色存在时
	// 改色，不给正式网格套动态材质）
	if (CrackMesh)
	{
		CrackMesh->SetVisibility(bBroken);
	}
	if (PotBellyMesh && AssemblyTintMaterials.IsValidIndex(PotBellyTintIndex)
		&& AssemblyTintMaterials[PotBellyTintIndex])
	{
		ApplyPlaceholderTint(AssemblyTintMaterials[PotBellyTintIndex],
			PotBellyMesh,
			bBroken ? PotBellyBrokenColor() : PotBellyColor());
	}
}

void ALDClayPot::ApplyPlaceholderTint(UMaterialInstanceDynamic*& Mid,
	UStaticMeshComponent* MeshComp, const FLinearColor& Color)
{
	if (!MeshComp)
	{
		return;
	}
	if (!Mid)
	{
		// 基础形自带 BasicShapeMaterial（Color 参数）；MID 只建
		// 一次缓存复用，后续只改参数，不每拍新建材质（手机内存）
		Mid = MeshComp->CreateDynamicMaterialInstance(0);
	}
	if (Mid)
	{
		// 同名参数全写：BasicShapeMaterial 认 Color，带
		// BaseColor/Tint 参数的母材质也生效，无同名参数则无-op
		// （与陶器坊占位色同口径）
		Mid->SetVectorParameterValue(TEXT("Color"), Color);
		Mid->SetVectorParameterValue(TEXT("BaseColor"), Color);
		Mid->SetVectorParameterValue(TEXT("Tint"), Color);
	}
}

#include "World/LDAnimalCaptureComponent.h"
#include "Engine/World.h"
#include "Kismet/GameplayStatics.h"
#include "Systems/LDInventoryComponent.h"
#include "Systems/LDSaveSubsystem.h" // 携带变化标脏合并自动存（v25）

DEFINE_LOG_CATEGORY_STATIC(LogLDAnimalCapture, Log, All);

ULDAnimalCaptureComponent::ULDAnimalCaptureComponent()
{
	PrimaryComponentTick.bCanEverTick = false; // 手机架构：事件驱动，无 Tick
}

ELDLivestockSpecies ULDAnimalCaptureComponent::MapWildlifeToLivestock(
	ELDWildlifeSpecies Wildlife)
{
	switch (Wildlife)
	{
	case ELDWildlifeSpecies::Chicken:
		return ELDLivestockSpecies::Chicken;
	case ELDWildlifeSpecies::Goat:
		// 野生山羊驯化入栏作羊（产羊奶），见头文件类注释
		return ELDLivestockSpecies::Sheep;
	default:
		return ELDLivestockSpecies::None; // 兔/鹿/野猪不可抓
	}
}

FText ULDAnimalCaptureComponent::SpeciesDisplayName(ELDLivestockSpecies Species)
{
	switch (Species)
	{
	case ELDLivestockSpecies::Chicken:
		return FText::FromString(TEXT("鸡"));
	case ELDLivestockSpecies::Sheep:
		return FText::FromString(TEXT("羊"));
	default:
		return FText::GetEmpty();
	}
}

FText ULDAnimalCaptureComponent::GetFailReasonText(ELDCaptureFailReason Reason)
{
	switch (Reason)
	{
	case ELDCaptureFailReason::SpeciesNotCapturable:
		return FText::FromString(TEXT("这种动物不能抓捕入栏"));
	case ELDCaptureFailReason::AnimalDead:
		return FText::FromString(TEXT("动物已死亡"));
	case ELDCaptureFailReason::AlreadyCarrying:
		return FText::FromString(TEXT("已携带一只动物，先带回围栏"));
	case ELDCaptureFailReason::NotCarrying:
		return FText::FromString(TEXT("没有携带动物"));
	case ELDCaptureFailReason::TooFar:
		return FText::FromString(TEXT("离得太远"));
	case ELDCaptureFailReason::NoInventory:
		return FText::FromString(TEXT("背包未就绪"));
	case ELDCaptureFailReason::NotEnoughBait:
		return FText::FromString(TEXT("纤维不足，抓捕需要诱饵"));
	case ELDCaptureFailReason::OnCooldown:
		return FText::FromString(TEXT("稍等一下再试"));
	case ELDCaptureFailReason::PenRejectsAnimal:
		return FText::FromString(TEXT("围栏已满或物种不符"));
	default:
		return FText::GetEmpty(); // None/InvalidTarget 无提示文案
	}
}

FLDItemAmount ULDAnimalCaptureComponent::GetBaitCost(
	const ALDWildlifeAnimal* Animal) const
{
	if (!Animal)
	{
		return FLDItemAmount(NAME_None, 0);
	}
	switch (MapWildlifeToLivestock(Animal->GetSpecies()))
	{
	case ELDLivestockSpecies::Chicken:
		return FLDItemAmount(BaitItemId, FMath::Max(ChickenBaitCount, 1));
	case ELDLivestockSpecies::Sheep:
		return FLDItemAmount(BaitItemId, FMath::Max(SheepBaitCount, 1));
	default:
		return FLDItemAmount(NAME_None, 0);
	}
}

float ULDAnimalCaptureComponent::GetCaptureChance(
	const ALDWildlifeAnimal* Animal) const
{
	if (!Animal || !Animal->IsAlive())
	{
		return 0.f;
	}
	float Chance = 0.f;
	switch (MapWildlifeToLivestock(Animal->GetSpecies()))
	{
	case ELDLivestockSpecies::Chicken:
		Chance = ChickenBaseChance;
		break;
	case ELDLivestockSpecies::Sheep:
		Chance = SheepBaseChance;
		break;
	default:
		return 0.f;
	}
	// 状态修正：警戒/逃跑中的动物更难制服，鼓励潜行接近
	switch (Animal->GetState())
	{
	case ELDWildlifeState::Alert:
		Chance -= 0.10f;
		break;
	case ELDWildlifeState::Flee:
	case ELDWildlifeState::Charge:
		Chance -= 0.25f;
		break;
	default:
		break;
	}
	return FMath::Clamp(Chance, 0.05f, 0.95f); // 永不保底/永不绝望
}

bool ULDAnimalCaptureComponent::CanCapture(const ALDWildlifeAnimal* Animal,
	ELDCaptureFailReason& OutReason) const
{
	OutReason = ELDCaptureFailReason::None;
	if (!Animal || Animal->IsActorBeingDestroyed())
	{
		OutReason = ELDCaptureFailReason::InvalidTarget;
		return false;
	}
	if (!IsCapturableSpecies(Animal->GetSpecies()))
	{
		OutReason = ELDCaptureFailReason::SpeciesNotCapturable;
		return false;
	}
	if (!Animal->IsAlive())
	{
		OutReason = ELDCaptureFailReason::AnimalDead;
		return false;
	}
	if (IsCarrying())
	{
		OutReason = ELDCaptureFailReason::AlreadyCarrying;
		return false;
	}
	const AActor* Owner = GetOwner();
	if (!Owner ||
		FVector::Dist2D(Owner->GetActorLocation(), Animal->GetActorLocation()) >
			FMath::Max(CaptureRange, 0.f))
	{
		OutReason = ELDCaptureFailReason::TooFar;
		return false;
	}
	if (const UWorld* World = GetWorld())
	{
		if (World->GetTimeSeconds() - LastAttemptAtSeconds <
			FMath::Max(AttemptCooldownSeconds, 0.f))
		{
			OutReason = ELDCaptureFailReason::OnCooldown;
			return false;
		}
	}
	ULDInventoryComponent* Inventory = GetInventory();
	if (!Inventory)
	{
		OutReason = ELDCaptureFailReason::NoInventory;
		return false;
	}
	const FLDItemAmount Cost = GetBaitCost(Animal);
	if (Inventory->CountItem(Cost.ItemId) < Cost.Count)
	{
		OutReason = ELDCaptureFailReason::NotEnoughBait;
		return false;
	}
	return true;
}

bool ULDAnimalCaptureComponent::CanDeliverToPen(const ALDLivestockPen* Pen,
	ELDCaptureFailReason& OutReason) const
{
	OutReason = ELDCaptureFailReason::None;
	if (!Pen || Pen->IsActorBeingDestroyed())
	{
		OutReason = ELDCaptureFailReason::InvalidTarget;
		return false;
	}
	if (!IsCarrying())
	{
		OutReason = ELDCaptureFailReason::NotCarrying;
		return false;
	}
	const AActor* Owner = GetOwner();
	if (!Owner ||
		FVector::Dist2D(Owner->GetActorLocation(), Pen->GetActorLocation()) >
			FMath::Max(DeliverRange, 0.f))
	{
		OutReason = ELDCaptureFailReason::TooFar;
		return false;
	}
	// 满栏/异种预判（真入栏以 TryAddAnimal 返回值为准）：
	// 空栏定种必收；同种未满收；其余拒绝、携带保留
	const ELDLivestockSpecies PenSpecies = Pen->GetSpecies();
	if (PenSpecies != ELDLivestockSpecies::None &&
		(PenSpecies != CarriedSpecies || Pen->IsFull()))
	{
		OutReason = ELDCaptureFailReason::PenRejectsAnimal;
		return false;
	}
	return true;
}

ALDWildlifeAnimal* ULDAnimalCaptureComponent::FindNearestCapturable(
	float MaxDistance, float& OutDistance) const
{
	OutDistance = 0.f;
	const AActor* Owner = GetOwner();
	if (!Owner || MaxDistance <= 0.f)
	{
		return nullptr;
	}
	// 全图扫野生动物类：同屏上限 6 只+关卡预置，量级小；
	// 调用方低频/交互触发，禁止每帧调（见头文件类注释）
	TArray<AActor*> Animals;
	UGameplayStatics::GetAllActorsOfClass(
		this, ALDWildlifeAnimal::StaticClass(), Animals);
	ALDWildlifeAnimal* Best = nullptr;
	float BestDistance = MaxDistance;
	for (AActor* Actor : Animals)
	{
		ALDWildlifeAnimal* Animal = Cast<ALDWildlifeAnimal>(Actor);
		if (!Animal || !Animal->IsAlive() ||
			!IsCapturableSpecies(Animal->GetSpecies()))
		{
			continue;
		}
		const float Distance = FVector::Dist2D(
			Owner->GetActorLocation(), Animal->GetActorLocation());
		if (Distance <= BestDistance)
		{
			Best = Animal;
			BestDistance = Distance;
		}
	}
	if (Best)
	{
		OutDistance = BestDistance;
	}
	return Best;
}

bool ULDAnimalCaptureComponent::TryCapture(ALDWildlifeAnimal* Animal,
	ELDCaptureFailReason& OutReason)
{
	if (!CanCapture(Animal, OutReason))
	{
		return false; // 预检失败：诱饵未扣、状态不变
	}
	ULDInventoryComponent* Inventory = GetInventory();
	const FLDItemAmount Cost = GetBaitCost(Animal);
	// 诱饵原子扣除：不足不扣（CanCapture 已预检，此处失败
	// 只可能是并发扣费，按诱饵不足返回不掷骰）
	if (!Inventory || !Inventory->RemoveItem(Cost.ItemId, Cost.Count))
	{
		OutReason = ELDCaptureFailReason::NotEnoughBait;
		return false;
	}
	if (const UWorld* World = GetWorld())
	{
		LastAttemptAtSeconds = World->GetTimeSeconds();
	}
	const ELDLivestockSpecies Species =
		MapWildlifeToLivestock(Animal->GetSpecies());
	OutReason = ELDCaptureFailReason::None; // 已尝试，成败看返回值/委托

	if (FMath::FRand() >= GetCaptureChance(Animal))
	{
		// 掷骰失败：诱饵已吃、动物受惊逃跑，重新接近再试
		if (AActor* Owner = GetOwner())
		{
			Animal->Scare(Owner, Owner->GetActorLocation());
		}
		OnAnimalCaptureFailed.Broadcast(this, Species);
		return false;
	}

	// 成功：先置携带再广播，监听方查到的已是携带状态
	SetCarriedSpecies(Species);
	OnAnimalCaptured.Broadcast(this, Species);
	// 野生本体移出世界：监听方已回收进池（隐藏）则不销毁；
	// 否则 DeactivateForPool 停步进后 Destroy，刷怪导演弱引用
	// 下一拍自动剔除、不占生态名额（见头文件类注释）
	if (IsValid(Animal) && !Animal->IsActorBeingDestroyed() &&
		!Animal->IsActorHiddenInGame())
	{
		Animal->DeactivateForPool();
		Animal->Destroy();
	}
	UE_LOG(LogLDAnimalCapture, Log, TEXT("抓捕成功：%s（诱饵 %s x%d），带回围栏入栏。"),
		*SpeciesDisplayName(Species).ToString(), *Cost.ItemId.ToString(), Cost.Count);
	// 携带状态已变（v25 进存档）：标脏合并自动存，防进程被杀
	// 后读回空手、动物白抓（标脏只是排延迟合并写，不卡帧）
	ULDSaveSubsystem::MarkDirty(this);
	return true;
}

bool ULDAnimalCaptureComponent::TryDeliverToPen(ALDLivestockPen* Pen,
	ELDCaptureFailReason& OutReason)
{
	if (!CanDeliverToPen(Pen, OutReason))
	{
		return false; // 携带保留，动物不吞
	}
	const ELDLivestockSpecies Species = CarriedSpecies;
	if (!Pen->TryAddAnimal(Species))
	{
		// 预检与真入栏之间状态变化（并发入栏满栏等）：携带保留
		OutReason = ELDCaptureFailReason::PenRejectsAnimal;
		return false;
	}
	SetCarriedSpecies(ELDLivestockSpecies::None);
	OnAnimalDeliveredToPen.Broadcast(this, Pen);
	UE_LOG(LogLDAnimalCapture, Log, TEXT("%s 已入栏 %s（现 %d 只）。"),
		*SpeciesDisplayName(Species).ToString(), *Pen->GetName(),
		Pen->GetAnimalCount());
	ULDSaveSubsystem::MarkDirty(this); // 携带清空+围栏只数变化落盘
	return true;
}

void ULDAnimalCaptureComponent::ReleaseCarried()
{
	if (IsCarrying())
	{
		SetCarriedSpecies(ELDLivestockSpecies::None);
		ULDSaveSubsystem::MarkDirty(this); // 携带清空落盘，防读档动物回来
	}
}

void ULDAnimalCaptureComponent::RestoreCarriedSpecies(ELDLivestockSpecies Species)
{
	SetCarriedSpecies(Species);
}

FText ULDAnimalCaptureComponent::GetCapturePrompt(
	const ALDWildlifeAnimal* Animal) const
{
	ELDCaptureFailReason Reason = ELDCaptureFailReason::None;
	if (!CanCapture(Animal, Reason))
	{
		return GetFailReasonText(Reason);
	}
	const FLDItemAmount Cost = GetBaitCost(Animal);
	const TCHAR* WildlifeName =
		Animal->GetSpecies() == ELDWildlifeSpecies::Goat
			? TEXT("山羊") : TEXT("野鸡");
	return FText::Format(
		FText::FromString(TEXT("抓捕{0}（纤维 x{1} · 成功率 {2}%）")),
		FText::FromString(WildlifeName), FText::AsNumber(Cost.Count),
		FText::AsNumber(FMath::RoundToInt(GetCaptureChance(Animal) * 100.f)));
}

FText ULDAnimalCaptureComponent::GetDeliverPrompt(
	const ALDLivestockPen* Pen) const
{
	ELDCaptureFailReason Reason = ELDCaptureFailReason::None;
	if (!CanDeliverToPen(Pen, Reason))
	{
		return GetFailReasonText(Reason);
	}
	return FText::Format(FText::FromString(TEXT("把{0}放进围栏")),
		SpeciesDisplayName(CarriedSpecies));
}

ULDInventoryComponent* ULDAnimalCaptureComponent::GetInventory() const
{
	const AActor* Owner = GetOwner();
	return Owner
		? Owner->FindComponentByClass<ULDInventoryComponent>()
		: nullptr;
}

void ULDAnimalCaptureComponent::SetCarriedSpecies(ELDLivestockSpecies Species)
{
	if (CarriedSpecies == Species)
	{
		return;
	}
	CarriedSpecies = Species;
	OnCarriedAnimalChanged.Broadcast(this, CarriedSpecies);
}

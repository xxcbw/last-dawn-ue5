#include "World/LDRootCellar.h"
#include "Components/BoxComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/StaticMesh.h"
#include "Engine/World.h"
#include "GameFramework/Pawn.h"
#include "Kismet/GameplayStatics.h"
#include "LDDayNightCycle.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "Systems/LDInventoryComponent.h"
#include "Systems/LDSaveSubsystem.h"
#include "Systems/LDSeasonComponent.h"

DEFINE_LOG_CATEGORY_STATIC(LogLDRootCellar, Log, All);

namespace
{
// 占位拼装色（灰黄低饱和末世色，绝不白膜；FColor 为 sRGB，
// 构造 FLinearColor 时转线性，与温室占位色同口径）。正式
// 土台网格不染色，拼装件是常驻件恒染色。
FLinearColor SlabColor() { return FLinearColor(FColor(82, 68, 50)); }         // 土台深褐土色
FLinearColor HatchColor() { return FLinearColor(FColor(104, 82, 58)); }       // 窖盖旧木
FLinearColor HatchBrokenColor() { return FLinearColor(FColor(128, 84, 62)); } // 破损锈褐提示保鲜失效
FLinearColor RailColor() { return FLinearColor(FColor(88, 70, 50)); }         // 木轨深一号旧木
FLinearColor HandleColor() { return FLinearColor(FColor(72, 64, 56)); }       // 铁环锈铁
FLinearColor VentPipeColor() { return FLinearColor(FColor(96, 78, 60)); }     // 通风管锈褐铁皮

// 占位尺寸（cm）：土台 210x210x24，木窖盖 160x160x12 压在
// 土台上（盖心高 30），正面朝 +Y（拉手所在侧，关卡摆放时把
// +Y 对玩家活动区）。HitBox 罩住整窖（见构造）。
constexpr float SlabSizeCm = 210.f;
constexpr float SlabHeightCm = 24.f;
constexpr float HatchSizeCm = 160.f;
constexpr float HatchThicknessCm = 12.f;
// 开盖角度（度，绕窖盖后缘铰链轴 +X 向后翻；100 度盖子靠后
// 不回弹遮挡窖口，瞬时姿态无逐帧动画，手机零常驻负载）
constexpr float HatchOpenAngleDeg = 100.f;
} // namespace

ALDRootCellar::ALDRootCellar()
{
	PrimaryActorTick.bCanEverTick = false; // 手机架构：低频定时器/惰性结算，不开 Tick

	// 旧单资源放置路径（ALDBuildPiece::TryPlace）的造价兜底；
	// 正式造价在建造构件表 RootCellar 行（木板 10 + 废铁 4 +
	// 纤维 6，待主线登记，见 Docs/RootCellar.md §6）
	CostResource = TEXT("Plank");
	CostAmount = 10;
	MaxHealth = 300.f;
	Health = MaxHealth;

	// 土台走继承的 Mesh 组件（建造 ghost 预览/占位盒口径与之
	// 对齐）；本类无碰撞，交互与防穿靠 HitBox（同储物箱口径）。
	// 阴影关：默认均衡档阴影预算留给建筑/角色；地窖无光源，
	// 不增加任何常驻渲染开销。
	if (Mesh)
	{
		Mesh->SetCollisionEnabled(ECollisionEnabled::NoCollision);
		Mesh->SetCastShadow(false);
	}

	auto MakeAssemblyMesh = [this](const TCHAR* Name) -> UStaticMeshComponent*
	{
		UStaticMeshComponent* Comp =
			CreateDefaultSubobject<UStaticMeshComponent>(Name);
		Comp->SetupAttachment(RootComponent);
		Comp->SetCollisionEnabled(ECollisionEnabled::NoCollision);
		Comp->SetCastShadow(false);
		Comp->SetMobility(EComponentMobility::Movable); // 窖盖开合需 Movable
		return Comp;
	};
	HatchMesh = MakeAssemblyMesh(TEXT("HatchMesh"));
	RailMeshA = MakeAssemblyMesh(TEXT("RailMeshA"));
	RailMeshB = MakeAssemblyMesh(TEXT("RailMeshB"));
	HandleMesh = MakeAssemblyMesh(TEXT("HandleMesh"));
	VentPipeMesh = MakeAssemblyMesh(TEXT("VentPipeMesh"));

	HitBox = CreateDefaultSubobject<UBoxComponent>(TEXT("HitBox"));
	HitBox->SetupAttachment(RootComponent);
	// 盒体罩住土台+窖盖供射线命中与防穿窖，不挡感染者/战斗
	// 射线（地窖不是掩体，与储物箱同口径，只多挡 Pawn 防玩家
	// 站进窖口）
	HitBox->InitBoxExtent(FVector(108.f, 108.f, 55.f));
	HitBox->SetRelativeLocation(FVector(0.f, 0.f, 55.f));
	HitBox->SetCollisionEnabled(ECollisionEnabled::QueryOnly);
	HitBox->SetCollisionObjectType(ECC_WorldStatic);
	HitBox->SetCollisionResponseToAllChannels(ECR_Ignore);
	HitBox->SetCollisionResponseToChannel(ECC_Visibility, ECR_Block);
	HitBox->SetCollisionResponseToChannel(ECC_Pawn, ECR_Block);

	// 构造期先按默认格数定长，BeginPlay 前的查询（面板预检/
	// CDO）也拿到完整格数组；SlotCount 被关卡改过时 BeginPlay
	// EnsureSlots 再对齐。新鲜度哨兵 -1 须显式 Init（SetNum
	// 值初始化为 0，会被误读成已腐败）。
	Slots.SetNum(FMath::Max(SlotCount, 1));
	SlotFreshness.Init(-1.f, FMath::Max(SlotCount, 1));
}

void ALDRootCellar::BeginPlay()
{
	Super::BeginPlay();
	if (CellarId.IsNone())
	{
		// 自建件/手工摆放没填 Id：按落点坐标派生（10cm 粒度，
		// 同储物箱口径，同落点叠放才会撞，见存档结构注释）
		const FVector Loc = GetActorLocation();
		CellarId = FName(*FString::Printf(TEXT("RootCellar_Built_%d_%d"),
			FMath::RoundToInt(Loc.X / 10.f), FMath::RoundToInt(Loc.Y / 10.f)));
	}
	EnsureSlots();
	if (IsEmpty() && !InitialContents.IsEmpty())
	{
		// 关卡预置窖初始内容（教学锚点，新鲜度按 100 计）；
		// 读档 ImportState 随后整表覆盖。装不下的部分打日志
		// 不静默丢（配置错误早暴露）
		for (const FLDItemAmount& Item : InitialContents)
		{
			const int32 Leftover = AddToSlots(Item.ItemId, Item.Count);
			if (Leftover > 0)
			{
				UE_LOG(LogLDRootCellar, Warning,
					TEXT("地窖 %s 初始内容 %s x%d 装不下，剩余 %d 未装入（格数 %d 或物品未定义）"),
					*GetName(), *Item.ItemId.ToString(), Item.Count, Leftover, SlotCount);
			}
		}
	}
	NormalizeFreshness();
	// 结算锚点保持无效：首拍/首次存取只记锚点不结算，
	// 新局/读档不补算离线时长（同腐败组件口径）
	bClockAnchorValid = false;
	bLastPreservationEffective = !IsBroken();
	ResolveBodyVisual();
	EnsureAssemblyVisuals();
	RefreshVisual();
	RefreshTimer();
}

void ALDRootCellar::EndPlay(const EEndPlayReason::Type EndPlayReason)
{
	GetWorldTimerManager().ClearTimer(SettlementTimer);
	if (EndPlayReason == EEndPlayReason::Destroyed && !IsEmpty())
	{
		// 非空被销毁：广播内容快照（含新鲜度）供集成方观测/
		// 兜底，但不自动返还——读档重建同样走 Destroyed，
		// 自动返还会与新窖 ImportState 恢复的内容复制（见
		// 委托注释）。无监听时打 Warning，内容消失不静默。
		TArray<FLDItemStack> Contents;
		TArray<float> ContentsFreshness;
		for (int32 i = 0; i < Slots.Num(); ++i)
		{
			if (!Slots[i].IsEmpty())
			{
				Contents.Add(Slots[i]);
				ContentsFreshness.Add(SlotFreshness.IsValidIndex(i)
					? SlotFreshness[i] : -1.f);
			}
		}
		if (OnCellarDestroyedWithContents.IsBound())
		{
			OnCellarDestroyedWithContents.Broadcast(this, Contents, ContentsFreshness);
		}
		else
		{
			UE_LOG(LogLDRootCellar, Warning,
				TEXT("地窖 %s（%s）非空被销毁且无监听，窖内 %d 格物品消失；拆除入口应先查 CanDemolish 或 TakeAllContents 返还"),
				*GetName(), *CellarId.ToString(), Contents.Num());
		}
	}
	Super::EndPlay(EndPlayReason);
}

bool ALDRootCellar::Interact(AActor* Interactor)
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
		return false; // 与储物箱/发酵桶 Interact 同口径：距离校验在被交互方
	}
	if (!OnCellarOpenRequested.IsBound())
	{
		// 无监听不假装开窖：地窖面板归 HUD，本类不碰 UI（主角
		// Interact 分支已绑委托，正常玩法走不到这里）
		return false;
	}
	// 开窖前惰性结算到当刻，面板打开即看到真实新鲜度；
	// 破损照常开窖（保鲜失效不锁窖，食物取得出来）
	SettleFreshnessNow();
	bHatchOpen = true;
	RefreshVisual();
	OnCellarOpenRequested.Broadcast(this, Who);
	return true;
}

FText ALDRootCellar::GetInteractPrompt() const
{
	const int32 Used = GetUsedSlotCount();
	const int32 Total = FMath::Max(SlotCount, 1);
	if (IsBroken())
	{
		return FText::FromString(FString::Printf(
			TEXT("打开地窖（已用 %d/%d 格，窖体破损保鲜失效，先修理）"),
			Used, Total));
	}
	if (Used >= Total)
	{
		return FText::FromString(FString::Printf(
			TEXT("地窖已满（%d/%d 格，保鲜×%.2f）"),
			Used, Total, GetSpoilageRateMultiplier()));
	}
	return FText::FromString(FString::Printf(
		TEXT("打开地窖（已用 %d/%d 格，保鲜×%.2f）"),
		Used, Total, GetSpoilageRateMultiplier()));
}

void ALDRootCellar::CloseCellar()
{
	if (!bHatchOpen)
	{
		return;
	}
	bHatchOpen = false;
	RefreshVisual();
}

bool ALDRootCellar::IsBroken() const
{
	return MaxHealth > 0.f
		&& Health <= FMath::Clamp(BrokenHealthFraction, 0.f, 1.f) * MaxHealth;
}

float ALDRootCellar::GetSpoilageRateMultiplier() const
{
	if (IsBroken())
	{
		return FMath::Max(BrokenRateScale, 0.f);
	}
	// 现查玩家 Pawn 季节组件（同温室口径，不缓存组件指针；
	// 找不到按春季基准，不误报不崩）
	if (APawn* Pawn = UGameplayStatics::GetPlayerPawn(this, 0))
	{
		if (const ULDSeasonComponent* Season =
			Pawn->FindComponentByClass<ULDSeasonComponent>())
		{
			switch (Season->GetCurrentSeason())
			{
			case ELDSeason::Summer: return FMath::Max(SummerRateScale, 0.f);
			case ELDSeason::Autumn: return FMath::Max(AutumnRateScale, 0.f);
			case ELDSeason::Winter: return FMath::Max(WinterRateScale, 0.f);
			case ELDSeason::Spring:
			default:                return FMath::Max(SpringRateScale, 0.f);
			}
		}
	}
	return FMath::Max(SpringRateScale, 0.f);
}

void ALDRootCellar::RefreshPreservationNow()
{
	const bool bEffective = !IsBroken();
	RefreshVisual();
	if (bEffective != bLastPreservationEffective)
	{
		bLastPreservationEffective = bEffective;
		OnPreservationChanged.Broadcast(this, bEffective,
			GetSpoilageRateMultiplier());
	}
}

float ALDRootCellar::RepairCellar(float Amount)
{
	if (Amount <= 0.f || Health >= MaxHealth)
	{
		return 0.f;
	}
	const float Before = Health;
	Health = FMath::Clamp(Health + Amount, 0.f, FMath::Max(MaxHealth, 1.f));
	RefreshPreservationNow(); // 修回破损线以上保鲜立即恢复
	ULDSaveSubsystem::MarkDirty(this);
	return Health - Before;
}

FLDItemStack ALDRootCellar::GetSlot(int32 SlotIndex) const
{
	return Slots.IsValidIndex(SlotIndex) ? Slots[SlotIndex] : FLDItemStack();
}

int32 ALDRootCellar::GetUsedSlotCount() const
{
	int32 Used = 0;
	for (const FLDItemStack& Slot : Slots)
	{
		if (!Slot.IsEmpty())
		{
			++Used;
		}
	}
	return Used;
}

int32 ALDRootCellar::CountItem(FName ItemId) const
{
	int32 Total = 0;
	for (const FLDItemStack& Slot : Slots)
	{
		if (!Slot.IsEmpty() && Slot.ItemId == ItemId)
		{
			Total += Slot.Count;
		}
	}
	return Total;
}

int32 ALDRootCellar::CapacityFor(FName ItemId) const
{
	return CapacityForWithFreshness(ItemId, 100.f);
}

int32 ALDRootCellar::CapacityForWithFreshness(
	FName ItemId, float IncomingFreshness) const
{
	const FLDItemDef* Def = LDItems::FindDef(ItemId, ItemTable);
	if (!Def)
	{
		return 0; // 未知物品拒绝入窖（与背包 CapacityFor 同口径）
	}
	int32 Space = 0;
	for (int32 i = 0; i < Slots.Num(); ++i)
	{
		const FLDItemStack& Slot = Slots[i];
		if (Slot.IsEmpty())
		{
			Space += Def->MaxStack;
		}
		// 带耐久单件格不接受并入（不同耐久不合并），余量不计；
		// 易腐食物跨新鲜度档不合并，跨档堆叠余量不计，
		// 与 AddToSlots 同判定（同储物箱口径）
		else if (Slot.ItemId == ItemId && !Slot.HasDurability()
			&& CanMergeWithFreshness(ItemId,
				SlotFreshness.IsValidIndex(i) ? SlotFreshness[i] : -1.f,
				IncomingFreshness))
		{
			Space += FMath::Max(0, Def->MaxStack - Slot.Count);
		}
	}
	// Slots 尚未 EnsureSlots 到 SlotCount 时（BeginPlay 前查询），
	// 未定长的格按空格计，容量口径不缩水
	Space += FMath::Max(0, FMath::Max(SlotCount, 1) - Slots.Num()) * Def->MaxStack;
	return Space;
}

float ALDRootCellar::GetSlotFreshness(int32 SlotIndex)
{
	SettleFreshnessNow(); // 查询前惰性结算，面板看到当刻值
	if (!Slots.IsValidIndex(SlotIndex) || Slots[SlotIndex].IsEmpty()
		|| !SlotFreshness.IsValidIndex(SlotIndex))
	{
		return -1.f;
	}
	return SlotFreshness[SlotIndex];
}

ELDFoodFreshnessBand ALDRootCellar::GetSlotBand(int32 SlotIndex)
{
	const float Freshness = GetSlotFreshness(SlotIndex);
	if (ULDFoodSpoilageComponent* Spoilage = ResolveSpoilage())
	{
		return Spoilage->BandForFreshness(Freshness);
	}
	return ULDFoodSpoilageComponent::BandForFreshnessDefault(Freshness);
}

float ALDRootCellar::GetFastestSpoilingRemainingGameHours(int32& OutSlotIndex)
{
	OutSlotIndex = -1;
	SettleFreshnessNow();
	ULDFoodSpoilageComponent* Spoilage = ResolveSpoilage();
	const float SpoiledThreshold = Spoilage
		? Spoilage->SpoiledThreshold
		: ULDFoodSpoilageComponent::DefaultSpoiledThreshold;
	const float Multiplier = GetSpoilageRateMultiplier();
	float BestHours = -1.f;
	for (int32 i = 0; i < Slots.Num(); ++i)
	{
		const FLDItemStack& Slot = Slots[i];
		if (Slot.IsEmpty()
			|| !ULDFoodSpoilageComponent::IsPerishable(Slot.ItemId)
			|| !SlotFreshness.IsValidIndex(i) || SlotFreshness[i] < 0.f)
		{
			continue;
		}
		float Hours = 0.f; // 已进腐败档：剩余 0
		if (SlotFreshness[i] >= SpoiledThreshold)
		{
			const float RatePerGameHour =
				ULDFoodSpoilageComponent::GetDecayPerGameHour(Slot.ItemId)
				* Multiplier;
			if (RatePerGameHour <= 0.f)
			{
				continue; // 倍率配 0 时永不腐败，不计入最快件
			}
			Hours = (SlotFreshness[i] - SpoiledThreshold) / RatePerGameHour;
		}
		if (BestHours < 0.f || Hours < BestHours)
		{
			BestHours = Hours;
			OutSlotIndex = i;
		}
	}
	return BestHours;
}

float ALDRootCellar::SettleFreshnessNow()
{
	EnsureSlots();
	ALDDayNightCycle* Cycle = ResolveDayNight();
	if (!Cycle)
	{
		return 0.f; // 关卡无昼夜 Actor：不结算不崩，摆好后自动恢复
	}
	if (!bSelfSettleFreshness)
	{
		// 主线已接管统一结算：只同步锚点防将来切回自带结算时
		// 把接管期间的时长一次补结（双重腐败）
		AnchorDayCount = Cycle->DayCount;
		AnchorTimeOfDay = Cycle->TimeOfDay;
		bClockAnchorValid = true;
		return 0.f;
	}
	if (!bClockAnchorValid)
	{
		AnchorDayCount = Cycle->DayCount;
		AnchorTimeOfDay = Cycle->TimeOfDay;
		bClockAnchorValid = true;
		return 0.f; // 首拍只记锚点（新局/读档不补算）
	}
	const float ElapsedGameHours =
		(Cycle->DayCount - AnchorDayCount) * 24.f
		+ (Cycle->TimeOfDay - AnchorTimeOfDay);
	AnchorDayCount = Cycle->DayCount;
	AnchorTimeOfDay = Cycle->TimeOfDay;
	// 时钟倒退（读档落更早时刻/调试改时）不结算；正向跳变
	// （睡眠/调试快进）封顶补算，防食物一次烂光（同腐败组件）
	if (ElapsedGameHours <= 0.f)
	{
		RefreshPreservationNow();
		return 0.f;
	}
	const float SettledHours =
		FMath::Min(ElapsedGameHours, FMath::Max(MaxCatchUpGameHours, 0.f));
	if (AdvanceFreshnessInternal(SettledHours))
	{
		// 仅档位跨越标脏（数值滑动不标，防每拍触发自动存；
		// 下一次任意标脏的自动存会带上最新新鲜度）
		ULDSaveSubsystem::MarkDirty(this);
	}
	RefreshPreservationNow(); // 外部伤害跌破破损线在一拍/一次存取内跟上
	return SettledHours;
}

void ALDRootCellar::AdvanceFreshness(float GameHours)
{
	if (GameHours <= 0.f)
	{
		return;
	}
	// 显式推进不受 bSelfSettleFreshness 约束：调用方即结算
	// 拥有者（调试/主线统一结算钩子调本函数推进，见 Docs §4）
	if (AdvanceFreshnessInternal(GameHours))
	{
		ULDSaveSubsystem::MarkDirty(this);
	}
	// 同步时钟锚点，防定时器下一拍把同一段时长重复结算
	if (ALDDayNightCycle* Cycle = ResolveDayNight())
	{
		AnchorDayCount = Cycle->DayCount;
		AnchorTimeOfDay = Cycle->TimeOfDay;
		bClockAnchorValid = true;
	}
	RefreshTimer();
}

bool ALDRootCellar::AdvanceFreshnessInternal(float GameHours)
{
	EnsureSlots();
	NormalizeFreshness();
	const float Multiplier = GetSpoilageRateMultiplier();
	ULDFoodSpoilageComponent* Spoilage = ResolveSpoilage();
	auto BandFor = [Spoilage](float Freshness) -> ELDFoodFreshnessBand
	{
		return Spoilage ? Spoilage->BandForFreshness(Freshness)
			: ULDFoodSpoilageComponent::BandForFreshnessDefault(Freshness);
	};
	bool bBandChanged = false;
	for (int32 i = 0; i < Slots.Num(); ++i)
	{
		const FLDItemStack& Slot = Slots[i];
		if (Slot.IsEmpty()
			|| !ULDFoodSpoilageComponent::IsPerishable(Slot.ItemId)
			|| !SlotFreshness.IsValidIndex(i) || SlotFreshness[i] < 0.f)
		{
			continue;
		}
		const float OldFreshness = SlotFreshness[i];
		const float Decay =
			ULDFoodSpoilageComponent::GetDecayPerGameHour(Slot.ItemId)
			* Multiplier * GameHours;
		SlotFreshness[i] = FMath::Clamp(OldFreshness - Decay, 0.f, 100.f);
		const ELDFoodFreshnessBand OldBand = BandFor(OldFreshness);
		const ELDFoodFreshnessBand NewBand = BandFor(SlotFreshness[i]);
		if (NewBand != OldBand)
		{
			bBandChanged = true;
			OnFreshnessBandChanged.Broadcast(this, i, Slot.ItemId,
				OldBand, NewBand);
		}
	}
	return bBandChanged;
}

int32 ALDRootCellar::AddItem(FName ItemId, int32 Count)
{
	if (Count <= 0)
	{
		return 0;
	}
	SettleFreshnessNow(); // 合并档位判定按当刻新鲜度
	const int32 Leftover = AddToSlots(ItemId, Count);
	if (Leftover < Count)
	{
		NotifyContentsChanged();
	}
	return Leftover;
}

bool ALDRootCellar::AddItemWithDurability(FName ItemId, float Durability)
{
	if (Durability < 0.f)
	{
		return AddItem(ItemId, 1) == 0; // 无耐久概念走普通入窖
	}
	if (Durability == 0.f)
	{
		return false; // 已损坏件不入窖（损坏即消失口径，同背包）
	}
	if (!LDItems::FindDef(ItemId, ItemTable))
	{
		return false; // 未知物品拒绝入窖（同 AddItem）
	}
	SettleFreshnessNow();
	EnsureSlots();
	for (int32 i = 0; i < Slots.Num(); ++i)
	{
		if (!Slots[i].IsEmpty())
		{
			continue;
		}
		// 独占空格、恒 1 件：不同耐久永不合并，也不并入已有堆叠
		Slots[i].ItemId = ItemId;
		Slots[i].Count = 1;
		Slots[i].Durability = Durability;
		if (SlotFreshness.IsValidIndex(i))
		{
			SlotFreshness[i] = -1.f; // 带耐久件无新鲜度概念
		}
		NotifyContentsChanged();
		return true;
	}
	return false; // 无空格
}

int32 ALDRootCellar::TransferToCellar(ULDInventoryComponent* Inventory,
	int32 BackpackSlotIndex, int32 Count)
{
	if (!Inventory)
	{
		return 0;
	}
	SettleFreshnessNow(); // 合并档位判定按当刻新鲜度
	EnsureSlots();
	const TArray<FLDItemStack> BackpackSlots = Inventory->GetSlots();
	if (!BackpackSlots.IsValidIndex(BackpackSlotIndex)
		|| BackpackSlots[BackpackSlotIndex].IsEmpty())
	{
		return 0;
	}
	const FLDItemStack Source = BackpackSlots[BackpackSlotIndex];

	if (Source.HasDurability())
	{
		// 带耐久单件整件转：先确认窖内有空格才动背包，满窖返回
		// 0 且背包不动（不吞物）
		int32 EmptyIndex = INDEX_NONE;
		for (int32 i = 0; i < Slots.Num(); ++i)
		{
			if (Slots[i].IsEmpty())
			{
				EmptyIndex = i;
				break;
			}
		}
		if (EmptyIndex == INDEX_NONE)
		{
			return 0;
		}
		FName TakenId = NAME_None;
		float TakenDurability = -1.f;
		if (!Inventory->TakeOneFromSlot(BackpackSlotIndex, TakenId, TakenDurability))
		{
			return 0;
		}
		if (!Slots[EmptyIndex].IsEmpty())
		{
			// 空格在取出期间被事件监听占用（异常路径）：退回
			// 背包（装不下进带耐久溢出暂存），不丢物
			if (TakenDurability > 0.f)
			{
				Inventory->GrantItemWithDurability(TakenId, TakenDurability);
			}
			else
			{
				Inventory->GrantItems({ FLDItemAmount(TakenId, 1) });
			}
			return 0;
		}
		// 耐久原样落格（脏数据 Count>1 时 TakeOneFromSlot 输出
		// -1、耐久留在背包原格，本件按无耐久单件入窖，防同一
		// 耐久复制，与背包穿戴口径一致）
		Slots[EmptyIndex].ItemId = TakenId;
		Slots[EmptyIndex].Count = 1;
		Slots[EmptyIndex].Durability = TakenDurability;
		if (SlotFreshness.IsValidIndex(EmptyIndex))
		{
			SlotFreshness[EmptyIndex] = -1.f;
		}
		NotifyContentsChanged();
		return 1;
	}

	// 源格新鲜度：容量预检/合并判定按源档位，落格后 AddToSlots
	// diff 加权交接，腐败食物进窖不洗白（口径同储物箱互转）。
	ULDFoodSpoilageComponent* Spoilage = ResolveSpoilage();
	const float SourceFreshness = Spoilage
		? Spoilage->GetSlotFreshness(BackpackSlotIndex) : -1.f;
	const bool bPerishableHandoff = Spoilage && SourceFreshness >= 0.f
		&& ULDFoodSpoilageComponent::IsPerishable(Source.ItemId);
	const int32 Desired = Count <= 0 ? Source.Count
		: FMath::Min(Count, Source.Count);
	const int32 Movable = FMath::Min(Desired,
		CapacityForWithFreshness(Source.ItemId,
			bPerishableHandoff ? SourceFreshness : 100.f));
	if (Movable <= 0)
	{
		return 0; // 满窖：背包一格不动
	}
	// 按格取出：逐件 TakeOneFromSlot 是唯一只动指定格的现成
	// 口径（DiscardFromSlot 会广播丢弃、RemoveItem 跨堆叠扣，
	// 都不能用；同储物箱互转）。取出量以 Movable 封顶，溢出
	// 补入回填源格不改变净转移量。
	int32 Taken = 0;
	while (Taken < Movable)
	{
		FName TakenId = NAME_None;
		float TakenDurability = -1.f;
		if (!Inventory->TakeOneFromSlot(BackpackSlotIndex, TakenId, TakenDurability))
		{
			break;
		}
		if (TakenId != Source.ItemId)
		{
			// 防御：源格被溢出补入换成异种物品时不误转，退回
			// 背包后停（正常路径走不到）
			if (TakenDurability > 0.f)
			{
				Inventory->GrantItemWithDurability(TakenId, TakenDurability);
			}
			else
			{
				Inventory->GrantItems({ FLDItemAmount(TakenId, 1) });
			}
			break;
		}
		++Taken;
	}
	if (Taken <= 0)
	{
		return 0;
	}
	const int32 Leftover = AddToSlots(Source.ItemId, Taken,
		bPerishableHandoff ? SourceFreshness : 100.f);
	if (Leftover > 0)
	{
		// 容量预检后仍有剩余（取出期间窖被监听改动）：退回
		// 背包（带源新鲜度退回不洗白），装不下进溢出暂存随
		// 存档补发，不丢物
		const int32 StillLeft = bPerishableHandoff
			? Inventory->AddItemWithFreshness(Source.ItemId, Leftover, SourceFreshness)
			: Leftover;
		if (StillLeft > 0)
		{
			Inventory->GrantItems({ FLDItemAmount(Source.ItemId, StillLeft) });
		}
	}
	NotifyContentsChanged();
	return Taken - Leftover;
}

int32 ALDRootCellar::TransferToBackpack(ULDInventoryComponent* Inventory,
	int32 CellarSlotIndex, int32 Count)
{
	if (!Inventory)
	{
		return 0;
	}
	SettleFreshnessNow(); // 交接新鲜度按当刻值
	EnsureSlots();
	if (!Slots.IsValidIndex(CellarSlotIndex) || Slots[CellarSlotIndex].IsEmpty())
	{
		return 0;
	}
	const FLDItemStack Source = Slots[CellarSlotIndex];

	if (Source.HasDurability() && Source.Count == 1)
	{
		// 带耐久单件整件转：先清窖格再入包，入包失败（无空格/
		// 超重）原样恢复窖格，满包不吞物、耐久不重置
		Slots[CellarSlotIndex].Clear();
		if (Inventory->AddItemWithDurability(Source.ItemId, Source.Durability))
		{
			if (SlotFreshness.IsValidIndex(CellarSlotIndex))
			{
				SlotFreshness[CellarSlotIndex] = -1.f;
			}
			NotifyContentsChanged();
			return 1;
		}
		Slots[CellarSlotIndex] = Source;
		return 0;
	}

	// 普通堆叠（及脏数据带耐久多件格：转出件按无耐久、耐久留
	// 窖格，与背包 TakeOneFromSlot 脏数据口径一致）。源格
	// 新鲜度精确交接回背包，放久的食物取回不洗白。
	ULDFoodSpoilageComponent* Spoilage = ResolveSpoilage();
	const float SourceFreshness = SlotFreshness.IsValidIndex(CellarSlotIndex)
		? SlotFreshness[CellarSlotIndex] : -1.f;
	const bool bPerishableHandoff = SourceFreshness >= 0.f
		&& ULDFoodSpoilageComponent::IsPerishable(Source.ItemId);
	const int32 Desired = Count <= 0 ? Source.Count
		: FMath::Min(Count, Source.Count);
	const int32 Movable = FMath::Min(Desired,
		Inventory->CapacityForWithFreshness(Source.ItemId,
			bPerishableHandoff ? SourceFreshness : 100.f));
	if (Movable <= 0)
	{
		return 0; // 满包/超重：窖格不动，物品留窖不进溢出暂存
	}
	// 落格前快照背包格与旧新鲜度，落格后 diff 加权交接
	// （同储物箱取出；无腐败组件时背包侧无新鲜度数组可写，
	// 交接跳过，入包合并判定由背包组件自行兜底）
	TArray<FLDItemStack> BackpackBefore;
	TArray<float> BackpackFreshBefore;
	if (bPerishableHandoff && Spoilage)
	{
		BackpackBefore = Inventory->GetSlots();
		for (int32 i = 0; i < BackpackBefore.Num(); ++i)
		{
			BackpackFreshBefore.Add(Spoilage->GetSlotFreshness(i));
		}
	}
	Slots[CellarSlotIndex].Count -= Movable;
	if (Slots[CellarSlotIndex].Count <= 0)
	{
		Slots[CellarSlotIndex].Clear();
		if (SlotFreshness.IsValidIndex(CellarSlotIndex))
		{
			SlotFreshness[CellarSlotIndex] = -1.f;
		}
	}
	const int32 Leftover = Inventory->AddItemWithFreshness(Source.ItemId, Movable,
		bPerishableHandoff ? SourceFreshness : 100.f);
	if (bPerishableHandoff && Spoilage)
	{
		const TArray<FLDItemStack> BackpackAfter = Inventory->GetSlots();
		for (int32 i = 0; i < BackpackAfter.Num() && i < BackpackBefore.Num(); ++i)
		{
			if (BackpackAfter[i].ItemId != Source.ItemId
				|| BackpackAfter[i].IsEmpty()) continue;
			const int32 OldCount = (BackpackBefore[i].ItemId == Source.ItemId
				&& !BackpackBefore[i].IsEmpty()) ? BackpackBefore[i].Count : 0;
			const int32 Added = BackpackAfter[i].Count - OldCount;
			if (Added <= 0) continue;
			const float OldFresh = BackpackFreshBefore[i] >= 0.f
				? BackpackFreshBefore[i] : SourceFreshness;
			Spoilage->SetSlotFreshness(i,
				(OldFresh * OldCount + SourceFreshness * Added)
					/ FMath::Max(1, BackpackAfter[i].Count));
		}
	}
	if (Leftover > 0)
	{
		// 容量预检后仍有剩余（异常路径）：放回窖内（带源新鲜度
		// 不洗白），仍放不下则进背包溢出暂存并警告，不丢物
		const int32 BackLeftover = AddToSlots(Source.ItemId, Leftover,
			bPerishableHandoff ? SourceFreshness : 100.f);
		if (BackLeftover > 0)
		{
			UE_LOG(LogLDRootCellar, Warning,
				TEXT("地窖 %s 取出 %s x%d 入包剩余 %d 且放不回窖内，进背包溢出暂存"),
				*GetName(), *Source.ItemId.ToString(), Movable, BackLeftover);
			Inventory->GrantItems({ FLDItemAmount(Source.ItemId, BackLeftover) });
		}
	}
	NotifyContentsChanged();
	return Movable - Leftover;
}

TArray<FLDItemStack> ALDRootCellar::TakeAllContents(TArray<float>& OutFreshness)
{
	SettleFreshnessNow();
	EnsureSlots();
	TArray<FLDItemStack> Contents;
	OutFreshness.Reset();
	for (int32 i = 0; i < Slots.Num(); ++i)
	{
		if (!Slots[i].IsEmpty())
		{
			Contents.Add(Slots[i]);
			OutFreshness.Add(SlotFreshness.IsValidIndex(i)
				? SlotFreshness[i] : -1.f);
			Slots[i].Clear();
			if (SlotFreshness.IsValidIndex(i))
			{
				SlotFreshness[i] = -1.f;
			}
		}
	}
	if (!Contents.IsEmpty())
	{
		NotifyContentsChanged();
	}
	return Contents;
}

FLDRootCellarSaveData ALDRootCellar::ExportState()
{
	SettleFreshnessNow(); // 导出当刻新鲜度（非 const 的原因，见头文件）
	EnsureSlots();
	FLDRootCellarSaveData Data;
	Data.CellarId = CellarId;
	Data.Location = GetActorLocation();
	Data.Health = Health;
	Data.Slots = Slots;
	Data.SlotFreshness = SlotFreshness;
	return Data;
}

void ALDRootCellar::ImportState(const FLDRootCellarSaveData& Data)
{
	// CellarId 以本窖配置/派生为准不被存档覆盖；对不上号只
	// 警告（主线按 Id 对号恢复，走到这里说明对号有误）
	if (!Data.CellarId.IsNone() && Data.CellarId != CellarId)
	{
		UE_LOG(LogLDRootCellar, Warning,
			TEXT("地窖 %s（%s）收到 Id 为 %s 的存档数据，仍按本窖恢复内容，请检查存档对号"),
			*GetName(), *CellarId.ToString(), *Data.CellarId.ToString());
	}
	// Location 只校验不传送：自建件位置以建造记录为准、预置
	// 件以关卡摆放为准，偏差过大说明对号/落点有误
	if (!Data.Location.IsNearlyZero()
		&& FVector::Dist2D(Data.Location, GetActorLocation()) > 300.f)
	{
		UE_LOG(LogLDRootCellar, Warning,
			TEXT("地窖 %s（%s）存档落点与当刻位置水平偏差超过 300cm，内容仍恢复到本窖，不传送"),
			*GetName(), *CellarId.ToString());
	}
	// 格数按当前 SlotCount 对齐（调参改小容量时尾部截断并
	// 警告，不静默丢物；同储物箱 ImportState）
	const int32 TargetSlots = FMath::Max(SlotCount, 1);
	if (Data.Slots.Num() > TargetSlots)
	{
		int32 TruncatedStacks = 0;
		for (int32 i = TargetSlots; i < Data.Slots.Num(); ++i)
		{
			if (!Data.Slots[i].IsEmpty())
			{
				++TruncatedStacks;
			}
		}
		if (TruncatedStacks > 0)
		{
			UE_LOG(LogLDRootCellar, Warning,
				TEXT("地窖 %s（%s）存档格数 %d 超过当前容量 %d，尾部 %d 格物品被截断（容量调参变更）"),
				*GetName(), *CellarId.ToString(), Data.Slots.Num(),
				TargetSlots, TruncatedStacks);
		}
	}
	TArray<FLDItemStack> NewSlots;
	NewSlots.SetNum(TargetSlots);
	TArray<float> NewFreshness;
	NewFreshness.Init(-1.f, TargetSlots);
	const int32 CopyNum = FMath::Min(Data.Slots.Num(), TargetSlots);
	for (int32 i = 0; i < CopyNum; ++i)
	{
		NewSlots[i] = Data.Slots[i];
		if (NewSlots[i].IsEmpty())
		{
			NewSlots[i].Clear(); // 坏档半空格规整为空格
		}
		else if (NewSlots[i].Durability < 0.f)
		{
			NewSlots[i].Durability = -1.f; // 负值统一 -1，同背包读档规整
		}
		if (Data.SlotFreshness.IsValidIndex(i) && Data.SlotFreshness[i] >= 0.f)
		{
			NewFreshness[i] = FMath::Clamp(Data.SlotFreshness[i], 0.f, 100.f);
		}
	}
	Slots = MoveTemp(NewSlots);
	SlotFreshness = MoveTemp(NewFreshness);
	NormalizeFreshness();
	// Health >=0 才恢复（-1 = 旧数据未知不覆盖；预置座靠它
	// 恢复破损状态，自建座与建造记录同刻导出数值一致）
	if (Data.Health >= 0.f)
	{
		Health = FMath::Clamp(Data.Health, 0.f, FMath::Max(MaxHealth, 1.f));
	}
	// 读档重置结算锚点（离线不补算）+ 保鲜生效状态对齐当刻
	// 不广播翻转（读档不刷 Toast，同温室 ImportState）
	bClockAnchorValid = false;
	bLastPreservationEffective = !IsBroken();
	RefreshVisual();
	NotifyContentsChanged(/*bMarkDirty=*/false); // 读档不标脏，防自动存回环
}

void ALDRootCellar::EnsureSlots()
{
	const int32 TargetSlots = FMath::Max(SlotCount, 1);
	if (Slots.Num() < TargetSlots)
	{
		Slots.SetNum(TargetSlots); // 只补空格不截断，运行时改小容量不丢物
	}
	if (SlotFreshness.Num() < Slots.Num())
	{
		const int32 OldNum = SlotFreshness.Num();
		SlotFreshness.SetNum(Slots.Num());
		for (int32 i = OldNum; i < SlotFreshness.Num(); ++i)
		{
			SlotFreshness[i] = -1.f; // SetNum 值初始化 0 须改回哨兵
		}
	}
}

void ALDRootCellar::NormalizeFreshness()
{
	EnsureSlots();
	for (int32 i = 0; i < Slots.Num(); ++i)
	{
		if (!SlotFreshness.IsValidIndex(i))
		{
			continue;
		}
		if (Slots[i].IsEmpty()
			|| !ULDFoodSpoilageComponent::IsPerishable(Slots[i].ItemId))
		{
			SlotFreshness[i] = -1.f;
		}
		else if (SlotFreshness[i] < 0.f)
		{
			SlotFreshness[i] = 100.f; // 易腐物未追踪按新鲜计（同腐败对账）
		}
		else
		{
			SlotFreshness[i] = FMath::Clamp(SlotFreshness[i], 0.f, 100.f);
		}
	}
}

int32 ALDRootCellar::AddToSlots(FName ItemId, int32 Count, float IncomingFreshness)
{
	if (Count <= 0)
	{
		return 0;
	}
	EnsureSlots();
	const FLDItemDef* Def = LDItems::FindDef(ItemId, ItemTable);
	if (!Def)
	{
		return Count; // 未知物品拒绝入窖（与背包 AddItem 同口径）
	}
	// 落格前快照件数与旧新鲜度，落格后 diff 加权写入平行
	// 数组（并入已有堆按旧/新件数加权，新开格即入窖新鲜度）
	TArray<int32> CountsBefore;
	CountsBefore.SetNum(Slots.Num());
	for (int32 i = 0; i < Slots.Num(); ++i)
	{
		CountsBefore[i] = (Slots[i].ItemId == ItemId && !Slots[i].IsEmpty())
			? Slots[i].Count : 0;
	}
	const TArray<float> FreshnessBefore = SlotFreshness;

	int32 Remaining = FMath::Min(Count,
		CapacityForWithFreshness(ItemId, IncomingFreshness));
	const int32 ToAdd = Remaining;
	// 先填已有堆叠（带耐久格永不并入；易腐食物只填同
	// 新鲜度档堆叠，跨档另开新格）
	for (int32 i = 0; i < Slots.Num(); ++i)
	{
		FLDItemStack& Slot = Slots[i];
		if (Remaining <= 0)
		{
			break;
		}
		if (!Slot.IsEmpty() && Slot.ItemId == ItemId && !Slot.HasDurability()
			&& Slot.Count < Def->MaxStack
			&& CanMergeWithFreshness(ItemId,
				SlotFreshness.IsValidIndex(i) ? SlotFreshness[i] : -1.f,
				IncomingFreshness))
		{
			const int32 Add = FMath::Min(Remaining, Def->MaxStack - Slot.Count);
			Slot.Count += Add;
			Remaining -= Add;
		}
	}
	// 再开新格
	for (FLDItemStack& Slot : Slots)
	{
		if (Remaining <= 0)
		{
			break;
		}
		if (Slot.IsEmpty())
		{
			const int32 Add = FMath::Min(Remaining, Def->MaxStack);
			Slot.ItemId = ItemId;
			Slot.Count = Add;
			Slot.Durability = -1.f;
			Remaining -= Add;
		}
	}
	// 新鲜度 diff 加权（非易腐物恒 -1；易腐物入窖新鲜度
	// <0 按 100 计，与合并判定同口径）
	if (ULDFoodSpoilageComponent::IsPerishable(ItemId))
	{
		const float Incoming = IncomingFreshness >= 0.f
			? FMath::Clamp(IncomingFreshness, 0.f, 100.f) : 100.f;
		for (int32 i = 0; i < Slots.Num(); ++i)
		{
			if (Slots[i].ItemId != ItemId || Slots[i].IsEmpty()
				|| !SlotFreshness.IsValidIndex(i))
			{
				continue;
			}
			const int32 Added = Slots[i].Count - CountsBefore[i];
			if (Added <= 0)
			{
				continue;
			}
			const float OldFresh = (FreshnessBefore.IsValidIndex(i)
				&& FreshnessBefore[i] >= 0.f)
				? FreshnessBefore[i] : Incoming;
			SlotFreshness[i] =
				(OldFresh * CountsBefore[i] + Incoming * Added)
				/ FMath::Max(1, Slots[i].Count);
		}
	}
	return Count - (ToAdd - Remaining);
}

bool ALDRootCellar::CanMergeWithFreshness(
	FName ItemId, float FreshnessA, float FreshnessB) const
{
	if (!ULDFoodSpoilageComponent::IsPerishable(ItemId))
	{
		return true;
	}
	if (ULDFoodSpoilageComponent* Spoilage = ResolveSpoilage())
	{
		return Spoilage->CanMergeStacks(ItemId, FreshnessA, FreshnessB);
	}
	// 无腐败组件兜底：按默认阈值分档，同档才合并（<0 按新鲜档）
	const float A = FreshnessA >= 0.f ? FreshnessA : 100.f;
	const float B = FreshnessB >= 0.f ? FreshnessB : 100.f;
	return ULDFoodSpoilageComponent::BandForFreshnessDefault(A)
		== ULDFoodSpoilageComponent::BandForFreshnessDefault(B);
}

ULDFoodSpoilageComponent* ALDRootCellar::ResolveSpoilage() const
{
	APawn* PlayerPawn = UGameplayStatics::GetPlayerPawn(this, 0);
	return PlayerPawn
		? PlayerPawn->FindComponentByClass<ULDFoodSpoilageComponent>() : nullptr;
}

ALDDayNightCycle* ALDRootCellar::ResolveDayNight()
{
	if (ALDDayNightCycle* Cached = CachedDayNight.Get())
	{
		return Cached;
	}
	if (UWorld* World = GetWorld())
	{
		TArray<AActor*> CycleActors;
		UGameplayStatics::GetAllActorsOfClass(World,
			ALDDayNightCycle::StaticClass(), CycleActors);
		for (AActor* Actor : CycleActors)
		{
			if (ALDDayNightCycle* Cycle = Cast<ALDDayNightCycle>(Actor))
			{
				CachedDayNight = Cycle;
				return Cycle;
			}
		}
	}
	return nullptr;
}

bool ALDRootCellar::HasPerishableContents() const
{
	for (int32 i = 0; i < Slots.Num(); ++i)
	{
		if (!Slots[i].IsEmpty()
			&& ULDFoodSpoilageComponent::IsPerishable(Slots[i].ItemId)
			&& (!SlotFreshness.IsValidIndex(i) || SlotFreshness[i] != 0.f))
		{
			// 新鲜度已归 0 的格不再衰减，不为它跑表；新入窖
			// 物品经 NotifyContentsChanged 重新启表
			return true;
		}
	}
	return false;
}

void ALDRootCellar::RefreshTimer()
{
	UWorld* World = GetWorld();
	if (!World)
	{
		return;
	}
	FTimerManager& Timers = World->GetTimerManager();
	if (!HasPerishableContents())
	{
		Timers.ClearTimer(SettlementTimer); // 空窖/无易腐物零轮询
	}
	else if (!Timers.IsTimerActive(SettlementTimer))
	{
		const float Interval = FMath::Max(CheckIntervalSeconds, 5.f);
		// 首拍随机错峰：多座地窖不与菜园/发酵桶同帧齐跳
		Timers.SetTimer(SettlementTimer, this,
			&ALDRootCellar::SettlementCheck, Interval, /*bLoop=*/true,
			/*FirstDelay=*/FMath::FRandRange(0.1f, Interval));
	}
}

void ALDRootCellar::SettlementCheck()
{
	// 一拍惰性结算 + 复查破损/保鲜（外部伤害、季节更替在
	// 一拍内跟上）；易腐物烂完/取空后 RefreshTimer 停表
	SettleFreshnessNow();
	RefreshTimer();
}

void ALDRootCellar::NotifyContentsChanged(bool bMarkDirty)
{
	if (bMarkDirty)
	{
		// 内容变化标脏合并自动存（存档 v35 接入后落盘；接入前
		// MarkDirty 只是合并其他系统的自动存，无副作用）
		ULDSaveSubsystem::MarkDirty(this);
	}
	OnCellarContentsChanged.Broadcast(this);
	RefreshTimer();
}

void ALDRootCellar::ResolveBodyVisual()
{
	if (!Mesh || Mesh->GetStaticMesh())
	{
		return; // 蓝图/关卡已指定正式网格：以其为准，不覆盖不染色
	}
	// 占位土台：引擎 Cube 压扁成 210x210x24cm 土台+深褐染色，
	// 与窖盖/木轨/通风管组成整窖，不隐形不白膜。加载失败
	// 静默（保鲜数值照常运转）。
	if (UStaticMesh* Cube = LoadObject<UStaticMesh>(
		nullptr, TEXT("/Engine/BasicShapes/Cube.Cube")))
	{
		Mesh->SetStaticMesh(Cube);
		Mesh->SetRelativeScale3D(FVector(
			SlabSizeCm / 100.f, SlabSizeCm / 100.f, SlabHeightCm / 100.f));
		Mesh->SetRelativeLocation(FVector(0.f, 0.f, SlabHeightCm / 2.f));
		ApplyPlaceholderTint(BodyTintMaterial, Mesh, SlabColor());
	}
}

void ALDRootCellar::EnsureAssemblyVisuals()
{
	// 引擎基础形拼装（Cube/Cylinder 100cm 基准，正面朝 +Y）：
	// 窖盖 160x160 压土台（姿态在 RefreshVisual）、双木轨贴
	// 窖盖前后缘、铁环拉手在窖盖正面、通风管立土台后角。
	// 蓝图已给组件指定网格时不覆盖（只补缺失的）。加载失败
	// 静默（保鲜数值照常运转）。
	UStaticMesh* Cube = LoadObject<UStaticMesh>(
		nullptr, TEXT("/Engine/BasicShapes/Cube.Cube"));
	if (!Cube)
	{
		return;
	}
	auto SetupPart = [this, Cube](UStaticMeshComponent* Part,
		const FVector& SizeCm, const FVector& LocationCm,
		UMaterialInstanceDynamic*& TintMaterial, const FLinearColor& Color)
	{
		if (Part && !Part->GetStaticMesh())
		{
			Part->SetStaticMesh(Cube);
			Part->SetRelativeScale3D(SizeCm / 100.f);
			Part->SetRelativeLocation(LocationCm);
			ApplyPlaceholderTint(TintMaterial, Part, Color);
		}
	};
	SetupPart(HatchMesh,
		FVector(HatchSizeCm, HatchSizeCm, HatchThicknessCm),
		FVector(0.f, 0.f, SlabHeightCm + HatchThicknessCm / 2.f),
		HatchTintMaterial, HatchColor());
	// 双木轨：贴窖盖前后缘（y=±89）压在土台上，框出窖口范围
	SetupPart(RailMeshA, FVector(190.f, 18.f, 16.f),
		FVector(0.f, 89.f, SlabHeightCm + 8.f), RailTintMaterialA, RailColor());
	SetupPart(RailMeshB, FVector(190.f, 18.f, 16.f),
		FVector(0.f, -89.f, SlabHeightCm + 8.f), RailTintMaterialB, RailColor());
	// 铁环拉手：窖盖正面（+Y 侧）小铁牌，标识开盖面；开盖时
	// 隐藏（拉手随盖翻走的近似，见 RefreshVisual）
	SetupPart(HandleMesh, FVector(36.f, 6.f, 10.f),
		FVector(0.f, 62.f, SlabHeightCm + HatchThicknessCm + 5.f),
		HandleTintMaterial, HandleColor());
	// 通风管：土台后角（-X,+Y 外侧避开窖盖翻转区）立管
	if (VentPipeMesh && !VentPipeMesh->GetStaticMesh())
	{
		if (UStaticMesh* Cylinder = LoadObject<UStaticMesh>(
			nullptr, TEXT("/Engine/BasicShapes/Cylinder.Cylinder")))
		{
			VentPipeMesh->SetStaticMesh(Cylinder);
			VentPipeMesh->SetRelativeScale3D(FVector(0.28f, 0.28f, 0.9f));
			VentPipeMesh->SetRelativeLocation(FVector(
				-88.f, 88.f, SlabHeightCm + 45.f));
			ApplyPlaceholderTint(VentPipeTintMaterial, VentPipeMesh,
				VentPipeColor());
		}
	}
}

void ALDRootCellar::RefreshVisual()
{
	// 窖盖状态色：破损锈褐提示保鲜失效（只染本类占位窖盖，
	// 正式网格时 HatchTintMaterial 为空跳过染色，开合姿态
	// 仍套用——正式窖盖网格同样绕后缘翻转）
	if (HatchTintMaterial)
	{
		ApplyPlaceholderTint(HatchTintMaterial, HatchMesh,
			IsBroken() ? HatchBrokenColor() : HatchColor());
	}
	if (HandleMesh)
	{
		HandleMesh->SetVisibility(!bHatchOpen);
	}
	if (!HatchMesh)
	{
		return;
	}
	// 铰链在窖盖后缘（-Y 侧）下沿，盖心相对铰链的偏移绕 +X
	// 轴旋转实现开合（同储物箱箱盖口径，避免绕自身中心翻转）
	const FVector Hinge(0.f, -HatchSizeCm / 2.f, SlabHeightCm);
	const FVector HatchCenterOffset(0.f,
		HatchSizeCm / 2.f, HatchThicknessCm / 2.f);
	if (bHatchOpen)
	{
		const FVector RotatedOffset = HatchCenterOffset.RotateAngleAxis(
			HatchOpenAngleDeg, FVector::ForwardVector);
		HatchMesh->SetRelativeLocation(Hinge + RotatedOffset);
		HatchMesh->SetRelativeRotation(FQuat(FVector::ForwardVector,
			FMath::DegreesToRadians(HatchOpenAngleDeg)));
	}
	else
	{
		HatchMesh->SetRelativeLocation(Hinge + HatchCenterOffset);
		HatchMesh->SetRelativeRotation(FRotator::ZeroRotator);
	}
}

void ALDRootCellar::ApplyPlaceholderTint(UMaterialInstanceDynamic*& Mid,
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
		// （与温室占位色同口径）
		Mid->SetVectorParameterValue(TEXT("Color"), Color);
		Mid->SetVectorParameterValue(TEXT("BaseColor"), Color);
		Mid->SetVectorParameterValue(TEXT("Tint"), Color);
	}
}

#include "World/LDWanderingTrader.h"
#include "Components/CapsuleComponent.h"
#include "Components/SkeletalMeshComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/StaticMesh.h"
#include "Engine/World.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "Kismet/GameplayStatics.h"
#include "LDDayNightCycle.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "Systems/LDInventoryComponent.h"
#include "Systems/LDItemTypes.h"
#include "Systems/LDSaveSubsystem.h" // MarkDirty（买入扣库存标脏，v14）
#include "Systems/LDCampProsperityComponent.h" // 繁荣度买入折扣（v17）
#include "Systems/LDTraderReputationComponent.h" // 游商声望折扣/收购加成/稀有专属货解锁/成交涨点
#include "Systems/LDFoodSpoilageComponent.h" // 食物档位（腐败拒收/不新鲜半价，判据只此一处）

DEFINE_LOG_CATEGORY_STATIC(LogLDWanderingTrader, Log, All);

namespace
{
// 摊位拼装色（灰黄低饱和末世色，绝不白膜；FColor 为 sRGB，
// 构造 FLinearColor 时转线性，与储物箱/收集器占位色同口径）
FLinearColor StallColor()    { return FLinearColor(FColor(104, 84, 60)); }  // 旧木货箱
FLinearColor GoodsColor()    { return FLinearColor(FColor(88, 76, 54)); }   // 深一号货盒
FLinearColor BackpackColor() { return FLinearColor(FColor(78, 82, 62)); }   // 橄榄布背包
FLinearColor BedrollColor()  { return FLinearColor(FColor(96, 70, 52)); }   // 锈褐铺盖卷

FLDTraderStockEntry StockRow(const TCHAR* ItemId, int32 BuyPrice, int32 SellPrice, int32 MaxStock,
	ELDTraderReputationTier RequiredTier = ELDTraderReputationTier::Stranger)
{
	FLDTraderStockEntry Row;
	Row.ItemId = FName(ItemId);
	Row.BuyPrice = BuyPrice;
	Row.SellPrice = SellPrice;
	Row.StockCount = MaxStock;
	Row.MaxStock = MaxStock;
	Row.RequiredTier = RequiredTier;
	return Row;
}

FLDTraderSellPrice SellRow(const TCHAR* ItemId, int32 SellPrice)
{
	FLDTraderSellPrice Row;
	Row.ItemId = FName(ItemId);
	Row.SellPrice = SellPrice;
	return Row;
}

// 物品显示名（交易成交/失败文案用；无定义回退 ItemId）
FString ItemDisplayName(FName ItemId, const UDataTable* Table)
{
	if (const FLDItemDef* Def = LDItems::FindDef(ItemId, Table))
	{
		if (!Def->DisplayName.IsEmpty()) return Def->DisplayName.ToString();
	}
	return ItemId.ToString();
}

// 背包某格的食物档（判据只认腐败组件 GetSlotBand，与背包
// 标色同一套；背包拥有者无腐败组件时按不腐，旧口径全价）
ELDFoodFreshnessBand BandOfSlot(const ULDInventoryComponent* Inventory, int32 SlotIndex)
{
	if (Inventory && Inventory->GetOwner())
	{
		if (const ULDFoodSpoilageComponent* Spoilage =
			Inventory->GetOwner()->FindComponentByClass<ULDFoodSpoilageComponent>())
		{
			return Spoilage->GetSlotBand(SlotIndex);
		}
	}
	return ELDFoodFreshnessBand::NotPerishable;
}

// 买家/卖家身上的游商声望组件（挂主角，同繁荣度查找方式）；
// 无组件返回 nullptr，调用方按倍率 1/锁定行不可买处理。
ULDTraderReputationComponent* ReputationOf(ULDInventoryComponent* Inventory)
{
	return (Inventory && Inventory->GetOwner())
		? Inventory->GetOwner()->FindComponentByClass<ULDTraderReputationComponent>()
		: nullptr;
}

float ReputationSellMultiplier(ULDInventoryComponent* Inventory)
{
	const ULDTraderReputationComponent* Reputation = ReputationOf(Inventory);
	return Reputation ? Reputation->GetSellPriceMultiplier() : 1.f;
}

// 单件实际收购价（TrySell 计价与面板显示共用，防价签/实收
// 漂移）：不新鲜先乘腐败倍率、再乘声望倍率（最高 +10%），
// 一次向下取整、下限 1 币。防套利：卖价约买价 40%，乘 1.10
// 后仍远低于折扣后买价（合并买价倍率下限 0.75），改库存表
// 卖价占比时须复核（Docs/TraderReputation.md 第 3 条）。
int32 EffectiveSellUnitPrice(int32 FullPrice, bool bStale,
	float StaleMultiplier, float ReputationMultiplier)
{
	float Multiplier = ReputationMultiplier;
	if (bStale)
	{
		Multiplier *= FMath::Clamp(StaleMultiplier, 0.f, 1.f);
	}
	return FMath::Max(1, FMath::FloorToInt(FullPrice * Multiplier));
}
} // namespace

ALDWanderingTrader::ALDWanderingTrader()
{
	PrimaryActorTick.bCanEverTick = false; // 无 Tick：昼夜/朝向走低频定时器
	// 成人胶囊（与营地 NPC 同尺寸，骨骼网格 -88 偏移正好对齐）
	GetCapsuleComponent()->InitCapsuleSize(34.f, 88.f);
	bUseControllerRotationPitch = false;
	bUseControllerRotationYaw = false;
	bUseControllerRotationRoll = false;
	// 原地摆摊：无 AI 控制器、不自动附身，移动速度清零防外力滑走
	AIControllerClass = nullptr;
	AutoPossessAI = EAutoPossessAI::Disabled;
	UCharacterMovementComponent* Move = GetCharacterMovement();
	Move->MaxWalkSpeed = 0.f;
	Move->bOrientRotationToMovement = false;
	Move->JumpZVelocity = 0.f;
	// 骨骼网格留空：蓝图子类指定 Quaternius 幸存者模型（见头
	// 文件），C++ 不硬引用资产路径；网格不承伤不挡射线，交互
	// 命中走胶囊（与 NPC 同口径）
	if (USkeletalMeshComponent* Mesh = GetMesh())
	{
		Mesh->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	}

	DisplayName = FText::FromString(TEXT("游商"));

	// 摊位拼装件：无碰撞无阴影（默认均衡档不涨负载），位置在
	// EnsureStallVisuals 落地；蓝图指定人形网格后保留作摊位
	auto MakeStallPart = [this](const TCHAR* Name) -> UStaticMeshComponent*
	{
		UStaticMeshComponent* Part = CreateDefaultSubobject<UStaticMeshComponent>(Name);
		Part->SetupAttachment(RootComponent);
		Part->SetCollisionEnabled(ECollisionEnabled::NoCollision);
		Part->SetCastShadow(false);
		return Part;
	};
	StallCrateMesh = MakeStallPart(TEXT("StallCrateMesh"));
	GoodsBoxMesh = MakeStallPart(TEXT("GoodsBoxMesh"));
	BackpackMesh = MakeStallPart(TEXT("BackpackMesh"));
	BedrollMesh = MakeStallPart(TEXT("BedrollMesh"));

	// 默认库存表（29 件，均为已登记物品；卖价约为买价 40%，
	// 骨架值待真机手玩调）：食物/水/医疗/抗感染/弹药/种子/草药/
	// 火把/汽油桶（摩托燃料，2027-01-01 加油批新增常售行，
	// 每日 3 桶、买价 45 币压过工作台提炼的材料机会成本）
	Stock = {
		StockRow(TEXT("Food"),                 12, 5,  8),
		StockRow(TEXT("CookedFood"),           20, 8,  5),
		StockRow(TEXT("CleanWater"),           10, 4,  8),
		StockRow(TEXT("Bandage"),              18, 7,  6),
		StockRow(TEXT("AntiInfectionSerum"),   60, 24, 2, ELDTraderReputationTier::OldFriend), // 稀有货：老友解锁（血清另有制作/掉落来源）
		StockRow(TEXT("Ammo_9mm"),             5,  2,  30),
		StockRow(TEXT("Ammo_Arrow"),           5,  2,  30),
		StockRow(TEXT("CropSeed"),             8,  3,  10),
		StockRow(TEXT("Wheat"),                8,  3,  12), // 小麦（石磨磨坊原料，Docs/Mill.md；另有种植收获来源，Docs/WheatPlanting.md）
		StockRow(TEXT("WheatSeed"),            10, 4,  10), // 小麦种子（种植线，Docs/WheatPlanting.md：专用种子略贵于通用 CropSeed 买 8/卖 3，卖价 40% 口径；库存 10 颗够种满 6 块菜园并留补种，收获 85% 返种的缺口靠此补）
		StockRow(TEXT("Herb"),                 9,  4,  8),
		StockRow(TEXT("Torch"),                15, 6,  4),
		StockRow(TEXT("GasCan"),               45, 18, 3),
		// 武器配件 10 件（v17，Docs/WeaponMods.md §2 售价建议，
		// 骨架值待真机回校）：库存结构无每日轮换机制，故每件
		// MaxStock=1 限量上架、黎明刷新补 1；轮换上架待库存
		// 结构支持后再做，不假装已轮换。
		StockRow(TEXT("RedDotSight"),         120, 48, 1),
		StockRow(TEXT("Scope4x"),             220, 88, 1, ELDTraderReputationTier::OldFriend), // 稀有货：高级配件老友解锁
		StockRow(TEXT("Suppressor"),          180, 72, 1, ELDTraderReputationTier::OldFriend), // 稀有货：高级配件老友解锁
		StockRow(TEXT("Compensator"),         140, 56, 1),
		StockRow(TEXT("ExtendedMag"),         110, 44, 1),
		StockRow(TEXT("QuickMag"),            100, 40, 1),
		StockRow(TEXT("DrumMag"),             200, 80, 1, ELDTraderReputationTier::OldFriend), // 稀有货：高级配件老友解锁
		StockRow(TEXT("VerticalGrip"),         90, 36, 1),
		StockRow(TEXT("LaserSight"),          160, 64, 1),
		StockRow(TEXT("GripWrap"),             40, 16, 1),
		// 狙击线（2027-01-01）：长夜狙击步枪限量 1 把（与配件
		// 同口径 MaxStock=1、黎明刷新补 1），买价 650 币压过
		// 工作台自制（含 1 个 Scope4x）的机会成本，是「攒钱
		// 直购」捷径不是常规来源；7.62 狙击弹常售 20 发、
		// 单发 12 币（稀缺弹不贱卖，拆 5.56 自制更划算）。
		// 两件均已登记物品表尾部（LDItemTypes.cpp）。
		StockRow(TEXT("SniperRifle"),         650, 260, 1, ELDTraderReputationTier::Lifelong), // 专属货：生死之交解锁（直购捷径本为长线目标）
		StockRow(TEXT("Ammo_762"),             12, 5, 20, ELDTraderReputationTier::OldFriend), // 稀有货：稀缺狙击弹老友解锁
		// 麻痹涂层剂（2027-01-01 涂层掉落批，Docs/AmmoCoating.md
		// §7）：控场药不走尸体掉落，游商老友稀有货架每日限量
		// 2 件、买价 55 币（压过工作台草药×3+纤维×1 的材料
		// 机会成本，是省事捷径非常规来源）；毒/燃烧涂层剂不
		// 上架，野外掉落+自制已够（见文档来源表）
		StockRow(TEXT("ParalyzingCoating"),    55, 22, 2, ELDTraderReputationTier::OldFriend), // 稀有货：麻痹涂层剂老友解锁
		// 电子元件（2027-01-01 电子元件批，气象站传感核心
		// 造价物）：常售每日 2 件、买价 90/卖价 36、无声望
		// 门槛（保气象站不被声望卡死；野外另有搜刮刷新点
		// 优质/军用稀有池，游商是花钱保底路）。满包 TryBuy
		// 容量预检不扣币不吞货（既有口径）
		StockRow(TEXT("ElectronicParts"),      90, 36, 2),
		// 丝绸货（2027-01-02 丝绸下游批，Docs/SilkDownstream.md）：
		// 蚕丝常售每日 4 件、买价 15/收购价 6、无声望门槛
		// （没建蚕架也能花钱买丝织绸，价格压过自养机会成本）；
		// 丝绸老友稀有货每日 2 件、买价 70/收购价 28（成品绸
		// 是高级纺织材料，与抗感染药剂同走老友货架；自织
		// 蚕丝x4+布料x1 明显更划算，游商是省时捷径）。两行
		// SellPrice 即收购价（GetSellPrice 先查 Stock），故
		// SellPrices 不再重复登记。卖价均为买价 40%：声望
		// 收购加成最高 +10% 后蚕丝 6 币、丝绸 30 币，仍远低
		// 于折扣后买价下限（合并倍率下限 0.75：蚕丝 12 币、
		// 丝绸 53 币），无买卖套利；买蚕丝织丝绸再卖回
		// （4x15=60 币材料卖 28 币）亦不套利
		StockRow(TEXT("SilkThread"),          15, 6,  4),
		StockRow(TEXT("SilkCloth"),           70, 28, 2, ELDTraderReputationTier::OldFriend), // 稀有货：丝绸老友解锁
	};
	// 收购价表（只收不卖）：开局 0 币，玩家先卖采集/狩猎所得
	// 换币再买货。单价压低（木/石/纤维 1 币）防刷采集致富，
	// 加工品（木板）与狩猎品（兽皮）略高
	SellPrices = {
		SellRow(TEXT("Wood"),       1),
		SellRow(TEXT("Stone"),      1),
		SellRow(TEXT("Fiber"),      1),
		SellRow(TEXT("Scrap"),      3),
		SellRow(TEXT("Plank"),      3),
		SellRow(TEXT("DirtyWater"), 1),
		SellRow(TEXT("RawMeat"),    4),
		SellRow(TEXT("RawFish"),    3),
		SellRow(TEXT("CookedFish"), 9),
		SellRow(TEXT("Hide"),       6),
		SellRow(TEXT("Bone"),       2),
		SellRow(TEXT("Feather"),    1),
		SellRow(TEXT("DisinfectantBandage"), 10),
	};
}

void ALDWanderingTrader::BeginPlay()
{
	Super::BeginPlay();
	EnsureStallVisuals();
	// 先按当前昼夜落点同步一次（夜里开局直接隐藏），再起低频
	// 定时器查边沿（0.5s 与营地 NPC 转向同节奏，非 Tick）
	HandlePresenceCheck();
	if (UWorld* World = GetWorld())
	{
		World->GetTimerManager().SetTimer(PresenceTimer, this,
			&ALDWanderingTrader::HandlePresenceCheck, 0.5f, true);
	}
}

void ALDWanderingTrader::EndPlay(const EEndPlayReason::Type EndPlayReason)
{
	if (UWorld* World = GetWorld())
	{
		World->GetTimerManager().ClearTimer(PresenceTimer);
	}
	Super::EndPlay(EndPlayReason);
}

void ALDWanderingTrader::HandlePresenceCheck()
{
	// 昼夜系统无黎明委托可绑（边沿在系统内部），低频检查
	// IsNight/DayCount 边沿；关卡无昼夜系统时按白天常驻，
	// 不因缺系统让游商消失（骨架关卡可直接测交易）
	ALDDayNightCycle* DayNight = CachedDayNight.Get();
	if (!DayNight)
	{
		DayNight = Cast<ALDDayNightCycle>(
			UGameplayStatics::GetActorOfClass(this, ALDDayNightCycle::StaticClass()));
		CachedDayNight = DayNight;
	}
	const bool bNight = DayNight && DayNight->IsNight();
	const int32 Day = DayNight ? DayNight->DayCount : 1;

	if (!bPresenceInit)
	{
		// 首次同步只定显隐：库存是构造/蓝图满额，不算黎明刷新
		bPresenceInit = true;
		bWasNight = bNight;
		LastRefreshDay = Day;
		SetPresent(!bNight);
	}
	else
	{
		if (bWasNight && !bNight)
		{
			// 黎明边沿：回来摆摊 + 库存刷新到满额
			RefreshStockAtDawn();
			LastRefreshDay = Day;
		}
		else if (!bNight && Day != LastRefreshDay)
		{
			// 读档/调试跳时跨天落白天（没观测到夜）：按新一天
			// 刷新一次；同日重复检查不刷（LastRefreshDay 守卫）
			RefreshStockAtDawn();
			LastRefreshDay = Day;
		}
		bWasNight = bNight;
		SetPresent(!bNight);
	}

	// 到场时缓慢面向靠近的玩家（与 NPC 同口径：距离裁剪、
	// 每周期最多转 60°，不瞬间 snap）
	if (!bPresent || !bFacePlayerWhenNear) return;
	APawn* Player = UGameplayStatics::GetPlayerPawn(this, 0);
	if (!Player) return;
	const FVector ToPlayer = Player->GetActorLocation() - GetActorLocation();
	if (ToPlayer.Size2D() > FacePlayerRange) return;
	const float TargetYaw = ToPlayer.Rotation().Yaw;
	const float CurrentYaw = GetActorRotation().Yaw;
	if (FMath::Abs(FMath::FindDeltaAngleDegrees(CurrentYaw, TargetYaw)) < 5.f) return;
	SetActorRotation(FRotator(0.f, FMath::FixedTurn(CurrentYaw, TargetYaw, 60.f), 0.f));
}

void ALDWanderingTrader::SetPresent(bool bInPresent)
{
	if (bPresent == bInPresent && bPresenceInit)
	{
		// 首次同步时 bPresent 可能是构造默认值 true 且落点也是
		// 白天：状态本就一致，只需确保显隐与碰撞已落地（下方
		// 统一执行），不广播假变化
		SetActorHiddenInGame(!bInPresent);
		SetActorEnableCollision(bInPresent);
		return;
	}
	bPresent = bInPresent;
	SetActorHiddenInGame(!bPresent);
	SetActorEnableCollision(bPresent);
	OnPresenceChanged.Broadcast(this, bPresent);
	UE_LOG(LogLDWanderingTrader, Log, TEXT("游商 %s %s。"),
		*TraderId.ToString(), bPresent ? TEXT("到营地摆摊") : TEXT("夜里离开营地"));
}

void ALDWanderingTrader::RefreshStockAtDawn()
{
	for (FLDTraderStockEntry& Row : Stock)
	{
		Row.StockCount = FMath::Max(Row.MaxStock, 0);
	}
	OnStockChanged.Broadcast(this);
}

FLDWanderingTraderSaveData ALDWanderingTrader::ExportState() const
{
	FLDWanderingTraderSaveData Data;
	Data.bHasTraderStock = true;
	// 刷新日原样落盘；尚未昼夜同步时 LastRefreshDay=-1，
	// 写 0 表示未知（读档按恢复后的当前天数认领，见头文件）。
	// 夜里（尤其午夜后）存档 StockDay 小于存档 DayCount 是
	// 正常口径，不在此「修正」，否则读档会吞掉黎明刷新。
	Data.StockDay = FMath::Max(LastRefreshDay, 0);
	Data.StockCounts.Reserve(Stock.Num());
	for (const FLDTraderStockEntry& Row : Stock)
	{
		FLDWanderingTraderStockSaveEntry Entry;
		Entry.ItemId = Row.ItemId;
		Entry.StockCount = FMath::Max(Row.StockCount, 0);
		Data.StockCounts.Add(Entry);
	}
	return Data;
}

void ALDWanderingTrader::ImportState(const FLDWanderingTraderSaveData& Data)
{
	// 无库存数据的档（旧档默认/写档时关卡无游商）绝不覆盖
	// 活游商；恢复侧另有读入版本 <14 整段跳过的守卫（双保险，
	// 同伙伴犬口径）
	if (!Data.bHasTraderStock) return;

	// 按 ItemId 对号恢复剩余量：逐行消费一条同 ItemId 的存档
	// 条目（同 ItemId 多行时按行序一一对应，不串行）；钳到
	// [0, 当前 MaxStock]，防改表缩量后旧档刷出超额库存。档里
	// 没有的行（更新后新增商品）保持当前量并同样钳制；档里
	// 多余条目（商品已删）直接忽略。
	TArray<FLDWanderingTraderStockSaveEntry> Remaining = Data.StockCounts;
	for (FLDTraderStockEntry& Row : Stock)
	{
		const int32 MaxCount = FMath::Max(Row.MaxStock, 0);
		int32 SavedCount = Row.StockCount;
		for (int32 i = 0; i < Remaining.Num(); ++i)
		{
			if (Remaining[i].ItemId == Row.ItemId)
			{
				SavedCount = Remaining[i].StockCount;
				Remaining.RemoveAt(i);
				break;
			}
		}
		Row.StockCount = FMath::Clamp(SavedCount, 0, MaxCount);
	}

	// 同步昼夜守卫（防读档刷货的关键一步）：调用前存档子系统
	// 已把 DayCount/TimeOfDay 恢复到存档值，这里按落点认领
	// 刷新日与昼夜边沿——白天同日读档定时器见 Day==StockDay
	// 不刷新；夜里读档 bWasNight=true，黎明边沿照常刷新到
	// 满额；StockDay 未知（0）按恢复后的当前天数认领。反之
	// 若存档本就欠一次刷新（StockDay<当前天数且落点白天，
	// 如黎明后 0.5s 内存档），定时器下一拍按既有跨天逻辑
	// 刷新，属正常生成、不在此吞掉。
	ALDDayNightCycle* DayNight = CachedDayNight.Get();
	if (!DayNight)
	{
		DayNight = Cast<ALDDayNightCycle>(
			UGameplayStatics::GetActorOfClass(this, ALDDayNightCycle::StaticClass()));
		CachedDayNight = DayNight;
	}
	const bool bNight = DayNight && DayNight->IsNight();
	const int32 Day = DayNight ? DayNight->DayCount : 1;
	LastRefreshDay = Data.StockDay >= 1 ? Data.StockDay : Day;
	bWasNight = bNight;
	bPresenceInit = true;
	SetPresent(!bNight); // 到场显隐立即对齐落点，不等定时器
	OnStockChanged.Broadcast(this); // 交易面板事件驱动回刷
	// 读档不标脏（防自动存回环，同储物箱 ImportState 口径）
}

bool ALDWanderingTrader::Interact(AActor* Interactor)
{
	if (!bPresent) return false; // 夜里不在营地
	AActor* Who = Interactor;
	if (!Who) Who = UGameplayStatics::GetPlayerPawn(this, 0);
	if (!Who) return false;
	if (FVector::Dist(GetActorLocation(), Who->GetActorLocation()) > InteractRange)
	{
		return false; // 太远不触发，防隔墙交易
	}
	if (!OnTradeOpenRequested.IsBound())
	{
		return false; // 无监听不假装开面板（同储物箱口径）
	}
	OnTradeOpenRequested.Broadcast(this, Who);
	return true;
}

FText ALDWanderingTrader::GetInteractPrompt() const
{
	if (!bPresent)
	{
		return FText::FromString(TEXT("游商夜里不在营地，天亮再来"));
	}
	return FText::FromString(FString::Printf(TEXT("与%s交易"),
		DisplayName.IsEmpty() ? TEXT("游商") : *DisplayName.ToString()));
}

int32 ALDWanderingTrader::GetSellPrice(FName ItemId) const
{
	for (const FLDTraderStockEntry& Row : Stock)
	{
		if (Row.ItemId == ItemId) return FMath::Max(Row.SellPrice, 0);
	}
	for (const FLDTraderSellPrice& Row : SellPrices)
	{
		if (Row.ItemId == ItemId) return FMath::Max(Row.SellPrice, 0);
	}
	return 0;
}

bool ALDWanderingTrader::IsSellable(FName ItemId) const
{
	if (ItemId.IsNone() || ItemId == LDItems::OldCoinItemId()) return false;
	const FLDItemDef* Def = LDItems::FindDef(ItemId, ItemTable);
	if (!Def) return false; // 未知物品不收
	// 任务物品不可卖：与背包丢弃判定同口径（bDroppable=false
	// 即任务物品等不可丢弃物，Category 再兜一层）
	if (Def->Category == ELDItemCategory::QuestItem || !Def->bDroppable) return false;
	return GetSellPrice(ItemId) > 0;
}

int32 ALDWanderingTrader::CountSellableInBackpack(
	ULDInventoryComponent* Inventory, FName ItemId) const
{
	if (!Inventory || !IsSellable(ItemId)) return 0;
	int32 Total = 0;
	const TArray<FLDItemStack> Slots = Inventory->GetSlots();
	for (int32 i = 0; i < Slots.Num(); ++i)
	{
		// 带耐久单件不收、腐败档食物拒收：聚合只算无耐久且
		// 非腐败堆叠，与 TrySell 逐格扣除口径一致
		if (!Slots[i].IsEmpty() && Slots[i].ItemId == ItemId
			&& !Slots[i].HasDurability()
			&& BandOfSlot(Inventory, i) != ELDFoodFreshnessBand::Spoiled)
		{
			Total += Slots[i].Count;
		}
	}
	return Total;
}

int32 ALDWanderingTrader::CountSpoiledInBackpack(
	ULDInventoryComponent* Inventory, FName ItemId) const
{
	if (!Inventory || !IsSellable(ItemId)) return 0;
	int32 Total = 0;
	const TArray<FLDItemStack> Slots = Inventory->GetSlots();
	for (int32 i = 0; i < Slots.Num(); ++i)
	{
		if (!Slots[i].IsEmpty() && Slots[i].ItemId == ItemId
			&& !Slots[i].HasDurability()
			&& BandOfSlot(Inventory, i) == ELDFoodFreshnessBand::Spoiled)
		{
			Total += Slots[i].Count;
		}
	}
	return Total;
}

int32 ALDWanderingTrader::GetEffectiveSellPrice(
	ULDInventoryComponent* Inventory, FName ItemId) const
{
	if (!Inventory || !IsSellable(ItemId)) return 0;
	const int32 FullPrice = GetSellPrice(ItemId);
	bool bHasSellable = false;
	const TArray<FLDItemStack> Slots = Inventory->GetSlots();
	for (int32 i = 0; i < Slots.Num(); ++i)
	{
		if (Slots[i].IsEmpty() || Slots[i].ItemId != ItemId
			|| Slots[i].HasDurability())
		{
			continue;
		}
		const ELDFoodFreshnessBand Band = BandOfSlot(Inventory, i);
		if (Band == ELDFoodFreshnessBand::Spoiled) continue;
		bHasSellable = true;
		if (Band == ELDFoodFreshnessBand::Stale)
		{
			// 下一件先卖不新鲜档：先乘腐败倍率再乘声望倍率
			// （向下取整、下限 1 币，与 TrySell 计价同源）
			return EffectiveSellUnitPrice(FullPrice, true,
				StaleSellPriceMultiplier, ReputationSellMultiplier(Inventory));
		}
	}
	// 新鲜/不腐：全价乘声望收购倍率（最高 +10%）
	return bHasSellable
		? EffectiveSellUnitPrice(FullPrice, false,
			StaleSellPriceMultiplier, ReputationSellMultiplier(Inventory))
		: 0;
}

int32 ALDWanderingTrader::GetSellAllValue(
	ULDInventoryComponent* Inventory, FName ItemId) const
{
	if (!Inventory || !IsSellable(ItemId)) return 0;
	const int32 FullPrice = GetSellPrice(ItemId);
	const float RepMultiplier = ReputationSellMultiplier(Inventory);
	const int32 FreshPrice = EffectiveSellUnitPrice(FullPrice, false,
		StaleSellPriceMultiplier, RepMultiplier);
	const int32 StalePrice = EffectiveSellUnitPrice(FullPrice, true,
		StaleSellPriceMultiplier, RepMultiplier);
	int32 Total = 0;
	const TArray<FLDItemStack> Slots = Inventory->GetSlots();
	for (int32 i = 0; i < Slots.Num(); ++i)
	{
		if (Slots[i].IsEmpty() || Slots[i].ItemId != ItemId
			|| Slots[i].HasDurability())
		{
			continue;
		}
		const ELDFoodFreshnessBand Band = BandOfSlot(Inventory, i);
		if (Band == ELDFoodFreshnessBand::Spoiled) continue;
		Total += Slots[i].Count
			* (Band == ELDFoodFreshnessBand::Stale ? StalePrice : FreshPrice);
	}
	return Total;
}

int32 ALDWanderingTrader::CapacityAfterRemoval(const ULDInventoryComponent* Inventory,
	FName RemoveId, int32 RemoveCount, FName AddId) const
{
	if (!Inventory) return 0;
	const UDataTable* Table = Inventory->ItemTable ? Inventory->ItemTable : ItemTable;
	const FLDItemDef* AddDef = LDItems::FindDef(AddId, Table);
	if (!AddDef) return 0;

	// 在格子副本上模拟扣除（两趟从后往前、先无耐久堆叠，
	// 与背包 RemoveItem 同口径），算腾出的格与负重
	TArray<FLDItemStack> Slots = Inventory->GetSlots();
	int32 Remaining = FMath::Max(RemoveCount, 0);
	int32 ActuallyRemoved = 0;
	for (int32 Pass = 0; Pass < 2 && Remaining > 0; ++Pass)
	{
		for (int32 i = Slots.Num() - 1; i >= 0 && Remaining > 0; --i)
		{
			FLDItemStack& Slot = Slots[i];
			if (Slot.IsEmpty() || Slot.ItemId != RemoveId) continue;
			if ((Pass == 0) == Slot.HasDurability()) continue;
			const int32 Take = FMath::Min(Remaining, Slot.Count);
			Slot.Count -= Take;
			Remaining -= Take;
			ActuallyRemoved += Take;
			if (Slot.Count <= 0) Slot.Clear();
		}
	}

	int32 Space = 0;
	for (const FLDItemStack& Slot : Slots)
	{
		if (Slot.IsEmpty()) Space += AddDef->MaxStack;
		else if (Slot.ItemId == AddId && !Slot.HasDurability())
		{
			Space += FMath::Max(0, AddDef->MaxStack - Slot.Count);
		}
	}
	if (AddDef->Weight > KINDA_SMALL_NUMBER)
	{
		float SimWeight = Inventory->CurrentWeight();
		if (const FLDItemDef* RemoveDef = LDItems::FindDef(RemoveId, Table))
		{
			SimWeight -= RemoveDef->Weight * ActuallyRemoved;
		}
		const int32 ByWeight = FMath::FloorToInt(
			FMath::Max(0.f, Inventory->MaxWeight - SimWeight) / AddDef->Weight);
		Space = FMath::Min(Space, ByWeight);
	}
	return Space;
}

int32 ALDWanderingTrader::CapacityAfterSlotRemovals(
	const ULDInventoryComponent* Inventory,
	const TMap<int32, int32>& SlotRemovals, FName RemoveId, FName AddId) const
{
	if (!Inventory) return 0;
	const UDataTable* Table = Inventory->ItemTable ? Inventory->ItemTable : ItemTable;
	const FLDItemDef* AddDef = LDItems::FindDef(AddId, Table);
	if (!AddDef) return 0;

	// 在格子副本上按计划逐格模拟扣除（与 TrySell 实际
	// TakeOneFromSlot 同格，腾出的空格精确，不高估币容量）
	TArray<FLDItemStack> Slots = Inventory->GetSlots();
	int32 ActuallyRemoved = 0;
	for (const TPair<int32, int32>& Pair : SlotRemovals)
	{
		if (!Slots.IsValidIndex(Pair.Key)) continue;
		FLDItemStack& Slot = Slots[Pair.Key];
		if (Slot.IsEmpty() || Slot.ItemId != RemoveId) continue;
		const int32 Take = FMath::Min(FMath::Max(Pair.Value, 0), Slot.Count);
		Slot.Count -= Take;
		ActuallyRemoved += Take;
		if (Slot.Count <= 0) Slot.Clear();
	}

	int32 Space = 0;
	for (const FLDItemStack& Slot : Slots)
	{
		if (Slot.IsEmpty()) Space += AddDef->MaxStack;
		else if (Slot.ItemId == AddId && !Slot.HasDurability())
		{
			Space += FMath::Max(0, AddDef->MaxStack - Slot.Count);
		}
	}
	if (AddDef->Weight > KINDA_SMALL_NUMBER)
	{
		float SimWeight = Inventory->CurrentWeight();
		if (const FLDItemDef* RemoveDef = LDItems::FindDef(RemoveId, Table))
		{
			SimWeight -= RemoveDef->Weight * ActuallyRemoved;
		}
		const int32 ByWeight = FMath::FloorToInt(
			FMath::Max(0.f, Inventory->MaxWeight - SimWeight) / AddDef->Weight);
		Space = FMath::Min(Space, ByWeight);
	}
	return Space;
}

int32 ALDWanderingTrader::GetEffectiveBuyPrice(ULDInventoryComponent* Inventory, int32 StockIndex) const
{
	if (!Stock.IsValidIndex(StockIndex)) return 0;
	float Multiplier = 1.f;
	if (Inventory && Inventory->GetOwner())
	{
		if (const ULDCampProsperityComponent* Prosperity =
			Inventory->GetOwner()->FindComponentByClass<ULDCampProsperityComponent>())
		{
			Multiplier *= Prosperity->GetTraderBuyPriceMultiplier();
		}
		// 游商声望折扣（最高档 88 折）与繁荣度连乘，合并倍率
		// 钳制不低于 0.75（双满级 0.85*0.88=0.748，见文档）
		if (const ULDTraderReputationComponent* Reputation = ReputationOf(Inventory))
		{
			Multiplier *= Reputation->GetBuyPriceMultiplier();
		}
	}
	Multiplier = FMath::Max(Multiplier, 0.75f);
	return FMath::Max(1, FMath::CeilToInt(Stock[StockIndex].BuyPrice * Multiplier));
}

int32 ALDWanderingTrader::ResolveCurrentDayCount()
{
	ALDDayNightCycle* DayNight = CachedDayNight.Get();
	if (!DayNight)
	{
		DayNight = Cast<ALDDayNightCycle>(
			UGameplayStatics::GetActorOfClass(this, ALDDayNightCycle::StaticClass()));
		CachedDayNight = DayNight;
	}
	// 无昼夜系统返回 0（未知）：声望组件只涨点、不结算衰减，
	// 每日上限计数仍封顶防刷（见组件 NotifyTradeCompleted）
	return DayNight ? FMath::Max(DayNight->DayCount, 0) : 0;
}

void ALDWanderingTrader::NotifyReputationTradeCompleted(
	ULDInventoryComponent* Inventory, bool bIsBuy, int32 Coins)
{
	if (ULDTraderReputationComponent* Reputation = ReputationOf(Inventory))
	{
		Reputation->NotifyTradeCompleted(bIsBuy, Coins, ResolveCurrentDayCount());
	}
}

bool ALDWanderingTrader::TryBuy(ULDInventoryComponent* Inventory, int32 StockIndex, FString& OutReason)
{
	const FName CoinId = LDItems::OldCoinItemId();
	if (!bPresent)
	{
		OutReason = TEXT("游商夜里不在营地，天亮再来。");
		return false;
	}
	if (!Inventory)
	{
		OutReason = TEXT("背包未就绪，交易失败。");
		return false;
	}
	if (!Stock.IsValidIndex(StockIndex))
	{
		OutReason = TEXT("这件货不存在，交易失败。");
		return false;
	}
	const FLDTraderStockEntry Row = Stock[StockIndex];
	const int32 EffectiveBuyPrice = GetEffectiveBuyPrice(Inventory, StockIndex); // 繁荣度×声望折扣后实扣价
	const FString Name = ItemDisplayName(Row.ItemId, Inventory->ItemTable);
	// 稀有/专属货声望校验（与面板灰显同口径，防绕面板直调）：
	// 未达档或无声望组件一律拒绝，一格不动、不涨声望
	if (Row.RequiredTier != ELDTraderReputationTier::Stranger)
	{
		const ULDTraderReputationComponent* Reputation = ReputationOf(Inventory);
		if (!Reputation || !Reputation->IsStockTierUnlocked(Row.RequiredTier))
		{
			OutReason = FString::Printf(
				TEXT("%s是%s，游商声望达到「%s」才能买（当前「%s」）。"),
				*Name,
				Row.RequiredTier == ELDTraderReputationTier::Lifelong
					? TEXT("专属货") : TEXT("稀有货"),
				*ULDTraderReputationComponent::GetTierName(Row.RequiredTier).ToString(),
				Reputation
					? *ULDTraderReputationComponent::GetTierName(Reputation->GetTier()).ToString()
					: TEXT("陌生"));
			return false;
		}
	}
	if (Row.StockCount <= 0)
	{
		OutReason = FString::Printf(TEXT("%s卖完了，明早再来。"), *Name);
		return false;
	}
	if (Inventory->CountItem(CoinId) < EffectiveBuyPrice)
	{
		OutReason = FString::Printf(TEXT("旧世币不够：%s要 %d 币，先卖些材料换币。"),
			*Name, EffectiveBuyPrice);
		return false;
	}
	// 容量预检按「先扣币后入包」模拟（扣币腾出的格也算数，
	// 币无负重故只影响格子）；预检不过一格不动
	if (CapacityAfterRemoval(Inventory, CoinId, EffectiveBuyPrice, Row.ItemId) < 1)
	{
		OutReason = FString::Printf(TEXT("背包已满或超重，%s没买成，币未扣。"), *Name);
		return false;
	}
	if (!Inventory->RemoveItem(CoinId, EffectiveBuyPrice))
	{
		OutReason = TEXT("扣币失败，交易取消。");
		return false;
	}
	// 游商货为新货：库存无新鲜度概念，入包件由腐败组件对账
	// 按新鲜 100，不卖腐败货（见头文件类注释）
	if (Inventory->AddItem(Row.ItemId, 1) > 0)
	{
		// 异常路径（预检后背包被事件监听改动/溢出抢格）：币
		// 全额返还（装不下进溢出暂存），不扣钱不吞物
		Inventory->GrantItems({ FLDItemAmount(CoinId, EffectiveBuyPrice) });
		OutReason = FString::Printf(TEXT("背包已满，%s没买成，币已退回。"), *Name);
		return false;
	}
	Stock[StockIndex].StockCount -= 1;
	OnStockChanged.Broadcast(this);
	// 库存已变标脏（v14）：自动存合并落盘当日剩余量，防崩溃/
	// 切后台后读回旧档刷货；卖出不改库存、不标脏
	ULDSaveSubsystem::MarkDirty(this);
	OutReason = FString::Printf(TEXT("买入 %s，花了 %d 旧世币。"), *Name, EffectiveBuyPrice);
	// 成交成功才涨声望（按折扣后实付计，每日上限 40 在组件内）
	NotifyReputationTradeCompleted(Inventory, true, EffectiveBuyPrice);
	return true;
}

bool ALDWanderingTrader::TrySell(ULDInventoryComponent* Inventory, FName ItemId, int32 Count,
	int32& OutSoldCount, FString& OutReason)
{
	OutSoldCount = 0;
	const FName CoinId = LDItems::OldCoinItemId();
	if (!bPresent)
	{
		OutReason = TEXT("游商夜里不在营地，天亮再来。");
		return false;
	}
	if (!Inventory)
	{
		OutReason = TEXT("背包未就绪，交易失败。");
		return false;
	}
	const FString Name = ItemDisplayName(ItemId, Inventory->ItemTable);
	if (!IsSellable(ItemId))
	{
		OutReason = FString::Printf(TEXT("%s游商不收（任务物品/无收购价）。"), *Name);
		return false;
	}
	const int32 Sellable = CountSellableInBackpack(Inventory, ItemId);
	const int32 SpoiledCount = CountSpoiledInBackpack(Inventory, ItemId);
	const int32 SellCount = Count <= 0 ? Sellable : Count;
	if (SellCount <= 0 || SellCount > Sellable)
	{
		// 分因：只有腐败件时明说拒收（不扣物），给正经去处
		OutReason = (Sellable <= 0 && SpoiledCount > 0)
			? FString::Printf(TEXT("%s已经腐败，游商拒收（可作捕兽陷阱诱饵）。"), *Name)
			: FString::Printf(TEXT("背包里没有可卖的%s。"), *Name);
		return false;
	}

	// 逐格扣除计划：先不新鲜档（半价）后新鲜/不腐档（全价），
	// 同档从后往前（保快捷栏靠前堆叠稳定，同 RemoveItem 口径）；
	// 腐败格不进计划。计划定格后计价/容量预检/实际扣除同源，
	// 不会出现聚合说能卖、扣除扣到腐败堆的串账。
	const int32 FullPrice = GetSellPrice(ItemId);
	// 逐件单价与面板 GetEffectiveSellPrice/GetSellAllValue 同源：
	// 不新鲜先乘腐败倍率再乘声望倍率（最高 +10%），新鲜只乘声望
	const float RepMultiplier = ReputationSellMultiplier(Inventory);
	const int32 FreshPrice = EffectiveSellUnitPrice(FullPrice, false,
		StaleSellPriceMultiplier, RepMultiplier);
	const int32 StalePrice = EffectiveSellUnitPrice(FullPrice, true,
		StaleSellPriceMultiplier, RepMultiplier);
	const TArray<FLDItemStack> Slots = Inventory->GetSlots();
	TMap<int32, int32> SlotRemovals; // 格下标 -> 扣件数
	int32 Remaining = SellCount;
	int32 StaleSold = 0;
	int32 Proceeds = 0;
	for (int32 Pass = 0; Pass < 2 && Remaining > 0; ++Pass)
	{
		for (int32 i = Slots.Num() - 1; i >= 0 && Remaining > 0; --i)
		{
			if (Slots[i].IsEmpty() || Slots[i].ItemId != ItemId
				|| Slots[i].HasDurability())
			{
				continue;
			}
			const ELDFoodFreshnessBand Band = BandOfSlot(Inventory, i);
			if (Band == ELDFoodFreshnessBand::Spoiled) continue;
			const bool bStale = Band == ELDFoodFreshnessBand::Stale;
			if ((Pass == 0) != bStale) continue;
			const int32 Take = FMath::Min(Remaining, Slots[i].Count);
			SlotRemovals.Add(i, Take);
			Remaining -= Take;
			Proceeds += (bStale ? StalePrice : FreshPrice) * Take;
			if (bStale) StaleSold += Take;
		}
	}
	if (Remaining > 0)
	{
		// 聚合与计划对不上（背包刚被事件改动）：整单取消不扣
		OutReason = FString::Printf(TEXT("背包里没有可卖的%s。"), *Name);
		return false;
	}
	// 币容量预检按逐格计划模拟（先扣物后入币）；装不下整单
	// 拒绝，不部分成交（币 9999 一格，走到这里基本是背包全满）
	if (CapacityAfterSlotRemovals(Inventory, SlotRemovals, ItemId, CoinId) < Proceeds)
	{
		OutReason = TEXT("背包装不下这么多旧世币，整单取消，物品未扣。");
		return false;
	}
	// 按计划逐件扣格；每件扣前复核格内容（TakeOneFromSlot
	// 触发的溢出补入可能改格）：对不上立即中止并全额返还
	// 已扣件（GrantItems，装不下进溢出暂存），不吞物
	int32 TakenTotal = 0;
	bool bTakeFailed = false;
	for (const TPair<int32, int32>& Pair : SlotRemovals)
	{
		for (int32 n = 0; n < Pair.Value && !bTakeFailed; ++n)
		{
			const TArray<FLDItemStack> NowSlots = Inventory->GetSlots();
			if (!NowSlots.IsValidIndex(Pair.Key)
				|| NowSlots[Pair.Key].IsEmpty()
				|| NowSlots[Pair.Key].ItemId != ItemId)
			{
				bTakeFailed = true;
				break;
			}
			FName TakenId;
			float TakenDurability = -1.f;
			if (!Inventory->TakeOneFromSlot(Pair.Key, TakenId, TakenDurability)
				|| TakenId != ItemId)
			{
				bTakeFailed = true;
				break;
			}
			++TakenTotal;
		}
		if (bTakeFailed) break;
	}
	if (bTakeFailed || TakenTotal != SellCount)
	{
		if (TakenTotal > 0)
		{
			Inventory->GrantItems({ FLDItemAmount(ItemId, TakenTotal) });
		}
		OutReason = TEXT("扣除物品失败，交易取消，物品已退回。");
		return false;
	}
	const int32 Leftover = Inventory->AddItem(CoinId, Proceeds);
	if (Leftover > 0)
	{
		// 异常路径：先收回已入包的部分币，再把物品全额返还
		// （装不下进溢出暂存），不吞物不复制币。返还件按新货
		// 对账（平行数组口径），不新鲜件极端满包回滚时新鲜度
		// 近似，见 Docs/FoodSpoilage.md 第 9 条
		if (Proceeds - Leftover > 0)
		{
			Inventory->RemoveItem(CoinId, Proceeds - Leftover);
		}
		Inventory->GrantItems({ FLDItemAmount(ItemId, SellCount) });
		OutReason = TEXT("背包已满，卖出取消，物品已退回。");
		return false;
	}
	OutSoldCount = SellCount;
	OutReason = FString::Printf(TEXT("卖出 %s×%d，得 %d 旧世币。"),
		*Name, SellCount, Proceeds);
	if (StaleSold > 0)
	{
		OutReason += FString::Printf(TEXT("（其中不新鲜 %d 件折价收购）"), StaleSold);
	}
	if (Count <= 0 && SpoiledCount > 0)
	{
		OutReason += FString::Printf(TEXT("（腐败的 %d 件游商拒收，未卖）"), SpoiledCount);
	}
	// 成交成功才涨声望（按实收计，每日上限 40 在组件内；卖出
	// 不改库存不标脏的旧口径不变，声望变化由组件自己 MarkDirty）
	NotifyReputationTradeCompleted(Inventory, false, Proceeds);
	return true;
}

void ALDWanderingTrader::EnsureStallVisuals()
{
	UStaticMesh* Cube = LoadObject<UStaticMesh>(
		nullptr, TEXT("/Engine/BasicShapes/Cube.Cube"));
	if (!Cube) return; // 引擎基础形加载失败静默（交易数值照常运转）
	// 相对坐标以胶囊中心为原点（地面 z=-88、身前 +X）：
	// 货箱在身前当摊面，货盒压箱上，背包+铺盖卷在身侧
	auto SetupPart = [Cube, this](UStaticMeshComponent* Part,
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
	SetupPart(StallCrateMesh, FVector(60.f, 110.f, 55.f),
		FVector(78.f, 0.f, -60.f), StallTintMaterial, StallColor());
	SetupPart(GoodsBoxMesh, FVector(42.f, 52.f, 30.f),
		FVector(78.f, -24.f, -18.f), GoodsTintMaterial, GoodsColor());
	SetupPart(BackpackMesh, FVector(46.f, 56.f, 82.f),
		FVector(-6.f, 78.f, -47.f), BackpackTintMaterial, BackpackColor());
	SetupPart(BedrollMesh, FVector(34.f, 62.f, 20.f),
		FVector(-6.f, 78.f, 4.f), BedrollTintMaterial, BedrollColor());
}

void ALDWanderingTrader::ApplyPlaceholderTint(UMaterialInstanceDynamic*& Mid,
	UStaticMeshComponent* MeshComp, const FLinearColor& Color)
{
	if (!MeshComp) return;
	if (!Mid)
	{
		// 基础形自带 BasicShapeMaterial（Color 参数）；MID 只建
		// 一次缓存复用（与储物箱占位色调同口径）
		Mid = MeshComp->CreateDynamicMaterialInstance(0);
	}
	if (Mid)
	{
		Mid->SetVectorParameterValue(TEXT("Color"), Color);
		Mid->SetVectorParameterValue(TEXT("BaseColor"), Color);
		Mid->SetVectorParameterValue(TEXT("Tint"), Color);
	}
}

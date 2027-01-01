#include "World/LDStorageChest.h"
#include "Components/BoxComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/StaticMesh.h"
#include "GameFramework/Pawn.h"
#include "Kismet/GameplayStatics.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "Systems/LDInventoryComponent.h"
#include "Systems/LDFoodSpoilageComponent.h"
#include "Systems/LDSaveSubsystem.h"
// FSoftObjectPath/TSoftObjectPtr 由自身头文件链传递包含（与工程内
// LDRainCollector/LDWorkbench 软引用用法一致）；单独 include
// UObject/SoftObjectPath.h 会触发审计白名单 WARN，故不加。

DEFINE_LOG_CATEGORY_STATIC(LogLDStorageChest, Log, All);

namespace
{
// 箱体默认网格约定路径：Kenney SurvivalKit（CC0，License.txt 在
// Content/_ThirdParty/Kenney_SurvivalKit/）chest 宝箱，导入后
// 路径按 import_cc0_assets.py SOURCE_RULES 推导（与
// LDRainCollector 同口径：Models/FBX format 消毒为
// Models/FBX_format）。资产路径须带 .资产名 后缀才能
// LoadSynchronous 解析。
TSoftObjectPtr<UStaticMesh> DefaultChestMesh()
{
	return TSoftObjectPtr<UStaticMesh>(FSoftObjectPath(TEXT(
		"/Game/Environment/Imported/Kenney_SurvivalKit/Models/FBX_format/chest.chest")));
}

// 占位拼装色（灰黄低饱和末世色，绝不白膜；FColor 为 sRGB，构造
// FLinearColor 时转线性，与 LDRainCollector/LDCropPlot 占位色同
// 口径）。正式网格不染色，拼装件只在占位时显示。
FLinearColor BodyPlaceholderColor() { return FLinearColor(FColor(110, 88, 64)); } // 旧木灰褐箱体
FLinearColor LidColor() { return FLinearColor(FColor(86, 68, 50)); }               // 深一号旧木箱盖
FLinearColor BandColor() { return FLinearColor(FColor(72, 64, 56)); }              // 锈铁箍带
FLinearColor LockColor() { return FLinearColor(FColor(98, 82, 54)); }              // 暗黄铜锁扣牌

// 占位箱体尺寸（cm）：120 宽(X) x 70 深(Y) x 65 高(Z)，正面
// 朝 +Y（锁扣牌所在面，关卡摆放时把 +Y 对玩家活动区）；箱盖
// 126x76x14 压在箱体上四边各悬挑 3cm，盖心高 72cm。HitBox
// 罩住整箱（见构造）。正式网格归一化最大边 140cm 与之接近。
constexpr float BodyWidthCm = 120.f;
constexpr float BodyDepthCm = 70.f;
constexpr float BodyHeightCm = 65.f;
constexpr float LidThicknessCm = 14.f;
constexpr float LidOverhangCm = 3.f;
// 开盖角度（度，绕箱盖后缘铰链轴 +X 向后翻；105 度盖子靠后
// 不回弹遮挡箱口，瞬时姿态无逐帧动画，手机零常驻负载）
constexpr float LidOpenAngleDeg = 105.f;
} // namespace

ALDStorageChest::ALDStorageChest()
{
	PrimaryActorTick.bCanEverTick = false; // 手机架构：纯事件驱动，不开 Tick/定时器

	// 旧单资源放置路径（ALDBuildPiece::TryPlace）的造价兜底；
	// 正式造价在建造构件表 StorageBox 行（木板 6 + 废铁 2）
	CostResource = TEXT("Plank");
	CostAmount = 6;
	MaxHealth = 200.f;
	Health = MaxHealth;

	// 箱体走继承的 Mesh 组件（建造 ghost 预览/占位盒口径与之
	// 对齐）；本类无碰撞，交互与防穿靠 HitBox（同收集器/工作台
	// 口径：正式网格简单碰撞不可靠，不靠它挡射线）
	if (Mesh)
	{
		Mesh->SetCollisionEnabled(ECollisionEnabled::NoCollision);
		Mesh->SetCastShadow(false); // 默认均衡档阴影预算留给建筑/角色
	}

	auto MakeAssemblyMesh = [this](const TCHAR* Name) -> UStaticMeshComponent*
	{
		UStaticMeshComponent* Comp =
			CreateDefaultSubobject<UStaticMeshComponent>(Name);
		Comp->SetupAttachment(RootComponent);
		Comp->SetCollisionEnabled(ECollisionEnabled::NoCollision);
		Comp->SetCastShadow(false);
		Comp->SetMobility(EComponentMobility::Movable); // 箱盖开合需 Movable
		return Comp;
	};
	LidMesh = MakeAssemblyMesh(TEXT("LidMesh"));
	BandMeshA = MakeAssemblyMesh(TEXT("BandMeshA"));
	BandMeshB = MakeAssemblyMesh(TEXT("BandMeshB"));
	LockMesh = MakeAssemblyMesh(TEXT("LockMesh"));

	HitBox = CreateDefaultSubobject<UBoxComponent>(TEXT("HitBox"));
	HitBox->SetupAttachment(RootComponent);
	// 占位箱约 126x76x79cm、正式网格最大边 140cm：盒体罩住整箱
	// 供射线命中与防穿箱，不挡感染者/战斗射线（储物箱不是掩体，
	// 与收集器/工作台同口径，只多挡 Pawn 防玩家站进箱里）
	HitBox->InitBoxExtent(FVector(66.f, 42.f, 42.f));
	HitBox->SetRelativeLocation(FVector(0.f, 0.f, 42.f));
	HitBox->SetCollisionEnabled(ECollisionEnabled::QueryOnly);
	HitBox->SetCollisionObjectType(ECC_WorldStatic);
	HitBox->SetCollisionResponseToAllChannels(ECR_Ignore);
	HitBox->SetCollisionResponseToChannel(ECC_Visibility, ECR_Block);
	HitBox->SetCollisionResponseToChannel(ECC_Pawn, ECR_Block);

	// 构造期先按默认格数定长，BeginPlay 前的查询（面板预检/
	// CDO）也拿到完整格数组；SlotCount 被关卡改过时 BeginPlay
	// EnsureSlots 再对齐
	Slots.SetNum(FMath::Max(SlotCount, 1));
}

void ALDStorageChest::BeginPlay()
{
	Super::BeginPlay();
	if (ChestId.IsNone())
	{
		// 自建件/手工摆放没填 Id：按落点坐标派生（10cm 粒度，
		// 建造吸附 300cm 网格下同点叠放才会撞，见存档结构注释）
		const FVector Loc = GetActorLocation();
		ChestId = FName(*FString::Printf(TEXT("StorageChest_Built_%d_%d"),
			FMath::RoundToInt(Loc.X / 10.f), FMath::RoundToInt(Loc.Y / 10.f)));
	}
	EnsureSlots();
	if (IsEmpty() && !InitialContents.IsEmpty())
	{
		// 关卡预置箱初始内容（教学锚点）；读档 ImportState 随后
		// 整表覆盖。装不下的部分打日志不静默丢（配置错误早暴露）
		for (const FLDItemAmount& Item : InitialContents)
		{
			const int32 Leftover = AddToSlots(Item.ItemId, Item.Count);
			if (Leftover > 0)
			{
				UE_LOG(LogLDStorageChest, Warning,
					TEXT("储物箱 %s 初始内容 %s x%d 装不下，剩余 %d 未装入（格数 %d 或物品未定义）"),
					*GetName(), *Item.ItemId.ToString(), Item.Count, Leftover, SlotCount);
			}
		}
	}
	ResolveBodyVisual();
	EnsureAssemblyVisuals();
	RefreshLidVisual();
	// 食物腐败登记（集成批）：关卡预置/建造自建/读档重生
	// 三类箱子都走 BeginPlay，此处统一登记进玩家腐败组件
	// （箱内腐败速率 x0.5、互转交接、存档按 ChestId 落盘）。
	// BeginPlay 时玩家未就绪（预置箱先于主角）则登记不到，
	// 由腐败组件 BeginPlay 全图扫描 + 存档收集/恢复前扫描
	// 兜底；重复登记幂等。
	if (ULDFoodSpoilageComponent* Spoilage = ResolveSpoilage())
	{
		Spoilage->RegisterChest(this);
	}
}

ULDFoodSpoilageComponent* ALDStorageChest::ResolveSpoilage() const
{
	APawn* PlayerPawn = UGameplayStatics::GetPlayerPawn(this, 0);
	return PlayerPawn
		? PlayerPawn->FindComponentByClass<ULDFoodSpoilageComponent>() : nullptr;
}

void ALDStorageChest::EndPlay(const EEndPlayReason::Type EndPlayReason)
{
	// 食物腐败注销：箱子销毁/关卡卸载后不再结算其新鲜度
	// （组件结算也会清理失效登记，此处主动注销不留悬空集）。
	if (ULDFoodSpoilageComponent* Spoilage = ResolveSpoilage())
	{
		Spoilage->UnregisterChest(this);
	}
	if (EndPlayReason == EEndPlayReason::Destroyed && !IsEmpty())
	{
		// 非空被销毁：广播内容快照供集成方观测/兜底，但不自动
		// 返还——读档 RebuildActors 重建同样走 Destroyed，自动
		// 返还会与新箱 ImportState 恢复的内容复制（见委托注释）。
		// 无监听时打 Warning，内容消失不静默。
		TArray<FLDItemStack> Contents;
		for (const FLDItemStack& Slot : Slots)
		{
			if (!Slot.IsEmpty())
			{
				Contents.Add(Slot);
			}
		}
		if (OnChestDestroyedWithContents.IsBound())
		{
			OnChestDestroyedWithContents.Broadcast(this, Contents);
		}
		else
		{
			UE_LOG(LogLDStorageChest, Warning,
				TEXT("储物箱 %s（%s）非空被销毁且无监听，箱内 %d 格物品消失；拆除入口应先查 CanDemolish 或 TakeAllContents 返还"),
				*GetName(), *ChestId.ToString(), Contents.Num());
		}
	}
	Super::EndPlay(EndPlayReason);
}

bool ALDStorageChest::Interact(AActor* Interactor)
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
		return false; // 与 NPC/菜园/收集器 Interact 同口径：距离校验在被交互方
	}
	if (!OnChestOpenRequested.IsBound())
	{
		// 无监听不假装开箱：储物面板归 HUD，本类不碰 UI（主角
		// Interact 分支已绑委托，正常玩法走不到这里）
		return false;
	}
	bLidOpen = true;
	RefreshLidVisual();
	OnChestOpenRequested.Broadcast(this, Who);
	return true;
}

FText ALDStorageChest::GetInteractPrompt() const
{
	const int32 Used = GetUsedSlotCount();
	const int32 Total = FMath::Max(SlotCount, 1);
	if (Used >= Total)
	{
		return FText::Format(
			FText::FromString(TEXT("储物箱已满（{0}/{1} 格）")),
			FText::AsNumber(Used), FText::AsNumber(Total));
	}
	return FText::Format(
		FText::FromString(TEXT("打开储物箱（已用 {0}/{1} 格）")),
		FText::AsNumber(Used), FText::AsNumber(Total));
}

void ALDStorageChest::CloseChest()
{
	if (!bLidOpen)
	{
		return;
	}
	bLidOpen = false;
	RefreshLidVisual();
}

FLDItemStack ALDStorageChest::GetSlot(int32 SlotIndex) const
{
	return Slots.IsValidIndex(SlotIndex) ? Slots[SlotIndex] : FLDItemStack();
}

int32 ALDStorageChest::GetUsedSlotCount() const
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

int32 ALDStorageChest::CountItem(FName ItemId) const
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

int32 ALDStorageChest::CapacityFor(FName ItemId) const
{
	return CapacityForWithFreshness(ItemId, 100.f);
}

int32 ALDStorageChest::CapacityForWithFreshness(
	FName ItemId, float IncomingFreshness) const
{
	const FLDItemDef* Def = LDItems::FindDef(ItemId, ItemTable);
	if (!Def)
	{
		return 0; // 未知物品拒绝入箱（与背包 CapacityFor 同口径）
	}
	ULDFoodSpoilageComponent* Spoilage = ResolveSpoilage();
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
		// 与 AddToSlots 同判定（食物腐败集成批）
		else if (Slot.ItemId == ItemId && !Slot.HasDurability()
			&& (!Spoilage || Spoilage->CanMergeStacks(
				ItemId, Spoilage->GetChestSlotFreshness(
					const_cast<ALDStorageChest*>(this), i),
				IncomingFreshness)))
		{
			Space += FMath::Max(0, Def->MaxStack - Slot.Count);
		}
	}
	// Slots 尚未 EnsureSlots 到 SlotCount 时（BeginPlay 前查询），
	// 未定长的格按空格计，容量口径不缩水
	Space += FMath::Max(0, FMath::Max(SlotCount, 1) - Slots.Num()) * Def->MaxStack;
	return Space;
}

int32 ALDStorageChest::AddItem(FName ItemId, int32 Count)
{
	if (Count <= 0)
	{
		return 0;
	}
	const int32 Leftover = AddToSlots(ItemId, Count);
	if (Leftover < Count)
	{
		NotifyContentsChanged();
	}
	return Leftover;
}

bool ALDStorageChest::AddItemWithDurability(FName ItemId, float Durability)
{
	if (Durability < 0.f)
	{
		return AddItem(ItemId, 1) == 0; // 无耐久概念走普通入箱
	}
	if (Durability == 0.f)
	{
		return false; // 已损坏件不入箱（损坏即消失口径，同背包）
	}
	if (!LDItems::FindDef(ItemId, ItemTable))
	{
		return false; // 未知物品拒绝入箱（同 AddItem）
	}
	EnsureSlots();
	for (FLDItemStack& Slot : Slots)
	{
		if (!Slot.IsEmpty())
		{
			continue;
		}
		// 独占空格、恒 1 件：不同耐久永不合并，也不并入已有堆叠
		Slot.ItemId = ItemId;
		Slot.Count = 1;
		Slot.Durability = Durability;
		NotifyContentsChanged();
		return true;
	}
	return false; // 无空格
}

int32 ALDStorageChest::TransferToChest(ULDInventoryComponent* Inventory,
	int32 BackpackSlotIndex, int32 Count)
{
	if (!Inventory)
	{
		return 0;
	}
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
		// 带耐久单件整件转：先确认箱内有空格才动背包，满箱返回
		// 0 且背包不动（不吞物）
		bool bHasEmptySlot = false;
		for (const FLDItemStack& Slot : Slots)
		{
			if (Slot.IsEmpty())
			{
				bHasEmptySlot = true;
				break;
			}
		}
		if (!bHasEmptySlot)
		{
			return 0;
		}
		FName TakenId = NAME_None;
		float TakenDurability = -1.f;
		if (!Inventory->TakeOneFromSlot(BackpackSlotIndex, TakenId, TakenDurability))
		{
			return 0;
		}
		for (FLDItemStack& Slot : Slots)
		{
			if (!Slot.IsEmpty())
			{
				continue;
			}
			// 耐久原样落格（脏数据 Count>1 时 TakeOneFromSlot 输
			// 出 -1、耐久留在背包原格，本件按无耐久单件入箱，
			// 防同一耐久复制，与背包穿戴口径一致）
			Slot.ItemId = TakenId;
			Slot.Count = 1;
			Slot.Durability = TakenDurability;
			NotifyContentsChanged();
			return 1;
		}
		// 空格在取出期间被事件监听占用（异常路径）：退回背包
		// （装不下进带耐久溢出暂存），不丢物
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

	// 源格新鲜度（食物腐败集成批）：容量预检/合并判定按源
	// 档位，落格后 diff 加权交接，腐败食物进箱不洗白。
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
		return 0; // 满箱：背包一格不动
	}
	// 按格取出：背包无「指定格批量移除」接口（DiscardFromSlot 会
	// 广播丢弃生成掉落物、RemoveItem 跨堆叠扣，都不能用），逐件
	// TakeOneFromSlot 是唯一只动指定格的现成口径。代价是每件一
	// 次背包变化广播（单格上限 99 件、点格触发的事件路径，手机
	// 可接受）；若面板真机出现卡顿，集成方给背包加批量按格移除
	// 接口后此处可换。TakeOneFromSlot 内的溢出补入可能把同种物
	// 品补回源格，总取出量以 Movable 封顶，净转移量不变。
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
			// 防御：源格被溢出补入换成异种物品时不误转，退回背包
			// 后停（正常路径走不到，见上方封顶说明）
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
	// 落格前快照箱格与旧新鲜度，落格后 diff 出实际增加格
	// 逐格加权交接（并入已有堆按旧/新件数加权，新开格即源
	// 新鲜度）；SetChestSlotFreshness 先对账再写，广播对账
	// 件数不变不覆盖。
	TArray<FLDItemStack> ChestBefore;
	TArray<float> ChestFreshBefore;
	if (bPerishableHandoff)
	{
		ChestBefore = Slots;
		for (int32 i = 0; i < Slots.Num(); ++i)
		{
			ChestFreshBefore.Add(Spoilage->GetChestSlotFreshness(this, i));
		}
	}
	const int32 Leftover = AddToSlots(Source.ItemId, Taken,
		bPerishableHandoff ? SourceFreshness : 100.f);
	if (bPerishableHandoff)
	{
		for (int32 i = 0; i < Slots.Num() && i < ChestBefore.Num(); ++i)
		{
			if (Slots[i].ItemId != Source.ItemId || Slots[i].IsEmpty()) continue;
			const int32 OldCount = (ChestBefore[i].ItemId == Source.ItemId
				&& !ChestBefore[i].IsEmpty()) ? ChestBefore[i].Count : 0;
			const int32 Added = Slots[i].Count - OldCount;
			if (Added <= 0) continue;
			const float OldFresh = ChestFreshBefore[i] >= 0.f
				? ChestFreshBefore[i] : SourceFreshness;
			Spoilage->SetChestSlotFreshness(this, i,
				(OldFresh * OldCount + SourceFreshness * Added)
					/ FMath::Max(1, Slots[i].Count));
		}
	}
	if (Leftover > 0)
	{
		// 容量预检后仍有剩余（取出期间箱子被监听改动）：退回背
		// 包（带源新鲜度退回不洗白），装不下进溢出暂存随存档
		// 补发，不丢物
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

int32 ALDStorageChest::TransferToBackpack(ULDInventoryComponent* Inventory,
	int32 ChestSlotIndex, int32 Count)
{
	if (!Inventory)
	{
		return 0;
	}
	EnsureSlots();
	if (!Slots.IsValidIndex(ChestSlotIndex) || Slots[ChestSlotIndex].IsEmpty())
	{
		return 0;
	}
	const FLDItemStack Source = Slots[ChestSlotIndex];

	if (Source.HasDurability() && Source.Count == 1)
	{
		// 带耐久单件整件转：先清箱格再入包，入包失败（无空格/
		// 超重）原样恢复箱格，满包不吞物、耐久不重置
		Slots[ChestSlotIndex].Clear();
		if (Inventory->AddItemWithDurability(Source.ItemId, Source.Durability))
		{
			NotifyContentsChanged();
			return 1;
		}
		Slots[ChestSlotIndex] = Source;
		return 0;
	}

	// 普通堆叠（及脏数据带耐久多件格：转出件按无耐久、耐久留箱
	// 格，与背包 TakeOneFromSlot 脏数据口径一致）
	// 源格新鲜度（食物腐败集成批）：容量预检/合并判定按源
	// 档位，落格后 diff 加权交接，箱里放久的食物取回不洗白。
	ULDFoodSpoilageComponent* Spoilage = ResolveSpoilage();
	const float SourceFreshness = Spoilage
		? Spoilage->GetChestSlotFreshness(this, ChestSlotIndex) : -1.f;
	const bool bPerishableHandoff = Spoilage && SourceFreshness >= 0.f
		&& ULDFoodSpoilageComponent::IsPerishable(Source.ItemId);
	const int32 Desired = Count <= 0 ? Source.Count
		: FMath::Min(Count, Source.Count);
	const int32 Movable = FMath::Min(Desired,
		Inventory->CapacityForWithFreshness(Source.ItemId,
			bPerishableHandoff ? SourceFreshness : 100.f));
	if (Movable <= 0)
	{
		return 0; // 满包/超重：箱格不动，物品留箱不进溢出暂存
	}
	// 落格前快照背包格与旧新鲜度，落格后 diff 加权交接
	TArray<FLDItemStack> BackpackBefore;
	TArray<float> BackpackFreshBefore;
	if (bPerishableHandoff)
	{
		BackpackBefore = Inventory->GetSlots();
		for (int32 i = 0; i < BackpackBefore.Num(); ++i)
		{
			BackpackFreshBefore.Add(Spoilage->GetSlotFreshness(i));
		}
	}
	Slots[ChestSlotIndex].Count -= Movable;
	if (Slots[ChestSlotIndex].Count <= 0)
	{
		Slots[ChestSlotIndex].Clear();
	}
	const int32 Leftover = Inventory->AddItemWithFreshness(Source.ItemId, Movable,
		bPerishableHandoff ? SourceFreshness : 100.f);
	if (bPerishableHandoff)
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
		// 容量预检后仍有剩余（异常路径）：放回箱内（带源新鲜度
		// 不洗白），仍放不下则进背包溢出暂存并警告，不丢物
		const int32 BackLeftover = AddToSlots(Source.ItemId, Leftover,
			bPerishableHandoff ? SourceFreshness : 100.f);
		if (BackLeftover > 0)
		{
			UE_LOG(LogLDStorageChest, Warning,
				TEXT("储物箱 %s 取出 %s x%d 入包剩余 %d 且放不回箱内，进背包溢出暂存"),
				*GetName(), *Source.ItemId.ToString(), Movable, BackLeftover);
			Inventory->GrantItems({ FLDItemAmount(Source.ItemId, BackLeftover) });
		}
	}
	NotifyContentsChanged();
	return Movable - Leftover;
}

TArray<FLDItemStack> ALDStorageChest::TakeAllContents()
{
	EnsureSlots();
	TArray<FLDItemStack> Contents;
	for (FLDItemStack& Slot : Slots)
	{
		if (!Slot.IsEmpty())
		{
			Contents.Add(Slot);
			Slot.Clear();
		}
	}
	if (!Contents.IsEmpty())
	{
		NotifyContentsChanged();
	}
	return Contents;
}

FLDStorageChestSaveData ALDStorageChest::ExportState() const
{
	FLDStorageChestSaveData Data;
	Data.ChestId = ChestId;
	Data.Slots = Slots;
	return Data;
}

void ALDStorageChest::ImportState(const FLDStorageChestSaveData& Data)
{
	// ChestId 以本箱配置/派生为准不被存档覆盖；格数按当前
	// SlotCount 对齐（调参改小容量时尾部截断并警告，不静默丢物）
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
			UE_LOG(LogLDStorageChest, Warning,
				TEXT("储物箱 %s（%s）存档格数 %d 超过当前容量 %d，尾部 %d 格物品被截断（容量调参变更）"),
				*GetName(), *ChestId.ToString(), Data.Slots.Num(),
				TargetSlots, TruncatedStacks);
		}
	}
	TArray<FLDItemStack> NewSlots;
	NewSlots.SetNum(TargetSlots);
	const int32 CopyNum = FMath::Min(Data.Slots.Num(), TargetSlots);
	for (int32 i = 0; i < CopyNum; ++i)
	{
		NewSlots[i] = Data.Slots[i];
		if (NewSlots[i].IsEmpty())
		{
			NewSlots[i].Clear(); // 坏档半空格（有 Id 无数量等）规整为空格
		}
		else if (NewSlots[i].Durability < 0.f)
		{
			NewSlots[i].Durability = -1.f; // 负值统一 -1，同背包读档规整
		}
	}
	Slots = MoveTemp(NewSlots);
	NotifyContentsChanged(/*bMarkDirty=*/false); // 读档不标脏，防自动存回环
}

void ALDStorageChest::EnsureSlots()
{
	const int32 TargetSlots = FMath::Max(SlotCount, 1);
	if (Slots.Num() < TargetSlots)
	{
		Slots.SetNum(TargetSlots); // 只补空格不截断，运行时改小容量不丢物
	}
}

int32 ALDStorageChest::AddToSlots(FName ItemId, int32 Count, float IncomingFreshness)
{
	if (Count <= 0)
	{
		return 0;
	}
	EnsureSlots();
	const FLDItemDef* Def = LDItems::FindDef(ItemId, ItemTable);
	if (!Def)
	{
		return Count; // 未知物品拒绝入箱（与背包 AddItem 同口径）
	}
	ULDFoodSpoilageComponent* Spoilage = ResolveSpoilage();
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
			&& (!Spoilage || Spoilage->CanMergeStacks(
				ItemId, Spoilage->GetChestSlotFreshness(this, i),
				IncomingFreshness)))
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
	return Count - (ToAdd - Remaining);
}

void ALDStorageChest::NotifyContentsChanged(bool bMarkDirty)
{
	if (bMarkDirty)
	{
		// 内容变化标脏合并自动存（存档 v12 接入后落盘；接入前
		// MarkDirty 只是合并其他系统的自动存，无副作用）
		ULDSaveSubsystem::MarkDirty(this);
	}
	OnChestContentsChanged.Broadcast(this);
}

void ALDStorageChest::ResolveBodyVisual()
{
	if (!Mesh || Mesh->GetStaticMesh())
	{
		return; // 蓝图/关卡已指定正式网格：以其为准，占位拼装隐藏
	}
	const TSoftObjectPtr<UStaticMesh> SoftMesh =
		ChestMesh.IsNull() ? DefaultChestMesh() : ChestMesh;
	if (UStaticMesh* Resolved = SoftMesh.LoadSynchronous())
	{
		Mesh->SetStaticMesh(Resolved);
		// 按包围盒最大边归一化到 TargetSizeCm（不猜 FBX 导入
		// 单位，与 LDRainCollector 同口径）；底面贴地。包围盒退
		// 化时缩放回退 1。
		const FBoxSphereBounds Bounds = Resolved->GetBounds();
		const float MaxDim = Bounds.BoxExtent.GetMax() * 2.f;
		if (MaxDim > 1.f)
		{
			const float Scale = FMath::Clamp(TargetSizeCm / MaxDim, 0.01f, 50.f);
			Mesh->SetRelativeScale3D(FVector(Scale));
			Mesh->SetRelativeLocation(FVector(
				0.f, 0.f, (Bounds.BoxExtent.Z - Bounds.Origin.Z) * Scale));
		}
		return;
	}
	// 正式网格待换：软引用网格未导入/未 Cook 进包时回退占位箱
	// 体（引擎 Cube 拉成 120x70x65cm）+ 旧木染色，与箱盖/箍带/
	// 锁扣拼装成整箱，不隐形不白膜；跑 import_cc0_assets.py 导
	// 入 SurvivalKit 后自动走上面的正式网格分支
	UE_LOG(LogLDStorageChest, Warning,
		TEXT("储物箱 %s 箱体网格载入失败（%s），回退占位箱体；请确认已跑 import_cc0_assets.py 导入 Kenney_SurvivalKit 且资产已 Cook 进包"),
		*GetName(), *SoftMesh.ToSoftObjectPath().ToString());
	if (UStaticMesh* Cube = LoadObject<UStaticMesh>(
		nullptr, TEXT("/Engine/BasicShapes/Cube.Cube")))
	{
		Mesh->SetStaticMesh(Cube);
		Mesh->SetRelativeScale3D(FVector(
			BodyWidthCm / 100.f, BodyDepthCm / 100.f, BodyHeightCm / 100.f));
		Mesh->SetRelativeLocation(FVector(0.f, 0.f, BodyHeightCm / 2.f));
		bPlaceholderBody = true;
		ApplyPlaceholderTint(BodyTintMaterial, Mesh, BodyPlaceholderColor());
	}
}

void ALDStorageChest::EnsureAssemblyVisuals()
{
	// 正式网格自带箱盖：占位拼装件整体隐藏（组件保留但无网格
	// 不绘制，默认均衡档零开销）
	if (!bPlaceholderBody)
	{
		if (LidMesh) LidMesh->SetVisibility(false);
		if (BandMeshA) BandMeshA->SetVisibility(false);
		if (BandMeshB) BandMeshB->SetVisibility(false);
		if (LockMesh) LockMesh->SetVisibility(false);
		return;
	}
	UStaticMesh* Cube = LoadObject<UStaticMesh>(
		nullptr, TEXT("/Engine/BasicShapes/Cube.Cube"));
	if (!Cube)
	{
		return; // 引擎基础形加载失败静默（数值照常运转，箱体仍在）
	}
	auto SetupPart = [Cube](UStaticMeshComponent* Part,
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
	// 箱盖：四边悬挑的深色盖板，位置/姿态由 RefreshLidVisual 摆
	SetupPart(LidMesh,
		FVector(BodyWidthCm + LidOverhangCm * 2.f,
			BodyDepthCm + LidOverhangCm * 2.f, LidThicknessCm),
		FVector(0.f, 0.f, BodyHeightCm + LidThicknessCm / 2.f),
		LidTintMaterial, LidColor());
	// 双铁箍带：压在箱体正面上（正面 y=35，箍带厚 4 半嵌半露）
	SetupPart(BandMeshA, FVector(10.f, 4.f, BodyHeightCm),
		FVector(-40.f, BodyDepthCm / 2.f, BodyHeightCm / 2.f),
		BandTintMaterialA, BandColor());
	SetupPart(BandMeshB, FVector(10.f, 4.f, BodyHeightCm),
		FVector(40.f, BodyDepthCm / 2.f, BodyHeightCm / 2.f),
		BandTintMaterialB, BandColor());
	// 锁扣牌：正面中央偏上，标识开箱面
	SetupPart(LockMesh, FVector(16.f, 4.f, 22.f),
		FVector(0.f, BodyDepthCm / 2.f + 1.f, BodyHeightCm - 13.f),
		LockTintMaterial, LockColor());
}

void ALDStorageChest::RefreshLidVisual()
{
	if (!LidMesh || !bPlaceholderBody)
	{
		return; // 正式网格开盖动画待骨骼网格批次（见类注释）
	}
	// 铰链在箱盖后缘（-Y 侧）下沿，盖心相对铰链的偏移绕 +X 轴
	// 旋转实现开合；组件原点在盖心，用偏移旋转而非直接转组件，
	// 避免盖子绕自身中心翻进箱体
	const FVector Hinge(0.f, -(BodyDepthCm / 2.f + LidOverhangCm), BodyHeightCm);
	const FVector LidCenterOffset(0.f,
		BodyDepthCm / 2.f + LidOverhangCm, LidThicknessCm / 2.f);
	if (bLidOpen)
	{
		const FVector RotatedOffset = LidCenterOffset.RotateAngleAxis(
			LidOpenAngleDeg, FVector::ForwardVector);
		LidMesh->SetRelativeLocation(Hinge + RotatedOffset);
		LidMesh->SetRelativeRotation(FQuat(FVector::ForwardVector,
			FMath::DegreesToRadians(LidOpenAngleDeg)));
	}
	else
	{
		LidMesh->SetRelativeLocation(Hinge + LidCenterOffset);
		LidMesh->SetRelativeRotation(FRotator::ZeroRotator);
	}
}

void ALDStorageChest::ApplyPlaceholderTint(UMaterialInstanceDynamic*& Mid,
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
		// （与 LDRainCollector 占位色调同口径）
		Mid->SetVectorParameterValue(TEXT("Color"), Color);
		Mid->SetVectorParameterValue(TEXT("BaseColor"), Color);
		Mid->SetVectorParameterValue(TEXT("Tint"), Color);
	}
}

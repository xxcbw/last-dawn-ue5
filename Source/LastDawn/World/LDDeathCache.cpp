#include "World/LDDeathCache.h"
#include "Components/BoxComponent.h"
#include "Components/SceneComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/StaticMesh.h"
#include "Engine/World.h"
#include "GameFramework/Pawn.h"
#include "Kismet/GameplayStatics.h"
#include "LDObjectPool.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "Systems/LDInventoryComponent.h"
#include "Systems/LDSaveSubsystem.h"

DEFINE_LOG_CATEGORY_STATIC(LogLDDeathCache, Log, All);

namespace
{
// 唯一遗物包登记（弱引用：包被外部 Destroy/GC 后自动失效，
// GetActiveCache 不发悬空指针，同对象池 FreeList 口径）。
TWeakObjectPtr<ALDDeathCache> ActiveCache;

// 占位拼装色（灰黄低饱和末世色，绝不白膜；FColor 为 sRGB，
// 构造 FLinearColor 时转线性，与储物箱/收集器占位色同口径）。
// 小旗用暗橙作暖色锚点（篝火暖光对冷灰外界），不鲜艳。
FLinearColor BagColor() { return FLinearColor(FColor(118, 102, 72)); }   // 旧帆布灰黄包体
FLinearColor FlapColor() { return FLinearColor(FColor(92, 78, 56)); }    // 深一号帆布翻盖
FLinearColor StrapColor() { return FLinearColor(FColor(74, 62, 50)); }   // 锈铁绑带
FLinearColor PoleColor() { return FLinearColor(FColor(84, 70, 54)); }    // 枯木杆
FLinearColor FlagColor() { return FLinearColor(FColor(168, 92, 44)); }   // 暗橙小旗（暖色锚点）

// 占位尺寸（cm）：包体压扁球约 90 宽 x 70 深 x 55 高贴地，
// 翻盖斜搭在包体上方，绑带横箍包体中段；标记杆高 160 插在
// 包体侧后，小旗挂杆顶——玩家跑尸时先看到旗再看到包。
constexpr float BagWidthCm = 90.f;
constexpr float BagDepthCm = 70.f;
constexpr float BagHeightCm = 55.f;
constexpr float PoleHeightCm = 160.f;
} // namespace

ALDDeathCache::ALDDeathCache()
{
	PrimaryActorTick.bCanEverTick = false; // 手机架构：无常驻 Tick，只有过期单发定时器
	PrimaryActorTick.bStartWithTickEnabled = false;

	USceneComponent* Root = CreateDefaultSubobject<USceneComponent>(TEXT("Root"));
	RootComponent = Root;

	auto MakePiece = [Root](const TCHAR* Name) -> UStaticMeshComponent*
	{
		UStaticMeshComponent* Comp =
			CreateDefaultSubobject<UStaticMeshComponent>(Name);
		Comp->SetupAttachment(Root);
		Comp->SetCollisionEnabled(ECollisionEnabled::NoCollision); // 不挡路不挡射线
		Comp->SetCastShadow(false); // 默认均衡档阴影预算留给建筑/角色
		return Comp;
	};
	BagMesh = MakePiece(TEXT("BagMesh"));
	FlapMesh = MakePiece(TEXT("FlapMesh"));
	StrapMesh = MakePiece(TEXT("StrapMesh"));
	PoleMesh = MakePiece(TEXT("PoleMesh"));
	FlagMesh = MakePiece(TEXT("FlagMesh"));

	HitBox = CreateDefaultSubobject<UBoxComponent>(TEXT("HitBox"));
	HitBox->SetupAttachment(Root);
	// 罩住包体+杆旗供 Interact 射线命中；只挡 Visibility，
	// 不挡 Pawn（可穿过站到包上回收）不挡战斗射线（不是掩体，
	// 与储物箱 HitBox 差别仅在不挡 Pawn，遗物包贴地小件挡
	// Pawn 只会绊脚）
	HitBox->InitBoxExtent(FVector(55.f, 45.f, 85.f));
	HitBox->SetRelativeLocation(FVector(0.f, 0.f, 85.f));
	HitBox->SetCollisionEnabled(ECollisionEnabled::QueryOnly);
	HitBox->SetCollisionObjectType(ECC_WorldStatic);
	HitBox->SetCollisionResponseToAllChannels(ECR_Ignore);
	HitBox->SetCollisionResponseToChannel(ECC_Visibility, ECR_Block);
	// Pawn 通道只 Overlap 不 Block：供主角 Interact 近距兜底
	// 球形重叠扫到（触屏瞄准不精确时射线没压中也能回收），
	// 不挡路、不挡战斗射线（集成批补，口径同其他近距候选）。
	HitBox->SetCollisionResponseToChannel(ECC_Pawn, ECR_Overlap);
}

void ALDDeathCache::BeginPlay()
{
	Super::BeginPlay();
	EnsurePlaceholderVisuals();
	// 装包/计时不在 BeginPlay 做：内容与寿命由 InitializeCache
	// / ImportState 传入（死亡结算在 Spawn 后同步调用），关卡
	// 手工摆的空包不登记不计时，纯占位预览。
}

void ALDDeathCache::EndPlay(const EEndPlayReason::Type EndPlayReason)
{
	if (UWorld* World = GetWorld())
	{
		World->GetTimerManager().ClearTimer(ExpiryTimer);
	}
	if (ActiveCache.Get() == this)
	{
		ActiveCache.Reset();
	}
	if (EndPlayReason == EEndPlayReason::Destroyed && !bFinished && !Items.IsEmpty())
	{
		// 非空被外部销毁（非回收/过期正常结束）：内容随包消失，
		// 打 Warning 不静默吞物（同储物箱 EndPlay 口径）。读档
		// 重建若走销毁旧包，集成方须先 ExportState 再销毁。
		UE_LOG(LogLDDeathCache, Warning,
			TEXT("遗物包 %s 非空被销毁，包内 %d 种物品消失（正常结束应走回收/过期）"),
			*GetName(), Items.Num());
	}
	Super::EndPlay(EndPlayReason);
}

ALDDeathCache* ALDDeathCache::SpawnDeathCache(UObject* WorldContext,
	const FVector& Location, const TArray<FLDItemStack>& Items,
	ALDObjectPool* InPool)
{
	UWorld* World = WorldContext ? WorldContext->GetWorld() : nullptr;
	if (!World)
	{
		return nullptr;
	}
	// 先规整预检：死亡时背包为空/全是损坏件不生成空包，
	// 免得指南针挂一个没东西的标记误导跑尸。
	if (SanitizeItems(Items).IsEmpty())
	{
		return nullptr;
	}
	ALDDeathCache* Cache = nullptr;
	if (InPool)
	{
		Cache = Cast<ALDDeathCache>(InPool->Acquire(
			ALDDeathCache::StaticClass(),
			FTransform(FRotator::ZeroRotator, Location)));
	}
	if (!Cache)
	{
		FActorSpawnParameters Params;
		Params.SpawnCollisionHandlingOverride =
			ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
		Cache = World->SpawnActor<ALDDeathCache>(
			ALDDeathCache::StaticClass(), Location,
			FRotator::ZeroRotator, Params);
	}
	if (!Cache)
	{
		return nullptr;
	}
	Cache->SetActorLocation(Location);
	if (!Cache->InitializeCache(Items, InPool))
	{
		// 预检已过、理论上不会走到；真走到不留空包在场上
		if (InPool)
		{
			InPool->Release(Cache);
		}
		else
		{
			Cache->Destroy();
		}
		return nullptr;
	}
	return Cache;
}

void ALDDeathCache::ClearActiveCacheForLoadOrNewGame()
{
	ALDDeathCache* Cache = ActiveCache.Get();
	if (!Cache) return;
	ActiveCache.Reset();
	Cache->bFinished = true;
	if (UWorld* World = Cache->GetWorld())
	{
		World->GetTimerManager().ClearTimer(Cache->ExpiryTimer);
	}
	Cache->Items.Reset();
	if (Cache->ObjectPool)
	{
		ALDObjectPool* Pool = Cache->ObjectPool;
		Cache->ObjectPool = nullptr;
		Pool->Release(Cache);
	}
	else
	{
		Cache->Destroy();
	}
}

bool ALDDeathCache::InitializeCache(const TArray<FLDItemStack>& InItems,
	ALDObjectPool* InPool, float InLifetimeSeconds)
{
	TArray<FLDItemStack> Sanitized = SanitizeItems(InItems);
	if (Sanitized.IsEmpty())
	{
		return false; // 空包不登记不计时，调用方销毁/回池本 Actor
	}
	Items = MoveTemp(Sanitized);
	ObjectPool = InPool;
	bFinished = false;
	SetActorHiddenInGame(false);
	SetActorEnableCollision(true); // 池 Release 关过碰撞，复用恢复 HitBox

	// 登记为唯一遗物包（旧包内容合并进来，见 RegisterAsActiveCache）
	RegisterAsActiveCache();

	const float Lifetime = InLifetimeSeconds > 0.f
		? InLifetimeSeconds : FMath::Max(LifetimeSeconds, 1.f);
	if (UWorld* World = GetWorld())
	{
		World->GetTimerManager().SetTimer(ExpiryTimer, this,
			&ALDDeathCache::HandleExpired, Lifetime, /*bLoop=*/false);
	}
	// 内容变化标脏合并自动存（存档集成前 MarkDirty 只是合并
	// 其他系统自动存，无副作用，同储物箱口径）
	ULDSaveSubsystem::MarkDirty(this);
	OnCacheSpawned().Broadcast(this);
	return true;
}

ALDDeathCache* ALDDeathCache::GetActiveCache()
{
	ALDDeathCache* Cache = ActiveCache.Get();
	// 已结束/已空的登记视为无包（FinishCache 本会注销，此为
	// 外部直接改状态等异常路径的兜底，不发失效包给 UI）
	if (!Cache || Cache->bFinished || Cache->Items.IsEmpty())
	{
		return nullptr;
	}
	return Cache;
}

FOnLDDeathCacheSpawnedNative& ALDDeathCache::OnCacheSpawned()
{
	static FOnLDDeathCacheSpawnedNative Delegate;
	return Delegate;
}

FOnLDDeathCacheExpiredNative& ALDDeathCache::OnCacheExpired()
{
	static FOnLDDeathCacheExpiredNative Delegate;
	return Delegate;
}

FOnLDDeathCacheMergedNative& ALDDeathCache::OnCacheMergedIntoNew()
{
	static FOnLDDeathCacheMergedNative Delegate;
	return Delegate;
}

int32 ALDDeathCache::GetTotalItemCount() const
{
	int32 Total = 0;
	for (const FLDItemStack& Stack : Items)
	{
		Total += FMath::Max(Stack.Count, 0);
	}
	return Total;
}

float ALDDeathCache::GetRemainingSeconds() const
{
	if (bFinished || Items.IsEmpty())
	{
		return 0.f;
	}
	if (const UWorld* World = GetWorld())
	{
		const float Remaining =
			World->GetTimerManager().GetTimerRemaining(ExpiryTimer);
		if (Remaining > 0.f)
		{
			return Remaining;
		}
	}
	return 0.f;
}

FLDDeathCacheMarker ALDDeathCache::GetMarkerInfo(const FVector& FromLocation) const
{
	FLDDeathCacheMarker Marker;
	if (bFinished || Items.IsEmpty())
	{
		return Marker; // bValid=false，UI 据此不画标记
	}
	Marker.bValid = true;
	Marker.Location = GetActorLocation();
	Marker.DistanceCm = FVector::Dist(FromLocation, Marker.Location);
	Marker.RemainingSeconds = GetRemainingSeconds();
	Marker.ItemKindCount = Items.Num();
	Marker.TotalItemCount = GetTotalItemCount();
	Marker.Label = FText::FromString(FString::Printf(
		TEXT("遗物包 · %d 件"), Marker.TotalItemCount));
	return Marker;
}

bool ALDDeathCache::GetActiveMarkerInfo(const FVector& FromLocation,
	FLDDeathCacheMarker& OutMarker)
{
	ALDDeathCache* Cache = GetActiveCache();
	if (!Cache)
	{
		OutMarker = FLDDeathCacheMarker();
		return false;
	}
	OutMarker = Cache->GetMarkerInfo(FromLocation);
	return OutMarker.bValid;
}

FText ALDDeathCache::GetInteractPrompt() const
{
	if (bFinished || Items.IsEmpty())
	{
		return FText::FromString(TEXT("遗物包已空"));
	}
	return FText::FromString(FString::Printf(
		TEXT("回收遗物包（%d 件 · %s）"),
		GetTotalItemCount(), *FormatRemainingTime(GetRemainingSeconds()).ToString()));
}

bool ALDDeathCache::Interact(AActor* Interactor)
{
	if (bFinished || Items.IsEmpty())
	{
		return false;
	}
	AActor* Who = Interactor;
	if (!Who)
	{
		Who = UGameplayStatics::GetPlayerPawn(this, 0);
	}
	if (!Who)
	{
		return false;
	}
	if (FVector::Dist(Who->GetActorLocation(), GetActorLocation()) > InteractRange)
	{
		return false; // 超距无动作，提示文案由 HUD 按距离决定显隐
	}
	ULDInventoryComponent* Inventory =
		Who->FindComponentByClass<ULDInventoryComponent>();
	if (!Inventory)
	{
		return false;
	}
	// 满包一件都装不下返回 false：主角 Interact 据此可回落
	// 其他分支/给「背包已满」反馈，不假装回收成功。
	return RecoverAll(Inventory).RecoveredPieces > 0;
}

FLDDeathCacheRecoverResult ALDDeathCache::RecoverAll(
	ULDInventoryComponent* Inventory)
{
	FLDDeathCacheRecoverResult Result;
	if (!Inventory || bFinished || Items.IsEmpty())
	{
		Result.RemainingKinds = Items.Num();
		return Result;
	}
	// 逐项入包、装不下留包（不吞物硬口径）：普通堆叠 AddItem
	// 返回剩余数、部分入包；带耐久件整件进或整件留。
	for (int32 Index = Items.Num() - 1; Index >= 0; --Index)
	{
		FLDItemStack& Stack = Items[Index];
		if (Stack.HasDurability())
		{
			if (Inventory->AddItemWithDurability(Stack.ItemId, Stack.Durability))
			{
				Result.RecoveredPieces += 1;
				Items.RemoveAt(Index);
			}
			// 装不下（无空格/超重）整件留包，耐久不丢
		}
		else
		{
			const int32 Remaining = Inventory->AddItem(Stack.ItemId, Stack.Count);
			const int32 Taken = Stack.Count - FMath::Max(Remaining, 0);
			if (Taken > 0)
			{
				Result.RecoveredPieces += Taken;
				Stack.Count = Remaining;
				if (Stack.Count <= 0)
				{
					Items.RemoveAt(Index);
				}
			}
		}
	}
	Result.RemainingKinds = Items.Num();
	Result.bFullyRecovered = Items.IsEmpty();
	if (Result.RecoveredPieces > 0)
	{
		ULDSaveSubsystem::MarkDirty(this);
		// 广播后再结束：监听方在回调里仍可读本包状态；全部
		// 回收后 FinishCache 回池/销毁，指针随即失效（已在
		// 头文件注明），结果走返回值拷贝。
		OnDeathCacheRecovered.Broadcast(this,
			Result.RecoveredPieces, Result.RemainingKinds);
		if (Result.bFullyRecovered)
		{
			FinishCache(/*bBroadcastExpired=*/false);
		}
	}
	return Result;
}

FLDDeathCacheSaveData ALDDeathCache::ExportState() const
{
	FLDDeathCacheSaveData Data;
	if (bFinished || Items.IsEmpty())
	{
		return Data; // bHasCache=false，读档不生成
	}
	Data.bHasCache = true;
	Data.Location = GetActorLocation();
	Data.YawDegrees = GetActorRotation().Yaw;
	Data.Items = Items;
	Data.RemainingSeconds = GetRemainingSeconds();
	return Data;
}

bool ALDDeathCache::ImportState(const FLDDeathCacheSaveData& Data,
	ALDObjectPool* InPool)
{
	if (Data.StructVersion > 1)
	{
		// 存档来自更新版本：已知字段照读（向前兼容降级），
		// 未知新字段忽略，不因版本高整包丢弃。
		UE_LOG(LogLDDeathCache, Warning,
			TEXT("遗物包存档结构版本 %d 高于当前 1，按 v1 字段降级读取"),
			Data.StructVersion);
	}
	if (!Data.bHasCache || Data.Items.IsEmpty() || Data.RemainingSeconds <= 0.f)
	{
		return false; // 无包/空包/已过期不生成，调用方销毁本 Actor
	}
	SetActorLocation(Data.Location);
	SetActorRotation(FRotator(0.f, Data.YawDegrees, 0.f));
	// 按剩余时长续计时（离线不扣寿命）；InitializeCache 内含
	// 规整/登记/标脏/生成广播。读档本身标脏只是合并自动存，
	// 与储物箱 ImportState 不标脏的差别无实际副作用——但为
	// 严格对齐口径，集成方若介意可在读档后清脏（见文档）。
	return InitializeCache(Data.Items, InPool, Data.RemainingSeconds);
}

FText ALDDeathCache::FormatRemainingTime(float Seconds)
{
	if (Seconds <= 0.f)
	{
		return FText::FromString(TEXT("即将消失"));
	}
	if (Seconds < 60.f)
	{
		return FText::FromString(FString::Printf(
			TEXT("还剩 %d 秒"), FMath::CeilToInt(Seconds)));
	}
	if (Seconds < 3600.f)
	{
		return FText::FromString(FString::Printf(
			TEXT("还剩 %d 分钟"), FMath::CeilToInt(Seconds / 60.f)));
	}
	const int32 Hours = FMath::FloorToInt(Seconds / 3600.f);
	const int32 Minutes = FMath::CeilToInt((Seconds - Hours * 3600.f) / 60.f);
	return FText::FromString(FString::Printf(
		TEXT("还剩 %d 小时 %d 分钟"), Hours, Minutes));
}

TArray<FLDItemStack> ALDDeathCache::SanitizeItems(
	const TArray<FLDItemStack>& InItems)
{
	TArray<FLDItemStack> Result;
	for (const FLDItemStack& Stack : InItems)
	{
		if (Stack.IsEmpty())
		{
			continue;
		}
		if (Stack.Durability == 0.f)
		{
			// 已损坏件：背包 AddItemWithDurability 拒绝入包，
			// 留在包内永远回收不了，装包时丢弃并打日志（死亡
			// 掉落结算本应过滤，此为兜底，不静默）。
			UE_LOG(LogLDDeathCache, Warning,
				TEXT("遗物包丢弃已损坏物品 %s（耐久 0，无法回收）"),
				*Stack.ItemId.ToString());
			continue;
		}
		if (Stack.HasDurability())
		{
			// 带耐久件恒 1 件独占：脏数据 Count>1 时首件带耐久、
			// 其余转普通堆叠（防同一耐久复制成多件，同背包
			// TakeOneFromSlot 防复制口径）
			FLDItemStack Piece;
			Piece.ItemId = Stack.ItemId;
			Piece.Count = 1;
			Piece.Durability = Stack.Durability;
			Result.Add(Piece);
			if (Stack.Count > 1)
			{
				FLDItemStack Rest;
				Rest.ItemId = Stack.ItemId;
				Rest.Count = Stack.Count - 1;
				Rest.Durability = -1.f;
				Result.Add(Rest);
			}
		}
		else
		{
			FLDItemStack Plain = Stack;
			Plain.Durability = -1.f; // 负值统一 -1（同背包读档规整）
			Result.Add(Plain);
		}
	}
	// 普通堆叠按 MaxStack 压缩（合并旧包/多格同物时清单不
	// 膨胀）：先汇总同 Id 总量再按上限分堆；带耐久件原样保留
	// 在前。未知物品（物品表无定义）按不压缩原样保留——回收
	// 时背包会拒绝并留包，不在装包阶段吞掉（防物品表后补
	// 定义时东西已没了）。
	TArray<FLDItemStack> Compacted;
	TMap<FName, int32> PlainTotals;
	TArray<FName> PlainOrder;
	for (const FLDItemStack& Stack : Result)
	{
		if (Stack.HasDurability())
		{
			Compacted.Add(Stack);
		}
		else
		{
			if (!PlainTotals.Contains(Stack.ItemId))
			{
				PlainOrder.Add(Stack.ItemId);
			}
			PlainTotals.FindOrAdd(Stack.ItemId) += Stack.Count;
		}
	}
	for (const FName ItemId : PlainOrder)
	{
		int32 Remaining = PlainTotals[ItemId];
		const FLDItemDef* Def = LDItems::FindDef(ItemId, nullptr);
		const int32 MaxStack = Def ? FMath::Max(Def->MaxStack, 1) : Remaining;
		while (Remaining > 0)
		{
			FLDItemStack Chunk;
			Chunk.ItemId = ItemId;
			Chunk.Count = FMath::Min(Remaining, MaxStack);
			Chunk.Durability = -1.f;
			Compacted.Add(Chunk);
			Remaining -= Chunk.Count;
		}
	}
	return Compacted;
}

void ALDDeathCache::RegisterAsActiveCache()
{
	ALDDeathCache* Old = ActiveCache.Get();
	if (Old && Old != this && !Old->bFinished && !Old->Items.IsEmpty())
	{
		// 只保留最新 1 个：旧包内容合并进新包（不销毁内容防
		// 连死吞物），旧包移除。合并后整包按新包寿命计时
		// （InitializeCache 随后启动定时器），旧包剩余时长
		// 不单独保留——单机宽容口径，见头文件类注释。
		const int32 MergedKinds = Old->Items.Num();
		TArray<FLDItemStack> Combined = Items;
		Combined.Append(Old->Items);
		Items = SanitizeItems(Combined);
		UE_LOG(LogLDDeathCache, Log,
			TEXT("新遗物包生成，旧包 %d 种物品合并进来（只保留最新 1 个）"),
			MergedKinds);
		// 先注销再结束旧包，防旧包 FinishCache 误清新登记
		ActiveCache.Reset();
		Old->FinishCache(/*bBroadcastExpired=*/false);
		OnCacheMergedIntoNew().Broadcast(this, MergedKinds);
	}
	ActiveCache = this;
}

void ALDDeathCache::HandleExpired()
{
	if (bFinished || Items.IsEmpty())
	{
		return;
	}
	FinishCache(/*bBroadcastExpired=*/true);
}

void ALDDeathCache::FinishCache(bool bBroadcastExpired)
{
	if (bFinished)
	{
		return;
	}
	bFinished = true;
	if (UWorld* World = GetWorld())
	{
		World->GetTimerManager().ClearTimer(ExpiryTimer);
	}
	if (ActiveCache.Get() == this)
	{
		ActiveCache.Reset();
	}
	if (bBroadcastExpired)
	{
		// 过期广播带内容快照，广播后清空——内容真正丢失，
		// 监听方只作 Toast/日志，不可返还（防复制）。
		const TArray<FLDItemStack> Lost = Items;
		UE_LOG(LogLDDeathCache, Log,
			TEXT("遗物包超时消失，包内 %d 种物品丢失"), Lost.Num());
		OnDeathCacheExpired.Broadcast(this, Lost);
		OnCacheExpired().Broadcast(this, Lost);
	}
	Items.Reset();
	ULDSaveSubsystem::MarkDirty(this);
	if (ObjectPool)
	{
		ALDObjectPool* Pool = ObjectPool;
		ObjectPool = nullptr;
		Pool->Release(this); // 池负责隐藏/停用，复用走 InitializeCache 重置
	}
	else
	{
		Destroy();
	}
}

void ALDDeathCache::EnsurePlaceholderVisuals()
{
	UStaticMesh* Cube = LoadObject<UStaticMesh>(
		nullptr, TEXT("/Engine/BasicShapes/Cube.Cube"));
	UStaticMesh* Sphere = LoadObject<UStaticMesh>(
		nullptr, TEXT("/Engine/BasicShapes/Sphere.Sphere"));
	UStaticMesh* Cylinder = LoadObject<UStaticMesh>(
		nullptr, TEXT("/Engine/BasicShapes/Cylinder.Cylinder"));
	if (!Cube || !Sphere || !Cylinder)
	{
		return; // 引擎基础形加载失败静默（数值照常运转，标记靠指南针）
	}
	auto SetupPart = [this](UStaticMeshComponent* Part, UStaticMesh* Mesh,
		const FVector& SizeCm, const FVector& LocationCm,
		const FRotator& Rotation,
		UMaterialInstanceDynamic*& TintMaterial, const FLinearColor& Color)
	{
		if (!Part || Part->GetStaticMesh())
		{
			return;
		}
		Part->SetStaticMesh(Mesh);
		// 基础形原尺寸 100cm（球/柱直径高均 100），按目标尺寸缩放
		Part->SetRelativeScale3D(SizeCm / 100.f);
		Part->SetRelativeLocation(LocationCm);
		Part->SetRelativeRotation(Rotation);
		Part->SetCullDistance(CullDistanceCm); // 距离裁剪，远处不绘制
		ApplyPlaceholderTint(TintMaterial, Part, Color);
	};
	// 包体：压扁球贴地（中心高 = 半高，底部略埋地防悬空感）
	SetupPart(BagMesh, Sphere,
		FVector(BagWidthCm, BagDepthCm, BagHeightCm),
		FVector(0.f, 0.f, BagHeightCm * 0.42f), FRotator::ZeroRotator,
		BagTintMaterial, BagColor());
	// 翻盖：薄板斜搭包体上方后侧，像掀开一半的帆布盖
	SetupPart(FlapMesh, Cube,
		FVector(BagWidthCm * 0.82f, BagDepthCm * 0.62f, 7.f),
		FVector(0.f, -BagDepthCm * 0.16f, BagHeightCm * 0.92f),
		FRotator(-16.f, 0.f, 0.f),
		FlapTintMaterial, FlapColor());
	// 绑带：横箍包体中段的薄长条（半嵌包体表面）
	SetupPart(StrapMesh, Cube,
		FVector(BagWidthCm * 1.02f, 9.f, BagHeightCm * 0.34f),
		FVector(0.f, 0.f, BagHeightCm * 0.46f), FRotator::ZeroRotator,
		StrapTintMaterial, StrapColor());
	// 标记杆：细圆柱插包体侧后，杆顶挂小旗
	SetupPart(PoleMesh, Cylinder,
		FVector(5.f, 5.f, PoleHeightCm),
		FVector(BagWidthCm * 0.38f, -BagDepthCm * 0.30f, PoleHeightCm * 0.5f),
		FRotator(0.f, 0.f, 4.f),
		PoleTintMaterial, PoleColor());
	SetupPart(FlagMesh, Cube,
		FVector(42.f, 3.f, 26.f),
		FVector(BagWidthCm * 0.38f + 22.f, -BagDepthCm * 0.30f,
			PoleHeightCm - 18.f),
		FRotator::ZeroRotator,
		FlagTintMaterial, FlagColor());
}

void ALDDeathCache::ApplyPlaceholderTint(UMaterialInstanceDynamic*& Mid,
	UStaticMeshComponent* MeshComp, const FLinearColor& Color)
{
	if (!MeshComp)
	{
		return;
	}
	if (!Mid)
	{
		// 基础形自带 BasicShapeMaterial（Color 参数）；MID 只建
		// 一次缓存复用（同储物箱 ApplyPlaceholderTint 口径）
		Mid = MeshComp->CreateDynamicMaterialInstance(0);
	}
	if (Mid)
	{
		Mid->SetVectorParameterValue(TEXT("Color"), Color);
		Mid->SetVectorParameterValue(TEXT("BaseColor"), Color);
		Mid->SetVectorParameterValue(TEXT("Tint"), Color);
	}
}

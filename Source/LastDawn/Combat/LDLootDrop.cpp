#include "Combat/LDLootDrop.h"
#include "LDPlayerCharacter.h"
#include "Systems/LDInventoryComponent.h"
#include "LDObjectPool.h"
#include "Components/SphereComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/StaticMesh.h"
#include "Kismet/GameplayStatics.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "Engine/World.h"
// FSoftObjectPath/TSoftObjectPtr 由自身头文件链传递包含（与工程内
// LDBuildingComponent/LDAudioManager 软引用用法一致）；单独 include
// UObject/SoftObjectPath.h 会触发审计白名单 WARN，故不加。

namespace
{
// 分类网格约定路径：与 Tools/EditorScripts/
// create_lootdrop_blueprint.py 的 MESH_TABLE 逐字一致（改一处须
// 同步另一处）。源文件均在 Content/_ThirdParty 下真实存在，
// 导入后路径按 import_cc0_assets.py SOURCE_RULES 推导并已用其
// plan_imports 干跑核对：SurvivalKit -> /Game/Environment/
// Imported/Kenney_SurvivalKit，BlasterKit -> /Game/Weapons/
// Imported/Kenney_BlasterKit，剩余段 Models/FBX format 消毒为
// Models/FBX_format、文件名连字符消毒为下划线。两包均 CC0
// （各自 License.txt）。蓝图未生成时基类靠这组路径也有模型；
// 网格未导入/未 Cook 进包时 ApplyCategoryVisual 回退占位盒。
const TCHAR* const kSurvivalDir =
	TEXT("/Game/Environment/Imported/Kenney_SurvivalKit/Models/FBX_format/");
const TCHAR* const kBlasterDir =
	TEXT("/Game/Weapons/Imported/Kenney_BlasterKit/Models/FBX_format/");

TSoftObjectPtr<UStaticMesh> LootMeshSoftPath(const TCHAR* Dir, const TCHAR* Name)
{
	// 资产路径须带 .资产名 后缀才能 TryLoad/LoadSynchronous 解析
	return TSoftObjectPtr<UStaticMesh>(FSoftObjectPath(
		FString::Printf(TEXT("%s%s.%s"), Dir, Name, Name)));
}

// 一类掉落物的表现参数：目标最大边长（cm，按网格包围盒归一化，
// 不猜 FBX 导入单位）、色调、悬浮高度/幅度、自转速度。
struct FLDLootVisualStyle
{
	float TargetSizeCm;
	FLinearColor Tint;
	float HoverCm;
	float HoverAmpCm;
	float SpinDegPerSec;
};

// ItemId 细分（食物/水/医疗/弹药）：优先于类别选网格与表现。
// 弹药按 Ammo_ 前缀判（与 LDItemTypes 内置表 Ammo_* 一致，
// 将来新增弹药 Id 自动命中）；其余按内置表确切 Id。
enum class ELDLootVisualKind : uint8
{
	Category, Water, Food, Medical, Ammo
};

ELDLootVisualKind VisualKindFor(FName ItemId)
{
	if (ItemId == TEXT("CleanWater") || ItemId == TEXT("DirtyWater"))
		return ELDLootVisualKind::Water;
	if (ItemId == TEXT("Food") || ItemId == TEXT("CookedFood")
		|| ItemId == TEXT("RawMeat")) // 狩猎生肉同走食物网格，不用补给箱
		return ELDLootVisualKind::Food;
	if (ItemId == TEXT("Bandage"))
		return ELDLootVisualKind::Medical;
	if (ItemId.ToString().StartsWith(TEXT("Ammo_")))
		return ELDLootVisualKind::Ammo;
	return ELDLootVisualKind::Category;
}

FLDLootVisualStyle StyleFor(ELDItemCategory Category, ELDLootVisualKind Kind)
{
	switch (Kind)
	{
	case ELDLootVisualKind::Water:   return { 40.f, FLinearColor(0.30f, 0.60f, 0.90f), 24.f, 4.f, 60.f };
	case ELDLootVisualKind::Food:    return { 45.f, FLinearColor(0.90f, 0.45f, 0.18f), 22.f, 4.f, 55.f };
	case ELDLootVisualKind::Medical: return { 45.f, FLinearColor(0.95f, 0.35f, 0.30f), 24.f, 4.f, 55.f };
	case ELDLootVisualKind::Ammo:    return { 35.f, FLinearColor(0.65f, 0.55f, 0.25f), 22.f, 3.f, 65.f };
	default: break;
	}
	switch (Category)
	{
	case ELDItemCategory::Resource:   return { 55.f, FLinearColor(0.55f, 0.38f, 0.22f), 18.f, 3.f, 40.f };
	case ELDItemCategory::Consumable: return { 45.f, FLinearColor(0.90f, 0.55f, 0.20f), 22.f, 4.f, 55.f };
	case ELDItemCategory::Tool:       return { 70.f, FLinearColor(0.45f, 0.55f, 0.65f), 24.f, 4.f, 35.f };
	case ELDItemCategory::BuildKit:   return { 80.f, FLinearColor(0.70f, 0.58f, 0.35f), 20.f, 3.f, 30.f };
	case ELDItemCategory::QuestItem:  return { 70.f, FLinearColor(1.00f, 0.80f, 0.25f), 30.f, 6.f, 70.f };
	case ELDItemCategory::Misc:
	default:                          return { 55.f, FLinearColor(0.60f, 0.60f, 0.60f), 20.f, 4.f, 45.f };
	}
}

// 网格解析正/负缓存（全进程一份）：同一路径只同步加载一次，
// 满地同类掉落与池复用都命中缓存；加载失败记负缓存不再重试
// （每次 InitDrop 都走资产查找在手机上纯浪费），每路径只警告
// 一次。掉落网格是低模 CC0，首次同步加载开销小，且发生在
// 掉落生成瞬间、不在每帧路径上（与建造构件 ResolvePieceClass
// 同口径）。
UStaticMesh* ResolveLootMesh(const TSoftObjectPtr<UStaticMesh>& SoftMesh)
{
	if (SoftMesh.IsNull()) return nullptr;
	static TMap<FString, TWeakObjectPtr<UStaticMesh>> Cache;
	static TSet<FString> FailedPaths;
	const FString Path = SoftMesh.ToSoftObjectPath().ToString();
	if (const TWeakObjectPtr<UStaticMesh>* Hit = Cache.Find(Path))
	{
		if (UStaticMesh* Mesh = Hit->Get()) return Mesh;
		Cache.Remove(Path); // 资产已被卸载/GC，落到下面重新解析
	}
	if (FailedPaths.Contains(Path)) return nullptr;
	if (UStaticMesh* Mesh = SoftMesh.LoadSynchronous())
	{
		Cache.Add(Path, Mesh);
		return Mesh;
	}
	FailedPaths.Add(Path);
	UE_LOG(LogTemp, Warning,
		TEXT("[LastDawn][Loot] 掉落物网格载入失败（%s），回退占位盒；请确认已跑 import_cc0_assets.py 导入且资产已 Cook 进包（见 Docs/LootDropBlueprints.md）"),
		*Path);
	return nullptr;
}
} // namespace

ALDLootDrop::ALDLootDrop()
{
	PrimaryActorTick.bCanEverTick = true;
	PrimaryActorTick.TickInterval = 0.1f; // 吸附判定降频，满地掉落也不吃帧

	PickupSphere = CreateDefaultSubobject<USphereComponent>(TEXT("PickupSphere"));
	PickupSphere->InitSphereRadius(PickupRadius);
	PickupSphere->SetCollisionEnabled(ECollisionEnabled::NoCollision); // 距离判定拾取，不走物理重叠省开销
	RootComponent = PickupSphere;

	Mesh = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("Mesh"));
	Mesh->SetupAttachment(RootComponent);
	Mesh->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	Mesh->SetCastShadow(false); // 小掉落物不投阴影，省手机功耗

	// 分类网格默认软引用（只存路径不加载，InitDrop 才解析）：
	// BP_LootDrop 会在 CDO 上覆写同一组字段，基类直用时靠这里。
	ResourceMesh   = LootMeshSoftPath(kSurvivalDir, TEXT("resource_wood"));    // 材料堆
	ConsumableMesh = LootMeshSoftPath(kSurvivalDir, TEXT("box_open"));         // 补给箱
	ToolMesh       = LootMeshSoftPath(kSurvivalDir, TEXT("tool_axe"));         // 工具/武器
	BuildKitMesh   = LootMeshSoftPath(kSurvivalDir, TEXT("resource_planks"));  // 建材捆
	QuestItemMesh  = LootMeshSoftPath(kSurvivalDir, TEXT("chest"));            // 任务宝箱
	MiscMesh       = LootMeshSoftPath(kBlasterDir,  TEXT("crate_small"));      // 杂项箱
	WaterMesh      = LootMeshSoftPath(kSurvivalDir, TEXT("bottle"));           // 水瓶
	FoodMesh       = LootMeshSoftPath(kSurvivalDir, TEXT("fish"));             // 食物
	MedicalMesh    = LootMeshSoftPath(kSurvivalDir, TEXT("box"));              // 医疗补给盒
	AmmoMesh       = LootMeshSoftPath(kBlasterDir,  TEXT("clip_small"));       // 弹匣
}

void ALDLootDrop::InitDrop(FName InResource, int32 InAmount, ALDObjectPool* InPool)
{
	ResourceName = InResource;
	Amount = InAmount;
	PieceDurabilities.Reset(); // 池复用不残留上一堆的耐久
	ObjectPool = InPool;
	AgeSeconds = 0.f;
	bPickedUp = false;
	bNoMagnet = false;
	bDiscardedDrop = false;
	PickupDelayRemaining = 0.f;
	PickupRetryCooldown = 0.f;
	SetActorTickEnabled(true);
	ApplyCategoryVisual(); // 按类别定版网格/缩放/色调/悬浮参数
}

void ALDLootDrop::ApplyCategoryVisual()
{
	if (!Mesh) return;
	// 类别查内置默认表（掉落生成点不传 DataTable；将来物品表
	// 外置时这里须同步改查表，否则新物品一律 Misc 外观）。
	// 未知物品不拦截掉落（既有口径），外观按 Misc。
	const FLDItemDef* Def = LDItems::FindDef(ResourceName, nullptr);
	VisualCategory = Def ? Def->Category : ELDItemCategory::Misc;
	const ELDLootVisualKind Kind = VisualKindFor(ResourceName);
	const FLDLootVisualStyle Style = StyleFor(VisualCategory, Kind);

	const TSoftObjectPtr<UStaticMesh>* SoftMesh = &MiscMesh;
	switch (Kind)
	{
	case ELDLootVisualKind::Water:   SoftMesh = &WaterMesh; break;
	case ELDLootVisualKind::Food:    SoftMesh = &FoodMesh; break;
	case ELDLootVisualKind::Medical: SoftMesh = &MedicalMesh; break;
	case ELDLootVisualKind::Ammo:    SoftMesh = &AmmoMesh; break;
	case ELDLootVisualKind::Category:
		switch (VisualCategory)
		{
		case ELDItemCategory::Resource:   SoftMesh = &ResourceMesh; break;
		case ELDItemCategory::Consumable: SoftMesh = &ConsumableMesh; break;
		case ELDItemCategory::Tool:       SoftMesh = &ToolMesh; break;
		case ELDItemCategory::BuildKit:   SoftMesh = &BuildKitMesh; break;
		case ELDItemCategory::QuestItem:  SoftMesh = &QuestItemMesh; break;
		case ELDItemCategory::Misc:
		default:                          SoftMesh = &MiscMesh; break;
		}
		break;
	}

	UStaticMesh* Resolved = ResolveLootMesh(*SoftMesh);
	const bool bPlaceholder = (Resolved == nullptr);
	if (bPlaceholder)
	{
		// 引擎内置 Cube（100cm 边长，与 ALDBuildPiece 占位同口径）：
		// 正式网格未导入/未进包时仍有实体+类别色调，不隐形不崩。
		Resolved = LoadObject<UStaticMesh>(
			nullptr, TEXT("/Engine/BasicShapes/Cube.Cube"));
	}
	if (Resolved && Mesh->GetStaticMesh() != Resolved)
	{
		Mesh->SetStaticMesh(Resolved);
	}

	// 缩放按包围盒最大边归一化到类别目标尺寸（不猜导入单位）；
	// 数量越多堆越大（对数封顶 +30%），一眼分清大堆小堆。
	// 包围盒退化（读不到尺寸）时缩放回退 1，不除零。
	float Scale = 1.f;
	float BottomOffsetZ = 0.f;
	if (Resolved)
	{
		const FBoxSphereBounds Bounds = Resolved->GetBounds();
		const float MaxDim = Bounds.BoxExtent.GetMax() * 2.f;
		if (MaxDim > 1.f)
		{
			const float AmountMul = FMath::Clamp(
				1.f + 0.06f * FMath::Log2(static_cast<float>(FMath::Max(Amount, 1))),
				1.f, 1.3f);
			Scale = FMath::Clamp(
				Style.TargetSizeCm * AmountMul * VisualScaleMultiplier / MaxDim,
				0.01f, 50.f);
			// 底面贴悬浮基准：原点在底部时偏移为 0、原点居中时
			// 抬半高；只修 Z（水平不修，修了自转会绕偏心轨道）。
			BottomOffsetZ = (Bounds.BoxExtent.Z - Bounds.Origin.Z) * Scale;
		}
	}
	VisualHoverBaseZ = Style.HoverCm + BottomOffsetZ;
	VisualHoverAmpCm = Style.HoverAmpCm;
	VisualSpinDegPerSec = Style.SpinDegPerSec;
	VisualPhase = FMath::FRand() * 2.f * PI;
	VisualYawDeg = FMath::FRand() * 360.f;
	Mesh->SetRelativeScale3D(FVector(Scale));
	Mesh->SetRelativeLocation(FVector(0.f, 0.f, VisualHoverBaseZ));
	Mesh->SetRelativeRotation(FRotator(0.f, VisualYawDeg, 0.f));

	// 色调：动态材质实例写同名参数（占位盒 BasicShapeMaterial
	// 与带 Color 参数的母材质生效；导入材质无同名参数时无-op
	// 保留原色）。换网格才重建 MID 对齐材质槽 0 父材质，
	// 同网格池复用只改参数；关掉色调时清覆盖回网格原材质。
	if (!bApplyCategoryTint)
	{
		Mesh->SetMaterial(0, nullptr);
		TintMaterial = nullptr;
		TintMesh.Reset();
	}
	else if (Resolved)
	{
		if (!TintMaterial || TintMesh.Get() != Resolved)
		{
			TintMaterial = Mesh->CreateDynamicMaterialInstance(0);
			TintMesh = Resolved;
		}
		if (TintMaterial)
		{
			TintMaterial->SetVectorParameterValue(TEXT("Color"), Style.Tint);
			TintMaterial->SetVectorParameterValue(TEXT("BaseColor"), Style.Tint);
			TintMaterial->SetVectorParameterValue(TEXT("Tint"), Style.Tint);
		}
	}
}

void ALDLootDrop::InitDiscardedDrop(FName InResource, int32 InAmount, ALDObjectPool* InPool)
{
	InitDiscardedDropWithDurability(InResource, InAmount, InPool, -1.f);
}

void ALDLootDrop::InitDiscardedDropWithDurability(FName InResource, int32 InAmount, ALDObjectPool* InPool, float InDurability)
{
	InitDrop(InResource, InAmount, InPool);
	bNoMagnet = true; // 丢弃物留在原地，不吸回刚腾出负重的背包
	bDiscardedDrop = true;
	PickupDelayRemaining = DiscardPickupDelaySeconds;
	// 带耐久单件：显式耐久优先，否则领取背包丢弃广播期间登记的
	// 待交接耐久（主角 SpawnDiscardedDrop 不传耐久，靠此领取保留；
	// 领取不到即普通丢弃，拾回按无耐久/满耐久口径）
	float Durability = InDurability;
	if (Durability < 0.f)
	{
		ULDInventoryComponent::ClaimDiscardedDurability(InResource, Durability);
	}
	if (Durability >= 0.f && Amount > 0)
	{
		PieceDurabilities.Add(Durability);
	}
}

void ALDLootDrop::MergeAmount(int32 InAmount)
{
	if (InAmount <= 0 || bPickedUp) return;
	Amount += InAmount;
	// 合并件带耐久（逐个丢弃同种护甲合并进本堆）：领取待交接
	// 耐久逐件登记，拾回时每件各自独占格、耐久不混算不重置
	float MergedDurability = -1.f;
	if (ULDInventoryComponent::ClaimDiscardedDurability(ResourceName, MergedDurability)
		&& MergedDurability >= 0.f)
	{
		PieceDurabilities.Add(MergedDurability);
	}
	AgeSeconds = 0.f; // 合并刷新超时，不让刚补的量跟着旧堆一起消失
	// 丢弃堆合并后刷新拾取延迟：玩家正站在堆上连丢时不秒回包
	if (bDiscardedDrop) PickupDelayRemaining = FMath::Max(PickupDelayRemaining, DiscardPickupDelaySeconds);
}

void ALDLootDrop::ForceDespawn()
{
	if (bPickedUp) return;
	bPickedUp = true;
	Amount = 0;
	PieceDurabilities.Reset();
	ReturnToPool();
}

void ALDLootDrop::Tick(float DeltaSeconds)
{
	Super::Tick(DeltaSeconds);
	if (bPickedUp) return;
	AgeSeconds += DeltaSeconds;
	if (AgeSeconds >= DespawnSeconds)
	{
		ReturnToPool();
		return;
	}

	if (PickupDelayRemaining > 0.f) PickupDelayRemaining -= DeltaSeconds;
	if (PickupRetryCooldown > 0.f) PickupRetryCooldown -= DeltaSeconds;

	ALDPlayerCharacter* Player = Cast<ALDPlayerCharacter>(UGameplayStatics::GetPlayerCharacter(this, 0));
	if (!Player) return;
	const FVector ToPlayer = Player->GetActorLocation() - GetActorLocation();
	const float Dist = ToPlayer.Size();

	// 悬浮旋转：复用本 0.1s 降频 Tick，不新增常驻高频 Tick；
	// 仅玩家在 VisualAnimRadius 内更新（远处零开销），拾取延迟/
	// 满包节流期间也照常转（丢弃物 1s 防秒回包内保持可见）。
	// 只动 Mesh 相对变换，不影响吸附/拾取的 Actor 距离判定。
	if (bEnableHoverSpin && Mesh && Dist <= VisualAnimRadius)
	{
		VisualYawDeg = FMath::Fmod(
			VisualYawDeg + VisualSpinDegPerSec * DeltaSeconds, 360.f);
		const float BobZ = VisualHoverBaseZ
			+ FMath::Sin(AgeSeconds * 2.2f + VisualPhase) * VisualHoverAmpCm;
		Mesh->SetRelativeLocation(FVector(0.f, 0.f, BobZ));
		Mesh->SetRelativeRotation(FRotator(0.f, VisualYawDeg, 0.f));
	}

	if (Dist <= PickupRadius)
	{
		if (PickupDelayRemaining > 0.f || PickupRetryCooldown > 0.f) return;
		// 带耐久单件先拾（独占背包格、耐久原样入包）：背包满/无空格
		// 时整件留地上节流重试，不退化为普通入包把耐久刷满；拾完
		// 一件下个降频 Tick 再拾其余，避免一帧连扫背包。
		if (!PieceDurabilities.IsEmpty() && Amount > 0)
		{
			ULDInventoryComponent* Inv = Player->InventoryComp;
			if (Inv && Inv->AddItemWithDurability(ResourceName, PieceDurabilities[0]))
			{
				Player->SyncLegacyInventoryMirror(); // 同 TryPickupResource 口径
				PieceDurabilities.RemoveAt(0);
				Amount -= 1;
				if (Amount <= 0)
				{
					bPickedUp = true;
					Amount = 0;
					ReturnToPool();
				}
			}
			else
			{
				PickupRetryCooldown = 0.5f; // 满包节流，同普通拾取口径
			}
			return;
		}
		// 只入包装得下的部分：剩余留在地上（背包满不吞掉落物，
		// 也不走 AddResource 的溢出暂存——那会让掉落物凭空消失）。
		const int32 Leftover = Player->TryPickupResource(ResourceName, Amount);
		if (Leftover <= 0)
		{
			bPickedUp = true;
			Amount = 0;
			ReturnToPool();
		}
		else
		{
			Amount = Leftover; // 部分拾取后地上只剩装不下的
			PickupRetryCooldown = 0.5f; // 满包时节流，不每 0.1s 扫一遍背包
		}
	}
	else if (!bNoMagnet && PickupDelayRemaining <= 0.f && Dist <= MagnetRadius)
	{
		// 吸附：向玩家加速飞（降频 Tick 下步长放大，观感仍顺滑）
		const float Speed = FMath::Lerp(900.f, 260.f, Dist / MagnetRadius);
		SetActorLocation(GetActorLocation() + ToPlayer.GetSafeNormal() * Speed * DeltaSeconds);
	}
	// 超出吸附半径什么都不做（远处掉落零开销）
}

void ALDLootDrop::ReturnToPool()
{
	if (ObjectPool)
	{
		ObjectPool->Release(this); // 池负责隐藏/关碰撞/关 Tick
	}
	else
	{
		Destroy();
	}
}

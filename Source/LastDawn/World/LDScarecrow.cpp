#include "World/LDScarecrow.h"
#include "Audio/LDAudioManager.h"
#include "Components/BoxComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/StaticMesh.h"
#include "Engine/World.h"
#include "Kismet/GameplayStatics.h"
#include "LDDayNightCycle.h"
#include "LDInfectedAIController.h"
#include "LDInfectedCharacter.h"
#include "LDSurvivalComponent.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "Systems/LDSaveSubsystem.h"
#include "TimerManager.h"

DEFINE_LOG_CATEGORY_STATIC(LogLDScarecrow, Log, All);

namespace
{
// 占位色（灰黄低饱和末世色，绝不白膜；与 LDWatchtower 同口径）
FLinearColor DarkWoodColor() { return FLinearColor(FColor(74, 60, 44)); }    // 竖杆/斜撑深木
FLinearColor OldWoodColor() { return FLinearColor(FColor(102, 84, 60)); }    // 横臂旧木
FLinearColor StrawColor() { return FLinearColor(FColor(168, 144, 92)); }     // 麦秸填充（手/颈/腰束）
FLinearColor HatColor() { return FLinearColor(FColor(150, 128, 84)); }       // 草帽（比麦秸暗一档）
FLinearColor SackColor() { return FLinearColor(FColor(128, 112, 88)); }      // 麻布袋头
FLinearColor ShirtColor() { return FLinearColor(FColor(92, 102, 112)); }     // 灰蓝破布衣（完好）
FLinearColor SleeveColor() { return FLinearColor(FColor(84, 94, 104)); }     // 袖子（略暗于躯干）
FLinearColor PantsColor() { return FLinearColor(FColor(96, 84, 70)); }       // 褐灰裤腿
FLinearColor PatchColor() { return FLinearColor(FColor(132, 84, 64)); }      // 锈红补丁布
FLinearColor FiberColor() { return FLinearColor(FColor(140, 126, 96)); }     // 麻绳腰带
FLinearColor DirtColor() { return FLinearColor(FColor(88, 76, 58)); }        // 杆基土堆
// 破布衣状态色：完好灰蓝（上）/ 破损死灰 / 停用暗灰
FLinearColor ShirtBrokenColor() { return FLinearColor(FColor(96, 92, 84)); }
FLinearColor ShirtDisabledColor() { return FLinearColor(FColor(72, 74, 76)); }

// 部件表颜色种类（拼装件染色查表用）
enum class EPartColor : uint8
{
	DarkWood, OldWood, Straw, Hat, Sack, Shirt, Sleeve, Pants, Patch, Fiber, Dirt
};

FLinearColor PartColor(EPartColor Kind)
{
	switch (Kind)
	{
	case EPartColor::DarkWood: return DarkWoodColor();
	case EPartColor::OldWood: return OldWoodColor();
	case EPartColor::Straw: return StrawColor();
	case EPartColor::Hat: return HatColor();
	case EPartColor::Sack: return SackColor();
	case EPartColor::Shirt: return ShirtColor();
	case EPartColor::Sleeve: return SleeveColor();
	case EPartColor::Pants: return PantsColor();
	case EPartColor::Patch: return PatchColor();
	case EPartColor::Fiber: return FiberColor();
	default: return DirtColor();
	}
}

// 占位拼装部件表：本体拼装与 ghost 多件实形共用同一张表
// （预览=实物形状不漂移，同瞭望塔口径）。原点=杆基中心地面
// 落点，假人总高约 219cm（草帽顶），横臂张开约 214cm
// （含麦秸手）——人形轮廓是引怪的卖点，尺寸按真人略放大
// 一档，夜里轮廓才立得住。Pole 走继承 Mesh、HatBrim/Head/
// Shirt 走专用组件，其余为 AssemblyParts 拼装件；ghost 里
// 圆柱件以方盒近似。
struct FScarecrowPartDef
{
	const TCHAR* Name;
	FVector Location;
	FVector SizeCm;
	FRotator Rotation;
	EPartColor Color;
	bool bCylinder;
};

const TArray<FScarecrowPartDef>& GetPartDefs()
{
	static const TArray<FScarecrowPartDef> Defs = {
		// 竖杆（继承 Mesh）：十字架竖杆，入土段含在高度内
		{ TEXT("Pole"), FVector(0.f, 0.f, 100.f),
			FVector(10.f, 10.f, 200.f), FRotator::ZeroRotator,
			EPartColor::DarkWood, false },
		// 横臂：十字架横杆，袖子套在它上面
		{ TEXT("CrossArm"), FVector(0.f, 0.f, 158.f),
			FVector(176.f, 8.f, 8.f), FRotator::ZeroRotator,
			EPartColor::OldWood, false },
		// 斜撑：杆后斜撑防倒（手工营地感）
		{ TEXT("Brace"), FVector(0.f, 30.f, 58.f),
			FVector(8.f, 8.f, 124.f), FRotator(28.f, 0.f, 0.f),
			EPartColor::DarkWood, false },
		// 杆基土堆（圆柱压扁）
		{ TEXT("DirtMound"), FVector(0.f, 0.f, 6.f),
			FVector(92.f, 92.f, 12.f), FRotator::ZeroRotator,
			EPartColor::Dirt, true },
		// 头（专用组件）：麻布袋塞麦秸，破损时低头歪向一侧
		{ TEXT("Head"), FVector(0.f, 0.f, 182.f),
			FVector(30.f, 28.f, 34.f), FRotator::ZeroRotator,
			EPartColor::Sack, false },
		// 颈部麦秸束（衣领口露草）
		{ TEXT("StrawNeck"), FVector(0.f, 0.f, 163.f),
			FVector(38.f, 34.f, 12.f), FRotator::ZeroRotator,
			EPartColor::Straw, false },
		// 草帽帽檐（专用组件，圆柱压扁）：破损时倾斜耷拉
		{ TEXT("HatBrim"), FVector(0.f, 0.f, 200.f),
			FVector(66.f, 66.f, 5.f), FRotator::ZeroRotator,
			EPartColor::Hat, true },
		// 草帽帽顶（圆柱）
		{ TEXT("HatTop"), FVector(0.f, 0.f, 210.f),
			FVector(34.f, 34.f, 18.f), FRotator::ZeroRotator,
			EPartColor::Hat, true },
		// 破布衣躯干（专用组件，状态色件）
		{ TEXT("Shirt"), FVector(0.f, 0.f, 128.f),
			FVector(52.f, 30.f, 62.f), FRotator::ZeroRotator,
			EPartColor::Shirt, false },
		// 补丁布（贴躯干正面，破布感）
		{ TEXT("Patch"), FVector(13.f, -16.f, 134.f),
			FVector(18.f, 3.f, 22.f), FRotator(0.f, 0.f, 8.f),
			EPartColor::Patch, false },
		// 双袖（套横臂，微下垂）：绕 Y 轴俯仰给垂感
		{ TEXT("SleeveL"), FVector(-60.f, 0.f, 154.f),
			FVector(70.f, 20.f, 20.f), FRotator(6.f, 0.f, 0.f),
			EPartColor::Sleeve, false },
		{ TEXT("SleeveR"), FVector(60.f, 0.f, 154.f),
			FVector(70.f, 20.f, 20.f), FRotator(-6.f, 0.f, 0.f),
			EPartColor::Sleeve, false },
		// 袖口麦秸手（露草的手）
		{ TEXT("StrawHandL"), FVector(-100.f, 0.f, 152.f),
			FVector(24.f, 14.f, 14.f), FRotator(0.f, 0.f, 0.f),
			EPartColor::Straw, false },
		{ TEXT("StrawHandR"), FVector(100.f, 0.f, 152.f),
			FVector(24.f, 14.f, 14.f), FRotator(0.f, 0.f, 0.f),
			EPartColor::Straw, false },
		// 麻绳腰带
		{ TEXT("Belt"), FVector(0.f, 0.f, 98.f),
			FVector(54.f, 32.f, 8.f), FRotator::ZeroRotator,
			EPartColor::Fiber, false },
		// 腰侧麦秸束（衣摆下露草）
		{ TEXT("StrawWaistL"), FVector(-20.f, 0.f, 90.f),
			FVector(16.f, 26.f, 18.f), FRotator::ZeroRotator,
			EPartColor::Straw, false },
		{ TEXT("StrawWaistR"), FVector(20.f, 0.f, 90.f),
			FVector(16.f, 26.f, 18.f), FRotator::ZeroRotator,
			EPartColor::Straw, false },
		// 双裤腿（垂到近地面，裤脚露草靠土堆遮）
		{ TEXT("PantLegL"), FVector(-14.f, 0.f, 58.f),
			FVector(22.f, 24.f, 76.f), FRotator::ZeroRotator,
			EPartColor::Pants, false },
		{ TEXT("PantLegR"), FVector(14.f, 0.f, 58.f),
			FVector(22.f, 24.f, 76.f), FRotator::ZeroRotator,
			EPartColor::Pants, false },
	};
	return Defs;
}
} // namespace

TArray<FLDItemAmount> ALDScarecrow::BuildCosts()
{
	return {
		FLDItemAmount(TEXT("Wood"), 6),
		FLDItemAmount(TEXT("Fiber"), 8),
		FLDItemAmount(TEXT("Cloth"), 3),
	};
}

TArray<FLDItemAmount> ALDScarecrow::RepairCosts()
{
	return {
		FLDItemAmount(TEXT("Fiber"), 4),
		FLDItemAmount(TEXT("Cloth"), 1),
	};
}

const TArray<FLDPreviewPartLayout>& ALDScarecrow::GetPlaceholderPartLayouts()
{
	static const TArray<FLDPreviewPartLayout> Layouts = []()
	{
		TArray<FLDPreviewPartLayout> Result;
		for (const FScarecrowPartDef& Def : GetPartDefs())
		{
			FLDPreviewPartLayout Layout;
			Layout.PartName = FName(Def.Name);
			Layout.Location = Def.Location;
			// 引擎 Cube 100cm 边长按尺寸缩放（同 ApplyBoxPlaceholder）
			Layout.Scale = Def.SizeCm / 100.f;
			Layout.Rotation = Def.Rotation;
			Result.Add(Layout);
		}
		return Result;
	}();
	return Layouts;
}

ALDScarecrow::ALDScarecrow()
{
	PrimaryActorTick.bCanEverTick = false; // 手机架构：1Hz 定时扫描，不开 Tick

	// 旧单资源放置路径造价兜底；正式造价在建造构件表
	// Scarecrow 行（BuildCosts）。耐久即 Health，与构件表
	// MaxHealth 260 一致。
	CostResource = TEXT("Wood");
	CostAmount = 6;
	MaxHealth = SuggestedMaxHealth;
	Health = MaxHealth;

	// 竖杆走继承 Mesh：无碰撞不挡路（见 HitBox 注释），不投阴影
	if (Mesh)
	{
		Mesh->SetCollisionEnabled(ECollisionEnabled::NoCollision);
		Mesh->SetCastShadow(false);
	}

	auto MakePartMesh = [this](const TCHAR* Name) -> UStaticMeshComponent*
	{
		UStaticMeshComponent* Comp =
			CreateDefaultSubobject<UStaticMeshComponent>(Name);
		Comp->SetupAttachment(RootComponent);
		Comp->SetCollisionEnabled(ECollisionEnabled::NoCollision);
		Comp->SetCastShadow(false);
		return Comp;
	};
	// 按部件表定形组件：专用件单列指针，其余进拼装数组
	// （顺序与 EnsureVisuals 遍历一致，不可只改一处）
	for (const FScarecrowPartDef& Def : GetPartDefs())
	{
		if (FCString::Strcmp(Def.Name, TEXT("Pole")) == 0)
		{
			continue; // 继承 Mesh
		}
		UStaticMeshComponent* Comp = MakePartMesh(Def.Name);
		if (FCString::Strcmp(Def.Name, TEXT("HatBrim")) == 0)
		{
			HatBrimMesh = Comp;
		}
		else if (FCString::Strcmp(Def.Name, TEXT("Head")) == 0)
		{
			HeadMesh = Comp;
		}
		else if (FCString::Strcmp(Def.Name, TEXT("Shirt")) == 0)
		{
			ShirtMesh = Comp;
		}
		else
		{
			AssemblyParts.Add(Comp);
			AssemblyTints.Add(nullptr);
		}
	}

	HitBox = CreateDefaultSubobject<UBoxComponent>(TEXT("HitBox"));
	HitBox->SetupAttachment(RootComponent);
	// 罩住假人躯干+横臂（玩家站在假人边射线可达）；只做
	// Visibility 阻挡供 Interact 命中，不阻挡 Pawn/投射物
	// （占位期宁可穿架不可实心堵路，见头文件注释）
	HitBox->InitBoxExtent(FVector(70.f, 40.f, 110.f));
	HitBox->SetRelativeLocation(FVector(0.f, 0.f, 110.f));
	HitBox->SetCollisionEnabled(ECollisionEnabled::QueryOnly);
	HitBox->SetCollisionObjectType(ECC_WorldStatic);
	HitBox->SetCollisionResponseToAllChannels(ECR_Ignore);
	HitBox->SetCollisionResponseToChannel(ECC_Visibility, ECR_Block);
	// Pawn Overlap 供主角近距兜底球形重叠扫到（QueryOnly 不
	// 挡路，同瞭望塔 HitBox 口径）
	HitBox->SetCollisionResponseToChannel(ECC_Pawn, ECR_Overlap);
	HitBox->SetGenerateOverlapEvents(false);
	HitBox->SetCastShadow(false);
}

void ALDScarecrow::BeginPlay()
{
	Super::BeginPlay();
	if (ScarecrowId.IsNone())
	{
		const FVector Loc = GetActorLocation();
		ScarecrowId = FName(*FString::Printf(TEXT("Scarecrow_Built_%d_%d"),
			FMath::RoundToInt(Loc.X / 10.f), FMath::RoundToInt(Loc.Y / 10.f)));
	}
	bEnabled = bStartEnabled;
	AttractedCount = 0;
	TearingCount = 0;
	bBrokenCached = IsBroken();
	// 音效未武装：生成/读档紧随其后的 SyncDurability 初始
	// 翻转不播撕烂声，首拍扫描后才武装（见头文件注释）
	bAudioPrimed = false;
	LastTearingSoundTimeSeconds = -1000.0;
	EnsureVisuals();
	RefreshVisual();
	// 1Hz 扫描定时器（间隔钳制下限 1s）；首拍等满一间隔，
	// 避免多座稻草人同帧 BeginPlay 时叠加扫描尖峰
	// （相位天然错开，同瞭望塔口径）
	if (UWorld* World = GetWorld())
	{
		World->GetTimerManager().SetTimer(ScanTimer, this,
			&ALDScarecrow::ScanOnce,
			FMath::Max(ScanIntervalSeconds, 1.0f), /*bLoop=*/true);
	}
}

void ALDScarecrow::EndPlay(const EEndPlayReason::Type EndPlayReason)
{
	GetWorldTimerManager().ClearTimer(ScanTimer);
	Super::EndPlay(EndPlayReason);
}

bool ALDScarecrow::Interact(AActor* Interactor)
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
		return false;
	}
	// 玩家真实交互即武装音效：读档后首拍扫描前就修理，
	// 修好声也照播（初始同步翻转不播的例外只留给系统对齐）
	bAudioPrimed = true;
	if (IsBroken())
	{
		// 破损态交互=修理请求：材料扣除与回耐久在集成方
		// （本类不碰背包）；无人监听时返回 false 不假装受理
		if (!OnRepairRequested.IsBound())
		{
			return false;
		}
		OnRepairRequested.Broadcast(this, Who);
		return true;
	}
	SetEnabled(!bEnabled);
	return true;
}

FText ALDScarecrow::GetInteractPrompt() const
{
	if (IsDestroyed())
	{
		return FText::FromString(TEXT("稻草人诱饵（已彻底撕烂，修理后恢复）"));
	}
	if (IsBroken())
	{
		return FText::FromString(
			TEXT("稻草人诱饵（已撕烂失效，点击修理：纤维 x4 + 布料 x1）"));
	}
	if (!bEnabled)
	{
		return FText::FromString(TEXT("启用稻草人诱饵"));
	}
	const int32 RadiusMeters =
		FMath::RoundToInt(GetEffectiveAttractRadius() / 100.f);
	if (AttractedCount > 0)
	{
		return FText::FromString(FString::Printf(
			TEXT("稻草人诱饵引住了 %d 只感染者（耐久 %d%%，点击停用）"),
			AttractedCount,
			MaxHealth > 0.f
				? FMath::RoundToInt(Health / MaxHealth * 100.f) : 0));
	}
	return FText::FromString(FString::Printf(
		TEXT("稻草人诱饵守望中 · 吸引半径 %d 米%s（点击停用）"),
		RadiusMeters, bNight ? TEXT(" · 夜晚半径放大") : TEXT("")));
}

bool ALDScarecrow::IsBroken() const
{
	if (MaxHealth <= 0.f)
	{
		return true; // 异常配置不引怪，宁可失效不可误引
	}
	return Health <= MaxHealth * FMath::Clamp(BrokenHealthFraction, 0.f, 0.9f);
}

ELDScarecrowHUDState ALDScarecrow::GetHUDState() const
{
	// 优先级 Destroyed > Broken > Disabled > Tearing >
	// Functioning（见头文件枚举注释）：破损待修优先于停用
	// 显示，撕扯是生效子态单独成档。
	if (IsDestroyed())
	{
		return ELDScarecrowHUDState::Destroyed;
	}
	if (IsBroken())
	{
		return ELDScarecrowHUDState::Broken;
	}
	if (!bEnabled)
	{
		return ELDScarecrowHUDState::Disabled;
	}
	return TearingCount > 0 ? ELDScarecrowHUDState::Tearing
		: ELDScarecrowHUDState::Functioning;
}

int32 ALDScarecrow::GetDurabilityPercent() const
{
	if (MaxHealth <= 0.f)
	{
		return 0;
	}
	return FMath::Clamp(
		FMath::RoundToInt(Health / MaxHealth * 100.f), 0, 100);
}

FLDScarecrowHUDInfo ALDScarecrow::GetHUDInfo() const
{
	FLDScarecrowHUDInfo Info;
	Info.State = GetHUDState();
	Info.DurabilityPercent = GetDurabilityPercent();
	Info.AttractedCount = AttractedCount;
	Info.TearingCount = TearingCount;
	return Info;
}

float ALDScarecrow::GetEffectiveAttractRadius() const
{
	if (!IsFunctioning())
	{
		return 0.f; // 停用/破损：不引怪
	}
	return BaseAttractRadius * (bNight ? NightRadiusScale : DayRadiusScale);
}

void ALDScarecrow::SetEnabled(bool bNewEnabled)
{
	if (bEnabled == bNewEnabled)
	{
		return;
	}
	bEnabled = bNewEnabled;
	if (!bEnabled)
	{
		// 停用立即清计数（已发出的吸引计时不撤销、自然过期，
		// 同噪音诱饵哑火口径，不瞬间放怪回巡逻）
		TearingCount = 0;
		SetAttractedCount(0, /*bBroadcast=*/true);
	}
	ULDSaveSubsystem::MarkDirty(this);
	RefreshVisual();
}

void ALDScarecrow::ForceScan()
{
	// 对象池复用不走 BeginPlay 时，借本口重启扫描定时器
	// （集成方复用后调一次即可，平时 1Hz 自动扫）
	if (UWorld* World = GetWorld())
	{
		if (!World->GetTimerManager().IsTimerActive(ScanTimer))
		{
			World->GetTimerManager().SetTimer(ScanTimer, this,
				&ALDScarecrow::ScanOnce,
				FMath::Max(ScanIntervalSeconds, 1.0f), /*bLoop=*/true);
		}
	}
	ScanOnce();
}

float ALDScarecrow::ApplyTearingDamage(float Amount, AActor* Attacker)
{
	// 破损/停用不承伤：假人已撕烂或被收起，感染者失去
	// 兴趣（与自结算口径一致，外部 AI 接线也不会把已
	// 失效的假人继续拆到负耐久）
	if (!IsFunctioning() || Amount <= 0.f)
	{
		return 0.f;
	}
	bAudioPrimed = true; // 真实撕扯入口：本笔若撕烂要播撕烂声
	const float Applied = ApplyDamageThrottled(Amount);
	if (Applied > 0.f)
	{
		UE_LOG(LogLDScarecrow, Verbose,
			TEXT("Scarecrow %s torn by %s: -%.1f, health %.1f/%.1f"),
			*ScarecrowId.ToString(),
			Attacker ? *Attacker->GetName() : TEXT("unknown"),
			Applied, Health, MaxHealth);
	}
	return Applied;
}

float ALDScarecrow::RepairByAmount(float Amount)
{
	if (Amount <= 0.f || MaxHealth <= 0.f)
	{
		return 0.f;
	}
	bAudioPrimed = true; // 真实修理入口：修回破损线以上播修好声
	const float Before = Health;
	Health = FMath::Clamp(Health + Amount, 0.f, MaxHealth);
	// 修回破损线以上自动恢复引怪（广播翻转，下一拍扫描
	// 重新引怪；不立即扫，防修理瞬间怪群回头贴脸玩家）
	RefreshBrokenState(/*bBroadcast=*/true);
	RefreshVisual();
	return Health - Before;
}

float ALDScarecrow::RepairToFull()
{
	return RepairByAmount(MaxHealth);
}

void ALDScarecrow::SyncDurability(float NewDurability, float DurabilityCeiling)
{
	// 上限只升不降（同瞭望塔口径）：熟练度增益的绝对值
	// 重复同步幂等不叠乘
	MaxHealth = FMath::Max3(MaxHealth, DurabilityCeiling, NewDurability);
	Health = FMath::Clamp(NewDurability, 0.f, MaxHealth);
	RefreshBrokenState(/*bBroadcast=*/true);
	RefreshVisual();
}

void ALDScarecrow::ResetScarecrowState()
{
	GetWorldTimerManager().ClearTimer(ScanTimer);
	TearingCount = 0;
	SetAttractedCount(0, /*bBroadcast=*/false);
	bEnabled = bStartEnabled;
	bBrokenCached = IsBroken();
	DamageWindowStartTime = -1.0;
	DamageAppliedInWindow = 0.f;
	// 音效状态随重置清零：复用后初始同步不播、首撕立即播
	bAudioPrimed = false;
	LastTearingSoundTimeSeconds = -1000.0;
	RefreshVisual();
	// 扫描定时器已停：对象池复用后集成方调 ForceScan 重启
	// （或走正常 BeginPlay），见 ForceScan 注释
}

FLDScarecrowSaveData ALDScarecrow::ExportState() const
{
	FLDScarecrowSaveData Data;
	Data.ScarecrowId = ScarecrowId;
	Data.bEnabled = bEnabled;
	return Data;
}

void ALDScarecrow::ImportState(const FLDScarecrowSaveData& Data)
{
	// 吸引计数不进存档，首拍扫描重判；破损由耐久镜像决定
	TearingCount = 0;
	SetAttractedCount(0, /*bBroadcast=*/false);
	bEnabled = Data.bEnabled;
	bBrokenCached = IsBroken();
	RefreshVisual();
}

void ALDScarecrow::ScanOnce()
{
	// 首拍扫描即武装音效：此后破损翻转都是真实撕烂/修理；
	// 生成/读档的初始 SyncDurability 在首拍前完成、不播
	bAudioPrimed = true;
	bNight = ResolveIsNight();

	// 停用/破损：整拍跳过感染者扫描省电，计数清零
	// （破损翻转在耐久变化入口已广播，这里只清计数）
	if (!IsFunctioning())
	{
		TearingCount = 0;
		SetAttractedCount(0, /*bBroadcast=*/true);
		RefreshVisual();
		return;
	}

	// 半径扫描：只认 ALDInfectedCharacter（含 Boss 子类），
	// 玩家/NPC/动物天然不在此类内不误引。1Hz + 距离平方
	// 裁剪（不开方），候选数以刷怪上限计，手机可承受。
	// 引怪口径同噪音诱饵：存活 + 未隐藏（池中待命体跳过）
	// + 控制器 State==Patrol 才调现成 AttractToLocation
	// 刷新吸引；追击/攻击玩家中的不打断（控制器 Tick 内
	// 玩家感知优先，见头文件类注释）。
	const FVector Center = GetActorLocation();
	const float Radius = GetEffectiveAttractRadius();
	const float RadiusSq = Radius * Radius;
	const float TearRangeSq = TearRange * TearRange;
	int32 FoundAttracted = 0;
	int32 FoundTearing = 0;
	UGameplayStatics::GetAllActorsOfClass(this,
		ALDInfectedCharacter::StaticClass(), ScratchInfected);
	for (AActor* Candidate : ScratchInfected)
	{
		if (!Candidate || Candidate->IsHidden())
		{
			continue; // 池中隐藏的跳过（同噪音诱饵口径）
		}
		ALDInfectedCharacter* Infected = Cast<ALDInfectedCharacter>(Candidate);
		if (!Infected || !Infected->Survival
			|| !Infected->Survival->IsAlive())
		{
			continue; // 尸体/对象池回收待命体不引
		}
		const float DistSq = FVector::DistSquared2D(
			Infected->GetActorLocation(), Center);
		if (DistSq > RadiusSq)
		{
			continue;
		}
		ALDInfectedAIController* AI =
			Cast<ALDInfectedAIController>(Infected->GetController());
		if (!AI || AI->State != ELDInfectedState::Patrol)
		{
			continue; // 追击/攻击玩家中的不打断（噪音诱饵同口径）
		}
		AI->AttractToLocation(Center,
			FMath::Max(AttractDurationSeconds, 0.1f));
		++FoundAttracted;
		if (DistSq <= TearRangeSq)
		{
			++FoundTearing; // 已走到假人边撕扯（见头文件 AI 真实情况）
		}
	}
	TearingCount = FoundTearing;
	SetAttractedCount(FoundAttracted, /*bBroadcast=*/true);

	// 撕扯承伤自结算：按撕扯只数折算、总量节流封顶。
	// 扫描间隔被钳制为 >=1s，按一拍=一秒折算（间隔调大时
	// 每拍伤害不放大，相当于撕得更慢，偏向玩家一侧）。
	if (bSelfApplyTearingDamage && FoundTearing > 0)
	{
		ApplyDamageThrottled(
			FoundTearing * FMath::Max(TearingDamagePerAttackerPerSecond, 0.f));
	}
	// 撕扯声：伤害结算后仍生效才播（本拍刚撕烂的只播撕烂
	// 声、不与撕扯声叠；外部 AI 承伤模式 bSelfApply=false
	// 时撕扯计数照常统计，撕扯声同样成立）。节流在
	// MaybePlayTearingSound（单座间隔）+管理器（全局键）。
	if (IsFunctioning() && FoundTearing > 0)
	{
		MaybePlayTearingSound(FoundTearing);
	}
	RefreshVisual();
}

void ALDScarecrow::MaybePlayTearingSound(int32 InTearingCount)
{
	const UWorld* World = GetWorld();
	if (!World || InTearingCount <= 0)
	{
		return;
	}
	const double Now = World->GetTimeSeconds();
	if (Now - LastTearingSoundTimeSeconds
		< static_cast<double>(FMath::Max(TearingSoundIntervalSeconds, 0.5f)))
	{
		return; // 单座节流未到（首撕 Last 为负大值立即播）
	}
	// 先记账再播：超距被裁剪/全局节流被吞/资产未配静默时
	// 都等满下一间隔再试，不每拍重试刷管理器；多座同撕时
	// 被全局键吞掉的那座同样等自己下一间隔，天然错峰。
	LastTearingSoundTimeSeconds = Now;
	if (ULDAudioManager* Audio = ULDAudioManager::Get(this))
	{
		// 定位假人躯干高度（破布衣处，撕扯发生点）；40m
		// 裁剪+平方衰减+全局 0.9s 节流在管理器 Scarecrow 类别
		Audio->PlayScarecrowTearing(
			GetActorLocation() + FVector(0.f, 0.f, 128.f), InTearingCount);
	}
}

bool ALDScarecrow::ResolveIsNight()
{
	if (ALDDayNightCycle* DayNight = CachedDayNight.Get())
	{
		return DayNight->IsNight();
	}
	if (DayNightRetryCountdown > 0)
	{
		--DayNightRetryCountdown;
		return bAssumeNightWhenNoDayNight;
	}
	TArray<AActor*> DayNightActors;
	UGameplayStatics::GetAllActorsOfClass(this,
		ALDDayNightCycle::StaticClass(), DayNightActors);
	if (DayNightActors.Num() > 0)
	{
		CachedDayNight = Cast<ALDDayNightCycle>(DayNightActors[0]);
		if (CachedDayNight.IsValid())
		{
			return CachedDayNight->IsNight();
		}
	}
	// 关卡无昼夜系统：隔 10 拍（约 10 秒）才重试查找，
	// 防每拍全图扫一遍找不存在的 Actor
	DayNightRetryCountdown = 10;
	return bAssumeNightWhenNoDayNight;
}

void ALDScarecrow::RefreshBrokenState(bool bBroadcast)
{
	const bool bNowBroken = IsBroken();
	if (bNowBroken == bBrokenCached)
	{
		return;
	}
	bBrokenCached = bNowBroken;
	if (bNowBroken)
	{
		// 失效立即清计数（不等下一拍）；已发出的吸引计时
		// 不撤销，怪在假人边停留数秒后自然散开
		TearingCount = 0;
		SetAttractedCount(0, bBroadcast);
	}
	if (bBroadcast)
	{
		OnBrokenChanged.Broadcast(this, bNowBroken);
		// 撕烂/修好声与 Toast 同翻转事件：只在音效武装后播
		// （生成/读档初始 SyncDurability 翻转未武装、静默，
		// 见 bAudioPrimed 注释）；修理走 RepairByAmount 与
		// 建造通用修理走 SyncDurability 两路翻转都在此汇合，
		// 一处覆盖不双播（翻转本身只发生一次）。定位假人
		// 躯干高度同撕扯声；资产未配管理器静默。
		if (bAudioPrimed)
		{
			// 翻转后下次撕扯重新立即播（修好后怪再围上来
			// 第一声不被旧节流时刻吞掉）
			LastTearingSoundTimeSeconds = -1000.0;
			if (ULDAudioManager* Audio = ULDAudioManager::Get(this))
			{
				const FVector SoundLocation =
					GetActorLocation() + FVector(0.f, 0.f, 128.f);
				if (bNowBroken)
				{
					Audio->PlayScarecrowTornDown(SoundLocation, ScarecrowId);
				}
				else
				{
					Audio->PlayScarecrowRepaired(SoundLocation, ScarecrowId);
				}
			}
		}
	}
}

float ALDScarecrow::ApplyDamageThrottled(float Amount)
{
	if (Amount <= 0.f || Health <= 0.f)
	{
		return 0.f;
	}
	// 固定 1 秒窗口节流：窗口内总量封顶
	// MaxTearingDamagePerSecond（自结算 1Hz 每拍一笔、
	// 外部 AI 高频调用多笔，共用同一窗口防叠算拆光）
	const double Now = GetWorld() ? GetWorld()->GetTimeSeconds() : 0.0;
	if (DamageWindowStartTime < 0.0 || Now - DamageWindowStartTime >= 1.0)
	{
		DamageWindowStartTime = Now;
		DamageAppliedInWindow = 0.f;
	}
	const float WindowRemaining = FMath::Max(
		MaxTearingDamagePerSecond - DamageAppliedInWindow, 0.f);
	const float Applied = FMath::Min3(Amount, WindowRemaining, Health);
	if (Applied <= 0.f)
	{
		return 0.f;
	}
	Health -= Applied;
	DamageAppliedInWindow += Applied;
	// 跌破破损线立即失效翻转（广播+清计数），不等下一拍；
	// 本笔伤害已结算完，不因翻转回滚
	RefreshBrokenState(/*bBroadcast=*/true);
	RefreshVisual();
	return Applied;
}

void ALDScarecrow::SetAttractedCount(int32 NewCount, bool bBroadcast)
{
	if (AttractedCount == NewCount)
	{
		return;
	}
	AttractedCount = NewCount;
	if (bBroadcast)
	{
		OnAttractedCountChanged.Broadcast(this, AttractedCount);
	}
}

void ALDScarecrow::EnsureVisuals()
{
	UStaticMesh* Cube = LoadObject<UStaticMesh>(
		nullptr, TEXT("/Engine/BasicShapes/Cube.Cube"));
	UStaticMesh* Cylinder = LoadObject<UStaticMesh>(
		nullptr, TEXT("/Engine/BasicShapes/Cylinder.Cylinder"));
	int32 AssemblyIndex = 0;
	for (const FScarecrowPartDef& Def : GetPartDefs())
	{
		UStaticMeshComponent* Comp = nullptr;
		UMaterialInstanceDynamic** TintSlot = nullptr;
		if (FCString::Strcmp(Def.Name, TEXT("Pole")) == 0)
		{
			Comp = Mesh;
			TintSlot = &PoleTintMaterial;
		}
		else if (FCString::Strcmp(Def.Name, TEXT("HatBrim")) == 0)
		{
			Comp = HatBrimMesh;
			TintSlot = &HatBrimTintMaterial;
		}
		else if (FCString::Strcmp(Def.Name, TEXT("Head")) == 0)
		{
			Comp = HeadMesh;
			TintSlot = &HeadTintMaterial;
		}
		else if (FCString::Strcmp(Def.Name, TEXT("Shirt")) == 0)
		{
			Comp = ShirtMesh;
			TintSlot = &ShirtTintMaterial;
		}
		else if (AssemblyParts.IsValidIndex(AssemblyIndex))
		{
			Comp = AssemblyParts[AssemblyIndex];
			TintSlot = &AssemblyTints[AssemblyIndex];
			++AssemblyIndex;
		}
		// 蓝图已指定网格时不覆盖（正式模型接管，同瞭望塔口径）
		if (!Comp || Comp->GetStaticMesh())
		{
			continue;
		}
		UStaticMesh* Shape = Def.bCylinder ? Cylinder : Cube;
		if (!Shape)
		{
			continue; // 引擎基础形加载失败静默，逻辑不受影响
		}
		Comp->SetStaticMesh(Shape);
		Comp->SetRelativeLocation(Def.Location);
		Comp->SetRelativeRotation(Def.Rotation);
		Comp->SetRelativeScale3D(Def.SizeCm / 100.f);
		if (TintSlot)
		{
			ApplyPlaceholderTint(*TintSlot, Comp, PartColor(Def.Color));
		}
	}
	// 拼装刚落地：强制下一次 RefreshVisual 真刷状态色/倾斜
	// （防 BeginPlay 前的开关/耐久调用已把状态码写上、
	// 衣色却还停在部件表兜底色，同瞭望塔口径）
	AppliedVisualState = -1;
}

void ALDScarecrow::RefreshVisual()
{
	// 状态元组编码：只在翻转时写材质/旋转（1Hz 扫描不重复刷）
	const int32 StateCode = (IsBroken() ? 1 : 0) | (bEnabled ? 2 : 0);
	if (StateCode == AppliedVisualState)
	{
		return;
	}
	AppliedVisualState = StateCode;

	const bool bBrokenNow = IsBroken();
	FLinearColor Shirt = ShirtColor();
	if (bBrokenNow)
	{
		Shirt = ShirtBrokenColor();
	}
	else if (!bEnabled)
	{
		Shirt = ShirtDisabledColor();
	}
	ApplyPlaceholderTint(ShirtTintMaterial, ShirtMesh, Shirt);

	// 破损姿态：草帽倾斜耷拉、头低头歪向一侧；完好/停用
	// 恢复端正（停用只是收起引怪，假人本身没坏）。只动
	// 专用件的相对旋转，不碰部件表其余件。蓝图换了正式
	// 网格时此倾斜同样作用于帽/头组件，幅度小不穿帮。
	if (HatBrimMesh)
	{
		HatBrimMesh->SetRelativeRotation(bBrokenNow
			? FRotator(0.f, 0.f, 24.f) : FRotator::ZeroRotator);
	}
	if (HeadMesh)
	{
		HeadMesh->SetRelativeRotation(bBrokenNow
			? FRotator(14.f, 0.f, 18.f) : FRotator::ZeroRotator);
	}
}

void ALDScarecrow::ApplyPlaceholderTint(UMaterialInstanceDynamic*& Mid,
	UStaticMeshComponent* MeshComp, const FLinearColor& Color)
{
	if (!MeshComp)
	{
		return;
	}
	if (!Mid)
	{
		Mid = MeshComp->CreateDynamicMaterialInstance(0);
	}
	if (Mid)
	{
		Mid->SetVectorParameterValue(TEXT("Color"), Color);
		Mid->SetVectorParameterValue(TEXT("BaseColor"), Color);
		Mid->SetVectorParameterValue(TEXT("Tint"), Color);
	}
}

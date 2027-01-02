#include "Systems/LDAchievementComponent.h"
#include "GameFramework/Actor.h"
#include "Systems/LDSaveSubsystem.h"
#include "Systems/LDStoryComponent.h" // 碎片进度校准读同体剧情组件
#include "Systems/LDCampProsperityComponent.h" // 繁荣庄园：绑升级委托+读历史最高等级

// 成就系统实现。手机口径：无 Tick、无定时器，纯事件驱动；解锁只
// 广播委托走 Toast 接口预留，不弹窗。未编译验证（本机无 UE5 工具
// 链），按 UE5.5 API 编写。

namespace
{
// 累计计数键（存档 ProgressCounters 的键，与成就 Id 解耦）。
const FName CounterKill(TEXT("Kill"));
const FName CounterBuild(TEXT("Build"));
const FName CounterCraft(TEXT("Craft"));
const FName CounterGather(TEXT("Gather"));
const FName CounterFragment(TEXT("Fragment"));

// 成就 Id（定义表与 Notify 判定共用，勿改名：已解锁集合按 Id 存档）。
const FName AchFirstKill(TEXT("ACH_FirstKill"));
const FName AchKill50(TEXT("ACH_Kill50"));
const FName AchZoneCleared(TEXT("ACH_ZoneCleared"));
const FName AchFirstNight(TEXT("ACH_FirstNight"));
const FName AchBigFish(TEXT("ACH_BigFish"));
const FName AchFirstHarvest(TEXT("ACH_FirstHarvest"));
const FName AchBuild10(TEXT("ACH_Build10"));
const FName AchInfectionCured(TEXT("ACH_InfectionCured"));
const FName AchFullArmor(TEXT("ACH_FullArmor"));
const FName AchCraft25(TEXT("ACH_Craft25"));
const FName AchGather100(TEXT("ACH_Gather100"));
const FName AchFragment10(TEXT("ACH_Fragment10"));
const FName AchCompanionDog(TEXT("ACH_CompanionDog"));
const FName AchProsperityManor(TEXT("ACH_ProsperityManor"));
const FName AchFirstSleep(TEXT("ACH_FirstSleep"));
const FName AchAirdropLooted(TEXT("ACH_AirdropLooted"));
// 「繁荣庄园」解锁阈值：繁荣度 4 级（等级名正名「繁荣庄园」，
// 360 分；选 4 不选 5 的理由见头文件 NotifyProsperityLevelReached）。
constexpr int32 ProsperityManorLevel = 4;

FLDAchievementDef MakeDef(FName Id, const TCHAR* Title, const TCHAR* Description,
	int32 TargetCount, const TCHAR* Category)
{
	FLDAchievementDef Def;
	Def.Id = Id;
	Def.Title = FText::FromString(Title);
	Def.Description = FText::FromString(Description);
	Def.TargetCount = TargetCount;
	Def.Category = FText::FromString(Category);
	return Def;
}
} // namespace

ULDAchievementComponent::ULDAchievementComponent()
{
	// 纯事件驱动，永不 Tick（手机省电，默认均衡档零负载）。
	PrimaryComponentTick.bCanEverTick = false;
}

void ULDAchievementComponent::BeginPlay()
{
	Super::BeginPlay();
	// 自绑同体繁荣度升级委托（「繁荣庄园」真实事件源）：
	// 两组件同在主角构造里创建，此刻必已存在；AddUnique 防
	// 组件重注册时重复绑。同体无繁荣度组件则不绑。
	if (AActor* Owner = GetOwner())
	{
		if (ULDCampProsperityComponent* Prosperity =
				Owner->FindComponentByClass<ULDCampProsperityComponent>())
		{
			Prosperity->OnProsperityLevelUp.AddUniqueDynamic(
				this, &ULDAchievementComponent::HandleProsperityLevelUp);
		}
	}
}

void ULDAchievementComponent::HandleProsperityLevelUp(
	int32 NewLevel, FText /*LevelName*/, bool /*bFirstTime*/)
{
	NotifyProsperityLevelReached(NewLevel);
}

const TMap<FName, FLDAchievementDef>& ULDAchievementComponent::DefaultDefs()
{
	// 16 个成就，阈值为骨架值待真机手玩调；每个都对应头文件里标注
	// 的真实事件源，无事件源的不编。
	static const TMap<FName, FLDAchievementDef> Defs = []
	{
		TMap<FName, FLDAchievementDef> Map;
		Map.Add(AchFirstKill, MakeDef(AchFirstKill, TEXT("首杀"),
			TEXT("击杀第一只感染者"), 1, TEXT("战斗")));
		Map.Add(AchKill50, MakeDef(AchKill50, TEXT("清剿者"),
			TEXT("累计击杀 50 只感染者"), 50, TEXT("战斗")));
		Map.Add(AchZoneCleared, MakeDef(AchZoneCleared, TEXT("收复一区"),
			TEXT("清剿任意一个区域的感染者据点"), 1, TEXT("探索")));
		Map.Add(AchFirstNight, MakeDef(AchFirstNight, TEXT("活过第一夜"),
			TEXT("熬过一次夜袭，活到黎明"), 1, TEXT("生存")));
		Map.Add(AchBigFish, MakeDef(AchBigFish, TEXT("河湾大鱼"),
			TEXT("在钓点钓到一条大鱼"), 1, TEXT("生存")));
		Map.Add(AchFirstHarvest, MakeDef(AchFirstHarvest, TEXT("第一茬收成"),
			TEXT("收获一次自己种下的作物"), 1, TEXT("营地")));
		Map.Add(AchBuild10, MakeDef(AchBuild10, TEXT("筑墙人"),
			TEXT("累计建造 10 件构件"), 10, TEXT("营地")));
		Map.Add(AchInfectionCured, MakeDef(AchInfectionCured, TEXT("脱离感染"),
			TEXT("感染发作后恢复到无症状"), 1, TEXT("生存")));
		Map.Add(AchFullArmor, MakeDef(AchFullArmor, TEXT("全副武装"),
			TEXT("同时穿戴头、身、腿三件护甲"), 1, TEXT("战斗")));
		Map.Add(AchCraft25, MakeDef(AchCraft25, TEXT("手艺人"),
			TEXT("累计制作 25 件物品"), 25, TEXT("营地")));
		Map.Add(AchGather100, MakeDef(AchGather100, TEXT("搜刮者"),
			TEXT("累计采集 100 个物资"), 100, TEXT("探索")));
		Map.Add(AchFragment10, MakeDef(AchFragment10, TEXT("长夜残页"),
			TEXT("收集 10 件环境叙事碎片"), 10, TEXT("探索")));
		// 分类归「营地」：犬是营地预置受伤犬、收服发生在营地，
		// 复用既有四分类，成就列表分组顺序与计数（动态统计
		// 定义表总数）自动涵盖，不新增单条目分类。
		Map.Add(AchCompanionDog, MakeDef(AchCompanionDog, TEXT("长夜有伴"),
			TEXT("喂食收服营地里受伤的伙伴犬"), 1, TEXT("营地")));
		// 分类归「营地」（与长夜有伴同理复用既有四分类）；
		// 一次性成就 TargetCount=1，GetProgress 未解锁 0/
		// 已解锁 1 自动成立，不新增进度计数键。
		Map.Add(AchProsperityManor, MakeDef(AchProsperityManor, TEXT("繁荣庄园"),
			TEXT("营地繁荣度达到 4 级"), 1, TEXT("营地")));
		// 分类归「生存」：睡眠是生存恢复手段（同活过第一夜）；
		// 一次性成就 TargetCount=1，不新增进度计数键。
		Map.Add(AchFirstSleep, MakeDef(AchFirstSleep, TEXT("长夜好眠"),
			TEXT("第一次在床铺上睡到黎明"), 1, TEXT("生存")));
		// 分类归「探索」：空投在野外环带投放、要赶路搜刮
		// （同收复一区/搜刮者）；一次性成就 TargetCount=1，
		// 不新增进度计数键。事件源 ALDAirdropEvent::
		// OnLootEmptied（搜空才广播，见头文件 Notify 注释）。
		Map.Add(AchAirdropLooted, MakeDef(AchAirdropLooted, TEXT("天降补给"),
			TEXT("首次把一箱空投补给搜刮一空"), 1, TEXT("探索")));
		return Map;
	}();
	return Defs;
}

const FLDAchievementDef* ULDAchievementComponent::FindDef(FName AchievementId) const
{
	return DefaultDefs().Find(AchievementId);
}

TArray<FName> ULDAchievementComponent::GetAllAchievementIds() const
{
	TArray<FName> Ids;
	DefaultDefs().GetKeys(Ids);
	return Ids;
}

int32 ULDAchievementComponent::GetProgress(FName AchievementId) const
{
	const FLDAchievementDef* Def = FindDef(AchievementId);
	if (!Def)
	{
		return 0;
	}
	if (IsUnlocked(AchievementId))
	{
		return Def->TargetCount;
	}
	// 累计型读对应计数；一次性成就未解锁即 0。
	if (AchievementId == AchKill50)
	{
		return FMath::Min(ProgressCounters.FindRef(CounterKill), Def->TargetCount);
	}
	if (AchievementId == AchBuild10)
	{
		return FMath::Min(ProgressCounters.FindRef(CounterBuild), Def->TargetCount);
	}
	if (AchievementId == AchCraft25)
	{
		return FMath::Min(ProgressCounters.FindRef(CounterCraft), Def->TargetCount);
	}
	if (AchievementId == AchGather100)
	{
		return FMath::Min(ProgressCounters.FindRef(CounterGather), Def->TargetCount);
	}
	if (AchievementId == AchFragment10)
	{
		// 碎片计数由 NotifyFragmentCollected 镜像落盘、读档时
		// SyncFragmentProgressFromStory 从剧情总数校准，见头文件。
		return FMath::Min(ProgressCounters.FindRef(CounterFragment), Def->TargetCount);
	}
	return 0;
}

bool ULDAchievementComponent::TryUnlock(FName AchievementId)
{
	const FLDAchievementDef* Def = FindDef(AchievementId);
	if (!Def || UnlockedIds.Contains(AchievementId))
	{
		return false; // 未知 Id / 已解锁：防重复，幂等无操作
	}
	// 先落状态再广播：监听方回调里查 IsUnlocked 已是 true，
	// 回调里再调 TryUnlock 同 Id 也不会重入解锁。
	UnlockedIds.Add(AchievementId);
	ULDSaveSubsystem::MarkDirty(GetWorld());
	OnAchievementUnlocked.Broadcast(AchievementId, Def->Title, Def->Description);
	return true;
}

void ULDAchievementComponent::AdvanceCounter(FName CounterId, FName AchievementId, int32 Delta)
{
	if (Delta <= 0)
	{
		return;
	}
	int32& Counter = ProgressCounters.FindOrAdd(CounterId);
	Counter += Delta;
	if (IsUnlocked(AchievementId))
	{
		return; // 计数照涨（供将来新档位），不广播、不重复解锁
	}
	const FLDAchievementDef* Def = FindDef(AchievementId);
	if (!Def)
	{
		return;
	}
	OnAchievementProgressChanged.Broadcast(AchievementId,
		FMath::Min(Counter, Def->TargetCount), Def->TargetCount);
	if (Counter >= Def->TargetCount)
	{
		TryUnlock(AchievementId);
	}
}

// ---- 事件入口 ----

void ULDAchievementComponent::NotifyKilled(FName /*InfectedType*/)
{
	TryUnlock(AchFirstKill);
	AdvanceCounter(CounterKill, AchKill50, 1);
}

void ULDAchievementComponent::NotifyZoneCleared(FName /*ZoneId*/)
{
	TryUnlock(AchZoneCleared);
}

void ULDAchievementComponent::NotifyNightSurvived()
{
	TryUnlock(AchFirstNight);
}

void ULDAchievementComponent::NotifyFishCaught(bool bIsBigFish)
{
	if (bIsBigFish)
	{
		TryUnlock(AchBigFish);
	}
}

void ULDAchievementComponent::NotifyCropHarvested(int32 YieldCount)
{
	if (YieldCount > 0)
	{
		TryUnlock(AchFirstHarvest);
	}
}

void ULDAchievementComponent::NotifyBuilt(FName /*PieceId*/)
{
	AdvanceCounter(CounterBuild, AchBuild10, 1);
}

void ULDAchievementComponent::NotifyInfectionStageChanged(
	ELDInfectionStage OldStage, ELDInfectionStage NewStage)
{
	// 轻度及以上 -> 无症状才算脱离感染；无症状之间的变化不算。
	if (OldStage != ELDInfectionStage::None && NewStage == ELDInfectionStage::None)
	{
		TryUnlock(AchInfectionCured);
	}
}

void ULDAchievementComponent::NotifyArmorEquipped(int32 EquippedCount)
{
	if (EquippedCount >= 3) // 头/身/腿三槽集齐
	{
		TryUnlock(AchFullArmor);
	}
}

void ULDAchievementComponent::NotifyCrafted(FName /*RecipeId*/, int32 Count)
{
	AdvanceCounter(CounterCraft, AchCraft25, Count);
}

void ULDAchievementComponent::NotifyGathered(FName /*ItemId*/, int32 Count)
{
	AdvanceCounter(CounterGather, AchGather100, Count);
}

void ULDAchievementComponent::NotifyFragmentCollected(int32 TotalCollected)
{
	const FLDAchievementDef* Def = FindDef(AchFragment10);
	if (!Def)
	{
		return;
	}
	// 先把权威总数镜像进计数（取最大值防回退、钳非负）：GetProgress
	// 与存档都读它，读档首开面板不再恒 0。已解锁也照记（与
	// AdvanceCounter 同口径，供将来同计数新档位成就/统计）。
	int32& Counter = ProgressCounters.FindOrAdd(CounterFragment);
	Counter = FMath::Max(Counter, FMath::Max(TotalCollected, 0));
	if (IsUnlocked(AchFragment10))
	{
		return;
	}
	OnAchievementProgressChanged.Broadcast(AchFragment10,
		FMath::Min(Counter, Def->TargetCount), Def->TargetCount);
	if (Counter >= Def->TargetCount)
	{
		TryUnlock(AchFragment10);
	}
}

void ULDAchievementComponent::NotifyCompanionDogAdopted()
{
	TryUnlock(AchCompanionDog);
}

void ULDAchievementComponent::NotifyProsperityLevelReached(int32 NewLevel)
{
	if (NewLevel >= ProsperityManorLevel)
	{
		TryUnlock(AchProsperityManor); // 广播 Toast+标脏；已解锁幂等
	}
}

void ULDAchievementComponent::NotifySlept()
{
	TryUnlock(AchFirstSleep); // 幂等：重复睡眠不重复广播
}

void ULDAchievementComponent::NotifyAirdropLooted()
{
	TryUnlock(AchAirdropLooted); // 幂等：重复搜空不重复广播
}

void ULDAchievementComponent::SyncProsperityManor()
{
	// 静默补解锁（不广播、不标脏，理由与调用点见头文件声明
	// 注释）；只认历史最高等级这一落盘真值，当前掉级不撤销。
	const AActor* Owner = GetOwner();
	const ULDCampProsperityComponent* Prosperity = Owner
		? Owner->FindComponentByClass<ULDCampProsperityComponent>() : nullptr;
	if (Prosperity && Prosperity->GetHighestLevel() >= ProsperityManorLevel
		&& FindDef(AchProsperityManor)
		&& !UnlockedIds.Contains(AchProsperityManor))
	{
		UnlockedIds.Add(AchProsperityManor);
	}
}

void ULDAchievementComponent::SyncCompanionDogAdopted(bool bHasCompanionDog)
{
	// 静默补解锁（不广播、不标脏，理由与调用点见头文件声明
	// 注释）；未收服不撤销已解锁，重复调用幂等。
	if (bHasCompanionDog && FindDef(AchCompanionDog)
		&& !UnlockedIds.Contains(AchCompanionDog))
	{
		UnlockedIds.Add(AchCompanionDog);
	}
}

void ULDAchievementComponent::SyncFragmentProgressFromStory()
{
	const AActor* Owner = GetOwner();
	const ULDStoryComponent* Story = Owner
		? Owner->FindComponentByClass<ULDStoryComponent>() : nullptr;
	if (!Story)
	{
		return; // 同体无剧情组件（测试/独立挂载）保持现有计数
	}
	// 与已有计数取最大值防回退：剧情总数是权威值，但计数可能来自
	// 更晚的 Notify/更新的存档，校准只许涨不许跌。
	int32& Counter = ProgressCounters.FindOrAdd(CounterFragment);
	Counter = FMath::Max(Counter,
		FMath::Max(Story->GetCollectedFragmentCount(), 0));
	// 达标未解锁静默补解锁：不走 TryUnlock（不广播 Toast、不标脏，
	// 口径见头文件声明注释）；直接入集合，下次存档 ExportState 落盘。
	const FLDAchievementDef* Def = FindDef(AchFragment10);
	if (Def && Counter >= Def->TargetCount && !UnlockedIds.Contains(AchFragment10))
	{
		UnlockedIds.Add(AchFragment10);
	}
}

// ---- 存档收集/恢复 ----

FLDAchievementSaveData ULDAchievementComponent::ExportState() const
{
	FLDAchievementSaveData Data;
	Data.UnlockedIds = UnlockedIds;
	Data.ProgressCounters = ProgressCounters;
	Data.SaveVersion = 1;
	return Data;
}

void ULDAchievementComponent::ImportState(const FLDAchievementSaveData& Data)
{
	UnlockedIds.Reset();
	for (const FName& Id : Data.UnlockedIds)
	{
		// 只认定义表内 Id 并去重：旧版本下线成就/坏档条目丢弃不崩。
		if (FindDef(Id) && !UnlockedIds.Contains(Id))
		{
			UnlockedIds.Add(Id);
		}
	}
	ProgressCounters.Reset();
	for (const TPair<FName, int32>& Pair : Data.ProgressCounters)
	{
		if (!Pair.Key.IsNone() && Pair.Value > 0)
		{
			ProgressCounters.Add(Pair.Key, Pair.Value);
		}
	}
	// 碎片进度校准：恢复顺序里剧情组件先于成就恢复（见
	// ULDSaveSubsystem::ApplyLoadedState），此时同体剧情数据已是
	// 读档真值；旧档无 Fragment 计数键靠这一步补齐，取最大值
	// 防回退。面板打开时还会再校准一次兜底（成就列表 RefreshAll）。
	SyncFragmentProgressFromStory();
	// 不广播、不标脏：读档不重播 Toast（与感染/装备组件同口径）。
}

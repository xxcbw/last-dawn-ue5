#include "Systems/LDCodexComponent.h"
#include "GameFramework/Actor.h"
#include "Engine/World.h"
#include "Systems/LDInventoryComponent.h" // ImportState 对账查背包持有（物品真补发保留判据）
#include "Systems/LDSaveSubsystem.h"

// 图鉴/收集日志实现。手机口径：无 Tick、无轮询，纯事件驱动；
// 仅解锁待播期间一个一次性合并定时器。解锁播报走 Toast 接口
// 预留，不弹窗。未编译验证（本机无 UE5 工具链），按 UE5.5
// API 编写。播报时机与读档补发对账口径见头文件。

namespace
{
// 解锁播报合并延迟（秒）：同帧连环解锁（奖励/溢出补发多件入包）
// 合并成一批；制作完成状态行先出、图鉴 Toast 稍后到不同帧叠
// 弹；读档同步恢复（ApplyLoadedState 整段同调用栈）在此延迟内
// 完成 ImportState 对账，误弹在播出前被取消。世界暂停（暂停/
// 死亡界面）时定时器冻结，恢复后才播。
constexpr float AnnouncementCoalesceDelaySeconds = 0.8f;
FLDCodexEntryDef MakeDef(const TCHAR* Id, ELDCodexCategory Category,
	const TCHAR* SourceId, const TCHAR* Title, const TCHAR* Description,
	int32 SortOrder)
{
	FLDCodexEntryDef Def;
	Def.Id = FName(Id);
	Def.Category = Category;
	Def.SourceId = FName(SourceId);
	Def.Title = FText::FromString(Title);
	Def.Description = FText::FromString(Description);
	Def.SortOrder = SortOrder;
	return Def;
}
} // namespace

ULDCodexComponent::ULDCodexComponent()
{
	// 纯事件驱动，永不 Tick（手机省电，默认均衡档零负载）。
	PrimaryComponentTick.bCanEverTick = false;
}

const TMap<FName, FLDCodexEntryDef>& ULDCodexComponent::DefaultDefs()
{
	// 28 条：感染者 6 / 动物 6 / 物品 8 / 地点 8。名称与 SourceId
	// 全部对齐现有内容（见头文件来源说明），描述一句话、末世灰黄
	// 口径，不写数值（数值以各系统档案为准，图鉴不做第二数据源）。
	static const TMap<FName, FLDCodexEntryDef> Defs = []
	{
		TMap<FName, FLDCodexEntryDef> Map;
		auto Add = [&Map](const FLDCodexEntryDef& Def) { Map.Add(Def.Id, Def); };

		// ---- 感染者（ELDInfectedSpecies 五种 + 首领级）----
		Add(MakeDef(TEXT("CODEX_Infected_Common"), ELDCodexCategory::Infected,
			TEXT("Common"), TEXT("普通感染者"),
			TEXT("长夜里最常见的身影，单只不难对付，成群时靠数量压人。"), 0));
		Add(MakeDef(TEXT("CODEX_Infected_Runner"), ELDCodexCategory::Infected,
			TEXT("Runner"), TEXT("疾跑者"),
			TEXT("四肢着地疾奔，中距会扑击，听见动静先拉开距离。"), 1));
		Add(MakeDef(TEXT("CODEX_Infected_Tank"), ELDCodexCategory::Infected,
			TEXT("Tank"), TEXT("坦克"),
			TEXT("巨躯难硬直，会冲锋撞击与近身地面重击，绕侧打。"), 2));
		Add(MakeDef(TEXT("CODEX_Infected_Spitter"), ELDCodexCategory::Infected,
			TEXT("Spitter"), TEXT("喷吐者"),
			TEXT("保持距离喷吐毒液，毒液带持续伤害与溅射，别站定。"), 3));
		Add(MakeDef(TEXT("CODEX_Infected_NightStalker"), ELDCodexCategory::Infected,
			TEXT("NightStalker"), TEXT("夜行者"),
			TEXT("白天迟缓，入夜攻速与伤害大涨，夜袭时优先点掉。"), 4));
		Add(MakeDef(TEXT("CODEX_Infected_Boss"), ELDCodexCategory::Infected,
			TEXT("Boss"), TEXT("首领级感染者"),
			TEXT("区域首领，会冲锋、重击、召唤与毒液弹幕，看前摇躲。"), 5));

		// ---- 动物（ELDWildlifeSpecies 五种 + 伙伴犬）----
		Add(MakeDef(TEXT("CODEX_Animal_Rabbit"), ELDCodexCategory::Animal,
			TEXT("Rabbit"), TEXT("野兔"),
			TEXT("还没被感染的小家伙，受惊就跑，产出不多但好抓。"), 0));
		Add(MakeDef(TEXT("CODEX_Animal_Chicken"), ELDCodexCategory::Animal,
			TEXT("Chicken"), TEXT("野鸡"),
			TEXT("灰杉林与河滩边常见，羽毛是做箭矢的好材料。"), 1));
		Add(MakeDef(TEXT("CODEX_Animal_Deer"), ELDCodexCategory::Animal,
			TEXT("Deer"), TEXT("鹿"),
			TEXT("最警觉也跑得最快，弓箭狩猎要预判提前量。"), 2));
		Add(MakeDef(TEXT("CODEX_Animal_Goat"), ELDCodexCategory::Animal,
			TEXT("Goat"), TEXT("山羊"),
			TEXT("在废墟与坡地吃草，兽皮与生肉的稳定来源。"), 3));
		Add(MakeDef(TEXT("CODEX_Animal_Boar"), ELDCodexCategory::Animal,
			TEXT("Boar"), TEXT("野猪"),
			TEXT("唯一受惊会冲撞反击的猎物，皮厚，近战硬打吃亏。"), 4));
		Add(MakeDef(TEXT("CODEX_Animal_CompanionDog"), ELDCodexCategory::Animal,
			TEXT("CompanionDog"), TEXT("伙伴犬"),
			TEXT("营地里受伤的犬，喂食收服后陪你走过长夜。"), 5));

		// ---- 物品（SourceId 为 LDItemTypes 内置默认表真实 Id）----
		Add(MakeDef(TEXT("CODEX_Item_Wood"), ELDCodexCategory::Item,
			TEXT("Wood"), TEXT("木材"),
			TEXT("建造与篝火的基础材料，枯林与废墟里到处都是。"), 0));
		Add(MakeDef(TEXT("CODEX_Item_Herb"), ELDCodexCategory::Item,
			TEXT("Herb"), TEXT("草药"),
			TEXT("做绷带与草药茶的原料，灰杉林里最常见。"), 1));
		Add(MakeDef(TEXT("CODEX_Item_Bandage"), ELDCodexCategory::Item,
			TEXT("Bandage"), TEXT("绷带"),
			TEXT("止血回血的常备品，出营地前先数一遍数量。"), 2));
		Add(MakeDef(TEXT("CODEX_Item_AntiInfectionSerum"), ELDCodexCategory::Item,
			TEXT("AntiInfectionSerum"), TEXT("抗感染药剂"),
			TEXT("压制感染的救命药，静默医院里才找得到。"), 3));
		Add(MakeDef(TEXT("CODEX_Item_StoneAxe"), ELDCodexCategory::Item,
			TEXT("StoneAxe"), TEXT("石斧"),
			TEXT("第一件像样的工具，砍树打架都靠它起步。"), 4));
		Add(MakeDef(TEXT("CODEX_Item_RawMeat"), ELDCodexCategory::Item,
			TEXT("RawMeat"), TEXT("生肉"),
			TEXT("狩猎产出，烤熟再吃，生吃只顶一时饥饿。"), 5));
		Add(MakeDef(TEXT("CODEX_Item_GasCan"), ELDCodexCategory::Item,
			TEXT("GasCan"), TEXT("汽油桶"),
			TEXT("装满汽油的锈铁桶，摩托的命，沉陷街区车辆阵里找。"), 6));
		Add(MakeDef(TEXT("CODEX_Item_OldCoin"), ELDCodexCategory::Item,
			TEXT("OldCoin"), TEXT("旧世币"),
			TEXT("旧世界的硬币，游商只认这个。"), 7));

		// ---- 地点（Docs/Story.md §2 八大区域）----
		Add(MakeDef(TEXT("CODEX_Location_ZoneCamp"), ELDCodexCategory::Location,
			TEXT("ZONE_CAMP"), TEXT("晨光营地"),
			TEXT("醒来的地方，篝火彻夜不熄，残塔是回家的方向。"), 0));
		Add(MakeDef(TEXT("CODEX_Location_ZoneRuin"), ELDCodexCategory::Location,
			TEXT("ZONE_RUIN"), TEXT("沉陷街区"),
			TEXT("旧城市边缘，采集、战斗与第一次夜袭的第一课。"), 1));
		Add(MakeDef(TEXT("CODEX_Location_ZoneForest"), ELDCodexCategory::Location,
			TEXT("ZONE_FOREST"), TEXT("灰杉林"),
			TEXT("枯林与孢子雾最浓处，木材草药来源，疾跑者首现。"), 2));
		Add(MakeDef(TEXT("CODEX_Location_ZoneRiver"), ELDCodexCategory::Location,
			TEXT("ZONE_RIVER"), TEXT("浊水河滩"),
			TEXT("搁浅货船与净水站废墟，营地的水源命脉。"), 3));
		Add(MakeDef(TEXT("CODEX_Location_ZoneFactory"), ELDCodexCategory::Location,
			TEXT("ZONE_FACTORY"), TEXT("熔炉工业区"),
			TEXT("旧冶炼厂，金属与零件来源，坦克在此首现。"), 4));
		Add(MakeDef(TEXT("CODEX_Location_ZoneHospital"), ELDCodexCategory::Location,
			TEXT("ZONE_HOSPITAL"), TEXT("静默医院"),
			TEXT("孢子研究旧址，抗体线证据与喷吐者都在这里。"), 5));
		Add(MakeDef(TEXT("CODEX_Location_ZoneStation"), ELDCodexCategory::Location,
			TEXT("ZONE_STATION"), TEXT("终点车站"),
			TEXT("旧铁路枢纽，通往外界的唯一通道，站钟停摆。"), 6));
		Add(MakeDef(TEXT("CODEX_Location_ZoneCore"), ELDCodexCategory::Location,
			TEXT("ZONE_CORE"), TEXT("尘幕之心"),
			TEXT("旧气象观测站与孢子母体巢穴，尘霾的源头。"), 7));
		return Map;
	}();
	return Defs;
}

const FLDCodexEntryDef* ULDCodexComponent::FindDef(FName EntryId) const
{
	return DefaultDefs().Find(EntryId);
}

TArray<FName> ULDCodexComponent::GetEntryIdsByCategory(ELDCodexCategory Category) const
{
	TArray<const FLDCodexEntryDef*> Defs;
	for (const TPair<FName, FLDCodexEntryDef>& Pair : DefaultDefs())
	{
		if (Pair.Value.Category == Category)
		{
			Defs.Add(&Pair.Value);
		}
	}
	// 按 SortOrder 稳定排序（定义表为 TMap，原始顺序不保证）。
	Defs.Sort([](const FLDCodexEntryDef& X, const FLDCodexEntryDef& Y)
	{
		return X.SortOrder < Y.SortOrder;
	});
	TArray<FName> Ids;
	Ids.Reserve(Defs.Num());
	for (const FLDCodexEntryDef* Def : Defs)
	{
		Ids.Add(Def->Id);
	}
	return Ids;
}

TArray<FName> ULDCodexComponent::GetAllEntryIds() const
{
	TArray<FName> Ids;
	DefaultDefs().GetKeys(Ids);
	return Ids;
}

int32 ULDCodexComponent::GetUnlockedCountByCategory(ELDCodexCategory Category) const
{
	int32 Count = 0;
	for (const FName& Id : UnlockedIds)
	{
		const FLDCodexEntryDef* Def = FindDef(Id);
		if (Def && Def->Category == Category)
		{
			++Count;
		}
	}
	return Count;
}

int32 ULDCodexComponent::GetTotalCountByCategory(ELDCodexCategory Category) const
{
	int32 Count = 0;
	for (const TPair<FName, FLDCodexEntryDef>& Pair : DefaultDefs())
	{
		if (Pair.Value.Category == Category)
		{
			++Count;
		}
	}
	return Count;
}

bool ULDCodexComponent::UnlockEntry(FName EntryId)
{
	const FLDCodexEntryDef* Def = FindDef(EntryId);
	if (!Def || UnlockedIds.Contains(EntryId))
	{
		return false; // 未知 Id / 已解锁：防重复，幂等无操作、不广播
	}
	// 先落状态、播报进待播队列延迟合并广播（时机与读档对账
	// 口径见头文件）：监听方回调里查 IsUnlocked 已是 true，
	// 回调里再调 UnlockEntry 同 Id 也不会重入解锁。
	UnlockedIds.Add(EntryId);
	ULDSaveSubsystem::MarkDirty(GetWorld());
	FLDPendingCodexAnnouncement Pending;
	Pending.EntryId = EntryId;
	Pending.bUnlockedWhileSuspended = IsUnlockAnnouncementSuspended();
	PendingAnnouncements.Add(Pending);
	ScheduleAnnouncementFlush();
	return true;
}

bool ULDCodexComponent::UnlockBySource(ELDCodexCategory Category, FName SourceId)
{
	if (SourceId.IsNone())
	{
		return false;
	}
	// 28 条量级线性查找零成本；未收录来源静默返回 false，
	// 集成层可对每次采集/入包无脑调用，不必先查表。
	for (const TPair<FName, FLDCodexEntryDef>& Pair : DefaultDefs())
	{
		if (Pair.Value.Category == Category && Pair.Value.SourceId == SourceId)
		{
			return UnlockEntry(Pair.Value.Id);
		}
	}
	return false;
}

void ULDCodexComponent::BeginUnlockAnnouncementSuspension()
{
	++AnnouncementSuspensionCount;
	// 压住已排的合并延迟：挂起期间不播，End 恢复时重排。
	if (UWorld* World = GetWorld())
	{
		World->GetTimerManager().ClearTimer(AnnouncementTimer);
	}
}

void ULDCodexComponent::EndUnlockAnnouncementSuspension()
{
	if (AnnouncementSuspensionCount <= 0)
	{
		return; // 多余 End 无操作，计数不为负
	}
	if (--AnnouncementSuspensionCount > 0)
	{
		return; // 仍有其它挂起方（读档/面板叠加），继续压住
	}
	if (!PendingAnnouncements.IsEmpty())
	{
		// 读档补发保留的解锁其标脏已被 ApplyLoadedState 末尾
		// 清掉，在读档完成后恢复的此处补标，下次自动存落盘；
		// 普通待播解锁本已标脏，重复标脏无害。
		ULDSaveSubsystem::MarkDirty(GetWorld());
	}
	ScheduleAnnouncementFlush();
}

void ULDCodexComponent::ScheduleAnnouncementFlush()
{
	if (IsUnlockAnnouncementSuspended() || PendingAnnouncements.IsEmpty())
	{
		return;
	}
	UWorld* World = GetWorld();
	if (!World)
	{
		FlushPendingAnnouncements(); // 无世界（测试/CDO）：不丢播报
		return;
	}
	FTimerManager& Timers = World->GetTimerManager();
	if (!Timers.IsTimerActive(AnnouncementTimer))
	{
		Timers.SetTimer(AnnouncementTimer, this,
			&ULDCodexComponent::FlushPendingAnnouncements,
			AnnouncementCoalesceDelaySeconds, /*bLoop=*/false);
	}
}

void ULDCodexComponent::FlushPendingAnnouncements()
{
	if (IsUnlockAnnouncementSuspended())
	{
		return;
	}
	if (UWorld* World = GetWorld())
	{
		World->GetTimerManager().ClearTimer(AnnouncementTimer);
	}
	// 逐条先出队再广播：监听方回调里再解锁/挂起/读档都不丢
	// 不重——新解锁追加队尾本轮续播（条目总数有界），回调里
	// Begin 挂起则剩余条目留待 End 后播。
	while (!PendingAnnouncements.IsEmpty()
		&& !IsUnlockAnnouncementSuspended())
	{
		const FLDPendingCodexAnnouncement Pending = PendingAnnouncements[0];
		PendingAnnouncements.RemoveAt(0);
		if (const FLDCodexEntryDef* Def = FindDef(Pending.EntryId))
		{
			OnEntryUnlocked.Broadcast(Pending.EntryId, Def->Category,
				Def->Title, Def->Description);
		}
	}
}

void ULDCodexComponent::EndPlay(const EEndPlayReason::Type EndPlayReason)
{
	if (UWorld* World = GetWorld())
	{
		World->GetTimerManager().ClearTimer(AnnouncementTimer);
	}
	Super::EndPlay(EndPlayReason);
}

void ULDCodexComponent::SyncCompanionDogAdopted(bool bHasCompanionDog)
{
	// 静默补解锁（不广播、不标脏，理由与调用点见头文件声明
	// 注释）；未收服不撤销已解锁，重复调用幂等。
	if (!bHasCompanionDog)
	{
		return;
	}
	for (const TPair<FName, FLDCodexEntryDef>& Pair : DefaultDefs())
	{
		if (Pair.Value.Category == ELDCodexCategory::Animal
			&& Pair.Value.SourceId == FName(TEXT("CompanionDog")))
		{
			if (!UnlockedIds.Contains(Pair.Value.Id))
			{
				UnlockedIds.Add(Pair.Value.Id);
			}
			return;
		}
	}
}

// ---- 存档收集/恢复 ----

FLDCodexSaveData ULDCodexComponent::ExportState() const
{
	FLDCodexSaveData Data;
	Data.UnlockedIds = UnlockedIds;
	Data.SaveVersion = 1;
	return Data;
}

void ULDCodexComponent::ImportState(const FLDCodexSaveData& Data)
{
	TArray<FName> SavedIds;
	for (const FName& Id : Data.UnlockedIds)
	{
		// 只认定义表内 Id 并去重：旧版本下线条目/坏档条目丢弃不崩。
		if (FindDef(Id) && !SavedIds.Contains(Id))
		{
			SavedIds.Add(Id);
		}
	}
	UnlockedIds = SavedIds;
	// 待播队列对账（顺序背景见头文件）：读档时制作补发/旧档
	// 背包导入的 AddItem 先于本函数触发 UnlockEntry，待播里
	// 混有三类——已在存档内（误报首次解锁，取消播报）、真
	// 补发新解锁（保留并延后播报）、读档前刚解锁又回档（随
	// 存档回滚丢弃，不跨档泄漏）。
	TArray<FLDPendingCodexAnnouncement> KeptPending;
	ULDInventoryComponent* Inventory = nullptr;
	bool bInventoryLookedUp = false;
	bool bPreservedAny = false;
	for (const FLDPendingCodexAnnouncement& Pending : PendingAnnouncements)
	{
		if (SavedIds.Contains(Pending.EntryId))
		{
			continue; // 存档里早已解锁：取消播报，不在读档后误弹
		}
		const FLDCodexEntryDef* Def = FindDef(Pending.EntryId);
		bool bPreserve = Pending.bUnlockedWhileSuspended;
		if (!bPreserve && Def && Def->Category == ELDCodexCategory::Item)
		{
			// 未接读档挂起接线时的兜底判据：物品类待播且读档
			// 后背包确实持有该物品（制作补发/旧档导入刚入包，
			// 或存档里有物但图鉴未记）即真补发，保留不丢；
			// 回档后背包无此物则按回滚丢弃。
			if (!bInventoryLookedUp)
			{
				bInventoryLookedUp = true;
				Inventory = GetOwner()
					? GetOwner()->FindComponentByClass<ULDInventoryComponent>()
					: nullptr;
			}
			bPreserve = Inventory && Inventory->CountItem(Def->SourceId) > 0;
		}
		if (bPreserve && Def)
		{
			UnlockedIds.Add(Pending.EntryId);
			KeptPending.Add(Pending);
			bPreservedAny = true;
		}
		// 其余待播随存档回滚丢弃（解锁状态已由整表覆盖撤销）。
	}
	PendingAnnouncements = KeptPending;
	if (bPreservedAny)
	{
		// 保留的真补发是存档外新增状态，标脏待落盘；经
		// ApplyLoadedState 读档时此标脏会被其末尾清掉，靠
		// EndUnlockAnnouncementSuspension 在读档后补标（集成
		// 接线见头文件），未接线时下次任意标脏存档一并落盘，
		// 且即使直接退出、重读同一存档补发会再次发生不丢。
		ULDSaveSubsystem::MarkDirty(GetWorld());
	}
	if (PendingAnnouncements.IsEmpty())
	{
		if (UWorld* World = GetWorld())
		{
			World->GetTimerManager().ClearTimer(AnnouncementTimer);
		}
	}
	else
	{
		// 保留的真补发延后播报：挂起中由 End 恢复时排，未挂起
		// 沿用解锁时已排的合并延迟（读档同步段结束后才到点，
		// 不在读档瞬间弹）。
		ScheduleAnnouncementFlush();
	}
	// 不直接广播：读档不重播 Toast（与成就组件同口径）。
}

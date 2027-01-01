#include "Systems/LDStoryComponent.h"
#include "GameFramework/Actor.h"
#include "Systems/LDQuestComponent.h"
#include "Systems/LDSaveGameEx.h"
#include "Systems/LDSaveSubsystem.h"

// 内置默认表 = Docs/Story.md 定稿口径（章节/NPC/结局/碎片 Id 与 §3.2 变量名）。
// 存档迁移：工程尚未发布、无真实玩家存档，旧占位 Id 直接废弃、不做映射；
// 若开发期本地存档里留有旧 Id（CompletedChapters/AchievedEndings/NpcChains），
// 读档后查不到定义即按未推进处理，删档重开即可（历史清单见 README）。
namespace
{
	const TMap<FName, FLDChapterDef>& DefaultChapters()
	{
		static const TMap<FName, FLDChapterDef> M = []()
		{
			TMap<FName, FLDChapterDef> T;
			auto Add = [&T](const TCHAR* Id, int32 Index, const TCHAR* Title,
				TArray<FName> MainQuestIds)
			{
				FLDChapterDef D;
				D.ChapterIndex = Index;
				D.Title = FText::FromString(Title);
				D.MainQuestIds = MoveTemp(MainQuestIds);
				T.Add(FName(Id), D);
			};
			// Story.md §3.1 六章；主线任务定义见 LDQuestComponent 默认表，
			// 区域解锁：CH1 沉陷街区 / CH2 灰杉林+浊水河滩 / CH3 熔炉工业区 /
			// CH4 静默医院 / CH5 终点车站 / CH6 尘幕之心（§2，关卡流式线执行）。
			Add(TEXT("CH1"), 1, TEXT("醒在灰里"), { TEXT("MAIN_CH1_01"), TEXT("MAIN_CH1_02") });
			Add(TEXT("CH2"), 2, TEXT("水与林子"), { TEXT("MAIN_CH2_01") });
			Add(TEXT("CH3"), 3, TEXT("熔炉不熄"), { TEXT("MAIN_CH3_01") });
			Add(TEXT("CH4"), 4, TEXT("静默病房"), { TEXT("MAIN_CH4_01") });
			Add(TEXT("CH5"), 5, TEXT("终点站"), { TEXT("MAIN_CH5_01") });
			Add(TEXT("CH6"), 6, TEXT("最后曙光"), { TEXT("MAIN_CH6_01") });
			return T;
		}();
		return M;
	}
	const TMap<FName, FLDEndingDef>& DefaultEndings()
	{
		static const TMap<FName, FLDEndingDef> M = []()
		{
			TMap<FName, FLDEndingDef> T;
			// Story.md §3.3 三结局。mother_choice 编码：1=LEAVE、2=SEAL、3=DESTROY；
			// bool 变量以计数器 1 表达。OR/降级/防守战失败见 LDStoryComponent.h 说明，
			// 由终局流程判定，不进 RequiredCounters（结构体只能表达 >= 全满足）。
			FLDEndingDef A; // 「光熄了」保底/失败结局：无阈值，优先级最低兜底
			A.Title = FText::FromString(TEXT("光熄了"));
			A.Priority = 0;
			T.Add(TEXT("ENDING_A"), A);
			// 「光守住了」预判阈值：mother_choice>=2 会把 DESTROY 也算进来，
			// 仅供 GetEligibleEndings 预判；终局权威判定见 ResolveFinaleEnding。
			FLDEndingDef B;
			B.Title = FText::FromString(TEXT("光守住了"));
			B.Priority = 1;
			B.RequiredCounters = {
				{ TEXT("mother_choice"), 2 },
				{ TEXT("camp_defense_level"), 3 },
				{ TEXT("camp_population"), 3 },
			};
			T.Add(TEXT("ENDING_B"), B);
			FLDEndingDef C; // 「光传出去了」真结局：§3.3 五条全满足
			C.Title = FText::FromString(TEXT("光传出去了"));
			C.Priority = 2;
			C.RequiredCounters = {
				{ TEXT("mother_choice"), 3 },
				{ TEXT("antibody_sample"), 1 },
				{ TEXT("signal_sent"), 1 },
				{ TEXT("train_repaired"), 1 },
				{ TEXT("npc_bond_total"), 18 },
				{ TEXT("fragments_found"), 28 },
			};
			T.Add(TEXT("ENDING_C"), C);
			return T;
		}();
		return M;
	}
	const TMap<FName, FLDNpcChainDef>& DefaultNpcChains()
	{
		static const TMap<FName, FLDNpcChainDef> M = []()
		{
			TMap<FName, FLDNpcChainDef> T;
			auto Add = [&T](const TCHAR* Id, const TCHAR* DisplayName,
				TArray<FName> QuestIds)
			{
				FLDNpcChainDef D;
				D.DisplayName = FText::FromString(DisplayName);
				D.QuestIds = MoveTemp(QuestIds);
				D.AffinityPerStage = 1; // §4：好感 0~5 级，5 环满级
				T.Add(FName(Id), D);
			};
			// Story.md §4 五名 NPC 与委托链（任务标题/目标见 LDQuestComponent 默认表）
			Add(TEXT("NPC_SHEN"), TEXT("沈伯（老守夜人）"),
				{ TEXT("NPC_SHEN_Q1"), TEXT("NPC_SHEN_Q2"), TEXT("NPC_SHEN_Q3"),
				  TEXT("NPC_SHEN_Q4"), TEXT("NPC_SHEN_Q5") });
			Add(TEXT("NPC_TANG"), TEXT("阿棠（净水匠）"),
				{ TEXT("NPC_TANG_Q1"), TEXT("NPC_TANG_Q2"), TEXT("NPC_TANG_Q3"),
				  TEXT("NPC_TANG_Q4"), TEXT("NPC_TANG_Q5") });
			Add(TEXT("NPC_CHUI"), TEXT("老锤（铁匠）"),
				{ TEXT("NPC_CHUI_Q1"), TEXT("NPC_CHUI_Q2"), TEXT("NPC_CHUI_Q3"),
				  TEXT("NPC_CHUI_Q4"), TEXT("NPC_CHUI_Q5") });
			Add(TEXT("NPC_LIN"), TEXT("林晚（医者）"),
				{ TEXT("NPC_LIN_Q1"), TEXT("NPC_LIN_Q2"), TEXT("NPC_LIN_Q3"),
				  TEXT("NPC_LIN_Q4"), TEXT("NPC_LIN_Q5") });
			Add(TEXT("NPC_MAN"), TEXT("小满（电台员）"),
				{ TEXT("NPC_MAN_Q1"), TEXT("NPC_MAN_Q2"), TEXT("NPC_MAN_Q3"),
				  TEXT("NPC_MAN_Q4"), TEXT("NPC_MAN_Q5") });
			return T;
		}();
		return M;
	}
	const TMap<FName, FLDLoreFragmentDef>& DefaultFragments()
	{
		static const TMap<FName, FLDLoreFragmentDef> M = []()
		{
			// Story.md §5：40 件 = 电台录音 10 + 遗留信件 12 + 墙面涂鸦 10 + 旧广告牌 8。
			// Story.md 只给类别/数量/埋点建议、未逐件编号；本表按类别顺序编号
			// FRAG_01~FRAG_40，RegionId/ChapterIndex 按 §5.1 埋点与 §2 区域解锁落位，
			// 关卡线埋点或填 DataTable 时以此为对齐基准（正式文本/录音稿待撰写）。
			struct FSeed { const TCHAR* Title; const TCHAR* RegionId; int32 ChapterIndex; };
			static const FSeed Seeds[] = {
				// 电台录音 FRAG_01~10
				{ TEXT("电台录音·营地电台"), TEXT("ZONE_CAMP"), 1 },
				{ TEXT("电台录音·便利店收音机"), TEXT("ZONE_RUIN"), 1 },
				{ TEXT("电台录音·林间中继站"), TEXT("ZONE_FOREST"), 2 },
				{ TEXT("电台录音·货船驾驶舱"), TEXT("ZONE_RIVER"), 2 },
				{ TEXT("电台录音·工业区调度室"), TEXT("ZONE_FACTORY"), 3 },
				{ TEXT("电台录音·医院护士站"), TEXT("ZONE_HOSPITAL"), 4 },
				{ TEXT("电台录音·车站调度楼"), TEXT("ZONE_STATION"), 5 },
				{ TEXT("电台录音·信号塔顶"), TEXT("ZONE_STATION"), 5 },
				{ TEXT("电台录音·观测站"), TEXT("ZONE_CORE"), 6 },
				{ TEXT("电台录音·残塔顶"), TEXT("ZONE_CAMP"), 1 },
				// 遗留信件 FRAG_11~22
				{ TEXT("遗留信件·沉陷街区民居"), TEXT("ZONE_RUIN"), 1 },
				{ TEXT("遗留信件·沉陷街区民居"), TEXT("ZONE_RUIN"), 1 },
				{ TEXT("遗留信件·猎人小屋"), TEXT("ZONE_FOREST"), 2 },
				{ TEXT("遗留信件·货船船舱"), TEXT("ZONE_RIVER"), 2 },
				{ TEXT("遗留信件·工业区更衣柜"), TEXT("ZONE_FACTORY"), 3 },
				{ TEXT("遗留信件·工业区更衣柜"), TEXT("ZONE_FACTORY"), 3 },
				{ TEXT("遗留信件·医院隔离病房"), TEXT("ZONE_HOSPITAL"), 4 },
				{ TEXT("遗留信件·医院隔离病房"), TEXT("ZONE_HOSPITAL"), 4 },
				{ TEXT("遗留信件·车站候车厅行李箱"), TEXT("ZONE_STATION"), 5 },
				{ TEXT("遗留信件·观测站宿舍"), TEXT("ZONE_CORE"), 6 },
				{ TEXT("遗留信件·营地旧水塔宿舍"), TEXT("ZONE_CAMP"), 1 },
				{ TEXT("遗留信件·灰杉林树洞"), TEXT("ZONE_FOREST"), 2 },
				// 墙面涂鸦 FRAG_23~32（断桥桥面暂归浊水河滩，§5.1 未注明所属区）
				{ TEXT("墙面涂鸦·高架桥墩"), TEXT("ZONE_RUIN"), 1 },
				{ TEXT("墙面涂鸦·便利店外墙"), TEXT("ZONE_RUIN"), 1 },
				{ TEXT("墙面涂鸦·林间小屋门板"), TEXT("ZONE_FOREST"), 2 },
				{ TEXT("墙面涂鸦·净水站墙面"), TEXT("ZONE_RIVER"), 2 },
				{ TEXT("墙面涂鸦·高炉外壁"), TEXT("ZONE_FACTORY"), 3 },
				{ TEXT("墙面涂鸦·医院走廊"), TEXT("ZONE_HOSPITAL"), 4 },
				{ TEXT("墙面涂鸦·车站站台柱"), TEXT("ZONE_STATION"), 5 },
				{ TEXT("墙面涂鸦·营地围墙内侧"), TEXT("ZONE_CAMP"), 1 },
				{ TEXT("墙面涂鸦·观测站外墙"), TEXT("ZONE_CORE"), 6 },
				{ TEXT("墙面涂鸦·断桥桥面"), TEXT("ZONE_RIVER"), 2 },
				// 旧广告牌/标语 FRAG_33~40（高速路牌暂归沉陷街区）
				{ TEXT("旧广告牌·沉陷街区主路口"), TEXT("ZONE_RUIN"), 1 },
				{ TEXT("旧广告牌·高速路牌"), TEXT("ZONE_RUIN"), 1 },
				{ TEXT("旧广告牌·河滩对岸大牌"), TEXT("ZONE_RIVER"), 2 },
				{ TEXT("旧广告牌·工业区厂门"), TEXT("ZONE_FACTORY"), 3 },
				{ TEXT("旧广告牌·医院对面楼体"), TEXT("ZONE_HOSPITAL"), 4 },
				{ TEXT("旧广告牌·车站广场"), TEXT("ZONE_STATION"), 5 },
				{ TEXT("旧广告牌·灰杉林林道口"), TEXT("ZONE_FOREST"), 2 },
				{ TEXT("旧广告牌·营地外公路"), TEXT("ZONE_CAMP"), 1 },
			};
			TMap<FName, FLDLoreFragmentDef> T;
			for (int32 i = 0; i < UE_ARRAY_COUNT(Seeds); ++i)
			{
				FLDLoreFragmentDef D;
				D.Title = FText::FromString(Seeds[i].Title);
				D.RegionId = FName(Seeds[i].RegionId);
				D.ChapterIndex = Seeds[i].ChapterIndex;
				T.Add(FName(*FString::Printf(TEXT("FRAG_%02d"), i + 1)), D);
			}
			return T;
		}();
		return M;
	}

	// Story.md §2 八大区域中可清剿的七区（ZONE_CAMP 营地不计，§3.2 zones_cleared 0~7）
	const TArray<FName>& ClearableZoneIds()
	{
		static const TArray<FName> Zones = {
			TEXT("ZONE_RUIN"), TEXT("ZONE_FOREST"), TEXT("ZONE_RIVER"),
			TEXT("ZONE_FACTORY"), TEXT("ZONE_HOSPITAL"), TEXT("ZONE_STATION"),
			TEXT("ZONE_CORE"),
		};
		return Zones;
	}
	// 已清剿集合的存档载体：计数器标志位（进 FLDStorySaveData.Counters，
	// 随 Export/Import 整体落盘，不必改存档结构、也不与并行批次撞文件）。
	FName ClearedZoneFlagId(FName ZoneId)
	{
		return FName(*FString::Printf(TEXT("zone_cleared_%s"), *ZoneId.ToString()));
	}
}

ULDStoryComponent::ULDStoryComponent()
{
	PrimaryComponentTick.bCanEverTick = false;
}

// ---- 定义查询 ----

const FLDChapterDef* ULDStoryComponent::FindChapter(FName ChapterId) const
{
	if (ChapterTable)
	{
		if (const FLDChapterDef* Row = ChapterTable->FindRow<FLDChapterDef>(ChapterId, TEXT("FindChapter"), false))
			return Row;
	}
	return DefaultChapters().Find(ChapterId);
}
const FLDEndingDef* ULDStoryComponent::FindEnding(FName EndingId) const
{
	if (EndingTable)
	{
		if (const FLDEndingDef* Row = EndingTable->FindRow<FLDEndingDef>(EndingId, TEXT("FindEnding"), false))
			return Row;
	}
	return DefaultEndings().Find(EndingId);
}
const FLDNpcChainDef* ULDStoryComponent::FindNpcChain(FName NpcId) const
{
	if (NpcChainTable)
	{
		if (const FLDNpcChainDef* Row = NpcChainTable->FindRow<FLDNpcChainDef>(NpcId, TEXT("FindNpcChain"), false))
			return Row;
	}
	return DefaultNpcChains().Find(NpcId);
}
const FLDLoreFragmentDef* ULDStoryComponent::FindFragment(FName FragmentId) const
{
	// 表优先；无表回退内置 FRAG_01~FRAG_40 默认表（按区进度统计靠它出总数）
	if (FragmentTable)
	{
		if (const FLDLoreFragmentDef* Row = FragmentTable->FindRow<FLDLoreFragmentDef>(FragmentId, TEXT("FindFragment"), false))
			return Row;
	}
	return DefaultFragments().Find(FragmentId);
}
TArray<FName> ULDStoryComponent::GetAllEndingIds() const
{
	TArray<FName> Ids;
	if (EndingTable) Ids = EndingTable->GetRowNames();
	if (Ids.IsEmpty()) DefaultEndings().GetKeys(Ids);
	return Ids;
}

// ---- 章节 ----

bool ULDStoryComponent::TryAdvanceChapter()
{
	if (Data.CurrentChapter >= 6) return false;
	const FName ChapterId = FName(*FString::Printf(TEXT("CH%d"), Data.CurrentChapter));
	const FLDChapterDef* Def = FindChapter(ChapterId);
	if (!Def) return false;
	if (!MeetsCounters(Def->RequiredCounters)) return false;
	// 本章主线任务须全完成（无任务组件时不推进，避免误跳章）
	AActor* Owner = GetOwner();
	ULDQuestComponent* Quest = Owner ? Owner->FindComponentByClass<ULDQuestComponent>() : nullptr;
	if (!Quest && !Def->MainQuestIds.IsEmpty()) return false;
	if (Quest)
	{
		for (const FName& QuestId : Def->MainQuestIds)
		{
			if (Quest->GetQuestStatus(QuestId) != ELDQuestStatus::Completed) return false;
		}
	}
	if (!Data.CompletedChapters.Contains(ChapterId)) Data.CompletedChapters.Add(ChapterId);
	++Data.CurrentChapter;
	SetCounter(TEXT("chapter"), Data.CurrentChapter); // §3.2 变量 chapter 与进度同步
	OnChapterChanged.Broadcast(Data.CurrentChapter);
	if (Quest) Quest->AutoAcceptMainQuests(); // 解锁新章主线
	ULDSaveSubsystem::MarkDirty(GetWorld());
	return true;
}

// ---- 计数器 ----

void ULDStoryComponent::AddCounter(FName CounterId, int32 Delta)
{
	if (CounterId.IsNone() || Delta == 0) return;
	int32& Value = Data.Counters.FindOrAdd(CounterId);
	Value += Delta;
	OnCounterChanged.Broadcast(CounterId, Value);
	ULDSaveSubsystem::MarkDirty(GetWorld());
}
void ULDStoryComponent::SetCounter(FName CounterId, int32 Value)
{
	if (CounterId.IsNone()) return;
	Data.Counters.Add(CounterId, Value);
	OnCounterChanged.Broadcast(CounterId, Value);
	ULDSaveSubsystem::MarkDirty(GetWorld());
}
int32 ULDStoryComponent::GetCounter(FName CounterId) const
{
	const int32* V = Data.Counters.Find(CounterId);
	return V ? *V : 0;
}
bool ULDStoryComponent::MeetsCounters(const TMap<FName, int32>& Required) const
{
	for (const auto& Pair : Required)
	{
		if (GetCounter(Pair.Key) < Pair.Value) return false;
	}
	return true;
}

// ---- 结局变量写入（Story.md §3.2）----

void ULDStoryComponent::SetMotherChoice(ELDMotherChoice Choice)
{
	// 枚举值即计数器编码（0/1/2/3）；经 SetCounter 广播 OnCounterChanged 并标脏
	SetCounter(TEXT("mother_choice"), static_cast<int32>(Choice));
}

ELDMotherChoice ULDStoryComponent::GetMotherChoice() const
{
	switch (GetCounter(TEXT("mother_choice")))
	{
	case 1: return ELDMotherChoice::Leave;
	case 2: return ELDMotherChoice::Seal;
	case 3: return ELDMotherChoice::Destroy;
	default: return ELDMotherChoice::None; // 未写/越界都按未选，不猜
	}
}

bool ULDStoryComponent::SetAntibodyChoice(ELDAntibodyChoice Choice)
{
	// 不可逆：已选再选忽略；None 不是有效抉择（清零走 ResetAntibodyChoice）
	if (Choice == ELDAntibodyChoice::None
		|| GetAntibodyChoice() != ELDAntibodyChoice::None)
	{
		return false;
	}
	// 枚举值即计数器编码（0/1/2）；经 SetCounter 广播并标脏，随存档落盘
	SetCounter(TEXT("antibody_choice"), static_cast<int32>(Choice));
	if (Choice == ELDAntibodyChoice::TakeSample)
	{
		SetCounter(TEXT("antibody_sample"), 1);
	}
	else if (GetCounter(TEXT("antibody_sample")) <= 0)
	{
		// 销毁原株：样本未置位才写 0；已由 NPC_LIN_Q5 血样补齐的 1
		// 不抹除（顺序语义见头文件）。先销毁后血样补齐时，任务线
		// 完成置位仍可把 antibody_sample 变回 1，本函数不设防。
		SetCounter(TEXT("antibody_sample"), 0);
	}
	return true;
}

ELDAntibodyChoice ULDStoryComponent::GetAntibodyChoice() const
{
	switch (GetCounter(TEXT("antibody_choice")))
	{
	case 1: return ELDAntibodyChoice::TakeSample;
	case 2: return ELDAntibodyChoice::DestroyStrain;
	default: return ELDAntibodyChoice::None; // 未写/越界都按未选，不猜
	}
}

void ULDStoryComponent::ResetAntibodyChoice()
{
	// 只清抉择本身供重选；antibody_sample 单调置位不回滚（见头文件）
	SetCounter(TEXT("antibody_choice"),
		static_cast<int32>(ELDAntibodyChoice::None));
}

bool ULDStoryComponent::IsZoneCleared(FName ZoneId) const
{
	return ClearableZoneIds().Contains(ZoneId)
		&& GetCounter(ClearedZoneFlagId(ZoneId)) > 0;
}

int32 ULDStoryComponent::CountClearedZoneFlags() const
{
	int32 Count = 0;
	for (const FName& ZoneId : ClearableZoneIds())
	{
		if (GetCounter(ClearedZoneFlagId(ZoneId)) > 0) ++Count;
	}
	return FMath::Min(Count, 7); // §3.2 zones_cleared 上限 7
}

void ULDStoryComponent::NormalizeClearedZonesCounter()
{
	// 导入对齐：有标志位则以集合为准重算（直接改 Data，不广播、不标脏——
	// 读档不是新进展）；无标志位不动计数器，兼容开发期手动置数的本地存档。
	if (CountClearedZoneFlags() > 0)
	{
		Data.Counters.Add(TEXT("zones_cleared"), CountClearedZoneFlags());
	}
}

bool ULDStoryComponent::MarkZoneCleared(FName ZoneId)
{
	// 幂等 + 白名单：营地不计、未知区域拒绝、重复清剿不重复计数
	if (!ClearableZoneIds().Contains(ZoneId) || IsZoneCleared(ZoneId)) return false;
	Data.Counters.Add(ClearedZoneFlagId(ZoneId), 1); // 集合进存档（见 ClearedZoneFlagId）
	SetCounter(TEXT("zones_cleared"), CountClearedZoneFlags()); // 广播 + 标脏
	return true;
}

void ULDStoryComponent::SetCampPopulation(int32 Population)
{
	SetCounter(TEXT("camp_population"), FMath::Max(0, Population));
}

bool ULDStoryComponent::TryAdvanceDawnDay(int32 NewDawnDay)
{
	// 只升不降：重复黎明边沿、读档落白天、调试回拨时间都推不动；
	// 经 SetCounter 广播 OnCounterChanged 并标脏，随 Counters 落盘，
	// 读档后 GetDawnDay 即恢复值，跨天防重复靠它与任务闭环天数双守卫
	if (NewDawnDay <= GetCounter(TEXT("dawn_day"))) return false;
	SetCounter(TEXT("dawn_day"), NewDawnDay);
	return true;
}

int32 ULDStoryComponent::RecalculateCampDefenseLevel(int32 PlacedPieceCount,
	int32 DefensivePieceCount)
{
	// 口径见头文件：防御件（Wall）权重最高，非防御件只作陪衬且计数封顶为
	// 防御件数——没有墙时刷再多家具/地基也涨不了防御等级。
	const int32 Placed = FMath::Max(0, PlacedPieceCount);
	const int32 Defensive = FMath::Clamp(DefensivePieceCount, 0, Placed);
	const int32 Supporting = FMath::Min(Placed - Defensive, Defensive);
	const int32 Score = Defensive * 2 + Supporting;
	int32 Level = 0;
	if (Score >= 56) Level = 5;
	else if (Score >= 40) Level = 4;
	else if (Score >= 26) Level = 3; // 结局 B 门槛（§3.3 防御>=3）
	else if (Score >= 14) Level = 2;
	else if (Score >= 6) Level = 1;
	if (GetCounter(TEXT("camp_defense_level")) != Level)
	{
		SetCounter(TEXT("camp_defense_level"), Level);
	}
	return Level;
}

// ---- 三结局 ----

TArray<FName> ULDStoryComponent::GetEligibleEndings() const
{
	TArray<FName> Eligible;
	for (const FName& Id : GetAllEndingIds())
	{
		const FLDEndingDef* Def = FindEnding(Id);
		if (Def && MeetsCounters(Def->RequiredCounters)) Eligible.Add(Id);
	}
	Eligible.Sort([this](const FName& A, const FName& B)
	{
		const FLDEndingDef* DA = FindEnding(A);
		const FLDEndingDef* DB = FindEnding(B);
		return (DA ? DA->Priority : 0) > (DB ? DB->Priority : 0);
	});
	return Eligible;
}

FName ULDStoryComponent::ResolveFinaleEnding(bool bCampfireFell)
{
	// 权威判定（Story.md §3.3 顺序）：GetEligibleEndings 只是阈值预判，
	// 默认表 B 的 mother_choice>=2 会把 DESTROY 也算进 B，不可作终局结论。
	const ELDMotherChoice Choice = GetMotherChoice();
	const int32 Population = GetCounter(TEXT("camp_population"));
	const int32 DefenseLevel = GetCounter(TEXT("camp_defense_level"));
	const bool bTrainRepaired = GetCounter(TEXT("train_repaired")) > 0;

	FName EndingId = NAME_None;
	// ① 结局 A「光熄了」任一触发优先于一切（含 Destroy 时篝火陷落仍判 A；
	// 只有「人口<=1」一条对 Destroy 豁免，留给真结局/变体判定）
	if (bCampfireFell
		|| (Choice == ELDMotherChoice::Leave && !bTrainRepaired)
		|| (Population <= 1 && Choice != ELDMotherChoice::Destroy))
	{
		EndingId = TEXT("ENDING_A");
	}
	else if (Choice == ELDMotherChoice::Seal)
	{
		// ② 结局 B「光守住了」；封印防御/人口不达标降 A（§3.3 明文）
		EndingId = (DefenseLevel >= 3 && Population >= 3)
			? FName(TEXT("ENDING_B")) : FName(TEXT("ENDING_A"));
	}
	else if (Choice == ELDMotherChoice::Destroy)
	{
		// ③ 结局 C「光传出去了」五条全满足；条件不全母体自爆重创营地，
		// 按人口落 B 变体「带伤的守望」/ A（§3.3 明文）
		const bool bTrueEnding = GetCounter(TEXT("antibody_sample")) > 0
			&& GetCounter(TEXT("signal_sent")) > 0
			&& bTrainRepaired
			&& GetCounter(TEXT("npc_bond_total")) >= 18
			&& GetCounter(TEXT("fragments_found")) >= 28;
		if (bTrueEnding) EndingId = TEXT("ENDING_C");
		else EndingId = (Population >= 3) ? FName(TEXT("ENDING_B")) : FName(TEXT("ENDING_A"));
	}
	else if (Choice == ELDMotherChoice::Leave)
	{
		// ④ Leave 且列车已修且人口>1：Story.md 未定义此情形，本批定口径为
		// B 变体「撤离的守望」。理由：列车修好、还有同伴同行，成功撤离不
		// 属于 A 的「想走走不了/人死光了」；但母体既未封印也未摧毁、营地
		// 已放弃、尘幕未散，不能算 C「光传出去了」，只能与 B 同级——人把
		// 光带走了，营地的光没守住。防御等级在此分支不参与（已放弃营地）。
		// 人口门槛用 >1 而非 B 的 >=3：撤离无母体自爆重创，共同体完整性
		// 要求低于 Destroy 变体；人口<=1 已在 ① 判 A，进不到这里。
		EndingId = TEXT("ENDING_B");
	}
	// Choice == None 且无 A 触发：还没作出抉择，不达成任何结局，
	// 返回 NAME_None，终局流程应先弹抉择面板再调本函数。

	if (!EndingId.IsNone()) AchieveEnding(EndingId);
	return EndingId;
}

bool ULDStoryComponent::AchieveEnding(FName EndingId)
{
	if (Data.AchievedEndings.Contains(EndingId)) return false;
	Data.AchievedEndings.Add(EndingId);
	OnEndingAchieved.Broadcast(EndingId);
	ULDSaveSubsystem::MarkDirty(GetWorld());
	return true;
}

// ---- NPC 委托链 ----

FLDNpcChainState* ULDStoryComponent::FindOrAddNpcState(FName NpcId)
{
	if (FLDNpcChainState* S = Data.NpcChains.FindByPredicate(
		[&NpcId](const FLDNpcChainState& X) { return X.NpcId == NpcId; }))
	{
		return S;
	}
	FLDNpcChainState New;
	New.NpcId = NpcId;
	Data.NpcChains.Add(New);
	return &Data.NpcChains.Last();
}

FName ULDStoryComponent::GetNpcChainCurrentQuest(FName NpcId) const
{
	const FLDNpcChainDef* Def = FindNpcChain(NpcId);
	if (!Def) return NAME_None;
	const FLDNpcChainState* State = Data.NpcChains.FindByPredicate(
		[&NpcId](const FLDNpcChainState& X) { return X.NpcId == NpcId; });
	const int32 Stage = State ? State->StageIndex : 0;
	return Def->QuestIds.IsValidIndex(Stage) ? Def->QuestIds[Stage] : NAME_None;
}

void ULDStoryComponent::AdvanceNpcChain(FName NpcId)
{
	const FLDNpcChainDef* Def = FindNpcChain(NpcId);
	FLDNpcChainState* State = FindOrAddNpcState(NpcId);
	if (State->bChainCompleted) return;
	++State->StageIndex;
	if (Def)
	{
		State->Affinity += Def->AffinityPerStage;
		// §3.2 变量 npc_bond_total（0~25）：与各 NPC 好感同步累入，结局 C 判定读它
		AddCounter(TEXT("npc_bond_total"), Def->AffinityPerStage);
	}
	if (!Def || State->StageIndex >= Def->QuestIds.Num())
	{
		State->bChainCompleted = true;
		AddCounter(TEXT("NpcChainsCompleted"), 1); // 非 §3.2 变量，保留作链完成统计
	}
	OnNpcChainAdvanced.Broadcast(NpcId, State->StageIndex);
	ULDSaveSubsystem::MarkDirty(GetWorld());
}

void ULDStoryComponent::AddNpcAffinity(FName NpcId, int32 Delta)
{
	FindOrAddNpcState(NpcId)->Affinity += Delta;
	ULDSaveSubsystem::MarkDirty(GetWorld());
}

// ---- 碎片 ----

bool ULDStoryComponent::CollectFragment(FName FragmentId)
{
	if (FragmentId.IsNone() || Data.CollectedFragments.Contains(FragmentId)) return false;
	Data.CollectedFragments.Add(FragmentId);
	// §3.2 变量 fragments_found（0~40）：以已收集数为准写入，结局 C 需 >=28
	SetCounter(TEXT("fragments_found"), Data.CollectedFragments.Num());
	OnFragmentCollected.Broadcast(FragmentId, Data.CollectedFragments.Num());
	ULDSaveSubsystem::MarkDirty(GetWorld());
	return true;
}

void ULDStoryComponent::GetRegionFragmentProgress(FName RegionId,
	int32& OutCollected, int32& OutTotal) const
{
	OutCollected = 0;
	OutTotal = 0;
	// 总数来自碎片表；无表时用内置 FRAG_01~FRAG_40 默认表
	TArray<FName> RowNames;
	if (FragmentTable) RowNames = FragmentTable->GetRowNames();
	if (RowNames.IsEmpty()) DefaultFragments().GetKeys(RowNames);
	for (const FName& RowName : RowNames)
	{
		const FLDLoreFragmentDef* Def = FindFragment(RowName);
		if (!Def || Def->RegionId != RegionId) continue;
		++OutTotal;
		if (Data.CollectedFragments.Contains(RowName)) ++OutCollected;
	}
}

// ---- 存档 ----

void ULDStoryComponent::ExportToSave(ULDSaveGameEx* Save) const
{
	if (Save) Save->StoryData = Data;
}
void ULDStoryComponent::ImportFromSave(const ULDSaveGameEx* Save)
{
	if (Save)
	{
		Data = Save->StoryData;
		NormalizeClearedZonesCounter(); // zones_cleared 与清剿标志位对齐
	}
}

#include "Systems/LDQuestComponent.h"
#include "GameFramework/Actor.h"
#include "Systems/LDCampProsperityComponent.h"
#include "Systems/LDInventoryComponent.h"
#include "Systems/LDStoryComponent.h"
#include "Systems/LDSaveGameEx.h"
#include "Systems/LDSaveSubsystem.h"

ULDQuestComponent::ULDQuestComponent()
{
	PrimaryComponentTick.bCanEverTick = false;
}

const TMap<FName, FLDQuestDef>& ULDQuestComponent::DefaultDefs()
{
	static const TMap<FName, FLDQuestDef> Defs = []()
	{
		TMap<FName, FLDQuestDef> M;
		auto Obj = [](ELDObjectiveType T, const TCHAR* Target, int32 N, const TCHAR* Desc)
		{
			FLDQuestObjectiveDef O;
			O.Type = T; O.TargetId = FName(Target); O.RequiredCount = N;
			O.Description = FText::FromString(Desc);
			return O;
		};
		// 统一登记：标题/数量按 Docs/Story.md 定稿；目标只用现有物品/构件/区域 Id，
		// Story.md 提到但系统尚无对应物品或目标类型的（木矛/滤芯/土枪/抑制剂/
		// 防御等级/碎片数等）在该行注释与 README 标明代理目标，不假装已实现。
		// Reach 目标 TargetId 为 ZONE_ 区域 Id，关卡触发器须以同名标记调 NotifyReached。
		auto Add = [&M](const TCHAR* Id, const TCHAR* Title, ELDQuestType Type,
			int32 ChapterIndex, const TCHAR* NpcChainId, const TCHAR* PrerequisiteQuestId,
			TArray<FLDQuestObjectiveDef> Objectives,
			TArray<FLDItemAmount> Rewards = {},
			TMap<FName, int32> CounterDeltasOnComplete = {})
		{
			FLDQuestDef Q;
			Q.Title = FText::FromString(Title);
			Q.Type = Type;
			Q.ChapterIndex = ChapterIndex;
			Q.NpcChainId = FName(NpcChainId);
			Q.PrerequisiteQuestId = FName(PrerequisiteQuestId);
			Q.Objectives = MoveTemp(Objectives);
			Q.Rewards = MoveTemp(Rewards);
			Q.CounterDeltasOnComplete = MoveTemp(CounterDeltasOnComplete);
			// 默认自动完成：NPC 交付 UI 接入后可在任务表改 bAutoComplete=false 走 TurnIn
			Q.bAutoComplete = true;
			M.Add(FName(Id), Q);
		};
		using OT = ELDObjectiveType;

		// —— 主线（Story.md §3.1 六章；前置链保证按章顺序解锁，章节推进见剧情组件）——
		// CH1 醒在灰里：学采集/制作武器/添柴，第一夜夜袭守围墙，解锁沉陷街区
		Add(TEXT("MAIN_CH1_01"), TEXT("醒在灰里"), ELDQuestType::Main, 1, TEXT(""), TEXT(""),
			{ Obj(OT::Gather, TEXT("Wood"), 10, TEXT("采集木材 x10，给篝火添柴")),
			  Obj(OT::Craft, TEXT("WoodenClub"), 1, TEXT("制作木矛（暂以木棍 WoodenClub 计）")) },
			{ FLDItemAmount(TEXT("Food"), 2), FLDItemAmount(TEXT("CleanWater"), 2) });
		Add(TEXT("MAIN_CH1_02"), TEXT("第一夜"), ELDQuestType::Main, 1, TEXT(""), TEXT("MAIN_CH1_01"),
			{ Obj(OT::Kill, TEXT(""), 5, TEXT("守住围墙，击退第一夜夜袭")),
			  Obj(OT::ReturnToCamp, TEXT(""), 1, TEXT("回营汇报")) },
			{ FLDItemAmount(TEXT("Scrap"), 10), FLDItemAmount(TEXT("Bandage"), 2) });
		// CH2 水与林子：护送净水队穿灰杉林到浊水河滩，修复净水站
		Add(TEXT("MAIN_CH2_01"), TEXT("水与林子"), ELDQuestType::Main, 2, TEXT(""), TEXT("MAIN_CH1_02"),
			{ Obj(OT::Reach, TEXT("ZONE_FOREST"), 1, TEXT("穿过灰杉林")),
			  Obj(OT::Reach, TEXT("ZONE_RIVER"), 1, TEXT("抵达浊水河滩净水站")),
			  Obj(OT::Gather, TEXT("DirtyWater"), 3, TEXT("采集浊水 x3，修复净水站")) },
			{ FLDItemAmount(TEXT("CleanWater"), 3) });
		// CH3 熔炉不熄：进熔炉工业区夺回冶炼线，迎战巨躯型（击杀目标暂不限类型）
		Add(TEXT("MAIN_CH3_01"), TEXT("熔炉不熄"), ELDQuestType::Main, 3, TEXT(""), TEXT("MAIN_CH2_01"),
			{ Obj(OT::Reach, TEXT("ZONE_FACTORY"), 1, TEXT("进入熔炉工业区")),
			  Obj(OT::Kill, TEXT(""), 8, TEXT("清剿冶炼线，迎战巨躯型")) },
			{ FLDItemAmount(TEXT("Scrap"), 20) });
		// CH4 静默病房：找抑制剂配方与抗体研究记录。antibody_sample 是关键抉择
		// （带走样本 vs 销毁原株，§3.2），由抉择 UI 写入计数器，本任务完成不自动置位；
		// 林晚委托链第 5 环可凭血样补齐（见 NPC_LIN_Q5）。
		Add(TEXT("MAIN_CH4_01"), TEXT("静默病房"), ELDQuestType::Main, 4, TEXT(""), TEXT("MAIN_CH3_01"),
			{ Obj(OT::Reach, TEXT("ZONE_HOSPITAL"), 1, TEXT("深入静默医院")),
			  Obj(OT::Gather, TEXT("Herb"), 5, TEXT("取得抑制剂配方与抗体研究记录（暂以草药计）")) },
			{ FLDItemAmount(TEXT("Bandage"), 3) });
		// CH5 终点站：夺回终点车站与信号塔。train_repaired 在此置位（§3.2：需工业区
		// 零件 + 建造等级，零件数 Story.md 未给数值，暂定废铁 x20，建造等级未校验）；
		// signal_sent 由小满委托链第 4 环置位（同一事件，避免重复计数）。
		Add(TEXT("MAIN_CH5_01"), TEXT("终点站"), ELDQuestType::Main, 5, TEXT(""), TEXT("MAIN_CH4_01"),
			{ Obj(OT::Gather, TEXT("Scrap"), 20, TEXT("集齐工业区零件 x20")),
			  Obj(OT::Reach, TEXT("ZONE_STATION"), 1, TEXT("夺回终点车站，修复列车")) },
			{ FLDItemAmount(TEXT("CookedFood"), 2) },
			{ { TEXT("train_repaired"), 1 } });
		// CH6 最后曙光：决战尘幕之心。mother_choice（DESTROY/SEAL/LEAVE）由终局抉择
		// UI 写入计数器，结局按 §3.3 在终局触发点判定，本任务完成不自动达成结局。
		Add(TEXT("MAIN_CH6_01"), TEXT("最后曙光"), ELDQuestType::Main, 6, TEXT(""), TEXT("MAIN_CH5_01"),
			{ Obj(OT::Reach, TEXT("ZONE_CORE"), 1, TEXT("抵达尘幕之心")),
			  Obj(OT::Kill, TEXT(""), 10, TEXT("尸潮总攻与母体战：守住营地")) });

		// —— NPC 委托链（Story.md §4，每人 5 环，前置为上一环；完成自动推进链与好感）——
		// 沈伯 NPC_SHEN（守火人/新手引导，建造/防守）
		Add(TEXT("NPC_SHEN_Q1"), TEXT("添一把柴"), ELDQuestType::Commission, 1, TEXT("NPC_SHEN"), TEXT(""),
			{ Obj(OT::Gather, TEXT("Wood"), 10, TEXT("采集木材 x10，给篝火添柴")) });
		Add(TEXT("NPC_SHEN_Q2"), TEXT("围墙的豁口"), ELDQuestType::Commission, 1, TEXT("NPC_SHEN"), TEXT("NPC_SHEN_Q1"),
			{ Obj(OT::Craft, TEXT("Plank"), 6, TEXT("制作木板 x6")),
			  Obj(OT::Build, TEXT("Wall"), 1, TEXT("修补围墙缺口")) });
		Add(TEXT("NPC_SHEN_Q3"), TEXT("夜里的眼睛"), ELDQuestType::Commission, 1, TEXT("NPC_SHEN"), TEXT("NPC_SHEN_Q2"),
			{ Obj(OT::Kill, TEXT(""), 5, TEXT("在瞭望台值守一夜，击退 1 波夜袭（暂以击杀数计）")),
			  Obj(OT::ReturnToCamp, TEXT(""), 1, TEXT("天亮回营")) });
		Add(TEXT("NPC_SHEN_Q4"), TEXT("日志的最后一页"), ELDQuestType::Commission, 1, TEXT("NPC_SHEN"), TEXT("NPC_SHEN_Q3"),
			{ Obj(OT::Reach, TEXT("ZONE_RUIN"), 1, TEXT("去沉陷街区找回守夜日志")),
			  Obj(OT::Kill, TEXT(""), 3, TEXT("清剿日志所在小据点")) });
		// Story.md 条件为 camp_defense_level>=3，无对应目标类型，暂以回营代理（见 README）
		Add(TEXT("NPC_SHEN_Q5"), TEXT("交班"), ELDQuestType::Commission, 3, TEXT("NPC_SHEN"), TEXT("NPC_SHEN_Q4"),
			{ Obj(OT::Reach, TEXT("ZONE_CAMP"), 1, TEXT("营地防御等级达 3 后，接过守夜人铜哨")) });

		// 阿棠 NPC_TANG（水与食物/制作）
		Add(TEXT("NPC_TANG_Q1"), TEXT("一壶清水"), ELDQuestType::Commission, 1, TEXT("NPC_TANG"), TEXT(""),
			{ Obj(OT::Gather, TEXT("DirtyWater"), 3, TEXT("采集浊水 x3")),
			  Obj(OT::Craft, TEXT("CleanWater"), 1, TEXT("制作净水 x1")) });
		// 篱笆/种植尚无构件与系统，暂以制作木板代理
		Add(TEXT("NPC_TANG_Q2"), TEXT("菜园的篱笆"), ELDQuestType::Commission, 1, TEXT("NPC_TANG"), TEXT("NPC_TANG_Q1"),
			{ Obj(OT::Craft, TEXT("Plank"), 4, TEXT("制作篱笆 x4 围菜园，种下第一批作物（暂以木板计）")) });
		// 滤芯尚无物品 Id，暂以废铁代理
		Add(TEXT("NPC_TANG_Q3"), TEXT("河滩的滤芯"), ELDQuestType::Commission, 2, TEXT("NPC_TANG"), TEXT("NPC_TANG_Q2"),
			{ Obj(OT::Reach, TEXT("ZONE_RIVER"), 1, TEXT("去浊水河滩净水站")),
			  Obj(OT::Gather, TEXT("Scrap"), 2, TEXT("取回滤芯 x2（暂以废铁计）")) });
		// Story.md「好感 +1 全员」未编码：好感按每环 +1 统一口径，避免 npc_bond_total
		// 与各 NPC Affinity 脱节（见 README 未对齐项）
		Add(TEXT("NPC_TANG_Q4"), TEXT("一顿热饭"), ELDQuestType::Commission, 2, TEXT("NPC_TANG"), TEXT("NPC_TANG_Q3"),
			{ Obj(OT::Craft, TEXT("CookedFood"), 1, TEXT("做一顿营地大餐，分给 5 名 NPC")) });
		Add(TEXT("NPC_TANG_Q5"), TEXT("清泉"), ELDQuestType::Commission, 3, TEXT("NPC_TANG"), TEXT("NPC_TANG_Q4"),
			{ Obj(OT::Gather, TEXT("Scrap"), 10, TEXT("集齐工业区零件，修复营地深井（暂以废铁计）")),
			  Obj(OT::Reach, TEXT("ZONE_CAMP"), 1, TEXT("回营通水")) });

		// 老锤 NPC_CHUI（武器与工坊/制作）
		Add(TEXT("NPC_CHUI_Q1"), TEXT("磨一把矛"), ELDQuestType::Commission, 1, TEXT("NPC_CHUI"), TEXT(""),
			{ Obj(OT::Craft, TEXT("WoodenClub"), 1, TEXT("制作木矛（暂以木棍 WoodenClub 计）")),
			  Obj(OT::Craft, TEXT("StoneAxe"), 1, TEXT("制作石斧 x1")) });
		Add(TEXT("NPC_CHUI_Q2"), TEXT("废铁也是铁"), ELDQuestType::Commission, 1, TEXT("NPC_CHUI"), TEXT("NPC_CHUI_Q1"),
			{ Obj(OT::Reach, TEXT("ZONE_RUIN"), 1, TEXT("去沉陷街区")),
			  Obj(OT::Gather, TEXT("Scrap"), 15, TEXT("回收废铁 x15")) });
		Add(TEXT("NPC_CHUI_Q3"), TEXT("熔炉的旧账"), ELDQuestType::Commission, 3, TEXT("NPC_CHUI"), TEXT("NPC_CHUI_Q2"),
			{ Obj(OT::Reach, TEXT("ZONE_FACTORY"), 1, TEXT("陪老锤进熔炉工业区，取回工友的工具箱")),
			  Obj(OT::Kill, TEXT(""), 5, TEXT("清剿工具箱周边感染者")) });
		// 土枪尚无物品/配方，暂以集齐零件代理
		Add(TEXT("NPC_CHUI_Q4"), TEXT("第一把枪"), ELDQuestType::Commission, 3, TEXT("NPC_CHUI"), TEXT("NPC_CHUI_Q3"),
			{ Obj(OT::Gather, TEXT("Scrap"), 15, TEXT("集齐零件，制作营地第一把土枪（暂以废铁计）")) });
		// 工坊最高级/专属武器「曙光锤」尚无系统，暂以建造工作台代理
		Add(TEXT("NPC_CHUI_Q5"), TEXT("不熄的炉"), ELDQuestType::Commission, 3, TEXT("NPC_CHUI"), TEXT("NPC_CHUI_Q4"),
			{ Obj(OT::Build, TEXT("Workbench"), 1, TEXT("营地工坊升至最高级，打造「曙光锤」（暂以工作台计）")) });

		// 林晚 NPC_LIN（医疗与抗体线/探索）
		Add(TEXT("NPC_LIN_Q1"), TEXT("止血草"), ELDQuestType::Commission, 2, TEXT("NPC_LIN"), TEXT(""),
			{ Obj(OT::Reach, TEXT("ZONE_FOREST"), 1, TEXT("去灰杉林")),
			  Obj(OT::Gather, TEXT("Herb"), 8, TEXT("采集草药 x8")),
			  Obj(OT::Craft, TEXT("Bandage"), 3, TEXT("制作绷带 x3")) });
		// 隔离棚尚无构件 Id，暂以地基代理；救人/省药抉择未编码
		Add(TEXT("NPC_LIN_Q2"), TEXT("隔离棚"), ELDQuestType::Commission, 2, TEXT("NPC_LIN"), TEXT("NPC_LIN_Q1"),
			{ Obj(OT::Build, TEXT("Foundation"), 1, TEXT("建造隔离棚，收治受伤的巡逻队员（暂以地基计）")) });
		Add(TEXT("NPC_LIN_Q3"), TEXT("冷库的门"), ELDQuestType::Commission, 4, TEXT("NPC_LIN"), TEXT("NPC_LIN_Q2"),
			{ Obj(OT::Reach, TEXT("ZONE_HOSPITAL"), 1, TEXT("护送林晚进静默医院冷库，取得研究记录")) });
		// 灰霉抑制剂尚无物品 Id，暂以绷带代理
		Add(TEXT("NPC_LIN_Q4"), TEXT("抑制剂"), ELDQuestType::Commission, 4, TEXT("NPC_LIN"), TEXT("NPC_LIN_Q3"),
			{ Obj(OT::Craft, TEXT("Bandage"), 5, TEXT("按配方制作灰霉抑制剂 x5（暂以绷带计）")) });
		// §4.4：好感 5 时林晚自愿抽血，antibody_sample 可凭血样补齐——完成即置位
		Add(TEXT("NPC_LIN_Q5"), TEXT("抗体"), ELDQuestType::Commission, 4, TEXT("NPC_LIN"), TEXT("NPC_LIN_Q4"),
			{ Obj(OT::Reach, TEXT("ZONE_CAMP"), 1, TEXT("回营配合林晚抽血验证抗体")) },
			{}, { { TEXT("antibody_sample"), 1 } });

		// 小满 NPC_MAN（电台与外界/收集）
		Add(TEXT("NPC_MAN_Q1"), TEXT("滋滋啦啦"), ELDQuestType::Commission, 1, TEXT("NPC_MAN"), TEXT(""),
			{ Obj(OT::Gather, TEXT("Scrap"), 5, TEXT("收集废铁与电线，修复营地电台天线（暂以废铁计）")) });
		Add(TEXT("NPC_MAN_Q2"), TEXT("中继站"), ELDQuestType::Commission, 2, TEXT("NPC_MAN"), TEXT("NPC_MAN_Q1"),
			{ Obj(OT::Reach, TEXT("ZONE_FOREST"), 1, TEXT("去灰杉林电台中继站换电池")),
			  Obj(OT::Kill, TEXT(""), 3, TEXT("清剿中继站周边感染者")) });
		// 录音碎片收集无任务目标类型（碎片系统单独计数 fragments_found），暂以回营代理
		Add(TEXT("NPC_MAN_Q3"), TEXT("听见他们"), ELDQuestType::Commission, 2, TEXT("NPC_MAN"), TEXT("NPC_MAN_Q2"),
			{ Obj(OT::Reach, TEXT("ZONE_CAMP"), 1, TEXT("收集电台录音碎片 x5，拼出外界聚居地方位")) });
		// §4.5/§3.2：夺回信号塔成功发报置 signal_sent
		Add(TEXT("NPC_MAN_Q4"), TEXT("信号塔"), ELDQuestType::Commission, 5, TEXT("NPC_MAN"), TEXT("NPC_MAN_Q3"),
			{ Obj(OT::Reach, TEXT("ZONE_STATION"), 1, TEXT("夺回终点车站信号塔，向外界发报")) },
			{}, { { TEXT("signal_sent"), 1 } });
		Add(TEXT("NPC_MAN_Q5"), TEXT("回音"), ELDQuestType::Commission, 5, TEXT("NPC_MAN"), TEXT("NPC_MAN_Q4"),
			{ Obj(OT::Reach, TEXT("ZONE_CAMP"), 1, TEXT("收到外界回电后，陪小满在残塔上看一次日出")) });

		// 委托：可重复的物资收集（回营交付，非剧情任务，保留骨架口径）
		{
			FLDQuestDef Q;
			Q.Title = FText::FromString(TEXT("营地物资委托"));
			Q.Type = ELDQuestType::Commission;
			Q.bRepeatable = true;
			Q.bAutoComplete = false;
			Q.Objectives = {
				Obj(ELDObjectiveType::Gather, TEXT("Scrap"), 15, TEXT("收集废铁 x15")),
				Obj(ELDObjectiveType::ReturnToCamp, TEXT(""), 1, TEXT("回营交付（上交废铁 x15）")),
			};
			// 真上交：交付时扣除 15 废铁（此前只计数不扣物，等于
			// 白送奖励；每日委托上交类同口径走 TurnInCosts）
			Q.TurnInCosts = { FLDItemAmount(TEXT("Scrap"), 15) };
			Q.Rewards = { FLDItemAmount(TEXT("CookedFood"), 1), FLDItemAmount(TEXT("CleanWater"), 1) };
			M.Add(TEXT("Commission_Scrap"), Q);
		}
		return M;
	}();
	return Defs;
}

const FLDQuestDef* ULDQuestComponent::FindDef(FName QuestId) const
{
	if (QuestTable)
	{
		if (const FLDQuestDef* Row = QuestTable->FindRow<FLDQuestDef>(QuestId, TEXT("FindDef"), false))
		{
			return Row;
		}
	}
	if (const FLDQuestDef* Daily = FindDailyCommissionDef(QuestId))
	{
		return Daily;
	}
	return DefaultDefs().Find(QuestId);
}

TArray<FName> ULDQuestComponent::GetAllQuestIds() const
{
	TArray<FName> Ids;
	if (QuestTable) Ids = QuestTable->GetRowNames();
	if (Ids.IsEmpty()) DefaultDefs().GetKeys(Ids);
	// 每日委托槽位只在已刷新（锚点>0）时出现；任务表若自带同名行
	// 以表为准（FindDef 同序），不重复列
	if (DailyCommissionDay > 0)
	{
		for (int32 Slot = 0; Slot < 3; ++Slot)
		{
			const FName Id = DailyCommissionId(Slot);
			if (!Ids.Contains(Id)) Ids.Add(Id);
		}
	}
	return Ids;
}

ULDInventoryComponent* ULDQuestComponent::GetInventory() const
{
	return GetOwner() ? GetOwner()->FindComponentByClass<ULDInventoryComponent>() : nullptr;
}

FLDQuestState* ULDQuestComponent::FindState(FName QuestId)
{
	return QuestStates.FindByPredicate(
		[&QuestId](const FLDQuestState& S) { return S.QuestId == QuestId; });
}
const FLDQuestState* ULDQuestComponent::FindState(FName QuestId) const
{
	return QuestStates.FindByPredicate(
		[&QuestId](const FLDQuestState& S) { return S.QuestId == QuestId; });
}

ELDQuestStatus ULDQuestComponent::GetQuestStatus(FName QuestId) const
{
	if (const FLDQuestState* S = FindState(QuestId)) return S->Status;
	const FLDQuestDef* Def = FindDef(QuestId);
	if (!Def) return ELDQuestStatus::Locked;
	if (!Def->PrerequisiteQuestId.IsNone()
		&& GetQuestStatus(Def->PrerequisiteQuestId) != ELDQuestStatus::Completed)
	{
		return ELDQuestStatus::Locked;
	}
	return ELDQuestStatus::Available;
}

bool ULDQuestComponent::AcceptQuest(FName QuestId)
{
	const FLDQuestDef* Def = FindDef(QuestId);
	if (!Def) return false;
	const ELDQuestStatus Status = GetQuestStatus(QuestId);
	if (Status == ELDQuestStatus::Active || Status == ELDQuestStatus::Locked) return false;
	if (Status == ELDQuestStatus::Completed && !Def->bRepeatable) return false;

	// 先按值快照目标数：QuestStates.Add 可能重分配数组，之后不再依赖
	// 任何旧元素指针；广播前完成全部状态写入，广播后不碰 State。
	const int32 NumObjectives = Def->Objectives.Num();
	FLDQuestState* State = FindState(QuestId);
	if (!State)
	{
		FLDQuestState New;
		New.QuestId = QuestId;
		QuestStates.Add(New);
		State = &QuestStates.Last();
	}
	State->Status = ELDQuestStatus::Active;
	State->Objectives.Reset();
	State->Objectives.SetNum(NumObjectives);
	ULDSaveSubsystem::MarkDirty(GetWorld());
	// QuestId 按值传参，监听方回调里再接任务改 QuestStates 也安全。
	OnQuestUpdated.Broadcast(QuestId);
	return true;
}

void ULDQuestComponent::AutoAcceptMainQuests()
{
	// Id 列表按值快照：AcceptQuest 广播的监听方可能再接/交付任务改
	// QuestStates，不影响本循环；每个 Id 的状态都现查，不缓存引用。
	const TArray<FName> QuestIds = GetAllQuestIds();
	for (const FName Id : QuestIds)
	{
		const FLDQuestDef* Def = FindDef(Id);
		if (Def && Def->Type == ELDQuestType::Main
			&& GetQuestStatus(Id) == ELDQuestStatus::Available)
		{
			AcceptQuest(Id);
		}
	}
}

bool ULDQuestComponent::TurnInQuest(FName QuestId)
{
	const FLDQuestDef* DefPtr = FindDef(QuestId);
	FLDQuestState* State = FindState(QuestId);
	if (!State || !DefPtr || State->Status != ELDQuestStatus::ReadyToTurnIn) return false;
	// Def 按值快照、状态先推进完：发奖/剧情挂钩/广播的监听方可能接新
	// 任务改 QuestStates（重分配），此后不再持有 State/DefPtr 引用。
	const FLDQuestDef Def = *DefPtr;
	// 上交成本先原子扣除再发奖：扣不齐（或无背包组件）交付失败，
	// 停在 ReadyToTurnIn 不发奖，玩家补齐物资后可再交付
	if (!Def.TurnInCosts.IsEmpty())
	{
		ULDInventoryComponent* Inv = GetInventory();
		if (!Inv || !Inv->ConsumeItems(Def.TurnInCosts)) return false;
	}
	// 扣物广播的监听方可能改 QuestStates，按 Id 现查再推进状态；
	// 状态已被嵌套调用改走则不再重复发奖（成本已扣的极端竞态：
	// 监听方在扣物回调里交付同一任务才会发生，交付入口无此路径，
	// 宁可少发不双发）
	State = FindState(QuestId);
	if (!State || State->Status != ELDQuestStatus::ReadyToTurnIn) return false;
	State->Status = ELDQuestStatus::Completed;
	GrantRewards(Def);
	ApplyStoryHooks(Def);
	ULDSaveSubsystem::MarkDirty(GetWorld());
	OnQuestCompleted.Broadcast(QuestId);
	OnQuestUpdated.Broadcast(QuestId);
	AutoAcceptMainQuests(); // 前置完成，解锁下一段主线
	return true;
}

void ULDQuestComponent::GrantRewards(const FLDQuestDef& Def)
{
	if (ULDInventoryComponent* Inv = GetInventory()) Inv->GrantItems(Def.Rewards);
}

void ULDQuestComponent::ApplyStoryHooks(const FLDQuestDef& Def)
{
	// 先按值快照计数器增量与链 Id 再逐个外部调用：AddCounter 的监听方
	// 可能接任务/改状态，不迭代 Def 内部容器、不跨调用持有其引用；
	// Story 用弱指针，每次调用前验活（回调里 Owner 可能被销毁）。
	const TMap<FName, int32> CounterDeltas = Def.CounterDeltasOnComplete;
	const FName NpcChainId = Def.NpcChainId;
	AActor* Owner = GetOwner();
	if (!Owner) return;
	TWeakObjectPtr<ULDStoryComponent> Story =
		Owner->FindComponentByClass<ULDStoryComponent>();
	for (const TPair<FName, int32>& Pair : CounterDeltas)
	{
		if (ULDStoryComponent* StoryPtr = Story.Get())
		{
			StoryPtr->AddCounter(Pair.Key, Pair.Value);
		}
		else
		{
			return;
		}
	}
	if (!NpcChainId.IsNone())
	{
		if (ULDStoryComponent* StoryPtr = Story.Get())
		{
			StoryPtr->AdvanceNpcChain(NpcChainId);
		}
	}
}

bool ULDQuestComponent::CheckQuestCompletion(FName QuestId, FLDQuestDef Def,
	TArray<FLDPendingQuestEvent>& OutEvents)
{
	// 按 Id 现查状态且只在无外部调用的窗口内使用指针：发奖/剧情挂钩
	// 的监听方可能接新任务使 QuestStates 重分配，外部调用后绝不回头
	// 碰 State。状态非 Active（如已被嵌套调用完成/重开）直接跳过，
	// 防止重复发奖。
	FLDQuestState* State = FindState(QuestId);
	if (!State || State->Status != ELDQuestStatus::Active) return false;
	for (const FLDQuestObjectiveState& O : State->Objectives)
	{
		if (!O.bDone) return false;
	}
	const bool bAutoComplete = Def.bAutoComplete;
	State->Status = bAutoComplete
		? ELDQuestStatus::Completed
		: ELDQuestStatus::ReadyToTurnIn;
	State = nullptr; // 此后只用按值快照的 QuestId/Def
	if (bAutoComplete)
	{
		GrantRewards(Def);
		ApplyStoryHooks(Def);
		OutEvents.Add(FLDPendingQuestEvent{ ELDPendingQuestEvent::Completed, QuestId });
	}
	OutEvents.Add(FLDPendingQuestEvent{ ELDPendingQuestEvent::Updated, QuestId });
	return bAutoComplete; // 仅自动完成才需要解锁下一段主线（同原口径）
}

void ULDQuestComponent::BroadcastPendingQuestEvents(
	const TArray<FLDPendingQuestEvent>& Events)
{
	// 逐条按值取出再广播：监听方回调里接/交付/重开任务改 QuestStates，
	// 甚至嵌套触发新的 AdvanceObjectives，都不影响这份本地快照列表。
	for (const FLDPendingQuestEvent Event : Events)
	{
		if (Event.Kind == ELDPendingQuestEvent::Completed)
		{
			OnQuestCompleted.Broadcast(Event.QuestId);
		}
		else
		{
			OnQuestUpdated.Broadcast(Event.QuestId);
		}
	}
}

void ULDQuestComponent::AdvanceObjectives(ELDObjectiveType Type, FName TargetId, int32 Count,
	FName AltTargetId)
{
	// 先按值快照本次事件开始时 Active 的任务 Id：推进/发奖/广播期间
	// 监听方新接的任务不吃这次事件（事件发生时它还没接），且全程不
	// 在迭代 QuestStates 时广播，避免数组重分配导致迭代失效。
	TArray<FName> CandidateIds;
	CandidateIds.Reserve(QuestStates.Num());
	for (const FLDQuestState& State : QuestStates)
	{
		if (State.Status == ELDQuestStatus::Active)
		{
			CandidateIds.Add(State.QuestId);
		}
	}

	// 状态推进阶段：逐个任务按 Id 现查状态（前一个任务的发奖/剧情
	// 回调可能已改动数组），只收集待广播快照，不立即广播。
	// 顺序目标：只推进每个任务第一个未完成目标，避免「先杀怪后采集」跳步刷进度
	TArray<FLDPendingQuestEvent> PendingEvents;
	bool bAnyAutoCompleted = false;
	for (const FName QuestId : CandidateIds)
	{
		FLDQuestState* State = FindState(QuestId);
		if (!State || State->Status != ELDQuestStatus::Active) continue;
		const FLDQuestDef* DefPtr = FindDef(QuestId);
		if (!DefPtr) continue;
		// Def 按值快照：完成检查要跨发奖等外部调用，不能持有表内引用。
		const FLDQuestDef Def = *DefPtr;
		bool bAdvanced = false;
		for (int32 i = 0; i < Def.Objectives.Num() && i < State->Objectives.Num(); ++i)
		{
			if (State->Objectives[i].bDone) continue;
			const FLDQuestObjectiveDef& Obj = Def.Objectives[i];
			const bool bMatch = Obj.Type == Type
				&& (Obj.TargetId.IsNone() || Obj.TargetId == TargetId || Obj.TargetId == AltTargetId);
			if (bMatch)
			{
				State->Objectives[i].Progress += Count;
				if (State->Objectives[i].Progress >= Obj.RequiredCount)
				{
					State->Objectives[i].Progress = Obj.RequiredCount;
					State->Objectives[i].bDone = true;
				}
				bAdvanced = true;
			}
			break; // 只看第一个未完成目标
		}
		State = nullptr; // 此后只用 QuestId/Def 快照
		if (!bAdvanced) continue;
		PendingEvents.Add(FLDPendingQuestEvent{ ELDPendingQuestEvent::Updated, QuestId });
		if (CheckQuestCompletion(QuestId, Def, PendingEvents))
		{
			bAnyAutoCompleted = true;
		}
	}

	if (PendingEvents.IsEmpty()) return;
	ULDSaveSubsystem::MarkDirty(GetWorld());
	// 广播阶段：全部状态已推进完，监听方在此接新任务/改数组都安全。
	BroadcastPendingQuestEvents(PendingEvents);
	if (bAnyAutoCompleted)
	{
		AutoAcceptMainQuests(); // 前置完成，解锁下一段主线
	}
}

// ---- 事件入口 ----

void ULDQuestComponent::NotifyGathered(FName ItemId, int32 Count)
{
	// 先快照当日标识：AdvanceObjectives 广播的监听方可能结算/开启
	// 新一天，事件只记到发生当天的曙光一日，不串到新一天。
	const int32 DayCountAtEvent = DawnDay.DayCount;
	AdvanceObjectives(ELDObjectiveType::Gather, ItemId, Count);
	if (DawnDay.DayCount == DayCountAtEvent
		&& DawnDay.Phase == ELDDawnDayPhase::Gather)
	{
		DawnDay.Gathered += Count;
		AdvanceDawnDay(Count);
	}
}

void ULDQuestComponent::NotifyCrafted(FName RecipeId, FName OutputItemId, int32 Count)
{
	const int32 DayCountAtEvent = DawnDay.DayCount;
	AdvanceObjectives(ELDObjectiveType::Craft, RecipeId, Count, OutputItemId);
	if (DawnDay.DayCount == DayCountAtEvent
		&& DawnDay.Phase == ELDDawnDayPhase::Craft)
	{
		DawnDay.Crafted += Count;
		AdvanceDawnDay(Count);
	}
}

void ULDQuestComponent::NotifyKilled(FName InfectedType)
{
	const int32 DayCountAtEvent = DawnDay.DayCount;
	AdvanceObjectives(ELDObjectiveType::Kill, InfectedType, 1);
	if (AActor* Owner = GetOwner())
	{
		if (ULDStoryComponent* Story = Owner->FindComponentByClass<ULDStoryComponent>())
		{
			Story->AddCounter(TEXT("InfectedKilled"), 1);
		}
	}
	if (DawnDay.DayCount == DayCountAtEvent
		&& DawnDay.Phase == ELDDawnDayPhase::Clear)
	{
		DawnDay.Killed += 1;
		AdvanceDawnDay(1);
	}
}

void ULDQuestComponent::NotifyBuilt(FName PieceId)
{
	AdvanceObjectives(ELDObjectiveType::Build, PieceId, 1);
}

void ULDQuestComponent::NotifyReached(FName LocationTag)
{
	AdvanceObjectives(ELDObjectiveType::Reach, LocationTag, 1);
}

void ULDQuestComponent::NotifyReturnedToCamp()
{
	const int32 DayCountAtEvent = DawnDay.DayCount;
	AdvanceObjectives(ELDObjectiveType::ReturnToCamp, NAME_None, 1);
	// 广播监听方若已结算/开启新一天，不再重复结算新一天。
	if (DawnDay.DayCount == DayCountAtEvent
		&& DawnDay.Phase == ELDDawnDayPhase::Return)
	{
		SettleDawnDay();
	}
}

// ---- 曙光一日 ----

void ULDQuestComponent::StartDawnDay(int32 DayCount)
{
	if (DawnDay.DayCount == DayCount && DawnDay.Phase != ELDDawnDayPhase::NotStarted
		&& DawnDay.Phase != ELDDawnDayPhase::Settled)
	{
		return; // 同一天不重复开
	}
	DawnDay = FLDDawnDayState();
	DawnDay.DayCount = DayCount;
	// 目标随天数缓慢缩放（骨架数值，真机手玩后调）
	DawnDay.GatherTarget = 15 + DayCount * 5;
	DawnDay.CraftTarget = 2 + DayCount / 2;
	DawnDay.KillTarget = 3 + DayCount;
	// 叙事理由 Id（文案走文本表）：Story.md §1.4 只给夜袭成因、未给 Reason Id，
	// 以下 Id 为本批按定稿成因定的口径（趋温聚集/入夜孢子活性回升/雨夜尘暴夜）；
	// DawnReason_* 为「曙光一日」日常理由，非 Story.md 剧情 Id。按天轮换，
	// 章节/天气联动（尘暴夜概率等）待昼夜系统接入后在此映射。
	static const FName DawnReasons[] = {
		TEXT("DawnReason_Stockpile"), TEXT("DawnReason_RepairCamp"),
		TEXT("DawnReason_ClearRoad"), TEXT("DawnReason_FindSupplies") };
	static const FName RaidReasons[] = {
		TEXT("NightRaid_HeatSeeking"), TEXT("NightRaid_SporeSurge"),
		TEXT("NightRaid_DustStorm") };
	DawnDay.DawnDayReasonId = DawnReasons[(DayCount - 1) % UE_ARRAY_COUNT(DawnReasons)];
	DawnDay.NightRaidReasonId = RaidReasons[(DayCount - 1) % UE_ARRAY_COUNT(RaidReasons)];
	DawnDay.Phase = ELDDawnDayPhase::Gather;
	const ELDDawnDayPhase PhaseSnapshot = DawnDay.Phase;
	// 每日委托黎明同序刷新（过期清除+生成今日 3 条），排在阶段
	// 广播之前：监听方在 PhaseChanged 回调里开任务面板即见新委托。
	// 锚点守卫在 Ensure 内，同日重复开天不重刷（见其注释）
	EnsureDailyCommissions(DayCount);
	ULDSaveSubsystem::MarkDirty(GetWorld());
	OnDawnDayPhaseChanged.Broadcast(PhaseSnapshot);
}

void ULDQuestComponent::AdvanceDawnDay(int32 ProgressDelta)
{
	// 先快照被推进阶段的进度：跨阶段后 DawnDay.Phase 已是下一阶段，
	// 进度广播参数仍须对应本次增量所属阶段（UI 逐次刷 x/y 靠它）。
	const ELDDawnDayPhase ProgressPhase = DawnDay.Phase;
	int32 ProgressCurrent = 0;
	int32 ProgressTarget = 0;
	switch (ProgressPhase)
	{
	case ELDDawnDayPhase::Gather:
		ProgressCurrent = DawnDay.Gathered; ProgressTarget = DawnDay.GatherTarget; break;
	case ELDDawnDayPhase::Craft:
		ProgressCurrent = DawnDay.Crafted; ProgressTarget = DawnDay.CraftTarget; break;
	case ELDDawnDayPhase::Clear:
		ProgressCurrent = DawnDay.Killed; ProgressTarget = DawnDay.KillTarget; break;
	default: break;
	}
	ELDDawnDayPhase Next = DawnDay.Phase;
	if (DawnDay.Phase == ELDDawnDayPhase::Gather && DawnDay.Gathered >= DawnDay.GatherTarget)
		Next = ELDDawnDayPhase::Craft;
	else if (DawnDay.Phase == ELDDawnDayPhase::Craft && DawnDay.Crafted >= DawnDay.CraftTarget)
		Next = ELDDawnDayPhase::Clear;
	else if (DawnDay.Phase == ELDDawnDayPhase::Clear && DawnDay.Killed >= DawnDay.KillTarget)
		Next = ELDDawnDayPhase::Return;
	const bool bPhaseChanged = (Next != DawnDay.Phase);
	if (bPhaseChanged)
	{
		DawnDay.Phase = Next;
	}
	ULDSaveSubsystem::MarkDirty(GetWorld());
	if (ProgressDelta != 0)
	{
		// 状态已全部推进完再广播（同任务事件口径）：监听方回调里
		// 结算/开启新一天不影响本次按值快照参数。
		OnDawnDayProgressChanged.Broadcast(ProgressPhase, ProgressCurrent, ProgressTarget);
	}
	if (bPhaseChanged)
	{
		// Next 为按值快照：监听方回调里改 DawnDay 不影响本次广播参数。
		OnDawnDayPhaseChanged.Broadcast(Next);
	}
}

void ULDQuestComponent::SettleDawnDay()
{
	// 评分：基础 100 + 各阶段超额（上限各 +50）
	auto Over = [](int32 Got, int32 Target)
	{
		return Target > 0 ? FMath::Min(50, FMath::Max(0, (Got - Target) * 50 / Target)) : 0;
	};
	DawnDay.Score = 100 + Over(DawnDay.Gathered, DawnDay.GatherTarget)
		+ Over(DawnDay.Crafted, DawnDay.CraftTarget)
		+ Over(DawnDay.Killed, DawnDay.KillTarget);
	DawnDay.Phase = ELDDawnDayPhase::Settled;
	++TotalDawnDaysSettled;
	// 先按值快照结算结果与奖励再做外部调用/广播：剧情计数、发奖与
	// 广播的监听方可能开启新一天改写 DawnDay，结算参数不能被串改
	// （原实现 OnDawnDaySettled 在阶段广播后现读 DawnDay，正有此患）。
	const int32 SettledDayCount = DawnDay.DayCount;
	const int32 SettledScore = DawnDay.Score;
	const ELDDawnDayPhase SettledPhase = DawnDay.Phase;
	const TArray<FLDItemAmount> Rewards = {
		FLDItemAmount(TEXT("CookedFood"), 1),
		FLDItemAmount(TEXT("CleanWater"), 1),
		FLDItemAmount(TEXT("Scrap"), 5 + SettledScore / 25),
	};
	if (AActor* Owner = GetOwner())
	{
		TWeakObjectPtr<ULDStoryComponent> Story =
			Owner->FindComponentByClass<ULDStoryComponent>();
		if (ULDStoryComponent* StoryPtr = Story.Get())
		{
			StoryPtr->AddCounter(TEXT("DawnDaysSettled"), 1);
		}
		if (ULDStoryComponent* StoryPtr = Story.Get())
		{
			StoryPtr->SetCounter(TEXT("DaysSurvived"), SettledDayCount);
		}
	}
	if (ULDInventoryComponent* Inv = GetInventory())
	{
		Inv->GrantItems(Rewards);
	}
	ULDSaveSubsystem::MarkDirty(GetWorld());
	OnDawnDayPhaseChanged.Broadcast(SettledPhase);
	OnDawnDaySettled.Broadcast(SettledDayCount, SettledScore);
}

// ---- 存档 ----

FLDQuestSaveData ULDQuestComponent::ExportState() const
{
	FLDQuestSaveData Data;
	Data.Quests = QuestStates;
	Data.DawnDay = DawnDay;
	Data.TotalDawnDaysSettled = TotalDawnDaysSettled;
	Data.DailyCommissionDay = DailyCommissionDay;
	return Data;
}

void ULDQuestComponent::ImportState(const FLDQuestSaveData& Data)
{
	QuestStates = Data.Quests;
	DawnDay = Data.DawnDay;
	TotalDawnDaysSettled = Data.TotalDawnDaysSettled;
	// 旧档 <v23 的 DailyCommissionDay 是默认 0：存档子系统在读入
	// 版本 <23 时于 Import 后调 RestoreDailyCommissionDayForLegacyLoad
	// 写回会话锚点，此处照单全收不自行猜版本（同其他组件口径：
	// 版本守卫在恢复侧）。定义缓存失效，按新锚点懒重建
	DailyCommissionDay = Data.DailyCommissionDay;
	DailyCommissionDefs.Reset();
	DailyCommissionDefsDay = 0;
}

void ULDQuestComponent::ExportToSave(ULDSaveGameEx* Save) const
{
	if (Save) Save->QuestData = ExportState();
}

void ULDQuestComponent::ImportFromSave(const ULDSaveGameEx* Save)
{
	if (Save) ImportState(Save->QuestData);
}

// ---- 每日委托 ----

FName ULDQuestComponent::DailyCommissionId(int32 SlotIndex)
{
	static const FName Ids[] = {
		TEXT("DailyCommission_1"), TEXT("DailyCommission_2"),
		TEXT("DailyCommission_3") };
	return (SlotIndex >= 0 && SlotIndex < UE_ARRAY_COUNT(Ids))
		? Ids[SlotIndex] : NAME_None;
}

bool ULDQuestComponent::IsDailyCommissionId(FName QuestId)
{
	return QuestId == DailyCommissionId(0)
		|| QuestId == DailyCommissionId(1)
		|| QuestId == DailyCommissionId(2);
}

const FLDQuestDef* ULDQuestComponent::FindDailyCommissionDef(FName QuestId) const
{
	if (DailyCommissionDay <= 0 || !IsDailyCommissionId(QuestId)) return nullptr;
	if (DailyCommissionDefsDay != DailyCommissionDay
		|| DailyCommissionDefs.Num() != 3)
	{
		// 按锚点天数确定性重生成（读档后首次查询走这里，定义不落盘）
		DailyCommissionDefs = BuildDailyCommissionDefs(DailyCommissionDay);
		DailyCommissionDefsDay = DailyCommissionDay;
	}
	for (int32 Slot = 0; Slot < 3; ++Slot)
	{
		if (DailyCommissionId(Slot) == QuestId)
		{
			return &DailyCommissionDefs[Slot];
		}
	}
	return nullptr;
}

bool ULDQuestComponent::EnsureDailyCommissions(int32 DayCount)
{
	// 锚点已是当日或更新：同日重复黎明边沿/读档恢复/调试回跳都不
	// 重刷——已完成槽位状态保留，同日不能靠重刷再接一遍刷奖励
	if (DayCount < 1 || DailyCommissionDay >= DayCount) return false;
	// 过期清除：旧槽位无论未接/进行中/待交付/已完成一律移除，
	// 未完成不惩罚、不发奖（次日黎明即失效，口径见头文件）
	QuestStates.RemoveAll([](const FLDQuestState& State)
	{
		return IsDailyCommissionId(State.QuestId);
	});
	DailyCommissionDay = DayCount;
	DailyCommissionDefs = BuildDailyCommissionDefs(DayCount);
	DailyCommissionDefsDay = DayCount;
	ULDSaveSubsystem::MarkDirty(GetWorld());
	// 状态已全部落定再广播（同任务事件口径）：先逐槽 Updated 让
	// 任务面板/追踪刷新，再广播刷新事件转 Toast
	for (int32 Slot = 0; Slot < 3; ++Slot)
	{
		OnQuestUpdated.Broadcast(DailyCommissionId(Slot));
	}
	OnDailyCommissionsRefreshed.Broadcast(DayCount);
	return true;
}

void ULDQuestComponent::RestoreDailyCommissionDayForLegacyLoad(int32 DayCount)
{
	// 只抬不降：会话锚点比旧档默认 0 新才写回；任务状态不动，
	// 今日委托以 Available 出现（旧档无槽位状态），可正常接取
	if (DayCount > DailyCommissionDay)
	{
		DailyCommissionDay = DayCount;
		DailyCommissionDefs.Reset();
		DailyCommissionDefsDay = 0;
	}
}

TArray<FLDQuestDef> ULDQuestComponent::BuildDailyCommissionDefs(int32 DayCount)
{
	// 模板池：采集/击杀/上交各一类、每类多模板按天种子抽一。
	// 采集物品只用采集节点真产出的资源（LDGatherable ResourceName
	// 口径 Wood/Stone/Scrap/Herb/Fiber），击杀不限物种（TargetId
	// 空=任意感染者，防稀有物种卡死委托），上交走 TurnInCosts
	// 交付扣物（背包已有库存可直接交，不要求重新采集）。
	// 目标量随天数小幅增长封顶（ScaleDay 钳 [1,20] 同夜袭奖励
	// 口径，20 天后不再涨，防后期通胀与溢出）；奖励旧世币+材料。
	struct FTemplate
	{
		const TCHAR* Title;
		const TCHAR* ItemId;      // 采集/上交物品，击杀为空
		const TCHAR* ItemName;    // 文案用中文名（与物品定义表一致）
		int32 BaseCount;
		int32 CapCount;
		int32 DaysPerStep;        // 每 N 天目标 +1
		const TCHAR* RewardItemId;
		int32 RewardBaseCount;
	};
	static const FTemplate GatherPool[] = {
		{ TEXT("添柴备料"), TEXT("Wood"),  TEXT("木材"), 12, 24, 2, TEXT("Scrap"), 4 },
		{ TEXT("垒墙石料"), TEXT("Stone"), TEXT("石头"), 10, 20, 2, TEXT("Wood"),  5 },
		{ TEXT("回收废铁"), TEXT("Scrap"), TEXT("废铁"), 10, 22, 2, TEXT("Plank"), 3 },
		{ TEXT("采药备药"), TEXT("Herb"),  TEXT("草药"),  6, 14, 3, TEXT("Fiber"), 4 },
		{ TEXT("收集纤维"), TEXT("Fiber"), TEXT("纤维"),  8, 18, 2, TEXT("Herb"),  3 },
	};
	static const FTemplate KillPool[] = {
		{ TEXT("清剿营地周边"), TEXT(""), TEXT(""), 4, 10, 3, TEXT("Scrap"), 5 },
		{ TEXT("巡逻清剿"),     TEXT(""), TEXT(""), 5, 12, 3, TEXT("Wood"),  6 },
		{ TEXT("压制感染者"),   TEXT(""), TEXT(""), 6, 12, 4, TEXT("Stone"), 5 },
	};
	static const FTemplate TurnInPool[] = {
		{ TEXT("上交木材"), TEXT("Wood"),  TEXT("木材"), 10, 20, 2, TEXT("Scrap"), 4 },
		{ TEXT("上交石料"), TEXT("Stone"), TEXT("石头"),  8, 16, 2, TEXT("Wood"),  5 },
		{ TEXT("上交废铁"), TEXT("Scrap"), TEXT("废铁"),  8, 18, 2, TEXT("Plank"), 3 },
		{ TEXT("上交草药"), TEXT("Herb"),  TEXT("草药"),  5, 12, 3, TEXT("Bandage"), 1 },
		{ TEXT("上交木板"), TEXT("Plank"), TEXT("木板"),  6, 14, 3, TEXT("Scrap"), 5 },
	};

	const int32 ScaleDay = FMath::Clamp(DayCount, 1, 20);
	// 确定性种子（xorshift32，只依赖天数）：同日读档/重生成结果
	// 恒一致，不用全局随机源（读档前后委托内容不许变）
	uint32 RngState = static_cast<uint32>(DayCount) * 2654435761u + 2246822519u;
	auto NextIndex = [&RngState](int32 PoolSize)
	{
		RngState ^= RngState << 13;
		RngState ^= RngState >> 17;
		RngState ^= RngState << 5;
		return static_cast<int32>(RngState % static_cast<uint32>(PoolSize));
	};
	auto ScaledCount = [ScaleDay](const FTemplate& T)
	{
		return FMath::Min(T.CapCount,
			T.BaseCount + (ScaleDay - 1) / FMath::Max(1, T.DaysPerStep));
	};
	auto MakeDef = [ScaleDay](const FTemplate& T)
	{
		FLDQuestDef Q;
		Q.Title = FText::FromString(FString::Printf(
			TEXT("每日委托·%s"), T.Title));
		Q.Type = ELDQuestType::Daily;
		Q.bRepeatable = false; // 同日完成不可再接，次日刷新才有新委托
		Q.Rewards = {
			FLDItemAmount(LDItems::OldCoinItemId(), 8 + ScaleDay / 2),
			FLDItemAmount(FName(T.RewardItemId),
				T.RewardBaseCount + ScaleDay / 5),
		};
		return Q;
	};

	TArray<FLDQuestDef> Defs;
	Defs.Reserve(3);
	// 槽位 1：采集（NotifyGathered 推进，达成自动发奖）
	{
		const FTemplate& T = GatherPool[NextIndex(UE_ARRAY_COUNT(GatherPool))];
		const int32 Count = ScaledCount(T);
		FLDQuestDef Q = MakeDef(T);
		Q.bAutoComplete = true;
		FLDQuestObjectiveDef Obj;
		Obj.Type = ELDObjectiveType::Gather;
		Obj.TargetId = FName(T.ItemId);
		Obj.RequiredCount = Count;
		Obj.Description = FText::FromString(FString::Printf(
			TEXT("采集%s x%d"), T.ItemName, Count));
		Q.Objectives = { Obj };
		Defs.Add(Q);
	}
	// 槽位 2：击杀（NotifyKilled 推进，达成自动发奖）
	{
		const FTemplate& T = KillPool[NextIndex(UE_ARRAY_COUNT(KillPool))];
		const int32 Count = ScaledCount(T);
		FLDQuestDef Q = MakeDef(T);
		Q.bAutoComplete = true;
		FLDQuestObjectiveDef Obj;
		Obj.Type = ELDObjectiveType::Kill;
		Obj.TargetId = NAME_None; // 任意感染者
		Obj.RequiredCount = Count;
		Obj.Description = FText::FromString(FString::Printf(
			TEXT("击杀感染者 x%d"), Count));
		Q.Objectives = { Obj };
		Defs.Add(Q);
	}
	// 槽位 3：上交（回营进 ReadyToTurnIn，任务面板交付时扣物发奖；
	// 已在营地内接取需先离营再回营触发回营事件，同既有回营目标口径）
	{
		const FTemplate& T = TurnInPool[NextIndex(UE_ARRAY_COUNT(TurnInPool))];
		const int32 Count = ScaledCount(T);
		FLDQuestDef Q = MakeDef(T);
		Q.bAutoComplete = false;
		FLDQuestObjectiveDef Obj;
		Obj.Type = ELDObjectiveType::ReturnToCamp;
		Obj.TargetId = NAME_None;
		Obj.RequiredCount = 1;
		Obj.Description = FText::FromString(FString::Printf(
			TEXT("回营上交%s x%d（交付时扣除）"), T.ItemName, Count));
		Q.Objectives = { Obj };
		Q.TurnInCosts = { FLDItemAmount(FName(T.ItemId), Count) };
		Defs.Add(Q);
	}
	return Defs;
}

void ULDQuestComponent::NotifyNightRaidSurvived()
{
	// 夜袭存活结算（黎明由 ALDDayNightCycle 调用，一夜一次的防重
	// 在调用方，见头文件）：记录存活、写入剧情计数器，并发放存活
	// 奖励。奖励基础量随天数缩放（同曙光一日目标的缩放口径，
	// 骨架数值真机手玩后调）：废铁 8+2×天、旧世币 5+天，天数
	// 钳到 [1,20]——20 天后基础量不再涨，防后期通胀与溢出。
	// 结算时 DawnDay 已是黎明新一天（StartDawnDay 先行），天数
	// 即「熬过第几夜+1」量级；曙光一日未开启时 DayCount=0，
	// 钳到 1 按第一夜基础量发，不因闭环关闭丢奖励。
	// 繁荣度夜袭倍率在此乘入（ULDCampProsperityComponent 现表
	// L1~L5 = 1.00/1.10/1.25/1.40/1.60）：向上取整（同游商
	// 结算 CeilToInt 先例，小额奖励不被取整吃掉），单项封顶
	// 999 防溢出；倍率钳 [1.0,2.0] 防误配（现表最高 1.6，
	// 下限 1 保证奖励不被倍率扣减）。无繁荣度组件倍率=1，
	// 发放量即基础量。倍率只作用于本次结算这一份清单。
	DawnDay.bNightRaidSurvived = true;
	const int32 SettledDayCount = DawnDay.DayCount;
	const int32 ScaleDay = FMath::Clamp(SettledDayCount, 1, 20);
	float Multiplier = 1.f;
	if (AActor* Owner = GetOwner())
	{
		if (const ULDCampProsperityComponent* Prosperity =
			Owner->FindComponentByClass<ULDCampProsperityComponent>())
		{
			Multiplier = FMath::Clamp(
				Prosperity->GetNightRaidRewardMultiplier(), 1.f, 2.f);
		}
	}
	auto Scaled = [Multiplier](int32 BaseCount)
	{
		return FMath::Min(999,
			FMath::CeilToInt(static_cast<float>(BaseCount) * Multiplier));
	};
	// 先按值快照奖励清单再做外部调用/广播（同 SettleDawnDay
	// 口径）：发奖与监听方回调改写 DawnDay 不串改本次结算。
	const TArray<FLDItemAmount> Rewards = {
		FLDItemAmount(LDItems::ScrapItemId(), Scaled(8 + 2 * ScaleDay)),
		FLDItemAmount(LDItems::OldCoinItemId(), Scaled(5 + ScaleDay)),
	};
	if (AActor* Owner = GetOwner())
	{
		if (ULDStoryComponent* Story = Owner->FindComponentByClass<ULDStoryComponent>())
		{
			Story->AddCounter(TEXT("NightRaidsSurvived"), 1);
		}
	}
	if (ULDInventoryComponent* Inv = GetInventory())
	{
		Inv->GrantItems(Rewards); // 装不下进 PendingOverflow，不丢失
	}
	ULDSaveSubsystem::MarkDirty(GetWorld());
	UE_LOG(LogTemp, Log,
		TEXT("[LastDawn][NightRaid] 存活奖励已发放：废铁 x%d、旧世币 x%d（繁荣度倍率 x%.2f）"),
		Rewards[0].Count, Rewards[1].Count, Multiplier);
	OnNightRaidSurvivedReward.Broadcast(SettledDayCount, Multiplier, Rewards);
}

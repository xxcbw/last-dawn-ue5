#pragma once
#include "CoreMinimal.h"
#include "Components/ActorComponent.h"
#include "Engine/DataTable.h"
#include "Systems/LDSystemSaveData.h"
#include "Systems/LDSystemSerializable.h"
#include "LDStoryComponent.generated.h"

// ============================================================================
// 剧情进度组件（背景故事挂钩层）——与 Docs/Story.md 定稿一一对应：
//   Story.md §1「长夜事件」      -> 本组件只存进度与计数，不存文案（文案走文本表）
//   Story.md §2「八大区域」      -> RegionId 取 ZONE_CAMP/RUIN/FOREST/RIVER/
//                                   FACTORY/HOSPITAL/STATION/CORE，碎片按区统计
//   Story.md §3.1「六章主线」    -> 章节 Id CH1~CH6（醒在灰里/水与林子/熔炉不熄/
//                                   静默病房/终点站/最后曙光），CurrentChapter 推进
//   Story.md §3.2/§3.3「三结局」 -> 判定变量名与 Story.md 一致（snake_case 计数器）：
//                                   chapter / camp_defense_level(0~5) /
//                                   camp_population / npc_bond_total(0~25) /
//                                   zones_cleared(0~7) / fragments_found(0~40) /
//                                   antibody_sample / train_repaired / signal_sent
//                                   （bool 以计数器 0/1 表达）/ mother_choice
//                                   （ELDMotherChoice 以计数器编码：0 None、
//                                   1 Leave、2 Seal、3 Destroy；终局抉择 UI
//                                   ULDEndingChoiceWidget 经 SetMotherChoice 写入，
//                                   CH6 终局由 ResolveFinaleEnding 权威判定）；
//                                   antibody_sample 的 CH4 抉择另以计数器
//                                   antibody_choice 编码（ELDAntibodyChoice：
//                                   0 None、1 TakeSample、2 DestroyStrain；
//                                   Story.md §3.2 未列此变量，为本批编码载体，
//                                   抉择 UI ULDAntibodyChoiceWidget 经
//                                   SetAntibodyChoice 写入，顺序语义见该函数）
//   Story.md §4「5 营地 NPC」    -> NPC_SHEN 沈伯 / NPC_TANG 阿棠 / NPC_CHUI 老锤 /
//                                   NPC_LIN 林晚 / NPC_MAN 小满，各 5 环委托链，
//                                   好感（Affinity）每环 +1、上限 5（§4 口径）
//   Story.md §5「环境叙事碎片」  -> FRAG_01~FRAG_40（电台录音 10/遗留信件 12/
//                                   墙面涂鸦 10/旧广告牌 8），内置默认表按 §5.1
//                                   埋点建议落区；Story.md 未逐件编号，编号顺序
//                                   为本批按类别定的口径，填 DataTable 可覆盖
//   Story.md §1.4「夜袭理由」    -> FLDDawnDayState 的 ReasonId 字段（任务组件）
// 内置默认表即定稿口径；DataTable 填表后优先用表，行名须与上述 Id 一致。
// 存档迁移：工程尚未发布、无真实玩家存档，旧占位 Id 直接废弃不做映射
// （历史占位清单见 Systems/README.md「与 Docs/Story.md 的对应关系」）。
// 事件驱动，不 Tick。
// ============================================================================

// 章节定义（DataTable 行，行名 CH1~CH6）
USTRUCT(BlueprintType)
struct LASTDAWN_API FLDChapterDef : public FTableRowBase
{
	GENERATED_BODY()
	UPROPERTY(EditAnywhere, BlueprintReadWrite) FText Title;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, meta = (ClampMin = "1", ClampMax = "6"))
	int32 ChapterIndex = 1;
	// 本章主线任务（全部完成 -> 可推进下一章）
	UPROPERTY(EditAnywhere, BlueprintReadWrite) TArray<FName> MainQuestIds;
	// 进入本章的计数器门槛（可空）
	UPROPERTY(EditAnywhere, BlueprintReadWrite) TMap<FName, int32> RequiredCounters;
};

// 结局定义（DataTable 行，行名 ENDING_A/B/C；Story.md §3.3 只给 A/B/C 字母，
// ENDING_ 前缀为本批定的 Id 口径）：
//   ENDING_A「光熄了」/ ENDING_B「光守住了」/ ENDING_C「光传出去了」。
// 本结构体只能表达「计数器 >= 阈值全部满足」；§3.3 的 OR 触发（结局 A 三条任一）、
// 降级（选 SEAL 不达标降 A、选 DESTROY 条件不全按 camp_population 落 B 变体/A）
// 与终局防守战失败（篝火血量归零）不在表内，由 ResolveFinaleEnding 在 CH6
// 终局触发点按 §3.3 顺序权威判定并调 AchieveEnding；GetEligibleEndings 只作
// 「曙光清单」式预判展示（注意默认表 B 用 mother_choice>=2，DESTROY 也会被
// 预判进 B，预判结果不可当终局结论）。
USTRUCT(BlueprintType)
struct LASTDAWN_API FLDEndingDef : public FTableRowBase
{
	GENERATED_BODY()
	UPROPERTY(EditAnywhere, BlueprintReadWrite) FText Title;
	// 计数器 >= 阈值全部满足才可达成；键名即 Story.md §3.2 变量名
	// （如 fragments_found>=28、npc_bond_total>=18、mother_choice>=3 即 DESTROY）
	UPROPERTY(EditAnywhere, BlueprintReadWrite) TMap<FName, int32> RequiredCounters;
	// 优先级：多结局同时满足时取最高（真结局 C 最高、保底结局 A 最低）
	UPROPERTY(EditAnywhere, BlueprintReadWrite) int32 Priority = 0;
};

// NPC 个人委托链定义（DataTable 行，行名即 NpcId：NPC_SHEN/TANG/CHUI/LIN/MAN）
USTRUCT(BlueprintType)
struct LASTDAWN_API FLDNpcChainDef : public FTableRowBase
{
	GENERATED_BODY()
	UPROPERTY(EditAnywhere, BlueprintReadWrite) FText DisplayName;
	// 有序委托任务 Id（每人 5 环，见 LDQuestComponent 默认表），逐环解锁
	// （任务定义里 NpcChainId 填本 NpcId）
	UPROPERTY(EditAnywhere, BlueprintReadWrite) TArray<FName> QuestIds;
	// 每环好感增量：Story.md §4 好感 0~5 级、5 环链，故默认表填 1（满链 = 5 级）；
	// 同步累入计数器 npc_bond_total（5 人总和上限 25，结局 C 需 >=18）
	UPROPERTY(EditAnywhere, BlueprintReadWrite) int32 AffinityPerStage = 1;
};

// 环境叙事碎片定义（DataTable 行，行名 FRAG_01~FRAG_40）
USTRUCT(BlueprintType)
struct LASTDAWN_API FLDLoreFragmentDef : public FTableRowBase
{
	GENERATED_BODY()
	UPROPERTY(EditAnywhere, BlueprintReadWrite) FText Title;
	UPROPERTY(EditAnywhere, BlueprintReadWrite) FName RegionId = NAME_None; // ZONE_ 八大区域之一
	UPROPERTY(EditAnywhere, BlueprintReadWrite) int32 ChapterIndex = 1;    // 最早可收集章节（随区域解锁）
};

// 终局抉择（Story.md §3.2 mother_choice / §3.3）：数值即计数器 mother_choice
// 的编码，与既有默认结局表阈值一致（Leave=1 / Seal=2 / Destroy=3），勿改序。
UENUM(BlueprintType)
enum class ELDMotherChoice : uint8
{
	None    = 0, // 未选（终局抉择面板尚未作出选择）
	Leave   = 1, // LEAVE：放弃营地撤离
	Seal    = 2, // SEAL：封印母体
	Destroy = 3, // DESTROY：摧毁母体
};

// CH4 抗体抉择（Story.md §3.2 antibody_sample「带走样本 vs 销毁孢子原株，
// 二选一」/ §4.4 林晚血样补齐）：数值即计数器 antibody_choice 的编码。
// Story.md 未给销毁原株的增益效果，本枚举不附带任何数值收益。
UENUM(BlueprintType)
enum class ELDAntibodyChoice : uint8
{
	None          = 0, // 未选（冷库抉择尚未作出）
	TakeSample    = 1, // 带走完整抗体样本
	DestroyStrain = 2, // 销毁孢子原株
};

DECLARE_DYNAMIC_MULTICAST_DELEGATE_OneParam(FOnLDChapterChanged, int32, NewChapter);
DECLARE_DYNAMIC_MULTICAST_DELEGATE_TwoParams(FOnLDCounterChanged, FName, CounterId, int32, NewValue);
DECLARE_DYNAMIC_MULTICAST_DELEGATE_TwoParams(FOnLDFragmentCollected, FName, FragmentId, int32, TotalCollected);
DECLARE_DYNAMIC_MULTICAST_DELEGATE_TwoParams(FOnLDNpcChainAdvanced, FName, NpcId, int32, NewStage);
DECLARE_DYNAMIC_MULTICAST_DELEGATE_OneParam(FOnLDEndingAchieved, FName, EndingId);

UCLASS(ClassGroup = (LastDawn), meta = (BlueprintSpawnableComponent))
class LASTDAWN_API ULDStoryComponent : public UActorComponent, public ILDSystemSerializable
{
	GENERATED_BODY()
public:
	ULDStoryComponent();

	// 四张剧情表（可选；未配则用内置定稿默认表，编辑器填表后以表为准）
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Story") UDataTable* ChapterTable = nullptr;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Story") UDataTable* EndingTable = nullptr;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Story") UDataTable* NpcChainTable = nullptr;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Story") UDataTable* FragmentTable = nullptr;

	UPROPERTY(BlueprintAssignable, Category = "Story") FOnLDChapterChanged OnChapterChanged;
	UPROPERTY(BlueprintAssignable, Category = "Story") FOnLDCounterChanged OnCounterChanged;
	UPROPERTY(BlueprintAssignable, Category = "Story") FOnLDFragmentCollected OnFragmentCollected;
	UPROPERTY(BlueprintAssignable, Category = "Story") FOnLDNpcChainAdvanced OnNpcChainAdvanced;
	UPROPERTY(BlueprintAssignable, Category = "Story") FOnLDEndingAchieved OnEndingAchieved;

	// ---- 章节 ----
	UFUNCTION(BlueprintPure, Category = "Story") int32 GetCurrentChapter() const { return Data.CurrentChapter; }
	// 主线任务完成时由任务线调用检查：本章任务全完成则推进（返回是否推进）
	UFUNCTION(BlueprintCallable, Category = "Story") bool TryAdvanceChapter();
	UFUNCTION(BlueprintPure, Category = "Story")
	bool IsChapterUnlocked(int32 ChapterIndex) const { return ChapterIndex <= Data.CurrentChapter; }

	// ---- 量化计数器（结局/分支唯一数据源）----
	UFUNCTION(BlueprintCallable, Category = "Story")
	void AddCounter(FName CounterId, int32 Delta);
	UFUNCTION(BlueprintCallable, Category = "Story")
	void SetCounter(FName CounterId, int32 Value);
	UFUNCTION(BlueprintPure, Category = "Story")
	int32 GetCounter(FName CounterId) const;
	bool MeetsCounters(const TMap<FName, int32>& Required) const;

	// ---- 结局变量写入（Story.md §3.2，各系统经此写计数器，不再无人写）----
	// 终局抉择：ULDEndingChoiceWidget 点击时调；写计数器 mother_choice 并经
	// SetCounter 既有路径广播 OnCounterChanged、标脏存档。
	UFUNCTION(BlueprintCallable, Category = "Story") void SetMotherChoice(ELDMotherChoice Choice);
	// 读计数器 mother_choice 还原枚举；计数器缺失/越界按 None。
	UFUNCTION(BlueprintPure, Category = "Story") ELDMotherChoice GetMotherChoice() const;
	// CH4 抗体抉择：ULDAntibodyChoiceWidget 点击时调。写计数器
	// antibody_choice（0/1/2，随 FLDStorySaveData.Counters 进存档），并联动
	// §3.2 变量 antibody_sample。顺序语义（antibody_sample 单调置位、
	// 只升不降）：带走样本 -> antibody_sample=1；销毁原株 -> 仅当
	// antibody_sample 尚未置位时写 0。两个来源谁先谁后都不互相抹除：
	// 先销毁、后由 NPC_LIN_Q5 血样补齐（§4.4）仍可变 1；先血样补齐、
	// 再销毁原株也不抹掉已补齐的 1。抉择不可逆：已选（非 None）后再调
	// 一律忽略并返回 false，传 None 同样忽略（清零走 ResetAntibodyChoice）；
	// 成功写入返回 true。销毁原株不附带任何增益（Story.md 未定义）。
	UFUNCTION(BlueprintCallable, Category = "Story") bool SetAntibodyChoice(ELDAntibodyChoice Choice);
	// 读计数器 antibody_choice 还原枚举；计数器缺失/越界按 None。
	UFUNCTION(BlueprintPure, Category = "Story") ELDAntibodyChoice GetAntibodyChoice() const;
	// 显式重置抉择（读档回 CH4 前重试/开发调试用，与终局抉择
	// ResetChoice 口径一致）：只清 antibody_choice 回 None 以便重选，
	// 不回滚 antibody_sample——样本来源（带走/血样）在计数器里不可区分，
	// 单调置位不回滚；正式读档以存档计数器整体恢复为准。
	UFUNCTION(BlueprintCallable, Category = "Story") void ResetAntibodyChoice();
	// 区域清剿据点清完时调（清剿据点系统/关卡触发器）：幂等，同一区域重复
	// 清剿返回 false 不重复计数；只认 §2 营地外七区（ZONE_RUIN/FOREST/RIVER/
	// FACTORY/HOSPITAL/STATION/CORE，营地不计、未知 Id 拒绝），zones_cleared
	// 上限 7。已清剿集合以计数器标志位 zone_cleared_<ZoneId>=1 存入
	// FLDStorySaveData.Counters，随 Export/Import 整体进存档（不改存档结构）。
	UFUNCTION(BlueprintCallable, Category = "Story") bool MarkZoneCleared(FName ZoneId);
	UFUNCTION(BlueprintPure, Category = "Story") bool IsZoneCleared(FName ZoneId) const;
	// 存活 NPC 数变化时调（NPC 存活/死亡系统）：写 camp_population，下限 0；
	// 不设上限（核心 NPC 5 名之外将来可有招募者，Story.md §3.2 未给上限）。
	UFUNCTION(BlueprintCallable, Category = "Story") void SetCampPopulation(int32 Population);
	// 建造件数 -> camp_defense_level（0~5），建造组件放置/拆除/倒塌后自动调。
	// 口径：防御件（现有构件类型里只有 Wall 墙，瞭望台/陷阱尚无构件定义、
	// 不编造）权重最高，支撑件（地基/地板/屋顶等非防御件）只作陪衬且计数
	// 不超过防御件数，防刷家具涨防御。分数 = 防御件*2 + min(非防御件, 防御件)，
	// 阈值 6/14/26/40/56 -> 1/2/3/4/5 级（如 9 墙+9 地基=27 分达 3 级，
	// 纯墙需 13 面达 3 级、28 面达 5 级）。返回新等级；等级未变不重复广播。
	UFUNCTION(BlueprintCallable, Category = "Story")
	int32 RecalculateCampDefenseLevel(int32 PlacedPieceCount, int32 DefensivePieceCount);

	// ---- 曙光日 dawn_day（跨天幂等锚点）----
	// 语义：已开启的「曙光一日」天数，与 ALDDayNightCycle::DayCount
	// 对齐；黎明（夜->昼）由昼夜系统调 TryAdvanceDawnDay 推进，
	// 当日闭环本身在 ULDQuestComponent::StartDawnDay（任务线）。
	// 只升不降、随 FLDStorySaveData.Counters 进存档（不改存档结构），
	// 读档恢复后即防重复推进的依据。Story.md §3.2 未列此变量，
	// 非结局判定变量；与结算后才写的 DawnDaysSettled/DaysSurvived
	// 区分（那两个是「结算了几天」，dawn_day 是「开到第几天」）。
	UFUNCTION(BlueprintPure, Category = "Story")
	int32 GetDawnDay() const { return GetCounter(TEXT("dawn_day")); }
	// 推进到 NewDawnDay：已 >= 该天（重复黎明边沿/读档落白天）返回
	// false 不回退、不重复广播；成功写入返回 true（广播+标脏存档）。
	UFUNCTION(BlueprintCallable, Category = "Story") bool TryAdvanceDawnDay(int32 NewDawnDay);

	// ---- 三结局判定 ----
	// 预判：当前满足默认表阈值的结局（按优先级降序），只作「曙光清单」式
	// 展示。默认表 B 用 mother_choice>=2，DESTROY 也会被预判进 B，且表内
	// 表达不了 §3.3 的 OR/降级——终局结论只认 ResolveFinaleEnding。
	UFUNCTION(BlueprintPure, Category = "Story") TArray<FName> GetEligibleEndings() const;
	// 权威判定（CH6 终局触发点调）：按 Story.md §3.3 顺序判定并调
	// AchieveEnding，返回结局 Id（ENDING_A/B/C）。
	// bCampfireFell = 终局防守战失败（篝火血量归零），由终局流程传入。
	// 顺序：① 结局 A 任一触发优先（Leave 且 train_repaired=0 / 篝火陷落 /
	// camp_population<=1 且非 Destroy）；② Seal 且防御>=3 且人口>=3 -> B，
	// Seal 不达标降 A；③ Destroy 五条全满足 -> C，条件不全按人口>=3 落
	// B 变体、<=2 落 A；④ Leave 且列车已修且人口>1 -> B 变体（口径见 .cpp：
	// 成功撤离不算「光熄了」，但母体未封未毁、营地已放弃，不算 C）。
	// 未作抉择（None）且无 A 触发时返回 NAME_None、不达成任何结局，
	// 等终局抉择面板选完再调。
	UFUNCTION(BlueprintCallable, Category = "Story") FName ResolveFinaleEnding(bool bCampfireFell);
	// 达成结局（终局触发）：记录并广播，返回是否首次达成
	UFUNCTION(BlueprintCallable, Category = "Story") bool AchieveEnding(FName EndingId);
	UFUNCTION(BlueprintPure, Category = "Story")
	TArray<FName> GetAchievedEndings() const { return Data.AchievedEndings; } // 按值返回，同 GetSlots 说明

	// ---- NPC 个人委托链 ----
	// 当前环任务 Id（链完成/未知 NPC 返回 None）；任务组件据此解锁
	UFUNCTION(BlueprintPure, Category = "Story") FName GetNpcChainCurrentQuest(FName NpcId) const;
	// 一环完成时推进（任务组件自动调用，见 ApplyStoryHooks）
	UFUNCTION(BlueprintCallable, Category = "Story") void AdvanceNpcChain(FName NpcId);
	UFUNCTION(BlueprintCallable, Category = "Story") void AddNpcAffinity(FName NpcId, int32 Delta);
	UFUNCTION(BlueprintPure, Category = "Story")
	TArray<FLDNpcChainState> GetNpcChainStates() const { return Data.NpcChains; } // 按值返回，同 GetSlots 说明

	// ---- 环境叙事碎片 ----
	// 拾取碎片时调用；重复拾取返回 false
	UFUNCTION(BlueprintCallable, Category = "Story") bool CollectFragment(FName FragmentId);
	UFUNCTION(BlueprintPure, Category = "Story")
	int32 GetCollectedFragmentCount() const { return Data.CollectedFragments.Num(); }
	// 某区域进度（已收集/总数；总数来自碎片表，无表时用内置 FRAG_01~40 默认表）
	UFUNCTION(BlueprintPure, Category = "Story")
	void GetRegionFragmentProgress(FName RegionId, int32& OutCollected, int32& OutTotal) const;

	// 定义查询（表优先、默认表回退）
	const FLDChapterDef* FindChapter(FName ChapterId) const;
	const FLDEndingDef* FindEnding(FName EndingId) const;
	const FLDNpcChainDef* FindNpcChain(FName NpcId) const;
	const FLDLoreFragmentDef* FindFragment(FName FragmentId) const;
	TArray<FName> GetAllEndingIds() const;

	// 存档（清剿标志位在 Counters 内，随结构体整体导出/导入；
	// 导入时按标志位重算 zones_cleared，防计数器与集合不一致）
	FLDStorySaveData ExportState() const { return Data; }
	void ImportState(const FLDStorySaveData& InData)
	{
		Data = InData;
		NormalizeClearedZonesCounter();
	}
	virtual void ExportToSave(ULDSaveGameEx* Save) const override;
	virtual void ImportFromSave(const ULDSaveGameEx* Save) override;

private:
	FLDStorySaveData Data;
	FLDNpcChainState* FindOrAddNpcState(FName NpcId);
	// 已清剿标志位个数（只数营地外七区）；导入对齐 zones_cleared 用，
	// 无标志位时不动计数器（兼容开发期手动置数的本地存档）。
	int32 CountClearedZoneFlags() const;
	void NormalizeClearedZonesCounter();
};

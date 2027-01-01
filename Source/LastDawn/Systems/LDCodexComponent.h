#pragma once
#include "CoreMinimal.h"
#include "Components/ActorComponent.h"
#include "TimerManager.h"
#include "LDCodexComponent.generated.h"

// ============================================================================
// 图鉴/收集日志（感染者/动物/物品/地点四类，默认表 28 条）
// - 手机架构：纯事件驱动、无常驻 Tick、零轮询。默认均衡档负载为
//   零——只有集成层在击杀/采集/到达等事件点调 UnlockEntry 的那一
//   瞬间做一次查表；仅解锁待播期间有一个一次性合并定时器（见下
//   「解锁播报时机」），播完即无。照 ULDAchievementComponent 约定。
// - 静默口径：本组件不弹窗、不播音、不直接依赖任何 UI 类。首次解锁
//   只广播 OnEntryUnlocked，集成层订阅后转发 ULDToastWidget::ShowToast
//   （单槽覆盖式 Toast，见 UI/LDToastWidget.h），与成就同通道。
// - 防重复解锁：已解锁集合 UnlockedIds 为唯一判据，UnlockEntry 幂等，
//   重复解锁不广播、不标脏；读档 ImportState 只恢复集合、不广播
//   （不重播 Toast），未知 Id（旧版本条目下线/坏档）直接丢弃不崩。
// - 解锁播报时机（Toast 不在读档瞬间/制作完成同帧叠弹）：
//   UnlockEntry 先落状态、标脏，OnEntryUnlocked 播报进待播队列，
//   经一个短合并延迟（.cpp 常量）后统一广播——同帧连环解锁
//   （奖励/溢出补发多件入包）合并成一批依次播，Toast 队列再串行
//   显示；制作完成的状态行先出、图鉴 Toast 稍后到，不同帧叠弹；
//   开局 ZONE_CAMP 也不再因 HUD 尚未绑委托而错过播报。世界暂停
//   （暂停/死亡界面 SetGamePaused）时一次性定时器冻结，恢复后
//   才播，不在死亡界面上弹。集成层还可 Begin/End 挂起播报
//   （读档全程/面板打开期间），恢复后合并播出，见下方接口。
// - 读档补发对账（关键顺序）：读档时制作 PendingOutput 补发、
//   旧档背包导入等 AddItem 发生在图鉴 ImportState 之前（见
//   ULDSaveSubsystem::ApplyLoadedState 顺序：背包/制作先恢复，
//   图鉴在 ApplyPlayerAndWorldState 后段才恢复），补发入包会
//   先于存档集合恢复触发 UnlockEntry。旧实现当场广播：存档里
//   已解锁的误弹「首次解锁」，存档里没有的真新解锁又被随后
//   ImportState 整表覆盖丢掉。现播报延迟 + ImportState 对账：
//   待播条目已在存档集合内→取消播报（不误弹）；不在存档内
//   但属挂起期间解锁或物品类且读档后背包确实持有→保留解锁
//   并在读档后播报（真补发不丢）；其余待播（读档前刚解锁又
//   回档）随存档回滚丢弃，不跨档泄漏。
// - 只挂主角（玩家）：感染者/NPC 不挂本组件。
// - 条目来源对齐现有内容，不编造：感染者 5 种取 ELDInfectedSpecies
//   （Combat/LDCombatTypes.h）+ 首领级感染者（ALDBossCharacter 无
//   Data 时的兜底名）；动物 5 种取 ELDWildlifeSpecies
//   （World/LDWildlifeAnimal.h）+ 伙伴犬（ALDCompanionDog）；物品
//   SourceId 均为 LDItemTypes 内置默认表真实 Id；地点 8 区取
//   Docs/Story.md §2 的 ZONE_ 区域 Id。SourceId 即集成层手里的
//   原始 Id，UnlockBySource 按「分类+SourceId」映射到条目，集成层
//   不必拼 CODEX_ 前缀。
// - 存档：本批只提供 FLDCodexSaveData + Export/Import，不改
//   LDSaveGame；集成层升存档版本时把本结构挂为新字段并显式
//   ExportState 收集 / ImportState 恢复（与成就 v12 同口径，不走
//   ILDSystemSerializable 通用分发，避免双写）。旧档无此字段时
//   默认空集合兼容。接线点见文件末尾与 Docs/Codex.md。
// - 未编译验证：本机无 UE5 工具链，代码按 UE5.5 API 编写。
// ============================================================================

// 图鉴分类（页签顺序即枚举顺序；新增分类只往尾部加，不挪既有值）。
UENUM(BlueprintType)
enum class ELDCodexCategory : uint8
{
	Infected UMETA(DisplayName = "感染者"),
	Animal   UMETA(DisplayName = "动物"),
	Item     UMETA(DisplayName = "物品"),
	Location UMETA(DisplayName = "地点")
};

// 一条图鉴的静态定义。Id 为图鉴条目 Id（CODEX_ 前缀，存档按此落盘，
// 勿改名）；SourceId 为来源系统原始 Id（物品 Id / ZONE_ 区域 Id /
// 物种枚举名），集成层 UnlockBySource 映射用。
USTRUCT(BlueprintType)
struct LASTDAWN_API FLDCodexEntryDef
{
	GENERATED_BODY()
	UPROPERTY(EditAnywhere, BlueprintReadWrite) FName Id = NAME_None;
	UPROPERTY(EditAnywhere, BlueprintReadWrite) ELDCodexCategory Category = ELDCodexCategory::Infected;
	UPROPERTY(EditAnywhere, BlueprintReadWrite) FName SourceId = NAME_None;
	UPROPERTY(EditAnywhere, BlueprintReadWrite) FText Title;
	// 一句话描述（图鉴列表已解锁行显示；未解锁只显示「???」）。
	UPROPERTY(EditAnywhere, BlueprintReadWrite) FText Description;
	// 分类内排序（定义表是 TMap 顺序不保证，UI 按此稳定排序）。
	UPROPERTY(EditAnywhere, BlueprintReadWrite) int32 SortOrder = 0;
};

// 存档结构：集成层升版时挂到 ULDSaveGameEx 的新字段（本批不改
// LDSaveGame）。旧档无此字段反序列化保留默认（空集合），天然兼容。
USTRUCT(BlueprintType)
struct LASTDAWN_API FLDCodexSaveData
{
	GENERATED_BODY()
	// 已解锁条目 Id（CODEX_ 前缀；顺序为解锁先后）。
	UPROPERTY(EditAnywhere, BlueprintReadWrite) TArray<FName> UnlockedIds;
	// 结构版本，预留字段演进（当前恒 1，Import 对未知高版本只读已知字段）。
	UPROPERTY(EditAnywhere, BlueprintReadWrite) int32 SaveVersion = 1;
};

// 条目解锁：Id + 分类 + 标题 + 描述（按值快照，监听方回调里读档/
// 重置本组件也不会悬空）。Toast 订阅方拼文案如「图鉴解锁：疾跑者」
// 即可，本组件不拼 UI 文案、不选 Toast 风格（静默口径）。
DECLARE_DYNAMIC_MULTICAST_DELEGATE_FourParams(FOnLDCodexEntryUnlocked,
	FName, EntryId, ELDCodexCategory, Category, FText, Title, FText, Description);

UCLASS(ClassGroup = (LastDawn), meta = (BlueprintSpawnableComponent))
class LASTDAWN_API ULDCodexComponent : public UActorComponent
{
	GENERATED_BODY()
public:
	ULDCodexComponent();

	UPROPERTY(BlueprintAssignable, Category = "Codex")
	FOnLDCodexEntryUnlocked OnEntryUnlocked;

	// ---- 定义表（内置 28 条，见 .cpp DefaultDefs）----
	static const TMap<FName, FLDCodexEntryDef>& DefaultDefs();
	const FLDCodexEntryDef* FindDef(FName EntryId) const;
	// 按分类取条目 Id（已按 SortOrder 排序，UI 直接遍历）。
	UFUNCTION(BlueprintPure, Category = "Codex")
	TArray<FName> GetEntryIdsByCategory(ELDCodexCategory Category) const;
	UFUNCTION(BlueprintPure, Category = "Codex")
	TArray<FName> GetAllEntryIds() const;

	// ---- 查询 ----
	UFUNCTION(BlueprintPure, Category = "Codex")
	bool IsUnlocked(FName EntryId) const { return UnlockedIds.Contains(EntryId); }
	// 完成度 x/y：总数按定义表动态统计，不写死。
	UFUNCTION(BlueprintPure, Category = "Codex")
	int32 GetUnlockedCount() const { return UnlockedIds.Num(); }
	UFUNCTION(BlueprintPure, Category = "Codex")
	int32 GetTotalCount() const { return DefaultDefs().Num(); }
	UFUNCTION(BlueprintPure, Category = "Codex")
	int32 GetUnlockedCountByCategory(ELDCodexCategory Category) const;
	UFUNCTION(BlueprintPure, Category = "Codex")
	int32 GetTotalCountByCategory(ELDCodexCategory Category) const;
	// 已解锁 Id 列表（按值返回；顺序为解锁先后，读档后为存档顺序）。
	UFUNCTION(BlueprintPure, Category = "Codex")
	TArray<FName> GetUnlockedIds() const { return UnlockedIds; }

	// ---- 解锁入口 ----
	// 通用解锁：未知 Id / 已解锁返回 false（防重复，幂等，不广播）；
	// 首次解锁立即记录集合、标存档脏并返回 true，OnEntryUnlocked
	// 播报进待播队列延迟合并广播（时机口径见文件头），调用方
	// 回调里查 IsUnlocked 当刻即为 true。
	UFUNCTION(BlueprintCallable, Category = "Codex")
	bool UnlockEntry(FName EntryId);
	// 按来源 Id 解锁（集成层主入口）：Category+SourceId 命中条目才
	// 解锁，未命中（如采集到未收录物品）静默返回 false，不报错。
	// 例：UnlockBySource(Item, TEXT("Herb"))、
	//     UnlockBySource(Location, TEXT("ZONE_RUIN"))。
	UFUNCTION(BlueprintCallable, Category = "Codex")
	bool UnlockBySource(ELDCodexCategory Category, FName SourceId);
	// 伙伴犬静默补解锁（口径同成就 SyncCompanionDogAdopted）：
	// 读档恢复的已收服犬不广播 OnAdopted、图鉴上线前已收服的
	// 存档无此条目，集成层在读档完成/绑到已收服犬时调本函数
	// 校准——只补集合，不广播 OnEntryUnlocked（不弹 Toast）、
	// 不标存档脏（下次存档落盘，此前每次读档可再推导）；
	// 未收服不撤销已解锁，重复调用幂等。
	UFUNCTION(BlueprintCallable, Category = "Codex")
	void SyncCompanionDogAdopted(bool bHasCompanionDog);

	// ---- 解锁播报挂起/恢复（集成层接线，见文件末尾）----
	// 挂起期间解锁照常落状态，只压住 OnEntryUnlocked 播报；
	// 计数式配对（读档挂起与面板挂起可叠加，须同数 End 才恢复，
	// 多余 End 无操作）。恢复到零时若有待播条目重新标脏（读档
	// 补发保留的解锁在 ApplyLoadedState 末尾被清脏标记，靠此处
	// 在读档完成后补标，下次自动存落盘）并排合并延迟后播出，
	// 不在恢复同帧弹出。建议接线：读档 ApplyLoadedState 入口
	// Begin、其出口（清脏之后）End；HUD 面板/流程层打开 Begin、
	// 关闭 End（图鉴面板本身打开时勿挂起，否则面板内刷新也
	// 延迟到关闭后，见 Docs/Codex.md）。
	UFUNCTION(BlueprintCallable, Category = "Codex")
	void BeginUnlockAnnouncementSuspension();
	UFUNCTION(BlueprintCallable, Category = "Codex")
	void EndUnlockAnnouncementSuspension();
	UFUNCTION(BlueprintPure, Category = "Codex")
	bool IsUnlockAnnouncementSuspended() const { return AnnouncementSuspensionCount > 0; }
	// 待播条数（已解锁未广播），供 HUD/调试观察积压。
	UFUNCTION(BlueprintPure, Category = "Codex")
	int32 GetPendingAnnouncementCount() const { return PendingAnnouncements.Num(); }
	// 立即播出待播队列（取消合并延迟）；挂起中无操作。HUD 绑好
	// OnEntryUnlocked 后可调一次，让开局营地等早期解锁在 HUD
	// 就绪当刻播出，不必等合并延迟；不调也会自动延迟播出。
	UFUNCTION(BlueprintCallable, Category = "Codex")
	void FlushPendingAnnouncements();

	// ---- 存档收集/恢复（集成层升版时接，见文件末尾）----
	FLDCodexSaveData ExportState() const;
	// 恢复：只保留定义表内已知 Id、去重。不直接广播解锁委托
	// （读档不重播 Toast）；待播队列按文件头「读档补发对账」
	// 口径处理（已在存档内取消播报、真补发保留并延后播报、
	// 回档泄漏丢弃）。除保留的真补发条目外不标脏（读档本身
	// 不是状态变更，与成就组件同口径）。
	void ImportState(const FLDCodexSaveData& Data);

protected:
	virtual void EndPlay(const EEndPlayReason::Type EndPlayReason) override;

private:
	// 一条待播解锁。bUnlockedWhileSuspended 标记挂起期间（读档/
	// 面板）发生的解锁，ImportState 对账时据此保留真补发。
	struct FLDPendingCodexAnnouncement
	{
		FName EntryId = NAME_None;
		bool bUnlockedWhileSuspended = false;
	};

	// 排合并延迟播出（挂起中/队列空/定时器已在跑则无操作；
	// 无世界时立即 Flush，不丢播报）。
	void ScheduleAnnouncementFlush();

	// 已解锁集合（顺序=解锁先后；28 条量级线性查找零成本，
	// 不另建 TSet 双写，与成就组件同口径）。
	TArray<FName> UnlockedIds;
	// 已解锁未广播的待播队列（顺序=解锁先后，条目不重复：
	// UnlockEntry 幂等保证同一条目只入队一次）。
	TArray<FLDPendingCodexAnnouncement> PendingAnnouncements;
	int32 AnnouncementSuspensionCount = 0;
	FTimerHandle AnnouncementTimer;
};

// ============================================================================
// 集成接线点（均已接，详见 Docs/Codex.md「集成状态」）：
// 1. 主角 ALDPlayerCharacter 构造里挂 ULDCodexComponent（与成就/任务
//    并列，CreateDefaultSubobject），只挂玩家；图鉴面板
//    ULDCodexWidget::BindToPlayer 目前用 FindComponentByClass 找本
//    组件，挂上即通，不必先加主角字段。
// 2. Toast 订阅（静默口径，只走 Toast 不弹窗）：HUD 在绑成就解锁的
//    同处绑 OnEntryUnlocked，回调调 ULDToastWidget::ShowToast
//    （「图鉴解锁：{标题}」，Normal 风格）。播报已由本组件延迟
//    合并（见文件头），HUD 侧无需再做时机处理；可选增强：
//    BindCodexComponent 绑好后调 FlushPendingAnnouncements()
//    让早期解锁在 HUD 就绪当刻播出；面板/流程层打开时
//    BeginUnlockAnnouncementSuspension、关闭时配对 End，
//    解锁 Toast 延到面板关闭后合并播出（图鉴面板本身除外）。
// 3. 解锁触发（都在既有事件点旁并列加一行，不改原逻辑）：
//    - 感染者：ALDInfectedCharacter 死亡处（现调 Quest/Achievement
//      NotifyKilled 的同处，LDInfectedCharacter.cpp）按其
//      ULDInfectedSpeciesComponent::GetSpecies() 映射 SourceId
//      （Common/Runner/Tank/Spitter/NightStalker）调
//      UnlockBySource(Infected, ...)。注意现有 NotifyKilled 传的
//      GetQuestTypeName() 未必等于物种名，勿直接拿它映射，先核对。
//      Boss：ALDBossCharacter::OnBossDefeated 回调里
//      UnlockBySource(Infected, TEXT("Boss"))。
//    - 动物：ALDWildlifeAnimal::OnWildlifeDied 回调（现行接线在
//      ALDSpawnDirector）按 Species 映射（Rabbit/Chicken/Deer/
//      Goat/Boar）调 UnlockBySource(Animal, ...)，只认击杀者为
//      玩家时解锁；伙伴犬在主角 HandleDogAdopted 里
//      UnlockBySource(Animal, TEXT("CompanionDog"))，读档恢复
//      的已收服犬走 SyncCompanionDogAdopted 静默补解锁（不弹
//      Toast，主角读档完成回调 + 绑犬时校准）。
//    - 物品：统一挂背包 OnItemAdded（主角 BeginPlay 绑
//      HandleItemAddedForCodex）：采集/制作/拾取/购买/奖励/
//      溢出补发等一切真正入包路径都经 AddItem 广播该事件，
//      一处接线全覆盖，不在各入包点散改；未收录物品
//      UnlockBySource 静默无操作。背包 ImportState 读档恢复
//      不广播该事件，不误弹解锁 Toast；但制作 PendingOutput
//      补发/旧档背包导入的 AddItem 在图鉴 ImportState 之前
//      发生，靠本组件延迟播报 + ImportState 对账防误弹/防丢
//      （见文件头）。集成层另应在 ApplyLoadedState 入口/出口
//      配对 Begin/EndUnlockAnnouncementSuspension，让读档
//      全程的解锁（含非物品类）都延到读档完成后播报。
//    - 地点：首次进入区域处（区域流式加载完成/区域触发器/
//      ULDStoryComponent 区域解锁判定处）UnlockBySource(Location,
//      ZoneId)；开局在营地，BeginPlay 后补一次 ZONE_CAMP。
// 4. 存档：v22 已落地（ULDSaveGameEx.CodexData），
//    ULDSaveSubsystem 显式 ExportState/ImportState；旧档 <v22
//    跳过恢复不清当前集合。
// 5. 收纳盒入口：ELDDrawerEntry::Codex 已加，HUD 懒创建
//    ULDCodexWidget 并纳入面板互斥。
// 6. 未验证：未编译（本机无 UE5）、Toast 文案/时长与播报延迟
//    真机未验；读档/面板挂起接线（上 2/3 点可选增强）待主线接。
// ============================================================================

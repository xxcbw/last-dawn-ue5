#pragma once
#include "CoreMinimal.h"
#include "Components/ActorComponent.h"
#include "Systems/LDItemTypes.h" // FLDItemAmount（制作完成委托参数）
#include "LDSkillComponent.generated.h"

// ============================================================================
// 技能熟练度（对标《明日之后》采集/战斗/建造等熟练度：做得越多越熟练，
// 每级给一点小增益，长期成长线；数值文案原创）
// - 挂载：主角 ALDPlayerCharacter（与 Quest/Story/Building/Crafting
//   同体，经验来源全在同体组件委托或主角既有回调里）。
// - 手机架构：无 Tick、无定时器。纯事件驱动——经验只在真实行为发生
//   的那一刻结算（放置构件/篝火烹饪完成/击杀计数变化/收竿/收获），
//   增益全是纯数值查询（查缓存等级算倍率），默认均衡档常驻负载为零。
// - 5 项技能各 1~10 级，经验曲线见 .cpp 阈值表（累计经验口径，
//   只存累计值、等级由阈值推出，调曲线不丢进度）。满级后经验封顶
//   不再累积（防数值溢出与无意义刷经验）。
// - 增益只提供可查询的倍率/概率接口（Get*Multiplier 等），本组件
//   不直接改各系统结算——注入点逐项写在各接口注释里；需要改他人
//   文件才能注入的（采集产量/战斗伤害/建造造价耐久/钓鱼概率/餐食
//   时长）本批只留接口待集成，查询方在结算处相乘即可（与繁荣度
//   增益、感染/餐食倍率同一口径）。等级 1 = 无增益（倍率恒 1），
//   每升 1 级多一份，10 级封顶，数值见各接口。
// - 升级只广播 OnSkillLevelUp，不弹窗不播音（静默口径同成就/繁荣
//   度）：主角已订阅转既有 Toast（Normal 风格）。
// - 存档：v18 ULDSaveGameEx.SkillData，存档子系统显式收集/恢复
//   （旧档 <18 整段跳过、不重置当前熟练度，见 LDSaveSubsystem）。
// - 未编译验证：本机无 UE5 工具链，代码按 UE5.5 API 编写。
// ============================================================================

// 技能种类。下标即存档/内部数组下标，新增技能只能往后加、勿改顺序。
UENUM(BlueprintType)
enum class ELDSkillType : uint8
{
	Gathering UMETA(DisplayName = "采集"),
	Combat    UMETA(DisplayName = "战斗"),
	Building  UMETA(DisplayName = "建造"),
	Fishing   UMETA(DisplayName = "钓鱼"),
	Cooking   UMETA(DisplayName = "烹饪")
};

// 单项技能存档条目：只存累计经验，等级读档时按阈值表推出
// （曲线调整后旧档自动跟新口径，经验本身不丢）。
USTRUCT(BlueprintType)
struct LASTDAWN_API FLDSkillSaveEntry
{
	GENERATED_BODY()
	UPROPERTY(EditAnywhere, BlueprintReadWrite) ELDSkillType Skill = ELDSkillType::Gathering;
	UPROPERTY(EditAnywhere, BlueprintReadWrite) int32 TotalXP = 0;
};

// 熟练度存档结构（v18）：5 项技能各一条。缺项/坏值读档时逐项
// 跳过保留当前值，不整包重置（见 ImportState）。
USTRUCT(BlueprintType)
struct LASTDAWN_API FLDSkillSaveData
{
	GENERATED_BODY()
	UPROPERTY(EditAnywhere, BlueprintReadWrite) TArray<FLDSkillSaveEntry> Skills;
	UPROPERTY(EditAnywhere, BlueprintReadWrite) int32 SaveVersion = 1;
};

// 技能升级（一次连升多级时逐级广播，Toast/HUD 订阅这个）。
DECLARE_DYNAMIC_MULTICAST_DELEGATE_ThreeParams(FOnLDSkillLevelUp,
	ELDSkillType, Skill, int32, NewLevel, FText, SkillName);
// 经验变化（含升级那次）：HUD 熟练度条事件驱动刷新，不轮询。
// XPForNextLevel = 本级升下一级所需经验，满级时为 0。
DECLARE_DYNAMIC_MULTICAST_DELEGATE_FourParams(FOnLDSkillXPChanged,
	ELDSkillType, Skill, int32, Level, int32, XPIntoLevel, int32, XPForNextLevel);

UCLASS(ClassGroup = (LastDawn), meta = (BlueprintSpawnableComponent))
class LASTDAWN_API ULDSkillComponent : public UActorComponent
{
	GENERATED_BODY()
public:
	ULDSkillComponent();
	virtual void BeginPlay() override;

	static constexpr int32 SkillCount = 5;
	static constexpr int32 MaxSkillLevel = 10;

	// ---- 经验奖励数值（骨架值，真机手玩后调；单位：经验点）----
	// 采集：每获得 1 个采集物。节点一刀约 3 个 = 6 点，一株采满
	// 约 18 点；升 2 级需 100 点 ≈ 采满 5~6 株，前期反馈不拖沓。
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Skill|XP", meta = (ClampMin = "0"))
	int32 GatherXPPerItem = 2;
	// 作物收获：每 1 份产出（收获周期长，单份比野外采集略高）。
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Skill|XP", meta = (ClampMin = "0"))
	int32 CropHarvestXPPerYield = 3;
	// 战斗：每击杀 1 名感染者（参与窗口判定在感染者死亡处，
	// 经 Story 计数器 InfectedKilled 增量到达本组件）。
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Skill|XP", meta = (ClampMin = "0"))
	int32 CombatXPPerKill = 15;
	// 建造：每成功放置 1 件构件（拆除/倒塌/读档重生不给）。
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Skill|XP", meta = (ClampMin = "0"))
	int32 BuildXPPerPiece = 10;
	// 钓鱼：按渔获档位（小鱼/大鱼/杂物），脱钩不给。
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Skill|XP", meta = (ClampMin = "0"))
	int32 FishingXPSmallFish = 12;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Skill|XP", meta = (ClampMin = "0"))
	int32 FishingXPBigFish = 30;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Skill|XP", meta = (ClampMin = "0"))
	int32 FishingXPJunk = 5;
	// 烹饪：篝火站配方每完成 1 次（按产出件数计，见
	// HandleCraftFinished）；工作台/随身制作不给烹饪经验。
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Skill|XP", meta = (ClampMin = "0"))
	int32 CookingXPPerCraft = 8;

	UPROPERTY(BlueprintAssignable, Category = "Skill")
	FOnLDSkillLevelUp OnSkillLevelUp;
	UPROPERTY(BlueprintAssignable, Category = "Skill")
	FOnLDSkillXPChanged OnSkillXPChanged;

	// ---- 经验入口（公开接口，各系统真实事件调这里）----
	// 通用加经验：Amount<=0 或已满级封顶无动作。返回本次升了
	// 几级（0 = 没升级）。升级逐级广播 OnSkillLevelUp，经验变化
	// 广播 OnSkillXPChanged，并标存档脏（合并异步写，不高频写盘）。
	UFUNCTION(BlueprintCallable, Category = "Skill")
	int32 AddSkillXP(ELDSkillType Skill, int32 Amount);
	// 采集获得（与 Quest/Achievement 的 NotifyGathered 同入参，
	// 方便在同一调用点并列）。⚠️ 待集成调用点：LDGatherable.cpp
	// Harvest 成功处现调 Player->Quest/Achievement->NotifyGathered，
	// 旁并列 Player->Skills->NotifyGathered(ResourceName, Gathered)
	// 即接通（本批未改该文件，避免与采集线撞车）。作物收获已在
	// 主角 HandleCropHarvested 接通，走 NotifyCropHarvested。
	UFUNCTION(BlueprintCallable, Category = "Skill")
	void NotifyGathered(FName ItemId, int32 Count);
	UFUNCTION(BlueprintCallable, Category = "Skill")
	void NotifyCropHarvested(int32 YieldCount);
	// 击杀感染者。正常路径已由 Story 计数器 InfectedKilled 增量
	// 自动接通（见 HandleStoryCounterChanged），此接口留给蓝图/
	// 特殊击杀（如 Boss）额外补经验，勿与计数器路径重复调。
	UFUNCTION(BlueprintCallable, Category = "Skill")
	void NotifyKilled(FName InfectedType);
	// 放置构件。正常路径已绑 Building.OnBuildChanged 自动接通，
	// 此接口留给蓝图特殊建造补经验，勿重复调。
	UFUNCTION(BlueprintCallable, Category = "Skill")
	void NotifyBuilt(FName PieceId);
	// 收竿渔获（主角 HandleFishingCaught 已接通，按档位传参）。
	UFUNCTION(BlueprintCallable, Category = "Skill")
	void NotifyFishCaught(bool bIsBigFish, bool bIsJunk);
	// 篝火烹饪完成。正常路径已绑 Crafting.OnCraftFinished 并按
	// 配方 RequiredStation==Campfire 过滤自动接通，此接口留给
	// 蓝图特殊烹饪补经验，勿重复调。
	UFUNCTION(BlueprintCallable, Category = "Skill")
	void NotifyCooked(FName RecipeId, int32 OutputCount);

	// ---- 查询（HUD 熟练度面板/增益注入方读，纯函数零成本）----
	UFUNCTION(BlueprintPure, Category = "Skill")
	int32 GetSkillLevel(ELDSkillType Skill) const;
	UFUNCTION(BlueprintPure, Category = "Skill")
	int32 GetTotalXP(ELDSkillType Skill) const;
	// 本级已攒经验（进度条分子）；满级返回 0。
	UFUNCTION(BlueprintPure, Category = "Skill")
	int32 GetXPIntoCurrentLevel(ELDSkillType Skill) const;
	// 本级升下一级所需经验（进度条分母）；满级返回 0。
	UFUNCTION(BlueprintPure, Category = "Skill")
	int32 GetXPRequiredForNextLevel(ELDSkillType Skill) const;
	// 本级进度 0~1；满级恒 1。
	UFUNCTION(BlueprintPure, Category = "Skill")
	float GetLevelProgress01(ELDSkillType Skill) const;
	UFUNCTION(BlueprintPure, Category = "Skill")
	bool IsSkillMaxed(ELDSkillType Skill) const
	{
		return GetSkillLevel(Skill) >= MaxSkillLevel;
	}
	// 技能中文名（Toast/HUD 文案用）。
	UFUNCTION(BlueprintPure, Category = "Skill")
	static FText GetSkillDisplayName(ELDSkillType Skill);
	// 当前等级增益一句话说明（如「采集产量 +6%」），升级 Toast
	// 与熟练度面板共用，文案口径只此一处。
	UFUNCTION(BlueprintPure, Category = "Skill")
	FText GetBenefitSummaryText(ELDSkillType Skill) const;
	// 累计经验 -> 等级（阈值表见 .cpp）；蓝图/调试预览用。
	UFUNCTION(BlueprintPure, Category = "Skill")
	static int32 LevelForTotalXP(int32 TotalXP);
	// 升到某级所需累计经验（Level 钳 1~10）。
	UFUNCTION(BlueprintPure, Category = "Skill")
	static int32 TotalXPRequiredForLevel(int32 Level);

	// ---- 增益数值（按当前等级；注入点见各条，待集成）----
	// 采集产量倍率：1 + 2%×(等级-1)，10 级封顶 1.18。
	// 注入点（待集成）：LDGatherable::Harvest 结算 Gathered 时
	// 乘——但产量是整数、直接乘取整几乎不生效，整数结算请用
	// 下面 GetGatherBonusYieldChance 掷骰 +1（同繁荣度作物口径）；
	// 本倍率留给浮点产量/蓝图侧使用。
	UFUNCTION(BlueprintPure, Category = "Skill|Benefits")
	float GetGatherYieldMultiplier() const;
	// 采集额外产出概率 0~0.18：每刀采集掷骰，命中产量 +1。
	UFUNCTION(BlueprintPure, Category = "Skill|Benefits")
	float GetGatherBonusYieldChance() const;
	// 战斗伤害倍率：1 + 1%×(等级-1)，10 级封顶 1.09。
	// 注入点（待集成）：武器/战斗伤害结算处（ALDWeaponBase /
	// ULDCombatComponent 算最终伤害时）乘，与武器改装修正连乘。
	UFUNCTION(BlueprintPure, Category = "Skill|Benefits")
	float GetCombatDamageMultiplier() const;
	// 建造造价倍率：1 - 1%×(等级-1)，10 级封顶 0.91（九一折）。
	// 注入点（待集成）：ULDBuildingComponent 扣材料处对每项
	// Costs 乘后向上取整、下限 1（防免费刷构件）。
	UFUNCTION(BlueprintPure, Category = "Skill|Benefits")
	float GetBuildCostMultiplier() const;
	// 建造耐久倍率：1 + 2%×(等级-1)，10 级封顶 1.18。
	// 注入点（待集成）：ULDBuildingComponent::PlacePiece 写
	// Record.Health = Def->MaxHealth 时乘（只影响新建构件，
	// 已建构件不回溯涨耐久）。
	UFUNCTION(BlueprintPure, Category = "Skill|Benefits")
	float GetBuildDurabilityMultiplier() const;
	// 钓鱼大鱼概率加成（概率点，非倍率）：+1%×(等级-1)，
	// 10 级封顶 +0.09。注入点（待集成）：ALDFishingSpot 收竿
	// 掷档位处 BigFishChance01 + 本值后钳 0~0.95 再掷。
	UFUNCTION(BlueprintPure, Category = "Skill|Benefits")
	float GetFishingBigFishChanceBonus() const;
	// 烹饪餐食增益时长倍率：1 + 3%×(等级-1)，10 级封顶 1.27。
	// 注入点（待集成）：ULDMealBuffComponent::ApplyBuff 定
	// DurationSeconds 时乘（吃下时按当时烹饪等级算，不回溯
	// 已生效增益）。
	UFUNCTION(BlueprintPure, Category = "Skill|Benefits")
	float GetCookingBuffDurationMultiplier() const;

	// ---- 存档收集/恢复（v18，存档子系统显式调用）----
	FLDSkillSaveData ExportState() const;
	// 恢复：逐项钳制累计经验（0~满级阈值），缺项/重复项保留
	// 当前值不重置；不广播升级/XP 变化（读档不重播 Toast），
	// 不标脏。顺带把击杀计数器基准对齐 Story 当前值，防读档
	// 后第一杀因基准过期漏给/误给战斗经验。
	void ImportState(const FLDSkillSaveData& Data);

private:
	// 5 项累计经验，下标 = (int32)ELDSkillType。等级不单独存，
	// 一律 LevelForTotalXP 推出，杜绝等级/经验两处不一致。
	int32 TotalXPBySkill[SkillCount] = { 0, 0, 0, 0, 0 };
	// Story 计数器 InfectedKilled 上次见到的值（战斗经验增量
	// 基准）。BeginPlay/ImportState 时对齐当前计数器，之后只认
	// 增量：读档把计数器换成存档值不广播、不会误发经验；计数
	// 器变小（读了更早的档且技能未恢复）时只重对基准不给经验。
	int32 LastSeenInfectedKilled = 0;

	static bool IsValidSkill(ELDSkillType Skill)
	{
		const int32 Index = static_cast<int32>(Skill);
		return Index >= 0 && Index < SkillCount;
	}
	// 等级 -> 增益档数（等级-1，钳 0~9）：各增益公式共用。
	int32 BenefitSteps(ELDSkillType Skill) const;

	// ---- 现成委托接线（BeginPlay 绑同体组件，AddUnique 防重）----
	// 建造：只认 bPlaced 且 PieceId 有效——读档 ImportState 广播
	// 的是 FGuid() 无效 Id，借此区分真实放置与读档重生，不刷经验。
	UFUNCTION() void HandleBuildChanged(FGuid PieceId, bool bPlaced);
	// 烹饪：制作完成且配方 RequiredStation==Campfire 才算烹饪
	// （烤肉/烤鱼/草药茶/炖肉/鱼汤等篝火配方），工作台制作不算。
	UFUNCTION() void HandleCraftFinished(FName RecipeId, FLDItemAmount Output);
	// 战斗：Story 计数器 InfectedKilled 增量（Quest.NotifyKilled
	// 在感染者死亡参与窗口内 +1，见 LDQuestComponent）。
	UFUNCTION() void HandleStoryCounterChanged(FName CounterId, int32 NewValue);
};

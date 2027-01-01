#pragma once
#include "CoreMinimal.h"
#include "Components/ActorComponent.h"
#include "LDTraderReputationComponent.generated.h"

// ============================================================================
// 游商声望（对标《明日之后》商人好感/交易信誉，只借玩法不抄素材）：
// 与游商 ALDWanderingTrader 做买卖、完成委托涨声望，档位给买价折扣、
// 收购价加成与稀有货解锁标记。集成点见 Docs/TraderReputation.md。
// - 挂载：主角 ALDPlayerCharacter（与 CampProsperity/Quest 同体，
//   游商结算处经 Inventory->GetOwner()->FindComponentByClass 直达，
//   与繁荣度折扣同注入方式）。
// - 手机架构：纯事件驱动，无 Tick、无定时器、无关卡扫描。交易/委托
//   完成时由集成方主动 Notify；衰减在「天数推进」事件里惰性结算
//   （NotifyNewDay 或带 DayCount 的交易通知），不逐帧/逐秒检查。
//   均衡档常驻负载为零，查询全是读缓存整数。
// - 衰减温和、不惩罚休闲玩家：只按游戏内天数算（离线真实时间不
//   扣）；连续 7 天没和游商打交道才开始衰减，之后每天 -1 点；
//   且永不跌破已达最高档位的门槛——档位只升不降，衰减只吃档内
//   富余点数，休闲玩家回来折扣/稀有货原样保留。
// - 防刷：交易涨声望有每日上限（默认 40 点/天），买低卖高来回倒
//   货刷不满；委托完成不受每日上限（委托本身有每日刷新/不可重复
//   接取守卫，见 ULDQuestComponent）。
// - 本组件只提供数值查询与涨点入口，不直接改交易结算：买价/收购价
//   倍率由游商结算处相乘（与繁荣度倍率连乘，合并下限见文档），
//   稀有货行由交易面板/游商按解锁标记过滤显示。
// - 存档：自带 FLDTraderReputationSaveData + ExportState/ImportState
//   （同繁荣度口径）。通用接口 ILDSystemSerializable 需 ULDSaveGameEx
//   有对应字段才能落盘，本组件不改共享存档文件，故不实现该接口；
//   父级集成时在存档类加字段（建议 v28）并显式收集/恢复，见文档。
// - 未编译验证：本机无 UE5 工具链，代码按 UE5.5 API 编写。
// ============================================================================

// 声望档位（数值即档序，比较大小用；门槛见 GetTierThreshold）。
UENUM(BlueprintType)
enum class ELDTraderReputationTier : uint8
{
	Stranger = 0,   // 陌生：0 点起，无折扣
	Regular = 1,    // 熟客：100 点起
	OldFriend = 2,  // 老友：300 点起，解锁稀有货
	Lifelong = 3    // 生死之交：700 点起，解锁专属货
};

// 存档结构：声望点数 + 历史最高档（衰减下限/档位只升不降的依据）
// + 天数锚点（衰减与每日上限结算用）+ 累计计数（面板/成就用）。
// 档位本身不存，由点数与最高档推导（读档防改档刷折扣）。
USTRUCT(BlueprintType)
struct LASTDAWN_API FLDTraderReputationSaveData
{
	GENERATED_BODY()
	UPROPERTY(EditAnywhere, BlueprintReadWrite) int32 ReputationPoints = 0;
	UPROPERTY(EditAnywhere, BlueprintReadWrite)
	ELDTraderReputationTier HighestTier = ELDTraderReputationTier::Stranger;
	// 最近一次与游商打交道（交易/委托）的游戏天数；0 = 从未/未知，
	// 衰减不结算（新档/旧档兼容，不拿未知天数扣点）。
	UPROPERTY(EditAnywhere, BlueprintReadWrite) int32 LastInteractionDay = 0;
	// 衰减已结算到的游戏天数（防同一段不活跃期重复扣）。
	UPROPERTY(EditAnywhere, BlueprintReadWrite) int32 LastDecayAppliedDay = 0;
	// 每日交易涨点上限的计数锚点：LastTradeDay 当天已涨点数。
	UPROPERTY(EditAnywhere, BlueprintReadWrite) int32 LastTradeDay = 0;
	UPROPERTY(EditAnywhere, BlueprintReadWrite) int32 DailyTradeRepEarned = 0;
	UPROPERTY(EditAnywhere, BlueprintReadWrite) int32 TotalTradeCount = 0;
	UPROPERTY(EditAnywhere, BlueprintReadWrite) int32 TotalCommissionCount = 0;
	UPROPERTY(EditAnywhere, BlueprintReadWrite) int32 SaveVersion = 1;
};

// 声望点数变化（涨点/衰减后广播；读档恢复不广播）。
// Delta 为本次实际变化量（正涨负衰减，已钳制/封顶后的真值）。
DECLARE_DYNAMIC_MULTICAST_DELEGATE_TwoParams(FOnLDTraderReputationChanged,
	int32, NewPoints, int32, Delta);
// 档位提升（只升不降，故无降档事件）：Toast/成就集成订阅这个，
// 本组件不弹窗不播音（静默口径同繁荣度/成就）。
DECLARE_DYNAMIC_MULTICAST_DELEGATE_TwoParams(FOnLDTraderReputationTierUp,
	ELDTraderReputationTier, NewTier, FText, TierName);

UCLASS(ClassGroup = (LastDawn), meta = (BlueprintSpawnableComponent))
class LASTDAWN_API ULDTraderReputationComponent : public UActorComponent
{
	GENERATED_BODY()
public:
	ULDTraderReputationComponent();

	// ---- 数值骨架（蓝图可调，待真机手玩校准）----
	// 买入每花多少旧世币涨 1 点（向下取整，单笔至少 1 点）。
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "TraderReputation",
		meta = (ClampMin = "1"))
	int32 BuyCoinsPerRepPoint = 20;
	// 卖出每得多少旧世币涨 1 点（比买入慢，防卖垃圾刷声望）。
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "TraderReputation",
		meta = (ClampMin = "1"))
	int32 SellCoinsPerRepPoint = 30;
	// 交易涨点每日上限（委托不占此上限）。
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "TraderReputation",
		meta = (ClampMin = "0"))
	int32 DailyTradeRepCap = 40;
	// 完成一条普通委托（每日委托等）涨点。
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "TraderReputation",
		meta = (ClampMin = "0"))
	int32 CommissionRepPoints = 15;
	// 完成游商专属委托涨点（集成方按委托来源区分传入）。
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "TraderReputation",
		meta = (ClampMin = "0"))
	int32 TraderCommissionRepPoints = 25;
	// 衰减宽限天数：连续这么多天没打交道后才开始衰减。
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "TraderReputation",
		meta = (ClampMin = "0"))
	int32 DecayGraceDays = 7;
	// 宽限期后每天衰减点数（且不跌破最高档门槛）。
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "TraderReputation",
		meta = (ClampMin = "0"))
	int32 DecayPointsPerDay = 1;

	UPROPERTY(BlueprintAssignable, Category = "TraderReputation")
	FOnLDTraderReputationChanged OnReputationChanged;
	UPROPERTY(BlueprintAssignable, Category = "TraderReputation")
	FOnLDTraderReputationTierUp OnTierUp;

	// ---- 查询（读缓存，HUD/面板每帧读也零成本）----
	UFUNCTION(BlueprintPure, Category = "TraderReputation")
	int32 GetReputationPoints() const { return ReputationPoints; }
	// 当前档位：点数档与历史最高档取高（衰减不降档）。
	UFUNCTION(BlueprintPure, Category = "TraderReputation")
	ELDTraderReputationTier GetTier() const;
	UFUNCTION(BlueprintPure, Category = "TraderReputation")
	static FText GetTierName(ELDTraderReputationTier Tier);
	// 档位门槛点数：陌生 0 / 熟客 100 / 老友 300 / 生死之交 700。
	UFUNCTION(BlueprintPure, Category = "TraderReputation")
	static int32 GetTierThreshold(ELDTraderReputationTier Tier);
	// 距下一档还差多少点（已最高档返回 0）；面板进度条用。
	UFUNCTION(BlueprintPure, Category = "TraderReputation")
	int32 GetPointsToNextTier() const;
	UFUNCTION(BlueprintPure, Category = "TraderReputation")
	bool IsTierAtLeast(ELDTraderReputationTier Tier) const
	{
		return static_cast<uint8>(GetTier()) >= static_cast<uint8>(Tier);
	}
	UFUNCTION(BlueprintPure, Category = "TraderReputation")
	int32 GetTotalTradeCount() const { return TotalTradeCount; }
	UFUNCTION(BlueprintPure, Category = "TraderReputation")
	int32 GetTotalCommissionCount() const { return TotalCommissionCount; }

	// ---- 档位增益（注入点见 Docs/TraderReputation.md）----
	// 买价倍率（<1 打折）：陌生 1.00 / 熟客 0.97 / 老友 0.93 /
	// 生死之交 0.88。游商 GetEffectiveBuyPrice 与繁荣度倍率连乘，
	// 向上取整、下限 1 币（合并倍率建议钳制不低于 0.75，见文档）。
	UFUNCTION(BlueprintPure, Category = "TraderReputation|Benefits")
	float GetBuyPriceMultiplier() const;
	// 收购价倍率（>1 加价）：陌生 1.00 / 熟客 1.03 / 老友 1.06 /
	// 生死之交 1.10。游商收购结算乘后向下取整、下限 1 币；
	// 不新鲜半价先乘腐败倍率再乘本倍率（顺序见文档）。
	UFUNCTION(BlueprintPure, Category = "TraderReputation|Benefits")
	float GetSellPriceMultiplier() const;
	// 稀有货解锁标记（老友起）：面板/游商据此放行稀有货行。
	UFUNCTION(BlueprintPure, Category = "TraderReputation|Benefits")
	bool HasRareStockUnlocked() const
	{
		return IsTierAtLeast(ELDTraderReputationTier::OldFriend);
	}
	// 专属货解锁标记（生死之交）：限量武器配件/特殊补给等。
	UFUNCTION(BlueprintPure, Category = "TraderReputation|Benefits")
	bool HasExclusiveStockUnlocked() const
	{
		return IsTierAtLeast(ELDTraderReputationTier::Lifelong);
	}
	// 通用解锁判定：货行带 RequiredTier 时面板逐行调本函数过滤
	// （未解锁行建议灰显「老友解锁」而非隐藏，让玩家有奔头）。
	UFUNCTION(BlueprintPure, Category = "TraderReputation|Benefits")
	bool IsStockTierUnlocked(ELDTraderReputationTier RequiredTier) const
	{
		return IsTierAtLeast(RequiredTier);
	}

	// ---- 事件入口（集成方在成交/交付成功后调用，失败不调）----
	// 一笔交易成交：bIsBuy=true 时 Coins 为实付旧世币（折扣后），
	// false 时为实收旧世币。DayCount 传当前游戏天数（昼夜系统
	// DayCount），用于每日上限重置与衰减惰性结算；传 <=0 表示
	// 天数未知，只涨点不结算衰减/上限（不推荐，见文档）。
	// 返回本次实际涨点（每日上限封顶后可能为 0）。
	UFUNCTION(BlueprintCallable, Category = "TraderReputation")
	int32 NotifyTradeCompleted(bool bIsBuy, int32 Coins, int32 DayCount);
	// 完成一条委托：bIsTraderCommission 区分游商专属委托（涨点
	// 更多）。接 ULDQuestComponent::OnQuestCompleted 时按 QuestId
	// 是否游商委托判定传入（口径见文档）。返回实际涨点。
	UFUNCTION(BlueprintCallable, Category = "TraderReputation")
	int32 NotifyCommissionCompleted(FName QuestId, bool bIsTraderCommission,
		int32 DayCount);
	// 新的一天（黎明，集成方在昼夜跨天/每日委托刷新同序调用）：
	// 惰性结算衰减。没打交道的日子也只在这里扣一次，不轮询。
	// 返回本次衰减点数（>=0）。
	UFUNCTION(BlueprintCallable, Category = "TraderReputation")
	int32 NotifyNewDay(int32 DayCount);

	// ---- 存档收集/恢复（集成见文档，v28 字段建议）----
	FLDTraderReputationSaveData ExportState() const;
	// 恢复：钳制点数/计数，最高档取存档与点数档较大者防回退；
	// 不广播、不标脏（同繁荣度口径，防读档重播升档 Toast）。
	void ImportState(const FLDTraderReputationSaveData& Data);

private:
	int32 ReputationPoints = 0;
	ELDTraderReputationTier HighestTier = ELDTraderReputationTier::Stranger;
	int32 LastInteractionDay = 0;
	int32 LastDecayAppliedDay = 0;
	int32 LastTradeDay = 0;
	int32 DailyTradeRepEarned = 0;
	int32 TotalTradeCount = 0;
	int32 TotalCommissionCount = 0;

	// 点数对应的档位（不含最高档保底）。
	static ELDTraderReputationTier TierForPoints(int32 Points);
	// 涨点统一入口：更新点数/最高档，广播变化与升档，标存档脏。
	// 返回实际涨点。
	int32 AddReputation(int32 Points);
	// 天数推进惰性结算：重置每日交易计数 + 衰减（宽限/下限口径
	// 见类注释）。DayCount<=0 或未推进时无动作。返回衰减点数。
	int32 AdvanceToDay(int32 DayCount);
	// 记一次打交道（刷新衰减宽限锚点）。
	void TouchInteraction(int32 DayCount);
};

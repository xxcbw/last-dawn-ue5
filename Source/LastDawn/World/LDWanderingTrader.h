#pragma once
#include "CoreMinimal.h"
#include "GameFramework/Character.h"
#include "TimerManager.h"
#include "Systems/LDTraderReputationComponent.h" // ELDTraderReputationTier（库存行 RequiredTier/声望折扣）
#include "LDWanderingTrader.generated.h"

class UDataTable;
class UStaticMeshComponent;
class UMaterialInstanceDynamic;
class ULDInventoryComponent;
class ALDWanderingTrader;
class ALDDayNightCycle;

// 交易请求：玩家白天在营地交互且在距离内时广播，集成方（主角
// Interact 分支先绑本委托、HUD 打开交易面板 UI/LDTradeWidget）
// 收到后开面板并传入本游商。未绑定监听时 Interact 返回 false
// 无动作（本类不直接碰 HUD，与 ALDStorageChest 开箱委托同口径）。
DECLARE_DYNAMIC_MULTICAST_DELEGATE_TwoParams(FOnLDTradeOpenRequested, ALDWanderingTrader*, Trader, AActor*, Interactor);
// 库存变化（买入扣库存/黎明刷新后）：交易面板听这个事件驱动
// 回刷，不轮询；背包侧变化走背包自己的 OnInventoryChanged，
// 面板两个都绑（同储物面板口径）。
DECLARE_DYNAMIC_MULTICAST_DELEGATE_OneParam(FOnLDTraderStockChanged, ALDWanderingTrader*, Trader);
// 到场/离场（黎明到营地、入夜离开）：面板打开期间游商离场时
// 集成方据此关面板；HUD 交互提示也可听这个刷新。
DECLARE_DYNAMIC_MULTICAST_DELEGATE_TwoParams(FOnLDTraderPresenceChanged, ALDWanderingTrader*, Trader, bool, bPresent);

// 游商库存一行：物品 + 买价（玩家付旧世币）+ 卖价（玩家卖同
// 种物品得币，约为买价 40%，防买低卖高套利）+ 当前库存量。
// MaxStock 是黎明刷新到的满额（构造默认表里 StockCount 与
// MaxStock 同值；蓝图改表时两个都填，刷新只认 MaxStock）。
USTRUCT(BlueprintType)
struct LASTDAWN_API FLDTraderStockEntry
{
	GENERATED_BODY()
	UPROPERTY(EditAnywhere, BlueprintReadWrite) FName ItemId = NAME_None;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, meta = (ClampMin = "1")) int32 BuyPrice = 1;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, meta = (ClampMin = "0")) int32 SellPrice = 0;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, meta = (ClampMin = "0")) int32 StockCount = 0;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, meta = (ClampMin = "0")) int32 MaxStock = 0;
	// 声望解锁档（游商声望，Docs/TraderReputation.md）：Stranger
	// =常售；OldFriend=稀有货、Lifelong=专属货。未达档时面板
	// 灰显标「老友解锁」且 TryBuy 同样校验拒绝（防绕面板）。
	UPROPERTY(EditAnywhere, BlueprintReadWrite) ELDTraderReputationTier RequiredTier = ELDTraderReputationTier::Stranger;
};

// 只收不卖的收购价一行（木/石/废铁等材料游商不备货、但收）：
// 玩家卖材料/食物换旧世币的来源，价格低于同类在售品卖价口径。
USTRUCT(BlueprintType)
struct LASTDAWN_API FLDTraderSellPrice
{
	GENERATED_BODY()
	UPROPERTY(EditAnywhere, BlueprintReadWrite) FName ItemId = NAME_None;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, meta = (ClampMin = "1")) int32 SellPrice = 1;
};

// 存档里的一行剩余库存（v14）：只存 ItemId + 剩余量，价格/
// MaxStock 不落盘，读档按当前库存表口径钳制（数值调整后旧档
// 自动跟新口径，与护甲存档同理）。按 ItemId 对号而非行下标：
// 蓝图改表顺序/增删行不串货（见 ImportState）。
USTRUCT(BlueprintType)
struct LASTDAWN_API FLDWanderingTraderStockSaveEntry
{
	GENERATED_BODY()
	UPROPERTY() FName ItemId = NAME_None;
	UPROPERTY() int32 StockCount = 0;
};

// 游商当日库存存档（v14，纯数据无 UObject 引用；全图只放一名
// 游商，与伙伴犬同口径单结构体、不按 TraderId 对号）：
// - bHasTraderStock=false = 本档没有游商库存数据（旧档默认，
//   或写档时关卡里没找到游商）：ImportState 直接返回、绝不拿
//   空库存覆盖活游商；恢复侧另按读入版本 <14 整段跳过（见
//   ULDSaveSubsystem），旧档库存按黎明刷新逻辑正常生成。
// - StockDay = 这批库存所属的刷新日（运行时 LastRefreshDay）：
//   DayCount 在午夜递增，故午夜后、黎明前（夜里）存档时
//   StockDay 是前一天、小于存档 DayCount，属正常——读档后
//   黎明边沿照常刷新。0 = 写档时游商尚未做过昼夜同步、刷新
//   日未知，读档按恢复后的当前天数认领这批库存（不触发刷货）。
USTRUCT(BlueprintType)
struct LASTDAWN_API FLDWanderingTraderSaveData
{
	GENERATED_BODY()
	UPROPERTY() bool bHasTraderStock = false;
	UPROPERTY() int32 StockDay = 0;
	UPROPERTY() TArray<FLDWanderingTraderStockSaveEntry> StockCounts;
};

// ============================================================================
// 游商（营地交易，末世生存对标《明日之后》商人，只借玩法不抄
// 素材）：白天在晨光营地摆摊卖食物/医疗/弹药/种子等，收材料/
// 食物换旧世币（LDItems::OldCoinItemId）；入夜离开（隐藏+关
// 碰撞），黎明回来并刷新库存到满额。
// - 本体是独立 ACharacter，不继承 ALDCampNpcCharacter：不进营地
//   人口登记（NpcId 机制与核心五人绑定）、无生存/受击组件，
//   感染者与玩家武器都打不死他（夜袭目标口径不受影响）；骨骼
//   网格 C++ 留空，蓝图子类在 Mesh 组件指定正常人类幸存者模型
//   （Quaternius CC0，与 NPC 同口径，禁止僵尸模型）。未指定
//   网格时靠摊位拼装件（货箱/货盒/背包/铺盖卷，引擎 Cube 染色
//   灰黄低饱和、非白膜）标识摊位，人形待蓝图批次。
// - 手机架构：不开 Tick。昼夜状态/朝向走 0.5s 低频定时器
//   （与营地 NPC 转向同节奏，≤2Hz、单 Actor）：查昼夜系统
//   ALDDayNightCycle::IsNight（无黎明委托可绑，黎明边沿在昼夜
//   系统内部，见 LDDayNightCycle.h；故低频检查边沿——夜->昼
//   刷新库存+到场、昼->夜离场，读档/调试跳时按落点同步显隐，
//   不逐天补刷）。默认均衡档零常驻渲染负载：摊位拼装 4 个静态
//   网格组件、无阴影无碰撞（胶囊除外），夜晚整体隐藏。
// - 交易原子性（硬口径，不扣钱不吞物）：TryBuy/TrySell 先全量
//   预检（到场/库存/币够/背包容量，容量按「先扣后入」模拟
//   扣币/扣物腾出的格与负重），预检不过一格不动并回中文原因；
//   执行顺序先扣后入，入包若仍有剩余（预检与执行之间被事件
//   监听改动、溢出暂存抢格等异常路径）把已扣部分经背包
//   GrantItems 返还（装不下进溢出暂存），任何路径不丢币/物。
//   库存只在买入成功后扣；卖出物品不进游商库存（收购即离场
//   口径，防买回套利与库存膨胀），黎明刷新回满额。
// - 可卖判定：有收购价（库存表卖价或收购价表）且非任务物品
//   （Category==QuestItem 或 bDroppable=false，与背包丢弃判定
//   同口径）、非旧世币本身、非带耐久单件（护甲耐久件不收，
//   防耐久价值无法定价）；未知物品不收。价格表只含已登记
//   物品（Systems/LDItemTypes 内置默认表），改表加新品须先登记。
// - 腐败下游（Docs/FoodSpoilage.md 第 9 条）：档位只认腐败
//   组件 GetSlotBand。卖给游商时腐败档食物一律拒收（不扣、
//   不计价，TrySell 原因分因提示，可作陷阱诱饵）；不新鲜档
//   收购价 ×StaleSellPriceMultiplier（默认 0.5，向下取整、
//   下限 1 币，如生肉 4->2、烤鱼 9->4、食料 5->2）；新鲜/
//   不腐全价。卖出顺序先不新鲜后新鲜（先清临期货），逐格
//   按计划扣（TakeOneFromSlot），聚合量/计价/扣除三者同源。
//   游商卖给玩家的货不卖腐败货：库存表无新鲜度概念，TryBuy
//   入包件按新货对账新鲜 100（腐败组件对账口径），天然新货。
// - 游商声望（2027-01-01 接线，Docs/TraderReputation.md）：
//   买价乘繁荣度×声望倍率（合并钳制不低于 0.75，最高档
//   声望单项 88 折）、收购价乘声望倍率（最高 +10%，不新鲜
//   半价先乘腐败倍率再乘声望、向下取整下限 1 币，逐件与
//   卖全部同源）；成交成功才 NotifyTradeCompleted 涨点
//   （每日上限 40 防刷在组件内），失败路径不涨；稀有/专属
//   货行 RequiredTier 未达档 TryBuy 拒绝。声望组件挂主角，
//   本类经 Inventory->GetOwner() 查找（同繁荣度注入方式），
//   无组件时倍率=1、锁定行不可买（不假装解锁）。
// - 库存进存档（v14）：当日各商品剩余量 + 刷新日 StockDay
//   落盘（FLDWanderingTraderSaveData，收集/恢复在
//   ULDSaveSubsystem 的 WorldData 段、与伙伴犬同位置口径），
//   同日读档不再重置满额刷货；买入成功标脏走自动存合并，
//   读档恢复不标脏（防自动存回环，同储物箱口径）。旧档
//   （v13 及以前）无此字段：恢复侧按读入版本 <14 整段跳过
//   ImportState，库存保持当前状态、由既有昼夜定时器的黎明/
//   跨天刷新逻辑正常生成，不报错也不拿空数据覆盖。
// 【集成接线点】
// 1. 主角 Interact 射线/近距分支：已加游商分支（绑
//    OnTradeOpenRequested 后调 Interact，不回落采集）；处理函数
//    ALDPlayerCharacter::HandleTraderOpenRequested 已接
//    ULDTouchHUDWidget::OpenTrade(Trader)（懒创建交易面板、与
//    背包/储物等面板互斥、关面板调面板 CloseTradeSession、
//    入夜离场经面板 OnClosed 自动关），HUD 未就绪播错误音不假开。
// 2. 关卡摆放：create_main_level.py WANDERING_TRADER_PLACEMENTS
//    幂等摆 1 名于营地（TraderId=Trader_Camp_01 认领标记，非
//    存档对号）；ld_validate_camp01 校验、ld_generate_camp01
//    重建保留。
// 3. 旧世币来源目前只有卖物给游商（开局 0 币，先卖材料换币
//    再买货的闭环）；任务奖励/掉落发币待集成方另接。
// ⚠️ 未编译验证（本机无 UE 环境），价格/库存均为骨架值待真机
// 手玩调；摊位拼装与人形网格待蓝图/真机看。
// ============================================================================
UCLASS(Blueprintable)
class LASTDAWN_API ALDWanderingTrader : public ACharacter
{
	GENERATED_BODY()
public:
	ALDWanderingTrader();
	virtual void BeginPlay() override;
	virtual void EndPlay(const EEndPlayReason::Type EndPlayReason) override;

	// 摊位拼装件（构造期定形，蓝图指定人形网格后保留作摊位；
	// 相对坐标以胶囊中心为原点、地面在 z=-88，见 .cpp）
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Trader|Visual")
	UStaticMeshComponent* StallCrateMesh = nullptr;   // 身前货箱（摊面）
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Trader|Visual")
	UStaticMeshComponent* GoodsBoxMesh = nullptr;     // 货箱上小货盒
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Trader|Visual")
	UStaticMeshComponent* BackpackMesh = nullptr;     // 身侧大背包
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Trader|Visual")
	UStaticMeshComponent* BedrollMesh = nullptr;      // 背包上铺盖卷

	// 认领标记（关卡摆放/校验用，非存档对号；改名须同步三脚本）
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Trader")
	FName TraderId = TEXT("Trader_Camp_01");
	// 显示名（交易面板标题/交互提示）
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Trader")
	FText DisplayName;
	// 交互距离（cm，与主角 InteractRange 350、NPC 对齐）
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Trader",
		meta = (ClampMin = "0.0"))
	float InteractRange = 350.f;
	// 物品定义表（可选；未配则用内置默认表，与背包组件同口径。
	// 若背包配了外部表，本游商应配同一张表，否则可卖判定/堆叠
	// 口径与背包侧不一致）
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Trader")
	UDataTable* ItemTable = nullptr;
	// 库存表（构造填默认 29 件，含武器配件 10 件各限量 1；蓝图可整表覆盖，黎明按 MaxStock
	// 刷新。改表注意卖价须低于买价，防套利）
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Trader")
	TArray<FLDTraderStockEntry> Stock;
	// 收购价表（只收不卖的材料/食物；与库存表同 ItemId 时以
	// 库存表卖价为准，本表同项被忽略）
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Trader")
	TArray<FLDTraderSellPrice> SellPrices;
	// 玩家靠近时缓慢转身面向玩家（与昼夜检查同一定时器）
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Trader|FacePlayer")
	bool bFacePlayerWhenNear = true;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Trader|FacePlayer",
		meta = (ClampMin = "0.0"))
	float FacePlayerRange = 600.f;
	// 不新鲜档食物收购价倍率（向下取整、下限 1 币；腐败档
	// 拒收、新鲜/不腐全价，见类注释。骨架值待真机手玩调）
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Trader",
		meta = (ClampMin = "0.0", ClampMax = "1.0"))
	float StaleSellPriceMultiplier = 0.5f;

	UPROPERTY(BlueprintAssignable, Category = "Trader|Interact")
	FOnLDTradeOpenRequested OnTradeOpenRequested;
	UPROPERTY(BlueprintAssignable, Category = "Trader")
	FOnLDTraderStockChanged OnStockChanged;
	UPROPERTY(BlueprintAssignable, Category = "Trader")
	FOnLDTraderPresenceChanged OnPresenceChanged;

	// 统一交互入口（主角 Interact 命中本游商时调用，签名与
	// NPC/储物箱同口径；Interactor 传空按玩家 Pawn 算距离）。
	// 白天到场、距离内且有监听时广播 OnTradeOpenRequested 返回
	// true（集成方开交易面板）；夜晚离场/超距/无监听返回 false
	// 无动作，状态看 GetInteractPrompt。无监听不假装开面板，
	// 与储物箱无监听不假开箱同口径。
	UFUNCTION(BlueprintCallable, Category = "Trader|Interact")
	bool Interact(AActor* Interactor);
	// HUD 交互提示文案（如「与游商交易」「游商夜里不在营地，
	// 天亮再来」）；文案暂为中文直写，未接本地化表。
	UFUNCTION(BlueprintPure, Category = "Trader|Interact")
	FText GetInteractPrompt() const;
	// 是否在营地摆摊（白天 true；夜晚隐藏+关碰撞，射线/近距
	// 兜底都选不中）
	UFUNCTION(BlueprintPure, Category = "Trader|Interact")
	bool IsPresent() const { return bPresent; }

	// ---- 查询（交易面板渲染/预检用，全部纯读不改状态）----
	UFUNCTION(BlueprintPure, Category = "Trader")
	TArray<FLDTraderStockEntry> GetStock() const { return Stock; }
	// 收购价：库存表卖价优先，其次收购价表；无价返回 0（不收）
	UFUNCTION(BlueprintPure, Category = "Trader")
	int32 GetSellPrice(FName ItemId) const;
	// 实际买入价：库存表 BuyPrice 乘繁荣度折扣×游商声望折扣
	// （GetTraderBuyPriceMultiplier × GetBuyPriceMultiplier，
	// 合并倍率钳制不低于 0.75 防双满级连乘过低；向上取整、
	// 下限 1 币；无对应组件该项倍率=1）。
	// TryBuy 结算与交易面板显示共用本函数防价签/扣币漂移。
	UFUNCTION(BlueprintPure, Category = "Trader")
	int32 GetEffectiveBuyPrice(ULDInventoryComponent* Inventory, int32 StockIndex) const;
	// 该物品能否卖给游商（有收购价 + 非任务物品 + 非旧世币；
	// 带耐久单件的排除在面板聚合/TrySell 按格口径另判）
	UFUNCTION(BlueprintPure, Category = "Trader")
	bool IsSellable(FName ItemId) const;

	// ---- 交易（面板点格调用；失败不扣钱不吞物，OutReason 回
	// 中文原因供状态行显示，成功 OutReason 为成交说明）----
	// 买 1 件库存表第 StockIndex 行：扣买价旧世币、入包 1 件、
	// 库存 -1。声望未达 RequiredTier（稀有/专属货）/库存空/
	// 币不够/背包满（含负重）/游商离场均失败
	// 且一格不动（预检与返还口径见类注释）。
	UFUNCTION(BlueprintCallable, Category = "Trader")
	bool TryBuy(ULDInventoryComponent* Inventory, int32 StockIndex, FString& OutReason);
	// 卖 Count 件 ItemId（Count<=0 卖背包内该物品全部可卖量）：
	// 扣物、入包收购价合计旧世币。只扣无耐久堆叠（带耐久单件
	// 不收，聚合量与实际扣除量一致）；腐败档拒收不扣不计价
	// （卖全部时腐败件留在包里、原因注明件数；只有腐败件时
	// 整单拒绝并分因提示），不新鲜档半价先卖。任务物品/旧世
	// 币/无收购价/数量不足/币装不下（9999 一格仍装不下时整单
	// 拒绝，不部分成交）均失败且一格不动。返回实际卖出件数
	// 经 OutSoldCount（失败为 0）。
	UFUNCTION(BlueprintCallable, Category = "Trader")
	bool TrySell(ULDInventoryComponent* Inventory, FName ItemId, int32 Count,
		int32& OutSoldCount, FString& OutReason);
	// 背包内该物品可卖量（无耐久堆叠合计，腐败档食物不计；
	// 不可卖物品返回 0）。面板右栏聚合与卖全部数量以此为
	// 准，与 TrySell 扣除口径一致。
	UFUNCTION(BlueprintPure, Category = "Trader")
	int32 CountSellableInBackpack(ULDInventoryComponent* Inventory, FName ItemId) const;
	// 背包内该物品腐败档件数（游商拒收量；面板据此显示
	// 「腐败 xN 拒收」原因行，集成点见 Docs/FoodSpoilage.md
	// 第 9 条；不可卖物品/非易腐恒 0）
	UFUNCTION(BlueprintPure, Category = "Trader")
	int32 CountSpoiledInBackpack(ULDInventoryComponent* Inventory, FName ItemId) const;
	// 下一件卖出的实际收购价（卖出顺序先不新鲜后新鲜：
	// 背包里有不新鲜档时为半价、无则全价；无可卖件返回 0）。
	// 面板卖价显示应改用本函数防价签/实收漂移（现面板读
	// GetSellPrice 全价，集成点见 Docs 第 9 条）。
	UFUNCTION(BlueprintPure, Category = "Trader")
	int32 GetEffectiveSellPrice(ULDInventoryComponent* Inventory, FName ItemId) const;
	// 卖全部总价（逐件按档计价求和：不新鲜半价、新鲜/不腐全价、
	// 腐败拒收不计；与 TrySell 卖全部实收同源，面板全卖价签用，
	// 防 SellPrice*Count 在新旧混杂时高估）。无可卖件返回 0。
	UFUNCTION(BlueprintPure, Category = "Trader")
	int32 GetSellAllValue(ULDInventoryComponent* Inventory, FName ItemId) const;

	// 黎明刷新库存到 MaxStock 并广播（昼夜定时器边沿自动调；
	// 蓝图/调试也可手动调，重复调用无副作用）
	UFUNCTION(BlueprintCallable, Category = "Trader")
	void RefreshStockAtDawn();

	// ---- 存档（v14 接线见类注释；收集/恢复由 ULDSaveSubsystem
	// 在 WorldData 段统一做，本类不碰存档槽位）----
	// 导出当日库存快照（各行剩余量 + 刷新日）；只在存档瞬间
	// 调用一次，无 Tick、无世界扫描。
	FLDWanderingTraderSaveData ExportState() const;
	// 恢复当日库存：按 ItemId 对号写回剩余量并钳到 [0, 当前
	// MaxStock]，档里没有的行（更新后新增商品）保持当前量、
	// 档里有而表里已删的条目忽略；同步刷新日/昼夜边沿守卫与
	// 到场显隐，防读档后 0.5s 定时器把恢复的库存误判跨天刷
	// 掉（调用前昼夜天数/时刻须已恢复，存档子系统顺序已保证，
	// 见 ULDSaveSubsystem::ApplyPlayerAndWorldState）。
	// bHasTraderStock=false 时整段无动作。恢复后广播
	// OnStockChanged 供交易面板事件驱动回刷；不标脏。
	void ImportState(const FLDWanderingTraderSaveData& Data);

private:
	// 昼夜/朝向低频检查（0.5s 定时器，非 Tick）：同步到场/离场、
	// 夜->昼边沿刷新库存、到场时面向玩家
	UFUNCTION() void HandlePresenceCheck();
	// 按昼夜落点同步显隐（到场显示+开碰撞、离场隐藏+关碰撞），
	// 状态变化才广播 OnPresenceChanged
	void SetPresent(bool bInPresent);
	// 摊位拼装落地（引擎 Cube+染色，BeginPlay 一次；蓝图已给
	// 拼装件指定网格则不动该件）
	void EnsureStallVisuals();
	void ApplyPlaceholderTint(UMaterialInstanceDynamic*& Mid,
		UStaticMeshComponent* MeshComp, const FLinearColor& Color);
	// 容量模拟：从背包扣 RemoveId×RemoveCount 后，AddId 还能入
	// 包多少件（格子+负重，模拟扣物腾格/腾重；带耐久格不接受
	// 并入，与背包 CapacityFor 同口径）。交易预检专用。
	int32 CapacityAfterRemoval(const ULDInventoryComponent* Inventory,
		FName RemoveId, int32 RemoveCount, FName AddId) const;
	// 按格扣除计划版容量模拟（TrySell 逐格计划专用：格下标
	// -> 扣件数，与实际 TakeOneFromSlot 扣除同格，腾格/腾重
	// 精确；其余口径同 CapacityAfterRemoval）
	int32 CapacityAfterSlotRemovals(const ULDInventoryComponent* Inventory,
		const TMap<int32, int32>& SlotRemovals, FName RemoveId, FName AddId) const;
	// 当前游戏天数（昼夜系统 DayCount，弱引用缓存复用；无昼夜
	// 系统返回 0=未知，声望组件据此只涨点不结算衰减/上限）。
	int32 ResolveCurrentDayCount();
	// 成交成功后涨游商声望（TryBuy/TrySell 成功路径末尾调，
	// Coins 为实付/实收旧世币；每日上限 40 在组件内封顶）。
	void NotifyReputationTradeCompleted(ULDInventoryComponent* Inventory,
		bool bIsBuy, int32 Coins);

	bool bPresent = true;      // BeginPlay 按昼夜落点校正
	bool bWasNight = false;    // 上次检查的昼夜（边沿判定）
	bool bPresenceInit = false;
	int32 LastRefreshDay = -1; // 上次黎明刷新的 DayCount（防同日重复刷）
	FTimerHandle PresenceTimer;
	// 昼夜系统弱引用缓存（首次检查时解析，失效才重查，避免
	// 0.5s 定时器每拍全图 GetActorOfClass 扫描）
	TWeakObjectPtr<ALDDayNightCycle> CachedDayNight;
	// 占位动态材质（仅拼装件创建；UPROPERTY 防 GC）
	UPROPERTY(Transient)
	UMaterialInstanceDynamic* StallTintMaterial = nullptr;
	UPROPERTY(Transient)
	UMaterialInstanceDynamic* GoodsTintMaterial = nullptr;
	UPROPERTY(Transient)
	UMaterialInstanceDynamic* BackpackTintMaterial = nullptr;
	UPROPERTY(Transient)
	UMaterialInstanceDynamic* BedrollTintMaterial = nullptr;
};

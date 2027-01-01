#pragma once
#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "Systems/LDItemTypes.h" // FLDItemAmount（点内剩余/搜刮产出）
#include "LDLootRefreshPoint.generated.h"

class UBoxComponent;
class USceneComponent;
class UStaticMeshComponent;
class UMaterialInstanceDynamic;
class ULDInventoryComponent;
class ALDDayNightCycle;
class ALDLootRefreshPoint;

// 搜刮点档位：决定冷却天数、基础掉落表与稀有物概率。
// 与既有 ALDScavengePoint 的分工：那边是「类型决定掉落、
// 秒级冷却+黎明再生」的野外散点；本类是「档位决定价值、
// 按游戏日冷却」的建筑内固定搜刮点（柜子/货架/药柜），
// 刷新节奏以天计，支撑玩家按路线规划每日搜刮。
UENUM(BlueprintType)
enum class ELDLootRefreshTier : uint8
{
	Common   UMETA(DisplayName = "普通"), // 冷却 1 游戏日，稀有 5%
	Quality  UMETA(DisplayName = "优质"), // 冷却 2 游戏日，稀有 15%
	Military UMETA(DisplayName = "军用")  // 冷却 3 游戏日，稀有 35%
};

// 搜刮点外观/场景类型：决定占位拼装外形、显示名与一条
// 场景风味掉落（医院出药、超市出食水）。与档位独立配置，
// 推荐搭配见 Docs/LootRefresh.md（药柜可普通/优质，军用
// 箱配军用档）；配错不报错，只影响风味行与外形。
UENUM(BlueprintType)
enum class ELDLootRefreshKind : uint8
{
	RuinedCabinet     UMETA(DisplayName = "废墟柜子"),
	SupermarketShelf  UMETA(DisplayName = "超市货架"),
	HospitalCabinet   UMETA(DisplayName = "医院药柜"),
	MilitaryCrate     UMETA(DisplayName = "军用补给箱")
};

// 掉落表一行：Chance01=1 为必出；Min/Max 为命中时数量区间。
// ItemId 必须已在物品表登记（Systems/LDItemTypes.cpp
// DefaultDefs），未登记的 Id 掷骰时跳过并警告——背包
// AddItem 对未知物品拒收，留在点里只会变成拿不走的死物
// （同 ALDScavengePoint 口径）。稀有池行 Chance01 不参与
// 掷骰（稀有命中后在池内等概率抽一行），只用 Min/Max。
USTRUCT(BlueprintType)
struct LASTDAWN_API FLDLootRefreshEntry
{
	GENERATED_BODY()
	UPROPERTY(EditAnywhere, BlueprintReadWrite) FName ItemId = NAME_None;
	UPROPERTY(EditAnywhere, BlueprintReadWrite,
		meta = (ClampMin = "0.0", ClampMax = "1.0")) float Chance01 = 1.f;
	UPROPERTY(EditAnywhere, BlueprintReadWrite,
		meta = (ClampMin = "1")) int32 MinCount = 1;
	UPROPERTY(EditAnywhere, BlueprintReadWrite,
		meta = (ClampMin = "1")) int32 MaxCount = 1;
};

// 搜刮点存档（纯数据，无 UObject 引用，与
// FLDScavengePointSaveData 同口径）。已接存档 v29
// （FLDWorldSaveData.LootRefreshPoints 全图每点一条按
// LootPointId 对号，旧档 <29 整段跳过）。
// LootPointId 是对号标记：关卡预置填唯一值（如
// LootRefresh_Hospital_01）；留空 BeginPlay 按落点坐标
// 派生 LootRefresh_<X>_<Y>（同落点叠放两点会撞 Id，
// 存档只捕获第一点，集成批收集时须警告，同搜刮点口径）。
// RemainingLoot 存「还没拿走的物资」本身：满包留剩余的
// 状态原样落盘，读档不重掷、不刷满（防满包+读档刷稀有）。
// bLooted=true 时 RemainingLoot 应为空，冷却以 ReadyDay
// （绝对游戏天数，DayCount 口径）为准：读档时当前天数
// 已 >= ReadyDay 立即刷新，未到则等 AdvanceDay/交互检查
// 推进到 ReadyDay——离线跨天靠存档 DayCount 本身推进，
// 不另扣离线时长。RemainingCooldownDays 是导出当刻的
// 剩余天数快照（ReadyDay - 当日），只作人工查档/旧数据
// 兜底：ReadyDay<=0 而它 >0 时按「读档当日 + 剩余」
// 重建 ReadyDay。Tier/Kind 只作校验记录，读档以关卡
// 配置为准不覆盖（关卡改档位后旧档按新档刷新）。
USTRUCT(BlueprintType)
struct LASTDAWN_API FLDLootRefreshSaveData
{
	GENERATED_BODY()
	// 本结构版本（当前 2，与全局存档版本分开）：字段只往
	// 尾部加；<=1 按旧版读（无 bDiscovered，默认 false，
	// 导入时 bLooted 的点推定已发现，见 ImportState），
	// >2 读已知字段并 Warning。结构 v2 只在尾部加
	// bDiscovered 一个 bool：v29 数组本就全图每点一条、
	// 每次写档全量捕获，发现状态搭同一条记录落盘即可，
	// 不需要为它升全局存档版（旧 v29 档缺此字段反序列
	// 化为 false，靠 bLooted 推定+走近再发现兜底）。
	UPROPERTY() int32 StructVersion = 2;
	UPROPERTY() FName LootPointId = NAME_None;
	UPROPERTY() bool bLooted = false;
	UPROPERTY() TArray<FLDItemAmount> RemainingLoot;
	// 刷新目标天（绝对 DayCount；bLooted 时有效，0=未知）
	UPROPERTY() int32 ReadyDay = 0;
	// 导出当刻剩余冷却天数快照（兜底/查档用，见上）
	UPROPERTY() int32 RemainingCooldownDays = 0;
	// 校验记录（不覆盖关卡配置）
	UPROPERTY() ELDLootRefreshTier Tier = ELDLootRefreshTier::Common;
	UPROPERTY() ELDLootRefreshKind Kind = ELDLootRefreshKind::RuinedCabinet;
	// 是否已被玩家发现（结构 v2 尾加）：发现后才上小地图/
	// 大地图标记（走近 DiscoveryRadiusCm 内或交互过，见
	// MarkDiscovered）；未发现不画、不剧透点位（同未解锁
	// 路牌不画口径）。只置 true 不回退（发现是单向知识）。
	UPROPERTY() bool bDiscovered = false;
};

// 点内物资变化（被拿走一部分/搜空进冷却/刷新）：UI 提示、
// 地图标记听这个，不用轮询。搜空与刷新另有专用委托。
DECLARE_DYNAMIC_MULTICAST_DELEGATE_OneParam(FOnLDLootRefreshChanged,
	ALDLootRefreshPoint*, Point);
// 搜空进入冷却：CooldownDays 为本次冷却天数、ReadyDay 为
// 刷新目标天（Toast「已搜空，约 X 天后刷新」用）
DECLARE_DYNAMIC_MULTICAST_DELEGATE_ThreeParams(FOnLDLootRefreshLooted,
	ALDLootRefreshPoint*, Point, int32, CooldownDays, int32, ReadyDay);
// 冷却到期刷新出新一批物资（黎明批量推进/交互惰性检查/
// ForceRefresh 都走这里）
DECLARE_DYNAMIC_MULTICAST_DELEGATE_OneParam(FOnLDLootRefreshRefreshed,
	ALDLootRefreshPoint*, Point);
// 首次被玩家发现（走近/交互）：Toast「发现搜刮点」/图鉴
// 听这个；读档恢复已发现不广播（同路牌解锁读档口径）
DECLARE_DYNAMIC_MULTICAST_DELEGATE_OneParam(FOnLDLootRefreshDiscovered,
	ALDLootRefreshPoint*, Point);

// ============================================================================
// 搜刮点刷新（建筑内固定搜刮点：废墟柜子/超市货架/医院
// 药柜/军用补给箱；末世生存对标《明日之后》搜刮玩法，
// 只借玩法不抄素材）
// - 闭环：交互搜刮 -> 物资逐项真入包（满包不吞、剩余留
//   点）-> 全部拿走才标记搜空进冷却（普通 1 日/优质 2 日/
//   军用 3 日，按游戏日 DayCount 推进）-> 到期自动刷新
//   新一批，稀有物概率随档位提升（5%/15%/35%，命中后
//   从档位稀有池抽一行）。还剩物资的点不刷新、不补满——
//   「留一件等刷新」不能成为最优解（同搜刮点/采集节点
//   黎明再生口径）；拿完最后一件才起冷却。
// - 满包不吞（硬口径）：TryLoot 逐项调背包 AddItem，只
//   按实际入包件数（Count - AddItem 返回的剩余）扣点内
//   物资；装不下的部分原样留在点里，bLooted 只在点内
//   清空时才置位。不走 GrantItems 溢出暂存，点本身就是
//   暂存（同尸体搜刮/搜刮点口径）。逐项真入包而非逐项
//   CapacityFor 预检：多物品的格子/负重是累计消耗，
//   预检口径会互相高估，真入包的返回值才是权威。
// - 手机架构：不开 Tick、不起任何定时器。冷却只记目标天
//   ReadyDay，刷新靠事件/惰性检查：① 集成方在黎明边沿
//   调静态 AdvanceAllToDay(DayCount) 批量推进（注册表
//   弱引用，全图点位一次整数比较）；② 玩家交互/TryLoot
//   前自查一次昼夜天数（睡眠跳时醒来立刻可搜，不依赖
//   集成方是否接了黎明钩子）。无昼夜系统且无人调
//   AdvanceDay 时不猜天数、不刷新（状态未知不猜，同搜刮
//   点无昼夜口径），只警告一次。默认均衡档负载 = 6 个
//   基础形件 + 零常驻开销。
// - 占位视觉不是白膜：引擎基础形按类型拼装+灰黄低饱和
//   末世色染色（柜体/货架层板/药柜暗红十字标/军绿箱），
//   搜空后柜门/箱盖掀开、货架顶层物资块消失，一眼看出
//   搜过没有。全部无碰撞（HitBox 只挡 Visibility 供
//   Interact 射线 + Pawn 防穿模，不挡感染者/战斗射线，
//   柜子不是掩体）、无阴影、CullDistanceCm 外不绘制。
//   正式网格批次可换软引用网格，数值/交互/存档口径不变。
// - 交互命名与主角对齐：Interact(AActor*) 同储物箱/搜刮
//   点签名，距离内直接 TryLoot 进交互者背包；战斗按钮
//   常驻、物品栏屏幕中间正下方布局不受影响（本类不碰
//   HUD，提示文案走 GetInteractPrompt，Toast 归集成方）。
// 【集成接线（待主线，详见 Docs/LootRefresh.md）】
// 1. 主角 Interact 射线分支加 Cast<ALDLootRefreshPoint>
//    -> Interact(this)；满包一件都装不下 Interact 返回
//    false，主角据 GetInteractPrompt/HasLoot 出「背包已
//    满」Toast，不假装搜刮成功。
// 2. 黎明边沿（昼夜系统/任务组件 StartDawnDay 处）调
//    ALDLootRefreshPoint::AdvanceAllToDay(DayCount)；
//    不接也能靠交互惰性检查刷新，只是地图标记不预刷新。
// 3. 存档：v29 已接（LootRefreshPoints 对号恢复）；发现
//    状态结构 v2 尾加 bDiscovered 同条记录落盘，不升
//    全局版（理由见 FLDLootRefreshSaveData 注释）。
// 4. 关卡摆放：逐点填 LootPointId/Tier/Kind，校验 Id
//    唯一（建议见文档摆放表）。
// ⚠️ 未编译验证（本机无 UE 环境），数值均为骨架值待真机手玩调。
// ============================================================================
UCLASS(Blueprintable)
class LASTDAWN_API ALDLootRefreshPoint : public AActor
{
	GENERATED_BODY()
public:
	ALDLootRefreshPoint();
	virtual void BeginPlay() override;
	virtual void EndPlay(const EEndPlayReason::Type EndPlayReason) override;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "LootRefresh")
	USceneComponent* Root = nullptr;
	// 拼装件（构造期建 6 件，BeginPlay 按类型定形染色；
	// 未用到的隐藏）。无碰撞、不投阴影（默认均衡档阴影
	// 预算留给建筑/角色），交互与防穿靠 HitBox。
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "LootRefresh")
	TArray<UStaticMeshComponent*> Parts;
	// 交互/阻挡盒：Visibility 供 Interact 射线命中、Pawn
	// 防穿模；不挡感染者/战斗射线（同搜刮点口径）。盒体
	// 尺寸 BeginPlay 按类型调整。
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "LootRefresh")
	UBoxComponent* HitBox = nullptr;

	// 存档对号标记：关卡预置填唯一值；留空按落点坐标派生
	// （见存档结构注释）
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "LootRefresh")
	FName LootPointId = NAME_None;
	// 档位：冷却天数/基础掉落/稀有概率（改档位须在
	// BeginPlay 前，运行时改不重掷已生成物资、冷却目标
	// 天不变，下轮刷新起按新档）
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "LootRefresh")
	ELDLootRefreshTier Tier = ELDLootRefreshTier::Common;
	// 外观/场景类型：外形/显示名/风味掉落行
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "LootRefresh")
	ELDLootRefreshKind Kind = ELDLootRefreshKind::RuinedCabinet;
	// 显示名（提示文案用）；留空按类型取默认名
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "LootRefresh")
	FText DisplayName;
	// 交互距离（cm，与主角 InteractRange 350、搜刮点对齐）
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "LootRefresh",
		meta = (ClampMin = "0.0"))
	float InteractRange = 350.f;
	// 占位视觉距离裁剪（cm）：超出不绘制，标记靠地图不靠
	// 远景模型；60m 外柜体本就看不清，省移动端批次
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "LootRefresh|Visual",
		meta = (ClampMin = "0.0"))
	float CullDistanceCm = 6000.f;
	// 发现半径（cm）：玩家走近此距离内即标记已发现、上
	// 地图（小地图 2Hz 标记刷新顺带判定，无 Tick/定时器；
	// 交互过也算发现）。默认 60m 与占位视觉裁剪同量级：
	// 看得见柜体的大致范围才上图，未去过的点不剧透。
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "LootRefresh|Marker",
		meta = (ClampMin = "0.0"))
	float DiscoveryRadiusCm = 6000.f;
	// 冷却天数覆盖：0 = 按档位默认（普通 1/优质 2/军用 3）；
	// >0 用覆盖值（关卡逐点调节奏，如新手区普通点填 1
	// 不变、远征区军用点填 4 拉长远征周期）
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "LootRefresh|Loot",
		meta = (ClampMin = "0", ClampMax = "30"))
	int32 CooldownDaysOverride = 0;
	// 稀有概率覆盖：<0 = 按档位默认（5%/15%/35%）；
	// 0 = 本点不出稀有；>0 用覆盖值（钳 0~1）
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "LootRefresh|Loot",
		meta = (ClampMin = "-1.0", ClampMax = "1.0"))
	float RareChanceOverride = -1.f;
	// 自定义基础掉落表：非空时覆盖「档位基础表+类型风味
	// 行」（关卡/蓝图逐点调参）；稀有池仍按档位掷（关稀有
	// 把 RareChanceOverride 填 0）。ItemId 须已在物品表登记
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "LootRefresh|Loot")
	TArray<FLDLootRefreshEntry> LootTable;

	UPROPERTY(BlueprintAssignable, Category = "LootRefresh")
	FOnLDLootRefreshChanged OnLootChanged;
	UPROPERTY(BlueprintAssignable, Category = "LootRefresh")
	FOnLDLootRefreshLooted OnLooted;
	UPROPERTY(BlueprintAssignable, Category = "LootRefresh")
	FOnLDLootRefreshRefreshed OnRefreshed;
	UPROPERTY(BlueprintAssignable, Category = "LootRefresh")
	FOnLDLootRefreshDiscovered OnDiscovered;

	// ---- 搜刮 ----
	// 搜刮主接口：先做一次到期刷新检查，再把点内物资逐项
	// 真入包（满包不吞，见类注释），OutTakenLoot 为本次
	// 实际入包清单（同 Id 合并，HUD 飘字/Toast 用）；有任
	// 何一件入包返回 true。Inventory 为空/已搜空冷却中/
	// 满包一件都装不下返回 false 且点内不动、OutTakenLoot
	// 清空。点内清空时置 bLooted 并按档位起冷却、广播
	// OnLooted；部分拿走只广播 OnLootChanged，剩余留点
	// 等腾包后再搜（不算重复搜刮、不起冷却）。
	UFUNCTION(BlueprintCallable, Category = "LootRefresh|Interact")
	bool TryLoot(ULDInventoryComponent* Inventory,
		TArray<FLDItemAmount>& OutTakenLoot);
	// 统一交互入口（主角 Interact 射线命中本点时调用，同
	// 搜刮点签名；Interactor 传空按玩家 Pawn 算距离并找其
	// 背包）。超距/无背包/已搜空/满包返回 false 无动作，
	// 状态看 GetInteractPrompt。
	UFUNCTION(BlueprintCallable, Category = "LootRefresh|Interact")
	bool Interact(AActor* Interactor);
	// HUD 交互提示文案（如「搜刮医院药柜」「医院药柜已
	// 搜空，约 2 天后刷新」）；中文直写未接本地化表。
	// const 纯读不触发刷新检查（提示刷新节流调用不改状态；
	// 到期未刷新的点提示仍显示搜空，玩家走近交互即刷——
	// 接了黎明 AdvanceAllToDay 后标记与提示同步准确）。
	UFUNCTION(BlueprintPure, Category = "LootRefresh|Interact")
	FText GetInteractPrompt() const;

	// ---- 查询（纯读，UI/标记节流刷新用）----
	// 点内剩余物资快照（预览/满包预判用；真搜刮走 TryLoot）
	UFUNCTION(BlueprintPure, Category = "LootRefresh")
	TArray<FLDItemAmount> GetRemainingLoot() const { return RemainingLoot; }
	UFUNCTION(BlueprintPure, Category = "LootRefresh")
	bool HasLoot() const { return !RemainingLoot.IsEmpty(); }
	// 是否已搜空进冷却（HasLoot 为假且本值为真 = 冷却中；
	// 两者同假只出现在未 BeginPlay/坏档导入瞬间）
	UFUNCTION(BlueprintPure, Category = "LootRefresh")
	bool IsLooted() const { return bLooted; }
	// 显示名（DisplayName 为空时按类型默认名）
	UFUNCTION(BlueprintPure, Category = "LootRefresh")
	FText GetDisplayName() const;
	// 本点冷却天数（覆盖值优先，否则按档位 1/2/3）
	UFUNCTION(BlueprintPure, Category = "LootRefresh")
	int32 GetCooldownDays() const;
	// 本点稀有概率（覆盖值优先，否则按档位 5%/15%/35%）
	UFUNCTION(BlueprintPure, Category = "LootRefresh")
	float GetRareChance() const;
	// 刷新目标天（绝对 DayCount；未搜空返回 0）
	UFUNCTION(BlueprintPure, Category = "LootRefresh")
	int32 GetReadyDay() const { return bLooted ? ReadyDay : 0; }
	// 还剩多少游戏日刷新（未搜空返回 0；已到期未检查
	// 返回 0。按最近已知天数算，提示/存档快照共用）
	UFUNCTION(BlueprintPure, Category = "LootRefresh")
	int32 GetRemainingCooldownDays() const;
	// 是否已发现（地图标记显隐判定；未发现不画不剧透）
	UFUNCTION(BlueprintPure, Category = "LootRefresh|Marker")
	bool IsDiscovered() const { return bDiscovered; }
	// 标记已发现（小地图走近判定/Interact/蓝图剧情指路
	// 调）：首次发现标脏存档+广播 OnDiscovered 返回 true，
	// 已发现幂等返回 false。单向不回退。
	UFUNCTION(BlueprintCallable, Category = "LootRefresh|Marker")
	bool MarkDiscovered();
	// 注册表全部在册搜刮点（地图标记数据源，同路牌
	// GetAllSigns 口径；弱引用失效项顺手剔除）
	static TArray<ALDLootRefreshPoint*> GetAllPoints();

	// ---- 天数推进/刷新 ----
	// 推进到 CurrentDay（DayCount 口径）：已搜空且
	// CurrentDay >= ReadyDay 时刷新新一批并返回 true；
	// 未搜空/未到期/天数倒退（读档回旧天）返回 false 无
	// 动作（倒退不回滚已刷新物资、不延长冷却）。集成方
	// 黎明边沿可逐点调，或用静态 AdvanceAllToDay 批量。
	UFUNCTION(BlueprintCallable, Category = "LootRefresh")
	bool AdvanceDay(int32 CurrentDay);
	// 读昼夜系统天数做一次到期检查（Interact/TryLoot 内部
	// 已调；集成方标记刷新前也可手动调）。无昼夜系统返回
	// false 不猜天数。返回本次是否刷新。
	UFUNCTION(BlueprintCallable, Category = "LootRefresh")
	bool RefreshIfDue();
	// 立即刷新一批（调试/自动化验证/剧情事件强制刷新）：
	// 清冷却、按掉落表重掷、刷视觉、广播。点内还有物资时
	// 调用会整批覆盖——正常玩法只在搜空到期时触发，
	// 调试直调自担（同搜刮点 RegenerateLoot 口径）。
	UFUNCTION(BlueprintCallable, Category = "LootRefresh")
	void ForceRefresh();
	// 黎明批量推进（集成钩子）：对注册表内全部搜刮点调
	// AdvanceDay，返回本次刷新点数。注册表弱引用、失效
	// 项顺手剔除；一天一次 O(点位数) 整数比较，手机无感。
	UFUNCTION(BlueprintCallable, Category = "LootRefresh")
	static int32 AdvanceAllToDay(int32 CurrentDay);

	// ---- 掉落表（静态，供关卡脚本/文档核对/验证读表）----
	// 档位基础表（不含类型风味行与稀有池）
	static TArray<FLDLootRefreshEntry> DefaultTierLootTable(ELDLootRefreshTier InTier);
	// 类型风味行（叠加在档位基础表之后掷，同 Id 合并）
	static TArray<FLDLootRefreshEntry> KindFlavorLootTable(ELDLootRefreshKind InKind);
	// 档位稀有池（稀有命中后等概率抽一行，Chance01 不用）
	static TArray<FLDLootRefreshEntry> RareLootPool(ELDLootRefreshTier InTier);
	// 档位默认冷却天数 / 稀有概率（数值单一来源）
	static int32 DefaultCooldownDays(ELDLootRefreshTier InTier);
	static float DefaultRareChance(ELDLootRefreshTier InTier);

	// ---- 存档（v29 已接，结构见 FLDLootRefreshSaveData）----
	FLDLootRefreshSaveData ExportState() const;
	// 导入恢复：剩余物资清洗（合并同 Id、丢 <=0 与未登记
	// Id 并警告）；bLooted 且 ReadyDay 已到期立即刷新、
	// 未到期保持搜空等推进；bLooted 但 ReadyDay/剩余都
	// 无效视为冷却已到直接刷新不留死点。LootPointId/Tier/
	// Kind 以关卡配置为准不被存档覆盖（不一致只警告）。
	// 须在 BeginPlay 之后、昼夜天数已恢复时调用；不标脏
	// （读档不触发自动存，同搜刮点 ImportState 口径）。
	void ImportState(const FLDLootRefreshSaveData& Data);

private:
	// 按掉落表掷一批进 RemainingLoot（基础+风味+稀有，
	// 同 Id 合并，未登记 Id 跳过警告；全没掷中保底首个
	// 合法行，搜刮点永不空转一轮）
	void RollLoot();
	// 掷一行进 RemainingLoot（概率判定在调用方或本函数
	// 内按 bCheckChance；稀有池行传 false 只抽数量）
	void AddRolledEntry(const FLDLootRefreshEntry& Entry, bool bCheckChance);
	// 刷新落地（ForceRefresh/AdvanceDay/ImportState 共用）：
	// 清冷却、重掷、刷视觉；标脏/广播按调用方口径开关
	// （读档导入不标脏不广播，正常刷新两者都做）
	void RefreshInternal(bool bMarkDirty, bool bBroadcast);
	// 搜空落地：置 bLooted、按当日+冷却天数定 ReadyDay、
	// 刷视觉、标脏、广播 OnLooted+OnLootChanged。当日取
	// 昼夜天数，取不到用最近已知天数（都未知按第 1 天，
	// 冷却照样成立、AdvanceDay 推进即刷，不留死点）
	void EnterCooldown();
	// 当前游戏天数（昼夜系统优先并更新最近已知天数；
	// 无昼夜系统返回最近已知天数，可能为 0=未知）
	int32 ResolveCurrentDay();
	// 昼夜系统弱引用解析（失效后重试，找到为止只警告一次）
	ALDDayNightCycle* ResolveDayNight();
	// 按类型拼装外形（引擎基础形+染色，BeginPlay 一次；
	// 蓝图已给拼装件指定网格时不覆盖该件）
	void EnsureVisuals();
	// 按搜空/有物资刷柜门开合（搜刮/刷新/读档调用）
	void RefreshVisual();
	// 占位色写入（动态材质实例 Color/BaseColor/Tint 同名
	// 参数，与搜刮点占位色同口径；无 MID 时静默）
	void ApplyPlaceholderTint(UMaterialInstanceDynamic*& Mid,
		UStaticMeshComponent* MeshComp, const FLinearColor& Color);

	// 点内剩余物资（BeginPlay/刷新时掷骰生成；搜刮逐项
	// 扣除，满包剩余留在这里）
	TArray<FLDItemAmount> RemainingLoot;
	bool bLooted = false;
	// 已发现（地图标记用；存档结构 v2 bDiscovered 落盘，
	// 读档恢复不广播不标脏）
	bool bDiscovered = false;
	// 刷新目标天（绝对 DayCount，bLooted 时有效）
	int32 ReadyDay = 0;
	// 最近已知游戏天数（AdvanceDay/昼夜解析更新；0=未知。
	// GetRemainingCooldownDays 与无昼夜时 EnterCooldown
	// 用它兜底，不猜未来天数）
	int32 LastKnownDay = 0;
	bool bDayNightMissingWarned = false;
	// 柜门/箱盖件下标与闭合姿态（RefreshVisual 掀盖用；
	// -1 = 本类型无门件，如货架走物资块显隐）
	int32 LidPartIndex = -1;
	FTransform LidClosedTransform;
	// 昼夜系统弱引用（关卡单例；销毁自动失效，下次重试）
	TWeakObjectPtr<ALDDayNightCycle> DayNight;
	// 占位动态材质（每件一个，缓存复用；UPROPERTY 防 GC）
	UPROPERTY(Transient)
	TArray<UMaterialInstanceDynamic*> PartTintMaterials;
};

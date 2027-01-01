#pragma once
#include "CoreMinimal.h"
#include "LDBuildPiece.h"
#include "Systems/LDItemTypes.h" // FLDItemAmount（建造/修理造价静态表）
#include "TimerManager.h"
#include "LDScarecrow.generated.h"

class UBoxComponent;
class UStaticMeshComponent;
class UMaterialInstanceDynamic;
class ALDScarecrow;
class ALDInfectedCharacter;
class ALDDayNightCycle;

// 稻草人存档（纯数据，与 FLDWatchtowerSaveData 同口径）。
// 耐久不进本结构：走建造记录 Health 镜像（集成方经
// SyncDurability 同步，同瞭望塔/探照灯口径），不在两处各存
// 一份打架。被吸引名单/撕扯数是瞬时状态不存档，读档后首拍
// 扫描重判。ScarecrowId 关卡预置填唯一值，留空 BeginPlay 按
// 落点坐标派生 Scarecrow_Built_<X>_<Y>（同瞭望塔口径）。
// 存档段已接入 ULDSaveSubsystem（v44 集成批，见
// Docs/Scarecrow.md §5），WorldData.Scarecrows 按
// ScarecrowId 对号、旧档 <44 整段跳过。
USTRUCT(BlueprintType)
struct LASTDAWN_API FLDScarecrowSaveData
{
	GENERATED_BODY()
	UPROPERTY() FName ScarecrowId = NAME_None;
	// 引怪开关（玩家 Interact 停用后为 false，读档保持停用）
	UPROPERTY() bool bEnabled = true;
};

// HUD 显示状态（2027-01-01 HUD 角标批，Docs/Scarecrow.md
// §8）：小地图标记分色/形状与 HUD 状态小字共用同一判定口，
// 判定优先级 Destroyed > Broken > Disabled > Tearing >
// Functioning——破损待修比停用更需要玩家处理，故破损优先于
// 停用显示；撕扯中是生效的子态（正在掉耐久），单独成档让
// 玩家一眼看出「在生效」还是「正被撕」。
UENUM(BlueprintType)
enum class ELDScarecrowHUDState : uint8
{
	Disabled,   // 已停用（完好但玩家关了引怪）
	Functioning,// 生效中（启用未破损，无怪在撕）
	Tearing,    // 被撕扯中（撕扯距离内有感染者，耐久在掉）
	Broken,     // 已撕烂失效（耐久 <=30%，待修理）
	Destroyed   // 彻底损坏（耐久归零）
};

// HUD 数据口快照（纯读聚合，无副作用）：小地图 ≤2Hz 标记
// 刷新与 HUD 小字低频对账各读一次，不逐帧调、不进 Tick。
USTRUCT(BlueprintType)
struct LASTDAWN_API FLDScarecrowHUDInfo
{
	GENERATED_BODY()
	UPROPERTY(BlueprintReadOnly, Category = "Scarecrow|HUD")
	ELDScarecrowHUDState State = ELDScarecrowHUDState::Disabled;
	// 耐久百分比整数（0~100，钳制；上限异常为 0 时按 0）
	UPROPERTY(BlueprintReadOnly, Category = "Scarecrow|HUD")
	int32 DurabilityPercent = 0;
	// 最近一拍被吸引数 / 撕扯数（同 GetAttractedCount 口径）
	UPROPERTY(BlueprintReadOnly, Category = "Scarecrow|HUD")
	int32 AttractedCount = 0;
	UPROPERTY(BlueprintReadOnly, Category = "Scarecrow|HUD")
	int32 TearingCount = 0;
};

// 被吸引数变化：集成方绑此委托上 HUD 标记角标/新手引导
// （「稻草人引住了 3 只」）。只在数量变化时广播，不是逐拍
// 事件（1Hz 扫描同数不重发，防刷屏）。
DECLARE_DYNAMIC_MULTICAST_DELEGATE_TwoParams(FOnLDScarecrowAttractedChanged,
	ALDScarecrow*, Scarecrow, int32, AttractedCount);
// 破损状态翻转：耐久跌到 <=30% 失效（bBroken=true，停止
// 引怪、感染者失去兴趣散开）或修理回 30% 以上恢复
// （bBroken=false）时广播，集成方上 Toast/小地图标记变色。
// 本类不直接碰 HUD（同瞭望塔口径：设施广播、集成方表现）。
DECLARE_DYNAMIC_MULTICAST_DELEGATE_TwoParams(FOnLDScarecrowBrokenChanged,
	ALDScarecrow*, Scarecrow, bool, bBroken);
// 修理请求：破损态玩家 Interact 时广播，集成方扣
// RepairCosts() 材料后回调 RepairByAmount/RepairToFull
// （本类不直接碰背包，同尸体搜刮「设施广播、集成方结算」
// 口径）。未绑监听时 Interact 返回 false 无动作。
DECLARE_DYNAMIC_MULTICAST_DELEGATE_TwoParams(FOnLDScarecrowRepairRequested,
	ALDScarecrow*, Scarecrow, AActor*, Interactor);

// ============================================================================
// 稻草人诱饵（营地防御设施，2027-01-01 稻草人线）：十字木架
// 套破布衣、戴草帽的人形假人，靠人形轮廓把巡逻态感染者勾到
// 营地外围撕扯，给玩家/营地争取时间。与既有引怪手段分工：
// 锈铃罐（ALDNoiseDecoy）是扔出去的持续声源、12 秒一次性；
// 本类是固定建造设施、长期驻守、会被撕坏要修理，半径比铃声
// 小（基础 25m），贵在「一直都在」。
// - 引怪走现成接口不新造 AI：1Hz 扫描遍历
//   ALDInfectedCharacter，半径内、存活、控制器
//   State==Patrol 的调现成接口
//   ALDInfectedAIController::AttractToLocation(稻草人位置,
//   AttractDurationSeconds) 周期刷新（同噪音诱饵/手雷噪音/
//   照明弹口径）。追击/攻击玩家中的不打断——控制器 Tick 里
//   玩家感知分支优先于吸引分支，且本类只引 Patrol 态；
//   玩家贴在稻草人边上时感染者先追人、不理假人，这是刻意
//   的玩法边界（稻草人放营地外围、玩家别站它旁边），不是
//   bug。感知仍是纯距离球、无视线判定，隔墙同样被勾（与
//   既有 AI 同模型）。
// - ⚠️ AI 真实情况（查 LDInfectedAIController.cpp 实证）：
//   控制器只有 Patrol/Chase/Attack 三态，Attack 只认玩家
//   （Tick 内 Dist<=AttackRange 时 TryAttack(Player)），
//   没有「攻击建筑/假人」目标接口；被吸引的感染者走到
//   吸引点 150cm 外停步（控制器既有 >150 判定），不会自己
//   挥爪打稻草人。ALDInfectedCharacter::TryAttack(Target)
//   虽是公开函数，但只对带 ULDSurvivalComponent 的目标扣血，
//   建造件没有该组件，直接调它对稻草人零伤害。所以本类的
//   承伤由稻草人自己结算：扫描时统计已走到撕扯距离内、
//   仍在 Patrol 态且被本稻草人吸引的感染者，按只数折算
//   撕扯伤害扣自身耐久（带每秒总量上限节流，见下）。表现
//   上感染者围在假人边撕扯、假人耐久持续掉，玩法成立且不
//   改 AI。将来主线若给 AI 加建筑攻击目标，改走公开接口
//   ApplyTearingDamage 并把 bSelfApplyTearingDamage 关掉
//   防双算（接线方式见 Docs/Scarecrow.md §4）。
// - 吸引半径（骨架值，乘算口径）：
//     有效半径 = BaseAttractRadius(2500cm=25m)
//       × 昼夜系数（夜 NightRadiusScale 1.3 / 白天
//         DayRadiusScale 0.8）
//   即白天 20m / 夜晚 32.5m。夜里感染者视距 3200 与夜引
//   半径同界：夜袭时稻草人能把巡逻怪勾在营地外围，但玩家
//   自己别进怪的视距。昼夜判定读 ALDDayNightCycle::IsNight
//   （DawnHour=6 / DuskHour=19，同瞭望塔口径）；关卡无昼夜
//   系统时按白天算（bAssumeNightWhenNoDayNight=false，半径
//   取小的一侧，宁可少引不可误引全图）。
// - 耐久/破损：耐久即 Health/MaxHealth。耐久 <= 上限
//   BrokenHealthFraction（30%，同温室/织布机等设施破损线）
//   时假人被撕烂失效：停止引怪、不再承伤（感染者失去兴趣，
//   已发出的吸引计时自然过期后散回巡逻，不瞬间放怪）；
//   修理回 30% 以上自动恢复引怪。耐久归零为彻底损坏
//   （IsDestroyed），是否拆除归建造系统通用路径，本类仍可
//   经 RepairByAmount 修回（集成方决定允不允许）。
// - 承伤节流（防一群怪瞬间拆光）：每只撕扯中的感染者每秒
//   贡献 TearingDamagePerAttackerPerSecond，全体每秒总量
//   封顶 MaxTearingDamagePerSecond。骨架值下单只约 91 秒
//   撕到失效、4 只以上围攻约 23 秒失效——够夜袭时拖一波、
//   又不至于一个假人无敌钉死怪群。外部经
//   ApplyTearingDamage 进来的伤害吃同一每秒总量上限。
// - 音效（2027-01-01 稻草人音效批，Docs/Scarecrow.md §9）：
//   走 ULDAudioManager Catalog 三槽（ScarecrowTearing/
//   ScarecrowTornDown/ScarecrowRepaired，资产待配、未配
//   静默，清单见 Audio/README.md）。撕扯声在 1Hz 扫描拍内
//   节流触发（单座 TearingSoundIntervalSeconds 2.5s 一声
//   一次性音效、不建循环组件，管理器再加全局 0.9s 节流防
//   多座合唱）；撕烂/修好在破损翻转时各一声（与 Toast 同
//   事件），读档/生成时 SyncDurability 的初始翻转不播
//   （bAudioPrimed 首拍扫描后才武装，见 RefreshBrokenState）。
//   全部位置音效、40m 裁剪+平方衰减（Scarecrow 类别），
//   不开 Tick、不占常驻声道。
// - 手机架构：不开 Tick。1Hz 定时器扫描（ScanIntervalSeconds
//   代码钳制下限 1.0s，即最高 1Hz；多座稻草人相位由
//   BeginPlay 时刻天然错开）。每拍 GetAllActorsOfClass 扫
//   感染者（同瞭望塔/自动弩塔口径），距离一律
//   DistSquared2D 平方裁剪、无开方；先查存活
//   （Survival->IsAlive）再算距离，尸体/池内隐藏体不引。
//   停用/破损时整拍跳过感染者扫描（只做昼夜判定），均衡档
//   （约 1920×864~2218×1024 动态、阴影 2048、目标 60 帧
//   不烫）下单座开销可忽略。占位视觉基础形拼装染色非白膜
//   （十字木架+灰蓝破布衣+麦秸草帽，灰黄低饱和），全部不
//   投阴影、无碰撞（交互靠 HitBox 的 Visibility 阻挡），
//   状态色（破布衣/草帽倾斜）只在破损/开关翻转时刷。
// - 建造接线（v44 已集成，见 Docs/Scarecrow.md）：继承
//   ALDBuildPiece，构件表 Scarecrow 行 PieceClass 显式指
//   本类（同 TripwireAlarm/Watchtower 口径），造价/耐久走
//   BuildCosts()/SuggestedMaxHealth 静态口与构件表对齐；
//   ghost 预览可用 GetPlaceholderPartLayouts() 多件实形
//   （同瞭望塔口径）。
// ⚠️ 未编译验证（本机无 UE 环境），数值均为骨架值待真机手玩调。
// ============================================================================
UCLASS(Blueprintable)
class LASTDAWN_API ALDScarecrow : public ALDBuildPiece
{
	GENERATED_BODY()
public:
	ALDScarecrow();
	virtual void BeginPlay() override;
	virtual void EndPlay(const EEndPlayReason::Type EndPlayReason) override;

	// 建造构件 Id（ULDBuildingComponent::DefaultDefs 新增行
	// 行名，父级照此加行；建造 UI 列表读构件表自动出现
	// 「稻草人诱饵」）
	static FName BuildPieceId() { return FName(TEXT("Scarecrow")); }
	// 建造造价（造价即配方，建造系统原子扣除）：木材做十字
	// 木架与斜撑、纤维充当麦秸填充与绑扎、布料做破布衣裤。
	// 不用木板/废铁——稻草人是便宜消耗型防御，坏了不心疼、
	// 营地外围可多放几座（与瞭望塔营地级造价拉开量级）。
	static TArray<FLDItemAmount> BuildCosts();
	// 修理造价（破损后 Interact 广播 OnRepairRequested，集成
	// 方扣此表材料后回调 RepairToFull）：补麦秸+补布，不用
	// 再出木架的钱。
	static TArray<FLDItemAmount> RepairCosts();
	// 构件耐久上限建议值（与构件表 Scarecrow 行 MaxHealth
	// 一致，父级加行时填此值；构造期同步 MaxHealth/Health）。
	// 260：比自动弩塔 220 略厚（它就是来挨撕的）、远低于
	// 瞭望塔 400；配合承伤节流决定失效时长（见类注释）。
	static constexpr float SuggestedMaxHealth = 260.f;
	// 同值别名（与瞭望塔 BuildMaxHealth 命名对齐，集成方
	// 读哪个都行，两处恒等）
	static constexpr float BuildMaxHealth = SuggestedMaxHealth;
	// ghost 多件实形布局表（与本体占位拼装共用同一张部件表，
	// 预览=实物形状不漂移，同瞭望塔口径；草帽/土堆在 ghost
	// 里以方盒近似圆柱，形状可辨即可）
	static const TArray<FLDPreviewPartLayout>& GetPlaceholderPartLayouts();

	// 草帽帽檐（Cylinder）：破损时倾斜耷拉（RefreshVisual
	// 改相对旋转），完好时端正——状态一眼可辨，不靠 UI
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Scarecrow")
	UStaticMeshComponent* HatBrimMesh = nullptr;
	// 头（麻布袋+麦秸）：破损时低头歪向一侧
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Scarecrow")
	UStaticMeshComponent* HeadMesh = nullptr;
	// 破布衣躯干：状态色件（完好灰蓝/破损死灰/停用暗灰）
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Scarecrow")
	UStaticMeshComponent* ShirtMesh = nullptr;
	// 交互盒：Visibility 供 Interact 射线命中；不阻挡 Pawn
	// （木架占位无碰撞，玩家可从假人身边穿过——正式网格
	// 到位后由网格碰撞接管，骨架期宁可穿架不可实心堵路，
	// 同瞭望塔口径）
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Scarecrow")
	UBoxComponent* HitBox = nullptr;
	// 竖杆走继承 Mesh（横臂/袖子/裤腿/麦秸束等为拼装件，
	// 见 EnsureVisuals 部件表）

	// 存档对号标记：关卡预置可填唯一值；留空按落点坐标派生
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Scarecrow")
	FName ScarecrowId = NAME_None;
	// 交互距离（cm，与瞭望塔/绊索警报 350 对齐）
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Scarecrow",
		meta = (ClampMin = "0.0"))
	float InteractRange = 350.f;
	// 布置位置名（Toast 文案用，如「营地南门外」；留空集成方
	// 用通用文案。本类只透传不拼文案，本地化在集成方）
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Scarecrow")
	FText LocationLabel;

	// 基础吸引半径（cm）：昼夜系数乘算前的基准 25m
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Scarecrow|Attract",
		meta = (ClampMin = "0.0"))
	float BaseAttractRadius = 2500.f;
	// 白天半径系数：白天假人轮廓不唬人（0.8 -> 20m）
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Scarecrow|Attract",
		meta = (ClampMin = "0.05", ClampMax = "2.0"))
	float DayRadiusScale = 0.8f;
	// 夜晚半径系数：夜里人形轮廓更像活人（1.3 -> 32.5m，
	// 夜袭时把巡逻怪勾在营地外围）
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Scarecrow|Attract",
		meta = (ClampMin = "0.05", ClampMax = "2.0"))
	float NightRadiusScale = 1.3f;
	// 单拍吸引时长（s）：须大于扫描间隔，靠 1Hz 周期刷新
	// 维持吸引；稻草人失效/停用后最后一拍自然过期，怪在
	// 假人边再停留数秒才散回巡逻（同噪音诱饵哑火口径）。
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Scarecrow|Attract",
		meta = (ClampMin = "0.5"))
	float AttractDurationSeconds = 2.5f;
	// 扫描间隔（秒）：代码钳制下限 1.0（最高 1Hz，手机架构
	// 口径）；调大更省电但引怪/撕扯结算延迟等比增加
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Scarecrow|Attract",
		meta = (ClampMin = "1.0"))
	float ScanIntervalSeconds = 1.0f;
	// 关卡无 ALDDayNightCycle 时是否按夜间处理（默认 false：
	// 按白天小半径，宁可少引不可误引；与瞭望塔同为 false
	// 但理由相反——那边怕漏报、这边怕误引全图）
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Scarecrow|Attract")
	bool bAssumeNightWhenNoDayNight = false;
	// 开局是否启用引怪（关卡预置的废弃稻草人可填 false）
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Scarecrow|Attract")
	bool bStartEnabled = true;

	// 破损线：耐久 <= 上限此比例时失效停引（0.3，同温室/
	// 织布机等设施破损线）；修理回线以上自动恢复
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Scarecrow|Durability",
		meta = (ClampMin = "0.0", ClampMax = "0.9"))
	float BrokenHealthFraction = 0.3f;
	// 撕扯距离（cm，水平距）：被吸引的感染者走到此距离内
	// 算在撕扯假人。控制器停步点在吸引点 150cm 外、移动
	// 接受半径 80，300 容忍站位漂移又不至于隔空掉耐久。
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Scarecrow|Durability",
		meta = (ClampMin = "0.0"))
	float TearRange = 300.f;
	// 每只撕扯中感染者每秒撕掉的耐久（骨架值：不直接用
	// 感染者 AttackDamage 12/1.2s=10 点/秒，那样单只 18 秒
	// 就撕到失效、假人撑不过一波夜袭；2 点/秒单只约 91 秒）
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Scarecrow|Durability",
		meta = (ClampMin = "0.0"))
	float TearingDamagePerAttackerPerSecond = 2.f;
	// 每秒承伤总量上限（节流核心）：多少只围攻每秒最多掉
	// 这么多，防夜袭怪群瞬间拆光；8 点/秒时 4 只以上围攻
	// 约 23 秒撕到失效（可用耐久 182 / 8）
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Scarecrow|Durability",
		meta = (ClampMin = "0.0"))
	float MaxTearingDamagePerSecond = 8.f;
	// 是否由本类在扫描时自结算撕扯伤害（默认 true，当前
	// AI 无建筑攻击目标、靠此成立）。主线将来给 AI 接上
	// 建筑攻击并改走 ApplyTearingDamage 时关掉本开关，
	// 防同一只怪双算伤害。
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Scarecrow|Durability")
	bool bSelfApplyTearingDamage = true;
	// 撕扯声音效节流间隔（秒，单座口径）：撕扯是持续过程，
	// 不用循环组件常驻占声道，改在既有 1Hz 扫描拍内每隔
	// 此间隔播一声一次性稻草/布料撕扯声（首只撕扯立即播）。
	// 默认 2.5s、扫描 1Hz 量化后实际约每 3 拍一声；管理器
	// 另有全局 0.9s 节流，多座同撕不叠成合唱。资产未配时
	// 静默（见 Audio/README.md 待配清单）。
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Scarecrow|Audio",
		meta = (ClampMin = "0.5", ClampMax = "10.0"))
	float TearingSoundIntervalSeconds = 2.5f;

	UPROPERTY(BlueprintAssignable, Category = "Scarecrow")
	FOnLDScarecrowAttractedChanged OnAttractedCountChanged;
	UPROPERTY(BlueprintAssignable, Category = "Scarecrow")
	FOnLDScarecrowBrokenChanged OnBrokenChanged;
	UPROPERTY(BlueprintAssignable, Category = "Scarecrow")
	FOnLDScarecrowRepairRequested OnRepairRequested;

	// 统一交互入口（主角 Interact 射线命中时调用，同瞭望塔
	// 签名）：破损态广播 OnRepairRequested 请求修理（无监听
	// 返回 false）；完好态切换引怪启用/停用。超距返回 false。
	UFUNCTION(BlueprintCallable, Category = "Scarecrow|Interact")
	bool Interact(AActor* Interactor);
	// 状态提示文案（破损待修/引住几只/当前有效半径/开关动作）
	UFUNCTION(BlueprintPure, Category = "Scarecrow|Interact")
	FText GetInteractPrompt() const;

	// 当前有效吸引半径（cm）：基础半径 × 昼夜系数（夜晚
	// 状态取最近一拍扫描判定）。停用/破损时返回 0（不引怪）。
	UFUNCTION(BlueprintPure, Category = "Scarecrow|Attract")
	float GetEffectiveAttractRadius() const;
	// 是否正在引怪：启用 + 未破损（耐久在破损线以上）
	UFUNCTION(BlueprintPure, Category = "Scarecrow|Attract")
	bool IsFunctioning() const { return bEnabled && !IsBroken(); }
	// 破损失效：耐久 <= 上限 BrokenHealthFraction（上限为
	// 0 的异常配置按破损算，不引怪）
	UFUNCTION(BlueprintPure, Category = "Scarecrow|Durability")
	bool IsBroken() const;
	// 彻底损坏：耐久归零（拆除归建造系统通用路径）
	UFUNCTION(BlueprintPure, Category = "Scarecrow|Durability")
	bool IsDestroyed() const { return Health <= 0.f; }
	// 引怪开关
	UFUNCTION(BlueprintPure, Category = "Scarecrow|Attract")
	bool IsEnabled() const { return bEnabled; }
	// 最近一拍被本稻草人吸引的感染者数（HUD 标记角标用；
	// 停用/破损时为 0）
	UFUNCTION(BlueprintPure, Category = "Scarecrow|Attract")
	int32 GetAttractedCount() const { return AttractedCount; }
	// 最近一拍走到撕扯距离内正在撕假人的感染者数
	UFUNCTION(BlueprintPure, Category = "Scarecrow|Durability")
	int32 GetTearingCount() const { return TearingCount; }
	// 最近一拍判定的夜间状态（1Hz 更新；无昼夜系统时按
	// bAssumeNightWhenNoDayNight）
	UFUNCTION(BlueprintPure, Category = "Scarecrow|Attract")
	bool IsNightNow() const { return bNight; }
	// HUD 显示状态（优先级见 ELDScarecrowHUDState 注释；
	// 纯读判定，小地图标记/HUD 小字共用，不广播不标脏）
	UFUNCTION(BlueprintPure, Category = "Scarecrow|HUD")
	ELDScarecrowHUDState GetHUDState() const;
	// 耐久百分比整数 0~100（HUD 小字/标记耐久档位用；
	// 上限 <=0 异常配置按 0，不除零）
	UFUNCTION(BlueprintPure, Category = "Scarecrow|HUD")
	int32 GetDurabilityPercent() const;
	// HUD 数据口快照（状态+耐久%+引住/撕扯数一次读齐）
	UFUNCTION(BlueprintPure, Category = "Scarecrow|HUD")
	FLDScarecrowHUDInfo GetHUDInfo() const;

	// 显式设置引怪开关（Interact 切换走这里；停用时被吸引
	// 数清零并广播变化，已发出的吸引计时不撤销、自然过期。
	// 标脏进存档）
	UFUNCTION(BlueprintCallable, Category = "Scarecrow|Attract")
	void SetEnabled(bool bNewEnabled);
	// 立即扫一拍（集成方放置后/调试/蓝图强制同步用；平时
	// 1Hz 定时器自动扫，不要在 Tick 里调）
	UFUNCTION(BlueprintCallable, Category = "Scarecrow|Attract")
	void ForceScan();

	// 外部撕扯伤害入口（主线 AI 接线口，见类注释与
	// Docs/Scarecrow.md §4）：感染者攻击假人时调此口扣
	// 耐久，吃每秒总量上限节流（与自结算共用同一窗口），
	// 返回实际扣除量（被节流截断时小于 Amount）。破损/
	// 停用时返回 0 不承伤（假人已撕烂、怪失去兴趣）。
	// Attacker 仅作来源标记（日志/将来仇恨），可传空。
	UFUNCTION(BlueprintCallable, Category = "Scarecrow|Durability")
	float ApplyTearingDamage(float Amount, AActor* Attacker = nullptr);
	// 修理（集成方扣 RepairCosts 后回调）：恢复 Amount 点
	// 耐久（钳制到上限），修回破损线以上自动恢复引怪并
	// 广播 OnBrokenChanged(false)。返回实际恢复量。
	// 不扣材料、不标脏（材料与建造记录归集成方）。
	UFUNCTION(BlueprintCallable, Category = "Scarecrow|Durability")
	float RepairByAmount(float Amount);
	// 修满（同上，恢复到上限）
	UFUNCTION(BlueprintCallable, Category = "Scarecrow|Durability")
	float RepairToFull();
	// 建造系统耐久同步口（同瞭望塔 SyncDurability 口径）：
	// 外部改耐久走这里，MaxHealth 只升不降地抬到
	// max(当前上限, DurabilityCeiling, NewDurability)；
	// 跌破/修回破损线立即翻转失效状态并广播，不等下一拍。
	// 不广播修理事件、不标脏。
	UFUNCTION(BlueprintCallable, Category = "Scarecrow")
	void SyncDurability(float NewDurability, float DurabilityCeiling = 0.f);
	// 对象池回收/关卡重置：清吸引计数、恢复开局开关与视觉。
	// 不广播事件（同瞭望塔 ResetWatchtowerState 口径）。
	UFUNCTION(BlueprintCallable, Category = "Scarecrow")
	void ResetScarecrowState();

	// 存档导出/导入（集成状态见 FLDScarecrowSaveData 注释）。
	// ImportState 不广播事件；ScarecrowId 以本座配置/派生为
	// 准不被存档覆盖；破损状态由耐久镜像决定、导入后按当前
	// Health 重判。须在 BeginPlay 之后调用。
	FLDScarecrowSaveData ExportState() const;
	void ImportState(const FLDScarecrowSaveData& Data);

private:
	// 扫描一拍（1Hz）：昼夜判定 -> 停用/破损整拍跳过 ->
	// 感染者半径扫描（距离平方裁剪）引 Patrol 态 ->
	// 撕扯距离内计数并自结算承伤（节流）-> 计数变化广播
	void ScanOnce();
	// 昼夜判定：缓存弱引用失效时重查；关卡无昼夜系统时按
	// bAssumeNightWhenNoDayNight，并隔 10 拍才重试查找
	// （防无昼夜关卡每拍全图扫一遍找不存在的 Actor，
	// 同瞭望塔口径）
	bool ResolveIsNight();
	// 破损状态翻转检测：与缓存比对，翻转才广播
	// OnBrokenChanged 并刷视觉（耐久变化入口统一调这里）；
	// 翻转且音效已武装（bAudioPrimed）时同事件播撕烂/修好
	// 声，读档/生成初始同步翻转不播
	void RefreshBrokenState(bool bBroadcast);
	// 撕扯声节流触发（ScanOnce 拍内调，无常驻 Tick/循环
	// 组件）：撕扯数>0 且距上次播声满
	// TearingSoundIntervalSeconds 才经 AudioManager 播一声；
	// 无论播成与否（超距/全局节流/资产未配）都记账下次
	// 时刻，防每拍重试。管理器缺席/资产未配静默。
	void MaybePlayTearingSound(int32 InTearingCount);
	// 承伤结算核心（自结算与外部入口共用）：每秒窗口内
	// 总量封顶 MaxTearingDamagePerSecond，返回实际扣除量；
	// 扣除后 RefreshBrokenState 翻转失效
	float ApplyDamageThrottled(float Amount);
	// 被吸引数赋值并在变化时广播（bBroadcast=false 静默，
	// 重置/读档用）
	void SetAttractedCount(int32 NewCount, bool bBroadcast);
	// 占位拼装（BeginPlay 一次）：按部件表挂引擎
	// Cube/Cylinder 染色，蓝图已指定网格时不覆盖
	void EnsureVisuals();
	// 按破损/开关刷破布衣颜色与草帽/头倾斜（只在状态元组
	// 翻转时真正写材质/旋转）
	void RefreshVisual();
	void ApplyPlaceholderTint(UMaterialInstanceDynamic*& Mid,
		UStaticMeshComponent* MeshComp, const FLinearColor& Color);

	// 昼夜系统缓存（弱引用，失效时按重试节奏重新查找）
	TWeakObjectPtr<ALDDayNightCycle> CachedDayNight;
	// 无昼夜系统时的重试倒计时（拍数）：>0 时本拍不重查
	int32 DayNightRetryCountdown = 0;

	bool bEnabled = true;
	bool bNight = false;
	// 破损状态缓存（翻转检测用；IsBroken 实时判定与此缓存
	// 最多差一次耐久变化入口，广播口径以缓存翻转为准）
	bool bBrokenCached = false;
	int32 AttractedCount = 0;
	int32 TearingCount = 0;
	// 承伤节流窗口：窗口起始世界时刻与窗口内已扣总量
	// （固定 1 秒窗口，自结算 1Hz 与外部高频调用共用）
	double DamageWindowStartTime = -1.0;
	float DamageAppliedInWindow = 0.f;
	// 上次已应用到视觉的状态元组编码（-1=未应用）：
	// 破损/启用各占一位，避免重复写材质/旋转
	int32 AppliedVisualState = -1;
	// 上次撕扯声世界时刻（游戏时间；负大值=未播过，首只
	// 撕扯立即播）。撕烂/修好翻转与重置时回负大值，下次
	// 撕扯重新立即播。不进存档（瞬时状态，读档首拍重判）。
	double LastTearingSoundTimeSeconds = -1000.0;
	// 音效武装标记：首拍扫描/玩家交互/外部撕扯/修理入口
	// 之后才播撕烂/修好声。生成/读档时建造系统紧随
	// BeginPlay 调 SyncDurability 落残血、破损翻转是「初始
	// 状态对齐」不是刚被撕烂，不播（同 Toast 绑定时已破损
	// 不补弹口径）；真实撕扯/修理路径都会先武装再翻转。
	bool bAudioPrimed = false;

	// 拼装件（构造期定形、BeginPlay 挂网格染色；与各自的
	// 染色材质一一对应，顺序即部件表顺序）
	UPROPERTY(Transient)
	TArray<UStaticMeshComponent*> AssemblyParts;
	UPROPERTY(Transient)
	TArray<UMaterialInstanceDynamic*> AssemblyTints;
	UPROPERTY(Transient)
	UMaterialInstanceDynamic* PoleTintMaterial = nullptr;
	UPROPERTY(Transient)
	UMaterialInstanceDynamic* HatBrimTintMaterial = nullptr;
	UPROPERTY(Transient)
	UMaterialInstanceDynamic* HeadTintMaterial = nullptr;
	UPROPERTY(Transient)
	UMaterialInstanceDynamic* ShirtTintMaterial = nullptr;

	FTimerHandle ScanTimer;
	// 引怪遍历复用数组（容量保留，扫描热路径不反复分配；
	// GetAllActorsOfClass 填充前会清空内容但保留容量，
	// 同噪音诱饵口径）
	TArray<AActor*> ScratchInfected;
};

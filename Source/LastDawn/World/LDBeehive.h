#pragma once
#include "CoreMinimal.h"
#include "LDBuildPiece.h" // FLDPreviewPartLayout（占位拼装/ghost 共用布局表）
#include "Systems/LDItemTypes.h" // FLDItemAmount（建造造价）
#include "Systems/LDSeasonComponent.h" // ELDSeason（季节倍率口径）
#include "TimerManager.h"
#include "LDBeehive.generated.h"

class UBoxComponent;
class UStaticMeshComponent;
class UMaterialInstanceDynamic;
class ALDWeatherSystem;
class ALDBeehive;

// 蜂箱停产原因（HUD 提示/调试查询；优先级即判定顺序：
// 无蜂群 > 安家中 > 冬季 > 酸雨 > 寒潮 > 普通雨 > 受惊 >
// 蜂蜜仓满。多个原因叠加只报最靠前的一个，提示不刷屏）
UENUM(BlueprintType)
enum class ELDBeehivePauseReason : uint8
{
	None,        // 产蜜中
	NoColony,    // 空箱，等野蜂群安家/人工引入
	Settling,    // 蜂群安家适应期，未开始产蜜
	Winter,      // 冬季蜂群抱团不出巢，停产
	AcidRain,    // 酸雨中蜜蜂不出巢
	ColdSnap,    // 寒潮中蜜蜂不出巢
	Rain,        // 普通雨中蜜蜂不出巢
	Agitated,    // 收获后蜂群受惊，短暂不产蜜
	StorageFull  // 蜂蜜仓已满，等收获腾位
};

// 一次收获的产出包（与 FLDLivestockHarvestResult 同口径）：
// 经 OnBeehiveHarvested 委托 / TryHarvest 出参交给集成方
// 入包，本类不直接碰背包。bStung/StingDamage 为本次收获
// 的被蛰结算（已直接扣血，见类注释；集成方只做提示）。
USTRUCT(BlueprintType)
struct LASTDAWN_API FLDBeehiveHarvestResult
{
	GENERATED_BODY()
	UPROPERTY(BlueprintReadOnly, Category = "Beehive") FName HoneyItemId = NAME_None;
	UPROPERTY(BlueprintReadOnly, Category = "Beehive") int32 HoneyCount = 0;
	UPROPERTY(BlueprintReadOnly, Category = "Beehive") FName BeeswaxItemId = NAME_None;
	UPROPERTY(BlueprintReadOnly, Category = "Beehive") int32 BeeswaxCount = 0;
	UPROPERTY(BlueprintReadOnly, Category = "Beehive") bool bStung = false;
	UPROPERTY(BlueprintReadOnly, Category = "Beehive") float StingDamage = 0.f;
};

// 蜂箱存档（纯数据，无 UObject 引用，与 FLDDryingRackSaveData
// 同口径）。已接入存档 v39：FLDWorldSaveData 已加
// TArray<FLDBeehiveSaveData> 并升存档版本（或并入当期版本），
// ULDSaveSubsystem 存档全图收集 ExportState、读档按 HiveId
// 对号 ImportState（恢复在建造组件 ImportFromSave 之后，
// 自建箱按建造记录同坐标重生、派生同一 HiveId；旧档无此
// 数组时蜂箱保持关卡初始状态，不拿默认值覆盖活状态）。
// 空箱同样入档，防预置箱初始蜂群读档刷回。
// HiveId 唯一标记：关卡预置填 Beehive_Camp_01；玩家自建件
// BeginPlay 按落点派生 Beehive_Built_<X>_<Y>（同晾晒架口径，
// 同落点叠放撞 Id 只捕获第一台）。调参不进存档。
// Location/Rotation/Health 与建造记录重叠仍登记：关卡预置
// 箱无建造记录靠它恢复耐久（ImportState 不传送、只钳
// Health，同晾晒架口径）；自建箱同刻导出一致。
// 离线不结算：存安家剩余/产蜜进度本身，读档后从原值继续
//（同围栏/晾晒架口径；若要离线结算读档后调
// SimulateSeconds(离线秒数)，但季节/天气按当刻状态算，
// 不回溯离线期间的季节变化）。
// 产蜜进度连续变化不标脏，靠下一次存档捕获当刻值；蜂群
// 安家/放生、新产出一份、收获这类离散变化标脏合并自动存。
USTRUCT(BlueprintType)
struct LASTDAWN_API FLDBeehiveSaveData
{
	GENERATED_BODY()
	UPROPERTY() FName HiveId = NAME_None;
	UPROPERTY() FVector Location = FVector::ZeroVector;
	UPROPERTY() FRotator Rotation = FRotator::ZeroRotator;
	// -1 = 未记录（ImportState 不覆盖当前耐久）
	UPROPERTY() float Health = -1.f;
	UPROPERTY() bool bHasColony = false;
	// 安家适应剩余秒数（>0 未开始产蜜；无蜂群时恒 0）
	UPROPERTY() float SettlingSecondsRemaining = 0.f;
	// 当前这一份蜂蜜的累计进度（已乘季节倍率的等效秒，
	// 0..HoneyCycleSeconds，见类注释产出口径）
	UPROPERTY() float ProductionProgressSeconds = 0.f;
	UPROPERTY() int32 StoredHoneyCount = 0;
	UPROPERTY() int32 StoredBeeswaxCount = 0;
	// 收获后受惊剩余秒数（>0 暂停产蜜且再收获更易被蛰）
	UPROPERTY() float AgitatedSecondsRemaining = 0.f;
};

// 收获请求：玩家在距离内交互且箱内有蜂蜜/蜂蜡时广播，
// 集成方先按 GetStoredHoneyCount/GetStoredBeeswaxCount 与
// 背包 ULDInventoryComponent::CapacityFor(HoneyItemId /
// BeeswaxItemId) 算可装件数，再回调 TryHarvest(Interactor,
// 可装蜂蜜数, 可装蜂蜡数, OutResult) 入包（满包传 0，
// 存货留箱不吞、也不触发被蛰）。未绑定监听时 Interact
// 返回 false 且存货保留（防未接线骨架吞产出，同围栏收获
// 口径）。
DECLARE_DYNAMIC_MULTICAST_DELEGATE_TwoParams(FOnLDBeehiveHarvestRequested, ALDBeehive*, Hive, AActor*, Interactor);
// 收获成功：产出包交给集成方入包。广播时存货已按取走量
// 扣除（未取走的剩余仍在箱里），不做入包失败回滚；
// 集成方 GrantItems 若仍有溢出进 PendingOverflow 暂存
// 随存档落盘、腾位自动补发（同围栏收获口径）。
DECLARE_DYNAMIC_MULTICAST_DELEGATE_ThreeParams(FOnLDBeehiveHarvested, ALDBeehive*, Hive, AActor*, Interactor, FLDBeehiveHarvestResult, Result);
// 被蜜蜂蛰（收获时概率触发，已扣血）：Toast/音效/震屏
// 集成订阅，本类不拼 UI。Damage 为实际扣除量（防护折算后）
DECLARE_DYNAMIC_MULTICAST_DELEGATE_ThreeParams(FOnLDBeeStung, ALDBeehive*, Hive, AActor*, Victim, float, Damage);
// 蜂群安家（野蜂群自动入住或 TryInstallColony 人工引入）：
// Toast/音效提示听这个。bAutoAttracted=true 为野蜂群自来
DECLARE_DYNAMIC_MULTICAST_DELEGATE_TwoParams(FOnLDBeeColonyArrived, ALDBeehive*, Hive, bool, bAutoAttracted);
// 状态整数变化（安家/放生/新产出/收获/停产原因翻转）：
// UI 提示听这个，不用轮询；产蜜小数进度不广播防刷屏
DECLARE_DYNAMIC_MULTICAST_DELEGATE_OneParam(FOnLDBeehiveStateChanged, ALDBeehive*, Hive);

// ============================================================================
// 蜂箱（营地设施，末世自给自足的甜味/蜡源线；对标《明日
// 之后》养殖玩法，只借玩法不抄素材）
// - 玩法闭环：建造蜂箱 -> 空箱在春/夏吸引野蜂群自动安家
//   （或集成方经 TryInstallColony 人工引入：抓捕/游商购买/
//   任务奖励均可，代价归集成方）-> 安家适应期后按季节
//   产蜜存入箱内（附带小概率产蜂蜡）-> 玩家交互收获入包，
//   无防护收获有被蛰风险。蜂群不会饿死/冻死/逃跑：冬季
//   抱团停产、春来自动恢复（同围栏「动物是长期资产，不做
//   饿死惩罚」口径），玩家可经 TryReleaseColony 放生后拆箱。
// - 产出物品已登记（v39 集成批）：物品表（Systems/
//   LDItemTypes.cpp 内置默认表）尾已追加 Honey/Beeswax
//   两行 + 图标 + 蜂蜜腐败登记（数值见 Docs/Beehive.md），
//   建造表 Beehive 行已开放，收获 GrantItems 可入包。
//   集成方若改用别的 Id，改两个配置即可，本类不硬编码。
// - 产出口径：进度按「等效秒」累计——产蜜期间每真实秒涨
//   季节倍率点，攒满 HoneyCycleSeconds（900）产 1 份蜂蜜。
//   季节倍率读主角 ULDSeasonComponent::GetCurrentSeason()
//   真实接口：春 1.0（约 15 分钟/份）、夏 1.25（约 12 分钟）、
//   秋 0.5（约 30 分钟，减产）、冬 0（抱团不出巢停产）。
//   每产 1 份蜂蜜另有 BeeswaxChancePerCycle（25%）产 1 份
//   蜂蜡。蜂蜜仓上限 10 份（= 建议蜂蜜堆叠上限，一次收满
//   正好一格）、蜂蜡仓上限 5 份；蜂蜜仓满时进度不再累计
//   （不攒隐形库存）但蜂蜡也不再产，催玩家及时收获。
// - 环境暂停（蜜蜂不出巢，进度保留不吞、恢复自动继续）：
//   酸雨进行中（主角 ULDAcidRainComponent::IsAcidRaining）
//   / 寒潮进行中（ULDColdSnapComponent::IsColdSnapActive）
//   / 普通雨（ALDWeatherSystem::CurrentWeather == Rain，
//   同晾晒架口径）。找不到主角/组件/天气系统时按无暂停
//   处理（不因缺单例锁死设施，同晾晒架口径）；找不到季节
//   组件时按春季倍率 1.0（季节组件自身无昼夜时兜底秋季，
//   本类只在组件整体缺失时兜底）。收获/放生在暂停期照常。
// - 被蛰风险：实际取走蜂蜜/蜂蜡 >0 时掷一次（满包取 0
//   不掷）：基础概率 StingChance（35%）、伤害 StingDamage
//   （4 点）。防护读收获者 ULDEquipmentComponent 真实接口：
//   头部护甲槽有装备时概率 x0.4、伤害 x0.5；头部护甲
//   RadiationProtection >= 0.5（密封防护，如防辐射服口径）
//   时免疫。收获后蜂群受惊 AgitationSeconds（60 秒）暂停
//   产蜜，受惊期内再收获概率 x1.5。扣血走收获者
//   ULDSurvivalComponent::ApplyDamageFromSource（来源
//   Environment、明细「被蜜蜂蛰伤」、冲击伤害播受伤反馈）；
//   伤势系统 ULDWoundComponent 只有出血/骨折两类，无肿胀/
//   过敏状态可接，故只扣血不挂伤势（未接事项见文档）。
// - 手机架构：不开 Tick。产蜜中 5 秒一拍（0.2Hz）；空箱
//   等安家/冬季抱团/环境暂停时降到 30 秒一拍只查环境
//   翻转；空箱且关闭自动吸引时停表零开销。首拍随机错峰。
//   数值远距照常推进（同围栏/晾晒架口径），距离裁剪只裁
//   视觉刷新。无蜜蜂实体/粒子/AI（蜂群是数值状态，正式
//   表现由蓝图按委托做，默认均衡档不新增渲染负载）。
// - 建造接线（已集成 v39）：继承 ALDBuildPiece，造价
//   BuildCosts() 木板 Plank x6 + 纤维 Fiber x4（叠层箱体
//   + 纤维封缝/引蜂草束）、耐久 SuggestedMaxHealth 140
//   （木箱体，高于晾晒架 120、低于发酵桶 160）。建造构件
//   表加 Beehive 行引用上述静态表、PieceClass 显式指本类
//   C++ 路径；拆除守卫查 CanDemolish（有蜂群或存货非空
//   拒绝拆除，防拆箱吞蜂吞蜜）。ghost 实形布局走
//   GetPlaceholderPartLayouts 共用表。
// - 占位视觉不是白膜：四腿支架 + 底板 + 三层叠箱（木色
//   逐层微差）+ 倾斜箱盖 + 正面深色巢门槽 + 起降板拼装、
//   灰黄低饱和末世染色；箱侧琥珀色蜜脾指示块随蜂蜜存货
//   显隐（有蜜才显，远看可知可收）。底箱走继承的 Mesh
//   组件（蓝图指定正式网格则不覆盖，也保证自建件 HasMesh
//   为真不被通用占位盒覆盖，同晾晒架口径）；拼装件恒染色。
// - 交互命名与主角对齐：主角 ALDPlayerCharacter::Interact()
//   射线命中 HitBox（Visibility 通道）后调本类 Interact，
//   与围栏/晾晒架同签名同口径；HitBox 同时挡 Pawn 防穿箱。
//   战斗按钮/物品栏布局不受本类影响，反馈走 Toast Normal
//   不弹窗。
// ⚠️ 未编译验证（本机无 UE 环境），数值均为骨架值待真机手玩调。
// ============================================================================
UCLASS(Blueprintable)
class LASTDAWN_API ALDBeehive : public ALDBuildPiece
{
	GENERATED_BODY()
public:
	ALDBeehive();
	virtual void BeginPlay() override;
	virtual void EndPlay(const EEndPlayReason::Type EndPlayReason) override;

	// 建议建造造价（集成方建造表行引用防漂移）：木板做叠层
	// 箱体、纤维封缝引蜂；Id 均实查物品表存在
	static TArray<FLDItemAmount> BuildCosts();
	// 建议耐久（与构造 MaxHealth 一致，集成方建造表行用）
	static constexpr float SuggestedMaxHealth = 140.f;

	// 占位拼装布局表（四腿+底板+三层叠箱+箱盖+巢门槽+
	// 起降板，Cube 缩放口径）：本体构造期与建造 ghost 实形
	// 预览共用同一张表，预览形状与实放空箱一致不漂移。
	// 不含蜜脾指示块（空箱无蜜，预览与实放一致）。静态表
	// 只建一次，ghost 换构件时读表拼池内件、不新建 Actor。
	static const TArray<FLDPreviewPartLayout>& GetPlaceholderPartLayouts();

	// 拼装件（支架腿/底板/上两层箱/箱盖/巢门/起降板，
	// 构造期按布局表定形、BeginPlay 挂 Cube 染色；底箱
	// 走继承的 Mesh 组件不在此数组）
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Beehive")
	TArray<UStaticMeshComponent*> AssemblyParts;
	// 蜜脾指示块（箱侧琥珀色小块，蜂蜜存货 >0 时显示）
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Beehive")
	UStaticMeshComponent* HoneyIndicatorMesh = nullptr;
	// 交互/阻挡盒：Visibility 供 Interact 射线命中、Pawn 防穿箱
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Beehive")
	UBoxComponent* HitBox = nullptr;

	// 存档对号标记：关卡预置填唯一值（Beehive_Camp_01）；
	// 留空则 BeginPlay 按落点坐标派生（自建件口径，见存档注释）
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Beehive")
	FName HiveId = NAME_None;
	// 交互距离（cm，与主角 InteractRange 350、围栏/晾晒架对齐）
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Beehive",
		meta = (ClampMin = "0.0"))
	float InteractRange = 350.f;
	// 视觉刷新裁剪距离（cm）：玩家远于此不刷指示块（产蜜照常）
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Beehive",
		meta = (ClampMin = "0.0"))
	float VisualCullDistance = 6000.f;

	// 产出物品 Id：Honey / Beeswax 已登记物品表尾
	// （见类注释与 Docs/Beehive.md）
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Beehive|Yield")
	FName HoneyItemId = TEXT("Honey");
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Beehive|Yield")
	FName BeeswaxItemId = TEXT("Beeswax");
	// 产 1 份蜂蜜所需的等效秒（春季倍率 1.0 时约 15 分钟，
	// 口径见类注释）
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Beehive|Yield",
		meta = (ClampMin = "1.0"))
	float HoneyCycleSeconds = 900.f;
	// 每产 1 份蜂蜜附带产 1 份蜂蜡的概率
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Beehive|Yield",
		meta = (ClampMin = "0.0", ClampMax = "1.0"))
	float BeeswaxChancePerCycle = 0.25f;
	// 蜂蜜仓上限（份）：10 = 建议蜂蜜堆叠上限，一次收满一格
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Beehive|Yield",
		meta = (ClampMin = "1"))
	int32 StoredHoneyCapacity = 10;
	// 蜂蜡仓上限（份）：满仓时新蜂蜡不再产（蜂蜜照常）
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Beehive|Yield",
		meta = (ClampMin = "1"))
	int32 StoredBeeswaxCapacity = 5;

	// 季节产蜜倍率（冬季恒 0 抱团停产，不设配置防误开）：
	// 春 1.0 / 夏 1.25 / 秋 0.5，推导见 Docs/Beehive.md
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Beehive|Season",
		meta = (ClampMin = "0.0"))
	float SpringRateMultiplier = 1.f;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Beehive|Season",
		meta = (ClampMin = "0.0"))
	float SummerRateMultiplier = 1.25f;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Beehive|Season",
		meta = (ClampMin = "0.0"))
	float AutumnRateMultiplier = 0.5f;

	// 空箱是否自动吸引野蜂群安家（关掉则只能人工引入，
	// 空箱停表零开销）
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Beehive|Colony")
	bool bAutoAttractColony = true;
	// 野蜂群安家概率（每次空箱检查掷一次，检查间隔
	// IdleCheckIntervalSeconds）：仅春/夏掷，秋/冬野蜂群
	// 不分蜂安家。春 0.04/30s 期望约 12.5 分钟、夏 0.03
	// 期望约 16.7 分钟（夏季产蜜快、安家稍慢平衡）
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Beehive|Colony",
		meta = (ClampMin = "0.0", ClampMax = "1.0"))
	float SpringAttractChancePerCheck = 0.04f;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Beehive|Colony",
		meta = (ClampMin = "0.0", ClampMax = "1.0"))
	float SummerAttractChancePerCheck = 0.03f;
	// 蜂群安家适应期（秒）：入住后先筑巢认箱，期间不产蜜
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Beehive|Colony",
		meta = (ClampMin = "0.0"))
	float SettlingSeconds = 300.f;

	// 被蛰基础概率/伤害（无防护收获时，口径见类注释）
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Beehive|Sting",
		meta = (ClampMin = "0.0", ClampMax = "1.0"))
	float StingChance = 0.35f;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Beehive|Sting",
		meta = (ClampMin = "0.0"))
	float StingDamage = 4.f;
	// 头部护甲防护折算：概率/伤害各乘此系数
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Beehive|Sting",
		meta = (ClampMin = "0.0", ClampMax = "1.0"))
	float HeadArmorStingChanceScale = 0.4f;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Beehive|Sting",
		meta = (ClampMin = "0.0", ClampMax = "1.0"))
	float HeadArmorStingDamageScale = 0.5f;
	// 头部护甲 RadiationProtection 达到此值视为密封防护，
	// 收获免疫被蛰（防辐射服 0.65 在此之上）
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Beehive|Sting",
		meta = (ClampMin = "0.0", ClampMax = "1.0"))
	float SealedHeadProtectionThreshold = 0.5f;
	// 收获后受惊时长（秒）：期间暂停产蜜、再收获概率放大
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Beehive|Sting",
		meta = (ClampMin = "0.0"))
	float AgitationSeconds = 60.f;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Beehive|Sting",
		meta = (ClampMin = "1.0"))
	float AgitatedStingChanceScale = 1.5f;

	// 产蜜检查间隔（秒）：默认 5 秒 = 0.2Hz，手机低频口径
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Beehive",
		meta = (ClampMin = "1.0"))
	float ProductionCheckIntervalSeconds = 5.f;
	// 空箱/停产检查间隔（秒）：只查安家掷骰与环境翻转，
	// 30 秒一拍足够（季节/天气翻转延迟半分钟无感）
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Beehive",
		meta = (ClampMin = "1.0"))
	float IdleCheckIntervalSeconds = 30.f;

	// 开局预置（关卡摆景/营地初始箱）：BeginPlay 直接落状态
	// 不广播事件；正常玩法空箱等安家或人工引入
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Beehive|Initial")
	bool bInitialColony = false;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Beehive|Initial",
		meta = (ClampMin = "0"))
	int32 InitialStoredHoneyCount = 0;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Beehive|Initial",
		meta = (ClampMin = "0"))
	int32 InitialStoredBeeswaxCount = 0;

	UPROPERTY(BlueprintAssignable, Category = "Beehive")
	FOnLDBeehiveHarvestRequested OnBeehiveHarvestRequested;
	UPROPERTY(BlueprintAssignable, Category = "Beehive")
	FOnLDBeehiveHarvested OnBeehiveHarvested;
	UPROPERTY(BlueprintAssignable, Category = "Beehive")
	FOnLDBeeStung OnBeeStung;
	UPROPERTY(BlueprintAssignable, Category = "Beehive")
	FOnLDBeeColonyArrived OnColonyArrived;
	UPROPERTY(BlueprintAssignable, Category = "Beehive")
	FOnLDBeehiveStateChanged OnBeehiveStateChanged;

	// 统一交互入口（主角 Interact 射线命中本箱时集成方调用，
	// 与围栏/晾晒架同签名；Interactor 传空按玩家 Pawn 算距离）。
	// 有存货且有监听时广播 OnBeehiveHarvestRequested 返回
	// true（集成方按容量回调 TryHarvest，见委托注释）；
	// 超距/无存货/无监听返回 false 无动作（无监听存货保留
	// 防未接线吞产出），状态看 GetInteractPrompt。
	UFUNCTION(BlueprintCallable, Category = "Beehive|Interact")
	bool Interact(AActor* Interactor);
	// HUD 交互提示文案（如「收获蜂蜜 x3」「蜂群安家中」
	// 「冬季蜂群抱团，停产」「酸雨中蜜蜂不出巢」「空蜂箱，
	// 等待野蜂群安家」）；文案暂为中文直写，未接本地化表
	UFUNCTION(BlueprintPure, Category = "Beehive|Interact")
	FText GetInteractPrompt() const;

	// 人工引入蜂群（抓捕/购买/任务奖励的代价由集成方在调用
	// 前处理，失败不要调，同 TryAddAnimal 口径）：空箱入住
	// 并走安家适应期返回 true；已有蜂群返回 false 不改状态。
	UFUNCTION(BlueprintCallable, Category = "Beehive")
	bool TryInstallColony();
	// 放生蜂群（拆除前腾空/不想养了）：蜂群离箱、安家与产蜜
	// 进度清零，存货保留可继续收获。无蜂群返回 false。
	// 不挂单一交互键防误触，集成方经 UI/长按等显式入口调用。
	UFUNCTION(BlueprintCallable, Category = "Beehive")
	bool TryReleaseColony();
	// 收获：按集成方给的可装件数取走存货（满包不吞的保证
	// 方式见委托注释）。实际取走蜂蜜/蜂蜡任一 >0 时结算
	// 被蛰并置受惊，产出包写 OutResult、广播
	// OnBeehiveHarvested 返回 true；取走 0（无存货/容量传
	// 0）返回 false 且 OutResult 清空、不掷被蛰。本函数
	// 不入包，集成方拿到 OutResult 后 GrantItems 入包。
	UFUNCTION(BlueprintCallable, Category = "Beehive")
	bool TryHarvest(AActor* Interactor, int32 MaxHoneyUnits,
		int32 MaxBeeswaxUnits, FLDBeehiveHarvestResult& OutResult);
	// 快进模拟若干真实秒（按产蜜检查间隔分步，季节/环境/
	// 安家口径与正常定时器一致）：离线结算、调试催产、自动
	// 化验证用。bIgnoreEnvironment=true 时假定春季晴天无
	// 暂停（倍率取 SpringRateMultiplier）；false 时按当前
	// 环境状态推进（冬季/酸雨等暂停期间模拟同样停产，
	// 安家适应照常倒计时）。空箱时安家掷骰按检查间隔折算
	// 概率参与模拟（自动吸引关闭时不掷）。
	UFUNCTION(BlueprintCallable, Category = "Beehive")
	void SimulateSeconds(float Seconds, bool bIgnoreEnvironment = false);

	UFUNCTION(BlueprintPure, Category = "Beehive")
	bool HasColony() const { return bHasColony; }
	// 是否安家适应中（有蜂群但未开始产蜜）
	UFUNCTION(BlueprintPure, Category = "Beehive")
	bool IsSettling() const { return bHasColony && SettlingSecondsRemaining > 0.f; }
	// 当前停产原因（缓存值，定时器/交互时刷新；None=产蜜中）
	UFUNCTION(BlueprintPure, Category = "Beehive")
	ELDBeehivePauseReason GetPauseReason() const { return CachedPauseReason; }
	UFUNCTION(BlueprintPure, Category = "Beehive")
	bool IsProducing() const { return CachedPauseReason == ELDBeehivePauseReason::None; }
	// 当前季节产蜜倍率（缓存季节推导；冬季 0）
	UFUNCTION(BlueprintPure, Category = "Beehive")
	float GetCurrentRateMultiplier() const;
	// 下一份蜂蜜进度 0~1（HUD/提示用；停产时为当前值不涨）
	UFUNCTION(BlueprintPure, Category = "Beehive")
	float GetProductionProgress01() const;
	UFUNCTION(BlueprintPure, Category = "Beehive")
	int32 GetStoredHoneyCount() const { return StoredHoneyCount; }
	UFUNCTION(BlueprintPure, Category = "Beehive")
	int32 GetStoredBeeswaxCount() const { return StoredBeeswaxCount; }
	UFUNCTION(BlueprintPure, Category = "Beehive")
	int32 GetStoredTotal() const { return StoredHoneyCount + StoredBeeswaxCount; }
	// 拆除守卫：无蜂群且存货皆空才可拆（建造组件
	// CanDemolishPiece 查，非空拒绝拆除防吞蜂吞蜜；
	// 有蜂群先 TryReleaseColony、有存货先收获）
	UFUNCTION(BlueprintPure, Category = "Beehive")
	bool CanDemolish() const
	{
		return !bHasColony && GetStoredTotal() <= 0;
	}

	// 存档导出/导入（结构口径见 FLDBeehiveSaveData 注释，
	// 含 v39 存档接入说明）。ImportState 不广播事件，
	// 只恢复状态、重启定时器、刷视觉；数值全部钳到合法范围
	// 防坏档；HiveId 以本箱配置/派生为准不被存档覆盖，
	// Location/Rotation 不传送。须在 BeginPlay 之后调用。
	FLDBeehiveSaveData ExportState() const;
	void ImportState(const FLDBeehiveSaveData& Data);

private:
	// 环境快照（季节+三类不出巢暂停）：定时器每拍现查主角
	// 组件与天气系统（同菜园/晾晒架口径，不缓存组件指针
	// 防重生换组件；找不到按无暂停/春季兜底，见类注释）
	struct FLDBeehiveEnvironment
	{
		ELDSeason Season = ELDSeason::Spring;
		bool bAcidRain = false;
		bool bColdSnap = false;
		bool bRain = false;
	};
	FLDBeehiveEnvironment QueryEnvironment() const;
	// 季节倍率（冬季恒 0；其余读配置）
	float RateMultiplierForSeason(ELDSeason Season) const;
	// 按当前状态+环境判定停产原因（优先级见枚举注释）
	ELDBeehivePauseReason EvaluatePauseReason(
		const FLDBeehiveEnvironment& Env) const;
	// 刷新缓存季节/停产原因，翻转时广播状态变化
	void RefreshEnvironmentCache(const FLDBeehiveEnvironment& Env);

	// 定时器一拍：查环境、推进 StepHive 并按距离裁剪刷视觉
	void HiveCheck();
	// 推进 DeltaSeconds（定时器与 SimulateSeconds 共用，
	// 保证两条路径口径一致）：空箱掷安家、安家倒计时、
	// 受惊倒计时、产蜜累计与产出
	void StepHive(float DeltaSeconds, const FLDBeehiveEnvironment& Env);
	// 蜂群入住统一落地（自动安家/人工引入共用）
	void SettleColony(bool bAutoAttracted);
	// 收获被蛰结算：按防护掷骰，命中扣血+广播，返回是否
	// 被蛰并写实际伤害（口径见类注释）
	bool RollSting(AActor* Interactor, float& OutDamage);
	// 按当前状态启停/调速定时器（产蜜 5s、空箱/停产 30s、
	// 空箱关自动吸引停表）
	void RefreshTimer();
	// 状态变化统一收尾：刷视觉 + 标脏 + 广播（监听方看到新状态）
	void NotifyStateChanged();
	// 占位拼装落地：未指定正式网格的组件挂引擎 Cube 并染色
	//（BeginPlay 一次；正式 Mesh 不动）
	void EnsurePlaceholderVisuals();
	// 按存货刷蜜脾指示块显隐（交互/近距定时器调用）
	void RefreshVisual();
	// 占位色写入（动态材质实例 Color/BaseColor/Tint 同名
	// 参数，与晾晒架占位色同口径；无 MID 时静默）
	void ApplyPlaceholderTint(UMaterialInstanceDynamic*& Mid,
		UStaticMeshComponent* MeshComp, const FLinearColor& Color);
	// 解析关卡天气系统（弱引用缓存，同晾晒架口径；找不到
	// 返回 nullptr 按无雨处理，见类注释）
	ALDWeatherSystem* ResolveWeather() const;

	bool bHasColony = false;
	float SettlingSecondsRemaining = 0.f;
	float ProductionProgressSeconds = 0.f;
	int32 StoredHoneyCount = 0;
	int32 StoredBeeswaxCount = 0;
	float AgitatedSecondsRemaining = 0.f;

	// 环境缓存（提示/查询读缓存，定时器/交互时刷新）
	ELDSeason CachedSeason = ELDSeason::Spring;
	ELDBeehivePauseReason CachedPauseReason = ELDBeehivePauseReason::NoColony;
	// 天气系统弱引用缓存（关卡单例，只在失效时全图找一次）
	mutable TWeakObjectPtr<ALDWeatherSystem> Weather;
	// 当前定时器间隔（0=停表；状态变化时 RefreshTimer 比对调速）
	float CurrentTimerInterval = 0.f;

	// 占位动态材质（仅占位件创建；UPROPERTY 防 GC）。拼装件
	// 数组与布局表同序对应（底箱 Mesh 单独一份）
	UPROPERTY(Transient)
	UMaterialInstanceDynamic* BaseTintMaterial = nullptr;
	UPROPERTY(Transient)
	UMaterialInstanceDynamic* IndicatorTintMaterial = nullptr;
	UPROPERTY(Transient)
	TArray<UMaterialInstanceDynamic*> AssemblyTintMaterials;

	FTimerHandle HiveTimer;
};

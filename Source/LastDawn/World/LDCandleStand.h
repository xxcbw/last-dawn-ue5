#pragma once
#include "CoreMinimal.h"
#include "LDBuildPiece.h" // FLDPreviewPartLayout（占位拼装/ghost 共用布局表）
#include "Systems/LDItemTypes.h" // FLDItemAmount（建造造价）
#include "TimerManager.h"
#include "LDCandleStand.generated.h"

class UBoxComponent;
class UPointLightComponent;
class UStaticMeshComponent;
class UMaterialInstanceDynamic;
class ALDCandleStand;

// ToggleLit 结果（集成方 Toast 分流用；中文原因另经
// OutReason 给出，文案暂为中文直写，未接本地化表）
UENUM(BlueprintType)
enum class ELDCandleToggleResult : uint8
{
	Lit          UMETA(DisplayName = "已点燃"),
	Extinguished UMETA(DisplayName = "已熄灭"),
	NoFuel       UMETA(DisplayName = "无燃料"),
	Broken       UMETA(DisplayName = "烛台破损")
};

// 熄灭原因（OnCandleLitChanged 广播参数；点燃时为 None）。
// 燃料耗尽/破损自动熄灭与手动熄灭分开，Toast/音效可分流
UENUM(BlueprintType)
enum class ELDCandleExtinguishReason : uint8
{
	None          UMETA(DisplayName = "点燃"),
	Manual        UMETA(DisplayName = "手动熄灭"),
	FuelExhausted UMETA(DisplayName = "燃料烧完"),
	Broken        UMETA(DisplayName = "烛台破损"),
	FuelRemoved   UMETA(DisplayName = "燃料被取回")
};

// 燃料种类（共享燃料仓混存，见类注释）：当前正在烧/下一
// 份要烧的是哪一种。None = 仓内无燃料（或旧档未记录当前
// 种类，ApplySave 按仓内实际燃料推断，见存档注释）
UENUM(BlueprintType)
enum class ELDCandleFuelType : uint8
{
	None       UMETA(DisplayName = "无燃料"),
	Beeswax    UMETA(DisplayName = "蜂蜡"),
	CookingOil UMETA(DisplayName = "食用油")
};

// 燃料状态快照（加料面板 ULDCandleFuelWidget 显示用，
// GetFuelSnapshot 一次取齐，面板不逐个查 getter 也不持
// 烛台引用）：纯数值拷贝，取后即与活状态脱钩，燃烧推进/
// 加料后由集成方重新取快照 Refresh 面板（事件驱动、无
// Tick 轮询）。背包持有量不在快照内（烛台不知背包），由
// 集成方另传面板。CapacityBlocks 为共享仓上限（蜡+油
// 合计），FreeCapacity = 还能再加几份（满仓为 0，面板据
// 此置灰加料钮）；CurrentUnitRemainingSeconds 为当前份
// 剩余秒数（空仓恒 0），TotalBurnSecondsRemaining 为仓内
// 全部燃料总可燃秒数；每份秒数一并带出供面板钮面标注
// 「每块约 X 分钟」，不让面板硬编码 600/720 与配置漂移。
// RemovableWaxBlocks/RemovableOilPortions 为面板取料钮
// 可用态依据（可取回整份数，口径见 GetRemovableFuelBlocks：
// 燃烧中的当前份与部分烧过的当前份都不可取）；
// bCurrentUnitPartial 供面板区分置灰原因文案（正在燃烧
// 先熄灭 vs 已烧过一部分取不回），面板不自己拿剩余秒数
// 与每份秒数比大小推断。
USTRUCT(BlueprintType)
struct LASTDAWN_API FLDCandleFuelSnapshot
{
	GENERATED_BODY()
	UPROPERTY(BlueprintReadOnly, Category = "CandleStand")
	int32 WaxBlocks = 0;
	UPROPERTY(BlueprintReadOnly, Category = "CandleStand")
	int32 OilPortions = 0;
	UPROPERTY(BlueprintReadOnly, Category = "CandleStand")
	int32 CapacityBlocks = 6;
	UPROPERTY(BlueprintReadOnly, Category = "CandleStand")
	int32 FreeCapacity = 0;
	UPROPERTY(BlueprintReadOnly, Category = "CandleStand")
	ELDCandleFuelType CurrentFuelType = ELDCandleFuelType::None;
	UPROPERTY(BlueprintReadOnly, Category = "CandleStand")
	bool bLit = false;
	UPROPERTY(BlueprintReadOnly, Category = "CandleStand")
	bool bBroken = false;
	UPROPERTY(BlueprintReadOnly, Category = "CandleStand")
	float CurrentUnitRemainingSeconds = 0.f;
	UPROPERTY(BlueprintReadOnly, Category = "CandleStand")
	float TotalBurnSecondsRemaining = 0.f;
	UPROPERTY(BlueprintReadOnly, Category = "CandleStand")
	float BurnSecondsPerWaxBlock = 600.f;
	UPROPERTY(BlueprintReadOnly, Category = "CandleStand")
	float BurnSecondsPerOilPortion = 720.f;
	// 可取回的整块蜂蜡数（<= WaxBlocks；燃烧中/部分烧过
	// 的当前份若为蜂蜡不计，面板取料钮据此置灰）
	UPROPERTY(BlueprintReadOnly, Category = "CandleStand")
	int32 RemovableWaxBlocks = 0;
	// 可取回的整份食用油数（口径同上）
	UPROPERTY(BlueprintReadOnly, Category = "CandleStand")
	int32 RemovableOilPortions = 0;
	// 当前份是否已部分烧过（余量 < 整份秒数；空仓恒 false。
	// true 时当前份熄灭后也取不回，只能烧完或留台）
	UPROPERTY(BlueprintReadOnly, Category = "CandleStand")
	bool bCurrentUnitPartial = false;

	// 台内燃料总份数（蜂蜡块+食用油份，含当前份）
	int32 GetTotalFuelCount() const { return WaxBlocks + OilPortions; }
	bool IsFull() const { return FreeCapacity <= 0; }
};

// 烛台存档（纯数据，无 UObject 引用，与 FLDBeehiveSaveData /
// FLDDryingRackSaveData 同口径；命名按本线规格 ExportSave/
// ApplySave，与兄弟设施的 ExportState/ImportState 是同一
// 语义，集成方别混调）。
// 已接入存档（v40）：FLDWorldSaveData.CandleStands 数组、
// ULDSaveSubsystem 存档全图收集 ExportSave、读档按
// StandId 对号 ApplySave（恢复在建造组件 ImportFromSave
// 之后，自建台按建造记录同坐标重生、派生同一 StandId；
// 旧档 <40 整段跳过，烛台保持关卡初始状态，不拿默认值
// 覆盖活状态）。空台同样入档，防预置台初始燃料/
// 点燃状态读档刷回。集成细节见 Docs/CandleStand.md。
// StandId 唯一标记：关卡预置填 CandleStand_Camp_01；玩家
// 自建件 BeginPlay 按落点派生 CandleStand_Built_<X>_<Y>
// （同蜂箱/晾晒架口径，同落点叠放撞 Id 只捕获第一台）。
// Location/Rotation/Health 与建造记录重叠仍登记：关卡预置
// 台无建造记录靠它恢复耐久（ApplySave 不传送、只钳
// Health，同晾晒架口径）；自建台同刻导出一致。
// 燃料口径：FuelBlocks 为台内蜂蜡总块数、OilPortions 为
// 台内食用油总份数（均含正在烧的当前份，两者之和
// <=FuelCapacityBlocks 共享仓上限），CurrentFuelType 为
// 当前份种类，CurrentBlockRemainingSeconds 为当前份剩余
// 秒数（0..该种类每份秒数，仓空时恒 0）。
// ⚠️ OilPortions/CurrentFuelType 为本批新增字段，未升存档
// 版本（集成线统一升版）：旧档（v40..v45）无此两字段反序
// 列化为默认 0/None——ApplySave 据此按纯蜂蜡旧口径恢复
// （蜡量不重置、当前种类推断为蜂蜡、余量钳蜂蜡每块秒
// 数），不整段跳过、不拿默认油量覆盖活状态，守卫仍是既
// 有的整段 LoadedSaveVersion>=40（LDSaveSubsystem）。
// 同类先例：v39 地块施肥字段、v42 净水器 FilterKind 均
// 为结构内加字段默认兼容、不另升版。
// 离线不结算：存剩余秒数本身，读档后从原值继续（同晾晒架
// 口径；若要离线结算读档后调 SimulateSeconds(离线秒数)）。
// 燃烧进度连续变化不标脏，靠下一次存档捕获当刻值；点燃/
// 熄灭/加料/取料这类离散变化标脏合并自动存。
USTRUCT(BlueprintType)
struct LASTDAWN_API FLDCandleStandSave
{
	GENERATED_BODY()
	UPROPERTY() FName StandId = NAME_None;
	UPROPERTY() FVector Location = FVector::ZeroVector;
	UPROPERTY() FRotator Rotation = FRotator::ZeroRotator;
	// -1 = 未记录（ApplySave 不覆盖当前耐久）
	UPROPERTY() float Health = -1.f;
	// 台内蜂蜡总块数（含当前份若为蜂蜡，0..FuelCapacityBlocks）
	UPROPERTY() int32 FuelBlocks = 0;
	// 台内食用油总份数（含当前份若为食用油；与 FuelBlocks
	// 之和 <=FuelCapacityBlocks。旧档无此字段默认 0）
	UPROPERTY() int32 OilPortions = 0;
	// 当前份燃料种类（旧档无此字段默认 None，ApplySave 按
	// 仓内燃料推断：有蜡推蜂蜡、只有油推食用油）
	UPROPERTY() ELDCandleFuelType CurrentFuelType = ELDCandleFuelType::None;
	// 当前份剩余燃烧秒数（未点燃时为部分烧过的余量，保留）
	UPROPERTY() float CurrentBlockRemainingSeconds = 0.f;
	UPROPERTY() bool bLit = false;
};

// 交互请求：玩家在距离内交互时广播，集成方（主角 Interact
// 分支先绑本委托）按状态分发单一交互键，建议优先级
// （加料次级入口为轻量面板 ULDCandleFuelWidget，分流
// 细节与 Toast 口径见 Docs/CandleStand.md §5.7）：
// 破损走修理 > 已点燃满仓直接熄灭 > 已点燃未满开加料
// 面板（补料/熄灭钮都在面板里）> 有燃料未点燃直接点燃
// > 空仓开加料面板选蜡/油（替代旧自动先蜡后油，玩家
// 明选不抢食用油；面板广播加料请求后集成方按
// AddFuel/AddOilFuel 返回值扣对应物品，满仓/无料不扣）。
// 未绑定监听时 Interact 返回 false 无动作
// （本类不直接碰背包，与晾晒架同口径；ToggleLit 本身不
// 动背包，集成方也可绕过委托直接调）。
DECLARE_DYNAMIC_MULTICAST_DELEGATE_TwoParams(FOnLDCandleInteractRequested, ALDCandleStand*, Stand, AActor*, Interactor);
// 点燃/熄灭（Reason 见 ELDCandleExtinguishReason，点燃为
// None）：Toast/音效/光源吸引即时刷新听这个，不轮询
DECLARE_DYNAMIC_MULTICAST_DELEGATE_ThreeParams(FOnCandleLitChanged, ALDCandleStand*, Stand, bool, bLit, ELDCandleExtinguishReason, Reason);
// 台内蜂蜡块数变化（加蜡/取蜡/一块烧完滚到下一份）
DECLARE_DYNAMIC_MULTICAST_DELEGATE_TwoParams(FOnCandleFuelChanged, ALDCandleStand*, Stand, int32, FuelBlocks);
// 台内食用油份数变化（加油/取油/一份烧完滚到下一份）
DECLARE_DYNAMIC_MULTICAST_DELEGATE_TwoParams(FOnCandleOilChanged, ALDCandleStand*, Stand, int32, OilPortions);
// 状态整数变化（点燃/熄灭/加料/取料）：UI 提示听这个，
// 燃烧小数进度不广播防刷屏
DECLARE_DYNAMIC_MULTICAST_DELEGATE_OneParam(FOnCandleStateChanged, ALDCandleStand*, Stand);

// ============================================================================
// 烛台（营地设施，蜂蜡用途线：蜂箱产蜡 -> 烛台烧蜡照明；
// 榨油坊产食用油后亦可烧油，见下「双燃料」；对标
// 《明日之后》营地照明设施，只借玩法不抄素材）
// - 玩法闭环：建造烛台 -> 往燃料仓加蜂蜡（物品 Beeswax
//   已登记物品表，蜂箱附带产出）或食用油（CookingOil，
//   榨油坊 3 种子冷榨 300 秒产 1）-> 点燃得一小片暖光，
//   夜间营地/室内局部照明（篝火是大光源+安全区+取暖烹饪，
//   烛台是便宜安静的小光：不取暖、不回血、不开制作台、
//   不构成安全区）。每块蜂蜡燃烧 BurnSecondsPerBlock
//   600 游戏秒（约半个昼夜，同晾晒架单件时长口径）；
//   当前份烧完自动滚下一份，全部烧完自动熄灭。熄灭保留
//   当前份剩余秒数，再点燃接着烧不浪费。
// - 双燃料（共享仓混存，不分仓）：燃料仓上限
//   FuelCapacityBlocks 6「份」，蜂蜡块与食用油份共用同一
//   仓位（蜡 4 + 油 2 即满仓），分开计数（FuelBlocks /
//   OilPortions）。食用油每份 BurnSecondsPerOilPortion
//   720 游戏秒，比蜂蜡长两成：油是 3 种子+300 秒压榨的
//   加工品、还有烹饪/燃烧瓶等竞争用途，成本高于蜂箱附
//   带产出的蜂蜡，灯芯吸油慢烧也合常理；只长两成不让油
//   变成明显更优燃料、淘汰蜂蜡，定位是「没蜡时的替代
//   燃料+略耐烧」。满仓纯蜡连烧约 3600 秒、纯油约
//   4320 秒、混存按份数加权。燃烧顺序：先烧当前种类
//   （空仓时先加哪种哪种为当前种），该种烧完再自动切
//   另一种，不交替（可预测、状态行明示当前烧哪种）；
//   点燃中加另一种燃料排队等当前种烧完，不断火。
// - 光源：单个 PointLightComponent 暖色小光源，烧蜂蜡时
//   衰减半径 LightRadius 450cm/强度 320，烧食用油时
//   OilLightRadius 500cm/强度 OilLightIntensity 380
//   （油焰略亮略宽，约 +19% 强度/+11% 半径，代价是夜间
//   吸引同步略升，见下；仍远小于篝火 1600cm/1500，
//   「比篝火隐蔽」定位不变）、CastShadows 恒 false
//   （全档不开阴影：
//   小光源阴影收益低、移动端前向渲染阴影光源预算留给
//   建筑/角色，极致档也不开，与篝火极致档可开阴影区分）。
//   玩家远于 VisualCullDistance 时光源+火焰隐藏（状态仍
//   点燃、燃烧照常，同篝火特效裁剪口径），靠近下一拍补显。
// - 夜间光源吸引：ULDLightAttractionComponent 目前硬编码
//   只扫 ALDCampfire（CachedCampfires 弱引用缓存+位移门
//   重扫），无通用光源注册接口，本类不改那个文件。本类
//   提供现成查询 GetLightAttractionBonusAt(位置)：点燃时
//   按距离衰减返回 0..AttractionBonus（烧蜡 0.10、烧油
//   OilAttractionBonus 0.12 且外半径 500->550cm，即夜间
//   感知倍率约 x1.10/x1.12，远低于手电 +0.45/篝火
//   +0.30——烛光扎眼程度低，是「便宜小光」的代价侧
//   平衡，油焰更亮故略更扎眼），未点燃恒
//   0。主线集成时在该组件照篝火缓存同法加一列烛台扫描
//   并取 max 不叠加，最小接法见 Docs/CandleStand.md。
// - 破损：耐久 <= BrokenHealthFraction（0.3，同温室/气象
//   站/太阳能板破损线）视为破损——不能点燃（ToggleLit
//   返回 Broken）、已点燃在燃烧定时器下一拍自动熄灭
//   （Reason=Broken；耐久由建造/战斗系统外部改动，本类
//   无受击回调，靠 0.2Hz 燃烧拍轮询，集成方修理/打坏后
//   也可主动调 RefreshBrokenState 立即同步）。修理回耐久
//   超过破损线后即可再点燃（不自动复燃，玩家手动点）。
//   破损时占位木件染色转焦暗提示（正式网格不染色）。
// - 拆除守卫：台内有任何燃料（蜂蜡或食用油）时
//   CanDemolish 为 false（建造组件 CanDemolishPiece 查，
//   防拆台吞料）；玩家先经加料面板取料钮（或直接调
//   RetrieveFuel/RemoveFuel/RemoveOilFuel）取回整份或等
//   烧完再拆，不会软锁。取料规则（面板文案同口径）：
//   正在燃烧的当前份不可取（须先熄灭，且熄灭后若已部分
//   烧过仍取不回，只能烧完或留台）；未点燃时未动过的整
//   份可取；非当前种类的排队整份点燃中也可取（不断火）。
//   取空全部燃料时若正点燃自动熄灭
//   （Reason=FuelRemoved，防御路径：正常取料取不走燃烧
//   中的当前份，不会走到）。
// - 手机架构：不开 Tick。仅点燃时跑 5 秒一拍（0.2Hz）
//   燃烧定时器，首拍随机错峰；未点燃停表零轮询。数值
//   远距照常推进（同晾晒架口径），距离裁剪只裁光源/火焰
//   显隐。无粒子/无闪烁定时器（火焰是静态 emissive 小
//   锥体占位，正式表现由蓝图按委托做），默认均衡档新增
//   负载为一盏无阴影点光源。
// - 建造接线（待主线集成）：继承 ALDBuildPiece，造价
//   BuildCosts() 木板 Plank x4 + 纤维 Fiber x2（木座
//   立柱 + 纤维做蜡盘衬垫/绑扎，低成本小件）、耐久
//   SuggestedMaxHealth 120（轻木件，同晾晒架量级）。
//   建造构件表加 CandleStand 行引用上述静态表、
//   PieceClass 显式指本类 C++ 路径；ghost 实形布局走
//   GetPlaceholderPartLayouts 共用表。
// - 占位视觉不是白膜：木座底盘 + 立柱 + 蜡盘拼装（灰黄
//   低饱和末世染色）+ 燃料柱（圆柱；高度随台内燃料
//   总份数缩放当油量表，空仓隐藏；当前种为蜂蜡时暖
//   米色、为食用油时转琥珀色提示烧油）+ 深色烛芯 + 火焰
//   双锥体（外焰橙/内焰 pale 黄，emissive 参数写入，
//   熄灭隐藏）。底盘走继承的 Mesh 组件（蓝图指定正式
//   网格则不覆盖，也保证自建件 HasMesh 为真不被通用
//   占位盒覆盖，同晾晒架口径）；拼装件恒染色。
// - 交互命名与主角对齐：主角 ALDPlayerCharacter::Interact()
//   射线命中 HitBox（Visibility 通道）后调本类 Interact，
//   与晾晒架/蜂箱同签名同口径；HitBox 同时挡 Pawn 防穿台。
//   战斗按钮/物品栏布局不受本类影响，反馈走 Toast Normal
//   不弹窗。
// ⚠️ 未编译验证（本机无 UE 环境），数值均为骨架值待真机手玩调。
// ============================================================================
UCLASS(Blueprintable)
class LASTDAWN_API ALDCandleStand : public ALDBuildPiece
{
	GENERATED_BODY()
public:
	ALDCandleStand();
	virtual void BeginPlay() override;
	virtual void EndPlay(const EEndPlayReason::Type EndPlayReason) override;

	// 建议建造造价（集成方建造表行引用防漂移）：木板做木座
	// 立柱、纤维做蜡盘衬垫绑扎；Id 均实查物品表存在
	static TArray<FLDItemAmount> BuildCosts();
	// 建议耐久（与构造 MaxHealth 一致，集成方建造表行用）
	static constexpr float SuggestedMaxHealth = 120.f;

	// 占位拼装布局表（底盘+立柱+蜡盘+蜡柱+烛芯，Cube
	// 缩放口径）：本体构造期与建造 ghost 实形预览共用同一
	// 张表，预览形状与实放空台一致不漂移。不含火焰锥体
	// （空台未点燃无火焰，预览与实放一致）。静态表只建
	// 一次，ghost 换构件时读表拼池内件、不新建 Actor。
	static const TArray<FLDPreviewPartLayout>& GetPlaceholderPartLayouts();

	// 拼装件（立柱/蜡盘，构造期按布局表定形、BeginPlay
	// 挂 Cube 染色；底盘走继承的 Mesh、蜡柱/烛芯单独
	// 组件不在此数组）
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "CandleStand")
	TArray<UStaticMeshComponent*> AssemblyParts;
	// 蜡柱（圆柱占位，高度随蜂蜡余量缩放；空仓隐藏）
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "CandleStand")
	UStaticMeshComponent* WaxMesh = nullptr;
	// 烛芯（蜡柱顶深色小块，随蜡柱显隐/升降）
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "CandleStand")
	UStaticMeshComponent* WickMesh = nullptr;
	// 火焰外焰/内焰小锥体（emissive 暖黄占位，点燃才显）
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "CandleStand")
	UStaticMeshComponent* FlameOuterMesh = nullptr;
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "CandleStand")
	UStaticMeshComponent* FlameInnerMesh = nullptr;
	// 暖色小点光源（无阴影，点燃+玩家近距才显，见类注释）
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "CandleStand")
	UPointLightComponent* CandleLight = nullptr;
	// 交互/阻挡盒：Visibility 供 Interact 射线命中、Pawn 防穿台
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "CandleStand")
	UBoxComponent* HitBox = nullptr;

	// 存档对号标记：关卡预置填唯一值（CandleStand_Camp_01）；
	// 留空则 BeginPlay 按落点坐标派生（自建件口径，见存档注释）
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "CandleStand")
	FName StandId = NAME_None;
	// 交互距离（cm，与主角 InteractRange 350、晾晒架对齐）
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "CandleStand",
		meta = (ClampMin = "0.0"))
	float InteractRange = 350.f;
	// 光源/火焰裁剪距离（cm）：玩家远于此隐藏光源+火焰
	// （燃烧照常，靠近补显；同篝火特效裁剪口径）
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "CandleStand",
		meta = (ClampMin = "0.0"))
	float VisualCullDistance = 6000.f;
	// 破损阈值（耐久比例）：<= 本值不能点燃、已点燃自动
	// 熄灭（同温室/气象站/太阳能板 0.3 破损线）
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "CandleStand",
		meta = (ClampMin = "0.0", ClampMax = "1.0"))
	float BrokenHealthFraction = 0.3f;

	// 蜂蜡物品 Id：Beeswax 已登记物品表（蜂箱附带产出）
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "CandleStand|Fuel")
	FName FuelItemId = TEXT("Beeswax");
	// 食用油物品 Id：CookingOil 已登记物品表（榨油坊产出）
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "CandleStand|Fuel")
	FName OilFuelItemId = TEXT("CookingOil");
	// 共享燃料仓上限（份，蜂蜡块+食用油份合计，含当前
	// 份）：满仓纯蜡连烧约 3600 秒、纯油约 4320 秒
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "CandleStand|Fuel",
		meta = (ClampMin = "1"))
	int32 FuelCapacityBlocks = 6;
	// 每块蜂蜡燃烧秒数（600 秒约半个昼夜，见类注释）
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "CandleStand|Fuel",
		meta = (ClampMin = "1.0"))
	float BurnSecondsPerBlock = 600.f;
	// 每份食用油燃烧秒数（720 秒，比蜂蜡长两成，理由见
	// 类注释「双燃料」）
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "CandleStand|Fuel",
		meta = (ClampMin = "1.0"))
	float BurnSecondsPerOilPortion = 720.f;
	// 燃烧检查间隔（秒）：默认 5 秒 = 0.2Hz，手机低频口径
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "CandleStand|Fuel",
		meta = (ClampMin = "1.0"))
	float BurnCheckIntervalSeconds = 5.f;

	// 点光源强度（骨架值：篝火 1500/半径 1600，烛台小光
	// 压到约两成；真机夜景手玩后调）
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "CandleStand|Light",
		meta = (ClampMin = "0.0"))
	float LightIntensity = 320.f;
	// 点光源衰减半径（cm）：约 4.5m，只照亮台周一圈
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "CandleStand|Light",
		meta = (ClampMin = "0.0"))
	float LightRadius = 450.f;
	// 夜间光源吸引加成上限（点燃+满额距离内，感知倍率
	// = 1 + 此值 x 距离衰减；0.10 远低于手电/篝火，见类注释）
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "CandleStand|Light",
		meta = (ClampMin = "0.0", ClampMax = "1.0"))
	float AttractionBonus = 0.10f;
	// 吸引满额半径（cm）：此内加成满额（贴着烛光才最显眼）
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "CandleStand|Light",
		meta = (ClampMin = "0.0"))
	float AttractionFullRadius = 150.f;
	// 吸引衰减外半径（cm）：此外加成为 0（略大于光照半径，
	// 暗夜里烛光可见范围比照亮范围大一圈；须大于
	// FullRadius，填反时钳到满额半径+1 防除零）
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "CandleStand|Light",
		meta = (ClampMin = "0.0"))
	float AttractionOuterRadius = 500.f;
	// 烧食用油时的光源强度（油焰略亮：380 vs 蜡 320，
	// 仍远低于篝火 1500，见类注释）
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "CandleStand|Light",
		meta = (ClampMin = "0.0"))
	float OilLightIntensity = 380.f;
	// 烧食用油时的衰减半径（cm）：500 vs 蜡 450
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "CandleStand|Light",
		meta = (ClampMin = "0.0"))
	float OilLightRadius = 500.f;
	// 烧食用油时的夜间吸引加成上限（0.12 vs 蜡 0.10，
	// 油焰更亮略更扎眼；满额半径与蜡共用
	// AttractionFullRadius）
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "CandleStand|Light",
		meta = (ClampMin = "0.0", ClampMax = "1.0"))
	float OilAttractionBonus = 0.12f;
	// 烧食用油时的吸引衰减外半径（cm）：550 vs 蜡 500
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "CandleStand|Light",
		meta = (ClampMin = "0.0"))
	float OilAttractionOuterRadius = 550.f;

	// 开局预置（关卡摆景/营地初始台）：BeginPlay 直接落状态
	// 不广播事件；bInitialLit 仅在有燃料且未破损时生效。
	// 蜡油预置合计超共享仓上限时先钳蜡、油按剩余仓位钳
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "CandleStand|Initial")
	int32 InitialFuelBlocks = 0;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "CandleStand|Initial")
	int32 InitialOilPortions = 0;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "CandleStand|Initial")
	bool bInitialLit = false;

	UPROPERTY(BlueprintAssignable, Category = "CandleStand")
	FOnLDCandleInteractRequested OnCandleInteractRequested;
	UPROPERTY(BlueprintAssignable, Category = "CandleStand")
	FOnCandleLitChanged OnCandleLitChanged;
	UPROPERTY(BlueprintAssignable, Category = "CandleStand")
	FOnCandleFuelChanged OnCandleFuelChanged;
	UPROPERTY(BlueprintAssignable, Category = "CandleStand")
	FOnCandleOilChanged OnCandleOilChanged;
	UPROPERTY(BlueprintAssignable, Category = "CandleStand")
	FOnCandleStateChanged OnCandleStateChanged;

	// 统一交互入口（主角 Interact 射线命中本台时集成方调用，
	// 与晾晒架/蜂箱同签名；Interactor 传空按玩家 Pawn 算距离）。
	// 距离内且有监听时广播 OnCandleInteractRequested 返回
	// true（集成方按修理/熄灭/点燃/加料优先级分发，见委托
	// 注释）；超距/无监听返回 false 无动作，状态看
	// GetInteractPrompt。交互前先同步破损自动熄灭。
	UFUNCTION(BlueprintCallable, Category = "CandleStand|Interact")
	bool Interact(AActor* Interactor);
	// HUD 交互提示文案（与集成方分发优先级一致：修理 >
	// 熄灭 > 点燃 > 加料）；文案暂为中文直写，未接本地化表
	UFUNCTION(BlueprintPure, Category = "CandleStand|Interact")
	FText GetInteractPrompt() const;
	// 中文状态行（详情面板/调试用，一行说清点燃状态、当前
	// 烧哪种燃料、蜡/油份数与可燃时长、耐久；破损明说）
	UFUNCTION(BlueprintPure, Category = "CandleStand|Interact")
	FString GetStatusText() const;

	// 点燃/熄灭切换：已点燃 -> 熄灭返回 Extinguished；
	// 未点燃且有燃料（蜡或油）未破损 -> 点燃返回 Lit；
	// 无燃料返回 NoFuel、破损返回 Broken，均不改状态。
	// OutReason 恒填中文原因供 Toast 直用。本函数不查距离（距离校验
	// 在 Interact/集成方），不动背包。
	UFUNCTION(BlueprintCallable, Category = "CandleStand")
	ELDCandleToggleResult ToggleLit(FString& OutReason);
	// 加蜂蜡：实际加入 min(RequestedBlocks, 共享仓空位)
	// 块，返回实际加入数（0 = 满仓/请求 <=0）。本函数不
	// 扣背包，集成方按返回值扣 Beeswax（先查背包数与
	// GetFreeFuelCapacity 取小再调，返回值即应扣数，不吞
	// 不多扣、满仓不扣）。空仓加蜡则蜂蜡成为当前种；
	// 点燃中可加（续料不断火，排队等当前种烧完）；破损
	// 时可加但不能点燃。成功加入标脏合并自动存。
	UFUNCTION(BlueprintCallable, Category = "CandleStand")
	int32 AddFuel(int32 RequestedBlocks);
	// 加食用油：口径同 AddFuel（共享仓空位、按返回值扣
	// CookingOil、满仓返回 0 不扣、空仓加油则食用油成
	// 为当前种、点燃中加油排队不断火、破损可加不能点）。
	UFUNCTION(BlueprintCallable, Category = "CandleStand")
	int32 AddOilFuel(int32 RequestedPortions);
	// 按种类取回整份燃料（加料面板取料钮集成入口，与
	// AddFuel/AddOilFuel 对称）：最多取 MaxCount 份，返回
	// 实际取回数（0 = 无整份可取/种类 None/请求 <=0，
	// 不改状态）。取料规则：正在燃烧的当前份不可取（须
	// 先熄灭，且熄灭后若已部分烧过仍取不回）；未点燃时
	// 未动过的整份可取；非当前种类的排队整份点燃中也可
	// 取。本函数不入包：集成方须先查背包容量
	// （CapacityFor(对应物品 Id) >= 拟取数）再调，背包满
	// 不调、不扣仓；拿到返回值后 AddItem(对应 Id, 返回
	// 值)，入包仍有剩余（竞态）须 AddFuel/AddOilFuel
	// 退回仓内，不吞料。成功取回标脏合并自动存。
	UFUNCTION(BlueprintCallable, Category = "CandleStand")
	int32 RetrieveFuel(ELDCandleFuelType Type, int32 MaxCount);
	// 取回整块蜂蜡：RetrieveFuel(Beeswax, MaxBlocks) 的
	// 具名版（拆除守卫等既有调用口径不变），规则同上。
	UFUNCTION(BlueprintCallable, Category = "CandleStand")
	int32 RemoveFuel(int32 MaxBlocks);
	// 取回整份食用油：RetrieveFuel(CookingOil, MaxPortions)
	// 的具名版，规则同上。
	UFUNCTION(BlueprintCallable, Category = "CandleStand")
	int32 RemoveOilFuel(int32 MaxPortions);
	// 快进模拟若干真实秒（按燃烧检查间隔分步）：离线结算/
	// 调试/自动化验证用。未点燃时无事可做直接返回；破损
	// 时先自动熄灭再返回（与定时器口径一致）。
	UFUNCTION(BlueprintCallable, Category = "CandleStand")
	void SimulateSeconds(float Seconds);
	// 同步破损状态：已点燃且破损则立即自动熄灭。集成方
	// 修理/打坏本台后可主动调（不等燃烧拍）；未点燃时只
	// 刷破损染色。修理恢复后不自动复燃。
	UFUNCTION(BlueprintCallable, Category = "CandleStand")
	void RefreshBrokenState();

	UFUNCTION(BlueprintPure, Category = "CandleStand")
	bool IsLit() const { return bLit; }
	// 是否破损（耐久 <= 破损线；见类注释）
	UFUNCTION(BlueprintPure, Category = "CandleStand")
	bool IsBroken() const;
	UFUNCTION(BlueprintPure, Category = "CandleStand")
	int32 GetFuelBlockCount() const { return FuelBlocks; }
	UFUNCTION(BlueprintPure, Category = "CandleStand")
	int32 GetOilPortionCount() const { return OilPortions; }
	// 台内燃料总份数（蜂蜡块+食用油份，含当前份）
	UFUNCTION(BlueprintPure, Category = "CandleStand")
	int32 GetTotalFuelCount() const { return FuelBlocks + OilPortions; }
	// 当前份燃料种类（空仓为 None；点燃时即正在烧的种类，
	// 光源强度/吸引加成按此取值）
	UFUNCTION(BlueprintPure, Category = "CandleStand")
	ELDCandleFuelType GetCurrentFuelType() const { return CurrentFuelType; }
	// 共享燃料仓还能再加几份（集成方加料前判定/提示用）
	UFUNCTION(BlueprintPure, Category = "CandleStand")
	int32 GetFreeFuelCapacity() const;
	// 燃料状态快照（加料面板显示用，字段口径见
	// FLDCandleFuelSnapshot 注释）：一次取齐蜡/油量、仓位、
	// 当前燃烧种类与剩余时长，集成方开面板/加料回调后
	// 重新取一份喂 ULDCandleFuelWidget::ShowPanel/Refresh。
	UFUNCTION(BlueprintPure, Category = "CandleStand")
	FLDCandleFuelSnapshot GetFuelSnapshot() const;
	// 可取回的整块蜂蜡数（燃烧中/部分烧过的当前份若为
	// 蜂蜡不计，见 RetrieveFuel 取料规则）
	UFUNCTION(BlueprintPure, Category = "CandleStand")
	int32 GetRemovableFuelBlocks() const;
	// 可取回的整份食用油数（口径同上）
	UFUNCTION(BlueprintPure, Category = "CandleStand")
	int32 GetRemovableOilPortions() const;
	// 按种类查可取回整份数（None 恒 0；面板/集成方与
	// RetrieveFuel 对称使用，不必按种类分叉两个 getter）
	UFUNCTION(BlueprintPure, Category = "CandleStand")
	int32 GetRemovableFuelCount(ELDCandleFuelType Type) const;
	// 当前份剩余秒数（空仓恒 0；名字沿用旧口径）
	UFUNCTION(BlueprintPure, Category = "CandleStand")
	float GetCurrentBlockRemainingSeconds() const
	{
		return CurrentBlockRemainingSeconds;
	}
	// 台内燃料总可燃秒数（当前份余量 + 其余整份按各自
	// 种类每份秒数加权）
	UFUNCTION(BlueprintPure, Category = "CandleStand")
	float GetTotalBurnSecondsRemaining() const;
	// 夜间光源吸引加成（供 ULDLightAttractionComponent
	// 集成时调用，见类注释）：未点燃恒 0；点燃时按当前
	// 燃料种类取满额/外半径（烧蜡 0.10/500cm、烧油
	// 0.12/550cm），按 Location 与本台的水平距离在
	// AttractionFullRadius..外半径间线性衰减，返回
	// 满额 x 衰减系数。昼夜系数/
	// 与手电篝火的叠加封顶归光源吸引组件，本函数只报
	// 本台这一盏的原始加成；多台烛台集成方取 max 不叠加。
	UFUNCTION(BlueprintPure, Category = "CandleStand|Light")
	float GetLightAttractionBonusAt(const FVector& Location) const;
	// 拆除守卫：台内无任何燃料（蜡+油皆空）才可拆（建造
	// 组件 CanDemolishPiece 查，有料拒绝拆除防吞料；先
	// RemoveFuel/RemoveOilFuel 取回整份或等烧完，见类注释）
	UFUNCTION(BlueprintPure, Category = "CandleStand")
	bool CanDemolish() const { return GetTotalFuelCount() <= 0; }
	// 拆除被拒中文原因（可拆时为空串，集成方 Toast 直用）
	UFUNCTION(BlueprintPure, Category = "CandleStand")
	FString GetDemolishBlockReason() const;

	// 存档导出/导入（结构口径见 FLDCandleStandSave 注释，
	// 含油量字段旧档兼容说明）。ApplySave 不广播事件，
	// 只恢复燃料/点燃/耐久、重启定时器、刷视觉；数值全部
	// 钳到合法范围防坏档（蜡先钳、油按剩余仓位钳，旧档
	// 无油量字段默认 0 不重置蜡量；破损或无燃料时存档
	// 点燃态不恢复）；
	// StandId 以本台配置/派生为准不被存档覆盖，
	// Location/Rotation 不传送。须在 BeginPlay 之后调用。
	FLDCandleStandSave ExportSave() const;
	void ApplySave(const FLDCandleStandSave& Data);

private:
	// 燃烧定时器一拍：破损先自动熄灭，否则推进 StepBurn
	// 并刷视觉（光源/火焰距离裁剪在 RefreshVisual 内判）
	void BurnCheck();
	// 推进 DeltaSeconds 的燃烧（定时器与 SimulateSeconds
	// 共用，保证两条路径口径一致）：当前份烧完滚下一份
	// （先烧完当前种类再切另一种），全部烧完自动熄灭
	// （Reason=FuelExhausted）
	void StepBurn(float DeltaSeconds);
	// 某种类每份燃烧秒数（钳下限 1 防配置 0 除零/死循环；
	// None 返回蜂蜡口径仅作兜底，调用方不传 None）
	float BurnSecondsPerUnit(ELDCandleFuelType Type) const;
	// 某种类台内份数
	int32 FuelCountOfType(ELDCandleFuelType Type) const;
	// 当前份是否已部分烧过（余量 < 整份秒数；取回守卫用）
	bool IsCurrentUnitPartial() const;
	// 加/取某种类燃料的共用落地（AddFuel/AddOilFuel、
	// RemoveFuel/RemoveOilFuel 共用，保证双燃料口径一致）
	int32 AddFuelOfType(ELDCandleFuelType Type, int32 Requested);
	int32 RemoveFuelOfType(ELDCandleFuelType Type, int32 MaxCount);
	// 燃料构成中文短语（「蜂蜡 x2 · 食用油 x1」，零份种类
	// 省略、空仓「无燃料」；提示/状态行共用）
	FString FuelSummaryText() const;
	// 点燃落地（状态+光源/火焰+定时器+标脏+广播；调用方
	// 已判定有燃料未破损）
	void LightUp();
	// 熄灭落地（状态+光源/火焰+停表+标脏+广播）
	void Extinguish(ELDCandleExtinguishReason Reason);
	// 按点燃状态启停 5 秒燃烧定时器（未点燃零轮询）
	void RefreshTimer();
	// 状态变化统一收尾：刷视觉 + 标脏 + 广播（监听方看到
	// 新状态；燃烧小数进度不走这里）
	void NotifyStateChanged();
	// 占位拼装落地：未指定正式网格的组件挂引擎基础形并
	// 染色（BeginPlay 一次；正式 Mesh 不动）
	void EnsurePlaceholderVisuals();
	// 按点燃/燃料/破损/玩家距离刷光源（强度/半径按当前
	// 燃料种类）+火焰显隐、燃料柱高度/染色与显隐、破损
	// 染色（交互/状态变化/燃烧拍调用）
	void RefreshVisual();
	// 占位色写入（动态材质实例 Color/BaseColor/Tint 同名
	// 参数，与晾晒架占位色同口径；火焰另写 EmissiveColor/
	// EmissiveIntensity，母材质无同名参数则无-op）
	void ApplyPlaceholderTint(UMaterialInstanceDynamic*& Mid,
		UStaticMeshComponent* MeshComp, const FLinearColor& Color,
		bool bEmissive = false);

	int32 FuelBlocks = 0;
	int32 OilPortions = 0;
	// 当前份种类（仓空恒 None；有料时恒为仓内有份数的种类）
	ELDCandleFuelType CurrentFuelType = ELDCandleFuelType::None;
	float CurrentBlockRemainingSeconds = 0.f;
	bool bLit = false;
	// 蜡柱是否占位圆柱（正式网格不缩放当油量表、不升降火焰）
	bool bPlaceholderWax = false;
	// 破损染色已应用状态（-1 未应用/0 完好/1 破损；只在
	// 翻转时写材质参数，燃烧拍不重复写）
	int32 LastBrokenVisualState = -1;
	// 燃料柱染色已应用状态（-1 未应用/0 空仓/1 蜂蜡暖米/
	// 2 食用油琥珀；只在当前种类翻转时写材质参数）
	int32 LastFuelTintState = -1;

	// 占位动态材质（仅占位件创建；UPROPERTY 防 GC）。拼装件
	// 数组与布局表同序对应（底盘 Mesh/蜡柱/烛芯/火焰各一份）
	UPROPERTY(Transient)
	UMaterialInstanceDynamic* BaseTintMaterial = nullptr;
	UPROPERTY(Transient)
	TArray<UMaterialInstanceDynamic*> AssemblyTintMaterials;
	UPROPERTY(Transient)
	UMaterialInstanceDynamic* WaxTintMaterial = nullptr;
	UPROPERTY(Transient)
	UMaterialInstanceDynamic* WickTintMaterial = nullptr;
	UPROPERTY(Transient)
	UMaterialInstanceDynamic* FlameOuterTintMaterial = nullptr;
	UPROPERTY(Transient)
	UMaterialInstanceDynamic* FlameInnerTintMaterial = nullptr;

	FTimerHandle BurnTimer;
};

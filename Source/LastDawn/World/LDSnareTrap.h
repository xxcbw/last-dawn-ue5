#pragma once
#include "CoreMinimal.h"
#include "LDBuildPiece.h"
#include "Systems/LDItemTypes.h"   // FLDItemAmount（诱饵造价/捕获产出）
#include "Systems/LDFoodSpoilageComponent.h" // ELDFoodFreshnessBand（诱饵新鲜度档，腐败肉加成；档位判据只此一处）
#include "TimerManager.h"
#include "World/LDWildlifeAnimal.h" // ELDWildlifeSpecies（捕获物种/产出档案）
#include "LDSnareTrap.generated.h"

class UBoxComponent;
class USphereComponent;
class UStaticMeshComponent;
class UInstancedStaticMeshComponent;
class UMaterialInstanceDynamic;
class ALDSnareTrap;

// 捕兽陷阱状态机：未武装 ->（放诱饵）已武装 ->（触发）
// 已触发空陷阱 / 有猎物 ->（收获或重新放饵）回到循环。
// 触发即消耗诱饵，任何触发后都须重新放饵才能再武装。
UENUM(BlueprintType)
enum class ELDSnareTrapState : uint8
{
	Unarmed   UMETA(DisplayName = "未武装"),   // 无诱饵，不判定
	Armed     UMETA(DisplayName = "已武装"),   // 有诱饵，低频检查中
	Triggered UMETA(DisplayName = "已触发"),   // 触发过（猎物逃脱/感染者踩中），待重新放饵
	HasPrey   UMETA(DisplayName = "有猎物")    // 捕获成功，产出待收获
};

// 一次触发的结果（OnTrapTriggered 广播口径，HUD Toast 映射文案）
UENUM(BlueprintType)
enum class ELDSnareTriggerResult : uint8
{
	PreyCaptured  UMETA(DisplayName = "捕获猎物"),
	PreyEscaped   UMETA(DisplayName = "猎物逃脱"),
	InfectedBound UMETA(DisplayName = "束缚感染者")
};

// 一次收获的产出包（与 FLDLivestockHarvestResult 同口径）：经
// OnPreyHarvested 委托 / TryHarvest 出参交给集成方入包，
// 本类不直接碰背包。Loot 已按物种掉落表掷骰合并（口径同
// ALDWildlifeAnimal::RollLoot，见类注释）。
USTRUCT(BlueprintType)
struct LASTDAWN_API FLDSnareHarvestResult
{
	GENERATED_BODY()
	UPROPERTY(BlueprintReadOnly, Category = "SnareTrap")
	ELDWildlifeSpecies Species = ELDWildlifeSpecies::Rabbit;
	UPROPERTY(BlueprintReadOnly, Category = "SnareTrap")
	TArray<FLDItemAmount> Loot;
};

// 捕兽陷阱存档（纯数据，与 FLDSpikeTrapSaveData 同口径）。
// 存档 v26 已接入：FLDWorldSaveData 已加
// TArray<FLDSnareTrapSaveData> 并升存档版本（旧档无此数组时
// 陷阱保持关卡/建造初始状态，未武装、无猎物），
// ULDSaveSubsystem 存档全图收集 ExportState、读档在建造组件
// 重生自建件之后按 TrapId 对号 ImportState。StructVersion 是
// 本结构自身的版本（与存档总版本分开）：字段只往尾部加、
// 旧数据缺字段取默认值，ImportState 按版本做兼容钳制。
// TrapId 关卡预置填唯一值，留空 BeginPlay 按落点坐标派生
// SnareTrap_Built_<X>_<Y>（同尖刺陷阱口径）。耐久口径同尖刺：
// 活的 Actor Health 是权威源、建造记录 Health 是镜像，本数组
// 与建造记录写档时须同值（集成方镜像，见 Docs/SnareTrap.md）。
// 离线不结算捕获：存的是状态本身，Armed 读档后从原状态继续
// 低频检查（离线期间不掷骰，防读档白捡猎物）。
USTRUCT(BlueprintType)
struct LASTDAWN_API FLDSnareTrapSaveData
{
	GENERATED_BODY()
	// 本结构版本（当前 2：尾部加诱饵档）；旧数据为 0/1 时缺
	// 字段取默认值兼容导入（1 无诱饵档=无加成，同旧口径）
	UPROPERTY() int32 StructVersion = 2;
	UPROPERTY() FName TrapId = NAME_None;
	UPROPERTY() ELDSnareTrapState State = ELDSnareTrapState::Unarmed;
	// 剩余耐久（即 Actor Health；<=0 为已耗尽，须修理才能再武装）
	UPROPERTY() float Durability = 0.f;
	// 耐久上限（即 Actor MaxHealth，含建造熟练度增益抬升值），
	// 单独入档理由同 FLDSpikeTrapSaveData.MaxDurability
	UPROPERTY() float MaxDurability = 0.f;
	// 当前诱饵物品 Id（State=Armed 时有效；触发即消耗清零）
	UPROPERTY() FName BaitItemId = NAME_None;
	// 尾部追加（StructVersion 2，不升存档总版本）：诱饵新鲜度档
	// （State=Armed 时有效，腐败/不新鲜诱饵的捕获率加成读档后
	// 不丢；旧数据缺字段默认 NotPerishable=无加成，与旧口径一致）
	UPROPERTY() ELDFoodFreshnessBand BaitFreshnessBand = ELDFoodFreshnessBand::NotPerishable;
	// 已捕获猎物种与待收获产出（State=HasPrey 时有效；产出
	// 独立存清单，收获前读档不丢、不重掷）
	UPROPERTY() ELDWildlifeSpecies CapturedSpecies = ELDWildlifeSpecies::Rabbit;
	UPROPERTY() TArray<FLDItemAmount> CapturedLoot;
};

// 状态变化（放饵/触发/捕获/收获/修理耗尽）：UI 提示听这个，
// 不用轮询
DECLARE_DYNAMIC_MULTICAST_DELEGATE_TwoParams(FOnLDSnareTrapStateChanged,
	ALDSnareTrap*, Trap, ELDSnareTrapState, NewState);
// 触发（捕获/逃脱/束缚感染者三选一）：Toast/音效接这个，
// TriggerActor 为踩中者（捕获时其本体随后被移出世界，
// 监听方不要持有其引用，物种看 OnPreyCaptured）
DECLARE_DYNAMIC_MULTICAST_DELEGATE_ThreeParams(FOnLDSnareTrapTriggered,
	ALDSnareTrap*, Trap, AActor*, TriggerActor, ELDSnareTriggerResult, Result);
// 捕获成功：产出已存入陷阱待收获（Loot 为预读清单，收获时
// 同一份经 OnPreyHarvested 再交出，不重复掷骰）。野生本体
// 移出世界口径同抓捕组件：监听方若回收进对象池须在广播内
// 自行 DeactivateForPool+隐藏，本类见其已隐藏则不再 Destroy
DECLARE_DYNAMIC_MULTICAST_DELEGATE_ThreeParams(FOnLDSnarePreyCaptured,
	ALDSnareTrap*, Trap, ELDWildlifeSpecies, Species, TArray<FLDItemAmount>, Loot);
// 收获成功：产出包交给集成方入包。满包不吞二选一（同畜牧
// 围栏收获）：① 收获前逐件查
// ULDInventoryComponent::CapacityFor（GetCapturedLoot 可预读），
// 装不下就别调 TryHarvest，产出留在陷阱里；② 直接 GrantItems
// 入包，装不下的进 PendingOverflow 暂存随存档落盘、腾位自动
// 补发。广播时产出已清空，不做入包失败回滚。Interact 收获
// 分支发现本委托无人监听时返回 false 且产出保留（不让未接线
// 的骨架把产出吞掉，同围栏口径）
DECLARE_DYNAMIC_MULTICAST_DELEGATE_ThreeParams(FOnLDSnarePreyHarvested,
	ALDSnareTrap*, Trap, AActor*, Interactor, FLDSnareHarvestResult, Result);
// 玩家交互请求放诱饵：本类不碰背包，集成方先查 CanPlaceBait +
// GetBaitOptions、从背包 RemoveItem 扣任一诱饵成功再回调
// TryPlaceBait(扣掉的 ItemId)（扣费失败什么都不调，状态不变，
// 不白武装也不吞诱饵）。易腐诱饵加成：集成方扣物前查被扣格
// GetSlotBand 后改回调 TryPlaceBaitWithBand 最准；仍调旧口时
// 本类用 Interact 时的预判档兜底（见类注释）。无监听时
// Interact 返回 false，不做免费武装（同尖刺陷阱修理口径）
DECLARE_DYNAMIC_MULTICAST_DELEGATE_TwoParams(FOnLDSnareBaitRequested,
	ALDSnareTrap*, Trap, AActor*, Interactor);
// 玩家交互请求修理（耐久耗尽时）：同尖刺陷阱口径，本类不碰
// 背包，集成方扣材料成功后回调 RepairTrap 回耐久
DECLARE_DYNAMIC_MULTICAST_DELEGATE_TwoParams(FOnLDSnareRepairRequested,
	ALDSnareTrap*, Trap, AActor*, Interactor);
// 耐久变化（每次触发损耗广播一次，Delta 为本次损耗）：集成方
// 可据此同步建造记录 Health；注意本类已自行扣过 Health，
// 不要再调 DamagePiece 同额扣一次（同尖刺陷阱）
DECLARE_DYNAMIC_MULTICAST_DELEGATE_ThreeParams(FOnLDSnareDurabilityChanged,
	ALDSnareTrap*, Trap, float, NewDurability, float, Delta);
// 耐久耗尽（绳套散架、不能再武装；修理回耐久后可重新放饵）
DECLARE_DYNAMIC_MULTICAST_DELEGATE_OneParam(FOnLDSnareTrapExhausted, ALDSnareTrap*, Trap);

// ============================================================================
// 捕兽陷阱（狩猎线，对标《明日之后》狩猎/陷阱玩法，只借玩法
// 不抄素材）
// - 玩法闭环：建造放置 -> 放诱饵武装（消耗纤维/食料，见下）->
//   野生动物进入绳套半径按物种概率捕获（鸡/兔高、鹿/野猪低），
//   产出存入陷阱 -> 玩家交互收获入包 -> 重新放饵再武装。
//   感染者踩中不捕获：被绳套束缚减速数秒 + 小额伤害，陷阱
//   照样触发待重新武装（营地周边放陷阱要防夜袭踩坏）。
//   掷骰失败猎物受惊逃跑（Scare），诱饵照样被吃掉。
// - 诱饵口径：物品表（Systems/LDItemTypes.cpp 内置默认表）
//   真实存在的 Fiber（纤维）/ Food（食料）/ RawMeat（生肉）/
//   RawFish（生鱼）任一，默认按此序 Fiber x2、Food x1、
//   RawMeat x1、RawFish x1（既有纤维/食料优先序不变，肉类
//   排后防误吃掉玩家鲜肉）；表里没有浆果类物品 Id，不编造
//   Berry——集成方日后登记浆果 Id 后加进 BaitOptions 即可，
//   本类不硬编码（待集成核对项见 Docs/SnareTrap.md）。
//   腐败下游（Docs/FoodSpoilage.md 第 9 条）：易腐诱饵按档给
//   捕获率加成——腐败档气味更重 +SpoiledBaitCaptureBonus
//   （默认 +0.15）、不新鲜档 +StaleBaitCaptureBonus（默认
//   +0.07），新鲜/非易腐零加成（鲜肉原口径不变），总概率钳
//   CaptureChanceCap（默认 0.90）。档位只认腐败组件
//   GetSlotBand 一套判据；扣物在集成方（建造组件按
//   BaitOptions 序 RemoveItem），本类 Interact 广播前先按
//   同一扣物路径预判将被扣的那格档位暂存，TryPlaceBait
//   回调时对号采用（对不上号按无加成，不假给）；集成方也
//   可扣物前自查档位直调 TryPlaceBaitWithBand（推荐终态，
//   届时预判可删）。优先扣腐败肉（而非先扣纤维）须集成方
//   改扣物顺序，见 Docs/FoodSpoilage.md 第 9 条集成点。
// - 捕获产出口径与狩猎一致：直接读被捕获动物档案
//   Profile.LootEntries（RawMeat/Hide/Bone/Feather，数量区间
//   + Chance），按 ALDWildlifeAnimal::RollLoot 同算法掷骰
//   合并同 Id。捕获不走动物死亡路径（不广播 OnWildlifeDied、
//   不生成地面掉落），产出只进本陷阱待收获，避免双份产出。
//   鸡/兔被陷阱捕获是产出线（肉/羽/皮），与抓捕组件的活捉
//   入栏线分开：想要活鸡入栏用抓捕组件，陷阱只出产出。
// - 感染者束缚口径复用尖刺陷阱：伤害组装 FLDDamageInfo 交
//   ULDDamageReceiverComponent::ApplyDamageInfo（无受击组件走
//   静态兜底），Instigator=陷阱自身（击杀不计玩家参与任务
//   击杀，同尖刺）；减速直接改 CharacterMovement MaxWalkSpeed、
//   束缚期满/死亡/销毁时按账本恢复，外部改速不覆盖。
// - 手机架构：不开 Tick。武装后单条一次性定时器自适应重排：
//   玩家 80m 内 5 秒一拍（0.2Hz），80m 外降频 20 秒一拍
//   （远距动物本就休眠不移动，降频只兜已在半径内/刷在半径内
//   的目标，不空转扫全图）。每拍只查触发球重叠 Actor
//   （GetOverlappingActors，QueryOnly），不扫全图、不做射线。
//   未武装/已触发/有猎物时定时器停掉零开销。同一动物掷骰
//   失败后有尝试冷却（防站圈里每拍重掷刷捕获率）。
// - 占位视觉不是白膜：旧木底板（继承 Mesh）+ 实例化绳圈
//   （InstancedStaticMesh 一次 DrawCall）+ 双木桩 + 诱饵团 +
//   猎物占位，灰黄低饱和末世染色，全部不投阴影。三态可视：
//   武装=绳圈大张+诱饵可见；已触发=绳圈收拢偏移+诱饵消失；
//   有猎物=绳圈收紧+猎物占位显形（物种毛色/体型）。状态变化
//   时才重排实例，无每帧开销。
// - 建造接线：继承 ALDBuildPiece，构件表 SnareTrap 行
//   PieceClass 显式指本类（同 SpikeTrap 口径），建议造价
//   木材+纤维+废铁（配方建议见 Docs/SnareTrap.md，建造表行
//   由集成方加）。耐久即继承的 Health/MaxHealth（构造 60，
//   绳套比尖刺脆）。战斗按钮/物品栏布局不受本类影响。
// ⚠️ 未编译验证（本机无 UE 环境），数值均为骨架值待真机手玩调。
// ============================================================================
UCLASS(Blueprintable)
class LASTDAWN_API ALDSnareTrap : public ALDBuildPiece
{
	GENERATED_BODY()
public:
	ALDSnareTrap();
	virtual void BeginPlay() override;
	virtual void EndPlay(const EEndPlayReason::Type EndPlayReason) override;

	// 绳圈实例化网格（引擎 Sphere 小珠串成圈，状态变化时重排；
	// 蓝图指定正式网格时只补缺失实例，见 cpp EnsureVisuals）
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "SnareTrap")
	UInstancedStaticMeshComponent* LoopMesh = nullptr;
	// 双木桩（Cube 染色拼装常驻）
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "SnareTrap")
	TArray<UStaticMeshComponent*> StakeMeshes;
	// 诱饵团占位（武装时可见；颜色按诱饵种类区分）
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "SnareTrap")
	UStaticMeshComponent* BaitMesh = nullptr;
	// 猎物占位（有猎物时可见，物种毛色/体型缩放，固定姿态
	// 不动画——手机口径，正式模型接入后由蓝图接管）
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "SnareTrap")
	UStaticMeshComponent* PreyMesh = nullptr;
	// 触发球：只重叠不阻挡（QueryOnly + Pawn Overlap），
	// 半径 = CaptureRadius，低频检查时读其重叠列表
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "SnareTrap")
	USphereComponent* TriggerSphere = nullptr;
	// 交互盒：Visibility 供主角 Interact 射线命中（与触发球
	// 分开，触发半径放大不扩大可点/挡射线面）
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "SnareTrap")
	UBoxComponent* HitBox = nullptr;

	// 存档对号标记：关卡预置可填唯一值；留空按落点坐标派生
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "SnareTrap")
	FName TrapId = NAME_None;
	// 交互距离（cm，与尖刺陷阱/收集器/菜园 350 对齐）
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "SnareTrap",
		meta = (ClampMin = "0.0"))
	float InteractRange = 350.f;
	// 开局预置武装（关卡摆景/营地初始陷阱）：BeginPlay 直接
	// 以 BaitOptions 首项为诱饵进入武装，不扣任何物品；
	// 正常玩法建造后由玩家放饵武装
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "SnareTrap")
	bool bInitiallyArmed = false;

	// 诱饵选项（任一扣成功即可武装）：默认 Fiber x2 / Food x1 /
	// RawMeat x1 / RawFish x1，均为物品表真实 Id；浆果类 Id
	// 尚不存在，登记后加一行即可。顺序即集成方扣物优先序
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "SnareTrap|Bait")
	TArray<FLDItemAmount> BaitOptions;
	// 易腐诱饵捕获率加成（绝对概率，骨架值）：腐败肉气味更
	// 重招兽，不新鲜次之；新鲜/非易腐（纤维）零加成
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "SnareTrap|Bait",
		meta = (ClampMin = "0.0", ClampMax = "0.5"))
	float SpoiledBaitCaptureBonus = 0.15f;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "SnareTrap|Bait",
		meta = (ClampMin = "0.0", ClampMax = "0.5"))
	float StaleBaitCaptureBonus = 0.07f;
	// 含加成的捕获率上限（防小动物必中，逃脱仍是玩法一环）
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "SnareTrap|Bait",
		meta = (ClampMin = "0.0", ClampMax = "1.0"))
	float CaptureChanceCap = 0.90f;
	// 捕获半径（cm）：动物/感染者中心进入此半径才判定
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "SnareTrap|Capture",
		meta = (ClampMin = "50.0"))
	float CaptureRadius = 180.f;
	// 检查间隔（秒）：默认 5 秒 = 0.2Hz，手机低频口径
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "SnareTrap|Capture",
		meta = (ClampMin = "1.0"))
	float CheckIntervalSeconds = 5.f;
	// 距离裁剪：玩家远于此（cm，默认 80m）检查降频到
	// FarCheckIntervalSeconds（不完全暂停，理由见类注释）
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "SnareTrap|Capture",
		meta = (ClampMin = "1000.0"))
	float FarCullDistance = 8000.f;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "SnareTrap|Capture",
		meta = (ClampMin = "5.0"))
	float FarCheckIntervalSeconds = 20.f;
	// 同一动物掷骰失败后的再判定冷却（秒）：失败动物已受惊
	// 逃跑，冷却防其折返站圈里被每拍重掷
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "SnareTrap|Capture",
		meta = (ClampMin = "0.0"))
	float RetryCooldownSeconds = 30.f;

	// 物种捕获概率（进入半径掷一次）：小动物高、大型/凶猛低
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "SnareTrap|Chance",
		meta = (ClampMin = "0.0", ClampMax = "1.0"))
	float ChickenCaptureChance = 0.65f;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "SnareTrap|Chance",
		meta = (ClampMin = "0.0", ClampMax = "1.0"))
	float RabbitCaptureChance = 0.60f;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "SnareTrap|Chance",
		meta = (ClampMin = "0.0", ClampMax = "1.0"))
	float GoatCaptureChance = 0.35f;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "SnareTrap|Chance",
		meta = (ClampMin = "0.0", ClampMax = "1.0"))
	float DeerCaptureChance = 0.25f;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "SnareTrap|Chance",
		meta = (ClampMin = "0.0", ClampMax = "1.0"))
	float BoarCaptureChance = 0.15f;

	// 每次触发损耗的耐久：动物触发（捕获/逃脱同）与感染者
	// 挣扎触发分开计，感染者损耗更大
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "SnareTrap|Durability",
		meta = (ClampMin = "0.0"))
	float DurabilityLossPerAnimalTrigger = 8.f;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "SnareTrap|Durability",
		meta = (ClampMin = "0.0"))
	float DurabilityLossPerInfectedTrigger = 15.f;

	// 感染者束缚：小额伤害 + 移速倍率 + 束缚秒数（骨架值：
	// 拖住夜袭一只数秒，不是防御主力，尖刺陷阱才是）
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "SnareTrap|Infected",
		meta = (ClampMin = "0.0"))
	float InfectedBindDamage = 6.f;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "SnareTrap|Infected",
		meta = (ClampMin = "0.05", ClampMax = "1.0"))
	float InfectedBindSlowMultiplier = 0.35f;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "SnareTrap|Infected",
		meta = (ClampMin = "0.1"))
	float InfectedBindSeconds = 4.f;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "SnareTrap|Infected",
		meta = (ClampMin = "0.0"))
	float InfectedBindStaggerPower = 4.f;

	UPROPERTY(BlueprintAssignable, Category = "SnareTrap")
	FOnLDSnareTrapStateChanged OnStateChanged;
	UPROPERTY(BlueprintAssignable, Category = "SnareTrap")
	FOnLDSnareTrapTriggered OnTrapTriggered;
	UPROPERTY(BlueprintAssignable, Category = "SnareTrap")
	FOnLDSnarePreyCaptured OnPreyCaptured;
	UPROPERTY(BlueprintAssignable, Category = "SnareTrap")
	FOnLDSnarePreyHarvested OnPreyHarvested;
	UPROPERTY(BlueprintAssignable, Category = "SnareTrap")
	FOnLDSnareBaitRequested OnBaitRequested;
	UPROPERTY(BlueprintAssignable, Category = "SnareTrap")
	FOnLDSnareRepairRequested OnRepairRequested;
	UPROPERTY(BlueprintAssignable, Category = "SnareTrap")
	FOnLDSnareDurabilityChanged OnDurabilityChanged;
	UPROPERTY(BlueprintAssignable, Category = "SnareTrap")
	FOnLDSnareTrapExhausted OnTrapExhausted;

	// 统一交互入口（主角 Interact 射线命中时调用，同尖刺陷阱
	// 签名）。优先级：有猎物->收获（无人监听收获委托则返回
	// false 产出保留）；耐久耗尽->请求修理；未武装/已触发->
	// 请求放饵（无监听返回 false 不免费武装）；武装中返回
	// false 无动作（状态看 GetInteractPrompt）。超距返回 false。
	// 未耗尽的耐久修理走建造 RepairPiece，不占交互（同尖刺
	// 满/未满口径，见 Docs/SnareTrap.md）。
	UFUNCTION(BlueprintCallable, Category = "SnareTrap|Interact")
	bool Interact(AActor* Interactor);
	// HUD 交互提示文案（如「收获猎物（野兔）」「放诱饵武装
	// 捕兽陷阱（纤维 x2）」「捕兽陷阱已武装（耐久 52/60）」
	// 「修理捕兽陷阱（已耗尽，耐久 0/60）」）；中文直写未接本地化
	UFUNCTION(BlueprintPure, Category = "SnareTrap|Interact")
	FText GetInteractPrompt() const;

	// 当前是否可放饵武装（未武装/已触发且耐久 >0）：集成方
	// 扣诱饵前先查，不可武装就别扣（防有猎物/耗尽还吞诱饵）
	UFUNCTION(BlueprintPure, Category = "SnareTrap")
	bool CanPlaceBait() const;
	// 诱饵选项表（集成方任选其一扣费；空表 = 配置错误不可武装）
	UFUNCTION(BlueprintPure, Category = "SnareTrap")
	TArray<FLDItemAmount> GetBaitOptions() const { return BaitOptions; }
	// 放饵武装：集成方先 RemoveItem 扣成功再调（或听
	// OnBaitRequested 后扣费回调），BaitItemId 须在 BaitOptions
	// 内。本函数不扣物品；不可武装/诱饵不在表内返回 false 且
	// 状态不变（集成方若已误扣需自行 GrantItems 退回，正常
	// 路径先查 CanPlaceBait 不会走到这里）。
	UFUNCTION(BlueprintCallable, Category = "SnareTrap")
	bool TryPlaceBait(FName BaitItemId);
	// 带档放饵（推荐集成口）：集成方扣物前查被扣格的
	// ULDFoodSpoilageComponent::GetSlotBand，扣成功后连档
	// 回调，腐败/不新鲜诱饵的捕获率加成以此档为准。旧
	// TryPlaceBait 等价于传 Interact 预判档（无预判/对不上
	// 号按 NotPerishable 无加成）。其余口径同 TryPlaceBait。
	UFUNCTION(BlueprintCallable, Category = "SnareTrap")
	bool TryPlaceBaitWithBand(FName BaitItemId, ELDFoodFreshnessBand BaitBand);
	// 收获：取走全部捕获产出。成功时产出清空、状态回未武装、
	// 产出包写 OutResult 并广播 OnPreyHarvested，返回 true；
	// 无猎物返回 false 且 OutResult 清空。满包不吞保证方式
	// 见 OnPreyHarvested 委托注释。
	UFUNCTION(BlueprintCallable, Category = "SnareTrap")
	bool TryHarvest(AActor* Interactor, FLDSnareHarvestResult& OutResult);
	// 物种捕获概率（HUD/图鉴预判用，与判定同源）：物种基础
	// 概率 + 当前诱饵档加成（武装中才有诱饵），钳
	// CaptureChanceCap；未武装时即基础概率
	UFUNCTION(BlueprintPure, Category = "SnareTrap")
	float GetCaptureChance(ELDWildlifeSpecies InSpecies) const;
	// 当前诱饵档的捕获率加成（未武装/新鲜/非易腐为 0）
	UFUNCTION(BlueprintPure, Category = "SnareTrap")
	float GetBaitCaptureBonus() const;
	// 当前诱饵新鲜度档（未武装为 NotPerishable）
	UFUNCTION(BlueprintPure, Category = "SnareTrap")
	ELDFoodFreshnessBand GetBaitFreshnessBand() const { return BaitFreshnessBand; }

	// 修理：回 Amount 耐久（钳到 MaxHealth），返回修理后耐久；
	// 材料扣除由集成方在修理委托处理里先扣，本函数只回耐久。
	// 修理不自动武装（仍须放饵），状态不变（同尖刺修理口径，
	// 区别是尖刺修回即武装、绳套还差诱饵一步）。
	UFUNCTION(BlueprintCallable, Category = "SnareTrap")
	float RepairTrap(float Amount);
	// 建造系统耐久同步口（同尖刺 SyncDurability：上限只升不降、
	// 绝对值幂等、不广播不标脏）；耐久同步到 0 且武装中时
	// 停检查定时器（诱饵保留，修回后自动续查，不白吃诱饵）
	UFUNCTION(BlueprintCallable, Category = "SnareTrap")
	void SyncDurability(float NewDurability, float DurabilityCeiling = 0.f);
	// 对象池回收/关卡重置：停定时器、恢复束缚减速、清猎物/
	// 诱饵/冷却账本、耐久回满、回未武装；MaxHealth 回构造
	// 标准上限。不广播事件。
	UFUNCTION(BlueprintCallable, Category = "SnareTrap")
	void ResetTrapState();

	UFUNCTION(BlueprintPure, Category = "SnareTrap")
	ELDSnareTrapState GetState() const { return State; }
	UFUNCTION(BlueprintPure, Category = "SnareTrap")
	bool IsArmed() const { return State == ELDSnareTrapState::Armed; }
	UFUNCTION(BlueprintPure, Category = "SnareTrap")
	bool HasPrey() const { return State == ELDSnareTrapState::HasPrey; }
	UFUNCTION(BlueprintPure, Category = "SnareTrap")
	float GetDurability() const { return Health; }
	UFUNCTION(BlueprintPure, Category = "SnareTrap")
	float GetDurabilityFraction() const
	{
		return MaxHealth > 0.f ? FMath::Clamp(Health / MaxHealth, 0.f, 1.f) : 0.f;
	}
	// 是否已耗尽（耐久 <=0；建造记录覆盖 Health 后以此为准）
	UFUNCTION(BlueprintPure, Category = "SnareTrap")
	bool IsExhausted() const { return Health <= 0.f; }
	// 待收获产出预读（满包预检用；无猎物返回空表）
	UFUNCTION(BlueprintPure, Category = "SnareTrap")
	TArray<FLDItemAmount> GetCapturedLoot() const { return CapturedLoot; }
	UFUNCTION(BlueprintPure, Category = "SnareTrap")
	ELDWildlifeSpecies GetCapturedSpecies() const { return CapturedSpecies; }
	UFUNCTION(BlueprintPure, Category = "SnareTrap")
	FName GetBaitItemId() const { return BaitItemId; }
	// 是否可拆除（同畜牧围栏/储物箱非空拒拆口径，建造组件
	// CanDemolishPiece 查本口）：陷阱里有捕获物/未收获产出
	// （State=HasPrey 或 CapturedLoot 非空）时不可拆，防拆陷阱
	// 吞产出、也防读档重建销毁路径无条件返还复制物品，玩家
	// 先收获再拆。诱饵口径：已武装（有诱饵未触发）可拆、诱饵
	// 不返还——诱饵是放饵时已消耗的消耗品（同净水器滤芯剩余
	// 次数不返还），且武装中无卸饵交互，拒拆会把陷阱锁死到
	// 触发为止；拆除返还只走建造系统通用比例，不含诱饵。
	// 未武装/已触发空陷阱可正常拆。
	UFUNCTION(BlueprintPure, Category = "SnareTrap")
	bool CanDemolish() const;
	// 不可拆除原因（UI Toast 文案；可拆时返回空文本）
	UFUNCTION(BlueprintPure, Category = "SnareTrap")
	FText GetDemolishBlockReason() const;

	// 存档导出/导入（结构口径见 FLDSnareTrapSaveData 注释，
	// v26 已接入）。ImportState 不广播事件，只
	// 恢复状态/耐久/诱饵/猎物产出、按状态启停定时器、刷视觉；
	// 数值全部钳到合法范围防坏档；TrapId 以本台配置/派生为准
	// 不被存档覆盖。须在 BeginPlay 之后调用。
	FLDSnareTrapSaveData ExportState() const;
	void ImportState(const FLDSnareTrapSaveData& Data);

private:
	// 低频检查一拍：距离裁剪定下一拍间隔 -> 查触发球重叠 ->
	// 感染者优先束缚、否则动物按物种概率捕获（单拍至多触发
	// 一次，触发后停表待重新武装）
	void CheckTrap();
	// 按当前状态/玩家距离启停检查定时器（武装且耐久 >0 才跑）
	void RefreshCheckTimer();
	// 捕获成功落地：掷产出、置有猎物、损耗耐久、广播、移出
	// 野生本体（口径见 OnPreyCaptured 委托注释）
	void CaptureAnimal(ALDWildlifeAnimal* Animal);
	// 掷骰失败：动物受惊逃跑、置已触发、损耗耐久、广播
	void AnimalEscaped(ALDWildlifeAnimal* Animal);
	// 感染者踩中：小额伤害 + 束缚减速、置已触发、损耗耐久、广播
	void BindInfected(AActor* Infected);
	// 触发共用收尾：消耗诱饵、扣耐久（广播/耗尽处理）、停表、
	// 刷视觉、标脏（顺序：先置状态再广播，监听方看到新状态）
	void FinishTrigger(ELDSnareTrapState NewState, float DurabilityLoss);
	// 按动物档案掉落表掷产出（算法同 RollLoot：Chance 掷骰、
	// 数量 Min~Max、合并同 Id、剔除 <=0）
	TArray<FLDItemAmount> RollCaptureLoot(const ALDWildlifeAnimal* Animal) const;
	// 束缚减速账本（同尖刺陷阱减速口径）：恢复只在当前速度
	// 仍约等于本陷阱设下的减速值时执行，外部改速不覆盖
	void ApplyBindSlow(AActor* Target);
	void RestoreBindSlow();
	void HandleBindExpired();
	// 状态统一入口：置状态 + 刷视觉 + 广播（不标脏，标脏由
	// 各动作路径按离散变化口径决定）
	void SetState(ELDSnareTrapState NewState);
	// 占位视觉落地（BeginPlay 一次）：底板+木桩+诱饵+猎物占位
	// 挂引擎基础形染色，蓝图已指定网格时不覆盖
	void EnsureVisuals();
	// 按状态重排绳圈实例/显隐诱饵与猎物/换绳色（三态可视）
	void RefreshVisual();
	// 占位色写入（与 LDSpikeTrap 同口径）
	void ApplyPlaceholderTint(UMaterialInstanceDynamic*& Mid,
		UPrimitiveComponent* MeshComp, const FLinearColor& Color);
	// 物种显示名（提示文案用，取档案 DisplayName，空则兜底）
	FText SpeciesDisplayName(ELDWildlifeSpecies InSpecies) const;

	// Interact 广播 OnBaitRequested 前按集成方扣物路径预判
	// 将被扣的诱饵及其档位（见类注释）；TryPlaceBait 对号
	// 采用后即清，预判与实际扣物不一致时不给加成
	void PredictPendingBait(AActor* Interactor);
	ELDSnareTrapState State = ELDSnareTrapState::Unarmed;
	FName BaitItemId = NAME_None;
	// 当前诱饵档（武装时定格，触发/收获/重置清回
	// NotPerishable；存档尾部字段同名落盘，见存档结构注释）
	ELDFoodFreshnessBand BaitFreshnessBand = ELDFoodFreshnessBand::NotPerishable;
	FName PendingBaitItemId = NAME_None;
	ELDFoodFreshnessBand PendingBaitBand = ELDFoodFreshnessBand::NotPerishable;
	ELDWildlifeSpecies CapturedSpecies = ELDWildlifeSpecies::Rabbit;
	TArray<FLDItemAmount> CapturedLoot;
	// 动物再判定冷却账本：弱引用 -> 下次可判定世界时间；
	// 每拍顺手剔除失效项，表大小受半径内动物数约束
	TMap<TWeakObjectPtr<AActor>, float> NextAttemptAtByAnimal;
	// 束缚账本（至多一只感染者，触发即停表不会叠第二只）
	TWeakObjectPtr<AActor> BoundInfected;
	float BindBaseSpeed = 0.f;
	float BindAppliedSpeed = 0.f;
	bool bBindSlowed = false;

	UPROPERTY(Transient)
	UMaterialInstanceDynamic* BaseTintMaterial = nullptr;
	UPROPERTY(Transient)
	UMaterialInstanceDynamic* LoopTintMaterial = nullptr;
	UPROPERTY(Transient)
	TArray<UMaterialInstanceDynamic*> StakeTintMaterials;
	UPROPERTY(Transient)
	UMaterialInstanceDynamic* BaitTintMaterial = nullptr;
	UPROPERTY(Transient)
	UMaterialInstanceDynamic* PreyTintMaterial = nullptr;
	// 占位标记（EnsureVisuals 判定）：蓝图已指定正式网格的件
	// 不重排/不缩放/不染色，只做显隐（诱饵/猎物）
	bool bLoopPlaceholder = false;
	bool bBaitPlaceholder = false;
	bool bPreyPlaceholder = false;

	FTimerHandle CheckTimer;
	FTimerHandle BindTimer;
};

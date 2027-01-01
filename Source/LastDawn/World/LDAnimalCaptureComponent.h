#pragma once
#include "CoreMinimal.h"
#include "Components/ActorComponent.h"
#include "Systems/LDItemTypes.h"     // FLDItemAmount（诱饵造价）
#include "World/LDLivestockPen.h"   // ELDLivestockSpecies（携带/入栏物种）
#include "World/LDWildlifeAnimal.h" // ELDWildlifeSpecies（野生来源物种）
#include "LDAnimalCaptureComponent.generated.h"

class ALDLivestockPen;
class ALDWildlifeAnimal;
class ULDAnimalCaptureComponent;
class ULDInventoryComponent;

// 抓捕/入栏失败原因（HUD Toast 直接映射文案，见 GetFailReasonText）。
// None 表示可执行（CanCapture/CanDeliverToPen 的 OutReason 语义）。
UENUM(BlueprintType)
enum class ELDCaptureFailReason : uint8
{
	None,               // 可执行
	InvalidTarget,      // 目标为空/已销毁
	SpeciesNotCapturable, // 非可抓物种（兔/鹿/野猪不入栏）
	AnimalDead,         // 目标已死亡（尸体走狩猎掉落，不抓）
	AlreadyCarrying,    // 已携带一只（一次只带一只，先入栏/放生）
	NotCarrying,        // 未携带动物（入栏时）
	TooFar,             // 超出抓捕/入栏距离
	NoInventory,        // Owner 无背包组件（集成未接线）
	NotEnoughBait,      // 诱饵不足（未扣任何物品）
	OnCooldown,         // 抓捕尝试冷却中（防连点刷成功率）
	PenRejectsAnimal    // 围栏拒绝（满栏/异种，携带保留不吞动物）
};

// 抓捕成功：CarriedSpecies 已置位、野生动物本体即将移出世界
// （广播后本组件销毁它；监听方若想走对象池回收，须在广播内
// 自行 DeactivateForPool+Release 并隐藏，组件见其已隐藏则不再
// Destroy）。蓝图接音效/Toast（「抓到一只鸡，带回围栏」）。
DECLARE_DYNAMIC_MULTICAST_DELEGATE_TwoParams(FOnLDAnimalCaptured,
	ULDAnimalCaptureComponent*, Capture, ELDLivestockSpecies, Species);
// 抓捕掷骰失败（诱饵已消耗、动物已受惊逃跑）：Toast 提示重试
// 需等它冷静/重新接近，不要原地连点（冷却+逃跑双重节流）
DECLARE_DYNAMIC_MULTICAST_DELEGATE_TwoParams(FOnLDAnimalCaptureFailed,
	ULDAnimalCaptureComponent*, Capture, ELDLivestockSpecies, Species);
// 入栏成功（TryDeliverToPen 内 Pen->TryAddAnimal 成功后广播，
// 携带已清空）：任务/UI 计数听这个，不用轮询围栏只数
DECLARE_DYNAMIC_MULTICAST_DELEGATE_TwoParams(FOnLDAnimalDeliveredToPen,
	ULDAnimalCaptureComponent*, Capture, ALDLivestockPen*, Pen);
// 携带状态变化（抓到/入栏/放生/读档恢复）：HUD 携带提示刷新
// 听这个，CarriedSpecies 为 None 表示已放下
DECLARE_DYNAMIC_MULTICAST_DELEGATE_TwoParams(FOnLDCarriedAnimalChanged,
	ULDAnimalCaptureComponent*, Capture, ELDLivestockSpecies, CarriedSpecies);

// ============================================================================
// 动物抓捕（畜牧围栏的动物来源，2027-01-01 新增）：野外抓野生
// 鸡/山羊 -> 携带带回营地 -> 入栏（ALDLivestockPen::TryAddAnimal）。
// 补齐 Docs/LivestockPen.md 集成状态第 4 项「动物来源」中抓捕
// 一路（游商活畜/任务奖励仍归集成方，入栏口同一个 TryAddAnimal）。
//
// 物种映射：野生鸡 Chicken -> 栏内鸡 Chicken；野生山羊 Goat ->
// 栏内羊 Sheep（野生系统无家羊、围栏无山羊，末世驯化口径合一，
// 产羊奶）。兔/鹿/野猪不可抓（兔无栏位产出、鹿体型/野性不适合
// 小围栏、野猪反击型抓捕不合玩法），抓它们走狩猎掉落线。
//
// 玩法口径：
// - 一次只携带一只（抱着鸡没法再抓羊；也防一次扫空野外生态）。
//   携带期间不占背包格、不减速（骨架口径，减速待真机手玩再议）。
// - 诱饵消耗 Fiber（与围栏饲料同物，纤维代草料口径一致）：
//   鸡 2、羊 4，尝试即消耗（成功失败都吃，失败是真代价防无脑
//   连点）。诱饵从 Owner 的 ULDInventoryComponent 原子扣除
//   （RemoveItem 不足不扣），无背包组件直接失败不假成功。
// - 成功率：鸡基础 75%、羊 55%（羊体型大更难制服）；目标警戒
//   -10%、逃跑中 -25%（鼓励潜行接近/等它吃草时下手，与潜行
//   系统方向一致），钳制 5%~95% 永不保底/永不绝望。失败动物
//   立即受惊逃跑（Scare），加上 1.5 秒尝试冷却，刷成功率要
//   重新追踪接近。
// - 距离：抓捕 300cm（贴身扑抓，比 Interact 350 略近）、入栏
//   450cm（栏体 3x3 米，站栏边即可放进去，不用贴 HitBox）。
// - 入栏失败（满栏/异种）携带保留、动物不吞，玩家换栏/扩栏
//   再放；放生 ReleaseCarried 直接清空携带（不回生野生动物，
//   生态补员归刷怪导演环带口径）。
//
// 手机架构：无 Tick、无定时器。冷却用世界时间戳判定；最近可抓
// 动物查询 FindNearestCapturable 是全图扫野生动物类（同屏上限
// 6 只+关卡预置，量级小），但仍只许 HUD 低频（约 0.25 秒）或
// 交互触发时调用，禁止每帧调。捕获成功销毁野生本体：刷怪导演
// ActiveWildlife 是弱引用、下一拍 Prune 自动剔除已销毁项
// （LDSpawnDirector 已有此兜底），对象池 FreeList 亦弱引用，
// 不悬空、不占生态名额（导演下个补员拍自然补新动物）。
//
// 存档（v25 已接）：携带物种落 WorldData.CarriedAnimalSpecies
//（ULDSaveSubsystem 收集 GetCarriedSpecies、读档 >=25 时
// RestoreCarriedSpecies 恢复，只恢复携带状态不刷野生实体；
// 旧档 <25 整段跳过不重置当前携带）。抓到/入栏/放生标脏合并
// 自动存；新游戏清携带（LDGameFlowWidget::StartNewGame）。
// 重生是否保留携带未定（死亡处理未接本组件，见集成说明）。
// ⚠️ 未编译验证（本机无 UE 环境），数值均为骨架值待真机手玩调。
// ============================================================================
UCLASS(ClassGroup = (LastDawn), meta = (BlueprintSpawnableComponent))
class LASTDAWN_API ULDAnimalCaptureComponent : public UActorComponent
{
	GENERATED_BODY()
public:
	ULDAnimalCaptureComponent();

	// 抓捕距离（cm）：贴身扑抓，略近于 Interact 350
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Capture",
		meta = (ClampMin = "0.0"))
	float CaptureRange = 300.f;
	// 入栏距离（cm）：栏体 3x3 米，站栏边可放（本体中心距）
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Capture",
		meta = (ClampMin = "0.0"))
	float DeliverRange = 450.f;
	// 诱饵物品 Id（纤维代草料，与围栏饲料同口径）
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Capture")
	FName BaitItemId = TEXT("Fiber");
	// 单次抓捕尝试消耗的诱饵数（成功失败都消耗）
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Capture",
		meta = (ClampMin = "1"))
	int32 ChickenBaitCount = 2;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Capture",
		meta = (ClampMin = "1"))
	int32 SheepBaitCount = 4;
	// 基础成功率 0~1（警戒/逃跑修正见类注释，钳制 5%~95%）
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Capture",
		meta = (ClampMin = "0.0", ClampMax = "1.0"))
	float ChickenBaseChance = 0.75f;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Capture",
		meta = (ClampMin = "0.0", ClampMax = "1.0"))
	float SheepBaseChance = 0.55f;
	// 两次抓捕尝试最小间隔（秒）：防连点，失败动物已逃跑
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Capture",
		meta = (ClampMin = "0.0"))
	float AttemptCooldownSeconds = 1.5f;

	UPROPERTY(BlueprintAssignable, Category = "Capture")
	FOnLDAnimalCaptured OnAnimalCaptured;
	UPROPERTY(BlueprintAssignable, Category = "Capture")
	FOnLDAnimalCaptureFailed OnAnimalCaptureFailed;
	UPROPERTY(BlueprintAssignable, Category = "Capture")
	FOnLDAnimalDeliveredToPen OnAnimalDeliveredToPen;
	UPROPERTY(BlueprintAssignable, Category = "Capture")
	FOnLDCarriedAnimalChanged OnCarriedAnimalChanged;

	// 野生 -> 栏内物种映射（鸡->鸡、山羊->羊，其余 None 不可抓）
	UFUNCTION(BlueprintPure, Category = "Capture")
	static ELDLivestockSpecies MapWildlifeToLivestock(ELDWildlifeSpecies Wildlife);
	UFUNCTION(BlueprintPure, Category = "Capture")
	static bool IsCapturableSpecies(ELDWildlifeSpecies Wildlife)
	{
		return MapWildlifeToLivestock(Wildlife) != ELDLivestockSpecies::None;
	}
	// 物种显示名（提示文案共用：鸡/羊）
	UFUNCTION(BlueprintPure, Category = "Capture")
	static FText SpeciesDisplayName(ELDLivestockSpecies Species);
	// 失败原因 -> HUD 文案（None 返回空文本）
	UFUNCTION(BlueprintPure, Category = "Capture")
	static FText GetFailReasonText(ELDCaptureFailReason Reason);

	// 当前携带物种（None = 空手）
	UFUNCTION(BlueprintPure, Category = "Capture")
	ELDLivestockSpecies GetCarriedSpecies() const { return CarriedSpecies; }
	UFUNCTION(BlueprintPure, Category = "Capture")
	bool IsCarrying() const { return CarriedSpecies != ELDLivestockSpecies::None; }
	// 抓该动物的诱饵造价（不可抓物种返回 None x0）
	UFUNCTION(BlueprintPure, Category = "Capture")
	FLDItemAmount GetBaitCost(const ALDWildlifeAnimal* Animal) const;
	// 当前抓捕成功率 0~1（含警戒/逃跑修正；不可抓/已死返回 0）
	UFUNCTION(BlueprintPure, Category = "Capture")
	float GetCaptureChance(const ALDWildlifeAnimal* Animal) const;
	// 抓捕预检（不扣诱饵不掷骰）：HUD 提示/按钮可用性用，
	// OutReason 给失败文案映射。true = 可调 TryCapture。
	UFUNCTION(BlueprintPure, Category = "Capture")
	bool CanCapture(const ALDWildlifeAnimal* Animal,
		ELDCaptureFailReason& OutReason) const;
	// 入栏预检（携带/距离/围栏是否收：满栏异种在此预判，
	// 真入栏仍以 TryAddAnimal 返回值为准）
	UFUNCTION(BlueprintPure, Category = "Capture")
	bool CanDeliverToPen(const ALDLivestockPen* Pen,
		ELDCaptureFailReason& OutReason) const;
	// 最近的可抓野生动物（MaxDistance 内、存活、鸡/山羊）；
	// 全图扫野生动物类，只许低频/交互触发调用（见类注释）。
	// 无则返回 nullptr。OutDistance 为水平距离 cm。
	UFUNCTION(BlueprintCallable, Category = "Capture")
	ALDWildlifeAnimal* FindNearestCapturable(float MaxDistance,
		float& OutDistance) const;

	// 抓捕尝试：预检 -> 扣诱饵（原子，不足不扣）-> 掷骰。
	// 返回 true = 抓到并开始携带（野生本体已移出世界）；
	// false 时 OutReason 区分「没尝试」（预检失败，诱饵未扣）
	// 与「掷骰失败」（OutReason=None 但返回 false，诱饵已扣、
	// 动物受惊逃跑，听 OnAnimalCaptureFailed 播提示）。
	UFUNCTION(BlueprintCallable, Category = "Capture")
	bool TryCapture(ALDWildlifeAnimal* Animal, ELDCaptureFailReason& OutReason);
	// 带回围栏入栏：调 Pen->TryAddAnimal(携带物种)，成功清空
	// 携带并广播；满栏/异种返回 false 且携带保留（不吞动物）。
	UFUNCTION(BlueprintCallable, Category = "Capture")
	bool TryDeliverToPen(ALDLivestockPen* Pen, ELDCaptureFailReason& OutReason);
	// 放生：清空携带（不回生野生动物，见类注释）。空手无动作。
	UFUNCTION(BlueprintCallable, Category = "Capture")
	void ReleaseCarried();
	// 读档恢复携带（存档 v25 恢复侧/新游戏清携带用；不广播
	// 抓捕事件、不标脏，只广播携带变化供 HUD 刷新）
	UFUNCTION(BlueprintCallable, Category = "Capture")
	void RestoreCarriedSpecies(ELDLivestockSpecies Species);

	// HUD 交互提示（如「抓捕野鸡（纤维 x2 · 成功率 75%）」
	// 「把鸡放进围栏」）；不可执行时返回失败原因文案。
	// 文案暂为中文直写，未接本地化表（同围栏提示口径）。
	UFUNCTION(BlueprintPure, Category = "Capture")
	FText GetCapturePrompt(const ALDWildlifeAnimal* Animal) const;
	UFUNCTION(BlueprintPure, Category = "Capture")
	FText GetDeliverPrompt(const ALDLivestockPen* Pen) const;

private:
	ELDLivestockSpecies CarriedSpecies = ELDLivestockSpecies::None;
	// 上次尝试的世界时间（冷却判定，无 Tick 轮询）
	float LastAttemptAtSeconds = -1000.f;
	// Owner 的背包组件（每次现查不缓存：Owner 换装/组件增删
	// 不悬空；抓捕是低频交互，现查开销可忽略）
	ULDInventoryComponent* GetInventory() const;
	void SetCarriedSpecies(ELDLivestockSpecies Species);
};

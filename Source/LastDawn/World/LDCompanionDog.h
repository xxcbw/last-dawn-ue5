#pragma once
#include "CoreMinimal.h"
#include "GameFramework/Character.h"
#include "TimerManager.h"
#include "Combat/LDCombatTypes.h" // FLDDamageInfo（受击回调签名）
#include "Systems/LDFoodSpoilageComponent.h" // ELDFoodFreshnessBand（喂食接受度档位，判据只此一处）
#include "LDCompanionDog.generated.h"

class ULDSurvivalComponent;
class ULDDamageReceiverComponent;
class ULDDogGearComponent;
class ULDInventoryComponent;
class UStaticMeshComponent;
class UMaterialInstanceDynamic;
class USkeletalMesh;
class UAnimSequence;

// ============================================================================
// 伙伴犬（2027-01-01 新增）：营地受伤的犬，喂食一次收服为伙伴。
//
// 定位与口径（与野生动物 LDWildlifeAnimal 同范式）：
// - ACharacter + 自带低频定时器决策，不挂 AIController、不依赖
//   NavMesh（野外流式地块未必烘导航）；移动靠 CharacterMovement
//   积分 + 步进覆写水平速度，卡住靠跟随距离传送兜底（见下）。
// - 手机架构：行为决策 4Hz（0.25s 步进，带 ±15% 抖动）；待命/
//   未收服且玩家远距（>60m）休眠 2s 只查距离、关移动组件 Tick；
//   视觉 Tick 距离门控 30Hz（玩家 28m 外 15Hz），做单节点动画
//   槽位切换 + 程序化走动起伏兜底（无动画资产不滑行），
//   休眠/倒地/隐藏即关。助攻索敌
//   扫描只在无目标时随决策拍做一次小半径 Overlap（单只犬、
//   4Hz、半径 18m），不扫全图、不加常驻 Tick，默认均衡档不涨负载。
// - 不真死：HP 归零只倒地（防玩家挫败）。倒地期间喂食立即复起，
//   或等 AutoReviveSeconds 自动爬起（回少量血）；倒地时胶囊切
//   QueryOnly + 忽略 ECC_Pawn（不挡路、不吃子弹），但保留
//   Visibility 阻挡，玩家 Interact 相机射线仍能命中喂食。
// - 未收服态：营地预置的受伤犬（侧卧、低血量），玩家喂食 1 次
//   即收服并切跟随。关卡摆放归关卡脚本线，本类只提供状态字段。
//
// 外观：软引用 Kenney Cube Pets 狗网格（导入约定路径与野生动物
// 一致）。2027-01-01 已补入正式模型：animal-dog.fbx（634,176 B，
// CC0，来源记录见 Content/_ThirdParty/Kenney_CubePets/
// SOURCE-companion-dog.md 与 AssetManifest 第 13 节；此前本地只
// 抽了野生动物五物种、误以为包内无狗，整包其实有）。跑
// import_cc0_assets.py 导入后自动生效；资产未导入/加载失败回退
// 黄褐毛色占位盒（身+头两盒，非白膜、非僵尸色）。蓝图子类自带
// 骨骼网格时以蓝图为准、不被软引用覆盖。Cube Pets 原色鲜艳，
// 装网格时经 LDAnimalWastelandTint（LDWildlifeAnimal.h 共用
// helper）压饱和+灰黄罩色，生效条件见该 helper 三条路径注释。
// 动画与野生动物同范式：
// 单节点尝试 idle/walk/run（FBX 内含同名动画，导入后资产名待
// 编辑器核对，约定候选见 cpp ResolveAnimSequence）+ 程序化兜底，
// 真动画在播时程序化淡出、Mesh Tick 只在有动画时开。
//
// 交互接线（已集成：主角 Interact 射线+近距兜底两路均已接）：
// - 射线命中 ALDCompanionDog 时调 Dog->Interact(this) 即可：
//   未收服/倒地 -> 喂食（收服/复起）；已收服且饥饿或受伤且有
//   食物 -> 喂食；其余情况 -> 跟随/待命切换。距离校验在本类内
//   （InteractRange 350，与主角/NPC 同口径），集成方不用重复判。
// - 喂食扣物品走交互者身上的背包，优先扣便宜的：生肉
//   RawMeat > 生鱼 RawFish > 食料 Food > 烤鱼 CookedFish >
//   烤食 CookedFood（烤的留给玩家自己吃，见 cpp 食物表）。
//   无背包组件/无食物返回 false。
// - 腐败下游（Docs/FoodSpoilage.md 第 9 条）：档位只认腐败
//   组件 GetSlotBand。选食按「食物优先序 × 档位」逐格挑：
//   同种先新鲜/不腐、次不新鲜，腐败档一律不喂——只有腐败
//   食物时犬拒食（不扣物、不收服、不复起，OnDogMessage 分
//   因提示换新鲜食物/腐败肉可作陷阱诱饵）；不新鲜档照吃但
//   饥饿/回血 ×StaleFoodRestoreMultiplier（默认 0.5）且提示
//   分因；新鲜/不腐原口径。本类无好感度字段，不假装掉好感
//   （拒食即接受度口径；日后加好感系统再接）。扣物走
//   TakeOneFromSlot 精准扣选中的那格（RemoveItem 从后扣会
//   扣到腐败堆，与选食档位对不上，故不用）。
// - HUD 提示文案用 GetInteractPrompt()；结果反馈 OnDogMessage
//   （喂食/收服/切换/无食物等中文短句）已由主角转 HUD Toast，
//   OnAdopted 已绑主角（暂无成就/任务入口，处理函数留注释），
//   本类不直接碰 HUD。
// - 战斗助攻双通道：①本类自带——决策拍扫描玩家身边正在追击/
//   攻击的感染者（感染者普攻直扣生存组件、不经受击组件，绑
//   玩家 OnDamaged 抓不到普攻，故以扫描为主；经受击组件的
//   伤害本类也绑了玩家 OnDamaged 补抓攻击者）；②集成方通道——
//   玩家武器命中感染者时可调 NotifyPlayerAttackedTarget(Target)
//   让犬优先助攻玩家正在打的目标（6 秒内不被扫描覆盖）。
//   不调②也能玩，只是犬只打「打玩家的」不打「玩家打的」。
//
// 存档接线（已集成，存档升 v13）：
// - FLDWorldSaveData.CompanionDog（FLDCompanionDogSaveData）；
// - 收集：ULDSaveSubsystem 捕获世界状态处 GetAllActorsOfClass
//   找 ALDCompanionDog（全图只放一只，多于一只只捕获第一只
//   并警告），调 ExportState() 落盘；
// - 恢复：仅当读入存档版本 >=13（迁移前版本号）才对关卡预置
//   犬调 ImportState()；旧档整段跳过，绝不把已收服犬重置为
//   未收服（新开局犬本就是营地受伤预置态，与旧档语义一致）。
// ============================================================================

// 跟随模式（玩家可切换；存档落盘，勿改既有枚举值顺序）
UENUM(BlueprintType)
enum class ELDCompanionDogMode : uint8
{
	Follow UMETA(DisplayName = "跟随"),
	Stay   UMETA(DisplayName = "待命")
};

// 犬状态机（低频决策驱动）。未收服/倒地是独立状态，不与模式混：
// 模式只在已收服且未倒地时生效（跟随/待命），助攻是跟随/待命
// 下的战斗子行为（有目标时追咬，目标消失自动回模式行为）。
UENUM(BlueprintType)
enum class ELDCompanionDogState : uint8
{
	Unadopted UMETA(DisplayName = "未收服(受伤)"),
	Follow    UMETA(DisplayName = "跟随"),
	Stay      UMETA(DisplayName = "待命"),
	Assist    UMETA(DisplayName = "战斗助攻"),
	Downed    UMETA(DisplayName = "倒地")
};

// 存档数据（纯数据，无 UObject 引用；接线说明见类注释）
USTRUCT(BlueprintType)
struct LASTDAWN_API FLDCompanionDogSaveData
{
	GENERATED_BODY()
	// 是否已收服（false = 仍是营地受伤犬，读档后保持未收服）
	UPROPERTY() bool bHasCompanion = false;
	UPROPERTY() float Health = 0.f;   // <=0 且 bHasCompanion 时按倒地恢复
	UPROPERTY() float Hunger = 25.f;  // 0~100
	UPROPERTY() ELDCompanionDogMode Mode = ELDCompanionDogMode::Follow;
	UPROPERTY() bool bDowned = false;
	// 犬位置（待命模式读档回原地守着；跟随模式只作参考，
	// 距玩家 >40m 时跟随逻辑会自动传送到玩家身后，不会丢）
	UPROPERTY() FVector Location = FVector::ZeroVector;
};

// 状态变化广播：蓝图/HUD 接动画、音效、状态图标（低频触发）
DECLARE_DYNAMIC_MULTICAST_DELEGATE_TwoParams(FOnLDCompanionDogStateChanged,
	ELDCompanionDogState, OldState, ELDCompanionDogState, NewState);
// 收服广播（成就/任务/Toast 集成方绑；本类不直接碰成就系统）
DECLARE_DYNAMIC_MULTICAST_DELEGATE_OneParam(FOnLDCompanionDogAdopted,
	ALDCompanionDog*, Dog);
// 喂食成功广播：扣掉的食物 ItemId（UI 反馈/统计用）
DECLARE_DYNAMIC_MULTICAST_DELEGATE_TwoParams(FOnLDCompanionDogFed,
	ALDCompanionDog*, Dog, FName, FoodItemId);
// 中文短句反馈（「喂了生肉，它跟上来了」等），集成方转 Toast
DECLARE_DYNAMIC_MULTICAST_DELEGATE_OneParam(FOnLDCompanionDogMessage, FText, Message);

UCLASS(Blueprintable)
class LASTDAWN_API ALDCompanionDog : public ACharacter
{
	GENERATED_BODY()
public:
	ALDCompanionDog();
	virtual void BeginPlay() override;
	virtual void EndPlay(const EEndPlayReason::Type EndPlayReason) override;
	// 视觉专用 Tick（距离门控 30/15Hz，见类注释）：只做程序化
	// 走动起伏，不做行为决策（那是 4Hz 定时器）
	virtual void Tick(float DeltaSeconds) override;

	// 血量载体（Tick 关、衰减清零，只认 OnDeath -> 倒地不真死）
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "CompanionDog")
	ULDSurvivalComponent* Survival;
	// 受击结算（构造自带，蓝图不要再手动加第二个；LootTable 空，
	// 犬不掉落）
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "CompanionDog")
	ULDDamageReceiverComponent* DamageReceiver;
	// 犬装备三槽（项圈/鞍袋/背心，2027-01-01 集成批，
	// Systems/LDDogGearComponent.h、Docs/DogGear.md）：构造
	// 自带，蓝图不要再手动加第二个。警戒半径乘项圈倍率、
	// 背心减伤接犬受击两路、鞍袋储物走背包面板；存档 v29
	// WorldData.CompanionDogGear 落盘。
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "CompanionDog")
	ULDDogGearComponent* Gear;
	// 占位盒身/头（无正式网格时毛色兜底，无碰撞不投阴影）
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "CompanionDog")
	UStaticMeshComponent* PlaceholderBody;
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "CompanionDog")
	UStaticMeshComponent* PlaceholderHead;

	// —— 数值（骨架值，待真机手玩调；距离 cm、速度 cm/s）——
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "CompanionDog", meta = (ClampMin = "1.0"))
	float MaxHealth = 120.f; // 比感染者 80 耐打，不容易倒地
	// 未收服受伤血量比例（营地预置态）
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "CompanionDog", meta = (ClampMin = "0.05", ClampMax = "1.0"))
	float UnadoptedHealthFraction = 0.35f;
	// 饥饿 0~100：衰减约 100 点/50 分钟；低于 AssistHungerThreshold
	// 不助攻（只跟随），喂食恢复并回血
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "CompanionDog", meta = (ClampMin = "0.0"))
	float HungerDecayPerSec = 0.033f;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "CompanionDog", meta = (ClampMin = "0.0", ClampMax = "100.0"))
	float AssistHungerThreshold = 20.f;
	// 倒地自动复起等待（秒）与复起血量比例；喂食可立即复起
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "CompanionDog", meta = (ClampMin = "5.0"))
	float AutoReviveSeconds = 90.f;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "CompanionDog", meta = (ClampMin = "0.05", ClampMax = "1.0"))
	float ReviveHealthFraction = 0.35f;
	// 不新鲜食物喂食恢复倍率（饥饿+回血同乘；腐败档拒食
	// 不扣物，见类注释。骨架值，待真机手玩调）
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "CompanionDog|Interact", meta = (ClampMin = "0.0", ClampMax = "1.0"))
	float StaleFoodRestoreMultiplier = 0.5f;

	// —— 跟随 ——
	// 保持距离带 3~5m：近于 FollowStopDistance 停步，远于
	// FollowStartDistance 追赶（迟滞防原地抖动）
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "CompanionDog|Follow", meta = (ClampMin = "0.0"))
	float FollowStopDistance = 300.f;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "CompanionDog|Follow", meta = (ClampMin = "0.0"))
	float FollowStartDistance = 500.f;
	// 追赶速度：近距小跑、远距全速（须快于玩家疾跑才跟得上）
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "CompanionDog|Follow", meta = (ClampMin = "0.0"))
	float FollowWalkSpeed = 340.f;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "CompanionDog|Follow", meta = (ClampMin = "0.0"))
	float FollowRunSpeed = 720.f;
	// 太远传送防丢（>40m 传到玩家身后，带地面吸附）
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "CompanionDog|Follow", meta = (ClampMin = "1000.0"))
	float TeleportDistance = 4000.f;

	// —— 战斗助攻（小额伤害+减速，冷却防无敌）——
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "CompanionDog|Combat", meta = (ClampMin = "0.0"))
	float BiteDamage = 9.f;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "CompanionDog|Combat", meta = (ClampMin = "0.0"))
	float BiteRange = 200.f;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "CompanionDog|Combat", meta = (ClampMin = "0.1"))
	float BiteCooldown = 1.6f;
	// 扑咬减速：目标移速乘数与持续（与尖刺陷阱同口径改
	// MaxWalkSpeed、到期只恢复自己设下的值，不覆盖外部改速）
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "CompanionDog|Combat", meta = (ClampMin = "0.05", ClampMax = "1.0"))
	float BiteSlowMultiplier = 0.65f;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "CompanionDog|Combat", meta = (ClampMin = "0.1"))
	float BiteSlowSeconds = 2.5f;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "CompanionDog|Combat", meta = (ClampMin = "0.0"))
	float AssistChaseSpeed = 680.f;
	// 索敌扫描半径（以玩家为圆心）与放弃距离（目标离玩家太远收手）
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "CompanionDog|Combat", meta = (ClampMin = "0.0"))
	float AssistScanRadius = 1800.f;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "CompanionDog|Combat", meta = (ClampMin = "0.0"))
	float AssistLeashDistance = 3200.f;
	// 待命守卫半径：待命时只咬进到待命点此距离内的感染者，
	// 咬完回待命点，不追出营地
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "CompanionDog|Combat", meta = (ClampMin = "0.0"))
	float StayGuardRadius = 800.f;

	// 交互距离（与主角 InteractRange 350、NPC/地块同口径）
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "CompanionDog|Interact", meta = (ClampMin = "0.0"))
	float InteractRange = 350.f;
	// 正式骨骼网格软引用（Kenney Cube Pets animal_dog，见类注释）
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "CompanionDog|Visual")
	TSoftObjectPtr<USkeletalMesh> DogMesh;
	// 单节点动画总开关：按约定路径尝试加载 idle/walk/run
	// AnimSequence（资产名待编辑器核对，加载不到静默回退
	// 程序化，不假装资产已存在）。蓝图自带 AnimBP 时不接管。
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "CompanionDog|Visual")
	bool bEnableSingleNodeAnim = true;
	// 网格归一化目标身高 cm（包围盒 Z 缩放贴地）
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "CompanionDog|Visual", meta = (ClampMin = "10.0"))
	float MeshTargetHeight = 70.f;
	// 占位盒毛色（黄褐，与感染者灰绿腐败色明显区分）
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "CompanionDog|Visual")
	FLinearColor PlaceholderColor = FLinearColor(0.58f, 0.42f, 0.24f);
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "CompanionDog|Visual")
	bool bEnableProceduralMotion = true;

	UPROPERTY(BlueprintAssignable, Category = "CompanionDog") FOnLDCompanionDogStateChanged OnStateChanged;
	UPROPERTY(BlueprintAssignable, Category = "CompanionDog") FOnLDCompanionDogAdopted OnAdopted;
	UPROPERTY(BlueprintAssignable, Category = "CompanionDog") FOnLDCompanionDogFed OnFed;
	UPROPERTY(BlueprintAssignable, Category = "CompanionDog") FOnLDCompanionDogMessage OnDogMessage;

	// —— 交互入口（集成方接线见类注释）——
	// 统一交互：未收服/倒地喂食；已收服饥饿/受伤且有食物喂食；
	// 其余切换跟随/待命。返回是否产生了动作。
	UFUNCTION(BlueprintCallable, Category = "CompanionDog|Interact")
	bool Interact(AActor* Interactor);
	// 显式喂食（HUD 按钮/集成方直调）：按优先序扣 1 件食物，
	// 恢复饥饿+回血；未收服时喂食即收服，倒地时喂食即复起。
	UFUNCTION(BlueprintCallable, Category = "CompanionDog|Interact")
	bool Feed(AActor* Interactor);
	// 跟随/待命切换（未收服/倒地时无效返回 false）
	UFUNCTION(BlueprintCallable, Category = "CompanionDog|Interact")
	bool ToggleFollowMode();
	UFUNCTION(BlueprintCallable, Category = "CompanionDog|Interact")
	void SetFollowMode(ELDCompanionDogMode NewMode);
	// 交互提示文案（HUD 准星/按钮旁显示，随状态变化）
	UFUNCTION(BlueprintPure, Category = "CompanionDog|Interact")
	FText GetInteractPrompt() const;

	// 玩家正在攻击的目标（集成方武器命中时调，见类注释通道②）
	UFUNCTION(BlueprintCallable, Category = "CompanionDog|Combat")
	void NotifyPlayerAttackedTarget(AActor* Target);
	// 攻击玩家的感染者（集成方若有统一受击事件可调；本类扫描
	// 与玩家 OnDamaged 绑定已覆盖，不调也行）
	UFUNCTION(BlueprintCallable, Category = "CompanionDog|Combat")
	void NotifyPlayerDamagedBy(AActor* Attacker);

	// 快速旅行随传（ALDFastTravelSign 传送玩家成功后调用，
	// Player 为已落地的玩家）：已收服且跟随模式才随传，落到
	// 玩家落点旁的安全候选位（右/左/右后/左后/正后逐个探地
	// +胶囊重叠清障，口径同摩托车下车落点候选；全卡用首选
	// 兜底，落地后跟随步进会自行走开）。待命模式不传（守
	// 营地是玩家明确指令）；倒地不传（快速旅行是沿路赶路，
	// 倒地犬走不了这段路——留在原地等喂食/自动复起，复起
	// 后跟随的 >40m 传送兜底会自己追上来，不会丢）；未收服
	// 不传。助攻中随传会清助攻目标回跟随（不恋战旧区）。
	// 返回是否真的随传了。无 Tick 新增，一次性事件调用。
	UFUNCTION(BlueprintCallable, Category = "CompanionDog")
	bool TeleportForFastTravel(AActor* Player);

	UFUNCTION(BlueprintPure, Category = "CompanionDog")
	ELDCompanionDogState GetState() const { return State; }
	UFUNCTION(BlueprintPure, Category = "CompanionDog")
	ELDCompanionDogMode GetMode() const { return Mode; }
	UFUNCTION(BlueprintPure, Category = "CompanionDog")
	bool IsAdopted() const { return bAdopted; }
	UFUNCTION(BlueprintPure, Category = "CompanionDog")
	bool IsDowned() const { return State == ELDCompanionDogState::Downed; }
	UFUNCTION(BlueprintPure, Category = "CompanionDog")
	float GetHunger() const { return Hunger; }
	UFUNCTION(BlueprintPure, Category = "CompanionDog")
	float GetHunger01() const { return FMath::Clamp(Hunger / 100.f, 0.f, 1.f); }
	UFUNCTION(BlueprintPure, Category = "CompanionDog")
	bool IsTooHungryToAssist() const { return Hunger < AssistHungerThreshold; }

	// —— 存档（v13 接线见类注释）——
	FLDCompanionDogSaveData ExportState() const;
	void ImportState(const FLDCompanionDogSaveData& Data);

	// 蓝图事件：收服/倒地/复起播动画音效（可选接）
	UFUNCTION(BlueprintImplementableEvent, Category = "CompanionDog") void ReceiveAdopted();
	UFUNCTION(BlueprintImplementableEvent, Category = "CompanionDog") void ReceiveDowned();
	UFUNCTION(BlueprintImplementableEvent, Category = "CompanionDog") void ReceiveRevived();

protected:
	UFUNCTION() void HandleSurvivalDeath(); // HP 归零 -> 倒地（不真死）
	UFUNCTION() void HandleDamaged(float FinalDamage, const FLDDamageInfo& Info);
	// 玩家经受击组件挨打时抓攻击者（普攻直扣抓不到，靠扫描补）
	UFUNCTION() void HandlePlayerDamaged(float FinalDamage, const FLDDamageInfo& Info);

private:
	ELDCompanionDogState State = ELDCompanionDogState::Unadopted;
	ELDCompanionDogMode Mode = ELDCompanionDogMode::Follow;
	bool bAdopted = false;
	float Hunger = 25.f; // 未收服受伤犬初始偏饿，喂食收服后回升
	bool bDormant = false;
	bool bDeathBound = false;
	FVector StayLocation = FVector::ZeroVector;
	TWeakObjectPtr<AActor> CachedPlayer;
	TWeakObjectPtr<ULDDamageReceiverComponent> BoundPlayerReceiver;
	TWeakObjectPtr<AActor> AssistTarget;
	float AssistTargetPriorityUntil = 0.f; // 玩家指定目标的优先窗口
	float LastBiteAt = -100.f;
	float SteeringPauseUntil = 0.f; // 击退/扑咬后摇期间不覆写速度
	float DownedSince = 0.f;
	float LastStepAt = 0.f;
	float LastStepInterval = 0.25f;
	float LastTeleportAt = -100.f;
	float LastEarlyWarningAt = -100.f; // 项圈提前示警节流（30s）

	// 扑咬减速记账（与尖刺陷阱同口径：只恢复自己设下的值）
	TWeakObjectPtr<AActor> SlowedTarget;
	float SlowBaseSpeed = 0.f;
	float SlowAppliedSpeed = 0.f;
	float SlowUntil = 0.f;

	FTimerHandle StepTimer;
	UPROPERTY() UMaterialInstanceDynamic* PlaceholderMaterial = nullptr;
	// 本类按软引用装上的网格路径（空 = 没装/蓝图自带，不覆盖）
	FSoftObjectPath AppliedMeshPath;
	// 末世罩色 MID 缓存（每材质槽一个，只建一次；见
	// LDWildlifeAnimal.h 的 LDAnimalWastelandTint 注释）
	UPROPERTY() TArray<UMaterialInstanceDynamic*> MeshTintMaterials;
	void ApplyMeshWastelandTint(bool bMeshChanged);
	// 视觉基准变换（程序化偏移/侧卧姿态的原点）
	FVector MeshBaseLocation = FVector::ZeroVector;
	FRotator MeshBaseRotation = FRotator(0.f, -90.f, 0.f);
	FVector BodyBaseLocation = FVector::ZeroVector;
	FVector HeadBaseLocation = FVector::ZeroVector;
	// —— 走动动画：单节点尝试 + 程序化兜底（与野生动物同范式）——
	enum class EDogAnimSlot : uint8 { None, Idle, Walk, Run };
	EDogAnimSlot CurrentAnimSlot = EDogAnimSlot::None;
	// 已解析序列缓存（下标 Idle/Walk/Run，空=该状态无资产）；
	// UPROPERTY 保活，换网格时整表失效。bAnimResolveTried 是
	// 负缓存：约定路径载不到只试一次，不在 Tick 里反复加载。
	UPROPERTY() TArray<UAnimSequence*> CachedAnims;
	bool bAnimResolveTried[3] = { false, false, false };
	bool bSingleNodeAnimActive = false; // 本类单节点动画在播
	bool bExternalAnimBP = false;       // 蓝图 AnimBP 在驱动，不接管
	float LastAnimPlayRate = 1.f;
	// 程序化状态
	float SmoothedSpeed = 0.f;
	float MovePhase = 0.f;
	float ProceduralWeight = 0.f;
	float BreathingPhaseOffset = 0.f;
	bool bProceduralPoseApplied = false;

	void StepBehavior();
	void ScheduleNextStep(float Interval);
	void SetState(ELDCompanionDogState NewState);
	// 回到模式行为（跟随/待命；未收服/倒地不调）
	void EnterModeState();
	void StopMoving();
	void SteerToward(const FVector& Direction, float Speed, float DeltaSeconds);
	void FaceToward(const FVector& WorldPoint, float DeltaSeconds, float TurnInterpSpeed);
	AActor* ResolvePlayer();
	float NowSeconds() const;

	// 助攻：目标校验/索敌扫描/追咬一步
	bool IsValidAssistTarget(AActor* Target, const AActor* Player) const;
	void ScanForAssistTarget(AActor* Player);
	void SetAssistTarget(AActor* Target, bool bPlayerDesignated);
	void StepAssist(float DeltaSeconds, AActor* Player);
	void BiteTarget(AActor* Target);
	void ApplyBiteSlow(AActor* Target);
	void RestoreBiteSlow();
	void CheckSlowExpiry();

	// 倒地/复起/收服
	void EnterDowned(bool bAnnounce = true); // 读档恢复传 false，不弹提示不标脏
	void Revive(float HealthFraction, bool bFed);
	void Adopt();
	// 喂食内部：从交互者背包按「食物优先序 × 档位」挑 1 件
	// 精准扣格，成功输出食物 Id/档位与恢复量（不新鲜已乘
	// 倍率）；无背包/无食物/只有腐败食物返回 false 且不扣
	// 任何东西，后者 OutOnlySpoiledFood=true 供分因提示
	bool ConsumeFoodFrom(AActor* Interactor, FName& OutFoodId,
		ELDFoodFreshnessBand& OutBand, bool& OutOnlySpoiledFood,
		float& OutHungerRestore, float& OutHeal);
	ULDInventoryComponent* FindInventory(AActor* Interactor) const;
	bool HasAnyFood(AActor* Interactor) const;

	// 外观：软引用装网格（包围盒归一化贴地）/占位盒/姿态/视觉门控
	void ApplyDogMesh();
	// 按约定路径解析某槽位 AnimSequence（候选路径与骨骼校验
	// 见 cpp）；载不到返回空并负缓存，调用方走程序化兜底
	UAnimSequence* ResolveAnimSequence(EDogAnimSlot Slot);
	// 切到目标槽位：有序列则单节点循环播+开 Mesh Tick；
	// 无序列则停单节点+关 Mesh Tick，程序化权重自动接管
	void ApplyAnimSlot(EDogAnimSlot Slot);
	void StopSingleNodeAnim();
	void InvalidateAnimCache();
	void RefreshPlaceholderVisual(bool bApplyMaterial);
	void ApplyPose(); // 站立 vs 侧卧（未收服/倒地）
	void RefreshVisualGate();
	void ResetProceduralPose();
	void UpdateVisualMotion(float DeltaSeconds);
	// 跟随传送到玩家身后（地面吸附射线，失败用玩家高度）
	void TeleportBehindPlayer(AActor* Player);
	void BindPlayerReceiver(AActor* Player);
};

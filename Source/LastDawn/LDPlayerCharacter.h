#pragma once
#include "CoreMinimal.h"
#include "GameFramework/Character.h"
#include "Systems/LDEquipmentComponent.h" // ELDArmorSlot（护甲表现/损坏委托参数）
#include "Systems/LDInfectionComponent.h" // ELDInfectionStage（感染成就转发参数）
#include "Systems/LDSkillComponent.h" // ELDSkillType（技能升级 Toast 参数）
#include "Systems/LDTraderReputationComponent.h" // ELDTraderReputationTier（游商声望升档 Toast 参数）
#include "TimerManager.h" // FTimerHandle（攀爬期定时器）
#include "World/LDWaterVolume.h" // ELDWadingDepth（涉水音效/坠落减伤）
#include "World/LDCandleStand.h" // ELDCandleExtinguishReason（烛台点燃变化委托参数，v40）
#include "Combat/LDCombatTypes.h" // FLDDamageInfo（受击脱离 UFUNCTION 参数，thunk 需完整类型）
#include "World/LDCropPlot.h" // FLDCropHarvestResult（收获回调 UFUNCTION 以值传参）
#include "World/LDLivestockPen.h" // FLDLivestockHarvestResult（同上）
#include "World/LDFishingSpot.h" // FLDFishingCatchResult（同上）
#include "LDPlayerCharacter.generated.h"

class USpringArmComponent;
class UCameraComponent;
class USpotLightComponent;
class UStaticMeshComponent;
class UMaterialInterface;
class UMaterialInstanceDynamic;
class ULDSurvivalComponent;
class ULDCombatComponent;
class ULDDamageReceiverComponent;
class ULDInventoryComponent;
class ULDCraftingComponent;
class ULDBuildingComponent;
class ULDQuestComponent;
class ULDStoryComponent;
class ULDCampPopulationComponent;
class ULDEquipmentComponent;
class ULDInfectionComponent;
class ULDAchievementComponent;
class ULDMealBuffComponent;
class ULDWeaponModComponent;
class ULDCampProsperityComponent;
class ULDTraderReputationComponent;
class ULDSkillComponent;
class ULDCodexComponent;
class ULDStealthComponent;
class ULDLightAttractionComponent;
class ULDAnimalCaptureComponent;
class ULDBuildingDemolishComponent;
class ULDWoundComponent;
class ULDFoodSpoilageComponent;
class ULDWetnessComponent;
class ULDAcidRainComponent;
class ULDColdSnapComponent;
class ULDSeasonComponent;
class ULDAmmoCoatingComponent;
class ULDWeatherForecastComponent;
class ULDWindFieldComponent;
class ULDMapExplorationComponent;
class ALDInfectedCharacter;
class ALDFastTravelSign;
class ALDGenerator;
class ALDElectricFence;
class ALDSearchlight;
class ALDStorageChest;
class ALDRootCellar;
class ALDWeatherStation;
class ALDRadioTower;
class ALDSolarPanel;
class ALDBatteryBank;
class ALDWanderingTrader;
class ALDCompanionDog;
class ALDBedroll;
class ALDCropPlot;
class ALDLivestockPen;
struct FLDLivestockHarvestResult;
struct FLDCropHarvestResult;
class ALDFishingSpot;
struct FLDFishingCatchResult;
class ALDRainCollector;
class ALDScavengePoint;
class ALDLootRefreshPoint;
class ALDAirdropEvent;
class ALDDistressSignal;
class ALDHordeMigrationManager;
class ALDWaterPurifier;
class ALDFermentBarrel;
class ALDDryingRack;
class ALDLoom;
class ALDFishTrap;
class ALDSaltPan;
class ALDWaterTank;
class ALDCheesePress;
class ALDGlassworks;
class ALDScarecrow;
class ALDMill;
class ALDOilPress;
class ALDPottery;
class ALDClayPot;
class ALDSilkwormRack;
class ALDDyeVat;
class ALDStill;
class ULDSeedPickerWidget;
class ULDCandleFuelWidget;
class ALDCompostBin;
class ALDIrrigation;
class ALDBeehive;
class ALDCandleStand;
class ALDTanningRack;
class ALDWindTurbine;
class ALDKiln;
class ALDSmokehouse;
class ALDMotorcycle;
class ALDGatherable;
class ALDClimbable;
class ALDZipline;
struct FLDDamageInfo;
class ALDLootDrop;
class ALDObjectPool;
class ALDWaterVolume;
class UInputAction;
class UInputMappingContext;
struct FInputActionValue;

// 攀爬状态变化（上梯/脱离/候选登记变化时广播）：HUD 攀爬钮
// 绑它刷标签/高亮，另借既有 10Hz 脏轮询对账兜底。
DECLARE_DYNAMIC_MULTICAST_DELEGATE_TwoParams(FOnLDClimbStateChanged,
	bool, bClimbing, bool, bCanClimb);

// 滑索状态变化（上索/下索/候选登记变化时广播）：HUD 可绑它
// 刷交互提示，口径同攀爬状态委托。
DECLARE_DYNAMIC_MULTICAST_DELEGATE_TwoParams(FOnLDZiplineStateChanged,
	bool, bZiplining, bool, bCanZipline);

// 键鼠/手柄疾跑键（IA_Sprint，LeftShift/左摇杆按下）按住状态
// 变化：开镜屏息的外部注入通道，ULDScopeWidget 在 BindToPlayer
// 时绑它，镜内按住 Shift = 屏息（与触屏开镜期疾跑钮同口径，
// 触屏路径不变）。只广播键的物理按住/松开，不含疾跑是否生效
// （蹲伏/攀爬中 StartSprint 不疾跑，但蹲伏开镜仍可屏息）。
DECLARE_DYNAMIC_MULTICAST_DELEGATE_OneParam(FOnLDSprintKeyHeldChanged,
	bool, bHeld);

// 主角：正常人类形象（与感染者明显区分，不得像僵尸/双模型重叠）。
// 移动/跳跃/疾跑/手电 + 简易背包（资源计数）+ 建造放置入口。
UCLASS()
class LASTDAWN_API ALDPlayerCharacter : public ACharacter
{
	GENERATED_BODY()
public:
	ALDPlayerCharacter();
	virtual void BeginPlay() override;
	virtual void Tick(float DeltaSeconds) override;
	virtual void SetupPlayerInputComponent(UInputComponent* PlayerInputComponent) override;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category="Camera") USpringArmComponent* CameraBoom;
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category="Camera") UCameraComponent* FollowCamera;
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category="Gear") USpotLightComponent* Flashlight;
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category="Survival") ULDSurvivalComponent* Survival;
	// 集成接线（2026-12-31）：四线组件全部挂到主角，蓝图里可直接调
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category="Combat") ULDCombatComponent* Combat;
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category="Combat") ULDDamageReceiverComponent* DamageReceiver;
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category="Systems") ULDInventoryComponent* InventoryComp;
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category="Systems") ULDCraftingComponent* Crafting;
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category="Systems") ULDBuildingComponent* Building;
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category="Systems") ULDQuestComponent* Quest;
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category="Systems") ULDStoryComponent* Story;
	// 营地人口登记簿（只放这一个，与 Story 同体，见
	// Systems/LDCampPopulationComponent.h 注释）：NPC 蓝图挂
	// ULDCampNpcComponent 填 NpcId 后自动向它注册，封口后写
	// Story 的 camp_population。无 Tick、事件驱动；BeginPlay 只
	// 自我登记为 ActiveRegistry 并绑存档完成事件，不读 Story，
	// 与 Story/Quest 等现有组件无 BeginPlay 顺序依赖（NPC 侧有
	// 0.5s 重试等登记簿，FindStory 也是用到时才找同体 Story）。
	// 死亡重生是同 Pawn 传送回营地（LDGameMode::RespawnAtCamp），
	// Pawn 不销毁，登记簿与已注册 NPC 不会因重生丢失。
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category="Systems") ULDCampPopulationComponent* CampPopulation;
	// 护甲装备（2026-12-31）：头/身/腿三槽，减伤由 DamageReceiver
	// 结算时调 MitigateDamage；无 Tick、事件驱动。
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category="Systems") ULDEquipmentComponent* Equipment;
	// 感染值（仅玩家）：感染者命中/生食/浑水/毒雾累积，篝火休整与药剂降低
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category="Systems") ULDInfectionComponent* Infection;
	// 成就（仅玩家）：16 个成就纯事件驱动、无 Tick；各系统在既有
	// Quest Notify/委托回调旁并列 Notify 本组件，解锁经 HUD 绑
	// OnAchievementUnlocked 走既有 Toast（Normal 风格，不弹窗）。
	// 存档 v12 AchievementData 落盘（见 ULDSaveSubsystem）。
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category="Systems") ULDAchievementComponent* Achievement;
	// 篝火餐食增益（仅玩家）：草药茶暖胃/炖肉饱腹/鱼汤振奋，
	// 无 Tick、增益生效时才跑 1Hz 定时器，不进存档
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category="Systems") ULDMealBuffComponent* MealBuff;
	// 武器配件改装（v17 集成）：四槽方案按 WeaponId 存，无 Tick；
	// 武器侧缓存修正、OnModsChanged 刷新（见 ALDWeaponBase）。
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category="Systems") ULDWeaponModComponent* WeaponMods;
	// 营地繁荣度（v17 集成）：评分/等级/增益查询，无 Tick；
	// 升级 Toast+一次性奖励在 BeginPlay 绑 OnProsperityLevelUp。
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category="Systems") ULDCampProsperityComponent* CampProsperity;
	// 游商声望（2027-01-01 集成）：买卖/每日委托涨点、档位给
	// 买价折扣/收购加成/稀有专属货解锁（Systems/
	// LDTraderReputationComponent.h，Docs/TraderReputation.md），
	// 无 Tick 事件驱动；升档 Toast、委托涨点与黎明衰减接线在
	// BeginPlay 绑 Quest/自身委托。存档 v28 TraderReputationData
	// 落盘（见 ULDSaveSubsystem，<v28 跳过恢复不清活状态）。
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category="Systems") ULDTraderReputationComponent* TraderReputation;
	// 技能熟练度（v18）：采集/战斗/建造/钓鱼/烹饪 1~10 级，
	// 无 Tick 事件驱动；建造/烹饪/战斗经验由组件自绑同体委托，
	// 钓鱼/收获在本类既有回调并列 Notify，升级 Toast 在
	// BeginPlay 绑 OnSkillLevelUp。存档 v18 SkillData 落盘。
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category="Systems") ULDSkillComponent* Skills;
	// 图鉴/收集日志（v22 集成）：感染者/动物/物品/地点四类
	// 28 条，纯事件驱动、无 Tick；击杀/到达在既有事件点旁
	// 并列 UnlockBySource，物品统一挂背包 OnItemAdded
	// （HandleItemAddedForCodex，采集/制作/拾取/购买全覆盖），
	// 首次解锁经 HUD 绑
	// OnEntryUnlocked 走既有 Toast「图鉴解锁：{标题}」（Normal
	// 风格，不弹窗）。存档 v22 CodexData 落盘（见
	// ULDSaveSubsystem），收纳盒「图鉴」入口开 ULDCodexWidget。
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category="Systems") ULDCodexComponent* Codex;
	// 蹲伏潜行（2027-01-01）：蹲伏切换/胶囊半高/移速倍率/
	// 感知倍率全在组件（Systems/LDStealthComponent.h），
	// 无 Tick 事件驱动，不进存档（读档/死亡强制站立，
	// 见 BeginPlay 绑 OnLoadFinished 与死亡处理）。
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category="Systems") ULDStealthComponent* Stealth;
	// 夜间光源吸引（2027-01-01）：夜间开手电/站篝火旁扩大
	// 感染者感知半径，与潜行倍率连乘钳制（Systems/
	// LDLightAttractionComponent.h），无 Tick（1Hz 评估+
	// 手电开关即时刷新）、不进存档；首次暴露 Toast 经 HUD
	// 绑 OnLightAttractionMessage 转既有单槽 Toast。
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category="Systems") ULDLightAttractionComponent* LightAttraction;
	// 动物抓捕（2027-01-01）：野生鸡/山羊诱饵抓捕、携带
	// 入栏（World/LDAnimalCaptureComponent），无 Tick。
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category="Systems") ULDAnimalCaptureComponent* AnimalCapture;
	// 建筑拆除交互层（2027-01-01）：长按/两段确认/返还预览
	// （Systems/LDBuildingDemolishComponent），执行走建造组件
	// 既有 DemolishPiece，无常驻 Tick、不进存档。
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category="Systems") ULDBuildingDemolishComponent* BuildingDemolish;
	// 伤势（2027-01-01 集成批，仅玩家）：出血/骨折状态、惩罚
	// 倍率与治疗判定（Systems/LDWoundComponent.h），无 Tick、
	// 有伤势才跑低频定时器；存档 v27 WoundData 落盘（显式
	// 收集/恢复见 ULDSaveSubsystem，<v27 跳过不清活状态）。
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category="Systems") ULDWoundComponent* Wound;
	// 食物腐败（2027-01-01 集成批，仅玩家）：背包/储物箱
	// 新鲜度平行数组、低频按游戏时钟结算（Systems/
	// LDFoodSpoilageComponent.h），无 Tick；存档 v27 新鲜度
	// 数组落盘（显式收集/恢复见 ULDSaveSubsystem）。
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category="Systems") ULDFoodSpoilageComponent* FoodSpoilage;
	// 雨天湿身（2027-01-01 集成批，仅玩家）：淋雨露天逐渐
	// 湿身、湿身加速体温流失、室内/篝火旁变干，与涉水湿身
	// 统一口径（Systems/LDWetnessComponent.h），无 Tick
	// （下雨/湿身 1Hz、干爽晴天 2s 心跳）；不进存档，读档
	// 当干身、死亡组件自动清零。HUD 小字读 GetStatusHintText
	// 轮询、OnWetnessMessage 转 Toast（见 LDTouchHUDWidget）。
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category="Systems") ULDWetnessComponent* Wetness;
	// 酸雨事件（2027-01-01 集成批，仅玩家）：露天腐蚀护甲/
	// 皮肤、避雨全停、雨水变酸（Systems/LDAcidRainComponent.h，
	// Docs/AcidRain.md），无 Tick（酸雨中 1Hz、平时零负载）；
	// 不进存档。触发由天气系统调度（白天雨转酸雨小概率+
	// 预告、避开夜袭/血月夜），HUD 小字/Toast 见 TouchHUD，
	// 取水拦截见 HandleRainCollectRequested。
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category="Systems") ULDAcidRainComponent* AcidRain;
	// 寒潮事件（2027-01-01 集成批，仅玩家）：黎明掷骰低频
	// 白天事件、预告+持续约 300s、露天降温/移速轻降、避风
	// 篝火全停（Systems/LDColdSnapComponent.h，
	// Docs/ColdSnap.md），无 Tick（平时 10s 心跳、事件中
	// 1Hz）；不进存档。HUD 小字/Toast 见 TouchHUD，移速倍率
	// 在 Tick 合成处连乘，雾色/风声/酸雨反向互斥分别在
	// LDWeatherVisuals/LDGameMode/LDWeatherSystem。
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category="Systems") ULDColdSnapComponent* ColdSnap;
	// 四季系统（2027-01-01 集成批，仅玩家）：由 DayCount 纯
	// 推导的常驻底色（雾色/光色/体温基线/刷怪倍率来源，
	// Systems/LDSeasonComponent.h，Docs/SeasonSystem.md），
	// 无 Tick（10s 心跳）、不进存档不升版本；HUD 小字拼天数
	// 行+换季 Toast/电台日志、雾色底色、太阳光色温、体温
	// 中性点平移、刷怪倍率、冬季寒潮概率分别在 TouchHUD/
	// WeatherVisuals/DayNight+BloodMoon/Survival/
	// SpawnDirector/ColdSnap 接线，读档完成 RefreshSeason
	// 静默同步（见 HandleLoadFinishedForSeason）。
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category="Systems") ULDSeasonComponent* Season;
	// 地图迷雾探索（2027-01-01 新系统，仅玩家）：16m 网格
	// 12×12=144 格、走近点亮、营地预亮一圈（Systems/
	// LDMapExplorationComponent.h，Docs/MapExploration.md），
	// 无 Tick（1Hz 检查+4m 位移门）；大地图迷雾遮罩+探索率、
	// 小地图结构标记按已探索过滤、里程碑 Toast/电台日志经
	// HUD 绑委托。存档 v33 MapExplorationData 位图落盘
	//（见 ULDSaveSubsystem，<v33 跳过恢复不清当前探索）。
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category="Systems") ULDMapExplorationComponent* MapExploration;
	// 弹药/武器涂层（2027-01-01 集成批，仅玩家）：毒/燃烧/
	// 麻痹三选一按武器槽附着（Systems/LDAmmoCoatingComponent.h，
	// Docs/AmmoCoating.md），无 Tick（有涂层/减速时 1Hz），
	// 不进存档（读档/重生清零）；涂覆走背包使用涂层剂，
	// 命中钩子在战斗组件统一转发，HUD 小字见 TouchHUD。
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category="Systems") ULDAmmoCoatingComponent* AmmoCoating;
	// 天气预报电台（2027-01-01 集成批，仅玩家）：汇聚酸雨/
	// 寒潮/血月/尸潮/求救今日状态+明日风险（Systems/
	// LDWeatherForecastComponent.h，Docs/WeatherForecast.md），
	// 无 Tick（边界定时器+60s 安全网），不进存档；HUD 头条
	// 小字/黎明黄昏 Toast/电台日志见 TouchHUD。
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category="Systems") ULDWeatherForecastComponent* WeatherForecast;
	// 风场倍率（2027-01-01 集成批，仅玩家）：季节×高度×
	// 寒潮算倍率注入全图风力发电机（Systems/
	// LDWindFieldComponent.h，Docs/WindField.md），无
	// Tick（5s 一拍）、不进存档（读档后下一拍现算恢复）。
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category="Systems") ULDWindFieldComponent* WindField;
	UFUNCTION(BlueprintPure, Category="Systems") ULDWeaponModComponent* GetWeaponMods() const { return WeaponMods; }
	UFUNCTION(BlueprintPure, Category="Systems") ULDWoundComponent* GetWound() const { return Wound; }
	UFUNCTION(BlueprintPure, Category="Systems") ULDFoodSpoilageComponent* GetFoodSpoilage() const { return FoodSpoilage; }
	UFUNCTION(BlueprintPure, Category="Systems") ULDWetnessComponent* GetWetness() const { return Wetness; }
	UFUNCTION(BlueprintPure, Category="Systems") ULDAcidRainComponent* GetAcidRain() const { return AcidRain; }
	UFUNCTION(BlueprintPure, Category="Systems") ULDColdSnapComponent* GetColdSnap() const { return ColdSnap; }
	UFUNCTION(BlueprintPure, Category="Systems") ULDSeasonComponent* GetSeason() const { return Season; }
	UFUNCTION(BlueprintPure, Category="Systems") ULDMapExplorationComponent* GetMapExploration() const { return MapExploration; }
	UFUNCTION(BlueprintPure, Category="Systems") ULDAmmoCoatingComponent* GetAmmoCoating() const { return AmmoCoating; }
	UFUNCTION(BlueprintPure, Category="Systems") ULDWeatherForecastComponent* GetWeatherForecast() const { return WeatherForecast; }
	UFUNCTION(BlueprintPure, Category="Systems") ULDWindFieldComponent* GetWindField() const { return WindField; }
	UFUNCTION(BlueprintPure, Category="Systems") ULDCampProsperityComponent* GetCampProsperity() const { return CampProsperity; }
	UFUNCTION(BlueprintPure, Category="Systems") ULDTraderReputationComponent* GetTraderReputation() const { return TraderReputation; }
	UFUNCTION(BlueprintPure, Category="Systems") ULDSkillComponent* GetSkills() const { return Skills; }
	UFUNCTION(BlueprintPure, Category="Systems") ULDCodexComponent* GetCodex() const { return Codex; }
	UFUNCTION(BlueprintPure, Category="Systems") ULDStealthComponent* GetStealth() const { return Stealth; }
	UFUNCTION(BlueprintPure, Category="Systems") ULDLightAttractionComponent* GetLightAttraction() const { return LightAttraction; }
	UFUNCTION(BlueprintPure, Category="Systems") ULDAnimalCaptureComponent* GetAnimalCapture() const { return AnimalCapture; }
	UFUNCTION(BlueprintPure, Category="Systems") ULDBuildingDemolishComponent* GetBuildingDemolish() const { return BuildingDemolish; }
	// 蹲伏切换统一入口：触屏蹲伏钮/键鼠 Ctrl、C/手柄右摇杆
	// 按下都调这里。进入蹲伏清疾跑、蹲伏中疾跑输入无效；
	// 站起被头顶遮挡挡下返回 false（HUD 据此弹 Toast）。
	UFUNCTION(BlueprintCallable, Category="Move|Stealth") bool ToggleCrouch();
	UFUNCTION(BlueprintPure, Category="Move|Stealth") bool IsCrouching() const;

	// ---- 攀爬（2027-01-01，World/LDClimbable）----
	// 梯子/可攀爬墙面状态机在本类：走近触发盒登记候选
	// （NotifyClimbableProximity 事件驱动），交互钮/攀爬钮
	// 上梯，摇杆上下或 W/S 沿攀爬面升降，顶部自动翻越到
	// 平台，跳跃蹬离、受击脱离、再按攀爬钮/交互钮脱离。
	// 移动走 CharacterMovement MOVE_Flying + 仅攀爬期间的
	// 20Hz 定时器写速度/贴靠校正，无常驻 Tick 新增（主角
	// 既有 Tick 只合成步行速度、攀爬中不参与）。感染者不
	// 攀爬（AI 无接线、触发盒只认主角）。不进存档：读档/
	// 死亡强制脱离。细节见 Docs/ClimbSystem.md。
	UPROPERTY(BlueprintAssignable, Category="Move|Climb")
	FOnLDClimbStateChanged OnClimbStateChanged;
	// 疾跑键按住状态（键鼠 Shift 屏息用，见文件头委托注释）：
	// SetupPlayerInputComponent 里 IA_Sprint Started/Completed
	// 另绑一对处理器广播本委托，与 StartSprint/StopSprint 并行
	// 互不影响（Enhanced Input 同一 Action 可绑多个处理器）。
	UPROPERTY(BlueprintAssignable, Category="Input")
	FOnLDSprintKeyHeldChanged OnSprintKeyHeldChanged;
	// 攀爬钮统一入口：未攀爬且有候选则上梯，已攀爬则脱离
	// 下落。返回是否达成（无候选/被占用/骑乘/死亡返回
	// false，HUD 据此错误音+Toast，不假成功）。
	UFUNCTION(BlueprintCallable, Category="Move|Climb") bool TryToggleClimb();
	// 指定一处上梯（Interact 射线命中/攀爬物 Interact 转发）；
	// Target 为空时取最近候选。距离/占用/姿态校验在此。
	UFUNCTION(BlueprintCallable, Category="Move|Climb")
	bool TryStartClimbing(ALDClimbable* Target = nullptr);
	// 脱离攀爬（攀爬钮/交互钮/受击/死亡/读档/攀爬物卸载）：
	// 恢复步行模式与朝向口径，速度保留下落。未攀爬无动作。
	UFUNCTION(BlueprintCallable, Category="Move|Climb") void StopClimbing();
	UFUNCTION(BlueprintPure, Category="Move|Climb") bool IsClimbing() const
	{
		return ActiveClimbable.IsValid();
	}
	// 当前是否可上梯（有就近候选且未在攀爬）：HUD 攀爬钮
	// 高亮/置灰口径，无候选置灰不隐藏（同投掷钮无物口径）。
	UFUNCTION(BlueprintPure, Category="Move|Climb") bool CanClimb() const;
	// 就近候选登记（ALDClimbable 触发盒进出时调用，事件
	// 驱动；多处重叠时取最近一处，单处为常态）
	void NotifyClimbableProximity(ALDClimbable* Climbable, bool bEntered);

	// ---- 滑索（2027-01-01，World/LDZipline）----
	// 两锚点下行滑索状态机在本类：走近起点触发球登记候选
	// （NotifyZiplineProximity 事件驱动），交互钮上索，沿索
	// 初速+重力分量加速滑动，终点自动下索；跳跃键中途跳下
	// （保留动量+上抛）、交互钮再按松手下落、受击脱离。
	// 移动走 CharacterMovement MOVE_Flying + 仅滑动期间的
	// 20Hz 定时器写速度（同攀爬），无常驻 Tick 新增。滑动中
	// 武器攻击禁用（IsZiplining 守卫，口径同骑乘禁攻）。
	// 感染者不滑索。不进存档：读档/死亡强制下索。坠落结算
	// 走既有 Landed，中途脱离放宽安全高度（见
	// ZiplineDetachSafeBonusCm）。细节见 World/LDZipline.h。
	UPROPERTY(BlueprintAssignable, Category="Move|Zipline")
	FOnLDZiplineStateChanged OnZiplineStateChanged;
	// 指定一条上索（Interact 射线命中/滑索 Interact 转发）；
	// Target 为空时取最近候选。距离/占用/几何校验在此。
	UFUNCTION(BlueprintCallable, Category="Move|Zipline")
	bool TryStartZiplining(ALDZipline* Target = nullptr);
	// 下索（终点到达/交互钮松手/受击/死亡/读档/滑索卸载）：
	// 恢复步行模式与朝向口径，速度保留下落（终点到达时
	// 调用方在返回后收水平速度）。未滑行无动作。
	UFUNCTION(BlueprintCallable, Category="Move|Zipline") void StopZiplining();
	UFUNCTION(BlueprintPure, Category="Move|Zipline") bool IsZiplining() const
	{
		return ActiveZipline.IsValid();
	}
	// 当前是否可上索（有就近候选且未在滑行/攀爬）：HUD 交互
	// 提示口径，无候选不提示。
	UFUNCTION(BlueprintPure, Category="Move|Zipline") bool CanZipline() const;
	// 就近候选登记（ALDZipline 起点触发球进出时调用，事件
	// 驱动；多条重叠时取最近一条，单条为常态）
	void NotifyZiplineProximity(ALDZipline* Zipline, bool bEntered);
	// 滑索禁攻拒绝反馈：PlayUIError + Toast「滑索中无法
	// 攻击，先下索」，2.5 秒节流（同骑乘禁攻口径）。触屏
	// HUD 投掷/开镜直调路径先查 IsZiplining 再调本函数。
	UFUNCTION(BlueprintCallable, Category="Combat")
	void ShowZiplineAttackBlockedFeedback();
	// 跳跃覆写：滑索中跳跃=中途跳下（保留滑行动量+上抛）；
	// 攀爬中跳跃=蹬离攀爬面（外推+上抛），
	// 其余走 ACharacter 原生跳跃。触屏跳跃钮与键鼠空格
	// 都须走本覆写（输入绑定见 .cpp SetupPlayerInputComponent）。
	virtual void Jump() override;

	// ---- 坠落伤害 + 骨折（2027-01-01）----
	// 落地结算在 Landed 覆写里一次完成，无新增 Tick：既有
	// Tick 只在下落期间记顶点高度与峰值下落速度（两个浮点
	// 比较，均衡档零感知负载），Landed 取「顶点落差」与
	// 「落地速度等效高度 v^2/2g」较大者为有效落差，超安全
	// 高度部分线性扣血、按落差掷骨折骰。伤害经受击组件
	// （ELDDamageType::Fall）：死因单设坠落、护甲不减坠落
	// 伤、出血骰在受击结算内掷（与环境伤同概率），骨折复用
	// ULDWoundComponent::NotifyFallLanding 按高度掷（其安全
	// 高度/概率上限在伤势组件上配）。涉水落地按深浅打折
	// （查 ALDWaterVolume 共享涉水状态），攀爬中途脱离/
	// 蹬离的受控下落额外放宽安全高度（见 StopClimbing）。
	// 骑乘中移动禁用、无 Landed，不结算坠落（车与人同落
	// 悬崖的伤害未做，待摩托伤害批次一并定）。瞬时状态
	// 不进存档，读档/死亡清跟踪防传送误判。
	virtual void Landed(const FHitResult& Hit) override;
	// 安全落差（cm）：此内落地零伤（约一层楼；跳跃顶点约
	// 196cm，同层跳落恒安全）。与伤势组件 FallSafeHeightCm
	// 默认对齐，两处改一处须同步另一处。
	UPROPERTY(EditAnywhere, Category="Move|Fall", meta=(ClampMin="0"))
	float FallSafeHeightCm = 350.f;
	// 超安全高度每 cm 扣血：5m 约 13.5、8m 约 40.5、
	// 12m 约 76.5、约 14.6m 满血致死、20m 约 148 必死。
	UPROPERTY(EditAnywhere, Category="Move|Fall", meta=(ClampMin="0"))
	float FallDamagePerCmBeyondSafe = 0.09f;
	// 涉水落地减伤（乘超安全高度部分，伤害与骨折落差同折）：
	// 浅水（没脚踝到膝）水垫有限打六折，深水（近腰）打二五折。
	UPROPERTY(EditAnywhere, Category="Move|Fall", meta=(ClampMin="0", ClampMax="1"))
	float FallShallowWaterMultiplier = 0.6f;
	UPROPERTY(EditAnywhere, Category="Move|Fall", meta=(ClampMin="0", ClampMax="1"))
	float FallDeepWaterMultiplier = 0.25f;
	// 攀爬中途脱离/蹬离的受控下落安全高度放宽（cm）：
	// 抓过梯子的人落地姿势有准备，同高度比失足坠落轻。
	UPROPERTY(EditAnywhere, Category="Move|Fall", meta=(ClampMin="0"))
	float ClimbDetachSafeBonusCm = 100.f;
	// 滑索中途松手/跳下的受控下落安全高度放宽（cm，同攀爬
	// 脱离口径）：终点自动下索脚底离地约 1m 内不置位、本就
	// 安全；中途跳下按放宽后的安全高度结算，超高照常扣血
	// +骨折骰（见 StopZiplining/Landed）。
	UPROPERTY(EditAnywhere, Category="Move|Fall", meta=(ClampMin="0"))
	float ZiplineDetachSafeBonusCm = 100.f;

	// 护甲外观表现（2027-01-01）：穿上哪槽、身上就显哪槽的简易
	// 片体护甲件（引擎基础形缩放成贴合头/躯干/腿的板片，末世色调
	// 染色、非白膜；布衣套橄榄布色、皮革套（Leather 前缀判定）
	// 亮棕褐色且多帽箍/斜肩带/绑腿带、废铁套锈铁色且多一块额前
	// 板剪影区分；防辐射服 HazmatSuit 占 Body 槽，躯干件改染暗黄
	// 防护服色并叠专属件——球体头罩、深色面罩片、侧置滤毒罐、
	// 胸前密封条、背部气瓶筒，穿戴时头罩盖住头槽表现件，卸下/
	// 损坏自动卸下整套消失）。无碰撞、不投阴影、不吃贴花，默认
	// 均衡档只多几件基础形的绘制；无 Tick，绑 Equipment 的
	// OnEquipmentChanged 事件驱动显隐/染色，读档恢复同样走委托。
	// 挂载口径：骨骼资产/骨骼名未经验证，不绑骨骼插槽，全部挂
	// 根组件（胶囊）用相对偏移定位（见 .cpp 构造处坐标表），
	// 行走动画时腿甲不随腿摆动属已知粗糙点；正式骨骼网格导入后
	// 在蓝图里把这些组件改挂对应骨骼并校准偏移即可，显隐/染色
	// 逻辑不变。蓝图换了主角网格比例时也可手动调各件相对变换。
	UFUNCTION(BlueprintCallable, Category="Systems|ArmorVisual")
	void RefreshArmorVisuals();

	UPROPERTY(EditAnywhere, Category="Move") float WalkSpeed = 450.f;
	UPROPERTY(EditAnywhere, Category="Move") float SprintSpeed = 720.f;
	UPROPERTY(EditAnywhere, Category="Move") float SprintStaminaPerSec = 18.f;
	UPROPERTY(EditAnywhere, Category="Interact") float InteractRange = 350.f;
	// 涉水移速倍率注入点（ALDWaterVolume 驱动）：浅水 0.75 /
	// 深水 0.5 / 出水恢复 1.0，由水域按脚下水深分档写入；
	// Tick 的 MaxWalkSpeed 合成处与感染重度倍率、疾跑速度
	// 连乘，本类不查水域。瞬时状态不进存档。钳 0.1~1.0 防
	// 外部误写 0 把主角钉死或 >1 变加速挂。
	UFUNCTION(BlueprintCallable, Category="Move|Wading")
	void SetWadingSpeedMultiplier(float InMultiplier)
	{
		WadingSpeedMultiplier = FMath::Clamp(InMultiplier, 0.1f, 1.f);
	}
	UFUNCTION(BlueprintPure, Category="Move|Wading")
	float GetWadingSpeedMultiplier() const { return WadingSpeedMultiplier; }
	UFUNCTION(BlueprintPure, Category="Move|Wading")
	bool IsWading() const { return WadingSpeedMultiplier < 0.999f; }

	// 背包：资源名 -> 数量（木材/石头/废铁/纤维/草药/食料/净水）
	UPROPERTY(BlueprintReadOnly, Category="Inventory") TMap<FName, int32> Inventory;
	UFUNCTION(BlueprintCallable, Category="Inventory") void AddResource(FName Resource, int32 Amount);
	// 地面掉落拾取专用：只把装得下的部分入包，返回剩余数（0=全入）。
	// 与 AddResource 的区别：装不下不进溢出暂存，剩余留给掉落物留在
	// 地上，背包满拾取失败不吞掉落物（LDLootDrop::Tick 调这里）。
	UFUNCTION(BlueprintCallable, Category="Inventory") int32 TryPickupResource(FName Resource, int32 Amount);
	// ---- 背包丢弃 -> 地面掉落物 ----
	// 背包 DiscardFromSlot 成功后广播 OnItemDiscarded，BeginPlay 已绑
	// HandleItemDiscarded 自动生成，UI 调用点无需改。生成点：玩家
	// 朝向前方 DiscardDropForwardDistance 处贴地；同种近距离丢弃合并
	// 进已有掉落堆；同时存在的丢弃堆超上限淘汰最旧一堆（防刷）。
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Inventory|Discard")
	TSubclassOf<ALDLootDrop> DiscardLootDropClass; // 空则用 ALDLootDrop 本类
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Inventory|Discard", meta=(ClampMin="1"))
	int32 MaxActiveDiscardedDrops = 32;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Inventory|Discard", meta=(ClampMin="80.0", ClampMax="120.0"))
	float DiscardDropForwardDistance = 110.f;
	// 掉落物对象池（可选，关卡/蓝图可指定；为空时依次借 Combat 的池、
	// 再找关卡里的 ALDObjectPool，都没有则直接 Spawn，拾取后销毁）
	UPROPERTY(BlueprintReadWrite, Category="Inventory|Discard") ALDObjectPool* ObjectPool = nullptr;
	UFUNCTION(BlueprintCallable, Category="Inventory|Discard")
	void SpawnDiscardedDrop(FName ItemId, int32 Count);
	UFUNCTION(BlueprintCallable, Category="Inventory") bool SpendResource(FName Resource, int32 Amount);
	UFUNCTION(BlueprintPure, Category="Inventory") int32 GetResource(FName Resource) const;

	UFUNCTION(BlueprintCallable, Category="Gear") void ToggleFlashlight();
	// 手电状态进存档（FLDPlayerStateSaveData），子系统经此读写
	UFUNCTION(BlueprintPure, Category="Gear") bool IsFlashlightOn() const { return bFlashlightOn; }
	UFUNCTION(BlueprintCallable, Category="Gear") void SetFlashlightOn(bool bOn);
	// 旧 TMap 镜像与格子背包对齐（存档子系统捕获/恢复后调用；
	// 日常增删走 AddResource/SpendResource 已自动同步）
	void SyncLegacyInventoryMirror();
	// 触屏 HUD 调用同一套接口（虚拟摇杆/按钮），与键鼠共用
	UFUNCTION(BlueprintCallable, Category="Input") void TouchMove(float Forward, float Right);
	UFUNCTION(BlueprintCallable, Category="Input") void TouchLook(float Yaw, float Pitch);
	UFUNCTION(BlueprintCallable, Category="Input") void SetSprinting(bool bSprint);
	// 统一交互入口：键鼠 E / 手柄 / 触屏 HUD 交互按钮都调这里
	// （LDTouchHUDWidget 的 BtnInteract 即调 P->Interact()），
	// 所以 NPC 对话与采集共用同一入口，触屏自动覆盖、无需另接。
	// 优先级：相机射线先命中谁处理谁（NPC 在前先对话、采集物在前
	// 先采集，不隔着 NPC 误采其身后采集物）；射线没命中可交互物
	// 时再近距找身前存活 NPC（触屏瞄准不精确，对话不该要求准星
	// 压中）。细节见 .cpp Interact() 注释。
	UFUNCTION(BlueprintCallable, Category="Interact") void Interact();
	// 无线电求救接线（2027-01-01 集成批，Docs/
	// DistressSignal.md）：给关卡求救 Actor 接围困怪生成回调
	// （回调内现查 ALDSpawnDirector 公开口走池刷怪，不绕池）
	// + 绑奖励请求委托（逐项容量入包、满包留待发补领）。
	// 幂等（AddUnique/回调覆盖同口径）：BeginPlay 扫一次、
	// HUD 流式补绑扫描与 Interact 分支命中时补调，流式晚
	// 加载/换 Pawn 不漏绑。消息 Toast 与电台日志归 HUD
	// （ULDTouchHUDWidget::RefreshDistressBinding），不在此
	// 重复绑防双 Toast。
	void BindDistressSignalDelegates(ALDDistressSignal* Distress);
	// 尸潮迁徙接线（2027-01-01，Docs/HordeMigration.md）：
	// 绑消息 Toast/电台日志/清剿奖励三委托（AddUnique 幂等）。
	// 管理器 BeginPlay 自行调本函数补绑、排期/事件拍换 Pawn
	// 后再补，主角 BeginPlay 扫描关卡管理器为另一路；三路
	// 重复调不双 Toast/双发奖。
	void BindHordeMigrationDelegates(ALDHordeMigrationManager* Horde);
	// 摩托加油扣物（2027-01-01 完善批）：骑乘 HUD「加油」钮
	// 调这里。扣背包 1 桶汽油（LDItems::GasCanItemId）加
	// Motorcycle->FuelPerGasCan 点油；满油/无桶/超距/车无效
	// 一律不扣、PlayUIError + Toast 说明，不假成功；AddFuel
	// 意外返回 0 时退桶。成功 Toast 报实际加量/当前油量/
	// 余桶，背包计数经 RemoveItem 的 OnInventoryChanged
	// 事件驱动回刷快捷栏与背包格图标计数。返回是否加成。
	UFUNCTION(BlueprintCallable, Category="Interact")
	bool TryRefuelMotorcycle(ALDMotorcycle* Motorcycle);
	// 摩托维修扣物（油量条/维修批）：步行近受损车时 HUD
	// 「维修×N」钮、报废车 Interact 都调这里。造价按耐久
	// 缺口计（Motorcycle->GetRepairScrapCost，报废修满
	// RepairScrapForFullHealth 块废铁），扣背包废铁
	// （LDItems::ScrapItemId）后 Repair 回满耐久；报废车
	// 定版可修回可用。骑乘中/他人骑乘/超距/满耐久/废铁
	// 不足/已死亡一律不扣不修、PlayUIError + Toast 报
	// 原因（不足时报需/有数），不假成功、不部分修复；
	// Repair 意外返回 0 时退回废铁。成功 Toast 报耐久与
	// 消耗/余量。返回是否修成。
	UFUNCTION(BlueprintCallable, Category="Interact")
	bool TryRepairMotorcycle(ALDMotorcycle* Motorcycle);
	// 是否正骑乘摩托：附着父级是摩托且其骑手为本主角
	// （TryMount 附着座位、TryDismount 解附着，附着关系
	// 即骑乘真值，O(1) 不扫全图、无 Tick 轮询）。骑乘中
	// 攻击类动作禁用（见 Attack/TryThrowThrowableInput
	// 守卫）；HUD 触屏投掷钮直调战斗组件、瞄准状态归
	// HUD 私有，两处集成时先查本函数、拒绝反馈调
	// ShowRidingAttackBlockedFeedback（见 Docs/Motorcycle.md
	// 集成点 5）。
	UFUNCTION(BlueprintPure, Category="Combat")
	bool IsRidingMotorcycle() const;
	// 骑乘禁攻拒绝反馈：PlayUIError + Toast「骑乘中无法
	// 攻击，先下车」（Normal 不弹窗），2.5 秒节流防连点/
	// 长按连打刷屏（同攀爬顶部被挡 Toast 节流口径）。
	UFUNCTION(BlueprintCallable, Category="Combat")
	void ShowRidingAttackBlockedFeedback();
	UFUNCTION(BlueprintCallable, Category="Combat") void Attack();
	UFUNCTION(BlueprintCallable, Category="Combat") void ReleaseAttack();
	UFUNCTION(BlueprintCallable, Category="Combat") void Reload();

protected:
	// Enhanced Input（运行时建 Action/MappingContext，无需编辑器资产；触屏 HUD 不走此路）
	void EnsureInputActions();
	void EnsureMappingContext();
	void OnMoveInput(const FInputActionValue& Value);
	void OnLookInput(const FInputActionValue& Value);
	void OnLookXInput(const FInputActionValue& Value);
	void OnLookYInput(const FInputActionValue& Value);
	void UseSelectedItem();
	void ToggleCrouchInput();
	void SelectHotbar0(); void SelectHotbar1(); void SelectHotbar2(); void SelectHotbar3();
	void SelectHotbar4(); void SelectHotbar5(); void SelectHotbar6(); void SelectHotbar7();
	UPROPERTY(Transient) UInputMappingContext* InputContext = nullptr;
	UPROPERTY(Transient) UInputAction* IA_Move = nullptr;
	UPROPERTY(Transient) UInputAction* IA_Look = nullptr;
	UPROPERTY(Transient) UInputAction* IA_LookX = nullptr;
	UPROPERTY(Transient) UInputAction* IA_LookY = nullptr;
	UPROPERTY(Transient) UInputAction* IA_Jump = nullptr;
	UPROPERTY(Transient) UInputAction* IA_Sprint = nullptr;
	UPROPERTY(Transient) UInputAction* IA_Attack = nullptr;
	UPROPERTY(Transient) UInputAction* IA_Reload = nullptr;
	UPROPERTY(Transient) UInputAction* IA_Interact = nullptr;
	UPROPERTY(Transient) UInputAction* IA_Flashlight = nullptr;
	UPROPERTY(Transient) UInputAction* IA_UseItem = nullptr;
	UPROPERTY(Transient) UInputAction* IA_Crouch = nullptr;
	UPROPERTY(Transient) UInputAction* IA_LaunchFlare = nullptr;
	UPROPERTY(Transient) UInputAction* IA_ThrowMolotov = nullptr;
	UPROPERTY(Transient) UInputAction* IA_ThrowPipeBomb = nullptr;
	UPROPERTY(Transient) UInputAction* IA_ThrowNoiseDecoy = nullptr;
	UPROPERTY(Transient) UInputAction* IA_SwitchWeapon = nullptr;
	UPROPERTY(Transient) UInputAction* IA_SwitchWeaponPrev = nullptr;
	UPROPERTY(Transient) TArray<UInputAction*> IA_Hotbar;
	bool bMappingContextAdded = false;

	void MoveForward(float Value);
	void MoveRight(float Value);
	void Turn(float Value);
	void LookUp(float Value);
	void StartSprint();
	void StopSprint();
	// IA_Sprint 物理按住/松开（屏息注入，见 OnSprintKeyHeldChanged）
	void OnSprintKeyPressed();
	void OnSprintKeyReleased();
private:
	// 骑乘死亡边界：BeginPlay 绑 Survival->OnDeath，死亡
	// 当刻立即下车（瞬切相机），不等重生传送才解骑乘——
	// 否则死亡界面暂停期间人还附着在车上、ViewTarget 卡
	// 在摩托、驾驶钮残留，重生混合相机还会从车位扫到
	// 营地。GameMode::RespawnAtCamp 的下车循环保留兜底。
	UFUNCTION() void HandleSurvivalDeathForMotorcycle();
	// 血月死亡标记（v22 集成）：BeginPlay 绑 Survival->OnDeath，
	// 死亡当刻找关卡血月管理器调 NotifyPlayerDiedDuringBloodMoon
	// （当夜死过黎明不结算存活奖励）；非血月夜调用无副作用，
	// 找不到管理器（测试关卡）静默跳过。事件驱动、无 Tick。
	UFUNCTION() void HandleSurvivalDeathForBloodMoon();
	// 死亡遗物包（集成批）：BeginPlay 绑 Survival->OnDeath，
	// 死亡当刻抽空背包全部格子（+溢出暂存）在死亡点生成
	// ALDDeathCache（只保留最新 1 个、旧包合并，见
	// Docs/DeathCache.md）；空包不生成。已穿护甲/手持武器
	// 不在背包格内、不掉落。事件驱动、无 Tick。
	UFUNCTION() void HandleSurvivalDeathForDeathCache();
	// 涉水音效（集成批）：只绑一个水域实例的 OnWaterSplash
	// （涉水状态全局共享，全绑收重复广播）；入水/移动拍同为
	// bEntering=true，靠 bWasInWaterForAudio 自记状态位区分
	// 入水拍与涉水移动拍（见 Docs/WaterFlareAudio.md）。
	UFUNCTION() void HandleWaterSplashForAudio(AActor* Player,
		ELDWadingDepth Depth, bool bEntering);
	void BindWaterVolumeForAudio();
	TWeakObjectPtr<ALDWaterVolume> BoundWaterVolumeForAudio;
	bool bWasInWaterForAudio = false;
	// 读档完成强制站立（蹲伏不进存档，读档默认站立）：
	// BeginPlay 绑存档子系统 OnLoadFinished，成功才重置。
	UFUNCTION() void HandleLoadFinishedForStealth(FString SlotName, bool bSuccess);
	// 图鉴物品解锁统一入口：BeginPlay 绑背包 OnItemAdded，
	// 真正入包（Delta>0）才广播，采集/制作/拾取/购买/奖励/
	// 溢出补发全经 AddItem 走此事件，一处接线不散改各入包点；
	// 未收录物品 UnlockBySource 静默无操作。背包读档恢复
	// ImportState 不广播本事件，不误弹解锁 Toast。
	UFUNCTION() void HandleItemAddedForCodex(FName ItemId, int32 Delta);
	// 图鉴伙伴犬静默补解锁：读档完成（全部 ImportState 之后，
	// 含图鉴 ImportState 整表覆盖）扫一次关卡犬，已收服则
	// SyncCompanionDogAdopted 静默补（不弹 Toast、不标脏）；
	// 绑犬时另有一次校准（BindCompanionDogDelegates）。
	UFUNCTION() void HandleLoadFinishedForCodex(FString SlotName, bool bSuccess);
	// 四季读档同步：季节由 DayCount 纯推导不进存档，读档
	// 全部恢复（昼夜天数已写回）后 RefreshSeason(false)
	// 立即静默同步，不等 10s 心跳、不弹换季 Toast。
	UFUNCTION() void HandleLoadFinishedForSeason(FString SlotName, bool bSuccess);
	// 摩托加油/维修共用反馈：成功 PlayUIConfirm、失败
	// PlayUIError + HUD Toast；HUD 未就绪落日志不吞反馈。
	void ShowMotorcycleActionFeedback(const FString& Text, bool bSuccess);
	// 通用动作反馈（同上通道）：快捷栏使用被伤势预判拦截
	// （骨折需夹板/已恢复期）时错误音 + Toast Normal 说明，
	// 不静默吞掉按键；摩托反馈转调本函数共用一份实现。
	void ShowActionFeedback(const FString& Text, bool bSuccess);
	// 骑乘禁攻守卫：骑乘中返回 true（已弹节流拒绝
	// 反馈），调用方直接 return 不出手；未骑乘返回
	// false 照常。切枪/换弹/照明弹不经此守卫（只禁
	// 出手，理由见 SwitchWeaponInput 注释）。
	bool RejectAttackIfRiding();
	// 滑索禁攻守卫（同骑乘口径）：滑行中返回 true（已弹
	// 节流拒绝反馈），攻击/投掷入口直接 return 不出手。
	bool RejectAttackIfZiplining();
	// 上车瞬间战斗状态安全收尾：清按住攻击/连发定时器
	// （CancelAttackHeld，不调 StopFire）、当前弓拉弓中
	// CancelDraw 取消不放箭不扣箭。Interact 两处上车
	// 成功后调用；蓝图直调 TryMount 绕过 Interact 时，
	// 骑乘中松开攻击走 ReleaseAttack 骑乘分支同样收尾，
	// 不残留。开镜状态归 HUD 私有，本处关不了（集成点
	// 见 Docs/Motorcycle.md 集成点 5）。
	void CancelCombatStateForMount();
	// 骑乘禁攻 Toast 节流（世界秒，防连点刷屏）
	double LastRidingAttackBlockedToastTime = -100.0;
	// 滑索禁攻 Toast 节流（世界秒，同骑乘口径）
	double LastZiplineAttackBlockedToastTime = -100.0;
	bool bSprinting = false;
	bool bFlashlightOn = false;
	// 涉水移速倍率（ALDWaterVolume 经 SetWadingSpeedMultiplier
	// 写入，默认 1.0 不涉水；合成口径见 setter 注释）
	float WadingSpeedMultiplier = 1.f;
	// 背包丢弃事件回调（动态委托绑定须 UFUNCTION）
	UFUNCTION() void HandleItemDiscarded(FName ItemId, int32 Count);
	// 种植地块接线（2026-12-31）：Interact 命中地块时先绑这三条再调
	// Plot->Interact，扣种子/水成功才回调，收获产出 GrantItems 入包
	// （满包进溢出暂存不吞物）。
	UFUNCTION() void HandleCropPlantRequested(ALDCropPlot* Plot, AActor* Interactor);
	// 播种选种面板（本批集成）：多种种子才弹、一种直种、无种
	// Toast；面板不扣种，点选回调才走 PlantSeedOnPlot 扣种。
	UPROPERTY() TObjectPtr<ULDSeedPickerWidget> SeedPickerWidget;
	TWeakObjectPtr<ALDCropPlot> PendingPlantPlot;
	void PlantSeedOnPlot(ALDCropPlot* Plot, FName SeedId);
	UFUNCTION() void HandleSeedChosen(FName SeedItemId);
	UFUNCTION() void HandleSeedPickerCancelled();
	UFUNCTION() void HandleCropWaterRequested(ALDCropPlot* Plot, AActor* Interactor);
	UFUNCTION() void HandleCropHarvested(ALDCropPlot* Plot, AActor* Interactor, FLDCropHarvestResult Result);
	// 畜牧围栏接线（2027-01-01 集成批）：Interact 命中围栏时
	// 先绑喂食/收获委托再调 Pen->Interact（绑晚了喂食走围栏
	// 骨架免费兜底、收获不广播丢产出）；喂食 CanFeed 预检后
	// 扣 Fiber 成功才 TryFeed、误扣退回，收获 GrantItems
	// 入包（满包进溢出暂存不吞产出）。
	UFUNCTION() void HandleLivestockFeedRequested(ALDLivestockPen* Pen, AActor* Interactor);
	UFUNCTION() void HandleLivestockHarvested(ALDLivestockPen* Pen, AActor* Interactor, FLDLivestockHarvestResult Result);
	// 照明弹键鼠入口（T 键，Enhanced Input）：调战斗组件
	// TryLaunchFlare，失败反馈口径同 HUD 照明弹钮
	// （PlayUIError + Toast 报无物/冷却/达上限/生成失败）。
	// F 已占手电、Q 已占使用快捷栏物品，故不用 F/Q。
	void TryLaunchFlareInput();
	// 投掷物键鼠入口（G=燃烧瓶 / H=土制手雷，Enhanced
	// Input）：与触屏 HUD 投掷钮同一入口——调战斗组件
	// TryThrowThrowable，计数/无物/冷却判定与扣物全在
	// 战斗组件，本处只按计数/冷却分清失败文案，口径同
	// HUD 投掷钮（PlayUIError + Toast）。手柄肩键已占切枪
	// （左肩上一把/右肩下一把），无空闲肩键，不硬绑。
	void TryThrowMolotovInput();
	void TryThrowPipeBombInput();
	void TryThrowThrowableInput(bool bPipeBomb);
	// 噪音诱饵键鼠入口（V 键，Enhanced Input）：与触屏
	// HUD 常驻锈铃罐钮同一入口——调战斗组件
	// TryThrowNoiseDecoy，计数/无物/冷却/上限判定与扣物
	// 全在战斗组件，本处只按计数/冷却/上限分清失败文案，
	// 口径同 HUD 钮（PlayUIError + Toast）。骑乘禁投对齐
	// 投掷物（RejectAttackIfRiding 优先于无物/冷却文案，
	// 先下车才谈得上扔；照明弹不禁骑乘是其例外口径，
	// 锈铃罐是投掷动作不跟照明弹）。手柄无空闲肩键
	// （同投掷物口径），不硬绑。
	void TryThrowNoiseDecoyInput();
	// 切枪键鼠/手柄入口（Tab/滚轮下/手柄右肩键=下一把，
	// 滚轮上/手柄左肩键=上一把，Enhanced Input 运行时
	// 绑定）：调战斗组件 CycleWeapon(±1)，与触屏切枪钮
	// 同一入口；失败反馈口径同 HUD 切枪钮（PlayUIError
	// + Toast 报无武器/只有一把/拉弓中）。1-8 已占物品栏
	// 快捷栏、Q 已占使用物品，故不用数字键/Q 切枪。
	void SwitchWeaponNextInput();
	void SwitchWeaponPrevInput();
	void SwitchWeaponInput(int32 Direction);
	// 河湾钓点接线：Interact 命中钓点时先绑渔获/脱钩委托再调
	// Spot->Interact 开始垂钓，渔获 GrantItems 入包（满包进溢出
	// 暂存不吞鱼）；垂钓进行中 Interact 直转 ActiveFishingSpot
	// 收竿（触屏交互按钮即收竿，不要求准星再压中钓点）。
	UFUNCTION() void HandleFishingCaught(ALDFishingSpot* Spot, AActor* Fisher, FLDFishingCatchResult Result);
	UFUNCTION() void HandleFishingEscaped(ALDFishingSpot* Spot, AActor* Fisher);
	// 雨水收集器接线：Interact 命中收集器时先绑取水请求再调
	// Collector->Interact；处理时先查背包 CapacityFor(浑水)
	// 再 TryCollectWater(容量) 入包，满包取 0 份、剩余留桶不吞
	UFUNCTION() void HandleRainCollectRequested(ALDRainCollector* Collector, AActor* Interactor);
	// 搜刮点接线（v20）：Interact 命中搜刮点时先绑搜刮请求再调
	// Point->Interact；处理逐项查 CapacityFor 入包后 ConsumeLoot
	// 扣点内剩余，满包/超重装不下的留在点里不吞，汇总 Toast。
	UFUNCTION() void HandleScavengeRequested(ALDScavengePoint* Point, AActor* Interactor);
	// 建筑内搜刮点刷新接线（2027-01-01 集成批）：射线+近距
	// 兜底两路共用，TryLoot 逐项真入包满包留剩余、Toast 报
	// 清单/背包已满/已搜空冷却（存档 v29、黎明 AdvanceAllToDay）。
	void HandleLootRefreshInteract(ALDLootRefreshPoint* LootPoint);
	// 感染者尸体搜刮接线（2027-01-01）：Interact 射线命中
	// 死亡感染者时先绑搜刮请求再调 Corpse->Interact（45 秒
	// 窗口/距离校验在尸体侧，见 LDInfectedCharacter）；处理
	// 照抄搜刮点逐项查 CapacityFor 入包后 ConsumeCorpseLoot
	// 扣剩余，满包/超重装不下的留在尸体里不吞、可腾包再搜，
	// 全部拿走后尸体侧关窗不可重复搜刮。不进存档。
	UFUNCTION() void HandleCorpseLootRequested(ALDInfectedCharacter* Corpse, AActor* Interactor);
	// 空投接线：Interact 命中空投箱时先绑搜刮请求再调
	// Event->Interact；处理照抄搜刮点逐项查 CapacityFor 入包
	// 后 ConsumeLoot 扣箱内剩余，满包/超重装不下的留在箱里
	// 不吞（不走 GrantItems 溢出暂存），汇总 Toast。空投是
	// 瞬时事件不进存档、不升存档版本。OnAirdropMessage
	// （预警/落地/超时消失）在 BeginPlay 绑关卡空投 Actor
	// 转既有单槽 Toast（Normal 不弹窗，与伙伴犬消息同通道；
	// Interact 分支顺带补绑，防流式晚加载漏绑，AddUnique
	// 防双 Toast）。
	UFUNCTION() void HandleAirdropLootRequested(ALDAirdropEvent* Event, AActor* Interactor);
	// 搜空空投箱（OnLootEmptied）接成就「天降补给」
	// （ACH_AirdropLooted，见 Docs/AirdropEvent.md §5）。
	UFUNCTION() void HandleAirdropLootEmptied(ALDAirdropEvent* Event);
	UFUNCTION() void HandleAirdropMessage(ALDAirdropEvent* Event, FText Message);
	// 无线电求救奖励接线：救援成功/补领交互时广播，处理
	// 照抄空投逐项查 CapacityFor 入包后 ConsumeReward 扣
	// 待发清单，满包/超重装不下的留在待发清单不吞（补领
	// 窗口内再交互重广播），汇总 Toast。事件态不进存档、
	// 不升存档版本（防读档刷计数器在事件侧）。
	UFUNCTION() void HandleDistressRewardRequested(ALDDistressSignal* Event, AActor* Interactor);
	// 尸潮迁徙委托处理：消息转单槽 Toast Normal（不弹窗）、
	// 电台日志经 TouchHUD::AppendRadioLogEntry 存行、清剿
	// 奖励逐项查容量入包后 ConsumeReward 扣待发（满包留
	// 待发、事件侧静默重试 bIsRetry=true 时无入包不刷 Toast）。
	UFUNCTION() void HandleHordeMessage(ALDHordeMigrationManager* Event, FText Message);
	UFUNCTION() void HandleHordeRadioLog(ALDHordeMigrationManager* Event, FText LogLine);
	UFUNCTION() void HandleHordeRewardRequested(ALDHordeMigrationManager* Event, AActor* Interactor, bool bIsRetry);
	// 净水器接线：Interact 命中净水器时先绑交互请求再调
	// Purifier->Interact；处理按取净水 > 换滤芯 > 放浑水优先
	// 级分发（净水满包留仓不吞、换芯扣纤维、放浑水扣背包浑
	// 水），无可做动作时 Toast 说明原因（不弹窗）。
	UFUNCTION() void HandlePurifierInteractRequested(ALDWaterPurifier* Purifier, AActor* Interactor);
	// 发酵桶接线：Interact 命中发酵桶时先绑交互请求再调
	// Barrel->Interact；处理按取酿 > 投料优先级分发（成酿满包
	// 留桶不吞、投料扣食料+净水、失败退回原料），无可做动作
	// 时 Toast 说明原因（Normal 不弹窗）。
	UFUNCTION() void HandleFermentInteractRequested(ALDFermentBarrel* Barrel, AActor* Interactor);
	// 晾晒架接线（v38 并入）：Interact 命中晾晒架时先绑交互
	// 请求再调 Rack->Interact；处理按取干货 > 投料优先级分发
	// （逐 Id 查容量取货、满包留架不吞；投料生鱼优先于生肉、
	// 扣包后入架失败退回），无可做动作时 Toast 说明原因
	// （Normal 不弹窗）。
	UFUNCTION() void HandleDryingInteractRequested(ALDDryingRack* Rack, AActor* Interactor);
	// 织布机接线（v42）：Interact 命中织布机时先绑交互
	// 请求再调 Loom->Interact；处理按取布 > 投纤维优先
	// 级分发（查容量取布、满包留机不吞；投料一织位扣
	// 4 纤维、入机失败退回），无可做动作时 Toast 分因
	// 说明（Normal 不弹窗）。
	UFUNCTION() void HandleLoomInteractRequested(ALDLoom* Loom, AActor* Interactor);
	// 捕鱼笼接线（v43）：Interact 命中捕鱼笼时先绑交互
	// 请求再调 Trap->Interact；处理按破损修理 > 收鱼 >
	// 投饵/下笼/收笼优先级分发（收鱼查容量满包留笼、
	// 投饵生肉优先于草药先扣包失败退回、无饵下笼/收
	// 笼），无可做动作时 Toast 状态说明（Normal 不弹窗）。
	UFUNCTION() void HandleFishTrapInteractRequested(ALDFishTrap* Trap, AActor* Interactor);
	// 制盐盘接线（v43）：Interact 命中制盐盘时先绑交互
	// 请求再调 Pan->Interact；处理按破损修理 > 取盐 >
	// 注水优先级分发（取盐查容量满包留盘；注水优先脏
	// 水省净水、脏水不足才用净水，先扣包失败退回），
	// 无可做动作时 Toast 分因说明（Normal 不弹窗）。
	UFUNCTION() void HandleSaltPanInteractRequested(ALDSaltPan* Pan, AActor* Interactor);
	// 储水罐接线（v43）：Interact 命中储水罐时先绑交互
	// 请求再调 Tank->Interact；处理按破损修理 > 身带净
	// 水注水 > 取水优先级分发（注水先扣包按实际注入差
	// 额退回、取水查容量满包留罐），无可做动作时 Toast
	// 状态说明（Normal 不弹窗）。
	UFUNCTION() void HandleWaterTankInteractRequested(ALDWaterTank* Tank, AActor* Interactor);
	// 奶酪压制架接线（v44）：Interact 命中压制架时先绑交
	// 互请求再调 Press->Interact；处理按破损修理 > 取奶酪
	// > 投奶优先级分发（取货查容量满包留架、投奶扣 2 羊奶
	// 先扣包失败退回），无可做动作时 Toast 分因说明
	// （Normal 不弹窗）。
	UFUNCTION() void HandleCheesePressInteractRequested(ALDCheesePress* Press, AActor* Interactor);
	// 玻璃工坊接线（v44）：Interact 命中工坊时先绑交互请
	// 求再调 Glassworks->Interact；处理按破损修理 > 取玻
	// 璃罐 > 开炉优先级分发（取罐查容量满包留炉、开炉石
	// 头 3+木炭 1 双料原子扣除失败全退），无可做动作时
	// Toast 状态说明（Normal 不弹窗）。
	UFUNCTION() void HandleGlassworksInteractRequested(ALDGlassworks* Glassworks, AActor* Interactor);
	// 稻草人诱饵接线（v44）：Interact 射线/近距兜底命中
	// 时先绑修理请求再调 Scarecrow->Interact——破损态广
	// 播修理请求、处理按 RepairCosts（纤维 4+布料 1）原
	// 子扣料后 RepairToFull 并镜像回建造记录，材料不足
	// Toast 说明；完好态 Interact 内切换引怪开关、提示文
	// 案转 Toast（Normal 不弹窗）。
	UFUNCTION() void HandleScarecrowRepairRequested(ALDScarecrow* Scarecrow, AActor* Interactor);
	// 石磨磨坊接线（v45）：Interact 命中磨坊时先绑交互请
	// 求再调 Mill->Interact；处理按破损修理 > 取面粉 >
	// 投小麦优先级分发（取货查容量满包留磨、投麦按料斗/
	// 面粉仓余量取整批先扣包差额退回），无可做动作时
	// Toast 分因说明（Normal 不弹窗）。
	UFUNCTION() void HandleMillInteractRequested(ALDMill* Mill, AActor* Interactor);
	// 榨油坊接线（v45）：Interact 命中榨油坊时先绑交互
	// 请求再调 OilPress->Interact；处理按破损修理 > 取
	// 食用油 > 压榨中状态 > 投作物种子优先级分发（取货
	// 查容量满包留坊、投料种子原子扣除失败全退），无可
	// 做动作时 Toast 分因说明（Normal 不弹窗）。
	UFUNCTION() void HandleOilPressInteractRequested(ALDOilPress* OilPress, AActor* Interactor);
	// 陶器坊接线：Interact 命中陶器坊时先绑交互请求再调
	// Pottery->Interact；处理按破损修理 > 取陶罐 > 烧制中
	// 状态 > 投黏土+木炭开窑优先级分发（取货查容量满包
	// 留坊、投料双料原子扣除失败全退），无可做动作时
	// Toast 分因说明（Normal 不弹窗）。
	UFUNCTION() void HandlePotteryInteractRequested(ALDPottery* Pottery, AActor* Interactor);
	// 陶罐容器接线（本批集成，存档 v47）：破损抢救/修理 >
	// 取腌货 > 腌制中状态 > 存水取水 > 空罐先腌后存。
	UFUNCTION() void HandleClayPotInteractRequested(ALDClayPot* Pot, AActor* Interactor);
	// 蚕架接线（本批集成，存档 v48）：破损修理 > 取丝（满包
	// 不吞）> 投饲料（先扣后投失败全退）。
	UFUNCTION() void HandleSilkwormRackInteractRequested(ALDSilkwormRack* Rack, AActor* Interactor);
	// 染坊接线（集成批，存档 v49）：破损修理 > 取货（迷彩布/
	// 染色丝绸满包不吞）> 投料（布料批优先、无布料走丝绸批，
	// 原子扣料失败全退）> 状态 Toast。
	UFUNCTION() void HandleDyeVatInteractRequested(ALDDyeVat* DyeVat, AActor* Interactor);
	UFUNCTION() void HandleStillInteractRequested(ALDStill* Still, AActor* Interactor);
	// 堆肥箱接线（v39）：Interact 命中堆肥箱时先绑交互请求
	// 再调 Bin->Interact；处理按 GetSuggestedInteractAction
	// 分因分发（取肥满包留箱不吞、投料按易腐优先序选一件
	// 装得下的有机物、料仓满说明），无可做动作时 Toast 分
	// 因说明（Normal 不弹窗）。
	UFUNCTION() void HandleCompostInteractRequested(ALDCompostBin* Bin, AActor* Interactor);
	// 灌溉塔接线（v39）：InteractIrrigation 分发开关/破损
	// 修理（口径同温室分支，反馈转 Toast、失败 PlayUIError）。
	void InteractIrrigation(ALDIrrigation* Irrigation);
	// 蜂箱接线（v39）：BindBeehiveDelegates 绑收获请求/蜂群
	// 安家/被蛰三委托（BeginPlay 全图扫描预置箱、建造生成
	// 自建箱、Interact 命中补绑，AddUnique 防重复）；收获按
	// 背包容量回调 TryHarvest（满包取 0 不吞不蛰），安家/
	// 被蛰转 Toast Normal 不弹窗。
	void BindBeehiveDelegates(ALDBeehive* Hive);
	UFUNCTION() void HandleBeehiveHarvestRequested(ALDBeehive* Hive, AActor* Interactor);
	UFUNCTION() void HandleBeeColonyArrived(ALDBeehive* Hive, bool bAutoAttracted);
	UFUNCTION() void HandleBeeStung(ALDBeehive* Hive, AActor* Victim, float Damage);
	// 烛台接线（v40）：BindCandleStandDelegates 绑交互请求/点
	// 燃变化（BeginPlay 全图扫描预置台、建造生成自建台、
	// Interact 命中补绑，AddUnique 防重复）；单键分发破损修
	// 理 > 已点燃熄灭 > 有燃料点燃 > 空仓加料（先蜂蜡、
	// 无蜡才食用油，按 AddFuel/AddOilFuel 返回值扣包，
	// 满仓/无料分因 Toast）；点燃变化即时刷新光源
	// 吸引暴露。反馈 Toast Normal 不弹窗。
	void BindCandleStandDelegates(ALDCandleStand* Stand);
	UFUNCTION() void HandleCandleInteractRequested(ALDCandleStand* Stand, AActor* Interactor);
	UFUNCTION() void HandleCandleLitChanged(ALDCandleStand* Stand, bool bLit, ELDCandleExtinguishReason Reason);
	// 烛台加料面板（本批集成）：点燃未满/空仓交互开面板选
	// 蜡/油逐份加料，面板不扣料、回调按返回值扣包。
	UPROPERTY() TObjectPtr<ULDCandleFuelWidget> CandleFuelWidget;
	TWeakObjectPtr<ALDCandleStand> CandlePanelStand;
	void OpenCandleFuelPanel(ALDCandleStand* Stand);
	void RefreshCandleFuelPanel();
	UFUNCTION() void HandleCandleAddFuelRequested(ELDCandleFuelType FuelType);
	UFUNCTION() void HandleCandleRetrieveFuelRequested(ELDCandleFuelType FuelType);
	UFUNCTION() void HandleCandleToggleLitRequested();
	UFUNCTION() void HandleCandleFuelPanelClosed();
	// 鞣皮架接线（v40）：BindTanningRackDelegates 绑交互请求
	// （同烛台三路绑定）；单键分发破损修理 > 取皮革（按背包
	// 容量、入包剩余退回成品仓）> 投兽皮（扣 min(兽皮数,空
	// 架位) 后 AddHide、差额退回），状态 Toast 用
	// GetStatusText。反馈 Toast Normal 不弹窗。
	void BindTanningRackDelegates(ALDTanningRack* Rack);
	UFUNCTION() void HandleTanningInteractRequested(ALDTanningRack* Rack, AActor* Interactor);
	// 风力发电机接线（v41）：BindWindTurbineDelegates 绑交
	// 互请求+修理请求两委托（风机 Interact 破损时广播修理
	// 请求、未破损广播交互请求，故分开绑；同烛台三路绑定
	// AddUnique 防重复）；单键分发破损修理（RepairActorPiece
	// 后 SyncDurability 同步出力进电力账）> 开关机
	// TogglePower，出力/并网摘要 Toast。反馈 Toast Normal。
	void BindWindTurbineDelegates(ALDWindTurbine* Turbine);
	UFUNCTION() void HandleWindTurbineInteractRequested(ALDWindTurbine* Turbine, AActor* Interactor);
	UFUNCTION() void HandleWindTurbineRepairRequested(ALDWindTurbine* Turbine, AActor* Interactor);
	// 土窑接线（v41）：BindKilnDelegates 绑交互请求（同鞣
	// 皮架三路绑定）；单键分发破损修理 > 取木炭（按背包容
	// 量、入包剩余退回成品仓）> 闷烧中报剩余 > 开窑（扣
	// 6 木材 StartBatch、失败退回）。反馈 Toast Normal。
	void BindKilnDelegates(ALDKiln* Kiln);
	UFUNCTION() void HandleKilnInteractRequested(ALDKiln* Kiln, AActor* Interactor);
	// 熏肉架接线（v41）：BindSmokehouseDelegates 绑交互请
	// 求（同鞣皮架三路绑定）；单键分发破损修理 > 取熏肉
	// （满包不吞、入包剩余退回）> 缺柴投柴（AddFuelWood
	// 按返回值扣木材）> 挂肉（先 RawFish 后 RawMeat、扣
	// 1 件 TryLoadItem 失败退回）> 备柴。反馈 Toast Normal。
	void BindSmokehouseDelegates(ALDSmokehouse* Smokehouse);
	UFUNCTION() void HandleSmokehouseInteractRequested(ALDSmokehouse* Smokehouse, AActor* Interactor);
	// 发电机接线（v17）：Interact 命中先绑请求再调 Interact；
	// 分发运转停机/低油加油扣 GasCan/开机/无油 Toast（Normal）。
	UFUNCTION() void HandleGeneratorInteractRequested(ALDGenerator* Generator, AActor* Interactor);
	// 繁荣度升级：Toast（Normal 不弹窗）+ bFirstTime 自动发放
	// 一次性奖励（GrantItems 满包进溢出不丢失，再 MarkRewardClaimed）。
	UFUNCTION() void HandleProsperityLevelUp(int32 NewLevel, FText LevelName, bool bFirstTime);
	// 技能熟练度升级：Toast（Normal 不弹窗）报技能/Lv/当前增益。
	UFUNCTION() void HandleSkillLevelUp(ELDSkillType Skill, int32 NewLevel, FText SkillName);
	// 游商声望升档：Toast（Normal 不弹窗）报新档位与折扣/解锁。
	UFUNCTION() void HandleTraderReputationTierUp(ELDTraderReputationTier NewTier, FText TierName);
	// 委托完成涨游商声望：只认每日委托（同日不可重复接取）；
	// 主线/NPC 链与可重复 Commission_Scrap 不涨，防刷（见 .cpp）。
	UFUNCTION() void HandleQuestCompletedForTraderReputation(FName QuestId);
	// 每日委托黎明刷新同序结算声望衰减（7 天宽限后每天 -1，
	// 不跌破最高档门槛，组件内惰性结算、无 Tick）。
	UFUNCTION() void HandleDailyCommissionsRefreshedForTraderReputation(int32 DayCount);
	// 储物箱接线：Interact 命中箱子时先绑开箱请求再调
	// Chest->Interact；处理时经 HUD 打开储物面板（面板归
	// TouchHUD 所有、懒创建，与背包/设置/制作等面板互斥），
	// HUD 未就绪则合盖+错误音，不假装开箱。
	UFUNCTION() void HandleChestOpenRequested(ALDStorageChest* Chest, AActor* Interactor);
	// 地窖接线：Interact 命中地窖（射线/近距兜底）时先绑开窖
	// 请求再调 Cellar->Interact；处理时经 HUD 复用储物面板
	// 地窖模式打开（OpenRootCellar），HUD 未就绪则合盖+错误
	// 音，不假装开窖（口径同储物箱）。
	UFUNCTION() void HandleCellarOpenRequested(ALDRootCellar* Cellar, AActor* Interactor);
	// 气象站接线（v36）：Interact 命中（射线/近距兜底）先绑
	// 查看请求再调 Station->Interact；未破损查看摘要经
	// HandleWeatherStationForecastViewRequested 转单槽 Toast
	// Normal（全文走 GetForecastFullText 数据口，无面板不
	// 假装开面板），破损修理委托归建造组件处理，返回 false
	// 时反馈文案转 Toast+PlayUIError（同温室口径）。
	void InteractWeatherStation(ALDWeatherStation* Station);
	UFUNCTION() void HandleWeatherStationForecastViewRequested(ALDWeatherStation* Station, AActor* Interactor, FText Summary);
	// 信号塔接线（v50）：同气象站口径，未破损查看状态摘要
	// 转单槽 Toast，破损修理委托归建造组件
	void InteractRadioTower(ALDRadioTower* Tower);
	UFUNCTION() void HandleRadioTowerStatusViewRequested(ALDRadioTower* Tower, AActor* Interactor, FText Summary);
	// 太阳能板接线（v37）：Interact 命中（射线/近距兜底）先绑
	// 查看请求再调 Panel->Interact；未破损出力摘要经
	// HandleSolarPanelOutputViewRequested 转单槽 Toast Normal，
	// 破损修理委托归建造组件处理，返回 false 时反馈文案转
	// Toast+PlayUIError（同气象站口径）。
	void InteractSolarPanel(ALDSolarPanel* Panel);
	UFUNCTION() void HandleSolarPanelOutputViewRequested(ALDSolarPanel* Panel, AActor* Interactor, FText Summary);
	// 蓄电池组接线（v38）：Interact 命中（射线/近距兜底）先
	// 绑查看请求再调 Bank->Interact；未破损电量摘要经
	// HandleBatteryBankChargeViewRequested 转单槽 Toast
	// Normal，破损修理委托归建造组件处理，返回 false 时反
	// 馈文案转 Toast+PlayUIError（同太阳能板口径）。
	void InteractBatteryBank(ALDBatteryBank* Bank);
	UFUNCTION() void HandleBatteryBankChargeViewRequested(ALDBatteryBank* Bank, AActor* Interactor, FText Summary);
	// 游商接线：Interact 命中游商时先绑开交易请求再调
	// Trader->Interact；处理时经 HUD 打开交易面板（面板归
	// TouchHUD 所有、懒创建，与背包/储物等面板互斥，见
	// ULDTouchHUDWidget::OpenTrade），HUD 未就绪则错误音不假开。
	UFUNCTION() void HandleTraderOpenRequested(ALDWanderingTrader* Trader, AActor* Interactor);
	// 伙伴犬接线：Interact 命中犬时先绑消息/收服委托再调
	// Dog->Interact（喂食收服/复起/跟随待命切换分发在犬侧）；
	// OnDogMessage 中文短句转 HUD 既有 Toast（ShowToast Normal
	// 风格，不弹窗）。OnAdopted 接成就「长夜有伴」
	// （ACH_CompanionDog）：HandleDogAdopted 调 Achievement->
	// NotifyCompanionDogAdopted 真解锁；Bind 时犬已收服（读档
	// 恢复、本成就上线前已收服）则成就与图鉴各静默补解锁
	// 一次（SyncCompanionDogAdopted，不弹 Toast），口径见
	// 成就/图鉴组件头文件。任务组件仍无犬相关
	// Notify/目标，不编造。
	void BindCompanionDogDelegates(ALDCompanionDog* Dog);
	UFUNCTION() void HandleDogMessage(FText Message);
	// 床铺接线：Interact 射线命中床铺时先绑消息+黑屏请求委托
	// 再调 Bedroll->Interact（睡眠判定在床铺侧，判定通过先经
	// HandleSleepFadeRequested 转发 TouchHUD 播放黑屏、全黑再
	// 结算；HUD 未就绪/起播失败返回 false，床铺直接结算兜底）；
	// OnSleepMessage 中文短句转 HUD 既有 Toast，与犬消息同通道
	UFUNCTION() void HandleSleepMessage(FText Message);
	UFUNCTION() bool HandleSleepFadeRequested(ALDBedroll* Bedroll, AActor* Interactor);
	UFUNCTION() void HandleDogAdopted(ALDCompanionDog* Dog);
	// 成就转发（事件驱动、无 Tick）：感染阶段变化转发前查
	// Survival->IsAlive，死亡 ResetForRespawn 清零触发的那次
	// 不转发（防死亡算治愈）；碎片总数直传成就组件判定。
	UFUNCTION() void HandleInfectionStageForAchievement(ELDInfectionStage OldStage, ELDInfectionStage NewStage);
	UFUNCTION() void HandleFragmentCollectedForAchievement(FName FragmentId, int32 TotalCollected);
	// 当前垂钓中的钓点（弱引用；收竿/脱钩/取消后清空，钓点被
	// 销毁自动失效，Interact 直转前先查有效性与状态）
	TWeakObjectPtr<ALDFishingSpot> ActiveFishingSpot;
	// ---- 攀爬状态（瞬时，不进存档）----
	// 就近候选（触发盒登记，弱引用；失效条目查询时顺手清）
	TArray<TWeakObjectPtr<ALDClimbable>> NearbyClimbables;
	// 当前攀爬处（弱引用；流式卸载时攀爬物 EndPlay 先调
	// StopClimbing，定时器里失效亦自脱离，不悬空）
	TWeakObjectPtr<ALDClimbable> ActiveClimbable;
	// 攀爬升降输入轴（-1 下..1 上）：MoveForward/TouchMove
	// 在攀爬中写入并打时间戳，定时器读轴写速度；输入停喂
	// 超 0.12s 视为松开归零（摇杆松开/键鼠松键都无归零
	// 事件，靠时间戳衰减，防残留轴把人顶上天/拖下地）
	float ClimbInputAxis = 0.f;
	double LastClimbInputTimeSeconds = -100.0;
	// 攀爬期 20Hz 定时器（写速度/贴靠/顶部翻越/受击与
	// 远离兜底检查；脱离即清，非攀爬零常驻负载）
	FTimerHandle ClimbTimer;
	// 上一拍血量（受击脱离兜底：感染者近战直扣生存组件
	// 不经受击组件 OnDamaged，靠攀爬定时器查血量突降；
	// 阈值见 .cpp，持续掉血类小额下降不误脱离）
	float ClimbLastHealth = 0.f;
	// 顶部翻越落点被挡提示节流（世界秒，防每拍 Toast）
	double LastClimbTopBlockedToastTime = -100.0;
	// 攀爬前朝向口径备份（攀爬中关控制器朝向/移动朝向
	// 面朝攀爬面，脱离恢复原值，不假设蓝图没改过）
	bool bClimbSavedUseControllerRotationYaw = true;
	bool bClimbSavedOrientRotationToMovement = true;
	// 攀爬定时器拍：升降速度、贴靠校正、顶部翻越/底部
	// 落地、受击/远离/攀爬物失效脱离（见 .cpp）
	void UpdateClimbing();
	// 顶部翻越：落点胶囊净空检查（挡则试更远落点），
	// 成功传送落平台并脱离，失败保持攀爬返回 false
	bool TryVaultToTop(ALDClimbable* Climbable);
	// 受击脱离（受击组件 OnDamaged 路径：投射物/种类技能/
	// Boss 等经受击组件的伤害当刻脱离；直扣路径靠定时器
	// 血量突降兜底）
	UFUNCTION() void HandleDamagedForClimb(float FinalDamage, const FLDDamageInfo& Info);
	// ---- 坠落跟踪（瞬时，不进存档）----
	// 下落期间既有 Tick 维护：顶点 Z 与峰值下落速度。
	// 非下落模式（步行/攀爬飞行/骑乘禁用）即清，Landed
	// 消费后清；读档/死亡亦清，防传送落点误判坠落。
	bool bFallTracking = false;
	float FallApexZ = 0.f;
	float FallPeakDownwardSpeed = 0.f;
	// 本次下落始于攀爬中途脱离/蹬离（StopClimbing 时脚下
	// 160cm 内无地面才置位，翻越落平台/下行到底不置位）：
	// Landed 结算时放宽安全高度，消费即清。
	bool bPendingClimbDetachFall = false;
	// 本次下落始于滑索中途松手/跳下（StopZiplining 时脚下
	// 160cm 内无地面才置位，终点下索不置位）：Landed 结算
	// 时放宽安全高度，消费即清（同攀爬脱离标记口径）。
	bool bPendingZiplineDetachFall = false;
	// 坠落受伤 Toast（无出血/骨折新触发时才发，防单槽
	// Toast 盖掉伤势提示；HUD 未就绪落日志，不播 UI 音，
	// 受伤音/震屏已由生存组件扣血通道播）。
	void ShowFallDamageToast(float FinalDamage);
	// 广播攀爬状态（HUD 钮面刷新；候选/攀爬任一变化都发）
	void BroadcastClimbState();
	// 最近就近候选（无候选返回空；失效条目跳过不清理，
	// 登记/注销时维护数组，查询只读）
	ALDClimbable* GetNearestNearbyClimbable() const;
	// ---- 滑索状态（瞬时，不进存档）----
	// 就近候选（起点触发球登记，弱引用；失效条目查询时跳过）
	TArray<TWeakObjectPtr<ALDZipline>> NearbyZiplines;
	// 当前滑行索（弱引用；流式卸载时滑索 EndPlay 先调
	// StopZiplining，定时器里失效亦自下索，不悬空）
	TWeakObjectPtr<ALDZipline> ActiveZipline;
	// 沿索进度（cm，自起点锚点起算）与当前速度（cm/s，
	// 初速+重力分量逐拍加速、钳上限，见 UpdateZiplining）
	float ZiplineDistanceCm = 0.f;
	float ZiplineSpeedCmPerSec = 0.f;
	// 滑动期 20Hz 定时器（写速度/终点下索/受击与远离兜底；
	// 下索即清，非滑行零常驻负载）
	FTimerHandle ZiplineTimer;
	// 上一拍血量（受击脱离兜底，同攀爬 ClimbLastHealth 口径）
	float ZiplineLastHealth = 0.f;
	// 上索前朝向口径备份（滑行中关控制器朝向/移动朝向
	// 面朝滑行方向，下索恢复原值，同攀爬备份口径）
	bool bZiplineSavedUseControllerRotationYaw = true;
	bool bZiplineSavedOrientRotationToMovement = true;
	// 滑动定时器拍：加速、贴线校正、滑轮挪位、终点自动
	// 下索、受击/远离/滑索失效脱离（见 .cpp）
	void UpdateZiplining();
	// 受击脱离（受击组件 OnDamaged 路径，同攀爬口径；直扣
	// 路径靠定时器血量突降兜底）
	UFUNCTION() void HandleDamagedForZipline(float FinalDamage, const FLDDamageInfo& Info);
	// 广播滑索状态（HUD 提示刷新；候选/滑行任一变化都发）
	void BroadcastZiplineState();
	// 最近就近候选（无候选返回空；查询只读）
	ALDZipline* GetNearestNearbyZipline() const;
	// 护甲表现件（构造时建好、默认隐藏）：与下面四个平行数组同序
	// ——所属槽下标（0头/1身/2腿；防辐射服专属件恒 1，由 Body
	// 槽穿戴驱动）、染色明暗系数、件类别（0通用/1废铁专属/
	// 2防辐射服专属/3防辐射服暗件/4皮革专属/5迷彩专属，
	// 见 .cpp 常量）、基础形
	// （0 Cube/1 Sphere/2 Cylinder）。
	UPROPERTY() TArray<TObjectPtr<UStaticMeshComponent>> ArmorVisualPieces;
	UPROPERTY() TArray<TObjectPtr<UMaterialInstanceDynamic>> ArmorVisualMaterials;
	UPROPERTY() TObjectPtr<UMaterialInterface> ArmorVisualBaseMaterial;
	TArray<int32> ArmorVisualPieceSlots;
	TArray<float> ArmorVisualPieceShades;
	TArray<int32> ArmorVisualPieceKinds;
	TArray<int32> ArmorVisualPieceShapes;
	// 装备变更（穿/卸/替换/损坏自动卸/读档恢复）刷新外观；
	// 损坏另播损坏音（复用音频目录 CombatHit 槽降调，见 .cpp）。
	UFUNCTION() void HandleEquipmentChangedForVisual(ELDArmorSlot Slot, FName OldItemId, FName NewItemId);
	UFUNCTION() void HandleArmorBrokenForFeedback(ELDArmorSlot Slot, FName ItemId);
	ALDObjectPool* ResolveObjectPool();
	// 本玩家丢出的仍在地上的掉落堆（弱引用，拾完/超时/回池后自动失效
	// 或 IsActiveDrop 为假，生成新堆时顺手清理；只在丢弃时遍历，无 Tick）
	TArray<TWeakObjectPtr<ALDLootDrop>> ActiveDiscardedDrops;
};

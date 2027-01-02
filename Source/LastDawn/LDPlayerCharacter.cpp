#include "LDPlayerCharacter.h"
#include "Audio/LDAudioManager.h"
#include "Engine/LocalPlayer.h"
#include "InputCoreTypes.h"
#include "Camera/CameraComponent.h"
#include "GameFramework/SpringArmComponent.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "Components/SpotLightComponent.h"
#include "Components/CapsuleComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/StaticMesh.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "Materials/MaterialInterface.h"
#include "LDSurvivalComponent.h"
#include "Combat/LDCombatComponent.h"
#include "Combat/LDBowWeapon.h" // 骑乘禁攻：上车取消拉弓 CancelDraw
#include "Combat/LDDamageReceiverComponent.h"
#include "Systems/LDInventoryComponent.h"
#include "Systems/LDCraftingComponent.h"
#include "Systems/LDBuildingComponent.h"
#include "Systems/LDQuestComponent.h"
#include "Systems/LDStoryComponent.h"
#include "Systems/LDCampPopulationComponent.h"
#include "Systems/LDEquipmentComponent.h"
#include "Systems/LDInfectionComponent.h"
#include "Systems/LDAchievementComponent.h"
#include "Systems/LDMealBuffComponent.h"
#include "Systems/LDWeaponModComponent.h"
#include "Systems/LDCampProsperityComponent.h"
#include "Systems/LDTraderReputationComponent.h" // 游商声望（挂主角/升档 Toast/委托涨点/黎明衰减）
#include "Systems/LDSkillComponent.h"
#include "Systems/LDCodexComponent.h"
#include "Systems/LDStealthComponent.h"
#include "Systems/LDLightAttractionComponent.h" // 夜间光源吸引（挂主角/手电即时刷新）
#include "Systems/LDBuildingDemolishComponent.h"
#include "Systems/LDWoundComponent.h"
#include "Systems/LDFoodSpoilageComponent.h"
#include "Systems/LDWetnessComponent.h"
#include "Systems/LDAcidRainComponent.h" // 酸雨事件（挂主角/取水拦截）
#include "Systems/LDColdSnapComponent.h" // 寒潮事件（挂主角/移速合成）
#include "Systems/LDSeasonComponent.h" // 四季系统（挂主角/读档同步）
#include "Systems/LDMapExplorationComponent.h" // 地图迷雾探索（挂主角）
#include "Systems/LDAmmoCoatingComponent.h" // 武器涂层（挂主角）
#include "Systems/LDWeatherForecastComponent.h" // 天气预报（挂主角）
#include "Systems/LDWindFieldComponent.h" // 风场倍率（挂主角，v42 集成批）
#include "Systems/LDDogGearComponent.h" // 犬背心减伤（空手直扣路径）
#include "LDDayNightCycle.h" // 食物腐败昼夜注入（BeginPlay 查一次）
#include "World/LDAnimalCaptureComponent.h"
#include "World/LDWildlifeAnimal.h"
#include "Systems/LDSaveSubsystem.h" // OnLoadFinished 读档强制站立
#include "World/LDBloodMoonManager.h"
#include "World/LDFastTravelSign.h"
#include "Systems/LDItemTypes.h"
#include "World/LDCropPlot.h"
#include "World/LDLivestockPen.h"
#include "World/LDWorkbench.h"
#include "World/LDFishingSpot.h"
#include "World/LDRainCollector.h"
#include "World/LDScavengePoint.h"
#include "World/LDLootRefreshPoint.h" // 建筑内搜刮点刷新 Interact 分发
#include "World/LDAirdropEvent.h"
#include "World/LDDistressSignal.h" // 无线电求救（围困怪回调/奖励/Interact）
#include "World/LDHordeMigrationManager.h" // 尸潮迁徙（消息/电台/清剿奖励）
#include "World/LDSpawnDirector.h" // 求救围困怪走导演公开口（池/名额）
#include "World/LDWaterPurifier.h"
#include "World/LDFermentBarrel.h" // 发酵桶 Interact 分发
#include "World/LDDryingRack.h" // 晾晒架 Interact 分发（v38 并入）
#include "World/LDLoom.h" // 织布机 Interact 分发（v42）
#include "World/LDFishTrap.h" // 捕鱼笼 Interact 分发（v43）
#include "World/LDSaltPan.h" // 制盐盘 Interact 分发（v43）
#include "World/LDWaterTank.h" // 储水罐 Interact 分发（v43）
#include "World/LDCheesePress.h" // 奶酪压制架 Interact 分发（v44）
#include "World/LDGlassworks.h" // 玻璃工坊 Interact 分发（v44）
#include "World/LDScarecrow.h" // 稻草人诱饵 Interact 分发（v44）
#include "World/LDMill.h" // 石磨磨坊 Interact 分发（v45）
#include "World/LDOilPress.h" // 榨油坊 Interact 分发（v45）
#include "World/LDPottery.h" // 陶器坊 Interact 分发（存档 v46）
#include "World/LDClayPot.h" // 陶罐容器 Interact 分发（存档 v47）
#include "World/LDSilkwormRack.h" // 蚕架 Interact 分发（存档 v48）
#include "World/LDDyeVat.h" // 染坊 Interact 分发（存档 v49）
#include "World/LDStill.h" // 蒸馏器 Interact 分发（存档 v51）
#include "UI/LDSeedPickerWidget.h" // 播种选种面板
#include "UI/LDCandleFuelWidget.h" // 烛台加料面板
#include "Blueprint/UserWidget.h" // CreateWidget 懒创建两面板
#include "World/LDGreenhouse.h" // 温室大棚 Interact 分发（v34）
#include "World/LDGenerator.h"
#include "World/LDElectricFence.h"
#include "World/LDAutoTurret.h"
#include "World/LDSearchlight.h"
#include "World/LDStorageChest.h"
#include "World/LDRootCellar.h" // 地窖 Interact 分发（v35）
#include "World/LDWeatherStation.h" // 气象站 Interact 分发（v36）
#include "World/LDRadioTower.h" // 信号塔 Interact 分发（v50）
#include "World/LDSolarPanel.h" // 太阳能板 Interact 分发（v37）
#include "World/LDBatteryBank.h" // 蓄电池组 Interact 分发（v38）
#include "World/LDCompostBin.h" // 堆肥箱 Interact 分发（v39）
#include "World/LDIrrigation.h" // 灌溉塔 Interact 分发（v39）
#include "World/LDBeehive.h" // 蜂箱 Interact 分发/安家被蛰 Toast（v39）
#include "World/LDCandleStand.h" // 烛台 Interact 分发/点燃刷新暴露（v40）
#include "World/LDTanningRack.h" // 鞣皮架 Interact 分发（v40）
#include "World/LDWindTurbine.h" // 风力发电机 Interact 分发（v41）
#include "World/LDKiln.h" // 土窑 Interact 分发（v41）
#include "World/LDSmokehouse.h" // 熏肉架 Interact 分发（v41）
#include "World/LDWanderingTrader.h"
#include "World/LDCompanionDog.h"
#include "World/LDBedroll.h"
#include "World/LDCampfire.h"
#include "World/LDSpikeTrap.h"
#include "World/LDTripwireAlarm.h"
#include "World/LDWatchtower.h" // 瞭望塔 Interact 分发
#include "World/LDMotorcycle.h"
#include "World/LDClimbable.h"
#include "World/LDZipline.h"
#include "World/LDDeathCache.h" // 死亡遗物包生成/回收
#include "World/LDSnareTrap.h" // 捕兽陷阱 Interact 分发
#include "LDHUD.h"
#include "UI/LDTouchHUDWidget.h"
#include "Combat/LDLootDrop.h"
#include "LDObjectPool.h"
#include "Kismet/GameplayStatics.h"
#include "LDGatherable.h"
#include "LDInfectedCharacter.h"
#include "NPC/LDCampNpcCharacter.h"
#include "Engine/World.h"
#include "DrawDebugHelpers.h"
#include "EnhancedInputComponent.h"
#include "EnhancedInputSubsystems.h"
#include "InputAction.h"
#include "InputMappingContext.h"
#include "InputModifiers.h"
#include "GameFramework/PlayerController.h"
#include "Math/RotationMatrix.h" // FRotationMatrix（MoveForward/MoveRight 取朝向轴）

namespace
{
// 护甲表现件色调（灰黄低饱和末世色，与掉落物/背包分类色同口径，
// 不是白膜）：布衣套橄榄布色、皮革套亮棕褐皮革色、废铁套锈铁
// 色、防辐射服暗黄防护服色、迷彩套灰绿迷彩色；头/身/腿同套内
// 微差，再乘每件明暗系数（额前板/腰带/护胫压暗一档，片体之间
// 有层次）。
// 迷彩套（CamoCap/CamoJacket/CamoPants）只按物品 Id 前缀 Camo
// 判定且优先级最高（Docs/CamoSet.md）：外套防御 8.5 按防御推断
// 会落进废铁档染锈铁色、损坏音也会误走金属档，故 Camo 前缀
// 先于皮革/废铁/防辐射判定，蓝图自定义护甲不误判成迷彩。
// 皮革套（LeatherCap/LeatherJacket/LeatherPants 及丝绸内衬
// LeatherSilk*）只按物品 Id 前缀 Leather 判定：其防御在布衣与
// 废铁之间，按防御推断会落进布衣档，故不走防御/辐射推断；蓝图
// 自定义护甲即使防御落在同一区间也不误判成皮革，仍按下面旧
// 口径归档。
// 未知护甲（蓝图 ArmorDefOverrides 新增）按防御点数归档：
// >=8 按废铁套、否则按布衣套，不出现无色件；辐射防护 >=0.3 的
// 自定义护甲按防辐射服外观（与 HazmatSuit 同剪影）。
bool IsCamoArmorVisual(FName ItemId)
{
	return ItemId.ToString().StartsWith(TEXT("Camo"));
}

bool IsLeatherArmorVisual(FName ItemId)
{
	return !IsCamoArmorVisual(ItemId)
		&& ItemId.ToString().StartsWith(TEXT("Leather"));
}

bool IsScrapArmorVisual(FName ItemId, const ULDEquipmentComponent* Equipment)
{
	const FString Id = ItemId.ToString();
	if (Id.StartsWith(TEXT("Camo"))) return false;
	if (Id.StartsWith(TEXT("Leather"))) return false;
	if (Id.StartsWith(TEXT("Scrap"))) return true;
	if (Id.StartsWith(TEXT("Cloth"))) return false;
	FLDArmorDef Def;
	return Equipment && Equipment->FindArmorDef(ItemId, Def) && Def.Defense >= 8.f;
}

bool IsHazmatArmorVisual(FName ItemId, const ULDEquipmentComponent* Equipment)
{
	if (IsCamoArmorVisual(ItemId)) return false;
	if (IsLeatherArmorVisual(ItemId)) return false;
	if (ItemId == FName(TEXT("HazmatSuit"))) return true;
	FLDArmorDef Def;
	return Equipment && Equipment->FindArmorDef(ItemId, Def)
		&& Def.RadiationProtection >= 0.3f;
}

// 表现件类别（与头文件 ArmorVisualPieceKinds 同序对应）：
// 0 通用（该槽穿什么都显、按套染色）、1 废铁套专属、
// 2 防辐射服专属（暗黄服体色）、3 防辐射服专属暗件
// （面罩/滤毒罐/气瓶/密封条的深灰绿，与服体拉开对比）、
// 4 皮革套专属（帽箍/斜肩带/绑腿带，靠 Shade 压暗成深棕
// 皮带色，与亮棕褐服体拉开对比）、5 迷彩套专属（帽檐/胸前
// 斑块贴片/双膝贴片，靠 Shade 压暗成深灰绿，与灰绿服体拉开
// 对比，照皮革套每槽至少一件口径）。
constexpr int32 ArmorPieceCommon = 0;
constexpr int32 ArmorPieceScrapOnly = 1;
constexpr int32 ArmorPieceHazmatOnly = 2;
constexpr int32 ArmorPieceHazmatDark = 3;
constexpr int32 ArmorPieceLeatherOnly = 4;
constexpr int32 ArmorPieceCamoOnly = 5;
// 表现件基础形：0 Cube / 1 Sphere / 2 Cylinder（引擎 BasicShapes，
// RefreshArmorVisuals 懒加载；Sphere/Cylinder 直径高均为 100cm）。
constexpr int32 ArmorShapeCube = 0;
constexpr int32 ArmorShapeSphere = 1;
constexpr int32 ArmorShapeCylinder = 2;

FLinearColor ArmorVisualColor(bool bCamo, bool bLeather, bool bScrap,
	bool bHazmat, int32 PieceKind, int32 SlotIndex, float Shade)
{
	FLinearColor Color;
	if (bCamo)
	{
		// 迷彩：灰绿低饱和（与图标 CAMO 同色系，不做鲜绿），
		// 比布衣橄榄更灰更冷、与皮革亮棕褐/废铁锈褐拉开色相；
		// 头帽稍浅、身外套居中、腿裤深一档。专属件（帽檐/
		// 胸前贴片/膝贴片）靠 Shade 0.62~0.75 压成深灰绿
		// 斑块色。无贴图靠色差+专属件剪影认套（真迷彩纹理
		// 待正式网格/材质导入，见 Docs/CamoSet.md）。
		Color = (SlotIndex == 0) ? FLinearColor(0.340f, 0.380f, 0.260f)
			: (SlotIndex == 1) ? FLinearColor(0.320f, 0.360f, 0.240f)
			: FLinearColor(0.300f, 0.335f, 0.225f);
	}
	else if (PieceKind == ArmorPieceHazmatDark)
	{
		// 面罩/滤毒罐/气瓶：深灰绿橡胶与金属感（无贴图靠色差）
		Color = FLinearColor(0.135f, 0.155f, 0.140f);
	}
	else if (bHazmat)
	{
		// 防辐射服：暗黄/灰黄防护服（末世低饱和，不做鲜艳黄），
		// 头罩与躯干同色成套，腰带靠 Shade 压暗分层
		Color = FLinearColor(0.470f, 0.395f, 0.165f);
	}
	else if (bLeather)
	{
		// 皮革：亮棕褐（鞍革色），比废铁锈褐更亮更暖、与布衣
		// 橄榄绿拉开色相；头帽稍浅、身夹克最亮、腿裤深一档。
		// 专属件（帽箍/肩带/绑腿带）靠 Shade 0.62~0.75 压成
		// 深棕皮带色。
		Color = (SlotIndex == 0) ? FLinearColor(0.550f, 0.350f, 0.180f)
			: (SlotIndex == 1) ? FLinearColor(0.580f, 0.370f, 0.190f)
			: FLinearColor(0.500f, 0.320f, 0.170f);
	}
	else if (bScrap)
	{
		// 锈铁：头偏冷灰铁、身锈橙褐、腿深锈褐
		Color = (SlotIndex == 0) ? FLinearColor(0.300f, 0.295f, 0.300f)
			: (SlotIndex == 1) ? FLinearColor(0.380f, 0.245f, 0.160f)
			: FLinearColor(0.320f, 0.225f, 0.155f);
	}
	else
	{
		// 布衣：头橄榄、身灰绿布、腿土褐布
		Color = (SlotIndex == 0) ? FLinearColor(0.330f, 0.340f, 0.210f)
			: (SlotIndex == 1) ? FLinearColor(0.350f, 0.375f, 0.240f)
			: FLinearColor(0.360f, 0.300f, 0.205f);
	}
	return FLinearColor(Color.R * Shade, Color.G * Shade, Color.B * Shade, 1.f);
}
} // namespace

ALDPlayerCharacter::ALDPlayerCharacter()
{
	PrimaryActorTick.bCanEverTick = true;
	GetCapsuleComponent()->InitCapsuleSize(42.f, 96.f);
	bUseControllerRotationPitch = false;
	bUseControllerRotationYaw = true;
	bUseControllerRotationRoll = false;

	CameraBoom = CreateDefaultSubobject<USpringArmComponent>(TEXT("CameraBoom"));
	CameraBoom->SetupAttachment(RootComponent);
	CameraBoom->TargetArmLength = 420.f;
	CameraBoom->bUsePawnControlRotation = true;
	CameraBoom->bEnableCameraLag = true;

	FollowCamera = CreateDefaultSubobject<UCameraComponent>(TEXT("FollowCamera"));
	FollowCamera->SetupAttachment(CameraBoom, USpringArmComponent::SocketName);
	FollowCamera->bUsePawnControlRotation = false;

	Flashlight = CreateDefaultSubobject<USpotLightComponent>(TEXT("Flashlight"));
	Flashlight->SetupAttachment(FollowCamera);
	Flashlight->SetIntensity(0.f);
	Flashlight->SetInnerConeAngle(18.f);
	Flashlight->SetOuterConeAngle(32.f);
	Flashlight->SetAttenuationRadius(1800.f);
	Flashlight->SetCastShadows(false); // 手电不投阴影，省手机功耗

	Survival = CreateDefaultSubobject<ULDSurvivalComponent>(TEXT("Survival"));
	Combat = CreateDefaultSubobject<ULDCombatComponent>(TEXT("Combat"));
	DamageReceiver = CreateDefaultSubobject<ULDDamageReceiverComponent>(TEXT("DamageReceiver"));
	InventoryComp = CreateDefaultSubobject<ULDInventoryComponent>(TEXT("InventoryComp"));
	Crafting = CreateDefaultSubobject<ULDCraftingComponent>(TEXT("Crafting"));
	Building = CreateDefaultSubobject<ULDBuildingComponent>(TEXT("Building"));
	Quest = CreateDefaultSubobject<ULDQuestComponent>(TEXT("Quest"));
	Story = CreateDefaultSubobject<ULDStoryComponent>(TEXT("Story"));
	// 人口登记簿与 Story 同体挂主角（只此一个，蓝图里不要再加第二个，
	// 否则后登记者覆盖 ActiveRegistry 并打警告）。构造顺序在 Story
	// 之后只是可读性，BeginPlay 之间无依赖（见头文件注释）。
	CampPopulation = CreateDefaultSubobject<ULDCampPopulationComponent>(TEXT("CampPopulation"));
	Equipment = CreateDefaultSubobject<ULDEquipmentComponent>(TEXT("Equipment"));
	Infection = CreateDefaultSubobject<ULDInfectionComponent>(TEXT("Infection"));
	Achievement = CreateDefaultSubobject<ULDAchievementComponent>(TEXT("Achievement"));
	MealBuff = CreateDefaultSubobject<ULDMealBuffComponent>(TEXT("MealBuff"));
	WeaponMods = CreateDefaultSubobject<ULDWeaponModComponent>(TEXT("WeaponMods"));
	CampProsperity = CreateDefaultSubobject<ULDCampProsperityComponent>(TEXT("CampProsperity"));
	TraderReputation = CreateDefaultSubobject<ULDTraderReputationComponent>(TEXT("TraderReputation"));
	Skills = CreateDefaultSubobject<ULDSkillComponent>(TEXT("Skills"));
	Codex = CreateDefaultSubobject<ULDCodexComponent>(TEXT("Codex"));
	Stealth = CreateDefaultSubobject<ULDStealthComponent>(TEXT("Stealth"));
	LightAttraction = CreateDefaultSubobject<ULDLightAttractionComponent>(TEXT("LightAttraction"));
	AnimalCapture = CreateDefaultSubobject<ULDAnimalCaptureComponent>(TEXT("AnimalCapture"));
	BuildingDemolish = CreateDefaultSubobject<ULDBuildingDemolishComponent>(TEXT("BuildingDemolish"));
	// 伤势/食物腐败（2027-01-01 集成批）：只挂主角，与感染
	// 并列；两者均无 Tick（低频定时器/事件驱动，见各头文件）。
	Wound = CreateDefaultSubobject<ULDWoundComponent>(TEXT("Wound"));
	FoodSpoilage = CreateDefaultSubobject<ULDFoodSpoilageComponent>(TEXT("FoodSpoilage"));
	// 雨天湿身（2027-01-01 集成批）：只挂主角，仿 MealBuff；
	// 无 Tick、不进存档（见头文件注释与 Docs/WetnessSystem.md）。
	Wetness = CreateDefaultSubobject<ULDWetnessComponent>(TEXT("Wetness"));
	// 酸雨（2027-01-01 集成批）：只挂主角，仿 Wetness；组件
	// 懒找同体生存/装备/湿身，无 Tick、不进存档。
	AcidRain = CreateDefaultSubobject<ULDAcidRainComponent>(TEXT("AcidRain"));
	// 寒潮（2027-01-01 集成批）：只挂主角，仿 AcidRain；组件
	// 自调度黎明掷骰、懒找同体生存/湿身/酸雨，无 Tick、
	// 不进存档（见 Docs/ColdSnap.md）。
	ColdSnap = CreateDefaultSubobject<ULDColdSnapComponent>(TEXT("ColdSnap"));
	// 四季（2027-01-01 集成批）：只挂主角，仿 ColdSnap；
	// DayCount 纯推导、无 Tick、不进存档（见
	// Docs/SeasonSystem.md 接线清单）。
	Season = CreateDefaultSubobject<ULDSeasonComponent>(TEXT("Season"));
	// 风场倍率（2027-01-01 集成批）：只挂主角，5s 一拍
	// 扫风机注入季节×高度×寒潮倍率，无 Tick、不进存档
	// （见 Docs/WindField.md）。
	WindField = CreateDefaultSubobject<ULDWindFieldComponent>(TEXT("WindField"));
	// 地图迷雾探索（2027-01-01）：只挂主角；BeginPlay 自行
	// 营地预亮+起 1Hz 检查，无 Tick（见组件头文件）。
	MapExploration = CreateDefaultSubobject<ULDMapExplorationComponent>(TEXT("MapExploration"));
	// 武器涂层/天气预报（2027-01-01 集成批）：只挂主角，
	// 均无 Tick、不进存档（见各头文件与 Docs）。
	AmmoCoating = CreateDefaultSubobject<ULDAmmoCoatingComponent>(TEXT("AmmoCoating"));
	WeatherForecast = CreateDefaultSubobject<ULDWeatherForecastComponent>(TEXT("WeatherForecast"));

	// 护甲外观表现件（默认全隐藏，RefreshArmorVisuals 按已装备槽
	// 显隐/染色）：引擎 Cube（100cm）缩放成板片，挂根组件
	// （胶囊，半高 96/半径 42，原点在胶囊中心、+X 为朝前）用
	// 相对偏移贴合头/躯干/腿——骨骼名未验证不绑骨骼，正式网格
	// 导入后在蓝图改挂骨骼并校准（见头文件注释）。无碰撞、
	// 不投阴影、不吃贴花：均衡档不涨阴影/物理负载。
	auto MakeArmorPiece = [this](const TCHAR* Name, int32 SlotIndex,
		const FVector& Location, const FVector& ScaleCm, float Shade,
		int32 PieceKind, int32 Shape = ArmorShapeCube,
		const FRotator& Rotation = FRotator::ZeroRotator)
	{
		UStaticMeshComponent* Piece =
			CreateDefaultSubobject<UStaticMeshComponent>(Name);
		Piece->SetupAttachment(RootComponent);
		Piece->SetRelativeLocation(Location);
		Piece->SetRelativeRotation(Rotation);
		Piece->SetRelativeScale3D(ScaleCm / 100.f);
		Piece->SetCollisionEnabled(ECollisionEnabled::NoCollision);
		Piece->SetGenerateOverlapEvents(false);
		Piece->SetCastShadow(false);
		Piece->bReceivesDecals = false;
		Piece->SetVisibility(false);
		ArmorVisualPieces.Add(Piece);
		ArmorVisualPieceSlots.Add(SlotIndex);
		ArmorVisualPieceShades.Add(Shade);
		ArmorVisualPieceKinds.Add(PieceKind);
		ArmorVisualPieceShapes.Add(Shape);
	};
	// 头（槽 0）：帽顶/盔顶片 + 额前板（额前板废铁套专属，
	// 布帽只有顶片，两套剪影一眼分清）
	MakeArmorPiece(TEXT("ArmorHeadTop"), 0,
		FVector(0.f, 0.f, 84.f), FVector(40.f, 40.f, 12.f), 1.0f, ArmorPieceCommon);
	MakeArmorPiece(TEXT("ArmorHeadBrow"), 0,
		FVector(17.f, 0.f, 70.f), FVector(8.f, 38.f, 24.f), 0.82f, ArmorPieceScrapOnly);
	// 身（槽 1）：胸前板 + 背板 + 腰带圈（腰带压暗分层）。
	// 穿防辐射服时这三件改染暗黄服体色（通用件按套染色），
	// 再叠下面防辐射服专属件成套，不再是布衣橄榄色。
	MakeArmorPiece(TEXT("ArmorBodyChest"), 1,
		FVector(21.f, 0.f, 36.f), FVector(10.f, 48.f, 62.f), 1.0f, ArmorPieceCommon);
	MakeArmorPiece(TEXT("ArmorBodyBack"), 1,
		FVector(-21.f, 0.f, 36.f), FVector(10.f, 48.f, 62.f), 0.9f, ArmorPieceCommon);
	MakeArmorPiece(TEXT("ArmorBodyBelt"), 1,
		FVector(0.f, 0.f, 2.f), FVector(44.f, 44.f, 14.f), 0.78f, ArmorPieceCommon);
	// 腿（槽 2）：双大腿前护片 + 双护胫（护胫压暗）
	MakeArmorPiece(TEXT("ArmorLegThighL"), 2,
		FVector(13.f, -13.f, -30.f), FVector(8.f, 20.f, 44.f), 1.0f, ArmorPieceCommon);
	MakeArmorPiece(TEXT("ArmorLegThighR"), 2,
		FVector(13.f, 13.f, -30.f), FVector(8.f, 20.f, 44.f), 1.0f, ArmorPieceCommon);
	MakeArmorPiece(TEXT("ArmorLegShinL"), 2,
		FVector(11.f, -13.f, -72.f), FVector(7.f, 18.f, 38.f), 0.84f, ArmorPieceCommon);
	MakeArmorPiece(TEXT("ArmorLegShinR"), 2,
		FVector(11.f, 13.f, -72.f), FVector(7.f, 18.f, 38.f), 0.84f, ArmorPieceCommon);
	// 皮革套专属件（每槽至少一件，混搭穿也能一眼认出哪槽是
	// 皮革；共 +4 件，总件数 15 -> 19）：头槽帽箍圈（压在帽顶
	// 片下沿）、身槽斜肩带（胸前板前方斜压一条深棕皮带，
	// 绕 X 轴滚转成斜向）、腿槽双绑腿带（护胫中段横箍）。
	// 与其余板片同口径：无碰撞无阴影、复用同一动态材质染色，
	// 无 Tick、无光源，均衡档只多这几件基础形绘制。
	MakeArmorPiece(TEXT("LeatherCapBand"), 0,
		FVector(0.f, 0.f, 74.f), FVector(42.f, 42.f, 9.f), 0.70f,
		ArmorPieceLeatherOnly);
	MakeArmorPiece(TEXT("LeatherShoulderStrap"), 1,
		FVector(27.f, 0.f, 36.f), FVector(4.f, 13.f, 72.f), 0.62f,
		ArmorPieceLeatherOnly, ArmorShapeCube, FRotator(0.f, 0.f, 38.f));
	MakeArmorPiece(TEXT("LeatherLegStrapL"), 2,
		FVector(8.f, -13.f, -66.f), FVector(20.f, 22.f, 7.f), 0.72f,
		ArmorPieceLeatherOnly);
	MakeArmorPiece(TEXT("LeatherLegStrapR"), 2,
		FVector(8.f, 13.f, -66.f), FVector(20.f, 22.f, 7.f), 0.72f,
		ArmorPieceLeatherOnly);
	// 防辐射服专属件（槽下标恒 1=Body：HazmatSuit 占身体槽，
	// 头罩/面罩虽在头部位置也由 Body 槽穿戴驱动，卸下/损坏
	// 自动卸下经 OnEquipmentChanged 整套重刷一并消失）。
	// 基础形拼装、挂胶囊根相对偏移，与其余板片同口径待蓝图
	// 改挂骨骼校准：球体头罩罩住头部（穿戴时头槽表现件隐藏，
	// 见 RefreshArmorVisuals，头盔数值仍生效只是被头罩盖住）、
	// 深色面罩片 + 侧置滤毒罐（圆柱轴转朝前）、胸前密封条、
	// 背部气瓶筒。无碰撞无阴影，均衡档只多 6 件基础形绘制。
	MakeArmorPiece(TEXT("HazmatHood"), 1,
		FVector(-2.f, 0.f, 72.f), FVector(46.f, 44.f, 50.f), 1.05f,
		ArmorPieceHazmatOnly, ArmorShapeSphere);
	MakeArmorPiece(TEXT("HazmatVisor"), 1,
		FVector(20.f, 0.f, 76.f), FVector(8.f, 34.f, 14.f), 1.0f,
		ArmorPieceHazmatDark);
	MakeArmorPiece(TEXT("HazmatFilter"), 1,
		FVector(23.f, 11.f, 58.f), FVector(20.f, 20.f, 16.f), 0.9f,
		ArmorPieceHazmatDark, ArmorShapeCylinder,
		FRotator(90.f, 0.f, 0.f));
	MakeArmorPiece(TEXT("HazmatChestSeal"), 1,
		FVector(27.f, 0.f, 36.f), FVector(4.f, 10.f, 58.f), 0.85f,
		ArmorPieceHazmatDark);
	MakeArmorPiece(TEXT("HazmatAirTank"), 1,
		FVector(-34.f, 0.f, 38.f), FVector(26.f, 26.f, 58.f), 1.15f,
		ArmorPieceHazmatDark, ArmorShapeCylinder);
	MakeArmorPiece(TEXT("HazmatTankCap"), 1,
		FVector(-34.f, 0.f, 70.f), FVector(14.f, 14.f, 8.f), 0.8f,
		ArmorPieceHazmatDark, ArmorShapeCylinder);
	// 迷彩套专属件（每槽至少一件，混搭穿也能一眼认出哪槽是
	// 迷彩；共 +4 件，总件数 19 -> 23，照皮革套口径）：头槽
	// 帽檐片（帽顶片前沿伸出的鸭舌，布帽/皮帽无此剪影）、
	// 身槽胸前斑块贴片（胸前板前方斜压一块深灰绿贴布，绕 X
	// 轴滚转成斜向，与皮革斜肩带同位不同形）、腿槽双膝贴片
	// （大腿护片下沿横贴）。与其余板片同口径：无碰撞无阴影、
	// 复用同一动态材质染色，无 Tick、无光源（迷彩不发光、
	// 不接光源吸引），均衡档只多这几件基础形绘制。
	MakeArmorPiece(TEXT("CamoCapBrim"), 0,
		FVector(24.f, 0.f, 76.f), FVector(22.f, 36.f, 5.f), 0.68f,
		ArmorPieceCamoOnly);
	MakeArmorPiece(TEXT("CamoChestPatch"), 1,
		FVector(27.f, 0.f, 44.f), FVector(4.f, 30.f, 26.f), 0.62f,
		ArmorPieceCamoOnly, ArmorShapeCube, FRotator(0.f, 0.f, 24.f));
	MakeArmorPiece(TEXT("CamoKneePatchL"), 2,
		FVector(16.f, -13.f, -48.f), FVector(6.f, 20.f, 16.f), 0.70f,
		ArmorPieceCamoOnly);
	MakeArmorPiece(TEXT("CamoKneePatchR"), 2,
		FVector(16.f, 13.f, -48.f), FVector(6.f, 20.f, 16.f), 0.70f,
		ArmorPieceCamoOnly);

	UCharacterMovementComponent* Move = GetCharacterMovement();
	Move->bOrientRotationToMovement = true;
	Move->RotationRate = FRotator(0.f, 540.f, 0.f);
	Move->JumpZVelocity = 620.f;
	Move->AirControl = 0.35f;
	Move->MaxWalkSpeed = WalkSpeed;
}

void ALDPlayerCharacter::BeginPlay()
{
	Super::BeginPlay();
	EnsureMappingContext();
	// 食物腐败昼夜注入：BeginPlay 时关卡昼夜 Actor 已在则
	// 直接注入免组件首拍全图查找；不在（流式/测试关卡）不
	// 注入，组件结算时自查找并缓存弱引用（见其 ResolveDayNight）。
	if (FoodSpoilage)
	{
		if (ALDDayNightCycle* DayNight = Cast<ALDDayNightCycle>(
				UGameplayStatics::GetActorOfClass(this, ALDDayNightCycle::StaticClass())))
		{
			FoodSpoilage->SetDayNightCycle(DayNight);
		}
	}
	// 背包丢弃 -> 地面掉落物：事件驱动绑定（无 Tick 新增），
	// UI 只调 DiscardFromSlot 即可，不需要知道掉落物生成。
	if (InventoryComp)
	{
		InventoryComp->OnItemDiscarded.AddUniqueDynamic(this, &ALDPlayerCharacter::HandleItemDiscarded);
	}
	// 护甲外观 + 损坏反馈：事件驱动（穿/卸/替换/损坏/读档恢复
	// 都经 OnEquipmentChanged；损坏音在 OnArmorBroken 先播，
	// 随后装备变更隐藏表现件）。BeginPlay 先按当前装备刷一次，
	// 覆盖读档早于本绑定完成的情况。
	if (Equipment)
	{
		Equipment->OnEquipmentChanged.AddUniqueDynamic(this, &ALDPlayerCharacter::HandleEquipmentChangedForVisual);
		Equipment->OnArmorBroken.AddUniqueDynamic(this, &ALDPlayerCharacter::HandleArmorBrokenForFeedback);
	}
	RefreshArmorVisuals();
	// 成就转发接线（事件驱动、无 Tick）：感染治愈/碎片收集两条
	// 在主角侧绑既有委托转发；护甲套在装备变更回调里并列报
	// （HandleEquipmentChangedForVisual），其余 Notify 在各系统
	// 既有 Quest Notify 调用点旁并列（见各文件）。
	if (Infection)
	{
		Infection->OnStageChanged.AddUniqueDynamic(this, &ALDPlayerCharacter::HandleInfectionStageForAchievement);
	}
	if (Story)
	{
		Story->OnFragmentCollected.AddUniqueDynamic(this, &ALDPlayerCharacter::HandleFragmentCollectedForAchievement);
	}
	// 骑乘死亡边界（事件驱动、无 Tick）：死亡当刻立即下车
	// 瞬切相机，细节见 HandleSurvivalDeathForMotorcycle。
	// 与 GameMode 延迟重生、HUD 死亡界面绑同一 OnDeath，
	// 三者顺序无关：本处理在暂停前跑则相机已切回主角，
	// 在暂停后跑瞬切同样当刻生效（混合 0 秒不依赖 Tick
	// 推进），死亡界面下不再附着在车上。
	if (Survival)
	{
		Survival->OnDeath.AddUniqueDynamic(this, &ALDPlayerCharacter::HandleSurvivalDeathForMotorcycle);
		// 血月当夜死亡标记（同 OnDeath 并列绑，见头文件注释）
		Survival->OnDeath.AddUniqueDynamic(this, &ALDPlayerCharacter::HandleSurvivalDeathForBloodMoon);
		// 死亡遗物包同 OnDeath 并列绑（见头文件注释）
		Survival->OnDeath.AddUniqueDynamic(this, &ALDPlayerCharacter::HandleSurvivalDeathForDeathCache);
	}
	// 涉水音效只绑一个水域实例（见 BindWaterVolumeForAudio）
	BindWaterVolumeForAudio();
	// 蹲伏不进存档：读档完成强制站立（同会话蹲着读档也
	// 站起来，读档默认站立口径）；死亡强制站立在
	// HandleSurvivalDeathForMotorcycle 内并列处理。
	if (ULDSaveSubsystem* SaveSub = ULDSaveSubsystem::Get(this))
	{
		SaveSub->OnLoadFinished.AddUniqueDynamic(this, &ALDPlayerCharacter::HandleLoadFinishedForStealth);
		// 图鉴伙伴犬静默补解锁同绑读档完成（全部恢复之后扫犬）
		SaveSub->OnLoadFinished.AddUniqueDynamic(this, &ALDPlayerCharacter::HandleLoadFinishedForCodex);
		// 四季静默同步同绑读档完成（昼夜天数恢复之后）
		SaveSub->OnLoadFinished.AddUniqueDynamic(this, &ALDPlayerCharacter::HandleLoadFinishedForSeason);
	}
	// 图鉴物品解锁统一挂背包入包事件（事件驱动、无 Tick）：
	// 采集/制作/拾取/购买/奖励/溢出补发都经 AddItem 广播
	// OnItemAdded，一处接线全覆盖（见头文件声明注释）。
	if (InventoryComp)
	{
		InventoryComp->OnItemAdded.AddUniqueDynamic(this, &ALDPlayerCharacter::HandleItemAddedForCodex);
	}
	// 攀爬受击脱离（事件驱动、无 Tick）：经受击组件的伤害
	// 当刻脱离；感染者近战直扣生存组件不经此路，靠攀爬
	// 定时器血量突降兜底（见 UpdateClimbing）。
	if (DamageReceiver)
	{
		DamageReceiver->OnDamaged.AddUniqueDynamic(this, &ALDPlayerCharacter::HandleDamagedForClimb);
		DamageReceiver->OnDamaged.AddUniqueDynamic(this, &ALDPlayerCharacter::HandleDamagedForZipline);
	}
	// 图鉴地点开局解锁：出生在晨光营地，BeginPlay 补 ZONE_CAMP
	// （其余七区靠 ALDReachTrigger 进区上报，见其 ReportReached）。
	// 时序：读档 ImportState 在本函数之后整表覆盖，存档里已有
	// 营地条目时不丢；旧档 <v22 跳过恢复时本解锁保留。HUD 若
	// 尚未绑 OnEntryUnlocked，这条 Toast 可能错过，条目本身照常
	// 记录、图鉴面板可见（不为一条开局提示加定时器延迟）。
	if (Codex)
	{
		Codex->UnlockBySource(ELDCodexCategory::Location, TEXT("ZONE_CAMP"));
	}
	if (CampProsperity)
	{
		CampProsperity->OnProsperityLevelUp.AddUniqueDynamic(this, &ALDPlayerCharacter::HandleProsperityLevelUp);
	}
	// 游商声望接线（事件驱动、无 Tick）：升档转 Toast；委托
	// 完成涨点与每日委托黎明刷新同序衰减都挂 Quest 既有委托，
	// 不新增轮询（读档恢复不广播升档，不会重播 Toast）。
	if (TraderReputation)
	{
		TraderReputation->OnTierUp.AddUniqueDynamic(this, &ALDPlayerCharacter::HandleTraderReputationTierUp);
	}
	if (Quest)
	{
		Quest->OnQuestCompleted.AddUniqueDynamic(this, &ALDPlayerCharacter::HandleQuestCompletedForTraderReputation);
		Quest->OnDailyCommissionsRefreshed.AddUniqueDynamic(this, &ALDPlayerCharacter::HandleDailyCommissionsRefreshedForTraderReputation);
	}
	// 技能熟练度升级 Toast（事件驱动、无 Tick；读档恢复不广播，
	// 不会重播升级提示）
	if (Skills)
	{
		Skills->OnSkillLevelUp.AddUniqueDynamic(this, &ALDPlayerCharacter::HandleSkillLevelUp);
	}
	// 空投消息 Toast（事件驱动、无 Tick）：关卡预置恰好一个
	// ALDAirdropEvent（create_main_level.py 摆放、校验脚本
	// 拦重复），预警/落地/超时消失三条消息转既有单槽 Toast。
	// 全图扫一次都绑（AddUnique 防重复）：误摆第二个时运行时
	// 单例守卫只让先认领的调度、副实例不广播，绑全也不会
	// 双 Toast，反而免去猜哪个是主实例。空投若随流式子关卡
	// 晚加载、BeginPlay 时找不到，Interact 分支命中时补绑
	// （见 Interact 空投分支），预警消息可能漏、落地后交互
	// 起的消息不漏。
	if (UWorld* World = GetWorld())
	{
		TArray<AActor*> AirdropActors;
		UGameplayStatics::GetAllActorsOfClass(World,
			ALDAirdropEvent::StaticClass(), AirdropActors);
		for (AActor* Actor : AirdropActors)
		{
			if (ALDAirdropEvent* Airdrop = Cast<ALDAirdropEvent>(Actor))
			{
				Airdrop->OnAirdropMessage.AddUniqueDynamic(this,
					&ALDPlayerCharacter::HandleAirdropMessage);
				Airdrop->OnLootEmptied.AddUniqueDynamic(this,
					&ALDPlayerCharacter::HandleAirdropLootEmptied);
			}
		}
	}
	// 无线电求救接线（事件驱动、无 Tick）：关卡预置恰好一个
	// ALDDistressSignal（create_main_level.py 摆放、校验脚本
	// 拦重复）。全图扫一次都接（围困怪回调+奖励委托，幂等
	// 见 BindDistressSignalDelegates）：误摆第二个时运行时
	// 单例守卫只让先认领的调度、副实例不触发，接全也不会
	// 双刷怪/双发奖。求救 Actor 若随流式子关卡晚加载、
	// BeginPlay 时找不到，HUD 流式补绑扫描（消息/电台日志
	// 同拍）与 Interact 分支命中时补接，事件触发前接上
	// 围困怪回调不漏（见 LDTouchHUDWidget 流式补绑）。
	if (UWorld* World = GetWorld())
	{
		TArray<AActor*> DistressActors;
		UGameplayStatics::GetAllActorsOfClass(World,
			ALDDistressSignal::StaticClass(), DistressActors);
		for (AActor* Actor : DistressActors)
		{
			if (ALDDistressSignal* Distress = Cast<ALDDistressSignal>(Actor))
			{
				BindDistressSignalDelegates(Distress);
			}
		}
		// 尸潮迁徙接线：关卡预置或 GameMode 自动生成的管理器
		// 全图扫一次都接（消息/电台/奖励，幂等见
		// BindHordeMigrationDelegates）；管理器 BeginPlay 与
		// 排期/事件拍另有自补绑（换 Pawn/晚生成不漏），误摆
		// 第二个时单例守卫停用副实例、接全也不会双 Toast。
		TArray<AActor*> HordeActors;
		UGameplayStatics::GetAllActorsOfClass(World,
			ALDHordeMigrationManager::StaticClass(), HordeActors);
		for (AActor* Actor : HordeActors)
		{
			if (ALDHordeMigrationManager* Horde =
					Cast<ALDHordeMigrationManager>(Actor))
			{
				BindHordeMigrationDelegates(Horde);
			}
		}
	}
	// 蜂箱接线（v39，事件驱动、无 Tick）：关卡预置蜂箱全图
	// 扫一次都绑（收获请求/蜂群安家/被蛰 Toast，幂等见
	// BindBeehiveDelegates）；自建箱在建造 SpawnActorFor 生
	// 成时绑、流式晚加载在 Interact 命中时补绑，野蜂群安家
	// Toast 不漏（安家发生在玩家不在跟前时也要提示）。
	if (UWorld* World = GetWorld())
	{
		TArray<AActor*> BeehiveActors;
		UGameplayStatics::GetAllActorsOfClass(World,
			ALDBeehive::StaticClass(), BeehiveActors);
		for (AActor* Actor : BeehiveActors)
		{
			BindBeehiveDelegates(Cast<ALDBeehive>(Actor));
		}
	}
	// 烛台/鞣皮架接线（v40，事件驱动、无 Tick）：关卡预置
	// 全图扫一次都绑（同蜂箱口径）；自建件在建造生成时绑、
	// 流式晚加载在 Interact 命中时补绑。
	if (UWorld* World = GetWorld())
	{
		TArray<AActor*> CandleActors;
		UGameplayStatics::GetAllActorsOfClass(World,
			ALDCandleStand::StaticClass(), CandleActors);
		for (AActor* Actor : CandleActors)
		{
			BindCandleStandDelegates(Cast<ALDCandleStand>(Actor));
		}
		TArray<AActor*> TanningActors;
		UGameplayStatics::GetAllActorsOfClass(World,
			ALDTanningRack::StaticClass(), TanningActors);
		for (AActor* Actor : TanningActors)
		{
			BindTanningRackDelegates(Cast<ALDTanningRack>(Actor));
		}
	}
	// 风机/土窑/熏肉架接线（v41，事件驱动、无 Tick）：关卡
	// 预置全图扫一次都绑（同烛台口径）；自建件在建造生成时
	// 绑、流式晚加载在 Interact 命中时补绑。
	if (UWorld* World = GetWorld())
	{
		TArray<AActor*> WindTurbineActors;
		UGameplayStatics::GetAllActorsOfClass(World,
			ALDWindTurbine::StaticClass(), WindTurbineActors);
		for (AActor* Actor : WindTurbineActors)
		{
			BindWindTurbineDelegates(Cast<ALDWindTurbine>(Actor));
		}
		TArray<AActor*> KilnActors;
		UGameplayStatics::GetAllActorsOfClass(World,
			ALDKiln::StaticClass(), KilnActors);
		for (AActor* Actor : KilnActors)
		{
			BindKilnDelegates(Cast<ALDKiln>(Actor));
		}
		TArray<AActor*> SmokehouseActors;
		UGameplayStatics::GetAllActorsOfClass(World,
			ALDSmokehouse::StaticClass(), SmokehouseActors);
		for (AActor* Actor : SmokehouseActors)
		{
			BindSmokehouseDelegates(Cast<ALDSmokehouse>(Actor));
		}
	}
}

void ALDPlayerCharacter::BindWaterVolumeForAudio()
{
	// 只绑一个水域实例（涉水状态全局共享，全绑收重复广播且
	// 状态位被重复拍打乱，见 Docs/WaterFlareAudio.md）；已绑
	// 且实例存活不重绑。关卡水域为预置件，BeginPlay 扫得到；
	// 流式晚加载的水域在读档完成时补绑一次（见
	// HandleLoadFinishedForStealth）。
	if (BoundWaterVolumeForAudio.IsValid()) return;
	UWorld* World = GetWorld();
	if (!World) return;
	if (ALDWaterVolume* Volume = Cast<ALDWaterVolume>(
		UGameplayStatics::GetActorOfClass(World, ALDWaterVolume::StaticClass())))
	{
		Volume->OnWaterSplash.AddUniqueDynamic(this,
			&ALDPlayerCharacter::HandleWaterSplashForAudio);
		BoundWaterVolumeForAudio = Volume;
	}
}

void ALDPlayerCharacter::HandleWaterSplashForAudio(AActor* Player,
	ELDWadingDepth Depth, bool bEntering)
{
	// 状态机见 Docs/WaterFlareAudio.md：入水拍与涉水移动节流
	// 拍同为 bEntering=true，靠自记状态位区分；出水拍清位。
	ULDAudioManager* Audio = ULDAudioManager::Get(this);
	if (!Audio || !Player) return;
	const bool bDeep = (Depth == ELDWadingDepth::Deep);
	const FVector Loc = Player->GetActorLocation();
	if (!bEntering)
	{
		Audio->PlayWaterSplash(Loc, bDeep, 0.7f); // 出水复用入水声打折
		bWasInWaterForAudio = false;
	}
	else if (!bWasInWaterForAudio)
	{
		Audio->PlayWaterSplash(Loc, bDeep); // 入水
		bWasInWaterForAudio = true;
	}
	else
	{
		Audio->PlayWaterWade(Loc, bDeep); // 涉水移动划水
	}
}

void ALDPlayerCharacter::HandleSurvivalDeathForDeathCache()
{
	// 死亡规则（集成批定版）：背包全部格子 + 溢出暂存掉在
	// 死亡点成遗物包（含任务物品/带耐久件，耐久原样保留），
	// 快捷栏绑定同步清理防复制；已穿护甲与手持武器不在背包
	// 格内、不掉落，重生后仍在身上。同时只保留最新 1 个包，
	// 连死时旧包内容合并进新包并按新包寿命（2400 秒=2 游戏
	// 日）重新计时；空包不生成、正常重生。生成失败（世界
	// 不可用等）时物品已抽出背包会丢失——SpawnDeathCache
	// 仅在空清单/无世界时返回 nullptr，前者已在此排除，
	// 后者死亡当刻世界必然存在，故不做回滚路径。
	ULDInventoryComponent* Inv = InventoryComp
		? InventoryComp
		: FindComponentByClass<ULDInventoryComponent>();
	if (!Inv) return;
	TArray<FLDItemStack> Items;
	if (!Inv->ExtractAllItemsForDeathCache(Items)) return; // 空包
	ALDDeathCache::SpawnDeathCache(this, GetActorLocation(), Items,
		ResolveObjectPool());
}

void ALDPlayerCharacter::HandleLoadFinishedForStealth(FString /*SlotName*/, bool bSuccess)
{
	if (bSuccess)
	{
		// 攀爬不进存档：读档传送后强制脱离，防攀爬定时器
		// 把人拽回读档前的梯子（与蹲伏强制站立同口径）
		StopClimbing();
		StopZiplining(); // 滑索同样不进存档，读档强制下索
		// 读档传送不算坠落：清跟踪与脱离标记，防传送落点
		// 与读档前顶点算出假落差
		bFallTracking = false;
		FallPeakDownwardSpeed = 0.f;
		bPendingClimbDetachFall = false;
		bPendingZiplineDetachFall = false;
		// 读档传送后涉水状态位清零（防站水里读档把首拍误判
		// 移动拍）；水域流式晚加载时补绑一次（只绑一个实例）。
		bWasInWaterForAudio = false;
		BindWaterVolumeForAudio();
		if (Stealth)
		{
			Stealth->ResetToStanding();
		}
		bSprinting = false;
	}
}

void ALDPlayerCharacter::HandleItemAddedForCodex(FName ItemId, int32 Delta)
{
	// 只认真正入包增量（OnItemAdded 本就只在 Delta>0 广播，
	// 此处再守一次）；未收录物品静默无操作，重复入包幂等。
	if (Codex && Delta > 0)
	{
		Codex->UnlockBySource(ELDCodexCategory::Item, ItemId);
	}
}

void ALDPlayerCharacter::HandleLoadFinishedForCodex(FString /*SlotName*/, bool bSuccess)
{
	// 读档恢复的已收服犬不广播 OnAdopted：读档全部完成
	// （图鉴 ImportState 整表覆盖在内）后扫一次关卡犬校准，
	// 静默补解锁不弹 Toast、不标脏（口径见图鉴组件头文件）。
	// 扫全图只发生在读档完成这一刻，无 Tick 轮询；关卡没摆
	// 犬/犬未收服静默跳过。旧档 <v22 图鉴不恢复时同理补，
	// 补入条目下次存档随 CodexData 落盘。
	if (!bSuccess || !Codex)
	{
		return;
	}
	if (ALDCompanionDog* Dog = Cast<ALDCompanionDog>(
		UGameplayStatics::GetActorOfClass(this, ALDCompanionDog::StaticClass())))
	{
		Codex->SyncCompanionDogAdopted(Dog->IsAdopted());
	}
}

void ALDPlayerCharacter::HandleLoadFinishedForSeason(FString /*SlotName*/, bool bSuccess)
{
	// 季节不进存档：读档恢复 DayCount 后立即按落点静默同步
	// （false = 不广播换季委托/Toast/电台日志，读档不刷屏；
	// 不调则 10s 心跳内自动同步、期间查询为旧季节缓存）。
	if (bSuccess && Season)
	{
		Season->RefreshSeason(/*bAnnounceIfChanged=*/false);
	}
	if (bSuccess)
	{
		// 涂层不进存档：读档清零（药效过了，同餐食增益口径；
		// 死亡由涂层组件 1Hz 拍自动清，这里只兜读档）。
		if (AmmoCoating) AmmoCoating->ClearAllCoatings();
		// 预报不进存档：读档恢复天数后立即静默重算，不等
		// 60s 安全网（false=不播报，读档不刷屏）。
		if (WeatherForecast) WeatherForecast->RefreshForecast(false);
	}
}

void ALDPlayerCharacter::HandleSurvivalDeathForMotorcycle()
{
	// 死亡强制站立：重生传送回营地默认站立，不带蹲伏
	// 姿态/疾跑状态进死亡界面（与下车同在死亡当刻处理）。
	if (Stealth)
	{
		Stealth->ResetToStanding();
	}
	// 死亡当刻脱离攀爬（尸体不挂梯子、重生不带攀爬态；
	// 与下车同在死亡当刻处理，暂停后跑亦当刻生效）
	StopClimbing();
	StopZiplining(); // 死亡当刻下索（尸体不挂索上，同攀爬）
	// 坠落致死时 Landed 已消费跟踪；其它死因在空中死亡
	// （如中毒）清掉，防重生传送落地误判坠落
	bFallTracking = false;
	FallPeakDownwardSpeed = 0.f;
	bPendingClimbDetachFall = false;
	bPendingZiplineDetachFall = false;
	bSprinting = false;
	// 只在死亡这一刻扫一次全图摩托（个位数），无 Tick 轮询。
	// 下车恢复移动/碰撞并落车侧地面（尸体在车边、车留原地
	// 滑行停稳），ViewTarget 瞬切回主角：死亡界面背景是
	// 主角视角而非摩托相机，点「在营地重生」传送后相机
	// 直接在营地，不从死亡地点扫过去；HUD 驾驶钮/油量条
	// 随 OnMountedChanged 隐藏（轮询对账再兜底）。
	// 未骑乘死亡时本函数无动作，步行死亡流程原样。
	UWorld* World = GetWorld();
	if (!World) return;
	TArray<AActor*> MotorcycleActors;
	UGameplayStatics::GetAllActorsOfClass(World,
		ALDMotorcycle::StaticClass(), MotorcycleActors);
	for (AActor* Actor : MotorcycleActors)
	{
		if (ALDMotorcycle* Motorcycle = Cast<ALDMotorcycle>(Actor))
		{
			if (Motorcycle->GetRider() == this)
			{
				Motorcycle->TryDismount(this, /*bInstantCamera=*/true);
			}
		}
	}
}

void ALDPlayerCharacter::ShowMotorcycleActionFeedback(
	const FString& Text, bool bSuccess)
{
	ShowActionFeedback(Text, bSuccess);
}

void ALDPlayerCharacter::ShowActionFeedback(
	const FString& Text, bool bSuccess)
{
	if (ULDAudioManager* Audio = ULDAudioManager::Get(this))
	{
		if (bSuccess) Audio->PlayUIConfirm();
		else Audio->PlayUIError();
	}
	if (APlayerController* PC = Cast<APlayerController>(GetController()))
	{
		if (ALDHUD* HUD = Cast<ALDHUD>(PC->GetHUD()))
		{
			if (HUD->TouchHUD)
			{
				HUD->TouchHUD->ShowToast(FText::FromString(Text));
				return;
			}
		}
	}
	UE_LOG(LogTemp, Log, TEXT("[LastDawn][ActionFeedback] %s"), *Text);
}

bool ALDPlayerCharacter::IsRidingMotorcycle() const
{
	// 附着关系即骑乘真值：TryMount 把骑手附着到座位
	// 组件、TryDismount 解附着（见 LDMotorcycle），且
	// 主角无其它附着父级用途。双查骑手防附着残留误判。
	const ALDMotorcycle* Motorcycle =
		Cast<ALDMotorcycle>(GetAttachParentActor());
	return Motorcycle && Motorcycle->GetRider() == this;
}

void ALDPlayerCharacter::ShowRidingAttackBlockedFeedback()
{
	UWorld* World = GetWorld();
	if (!World) return;
	const double Now = World->GetTimeSeconds();
	if (Now - LastRidingAttackBlockedToastTime <= 2.5) return;
	LastRidingAttackBlockedToastTime = Now;
	ShowActionFeedback(TEXT("骑乘中无法攻击，先下车"), false);
}

bool ALDPlayerCharacter::RejectAttackIfRiding()
{
	if (!IsRidingMotorcycle()) return false;
	ShowRidingAttackBlockedFeedback();
	return true;
}

void ALDPlayerCharacter::ShowZiplineAttackBlockedFeedback()
{
	UWorld* World = GetWorld();
	if (!World) return;
	const double Now = World->GetTimeSeconds();
	if (Now - LastZiplineAttackBlockedToastTime <= 2.5) return;
	LastZiplineAttackBlockedToastTime = Now;
	ShowActionFeedback(TEXT("滑索中无法攻击，先下索"), false);
}

bool ALDPlayerCharacter::RejectAttackIfZiplining()
{
	if (!IsZiplining()) return false;
	ShowZiplineAttackBlockedFeedback();
	return true;
}

void ALDPlayerCharacter::CancelCombatStateForMount()
{
	if (!Combat) return;
	// 先清按住/连发（不调 StopFire，弓不会因此放箭），
	// 再取消拉弓（不放箭不扣箭、清体力定时器）。近战
	// 挥击/单发开火为瞬时动作，无进行中状态可收尾。
	Combat->CancelAttackHeld();
	if (ALDBowWeapon* Bow = Cast<ALDBowWeapon>(Combat->GetCurrentWeapon()))
	{
		Bow->CancelDraw();
	}
}

void ALDPlayerCharacter::HandleEquipmentChangedForVisual(ELDArmorSlot /*Slot*/,
	FName /*OldItemId*/, FName /*NewItemId*/)
{
	RefreshArmorVisuals(); // 整套重刷：件数恒 23，事件频率低，不做增量
	// 迷彩套隐蔽加成（Docs/CamoSet.md）：装备变更事件驱动
	// （穿/卸/换装/损坏自动卸/读档恢复都经 OnEquipmentChanged，
	// 无 Tick 轮询），每次变更整套重算：帽 CamoCap x0.93、
	// 外套 CamoJacket x0.85、裤 CamoPants x0.92 连乘，钳制
	// 下限 0.65（整套 0.93x0.85x0.92 约 0.727，不触下限；
	// 下限防日后加件/改数值叠成近隐身），脱下任一件即时
	// 按剩余件重算、整套脱下恢复 1.0。死亡卸装同样经本事件
	// 复位。写入潜行组件装备修正口（其 0.5~1.0 硬守卫更宽，
	// 不冲突），与姿态倍率连乘后再与光源倍率连乘、感染者
	// 侧总钳制 0.25~1.90 不变（蹲伏静止 0.35x整套 0.727
	// 约 0.255，仍在总下限之上，见 Docs/CamoSet.md）。
	if (Stealth && Equipment)
	{
		float CamoMultiplier = 1.0f;
		if (Equipment->GetEquippedItemId(ELDArmorSlot::Head)
			== FName(TEXT("CamoCap")))
		{
			CamoMultiplier *= 0.93f;
		}
		if (Equipment->GetEquippedItemId(ELDArmorSlot::Body)
			== FName(TEXT("CamoJacket")))
		{
			CamoMultiplier *= 0.85f;
		}
		if (Equipment->GetEquippedItemId(ELDArmorSlot::Legs)
			== FName(TEXT("CamoPants")))
		{
			CamoMultiplier *= 0.92f;
		}
		Stealth->SetEquipmentPerceptionMultiplier(
			FMath::Clamp(CamoMultiplier, 0.65f, 1.0f));
	}
	// 成就「护甲套」：装备变更（穿/卸/替换/损坏自动卸/读档恢复）
	// 后报当前已装备件数，三槽集齐解锁；件数回落无操作、已解锁
	// 不撤销（成就组件内判定）。读档恢复时若已集齐会解锁并弹
	// Toast——旧档无成就数据时属首次确认集齐，可接受。
	if (Achievement && Equipment)
	{
		Achievement->NotifyArmorEquipped(Equipment->GetEquippedCount());
	}
}

void ALDPlayerCharacter::HandleInfectionStageForAchievement(
	ELDInfectionStage OldStage, ELDInfectionStage NewStage)
{
	// 死亡 ResetForRespawn 清零也会触发阶段变化：转发前查存活，
	// 死亡清零那次不转发，防死亡算「脱离感染」治愈。
	if (!Achievement) return;
	if (Survival && !Survival->IsAlive()) return;
	Achievement->NotifyInfectionStageChanged(OldStage, NewStage);
}

void ALDPlayerCharacter::HandleFragmentCollectedForAchievement(
	FName /*FragmentId*/, int32 TotalCollected)
{
	if (Achievement) Achievement->NotifyFragmentCollected(TotalCollected);
}

void ALDPlayerCharacter::HandleArmorBrokenForFeedback(ELDArmorSlot /*Slot*/,
	FName ItemId)
{
	// 损坏音：复用音频目录 CombatHit 槽（不新增槽位，免同步
	// Audio README/导入脚本约定），降调成碎裂感与普通命中区分；
	// 废铁套低沉金属碎裂、皮革套居中的皮革撕裂、布衣套高一点
	// 的撕裂感、防辐射服居中的密封层破裂感；迷彩套是布面缝制，
	// 与布衣套同档（高一点的布面撕裂，不走金属档——外套防御
	// 8.5 曾按防御推断误判废铁，Camo 前缀判定已先行排除）。
	// 独立节流键：同一击多件同碎只播一声；资产未导入时管理
	// 器静默不崩。
	if (ULDAudioManager* Audio = ULDAudioManager::Get(this))
	{
		const bool bCamo = IsCamoArmorVisual(ItemId);
		const bool bLeather = !bCamo && IsLeatherArmorVisual(ItemId);
		const bool bHazmat = !bCamo && !bLeather
			&& IsHazmatArmorVisual(ItemId, Equipment);
		const bool bScrap = !bCamo && !bLeather && !bHazmat
			&& IsScrapArmorVisual(ItemId, Equipment);
		Audio->PlayOneShotAtLocation(Audio->Catalog.CombatHit,
			GetActorLocation(), ELDOneShotKind::Combat,
			TEXT("LD_ArmorBroken"),
			bScrap ? 1.0f : (bLeather ? 0.85f : (bHazmat ? 0.85f : 0.75f)),
			bScrap ? 0.6f : (bLeather ? 1.0f : (bHazmat ? 0.9f : 1.25f)));
	}
}

void ALDPlayerCharacter::RefreshArmorVisuals()
{
	// 网格/母材质懒加载一次（引擎内置 Cube + BasicShapeMaterial，
	// 与建造占位/掉落物同口径；加载失败静默，表现件无网格不崩）。
	if (!ArmorVisualBaseMaterial)
	{
		ArmorVisualBaseMaterial = LoadObject<UMaterialInterface>(
			nullptr, TEXT("/Engine/BasicShapes/BasicShapeMaterial.BasicShapeMaterial"));
	}
	// 防辐射服穿戴状态先算一次：专属件（槽下标 1）显隐与
	// 头槽表现件被头罩盖住隐藏都看它。
	const FName BodyWornId = Equipment
		? Equipment->GetEquippedItemId(ELDArmorSlot::Body) : NAME_None;
	const bool bHazmatWorn = !BodyWornId.IsNone()
		&& IsHazmatArmorVisual(BodyWornId, Equipment);
	UStaticMesh* ShapeMeshes[3] = { nullptr, nullptr, nullptr };
	for (int32 i = 0; i < ArmorVisualPieces.Num(); ++i)
	{
		UStaticMeshComponent* Piece = ArmorVisualPieces[i].Get();
		if (!Piece) continue;
		if (!Piece->GetStaticMesh())
		{
			const int32 Shape = ArmorVisualPieceShapes.IsValidIndex(i)
				? FMath::Clamp(ArmorVisualPieceShapes[i], 0, 2)
				: ArmorShapeCube;
			if (!ShapeMeshes[Shape])
			{
				ShapeMeshes[Shape] = LoadObject<UStaticMesh>(nullptr,
					Shape == ArmorShapeSphere
						? TEXT("/Engine/BasicShapes/Sphere.Sphere")
					: Shape == ArmorShapeCylinder
						? TEXT("/Engine/BasicShapes/Cylinder.Cylinder")
						: TEXT("/Engine/BasicShapes/Cube.Cube"));
			}
			if (ShapeMeshes[Shape]) Piece->SetStaticMesh(ShapeMeshes[Shape]);
		}
		// 动态材质实例每件一个、建好复用（只改颜色参数，
		// 不随穿/卸反复建材质；与掉落物色调同写法）。
		while (ArmorVisualMaterials.Num() <= i)
		{
			ArmorVisualMaterials.Add(nullptr);
		}
		if (!ArmorVisualMaterials[i])
		{
			ArmorVisualMaterials[i] = Piece->CreateDynamicMaterialInstance(
				0, ArmorVisualBaseMaterial.Get());
		}

		const int32 SlotIndex = ArmorVisualPieceSlots.IsValidIndex(i)
			? ArmorVisualPieceSlots[i] : -1;
		const FName WornId = (Equipment && SlotIndex >= 0 && SlotIndex < 3)
			? Equipment->GetEquippedItemId(static_cast<ELDArmorSlot>(SlotIndex))
			: NAME_None;
		const int32 PieceKind = ArmorVisualPieceKinds.IsValidIndex(i)
			? ArmorVisualPieceKinds[i] : ArmorPieceCommon;
		// 迷彩/皮革按 Id 前缀优先判定（见 IsCamoArmorVisual/
		// IsLeatherArmorVisual），不落进废铁/防辐射的防御/辐射
		// 推断（迷彩外套防御 8.5 曾误判废铁染锈铁色）。
		const bool bCamo = !WornId.IsNone()
			&& IsCamoArmorVisual(WornId);
		const bool bLeather = !WornId.IsNone() && !bCamo
			&& IsLeatherArmorVisual(WornId);
		const bool bHazmat = SlotIndex == 1 && bHazmatWorn
			&& !bCamo && !bLeather;
		const bool bScrap = !WornId.IsNone() && !bCamo && !bLeather
			&& !bHazmat && IsScrapArmorVisual(WornId, Equipment);
		// 显隐：通用件随该槽穿戴、废铁专属件只随废铁套、皮革
		// 专属件只随皮革套、防辐射服专属件只随防辐射服、迷彩
		// 专属件只随迷彩套（卸下/损坏自动卸下后该槽为空，专属
		// 件随之消失）；穿防辐射服时头罩盖住头槽表现件（数值
		// 仍生效，只藏外观防穿模，迷彩帽同口径被头罩盖住）。
		const bool bKindMatches =
			PieceKind == ArmorPieceScrapOnly ? bScrap
			: PieceKind == ArmorPieceLeatherOnly ? bLeather
			: PieceKind == ArmorPieceCamoOnly ? bCamo
			: (PieceKind == ArmorPieceHazmatOnly
				|| PieceKind == ArmorPieceHazmatDark) ? bHazmat
			: true;
		const bool bShow = !WornId.IsNone() && bKindMatches
			&& !(SlotIndex == 0 && bHazmatWorn);
		Piece->SetVisibility(bShow);
		if (bShow && ArmorVisualMaterials[i])
		{
			const float Shade = ArmorVisualPieceShades.IsValidIndex(i)
				? ArmorVisualPieceShades[i] : 1.f;
			const FLinearColor Color = ArmorVisualColor(
				bCamo, bLeather, bScrap, bHazmat, PieceKind,
				SlotIndex, Shade);
			// BasicShapeMaterial 的颜色参数名为 Color；BaseColor
			// 一并写，母材质换成带 BaseColor 的也生效，无同名
			// 参数时无-op（同掉落物色调口径）。
			ArmorVisualMaterials[i]->SetVectorParameterValue(
				TEXT("Color"), Color);
			ArmorVisualMaterials[i]->SetVectorParameterValue(
				TEXT("BaseColor"), Color);
		}
	}
}

void ALDPlayerCharacter::HandleItemDiscarded(FName ItemId, int32 Count)
{
	SpawnDiscardedDrop(ItemId, Count);
}

void ALDPlayerCharacter::EnsureInputActions()
{
	if (IA_Move) return;
	auto MakeAction = [this](const TCHAR* Name, EInputActionValueType Type)
	{
		UInputAction* Action = NewObject<UInputAction>(this, Name);
		Action->ValueType = Type;
		return Action;
	};
	IA_Move       = MakeAction(TEXT("IA_Move"),       EInputActionValueType::Axis2D);
	IA_Look       = MakeAction(TEXT("IA_Look"),       EInputActionValueType::Axis2D);
	IA_LookX      = MakeAction(TEXT("IA_LookX"),      EInputActionValueType::Axis1D);
	IA_LookY      = MakeAction(TEXT("IA_LookY"),      EInputActionValueType::Axis1D);
	IA_Jump       = MakeAction(TEXT("IA_Jump"),       EInputActionValueType::Boolean);
	IA_Sprint     = MakeAction(TEXT("IA_Sprint"),     EInputActionValueType::Boolean);
	IA_Attack     = MakeAction(TEXT("IA_Attack"),     EInputActionValueType::Boolean);
	IA_Reload     = MakeAction(TEXT("IA_Reload"),     EInputActionValueType::Boolean);
	IA_Interact   = MakeAction(TEXT("IA_Interact"),   EInputActionValueType::Boolean);
	IA_Flashlight = MakeAction(TEXT("IA_Flashlight"), EInputActionValueType::Boolean);
	IA_UseItem    = MakeAction(TEXT("IA_UseItem"),    EInputActionValueType::Boolean);
	IA_Crouch     = MakeAction(TEXT("IA_Crouch"),     EInputActionValueType::Boolean);
	IA_LaunchFlare = MakeAction(TEXT("IA_LaunchFlare"), EInputActionValueType::Boolean);
	IA_ThrowMolotov = MakeAction(TEXT("IA_ThrowMolotov"), EInputActionValueType::Boolean);
	IA_ThrowPipeBomb = MakeAction(TEXT("IA_ThrowPipeBomb"), EInputActionValueType::Boolean);
	IA_ThrowNoiseDecoy = MakeAction(TEXT("IA_ThrowNoiseDecoy"), EInputActionValueType::Boolean);
	IA_SwitchWeapon = MakeAction(TEXT("IA_SwitchWeapon"), EInputActionValueType::Boolean);
	IA_SwitchWeaponPrev = MakeAction(TEXT("IA_SwitchWeaponPrev"), EInputActionValueType::Boolean);
	for (int32 i = 0; i < 8; ++i)
	{
		IA_Hotbar.Add(MakeAction(*FString::Printf(TEXT("IA_Hotbar%d"), i),
			EInputActionValueType::Boolean));
	}
}

void ALDPlayerCharacter::EnsureMappingContext()
{
	EnsureInputActions();
	if (!InputContext)
	{
		InputContext = NewObject<UInputMappingContext>(this, TEXT("IMC_LastDawn"));
		auto Map = [this](UInputAction* Action, FKey Key, bool bNegate, bool bSwizzle)
		{
			FEnhancedActionKeyMapping& Mapping = InputContext->MapKey(Action, Key);
			if (bSwizzle) Mapping.Modifiers.Add(NewObject<UInputModifierSwizzleAxis>(InputContext));
			if (bNegate)  Mapping.Modifiers.Add(NewObject<UInputModifierNegate>(InputContext));
		};
		// 移动：W/S 走 Y 轴（Swizzle），A/D 走 X 轴；手柄左摇杆直通
		Map(IA_Move, EKeys::W, false, true);
		Map(IA_Move, EKeys::S, true,  true);
		Map(IA_Move, EKeys::D, false, false);
		Map(IA_Move, EKeys::A, true,  false);
		Map(IA_Move, EKeys::Gamepad_Left2D, false, false);
		// 视角：鼠标 X/Y 分轴（LookY 取反与旧轴映射一致），手柄右摇杆 2D
		Map(IA_LookX, EKeys::MouseX, false, false);
		Map(IA_LookY, EKeys::MouseY, true,  false);
		Map(IA_Look,  EKeys::Gamepad_Right2D, false, false);
		Map(IA_Jump,       EKeys::SpaceBar, false, false);
		Map(IA_Jump,       EKeys::Gamepad_FaceButton_Bottom, false, false);
		Map(IA_Sprint,     EKeys::LeftShift, false, false);
		Map(IA_Sprint,     EKeys::Gamepad_LeftThumbstick, false, false);
		Map(IA_Attack,     EKeys::LeftMouseButton, false, false);
		Map(IA_Attack,     EKeys::Gamepad_RightTrigger, false, false);
		Map(IA_Reload,     EKeys::R, false, false);
		Map(IA_Reload,     EKeys::Gamepad_FaceButton_Left, false, false);
		Map(IA_Interact,   EKeys::E, false, false);
		Map(IA_Interact,   EKeys::Gamepad_FaceButton_Right, false, false);
		Map(IA_Flashlight, EKeys::F, false, false);
		Map(IA_UseItem,    EKeys::Q, false, false);
		// 蹲伏切换（点按切换、非按住）：Ctrl 与 C 双键 +
		// 手柄右摇杆按下；触屏走 HUD 常驻次级钮不经此路。
		Map(IA_Crouch,     EKeys::LeftControl, false, false);
		Map(IA_Crouch,     EKeys::C, false, false);
		Map(IA_Crouch,     EKeys::Gamepad_RightThumbstick, false, false);
		// 照明弹：T 键（F=手电、Q=使用快捷栏物品已占用；
		// 触屏走 HUD 常驻照明弹钮）
		Map(IA_LaunchFlare, EKeys::T, false, false);
		// 投掷物：G=燃烧瓶 / H=土制手雷（触屏走 HUD 常驻
		// 投掷钮，同一 TryThrowThrowable 入口；手柄肩键已
		// 占切枪，无空闲肩键不硬绑）
		Map(IA_ThrowMolotov, EKeys::G, false, false);
		Map(IA_ThrowPipeBomb, EKeys::H, false, false);
		// 噪音诱饵：V=锈铃罐（G/H 投掷物、T 照明弹已占用，
		// V 未占用；触屏走 HUD 常驻锈铃罐钮，同一
		// TryThrowNoiseDecoy 入口；手柄无空闲肩键不硬绑）
		Map(IA_ThrowNoiseDecoy, EKeys::V, false, false);
		// 切枪：Tab/滚轮下/手柄右肩键=下一把，滚轮上/手柄
		// 左肩键=上一把（1-8 已占物品栏、Q 已占使用物品，
		// 均不占用；触屏走 HUD 常驻切枪钮）。
		Map(IA_SwitchWeapon, EKeys::Tab, false, false);
		Map(IA_SwitchWeapon, EKeys::MouseWheelDown, false, false);
		Map(IA_SwitchWeapon, EKeys::Gamepad_RightShoulder, false, false);
		Map(IA_SwitchWeaponPrev, EKeys::MouseWheelUp, false, false);
		Map(IA_SwitchWeaponPrev, EKeys::Gamepad_LeftShoulder, false, false);
		const FKey HotbarKeys[8] = { EKeys::One, EKeys::Two, EKeys::Three, EKeys::Four,
			EKeys::Five, EKeys::Six, EKeys::Seven, EKeys::Eight };
		for (int32 i = 0; i < 8; ++i) Map(IA_Hotbar[i], HotbarKeys[i], false, false);
	}
	if (bMappingContextAdded) return;
	if (APlayerController* PC = Cast<APlayerController>(Controller))
	{
		if (ULocalPlayer* LP = PC->GetLocalPlayer())
		{
			if (UEnhancedInputLocalPlayerSubsystem* Sub =
				ULocalPlayer::GetSubsystem<UEnhancedInputLocalPlayerSubsystem>(LP))
			{
				Sub->AddMappingContext(InputContext, 0);
				bMappingContextAdded = true;
			}
		}
	}
}

void ALDPlayerCharacter::SetupPlayerInputComponent(UInputComponent* PlayerInputComponent)
{
	Super::SetupPlayerInputComponent(PlayerInputComponent);
	EnsureMappingContext();
	UEnhancedInputComponent* EIC = Cast<UEnhancedInputComponent>(PlayerInputComponent);
	if (!EIC) return; // DefaultInput.ini 已指向 EnhancedInputComponent；触屏 HUD 不受影响
	EIC->BindAction(IA_Move,   ETriggerEvent::Triggered, this, &ALDPlayerCharacter::OnMoveInput);
	EIC->BindAction(IA_Look,   ETriggerEvent::Triggered, this, &ALDPlayerCharacter::OnLookInput);
	EIC->BindAction(IA_LookX,  ETriggerEvent::Triggered, this, &ALDPlayerCharacter::OnLookXInput);
	EIC->BindAction(IA_LookY,  ETriggerEvent::Triggered, this, &ALDPlayerCharacter::OnLookYInput);
	EIC->BindAction(IA_Jump,   ETriggerEvent::Started,   this, &ALDPlayerCharacter::Jump); // 覆写：攀爬中蹬离
	EIC->BindAction(IA_Jump,   ETriggerEvent::Completed, this, &ACharacter::StopJumping);
	EIC->BindAction(IA_Sprint, ETriggerEvent::Started,   this, &ALDPlayerCharacter::StartSprint);
	EIC->BindAction(IA_Sprint, ETriggerEvent::Completed, this, &ALDPlayerCharacter::StopSprint);
	// 键鼠 Shift/手柄疾跑键屏息注入：与疾跑并行广播物理按住
	// 状态，ULDScopeWidget 镜内认作屏息、镜外忽略（触屏疾跑
	// 钮屏息走 HUD 转发，不经此处）。蹲伏/攀爬中 StartSprint
	// 虽不疾跑，本广播照发，蹲伏开镜屏息不受影响。
	EIC->BindAction(IA_Sprint, ETriggerEvent::Started,   this, &ALDPlayerCharacter::OnSprintKeyPressed);
	EIC->BindAction(IA_Sprint, ETriggerEvent::Completed, this, &ALDPlayerCharacter::OnSprintKeyReleased);
	EIC->BindAction(IA_Attack, ETriggerEvent::Started,   this, &ALDPlayerCharacter::Attack);
	EIC->BindAction(IA_Attack, ETriggerEvent::Completed, this, &ALDPlayerCharacter::ReleaseAttack);
	EIC->BindAction(IA_Reload,     ETriggerEvent::Started, this, &ALDPlayerCharacter::Reload);
	EIC->BindAction(IA_Interact,   ETriggerEvent::Started, this, &ALDPlayerCharacter::Interact);
	EIC->BindAction(IA_Flashlight, ETriggerEvent::Started, this, &ALDPlayerCharacter::ToggleFlashlight);
	EIC->BindAction(IA_UseItem,    ETriggerEvent::Started, this, &ALDPlayerCharacter::UseSelectedItem);
	EIC->BindAction(IA_Crouch,     ETriggerEvent::Started, this, &ALDPlayerCharacter::ToggleCrouchInput);
	EIC->BindAction(IA_LaunchFlare, ETriggerEvent::Started, this, &ALDPlayerCharacter::TryLaunchFlareInput);
	EIC->BindAction(IA_ThrowMolotov, ETriggerEvent::Started, this, &ALDPlayerCharacter::TryThrowMolotovInput);
	EIC->BindAction(IA_ThrowPipeBomb, ETriggerEvent::Started, this, &ALDPlayerCharacter::TryThrowPipeBombInput);
	EIC->BindAction(IA_ThrowNoiseDecoy, ETriggerEvent::Started, this, &ALDPlayerCharacter::TryThrowNoiseDecoyInput);
	EIC->BindAction(IA_SwitchWeapon, ETriggerEvent::Started, this, &ALDPlayerCharacter::SwitchWeaponNextInput);
	EIC->BindAction(IA_SwitchWeaponPrev, ETriggerEvent::Started, this, &ALDPlayerCharacter::SwitchWeaponPrevInput);
	// 物品栏 1-8（屏幕中间正下方 hotbar，与触屏点选同一 SelectHotbar）
	EIC->BindAction(IA_Hotbar[0], ETriggerEvent::Started, this, &ALDPlayerCharacter::SelectHotbar0);
	EIC->BindAction(IA_Hotbar[1], ETriggerEvent::Started, this, &ALDPlayerCharacter::SelectHotbar1);
	EIC->BindAction(IA_Hotbar[2], ETriggerEvent::Started, this, &ALDPlayerCharacter::SelectHotbar2);
	EIC->BindAction(IA_Hotbar[3], ETriggerEvent::Started, this, &ALDPlayerCharacter::SelectHotbar3);
	EIC->BindAction(IA_Hotbar[4], ETriggerEvent::Started, this, &ALDPlayerCharacter::SelectHotbar4);
	EIC->BindAction(IA_Hotbar[5], ETriggerEvent::Started, this, &ALDPlayerCharacter::SelectHotbar5);
	EIC->BindAction(IA_Hotbar[6], ETriggerEvent::Started, this, &ALDPlayerCharacter::SelectHotbar6);
	EIC->BindAction(IA_Hotbar[7], ETriggerEvent::Started, this, &ALDPlayerCharacter::SelectHotbar7);
}

void ALDPlayerCharacter::OnMoveInput(const FInputActionValue& Value)
{
	const FVector2D Axis = Value.Get<FVector2D>();
	MoveForward(Axis.Y);
	MoveRight(Axis.X);
}
void ALDPlayerCharacter::OnLookInput(const FInputActionValue& Value)
{
	const FVector2D Axis = Value.Get<FVector2D>();
	Turn(Axis.X * 2.5f);
	LookUp(Axis.Y * 2.5f);
}
void ALDPlayerCharacter::OnLookXInput(const FInputActionValue& Value) { Turn(Value.Get<float>()); }
void ALDPlayerCharacter::OnLookYInput(const FInputActionValue& Value) { LookUp(Value.Get<float>()); }
void ALDPlayerCharacter::UseSelectedItem()
{
	if (!InventoryComp) return;
	// 使用被伤势预判拦截（骨折需夹板/已恢复期不消耗）时
	// 背包留下具体原因：错误音 + Toast Normal 说明，不静默
	// 吞按键；其余失败（空格/不可用）保持既有静默口径。
	if (InventoryComp->UseSelectedHotbarItem())
	{
		// 涂层剂等带成功文案的使用：Toast Normal 报结果
		// （如「已涂毒涂层（12 击）」）；普通消耗品无文案静默。
		if (!InventoryComp->GetLastUseSuccessMessage().IsEmpty())
		{
			ShowActionFeedback(InventoryComp->GetLastUseSuccessMessage(), true);
		}
	}
	else if (!InventoryComp->GetLastUseFailureMessage().IsEmpty())
	{
		ShowActionFeedback(InventoryComp->GetLastUseFailureMessage(), false);
	}
}
void ALDPlayerCharacter::SelectHotbar0() { if (InventoryComp) InventoryComp->SelectHotbar(0); }
void ALDPlayerCharacter::SelectHotbar1() { if (InventoryComp) InventoryComp->SelectHotbar(1); }
void ALDPlayerCharacter::SelectHotbar2() { if (InventoryComp) InventoryComp->SelectHotbar(2); }
void ALDPlayerCharacter::SelectHotbar3() { if (InventoryComp) InventoryComp->SelectHotbar(3); }
void ALDPlayerCharacter::SelectHotbar4() { if (InventoryComp) InventoryComp->SelectHotbar(4); }
void ALDPlayerCharacter::SelectHotbar5() { if (InventoryComp) InventoryComp->SelectHotbar(5); }
void ALDPlayerCharacter::SelectHotbar6() { if (InventoryComp) InventoryComp->SelectHotbar(6); }
void ALDPlayerCharacter::SelectHotbar7() { if (InventoryComp) InventoryComp->SelectHotbar(7); }

void ALDPlayerCharacter::Tick(float DeltaSeconds)
{
	Super::Tick(DeltaSeconds);
	UCharacterMovementComponent* Move = GetCharacterMovement();
	// 坠落跟踪：只在下落模式记顶点高度/峰值下落速度，
	// Landed 消费结算；切到非下落（落地已消费/抓梯/骑乘/
	// 传送）即清，不新增 Tick、均衡档零感知负载。
	if (Move && Move->MovementMode == EMovementMode::MOVE_Falling)
	{
		const float CurrentZ = GetActorLocation().Z;
		if (!bFallTracking)
		{
			bFallTracking = true;
			FallApexZ = CurrentZ;
			FallPeakDownwardSpeed = 0.f;
		}
		FallApexZ = FMath::Max(FallApexZ, CurrentZ);
		FallPeakDownwardSpeed = FMath::Max(FallPeakDownwardSpeed,
			-Move->Velocity.Z);
	}
	else if (bFallTracking)
	{
		bFallTracking = false;
		FallPeakDownwardSpeed = 0.f;
	}
	const bool bMoving = GetVelocity().Size2D() > 10.f;
	if (bSprinting && bMoving && Survival)
	{
		if (!Survival->DrainStamina(SprintStaminaPerSec * DeltaSeconds))
		{
			bSprinting = false;
		}
	}
	// 感染重度移速惩罚与疾跑相乘（Tick 本就每帧写 MaxWalkSpeed，
	// 查询倍率零额外开销；非重度恒 1.0）。涉水倍率同处连乘
	// （ALDWaterVolume 按水深分档注入浅 0.75/深 0.5，出水 1.0）。
	// 蹲伏同处合成：蹲行 = 步行速度 x 蹲伏倍率（0.45），
	// 疾跑在蹲伏中无效（ToggleCrouch 清疾跑、StartSprint
	// 守卫）；MaxWalkSpeedCrouched 同步写同一合成值，引擎
	// 蹲伏态取它、站立态取 MaxWalkSpeed，两处不漂移。
	const float InfectionSpeedScale = Infection ? Infection->GetMoveSpeedMultiplier() : 1.f;
	// 伤势移速惩罚（骨折未处理 x0.55、恢复期随进度回升）与
	// 感染/涉水同处连乘，含蹲伏合成值；疾跑维持处顺带判
	// CanSprint：疾跑中骨折触发（或恢复期前段）立即停跑，
	// 不等玩家松开疾跑钮（StartSprint/SetSprinting 守卫防
	// 新起跑，此处防已在跑）。
	const float WoundSpeedScale = Wound ? Wound->GetMoveSpeedMultiplier() : 1.f;
	// 寒潮移速惩罚（露天按强度插值到 0.92、避风/篝火/非
	// 寒潮恒 1，组件侧判定）与感染/伤势/涉水同处连乘，
	// 含蹲伏合成值（口径一致，见 Docs/ColdSnap.md 接线点 2）
	const float ColdSnapSpeedScale = ColdSnap ? ColdSnap->GetMoveSpeedMultiplier() : 1.f;
	if (bSprinting && Wound && !Wound->CanSprint())
	{
		bSprinting = false;
	}
	const bool bCrouchingNow = Stealth && Stealth->IsCrouching();
	const float BaseSpeed = bCrouchingNow
		? WalkSpeed * Stealth->GetMoveSpeedMultiplier()
		: (bSprinting ? SprintSpeed : WalkSpeed);
	Move->MaxWalkSpeed = BaseSpeed * InfectionSpeedScale * WoundSpeedScale
		* ColdSnapSpeedScale * WadingSpeedMultiplier;
	Move->MaxWalkSpeedCrouched = WalkSpeed
		* (Stealth ? Stealth->GetMoveSpeedMultiplier() : 0.45f)
		* InfectionSpeedScale * WoundSpeedScale * ColdSnapSpeedScale
		* WadingSpeedMultiplier;
}

void ALDPlayerCharacter::MoveForward(float Value)
{
	if (IsZiplining())
	{
		return; // 滑索中摇杆不改速（速度由坡度决定，防逆索爬回）
	}
	if (IsClimbing())
	{
		// 攀爬中前后轴改升降轴（摇杆上下/W/S 上下梯）：
		// 只记轴+时间戳，攀爬定时器读轴写速度；Value 为 0
		// 的喂入（摇杆回中仍激活）同样刷新，轴归零悬停
		ClimbInputAxis = FMath::Clamp(Value, -1.f, 1.f);
		LastClimbInputTimeSeconds =
			GetWorld() ? GetWorld()->GetTimeSeconds() : 0.0;
		return;
	}
	if (Controller && Value != 0.f)
	{
		const FRotator YawRot(0.f, Controller->GetControlRotation().Yaw, 0.f);
		AddMovementInput(FRotationMatrix(YawRot).GetUnitAxis(EAxis::X), Value);
	}
}
void ALDPlayerCharacter::MoveRight(float Value)
{
	if (IsZiplining())
	{
		return; // 滑索中横轴忽略（贴线校正钳回索下）
	}
	if (IsClimbing())
	{
		return; // 攀爬中横轴忽略（贴靠面横向钳制，防滑出梯宽）
	}
	if (Controller && Value != 0.f)
	{
		const FRotator YawRot(0.f, Controller->GetControlRotation().Yaw, 0.f);
		AddMovementInput(FRotationMatrix(YawRot).GetUnitAxis(EAxis::Y), Value);
	}
}
void ALDPlayerCharacter::Turn(float Value)   { AddControllerYawInput(Value); }
void ALDPlayerCharacter::LookUp(float Value) { AddControllerPitchInput(Value); }
void ALDPlayerCharacter::StartSprint()
{
	if (IsClimbing() || IsZiplining()) return; // 攀爬/滑索中不疾跑（速度恒定/坡度决定）
	// 骨折未处理/恢复期前段禁疾跑（伤势组件判定）；恢复
	// 过半后需重新按疾跑，不自动窜出（同蹲伏口径）。
	if (Wound && !Wound->CanSprint()) return;
	// 蹲伏中不疾跑（潜行与疾跑互斥；站起后需重新按疾跑，
	// 防按住疾跑蹲下再站起自动窜出去惊动感染者）
	if (!IsCrouching()) bSprinting = true;
}
void ALDPlayerCharacter::StopSprint()  { bSprinting = false; }
void ALDPlayerCharacter::OnSprintKeyPressed()
{
	OnSprintKeyHeldChanged.Broadcast(true);
}
void ALDPlayerCharacter::OnSprintKeyReleased()
{
	OnSprintKeyHeldChanged.Broadcast(false);
}
void ALDPlayerCharacter::SetSprinting(bool bSprint)
{
	// 触屏疾跑钮同守卫：骨折禁疾跑时按住也不起跑（松开
	// bSprint=false 照常清状态）。
	bSprinting = bSprint && !IsCrouching() && !IsClimbing() && !IsZiplining()
		&& (!Wound || Wound->CanSprint());
}
bool ALDPlayerCharacter::IsCrouching() const
{
	return Stealth && Stealth->IsCrouching();
}
bool ALDPlayerCharacter::ToggleCrouch()
{
	if (IsClimbing() || IsZiplining()) return false; // 攀爬/滑索中不蹲伏（HUD 另给具体提示）
	if (!Stealth) return false;
	// 骑乘中移动被禁用（MOVE_None，摩托侧 DisableMovement）：
	// 不切换蹲伏，防胶囊在车上收缩、下车姿态错乱；HUD
	// 骑乘时亦忽略蹲伏钮点按，键鼠此处静默无动作。
	if (UCharacterMovementComponent* Move = GetCharacterMovement())
	{
		if (Move->MovementMode == EMovementMode::MOVE_None) return false;
	}
	const bool bWasCrouching = Stealth->IsCrouching();
	if (!Stealth->ToggleCrouch())
	{
		return false; // 站起被头顶遮挡挡下，保持蹲伏
	}
	if (!bWasCrouching)
	{
		bSprinting = false; // 进入蹲伏清疾跑（体力不再扣）
	}
	return true;
}
void ALDPlayerCharacter::ToggleCrouchInput() { ToggleCrouch(); }
// ---- 攀爬（2027-01-01，World/LDClimbable）----
// 状态机口径见头文件攀爬段。移动方式选型：CharacterMovement
// MOVE_Flying（无重力、胶囊碰撞照常）+ 仅攀爬期间 20Hz
// 定时器写 Velocity（升降轴 + 贴靠面校正），CMC 逐帧积分
// 平滑；不用 MOVE_Custom 手动挪 Actor（20Hz 步进相机抖动），
// 也不新增常驻 Tick（主角既有 Tick 只合成步行 MaxWalkSpeed，
// 攀爬中飞行模式不取它）。脱离即清定时器，非攀爬零负载。
void ALDPlayerCharacter::BroadcastClimbState()
{
	OnClimbStateChanged.Broadcast(IsClimbing(), CanClimb());
}

ALDClimbable* ALDPlayerCharacter::GetNearestNearbyClimbable() const
{
	ALDClimbable* Best = nullptr;
	float BestDistSq = 1.0e30f;
	for (const TWeakObjectPtr<ALDClimbable>& Weak : NearbyClimbables)
	{
		if (ALDClimbable* Candidate = Weak.Get())
		{
			const float DistSq = FVector::DistSquared2D(
				GetActorLocation(), Candidate->GetActorLocation());
			if (DistSq < BestDistSq)
			{
				BestDistSq = DistSq;
				Best = Candidate;
			}
		}
	}
	return Best;
}

void ALDPlayerCharacter::NotifyClimbableProximity(
	ALDClimbable* Climbable, bool bEntered)
{
	if (!Climbable)
	{
		return;
	}
	const TWeakObjectPtr<ALDClimbable> Weak(Climbable);
	if (bEntered)
	{
		NearbyClimbables.AddUnique(Weak);
	}
	else
	{
		NearbyClimbables.Remove(Weak);
	}
	BroadcastClimbState();
}

bool ALDPlayerCharacter::CanClimb() const
{
	if (IsClimbing() || IsZiplining() || (Survival && !Survival->IsAlive()))
	{
		return false;
	}
	if (UCharacterMovementComponent* Move = GetCharacterMovement())
	{
		if (Move->MovementMode == EMovementMode::MOVE_None)
		{
			return false; // 骑乘中移动被禁用，不上梯
		}
	}
	return GetNearestNearbyClimbable() != nullptr;
}

bool ALDPlayerCharacter::TryToggleClimb()
{
	if (IsClimbing())
	{
		StopClimbing(); // 再按攀爬钮脱离下落
		return true;
	}
	return TryStartClimbing(nullptr);
}

bool ALDPlayerCharacter::TryStartClimbing(ALDClimbable* Target)
{
	if (IsClimbing() || IsZiplining() || (Survival && !Survival->IsAlive()))
	{
		return false;
	}
	UCharacterMovementComponent* Move = GetCharacterMovement();
	if (!Move || Move->MovementMode == EMovementMode::MOVE_None)
	{
		return false; // 骑乘中不上梯（先下车）
	}
	if (!Target)
	{
		Target = GetNearestNearbyClimbable();
	}
	if (!Target)
	{
		return false;
	}
	// 距离校验：玩家中心到攀爬贴靠段的水平距离。触发盒
	// 登记范围约 192cm 内，射线命中可达 350cm，超过 240
	// 拒绝上梯防隔空瞬移贴墙（HUD/Interact 据此提示走近）。
	const FTransform& TargetTransform = Target->GetActorTransform();
	const FVector Local = TargetTransform.InverseTransformPosition(
		GetActorLocation());
	const float HalfWidth = Target->GetEffectiveWidthCm() * 0.5f;
	const float ClampedY = FMath::Clamp(Local.Y, -HalfWidth, HalfWidth);
	const float DistToSegment = FMath::Sqrt(
		FMath::Square(Local.X - Target->StandOffCm)
		+ FMath::Square(Local.Y - ClampedY));
	if (Local.X < -40.f || DistToSegment > 240.f)
	{
		return false; // 在墙后或太远
	}
	// 蹲伏中上梯先站起（胶囊半高口径统一）；头顶被挡站不
	// 起来则拒绝，不带着蹲伏胶囊爬（翻越落点按站立算）
	if (IsCrouching() && !ToggleCrouch())
	{
		return false;
	}
	if (!Target->TryBeginClimb(this))
	{
		return false; // 已被占用（单人游戏不应发生，守卫兜底）
	}
	ActiveClimbable = Target;
	bPendingClimbDetachFall = false; // 重新抓梯，旧脱离标记作废
	bPendingZiplineDetachFall = false;
	bSprinting = false;
	ClimbInputAxis = 0.f;
	LastClimbInputTimeSeconds = -100.0;
	ClimbLastHealth = Survival ? Survival->Health : 0.f;
	LastClimbTopBlockedToastTime = -100.0;

	// 贴靠吸附：XY 贴到攀爬面 StandOff 处、横向钳进面宽，
	// Z 保持当前高度钳进 [地面中心, 顶部翻越触发]——地面
	// 上梯从底部起爬，平台边缘上梯从顶部起爬下行，同一
	// 入口双向可用。吸附距离已被上方 240 上限约束。
	const float HalfHeight = GetCapsuleComponent()
		? GetCapsuleComponent()->GetScaledCapsuleHalfHeight() : 96.f;
	const float TopTriggerZ = Target->GetEffectiveHeightCm() + 30.f;
	const FVector SnapLocal(Target->StandOffCm, ClampedY,
		FMath::Clamp(Local.Z, HalfHeight, TopTriggerZ));
	SetActorLocation(TargetTransform.TransformPosition(SnapLocal),
		false, nullptr, ETeleportType::TeleportPhysics);
	// 面朝攀爬面（-X 局部）：攀爬中关控制器朝向与移动朝向，
	// 相机仍自由转（CameraBoom 走控制旋转不受影响）
	bClimbSavedUseControllerRotationYaw = bUseControllerRotationYaw;
	bClimbSavedOrientRotationToMovement = Move->bOrientRotationToMovement;
	bUseControllerRotationYaw = false;
	Move->bOrientRotationToMovement = false;
	SetActorRotation(FRotator(0.f,
		Target->GetActorRotation().Yaw + 180.f, 0.f));
	Move->SetMovementMode(EMovementMode::MOVE_Flying);
	Move->MaxFlySpeed = FMath::Max(Target->ClimbSpeedCmPerSec, 60.f);
	Move->Velocity = FVector::ZeroVector;
	if (UWorld* World = GetWorld())
	{
		World->GetTimerManager().SetTimer(ClimbTimer, this,
			&ALDPlayerCharacter::UpdateClimbing, 0.05f, true);
	}
	BroadcastClimbState();
	return true;
}

void ALDPlayerCharacter::StopClimbing()
{
	UWorld* World = GetWorld();
	const bool bTimerActive = World
		&& World->GetTimerManager().IsTimerActive(ClimbTimer);
	if (!ActiveClimbable.IsValid() && !bTimerActive)
	{
		return; // 未攀爬无动作（死亡/读档无条件调用安全）
	}
	ALDClimbable* Climbable = ActiveClimbable.Get();
	ActiveClimbable.Reset();
	ClimbInputAxis = 0.f;
	if (World)
	{
		World->GetTimerManager().ClearTimer(ClimbTimer);
	}
	// 恢复朝向口径与步行模式；速度保留（脱离下落/受击
	// 击退都靠它，翻越/落地路径在调用后自行清零）
	bUseControllerRotationYaw = bClimbSavedUseControllerRotationYaw;
	if (UCharacterMovementComponent* Move = GetCharacterMovement())
	{
		Move->bOrientRotationToMovement =
			bClimbSavedOrientRotationToMovement;
		if (Move->MovementMode == EMovementMode::MOVE_Flying)
		{
			Move->SetMovementMode(EMovementMode::MOVE_Walking);
		}
	}
	// 坠落口径：脱离当刻脚下 160cm 内无地面 = 中途脱离/
	// 蹬离的受控下落，落地结算放宽安全高度；翻越落平台、
	// 下行到底脱离时地面就在脚下，不置位（本就零落差）。
	// 只在脱离这一刻打一条射线，无常驻开销；地面判定走
	// Visibility 通道与丢弃贴地同口径，查不到按受控下落
	// 处理（多放宽 100cm 一次，不误伤）。
	if (Climbable && World)
	{
		const float HalfHeight = GetCapsuleComponent()
			? GetCapsuleComponent()->GetScaledCapsuleHalfHeight() : 96.f;
		const FVector Feet = GetActorLocation()
			- FVector(0.f, 0.f, HalfHeight);
		FCollisionQueryParams GroundParams;
		GroundParams.AddIgnoredActor(this);
		GroundParams.AddIgnoredActor(Climbable);
		FHitResult GroundHit;
		bPendingClimbDetachFall = !World->LineTraceSingleByChannel(
			GroundHit, Feet + FVector(0.f, 0.f, 10.f),
			Feet - FVector(0.f, 0.f, 160.f),
			ECC_Visibility, GroundParams);
	}
	if (Climbable)
	{
		Climbable->EndClimb(this);
	}
	BroadcastClimbState();
}

void ALDPlayerCharacter::Jump()
{
	if (ALDZipline* Zipline = ActiveZipline.Get())
	{
		// 滑索中跳跃=中途跳下：保留滑行动量（水平分量全留、
		// 竖直改上抛）脱离索线，落点自己选；坠落结算走
		// Landed 受控脱离口径（StopZiplining 已置标记）
		const FVector Direction = Zipline->GetRideDirection();
		const float Speed = ZiplineSpeedCmPerSec;
		StopZiplining();
		LaunchCharacter(FVector(Direction.X, Direction.Y, 0.f) * Speed
			+ FVector(0.f, 0.f, 420.f), true, true);
		return;
	}
	if (ALDClimbable* Climbable = ActiveClimbable.Get())
	{
		// 攀爬中跳跃=蹬离：外法线方向推出 + 上抛，脱离后
		// LaunchCharacter 切下落模式（跳下梯子/蹬墙逃生）
		const FVector Outward = Climbable->GetActorForwardVector();
		StopClimbing();
		LaunchCharacter(Outward * 380.f + FVector(0.f, 0.f, 520.f),
			true, true);
		return;
	}
	Super::Jump();
}

void ALDPlayerCharacter::ShowFallDamageToast(float FinalDamage)
{
	const FString Text = FString::Printf(TEXT("摔伤了（-%d）"),
		FMath::Max(1, FMath::RoundToInt(FinalDamage)));
	if (APlayerController* PC = Cast<APlayerController>(GetController()))
	{
		if (ALDHUD* HUD = Cast<ALDHUD>(PC->GetHUD()))
		{
			if (HUD->TouchHUD)
			{
				HUD->TouchHUD->ShowToast(FText::FromString(Text));
				return;
			}
		}
	}
	UE_LOG(LogTemp, Log, TEXT("[LastDawn][Fall] %s"), *Text);
}

void ALDPlayerCharacter::Landed(const FHitResult& Hit)
{
	Super::Landed(Hit);
	// 先消费跟踪状态再结算：扣血可能同步广播死亡（死亡处理
	// 里 StopClimbing 等路径再入本类），状态已清不串话。
	const bool bWasTracking = bFallTracking;
	const float ApexZ = FallApexZ;
	const float PeakDownwardSpeed = FallPeakDownwardSpeed;
	const bool bFromClimbDetach = bPendingClimbDetachFall;
	const bool bFromZiplineDetach = bPendingZiplineDetachFall;
	bFallTracking = false;
	FallPeakDownwardSpeed = 0.f;
	bPendingClimbDetachFall = false;
	bPendingZiplineDetachFall = false;
	if (!Survival || !Survival->IsAlive())
	{
		return; // 已死亡落地（尸体坠落）不重复结算
	}
	UCharacterMovementComponent* Move = GetCharacterMovement();
	// 有效落差取两口径较大者：顶点落差（Tick 跟踪）与落地
	// 速度等效高度 v^2/2g（Landed 时速度可能已被 CMC 清零，
	// 故速度取 Tick 峰值与当前值较大者）。击退上抛/蹬离
	// 上抛的顶点都计入，与实际冲击一致；同层跳跃顶点约
	// 196cm < 安全高度，恒零伤。
	const float ApexDropCm = bWasTracking
		? FMath::Max(ApexZ - GetActorLocation().Z, 0.f) : 0.f;
	const float ImpactSpeed = FMath::Max(PeakDownwardSpeed,
		FMath::Max(-GetVelocity().Z, 0.f));
	float GravityCmPerSecSq = Move
		? FMath::Abs(Move->GetGravityZ()) : 980.f;
	if (GravityCmPerSecSq < 1.f)
	{
		GravityCmPerSecSq = 980.f; // 重力被蓝图关掉时退回标准值防除零
	}
	const float SpeedHeightCm = ImpactSpeed * ImpactSpeed
		/ (2.f * GravityCmPerSecSq);
	const float FallHeightCm = FMath::Max(ApexDropCm, SpeedHeightCm);
	const float SafeHeightCm = FMath::Max(FallSafeHeightCm, 0.f)
		+ (bFromClimbDetach ? FMath::Max(ClimbDetachSafeBonusCm, 0.f) : 0.f)
		+ (bFromZiplineDetach ? FMath::Max(ZiplineDetachSafeBonusCm, 0.f) : 0.f);
	if (FallHeightCm <= SafeHeightCm)
	{
		return; // 安全高度内零伤、不掷骨折骰
	}
	// 涉水减伤：查水域共享涉水状态（入水登记即刷一拍，但
	// 高速穿过浅水层落地时分档可能还没更新，故涉水移速
	// 倍率作兜底判据：<=0.6 按深水、<1 按浅水）。已知
	// 局限：分档与倍率都滞后时本次按干地结算，不做落地
	// 射线查水面（水域盒无碰撞、射线查不到）。
	ELDWadingDepth WadingDepth = ALDWaterVolume::GetPlayerWadingDepth(this);
	if (WadingDepth == ELDWadingDepth::None && IsWading())
	{
		WadingDepth = WadingSpeedMultiplier <= 0.6f
			? ELDWadingDepth::Deep : ELDWadingDepth::Shallow;
	}
	const float WaterMultiplier = WadingDepth == ELDWadingDepth::Deep
		? FMath::Clamp(FallDeepWaterMultiplier, 0.f, 1.f)
		: WadingDepth == ELDWadingDepth::Shallow
			? FMath::Clamp(FallShallowWaterMultiplier, 0.f, 1.f) : 1.f;
	// 超安全高度部分打折后同时决定扣血与骨折落差，两口径
	// 一致（深水里摔 8m 不会只掉 10 血却 85% 骨折）。
	const float EffectiveExcessCm =
		(FallHeightCm - SafeHeightCm) * WaterMultiplier;
	const float FallDamage = EffectiveExcessCm
		* FMath::Max(FallDamagePerCmBeyondSafe, 0.f);
	if (FallDamage <= 0.f)
	{
		return;
	}
	const ELDBleedingLevel BleedingBefore = Wound
		? Wound->GetBleedingLevel() : ELDBleedingLevel::None;
	// 扣血走受击组件：死因分类为坠落、护甲不减、出血骰在
	// 结算内掷（Fall 类型只掷出血不掷重击骨折，见伤势
	// 组件）。HitZone 填 Body 取倍率 1，不借四肢 0.6 打折；
	// Instigator 为空（无攻击者，分类层先判 Fall 不落未知）。
	FLDDamageInfo Info;
	Info.BaseDamage = FallDamage;
	Info.DamageType = ELDDamageType::Fall;
	Info.HitZone = ELDHitZone::Body;
	Info.HitLocation = Hit.ImpactPoint;
	Info.HitDirection = FVector(0.f, 0.f, -1.f);
	float FinalDamage = 0.f;
	if (DamageReceiver)
	{
		FinalDamage = DamageReceiver->ApplyDamageInfo(Info);
	}
	else
	{
		// 受击组件缺失（蓝图误删）兜底直扣生存组件，死因
		// 仍记坠落；出血骰随受击通道一并缺席，如实不补。
		Survival->ApplyDamageFromSource(FallDamage,
			/*bAudibleHurt=*/true, ELDDamageSource::Fall, TEXT("坠落"));
		FinalDamage = FallDamage;
	}
	if (FinalDamage <= 0.f)
	{
		return; // 抗性完全挡下（蓝图配了 Fall 抗性时）
	}
	// 骨折按有效落差掷骰（存活才掷，致命坠落不给尸体挂
	// 骨折；传入落差以伤势组件自身安全高度为基准对齐其
	// 概率插值，攀爬放宽/涉水折扣已折进 EffectiveExcessCm）。
	bool bFractured = false;
	if (Wound && Survival->IsAlive())
	{
		bFractured = Wound->NotifyFallLanding(
			Wound->FallSafeHeightCm + EffectiveExcessCm);
	}
	UE_LOG(LogTemp, Log,
		TEXT("[LastDawn][Fall] 落差 %.0fcm（顶点 %.0f/速度等效 %.0f，安全 %.0f，涉水档 %d，攀爬脱离 %d）扣血 %.1f，骨折 %d"),
		FallHeightCm, ApexDropCm, SpeedHeightCm, SafeHeightCm,
		static_cast<int32>(WadingDepth),
		(bFromClimbDetach || bFromZiplineDetach) ? 1 : 0,
		FinalDamage, bFractured ? 1 : 0);
	// Toast：出血/骨折新触发时 HUD 已绑伤势委托发提示，
	// 单槽 Toast 不再叠「摔伤了」盖掉它；都未触发且存活
	// 才发摔伤提示，死亡走死亡界面死因不发。
	const bool bNewBleeding = Wound
		&& Wound->GetBleedingLevel() != BleedingBefore;
	if (Survival->IsAlive() && !bFractured && !bNewBleeding)
	{
		ShowFallDamageToast(FinalDamage);
	}
}

void ALDPlayerCharacter::HandleDamagedForClimb(
	float FinalDamage, const FLDDamageInfo& /*Info*/)
{
	// 经受击组件的伤害（投射物/喷吐/Boss 技能等）当刻脱离；
	// 感染者近战直扣生存组件不走此路，靠定时器血量突降兜底
	if (FinalDamage > 0.f && IsClimbing())
	{
		StopClimbing();
	}
}

bool ALDPlayerCharacter::TryVaultToTop(ALDClimbable* Climbable)
{
	UWorld* World = GetWorld();
	if (!World || !Climbable)
	{
		return false;
	}
	const float HalfHeight = GetCapsuleComponent()
		? GetCapsuleComponent()->GetScaledCapsuleHalfHeight() : 96.f;
	const FTransform& TargetTransform = Climbable->GetActorTransform();
	const FVector Local = TargetTransform.InverseTransformPosition(
		GetActorLocation());
	const float HalfWidth = Climbable->GetEffectiveWidthCm() * 0.5f;
	const float LandingY = FMath::Clamp(Local.Y, -HalfWidth, HalfWidth);
	const float LandingZ = Climbable->GetEffectiveHeightCm()
		+ HalfHeight + 2.f;
	// 落点净空检查（胶囊略缩防贴平台面误报，潜行站起检查
	// 同口径）：首选落点被挡（栏杆/杂物）试更靠平台内侧
	// 的落点，全挡返回 false 保持攀爬，不硬挤进几何
	const float TestRadius = 38.f;
	const float TestHalfHeight = FMath::Max(HalfHeight - 4.f, TestRadius);
	for (float BackOffset : { Climbable->TopExitBackOffsetCm,
		Climbable->TopExitBackOffsetCm + 70.f,
		Climbable->TopExitBackOffsetCm + 140.f })
	{
		const FVector Landing = TargetTransform.TransformPosition(
			FVector(-BackOffset, LandingY, LandingZ));
		FCollisionQueryParams Params(
			SCENE_QUERY_STAT(LDClimbVault), false, this);
		Params.AddIgnoredActor(Climbable);
		if (!World->OverlapBlockingTestByChannel(Landing, FQuat::Identity,
			ECC_Pawn, FCollisionShape::MakeCapsule(TestRadius, TestHalfHeight),
			Params))
		{
			SetActorLocation(Landing, false, nullptr,
				ETeleportType::TeleportPhysics);
			StopClimbing();
			if (UCharacterMovementComponent* Move = GetCharacterMovement())
			{
				Move->Velocity = FVector::ZeroVector;
			}
			return true;
		}
	}
	return false;
}

void ALDPlayerCharacter::UpdateClimbing()
{
	ALDClimbable* Climbable = ActiveClimbable.Get();
	if (!Climbable)
	{
		StopClimbing(); // 攀爬物失效/卸载：自脱离清定时器
		return;
	}
	if (Survival && !Survival->IsAlive())
	{
		StopClimbing();
		return;
	}
	// 受击脱离兜底：血量单拍突降 >=2 判定挨了实打（感染者
	// 近战直扣路径）；持续掉血（感染重度等）每拍降幅远小
	// 于此不误脱离。回血抬高基线，基线每拍跟随当前血量。
	if (Survival)
	{
		if (ClimbLastHealth - Survival->Health >= 2.f)
		{
			StopClimbing();
			return;
		}
		ClimbLastHealth = Survival->Health;
	}
	UCharacterMovementComponent* Move = GetCharacterMovement();
	if (!Move)
	{
		StopClimbing();
		return;
	}
	const FTransform& TargetTransform = Climbable->GetActorTransform();
	const FVector Local = TargetTransform.InverseTransformPosition(
		GetActorLocation());
	const float HalfWidth = Climbable->GetEffectiveWidthCm() * 0.5f;
	const float DesiredY = FMath::Clamp(
		Local.Y, -HalfWidth + 10.f, HalfWidth - 10.f);
	// 被传送/击退远离攀爬面（快速旅行、强击退）：脱离而非
	// 被贴靠校正隔空拽回梯子
	const float DistToPlane = FMath::Sqrt(
		FMath::Square(Local.X - Climbable->StandOffCm)
		+ FMath::Square(Local.Y - DesiredY));
	if (DistToPlane > 420.f)
	{
		StopClimbing();
		return;
	}
	// 输入轴衰减：摇杆/按键停喂超 0.12s 视为松开
	const double Now = GetWorld() ? GetWorld()->GetTimeSeconds() : 0.0;
	if (Now - LastClimbInputTimeSeconds > 0.12)
	{
		ClimbInputAxis = 0.f;
	}
	const float Axis = FMath::Clamp(ClimbInputAxis, -1.f, 1.f);
	const float HalfHeight = GetCapsuleComponent()
		? GetCapsuleComponent()->GetScaledCapsuleHalfHeight() : 96.f;
	const float Height = Climbable->GetEffectiveHeightCm();
	const float TopTriggerZ = Height + 30.f;

	// 底部落地：下行到底自动脱离站稳（不要求再按脱离钮）
	if (Axis < -0.05f && Local.Z <= HalfHeight + 4.f)
	{
		SetActorLocation(TargetTransform.TransformPosition(
			FVector(Climbable->StandOffCm, DesiredY, HalfHeight)),
			false, nullptr, ETeleportType::TeleportPhysics);
		StopClimbing();
		Move->Velocity = FVector::ZeroVector;
		return;
	}
	// 顶部翻越：上行到触发高自动翻上平台；落点全挡则停在
	// 触发高并节流提示，玩家可下行或跳离，不锁死在梯顶
	float VerticalSpeed = Axis * Climbable->ClimbSpeedCmPerSec;
	if (Axis > 0.05f && Local.Z >= TopTriggerZ)
	{
		if (TryVaultToTop(Climbable))
		{
			return;
		}
		VerticalSpeed = 0.f;
		if (Now - LastClimbTopBlockedToastTime > 2.5)
		{
			LastClimbTopBlockedToastTime = Now;
			ShowMotorcycleActionFeedback(
				TEXT("顶部落点被挡住，下行或跳离"), false);
		}
	}
	// 贴靠校正：XY 速度朝贴靠点收敛（增益 6/s、钳 320），
	// 抵消碰撞滑动/击退残余；Z 速度纯输入轴，停推即悬停
	const FVector DesiredWorld = TargetTransform.TransformPosition(
		FVector(Climbable->StandOffCm, DesiredY, Local.Z));
	FVector Correction = (DesiredWorld - GetActorLocation()) * 6.f;
	Correction.Z = 0.f;
	Correction = Correction.GetClampedToMaxSize(320.f);
	Move->Velocity = FVector(Correction.X, Correction.Y, VerticalSpeed);
	SetActorRotation(FRotator(0.f,
		Climbable->GetActorRotation().Yaw + 180.f, 0.f));
}

// ---- 滑索（2027-01-01，World/LDZipline）----
// 状态机口径见头文件滑索段。移动方式同攀爬：CharacterMovement
// MOVE_Flying + 仅滑动期间 20Hz 定时器写 Velocity（沿索方向
// 速度 + 贴线校正），CMC 逐帧积分平滑；不用手动挪 Actor
// （20Hz 步进相机抖动），不新增常驻 Tick。下索即清定时器，
// 非滑行零负载。速度积分在定时器拍内：v += g*(落差/索长)*
// 系数*dt，进度 s += v*dt，终点前 EndClearanceCm 自动下索。
void ALDPlayerCharacter::BroadcastZiplineState()
{
	OnZiplineStateChanged.Broadcast(IsZiplining(), CanZipline());
}

ALDZipline* ALDPlayerCharacter::GetNearestNearbyZipline() const
{
	ALDZipline* Best = nullptr;
	float BestDistSq = 1.0e30f;
	for (const TWeakObjectPtr<ALDZipline>& Weak : NearbyZiplines)
	{
		if (ALDZipline* Candidate = Weak.Get())
		{
			const float DistSq = FVector::DistSquared(
				GetActorLocation(),
				Candidate->GetHangPointAt(Candidate->StartClearanceCm));
			if (DistSq < BestDistSq)
			{
				BestDistSq = DistSq;
				Best = Candidate;
			}
		}
	}
	return Best;
}

void ALDPlayerCharacter::NotifyZiplineProximity(
	ALDZipline* Zipline, bool bEntered)
{
	if (!Zipline)
	{
		return;
	}
	const TWeakObjectPtr<ALDZipline> Weak(Zipline);
	if (bEntered)
	{
		NearbyZiplines.AddUnique(Weak);
	}
	else
	{
		NearbyZiplines.Remove(Weak);
	}
	BroadcastZiplineState();
}

bool ALDPlayerCharacter::CanZipline() const
{
	if (IsZiplining() || IsClimbing()
		|| (Survival && !Survival->IsAlive()))
	{
		return false;
	}
	if (UCharacterMovementComponent* Move = GetCharacterMovement())
	{
		if (Move->MovementMode == EMovementMode::MOVE_None)
		{
			return false; // 骑乘中移动被禁用，不上索
		}
	}
	ALDZipline* Nearest = GetNearestNearbyZipline();
	return Nearest && Nearest->IsRideableGeometry()
		&& !Nearest->IsOccupied();
}

bool ALDPlayerCharacter::TryStartZiplining(ALDZipline* Target)
{
	if (IsZiplining() || IsClimbing()
		|| (Survival && !Survival->IsAlive()))
	{
		return false;
	}
	UCharacterMovementComponent* Move = GetCharacterMovement();
	if (!Move || Move->MovementMode == EMovementMode::MOVE_None)
	{
		return false; // 骑乘中不上索（先下车）
	}
	if (!Target)
	{
		Target = GetNearestNearbyZipline();
	}
	if (!Target || !Target->IsRideableGeometry())
	{
		return false; // 无候选/落差不够（提示见 GetInteractPrompt）
	}
	// 距离校验：玩家中心到上索悬挂点。触发球登记范围即
	// InteractRadiusCm，射线命中锚柱可达 350cm，超过半径
	// 拒绝上索防隔空瞬移挂索（Interact 据此提示走近）。
	const FVector BoardingHang =
		Target->GetHangPointAt(Target->StartClearanceCm);
	if (FVector::Dist(GetActorLocation(), BoardingHang)
		> FMath::Clamp(Target->InteractRadiusCm, 120.f, 420.f))
	{
		return false; // 太远
	}
	// 蹲伏中上索先站起（胶囊半高口径统一）；头顶被挡站不
	// 起来则拒绝，不带着蹲伏胶囊滑（悬挂点按站立算）
	if (IsCrouching() && !ToggleCrouch())
	{
		return false;
	}
	if (!Target->TryBeginRide(this))
	{
		return false; // 已被占用（单人游戏不应发生，守卫兜底）
	}
	ActiveZipline = Target;
	bPendingZiplineDetachFall = false; // 重新上索，旧脱离标记作废
	bPendingClimbDetachFall = false;
	bSprinting = false;
	ZiplineDistanceCm = Target->StartClearanceCm;
	ZiplineSpeedCmPerSec =
		FMath::Clamp(Target->BaseSpeedCmPerSec, 200.f, 1200.f);
	ZiplineLastHealth = Survival ? Survival->Health : 0.f;

	// 吸附到上索悬挂点（锚点前方 StartClearanceCm 的绳下，
	// 避开锚柱/栏杆），面朝滑行方向；滑行中关控制器朝向
	// 与移动朝向，相机仍自由转（同攀爬口径）
	SetActorLocation(BoardingHang, false, nullptr,
		ETeleportType::TeleportPhysics);
	bZiplineSavedUseControllerRotationYaw = bUseControllerRotationYaw;
	bZiplineSavedOrientRotationToMovement = Move->bOrientRotationToMovement;
	bUseControllerRotationYaw = false;
	Move->bOrientRotationToMovement = false;
	const FVector Direction = Target->GetRideDirection();
	SetActorRotation(FRotator(0.f,
		Direction.Rotation().Yaw, 0.f));
	Move->SetMovementMode(EMovementMode::MOVE_Flying);
	Move->MaxFlySpeed =
		FMath::Clamp(Target->MaxSpeedCmPerSec, 400.f, 2000.f) + 320.f;
	Move->Velocity = Direction * ZiplineSpeedCmPerSec;
	// 上索瞬间收尾战斗状态（连发/拉弓不带上索，同上车口径）
	CancelCombatStateForMount();
	if (UWorld* World = GetWorld())
	{
		World->GetTimerManager().SetTimer(ZiplineTimer, this,
			&ALDPlayerCharacter::UpdateZiplining, 0.05f, true);
	}
	BroadcastZiplineState();
	return true;
}

void ALDPlayerCharacter::StopZiplining()
{
	UWorld* World = GetWorld();
	const bool bTimerActive = World
		&& World->GetTimerManager().IsTimerActive(ZiplineTimer);
	if (!ActiveZipline.IsValid() && !bTimerActive)
	{
		return; // 未滑行无动作（死亡/读档无条件调用安全）
	}
	ALDZipline* Zipline = ActiveZipline.Get();
	ActiveZipline.Reset();
	ZiplineSpeedCmPerSec = 0.f;
	if (World)
	{
		World->GetTimerManager().ClearTimer(ZiplineTimer);
	}
	// 恢复朝向口径与步行模式；速度保留（松手下落/跳下动量
	// 都靠它，终点到达路径在调用后自行收水平速度）
	bUseControllerRotationYaw = bZiplineSavedUseControllerRotationYaw;
	if (UCharacterMovementComponent* Move = GetCharacterMovement())
	{
		Move->bOrientRotationToMovement =
			bZiplineSavedOrientRotationToMovement;
		if (Move->MovementMode == EMovementMode::MOVE_Flying)
		{
			Move->SetMovementMode(EMovementMode::MOVE_Walking);
		}
	}
	// 坠落口径：下索当刻脚下 160cm 内无地面 = 中途松手/跳下
	// 的受控下落，落地结算放宽安全高度；终点自动下索时
	// 地面就在脚下约 1m 内，不置位（本就零落差）。只在下索
	// 这一刻打一条射线（同 StopClimbing 口径），查不到按
	// 受控下落处理（多放宽 100cm 一次，不误伤）。
	if (Zipline && World)
	{
		const float HalfHeight = GetCapsuleComponent()
			? GetCapsuleComponent()->GetScaledCapsuleHalfHeight() : 96.f;
		const FVector Feet = GetActorLocation()
			- FVector(0.f, 0.f, HalfHeight);
		FCollisionQueryParams GroundParams;
		GroundParams.AddIgnoredActor(this);
		GroundParams.AddIgnoredActor(Zipline);
		FHitResult GroundHit;
		bPendingZiplineDetachFall = !World->LineTraceSingleByChannel(
			GroundHit, Feet + FVector(0.f, 0.f, 10.f),
			Feet - FVector(0.f, 0.f, 160.f),
			ECC_Visibility, GroundParams);
	}
	if (Zipline)
	{
		Zipline->EndRide(this);
	}
	BroadcastZiplineState();
}

void ALDPlayerCharacter::HandleDamagedForZipline(
	float FinalDamage, const FLDDamageInfo& /*Info*/)
{
	// 经受击组件的伤害当刻下索；感染者近战直扣生存组件
	// 不走此路，靠定时器血量突降兜底（同攀爬口径）
	if (FinalDamage > 0.f && IsZiplining())
	{
		StopZiplining();
	}
}

void ALDPlayerCharacter::UpdateZiplining()
{
	ALDZipline* Zipline = ActiveZipline.Get();
	if (!Zipline)
	{
		StopZiplining(); // 滑索失效/卸载：自下索清定时器
		return;
	}
	if (Survival && !Survival->IsAlive())
	{
		StopZiplining();
		return;
	}
	// 受击脱离兜底：血量单拍突降 >=2 判定挨了实打（同攀爬）
	if (Survival)
	{
		if (ZiplineLastHealth - Survival->Health >= 2.f)
		{
			StopZiplining();
			return;
		}
		ZiplineLastHealth = Survival->Health;
	}
	UCharacterMovementComponent* Move = GetCharacterMovement();
	if (!Move)
	{
		StopZiplining();
		return;
	}
	const float RopeLength = Zipline->GetRopeLengthCm();
	const FVector Direction = Zipline->GetRideDirection();
	// 被传送/击退远离索线（快速旅行、强击退）：下索而非被
	// 贴线校正隔空拽回索上（同攀爬远离兜底口径）
	const FVector DesiredHang = Zipline->GetHangPointAt(ZiplineDistanceCm);
	if (FVector::Dist(GetActorLocation(), DesiredHang) > 420.f)
	{
		StopZiplining();
		return;
	}

	// 速度积分：初速 + 沿索重力分量加速（g 取移动组件重力，
	// 蓝图改过重力时跟随；系数模拟滑轮摩擦/风阻），钳上限。
	// 定时器固定 20Hz，dt 取间隔常量（同攀爬定时器口径）。
	constexpr float StepSec = 0.05f;
	float GravityCmPerSecSq = FMath::Abs(Move->GetGravityZ());
	if (GravityCmPerSecSq < 1.f)
	{
		GravityCmPerSecSq = 980.f;
	}
	const float SlopeRatio = RopeLength > 1.f
		? Zipline->GetDropCm() / RopeLength : 0.f;
	ZiplineSpeedCmPerSec = FMath::Min(
		ZiplineSpeedCmPerSec + GravityCmPerSecSq * SlopeRatio
			* FMath::Clamp(Zipline->GravityAccelFactor, 0.f, 1.f) * StepSec,
		FMath::Clamp(Zipline->MaxSpeedCmPerSec, 400.f, 2000.f));
	ZiplineDistanceCm += ZiplineSpeedCmPerSec * StepSec;

	// 终点自动下索：进度到终点净空处脱离，水平速度收至
	// 三成半（落地小跑两步停稳，不全速冲进终点锚柱/墙面），
	// 竖直速度保留自然下落约 1m 落地（安全高度内零伤）
	if (ZiplineDistanceCm >= RopeLength - Zipline->EndClearanceCm)
	{
		Zipline->SetTrolleyProgress(ZiplineDistanceCm);
		const FVector ArrivalVelocity = Move->Velocity;
		StopZiplining();
		Move->Velocity = FVector(
			ArrivalVelocity.X * 0.35f, ArrivalVelocity.Y * 0.35f,
			FMath::Min(ArrivalVelocity.Z, 0.f));
		return;
	}

	// 贴线校正：速度 = 沿索方向速度 + 朝悬挂点的收敛校正
	// （增益 6/s、钳 320，同攀爬贴靠口径），抵消碰撞滑动/
	// 击退残余；滑轮小车视觉随进度挪位（本拍顺带，零额外
	// 定时器）。朝向恒面朝滑行方向，相机自由转。
	const FVector TargetHang = Zipline->GetHangPointAt(ZiplineDistanceCm);
	FVector Correction = (TargetHang - GetActorLocation()) * 6.f;
	Correction = Correction.GetClampedToMaxSize(320.f);
	Move->Velocity = Direction * ZiplineSpeedCmPerSec + Correction;
	SetActorRotation(FRotator(0.f, Direction.Rotation().Yaw, 0.f));
	Zipline->SetTrolleyProgress(ZiplineDistanceCm);
}

void ALDPlayerCharacter::TouchMove(float Forward, float Right) { MoveForward(Forward); MoveRight(Right); }
void ALDPlayerCharacter::TouchLook(float Yaw, float Pitch) { Turn(Yaw); LookUp(Pitch); }

void ALDPlayerCharacter::ToggleFlashlight()
{
	SetFlashlightOn(!bFlashlightOn);
}

void ALDPlayerCharacter::SetFlashlightOn(bool bOn)
{
	bFlashlightOn = bOn;
	if (Flashlight) Flashlight->SetIntensity(bFlashlightOn ? 60000.f : 0.f);
	// 夜间开手电会扩大感染者感知（光源吸引组件）：开关
	// 当拍即时重算暴露，不等组件 1Hz 定时器；读档恢复
	// 手电状态也走这里，首拍 Toast 冷却口径见组件头文件。
	if (LightAttraction) LightAttraction->RefreshExposure();
}

// ---- 资源接口：唯一数据源是格子背包 InventoryComp ----
// 采集/掉落/弹药/旧建造都调这三个接口，制作/建造/任务直接用组件；
// 此前两边各存一份（TMap vs 格子），写档时 PrepareForSave 用格子汇总
// 覆盖 TMap，采集到的资源读档即丢。现全部转发组件，TMap 只作镜像
// （旧存档字段/蓝图读数），每次增删后同步。装不下的进背包溢出暂存
// （随存档落盘、腾位自动补发），不静默丢。
void ALDPlayerCharacter::SyncLegacyInventoryMirror()
{
	if (InventoryComp) Inventory = InventoryComp->ExportToLegacyMap();
}

void ALDPlayerCharacter::AddResource(FName Resource, int32 Amount)
{
	if (Amount <= 0) return;
	if (!InventoryComp) { Inventory.FindOrAdd(Resource) += Amount; return; }
	InventoryComp->GrantItems({ FLDItemAmount(Resource, Amount) });
	SyncLegacyInventoryMirror();
}
int32 ALDPlayerCharacter::TryPickupResource(FName Resource, int32 Amount)
{
	if (Amount <= 0) return 0;
	// 无背包组件时不拾取（剩余全留地上），不走旧 TMap 兜底吞掉掉落物
	if (!InventoryComp) return Amount;
	const int32 Leftover = InventoryComp->AddItem(Resource, Amount);
	if (Leftover < Amount) SyncLegacyInventoryMirror();
	return Leftover;
}

ALDObjectPool* ALDPlayerCharacter::ResolveObjectPool()
{
	if (IsValid(ObjectPool)) return ObjectPool;
	if (Combat && IsValid(Combat->ObjectPool)) { ObjectPool = Combat->ObjectPool; return ObjectPool; }
	// 只在丢弃时找一次并缓存，不进 Tick；关卡没放池则返回空走直接 Spawn
	if (UWorld* World = GetWorld())
	{
		ObjectPool = Cast<ALDObjectPool>(UGameplayStatics::GetActorOfClass(World, ALDObjectPool::StaticClass()));
	}
	return ObjectPool;
}

void ALDPlayerCharacter::SpawnDiscardedDrop(FName ItemId, int32 Count)
{
	UWorld* World = GetWorld();
	if (!World || ItemId.IsNone() || Count <= 0) return;

	// 朝向：控制器 yaw（玩家看的方向），无控制器用 Actor 朝向；只取水平
	FVector Forward = GetActorForwardVector();
	if (Controller)
	{
		Forward = FRotator(0.f, Controller->GetControlRotation().Yaw, 0.f).Vector();
	}
	Forward.Z = 0.f;
	if (!Forward.Normalize()) Forward = FVector::ForwardVector;
	FVector SpawnPos = GetActorLocation() + Forward * DiscardDropForwardDistance;
	// 贴地：从生成点上方往下打射线找地面，掉落中心抬高 25cm 防埋地；
	// 没打中（悬崖边等）退回脚下高度，不让掉落悬空在半腰。
	FHitResult GroundHit;
	FCollisionQueryParams GroundParams;
	GroundParams.AddIgnoredActor(this);
	const FVector TraceStart = SpawnPos + FVector(0.f, 0.f, 200.f);
	const FVector TraceEnd = SpawnPos - FVector(0.f, 0.f, 400.f);
	if (World->LineTraceSingleByChannel(GroundHit, TraceStart, TraceEnd, ECC_Visibility, GroundParams))
	{
		SpawnPos.Z = GroundHit.ImpactPoint.Z + 25.f;
	}
	else
	{
		const float HalfHeight = GetCapsuleComponent() ? GetCapsuleComponent()->GetScaledCapsuleHalfHeight() : 96.f;
		SpawnPos.Z = GetActorLocation().Z - HalfHeight + 25.f;
	}

	// 清理已拾完/超时回池的记录；同种且离生成点近的已有堆直接合并，
	// 逐个丢弃不刷满地小堆，也不占上限名额。
	for (int32 i = ActiveDiscardedDrops.Num() - 1; i >= 0; --i)
	{
		ALDLootDrop* Existing = ActiveDiscardedDrops[i].Get();
		if (!IsValid(Existing) || !Existing->IsActiveDrop() || !Existing->IsDiscardedDrop())
		{
			ActiveDiscardedDrops.RemoveAt(i);
		}
	}
	for (const TWeakObjectPtr<ALDLootDrop>& Weak : ActiveDiscardedDrops)
	{
		ALDLootDrop* Existing = Weak.Get();
		if (Existing && Existing->ResourceName == ItemId
			&& FVector::DistSquared(Existing->GetActorLocation(), SpawnPos) <= 180.f * 180.f)
		{
			Existing->MergeAmount(Count);
			return;
		}
	}
	// 数量上限防刷：超限淘汰最旧一堆（其物品随之消失，属上限口径）
	while (ActiveDiscardedDrops.Num() >= FMath::Max(1, MaxActiveDiscardedDrops))
	{
		if (ALDLootDrop* Oldest = ActiveDiscardedDrops[0].Get()) Oldest->ForceDespawn();
		ActiveDiscardedDrops.RemoveAt(0);
	}

	ALDObjectPool* Pool = ResolveObjectPool();
	TSubclassOf<ALDLootDrop> DropClass = DiscardLootDropClass ? DiscardLootDropClass
		: TSubclassOf<ALDLootDrop>(ALDLootDrop::StaticClass());
	const FTransform Transform(FRotator::ZeroRotator, SpawnPos);
	AActor* Actor = Pool ? Pool->Acquire(DropClass, Transform)
	                     : World->SpawnActor<AActor>(DropClass, Transform);
	ALDLootDrop* Drop = Cast<ALDLootDrop>(Actor);
	if (!Drop)
	{
		// 生成失败不丢物：退回背包（装不下进溢出暂存，随存档不丢）
		if (InventoryComp)
		{
			InventoryComp->GrantItems({ FLDItemAmount(ItemId, Count) });
			SyncLegacyInventoryMirror();
		}
		return;
	}
	Drop->InitDiscardedDrop(ItemId, Count, Pool);
	ActiveDiscardedDrops.Add(Drop);
}
bool ALDPlayerCharacter::SpendResource(FName Resource, int32 Amount)
{
	if (Amount <= 0) return true;
	if (!InventoryComp)
	{
		int32* Found = Inventory.Find(Resource);
		if (!Found || *Found < Amount) return false;
		*Found -= Amount;
		return true;
	}
	const bool bOk = InventoryComp->RemoveItem(Resource, Amount);
	if (bOk) SyncLegacyInventoryMirror();
	return bOk;
}
int32 ALDPlayerCharacter::GetResource(FName Resource) const
{
	if (InventoryComp) return InventoryComp->CountItem(Resource);
	const int32* Found = Inventory.Find(Resource);
	return Found ? *Found : 0;
}

bool ALDPlayerCharacter::TryRefuelMotorcycle(ALDMotorcycle* Motorcycle)
{
	// 反馈统一口径见 ShowMotorcycleActionFeedback（失败
	// PlayUIError + Toast 原因，成功 PlayUIConfirm + 数值）
	auto ShowFeedback = [this](const FString& Text, bool bSuccess)
	{
		ShowMotorcycleActionFeedback(Text, bSuccess);
	};

	if (!Motorcycle)
	{
		ShowFeedback(TEXT("附近没有摩托车，加油失败"), false);
		return false;
	}
	// 骑乘中距离天然近；未骑乘调用（未来交互菜单）同样限距，
	// 防隔墙/远距隔空加油。距离口径与 InteractRange 对齐
	if (Motorcycle->GetRider() != this
		&& FVector::Dist(GetActorLocation(),
			Motorcycle->GetActorLocation()) > InteractRange)
	{
		ShowFeedback(TEXT("离摩托车太远了，走近再加油"), false);
		return false;
	}
	if (Motorcycle->GetFuel() >= 100.f)
	{
		ShowFeedback(TEXT("油箱是满的，不用加油"), false); // 满油不扣桶
		return false;
	}
	const FName GasCanId = LDItems::GasCanItemId();
	if (GetResource(GasCanId) <= 0)
	{
		ShowFeedback(TEXT("没有汽油桶：去游商买，或在工作台提炼"), false);
		return false;
	}
	// 先扣桶（RemoveItem 原子扣+广播 OnInventoryChanged，
	// 快捷栏/背包图标计数事件驱动回刷）再加油；加油意外
	// 返回 0（满油竞态）退桶，保证不吞物、不假成功
	if (!SpendResource(GasCanId, 1))
	{
		ShowFeedback(TEXT("汽油桶扣取失败，加油取消"), false);
		return false;
	}
	const float Added = Motorcycle->AddFuel(Motorcycle->FuelPerGasCan);
	if (Added <= 0.f)
	{
		AddResource(GasCanId, 1); // 退桶
		ShowFeedback(TEXT("油箱加不进油，汽油桶已退回"), false);
		return false;
	}
	ShowFeedback(FString::Printf(
		TEXT("加油 +%d，油量 %d/100（汽油桶剩 %d）"),
		FMath::RoundToInt(Added),
		FMath::RoundToInt(Motorcycle->GetFuel()),
		GetResource(GasCanId)), true);
	return true;
}

bool ALDPlayerCharacter::TryRepairMotorcycle(ALDMotorcycle* Motorcycle)
{
	// 反馈统一口径见 ShowMotorcycleActionFeedback（与加油同路）
	auto ShowFeedback = [this](const FString& Text, bool bSuccess)
	{
		ShowMotorcycleActionFeedback(Text, bSuccess);
	};

	if (!Motorcycle)
	{
		ShowFeedback(TEXT("附近没有摩托车，维修失败"), false);
		return false;
	}
	// 死亡状态不修车：死亡界面下 HUD 维修钮已隐藏，此为
	// Interact/蓝图直调的兜底，尸体不该扣料修车
	if (Survival && !Survival->IsAlive())
	{
		ShowFeedback(TEXT("你已经倒下了，无法维修"), false);
		return false;
	}
	// 只在下车状态修：自己骑着先下车，他人骑着不抢修
	// （骑乘中耐久变化走受击/报废自动下车，不边骑边修）
	if (Motorcycle->GetRider() == this)
	{
		ShowFeedback(TEXT("先下车再维修摩托车"), false);
		return false;
	}
	if (Motorcycle->GetRider() != nullptr)
	{
		ShowFeedback(TEXT("有人骑着这辆摩托车，无法维修"), false);
		return false;
	}
	if (FVector::Dist(GetActorLocation(),
			Motorcycle->GetActorLocation()) > InteractRange)
	{
		ShowFeedback(TEXT("离摩托车太远了，走近再维修"), false);
		return false;
	}
	// 造价按耐久缺口计（车侧公式，HUD 钮标签/提示同源）；
	// 满耐久造价 0 直接拒绝，不扣料、不假成功
	const int32 ScrapCost = Motorcycle->GetRepairScrapCost();
	if (ScrapCost <= 0)
	{
		ShowFeedback(TEXT("摩托车耐久是满的，不用维修"), false);
		return false;
	}
	const FName ScrapId = LDItems::ScrapItemId();
	const int32 ScrapHave = GetResource(ScrapId);
	if (ScrapHave < ScrapCost)
	{
		// 材料不足整单不修、不部分修复（同建造修理口径），
		// 报需/有数让玩家知道还差多少
		ShowFeedback(FString::Printf(
			TEXT("废铁不足：维修需 %d 块，你只有 %d 块"),
			ScrapCost, ScrapHave), false);
		return false;
	}
	// 先扣料（RemoveItem 原子扣+广播 OnInventoryChanged，
	// 快捷栏/背包计数事件驱动回刷）再修回满耐久；Repair
	// 意外返回 0（满耐久竞态）退料，保证不吞物、不假成功。
	// 报废车同路修满恢复可用（定版可修，不做不可修死车）
	const bool bWasWrecked = Motorcycle->IsWrecked();
	if (!SpendResource(ScrapId, ScrapCost))
	{
		ShowFeedback(TEXT("废铁扣取失败，维修取消"), false);
		return false;
	}
	const float Repaired = Motorcycle->Repair(
		Motorcycle->MaxHealth - Motorcycle->GetHealth());
	if (Repaired <= 0.f)
	{
		AddResource(ScrapId, ScrapCost); // 退料
		ShowFeedback(TEXT("摩托车修不进去，废铁已退回"), false);
		return false;
	}
	ShowFeedback(FString::Printf(
		bWasWrecked
			? TEXT("摩托车修好了，可以骑了（耐久 %d/%d，消耗废铁 %d，剩 %d）")
			: TEXT("维修完成，耐久 %d/%d（消耗废铁 %d，剩 %d）"),
		FMath::RoundToInt(Motorcycle->GetHealth()),
		FMath::RoundToInt(Motorcycle->MaxHealth),
		ScrapCost, GetResource(ScrapId)), true);
	return true;
}

void ALDPlayerCharacter::Interact()
{
	UWorld* World = GetWorld();
	if (!World || !FollowCamera) return;

	// 攀爬中：Interact 脱离下落（与攀爬钮同路），不走下方
	// 射线选目标——挂在梯上不该隔空对话/采集/上车。
	if (IsClimbing())
	{
		StopClimbing();
		return;
	}

	// 滑索中：Interact 松手下落（中途下索的另一路，跳跃键
	// 则是带上抛跳下），不走下方射线选目标。
	if (IsZiplining())
	{
		StopZiplining();
		return;
	}

	// 骑乘中：Interact 直接下车（与 HUD 下车键同路），不走下方
	// 射线选目标——骑手 Attach 在车上、准星多半压不中车身，
	// 也不该骑着车跟 NPC 对话/采集。只在按下交互时扫一次
	// 全图摩托（个位数），无 Tick 轮询。
	{
		TArray<AActor*> MotorcycleActors;
		UGameplayStatics::GetAllActorsOfClass(World,
			ALDMotorcycle::StaticClass(), MotorcycleActors);
		for (AActor* Actor : MotorcycleActors)
		{
			if (ALDMotorcycle* Motorcycle = Cast<ALDMotorcycle>(Actor))
			{
				if (Motorcycle->GetRider() == this)
				{
					// 正常下车走相机混合；死亡残留骑乘（死亡
					// 下车漏网时）瞬切，不让相机卡在摩托上
					Motorcycle->TryDismount(this,
						/*bInstantCamera=*/Survival && !Survival->IsAlive());
					return;
				}
			}
		}
	}

	// 垂钓进行中：Interact 直转钓点收竿/取消，不走下方射线选目标
	// ——咬钩窗口只有约 1.5 秒，触屏交互按钮按下即收竿，不能要求
	// 准星再压中钓点木桩。距离校验仍在钓点侧 Interact 内；钓点
	// 已回空闲（脱钩/被取消）或失效则清记录、落回正常交互流程。
	if (ALDFishingSpot* FishingSpot = ActiveFishingSpot.Get())
	{
		if (!FishingSpot->IsIdle())
		{
			FishingSpot->Interact(this);
			return;
		}
		ActiveFishingSpot.Reset();
	}

	// 统一交互入口（键鼠 E / 手柄右键 / 触屏 HUD 交互按钮共用，
	// HUD 的 BtnInteract 调的就是本函数，NPC 分支对触屏自动生效）。
	//
	// 优先级口径——谁离相机射线起点近谁优先，不设 NPC 无条件优先：
	// 1) 相机前方射线多重命中，按距离从近到远逐个看，第一个可交互
	//    对象（存活 NPC 或采集物）即处理对象：NPC 在前就对话、绝不
	//    隔着 NPC 误采他身后的采集物；采集物在前就采集、也不隔着
	//    采集物跟身后 NPC 对话。玩家瞄哪处理哪，符合直觉。
	// 2) 射线先撞上墙体/地面等不可交互物即视为遮挡，后面的对象
	//    一律不处理（防隔墙对话/采集）。
	// 3) 射线没命中任何可交互物时，近距兜底找身前存活 NPC：触屏
	//    第三人称瞄准不精确，对话不该要求准星正压 NPC 胶囊；采集
	//    不做近距兜底（保持原有射线采集手感，不扩大误采面）。
	// NPC 侧 Interact(this) 自带存活 + 其 InteractRange 距离校验，
	// 本函数只负责选目标，不重复判距离（近距兜底的候选筛选除外）。

	// ---- 1) 相机射线：最近的可交互对象优先 ----
	const FVector Start = FollowCamera->GetComponentLocation();
	const FVector End = Start + FollowCamera->GetForwardVector() * InteractRange;
	TArray<FHitResult> Hits;
	FCollisionQueryParams Params;
	Params.AddIgnoredActor(this);
	if (World->LineTraceMultiByChannel(Hits, Start, End, ECC_Visibility, Params))
	{
		// 多重射线结果通常已按距离排序，这里显式排序保证口径，
		// 不依赖引擎实现细节（命中数很少，排序开销可忽略）
		Hits.Sort([](const FHitResult& A, const FHitResult& B)
		{
			return A.Distance < B.Distance;
		});
		for (const FHitResult& Hit : Hits)
		{
			AActor* HitActor = Hit.GetActor();
			if (!HitActor) continue;
			if (ALDCampNpcCharacter* Npc = Cast<ALDCampNpcCharacter>(HitActor))
			{
				if (!Npc->IsAlive()) continue; // 尸体碰撞已关，穿过继续看
				// NPC 在最前：只对话。Interact 返回 false（距离超
				// NPC 的 InteractRange）也不回落采集其身后采集物，
				// 玩家瞄的是 NPC，误采比无反应更糟
				Npc->Interact(this);
				return;
			}
			if (ALDInfectedCharacter* Infected = Cast<ALDInfectedCharacter>(HitActor))
			{
				// 存活感染者不处理、继续看其后对象（口径同 NPC
				// 尸体 continue，战斗走攻击钮不走交互）；死亡
				// 感染者命中即处理、不回落采集其后采集物。先绑
				// 搜刮请求（AddUnique 防重复绑）再调 Interact
				// （45 秒窗口/300cm 距离校验在尸体侧，处理见
				// HandleCorpseLootRequested 逐项容量入包、满包
				// 留剩余）；已搜空/超时/超距返回 false 时 Toast
				// 提示状态，口径同搜刮点分支。
				if (Infected->Survival && Infected->Survival->IsAlive()) continue;
				Infected->OnCorpseLootRequested.AddUniqueDynamic(
					this, &ALDPlayerCharacter::HandleCorpseLootRequested);
				if (!Infected->Interact(this))
				{
					ShowMotorcycleActionFeedback(
						Infected->GetCorpseLootPrompt().ToString(), true);
				}
				return;
			}
			if (ALDWanderingTrader* Trader = Cast<ALDWanderingTrader>(HitActor))
			{
				// 游商：先绑开交易请求（AddUnique 防重复绑），再走
				// 游商自己的 Interact（白天到场+距离内才广播，处理
				// 见 HandleTraderOpenRequested 经 HUD 开交易面板）；
				// 不回落采集游商身后采集物，口径同 NPC 分支。夜里
				// 游商隐藏+关碰撞，射线根本选不中，不会走到这里
				Trader->OnTradeOpenRequested.AddUniqueDynamic(this, &ALDPlayerCharacter::HandleTraderOpenRequested);
				Trader->Interact(this);
				return;
			}
			if (ALDCompanionDog* Dog = Cast<ALDCompanionDog>(HitActor))
			{
				// 伙伴犬：先绑消息/收服委托（AddUnique 防重复绑），
				// 再走犬自己的 Interact（未收服/倒地喂食、已收服
				// 饥饿受伤喂食、其余跟随/待命切换，距离校验在犬
				// 侧）；不回落采集犬身后采集物，口径同 NPC/游商。
				// 倒地犬胶囊 QueryOnly 保留 Visibility 阻挡，射线
				// 仍能命中喂食复起（见 LDCompanionDog.h）
				BindCompanionDogDelegates(Dog);
				Dog->Interact(this);
				return;
			}
			if (ALDMotorcycle* Motorcycle = Cast<ALDMotorcycle>(HitActor))
			{
				// 摩托车：报废车 Interact 直达维修（扣废铁在
				// TryRepairMotorcycle，造价见交互提示）；未报
				// 废走车自己的 Interact 上车（距离校验在车侧，
				// HUD 驾驶按钮与消息 Toast 由 HUD 绑
				// OnMountedChanged/OnMotorcycleMessage 接管）。
				// 死亡状态不上车（尸体不骑车，维修侧自有守卫）；
				// 不回落采集车后采集物，口径同 NPC/犬分支
				if (Motorcycle->IsWrecked())
				{
					TryRepairMotorcycle(Motorcycle);
				}
				else if (!Survival || Survival->IsAlive())
				{
					Motorcycle->Interact(this);
					// 上车成功当刻收尾战斗状态（连发/拉弓
					// 不带上车）；上车被拒（有人骑乘等）未
					// 附着，不误清步行战斗状态。
					if (IsRidingMotorcycle()) CancelCombatStateForMount();
				}
				return;
			}
			if (ALDCropPlot* Plot = Cast<ALDCropPlot>(HitActor))
			{
				// 种植地块：先绑扣费/收获委托（AddUnique 防重复绑），
				// 再走地块自己的 Interact 分发（播种/浇水/收获/铲除）
				Plot->OnCropPlantRequested.AddUniqueDynamic(this, &ALDPlayerCharacter::HandleCropPlantRequested);
				Plot->OnCropWaterRequested.AddUniqueDynamic(this, &ALDPlayerCharacter::HandleCropWaterRequested);
				Plot->OnCropHarvested.AddUniqueDynamic(this, &ALDPlayerCharacter::HandleCropHarvested);
				const bool bHandled = Plot->Interact(this);
				// 施肥兜底（v39 堆肥批，Docs/CompostBin.md §4）：
				// 地块生长中且不缺水时 Interact 返回 false 无动作，
				// 此时背包有有机肥则消耗一份施肥（x1.5/1200 秒、
				// 不可叠）；缺水仍先浇水、成熟仍先收获，优先级天
				// 然成立。扣肥后 ApplyFertilizer 失败全额退回不吞。
				if (!bHandled && InventoryComp
					&& (Plot->GetStage() == ELDCropStage::Seed
						|| Plot->GetStage() == ELDCropStage::Sprout)
					&& !Plot->IsFertilized()
					&& InventoryComp->CountItem(LDItems::FertilizerItemId()) > 0)
				{
					if (InventoryComp->RemoveItem(LDItems::FertilizerItemId(), 1))
					{
						if (Plot->ApplyFertilizer(1.5f, 1200.f))
						{
							SyncLegacyInventoryMirror();
							ShowMotorcycleActionFeedback(
								TEXT("已施肥，生长加快"), true);
						}
						else
						{
							InventoryComp->AddItem(LDItems::FertilizerItemId(), 1);
						}
					}
				}
				return;
			}
			if (ALDLivestockPen* Pen = Cast<ALDLivestockPen>(HitActor))
			{
				// 携带抓捕动物时优先入栏（满栏/异种保留携带
				// 不吞，Toast 说明），不走喂食/收获分发
				if (AnimalCapture && AnimalCapture->IsCarrying())
				{
					ELDCaptureFailReason DeliverReason = ELDCaptureFailReason::None;
					if (AnimalCapture->TryDeliverToPen(Pen, DeliverReason))
					{
						ShowMotorcycleActionFeedback(TEXT("已入栏"), true);
					}
					else
					{
						ShowMotorcycleActionFeedback(
							ULDAnimalCaptureComponent::GetFailReasonText(DeliverReason).ToString(), false);
					}
					return;
				}
				// 畜牧围栏：先绑喂食/收获委托（AddUnique 防重复
				// 绑）再走围栏自己的 Interact 分发（有产出先
				// 收获、无产出可喂食才广播喂食请求；绑晚了喂食
				// 走骨架免费兜底、收获不广播丢产出，故必须先
				// 绑）；返回 false（空栏/已吃饱无产出/太远）时
				// Toast 提示状态，口径同搜刮点分支；不回落
				// 采集围栏后采集物，口径同菜园分支
				Pen->OnLivestockFeedRequested.AddUniqueDynamic(this, &ALDPlayerCharacter::HandleLivestockFeedRequested);
				Pen->OnLivestockHarvested.AddUniqueDynamic(this, &ALDPlayerCharacter::HandleLivestockHarvested);
				if (!Pen->Interact(this))
				{
					ShowMotorcycleActionFeedback(Pen->GetInteractPrompt().ToString(), true);
				}
				return;
			}
			if (ALDFishingSpot* Spot = Cast<ALDFishingSpot>(HitActor))
			{
				// 河湾钓点：先绑渔获/脱钩委托（AddUnique 防重复绑），
				// 再走钓点自己的 Interact 分发（开始垂钓/收竿）；开始
				// 垂钓成功记下 ActiveFishingSpot，后续 Interact 直转
				// 收竿（见本函数开头）。不回落采集钓点后采集物。
				Spot->OnFishingCaught.AddUniqueDynamic(this, &ALDPlayerCharacter::HandleFishingCaught);
				Spot->OnFishingEscaped.AddUniqueDynamic(this, &ALDPlayerCharacter::HandleFishingEscaped);
				if (Spot->Interact(this) && !Spot->IsIdle())
				{
					ActiveFishingSpot = Spot;
				}
				return;
			}
			if (ALDRainCollector* Collector = Cast<ALDRainCollector>(HitActor))
			{
				// 雨水收集器单键优先级：有可取浑水先取水（破损
				// 照常可取，同织布机口径；酸雨拦截在
				// HandleRainCollectRequested 内，不受修理分支
				// 影响）> 破损且无可取水走修理（耐久 <=30% 停
				// 集水，修理走建造组件 RepairActorPiece 同一造
				// 价公式、预置/自建同口径，修后 RefreshPauseState
				// 即时恢复集水）> 无水未破损走收集器 Interact
				// （无动作，状态看提示）。修理前自查距离（与收
				// 集器 Interact 的 Dist2D 口径一致），防射线命中
				// 却在交互距离外隔空修理。取水先绑请求（AddUnique
				// 防重复绑），再走收集器自己的 Interact（有可取
				// 浑水才广播请求，处理见 HandleRainCollectRequested
				// 容量预检）；不回落采集收集器后采集物，口径同
				// 菜园/钓点
				if (Collector->IsBroken()
					&& Collector->GetCollectableUnits() <= 0
					&& FVector::Dist2D(GetActorLocation(),
						Collector->GetActorLocation()) <= Collector->InteractRange)
				{
					const bool bRepaired = Building
						&& Building->RepairActorPiece(Collector, FName(TEXT("RainCollector")));
					if (bRepaired) Collector->RefreshPauseState();
					ShowMotorcycleActionFeedback(bRepaired
						? TEXT("雨水收集器已修理，恢复集水")
						: TEXT("材料不足，雨水收集器未修理（破损停集水）"),
						bRepaired);
					return;
				}
				Collector->OnRainCollectRequested.AddUniqueDynamic(this, &ALDPlayerCharacter::HandleRainCollectRequested);
				Collector->Interact(this);
				return;
			}
			if (ALDScavengePoint* ScavengePoint = Cast<ALDScavengePoint>(HitActor))
			{
				// 搜刮点：先绑搜刮请求（AddUnique 防重复绑），再走
				// 搜刮点自己的 Interact（有物资才广播请求，处理见
				// HandleScavengeRequested 逐项容量入包、满包留剩余）；
				// 已搜空返回 false 时 Toast 提示状态，口径同电网围栏
				// 分支；不回落采集其后采集物，同收集器分支
				ScavengePoint->OnScavengeRequested.AddUniqueDynamic(this, &ALDPlayerCharacter::HandleScavengeRequested);
				if (!ScavengePoint->Interact(this))
				{
					ShowMotorcycleActionFeedback(ScavengePoint->GetInteractPrompt().ToString(), true);
				}
				return;
			}
			if (ALDLootRefreshPoint* LootPoint = Cast<ALDLootRefreshPoint>(HitActor))
			{
				// 建筑内搜刮点刷新：处理见 HandleLootRefreshInteract
				// （逐项真入包满包留剩余）；不回落采集其后采集物，
				// 口径同搜刮点分支
				HandleLootRefreshInteract(LootPoint);
				return;
			}
			if (ALDAirdropEvent* Airdrop = Cast<ALDAirdropEvent>(HitActor))
			{
				// 空投补给箱：先绑搜刮请求（AddUnique 防重复绑），
				// 再走空投自己的 Interact（仅落地且有物资才广播
				// 请求，处理见 HandleAirdropLootRequested 逐项容量
				// 入包、满包留剩余，口径同搜刮点）；顺带补绑消息
				// 委托（BeginPlay 已绑则 AddUnique 不重复，流式晚
				// 加载漏绑时在此补上）；未落地/已搜空返回 false 时
				// Toast 提示状态，口径同搜刮点分支；不回落采集其后
				// 采集物，同搜刮点分支。战斗按钮/物品栏布局不受影响。
				Airdrop->OnLootRequested.AddUniqueDynamic(this, &ALDPlayerCharacter::HandleAirdropLootRequested);
				Airdrop->OnLootEmptied.AddUniqueDynamic(this, &ALDPlayerCharacter::HandleAirdropLootEmptied);
				Airdrop->OnAirdropMessage.AddUniqueDynamic(this, &ALDPlayerCharacter::HandleAirdropMessage);
				if (!Airdrop->Interact(this))
				{
					ShowMotorcycleActionFeedback(Airdrop->GetInteractPrompt().ToString(), true);
				}
				return;
			}
			if (ALDDistressSignal* Distress = Cast<ALDDistressSignal>(HitActor))
			{
				// 无线电求救幸存者：提示为空（待机期 HitBox 本
				// 关碰撞、正常射线选不中）穿过继续看其后对象，
				// 口径同 NPC 尸体；有提示（救援/补领）先补接
				// 围困怪回调+奖励委托（AddUnique/覆盖幂等，
				// 流式晚加载漏绑在此补上）并让 HUD 补绑消息/
				// 电台日志，再走求救自己的 Interact（距离校验
				// 在事件侧，救援成功发奖+人口、补领重广播奖励
				// 请求）；返回 false 时 Toast 提示状态（提示读
				// GetInteractPrompt），不回落采集其后采集物，
				// 口径同空投分支。谁近处理谁、防隔墙靠射线
				// 遮挡 break，与 NPC 同口径。
				if (Distress->GetInteractPrompt().IsEmpty()) continue;
				BindDistressSignalDelegates(Distress);
				if (APlayerController* PC = Cast<APlayerController>(GetController()))
				{
					if (ALDHUD* HUD = Cast<ALDHUD>(PC->GetHUD()))
					{
						if (HUD->TouchHUD)
						{
							HUD->TouchHUD->RefreshDistressBinding();
						}
					}
				}
				if (!Distress->Interact(this))
				{
					ShowMotorcycleActionFeedback(Distress->GetInteractPrompt().ToString(), true);
				}
				return;
			}
			if (ALDWaterPurifier* Purifier = Cast<ALDWaterPurifier>(HitActor))
			{
				// 净水器：先绑交互请求（AddUnique 防重复绑），再走
				// 净水器自己的 Interact（距离内才广播请求，处理见
				// HandlePurifierInteractRequested 按状态分发取净水/
				// 换滤芯/放浑水）；不回落采集净水器后采集物，口径
				// 同收集器分支
				Purifier->OnPurifierInteractRequested.AddUniqueDynamic(this, &ALDPlayerCharacter::HandlePurifierInteractRequested);
				Purifier->Interact(this);
				return;
			}
			if (ALDFermentBarrel* Barrel = Cast<ALDFermentBarrel>(HitActor))
			{
				// 发酵桶：先绑交互请求（AddUnique 防重复绑），再走
				// 发酵桶自己的 Interact（距离内才广播请求，处理见
				// HandleFermentInteractRequested 按状态分发取酿/
				// 投料）；不回落采集发酵桶后采集物，口径同净水器分支
				Barrel->OnFermentInteractRequested.AddUniqueDynamic(this, &ALDPlayerCharacter::HandleFermentInteractRequested);
				Barrel->Interact(this);
				return;
			}
			if (ALDDryingRack* DryingRack = Cast<ALDDryingRack>(HitActor))
			{
				// 晾晒架：先绑交互请求（AddUnique 防重复绑），再走
				// 晾晒架自己的 Interact（距离内才广播请求，处理见
				// HandleDryingInteractRequested 按状态分发取干货/
				// 投料）；不回落采集晾晒架后采集物，口径同发酵桶分支
				DryingRack->OnDryingInteractRequested.AddUniqueDynamic(this, &ALDPlayerCharacter::HandleDryingInteractRequested);
				DryingRack->Interact(this);
				return;
			}
			if (ALDLoom* Loom = Cast<ALDLoom>(HitActor))
			{
				// 织布机：先绑交互请求（AddUnique 防重复绑），再走
				// 织布机自己的 Interact（距离内才广播请求，处理见
				// HandleLoomInteractRequested 按状态分发取布/
				// 投纤维）；不回落采集织布机后采集物，口径同晾晒架分支
				Loom->OnLoomInteractRequested.AddUniqueDynamic(this, &ALDPlayerCharacter::HandleLoomInteractRequested);
				Loom->Interact(this);
				return;
			}
			if (ALDFishTrap* FishTrap = Cast<ALDFishTrap>(HitActor))
			{
				// 捕鱼笼：先绑交互请求（AddUnique 防重复绑），再走
				// 捕鱼笼自己的 Interact（距离内才广播请求，处理见
				// HandleFishTrapInteractRequested 按破损修理/收鱼/
				// 投饵下笼分发）；不回落采集其后采集物，口径同织布机分支
				FishTrap->OnTrapInteractRequested.AddUniqueDynamic(this, &ALDPlayerCharacter::HandleFishTrapInteractRequested);
				FishTrap->Interact(this);
				return;
			}
			if (ALDSaltPan* SaltPan = Cast<ALDSaltPan>(HitActor))
			{
				// 制盐盘：先绑交互请求（AddUnique 防重复绑），再走
				// 制盐盘自己的 Interact（距离内才广播请求，处理见
				// HandleSaltPanInteractRequested 按破损修理/取盐/
				// 注水分发）；不回落采集其后采集物，口径同织布机分支
				SaltPan->OnSaltPanInteractRequested.AddUniqueDynamic(this, &ALDPlayerCharacter::HandleSaltPanInteractRequested);
				SaltPan->Interact(this);
				return;
			}
			if (ALDWaterTank* WaterTank = Cast<ALDWaterTank>(HitActor))
			{
				// 储水罐：先绑交互请求（AddUnique 防重复绑），再走
				// 储水罐自己的 Interact（距离内才广播请求，处理见
				// HandleWaterTankInteractRequested 按破损修理/注水/
				// 取水分发）；不回落采集其后采集物，口径同织布机分支
				WaterTank->OnTankInteractRequested.AddUniqueDynamic(this, &ALDPlayerCharacter::HandleWaterTankInteractRequested);
				WaterTank->Interact(this);
				return;
			}
			if (ALDCheesePress* CheesePress = Cast<ALDCheesePress>(HitActor))
			{
				// 奶酪压制架：先绑交互请求（AddUnique 防重复绑），
				// 再走压制架自己的 Interact（距离内才广播请求，
				// 处理见 HandleCheesePressInteractRequested 按破损
				// 修理/取奶酪/投奶分发）；不回落采集其后采集物，
				// 口径同织布机分支
				CheesePress->OnCheesePressInteractRequested.AddUniqueDynamic(this, &ALDPlayerCharacter::HandleCheesePressInteractRequested);
				CheesePress->Interact(this);
				return;
			}
			if (ALDGlassworks* Glassworks = Cast<ALDGlassworks>(HitActor))
			{
				// 玻璃工坊：先绑交互请求（AddUnique 防重复绑），
				// 再走工坊自己的 Interact（距离内才广播请求，处
				// 理见 HandleGlassworksInteractRequested 按破损修
				// 理/取玻璃罐/开炉分发）；不回落采集其后采集物，
				// 口径同织布机分支
				Glassworks->OnGlassworksInteractRequested.AddUniqueDynamic(this, &ALDPlayerCharacter::HandleGlassworksInteractRequested);
				Glassworks->Interact(this);
				return;
			}
			if (ALDMill* Mill = Cast<ALDMill>(HitActor))
			{
				// 石磨磨坊：先绑交互请求（AddUnique 防重复绑），
				// 再走磨坊自己的 Interact（距离内才广播请求，处
				// 理见 HandleMillInteractRequested 按破损修理/
				// 取面粉/投小麦分发）；不回落采集其后采集物，口
				// 径同织布机分支
				Mill->OnMillInteractRequested.AddUniqueDynamic(this, &ALDPlayerCharacter::HandleMillInteractRequested);
				Mill->Interact(this);
				return;
			}
			if (ALDOilPress* OilPress = Cast<ALDOilPress>(HitActor))
			{
				// 榨油坊：先绑交互请求（AddUnique 防重复绑），再
				// 走榨油坊自己的 Interact（距离内才广播请求，处
				// 理见 HandleOilPressInteractRequested 按破损修
				// 理/取食用油/投种子分发）；不回落采集其后采集
				// 物，口径同织布机分支
				OilPress->OnOilPressInteractRequested.AddUniqueDynamic(this, &ALDPlayerCharacter::HandleOilPressInteractRequested);
				OilPress->Interact(this);
				return;
			}
			if (ALDPottery* Pottery = Cast<ALDPottery>(HitActor))
			{
				// 陶器坊：先绑交互请求（AddUnique 防重复绑），再
				// 走陶器坊自己的 Interact（距离内才广播请求，处
				// 理见 HandlePotteryInteractRequested 按破损修
				// 理/取陶罐/投黏土木炭分发）；不回落采集其后采
				// 集物，口径同织布机分支
				Pottery->OnPotteryInteractRequested.AddUniqueDynamic(this, &ALDPlayerCharacter::HandlePotteryInteractRequested);
				Pottery->Interact(this);
				return;
			}
			if (ALDClayPot* ClayPot = Cast<ALDClayPot>(HitActor))
			{
				// 陶罐容器：先绑交互请求再调 Interact（处理见
				// HandleClayPotInteractRequested）；不回落采集
				ClayPot->OnClayPotInteractRequested.AddUniqueDynamic(this, &ALDPlayerCharacter::HandleClayPotInteractRequested);
				ClayPot->Interact(this);
				return;
			}
			if (ALDSilkwormRack* SilkwormRack = Cast<ALDSilkwormRack>(HitActor))
			{
				// 蚕架：先绑交互请求再调 Interact（处理见
				// HandleSilkwormRackInteractRequested 破损修理>
				// 取丝>投饲料）；不回落采集
				SilkwormRack->OnSilkwormRackInteractRequested.AddUniqueDynamic(this, &ALDPlayerCharacter::HandleSilkwormRackInteractRequested);
				SilkwormRack->Interact(this);
				return;
			}
			if (ALDDyeVat* DyeVat = Cast<ALDDyeVat>(HitActor))
			{
				// 染坊：先绑交互请求再调 Interact（处理见
				// HandleDyeVatInteractRequested 破损修理>取货>
				// 投料）；不回落采集
				DyeVat->OnDyeVatInteractRequested.AddUniqueDynamic(this, &ALDPlayerCharacter::HandleDyeVatInteractRequested);
				DyeVat->Interact(this);
				return;
			}
			if (ALDStill* Still = Cast<ALDStill>(HitActor))
			{
				// 蒸馏器：先绑交互请求再调 Interact（处理见
				// HandleStillInteractRequested 破损修理>取酒>
				// 投料）；不回落采集
				Still->OnStillInteractRequested.AddUniqueDynamic(this, &ALDPlayerCharacter::HandleStillInteractRequested);
				Still->Interact(this);
				return;
			}
			if (ALDScarecrow* Scarecrow = Cast<ALDScarecrow>(HitActor))
			{
				// 稻草人诱饵：先绑修理请求（AddUnique 防重复绑），
				// 再走稻草人自己的 Interact（破损态广播修理请求、
				// 处理见 HandleScarecrowRepairRequested 扣
				// RepairCosts 修满；完好态切换引怪开关、提示文案
				// 转 Toast）；不回落采集其后采集物，口径同织布机
				// 分支。超距返回 false 时 Toast 状态提示不静默。
				Scarecrow->OnRepairRequested.AddUniqueDynamic(this, &ALDPlayerCharacter::HandleScarecrowRepairRequested);
				if (!Scarecrow->Interact(this))
				{
					ShowMotorcycleActionFeedback(Scarecrow->GetInteractPrompt().ToString(), false);
				}
				else if (!Scarecrow->IsBroken())
				{
					ShowMotorcycleActionFeedback(Scarecrow->GetInteractPrompt().ToString(), true);
				}
				return;
			}
			if (ALDGreenhouse* Greenhouse = Cast<ALDGreenhouse>(HitActor))
			{
				// 温室大棚：Interact 内部分发破损修理请求（建造
				// 组件绑修理委托并 Toast 结果、反馈文案留空防双
				// Toast）/开关通风口（反馈文案在此转 Toast）；
				// 返回 false（超距/破损无修理监听）时反馈文案或
				// 状态提示走 PlayUIError+Toast，不静默。不回落
				// 采集其后采集物，口径同发酵桶分支。修理委托由
				// 建造组件绑定（预置座 BeginPlay 扫描、自建座
				// 生成时绑），此处不重复绑。
				const bool bHandled = Greenhouse->Interact(this);
				const FText Feedback = Greenhouse->GetLastInteractFeedback();
				if (!Feedback.IsEmpty())
				{
					ShowMotorcycleActionFeedback(Feedback.ToString(), bHandled);
				}
				else if (!bHandled)
				{
					ShowMotorcycleActionFeedback(
						Greenhouse->GetInteractPrompt().ToString(), false);
				}
				return;
			}
			if (ALDWeatherStation* Station = Cast<ALDWeatherStation>(HitActor))
			{
				// 气象站：查看/修理分发见 InteractWeatherStation
				// （口径同温室分支）；不回落采集其后采集物
				InteractWeatherStation(Station);
				return;
			}
			if (ALDRadioTower* Tower = Cast<ALDRadioTower>(HitActor))
			{
				// 信号塔：查看状态/修理分发见 InteractRadioTower
				// （口径同气象站分支）；不回落采集其后采集物
				InteractRadioTower(Tower);
				return;
			}
			if (ALDSolarPanel* SolarPanel = Cast<ALDSolarPanel>(HitActor))
			{
				// 太阳能板：查看出力/修理分发见 InteractSolarPanel
				// （口径同气象站分支）；不回落采集其后采集物
				InteractSolarPanel(SolarPanel);
				return;
			}
			if (ALDBatteryBank* BatteryBank = Cast<ALDBatteryBank>(HitActor))
			{
				// 蓄电池组：查看电量/修理分发见
				// InteractBatteryBank（口径同太阳能板分支）；
				// 不回落采集其后采集物
				InteractBatteryBank(BatteryBank);
				return;
			}
			if (ALDCompostBin* CompostBin = Cast<ALDCompostBin>(HitActor))
			{
				// 堆肥箱：先绑交互请求（AddUnique 防重复绑），
				// 再走堆肥箱自己的 Interact（距离内才广播请求，
				// 处理见 HandleCompostInteractRequested 按建议
				// 动作分因分发取肥/投料/料仓满）；不回落采集其
				// 后采集物，口径同晾晒架分支
				CompostBin->OnCompostInteractRequested.AddUniqueDynamic(this, &ALDPlayerCharacter::HandleCompostInteractRequested);
				CompostBin->Interact(this);
				return;
			}
			if (ALDIrrigation* Irrigation = Cast<ALDIrrigation>(HitActor))
			{
				// 灌溉塔：开关/破损修理分发见 InteractIrrigation
				// （口径同温室分支）；不回落采集其后采集物
				InteractIrrigation(Irrigation);
				return;
			}
			if (ALDBeehive* Beehive = Cast<ALDBeehive>(HitActor))
			{
				// 蜂箱：先绑收获/安家/被蛰委托（AddUnique 防重
				// 复绑），再走蜂箱自己的 Interact（有存货才广播
				// 收获请求，处理见 HandleBeehiveHarvestRequested
				// 按容量收获、满包不吞不蛰）；无存货返回 false
				// 时 Toast 提示状态（空箱等安家/停产原因），口
				// 径同围栏分支；不回落采集其后采集物
				BindBeehiveDelegates(Beehive);
				if (!Beehive->Interact(this))
				{
					ShowMotorcycleActionFeedback(Beehive->GetInteractPrompt().ToString(), true);
				}
				return;
			}
			if (ALDCandleStand* CandleStand = Cast<ALDCandleStand>(HitActor))
			{
				// 烛台：先绑交互/点燃委托再走烛台自己的 Interact
				// （距离内广播请求，处理见
				// HandleCandleInteractRequested 按破损修理/熄灭/
				// 点燃/加蜡分发）；不回落采集其后采集物
				BindCandleStandDelegates(CandleStand);
				if (!CandleStand->Interact(this))
				{
					ShowMotorcycleActionFeedback(CandleStand->GetInteractPrompt().ToString(), true);
				}
				return;
			}
			if (ALDTanningRack* TanningRack = Cast<ALDTanningRack>(HitActor))
			{
				// 鞣皮架：先绑交互委托再走鞣皮架自己的 Interact
				// （处理见 HandleTanningInteractRequested 按破损
				// 修理/取皮革/投兽皮分发）；不回落采集其后采集物
				BindTanningRackDelegates(TanningRack);
				if (!TanningRack->Interact(this))
				{
					ShowMotorcycleActionFeedback(TanningRack->GetInteractPrompt().ToString(), true);
				}
				return;
			}
			if (ALDWindTurbine* WindTurbine = Cast<ALDWindTurbine>(HitActor))
			{
				// 风力发电机：先绑交互/修理委托再走风机自己的
				// Interact（破损广播修理请求、未破损广播交互请
				// 求，处理见 HandleWindTurbine* 按破损修理/开关
				// 分发）；不回落采集其后采集物
				BindWindTurbineDelegates(WindTurbine);
				if (!WindTurbine->Interact(this))
				{
					ShowMotorcycleActionFeedback(WindTurbine->GetInteractPrompt().ToString(), true);
				}
				return;
			}
			if (ALDKiln* Kiln = Cast<ALDKiln>(HitActor))
			{
				// 土窑：先绑交互委托再走土窑自己的 Interact（处
				// 理见 HandleKilnInteractRequested 按破损修理/取
				// 炭/开窑分发）；不回落采集其后采集物
				BindKilnDelegates(Kiln);
				if (!Kiln->Interact(this))
				{
					ShowMotorcycleActionFeedback(Kiln->GetInteractPrompt().ToString(), true);
				}
				return;
			}
			if (ALDSmokehouse* Smokehouse = Cast<ALDSmokehouse>(HitActor))
			{
				// 熏肉架：先绑交互委托再走熏肉架自己的 Interact
				// （处理见 HandleSmokehouseInteractRequested 按破
				// 损修理/取熏肉/投柴/挂肉/备柴分发）；不回落采
				// 集其后采集物
				BindSmokehouseDelegates(Smokehouse);
				if (!Smokehouse->Interact(this))
				{
					ShowMotorcycleActionFeedback(Smokehouse->GetInteractPrompt().ToString(), true);
				}
				return;
			}
			if (ALDGenerator* Generator = Cast<ALDGenerator>(HitActor))
			{
				// 发电机：先绑交互请求再调 Interact（分发停机/
				// 加油/开机见 HandleGeneratorInteractRequested）；
				// 不回落采集其后采集物，口径同净水器分支
				Generator->OnGeneratorInteractRequested.AddUniqueDynamic(this, &ALDPlayerCharacter::HandleGeneratorInteractRequested);
				Generator->Interact(this);
				return;
			}
			if (ALDElectricFence* Fence = Cast<ALDElectricFence>(HitActor))
			{
				// 电网围栏：修理委托由建造组件绑定（预置段
				// BeginPlay 扫描、自建段生成时绑）；Interact
				// 返回 false（满耐久/无监听）时 Toast 提示状态
				if (!Fence->Interact(this))
				{
					ShowMotorcycleActionFeedback(Fence->GetInteractPrompt().ToString(), true);
				}
				return;
			}
			if (ALDAutoTurret* Turret = Cast<ALDAutoTurret>(HitActor))
			{
				// 自动弩塔：修理/装填委托由建造组件绑定（预置座
				// BeginPlay 扫描、自建座生成时绑）；Interact 返回
				// false（满耐久满弹仓/无箭等）时 Toast 提示状态，
				// 口径同电网围栏分支
				if (!Turret->Interact(this))
				{
					ShowMotorcycleActionFeedback(Turret->GetInteractPrompt().ToString(), true);
				}
				return;
			}
			if (ALDSearchlight* Searchlight = Cast<ALDSearchlight>(HitActor))
			{
				// 探照灯：修理委托由建造组件绑定（预置灯
				// BeginPlay 扫描、自建灯生成时绑）；Interact
				// 损坏时广播修理、其余切换手动覆盖，返回
				// false（损坏但无修理监听等）时 Toast 提示
				// 状态，口径同电网围栏分支
				if (!Searchlight->Interact(this))
				{
					ShowMotorcycleActionFeedback(Searchlight->GetInteractPrompt().ToString(), true);
				}
				return;
			}
			if (ALDStorageChest* Chest = Cast<ALDStorageChest>(HitActor))
			{
				// 储物箱：先绑开箱请求（AddUnique 防重复绑），再走
				// 箱子自己的 Interact（距离内才开盖广播，处理见
				// HandleChestOpenRequested 经 HUD 开储物面板）；
				// 不回落采集箱后采集物，口径同收集器分支
				Chest->OnChestOpenRequested.AddUniqueDynamic(this, &ALDPlayerCharacter::HandleChestOpenRequested);
				Chest->Interact(this);
				return;
			}
			if (ALDRootCellar* Cellar = Cast<ALDRootCellar>(HitActor))
			{
				// 地窖：先绑开窖请求（AddUnique 防重复绑），再走
				// 地窖自己的 Interact（距离内才开盖广播，处理见
				// HandleCellarOpenRequested 经 HUD 开地窖面板；
				// 破损照常开窖取物）；不回落采集窖后采集物，
				// 口径同储物箱分支
				Cellar->OnCellarOpenRequested.AddUniqueDynamic(this, &ALDPlayerCharacter::HandleCellarOpenRequested);
				Cellar->Interact(this);
				return;
			}
			if (ALDDeathCache* Cache = Cast<ALDDeathCache>(HitActor))
			{
				// 遗物包回收：距离内一键回收进背包（满包/超重
				// 装不下的剩余留在包内不吞）；返回 false（满包
				// 一件装不下/超距）Toast 提示状态（含剩余时长），
				// 不回落采集包后采集物，口径同储物箱分支
				if (!Cache->Interact(this))
				{
					ShowMotorcycleActionFeedback(Cache->GetInteractPrompt().ToString(), true);
				}
				return;
			}
			if (ALDWorkbench* Bench = Cast<ALDWorkbench>(HitActor))
			{
				// 工作台：Interact 先登记站标记（高级配方解锁），
				// 再经 HUD 打开制作/建造面板（面板归 TouchHUD
				// 所有，SetCraftBuildOpen 打开时按当前组件刷新，
				// 行内即显示可制作/需在工作台旁）。HUD 未就绪
				// （无控制器/非 ALDHUD）时站登记已生效，玩家仍可
				// 从收纳盒开面板，不回落采集台后采集物
				if (Bench->Interact(this))
				{
					if (APlayerController* PC = Cast<APlayerController>(GetController()))
					{
						if (ALDHUD* HUD = Cast<ALDHUD>(PC->GetHUD()))
						{
							if (HUD->TouchHUD)
							{
								HUD->TouchHUD->SetCraftBuildOpen(true);
							}
						}
					}
				}
				return;
			}
			if (ALDBedroll* Bedroll = Cast<ALDBedroll>(HitActor))
			{
				// 床铺：先绑睡眠消息+黑屏请求委托（消息 AddUnique
				// 防重复绑、黑屏单播 BindDynamic 覆盖同值），再走
				// 床铺自己的 Interact（昼夜/夜袭/附近感染者/每夜
				// 一次判定在床铺侧，判定通过先播黑屏全黑再结算）；
				// 不回落采集床后采集物，口径同工作台/储物箱分支
				Bedroll->OnSleepMessage.AddUniqueDynamic(this, &ALDPlayerCharacter::HandleSleepMessage);
				Bedroll->OnSleepFadeRequested.BindDynamic(this, &ALDPlayerCharacter::HandleSleepFadeRequested);
				Bedroll->Interact(this);
				return;
			}
			if (ALDFastTravelSign* Sign = Cast<ALDFastTravelSign>(HitActor))
			{
				// 快速旅行路牌：开面板/解锁消息委托归 HUD 所有并已
				// 预绑（走近解锁 Toast 靠预绑），此处先让 HUD 补绑
				// 一次保证当前牌已绑（流式刚生成的牌补绑定时器可能
				// 还没扫到），再走路牌自己的 Interact（解锁兜底+
				// 广播开旅行面板）；不回落采集牌后采集物，口径同
				// 床铺分支。HUD 未就绪时仍调 Interact 解锁本牌并
				// Toast 提示状态，不假装面板已开。
				ULDTouchHUDWidget* TouchHUD = nullptr;
				if (APlayerController* PC = Cast<APlayerController>(GetController()))
				{
					if (ALDHUD* HUD = Cast<ALDHUD>(PC->GetHUD()))
					{
						TouchHUD = HUD->TouchHUD;
					}
				}
				if (TouchHUD)
				{
					TouchHUD->RefreshFastTravelSignBindings();
					Sign->Interact(this);
				}
				else
				{
					Sign->Interact(this);
					ShowMotorcycleActionFeedback(Sign->GetInteractPrompt().ToString(), true);
				}
				return;
			}
			if (ALDCampfire* Campfire = Cast<ALDCampfire>(HitActor))
			{
				// 篝火添柴/点燃/修理（扣料在篝火侧）；失败报原因
				if (!Campfire->Interact(this))
				{
					ShowMotorcycleActionFeedback(Campfire->GetInteractPrompt().ToString(), true);
				}
				return;
			}
			if (ALDSpikeTrap* SpikeTrap = Cast<ALDSpikeTrap>(HitActor))
			{
				if (!SpikeTrap->Interact(this))
				{
					ShowMotorcycleActionFeedback(SpikeTrap->GetInteractPrompt().ToString(), true);
				}
				return;
			}
			if (ALDSnareTrap* SnareTrap = Cast<ALDSnareTrap>(HitActor))
			{
				// 捕兽陷阱：放饵/修理/收获委托由建造组件绑定
				// （预置座 BeginPlay 扫描、自建座生成时绑，无监听
				// 不免费武装/收获）；返回 false（已武装/材料不足
				// 等）Toast 提示状态，口径同尖刺陷阱分支
				if (!SnareTrap->Interact(this))
				{
					ShowMotorcycleActionFeedback(SnareTrap->GetInteractPrompt().ToString(), true);
				}
				return;
			}
			if (ALDTripwireAlarm* Tripwire = Cast<ALDTripwireAlarm>(HitActor))
			{
				if (!Tripwire->Interact(this))
				{
					ShowMotorcycleActionFeedback(Tripwire->GetInteractPrompt().ToString(), true);
				}
				return;
			}
			if (ALDWatchtower* Watchtower = Cast<ALDWatchtower>(HitActor))
			{
				// 瞭望塔：经 HUD 打开驻守面板（指派/撤下驻守
				// NPC + 警戒启用/停用，见 OpenWatchtowerGarrison；
				// 射线长即 InteractRange，距离已在本分支保证）。
				// HUD 未就绪/面板建不出时回退旧行为：Interact
				// 切换警戒 + Toast 当前状态文案（半径/驻守/
				// 警报）；不回落采集塔后采集物，口径同绊索分支。
				ULDTouchHUDWidget* TouchHUD = nullptr;
				if (APlayerController* PC = Cast<APlayerController>(GetController()))
				{
					if (ALDHUD* HUD = Cast<ALDHUD>(PC->GetHUD()))
					{
						TouchHUD = HUD->TouchHUD;
					}
				}
				if (!TouchHUD || !TouchHUD->OpenWatchtowerGarrison(Watchtower))
				{
					Watchtower->Interact(this);
					ShowMotorcycleActionFeedback(Watchtower->GetInteractPrompt().ToString(), true);
				}
				return;
			}
			if (ALDClimbable* Climbable = Cast<ALDClimbable>(HitActor))
			{
				// 梯子/可攀爬墙面：走近按交互上梯（距离/占用
				// 校验在 TryStartClimbing；太远失败 Toast 提示
				// 走近，不回落采集梯后采集物，口径同收集器分支）
				if (!Climbable->Interact(this))
				{
					ShowMotorcycleActionFeedback(
						TEXT("走近一点再攀爬"), false);
				}
				return;
			}
			if (ALDZipline* Zipline = Cast<ALDZipline>(HitActor))
			{
				// 滑索起点锚柱：走近按交互上索（距离/占用/几何
				// 校验在 TryStartZiplining；失败 Toast 提示原因，
				// 不回落采集锚柱后采集物，口径同攀爬分支）
				if (!Zipline->Interact(this))
				{
					ShowMotorcycleActionFeedback(
						Zipline->IsRideableGeometry()
							? TEXT("走近一点再上滑索")
							: Zipline->GetInteractPrompt().ToString(),
						false);
				}
				return;
			}
			if (ALDWildlifeAnimal* Wild = Cast<ALDWildlifeAnimal>(HitActor))
			{
				// 野生动物：可抓物种（鸡/山羊）走诱饵抓捕，
				// 不可抓物种提示；不回落采集其后采集物
				if (AnimalCapture && ULDAnimalCaptureComponent::IsCapturableSpecies(Wild->GetSpecies()))
				{
					ELDCaptureFailReason CapReason = ELDCaptureFailReason::None;
					if (AnimalCapture->TryCapture(Wild, CapReason))
					{
						ShowMotorcycleActionFeedback(TEXT("抓捕成功，带回围栏入栏"), true);
					}
					else if (CapReason == ELDCaptureFailReason::None)
					{
						ShowMotorcycleActionFeedback(TEXT("抓捕失败，动物受惊逃跑了"), false);
					}
					else
					{
						ShowMotorcycleActionFeedback(
							ULDAnimalCaptureComponent::GetFailReasonText(CapReason).ToString(), false);
					}
				}
				else
				{
					ShowMotorcycleActionFeedback(TEXT("这种动物抓不了"), false);
				}
				return;
			}
			if (ALDGatherable* Node = Cast<ALDGatherable>(HitActor))
			{
				Node->Harvest(this);
				return;
			}
			// 撞上不可交互物 = 遮挡，其后对象全部作废，跳到近距兜底
			// 时也要靠下方遮挡检查挡住隔墙 NPC
			break;
		}
	}

	// ---- 2) 近距兜底：身前最近的存活 NPC / 到场游商 / 伙伴犬 / 摩托车 ----
	// ECC_Pawn 球形重叠找候选（NPC/游商/犬胶囊、摩托碰撞盒在
	// Pawn 通道；倒地犬胶囊忽略 Pawn 通道，近距兜底选不中，
	// 靠上方射线命中喂食）；只认相机前方半球（背对的不触发），
	// 且逐个做遮挡射线防隔墙对话/交易/喂犬/上车。谁近处理谁，
	// 与射线分支同口径。
	TArray<FOverlapResult> Overlaps;
	FCollisionShape Sphere = FCollisionShape::MakeSphere(InteractRange);
	if (!World->OverlapMultiByChannel(Overlaps, GetActorLocation(),
			FQuat::Identity, ECC_Pawn, Sphere, Params))
	{
		return;
	}
	const FVector CamForward = FollowCamera->GetForwardVector();
	ALDCampNpcCharacter* BestNpc = nullptr;
	ALDWanderingTrader* BestTrader = nullptr;
	ALDCompanionDog* BestDog = nullptr;
	ALDMotorcycle* BestMotorcycle = nullptr;
	ALDGenerator* BestGenerator = nullptr;
	ALDFastTravelSign* BestSign = nullptr;
	ALDElectricFence* BestFence = nullptr;
	ALDAutoTurret* BestTurret = nullptr;
	ALDSearchlight* BestSearchlight = nullptr;
	ALDWatchtower* BestWatchtower = nullptr;
	ALDScarecrow* BestScarecrow = nullptr;
	ALDLivestockPen* BestPen = nullptr;
	ALDDeathCache* BestDeathCache = nullptr;
	ALDRootCellar* BestCellar = nullptr;
	ALDWeatherStation* BestWeatherStation = nullptr;
	ALDRadioTower* BestRadioTower = nullptr;
	ALDSolarPanel* BestSolarPanel = nullptr;
	ALDBatteryBank* BestBatteryBank = nullptr;
	ALDCompostBin* BestCompostBin = nullptr;
	ALDIrrigation* BestIrrigation = nullptr;
	ALDBeehive* BestBeehive = nullptr;
	ALDCandleStand* BestCandleStand = nullptr;
	ALDTanningRack* BestTanningRack = nullptr;
	ALDWindTurbine* BestWindTurbine = nullptr;
	ALDKiln* BestKiln = nullptr;
	ALDSmokehouse* BestSmokehouse = nullptr;
	ALDSnareTrap* BestSnareTrap = nullptr;
	ALDLootRefreshPoint* BestLootRefresh = nullptr;
	ALDDistressSignal* BestDistress = nullptr;
	float BestDistSq = 1.0e30f;
	for (const FOverlapResult& Overlap : Overlaps)
	{
		AActor* Candidate = Overlap.GetActor();
		ALDCampNpcCharacter* Npc = Cast<ALDCampNpcCharacter>(Candidate);
		ALDWanderingTrader* Trader = Cast<ALDWanderingTrader>(Candidate);
		ALDCompanionDog* Dog = Cast<ALDCompanionDog>(Candidate);
		ALDMotorcycle* Motorcycle = Cast<ALDMotorcycle>(Candidate);
		ALDGenerator* Generator = Cast<ALDGenerator>(Candidate);
		ALDFastTravelSign* Sign = Cast<ALDFastTravelSign>(Candidate);
		ALDElectricFence* Fence = Cast<ALDElectricFence>(Candidate);
		ALDAutoTurret* Turret = Cast<ALDAutoTurret>(Candidate);
		ALDSearchlight* Searchlight = Cast<ALDSearchlight>(Candidate);
		ALDWatchtower* Watchtower = Cast<ALDWatchtower>(Candidate);
		ALDScarecrow* Scarecrow = Cast<ALDScarecrow>(Candidate);
		ALDLivestockPen* Pen = Cast<ALDLivestockPen>(Candidate);
		ALDDeathCache* DeathCache = Cast<ALDDeathCache>(Candidate);
		ALDRootCellar* Cellar = Cast<ALDRootCellar>(Candidate);
		ALDWeatherStation* WeatherStation = Cast<ALDWeatherStation>(Candidate);
		ALDRadioTower* RadioTower = Cast<ALDRadioTower>(Candidate);
		ALDSolarPanel* SolarPanel = Cast<ALDSolarPanel>(Candidate);
		ALDBatteryBank* BatteryBank = Cast<ALDBatteryBank>(Candidate);
		ALDCompostBin* CompostBin = Cast<ALDCompostBin>(Candidate);
		ALDIrrigation* Irrigation = Cast<ALDIrrigation>(Candidate);
		ALDBeehive* Beehive = Cast<ALDBeehive>(Candidate);
		ALDCandleStand* CandleStand = Cast<ALDCandleStand>(Candidate);
		ALDTanningRack* TanningRack = Cast<ALDTanningRack>(Candidate);
		ALDWindTurbine* WindTurbine = Cast<ALDWindTurbine>(Candidate);
		ALDKiln* Kiln = Cast<ALDKiln>(Candidate);
		ALDSmokehouse* Smokehouse = Cast<ALDSmokehouse>(Candidate);
		ALDSnareTrap* SnareTrap = Cast<ALDSnareTrap>(Candidate);
		ALDLootRefreshPoint* LootRefresh = Cast<ALDLootRefreshPoint>(Candidate);
		ALDDistressSignal* Distress = Cast<ALDDistressSignal>(Candidate);
		// 求救幸存者只在有交互提示时算候选（事件进行中救援/
		// 补领窗口；待机期 HitBox 关碰撞本就扫不到，提示判
		// 定再兜一层防待机锚点误触发）
		const bool bDistressCandidate = Distress
			&& !Distress->GetInteractPrompt().IsEmpty();
		// 存活 NPC、白天到场游商、伙伴犬或摩托车才算候选（夜里
		// 游商碰撞已关，重叠本就选不中，IsPresent 再兜一层；犬
		// 不分收服与否都是候选，未收服喂食收服、已收服喂食/
		// 切换模式；摩托报废/有人骑乘时车侧 Interact 自行拒绝
		// 并给消息，仍算候选防隔车误触发身后 NPC）
		if ((!Npc || !Npc->IsAlive()) && (!Trader || !Trader->IsPresent())
			&& !Dog && !Motorcycle && !Generator && !Fence && !Turret && !Searchlight
			&& !Watchtower && !Scarecrow
			&& !Sign && !Pen && !DeathCache && !Cellar && !WeatherStation && !RadioTower && !SolarPanel && !BatteryBank && !CompostBin && !Irrigation && !Beehive && !CandleStand && !TanningRack && !WindTurbine && !Kiln && !Smokehouse && !SnareTrap && !LootRefresh
			&& !bDistressCandidate) continue;
		const FVector ToCandidate = Candidate->GetActorLocation() - GetActorLocation();
		const float DistSq = ToCandidate.SizeSquared();
		if (DistSq >= BestDistSq) continue;
		if (FVector::DotProduct(ToCandidate.GetSafeNormal(), CamForward) <= 0.f)
		{
			continue; // 在身后：不触发，避免按交互键跟背后的人对话/交易/喂犬/上车
		}
		// 遮挡检查：玩家 -> 候选中心射线若先撞上别的 Actor（墙等）
		// 且撞点明显在候选之前，则被挡。留 60cm 余量容忍先撞到
		// 候选自身胶囊/网格边缘（胶囊半径 34cm）与站位贴墙
		FHitResult BlockHit;
		FCollisionQueryParams BlockParams;
		BlockParams.AddIgnoredActor(this);
		BlockParams.AddIgnoredActor(Candidate);
		const float CandidateDist = FMath::Sqrt(DistSq);
		if (World->LineTraceSingleByChannel(BlockHit, GetActorLocation(),
				Candidate->GetActorLocation(), ECC_Visibility, BlockParams)
			&& BlockHit.Distance < CandidateDist - 60.f)
		{
			continue; // 隔墙/隔障碍，不对话/交易/喂犬/上车
		}
		BestNpc = Npc;
		BestTrader = Trader;
		BestDog = Dog;
		BestMotorcycle = Motorcycle;
		BestGenerator = Generator;
		BestSign = Sign;
		BestFence = Fence;
		BestTurret = Turret;
		BestSearchlight = Searchlight;
		BestWatchtower = Watchtower;
		BestScarecrow = Scarecrow;
		BestPen = Pen;
		BestDeathCache = DeathCache;
		BestCellar = Cellar;
		BestWeatherStation = WeatherStation;
		BestRadioTower = RadioTower;
		BestSolarPanel = SolarPanel;
		BestBatteryBank = BatteryBank;
		BestCompostBin = CompostBin;
		BestIrrigation = Irrigation;
		BestBeehive = Beehive;
		BestCandleStand = CandleStand;
		BestTanningRack = TanningRack;
		BestWindTurbine = WindTurbine;
		BestKiln = Kiln;
		BestSmokehouse = Smokehouse;
		BestSnareTrap = SnareTrap;
		BestLootRefresh = LootRefresh;
		BestDistress = bDistressCandidate ? Distress : nullptr;
		BestDistSq = DistSq;
	}
	if (BestDistress)
	{
		// 近距兜底求救幸存者：口径同射线分支（先补接围困怪
		// 回调+奖励委托并让 HUD 补绑消息/电台日志，再
		// Interact 救援/补领；HitBox 对 Pawn 通道 Block 供
		// 球形重叠扫到，遮挡检查已在候选筛选时做过防隔墙，
		// 距离最终校验在事件侧 InteractRange）
		BindDistressSignalDelegates(BestDistress);
		if (APlayerController* PC = Cast<APlayerController>(GetController()))
		{
			if (ALDHUD* HUD = Cast<ALDHUD>(PC->GetHUD()))
			{
				if (HUD->TouchHUD)
				{
					HUD->TouchHUD->RefreshDistressBinding();
				}
			}
		}
		if (!BestDistress->Interact(this))
		{
			ShowMotorcycleActionFeedback(BestDistress->GetInteractPrompt().ToString(), true);
		}
	}
	else if (BestSign)
	{
		// 近距兜底路牌：口径同射线分支（先让 HUD 补绑委托再
		// Interact 开旅行面板；HUD 未就绪只解锁+提示状态）。
		// 路牌命中盒 Pawn 通道 Block 已备好（同篝火口径），
		// 球形重叠能扫到；距离最终校验在路牌侧 InteractRange。
		ULDTouchHUDWidget* TouchHUD = nullptr;
		if (APlayerController* PC = Cast<APlayerController>(GetController()))
		{
			if (ALDHUD* HUD = Cast<ALDHUD>(PC->GetHUD()))
			{
				TouchHUD = HUD->TouchHUD;
			}
		}
		if (TouchHUD)
		{
			TouchHUD->RefreshFastTravelSignBindings();
			BestSign->Interact(this);
		}
		else
		{
			BestSign->Interact(this);
			ShowMotorcycleActionFeedback(BestSign->GetInteractPrompt().ToString(), true);
		}
	}
	else if (BestGenerator)
	{
		BestGenerator->OnGeneratorInteractRequested.AddUniqueDynamic(this, &ALDPlayerCharacter::HandleGeneratorInteractRequested);
		BestGenerator->Interact(this);
	}
	else if (BestFence)
	{
		if (!BestFence->Interact(this))
		{
			ShowMotorcycleActionFeedback(BestFence->GetInteractPrompt().ToString(), true);
		}
	}
	else if (BestTurret)
	{
		// 近距兜底弩塔：修理/装填口径同射线分支
		if (!BestTurret->Interact(this))
		{
			ShowMotorcycleActionFeedback(BestTurret->GetInteractPrompt().ToString(), true);
		}
	}
	else if (BestSearchlight)
	{
		// 近距兜底探照灯：修理/手动覆盖口径同射线分支
		if (!BestSearchlight->Interact(this))
		{
			ShowMotorcycleActionFeedback(BestSearchlight->GetInteractPrompt().ToString(), true);
		}
	}
	else if (BestWatchtower)
	{
		// 近距兜底瞭望塔：开驻守面板口径同射线分支（HitBox
		// Pawn Overlap 供球形重叠扫到；遮挡检查已在候选筛选
		// 时做过。球半径即 InteractRange，面板打开不再另做
		// 距离校验；HUD 未就绪回退 Interact 切换，距离最终
		// 校验在塔侧 InteractRange）
		ULDTouchHUDWidget* TouchHUD = nullptr;
		if (APlayerController* PC = Cast<APlayerController>(GetController()))
		{
			if (ALDHUD* HUD = Cast<ALDHUD>(PC->GetHUD()))
			{
				TouchHUD = HUD->TouchHUD;
			}
		}
		if (!TouchHUD || !TouchHUD->OpenWatchtowerGarrison(BestWatchtower))
		{
			BestWatchtower->Interact(this);
			ShowMotorcycleActionFeedback(BestWatchtower->GetInteractPrompt().ToString(), true);
		}
	}
	else if (BestScarecrow)
	{
		// 近距兜底稻草人：开关/破损修理口径同射线分支
		// （HitBox Pawn Overlap 供球形重叠扫到；遮挡检查已
		// 在候选筛选时做过，距离最终校验在稻草人侧
		// InteractRange）
		BestScarecrow->OnRepairRequested.AddUniqueDynamic(this, &ALDPlayerCharacter::HandleScarecrowRepairRequested);
		if (!BestScarecrow->Interact(this))
		{
			ShowMotorcycleActionFeedback(BestScarecrow->GetInteractPrompt().ToString(), false);
		}
		else if (!BestScarecrow->IsBroken())
		{
			ShowMotorcycleActionFeedback(BestScarecrow->GetInteractPrompt().ToString(), true);
		}
	}
	else if (BestDeathCache)
	{
		// 近距兜底遗物包：回收口径同射线分支（HitBox 对 Pawn
		// 通道 Overlap 供球形重叠扫到、不挡路；遮挡检查已在
		// 候选筛选时做过，距离最终校验在包侧 InteractRange）
		if (!BestDeathCache->Interact(this))
		{
			ShowMotorcycleActionFeedback(BestDeathCache->GetInteractPrompt().ToString(), true);
		}
	}
	else if (BestCellar)
	{
		// 近距兜底地窖：先绑开窖请求再 Interact，口径同射线
		// 分支（HitBox 对 Pawn 通道 Block 供球形重叠扫到；
		// 遮挡检查已在候选筛选时做过，距离最终校验在窖侧
		// InteractRange；破损照常开窖取物）
		BestCellar->OnCellarOpenRequested.AddUniqueDynamic(this, &ALDPlayerCharacter::HandleCellarOpenRequested);
		BestCellar->Interact(this);
	}
	else if (BestWeatherStation)
	{
		// 近距兜底气象站：查看/修理口径同射线分支（HitBox
		// 对 Pawn 通道 Block 供球形重叠扫到；遮挡检查已在
		// 候选筛选时做过，距离最终校验在站侧 InteractRange）
		InteractWeatherStation(BestWeatherStation);
	}
	else if (BestRadioTower)
	{
		// 近距兜底信号塔：查看状态/修理口径同射线分支
		InteractRadioTower(BestRadioTower);
	}
	else if (BestSolarPanel)
	{
		// 近距兜底太阳能板：查看出力/修理口径同射线分支
		// （HitBox 对 Pawn 通道 Block 供球形重叠扫到；遮挡
		// 检查已在候选筛选时做过，距离最终校验在板侧）
		InteractSolarPanel(BestSolarPanel);
	}
	else if (BestBatteryBank)
	{
		// 近距兜底蓄电池组：查看电量/修理口径同射线分支
		// （HitBox 对 Pawn 通道 Block 供球形重叠扫到；遮挡
		// 检查已在候选筛选时做过，距离最终校验在柜侧）
		InteractBatteryBank(BestBatteryBank);
	}
	else if (BestCompostBin)
	{
		// 近距兜底堆肥箱：先绑交互请求再 Interact，口径同
		// 射线分支（HitBox 对 Pawn 通道 Block 供球形重叠扫
		// 到；遮挡检查已在候选筛选时做过，距离最终校验在箱
		// 侧 InteractRange）
		BestCompostBin->OnCompostInteractRequested.AddUniqueDynamic(this, &ALDPlayerCharacter::HandleCompostInteractRequested);
		BestCompostBin->Interact(this);
	}
	else if (BestIrrigation)
	{
		// 近距兜底灌溉塔：开关/修理口径同射线分支（HitBox
		// 对 Pawn 通道 Block 供球形重叠扫到；距离最终校验在
		// 塔侧 InteractRange）
		InteractIrrigation(BestIrrigation);
	}
	else if (BestBeehive)
	{
		// 近距兜底蜂箱：先绑委托再 Interact，口径同射线分
		// 支（HitBox 对 Pawn 通道 Block 供球形重叠扫到；无
		// 存货 Toast 提示状态，距离最终校验在箱侧）
		BindBeehiveDelegates(BestBeehive);
		if (!BestBeehive->Interact(this))
		{
			ShowMotorcycleActionFeedback(BestBeehive->GetInteractPrompt().ToString(), true);
		}
	}
	else if (BestCandleStand)
	{
		// 近距兜底烛台：先绑委托再 Interact，口径同射线分支
		BindCandleStandDelegates(BestCandleStand);
		if (!BestCandleStand->Interact(this))
		{
			ShowMotorcycleActionFeedback(BestCandleStand->GetInteractPrompt().ToString(), true);
		}
	}
	else if (BestTanningRack)
	{
		// 近距兜底鞣皮架：先绑委托再 Interact，口径同射线分支
		BindTanningRackDelegates(BestTanningRack);
		if (!BestTanningRack->Interact(this))
		{
			ShowMotorcycleActionFeedback(BestTanningRack->GetInteractPrompt().ToString(), true);
		}
	}
	else if (BestWindTurbine)
	{
		// 近距兜底风力发电机：先绑委托再 Interact，口径同射线分支
		BindWindTurbineDelegates(BestWindTurbine);
		if (!BestWindTurbine->Interact(this))
		{
			ShowMotorcycleActionFeedback(BestWindTurbine->GetInteractPrompt().ToString(), true);
		}
	}
	else if (BestKiln)
	{
		// 近距兜底土窑：先绑委托再 Interact，口径同射线分支
		BindKilnDelegates(BestKiln);
		if (!BestKiln->Interact(this))
		{
			ShowMotorcycleActionFeedback(BestKiln->GetInteractPrompt().ToString(), true);
		}
	}
	else if (BestSmokehouse)
	{
		// 近距兜底熏肉架：先绑委托再 Interact，口径同射线分支
		BindSmokehouseDelegates(BestSmokehouse);
		if (!BestSmokehouse->Interact(this))
		{
			ShowMotorcycleActionFeedback(BestSmokehouse->GetInteractPrompt().ToString(), true);
		}
	}
	else if (BestSnareTrap)
	{
		// 近距兜底捕兽陷阱：委托由建造组件绑定，口径同射线
		// 分支（触发球 Pawn Overlap 供球形重叠扫到）
		if (!BestSnareTrap->Interact(this))
		{
			ShowMotorcycleActionFeedback(BestSnareTrap->GetInteractPrompt().ToString(), true);
		}
	}
	else if (BestLootRefresh)
	{
		// 近距兜底搜刮刷新点：处理口径同射线分支（HitBox 对
		// Pawn 通道 Block 供球形重叠扫到；遮挡检查已在候选
		// 筛选时做过，距离最终校验在点侧 InteractRange）
		HandleLootRefreshInteract(BestLootRefresh);
	}
	else if (BestPen)
	{
		// 近距兜底围栏：先绑喂食/收获委托再 Interact，
		// 口径同射线分支（围栏命中盒 Pawn 通道 Block，
		// 球形重叠能扫到；遮挡检查已在候选筛选时做过，
		// 防隔墙喂食/收获；距离最终校验在围栏侧）
		BestPen->OnLivestockFeedRequested.AddUniqueDynamic(this, &ALDPlayerCharacter::HandleLivestockFeedRequested);
		BestPen->OnLivestockHarvested.AddUniqueDynamic(this, &ALDPlayerCharacter::HandleLivestockHarvested);
		if (!BestPen->Interact(this))
		{
			ShowMotorcycleActionFeedback(BestPen->GetInteractPrompt().ToString(), true);
		}
	}
	else if (BestTrader)
	{
		// 距离/到场最终校验在游商侧（口径同射线分支）；先绑开
		// 交易请求再调 Interact，与射线分支同一处理函数
		BestTrader->OnTradeOpenRequested.AddUniqueDynamic(this, &ALDPlayerCharacter::HandleTraderOpenRequested);
		BestTrader->Interact(this);
	}
	else if (BestDog)
	{
		// 距离最终校验在犬侧（口径同射线分支）；先绑消息/收服
		// 委托再调 Interact，与射线分支同一处理
		BindCompanionDogDelegates(BestDog);
		BestDog->Interact(this);
	}
	else if (BestMotorcycle)
	{
		// 报废直达维修、未报废上车、死亡不上车（口径同
		// 射线分支；距离最终校验在车侧/维修函数内）
		if (BestMotorcycle->IsWrecked())
		{
			TryRepairMotorcycle(BestMotorcycle);
		}
		else if (!Survival || Survival->IsAlive())
		{
			BestMotorcycle->Interact(this);
			if (IsRidingMotorcycle()) CancelCombatStateForMount();
		}
	}
	else if (BestNpc)
	{
		// 距离/存活最终校验在 NPC 侧（其 InteractRange 与本类
		// InteractRange 默认同为 350；蓝图改小 NPC 的值时以它为准）
		BestNpc->Interact(this);
	}
	else if (ALDClimbable* NearbyClimbable = GetNearestNearbyClimbable())
	{
		// 近距兜底攀爬：射线没压中梯面（触屏瞄准不精确）但
		// 人已站在触发盒内，按交互直接上梯；优先级最低，
		// 不抢 NPC/游商/犬/摩托的近距交互
		if (!NearbyClimbable->Interact(this))
		{
			ShowMotorcycleActionFeedback(TEXT("走近一点再攀爬"), false);
		}
	}
	else if (ALDZipline* NearbyZipline = GetNearestNearbyZipline())
	{
		// 近距兜底滑索：射线没压中起点锚柱（触屏瞄准不精确）
		// 但人已站在起点触发球内，按交互直接上索；优先级在
		// 攀爬之后（同处既有梯又有索时先上梯，索靠射线选），
		// 不抢 NPC/游商/犬/摩托的近距交互
		if (!NearbyZipline->Interact(this))
		{
			ShowMotorcycleActionFeedback(
				NearbyZipline->IsRideableGeometry()
					? TEXT("走近一点再上滑索")
					: NearbyZipline->GetInteractPrompt().ToString(),
				false);
		}
	}
}

void ALDPlayerCharacter::ReleaseAttack()
{
	// 骑乘中松开攻击绝不转 ReleaseAttack：弓 StopFire
	// 会放箭。改走取消收尾（拉弓取消不放箭、连发停），
	// 覆盖蓝图直调 TryMount 绕过 Interact 上车收尾的
	// 残留；松开不是攻击尝试，不弹拒绝 Toast。
	if (IsRidingMotorcycle() || IsZiplining())
	{
		CancelCombatStateForMount();
		return;
	}
	if (Combat) Combat->ReleaseAttack();
}

void ALDPlayerCharacter::Reload()
{
	if (Combat) Combat->PressReload();
}

void ALDPlayerCharacter::TryLaunchFlareInput()
{
	// 键鼠 T 键照明弹：扣物/冷却/上限/生成全在战斗组件，
	// 失败反馈口径同 HUD 照明弹钮（先无物、再冷却、再上限）
	if (!Combat)
	{
		ShowMotorcycleActionFeedback(TEXT("现在无法发射照明弹"), false);
		return;
	}
	if (Combat->GetFlareCount() <= 0)
	{
		ShowMotorcycleActionFeedback(TEXT("没有照明弹：去工作台制作"), false);
		return;
	}
	if (Combat->GetFlareCooldownRemaining() > 0.f)
	{
		ShowMotorcycleActionFeedback(TEXT("照明弹冷却中，稍等一下"), false);
		return;
	}
	if (Combat->GetActiveFlareCount() >= FMath::Max(1, Combat->MaxActiveFlares))
	{
		ShowMotorcycleActionFeedback(TEXT("已有照明弹在燃烧，等它熄灭再发"), false);
		return;
	}
	if (!Combat->TryLaunchFlare())
	{
		ShowMotorcycleActionFeedback(TEXT("发射失败，未消耗照明弹"), false);
	}
}

void ALDPlayerCharacter::TryThrowMolotovInput()
{
	TryThrowThrowableInput(false);
}

void ALDPlayerCharacter::TryThrowPipeBombInput()
{
	TryThrowThrowableInput(true);
}

void ALDPlayerCharacter::TryThrowThrowableInput(bool bPipeBomb)
{
	// 键鼠 G/H 投掷：与触屏 HUD 投掷钮同一入口（战斗
	// 组件 TryThrowThrowable，计数/无物/冷却判定与扣物
	// 全在那边，不另写一份投掷逻辑）；失败反馈口径同
	// HUD 投掷钮——先判无物再判冷却（两者皆成立时报
	// 无物，更可行动的原因），判定只读战斗组件计数/
	// 冷却分清文案，不另扣物。骑乘禁投优先于无物/冷却
	// 文案（先下车才谈得上投）。注：触屏 HUD 投掷钮直调
	// 战斗组件 TryThrowThrowable、不经本入口，HUD 侧集成
	// 点见 Docs/Motorcycle.md 集成点 5。
	if (RejectAttackIfRiding() || RejectAttackIfZiplining()) return;
	const ELDThrowableKind Kind = bPipeBomb
		? ELDThrowableKind::PipeBomb : ELDThrowableKind::Molotov;
	if (!Combat)
	{
		ShowActionFeedback(TEXT("现在无法投掷"), false);
		return;
	}
	if (Combat->GetThrowableCount(Kind) <= 0)
	{
		ShowActionFeedback(bPipeBomb
			? TEXT("没有土制手雷：去工作台制作")
			: TEXT("没有燃烧瓶：随身制作或搜刮"), false);
		return;
	}
	if (Combat->GetThrowCooldownRemaining() > 0.f)
	{
		ShowActionFeedback(TEXT("投掷冷却中，稍等一下"), false);
		return;
	}
	if (!Combat->TryThrowThrowable(Kind))
	{
		// 计数/冷却已过仍失败只剩生成失败（战斗组件不扣物）。
		ShowActionFeedback(TEXT("投掷失败，未消耗物品"), false);
	}
}

void ALDPlayerCharacter::TryThrowNoiseDecoyInput()
{
	// 键鼠 V 键锈铃罐：与触屏 HUD 常驻钮同一入口（战斗
	// 组件 TryThrowNoiseDecoy，计数/无物/冷却/上限判定
	// 与扣物全在那边，不另写一份投掷逻辑）；失败反馈
	// 口径同 HUD 钮——先判无物、再冷却、再上限（报更可
	// 行动的原因），判定只读战斗组件计数/冷却/在场数
	// 分清文案，不另扣物。骑乘禁投对齐投掷物：优先于
	// 无物/冷却文案（先下车才谈得上扔）。注：触屏 HUD
	// 钮直调战斗组件、不经本入口，HUD 侧同查骑乘。
	if (RejectAttackIfRiding() || RejectAttackIfZiplining()) return;
	if (!Combat)
	{
		ShowActionFeedback(TEXT("现在无法投掷锈铃罐"), false);
		return;
	}
	if (Combat->GetNoiseDecoyCount() <= 0)
	{
		ShowActionFeedback(TEXT("没有锈铃罐：随身制作（废铁+纤维）"), false);
		return;
	}
	if (Combat->GetNoiseDecoyCooldownRemaining() > 0.f)
	{
		ShowActionFeedback(TEXT("锈铃罐冷却中，稍等一下"), false);
		return;
	}
	if (Combat->GetActiveNoiseDecoyCount() >= FMath::Max(1, Combat->MaxActiveNoiseDecoys))
	{
		ShowActionFeedback(TEXT("已有锈铃罐在响，等它哑火再扔"), false);
		return;
	}
	if (!Combat->TryThrowNoiseDecoy())
	{
		// 计数/冷却/上限已过仍失败只剩生成/扣物失败
		// （战斗组件不扣物）。
		ShowActionFeedback(TEXT("投掷失败，未消耗锈铃罐"), false);
	}
}

void ALDPlayerCharacter::SwitchWeaponNextInput()
{
	SwitchWeaponInput(1);
}

void ALDPlayerCharacter::SwitchWeaponPrevInput()
{
	SwitchWeaponInput(-1);
}

void ALDPlayerCharacter::SwitchWeaponInput(int32 Direction)
{
	// 骑乘中允许切枪（只禁出手）：切枪本身不造成伤害、
	// EquipSlot 还会取消旧弓拉弓/换弹，下车即战备就绪；
	// 触屏切枪钮直调 CycleWeapon 同口径允许。换弹/
	// 照明弹同理不禁（非攻击出手）。
	// 键鼠/手柄切枪：与触屏切枪钮同一入口（战斗组件
	// CycleWeapon），失败反馈口径同 HUD 切枪钮（先无
	// 武器、再拉弓中、再只有一把）。成功不弹 Toast：
	// 手持武器变化 + HUD 切枪钮面经 OnWeaponEquipped
	// 跟随即是反馈，瞄准镜覆盖层同委托复查收镜/换倍率。
	if (!Combat)
	{
		ShowActionFeedback(TEXT("现在无法切枪"), false);
		return;
	}
	const int32 Count = Combat->GetEquippedWeaponCount();
	if (Count <= 0)
	{
		ShowActionFeedback(TEXT("还没有武器：打开背包装备武器"), false);
		return;
	}
	if (Count == 1 && Combat->GetCurrentWeapon())
	{
		ShowActionFeedback(TEXT("只有一把武器，无可切换"), false);
		return;
	}
	if (!Combat->CycleWeapon(Direction))
	{
		ShowActionFeedback(TEXT("切枪失败"), false);
	}
}

void ALDPlayerCharacter::Attack()
{
	// 骑乘禁攻总守卫：键鼠/手柄 IA_Attack 与触屏 HUD
	// 攻击钮/长按连打（RepeatAttack）全汇到本入口，
	// 近战挥击/枪械开火/弓拉弓/空手挥击一并拒绝；
	// 下车解附着后守卫自动放行，无状态残留。
	if (RejectAttackIfRiding() || RejectAttackIfZiplining()) return;
	// 有武器走战斗组件（近战/弓/枪统一）；空手走下方扇形兜底，保证开局能打
	if (Combat && Combat->GetCurrentWeapon())
	{
		Combat->PressAttack();
		return;
	}
	// 空手挥击开始即广播 OnAttackPerformed(nullptr)，与持械同一
	// 事件：键鼠/手柄空手也能推进新手引导攻击步（此前只有触屏
	// HUD 按下转发覆盖空手）。持械已在上方 return、且战斗组件内
	// 有当前槽为空的守卫，一次攻击只广播一次；触屏空手时 HUD
	// 转发与本广播重复到达，引导侧只置标记、重复无副作用（与
	// 持械触屏双路到达同口径）。伤害/范围数值不变。
	if (Combat) Combat->NotifyUnarmedAttackPerformed();
	const FVector Start = GetActorLocation() + GetActorForwardVector() * 120.f;
	TArray<FHitResult> Hits;
	FCollisionShape Sphere = FCollisionShape::MakeSphere(140.f);
	FCollisionQueryParams Params;
	Params.AddIgnoredActor(this);
	// 空手命中音效：本路径直扣生存组件、不经受击组件结算，是唯一
	// 不汇到 LDDamageReceiverComponent 的玩家攻击路径，故在此单独
	// 接一次 PlayCombatHit；扇形扫到多个目标也只播一声（首个真正
	// 扣血的目标位置定位），与武器路径的节流口径一致、不双播。
	bool bUnarmedHitLanded = false;
	FVector UnarmedHitLocation = FVector::ZeroVector;
	if (GetWorld()->SweepMultiByChannel(Hits, Start, Start, FQuat::Identity, ECC_Pawn, Sphere, Params))
	{
		for (const FHitResult& Hit : Hits)
		{
			if (AActor* Target = Hit.GetActor())
			{
				// 空手攻击直扣生存组件、不走受击结算（开局兜底），但任务
				// 击杀参与记录要先记：致命一击同步广播 OnDeath，感染者
				// 那一刻就要知道是玩家打的（见 LDInfectedCharacter）。
				if (ALDInfectedCharacter* Infected = Cast<ALDInfectedCharacter>(Target))
				{
					Infected->NoteDamageInstigator(this);
				}
				// 感染者通过其生存组件承伤（见 LDInfectedCharacter）
				if (ULDSurvivalComponent* TargetSurvival = Target->FindComponentByClass<ULDSurvivalComponent>())
				{
					const bool bWasAlive = TargetSurvival->IsAlive();
					// 犬背心减伤同受击组件口径（空手直扣不漏）
					ULDDogGearComponent* DogGear =
						Target->FindComponentByClass<ULDDogGearComponent>();
					const float UnarmedDamage = DogGear
						? DogGear->MitigateDogDamage(12.f) : 12.f;
					TargetSurvival->ApplyDamageFromSource(UnarmedDamage, // 空手低于木棍20，武器有存在意义
						/*bAudibleHurt=*/true, ELDDamageSource::Weapon,
						TEXT("拳头"));
					if (DogGear)
					{
						DogGear->ApplyHitDurabilityLoss(12.f);
					}
					if (bWasAlive && !bUnarmedHitLanded)
					{
						bUnarmedHitLanded = true;
						UnarmedHitLocation = Target->GetActorLocation();
					}
				}
			}
		}
	}
	if (bUnarmedHitLanded)
	{
		if (ULDAudioManager* Audio = ULDAudioManager::Get(this))
		{
			Audio->PlayCombatHit(UnarmedHitLocation);
		}
	}
}

// ---- 种植地块委托处理（2026-12-31 集成）----
void ALDPlayerCharacter::HandleCropPlantRequested(ALDCropPlot* Plot, AActor* Interactor)
{
	if (!Plot || !InventoryComp) return;
	// 选种分流（Docs/WheatPlanting.md §8）：遍历已登记种子，
	// 背包有哪几种组哪几种选项（小麦在前沿旧优先序）。
	// 0 种 Toast 明说；1 种直接播种不弹面板打扰；多种弹
	// 选种面板、此时不扣种，取消不扣种。
	TArray<FLDSeedPickerOption> Options;
	const TArray<FLDCropDef> Defs = ALDCropPlot::GetCropDefs();
	for (int32 Pass = 0; Pass < 2; ++Pass)
	{
		for (const FLDCropDef& Def : Defs)
		{
			const bool bWheat = Def.SeedItemId == FName(TEXT("WheatSeed"));
			if ((Pass == 0) != bWheat) continue;
			const int32 Count = InventoryComp->CountItem(Def.SeedItemId);
			if (Count <= 0) continue;
			FLDSeedPickerOption Option;
			Option.SeedItemId = Def.SeedItemId;
			Option.Count = Count;
			if (const FLDItemDef* YieldDef = LDItems::FindDef(Def.YieldItemId, nullptr))
			{
				Option.DetailText = FText::Format(
					FText::FromString(TEXT("收获 {0} x{1}")),
					YieldDef->DisplayName, FText::AsNumber(Def.YieldCount));
			}
			Options.Add(Option);
		}
	}
	if (Options.IsEmpty())
	{
		ShowMotorcycleActionFeedback(
			ULDSeedPickerWidget::GetNoSeedToastText().ToString(), false);
		return;
	}
	if (Options.Num() == 1)
	{
		PlantSeedOnPlot(Plot, Options[0].SeedItemId);
		return;
	}
	if (!SeedPickerWidget)
	{
		if (APlayerController* PC = Cast<APlayerController>(GetController()))
		{
			SeedPickerWidget = CreateWidget<ULDSeedPickerWidget>(PC);
			if (SeedPickerWidget)
			{
				SeedPickerWidget->AddToViewport(25);
				SeedPickerWidget->OnSeedChosen.AddUniqueDynamic(
					this, &ALDPlayerCharacter::HandleSeedChosen);
				SeedPickerWidget->OnCancelled.AddUniqueDynamic(
					this, &ALDPlayerCharacter::HandleSeedPickerCancelled);
			}
		}
	}
	if (!SeedPickerWidget || !SeedPickerWidget->ShowPicker(Options))
	{
		// 面板建不出来兜底旧优先序（小麦在前即 Options[0]）
		PlantSeedOnPlot(Plot, Options[0].SeedItemId);
		return;
	}
	PendingPlantPlot = Plot;
}

void ALDPlayerCharacter::PlantSeedOnPlot(ALDCropPlot* Plot, FName SeedId)
{
	if (!Plot || !InventoryComp || SeedId.IsNone()) return;
	// 扣 1 颗种子成功才播种；没种子什么都不调，地块保持空地
	if (!InventoryComp->RemoveItem(SeedId, 1))
	{
		ShowMotorcycleActionFeedback(
			ULDSeedPickerWidget::GetNoSeedToastText().ToString(), false);
		return;
	}
	if (!Plot->TryPlantSeed(SeedId))
	{
		// 定义表未登记该种子：全额退回种子、不吞种
		InventoryComp->AddItem(SeedId, 1);
		SyncLegacyInventoryMirror();
		return;
	}
	SyncLegacyInventoryMirror();
	ShowMotorcycleActionFeedback(SeedId == FName(TEXT("WheatSeed"))
		? TEXT("已播种小麦（浇水养护，成熟收获小麦）")
		: TEXT("已播种作物（浇水养护，成熟收获食料）"), true);
}

void ALDPlayerCharacter::HandleSeedChosen(FName SeedItemId)
{
	ALDCropPlot* Plot = PendingPlantPlot.Get();
	PendingPlantPlot.Reset();
	if (!Plot || !Plot->IsEmpty())
	{
		// 地块已被种/已销毁：不扣种，明说
		ShowMotorcycleActionFeedback(TEXT("地块已经种上了，种子没扣"), false);
		return;
	}
	PlantSeedOnPlot(Plot, SeedItemId);
}

void ALDPlayerCharacter::HandleSeedPickerCancelled()
{
	PendingPlantPlot.Reset(); // 取消不扣种
}

void ALDPlayerCharacter::HandleCropWaterRequested(ALDCropPlot* Plot, AActor* Interactor)
{
	if (!Plot || !InventoryComp) return;
	// 优先净水、其次浑水，扣到哪种都浇满；没水不浇
	if (InventoryComp->RemoveItem(TEXT("CleanWater"), 1)
		|| InventoryComp->RemoveItem(TEXT("DirtyWater"), 1))
	{
		Plot->Water(1.f);
		SyncLegacyInventoryMirror();
	}
}

void ALDPlayerCharacter::HandleCropHarvested(ALDCropPlot* Plot, AActor* Interactor, FLDCropHarvestResult Result)
{
	if (!InventoryComp) return;
	TArray<FLDItemAmount> Grants;
	if (!Result.YieldItemId.IsNone() && Result.YieldCount > 0)
	{
		// 繁荣度作物额外产出（v17）：概率掷骰命中主产出 +1
		int32 EffectiveYield = Result.YieldCount;
		if (CampProsperity && CampProsperity->GetCropBonusYieldChance() > 0.f
			&& FMath::FRand() < CampProsperity->GetCropBonusYieldChance())
		{
			++EffectiveYield;
		}
		Grants.Add(FLDItemAmount(Result.YieldItemId, EffectiveYield));
	}
	if (!Result.SeedItemId.IsNone() && Result.SeedReturnCount > 0)
	{
		Grants.Add(FLDItemAmount(Result.SeedItemId, Result.SeedReturnCount));
	}
	if (Grants.Num() > 0)
	{
		InventoryComp->GrantItems(Grants); // 满包进溢出暂存，不吞收获
		SyncLegacyInventoryMirror();
	}
	// 成就「收获」：与收获入包同回调并列报产出数量（<=0 时
	// 成就组件内无操作，不误解锁）
	if (Achievement) Achievement->NotifyCropHarvested(Result.YieldCount);
	// 采集熟练度：与收获入包/成就同回调并列（产出<=0 组件内无操作）
	if (Skills) Skills->NotifyCropHarvested(Result.YieldCount);
}

// ---- 畜牧围栏委托处理（2027-01-01 集成批）----
void ALDPlayerCharacter::HandleLivestockFeedRequested(ALDLivestockPen* Pen, AActor* Interactor)
{
	if (!Pen || !InventoryComp) return;
	// 预检：空栏/已吃饱不扣饲料，Toast 报围栏状态
	if (!Pen->CanFeed())
	{
		ShowMotorcycleActionFeedback(Pen->GetInteractPrompt().ToString(), false);
		return;
	}
	const FLDItemAmount Cost = Pen->GetFeedCost();
	if (Cost.ItemId.IsNone() || Cost.Count <= 0)
	{
		ShowMotorcycleActionFeedback(Pen->GetInteractPrompt().ToString(), false);
		return;
	}
	// 饲料不足：不扣、不喂，报需/有（材料名读物品表）
	const int32 Have = InventoryComp->CountItem(Cost.ItemId);
	if (Have < Cost.Count)
	{
		const FLDItemDef* Def = LDItems::FindDef(Cost.ItemId, InventoryComp->ItemTable);
		ShowMotorcycleActionFeedback(FString::Printf(
			TEXT("饲料不足：需要%s×%d，你有 %d"),
			Def ? *Def->DisplayName.ToString() : *Cost.ItemId.ToString(),
			Cost.Count, Have), false);
		return;
	}
	// 扣饲料成功才喂食；扣失败不喂、不假成功
	if (!InventoryComp->RemoveItem(Cost.ItemId, Cost.Count))
	{
		ShowMotorcycleActionFeedback(TEXT("喂食失败，未消耗饲料"), false);
		return;
	}
	if (!Pen->TryFeed())
	{
		// 预检与扣费都过了仍喂不上（并发改状态等极端情况）：
		// 饲料全额退回，不吞物
		InventoryComp->GrantItems({ Cost });
		SyncLegacyInventoryMirror();
		ShowMotorcycleActionFeedback(TEXT("喂食失败，饲料已退回"), false);
		return;
	}
	SyncLegacyInventoryMirror();
	const TCHAR* SpeciesName =
		Pen->GetSpecies() == ELDLivestockSpecies::Chicken ? TEXT("鸡")
		: Pen->GetSpecies() == ELDLivestockSpecies::Sheep ? TEXT("羊")
		: TEXT("牲畜");
	ShowMotorcycleActionFeedback(FString::Printf(
		TEXT("已喂食：%d 只%s吃饱了（消耗纤维×%d，剩余 %d）"),
		Pen->GetAnimalCount(), SpeciesName, Cost.Count,
		InventoryComp->CountItem(Cost.ItemId)), true);
}

void ALDPlayerCharacter::HandleLivestockHarvested(ALDLivestockPen* Pen, AActor* Interactor, FLDLivestockHarvestResult Result)
{
	if (!InventoryComp) return;
	if (Result.YieldItemId.IsNone() || Result.YieldCount <= 0) return;
	// 满包进溢出暂存，不吞产出（口径同菜园收获）
	InventoryComp->GrantItems({ FLDItemAmount(Result.YieldItemId, Result.YieldCount) });
	SyncLegacyInventoryMirror();
	const FLDItemDef* Def = LDItems::FindDef(Result.YieldItemId, InventoryComp->ItemTable);
	ShowMotorcycleActionFeedback(FString::Printf(
		TEXT("收获%s×%d"),
		Def ? *Def->DisplayName.ToString() : *Result.YieldItemId.ToString(),
		Result.YieldCount), true);
}

// ---- 河湾钓点委托处理 ----
void ALDPlayerCharacter::HandleFishingCaught(ALDFishingSpot* Spot, AActor* Fisher, FLDFishingCatchResult Result)
{
	if (ActiveFishingSpot.Get() == Spot)
	{
		ActiveFishingSpot.Reset();
	}
	// 成就「大鱼」：与渔获入包同回调并列报档位（小鱼/杂物
	// 成就组件内无操作）；背包组件缺席也不漏报已发生的渔获
	if (Achievement)
	{
		Achievement->NotifyFishCaught(
			Result.Tier == ELDFishingCatchTier::BigFish);
	}
	// 钓鱼熟练度：与渔获入包/成就同回调并列，按档位给经验
	// （脱钩走 HandleFishingEscaped，不给）
	if (Skills)
	{
		Skills->NotifyFishCaught(
			Result.Tier == ELDFishingCatchTier::BigFish,
			Result.Tier == ELDFishingCatchTier::Junk);
	}
	if (!InventoryComp) return;
	if (!Result.ItemId.IsNone() && Result.Count > 0)
	{
		InventoryComp->GrantItems({ FLDItemAmount(Result.ItemId, Result.Count) }); // 满包进溢出暂存，不吞渔获
		SyncLegacyInventoryMirror();
	}
}

// ---- 雨水收集器委托处理 ----
void ALDPlayerCharacter::HandleRainCollectRequested(ALDRainCollector* Collector, AActor* Interactor)
{
	if (!Collector || !InventoryComp) return;
	// 酸雨拦截（2027-01-01 集成批）：酸雨中及雨停后冲刷期
	// 露天雨水带酸，收集器取水先查 IsRainWaterSafe——不安全
	// 时仍可入包（浑水本就不可直饮），但 Toast 明示须净水器
	// 过滤或篝火烧开去酸后才能喝，不假装雨水干净。净水/烧开
	// 产物是 CleanWater，不受酸雨影响（去酸出路保留）。
	const bool bAcidWater = AcidRain && !AcidRain->IsRainWaterSafe();
	// 先查容量再取水：满包/超重时容量为 0，TryCollectWater 取
	// 0 份、浑水留在桶里不吞（不走 GrantItems 溢出暂存，桶里
	// 就是暂存）；容量够多少取多少，剩余同样留桶
	const int32 Capacity = InventoryComp->CapacityFor(Collector->WaterItemId);
	const int32 Taken = Collector->TryCollectWater(Capacity, this);
	if (Taken <= 0) return;
	const int32 Leftover = InventoryComp->AddItem(Collector->WaterItemId, Taken);
	if (Leftover > 0)
	{
		// 容量预检与入包之间背包被改的极端情况：装不下的退回桶里
		Collector->AddWaterUnits(static_cast<float>(Leftover));
	}
	SyncLegacyInventoryMirror();
	if (bAcidWater && Taken - Leftover > 0)
	{
		ShowMotorcycleActionFeedback(
			TEXT("雨水带酸：这桶水须经净水器过滤或篝火烧开去酸，不能直接喝"),
			true);
	}
}

// ---- 建筑内搜刮点刷新处理（射线+近距兜底共用）----
void ALDPlayerCharacter::HandleLootRefreshInteract(ALDLootRefreshPoint* LootPoint)
{
	if (!LootPoint) return;
	TArray<FLDItemAmount> TakenLoot;
	if (InventoryComp && LootPoint->TryLoot(InventoryComp, TakenLoot))
	{
		SyncLegacyInventoryMirror();
		TArray<FString> Parts;
		for (const FLDItemAmount& Item : TakenLoot)
		{
			const FLDItemDef* Def = LDItems::FindDef(Item.ItemId, nullptr);
			Parts.Add(FString::Printf(TEXT("%s x%d"),
				Def ? *Def->DisplayName.ToString() : *Item.ItemId.ToString(),
				Item.Count));
		}
		ShowMotorcycleActionFeedback(FString::Printf(
			TEXT("搜刮%s：%s%s"),
			*LootPoint->GetDisplayName().ToString(),
			*FString::Join(Parts, TEXT("、")),
			LootPoint->HasLoot() ? TEXT("（背包已满，剩余留在原地）") : TEXT("")),
			true);
	}
	else
	{
		// 返回 false 按 HasLoot 区分：还有物资=背包满一件装不下，
		// 已搜空=提示冷却天数（文案点侧 GetInteractPrompt）
		ShowMotorcycleActionFeedback(
			LootPoint->HasLoot()
				? TEXT("背包已满，搜刮点的物资原样保留，腾出空间再来")
				: *LootPoint->GetInteractPrompt().ToString(),
			!LootPoint->HasLoot());
	}
}

// ---- 搜刮点委托处理 ----
void ALDPlayerCharacter::HandleScavengeRequested(ALDScavengePoint* Point, AActor* /*Interactor*/)
{
	if (!Point || !InventoryComp) return;
	// 逐项先查容量再入包、入包多少扣点内多少：满包/超重装
	// 不下的部分留在搜刮点里不吞（不走 GrantItems 溢出暂
	// 存，点本身就是暂存，同雨水收集器取水口径）；容量逐项
	// 现查，前一项入包占的格子/负重对后一项即时生效
	TArray<FString> TakenParts;
	bool bLeftBehind = false;
	for (const FLDItemAmount& Item : Point->GetRemainingLoot())
	{
		const int32 Want = FMath::Min(Item.Count,
			InventoryComp->CapacityFor(Item.ItemId));
		if (Want <= 0)
		{
			bLeftBehind = true;
			continue;
		}
		const int32 Leftover = InventoryComp->AddItem(Item.ItemId, Want);
		const int32 Added = Want - Leftover;
		if (Added > 0)
		{
			// 只扣实际入包数；ConsumeLoot 返回不足说明点内已被
			// 改动（单线程正常走不到），差额留在背包不回滚——
			// 玩家已拿到手的东西不凭空消失
			Point->ConsumeLoot(Item.ItemId, Added);
			const FLDItemDef* Def = LDItems::FindDef(Item.ItemId, nullptr);
			TakenParts.Add(FString::Printf(TEXT("%s x%d"),
				Def ? *Def->DisplayName.ToString() : *Item.ItemId.ToString(),
				Added));
		}
		if (Added < Item.Count)
		{
			bLeftBehind = true;
		}
	}
	SyncLegacyInventoryMirror();
	if (TakenParts.IsEmpty())
	{
		ShowMotorcycleActionFeedback(FString::Printf(
			TEXT("背包已满，%s里的物资原样保留，腾出空间再来"),
			*Point->GetDisplayName().ToString()), false);
		return;
	}
	FString Text = FString::Printf(TEXT("搜刮%s：%s"),
		*Point->GetDisplayName().ToString(),
		*FString::Join(TakenParts, TEXT("、")));
	if (bLeftBehind)
	{
		Text += TEXT("（背包已满，剩余物资留在原地）");
	}
	ShowMotorcycleActionFeedback(Text, true); // HUD Toast Normal，不弹窗
}

// ---- 感染者尸体搜刮委托处理 ----
void ALDPlayerCharacter::HandleCorpseLootRequested(ALDInfectedCharacter* Corpse, AActor* /*Interactor*/)
{
	if (!Corpse || !InventoryComp) return;
	// 照抄 HandleScavengeRequested 口径：逐项先查容量再入包、
	// 入包多少扣尸体内多少，满包/超重装不下的部分留在尸体
	// 里不吞（不走 GrantItems 溢出暂存，尸体本身就是暂存，
	// 窗口内腾包可再交互拿剩余）；容量逐项现查，前一项入包
	// 占的格子/负重对后一项即时生效。全部拿走后尸体侧自动
	// 关窗，搜刮一次不可重复（见 Docs/CorpseLoot.md）。
	TArray<FString> TakenParts;
	bool bLeftBehind = false;
	for (const FLDItemAmount& Item : Corpse->GetRemainingCorpseLoot())
	{
		const int32 Want = FMath::Min(Item.Count,
			InventoryComp->CapacityFor(Item.ItemId));
		if (Want <= 0)
		{
			bLeftBehind = true;
			continue;
		}
		const int32 Leftover = InventoryComp->AddItem(Item.ItemId, Want);
		const int32 Added = Want - Leftover;
		if (Added > 0)
		{
			// 只扣实际入包数；ConsumeCorpseLoot 返回不足说明
			// 尸体内已被改动（单线程正常走不到），差额留在
			// 背包不回滚——玩家已拿到手的东西不凭空消失
			Corpse->ConsumeCorpseLoot(Item.ItemId, Added);
			const FLDItemDef* Def = LDItems::FindDef(Item.ItemId, nullptr);
			TakenParts.Add(FString::Printf(TEXT("%s x%d"),
				Def ? *Def->DisplayName.ToString() : *Item.ItemId.ToString(),
				Added));
		}
		if (Added < Item.Count)
		{
			bLeftBehind = true;
		}
	}
	SyncLegacyInventoryMirror();
	if (TakenParts.IsEmpty())
	{
		ShowMotorcycleActionFeedback(FString(
			TEXT("背包已满，尸体上的物资原样保留，腾出空间再来")),
			false);
		return;
	}
	FString Text = FString::Printf(TEXT("搜刮尸体：%s"),
		*FString::Join(TakenParts, TEXT("、")));
	if (bLeftBehind)
	{
		Text += TEXT("（背包已满，剩余物资留在尸体上）");
	}
	ShowMotorcycleActionFeedback(Text, true); // HUD Toast Normal，不弹窗
}

// ---- 空投委托处理 ----
void ALDPlayerCharacter::HandleAirdropLootRequested(ALDAirdropEvent* Event, AActor* /*Interactor*/)
{
	if (!Event || !InventoryComp) return;
	// 照抄 HandleScavengeRequested 口径：逐项先查容量再入包、
	// 入包多少扣箱内多少，满包/超重装不下的部分留在箱里不吞
	// （不走 GrantItems 溢出暂存，箱体本身就是暂存，直到落地
	// 超时消失）；容量逐项现查，前一项入包占的格子/负重对后
	// 一项即时生效。空投不进存档，已入包物资随背包落盘。
	TArray<FString> TakenParts;
	bool bLeftBehind = false;
	for (const FLDItemAmount& Item : Event->GetRemainingLoot())
	{
		const int32 Want = FMath::Min(Item.Count,
			InventoryComp->CapacityFor(Item.ItemId));
		if (Want <= 0)
		{
			bLeftBehind = true;
			continue;
		}
		const int32 Leftover = InventoryComp->AddItem(Item.ItemId, Want);
		const int32 Added = Want - Leftover;
		if (Added > 0)
		{
			// 只扣实际入包数；ConsumeLoot 返回不足说明箱内已被
			// 改动（单线程正常走不到），差额留在背包不回滚——
			// 玩家已拿到手的东西不凭空消失（同搜刮点口径）。
			// 扣到空时空投侧自动掀盖并短延迟收尾排下一轮。
			Event->ConsumeLoot(Item.ItemId, Added);
			const FLDItemDef* Def = LDItems::FindDef(Item.ItemId, nullptr);
			TakenParts.Add(FString::Printf(TEXT("%s x%d"),
				Def ? *Def->DisplayName.ToString() : *Item.ItemId.ToString(),
				Added));
		}
		if (Added < Item.Count)
		{
			bLeftBehind = true;
		}
	}
	SyncLegacyInventoryMirror();
	if (TakenParts.IsEmpty())
	{
		ShowMotorcycleActionFeedback(FString(
			TEXT("背包已满，剩余物资留在箱里，超时前腾出空间再来")),
			false);
		return;
	}
	FString Text = FString::Printf(TEXT("搜刮空投补给箱：%s"),
		*FString::Join(TakenParts, TEXT("、")));
	if (bLeftBehind)
	{
		Text += TEXT("（背包已满，剩余物资留在箱里，超时前腾出空间再来）");
	}
	ShowMotorcycleActionFeedback(Text, true); // HUD Toast Normal，不弹窗
}

void ALDPlayerCharacter::HandleAirdropLootEmptied(ALDAirdropEvent* /*Event*/)
{
	// 首次搜空空投箱解锁成就「天降补给」（Notify 内 TryUnlock
	// 幂等，重复搜空不重复弹；不新增存档字段、不升存档版本）。
	if (Achievement) Achievement->NotifyAirdropLooted();
}

void ALDPlayerCharacter::HandleAirdropMessage(ALDAirdropEvent* /*Event*/, FText Message)
{
	// 空投侧中文短句（预警报距离/落地/超时消失）转 HUD 既有
	// 单槽 Toast、Normal 风格（不弹窗，与伙伴犬/床铺消息同
	// 通道）；HUD 未就绪时落日志，不静默吞掉反馈。搜刮汇总
	// 由 HandleAirdropLootRequested 发，不在此重复。
	if (APlayerController* PC = Cast<APlayerController>(GetController()))
	{
		if (ALDHUD* HUD = Cast<ALDHUD>(PC->GetHUD()))
		{
			if (HUD->TouchHUD)
			{
				HUD->TouchHUD->ShowToast(Message);
				return;
			}
		}
	}
	UE_LOG(LogTemp, Log, TEXT("[LastDawn][Airdrop] %s"), *Message.ToString());
}

// ---- 无线电求救接线 ----
void ALDPlayerCharacter::BindDistressSignalDelegates(ALDDistressSignal* Distress)
{
	if (!Distress) return;
	// 奖励请求：AddUnique 防重复绑（BeginPlay/HUD 流式补绑/
	// Interact 三路补调不双发奖）
	Distress->OnRewardRequested.AddUniqueDynamic(this,
		&ALDPlayerCharacter::HandleDistressRewardRequested);
	// 围困怪生成回调：覆盖式设置（重复调同口径）。回调内
	// 现查刷怪导演（事件触发时才查，导演流式晚加载/被替换
	// 都接得上；每日至多一轮，查询开销可忽略），走导演
	// 公开口 SpawnInfectedAtLocation（对象池+Active 名额+
	// 血月精英选种+事件保护期，不注册据点不影响清剿判定，
	// 见 LDSpawnDirector.h）。导演缺失返回空数组，事件侧
	// 警告并照常进行（救援靠交互）。保护期取救援限时+60s，
	// 覆盖整轮事件防围困怪被距离/尸体回收进池复用。
	TWeakObjectPtr<ALDDistressSignal> WeakDistress(Distress);
	Distress->SetBesiegerSpawnCallback(
		[WeakDistress](const FVector& SignalLocation, int32 Count)
			-> TArray<AActor*>
		{
			ALDDistressSignal* Event = WeakDistress.Get();
			if (!Event) return TArray<AActor*>();
			ALDSpawnDirector* Director = Cast<ALDSpawnDirector>(
				UGameplayStatics::GetActorOfClass(Event,
					ALDSpawnDirector::StaticClass()));
			if (!Director)
			{
				UE_LOG(LogTemp, Warning,
					TEXT("[LastDawn][Distress] 关卡内无 ALDSpawnDirector，围困怪未刷出，救援靠到场交互"));
				return TArray<AActor*>();
			}
			TArray<AActor*> Spawned;
			Director->SpawnInfectedAtLocation(SignalLocation, Count,
				Spawned, Event->RescueSeconds + 60.f);
			return Spawned;
		});
	// OnDistressFinished 可选转成就/统计：当前成就表无对应
	// 条目，不编造接线；累计救援计数器 distress_rescued_total
	// 已由事件侧维护并随剧情计数器落盘（见
	// Docs/DistressSignal.md），将来加成就条目时在此绑。
}

void ALDPlayerCharacter::HandleDistressRewardRequested(
	ALDDistressSignal* Event, AActor* /*Interactor*/)
{
	if (!Event || !InventoryComp) return;
	// 照抄 HandleAirdropLootRequested 口径：逐项先查容量再
	// 入包、入包多少扣待发清单多少，满包/超重装不下的部分
	// 留在待发清单不吞（补领窗口内再交互重广播本委托，
	// 不走 GrantItems 溢出暂存）；容量逐项现查，前一项入包
	// 占的格子/负重对后一项即时生效。事件不进存档，已入包
	// 物资随背包落盘。扣到空时事件侧自动收尾（幸存者离开）。
	TArray<FString> TakenParts;
	bool bLeftBehind = false;
	for (const FLDItemAmount& Item : Event->GetPendingReward())
	{
		const int32 Want = FMath::Min(Item.Count,
			InventoryComp->CapacityFor(Item.ItemId));
		if (Want <= 0)
		{
			bLeftBehind = true;
			continue;
		}
		const int32 Leftover = InventoryComp->AddItem(Item.ItemId, Want);
		const int32 Added = Want - Leftover;
		if (Added > 0)
		{
			Event->ConsumeReward(Item.ItemId, Added);
			const FLDItemDef* Def = LDItems::FindDef(Item.ItemId, nullptr);
			TakenParts.Add(FString::Printf(TEXT("%s x%d"),
				Def ? *Def->DisplayName.ToString() : *Item.ItemId.ToString(),
				Added));
		}
		if (Added < Item.Count)
		{
			bLeftBehind = true;
		}
	}
	SyncLegacyInventoryMirror();
	if (TakenParts.IsEmpty())
	{
		ShowMotorcycleActionFeedback(FString(
			TEXT("背包已满，救援物资留在幸存者处，腾出空间再交互领取")),
			false);
		return;
	}
	FString Text = FString::Printf(TEXT("救援物资入包：%s"),
		*FString::Join(TakenParts, TEXT("、")));
	if (bLeftBehind)
	{
		Text += TEXT("（背包已满，剩余物资留在幸存者处，腾出空间再交互领取）");
	}
	ShowMotorcycleActionFeedback(Text, true); // HUD Toast Normal，不弹窗
}

// ---- 尸潮迁徙接线 ----
void ALDPlayerCharacter::BindHordeMigrationDelegates(ALDHordeMigrationManager* Horde)
{
	if (!Horde) return;
	// AddUnique 防重复绑（BeginPlay 扫描/管理器自补绑/换 Pawn
	// 补绑三路不双 Toast/双发奖）
	Horde->OnHordeMessage.AddUniqueDynamic(this,
		&ALDPlayerCharacter::HandleHordeMessage);
	Horde->OnRadioLogEntry.AddUniqueDynamic(this,
		&ALDPlayerCharacter::HandleHordeRadioLog);
	Horde->OnRewardRequested.AddUniqueDynamic(this,
		&ALDPlayerCharacter::HandleHordeRewardRequested);
}

void ALDPlayerCharacter::HandleHordeMessage(
	ALDHordeMigrationManager* /*Event*/, FText Message)
{
	// 预警/清剿/穿过/超时短句转既有单槽 Toast Normal
	// （不弹窗，战斗按钮/物品栏不受影响；文案事件侧已拼好）
	if (Message.IsEmpty()) return;
	if (APlayerController* PC = Cast<APlayerController>(GetController()))
	{
		if (ALDHUD* HUD = Cast<ALDHUD>(PC->GetHUD()))
		{
			if (HUD->TouchHUD)
			{
				HUD->TouchHUD->ShowToast(Message, 3.5f, /*bUrgent=*/false);
				return;
			}
		}
	}
	UE_LOG(LogTemp, Log, TEXT("[LastDawn][Horde] %s"), *Message.ToString());
}

void ALDPlayerCharacter::HandleHordeRadioLog(
	ALDHordeMigrationManager* /*Event*/, FText LogLine)
{
	// 转电台面板追加行（TouchHUD 公开入口：面板未建时先建
	// 隐藏实例存行，口径同求救 HandleDistressRadioLog）；
	// HUD 未就绪时落日志，不假装已写入面板
	if (LogLine.IsEmpty()) return;
	if (APlayerController* PC = Cast<APlayerController>(GetController()))
	{
		if (ALDHUD* HUD = Cast<ALDHUD>(PC->GetHUD()))
		{
			if (HUD->TouchHUD)
			{
				HUD->TouchHUD->AppendRadioLogEntry(LogLine);
				return;
			}
		}
	}
	UE_LOG(LogTemp, Log, TEXT("[LastDawn][HordeRadio] %s"),
		*LogLine.ToString());
}

void ALDPlayerCharacter::HandleHordeRewardRequested(
	ALDHordeMigrationManager* Event, AActor* /*Interactor*/, bool bIsRetry)
{
	if (!Event || !InventoryComp) return;
	// 照抄 HandleDistressRewardRequested 口径：逐项先查容量
	// 再入包、入包多少扣待发清单多少，满包/超重装不下的
	// 部分留在待发清单不吞（事件侧每 20s 静默重试补发，
	// 腾包后自动入包）；容量逐项现查。事件不进存档，已入包
	// 物资随背包落盘。
	TArray<FString> TakenParts;
	bool bLeftBehind = false;
	for (const FLDItemAmount& Item : Event->GetPendingReward())
	{
		const int32 Want = FMath::Min(Item.Count,
			InventoryComp->CapacityFor(Item.ItemId));
		if (Want <= 0)
		{
			bLeftBehind = true;
			continue;
		}
		const int32 Leftover = InventoryComp->AddItem(Item.ItemId, Want);
		const int32 Added = Want - Leftover;
		if (Added > 0)
		{
			Event->ConsumeReward(Item.ItemId, Added);
			const FLDItemDef* Def = LDItems::FindDef(Item.ItemId, nullptr);
			TakenParts.Add(FString::Printf(TEXT("%s x%d"),
				Def ? *Def->DisplayName.ToString() : *Item.ItemId.ToString(),
				Added));
		}
		if (Added < Item.Count)
		{
			bLeftBehind = true;
		}
	}
	SyncLegacyInventoryMirror();
	if (TakenParts.IsEmpty())
	{
		// 静默重试无入包不刷 Toast；首次发放满包明说待领
		if (!bIsRetry)
		{
			ShowMotorcycleActionFeedback(FString(
				TEXT("背包已满，尸潮奖励待领，腾出空间后自动入包")),
				false);
		}
		return;
	}
	FString Text = FString::Printf(TEXT("尸潮清剿奖励入包：%s"),
		*FString::Join(TakenParts, TEXT("、")));
	if (bLeftBehind)
	{
		Text += TEXT("（背包已满，剩余奖励待领，腾出空间后自动入包）");
	}
	ShowMotorcycleActionFeedback(Text, true); // HUD Toast Normal，不弹窗
}

// ---- 净水器委托处理 ----
void ALDPlayerCharacter::HandlePurifierInteractRequested(ALDWaterPurifier* Purifier, AActor* /*Interactor*/)
{
	if (!Purifier || !InventoryComp) return;
	// 无可做动作时的说明走 HUD 既有单槽 Toast（不弹窗，与伙伴
	// 犬消息同通道）；HUD 未就绪时落日志，不静默吞掉反馈
	auto Toast = [this](const FText& Message)
	{
		if (APlayerController* PC = Cast<APlayerController>(GetController()))
		{
			if (ALDHUD* HUD = Cast<ALDHUD>(PC->GetHUD()))
			{
				if (HUD->TouchHUD)
				{
					HUD->TouchHUD->ShowToast(Message);
					return;
				}
			}
		}
		UE_LOG(LogTemp, Log, TEXT("[LastDawn][WaterPurifier] %s"), *Message.ToString());
	};
	// 优先级与净水器 GetInteractPrompt 一致：取净水 > 换滤芯 >
	// 放浑水。单一交互键逐次推进，玩家连按即可走完一轮存取。
	if (Purifier->GetCleanUnits() > 0)
	{
		// 先查容量再取水：满包/超重时容量为 0，TryTakeCleanWater
		// 取 0 份、净水留在内仓不吞；容量够多少取多少，剩余留仓
		const int32 Capacity = InventoryComp->CapacityFor(Purifier->CleanItemId);
		const int32 Taken = Purifier->TryTakeCleanWater(Capacity, this);
		if (Taken <= 0)
		{
			Toast(FText::FromString(TEXT("背包已满，净水先留在净水器里")));
			return;
		}
		const int32 Leftover = InventoryComp->AddItem(Purifier->CleanItemId, Taken);
		if (Leftover > 0)
		{
			// 容量预检与入包之间背包被改的极端情况：装不下的退回内仓
			Purifier->AddCleanUnits(Leftover);
		}
		SyncLegacyInventoryMirror();
		return;
	}
	if (Purifier->IsFilterExhausted())
	{
		// 双滤芯（2027-01-01 炭滤芯集成批）：背包有足够
		// 木炭优先换木炭滤芯（40 次/20 秒每份，优于纤维
		// 20 次/30 秒，见 Docs/CharcoalFilter.md）；木炭
		// 不够退纤维滤芯；两种都不够 Toast 明说两条路。
		const ELDPurifierFilterKind Kind =
			InventoryComp->CountItem(Purifier->GetFilterMaterialItemIdForKind(
				ELDPurifierFilterKind::Charcoal))
				>= FMath::Max(Purifier->GetFilterMaterialCostForKind(
					ELDPurifierFilterKind::Charcoal), 1)
			? ELDPurifierFilterKind::Charcoal
			: ELDPurifierFilterKind::Fiber;
		const FName MaterialId = Purifier->GetFilterMaterialItemIdForKind(Kind);
		const int32 Cost = FMath::Max(
			Purifier->GetFilterMaterialCostForKind(Kind), 1);
		if (InventoryComp->CountItem(MaterialId) < Cost)
		{
			Toast(FText::Format(
				FText::FromString(TEXT("滤芯已耗尽，换滤芯需要木炭 x{0} 或纤维 x{1}")),
				FText::AsNumber(FMath::Max(Purifier->GetFilterMaterialCostForKind(
					ELDPurifierFilterKind::Charcoal), 1)),
				FText::AsNumber(FMath::Max(Purifier->GetFilterMaterialCostForKind(
					ELDPurifierFilterKind::Fiber), 1))));
			return;
		}
		if (!InventoryComp->RemoveItem(MaterialId, Cost))
		{
			return; // 计数与扣除之间背包被改：不扣不换，状态不变
		}
		if (!Purifier->TryReplaceFilterWithKind(Kind, this))
		{
			// 极端情况（滤芯已被别处换好）：材料退回背包不吞
			InventoryComp->AddItem(MaterialId, Cost);
			return;
		}
		SyncLegacyInventoryMirror();
		Toast(FText::FromString(Kind == ELDPurifierFilterKind::Charcoal
			? TEXT("已换木炭滤芯（40 次，过滤更快）")
			: TEXT("已换纤维滤芯（20 次）")));
		return;
	}
	// 放浑水：队列空位与背包浑水数取小，先扣包再入队，放入
	// 少于已扣时差额退回背包（队列被改的极端情况不吞浑水）
	const int32 Want = FMath::Min(Purifier->GetDirtySpace(),
		InventoryComp->CountItem(Purifier->DirtyItemId));
	if (Want <= 0)
	{
		Toast(FText::FromString(Purifier->GetDirtySpace() <= 0
			? TEXT("净水器浑水队列已满，过滤中")
			: TEXT("没有浑水可放入（雨水收集器取浑水）")));
		return;
	}
	if (!InventoryComp->RemoveItem(Purifier->DirtyItemId, Want))
	{
		return; // 计数与扣除之间背包被改：不扣不放，状态不变
	}
	const int32 Loaded = Purifier->TryLoadDirtyWater(Want, this);
	if (Loaded < Want)
	{
		InventoryComp->AddItem(Purifier->DirtyItemId, Want - Loaded);
	}
	SyncLegacyInventoryMirror();
}

// ---- 发酵桶委托处理 ----
void ALDPlayerCharacter::HandleFermentInteractRequested(ALDFermentBarrel* Barrel, AActor* /*Interactor*/)
{
	if (!Barrel || !InventoryComp) return;
	// 反馈走 HUD 既有单槽 Toast（Normal 不弹窗，同净水器通道）；
	// HUD 未就绪时落日志，不静默吞掉反馈
	auto Toast = [this](const FText& Message)
	{
		if (APlayerController* PC = Cast<APlayerController>(GetController()))
		{
			if (ALDHUD* HUD = Cast<ALDHUD>(PC->GetHUD()))
			{
				if (HUD->TouchHUD)
				{
					HUD->TouchHUD->ShowToast(Message);
					return;
				}
			}
		}
		UE_LOG(LogTemp, Log, TEXT("[LastDawn][FermentBarrel] %s"), *Message.ToString());
	};
	// 优先级与发酵桶 GetInteractPrompt 一致：取酿 > 投料。
	// 单一交互键逐次推进，玩家连按即可走完一轮存取。
	if (Barrel->GetReadyBrew() > 0)
	{
		// 先查容量再取酿：满包/超重时容量为 0，TryTakeBrew 取
		// 0 份、成酿留在桶里不吞；容量够多少取多少，剩余留桶
		const int32 Capacity = InventoryComp->CapacityFor(Barrel->BrewItemId);
		const int32 Taken = Barrel->TryTakeBrew(Capacity, this);
		if (Taken <= 0)
		{
			Toast(FText::FromString(TEXT("背包已满，发酵酿先留在发酵桶里")));
			return;
		}
		const int32 Leftover = InventoryComp->AddItem(Barrel->BrewItemId, Taken);
		if (Leftover > 0)
		{
			// 容量预检与入包之间背包被改的极端情况：装不下的退回成酿仓
			Barrel->AddReadyBrew(Leftover);
		}
		SyncLegacyInventoryMirror();
		Toast(FText::Format(
			FText::FromString(TEXT("取出发酵酿 x{0}（喝下壮行：体力恢复加快）")),
			FText::AsNumber(Taken - Leftover)));
		return;
	}
	// 投料一批：批次已满/原料不足先 Toast 说明不扣包；扣包后
	// 入队失败（批次被改的极端情况）原料全额退回，不吞料
	if (Barrel->GetBatchSpace() <= 0)
	{
		Toast(FText::Format(
			FText::FromString(TEXT("发酵桶批次已满（{0} 批），发酵中 {1}%")),
			FText::AsNumber(Barrel->GetPendingBatches()),
			FText::AsNumber(FMath::RoundToInt(Barrel->GetFermentProgress01() * 100.f))));
		return;
	}
	const int32 FoodCost = FMath::Max(Barrel->FoodPerBatch, 1);
	const int32 WaterCost = FMath::Max(Barrel->WaterPerBatch, 1);
	if (InventoryComp->CountItem(Barrel->FoodItemId) < FoodCost
		|| InventoryComp->CountItem(Barrel->WaterItemId) < WaterCost)
	{
		Toast(FText::Format(
			FText::FromString(TEXT("投料需要食料 x{0}+净水 x{1}（菜园收食料、净水器取净水）")),
			FText::AsNumber(FoodCost), FText::AsNumber(WaterCost)));
		return;
	}
	if (!InventoryComp->RemoveItem(Barrel->FoodItemId, FoodCost))
	{
		return; // 计数与扣除之间背包被改：不扣不投，状态不变
	}
	if (!InventoryComp->RemoveItem(Barrel->WaterItemId, WaterCost))
	{
		InventoryComp->AddItem(Barrel->FoodItemId, FoodCost); // 退回已扣食料
		return;
	}
	if (!Barrel->TryLoadBatch(this))
	{
		InventoryComp->AddItem(Barrel->FoodItemId, FoodCost);
		InventoryComp->AddItem(Barrel->WaterItemId, WaterCost);
		return;
	}
	SyncLegacyInventoryMirror();
	Toast(FText::Format(
		FText::FromString(TEXT("已投料发酵（待发酵 {0} 批，约 {1} 分钟一批出酿 x{2}）")),
		FText::AsNumber(Barrel->GetPendingBatches()),
		FText::AsNumber(FMath::RoundToInt(Barrel->FermentSecondsPerBatch / 60.f)),
		FText::AsNumber(FMath::Max(Barrel->BrewPerBatch, 1))));
}

void ALDPlayerCharacter::HandleDryingInteractRequested(ALDDryingRack* Rack, AActor* /*Interactor*/)
{
	if (!Rack || !InventoryComp) return;
	// 反馈走 HUD 既有单槽 Toast（Normal 不弹窗，同发酵桶通道）；
	// HUD 未就绪时落日志，不静默吞掉反馈
	auto Toast = [this](const FText& Message)
	{
		if (APlayerController* PC = Cast<APlayerController>(GetController()))
		{
			if (ALDHUD* HUD = Cast<ALDHUD>(PC->GetHUD()))
			{
				if (HUD->TouchHUD)
				{
					HUD->TouchHUD->ShowToast(Message);
					return;
				}
			}
		}
		UE_LOG(LogTemp, Log, TEXT("[LastDawn][DryingRack] %s"), *Message.ToString());
	};
	// 优先级与晾晒架 GetInteractPrompt 一致：取干货 > 投料。
	// 单一交互键逐次推进，玩家连按即可走完一轮存取。
	if (Rack->GetReadyTotal() > 0)
	{
		// 逐 Id 先查容量再取货：满包/超重时该种容量为 0、取 0
		// 件留架不吞；容量够多少取多少，剩余留架。肉干先取、
		// 鱼干后取，容量按入包后背包状态逐种现算。
		int32 TakenMeat = 0;
		int32 TakenFish = 0;
		const FName ReadyIds[2] = { Rack->DriedMeatItemId, Rack->DriedFishItemId };
		for (int32 i = 0; i < 2; ++i)
		{
			const int32 Capacity = InventoryComp->CapacityFor(ReadyIds[i]);
			const int32 Taken = Rack->TryTakeReady(ReadyIds[i], Capacity, this);
			if (Taken <= 0) continue;
			const int32 Leftover = InventoryComp->AddItem(ReadyIds[i], Taken);
			if (Leftover > 0)
			{
				// 容量预检与入包之间背包被改的极端情况：装不下
				// 的退回成品仓，不吞货
				Rack->AddReadyItem(ReadyIds[i], Leftover);
			}
			if (i == 0) TakenMeat = Taken - Leftover;
			else TakenFish = Taken - Leftover;
		}
		if (TakenMeat + TakenFish <= 0)
		{
			Toast(FText::FromString(TEXT("背包已满，干货先留在晾晒架上")));
			return;
		}
		SyncLegacyInventoryMirror();
		FString Summary;
		if (TakenMeat > 0) Summary += FString::Printf(TEXT("肉干 x%d"), TakenMeat);
		if (TakenFish > 0)
		{
			if (!Summary.IsEmpty()) Summary += TEXT("、");
			Summary += FString::Printf(TEXT("鱼干 x%d"), TakenFish);
		}
		Toast(FText::FromString(FString::Printf(
			TEXT("取出%s（耐储口粮，饱食低于烤食）"), *Summary)));
		return;
	}
	// 投料一件：满架先 Toast 说明不扣包；生鱼优先于生肉
	// （腐败更快，见 Docs/DryingRack.md）；扣包后入架失败
	// （架位被改的极端情况）原料全额退回，不吞料
	if (Rack->GetFreeSlots() <= 0)
	{
		Toast(FText::Format(
			FText::FromString(TEXT("晾晒架已挂满（{0} 位），等晾成取走再投")),
			FText::AsNumber(Rack->GetOccupiedSlots())));
		return;
	}
	const bool bHasFish = InventoryComp->CountItem(Rack->RawFishItemId) > 0;
	const bool bHasMeat = InventoryComp->CountItem(Rack->RawMeatItemId) > 0;
	if (!bHasFish && !bHasMeat)
	{
		Toast(FText::FromString(TEXT("投料需要生肉或生鱼（打猎/钓鱼得，挂上风干成干货）")));
		return;
	}
	const FName InputId = bHasFish ? Rack->RawFishItemId : Rack->RawMeatItemId;
	if (!InventoryComp->RemoveItem(InputId, 1))
	{
		return; // 计数与扣除之间背包被改：不扣不投，状态不变
	}
	if (!Rack->TryLoadItem(InputId, this))
	{
		InventoryComp->AddItem(InputId, 1); // 退回原料，不吞料
		return;
	}
	SyncLegacyInventoryMirror();
	Toast(FText::Format(
		FText::FromString(Rack->IsWeatherPaused()
			? TEXT("已挂上{0}（下雨暂停风干，雨停自动继续；架上 {1} 位）")
			: TEXT("已挂上{0}风干（约 {2} 分钟成干货；架上 {1} 位）")),
		FText::FromString(bHasFish ? TEXT("生鱼") : TEXT("生肉")),
		FText::AsNumber(Rack->GetOccupiedSlots()),
		FText::AsNumber(FMath::RoundToInt(Rack->DrySecondsPerItem / 60.f))));
}

void ALDPlayerCharacter::HandleLoomInteractRequested(ALDLoom* Loom, AActor* /*Interactor*/)
{
	if (!Loom || !InventoryComp) return;
	// 反馈走 HUD 既有单槽 Toast（Normal 不弹窗，同晾晒架
	// 通道）；HUD 未就绪时落日志，不静默吞掉反馈
	auto Toast = [this](const FText& Message)
	{
		if (APlayerController* PC = Cast<APlayerController>(GetController()))
		{
			if (ALDHUD* HUD = Cast<ALDHUD>(PC->GetHUD()))
			{
				if (HUD->TouchHUD)
				{
					HUD->TouchHUD->ShowToast(Message);
					return;
				}
			}
		}
		UE_LOG(LogTemp, Log, TEXT("[LastDawn][Loom] %s"), *Message.ToString());
	};
	// 优先级与织布机 GetInteractPrompt 一致：取布 > 投纤维。
	// 单一交互键逐次推进，玩家连按即可走完一轮存取。
	if (Loom->GetReadyClothCount() > 0)
	{
		// 先查容量再取布：满包/超重时容量为 0、取 0 件留机
		// 不吞；容量够多少取多少，剩余留机
		const int32 Capacity = InventoryComp->CapacityFor(Loom->ClothItemId);
		const int32 Taken = Loom->TryTakeCloth(Capacity, this);
		if (Taken <= 0)
		{
			Toast(FText::FromString(TEXT("背包已满，布料先留在织布机里")));
			return;
		}
		const int32 Leftover = InventoryComp->AddItem(Loom->ClothItemId, Taken);
		if (Leftover > 0)
		{
			// 容量预检与入包之间背包被改的极端情况：装不下
			// 的退回成品仓，不吞货
			Loom->AddReadyCloth(Leftover);
		}
		SyncLegacyInventoryMirror();
		Toast(FText::Format(
			FText::FromString(TEXT("取出布料 x{0}（做绷带更省料）")),
			FText::AsNumber(Taken - Leftover)));
		return;
	}
	// 投纤维一织位：满机先 Toast 说明不扣包；纤维不足明
	// 说差额；扣包后入机失败（织位被改的极端情况）全额
	// 退回，不吞料。破损暂停照常可投（修好自动续织）。
	if (Loom->GetFreeSlots() <= 0)
	{
		Toast(FText::Format(
			FText::FromString(TEXT("织布机已织满（{0} 位），等织成取走再投")),
			FText::AsNumber(Loom->GetOccupiedSlots())));
		return;
	}
	const int32 Cost = FMath::Max(Loom->FiberPerSlot, 1);
	if (InventoryComp->CountItem(Loom->FiberItemId) < Cost)
	{
		Toast(FText::Format(
			FText::FromString(TEXT("投料需要纤维 x{0}（采集纤维得，织成布料）")),
			FText::AsNumber(Cost)));
		return;
	}
	if (!InventoryComp->RemoveItem(Loom->FiberItemId, Cost))
	{
		return; // 计数与扣除之间背包被改：不扣不投，状态不变
	}
	if (!Loom->TryLoadFiber(this))
	{
		InventoryComp->AddItem(Loom->FiberItemId, Cost); // 退回纤维，不吞料
		return;
	}
	SyncLegacyInventoryMirror();
	Toast(FText::Format(
		FText::FromString(Loom->IsBroken()
			? TEXT("已投纤维（织布机破损暂停，修理后自动续织；机上 {0} 位）")
			: TEXT("已投纤维开织（约 {1} 分钟成布；机上 {0} 位）")),
		FText::AsNumber(Loom->GetOccupiedSlots()),
		FText::AsNumber(FMath::RoundToInt(Loom->WeaveSecondsPerCloth / 60.f))));
}

void ALDPlayerCharacter::HandleFishTrapInteractRequested(ALDFishTrap* Trap, AActor* /*Interactor*/)
{
	if (!Trap || !InventoryComp) return;
	// 反馈走 HUD 既有单槽 Toast（Normal 不弹窗，同织布机
	// 通道）；HUD 未就绪时落日志，不静默吞掉反馈
	auto Toast = [this](const FText& Message)
	{
		if (APlayerController* PC = Cast<APlayerController>(GetController()))
		{
			if (ALDHUD* HUD = Cast<ALDHUD>(PC->GetHUD()))
			{
				if (HUD->TouchHUD)
				{
					HUD->TouchHUD->ShowToast(Message);
					return;
				}
			}
		}
		UE_LOG(LogTemp, Log, TEXT("[LastDawn][FishTrap] %s"), *Message.ToString());
	};
	// 单键优先级：破损修理 > 收鱼 > 投饵/下笼/收笼
	// （与捕鱼笼 GetInteractPrompt 一致）
	if (Trap->IsBroken())
	{
		const bool bRepaired = Building
			&& Building->RepairActorPiece(Trap, FName(TEXT("FishTrap")));
		if (bRepaired) Trap->RefreshPauseState();
		Toast(FText::FromString(bRepaired
			? TEXT("捕鱼笼已修理，恢复捕鱼")
			: TEXT("材料不足，捕鱼笼未修理（破损暂停捕鱼）")));
		return;
	}
	if (Trap->GetStoredFishCount() > 0)
	{
		// 先查容量再收鱼：满包/超重容量为 0、收 0 条留笼
		// 不吞；容量够多少收多少，剩余留笼
		const int32 Capacity = InventoryComp->CapacityFor(Trap->FishItemId);
		const int32 Taken = Trap->TryTakeFish(Capacity, this);
		if (Taken <= 0)
		{
			Toast(FText::FromString(TEXT("背包已满，生鱼先留在捕鱼笼里")));
			return;
		}
		const int32 Leftover = InventoryComp->AddItem(Trap->FishItemId, Taken);
		if (Leftover > 0)
		{
			Trap->AddStoredFish(Leftover); // 入包剩余退回笼仓，不吞货
		}
		SyncLegacyInventoryMirror();
		Toast(FText::Format(
			FText::FromString(TEXT("收走生鱼 x{0}（笼里还剩 {1} 条）")),
			FText::AsNumber(Taken - Leftover),
			FText::AsNumber(Trap->GetStoredFishCount())));
		return;
	}
	if (Trap->HasBait())
	{
		// 已投饵下笼等待判定：不叠饵、不吞饵，状态说明即可
		Toast(Trap->GetStatusText());
		return;
	}
	// 投饵二选一：生肉饵优先（饵效长、概率高），无生肉
	// 才用草药饵；先扣包、TryLoadBait 失败全额退回。
	const int32 MeatCost = FMath::Max(Trap->MeatBaitCount, 1);
	const int32 HerbCost = FMath::Max(Trap->HerbBaitCount, 1);
	if (InventoryComp->CountItem(Trap->MeatBaitItemId) >= MeatCost)
	{
		if (!InventoryComp->RemoveItem(Trap->MeatBaitItemId, MeatCost))
		{
			return; // 计数与扣除之间背包被改：不扣不投
		}
		if (!Trap->TryLoadBait(ELDFishTrapBaitType::RawMeat, this))
		{
			InventoryComp->AddItem(Trap->MeatBaitItemId, MeatCost);
			Toast(Trap->GetStatusText());
			return;
		}
		SyncLegacyInventoryMirror();
		Toast(FText::FromString(TEXT("已投生肉饵下笼（约 10 分钟一轮判定，回来收鱼）")));
		return;
	}
	if (InventoryComp->CountItem(Trap->HerbBaitItemId) >= HerbCost)
	{
		if (!InventoryComp->RemoveItem(Trap->HerbBaitItemId, HerbCost))
		{
			return;
		}
		if (!Trap->TryLoadBait(ELDFishTrapBaitType::Herb, this))
		{
			InventoryComp->AddItem(Trap->HerbBaitItemId, HerbCost);
			Toast(Trap->GetStatusText());
			return;
		}
		SyncLegacyInventoryMirror();
		Toast(FText::FromString(TEXT("已投草药饵下笼（约 10 分钟一轮判定，回来收鱼）")));
		return;
	}
	// 两种饵都没有：未下笼则无饵下笼（低概率保底），已
	// 无饵下笼中再交互则收笼停表
	if (!Trap->IsDeployed())
	{
		if (Trap->TryDeploy(this))
		{
			Toast(FText::FromString(TEXT("已无饵下笼（中鱼率低；投生肉 x1 或草药 x2 更稳）")));
		}
		else
		{
			Toast(Trap->GetStatusText());
		}
		return;
	}
	if (Trap->TryStow(this))
	{
		Toast(FText::FromString(TEXT("已收笼（投饵后再下笼）")));
	}
	else
	{
		Toast(Trap->GetStatusText());
	}
}

void ALDPlayerCharacter::HandleSaltPanInteractRequested(ALDSaltPan* Pan, AActor* /*Interactor*/)
{
	if (!Pan || !InventoryComp) return;
	auto Toast = [this](const FText& Message)
	{
		if (APlayerController* PC = Cast<APlayerController>(GetController()))
		{
			if (ALDHUD* HUD = Cast<ALDHUD>(PC->GetHUD()))
			{
				if (HUD->TouchHUD)
				{
					HUD->TouchHUD->ShowToast(Message);
					return;
				}
			}
		}
		UE_LOG(LogTemp, Log, TEXT("[LastDawn][SaltPan] %s"), *Message.ToString());
	};
	// 单键优先级：破损修理 > 取盐 > 注水（与制盐盘
	// GetInteractPrompt 一致）
	if (Pan->IsBroken())
	{
		const bool bRepaired = Building
			&& Building->RepairActorPiece(Pan, FName(TEXT("SaltPan")));
		if (bRepaired) Pan->RefreshPauseState();
		Toast(FText::FromString(bRepaired
			? TEXT("制盐盘已修理，恢复晒盐")
			: TEXT("材料不足，制盐盘未修理（破损暂停晒盐）")));
		return;
	}
	if (Pan->GetReadySaltCount() > 0)
	{
		const int32 Capacity = InventoryComp->CapacityFor(Pan->SaltItemId);
		const int32 Taken = Pan->TryTakeSalt(Capacity, this);
		if (Taken <= 0)
		{
			Toast(FText::FromString(TEXT("背包已满，盐先留在制盐盘成品仓里")));
			return;
		}
		const int32 Leftover = InventoryComp->AddItem(Pan->SaltItemId, Taken);
		if (Leftover > 0)
		{
			Pan->AddReadySalt(Leftover); // 入包剩余退回成品仓，不吞货
		}
		SyncLegacyInventoryMirror();
		Toast(FText::Format(
			FText::FromString(TEXT("取出盐 x{0}（工作台可盐腌肉干/鱼干）")),
			FText::AsNumber(Taken - Leftover)));
		return;
	}
	if (Pan->HasWater())
	{
		// 晒制中/满仓暂留：单批制不可追加，状态说明即可
		Toast(Pan->GetStatusText());
		return;
	}
	// 注水二选一：优先脏水（省净水饮用储备，出盐少一
	// 档），脏水不足 2 份才用净水（满额出盐）；先扣包、
	// TryAddWater 失败全额退回。注水前 CanAddWater 预
	// 检（成品仓装不下本批时不扣包、先取盐腾仓）。
	const int32 Cost = FMath::Max(Pan->WaterPerBatch, 1);
	const bool bUseDirty = InventoryComp->CountItem(Pan->DirtyWaterItemId) >= Cost;
	const bool bUseClean = !bUseDirty
		&& InventoryComp->CountItem(Pan->CleanWaterItemId) >= Cost;
	if (!bUseDirty && !bUseClean)
	{
		Toast(FText::Format(
			FText::FromString(TEXT("注水晒盐需要脏水或净水 x{0}（脏水优先，出盐少一档）")),
			FText::AsNumber(Cost)));
		return;
	}
	const FName WaterItemId = bUseDirty ? Pan->DirtyWaterItemId : Pan->CleanWaterItemId;
	FString Reason;
	if (!Pan->CanAddWater(WaterItemId, Reason))
	{
		Toast(FText::FromString(Reason));
		return;
	}
	if (!InventoryComp->RemoveItem(WaterItemId, Cost))
	{
		return; // 计数与扣除之间背包被改：不扣不注
	}
	if (!Pan->TryAddWater(WaterItemId, this))
	{
		InventoryComp->AddItem(WaterItemId, Cost); // 全额退回，不吞水
		Toast(Pan->GetStatusText());
		return;
	}
	SyncLegacyInventoryMirror();
	Toast(FText::Format(
		FText::FromString(bUseDirty
			? TEXT("已注脏水晒盐（约 {0} 分钟出盐 x{1}，下雨暂停、入夜变慢）")
			: TEXT("已注净水晒盐（约 {0} 分钟出盐 x{1}，下雨暂停、入夜变慢）")),
		FText::AsNumber(FMath::RoundToInt(Pan->EvaporateSeconds / 60.f)),
		FText::AsNumber(Pan->GetExpectedSaltYield())));
}

void ALDPlayerCharacter::HandleWaterTankInteractRequested(ALDWaterTank* Tank, AActor* /*Interactor*/)
{
	if (!Tank || !InventoryComp) return;
	auto Toast = [this](const FText& Message)
	{
		if (APlayerController* PC = Cast<APlayerController>(GetController()))
		{
			if (ALDHUD* HUD = Cast<ALDHUD>(PC->GetHUD()))
			{
				if (HUD->TouchHUD)
				{
					HUD->TouchHUD->ShowToast(Message);
					return;
				}
			}
		}
		UE_LOG(LogTemp, Log, TEXT("[LastDawn][WaterTank] %s"), *Message.ToString());
	};
	// 单键优先级：破损修理 > 身带净水且罐未满先注水 >
	// 取水（身带净水走近多半是来存的；存完再按一次即
	// 转取水，不需额外按键/弹窗）
	if (Tank->IsBroken())
	{
		const bool bRepaired = Building
			&& Building->RepairActorPiece(Tank, FName(TEXT("WaterTank")));
		if (bRepaired) Tank->RefreshLeakState();
		Toast(FText::FromString(bRepaired
			? TEXT("储水罐已修理，停止漏水")
			: TEXT("材料不足，储水罐未修理（破损漏水中，先取水用掉）")));
		return;
	}
	const int32 Carried = InventoryComp->CountItem(Tank->CleanWaterItemId);
	if (Carried > 0 && Tank->GetFreeWholeUnits() > 0)
	{
		// 先扣 min(身带, 罐空位) 再注入，实际注入差额退
		// 回背包（部分注满剩余留包，不吞不扣）
		const int32 ToFill = FMath::Min(Carried, Tank->GetFreeWholeUnits());
		if (!InventoryComp->RemoveItem(Tank->CleanWaterItemId, ToFill))
		{
			return;
		}
		const int32 Added = Tank->TryFillCleanWater(ToFill, this);
		if (Added < ToFill)
		{
			InventoryComp->AddItem(Tank->CleanWaterItemId, ToFill - Added);
		}
		SyncLegacyInventoryMirror();
		Toast(FText::Format(
			FText::FromString(TEXT("已存入净水 x{0}（罐内 {1} 份）")),
			FText::AsNumber(Added),
			FText::AsNumber(Tank->GetTakeableUnits())));
		return;
	}
	if (Tank->GetTakeableUnits() > 0)
	{
		const int32 Capacity = InventoryComp->CapacityFor(Tank->CleanWaterItemId);
		const int32 Taken = Tank->TryTakeCleanWater(Capacity, this);
		if (Taken <= 0)
		{
			Toast(FText::FromString(TEXT("背包已满，净水先留在储水罐里")));
			return;
		}
		const int32 Leftover = InventoryComp->AddItem(Tank->CleanWaterItemId, Taken);
		if (Leftover > 0)
		{
			Tank->TryFillCleanWater(Leftover, this); // 入包剩余退回罐内
		}
		SyncLegacyInventoryMirror();
		Toast(FText::Format(
			FText::FromString(TEXT("取出净水 x{0}（罐内还剩 {1} 份）")),
			FText::AsNumber(Taken - Leftover),
			FText::AsNumber(Tank->GetTakeableUnits())));
		return;
	}
	Toast(Tank->GetStatusText());
}

void ALDPlayerCharacter::HandleCheesePressInteractRequested(ALDCheesePress* Press, AActor* /*Interactor*/)
{
	if (!Press || !InventoryComp) return;
	auto Toast = [this](const FText& Message)
	{
		if (APlayerController* PC = Cast<APlayerController>(GetController()))
		{
			if (ALDHUD* HUD = Cast<ALDHUD>(PC->GetHUD()))
			{
				if (HUD->TouchHUD)
				{
					HUD->TouchHUD->ShowToast(Message);
					return;
				}
			}
		}
		UE_LOG(LogTemp, Log, TEXT("[LastDawn][CheesePress] %s"), *Message.ToString());
	};
	// 单键优先级：破损修理 > 取奶酪 > 投奶（与压制架
	// GetInteractPrompt 一致）
	if (Press->IsBroken())
	{
		const bool bRepaired = Building
			&& Building->RepairActorPiece(Press, FName(TEXT("CheesePress")));
		if (bRepaired) Press->RefreshPauseState();
		Toast(FText::FromString(bRepaired
			? TEXT("奶酪压制架已修理，恢复压制")
			: TEXT("材料不足，奶酪压制架未修理（破损暂停压制）")));
		return;
	}
	if (Press->GetReadyCheeseCount() > 0)
	{
		const int32 Capacity = InventoryComp->CapacityFor(Press->CheeseItemId);
		const int32 Taken = Press->TryCollectCheese(Capacity, this);
		if (Taken <= 0)
		{
			Toast(FText::FromString(TEXT("背包已满，奶酪先留在压制架成品仓里")));
			return;
		}
		const int32 Leftover = InventoryComp->AddItem(Press->CheeseItemId, Taken);
		if (Leftover > 0)
		{
			Press->AddReadyCheese(Leftover); // 入包剩余退回成品仓，不吞货
		}
		SyncLegacyInventoryMirror();
		Toast(FText::Format(
			FText::FromString(TEXT("取出奶酪 x{0}（顶饱耐放的储备粮）")),
			FText::AsNumber(Taken - Leftover)));
		return;
	}
	// 投奶：先查羊奶量与 CanLoadMilk 预检（压位全满/成品
	// 仓装不下在压产出时不扣包），再扣 MilkPerSlot 份羊
	// 奶、TryLoadMilk 失败全额退回。酸雨/普通雨均可投奶
	// （普通雨棚下照常压、酸雨投后暂停等雨停）。
	const int32 Cost = FMath::Max(Press->MilkPerSlot, 1);
	if (InventoryComp->CountItem(Press->MilkItemId) < Cost)
	{
		Toast(FText::Format(
			FText::FromString(TEXT("投奶压酪需要羊奶 x{0}（畜牧围栏产出）")),
			FText::AsNumber(Cost)));
		return;
	}
	FString Reason;
	if (!Press->CanLoadMilk(Reason))
	{
		Toast(FText::FromString(Reason));
		return;
	}
	if (!InventoryComp->RemoveItem(Press->MilkItemId, Cost))
	{
		return; // 计数与扣除之间背包被改：不扣不投
	}
	if (!Press->TryLoadMilk(this))
	{
		InventoryComp->AddItem(Press->MilkItemId, Cost); // 全额退回，不吞奶
		Toast(Press->GetStatusText());
		return;
	}
	SyncLegacyInventoryMirror();
	Toast(FText::Format(
		FText::FromString(TEXT("已投羊奶压酪（约 {0} 分钟出一份奶酪，普通雨不停、酸雨暂停）")),
		FText::AsNumber(FMath::RoundToInt(Press->PressSecondsPerSlot / 60.f))));
}

void ALDPlayerCharacter::HandleGlassworksInteractRequested(ALDGlassworks* Glassworks, AActor* /*Interactor*/)
{
	if (!Glassworks || !InventoryComp) return;
	auto Toast = [this](const FText& Message)
	{
		if (APlayerController* PC = Cast<APlayerController>(GetController()))
		{
			if (ALDHUD* HUD = Cast<ALDHUD>(PC->GetHUD()))
			{
				if (HUD->TouchHUD)
				{
					HUD->TouchHUD->ShowToast(Message);
					return;
				}
			}
		}
		UE_LOG(LogTemp, Log, TEXT("[LastDawn][Glassworks] %s"), *Message.ToString());
	};
	// 单键优先级：破损修理 > 取玻璃罐 > 开炉（与工坊
	// GetInteractPrompt 一致；烧制中无待取罐时 Toast 状态）
	if (Glassworks->IsBroken())
	{
		const bool bRepaired = Building
			&& Building->RepairActorPiece(Glassworks, FName(TEXT("Glassworks")));
		if (bRepaired) Glassworks->RefreshPauseState();
		Toast(FText::FromString(bRepaired
			? TEXT("玻璃工坊已修理，恢复烧制")
			: TEXT("材料不足，玻璃工坊未修理（破损停工）")));
		return;
	}
	if (Glassworks->GetReadyGlassJarCount() > 0)
	{
		const int32 Capacity = InventoryComp->CapacityFor(Glassworks->GlassJarItemId);
		const int32 Taken = Glassworks->TakeGlassJars(Capacity, this);
		if (Taken <= 0)
		{
			Toast(FText::FromString(TEXT("背包已满，玻璃罐先留在工坊成品仓里")));
			return;
		}
		const int32 Leftover = InventoryComp->AddItem(Glassworks->GlassJarItemId, Taken);
		if (Leftover > 0)
		{
			Glassworks->AddReadyGlassJars(Leftover); // 入包剩余退回成品仓，不吞货
		}
		SyncLegacyInventoryMirror();
		Toast(FText::Format(
			FText::FromString(TEXT("取出玻璃罐 x{0}")),
			FText::AsNumber(Taken - Leftover)));
		return;
	}
	if (Glassworks->IsFiring())
	{
		// 烧制中单批不可加料：状态说明即可（含雨天半速/
		// 酸雨暂停文案）
		Toast(Glassworks->GetStatusText());
		return;
	}
	// 开炉：先 CanStartBatch 预检（成品仓装不下下一批时
	// 不扣包），再双料原子扣除（ConsumeItems 全有或全
	// 无），StartBatch 失败两样全部退回。雨天/酸雨可开
	// 炉（开后半速/暂停等天气过去，工坊自查天气）。
	FString Reason;
	if (!Glassworks->CanStartBatch(Reason))
	{
		Toast(FText::FromString(Reason));
		return;
	}
	const int32 StoneCost = FMath::Max(Glassworks->StonePerBatch, 1);
	const int32 CharcoalCost = FMath::Max(Glassworks->CharcoalPerBatch, 1);
	if (InventoryComp->CountItem(Glassworks->StoneItemId) < StoneCost
		|| InventoryComp->CountItem(Glassworks->CharcoalItemId) < CharcoalCost)
	{
		Toast(FText::Format(
			FText::FromString(TEXT("开炉烧玻璃罐需要石头 x{0} + 木炭 x{1}（木炭土窑产出）")),
			FText::AsNumber(StoneCost), FText::AsNumber(CharcoalCost)));
		return;
	}
	const TArray<FLDItemAmount> Costs = {
		FLDItemAmount(Glassworks->StoneItemId, StoneCost),
		FLDItemAmount(Glassworks->CharcoalItemId, CharcoalCost),
	};
	if (!InventoryComp->ConsumeItems(Costs))
	{
		return; // 计数与扣除之间背包被改：不扣不开炉
	}
	if (!Glassworks->StartBatch(this))
	{
		InventoryComp->AddItem(Glassworks->StoneItemId, StoneCost);
		InventoryComp->AddItem(Glassworks->CharcoalItemId, CharcoalCost);
		Toast(Glassworks->GetStatusText());
		return;
	}
	SyncLegacyInventoryMirror();
	Toast(FText::Format(
		FText::FromString(TEXT("已开炉烧玻璃罐（约 {0} 分钟出罐 x{1}，雨天半速、酸雨暂停、夜里炉火显眼）")),
		FText::AsNumber(FMath::RoundToInt(Glassworks->FiringSeconds / 60.f)),
		FText::AsNumber(Glassworks->GlassJarsPerBatch)));
}

void ALDPlayerCharacter::HandleMillInteractRequested(ALDMill* Mill, AActor* /*Interactor*/)
{
	if (!Mill || !InventoryComp) return;
	auto Toast = [this](const FText& Message)
	{
		if (APlayerController* PC = Cast<APlayerController>(GetController()))
		{
			if (ALDHUD* HUD = Cast<ALDHUD>(PC->GetHUD()))
			{
				if (HUD->TouchHUD)
				{
					HUD->TouchHUD->ShowToast(Message);
					return;
				}
			}
		}
		UE_LOG(LogTemp, Log, TEXT("[LastDawn][Mill] %s"), *Message.ToString());
	};
	// 单键优先级：破损修理 > 取面粉 > 投小麦（与磨坊
	// GetInteractPrompt 一致）
	if (Mill->IsBroken())
	{
		const bool bRepaired = Building
			&& Building->RepairActorPiece(Mill, FName(TEXT("Mill")));
		if (bRepaired) Mill->RefreshPauseState();
		Toast(FText::FromString(bRepaired
			? TEXT("石磨磨坊已修理，恢复磨粉")
			: TEXT("材料不足，石磨磨坊未修理（破损暂停磨粉）")));
		return;
	}
	if (Mill->GetReadyFlourCount() > 0)
	{
		const int32 Capacity = InventoryComp->CapacityFor(Mill->FlourItemId);
		const int32 Taken = Mill->TryCollectFlour(Capacity, this);
		if (Taken <= 0)
		{
			Toast(FText::FromString(TEXT("背包已满，面粉先留在磨坊面粉仓里")));
			return;
		}
		const int32 Leftover = InventoryComp->AddItem(Mill->FlourItemId, Taken);
		if (Leftover > 0)
		{
			Mill->AddReadyFlour(Leftover); // 入包剩余退回面粉仓，不吞货
		}
		SyncLegacyInventoryMirror();
		Toast(FText::Format(
			FText::FromString(TEXT("取出面粉 x{0}（加净水篝火烘面包）")),
			FText::AsNumber(Taken - Leftover)));
		return;
	}
	// 投麦：投量 = min(背包小麦, GetMaxLoadableWheat) 向
	// 下取整批；先预检再扣包，TryLoadWheat 少装时差额全
	// 额退回。酸雨/普通雨均可投麦（普通雨棚下照常磨、酸
	// 雨投后暂停等雨停）。
	FString Reason;
	if (!Mill->CanLoadWheat(Reason))
	{
		Toast(FText::FromString(Reason));
		return;
	}
	const int32 PerBatch = FMath::Max(Mill->WheatPerBatch, 1);
	const int32 Load = (FMath::Min(
		InventoryComp->CountItem(Mill->WheatItemId),
		Mill->GetMaxLoadableWheat()) / PerBatch) * PerBatch;
	if (Load < PerBatch)
	{
		Toast(FText::Format(
			FText::FromString(TEXT("磨粉需要小麦 x{0}（游商/补给箱获得）")),
			FText::AsNumber(PerBatch)));
		return;
	}
	if (!InventoryComp->RemoveItem(Mill->WheatItemId, Load))
	{
		return; // 计数与扣除之间背包被改：不扣不投
	}
	const int32 Loaded = Mill->TryLoadWheat(Load, this);
	if (Loaded < Load)
	{
		InventoryComp->AddItem(Mill->WheatItemId, Load - Loaded); // 差额退回，不吞麦
	}
	if (Loaded <= 0)
	{
		Toast(Mill->GetStatusText());
		return;
	}
	SyncLegacyInventoryMirror();
	Toast(FText::Format(
		FText::FromString(TEXT("已投小麦 x{0} 磨粉（约 {1} 秒/批，普通雨不停、酸雨暂停）")),
		FText::AsNumber(Loaded),
		FText::AsNumber(FMath::RoundToInt(Mill->MillSecondsPerBatch))));
}

void ALDPlayerCharacter::HandleOilPressInteractRequested(ALDOilPress* OilPress, AActor* /*Interactor*/)
{
	if (!OilPress || !InventoryComp) return;
	auto Toast = [this](const FText& Message)
	{
		if (APlayerController* PC = Cast<APlayerController>(GetController()))
		{
			if (ALDHUD* HUD = Cast<ALDHUD>(PC->GetHUD()))
			{
				if (HUD->TouchHUD)
				{
					HUD->TouchHUD->ShowToast(Message);
					return;
				}
			}
		}
		UE_LOG(LogTemp, Log, TEXT("[LastDawn][OilPress] %s"), *Message.ToString());
	};
	// 单键优先级：破损修理 > 取食用油 > 压榨中状态 > 投
	// 作物种子（与榨油坊 GetInteractPrompt 一致；压榨中/
	// 破损时取油照常，故取油排在压榨中状态之前）
	if (OilPress->IsBroken())
	{
		const bool bRepaired = Building
			&& Building->RepairActorPiece(OilPress, FName(TEXT("OilPress")));
		if (bRepaired) OilPress->RefreshPauseState();
		Toast(FText::FromString(bRepaired
			? TEXT("榨油坊已修理，恢复榨油")
			: TEXT("材料不足，榨油坊未修理（破损停工）")));
		return;
	}
	if (OilPress->GetReadyOilCount() > 0)
	{
		const int32 Capacity = InventoryComp->CapacityFor(OilPress->OilItemId);
		const int32 Taken = OilPress->TakeOil(Capacity, this);
		if (Taken <= 0)
		{
			Toast(FText::FromString(TEXT("背包已满，食用油先留在榨油坊成品仓里")));
			return;
		}
		const int32 Leftover = InventoryComp->AddItem(OilPress->OilItemId, Taken);
		if (Leftover > 0)
		{
			OilPress->AddReadyOil(Leftover); // 入包剩余退回成品仓，不吞货
		}
		SyncLegacyInventoryMirror();
		Toast(FText::Format(
			FText::FromString(TEXT("取出食用油 x{0}（篝火油炸鱼/灌燃烧瓶）")),
			FText::AsNumber(Taken - Leftover)));
		return;
	}
	if (OilPress->IsPressing())
	{
		// 压榨中单槽不可加料：状态说明即可（含酸雨暂停文案）
		Toast(OilPress->GetStatusText());
		return;
	}
	// 投料：先 CanStartBatch 预检（成品仓装不下下一批时
	// 不扣包），再查种子量原子扣除，StartBatch 失败全额
	// 退回。酸雨可投（开后暂停等酸雨过去，榨油坊自查）。
	FString Reason;
	if (!OilPress->CanStartBatch(Reason))
	{
		Toast(FText::FromString(Reason));
		return;
	}
	const int32 SeedCost = FMath::Max(OilPress->SeedsPerBatch, 1);
	if (InventoryComp->CountItem(OilPress->SeedItemId) < SeedCost)
	{
		Toast(FText::Format(
			FText::FromString(TEXT("榨油需要作物种子 x{0}（草药育种/收获返种/游商获得）")),
			FText::AsNumber(SeedCost)));
		return;
	}
	if (!InventoryComp->RemoveItem(OilPress->SeedItemId, SeedCost))
	{
		return; // 计数与扣除之间背包被改：不扣不投
	}
	if (!OilPress->StartBatch(this))
	{
		InventoryComp->AddItem(OilPress->SeedItemId, SeedCost); // 全额退回，不吞种子
		Toast(OilPress->GetStatusText());
		return;
	}
	SyncLegacyInventoryMirror();
	Toast(FText::Format(
		FText::FromString(TEXT("已投作物种子榨油（约 {0} 分钟出食用油 x{1}，普通雨不停、酸雨暂停、油脂气味夜里招怪）")),
		FText::AsNumber(FMath::RoundToInt(OilPress->PressingSeconds / 60.f)),
		FText::AsNumber(OilPress->OilPerBatch)));
}

void ALDPlayerCharacter::HandlePotteryInteractRequested(ALDPottery* Pottery, AActor* /*Interactor*/)
{
	if (!Pottery || !InventoryComp) return;
	auto Toast = [this](const FText& Message)
	{
		if (APlayerController* PC = Cast<APlayerController>(GetController()))
		{
			if (ALDHUD* HUD = Cast<ALDHUD>(PC->GetHUD()))
			{
				if (HUD->TouchHUD)
				{
					HUD->TouchHUD->ShowToast(Message);
					return;
				}
			}
		}
		UE_LOG(LogTemp, Log, TEXT("[LastDawn][Pottery] %s"), *Message.ToString());
	};
	// 单键优先级：破损修理 > 取陶罐 > 烧制中状态 > 投黏土
	// +木炭开窑（与陶器坊 GetInteractPrompt 一致；烧制中/
	// 破损时取陶罐照常，故取货排在烧制中状态之前）
	if (Pottery->IsBroken())
	{
		const bool bRepaired = Building
			&& Building->RepairActorPiece(Pottery, FName(TEXT("Pottery")));
		if (bRepaired) Pottery->RefreshPauseState();
		Toast(FText::FromString(bRepaired
			? TEXT("陶器坊已修理，恢复烧陶罐")
			: TEXT("材料不足，陶器坊未修理（破损停工）")));
		return;
	}
	if (Pottery->GetReadyClayPotCount() > 0)
	{
		const int32 Capacity = InventoryComp->CapacityFor(Pottery->ClayPotItemId);
		const int32 Taken = Pottery->TakeClayPots(Capacity, this);
		if (Taken <= 0)
		{
			Toast(FText::FromString(TEXT("背包已满，陶罐先留在陶器坊成品仓里")));
			return;
		}
		const int32 Leftover = InventoryComp->AddItem(Pottery->ClayPotItemId, Taken);
		if (Leftover > 0)
		{
			Pottery->AddReadyClayPots(Leftover); // 入包剩余退回成品仓，不吞货
		}
		SyncLegacyInventoryMirror();
		Toast(FText::Format(
			FText::FromString(TEXT("取出陶罐 x{0}（篝火陶罐炖肉省一份生肉）")),
			FText::AsNumber(Taken - Leftover)));
		return;
	}
	if (Pottery->IsFiring())
	{
		// 烧制中单窑不可加料：状态说明即可（含雨天半速/
		// 酸雨暂停文案）
		Toast(Pottery->GetStatusText());
		return;
	}
	// 开窑：先 CanStartBatch 预检（成品仓装不下下一批时
	// 不扣包），再双料原子扣除（ConsumeItems 全有或全
	// 无），StartBatch 失败两样全部退回。雨天/酸雨可开
	// 窑（开后半速/暂停等天气过去，陶器坊自查天气）。
	FString Reason;
	if (!Pottery->CanStartBatch(Reason))
	{
		Toast(FText::FromString(Reason));
		return;
	}
	const int32 ClayCost = FMath::Max(Pottery->ClayPerBatch, 1);
	const int32 CharcoalCost = FMath::Max(Pottery->CharcoalPerBatch, 1);
	if (InventoryComp->CountItem(Pottery->ClayItemId) < ClayCost
		|| InventoryComp->CountItem(Pottery->CharcoalItemId) < CharcoalCost)
	{
		Toast(FText::Format(
			FText::FromString(TEXT("开窑烧陶罐需要黏土 x{0} + 木炭 x{1}（黏土搜刮土堆/河岸、木炭土窑产出）")),
			FText::AsNumber(ClayCost), FText::AsNumber(CharcoalCost)));
		return;
	}
	const TArray<FLDItemAmount> Costs = {
		FLDItemAmount(Pottery->ClayItemId, ClayCost),
		FLDItemAmount(Pottery->CharcoalItemId, CharcoalCost),
	};
	if (!InventoryComp->ConsumeItems(Costs))
	{
		return; // 计数与扣除之间背包被改：不扣不开窑
	}
	if (!Pottery->StartBatch(this))
	{
		InventoryComp->AddItem(Pottery->ClayItemId, ClayCost);
		InventoryComp->AddItem(Pottery->CharcoalItemId, CharcoalCost);
		Toast(Pottery->GetStatusText());
		return;
	}
	SyncLegacyInventoryMirror();
	Toast(FText::Format(
		FText::FromString(TEXT("已开窑烧陶罐（约 {0} 分钟出陶罐 x{1}，雨天半速、酸雨暂停、夜里窑火显眼）")),
		FText::AsNumber(FMath::RoundToInt(Pottery->FiringSeconds / 60.f)),
		FText::AsNumber(Pottery->ClayPotsPerBatch)));
}

void ALDPlayerCharacter::HandleClayPotInteractRequested(ALDClayPot* Pot, AActor* /*Interactor*/)
{
	if (!Pot || !InventoryComp) return;
	auto Toast = [this](const FString& Message, bool bSuccess)
	{
		ShowMotorcycleActionFeedback(Message, bSuccess);
	};
	// 单键优先级（Docs/Pottery.md 陶罐容器节）：破损有货先
	// 抢救取走、取空再修理 > 取腌货 > 腌制中状态 > 存水
	// （带净水未满先存、否则取）> 空罐先腌后存。
	const bool bBroken = Pot->IsBroken();
	if (Pot->GetReadyTotal() > 0)
	{
		const int32 CapMeat = InventoryComp->CapacityFor(Pot->DriedMeatItemId);
		const int32 CapFish = InventoryComp->CapacityFor(Pot->DriedFishItemId);
		const FLDClayPotTakeResult Taken = Pot->TakeReadyCured(CapMeat, CapFish, this);
		if (Taken.DriedMeatTaken <= 0 && Taken.DriedFishTaken <= 0)
		{
			Toast(TEXT("背包已满，腌货先留在陶罐里"), false);
			return;
		}
		const int32 LeftMeat = InventoryComp->AddItem(Pot->DriedMeatItemId, Taken.DriedMeatTaken);
		const int32 LeftFish = InventoryComp->AddItem(Pot->DriedFishItemId, Taken.DriedFishTaken);
		if (LeftMeat > 0 || LeftFish > 0)
		{
			Pot->AddReadyCured(LeftMeat, LeftFish); // 入包剩余退回罐内不吞
		}
		SyncLegacyInventoryMirror();
		Toast(FString::Printf(TEXT("取出腌货：肉干 x%d、鱼干 x%d"),
			Taken.DriedMeatTaken - LeftMeat, Taken.DriedFishTaken - LeftFish), true);
		return;
	}
	if (Pot->GetStoredWaterUnits() > 0
		&& (bBroken || Pot->IsWaterFull()
			|| InventoryComp->CountItem(Pot->CleanWaterItemId) <= 0))
	{
		// 取水：先查容量传准（破损拒存、剩余退不回罐）
		const int32 Capacity = InventoryComp->CapacityFor(Pot->CleanWaterItemId);
		const int32 Taken = Pot->TryTakeCleanWater(
			FMath::Min(Capacity, Pot->GetStoredWaterUnits()), this);
		if (Taken <= 0)
		{
			Toast(TEXT("背包已满，净水先留在陶罐里"), false);
			return;
		}
		const int32 Leftover = InventoryComp->AddItem(Pot->CleanWaterItemId, Taken);
		if (Leftover > 0 && !bBroken)
		{
			Pot->TryDepositCleanWater(Leftover, this);
		}
		SyncLegacyInventoryMirror();
		Toast(FString::Printf(TEXT("从陶罐取净水 x%d（罐内还剩 %d/%d 份）"),
			Taken - Leftover, Pot->GetStoredWaterUnits(),
			Pot->WaterCapacityUnits), true);
		return;
	}
	if (bBroken)
	{
		const bool bRepaired = Building
			&& Building->RepairActorPiece(Pot, FName(TEXT("ClayPot")));
		if (bRepaired) Pot->RefreshPauseState();
		Toast(bRepaired
			? TEXT("陶罐已修理，可以腌制/储水了")
			: TEXT("材料不足，陶罐未修理（破损不能腌制/存水）"), bRepaired);
		return;
	}
	if (Pot->IsCuring())
	{
		Toast(Pot->GetStatusText().ToString(), true);
		return;
	}
	if (Pot->GetStoredWaterUnits() > 0)
	{
		// 带净水且未满：存水扩容，按返回值扣包
		const int32 Carried = InventoryComp->CountItem(Pot->CleanWaterItemId);
		const int32 Deposited = Pot->TryDepositCleanWater(
			FMath::Min(Carried, Pot->GetFreeWaterCapacity()), this);
		if (Deposited <= 0)
		{
			Toast(Pot->GetStatusText().ToString(), false);
			return;
		}
		InventoryComp->RemoveItem(Pot->CleanWaterItemId, Deposited);
		SyncLegacyInventoryMirror();
		Toast(FString::Printf(TEXT("往陶罐存净水 x%d（罐内 %d/%d 份）"),
			Deposited, Pot->GetStoredWaterUnits(),
			Pot->WaterCapacityUnits), true);
		return;
	}
	// 空罐：先腌（生料腐败快）后存水
	int32 MeatPortions = 0, FishPortions = 0, SaltCost = 0;
	const bool bCanCure = Pot->PlanCuringBatch(
		InventoryComp->CountItem(Pot->RawMeatItemId),
		InventoryComp->CountItem(Pot->RawFishItemId),
		InventoryComp->CountItem(Pot->SaltItemId),
		MeatPortions, FishPortions, SaltCost);
	if (bCanCure && (MeatPortions + FishPortions) > 0)
	{
		TArray<FLDItemAmount> Costs;
		if (MeatPortions > 0) Costs.Add(FLDItemAmount(Pot->RawMeatItemId, MeatPortions));
		if (FishPortions > 0) Costs.Add(FLDItemAmount(Pot->RawFishItemId, FishPortions));
		if (SaltCost > 0) Costs.Add(FLDItemAmount(Pot->SaltItemId, SaltCost));
		if (!InventoryComp->ConsumeItems(Costs))
		{
			Toast(TEXT("材料不足，陶罐腌制没开（生肉/生鱼+盐）"), false);
			return;
		}
		if (!Pot->StartCuring(MeatPortions, FishPortions, this))
		{
			for (const FLDItemAmount& Cost : Costs)
			{
				InventoryComp->AddItem(Cost.ItemId, Cost.Count);
			}
			SyncLegacyInventoryMirror();
			Toast(Pot->GetStatusText().ToString(), false);
			return;
		}
		SyncLegacyInventoryMirror();
		Toast(FString::Printf(
			TEXT("陶罐开腌 %d 份（生肉 %d+生鱼 %d，耗盐 %d，约 %d 分钟出肉干/鱼干）"),
			MeatPortions + FishPortions, MeatPortions, FishPortions,
			SaltCost, FMath::RoundToInt(Pot->CureSeconds / 60.f)), true);
		return;
	}
	const int32 CarriedWater = InventoryComp->CountItem(Pot->CleanWaterItemId);
	if (CarriedWater > 0)
	{
		const int32 Deposited = Pot->TryDepositCleanWater(
			FMath::Min(CarriedWater, Pot->GetFreeWaterCapacity()), this);
		if (Deposited > 0)
		{
			InventoryComp->RemoveItem(Pot->CleanWaterItemId, Deposited);
			SyncLegacyInventoryMirror();
			Toast(FString::Printf(TEXT("往陶罐存净水 x%d（罐内 %d/%d 份）"),
				Deposited, Pot->GetStoredWaterUnits(),
				Pot->WaterCapacityUnits), true);
			return;
		}
	}
	Toast(TEXT("陶罐空着：带生肉/生鱼+盐来腌制，或带净水来储水（8 份）"), false);
}

void ALDPlayerCharacter::HandleSilkwormRackInteractRequested(ALDSilkwormRack* Rack, AActor* /*Interactor*/)
{
	if (!Rack || !InventoryComp) return;
	auto Toast = [this](const FString& Message, bool bSuccess)
	{
		ShowMotorcycleActionFeedback(Message, bSuccess);
	};
	// 单键优先级（Docs/SilkwormRack.md §3.3）：破损修理 >
	// 取丝（满包不吞）> 投饲料（先扣后投失败全退）
	if (Rack->IsBroken())
	{
		const bool bRepaired = Building
			&& Building->RepairActorPiece(Rack, FName(TEXT("SilkwormRack")));
		if (bRepaired) Rack->RefreshPauseState();
		Toast(bRepaired
			? TEXT("蚕架已修理，结茧恢复")
			: TEXT("材料不足，蚕架未修理（破损暂停结茧）"), bRepaired);
		return;
	}
	if (Rack->GetStoredSilkCount() > 0)
	{
		const int32 Capacity = InventoryComp->CapacityFor(Rack->SilkItemId);
		const int32 Taken = Rack->TryTakeSilk(Capacity, this);
		if (Taken <= 0)
		{
			Toast(TEXT("背包已满，蚕丝先留在蚕架仓里"), false);
			return;
		}
		const int32 Leftover = InventoryComp->AddItem(Rack->SilkItemId, Taken);
		if (Leftover > 0) Rack->AddReadySilk(Leftover); // 入包剩余退回仓
		SyncLegacyInventoryMirror();
		Toast(FString::Printf(TEXT("取出蚕丝 x%d（%s）"),
			Taken - Leftover, *Rack->GetStatusText().ToString()), true);
		return;
	}
	if (Rack->GetFreeLayers() <= 0)
	{
		Toast(Rack->GetStatusText().ToString(), true);
		return;
	}
	// 投料优先级（Docs/MulberryLeaf.md）：桑叶优先（每层
	// 2 片、结茧快 20%），桑叶不足退回纤维（每层 4 份）；
	// 两种都不够不扣料、Toast 写清两种用量与桑叶来源
	const int32 MulberryCost = Rack->GetFeedCostPerLayer(
		ELDSilkwormFeedKind::MulberryLeaf);
	const int32 FiberCost = Rack->GetFeedCostPerLayer(
		ELDSilkwormFeedKind::Fiber);
	ELDSilkwormFeedKind Kind;
	if (InventoryComp->CountItem(Rack->MulberryFeedItemId) >= MulberryCost)
	{
		Kind = ELDSilkwormFeedKind::MulberryLeaf;
	}
	else if (InventoryComp->CountItem(Rack->FeedItemId) >= FiberCost)
	{
		Kind = ELDSilkwormFeedKind::Fiber;
	}
	else
	{
		Toast(FString::Printf(
			TEXT("投饲料需要桑叶 x%d 或纤维 x%d（采草药/纤维有机会附带桑叶，桑叶喂蚕结茧更快）"),
			MulberryCost, FiberCost), false);
		return;
	}
	const FName FeedId = Rack->GetFeedItemId(Kind);
	const int32 Cost = Rack->GetFeedCostPerLayer(Kind);
	if (!InventoryComp->RemoveItem(FeedId, Cost)) return;
	if (!Rack->TryLoadFeedKind(this, Kind))
	{
		InventoryComp->AddItem(FeedId, Cost); // 失败全额退回同种饲料，不吞料
		SyncLegacyInventoryMirror();
		Toast(Rack->GetStatusText().ToString(), false);
		return;
	}
	SyncLegacyInventoryMirror();
	if (Kind == ELDSilkwormFeedKind::MulberryLeaf)
	{
		Toast(FString::Printf(TEXT("已投桑叶上层（耗桑叶 x%d，结茧快 %d%%，%s）"),
			Cost,
			FMath::RoundToInt((1.f - FMath::Clamp(
				Rack->MulberryCycleMultiplier, 0.1f, 1.f)) * 100.f),
			*Rack->GetStatusText().ToString()), true);
	}
	else
	{
		Toast(FString::Printf(TEXT("已投纤维上层（耗纤维 x%d，%s）"),
			Cost, *Rack->GetStatusText().ToString()), true);
	}
}


void ALDPlayerCharacter::HandleDyeVatInteractRequested(ALDDyeVat* DyeVat, AActor* /*Interactor*/)
{
	if (!DyeVat || !InventoryComp) return;
	auto Toast = [this](const FString& Message, bool bSuccess)
	{
		ShowMotorcycleActionFeedback(Message, bSuccess);
	};
	// 单键优先级（Docs/DyeVat.md 集成清单）：破损修理 > 取货
	// （两样成品，满包不吞、剩余退回成品仓）> 投料（布料批
	// 优先、无布料走丝绸批）> 状态 Toast
	if (DyeVat->IsBroken())
	{
		const bool bRepaired = Building
			&& Building->RepairActorPiece(DyeVat, FName(TEXT("DyeVat")));
		if (bRepaired) DyeVat->RefreshPauseState();
		Toast(bRepaired
			? TEXT("染坊已修理，染色恢复")
			: TEXT("材料不足，染坊未修理（破损暂停染色）"), bRepaired);
		return;
	}
	if (DyeVat->GetTotalReadyCount() > 0)
	{
		int32 TakenCloth = 0;
		int32 TakenSilk = 0;
		// 迷彩布、染色丝绸各查容量后取，入包剩余退回成品仓
		const int32 CapCloth = InventoryComp->CapacityFor(DyeVat->DyedClothItemId);
		const int32 GotCloth = DyeVat->TakeReady(ELDDyeKind::Cloth, CapCloth, this);
		if (GotCloth > 0)
		{
			const int32 Leftover = InventoryComp->AddItem(DyeVat->DyedClothItemId, GotCloth);
			if (Leftover > 0) DyeVat->AddReady(ELDDyeKind::Cloth, Leftover);
			TakenCloth = GotCloth - Leftover;
		}
		const int32 CapSilk = InventoryComp->CapacityFor(DyeVat->DyedSilkItemId);
		const int32 GotSilk = DyeVat->TakeReady(ELDDyeKind::Silk, CapSilk, this);
		if (GotSilk > 0)
		{
			const int32 Leftover = InventoryComp->AddItem(DyeVat->DyedSilkItemId, GotSilk);
			if (Leftover > 0) DyeVat->AddReady(ELDDyeKind::Silk, Leftover);
			TakenSilk = GotSilk - Leftover;
		}
		if (TakenCloth <= 0 && TakenSilk <= 0)
		{
			Toast(TEXT("背包已满，成品先留在染坊成品仓里"), false);
			return;
		}
		SyncLegacyInventoryMirror();
		Toast(FString::Printf(TEXT("取出迷彩布 x%d、染色丝绸 x%d（%s）"),
			TakenCloth, TakenSilk, *DyeVat->GetStatusText().ToString()), true);
		return;
	}
	// 投料种类：布料够一批优先布料批，无布料但丝绸够走丝绸批；
	// 规格查 GetBatchRecipe 单一数据源。先 CanLoadBatch 预检
	// （满仓/排队满不扣料），再原子扣主料+草药，LoadBatch
	// 失败全额退回。
	FName InputId, OutputId;
	int32 InputCount = 0, HerbCount = 0, OutputCount = 0;
	ELDDyeKind Kind = ELDDyeKind::None;
	if (DyeVat->GetBatchRecipe(ELDDyeKind::Cloth, InputId, InputCount,
			HerbCount, OutputId, OutputCount)
		&& InventoryComp->CountItem(InputId) >= InputCount
		&& InventoryComp->CountItem(DyeVat->HerbItemId) >= HerbCount)
	{
		Kind = ELDDyeKind::Cloth;
	}
	else if (DyeVat->GetBatchRecipe(ELDDyeKind::Silk, InputId, InputCount,
			HerbCount, OutputId, OutputCount)
		&& InventoryComp->CountItem(InputId) >= InputCount
		&& InventoryComp->CountItem(DyeVat->HerbItemId) >= HerbCount)
	{
		Kind = ELDDyeKind::Silk;
	}
	if (Kind == ELDDyeKind::None)
	{
		// 材料不足：若缸/仓本身也投不了先报其原因，否则报用量
		FString Reason;
		if (!DyeVat->CanLoadBatch(ELDDyeKind::Cloth, Reason) && !Reason.IsEmpty())
		{
			Toast(Reason, false);
			return;
		}
		Toast(FString::Printf(
			TEXT("投料需要布料 x%d + 草药 x%d（染迷彩布），或丝绸 x%d + 草药 x%d（染染色丝绸）"),
			FMath::Max(DyeVat->ClothPerBatch, 1), FMath::Max(DyeVat->HerbPerClothBatch, 1),
			FMath::Max(DyeVat->SilkPerBatch, 1), FMath::Max(DyeVat->HerbPerSilkBatch, 1)), false);
		return;
	}
	FString Reason;
	if (!DyeVat->CanLoadBatch(Kind, Reason))
	{
		Toast(Reason.IsEmpty() ? DyeVat->GetStatusText().ToString() : Reason, false);
		return;
	}
	const TArray<FLDItemAmount> Costs = {
		FLDItemAmount(InputId, InputCount),
		FLDItemAmount(DyeVat->HerbItemId, HerbCount),
	};
	if (!InventoryComp->ConsumeItems(Costs))
	{
		return; // 计数与扣除之间背包被改：不扣不投
	}
	if (!DyeVat->LoadBatch(Kind, this))
	{
		InventoryComp->AddItem(InputId, InputCount);
		InventoryComp->AddItem(DyeVat->HerbItemId, HerbCount);
		SyncLegacyInventoryMirror();
		Toast(DyeVat->GetStatusText().ToString(), false);
		return;
	}
	SyncLegacyInventoryMirror();
	Toast(FString::Printf(TEXT("已投料染色（%s，%s）"),
		Kind == ELDDyeKind::Cloth ? TEXT("布料批出迷彩布") : TEXT("丝绸批出染色丝绸"),
		*DyeVat->GetStatusText().ToString()), true);
}

void ALDPlayerCharacter::HandleStillInteractRequested(ALDStill* Still, AActor* /*Interactor*/)
{
	if (!Still || !InventoryComp) return;
	auto Toast = [this](const FString& Message, bool bSuccess)
	{
		ShowMotorcycleActionFeedback(Message, bSuccess);
	};
	// 单键优先级（Docs/Still.md）：破损修理 > 取酒（满包
	// 不吞、剩余退回成品仓）> 投料（发酵酿+木炭原子扣、
	// 失败全退）> 状态 Toast
	if (Still->IsBroken())
	{
		const bool bRepaired = Building
			&& Building->RepairActorPiece(Still, FName(TEXT("Still")));
		if (bRepaired) Still->RefreshPauseState();
		Toast(bRepaired
			? TEXT("蒸馏器已修理，蒸馏恢复")
			: TEXT("材料不足，蒸馏器未修理（破损暂停蒸馏）"), bRepaired);
		return;
	}
	if (Still->GetReadyCount() > 0)
	{
		const int32 Capacity = InventoryComp->CapacityFor(Still->SpiritsItemId);
		const int32 Got = Still->TakeReady(Capacity, this);
		int32 Taken = 0;
		if (Got > 0)
		{
			const int32 Leftover = InventoryComp->AddItem(Still->SpiritsItemId, Got);
			if (Leftover > 0) Still->AddReady(Leftover);
			Taken = Got - Leftover;
		}
		if (Taken <= 0)
		{
			Toast(TEXT("背包已满，烈酒先留在蒸馏器成品仓里"), false);
			return;
		}
		SyncLegacyInventoryMirror();
		Toast(FString::Printf(TEXT("取出烈酒 x%d（%s）"),
			Taken, *Still->GetStatusText().ToString()), true);
		return;
	}
	// 投料：先 CanLoadBatch 预检（满仓/排队满不扣料），再
	// 原子扣发酵酿+木炭，LoadBatch 失败全额退回。
	FString Reason;
	if (!Still->CanLoadBatch(Reason))
	{
		Toast(Reason.IsEmpty() ? Still->GetStatusText().ToString() : Reason, false);
		return;
	}
	const int32 BrewCost = FMath::Max(Still->BrewPerBatch, 1);
	const int32 CharcoalCost = FMath::Max(Still->CharcoalPerBatch, 1);
	if (InventoryComp->CountItem(Still->BrewItemId) < BrewCost
		|| InventoryComp->CountItem(Still->CharcoalItemId) < CharcoalCost)
	{
		Toast(FString::Printf(
			TEXT("投料需要发酵酿 x%d + 木炭 x%d（蒸烈酒）"),
			BrewCost, CharcoalCost), false);
		return;
	}
	const TArray<FLDItemAmount> Costs = {
		FLDItemAmount(Still->BrewItemId, BrewCost),
		FLDItemAmount(Still->CharcoalItemId, CharcoalCost),
	};
	if (!InventoryComp->ConsumeItems(Costs))
	{
		return; // 计数与扣除之间背包被改：不扣不投
	}
	if (!Still->LoadBatch(this))
	{
		InventoryComp->AddItem(Still->BrewItemId, BrewCost);
		InventoryComp->AddItem(Still->CharcoalItemId, CharcoalCost);
		SyncLegacyInventoryMirror();
		Toast(Still->GetStatusText().ToString(), false);
		return;
	}
	SyncLegacyInventoryMirror();
	Toast(FString::Printf(TEXT("已投料蒸馏（%s）"),
		*Still->GetStatusText().ToString()), true);
}

void ALDPlayerCharacter::HandleScarecrowRepairRequested(ALDScarecrow* Scarecrow, AActor* /*Interactor*/)
{
	if (!Scarecrow || !InventoryComp) return;
	auto Toast = [this](const FText& Message)
	{
		if (APlayerController* PC = Cast<APlayerController>(GetController()))
		{
			if (ALDHUD* HUD = Cast<ALDHUD>(PC->GetHUD()))
			{
				if (HUD->TouchHUD)
				{
					HUD->TouchHUD->ShowToast(Message);
					return;
				}
			}
		}
		UE_LOG(LogTemp, Log, TEXT("[LastDawn][Scarecrow] %s"), *Message.ToString());
	};
	// 破损修理：按本类 RepairCosts（纤维 4+布料 1）原子
	// 扣料，成功后 RepairToFull 并把耐久镜像回建造记录
	// （预置座无记录，MirrorActorHealth 返回 false 忽略）；
	// 材料不足不扣不修、Toast 说明（Normal 不弹窗）。
	// 不走 RepairActorPiece 的建造造价公式，避免与
	// RepairCosts 双口径/双扣料。
	if (!InventoryComp->ConsumeItems(ALDScarecrow::RepairCosts()))
	{
		Toast(FText::FromString(TEXT("材料不足，稻草人未修理（需要纤维 x4 + 布料 x1）")));
		return;
	}
	Scarecrow->RepairToFull();
	if (Building)
	{
		Building->MirrorActorHealth(Scarecrow);
	}
	SyncLegacyInventoryMirror();
	Toast(FText::FromString(TEXT("稻草人已修好，重新引怪")));
}

void ALDPlayerCharacter::HandleCompostInteractRequested(ALDCompostBin* Bin, AActor* /*Interactor*/)
{
	if (!Bin || !InventoryComp) return;
	// 反馈走 HUD 既有单槽 Toast（Normal 不弹窗，同晾晒架
	// 通道）；HUD 未就绪时落日志，不静默吞掉反馈
	auto Toast = [this](const FText& Message)
	{
		if (APlayerController* PC = Cast<APlayerController>(GetController()))
		{
			if (ALDHUD* HUD = Cast<ALDHUD>(PC->GetHUD()))
			{
				if (HUD->TouchHUD)
				{
					HUD->TouchHUD->ShowToast(Message);
					return;
				}
			}
		}
		UE_LOG(LogTemp, Log, TEXT("[LastDawn][CompostBin] %s"), *Message.ToString());
	};
	// 分因分发与堆肥箱 GetInteractPrompt 同一判定（取肥 >
	// 投料 > 料仓满），文案与实际动作不漂移
	switch (Bin->GetSuggestedInteractAction())
	{
	case ELDCompostInteractAction::TakeFertilizer:
	{
		// 先查容量再取肥：满包/超重时容量为 0，TryTakeFertilizer
		// 取 0 份、有机肥留在箱里不吞；容量够多少取多少
		const int32 Capacity = InventoryComp->CapacityFor(Bin->FertilizerItemId);
		const int32 Taken = Bin->TryTakeFertilizer(Capacity, this);
		if (Taken <= 0)
		{
			Toast(FText::FromString(TEXT("背包已满，有机肥先留在堆肥箱里")));
			return;
		}
		const int32 Leftover = InventoryComp->AddItem(Bin->FertilizerItemId, Taken);
		if (Leftover > 0)
		{
			// 容量预检与入包之间背包被改的极端情况：装不下的退回成肥仓
			Bin->AddReadyFertilizer(Leftover);
		}
		SyncLegacyInventoryMirror();
		Toast(FText::Format(
			FText::FromString(TEXT("取出有机肥 x{0}（走近生长中的作物按交互键施肥）")),
			FText::AsNumber(Taken - Leftover)));
		return;
	}
	case ELDCompostInteractAction::BinFull:
		Toast(FText::Format(
			FText::FromString(TEXT("堆肥箱料仓已满（{0} 点），等堆肥完成（当前轮 {1}%）")),
			FText::AsNumber(Bin->GetCompostPoints()),
			FText::AsNumber(FMath::RoundToInt(Bin->GetCompostProgress01() * 100.f))));
		return;
	case ELDCompostInteractAction::LoadOrganic:
	default:
		break;
	}
	// 投料一件：按腐败速率从快到慢选第一件「背包有且点数
	// 装得下料仓空位」的有机物（生鱼 > 生肉 > 鸡蛋 > 烤食
	// > 烤鱼 > 食料 > 兽骨 > 纤维，腐败食物的出口正是本
	// 设施；装不下跳选下一件，不因一件太大卡死投料）。
	// 注：背包 RemoveItem 不按新鲜度选格，扣的未必是腐败
	// 档那件（腐败档优先扣除待背包侧补入口，见
	// Docs/CompostBin.md §5.8，不假装已先吃烂的）。
	static const FName InputPriority[] = {
		TEXT("RawFish"), TEXT("RawMeat"), TEXT("Egg"),
		TEXT("CookedFood"), TEXT("CookedFish"), TEXT("Food"),
		TEXT("Bone"), TEXT("Fiber")
	};
	const int32 FreePoints = Bin->GetFreePoints();
	bool bHasAnyOrganic = false;
	FName InputId = NAME_None;
	for (const FName CandidateId : InputPriority)
	{
		if (InventoryComp->CountItem(CandidateId) <= 0) continue;
		bHasAnyOrganic = true;
		const int32 Points = Bin->GetCompostPointsFor(CandidateId);
		if (Points > 0 && Points <= FreePoints)
		{
			InputId = CandidateId;
			break;
		}
	}
	if (InputId.IsNone())
	{
		Toast(FText::FromString(bHasAnyOrganic
			? TEXT("背包里的有机物点数装不下料仓空位，等堆肥消耗一些再投")
			: TEXT("投料需要有机物（生肉/生鱼/食料/兽骨/纤维等，腐败食物也能堆肥）")));
		return;
	}
	// 同种类先扣最快腐败的那批（ConsumeOldestFirst 按格新鲜度升序扣，
	// 非易腐退化为原后排优先）；无腐败组件时回退普通扣除。
	const bool bConsumed = FoodSpoilage
		? FoodSpoilage->ConsumeOldestFirst(InputId, 1)
		: InventoryComp->RemoveItem(InputId, 1);
	if (!bConsumed)
	{
		return; // 计数与扣除之间背包被改：不扣不投，状态不变
	}
	if (!Bin->TryLoadItem(InputId, this))
	{
		InventoryComp->AddItem(InputId, 1); // 退回有机物，不吞料
		return;
	}
	SyncLegacyInventoryMirror();
	const int32 PointsToNext = Bin->GetPointsToNextCycle();
	Toast(FText::Format(
		FText::FromString(PointsToNext > 0
			? TEXT("已投料（料仓 {0} 点，还差 {1} 点开始堆肥）")
			: TEXT("已投料（料仓 {0} 点，堆肥中，约 {1} 分钟出一份有机肥）")),
		FText::AsNumber(Bin->GetCompostPoints()),
		FText::AsNumber(PointsToNext > 0 ? PointsToNext
			: FMath::RoundToInt(Bin->CompostSecondsPerFertilizer / 60.f))));
}

void ALDPlayerCharacter::InteractIrrigation(ALDIrrigation* Irrigation)
{
	if (!Irrigation) return;
	// 灌溉塔 Interact 内部分发破损修理请求（建造组件绑修
	// 理委托并 Toast 结果、反馈文案留空防双 Toast）/开关
	// 滴灌（反馈文案在此转 Toast）；返回 false（超距/破损
	// 无修理监听）时反馈文案或状态提示走
	// PlayUIError+Toast，不静默（同温室分支口径）。修理委
	// 托由建造组件绑定（预置座 BeginPlay 扫描、自建座生
	// 成时绑），此处不重复绑。
	const bool bHandled = Irrigation->Interact(this);
	const FText Feedback = Irrigation->GetLastInteractFeedback();
	if (!Feedback.IsEmpty())
	{
		ShowMotorcycleActionFeedback(Feedback.ToString(), bHandled);
	}
	else if (!bHandled)
	{
		ShowMotorcycleActionFeedback(
			Irrigation->GetInteractPrompt().ToString(), false);
	}
}

void ALDPlayerCharacter::BindBeehiveDelegates(ALDBeehive* Hive)
{
	if (!Hive) return;
	// AddUnique 防 BeginPlay 扫描/建造生成/Interact 补绑三路重复绑
	Hive->OnBeehiveHarvestRequested.AddUniqueDynamic(this,
		&ALDPlayerCharacter::HandleBeehiveHarvestRequested);
	Hive->OnColonyArrived.AddUniqueDynamic(this,
		&ALDPlayerCharacter::HandleBeeColonyArrived);
	Hive->OnBeeStung.AddUniqueDynamic(this,
		&ALDPlayerCharacter::HandleBeeStung);
}

void ALDPlayerCharacter::HandleBeehiveHarvestRequested(ALDBeehive* Hive, AActor* /*Interactor*/)
{
	if (!Hive || !InventoryComp) return;
	// 反馈走 HUD 既有单槽 Toast（Normal 不弹窗，同堆肥箱
	// 通道）；HUD 未就绪时落日志，不静默吞掉反馈
	auto Toast = [this](const FText& Message)
	{
		if (APlayerController* PC = Cast<APlayerController>(GetController()))
		{
			if (ALDHUD* HUD = Cast<ALDHUD>(PC->GetHUD()))
			{
				if (HUD->TouchHUD)
				{
					HUD->TouchHUD->ShowToast(Message);
					return;
				}
			}
		}
		UE_LOG(LogTemp, Log, TEXT("[LastDawn][Beehive] %s"), *Message.ToString());
	};
	// 按背包容量回调 TryHarvest：满包/超重时可装皆 0，取
	// 0 件、存货留箱不吞、也不触发被蛰（蜂箱侧保证）；容
	// 量够多少取多少，剩余留箱。蜂蜜先算、蜂蜡后算（容量
	// 按蜂蜜入包前的背包状态预估，两者同批入包 GrantItems
	// 溢出进 PendingOverflow 暂存不丢失，同围栏收获口径）。
	const int32 HoneyCapacity = FMath::Min(
		InventoryComp->CapacityFor(Hive->HoneyItemId),
		Hive->GetStoredHoneyCount());
	const int32 BeeswaxCapacity = FMath::Min(
		InventoryComp->CapacityFor(Hive->BeeswaxItemId),
		Hive->GetStoredBeeswaxCount());
	FLDBeehiveHarvestResult Result;
	if (!Hive->TryHarvest(this, HoneyCapacity, BeeswaxCapacity, Result))
	{
		Toast(FText::FromString(TEXT("背包已满，蜂蜜和蜂蜡先留在蜂箱里")));
		return;
	}
	TArray<FLDItemAmount> Grants;
	if (Result.HoneyCount > 0)
	{
		Grants.Add(FLDItemAmount(Result.HoneyItemId, Result.HoneyCount));
	}
	if (Result.BeeswaxCount > 0)
	{
		Grants.Add(FLDItemAmount(Result.BeeswaxItemId, Result.BeeswaxCount));
	}
	InventoryComp->GrantItems(Grants); // 满包进溢出暂存，不吞收获
	SyncLegacyInventoryMirror();
	FString Summary;
	if (Result.HoneyCount > 0)
	{
		Summary += FString::Printf(TEXT("蜂蜜 x%d"), Result.HoneyCount);
	}
	if (Result.BeeswaxCount > 0)
	{
		if (!Summary.IsEmpty()) Summary += TEXT("、");
		Summary += FString::Printf(TEXT("蜂蜡 x%d"), Result.BeeswaxCount);
	}
	// 被蛰时 OnBeeStung 已在 TryHarvest 内先 Toast 一次，
	// 单槽后到覆盖先到：此处摘要合并被蛰信息一起报，最
	// 终可见文案两件事都在（存货已入包）
	if (Result.bStung)
	{
		Summary += FString::Printf(TEXT("，被蜜蜂蛰了（-%d 血）"),
			FMath::RoundToInt(Result.StingDamage));
	}
	Toast(FText::FromString(FString::Printf(TEXT("收获%s"), *Summary)));
}

void ALDPlayerCharacter::HandleBeeColonyArrived(ALDBeehive* /*Hive*/, bool bAutoAttracted)
{
	// 野蜂群安家/人工引入转既有单槽 Toast Normal，不弹窗
	ShowMotorcycleActionFeedback(bAutoAttracted
		? TEXT("野蜂群在蜂箱安家了")
		: TEXT("蜂群已引入蜂箱"), true);
}

void ALDPlayerCharacter::HandleBeeStung(ALDBeehive* /*Hive*/, AActor* Victim, float Damage)
{
	if (Victim != this) return;
	// 被蛰提示转既有单槽 Toast Normal，不弹窗（扣血已在
	// 蜂箱侧结算，这里只提示）
	ShowMotorcycleActionFeedback(FString::Printf(
		TEXT("被蜜蜂蛰了（-%d 血，戴密封头盔可免疫）"),
		FMath::RoundToInt(Damage)), false);
}

void ALDPlayerCharacter::BindCandleStandDelegates(ALDCandleStand* Stand)
{
	if (!Stand) return;
	// AddUnique 防 BeginPlay 扫描/建造生成/Interact 补绑三路重复绑
	Stand->OnCandleInteractRequested.AddUniqueDynamic(this,
		&ALDPlayerCharacter::HandleCandleInteractRequested);
	Stand->OnCandleLitChanged.AddUniqueDynamic(this,
		&ALDPlayerCharacter::HandleCandleLitChanged);
}

void ALDPlayerCharacter::HandleCandleLitChanged(ALDCandleStand* /*Stand*/,
	bool /*bLit*/, ELDCandleExtinguishReason /*Reason*/)
{
	// 点燃/熄灭即时刷新光源吸引暴露（不等 1Hz 评估拍，
	// Docs/CandleStand.md §5.5）；Toast 由交互分发/暴露上升
	// 沿负责，这里不重复弹
	if (LightAttraction) LightAttraction->RefreshExposure();
}

void ALDPlayerCharacter::HandleCandleInteractRequested(ALDCandleStand* Stand,
	AActor* /*Interactor*/)
{
	if (!Stand || !InventoryComp) return;
	// 反馈走 HUD 既有单槽 Toast（Normal 不弹窗，同蜂箱通道）
	auto Toast = [this](const FText& Message)
	{
		if (APlayerController* PC = Cast<APlayerController>(GetController()))
		{
			if (ALDHUD* HUD = Cast<ALDHUD>(PC->GetHUD()))
			{
				if (HUD->TouchHUD)
				{
					HUD->TouchHUD->ShowToast(Message);
					return;
				}
			}
		}
		UE_LOG(LogTemp, Log, TEXT("[LastDawn][CandleStand] %s"), *Message.ToString());
	};
	// 单键优先级：破损修理 > 点燃未满开加料面板 > 点燃满仓
	// 熄灭/未点燃有料点燃 > 空仓开加料面板选蜡/油
	if (Stand->IsBroken())
	{
		const bool bRepaired = Building
			&& Building->RepairActorPiece(Stand, FName(TEXT("CandleStand")));
		if (bRepaired) Stand->RefreshBrokenState();
		Toast(FText::FromString(bRepaired
			? TEXT("烛台已修理，可以点燃了")
			: TEXT("材料不足，烛台未修理（破损不能点燃）")));
		return;
	}
	if (Stand->IsLit() && Stand->GetFreeFuelCapacity() > 0)
	{
		// 点燃未满：开加料面板中途补料（熄灭走面板钮）
		OpenCandleFuelPanel(Stand);
		return;
	}
	if (Stand->IsLit() || Stand->GetTotalFuelCount() > 0)
	{
		// 点燃满仓直接熄灭 / 未点燃有料直接点燃（不变）
		FString Reason;
		Stand->ToggleLit(Reason);
		Toast(FText::FromString(Reason.IsEmpty()
			? Stand->GetStatusText() : Reason));
		return;
	}
	// 空仓：开加料面板明选加蜡/加油（替代旧自动先蜡后油）
	OpenCandleFuelPanel(Stand);
	return;
}
void ALDPlayerCharacter::OpenCandleFuelPanel(ALDCandleStand* Stand)
{
	if (!Stand || !InventoryComp) return;
	if (!CandleFuelWidget)
	{
		if (APlayerController* PC = Cast<APlayerController>(GetController()))
		{
			CandleFuelWidget = CreateWidget<ULDCandleFuelWidget>(PC);
			if (CandleFuelWidget)
			{
				CandleFuelWidget->AddToViewport(25);
				CandleFuelWidget->OnAddFuelRequested.AddUniqueDynamic(
					this, &ALDPlayerCharacter::HandleCandleAddFuelRequested);
				CandleFuelWidget->OnRetrieveFuelRequested.AddUniqueDynamic(
					this, &ALDPlayerCharacter::HandleCandleRetrieveFuelRequested);
				CandleFuelWidget->OnToggleLitRequested.AddUniqueDynamic(
					this, &ALDPlayerCharacter::HandleCandleToggleLitRequested);
				CandleFuelWidget->OnClosed.AddUniqueDynamic(
					this, &ALDPlayerCharacter::HandleCandleFuelPanelClosed);
			}
		}
	}
	if (!CandleFuelWidget)
	{
		ShowMotorcycleActionFeedback(Stand->GetStatusText().ToString(), false);
		return;
	}
	CandlePanelStand = Stand;
	CandleFuelWidget->ShowPanel(Stand->GetFuelSnapshot(),
		InventoryComp->CountItem(Stand->FuelItemId),
		InventoryComp->CountItem(Stand->OilFuelItemId));
}

void ALDPlayerCharacter::RefreshCandleFuelPanel()
{
	ALDCandleStand* Stand = CandlePanelStand.Get();
	if (!Stand || !CandleFuelWidget || !InventoryComp) return;
	CandleFuelWidget->Refresh(Stand->GetFuelSnapshot(),
		InventoryComp->CountItem(Stand->FuelItemId),
		InventoryComp->CountItem(Stand->OilFuelItemId));
}

void ALDPlayerCharacter::HandleCandleAddFuelRequested(ELDCandleFuelType FuelType)
{
	ALDCandleStand* Stand = CandlePanelStand.Get();
	if (!Stand || !InventoryComp || !CandleFuelWidget) return;
	auto Feedback = [this](const FString& Message, bool bSuccess)
	{
		ShowMotorcycleActionFeedback(Message, bSuccess);
		if (CandleFuelWidget)
		{
			CandleFuelWidget->SetFeedbackText(FText::FromString(Message));
		}
	};
	if (FVector::Dist(GetActorLocation(), Stand->GetActorLocation())
		> Stand->InteractRange + 150.f)
	{
		CandleFuelWidget->HidePanel();
		CandlePanelStand.Reset();
		ShowMotorcycleActionFeedback(TEXT("离烛台太远了，靠近些再加料"), false);
		return;
	}
	const bool bWax = FuelType == ELDCandleFuelType::Beeswax;
	const FName ItemId = bWax ? Stand->FuelItemId : Stand->OilFuelItemId;
	if (InventoryComp->CountItem(ItemId) <= 0)
	{
		RefreshCandleFuelPanel();
		Feedback(bWax
			? TEXT("背包里没有蜂蜡，去蜂箱收获蜂蜡再来加")
			: TEXT("背包里没有食用油，去榨油坊榨油再来加"), false);
		return;
	}
	const int32 Added = bWax ? Stand->AddFuel(1) : Stand->AddOilFuel(1);
	if (Added <= 0)
	{
		RefreshCandleFuelPanel();
		Feedback(TEXT("烛台燃料仓已满，先烧掉或取回整份再加"), false);
		return;
	}
	InventoryComp->RemoveItem(ItemId, Added);
	SyncLegacyInventoryMirror();
	RefreshCandleFuelPanel();
	Feedback(FString::Printf(TEXT("已往烛台加%s x%d（燃料仓共 %d/%d 份）"),
		bWax ? TEXT("蜂蜡") : TEXT("食用油"), Added,
		Stand->GetTotalFuelCount(), Stand->FuelCapacityBlocks), true);
}

void ALDPlayerCharacter::HandleCandleRetrieveFuelRequested(ELDCandleFuelType FuelType)
{
	ALDCandleStand* Stand = CandlePanelStand.Get();
	if (!Stand || !InventoryComp || !CandleFuelWidget) return;
	auto Feedback = [this](const FString& Message, bool bSuccess)
	{
		ShowMotorcycleActionFeedback(Message, bSuccess);
		if (CandleFuelWidget)
		{
			CandleFuelWidget->SetFeedbackText(FText::FromString(Message));
		}
	};
	if (FVector::Dist(GetActorLocation(), Stand->GetActorLocation())
		> Stand->InteractRange + 150.f)
	{
		CandleFuelWidget->HidePanel();
		CandlePanelStand.Reset();
		ShowMotorcycleActionFeedback(TEXT("离烛台太远了，靠近些再取料"), false);
		return;
	}
	const bool bWax = FuelType == ELDCandleFuelType::Beeswax;
	const FName ItemId = bWax ? Stand->FuelItemId : Stand->OilFuelItemId;
	// 背包满不取、不扣仓（格数+负重双限，CapacityFor 已取小）
	if (InventoryComp->CapacityFor(ItemId) < 1)
	{
		RefreshCandleFuelPanel();
		Feedback(TEXT("背包已满，先腾出空位再取回燃料"), false);
		return;
	}
	const int32 Retrieved = Stand->RetrieveFuel(FuelType, 1);
	if (Retrieved <= 0)
	{
		RefreshCandleFuelPanel();
		Feedback(TEXT("没有整份燃料可取回（燃烧中或已烧过一部分的当前份取不回）"), false);
		return;
	}
	// AddItem 返回未能入包的剩余数；竞态剩余退回仓内不吞
	const int32 Leftover = InventoryComp->AddItem(ItemId, Retrieved);
	if (Leftover > 0)
	{
		if (bWax) Stand->AddFuel(Leftover); else Stand->AddOilFuel(Leftover);
	}
	SyncLegacyInventoryMirror();
	RefreshCandleFuelPanel();
	Feedback(FString::Printf(TEXT("已取回%s x%d（燃料仓还剩 %d/%d 份）"),
		bWax ? TEXT("蜂蜡") : TEXT("食用油"), Retrieved - Leftover,
		Stand->GetTotalFuelCount(), Stand->FuelCapacityBlocks), true);
}

void ALDPlayerCharacter::HandleCandleToggleLitRequested()
{
	ALDCandleStand* Stand = CandlePanelStand.Get();
	if (!Stand || !CandleFuelWidget) return;
	FString Reason;
	Stand->ToggleLit(Reason);
	RefreshCandleFuelPanel();
	const FString Message = Reason.IsEmpty()
		? Stand->GetStatusText().ToString() : Reason;
	ShowMotorcycleActionFeedback(Message, true);
	CandleFuelWidget->SetFeedbackText(FText::FromString(Message));
}

void ALDPlayerCharacter::HandleCandleFuelPanelClosed()
{
	CandlePanelStand.Reset();
}

void ALDPlayerCharacter::BindTanningRackDelegates(ALDTanningRack* Rack)
{
	if (!Rack) return;
	// AddUnique 防 BeginPlay 扫描/建造生成/Interact 补绑三路重复绑
	Rack->OnTanningInteractRequested.AddUniqueDynamic(this,
		&ALDPlayerCharacter::HandleTanningInteractRequested);
}

void ALDPlayerCharacter::HandleTanningInteractRequested(ALDTanningRack* Rack,
	AActor* /*Interactor*/)
{
	if (!Rack || !InventoryComp) return;
	// 反馈走 HUD 既有单槽 Toast（Normal 不弹窗，同蜂箱通道）
	auto Toast = [this](const FText& Message)
	{
		if (APlayerController* PC = Cast<APlayerController>(GetController()))
		{
			if (ALDHUD* HUD = Cast<ALDHUD>(PC->GetHUD()))
			{
				if (HUD->TouchHUD)
				{
					HUD->TouchHUD->ShowToast(Message);
					return;
				}
			}
		}
		UE_LOG(LogTemp, Log, TEXT("[LastDawn][TanningRack] %s"), *Message.ToString());
	};
	// 单键优先级：破损修理 > 取皮革 > 投兽皮
	if (Rack->IsBroken())
	{
		const bool bRepaired = Building
			&& Building->RepairActorPiece(Rack, FName(TEXT("TanningRack")));
		if (bRepaired) Rack->RefreshPauseState();
		Toast(FText::FromString(bRepaired
			? TEXT("鞣皮架已修理，鞣制恢复")
			: TEXT("材料不足，鞣皮架未修理（破损暂停鞣制）")));
		return;
	}
	if (Rack->GetReadyLeatherCount() > 0)
	{
		// 先查容量再取货：满包/超重容量为 0，取 0 件、皮革
		// 留架不吞；入包剩余退回成品仓
		const int32 Capacity = InventoryComp->CapacityFor(Rack->LeatherItemId);
		const int32 Taken = Rack->TakeLeather(Capacity, this);
		if (Taken <= 0)
		{
			Toast(FText::FromString(TEXT("背包已满，皮革先留在鞣皮架成品仓里")));
			return;
		}
		const int32 Leftover = InventoryComp->AddItem(Rack->LeatherItemId, Taken);
		if (Leftover > 0)
		{
			Rack->AddReadyLeather(Leftover);
		}
		SyncLegacyInventoryMirror();
		Toast(FText::Format(
			FText::FromString(TEXT("取出皮革 x{0}（{1}）")),
			FText::AsNumber(Taken - Leftover),
			Rack->GetStatusText()));
		return;
	}
	// 投料：扣 min(背包兽皮数, 空架位) 后 AddHide，差额退回
	const int32 FreeSlots = Rack->GetFreeSlots();
	if (FreeSlots <= 0)
	{
		Toast(Rack->GetStatusText());
		return;
	}
	const int32 InBag = InventoryComp->CountItem(Rack->HideItemId);
	if (InBag <= 0)
	{
		Toast(FText::FromString(TEXT("投料需要兽皮（打猎获得），挂上鞣皮架鞣成皮革")));
		return;
	}
	const int32 ToLoad = FMath::Min(InBag, FreeSlots);
	if (!InventoryComp->RemoveItem(Rack->HideItemId, ToLoad))
	{
		return; // 计数与扣除之间背包被改：不扣不投，状态不变
	}
	const int32 Added = Rack->AddHide(ToLoad, this);
	if (Added < ToLoad)
	{
		InventoryComp->AddItem(Rack->HideItemId, ToLoad - Added); // 差额退回不吞
	}
	SyncLegacyInventoryMirror();
	Toast(FText::Format(
		FText::FromString(TEXT("已挂上兽皮 x{0} 鞣制（{1}）")),
		FText::AsNumber(Added),
		Rack->GetStatusText()));
}

void ALDPlayerCharacter::BindWindTurbineDelegates(ALDWindTurbine* Turbine)
{
	if (!Turbine) return;
	// AddUnique 防 BeginPlay 扫描/建造生成/Interact 补绑三路重复绑；
	// 交互与修理是两条委托（风机 Interact 按破损状态分流广播），都绑
	Turbine->OnWindTurbineInteractRequested.AddUniqueDynamic(this,
		&ALDPlayerCharacter::HandleWindTurbineInteractRequested);
	Turbine->OnRepairRequested.AddUniqueDynamic(this,
		&ALDPlayerCharacter::HandleWindTurbineRepairRequested);
}

void ALDPlayerCharacter::HandleWindTurbineRepairRequested(ALDWindTurbine* Turbine,
	AActor* /*Interactor*/)
{
	if (!Turbine) return;
	// 反馈走 HUD 既有单槽 Toast（Normal 不弹窗，同烛台通道）
	auto Toast = [this](const FText& Message)
	{
		if (APlayerController* PC = Cast<APlayerController>(GetController()))
		{
			if (ALDHUD* HUD = Cast<ALDHUD>(PC->GetHUD()))
			{
				if (HUD->TouchHUD)
				{
					HUD->TouchHUD->ShowToast(Message);
					return;
				}
			}
		}
		UE_LOG(LogTemp, Log, TEXT("[LastDawn][WindTurbine] %s"), *Message.ToString());
	};
	// 破损修理走建造组件 RepairActorPiece（自建机 RepairPiece
	// 经 SetPieceHealth 同步出力、预置机按构件造价公式扣料回
	// 满）；修后 SyncDurability 把耐久/出力即时推电力账（预置
	// 机 Health 直写须靠这一步，幂等不重复扣料）
	const bool bRepaired = Building
		&& Building->RepairActorPiece(Turbine, FName(TEXT("WindTurbine")));
	if (bRepaired)
	{
		Turbine->SyncDurability(Turbine->Health, Turbine->MaxHealth);
		Turbine->RefreshOutputNow();
	}
	Toast(bRepaired
		? Turbine->GetOutputSummary()
		: FText::FromString(TEXT("材料不足，风力发电机未修理（破损停转不发电）")));
}

void ALDPlayerCharacter::HandleWindTurbineInteractRequested(ALDWindTurbine* Turbine,
	AActor* Interactor)
{
	if (!Turbine) return;
	// 单键优先级：破损修理 > 开关（正常 Interact 已把破损
	// 分流到修理委托，此处守卫防直调时绕过修理）
	if (Turbine->IsBroken())
	{
		HandleWindTurbineRepairRequested(Turbine, Interactor);
		return;
	}
	auto Toast = [this](const FText& Message)
	{
		if (APlayerController* PC = Cast<APlayerController>(GetController()))
		{
			if (ALDHUD* HUD = Cast<ALDHUD>(PC->GetHUD()))
			{
				if (HUD->TouchHUD)
				{
					HUD->TouchHUD->ShowToast(Message);
					return;
				}
			}
		}
		UE_LOG(LogTemp, Log, TEXT("[LastDawn][WindTurbine] %s"), *Message.ToString());
	};
	Turbine->TogglePower();
	// 摘要含开关/出力/并网/天气原因，一行说清不假装在供电
	Toast(Turbine->GetOutputSummary());
}

void ALDPlayerCharacter::BindKilnDelegates(ALDKiln* Kiln)
{
	if (!Kiln) return;
	// AddUnique 防 BeginPlay 扫描/建造生成/Interact 补绑三路重复绑
	Kiln->OnKilnInteractRequested.AddUniqueDynamic(this,
		&ALDPlayerCharacter::HandleKilnInteractRequested);
}

void ALDPlayerCharacter::HandleKilnInteractRequested(ALDKiln* Kiln,
	AActor* /*Interactor*/)
{
	if (!Kiln || !InventoryComp) return;
	// 反馈走 HUD 既有单槽 Toast（Normal 不弹窗，同鞣皮架通道）
	auto Toast = [this](const FText& Message)
	{
		if (APlayerController* PC = Cast<APlayerController>(GetController()))
		{
			if (ALDHUD* HUD = Cast<ALDHUD>(PC->GetHUD()))
			{
				if (HUD->TouchHUD)
				{
					HUD->TouchHUD->ShowToast(Message);
					return;
				}
			}
		}
		UE_LOG(LogTemp, Log, TEXT("[LastDawn][Kiln] %s"), *Message.ToString());
	};
	// 单键优先级：破损修理 > 取炭 > 闷烧中报剩余 > 开窑
	if (Kiln->IsBroken())
	{
		const bool bRepaired = Building
			&& Building->RepairActorPiece(Kiln, FName(TEXT("Kiln")));
		if (bRepaired) Kiln->RefreshPauseState();
		Toast(FText::FromString(bRepaired
			? TEXT("土窑已修理，可以开窑烧炭了")
			: TEXT("材料不足，土窑未修理（破损不能开窑）")));
		return;
	}
	if (Kiln->GetReadyCharcoalCount() > 0)
	{
		// 先查容量再取货：满包/超重容量为 0，取 0 件、木炭
		// 留窑不吞；入包剩余退回成品仓
		const int32 Capacity = InventoryComp->CapacityFor(Kiln->CharcoalItemId);
		const int32 Taken = Kiln->TakeCharcoal(Capacity, this);
		if (Taken <= 0)
		{
			Toast(FText::FromString(TEXT("背包已满，木炭先留在土窑成品仓里")));
			return;
		}
		const int32 Leftover = InventoryComp->AddItem(Kiln->CharcoalItemId, Taken);
		if (Leftover > 0)
		{
			Kiln->AddReadyCharcoal(Leftover);
		}
		SyncLegacyInventoryMirror();
		Toast(FText::Format(
			FText::FromString(TEXT("取出木炭 x{0}（{1}）")),
			FText::AsNumber(Taken - Leftover),
			Kiln->GetStatusText()));
		return;
	}
	if (Kiln->IsSmoldering())
	{
		// 闷烧中无可做动作：报剩余时间/雨天暂停（状态文案）
		Toast(Kiln->GetStatusText());
		return;
	}
	// 开窑：先预检拿中文原因，再查木材数原子扣除后 StartBatch，
	// 失败把木材退回背包不吞料
	FString Reason;
	if (!Kiln->CanStartBatch(Reason))
	{
		Toast(FText::FromString(Reason.IsEmpty()
			? Kiln->GetStatusText().ToString() : Reason));
		return;
	}
	const int32 WoodNeeded = FMath::Max(Kiln->WoodPerBatch, 1);
	const int32 InBag = InventoryComp->CountItem(Kiln->WoodItemId);
	if (InBag < WoodNeeded)
	{
		Toast(FText::Format(
			FText::FromString(TEXT("开窑需要木材 x{0}（背包只有 x{1}），砍够再来")),
			FText::AsNumber(WoodNeeded), FText::AsNumber(InBag)));
		return;
	}
	if (!InventoryComp->RemoveItem(Kiln->WoodItemId, WoodNeeded))
	{
		return; // 计数与扣除之间背包被改：不扣不开，状态不变
	}
	if (!Kiln->StartBatch(this))
	{
		InventoryComp->AddItem(Kiln->WoodItemId, WoodNeeded); // 退回不吞
		SyncLegacyInventoryMirror();
		Toast(Kiln->GetStatusText());
		return;
	}
	SyncLegacyInventoryMirror();
	Toast(FText::Format(
		FText::FromString(TEXT("已投木材 x{0} 开窑闷烧（{1}）")),
		FText::AsNumber(WoodNeeded), Kiln->GetStatusText()));
}

void ALDPlayerCharacter::BindSmokehouseDelegates(ALDSmokehouse* Smokehouse)
{
	if (!Smokehouse) return;
	// AddUnique 防 BeginPlay 扫描/建造生成/Interact 补绑三路重复绑
	Smokehouse->OnSmokehouseInteractRequested.AddUniqueDynamic(this,
		&ALDPlayerCharacter::HandleSmokehouseInteractRequested);
}

void ALDPlayerCharacter::HandleSmokehouseInteractRequested(ALDSmokehouse* Smokehouse,
	AActor* /*Interactor*/)
{
	if (!Smokehouse || !InventoryComp) return;
	// 反馈走 HUD 既有单槽 Toast（Normal 不弹窗，同鞣皮架通道）
	auto Toast = [this](const FText& Message)
	{
		if (APlayerController* PC = Cast<APlayerController>(GetController()))
		{
			if (ALDHUD* HUD = Cast<ALDHUD>(PC->GetHUD()))
			{
				if (HUD->TouchHUD)
				{
					HUD->TouchHUD->ShowToast(Message);
					return;
				}
			}
		}
		UE_LOG(LogTemp, Log, TEXT("[LastDawn][Smokehouse] %s"), *Message.ToString());
	};
	// 投柴共用：AddFuelWood 按返回值扣包（不吞不多扣），
	// 返回实际投柴数；缺柴投柴与备柴两分支共用
	auto AddFuelFromBag = [this, Smokehouse]() -> int32
	{
		const int32 InBag = InventoryComp->CountItem(Smokehouse->FuelItemId);
		const int32 FreeCapacity = Smokehouse->GetFreeFuelCapacity();
		if (InBag <= 0 || FreeCapacity <= 0) return 0;
		const int32 Added = Smokehouse->AddFuelWood(
			FMath::Min(InBag, FreeCapacity), this);
		if (Added > 0)
		{
			InventoryComp->RemoveItem(Smokehouse->FuelItemId, Added);
			SyncLegacyInventoryMirror();
		}
		return Added;
	};
	// 单键优先级：破损修理 > 取熏肉 > 缺柴投柴 > 挂肉 > 备柴
	if (Smokehouse->IsBroken())
	{
		const bool bRepaired = Building
			&& Building->RepairActorPiece(Smokehouse, FName(TEXT("Smokehouse")));
		if (bRepaired) Smokehouse->RefreshPauseState();
		Toast(FText::FromString(bRepaired
			? TEXT("熏肉架已修理，熏制恢复")
			: TEXT("材料不足，熏肉架未修理（破损暂停熏制）")));
		return;
	}
	if (Smokehouse->GetReadyCount() > 0)
	{
		// 先查容量再取货：满包/超重容量为 0，取 0 件、熏肉
		// 留架不吞；入包剩余退回成品仓
		const int32 Capacity = InventoryComp->CapacityFor(Smokehouse->SmokedMeatItemId);
		const int32 Taken = Smokehouse->TakeSmokedMeat(Capacity, this);
		if (Taken <= 0)
		{
			Toast(FText::FromString(TEXT("背包已满，熏肉先留在熏肉架成品仓里")));
			return;
		}
		const int32 Leftover = InventoryComp->AddItem(Smokehouse->SmokedMeatItemId, Taken);
		if (Leftover > 0)
		{
			Smokehouse->AddReadySmokedMeat(Leftover);
		}
		SyncLegacyInventoryMirror();
		Toast(FText::Format(
			FText::FromString(TEXT("取出熏肉 x{0}（{1}）")),
			FText::AsNumber(Taken - Leftover),
			Smokehouse->GetStatusText()));
		return;
	}
	if (Smokehouse->GetOccupiedSlots() > 0 && Smokehouse->GetFuelWoodCount() <= 0)
	{
		// 架上有肉缺柴：先投柴续熏，不先挂新肉
		const int32 Added = AddFuelFromBag();
		if (Added <= 0)
		{
			Toast(FText::FromString(TEXT("熏肉架缺木材，背包里也没有木材可投")));
			return;
		}
		Toast(FText::Format(
			FText::FromString(TEXT("已投木材 x{0} 续熏（{1}）")),
			FText::AsNumber(Added), Smokehouse->GetStatusText()));
		return;
	}
	if (Smokehouse->GetFreeSlots() > 0)
	{
		// 挂肉：先 RawFish 后 RawMeat（生鱼腐败更快先熏），
		// 扣 1 件后 TryLoadItem，失败退回不吞料
		const FName InputId = InventoryComp->CountItem(Smokehouse->RawFishItemId) > 0
			? Smokehouse->RawFishItemId
			: (InventoryComp->CountItem(Smokehouse->RawMeatItemId) > 0
				? Smokehouse->RawMeatItemId : NAME_None);
		if (!InputId.IsNone())
		{
			if (!InventoryComp->RemoveItem(InputId, 1))
			{
				return; // 计数与扣除之间背包被改：不扣不挂
			}
			if (!Smokehouse->TryLoadItem(InputId, this))
			{
				InventoryComp->AddItem(InputId, 1); // 退回不吞
				SyncLegacyInventoryMirror();
				Toast(Smokehouse->GetStatusText());
				return;
			}
			SyncLegacyInventoryMirror();
			Toast(FText::Format(
				FText::FromString(TEXT("已挂上{0}熏制（{1}）")),
				FText::FromString(InputId == Smokehouse->RawFishItemId
					? TEXT("生鱼") : TEXT("生肉")),
				Smokehouse->GetStatusText()));
			return;
		}
		// 无生食可挂：落到备柴（先把柴备上架）
	}
	// 备柴：挂满/无生食时投木材存架
	const int32 Added = AddFuelFromBag();
	if (Added > 0)
	{
		Toast(FText::Format(
			FText::FromString(TEXT("已往熏肉架备木材 x{0}（{1}）")),
			FText::AsNumber(Added), Smokehouse->GetStatusText()));
		return;
	}
	if (Smokehouse->GetFreeSlots() > 0)
	{
		Toast(FText::FromString(TEXT("挂肉需要生肉或生鱼（打猎/钓鱼获得），熏成耐放的熏肉")));
		return;
	}
	Toast(Smokehouse->GetStatusText());
}

void ALDPlayerCharacter::HandleFishingEscaped(ALDFishingSpot* Spot, AActor* Fisher)
{
	if (ActiveFishingSpot.Get() == Spot)
	{
		ActiveFishingSpot.Reset();
	}
}

// ---- 储物箱委托处理 ----

// ---- 发电机委托处理（v17，Docs/PowerSystem.md）----
void ALDPlayerCharacter::HandleGeneratorInteractRequested(ALDGenerator* Generator, AActor* /*Interactor*/)
{
	if (!Generator) return;
	auto Toast = [this](const FString& Text, bool bSuccess)
	{
		ShowMotorcycleActionFeedback(Text, bSuccess); // HUD Toast Normal + UI 音，同摩托口径
	};
	if (Generator->IsRunning())
	{
		Generator->SetRunning(false);
		Toast(TEXT("发电机已停机，电网围栏断电"), true);
		return;
	}
	// 停机且油量不足一桶且背包有汽油桶：先加油（单一交互键分发）
	const FName GasCanId = LDItems::GasCanItemId();
	if (Generator->GetFuel() < Generator->FuelPerGasCan && GetResource(GasCanId) > 0)
	{
		if (!SpendResource(GasCanId, 1))
		{
			Toast(TEXT("汽油桶扣取失败，加油取消"), false);
			return;
		}
		const float Added = Generator->AddFuel(Generator->FuelPerGasCan);
		if (Added <= 0.f)
		{
			AddResource(GasCanId, 1); // 退桶不吞物
			Toast(TEXT("油箱加不进油，汽油桶已退回"), false);
			return;
		}
		SyncLegacyInventoryMirror();
		Toast(FString::Printf(TEXT("发电机加油 +%d，油量 %d/%d（汽油桶剩 %d），再按交互开机"),
			FMath::RoundToInt(Added), FMath::RoundToInt(Generator->GetFuel()),
			FMath::RoundToInt(Generator->MaxFuelUnits), GetResource(GasCanId)), true);
		return;
	}
	if (Generator->GetFuel() <= 0.f)
	{
		Toast(TEXT("没油了，需要汽油桶（游商买或工作台提炼）"), false);
		return;
	}
	if (Generator->SetRunning(true))
	{
		Toast(FString::Printf(TEXT("发电机已启动（油量 %d/%d，噪音会引来感染者）"),
			FMath::RoundToInt(Generator->GetFuel()),
			FMath::RoundToInt(Generator->MaxFuelUnits)), true);
	}
	else
	{
		Toast(TEXT("发电机启动失败：没油了，需要汽油桶"), false);
	}
}

// ---- 营地繁荣度升级（v17）：Toast Normal + 一次性奖励自动发放 ----
void ALDPlayerCharacter::HandleProsperityLevelUp(int32 NewLevel, FText LevelName, bool bFirstTime)
{
	FString RewardSummary;
	if (bFirstTime && CampProsperity && InventoryComp)
	{
		// 两阶段发放：取清单 -> GrantItems（满包进溢出不丢失）
		// -> MarkRewardClaimed；含此前漏领的等级一并补发。
		for (int32 Level : CampProsperity->GetClaimableRewardLevels())
		{
			TArray<FLDItemAmount> Items;
			if (!CampProsperity->GetLevelRewardItems(Level, Items)) continue;
			InventoryComp->GrantItems(Items);
			CampProsperity->MarkRewardClaimed(Level);
			for (const FLDItemAmount& Item : Items)
			{
				const FLDItemDef* Def = LDItems::FindDef(Item.ItemId, InventoryComp->ItemTable);
				const FString Name = (Def && !Def->DisplayName.IsEmpty())
					? Def->DisplayName.ToString() : Item.ItemId.ToString();
				RewardSummary += FString::Printf(TEXT(" %s×%d"), *Name, Item.Count);
			}
		}
		if (!RewardSummary.IsEmpty()) SyncLegacyInventoryMirror();
	}
	const FString Text = RewardSummary.IsEmpty()
		? FString::Printf(TEXT("营地繁荣度提升：Lv.%d %s"), NewLevel, *LevelName.ToString())
		: FString::Printf(TEXT("营地繁荣度提升：Lv.%d %s，奖励已入包：%s"),
			NewLevel, *LevelName.ToString(), *RewardSummary);
	ShowMotorcycleActionFeedback(Text, true); // HUD Toast Normal，不弹窗
}

// ---- 技能熟练度升级（v18）：Toast Normal 报技能/Lv/当前增益 ----
void ALDPlayerCharacter::HandleSkillLevelUp(ELDSkillType Skill, int32 NewLevel, FText SkillName)
{
	const FString Benefit = Skills
		? Skills->GetBenefitSummaryText(Skill).ToString() : FString();
	const FString Text = Benefit.IsEmpty()
		? FString::Printf(TEXT("%s熟练度提升：Lv.%d"), *SkillName.ToString(), NewLevel)
		: FString::Printf(TEXT("%s熟练度提升：Lv.%d（%s）"),
			*SkillName.ToString(), NewLevel, *Benefit);
	ShowMotorcycleActionFeedback(Text, true); // HUD Toast Normal，不弹窗
}

// ---- 游商声望升档：Toast Normal 报新档位与实际增益 ----
void ALDPlayerCharacter::HandleTraderReputationTierUp(
	ELDTraderReputationTier NewTier, FText TierName)
{
	FString Benefit;
	switch (NewTier)
	{
	case ELDTraderReputationTier::Regular:
		Benefit = TEXT("买价 97 折、收购 +3%");
		break;
	case ELDTraderReputationTier::OldFriend:
		Benefit = TEXT("买价 93 折、收购 +6%，稀有货已解锁");
		break;
	case ELDTraderReputationTier::Lifelong:
		Benefit = TEXT("买价 88 折、收购 +10%，专属货已解锁");
		break;
	default:
		break;
	}
	const FString Text = Benefit.IsEmpty()
		? FString::Printf(TEXT("游商声望提升：%s"), *TierName.ToString())
		: FString::Printf(TEXT("游商声望提升：%s（%s）"),
			*TierName.ToString(), *Benefit);
	ShowMotorcycleActionFeedback(Text, true); // HUD Toast Normal，不弹窗
}

// ---- 委托完成涨游商声望（只认每日委托，防刷口径）----
void ALDPlayerCharacter::HandleQuestCompletedForTraderReputation(FName QuestId)
{
	if (!TraderReputation) return;
	// 只接每日委托：同日完成不可重复接取，涨点有天然上限。
	// 主线/NPC 委托链与游商无关不涨；可重复的 Commission_Scrap
	// 也不涨——组件委托涨点不占每日交易上限，接上可反复交付
	// 刷满声望（与组件「委托不可重复」防刷假设冲突）。游商专属
	// 委托目前不存在，故 bIsTraderCommission 恒 false；将来加
	// 专属委托时在此按 QuestId 判定改传 true（+25）。
	if (!ULDQuestComponent::IsDailyCommissionId(QuestId)) return;
	// 天数取昼夜系统当前 DayCount（委托完成是低频事件，查一次
	// 全图可接受）；无昼夜系统传 0，组件只涨点不结算衰减。
	int32 DayCount = 0;
	if (ALDDayNightCycle* DayNight = Cast<ALDDayNightCycle>(
		UGameplayStatics::GetActorOfClass(this, ALDDayNightCycle::StaticClass())))
	{
		DayCount = FMath::Max(DayNight->DayCount, 0);
	}
	TraderReputation->NotifyCommissionCompleted(QuestId, false, DayCount);
}

// ---- 黎明衰减：与每日委托刷新同序（事件驱动，无 Tick）----
void ALDPlayerCharacter::HandleDailyCommissionsRefreshedForTraderReputation(
	int32 DayCount)
{
	// 连续 7 天没交易/交委托后每天 -1、不跌破最高档门槛，
	// 结算全在组件 AdvanceToDay 惰性完成；没赶上本事件时
	// 下次交易带 DayCount 也会先结算再涨点（双保险）。
	if (TraderReputation)
	{
		TraderReputation->NotifyNewDay(DayCount);
	}
}

void ALDPlayerCharacter::HandleChestOpenRequested(ALDStorageChest* Chest, AActor* /*Interactor*/)
{
	if (!Chest) return;
	// 储物面板归 TouchHUD 所有（懒创建、与背包/设置/制作等面板
	// 互斥、关面板合盖，见 ULDTouchHUDWidget::OpenStorageChest）；
	// HUD 未就绪（无控制器/非 ALDHUD/面板建不出）时合盖并播
	// 错误音明确这次没打开，不留盖开着却无面板的假开箱状态。
	if (APlayerController* PC = Cast<APlayerController>(GetController()))
	{
		if (ALDHUD* HUD = Cast<ALDHUD>(PC->GetHUD()))
		{
			if (HUD->TouchHUD && HUD->TouchHUD->OpenStorageChest(Chest))
			{
				return;
			}
		}
	}
	Chest->CloseChest();
	if (ULDAudioManager* Audio = ULDAudioManager::Get(this))
	{
		Audio->PlayUIError();
	}
}

void ALDPlayerCharacter::HandleCellarOpenRequested(ALDRootCellar* Cellar, AActor* /*Interactor*/)
{
	if (!Cellar) return;
	// 地窖面板复用储物面板地窖模式（归 TouchHUD 所有、懒
	// 创建、与背包/设置/制作等面板互斥、关面板合盖，见
	// ULDTouchHUDWidget::OpenRootCellar）；HUD 未就绪（无控制
	// 器/非 ALDHUD/面板建不出）时合盖并播错误音明确这次没
	// 打开，不留盖开着却无面板的假开窖状态（同储物箱口径）。
	if (APlayerController* PC = Cast<APlayerController>(GetController()))
	{
		if (ALDHUD* HUD = Cast<ALDHUD>(PC->GetHUD()))
		{
			if (HUD->TouchHUD && HUD->TouchHUD->OpenRootCellar(Cellar))
			{
				return;
			}
		}
	}
	Cellar->CloseCellar();
	if (ULDAudioManager* Audio = ULDAudioManager::Get(this))
	{
		Audio->PlayUIError();
	}
}

void ALDPlayerCharacter::InteractWeatherStation(ALDWeatherStation* Station)
{
	if (!Station) return;
	// 先绑查看请求（AddUnique 防重复绑），再走气象站自己的
	// Interact：未破损广播查看请求（处理见下转 Toast）、
	// 破损广播修理请求（建造组件绑修理并 Toast 结果）。
	// 成功时结果提示已由上述两路发出，不再转显站侧反馈
	// （破损反馈是「正在修理…」过渡文案，转显会双 Toast）；
	// 返回 false（超距/无监听）时反馈文案转 Toast 并经
	// ShowMotorcycleActionFeedback(false) 播 PlayUIError，
	// 不静默（同温室分支口径）。修理委托由建造组件绑定
	// （预置座 BeginPlay 扫描、自建座生成时绑），不重复绑。
	Station->OnForecastViewRequested.AddUniqueDynamic(this,
		&ALDPlayerCharacter::HandleWeatherStationForecastViewRequested);
	if (!Station->Interact(this))
	{
		const FText Feedback = Station->GetLastInteractFeedback();
		ShowMotorcycleActionFeedback(Feedback.IsEmpty()
			? Station->GetInteractPrompt().ToString()
			: Feedback.ToString(), false);
	}
}

void ALDPlayerCharacter::HandleWeatherStationForecastViewRequested(
	ALDWeatherStation* Station, AActor* /*Interactor*/, FText Summary)
{
	if (!Station) return;
	// 查看摘要（站状态行+预报头条）转既有单槽 Toast Normal，
	// 不弹窗、不压战斗按钮/物品栏；多行全文数据口
	// GetForecastFullText 留预报面板/电台回查，本批无面板
	// 不假装开面板。摘要为空时现查全文首行兜底不显空 Toast。
	const FText Text = Summary.IsEmpty()
		? Station->GetForecastSummary() : Summary;
	ShowMotorcycleActionFeedback(Text.ToString(), true);
}

void ALDPlayerCharacter::InteractRadioTower(ALDRadioTower* Tower)
{
	if (!Tower) return;
	// 先绑查看请求（AddUnique 防重复绑），再走信号塔自己的
	// Interact：未破损广播查看请求（转 Toast）、破损广播
	// 修理请求（建造组件绑修理并 Toast 结果）。成功时不
	// 转显塔侧反馈防双 Toast；返回 false 时反馈转 Toast+
	// PlayUIError（同气象站口径）
	Tower->OnStatusViewRequested.AddUniqueDynamic(this,
		&ALDPlayerCharacter::HandleRadioTowerStatusViewRequested);
	if (!Tower->Interact(this))
	{
		const FText Feedback = Tower->GetLastInteractFeedback();
		ShowMotorcycleActionFeedback(Feedback.IsEmpty()
			? Tower->GetInteractPrompt().ToString()
			: Feedback.ToString(), false);
	}
}

void ALDPlayerCharacter::HandleRadioTowerStatusViewRequested(
	ALDRadioTower* Tower, AActor* /*Interactor*/, FText Summary)
{
	if (!Tower) return;
	const FText Text = Summary.IsEmpty()
		? Tower->GetStatusSummary() : Summary;
	ShowMotorcycleActionFeedback(Text.ToString(), true);
}

void ALDPlayerCharacter::InteractSolarPanel(ALDSolarPanel* Panel)
{
	if (!Panel) return;
	// 先绑查看请求（AddUnique 防重复绑），再走太阳能板自己
	// 的 Interact：未破损广播查看请求（处理见下转 Toast）、
	// 破损广播修理请求（建造组件绑修理并 Toast 结果）。成
	// 功时结果提示已由上述两路发出，不再转显板侧反馈（破
	// 损反馈是「正在修理…」过渡文案，转显会双 Toast）；返
	// 回 false（超距/无监听）时反馈文案转 Toast 并经
	// ShowMotorcycleActionFeedback(false) 播 PlayUIError，
	// 不静默（同气象站口径）。修理委托由建造组件绑定（预
	// 置块 BeginPlay 扫描、自建块生成时绑），不重复绑。
	Panel->OnOutputViewRequested.AddUniqueDynamic(this,
		&ALDPlayerCharacter::HandleSolarPanelOutputViewRequested);
	if (!Panel->Interact(this))
	{
		const FText Feedback = Panel->GetLastInteractFeedback();
		ShowMotorcycleActionFeedback(Feedback.IsEmpty()
			? Panel->GetInteractPrompt().ToString()
			: Feedback.ToString(), false);
	}
}

void ALDPlayerCharacter::HandleSolarPanelOutputViewRequested(
	ALDSolarPanel* Panel, AActor* /*Interactor*/, FText Summary)
{
	if (!Panel) return;
	// 查看摘要（出力/并网/打折原因）转既有单槽 Toast
	// Normal，不弹窗、不压战斗按钮/物品栏；摘要为空时现查
	// 兜底不显空 Toast（同气象站口径）。
	const FText Text = Summary.IsEmpty()
		? Panel->GetOutputSummary() : Summary;
	ShowMotorcycleActionFeedback(Text.ToString(), true);
}

void ALDPlayerCharacter::InteractBatteryBank(ALDBatteryBank* Bank)
{
	if (!Bank) return;
	// 先绑查看请求（AddUnique 防重复绑），再走蓄电池组自
	// 己的 Interact：未破损广播查看请求（处理见下转
	// Toast）、破损广播修理请求（建造组件绑修理并 Toast
	// 结果）。成功时结果提示已由上述两路发出，不再转显柜
	// 侧反馈（破损反馈是「正在修理…」过渡文案，转显会双
	// Toast）；返回 false（超距/无监听）时反馈文案转
	// Toast 并经 ShowMotorcycleActionFeedback(false) 播
	// PlayUIError，不静默（同太阳能板口径）。修理委托由建
	// 造组件绑定（预置座 BeginPlay 扫描、自建座生成时
	// 绑），不重复绑。
	Bank->OnChargeViewRequested.AddUniqueDynamic(this,
		&ALDPlayerCharacter::HandleBatteryBankChargeViewRequested);
	if (!Bank->Interact(this))
	{
		const FText Feedback = Bank->GetLastInteractFeedback();
		ShowMotorcycleActionFeedback(Feedback.IsEmpty()
			? Bank->GetInteractPrompt().ToString()
			: Feedback.ToString(), false);
	}
}

void ALDPlayerCharacter::HandleBatteryBankChargeViewRequested(
	ALDBatteryBank* Bank, AActor* /*Interactor*/, FText Summary)
{
	if (!Bank) return;
	// 查看摘要（电量/充放/并网原因）转既有单槽 Toast
	// Normal，不弹窗、不压战斗按钮/物品栏；摘要为空时现查
	// 兜底不显空 Toast（同太阳能板口径）。
	const FText Text = Summary.IsEmpty()
		? Bank->GetChargeSummary() : Summary;
	ShowMotorcycleActionFeedback(Text.ToString(), true);
}

// ---- 游商委托处理 ----
void ALDPlayerCharacter::HandleTraderOpenRequested(ALDWanderingTrader* Trader, AActor* /*Interactor*/)
{
	if (!Trader) return;
	// 交易面板归 TouchHUD 所有（懒创建、与背包/储物/设置/制作
	// 等面板互斥、关面板调 CloseTradeSession 解绑、游商入夜
	// 离场经面板 OnClosed 自动关，见
	// ULDTouchHUDWidget::OpenTrade）；HUD 未就绪（无控制器/
	// 非 ALDHUD/面板建不出）时播错误音明确这次没打开，不假装
	// 已开面板（口径同 HandleChestOpenRequested）。
	if (APlayerController* PC = Cast<APlayerController>(GetController()))
	{
		if (ALDHUD* HUD = Cast<ALDHUD>(PC->GetHUD()))
		{
			if (HUD->TouchHUD && HUD->TouchHUD->OpenTrade(Trader))
			{
				return;
			}
		}
	}
	if (ULDAudioManager* Audio = ULDAudioManager::Get(this))
	{
		Audio->PlayUIError();
	}
}

// ---- 伙伴犬委托处理 ----
void ALDPlayerCharacter::BindCompanionDogDelegates(ALDCompanionDog* Dog)
{
	if (!Dog) return;
	// AddUnique 防射线/近距两路重复绑（同一只犬只绑一次）
	Dog->OnDogMessage.AddUniqueDynamic(this, &ALDPlayerCharacter::HandleDogMessage);
	Dog->OnAdopted.AddUniqueDynamic(this, &ALDPlayerCharacter::HandleDogAdopted);
	// 读档恢复的已收服犬不广播 OnAdopted（犬 ImportState 静默
	// 恢复），且本成就上线前已收服的存档 UnlockedIds 无此 Id：
	// 绑到已收服犬时静默补解锁（不弹 Toast、不标脏，口径见
	// ULDAchievementComponent::SyncCompanionDogAdopted）。
	// Bind 在两处调用点都先于 Dog->Interact，未收服犬此处
	// IsAdopted 为假不误补，随后喂食收服走 OnAdopted 真解锁。
	if (Dog->IsAdopted())
	{
		if (Achievement)
		{
			Achievement->SyncCompanionDogAdopted(true);
		}
		// 图鉴同口径静默补解锁（不弹 Toast、不标脏）：读档
		// 完成回调已校准一次，此处兜犬后生成/后绑等漏同步。
		if (Codex)
		{
			Codex->SyncCompanionDogAdopted(true);
		}
	}
}

void ALDPlayerCharacter::HandleDogMessage(FText Message)
{
	// 犬侧中文短句（喂食/收服/切换/无食物等）转 HUD 既有单槽
	// Toast、Normal 风格（不弹窗，与成就/钓鱼反馈同通道）；
	// HUD 未就绪时落日志，不静默吞掉反馈。
	if (APlayerController* PC = Cast<APlayerController>(GetController()))
	{
		if (ALDHUD* HUD = Cast<ALDHUD>(PC->GetHUD()))
		{
			if (HUD->TouchHUD)
			{
				HUD->TouchHUD->ShowToast(Message);
				return;
			}
		}
	}
	UE_LOG(LogTemp, Log, TEXT("[LastDawn][CompanionDog] %s"), *Message.ToString());
}

void ALDPlayerCharacter::HandleSleepMessage(FText Message)
{
	// 床铺侧中文短句（拒绝原因/睡醒汇报）转 HUD 既有单槽
	// Toast、Normal 风格（不弹窗，与犬消息同通道）；
	// HUD 未就绪时落日志，不静默吞掉反馈。
	if (APlayerController* PC = Cast<APlayerController>(GetController()))
	{
		if (ALDHUD* HUD = Cast<ALDHUD>(PC->GetHUD()))
		{
			if (HUD->TouchHUD)
			{
				HUD->TouchHUD->ShowToast(Message);
				return;
			}
		}
	}
	UE_LOG(LogTemp, Log, TEXT("[LastDawn][Bedroll] %s"), *Message.ToString());
}

bool ALDPlayerCharacter::HandleSleepFadeRequested(ALDBedroll* Bedroll, AActor* Interactor)
{
	// 黑屏演出转发：HUD 懒创建 ULDSleepFadeWidget 起播，全黑时
	// HUD 回调 Bedroll->OnSleepFadeBlackReached 执行结算。
	// HUD 未就绪返回 false，床铺直接结算兜底，行为不回退。
	if (APlayerController* PC = Cast<APlayerController>(GetController()))
	{
		if (ALDHUD* HUD = Cast<ALDHUD>(PC->GetHUD()))
		{
			if (HUD->TouchHUD)
			{
				return HUD->TouchHUD->RequestSleepFade(Bedroll, Interactor);
			}
		}
	}
	return false;
}

void ALDPlayerCharacter::HandleDogAdopted(ALDCompanionDog* /*Dog*/)
{
	// 收服即解锁成就「长夜有伴」（ACH_CompanionDog）：TryUnlock
	// 幂等防重复，解锁广播走 HUD 既有单槽 Toast。注意犬侧
	// Feed 在 Adopt()（广播 OnAdopted）之后紧接着广播
	// OnDogMessage 短句，单槽 Toast 会被后到的犬短句覆盖——
	// 成就照常记录、成就面板可见，Toast 呈现待 HUD 队列/
	// 文案合并批次（不在此加定时器延迟，手机口径事件驱动）。
	// 任务组件仍无犬相关 Notify/目标，不编造。
	if (Achievement)
	{
		Achievement->NotifyCompanionDogAdopted();
	}
	// 图鉴动物「伙伴犬」：收服即解锁（幂等，Toast 同样可能被
	// 紧随的犬短句覆盖，记录不受影响，口径同上成就注释）。
	// 读档恢复的已收服犬不广播 OnAdopted，走静默补解锁口
	// SyncCompanionDogAdopted（读档完成回调 + 绑犬校准，
	// 不弹 Toast），与成就同口径。
	if (Codex)
	{
		Codex->UnlockBySource(ELDCodexCategory::Animal, TEXT("CompanionDog"));
	}
}

void ALDPlayerCharacter::HandleSurvivalDeathForBloodMoon()
{
	// 只在死亡这一刻查一次世界（管理器全图一个，GameMode 开机
	// 自动生成/关卡预置），无 Tick 轮询；非血月夜管理器侧
	// 自行判无副作用，找不到管理器静默跳过不崩。
	if (ALDBloodMoonManager* BloodMoon = Cast<ALDBloodMoonManager>(
		UGameplayStatics::GetActorOfClass(this, ALDBloodMoonManager::StaticClass())))
	{
		BloodMoon->NotifyPlayerDiedDuringBloodMoon();
	}
}

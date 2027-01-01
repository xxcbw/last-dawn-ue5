#pragma once
#include "CoreMinimal.h"
#include "LDBuildPiece.h" // FLDPreviewPartLayout（占位拼装/ghost 共用布局表）
#include "Systems/LDItemTypes.h" // FLDItemAmount（建造造价）
#include "TimerManager.h"
#include "LDSmokehouse.generated.h"

class UBoxComponent;
class UPointLightComponent;
class UStaticMeshComponent;
class UMaterialInstanceDynamic;
class ALDWeatherSystem;
class ALDSmokehouse;

// 熏肉架单个挂位存档（纯数据，无 UObject 引用）：
// InputItemId=None 表示空位；非空只认 RawMeat/RawFish
// （ApplySave 校验，脏 Id 按空位处理不生成未知熏肉）。
// ProgressSeconds 为已熏秒数（0..SmokeSecondsPerItem，
// 缺柴/破损暂停与雨天半速期间按实际速率增长，读档从
// 原值继续）。
USTRUCT(BlueprintType)
struct LASTDAWN_API FLDSmokehouseSlotSave
{
	GENERATED_BODY()
	UPROPERTY() FName InputItemId = NAME_None;
	UPROPERTY() float ProgressSeconds = 0.f;
};

// 熏肉架存档（纯数据，与晾晒架 FLDDryingRackSaveData /
// 鞣皮架 FLDTanningRackSave 同口径；命名按本线规格
// ExportSave/ApplySave）。
// ⚠️ 尚未接入存档：待主线集成时在 FLDWorldSaveData 加
// TArray<FLDSmokehouseSave> 并升版（预计 v41，当前 v40；
// 若与其它新系统同批集成以主线当期版本号为准），
// ULDSaveSubsystem 收集侧全图按 SmokehouseId 去重
// ExportSave、恢复侧仅当 LoadedSaveVersion >= 41（或
// 集成时定的版本）且数组非空才按 SmokehouseId 对号
// ApplySave（旧档整段跳过、架保持关卡初始空架，不拿
// 默认值覆盖活状态），恢复在建造组件 ImportFromSave
// 之后（自建架按建造记录同坐标重生、派生同一 Id）。
// 空架同样入档防预置架初始内容读档刷回。
// Location/Rotation/Health 与建造记录重叠仍登记：关卡
// 预置架无建造记录靠它恢复耐久（ApplySave 不传送、只钳
// Health，同晾晒架口径）；自建架同刻导出一致。
// SmokehouseId 唯一标记：关卡预置填 Smokehouse_Camp_01；
// 玩家自建件 BeginPlay 按落点派生
// Smokehouse_Built_<X>_<Y>（同晾晒架口径，同落点叠放
// 撞 Id 只捕获第一台）。
// 熏料口径：FuelWoodCount 为架内木材总根数（含正在烧的
// 当前根），CurrentWoodRemainingSeconds 为当前根剩余
// 燃烧秒数（0..BurnSecondsPerWood，FuelWoodCount=0 时
// 恒 0，同烛台燃料口径）。
// 熏制/燃烧进度连续变化不标脏（5 秒一拍，标脏会让自动
// 存周期写盘，同晾晒架口径），靠下一次存档捕获当刻值；
// 挂肉/投柴/取货/修理这类离散变化标脏合并自动存。
// 离线熏制不结算：存进度与熏料剩余本身，读档后从原值
// 继续（同晾晒架/鞣皮架口径）。
USTRUCT(BlueprintType)
struct LASTDAWN_API FLDSmokehouseSave
{
	GENERATED_BODY()
	UPROPERTY() FName SmokehouseId = NAME_None;
	UPROPERTY() FVector Location = FVector::ZeroVector;
	UPROPERTY() FRotator Rotation = FRotator::ZeroRotator;
	// -1 = 未记录（ApplySave 不覆盖当前耐久）
	UPROPERTY() float Health = -1.f;
	// 各挂位（长度应 = MaxSlots，ApplySave 按当前挂位数钳）
	UPROPERTY() TArray<FLDSmokehouseSlotSave> Slots;
	// 架内木材总根数（含当前根，0..FuelCapacityWood）
	UPROPERTY() int32 FuelWoodCount = 0;
	// 当前根剩余燃烧秒数（未在烧时为部分烧过的余量，保留）
	UPROPERTY() float CurrentWoodRemainingSeconds = 0.f;
	// 成品仓熏肉待取件数
	UPROPERTY() int32 ReadySmokedMeatCount = 0;
};

// 交互请求：玩家在距离内交互时广播，集成方（主角交互
// 分发，BindSmokehouseDelegates 绑本委托）按状态分发
// 单一交互键，建议优先级：破损走修理 > 有成品取货
// （查背包 CapacityFor(SmokedMeatItemId) 再回调
// TakeSmokedMeat，满包传 0 件、剩余留架不吞）> 架上
// 有肉但无柴时投柴（背包 Wood 数与 GetFreeFuelCapacity
// 取小后回调 AddFuelWood，按实际加入数扣包）> 挂肉
// （背包有生肉/生鱼时扣 1 件后回调 TryLoadItem，失败
// 退回原料；两种都有时集成方定优先序，建议先挂腐败
// 更快的生鱼）> 备柴（挂满/无生食时投木材存架）。
// 未绑定监听时 Interact 返回 false 无动作（本类不直接
// 碰背包，与晾晒架同口径）。
DECLARE_DYNAMIC_MULTICAST_DELEGATE_TwoParams(FOnLDSmokehouseInteractRequested, ALDSmokehouse*, Smokehouse, AActor*, Interactor);
// 挂肉成功：InputItemId 为挂的生肉/生鱼，OccupiedSlots 为挂后占用挂位数
DECLARE_DYNAMIC_MULTICAST_DELEGATE_FourParams(FOnLDSmokehouseMeatLoaded, ALDSmokehouse*, Smokehouse, AActor*, Interactor, FName, InputItemId, int32, OccupiedSlots);
// 投柴成功：AddedCount 为实际加入的木材根数，FuelWoodCount 为投后架内总根数
DECLARE_DYNAMIC_MULTICAST_DELEGATE_FourParams(FOnLDSmokehouseFuelAdded, ALDSmokehouse*, Smokehouse, AActor*, Interactor, int32, AddedCount, int32, FuelWoodCount);
// 取货成功：TakenCount 为实际取走的熏肉数
DECLARE_DYNAMIC_MULTICAST_DELEGATE_ThreeParams(FOnLDSmokehouseSmokedMeatTaken, ALDSmokehouse*, Smokehouse, AActor*, Interactor, int32, TakenCount);
// 一份熏成（进成品仓，或成品仓满暂留挂位，见类注释）：UI/音效提示听这个，不轮询
DECLARE_DYNAMIC_MULTICAST_DELEGATE_OneParam(FOnLDSmokehouseSmokedMeatFinished, ALDSmokehouse*, Smokehouse);
// 熏制启停翻转（true=正在冒烟熏制）：夜间烟火引怪/光源
// 吸引集成、HUD 小字听这个，不轮询；停熏原因（缺柴/
// 破损/熏完）由集成方结合 IsBroken/GetFuelWoodCount 判
DECLARE_DYNAMIC_MULTICAST_DELEGATE_TwoParams(FOnLDSmokehouseSmokingChanged, ALDSmokehouse*, Smokehouse, bool, bSmoking);
// 雨天半速状态翻转（true=下雨/酸雨熏制变慢）：HUD 小字听这个，不轮询
DECLARE_DYNAMIC_MULTICAST_DELEGATE_TwoParams(FOnLDSmokehouseWeatherSlowedChanged, ALDSmokehouse*, Smokehouse, bool, bSlowed);
// 架状态整数变化（挂肉/投柴/取货/一份熏成/修理）：UI
// 提示听这个，熏制小数进度与燃烧余量不广播防刷屏
DECLARE_DYNAMIC_MULTICAST_DELEGATE_OneParam(FOnLDSmokehouseStateChanged, ALDSmokehouse*, Smokehouse);

// ============================================================================
// 熏肉架（营地设施，食物保鲜链；末世生存对标《明日之后》
// 熏制加工玩法，只借玩法不抄素材）
// - 定位：三条保鲜线里「快而贵」的一条。晾晒架免费慢
//   （600 秒/件、怕雨暂停、干货腐败 0.1/游戏小时）；
//   地窖是仓储慢腐（×0.15~0.35、造价高、占 24 格）；
//   熏肉架烧木材换速度与最长保质期：50 秒/份（一天
//   20 分钟口径约 1 游戏小时，6 份并行满架约 50 秒全
//   成），成品熏肉建议腐败 0.05/游戏小时（干粮档下限，
//   约 62 天才入腐败档，长于肉干/鱼干，登记建议见
//   Docs/Smokehouse.md），饱食也高于干货。代价三重：
//   耗木材、造价/耐久量级更高、夜间冒烟有火光与肉香
//   引怪风险（见下）。适合猎获丰盛时赶在夜袭前把一批
//   生食快速转成远行口粮，不是日常免费保鲜。
// - 转化口径（实查物品表 Systems/LDItemTypes.cpp）：
//   RawMeat（生肉）/ RawFish（生鱼）-> SmokedMeat
//   （熏肉，新物品由主线在物品表登记，本类只引用
//   FName("SmokedMeat")），1:1 不增不减，生鱼熏后亦
//   归熏肉一件（不另设熏鱼，物品表只加一件）。6 个
//   挂位并行熏制（同晾晒架，挂上去的同时熏）。成品仓
//   上限 ReadyCapacity 12 件（= 两满架产出）；成品仓
//   满时熏成的份暂留挂位（进度钳满、占位不释放），取
//   走成品后自动入仓，不溢出不吞料。
// - 熏料：投 Wood（木材，物品表已有）作熏料，仓上限
//   FuelCapacityWood 6 根；每根 BurnSecondsPerWood
//   100 秒（= 两满架的熏制时长，满架每份摊约 0.17 根，
//   单挂一份也烧同样的 50 秒——攒满一架再点火最划算，
//   这是刻意的批量激励）。只在架上有未熏成挂肉时燃烧
//   （空架/全熏成自动停烧保柴，不白烧）；熏料烧完暂停
//   熏制、进度与挂肉保留不毁料，补柴自动继续；当前根
//   部分烧过的余量保留（同烛台口径），未动过的整根可
//   RemoveFuelWood 取回。
// - 雨天变慢不暂停（与晾晒架差异化）：普通雨
//   （ALDWeatherSystem::CurrentWeather == Rain）或酸雨
//   进行中（主角 ULDAcidRainComponent::IsAcidRaining，
//   两处都查同晾晒架）熏制速率 x RainSpeedFactor
//   （0.5，柴潮烟弱），但木材仍按正常速率烧——雨天
//   熏肉费柴一倍，玩家可自行决定等雨停。关卡无天气
//   系统时按无雨处理照常熏（不锁死设施，同晾晒架）。
//   沙尘暴/雾不影响。
// - 破损停工：耐久 <= BrokenHealthFraction（30%，同
//   鞣皮架/烛台破损线）时火膛开裂、暂停熏制且停烧
//   （进度/挂肉/熏料全保留），修理回破损线以上自动
//   恢复（定时器每拍现查耐久；集成方修理后也可调
//   RefreshPauseState 立即对齐，或走 RepairSmokehouse
//   回耐久）。挂肉/投柴/取货破损时照常。
// - 夜间烟火引怪（集成点，本类不改吸引系统）：正在
//   熏制时有火光+烟+肉香。ULDLightAttractionComponent
//   目前只扫篝火（烛台同类问题，见 LDCandleStand.h），
//   本类提供现成查询 GetSmokeAttractionBonusAt(位置)：
//   熏制中按距离衰减返回 0..AttractionBonus（0.20，
//   介于烛台 0.10 与篝火 0.30 之间——火光小但烟与肉
//   香飘得远，衰减外半径 1400cm 大于烛台 500cm），
//   未熏制恒 0。主线集成时在光源吸引组件照篝火缓存
//   同法加一列熏肉架扫描并取 max 不叠加（昼夜系数归
//   该组件）；OnSmokingChanged 可供即时刷新。火膛余烬
//   另有单个无阴影 PointLight（半径 700cm），只在
//   熏制中+玩家近距时显（见手机架构）。
// - 手机架构：不开 Tick。仅架上有未熏成挂肉时跑 5 秒
//   一拍（0.2Hz）定时器，首拍随机错峰；空架/全熏成
//   停表零轮询（只有成品待取也停表）。数值远距照常
//   推进（同晾晒架），距离裁剪只裁视觉（挂肉显隐颜色/
//   余烬光源，玩家远于 VisualCullDistance 不刷、靠近
//   补刷、交互强刷）。无粒子烟雾（正式烟效由蓝图按
//   OnSmokingChanged 做，默认均衡档不加粒子负载），
//   静默降级、不弹窗。
// - 建造接线（待主线集成）：继承 ALDBuildPiece，造价
//   BuildCosts() 石头 Stone x6（火膛）+ 木板 Plank x6
//   （架体）+ 废铁 Scrap x2（烟囱/火门）、耐久 200
//   （石木混合重件，高于鞣皮架 160、晾晒架 120）。
//   主线在建造构件表加 Smokehouse 行引用上述静态表、
//   PieceClass 显式指本类 C++ 路径；拆除守卫查
//   CanDemolish（挂肉或成品待取时拒绝拆除防吞料；架内
//   只剩熏料时可拆但熏料随架消失，拆除前集成方应提示
//   先 RemoveFuelWood 取回整根）；ghost 实形布局走
//   GetPlaceholderPartLayouts 共用表。
// - 占位视觉不是白膜：石台板底座走继承的 Mesh 组件
//   （蓝图指定正式网格则不覆盖，也保证自建件 HasMesh
//   为真不被通用占位盒覆盖，同晾晒架）；四立柱、横杆、
//   斜屋顶、烟囱、石火膛、侧挡板为引擎基础形染色拼装
//   常驻（灰黄低饱和末世色、火膛熏黑），正面敞口 6 块
//   挂肉随挂载数显隐（生肉暗红/生鱼灰蓝 -> 熏制中渐
//   深褐 -> 熏成深红褐，雨天半速染湿灰、破损灰褐，
//   默认档打开就能数清挂了几份），余烬块+光源熏制中
//   才显，柴堆随架内木材显隐，成品筐随成品仓显隐。
//   正式网格不染色（拼装件恒染色，同晾晒架口径）。
// - 交互命名与主角对齐：主角 ALDPlayerCharacter::
//   Interact() 射线命中 HitBox（Visibility 通道）后调
//   本类 Interact，与晾晒架/鞣皮架同签名同口径；战斗
//   按钮常驻、物品栏布局不受影响，反馈走 Toast Normal
//   不弹窗。
// ⚠️ 未编译验证（本机无 UE 环境），数值均为骨架值待真机手玩调。
// ============================================================================
UCLASS(Blueprintable)
class LASTDAWN_API ALDSmokehouse : public ALDBuildPiece
{
	GENERATED_BODY()
public:
	ALDSmokehouse();
	virtual void BeginPlay() override;
	virtual void EndPlay(const EEndPlayReason::Type EndPlayReason) override;

	// 建议建造造价（主线建造表行引用防漂移）：石头砌火膛、
	// 木板做架体、废铁做烟囱火门；Id 均实查物品表存在
	static TArray<FLDItemAmount> BuildCosts();
	// 建议耐久（与构造 MaxHealth 一致，主线建造表行用）
	static constexpr float SuggestedMaxHealth = 200.f;

	// 占位拼装布局表（石台板+四立柱+横杆+斜屋顶+烟囱+
	// 火膛+侧挡板，Cube 缩放口径）：本体构造期与建造
	// ghost 实形预览共用同一张表，预览形状与实放空架
	// 一致不漂移。不含挂肉/余烬/柴堆/成品筐（空架无此
	// 四者，预览与实放一致）。静态表只建一次，ghost 换
	// 构件时读表拼池内件、不新建 Actor。
	static const TArray<FLDPreviewPartLayout>& GetPlaceholderPartLayouts();

	// 拼装件（立柱/横杆/屋顶/烟囱/火膛/侧挡板，构造期按
	// 布局表定形、BeginPlay 挂 Cube 染色；底座走继承的
	// Mesh 组件不在此数组）
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Smokehouse")
	TArray<UStaticMeshComponent*> AssemblyParts;
	// 6 块挂肉（下标 = 挂位号，空位隐藏；颜色随原料/
	// 熏成/雨天/破损变，见 RefreshVisual）
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Smokehouse")
	TArray<UStaticMeshComponent*> MeatMeshes;
	// 火膛余烬块（熏制中才显，橙红占位；正式火效蓝图做）
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Smokehouse")
	UStaticMeshComponent* EmberMesh = nullptr;
	// 架侧柴堆（架内有木材时显示）
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Smokehouse")
	UStaticMeshComponent* FuelPileMesh = nullptr;
	// 成品筐（架底正面，成品仓非空时显示）
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Smokehouse")
	UStaticMeshComponent* BasketMesh = nullptr;
	// 火膛暖色小点光源（无阴影，熏制中+玩家近距才显）
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Smokehouse")
	UPointLightComponent* EmberLight = nullptr;
	// 交互/阻挡盒：Visibility 供 Interact 射线命中、Pawn 防穿架
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Smokehouse")
	UBoxComponent* HitBox = nullptr;

	// 存档对号标记：关卡预置填唯一值（Smokehouse_Camp_01）；
	// 留空则 BeginPlay 按落点坐标派生（自建件口径，见存档注释）
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Smokehouse")
	FName SmokehouseId = NAME_None;
	// 交互距离（cm，与主角 InteractRange 350、晾晒架对齐）
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Smokehouse",
		meta = (ClampMin = "0.0"))
	float InteractRange = 350.f;
	// 视觉刷新裁剪距离（cm）：玩家远于此不刷挂肉/余烬光
	// （熏制照常，靠近补刷；同晾晒架口径）
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Smokehouse",
		meta = (ClampMin = "0.0"))
	float VisualCullDistance = 6000.f;
	// 破损阈值（耐久比例）：<= 本值暂停熏制停烧、交互走
	// 修理分发（同鞣皮架/烛台 0.3 破损线）
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Smokehouse",
		meta = (ClampMin = "0.0", ClampMax = "1.0"))
	float BrokenHealthFraction = 0.3f;

	// 挂位数（并行熏制位；改此值须同步 MeatMeshes 构造数，
	// 构造固定建 6 块，超出部分无挂肉视觉但数值照常）
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Smokehouse|Recipe",
		meta = (ClampMin = "1"))
	int32 MaxSlots = 6;
	// 每份熏制秒数（50 秒约 1 游戏小时，见类注释；雨天
	// 半速时实际约 100 秒）
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Smokehouse|Recipe",
		meta = (ClampMin = "1.0"))
	float SmokeSecondsPerItem = 50.f;
	// 成品仓容量（件）：满仓时熏成份暂留挂位（见类注释）
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Smokehouse|Recipe",
		meta = (ClampMin = "1"))
	int32 ReadyCapacity = 12;
	// 熏制检查间隔（秒）：默认 5 秒 = 0.2Hz，手机低频口径
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Smokehouse|Recipe",
		meta = (ClampMin = "1.0"))
	float CheckIntervalSeconds = 5.f;
	// 雨天/酸雨熏制速率倍率（0.5 = 半速，木材照常烧；
	// 1 = 雨天无影响，0 = 雨天暂停退化为晾晒架口径）
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Smokehouse|Recipe",
		meta = (ClampMin = "0.0", ClampMax = "1.0"))
	float RainSpeedFactor = 0.5f;
	// 原料/成品物品 Id（RawMeat/RawFish 物品表已有；
	// SmokedMeat 为新物品，由主线在物品表登记，本类只
	// 引用 FName("SmokedMeat")，登记前取货入包会被物品
	// 表拒，集成顺序见 Docs/Smokehouse.md）
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Smokehouse|Recipe")
	FName RawMeatItemId = TEXT("RawMeat");
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Smokehouse|Recipe")
	FName RawFishItemId = TEXT("RawFish");
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Smokehouse|Recipe")
	FName SmokedMeatItemId = TEXT("SmokedMeat");

	// 熏料物品 Id：Wood 木材已登记物品表
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Smokehouse|Fuel")
	FName FuelItemId = TEXT("Wood");
	// 熏料仓上限（根，含当前根）：满仓 6 根连熏约 600 秒
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Smokehouse|Fuel",
		meta = (ClampMin = "1"))
	int32 FuelCapacityWood = 6;
	// 每根木材燃烧秒数（100 秒 = 两满架熏制时长，见类注释）
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Smokehouse|Fuel",
		meta = (ClampMin = "1.0"))
	float BurnSecondsPerWood = 100.f;

	// 余烬点光源强度（骨架值：烛台 320/半径 450，火膛
	// 略大压到 500/700；真机夜景手玩后调）
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Smokehouse|Light",
		meta = (ClampMin = "0.0"))
	float LightIntensity = 500.f;
	// 余烬点光源衰减半径（cm）：约 7m，远小于篝火 1600cm
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Smokehouse|Light",
		meta = (ClampMin = "0.0"))
	float LightRadius = 700.f;
	// 夜间烟火吸引加成上限（熏制中+满额距离内，感知
	// 倍率 = 1 + 此值 x 距离衰减；0.20 介于烛台/篝火
	// 之间，见类注释集成点）
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Smokehouse|Light",
		meta = (ClampMin = "0.0", ClampMax = "1.0"))
	float AttractionBonus = 0.20f;
	// 吸引满额半径（cm）：此内加成满额（贴着烟火最显眼）
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Smokehouse|Light",
		meta = (ClampMin = "0.0"))
	float AttractionFullRadius = 300.f;
	// 吸引衰减外半径（cm）：此外加成为 0（烟与肉香飘得
	// 比火光远，外半径大于光照半径；须大于 FullRadius，
	// 填反时钳到满额半径+1 防除零）
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Smokehouse|Light",
		meta = (ClampMin = "0.0"))
	float AttractionOuterRadius = 1400.f;

	UPROPERTY(BlueprintAssignable, Category = "Smokehouse")
	FOnLDSmokehouseInteractRequested OnSmokehouseInteractRequested;
	UPROPERTY(BlueprintAssignable, Category = "Smokehouse")
	FOnLDSmokehouseMeatLoaded OnMeatLoaded;
	UPROPERTY(BlueprintAssignable, Category = "Smokehouse")
	FOnLDSmokehouseFuelAdded OnFuelAdded;
	UPROPERTY(BlueprintAssignable, Category = "Smokehouse")
	FOnLDSmokehouseSmokedMeatTaken OnSmokedMeatTaken;
	UPROPERTY(BlueprintAssignable, Category = "Smokehouse")
	FOnLDSmokehouseSmokedMeatFinished OnSmokedMeatFinished;
	UPROPERTY(BlueprintAssignable, Category = "Smokehouse")
	FOnLDSmokehouseSmokingChanged OnSmokingChanged;
	UPROPERTY(BlueprintAssignable, Category = "Smokehouse")
	FOnLDSmokehouseWeatherSlowedChanged OnWeatherSlowedChanged;
	UPROPERTY(BlueprintAssignable, Category = "Smokehouse")
	FOnLDSmokehouseStateChanged OnSmokehouseStateChanged;

	// 统一交互入口（主角 Interact 射线命中本架时调用，与
	// 晾晒架同签名；Interactor 传空按玩家 Pawn 算距离）。
	// 距离内且有监听时广播 OnSmokehouseInteractRequested
	// 返回 true（集成方按修理/取货/投柴/挂肉优先级分发，
	// 见委托注释）；超距/无监听返回 false 无动作，状态
	// 看 GetStatusText。
	UFUNCTION(BlueprintCallable, Category = "Smokehouse|Interact")
	bool Interact(AActor* Interactor);
	// HUD 状态行（中文，与集成方分发优先级一致：破损
	// 修理 > 取货 > 缺柴投柴 > 挂肉 > 熏制中；雨天半速
	// 明说）；文案暂为中文直写，未接本地化表
	UFUNCTION(BlueprintPure, Category = "Smokehouse|Interact")
	FText GetStatusText() const;
	// HUD 交互提示（与 GetStatusText 同文案，方便主角按
	// 既有建造件 GetInteractPrompt 命名统一调用）
	UFUNCTION(BlueprintPure, Category = "Smokehouse|Interact")
	FText GetInteractPrompt() const { return GetStatusText(); }

	// 挂肉一份：InputItemId 只认 RawMeatItemId/RawFishItemId，
	// 有空挂位时挂上并启动定时器返回 true；满架/未知 Id
	// 返回 false 不改状态。本函数不扣背包，集成方先查
	// 原料数、扣包后调用，调用失败把原料退回背包。雨天/
	// 破损/无柴可挂（挂上等条件齐）。成功挂肉标脏。
	UFUNCTION(BlueprintCallable, Category = "Smokehouse")
	bool TryLoadItem(FName InputItemId, AActor* Interactor);
	// 投柴：实际加入 min(Count, 熏料仓空位) 根木材，返回
	// 实际加入数（0 = 满仓/Count<=0）。本函数不扣背包，
	// 集成方按返回值扣 Wood（先查背包数与
	// GetFreeFuelCapacity 取小再调，返回值即应扣数，不
	// 吞不多扣）。熏制中可投（续柴不断火）；破损时可投
	// 但不烧。成功投柴标脏。
	UFUNCTION(BlueprintCallable, Category = "Smokehouse")
	int32 AddFuelWood(int32 Count, AActor* Interactor = nullptr);
	// 取回整根木材：最多取 MaxWood 根，返回实际取回数。
	// 部分烧过的当前根取不回（余量只能烧完），未动过的
	// 整根（含刚投未烧的当前根）可取；取空熏料时熏制
	// 随之停（OnSmokingChanged 广播）。本函数不入包，
	// 集成方拿到返回值后 AddItem(FuelItemId, 返回值)；
	// 入包溢出处理归集成方。成功取回标脏。
	UFUNCTION(BlueprintCallable, Category = "Smokehouse")
	int32 RemoveFuelWood(int32 MaxWood);
	// 取货：实际取走 min(成品仓, Count) 件熏肉并从仓内
	// 扣除，返回实际取出数（仓空/Count<=0 返回 0，满包
	// 时集成方传 CapacityFor(SmokedMeatItemId) 结果 0 即
	// 不吞货、剩余留架）。本函数不入包，集成方拿到返回
	// 值后 AddItem(SmokedMeatItemId, 返回值)；万一入包
	// 仍有剩余，把剩余经 AddReadySmokedMeat 退回成品仓。
	// 取货后自动把暂留挂位的熏成份入仓。成功取走标脏。
	UFUNCTION(BlueprintCallable, Category = "Smokehouse")
	int32 TakeSmokedMeat(int32 Count, AActor* Interactor = nullptr);
	// 往成品仓加货（入包剩余退回/调试注货）：钳到成品仓
	// 容量，返回实际加入件数
	UFUNCTION(BlueprintCallable, Category = "Smokehouse")
	int32 AddReadySmokedMeat(int32 Units);
	// 修理回耐久（同温室 RepairGreenhouse/地窖
	// RepairCellar 形态）：Health += Amount 钳到上限，
	// 返回实际修复量；修回破损线以上熏制立即恢复判定
	// （有肉有柴即复燃）。本函数不扣材料，集成方按建造
	// 修理造价公式扣料后调用（自建架也可走建造组件
	// RepairPiece/RepairActorPiece，修后调
	// RefreshPauseState 对齐）。成功修理标脏。
	UFUNCTION(BlueprintCallable, Category = "Smokehouse")
	float RepairSmokehouse(float Amount);
	// 快进模拟若干真实秒（按检查间隔分步）：离线结算/
	// 调试/自动化验证用。bIgnorePauses=false 时按当前
	// 雨天半速/破损/缺柴状态推进（与定时器口径一致）；
	// true 时假定晴天完好推进（熏料仍真实消耗）。
	UFUNCTION(BlueprintCallable, Category = "Smokehouse")
	void SimulateSeconds(float Seconds, bool bIgnorePauses = false);
	// 立即重查暂停/半速状态（天气+破损+熏料）并刷视觉：
	// 集成方修理/打坏本架后调用可即时恢复/停工，不必等
	// 下一拍；不调也行，定时器每拍现查。返回当前是否
	// 正在熏制。
	UFUNCTION(BlueprintCallable, Category = "Smokehouse")
	bool RefreshPauseState();

	UFUNCTION(BlueprintPure, Category = "Smokehouse")
	int32 GetOccupiedSlots() const;
	// 还能再挂几份（集成方挂肉前判定/提示用）
	UFUNCTION(BlueprintPure, Category = "Smokehouse")
	int32 GetFreeSlots() const;
	// 成品仓熏肉待取件数
	UFUNCTION(BlueprintPure, Category = "Smokehouse")
	int32 GetReadyCount() const { return ReadySmokedMeatCount; }
	// 某挂位剩余秒数（空位/越界返回 -1，0 = 熏成暂留挂位；
	// 雨天半速/缺柴暂停时实际等待长于此值）
	UFUNCTION(BlueprintPure, Category = "Smokehouse")
	float GetSlotRemainingSeconds(int32 SlotIndex) const;
	// 某挂位熏制进度 0..1（空位/越界返回 0）
	UFUNCTION(BlueprintPure, Category = "Smokehouse")
	float GetSlotProgress01(int32 SlotIndex) const;
	// 架内木材总根数（含当前根）
	UFUNCTION(BlueprintPure, Category = "Smokehouse")
	int32 GetFuelWoodCount() const { return FuelWoodCount; }
	// 熏料仓还能再投几根（集成方投柴前判定/提示用）
	UFUNCTION(BlueprintPure, Category = "Smokehouse")
	int32 GetFreeFuelCapacity() const;
	// 可取回的整根数（部分烧过的当前根不计，见 RemoveFuelWood）
	UFUNCTION(BlueprintPure, Category = "Smokehouse")
	int32 GetRemovableFuelWood() const;
	// 当前根剩余燃烧秒数（空仓恒 0）
	UFUNCTION(BlueprintPure, Category = "Smokehouse")
	float GetCurrentWoodRemainingSeconds() const
	{
		return CurrentWoodRemainingSeconds;
	}
	// 架内熏料总可燃秒数（当前根余量 + 整根 x 每根秒数）
	UFUNCTION(BlueprintPure, Category = "Smokehouse")
	float GetTotalFuelSecondsRemaining() const;
	// 架体是否破损（耐久 <= 破损线；现查耐久，修理后即恢复）
	UFUNCTION(BlueprintPure, Category = "Smokehouse")
	bool IsBroken() const;
	// 是否正被雨天/酸雨半速（缓存值，定时器/交互/挂肉时刷新）
	UFUNCTION(BlueprintPure, Category = "Smokehouse")
	bool IsWeatherSlowed() const { return bWeatherSlowed; }
	// 是否正在冒烟熏制（有未熏成挂肉 + 有柴 + 未破损；
	// 缓存值随状态变化刷新，夜间引怪/光源集成查这个）
	UFUNCTION(BlueprintPure, Category = "Smokehouse")
	bool IsSmoking() const { return bSmoking; }
	// 夜间烟火吸引加成（供光源吸引组件集成时调用，见类
	// 注释）：未熏制恒 0；熏制中按 Location 与本架的
	// 水平距离在 AttractionFullRadius..AttractionOuterRadius
	// 间线性衰减，返回 AttractionBonus x 衰减系数（满额
	// 0.20）。昼夜系数/与篝火手电的叠加封顶归吸引组件，
	// 本函数只报本架这一座的原始加成；多座集成方取 max
	// 不叠加。
	UFUNCTION(BlueprintPure, Category = "Smokehouse|Light")
	float GetSmokeAttractionBonusAt(const FVector& Location) const;
	// 拆除守卫：挂位与成品仓皆空才可拆（建造组件
	// CanDemolishPiece 查，挂肉/待取时拒绝拆除防吞料；
	// 只剩熏料时可拆但熏料随架消失，见类注释）
	UFUNCTION(BlueprintPure, Category = "Smokehouse")
	bool CanDemolish() const
	{
		return GetOccupiedSlots() <= 0 && ReadySmokedMeatCount <= 0;
	}
	// 拆除被拒中文原因（可拆时为空串，集成方 Toast 直用）
	UFUNCTION(BlueprintPure, Category = "Smokehouse")
	FString GetDemolishBlockReason() const;

	// 存档导出/导入（结构与未接入说明见 FLDSmokehouseSave
	// 注释，待集成升版预计 v41）。ApplySave 不广播挂肉/
	// 投柴/取货/状态事件，只恢复挂位/熏料/成品/耐久+
	// 重启定时器+刷视觉；SmokehouseId 以本架配置/派生
	// 为准不被存档覆盖，Location/Rotation 不传送（落点
	// 以建造重生/关卡为准）。须在 BeginPlay 之后调用
	// （占位视觉在 BeginPlay 落地）。
	FLDSmokehouseSave ExportSave() const;
	void ApplySave(const FLDSmokehouseSave& Data);

private:
	// 单个挂位运行态（与存档结构同字段，运行期另判熏成
	// 暂留：ProgressSeconds >= SmokeSecondsPerItem 即熏成
	// 待入仓，不另设标志防两处状态漂移）
	struct FLDSmokehouseSlotState
	{
		FName InputItemId = NAME_None;
		float ProgressSeconds = 0.f;
		bool IsOccupied() const { return !InputItemId.IsNone(); }
	};

	// 原料是否可挂（只认生肉/生鱼，未知 Id 拒挂）
	bool IsValidInput(FName InputItemId) const
	{
		return InputItemId == RawMeatItemId || InputItemId == RawFishItemId;
	}
	// 是否有未熏成的挂肉（定时器/燃烧/熏制判定共用）
	bool HasUnfinishedSlots() const;
	// 把熏成暂留挂位的份尽量入成品仓（取货/每拍调用）；
	// 入仓成功的挂位清空。返回入仓件数
	int32 CollectFinishedToReady();
	// 现查雨天/酸雨半速（查天气系统 + 主角酸雨组件），
	// 不改缓存不广播
	bool QueryWeatherSlowed();
	// 刷新半速+熏制缓存，翻转时按 bBroadcast 广播
	// OnWeatherSlowedChanged/OnSmokingChanged。返回当前
	// 是否正在熏制
	bool RefreshStateCache(bool bBroadcast);
	// 解析关卡天气系统（弱引用缓存，同晾晒架口径；找不到
	// 返回 nullptr 按无雨处理，见类注释）
	ALDWeatherSystem* ResolveWeather();
	// 燃烧熏料 Seconds 秒（当前根烧完滚下一根，全部烧完
	// 仓空）：调用方保证 Seconds <= 总可燃秒数
	void BurnFuel(float Seconds);

	// 熏制定时器一拍：刷新状态缓存、推进 StepSmoking 并
	// 按距离裁剪刷视觉；无未熏成挂肉后停表（零轮询）
	void SmokingCheck();
	// 推进 DeltaSeconds 的熏制（定时器与 SimulateSeconds
	// 共用，保证两条路径口径一致）：破损/缺柴时只尝试
	// 入仓暂留份、不涨进度不烧柴；雨天半速进度但柴照
	// 烧；熏料中途烧完只推进有柴的那段。熏成广播不标脏
	// （见存档注释）
	void StepSmoking(float DeltaSeconds, bool bIgnorePauses);
	// 按未熏成挂肉启停 5 秒定时器（无未熏成零轮询；暂停
	// 期间保持跑表查补柴/修理恢复）
	void RefreshTimer();
	// 占位拼装落地：未指定正式网格的组件挂引擎 Cube 并
	// 染色（BeginPlay 一次；底座 Mesh 正式网格不动）
	void EnsurePlaceholderVisuals();
	// 按挂位/成品仓/熏料/熏制/玩家距离刷挂肉显隐颜色+
	// 余烬光源+柴堆+成品筐显隐（交互/存取/近距定时器调用）
	void RefreshVisual();
	// 占位色写入（动态材质实例 Color/BaseColor/Tint 同名
	// 参数，与晾晒架占位色同口径；无 MID 时静默）
	void ApplyPlaceholderTint(UMaterialInstanceDynamic*& Mid,
		UStaticMeshComponent* MeshComp, const FLinearColor& Color);

	TArray<FLDSmokehouseSlotState> Slots;
	int32 FuelWoodCount = 0;
	float CurrentWoodRemainingSeconds = 0.f;
	int32 ReadySmokedMeatCount = 0;
	bool bWeatherSlowed = false;
	// 熏制状态缓存（翻转判定/IsSmoking 查询用）
	bool bSmoking = false;
	// 天气系统弱引用缓存（关卡单例，只在失效时全图找一次）
	TWeakObjectPtr<ALDWeatherSystem> Weather;
	// 占位动态材质（仅占位件创建；UPROPERTY 防 GC）。拼装件
	// 数组与布局表同序对应（底座 Mesh/余烬/柴堆/成品筐各一份）
	UPROPERTY(Transient)
	UMaterialInstanceDynamic* BaseTintMaterial = nullptr;
	UPROPERTY(Transient)
	TArray<UMaterialInstanceDynamic*> AssemblyTintMaterials;
	UPROPERTY(Transient)
	TArray<UMaterialInstanceDynamic*> MeatTintMaterials;
	UPROPERTY(Transient)
	UMaterialInstanceDynamic* EmberTintMaterial = nullptr;
	UPROPERTY(Transient)
	UMaterialInstanceDynamic* FuelPileTintMaterial = nullptr;
	UPROPERTY(Transient)
	UMaterialInstanceDynamic* BasketTintMaterial = nullptr;

	FTimerHandle SmokingTimer;
};

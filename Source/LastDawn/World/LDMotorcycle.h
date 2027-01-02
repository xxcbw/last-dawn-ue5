#pragma once
#include "CoreMinimal.h"
#include "UObject/SoftObjectPtr.h"
#include "GameFramework/Actor.h"
#include "LDMotorcycle.generated.h"

class UBoxComponent;
class USceneComponent;
class UStaticMesh;
class UStaticMeshComponent;
class UMaterialInstanceDynamic;
class USpringArmComponent;
class UCameraComponent;
class USkeletalMeshComponent;
class ALDMotorcycle;

// 摩托车存档（纯数据，无 UObject 引用）。本类不直接改存档系统，
// 集成方接线约定：
// - FLDWorldSaveData 新增 TArray<FLDMotorcycleSaveData> Motorcycles
//   （或单台字段），存档版本 +1 并做旧档迁移（旧档无此段时摩托
//   保持关卡初始状态，绝不重置已骑走的车——同伙伴犬/净水器口径）；
// - 收集：存档捕获世界状态处 GetAllActorsOfClass(ALDMotorcycle)，
//   逐台 ExportState() 落盘（MotorcycleId 对号，多台不串）；
// - 恢复：仅当读入版本 >= 新增版本才按 MotorcycleId 对号
//   ImportState()；关卡无此 Id 的车（玩家把车骑到别处存的档在
//   新关卡读）由集成方决定是否按存档位置 Spawn，本类不负责。
// - 燃料/耐久的小数变化不要求标脏（行驶中持续变，标脏会让自动
//   存周期写盘，手机 IO 口径同净水器过滤进度），靠下一次存档
//   捕获当刻值；上/下车、加油、受击损坏由集成方按需标脏。
USTRUCT(BlueprintType)
struct LASTDAWN_API FLDMotorcycleSaveData
{
	GENERATED_BODY()
	UPROPERTY() FName MotorcycleId = NAME_None;
	UPROPERTY() FVector Location = FVector::ZeroVector;
	// 只存 Yaw：车身 Pitch/Roll 由贴地与侧倾实时算，不落盘
	UPROPERTY() float YawDegrees = 0.f;
	UPROPERTY() float Fuel = 0.f;   // 0~100
	UPROPERTY() float Health = 0.f; // 0~MaxHealth，<=0 为报废态
};

// 上/下车广播（集成方接 HUD/相机/输入切换，见类注释「集成约定」）
DECLARE_DYNAMIC_MULTICAST_DELEGATE_ThreeParams(FOnLDMotorcycleMountedChanged,
	ALDMotorcycle*, Motorcycle, AActor*, Rider, bool, bMounted);
// 燃料变化（加油/熄火/低油量跨阈值时广播；行驶中逐帧消耗不广播
// 防刷屏，HUD 油量条骑乘时直接读 GetFuel01() 刷新即可）
DECLARE_DYNAMIC_MULTICAST_DELEGATE_TwoParams(FOnLDMotorcycleFuelChanged,
	ALDMotorcycle*, Motorcycle, float, Fuel);
// 耐久变化（受击/维修时广播；冒烟/报废状态看 IsSmoking/IsWrecked）
DECLARE_DYNAMIC_MULTICAST_DELEGATE_TwoParams(FOnLDMotorcycleHealthChanged,
	ALDMotorcycle*, Motorcycle, float, Health);
// 中文短句反馈（「没油了」「摩托车报废了」等），集成方转 Toast
DECLARE_DYNAMIC_MULTICAST_DELEGATE_OneParam(FOnLDMotorcycleMessage, FText, Message);

// ============================================================================
// 摩托车载具（2027-01-01 新增）：末世代步工具，街机运动学驾驶。
//
// 定位与口径：
// - 不用 Chaos Vehicles（重载、调参面大、移动端包体与帧耗都不
//   划算）：AActor + 盒碰撞根 + 运动学积分（油门/刹车改标量
//   速度、转向改 Yaw、单条向下射线贴地），无刚体模拟、无车轮
//   悬挂求解。撞墙靠 SetActorLocation 的 Sweep 阻挡+速度衰减
//   兜底，不做真实碰撞响应（不弹跳、不翻车）。
// - 手机架构：默认关 Tick。仅骑乘中（及下车后滑行未停的短暂
//   期间）开 Tick 做驾驶积分；无人骑乘且静止即关 Tick 远距
//   休眠，零常驻开销。驾驶 Tick 内每帧只做一次短射线贴地 +
//   一次 Sweep 位移，均衡档（默认 1920×864~2218×1024 动态）
//   不涨负载；占位网格不投阴影（阴影预算留给建筑/角色）。
// - 燃料 0~100：行驶按油门负载消耗，无油熄火（油门无效、靠
//   惯性滑停，刹车仍可用）；AddFuel 返回实际加量，主角
//   TryRefuelMotorcycle 据此扣汽油桶（本类不直接碰背包，
//   同净水器不扣包口径）。
// - 耐久 Health：受击扣耐久，低于冒烟阈值置冒烟标记（只置
//   状态+广播，不做粒子重载；集成方/蓝图按 IsSmoking() 挂
//   低成本烟雾或改材质），归零报废：不能上车/启动，骑乘中
//   报废自动下车。维修接口 Repair 返回实际修复量（集成方扣
//   废铁等材料后调用，同加油口径）。
//
// 外观：正式网格已落盘（2027-01-01 摩托网格线，
// AssetManifest 第 14 节）：Poly Pizza「Cartoony Purple
// Motorcycle」by AliceCassie，CC0 1.0，单网格约 1500 三角面、
// 3 平色材质槽无贴图，源文件
// Content/_ThirdParty/PolyPizza_Motorcycle/SM_Motorcycle.glb
// （紫色材质已在文件内改末世橄榄锈/深灰褐，几何未动）。
// VehicleMesh 软引用约定路径
// /Game/Vehicles/Imported/Motorcycle/SM_Motorcycle，导入走
// import_cc0_assets.py 的 PolyPizza_Motorcycle 规则（类别
// Vehicles）。原模型约 1.04m 长、车头朝 glTF -Z、原点近地面
// 中心，运行时 ResolveVisual 按包围盒归一化车长至
// VehicleMeshTargetLengthCm 并贴地居中（同掉落物/野生动物
// 软引用+包围盒归一化+失败回退口径）；UE 导入后车头应朝
// Actor +X，若编辑器核对发现朝向不符改
// VehicleMeshYawOffsetDegrees（180/±90）即可，不用重导。
// 加载不到（未导入/未进包）回退引擎基础形拼装占位（车身/
// 油箱/座椅/前后轮/前叉，锈褐+橄榄灰末世色，非白膜）并打
// Warning；蓝图子类自带网格时以蓝图为准、不被软引用覆盖
// 也不做归一化（BeginPlay 只在 Mesh 为空时装软引用）。
//
// 集成状态（集成批已接通 1/3/5；2027-01-01 完善批接通
// 2 的相机/骑姿与 4 的加油扣物）：
// 1. 【已接】主角 Interact 射线命中本车调 Interact(this)，
//    近距兜底同 NPC/犬口径谁近处理谁、防隔墙；骑乘中按
//    Interact 直接下车。距离校验在本类内（InteractRange
//    350），集成方不用重复判。
// 2. 上车时本类已做通用处理：骑手 Attach 到 SeatPoint、
//    ACharacter 的 CharacterMovement DisableMovement（先清
//    速度）、关骑手 Actor 碰撞（防胶囊与车盒互推）；下车时
//    全部恢复并在左/右/车后候选位里挑不卡地形的落点。
//    【已接】HUD 绑 OnMountedChanged 显隐驾驶按钮、消息转
//    Toast。【已接·完善批】载具相机 RideCameraBoom+
//    RideCamera：玩家骑手上车 SetViewTargetWithBlend 切到
//    本车、下车切回骑手 Pawn；臂长 680（步行 420 拉远）、
//    FOV 95 横屏广角，触屏拖动视角仍走 TouchLook 改
//    Controller 旋转、本类驾驶 Tick 内把该旋转同步给相机
//    臂（车非 Pawn，SpringArm 的 bUsePawnControlRotation
//    对它不生效，故手动同步，一帧一次旋转赋值零渲染增载；
//    均衡档不新增任何渲染目标/后处理）。【已接·完善批】
//    程序化骑姿：上车把骑手骨骼网格相对变换前倾+微移贴合
//    座位（原变换存下、下车原样恢复），无正式骑乘动画资产
//    前的近似，待 AnimBP 骑乘状态机替换（届时关
//    bUseProceduralRiderPose）。【待做】收武器或禁攻击。
// 3. 【已接】HUD 骑乘时常驻显示「油门」「刹车」「下车」
//    「加油」四键（次级钮列左侧一列、不进收纳盒），转向
//    复用左摇杆 X 轴，NativeTick 逐帧读按住状态调
//    SetDriveInput；下车键调 TryDismount()。【已接·油量条
//    批】油量/耐久小条在驾驶钮列正上方（右缘对齐钮列、
//    向左展开，不压战斗钮与底中物品栏），仅骑乘显示、
//    下车隐藏；刷新走既有 HUD 10Hz 脏轮询（仅骑乘期读
//    本车数值）+ OnFuelChanged/OnHealthChanged 事件即刷，
//    无新增 Tick/定时器；低油（<=LowFuelThreshold）/低
//    耐久（<=冒烟阈值）条与标签变锈橙，不弹窗。
// 4. 【已接·完善批】加油：HUD「加油」钮调主角
//    TryRefuelMotorcycle，本类只出 FuelPerGasCan（40 点/
//    桶）与 AddFuel 返回值，扣物在主角侧（满油/无汽油桶
//    不扣、PlayUIError+Toast，见 LDPlayerCharacter）。
//    【已接·维修批】维修：步行近受损车时 HUD 在油门钮槽
//    显示「维修×N」钮（与驾驶钮互斥），报废车按 Interact
//    亦直达维修；扣废铁（LDItems::ScrapItemId）在主角
//    TryRepairMotorcycle，本类只出计价 GetRepairScrapCost
//    （耐久缺口比例 × RepairScrapForFullHealth 向上取整、
//    受损至少 1）与 Repair 返回值。口径定版：报废车可修
//    回满耐久恢复可用（不做不可修死车）；材料不足整单
//    不修、不部分修复，失败 PlayUIError+Toast 报需/有。
// 6. 【已接·死亡边界批】骑乘中死亡：主角绑生存组件
//    OnDeath 立即 TryDismount(bInstantCamera=true)——解除
//    附着/恢复移动碰撞、落车侧地面、ViewTarget 瞬切回
//    主角（不走 0.35s 混合，防死亡界面暂停冻结混合、
//    重生传送后相机从车位扫到营地）；HUD 驾驶钮/油量条
//    随 OnMountedChanged 隐藏，10Hz 轮询再对账兜底漏
//    广播。GameMode::RespawnAtCamp 的下车循环保留为
//    兜底（尸体存档/漏绑时）并同走瞬切。车留死亡地点
//    滑行停稳，不随重生传送。
// 5. 【已接】存档 v16 WorldData.Motorcycles 按 MotorcycleId
//    对号（与辐射同一次升版，旧档跳过；档里有而关卡无此 Id
//    不自动 Spawn）。关卡已幂等摆 Motorcycle_Camp_01 于营地
//    南门内侧（create_main_level.py MOTORCYCLE_PLACEMENTS +
//    校验 + 重建保留）；留空 Id 则 BeginPlay 按落点坐标派生。
// 7. 【已接·摩托伤害批】骑乘坠落 + 高速碰撞 + 撞感染者：
//    探不到地面（或地面目标低于车身超过 AirborneGroundDropCm）
//    不再悬停，车进入腾空态在既有驾驶 Tick 内做重力积分
//    （无新增 Tick/定时器；腾空期油门/刹车/转向不生效、水平
//    速度保持），落地按「顶点落差与落地速度等效高度较大者」
//    结算，数值与主角步行坠落同口径（安全 350cm、超高
//    0.09/cm、涉水折扣同档）。骑手伤害由本类直接经骑手
//    ULDDamageReceiverComponent 结算（不走委托等集成层接线：
//    本类本就直接附着/禁用骑手移动与碰撞，且只有直走受击
//    组件才能原样复用 Fall 类型的护甲不减/出血骰/坠落死因
//    与伤势组件骨折骰；委托只留蓝图表现事件
//    ReceiveFallLanded/ReceiveCrashImpact 给音效/震屏）。
//    撞墙按「速度沿撞击法线分量」（接近速度）分档：低速刮擦
//    零伤、高速骑手+车辆双扣（护甲对碰撞伤正常减伤，与坠落
//    区分），冷却防连续帧重复结算；撞感染者只伤感染者
//    （Boss 除外、不伤骑手），Instigator 记骑手保击杀参与。
//    上车/读档落位后 ImpactGraceSeconds 内不结算、腾空段在
//    宽限期内开始的整段坠落免结算，快速旅行骑乘中本就禁止
//    （LDFastTravelWidget），外部传送靠单帧 Z 跳变检测清跟踪。
//    车辆耐久沿用既有 Health（已进存档 v16），本批不新增
//    存档字段、不升存档版本；腾空状态为瞬时量不落盘。
//    数值表/集成点/未验项见 Docs/Motorcycle.md。
// ⚠️ 未编译验证（本机无 UE 环境），数值均为骨架值待真机手玩调。
// ============================================================================
UCLASS(Blueprintable)
class LASTDAWN_API ALDMotorcycle : public AActor
{
	GENERATED_BODY()
public:
	ALDMotorcycle();
	virtual void BeginPlay() override;
	virtual void EndPlay(const EEndPlayReason::Type EndPlayReason) override;
	// 仅骑乘/滑行时开启（见类注释），做驾驶积分+贴地+侧倾
	virtual void Tick(float DeltaSeconds) override;
	// 武器/陷阱等通用伤害入口：转 ApplyVehicleDamage，
	// 返回实际扣除的耐久（报废后返回 0）
	virtual float TakeDamage(float DamageAmount,
		struct FDamageEvent const& DamageEvent,
		class AController* EventInstigator, AActor* DamageCauser) override;

	// 碰撞根：盒体罩车身，Visibility 供 Interact 射线、Pawn
	// 防穿车、WorldDynamic 供 Sweep 撞墙判定（见 cpp 通道表）
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Motorcycle")
	UBoxComponent* CollisionBox = nullptr;
	// 视觉根（正式网格+占位组都挂这里，转向侧倾只转它，
	// 不倾碰撞根/座位；相对位置 -55Z 使子件按地面原点设计）
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Motorcycle")
	USceneComponent* VisualRoot = nullptr;
	// 正式网格位（软引用 VehicleMesh 装这里；占位拼装时为空）
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Motorcycle")
	UStaticMeshComponent* Mesh = nullptr;
	// 座位附着点（骑手 Attach 到此；蓝图可微调位置对齐座椅）
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Motorcycle")
	USceneComponent* SeatPoint = nullptr;
	// 载具相机臂+相机（完善批）：仅玩家骑乘期间启用并作为
	// ViewTarget（见类注释第 2 点）；无人骑乘时臂 Tick 关、
	// 相机不激活，零常驻开销。臂挂碰撞根、相对高 85（枢轴
	// 离地约 140），碰撞探针走 Camera 通道（车盒不挡该
	// 通道、骑手碰撞已关，不会自撞缩臂）
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Motorcycle|Camera")
	USpringArmComponent* RideCameraBoom = nullptr;
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Motorcycle|Camera")
	UCameraComponent* RideCamera = nullptr;
	// 占位拼装件（正式网格生效时整组隐藏；无碰撞不投阴影）
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Motorcycle")
	UStaticMeshComponent* PlaceholderBody = nullptr;
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Motorcycle")
	UStaticMeshComponent* PlaceholderTank = nullptr;
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Motorcycle")
	UStaticMeshComponent* PlaceholderSeat = nullptr;
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Motorcycle")
	UStaticMeshComponent* PlaceholderFrontWheel = nullptr;
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Motorcycle")
	UStaticMeshComponent* PlaceholderRearWheel = nullptr;
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Motorcycle")
	UStaticMeshComponent* PlaceholderFork = nullptr;

	// 存档对号标记：关卡预置填唯一值；留空按落点派生（见类注释）
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Motorcycle")
	FName MotorcycleId = NAME_None;
	// 交互距离（cm，与主角 InteractRange 350 对齐）
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Motorcycle",
		meta = (ClampMin = "0.0"))
	float InteractRange = 350.f;
	// 正式摩托网格软引用（素材已落盘，约定路径见类注释；
	// 蓝图/关卡实例可改指实际导入资产）
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Motorcycle|Visual")
	TSoftObjectPtr<UStaticMesh> VehicleMesh;
	// 正式网格归一化目标车长（cm）：ResolveVisual 按导入
	// 包围盒水平最大边缩放至此长并贴地居中，不猜导入单位；
	// 205 约等于碰撞盒长 190 + 前后轮各探出少许，缩放后
	// 车高约 96、座面约 80（SeatPoint 座高 90/骑姿偏移
	// 不动，待编辑器/真机目视校）。<=0 时不归一化、原样
	// 使用导入尺寸（蓝图已手工调好缩放时用）
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Motorcycle|Visual",
		meta = (ClampMin = "0.0", ClampMax = "400.0"))
	float VehicleMeshTargetLengthCm = 205.f;
	// 正式网格朝向校正（度，绕 Z）：默认 0 预期导入后车头
	// 朝 Actor +X（源 GLB 车头朝 glTF -Z）；编辑器核对若
	// 车头朝 -X 填 180、朝 ±Y 填 ∓90。归一化居中偏移随
	// 此角一并旋转，改角不偏心
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Motorcycle|Visual",
		meta = (ClampMin = "-180.0", ClampMax = "180.0"))
	float VehicleMeshYawOffsetDegrees = 0.f;

	// —— 燃料/耐久（骨架值待真机调）——
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Motorcycle|Fuel",
		meta = (ClampMin = "0.0", ClampMax = "100.0"))
	float InitialFuel = 35.f; // 预置车半箱偏少，逼玩家找油
	// 满油门消耗（点/秒）：满箱 100 点约 3 分钟全速，巡航更久
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Motorcycle|Fuel",
		meta = (ClampMin = "0.0"))
	float FuelConsumePerSec = 0.55f;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Motorcycle|Fuel",
		meta = (ClampMin = "0.0", ClampMax = "100.0"))
	float LowFuelThreshold = 15.f; // 低于此广播一次低油量提醒
	// 一桶汽油（物品 GasCan）加的油量点数：40 点约满油门
	// 73 秒/巡航更久，两桶半满箱；扣物逻辑在主角
	// TryRefuelMotorcycle（满油/无桶不扣），本类只认数值
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Motorcycle|Fuel",
		meta = (ClampMin = "1.0", ClampMax = "100.0"))
	float FuelPerGasCan = 40.f;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Motorcycle|Health",
		meta = (ClampMin = "1.0"))
	float MaxHealth = 300.f;
	// 冒烟阈值（耐久比例）：低于此置冒烟标记（见类注释）
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Motorcycle|Health",
		meta = (ClampMin = "0.0", ClampMax = "1.0"))
	float SmokingHealthFraction = 0.35f;
	// 维修计价基数：耐久从 0 修满需废铁数（报废车全价）。
	// 实际造价 = ceil(缺口比例 × 本值)，受损至少 1、满耐久
	// 0（见 GetRepairScrapCost）；扣物在主角
	// TryRepairMotorcycle，材料不足整单不修。12 块废铁约
	// 一套废铁护甲（4+8+6=18）的三分之二，报废代价可感
	// 但不至于弃车，骨架值待真机经济调。
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Motorcycle|Health",
		meta = (ClampMin = "1"))
	int32 RepairScrapForFullHealth = 12;

	// —— 驾驶（cm/s；极速约 65km/h，末世破车不做超跑）——
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Motorcycle|Drive",
		meta = (ClampMin = "0.0"))
	float MaxForwardSpeed = 1800.f;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Motorcycle|Drive",
		meta = (ClampMin = "0.0"))
	float MaxReverseSpeed = 450.f;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Motorcycle|Drive",
		meta = (ClampMin = "0.0"))
	float Acceleration = 650.f;      // 油门加速 cm/s^2
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Motorcycle|Drive",
		meta = (ClampMin = "0.0"))
	float BrakeDeceleration = 1400.f; // 刹车减速 cm/s^2
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Motorcycle|Drive",
		meta = (ClampMin = "0.0"))
	float CoastDeceleration = 220.f;  // 松油门滑行阻力 cm/s^2
	// 低速最大转向角速度（度/秒），随速度衰减到高速的
	// HighSpeedSteerFraction（防高速一打方向就甩尾）
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Motorcycle|Drive",
		meta = (ClampMin = "0.0"))
	float MaxSteerDegreesPerSec = 95.f;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Motorcycle|Drive",
		meta = (ClampMin = "0.05", ClampMax = "1.0"))
	float HighSpeedSteerFraction = 0.35f;
	// 转向侧倾视觉最大角（度）：只倾视觉组件不倾碰撞根，
	// 骑手随座位点不倾（附着在根上，见 cpp）
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Motorcycle|Drive",
		meta = (ClampMin = "0.0", ClampMax = "45.0"))
	float MaxLeanDegrees = 18.f;
	// 贴地：盒底离地间隙（cm，盒中心另加半高 55）与射线
	// 上下探测范围；探不到地面（悬崖边）或地面目标低过
	// AirborneGroundDropCm 即进入腾空坠落（摩托伤害批，
	// 见类注释第 7 点），不再悬停
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Motorcycle|Drive",
		meta = (ClampMin = "0.0"))
	float GroundClearance = 5.f;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Motorcycle|Drive",
		meta = (ClampMin = "50.0"))
	float GroundProbeDistance = 220.f;

	// —— 坠落/碰撞伤害（摩托伤害批；骨架值待真机调，数值表
	// 与口径见 Docs/Motorcycle.md）——
	// 骑乘坠落与主角步行坠落同口径：安全落差/每 cm 扣血/涉水
	// 折扣三组数值与 ALDPlayerCharacter 的 FallSafeHeightCm /
	// FallDamagePerCmBeyondSafe / Fall*WaterMultiplier 默认
	// 对齐，改一处须同步另一处（骑手骨折概率在伤势组件配，
	// 其 FallSafeHeightCm 亦同为 350）。护甲不减坠落伤由
	// ELDDamageType::Fall 在受击组件内保证，本类不另算。
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Motorcycle|Impact",
		meta = (ClampMin = "0.0"))
	float FallSafeHeightCm = 350.f;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Motorcycle|Impact",
		meta = (ClampMin = "0.0"))
	float FallDamagePerCmBeyondSafe = 0.09f;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Motorcycle|Impact",
		meta = (ClampMin = "0.0", ClampMax = "1.0"))
	float FallShallowWaterMultiplier = 0.6f;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Motorcycle|Impact",
		meta = (ClampMin = "0.0", ClampMax = "1.0"))
	float FallDeepWaterMultiplier = 0.25f;
	// 坠落车辆耐久损耗：超安全落差每 cm 扣耐久（8m 落差约
	// 22.5/300、12m 约 42.5），封顶防一次坠崖直接报废满耐久
	// 车（骑手先结算、车辆后结算，报废自动下车不吞骑手伤）
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Motorcycle|Impact",
		meta = (ClampMin = "0.0"))
	float FallVehicleDamagePerCm = 0.05f;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Motorcycle|Impact",
		meta = (ClampMin = "0.0"))
	float FallVehicleDamageCap = 80.f;
	// 腾空重力（cm/s^2，与主角 CMC 默认重力 980 对齐，落地
	// 速度等效高度 v^2/2g 两边同分母）与终端速度封顶
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Motorcycle|Impact",
		meta = (ClampMin = "1.0"))
	float FallGravityCmPerSecSq = 980.f;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Motorcycle|Impact",
		meta = (ClampMin = "0.0"))
	float FallTerminalSpeed = 2500.f;
	// 地面目标低于车身超过此值即判腾空（cm）：陡坡/台阶的
	// 贴地平滑只吃小落差，真断崖走重力坠落不滑翔下崖
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Motorcycle|Impact",
		meta = (ClampMin = "0.0"))
	float AirborneGroundDropCm = 120.f;
	// 高速碰撞：按接近速度（速度沿撞击法线分量 cm/s）结算，
	// 侧面刮擦接近速度近零恒零伤。650 约 23km/h 内撞墙零伤；
	// 骑手伤 (接近-650)*0.025 封顶 30（极速 1800 正面撞墙
	// 约 28.8，护甲正常减伤、重击骨折骰走伤势组件既有阈值
	// 25）；车辆耐久 (接近-650)*0.02 封顶 25（替代旧
	// 「>900 才扣 (速-900)*0.02」口径，中速撞墙开始有代价、
	// 极速撞墙由旧 18 升至约 23）。倒车极速 450 恒在安全
	// 线内，倒车撞墙零伤。
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Motorcycle|Impact",
		meta = (ClampMin = "0.0"))
	float CrashSafeClosingSpeed = 650.f;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Motorcycle|Impact",
		meta = (ClampMin = "0.0"))
	float CrashRiderDamagePerSpeed = 0.025f;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Motorcycle|Impact",
		meta = (ClampMin = "0.0"))
	float CrashRiderDamageCap = 30.f;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Motorcycle|Impact",
		meta = (ClampMin = "0.0"))
	float CrashVehicleDamagePerSpeed = 0.02f;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Motorcycle|Impact",
		meta = (ClampMin = "0.0"))
	float CrashVehicleDamageCap = 25.f;
	// 碰撞结算冷却（秒）：贴墙 grinding/连续帧 Sweep 命中
	// 只结算一次，冷却内只卸速不扣血
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Motorcycle|Impact",
		meta = (ClampMin = "0.0"))
	float CrashCooldownSeconds = 0.6f;
	// 撞感染者（Boss 除外）：接近速度超 400（约 14km/h）起
	// 伤，(接近-400)*0.05 封顶 70（普通感染者血量 80，极速
	// 撞击近乎一击倒但不秒满血，坦克/精英仍需补刀）；击退
	// 冲量 = 接近速度*0.8 封顶 900、硬直值 = 本次伤害，走
	// 受击组件既有击退/硬直通道（坦克抗性高推不动）。撞
	// 感染者不伤骑手（软目标吸能），车辆耐久按碰撞口径同扣
	// （接近超 CrashSafeClosingSpeed 时）。冷却 0.35s 防一帧
	// 扫过尸群逐个结算，极速下约每 6.3m 最多结算一只。
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Motorcycle|Impact",
		meta = (ClampMin = "0.0"))
	float RamSafeClosingSpeed = 400.f;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Motorcycle|Impact",
		meta = (ClampMin = "0.0"))
	float RamDamagePerSpeed = 0.05f;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Motorcycle|Impact",
		meta = (ClampMin = "0.0"))
	float RamDamageCap = 70.f;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Motorcycle|Impact",
		meta = (ClampMin = "0.0"))
	float RamKnockbackFactor = 0.8f;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Motorcycle|Impact",
		meta = (ClampMin = "0.0"))
	float RamKnockbackCap = 900.f;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Motorcycle|Impact",
		meta = (ClampMin = "0.0"))
	float RamCooldownSeconds = 0.35f;
	// 撞感染者后速度保留比例（不像撞墙卸到 25%：碾过尸群
	// 减速但不停车）；撞硬障碍保留比例随接近速度占比在
	// 1.0（纯刮擦）到 0.25（正面撞击）间插值
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Motorcycle|Impact",
		meta = (ClampMin = "0.0", ClampMax = "1.0"))
	float RamSpeedRetention = 0.85f;
	// 上车/读档落位后的伤害宽限（秒）：宽限内不结算碰撞、
	// 腾空段在宽限内开始则整段坠落免结算，防上下车瞬间与
	// 读档落点误伤（快速旅行骑乘中禁止，无传送结算面）
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Motorcycle|Impact",
		meta = (ClampMin = "0.0"))
	float ImpactGraceSeconds = 0.75f;

	// —— 载具相机（完善批；步行相机臂 420/FOV 默认，骑乘
	// 拉远+广角看清车身与前方路况，横屏视野优先；只改
	// 相机变换/FOV，均衡档无额外渲染负载）——
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Motorcycle|Camera",
		meta = (ClampMin = "200.0", ClampMax = "1200.0"))
	float RideCameraArmLength = 680.f;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Motorcycle|Camera",
		meta = (ClampMin = "60.0", ClampMax = "120.0"))
	float RideCameraFov = 95.f;
	// 上/下车视角切换混合秒数（SetViewTargetWithBlend）
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Motorcycle|Camera",
		meta = (ClampMin = "0.0", ClampMax = "1.0"))
	float RideCameraBlendSeconds = 0.35f;

	// —— 程序化骑姿（完善批；无正式骑乘动画资产前的近似：
	// 骑手网格绕胶囊中心前倾+微移，腿随整身前倾摆向车身
	// 前下方近似坐姿。正式 AnimBP 骑乘状态机到位后关
	// bUseProceduralRiderPose 并由动画接管，符号/幅度待
	// 真机目视校准）——
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Motorcycle|Pose")
	bool bUseProceduralRiderPose = true;
	// 前倾角（度，负=向车头俯身；UE Pitch 正为抬头）
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Motorcycle|Pose",
		meta = (ClampMin = "-60.0", ClampMax = "0.0"))
	float RiderPoseLeanPitchDegrees = -22.f;
	// 网格相对偏移（cm，骑手 Actor 空间：X 前/Y 右/Z 上；
	// 默认略后移贴座、略上抬让脚离地近脚踏高）
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Motorcycle|Pose")
	FVector RiderPoseMeshOffset = FVector(-6.f, 0.f, 16.f);

	UPROPERTY(BlueprintAssignable, Category = "Motorcycle")
	FOnLDMotorcycleMountedChanged OnMountedChanged;
	UPROPERTY(BlueprintAssignable, Category = "Motorcycle")
	FOnLDMotorcycleFuelChanged OnFuelChanged;
	UPROPERTY(BlueprintAssignable, Category = "Motorcycle")
	FOnLDMotorcycleHealthChanged OnHealthChanged;
	UPROPERTY(BlueprintAssignable, Category = "Motorcycle")
	FOnLDMotorcycleMessage OnMotorcycleMessage;

	// —— 上下车（集成约定见类注释）——
	// 统一交互：骑手本人调用=下车；无人骑乘=上车；他人已在
	// 车上返回 false。返回是否产生了动作。
	UFUNCTION(BlueprintCallable, Category = "Motorcycle|Interact")
	bool Interact(AActor* Interactor);
	// 上车：报废/已有人/超距返回 false；成功附着骑手、关其
	// 移动与碰撞、开驾驶 Tick、广播 OnMountedChanged(true)
	UFUNCTION(BlueprintCallable, Category = "Motorcycle|Interact")
	bool TryMount(AActor* Rider);
	// 下车：仅当前骑手可下（传空按当前骑手算，HUD 下车键
	// 直调）；恢复骑手移动/碰撞并落到车侧地面，广播
	// OnMountedChanged(false)。车未停稳也可下，车继续滑行
	// 至停（Tick 滑停后自关）。bInstantCamera=true 时
	// ViewTarget 瞬切回骑手不混合：骑乘死亡/重生传送/
	// 读档落位等「下车后骑手马上不在车边」的路径必走
	// 瞬切，防混合被死亡界面暂停冻结、解除暂停后相机
	// 从车位长距离扫到骑手新位置（见类注释第 6 点）。
	UFUNCTION(BlueprintCallable, Category = "Motorcycle|Interact")
	bool TryDismount(AActor* Rider = nullptr, bool bInstantCamera = false);
	UFUNCTION(BlueprintPure, Category = "Motorcycle|Interact")
	FText GetInteractPrompt() const;

	// —— 驾驶输入（集成方每帧/输入变化时调，见类注释第 3 点）——
	// Throttle -1~1（正=油门，负=倒车油门，仅车速近零时生效
	// 为倒车，行驶中负油门按刹车处理由集成方映射 Brake 更
	// 直观）；Steer -1~1（负=左、正=右）；Brake 0~1。
	// 无骑手/无油/报废时油门被忽略（刹车与转向仍生效滑停）。
	UFUNCTION(BlueprintCallable, Category = "Motorcycle|Drive")
	void SetDriveInput(float Throttle, float Steer, float Brake);

	// —— 燃料/耐久接口（集成方扣物品口径见类注释第 4 点）——
	// 加油：返回实际加入量（钳到 100；Amount<=0 返回 0）
	UFUNCTION(BlueprintCallable, Category = "Motorcycle|Fuel")
	float AddFuel(float Amount);
	// 受击扣耐久：返回实际扣除量；归零报废（骑乘中自动下车）
	UFUNCTION(BlueprintCallable, Category = "Motorcycle|Health")
	float ApplyVehicleDamage(float Amount, AActor* DamageCauser = nullptr);
	// 维修：返回实际修复量（钳到 MaxHealth；报废车修到 >0
	// 后恢复可上车，定版可修回可用、不做不可修死车）
	UFUNCTION(BlueprintCallable, Category = "Motorcycle|Health")
	float Repair(float Amount);
	// 维修造价预览（废铁数，与主角 TryRepairMotorcycle 实际
	// 扣除同公式）：ceil(耐久缺口比例 ×
	// RepairScrapForFullHealth)，受损至少 1、满耐久 0。
	// HUD 维修钮标签/交互提示/失败 Toast 共用此数，不另算。
	UFUNCTION(BlueprintPure, Category = "Motorcycle|Health")
	int32 GetRepairScrapCost() const
	{
		if (MaxHealth <= 0.f || Health >= MaxHealth)
		{
			return 0;
		}
		const float MissingFraction = FMath::Clamp(
			1.f - Health / MaxHealth, 0.f, 1.f);
		return FMath::Max(1, FMath::CeilToInt(
			MissingFraction * static_cast<float>(RepairScrapForFullHealth)));
	}

	UFUNCTION(BlueprintPure, Category = "Motorcycle")
	bool IsMounted() const { return CurrentRider.IsValid(); }
	UFUNCTION(BlueprintPure, Category = "Motorcycle")
	AActor* GetRider() const { return CurrentRider.Get(); }
	UFUNCTION(BlueprintPure, Category = "Motorcycle")
	float GetFuel() const { return Fuel; }
	UFUNCTION(BlueprintPure, Category = "Motorcycle")
	float GetFuel01() const { return FMath::Clamp(Fuel / 100.f, 0.f, 1.f); }
	UFUNCTION(BlueprintPure, Category = "Motorcycle")
	bool HasFuel() const { return Fuel > 0.f; }
	UFUNCTION(BlueprintPure, Category = "Motorcycle")
	float GetHealth() const { return Health; }
	UFUNCTION(BlueprintPure, Category = "Motorcycle")
	float GetHealth01() const
	{
		return MaxHealth > 0.f ? FMath::Clamp(Health / MaxHealth, 0.f, 1.f) : 0.f;
	}
	UFUNCTION(BlueprintPure, Category = "Motorcycle")
	bool IsWrecked() const { return Health <= 0.f; }
	// 损坏冒烟标记（耐久低于阈值且未报废；集成方挂烟雾/材质）
	UFUNCTION(BlueprintPure, Category = "Motorcycle")
	bool IsSmoking() const
	{
		return Health > 0.f && GetHealth01() <= SmokingHealthFraction;
	}
	// 当前标量速度 cm/s（正=前进、负=倒车；HUD 速度表/音效用）
	UFUNCTION(BlueprintPure, Category = "Motorcycle|Drive")
	float GetSpeed() const { return CurrentSpeed; }
	UFUNCTION(BlueprintPure, Category = "Motorcycle|Drive")
	float GetSpeedKmh() const { return FMath::Abs(CurrentSpeed) * 0.036f; }
	// 腾空状态（摩托伤害批）：冲出断崖/被撞飞离地为真，
	// 落地结算后为假；HUD/音效可据此切腾空表现
	UFUNCTION(BlueprintPure, Category = "Motorcycle|Impact")
	bool IsAirborne() const { return bAirborne; }
	// 垂直速度 cm/s（负=下落中；贴地行驶恒 0）
	UFUNCTION(BlueprintPure, Category = "Motorcycle|Impact")
	float GetVerticalSpeed() const { return VerticalSpeed; }

	// 存档导出/导入（接线见 FLDMotorcycleSaveData 注释）。
	// ImportState 不广播事件；若正在被骑乘则先强制下车再
	// 落位（读档时序下一般无人骑乘，此为防御）。须在
	// BeginPlay 之后调用。
	FLDMotorcycleSaveData ExportState() const;
	void ImportState(const FLDMotorcycleSaveData& Data);

protected:
	// 蓝图事件：上/下车、熄火、冒烟、报废播动画音效（可选接）
	UFUNCTION(BlueprintImplementableEvent, Category = "Motorcycle")
	void ReceiveMountedChanged(AActor* Rider, bool bMounted);
	UFUNCTION(BlueprintImplementableEvent, Category = "Motorcycle")
	void ReceiveEngineStalled(); // 无油熄火（油量耗尽当刻一次）
	UFUNCTION(BlueprintImplementableEvent, Category = "Motorcycle")
	void ReceiveWrecked();
	// 坠落落地（仅超安全落差且实际结算时触发，含无人骑乘
	// 的车辆单独落地，此时 RiderDamage=0）：蓝图接落地音效/
	// 震屏/扬尘，伤害本身已由本类结算完毕
	UFUNCTION(BlueprintImplementableEvent, Category = "Motorcycle|Impact")
	void ReceiveFallLanded(float FallHeightCm, float RiderDamage,
		float VehicleDamage);
	// 高速碰撞（撞硬障碍或撞感染者且实际结算时触发）：
	// bRamInfected=true 为撞感染者（RiderDamage 恒 0）
	UFUNCTION(BlueprintImplementableEvent, Category = "Motorcycle|Impact")
	void ReceiveCrashImpact(float ClosingSpeed, float RiderDamage,
		float VehicleDamage, bool bRamInfected);

private:
	float Fuel = 0.f;
	float Health = 0.f;
	float CurrentSpeed = 0.f; // 标量速度 cm/s，沿车头方向
	float InputThrottle = 0.f;
	float InputSteer = 0.f;
	float InputBrake = 0.f;
	float CurrentLeanDegrees = 0.f;
	bool bLowFuelWarned = false;
	bool bPlaceholderActive = true;
	// —— 坠落/碰撞瞬时状态（摩托伤害批，不进存档）——
	float VerticalSpeed = 0.f;       // 腾空垂直速度 cm/s（负=下落）
	bool bAirborne = false;
	float FallApexZ = 0.f;           // 本段腾空顶点 Z（落差结算用）
	float FallPeakDownwardSpeed = 0.f;
	bool bFallGraceExempt = false;   // 本段腾空始于宽限期，整段免结算
	double ImpactGraceUntilTime = 0.0; // 上车/读档宽限截止（世界秒）
	double LastCrashSettleTime = -100.0;
	double LastRamSettleTime = -100.0;
	float LastStepZ = 0.f;           // 上一驾驶 Tick 的 Z（传送跳变检测）
	bool bHasLastStepZ = false;
	TWeakObjectPtr<AActor> CurrentRider;
	// 程序化骑姿交接：上车时存骑手网格原相对变换，下车原样
	// 恢复（弱引用防骑手先销毁；bRiderPoseApplied 防重复套/
	// 无骑姿时误恢复）
	TWeakObjectPtr<USkeletalMeshComponent> PosedRiderMesh;
	FTransform SavedRiderMeshTransform;
	bool bRiderPoseApplied = false;
	// 载具相机是否已切为 ViewTarget（下车/销毁时据此切回
	// 骑手 Pawn；NPC 骑手不切相机，此标记保持 false）
	bool bRideCameraActive = false;
	// 占位染色 MID（每件一个，UPROPERTY 防 GC）
	UPROPERTY(Transient) UMaterialInstanceDynamic* BodyTint = nullptr;
	UPROPERTY(Transient) UMaterialInstanceDynamic* TankTint = nullptr;
	UPROPERTY(Transient) UMaterialInstanceDynamic* SeatTint = nullptr;
	UPROPERTY(Transient) UMaterialInstanceDynamic* WheelTint = nullptr;
	UPROPERTY(Transient) UMaterialInstanceDynamic* ForkTint = nullptr;

	// 外观落地：软引用网格优先，失败回退占位拼装（BeginPlay 一次）
	void ResolveVisual();
	void EnsurePlaceholderVisuals();
	void SetPlaceholderVisible(bool bVisible);
	void ApplyTint(UMaterialInstanceDynamic*& Mid,
		UStaticMeshComponent* MeshComp, const FLinearColor& Color);
	// 驾驶一步（Tick 内）：速度积分/转向/位移 Sweep/贴地/侧倾/耗油
	void StepDrive(float DeltaSeconds);
	// 向下射线找地面 Z（忽略自身与骑手）；找到返回 true
	bool ProbeGroundZ(const FVector& AtLocation, float& OutGroundZ) const;
	// 同上但向下探测距离可加长（腾空高速下落防穿地/漏检落地）
	bool ProbeGroundZBelow(const FVector& AtLocation,
		float DownDistance, float& OutGroundZ) const;
	// 清坠落/碰撞跟踪（上车/读档落位/传送跳变时调）；
	// bStartGrace 时开启 ImpactGraceSeconds 伤害宽限
	void ResetImpactTracking(bool bStartGrace);
	bool IsInImpactGrace() const;
	// 坠落落地结算：骑手先扣（Fall 类型，护甲不减、骨折按
	// 有效落差掷骰）、车辆耐久后扣；宽限段/安全落差内零伤
	void SettleFallLanding(float FallHeightCm);
	// Sweep 撞击结算（撞硬障碍/撞感染者分流），返回速度保留
	// 比例（撞墙正面 0.25、纯刮擦近 1.0、撞感染者
	// RamSpeedRetention）；地面法线命中不结算返回 1.0
	float HandleSweepImpact(const FHitResult& Hit, float PreHitSpeed);
	// 骑手伤害直结算（受击组件优先、生存组件兜底，同主角
	// Landed 口径）；bFallFracture 时存活再按有效落差掷骨折
	// 骰。返回实际扣血。Toast 口径同主角：出血/骨折新触发
	// 时不叠发（伤势委托已提示），否则经 OnMotorcycleMessage
	float ApplyRiderImpactDamage(AActor* Rider, float Damage,
		bool bFallDamage, float EffectiveExcessCm,
		const FVector& HitLocation, const FVector& HitDirection);
	// 侧倾只作用于视觉组件（Mesh+占位组），不倾碰撞根/座位
	void ApplyLean(float DeltaSeconds);
	// Tick 开关统一口径：骑乘中或滑行未停才开
	void RefreshTickGate();
	// 恢复骑手（Detach+移动/碰撞还原；bPlaceBeside 时落车侧
	// 地面，EndPlay/读档防御时不落位不广播）
	void RestoreRider(AActor* Rider, bool bPlaceBeside,
		bool bInstantCamera = false);
	void BroadcastMessage(const FString& Text);
	// 载具相机：玩家骑手上车切 ViewTarget 到本车（先把
	// Controller 朝向对齐车头，相机落在车后上方）、下车切
	// 回骑手 Pawn 并对齐其朝向防视角跳变；非玩家骑手跳过。
	// 驾驶 Tick 内 SyncRideCameraRotation 把 Controller
	// 旋转（触屏 TouchLook 改的就是它）同步给相机臂
	void ActivateRideCamera(AActor* Rider);
	// bInstantCamera：混合秒数取 0 瞬切（死亡/传送/读档路径，
	// 见 TryDismount 注释）；常规下车走 RideCameraBlendSeconds
	void DeactivateRideCamera(AActor* Rider, bool bInstantCamera = false);
	void SyncRideCameraRotation();
	// 程序化骑姿套用/恢复（见 RiderPose* 参数注释）
	void ApplyRiderPose(AActor* Rider);
	void RestoreRiderPose();
	// 下车落点是否卡地形：胶囊形重叠测试（忽略车与骑手），
	// 候选位逐个试（左/右/车后），全卡时用左侧兜底不困人
	bool IsDismountSpotClear(const FVector& Location,
		const AActor* Rider) const;
};

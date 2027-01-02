#pragma once
#include "CoreMinimal.h"
#include "UObject/SoftObjectPtr.h"
#include "GameFramework/Actor.h"
#include "TimerManager.h"
#include "LDWaterVolume.generated.h"

class UBoxComponent;
class UMaterialInstanceDynamic;
class UMaterialInterface;
class UPrimitiveComponent;
class UStaticMeshComponent;
class ALDPlayerCharacter;
class ALDInfectedCharacter;

// 涉水深度分档（按玩家脚下水深判定，见 ALDWaterVolume 类注释）。
// 数值顺序即深浅顺序，勿重排（HUD 可按序着色/选图标）。
UENUM(BlueprintType)
enum class ELDWadingDepth : uint8
{
	None    UMETA(DisplayName = "未涉水"), // 脚在水面之上（跳跃/岸边）或不在任何水域
	Shallow UMETA(DisplayName = "浅水"),   // 水深 <= DeepDepthThresholdCm（没过脚踝到膝盖）
	Deep    UMETA(DisplayName = "深水")    // 水深 > DeepDepthThresholdCm（近腰，阻力明显）
};

// 水面视觉分档（摆放属性，非玩家状态）：这片水域在场景里
// 按浅滩还是深水河道呈现，决定水面网格颜色/不透明度（浅：
// 灰绿较透、看得见河床；深：暗灰绿较实，一眼分清下水深浅）。
// 与 ELDWadingDepth 分开：那是玩家脚下水深的实时判定，本枚举
// 是关卡摆放时写死的呈现分档（create_main_level.py 摆放表
// 写、ld_validate_camp01.py 校验），不进存档。
UENUM(BlueprintType)
enum class ELDWaterSurfaceClass : uint8
{
	Shallow UMETA(DisplayName = "浅滩水面"),
	Deep    UMETA(DisplayName = "深水水面")
};

// 玩家涉水分档变化：旧档 -> 新档 + 当前水深（cm）。
// HUD 可据此显隐涉水/湿身图标，音效层可据此切入水/出水声。
// 广播口径：玩家所在全部水域实例同步广播同一份共享状态
// （与 ALDRadiationZone 同口径），HUD 只绑一个实例即可，
// 全绑会收到重复广播；湿身结束只由最后离开的水域广播
// OnPlayerWetChanged（见下），绑全部实例时注意去重。
DECLARE_DYNAMIC_MULTICAST_DELEGATE_FourParams(FOnLDPlayerWadingChanged,
	AActor*, Player, ELDWadingDepth, OldDepth, ELDWadingDepth, NewDepth,
	float, DepthCm);
// 玩家湿身状态变化：bWet=true 为刚出水进入湿身（RemainingSeconds
// 为湿身总时长），false 为已干透（RemainingSeconds=0）。
// HUD 湿身图标倒计时可绑它；逐拍剩余秒数不广播（防刷屏），
// 需要实时值调 GetPlayerWetRemainingSeconds。
DECLARE_DYNAMIC_MULTICAST_DELEGATE_ThreeParams(FOnLDPlayerWetChanged,
	AActor*, Player, bool, bWet, float, RemainingSeconds);
// 水花声接口预留：玩家入水/出水、涉水移动中按
// SplashIntervalSeconds 节流广播，bEntering 区分入/出水
// （移动水花 bEntering=true）。本类不做音频资产、不直接播
// 声音：主角只绑一个水域实例调 ULDAudioManager 水花槽
// （如 PlayWaterSplash(Depth)），或在蓝图里接 SoundCue。
// 只广播玩家水花，感染者涉水不广播（防多怪刷屏，感染者
// 减速本身无声效需求时保持静默）。
DECLARE_DYNAMIC_MULTICAST_DELEGATE_ThreeParams(FOnLDWaterSplash,
	AActor*, Player, ELDWadingDepth, Depth, bool, bEntering);

// ============================================================================
// 涉水水域（河滩/河道/积水洼地，盒体触发，无 Tick）
//
// 玩法口径：
// - 玩家进盒即涉水：按脚下水深分浅/深两档，移速倍率经主角
//   ALDPlayerCharacter::SetWadingSpeedMultiplier 注入，与感染
//   重度倍率、疾跑速度在主角 Tick 的 MaxWalkSpeed 合成处连乘
//   （本类不直接写主角 MaxWalkSpeed）。浅水 0.75 / 深水 0.5。
// - 体力：涉水移动额外消耗（浅 4/s、深 10/s，经生存组件
//   DrainStamina；站着不动不耗）。生存组件体力恢复恒 12/s，
//   故浅水行走净恢复、深水行走约抵消恢复、深水疾跑明显掉体力。
// - 体温：涉水持续降温（浅 0.06/s、深 0.12/s，经生存组件
//   AddBodyTemperature 负值；夜降 0.03/s、淋雨 0.04/s 作参照，
//   深水一分钟约降 7 点，不会下水即冻伤、久泡逼近失温区）。
// - 出水湿身：离开全部水域后湿身 WetDurationSeconds（60s），
//   期间持续小额降温（0.03/s，湿衣服贴身）；站在点燃篝火
//   取暖半径内（ALDCampfire::GetWarmth01>0）干燥速度
//   ×CampfireDryMultiplier（4 倍，约 15s 干透），篝火升温
//   本身仍走篝火既有 ApplyCampfireWarmth，本类不重复升温。
//   湿身期间再入水，湿身计时刷新回满（出水后重新计）。
// - 感染者进水减速更明显（×0.6，照 LDSpikeTrap/LDElectricFence
//   的 Base/Applied 恢复口径直接改 MaxWalkSpeed，离开恢复；
//   外部改速如种类灌入/Boss 阶段以外部为准重新打折）。
//   感染者不溺水、不掉血、不降体温：末世设定——感染者本就是
//   半尸体，河水只拖慢它们、不杀死它们，玩家可借河道甩开
//   追击但不能靠引怪下水无伤清怪。Boss（ALDInfectedCharacter
//   子类）同口径减速，阶段切换改速后按新基数重新打折。
// - 只认主角 + 感染者：NPC/伙伴犬/动物/摩托进盒不触发
//   （摩托涉水熄火、犬游泳等另行设计，本类不预设）。
//
// 水深判定：水面 = 触发盒顶面（盒世界位置 Z + 缩放后半高），
// 脚下 = 角色胶囊底（Actor Z - 缩放后胶囊半高），水深 =
// 水面 - 脚下。摆盒时盒顶即水面线：盒底埋进河床以下无妨，
// 盒顶高出河床多少、站河床上水深就是多少。盒不要旋转
// （旋转后顶面不再水平，水深口径失效）；缩放可用（按缩放
// 后半高算）。跳跃时脚离水面分档回 None、移速恢复，落地
// 再入水重新分档并广播水花——浅滩跳跃赶路是合法技巧。
//
// 多水域重叠/相邻：玩家涉水状态（分档/湿身/驱动实例）是
// 全局量而非某一片水域的属性，存于 .cpp 进程内共享状态
// （与 ALDRadiationZone 同口径）：浅滩盒与深水盒边界相接时
// 胶囊会同时压两盒，按最深一档结算、体力/体温只由一个
// 「驱动水域」扣一次，不会双份掉体力；感染者减速同样共享
// 登记，跨盒不叠乘 0.6×0.6。共享状态按 World 归属，换
// World（PIE 重开/切图）自动清零；水域流式卸载时其占用者
// 正常注销（玩家恢复移速、湿身取消，见 EndPlay 注释）。
//
// 手机架构：无 Tick。进/出盒走 BeginOverlap/EndOverlap
// 事件；分档复查/体力体温结算/湿身计时走低频定时器
// （默认 0.25s 一拍），且只在本水域有占用者或正驱动湿身
// 时运行，无人涉水且无人湿身即停表，玩法零常驻轮询。
// 篝火列表只在湿身开始时查一次并缓存弱引用，湿身每拍只
// 查缓存距离，不全图扫描。
//
// 水面网格（2027-01-01 水面批）：盒顶挂一片引擎 Plane
// （100cm 平面按盒 XY 半尺寸缩放，顶面与盒顶/水面线严格
// 对齐）+ 一片略高 2cm 的微光层（Sheen，内缩 2% 防边缘
// 重叠），浅/深两档颜色与不透明度可区分（见
// ELDWaterSurfaceClass），灰绿低饱和浊水色、不做鲜艳蓝。
// 两片均无碰撞、不产生重叠、不投阴影、不作遮挡体，不挡
// 触摸与移动；材质走半透明父材质软引用 + MID 改色（参数
// 名 GhostColor/Opacity 沿用 ghost 口径），回退链：专用
// 水面材质 M_LD_WaterSurface（生成脚本
// create_water_material.py 已落盘、资产待编辑器装配
// 生成，见 Docs/WaterSystem.md）-> ghost 半透明父材质
// M_LD_GhostPreview（create_ghost_material.py 已生成）->
// 引擎 BasicShapeMaterial 实色染色（关微光层，不透明但
// 不是白膜）-> 全失败隐藏水面只留触发盒，玩法不受影响、
// 不崩。构造时水面默认隐藏、BeginPlay 解析材质成功才
// 显示，编辑器里仍靠盒体线框摆位（不放默认材质白平面）。
// 默认均衡档开销：每片水域 2 个 draw call、4 个三角形、
// 无贴图无阴影无 Tick，唯一成本是半透明片元混合（水面
// 占屏面积决定）；画质/热降级静默降复杂度：流畅档或热
// 降级步数>=1 关微光层只剩基础水面，步数>=2 水面剔除
// 距离减半（远处先消失、近处涉水可读性不变），基础水面
// 近距离永不关（深浅可读性是玩法信息）。档位/热步数/
// 玩家距离由 2s 低频巡检读取（同天气视觉口径，只比两个
// 整数与一次距离、无弹窗），水面关闭（bShowWaterSurface
// =false）时巡检表不启动。
//
// 存档：涉水/湿身是瞬时状态，不进存档、不升存档版本；
// 读档后玩家站在水里会由 BeginPlay 补查重新涉水，湿身
// 不恢复（读档当干身，口径与垂钓/空投瞬时状态一致）。
// WaterId 只是摆放/校验认领标记（同 FishingSpot 的 SpotId），
// 不进存档；重复/为空会让脚本认领串盒，校验脚本拦下。
//
// ⚠️ 未编译验证（本机无 UE 环境），数值待真机手玩回校。
// ============================================================================
UCLASS(Blueprintable)
class LASTDAWN_API ALDWaterVolume : public AActor
{
	GENERATED_BODY()
public:
	ALDWaterVolume();
	virtual void BeginPlay() override;
	virtual void EndPlay(const EEndPlayReason::Type EndPlayReason) override;
	virtual void OnConstruction(const FTransform& Transform) override;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Water")
	UBoxComponent* TriggerBox;

	// 可见水面（引擎 Plane 缩放到盒顶面，见类注释水面网格）：
	// 无碰撞/无阴影/不挡触摸，BeginPlay 材质解析成功才显示。
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Water|Surface")
	UStaticMeshComponent* WaterSurfaceMesh;
	// 微光层（基础水面上方 2cm 的第二片半透明平面，给水面
	// 一点层次；流畅档/热降级时静默关闭，见类注释）
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Water|Surface")
	UStaticMeshComponent* WaterSurfaceSheenMesh;

	// 摆放/校验认领标记（不进存档，见类注释）：每片水域唯一，
	// 如 Water_River_Shallow / Water_River_Deep。
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Water")
	FName WaterId = NAME_None;

	// 触发盒半尺寸（cm）；盒顶 = 水面线（见类注释水深判定）。
	// 默认与河湾浅滩摆放同值（30m 长 × 7m 宽 × 1.2m 高），
	// 关卡脚本摆放时显式写表值校正漂移。编辑器改完经
	// OnConstruction 同步碰撞盒；运行时改请直接调
	// TriggerBox->SetBoxExtent 并同步本字段。
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Water")
	FVector BoxExtent = FVector(1500.f, 350.f, 60.f);

	// 深浅分界水深（cm）：> 此值为深水。70 约在膝盖到大腿
	// 之间（主角胶囊半高 96、身高约 192），浅滩盒水面高出
	// 河床 35 判浅、河道盒 85 判深（见关卡摆放表）。
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Water",
		meta = (ClampMin = "5.0", ClampMax = "150.0"))
	float DeepDepthThresholdCm = 70.f;
	// 脚下水深 <= 此值不算涉水（水面刚沾鞋底/跳跃离水判定）
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Water",
		meta = (ClampMin = "0.0", ClampMax = "20.0"))
	float MinWadingDepthCm = 2.f;

	// ---- 移速倍率（与感染/疾跑连乘，见类注释）----
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Water|Speed",
		meta = (ClampMin = "0.1", ClampMax = "1.0"))
	float ShallowSpeedMultiplier = 0.75f;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Water|Speed",
		meta = (ClampMin = "0.1", ClampMax = "1.0"))
	float DeepSpeedMultiplier = 0.5f;
	// 感染者涉水倍率（比玩家深水还慢一档的拖滞感，但不溺水）
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Water|Speed",
		meta = (ClampMin = "0.1", ClampMax = "1.0"))
	float InfectedSpeedMultiplier = 0.6f;

	// ---- 体力/体温（推导见类注释）----
	// 涉水移动额外体力消耗 /s（站立不动不耗）
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Water|Survival",
		meta = (ClampMin = "0.0"))
	float ShallowStaminaDrainPerSec = 4.f;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Water|Survival",
		meta = (ClampMin = "0.0"))
	float DeepStaminaDrainPerSec = 10.f;
	// 涉水降温 /s（站立也降，冷水泡着不动照样失温）
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Water|Survival",
		meta = (ClampMin = "0.0"))
	float ShallowCoolingPerSec = 0.06f;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Water|Survival",
		meta = (ClampMin = "0.0"))
	float DeepCoolingPerSec = 0.12f;
	// 出水湿身总时长（s）与湿身降温 /s
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Water|Survival",
		meta = (ClampMin = "0.0"))
	float WetDurationSeconds = 60.f;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Water|Survival",
		meta = (ClampMin = "0.0"))
	float WetCoolingPerSec = 0.03f;
	// 点燃篝火取暖半径内干燥速度倍率（60s -> 约 15s）
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Water|Survival",
		meta = (ClampMin = "1.0"))
	float CampfireDryMultiplier = 4.f;

	// 分档复查/结算定时器间隔（s）：只在有占用者或驱动湿身
	// 时运行（见类注释手机架构）。0.25 与生存组件降频 Tick
	// 同拍，跨浅/深边界最迟 0.25s 切档。
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Water",
		meta = (ClampMin = "0.05", ClampMax = "1.0"))
	float UpdateIntervalSeconds = 0.25f;
	// 涉水移动水花广播最小间隔（s，音效节流，见委托注释）
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Water",
		meta = (ClampMin = "0.1"))
	float SplashIntervalSeconds = 0.45f;

	// ---- 水面视觉（见类注释；不进存档）----
	// 关掉则只有触发盒（纯玩法水域/性能排查用），巡检表不启动
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Water|Surface")
	bool bShowWaterSurface = true;
	// 呈现分档：浅滩灰绿较透 / 深水暗灰绿较实（摆放表写死，
	// 默认浅滩；深水盒漏写会呈现成浅滩色，校验脚本拦下）
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Water|Surface")
	ELDWaterSurfaceClass SurfaceDepthClass = ELDWaterSurfaceClass::Shallow;
	// 水面颜色（LinearColor 线性值，灰绿低饱和浊水色，
	// 末世灰黄底上可辨、不做鲜艳蓝；改色与 Docs/WaterSystem.md
	// 数值表同步）
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Water|Surface")
	FLinearColor ShallowSurfaceColor = FLinearColor(0.11f, 0.15f, 0.10f, 1.f);
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Water|Surface")
	FLinearColor DeepSurfaceColor = FLinearColor(0.045f, 0.075f, 0.055f, 1.f);
	// 水面不透明度：浅滩透出河床、深水近实色（深浅一眼可分）
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Water|Surface",
		meta = (ClampMin = "0.05", ClampMax = "1.0"))
	float ShallowSurfaceOpacity = 0.55f;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Water|Surface",
		meta = (ClampMin = "0.05", ClampMax = "1.0"))
	float DeepSurfaceOpacity = 0.78f;
	// 微光层颜色/不透明度（比基础水面亮一档的灰绿，低透明
	// 叠出水面层次；无动画，波纹动画待后续批次，见
	// Docs/WaterSystem.md 水面网格节）
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Water|Surface")
	FLinearColor SheenColor = FLinearColor(0.20f, 0.26f, 0.20f, 1.f);
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Water|Surface",
		meta = (ClampMin = "0.0", ClampMax = "1.0"))
	float SheenOpacity = 0.15f;
	// 水面剔除距离（cm，玩家超出即隐藏两片水面省半透明
	// 片元；120m 与高度雾能见度匹配，热降级步数>=2 时减半。
	// 涉水玩法不受影响，触发盒恒在）
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Water|Surface",
		meta = (ClampMin = "1000.0"))
	float SurfaceCullDistance = 12000.f;
	// 专用半透明水面父材质软引用（参数名须为 GhostColor/
	// Opacity 沿用 ghost 口径，代码零改动接上；生成脚本
	// create_water_material.py 已落盘、资产待编辑器装配生成，
	// 缺失时回退 ghost 父材质 -> BasicShapeMaterial 实色，
	// 见类注释回退链与 Docs/WaterSystem.md 水面网格节）
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Water|Surface")
	TSoftObjectPtr<UMaterialInterface> WaterSurfaceMaterial =
		TSoftObjectPtr<UMaterialInterface>(FSoftObjectPath(
			TEXT("/Game/Environment/Materials/M_LD_WaterSurface.M_LD_WaterSurface")));

	UPROPERTY(BlueprintAssignable, Category = "Water")
	FOnLDPlayerWadingChanged OnPlayerWadingChanged;
	UPROPERTY(BlueprintAssignable, Category = "Water")
	FOnLDPlayerWetChanged OnPlayerWetChanged;
	UPROPERTY(BlueprintAssignable, Category = "Water")
	FOnLDWaterSplash OnWaterSplash;

	// 某角色在本水域的当前水深（cm，脚在水面之上为负）。
	// 只算几何不查占用登记，蓝图/调试可用。
	UFUNCTION(BlueprintPure, Category = "Water")
	float GetDepthCmForActor(AActor* Actor) const;
	// 水面世界 Z（盒顶，见类注释）
	UFUNCTION(BlueprintPure, Category = "Water")
	float GetWaterSurfaceZ() const;

	// 玩家当前涉水分档（共享状态查询，绑任意水域实例结果
	// 相同；不在任何水域返回 None）。HUD 轮询不如绑委托，
	// 本函数供蓝图初始化/调试。
	UFUNCTION(BlueprintPure, Category = "Water")
	static ELDWadingDepth GetPlayerWadingDepth(AActor* Player);
	// 玩家湿身剩余秒数（未湿身返回 0）
	UFUNCTION(BlueprintPure, Category = "Water")
	static float GetPlayerWetRemainingSeconds(AActor* Player);

private:
	UFUNCTION()
	void HandleTriggerBeginOverlap(UPrimitiveComponent* OverlappedComponent,
		AActor* OtherActor, UPrimitiveComponent* OtherComp,
		int32 OtherBodyIndex, bool bFromSweep, const FHitResult& SweepResult);
	UFUNCTION()
	void HandleTriggerEndOverlap(UPrimitiveComponent* OverlappedComponent,
		AActor* OtherActor, UPrimitiveComponent* OtherComp,
		int32 OtherBodyIndex);

	// 占用者登记/注销（共享状态维护在 .cpp；EndPlay 与
	// overlap 共用，bFromEndPlay 时湿身直接取消不启动）
	void RegisterPlayer(ALDPlayerCharacter* Player);
	void UnregisterPlayer(ALDPlayerCharacter* Player, bool bFromEndPlay);
	void RegisterInfected(ALDInfectedCharacter* Infected);
	void UnregisterInfected(ALDInfectedCharacter* Infected);
	// 低频结算拍：驱动玩家分档/体力/体温/水花、湿身计时、
	// 感染者减速基数复查（非驱动实例只做占用清理）
	void UpdateOccupants();
	void EnsureUpdateTimer();
	void MaybeStopUpdateTimer();

	// 水面网格尺寸/位置同步到盒顶面（OnConstruction 与
	// BeginPlay 共用；运行时改 BoxExtent 字段后请手动调
	// 本函数并同步 TriggerBox，同既有运行时改盒口径）
	void SyncWaterSurfaceTransform();
	// BeginPlay 解析水面材质回退链并显示（只试一次，失败
	// 隐藏水面不重试、不刷日志；见类注释回退链）
	void ResolveWaterSurface();
	// 2s 巡检：画质档/热降级步数/玩家距离变化时静默调整
	// 微光层与水面显隐（无变化零写入，无弹窗）
	void RefreshWaterSurfaceQuality();

	// 本盒当前占用者（弱引用；共享状态在 .cpp 静态表，
	// 本表只管本实例定时器启停与 EndPlay 注销）
	TSet<TWeakObjectPtr<ALDPlayerCharacter>> InsidePlayers;
	TSet<TWeakObjectPtr<ALDInfectedCharacter>> InsideInfected;
	FTimerHandle UpdateTimer;

	// 水面动态材质（BeginPlay 解析回退链时建，EndPlay 随
	// Actor 销毁；实色回退时 SheenMaterial 为空、微光层关）
	UPROPERTY()
	UMaterialInstanceDynamic* SurfaceMaterial = nullptr;
	UPROPERTY()
	UMaterialInstanceDynamic* SheenMaterial = nullptr;
	bool bSurfaceResolved = false;    // 材质回退链只解析一次
	bool bSurfaceTranslucent = false; // false=实色回退/未解析
	bool bSurfaceInRange = true;      // 剔除距离滞回状态
	FTimerHandle SurfacePollTimer;
};

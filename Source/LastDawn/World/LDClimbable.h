#pragma once
#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "TimerManager.h" // FTimerHandle（仅攀爬期间的 20Hz 体力/姿态定时器）
#include "LDClimbable.generated.h"

class UBoxComponent;
class USkeletalMeshComponent;
class UInstancedStaticMeshComponent;
class UMaterialInstanceDynamic;
class USceneComponent;
class UStaticMeshComponent;
class ALDClimbable;
class ALDPlayerCharacter;

// 可攀爬物形态（摆放属性，非玩家状态）：梯子=双竖杆+横档，
// 墙面=混凝土面板+外露钢筋抓手。两种形态共用同一套攀爬
// 几何口径（见 ALDClimbable 类注释），只差视觉拼装与默认宽度。
UENUM(BlueprintType)
enum class ELDClimbableKind : uint8
{
	Ladder UMETA(DisplayName = "梯子"),
	Wall   UMETA(DisplayName = "可攀爬墙面")
};

// 攀爬开始/结束（占用登记成功/释放时广播）：音效/任务/引导
// 层可绑它接攀爬声或教学步，本类不直接播声音、不碰 HUD。
// 结束原因（翻越/脱离/受击/跳下/死亡）不区分，需要时由
// 主角侧状态判断，委托只报「谁在爬哪一处」。
DECLARE_DYNAMIC_MULTICAST_DELEGATE_TwoParams(FOnLDClimbableClimbChanged,
	ALDClimbable*, Climbable, AActor*, Climber);

// 体力耗尽被迫脱离（integration hook）：World 侧没有公开的
// Toast 入口（主角的反馈助手是私有函数、HUD Toast 由主角
// 层持有），本类不跨层直调 HUD；集成层（主角/HUD）订阅
// 本委托后走既有单槽 Toast 提示「体力耗尽，脱离攀爬」
// （Normal 风格不弹窗）。广播发生在实际脱离之前一拍，
// 订阅方只做提示、不要在回调里再调 StopClimbing（脱离
// 由本类紧接着执行，重复调用虽安全但会多播状态变化）。
DECLARE_DYNAMIC_MULTICAST_DELEGATE_TwoParams(FOnLDClimbStaminaExhausted,
	ALDClimbable*, Climbable, AActor*, Climber);

// ============================================================================
// 可攀爬物：梯子 / 可攀爬墙面（2027-01-01 攀爬批）
//
// 玩法口径（状态机在主角 ALDPlayerCharacter，本类只管几何、
// 占用与就近登记）：
// - 走近触发盒即登记为候选（事件驱动，HUD 攀爬钮据此高亮）；
//   按交互钮/攀爬钮上梯，摇杆上下（触屏）或 W/S（键鼠）
//   沿攀爬面升降，爬到顶部自动翻越到平台落点；跳跃键蹬离、
//   受击脱离、攀爬钮/交互钮再按脱离下落。感染者不攀爬：
//   触发盒只认主角、AI 无任何攀爬接线，梯子/墙面是玩家
//   专属的垂直通道（瞭望塔/桥面因此是相对安全的观察点，
//   感染者只能在下方等，属本批有意的战术价值）。
// - 坐标约定：Actor 原点在攀爬面底部中心（地面处），+X 为
//   外法线（朝玩家接近侧），攀爬面即局部 X=0 平面，玩家
//   中心贴在 X=StandOffCm 处面朝 -X；HeightCm 为顶部平台
//   表面高（翻越落点 Z=HeightCm+胶囊半高），落点在墙后
//   X=-TopExitBackOffsetCm。摆放时把原点贴墙根/梯脚、
//   yaw 让 +X 朝外即可（见 ld_generate_camp01.py 摆放表）。
// - 占用：同时只允许一名攀爬者（单人游戏即主角一人）；
//   已被占用时 TryBeginClimb 返回 false，不抢占不排队。
//
// 体力与程序化姿态（本批）：占用期间本类自带一个 20Hz
// 定时器（与主角攀爬移动定时器同频、非攀爬即清，不另开
// 常驻 Tick）——升降/悬挂按不同速率扣体力（数值口径见
// ClimbStaminaDrainPerSec 注释，须盖过生存恢复才不假扣），
// 耗尽广播 OnClimbStaminaExhausted 后调主角 StopClimbing
// 安全脱离（恢复步行模式、姿态还原、速度保留自然下落）；
// 同一定时器驱动网格程序化姿态（升降左右摆动+前倾、
// 静止呼吸微动，脱离还原原相对变换），流畅档/热降级
// 自动减弱幅度（ULDQualitySettings 查询，静默不弹窗）。
//
// 手机架构：无 Tick。接近登记走触发盒
// BeginOverlap/EndOverlap 事件；攀爬移动的更新定时器在
// 主角侧且只在攀爬期间运行（见 LDPlayerCharacter 攀爬段）。
// 视觉为引擎基础形拼装（梯子 2 竖杆 + 横档 ISMC 一批、
// 墙面 1 面板 + 抓手 ISMC 一批），无碰撞（HitBox 除外）、
// 不投阴影、不吃贴花，默认均衡档每处至多 3 个 draw call；
// 末世灰黄/锈色染色非白膜，正式网格到位后在蓝图里关
// bShowVisual 并摆正式梯/墙即可，几何口径不变。画质三档/
// 热降级不缩放本视觉（静态小件、无逐帧成本，缩放收益为零；
// 静默热降级仍由全局档位管渲染分辨率等既有项）。
//
// 存档：攀爬是瞬时状态，不进存档、不升存档版本；读档/死亡
// 主角强制脱离（见主角 HandleLoadFinishedForStealth 与死亡
// 处理）。ClimbId 只是摆放/校验认领标记（同 FishingSpot 的
// SpotId），不进存档；重复/为空会让脚本认领串处，校验脚本
// 拦下。
//
// ⚠️ 未编译验证（本机无 UE 环境），数值待真机手玩回校。
// ============================================================================
UCLASS(Blueprintable)
class LASTDAWN_API ALDClimbable : public AActor
{
	GENERATED_BODY()
public:
	ALDClimbable();
	virtual void BeginPlay() override;
	virtual void EndPlay(const EEndPlayReason::Type EndPlayReason) override;
	virtual void OnConstruction(const FTransform& Transform) override;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Climb")
	USceneComponent* SceneRoot;
	// 交互/阻挡盒：Visibility 供主角 Interact 射线命中、
	// Pawn 防穿梯/穿墙（感染者同样被挡、绕行，不攀爬）
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Climb")
	UBoxComponent* HitBox;
	// 就近登记触发盒（比 HitBox 大一圈，只与 Pawn 重叠）：
	// 主角进盒登记候选、出盒注销，HUD 攀爬钮据此高亮
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Climb")
	UBoxComponent* TriggerBox;
	// 梯子双竖杆（Wall 形态隐藏）
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Climb|Visual")
	UStaticMeshComponent* LadderRailA;
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Climb|Visual")
	UStaticMeshComponent* LadderRailB;
	// 墙面面板（Ladder 形态隐藏；面板在攀爬面之后，面朝 +X）
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Climb|Visual")
	UStaticMeshComponent* WallPanel;
	// 横档/抓手实例批（一批一 draw call，间距见 .cpp）
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Climb|Visual")
	UInstancedStaticMeshComponent* RungInstances;

	// 摆放/校验认领标记（不进存档，见类注释）：每处唯一，
	// 如 Climb_Camp_Tower / Climb_Ruin02_NorthWall。
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Climb")
	FName ClimbId = NAME_None;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Climb")
	ELDClimbableKind Kind = ELDClimbableKind::Ladder;
	// 顶部平台表面高（cm，原点地面起算）：瞭望塔平台顶 554、
	// 废墟一层楼板顶 342、高架桥面顶 668（摆放表写死，
	// 校验脚本核对漂移）。翻越触发与落点都以它为准。
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Climb",
		meta = (ClampMin = "180.0", ClampMax = "1200.0"))
	float HeightCm = 420.f;
	// 攀爬面宽度（cm）：梯子约 90~110、墙面约 200~260
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Climb",
		meta = (ClampMin = "70.0", ClampMax = "320.0"))
	float WidthCm = 100.f;
	// 玩家胶囊中心距攀爬面的贴靠距离（cm）：胶囊半径 42 +
	// HitBox 半深 18 = 60，取 62 留 2cm 缝防贴靠抖动擦碰
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Climb",
		meta = (ClampMin = "50.0", ClampMax = "90.0"))
	float StandOffCm = 62.f;
	// 攀爬升降速度（cm/s）：步行 450 的约四成，爬满瞭望塔
	// 554cm 约 3.2 秒；太快像电梯、太慢在梯上挨打无还手感
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Climb",
		meta = (ClampMin = "60.0", ClampMax = "320.0"))
	float ClimbSpeedCmPerSec = 175.f;
	// 顶部翻越落点在墙后的距离（cm，局部 X=-此值）：须落在
	// 平台内且胶囊（半径 42）不压栏杆/墙体，摆放表逐处核
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Climb",
		meta = (ClampMin = "80.0", ClampMax = "320.0"))
	float TopExitBackOffsetCm = 150.f;
	// 关掉只留碰撞/触发（正式网格在蓝图里另摆时用，见类注释）
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Climb|Visual")
	bool bShowVisual = true;

	// 升降中体力消耗（点/秒，毛扣）：生存组件体力恢复
	// 12/秒常开（StaminaRegenPerSec，另有餐食/感染/营地
	// 倍率连乘），毛扣必须盖过恢复、净消耗才是玩家感受
	// 的「每秒数点」——默认 16 毛扣 ≈ 净 -4/秒（无倍率
	// 时），满体力连续升降约 25 秒、爬满瞭望塔 3.2 秒
	// 净耗约 13 点；与疾跑毛扣 18/秒同量级略低。改小到
	// ≤12 等于不扣（恢复盖过），别调回假消耗。
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Climb|Stamina",
		meta = (ClampMin = "0.0", ClampMax = "40.0"))
	float ClimbStaminaDrainPerSec = 16.f;
	// 静止悬挂体力消耗（点/秒，毛扣）：默认 13 ≈ 净
	// -1/秒，满体力挂梯约 100 秒才耗尽——挂着观察/等
	// 感染者散开可行，但不能无限挂。同样须 >12 才生效。
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Climb|Stamina",
		meta = (ClampMin = "0.0", ClampMax = "40.0"))
	float HangStaminaDrainPerSec = 13.f;
	// 程序化攀爬姿态开关：关掉只扣体力、不动网格（正式
	// 攀爬动画 AnimBP 接入后在蓝图关掉本项防双重摆动）。
	// 流畅档/热降级时幅度自动减弱（见 .cpp 姿态更新），
	// 本开关是总闸、不替代画质门控。
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Climb|Pose")
	bool bEnableProceduralClimbPose = true;
	// 升降中前倾角（度，朝攀爬面俯身；悬挂时取约六成
	// 并叠呼吸微动）。只动网格相对变换、不动胶囊/相机。
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Climb|Pose",
		meta = (ClampMin = "0.0", ClampMax = "20.0"))
	float ClimbPoseLeanDegrees = 7.f;
	// 升降中左右摆幅（cm，网格横向偏移；侧倾角按此
	// 比例派生）。悬挂呼吸摆幅约为其四分之一。
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Climb|Pose",
		meta = (ClampMin = "0.0", ClampMax = "10.0"))
	float ClimbPoseSwayCm = 3.5f;

	UPROPERTY(BlueprintAssignable, Category = "Climb")
	FOnLDClimbableClimbChanged OnClimbStarted;
	UPROPERTY(BlueprintAssignable, Category = "Climb")
	FOnLDClimbableClimbChanged OnClimbEnded;
	// 体力耗尽脱离提示 hook（见委托声明注释；无订阅时
	// 只有日志，集成层绑上后转既有 Toast）
	UPROPERTY(BlueprintAssignable, Category = "Climb")
	FOnLDClimbStaminaExhausted OnClimbStaminaExhausted;

	// 有效高度/宽度（钳制后口径，主角状态机与视觉共用，
	// 防蓝图误写极端值把翻越落点送进地里/天上）
	UFUNCTION(BlueprintPure, Category = "Climb")
	float GetEffectiveHeightCm() const
	{
		return FMath::Clamp(HeightCm, 180.f, 1200.f);
	}
	UFUNCTION(BlueprintPure, Category = "Climb")
	float GetEffectiveWidthCm() const
	{
		return FMath::Clamp(WidthCm, 70.f, 320.f);
	}
	UFUNCTION(BlueprintPure, Category = "Climb")
	bool IsOccupied() const { return CurrentClimber.IsValid(); }
	// 交互提示（主角 Interact 失败/引导文案用，与其它
	// World Actor 的 GetInteractPrompt 同口径）
	UFUNCTION(BlueprintPure, Category = "Climb")
	FText GetInteractPrompt() const;
	// 统一交互入口（主角 Interact 射线命中后调用）：只认
	// 主角，转发主角 TryStartClimbing 做距离/状态校验；
	// 感染者/NPC 调进来直接 false（不攀爬口径在源头守住）
	UFUNCTION(BlueprintCallable, Category = "Climb")
	bool Interact(AActor* Interactor);

	// 占用登记（主角状态机调用）：已被他人占用返回 false；
	// 同一人重复登记幂等返回 true。成功广播 OnClimbStarted。
	bool TryBeginClimb(ALDPlayerCharacter* Player);
	// 释放占用（主角脱离/翻越/死亡/读档时调用）：非占用者
	// 调用无动作。释放广播 OnClimbEnded。
	void EndClimb(ALDPlayerCharacter* Player);

private:
	UFUNCTION()
	void HandleTriggerBeginOverlap(UPrimitiveComponent* OverlappedComponent,
		AActor* OtherActor, UPrimitiveComponent* OtherComp,
		int32 OtherBodyIndex, bool bFromSweep, const FHitResult& SweepResult);
	UFUNCTION()
	void HandleTriggerEndOverlap(UPrimitiveComponent* OverlappedComponent,
		AActor* OtherActor, UPrimitiveComponent* OtherComp,
		int32 OtherBodyIndex);

	// 按 HeightCm/WidthCm/Kind 同步碰撞盒与视觉拼装
	// （OnConstruction 与 BeginPlay 共用；bApplyTint 时
	// 建 MID 染色，编辑器构造期不建材质防脏资产）。
	// 运行时改 HeightCm 等字段后请手动调本函数同步。
	void SyncGeometry(bool bApplyTint, bool bLoadMeshes = true);
	void ApplyTint(UMaterialInstanceDynamic*& Mid,
		UStaticMeshComponent* MeshComp, const FLinearColor& Color);

	// 占用期间 20Hz 一拍：扣体力（耗尽则广播+脱离）与
	// 程序化姿态更新。只在 TryBeginClimb 成功后启动、
	// EndClimb/EndPlay 清除，非攀爬零负载、无常驻 Tick。
	void TickClimbEffort();
	// 清定时器并把攀爬者网格还原到上梯前相对变换
	// （幂等：重复调用/网格已失效都安全）
	void StopEffortTimerAndRestorePose();

	// 当前攀爬者（弱引用；被销毁/流式卸载自动失效，
	// IsOccupied 随之恢复可用，不留死占用）
	TWeakObjectPtr<ALDPlayerCharacter> CurrentClimber;
	FTimerHandle ClimbEffortTimer;
	// 程序化姿态状态：上梯时捕获的网格原相对变换与
	// 网格弱引用（脱离原样还原，防摆动残留串到步行；
	// 护甲表现件挂胶囊根不随网格摆，属已知粗糙点，
	// 与摩托骑姿同口径，正式 AnimBP 到位后整套替换）
	TWeakObjectPtr<USkeletalMeshComponent> PosedMesh;
	FTransform SavedMeshRelativeTransform;
	bool bPoseCaptured = false;
	// 姿态相位（周期数）与升降/悬挂混合（0=悬挂呼吸、
	// 1=升降摆动，逐拍插值防启停幅度跳变）
	float ClimbPosePhaseCycles = 0.f;
	float ClimbPoseMoveBlend = 0.f;
	// 占位染色 MID（BeginPlay 建一次缓存，EndPlay 随 Actor 销毁）
	UPROPERTY()
	UMaterialInstanceDynamic* RailTintMaterial = nullptr;
	UPROPERTY()
	UMaterialInstanceDynamic* RungTintMaterial = nullptr;
	UPROPERTY()
	UMaterialInstanceDynamic* WallTintMaterial = nullptr;
};

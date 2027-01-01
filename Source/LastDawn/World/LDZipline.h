#pragma once
#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "LDZipline.generated.h"

class UBoxComponent;
class USceneComponent;
class USphereComponent;
class UStaticMeshComponent;
class UMaterialInstanceDynamic;
class ALDZipline;
class ALDPlayerCharacter;

// 滑行开始/结束（占用登记成功/释放时广播）：音效/任务/引导
// 层可绑它接滑索声或教学步，本类不直接播声音、不碰 HUD。
// 结束原因（到达终点/中途跳下/受击/死亡）不区分，需要时由
// 主角侧状态判断，委托只报「谁在滑哪一条」，同攀爬口径。
DECLARE_DYNAMIC_MULTICAST_DELEGATE_TwoParams(FOnLDZiplineRideChanged,
	ALDZipline*, Zipline, AActor*, Rider);

// ============================================================================
// 滑索（2027-01-01 Traversal 批，World/LDZipline）
//
// 玩法口径（状态机在主角 ALDPlayerCharacter，本类只管几何、
// 占用与就近登记，同 ALDClimbable 分工）：
// - 两锚点：Actor 原点 = 起点锚点（绳索高处固定点），终点
//   锚点 = 原点 + EndAnchorOffset（局部偏移，Actor yaw 决定
//   滑行方向；摆放表给世界起终点，脚本换算 yaw 与偏移）。
//   终点必须低于起点（落差 >= MinDropCm），否则拒绝上索——
//   滑索只下行，不做上行索道。感染者不滑索：触发球只认
//   主角、AI 无任何滑索接线，高处滑走是玩家专属撤离通道。
// - 上索：走进起点触发球即登记候选（事件驱动），按交互钮
//   （触屏 BtnInteract / 键鼠 E 共用 ALDPlayerCharacter::
//   Interact，射线命中 StartHitBox 或近距候选兜底）上索；
//   主角吸附到绳下 HangBelowRopeCm 的悬挂点、面朝滑行方向，
//   沿索滑动，终点前 EndClearanceCm 自动下索落地；滑动中
//   跳跃键中途跳下（保留动量+上抛），交互钮再按直接松手
//   下落，受击脱离。滑动中武器攻击禁用（主角 IsZiplining
//   守卫，口径同骑乘 IsRidingMotorcycle）。
// - 速度：初速 BaseSpeedCmPerSec，沿索重力分量加速
//   （g * 落差/索长 * GravityAccelFactor，系数 <1 模拟滑轮
//   摩擦/风阻），钳 MaxSpeedCmPerSec。驱动在主角侧：
//   MOVE_Flying + 仅滑动期间 20Hz 定时器写速度（同攀爬），
//   本类无 Tick、无定时器，空闲零开销；滑轮小车视觉由主角
//   定时器顺带调 SetTrolleyProgress 挪位，不另开更新。
// - 坠落口径与现有坠落一致：下索/跳下后走主角 Landed
//   结算（安全高度 350cm、超高线性扣血+骨折骰）；中途
//   松手/跳下的受控下落额外放宽安全高度
//   ZiplineDetachSafeBonusCm（同攀爬脱离口径），终点自动
//   下索落差小（悬挂点脚底离地约 1m 内）恒安全。数值与
//   结算全在主角侧，本类不另写一份坠落逻辑。
// - 占用：同时只允许一名滑行者（单人游戏即主角一人）；
//   已被占用时 TryBeginRide 返回 false，不抢占不排队。
//
// 手机架构：无 Tick。接近登记走触发球 BeginOverlap/
// EndOverlap 事件；视觉为引擎基础形拼装（绳索 1 细圆柱 +
// 起终点锚柱 2 + 滑轮小车/吊带 2，共 5 件），无碰撞
// （StartHitBox 除外）、不投阴影、不吃贴花，默认均衡档
// 每条至多 5 个 draw call；末世灰黄/锈色染色非白膜。
// 材质槽：各视觉件只用基础形自带材质槽 0 + MID 染色
// （Color/BaseColor/Tint 参数，储物箱/攀爬物同口径）；
// 正式绳索/锚柱网格到位后在蓝图里关 bShowVisual 并摆
// 正式件即可，几何口径不变（编辑器里换材质走槽 0）。
// 画质三档/热降级不缩放本视觉（静态小件、无逐帧成本）。
//
// 存档：滑行是瞬时状态，不进存档、不升存档版本；读档/死亡
// 主角强制下索（见主角 HandleLoadFinishedForStealth 与死亡
// 处理）。ZiplineId 只是摆放/校验认领标记（同 ClimbId），
// 不进存档；重复/为空会让脚本认领串处，校验脚本拦下。
//
// ⚠️ 未编译验证（本机无 UE 环境），数值待真机手玩回校。
// ============================================================================
UCLASS(Blueprintable)
class LASTDAWN_API ALDZipline : public AActor
{
	GENERATED_BODY()
public:
	ALDZipline();
	virtual void BeginPlay() override;
	virtual void EndPlay(const EEndPlayReason::Type EndPlayReason) override;
	virtual void OnConstruction(const FTransform& Transform) override;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Zipline")
	USceneComponent* SceneRoot;
	// 起点交互命中盒（罩住起点锚点/锚柱顶）：Visibility 供
	// 主角 Interact 射线命中、Pawn 防穿锚柱（攀爬 HitBox
	// 同口径）。上索吸附点在锚点前方 StartClearanceCm，
	// 胶囊不与本盒重叠。
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Zipline")
	UBoxComponent* StartHitBox;
	// 起点就近登记触发球（球心在上索悬挂点，只与 Pawn 重叠）：
	// 主角进登记候选、出注销，Interact 近距兜底据此上索
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Zipline")
	USphereComponent* StartTriggerSphere;
	// 绳索占位视觉（细长圆柱，起终点锚点间拉直；无下垂弧，
	// 正式绳索/缆线网格到位后关 bShowVisual 替换）
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Zipline|Visual")
	UStaticMeshComponent* RopeMesh;
	// 起点锚柱（自锚点向下 StartPostLengthCm，落到平台/地面）
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Zipline|Visual")
	UStaticMeshComponent* StartPostMesh;
	// 终点锚柱（自终点锚点向下 EndPostLengthCm 落地）
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Zipline|Visual")
	UStaticMeshComponent* EndPostMesh;
	// 滑轮小车（骑在绳上的小盒，滑动中随进度挪位、空闲停
	// 在上索点；吊带自小车垂到悬挂点上方）
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Zipline|Visual")
	UStaticMeshComponent* TrolleyMesh;
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Zipline|Visual")
	UStaticMeshComponent* StrapMesh;

	// 摆放/校验认领标记（不进存档，见类注释）：每条唯一，
	// 如 Zip_Camp_Tower / Zip_Overpass_West。
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Zipline")
	FName ZiplineId = NAME_None;
	// 终点锚点相对起点锚点的局部偏移（cm）：X 为水平滑行
	// 距离（Actor yaw 朝向终点）、Z 为负落差。摆放脚本按
	// 世界起终点换算写入，校验脚本核对漂移。
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Zipline")
	FVector EndAnchorOffset = FVector(2000.f, 0.f, -500.f);
	// 起点交互半径（cm）：玩家中心到上索悬挂点在此内可上索，
	// 触发球半径与主角距离校验共用此值。260 约站在锚柱旁
	// 一步内（攀爬上梯上限 240 同量级，防隔空瞬移上索）。
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Zipline",
		meta = (ClampMin = "120.0", ClampMax = "420.0"))
	float InteractRadiusCm = 260.f;
	// 悬挂距离（cm）：绳索到玩家胶囊中心的竖直距离。110 时
	// 头顶（中心+96）距绳 14cm（手抓滑轮吊带），脚底在绳下
	// 206cm；起点锚点高出站立面 212cm 时上索脚底刚离台面。
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Zipline",
		meta = (ClampMin = "70.0", ClampMax = "220.0"))
	float HangBelowRopeCm = 110.f;
	// 上索/下索距锚点的沿索净空（cm）：吸附点避开锚柱与
	// 平台栏杆/桥面边缘（胶囊半径 42 + 边缘余量），终点前
	// 此距离自动下索不撞终点锚柱。
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Zipline",
		meta = (ClampMin = "60.0", ClampMax = "400.0"))
	float StartClearanceCm = 160.f;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Zipline",
		meta = (ClampMin = "60.0", ClampMax = "400.0"))
	float EndClearanceCm = 160.f;
	// 初速（cm/s）：650 约 23km/h，蹬离平台的起步速度；
	// 步行 450、疾跑 720，滑索起步即快于疾跑才有撤离感。
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Zipline|Speed",
		meta = (ClampMin = "200.0", ClampMax = "1200.0"))
	float BaseSpeedCmPerSec = 650.f;
	// 速度上限（cm/s）：1250 约 45km/h，长索/陡索加速到此
	// 钳住，防终点冲过头撞锚柱/落地速度等效落差过大。
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Zipline|Speed",
		meta = (ClampMin = "400.0", ClampMax = "2000.0"))
	float MaxSpeedCmPerSec = 1250.f;
	// 重力加速系数：沿索加速度 = 980 * (落差/索长) * 此系数。
	// 0.55 模拟滑轮摩擦/风阻；预置三条坡度 0.14~0.28，
	// 加速度约 75~150cm/s^2，2~3 秒滑行末速约 850~1050。
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Zipline|Speed",
		meta = (ClampMin = "0.0", ClampMax = "1.0"))
	float GravityAccelFactor = 0.55f;
	// 最小落差（cm）：终点低于起点不足此值拒绝上索（坡度
	// 太缓滑不动/摆放写反），提示文案见 GetInteractPrompt。
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Zipline",
		meta = (ClampMin = "0.0", ClampMax = "600.0"))
	float MinDropCm = 100.f;
	// 锚柱长度（cm）：起点柱自锚点落到站立面（瞭望塔平台/
	// 桥面/楼板顶，预置三条均为 212）、终点柱自终点锚点
	// 落到地面（预置均为 260）。只影响视觉，不参与判定。
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Zipline|Visual",
		meta = (ClampMin = "0.0", ClampMax = "1200.0"))
	float StartPostLengthCm = 212.f;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Zipline|Visual",
		meta = (ClampMin = "0.0", ClampMax = "1200.0"))
	float EndPostLengthCm = 260.f;
	// 关掉只留碰撞/触发（正式网格在蓝图里另摆时用，见类注释）
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Zipline|Visual")
	bool bShowVisual = true;

	UPROPERTY(BlueprintAssignable, Category = "Zipline")
	FOnLDZiplineRideChanged OnRideStarted;
	UPROPERTY(BlueprintAssignable, Category = "Zipline")
	FOnLDZiplineRideChanged OnRideEnded;

	// 起/终点锚点世界坐标（原点即起点，终点经局部偏移变换）
	UFUNCTION(BlueprintPure, Category = "Zipline")
	FVector GetStartAnchorWorld() const { return GetActorLocation(); }
	UFUNCTION(BlueprintPure, Category = "Zipline")
	FVector GetEndAnchorWorld() const
	{
		return GetActorTransform().TransformPosition(EndAnchorOffset);
	}
	// 索长（cm，起终点直线距离）与落差（cm，起点高-终点高，
	// 为负表示终点更高、不可滑）
	UFUNCTION(BlueprintPure, Category = "Zipline")
	float GetRopeLengthCm() const
	{
		return FVector::Distance(GetStartAnchorWorld(), GetEndAnchorWorld());
	}
	UFUNCTION(BlueprintPure, Category = "Zipline")
	float GetDropCm() const
	{
		return GetStartAnchorWorld().Z - GetEndAnchorWorld().Z;
	}
	// 滑行方向（单位向量，起点指向终点；索长退化时返回零）
	UFUNCTION(BlueprintPure, Category = "Zipline")
	FVector GetRideDirection() const
	{
		const FVector Delta = GetEndAnchorWorld() - GetStartAnchorWorld();
		return Delta.GetSafeNormal();
	}
	// 沿索 DistanceCm 处的绳上点 / 玩家悬挂点（胶囊中心，
	// 绳下 HangBelowRopeCm 竖直垂下）。主角状态机与滑轮
	// 视觉共用，防两处几何口径漂移。
	UFUNCTION(BlueprintPure, Category = "Zipline")
	FVector GetRopePointAt(float DistanceCm) const
	{
		return GetStartAnchorWorld()
			+ GetRideDirection() * FMath::Clamp(DistanceCm, 0.f, GetRopeLengthCm());
	}
	UFUNCTION(BlueprintPure, Category = "Zipline")
	FVector GetHangPointAt(float DistanceCm) const
	{
		return GetRopePointAt(DistanceCm)
			- FVector(0.f, 0.f, FMath::Max(HangBelowRopeCm, 0.f));
	}
	UFUNCTION(BlueprintPure, Category = "Zipline")
	bool IsOccupied() const { return CurrentRider.IsValid(); }
	// 几何是否可滑（索长够容纳两端净空 + 落差达标）：摆放
	// 写错时上索拒绝并在提示里说明，不把人送上坏索。
	UFUNCTION(BlueprintPure, Category = "Zipline")
	bool IsRideableGeometry() const
	{
		return GetRopeLengthCm() > StartClearanceCm + EndClearanceCm + 100.f
			&& GetDropCm() >= FMath::Max(MinDropCm, 0.f);
	}
	// 交互提示（主角 Interact 失败/引导文案用，与其它
	// World Actor 的 GetInteractPrompt 同口径）
	UFUNCTION(BlueprintPure, Category = "Zipline")
	FText GetInteractPrompt() const;
	// 统一交互入口（主角 Interact 射线命中后调用）：只认
	// 主角，转发主角 TryStartZiplining 做距离/状态校验；
	// 感染者/NPC 调进来直接 false（不滑索口径在源头守住）
	UFUNCTION(BlueprintCallable, Category = "Zipline")
	bool Interact(AActor* Interactor);

	// 占用登记（主角状态机调用）：已被他人占用返回 false；
	// 同一人重复登记幂等返回 true。成功广播 OnRideStarted，
	// 滑轮小车回到上索点待命。
	bool TryBeginRide(ALDPlayerCharacter* Player);
	// 释放占用（主角下索/跳下/死亡/读档时调用）：非占用者
	// 调用无动作。释放广播 OnRideEnded，滑轮小车停回上索点
	// （下一位上索者从起点出发，不假装小车自己滑回来——
	// 占位视觉口径，正式版可蓝图接回程动画）。
	void EndRide(ALDPlayerCharacter* Player);
	// 滑轮小车/吊带挪到沿索 DistanceCm 处（主角滑动定时器
	// 每拍调用；空闲不调、零开销）。只动视觉组件相对变换。
	void SetTrolleyProgress(float DistanceCm);

private:
	UFUNCTION()
	void HandleTriggerBeginOverlap(UPrimitiveComponent* OverlappedComponent,
		AActor* OtherActor, UPrimitiveComponent* OtherComp,
		int32 OtherBodyIndex, bool bFromSweep, const FHitResult& SweepResult);
	UFUNCTION()
	void HandleTriggerEndOverlap(UPrimitiveComponent* OverlappedComponent,
		AActor* OtherActor, UPrimitiveComponent* OtherComp,
		int32 OtherBodyIndex);

	// 按 EndAnchorOffset 等字段同步碰撞/触发/视觉拼装
	// （OnConstruction 与 BeginPlay 共用；bApplyTint 时建
	// MID 染色，编辑器构造期不建材质防脏资产）。运行时改
	// EndAnchorOffset 后请手动调本函数同步。
	void SyncGeometry(bool bApplyTint, bool bLoadMeshes = true);
	void ApplyTint(UMaterialInstanceDynamic*& Mid,
		UStaticMeshComponent* MeshComp, const FLinearColor& Color);

	// 当前滑行者（弱引用；被销毁/流式卸载自动失效，
	// IsOccupied 随之恢复可用，不留死占用）
	TWeakObjectPtr<ALDPlayerCharacter> CurrentRider;
	// 占位染色 MID（BeginPlay 建一次缓存，EndPlay 随 Actor 销毁）
	UPROPERTY()
	UMaterialInstanceDynamic* RopeTintMaterial = nullptr;
	UPROPERTY()
	UMaterialInstanceDynamic* PostTintMaterial = nullptr;
	UPROPERTY()
	UMaterialInstanceDynamic* TrolleyTintMaterial = nullptr;
};

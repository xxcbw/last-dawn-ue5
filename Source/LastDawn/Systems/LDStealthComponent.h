#pragma once
#include "CoreMinimal.h"
#include "Components/ActorComponent.h"
#include "LDStealthComponent.generated.h"

class ACharacter;

// ============================================================================
// 蹲伏潜行（2027-01-01）
// - 玩法：蹲伏切换（触屏常驻次级钮 / 键鼠 Ctrl、C / 手柄右摇杆按下，
//   接线在 ALDPlayerCharacter 与 ULDTouchHUDWidget）。蹲伏后胶囊半高
//   96 -> 58（原生 ACharacter::Crouch/UnCrouch + CharacterMovement
//   CrouchedHalfHeight，网格/相机偏移由引擎蹲伏逻辑处理，不手动改
//   胶囊尺寸防脚底穿地/浮空）、移速降为步行速度的 0.45 倍、不能疾跑；
//   感染者发现距离按姿态/速度乘感知倍率（见下表，ALDInfectedAIController
//   每 0.2s 的既有降频 Tick 里乘到昼/夜视距上，真接 AI 不是摆设）。
// - 感知倍率（乘 SightRangeDay 2200 / SightRangeNight 3200）：
//     蹲伏静止 0.35（昼 770 / 夜 1120，最低）
//     蹲行     0.50（昼 1100 / 夜 1600）
//     站立静止 0.85（昼 1870 / 夜 2720）
//     站立步行 1.00（昼 2200 / 夜 3200，与加潜行前恒等，
//                    标准难度既有平衡口径不变）
//     站立疾跑 1.35（昼 2970 / 夜 4320，最高；靠速度判定，
//                    涉水/感染减速到步行档以下自动按步行算）
//   已在追击的感染者另有 1.2 倍脱战滞回（控制器侧），蹲下不会让
//   贴脸追击的感染者当场失忆，要拉开距离才脱战。攻击距离
//   （AttackRange 180）不吃倍率：贴脸蹲着照样被打。
// - 站起净空检查：UnCrouch 前用站立胶囊（半径略缩、半高略减防
//   地面误报）在目标位置做一次重叠阻挡测试，头顶有遮挡时保持
//   蹲伏并返回 false，HUD 弹 Toast 说明，不硬挤进天花板。
// - 手机架构：无 Tick、无定时器。状态只在切换时变，感知倍率是
//   纯查询（读 Owner 速度），由感染者既有 0.2s Tick 调用，
//   默认均衡档零新增常驻负载。不弹窗（站不起来的 Toast 是
//   操作失败反馈，与投掷/维修失败同口径，不是锁帧提示）。
// - 存档：不实现 ILDSystemSerializable、不进存档、不升存档版本；
//   读档完成（ALDPlayerCharacter 绑 OnLoadFinished）与死亡时
//   ResetToStanding() 强制站立，读档默认站立。
// - 只挂主角（玩家）：感染者/NPC 不挂本组件。Owner 须为
//   ACharacter（用原生 Crouch），非 Character 时切换直接失败。
// - 已知边界：感知仍是纯距离球（与既有 AI 同模型），无朝向/
//   视线遮挡判定，隔墙蹲伏与空地蹲伏同倍率。手电/篝火的
//   光源加成由 ULDLightAttractionComponent 提供，与本倍率
//   连乘钳制（叠加口径见其头文件），本组件数值不变。
// ⚠️ 未编译验证（本机无 UE 环境），数值均为骨架值待真机手玩调。
// ============================================================================

// 潜行姿态（感知倍率分档 + HUD/调试显示用）。
UENUM(BlueprintType)
enum class ELDStealthPosture : uint8
{
	CrouchedStill   UMETA(DisplayName = "蹲伏静止"),
	CrouchedMoving  UMETA(DisplayName = "蹲行"),
	StandingStill   UMETA(DisplayName = "站立静止"),
	StandingWalking UMETA(DisplayName = "站立步行"),
	Sprinting       UMETA(DisplayName = "疾跑")
};

// 蹲伏状态变化（切换成功才广播；站起被遮挡挡下不广播）。
// HUD 绑它刷新蹲伏钮标签，不轮询。
DECLARE_DYNAMIC_MULTICAST_DELEGATE_OneParam(FOnLDCrouchChanged, bool, bCrouching);

UCLASS(ClassGroup = (LastDawn), meta = (BlueprintSpawnableComponent))
class LASTDAWN_API ULDStealthComponent : public UActorComponent
{
	GENERATED_BODY()
public:
	ULDStealthComponent();
	virtual void BeginPlay() override;

	// ---- 蹲伏体型/移速（骨架数值，真机手玩后调）----
	// 蹲伏胶囊半高（站立 96，见 ALDPlayerCharacter 构造）：
	// 58 约为站立总高 192 的六成，能钻低矮掩体又不贴地爬行。
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Stealth", meta = (ClampMin = "30", ClampMax = "95"))
	float CrouchHalfHeight = 58.f;
	// 蹲行移速倍率（乘步行速度 450 约 202cm/s；感染/涉水倍率
	// 在主角 Tick 合成处再连乘，见 ALDPlayerCharacter::Tick）。
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Stealth", meta = (ClampMin = "0.1", ClampMax = "1"))
	float CrouchSpeedMultiplier = 0.45f;

	// ---- 感知倍率（乘感染者昼/夜视距，见文件头表）----
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Stealth|Perception", meta = (ClampMin = "0.05", ClampMax = "2"))
	float PerceptionCrouchedStill = 0.35f;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Stealth|Perception", meta = (ClampMin = "0.05", ClampMax = "2"))
	float PerceptionCrouchedMoving = 0.50f;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Stealth|Perception", meta = (ClampMin = "0.05", ClampMax = "2"))
	float PerceptionStandingStill = 0.85f;
	// 站立步行恒等 1.0：不蹲不跑时与加潜行前完全一致，
	// 改这个数等于改标准难度基础视距，慎动。
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Stealth|Perception", meta = (ClampMin = "0.05", ClampMax = "2"))
	float PerceptionStandingWalking = 1.0f;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Stealth|Perception", meta = (ClampMin = "0.05", ClampMax = "2"))
	float PerceptionSprinting = 1.35f;
	// 静止判定速度（cm/s，水平速度低于此算静止；摇杆微推
	// 产生的爬行速度低于此仍算静止，防静止档被噪声吃掉）。
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Stealth|Perception", meta = (ClampMin = "0"))
	float StillSpeedThreshold = 30.f;
	// 疾跑判定速度（cm/s，站立且水平速度高于此算疾跑；
	// 步行 450 / 疾跑 720，取 540 居中，涉水/感染减速后
	// 疾跑速度落到此线以下自动按步行感知，符合「慢下来
	// 就不那么显眼」）。
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Stealth|Perception", meta = (ClampMin = "0"))
	float SprintSpeedThreshold = 540.f;

	UPROPERTY(BlueprintAssignable, Category = "Stealth") FOnLDCrouchChanged OnCrouchChanged;

	// 切换蹲伏。返回是否达成目标状态：站起被头顶遮挡挡下
	// 时返回 false 且保持蹲伏（HUD 据此弹 Toast）；其余
	// 情况（含已在目标状态）返回 true。
	UFUNCTION(BlueprintCallable, Category = "Stealth")
	bool ToggleCrouch();
	UFUNCTION(BlueprintCallable, Category = "Stealth")
	bool SetCrouching(bool bWantCrouch);
	// 强制站立（死亡/读档用）：不做净空检查直接 UnCrouch，
	// 状态变化照常广播让 HUD 钮面跟随。
	UFUNCTION(BlueprintCallable, Category = "Stealth")
	void ResetToStanding();
	// 当前头顶净空是否够站起（未蹲伏恒 true）。简单重叠
	// 测试，见文件头；蓝图/HUD 可预查。
	UFUNCTION(BlueprintPure, Category = "Stealth")
	bool CanStandUp() const;

	UFUNCTION(BlueprintPure, Category = "Stealth")
	bool IsCrouching() const { return bCrouching; }
	// 当前姿态分档（读 Owner 水平速度，纯查询无副作用）。
	UFUNCTION(BlueprintPure, Category = "Stealth")
	ELDStealthPosture GetPosture() const;
	// 当前感知倍率（感染者 AI 乘视距用，纯查询）：姿态倍率
	// x 装备修正（见 SetEquipmentPerceptionMultiplier）。
	UFUNCTION(BlueprintPure, Category = "Stealth")
	float GetPerceptionMultiplier() const;
	// 装备隐蔽修正口（迷彩套 CamoCap/CamoJacket/CamoPants，
	// Docs/CamoSet.md）：外部在装备变更时写入三件连乘值
	// （帽 0.93 x 外套 0.85 x 裤 0.92，整套约 0.727、连乘
	// 钳下限 0.65 在主角重算处，脱下/换装即时恢复），乘进
	// GetPerceptionMultiplier 与姿态倍率连乘；本口钳制
	// 0.5~1.0 是防误填成隐身/反加成的硬守卫（比套装下限
	// 0.65 更宽，不冲突）。不进存档（读档恢复装备经
	// OnEquipmentChanged 重写），无 Tick 轮询。
	UFUNCTION(BlueprintCallable, Category = "Stealth")
	void SetEquipmentPerceptionMultiplier(float Multiplier)
	{
		EquipmentPerceptionMultiplier = FMath::Clamp(Multiplier, 0.5f, 1.0f);
	}
	UFUNCTION(BlueprintPure, Category = "Stealth")
	float GetEquipmentPerceptionMultiplier() const
	{
		return EquipmentPerceptionMultiplier;
	}
	// 移速倍率（主角 Tick 合成 MaxWalkSpeed 用；未蹲伏恒 1）。
	UFUNCTION(BlueprintPure, Category = "Stealth")
	float GetMoveSpeedMultiplier() const
	{
		return bCrouching ? CrouchSpeedMultiplier : 1.f;
	}

private:
	// 把蹲伏参数写进 Owner 的 CharacterMovement（bCanCrouch/
	// CrouchedHalfHeight/MaxWalkSpeedCrouched 初值）并缓存
	// 站立半高；幂等，BeginPlay 与首次切换各调一次兜底
	// （蓝图在 BeginPlay 后改 CrouchHalfHeight 时下次切换
	// 前也会对齐）。Owner 非 ACharacter 时无动作。
	void EnsureMovementConfigured();
	ACharacter* GetOwnerCharacter() const;

	bool bCrouching = false;
	// 装备隐蔽修正（默认 1.0 无修正，见 setter 注释）
	float EquipmentPerceptionMultiplier = 1.0f;
	// 站立胶囊半高缓存（首次配置时从胶囊读，站起净空
	// 检查的目标高度；0=未缓存，检查时回退读胶囊当前值）。
	float StandingHalfHeight = 0.f;
};

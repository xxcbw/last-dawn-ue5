#pragma once
#include "CoreMinimal.h"
#include "Blueprint/UserWidget.h"
#include "TimerManager.h"
#include "Systems/LDWeaponModComponent.h" // ELDWeaponModSlot（改装委托参数）
#include "LDScopeWidget.generated.h"

class UBorder;
class UCanvasPanel;
class UTextBlock;
class ALDPlayerCharacter;

// 瞄准镜开镜状态变化（显示/隐藏）：HUD 绑它同步普通准星显隐
// （镜内不叠普通准星）与清疾跑，不轮询。
DECLARE_DYNAMIC_MULTICAST_DELEGATE_OneParam(FOnLDScopeActiveChanged, bool, bScopeActive);

// 狙击/瞄具开镜覆盖层（纯 C++ UMG，ULDTouchHUDWidget 懒创建：
// 首次按瞄准钮才建，没装瞄具的会话只多一个 Collapsed 控件）。
// 此前开镜只有 HUD 普通准星「+」、相机 FOV 不变、OnAimChanged
// 无消费者；本控件把开镜倍率真正落到相机 FOV + 圆形镜面遮罩。
//
// 显示条件（ResolveMagnification，单一口径）：
// - 当前武器为枪械且瞄具槽装有倍率 >= 1.5 的瞄具（现有
//   Scope4x=4 倍，倍率字段 FLDWeaponModDef::OpticMagnification）；
//   红点瞄具倍率 1.0 不进镜面、保持普通开镜准星原样。
// - 或武器本体自带瞄准镜（ULDWeaponData::ScopeMagnification
//   >= 1.5；长夜狙击步枪默认本体 4 倍镜，见
//   ULDWeaponData::CreateSniperRifleData）。
// - 装了瞄具时以瞄具倍率为准（狙击枪装红点即按 1 倍不开镜，
//   是玩家自己的配装选择）；无瞄具才用武器本体倍率。
// - 无瞄具/近战/弓/空手开镜：本控件恒 Collapsed，HUD 普通
//   准星与原开镜行为逐字不变。
//
// FOV 口径（不要双重缩放）：工程此前无 ADS FOV，本控件是开镜
// FOV 的唯一权威。开镜目标 FOV = 2*atan(tan(基础FOV/2)/倍率)
// （基础 FOV 为开镜前 FollowCamera->FieldOfView，默认 90° 时
// 2x≈53.1° / 4x≈28.1° / 8x≈14.3°）。只写 FollowCamera 一处，
// 不叠加 SpringArm 臂长缩放、不改 PlayerCameraManager；松开/
// 切枪/卸瞄具后 FOV 平滑回基础值并释放捕获，死亡/暂停/挂起/
// 销毁立即恢复，不残留缩放。骑乘相机（LDMotorcycle 独立
// RideCamera）不归本控件管，HUD 在骑乘时不转发开镜状态。
//
// 镜面绘制（无正式贴图，如实说明）：四块炭黑 Border 面板 +
// NativePaint 同心弧线填圆外四角 + 金属圈 + 十字分划（粗细
// 两段）+ 下方 100/200/300/400 距离刻度与数字（分划参考刻度，
// 不是测距读数；工程无测距系统，不假装显示目标距离）。全部
// Slate 基础形绘制，不依赖新贴图资产；正式镜面贴图到位后可
// 在 WBP 子类换底，倍率/FOV/晃动逻辑不变。镜面静止绘制：
// 晃动作用在相机相对旋转上（世界在镜内晃、十字恒居中，与
// GetAim 取相机前向的射击口径一致，准星指哪打哪），遮罩不
// 逐帧重绘，只有倍率/屏息标签变化时失效重绘。
//
// 屏息与晃动：开镜时按住疾跑钮 = 屏息（HUD 转发，疾跑钮本身
// 仍常驻主界面、不进收纳盒；镜内标签明示操作）；键鼠 Shift/
// 手柄疾跑键同效（主角 OnSprintKeyHeldChanged 广播、
// BindToPlayer 时绑定，SetExternalBreathHoldHeld 注入）。
// 触屏与键鼠双来源分开记、任一按住即屏息、全部松开才清
// 体力见底闩锁，互不误清。屏息按
// BreathStaminaPerSec 扣体力（ULD Survival DrainStamina，
// 回复 12/s 之上净扣约 10/s，满体力约屏息 10 秒），体力见底
// 自动松息且须松开疾跑钮再按才重新屏息（防回复抖动反复进出）。
// 晃动幅度随倍率放大、体力越低/血量越低/移动越快晃得越大，
// 屏息时压到约 18%。流畅档与热降级静默减弱晃动幅度并降
// 更新频率（同 LDCameraShake 质量缩放口径），不弹窗、不提示。
// ⚠️ 键鼠开镜（右键瞄准）尚无绑定、开镜状态归 HUD 所有，
// Shift 屏息在镜面已打开时生效（触屏开镜+键鼠屏息可混用）；
// 键鼠开镜待集成接 HUD SetAiming，见 Docs/ScopeOverlay.md。
//
// 刷新模型（手机口径）：无常驻 Tick。仅开镜显示期与 FOV 回落
// 过渡期跑 20~30Hz 定时器（均衡/极致 30Hz，流畅档或热降级
// >=2 步 20Hz），隐藏且 FOV 已恢复即停表，零常驻开销；默认
// 均衡档不开镜时负载与接入前一致。切枪（Combat
// OnWeaponEquipped）/改装变化（WeaponMods OnModsChanged）/
// 死亡（Survival OnDeath）事件驱动复查，开镜中切到无镜武器
// 立即收镜、切到另一把带镜武器直接换倍率不闪烁。暂停/主菜单/
// 死亡流程层由 HUD 调 SetSuspended 立即收镜并恢复 FOV（世界
// 定时器在暂停期冻结，不能等过渡动画走完）。
//
// 落位（HUD 负责）：全屏锚点，Z = ZJoystick+1（遮罩在视角区/
// 摇杆之上，生存条/指南针/Toast/Boss 血条/底中物品栏/右下
// 战斗常驻钮全部在遮罩之上照常可见可点）。根控件恒
// HitTestInvisible：遮罩只挡视线不吃触摸，战斗钮与物品栏
// 可点区域不被覆盖层拦截。横屏全屏口径不变。
// ⚠️ 未编译验证（本机无 UE 环境），真机未验：开镜手感、遮罩
// 边缘观感、晃动幅度均待真机回校。
UCLASS(Blueprintable)
class LASTDAWN_API ULDScopeWidget : public UUserWidget
{
	GENERATED_BODY()
public:
	// 进镜面显示的最小倍率：红点（1.0）与普通机瞄不进镜面，
	// 2x 起显示圆形遮罩。未来 2x/8x 瞄具只填倍率字段即生效。
	static constexpr float MinScopeMagnification = 1.5f;
	// 倍率钳制上限：防数据误填 100 倍把 FOV 压到不可用。
	static constexpr float MaxScopeMagnification = 12.f;
	// 镜面圆半径（设计单位）：设计高 1280 的 43%，直径 1100，
	// 上下各留约 90 给顶中指南针/底中物品栏上方视野。
	static constexpr float ScopeRadiusDesignUnits = 550.f;

	// 屏息每秒体力消耗：须高于体力回复 12/s 才会见底，
	// 22 = 净扣约 10/s（满体力约 10 秒），骨架值待真机回校。
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "LastDawn|UI",
		meta = (ClampMin = "0.0"))
	float BreathStaminaPerSec = 22.f;

	// 基础晃动幅度（度，1 倍时）：实际幅度 = 本值 * 倍率，
	// 再乘体力/血量/移动/屏息/画质因子并钳到 MaxSwayDegrees。
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "LastDawn|UI",
		meta = (ClampMin = "0.0"))
	float BaseSwayDegreesPerMagnification = 0.09f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "LastDawn|UI",
		meta = (ClampMin = "0.0"))
	float MaxSwayDegrees = 0.9f;

	UPROPERTY(BlueprintAssignable, Category = "LastDawn|UI")
	FOnLDScopeActiveChanged OnScopeActiveChanged;

	// 绑定玩家（HUD BindToPlayer/首次开镜时转发）：绑切枪/
	// 改装/死亡委托（换绑先解旧，AddUnique 防重复），绑定后
	// 按当前开镜状态立即复查一次。传 nullptr = 解绑并收镜。
	UFUNCTION(BlueprintCallable, Category = "LastDawn|UI")
	void BindToPlayer(ALDPlayerCharacter* InPlayer);

	// 开镜状态转发（HUD SetAiming 调用）：true 时按当前武器/
	// 瞄具判定进镜或保持普通准星；false 立即收遮罩，FOV 平滑
	// 回落。骑乘等不该开镜的场景由 HUD 传 false。
	UFUNCTION(BlueprintCallable, Category = "LastDawn|UI")
	void SetAiming(bool bInAiming);

	// 流程层挂起（主菜单/暂停/死亡，HUD 既有轮询转发，与
	// Toast/指南针同口径）：true 立即收镜并恢复 FOV/晃动，
	// 不等过渡；false 后若仍在开镜状态则重新判定进镜。
	UFUNCTION(BlueprintCallable, Category = "LastDawn|UI")
	void SetSuspended(bool bInSuspended);

	// 屏息键按住/松开——触屏来源（HUD 把开镜期的疾跑钮转发
	// 到这里，路径不变）。全部来源松开才清体力见底闩锁；
	// 未开镜时按住不预存屏息。
	UFUNCTION(BlueprintCallable, Category = "LastDawn|UI")
	void SetBreathHoldHeld(bool bHeld);

	// 屏息键按住/松开——外部来源（键鼠 Shift/手柄疾跑键，
	// 主角 OnSprintKeyHeldChanged 广播经 HandleSprintKeyHeld
	// 转入；也可由蓝图/其它输入直接调用）。与触屏来源分开
	// 记，松开一处不清另一处。镜内按下同时清疾跑（与触屏
	// 开镜期疾跑钮改作屏息、不触发疾跑同口径）。
	UFUNCTION(BlueprintCallable, Category = "LastDawn|UI")
	void SetExternalBreathHoldHeld(bool bHeld);

	UFUNCTION(BlueprintPure, Category = "LastDawn|UI")
	bool IsScopeActive() const { return bScopeShown; }

	UFUNCTION(BlueprintPure, Category = "LastDawn|UI")
	bool IsBreathHoldHeld() const { return bBreathHeld; }

	UFUNCTION(BlueprintPure, Category = "LastDawn|UI")
	bool IsBreathHolding() const { return bBreathActive; }

	// 当前镜面倍率（未显示时为最近一次判定值/0），验收用。
	UFUNCTION(BlueprintPure, Category = "LastDawn|UI")
	float GetMagnification() const { return Magnification; }

	// 纯函数：基础 FOV + 倍率 -> 开镜 FOV（公式见类注释）。
	// 倍率 <=1 或基础 FOV 非法时原样返回基础 FOV。
	UFUNCTION(BlueprintPure, Category = "LastDawn|UI")
	static float ComputeScopedFOV(float BaseFOVDegrees, float InMagnification);

	// 纯查询：该玩家当前武器/瞄具的开镜倍率（判定口径见类
	// 注释）；无武器/非枪械/无瞄具且本体无镜返回 0，红点 1.0。
	UFUNCTION(BlueprintPure, Category = "LastDawn|UI")
	static float ResolveMagnification(ALDPlayerCharacter* Player);

protected:
	virtual void NativeConstruct() override;
	virtual void NativeDestruct() override;
	virtual int32 NativePaint(const FPaintArgs& Args, const FGeometry& AllottedGeometry,
		const FSlateRect& MyCullingRect, FSlateWindowElementList& OutDrawElements,
		int32 LayerId, const FWidgetStyle& InWidgetStyle, bool bParentEnabled) const override;

private:
	void BuildFallbackIfNeeded();
	// 按 bAiming/bSuspended/存活/当前倍率统一判定显隐与目标
	// FOV。bImmediateHide 时收镜直接恢复 FOV 不走过渡（死亡/
	// 暂停/解绑/销毁）。所有入口（开镜/切枪/改装/挂起）汇到此。
	void RefreshScopeState(bool bImmediateHide);
	void ShowScope(float InMagnification);
	void HideScope(bool bImmediate);
	// 恢复相机：FOV 回基础值、相对旋转回开镜前捕获值、释放
	// 捕获。玩家/相机已失效时只清状态不崩。
	void RestoreCameraImmediate();
	void ApplyCameraState();
	void EnsureUpdateTimer();
	void StopUpdateTimer();
	float DesiredUpdateInterval() const;
	// 画质/热降级晃动缩放（流畅 0.6、热降级每步 -20% 下限
	// 0.4，与 LDCameraShake 同口径，静默不弹窗）。
	static float QualitySwayScale();
	void UpdateBreathAndSway(float DeltaSeconds);
	// 双来源屏息合并：bBreathHeld = 触屏 || 外部；全部松开
	// 时清体力见底闩锁并停屏息（原 SetBreathHoldHeld 松开
	// 语义，拆来源后统一走这里）。
	void RefreshBreathHeld();
	// 清全部屏息来源（松开瞄准/挂起/换绑时，不残留按住态）
	void ClearBreathSources();
	void UpdateInfoLabel();
	void InvalidatePaint();
	void UnbindDelegates();

	UFUNCTION() void HandleUpdateTimer();
	UFUNCTION() void HandleWeaponEquipped(class ALDWeaponBase* Weapon);
	UFUNCTION() void HandleModsChanged(FName WeaponId, ELDWeaponModSlot Slot,
		FName OldModItemId, FName NewModItemId);
	UFUNCTION() void HandlePlayerDeath();
	UFUNCTION() void HandleSprintKeyHeld(bool bHeld);

	TWeakObjectPtr<ALDPlayerCharacter> Player;
	// 委托绑定对象弱引用（换绑/销毁解绑用，仿 HUD 既有口径）。
	TWeakObjectPtr<class ULDCombatComponent> BoundCombat;
	TWeakObjectPtr<class ULDWeaponModComponent> BoundWeaponMods;
	TWeakObjectPtr<class ULDSurvivalComponent> BoundSurvival;

	UPROPERTY() TObjectPtr<UCanvasPanel> ScopeCanvas;
	UPROPERTY() TObjectPtr<UTextBlock> InfoLabel;
	FString CachedInfoText;

	bool bAiming = false;
	bool bSuspended = false;
	bool bScopeShown = false;
	float Magnification = 0.f;

	// 相机捕获：开镜前基础 FOV 与相对旋转。过渡回落期间保留
	// 捕获（中途重新开镜不把已缩放的 FOV 当基础值叠乘）。
	bool bCameraCaptured = false;
	float BaseFOV = 90.f;
	float CurrentFOV = 90.f;
	float TargetFOV = 90.f;
	FRotator BaseCameraRelativeRotation = FRotator::ZeroRotator;
	FRotator CurrentSwayRotation = FRotator::ZeroRotator;

	bool bBreathHeld = false; // 合并值（触屏 || 外部，RefreshBreathHeld 维护）
	bool bBreathHeldTouch = false;
	bool bBreathHeldExternal = false;
	bool bBreathActive = false;
	bool bBreathExhaustedLatch = false;
	float SwayPhase = 0.f;

	FTimerHandle UpdateTimer;
	float ActiveUpdateInterval = 0.f;
	double LastUpdateTime = -1.0;
};

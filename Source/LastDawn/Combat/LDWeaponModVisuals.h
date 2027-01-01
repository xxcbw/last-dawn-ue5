#pragma once
#include "CoreMinimal.h"
#include "Components/ActorComponent.h"
#include "Systems/LDWeaponModComponent.h" // FLDWeaponModLoadout / ELDWeaponModSlot
#include "TimerManager.h" // FTimerHandle（激光束低频截断更新）
#include "LDWeaponModVisuals.generated.h"

class UMaterialInstanceDynamic;
class UMaterialInterface;
class UStaticMesh;
class UStaticMeshComponent;

// ============================================================================
// 武器配件外观挂件（Docs/WeaponMods.md §5.7）：把四槽已装配件在武器
// 模型上显形——瞄具镜筒/红点盒、枪口消音筒/制退器、弹匣加长匣/弹鼓、
// 握把前握把/激光盒/防滑缠带。ALDWeaponBase 构造挂一个本组件，
// RefreshWeaponMods（InitWeapon / 切枪 EquipSlot / OnModsChanged 委托 /
// 读档恢复后显式刷新）把当前方案喂进来重刷，事件驱动、无 Tick、
// 不轮询方案。
// - 手机口径（与主角护甲板片 LDPlayerCharacter 同口径）：引擎
//   BasicShapes 基础形（Cube/Cylinder）缩放拼装 + BasicShapeMaterial
//   动态材质染色，末世低饱和（橄榄/锈铁/暗钢按配件档位区分），
//   非白膜；挂件无碰撞、不生成重叠事件、不投阴影、不吃贴花，
//   默认均衡档不涨阴影/物理负载。热降级静默不弹窗，挂件总量
//   恒小（四槽全装 <= 约 20 件基础形）；只有激光束读画质档/
//   热降级步数静默减弱（见下），静态挂件不读。
// - 零额外负载：挂件池懒创建——武器从未装过配件时一件都不建；
//   建好后复用只切显隐/变换/颜色，不随装卸反复 Spawn/建材质。
//   无配件方案（空 Loadout）= 全部隐藏。
// - 查不到的配件 Id（蓝图覆盖新增件/坏数据）回退该槽位默认件
//   （锈铁基础形），不崩、不留空洞。
// - 贴合位置：四槽锚点是武器本地坐标（+X 朝前、+Z 朝上、原点在
//   武器网格原点）的骨架猜测值，武器正式网格与 WeaponSocket
//   定版后在蓝图 Details 里校准四个 *Anchor 即可，不改代码。
// - 激光束（§5.7）：装 LaserSight 时自镜头点沿武器本地 +X 发一根
//   细圆柱（单网格、无碰撞/无阴影/不吃贴花），长度取武器有效
//   射程并封顶 LaserBeamMaxLengthCm，低频定时器（默认 0.1s，
//   非 Tick）双通道射线做命中截断（与 LDRangedWeapon 同通道
//   口径）。无正式半透明/自发光材质资产，回退 BasicShapeMaterial
//   动态染色 + HDR 亮红（不假装有正式材质，正式材质资产落地后
//   只换母材质）。流畅档缩短/变细/降频、热降级 1 级缩短降频、
//   2 级起静默关闭，恢复后定时器自动续显；卸配件/切武器（武器
//   Actor 隐藏）/销毁（EndPlay）均清除，不残留。
// ⚠️ 未编译验证（本机无 UE5/无显卡），首次在装有 UE5.5 的电脑上
// 编译时需修可能的报错；贴合位置待编辑器校准、未真机验。
// ============================================================================
UCLASS(ClassGroup = (LastDawn), meta = (BlueprintSpawnableComponent))
class LASTDAWN_API ULDWeaponModVisualsComponent : public UActorComponent
{
	GENERATED_BODY()
public:
	ULDWeaponModVisualsComponent();

	// 总开关（关 = 全部隐藏；低端机/调试用，默认开）。
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "WeaponModVisuals")
	bool bVisualsEnabled = true;

	// ---- 四槽锚点（武器本地坐标 cm，挂件规格表在此基础上偏移；
	// 正式武器网格定版后在蓝图校准）----
	// 瞄具：机匣顶部导轨面附近
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "WeaponModVisuals|Anchor")
	FVector OpticAnchor = FVector(2.f, 0.f, 11.f);
	// 枪口：枪管前端，挂件自此向 +X 延伸
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "WeaponModVisuals|Anchor")
	FVector MuzzleAnchor = FVector(36.f, 0.f, 3.f);
	// 弹匣：机匣下方弹匣井口，挂件自此向 -Z 延伸
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "WeaponModVisuals|Anchor")
	FVector MagazineAnchor = FVector(6.f, 0.f, -4.f);
	// 握把：护木下方（前握把/激光）；防滑缠带规格表自带向后
	// 偏移落到后握把处（弓/近战同样按此锚点猜测，待校准）
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "WeaponModVisuals|Anchor")
	FVector GripAnchor = FVector(20.f, 0.f, -4.f);

	// ---- 激光束（仅装 LaserSight 时；盒体/镜头点仍走规格表）----
	// 光束总开关（关 = 只显盒体+镜头点；低端机/调试用，默认开）。
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "WeaponModVisuals|Laser")
	bool bLaserBeamEnabled = true;
	// 光束长度上限 cm：实际长度 = min(武器有效射程, 本上限)，
	// 无武器 Data 时用本上限；40m 与瞄准辅助上限同量级，均衡档
	// 不让一根光束横贯整张地图。命中截断在此长度内做。
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "WeaponModVisuals|Laser",
		meta = (ClampMin = "100.0", ClampMax = "10000.0"))
	float LaserBeamMaxLengthCm = 4000.f;
	// 光束直径 cm（均衡档动态分辨率下太细会闪烁断续，0.5 起步，
	// 真机看不清/太粗在蓝图调）。
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "WeaponModVisuals|Laser",
		meta = (ClampMin = "0.1", ClampMax = "3.0"))
	float LaserBeamDiameterCm = 0.5f;
	// 命中截断更新间隔秒（低频定时器、非 Tick；流畅档/热降级
	// 在此基础上再跳帧降频）。改后下次 RefreshVisuals 生效。
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "WeaponModVisuals|Laser",
		meta = (ClampMin = "0.05", ClampMax = "1.0"))
	float LaserBeamUpdateIntervalSeconds = 0.1f;

	// 按方案重刷四槽外观：空槽隐藏该槽挂件、未知 Id 回退槽位
	// 默认件。由 ALDWeaponBase::RefreshWeaponMods 调用（装/卸/
	// 替换经 OnModsChanged 委托、切武器、读档恢复均汇到此处），
	// 蓝图也可直调做预览。拥有者无根组件时静默隐藏不崩。
	UFUNCTION(BlueprintCallable, Category = "WeaponModVisuals")
	void RefreshVisuals(const FLDWeaponModLoadout& Loadout);

	// 全部隐藏（不销毁池件，复用待下次 RefreshVisuals；激光束
	// 一并隐藏并停截断定时器）。
	UFUNCTION(BlueprintCallable, Category = "WeaponModVisuals")
	void HideAllVisuals();

	// 当前可见挂件数（调试/HUD 自检用；无配件恒 0，激光束可见
	// 时计入 1 件）。
	UFUNCTION(BlueprintPure, Category = "WeaponModVisuals")
	int32 GetVisiblePieceCount() const;

protected:
	// 销毁/关卡卸载：停激光束定时器并隐藏光束（光束组件以武器
	// Actor 为 Outer，随武器一并销毁，不单独残留）。
	virtual void EndPlay(const EEndPlayReason::Type EndPlayReason) override;

private:
	// 挂件池（懒创建、只增不减、复用切显隐）与每件一个的动态
	// 材质实例（建好复用只改颜色参数，同护甲板片口径）。
	UPROPERTY() TArray<TObjectPtr<UStaticMeshComponent>> Pieces;
	UPROPERTY() TArray<TObjectPtr<UMaterialInstanceDynamic>> PieceMaterials;
	UPROPERTY() TObjectPtr<UMaterialInterface> BaseMaterial;
	// 基础形网格缓存：0 Cube / 1 Cylinder（懒加载，加载失败为
	// 空，挂件无网格不崩、其余件照常显）。
	UPROPERTY() TObjectPtr<UStaticMesh> CubeMesh;
	UPROPERTY() TObjectPtr<UStaticMesh> CylinderMesh;

	// 激光束单网格（懒创建、独立于挂件池，池重刷不覆盖其变换；
	// 从未装过激光的武器不建）与它的动态材质。
	UPROPERTY() TObjectPtr<UStaticMeshComponent> LaserBeam;
	UPROPERTY() TObjectPtr<UMaterialInstanceDynamic> LaserBeamMaterial;
	// 当前方案是否装有激光且光束已启用（定时器回调据此续跑；
	// 热降级关闭期间仍为 true，冷却后自动恢复显示）。
	bool bLaserBeamActive = false;
	// 上次射线命中的截断距离 cm（无命中=当时上限；降频跳帧的
	// 回调复用此值只重算档位缩放，不重复射线）。
	float LastLaserHitDistanceCm = 0.f;
	int32 LaserBeamUpdateCounter = 0;
	FTimerHandle LaserBeamTimer;

	FVector AnchorForSlot(ELDWeaponModSlot Slot) const;
	// 取池中第 Index 件，不够则新建（挂拥有者根组件）；失败返回空。
	UStaticMeshComponent* EnsurePiece(int32 Index);
	// 建/取激光束网格（挂拥有者根组件）；失败返回空。
	UStaticMeshComponent* EnsureLaserBeam();
	// 装激光后启用光束：立即算一次截断长度 + 启低频定时器
	// （非游戏世界/编辑器预览只静态显全长，不启表不射线）。
	void StartLaserBeam();
	// 卸激光/全隐藏/销毁：隐藏光束 + 停定时器（不销毁网格，
	// 复用待下次装激光）。
	void StopLaserBeam();
	// 定时器回调：读档位/热降级决定显隐与缩放，按降频节拍做
	// 双通道射线截断（武器 Actor 隐藏时只隐藏不射线）。
	void UpdateLaserBeam();
	// 光束最大长度 cm：min(武器有效射程, LaserBeamMaxLengthCm)，
	// 无武器/Data/射程非正时用上限本身。
	float ComputeLaserBeamMaxLengthCm() const;
	// 按世界长度 cm 写光束相对变换并显示（根组件缩放非 1 时
	// 换算本地长度；直径按档位缩放）。
	void ApplyLaserBeamLength(float WorldLengthCm, float DiameterScale);
};

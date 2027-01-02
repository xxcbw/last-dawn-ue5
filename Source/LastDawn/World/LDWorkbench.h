#pragma once
#include "CoreMinimal.h"
#include "UObject/SoftObjectPtr.h"
#include "GameFramework/Actor.h"
#include "TimerManager.h"
#include "LDWorkbench.generated.h"

class USceneComponent;
class UStaticMeshComponent;
class UBoxComponent;
class UStaticMesh;
class UMaterialInstanceDynamic;
class ALDWorkbench;

// 工作台站类型：与制作系统对齐——三种外观（普通台/铁砧台/磨刀台）
// 对制作组件都登记同一个站标记 "Workbench"（配方
// FLDCraftRecipe.RequiredStation），区别只在默认网格。将来出现
// 独立配方的站（如熔炉）再加枚举值并在 GetStationTag 里分开映射，
// 不要另造一套站标记字符串散落在关卡里。
UENUM(BlueprintType)
enum class ELDWorkbenchStationType : uint8
{
	Workbench, // 普通工作台（Kenney SurvivalKit workbench）
	Anvil,     // 铁砧台（workbench_anvil），站标记同 Workbench
	Grind      // 磨刀台（workbench_grind），站标记同 Workbench
};

// 玩家交互使用工作台（主角 Interact 射线命中后调 Interact 广播；
// 蓝图/HUD 可接音效/提示。制作面板由主角侧经 ALDHUD 打开，见
// LDPlayerCharacter::Interact 工作台分支）
DECLARE_DYNAMIC_MULTICAST_DELEGATE_TwoParams(FOnLDWorkbenchUsed, ALDWorkbench*, Workbench, AActor*, Interactor);

// ============================================================================
// 工作台（营地制作站实体，补齐制作系统一直缺的站标记来源）
// - 站标记接现有制作系统真实接口：玩家进入 StationRadius 时调
//   ULDCraftingComponent::SetNearbyStation(GetStationTag(), true)，
//   离开/销毁时调 false（与 ALDCampfire 烹饪站登记同口径）。废铁
//   护甲套等 RequiredStation="Workbench" 的高级配方由此解锁；
//   基础配方 RequiredStation=None 随身可做，不受本类影响。
// - 手机架构：不开 Tick。1Hz 定时器查玩家距离做站登记（与篝火
//   ProximityCheck 同频同口径）；进出半径最多迟 1 秒登记/注销，
//   Interact 时立即登记不等下一拍。单台一次距离计算，零全图扫描。
// - 占位视觉：StationMesh 软引用默认按站类型指 Kenney SurvivalKit
//   （CC0）workbench/workbench_anvil/workbench_grind 导入后路径
//   （import_cc0_assets.py 推导，与 LDLootDrop 同口径），BeginPlay
//   才同步加载一次并按包围盒归一化到约 180cm 宽、底面贴地（不猜
//   FBX 导入单位）。网格未导入/未 Cook 进包时回退归一化占位盒
//   （180×90×95cm）+ 灰黄低饱和非白材质，注释标明正式网格待换，
//   绝不白膜/隐形。蓝图子类或关卡实例在 BenchMesh 上直接指定了
//   网格时以其为准，不覆盖、不缩放、不染色。
// - 交互：HitBox（盒体）带 Visibility 通道碰撞供主角 Interact
//   射线命中（正式网格简单碰撞不可靠，不靠它），同时挡 Pawn
//   通道防玩家穿台；BenchMesh 本身无碰撞。Interact(Interactor)
//   与 NPC/菜园同签名同口径，距离校验在被交互方。
// - 多台同标记：制作组件 NearbyStations 是集合语义，离开一台会
//   注销标记哪怕还站在另一台旁（与篝火同已知限制）；营地单台
//   场景无此问题，多台普及后需制作线改引用计数。
// - 建造线另有构件表 "Workbench"（LDBuildingComponent，玩家自建
//   工作台）：那是 LDBuildPiece 占位件，尚未接站登记；本类是
//   关卡预置的营地工作台，两者站标记同为 "Workbench"，将来给
//   自建件接登记时复用同一标记即可。
// ⚠️ 未编译验证（本机无 UE 环境），数值均为骨架值待真机手玩调。
// ============================================================================
UCLASS(Blueprintable)
class LASTDAWN_API ALDWorkbench : public AActor
{
	GENERATED_BODY()
public:
	ALDWorkbench();
	virtual void BeginPlay() override;
	virtual void EndPlay(const EEndPlayReason::Type EndPlayReason) override;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Workbench")
	USceneComponent* Root = nullptr;
	// 台面网格：蓝图/关卡可直接指定正式网格；留空则 BeginPlay 按
	// StationMesh 软引用（或站类型默认路径）加载，失败回退占位盒
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Workbench")
	UStaticMeshComponent* BenchMesh = nullptr;
	// 交互/阻挡盒：Visibility 供 Interact 射线命中、Pawn 防穿台
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Workbench")
	UBoxComponent* HitBox = nullptr;

	// 站类型（决定默认网格；站标记映射见 GetStationTag）
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Workbench")
	ELDWorkbenchStationType StationType = ELDWorkbenchStationType::Workbench;
	// 台面网格软引用（只存路径不加载，BeginPlay 解析一次）；
	// 留空按 StationType 用 Kenney SurvivalKit 默认路径
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Workbench|Visual")
	TSoftObjectPtr<UStaticMesh> StationMesh;
	// 归一化目标最大边长（cm）：软引用网格按包围盒缩放到此宽
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Workbench|Visual",
		meta = (ClampMin = "50.0", ClampMax = "400.0"))
	float TargetWidthCm = 180.f;

	// 站登记半径（cm）：玩家在此内高级配方可制作（与篝火烹饪
	// InteractRadius 400 同值，站旁一圈都算数，不用贴脸）
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Workbench",
		meta = (ClampMin = "0.0"))
	float StationRadius = 400.f;
	// 射线交互距离（cm，与主角 InteractRange 350、NPC/菜园对齐）
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Workbench",
		meta = (ClampMin = "0.0"))
	float InteractRange = 350.f;

	UPROPERTY(BlueprintAssignable, Category = "Workbench")
	FOnLDWorkbenchUsed OnWorkbenchUsed;

	// 制作系统站标记（须与配方 RequiredStation 一致）
	UFUNCTION(BlueprintPure, Category = "Workbench")
	FName GetStationTag() const;
	// 站标记静态口（无工作台实例时查「是否在工作台旁」用，如武器
	// 修理 ULDWeaponModComponent::CanRepairWeapon 经制作组件
	// IsNearStation(WorkbenchStationTag()) 判定）；GetStationTag
	// 与此同源，标记字符串只此一处出处，不散写 TEXT("Workbench")。
	static FName WorkbenchStationTag();
	// 玩家当前是否在站登记半径内（以最近一次 1Hz 检查/Interact 为准）
	UFUNCTION(BlueprintPure, Category = "Workbench")
	bool IsPlayerNearby() const { return bPlayerStationNotified; }

	// 统一交互入口（主角 Interact 射线命中本台时调用，与 NPC/菜园
	// 同签名；Interactor 传空按玩家 Pawn 算距离）。超出
	// InteractRange 返回 false；成功立即登记站标记（不等 1Hz
	// 下一拍，面板打开即可做高级配方）并广播 OnWorkbenchUsed。
	UFUNCTION(BlueprintCallable, Category = "Workbench|Interact")
	bool Interact(AActor* Interactor);
	// HUD 交互提示文案（中文直写，未接本地化表）
	UFUNCTION(BlueprintPure, Category = "Workbench|Interact")
	FText GetInteractPrompt() const;

private:
	// 1Hz 距离检查：站登记进出（事件式告知制作组件，不轮询配方）
	void ProximityCheck();
	// 站登记状态切换（进出半径/销毁统一走这里防漏清，同篝火口径）
	void SetStationNotified(bool bNotified, AActor* PlayerActor);
	// 台面视觉落地：蓝图已指定网格不动；否则软引用加载+归一化，
	// 失败回退占位盒+灰黄染色（BeginPlay 一次）
	void ResolveBenchVisual();

	bool bPlayerStationNotified = false;
	// 占位动态材质（仅占位盒创建；UPROPERTY 防 GC）
	UPROPERTY(Transient)
	UMaterialInstanceDynamic* PlaceholderTintMaterial = nullptr;
	FTimerHandle CheckTimer;
	// 检查间隔（秒）：1Hz 足够，Tick 分级口径
	static constexpr float CheckInterval = 1.f;
};

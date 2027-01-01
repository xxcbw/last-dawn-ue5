#pragma once
#include "CoreMinimal.h"
#include "LDBuildPiece.h"
#include "Systems/LDItemTypes.h" // FLDItemAmount（建造造价静态表）
#include "LDWatchtowerBuildPiece.generated.h"

class ALDWatchtower;

// ============================================================================
// 瞭望塔建造件（玩家自建瞭望塔的建造系统接入点，2027-01-01 新增）
//
// 模式同畜牧围栏包装件（ALDLivestockPenBuildPiece）：建造系统
// （ULDBuildingComponent）只认 ALDBuildPiece 子类，构件表 Watchtower
// 行 PieceClass 显式指本类；BeginPlay 在同落点 Spawn 一座真瞭望塔
// ALDWatchtower（WatchtowerId 按落点坐标派生，见下），EndPlay
// （拆除/坍塌/读档重建销毁）连带销毁塔本体，不留无主塔继续警戒/
// 进存档收集。警戒/驻守/警报委托/存档 Export-Import 全在塔本体，
// 与关卡预置塔完全同口径；HUD Toast 绑塔本体的 OnAlertRaised
// （建造完成后建造系统调 HUD RefreshWatchtowerBindings 补绑，
// 流式补绑时器兜底），小地图标记遍历塔本体。
//
// 耐久镜像：建造记录 Health 是权威源，包装件 Health 与之同写
// （ULDBuildingComponent::SetPieceHealth / SpawnActorFor 经本类
// SyncDurability 同步），SyncDurability 再转发塔本体
// ALDWatchtower::SyncDurability——塔耐久归零立即解除警报、修回
// >0 下一拍恢复扫描。两处 Health 不各行其是：外部改耐久一律走
// 建造系统写口，不要直写塔本体 Health。
//
// WatchtowerId 派生（与塔本体 BeginPlay 空 Id 派生同公式）：
// Watchtower_Built_<X/10>_<Y/10>，读档时建造系统按同坐标重生
// 包装件、派生同一 Id，存档段（主线并入 v28）对号 ImportState
// 恢复开关/驻守指派。同落点叠放两塔会撞 Id（建造重叠检查正常
// 情况下不允许叠放）。
//
// 拆除：塔内无内容物可吞（驻守 NPC 不随塔销毁，只失去驻守点），
// CanDemolish 恒真，拆除走 ULDBuildingComponent::CanDemolishPiece
// 统一预检 + DemolishPiece 通用返还比例，本类不另设拦截。
//
// ghost 预览：建造 ghost 是 ALDBuildPiece 基类单例复用 Actor，
// 永不实例化本类，预览不会误生真塔；外观由建造系统按
// ALDWatchtower::GetPlaceholderPartLayouts 共享布局表在 ghost
// 载体上池化拼实形（同畜牧围栏口径）。
//
// 手机架构：无 Tick、无定时器（1Hz 警戒扫描在塔本体）。继承的
// Mesh 只作「已有网格」标记防建造系统套 Prop 占位盒：BeginPlay
// 挂引擎 Cube 后隐藏+无碰撞+不投阴影，均衡档零渲染/阴影开销；
// 塔外观全由本体拼装承担，默认均衡档打开即看得见。
// ⚠️ 未编译验证（本机无 UE 环境），造价/耐久为骨架值待真机调。
// ============================================================================
UCLASS(Blueprintable)
class LASTDAWN_API ALDWatchtowerBuildPiece : public ALDBuildPiece
{
	GENERATED_BODY()
public:
	ALDWatchtowerBuildPiece();
	virtual void BeginPlay() override;
	virtual void EndPlay(const EEndPlayReason::Type EndPlayReason) override;

	// 建造构件 Id（ULDBuildingComponent::DefaultDefs Watchtower 行
	// 行名；建造 UI 列表读构件表自动出现「瞭望塔」）
	static FName BuildPieceId() { return FName(TEXT("Watchtower")); }
	// 建造造价：转发塔本体静态表（Plank14/Wood10/Fiber4/Scrap2，
	// 见 ALDWatchtower::BuildCosts），单源不漂移
	static TArray<FLDItemAmount> BuildCosts();
	// 构件耐久上限 400（与构件表 Watchtower 行 MaxHealth 及塔本体
	// ALDWatchtower::BuildMaxHealth 一致；构造期同步 MaxHealth/Health）
	static constexpr float BuildMaxHealth = 400.f;
	// 落点坐标 -> 自建塔 WatchtowerId（10cm 粒度，与塔本体空 Id
	// 派生同公式；建造吸附下只有同点叠放才会撞 Id）
	static FName DeriveWatchtowerId(const FVector& Location);

	// 本包装件生成的瞭望塔本体（BeginPlay 后有效；拆除/销毁后
	// 弱引用自动失效）。主角 Interact 命中的是塔本体 HitBox，
	// 不经本包装件；本口供调试/UI/存档对号查询。
	UFUNCTION(BlueprintPure, Category = "Watchtower|Build")
	ALDWatchtower* GetWatchtower() const { return Watchtower.Get(); }
	// 耐久同步口（建造系统 SetPieceHealth/SpawnActorFor 调用）：
	// 包装件 Health/MaxHealth 与塔本体同写，上限只升不降
	// （同探照灯 SyncDurability 口径，熟练度增益不被钳回）。
	UFUNCTION(BlueprintCallable, Category = "Watchtower|Build")
	void SyncDurability(float NewDurability, float DurabilityCeiling = 0.f);
	// 是否可拆除：无内容物，恒可拆（见类注释拆除口径）
	UFUNCTION(BlueprintPure, Category = "Watchtower|Build")
	bool CanDemolish() const { return true; }

private:
	// 塔本体弱引用：本体若被别处销毁，本包装件不悬空；EndPlay
	// 时本体仍在则连带销毁（拆除/坍塌/重建口径一致）
	TWeakObjectPtr<ALDWatchtower> Watchtower;
	// 在同落点生成塔本体（Deferred Spawn 先写 WatchtowerId 再
	// FinishSpawning，保证本体 BeginPlay/存档收集时 Id 已就位）
	void SpawnWatchtower();
};

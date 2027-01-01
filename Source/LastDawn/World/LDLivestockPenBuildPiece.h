#pragma once
#include "CoreMinimal.h"
#include "LDBuildPiece.h"
#include "Systems/LDItemTypes.h" // FLDItemAmount（建造造价静态表）
#include "LDLivestockPenBuildPiece.generated.h"

class ALDLivestockPen;

// ============================================================================
// 畜牧围栏建造件（玩家自建围栏的建造系统接入点，2027-01-01 新增）
//
// 为什么是包装件而不是让 ALDLivestockPen 直接改继承 ALDBuildPiece：
// - 建造系统（ULDBuildingComponent）只认 ALDBuildPiece 子类，构件表
//   PieceClass 显式指 C++ 本类（同 RainCollector/StorageBox 口径，
//   不走约定蓝图 BP_Build_LivestockPen，那只是占位件无养殖逻辑）。
// - ALDLivestockPen 本体是普通 AActor 且已接通关卡预置两栏、主角
//   Interact、存档 v24（按 PenId 对号）；改其基类要动构造期 Root
//   组件命名与已序列化关卡引用，风险大且无收益。包装件只负责
//   「建造记录 <-> 围栏本体」的生命周期桥：BeginPlay 在同落点
//   Spawn 一栏真围栏（PenId 按落点坐标派生，见下），EndPlay
//   （拆除/坍塌/读档重建销毁）连带销毁围栏本体。围栏的喂食/
//   产出/收获/存档逻辑零改动、与营地预置栏完全同口径。
// - ghost 预览不受影响：建造 ghost 是 ALDBuildPiece 基类单例复用
//   Actor（ULDBuildingComponent::EnsureGhostActor），永不实例化
//   本类，故预览不会误生真围栏；预览外观为围栏实形——建造系统
//   按 ALDLivestockPen::GetPlaceholderPartLayouts 共享布局表在
//   ghost 载体上池化拼栅栏/棚顶/食槽（无碰撞无阴影、ghost 材质
//   绿/红），切其它构件隐藏池恢复单网格，不再是 Prop 占位盒。
//
// PenId 派生（照雨水收集器落点派生口径）：自建件关卡里没填 Id，
// BeginPlay 按落点坐标派生 LivestockPen_Built_<X/10>_<Y/10>，
// 读档时建造系统按 BuildingData 同坐标重生包装件、派生出同一
// PenId，存档 v24 段（在组件 ImportFromSave 之后执行）对号
// ImportState 恢复畜群/饱食/存货。同落点叠放两栏会撞 Id，存档
// 只捕获第一栏并警告（建造重叠检查正常情况下不允许叠放）。
//
// 拆除保护：栏内有动物或待收存货时 CanDemolish() 为假，集成方
// 须在 ULDBuildingComponent::CanDemolishPiece 里照储物箱/净水器
// 口径查本类并拒绝拆除（防拆栏吞动物/存货、也防读档重建销毁
// 路径无条件返还复制物品）。玩家须先移出动物（放生/屠宰走
// ALDLivestockPen::RemoveAnimal）并收获存货再拆。拆除返还走
// 建造系统通用比例口径（DemolishRefundRatio），本类不另设。
//
// 手机架构：无 Tick、无定时器（产出定时器在围栏本体、5 秒一拍）。
// 继承的 Mesh 组件只作「已有网格」标记防建造系统套 Prop 占位盒
// （120cm 实心盒会堵在栏中央）：BeginPlay 给它挂引擎 Cube 后
// 隐藏+无碰撞+不投阴影，均衡档零渲染/阴影开销；围栏外观全由
// 本体栅栏/棚顶/动物占位拼装承担，默认均衡档打开即看得见。
// ⚠️ 未编译验证（本机无 UE 环境），造价/耐久为骨架值待真机调。
// ============================================================================
UCLASS(Blueprintable)
class LASTDAWN_API ALDLivestockPenBuildPiece : public ALDBuildPiece
{
	GENERATED_BODY()
public:
	ALDLivestockPenBuildPiece();
	virtual void BeginPlay() override;
	virtual void EndPlay(const EEndPlayReason::Type EndPlayReason) override;

	// 建造构件 Id（ULDBuildingComponent::DefaultDefs 新增行行名，
	// 集成方照此加行；建造 UI 列表读构件表自动出现「畜牧围栏」）
	static FName BuildPieceId() { return FName(TEXT("LivestockPen")); }
	// 建造造价（造价即配方，建造系统原子扣除）：木板做栅栏横杆/
	// 棚顶、木材做立柱、纤维绑扎+食槽衬垫。3x3 米栏体比雨水
	// 收集器（木板6+废铁5+纤维3）占地大一圈，造价相应上调；
	// 不用废铁（纯木作围栏，末世营地可就地取材）。
	static TArray<FLDItemAmount> BuildCosts();
	// 构件耐久上限（与构件表 LivestockPen 行 MaxHealth 一致，
	// 集成方加行时填此值；构造期同步 MaxHealth/Health）
	static constexpr float BuildMaxHealth = 250.f;
	// 落点坐标 -> 自建栏 PenId（10cm 粒度，同雨水收集器口径；
	// 建造吸附 300cm 网格下只有同点叠放才会撞 Id）
	static FName DerivePenId(const FVector& Location);

	// 本包装件生成的围栏本体（BeginPlay 后有效；拆除/销毁后
	// 弱引用自动失效）。主角 Interact 射线命中的是围栏本体
	// HitBox，不经本包装件；本口供拆除预检/调试/UI 查询。
	UFUNCTION(BlueprintPure, Category = "Livestock|Build")
	ALDLivestockPen* GetPen() const { return Pen.Get(); }
	// 是否可拆除：栏空且无待收存货才可拆（见类注释拆除保护）。
	// 围栏本体不存在（尚未 BeginPlay/已销毁）按可拆处理，
	// 口径同建造系统对未生成 Actor 的储物箱。
	UFUNCTION(BlueprintPure, Category = "Livestock|Build")
	bool CanDemolish() const;
	// 不可拆除原因（UI Toast 文案；可拆时返回空文本）
	UFUNCTION(BlueprintPure, Category = "Livestock|Build")
	FText GetDemolishBlockReason() const;

private:
	// 围栏本体弱引用：本体若被别处销毁，本包装件不悬空；
	// EndPlay 时本体仍在则连带销毁（拆除/坍塌/重建口径一致，
	// 不留无主围栏继续产出/进存档）
	TWeakObjectPtr<ALDLivestockPen> Pen;
	// 在同落点生成围栏本体（Deferred Spawn 先写 PenId 再
	// FinishSpawning，保证本体 BeginPlay/存档收集时 Id 已就位）
	void SpawnPen();
};

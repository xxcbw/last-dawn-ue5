#pragma once
#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "Systems/LDItemTypes.h"
#include "LDLootDrop.generated.h"

class USphereComponent;
class UStaticMesh;
class UStaticMeshComponent;
class UMaterialInstanceDynamic;
class ALDObjectPool;

// 地面掉落物：走对象池复用，玩家靠近自动吸附拾取进背包。
// 两个来源：感染者死亡掉落（InitDrop，带吸附）与背包丢弃
// （InitDiscardedDrop，不吸附、短延迟后走近拾取，避免刚丢下就被
// 吸回背包、丢弃腾负重失效）。
// 拾取口径：只把背包真正装得下的部分入包，装不下的剩余留在地上
// （Amount 改为剩余数），背包满不吞掉落物；失败后 0.5s 节流重试。
// 手机口径：0.1s 降频 Tick 只做吸附判定，远处直接跳过；无物理模拟（不掉地上滚）。
//
// 掉落物外观（本批新增，见 Docs/LootDropBlueprints.md）：
// InitDrop 时按物品类别（ELDItemCategory，查 LDItems 内置默认表；
// 未知物品按 Misc）选网格/目标尺寸/色调/悬浮旋转，食物/水/医疗/
// 弹药再按 ItemId 细分覆盖网格。网格走下方 EditAnywhere 软引用
// 字段：构造函数已按约定路径预填真实 CC0 导入网格（Kenney
// SurvivalKit/BlasterKit，路径经 import_cc0_assets.py 导入计划
// 核对），所以即使生成点用的是 ALDLootDrop 基类（箭矢回收、
// DiscardLootDropClass 未填时）也有正式模型，不依赖蓝图子类；
// BP_LootDrop（/Game/Loot/Blueprints/BP_LootDrop，
// create_lootdrop_blueprint.py 产物）只是在 CDO 上覆写同一组
// 字段供美术调整。网格加载失败（未导入/未 Cook 进包）回退引擎
// Cube 占位 + 类别色调，不崩、拾取逻辑不受影响；每条路径只
// 同步加载一次并正/负缓存，不在每帧路径上。代码字符串软引用
// Cooker 不自动收集依赖，打包须靠 DefaultGame.ini 的
// DirectoriesToAlwaysCook 带上蓝图目录（集成统一接，见文档）。
// 悬浮旋转复用既有 0.1s 降频 Tick（不新增常驻高频 Tick）：
// 仅玩家在 VisualAnimRadius 内时更新 Mesh 相对位置/朝向，
// 远处零开销；默认均衡档下每堆掉落物至多一个低模静态网格、
// 不投阴影、无碰撞。
UCLASS()
class LASTDAWN_API ALDLootDrop : public AActor
{
	GENERATED_BODY()
public:
	ALDLootDrop();

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Loot") USphereComponent* PickupSphere;
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Loot") UStaticMeshComponent* Mesh;

	UPROPERTY(BlueprintReadOnly, Category = "Loot") FName ResourceName = NAME_None;
	UPROPERTY(BlueprintReadOnly, Category = "Loot") int32 Amount = 0;
	// 本堆中带耐久单件的耐久列表（护甲丢弃保留耐久，拾回不重置）：
	// 每项对应 Amount 里的一件，拾取时先拾这些件（独占背包格）。
	// 普通掉落/无耐久丢弃恒为空。合并多件不同耐久护甲时逐件登记，
	// 不合并成一个耐久值。池复用 InitDrop 时清空。
	UPROPERTY(BlueprintReadOnly, Category = "Loot") TArray<float> PieceDurabilities;
	// 吸附半径 / 拾取半径（cm）
	UPROPERTY(EditAnywhere, Category = "Loot") float MagnetRadius = 320.f;
	UPROPERTY(EditAnywhere, Category = "Loot") float PickupRadius = 90.f;
	// 超时未拾取自动回池（秒），防满地掉落堆积
	UPROPERTY(EditAnywhere, Category = "Loot") float DespawnSeconds = 120.f;

	// —— 分类网格（软引用，BP_LootDrop 在 CDO 上覆写同一组字段；
	// 构造函数预填约定路径，见 LDLootDrop.cpp。留空或加载失败
	// 回退 Cube 占位，不假填不存在的资产）——
	UPROPERTY(EditAnywhere, Category = "Loot|Visual") TSoftObjectPtr<UStaticMesh> ResourceMesh;   // 材料
	UPROPERTY(EditAnywhere, Category = "Loot|Visual") TSoftObjectPtr<UStaticMesh> ConsumableMesh; // 消耗品（通用）
	UPROPERTY(EditAnywhere, Category = "Loot|Visual") TSoftObjectPtr<UStaticMesh> ToolMesh;       // 工具/武器
	UPROPERTY(EditAnywhere, Category = "Loot|Visual") TSoftObjectPtr<UStaticMesh> BuildKitMesh;   // 建造套件
	UPROPERTY(EditAnywhere, Category = "Loot|Visual") TSoftObjectPtr<UStaticMesh> QuestItemMesh;  // 任务物品
	UPROPERTY(EditAnywhere, Category = "Loot|Visual") TSoftObjectPtr<UStaticMesh> MiscMesh;       // 杂项
	// ItemId 细分覆盖（优先于类别网格）：水/食物/医疗/弹药
	UPROPERTY(EditAnywhere, Category = "Loot|Visual") TSoftObjectPtr<UStaticMesh> WaterMesh;
	UPROPERTY(EditAnywhere, Category = "Loot|Visual") TSoftObjectPtr<UStaticMesh> FoodMesh;
	UPROPERTY(EditAnywhere, Category = "Loot|Visual") TSoftObjectPtr<UStaticMesh> MedicalMesh;
	UPROPERTY(EditAnywhere, Category = "Loot|Visual") TSoftObjectPtr<UStaticMesh> AmmoMesh;
	// 外观总开关与倍率（美术在 BP_LootDrop 上调，不必改代码）
	UPROPERTY(EditAnywhere, Category = "Loot|Visual") bool bEnableHoverSpin = true;
	// 类别色调经动态材质实例写 Color/BaseColor/Tint 参数：占位盒
	// 与带同名参数的母材质生效；导入材质无同名参数时自动无-op，
	// 保留网格原色。介意扁平色编码可在 BP_LootDrop 关掉。
	UPROPERTY(EditAnywhere, Category = "Loot|Visual") bool bApplyCategoryTint = true;
	UPROPERTY(EditAnywhere, Category = "Loot|Visual", meta = (ClampMin = "0.1", ClampMax = "3.0")) float VisualScaleMultiplier = 1.f;
	// 悬浮旋转只在玩家此半径内更新（cm），远处不算
	UPROPERTY(EditAnywhere, Category = "Loot|Visual") float VisualAnimRadius = 1500.f;

	// 从池取出后调用（重置资源/数量/计时）；死亡掉落走这条（带吸附）
	UFUNCTION(BlueprintCallable, Category = "Loot") void InitDrop(FName InResource, int32 InAmount, ALDObjectPool* InPool);
	// 背包丢弃专用：不吸附（留在原地，走进 PickupRadius 才拾取），
	// 且生成后 PickupDelaySeconds 内不拾取，防生成点离玩家太近秒回包。
	// 带耐久单件丢弃时自动领取背包登记的待交接耐久
	// （ULDInventoryComponent::ClaimDiscardedDurability，广播同步期间）。
	UFUNCTION(BlueprintCallable, Category = "Loot") void InitDiscardedDrop(FName InResource, int32 InAmount, ALDObjectPool* InPool);
	// 同上并显式指定一件的耐久（>=0 时用它、不再领取待交接；
	// 集成层将来直传耐久时用，现丢弃链走上面的自动领取）。
	UFUNCTION(BlueprintCallable, Category = "Loot") void InitDiscardedDropWithDurability(FName InResource, int32 InAmount, ALDObjectPool* InPool, float InDurability);
	UPROPERTY(EditAnywhere, Category = "Loot") float DiscardPickupDelaySeconds = 1.f;
	// 是否仍是地上有效掉落（未拾完/未超时回池）；丢弃上限统计与合并用
	UFUNCTION(BlueprintPure, Category = "Loot") bool IsActiveDrop() const { return !bPickedUp && Amount > 0 && !IsHidden(); }
	// 是否背包丢弃来源（池复用后来源会变，主角的丢弃堆登记靠它判失效）
	UFUNCTION(BlueprintPure, Category = "Loot") bool IsDiscardedDrop() const { return bDiscardedDrop; }
	// 同种丢弃合并进已有掉落（防逐个丢弃刷满地小堆）：数量累加并刷新超时；
	// 合并件带耐久时同样领取待交接耐久逐件登记，不与已有件耐久混算
	UFUNCTION(BlueprintCallable, Category = "Loot") void MergeAmount(int32 InAmount);
	// 立即回池/销毁（丢弃数量超上限时淘汰最旧一堆用）
	UFUNCTION(BlueprintCallable, Category = "Loot") void ForceDespawn();
	virtual void Tick(float DeltaSeconds) override;

private:
	ALDObjectPool* ObjectPool = nullptr;
	float AgeSeconds = 0.f;
	bool bPickedUp = false;
	bool bNoMagnet = false;           // 丢弃掉落为 true：不向玩家吸附
	bool bDiscardedDrop = false;      // 背包丢弃来源标记（InitDrop 重置为 false）
	float PickupDelayRemaining = 0.f; // >0 时不拾取（丢弃防秒回包）
	float PickupRetryCooldown = 0.f;  // 背包满拾取失败后的重试节流
	void ReturnToPool();

	// —— 外观状态（InitDrop 时按类别定版，Tick 只做悬浮旋转）——
	// 按 ResourceName 查类别并把网格/缩放/色调写到 Mesh 组件；
	// 网格解析失败回退 Cube 占位。池复用每次 InitDrop 都重跑，
	// 同类别命中静态缓存不重复同步加载。
	void ApplyCategoryVisual();
	ELDItemCategory VisualCategory = ELDItemCategory::Misc;
	float VisualHoverBaseZ = 20.f;  // Mesh 相对 Z 基准（悬浮中心）
	float VisualHoverAmpCm = 4.f;   // 上下浮动幅度
	float VisualSpinDegPerSec = 45.f;
	float VisualPhase = 0.f;        // 随机相位，防满地掉落同步浮动
	float VisualYawDeg = 0.f;
	// 色调动态材质（InitDrop 换网格时重建以对齐新网格材质槽 0
	// 的父材质；同网格池复用只改参数不重建）
	UPROPERTY() UMaterialInstanceDynamic* TintMaterial = nullptr;
	TWeakObjectPtr<UStaticMesh> TintMesh;
};

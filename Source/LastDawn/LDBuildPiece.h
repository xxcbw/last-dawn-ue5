#pragma once
#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "LDBuildPiece.generated.h"

class ALDPlayerCharacter;
class UMaterialInstanceDynamic;
class UMaterialInterface;
class UStaticMeshComponent;

// 多件拼装型构件的 ghost 预览单件布局（引擎 Cube 100cm 边长
// 按 Scale 缩放，相对 Actor 原点=地面落点）。本体拼装与
// ghost 共用同一张布局表（如畜牧围栏 ALDLivestockPen::
// GetPlaceholderPartLayouts），预览=实物形状不漂移。PartName
// 供本体构造期作组件名，ghost 池忽略它自生成名。
struct FLDPreviewPartLayout
{
	FName PartName = NAME_None;
	FVector Location = FVector::ZeroVector;
	FVector Scale = FVector::OneVector;
	FRotator Rotation = FRotator::ZeroRotator;
};

// 建造基础：网格吸附放置（地基/墙/篝火等蓝图子类指定网格与造价）。
// 蓝图子类未指定网格时，建造组件会套代码占位盒（ApplyBoxPlaceholder），
// 保证默认构件表（PieceClass=本类）放下去看得见、撞得上，不隐形。
// 同一类也用作放置 ghost 预览载体（SetPreviewAppearance 关碰撞/阴影，
// 材质换动态材质绿/红，见 ULDBuildingComponent ghost API）。
UCLASS()
class LASTDAWN_API ALDBuildPiece : public AActor
{
	GENERATED_BODY()
public:
	ALDBuildPiece();
	UPROPERTY(EditAnywhere, Category="Build") FName CostResource = TEXT("Wood");
	UPROPERTY(EditAnywhere, Category="Build") int32 CostAmount = 10;
	UPROPERTY(EditAnywhere, Category="Build") float MaxHealth = 300.f;
	UPROPERTY(BlueprintReadOnly, Category="Build") float Health = 300.f;
	// 升级档位镜像（0 木质/1 石质/2 加固，权威值在建造记录
	// FLDPlacedBuildRecord.UpgradeTier，生成/升级时由建造组件
	// 同写；关卡预置件恒 0）。只作外观与蓝图查询，不进存档。
	UPROPERTY(BlueprintReadOnly, Category="Build") int32 UpgradeTier = 0;
	// 构件网格（蓝图子类在编辑器里换正式模型；C++ 兜底占位盒也走它）
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category="Build")
	TObjectPtr<UStaticMeshComponent> Mesh;

	UStaticMeshComponent* GetMeshComponent() const { return Mesh.Get(); }
	bool HasMesh() const;

	// 无正式网格时的占位盒：引擎 Cube 按 SizeCm 缩放，底面贴 Actor 原点
	// （原点=地面落点，与建造吸附口径一致）。只在放置/预览时调用一次，
	// 不 Tick；Cube 为引擎内置资产，LoadObject 走引擎缓存不重复载入。
	UFUNCTION(BlueprintCallable, Category="Build")
	void ApplyBoxPlaceholder(const FVector& SizeCm);

	// ghost 预览外观：关碰撞（不挡放置射线/玩家）、关阴影（默认均衡档
	// 不增加阴影开销）、关 Tick，材质槽 0 换调用方给的动态材质
	// （绿=可放/红=不可放）。Material 为空则只关碰撞阴影、保留原材质。
	UFUNCTION(BlueprintCallable, Category="Build")
	void SetPreviewAppearance(UMaterialInterface* Material);

	// 多件拼装 ghost 实形：按布局表用引擎 Cube 拼出构件本体
	// 形状（如畜牧围栏栅栏+棚顶+食槽），统一套 ghost 动态材质
	// （绿/红随 SetPreviewAppearance 与材质参数走）、无碰撞、
	// 无阴影、不参与游戏逻辑；单网格 Mesh 同时隐藏。组件走
	// 本 Actor 内池化复用：池只增不减、件数恒定，只在换构件
	// 时调用，10Hz 预览更新只移 Actor 不新建组件。Cube 加载
	// 失败返回 false 且不改现状，调用方回退占位盒。
	bool SetPreviewParts(const TArray<FLDPreviewPartLayout>& Layouts,
		UMaterialInterface* Material);
	// 退出多件实形：隐藏池内全部件、恢复单网格 Mesh 显示，
	// 切到其它构件时调用防围栏形残留；池保留待下次复用。
	void ClearPreviewParts();

	// 升级档位外观（Docs/BuildingUpgrade.md）：只在生成/升级/读档
	// 重建时调用一次，不 Tick、不逐帧刷材质。石质=灰混凝土色调、
	// 加固=深灰蓝金属色调，默认均衡档打开就能与木质区分；做法是
	// 以网格材质槽 0 现有材质为父级建一个动态材质实例（本 Actor
	// 内复用、只建一次）并写 BaseColor/Tint/Color 向量参数 +
	// Roughness/Metallic 标量（废土母材质 M_Wasteland_Master 与
	// 引擎 BasicShapeMaterial 占位盒各认其中一组，写多余参数名
	// 无副作用）。受损色调：HealthFrac<0.5 时同材质参数混入锈红
	// 暗色（调用方在受损/修理/升级时传当前比例刷新，见建造组件
	// RefreshTierVisual）。Tier<=0 恢复原材质（若曾被本函数换过）。
	// 正式分档模型/材质资产到位后在此换资产，调用口径不变。
	UFUNCTION(BlueprintCallable, Category="Build")
	void ApplyUpgradeTierVisual(int32 Tier, float HealthFrac);

	// 网格吸附：300cm 一格，与《明日之后》式营地建造同尺度（只借玩法尺度，不抄素材）
	static FVector SnapToGrid(const FVector& Location, float GridSize = 300.f);
	UFUNCTION(BlueprintCallable, Category="Build") static bool TryPlace(TSubclassOf<ALDBuildPiece> PieceClass, ALDPlayerCharacter* Player, const FVector& Location, const FRotator& Rotation);

private:
	// 档位动态材质（Transient，只建一次复用）与被换下的原材质
	// 槽 0（Tier 回 0 时恢复；弱引用防材质资产被回收后悬空）。
	UPROPERTY(Transient)
	TObjectPtr<UMaterialInstanceDynamic> TierMaterial;
	TWeakObjectPtr<UMaterialInterface> OriginalMaterial0;
	bool bTierMaterialApplied = false;
	// ghost 多件实形组件池（仅预览载体用，实放构件恒空）：
	// 运行时按需扩容一次后全程复用，退出实形只隐藏不销毁。
	UPROPERTY(Transient)
	TArray<TObjectPtr<UStaticMeshComponent>> PreviewParts;
	bool bPreviewPartsActive = false;
};

#pragma once
#include "CoreMinimal.h"
#include "LDBuildPiece.h"
#include "TimerManager.h"
#include "LDGreenhouse.generated.h"

class ALDCropPlot;
class ALDGreenhouse;
class UBoxComponent;
class UMaterialInstanceDynamic;
class UStaticMeshComponent;

// 温室存档（纯数据，无 UObject 引用，与发酵桶
// FLDFermentBarrelSaveData 同口径）。v34 新增：
// ULDSaveSubsystem 存档时全图收集 ExportState 进
// FLDWorldSaveData.Greenhouses，读档仅当 LoadedSaveVersion
// >= 34 才按 GreenhouseId 对号 ImportState；旧档（v33 及以前）
// 无此字段反序列化为空数组且版本不达标，整段跳过、温室保持
// 关卡/建造初始状态（通风口关闭），不拿默认值覆盖活状态。
// GreenhouseId 唯一标记：关卡预置填 Greenhouse_Camp_01；玩家
// 自建件 BeginPlay 按落点派生 Greenhouse_Built_<X>_<Y>
// （同发酵桶口径，同落点叠放撞 Id 只捕获第一座）。
// 温室位置/耐久走既有建造记录落盘不双存；本结构只存建造记录
// 没有的通风口开关。覆盖地块数/当前季节是运行时推导量，不存。
USTRUCT(BlueprintType)
struct LASTDAWN_API FLDGreenhouseSaveData
{
	GENERATED_BODY()
	UPROPERTY() FName GreenhouseId = NAME_None;
	// 通风口是否打开（关=保温防冻，见类注释）
	UPROPERTY() bool bVentOpen = false;
};

// 修理请求：棚膜破损（耐久 <= BrokenHealthFraction*上限）时
// 玩家交互广播，建造组件绑定处理（自建座走 RepairPiece、预置
// 座按 Greenhouse 构件定义同一造价公式扣料后 RepairGreenhouse
// 回满，材料不足播 PlayUIError + Toast 说明，不假成功；同探照
// 灯/尖刺陷阱口径）。未绑定监听时 Interact 返回 false 并给出
// 失败反馈文案（主角分支转 Toast + PlayUIError）。
DECLARE_DYNAMIC_MULTICAST_DELEGATE_TwoParams(FOnLDGreenhouseRepairRequested,
	ALDGreenhouse*, Greenhouse, AActor*, Interactor);
// 通风口开关切换成功（蓝图接音效/粒子；Toast 由主角交互分支
// 读 GetLastInteractFeedback 转既有单槽 Toast）
DECLARE_DYNAMIC_MULTICAST_DELEGATE_TwoParams(FOnLDGreenhouseVentToggled,
	ALDGreenhouse*, Greenhouse, bool, bVentOpen);
// 庇护状态变化（覆盖地块数/破损生效翻转/通风口切换）：
// UI 提示听这个，不轮询
DECLARE_DYNAMIC_MULTICAST_DELEGATE_OneParam(FOnLDGreenhouseShelterChanged,
	ALDGreenhouse*, Greenhouse);

// ============================================================================
// 温室大棚（营地设施，种植线冬季延伸；末世生存对标《明日之后》
// 种植/营地设施玩法，只借玩法不抄素材）
// - 作用对象是既有种植地块 ALDCropPlot：本类低频扫描覆盖半径
//   内的地块，经地块 SetGreenhouseShelter/ClearGreenhouseShelter
//   真接通生长结算（不是只留接口）：
//   · 通风口关闭（默认）：棚内生长 x1.5、湿度蒸发 x0.7（保湿），
//     且冬季/寒潮冻害免疫（地块冻害累计清零方向衰减、冬季减速
//     不适用）。露天作物冬季生长 x0.35 并累计冻害、寒潮期间
//     冻害累计 x4，累计满 FrostWitherSeconds 枯萎（冻害本体在
//     LDCropPlot::StepGrowth，本类只提供庇护参数）。
//   · 通风口打开：生长 x1.25、湿度蒸发 x1.0，不再防冻（冬季/
//     寒潮减速与冻害照常）——夏季通风换更快生长、入冬前记得
//     关棚的取舍。单一交互键在控制柱上切换通风口。
//   · 棚膜破损（耐久 <= 上限 30%）：庇护整体失效（加速/保湿/
//     防冻全停），交互改为修理请求；修回 30% 以上自动恢复
//     庇护（建造组件修理后调 RefreshShelterNow，建造面板修理
//     靠本类 5 秒一拍自查跟上）。拆除恒可拆（无内容物，棚内
//     作物只是失去庇护，不吞作物；CanDemolishPiece 登记口径）。
// - 覆盖半径 ShelterRadiusCm 默认 420cm：营地菜园 6 块地
//   280cm 间距 3x2 排布（create_main_level.py
//   CROP_PLOT_PLACEMENTS），温室建在菜园中心时最远地块约
//   313cm，420 覆盖全园且容许落点偏差。覆盖判定只看水平
//   距离（地块与温室同在地面层口径），不做遮挡射线。
// - 季节/寒潮查询口径同 ALDSpawnDirector：低频现查玩家 Pawn
//   上的 ULDSeasonComponent::GetCurrentSeason /
//   ULDColdSnapComponent::IsColdSnapActive，不缓存组件指针
//   （主角重生换组件自动跟上，找不到按非冬/无寒潮处理不崩）。
//   本类查气候只为交互提示文案与棚顶状态色；冻害结算在地块
//   侧同口径自查，庇护免疫以地块登记的防冻标记为准。
// - 手机架构：不开 Tick。仅覆盖到地块时跑 5 秒一拍（0.2Hz）
//   定时器复查覆盖/破损/气候，首拍随机错峰；一座地块都没
//   覆盖到时停表零轮询（地块是关卡预置静态件、温室落点静态，
//   覆盖关系只随建造/拆除/修理/开关通风口变化，这些路径都
//   主动 RefreshShelterNow，不靠轮询发现）。流式子关卡晚加载
//   的地块在温室已停表时不会被自动发现，交互/开关通风口时
//   复查补上（已知口径，同建造组件预置件扫描限制）。
// - 建造接线：继承 ALDBuildPiece，配方走建造构件表
//   （ULDBuildingComponent::DefaultDefs 的 Greenhouse 行：
//   木板做框架地梁、废铁做骨架铰链、纤维做棚膜绑扎保温层），
//   PieceClass 显式指本类 C++ 路径，建造放置 Spawn 出的即
//   本类本体；ghost 预览仍是基类占位盒（同发酵桶）。
// - 占位视觉不是白膜：地梁走继承的 Mesh 组件（引擎 Cube
//   压扁+深褐染色，蓝图指定正式网格则不覆盖）；四角立柱、
//   双坡棚顶、通风口盖板、控制柱为引擎基础形染色拼装常驻
//   （灰黄低饱和末世色，棚顶灰绿、破损转锈褐、控制柱锈橙
//   标交互点）。棚体组件全无碰撞（玩家可走进棚内照料作物，
//   不挡感染者/战斗射线，温室不是掩体）；交互盒只罩棚外
//   控制柱（Visibility 通道），瞄准棚内地块的交互射线不会
//   被棚顶截胡。正式网格不染色（拼装件恒染色，同发酵桶）。
// - 交互命名与主角对齐：主角 ALDPlayerCharacter::Interact()
//   射线命中控制柱 HitBox（Visibility 通道）后调本类
//   Interact，与发酵桶/净水器同签名同口径；战斗按钮常驻、
//   物品栏布局不受影响，反馈走 Toast Normal 不弹窗，失败
//   走 PlayUIError（主角分支 ShowMotorcycleActionFeedback）。
// ⚠️ 未编译验证（本机无 UE 环境），数值均为骨架值待真机手玩调。
// ============================================================================
UCLASS(Blueprintable)
class LASTDAWN_API ALDGreenhouse : public ALDBuildPiece
{
	GENERATED_BODY()
public:
	ALDGreenhouse();
	virtual void BeginPlay() override;
	virtual void EndPlay(const EEndPlayReason::Type EndPlayReason) override;

	// 四角立柱（引擎 Cube 拉长，框架色；蓝图可换）
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Greenhouse")
	TArray<UStaticMeshComponent*> PostMeshes;
	// 双坡棚顶（Cube 压扁斜置，状态色见 RefreshVisual）
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Greenhouse")
	UStaticMeshComponent* RoofLeftMesh = nullptr;
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Greenhouse")
	UStaticMeshComponent* RoofRightMesh = nullptr;
	// 通风口盖板（棚顶一侧，开/关转角不同）
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Greenhouse")
	UStaticMeshComponent* VentFlapMesh = nullptr;
	// 控制柱（棚外交互点，锈橙标示；交互盒罩它）
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Greenhouse")
	UStaticMeshComponent* ControlPostMesh = nullptr;
	// 交互盒：只罩控制柱，Visibility 供 Interact 射线命中；
	// 不挡 Pawn（玩家要走进棚内，见类注释）
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Greenhouse")
	UBoxComponent* HitBox = nullptr;

	// 存档对号标记：关卡预置填唯一值（Greenhouse_Camp_01）；
	// 留空则 BeginPlay 按落点坐标派生（自建件口径，见存档注释）
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Greenhouse")
	FName GreenhouseId = NAME_None;
	// 交互距离（cm，与主角 InteractRange 350、发酵桶对齐；
	// 距离按控制柱与棚体中心取近者算，见 Interact）
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Greenhouse",
		meta = (ClampMin = "0.0"))
	float InteractRange = 350.f;
	// 覆盖半径（cm，水平距离）：420 覆盖营地菜园全园，见类注释
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Greenhouse",
		meta = (ClampMin = "0.0"))
	float ShelterRadiusCm = 420.f;
	// 庇护复查间隔（秒）：默认 5 秒 = 0.2Hz，手机低频口径
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Greenhouse",
		meta = (ClampMin = "1.0"))
	float CheckIntervalSeconds = 5.f;

	// 通风口关闭时棚内生长倍率（保温加速）
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Greenhouse|Shelter",
		meta = (ClampMin = "0.1"))
	float ClosedVentGrowthMultiplier = 1.5f;
	// 通风口关闭时棚内湿度蒸发倍率（<1 保湿，浇水间隔延长）
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Greenhouse|Shelter",
		meta = (ClampMin = "0.1", ClampMax = "2.0"))
	float ClosedVentMoistureMultiplier = 0.7f;
	// 通风口打开时棚内生长倍率（通风更快，但不防冻）
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Greenhouse|Shelter",
		meta = (ClampMin = "0.1"))
	float OpenVentGrowthMultiplier = 1.25f;
	// 破损阈值（耐久比例）：<= 本值棚膜破损、庇护失效待修理
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Greenhouse|Shelter",
		meta = (ClampMin = "0.0", ClampMax = "1.0"))
	float BrokenHealthFraction = 0.3f;

	UPROPERTY(BlueprintAssignable, Category = "Greenhouse")
	FOnLDGreenhouseRepairRequested OnRepairRequested;
	UPROPERTY(BlueprintAssignable, Category = "Greenhouse")
	FOnLDGreenhouseVentToggled OnVentToggled;
	UPROPERTY(BlueprintAssignable, Category = "Greenhouse")
	FOnLDGreenhouseShelterChanged OnShelterChanged;

	// 统一交互入口（主角 Interact 射线命中控制柱时调用，与
	// 发酵桶同签名；Interactor 传空按玩家 Pawn 算距离）。
	// 分发：棚膜破损 -> 广播修理请求（建造组件扣料修理并
	// Toast 结果，本函数反馈文案留空防双 Toast）；完好 ->
	// 切换通风口并立即把新庇护参数推给覆盖地块。返回 true
	// 表示已处理；超距/破损但无修理监听返回 false，反馈文案
	// 看 GetLastInteractFeedback（主角分支转 Toast +
	// PlayUIError），状态看 GetInteractPrompt。
	UFUNCTION(BlueprintCallable, Category = "Greenhouse|Interact")
	bool Interact(AActor* Interactor);
	// HUD 交互提示文案（与 Interact 分发一致：破损修理 >
	// 开/关通风口，含覆盖地块数与倍率）；中文直写未接本地化表
	UFUNCTION(BlueprintPure, Category = "Greenhouse|Interact")
	FText GetInteractPrompt() const;
	// 最近一次 Interact 的结果反馈文案（开关通风口成功/失败
	// 原因；修理请求已广播时为空，结果由建造组件 Toast）
	UFUNCTION(BlueprintPure, Category = "Greenhouse|Interact")
	FText GetLastInteractFeedback() const { return LastInteractFeedback; }

	// 立即复查覆盖地块并重推庇护参数（建造/修理/开关通风口/
	// 读档恢复后调用；定时器一拍也走这里）
	UFUNCTION(BlueprintCallable, Category = "Greenhouse")
	void RefreshShelterNow();
	// 预置座修理回耐久（建造组件扣料后调用，钳到上限）；
	// 返回实际回复量。修理后立即复查庇护（破损恢复生效）
	// 并标脏合并自动存。自建座走建造 RepairPiece 后调
	// RefreshShelterNow，不走这里（防双写建造记录）。
	UFUNCTION(BlueprintCallable, Category = "Greenhouse")
	float RepairGreenhouse(float Amount);

	UFUNCTION(BlueprintPure, Category = "Greenhouse")
	bool IsVentOpen() const { return bVentOpen; }
	// 棚膜是否破损（耐久 <= 破损阈值）：破损时庇护失效
	UFUNCTION(BlueprintPure, Category = "Greenhouse")
	bool IsBroken() const;
	// 庇护当前是否生效（未破损；覆盖到地块才有实际作用）
	UFUNCTION(BlueprintPure, Category = "Greenhouse")
	bool IsShelterEffective() const { return !IsBroken(); }
	// 当前覆盖半径内的地块数（最近一次复查结果）
	UFUNCTION(BlueprintPure, Category = "Greenhouse")
	int32 GetCoveredPlotCount() const { return CoveredPlotCount; }
	// 最近一次复查读到的气候（提示文案/棚顶色用；冻害结算
	// 在地块侧自查，不以本缓存为准）
	UFUNCTION(BlueprintPure, Category = "Greenhouse")
	bool IsWinterCached() const { return bCachedWinter; }
	UFUNCTION(BlueprintPure, Category = "Greenhouse")
	bool IsColdSnapCached() const { return bCachedColdSnap; }
	// 拆除守卫：恒可拆（无内容物可吞，棚内作物只失去庇护；
	// 建造组件 CanDemolishPiece 登记口径同瞭望塔）
	UFUNCTION(BlueprintPure, Category = "Greenhouse")
	bool CanDemolish() const { return true; }

	// 存档导出/导入（结构口径见 FLDGreenhouseSaveData 注释）。
	// ImportState 只恢复通风口开关并复查庇护/刷视觉，不广播
	// 开关事件（读档不刷 Toast）；GreenhouseId 以本座配置/
	// 派生为准不被存档覆盖。须在 BeginPlay 之后调用。
	FLDGreenhouseSaveData ExportState() const;
	void ImportState(const FLDGreenhouseSaveData& Data);

private:
	// 定时器一拍：复查覆盖/破损/气候（见 RefreshShelterNow）
	void ShelterCheck();
	// 按覆盖地块数启停 5 秒定时器（一块没覆盖停表零轮询）
	void RefreshTimer();
	// 现查玩家 Pawn 季节/寒潮组件刷新气候缓存（找不到按
	// 非冬/无寒潮，口径同 ALDSpawnDirector 现查）
	void RefreshClimateCache();
	// 占位拼装（引擎基础形+染色，BeginPlay 一次；蓝图已给
	// 组件指定网格时不覆盖）
	void EnsureAssemblyVisuals();
	// 地梁视觉落地：蓝图已指定网格不动；否则占位地梁+深褐
	// 染色（BeginPlay 一次；自建件 BeginPlay 先于建造组件
	// 占位盒检查，HasMesh 为真不会被通用占位盒覆盖）
	void ResolveBodyVisual();
	// 按破损/通风口/气候刷棚顶状态色与通风口盖板转角
	void RefreshVisual();
	// 占位色写入（动态材质实例 Color/BaseColor/Tint 同名
	// 参数，与发酵桶占位色同口径；无 MID 时静默）
	void ApplyPlaceholderTint(UMaterialInstanceDynamic*& Mid,
		UStaticMeshComponent* MeshComp, const FLinearColor& Color);

	bool bVentOpen = false;
	int32 CoveredPlotCount = 0;
	bool bCachedWinter = false;
	bool bCachedColdSnap = false;
	// 上次庇护生效状态（翻转时广播 OnShelterChanged）
	bool bLastShelterEffective = true;
	FText LastInteractFeedback;
	// 覆盖半径内的地块（弱引用，拆除/流式卸载自动失效；
	// EndPlay/移出覆盖时逐块 ClearGreenhouseShelter）
	TArray<TWeakObjectPtr<ALDCropPlot>> TrackedPlots;
	// 占位动态材质（仅占位件创建；UPROPERTY 防 GC）
	UPROPERTY(Transient)
	UMaterialInstanceDynamic* BodyTintMaterial = nullptr;
	UPROPERTY(Transient)
	TArray<UMaterialInstanceDynamic*> PostTintMaterials;
	UPROPERTY(Transient)
	UMaterialInstanceDynamic* RoofLeftTintMaterial = nullptr;
	UPROPERTY(Transient)
	UMaterialInstanceDynamic* RoofRightTintMaterial = nullptr;
	UPROPERTY(Transient)
	UMaterialInstanceDynamic* VentTintMaterial = nullptr;
	UPROPERTY(Transient)
	UMaterialInstanceDynamic* ControlPostTintMaterial = nullptr;

	FTimerHandle ShelterTimer;
};

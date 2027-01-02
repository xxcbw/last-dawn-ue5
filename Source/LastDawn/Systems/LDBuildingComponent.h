#pragma once
#include "CoreMinimal.h"
#include "Components/ActorComponent.h"
#include "Engine/DataTable.h"
#include "Systems/LDItemTypes.h"
#include "Systems/LDSystemSaveData.h"
#include "Systems/LDSystemSerializable.h"
#include "Systems/LDWeatherForecastComponent.h" // ELDForecastAccuracyTier（气象站运行翻转委托参数）
#include "LDBuildingComponent.generated.h"

class ALDBuildPiece;
class ALDSpikeTrap;
class ALDSnareTrap;
class ALDElectricFence;
class ALDAutoTurret;
class ALDSearchlight;
class ALDGreenhouse;
class ALDWeatherStation;
class ALDRadioTower;
class ALDSolarPanel;
class ALDBatteryBank;
class ALDIrrigation;
class ALDWindTurbine;
class ALDScarecrow;
class ULDInventoryComponent;
class ULDSkillComponent;
class UMaterialInstanceDynamic;
class UMaterialInterface;

// 构件类型，决定吸附与支撑规则
UENUM(BlueprintType)
enum class ELDBuildSnapType : uint8
{
	Foundation, // 地基：贴地，结构根节点
	Wall,       // 墙：需地基/地板支撑，朝向量化 90°
	Floor,      // 地板/天花：需墙或地基支撑
	Roof,       // 屋顶：需墙支撑
	Prop        // 家具/篝火等：自由放置，不参与结构
};

// 构件定义（DataTable 行，行名即 PieceId）。未配表时用内置默认构件。
USTRUCT(BlueprintType)
struct LASTDAWN_API FLDBuildPieceDef : public FTableRowBase
{
	GENERATED_BODY()
	UPROPERTY(EditAnywhere, BlueprintReadWrite) FText DisplayName;
	UPROPERTY(EditAnywhere, BlueprintReadWrite) ELDBuildSnapType SnapType = ELDBuildSnapType::Prop;
	UPROPERTY(EditAnywhere, BlueprintReadWrite) TArray<FLDItemAmount> Costs;
	UPROPERTY(EditAnywhere, BlueprintReadWrite) float MaxHealth = 300.f;
	// 实际生成的构件 Actor 类（蓝图子类指定网格）。内置默认构件表
	// （DefaultDefs，代码表、无 DataTable 资产）已按约定路径软引用
	// /Game/Building/Blueprints/BP_Build_<PieceId>.BP_Build_<PieceId>_C
	// （Tools/EditorScripts/create_building_blueprints.py 产物）；
	// DataTable 行未填/填基类时运行时同样按约定路径自动接线。
	// 蓝图未生成/未进包/软引用失效时兜底 ALDBuildPiece 基类占位盒
	// （按 SnapType 给尺寸）并每构件只打一次 Warning，不崩、不再
	// 「只记数据不生成实体」（见 ResolvePieceClass/ValidatePieceDefs）。
	// 注意：代码里的软引用路径 Cooker 不会自动收集依赖，蓝图目录
	// 靠 Config/DefaultGame.ini 的 DirectoriesToAlwaysCook 进包。
	UPROPERTY(EditAnywhere, BlueprintReadWrite) TSoftClassPtr<ALDBuildPiece> PieceClass;
	// 拆除返还比例 0~1（向下取整）
	UPROPERTY(EditAnywhere, BlueprintReadWrite, meta = (ClampMin = "0", ClampMax = "1"))
	float DemolishRefundRatio = 0.5f;
};

DECLARE_DYNAMIC_MULTICAST_DELEGATE_TwoParams(FOnLDBuildChanged, FGuid, PieceId, bool, bPlaced);
DECLARE_DYNAMIC_MULTICAST_DELEGATE_OneParam(FOnLDBuildCollapsed, FGuid, PieceId);
// 构件升级成功（新档位 1 石质/2 加固）：HUD Toast/音效绑它，
// 升级本身的扣料/耐久/外观/存档标脏已在 UpgradePiece 内完成。
DECLARE_DYNAMIC_MULTICAST_DELEGATE_TwoParams(FOnLDBuildUpgraded,
	FGuid, PieceId, ELDBuildUpgradeTier, NewTier);

// ============================================================================
// 建造系统：构件定义 + 网格吸附 + 结构完整性 + 拆除返还。
// - 吸附口径与现有 ALDBuildPiece::SnapToGrid 一致：300cm 一格，
//   结构件朝向量化到 90°，Prop 自由朝向。
// - 完整性：从地基 BFS 传播支撑，跳数越远完整性越低；
//   无支撑（与地基断开）的结构件直接坍塌并连锁重算，事件通知 UI/音效。
// - 只在放置/拆除/受损时重算，不 Tick 轮询（手机省电）。
// - 造价多资源原子扣除（旧 TryPlace 只支持单资源，本组件是其上层替代）。
// - ghost 放置预览：单个复用 Actor（不每帧 Spawn、不 Tick），UI 以
//   低频定时器（放置条 0.1s）调 UpdateGhostPreview 跟随前方落点，
//   合法苔绿/非法锈红（低饱和末世色板）；无碰撞、无阴影，默认均衡
//   档零额外阴影/物理开销。无正式网格时用占位盒，尺寸按 SnapType；
//   多件拼装型构件（畜牧围栏）按本体共享布局表在 ghost 载体上
//   池化拼实形（ALDBuildPiece::SetPreviewParts），切构件隐藏池。
//   真半透明靠 Translucent 父材质 M_LD_GhostPreview（Unlit，
//   GhostColor/Opacity 参数，Tools/EditorScripts/
//   create_ghost_material.py 建）：运行时软引用优先加载它建动态
//   材质并改色，次选合法实例 MI_LD_GhostValid 作父级，都加载不到
//   回退引擎 BasicShapeMaterial 实色预览（不透明但合法性可辨），
//   不崩、不每帧重试（见 EnsureGhostMaterial）。
// - 拆除返还/修理造价有只读查询（GetDemolishRefund/GetRepairCost）
//   供 UI 显示，执行与查询共用同一套公式不漂移。
// - 耐久单一权威源：已生成 Actor 的 Health 是活的权威值（尖刺
//   陷阱自损只改 Actor），建造记录 Health 只是镜像/持久化副本。
//   读口（修理造价/拆除返还/记录副本/导出）一律取
//   GetEffectiveHealth（有 Actor 取 Actor、无 Actor 取记录）；
//   写口一律走 SetPieceHealth 同写记录+Actor；陷阱自损经
//   OnDurabilityChanged 事件镜像回记录，读档恢复经
//   MirrorActorHealth 对齐。不 Tick 轮询同步。
// - 放置/拆除/倒塌（及读档重建）后自动把件数同步给同 Actor 的
//   ULDStoryComponent：CampBuiltPieces + camp_defense_level（Story.md §3.2，
//   映射口径见 LDStoryComponent::RecalculateCampDefenseLevel）；防御件按
//   现有构件类型只认 Wall 墙（瞭望台/陷阱尚无构件定义，新增时在此扩展）。
//   同 Actor 无剧情组件则跳过，不报错。
// - 建筑升级阶梯（Docs/BuildingUpgrade.md）：结构件（地基/墙/
//   地板/屋顶，SnapType != Prop）逐级 木质->石质->加固，耐久
//   上限 x1/x2.2/x4、外观色调可区分、升级耗 Stone/Scrap 等
//   真实物品、保留耐久比例不白嫖满血；Prop 设施不可升级。
//   修理造价/拆除返还基准含已投入升级材料（GetInvestedCosts），
//   档位随建造记录进存档 v30。事件驱动无 Tick，材质只在
//   升级/读档/受损跨半血时刷新。
// ============================================================================
UCLASS(ClassGroup = (LastDawn), meta = (BlueprintSpawnableComponent))
class LASTDAWN_API ULDBuildingComponent : public UActorComponent, public ILDSystemSerializable
{
	GENERATED_BODY()
public:
	ULDBuildingComponent();

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Build")
	UDataTable* PieceTable = nullptr;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Build")
	float GridSize = 300.f;
	// 支撑传播最大跳数：超过则完整性归零坍塌（防悬空长桥无限延伸）
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Build", meta = (ClampMin = "1"))
	int32 MaxSupportHops = 6;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Build", meta = (ClampMin = "1"))
	int32 MaxPieces = 500; // 手机口径上限，防存档/渲染爆炸

	// ghost 半透明父材质（Translucent/Unlit，GhostColor+Opacity 参数）。
	// 软引用：资产由 create_ghost_material.py 在编辑器建，软引用也
	// 供打包收集依赖；未建/未进包时运行时回退实色（见类注释）。
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Build|Ghost")
	TSoftObjectPtr<UMaterialInterface> GhostParentMaterial;
	// 父材质缺失时的次选父级（合法实例，参数同上）；再缺失回退引擎材质。
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Build|Ghost")
	TSoftObjectPtr<UMaterialInterface> GhostValidInstanceMaterial;
	// ghost 不透明度（0.45 与材质实例默认值一致；改这里运行时即生效，
	// 回退实色材质无 Opacity 参数时此值不生效）
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Build|Ghost",
		meta = (ClampMin = "0.05", ClampMax = "0.9"))
	float GhostOpacity = 0.45f;

	UPROPERTY(BlueprintAssignable, Category = "Build") FOnLDBuildChanged OnBuildChanged;
	UPROPERTY(BlueprintAssignable, Category = "Build") FOnLDBuildCollapsed OnPieceCollapsed;
	UPROPERTY(BlueprintAssignable, Category = "Build") FOnLDBuildUpgraded OnPieceUpgraded;

	const FLDBuildPieceDef* FindDef(FName PieceId) const;
	static const TMap<FName, FLDBuildPieceDef>& DefaultDefs();
	UFUNCTION(BlueprintPure, Category = "Build") TArray<FName> GetAllPieceIds() const;

	// 吸附：位置进网格（Z 保留地面高度），结构件 Yaw 量化 90°
	UFUNCTION(BlueprintPure, Category = "Build")
	FTransform SnapTransform(FName PieceId, const FVector& Location, const FRotator& Rotation) const;
	// 放置预检：造价/上限/重叠/支撑。OutReason 给 UI 提示。
	UFUNCTION(BlueprintPure, Category = "Build")
	bool CanPlace(FName PieceId, const FTransform& Snapped, FString& OutReason) const;
	// 放置：扣造价 -> 记记录 -> 生成 Actor（若配了类）-> 重算完整性。返回新构件 Id（无效=失败）。
	UFUNCTION(BlueprintCallable, Category = "Build")
	FGuid PlacePiece(FName PieceId, const FVector& Location, const FRotator& Rotation);
	// 拆除预检：构件不存在或内容非空（储物箱/净水器/畜牧
	// 围栏/捕兽陷阱有猎物）返回 false 并给原因。非空拒绝拆除
	// 且不自动返还内容物（防读档重建时销毁委托无条件返还
	// 复制物品，见 LDStorageChest.h 销毁委托注释）：玩家须先
	// 取空/收获再拆。捕兽陷阱已武装有诱饵可拆、诱饵不返还
	// （见 LDSnareTrap.h CanDemolish）。UI 拆除前先查本函数
	// 给具体失败反馈，DemolishPiece 内再查一遍兜底所有调用方。
	UFUNCTION(BlueprintPure, Category = "Build")
	bool CanDemolishPiece(FGuid Id, FString& OutReason) const;
	// 拆除：按比例返还材料，移除后连锁重算（失去支撑的会坍塌）。
	// 内容非空（储物箱/净水器/围栏/有猎物陷阱）拒绝拆除返回
	// false（见 CanDemolishPiece）。
	UFUNCTION(BlueprintCallable, Category = "Build")
	bool DemolishPiece(FGuid Id);
	// 构件承伤（感染者攻击/爆炸）：血空销毁并连锁重算，无返还。
	UFUNCTION(BlueprintCallable, Category = "Build")
	bool DamagePiece(FGuid Id, float Amount);
	// 修理：消耗造价的一部分（按缺血比例 x 0.5）回满。
	UFUNCTION(BlueprintCallable, Category = "Build")
	bool RepairPiece(FGuid Id);
	// 按 Actor 修理（烛台/鞣皮架等无修理委托的设施交互修理，
	// v40）：自建件按 Actor 对号建造记录走 RepairPiece（造价/
	// 扣料/回满同面板路）；关卡预置件无记录时按 PieceId 构件
	// 定义同一造价公式扣背包材料回满（同灌溉塔预置座口径）。
	// 材料不足/满血/定义丢失返回 false，不免费修理。
	bool RepairActorPiece(ALDBuildPiece* Actor, FName PieceId);
	// 拆除返还预览（与 DemolishPiece 实际返还同公式）；构件不存在返回 false。
	UFUNCTION(BlueprintPure, Category = "Build")
	bool GetDemolishRefund(FGuid Id, TArray<FLDItemAmount>& OutRefund) const;
	// 修理造价预览（与 RepairPiece 实际扣除同公式）；满血时 OutCosts 为空
	// 且返回 true（UI 据此显示「已完好」），构件不存在返回 false。
	UFUNCTION(BlueprintPure, Category = "Build")
	bool GetRepairCost(FGuid Id, TArray<FLDItemAmount>& OutCosts) const;
	// ---- 建筑升级阶梯（木质->石质->加固，Docs/BuildingUpgrade.md）----
	// 是否可升级（结构件且未满档）；不可时 OutReason 给人话原因
	// （构件不存在/设施不可升级/已加固到顶/定义丢失）。材料是否
	// 足够不在此判（UI 用 GetUpgradeCost + 背包 HasItems 显示）。
	UFUNCTION(BlueprintPure, Category = "Build|Upgrade")
	bool CanUpgradePiece(FGuid Id, FString& OutReason) const;
	// 下一档升级造价预览（与 UpgradePiece 实扣同公式，含建造
	// 熟练度折扣）；不可升级返回 false 且 OutCosts 为空。
	UFUNCTION(BlueprintPure, Category = "Build|Upgrade")
	bool GetUpgradeCost(FGuid Id, TArray<FLDItemAmount>& OutCosts) const;
	// 升级执行：原子扣料（材料不足/扣物失败不扣不升）-> 档位+1
	// -> 耐久按原比例换算到新上限（不回满、不清零）-> Actor
	// 上限/外观同步 -> 广播 OnPieceUpgraded + 存档标脏。
	// 失败返回 false 且不改任何数据。
	UFUNCTION(BlueprintCallable, Category = "Build|Upgrade")
	bool UpgradePiece(FGuid Id);
	// 构件当前耐久上限（构件表 MaxHealth x 档位倍率，不含建造
	// 熟练度放置增益）；构件不存在/定义丢失返回 0。UI 耐久%与
	// 拆除预览健康比例统一走这里，不再拿基础上限除升级件。
	UFUNCTION(BlueprintPure, Category = "Build|Upgrade")
	float GetPieceMaxHealth(FGuid Id) const;
	// 档位耐久倍率（唯一出处）：木质 1 / 石质 2.2 / 加固 4。
	UFUNCTION(BlueprintPure, Category = "Build|Upgrade")
	static float UpgradeTierHealthMultiplier(ELDBuildUpgradeTier Tier);
	// 档位中文名（木质/石质/加固），UI 文案共用不散写。
	UFUNCTION(BlueprintPure, Category = "Build|Upgrade")
	static FString UpgradeTierDisplayName(ELDBuildUpgradeTier Tier);
	// 已投入材料基准 = 折扣后建造造价 + 累计升级造价（折扣后）：
	// 修理造价/拆除返还/拆除补齐共用，升级投入不白花也不刷料。
	TArray<FLDItemAmount> GetInvestedCosts(const FLDBuildPieceDef& Def,
		ELDBuildUpgradeTier Tier) const;
	// 最近构件（水平距离，拆除/修理选中用）；MaxDistance 内无构件返回 false。
	UFUNCTION(BlueprintPure, Category = "Build")
	bool FindNearestPiece(const FVector& Location, float MaxDistance,
		FGuid& OutId, float& OutDistance) const;
	// 把已生成 Actor 的当前 Health 镜像回对应建造记录（读档恢复
	// 陷阱耐久后调用，使镜像与权威源一致）；Actor 不在建造表内
	// （关卡预置）返回 false、不做任何事。
	bool MirrorActorHealth(const ALDBuildPiece* Actor);
	// 按 Id 取记录副本（UI 显示名称/耐久，Health 为有效耐久）；
	// 不存在返回 false。
	UFUNCTION(BlueprintPure, Category = "Build")
	bool GetRecordCopy(FGuid Id, FLDPlacedBuildRecord& OutRecord) const;

	// ---- ghost 放置预览（单例复用，UI 低频驱动，无 Tick）----
	// 进入放置模式时调：确保预览 Actor 存在、换上该构件网格/占位盒并显示。
	// 构件未知返回 false（不显示）。重复调用同构件只刷新显示。
	UFUNCTION(BlueprintCallable, Category = "Build|Ghost")
	bool BeginGhostPreview(FName PieceId);
	// 落点更新：吸附后移动预览并按 CanPlace 染绿/红，返回是否可放置。
	// UI 放置条定时器 0.1s 调一次即可，不要每帧调（手机口径）。
	UFUNCTION(BlueprintCallable, Category = "Build|Ghost")
	bool UpdateGhostPreview(const FVector& Location, const FRotator& Rotation);
	// 退出放置模式/关面板时调：隐藏预览（Actor 留待复用，不销毁）。
	UFUNCTION(BlueprintCallable, Category = "Build|Ghost")
	void EndGhostPreview();
	UFUNCTION(BlueprintPure, Category = "Build|Ghost")
	bool IsGhostPreviewActive() const { return bGhostActive; }
	UFUNCTION(BlueprintPure, Category = "Build|Ghost")
	bool IsGhostPlacementValid() const { return bGhostActive && bGhostValid; }

	// 构件表校验：造价为空、MaxHealth<=0 逐条打 Warning（BeginPlay
	// 自动跑一次）；PieceClass 未填/填基类不算问题（运行时按约定
	// 路径自动接线，见 ResolvePieceClass），只打 Log 提示。校验不
	// 同步加载蓝图（手机口径：不在 BeginPlay 载 7 件构件网格），
	// 蓝图缺失在首次放置/预览解析时打一次 Warning 并占位盒兜底。
	// 返回问题条数，0=表数据干净（不保证蓝图资产已生成/进包）。
	UFUNCTION(BlueprintCallable, Category = "Build")
	int32 ValidatePieceDefs() const;

	UFUNCTION(BlueprintPure, Category = "Build")
	TArray<FLDPlacedBuildRecord> GetPieces() const; // 按值返回，Health 为有效耐久
	UFUNCTION(BlueprintPure, Category = "Build")
	int32 GetPieceCount() const { return Pieces.Num(); }
	// 实际放置造价（建造熟练度折扣后：-1%/级、10级九一折，
	// 逐项向上取整、下限 1 防免费刷构件；1级/无技能组件 =
	// Def.Costs 原样）。CanPlace 检查、PlacePiece 实扣、拆除
	// 返还基准、UI 显示共用此口，显示与实扣不漂移。
	TArray<FLDItemAmount> GetEffectiveCosts(const FLDBuildPieceDef& Def) const;

	// 读档后按记录重建 Actor 并重算完整性
	void RebuildActors();
	FLDBuildingSaveData ExportState() const;
	void ImportState(const FLDBuildingSaveData& Data);
	virtual void ExportToSave(ULDSaveGameEx* Save) const override;
	virtual void ImportFromSave(const ULDSaveGameEx* Save) override;

protected:
	virtual void BeginPlay() override;
	virtual void EndPlay(const EEndPlayReason::Type EndPlayReason) override;

private:
	TArray<FLDPlacedBuildRecord> Pieces;
	TMap<FGuid, TWeakObjectPtr<ALDBuildPiece>> SpawnedActors;

	// ghost 预览状态：Actor/MID 全程复用只建一次，退出放置只隐藏。
	UPROPERTY() TObjectPtr<ALDBuildPiece> GhostActor;
	UPROPERTY() TObjectPtr<UMaterialInstanceDynamic> GhostMaterial;
	FName GhostPieceId = NAME_None;
	bool bGhostActive = false;
	bool bGhostValid = false;
	bool bGhostColorSet = false; // false=下次 Update 必须刷色（换构件/重开）
	bool bGhostMaterialResolved = false; // 材质父级只解析一次（不重试刷日志）
	bool bGhostTranslucent = false; // true=半透明父材质，false=实色回退
	// PieceClass 缺失/失效已警告过的构件（每构件只打一次，防刷屏）
	mutable TSet<FName> WarnedMissingPieceClass;
	// 已解析的正式构件类缓存（弱引用防 GC 后悬空，被回收则重载）；
	// 解析失败的构件进负缓存，本组件生命周期内不再重试同步加载
	// （蓝图在编辑器后生成时新 PIE 的新组件会重新解析）。
	// 前提：PieceTable 在 BeginPlay 后不换表（蓝图默认值口径）。
	mutable TMap<FName, TWeakObjectPtr<UClass>> ResolvedPieceClasses;
	mutable TSet<FName> FailedPieceClassLoads;

	// 解析构件 Actor 类：表里填了正式子类且能载入用它；未填/填
	// 基类/失效时按约定路径 BP_Build_<PieceId> 自动接线；约定蓝图
	// 也载不到才兜底 ALDBuildPiece 基类占位盒 + 一次 Warning，
	// 永不返回 nullptr。结果正/负缓存，只在首次放置/读档/进
	// ghost 预览时同步加载，不在每帧路径上。
	UClass* ResolvePieceClass(FName PieceId, const FLDBuildPieceDef& Def) const;
	// 无正式网格时的占位盒尺寸（cm），按 SnapType：墙薄而高、地基/地板/
	// 屋顶一格见方薄板、设施小箱。ghost 与实放共用，预览=实物大小。
	static FVector PlaceholderSizeFor(ELDBuildSnapType Type);
	bool EnsureGhostActor();
	// 解析 ghost 动态材质父级（只跑一次）：半透明父材质软引用 ->
	// 合法实例软引用 -> 引擎 BasicShapeMaterial 实色回退。
	// 返回 GhostMaterial 是否可用；全失败则预览保留原材质不崩。
	bool EnsureGhostMaterial();
	void ApplyGhostMesh(const FLDBuildPieceDef& Def);
	void SetGhostValidColor(bool bValid);

	ULDInventoryComponent* GetInventory() const;
	// 同体技能熟练度组件（建造增益来源）；无则 nullptr，增益恒等。
	ULDSkillComponent* GetSkills() const;
	// 耐久上限（含建造熟练度增益 +2%/级、10级 x1.18）：新建
	// 构件初始耐久与 SetPieceHealth 钳制共用；无技能组件 =
	// Def.MaxHealth。熟练度只涨不跌，上限单调不缩，已建构件
	// 不回溯涨耐久、也不因钳制被削（见 SetPieceHealth）。
	float GetDurabilityCeiling(const FLDBuildPieceDef& Def) const;
	// 同上含档位倍率：Def.MaxHealth x 档位倍率 x 熟练度增益。
	// SetPieceHealth 钳制/升级换算用；旧签名恒等木质档。
	float GetDurabilityCeiling(const FLDBuildPieceDef& Def,
		ELDBuildUpgradeTier Tier) const;
	// 某一档的升级造价原表（未折扣）：按 SnapType 给 Stone/
	// Scrap 等真实 ItemId，数值口径见 Docs/BuildingUpgrade.md。
	// FromTier=Wood 给升石质造价、Stone 给升加固造价，其余空。
	static TArray<FLDItemAmount> RawUpgradeCosts(ELDBuildSnapType Type,
		ELDBuildUpgradeTier FromTier);
	// 造价折扣（与 GetEffectiveCosts 同公式：熟练度 -1%/级、
	// 逐项向上取整下限 1）；升级造价/投入基准共用。
	TArray<FLDItemAmount> ApplyBuildDiscount(
		const TArray<FLDItemAmount>& Raw) const;
	// 刷新已生成 Actor 的档位外观（档位+受损比例）；无 Actor
	// 跳过。只在升级/生成/受损修理跨半血时调用，不 Tick。
	void RefreshTierVisual(const FLDPlacedBuildRecord& Record);
	// 有效耐久（权威源口径见类注释）：有活 Actor 取其 Health，
	// 否则取记录 Health。const 读口共用，不回写镜像。
	float GetEffectiveHealth(const FLDPlacedBuildRecord& Record) const;
	// 耐久写口：同写记录镜像与 Actor（陷阱另刷升/收尖刺视觉），
	// 钳到 [0, GetDurabilityCeiling]（无定义时只钳下限）。不广播、
	// 不标脏，调用方负责。
	void SetPieceHealth(FLDPlacedBuildRecord& Record, float NewHealth);
	// 修理造价公式（唯一出处）：按缺口比例 x 0.5 乘建造造价、
	// 逐项向上取整；满血/无造价时 OutCosts 为空。
	static void ComputeRepairCosts(const FLDBuildPieceDef& Def,
		float CurrentHealth, TArray<FLDItemAmount>& OutCosts);
	// 升级件修理造价：缺口比例按档位上限算、材料基准含累计
	// 升级投入（InvestedCosts 由调用方 GetInvestedCosts 给，
	// 公式仍是缺口 x 0.5 逐项向上取整，与上式同源不漂移）。
	static void ComputeRepairCostsFromBasis(float MaxHealth,
		float CurrentHealth, const TArray<FLDItemAmount>& BasisCosts,
		TArray<FLDItemAmount>& OutCosts);
	bool FindIdForActor(const ALDBuildPiece* Actor, FGuid& OutId) const;
	// 绑尖刺陷阱的耐久镜像+交互修理委托（AddUnique 去重）：
	// 自建座生成时绑、关卡预置座 BeginPlay 全图扫一次绑。
	void BindSpikeTrap(ALDSpikeTrap* Trap);
	UFUNCTION()
	void HandleTrapDurabilityChanged(ALDSpikeTrap* Trap,
		float NewDurability, float Delta);
	// 交互修理：自建座走 RepairPiece、预置座按同一造价公式扣
	// 背包材料后 RepairTrap 回满；材料不足/无背包不修理、播
	// PlayUIError，不假成功。
	UFUNCTION()
	void HandleTrapRepairRequested(ALDSpikeTrap* Trap, AActor* Interactor);
	// 捕兽陷阱同尖刺口径：耐久镜像+放饵/修理/收获委托绑定
	// （预置座 BeginPlay 扫描、自建座生成时绑，AddUnique 去
	// 重）；扣费入包在本组件做（背包在此），无监听不免费。
	void BindSnareTrap(ALDSnareTrap* Trap);
	UFUNCTION()
	void HandleSnareDurabilityChanged(ALDSnareTrap* Trap,
		float NewDurability, float Delta);
	UFUNCTION()
	void HandleSnareBaitRequested(ALDSnareTrap* Trap, AActor* Interactor);
	UFUNCTION()
	void HandleSnareRepairRequested(ALDSnareTrap* Trap, AActor* Interactor);
	UFUNCTION()
	void HandleSnarePreyHarvested(ALDSnareTrap* Trap, AActor* Interactor,
		FLDSnareHarvestResult Result);
	// 电网围栏同尖刺口径：耐久镜像+交互修理委托绑定（v17）
	void BindElectricFence(ALDElectricFence* Fence);
	UFUNCTION()
	void HandleFenceDurabilityChanged(ALDElectricFence* Fence,
		float NewDurability, float Delta);
	UFUNCTION()
	void HandleFenceRepairRequested(ALDElectricFence* Fence, AActor* Interactor);
	// 自动弩塔同电网围栏口径：耐久镜像+交互修理委托，另加装填
	// 委托（按弹仓空位扣背包 Ammo_Arrow 后 LoadAmmo）
	void BindAutoTurret(ALDAutoTurret* Turret);
	UFUNCTION()
	void HandleTurretDurabilityChanged(ALDAutoTurret* Turret,
		float NewDurability, float Delta);
	UFUNCTION()
	void HandleTurretRepairRequested(ALDAutoTurret* Turret, AActor* Interactor);
	UFUNCTION()
	void HandleTurretReloadRequested(ALDAutoTurret* Turret, AActor* Interactor);
	// 探照灯同电网围栏口径：交互修理委托绑定（预置座 BeginPlay
	// 扫描、自建座生成时绑）。探照灯无自损耐久源、无
	// OnDurabilityChanged：耐久镜像靠 SetPieceHealth 同写记录+
	// Actor、GetEffectiveHealth 取活 Actor、读档后
	// MirrorActorHealth 对齐，损坏事件再镜像一次兜底。
	void BindSearchlight(ALDSearchlight* Searchlight);
	UFUNCTION()
	void HandleSearchlightBroken(ALDSearchlight* Searchlight);
	UFUNCTION()
	void HandleSearchlightRepairRequested(ALDSearchlight* Searchlight, AActor* Interactor);
	// 温室大棚同探照灯口径：交互修理委托绑定（预置座 BeginPlay
	// 扫描、自建座生成时绑）。温室无自损耐久源、无
	// OnDurabilityChanged：耐久镜像靠 SetPieceHealth 同写记录+
	// Actor、GetEffectiveHealth 取活 Actor；修理成功后调温室
	// RefreshShelterNow 立即恢复庇护，结果 Toast+UI 音在本
	// 组件发（温室 Interact 反馈留空防双 Toast）。
	void BindGreenhouse(ALDGreenhouse* Greenhouse);
	UFUNCTION()
	void HandleGreenhouseRepairRequested(ALDGreenhouse* Greenhouse, AActor* Interactor);
	// 气象站同温室口径：交互修理委托绑定（预置座 BeginPlay
	// 扫描、自建座生成时绑），另绑运行翻转委托做预报档位
	// 即时注入（开关/修理/破损翻转）；建成/拆除/修理/伤害
	// 结算后另由本组件主动 RefreshWeatherForecastTier 注入，
	// 防无翻转广播时预报组件缓存档位滞后（Docs/WeatherStation.md §6）。
	void BindWeatherStation(ALDWeatherStation* Station);
	UFUNCTION()
	void HandleWeatherStationRepairRequested(ALDWeatherStation* Station, AActor* Interactor);
	UFUNCTION()
	void HandleWeatherStationOperationalChanged(ALDWeatherStation* Station,
		bool bOperational, ELDForecastAccuracyTier AccuracyTier);
	// 信号塔同气象站口径：交互修理+运行翻转委托绑定（自建
	// 座生成时绑；关卡不预置，BeginPlay 扫描兜底手工摆放）。
	// 运行翻转（通断电/破损/修理/开关）即时重新注入预报
	// 档位（双完好 Precise，见 Docs/RadioTower.md）。
	void BindRadioTower(ALDRadioTower* Tower);
	UFUNCTION()
	void HandleRadioTowerRepairRequested(ALDRadioTower* Tower, AActor* Interactor);
	UFUNCTION()
	void HandleRadioTowerOperationalChanged(ALDRadioTower* Tower,
		bool bOperational);
	// 太阳能板同探照灯口径：交互修理+损坏镜像委托绑定（预置
	// 块 BeginPlay 扫描、自建块生成时绑）。太阳能板无自损耐久
	// 源：耐久镜像靠 SetPieceHealth 同写记录+Actor（经
	// SyncDurability 同步出力进电力账）、GetEffectiveHealth 取
	// 活 Actor，损坏事件再镜像一次兜底；修理结果 Toast+UI 音
	// 在本组件发（太阳能板 Interact 破损反馈是过渡文案，主角
	// 分支不转显防双 Toast）。
	void BindSolarPanel(ALDSolarPanel* Panel);
	UFUNCTION()
	void HandleSolarPanelBroken(ALDSolarPanel* Panel);
	UFUNCTION()
	void HandleSolarPanelRepairRequested(ALDSolarPanel* Panel, AActor* Interactor);
	// 蓄电池组同太阳能板口径：交互修理+损坏镜像委托绑定
	// （预置座 BeginPlay 扫描、自建座生成时绑）。蓄电池组
	// 无自损耐久源：耐久镜像靠 SetPieceHealth 同写记录+
	// Actor（经 SyncDurability 同步充放率进电力账结算）、
	// GetEffectiveHealth 取活 Actor，损坏事件再镜像一次兜
	// 底；修理结果 Toast+UI 音在本组件发（蓄电池组
	// Interact 破损反馈是过渡文案，主角分支不转显防双 Toast）。
	void BindBatteryBank(ALDBatteryBank* Bank);
	UFUNCTION()
	void HandleBatteryBankBroken(ALDBatteryBank* Bank);
	UFUNCTION()
	void HandleBatteryBankRepairRequested(ALDBatteryBank* Bank, AActor* Interactor);
	// 灌溉塔同蓄电池组口径：交互修理+损坏镜像委托绑定
	// （预置座 BeginPlay 扫描、自建座生成时绑）。灌溉塔无
	// 自损耐久源：耐久镜像靠 SetPieceHealth 同写记录+Actor
	// （经 SyncDurability 同步破损停灌/恢复续灌）、
	// GetEffectiveHealth 取活 Actor，损坏事件再镜像一次兜
	// 底；修理结果 Toast+UI 音在本组件发（灌溉塔 Interact
	// 破损时反馈留空防双 Toast）。
	void BindIrrigation(ALDIrrigation* Irrigation);
	UFUNCTION()
	void HandleIrrigationBroken(ALDIrrigation* Irrigation);
	UFUNCTION()
	void HandleIrrigationRepairRequested(ALDIrrigation* Irrigation, AActor* Interactor);
	// 风力发电机（v41）：只绑损坏镜像（预置机 BeginPlay 扫
	// 描、自建机生成时绑，同太阳能板口径）；交互开关/破损
	// 修理分发在主角 BindWindTurbineDelegates（修理走
	// RepairActorPiece），不在此重复绑修理委托防双扣料。
	// 耐久镜像靠 SetPieceHealth 经 SyncDurability 同写记录+
	// Actor 并推电力账，损坏事件再镜像一次兜底。
	// 稻草人诱饵（v44）：绑破损翻转耐久镜像（自结算撕扯
	// 掉耐久回写建造记录，预置座 BeginPlay 扫描、自建座
	// 生成时绑，同风机口径）；开关/修理分发在主角侧（修
	// 理扣 RepairCosts），不在此绑修理委托防双扣料。
	void BindScarecrow(ALDScarecrow* Scarecrow);
	UFUNCTION()
	void HandleScarecrowBrokenChanged(ALDScarecrow* Scarecrow, bool bBroken);
	void BindWindTurbine(ALDWindTurbine* Turbine);
	UFUNCTION()
	void HandleWindTurbineBroken(ALDWindTurbine* Turbine);
	// 把营地当刻气象站档位注入主角预报组件（ResolveCampAccuracyTier
	// 现查全图，低频时点调用不逐帧；无预报组件时静默跳过）
	void RefreshWeatherForecastTier();
	// 件数变化后同步剧情计数器（CampBuiltPieces / camp_defense_level）；
	// 同 Actor 无 ULDStoryComponent 时跳过。事件驱动，不 Tick。
	void SyncDefenseToStory();
	FLDPlacedBuildRecord* FindRecord(FGuid Id);
	bool HasSupportAt(const FLDBuildPieceDef& Def, const FVector& SnappedLoc) const;
	// BFS 重算完整性，坍塌无支撑件（循环至稳定），返回坍塌数量
	int32 RecalculateIntegrity();
	void DestroyActorFor(FGuid Id);
	ALDBuildPiece* SpawnActorFor(const FLDPlacedBuildRecord& Record, const FLDBuildPieceDef& Def);
};

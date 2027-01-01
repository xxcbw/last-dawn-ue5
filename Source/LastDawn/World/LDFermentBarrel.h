#pragma once
#include "CoreMinimal.h"
#include "LDBuildPiece.h"
#include "TimerManager.h"
#include "LDFermentBarrel.generated.h"

class UBoxComponent;
class UStaticMeshComponent;
class UMaterialInstanceDynamic;
class ALDFermentBarrel;

// 发酵桶存档（纯数据，无 UObject 引用，与净水器
// FLDWaterPurifierSaveData 同口径）。
// ⚠️ 尚未接入存档落盘（2027-01-01 发酵酿造批）：本批不擅自升
// 全局存档版本（v33 已由地图迷雾线升版落盘，本字段待主线并入同一 v33）。字段已定义
// 好，合并说明见 Docs/Fermentation.md §6：主线在
// LDSystemSaveData 的 FLDWorldSaveData 尾部加
// TArray<FLDFermentBarrelSaveData> FermentBarrels、
// LDSaveSubsystem 收集侧全图 ExportState、恢复侧仅当
// LoadedSaveVersion >= 33 才按 BarrelId 对号 ImportState
// （<33 整段跳过、桶保持关卡初始空桶，不拿默认值覆盖活状态）。
// 合并前：桶的建造位置/耐久随既有建造记录落盘，但桶内批次/
// 成酿/进度读档后清零（投料已扣的原料不返还——合并 v33 前的
// 已知缺口，报告已明示，不假装已持久化）。
// BarrelId 唯一标记：关卡预置填 FermentBarrel_Camp_01；玩家
// 自建件 BeginPlay 按落点派生 FermentBarrel_Built_<X>_<Y>
// （同净水器口径，同落点叠放撞 Id 只捕获第一台）。
// 发酵进度推进不标脏（5 秒一拍，标脏会让自动存周期写盘，
// 同净水器过滤口径），靠下一次存档捕获当刻值；投料/取酿动了
// 背包、由各自路径标脏。离线发酵不结算：存进度本身，读档后
// 从原值继续（同净水器/菜园口径）。
USTRUCT(BlueprintType)
struct LASTDAWN_API FLDFermentBarrelSaveData
{
	GENERATED_BODY()
	UPROPERTY() FName BarrelId = NAME_None;
	// 待发酵批次数（每批 = 一份投料配方，见类注释）
	UPROPERTY() int32 PendingBatches = 0;
	// 已酿成待取的发酵酿（份，1 份 = 1 个 FermentedBrew 物品）
	UPROPERTY() int32 ReadyBrew = 0;
	// 当前一批的发酵进度（秒，0..FermentSecondsPerBatch）
	UPROPERTY() float ProgressSeconds = 0.f;
};

// 交互请求：玩家在距离内交互时广播，集成方（主角
// HandleFermentInteractRequested）按状态分发单一交互键：
// 有成酿先取酿（查背包 CapacityFor(BrewItemId) 再回调
// TryTakeBrew(容量)，满包取 0 份、剩余留桶不吞）；其余投料
// 一批（扣 Food/CleanWater 后回调 TryLoadBatch，失败退回
// 原料）。未绑定监听时 Interact 返回 false 无动作（本类不
// 直接碰背包，与净水器同口径；主角 Interact 分支会先绑再调）。
DECLARE_DYNAMIC_MULTICAST_DELEGATE_TwoParams(FOnLDFermentInteractRequested, ALDFermentBarrel*, Barrel, AActor*, Interactor);
// 投料一批成功（蓝图接音效/粒子/UI 提示）：PendingBatches 为投料后批次数
DECLARE_DYNAMIC_MULTICAST_DELEGATE_ThreeParams(FOnLDFermentBatchLoaded, ALDFermentBarrel*, Barrel, AActor*, Interactor, int32, PendingBatches);
// 取酿成功：Count 为实际取走份数
DECLARE_DYNAMIC_MULTICAST_DELEGATE_ThreeParams(FOnLDFermentBrewTaken, ALDFermentBarrel*, Barrel, AActor*, Interactor, int32, Count);
// 一批酿成（成酿进待取仓）：UI/音效提示听这个，不轮询
DECLARE_DYNAMIC_MULTICAST_DELEGATE_OneParam(FOnLDFermentBatchFinished, ALDFermentBarrel*, Barrel);
// 桶状态整数变化（投料/取酿/一批酿成）：UI 提示听这个，
// 发酵小数进度不广播防刷屏
DECLARE_DYNAMIC_MULTICAST_DELEGATE_OneParam(FOnLDFermentStateChanged, ALDFermentBarrel*, Barrel);

// ============================================================================
// 发酵桶（营地设施，发酵酿造线；末世生存对标《明日之后》
// 酿造/发酵玩法，只借玩法不抄素材）
// - 原料口径（实查物品表 Systems/LDItemTypes.cpp）：表内无
//   浆果/小麦类物品，不编造不存在的 Id。投料配方用已有食物类
//   Id：食料 Food（菜园收获产出，种植线盈余出口）x3 + 净水
//   CleanWater x2 -> 营地发酵酿 FermentedBrew x2。食料本身
//   可直接吃（回饱食 35），发酵是把种植盈余转成带增益饮品的
//   加工线，不是无中生有。
// - 批次制（与净水器逐份过滤区分）：一桶同时只酿一批、其余
//   批次排队（MaxPendingBatches 4），每批 FermentSecondsPerBatch
//   480 秒（一天 20 分钟口径下约 0.4 昼夜：早上投料、傍晚
//   取酿；满桶 4 批约 32 分钟酿完）。成酿仓 ReadyCapacity 8
//   份（= 满桶 4 批产出，酿满不溢出）；成酿仓装不下下一批
//   产出时暂停发酵、进度保留，取走成酿后自动继续（不吞
//   原料、不溢出，口径同净水器内仓满暂停）。
// - 饮用增益走既有餐食通道 ULDMealBuffComponent（新种类
//   Bracing「壮行」：体力恢复 x1.6、360 秒，与鱼汤振奋共用
//   倍率查询不叠乘），即时回复走物品表 Restore* 由既有
//   UseItemInSlot 结算；本类只管酿造、不另起增益系统。
// - 手机架构：不开 Tick。仅桶内有待发酵批次时跑 5 秒一拍
//   （0.2Hz）定时器，首拍随机错峰；空桶停表零轮询。数值远距
//   照常推进（远处停酿与玩家预期不符，同净水器/菜园口径），
//   距离裁剪只裁视觉刷新（液位管/桶盖色，玩家远于
//   VisualCullDistance 不刷、靠近补刷、交互强刷）。
// - 建造接线：继承 ALDBuildPiece，配方走建造构件表
//   （ULDBuildingComponent::DefaultDefs 的 FermentBarrel 行，
//   造价即配方：木板做桶身、废铁做桶箍龙头、纤维做密封），
//   PieceClass 显式指本类 C++ 路径，建造放置 Spawn 出的即
//   本类本体；ghost 预览仍是基类占位盒（同其他构件）。
//   拆除守卫：桶内有批次/成酿拒绝拆除（CanDemolish，建造
//   组件 CanDemolishPiece 查），防拆桶吞料吞酿。
// - 占位视觉不是白膜：桶身走继承的 Mesh 组件（引擎 Cylinder
//   木桶形+木褐染色，蓝图指定正式网格则不覆盖）；桶盖、双
//   桶箍、龙头、成酿液位管为引擎基础形染色拼装常驻（灰黄
//   低饱和末世色），液位管随成酿仓升降，桶盖发酵中染橄榄
//   灰、酿成待取染锈橙提示取酿。正式网格不染色（拼装件恒
//   染色，同净水器口径）。
// - 交互命名与主角对齐：主角 ALDPlayerCharacter::Interact()
//   射线命中 HitBox（Visibility 通道）后调本类 Interact，
//   与净水器/收集器同签名同口径；战斗按钮常驻、物品栏布局
//   不受影响，反馈走 Toast Normal 不弹窗。
// ⚠️ 未编译验证（本机无 UE 环境），数值均为骨架值待真机手玩调。
// ============================================================================
UCLASS(Blueprintable)
class LASTDAWN_API ALDFermentBarrel : public ALDBuildPiece
{
	GENERATED_BODY()
public:
	ALDFermentBarrel();
	virtual void BeginPlay() override;
	virtual void EndPlay(const EEndPlayReason::Type EndPlayReason) override;

	// 桶盖（引擎 Cylinder 压扁，发酵中/待取变色提示；蓝图可换）
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "FermentBarrel")
	UStaticMeshComponent* LidMesh = nullptr;
	// 上桶箍（Cylinder 薄环套桶身上部）
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "FermentBarrel")
	UStaticMeshComponent* HoopTopMesh = nullptr;
	// 下桶箍（Cylinder 薄环套桶身下部）
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "FermentBarrel")
	UStaticMeshComponent* HoopBottomMesh = nullptr;
	// 龙头（Cube 斜置于桶身正面下部，取酿口）
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "FermentBarrel")
	UStaticMeshComponent* TapMesh = nullptr;
	// 成酿液位管：随成酿仓升降，空仓隐藏（见 RefreshVisual）
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "FermentBarrel")
	UStaticMeshComponent* BrewSightMesh = nullptr;
	// 交互/阻挡盒：Visibility 供 Interact 射线命中、Pawn 防穿桶
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "FermentBarrel")
	UBoxComponent* HitBox = nullptr;

	// 存档对号标记：关卡预置填唯一值（FermentBarrel_Camp_01）；
	// 留空则 BeginPlay 按落点坐标派生（自建件口径，见存档注释）
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "FermentBarrel")
	FName BarrelId = NAME_None;
	// 交互距离（cm，与主角 InteractRange 350、净水器对齐）
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "FermentBarrel",
		meta = (ClampMin = "0.0"))
	float InteractRange = 350.f;
	// 视觉刷新裁剪距离（cm）：玩家远于此不刷液位管（发酵照常）
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "FermentBarrel",
		meta = (ClampMin = "0.0"))
	float VisualCullDistance = 6000.f;

	// 投料配方：一批的食料数（物品表已有 Food，菜园产出）
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "FermentBarrel|Recipe",
		meta = (ClampMin = "1"))
	int32 FoodPerBatch = 3;
	// 投料配方：一批的净水数（物品表已有 CleanWater）
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "FermentBarrel|Recipe",
		meta = (ClampMin = "1"))
	int32 WaterPerBatch = 2;
	// 一批产出的发酵酿份数
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "FermentBarrel|Recipe",
		meta = (ClampMin = "1"))
	int32 BrewPerBatch = 2;
	// 桶内最多排队的批次数（含正在酿的一批）
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "FermentBarrel|Recipe",
		meta = (ClampMin = "1"))
	int32 MaxPendingBatches = 4;
	// 成酿仓容量（份）：装不下下一批产出时暂停发酵（见类注释）
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "FermentBarrel|Recipe",
		meta = (ClampMin = "1"))
	int32 ReadyCapacity = 8;
	// 一批发酵秒数（480 秒约 0.4 昼夜，见类注释）
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "FermentBarrel|Recipe",
		meta = (ClampMin = "1.0"))
	float FermentSecondsPerBatch = 480.f;
	// 发酵检查间隔（秒）：默认 5 秒 = 0.2Hz，手机低频口径
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "FermentBarrel|Recipe",
		meta = (ClampMin = "1.0"))
	float CheckIntervalSeconds = 5.f;
	// 投料的食料物品 Id（物品表已有 Food）
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "FermentBarrel|Recipe")
	FName FoodItemId = TEXT("Food");
	// 投料的净水物品 Id（物品表已有 CleanWater）
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "FermentBarrel|Recipe")
	FName WaterItemId = TEXT("CleanWater");
	// 产出的发酵酿物品 Id（物品表尾新增 FermentedBrew）
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "FermentBarrel|Recipe")
	FName BrewItemId = TEXT("FermentedBrew");

	UPROPERTY(BlueprintAssignable, Category = "FermentBarrel")
	FOnLDFermentInteractRequested OnFermentInteractRequested;
	UPROPERTY(BlueprintAssignable, Category = "FermentBarrel")
	FOnLDFermentBatchLoaded OnBatchLoaded;
	UPROPERTY(BlueprintAssignable, Category = "FermentBarrel")
	FOnLDFermentBrewTaken OnBrewTaken;
	UPROPERTY(BlueprintAssignable, Category = "FermentBarrel")
	FOnLDFermentBatchFinished OnBatchFinished;
	UPROPERTY(BlueprintAssignable, Category = "FermentBarrel")
	FOnLDFermentStateChanged OnFermentStateChanged;

	// 统一交互入口（主角 Interact 射线命中本桶时调用，与净水器
	// 同签名；Interactor 传空按玩家 Pawn 算距离）。距离内且有
	// 监听时广播 OnFermentInteractRequested 返回 true（集成方
	// 按取酿/投料优先级分发，见委托注释）；超距/无监听返回
	// false 无动作，状态看 GetInteractPrompt。
	UFUNCTION(BlueprintCallable, Category = "FermentBarrel|Interact")
	bool Interact(AActor* Interactor);
	// HUD 交互提示文案（与集成方分发优先级一致：取酿 > 投料/
	// 发酵中）；文案暂为中文直写，未接本地化表
	UFUNCTION(BlueprintPure, Category = "FermentBarrel|Interact")
	FText GetInteractPrompt() const;

	// 投料一批：批次未满时入队一批并启动发酵定时器，返回 true；
	// 批次已满返回 false 不改状态。本函数不扣背包，集成方先查
	// 原料数、扣包后调用，调用失败把原料退回背包。成功投料
	// 标脏合并自动存。
	UFUNCTION(BlueprintCallable, Category = "FermentBarrel")
	bool TryLoadBatch(AActor* Interactor);
	// 取酿：实际取走 min(成酿仓, MaxUnits) 份并从仓内扣除，
	// 返回取走份数（0 = 成酿仓空或 MaxUnits<=0，满包时集成方
	// 传 CapacityFor 结果 0 即不吞酿、剩余留桶）。本函数不入
	// 包，集成方拿到返回值后 AddItem(BrewItemId, 返回值)；万一
	// 入包仍有剩余，把剩余经 AddReadyBrew 退回成酿仓。成功
	// 取走标脏。
	UFUNCTION(BlueprintCallable, Category = "FermentBarrel")
	int32 TryTakeBrew(int32 MaxUnits, AActor* Interactor);
	// 往成酿仓加酿（入包剩余退回/调试注酿）：钳到成酿仓容量，
	// 返回实际加入份数
	UFUNCTION(BlueprintCallable, Category = "FermentBarrel")
	int32 AddReadyBrew(int32 Units);
	// 快进模拟若干真实秒（按检查间隔分步）：离线结算/调试/
	// 自动化验证用，口径与定时器一致
	UFUNCTION(BlueprintCallable, Category = "FermentBarrel")
	void SimulateSeconds(float Seconds);

	UFUNCTION(BlueprintPure, Category = "FermentBarrel")
	int32 GetPendingBatches() const { return PendingBatches; }
	UFUNCTION(BlueprintPure, Category = "FermentBarrel")
	int32 GetReadyBrew() const { return ReadyBrew; }
	// 还能再投几批（集成方投料前判定/提示用）
	UFUNCTION(BlueprintPure, Category = "FermentBarrel")
	int32 GetBatchSpace() const;
	// 当前一批发酵进度 0..1（无批次/暂停时为已累积进度）
	UFUNCTION(BlueprintPure, Category = "FermentBarrel")
	float GetFermentProgress01() const;
	// 是否正在发酵（有批次且成酿仓装得下下一批产出）
	UFUNCTION(BlueprintPure, Category = "FermentBarrel")
	bool IsFermenting() const;
	// 拆除守卫：批次与成酿皆空才可拆（建造组件
	// CanDemolishPiece 查，非空拒绝拆除防吞料吞酿）
	UFUNCTION(BlueprintPure, Category = "FermentBarrel")
	bool CanDemolish() const { return PendingBatches <= 0 && ReadyBrew <= 0; }

	// 存档导出/导入（结构与未接入说明见
	// FLDFermentBarrelSaveData 注释）。ImportState 不广播投料/
	// 取酿/状态事件，只恢复批次/成酿/进度+重启定时器+刷视觉；
	// BarrelId 以本桶配置/派生为准不被存档覆盖。须在
	// BeginPlay 之后调用（占位视觉在 BeginPlay 落地）。
	FLDFermentBarrelSaveData ExportState() const;
	void ImportState(const FLDFermentBarrelSaveData& Data);

private:
	// 发酵定时器一拍：推进 StepFerment 并按距离裁剪刷视觉；
	// 批次酿空后停表（零轮询）
	void FermentCheck();
	// 推进 DeltaSeconds 的发酵（定时器与 SimulateSeconds 共用，
	// 保证两条路径口径一致）：无批次/成酿仓装不下时暂停且进度
	// 保留；一批酿成扣批次、成酿进仓并广播（一批完成不标脏，
	// 见存档结构注释）
	void StepFerment(float DeltaSeconds);
	// 按待发酵批次启停 5 秒定时器（无批次零轮询）
	void RefreshTimer();
	// 占位拼装（引擎基础形+染色，BeginPlay 一次；蓝图已给组件
	// 指定网格时不覆盖）
	void EnsureAssemblyVisuals();
	// 桶身视觉落地：蓝图已指定网格不动；否则占位木桶+木褐染色
	// （BeginPlay 一次；自建件 BeginPlay 先于建造组件占位盒
	// 检查，HasMesh 为真不会被通用占位盒覆盖）
	void ResolveBodyVisual();
	// 按成酿仓刷液位管高度/显隐+桶盖状态色（交互/存取/近距
	// 定时器调用）
	void RefreshVisual();
	// 占位色写入（动态材质实例 Color/BaseColor/Tint 同名参数，
	// 与净水器占位色同口径；无 MID 时静默）
	void ApplyPlaceholderTint(UMaterialInstanceDynamic*& Mid,
		UStaticMeshComponent* MeshComp, const FLinearColor& Color);

	int32 PendingBatches = 0;
	int32 ReadyBrew = 0;
	float ProgressSeconds = 0.f;
	// 桶盖是否为本类占位拼装（是才做状态染色，正式网格不染）
	bool bLidPlaceholder = false;
	// 占位动态材质（仅占位件创建；UPROPERTY 防 GC）
	UPROPERTY(Transient)
	UMaterialInstanceDynamic* BodyTintMaterial = nullptr;
	UPROPERTY(Transient)
	UMaterialInstanceDynamic* LidTintMaterial = nullptr;
	UPROPERTY(Transient)
	UMaterialInstanceDynamic* HoopTopTintMaterial = nullptr;
	UPROPERTY(Transient)
	UMaterialInstanceDynamic* HoopBottomTintMaterial = nullptr;
	UPROPERTY(Transient)
	UMaterialInstanceDynamic* TapTintMaterial = nullptr;
	UPROPERTY(Transient)
	UMaterialInstanceDynamic* BrewSightTintMaterial = nullptr;

	FTimerHandle FermentTimer;
};

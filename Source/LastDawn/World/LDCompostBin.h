#pragma once
#include "CoreMinimal.h"
#include "LDBuildPiece.h"
#include "Systems/LDItemTypes.h" // FLDItemAmount（建造造价/投料点数表）
#include "TimerManager.h"
#include "LDCompostBin.generated.h"

class ALDCompostBin;
class UBoxComponent;
class UMaterialInstanceDynamic;
class UStaticMeshComponent;

// 堆肥箱存档（纯数据，无 UObject 引用，与晾晒架
// FLDDryingRackSaveData / 发酵桶 FLDFermentBarrelSaveData
// 同口径）。
// 已接入存档 v39 落盘（2027-01-01 三系统集成批）：
// 本类文件，不擅自改共享存档文件/升全局存档版本。字段已
// 定义好，合并说明见 Docs/CompostBin.md §5：主线在
// LDSystemSaveData 的 FLDWorldSaveData 尾部加
// TArray<FLDCompostBinSaveData> CompostBins、LDSaveSubsystem
// 收集侧全图按 BinId 去重 ExportState、恢复侧仅当
// LoadedSaveVersion >= 集成所升版本且数组非空才按 BinId
// 对号 ImportState（旧档整段跳过、箱保持关卡/建造初始
// 空箱，不拿默认值覆盖活状态），恢复在建造组件
// ImportFromSave 之后（自建箱按建造记录同坐标重生、派生
// 同一 BinId）。空箱同样入档防预置箱初始内容读档刷回。
// 合并前：箱的建造位置/耐久随既有建造记录落盘，但箱内
// 有机物点数/有机肥/进度读档后清零（投料已扣的有机物不
// 返还——合并前的已知缺口，不假装已持久化）。
// BinId 唯一标记：关卡预置填 CompostBin_Camp_01；玩家
// 自建件 BeginPlay 按落点派生 CompostBin_Built_<X>_<Y>
// （同晾晒架/发酵桶口径，同落点叠放撞 Id 只捕获第一座）。
// Location/Rotation/Health 与建造记录重叠仍登记：关卡
// 预置箱无建造记录靠它恢复耐久（ImportState 不传送、只
// 钳 Health，同晾晒架口径）；自建箱同刻导出一致。
// 堆肥进度推进不标脏（5 秒一拍，标脏会让自动存周期写
// 盘，同发酵桶口径），靠下一次存档捕获当刻值；投料/取
// 肥动了背包、由各自路径标脏。离线堆肥不结算：存进度
// 本身，读档后从原值继续（同发酵桶/晾晒架口径）。
USTRUCT(BlueprintType)
struct LASTDAWN_API FLDCompostBinSaveData
{
	GENERATED_BODY()
	UPROPERTY() FName BinId = NAME_None;
	UPROPERTY() FVector Location = FVector::ZeroVector;
	UPROPERTY() FRotator Rotation = FRotator::ZeroRotator;
	// -1 = 未记录（ImportState 不覆盖当前耐久）
	UPROPERTY() float Health = -1.f;
	// 料仓有机物点数（投料按点数表折算，见类注释）
	UPROPERTY() int32 CompostPoints = 0;
	// 成肥仓待取有机肥（份，1 份 = 1 个 Fertilizer 物品，
	// 物品 Id 已登记物品表，见类注释）
	UPROPERTY() int32 ReadyFertilizer = 0;
	// 当前一轮堆肥进度（秒，0..CompostSecondsPerFertilizer）
	UPROPERTY() float ProgressSeconds = 0.f;
};

// 单一交互键的建议动作（分因返回：集成方处理函数与
// GetInteractPrompt 共用同一判定，文案与实际分发不漂移）。
// 优先级：取肥 > 投料 > 料仓满提示。玩家背包里有没有可
// 投有机物本类无从知道（不碰背包），LoadOrganic 时由集
// 成方查背包、无料 Toast 说明（见委托注释）。
UENUM(BlueprintType)
enum class ELDCompostInteractAction : uint8
{
	// 成肥仓有有机肥：先取肥（满包取 0 份、剩余留箱）
	TakeFertilizer,
	// 无待取有机肥且料仓还有空位：投一件有机物
	LoadOrganic,
	// 无待取有机肥且料仓已满：拒绝投料、提示等堆肥完成
	BinFull
};

// 交互请求：玩家在距离内交互时广播，集成方（主角
// HandleCompostInteractRequested）按
// GetSuggestedInteractAction 分发单一交互键：取肥时查背包
// CapacityFor(FertilizerItemId) 再回调 TryTakeFertilizer，
// 满包取 0 份、剩余留箱不吞；投料时按优先序选一件有机
// 物（建议先投腐败档/易腐的生鱼生肉，再食料/烤食烤鱼/
// 兽骨，最后纤维/鸡蛋，腐败食物的出口正是本设施）、扣
// 包后回调 TryLoadItem，失败全额退回；料仓满 Toast 说明。
// 未绑定监听时 Interact 返回 false 无动作（本类不直接碰
// 背包，与发酵桶/晾晒架同口径；主角 Interact 分支会先绑
// 再调）。投料优先序是集成方口径（跨种类按腐败速率选
// Id）；同一种类内先扣最快腐败的那批走腐败组件
// ULDFoodSpoilageComponent::ConsumeOldestFirst(ItemId, 1)
// （按格平行新鲜度数组升序扣，替代不按新鲜度选格的背包
// RemoveItem；非易腐的兽骨/纤维退化为后排优先不回退），
// 主角投料扣包处改这一行即接通，见 Docs/CompostBin.md
// §5.8。本类不碰背包/腐败组件，接口备在腐败组件侧。
DECLARE_DYNAMIC_MULTICAST_DELEGATE_TwoParams(FOnLDCompostInteractRequested, ALDCompostBin*, Bin, AActor*, Interactor);
// 投料一件成功：InputItemId 为投的有机物，PointsAdded 为
// 本件折算点数，TotalPoints 为投后料仓总点数
DECLARE_DYNAMIC_MULTICAST_DELEGATE_FiveParams(FOnLDCompostOrganicLoaded, ALDCompostBin*, Bin, AActor*, Interactor, FName, InputItemId, int32, PointsAdded, int32, TotalPoints);
// 取肥成功：Count 为实际取走份数
DECLARE_DYNAMIC_MULTICAST_DELEGATE_ThreeParams(FOnLDCompostFertilizerTaken, ALDCompostBin*, Bin, AActor*, Interactor, int32, Count);
// 一轮堆成（有机肥进成肥仓）：UI/音效提示听这个，不轮询
DECLARE_DYNAMIC_MULTICAST_DELEGATE_OneParam(FOnLDCompostFertilizerFinished, ALDCompostBin*, Bin);
// 箱状态整数变化（投料/取肥/一轮堆成）：UI 提示听这个，
// 堆肥小数进度不广播防刷屏
DECLARE_DYNAMIC_MULTICAST_DELEGATE_OneParam(FOnLDCompostStateChanged, ALDCompostBin*, Bin);

// ============================================================================
// 堆肥箱（营地设施，种植线肥料来源；末世生存对标《明日
// 之后》式营地堆肥/施肥玩法，只借玩法不抄素材）
// - 定位：给腐败食物与有机废料一个出口、给菜园一个加速
//   来源。腐败档食物吃下有感染风险（腐败组件口径）、游商
//   拒收、伙伴犬拒食，此前只能丢弃；堆肥箱把生肉/生鱼/
//   食料/烤食烤鱼/兽骨/纤维/鸡蛋折算成有机物点数，发酵
//   成有机肥，施肥加速作物生长（接线方案见
//   Docs/CompostBin.md §4：作物地块目前无施肥入口，温室
//   庇护 SetGreenhouseShelter 是单槽登记、借用会与温室
//   互相覆盖注销，故不借用；地块最小施肥接口
//   ApplyFertilizer 已于 v39 集成批落盘）。
// - 投料口径（实查物品表 Systems/LDItemTypes.cpp，Id 均
//   存在）：生肉 RawMeat / 生鱼 RawFish 各 3 点（高氮、
//   最易腐，堆肥首选），食料 Food / 烤食 CookedFood /
//   烤鱼 CookedFish / 兽骨 Bone 各 2 点（骨粉本就是肥
//   料），纤维 Fiber / 鸡蛋 Egg 各 1 点（碳源/边角料，
//   凑点保底）。表内无浆果/菜叶类物品，不编造不存在的
//   Id；草药 Herb 是药品原料不收（避免误投救命物资）。
//   点数表走 InputPointTable（默认 DefaultInputPoints），
//   蓝图可改；TryLoadItem 只认表内 Id，表外返回 false。
// - 产出「有机肥」：物品表已登记 Fertilizer 行（实查
//   LDItemTypes.cpp 无 Fertilizer 行），本批不改共享物品
//   表，FertilizerItemId 先按约定名 TEXT("Fertilizer")
//   占位，主线集成时须在物品表尾新增该行（建议数值与图
//   标清单见 Docs/CompostBin.md §5），新增前取肥入包会
//   因未知物品被背包拒绝——集成顺序必须是先加物品行、
//   再接主角交互分支，不假装现在就能取肥入包。
// - 点数制（与发酵桶串行批次、晾晒架并行架位区分）：料
//   仓 MaxCompostPoints 24 点（= 4 轮产出量，投满可离
//   线堆一整天量级），每轮消耗 PointsPerFertilizer 6 点
//   （如 2 件生肉、或 3 件食料、或 6 件纤维）、
//   CompostSecondsPerFertilizer 900 秒产 1 份有机肥（一天
//   20 分钟口径约 0.75 昼夜：早上投料、次日清晨取肥，
//   慢于发酵 480 秒/批——堆肥本就是慢工；满仓 24 点连
//   堆 4 份约 60 分钟）。料仓点数不足一轮（<6 点）不启
//   动堆肥、进度保留在 0（提示文案明说还差几点，不假装
//   在堆）；成肥仓 ReadyCapacity 8 份（= 两满料仓产出），
//   成肥仓满时暂停堆肥、进度与点数保留，取走有机肥后自
//   动继续（不溢出不吞料，口径同发酵桶成酿仓满暂停）。
//   投料使点数超料仓上限时整件拒绝（不部分吞件、不折算
//   溢出），集成方退回已扣有机物。
// - 手机架构：不开 Tick。仅料仓点数够一轮时跑 5 秒一拍
//   （0.2Hz）定时器，首拍随机错峰；空箱/点数不足一轮停
//   表零轮询（只有成肥待取也停表）。数值远距照常推进
//   （同发酵桶口径），距离裁剪只裁视觉刷新（土堆高度/
//   颜色，玩家远于 VisualCullDistance 不刷、靠近补刷、
//   交互强刷）。静默降级、不弹窗；默认均衡档新增负载可
//   忽略。
// - 建造接线（已集成 v39，见 Docs/CompostBin.md §5）：
//   继承 ALDBuildPiece，造价 BuildCosts() 木板 Plank x6
//   + 纤维 Fiber x4（木板做箱体板条、纤维做绑扎与箱底
//   透气层，无废铁——低成本农具定位，高于晾晒架 4+4、
//   低于发酵桶 6+2+2）、耐久 BuildMaxHealth 140（木箱
//   介于晾晒架 120 与发酵桶 160 之间）。建造构件表
//   CompostBin 行引用上述静态表、PieceClass 显式指本类
//   C++ 路径；拆除守卫查 CanDemolish（料仓有点数/成肥
//   仓非空拒绝拆除，防拆箱吞料吞肥）；ghost 预览按
//   GetPlaceholderPartLayouts 共享布局表拼实形（同蓄电
//   池组口径，本体拼装与预览同表）。
// - 占位视觉不是白膜：底座走继承的 Mesh 组件（木台板+
//   木褐染色，蓝图指定正式网格则不覆盖，也保证自建件
//   HasMesh 为真不被通用占位盒覆盖，同蓄电池组口径）；
//   四角柱、前后左右板条（留缝透气）、后半箱盖、正面取
//   肥小门为引擎 Cube 染色拼装常驻（灰黄低饱和末世
//   色），土堆色罩随料量升降（空箱隐藏、料越多堆越
//   高）、颜色随状态变（堆肥中橄榄褐、有成肥待取深褐
//   提示取肥）。正式网格不染色（拼装件恒染色，同发酵桶
//   口径）。
// - 交互命名与主角对齐：主角 ALDPlayerCharacter::
//   Interact() 射线命中 HitBox（Visibility 通道）后调
//   本类 Interact，与发酵桶/晾晒架同签名同口径；战斗按
//   钮常驻、物品栏布局不受影响，反馈走 Toast Normal 不
//   弹窗。
// ⚠️ 未编译验证（本机无 UE 环境），数值均为骨架值待真机手玩调。
// ============================================================================
UCLASS(Blueprintable)
class LASTDAWN_API ALDCompostBin : public ALDBuildPiece
{
	GENERATED_BODY()
public:
	ALDCompostBin();
	virtual void BeginPlay() override;
	virtual void EndPlay(const EEndPlayReason::Type EndPlayReason) override;

	// 建造构件 Id（ULDBuildingComponent::DefaultDefs
	// CompostBin 行行名，同蓄电池组 BuildPieceId 口径）
	static const FName BuildPieceId;
	// 建造耐久（与构造 MaxHealth、建造表行耐久三处一致）
	static constexpr float BuildMaxHealth = 140.f;
	// 建议建造造价（集成方建造表行引用防漂移）：木板做箱
	// 体板条、纤维做绑扎透气层；Id 均实查物品表存在
	static TArray<FLDItemAmount> BuildCosts();
	// 默认投料点数表（有机物 Id -> 点数，Count 字段即点
	// 数；口径见类注释，构造时填入 InputPointTable）
	static TArray<FLDItemAmount> DefaultInputPoints();
	// ghost 多件实形布局表（本体拼装同表，见类注释手机架构）
	static const TArray<FLDPreviewPartLayout>& GetPlaceholderPartLayouts();

	// 交互/阻挡盒：Visibility 供 Interact 射线命中、Pawn 防穿箱
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "CompostBin")
	UBoxComponent* HitBox = nullptr;

	// 存档对号标记：关卡预置填唯一值（CompostBin_Camp_01）；
	// 留空则 BeginPlay 按落点坐标派生（自建件口径，见存档注释）
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "CompostBin")
	FName BinId = NAME_None;
	// 交互距离（cm，与主角 InteractRange 350、发酵桶对齐）
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "CompostBin",
		meta = (ClampMin = "0.0"))
	float InteractRange = 350.f;
	// 视觉刷新裁剪距离（cm）：玩家远于此不刷土堆（堆肥照常）
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "CompostBin",
		meta = (ClampMin = "0.0"))
	float VisualCullDistance = 6000.f;

	// 投料点数表：Count = 一件该有机物折算的点数（<=0 的
	// 行视为不收）；蓝图改表即改配方，TryLoadItem 与
	// GetCompostPointsFor 共用本表不漂移
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "CompostBin|Recipe")
	TArray<FLDItemAmount> InputPointTable;
	// 料仓容量（点）：投料超上限整件拒绝（见类注释）
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "CompostBin|Recipe",
		meta = (ClampMin = "1"))
	int32 MaxCompostPoints = 24;
	// 一轮堆肥消耗的点数（产 1 份有机肥；料仓点数不足此
	// 值不启动堆肥）
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "CompostBin|Recipe",
		meta = (ClampMin = "1"))
	int32 PointsPerFertilizer = 6;
	// 成肥仓容量（份）：满仓暂停堆肥（见类注释）
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "CompostBin|Recipe",
		meta = (ClampMin = "1"))
	int32 ReadyCapacity = 8;
	// 一轮堆肥秒数（900 秒约 0.75 昼夜，见类注释）
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "CompostBin|Recipe",
		meta = (ClampMin = "1.0"))
	float CompostSecondsPerFertilizer = 900.f;
	// 堆肥检查间隔（秒）：默认 5 秒 = 0.2Hz，手机低频口径
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "CompostBin|Recipe",
		meta = (ClampMin = "1.0"))
	float CheckIntervalSeconds = 5.f;
	// 产出的有机肥物品 Id（物品表尾已登记 Fertilizer，
	// 见类注释与 Docs/CompostBin.md）
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "CompostBin|Recipe")
	FName FertilizerItemId = TEXT("Fertilizer");

	UPROPERTY(BlueprintAssignable, Category = "CompostBin")
	FOnLDCompostInteractRequested OnCompostInteractRequested;
	UPROPERTY(BlueprintAssignable, Category = "CompostBin")
	FOnLDCompostOrganicLoaded OnOrganicLoaded;
	UPROPERTY(BlueprintAssignable, Category = "CompostBin")
	FOnLDCompostFertilizerTaken OnFertilizerTaken;
	UPROPERTY(BlueprintAssignable, Category = "CompostBin")
	FOnLDCompostFertilizerFinished OnFertilizerFinished;
	UPROPERTY(BlueprintAssignable, Category = "CompostBin")
	FOnLDCompostStateChanged OnCompostStateChanged;

	// 统一交互入口（主角 Interact 射线命中本箱时调用，与
	// 发酵桶同签名；Interactor 传空按玩家 Pawn 算距离）。
	// 距离内且有监听时广播 OnCompostInteractRequested 返回
	// true（集成方按 GetSuggestedInteractAction 分发，见
	// 委托注释）；超距/无监听返回 false 无动作，状态看
	// GetInteractPrompt。
	UFUNCTION(BlueprintCallable, Category = "CompostBin|Interact")
	bool Interact(AActor* Interactor);
	// HUD 交互提示文案（与集成方分发优先级一致：取肥 >
	// 投料 > 料仓满；点数不足一轮明说还差几点）；文案暂
	// 为中文直写，未接本地化表
	UFUNCTION(BlueprintPure, Category = "CompostBin|Interact")
	FText GetInteractPrompt() const;
	// 单一交互键建议动作（分因判定，口径见枚举注释；集成
	// 方处理函数先查这里再分发，与提示文案同一判定）
	UFUNCTION(BlueprintPure, Category = "CompostBin|Interact")
	ELDCompostInteractAction GetSuggestedInteractAction() const;

	// 一件该物品折算的有机物点数（不在投料表/点数<=0 返
	// 回 0 = 不收；集成方选投料与提示共用）
	UFUNCTION(BlueprintPure, Category = "CompostBin")
	int32 GetCompostPointsFor(FName InputItemId) const;
	// 投料一件：InputItemId 须在投料表内且投后不超料仓
	// 上限，成功加点数、按需启动定时器返回 true；表外
	// Id/超上限返回 false 不改状态（整件拒绝不部分吞）。
	// 本函数不扣背包，集成方先查有机物数、扣包后调用，
	// 调用失败把有机物退回背包。成功投料标脏合并自动存。
	UFUNCTION(BlueprintCallable, Category = "CompostBin")
	bool TryLoadItem(FName InputItemId, AActor* Interactor);
	// 取肥：实际取走 min(成肥仓, MaxUnits) 份并从仓内扣
	// 除，返回取走份数（0 = 成肥仓空或 MaxUnits<=0，满
	// 包时集成方传 CapacityFor 结果 0 即不吞肥、剩余留
	// 箱）。本函数不入包，集成方拿到返回值后
	// AddItem(FertilizerItemId, 返回值)；万一入包仍有剩
	// 余，把剩余经 AddReadyFertilizer 退回成肥仓。成功取
	// 走标脏。
	UFUNCTION(BlueprintCallable, Category = "CompostBin")
	int32 TryTakeFertilizer(int32 MaxUnits, AActor* Interactor);
	// 往成肥仓加肥（入包剩余退回/调试注肥）：钳到成肥仓
	// 容量，返回实际加入份数
	UFUNCTION(BlueprintCallable, Category = "CompostBin")
	int32 AddReadyFertilizer(int32 Units);
	// 快进模拟若干真实秒（按检查间隔分步）：离线结算/调
	// 试/自动化验证用，口径与定时器一致
	UFUNCTION(BlueprintCallable, Category = "CompostBin")
	void SimulateSeconds(float Seconds);

	UFUNCTION(BlueprintPure, Category = "CompostBin")
	int32 GetCompostPoints() const { return CompostPoints; }
	// 料仓还剩几点空位（集成方投料前判定/提示用）
	UFUNCTION(BlueprintPure, Category = "CompostBin")
	int32 GetFreePoints() const;
	UFUNCTION(BlueprintPure, Category = "CompostBin")
	int32 GetReadyFertilizer() const { return ReadyFertilizer; }
	// 还差几点凑满一轮（点数已够一轮返回 0；提示文案用）
	UFUNCTION(BlueprintPure, Category = "CompostBin")
	int32 GetPointsToNextCycle() const;
	// 当前一轮堆肥进度 0..1（点数不足一轮/暂停时为已累积进度）
	UFUNCTION(BlueprintPure, Category = "CompostBin")
	float GetCompostProgress01() const;
	// 是否正在堆肥（点数够一轮且成肥仓装得下下一份产出）
	UFUNCTION(BlueprintPure, Category = "CompostBin")
	bool IsComposting() const;
	// 拆除守卫：料仓点数与成肥皆空才可拆（建造组件
	// CanDemolishPiece 查，非空拒绝拆除防吞料吞肥）
	UFUNCTION(BlueprintPure, Category = "CompostBin")
	bool CanDemolish() const
	{
		return CompostPoints <= 0 && ReadyFertilizer <= 0;
	}

	// 存档导出/导入（结构与 v39 接入说明见
	// FLDCompostBinSaveData 注释）。ImportState 不广播投料/
	// 取肥/状态事件，只恢复点数/成肥/进度/耐久+重启定时
	// 器+刷视觉；BinId 以本箱配置/派生为准不被存档覆盖，
	// Location/Rotation 不传送（落点以建造重生/关卡为准）。
	// 须在 BeginPlay 之后调用（占位视觉在 BeginPlay 落地）。
	FLDCompostBinSaveData ExportState() const;
	void ImportState(const FLDCompostBinSaveData& Data);

private:
	// 堆肥定时器一拍：推进 StepCompost 并按距离裁剪刷视
	// 觉；点数不足一轮后停表（零轮询）
	void CompostCheck();
	// 推进 DeltaSeconds 的堆肥（定时器与 SimulateSeconds
	// 共用，保证两条路径口径一致）：点数不足一轮/成肥仓
	// 满时暂停且进度保留；一轮堆成扣点数、成肥进仓并广
	// 播（一轮完成不标脏，见存档结构注释）
	void StepCompost(float DeltaSeconds);
	// 按料仓点数启停 5 秒定时器（不足一轮零轮询）
	void RefreshTimer();
	// 占位拼装落地（BeginPlay 一次）：按共享布局表套引擎
	// Cube+染色；布局表首件 BasePlinth 走继承 Mesh（同蓄
	// 电池组口径，HasMesh 为真防建造组件套通用占位盒），
	// 蓝图指定正式网格时不覆盖
	void EnsureAssemblyVisuals();
	// 按料量/成肥刷土堆高度显隐+状态色（交互/存取/近距定
	// 时器调用；只在档位翻转时写材质）
	void RefreshVisual();
	// 占位色写入（动态材质实例 Color/BaseColor/Tint 同名
	// 参数，与发酵桶占位色同口径；无 MID 时静默）
	void ApplyPlaceholderTint(UMaterialInstanceDynamic*& Mid,
		UStaticMeshComponent* MeshComp, const FLinearColor& Color);

	int32 CompostPoints = 0;
	int32 ReadyFertilizer = 0;
	float ProgressSeconds = 0.f;
	// 土堆视觉档位缓存（0 空箱隐藏、1 堆肥中橄榄褐、2 有
	// 成肥待取深褐；-1 未定首刷。高度随料量连续缩放不进
	// 档位，档位只管显隐与颜色防每拍写材质）
	int32 SoilVisualState = -1;
	// 占位动态材质（仅占位件创建；UPROPERTY 防 GC）
	UPROPERTY(Transient)
	UMaterialInstanceDynamic* BodyTintMaterial = nullptr;
	// 拼装件组件（构造期按布局表建，顺序与布局表一致，
	// 跳过首件 BasePlinth）与各自占位动态材质（Transient
	// 防 GC，只建一次复用，同蓄电池组口径）
	UPROPERTY(Transient)
	TArray<TObjectPtr<UStaticMeshComponent>> AssemblyParts;
	UPROPERTY(Transient)
	TArray<TObjectPtr<UMaterialInstanceDynamic>> AssemblyTints;
	// 土堆组件（拼装件中单列指针，料量升降/状态改色用）
	// 与其材质在 AssemblyTints 中的下标
	UStaticMeshComponent* SoilMoundMesh = nullptr;
	int32 SoilTintIndex = INDEX_NONE;

	FTimerHandle CompostTimer;
};

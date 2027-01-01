#pragma once
#include "CoreMinimal.h"
#include "LDBuildPiece.h"
#include "TimerManager.h"
#include "LDWaterPurifier.generated.h"

class UBoxComponent;
class UStaticMeshComponent;
class UMaterialInstanceDynamic;
class ALDWaterPurifier;

// 滤芯种类：纤维滤芯为原有路径（随处可采的 Fiber）；木炭滤芯
// 是土窑木炭 Charcoal 的直接用途，更耐用也更快（数值见
// Docs/CharcoalFilter.md）。新机默认装纤维滤芯，换芯时由集成
// 方按背包材料选种类（建议优先木炭，见文档集成点）。
UENUM(BlueprintType)
enum class ELDPurifierFilterKind : uint8
{
	Fiber UMETA(DisplayName = "纤维滤芯"),
	Charcoal UMETA(DisplayName = "木炭滤芯")
};

// 净水器存档（纯数据，无 UObject 引用，与 Systems/
// LDSystemSaveData.h 各结构同口径）。已接入存档（v15）：
// ULDSaveSubsystem 存档时全图收集 ExportState 进
// FLDWorldSaveData.WaterPurifiers，读档仅当读入版本 >=15 才按
// PurifierId 对号 ImportState；旧档（v14 及以前）无此数组，
// 净水器保持关卡初始状态（空仓、满滤芯）。PurifierId 是唯一
// 标记：关卡预置一台填 Purifier_Camp_01（见
// create_main_level.py WATER_PURIFIER_PLACEMENTS）；玩家自建件
// 关卡里没填 Id，BeginPlay 按落点坐标派生
// WaterPurifier_Built_<X>_<Y>（读档时建造系统按 BuildingData
// 同坐标重生、派生出同一 Id 对号恢复仓内水量与滤芯；同落点叠
// 放两台会撞 Id，存档只捕获第一台并警告，同雨水收集器口径）。
// 过滤进度与转换不标脏（每转 1 份标脏会让自动存周期
// 写盘，手机 IO 口径同雨水收集器蓄水/菜园湿度），靠下一次存档
// 捕获当刻值；放入/取出/换滤芯动了背包、由各自路径标脏。离线
// 过滤不结算：存的是队列/内仓/滤芯/进度本身，读档后从原值
// 继续（口径同雨水收集器离线蓄水）。
USTRUCT(BlueprintType)
struct LASTDAWN_API FLDWaterPurifierSaveData
{
	GENERATED_BODY()
	UPROPERTY() FName PurifierId = NAME_None;
	// 待过滤浑水队列（份，1 份 = 1 个 DirtyWater 物品）
	UPROPERTY() int32 DirtyUnits = 0;
	// 已过滤净水内仓（份，1 份 = 1 个 CleanWater 物品）
	UPROPERTY() int32 CleanUnits = 0;
	// 滤芯剩余可用次数（每过滤 1 份扣 1 次，耗尽须换滤芯）
	UPROPERTY() int32 FilterCharges = 0;
	// 当前一份的过滤进度（秒，0..当前滤芯种类的每份秒数）
	UPROPERTY() float FilterProgressSeconds = 0.f;
	// 滤芯种类（0=纤维滤芯，1=木炭滤芯，与 ELDPurifierFilterKind
	// 枚举值对齐）。旧档无此字段时默认 0=纤维滤芯兼容，不升存
	// 档版；ImportState 对非法值钳回 0（见 Docs/CharcoalFilter.md）
	UPROPERTY() int32 FilterKind = 0;
};

// 交互请求：玩家在距离内交互时广播，集成方（主角
// HandlePurifierInteractRequested）按状态分发单一交互键：
// 内仓有净水先取净水（查背包 CapacityFor(CleanItemId) 再回调
// TryTakeCleanWater(容量)，满包取 0 份、剩余留仓不吞）；
// 滤芯耗尽则按种类扣材料换滤芯（材料 Id/数量查
// GetFilterMaterialItemIdForKind/GetFilterMaterialCostForKind，
// 扣包后回调 TryReplaceFilterWithKind，建议背包有木炭优先炭
// 滤芯；旧 TryReplaceFilter 保留转纤维）；其余往队列放入浑水
// （扣背包浑水后回调 TryLoadDirtyWater）。未绑定监听时 Interact
// 返回 false 无动作（本类不直接碰背包，与 LDRainCollector 同
// 口径；主角
// Interact 分支会先绑再调）。
DECLARE_DYNAMIC_MULTICAST_DELEGATE_TwoParams(FOnLDPurifierInteractRequested, ALDWaterPurifier*, Purifier, AActor*, Interactor);
// 放入浑水成功（蓝图接音效/粒子/UI 提示）：Count 为实际放入份数
DECLARE_DYNAMIC_MULTICAST_DELEGATE_ThreeParams(FOnLDPurifierDirtyLoaded, ALDWaterPurifier*, Purifier, AActor*, Interactor, int32, Count);
// 取出净水成功：Count 为实际取走份数
DECLARE_DYNAMIC_MULTICAST_DELEGATE_ThreeParams(FOnLDPurifierCleanTaken, ALDWaterPurifier*, Purifier, AActor*, Interactor, int32, Count);
// 滤芯更换成功（耐久回满）
DECLARE_DYNAMIC_MULTICAST_DELEGATE_TwoParams(FOnLDPurifierFilterReplaced, ALDWaterPurifier*, Purifier, AActor*, Interactor);
// 机器状态整数变化（放入/取出/过滤完成一份/换滤芯/滤芯耗尽）：
// UI 水位/滤芯提示听这个，不用轮询；过滤小数进度不广播防刷屏
DECLARE_DYNAMIC_MULTICAST_DELEGATE_OneParam(FOnLDPurifierStateChanged, ALDWaterPurifier*, Purifier);

// ============================================================================
// 净水器（营地设施，生存净水源；末世生存对标《明日之后》净水
// 设施，只借玩法不抄素材）
// - 水源闭环：雨水收集器蓄浑水（DirtyWater）-> 放入净水器队列
//   定时过滤 -> 净水（CleanWater，物品表已有）存内仓 -> 玩家
//   取出。与篝火烧水配方（浑水+木材 6 秒，LDCraftingComponent
//   已有）并行：篝火快但每份烧 1 木材且人要在场，净水器慢
//   （纤维 30 秒/份、木炭 20 秒/份）但无人值守批量过滤、只耗
//   滤芯耐久，两条线互补
//   不互相替代。
// - 滤芯双种类（耐久次数计，每过滤 1 份扣 1 次）：纤维滤芯
//   2 纤维换满 20 次、30 秒/份（原有路径）；木炭滤芯 2 木炭
//   （Charcoal，土窑闷烧产出）换满 40 次、20 秒/份，更耐用
//   也更快，是木炭除高效燃料外的直接用途。过滤推进/进度/
//   换芯回满都按当前种类数值，换种类时进度秒数钳到新上限内、
//   队列不丢。滤芯耗尽时队列暂停过滤（进度保留不丢），内仓
//   已有净水仍可取；内仓满时同样暂停（不溢出、不吞浑水），
//   取走净水后自动继续。
// - 数值（骨架值待真机手玩调）：浑水队列/净水内仓各 10 份
//   （= CleanWater 一格堆叠 20 的一半，满仓取一次不占满一格；
//   两台雨水收集器一夜雨蓄 8~20 份浑水，一台净水器一轮队列
//   吃得下大半）；纤维滤芯过滤 30 秒/份，满队列 10 份约 5 分
//   钟滤完，与一天 20 分钟（LDGameMode DayLengthSeconds）节奏
//   匹配：早上放水、中午取水。纤维滤芯 20 次 = 两满队列换一
//   次，2 纤维造价远低于篝火烧 20 份的 20 木材，差价用时间
//   补；木炭滤芯 40 次 = 四满队列换一次、20 秒/份满队列约
//   3 分 20 秒，2 木炭造价（一窑 6 木材出 4 木炭，半窑）换
//   速度与耐久。
// - 手机架构：不开 Tick。5 秒一拍（0.2Hz）定时器推进过滤，
//   首拍随机错峰；空转一拍只是几次整数比较。数值远距照常
//   推进（远处净水器停过滤与玩家预期不符，同菜园/收集器
//   口径），距离裁剪只裁视觉刷新（水位管高度，玩家远于
//   VisualCullDistance 不刷、靠近补刷、交互强刷）。
// - 建造接线：继承 ALDBuildPiece 而非 AActor，是为让玩家自建
//   的净水器也有真逻辑——制作系统产物只能是背包物品、放不下
//   设施，故「配方」走建造系统构件表
//   （ULDBuildingComponent::DefaultDefs 的 WaterPurifier 行，
//   造价即配方：木板+废铁+纤维），其 PieceClass 显式指本类
//   C++ 路径，建造放置 Spawn 出的即本类本体、过滤/存取/存档
//   全通；ghost 预览仍是基类占位盒（同其他构件）。营地预置
//   一台与自建件同类同逻辑。拆除守卫：队列/内仓非空拒绝拆除
//   （CanDemolish，建造组件 CanDemolishPiece 查），防拆机吞水；
//   滤芯剩余次数拆除不返还（消耗品口径）。
// - 占位视觉不是白膜：机身走继承的 Mesh 组件（引擎 Cube
//   拉成箱体+锈褐染色，蓝图指定正式网格则不覆盖）；顶部进水
//   斗、横置滤芯筒、导水管、出水嘴、底座、浑水/净水双水位管
//   为引擎基础形染色拼装常驻（灰黄低饱和末世色），水位管随
//   队列/内仓升降，滤芯筒按种类染色（纤维灰黄、木炭深灰黑），
//   耗尽时锈红提示优先于种类色。正式网格不染色（拼装件恒染
//   色，同雨水收集器集雨盘口径）。
// - 交互命名与主角对齐：主角 ALDPlayerCharacter::Interact()
//   射线命中 HitBox（Visibility 通道）后调本类 Interact，与
//   收集器/菜园同签名同口径；战斗按钮/物品栏布局不受影响。
// ⚠️ 未编译验证（本机无 UE 环境），数值均为骨架值待真机手玩调。
// ============================================================================
UCLASS(Blueprintable)
class LASTDAWN_API ALDWaterPurifier : public ALDBuildPiece
{
	GENERATED_BODY()
public:
	ALDWaterPurifier();
	virtual void BeginPlay() override;
	virtual void EndPlay(const EEndPlayReason::Type EndPlayReason) override;

	// 进水斗（引擎 Cylinder 压扁，构造期定形；蓝图可换）
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "WaterPurifier")
	UStaticMeshComponent* HopperMesh = nullptr;
	// 横置滤芯筒（Cylinder 横放；按滤芯种类染色、耗尽锈红
	// 优先，见 RefreshVisual）
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "WaterPurifier")
	UStaticMeshComponent* FilterDrumMesh = nullptr;
	// 导水管（细 Cylinder 竖置于机身正面）
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "WaterPurifier")
	UStaticMeshComponent* PipeMesh = nullptr;
	// 出水嘴（Cube 斜置于导水管下端）
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "WaterPurifier")
	UStaticMeshComponent* SpoutMesh = nullptr;
	// 底座（Cube 压扁垫底）
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "WaterPurifier")
	UStaticMeshComponent* BaseMesh = nullptr;
	// 浑水水位管：随队列升降，空队列隐藏（见 RefreshVisual）
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "WaterPurifier")
	UStaticMeshComponent* DirtySightMesh = nullptr;
	// 净水水位管：随内仓升降，空仓隐藏
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "WaterPurifier")
	UStaticMeshComponent* CleanSightMesh = nullptr;
	// 交互/阻挡盒：Visibility 供 Interact 射线命中、Pawn 防穿机
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "WaterPurifier")
	UBoxComponent* HitBox = nullptr;

	// 存档对号标记：关卡预置填唯一值（Purifier_Camp_01）；留空
	// 则 BeginPlay 按落点坐标派生（自建件口径，见存档结构注释）
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "WaterPurifier")
	FName PurifierId = NAME_None;
	// 交互距离（cm，与主角 InteractRange 350、收集器/菜园对齐）
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "WaterPurifier",
		meta = (ClampMin = "0.0"))
	float InteractRange = 350.f;
	// 视觉刷新裁剪距离（cm）：玩家远于此不刷水位管（过滤照常）
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "WaterPurifier",
		meta = (ClampMin = "0.0"))
	float VisualCullDistance = 6000.f;

	// 浑水队列容量（份）
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "WaterPurifier|Filter",
		meta = (ClampMin = "1"))
	int32 DirtyCapacity = 10;
	// 净水内仓容量（份）：满仓暂停过滤，取走后自动继续
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "WaterPurifier|Filter",
		meta = (ClampMin = "1"))
	int32 CleanCapacity = 10;
	// 纤维滤芯过滤 1 份的秒数（满队列 10 份约 5 分钟，见类
	// 注释；当前实际秒数查 GetEffectiveFilterSecondsPerUnit）
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "WaterPurifier|Filter",
		meta = (ClampMin = "1.0"))
	float FilterSecondsPerUnit = 30.f;
	// 纤维滤芯满耐久次数（每过滤 1 份扣 1 次；新机默认纤维
	// 滤芯回满，当前种类上限查 GetMaxFilterCharges）
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "WaterPurifier|Filter",
		meta = (ClampMin = "1"))
	int32 MaxFilterCharges = 20;
	// 过滤检查间隔（秒）：默认 5 秒 = 0.2Hz，手机低频口径
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "WaterPurifier|Filter",
		meta = (ClampMin = "1.0"))
	float CheckIntervalSeconds = 5.f;
	// 放入的浑水物品 Id（物品表已有 DirtyWater）
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "WaterPurifier|Filter")
	FName DirtyItemId = TEXT("DirtyWater");
	// 产出的净水物品 Id（物品表已有 CleanWater）
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "WaterPurifier|Filter")
	FName CleanItemId = TEXT("CleanWater");
	// 纤维滤芯换芯材料物品 Id（物品表已有 Fiber）
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "WaterPurifier|Filter")
	FName FilterMaterialItemId = TEXT("Fiber");
	// 换一次纤维滤芯的材料数量
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "WaterPurifier|Filter",
		meta = (ClampMin = "1"))
	int32 FilterMaterialCost = 2;
	// 木炭滤芯换芯材料物品 Id（物品表已有 Charcoal，土窑产出）
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "WaterPurifier|Filter")
	FName CharcoalFilterMaterialItemId = TEXT("Charcoal");
	// 换一次木炭滤芯的材料数量
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "WaterPurifier|Filter",
		meta = (ClampMin = "1"))
	int32 CharcoalFilterMaterialCost = 2;
	// 木炭滤芯满耐久次数（纤维滤芯两倍，见类注释）
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "WaterPurifier|Filter",
		meta = (ClampMin = "1"))
	int32 CharcoalMaxFilterCharges = 40;
	// 木炭滤芯过滤 1 份的秒数（比纤维滤芯快，见类注释）
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "WaterPurifier|Filter",
		meta = (ClampMin = "1.0"))
	float CharcoalFilterSecondsPerUnit = 20.f;

	UPROPERTY(BlueprintAssignable, Category = "WaterPurifier")
	FOnLDPurifierInteractRequested OnPurifierInteractRequested;
	UPROPERTY(BlueprintAssignable, Category = "WaterPurifier")
	FOnLDPurifierDirtyLoaded OnDirtyWaterLoaded;
	UPROPERTY(BlueprintAssignable, Category = "WaterPurifier")
	FOnLDPurifierCleanTaken OnCleanWaterTaken;
	UPROPERTY(BlueprintAssignable, Category = "WaterPurifier")
	FOnLDPurifierFilterReplaced OnFilterReplaced;
	UPROPERTY(BlueprintAssignable, Category = "WaterPurifier")
	FOnLDPurifierStateChanged OnPurifierStateChanged;

	// 统一交互入口（主角 Interact 射线命中本台时调用，与收集器/
	// 菜园同签名；Interactor 传空按玩家 Pawn 算距离）。距离内且
	// 有监听时广播 OnPurifierInteractRequested 返回 true（集成
	// 方按取净水/换滤芯/放浑水优先级分发，见委托注释）；超距/
	// 无监听返回 false 无动作，状态看 GetInteractPrompt。
	UFUNCTION(BlueprintCallable, Category = "WaterPurifier|Interact")
	bool Interact(AActor* Interactor);
	// HUD 交互提示文案（与集成方分发优先级一致：取净水 > 换
	// 滤芯 > 放浑水/过滤中）；文案暂为中文直写，未接本地化表
	UFUNCTION(BlueprintPure, Category = "WaterPurifier|Interact")
	FText GetInteractPrompt() const;

	// 放入浑水：实际放入 min(队列空位, MaxUnits) 份进队列，
	// 返回放入份数（0 = 队列满或 MaxUnits<=0）。本函数不扣
	// 背包，集成方先按 GetDirtySpace 与背包浑水数取小扣包、再
	// 以扣得数调用；万一放入少于已扣（队列被改），差额由集成
	// 方退回背包。成功放入标脏合并自动存。
	UFUNCTION(BlueprintCallable, Category = "WaterPurifier")
	int32 TryLoadDirtyWater(int32 MaxUnits, AActor* Interactor);
	// 取出净水：实际取走 min(内仓净水, MaxUnits) 份并从内仓
	// 扣除，返回取走份数（0 = 内仓空或 MaxUnits<=0，满包时
	// 集成方传 CapacityFor 结果 0 即不吞水、剩余留仓）。本
	// 函数不入包，集成方拿到返回值后 AddItem(CleanItemId,
	// 返回值)；万一入包仍有剩余（容量预检与入包之间背包被
	// 改），把剩余经 AddCleanUnits 退回内仓。成功取走标脏。
	UFUNCTION(BlueprintCallable, Category = "WaterPurifier")
	int32 TryTakeCleanWater(int32 MaxUnits, AActor* Interactor);
	// 往内仓加净水（入包剩余退回/调试注水）：钳到内仓容量，
	// 返回实际加入份数
	UFUNCTION(BlueprintCallable, Category = "WaterPurifier")
	int32 AddCleanUnits(int32 Units);
	// 更换滤芯（旧接口保留）：内部转
	// TryReplaceFilterWithKind(Fiber, Interactor)，保证旧调用
	// 不破；新集成走带种类版本。
	UFUNCTION(BlueprintCallable, Category = "WaterPurifier")
	bool TryReplaceFilter(AActor* Interactor);
	// 按种类更换滤芯：仅滤芯耗尽时可换，换后当前种类变为
	// Kind、耐久按该种类上限回满、已累积进度秒数钳到新种类
	// 每份秒数内（队列不丢），返回 true；滤芯未耗尽返回
	// false 不浪费材料（集成方据此不扣/退回材料）。本函数不
	// 扣材料，集成方先按 GetFilterMaterialItemIdForKind/
	// GetFilterMaterialCostForKind 查背包、扣包后调用，调用
	// 失败退回材料。成功更换标脏合并自动存。
	UFUNCTION(BlueprintCallable, Category = "WaterPurifier")
	bool TryReplaceFilterWithKind(ELDPurifierFilterKind Kind, AActor* Interactor);
	// 当前装的滤芯种类（新机默认纤维滤芯）
	UFUNCTION(BlueprintPure, Category = "WaterPurifier")
	ELDPurifierFilterKind GetFilterKind() const;
	// 当前种类过滤 1 份的秒数（纤维 30 秒/木炭 20 秒，调参
	// 后以属性为准；过滤推进与进度 01 都按此值）
	UFUNCTION(BlueprintPure, Category = "WaterPurifier")
	float GetEffectiveFilterSecondsPerUnit() const;
	// 当前种类滤芯满耐久次数（纤维 20/木炭 40；与属性
	// MaxFilterCharges 不重名，该属性是纤维滤芯上限）
	UFUNCTION(BlueprintPure, Category = "WaterPurifier")
	int32 GetMaxFilterCharges() const;
	// GetMaxFilterCharges 的别名（同义，集成方任选其一）
	UFUNCTION(BlueprintPure, Category = "WaterPurifier")
	int32 GetCurrentMaxFilterCharges() const;
	// 指定种类换芯材料物品 Id（纤维 Fiber/木炭 Charcoal）
	UFUNCTION(BlueprintPure, Category = "WaterPurifier")
	FName GetFilterMaterialItemIdForKind(ELDPurifierFilterKind Kind) const;
	// 指定种类换一次芯的材料数量（两类默认均为 2）
	UFUNCTION(BlueprintPure, Category = "WaterPurifier")
	int32 GetFilterMaterialCostForKind(ELDPurifierFilterKind Kind) const;
	// 快进模拟若干真实秒（按检查间隔分步）：离线结算/调试/
	// 自动化验证用，口径与定时器一致
	UFUNCTION(BlueprintCallable, Category = "WaterPurifier")
	void SimulateSeconds(float Seconds);

	UFUNCTION(BlueprintPure, Category = "WaterPurifier")
	int32 GetDirtyUnits() const { return DirtyUnits; }
	UFUNCTION(BlueprintPure, Category = "WaterPurifier")
	int32 GetCleanUnits() const { return CleanUnits; }
	// 队列空位（集成方放入前与背包浑水数取小）
	UFUNCTION(BlueprintPure, Category = "WaterPurifier")
	int32 GetDirtySpace() const;
	UFUNCTION(BlueprintPure, Category = "WaterPurifier")
	int32 GetFilterCharges() const { return FilterCharges; }
	UFUNCTION(BlueprintPure, Category = "WaterPurifier")
	bool IsFilterExhausted() const { return FilterCharges <= 0; }
	// 当前一份过滤进度 0..1（队列空/暂停时为已累积进度）
	UFUNCTION(BlueprintPure, Category = "WaterPurifier")
	float GetFilterProgress01() const;
	// 是否正在过滤（队列有浑水、内仓未满、滤芯未耗尽）
	UFUNCTION(BlueprintPure, Category = "WaterPurifier")
	bool IsFiltering() const;
	// 拆除守卫：队列与内仓皆空才可拆（建造组件
	// CanDemolishPiece 查，非空拒绝拆除防吞水；滤芯剩余次数
	// 不返还）。预置台不走建造拆除，此口径只约束自建件。
	UFUNCTION(BlueprintPure, Category = "WaterPurifier")
	bool CanDemolish() const { return DirtyUnits <= 0 && CleanUnits <= 0; }

	// 存档导出/导入（结构口径见 FLDWaterPurifierSaveData
	// 注释）。ImportState 不广播放入/取出/状态事件，只恢复
	// 队列/内仓/滤芯/进度+刷视觉；PurifierId 以本台配置/派生
	// 为准不被存档覆盖。须在 BeginPlay 之后调用（占位视觉在
	// BeginPlay 落地）。
	FLDWaterPurifierSaveData ExportState() const;
	void ImportState(const FLDWaterPurifierSaveData& Data);

private:
	// 过滤定时器一拍：推进 StepFilter 并按距离裁剪刷视觉
	void FilterCheck();
	// 推进 DeltaSeconds 的过滤（定时器与 SimulateSeconds 共用，
	// 保证两条路径口径一致）：内仓满/滤芯耗尽/队列空时暂停且
	// 进度保留；完成一份扣队列与滤芯、净水进内仓并广播状态
	// 变化（不标脏，见存档结构注释）
	void StepFilter(float DeltaSeconds);
	// 占位拼装（引擎基础形+染色，BeginPlay 一次；蓝图已给组件
	// 指定网格时不覆盖）
	void EnsureAssemblyVisuals();
	// 机身视觉落地：蓝图已指定网格不动；否则占位箱体+锈褐染色
	// （BeginPlay 一次；自建件 BeginPlay 先于建造组件占位盒
	// 检查，HasMesh 为真不会被通用占位盒覆盖）
	void ResolveBodyVisual();
	// 按队列/内仓刷双水位管高度/显隐+滤芯筒耗尽染色（交互/
	// 存取/近距定时器调用）
	void RefreshVisual();
	// 单个水位管刷新：Fill01 决定高度（底锚定）与显隐
	void RefreshSightTube(UStaticMeshComponent* Tube, float Fill01, float Y);
	// 占位色写入（动态材质实例 Color/BaseColor/Tint 同名参数，
	// 与 LDRainCollector 占位色同口径；无 MID 时静默）
	void ApplyPlaceholderTint(UMaterialInstanceDynamic*& Mid,
		UStaticMeshComponent* MeshComp, const FLinearColor& Color);

	int32 DirtyUnits = 0;
	int32 CleanUnits = 0;
	// 当前滤芯种类（BeginPlay 重置为纤维，读档 ImportState 覆盖）
	ELDPurifierFilterKind FilterKind = ELDPurifierFilterKind::Fiber;
	int32 FilterCharges = 0;
	float FilterProgressSeconds = 0.f;
	// 滤芯筒是否为本类占位拼装（是才做耗尽染色，正式网格不染）
	bool bDrumPlaceholder = false;
	// 占位动态材质（仅占位件创建；UPROPERTY 防 GC）
	UPROPERTY(Transient)
	UMaterialInstanceDynamic* BodyTintMaterial = nullptr;
	UPROPERTY(Transient)
	UMaterialInstanceDynamic* HopperTintMaterial = nullptr;
	UPROPERTY(Transient)
	UMaterialInstanceDynamic* DrumTintMaterial = nullptr;
	UPROPERTY(Transient)
	UMaterialInstanceDynamic* PipeTintMaterial = nullptr;
	UPROPERTY(Transient)
	UMaterialInstanceDynamic* SpoutTintMaterial = nullptr;
	UPROPERTY(Transient)
	UMaterialInstanceDynamic* BaseTintMaterial = nullptr;
	UPROPERTY(Transient)
	UMaterialInstanceDynamic* DirtySightTintMaterial = nullptr;
	UPROPERTY(Transient)
	UMaterialInstanceDynamic* CleanSightTintMaterial = nullptr;

	FTimerHandle FilterTimer;
};

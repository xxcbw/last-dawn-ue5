#pragma once
#include "CoreMinimal.h"
#include "LDBuildPiece.h" // FLDPreviewPartLayout（占位拼装/ghost 共用布局表）
#include "Systems/LDItemTypes.h" // FLDItemAmount（建造造价）
#include "TimerManager.h"
#include "LDCheesePress.generated.h"

class UBoxComponent;
class UStaticMeshComponent;
class UMaterialInstanceDynamic;
class ALDCheesePress;

// 奶酪压制架单个压位存档（纯数据，无 UObject 引用）：
// bOccupied=false 表示空位（ProgressSeconds 恒 0）；
// ProgressSeconds 为已压制秒数（0..PressSecondsPerSlot，
// =PressSecondsPerSlot 且占用 = 已压成但成品仓满暂留压位）。
// 原料恒为羊奶 SheepMilk，不另记原料 Id 防脏值。
USTRUCT(BlueprintType)
struct LASTDAWN_API FLDCheesePressSlotSaveData
{
	GENERATED_BODY()
	UPROPERTY() bool bOccupied = false;
	UPROPERTY() float ProgressSeconds = 0.f;
};

// 奶酪压制架存档（纯数据，与制盐盘 FLDSaltPanSaveData /
// 晾晒架 FLDDryingRackSaveData 同口径）。
// 已接入存档 v44（集成批）：
// FLDWorldSaveData 加 TArray<FLDCheesePressSaveData>
// CheesePresses，ULDSaveSubsystem 收集侧全图按
// CheesePressId 去重 ExportState、恢复侧仅当
// LoadedSaveVersion >= 44 且数组非空才按 CheesePressId
// 对号 ImportState（旧档整段跳过、压制架保持关卡初始
// 空架，不拿默认值覆盖活状态），恢复在建造组件
// ImportFromSave 之后（自建架按建造记录同坐标重生、派生
// 同一 CheesePressId）。空架同样入档防预置架初始内容
// 读档刷回。
// Location/Rotation/Health 与建造记录重叠仍登记：关卡
// 预置架无建造记录靠它恢复耐久（ImportState 不传送、只
// 校验落点偏差并钳 Health，同制盐盘口径）；自建架同刻
// 导出一致。
// CheesePressId 唯一标记：关卡预置填
// CheesePress_Camp_01；玩家自建件 BeginPlay 按落点派生
// CheesePress_Built_<X>_<Y>（同制盐盘/晾晒架口径，同落点
// 叠放撞 Id 只捕获第一座）。
// 压制进度推进不标脏（5 秒一拍，标脏会让自动存周期写
// 盘，同制盐盘口径），靠下一次存档捕获当刻值；投奶/取
// 奶酪动了背包、由各自路径标脏。离线压制不结算：存进度
// 本身，读档后从原值继续（同制盐盘/晾晒架口径）。酸雨
// 暂停注入态不入档，读档后由集成方重新注入（本类亦自查
// 主角酸雨组件，见类注释）。
USTRUCT(BlueprintType)
struct LASTDAWN_API FLDCheesePressSaveData
{
	GENERATED_BODY()
	UPROPERTY() FName CheesePressId = NAME_None;
	UPROPERTY() FVector Location = FVector::ZeroVector;
	UPROPERTY() FRotator Rotation = FRotator::ZeroRotator;
	// -1 = 未记录（ImportState 不覆盖当前耐久）
	UPROPERTY() float Health = -1.f;
	// 各压位（长度应 = MaxSlots，ImportState 按当前压位数钳）
	UPROPERTY() TArray<FLDCheesePressSlotSaveData> Slots;
	// 成品仓奶酪待取份数
	UPROPERTY() int32 ReadyCheeseCount = 0;
};

// 交互请求：玩家在距离内交互时广播，集成方（主角交互
// 分发）按状态分发单一交互键，建议优先级：破损走修理
// （查 IsBroken）> 有待取奶酪先取货（查背包
// CapacityFor(CheeseItemId) 再回调 TryCollectCheese，
// 满包传 0 份、剩余留架不吞）> 投羊奶（背包 SheepMilk
// >= MilkPerSlot 时 RemoveItem 原子扣除 MilkPerSlot 后
// 回调 TryLoadMilk，返回 false 时把扣除的羊奶全额退回
// 背包；投奶前也可先查 CanLoadMilk 拿中文原因 Toast）。
// 压位全满/成品仓将满时无可做动作，集成方 Toast 状态
// （GetStatusText）。未绑定监听时 Interact 返回 false
// 无动作（本类不直接碰背包，与制盐盘/晾晒架同口径）。
DECLARE_DYNAMIC_MULTICAST_DELEGATE_TwoParams(FOnLDCheesePressInteractRequested, ALDCheesePress*, CheesePress, AActor*, Interactor);
// 投奶成功一个压位：MilkCount 为本压位投奶份数
// （= MilkPerSlot），OccupiedSlots 为投后占用压位数
DECLARE_DYNAMIC_MULTICAST_DELEGATE_FourParams(FOnLDCheesePressMilkLoaded, ALDCheesePress*, CheesePress, AActor*, Interactor, int32, MilkCount, int32, OccupiedSlots);
// 一块奶酪压成入成品仓：ReadyCheeseCount 为入仓后待取
// 总数。成品仓满暂留压位时不广播、取货腾仓入仓那刻才
// 广播。UI/音效提示听这个，不轮询
DECLARE_DYNAMIC_MULTICAST_DELEGATE_TwoParams(FOnLDCheesePressCheeseFinished, ALDCheesePress*, CheesePress, int32, ReadyCheeseCount);
// 取奶酪成功：TakenCount 为实际取走的奶酪份数
DECLARE_DYNAMIC_MULTICAST_DELEGATE_ThreeParams(FOnLDCheesePressCheeseCollected, ALDCheesePress*, CheesePress, AActor*, Interactor, int32, TakenCount);
// 暂停状态翻转（true=酸雨暂停或破损暂停压制）：HUD 小字/
// 提示听这个，不轮询。普通雨不暂停、不触发本委托
DECLARE_DYNAMIC_MULTICAST_DELEGATE_TwoParams(FOnLDCheesePressPausedChanged, ALDCheesePress*, CheesePress, bool, bPaused);
// 架状态整数变化（投奶/一块压成/取货/满仓暂留）：UI 提示
// 听这个，压制小数进度不广播防刷屏
DECLARE_DYNAMIC_MULTICAST_DELEGATE_OneParam(FOnLDCheesePressStateChanged, ALDCheesePress*, CheesePress);

// ============================================================================
// 奶酪压制架（营地设施，畜牧深加工；末世生存对标
// 《明日之后》奶制品加工玩法，只借玩法不抄素材）
// - 定位：羊奶 SheepMilk（畜牧围栏产出，物品表已有，
//   腐败 3.0/游戏小时属易腐）压成奶酪 Cheese（新物品，
//   由主线在物品表登记+图标+腐败口径，本类只引用 Id
//   字符串 FName("Cheese")）。奶酪定位为慢腐高饱食的
//   储备粮（建议数值见 Docs/CheesePress.md），代价是
//   2 份羊奶换 1 份、要等 900 秒、占营地一块地，不是
//   随身秒搓；与晾晒架（生肉/生鱼风干）并列为保鲜链的
//   畜牧一环。
// - 并行压位（与晾晒架同口径、与制盐盘单批区分）：
//   MaxSlots 4 个压位并行压制，每压位投 MilkPerSlot
//   2 份羊奶 -> CheesePerSlot 1 份奶酪，压制
//   PressSecondsPerSlot 900 秒（一天 20 分钟口径约 3/4
//   个昼夜：清晨投奶、傍晚收酪；与制盐盘/鞣皮架单批
//   900 秒同一量级）。成品仓上限 ReadyCapacity 8 份
//   （= 两满架产出）；成品仓余量装不下「在压压位数 +
//   本压位」产出时不许投奶（CanLoadMilk 拒绝并给中文
//   原因），先取奶酪腾仓——满仓不吞料。压成那刻若仓被
//   外部注货塞满，奶酪暂留压位（进度钳满、占位不释放），
//   取货腾仓后自动入仓，不溢出不吞成品。压制中也可取
//   走仓内已有奶酪。
// - 天气口径（与晾晒架/制盐盘区分）：压制架自带棚顶、
//   棚下作业，普通雨不暂停压制；只有酸雨暂停（酸液
//   渗入会毁掉整块奶酪，进度保留、不吞奶、酸雨停自动
//   继续；投奶/取货酸雨中照常）。酸雨状态两路取或：
//   集成注入开关 bAcidRainPaused（SetAcidRainPaused，
//   主线 SyncFacilityEnvironment 只注入酸雨、不要把
//   普通雨算进来）或本类自查主角
//   ULDAcidRainComponent::IsAcidRaining（同晾晒架自查
//   口径，集成未注入时也不漏停）；找不到主角/组件按无
//   酸雨处理，不锁死设施。沙尘暴/雾不暂停。
// - 破损停产：耐久 <= BrokenHealthFraction（30%，同
//   制盐盘/织布机破损线口径）时木架歪斜、压板压不实——
//   暂停全部压位进度（进度保留、不吞奶）、不许投新奶
//   （CanLoadMilk 拒绝），修理回破损线以上后自动恢复
//   （定时器每拍现查耐久，集成方修理后也可调
//   RefreshPauseState 立即对齐）。取奶酪破损时照常（先
//   把成品取走不受架体状态挡）。修理走建造组件
//   RepairPiece/RepairActorPiece，本类不另设 Repair
//   入口防双通道扣料。
// - 手机架构：不开 Tick、无动态光。仅有压位在压（未压
//   成暂留）时跑 5 秒一拍（0.2Hz）定时器，首拍随机错
//   峰；空架/全部压成暂留停表零轮询（只有成品待取也停
//   表，取货时同步入仓）。暂停期间保持跑表查酸雨停/修
//   理恢复（bAcidRainPaused 直接写属性也能被下一拍发
//   现）。数值远距照常推进（同制盐盘口径），距离裁剪
//   只裁视觉刷新（奶块/压板显隐升降，玩家远于
//   VisualCullDistance 不刷、靠近补刷、交互强刷）。
//   拼装件无阴影、无碰撞（碰撞归 HitBox），静默降级、
//   不弹窗；默认均衡档新增负载可忽略。
// - 建造接线（v44 已集成）：继承 ALDBuildPiece，造价
//   BuildCosts() 木板 Plank x6 + 石头 Stone x4 + 废铁
//   Scrap x2（木板做架体/压板/棚顶、石头做石重锤与墩
//   脚、废铁做压杆箍件；重于晾晒架 4/4、轻于制盐盘
//   8/4/6 的中档加工设施）、耐久 SuggestedMaxHealth
//   160（木架+石锤，与发酵桶同档）。主线在建造构件表
//   加 CheesePress 行引用上述静态表、PieceClass 显式
//   指本类 C++ 路径；拆除守卫查 CanDemolish（压位占用
//   或成品仓非空拒绝拆除，防拆架吞料吞货，原因走
//   GetDemolishBlockReason）；ghost 实形布局走
//   GetPlaceholderPartLayouts 共用表。
// - 占位视觉不是白膜：压床走继承的 Mesh 组件（深木褐
//   染色、非白兜底，蓝图指定正式网格则不覆盖，也保证
//   自建件 HasMesh 为真不被通用占位盒覆盖，同制盐盘口
//   径）；四立柱/横档/棚顶/模具框为引擎基础形染色拼装
//   常驻（灰黄低饱和末世色，棚顶即「棚下作业」普通雨
//   不停的视觉依据）；4 块奶块随压位占用显隐（鲜奶块
//   乳白低饱和 -> 压成转深黄、破损/酸雨暂停转灰），每
//   压位压板+石重锤随占用显隐并随进度缓降（压实感），
//   成品奶酪堆随成品仓显隐。正式网格不染色（拼装件恒
//   染色，同制盐盘口径）。
// - 交互命名与主角对齐：主角 ALDPlayerCharacter::
//   Interact() 射线命中 HitBox（Visibility 通道）后调
//   本类 Interact，与制盐盘/晾晒架同签名同口径；战斗
//   按钮常驻、物品栏布局不受影响，反馈走 Toast Normal
//   不弹窗。
// ⚠️ 未编译验证（本机无 UE 环境），数值均为骨架值待真机手玩调。
// ============================================================================
UCLASS(Blueprintable)
class LASTDAWN_API ALDCheesePress : public ALDBuildPiece
{
	GENERATED_BODY()
public:
	ALDCheesePress();
	virtual void BeginPlay() override;
	virtual void EndPlay(const EEndPlayReason::Type EndPlayReason) override;

	// 建议建造造价（主线建造表行引用防漂移）：木板做架体/
	// 压板/棚顶、石头做石重锤与墩脚、废铁做压杆箍件；Id
	// 均实查物品表存在（Plank 木板 / Stone 石头 / Scrap
	// 废铁，SheepMilk 羊奶亦已登记）
	static TArray<FLDItemAmount> BuildCosts();
	// 建议耐久（与构造 MaxHealth 一致，主线建造表行用）
	static constexpr float SuggestedMaxHealth = 160.f;

	// 占位拼装布局表（压床+四立柱/横档/棚顶/模具框，Cube
	// 缩放口径）：本体构造期与建造 ghost 实形预览共用同一
	// 张表，预览形状与实放空架一致不漂移。不含奶块/压板/
	// 石重锤/成品堆（空架无奶无成品，预览与实放一致）。
	// 静态表只建一次，ghost 换构件时读表拼池内件、不新建
	// Actor。
	static const TArray<FLDPreviewPartLayout>& GetPlaceholderPartLayouts();

	// 拼装件（立柱/横档/棚顶/模具框等，构造期按布局表定
	// 形、BeginPlay 挂 Cube 染色；压床走继承的 Mesh 不在
	// 此数组）
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "CheesePress")
	TArray<UStaticMeshComponent*> AssemblyParts;
	// 4 块奶块（下标 = 压位号，空位隐藏；颜色随压制进度/
	// 压成/暂停变，见 RefreshVisual）
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "CheesePress")
	TArray<UStaticMeshComponent*> CurdMeshes;
	// 4 块压板（下标 = 压位号，占用时显示并随进度缓降）
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "CheesePress")
	TArray<UStaticMeshComponent*> PressPlateMeshes;
	// 4 块石重锤（下标 = 压位号，压在压板上随压板升降）
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "CheesePress")
	TArray<UStaticMeshComponent*> StoneWeightMeshes;
	// 成品奶酪堆（架前地面，成品仓非空时显示）
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "CheesePress")
	UStaticMeshComponent* CheeseStackMesh = nullptr;
	// 交互/阻挡盒：Visibility 供 Interact 射线命中、Pawn 防穿架
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "CheesePress")
	UBoxComponent* HitBox = nullptr;

	// 存档对号标记：关卡预置填唯一值（CheesePress_Camp_01）；
	// 留空则 BeginPlay 按落点坐标派生（自建件口径，见存档注释）
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "CheesePress")
	FName CheesePressId = NAME_None;
	// 交互距离（cm，与主角 InteractRange 350、制盐盘对齐）
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "CheesePress",
		meta = (ClampMin = "0.0"))
	float InteractRange = 350.f;
	// 视觉刷新裁剪距离（cm）：玩家远于此不刷奶块/压板
	// （压制照常）
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "CheesePress",
		meta = (ClampMin = "0.0"))
	float VisualCullDistance = 6000.f;
	// 破损阈值（耐久比例）：<= 本值暂停压制且不许投奶
	// （同制盐盘/织布机 0.3 破损线口径）
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "CheesePress",
		meta = (ClampMin = "0.0", ClampMax = "1.0"))
	float BrokenHealthFraction = 0.3f;

	// 酸雨暂停注入开关（集成方查酸雨状态后注入，只认酸雨、
	// 普通雨不要注入 true，棚下作业普通雨不停，见类注释）：
	// 可直接写本属性（定时器每拍现读、下一拍生效），也可调
	// SetAcidRainPaused 立即对齐暂停缓存与视觉。本类同时自
	// 查主角酸雨组件，两路取或，任一成立即暂停。
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "CheesePress|Environment")
	bool bAcidRainPaused = false;

	// 投料/产出物品 Id（SheepMilk 羊奶物品表已有；Cheese
	// 奶酪为新物品，由主线在物品表登记+图标，本类只引用
	// Id 字符串 FName("Cheese")）
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "CheesePress|Recipe")
	FName MilkItemId = TEXT("SheepMilk");
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "CheesePress|Recipe")
	FName CheeseItemId = TEXT("Cheese");
	// 压位数（并行压制位；改此值须同步奶块/压板/石重锤
	// 构造数，构造固定建 4 套，超出部分无单压位视觉但数
	// 值照常）
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "CheesePress|Recipe",
		meta = (ClampMin = "1"))
	int32 MaxSlots = 4;
	// 每压位投羊奶份数（2 份羊奶压 1 份奶酪，见类注释）
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "CheesePress|Recipe",
		meta = (ClampMin = "1"))
	int32 MilkPerSlot = 2;
	// 每压位产奶酪份数
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "CheesePress|Recipe",
		meta = (ClampMin = "1"))
	int32 CheesePerSlot = 1;
	// 每压位压制秒数（900 秒约 3/4 个昼夜，见类注释；
	// 酸雨/破损暂停时实际墙钟更长，普通雨不停）
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "CheesePress|Recipe",
		meta = (ClampMin = "1.0"))
	float PressSecondsPerSlot = 900.f;
	// 成品仓容量（份）：仓余量装不下在压产出+本压位时不
	// 许投奶（满仓不吞料，见类注释）
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "CheesePress|Recipe",
		meta = (ClampMin = "1"))
	int32 ReadyCapacity = 8;
	// 压制检查间隔（秒）：默认 5 秒 = 0.2Hz，手机低频口径
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "CheesePress|Recipe",
		meta = (ClampMin = "1.0"))
	float CheckIntervalSeconds = 5.f;

	UPROPERTY(BlueprintAssignable, Category = "CheesePress")
	FOnLDCheesePressInteractRequested OnCheesePressInteractRequested;
	UPROPERTY(BlueprintAssignable, Category = "CheesePress")
	FOnLDCheesePressMilkLoaded OnMilkLoaded;
	UPROPERTY(BlueprintAssignable, Category = "CheesePress")
	FOnLDCheesePressCheeseFinished OnCheeseFinished;
	UPROPERTY(BlueprintAssignable, Category = "CheesePress")
	FOnLDCheesePressCheeseCollected OnCheeseCollected;
	UPROPERTY(BlueprintAssignable, Category = "CheesePress")
	FOnLDCheesePressPausedChanged OnPausedChanged;
	UPROPERTY(BlueprintAssignable, Category = "CheesePress")
	FOnLDCheesePressStateChanged OnCheesePressStateChanged;

	// 统一交互入口（主角 Interact 射线命中本架时调用，与
	// 制盐盘/晾晒架同签名；Interactor 传空按玩家 Pawn 算
	// 距离）。距离内且有监听时广播
	// OnCheesePressInteractRequested 返回 true（集成方按
	// 修理/取货/投奶优先级分发，见委托注释）；超距/无监听
	// 返回 false 无动作，状态看 GetStatusText。
	UFUNCTION(BlueprintCallable, Category = "CheesePress|Interact")
	bool Interact(AActor* Interactor);
	// HUD 状态行（中文，与集成方分发优先级一致：破损修理 >
	// 取货 > 满仓暂留 > 酸雨暂停 > 压制中 > 投奶）；文案暂
	// 为中文直写，未接本地化表
	UFUNCTION(BlueprintPure, Category = "CheesePress|Interact")
	FText GetStatusText() const;
	// HUD 交互提示（与 GetStatusText 同文案，方便主角按
	// 既有建造件 GetInteractPrompt 命名统一调用）
	UFUNCTION(BlueprintPure, Category = "CheesePress|Interact")
	FText GetInteractPrompt() const { return GetStatusText(); }

	// 投奶预检：有空压位、未破损、成品仓装得下在压产出+
	// 本压位奶酪才为 true。OutReason 恒填中文原因（可投奶
	// 时为空串）供 Toast 直用。不查背包羊奶量（集成方查
	// CountItem(MilkItemId) >= MilkPerSlot）。酸雨/普通雨
	// 均可投奶（投后酸雨暂停等雨停、普通雨照常压），预检
	// 不挡天气。
	UFUNCTION(BlueprintCallable, Category = "CheesePress")
	bool CanLoadMilk(FString& OutReason) const;
	// 投奶：占一个空压位开始压制（本压位 MilkPerSlot 份
	// 羊奶 -> CheesePerSlot 份奶酪），返回是否成功。本函
	// 数不扣背包，集成方先查羊奶量、RemoveItem 原子扣除
	// MilkPerSlot 份 MilkItemId 后调用，返回 false 时把
	// 扣除的羊奶全额退回背包（预检过 CanLoadMilk 后正常
	// 不会失败，防竞态兜底）。成功投奶标脏合并自动存。
	UFUNCTION(BlueprintCallable, Category = "CheesePress")
	bool TryLoadMilk(AActor* Interactor = nullptr);
	// 取奶酪：实际取走 min(成品仓, MaxUnits) 份并从仓内
	// 扣除，返回实际取走份数（仓空/MaxUnits<=0 返回 0，
	// 满包时集成方传 CapacityFor(CheeseItemId) 结果 0 即
	// 不吞成品、剩余留架）。本函数不入包，集成方拿到返回
	// 值后 AddItem(CheeseItemId, 返回值)；万一入包仍有剩
	// 余，把剩余经 AddReadyCheese 退回成品仓。压制中/破
	// 损/酸雨中也可取；取货腾仓后满仓暂留的奶酪自动入仓。
	// 成功取走标脏。
	UFUNCTION(BlueprintCallable, Category = "CheesePress")
	int32 TryCollectCheese(int32 MaxUnits, AActor* Interactor = nullptr);
	// 往成品仓加奶酪（入包剩余退回/调试注货）：钳到成品仓
	// 容量，返回实际加入份数
	UFUNCTION(BlueprintCallable, Category = "CheesePress")
	int32 AddReadyCheese(int32 Units);
	// 快进模拟若干真实秒（按检查间隔分步）：离线结算/调试/
	// 自动化验证用。bIgnorePauses=false 时按当前酸雨/破损
	// 状态暂停（与定时器口径一致）；true 时假定无酸雨完好
	// 推进。
	UFUNCTION(BlueprintCallable, Category = "CheesePress")
	void SimulateSeconds(float Seconds, bool bIgnorePauses = false);
	// 立即重查暂停状态（酸雨注入+自查+破损）并刷视觉：集
	// 成方修理/造成耐久变化后调用可即时恢复/暂停，不必等
	// 下一拍；不调也行，定时器每拍现查。返回当前是否暂停。
	UFUNCTION(BlueprintCallable, Category = "CheesePress")
	bool RefreshPauseState();

	// 环境注入（集成方调用，见类注释）：酸雨暂停开关立即对
	// 齐暂停缓存/定时器/视觉，状态翻转广播 OnPausedChanged。
	// 只注入酸雨、普通雨不注入（棚下作业）。直接写
	// bAcidRainPaused 属性亦可（下一拍生效），本函数是立
	// 即生效版。
	UFUNCTION(BlueprintCallable, Category = "CheesePress|Environment")
	void SetAcidRainPaused(bool bPaused);

	// 占用压位数（含压成满仓暂留）
	UFUNCTION(BlueprintPure, Category = "CheesePress")
	int32 GetOccupiedSlots() const;
	// 还能再投几个压位（集成方投奶前判定/提示用；不含成
	// 品仓余量约束，投奶可行性以 CanLoadMilk 为准）
	UFUNCTION(BlueprintPure, Category = "CheesePress")
	int32 GetFreeSlots() const;
	// 某压位是否占用（越界返回 false）
	UFUNCTION(BlueprintPure, Category = "CheesePress")
	bool IsSlotOccupied(int32 SlotIndex) const;
	// 某压位压制进度 0..1（空位/越界返回 0）
	UFUNCTION(BlueprintPure, Category = "CheesePress")
	float GetSlotProgress01(int32 SlotIndex) const;
	// 是否有压位已压成但成品仓满暂留（取货腾仓后自动入仓）
	UFUNCTION(BlueprintPure, Category = "CheesePress")
	bool HasFinishedPending() const;
	// 成品仓奶酪待取份数
	UFUNCTION(BlueprintPure, Category = "CheesePress")
	int32 GetReadyCheeseCount() const { return ReadyCheeseCount; }
	// 成品仓还能再装几份（集成方投奶前判定/提示用）
	UFUNCTION(BlueprintPure, Category = "CheesePress")
	int32 GetFreeReadyCapacity() const
	{
		return FMath::Max(FMath::Max(ReadyCapacity, 1) - ReadyCheeseCount, 0);
	}
	// 架体是否破损（耐久 <= 破损线；现查耐久，修理后即恢复）
	UFUNCTION(BlueprintPure, Category = "CheesePress")
	bool IsBroken() const;
	// 是否正被酸雨暂停（注入开关或自查缓存任一成立；普通
	// 雨恒不暂停）
	UFUNCTION(BlueprintPure, Category = "CheesePress")
	bool IsAcidRainPaused() const
	{
		return bAcidRainPaused || bAcidRainDetected;
	}
	// 是否暂停压制（酸雨或破损任一成立；满仓暂留是已压成
	// 待入仓、不算暂停，查 HasFinishedPending）
	UFUNCTION(BlueprintPure, Category = "CheesePress")
	bool IsPaused() const { return IsAcidRainPaused() || IsBroken(); }
	// 拆除守卫：压位与成品仓皆空才可拆（建造组件
	// CanDemolishPiece 查，非空拒绝拆除防拆架吞料吞货）
	UFUNCTION(BlueprintPure, Category = "CheesePress")
	bool CanDemolish() const
	{
		return GetOccupiedSlots() <= 0 && ReadyCheeseCount <= 0;
	}
	// 拆除被拒中文原因（可拆时为空串，集成方 Toast 直用，
	// 同制盐盘 GetDemolishBlockReason 口径）
	UFUNCTION(BlueprintPure, Category = "CheesePress")
	FString GetDemolishBlockReason() const;

	// 存档导出/导入（结构与未接入说明见
	// FLDCheesePressSaveData 注释）。ImportState 不广播投
	// 奶/取货/状态事件，只恢复压位/成品/耐久+重启定时器+
	// 刷视觉；CheesePressId 以本架配置/派生为准不被存档
	// 覆盖，Location/Rotation 不传送（落点以建造重生/关
	// 卡为准，只校验偏差记日志）。须在 BeginPlay 之后调用
	// （占位视觉在 BeginPlay 落地）；酸雨注入态不入档，导
	// 入后由集成方重新注入。
	FLDCheesePressSaveData ExportState() const;
	void ImportState(const FLDCheesePressSaveData& Data);

private:
	// 单个压位运行态（与存档结构同字段，运行期另判压成
	// 暂留：bOccupied 且 ProgressSeconds >=
	// PressSecondsPerSlot 即压成待入仓，不另设标志防两处
	// 状态漂移）
	struct FLDCheesePressSlotState
	{
		bool bOccupied = false;
		float ProgressSeconds = 0.f;
	};

	// 刷新暂停缓存（酸雨注入现读 + 自查主角酸雨组件 +
	// 破损现查），合并暂停状态翻转时按 bBroadcast 广播
	// OnPausedChanged。返回当前是否暂停
	bool RefreshPausedCache(bool bBroadcast);
	// 把压成暂留压位的奶酪尽量入成品仓（取货/每拍调用）；
	// 入仓成功的压位清空并按 bBroadcast 逐块广播
	// OnCheeseFinished。返回入仓份数
	int32 CollectFinishedToReady(bool bBroadcast);

	// 压制定时器一拍：刷新暂停状态、推进 StepPressing 并
	// 按距离裁剪刷视觉；无在压压位即停表（零轮询）
	void PressCheck();
	// 推进 DeltaSeconds 的压制（定时器与 SimulateSeconds
	// 共用，保证两条路径口径一致）：先入仓此前暂留的奶酪
	// （暂停期也能入仓）；bPaused 时不涨进度；压成入仓广
	// 播、不标脏（见存档结构注释）
	void StepPressing(float DeltaSeconds, bool bPaused);
	// 按压位状态启停 5 秒定时器（空架/全部压成暂留零轮
	// 询；暂停期间保持跑表查酸雨停/修理恢复）
	void RefreshTimer();
	// 占位拼装落地：未指定正式网格的组件挂引擎 Cube 并染
	// 色（BeginPlay 一次；压床 Mesh 正式网格不动）
	void EnsurePlaceholderVisuals();
	// 按压位/成品仓/暂停状态刷奶块显隐颜色+压板石重锤升
	// 降+成品堆显隐（交互/存取/近距定时器调用）
	void RefreshVisual();
	// 占位色写入（动态材质实例 Color/BaseColor/Tint 同名
	// 参数，与制盐盘占位色同口径；无 MID 时静默）
	void ApplyPlaceholderTint(UMaterialInstanceDynamic*& Mid,
		UStaticMeshComponent* MeshComp, const FLinearColor& Color);

	TArray<FLDCheesePressSlotState> Slots;
	int32 ReadyCheeseCount = 0;
	// 自查酸雨缓存（主角 ULDAcidRainComponent 现查结果，
	// 定时器/交互/投奶时刷新；与注入开关取或）
	bool bAcidRainDetected = false;
	// 合并暂停状态缓存（酸雨或破损），翻转判定用
	bool bPausedCached = false;
	// 满仓暂留已广播过状态变化（防每拍重复广播；入仓/投
	// 奶时清零）
	bool bPendingNotified = false;
	// 占位动态材质（仅占位件创建；UPROPERTY 防 GC）。拼装
	// 件数组与布局表同序对应（压床 Mesh/成品堆各一份，
	// 奶块/压板/石重锤各一份每压位）
	UPROPERTY(Transient)
	UMaterialInstanceDynamic* BaseTintMaterial = nullptr;
	UPROPERTY(Transient)
	TArray<UMaterialInstanceDynamic*> AssemblyTintMaterials;
	UPROPERTY(Transient)
	TArray<UMaterialInstanceDynamic*> CurdTintMaterials;
	UPROPERTY(Transient)
	TArray<UMaterialInstanceDynamic*> PressPlateTintMaterials;
	UPROPERTY(Transient)
	TArray<UMaterialInstanceDynamic*> StoneWeightTintMaterials;
	UPROPERTY(Transient)
	UMaterialInstanceDynamic* StackTintMaterial = nullptr;

	FTimerHandle PressTimer;
};

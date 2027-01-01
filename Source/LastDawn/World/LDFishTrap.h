#pragma once
#include "CoreMinimal.h"
#include "LDBuildPiece.h" // FLDPreviewPartLayout（占位拼装/ghost 共用布局表）
#include "Systems/LDItemTypes.h" // FLDItemAmount（建造造价）
#include "TimerManager.h"
#include "LDFishTrap.generated.h"

class UBoxComponent;
class UStaticMeshComponent;
class UMaterialInstanceDynamic;
class ALDFishTrap;

// 饵料种类：无饵 / 生肉饵 / 草药饵。两种饵的饵效时长与
// 单轮渔获概率不同（见 ALDFishTrap 的 Meat/Herb 参数），
// 同一时间只挂一种饵，不叠加（已有饵时拒投新饵防吞饵）。
UENUM(BlueprintType)
enum class ELDFishTrapBaitType : uint8
{
	None,    // 无饵（已下笼时走低概率无饵判定）
	RawMeat, // 生肉饵：RawMeat x1，饵效长、概率高
	Herb     // 草药饵：Herb x2，饵效短、概率中
};

// 捕鱼笼存档（纯数据，无 UObject 引用，与织布机
// FLDLoomSaveData / 晾晒架同口径）。
// ⚠️ 尚未接入存档：主线集成时随当期存档版本升版，在
// FLDWorldSaveData 加 TArray<FLDFishTrapSaveData> FishTraps，
// ULDSaveSubsystem 收集侧全图按 TrapId 去重 ExportState、
// 恢复侧仅当 LoadedSaveVersion >= 接入版本且数组非空才按
// TrapId 对号 ImportState（旧档整段跳过、捕鱼笼保持关卡
// 初始空笼，不拿默认值覆盖活状态），恢复在建造组件
// ImportFromSave 之后（自建笼按建造记录同坐标重生、派生
// 同一 TrapId）。空笼同样入档防预置笼初始内容读档刷回。
// Location/Rotation/Health 与建造记录重叠仍登记：关卡
// 预置笼无建造记录靠它恢复耐久（ImportState 不传送、
// 只校验落点偏差并钳 Health，同织布机口径）；自建笼同刻
// 导出一致。
// TrapId 唯一标记：关卡预置填 FishTrap_River_01；玩家
// 自建件 BeginPlay 按落点派生 FishTrap_Built_<X>_<Y>
//（同织布机/晾晒架口径，同落点叠放撞 Id 只捕获第一台）。
// 渔获推进不标脏（5 秒一拍，标脏会让自动存周期写盘，
// 同织布机口径），靠下一次存档捕获当刻值；投饵/收鱼动了
// 背包、由各自路径标脏。离线渔获不结算：存饵料剩余时长
// 与本轮进度本身，读档后从原值继续（同织布机口径）。
// bAcidRainActive / CatchChanceMultiplier 是集成方运行时
// 注入的环境状态，不入档：读档后由集成方按当刻天气/季节
// 重新注入，未注入前按无酸雨、倍率 1 运转。
USTRUCT(BlueprintType)
struct LASTDAWN_API FLDFishTrapSaveData
{
	GENERATED_BODY()
	UPROPERTY() FName TrapId = NAME_None;
	UPROPERTY() FVector Location = FVector::ZeroVector;
	UPROPERTY() FRotator Rotation = FRotator::ZeroRotator;
	// -1 = 未记录（ImportState 不覆盖当前耐久）
	UPROPERTY() float Health = -1.f;
	// 饵料种类（None 时 BaitRemainingSeconds 忽略，导出恒 0）
	UPROPERTY() ELDFishTrapBaitType BaitType = ELDFishTrapBaitType::None;
	// 饵效剩余秒数（ImportState 按该饵时长钳、脏值钳到合法范围）
	UPROPERTY() float BaitRemainingSeconds = 0.f;
	// 本轮渔获判定已推进秒数（0..CatchIntervalSeconds）
	UPROPERTY() float CatchProgressSeconds = 0.f;
	// 笼仓内生鱼条数（0..MaxStoredFish，ImportState 钳制）
	UPROPERTY() int32 StoredFishCount = 0;
	// 是否已下笼（未下笼的空笼零定时器，见类注释）
	UPROPERTY() bool bDeployed = false;
};

// 交互请求：玩家在距离内交互时广播，集成方（主角交互
// 分发）按状态分发单一交互键：破损先修理（查 IsBroken）；
// 笼内有鱼先收鱼（查背包 CapacityFor(FishItemId) 再回调
// TryTakeFish，满包传 0 条、剩余留笼不吞）；其余投饵
//（背包有 RawMeat 优先扣 MeatBaitCount 后回调
// TryLoadBait(RawMeat)，否则 Herb >= HerbBaitCount 时扣
// HerbBaitCount 后回调 TryLoadBait(Herb)，返回 false 把
// 饵料全额退回；两种饵都无时回调 TryDeploy 无饵下笼，
// 已下笼无饵再交互可回调 TryStow 收笼）。未绑定监听时
// Interact 返回 false 无动作（本类不直接碰背包，与织布机
// 同口径）。
DECLARE_DYNAMIC_MULTICAST_DELEGATE_TwoParams(FOnLDFishTrapInteractRequested, ALDFishTrap*, Trap, AActor*, Interactor);
// 投饵成功：BaitType 为投入的饵，BaitRemainingSeconds 为饵效时长
DECLARE_DYNAMIC_MULTICAST_DELEGATE_ThreeParams(FOnLDFishTrapBaitLoaded, ALDFishTrap*, Trap, AActor*, Interactor, ELDFishTrapBaitType, BaitType);
// 收鱼成功：TakenCount 为实际收走的生鱼条数
DECLARE_DYNAMIC_MULTICAST_DELEGATE_ThreeParams(FOnLDFishTrapFishTaken, ALDFishTrap*, Trap, AActor*, Interactor, int32, TakenCount);
// 一轮判定中鱼（进笼仓）：StoredFishCount 为中鱼后笼内条数，UI/音效提示听这个，不轮询
DECLARE_DYNAMIC_MULTICAST_DELEGATE_TwoParams(FOnLDFishTrapFishCaught, ALDFishTrap*, Trap, int32, StoredFishCount);
// 酸雨轮次渔获作废（一轮判定落在酸雨期间）：HUD 小字提示听这个，不轮询
DECLARE_DYNAMIC_MULTICAST_DELEGATE_OneParam(FOnLDFishTrapCatchVoided, ALDFishTrap*, Trap);
// 暂停状态翻转（true=破损或满仓暂停捕鱼）：HUD 小字/提示听这个，不轮询
DECLARE_DYNAMIC_MULTICAST_DELEGATE_TwoParams(FOnLDFishTrapPausedChanged, ALDFishTrap*, Trap, bool, bPaused);
// 笼状态整数变化（投饵/收鱼/中鱼/饵尽/下笼收笼）：UI 提示听这个，秒级进度不广播防刷屏
DECLARE_DYNAMIC_MULTICAST_DELEGATE_OneParam(FOnLDFishTrapStateChanged, ALDFishTrap*, Trap);

// ============================================================================
// 捕鱼笼（被动捕鱼设施，河湾水产链；末世生存对标《明日之后》
// 捕鱼笼/渔网被动产出玩法，只借玩法不抄素材）
// - 定位：与主动钓鱼点 ALDFishingSpot 明确区分——钓点是玩家
//   站桩抛竿等咬钩的秒级主动玩法；捕鱼笼是建造设施，下笼投饵
//   后玩家走开干别的，笼子按轮次被动判定渔获、攒在笼仓里
//   回来一次收走。渔获同为生鱼 RawFish（物品表已有，钓点
//   同款 Id），走同一条篝火烤鱼链，不新增物品。
// - 轮次口径：下笼后每 CatchIntervalSeconds（600 秒，约
//   1/2 个昼夜）一轮渔获判定，单轮最多中 1 条。概率分档：
//   生肉饵 0.75 / 草药饵 0.55 / 无饵 0.15，再乘集成方注入
//   的 CatchChanceMultiplier（季节/天气修正由集成方算好
//   注入，本类不自查全局季节/天气系统）。饵效时长：生肉饵
//   1800 秒（约 3 轮）、草药饵 1200 秒（约 2 轮），饵尽后
//   自动回无饵低概率继续判定（笼仍下着，不自动收笼）。
// - 笼仓上限 MaxStoredFish 6 条：满仓暂停判定且饵效不消耗
//   （不吞饵），收走任意条数后自动恢复；满仓时拒投新饵
//   （先收鱼再投饵，防饵效白耗）。
// - 破损暂停：耐久 <= BrokenHealthFraction（30%，同织布机/
//   鞣皮架破损线口径）时笼体破口、暂停判定且饵效不消耗
//   （进度保留、不吞饵不吞鱼），修理回破损线以上后自动
//   恢复（定时器每拍现查耐久，集成方修理后也可调
//   RefreshPauseState 立即对齐）。投饵/收鱼破损时照常。
// - 酸雨作废：集成方经 SetAcidRainActive 注入酸雨状态
//   （本类不自查天气系统）；酸雨期间到轮的判定渔获作废
//   （不中鱼、广播 OnCatchVoidedAcidRain），饵效照常消耗
//   ——酸雨是水质事件不是停工事件，与满仓/破损的暂停
//   口径明确区分。
// - 下笼/收笼：投饵自动下笼；无饵也可 TryDeploy 空笼下水
//   走低概率。收鱼收空且无饵时自动收笼停表；无饵下笼中
//   可 TryStow 主动收笼（有鱼/有饵时拒收，先收鱼/等饵尽，
//   防收笼吞物）。未下笼的空笼无饵零定时器零轮询。
// - 手机架构：不开 Tick。仅已下笼且未满仓时跑 5 秒一拍
//   （0.2Hz）定时器，首拍随机错峰；满仓停表（收鱼重启）、
//   空笼无饵未下笼停表。数值远距照常推进（同织布机口径），
//   距离裁剪只裁视觉刷新（鱼堆/饵料显隐，玩家远于
//   VisualCullDistance 不刷、靠近补刷、交互强刷）。无动态
//   光、无阴影拼装件；静默降级、不弹窗；默认均衡档新增
//   负载可忽略。
// - 建造接线（待主线集成）：继承 ALDBuildPiece，造价
//   BuildCosts() 木板 Plank x6 + 纤维 Fiber x4 + 废铁
//   Scrap x2（木板做笼框、纤维编笼绳、废铁做坠石扣/铰链，
//   与织布机同档加工设施）、耐久 160（竹木编笼，高于蜂箱
//   140、与鞣皮架同档）。主线在建造构件表加 FishTrap 行
//   引用上述静态表、PieceClass 显式指本类 C++ 路径；拆除
//   守卫查 CanDemolish（笼内有鱼或饵效未尽拒绝拆除，防拆
//   笼吞物）；ghost 实形布局走 GetPlaceholderPartLayouts
//   共用表。摆放朝向约定同钓点：本地 +X 朝水面，浮标在
//   +X 前方，关卡河湾预置时 yaw 朝河。
// - 占位视觉不是白膜：笼底走继承的 Mesh 组件（竹木底框+
//   竹黄染色，蓝图指定正式网格则不覆盖，也保证自建件
//   HasMesh 为真不被通用占位盒覆盖，同织布机口径）；编笼
//   竖条/横箍、漏斗口斜条、浮标、绳索、岸边木桩为引擎
//   基础形染色拼装常驻（灰黄低饱和末世色），笼内鱼堆随
//   笼仓显隐、饵料块随饵效显隐并按饵种变色。正式网格不
//   染色（拼装件恒染色，同织布机口径）。
// - 交互命名与主角对齐：主角 ALDPlayerCharacter::
//   Interact() 射线命中 HitBox（Visibility 通道）后调
//   本类 Interact，与织布机/钓点同签名同口径；战斗按钮
//   常驻、物品栏布局不受影响，反馈走 Toast Normal 不弹窗。
// ⚠️ 未编译验证（本机无 UE 环境），数值均为骨架值待真机手玩调。
// ============================================================================
UCLASS(Blueprintable)
class LASTDAWN_API ALDFishTrap : public ALDBuildPiece
{
	GENERATED_BODY()
public:
	ALDFishTrap();
	virtual void BeginPlay() override;
	virtual void EndPlay(const EEndPlayReason::Type EndPlayReason) override;

	// 建议建造造价（主线建造表行引用防漂移）：木板做笼框、
	// 纤维编笼绳、废铁做坠石扣/铰链；Id 均实查物品表存在
	//（Plank 木板 / Fiber 纤维 / Scrap 废铁）
	static TArray<FLDItemAmount> BuildCosts();
	// 建议耐久（与构造 MaxHealth 一致，主线建造表行用）
	static constexpr float SuggestedMaxHealth = 160.f;

	// 占位拼装布局表（笼底+编笼竖条+横箍+漏斗斜条+浮标+
	// 绳索+木桩，Cube 缩放口径）：本体构造期与建造 ghost
	// 实形预览共用同一张表，预览形状与实放空笼一致不漂移。
	// 不含鱼堆/饵料块（空笼无鱼无饵，预览与实放一致）。
	// 静态表只建一次，ghost 换构件时读表拼池内件、不新建 Actor。
	static const TArray<FLDPreviewPartLayout>& GetPlaceholderPartLayouts();

	// 拼装件（竖条/横箍/漏斗斜条/浮标/绳索/木桩，构造期按
	// 布局表定形、BeginPlay 挂 Cube 染色；笼底走继承的
	// Mesh 组件不在此数组）
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "FishTrap")
	TArray<UStaticMeshComponent*> AssemblyParts;
	// 笼内鱼堆（笼仓非空时显示）
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "FishTrap")
	UStaticMeshComponent* FishPileMesh = nullptr;
	// 饵料块（饵效未尽时显示，颜色按饵种变，见 RefreshVisual）
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "FishTrap")
	UStaticMeshComponent* BaitMesh = nullptr;
	// 交互/阻挡盒：Visibility 供 Interact 射线命中、Pawn 防穿笼
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "FishTrap")
	UBoxComponent* HitBox = nullptr;

	// 存档对号标记：关卡预置填唯一值（FishTrap_River_01）；
	// 留空则 BeginPlay 按落点坐标派生（自建件口径，见存档注释）
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "FishTrap")
	FName TrapId = NAME_None;
	// 交互距离（cm，与主角 InteractRange 350、织布机/钓点对齐）
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "FishTrap",
		meta = (ClampMin = "0.0"))
	float InteractRange = 350.f;
	// 视觉刷新裁剪距离（cm）：玩家远于此不刷鱼堆/饵料（判定照常）
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "FishTrap",
		meta = (ClampMin = "0.0"))
	float VisualCullDistance = 6000.f;

	// 笼仓上限（条）：满仓暂停判定且不吞饵（见类注释）
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "FishTrap|Catch",
		meta = (ClampMin = "1"))
	int32 MaxStoredFish = 6;
	// 每轮渔获判定间隔（秒）：默认 600 秒约 1/2 个昼夜
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "FishTrap|Catch",
		meta = (ClampMin = "1.0"))
	float CatchIntervalSeconds = 600.f;
	// 推进检查间隔（秒）：默认 5 秒 = 0.2Hz，手机低频口径
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "FishTrap|Catch",
		meta = (ClampMin = "1.0"))
	float CheckIntervalSeconds = 5.f;
	// 单轮中鱼概率（0~1）：生肉饵/草药饵/无饵三档，
	// 实际概率再乘注入倍率 CatchChanceMultiplier 并钳 0..1
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "FishTrap|Catch",
		meta = (ClampMin = "0.0", ClampMax = "1.0"))
	float MeatBaitCatchChance01 = 0.75f;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "FishTrap|Catch",
		meta = (ClampMin = "0.0", ClampMax = "1.0"))
	float HerbBaitCatchChance01 = 0.55f;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "FishTrap|Catch",
		meta = (ClampMin = "0.0", ClampMax = "1.0"))
	float NoBaitCatchChance01 = 0.15f;
	// 饵效时长（秒）：生肉饵约 3 轮、草药饵约 2 轮
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "FishTrap|Bait",
		meta = (ClampMin = "1.0"))
	float MeatBaitDurationSeconds = 1800.f;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "FishTrap|Bait",
		meta = (ClampMin = "1.0"))
	float HerbBaitDurationSeconds = 1200.f;
	// 投饵消耗（件/次）：生肉饵 RawMeat x1 或草药饵 Herb x2
	// 二选一，集成方扣包后回调 TryLoadBait（见委托注释）
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "FishTrap|Bait",
		meta = (ClampMin = "1"))
	int32 MeatBaitCount = 1;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "FishTrap|Bait",
		meta = (ClampMin = "1"))
	int32 HerbBaitCount = 2;
	// 破损阈值（耐久比例）：<= 本值暂停捕鱼、交互走修理
	// 分发（同织布机/鞣皮架/温室 0.3 破损线口径）
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "FishTrap",
		meta = (ClampMin = "0.0", ClampMax = "1.0"))
	float BrokenHealthFraction = 0.3f;
	// 渔获/饵料物品 Id（RawFish / RawMeat / Herb 物品表
	// 均已有，RawFish 与钓点同款）
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "FishTrap|Catch")
	FName FishItemId = TEXT("RawFish");
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "FishTrap|Bait")
	FName MeatBaitItemId = TEXT("RawMeat");
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "FishTrap|Bait")
	FName HerbBaitItemId = TEXT("Herb");

	UPROPERTY(BlueprintAssignable, Category = "FishTrap")
	FOnLDFishTrapInteractRequested OnTrapInteractRequested;
	UPROPERTY(BlueprintAssignable, Category = "FishTrap")
	FOnLDFishTrapBaitLoaded OnBaitLoaded;
	UPROPERTY(BlueprintAssignable, Category = "FishTrap")
	FOnLDFishTrapFishTaken OnFishTaken;
	UPROPERTY(BlueprintAssignable, Category = "FishTrap")
	FOnLDFishTrapFishCaught OnFishCaught;
	UPROPERTY(BlueprintAssignable, Category = "FishTrap")
	FOnLDFishTrapCatchVoided OnCatchVoidedAcidRain;
	UPROPERTY(BlueprintAssignable, Category = "FishTrap")
	FOnLDFishTrapPausedChanged OnPausedChanged;
	UPROPERTY(BlueprintAssignable, Category = "FishTrap")
	FOnLDFishTrapStateChanged OnTrapStateChanged;

	// 统一交互入口（主角 Interact 射线命中本笼时调用，与
	// 织布机同签名；Interactor 传空按玩家 Pawn 算距离）。
	// 距离内且有监听时广播 OnTrapInteractRequested 返回
	// true（集成方按修理/收鱼/投饵/下笼优先级分发，见委托
	// 注释）；超距/无监听返回 false 无动作，状态看
	// GetStatusText。
	UFUNCTION(BlueprintCallable, Category = "FishTrap|Interact")
	bool Interact(AActor* Interactor);
	// HUD 状态行（中文，与集成方分发优先级一致：破损修理 >
	// 收鱼 > 投饵/下笼 > 等待判定；酸雨作废在等待文案中
	// 标注）；文案暂为中文直写，未接本地化表
	UFUNCTION(BlueprintPure, Category = "FishTrap|Interact")
	FText GetStatusText() const;
	// HUD 交互提示（与 GetStatusText 同文案，方便主角按
	// 既有建造件 GetInteractPrompt 命名统一调用）
	UFUNCTION(BlueprintPure, Category = "FishTrap|Interact")
	FText GetInteractPrompt() const { return GetStatusText(); }

	// 投饵（二选一）：无饵且未满仓时挂上该饵饵效并自动下笼
	// 返回 true；已有饵/满仓/饵种为 None 返回 false 不改
	// 状态。本函数不扣背包，集成方先查背包（RawMeat >=
	// MeatBaitCount 或 Herb >= HerbBaitCount）、扣包后调用，
	// 调用失败把饵料全额退回背包（同织布机 TryLoadFiber
	// 口径）。破损可投（投上等修好，破损期饵效不消耗）。
	UFUNCTION(BlueprintCallable, Category = "FishTrap")
	bool TryLoadBait(ELDFishTrapBaitType BaitType, AActor* Interactor);
	// 无饵下笼：未下笼时下水走无饵低概率返回 true；已下笼
	// 返回 false。投饵已自动下笼，本接口供无饵玩法/集成方
	// 分发兜底（玩家两种饵都没有时）。
	UFUNCTION(BlueprintCallable, Category = "FishTrap")
	bool TryDeploy(AActor* Interactor);
	// 收笼停表：已下笼且笼内无鱼、无饵时收起返回 true；
	// 有鱼/有饵拒收（防收笼吞物，先收鱼/等饵尽），未下笼
	// 返回 false。收鱼收空且无饵时已自动收笼，本接口供
	// 无饵下笼中主动停表。
	UFUNCTION(BlueprintCallable, Category = "FishTrap")
	bool TryStow(AActor* Interactor);
	// 收鱼：实际收走 min(笼仓, MaxUnits) 条生鱼并从仓内
	// 扣除，返回收走条数（仓空/MaxUnits<=0 返回 0，满包
	// 时集成方传 CapacityFor 结果 0 即不吞货、剩余留笼）。
	// 本函数不入包，集成方拿到返回值后
	// AddItem(FishItemId, 返回值)；万一入包仍有剩余，
	// 把剩余经 AddStoredFish 退回笼仓。收空且无饵时自动
	// 收笼停表。成功收走标脏。
	UFUNCTION(BlueprintCallable, Category = "FishTrap")
	int32 TryTakeFish(int32 MaxUnits, AActor* Interactor);
	// 往笼仓加鱼（入包剩余退回/调试注货）：钳到笼仓上限，
	// 返回实际加入条数
	UFUNCTION(BlueprintCallable, Category = "FishTrap")
	int32 AddStoredFish(int32 Units);
	// 快进模拟若干真实秒（按检查间隔分步）：离线结算/调试/
	// 自动化验证用。bIgnoreBroken=false 时按当前破损状态
	// 暂停（与定时器口径一致）；true 时假定笼体完好推进。
	// 酸雨作废按当前注入开关结算，满仓暂停不吞饵同定时器。
	UFUNCTION(BlueprintCallable, Category = "FishTrap")
	void SimulateSeconds(float Seconds, bool bIgnoreBroken = false);
	// 立即重查暂停状态（破损/满仓现查）并刷视觉：集成方
	// 修理/造成耐久变化后调用可即时恢复/暂停，不必等下一
	// 拍；不调也行，定时器每拍现查。返回当前是否暂停。
	UFUNCTION(BlueprintCallable, Category = "FishTrap")
	bool RefreshPauseState();

	// 环境注入（集成方调用，本类不自查全局系统）：
	// 酸雨开关——酸雨期间到轮判定渔获作废（饵效照常消耗）；
	// 季节/天气倍率——乘到三档基础概率上（钳 0..3 防脏值，
	// 实际概率再钳 0..1）。两者均不入档，读档后重新注入。
	UFUNCTION(BlueprintCallable, Category = "FishTrap|Environment")
	void SetAcidRainActive(bool bActive);
	UFUNCTION(BlueprintPure, Category = "FishTrap|Environment")
	bool IsAcidRainActive() const { return bAcidRainActive; }
	UFUNCTION(BlueprintCallable, Category = "FishTrap|Environment")
	void SetCatchChanceMultiplier(float Multiplier);
	UFUNCTION(BlueprintPure, Category = "FishTrap|Environment")
	float GetCatchChanceMultiplier() const { return CatchChanceMultiplier; }
	// 当前饵档实际单轮中鱼概率（含注入倍率，酸雨不改概率、
	// 只作废渔获，故不在此体现）
	UFUNCTION(BlueprintPure, Category = "FishTrap|Environment")
	float GetEffectiveCatchChance01() const;

	UFUNCTION(BlueprintPure, Category = "FishTrap")
	int32 GetStoredFishCount() const { return StoredFishCount; }
	UFUNCTION(BlueprintPure, Category = "FishTrap")
	ELDFishTrapBaitType GetBaitType() const { return BaitType; }
	// 饵效剩余秒数（无饵返回 0）
	UFUNCTION(BlueprintPure, Category = "FishTrap")
	float GetBaitRemainingSeconds() const
	{
		return BaitType == ELDFishTrapBaitType::None
			? 0.f : FMath::Max(BaitRemainingSeconds, 0.f);
	}
	UFUNCTION(BlueprintPure, Category = "FishTrap")
	bool HasBait() const { return BaitType != ELDFishTrapBaitType::None; }
	UFUNCTION(BlueprintPure, Category = "FishTrap")
	bool IsDeployed() const { return bDeployed; }
	UFUNCTION(BlueprintPure, Category = "FishTrap")
	bool IsFull() const { return StoredFishCount >= FMath::Max(MaxStoredFish, 1); }
	// 本轮判定进度 0..1（未下笼返回 0）
	UFUNCTION(BlueprintPure, Category = "FishTrap")
	float GetCatchProgress01() const;
	// 距下一轮判定秒数（未下笼返回 -1；暂停期间为冻结值）
	UFUNCTION(BlueprintPure, Category = "FishTrap")
	float GetSecondsUntilNextCatch() const;
	// 笼体是否破损（耐久 <= 破损线；现查耐久，修理后即恢复）
	UFUNCTION(BlueprintPure, Category = "FishTrap")
	bool IsBroken() const;
	// 是否暂停捕鱼（破损或满仓；酸雨不暂停、只作废渔获）
	UFUNCTION(BlueprintPure, Category = "FishTrap")
	bool IsPaused() const { return IsBroken() || IsFull(); }
	// 拆除守卫：笼内无鱼且无饵才可拆（建造组件
	// CanDemolishPiece 查，非空拒绝拆除防吞鱼吞饵）
	UFUNCTION(BlueprintPure, Category = "FishTrap")
	bool CanDemolish() const
	{
		return StoredFishCount <= 0 && !HasBait();
	}
	// 拆除被拒原因（建造组件 CanDemolishPiece 转文案，
	// 同织布机 GetDemolishBlockReason 口径；可拆时为空）
	FString GetDemolishBlockReason() const
	{
		if (StoredFishCount > 0)
		{
			return FString::Printf(
				TEXT("捕鱼笼里还有生鱼 x%d，先收走再拆"),
				StoredFishCount);
		}
		if (HasBait())
		{
			return FString::Printf(
				TEXT("捕鱼笼饵效未尽（剩约 %d 秒），等饵尽再拆"),
				FMath::CeilToInt(GetBaitRemainingSeconds()));
		}
		return FString();
	}

	// 存档导出/导入（结构与接入说明见 FLDFishTrapSaveData
	// 注释）。ImportState 不广播投饵/收鱼/状态事件，只恢复
	// 饵料/进度/笼仓/下笼状态/耐久+重启定时器+刷视觉；
	// TrapId 以本机配置/派生为准不被存档覆盖，Location/
	// Rotation 不传送（只校验落点偏差、超一格记日志，落点
	// 以建造重生/关卡为准）。须在 BeginPlay 之后调用（占位
	// 视觉在 BeginPlay 落地）。
	FLDFishTrapSaveData ExportState() const;
	void ImportState(const FLDFishTrapSaveData& Data);

private:
	// 某饵档基础单轮概率（未乘注入倍率）
	float BaseCatchChance01(ELDFishTrapBaitType Type) const;
	// 某饵档饵效时长（None 返回 0）
	float BaitDurationSeconds(ELDFishTrapBaitType Type) const;
	// 刷新暂停缓存（破损/满仓现查），状态翻转时按 bBroadcast
	// 广播 OnPausedChanged。返回当前是否暂停
	bool RefreshPausedCache(bool bBroadcast);

	// 捕鱼定时器一拍：刷新暂停状态、推进 StepCatch 并按
	// 距离裁剪刷视觉；满仓/收笼后停表（零轮询）
	void CatchCheck();
	// 推进 DeltaSeconds（定时器与 SimulateSeconds 共用，
	// 保证两条路径口径一致）：bPaused 时不减饵效、不推进
	// 轮次进度（满仓/破损不吞饵）；到轮判定中鱼广播不标脏
	//（见存档注释），酸雨轮次渔获作废
	void StepCatch(float DeltaSeconds, bool bPaused);
	// 按下笼/满仓状态启停 5 秒定时器（未下笼空笼无饵、满仓
	// 零轮询；破损暂停期间保持跑表查修理恢复）
	void RefreshTimer();
	// 占位拼装落地：未指定正式网格的组件挂引擎 Cube 并染色
	//（BeginPlay 一次；笼底 Mesh 正式网格不动）
	void EnsurePlaceholderVisuals();
	// 按笼仓/饵料/破损状态刷鱼堆显隐、饵料块显隐颜色
	//（交互/存取/近距定时器调用）
	void RefreshVisual();
	// 占位色写入（动态材质实例 Color/BaseColor/Tint 同名
	// 参数，与织布机占位色同口径；无 MID 时静默）
	void ApplyPlaceholderTint(UMaterialInstanceDynamic*& Mid,
		UStaticMeshComponent* MeshComp, const FLinearColor& Color);

	int32 StoredFishCount = 0;
	ELDFishTrapBaitType BaitType = ELDFishTrapBaitType::None;
	float BaitRemainingSeconds = 0.f;
	// 本轮判定已推进秒数（0..CatchIntervalSeconds）
	float CatchProgressSeconds = 0.f;
	bool bDeployed = false;
	// 集成方注入的环境状态（不入档，见 SetAcidRainActive）
	bool bAcidRainActive = false;
	float CatchChanceMultiplier = 1.f;
	// 暂停状态缓存（= 破损或满仓），翻转判定用
	bool bPausedCached = false;
	// 占位动态材质（仅占位件创建；UPROPERTY 防 GC）。拼装件
	// 数组与布局表同序对应（笼底 Mesh 单独一份）
	UPROPERTY(Transient)
	UMaterialInstanceDynamic* BaseTintMaterial = nullptr;
	UPROPERTY(Transient)
	UMaterialInstanceDynamic* FishPileTintMaterial = nullptr;
	UPROPERTY(Transient)
	UMaterialInstanceDynamic* BaitTintMaterial = nullptr;
	UPROPERTY(Transient)
	TArray<UMaterialInstanceDynamic*> AssemblyTintMaterials;

	FTimerHandle CatchTimer;
};

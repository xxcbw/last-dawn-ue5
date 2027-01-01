#pragma once
#include "CoreMinimal.h"
#include "LDBuildPiece.h" // FLDPreviewPartLayout（占位拼装/ghost 共用布局表）
#include "Systems/LDItemTypes.h" // FLDItemAmount（建造造价）
#include "TimerManager.h"
#include "LDKiln.generated.h"

class UBoxComponent;
class UPointLightComponent;
class UStaticMeshComponent;
class UMaterialInstanceDynamic;
class ALDWeatherSystem;
class ALDKiln;

// 窑批状态（单批制，见类注释）：Idle 空窑可开窑；
// Smoldering 一批闷烧中（不可加柴续批、不可中途取料）
UENUM(BlueprintType)
enum class ELDKilnBatchState : uint8
{
	Idle       UMETA(DisplayName = "空窑"),
	Smoldering UMETA(DisplayName = "闷烧中")
};

// 土窑存档（纯数据，无 UObject 引用，与鞣皮架
// FLDTanningRackSave / 烛台 FLDCandleStandSave 同口径）。
// ⚠️ 尚未接入存档：主线集成时在 FLDWorldSaveData 加
// TArray<FLDKilnSave> 并升版（预计 v41，以主线当期版本
// 为准），ULDSaveSubsystem 收集侧全图按 KilnId 去重
// ExportSave、恢复侧仅当存档版本含本数组且非空才按
// KilnId 对号 ApplySave（旧档整段跳过、窑保持关卡初始
// 空窑，不拿默认值覆盖活状态），恢复在建造组件
// ImportFromSave 之后（自建窑按建造记录同坐标重生、派生
// 同一 KilnId）。空窑同样入档防预置窑初始内容读档刷回。
// Location/Rotation/Health 与建造记录重叠仍登记：关卡
// 预置窑无建造记录靠它恢复耐久（ApplySave 不传送、只钳
// Health，同鞣皮架口径）；自建窑同刻导出一致。
// KilnId 唯一标记：关卡预置填 Kiln_Camp_01；玩家自建件
// BeginPlay 按落点派生 Kiln_Built_<X>_<Y>（同鞣皮架口径，
// 同落点叠放撞 Id 只捕获第一座）。
// BatchState/BatchRemainingSeconds：闷烧剩余秒数本身入档，
// 离线闷烧不结算、读档后从原值继续（同鞣皮架/蜂箱口径）。
// 闷烧进度推进不标脏（5 秒一拍，标脏会让自动存周期写盘，
// 同鞣皮架口径），靠下一次存档捕获当刻值；开窑/取炭动了
// 背包、由各自路径标脏。
USTRUCT(BlueprintType)
struct LASTDAWN_API FLDKilnSave
{
	GENERATED_BODY()
	UPROPERTY() FName KilnId = NAME_None;
	UPROPERTY() FVector Location = FVector::ZeroVector;
	UPROPERTY() FRotator Rotation = FRotator::ZeroRotator;
	// -1 = 未记录（ApplySave 不覆盖当前耐久）
	UPROPERTY() float Health = -1.f;
	UPROPERTY() ELDKilnBatchState BatchState = ELDKilnBatchState::Idle;
	// 本批闷烧剩余秒数（Idle 时恒 0）
	UPROPERTY() float BatchRemainingSeconds = 0.f;
	// 成品仓木炭待取件数
	UPROPERTY() int32 ReadyCharcoalCount = 0;
};

// 交互请求：玩家在距离内交互时广播，集成方（主角交互
// 分发）按状态分发单一交互键，建议优先级：破损走修理
// （建造组件 RepairPiece/RepairActorPiece，查 IsBroken）
// > 有待取木炭先取货（查背包 CapacityFor(CharcoalItemId)
// 再回调 TakeCharcoal，满包传 0 件、剩余留窑不吞）> 空窑
// 开窑（背包 Wood >= WoodPerBatch 时 RemoveItem 原子扣除
// 后回调 StartBatch，StartBatch 返回 false 时把扣除的
// 木材退回背包；开窑前也可先查 CanStartBatch 拿中文
// 原因 Toast）。闷烧中无可做动作，集成方 Toast 剩余
// 时间（GetBatchRemainingSeconds）。未绑定监听时 Interact
// 返回 false 无动作（本类不直接碰背包，与鞣皮架同口径）。
DECLARE_DYNAMIC_MULTICAST_DELEGATE_TwoParams(FOnLDKilnInteractRequested, ALDKiln*, Kiln, AActor*, Interactor);
// 开窑成功：WoodSpent 为本批投入木材数（= WoodPerBatch）
DECLARE_DYNAMIC_MULTICAST_DELEGATE_ThreeParams(FOnLDKilnBatchStarted, ALDKiln*, Kiln, AActor*, Interactor, int32, WoodSpent);
// 一批闷烧完成：CharcoalProduced 为入成品仓木炭数，
// ReadyCharcoalCount 为入仓后待取总数。UI/音效提示听这个，
// 不轮询
DECLARE_DYNAMIC_MULTICAST_DELEGATE_ThreeParams(FOnLDKilnBatchFinished, ALDKiln*, Kiln, int32, CharcoalProduced, int32, ReadyCharcoalCount);
// 取货成功：TakenCount 为实际取走的木炭数
DECLARE_DYNAMIC_MULTICAST_DELEGATE_ThreeParams(FOnLDKilnCharcoalTaken, ALDKiln*, Kiln, AActor*, Interactor, int32, TakenCount);
// 暂停状态翻转（true=雨天/酸雨或破损暂停闷烧）：HUD 小字/
// 提示听这个，不轮询
DECLARE_DYNAMIC_MULTICAST_DELEGATE_TwoParams(FOnLDKilnPausedChanged, ALDKiln*, Kiln, bool, bPaused);
// 窑状态整数变化（开窑/一批完成/取货）：UI 提示听这个，
// 闷烧小数进度不广播防刷屏（主线 BindKilnDelegates 用）
DECLARE_DYNAMIC_MULTICAST_DELEGATE_OneParam(FOnLDKilnStateChanged, ALDKiln*, Kiln);

// ============================================================================
// 土窑烧炭（营地设施，燃料加工链；末世生存对标《明日之后》
// 木炭加工玩法，只借玩法不抄素材）
// - 定位：木材 Wood 直接添篝火 1 件续 120 秒（篝火现行
//   口径，LDCampfire::Interact）；土窑把木材闷烧成木炭
//   Charcoal（新物品，由主线在物品表登记，本类只引用 Id
//   字符串 FName("Charcoal")），木炭是高效燃料（建议
//   1 件续篝火 240 秒 = 木材两倍，见 Docs/Kiln.md）兼净水
//   滤料（活性炭滤芯建议同见 Docs）。代价是等待、怕雨、
//   占营地一块地与夜间窑火招眼，不是随身秒搓。
// - 单批制（明确二选一）：一窑同时只闷一批，闷烧中不可
//   加柴续批、不可中途取料/退料；一批 WoodPerBatch 6 木材
//   -> CharcoalPerBatch 4 木炭，闷烧 SmolderSeconds 600 秒
//   （一天 20 分钟口径约半个昼夜：傍晚开窑、后半夜收炭；
//   与烛台单块 600 秒、鞣皮架单张 900 秒同一量级）。成品仓
//   上限 ReadyCapacity 12 件（= 三批产出）；仓内余量不足
//   再装一批时不许开窑（CanStartBatch 拒绝并给中文原因），
//   先取炭腾仓——不溢出、不吞料。取炭不必等下一批，闷烧中
//   也可取走仓内已有木炭。
// - 天气暂停：普通雨（ALDWeatherSystem::CurrentWeather
//   == Rain）或酸雨进行中（主角 ULDAcidRainComponent::
//   IsAcidRaining，酸雨未必伴随普通雨故两处都查）暂停闷烧
//   （窑口进水、闷烧怕浇，与鞣皮架同口径暂停而非变慢），
//   进度保留、不吞料、雨停自动继续；开窑/取炭雨天照常。
//   关卡无天气系统时按无雨处理照常闷烧（不因缺天气单例把
//   设施锁死，同鞣皮架口径）。沙尘暴/雾不暂停。
// - 破损：耐久 <= BrokenHealthFraction（30%，同鞣皮架/
//   烛台破损线口径）时窑体破损——不能开窑（CanStartBatch/
//   StartBatch 拒绝）、闷烧中破损则暂停闷烧（进度保留、
//   不吞料），修理回破损线以上后自动恢复（定时器每拍现查
//   耐久，集成方修理后也可调 RefreshPauseState 立即对齐）。
//   修理本身走建造组件 RepairPiece/RepairActorPiece（与
//   同类设施一致，本类不另设 Repair 入口防双通道扣料）。
//   取炭破损时照常（先把成品取走不受窑体状态挡）。
// - 窑火表现与夜间吸引：闷烧中窑口余烬件 emissive 橙光 +
//   单个 PointLightComponent 暖光（衰减半径 LightRadius
//   600cm、CastShadows 恒 false 全档不开阴影，小光源阴影
//   预算留给建筑/角色，同烛台口径）+ 三块灰烟占位件升腾
//   示意（静态拼装、无粒子、无闪烁定时器）；雨天暂停时
//   余烬转暗红。玩家远于 VisualCullDistance 时光源+烟件
//   隐藏（闷烧照常，靠近补显，同篝火特效裁剪口径）。
//   夜间光源吸引：ULDLightAttractionComponent 目前扫篝火/
//   烛台（烛台走 GetLightAttractionBonusAt 自报加成），无
//   通用光源注册接口，本类不改那个文件；本类提供同名查询
//   GetLightAttractionBonusAt(位置)：闷烧中按距离衰减返回
//   0..AttractionBonus（0.15，介于烛台 0.10 与篝火 0.30
//   之间——窑火比烛光扎眼、比篝火收敛），未闷烧恒 0。
//   主线集成时在该组件照烛台同法加一列土窑扫描并取 max
//   不叠加，最小接法见 Docs/Kiln.md。雨天暂停期间窑火
//   未熄，加成照常（暂停只停进度不停火光，口径写死防漂移）。
// - 手机架构：不开 Tick。仅闷烧中跑 5 秒一拍（0.2Hz）
//   定时器，首拍随机错峰；空窑停表零轮询（只有成品待取
//   也停表）。数值远距照常推进（同鞣皮架口径），距离裁剪
//   只裁光源/烟件显隐。静默降级、不弹窗；默认均衡档新增
//   负载为一盏无阴影点光源（闷烧时）。
// - 建造接线（待主线集成）：继承 ALDBuildPiece，造价
//   BuildCosts() 石头 Stone x12 + 木材 Wood x4（石砌窑体
//   + 木窑门/支架；高于鞣皮架，加工设施定位）、耐久
//   SuggestedMaxHealth 300（石砌件，与建造件默认耐久同档、
//   远高于木架设施）。主线在建造构件表加 Kiln 行引用上述
//   静态表、PieceClass 显式指本类 C++ 路径；拆除守卫查
//   CanDemolish（闷烧中或成品仓非空拒绝拆除，防拆窑吞料
//   吞货，原因走 GetDemolishBlockReason）；ghost 实形布局
//   走 GetPlaceholderPartLayouts 共用表。
// - 占位视觉不是白膜：石基座走继承的 Mesh 组件（石板+
//   灰褐染色，蓝图指定正式网格则不覆盖，也保证自建件
//   HasMesh 为真不被通用占位盒覆盖，同鞣皮架口径）；窑体
//   三层收分石圈、烟囱、窑口门楣为引擎基础形染色拼装常驻
//   （灰黄低饱和末世色），窑口黑洞面、余烬、烟件、成品
//   木炭堆随状态显隐。正式网格不染色（拼装件恒染色，
//   同鞣皮架口径）。
// - 交互命名与主角对齐：主角 ALDPlayerCharacter::Interact()
//   射线命中 HitBox（Visibility 通道）后调本类 Interact，
//   与鞣皮架/烛台同签名同口径；战斗按钮常驻、物品栏布局
//   不受影响，反馈走 Toast Normal 不弹窗。
// ⚠️ 未编译验证（本机无 UE 环境），数值均为骨架值待真机手玩调。
// ============================================================================
UCLASS(Blueprintable)
class LASTDAWN_API ALDKiln : public ALDBuildPiece
{
	GENERATED_BODY()
public:
	ALDKiln();
	virtual void BeginPlay() override;
	virtual void EndPlay(const EEndPlayReason::Type EndPlayReason) override;

	// 建议建造造价（主线建造表行引用防漂移）：石头砌窑体、
	// 木材做窑门支架；Id 均实查物品表存在（Stone/Wood）
	static TArray<FLDItemAmount> BuildCosts();
	// 建议耐久（与构造 MaxHealth 一致，主线建造表行用）
	static constexpr float SuggestedMaxHealth = 300.f;

	// 占位拼装布局表（石基座+三层窑体+烟囱+窑口门楣，Cube
	// 缩放口径）：本体构造期与建造 ghost 实形预览共用同一
	// 张表，预览形状与实放空窑一致不漂移。不含窑口黑洞面/
	// 余烬/烟件/木炭堆（空窑无火无炭，预览与实放一致）。
	// 静态表只建一次，ghost 换构件时读表拼池内件、不新建
	// Actor。
	static const TArray<FLDPreviewPartLayout>& GetPlaceholderPartLayouts();

	// 拼装件（三层窑体/烟囱/门楣，构造期按布局表定形、
	// BeginPlay 挂 Cube 染色；基座走继承的 Mesh 不在此数组）
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Kiln")
	TArray<UStaticMeshComponent*> AssemblyParts;
	// 窑口黑洞面（正面深色内凹面，常驻显示窑口；不在 ghost
	// 布局表内，预览窑口靠门楣示意）
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Kiln")
	UStaticMeshComponent* MouthMesh = nullptr;
	// 窑口余烬（emissive 橙占位，闷烧中显示、雨天暂停转暗红）
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Kiln")
	UStaticMeshComponent* EmberMesh = nullptr;
	// 烟件三块（灰色升腾示意，闷烧中+玩家近距才显）
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Kiln")
	TArray<UStaticMeshComponent*> SmokeMeshes;
	// 成品木炭堆（窑口旁黑色炭块堆，成品仓非空时显示）
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Kiln")
	UStaticMeshComponent* CharcoalPileMesh = nullptr;
	// 窑火暖色点光源（无阴影，闷烧中+玩家近距才显，见类注释）
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Kiln")
	UPointLightComponent* KilnLight = nullptr;
	// 交互/阻挡盒：Visibility 供 Interact 射线命中、Pawn 防穿窑
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Kiln")
	UBoxComponent* HitBox = nullptr;

	// 存档对号标记：关卡预置填唯一值（Kiln_Camp_01）；留空则
	// BeginPlay 按落点坐标派生（自建件口径，见存档注释）
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Kiln")
	FName KilnId = NAME_None;
	// 交互距离（cm，与主角 InteractRange 350、鞣皮架对齐）
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Kiln",
		meta = (ClampMin = "0.0"))
	float InteractRange = 350.f;
	// 光源/烟件裁剪距离（cm）：玩家远于此隐藏光源+烟件
	// （闷烧照常，靠近补显；同篝火特效裁剪口径）
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Kiln",
		meta = (ClampMin = "0.0"))
	float VisualCullDistance = 6000.f;
	// 破损阈值（耐久比例）：<= 本值不能开窑、闷烧暂停
	// （同鞣皮架/烛台 0.3 破损线口径）
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Kiln",
		meta = (ClampMin = "0.0", ClampMax = "1.0"))
	float BrokenHealthFraction = 0.3f;

	// 投料/产出物品 Id（Wood 物品表已有；Charcoal 为新物品，
	// 由主线在物品表登记，本类只引用 Id 字符串）
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Kiln|Recipe")
	FName WoodItemId = TEXT("Wood");
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Kiln|Recipe")
	FName CharcoalItemId = TEXT("Charcoal");
	// 每批投入木材数（单批制固定投料，见类注释）
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Kiln|Recipe",
		meta = (ClampMin = "1"))
	int32 WoodPerBatch = 6;
	// 每批产出木炭数
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Kiln|Recipe",
		meta = (ClampMin = "1"))
	int32 CharcoalPerBatch = 4;
	// 每批闷烧秒数（600 秒约半个昼夜，见类注释）
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Kiln|Recipe",
		meta = (ClampMin = "1.0"))
	float SmolderSeconds = 600.f;
	// 成品仓容量（件）：仓内余量不足装下一批时不许开窑
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Kiln|Recipe",
		meta = (ClampMin = "1"))
	int32 ReadyCapacity = 12;
	// 闷烧检查间隔（秒）：默认 5 秒 = 0.2Hz，手机低频口径
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Kiln|Recipe",
		meta = (ClampMin = "1.0"))
	float CheckIntervalSeconds = 5.f;

	// 点光源强度（骨架值：篝火 1500/半径 1600、烛台 320/450，
	// 窑火闷烧收敛压在两者之间；真机夜景手玩后调）
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Kiln|Light",
		meta = (ClampMin = "0.0"))
	float LightIntensity = 520.f;
	// 点光源衰减半径（cm）：约 6m，只照亮窑周一圈
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Kiln|Light",
		meta = (ClampMin = "0.0"))
	float LightRadius = 600.f;
	// 夜间光源吸引加成上限（闷烧中+满额距离内，感知倍率
	// = 1 + 此值 x 距离衰减；0.15 介于烛台/篝火之间，见类注释）
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Kiln|Light",
		meta = (ClampMin = "0.0", ClampMax = "1.0"))
	float AttractionBonus = 0.15f;
	// 吸引满额半径（cm）：此内加成满额（贴着窑口才最显眼）
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Kiln|Light",
		meta = (ClampMin = "0.0"))
	float AttractionFullRadius = 200.f;
	// 吸引衰减外半径（cm）：此外加成为 0（略大于光照半径，
	// 暗夜里窑火可见范围比照亮范围大一圈；须大于
	// FullRadius，填反时钳到满额半径+1 防除零）
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Kiln|Light",
		meta = (ClampMin = "0.0"))
	float AttractionOuterRadius = 700.f;

	UPROPERTY(BlueprintAssignable, Category = "Kiln")
	FOnLDKilnInteractRequested OnKilnInteractRequested;
	UPROPERTY(BlueprintAssignable, Category = "Kiln")
	FOnLDKilnBatchStarted OnBatchStarted;
	UPROPERTY(BlueprintAssignable, Category = "Kiln")
	FOnLDKilnBatchFinished OnBatchFinished;
	UPROPERTY(BlueprintAssignable, Category = "Kiln")
	FOnLDKilnCharcoalTaken OnCharcoalTaken;
	UPROPERTY(BlueprintAssignable, Category = "Kiln")
	FOnLDKilnPausedChanged OnPausedChanged;
	UPROPERTY(BlueprintAssignable, Category = "Kiln")
	FOnLDKilnStateChanged OnKilnStateChanged;

	// 统一交互入口（主角 Interact 射线命中本窑时调用，与
	// 鞣皮架/烛台同签名；Interactor 传空按玩家 Pawn 算距离）。
	// 距离内且有监听时广播 OnKilnInteractRequested 返回
	// true（集成方按修理/取货/开窑优先级分发，见委托注释）；
	// 超距/无监听返回 false 无动作，状态看 GetStatusText。
	UFUNCTION(BlueprintCallable, Category = "Kiln|Interact")
	bool Interact(AActor* Interactor);
	// HUD 状态行（中文，与集成方分发优先级一致：破损修理 >
	// 取炭 > 闷烧中（含雨天暂停）> 开窑）；文案暂为中文直写，
	// 未接本地化表
	UFUNCTION(BlueprintPure, Category = "Kiln|Interact")
	FText GetStatusText() const;
	// HUD 交互提示（与 GetStatusText 同文案，方便主角按
	// 既有建造件 GetInteractPrompt 命名统一调用）
	UFUNCTION(BlueprintPure, Category = "Kiln|Interact")
	FText GetInteractPrompt() const { return GetStatusText(); }

	// 开窑预检：空窑、未破损、成品仓装得下下一批才为 true；
	// OutReason 恒填中文原因（可开窑时为空串）供 Toast 直用。
	// 不查背包木材数（集成方查 CountItem(WoodItemId)）。
	UFUNCTION(BlueprintCallable, Category = "Kiln")
	bool CanStartBatch(FString& OutReason) const;
	// 开窑：投入一批（WoodPerBatch 木材）开始闷烧，返回是否
	// 成功。本函数不扣背包，集成方先查木材数、RemoveItem
	// 原子扣除后调用，返回 false 时把扣除的木材退回背包
	// （预检过 CanStartBatch 后正常不会失败，防竞态兜底）。
	// 雨天可开窑（开后暂停等雨停）。成功开窑标脏合并自动存。
	UFUNCTION(BlueprintCallable, Category = "Kiln")
	bool StartBatch(AActor* Interactor = nullptr);
	// 取货：实际取走 min(成品仓, Count) 件木炭并从仓内扣除，
	// 返回实际取出数（仓空/Count<=0 返回 0，满包时集成方传
	// CapacityFor(CharcoalItemId) 结果 0 即不吞货、剩余留窑）。
	// 本函数不入包，集成方拿到返回值后 AddItem(CharcoalItemId,
	// 返回值)；万一入包仍有剩余，把剩余经 AddReadyCharcoal
	// 退回成品仓。闷烧中/破损时也可取。成功取走标脏。
	UFUNCTION(BlueprintCallable, Category = "Kiln")
	int32 TakeCharcoal(int32 Count, AActor* Interactor = nullptr);
	// 往成品仓加货（入包剩余退回/调试注货）：钳到成品仓
	// 容量，返回实际加入件数
	UFUNCTION(BlueprintCallable, Category = "Kiln")
	int32 AddReadyCharcoal(int32 Units);
	// 快进模拟若干真实秒（按检查间隔分步）：离线结算/调试/
	// 自动化验证用。bIgnorePauses=false 时按当前雨天/破损
	// 状态暂停（与定时器口径一致）；true 时假定晴天完好推进。
	UFUNCTION(BlueprintCallable, Category = "Kiln")
	void SimulateSeconds(float Seconds, bool bIgnorePauses = false);
	// 立即重查暂停状态（天气+破损）并刷视觉：集成方修理/
	// 造成耐久变化后调用可即时恢复/暂停，不必等下一拍；
	// 不调也行，定时器每拍现查。返回当前是否暂停。
	UFUNCTION(BlueprintCallable, Category = "Kiln")
	bool RefreshPauseState();

	UFUNCTION(BlueprintPure, Category = "Kiln")
	ELDKilnBatchState GetBatchState() const { return BatchState; }
	UFUNCTION(BlueprintPure, Category = "Kiln")
	bool IsSmoldering() const
	{
		return BatchState == ELDKilnBatchState::Smoldering;
	}
	// 本批闷烧剩余秒数（空窑恒 0）
	UFUNCTION(BlueprintPure, Category = "Kiln")
	float GetBatchRemainingSeconds() const
	{
		return IsSmoldering() ? FMath::Max(BatchRemainingSeconds, 0.f) : 0.f;
	}
	// 本批闷烧进度 0..1（空窑返回 0）
	UFUNCTION(BlueprintPure, Category = "Kiln")
	float GetBatchProgress01() const;
	// 成品仓木炭待取件数
	UFUNCTION(BlueprintPure, Category = "Kiln")
	int32 GetReadyCharcoalCount() const { return ReadyCharcoalCount; }
	// 成品仓还能再装几件（集成方开窑前判定/提示用）
	UFUNCTION(BlueprintPure, Category = "Kiln")
	int32 GetFreeReadyCapacity() const
	{
		return FMath::Max(FMath::Max(ReadyCapacity, 1) - ReadyCharcoalCount, 0);
	}
	// 窑体是否破损（耐久 <= 破损线；现查耐久，修理后即恢复）
	UFUNCTION(BlueprintPure, Category = "Kiln")
	bool IsBroken() const;
	// 是否正被雨天/酸雨暂停（缓存值，定时器/交互/开窑时刷新）
	UFUNCTION(BlueprintPure, Category = "Kiln")
	bool IsWeatherPaused() const { return bWeatherPaused; }
	// 是否暂停闷烧（雨天/酸雨或破损任一成立）
	UFUNCTION(BlueprintPure, Category = "Kiln")
	bool IsPaused() const { return bWeatherPaused || IsBroken(); }
	// 夜间光源吸引加成（供 ULDLightAttractionComponent 集成
	// 时调用，见类注释）：未闷烧恒 0；闷烧中按 Location 与
	// 本窑的水平距离在 AttractionFullRadius..
	// AttractionOuterRadius 间线性衰减，返回 AttractionBonus
	// x 衰减系数（满额 0.15）。昼夜系数/与手电篝火烛台的
	// 叠加封顶归光源吸引组件，本函数只报本窑这一座的原始
	// 加成；多座土窑集成方取 max 不叠加。
	UFUNCTION(BlueprintPure, Category = "Kiln|Light")
	float GetLightAttractionBonusAt(const FVector& Location) const;
	// 拆除守卫：空窑且成品仓空才可拆（建造组件
	// CanDemolishPiece 查，闷烧中/有待取炭拒绝拆除防吞料吞货）
	UFUNCTION(BlueprintPure, Category = "Kiln")
	bool CanDemolish() const
	{
		return !IsSmoldering() && ReadyCharcoalCount <= 0;
	}
	// 拆除被拒中文原因（可拆时为空串，集成方 Toast 直用）
	UFUNCTION(BlueprintPure, Category = "Kiln")
	FString GetDemolishBlockReason() const;

	// 存档导出/导入（结构与未接入说明见 FLDKilnSave 注释，
	// 预计 v41 升版）。ApplySave 不广播开窑/取货/状态事件，
	// 只恢复批状态/成品/耐久+重启定时器+刷视觉；KilnId 以
	// 本窑配置/派生为准不被存档覆盖，Location/Rotation 不
	// 传送（落点以建造重生/关卡为准）。须在 BeginPlay 之后
	// 调用（占位视觉在 BeginPlay 落地）。
	FLDKilnSave ExportSave() const;
	void ApplySave(const FLDKilnSave& Data);

private:
	// 现查雨天/酸雨暂停（查天气系统 + 主角酸雨组件），
	// 不改缓存不广播
	bool QueryWeatherPaused();
	// 刷新暂停缓存（雨天缓存 + 破损现查），合并暂停状态
	// 翻转时按 bBroadcast 广播 OnPausedChanged。返回当前
	// 是否暂停
	bool RefreshPausedCache(bool bBroadcast);
	// 解析关卡天气系统（弱引用缓存，同鞣皮架口径；找不到
	// 返回 nullptr 按无雨处理，见类注释）
	ALDWeatherSystem* ResolveWeather();

	// 闷烧定时器一拍：刷新暂停状态、推进 StepSmolder 并按
	// 距离裁剪刷视觉；一批完成即停表（零轮询）
	void SmolderCheck();
	// 推进 DeltaSeconds 的闷烧（定时器与 SimulateSeconds
	// 共用，保证两条路径口径一致）：bPaused 时不减剩余秒数；
	// 一批完成入成品仓并广播、不标脏（见存档注释）
	void StepSmolder(float DeltaSeconds, bool bPaused);
	// 按闷烧状态启停 5 秒定时器（空窑零轮询；暂停期间保持
	// 跑表查雨停/修理恢复）
	void RefreshTimer();
	// 占位拼装落地：未指定正式网格的组件挂引擎基础形并染色
	//（BeginPlay 一次；基座 Mesh 正式网格不动）
	void EnsurePlaceholderVisuals();
	// 按批状态/成品仓/暂停/玩家距离刷余烬/烟件/木炭堆显隐与
	// 光源（交互/存取/近距定时器调用）
	void RefreshVisual();
	// 占位色写入（动态材质实例 Color/BaseColor/Tint 同名
	// 参数，与鞣皮架占位色同口径；余烬另写 EmissiveColor/
	// EmissiveIntensity，母材质无同名参数则无-op）
	void ApplyPlaceholderTint(UMaterialInstanceDynamic*& Mid,
		UStaticMeshComponent* MeshComp, const FLinearColor& Color,
		bool bEmissive = false);

	ELDKilnBatchState BatchState = ELDKilnBatchState::Idle;
	float BatchRemainingSeconds = 0.f;
	int32 ReadyCharcoalCount = 0;
	bool bWeatherPaused = false;
	// 合并暂停状态缓存（雨天或破损），翻转判定用
	bool bPausedCached = false;
	// 天气系统弱引用缓存（关卡单例，只在失效时全图找一次）
	TWeakObjectPtr<ALDWeatherSystem> Weather;
	// 占位动态材质（仅占位件创建；UPROPERTY 防 GC）。拼装件
	// 数组与布局表同序对应（基座 Mesh/窑口/余烬/烟件/炭堆
	// 各一份）
	UPROPERTY(Transient)
	UMaterialInstanceDynamic* BaseTintMaterial = nullptr;
	UPROPERTY(Transient)
	TArray<UMaterialInstanceDynamic*> AssemblyTintMaterials;
	UPROPERTY(Transient)
	UMaterialInstanceDynamic* MouthTintMaterial = nullptr;
	UPROPERTY(Transient)
	UMaterialInstanceDynamic* EmberTintMaterial = nullptr;
	UPROPERTY(Transient)
	TArray<UMaterialInstanceDynamic*> SmokeTintMaterials;
	UPROPERTY(Transient)
	UMaterialInstanceDynamic* PileTintMaterial = nullptr;

	FTimerHandle SmolderTimer;
};

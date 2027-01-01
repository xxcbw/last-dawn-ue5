#pragma once
#include "CoreMinimal.h"
#include "LDBuildPiece.h" // FLDPreviewPartLayout（占位拼装/ghost 共用布局表）
#include "Systems/LDItemTypes.h" // FLDItemAmount（建造造价静态表）
#include "TimerManager.h"
#include "World/LDGenerator.h" // ILDPowerSupply（并网供电接口，电力账权威在发电机）
#include "LDWindTurbine.generated.h"

class ALDWindTurbine;
class UBoxComponent;
class UMaterialInstanceDynamic;
class USceneComponent;
class UStaticMeshComponent;

// 风力发电机存档（纯数据，无 UObject 引用，与 FLDCandleStandSave
// 同口径；命名按本线规格 ExportSave/ApplySave，与太阳能板的
// ExportState/ImportState 是同一语义，集成方别混调）。
// ⚠️ 尚未接入存档：主线集成时在 FLDWorldSaveData 加
// TArray<FLDWindTurbineSave> 并升版（预计 v41，或并入当期
// 版本），ULDSaveSubsystem 存档全图收集 ExportSave、读档按
// TurbineId 对号 ApplySave（恢复在建造组件 ImportFromSave
// 之后，自建机按建造记录同坐标重生、派生同一 TurbineId；
// 旧档无此数组时风机保持关卡/建造初始状态，不拿默认值覆盖
// 活状态）。集成细节见 Docs/WindTurbine.md。
// TurbineId 唯一标记：关卡预置填 WindTurbine_Camp_01；玩家
// 自建件 BeginPlay 按落点派生 WindTurbine_Built_<X>_<Y>
// （同太阳能板/烛台口径，同落点叠放撞 Id 只捕获第一台）。
// Location/Rotation/Health 与建造记录重叠仍登记：关卡预置机
// 无建造记录靠它恢复耐久与开关（ApplySave 不传送、只校验
// 落点偏差并打 Warning，同太阳能板口径）；自建机同刻导出
// 一致。出力/并网连接/转子角度不存档，读档后按当刻天气
// 现算并重新并网（同太阳能板出力不存档口径）。
USTRUCT(BlueprintType)
struct LASTDAWN_API FLDWindTurbineSave
{
	GENERATED_BODY()
	UPROPERTY() FName TurbineId = NAME_None;
	UPROPERTY() FVector Location = FVector::ZeroVector;
	UPROPERTY() FRotator Rotation = FRotator::ZeroRotator;
	// -1 = 未记录（ApplySave 不覆盖当前耐久）
	UPROPERTY() float Health = -1.f;
	// 开关状态（玩家手动关停的风机读档后保持关停，不假装在转）
	UPROPERTY() bool bPowerEnabled = true;
};

// 交互请求：玩家在距离内交互且机体未破损时广播，集成方
// （主角 Interact 分支先绑本委托）按状态分发单一交互键，
// 建议：开关机 TogglePower（提示文案已写明当前出力，查看
// 需求由 GetOutputSummary 满足）。未绑定监听时 Interact
// 退化为直接 TogglePower（开关不碰背包，可以无监听兜底，
// 同发电机口径）。
DECLARE_DYNAMIC_MULTICAST_DELEGATE_TwoParams(FOnLDWindTurbineInteractRequested, ALDWindTurbine*, Turbine, AActor*, Interactor);
// 修理请求：机体破损（耐久 <= BrokenHealthFraction*上限，
// 出力归零、转子停转）时玩家交互广播，建造组件绑定处理
// （自建机走 RepairPiece、预置机按 WindTurbine 构件定义
// 同一造价公式扣料后 RepairWindTurbine 回满，材料不足
// Toast 说明、不假成功；同太阳能板口径）。未绑定监听时
// Interact 返回 false 并置失败反馈文案（不做免费修理）。
DECLARE_DYNAMIC_MULTICAST_DELEGATE_TwoParams(FOnLDWindTurbineRepairRequested, ALDWindTurbine*, Turbine, AActor*, Interactor);
// 开关/出力变化：手动开关、天气切换导致出力整数瓦变化、
// 破损停发/修理恢复时广播（CurrentWatts 为当刻出力缓存），
// HUD 负载条/Toast/音效听这个，不轮询。出力连续微变不
// 广播（只在整数瓦变化或开关翻转时发，防刷屏）。
DECLARE_DYNAMIC_MULTICAST_DELEGATE_ThreeParams(FOnLDWindTurbinePowerChanged, ALDWindTurbine*, Turbine, bool, bPowerEnabled, float, CurrentWatts);
// 机体损坏（耐久归零）：建造组件听这个把 Actor 耐久镜像回
// 建造记录（预置机无记录忽略，同太阳能板/探照灯口径）。
DECLARE_DYNAMIC_MULTICAST_DELEGATE_OneParam(FOnLDWindTurbineBroken, ALDWindTurbine*, Turbine);

// ============================================================================
// 小型风力发电机（营地无油发电来源，与太阳能板互补；末世
// 生存对标《明日之后》式营地电力，只借玩法不抄素材）
// - 定位：太阳能板白天发电、夜间恒 0，守夜只能烧油；风机
//   不看昼夜、只看天气——夜里照常发电，补上太阳能的夜间
//   空缺。代价是晴天出力只有太阳能正午峰值量级、且造价
//   更高（高塔+转子），恶劣天气（雨/沙尘暴，风大）反而
//   出力最高，与太阳能的天气曲线正好反着来：
//     晴 Clear     60W（基础风，与太阳能正午峰值同量级）
//     雾 Fog       75W（起风带雾，略高于晴天）
//     雨 Rain     110W（风雨交加，接近发电机容量 100W）
//     沙尘暴 Dust 110W（大风封顶，同雨天；再高会盖过烧油
//                        发电机的定位，故封顶不叠加）
//   昼夜不打折（本类根本不读昼夜系统，夜里出力与白天同
//   表）。天气读 ALDWeatherSystem 公开口 CurrentWeather
//   （ELDWeather 四档，与太阳能板同一读法）；关卡无天气
//   系统时按晴天 60W。ExternalWindMultiplier 是可注入的
//   功率倍率（默认 1，钳 0~2）：集成方若要做高度/季节/
//   地形风场修正，调 SetExternalWindMultiplier 注入，本类
//   不自行编造风场模型。
// - 并网不另起账：与太阳能板同一条路——实现 ILDPowerSupply
//   （LDGenerator.h），向半径内最近的 ALDGenerator 注册
//   当前出力（RegisterSupply），出力变化调 RefreshSupply
//   重分配，拆除/改并调 UnregisterSupply，发电账权威仍是
//   发电机（总供电 = 运转容量 + 全部供电方出力 + 蓄电池
//   放电）。未找到发电机（未并网）时出力不进任何账、提示
//   文案明说「未并网」，不假装在供电；先建风机后建发电机
//   靠 0.2Hz 检查自动并网。电缆距离上限与太阳能板一致
//   3000cm。蓄电池充放电由发电机统一结算，风机出力自然
//   进盈余/缺口账，柜体侧无需为风机改任何东西。
// - 破损：耐久 <= BrokenHealthFraction（0.3，同温室/气象
//   站/太阳能板破损线）视为破损——出力直接归零、转子停
//   转（比太阳能板破损减半更严：转子/轴承坏了就是不转，
//   这也是它造价高、出力稳的代价侧平衡）。修理回过破损
//   线后若开关仍开着自动恢复发电（不需玩家再开机；开关
//   被手动关掉的修理后仍保持关停）。开关关停时出力 0、
//   转子缓停，开关状态进存档。
// - 造价（建造表 WindTurbine 行引用 BuildCosts 防漂移）：
//   木板 Plank x8（塔身/支撑）+ 废铁 Scrap x10（转子叶片/
//   机舱/轴承，金属件占比最高）+ 纤维 Fiber x4（绑扎/尾
//   翼蒙皮），耐久 SuggestedMaxHealth 260（高塔结构件，
//   高于太阳能板 200）。不设数量上限：多台并网出力叠加
//   （造价与占地即上限）；晴夜 60W/台约两段电网围栏，
//   雨夜 110W 可独立带守夜负载但天气不可控，不替代烧油
//   发电机的确定性。
// - 手机架构：不开 Tick。两条定时器——0.2Hz 功率检查
//   （未并网重试找发电机、按天气现算出力、出力变化才推
//   给发电机 RefreshSupply、指示灯档位翻转才改色，与太
//   阳能板同一拍口径）；转子旋转 0.1s 一拍且只在「开关
//   开+未破损+有出力（或正在缓停）+玩家在
//   VisualCullDistance 内」时跑，远处停表只算功率不转
//   叶片（功率账远距照常，靠近由功率检查拍重启旋转）。
//   流畅档（ULDQualitySettings::GetCurrentTier()==Smooth）
//   或热降级（GetThermalStep()>0）时旋转降频到 0.25s
//   一拍（步长同步放大，转速不变只变平滑度），静默降级
//   不弹窗；bForceReducedRotorAnimation 是集成方强制降频
//   的开关成员。占位拼装基础形染色（底座/塔身/机舱/尾翼/
//   三叶转子/控制盒/指示灯，灰黄锈色+旧漆白叶片低饱和
//   末世色，绝不白膜），全不投阴影、无碰撞（HitBox 除
//   外）、无动态光源（指示灯只是染色小块），默认均衡档
//   常驻负载为两条低频定时器。ghost 预览按
//   GetPlaceholderPartLayouts 共享布局表拼实形（含三叶
//   转子静止姿态，同太阳能板口径），本体拼装与预览同表
//   不漂移。横屏全屏、战斗按钮常驻、物品栏布局本类不碰。
// - 交互命名与主角对齐：主角 ALDPlayerCharacter::Interact()
//   射线命中 HitBox（Visibility 通道）后调本类 Interact，
//   与太阳能板/发电机同签名同口径（未破损开关/查看、破损
//   修理请求）。
// ⚠️ 未编译验证（本机无 UE 环境），数值均为骨架值待真机手玩调。
// ============================================================================
UCLASS(Blueprintable)
class LASTDAWN_API ALDWindTurbine : public ALDBuildPiece, public ILDPowerSupply
{
	GENERATED_BODY()
public:
	ALDWindTurbine();
	virtual void BeginPlay() override;
	virtual void EndPlay(const EEndPlayReason::Type EndPlayReason) override;

	// 建造构件 Id（建造构件表 WindTurbine 行行名，同太阳能板
	// BuildPieceId 口径）
	static const FName BuildPieceId;
	// 建议建造耐久（与构造 MaxHealth 一致，集成方建造表行
	// 引用；高塔结构件 260，高于太阳能板 200）
	static constexpr float SuggestedMaxHealth = 260.f;
	// 建议建造造价（集成方建造表行引用防漂移）：木板做塔身
	// 支撑、废铁做转子机舱轴承、纤维绑扎尾翼；Id 均实查
	// 物品表存在（Plank/Scrap/Fiber）
	static TArray<FLDItemAmount> BuildCosts();
	// ghost 多件实形布局表（本体拼装同表，见类注释手机架构；
	// 含三叶转子静止姿态，预览与实放形状一致）
	static const TArray<FLDPreviewPartLayout>& GetPlaceholderPartLayouts();

	// 转子根（轮毂中心，叶片/轮毂挂其下绕 X 轴旋转；朝向
	// +X 为迎风面，建造放置时由玩家朝向决定）
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "WindTurbine")
	USceneComponent* RotorRoot = nullptr;
	// 交互/阻挡盒：罩住塔基+控制盒，Visibility 供 Interact
	// 射线命中、Pawn 防穿塔基（高塔上部不挡人，同太阳能板
	// 板架口径；风机不是掩体，不挡战斗射线）
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "WindTurbine")
	UBoxComponent* HitBox = nullptr;

	// 存档对号标记：关卡预置填唯一值（WindTurbine_Camp_01）；
	// 留空则 BeginPlay 按落点坐标派生（自建件口径，见存档注释）
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "WindTurbine")
	FName TurbineId = NAME_None;
	// 交互半径（cm，与主角 InteractRange 350、太阳能板对齐）
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "WindTurbine",
		meta = (ClampMin = "0.0"))
	float InteractRange = 350.f;
	// 破损阈值（耐久比例）：<= 本值出力归零、转子停转、交互
	// 走修理请求（同太阳能板 0.3 破损线，停发口径更严见类注释）
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "WindTurbine",
		meta = (ClampMin = "0.0", ClampMax = "1.0"))
	float BrokenHealthFraction = 0.3f;
	// 并网搜索半径（cm）：与发电机 MaxCableDistance/太阳能板
	// LinkSearchRadius 对齐 3000，超距不并网
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "WindTurbine|Power",
		meta = (ClampMin = "0.0"))
	float LinkSearchRadius = 3000.f;
	// 转子旋转裁剪距离（cm）：玩家远于此停旋转定时器只算
	// 功率（高塔远处可见但叶片转动细节看不清，6000 同烛台
	// 视觉裁剪量级；功率账不受裁剪影响）
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "WindTurbine|Visual",
		meta = (ClampMin = "0.0"))
	float VisualCullDistance = 6000.f;
	// 强制转子降频开关：true 时旋转恒按降频间隔跑（集成方
	// 调试/极低端机兜底）；流畅档/热降级自动降频不依赖本开关
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "WindTurbine|Visual")
	bool bForceReducedRotorAnimation = false;

	// ---- 各天气出力（W，骨架值待真机回校，口径见类注释）----
	// 晴天基础出力：60W 与太阳能正午峰值同量级，夜里不打折
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "WindTurbine|Power",
		meta = (ClampMin = "0.0"))
	float ClearWatts = 60.f;
	// 雾天出力：起风带雾，略高于晴天
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "WindTurbine|Power",
		meta = (ClampMin = "0.0"))
	float FogWatts = 75.f;
	// 雨天出力：风雨交加接近发电机容量，守夜可独立带负载
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "WindTurbine|Power",
		meta = (ClampMin = "0.0"))
	float RainWatts = 110.f;
	// 沙尘暴出力：大风封顶同雨天（再高盖过烧油发电机定位）
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "WindTurbine|Power",
		meta = (ClampMin = "0.0"))
	float DustStormWatts = 110.f;
	// 开局开关状态（关卡预置机可填 false 做「待修/待启用」
	// 摆景；自建件默认开，建好即转）
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "WindTurbine|Power")
	bool bInitialPowerEnabled = true;

	UPROPERTY(BlueprintAssignable, Category = "WindTurbine")
	FOnLDWindTurbineInteractRequested OnWindTurbineInteractRequested;
	UPROPERTY(BlueprintAssignable, Category = "WindTurbine")
	FOnLDWindTurbineRepairRequested OnRepairRequested;
	UPROPERTY(BlueprintAssignable, Category = "WindTurbine")
	FOnLDWindTurbinePowerChanged OnPowerChanged;
	UPROPERTY(BlueprintAssignable, Category = "WindTurbine")
	FOnLDWindTurbineBroken OnWindTurbineBroken;

	// ---- ILDPowerSupply（并网供电口，账在发电机侧）----
	// 当前出力（W）：0.2Hz 检查现算缓存，注册/刷新时发电机
	// 读此值；关停/破损为 0，未并网时照常算（只是不进账）
	virtual float GetSupplyWatts() const override { return CurrentOutputWatts; }
	// 所并网发电机被拆除：清连接，0.2Hz 检查重试找其他发电机
	virtual void OnPowerGridLost() override;

	// 统一交互入口（主角 Interact 射线命中本机时调用，与太
	// 阳能板/发电机同签名；Interactor 传空按玩家 Pawn 算距
	// 离）。破损时广播 OnRepairRequested（有监听返回 true，
	// 无监听返回 false 并置失败反馈，不做免费修理）；未破
	// 损时广播 OnWindTurbineInteractRequested（有监听返回
	// true，集成方分发开关），无监听退化为直接 TogglePower
	// 并返回 true（同发电机兜底口径）。超距返回 false。
	UFUNCTION(BlueprintCallable, Category = "WindTurbine|Interact")
	bool Interact(AActor* Interactor);
	// HUD 交互提示文案（如「关闭风力发电机（发电中 60W，
	// 已并网，耐久 260/260）」「开启风力发电机（已关停，
	// 耐久 260/260）」「修理风力发电机（破损停转，耐久
	// 40/260）」）；文案暂为中文直写，未接本地化表。纯读
	// 缓存出力，提示高频刷新零成本。
	UFUNCTION(BlueprintPure, Category = "WindTurbine|Interact")
	FText GetInteractPrompt() const;
	// 最近一次 Interact 的结果反馈文案（主角分支转 Toast）
	UFUNCTION(BlueprintPure, Category = "WindTurbine|Interact")
	FText GetLastInteractFeedback() const { return LastInteractFeedback; }
	// 出力摘要（一行说清出力/并网/天气档/破损或关停原因，
	// 不编造；集成方查看分支转 Toast Normal 不弹窗）
	UFUNCTION(BlueprintPure, Category = "WindTurbine|Interact")
	FText GetOutputSummary() const;
	// 中文状态行（详情面板/调试用：开关、出力、天气、耐久）
	UFUNCTION(BlueprintPure, Category = "WindTurbine|Interact")
	FString GetStatusText() const;

	// ---- 开关与出力 ----
	// 开关机：关停出力立即归零推账、转子缓停；开机按当刻
	// 天气现算出力推账（破损时开机开关照常置位但出力仍 0，
	// 修理回过破损线后自动恢复发电，不假装在转）。状态真
	// 变化时广播 OnPowerChanged 并标脏；重复设置同一状态
	// 无动作（幂等，同发电机 SetRunning 口径）。恒返回 true
	// （风机无燃料门槛，开机不失败）。
	UFUNCTION(BlueprintCallable, Category = "WindTurbine|Power")
	bool SetPowerEnabled(bool bNewEnabled);
	// 切换开关，返回切换后是否开启
	UFUNCTION(BlueprintCallable, Category = "WindTurbine|Power")
	bool TogglePower();
	UFUNCTION(BlueprintPure, Category = "WindTurbine|Power")
	bool IsPowerEnabled() const { return bPowerEnabled; }
	// 当前出力（W，缓存值，与 GetSupplyWatts 同值；供主线
	// Interact 分支/HUD 直接读，不必走接口转换）
	UFUNCTION(BlueprintPure, Category = "WindTurbine|Power")
	float GetCurrentPowerWatts() const { return CurrentOutputWatts; }
	// 注入外部风场倍率（高度/季节/地形修正的集成点，钳
	// 0~2，默认 1）：设置后立即现算出力推账。倍率本身不
	// 进存档（集成方读档后按其风场模型重新注入）。
	UFUNCTION(BlueprintCallable, Category = "WindTurbine|Power")
	void SetExternalWindMultiplier(float Multiplier);
	UFUNCTION(BlueprintPure, Category = "WindTurbine|Power")
	float GetExternalWindMultiplier() const { return ExternalWindMultiplier; }

	// ---- 状态与并网（纯读缓存/惰性判定）----
	// 机体是否破损（耐久 <= 破损线）：出力归零、转子停转、
	// 交互走修理
	UFUNCTION(BlueprintPure, Category = "WindTurbine|Power")
	bool IsBroken() const;
	// 是否已并入某台发电机的电力账
	UFUNCTION(BlueprintPure, Category = "WindTurbine|Power")
	bool IsLinkedToGenerator() const { return LinkedGenerator.IsValid(); }
	// 立即现算出力并推给发电机（建造修理/外部伤害结算/读档
	// 恢复/开关后集成方调用，不等下一拍 0.2Hz；未并网时顺
	// 带重试并网）。出力未变且已并网时零动作。
	UFUNCTION(BlueprintCallable, Category = "WindTurbine|Power")
	void RefreshOutputNow();
	// 并网到指定发电机（集成放置钩子可直接调；已并同一台
	// 视为刷新出力）。返回 false = 空指针/超距/正在销毁，
	// 未登记任何出力。破损/关停也可并网（出力 0 占位，修
	// 理/开机后出力自动恢复进账，不必重新找电网）。
	bool LinkToGenerator(ALDGenerator* Generator);
	// 找半径内最近发电机并网（BeginPlay/放置后/0.2Hz 检查
	// 调用）；已并网且连接有效时直接返回 true 不换台（防两
	// 台发电机之间来回跳账）。找不到返回 false，靠检查重试。
	bool TryLinkToNearestGenerator();
	// 预置机修理回耐久（建造组件扣料后调用，钳到上限，返
	// 回修理后耐久，同太阳能板 RepairSolarPanel 口径）；修
	// 理后立即现算出力推账并标脏合并自动存。自建机走建造
	// RepairPiece 后经 SyncDurability 同步，不走这里。
	UFUNCTION(BlueprintCallable, Category = "WindTurbine|Power")
	float RepairWindTurbine(float Amount);
	// 建造系统耐久同步口（SetPieceHealth/SpawnActorFor 调用，
	// 同太阳能板 SyncDurability 口径）：上限只升不降（熟练度
	// 增益不被钳回构造上限），同步后立即现算出力推账；耐久
	// 跨归零时广播 OnWindTurbineBroken 供建造记录镜像。
	void SyncDurability(float NewDurability, float DurabilityCeiling);
	// 拆除守卫：恒可拆（无内容物，拆除后出力经 EndPlay 注
	// 销退出电力账、负载按优先级重分配；CanDemolishPiece
	// 登记口径同太阳能板）
	UFUNCTION(BlueprintPure, Category = "WindTurbine")
	bool CanDemolish() const { return true; }
	// 拆除被拒中文原因（可拆时为空串，集成方 Toast 直用）
	UFUNCTION(BlueprintPure, Category = "WindTurbine")
	FString GetDemolishBlockReason() const { return FString(); }

	// ---- 转子表现状态（只读，正式表现/音效可据此驱动）----
	// 转子当前转速（度/秒，缓起缓停的实际值；关停/破损时
	// 衰减到 0）
	UFUNCTION(BlueprintPure, Category = "WindTurbine|Visual")
	float GetRotorSpeedDegPerSec() const { return RotorSpeedDegPerSec; }
	// 转子当前角度（度，0~360；远距裁剪时冻结，靠近续转）
	UFUNCTION(BlueprintPure, Category = "WindTurbine|Visual")
	float GetRotorAngleDegrees() const { return RotorAngleDegrees; }

	// 存档导出/导入（结构口径见 FLDWindTurbineSave 注释，
	// 预计 v41）。ApplySave 恢复开关与预置机耐久（自建机以
	// 建造记录为准，见存档注释）、现算出力推账，但不广播
	// 交互/修理事件、不标脏（读档本身不该触发自动存）；
	// TurbineId 以本机配置/派生为准不被存档覆盖。须在
	// BeginPlay 之后调用（占位视觉与并网在 BeginPlay 落地）。
	FLDWindTurbineSave ExportSave() const;
	void ApplySave(const FLDWindTurbineSave& Data);

private:
	// 0.2Hz 功率检查一拍：未并网重试并网 + 按天气现算出力
	// 推账 + 指示灯档位翻转改色 + 转子定时器启停复核（玩家
	// 靠近后靠这一拍重启旋转）。无 Tick 的常驻定时器。
	void PowerCheck();
	// 按当刻天气/开关/破损/外部倍率现算出力（W）并更新缓存
	// 与天气原因文案；返回值是否与上次缓存不同（不同才推账/
	// 改灯/广播）
	bool RecomputeOutput();
	// 当刻天气档出力（W，未乘外部倍率）：读
	// ALDWeatherSystem::CurrentWeather 四档查表，无天气系
	// 统按晴天；OutReason 回填天气文案（如「雨天大风」）。
	// 昼夜不参与（风机定位，见类注释）。
	float ComputeWeatherWatts(FString* OutReason) const;
	// 转子旋转定时器一拍：转速向目标值缓变、角度推进、玩家
	// 远距/完全停转时自停（功率检查拍负责重启）
	void RotorTick();
	// 目标转速（度/秒）：出力映射 0W->0、60W->约 222、
	// 110W->约 332，封顶 360（骨架值，纯表现不进账）
	float TargetRotorSpeedDegPerSec() const;
	// 按开关/破损/出力/玩家距离/画质热状态启停转子定时器
	// 并选间隔（正常 0.1s、流畅档/热降级/强制开关 0.25s）
	void RefreshRotorTimer();
	// 玩家是否在转子裁剪距离内（无玩家 Pawn 时按在内算，
	// 关卡摆景/调试场景叶片照转；功率账不依赖本判定）
	bool IsPlayerWithinVisualRange() const;
	// 占位拼装落地（BeginPlay 一次）：按共享布局表套引擎
	// Cube+染色，叶片/轮毂挂 RotorRoot、其余挂根；布局表
	// 首件 BasePlate 走继承 Mesh（同太阳能板口径，HasMesh
	// 为真防建造组件套通用占位盒），蓝图指定正式网格时
	// 不覆盖
	void EnsureAssemblyVisuals();
	// 按发电状态档位刷指示灯颜色（发电绿/关停暗灰/未并网
	// 琥珀/破损锈红；只在档位翻转时调用）
	void RefreshVisual();
	// 占位色写入（动态材质实例 Color/BaseColor/Tint 同名
	// 参数，与太阳能板占位色同口径；无 MID 时静默）
	void ApplyPlaceholderTint(UMaterialInstanceDynamic*& Mid,
		UStaticMeshComponent* MeshComp, const FLinearColor& Color);

	// 已并网的发电机（弱引用，拆除经 OnPowerGridLost 清账）
	TWeakObjectPtr<ALDGenerator> LinkedGenerator;
	// 当前出力缓存（W，0.2Hz 现算；GetSupplyWatts 读此值）
	float CurrentOutputWatts = 0.f;
	// 开关状态（BeginPlay 由 bInitialPowerEnabled 落地）
	bool bPowerEnabled = true;
	// 外部注入风场倍率（见 SetExternalWindMultiplier）
	float ExternalWindMultiplier = 1.f;
	// 上次现算的天气文案（摘要用，如「雨天大风」；晴天为空）
	FString LastWeatherReason;
	// 上次广播的出力整数瓦（-1 = 未广播过，首次必广播）
	int32 LastBroadcastWatts = -1;
	// 发电状态档位（指示灯颜色口径：0 关停暗灰、1 未并网
	// 琥珀、2 发电绿、3 破损锈红；-1 未定首刷）
	int32 LampState = -1;
	bool bEndingPlay = false;
	// 最近一次 Interact 反馈文案（主角分支转 Toast）
	FText LastInteractFeedback;
	// 转子表现状态：角度/实际转速/当前定时器间隔（0 = 未跑）
	float RotorAngleDegrees = 0.f;
	float RotorSpeedDegPerSec = 0.f;
	float CurrentRotorIntervalSeconds = 0.f;
	// 拼装件组件（构造期按布局表建，顺序与布局表一致，跳过
	// 首件 BasePlate）与各自占位动态材质（Transient 防 GC，
	// 只建一次复用）
	UPROPERTY(Transient)
	UMaterialInstanceDynamic* BodyTintMaterial = nullptr;
	UPROPERTY(Transient)
	TArray<TObjectPtr<UStaticMeshComponent>> AssemblyParts;
	UPROPERTY(Transient)
	TArray<TObjectPtr<UMaterialInstanceDynamic>> AssemblyTints;
	// 指示灯组件（拼装件中单列指针，状态改色用）与其实体
	// 材质在 AssemblyTints 中的下标
	UStaticMeshComponent* LampMesh = nullptr;
	int32 LampTintIndex = INDEX_NONE;

	FTimerHandle PowerTimer;
	FTimerHandle RotorTimer;
};

#pragma once
#include "CoreMinimal.h"
#include "LDBuildPiece.h" // FLDPreviewPartLayout（占位拼装/ghost 共用布局表）
#include "Systems/LDItemTypes.h" // FLDItemAmount（建造造价静态表）
#include "Systems/LDWeatherForecastComponent.h" // ELDForecastAccuracyTier（档位判定返回值）
#include "World/LDGenerator.h" // ILDPowerConsumer（用电接口，电力账权威在发电机）
#include "LDRadioTower.generated.h"

class ALDRadioTower;
class UBoxComponent;
class UMaterialInstanceDynamic;
class UStaticMeshComponent;

// 信号塔存档（纯数据，无 UObject 引用，与气象站
// FLDWeatherStationSaveData 同口径）。已接入存档 v50：
// FLDWorldSaveData.RadioTowers，ULDSaveSubsystem 收集侧
// 全图按 TowerId 去重 ExportState、恢复侧仅当
// LoadedSaveVersion >= 50 才在建造重生后按 TowerId 对号
// ImportState（<50 整段跳过、不拿默认值覆盖活状态），
// 恢复后统一重新注入预报档位。TowerId 唯一标记：玩家
// 自建件 BeginPlay 按落点派生 RadioTower_Built_<X>_<Y>
// （同气象站口径）；关卡不预置本塔，手工摆放可填
// RadioTower_Camp_01。Location/Health 与建造记录重叠：
// 自建座以建造记录为准，ImportState 不传送、只校验落点
// 偏差，Health>=0 时钳制恢复（手工摆放座靠它恢复破损）；
// 真正新增字段是开关 bEnabled。通电态不入档，读档后按
// 发电机账面现算（注册/分配回调），不编造供电。
USTRUCT(BlueprintType)
struct LASTDAWN_API FLDRadioTowerSaveData
{
	GENERATED_BODY()
	UPROPERTY() FName TowerId = NAME_None;
	UPROPERTY() FVector Location = FVector::ZeroVector;
	// 耐久（-1 = 未知不恢复；导出时写当刻 Health）
	UPROPERTY() float Health = -1.f;
	// 开关（关=停机注销电力，预报退回气象站单档/粗略、
	// 求救奖励无加成）
	UPROPERTY() bool bEnabled = true;
};

// 查看状态请求：玩家交互且塔未破损时广播，集成方（主角
// Interact 分支先绑本委托）把 Summary 转既有单槽 Toast
// （Normal 级、不弹窗）；本类只提供数据口、不做 UI。
// 未绑定时 Interact 返回 false 并置失败反馈，不假装已查看。
DECLARE_DYNAMIC_MULTICAST_DELEGATE_ThreeParams(FOnLDRadioTowerStatusViewRequested, ALDRadioTower*, Tower, AActor*, Interactor, FText, Summary);
// 修理请求：塔体破损（耐久 <= 上限 30%）时玩家交互广播，
// 建造组件绑定处理（自建座走 RepairPiece、手工摆放座按
// RadioTower 构件定义同一造价公式扣料后 RepairTower 回满，
// 材料不足 Toast 说明、不假成功；同气象站口径）。
DECLARE_DYNAMIC_MULTICAST_DELEGATE_TwoParams(FOnLDRadioTowerRepairRequested, ALDRadioTower*, Tower, AActor*, Interactor);
// 运行状态翻转（开关/修理/破损/通断电/读档恢复后判定）：
// 集成方听这个重新注入预报档位（统一现查
// ResolveCampAccuracyTier，不用单座状态推档）。
DECLARE_DYNAMIC_MULTICAST_DELEGATE_TwoParams(FOnLDRadioTowerOperationalChanged, ALDRadioTower*, Tower, bool, bOperational);

// ============================================================================
// 信号塔（营地设施，玩家自建、关卡不预置；末世生存借玩法
// 不抄素材）
// - 定位：气象站的下游放大件。完好开机且通电时：①与完好
//   气象站叠加把天气预报升 Precise 档（区间半宽 ±4 个百分
//   点；只有气象站 Standard ±8、都没有 Rough ±15，档位
//   只收窄措辞不改概率）；②无线电求救奖励 +50%（旧世币
//   与材料，待发清单生成时一次性放大，满包补领口径不变，
//   见 LDDistressSignal::HandleRescued）。只有信号塔、没有
//   气象站时预报仍 Rough（塔放大传感数据、本身不测天气）。
//   电台日志/预报播报口径不变，本塔不另发播报。
// - 造价：木板 Plank x10（塔架/设备棚）+ 废铁 Scrap x10
//   （桅杆/天线/拉索）+ 电子元件 ElectronicParts x2
//   （收发机核心，Id 实查物品表）；耐久 260。营地至多一座
//   （破损/关机/未通电仍占名额，先修理或拆除再建，守卫在
//   CanPlace/建造面板查 CanBuildRadioTower，同气象站口径）。
// - 耗电并入发电机同一本账：实现 ILDPowerConsumer，完好
//   开机时向半径内最近 ALDGenerator 注册 30W/优先级 50
//   （生产设施档，同灌溉塔口径；太阳能/蓄电池经发电机账面
//   供电，本塔不感知来源）。破损（<=30%）/关机/拆除即注销
//   退出账面——无塔/停机时电力账与没有本塔时逐值恒等。
//   注册成功不等于通电：发电机停机/没油/超载分配为断电时
//   本塔停机（IsOperational=false），不假成功；供电恢复经
//   OnPowerSupplyChanged 回调即时翻转并广播。
// - 无 Tick、无定时器：运行状态惰性判定，IsOperational
//   现算耐久/开关/通电缓存；并网重试只在既有时点
//   （BeginPlay/建成/拆除/修理/伤害结算/读档恢复/交互/
//   档位注入与求救奖励结算前的 RefreshOperationalNow），
//   不常驻轮询。先建塔后建发电机时，发电机建成时点由
//   建造组件刷新档位一并补并网。
// - 交互：单一交互键查看状态摘要（运行/未通电/关机/破损
//   + 当刻预报档与求救加成），破损转修理请求（同气象站）。
//   开关走 SetTowerEnabled 数据口（建造面板/蓝图），不占
//   交互键。
// - 手机架构：无光源无粒子、占位拼装静态网格无阴影无碰撞
//   （HitBox 除外），默认均衡档（1920x864~2218x1024 动态、
//   60 帧不烫）零常驻负载；状态灯只在状态翻转时改色。
//   横屏全屏、战斗按钮常驻、物品栏布局本类不碰；无弹窗。
// - 占位视觉不是白膜：石基座走继承 Mesh，塔架四腿/横撑/
//   设备箱/桅杆/双天线横杆/碟形天线为引擎 Cube 染色拼装
//   （灰黄锈色低饱和末世色），与建造 ghost 共用同一布局表
//   拼实形；状态灯小球随运行状态变色（运行橄榄绿、停机
//   锈红）。蓝图指定正式基座网格时不覆盖不染色。
// ⚠️ 未编译验证（本机无 UE 环境），数值均为骨架值待真机手玩调。
// ============================================================================
UCLASS(Blueprintable)
class LASTDAWN_API ALDRadioTower : public ALDBuildPiece, public ILDPowerConsumer
{
	GENERATED_BODY()
public:
	ALDRadioTower();
	virtual void BeginPlay() override;
	virtual void EndPlay(const EEndPlayReason::Type EndPlayReason) override;

	// 建造构件 Id（ULDBuildingComponent::DefaultDefs 行名）
	static const FName BuildPieceId;
	// 建造耐久（与构造 MaxHealth、建造表行耐久三处一致）
	static constexpr float BuildMaxHealth = 260.f;
	// 建造造价静态表（木板 10 + 废铁 10 + 电子元件 2）
	static TArray<FLDItemAmount> BuildCosts();
	// ghost 多件实形布局表（本体拼装同表）
	static const TArray<FLDPreviewPartLayout>& GetPlaceholderPartLayouts();

	// 交互/阻挡盒：Visibility 供 Interact 射线命中、Pawn 防穿塔架
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "RadioTower")
	UBoxComponent* HitBox = nullptr;

	// 存档对号标记：手工摆放填唯一值；留空则 BeginPlay 按
	// 落点派生（自建件口径，见存档结构注释）
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "RadioTower")
	FName TowerId = NAME_None;
	// 交互半径（cm，与主角 InteractRange 350、气象站对齐）
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "RadioTower",
		meta = (ClampMin = "0.0"))
	float InteractRange = 350.f;
	// 破损阈值（耐久比例）：<= 本值停机注销电力待修理
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "RadioTower",
		meta = (ClampMin = "0.0", ClampMax = "1.0"))
	float BrokenHealthFraction = 0.3f;
	// 功率占用（W）：30W 收发机，100W 发电机带本塔+灌溉
	// 20W+探照灯 15W=65W 尚余 35W（功率表见 Docs/PowerSystem.md）
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "RadioTower|Power",
		meta = (ClampMin = "0.0"))
	float PowerDrawWatts = 30.f;
	// 供电优先级：50 = 生产设施档（同灌溉塔；超载先断照明、
	// 再断生产、保防御）
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "RadioTower|Power")
	int32 PowerPriority = 50;
	// 找发电机的搜索半径（cm）：与发电机 MaxCableDistance
	// 对齐 3000，两者取小生效
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "RadioTower|Power",
		meta = (ClampMin = "0.0"))
	float LinkSearchRadius = 3000.f;

	UPROPERTY(BlueprintAssignable, Category = "RadioTower")
	FOnLDRadioTowerStatusViewRequested OnStatusViewRequested;
	UPROPERTY(BlueprintAssignable, Category = "RadioTower")
	FOnLDRadioTowerRepairRequested OnRepairRequested;
	UPROPERTY(BlueprintAssignable, Category = "RadioTower")
	FOnLDRadioTowerOperationalChanged OnOperationalChanged;

	// ---- 营地至多一座：静态守卫/功能查询口（低频调用）----
	static int32 CountRadioTowers(const UObject* WorldContext);
	// 座数 == 0 才可再建；放置校验与建造面板置灰查这个
	static bool CanBuildRadioTower(const UObject* WorldContext);
	static ALDRadioTower* FindRadioTower(const UObject* WorldContext);
	// 营地信号塔当刻是否完好开机通电（先 RefreshOperationalNow
	// 补并网再判定；求救奖励 +50% 与档位判定共用此口）
	static bool IsCampRadioTowerOperational(const UObject* WorldContext);
	// 营地当刻应注入预报组件的准确率档：气象站与信号塔都
	// 完好 -> Precise（±4）；只有气象站 -> Standard（±8）；
	// 其余（含只有信号塔）-> Rough（±15）。集成线在气象站
	// 五时点（建成/拆除/修理/伤害/读档）+ 两设施
	// OnOperationalChanged 时统一调本口注入。
	static ELDForecastAccuracyTier ResolveCampAccuracyTier(const UObject* WorldContext);

	// ---- ILDPowerConsumer（发电机回调，勿直接调用）----
	virtual float GetPowerDrawWatts() const override { return PowerDrawWatts; }
	virtual int32 GetPowerPriority() const override { return PowerPriority; }
	virtual void OnPowerSupplyChanged(bool bNewPowered) override;
	virtual void OnPowerSourceLost() override;
	// 向半径内最近发电机注册 30W（完好开机才注册；已并网
	// 幂等不换台）。建成/修理/读档后建造组件可主动调，
	// RefreshOperationalNow 内部亦调。
	bool TryLinkToNearestGenerator();
	bool IsLinkedToGenerator() const;

	// 统一交互入口（主角 Interact 射线/近距兜底命中时调用，
	// 与气象站同签名）。破损广播修理请求；未破损广播查看
	// 请求并带状态摘要。超距/无监听返回 false 并置反馈文案。
	UFUNCTION(BlueprintCallable, Category = "RadioTower|Interact")
	bool Interact(AActor* Interactor);
	UFUNCTION(BlueprintPure, Category = "RadioTower|Interact")
	FText GetInteractPrompt() const;
	UFUNCTION(BlueprintPure, Category = "RadioTower|Interact")
	FText GetLastInteractFeedback() const { return LastInteractFeedback; }
	// 状态摘要（运行/未通电/关机/破损 + 预报档 + 求救加成），
	// Toast 显示用；现查气象站与本塔状态，不缓存
	UFUNCTION(BlueprintPure, Category = "RadioTower|Interact")
	FText GetStatusSummary() const;

	// ---- 运行状态（惰性判定，纯读现算）----
	UFUNCTION(BlueprintPure, Category = "RadioTower|Operational")
	bool IsBroken() const;
	// 是否实际通电（发电机账面分配结果，回调维护）
	UFUNCTION(BlueprintPure, Category = "RadioTower|Operational")
	bool IsPowered() const { return bPowered; }
	// 完好开机通电总开关：预报 Precise 与求救 +50% 的前提
	UFUNCTION(BlueprintPure, Category = "RadioTower|Operational")
	bool IsOperational() const { return bEnabled && !IsBroken() && bPowered; }
	UFUNCTION(BlueprintPure, Category = "RadioTower|Operational")
	bool IsTowerEnabled() const { return bEnabled; }
	// 开关切换（建造面板/蓝图调用）：关机即注销电力退出
	// 账面，开机且未破损立即尝试并网；变化广播并标脏，
	// 重复设同值无副作用
	UFUNCTION(BlueprintCallable, Category = "RadioTower|Operational")
	void SetTowerEnabled(bool bInEnabled);
	// 立即复查：同步电力注册（完好开机注册/破损关机注销）、
	// 刷状态灯、翻转广播。建造/修理/伤害/读档/交互时点调用
	UFUNCTION(BlueprintCallable, Category = "RadioTower|Operational")
	void RefreshOperationalNow();
	// 手工摆放座修理回耐久（建造组件扣料后调用，钳到上限）；
	// 自建座走建造 RepairPiece 后调 RefreshOperationalNow
	UFUNCTION(BlueprintCallable, Category = "RadioTower|Operational")
	float RepairTower(float Amount);
	// 建造耐久同步（建造组件 SetPieceHealth/SpawnActorFor
	// 调用）：抬上限不降、钳耐久、立即复查电力注册与档位
	// 翻转（破损注销/修回注册，同灌溉塔 SyncDurability 口径）
	void SyncDurability(float NewHealth, float NewMaxHealth);
	// 拆除守卫：恒可拆（无内容物；拆除后 EndPlay 注销电力、
	// 集成方重新注入档位，CanDemolishPiece 登记同气象站）
	UFUNCTION(BlueprintPure, Category = "RadioTower")
	bool CanDemolish() const { return true; }

	// 存档导出/导入（结构见 FLDRadioTowerSaveData，v50）。
	// ImportState 恢复开关（及手工座耐久）、同步电力注册、
	// 强制广播运行翻转对齐档位，不标脏。须在 BeginPlay 后调用。
	FLDRadioTowerSaveData ExportState() const;
	void ImportState(const FLDRadioTowerSaveData& Data);

private:
	// 占位拼装落地（布局表 Cube 染色 + 状态灯球，BeginPlay
	// 一次；蓝图已指定基座网格时不覆盖 Mesh）
	void EnsureAssemblyVisuals();
	// 按运行状态刷状态灯（运行橄榄绿、停机锈红）
	void RefreshVisual();
	// 电力注册同步：完好开机且未并网 -> 找最近发电机注册；
	// 破损/关机/结束 -> 注销退出账面（恒等口径）
	void SyncPowerRegistration();
	bool LinkToGenerator(ALDGenerator* Generator);
	void UnregisterPower();
	// 运行翻转判定与广播（bForceBroadcast 供读档对齐）
	void NotifyOperationalIfChanged(bool bForceBroadcast = false);
	void ApplyPlaceholderTint(UMaterialInstanceDynamic*& Mid,
		UStaticMeshComponent* MeshComp, const FLinearColor& Color);

	bool bEnabled = true;
	bool bPowered = false;
	bool bEndingPlay = false;
	bool bLastOperational = false;
	TWeakObjectPtr<ALDGenerator> LinkedGenerator;
	FText LastInteractFeedback;
	// 布局表拼装件（BaseSlab 除外走继承 Mesh）与状态灯
	UPROPERTY(Transient)
	TArray<UStaticMeshComponent*> AssemblyParts;
	UPROPERTY(Transient)
	TArray<UMaterialInstanceDynamic*> AssemblyTintMaterials;
	UPROPERTY(Transient)
	UStaticMeshComponent* StatusLampMesh = nullptr;
	bool bStatusLampPlaceholder = false;
	UPROPERTY(Transient)
	UMaterialInstanceDynamic* BodyTintMaterial = nullptr;
	UPROPERTY(Transient)
	UMaterialInstanceDynamic* StatusLampTintMaterial = nullptr;
};

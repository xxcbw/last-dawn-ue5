#pragma once
#include "CoreMinimal.h"
#include "LDBuildPiece.h"
#include "TimerManager.h"
#include "World/LDGenerator.h" // ILDPowerConsumer 用电接口
#include "LDSearchlight.generated.h"

class UBoxComponent;
class UStaticMeshComponent;
class USpotLightComponent;
class UMaterialInstanceDynamic;
class ALDSearchlight;
class ALDGenerator;
class ALDDayNightCycle;

// 探照灯存档（纯数据，与 FLDElectricFenceState 同口径）。
// 已接存档 v21：FLDWorldSaveData.Searchlights 按 SearchlightId
// 收集/对号恢复（照弩塔口径，旧档 <21 整段跳过不重置活灯）；
// 自建灯耐久另与建造记录 Health 镜像对齐（BindSearchlight）。
// SearchlightId 关卡预置填唯一值（建议 Light_Camp_01..），留空
// BeginPlay 按落点坐标派生 Searchlight_Built_<X>_<Y>。
// 通电/亮灯/手动覆盖状态不存档：读档后重新向发电机注册、由
// 发电机分配+昼夜决定亮灭（同围栏口径，两边不各存一份打架）。
USTRUCT(BlueprintType)
struct LASTDAWN_API FLDSearchlightState
{
	GENERATED_BODY()
	UPROPERTY() FName SearchlightId = NAME_None;
	// 剩余耐久（即 Actor Health；<=0 为已损坏失效）
	UPROPERTY() float Durability = 0.f;
	// 耐久上限（即 Actor MaxHealth，含建造熟练度增益抬升后的
	// 值，同围栏口径）；旧档无此字段 = 0，ImportState 按
	// 「不抬升」处理、再以 Durability 本身兜底抬升。
	UPROPERTY() float MaxDurability = 0.f;
};

// 耐久耗尽损坏（断电注销、灯灭，只剩物理阻挡；修理回耐久后
// 自动重新注册通电）
DECLARE_DYNAMIC_MULTICAST_DELEGATE_OneParam(FOnLDSearchlightBroken, ALDSearchlight*, Searchlight);
// 玩家交互请求修理（仅损坏状态下 Interact 广播）：本类不碰背包，
// 由 ULDBuildingComponent 绑定处理（同围栏 OnRepairRequested 口径）
DECLARE_DYNAMIC_MULTICAST_DELEGATE_TwoParams(FOnLDSearchlightRepairRequested,
	ALDSearchlight*, Searchlight, AActor*, Interactor);
// 通电状态变化（蓝图接音效/UI 提示）：含超载被断电、发电机停机/
// 没油、恢复供电。只在真翻转时广播，不每拍重复。
DECLARE_DYNAMIC_MULTICAST_DELEGATE_TwoParams(FOnLDSearchlightPowerChanged,
	ALDSearchlight*, Searchlight, bool, bPowered);
// 实际亮灯状态变化（通电+夜间/手动覆盖+未损坏的综合结果翻转时
// 广播，音效/粒子/UI 听这个；与 OnPowerChanged 区别：白天通电
// 灯不亮，只发前者不发后者）
DECLARE_DYNAMIC_MULTICAST_DELEGATE_TwoParams(FOnLDSearchlightLampChanged,
	ALDSearchlight*, Searchlight, bool, bLampOn);

// ============================================================================
// 探照灯（营地照明设备，电力系统第三个用电设备；末世生存对标
// 《明日之后》营地照明，只借玩法不抄素材）
// - 玩法：架高聚光灯照亮营地入口/围栏外一带，夜间自动亮、白天
//   自动灭（读 ALDDayNightCycle::IsNight 现有接口，DawnHour=6 /
//   DuskHour=19）。玩家可手动开关覆盖自动（ToggleManualOverride，
//   主线接 Interact）：夜间手动关后当夜不再自动亮，黎明（夜->昼
//   边沿）自动复位覆盖；白天手动开则强制亮（耗电照算），同样
//   黎明复位。手动覆盖不绕过电力：没电/超载断电/损坏时灯恒灭，
//   提示文案明说原因，不假装在工作。
// - 电力真实分配：功率占用 15W、优先级 10（照明最低档，见
//   ILDPowerConsumer 分档约定），超载时先断探照灯保电网围栏
//   （100）与生产设施（50）——「先断电保防御」是本设备的定位。
//   BeginPlay 向 LinkSearchRadius 内最近的发电机注册（弱引用）；
//   未找到/发电机被拆时 5 秒一拍重试重连（bAutoLinkRetry 可关，
//   集成放置钩子可直接调 TryLinkToNearestGenerator/
//   LinkToGenerator）。损坏时主动注销释放 15W，修理后重新注册。
// - 光源口径（照 LDCampfire）：单个 SpotLight 聚光源，场景主照明
//   走烘焙光照，探照灯只是局部强调。默认均衡档（约 1920×864~
//   2218×1024 动态、阴影 2048、目标 60 帧不烫）与流畅档恒无
//   阴影；只有手动极致档（原生 2772×1280）且热降级步数为 0
//   才投影，读 ULDQualitySettings 现有档位接口判定，热降级时
//   静默关阴影、不弹窗。流畅档（约 1600×720 保帧）降光强与
//   射程（SmoothIntensityScale/SmoothRangeScale）。
// - 手机架构：不开 Tick。昼夜/画质检查 2 秒一拍（0.5Hz，亮灭
//   延迟最多 2 秒、入夜不要求秒级响应）；未连发电机时才另跑
//   5 秒重连定时器，连上即停。占位视觉基础形拼装染色非白膜
//   （混凝土底座/锈铁灯杆/灯头外壳/灯镜/指示灯），全部不投
//   阴影、无碰撞（交互/防穿靠 HitBox）；灯镜/指示灯颜色随
//   亮灯/通电状态变，只在状态翻转时刷材质。
// - 建造接线（已集成）：继承 ALDBuildPiece，建造构件表
//   Searchlight 行（废铁 4+木板 2、MaxHealth 120、Prop、
//   PieceClass=/Script/LastDawn.LDSearchlight，同
//   ElectricFence 口径）；ghost 预览仍是基类占位盒。耐久即
//   继承的 Health/MaxHealth，外部改耐久走 SyncDurability
//   （同围栏口径）。主角 Interact 射线+近距兜底分支已接，
//   关卡预置 Light_Camp_01 南门内侧朝门外。
// ⚠️ 未编译验证（本机无 UE 环境），数值均为骨架值待真机手玩调。
// ============================================================================
UCLASS(Blueprintable)
class LASTDAWN_API ALDSearchlight : public ALDBuildPiece, public ILDPowerConsumer
{
	GENERATED_BODY()
public:
	ALDSearchlight();
	virtual void BeginPlay() override;
	virtual void EndPlay(const EEndPlayReason::Type EndPlayReason) override;

	// 灯杆/灯头外壳/灯镜/指示灯：基础形拼装染色常驻（见类注释）
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Searchlight")
	UStaticMeshComponent* PoleMesh = nullptr;
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Searchlight")
	UStaticMeshComponent* HeadMesh = nullptr;
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Searchlight")
	UStaticMeshComponent* LensMesh = nullptr;
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Searchlight")
	UStaticMeshComponent* LampMesh = nullptr;
	// 聚光源：灯头处朝 Actor 前方（+X）斜下照，默认无阴影，
	// 极致档且热步数 0 才投影（见类注释光源口径）
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Searchlight")
	USpotLightComponent* SpotLight = nullptr;
	// 阻挡/交互盒：Visibility 供 Interact 射线命中、Pawn 防穿灯杆
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Searchlight")
	UBoxComponent* HitBox = nullptr;

	// 存档对号标记：关卡预置可填唯一值；留空按落点坐标派生
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Searchlight")
	FName SearchlightId = NAME_None;
	// 交互距离（cm，与围栏/收集器 350 对齐）
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Searchlight",
		meta = (ClampMin = "0.0"))
	float InteractRange = 350.f;

	// 功率占用（W）：15W，100W 发电机带 2 段围栏+1 盏探照灯
	// = 75W（功率表见 Docs/PowerSystem.md）
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Searchlight|Power",
		meta = (ClampMin = "0.0"))
	float PowerDrawWatts = 15.f;
	// 供电优先级：10 = 照明最低档（分档约定见 ILDPowerConsumer），
	// 超载先断本灯保防御
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Searchlight|Power")
	int32 PowerPriority = 10;
	// 找发电机的搜索半径（cm）：与发电机 MaxCableDistance 对齐
	// 3000；两者取小生效（注册时发电机再校验一次电缆距离）
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Searchlight|Power",
		meta = (ClampMin = "0.0"))
	float LinkSearchRadius = 3000.f;
	// 未连发电机时是否 5 秒一拍自动重试（先建探照灯后建发电机、
	// 发电机被拆后重连都靠它；集成放置钩子接好后可关掉省扫描）
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Searchlight|Power")
	bool bAutoLinkRetry = true;

	// 光源基准强度（candela，均衡/极致档；流畅档乘
	// SmoothIntensityScale。骨架值：强于篝火 1500 的局部强调，
	// 须真机截图校——过曝/太暗都以实测为准）
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Searchlight|Light",
		meta = (ClampMin = "0.0"))
	float BaseLightIntensity = 8000.f;
	// 衰减射程（cm）：45m 罩住营地入口外一带；流畅档乘
	// SmoothRangeScale 缩短
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Searchlight|Light",
		meta = (ClampMin = "0.0"))
	float LightRange = 4500.f;
	// 聚光内/外锥角（度）：外锥 38 度约照亮入口正面扇区
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Searchlight|Light",
		meta = (ClampMin = "0.0", ClampMax = "89.0"))
	float InnerConeAngle = 22.f;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Searchlight|Light",
		meta = (ClampMin = "0.0", ClampMax = "89.0"))
	float OuterConeAngle = 38.f;
	// 灯头俯角（度，朝前方斜下）：18 度使光斑落在灯前约 8m 起
	// 的地面带（灯高约 2.65m，骨架值待真机截图校）
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Searchlight|Light",
		meta = (ClampMin = "0.0", ClampMax = "80.0"))
	float HeadPitchDegrees = 18.f;
	// 极致档是否允许探照灯投影（默认均衡档恒无阴影，不受此开关影响）
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Searchlight|Light")
	bool bAllowShadowOnExtreme = true;
	// 流畅档光强/射程缩放（保帧降负载，静默跟随不弹窗）
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Searchlight|Light",
		meta = (ClampMin = "0.05", ClampMax = "1.0"))
	float SmoothIntensityScale = 0.55f;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Searchlight|Light",
		meta = (ClampMin = "0.05", ClampMax = "1.0"))
	float SmoothRangeScale = 0.7f;

	// 关卡无 ALDDayNightCycle 时是否按夜间处理（默认 true：灯能
	// 亮、玩家可手动关；false 则恒按白天、只能手动强制开）。
	// 正式关卡有昼夜系统时此开关不生效。
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Searchlight|DayNight")
	bool bAssumeNightWhenNoDayNight = true;

	UPROPERTY(BlueprintAssignable, Category = "Searchlight")
	FOnLDSearchlightBroken OnSearchlightBroken;
	UPROPERTY(BlueprintAssignable, Category = "Searchlight")
	FOnLDSearchlightRepairRequested OnRepairRequested;
	UPROPERTY(BlueprintAssignable, Category = "Searchlight")
	FOnLDSearchlightPowerChanged OnPowerChanged;
	UPROPERTY(BlueprintAssignable, Category = "Searchlight")
	FOnLDSearchlightLampChanged OnLampStateChanged;

	// 统一交互入口（主角 Interact 射线命中时调用，同围栏签名）：
	// 损坏状态且有修理监听时广播 OnRepairRequested 返回 true；
	// 其余状态切换手动覆盖（ToggleManualOverride）返回 true
	// （没电时切换只记覆盖意图、灯仍灭，原因看提示文案）；
	// 超距、或损坏但无修理监听时返回 false。
	UFUNCTION(BlueprintCallable, Category = "Searchlight|Interact")
	bool Interact(AActor* Interactor);
	UFUNCTION(BlueprintPure, Category = "Searchlight|Interact")
	FText GetInteractPrompt() const;

	// 手动覆盖切换（主线 Interact 分发也可直接调这个）：
	// 灯亮着 -> 手动关（夜间关后当夜不自动亮，黎明复位；白天
	// 强制亮时关 = 撤销强制开、回自动）；灯灭着 -> 手动强制开
	// （白天也亮，耗电照算；夜间手动关后再次切换即恢复亮）。
	// 返回切换后灯是否实际亮着（没电/损坏恒 false，不假成功）。
	UFUNCTION(BlueprintCallable, Category = "Searchlight|Interact")
	bool ToggleManualOverride();
	// 显式设置手动覆盖：bOn=true 强制开、false 强制关（当夜
	// 有效、黎明复位口径同 ToggleManualOverride）。返回设置后
	// 灯是否实际亮着。
	UFUNCTION(BlueprintCallable, Category = "Searchlight|Interact")
	bool SetManualOverride(bool bOn);
	// 清除手动覆盖回自动（夜间自动亮/白天自动灭）
	UFUNCTION(BlueprintCallable, Category = "Searchlight|Interact")
	void ClearManualOverride();
	// 当前手动覆盖状态：1 强制开 / -1 强制关 / 0 自动
	UFUNCTION(BlueprintPure, Category = "Searchlight|Interact")
	int32 GetManualOverrideState() const { return ManualOverride; }

	// 修理：回 Amount 耐久（钳到 MaxHealth），返回修理后耐久；
	// 损坏状态修到 >0 自动重新向发电机注册（可能仍因超载/停机
	// 断电，IsPowered 查真实状态）。材料扣除由建造组件在修理
	// 委托处理里先扣，本函数只回耐久。
	UFUNCTION(BlueprintCallable, Category = "Searchlight")
	float RepairSearchlight(float Amount);
	// 建造系统耐久同步口：外部（建造修理/承伤）改耐久时走这里，
	// 同步 Health 并按损坏状态注册/注销电力+刷灯；不广播修理/
	// 损坏事件、不标脏（调用方负责），避免与建造记录镜像回路
	// 互相触发（同围栏 SyncDurability 口径）。DurabilityCeiling
	// 为含熟练度增益的耐久上限绝对值：MaxHealth 只升不降地抬
	// 到 max(当前上限, DurabilityCeiling, NewDurability)，
	// 绝对值重复同步幂等不叠乘。
	UFUNCTION(BlueprintCallable, Category = "Searchlight")
	void SyncDurability(float NewDurability, float DurabilityCeiling = 0.f);
	// 对象池回收/关卡重置：清手动覆盖、耐久回满、注销电力后
	// 重新注册；MaxHealth 回构造标准上限（增益不随池复用带到
	// 下一盏，复用时由 SyncDurability 按新上限重新抬升）。
	// 不广播事件。
	UFUNCTION(BlueprintCallable, Category = "Searchlight")
	void ResetSearchlightState();

	UFUNCTION(BlueprintPure, Category = "Searchlight")
	float GetDurability() const { return Health; }
	UFUNCTION(BlueprintPure, Category = "Searchlight")
	float GetDurabilityFraction() const
	{
		return MaxHealth > 0.f ? FMath::Clamp(Health / MaxHealth, 0.f, 1.f) : 0.f;
	}
	// 是否已损坏失效（耐久 <=0；建造记录覆盖 Health 后以此为准）
	UFUNCTION(BlueprintPure, Category = "Searchlight")
	bool IsBroken() const { return Health <= 0.f; }
	// 当前是否真实通电（发电机分配到功率；超载/停机/未连/损坏
	// 均为 false，区分原因看 IsLinkedToGenerator/GetInteractPrompt）
	UFUNCTION(BlueprintPure, Category = "Searchlight|Power")
	bool IsPowered() const { return bPowered; }
	// 是否已向某台发电机注册（通电与否另看 IsPowered）
	UFUNCTION(BlueprintPure, Category = "Searchlight|Power")
	bool IsLinkedToGenerator() const { return LinkedGenerator.IsValid(); }
	// 灯是否实际亮着（通电+夜间/手动强制开+未损坏的综合结果）
	UFUNCTION(BlueprintPure, Category = "Searchlight|Light")
	bool IsLampOn() const { return bLampOn; }
	// 最近一次昼夜检查判定的夜间状态（0.5Hz 更新；无昼夜系统
	// 时按 bAssumeNightWhenNoDayNight）
	UFUNCTION(BlueprintPure, Category = "Searchlight|DayNight")
	bool IsNightNow() const { return bNight; }

	// 主动连接指定发电机（集成放置钩子/关卡蓝图接线用）：先从
	// 旧发电机注销再向新发电机注册；注册失败（超距等）保持未连
	// 状态并启动自动重试，返回 false 不假装连上。
	UFUNCTION(BlueprintCallable, Category = "Searchlight|Power")
	bool LinkToGenerator(ALDGenerator* Generator);
	// 搜索半径内最近的发电机并连接（BeginPlay/重试/放置钩子共用）
	UFUNCTION(BlueprintCallable, Category = "Searchlight|Power")
	bool TryLinkToNearestGenerator();

	// ---- ILDPowerConsumer（发电机回调，勿直接调用）----
	virtual float GetPowerDrawWatts() const override { return PowerDrawWatts; }
	virtual int32 GetPowerPriority() const override { return PowerPriority; }
	virtual void OnPowerSupplyChanged(bool bNewPowered) override;
	virtual void OnPowerSourceLost() override;

	// 存档导出/导入（集成状态见 FLDSearchlightState 注释）。
	// ImportState 不广播事件，只恢复耐久+按损坏状态注册/注销
	// 电力+刷灯；SearchlightId 以本盏配置/派生为准不被存档
	// 覆盖。须在 BeginPlay 之后调用。
	FLDSearchlightState ExportState() const;
	void ImportState(const FLDSearchlightState& Data);

private:
	// 昼夜/画质检查一拍（0.5Hz）：读昼夜系统判定夜间、黎明边沿
	// 复位手动覆盖、按画质档/热步数刷光源参数、综合判定亮灭
	void DayNightCheck();
	// 综合判定并应用亮灯状态（通电/夜间/手动覆盖/损坏），只在
	// 翻转时开关光源+刷灯镜色+广播 OnLampStateChanged
	void RefreshLampState();
	// 按画质档/热降级步数设置光强/射程/阴影（静默，不弹窗；
	// 只在数值真变化时写光源组件）
	void ApplyQualityToLight();
	// 耐久耗尽损坏处理：灯灭、注销电力释放功率、广播
	// OnSearchlightBroken（bBroadcast=false 时静默，读档/同步用）
	void HandleBroken(bool bBroadcast);
	// 未连发电机时的重试一拍：找到并连上即停定时器
	void LinkRetryCheck();
	// 启动/停止重连定时器（已连/损坏/关自动重试时不启动）
	void RefreshLinkRetryTimer();
	// 占位视觉落地（BeginPlay 一次）：底座+灯杆+灯头+灯镜+指示灯，
	// 蓝图已指定网格时不覆盖
	void EnsureVisuals();
	// 按通电/亮灯状态刷灯镜/指示灯颜色（只在状态翻转时调用）
	void RefreshVisual();
	// 占位色写入（与 LDRainCollector 同口径）
	void ApplyPlaceholderTint(UMaterialInstanceDynamic*& Mid,
		UPrimitiveComponent* MeshComp, const FLinearColor& Color);

	// 所连发电机（弱引用：发电机销毁经 OnPowerSourceLost 清理，
	// 弱引用失效兜底；本盏销毁时在 EndPlay 主动注销）
	TWeakObjectPtr<ALDGenerator> LinkedGenerator;
	// 昼夜系统缓存（弱引用，失效时下拍重新查找；关卡通常只有一个）
	TWeakObjectPtr<ALDDayNightCycle> CachedDayNight;
	bool bPowered = false;
	bool bLampOn = false;
	bool bNight = false;
	// 手动覆盖：1 强制开 / -1 强制关 / 0 自动；黎明边沿清零
	int32 ManualOverride = 0;
	// EndPlay 进行中标记：注销电力触发的回调不再启动重连定时器
	bool bEndingPlay = false;
	// 读档恢复/对象池重置期间抑制事件广播（状态照常落账、视觉
	// 照常刷，只是不对外发事件，同 ImportState 口径）
	bool bSuppressBroadcast = false;
	// 上次已应用到光源组件的画质参数（避免每拍重复写组件）
	float AppliedIntensity = -1.f;
	float AppliedRange = -1.f;
	bool bAppliedCastShadow = false;

	UPROPERTY(Transient)
	UMaterialInstanceDynamic* BaseTintMaterial = nullptr;
	UPROPERTY(Transient)
	UMaterialInstanceDynamic* PoleTintMaterial = nullptr;
	UPROPERTY(Transient)
	UMaterialInstanceDynamic* HeadTintMaterial = nullptr;
	UPROPERTY(Transient)
	UMaterialInstanceDynamic* LensTintMaterial = nullptr;
	UPROPERTY(Transient)
	UMaterialInstanceDynamic* LampTintMaterial = nullptr;

	FTimerHandle DayNightTimer;
	FTimerHandle LinkRetryTimer;
};

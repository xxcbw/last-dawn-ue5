#pragma once
#include "CoreMinimal.h"
#include "LDBuildPiece.h"
#include "Systems/LDItemTypes.h" // FLDItemAmount（建造造价静态表）
#include "Systems/LDWeatherForecastComponent.h" // ELDForecastAccuracyTier（准确率档位返回值，UHT 需完整定义）
#include "LDWeatherStation.generated.h"

class ALDWeatherStation;
class UBoxComponent;
class UMaterialInstanceDynamic;
class UStaticMeshComponent;

// 气象站存档（纯数据，无 UObject 引用，与地窖
// FLDRootCellarSaveData 同口径）。
// ⚠️ 尚未接入存档落盘（2027-01-01 气象站批）：本批不擅自升
// 全局存档版本（当前 v35 地窖批，见 LDSaveGameEx
// CurrentSaveVersion），字段已定义好，建议主线并入存档 v36，
// 合并说明见 Docs/WeatherStation.md §5：FLDWorldSaveData
// 尾部加 TArray<FLDWeatherStationSaveData> WeatherStations、
// ULDSaveSubsystem 收集侧全图 ExportState（按 StationId
// 去重只捕获第一座）、恢复侧仅当 LoadedSaveVersion >= 36
// 才在建造重生后按 StationId 对号 ImportState（<36 整段
// 跳过、气象站保持关卡/建造初始状态，不拿默认值覆盖活
// 状态），恢复后主线须重新注入预报准确率档（见类注释）。
// StationId 唯一标记：关卡预置填 WeatherStation_Camp_01；
// 玩家自建件 BeginPlay 按落点派生
// WeatherStation_Built_<X>_<Y>（同地窖口径，同落点叠放撞
// Id 只捕获第一座；营地至多一座的守卫正常情况下不会叠放）。
// Location/Health 与既有建造记录有重叠：自建座位置/耐久以
// 建造记录为准（ImportState 不传送、只校验落点偏差并打
// Warning，Health 仅在 >=0 时钳制恢复，预置座无建造记录
// 时靠它恢复破损状态）；两处同刻导出数值一致，不会打架。
// 本结构真正新增、建造记录没有的是开关 bEnabled。
USTRUCT(BlueprintType)
struct LASTDAWN_API FLDWeatherStationSaveData
{
	GENERATED_BODY()
	UPROPERTY() FName StationId = NAME_None;
	// 落点（校验/对号兜底用，ImportState 不据此传送，见上）
	UPROPERTY() FVector Location = FVector::ZeroVector;
	// 耐久（-1 = 未知不恢复；导出时写当刻 Health）
	UPROPERTY() float Health = -1.f;
	// 开关（关=停机，预报准确率退回粗略档，见类注释）
	UPROPERTY() bool bEnabled = true;
};

// 查看预报请求：玩家交互且气象站未破损时广播，集成方（主角
// Interact 分支先绑本委托）收到后把 Summary 转既有单槽 Toast
// （Normal 级、不弹窗）或打开预报面板读 GetForecastFullText
// 全文；本类只提供数据口、不做 UI（战斗按钮常驻、物品栏
// 屏幕中间正下方布局不受影响）。未绑定监听时 Interact 返回
// false 并给出失败反馈文案（主角分支转 Toast + PlayUIError，
// 同温室口径），不假装已查看。
DECLARE_DYNAMIC_MULTICAST_DELEGATE_ThreeParams(FOnLDWeatherStationForecastViewRequested, ALDWeatherStation*, Station, AActor*, Interactor, FText, Summary);
// 修理请求：站体破损（耐久 <= BrokenHealthFraction*上限）
// 时玩家交互广播，建造组件绑定处理（自建座走 RepairPiece、
// 预置座按 WeatherStation 构件定义同一造价公式扣料后
// RepairStation 回满，材料不足 Toast 说明、不假成功；同
// 温室口径）。修理落点后集成方须调 RefreshOperationalNow
// 并重新注入预报档位（见类注释）。未绑定监听时 Interact
// 返回 false 并给出失败反馈文案。
DECLARE_DYNAMIC_MULTICAST_DELEGATE_TwoParams(FOnLDWeatherStationRepairRequested, ALDWeatherStation*, Station, AActor*, Interactor);
// 运行状态翻转（开关切换/修理恢复/破损失效/读档恢复后由
// RefreshOperationalNow 判定）：AccuracyTier 为翻转后当刻
// 档位。集成方听这个把档位注入主角预报组件
// ULDWeatherForecastComponent::SetForecastAccuracyTier，
// 不轮询；状态灯颜色已由本类同步刷新。
DECLARE_DYNAMIC_MULTICAST_DELEGATE_ThreeParams(FOnLDWeatherStationOperationalChanged, ALDWeatherStation*, Station, bool, bOperational, ELDForecastAccuracyTier, AccuracyTier);

// ============================================================================
// 气象站（营地设施，天气预报准确率档位的建造件本体；末世
// 生存对标《明日之后》式营地设施，只借玩法不抄素材）
// - 定位：补上预报组件（Systems/LDWeatherForecastComponent）
//   预留未接的准确率档位接口——预报组件只收档位、不查建筑，
//   本类是「营地有没有一座完好气象站」的权威判定方。完好且
//   开机时提供 Standard 档（预报概率区间半宽 ±15 -> ±8 个
//   百分点，见 Docs/WeatherForecast.md §5）；破损（耐久
//   <= 上限 30%，同温室/地窖破损线）、关机或拆除后退回
//   Rough。Precise 档（±4）由信号塔双完好发放（v50，
//   ALDRadioTower::ResolveCampAccuracyTier），本类只发放
//   Standard。档位只收窄区间措辞、不改概率本身（概率由各事件
//   调度参数决定，气象站不能让寒潮更可能来）。
// - 造价（建造表已登记，见 Docs §6）：木板 Plank x8
//   （百叶箱+支架）+ 废铁 Scrap x6（桅杆/风速杯/天线）+
//   电子元件 ElectronicParts x1（传感核心）。2027-01-01
//   电子元件批已把 ElectronicParts 入物品表（Resource/
//   堆叠 20/Uncommon），替代此前因表内无电子元件类物品
//   暂用的激光指示器 LaserSight；来源真实可达（搜刮刷新
//   点优质/军用稀有池 + 游商常售无声望门槛）。耐久 200
//   与 BuildMaxHealth/构造一致（量级对齐发电机 200）。
// - 营地至多一座：守卫由集成线在建造表/放置校验执行，本类
//   提供静态查询口 CountWeatherStations /
//   CanBuildWeatherStation / ResolveCampAccuracyTier（全图
//   扫描只在放置校验与档位注入等低频时点调用，不逐帧）。
//   破损/关机的站仍占名额（先修理或拆除再建新的），防拆旧
//   建新绕过修理造价、也防两座档位判定打架。关卡预置座与
//   自建座同等计数。
// - 无 Tick、无定时器：运行状态惰性判定——IsOperational /
//   GetForecastAccuracyTier 每次现算 Health 与开关，外部
//   伤害改了 Health 立即在查询口生效，不靠轮询发现。代价
//   是 OnOperationalChanged 只在 RefreshOperationalNow /
//   RepairStation / SetStationEnabled / ImportState 等
//   明确时点广播；集成方在建造修理、外部伤害结算、拆除、
//   读档恢复后须调 RefreshOperationalNow 或直接以
//   ResolveCampAccuracyTier 重新注入预报档位（清单见
//   Docs §6），否则预报组件缓存的档位会滞后到下一次注入。
// - 交互查看预报：单一交互键在站前查看当前预报摘要
//   （GetForecastSummary 数据口：站状态行 + 预报头条；
//   全文 GetForecastFullText）。数据现查玩家 Pawn 上的
//   ULDWeatherForecastComponent（同温室现查季节组件口径，
//   不缓存指针、主角重生自动跟上；找不到如实报「暂无预报」
//   不编造）。破损时交互改为修理请求（同温室口径）；关机
//   时照常可查看（摘要会标明停机、档位粗略）。开关切换走
//   SetStationEnabled 数据口（建造面板/蓝图调用），不占用
//   单一交互键。
// - 手机架构：不开 Tick、无光源无粒子、占位拼装静态网格
//   组件无阴影无碰撞（HitBox 除外），默认均衡档（1920x864
//   ~2218x1024 动态、60 帧不烫）零常驻负载；风速杯为静态
//   姿态不逐帧旋转（旋转动画收益抵不过常驻开销，正式资产
//   到位后如需转动走材质/蓝图低频方案另议）。横屏全屏、
//   战斗按钮常驻、物品栏布局本类不碰；无弹窗、静默降级
//   不涉及表现层。
// - 占位视觉不是白膜：百叶箱走继承的 Mesh 组件（引擎 Cube
//   + 灰黄旧漆染色，蓝图指定正式网格则不覆盖）；支架双柱、
//   横撑、百叶条、传感盒、桅杆天线、风速杯三杯、状态灯为
//   引擎基础形染色拼装常驻（灰黄锈色低饱和末世色）。状态
//   灯随运行状态变色（完好开机橄榄绿、破损/关机锈红），
//   只染本类占位灯。正式网格不染色（拼装件恒染色，同温室
//   口径）。
// - 交互命名与主角对齐：主角 ALDPlayerCharacter::Interact()
//   射线命中 HitBox（Visibility 通道）后调本类 Interact，
//   与温室/发酵桶同签名同口径（集成待主线，见 Docs §6）。
// ⚠️ 未编译验证（本机无 UE 环境），数值均为骨架值待真机手玩调。
// ============================================================================
UCLASS(Blueprintable)
class LASTDAWN_API ALDWeatherStation : public ALDBuildPiece
{
	GENERATED_BODY()
public:
	ALDWeatherStation();
	virtual void BeginPlay() override;

	// 建造构件 Id（ULDBuildingComponent::DefaultDefs 新增行
	// 行名，集成线登记时用；同畜牧围栏 BuildPieceId 口径）
	static const FName BuildPieceId;
	// 建造耐久（与构造 MaxHealth、建造表行耐久三处一致）
	static constexpr float BuildMaxHealth = 200.f;
	// 建造造价静态表（木板 8 + 废铁 6 + 电子元件 1，理由
	// 见类注释；集成线建造表行直接引用本表防两处漂移）
	static TArray<FLDItemAmount> BuildCosts();

	// 百叶箱正面三条百叶（Cube 薄条斜置，标识百叶箱朝向）
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "WeatherStation")
	UStaticMeshComponent* LouverMeshA = nullptr;
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "WeatherStation")
	UStaticMeshComponent* LouverMeshB = nullptr;
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "WeatherStation")
	UStaticMeshComponent* LouverMeshC = nullptr;
	// 支架双柱（Cube 拉长立于百叶箱下两侧）
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "WeatherStation")
	UStaticMeshComponent* StandPostMeshA = nullptr;
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "WeatherStation")
	UStaticMeshComponent* StandPostMeshB = nullptr;
	// 支架横撑（双柱间横木，结构感）
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "WeatherStation")
	UStaticMeshComponent* CrossBraceMesh = nullptr;
	// 传感盒（百叶箱下方小锈盒，电子元件仓的视觉锚点）
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "WeatherStation")
	UStaticMeshComponent* SensorBoxMesh = nullptr;
	// 天线桅杆（Cylinder 细杆自箱后升起）与顶部横杆
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "WeatherStation")
	UStaticMeshComponent* MastMesh = nullptr;
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "WeatherStation")
	UStaticMeshComponent* AntennaBarMesh = nullptr;
	// 风速杯：桅杆中段横臂 + 三只杯（Sphere 压扁静态姿态，
	// 不逐帧旋转，见类注释手机架构）
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "WeatherStation")
	UStaticMeshComponent* CupArmMesh = nullptr;
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "WeatherStation")
	UStaticMeshComponent* WindCupMeshA = nullptr;
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "WeatherStation")
	UStaticMeshComponent* WindCupMeshB = nullptr;
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "WeatherStation")
	UStaticMeshComponent* WindCupMeshC = nullptr;
	// 状态灯（传感盒正面小球：完好开机橄榄绿、破损/关机锈红）
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "WeatherStation")
	UStaticMeshComponent* StatusLampMesh = nullptr;
	// 交互/阻挡盒：Visibility 供 Interact 射线命中、Pawn 防穿站
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "WeatherStation")
	UBoxComponent* HitBox = nullptr;

	// 存档对号标记：关卡预置填唯一值（WeatherStation_Camp_01）；
	// 留空则 BeginPlay 按落点坐标派生（自建件口径，见存档注释）
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "WeatherStation")
	FName StationId = NAME_None;
	// 交互半径（cm，与主角 InteractRange 350、温室对齐）
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "WeatherStation",
		meta = (ClampMin = "0.0"))
	float InteractRange = 350.f;
	// 破损阈值（耐久比例）：<= 本值传感失效、预报退回粗略档
	// 待修理（同温室/地窖 BrokenHealthFraction 0.3 口径）
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "WeatherStation",
		meta = (ClampMin = "0.0", ClampMax = "1.0"))
	float BrokenHealthFraction = 0.3f;

	UPROPERTY(BlueprintAssignable, Category = "WeatherStation")
	FOnLDWeatherStationForecastViewRequested OnForecastViewRequested;
	UPROPERTY(BlueprintAssignable, Category = "WeatherStation")
	FOnLDWeatherStationRepairRequested OnRepairRequested;
	UPROPERTY(BlueprintAssignable, Category = "WeatherStation")
	FOnLDWeatherStationOperationalChanged OnOperationalChanged;

	// ---- 营地至多一座：静态守卫查询口（集成线执行守卫）----
	// 全图气象站座数（预置+自建、完好与破损/关机全计，口径
	// 见类注释）。WorldContext 传任意世界内对象（主角/建造
	// 组件）；无世界返回 0。低频调用（放置校验/档位注入），
	// 不逐帧扫图。
	static int32 CountWeatherStations(const UObject* WorldContext);
	// 是否还能再建一座（座数 == 0）。集成线在放置校验与
	// 建造面板置灰时查；返回 false 时提示文案建议「营地已
	// 有气象站（至多一座），先修理或拆除现有气象站」。
	static bool CanBuildWeatherStation(const UObject* WorldContext);
	// 全图第一座气象站（无则 nullptr；至多一座守卫下即唯一
	// 座，守卫被绕过时取扫描序第一座不崩）
	static ALDWeatherStation* FindWeatherStation(const UObject* WorldContext);
	// 营地当刻应注入预报组件的准确率档：任一座完好开机 ->
	// Standard，否则 Rough。集成线在建成/拆除/修理/伤害/
	// 开关/读档恢复后调本口并 SetForecastAccuracyTier 注入，
	// 一行接线不查建筑细节。
	static ELDForecastAccuracyTier ResolveCampAccuracyTier(const UObject* WorldContext);

	// 统一交互入口（主角 Interact 射线命中本台时调用，与温室
	// 同签名；Interactor 传空按玩家 Pawn 算距离）。破损时
	// 广播 OnRepairRequested（有监听返回 true）；未破损时
	// 广播 OnForecastViewRequested 并带当刻预报摘要（有监听
	// 返回 true，集成方转 Toast/开面板）。超距返回 false；
	// 无监听返回 false 并置 GetLastInteractFeedback 失败文案
	// （不假装已查看/已修理，同温室口径）。
	UFUNCTION(BlueprintCallable, Category = "WeatherStation|Interact")
	bool Interact(AActor* Interactor);
	// HUD 交互提示文案（如「查看天气预报（标准精度）」
	// 「气象站破损、预报精度下降（先修理）」「查看天气预报
	// （气象站已关机，粗略精度）」）；文案暂为中文直写，未接
	// 本地化表。纯读惰性判定，提示高频刷新零成本。
	UFUNCTION(BlueprintPure, Category = "WeatherStation|Interact")
	FText GetInteractPrompt() const;
	// 最近一次 Interact 的结果反馈文案（查看/修理请求发出或
	// 无监听失败说明；主角分支转 Toast，见委托注释）
	UFUNCTION(BlueprintPure, Category = "WeatherStation|Interact")
	FText GetLastInteractFeedback() const { return LastInteractFeedback; }

	// ---- 运行状态与准确率档（惰性判定，纯读现算）----
	// 站体是否破损（耐久 <= 破损阈值）：破损时传感失效
	UFUNCTION(BlueprintPure, Category = "WeatherStation|Operational")
	bool IsBroken() const;
	// 是否完好开机（未破损且开关开）：预报精度加成的总开关
	UFUNCTION(BlueprintPure, Category = "WeatherStation|Operational")
	bool IsOperational() const { return bEnabled && !IsBroken(); }
	// 本座当刻提供的预报准确率档（完好开机 Standard，否则
	// Rough；Precise 留升级件，本类不发放，见类注释）
	UFUNCTION(BlueprintPure, Category = "WeatherStation|Operational")
	ELDForecastAccuracyTier GetForecastAccuracyTier() const
	{
		return IsOperational() ? ELDForecastAccuracyTier::Standard
			: ELDForecastAccuracyTier::Rough;
	}
	UFUNCTION(BlueprintPure, Category = "WeatherStation|Operational")
	bool IsStationEnabled() const { return bEnabled; }
	// 开关切换（建造面板/蓝图调用，不占用单一交互键）：状态
	// 变化时刷状态灯、广播 OnOperationalChanged 并标脏合并
	// 自动存；重复设同值无副作用。关机不损耐久、预报退回
	// 粗略档，开机且未破损立即恢复标准档。
	UFUNCTION(BlueprintCallable, Category = "WeatherStation|Operational")
	void SetStationEnabled(bool bInEnabled);
	// 立即复查运行状态并刷状态灯（建造面板修理/外部伤害结算
	// 后集成方调用，见类注释无 Tick 代价）。运行状态翻转时
	// 广播 OnOperationalChanged（集成方据此注入预报档位）。
	UFUNCTION(BlueprintCallable, Category = "WeatherStation|Operational")
	void RefreshOperationalNow();
	// 预置座修理回耐久（建造组件扣料后调用，钳到上限）；
	// 返回实际回复量。修理后立即复查运行状态（破损恢复
	// 广播翻转）并标脏合并自动存。自建座走建造 RepairPiece
	// 后调 RefreshOperationalNow，不走这里（同温室口径）。
	UFUNCTION(BlueprintCallable, Category = "WeatherStation|Operational")
	float RepairStation(float Amount);
	// 拆除守卫：恒可拆（无内容物，拆除后预报退回粗略档，
	// 集成方拆除后须重新注入档位；CanDemolishPiece 登记
	// 口径同温室）
	UFUNCTION(BlueprintPure, Category = "WeatherStation")
	bool CanDemolish() const { return true; }

	// ---- 预报数据口（只提供数据，不做 UI）----
	// 当前预报摘要：站状态行（精度档/破损/关机）+ 预报组件
	// 头条一句。预报组件缺失时如实报「暂无预报」，不编造。
	// Interact 的查看委托带的就是本摘要；Toast 显示用。
	UFUNCTION(BlueprintPure, Category = "WeatherStation|Forecast")
	FText GetForecastSummary() const;
	// 当前预报全文（站状态行 + 预报组件多行全文）；预报面板/
	// 电台日志回查用。组件缺失时只给状态行 + 缺失说明。
	UFUNCTION(BlueprintPure, Category = "WeatherStation|Forecast")
	FText GetForecastFullText() const;

	// 存档导出/导入（结构与未接入说明见
	// FLDWeatherStationSaveData 注释，建议并入 v36）。
	// ImportState 恢复开关（及预置座耐久，见存档注释）、
	// 复查运行状态并刷状态灯，但不广播查看/修理事件、不
	// 标脏（读档本身不该触发自动存）；StationId 以本台
	// 配置/派生为准不被存档覆盖。运行状态翻转仍广播
	// OnOperationalChanged，集成方也可读档后统一以
	// ResolveCampAccuracyTier 注入档位（二选一别双注入，
	// 注入同值无副作用）。须在 BeginPlay 之后调用（占位
	// 视觉在 BeginPlay 落地）。
	FLDWeatherStationSaveData ExportState() const;
	void ImportState(const FLDWeatherStationSaveData& Data);

private:
	// 百叶箱视觉落地：蓝图已指定网格不动；否则占位箱体+灰黄
	// 旧漆染色（BeginPlay 一次；自建件 BeginPlay 先于建造
	// 组件占位盒检查，HasMesh 为真不会被通用占位盒覆盖）
	void ResolveBodyVisual();
	// 支架/百叶/传感盒/桅杆天线/风速杯/状态灯占位拼装（引擎
	// 基础形+染色，BeginPlay 一次；蓝图已给组件指定网格时
	// 不覆盖）
	void EnsureAssemblyVisuals();
	// 按运行状态刷状态灯颜色（完好开机橄榄绿、破损/关机锈红；
	// 只染本类占位灯，正式网格不染）
	void RefreshVisual();
	// 运行状态翻转判定与广播（RefreshOperationalNow/
	// SetStationEnabled/RepairStation/ImportState 共用；
	// bForceBroadcast 时即使未翻转也广播，供读档后对齐）
	void NotifyOperationalIfChanged(bool bForceBroadcast = false);
	// 玩家 Pawn 上的预报组件（现查不缓存，找不到返回
	// nullptr，摘要口径见 GetForecastSummary）
	ULDWeatherForecastComponent* ResolveForecastComponent() const;
	// 站状态行文案（摘要/全文首行共用）
	FText MakeStatusLine() const;
	// 占位色写入（动态材质实例 Color/BaseColor/Tint 同名
	// 参数，与温室占位色同口径；无 MID 时静默）
	void ApplyPlaceholderTint(UMaterialInstanceDynamic*& Mid,
		UStaticMeshComponent* MeshComp, const FLinearColor& Color);

	// 开关（默认开机；存档字段，见 FLDWeatherStationSaveData）
	bool bEnabled = true;
	// 上次运行状态（翻转时广播 OnOperationalChanged）
	bool bLastOperational = true;
	// 最近一次 Interact 反馈文案（主角分支转 Toast）
	FText LastInteractFeedback;
	// 状态灯是否为本类占位拼装（是才做状态染色，正式网格不染）
	bool bStatusLampPlaceholder = false;
	// 占位动态材质（仅占位件创建；UPROPERTY 防 GC）
	UPROPERTY(Transient)
	UMaterialInstanceDynamic* BodyTintMaterial = nullptr;
	UPROPERTY(Transient)
	UMaterialInstanceDynamic* LouverTintMaterialA = nullptr;
	UPROPERTY(Transient)
	UMaterialInstanceDynamic* LouverTintMaterialB = nullptr;
	UPROPERTY(Transient)
	UMaterialInstanceDynamic* LouverTintMaterialC = nullptr;
	UPROPERTY(Transient)
	UMaterialInstanceDynamic* StandPostTintMaterialA = nullptr;
	UPROPERTY(Transient)
	UMaterialInstanceDynamic* StandPostTintMaterialB = nullptr;
	UPROPERTY(Transient)
	UMaterialInstanceDynamic* CrossBraceTintMaterial = nullptr;
	UPROPERTY(Transient)
	UMaterialInstanceDynamic* SensorBoxTintMaterial = nullptr;
	UPROPERTY(Transient)
	UMaterialInstanceDynamic* MastTintMaterial = nullptr;
	UPROPERTY(Transient)
	UMaterialInstanceDynamic* AntennaBarTintMaterial = nullptr;
	UPROPERTY(Transient)
	UMaterialInstanceDynamic* CupArmTintMaterial = nullptr;
	UPROPERTY(Transient)
	UMaterialInstanceDynamic* WindCupTintMaterialA = nullptr;
	UPROPERTY(Transient)
	UMaterialInstanceDynamic* WindCupTintMaterialB = nullptr;
	UPROPERTY(Transient)
	UMaterialInstanceDynamic* WindCupTintMaterialC = nullptr;
	UPROPERTY(Transient)
	UMaterialInstanceDynamic* StatusLampTintMaterial = nullptr;
};

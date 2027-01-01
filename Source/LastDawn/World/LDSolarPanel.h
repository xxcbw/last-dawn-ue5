#pragma once
#include "CoreMinimal.h"
#include "LDBuildPiece.h"
#include "Systems/LDItemTypes.h" // FLDItemAmount（建造造价静态表）
#include "World/LDGenerator.h" // ILDPowerSupply（并网供电接口，电力账权威在发电机）
#include "LDSolarPanel.generated.h"

class ALDSolarPanel;
class UBoxComponent;
class UMaterialInstanceDynamic;
class UStaticMeshComponent;

// 太阳能板存档（纯数据，无 UObject 引用，与气象站
// FLDWeatherStationSaveData 同口径）。已接入存档 v37：
// FLDWorldSaveData.SolarPanels，存档时全图收集 ExportState
// （按 SolarId 去重只捕获第一块），读档仅当
// LoadedSaveVersion >= 37 才在建造重生后按 SolarId 对号
// ImportState（<37 整段跳过、太阳能板保持关卡/建造初始
// 状态，不拿默认值覆盖活状态）。SolarId 唯一标记：关卡预置
// 填 SolarPanel_Camp_01；玩家自建件 BeginPlay 按落点派生
// SolarPanel_Built_<X>_<Y>（同气象站口径，同落点叠放撞 Id
// 只捕获第一块）。Location/Health 与建造记录有重叠：自建块
// 位置/耐久以建造记录为准（ImportState 不传送、只校验落点
// 偏差并打 Warning，Health 仅在 >=0 时钳制恢复，预置块无
// 建造记录时靠它恢复破损状态）；出力/并网连接不存档，读档
// 后按当刻昼夜天气现算并重新并网（同围栏通电状态不存档
// 口径）。
USTRUCT(BlueprintType)
struct LASTDAWN_API FLDSolarPanelSaveData
{
	GENERATED_BODY()
	UPROPERTY() FName SolarId = NAME_None;
	// 落点（校验/对号兜底用，ImportState 不据此传送，见上）
	UPROPERTY() FVector Location = FVector::ZeroVector;
	// 耐久（-1 = 未知不恢复；导出时写当刻 Health）
	UPROPERTY() float Health = -1.f;
};

// 查看出力请求：玩家交互且板体未破损（耐久 > 破损线）时
// 广播，集成方（主角 Interact 分支先绑本委托）把 Summary
// 转既有单槽 Toast（Normal 级、不弹窗）；本类只提供数据口、
// 不做 UI。未绑定监听时 Interact 返回 false 并置失败反馈
// 文案（同气象站口径），不假装已查看。
DECLARE_DYNAMIC_MULTICAST_DELEGATE_ThreeParams(FOnLDSolarPanelOutputViewRequested, ALDSolarPanel*, Panel, AActor*, Interactor, FText, Summary);
// 修理请求：板体破损（耐久 <= BrokenHealthFraction*上限，
// 出力减半；耐久 0 出力为 0）时玩家交互广播，建造组件绑定
// 处理（自建块走 RepairPiece、预置块按 SolarPanel 构件定义
// 同一造价公式扣料后 RepairSolarPanel 回满，材料不足 Toast
// 说明、不假成功；同气象站口径）。未绑定监听时 Interact
// 返回 false 并置失败反馈文案。
DECLARE_DYNAMIC_MULTICAST_DELEGATE_TwoParams(FOnLDSolarPanelRepairRequested, ALDSolarPanel*, Panel, AActor*, Interactor);
// 板体损坏（耐久归零）：建造组件听这个把 Actor 耐久镜像回
// 建造记录（预置块无记录忽略，同探照灯口径）。
DECLARE_DYNAMIC_MULTICAST_DELEGATE_OneParam(FOnLDSolarPanelBroken, ALDSolarPanel*, Panel);

// ============================================================================
// 太阳能板（营地无油发电来源，v37 并网批；末世生存对标
// 《明日之后》式营地电力，只借玩法不抄素材）
// - 并网不另起账：本类实现 ILDPowerSupply，向半径内最近的
//   ALDGenerator 注册当前出力；电力账权威仍是发电机（总供
//   电 = 运转容量 100W + 太阳能出力合计，用电设备照旧按优
//   先级贪心分配，见 LDGenerator.h ILDPowerSupply 注释）。
//   白天太阳能可带低负载、发电机可停机省油免噪音；夜间出
//   力 0、守夜仍靠烧油。未找到发电机（未并网）时出力不进
//   任何账、提示文案明说「未并网」，不假装在供电；先建板
//   后建发电机靠 0.2Hz 检查自动并网。电缆距离上限与用电
//   件一致 3000cm。
// - 出力曲线：正午峰值 PeakWatts=60W（约两段电网围栏或一
//   段围栏+探照灯+余量，不替代发电机守夜）；昼夜正弦曲线
//   （黎明 6 时/入夜 19 时与 ALDDayNightCycle 同口径，清晨/
//   黄昏低、正午峰值）；天气打折读 ALDWeatherSystem 公开口
//   CurrentWeather（晴 1.0/雾 0.55/雨 0.35/沙尘暴 0.25），
//   酸雨进行中（主角 ULDAcidRainComponent::IsAcidRaining）
//   再压到 0.15。耐久 <= 上限 30% 出力减半、耐久 0 出力 0
//   （破损线同温室/气象站 0.3 口径）。关卡无昼夜系统时按
//   bAssumeDayWhenNoDayNight 兜底（默认按白天 0.75 日照，
//   同探照灯无昼夜兜底思路）；无天气系统按晴天。
// - 造价（建造表 SolarPanel 行引用 BuildCosts 防漂移）：
//   木板 Plank x6（支架/底座）+ 废铁 Scrap x6（板框/接线
//   盒）+ 纤维 Fiber x2（绑扎），耐久 200 与气象站/发电机
//   同量级。不设数量上限：多块并网出力叠加（造价与占地即
//   上限），夜间恒 0 不破坏守夜油耗取舍。
// - 手机架构：不开 Tick。0.2Hz 定时器一拍做三件事——未并
//   网重试找发电机、按昼夜天气现算出力、出力变化才推给发
//   电机 RefreshSupply 重分配（不变零动作）；指示灯只在发
//   电状态档位翻转时改色。占位拼装基础形染色（倾斜板面/
//   电池条/支架/接线盒/指示灯，灰黄锈色+深蓝灰电池片低饱
//   和末世色，绝不白膜），全不投阴影、无碰撞（HitBox 除
//   外），默认均衡档零常驻负载。ghost 预览按
//   GetPlaceholderPartLayouts 共享布局表拼实形（同瞭望塔
//   口径），本体拼装与预览同表不漂移。横屏全屏、战斗按钮
//   常驻、物品栏布局本类不碰；无弹窗、静默降级不涉及表现
//   层。
// - 交互命名与主角对齐：主角 ALDPlayerCharacter::Interact()
//   射线命中 HitBox（Visibility 通道）后调本类 Interact，
//   与气象站同签名同口径（未破损查看出力、破损修理请求）。
// ⚠️ 未编译验证（本机无 UE 环境），数值均为骨架值待真机手玩调。
// ============================================================================
UCLASS(Blueprintable)
class LASTDAWN_API ALDSolarPanel : public ALDBuildPiece, public ILDPowerSupply
{
	GENERATED_BODY()
public:
	ALDSolarPanel();
	virtual void BeginPlay() override;
	virtual void EndPlay(const EEndPlayReason::Type EndPlayReason) override;

	// 建造构件 Id（ULDBuildingComponent::DefaultDefs SolarPanel
	// 行行名，同气象站 BuildPieceId 口径）
	static const FName BuildPieceId;
	// 建造耐久（与构造 MaxHealth、建造表行耐久三处一致）
	static constexpr float BuildMaxHealth = 200.f;
	// 建造造价静态表（木板 6 + 废铁 6 + 纤维 2，理由见类
	// 注释；建造表行直接引用本表防两处漂移）
	static TArray<FLDItemAmount> BuildCosts();
	// ghost 多件实形布局表（本体拼装同表，见类注释手机架构）
	static const TArray<FLDPreviewPartLayout>& GetPlaceholderPartLayouts();

	// 交互/阻挡盒：Visibility 供 Interact 射线命中、Pawn 防穿板架
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "SolarPanel")
	UBoxComponent* HitBox = nullptr;

	// 存档对号标记：关卡预置填唯一值（SolarPanel_Camp_01）；
	// 留空则 BeginPlay 按落点坐标派生（自建件口径，见存档注释）
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "SolarPanel")
	FName SolarId = NAME_None;
	// 交互半径（cm，与主角 InteractRange 350、气象站对齐）
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "SolarPanel",
		meta = (ClampMin = "0.0"))
	float InteractRange = 350.f;
	// 正午峰值出力（W）：60W 约两段围栏，骨架值待真机回校
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "SolarPanel|Power",
		meta = (ClampMin = "0.0"))
	float PeakWatts = 60.f;
	// 破损阈值（耐久比例）：<= 本值出力减半、交互走修理请求
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "SolarPanel",
		meta = (ClampMin = "0.0", ClampMax = "1.0"))
	float BrokenHealthFraction = 0.3f;
	// 并网搜索半径（cm）：与发电机 MaxCableDistance/围栏
	// LinkSearchRadius 对齐 3000，超距不并网
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "SolarPanel|Power",
		meta = (ClampMin = "0.0"))
	float LinkSearchRadius = 3000.f;
	// 关卡无昼夜系统时的兜底：true 按白天（0.75 日照）发电，
	// false 按夜间 0W。正式关卡有昼夜系统恒不走兜底
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "SolarPanel|Power")
	bool bAssumeDayWhenNoDayNight = true;

	UPROPERTY(BlueprintAssignable, Category = "SolarPanel")
	FOnLDSolarPanelOutputViewRequested OnOutputViewRequested;
	UPROPERTY(BlueprintAssignable, Category = "SolarPanel")
	FOnLDSolarPanelRepairRequested OnRepairRequested;
	UPROPERTY(BlueprintAssignable, Category = "SolarPanel")
	FOnLDSolarPanelBroken OnSolarPanelBroken;

	// ---- ILDPowerSupply（并网供电口，账在发电机侧）----
	// 当前出力（W）：0.2Hz 检查现算缓存，注册/刷新时发电机
	// 读此值；夜间/耐久 0 为 0，未并网时照常算（只是不进账）
	virtual float GetSupplyWatts() const override { return CurrentOutputWatts; }
	// 所并网发电机被拆除：清连接，0.2Hz 检查重试找其他发电机
	virtual void OnPowerGridLost() override;

	// 统一交互入口（主角 Interact 射线命中本板时调用，与气
	// 象站同签名；Interactor 传空按玩家 Pawn 算距离）。破损
	// 时广播 OnRepairRequested（有监听返回 true）；未破损时
	// 广播 OnOutputViewRequested 并带当刻出力摘要（有监听返
	// 回 true，集成方转 Toast）。超距返回 false；无监听返回
	// false 并置 GetLastInteractFeedback 失败文案（不假装已
	// 查看/已修理，同气象站口径）。
	UFUNCTION(BlueprintCallable, Category = "SolarPanel|Interact")
	bool Interact(AActor* Interactor);
	// HUD 交互提示文案（如「查看太阳能板（发电中 45W，已并
	// 网）」「太阳能板（夜间不发电）」「修理太阳能板（破损
	// 出力减半，耐久 40/200）」）；文案暂为中文直写，未接本
	// 地化表。纯读缓存出力，提示高频刷新零成本。
	UFUNCTION(BlueprintPure, Category = "SolarPanel|Interact")
	FText GetInteractPrompt() const;
	// 最近一次 Interact 的结果反馈文案（主角分支转 Toast）
	UFUNCTION(BlueprintPure, Category = "SolarPanel|Interact")
	FText GetLastInteractFeedback() const { return LastInteractFeedback; }
	// 出力摘要（Interact 查看委托带的文案：出力/并网/天气
	// 打折/破损减半原因一行说清，不编造）
	UFUNCTION(BlueprintPure, Category = "SolarPanel|Interact")
	FText GetOutputSummary() const;

	// ---- 出力与并网状态（纯读缓存/惰性判定）----
	// 板体是否破损（耐久 <= 破损线）：出力减半、交互走修理
	UFUNCTION(BlueprintPure, Category = "SolarPanel|Power")
	bool IsBroken() const;
	// 是否已并入某台发电机的电力账
	UFUNCTION(BlueprintPure, Category = "SolarPanel|Power")
	bool IsLinkedToGenerator() const { return LinkedGenerator.IsValid(); }
	// 立即现算出力并推给发电机（建造修理/外部伤害结算/读档
	// 恢复后集成方调用，不等下一拍 0.2Hz；未并网时顺带重试
	// 并网）。出力未变且已并网时零动作。
	UFUNCTION(BlueprintCallable, Category = "SolarPanel|Power")
	void RefreshOutputNow();
	// 并网到指定发电机（集成放置钩子可直接调；已并同一台
	// 视为刷新出力）。返回 false = 空指针/超距/正在销毁，
	// 未登记任何出力。耐久 0 也可并网（出力 0 占位，修理后
	// 出力自动恢复进账，不必重新找电网）。
	bool LinkToGenerator(ALDGenerator* Generator);
	// 找半径内最近发电机并网（BeginPlay/放置后/0.2Hz 检查
	// 调用）；已并网且连接有效时直接返回 true 不换台（防两
	// 台发电机之间来回跳账）。找不到返回 false，靠检查重试。
	bool TryLinkToNearestGenerator();
	// 预置块修理回耐久（建造组件扣料后调用，钳到上限）；
	// 返回实际回复量。修理后立即现算出力推账并标脏合并自
	// 动存。自建块走建造 RepairPiece 后经 SyncDurability 同
	// 步，不走这里（同气象站口径）。
	UFUNCTION(BlueprintCallable, Category = "SolarPanel|Power")
	float RepairSolarPanel(float Amount);
	// 建造系统耐久同步口（SetPieceHealth/SpawnActorFor 调用，
	// 同探照灯 SyncDurability 口径）：上限只升不降（熟练度增
	// 益不被钳回构造上限），同步后立即现算出力推账；耐久跨
	// 归零时广播 OnSolarPanelBroken 供建造记录镜像。
	void SyncDurability(float NewDurability, float DurabilityCeiling);
	// 拆除守卫：恒可拆（无内容物，拆除后出力经 EndPlay 注
	// 销退出电力账、负载按优先级重分配；CanDemolishPiece
	// 登记口径同气象站）
	UFUNCTION(BlueprintPure, Category = "SolarPanel")
	bool CanDemolish() const { return true; }

	// 存档导出/导入（结构口径见 FLDSolarPanelSaveData 注释，
	// v37）。ImportState 恢复预置块耐久（自建块以建造记录为
	// 准，见存档注释）、现算出力推账，但不广播查看/修理事
	// 件、不标脏（读档本身不该触发自动存）；SolarId 以本板
	// 配置/派生为准不被存档覆盖。须在 BeginPlay 之后调用
	// （占位视觉与并网在 BeginPlay 落地）。
	FLDSolarPanelSaveData ExportState() const;
	void ImportState(const FLDSolarPanelSaveData& Data);

private:
	// 0.2Hz 检查一拍：未并网重试并网 + 现算出力推账 + 指示
	// 灯档位翻转改色。无 Tick 的唯一常驻定时器。
	void OutputCheck();
	// 按当刻昼夜/天气/耐久现算出力（W）并更新缓存与状态档
	// 位；返回值是否与上次缓存不同（不同才推账/改灯）
	bool RecomputeOutput();
	// 日照系数 0~1：昼夜正弦曲线 x 天气打折（酸雨再压）；
	// OutReason 可选回填打折原因文案（摘要用，无打折为空）
	float ComputeSunlight01(FString* OutReason) const;
	// 占位拼装落地（BeginPlay 一次）：按共享布局表套引擎
	// Cube+染色；布局表首件 BasePlate 走继承 Mesh（同瞭望塔
	// Platform 口径，HasMesh 为真防建造组件套通用占位盒），
	// 蓝图指定正式网格时不覆盖
	void EnsureAssemblyVisuals();
	// 按发电状态档位刷指示灯颜色（发电绿/低出力琥珀/夜间
	// 或未并网暗灰/破损锈红；只在档位翻转时调用）
	void RefreshVisual();
	// 占位色写入（动态材质实例 Color/BaseColor/Tint 同名
	// 参数，与气象站占位色同口径；无 MID 时静默）
	void ApplyPlaceholderTint(UMaterialInstanceDynamic*& Mid,
		UStaticMeshComponent* MeshComp, const FLinearColor& Color);

	// 已并网的发电机（弱引用，拆除经 OnPowerGridLost 清账）
	TWeakObjectPtr<ALDGenerator> LinkedGenerator;
	// 当前出力缓存（W，0.2Hz 现算；GetSupplyWatts 读此值）
	float CurrentOutputWatts = 0.f;
	// 上次现算的日照打折原因（摘要文案用，如「雨天打折」）
	FString LastSunlightReason;
	// 发电状态档位（指示灯颜色口径：0 夜间/未并网暗灰、
	// 1 低出力琥珀、2 发电绿、3 破损锈红；-1 未定首刷）
	int32 LampState = -1;
	bool bEndingPlay = false;
	// 最近一次 Interact 反馈文案（主角分支转 Toast）
	FText LastInteractFeedback;
	// 拼装件组件（构造期按布局表建，顺序与布局表一致）与
	// 各自占位动态材质（Transient 防 GC，只建一次复用）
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

	FTimerHandle OutputTimer;
};

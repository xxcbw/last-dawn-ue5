#pragma once
#include "CoreMinimal.h"
#include "LDBuildPiece.h"
#include "Systems/LDItemTypes.h" // FLDItemAmount（建造造价静态表）
#include "World/LDGenerator.h" // ILDPowerStorage（并网储能接口，电力账权威在发电机）
#include "LDBatteryBank.generated.h"

class ALDBatteryBank;
class UBoxComponent;
class UMaterialInstanceDynamic;
class UStaticMeshComponent;

// 蓄电池组存档（纯数据，无 UObject 引用，与太阳能板
// FLDSolarPanelSaveData 同口径）。已接入存档 v38：
// FLDWorldSaveData.BatteryBanks，存档时全图收集 ExportState
// （按 BatteryId 去重只捕获第一座），读档仅当
// LoadedSaveVersion >= 38 才在建造重生后按 BatteryId 对号
// ImportState（<38 整段跳过、蓄电池组保持关卡/建造初始
// 状态，不拿默认值覆盖活电量）。BatteryId 唯一标记：关卡
// 预置填 BatteryBank_Camp_01；玩家自建件 BeginPlay 按落点
// 派生 BatteryBank_Built_<X>_<Y>（同太阳能板口径，同落点
// 叠放撞 Id 只捕获第一座）。Location/Yaw/Health 与建造记录
// 有重叠：自建座位置/朝向/耐久以建造记录为准（ImportState
// 不传送不转身、只校验落点偏差并打 Warning，Health 仅在
// >=0 时钳制恢复，预置座无建造记录时靠它恢复破损状态）；
// StoredWh 是本系统独有状态（-1 = 未知不恢复，导出时写当
// 刻电量，0 是合法空电）；充/放电功率与并网连接不存档，
// 读档后由发电机结算按当刻电网盈余/缺口现算（同围栏通电
// 状态不存档口径）。离线不结算：存的是电量本身，读档后从
// 原值继续充放。
USTRUCT(BlueprintType)
struct LASTDAWN_API FLDBatteryBankSaveData
{
	GENERATED_BODY()
	UPROPERTY() FName BatteryId = NAME_None;
	// 落点（校验/对号兜底用，ImportState 不据此传送，见上）
	UPROPERTY() FVector Location = FVector::ZeroVector;
	// 朝向 Yaw（度，校验/对号兜底用，不据此转身，见上）
	UPROPERTY() float Yaw = 0.f;
	// 耐久（-1 = 未知不恢复；导出时写当刻 Health）
	UPROPERTY() float Health = -1.f;
	// 存电量（Wh，游戏时钟口径见类注释；-1 = 未知不恢复）
	UPROPERTY() float StoredWh = -1.f;
};

// 查看电量请求：玩家交互且柜体未破损（耐久 > 破损线）时
// 广播，集成方（主角 Interact 分支先绑本委托）把 Summary
// 转既有单槽 Toast（Normal 级、不弹窗）；本类只提供数据
// 口、不做 UI。未绑定监听时 Interact 返回 false 并置失败
// 反馈文案（同太阳能板口径），不假装已查看。
DECLARE_DYNAMIC_MULTICAST_DELEGATE_ThreeParams(FOnLDBatteryBankChargeViewRequested, ALDBatteryBank*, Bank, AActor*, Interactor, FText, Summary);
// 修理请求：柜体破损（耐久 <= BrokenHealthFraction*上限，
// 充放率减半；耐久 0 充放全停、电量保留）时玩家交互广
// 播，建造组件绑定处理（自建座走 RepairPiece、预置座按
// BatteryBank 构件定义同一造价公式扣料后 RepairBatteryBank
// 回满，材料不足 Toast 说明、不假成功；同太阳能板口径）。
// 未绑定监听时 Interact 返回 false 并置失败反馈文案。
DECLARE_DYNAMIC_MULTICAST_DELEGATE_TwoParams(FOnLDBatteryBankRepairRequested, ALDBatteryBank*, Bank, AActor*, Interactor);
// 柜体损坏（耐久归零）：建造组件听这个把 Actor 耐久镜像
// 回建造记录（预置座无记录忽略，同太阳能板口径）。
DECLARE_DYNAMIC_MULTICAST_DELEGATE_OneParam(FOnLDBatteryBankBroken, ALDBatteryBank*, Bank);

// ============================================================================
// 蓄电池组（营地储能，v38 并网批；末世生存对标《明日之
// 后》式营地电力，只借玩法不抄素材）
// - 并网不另起账：本类实现 ILDPowerStorage，向半径内最近的
//   ALDGenerator 注册储能；电力账权威仍是发电机（见
//   LDGenerator.h ILDPowerStorage 注释与 SettleBatteryStorage）。
//   充电只吃电网盈余（基础供电 = 发电机运转容量 + 太阳能
//   出力 > 全部用电需求时，盈余按充率上限入柜，优先级恒
//   低于一切用电设备，不与围栏抢电）；放电只补缺口（需求
//   > 基础供电时按放率上限补进总供电，用电设备照旧按优
//   先级贪心分配，设备不感知电来自油/太阳/蓄电池）。白天
//   太阳能盈余存电、夜里停机静默放电带围栏（免噪音省油），
//   是本系统的核心取舍。未找到发电机（未并网）时既不充
//   也不放、提示文案明说「未并网」，不假装在工作；先建柜
//   后建发电机靠 0.2Hz 检查自动并网。电缆距离上限与用电
//   件/太阳能板一致 3000cm。
// - 恒等回归：无蓄电池组注册时发电机结算不跑、充/放电恒
//   0，总供电/分配/耗油负载/提示文案与 v37 逐值不变（见
//   LDGenerator 注释）；本类不改任何既有设备的功率/优先级。
// - 容量与功率（游戏时钟 Wh 口径）：CapacityWh=600Wh。
//   换算基准：昼夜 DayLengthSeconds=1200 真实秒 = 24 游戏
//   小时，即 1 游戏小时 = 50 真实秒，电量按 W x 游戏小时
//   累计（发电机结算 dt 真实秒 x 24/1200 = 游戏小时）。
//   满电以放率上限 100W 放 6 游戏小时（300 真实秒）、以
//   2 段围栏 60W 放 10 游戏小时（一夜 11 游戏小时差一
//   截，须留余量或第二座/烧油补）；太阳能正午峰值 60W、
//   全天毛发电约 500Wh 量级（正弦曲线积分，扣白天负载/
//   天气打折后更少），一座柜约吃掉一晴天的大部分盈余，
//   不替代发电机守夜。充率上限 80W（发电机 100W 容量下
//   空载盈余也只吃 80，留余量给突发负载）、放率上限
//   100W（一座柜顶一台发电机容量，超载缺口更大时仍按
//   优先级断电，不假装全保）。骨架值待真机回校。
// - 造价（建造表 BatteryBank 行引用 BuildCosts 防漂移）：
//   电子元件 ElectronicParts x2（充放电控制/逆变核心，物
//   品表已有）+ 废铁 Scrap x8（柜体/电极板）+ 木板
//   Plank x4（底座/隔板），耐久 220（略高于太阳能板/
//   气象站 200：铁柜更抗造）。营地至多 2 座（守卫见
//   CanBuildBatteryBank，建造 CanPlace/面板执行）：2 座满
//   电 1200Wh 已可整夜静默带 2 段围栏+探照灯（75W x 11
//   游戏小时 = 825Wh），再多座会把「烧油守夜 vs 存电守
//   夜」的取舍冲没；破损/空电座仍占名额（先修理/拆除，
//   同气象站至多一座口径）。
// - 破损：耐久 <= 上限 30% 充/放率减半、交互走修理请求；
//   耐久 0 充放全停但电量保留（修好接着用，不清零惩罚）。
// - 手机架构：不开 Tick。0.2Hz 定时器只做未并网重试找发
//   电机 + 电量指示条/指示灯档位刷新（档位没翻转零材质
//   写入）；充放结算在发电机侧 0.2Hz（有柜才跑、无柜零
//   开销）。占位拼装基础形染色（铁柜/柜门/散热栅/四格电
//   量指示条/正负端子/指示灯，灰黄锈色+橄榄绿低饱和末
//   世色，绝不白膜），全不投阴影、无碰撞（HitBox 除
//   外），默认均衡档零常驻负载。ghost 预览按
//   GetPlaceholderPartLayouts 共享布局表拼实形，本体拼装
//   与预览同表。横屏全屏、战斗按钮常驻、物品栏布局本类
//   不碰；无弹窗、静默降级不涉及表现层。
// - 交互命名与主角对齐：主角 ALDPlayerCharacter::Interact()
//   射线命中 HitBox（Visibility 通道）后调本类 Interact，
//   与太阳能板同签名同口径（未破损查看电量、破损修理）。
// ⚠️ 未编译验证（本机无 UE 环境），数值均为骨架值待真机手玩调。
// ============================================================================
UCLASS(Blueprintable)
class LASTDAWN_API ALDBatteryBank : public ALDBuildPiece, public ILDPowerStorage
{
	GENERATED_BODY()
public:
	ALDBatteryBank();
	virtual void BeginPlay() override;
	virtual void EndPlay(const EEndPlayReason::Type EndPlayReason) override;

	// 建造构件 Id（ULDBuildingComponent::DefaultDefs
	// BatteryBank 行行名，同太阳能板 BuildPieceId 口径）
	static const FName BuildPieceId;
	// 建造耐久（与构造 MaxHealth、建造表行耐久三处一致）
	static constexpr float BuildMaxHealth = 220.f;
	// 营地至多座数（理由见类注释造价段）
	static constexpr int32 MaxBatteryBanks = 2;
	// 建造造价静态表（电子元件 2 + 废铁 8 + 木板 4，理由
	// 见类注释；建造表行直接引用本表防两处漂移）
	static TArray<FLDItemAmount> BuildCosts();
	// ghost 多件实形布局表（本体拼装同表，见类注释手机架构）
	static const TArray<FLDPreviewPartLayout>& GetPlaceholderPartLayouts();
	// 营地至多 2 座静态守卫查询口（建造 CanPlace/建造面板
	// 执行）：全图现存蓄电池组（预置+自建、破损/空电全计，
	// 正在销毁的不计）< MaxBatteryBanks 才可再建。
	static bool CanBuildBatteryBank(const UObject* WorldContext);
	// 全图现存蓄电池组座数（守卫/面板文案用，口径同上）
	static int32 CountBatteryBanks(const UObject* WorldContext);

	// 交互/阻挡盒：Visibility 供 Interact 射线命中、Pawn 防穿柜体
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "BatteryBank")
	UBoxComponent* HitBox = nullptr;

	// 存档对号标记：关卡预置填唯一值（BatteryBank_Camp_01）；
	// 留空则 BeginPlay 按落点坐标派生（自建件口径，见存档注释）
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "BatteryBank")
	FName BatteryId = NAME_None;
	// 交互半径（cm，与主角 InteractRange 350、太阳能板对齐）
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "BatteryBank",
		meta = (ClampMin = "0.0"))
	float InteractRange = 350.f;
	// 容量（Wh，游戏时钟口径见类注释）：600Wh 满电 100W
	// 放 6 游戏小时、60W 放 10 游戏小时，骨架值待真机回校
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "BatteryBank|Power",
		meta = (ClampMin = "1.0"))
	float CapacityWh = 600.f;
	// 开局预置电量（Wh）：营地预置座可填半电兼教学，自建
	// 座 0 靠盈余充电（不白送电）；读档后以存档为准不重刷
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "BatteryBank|Power",
		meta = (ClampMin = "0.0"))
	float InitialStoredWh = 0.f;
	// 充电功率上限（W）：只吃电网盈余且不超此值（见类注释）
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "BatteryBank|Power",
		meta = (ClampMin = "0.0"))
	float MaxChargeWatts = 80.f;
	// 放电功率上限（W）：只补电网缺口且不超此值（见类注释）
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "BatteryBank|Power",
		meta = (ClampMin = "0.0"))
	float MaxDischargeWatts = 100.f;
	// 破损阈值（耐久比例）：<= 本值充/放率减半、交互走修理
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "BatteryBank",
		meta = (ClampMin = "0.0", ClampMax = "1.0"))
	float BrokenHealthFraction = 0.3f;
	// 并网搜索半径（cm）：与发电机 MaxCableDistance/太阳能
	// 板 LinkSearchRadius 对齐 3000，超距不并网
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "BatteryBank|Power",
		meta = (ClampMin = "0.0"))
	float LinkSearchRadius = 3000.f;

	UPROPERTY(BlueprintAssignable, Category = "BatteryBank")
	FOnLDBatteryBankChargeViewRequested OnChargeViewRequested;
	UPROPERTY(BlueprintAssignable, Category = "BatteryBank")
	FOnLDBatteryBankRepairRequested OnRepairRequested;
	UPROPERTY(BlueprintAssignable, Category = "BatteryBank")
	FOnLDBatteryBankBroken OnBatteryBankBroken;

	// ---- ILDPowerStorage（并网储能口，账在发电机侧）----
	virtual float GetStoredEnergyWh() const override { return StoredWh; }
	virtual float GetCapacityWh() const override
	{
		return FMath::Max(CapacityWh, 1.f);
	}
	// 有效充/放率上限（破损减半、耐久 0 为 0，见类注释）
	virtual float GetEffectiveMaxChargeWatts() const override;
	virtual float GetEffectiveMaxDischargeWatts() const override;
	// 电量增减落账（发电机结算调用）：钳到 [0, 容量]，返回
	// 实际增减 Wh（充电为正、放电为负）；指示条档位翻转时
	// 刷视觉。不标脏：连续充放每 5 秒都在变，标脏会让自
	// 动存高频写盘（同发电机连续耗油口径），靠下一次存档
	// 捕获当刻电量。
	virtual float ApplyStorageDeltaWh(float DeltaWh) override;
	// 充/放电功率变化通知（发电机结算调用，两者至多一个
	// >0）：缓存供提示文案/指示灯读，档位翻转才刷视觉
	virtual void OnStorageFlowChanged(float ChargeWatts, float DischargeWatts) override;
	// 所并网发电机被拆除：清连接与充放缓存，0.2Hz 检查重
	// 试找其他发电机；电量保留不丢
	virtual void OnPowerGridLost() override;

	// 统一交互入口（主角 Interact 射线命中本柜时调用，与太
	// 阳能板同签名；Interactor 传空按玩家 Pawn 算距离）。
	// 破损时广播 OnRepairRequested（有监听返回 true）；未破
	// 损时广播 OnChargeViewRequested 并带当刻电量摘要（有
	// 监听返回 true，集成方转 Toast）。超距返回 false；无
	// 监听返回 false 并置 GetLastInteractFeedback 失败文案
	// （不假装已查看/已修理，同太阳能板口径）。
	UFUNCTION(BlueprintCallable, Category = "BatteryBank|Interact")
	bool Interact(AActor* Interactor);
	// HUD 交互提示文案（如「查看蓄电池组（电量 62%，充电
	// 中 +45W）」「查看蓄电池组（电量 30%，放电中 60W）」
	// 「修理蓄电池组（破损充放减半，耐久 40/220）」）；文
	// 案暂为中文直写，未接本地化表。纯读缓存，提示高频刷
	// 新零成本。
	UFUNCTION(BlueprintPure, Category = "BatteryBank|Interact")
	FText GetInteractPrompt() const;
	// 最近一次 Interact 的结果反馈文案（主角分支转 Toast）
	UFUNCTION(BlueprintPure, Category = "BatteryBank|Interact")
	FText GetLastInteractFeedback() const { return LastInteractFeedback; }
	// 电量摘要（Interact 查看委托带的文案：电量 %/Wh、充
	// 放状态与功率、未并网/满电/空电原因、按当刻功率估的
	// 充满/放空游戏小时，一行说清不编造）
	UFUNCTION(BlueprintPure, Category = "BatteryBank|Interact")
	FText GetChargeSummary() const;

	// ---- 电量与并网状态（纯读缓存/惰性判定）----
	// 电量比例 0~1（指示条/HUD/提示共用口径）
	UFUNCTION(BlueprintPure, Category = "BatteryBank|Power")
	float GetCharge01() const
	{
		return FMath::Clamp(StoredWh / GetCapacityWh(), 0.f, 1.f);
	}
	// 电量百分比 0~100（整数，向下取整不虚报满电）
	UFUNCTION(BlueprintPure, Category = "BatteryBank|Power")
	int32 GetChargePercent() const
	{
		return FMath::FloorToInt(GetCharge01() * 100.f);
	}
	// 当刻充电/放电功率（W，发电机结算缓存；至多一个 >0）
	UFUNCTION(BlueprintPure, Category = "BatteryBank|Power")
	float GetChargeWatts() const { return CurrentChargeWatts; }
	UFUNCTION(BlueprintPure, Category = "BatteryBank|Power")
	float GetDischargeWatts() const { return CurrentDischargeWatts; }
	// 柜体是否破损（耐久 <= 破损线）：充放减半、交互走修理
	UFUNCTION(BlueprintPure, Category = "BatteryBank|Power")
	bool IsBroken() const;
	// 是否已并入某台发电机的电力账
	UFUNCTION(BlueprintPure, Category = "BatteryBank|Power")
	bool IsLinkedToGenerator() const { return LinkedGenerator.IsValid(); }
	// 立即重试并网并请发电机结算一次（建造修理/外部伤害
	// 结算/读档恢复后调用，不等下一拍 0.2Hz；已并网时只
	// 结算，充放按当刻盈余/缺口与有效率上限重算）
	UFUNCTION(BlueprintCallable, Category = "BatteryBank|Power")
	void RefreshLinkNow();
	// 并网到指定发电机（集成放置钩子可直接调；已并同一台
	// 视为请其结算一次）。返回 false = 空指针/超距/正在销
	// 毁，未登记任何储能。耐久 0 也可并网（充放率 0 占
	// 位，修理后自动恢复充放，不必重新找电网）。
	bool LinkToGenerator(ALDGenerator* Generator);
	// 找半径内最近发电机并网（BeginPlay/放置后/0.2Hz 检查
	// 调用）；已并网且连接有效时直接返回 true 不换台（防两
	// 台发电机之间来回跳账）。找不到返回 false，靠检查重试。
	bool TryLinkToNearestGenerator();
	// 预置座修理回耐久（建造组件扣料后调用，钳到上限）；
	// 返回实际回复量。修理后立即请发电机结算（充放率恢
	// 复）并标脏合并自动存。自建座走建造 RepairPiece 后经
	// SyncDurability 同步，不走这里（同太阳能板口径）。
	UFUNCTION(BlueprintCallable, Category = "BatteryBank|Power")
	float RepairBatteryBank(float Amount);
	// 建造系统耐久同步口（SetPieceHealth/SpawnActorFor 调
	// 用，同太阳能板 SyncDurability 口径）：上限只升不降
	// （熟练度增益不被钳回构造上限），同步后立即请发电机
	// 结算（跨破损线充放率跟上账面）；耐久跨归零时广播
	// OnBatteryBankBroken 供建造记录镜像。
	void SyncDurability(float NewDurability, float DurabilityCeiling);
	// 拆除守卫：恒可拆（无物品内容物，存电随柜拆除消失、
	// 不返还防复制；拆除后充放经 EndPlay 注销退出电力
	// 账，负载按优先级重分配；CanDemolishPiece 登记口径
	// 同太阳能板）
	UFUNCTION(BlueprintPure, Category = "BatteryBank")
	bool CanDemolish() const { return true; }

	// 存档导出/导入（结构口径见 FLDBatteryBankSaveData 注
	// 释，v38）。ImportState 恢复电量与预置座耐久（自建座
	// 以建造记录为准，见存档注释）、请发电机结算，但不广
	// 播查看/修理事件、不标脏（读档本身不该触发自动存）；
	// BatteryId 以本柜配置/派生为准不被存档覆盖。须在
	// BeginPlay 之后调用（占位视觉与并网在 BeginPlay 落地）。
	FLDBatteryBankSaveData ExportState() const;
	void ImportState(const FLDBatteryBankSaveData& Data);

private:
	// 0.2Hz 检查一拍：未并网重试并网 + 指示条/指示灯档位
	// 刷新。无 Tick 的唯一常驻定时器。
	void LinkCheck();
	// 占位拼装落地（BeginPlay 一次）：按共享布局表套引擎
	// Cube+染色；布局表首件 BasePlinth 走继承 Mesh（同太
	// 阳能板 BasePlate 口径，HasMesh 为真防建造组件套通用
	// 占位盒），蓝图指定正式网格时不覆盖
	void EnsureAssemblyVisuals();
	// 按电量格数+充放状态档位刷指示条/指示灯颜色（只在档
	// 位翻转时调用，见 cpp 档位定义）
	void RefreshVisual();
	// 占位色写入（动态材质实例 Color/BaseColor/Tint 同名
	// 参数，与太阳能板占位色同口径；无 MID 时静默）
	void ApplyPlaceholderTint(UMaterialInstanceDynamic*& Mid,
		UStaticMeshComponent* MeshComp, const FLinearColor& Color);

	// 已并网的发电机（弱引用，拆除经 OnPowerGridLost 清账）
	TWeakObjectPtr<ALDGenerator> LinkedGenerator;
	// 存电量（Wh，BeginPlay 按 InitialStoredWh 落地、结算
	// 增减、存档恢复覆盖）
	float StoredWh = 0.f;
	// 当刻充/放电功率缓存（W，发电机结算通知；至多一个 >0）
	float CurrentChargeWatts = 0.f;
	float CurrentDischargeWatts = 0.f;
	// 视觉档位缓存（指示条点亮格数 0~4 + 状态档：0 未并
	// 网/待机暗灰、1 充电琥珀、2 放电绿、3 破损锈红；
	// -1 未定首刷）
	int32 LitSegments = -1;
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
	// 四格电量指示条组件下标（拼装件中单列，档位改色用）
	TArray<int32> SegmentPartIndices;
	// 指示灯组件（拼装件中单列指针，状态改色用）与其实体
	// 材质在 AssemblyTints 中的下标
	UStaticMeshComponent* LampMesh = nullptr;
	int32 LampTintIndex = INDEX_NONE;

	FTimerHandle LinkTimer;
};

#pragma once
#include "CoreMinimal.h"
#include "LDBuildPiece.h"
#include "TimerManager.h"
#include "World/LDGenerator.h" // ILDPowerConsumer 用电接口
#include "LDAutoTurret.generated.h"

class UBoxComponent;
class USceneComponent;
class UStaticMeshComponent;
class UMaterialInstanceDynamic;
class ALDAutoTurret;
class ALDGenerator;

// 自动弩塔存档（纯数据，与 FLDElectricFenceState 同口径）。
// ⚠️ 尚未接入存档系统：另一线可能升 v18，本批不升版本号、不动
// LDSystemSaveData/LDSaveSubsystem，只留 Export/Import 集成点。
// 集成时照电网围栏 v17 做法：FLDWorldSaveData 加
// TArray<FLDAutoTurretState> AutoTurrets，存档全图收集
// ExportState、读档按 TurretId 对号 ImportState，旧档整段跳过。
// 在此之前：自建塔耐久靠建造记录 Health 镜像持久化（建造组件
// BindAutoTurret 绑 OnDurabilityChanged 镜像，同围栏/陷阱）；
// 弹仓 Ammo 未持久化，读档重建/重进关卡回 InitialAmmo（预置塔
// 耐久同样不恢复，待 v18 集成）。TurretId 关卡预置填唯一值
// （Turret_Camp_01），留空 BeginPlay 按落点坐标派生
// AutoTurret_Built_<X>_<Y>。通电状态不存档：读档后重新向发电
// 机注册、由发电机分配决定（同围栏口径）。
USTRUCT(BlueprintType)
struct LASTDAWN_API FLDAutoTurretState
{
	GENERATED_BODY()
	UPROPERTY() FName TurretId = NAME_None;
	// 剩余耐久（即 Actor Health；<=0 为已损坏失效）
	UPROPERTY() float Durability = 0.f;
	// 耐久上限（即 Actor MaxHealth，含建造熟练度增益抬升后的
	// 值，同电网围栏口径）：增益塔受损到基础上限以下再读档
	// 也不丢上限。旧档无此字段 = 0，ImportState 按「不抬升」
	// 处理、再以 Durability 本身兜底抬升。
	UPROPERTY() float MaxDurability = 0.f;
	// 弹仓剩余弩箭（支，0..MaxAmmo）
	UPROPERTY() int32 Ammo = 0;
};

// 耐久变化（每射一箭广播一次，Delta 为本箭损耗）：集成方据此
// 同步建造记录 Health；塔已自行扣过 Health，不要再调
// DamagePiece 同额扣一次（同电网围栏/尖刺陷阱口径）。
DECLARE_DYNAMIC_MULTICAST_DELEGATE_ThreeParams(FOnLDAutoTurretDurabilityChanged,
	ALDAutoTurret*, Turret, float, NewDurability, float, Delta);
// 耐久耗尽损坏（断电注销、停转，只剩物理阻挡；修理回耐久后
// 自动重新注册通电）
DECLARE_DYNAMIC_MULTICAST_DELEGATE_OneParam(FOnLDAutoTurretBroken, ALDAutoTurret*, Turret);
// 玩家交互请求修理：本类不碰背包，由 ULDBuildingComponent 绑定
// 处理（同电网围栏 OnRepairRequested 口径，建造组件已绑定）
DECLARE_DYNAMIC_MULTICAST_DELEGATE_TwoParams(FOnLDAutoTurretRepairRequested,
	ALDAutoTurret*, Turret, AActor*, Interactor);
// 玩家交互请求装填：本类不碰背包，由建造组件绑定处理——按
// GetAmmoSpace() 从背包扣现有物品 Ammo_Arrow（箭矢，与弓共用
// 同一物品表条目，不另造弩箭物品）后调 LoadAmmo。弹仓与背包
// 分开记账：射箭只扣弹仓，装填才扣背包，避免塔在玩家不在场
// 时隔空吃背包箭矢。
DECLARE_DYNAMIC_MULTICAST_DELEGATE_TwoParams(FOnLDAutoTurretReloadRequested,
	ALDAutoTurret*, Turret, AActor*, Interactor);
// 通电状态变化（蓝图接音效/粒子/UI 提示）：含超载被断电、发电
// 机停机/没油、恢复供电。只在真翻转时广播，不每拍重复。
DECLARE_DYNAMIC_MULTICAST_DELEGATE_TwoParams(FOnLDAutoTurretPowerChanged,
	ALDAutoTurret*, Turret, bool, bPowered);
// 射出一箭（音效/弩弦动画接这里；曳光已由本类内部组件池
// 表现，见 ShowTracer）：Target 为本箭目标，命中结算已在广播
// 前完成；弹药/耐久已扣。
DECLARE_DYNAMIC_MULTICAST_DELEGATE_TwoParams(FOnLDAutoTurretFired,
	ALDAutoTurret*, Turret, AActor*, Target);

// ============================================================================
// 自动弩塔（营地防御构件，电力系统第二个用电设备；末世生存对标
// 《明日之后》营地防御，只借玩法不抄素材）
// - 玩法：通电+有箭+未损坏时自动索敌射击。索敌只认
//   ALDInfectedCharacter（含 Boss 子类）：玩家/营地 NPC/野生动
//   物/伙伴犬/游商一律不打（类型过滤，不靠阵营标记猜）。射程
//   18m、须有视线（Visibility 射线，墙后不隔墙射）；目标选择
//   以最近为主、残血略优先（评分见 ScanForTarget）。每箭消耗
//   弹仓 1 支箭+少量耐久；弹仓靠玩家交互装填背包 Ammo_Arrow
//   （现有物品表箭矢，与弓共用，不另造物品）。断电（发电机停
//   机/没油/超载被断/未连发电机）/没箭/损坏时停转不射，提示
//   文案明说原因，不假装在工作。
// - 电力真实分配：功率占用 40W、优先级 90（防御档、略低于电网
//   围栏 100：超载时先保贴身防线围栏、弩塔先断，见
//   ILDPowerConsumer 分档约定）。营地预置账：100W 发电机带
//   2 段围栏（60W）+1 座弩塔（40W）恰满载，再加任何用电设备
//   必有一台被断——这是有意的取舍压力，不是配错。BeginPlay
//   向 LinkSearchRadius 内最近发电机注册（弱引用）；未找到/发
//   电机被拆时 5 秒一拍重试重连（同围栏）。损坏时主动注销释放
//   40W，修理后重新注册。
// - 伤害走现有口径：组装 FLDDamageInfo（DamageType=Arrow，吃箭
//   矢抗性）交目标 ULDDamageReceiverComponent::ApplyDamageInfo
//   （吃弱点/硬直/死亡掉落），无受击组件走静态直扣兜底
//   ApplyDamageWithoutReceiver（照抄电网围栏）。命中即时结算
//   （弩箭高速，不生成投射物 Actor，省对象池/碰撞开销；射击
//   表现靠内部固定上限曳光组件池，见 ShowTracer，音效接
//   OnFired）。Instigator=塔自身，塔射死的
//   不计玩家参与任务击杀（同陷阱/围栏；玩家打过再被塔补刀的
//   参与窗口口径在感染者侧，不受影响）。
// - 手机架构：不开 Tick，全定时器驱动。索敌扫描默认 1Hz 一拍
//   （通电+有箭才跑；多塔同屏按在册塔数降频+按落点错峰首拍，
//   见 EffectiveScanInterval）；有目标时才跑 10Hz 瞄准定时器
//   限速转头+到射速且对准才射，目标丢失/断电/没箭即停；未连
//   发电机时才跑 5 秒重连定时器。对象池怪失效安全：目标弱引
//   用+每拍校验存活/射程/视线，回收复活的怪血量回满会被当新
//   目标重新评估，不打尸体不打已回收体。占位视觉基础形拼装染
//   色非白膜（底座/支柱/转头弩身/弩臂/待发箭/指示灯/弹药箱），
//   全部无碰撞不投阴影（阻挡/交互靠 HitBox），默认均衡档零额
//   外阴影开销；指示灯随通电/没箭状态变色，只在状态翻转时刷。
// - 建造接线：继承 ALDBuildPiece，建造构件表 AutoTurret 行
//   （木板 6+废铁 8+纤维 2、耐久 220）PieceClass 显式指本类
//   C++ 路径（同 ElectricFence 口径）；ghost 预览仍是基类占
//   位盒。耐久即继承的 Health/MaxHealth。关卡预置 1 座于营地
//   南门内侧（create_main_level.py AUTO_TURRET_PLACEMENTS）。
// - 存档集成状态见 FLDAutoTurretState 注释（未升版本，待 v18 线
//   接入；本批只做 Export/Import+建造记录耐久镜像）。
// ⚠️ 未编译验证（本机无 UE 环境），数值均为骨架值待真机手玩调。
// ============================================================================
UCLASS(Blueprintable)
class LASTDAWN_API ALDAutoTurret : public ALDBuildPiece, public ILDPowerConsumer
{
	GENERATED_BODY()
public:
	ALDAutoTurret();
	virtual void BeginPlay() override;
	virtual void EndPlay(const EEndPlayReason::Type EndPlayReason) override;

	// 支柱/弹药箱：基础形拼装染色常驻（底座走继承 Mesh）
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "AutoTurret")
	UStaticMeshComponent* PedestalMesh = nullptr;
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "AutoTurret")
	UStaticMeshComponent* AmmoCrateMesh = nullptr;
	// 转头两轴：YawPivot 水平转向、PitchPivot 俯仰（瞄准定时器
	// 限速驱动，见 AimTick）；弩身/弩臂/待发箭挂 PitchPivot
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "AutoTurret")
	USceneComponent* YawPivot = nullptr;
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "AutoTurret")
	USceneComponent* PitchPivot = nullptr;
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "AutoTurret")
	UStaticMeshComponent* BodyMesh = nullptr;
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "AutoTurret")
	UStaticMeshComponent* ArmMeshL = nullptr;
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "AutoTurret")
	UStaticMeshComponent* ArmMeshR = nullptr;
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "AutoTurret")
	UStaticMeshComponent* BoltMesh = nullptr;
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "AutoTurret")
	UStaticMeshComponent* LampMesh = nullptr;
	// 阻挡/交互盒：Visibility 供 Interact 射线命中、Pawn 防穿；
	// 不挡战斗射线（塔不是掩体，同收集器/围栏口径）
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "AutoTurret")
	UBoxComponent* HitBox = nullptr;

	// 存档对号标记：关卡预置填唯一值；留空按落点坐标派生
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "AutoTurret")
	FName TurretId = NAME_None;
	// 交互距离（cm，与围栏/收集器 350 对齐）
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "AutoTurret",
		meta = (ClampMin = "0.0"))
	float InteractRange = 350.f;

	// 功率占用（W）：40W/座，见类注释营地满载账
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "AutoTurret|Power",
		meta = (ClampMin = "0.0"))
	float PowerDrawWatts = 40.f;
	// 供电优先级：90 = 防御档、低于电网围栏 100（超载先断弩塔）
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "AutoTurret|Power")
	int32 PowerPriority = 90;
	// 找发电机的搜索半径（cm）：与发电机 MaxCableDistance 对齐
	// 3000；两者取小生效（注册时发电机再校验一次电缆距离）
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "AutoTurret|Power",
		meta = (ClampMin = "0.0"))
	float LinkSearchRadius = 3000.f;
	// 未连发电机时是否 5 秒一拍自动重试（同围栏口径）
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "AutoTurret|Power")
	bool bAutoLinkRetry = true;

	// 射程（cm）：1800 = 18m，守南门可覆盖门外来路一段
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "AutoTurret|Combat",
		meta = (ClampMin = "0.0"))
	float RangeCm = 1800.f;
	// 每箭伤害（骨架值：射速约 0.83 箭/秒约 18 DPS，高于电网围
	// 栏 12 DPS——弩塔要电+箭双消耗，回报须更高；普通感染者
	// 血量定版后回校箭数/伤害）
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "AutoTurret|Combat",
		meta = (ClampMin = "0.0"))
	float DamagePerBolt = 22.f;
	// 射击间隔（秒）：两箭最小间隔，转头对准后才射（实际射速
	// 还受转向速度限制，目标横移快时打折，属设计内）
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "AutoTurret|Combat",
		meta = (ClampMin = "0.2"))
	float FireIntervalSeconds = 1.2f;
	// 每箭硬直累积（10：受击组件默认阈值 30，三箭打出硬直；
	// 弱于围栏电击 18，弩塔靠伤害不靠僵直）
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "AutoTurret|Combat",
		meta = (ClampMin = "0.0"))
	float StaggerPowerPerBolt = 10.f;
	// 每箭击退冲量（cm/s 量级，沿射向水平推出；小击退防把怪
	// 推出射程/推离防线）
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "AutoTurret|Combat",
		meta = (ClampMin = "0.0"))
	float KnockbackPerBolt = 60.f;
	// 转头速度（度/秒）：90 度/秒转半圈 2 秒，侧翼来怪有反应
	// 窗口，不做瞬间锁头
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "AutoTurret|Combat",
		meta = (ClampMin = "1.0"))
	float TurnRateDegPerSec = 90.f;
	// 索敌扫描间隔（秒）：默认 1 秒 = 1Hz；多塔同屏自动降频
	// （见 EffectiveScanInterval），均衡档保帧
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "AutoTurret|Combat",
		meta = (ClampMin = "0.5", ClampMax = "4.0"))
	float ScanIntervalSeconds = 1.f;
	// 每射一箭损耗的耐久（满耐久 220 约可射 550 箭，夜袭一晚
	// 消耗明显，须修理维护；同围栏逐跳损耗口径）
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "AutoTurret|Combat",
		meta = (ClampMin = "0.0"))
	float DurabilityLossPerBolt = 0.4f;

	// 弹仓容量（支）：60 支装满够守一夜大半，逼玩家战前备箭
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "AutoTurret|Ammo",
		meta = (ClampMin = "1"))
	int32 MaxAmmo = 60;
	// 开局/新建时弹仓预置箭数：预置塔兼教学（开电即能射、射完
	// 学装填）；自建塔同样给此数（存档未接入弹仓前重建会重置，
	// 见存档结构注释，集成 v18 后以存档为准）
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "AutoTurret|Ammo",
		meta = (ClampMin = "0"))
	int32 InitialAmmo = 20;

	UPROPERTY(BlueprintAssignable, Category = "AutoTurret")
	FOnLDAutoTurretDurabilityChanged OnDurabilityChanged;
	UPROPERTY(BlueprintAssignable, Category = "AutoTurret")
	FOnLDAutoTurretBroken OnTurretBroken;
	UPROPERTY(BlueprintAssignable, Category = "AutoTurret")
	FOnLDAutoTurretRepairRequested OnRepairRequested;
	UPROPERTY(BlueprintAssignable, Category = "AutoTurret")
	FOnLDAutoTurretReloadRequested OnReloadRequested;
	UPROPERTY(BlueprintAssignable, Category = "AutoTurret")
	FOnLDAutoTurretPowerChanged OnPowerChanged;
	UPROPERTY(BlueprintAssignable, Category = "AutoTurret")
	FOnLDAutoTurretFired OnFired;

	// 统一交互入口（主角 Interact 射线命中时调用，同围栏签名）：
	// 单一交互键分发——损坏先修理、没箭先装填、耐久未满修理、
	// 弹仓未满装填；对应委托无监听时不做免费修理/装填返回
	// false（本类不碰背包），状态看 GetInteractPrompt。
	UFUNCTION(BlueprintCallable, Category = "AutoTurret|Interact")
	bool Interact(AActor* Interactor);
	UFUNCTION(BlueprintPure, Category = "AutoTurret|Interact")
	FText GetInteractPrompt() const;

	// 修理：回 Amount 耐久（钳到 MaxHealth），返回修理后耐久；
	// 损坏状态修到 >0 自动重新向发电机注册并恢复索敌（可能仍
	// 因超载/停机断电，IsPowered 查真实状态）。材料扣除由建造
	// 组件在修理委托处理里先扣，本函数只回耐久。
	UFUNCTION(BlueprintCallable, Category = "AutoTurret")
	float RepairTurret(float Amount);
	// 建造系统耐久同步口：外部（建造修理/承伤）改耐久时走这里，
	// 同步 Health 并按损坏状态注册/注销电力+启停索敌；不广播
	// 耐久事件、不标脏（调用方负责），避免与 OnDurabilityChanged
	// 镜像回路互相触发（同电网围栏 SyncDurability 口径）。
	// DurabilityCeiling 为含熟练度增益的耐久上限绝对值：
	// MaxHealth 只升不降地抬到 max(当前上限, DurabilityCeiling,
	// NewDurability)，增益不被钳回构造上限；绝对值重复同步
	// 幂等不叠乘，无增益时与旧口径恒等。修理上限即抬升后的
	// MaxHealth。
	UFUNCTION(BlueprintCallable, Category = "AutoTurret")
	void SyncDurability(float NewDurability, float DurabilityCeiling = 0.f);
	// 装填：入仓 Amount 支（钳到 MaxAmmo），返回实际入仓数
	// （满仓返回 0，集成方据此不扣/退箭，不吞物）。背包扣
	// Ammo_Arrow 在建造组件装填委托处理里先扣，本函数只入仓；
	// 装填成功标脏+恢复索敌（没箭停转状态解除）。
	UFUNCTION(BlueprintCallable, Category = "AutoTurret|Ammo")
	int32 LoadAmmo(int32 Amount);
	// 对象池回收/关卡重置：清目标、停定时器、耐久回满、弹仓回
	// InitialAmmo、注销电力后重新注册；MaxHealth 回构造标准
	// 上限（增益不随池复用带到下一座，复用时由
	// SyncDurability 按新塔上限重新抬升）。不广播事件。
	UFUNCTION(BlueprintCallable, Category = "AutoTurret")
	void ResetTurretState();

	UFUNCTION(BlueprintPure, Category = "AutoTurret")
	float GetDurability() const { return Health; }
	UFUNCTION(BlueprintPure, Category = "AutoTurret")
	float GetDurabilityFraction() const
	{
		return MaxHealth > 0.f ? FMath::Clamp(Health / MaxHealth, 0.f, 1.f) : 0.f;
	}
	// 是否已损坏失效（耐久 <=0；建造记录覆盖 Health 后以此为准）
	UFUNCTION(BlueprintPure, Category = "AutoTurret")
	bool IsBroken() const { return Health <= 0.f; }
	// 当前是否真实通电（发电机分配到功率；超载/停机/未连/损坏
	// 均为 false，区分原因看 IsLinkedToGenerator/GetInteractPrompt）
	UFUNCTION(BlueprintPure, Category = "AutoTurret|Power")
	bool IsPowered() const { return bPowered; }
	// 是否已向某台发电机注册（通电与否另看 IsPowered）
	UFUNCTION(BlueprintPure, Category = "AutoTurret|Power")
	bool IsLinkedToGenerator() const { return LinkedGenerator.IsValid(); }
	UFUNCTION(BlueprintPure, Category = "AutoTurret|Ammo")
	int32 GetAmmo() const { return Ammo; }
	// 弹仓空位（装填委托按此扣背包箭数，防多扣）
	UFUNCTION(BlueprintPure, Category = "AutoTurret|Ammo")
	int32 GetAmmoSpace() const { return FMath::Max(MaxAmmo - Ammo, 0); }
	// 是否正在索敌/瞄准（通电+有箭+未损坏的派生状态，UI 用）
	UFUNCTION(BlueprintPure, Category = "AutoTurret")
	bool IsActive() const { return bPowered && !IsBroken() && Ammo > 0; }
	// 当前目标（无目标返回 nullptr；弱引用失效同样返回 nullptr）
	UFUNCTION(BlueprintPure, Category = "AutoTurret")
	AActor* GetCurrentTarget() const { return CurrentTarget.Get(); }

	// 主动连接指定发电机（集成放置钩子/关卡蓝图接线用）：先从
	// 旧发电机注销再向新发电机注册；注册失败（超距等）保持未连
	// 状态并启动自动重试，返回 false 不假装连上。
	UFUNCTION(BlueprintCallable, Category = "AutoTurret|Power")
	bool LinkToGenerator(ALDGenerator* Generator);
	// 搜索半径内最近的发电机并连接（BeginPlay/重试/放置钩子共用）
	UFUNCTION(BlueprintCallable, Category = "AutoTurret|Power")
	bool TryLinkToNearestGenerator();

	// ---- ILDPowerConsumer（发电机回调，勿直接调用）----
	virtual float GetPowerDrawWatts() const override { return PowerDrawWatts; }
	virtual int32 GetPowerPriority() const override { return PowerPriority; }
	virtual void OnPowerSupplyChanged(bool bNewPowered) override;
	virtual void OnPowerSourceLost() override;

	// 存档导出/导入（集成状态见 FLDAutoTurretState 注释，尚未
	// 接入存档系统）。ImportState 不广播事件，只恢复耐久/弹仓
	// +按损坏状态注册/注销电力+启停索敌+刷视觉；TurretId 以
	// 本塔配置/派生为准不被存档覆盖。须在 BeginPlay 之后调用。
	FLDAutoTurretState ExportState() const;
	void ImportState(const FLDAutoTurretState& Data);

private:
	// 索敌扫描一拍：校验现目标（存活/射程/视线），失效或无目标
	// 时全图扫感染者选新目标；有目标启动瞄准定时器。单拍重排
	// 下一拍（间隔随多塔降频动态算，见 EffectiveScanInterval）。
	void ScanTick();
	// 瞄准一拍（10Hz，仅有目标时跑）：限速转头朝目标，角度对
	// 准且射速冷却到则射一箭；目标失效停表等扫描换目标。
	void AimTick();
	// 射一箭：扣弹仓+耐久、结算伤害、广播 OnFired；目标已死/
	// 免疫（实际扣血 0）时箭已离弦照扣（与围栏「未扣血不损耗」
	// 不同：弩箭是实物消耗，射出即没，防对尸体白嫖判定）。
	// 射前 AimTick 已校验目标存活，走到这里目标必活。
	void FireBolt(AActor* Target);
	// 目标是否仍可打：弱引用有效+是感染者+存活+射程内+视线通
	// （对象池回收/死亡/走出射程/躲墙后一律判失效）
	bool IsTargetValid(AActor* Target) const;
	// 视线检查：塔头到目标胸口 Visibility 射线，首个命中是目标
	// 本体或无命中（射线终点在目标体内）视为通视
	bool HasLineOfSight(AActor* Target) const;
	// 目标血量比例（受击组件优先，生存组件兜底；取不到按满血）
	static float TargetHealthFraction(AActor* Target);
	// 启停索敌/瞄准定时器（通电+有箭+未损坏才跑；状态翻转处
	// 统一调用，防各路径漏停漏启）
	void RefreshCombatTimers();
	// 实际扫描间隔：基础间隔 × 多塔降频倍率（在册塔 >4 座起
	// 逐步拉长、封顶 3 倍，均衡档同屏多塔保帧）
	float EffectiveScanInterval() const;
	// 未连发电机时的重试一拍：找到并连上即停定时器
	void LinkRetryCheck();
	// 启动/停止重连定时器（已连/损坏/关自动重试时不启动）
	void RefreshLinkRetryTimer();
	// 耐久耗尽损坏处理：停索敌瞄准、注销电力释放功率、广播
	// OnTurretBroken（bBroadcast=false 时静默，读档/同步用）
	void HandleBroken(bool bBroadcast);
	// 占位视觉落地（BeginPlay 一次）：底座+支柱+转头弩+指示灯
	// +弹药箱，蓝图已指定网格时不覆盖
	void EnsureVisuals();
	// 按通电/没箭状态刷指示灯颜色（只在状态翻转时调用）
	void RefreshVisual();
	// 占位色写入（与 LDElectricFence 同口径）
	void ApplyPlaceholderTint(UMaterialInstanceDynamic*& Mid,
		UPrimitiveComponent* MeshComp, const FLinearColor& Color);
	// 塔头世界位置（视线/射向原点：YawPivot 处，无则 Actor 位）
	FVector GetHeadLocation() const;
	// 曳光表现（纯视觉，不参与伤害/索敌/弹仓）：从固定上限
	// 组件池轮转复用一格细圆柱，拉伸对齐枪口->命中点短暂
	// 显示，定时器到期隐藏回收。无碰撞/无阴影/无 Tick，均衡
	// 档每箭只多一个低面数圆柱约 0.1 秒；流畅档更短更细，
	// 热降级逐级减弱、3 级直接不显示（读 ULDQualitySettings
	// 现成档位/热步数，只在开火时查一次）。池满时复用最旧
	// 一格（轮转覆盖），不新建 Actor/组件。
	void ShowTracer(const FVector& MuzzleLocation,
		const FVector& HitLocation);
	// 隐藏一格曳光（定时器回收回调；越界/已隐藏安全无-op）
	void HideTracer(int32 Index);
	// 隐藏全部曳光并清回收定时器（EndPlay/对象池重置用）
	void HideAllTracers();

	// 所连发电机（弱引用：发电机销毁经 OnPowerSourceLost 清理，
	// 弱引用失效兜底；本塔销毁时在 EndPlay 主动注销）
	TWeakObjectPtr<ALDGenerator> LinkedGenerator;
	bool bPowered = false;
	// EndPlay 进行中标记：注销电力触发的回调不再启动定时器
	bool bEndingPlay = false;
	// 读档恢复/对象池重置期间抑制 OnPowerChanged 广播（状态照常
	// 落账、视觉照常刷，只是不对外发事件，同 ImportState 口径）
	bool bSuppressPowerBroadcast = false;
	// 弹仓现存箭数（BeginPlay 按 InitialAmmo 落账，见类注释）
	int32 Ammo = 0;
	// 当前目标（弱引用：对象池回收/销毁自动失效，AimTick 每拍
	// 再校验存活/射程/视线，不打尸体）
	TWeakObjectPtr<AActor> CurrentTarget;
	// 上一箭时刻（世界秒，射速冷却判定；-大值保证首箭不等待）
	float LastFireTime = -1000.f;

	UPROPERTY(Transient)
	UMaterialInstanceDynamic* BaseTintMaterial = nullptr;
	UPROPERTY(Transient)
	UMaterialInstanceDynamic* PedestalTintMaterial = nullptr;
	UPROPERTY(Transient)
	UMaterialInstanceDynamic* CrateTintMaterial = nullptr;
	UPROPERTY(Transient)
	UMaterialInstanceDynamic* BodyTintMaterial = nullptr;
	UPROPERTY(Transient)
	UMaterialInstanceDynamic* ArmTintMaterialL = nullptr;
	UPROPERTY(Transient)
	UMaterialInstanceDynamic* ArmTintMaterialR = nullptr;
	UPROPERTY(Transient)
	UMaterialInstanceDynamic* BoltTintMaterial = nullptr;
	UPROPERTY(Transient)
	UMaterialInstanceDynamic* LampTintMaterial = nullptr;
	// 曳光组件池（构造期预建固定格数，见 .cpp MaxTracerCount；
	// 平时隐藏，开火复用一格，定时器回收。UPROPERTY 持引用
	// 防 GC，组件本身挂 RootComponent）
	UPROPERTY(Transient)
	TArray<UStaticMeshComponent*> TracerMeshes;
	UPROPERTY(Transient)
	TArray<UMaterialInstanceDynamic*> TracerTintMaterials;
	// 每格曳光的回收定时器（与 TracerMeshes 同下标）
	TArray<FTimerHandle> TracerTimers;
	// 轮转复用游标（下一格用哪格，池满覆盖最旧）
	int32 NextTracerIndex = 0;

	FTimerHandle ScanTimer;
	FTimerHandle AimTimer;
	FTimerHandle LinkRetryTimer;
};

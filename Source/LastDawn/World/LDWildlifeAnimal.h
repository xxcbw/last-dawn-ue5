#pragma once
#include "CoreMinimal.h"
#include "GameFramework/Character.h"
#include "Combat/LDCombatTypes.h"   // FLDLootEntry（掉落条目，与感染者掉落同口径）
#include "Systems/LDItemTypes.h"    // FLDItemAmount（死亡产出广播的物品 Id x 数量）
#include "TimerManager.h"
#include "LDWildlifeAnimal.generated.h"

class ULDSurvivalComponent;
class ULDDamageReceiverComponent;
class UStaticMeshComponent;
class UMeshComponent;
class UMaterialInstanceDynamic;
class USkeletalMesh;
class UAnimSequence;

// ============================================================================
// 野生动物生态（狩猎线，2026-12-31 新增）：兔/鸡/鹿/山羊/野猪。
// 末世里少数还没被感染的正常动物——与感染者明显区分：自然毛色、
// 怕人逃跑（野猪受惊反击除外），禁止套僵尸模型/灰绿腐败色。
//
// 为什么是 ACharacter 而不是 APawn：
// - 主角/感染者/NPC 全是 ACharacter，武器与投射物的命中扫描走
//   ECC_Pawn、受击组件的击退走 LaunchCharacter、移动走
//   CharacterMovementComponent；动物用同一套，狩猎命中/击退/弱点
//   结算零改动直接生效。APawn 要自备移动与碰撞，反而多一套口径。
// - 不挂 AIController（与感染者不同）：动物行为只有闲逛/逃跑/冲撞，
//   自带低频定时器决策 + 直接写水平速度转向即可，不依赖 NavMesh
//   （野外流式地块未必烘了导航）。好处是对象池复用不用处理
//   Controller 附身/解绑，ResetForPool 一处清干净。代价是没有
//   寻路避障，靠卡住检测换向兜底（见 cpp StuckTime），刷怪点
//   应选开阔地，密林/建筑群里可能贴墙打转一两秒再换向。
//
// 手机架构（每批口径）：
// - 行为无每帧 Tick：单条自适应定时器分级。远距休眠 2s 只查
//   一次玩家距离（且关 CharacterMovement 的组件 Tick，速度
//   清零，不积分、不查地面）；近距闲逛/待机 0.4s 决策；
//   移动中（闲逛行走/逃跑/冲撞）0.1s 转向步进。每次步进带
//   ±15% 随机抖动，一群动物不会同帧齐步走。
// - 视觉 Tick 距离门控（非无条件常驻）：仅存活+未休眠+未隐藏
//   时开，30Hz（玩家 28m 外降 15Hz，步进里按距离调
//   TickInterval）；休眠/死亡/回池/隐藏即关，远距零开销。
//   同屏动物均衡档上限 6 只，每只只算几个三角函数。用途：
//   单节点动画状态切换（idle/walk/run）+ 无动画资产时的
//   程序化防滑行（身体起伏/前倾/侧倾/朝向滞后，见 cpp
//   UpdateVisualMotion）。Mesh 组件 Tick 只在真有动画在播
//   （单节点或蓝图 AnimBP）时开，纯程序化/参考姿势时关。
// - 感知只算与玩家距离（平方距离比较），不做视线射线、不扫
//   全图 Actor；玩家引用弱缓存，失效才重新取。
// - 生存组件 Tick 关闭、饥渴衰减清零（与营地 NPC 同口径）：
//   只当血量载体，动物不会自己饿死。
// - 占位视觉无碰撞、不投阴影；正式骨骼网格按物种软引用加载
//   （Profile.SpeciesMesh，内置默认指向 Kenney Cube Pets CC0
//   五物种，见 Docs/AssetManifest.md 第 12 节），包围盒归一化
//   缩放贴地；资产未导入/加载失败回退物种毛色占位盒。蓝图子类
//   在 Mesh 组件自带骨骼网格时以蓝图为准、不被软引用覆盖，
//   占位盒自动隐藏。Cube Pets 方块萌系原色鲜艳，装网格时经
//   LDAnimalWastelandTint 压饱和+灰黄罩色（每物种罩色不同、
//   保留毛色辨识度），生效条件见该 helper 注释三条路径。
//
// 受击与死亡：
// - 受击走现有 ULDDamageReceiverComponent（构造自带，与感染者
//   同理，蓝图不要再手动加第二个）。OnDamaged 触发受惊：
//   猎物立即逃跑，野猪转入冲撞反击。
// - 死亡只认生存组件 OnDeath 一条路（与感染者/NPC 一致）。
// - 死亡产出不直接改背包、也不走受击组件的 LootTable 自动掉落
//   （构造里保持 LootTable 为空，防双份掉落）：按物种掉落表
//   掷骰后经 OnWildlifeDied 委托广播物品 Id 列表。现行接线在
//   ALDSpawnDirector：刷怪时绑委托，死亡逐件生成 ALDLootDrop
//   地面掉落（走对象池、满包不吞物）；关卡预置动物不经导演
//   刷出时，须自行绑 OnWildlifeDied，否则产出无人接收。
//   RawMeat（生肉）/ Hide（兽皮）/ Bone（骨头）/ Feather（羽毛）
//   已登记进 LDItemTypes 内置默认表（图标/配方同批补齐）。
// ============================================================================

// 物种：猎物受惊逃跑，野猪受惊反击。新增物种只往尾部加，
// 不动既有枚举值（蓝图引脚/已序列化引用稳定）。
UENUM(BlueprintType)
enum class ELDWildlifeSpecies : uint8
{
	Rabbit UMETA(DisplayName = "野兔"),
	Chicken UMETA(DisplayName = "野鸡"),
	Deer   UMETA(DisplayName = "鹿"),
	Goat   UMETA(DisplayName = "山羊"),
	Boar   UMETA(DisplayName = "野猪")
};

// 行为状态机（低频决策驱动，见类注释）。远距休眠不是状态：
// 状态保留、只是停步进与移动，靠近后从原状态续上。
UENUM(BlueprintType)
enum class ELDWildlifeState : uint8
{
	Idle   UMETA(DisplayName = "待机/吃草"),
	Wander UMETA(DisplayName = "闲逛"),
	Alert  UMETA(DisplayName = "警戒"),
	Flee   UMETA(DisplayName = "逃跑"),
	Charge UMETA(DisplayName = "冲撞反击"), // 仅野猪
	Dead   UMETA(DisplayName = "死亡")
};

// 物种数值档案（数据驱动）：DefaultProfileFor 给内置默认，
// 蓝图子类可勾 bUseCustomProfile 后整表覆写，不必改代码。
// 速度/距离单位 cm 与 cm/s（UE 口径），骨架数值待真机手玩调。
USTRUCT(BlueprintType)
struct LASTDAWN_API FLDWildlifeSpeciesProfile
{
	GENERATED_BODY()

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Wildlife")
	FText DisplayName;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Wildlife", meta = (ClampMin = "1.0"))
	float MaxHealth = 60.f;
	// 胶囊尺寸（半径/半高）：兔鸡小、鹿羊中、野猪壮
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Wildlife", meta = (ClampMin = "5.0"))
	float CapsuleRadius = 38.f;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Wildlife", meta = (ClampMin = "5.0"))
	float CapsuleHalfHeight = 72.f;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Wildlife", meta = (ClampMin = "0.0"))
	float WanderSpeed = 160.f;
	// 逃跑速度（野猪为冲撞速度）：鹿最快，弓箭狩猎要预判提前量
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Wildlife", meta = (ClampMin = "0.0"))
	float FleeSpeed = 700.f;
	// 感知半径：玩家进入后猎物警戒、野猪警告。鹿最警觉、鸡最迟钝
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Wildlife", meta = (ClampMin = "0.0"))
	float SenseRadius = 2600.f;
	// 闲逛活动半径（以 HomeLocation 为圆心）
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Wildlife", meta = (ClampMin = "0.0"))
	float WanderRadius = 1800.f;
	// 警戒持续秒数：猎物僵住观察，期满玩家还在感知内则逃跑；
	// 野猪警戒期满玩家仍贴近则冲撞（贴脸触发见 AttackTriggerRadius）
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Wildlife", meta = (ClampMin = "0.0"))
	float AlertSeconds = 0.6f;
	// 受击口径（灌入 DamageReceiver）：头部弱点、硬直阈值、击退抗性。
	// 野猪皮厚：弱点倍率低、硬直阈值高、击退抗性高，近战硬打吃亏
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Wildlife", meta = (ClampMin = "0.1"))
	float HeadWeaknessMultiplier = 2.0f;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Wildlife", meta = (ClampMin = "1.0"))
	float StaggerThreshold = 18.f;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Wildlife", meta = (ClampMin = "0.0", ClampMax = "1.0"))
	float KnockbackResistance = 0.3f;
	// 占位盒尺寸（长/宽/高 cm）与自然毛色兜底色（非白膜、非僵尸色）
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Wildlife")
	FVector PlaceholderSize = FVector(150.f, 60.f, 130.f);
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Wildlife")
	FLinearColor PlaceholderColor = FLinearColor(0.62f, 0.45f, 0.30f);
	// 正式骨骼网格（软引用，不进构造硬加载）：DefaultProfileFor
	// 按物种预填导入约定路径（AssetManifest 第 12 节）；留空或
	// 资产未导入则回退占位盒。蓝图子类自带 Mesh 网格时不覆盖。
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Wildlife")
	TSoftObjectPtr<USkeletalMesh> SpeciesMesh;
	// 网格归一化目标身高 cm（按导入包围盒 Z 缩放贴地）；
	// 0 = 用 PlaceholderSize.Z，与占位盒同高、换物种不跳尺寸
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Wildlife", meta = (ClampMin = "0.0"))
	float MeshTargetHeight = 0.f;
	// 死亡产出表：ResourceName 即 ItemId（RawMeat/Hide/Bone/Feather，
	// 登记要求见类注释），死亡时逐条按 Chance 掷骰、数量在
	// Min~Max 间随机，合并同 Id 后经 OnWildlifeDied 广播
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Wildlife")
	TArray<FLDLootEntry> LootEntries;
};

// 死亡产出广播：集成方接此委托生成掉落物（推荐走对象池的
// ALDLootDrop::InitDrop）或直接入包。Loot 已掷骰合并，
// Killer 为最后一次伤害来源（环境/未知时可能为空）。
DECLARE_DYNAMIC_MULTICAST_DELEGATE_FourParams(FOnLDWildlifeDied,
	ALDWildlifeAnimal*, Animal, ELDWildlifeSpecies, Species,
	TArray<FLDItemAmount>, Loot, AActor*, Killer);
// 状态变化广播：蓝图接动画/音效（吃草/逃跑/冲撞切换），低频触发
DECLARE_DYNAMIC_MULTICAST_DELEGATE_TwoParams(FOnLDWildlifeStateChanged,
	ELDWildlifeState, OldState, ELDWildlifeState, NewState);

// ============================================================================
// 动物末世罩色共用 helper（野生动物五物种 + 伙伴犬共用，犬在
// LDCompanionDog.cpp 里 include 本头文件复用，不重复实现）。
//
// 做法：装网格时对每个材质槽建 Dynamic Material Instance（每槽
// 只建一次，CachedMIDs 缓存；池复用/同网格再调只写参数），写
// Saturation（标量）+ Tint（向量罩色乘数）。不新增贴图、不新增
// Tick、材质槽数不变所以不增加 draw call；只在装网格/换物种/
// 池复用时调用，均衡档零额外每帧负载。
//
// 生效条件分三条路径（按母材质实际参数判定，参数名未经编辑器
// 核实，首次在编辑器打开动物网格材质时须确认）：
// - 路径 A（真压饱和）：母材质同时有 Saturation + Tint 参数，
//   即材质槽已换成项目末世母材质 M_Wasteland_Master 的实例
//   （Tools/EditorScripts/create_wasteland_material.py，参数名
//   与之对齐）并挂好 colormap 贴图。Saturation 0.52~0.62 即
//   压饱和约 40%、Tint 灰黄罩色，画面真正变灰黄低饱和。
// - 路径 B（退化罩色）：母材质只有 Tint（或别名 BaseColorTint）
//   乘数参数、没有 Saturation。只能整体压暗偏灰黄，不能真降
//   饱和，鲜艳色被罩住但色相仍偏鲜；聊胜于无，编辑器换母材质
//   后自动升路径 A，代码不用改。
// - 路径 C（未生效）：母材质两个参数都没有。FBX 导入的原生
//   材质大概率如此（Cube Pets 共用 colormap.png，导入材质
//   通常只有贴图采样、无向量/标量参数，未经编辑器核实）。
//   此时 MID 照建但无参数可写、画面不变，不假装已压饱和；
//   须在编辑器把动物材质槽逐件换成 M_Wasteland_Master 实例、
//   BaseColorTex 挂 colormap 且 UseBaseColorTexture=1，之后
//   路径 A 自动生效。运行时不强行换母材质：母材质资产可能
//   还没建（脚本未跑）、且会覆盖蓝图作者的材质选择。
// 每条路径首次命中打一条日志（按母材质名去重），供编辑器核对
// 当前到底走的哪条。占位盒路径不经此 helper（毛色已是灰黄系）。
//
// bMeshChanged=true 表示此前已对另一张网格建过 MID（换物种/
// 换网格）：先清掉组件材质覆写（SetMaterial 槽位传空恢复网格
// 自带材质），防旧物种 MID 残留把旧贴图带到新网格上，再重建。
// 首次装网格传 false：尊重蓝图作者在组件上设的覆写材质，
// MID 以它为母材质。
// ============================================================================
namespace LDAnimalWastelandTint
{
	void Apply(UMeshComponent* MeshComp, const FLinearColor& Tint,
		float Saturation, TArray<UMaterialInstanceDynamic*>& CachedMIDs,
		bool bMeshChanged);
}

UCLASS(Blueprintable)
class LASTDAWN_API ALDWildlifeAnimal : public ACharacter
{
	GENERATED_BODY()
public:
	ALDWildlifeAnimal();
	virtual void OnConstruction(const FTransform& Transform) override;
	virtual void BeginPlay() override;
	virtual void EndPlay(const EEndPlayReason::Type EndPlayReason) override;
	// 视觉专用 Tick（距离门控、30/15Hz，见类注释）：只做动画
	// 状态切换与程序化网格偏移，不做行为决策（那是低频定时器）
	virtual void Tick(float DeltaSeconds) override;

	// 血量载体（Tick 关、衰减清零，只认 OnDeath）
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Wildlife")
	ULDSurvivalComponent* Survival;
	// 受击结算（构造自带；LootTable 保持空，产出走 OnWildlifeDied）
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Wildlife")
	ULDDamageReceiverComponent* DamageReceiver;
	// 无正式骨骼网格时的占位盒（物种毛色兜底，无碰撞不投阴影）
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Wildlife")
	UStaticMeshComponent* PlaceholderMesh;

	// 物种（唯一填写处；蓝图子类一人一物种填这里，档案自动套用）
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Wildlife")
	ELDWildlifeSpecies Species = ELDWildlifeSpecies::Deer;
	// 勾选后 Profile 以面板值为准，不再被物种默认覆盖
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Wildlife")
	bool bUseCustomProfile = false;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Wildlife")
	FLDWildlifeSpeciesProfile Profile;
	// 占位盒总开关：正式网格到位后蓝图关掉，或留开作自动兜底
	// （Mesh 组件指定了骨骼网格时占位盒自动隐藏，无需手动关）
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Wildlife")
	bool bUsePlaceholderVisual = true;

	// —— 距离分级（手机口径，默认均衡档数值）——
	// 超过此距离休眠：停移动、关移动组件 Tick、2s 查一次距离。
	// 刷怪导演动物环带 30~50m、85m 回收（见 LDSpawnDirector）；
	// 60m 休眠保证环带外围的动物不白跑行为步进。
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Wildlife|LOD", meta = (ClampMin = "1000.0"))
	float DormantDistance = 6000.f;
	// 唤醒距离（须小于休眠距离，迟滞防边界反复开关移动 Tick）
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Wildlife|LOD", meta = (ClampMin = "500.0"))
	float WakeDistance = 5400.f;

	// —— 走动动画（单节点尝试 + 程序化兜底，见 cpp）——
	// 单节点动画总开关：按约定路径尝试加载 idle/walk/run
	// AnimSequence（资产名待编辑器核对，加载不到静默回退
	// 程序化，不假装资产已存在）。蓝图自带 AnimBP 时不接管。
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Wildlife|Visual")
	bool bEnableSingleNodeAnim = true;
	// 程序化防滑行总开关：无动画资产时身体起伏/前倾/侧倾/
	// 朝向滞后；真动画在播时自动淡出到 0，不叠双份起伏。
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Wildlife|Visual")
	bool bEnableProceduralMotion = true;
	// 程序化起伏幅度倍率（物种基准幅度在 cpp 按身高算）
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Wildlife|Visual", meta = (ClampMin = "0.0", ClampMax = "3.0"))
	float ProceduralBobScale = 1.f;

	// —— 野猪反击（仅 Boar 生效，其余物种忽略）——
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Wildlife|Boar", meta = (ClampMin = "0.0"))
	float BoarAttackDamage = 14.f;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Wildlife|Boar", meta = (ClampMin = "0.0"))
	float BoarAttackRange = 210.f;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Wildlife|Boar", meta = (ClampMin = "0.1"))
	float BoarAttackCooldown = 1.1f;
	// 警戒中玩家贴到此距离内直接冲撞（不用等警戒期满）
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Wildlife|Boar", meta = (ClampMin = "0.0"))
	float BoarAttackTriggerRadius = 700.f;
	// 单次冲撞最长持续秒数，超时或目标跑远则收手回闲逛
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Wildlife|Boar", meta = (ClampMin = "1.0"))
	float BoarChargeMaxSeconds = 8.f;

	UPROPERTY(BlueprintAssignable, Category = "Wildlife")
	FOnLDWildlifeDied OnWildlifeDied;
	UPROPERTY(BlueprintAssignable, Category = "Wildlife")
	FOnLDWildlifeStateChanged OnStateChanged;

	// 内置物种档案（数值单一来源，蓝图/刷怪逻辑也可查）
	UFUNCTION(BlueprintPure, Category = "Wildlife")
	static FLDWildlifeSpeciesProfile DefaultProfileFor(ELDWildlifeSpecies InSpecies);

	UFUNCTION(BlueprintPure, Category = "Wildlife")
	ELDWildlifeSpecies GetSpecies() const { return Species; }
	UFUNCTION(BlueprintPure, Category = "Wildlife")
	ELDWildlifeState GetState() const { return State; }
	// 定义在 cpp：Survival 的 ULDSurvivalComponent 在本头只有
	// 前置声明，内联解引用是不完整类型错误（IWYU）
	UFUNCTION(BlueprintPure, Category = "Wildlife")
	bool IsAlive() const;
	UFUNCTION(BlueprintPure, Category = "Wildlife")
	bool IsDormant() const { return bDormant; }
	UFUNCTION(BlueprintPure, Category = "Wildlife")
	FVector GetHomeLocation() const { return HomeLocation; }
	// 是否反击型物种（野猪）：UI/图鉴/刷怪配比判定用
	UFUNCTION(BlueprintPure, Category = "Wildlife")
	bool IsAggressiveWhenHurt() const { return Species == ELDWildlifeSpecies::Boar; }

	// 运行时换物种并套档案（刷怪池按物种复用同一 Actor 时用；
	// bResetHealth=true 时回满血，关卡预置动物调数值时可传 false）
	UFUNCTION(BlueprintCallable, Category = "Wildlife")
	void SetSpecies(ELDWildlifeSpecies InSpecies, bool bResetHealth = true);
	// 设活动中心（刷怪点）；不设则 BeginPlay/ResetForPool 时取当前位置
	UFUNCTION(BlueprintCallable, Category = "Wildlife")
	void SetHomeLocation(const FVector& InHome) { HomeLocation = InHome; }

	// 受惊入口（枪声/爆炸/玩家疾跑噪声等集成方调用；受击已内部
	// 自动触发，不用再调）：猎物背离 ThreatLocation 逃跑，野猪
	// 警戒面向威胁、威胁贴近则冲撞。Threat 可空（纯噪声点）。
	UFUNCTION(BlueprintCallable, Category = "Wildlife")
	void Scare(AActor* Threat, const FVector& ThreatLocation);

	// 对象池复用重置（池 Acquire 后、正式启用前必调，与感染者
	// ResetForPoolReuse 同口径）：换物种档案、回满血、清受击组件
	// 与威胁/状态、恢复碰撞与占位姿态、重启低频步进。
	// InHome 传刷怪点；传 ZeroVector 则以当前 Actor 位置为家。
	UFUNCTION(BlueprintCallable, Category = "Wildlife")
	void ResetForPool(ELDWildlifeSpecies InSpecies, const FVector& InHome);
	// 回池前停机（集成方在 Pool->Release 前调）：停步进定时器、
	// 清速度、关移动 Tick。忘了调也有兜底——步进发现 Actor
	// 被隐藏会自行停机，不会在池里空转耗电。
	UFUNCTION(BlueprintCallable, Category = "Wildlife")
	void DeactivateForPool();

	// 蓝图死亡事件（播倒地动画/音效；尸体保留时长与回池由
	// 集成方决定，本类只停行为、关胶囊碰撞、占位盒侧倒）
	UFUNCTION(BlueprintImplementableEvent, Category = "Wildlife")
	void ReceiveDeath();

protected:
	UFUNCTION() void HandleDamaged(float FinalDamage, const FLDDamageInfo& Info);
	UFUNCTION() void HandleSurvivalDeath();

private:
	ELDWildlifeState State = ELDWildlifeState::Idle;
	bool bDormant = false;
	bool bDeathBound = false;
	bool bLootBroadcast = false; // 一条命只广播一次产出，池复用清零
	FVector HomeLocation = FVector::ZeroVector;
	FVector WanderTarget = FVector::ZeroVector;
	FVector ThreatLocation = FVector::ZeroVector;
	// 威胁/冲撞目标与玩家引用都用弱指针：目标销毁/换 Pawn 自动失效
	TWeakObjectPtr<AActor> ThreatActor;
	TWeakObjectPtr<AActor> LastDamageInstigator;
	TWeakObjectPtr<AActor> CachedPlayer;

	float StateEnteredAt = 0.f;      // 进入当前状态的世界时间
	float StateDuration = 0.f;       // 当前状态计划持续（待机/警戒用）
	float NextFleeRepathAt = 0.f;    // 逃跑换向节流
	float LastBoarAttackAt = -100.f;
	float SteeringPauseUntil = 0.f;  // 受击击退/野猪攻击后摇期间不覆写速度
	// 卡住检测：想移动却几乎没位移的累计秒数，达阈值换向/放弃目标
	FVector LastStepLocation = FVector::ZeroVector;
	float StuckSeconds = 0.f;
	FVector CurrentMoveDir = FVector::ForwardVector;
	FVector FleeDirection = FVector::ForwardVector;
	float LastStepInterval = 0.4f; // 上一拍间隔，作本拍 DeltaSeconds 近似

	FTimerHandle StepTimer;
	UPROPERTY() UMaterialInstanceDynamic* PlaceholderMaterial = nullptr;
	// 本类按物种软引用装上的网格路径（空 = 没装/蓝图自带）。
	// 据此区分「蓝图自带网格不覆盖」与「换物种要换网格」，
	// 池复用同物种也靠它跳过重复加载与缩放。
	FSoftObjectPath AppliedSpeciesMeshPath;
	// 末世罩色 MID 缓存（每材质槽一个，只建一次；换物种重建，
	// 见 LDAnimalWastelandTint 注释）。UPROPERTY 保活。
	UPROPERTY() TArray<UMaterialInstanceDynamic*> MeshTintMaterials;
	// 按当前物种罩色/饱和度给 Mesh 组件上罩色（装网格各分支调）
	void ApplyMeshWastelandTint(bool bMeshChanged);

	// 把 Profile 灌到组件（胶囊/速度/受击口径/占位盒/血量上限）
	void RefreshFromProfile(bool bResetHealth, bool bApplyMaterial);
	void RefreshPlaceholderVisual(bool bApplyMaterial);
	// 按物种软引用装正式网格：包围盒归一化缩放贴地；加载失败
	// 清掉本类装的旧网格回退占位盒。只在有 World 时调
	// （BeginPlay/SetSpecies/ResetForPool），构造/OnConstruction
	// 不硬加载；蓝图自带网格不覆盖。装网格后捕获视觉基准
	// 变换（程序化偏移的原点）并失效动画缓存；Mesh 组件
	// Tick 由 RefreshVisualGate 按「有无动画在播」决定，
	// 不再无条件关（单节点动画接线见 ResolveAnimSequence，
	// 资产名待编辑器核对，AssetManifest 第 12 节）。
	void ApplySpeciesMesh();

	// —— 走动动画：单节点尝试 + 程序化兜底 ——
	// 动画槽位（按实际速度选，不只看行为状态：击退滑行也算动）
	enum class EAnimSlot : uint8 { None, Idle, Walk, Run };
	EAnimSlot CurrentAnimSlot = EAnimSlot::None;
	// 已解析序列缓存（下标 Idle/Walk/Run，空=该状态无资产）；
	// UPROPERTY 保活，换网格时整表失效。bAnimResolveTried 是
	// 负缓存：约定路径载不到只试一次，不在 Tick 里反复加载。
	UPROPERTY() TArray<UAnimSequence*> CachedAnims;
	bool bAnimResolveTried[3] = { false, false, false };
	bool bSingleNodeAnimActive = false; // 本类单节点动画在播
	bool bExternalAnimBP = false;       // 蓝图 AnimBP 在驱动，不接管
	float LastAnimPlayRate = 1.f;
	// 程序化状态：平滑速度/步态相位/权重淡入淡出/网格朝向滞后
	float SmoothedSpeed = 0.f;
	float MovePhase = 0.f;
	float ProceduralWeight = 0.f;
	float MeshYawLag = 0.f;
	float SmoothedTurnLean = 0.f;
	float PrevActorYaw = 0.f;
	float BreathingPhaseOffset = 0.f; // 每只错开，防一群同步呼吸
	bool bProceduralPoseApplied = false;
	// 视觉基准变换：程序化偏移只叠在网格/占位盒子组件上，
	// 不动胶囊/碰撞/根组件（死亡侧倒也以此为原点复位）
	FVector MeshBaseLocation = FVector::ZeroVector;
	FRotator MeshBaseRotation = FRotator(0.f, -90.f, 0.f);
	// 基准变换对应的网格资产：同资产不重捕获，防池复用时把
	// 死亡瞬间冻结的程序化偏移误记为基准（蓝图网格分支用）
	TWeakObjectPtr<USkeletalMesh> VisualBaseMeshAsset;
	FVector PlaceholderBaseLocation = FVector::ZeroVector;

	// 按约定路径解析某槽位 AnimSequence（候选路径与骨骼校验
	// 见 cpp）；载不到返回空并负缓存，调用方走程序化兜底
	UAnimSequence* ResolveAnimSequence(EAnimSlot Slot);
	// 切到目标槽位：有序列则单节点循环播+开 Mesh Tick；
	// 无序列则停单节点+关 Mesh Tick，程序化权重自动接管
	void ApplyAnimSlot(EAnimSlot Slot, float Speed);
	void StopSingleNodeAnim();
	// 视觉 Tick 主体：速度平滑 -> 槽位切换 -> 程序化偏移
	void UpdateVisualMotion(float DeltaSeconds);
	// 距离/存活/隐藏门控：统一开关 Actor 视觉 Tick 与
	// Mesh 组件 Tick（蓝图 AnimBP 死亡时不关，留倒地动画）
	void RefreshVisualGate();
	// 程序化偏移清零回基准姿态（休眠/回池时调，防醒来跳变；
	// 死亡不调，侧倒姿态由 HandleSurvivalDeath 决定）
	void ResetProceduralPose();
	void InvalidateAnimCache();
	// 低频步进主函数：距离分级 -> 状态决策 -> 转向移动 -> 自适应重排定时器
	void StepBehavior();
	void ScheduleNextStep(float Interval);
	void SetState(ELDWildlifeState NewState);
	void EnterIdle(float MinSeconds, float MaxSeconds);
	void PickWanderTarget();
	void StartFlee(AActor* Threat, const FVector& InThreatLocation);
	void StartCharge(AActor* Target);
	void StopMoving();
	// 朝方向以速度移动（0.1s 步进覆写水平速度、平滑转Yaw；
	// 击退暂停/硬直/坠落期间不覆写，见 cpp 注释）
	void SteerToward(const FVector& Direction, float Speed, float DeltaSeconds);
	void FaceToward(const FVector& WorldPoint, float DeltaSeconds, float TurnInterpSpeed);
	void WakeFromDormant();
	AActor* ResolvePlayer();
	float NowSeconds() const;
	// 死亡产出掷骰（合并同 Id，数量<=0 的条目剔除）
	TArray<FLDItemAmount> RollLoot() const;
};

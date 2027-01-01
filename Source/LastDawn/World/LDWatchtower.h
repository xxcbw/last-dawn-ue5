#pragma once
#include "CoreMinimal.h"
#include "LDBuildPiece.h"
#include "Systems/LDItemTypes.h" // FLDItemAmount（建造造价静态表）
#include "TimerManager.h"
#include "LDWatchtower.generated.h"

class UBoxComponent;
class UStaticMeshComponent;
class UMaterialInstanceDynamic;
class USoundBase;
class ALDWatchtower;
class ALDCampNpcCharacter;
class ALDDayNightCycle;

// 瞭望塔存档（纯数据，与 FLDTripwireAlarmSaveData 同口径）。
// 耐久不进本结构：走建造记录 Health 镜像（集成方经
// SyncDurability 同步，同探照灯口径），不在两处各存一份打架。
// 警报激活状态/威胁数是瞬时状态不存档，读档后首拍扫描重判。
// GarrisonNpcId 存驻守 NPC 的 NpcId（ALDCampNpcCharacter::NpcId），
// ImportState 按 Id 对号找回 NPC 本体（找不到先挂起、扫描时
// 重试，见 PendingGarrisonNpcId）。WatchtowerId 关卡预置填
// 唯一值，留空 BeginPlay 按落点坐标派生
// Watchtower_Built_<X>_<Y>（同绊索警报口径）。
// 存档已接（v28，与游商声望同版）：FLDWorldSaveData.
// Watchtowers 数组按 WatchtowerId 对号 Export/Import，
// 旧档 <28 整段跳过（见 ULDSaveSubsystem）。
USTRUCT(BlueprintType)
struct LASTDAWN_API FLDWatchtowerSaveData
{
	GENERATED_BODY()
	UPROPERTY() FName WatchtowerId = NAME_None;
	// 警戒开关（玩家 Interact 停用后为 false，读档保持停用）
	UPROPERTY() bool bEnabled = true;
	// 驻守 NPC 的 NpcId（NAME_None = 无人驻守）
	UPROPERTY() FName GarrisonNpcId = NAME_None;
};

// 警报升起：集成方绑此委托上 Toast（ULDTouchHUDWidget::
// ShowToast，如「瞭望塔警报：营地北侧有感染者接近」）+ 小地图
// 威胁标记（ThreatLocation 为最近威胁落点，ThreatCount 为半径
// 内威胁总数）+ NPC 警戒。本类不直接碰 HUD（同绊索警报口径：
// 设施广播、集成方表现）。触发时机：无威胁->有威胁的边沿必发；
// 警报持续期间威胁数增加、或距上次广播满 ReAlertCooldownSeconds
// 时重发（防一群感染者逐只刷屏，也防玩家错过第一声后无提醒）。
DECLARE_DYNAMIC_MULTICAST_DELEGATE_FourParams(FOnLDWatchtowerAlertRaised,
	ALDWatchtower*, Tower, AActor*, NearestThreat,
	int32, ThreatCount, FVector, ThreatLocation);
// 警报解除：半径内威胁清零（或塔被停用/损坏/必须驻守模式下
// 驻守失效）时广播，集成方撤小地图标记/恢复 NPC 作息。
DECLARE_DYNAMIC_MULTICAST_DELEGATE_OneParam(FOnLDWatchtowerAlertCleared,
	ALDWatchtower*, Tower);
// 驻守生效状态翻转：指派的 NPC 走进驻守范围（bGarrisoned=true）
// 或离开/死亡/被撤下（false）时广播。注意「已指派」与「已生效」
// 不同：指派后 NPC 还在路上时半径仍按无人算，走进范围才翻转。
DECLARE_DYNAMIC_MULTICAST_DELEGATE_ThreeParams(FOnLDWatchtowerGarrisonChanged,
	ALDWatchtower*, Tower, ALDCampNpcCharacter*, Npc, bool, bGarrisoned);

// ============================================================================
// 瞭望塔警戒（营地防御预警构件，对标《明日之后》营地瞭望/警戒，
// 只借玩法不抄素材）
// - 玩法：可建造木质瞭望塔（四腿+平台+栏杆+斜顶+警钟+信号旗），
//   警戒半径内出现存活感染者（含 Boss 子类）即广播
//   OnAlertRaised 供 HUD Toast / 小地图标记 / NPC 警戒，威胁
//   清零广播 OnAlertCleared。与绊索警报的分工：绊索是贴地一线
//   的边沿触发（踩中才响、便宜），瞭望塔是面状持续警戒（半径
//   内有几只、最近在哪持续可查，造价高、占一格建造位）。
// - 警戒半径（骨架值，乘算口径）：
//     有效半径 = BaseAlertRadius(6000cm=60m)
//       × 夜晚系数 NightRadiusScale(0.65，夜里看不清)
//       × 无人系数 UngarrisonedRadiusScale(0.5)
//   即白天有人驻守 60m / 白天无人 30m / 夜晚有人 39m /
//   夜晚无人 19.5m。夜晚判定读 ALDDayNightCycle::IsNight
//   （DawnHour=6 / DuskHour=19，同探照灯口径）。
// - 驻守二选一（已定版，默认走「无人减半」）：
//   ① 默认 bRequireGarrison=false：无人也能警戒但半径减半，
//      指派 NPC（AssignGarrison）且其走进 GarrisonRange 内后
//      恢复全半径——塔先建起来就有用，派人是增益不是门槛，
//      符合单人开局 NPC 稀缺的节奏。
//   ② bRequireGarrison=true（关卡/蓝图可开）：无人驻守时完全
//      不扫描不警戒，适合后期营地把人力当硬资源的玩法。
//   两种模式共用同一套指派/生效判定，切换不改存档结构。
// - 手机架构：不开 Tick。1Hz 定时器扫描（ScanIntervalSeconds
//   代码钳制下限 1.0s，即最高 1Hz；多塔同频由定时器相位天然
//   错开，BeginPlay 时刻不同）。每拍 GetAllActorsOfClass 扫
//   感染者（同自动弩塔口径，候选数以刷怪上限计），距离一律
//   DistSquared2D 平方裁剪、无开方；先查存活
//   （Survival->IsAlive）再算距离，尸体/池内待命体不警报。
//   塔停用/损坏/必须驻守且无人时整拍跳过感染者扫描（只做
//   驻守校验），均衡档（约 1920×864~2218×1024 动态、阴影
//   2048、目标 60 帧不烫）下单塔开销可忽略。占位视觉基础形
//   拼装染色非白膜（旧木/锈铁/苔布灰黄低饱和），全部不投
//   阴影、无碰撞（交互靠 HitBox 的 Visibility 阻挡），状态色
//   （信号旗/灯笼）只在警报/昼夜/驻守/开关翻转时刷材质。
// - 建造接线（待父级集成，见 Docs/Watchtower.md）：继承
//   ALDBuildPiece，构件表 Watchtower 行 PieceClass 显式指本类
//   （同 TripwireAlarm 口径），造价/耐久走 BuildCosts()/
//   BuildMaxHealth 静态口与构件表对齐；ghost 预览可用
//   GetPlaceholderPartLayouts() 多件实形（同畜牧围栏口径）。
// ⚠️ 未编译验证（本机无 UE 环境），数值均为骨架值待真机手玩调。
// ============================================================================
UCLASS(Blueprintable)
class LASTDAWN_API ALDWatchtower : public ALDBuildPiece
{
	GENERATED_BODY()
public:
	ALDWatchtower();
	virtual void BeginPlay() override;
	virtual void EndPlay(const EEndPlayReason::Type EndPlayReason) override;

	// 建造构件 Id（ULDBuildingComponent::DefaultDefs 新增行行名，
	// 父级照此加行；建造 UI 列表读构件表自动出现「瞭望塔」）
	static FName BuildPieceId() { return FName(TEXT("Watchtower")); }
	// 建造造价（造价即配方，建造系统原子扣除）：木板铺平台/
	// 栏杆/斜顶、木材做四腿与斜撑、纤维绑扎、废铁做警钟与
	// 信号旗杆箍。比探照灯（废铁4+木板2）大一个量级——塔是
	// 营地级设施，不该随手量产。
	static TArray<FLDItemAmount> BuildCosts();
	// 构件耐久上限（与构件表 Watchtower 行 MaxHealth 一致，
	// 父级加行时填此值；构造期同步 MaxHealth/Health）。木塔
	// 400：比自动弩塔 220 厚实（目标大、被夜袭优先打），
	// 低于地基 500。
	static constexpr float BuildMaxHealth = 400.f;
	// ghost 多件实形布局表（与本体占位拼装共用同一张部件表，
	// 预览=实物形状不漂移，同畜牧围栏口径；警钟/旗杆在
	// ghost 里以方盒近似圆柱，形状可辨即可）
	static const TArray<FLDPreviewPartLayout>& GetPlaceholderPartLayouts();

	// 警钟（Cylinder 挂平台上方横梁，警报时信号旗变锈红；
	// 钟体本身不摆动——无 Tick 不做摆动动画，状态靠旗/灯色）
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Watchtower")
	UStaticMeshComponent* BellMesh = nullptr;
	// 信号旗布面：平静=苔绿灰、警报=锈红、停用/损坏=死灰
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Watchtower")
	UStaticMeshComponent* FlagMesh = nullptr;
	// 平台灯笼：白天暗赭、夜晚暖琥珀（有人驻守时更亮，见
	// RefreshVisual）、警报锈红。纯染色不挂真光源——局部真
	// 光源已有篝火/探照灯，塔再加一盏是均衡档的浪费。
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Watchtower")
	UStaticMeshComponent* LanternMesh = nullptr;
	// 交互盒：Visibility 供 Interact 射线命中；不阻挡 Pawn
	// （塔腿占位无碰撞，玩家可从塔下穿过——正式网格到位后
	// 由网格碰撞接管，骨架期宁可穿腿不可整塔实心堵路）
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Watchtower")
	UBoxComponent* HitBox = nullptr;
	// 平台走继承 Mesh（四腿/斜撑/栏杆/斜顶/梯子为拼装件，
	// 见 EnsureVisuals 部件表）

	// 存档对号标记：关卡预置可填唯一值；留空按落点坐标派生
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Watchtower")
	FName WatchtowerId = NAME_None;
	// 交互距离（cm，与绊索警报/探照灯 350 对齐）
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Watchtower",
		meta = (ClampMin = "0.0"))
	float InteractRange = 350.f;
	// 布置位置名（Toast 文案用，如「营地北侧」；留空集成方用
	// 通用文案。本类只透传不拼文案，本地化在集成方）
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Watchtower")
	FText LocationLabel;

	// 基础警戒半径（cm）：白天+有人驻守时的满额半径
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Watchtower|Alert",
		meta = (ClampMin = "0.0"))
	float BaseAlertRadius = 6000.f;
	// 夜晚半径系数：夜里视野受限（0.65；配探照灯照亮入口的
	// 玩法联动留给集成方，本类不读探照灯状态）
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Watchtower|Alert",
		meta = (ClampMin = "0.05", ClampMax = "1.0"))
	float NightRadiusScale = 0.65f;
	// 无人驻守半径系数（默认模式「无人减半」的减半即此值）
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Watchtower|Alert",
		meta = (ClampMin = "0.05", ClampMax = "1.0"))
	float UngarrisonedRadiusScale = 0.5f;
	// 驻守二选一开关：false=无人减半（默认）；true=必须有人
	// 驻守才警戒（无人时不扫描，见类注释）
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Watchtower|Alert")
	bool bRequireGarrison = false;
	// 驻守生效距离（cm，水平距）：指派的 NPC 走进塔基此范围
	// 内算驻守生效。900 容忍 NPC 在塔下/平台附近站位漂移，
	// 又不至于在营地另一头也算驻守。
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Watchtower|Alert",
		meta = (ClampMin = "0.0"))
	float GarrisonRange = 900.f;
	// 扫描间隔（秒）：代码钳制下限 1.0（最高 1Hz，手机架构
	// 口径）；调大更省电但警报延迟等比增加
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Watchtower|Alert",
		meta = (ClampMin = "1.0"))
	float ScanIntervalSeconds = 1.0f;
	// 警报持续期间的重播间隔（秒）：威胁数未增加时至少隔
	// 这么久才重发 OnAlertRaised（防刷屏）；威胁数增加立即重发
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Watchtower|Alert",
		meta = (ClampMin = "0.0"))
	float ReAlertCooldownSeconds = 30.f;
	// 开局是否启用警戒（关卡预置的废弃塔可填 false）
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Watchtower|Alert")
	bool bStartEnabled = true;
	// 警钟音效（软引用只存路径；构造默认填自制程序化警钟
	// /Game/Audio/SFX/SC_WatchtowerAlarmBell = Catalog 槽
	// WatchtowerAlarmBell，见 LICENSES/SC_BellSFX_SelfMade.txt。
	// RaiseAlert 边沿/重播节流内经管理器 PlayWatchtowerAlarmBell
	// 播（Alarm 类别 90m 可闻、每塔 4s 节流、并发 2、切后台
	// 静默）；蓝图改路径走通用入口同类别播自有资产，清空则
	// 只广播委托不响钟，集成方勿再在委托里重复播）
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Watchtower|Alert")
	TSoftObjectPtr<USoundBase> AlarmSound;
	// 关卡无 ALDDayNightCycle 时是否按夜间处理（默认 false：
	// 按白天满额半径警戒，宁可多报不可漏报；同探照灯开关
	// 语义相反，因为两边「安全侧」方向不同）
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Watchtower|Alert")
	bool bAssumeNightWhenNoDayNight = false;

	UPROPERTY(BlueprintAssignable, Category = "Watchtower")
	FOnLDWatchtowerAlertRaised OnAlertRaised;
	UPROPERTY(BlueprintAssignable, Category = "Watchtower")
	FOnLDWatchtowerAlertCleared OnAlertCleared;
	UPROPERTY(BlueprintAssignable, Category = "Watchtower")
	FOnLDWatchtowerGarrisonChanged OnGarrisonChanged;

	// 统一交互入口（主角 Interact 射线命中时调用，同绊索警报
	// 签名）：切换警戒启用/停用，超距返回 false。停用时若
	// 警报激活中先广播 OnAlertCleared 再停扫。
	UFUNCTION(BlueprintCallable, Category = "Watchtower|Interact")
	bool Interact(AActor* Interactor);
	// 状态提示文案（警报中/驻守情况/当前有效半径/开关动作）
	UFUNCTION(BlueprintPure, Category = "Watchtower|Interact")
	FText GetInteractPrompt() const;

	// 指派驻守 NPC（集成方的人口/排班 UI 调用；传 nullptr =
	// 撤下驻守）。指派只记人选，NPC 走进 GarrisonRange 后
	// 才生效并广播 OnGarrisonChanged——集成方负责让 NPC 走
	// 过来并停留（作息系统驻守站位，见 Docs 集成清单）。
	// 返回是否接受指派（NPC 已死亡时拒绝返回 false）。
	UFUNCTION(BlueprintCallable, Category = "Watchtower|Garrison")
	bool AssignGarrison(ALDCampNpcCharacter* Npc);
	// 已指派的驻守 NPC（可能还在路上/已离开，生效与否看
	// IsGarrisoned；未指派返回 nullptr）
	UFUNCTION(BlueprintPure, Category = "Watchtower|Garrison")
	ALDCampNpcCharacter* GetAssignedGarrison() const;
	// 驻守是否生效：已指派 + 存活 + 在 GarrisonRange 内
	// （实时判定，不依赖上一拍扫描缓存）
	UFUNCTION(BlueprintPure, Category = "Watchtower|Garrison")
	bool IsGarrisoned() const;

	// 当前有效警戒半径（cm）：基础半径 × 夜晚系数 × 无人
	// 系数（夜晚状态取最近一拍扫描判定，驻守取实时判定）。
	// 必须驻守模式且无人时返回 0（不警戒）。
	UFUNCTION(BlueprintPure, Category = "Watchtower|Alert")
	float GetEffectiveAlertRadius() const;
	// 警报是否激活（最近一拍扫描半径内有存活感染者）
	UFUNCTION(BlueprintPure, Category = "Watchtower|Alert")
	bool IsAlertActive() const { return bAlertActive; }
	// 最近一拍半径内威胁数（小地图标记角标/Toast 文案用）
	UFUNCTION(BlueprintPure, Category = "Watchtower|Alert")
	int32 GetThreatCount() const { return ThreatCount; }
	// 最近威胁落点（无威胁时为塔自身位置；小地图威胁标记用，
	// 标记位置随每拍扫描更新，集成方在 OnAlertRaised 时取
	// 参数里的 ThreatLocation 即可，不必轮询本口）
	UFUNCTION(BlueprintPure, Category = "Watchtower|Alert")
	FVector GetNearestThreatLocation() const;
	// 警戒开关与损坏状态
	UFUNCTION(BlueprintPure, Category = "Watchtower|Alert")
	bool IsEnabled() const { return bEnabled; }
	UFUNCTION(BlueprintPure, Category = "Watchtower|Alert")
	bool IsBroken() const { return Health <= 0.f; }
	// 最近一拍判定的夜间状态（1Hz 更新；无昼夜系统时按
	// bAssumeNightWhenNoDayNight）
	UFUNCTION(BlueprintPure, Category = "Watchtower|Alert")
	bool IsNightNow() const { return bNight; }

	// 显式设置警戒开关（Interact 切换走这里；停用时激活中
	// 的警报先广播解除。标脏进存档）
	UFUNCTION(BlueprintCallable, Category = "Watchtower|Alert")
	void SetEnabled(bool bNewEnabled);
	// 立即扫一拍（集成方放置后/调试/蓝图强制同步用；平时
	// 1Hz 定时器自动扫，不要在 Tick 里调）
	UFUNCTION(BlueprintCallable, Category = "Watchtower|Alert")
	void ForceScan();
	// 建造系统耐久同步口（同探照灯 SyncDurability 口径）：
	// 外部改耐久走这里，MaxHealth 只升不降地抬到
	// max(当前上限, DurabilityCeiling, NewDurability)；耐久
	// 归零立即解除警报（不等下一拍），修回 >0 后下一拍
	// 自动恢复扫描。不广播修理/损坏事件、不标脏。
	UFUNCTION(BlueprintCallable, Category = "Watchtower")
	void SyncDurability(float NewDurability, float DurabilityCeiling = 0.f);
	// 对象池回收/关卡重置：清警报/驻守指派、恢复开局开关与
	// 视觉。不广播事件（同绊索警报 ResetAlarmState 口径）。
	UFUNCTION(BlueprintCallable, Category = "Watchtower")
	void ResetWatchtowerState();

	// 存档导出/导入（集成状态见 FLDWatchtowerSaveData 注释）。
	// ImportState 不广播事件；WatchtowerId 以本塔配置/派生
	// 为准不被存档覆盖；驻守 NPC 按 NpcId 对号找回，找不到
	// 挂起待扫描重试（NPC 可能尚未流式加载）。须在 BeginPlay
	// 之后调用。
	FLDWatchtowerSaveData ExportState() const;
	void ImportState(const FLDWatchtowerSaveData& Data);

private:
	// 扫描一拍（1Hz）：昼夜判定 -> 驻守校验/挂起指派解析 ->
	// 感染者半径扫描（距离平方裁剪）-> 警报边沿广播/重播
	// 节流 -> 状态色刷新（只在翻转时）
	void ScanOnce();
	// 昼夜判定：缓存弱引用失效时重查；关卡无昼夜系统时按
	// bAssumeNightWhenNoDayNight，并隔 10 拍才重试查找
	// （防无昼夜关卡每拍全图扫一遍找不存在的 Actor）
	bool ResolveIsNight();
	// 驻守生效翻转检测：与上一拍缓存比对，翻转才广播
	// OnGarrisonChanged（指派/撤下本身不直接广播，生效才算）
	void RefreshGarrisonState();
	// 警报升起结算：置激活态、记广播时刻/威胁数、播警钟
	// （AlarmSound 非空才播，管理器 Alarm 类别节流防刷屏）、
	// 广播 OnAlertRaised
	void RaiseAlert(AActor* NearestThreat, int32 InThreatCount,
		const FVector& ThreatLocation);
	// 警报解除结算：清激活态/威胁缓存、广播 OnAlertCleared
	// （bBroadcast=false 时静默，重置/读档用）
	void ClearAlert(bool bBroadcast);
	// 占位拼装（BeginPlay 一次）：按部件表挂引擎 Cube/Cylinder
	// 染色，蓝图已指定网格时不覆盖
	void EnsureVisuals();
	// 按警报/昼夜/驻守/开关/损坏刷信号旗与灯笼颜色（只在
	// 状态元组翻转时真正写材质，见 ScanOnce 调用处）
	void RefreshVisual();
	void ApplyPlaceholderTint(UMaterialInstanceDynamic*& Mid,
		UStaticMeshComponent* MeshComp, const FLinearColor& Color);

	// 已指派驻守 NPC（弱引用：NPC 死亡/销毁后自动失效，
	// 扫描时清指派并广播驻守失效）
	TWeakObjectPtr<ALDCampNpcCharacter> AssignedGarrison;
	// 读档挂起的驻守 NpcId：本体未找到前每拍重试解析，
	// 解析成功或指派被改写后清零
	FName PendingGarrisonNpcId = NAME_None;
	// 昼夜系统缓存（弱引用，失效时按重试节奏重新查找）
	TWeakObjectPtr<ALDDayNightCycle> CachedDayNight;
	// 无昼夜系统时的重试倒计时（拍数）：>0 时本拍不重查
	int32 DayNightRetryCountdown = 0;

	bool bEnabled = true;
	bool bAlertActive = false;
	bool bNight = false;
	// 上一拍驻守生效缓存（翻转检测用；IsGarrisoned 实时判定
	// 与此缓存最多差一拍，广播口径以缓存翻转为准）
	bool bGarrisonedCached = false;
	int32 ThreatCount = 0;
	// 上次广播警报时的威胁数与世界时刻（重播节流判定）
	int32 LastBroadcastThreatCount = 0;
	double LastAlertBroadcastTime = -1.0;
	// 最近威胁（弱引用 + 落点缓存：威胁本拍死掉时落点仍可
	// 供小地图标记停留到下一拍解除，不闪跳）
	TWeakObjectPtr<AActor> NearestThreat;
	FVector NearestThreatLocation = FVector::ZeroVector;
	// 上次已应用到旗/灯材质的状态元组编码（-1=未应用）：
	// 警报/夜晚/驻守/启用/损坏各占一位，避免每拍重复写材质
	int32 AppliedVisualState = -1;

	// 拼装件（构造期定形、BeginPlay 挂网格染色；与各自的
	// 染色材质一一对应，顺序即部件表顺序）
	UPROPERTY(Transient)
	TArray<UStaticMeshComponent*> AssemblyParts;
	UPROPERTY(Transient)
	TArray<UMaterialInstanceDynamic*> AssemblyTints;
	UPROPERTY(Transient)
	UMaterialInstanceDynamic* PlatformTintMaterial = nullptr;
	UPROPERTY(Transient)
	UMaterialInstanceDynamic* BellTintMaterial = nullptr;
	UPROPERTY(Transient)
	UMaterialInstanceDynamic* FlagTintMaterial = nullptr;
	UPROPERTY(Transient)
	UMaterialInstanceDynamic* LanternTintMaterial = nullptr;

	FTimerHandle ScanTimer;
};

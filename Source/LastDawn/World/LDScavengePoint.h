#pragma once
#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "Systems/LDItemTypes.h" // FLDItemAmount（剩余物资/掉落表行）
#include "TimerManager.h"
#include "LDScavengePoint.generated.h"

class UBoxComponent;
class USceneComponent;
class UStaticMeshComponent;
class UMaterialInstanceDynamic;
class ALDDayNightCycle;
class ALDScavengePoint;

// 搜刮点类型：决定默认掉落表与占位拼装外形。关卡摆放表
// （create_main_level.py SCAVENGE_POINT_PLACEMENTS）逐点写
// ScavengeType，校验口径见 ld_validate_camp01.py。
UENUM(BlueprintType)
enum class ELDScavengeType : uint8
{
	WreckCar,    // 废车：废铁/汽油桶/弹药/旧世币
	JunkPile,    // 垃圾堆：纤维/废铁/木材/草药等杂料
	SupplyCrate, // 补给箱：食水/绷带/弹药，低概率配件
	MedicalCache // 医疗柜：绷带/消毒绷带/抗感染药剂/抗辐射片
};

// 掉落表一行：Chance01=1 为必出；Min/Max 为命中时数量区间。
// ItemId 必须已在物品表登记（Systems/LDItemTypes.cpp
// DefaultDefs），未登记的 Id 掷骰时跳过并警告——背包 AddItem
// 对未知物品拒收，留在点里只会变成永远拿不走的死物。
USTRUCT(BlueprintType)
struct LASTDAWN_API FLDScavengeLootEntry
{
	GENERATED_BODY()
	UPROPERTY(EditAnywhere, BlueprintReadWrite) FName ItemId = NAME_None;
	UPROPERTY(EditAnywhere, BlueprintReadWrite,
		meta = (ClampMin = "0.0", ClampMax = "1.0")) float Chance01 = 1.f;
	UPROPERTY(EditAnywhere, BlueprintReadWrite,
		meta = (ClampMin = "1")) int32 MinCount = 1;
	UPROPERTY(EditAnywhere, BlueprintReadWrite,
		meta = (ClampMin = "1")) int32 MaxCount = 1;
};

// 搜刮点存档（纯数据，无 UObject 引用，与 Systems/
// LDSystemSaveData.h 各结构同口径）。已接入存档（v20）：
// ULDSaveSubsystem 存档时全图收集 ExportState 进
// FLDWorldSaveData.ScavengePoints，读档按 PointId 对号
// ImportState；旧档（v19 及以前）无此数组且恢复侧按读入
// 版本 <20 整段跳过，搜刮点保持关卡初始满物资。PointId 是
// 唯一标记：关卡预置填 Scavenge_<区>_NN（见
// create_main_level.py SCAVENGE_POINT_PLACEMENTS）；留空则
// BeginPlay 按落点坐标派生 ScavengePoint_<X>_<Y>（手工摆放
// 兜底，同落点叠放两点会撞 Id，存档只捕获第一点并警告）。
// RemainingLoot 存「还没拿走的物资」本身（满包留剩余的
// 状态原样落盘）；空数组=已搜空，此时
// CooldownRemainingSeconds 是冷却剩余秒数（离线不结算：
// 读档后从剩余秒数继续倒计时，口径同雨水收集器离线蓄水；
// 黎明再生按恢复后的昼夜边沿走，不因离线跨天补刷）。
// LastDawnDay 是上次黎明再生守卫天数，ImportState 按恢复后
// 的昼夜落点重新认领（防读档误判跨天把已搜空点刷满，同
// 游商 StockDay 口径）。
USTRUCT(BlueprintType)
struct LASTDAWN_API FLDScavengePointSaveData
{
	GENERATED_BODY()
	UPROPERTY() FName PointId = NAME_None;
	UPROPERTY() TArray<FLDItemAmount> RemainingLoot;
	UPROPERTY() float CooldownRemainingSeconds = 0.f;
	UPROPERTY() int32 LastDawnDay = 0;
};

// 搜刮请求：玩家交互且点内有物资时广播，集成方（主角
// HandleScavengeRequested）逐项查背包 CapacityFor 后
// AddItem 入包、再回调 ConsumeLoot 扣点内剩余——满包/
// 超重装不下的部分留在点里不吞（与雨水收集器取水同口径，
// 不走 GrantItems 溢出暂存，点本身就是暂存）。未绑定监听
// 时 Interact 返回 false 无动作（本类不直接碰背包，与
// LDRainCollector/LDCropPlot 同口径；主角 Interact 分支会
// 先绑再调）。
DECLARE_DYNAMIC_MULTICAST_DELEGATE_TwoParams(FOnLDScavengeRequested, ALDScavengePoint*, Point, AActor*, Interactor);
// 点内物资变化（被拿走一部分/搜空/冷却或黎明再生）：UI
// 提示/标记听这个，不用轮询
DECLARE_DYNAMIC_MULTICAST_DELEGATE_OneParam(FOnLDScavengeLootChanged, ALDScavengePoint*, Point);

// ============================================================================
// 搜刮点（可搜刮容器：废车/垃圾堆/补给箱/医疗柜；末世生存
// 对标《明日之后》搜刮玩法，只借玩法不抄素材）
// - 闭环：交互搜刮 -> 物资逐项入包（满包不吞、剩余留点）
//   -> 搜空进冷却 -> 冷却到时或次日黎明再生新一批。汽油桶
//   GasCan 的废车搜刮来源在此接线（此前物品表注释「待搜刮
//   点系统接线」）：废车 45% 出 1 桶，摩托/发电机燃料多一
//   条野外来源；其余掉落 Id 全部取自物品表既有登记
//   （Scrap/Fiber/Food/Bandage/Ammo_*/OldCoin/配件等），
//   不编造新物品。
// - 再生口径：只再生已搜空的点。还剩物资的点黎明/冷却都
//   不补满——「留一件等黎明刷满」不能成为最优解（同
//   ALDGatherable 黎明再生口径）；玩家拿完最后一件才进
//   冷却池。冷却默认 1200 秒（20 分钟真实时间，骨架值待
//   真机手玩调），与黎明再生取先到者。
// - 手机架构：不开 Tick。冷却是一次性定时器；黎明边沿用
//   2 秒一拍（0.5Hz）低频检查读昼夜系统 IsNight/DayCount
//   （昼夜系统无黎明委托可绑，同游商口径），首拍随机错峰，
//   全图个位数点位一拍只是几次枚举/整数比较。交互时另做
//   一次同步黎明检查（睡眠跳时醒来立刻搜刮不吃 2 秒延迟）。
//   关卡无昼夜系统时只走冷却再生、不猜黎明（状态未知不猜，
//   同雨水收集器无天气口径），只警告一次。
// - 占位视觉不是白膜：引擎基础形（Cube/Cylinder/Sphere）
//   按类型拼装+灰黄低饱和末世色染色常驻——废车（车身+
//   车厢+四轮+锈蚀顶盖）、垃圾堆（土堆+杂物块+麻袋）、
//   补给箱（箱体+箱盖+绑带）、医疗柜（柜体+柜门+红十
//   字标贴片用暗红小块示意）。搜空后顶盖/箱盖/柜门掀开
//   （垃圾堆麻袋瘪下），一眼看出搜过没有。正式网格待
//   CC0 模型批次替换拼装件，数值/交互/存档口径不变。
// - 交互命名与主角对齐：主角 ALDPlayerCharacter::Interact()
//   射线命中 HitBox（Visibility 通道）后调本类 Interact，
//   与菜园/收集器同签名同口径；战斗按钮/物品栏布局不受
//   影响。搜空冷却中 Interact 返回 false，状态看
//   GetInteractPrompt（主角分支据此 Toast 提示）。
// ⚠️ 未编译验证（本机无 UE 环境），数值均为骨架值待真机手玩调。
// ============================================================================
UCLASS(Blueprintable)
class LASTDAWN_API ALDScavengePoint : public AActor
{
	GENERATED_BODY()
public:
	ALDScavengePoint();
	virtual void BeginPlay() override;
	virtual void EndPlay(const EEndPlayReason::Type EndPlayReason) override;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Scavenge")
	USceneComponent* Root = nullptr;
	// 拼装件（构造期建 6 件，BeginPlay 按类型定形染色；
	// 未用到的隐藏）。无碰撞、不投阴影（默认均衡档阴影
	// 预算留给建筑/角色），交互与防穿靠 HitBox。
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Scavenge")
	TArray<UStaticMeshComponent*> Parts;
	// 交互/阻挡盒：Visibility 供 Interact 射线命中、Pawn
	// 防穿模；不挡感染者/战斗射线（搜刮点不是掩体，同
	// 收集器/钓点口径）。盒体尺寸 BeginPlay 按类型调整。
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Scavenge")
	UBoxComponent* HitBox = nullptr;

	// 存档对号标记：关卡预置填唯一值；留空则 BeginPlay 按
	// 落点坐标派生（见存档结构注释）
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Scavenge")
	FName PointId = NAME_None;
	// 类型：决定默认掉落表与外形（改类型须在 BeginPlay 前，
	// 运行时改不重掷已生成物资）
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Scavenge")
	ELDScavengeType ScavengeType = ELDScavengeType::JunkPile;
	// 显示名（提示文案用）；留空按类型取默认名（废车/垃圾
	// 堆/补给箱/医疗柜）
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Scavenge")
	FText DisplayName;
	// 交互距离（cm，与主角 InteractRange 350、菜园/收集器对齐）
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Scavenge",
		meta = (ClampMin = "0.0"))
	float InteractRange = 350.f;
	// 搜空后冷却再生秒数（真实时间；黎明再生可能更早）。
	// 0 = 搜空后不走冷却、只等黎明（无昼夜系统时永不再生，
	// 配置自担）
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Scavenge|Loot",
		meta = (ClampMin = "0.0"))
	float RespawnCooldownSeconds = 1200.f;
	// 自定义掉落表：非空时覆盖类型默认表（关卡/蓝图逐点
	// 调参）；ItemId 须已在物品表登记
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Scavenge|Loot")
	TArray<FLDScavengeLootEntry> LootTable;

	UPROPERTY(BlueprintAssignable, Category = "Scavenge")
	FOnLDScavengeRequested OnScavengeRequested;
	UPROPERTY(BlueprintAssignable, Category = "Scavenge")
	FOnLDScavengeLootChanged OnLootChanged;

	// 统一交互入口（主角 Interact 射线命中本点时调用，与
	// 菜园/收集器同签名；Interactor 传空按玩家 Pawn 算
	// 距离）。先做一次同步黎明再生检查；点内有物资且有
	// 监听时广播 OnScavengeRequested 返回 true（集成方查
	// 容量入包后回调 ConsumeLoot）；已搜空/无监听/超距
	// 返回 false 无动作，状态看 GetInteractPrompt。
	UFUNCTION(BlueprintCallable, Category = "Scavenge|Interact")
	bool Interact(AActor* Interactor);
	// HUD 交互提示文案（如「搜刮废车」「废车已被搜空，
	// 黎明后或有新物资」）；文案暂为中文直写，未接本地化表
	UFUNCTION(BlueprintPure, Category = "Scavenge|Interact")
	FText GetInteractPrompt() const;

	// 点内剩余物资快照（集成方逐项查容量入包用）
	UFUNCTION(BlueprintPure, Category = "Scavenge")
	TArray<FLDItemAmount> GetRemainingLoot() const { return RemainingLoot; }
	UFUNCTION(BlueprintPure, Category = "Scavenge")
	bool HasLoot() const { return !RemainingLoot.IsEmpty(); }
	// 显示名（DisplayName 为空时按类型默认名）
	UFUNCTION(BlueprintPure, Category = "Scavenge")
	FText GetDisplayName() const;
	// 冷却剩余秒数（有物资或未进冷却时 0；提示/调试用，
	// 存档导出同口径）
	UFUNCTION(BlueprintPure, Category = "Scavenge")
	float GetCooldownRemainingSeconds() const;

	// 扣点内物资：集成方确认已入包 Count 件后调用，返回
	// 实际扣除件数（点内不足时只扣现有的，防串账）。扣到
	// 空自动进冷却+标脏+广播；部分扣除同样标脏（剩余
	// 物资随存档落盘）。本函数不入包，入包在集成方。
	UFUNCTION(BlueprintCallable, Category = "Scavenge")
	int32 ConsumeLoot(FName ItemId, int32 Count);
	// 立即再生一批物资（冷却到时/黎明边沿内部调用；调试/
	// 自动化验证也可直调）：清冷却定时器、按掉落表重掷、
	// 刷视觉、广播。点内还有物资时调用会整批覆盖——正常
	// 玩法路径只在搜空时触发，调试直调自担。
	UFUNCTION(BlueprintCallable, Category = "Scavenge")
	void RegenerateLoot();

	// 类型默认掉落表（LootTable 为空时用；静态供关卡脚本/
	// 文档核对与自动化验证读表，不掷骰）
	static TArray<FLDScavengeLootEntry> DefaultLootTable(ELDScavengeType Type);

	// 存档导出/导入（结构口径见 FLDScavengePointSaveData
	// 注释）。ImportState 不广播搜刮事件，只恢复剩余物资/
	// 冷却+刷视觉并同步黎明守卫；PointId 以本点配置/派生
	// 为准不被存档覆盖。须在 BeginPlay 之后调用（外形与
	// 黎明守卫在 BeginPlay 落地），且昼夜天数/时刻已恢复
	// （存档子系统顺序已保证）。
	FLDScavengePointSaveData ExportState() const;
	void ImportState(const FLDScavengePointSaveData& Data);

private:
	// 按掉落表掷一批物资进 RemainingLoot（同 Id 合并；
	// 未登记物品 Id 跳过并警告）。全表没掷中（概率表极端
	// 情况）时保底给第一行必出/首行 1 件，搜刮点永不空转
	// 一轮——玩家跑一趟必须有收获。
	void RollLoot();
	// 搜空进冷却：起一次性定时器（RespawnCooldownSeconds
	// <=0 时不起，只等黎明）；刷视觉+广播+标脏由调用方
	// 统一处理时序，这里只管定时器与状态位
	void StartCooldown(float Seconds);
	// 冷却到时：再生（黎明先到时定时器已被清，不会双刷）
	void HandleCooldownExpired();
	// 黎明检查一拍（2 秒定时器与 Interact 同步检查共用）：
	// 读昼夜边沿，夜->昼或跨天落白天且已搜空则再生；
	// 部分剩余不补满（见类注释）
	void CheckDawnRegen();
	// 昼夜系统弱引用解析（失效后每拍重试，找到为止只
	// 警告一次）
	ALDDayNightCycle* ResolveDayNight();
	// 按类型拼装外形（引擎基础形+染色，BeginPlay 一次；
	// 蓝图已给拼装件指定网格时不覆盖该件）
	void EnsureVisuals();
	// 按搜空/有物资刷顶盖开合（交互/扣除/再生/读档调用）
	void RefreshVisual();
	// 占位色写入（动态材质实例 Color/BaseColor/Tint 同名
	// 参数，与 LDRainCollector 占位色同口径；无 MID 时静默）
	void ApplyPlaceholderTint(UMaterialInstanceDynamic*& Mid,
		UStaticMeshComponent* MeshComp, const FLinearColor& Color);

	// 点内剩余物资（BeginPlay 掷骰生成；搜刮逐项扣除，
	// 满包剩余留在这里）
	TArray<FLDItemAmount> RemainingLoot;
	// 黎明守卫：上次已认领的黎明天数与上一拍昼夜状态
	// （同游商 LastRefreshDay/bWasNight 口径）
	int32 LastDawnDay = 0;
	bool bWasNight = false;
	bool bDawnGuardInit = false;
	bool bDayNightMissingWarned = false;
	// 顶盖件下标与闭合姿态（RefreshVisual 掀盖用；-1 =
	// 本类型无顶盖件，如垃圾堆麻袋走缩放）
	int32 LidPartIndex = -1;
	FTransform LidClosedTransform;
	// 昼夜系统弱引用（关卡单例；销毁自动失效，下拍重试）
	TWeakObjectPtr<ALDDayNightCycle> DayNight;
	// 占位动态材质（每件一个，缓存复用；UPROPERTY 防 GC）
	UPROPERTY(Transient)
	TArray<UMaterialInstanceDynamic*> PartTintMaterials;

	FTimerHandle CooldownTimer;
	FTimerHandle DawnCheckTimer;
};

#pragma once
#include "CoreMinimal.h"
#include "LDBuildPiece.h" // FLDPreviewPartLayout（占位拼装/ghost 共用布局表）
#include "Systems/LDItemTypes.h" // FLDItemAmount（建造造价）
#include "TimerManager.h"
#include "LDRainCollector.generated.h"

class UBoxComponent;
class UStaticMeshComponent;
class UStaticMesh;
class UMaterialInstanceDynamic;
class ALDWeatherSystem;
class ALDRainCollector;

// 雨水收集器存档（纯数据，无 UObject 引用，与 Systems/
// LDSystemSaveData.h 各结构同口径）。已接入存档（v9）：
// ULDSaveSubsystem 存档时全图收集 ExportState 进
// FLDWorldSaveData.RainCollectors，读档按 CollectorId 对号
// ImportState；旧档（v8 及以前）无此数组，收集器保持关卡初始
// 蓄水（InitialWaterUnits）。CollectorId 是唯一标记：关卡预置
// 两台填 Rain_Camp_01/02（见 create_main_level.py
// RAIN_COLLECTOR_PLACEMENTS）；玩家自建件关卡里没填 Id，
// BeginPlay 按落点坐标派生 RainCollector_Built_<X>_<Y>（读档时
// 建造系统按 BuildingData 同坐标重生、派生出同一 Id 对号恢复
// 蓄水；同落点叠放两台会撞 Id，存档只捕获第一台并警告）。
// 蓄水连续变化不标脏（下雨每 40 秒涨 1 份，标脏会让自动存
// 高频写盘，手机 IO 口径同 LDCropPlot 湿度），靠下一次存档
// 捕获当刻值；取水动了背包、由取水路径标脏。离线蓄水不结算：
// 存的是蓄水量本身，读档后从原值继续（口径同种植地块离线生长）。
USTRUCT(BlueprintType)
struct LASTDAWN_API FLDRainCollectorSaveData
{
	GENERATED_BODY()
	UPROPERTY() FName CollectorId = NAME_None;
	// 蓄水量（份，1 份 = 1 个 DirtyWater 物品；小数是蓄水进度）
	UPROPERTY() float WaterUnits = 0.f;
	// 以下三项为后续批次补登记（旧档无此字段时取默认值，
	// Health=-1 表示未记录、ImportState 不覆盖当前耐久）：
	// 关卡预置机无建造记录靠它恢复耐久，自建机与建造记录
	// 同刻导出一致；Location/Rotation 不传送、只校验偏差。
	UPROPERTY() FVector Location = FVector::ZeroVector;
	UPROPERTY() FRotator Rotation = FRotator::ZeroRotator;
	UPROPERTY() float Health = -1.f;
};

// 取水请求：玩家交互且有可取浑水时广播，集成方（主角
// HandleRainCollectRequested）先查背包
// ULDInventoryComponent::CapacityFor(WaterItemId) 再回调
// TryCollectWater(容量) 入包——满包时容量为 0、TryCollectWater
// 取 0 份，剩余浑水留在收集器里不吞（与收获满包口径的差别：
// 收获产出进溢出暂存，浑水留在桶里更直观、也不占暂存）。
// 未绑定监听时 Interact 返回 false 无动作（本类不直接碰背包，
// 与 LDCropPlot 同口径；主角 Interact 分支会先绑再调）。
DECLARE_DYNAMIC_MULTICAST_DELEGATE_TwoParams(FOnLDRainCollectRequested, ALDRainCollector*, Collector, AActor*, Interactor);
// 取水成功（蓝图接音效/粒子/UI 提示）：Count 为实际取走份数
DECLARE_DYNAMIC_MULTICAST_DELEGATE_ThreeParams(FOnLDRainWaterCollected, ALDRainCollector*, Collector, AActor*, Interactor, int32, Count);
// 蓄水整数份变化（涨满 1 份/蒸发掉 1 份/取水后）：UI 水位提示
// 听这个，不用轮询；小数进度变化不广播防刷屏
DECLARE_DYNAMIC_MULTICAST_DELEGATE_TwoParams(FOnLDRainWaterLevelChanged, ALDRainCollector*, Collector, float, Fill01);
// 暂停状态翻转（true=破损停集水）：HUD 小字/提示听这个，不轮询
DECLARE_DYNAMIC_MULTICAST_DELEGATE_TwoParams(FOnLDRainPausedChanged, ALDRainCollector*, Collector, bool, bPaused);

// ============================================================================
// 雨水收集器（营地设施，生存补水源；末世生存对标《明日之后》
// 雨水收集器，只借玩法不抄素材）
// - 水源闭环：下雨蓄浑水（DirtyWater，物品表已有）-> 玩家取水
//   入包 -> 篝火配方 CleanWater（浑水+木材，LDCraftingComponent
//   已有）烧开成净水。不直接产净水，不跳过烧水这一步。
// - 天气接口读真实状态：缓存关卡 ALDWeatherSystem 弱引用，
//   10 秒一拍读 CurrentWeather（ELDWeather::Rain 才蓄水），不
//   编造天气、不听委托（5 秒粒度足够，雨最短 180 秒）。关卡
//   无天气系统时不蓄水也不蒸发并警告一次（状态未知不猜）。
// - 数值（骨架值待真机手玩调）：容量 20 份（= DirtyWater 一格
//   堆叠上限，取满一桶正好一格）；下雨每 40 秒蓄 1 份，一场雨
//   180~420 秒（LDWeatherSystem BadMin/BadMax）约蓄 4~10 份，
//   两台营地预置一夜雨够烧几瓶净水但不溢出浪费太多。晴天缓慢
//   蒸发（开敞集雨盘+木桶，末世营地无密封盖）：每 600 秒蒸发
//   1 份，沙尘暴双倍（干热风），雾天不蒸发也不蓄水（雾滴量
//   太小不计）。蒸发催玩家雨后及时取水/烧水，但慢到不惩罚
//   短时离线；选蒸发而非不蒸发是为让「雨后回营取水」成为
//   节奏点，与作物缺水枯萎同属生存压力口径。
// - 破损停集：耐久 <= BrokenHealthFraction（30%，同风机/
//   织布机破损线）时集雨盘破裂漏水、雨天不再蓄水（已蓄
//   浑水照常可取、蒸发照常），修理回破损线以上自动恢复
//   （定时器每拍现查，集成方也可调 RefreshPauseState）。
// - 手机架构：不开 Tick。10 秒一拍（0.1Hz）定时器推进蓄水/
//   蒸发，首拍随机错峰；数值远距照常推进（远处收集器停蓄水
//   与玩家预期不符，同菜园生长口径），距离裁剪只裁视觉刷新
//   （水面高度，玩家远于 VisualCullDistance 不刷、靠近补刷、
//   交互强刷）。单台一拍只是几次浮点运算+一次天气枚举读。
// - 建造接线：继承 ALDBuildPiece 而非 AActor，是为让玩家自建
//   的收集器也有真逻辑——制作系统（LDCraftingComponent）产物
//   只能是背包物品、放不下设施，故「配方」走建造系统构件表
//   （ULDBuildingComponent::DefaultDefs 的 RainCollector 行，
//   造价引用 BuildCosts()：木板6+废铁5+纤维3、耐久
//   SuggestedMaxHealth=200，介于净水器 4/6/4·180 与织布机
//   8/4/4·180 之间——盘面桶箍吃废铁、支架吃木板、绑扎吃
//   纤维，露天设施耐久略高），其 PieceClass 显式指本类
//   C++ 路径，建造放置 Spawn 出的即本类本体、蓄水/取水/存档
//   全通；ghost 实形布局走 GetPlaceholderPartLayouts 共用表
//   （主线接 ghost 拼池时引用）。营地预置
//   两台与自建件同类同逻辑。拆除返还走建造系统通用口径。
// - 占位视觉不是白膜：集雨盘（引擎 Cylinder 压扁+倾斜）+
//   双支腿（Cube）染色拼装常驻，桶体走继承的 Mesh 组件：
//   蓝图/关卡指定网格优先；否则软引用 Kenney SurvivalKit
//   （CC0）barrel_open（开口桶，导入路径按 import_cc0_assets.py
//   推导，与 ALDWorkbench 同口径）归一化到约 110cm；网格未
//   导入/未 Cook 时回退 Cube 桶体+锈褐染色。水面圆盘随蓄水
//   量升降（灰蓝低饱和），空桶隐藏。正式网格不染色。
// - 交互命名与主角对齐：主角 ALDPlayerCharacter::Interact()
//   射线命中 HitBox（Visibility 通道）后调本类 Interact，与
//   菜园/工作台同签名同口径；战斗按钮/物品栏布局不受影响。
// ⚠️ 未编译验证（本机无 UE 环境），数值均为骨架值待真机手玩调。
// ============================================================================
UCLASS(Blueprintable)
class LASTDAWN_API ALDRainCollector : public ALDBuildPiece
{
	GENERATED_BODY()
public:
	ALDRainCollector();
	virtual void BeginPlay() override;
	virtual void EndPlay(const EEndPlayReason::Type EndPlayReason) override;

	// 建议建造造价（主线建造表行引用防漂移）：木板做支架、
	// 废铁做集雨盘面/桶箍、纤维绑扎；Id 实查物品表存在
	// （Plank 木板 / Scrap 废铁 / Fiber 纤维）
	static TArray<FLDItemAmount> BuildCosts();
	// 建议耐久（与构造 MaxHealth 一致，主线建造表行用）
	static constexpr float SuggestedMaxHealth = 200.f;
	// 占位拼装布局表（桶体+集雨盘+双支腿，Cube 缩放口径）：
	// 本体拼装与建造 ghost 实形预览共用同一张表不漂移。
	// 不含水面（空桶无水面，预览与实放一致）
	static const TArray<FLDPreviewPartLayout>& GetPlaceholderPartLayouts();

	// 集雨盘网格（引擎 Cylinder 压扁倾斜，构造期定形；蓝图可换）
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "RainCollector")
	UStaticMeshComponent* PanMesh = nullptr;
	// 水面圆盘：随蓄水量升降，空桶隐藏（见 RefreshVisual）
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "RainCollector")
	UStaticMeshComponent* WaterMesh = nullptr;
	// 集雨盘双支腿（Cube 染色拼装，撑起倾斜集雨盘）
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "RainCollector")
	UStaticMeshComponent* LegMeshA = nullptr;
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "RainCollector")
	UStaticMeshComponent* LegMeshB = nullptr;
	// 交互/阻挡盒：Visibility 供 Interact 射线命中、Pawn 防穿桶
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "RainCollector")
	UBoxComponent* HitBox = nullptr;

	// 存档对号标记：关卡预置填唯一值（Rain_Camp_01/02）；留空
	// 则 BeginPlay 按落点坐标派生（自建件口径，见存档结构注释）
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "RainCollector")
	FName CollectorId = NAME_None;
	// 交互距离（cm，与主角 InteractRange 350、菜园/工作台对齐）
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "RainCollector",
		meta = (ClampMin = "0.0"))
	float InteractRange = 350.f;
	// 视觉刷新裁剪距离（cm）：玩家远于此不刷水面（蓄水照常）
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "RainCollector",
		meta = (ClampMin = "0.0"))
	float VisualCullDistance = 6000.f;

	// 容量上限（份）：20 = DirtyWater 一格堆叠上限
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "RainCollector|Water",
		meta = (ClampMin = "1.0"))
	float CapacityUnits = 20.f;
	// 下雨蓄满 1 份的秒数（一场雨 180~420 秒约蓄 4~10 份）
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "RainCollector|Water",
		meta = (ClampMin = "1.0"))
	float FillSecondsPerUnit = 40.f;
	// 晴天蒸发 1 份的秒数（沙尘暴双倍速、雾天不蒸发，见类注释）
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "RainCollector|Water",
		meta = (ClampMin = "1.0"))
	float EvapSecondsPerUnit = 600.f;
	// 开局预置蓄水（份）：营地 01 台预置 4 份兼取水教学锚点，
	// 02 台 0 份靠下雨；读档后以存档为准不重刷
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "RainCollector|Water",
		meta = (ClampMin = "0.0"))
	float InitialWaterUnits = 0.f;
	// 取水产出的物品 Id（物品表已有 DirtyWater；篝火烧开成净水）
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "RainCollector|Water")
	FName WaterItemId = TEXT("DirtyWater");
	// 蓄水检查间隔（秒）：默认 10 秒 = 0.1Hz，手机低频口径
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "RainCollector|Water",
		meta = (ClampMin = "1.0"))
	float CheckIntervalSeconds = 10.f;
	// 破损阈值（耐久比例）：<= 本值停集水（同风机/织布机
	// 0.3 破损线口径），已蓄水可取、蒸发照常
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "RainCollector",
		meta = (ClampMin = "0.0", ClampMax = "1.0"))
	float BrokenHealthFraction = 0.3f;

	// 桶体网格软引用（只存路径不加载，BeginPlay 解析一次）；
	// 留空用 Kenney SurvivalKit barrel_open 默认路径
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "RainCollector|Visual")
	TSoftObjectPtr<UStaticMesh> TankMesh;
	// 桶体归一化目标最大边长（cm，软引用网格按包围盒缩放）
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "RainCollector|Visual",
		meta = (ClampMin = "30.0", ClampMax = "300.0"))
	float TargetSizeCm = 110.f;

	UPROPERTY(BlueprintAssignable, Category = "RainCollector")
	FOnLDRainCollectRequested OnRainCollectRequested;
	UPROPERTY(BlueprintAssignable, Category = "RainCollector")
	FOnLDRainWaterCollected OnRainWaterCollected;
	UPROPERTY(BlueprintAssignable, Category = "RainCollector")
	FOnLDRainWaterLevelChanged OnRainWaterLevelChanged;
	UPROPERTY(BlueprintAssignable, Category = "RainCollector")
	FOnLDRainPausedChanged OnPausedChanged;

	// 统一交互入口（主角 Interact 射线命中本台时调用，与菜园/
	// 工作台同签名；Interactor 传空按玩家 Pawn 算距离）。有可取
	// 浑水且有监听时广播 OnRainCollectRequested 返回 true（集成
	// 方查容量后回调 TryCollectWater）；无可取水/无监听/超距
	// 返回 false 无动作，状态看 GetInteractPrompt。
	UFUNCTION(BlueprintCallable, Category = "RainCollector|Interact")
	bool Interact(AActor* Interactor);
	// HUD 交互提示文案（如「取浑水 x6（蓄水 6/20）」「雨水收集器
	// （蓄水 0/20，下雨蓄水）」）；文案暂为中文直写，未接本地化表
	UFUNCTION(BlueprintPure, Category = "RainCollector|Interact")
	FText GetInteractPrompt() const;

	// 取水：实际取走 min(可取整数份, MaxUnits) 份并从蓄水扣除，
	// 返回取走份数（0 = 无水可取或 MaxUnits<=0，满包时集成方
	// 传 CapacityFor 结果 0 即不吞水、剩余留桶）。本函数不入包，
	// 集成方拿到返回值后 AddItem(WaterItemId, 返回值)；万一入包
	// 仍有剩余（容量预检与入包之间背包被改），把剩余经
	// AddWaterUnits 退回桶里。成功取走标脏合并自动存。
	UFUNCTION(BlueprintCallable, Category = "RainCollector")
	int32 TryCollectWater(int32 MaxUnits, AActor* Interactor);
	// 往桶里加水（入包剩余退回/调试注水）：钳到容量，返回实际
	// 加入份数（小数份可退，退回的是整数份但接口不限制）
	UFUNCTION(BlueprintCallable, Category = "RainCollector")
	float AddWaterUnits(float Units);
	// 快进模拟若干真实秒（按检查间隔分步，天气取当前缓存状态；
	// 无天气系统时无动作）：离线结算/调试/自动化验证用
	UFUNCTION(BlueprintCallable, Category = "RainCollector")
	void SimulateSeconds(float Seconds);

	UFUNCTION(BlueprintPure, Category = "RainCollector")
	float GetWaterUnits() const { return WaterUnits; }
	// 可取整数份（小数进度不算一份浑水）
	UFUNCTION(BlueprintPure, Category = "RainCollector")
	int32 GetCollectableUnits() const;
	UFUNCTION(BlueprintPure, Category = "RainCollector")
	float GetFill01() const;
	UFUNCTION(BlueprintPure, Category = "RainCollector")
	bool IsFull() const { return WaterUnits >= FMath::Max(CapacityUnits, 1.f); }
	// 当前是否在下雨（读缓存天气系统真实状态；无天气系统 false）
	UFUNCTION(BlueprintPure, Category = "RainCollector")
	bool IsRaining() const;

	// 机体是否破损（耐久 <= 破损线；现查耐久，修理后即恢复）
	UFUNCTION(BlueprintPure, Category = "RainCollector")
	bool IsBroken() const;
	// 是否暂停集水（仅破损一种暂停源；晴天不涨不是暂停）
	UFUNCTION(BlueprintPure, Category = "RainCollector")
	bool IsPaused() const { return IsBroken(); }
	// 立即重查暂停状态并刷视觉：集成方修理后调用可即时
	// 恢复集水，不必等下一拍；不调也行，定时器每拍现查
	UFUNCTION(BlueprintCallable, Category = "RainCollector")
	bool RefreshPauseState();
	// 拆除守卫：桶内无水才可拆（建造组件 CanDemolishPiece
	// 查，非空拒绝拆除防拆机吞水，同净水器口径）
	UFUNCTION(BlueprintPure, Category = "RainCollector")
	bool CanDemolish() const { return WaterUnits <= 0.01f; }
	// 拆除被拒原因（同织布机 GetDemolishBlockReason 口径）
	FString GetDemolishBlockReason() const
	{
		if (!CanDemolish())
		{
			return FString::Printf(
				TEXT("雨水收集器里还有浑水 x%d，先取走再拆"),
				GetCollectableUnits());
		}
		return FString();
	}

	// 存档导出/导入（结构口径见 FLDRainCollectorSaveData 注释）。
	// ImportState 不广播取水/水位事件，只恢复蓄水+刷视觉；
	// CollectorId 以本台配置/派生为准不被存档覆盖。须在
	// BeginPlay 之后调用（桶体视觉在 BeginPlay 落地）。
	FLDRainCollectorSaveData ExportState() const;
	void ImportState(const FLDRainCollectorSaveData& Data);

private:
	// 蓄水定时器一拍：读天气推进 StepWater 并按距离裁剪刷视觉
	void WaterCheck();
	// 推进 DeltaSeconds 的蓄水/蒸发（定时器与 SimulateSeconds
	// 共用，保证两条路径口径一致）；bRaining/bEvaporating 由
	// 调用方按天气状态算好传入
	void StepWater(float DeltaSeconds, bool bRaining, float EvapRateMultiplier);
	// 天气系统弱引用解析（BeginPlay 一次；失效后每拍重试，
	// 找到为止只警告一次）
	ALDWeatherSystem* ResolveWeather();
	// 桶体视觉落地：蓝图已指定网格不动；否则软引用加载+归一化，
	// 失败回退占位桶+锈褐染色（BeginPlay 一次）
	void ResolveTankVisual();
	// 集雨盘/支腿/水面占位拼装（引擎基础形+染色，BeginPlay 一次）
	void EnsureAssemblyVisuals();
	// 按蓄水量刷水面高度/显隐（交互/取水/近距定时器调用）
	void RefreshVisual();
	// 刷新暂停缓存（破损现查），翻转时广播 OnPausedChanged
	bool RefreshPausedCache(bool bBroadcast);
	// 整数份变化检测：变了广播水位事件（不标脏，见存档注释）
	void NotifyLevelIfIntegerChanged(int32 OldCollectable);
	// 占位色写入（动态材质实例 Color/BaseColor/Tint 同名参数，
	// 与 LDCropPlot 占位色调同口径；无 MID 时静默）
	void ApplyPlaceholderTint(UMaterialInstanceDynamic*& Mid,
		UStaticMeshComponent* MeshComp, const FLinearColor& Color);

	float WaterUnits = 0.f;
	bool bPausedCached = false;
	bool bTankPlaceholder = false;
	bool bWeatherMissingWarned = false;
	// 天气系统弱引用（关卡单例；销毁自动失效，下拍重试解析）
	TWeakObjectPtr<ALDWeatherSystem> Weather;
	// 占位动态材质（仅占位件创建；UPROPERTY 防 GC）
	UPROPERTY(Transient)
	UMaterialInstanceDynamic* TankTintMaterial = nullptr;
	UPROPERTY(Transient)
	UMaterialInstanceDynamic* PanTintMaterial = nullptr;
	UPROPERTY(Transient)
	UMaterialInstanceDynamic* WaterTintMaterial = nullptr;
	UPROPERTY(Transient)
	UMaterialInstanceDynamic* LegTintMaterialA = nullptr;
	UPROPERTY(Transient)
	UMaterialInstanceDynamic* LegTintMaterialB = nullptr;

	FTimerHandle WaterTimer;
};

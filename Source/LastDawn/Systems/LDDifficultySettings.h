#pragma once
#include "CoreMinimal.h"
#include "Kismet/BlueprintFunctionLibrary.h"
#include "LDDifficultySettings.generated.h"

// 难度三档（剧情 / 标准（默认）/ 末世）：
// - 标准档全部倍率 = 1.0，行为与难度系统接入前完全一致（恒等注入，
//   各注入点乘 1.0 不改变任何数值）；
// - 剧情档明显更易：感染者打人更轻、更脆，饥饿/口渴消耗更慢，
//   采集/掉落产量更高，感染累积更慢——给想看「长夜事件」故事、
//   不想被数值卡住的玩家；
// - 末世档明显更难：感染者更痛更肉、生存消耗更快、产量更低、
//   感染累积更快——给老手的高压生存体验。
// 数值表（骨架值，真机手玩后回校；改数值须同步设置面板文案）：
//               剧情   标准   末世
// 感染者伤害    0.60   1.00   1.50
// 感染者血量    0.75   1.00   1.40
// 生存消耗      0.60   1.00   1.40
// 采集/掉落产量 1.50   1.00   0.75
// 感染累积      0.50   1.00   1.60
// 取值理由：伤害/消耗/感染是「被动承压」项，剧情档砍到六成/五成
// 才有明显体感，末世档加五成/六成逼玩家用护甲、抗感染与营地
// 设施对冲；血量只动 ±25%~40%，避免剧情档一刀秒、末世档变
// 血牛磨时间；产量剧情档 +50% 让建造/制作节奏顺畅，末世档
// -25% 制造稀缺但不至于采一棵树只给 1 木头（注入点保底 1）。
//
// 持久化：与画质档/灵敏度同一通道——GameUserSettings.ini 的
// [LastDawn] 节（LDSettings::QualityConfigSection），键
// DifficultyTier（整型枚举值），重启保留；不进游戏存档、不升
// 存档版本（难度是玩家偏好不是世界状态，换档不该污染存档，
// 同一存档换难度继续玩合法）。无记录/记录损坏时默认标准档。
// 切换即时生效：倍率每次注入时现查本类（内存缓存当前档，
// SetDifficultyAndPersist 同步更新缓存），不需重启、不需重进
// 关卡；已存活个体的血量不回溯（见血量倍率注释）。
// 手机口径：纯静态查询、无 Tick、无定时器；查询只是读缓存枚举
// + switch，注入点多在低频路径（受击事件、0.25s 生存 Tick、
// 采集事件），零常驻开销。静默生效，不弹窗（锁帧/热降级提示
// 默认关的口径不变，难度切换只在设置面板内给高亮反馈）。
// ⚠️ 未编译验证（本机无 UE 环境）。
UENUM(BlueprintType)
enum class ELDDifficulty : uint8
{
	Story    UMETA(DisplayName = "剧情"),
	Standard UMETA(DisplayName = "标准"),
	Apocalypse UMETA(DisplayName = "末世")
};

UCLASS()
class LASTDAWN_API ULDDifficultySettings : public UBlueprintFunctionLibrary
{
	GENERATED_BODY()
public:
	// 当前难度（首次查询时从 ini 读入并缓存；无记录默认标准档）。
	UFUNCTION(BlueprintPure, Category = "LastDawn|Difficulty")
	static ELDDifficulty GetDifficulty();

	// 设置面板切档走这里：更新内存缓存（即时生效）+ 写 ini 持久化
	// （值没变不写盘，防闪存磨损，与音量/灵敏度同口径）。
	UFUNCTION(BlueprintCallable, Category = "LastDawn|Difficulty")
	static void SetDifficultyAndPersist(ELDDifficulty Difficulty);

	// ---- 当前档倍率（注入点用这组；标准档恒为 1.0）----
	// 感染者（含 Boss）对玩家造成的伤害倍率。已接通：
	// ULDDamageReceiverComponent::ApplyDamageInfo /
	// ApplyDamageWithoutReceiver（感染者→玩家时）与
	// ALDInfectedCharacter::TryAttack 直扣路径。
	UFUNCTION(BlueprintPure, Category = "LastDawn|Difficulty")
	static float GetInfectedDamageMultiplier();
	// 感染者血量倍率。已接通：ALDInfectedCharacter 以未缩放
	// 基准 BaseMaxHealth 统一注入——种类灌入
	// （ULDInfectedSpeciesComponent::ApplySpecies 传数据表值）、
	// Boss 重置（ALDBossCharacter::ResetForRaid 传数据表值）、
	// 刷怪导演刷出/池复用与夜袭/Boss 召唤无种类兜底
	// （ResetHealthForNewLife）、预置怪 BeginPlay（保血量
	// 比例）。MaxHealth 恒为基准 × 本倍率绝对赋值，从不乘
	// 已缩放值，池复用不叠乘；切档只影响之后刷出/复用的
	// 个体，已存活个体不回溯。读档不恢复感染者个体，无
	// 读档重复缩放。受击组件 FallbackMaxHealth 不缩放：
	// 感染者恒有生存组件，兜底血量不参与其结算。
	UFUNCTION(BlueprintPure, Category = "LastDawn|Difficulty")
	static float GetInfectedHealthMultiplier();
	// 生存消耗倍率（饥饿/口渴衰减）。已接通：
	// ULDSurvivalComponent 降频 Tick（仅玩家本体，感染者/NPC
	// 共用组件不吃难度）。只缩放衰减速率，不缩放饿死掉血速率
	// 本身（见底后掉血速度三档一致，难度差在「多久见底」）。
	UFUNCTION(BlueprintPure, Category = "LastDawn|Difficulty")
	static float GetSurvivalDecayMultiplier();
	// 采集/掉落产量倍率。已接通：ALDGatherable::Harvest 入包量
	// 与 ULDDamageReceiverComponent::SpawnLoot 掉落量（整数
	// 四舍五入、原量 >0 时保底 1，末世档不采空手）。
	UFUNCTION(BlueprintPure, Category = "LastDawn|Difficulty")
	static float GetYieldMultiplier();
	// 感染累积倍率。已接通：ULDInfectionComponent::
	// NotifyInfectedHit（感染者命中累积）；脏水/生肉/毒雾等
	// 主动/环境来源不吃难度（那是玩家自己的选择与区域风险）。
	UFUNCTION(BlueprintPure, Category = "LastDawn|Difficulty")
	static float GetInfectionGainMultiplier();

	// ---- 指定档倍率（设置面板文案/预览用，不读当前档）----
	UFUNCTION(BlueprintPure, Category = "LastDawn|Difficulty")
	static float GetInfectedDamageMultiplierFor(ELDDifficulty Difficulty);
	UFUNCTION(BlueprintPure, Category = "LastDawn|Difficulty")
	static float GetInfectedHealthMultiplierFor(ELDDifficulty Difficulty);
	UFUNCTION(BlueprintPure, Category = "LastDawn|Difficulty")
	static float GetSurvivalDecayMultiplierFor(ELDDifficulty Difficulty);
	UFUNCTION(BlueprintPure, Category = "LastDawn|Difficulty")
	static float GetYieldMultiplierFor(ELDDifficulty Difficulty);
	UFUNCTION(BlueprintPure, Category = "LastDawn|Difficulty")
	static float GetInfectionGainMultiplierFor(ELDDifficulty Difficulty);
};

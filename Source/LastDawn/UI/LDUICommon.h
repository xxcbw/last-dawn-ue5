#pragma once
#include "CoreMinimal.h"
#include "LDUICommon.generated.h"

class UTexture2D;

// 《最后曙光》触屏 UI 公共类型与配色。
// 美术方向（Docs/ArtDirection.md，用户 2026-12-31 定调「要有末世感」）：
// 灰黄/锈橙低饱和、脏污纸质/金属质感边框，避免鲜艳网游色；
// 可读性与不挡屏优先。正式贴图（脏污纸纹/锈蚀金属边框）由 WBP 换 Brush，
// 本文件颜色是无贴图时的 C++ 兜底色，也是 WBP 取色基准。
// 注：LDHUD.cpp Canvas 占位条的鲜艳色（亮蓝水分/亮绿体力）已被此配色取代。
//
// ⚠️ 未编译验证：本机无 UE 环境，API 按 UE 5.5 写，首次打开需编译修错。

// 战斗动作。硬规格：Attack/Aim/Jump/Sprint 主界面常驻，绝不进收纳盒；
// Interact/Flashlight 为常驻次级钮（沿 LDHUD.h 规格），同样不进收纳盒。
// Throttle/Brake/Dismount/Refuel 为骑乘驾驶四钮（尾部追加
// 不动既有值）：仅骑乘摩托时显示，与战斗钮同列常驻主界面、
// 绝不进收纳盒；油门/刹车靠 HUD NativeTick 读 IsHeld()
// 逐帧喂 SetDriveInput，加油点按走主角 TryRefuelMotorcycle
// 扣汽油桶（满油/无桶不扣，错误音+Toast）。Repair 为步行
// 近受损摩托时才出现的维修钮（尾部追加），与油门钮同槽
// 互斥显隐，点按走主角 TryRepairMotorcycle 扣废铁。
// Climb 为攀爬常驻战斗钮（尾部追加）：次级钮列蹲伏上方一格，
// 走近梯子/可攀爬墙面高亮、攀爬中变「脱离」，无可攀爬物置灰
// 不隐藏（同投掷钮无物口径），点按走主角 TryToggleClimb。
// ThrowMolotov/ThrowPipeBomb 为投掷物常驻战斗钮（尾部追加）：
// 次级钮列手电上方两格，钮面带背包计数，无物/冷却置灰不隐藏，
// 点按走战斗组件 TryThrowThrowable（见 LDTouchHUDWidget）。
UENUM(BlueprintType)
enum class ELDCombatAction : uint8
{
	Attack,
	Aim,
	Jump,
	Sprint,
	Interact,
	Flashlight,
	Throttle,
	Brake,
	Dismount,
	Refuel,
	Repair, // 步行近受损摩托维修（尾部追加，不挪既有值）
	ThrowMolotov, // 燃烧瓶投掷（尾部追加，常驻战斗钮）
	ThrowPipeBomb, // 土制手雷投掷（尾部追加，常驻战斗钮）
	Crouch, // 蹲伏切换（尾部追加，常驻战斗区次级钮）
	Climb, // 攀爬上梯/脱离（尾部追加，常驻战斗区次级钮）
	LaunchFlare, // 照明弹发射（尾部追加，常驻战斗钮，不进收纳盒）
	SwitchWeapon, // 切枪（尾部追加，常驻战斗钮，不进收纳盒）
	ThrowNoiseDecoy // 锈铃罐投掷（尾部追加，常驻战斗钮，不进收纳盒）
};

// 收纳盒条目。硬规格：只放非战斗功能。枚举里根本没有战斗项，
// 代码层面杜绝把战斗按钮塞进收纳盒。
UENUM(BlueprintType)
enum class ELDDrawerEntry : uint8
{
	Map,
	Chat,
	Settings,
	Quests,
	Backpack,
	CraftBuild, // 制作/建造面板（非战斗，HUD 内开关，见 LDCraftBuildWidget）
	Pause, // 暂停（非战斗，HUD 内打开游戏流程暂停态，见 LDGameFlowWidget）
	Achievements, // 成就列表（非战斗，HUD 内开关，见 LDAchievementListWidget；
	             // 追加在末尾不挪动既有枚举值）
	Camp, // 营地繁荣度（非战斗，HUD 内开关，见 LDCampProsperityWidget；
	      // 尾部追加，不挪动既有枚举值）
	Codex, // 图鉴/收集日志（非战斗，HUD 内开关，见 LDCodexWidget；
	       // 尾部追加，不挪动既有枚举值）
	Skills, // 技能熟练度（非战斗，HUD 内开关，见 LDSkillWidget；
	        // 尾部追加，不挪动既有枚举值）
	Forecast // 天气预报全文（非战斗，HUD 内开关，见
	         // LDWeatherForecastWidget；尾部追加，不挪动既有值）
};

UENUM(BlueprintType)
enum class ELDSurvivalStat : uint8
{
	Health,
	Food,
	Water,
	Stamina,
	BodyTemperature, // 体温 0~100，中性 50，两端危险（见 LDSurvivalBarWidget）
	Infection, // 感染值 0~100，越高越危险（与低值危险的生存项相反；
	          // 阶段着色由 HUD 按 ELDInfectionStage 覆盖，见
	          // LDTouchHUDWidget 感染条接线；为 0 时整条隐藏保清爽）
	Radiation, // 辐射值 0~100，越高越危险（尾部追加；阶段着色由 HUD
	          // 按 ELDRadiationStage 覆盖，见 LDTouchHUDWidget 辐射
	          // 条接线；为 0 时整条隐藏保清爽）
	MotorcycleFuel,   // 摩托油量 0~100（尾部追加；仅骑乘时在驾驶钮列
	                  // 上方显示，低油阈值由 HUD 按车 LowFuelThreshold 设）
	MotorcycleHealth  // 摩托耐久 0~MaxHealth（尾部追加；低耐久阈值
	                  // 由 HUD 按车 SmokingHealthFraction 设）
};

// 快捷栏一格的数据。ItemId=None 表示空格。
USTRUCT(BlueprintType)
struct LASTDAWN_API FLDHotbarSlotData
{
	GENERATED_BODY()

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "LastDawn|UI")
	FName ItemId = NAME_None;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "LastDawn|UI")
	FText DisplayName;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "LastDawn|UI")
	int32 Count = 0;

	// USTRUCT 里用裸指针不用 TObjectPtr：TObjectPtr 的正式支持范围是
	// UCLASS 的 UPROPERTY，放在 USTRUCT 里有 UHT 报错风险；结构体本身
	// 作为 UPROPERTY 持有时，内部对象指针同样被 GC 反射追踪，语义不变。
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "LastDawn|UI")
	UTexture2D* Icon = nullptr;

	// 食物腐败标记小字（HUD 按背包格新鲜度档位填，口径同背包格：
	// 不新鲜=病黄「不新鲜」、腐败=锈橙「腐败」；新鲜/非易腐/
	// 无新鲜度数据为空文本不标色）。本文件不 include 腐败组件头
	// （同感染阶段色口径，避免 UI 公共头拖 Systems 依赖），档位
	// 判定与颜色映射在 HUD 填数据处做，格子只负责显示。
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "LastDawn|UI")
	FText FreshnessLabel;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "LastDawn|UI")
	FLinearColor FreshnessColor = FLinearColor(1.f, 1.f, 1.f, 1.f);

	bool IsEmpty() const { return ItemId.IsNone(); }

	// 脏刷新比较：全等则不重绘该格。
	bool Equals(const FLDHotbarSlotData& Other) const
	{
		return ItemId == Other.ItemId && Count == Other.Count && Icon == Other.Icon
			&& DisplayName.EqualTo(Other.DisplayName)
			&& FreshnessLabel.EqualTo(Other.FreshnessLabel)
			&& FreshnessColor == Other.FreshnessColor;
	}
};

// 末世感配色（低饱和灰黄/锈橙）。Alpha 刻意压低：不挡屏优先。
namespace LDUIColors
{
	// 脏污炭黑褐面板底（半透明，中心画面让出来）
	inline const FLinearColor PanelDark(0.090f, 0.082f, 0.066f, 0.52f);
	inline const FLinearColor PanelDarkStrong(0.090f, 0.082f, 0.066f, 0.78f);
	// 锈蚀金属边框
	inline const FLinearColor RustBorder(0.420f, 0.270f, 0.160f, 0.90f);
	// 脏污纸面文字（灰黄纸）
	inline const FLinearColor PaperText(0.850f, 0.800f, 0.680f, 1.0f);
	inline const FLinearColor MutedText(0.620f, 0.580f, 0.480f, 1.0f);
	// 锈橙点缀（选中/按下/警示，仍低饱和）
	inline const FLinearColor RustAccent(0.720f, 0.380f, 0.180f, 1.0f);
	inline const FLinearColor AshYellow(0.660f, 0.580f, 0.360f, 1.0f);

	// 按钮三态底色
	inline const FLinearColor ButtonNormal(0.120f, 0.105f, 0.082f, 0.45f);
	inline const FLinearColor ButtonPressed(0.560f, 0.300f, 0.150f, 0.65f);
	inline const FLinearColor ButtonDisabled(0.120f, 0.105f, 0.082f, 0.22f);

	// 生存条：干血红 / 旧粮黄 / 灰青水 / 苔藓绿 / 冷灰蓝体温 /
	// 暗紫灰感染，全部压饱和（感染紫与五条既有色互不撞色，
	// 一眼能认出是「病」不是资源条）
	inline FLinearColor SurvivalColor(ELDSurvivalStat Stat)
	{
		switch (Stat)
		{
		case ELDSurvivalStat::Health:  return FLinearColor(0.620f, 0.220f, 0.180f, 0.92f);
		case ELDSurvivalStat::Food:    return FLinearColor(0.680f, 0.480f, 0.220f, 0.92f);
		case ELDSurvivalStat::Water:   return FLinearColor(0.320f, 0.480f, 0.500f, 0.92f);
		case ELDSurvivalStat::Stamina: return FLinearColor(0.450f, 0.550f, 0.320f, 0.92f);
		case ELDSurvivalStat::BodyTemperature: return FLinearColor(0.380f, 0.480f, 0.580f, 0.92f);
		case ELDSurvivalStat::Infection: return FLinearColor(0.450f, 0.320f, 0.480f, 0.92f);
		case ELDSurvivalStat::Radiation: return FLinearColor(0.550f, 0.620f, 0.180f, 0.92f);
		case ELDSurvivalStat::MotorcycleFuel:   return FLinearColor(0.580f, 0.560f, 0.220f, 0.92f); // 旧汽油橄榄黄
		case ELDSurvivalStat::MotorcycleHealth: return FLinearColor(0.500f, 0.360f, 0.240f, 0.92f); // 锈铁褐
		}
		return PaperText;
	}

	// 感染阶段色（HUD 按 ELDInfectionStage 映射后经
	// ULDSurvivalBarWidget::SetFillColorOverride 覆盖填充色；
	// 本文件不 include 感染组件头，避免每个 UI 头文件都拖进
	// Systems 依赖）：无症状暗紫灰弱化 -> 轻度病黄 -> 中度
	// 锈橙警示 -> 重度干血红提亮。不闪烁、不弹窗，静默口径。
	inline const FLinearColor InfectionNone(0.450f, 0.320f, 0.480f, 0.75f);
	inline const FLinearColor InfectionMild(0.620f, 0.560f, 0.240f, 0.92f);
	inline const FLinearColor InfectionModerate(0.800f, 0.420f, 0.160f, 0.95f);
	inline const FLinearColor InfectionSevere(0.780f, 0.200f, 0.150f, 0.97f);
	// 辐射条阶段色（与感染暗紫灰区分：黄绿->锈橙->干血红；
	// 填充色由 HUD 按阶段覆盖，安全档弱化）
	inline const FLinearColor RadiationMild(0.550f, 0.620f, 0.180f, 0.92f);
	inline const FLinearColor RadiationModerate(0.720f, 0.380f, 0.120f, 0.95f);
	inline const FLinearColor RadiationSevere(0.620f, 0.100f, 0.080f, 0.97f);

	// 低值警示：锈橙提亮一档（不闪烁、不弹窗，静默口径）
	inline const FLinearColor LowWarning(0.850f, 0.350f, 0.150f, 0.95f);
}

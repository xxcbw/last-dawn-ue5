#pragma once
#include "CoreMinimal.h"

// 触屏 HUD 布局规格（设计分辨率 2772×1280，REDMI K90 Max 横屏）。
// 所有尺寸为 UMG 设计单位：DPI 缩放按「短边=1280 时倍率 1.0」配置后
// （见 UI/README.md 集成点），设计单位与 2772×1280 物理像素 1:1。
// 动态分辨率降渲染像素不影响 UMG 布局（Slate 按视口逻辑尺寸排版）。
//
// 锚点总览（硬规格，用户定版，不得回退）：
// - 战斗按钮右下拇指区常驻，绝不进收纳盒（切枪钮在瞄准钮
//   正上方一格、与瞄准/跳跃同列，尺寸同 CombatButtonSize，
//   落位公式与坐标估算见 ULDTouchHUDWidget::ApplyLayout）；
// - 物品栏屏幕中间正下方（《我的世界》式快捷栏，8 格）；
// - 收纳盒左中侧边，只放地图/聊天/制作/建造/任务/背包/设置，盒内可点不遮战斗区
//   （放左侧的理由：右拇指全程管战斗+视角，左拇指开菜单互不打架；
//     且左上生存条、左下摇杆之间正好有空档）；
// - 左摇杆（浮动原点）+ 右半屏滑动转视角；
// - 生存条左上、小地图右上、天数/时段顶中；中心画面全部让出；
// - 任务追踪在小地图正下方（右缘），纯展示 HitTestInvisible，
//   不压战斗簇/物品栏/收纳盒（见 LDQuestTrackerWidget.h）。
// 完整锚点/尺寸表与不同宽高比策略见 UI/README.md。
//
// ⚠️ 未编译验证（本机无 UE 环境）。

struct FLDUILayoutSpec
{
	// 安全区默认内缩（挖孔/刘海侧未知、横屏左右翻转，左右对称取大值；
	// 运行时可由 ULDTouchHUDWidget::ApplySafeAreaInsets 覆盖为真值）
	float SafeLeft = 56.f;
	float SafeRight = 56.f;
	float SafeTop = 28.f;
	float SafeBottom = 28.f;

	// 左上生存条簇（锚左上；高=生命粗条30+饱食/水分/体力/体温/
	// 感染细条22×5+间距6×5=170，感染为 0 时感染条 Collapsed
	// 不占视觉但槽位保留、其余条不跳动；簇底 SafeTop+170=198，
	// 左中收纳盒上缘约 218，仍留 20 间隙，不挤战斗钮/物品栏。
	// 辐射条是感染条正下方的条件槽（y 204~226，为 0 隐藏、
	// 槽位固定），餐食增益小条随之顺延到 y 232~260；辐射显示
	// 时下缘与收纳盒上缘约 218 有短暂纵向重叠，收纳盒展开
	// 面板 Z 序更高会盖住辐射条下段，属瞬时遮挡、关盒恢复，
	// 辐射条 HitTestInvisible 永不挡触摸）
	FVector2D SurvivalSize{ 460.f, 170.f };
	float SurvivalBarHeight = 22.f;
	float SurvivalHealthBarHeight = 30.f;

	// 顶中天数/时段（锚顶中，align 0.5,0）
	FVector2D DayTextSize{ 420.f, 44.f };

	// 右上小地图（锚右上，align 1,0）
	FVector2D MinimapSize{ 300.f, 300.f };

	// 任务追踪（锚右上 align 1,0，小地图正下方 Gap 处；下缘约
	// SafeTop+300+16+148=492，远在右下战斗簇上缘（距底 488，
	// 即 y≈792）之上，不压战斗按钮/物品栏；无任务时 Collapsed）
	FVector2D QuestTrackerSize{ 520.f, 148.f };
	float QuestTrackerGapBelowMinimap = 16.f;

	// 左中收纳盒（锚左 0.42 高度处，align 0,0.5；含标签+面板总宽）
	FVector2D DrawerSize{ 384.f, 640.f }; // 11条目（含成就/图鉴/技能/营地/暂停）两列6行自适应（条高均分钳[96,160]、现钳96高×132宽、总高616，内高620刚好放下，见LDSideDrawerWidget）；加高会压左上生存簇，故保持，面板尺寸不变不挤战斗区
	float DrawerTabWidth = 84.f;
	float DrawerEntryHeight = 97.f; // 名义值，条目在面板内 Fill 均分

	// 左下摇杆触摸区（锚左下 align 0,1；浮动原点，底盘直径见下）
	FVector2D JoystickZoneSize{ 560.f, 640.f };
	float JoystickBaseDiameter = 340.f;
	float JoystickKnobDiameter = 144.f;

	// 物品栏（锚底中 align 0.5,1，距安全区底 20）
	int32 HotbarSlots = 8;
	float HotbarSlotSize = 116.f;
	float HotbarSlotGap = 8.f;
	float HotbarBottomOffset = 20.f;
	float HotbarWidth() const
	{
		return HotbarSlots * HotbarSlotSize + (HotbarSlots - 1) * HotbarSlotGap;
	}

	// 战斗簇（锚右下 align 1,1，偏移为距安全区右/下边缘的内缩）
	float CombatEdgeInset = 24.f;      // 攻击钮距右/下边缘
	float CombatGap = 28.f;            // 钮间间隙
	float AttackSize = 240.f;          // 攻击大钮 ≈12mm，右拇指主落点
	float CombatButtonSize = 168.f;    // 瞄准/跳跃/疾跑 ≈8.5mm
	float SecondaryButtonSize = 132.f; // 采集/手电次级钮
	// 次级钮列距右边缘：攻击+间隙+跳跃+间隙 之后。
	// 骑乘驾驶四钮（油门/刹车/下车/加油，仅骑乘显示）再往左一列
	// （四钮纵高 4×132+3×28=612，顶缘距底约 664、设计高
	// 1280 下不压右上小地图下缘 328）
	// （次级列内缩+次级钮宽+间隙）：标准档左缘约 x1936、底中
	// 物品栏右缘约 x1878 不重叠，紧凑档左缘约 x1556、物品栏
	// 右缘约 x1543 仍留小间隙；与战斗按钮同属常驻、不进收纳盒。
	float SecondaryColumnInset() const
	{
		return CombatEdgeInset + AttackSize + CombatGap + CombatButtonSize + CombatGap;
	}

	// 准星（锚正中，瞄准时显示）
	float CrosshairSize = 48.f;

	// Z 序：视角区最低（按钮永远先吃触摸），收纳盒最高
	static constexpr int32 ZLookArea = 0;
	static constexpr int32 ZJoystick = 1;
	static constexpr int32 ZInfo = 5;       // 生存条/小地图/天数（HitTestInvisible）
	static constexpr int32 ZHotbar = 10;
	static constexpr int32 ZCrosshair = 15;
	static constexpr int32 ZCombat = 20;
	static constexpr int32 ZDrawer = 30;
};

namespace LDUILayout
{
	// 设计宽高比 2772/1280 ≈ 2.166（20:9≈2.22、19.5:9≈2.167 同档）
	inline constexpr float DesignAspect = 2772.f / 1280.f;
	// 低于此宽高比（16:9=1.78、平板 4:3 等）切紧凑档，防物品栏与战斗簇相撞
	inline constexpr float CompactAspectThreshold = 1.90f;

	inline FLDUILayoutSpec StandardSpec()
	{
		return FLDUILayoutSpec{};
	}

	// 紧凑档：等高 1280 下 16:9 宽仅 2276，标准档物品栏(984)+战斗簇(624)
	// +摇杆区(560) 会挤撞；缩格子/按钮/小地图，锚点不变。
	inline FLDUILayoutSpec CompactSpec()
	{
		FLDUILayoutSpec S;
		S.SurvivalSize = FVector2D(380.f, 170.f); // 紧凑档只缩宽，条高同标准档
		S.MinimapSize = FVector2D(240.f, 240.f);
		S.QuestTrackerSize = FVector2D(440.f, 132.f);
		S.DrawerSize = FVector2D(344.f, 596.f); // 11条目两列6行自适应（条高钳96、总高616超内高576，盒内滚动，见LDSideDrawerWidget）
		S.DrawerEntryHeight = 96.f;
		S.JoystickZoneSize = FVector2D(480.f, 560.f);
		S.JoystickBaseDiameter = 300.f;
		S.JoystickKnobDiameter = 128.f;
		S.HotbarSlotSize = 96.f;
		S.HotbarSlotGap = 6.f;
		S.AttackSize = 204.f;
		S.CombatButtonSize = 144.f;
		S.SecondaryButtonSize = 116.f;
		S.CombatGap = 20.f;
		return S;
	}

	// 超宽（>2.3，如 21:9）：不拉伸控件，锚边元素贴边、物品栏居中，
	// 多出的宽度全给中心画面与右半屏视角区。
	inline FLDUILayoutSpec SpecForAspect(float Aspect)
	{
		return (Aspect > 0.f && Aspect < CompactAspectThreshold) ? CompactSpec() : StandardSpec();
	}
}

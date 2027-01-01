#pragma once
#include "CoreMinimal.h"
#include "GameFramework/HUD.h"
#include "LDHUD.generated.h"

// 触屏 HUD 规格（用户定版，UMG 控件必须按此布局）：
// - 横屏全屏；主界面清爽，中心画面让出来，不挡屏。
// - 战斗按钮（攻击/瞄准/跳跃/疾跑/采集/手电）主界面常驻，右下拇指区，
//   禁止塞进收纳盒。
// - 物品栏屏幕中间正下方（我的世界式快捷栏，8 格）。
// - 左侧虚拟摇杆移动，右侧拖动转视角。
// - 侧边收纳盒只放非战斗功能：地图/聊天/制作建造/任务/成就/营地/背包/设置/暂停，盒内可点、
//   不遮挡战斗区；点「设置」在 HUD 内打开画质三档面板（ULDSettingsWidget），
//   点「暂停」打开游戏流程暂停态（ULDGameFlowWidget，含主菜单/死亡态，
//   启动先显示主菜单）。
// - 左上生存条（生命/饱食/水分/体力/体温）+ 天数/时段；右上小地图/罗盘。
//
// 创建路径：TouchHUDClass 指定了 WBP 子类（WBP_TouchHUD，父类
// ULDTouchHUDWidget）就用蓝图版换贴图；未设置时默认直接用 C++ 类
// ULDTouchHUDWidget 创建——它自带 C++ 兜底布局，无蓝图的 Development APK
// 首启即有摇杆/战斗按钮/物品栏。Canvas 占位绘制仅在 UMG 创建失败时兜底
// （DrawHUD），不再是无蓝图时的默认画面。
class ULDTouchHUDWidget;

UCLASS()
class LASTDAWN_API ALDHUD : public AHUD
{
	GENERATED_BODY()
public:
	virtual void BeginPlay() override;
	virtual void DrawHUD() override;

	// 可选的触屏 HUD 蓝图（WBP_TouchHUD，父类 ULDTouchHUDWidget）；
	// 未设置时用 C++ 类 ULDTouchHUDWidget 默认创建，布局规格一致。
	UPROPERTY(EditAnywhere, Category="HUD") TSubclassOf<ULDTouchHUDWidget> TouchHUDClass;
	UPROPERTY(BlueprintReadOnly, Category="HUD") ULDTouchHUDWidget* TouchHUD = nullptr;
};

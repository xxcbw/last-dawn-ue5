#pragma once
#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "Blueprint/UserWidget.h"
#include "LDFastTravelWidget.generated.h"

class UBorder;
class UButton;
class UScrollBox;
class UTextBlock;
class ALDPlayerCharacter;
class ALDFastTravelSign;
class ALDMotorcycle;

DECLARE_DYNAMIC_MULTICAST_DELEGATE(FLDOnFastTravelClosed);
DECLARE_DYNAMIC_MULTICAST_DELEGATE_OneParam(FLDOnFastTravelFailed, FText, Reason);

// 快速旅行选择面板（C++ UMG，无 WBP 依赖，写法仿 ULDCodexWidget）：
// 主角 Interact 命中路牌经 HUD OpenFastTravel 懒创建打开，居中
// 1400×880（与背包/储物/交易面板同规格，不压右下战斗区、不压
// 中间正下方物品栏），面板互斥由 HUD 管（CloseAllPanels，暂停/
// 死亡自动关）。打开不暂停游戏（根 SelfHitTestInvisible，空白
// 触摸穿透到摇杆/视角，面板内列表与关闭按钮可点；战斗按钮
// 常驻不动）。
//
// 数据全部来自出发路牌的只读/判定接口，本面板不存旅行状态：
// GetTravelDestinations 填列表（距离升序，含本牌与未解锁行），
// 未解锁行遮名显「？？？」且不显费用/距离（不剧透区名），已解锁
// 行显名称+距离+旧世币费用；每行打开时 CanTravelTo 预检，
// 不可传行灰显禁用并在行内写明原因（夜间/夜袭/附近感染者/
// 币不够/就是本牌等，原因短句来自路牌侧）。点选调 TravelToSign
// （判定+扣币+传送在路牌侧）：成功广播 OnClosed 由 HUD 收起
// （成功 Toast 走路牌 OnTravelMessage 既有通道）；失败播 UI
// 错误音、广播 OnTravelFailed 给 HUD 转 Toast 报原因，并刷新
// 列表（状态可能已变，如夜幕落下/币被花掉）。
//
// 骑乘口径（2027-01-01 定版）：骑乘摩托时禁止快速旅行，须
// 先下车再传。理由：骑手 Attach 在车上、移动禁用/碰撞关/相机
// 在车上，路牌侧传送只挪玩家 Actor，附着未解会扣币却传不走
// 且状态全错位；自动下车再传等于替玩家把车弃在原地；带车
// 一起传要另做落点清障/相机/伙伴犬候选位避让，越面板层且
// 未验风险大。禁传时车就停在出发路牌旁（位置明确、存档按
// MotorcycleId 落盘），传回来取车，不丢车。面板开着时上车
// 是真实可达路径（开面板不暂停、走两步按交互上车），故三处
// 把关：RefreshAll 查一次骑乘态（全行灰显+行内原因+顶部
// 提示行）、绑该车 OnMountedChanged 事件（面板开着上下车
// 自动刷新行状态）、点选时复查（开面板后上车、行还亮着的
// 陈旧状态兜底，失败走 OnTravelFailed 转 Toast 报原因）。
// 正常路径骑乘中按交互是下车、开不了面板，本把关防的是
// 上述陈旧状态与将来其它开面板入口。
//
// 事件驱动、无 Tick、无轮询（手机省电口径）：只在打开、点选
// 失败与上下车事件时 RefreshAll 重建行（路牌/摩托个位数，
// 重建零成本）。
//
// 两种用法同其他面板：①纯 C++ CreateWidget 后挂 HUD Canvas，
// NativeConstruct 代码拼控件；②WBP 子类绑同名子控件换贴图字体
// （目的地行仍由 C++ 生成进 DestinationScroll）。
// ⚠️ 未编译验证（本机无 UE 环境）。
UCLASS(Blueprintable)
class LASTDAWN_API ULDFastTravelWidget : public UUserWidget
{
	GENERATED_BODY()
public:
	UPROPERTY(BlueprintAssignable, Category = "LastDawn|UI")
	FLDOnFastTravelClosed OnClosed;
	// 点选旅行失败：HUD 订阅转 Toast 报原因（错误音本面板已播）。
	UPROPERTY(BlueprintAssignable, Category = "LastDawn|UI")
	FLDOnFastTravelFailed OnTravelFailed;

	// 绑定玩家（HUD 创建面板与 BindToPlayer 时调用）。
	UFUNCTION(BlueprintCallable, Category = "LastDawn|UI")
	void BindToPlayer(ALDPlayerCharacter* InPlayer);

	// 设置出发路牌并刷新列表（HUD OpenFastTravel 调用）。
	UFUNCTION(BlueprintCallable, Category = "LastDawn|UI")
	void SetSign(ALDFastTravelSign* InSign);

	// 是否正绑着这块路牌（同牌重复交互只刷新不重开，HUD 用）。
	UFUNCTION(BlueprintPure, Category = "LastDawn|UI")
	bool IsBoundTo(const ALDFastTravelSign* InSign) const
	{
		return Sign.Get() == InSign && InSign != nullptr;
	}

	// 按出发路牌当前状态重建汇总与目的地列表。HUD 每次打开调用。
	UFUNCTION(BlueprintCallable, Category = "LastDawn|UI")
	void RefreshAll();

	// 关闭会话：清出发路牌引用（HUD 关面板/销毁时调用，防旧牌
	// 残留到下次打开误传）。
	UFUNCTION(BlueprintCallable, Category = "LastDawn|UI")
	void CloseSession();

protected:
	virtual void NativeConstruct() override;

	// WBP 可选绑定（同名，缺任一则整面板走 C++ 兜底生成，
	// 与图鉴面板 all-or-nothing 口径一致）。
	UPROPERTY(meta = (BindWidgetOptional)) TObjectPtr<UBorder> PanelBorder;
	UPROPERTY(meta = (BindWidgetOptional)) TObjectPtr<UTextBlock> SummaryText;
	UPROPERTY(meta = (BindWidgetOptional)) TObjectPtr<UButton> BtnClose;
	UPROPERTY(meta = (BindWidgetOptional)) TObjectPtr<UScrollBox> DestinationScroll;

private:
	void BuildFallbackIfNeeded();
	void PlayClick();
	// 玩家正骑的摩托（无则 nullptr）：扫全图摩托个位数查
	// GetRider 真值，只在 RefreshAll/点选时调用，无 Tick 轮询
	// （口径同主角死亡下车/路牌犬随传的一次性全图查）。
	ALDMotorcycle* FindRiddenMotorcycle() const;
	// 面板开着时上下车：自动刷新行状态（骑乘灰显/下车恢复）。
	// 绑定在 RefreshAll 发现骑乘时 AddUniqueDynamic 挂到该车
	// 上（个位数车、重复绑去重）；面板已关（Sign 已清）时
	// 不动作，防隐藏面板空转重建。
	UFUNCTION() void HandleMotorcycleMountedChanged(
		ALDMotorcycle* Motorcycle, AActor* Rider, bool bMounted);

	UFUNCTION() void HandleCloseClicked();
	// 目的地行点击：用按钮在 RowButtons 中的下标回查 RowSignIds
	// （动态委托无参数，口径同收纳盒条目）。
	UFUNCTION() void HandleDestinationClicked();

	TWeakObjectPtr<ALDPlayerCharacter> Player;
	TWeakObjectPtr<ALDFastTravelSign> Sign;
	// 当前列表行（与 RefreshAll 生成顺序一致；禁用行不可点，
	// 点选失败刷新后整表重建，不留旧下标）。
	UPROPERTY() TArray<TObjectPtr<UButton>> RowButtons;
	TArray<FName> RowSignIds;
};

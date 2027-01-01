#pragma once
#include "CoreMinimal.h"
#include "Blueprint/UserWidget.h"
#include "World/LDCandleStand.h" // FLDCandleFuelSnapshot / ELDCandleFuelType
#include "UI/LDUICommon.h"
#include "LDCandleFuelWidget.generated.h"

class UButton;
class UBorder;
class UTextBlock;

// 加料请求：玩家点「加蜂蜡 x1 / 加食用油 x1」时广播，
// FuelType 只会是 Beeswax / CookingOil（不会是 None）。
// 面板不扣背包、不碰烛台：集成方监听后按种类查背包数与
// Stand->GetFreeFuelCapacity()，调 AddFuel(1)/AddOilFuel(1)
// 按返回值扣对应物品（满仓返回值 0 不扣、背包无料不调
// Add 不扣），再 Refresh(新快照, 新背包数) 回刷本面板并
// 发 Toast（文案口径见 Docs/CandleStand.md §5.7）。
DECLARE_DYNAMIC_MULTICAST_DELEGATE_OneParam(FLDOnCandleAddFuelRequested,
	ELDCandleFuelType, FuelType);
// 取料请求：玩家点「取回蜂蜡 x1 / 取回食用油 x1」时广播，
// FuelType 只会是 Beeswax / CookingOil。取料规则（钮面
// 文案同口径）：正在燃烧的当前份不可取（须先熄灭，且
// 熄灭后若已部分烧过仍取不回）；未点燃时未动过的整份
// 可取；非当前种类的排队整份点燃中也可取。无整份可取
// 时对应钮置灰不广播（快照 Removable* 为 0），故广播到
// 集成方时快照口径下必有整份可取，仍须防竞态。集成方
// 顺序（背包满不吞、失败不扣）：先验距离，再查背包容量
// CapacityFor(对应物品 Id) >= 1，满则不调取料、不扣仓，
// Toast + SetFeedbackText 说明背包已满；容量够才调
// Stand->RetrieveFuel(FuelType, 1)，返回值 <=0 不入包，
// >0 后 AddItem(Id, 返回值)，入包仍有剩余须
// AddFuel/AddOilFuel 退回仓内；最后 Refresh(新快照, 新
// 背包数) 即时回刷仓量/剩余时间/钮可用态并 Toast
// （文案口径见 Docs/CandleStand.md §5.8）。
DECLARE_DYNAMIC_MULTICAST_DELEGATE_OneParam(FLDOnCandleRetrieveFuelRequested,
	ELDCandleFuelType, FuelType);
// 点燃/熄灭请求：面板内「点燃烛台 / 熄灭烛台」钮广播。
// 有此钮是为了点燃状态下交互开面板补料时不丢熄灭入口
// （单交互键原「已点燃->熄灭」改走面板后熄灭仍一键可达，
// 见 Docs/CandleStand.md §5.7 分流建议）。集成方调
// Stand->ToggleLit 后 Refresh + Toast；破损/空仓未点燃时
// 本钮置灰不广播（修理/加料各走各的入口）。
DECLARE_DYNAMIC_MULTICAST_DELEGATE(FLDOnCandleToggleLitRequested);
// 关闭钮广播：集成方监听后收起面板（HidePanel）并清当前
// 烛台引用。HidePanel 本身不广播，避免 HUD 互斥关闭时
// 回路递归（同 ULDTradeWidget::CloseTradeSession 口径）。
DECLARE_DYNAMIC_MULTICAST_DELEGATE(FLDOnCandleFuelPanelClosed);

// 烛台加料/取料面板（次级交互入口，轻量面板而非长按，
// 理由见 Docs/CandleStand.md §5.7）：显示当前蜡/油量与
// 共享仓剩余、当前燃烧种类与剩余时长、背包持有量，
// 「加蜂蜡 x1 / 加食用油 x1」两个大按钮（每点一次加
// 1 份，玩家可控不一次吞光食用油）、「取回蜂蜡 x1 /
// 取回食用油 x1」两个取料钮（每点取回 1 整份到背包，
// 规则见 FLDOnCandleRetrieveFuelRequested 注释；无整份
// 可取置灰并在钮面明说原因）、点燃/熄灭钮、关闭钮。
//
// 数据流单向：集成方 ShowPanel/Refresh 喂 FLDCandleFuelSnapshot
// （Stand->GetFuelSnapshot()）+ 背包蜡/油数，面板只显示与
// 广播请求，不持烛台/背包引用、不直接扣料（与烛台本体
// 「不碰背包」口径一致；储物/交易面板直连组件是其会话型
// 面板的先例，本面板是无状态快照型，不仿直扣）。
// 满仓：两加料钮置灰（SetIsEnabled(false) + 禁用底色），
// 状态行明说已满，不靠点击试错；背包没料：钮保持可点、
// 钮面标「背包 x0」，点击广播后由集成方 Toast 说明去哪
// 弄料（置灰会把「为什么加不了」藏起来，故没料不置灰）。
//
// 布局与遮挡：C++ 兜底面板 1000x720 锚屏幕中上（锚点
// 0.5,0.41，设计分辨率 2772x1280 下约占 x886..1886、
// y165..885），不压底中物品栏（上缘约 y1116）与右下战斗
// 常驻簇（次级钮列左缘约 x1936）；根 SelfHitTestInvisible，
// 面板外触摸穿透到摇杆/视角/战斗钮，打开不暂停游戏。
// 集成方落位时 Z 序须低于战斗钮层（紧凑宽高比下战斗簇
// 左移时按钮仍可点，见 Docs/CandleStand.md §5.7）。
// 事件驱动、无 Tick、无定时器：剩余时长是快照时刻值，
// 面板开着不逐秒跳动，加料/点燃/熄灭回调 Refresh 时更新
// （集成方也可在烛台 OnCandleStateChanged 时顺手 Refresh）。
// 默认隐藏，ShowPanel 才出现；配色沿 UI/LDUICommon.h
// （炭黑面板 + 锈边 + 纸黄字，低饱和末世感）。
//
// WBP 可选绑定：PanelBorder(Border)/StatusText(TextBlock)/
// DetailText(TextBlock)/FeedbackText(TextBlock)/
// AddWaxButton(Button)/AddOilButton(Button)/
// RetrieveWaxButton(Button)/RetrieveOilButton(Button)/
// ToggleLitButton(Button)/CloseButton(Button)，及各钮内
// 标签 AddWaxLabel/AddOilLabel/RetrieveWaxLabel/
// RetrieveOilLabel/ToggleLitLabel（TextBlock，动态文案
// 用，未绑则钮面文案静态、功能不受影响）。
// PanelBorder 与六钮未全绑则 C++ 兜底自建上述布局
// （旧 WBP 无取料钮时会整表走兜底布局，取料功能不丢）。
// ⚠️ 未编译验证（本机无 UE 环境），真机未验。
UCLASS(Blueprintable)
class LASTDAWN_API ULDCandleFuelWidget : public UUserWidget
{
	GENERATED_BODY()
public:
	UPROPERTY(BlueprintAssignable, Category = "LastDawn|UI")
	FLDOnCandleAddFuelRequested OnAddFuelRequested;
	UPROPERTY(BlueprintAssignable, Category = "LastDawn|UI")
	FLDOnCandleRetrieveFuelRequested OnRetrieveFuelRequested;
	UPROPERTY(BlueprintAssignable, Category = "LastDawn|UI")
	FLDOnCandleToggleLitRequested OnToggleLitRequested;
	UPROPERTY(BlueprintAssignable, Category = "LastDawn|UI")
	FLDOnCandleFuelPanelClosed OnClosed;

	// 打开面板并显示快照（WaxInBag/OilInBag 为背包持有量，
	// 集成方 CountItem 后传入，负数按 0 显示）。重复调用
	// 等同 Refresh 并保持打开；清掉上次反馈行。
	UFUNCTION(BlueprintCallable, Category = "LastDawn|UI")
	void ShowPanel(const FLDCandleFuelSnapshot& Snapshot,
		int32 WaxInBag, int32 OilInBag);

	// 按新快照回刷显示（加料/取料/点燃/熄灭结果回调后调用；
	// 不改变显隐，面板关着调也只更新内部文案）。不清反馈
	// 行，集成方要显结果文案时在 Refresh 之后调
	// SetFeedbackText。
	UFUNCTION(BlueprintCallable, Category = "LastDawn|UI")
	void Refresh(const FLDCandleFuelSnapshot& Snapshot,
		int32 WaxInBag, int32 OilInBag);

	// 收起面板（不广播 OnClosed，HUD 互斥/暂停/死亡关闭走
	// 这里；玩家点关闭钮才广播 OnClosed 通知集成方收尾）。
	UFUNCTION(BlueprintCallable, Category = "LastDawn|UI")
	void HidePanel();

	// 面板内反馈行（锈橙小字，如「背包里没有蜂蜡」与 Toast
	// 同文案双通道；传空文本清空）。ShowPanel 时自动清空。
	UFUNCTION(BlueprintCallable, Category = "LastDawn|UI")
	void SetFeedbackText(const FText& Text);

	UFUNCTION(BlueprintPure, Category = "LastDawn|UI")
	bool IsPanelShown() const { return bIsShown; }

protected:
	virtual void NativeConstruct() override;

	UPROPERTY(meta = (BindWidgetOptional)) TObjectPtr<UBorder> PanelBorder;
	UPROPERTY(meta = (BindWidgetOptional)) TObjectPtr<UTextBlock> StatusText;
	UPROPERTY(meta = (BindWidgetOptional)) TObjectPtr<UTextBlock> DetailText;
	UPROPERTY(meta = (BindWidgetOptional)) TObjectPtr<UTextBlock> FeedbackText;
	UPROPERTY(meta = (BindWidgetOptional)) TObjectPtr<UButton> AddWaxButton;
	UPROPERTY(meta = (BindWidgetOptional)) TObjectPtr<UButton> AddOilButton;
	UPROPERTY(meta = (BindWidgetOptional)) TObjectPtr<UButton> RetrieveWaxButton;
	UPROPERTY(meta = (BindWidgetOptional)) TObjectPtr<UButton> RetrieveOilButton;
	UPROPERTY(meta = (BindWidgetOptional)) TObjectPtr<UButton> ToggleLitButton;
	UPROPERTY(meta = (BindWidgetOptional)) TObjectPtr<UButton> CloseButton;
	UPROPERTY(meta = (BindWidgetOptional)) TObjectPtr<UTextBlock> AddWaxLabel;
	UPROPERTY(meta = (BindWidgetOptional)) TObjectPtr<UTextBlock> AddOilLabel;
	UPROPERTY(meta = (BindWidgetOptional)) TObjectPtr<UTextBlock> RetrieveWaxLabel;
	UPROPERTY(meta = (BindWidgetOptional)) TObjectPtr<UTextBlock> RetrieveOilLabel;
	UPROPERTY(meta = (BindWidgetOptional)) TObjectPtr<UTextBlock> ToggleLitLabel;
	// 点燃/熄灭钮标题（随状态切换文案，未绑则标题静态）
	UPROPERTY(meta = (BindWidgetOptional)) TObjectPtr<UTextBlock> ToggleLitTitleLabel;

private:
	void BuildFallbackIfNeeded();
	void BindButtons();
	// 按 LastSnapshot + 背包数刷全部文案与按钮可用态
	void ApplySnapshotToUI();
	UFUNCTION() void HandleAddWaxClicked();
	UFUNCTION() void HandleAddOilClicked();
	UFUNCTION() void HandleRetrieveWaxClicked();
	UFUNCTION() void HandleRetrieveOilClicked();
	UFUNCTION() void HandleToggleLitClicked();
	UFUNCTION() void HandleCloseClicked();

	FLDCandleFuelSnapshot LastSnapshot;
	int32 LastWaxInBag = 0;
	int32 LastOilInBag = 0;
	bool bIsShown = false; // ShowPanel 可在 NativeConstruct 前调，构造时不覆盖
	bool bButtonsBound = false;
};

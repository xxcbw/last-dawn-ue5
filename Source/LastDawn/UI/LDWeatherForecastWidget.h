#pragma once
#include "CoreMinimal.h"
#include "Blueprint/UserWidget.h"
#include "LDWeatherForecastWidget.generated.h"

class UBorder;
class UButton;
class UScrollBox;
class UTextBlock;
class ALDPlayerCharacter;
class ULDWeatherForecastComponent;

DECLARE_DYNAMIC_MULTICAST_DELEGATE(FLDOnWeatherForecastClosed);

// 天气预报全文面板（C++ UMG，无 WBP 依赖，写法仿 ULDCodexWidget）：
// 收纳盒「预报」条目开关（ELDDrawerEntry::Forecast），HUD 内懒
// 创建复用、居中 1400×880（与图鉴/技能/任务/背包面板同规格，
// 不压右下战斗区、不压中间正下方物品栏、战斗按钮常驻不动），
// 十一面板互斥由 HUD 管（CloseAllPanels，暂停/死亡自动关）。
// 打开不暂停游戏（根 SelfHitTestInvisible，空白触摸穿透到摇杆/
// 视角，面板内滚动列表/关闭按钮可点）。
//
// 数据全部来自玩家 ULDWeatherForecastComponent 的只读接口，本
// 面板不存预报状态、不自算第二套风险公式：GetForecastEntries
// （五事件今日状态/明日风险/概率区间/整行文案）、
// GetHeadlineText、GetFullForecastText（首行日期+明日季节）、
// GetForecastAccuracyTier（气象站档位提示）。概率只露组件给的
// 区间 RangeText，绝不显示 TomorrowProbability01 原值（保
// 「预报不是全知」，见 Docs/WeatherForecast.md §9.7）；来源
// 缺失（Unknown）的事件行如实灰显「暂无信号」，不编造无风险。
//
// 事件驱动、无 Tick、无轮询（手机省电口径）：绑
// OnForecastUpdated 刷新，但面板收起（Collapsed）时不重建列表
// （关面板零重建开销），HUD 每次打开调 RefreshAll 覆盖（含
// 打开前静默 RefreshForecast(false) 重算）。NativeDestruct 解绑。
//
// 两种用法同其他面板：①纯 C++ CreateWidget 后挂 HUD Canvas，
// NativeConstruct 代码拼控件；②WBP 子类绑同名子控件换贴图字体
// （条目行生成进 EntryScroll）。
// ⚠️ 未编译验证（本机无 UE 环境）。
UCLASS(Blueprintable)
class LASTDAWN_API ULDWeatherForecastWidget : public UUserWidget
{
	GENERATED_BODY()
public:
	UPROPERTY(BlueprintAssignable, Category = "LastDawn|UI")
	FLDOnWeatherForecastClosed OnClosed;

	// 绑定玩家并接其预报组件委托；HUD 创建面板与 BindToPlayer
	// 时调用。优先主角 WeatherForecast 字段、缺则按类查找。
	// 重复绑定同一玩家无副作用（AddUniqueDynamic）。
	UFUNCTION(BlueprintCallable, Category = "LastDawn|UI")
	void BindToPlayer(ALDPlayerCharacter* InPlayer);

	// 按预报组件当前缓存重建标题行、精度提示与五事件行。
	// HUD 每次打开时调用（打开时才刷新，无常驻 Tick）。
	UFUNCTION(BlueprintCallable, Category = "LastDawn|UI")
	void RefreshAll();

protected:
	virtual void NativeConstruct() override;
	virtual void NativeDestruct() override;

	// WBP 可选绑定（同名，缺任一则整面板走 C++ 兜底生成，
	// 与图鉴面板 all-or-nothing 口径一致）。
	UPROPERTY(meta = (BindWidgetOptional)) TObjectPtr<UBorder> PanelBorder;
	UPROPERTY(meta = (BindWidgetOptional)) TObjectPtr<UTextBlock> SummaryText;
	UPROPERTY(meta = (BindWidgetOptional)) TObjectPtr<UTextBlock> AccuracyText;
	UPROPERTY(meta = (BindWidgetOptional)) TObjectPtr<UButton> BtnClose;
	UPROPERTY(meta = (BindWidgetOptional)) TObjectPtr<UScrollBox> EntryScroll;

private:
	void BuildFallbackIfNeeded();
	void ResolveComponents();
	void UnbindDelegates();
	void PlayClick();

	UFUNCTION() void HandleCloseClicked();
	UFUNCTION() void HandleForecastUpdated(FText HeadlineText, FText FullText);

	TWeakObjectPtr<ALDPlayerCharacter> Player;
	TWeakObjectPtr<ULDWeatherForecastComponent> Forecast;
};

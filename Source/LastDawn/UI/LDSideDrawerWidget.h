#pragma once
#include "CoreMinimal.h"
#include "Blueprint/UserWidget.h"
#include "UI/LDUICommon.h"
#include "LDSideDrawerWidget.generated.h"

class UButton;
class UBorder;
class UScrollBox;
class UVerticalBox;
class UTextBlock;

DECLARE_DYNAMIC_MULTICAST_DELEGATE_OneParam(FLDOnDrawerEntryClicked, ELDDrawerEntry, Entry);
DECLARE_DYNAMIC_MULTICAST_DELEGATE_OneParam(FLDOnDrawerToggled, bool, bOpen);

// 侧边收纳盒：只放非战斗功能（地图/聊天/制作/建造/任务/成就/图鉴/技能/预报/营地/背包/设置/暂停）。
// 硬规格落实方式：
// - 条目类型是 ELDDrawerEntry，枚举里没有战斗项，API 层面塞不进战斗按钮；
// - 收起时只有一条 84 宽的侧边标签，面板 Collapsed，完全不挡画面/摇杆；
// - 展开时面板在左中（左上生存条与左下摇杆之间），不遮右下战斗区、
//   不遮右半屏视角区、不压底中物品栏（面板右缘远在物品栏左缘之
//   左，尺寸由 HUD 按 LDUILayout 给、本控件不放大）；盒内每项都是
//   真 Button，可点；
// - 条目布局（单列 Fill 每条过矮、手指偏挤，故两列）：条目 >4 时
//   两列排布，条高按参考可用高均分并钳在 [96,160]（见 .cpp 常
//   量）。现 12 条目两列 6 行（末行「设置/暂停」两条），均分
//   (576-8×5)/6≈89 已跌破最小高，条高钳在 96、每条约 132×96
//   （标准档）、总高 616：标准档内高 620 刚好放下无需滚动，紧凑
//   档内高 576 靠盒内 UScrollBox 滚动，不再继续压扁条目；
// - 根控件 SelfHitTestInvisible：空白处触摸穿透到摇杆/视角。
// 点条目默认自动收起（bAutoCollapseOnEntry），打开对应界面由游戏侧
// 监听 OnEntryClicked 处理，本控件不持有地图/聊天/设置界面本身。
// 无 Tick；展开/收起只切 Visibility（WBP 可加滑入动画，见 README）。
//
// WBP 可选绑定：ToggleButton(Button)/PanelBorder(Border)/
// EntryBox(VerticalBox)/EntryScroll(ScrollBox，可选；WBP 若把
// EntryBox 直接放面板里不套滚动，条目超高时靠 WBP 面板自身
// 高度容纳，C++ 兜底则自带滚动)。
// 不绑则 C++ 兜底生成：炭黑半透明面板 + 锈边 + 纸黄字条目。
// ⚠️ 未编译验证（本机无 UE 环境）。
UCLASS(Blueprintable)
class LASTDAWN_API ULDSideDrawerWidget : public UUserWidget
{
	GENERATED_BODY()
public:
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "LastDawn|UI")
	TArray<ELDDrawerEntry> Entries = {
		ELDDrawerEntry::Map, ELDDrawerEntry::Chat, ELDDrawerEntry::CraftBuild,
		ELDDrawerEntry::Quests, ELDDrawerEntry::Achievements, ELDDrawerEntry::Codex,
		ELDDrawerEntry::Skills, ELDDrawerEntry::Forecast, ELDDrawerEntry::Camp,
		ELDDrawerEntry::Backpack, ELDDrawerEntry::Settings, ELDDrawerEntry::Pause
	};

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "LastDawn|UI")
	bool bAutoCollapseOnEntry = true;

	UPROPERTY(BlueprintAssignable, Category = "LastDawn|UI")
	FLDOnDrawerEntryClicked OnEntryClicked;

	UPROPERTY(BlueprintAssignable, Category = "LastDawn|UI")
	FLDOnDrawerToggled OnDrawerToggled;

	UFUNCTION(BlueprintCallable, Category = "LastDawn|UI")
	void SetOpen(bool bInOpen);

	UFUNCTION(BlueprintCallable, Category = "LastDawn|UI")
	void ToggleOpen() { SetOpen(!bOpen); }

	UFUNCTION(BlueprintPure, Category = "LastDawn|UI")
	bool IsOpen() const { return bOpen; }

	static FText EntryLabel(ELDDrawerEntry Entry);

protected:
	virtual void NativeConstruct() override;

	UPROPERTY(meta = (BindWidgetOptional)) TObjectPtr<UButton> ToggleButton;
	UPROPERTY(meta = (BindWidgetOptional)) TObjectPtr<UBorder> PanelBorder;
	UPROPERTY(meta = (BindWidgetOptional)) TObjectPtr<UVerticalBox> EntryBox;
	// 条目滚动容器（C++ 兜底生成时套在 EntryBox 外；WBP 可绑同名
	// ScrollBox 并把 EntryBox 放进去，条目增多时盒内滚动）。
	UPROPERTY(meta = (BindWidgetOptional)) TObjectPtr<UScrollBox> EntryScroll;

private:
	void BuildFallbackIfNeeded();
	void BuildEntries();
	UFUNCTION() void HandleToggleClicked();
	// 条目按钮点击：用按钮名后缀索引回查 Entries（动态委托无参数）。
	UFUNCTION() void HandleEntryClicked();

	bool bOpen = false;
	bool bEntriesBuilt = false;

	UPROPERTY()
	TArray<TObjectPtr<UButton>> EntryButtons;
};

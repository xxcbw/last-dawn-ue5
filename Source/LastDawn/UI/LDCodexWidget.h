#pragma once
#include "CoreMinimal.h"
#include "Blueprint/UserWidget.h"
#include "Systems/LDCodexComponent.h" // ELDCodexCategory（页签分类）
#include "LDCodexWidget.generated.h"

class UBorder;
class UHorizontalBox;
class UButton;
class UScrollBox;
class UTextBlock;
class ALDPlayerCharacter;

DECLARE_DYNAMIC_MULTICAST_DELEGATE(FLDOnCodexClosed);

// 图鉴/收集日志面板（C++ UMG，无 WBP 依赖，写法仿
// ULDAchievementListWidget）：收纳盒条目开关（入口待集成层加
// ELDDrawerEntry::Codex，见 Docs/Codex.md），HUD 内懒创建复用、
// 居中 1400×880（与成就/任务/背包面板同规格，不压右下战斗区、
// 不压中间正下方物品栏），面板互斥由 HUD 管（CloseAllPanels）。
// 打开不暂停游戏（根 SelfHitTestInvisible，空白触摸穿透到摇杆/
// 视角，面板内页签/滚动列表/关闭按钮可点；战斗按钮常驻不动）。
//
// 数据全部来自玩家 ULDCodexComponent 的只读接口，本面板不存图鉴
// 状态、不改解锁：GetEntryIdsByCategory（已按 SortOrder 排序）、
// FindDef、IsUnlocked、GetUnlockedCount/GetTotalCount。四分类页签
// （感染者/动物/物品/地点）切换只重建当前分类列表；未解锁条目
// 显示「???」灰显（不剧透名称与描述），已解锁显示名称+一句话
// 描述、锈橙标记+暖色行底。顶部汇总「完成度 x/y」（总数按定义表
// 动态统计，不写死），页签文案带各分类 x/y。
//
// 事件驱动、无 Tick、无轮询（手机省电口径）：绑 OnEntryUnlocked
// 刷新，但面板收起（Collapsed）时不重建列表（采集高频解锁在关
// 面板时零重建开销），HUD 每次打开调 RefreshAll 覆盖（含读档
// ImportState 不广播的情况）。NativeDestruct 解绑。
//
// 两种用法同其他面板：①纯 C++ CreateWidget 后挂 HUD Canvas，
// NativeConstruct 代码拼控件；②WBP 子类绑同名子控件换贴图字体
// （页签按钮生成进 TabBox、条目行生成进 EntryScroll）。
// ⚠️ 未编译验证（本机无 UE 环境）。
UCLASS(Blueprintable)
class LASTDAWN_API ULDCodexWidget : public UUserWidget
{
	GENERATED_BODY()
public:
	UPROPERTY(BlueprintAssignable, Category = "LastDawn|UI")
	FLDOnCodexClosed OnClosed;

	// 绑定玩家并接其图鉴组件委托；HUD 创建面板与 BindToPlayer 时调用。
	// 图鉴组件本批未挂主角字段，内部用 FindComponentByClass 查找
	// （集成层在主角构造挂上组件即通）。重复绑定同一玩家无副作用
	// （AddUniqueDynamic）；换玩家重置到感染者页签。
	UFUNCTION(BlueprintCallable, Category = "LastDawn|UI")
	void BindToPlayer(ALDPlayerCharacter* InPlayer);

	// 按图鉴组件当前状态重建页签计数、完成度汇总与当前分类列表。
	// HUD 每次打开时调用。
	UFUNCTION(BlueprintCallable, Category = "LastDawn|UI")
	void RefreshAll();

	// 切到指定分类页签并刷新（页签按钮内部也走这里）。
	UFUNCTION(BlueprintCallable, Category = "LastDawn|UI")
	void SetCategory(ELDCodexCategory InCategory);

protected:
	virtual void NativeConstruct() override;
	virtual void NativeDestruct() override;

	// WBP 可选绑定（同名，缺任一则整面板走 C++ 兜底生成，
	// 与成就面板 all-or-nothing 口径一致）。
	UPROPERTY(meta = (BindWidgetOptional)) TObjectPtr<UBorder> PanelBorder;
	UPROPERTY(meta = (BindWidgetOptional)) TObjectPtr<UTextBlock> SummaryText;
	UPROPERTY(meta = (BindWidgetOptional)) TObjectPtr<UButton> BtnClose;
	UPROPERTY(meta = (BindWidgetOptional)) TObjectPtr<UHorizontalBox> TabBox;
	UPROPERTY(meta = (BindWidgetOptional)) TObjectPtr<UScrollBox> EntryScroll;

private:
	void BuildFallbackIfNeeded();
	void ResolveComponents();
	void UnbindDelegates();
	void PlayClick();
	void RefreshTabs();

	UFUNCTION() void HandleCloseClicked();
	UFUNCTION() void HandleTabInfected();
	UFUNCTION() void HandleTabAnimal();
	UFUNCTION() void HandleTabItem();
	UFUNCTION() void HandleTabLocation();
	UFUNCTION() void HandleEntryUnlocked(FName EntryId, ELDCodexCategory Category,
		FText Title, FText Description);

	TWeakObjectPtr<ALDPlayerCharacter> Player;
	TWeakObjectPtr<ULDCodexComponent> Codex;
	ELDCodexCategory CurrentCategory = ELDCodexCategory::Infected;
	// 四页签按钮（下标=ELDCodexCategory 值，生成进 TabBox）。
	UPROPERTY() TArray<UButton*> TabButtons;
};

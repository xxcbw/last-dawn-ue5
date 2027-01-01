#pragma once
#include "CoreMinimal.h"
#include "Blueprint/UserWidget.h"
#include "Systems/LDSkillComponent.h" // ELDSkillType（经验/升级委托签名）
#include "LDSkillWidget.generated.h"

class UBorder;
class UButton;
class UScrollBox;
class UTextBlock;
class ALDPlayerCharacter;

DECLARE_DYNAMIC_MULTICAST_DELEGATE(FLDOnSkillClosed);

// 技能熟练度面板（C++ UMG，无 WBP 依赖，写法仿 ULDCodexWidget /
// ULDAchievementListWidget）：收纳盒「技能」条目开关，HUD 内懒创建
// 复用、居中 1400×880（与图鉴/成就/任务面板同规格，不压右下战斗
// 区、不压中间正下方物品栏），十一面板互斥由 HUD 管
// （CloseAllPanels，暂停/死亡自动关）。打开不暂停游戏（根
// SelfHitTestInvisible，空白触摸穿透到摇杆/视角，面板内滚动列表
// 与关闭按钮可点；战斗按钮常驻不动）。
//
// 数据全部来自玩家 ULDSkillComponent（ALDPlayerCharacter::Skills）
// 的只读接口，本面板不存熟练度状态、不改经验/等级：五项技能各一
// 行（采集/战斗/建造/钓鱼/烹饪，顺序即 ELDSkillType），显示等级、
// 经验进度条（GetLevelProgress01）与「本级经验 x/y · 累计 z」
// （GetXPIntoCurrentLevel / GetXPRequiredForNextLevel /
// GetTotalXP；满级进度条满格、经验行显「已满级」）。当前增益文案
// 直接用组件 GetBenefitSummaryText（与升级 Toast 同一处口径，如
// 「采集产量 +4%」），本面板不自算倍率、不另写公式，组件调增益
// 数值时面板自动跟随。顶部汇总「总等级 x/50」（五项等级和，上限
// 按 SkillCount×MaxSkillLevel 动态算，不写死）。灰黄低饱和末世
// 配色（LDUIColors），满级行暖锈底区分。
//
// 事件驱动、无 Tick、无轮询（手机省电口径）：绑组件既有委托
// OnSkillXPChanged / OnSkillLevelUp 刷新，但面板收起（Collapsed）
// 时不重建列表（采集/击杀高频经验事件在关面板时零重建开销），
// HUD 每次打开调 RefreshAll 覆盖（含读档 ImportState 不广播的情
// 况）。组件加经验时先广播 OnSkillXPChanged（已带新等级）再逐级
// 广播 OnSkillLevelUp，两条都绑会同帧重建两次，故 RefreshAll 内
// 按五项等级+累计经验做签名去重：签名没变直接返回（打开面板时
// 无变化也零重建）。NativeDestruct 解绑。
//
// 两种用法同其他面板：①纯 C++ CreateWidget 后挂 HUD Canvas，
// NativeConstruct 代码拼控件；②WBP 子类绑同名子控件换贴图字体
// （技能行仍由 C++ 生成进 SkillScroll）。
// ⚠️ 未编译验证（本机无 UE 环境）。
UCLASS(Blueprintable)
class LASTDAWN_API ULDSkillWidget : public UUserWidget
{
	GENERATED_BODY()
public:
	UPROPERTY(BlueprintAssignable, Category = "LastDawn|UI")
	FLDOnSkillClosed OnClosed;

	// 绑定玩家并接其技能组件委托；HUD 创建面板与 BindToPlayer 时调用。
	// 重复绑定同一玩家无副作用（AddUniqueDynamic）；换玩家清签名去重。
	UFUNCTION(BlueprintCallable, Category = "LastDawn|UI")
	void BindToPlayer(ALDPlayerCharacter* InPlayer);

	// 按技能组件当前状态重建五行与顶部汇总（签名未变则跳过）。
	// HUD 每次打开时调用。
	UFUNCTION(BlueprintCallable, Category = "LastDawn|UI")
	void RefreshAll();

protected:
	virtual void NativeConstruct() override;
	virtual void NativeDestruct() override;

	// WBP 可选绑定（同名，缺任一则整面板走 C++ 兜底生成，
	// 与图鉴面板 all-or-nothing 口径一致）。
	UPROPERTY(meta = (BindWidgetOptional)) TObjectPtr<UBorder> PanelBorder;
	UPROPERTY(meta = (BindWidgetOptional)) TObjectPtr<UTextBlock> SummaryText;
	UPROPERTY(meta = (BindWidgetOptional)) TObjectPtr<UButton> BtnClose;
	UPROPERTY(meta = (BindWidgetOptional)) TObjectPtr<UScrollBox> SkillScroll;

private:
	void BuildFallbackIfNeeded();
	void ResolveComponents();
	void UnbindDelegates();
	void PlayClick();

	UFUNCTION() void HandleCloseClicked();
	UFUNCTION() void HandleSkillXPChanged(ELDSkillType Skill, int32 Level,
		int32 XPIntoLevel, int32 XPForNextLevel);
	UFUNCTION() void HandleSkillLevelUp(ELDSkillType Skill, int32 NewLevel,
		FText SkillName);

	TWeakObjectPtr<ALDPlayerCharacter> Player;
	TWeakObjectPtr<ULDSkillComponent> Skills;
	// 上次重建时的五项等级+累计经验签名：RefreshAll 签名相同
	// 跳过重建（升级双委托同帧只建一次、打开无变化零重建）。
	// 换玩家清空；收起期间不更新，打开时签名必变而重建。
	FString CachedSignature;
};

#pragma once
#include "CoreMinimal.h"
#include "Blueprint/UserWidget.h"
#include "LDAchievementListWidget.generated.h"

class UBorder;
class UButton;
class UScrollBox;
class UTextBlock;
class ALDCompanionDog;
class ALDPlayerCharacter;
class ULDAchievementComponent;

DECLARE_DYNAMIC_MULTICAST_DELEGATE(FLDOnAchievementListClosed);

// 成就列表面板（C++ UMG，无 WBP 依赖，写法仿 ULDQuestLogWidget）：
// 收纳盒「成就」条目开关，HUD 内懒创建复用、居中 1400×880
// （与任务/背包/制作面板同规格，不压右下战斗区、不压中间正下方
// 物品栏），十一面板互斥由 HUD 管（CloseAllPanels）。打开不暂停
// 游戏（根 SelfHitTestInvisible，空白触摸穿透到摇杆/视角，面板内
// 滚动列表与关闭按钮可点；战斗按钮常驻不动）。
//
// 数据全部来自玩家 ULDAchievementComponent（ALDPlayerCharacter::
// Achievement）的只读接口，本面板不存成就状态、不改解锁：
// GetAllAchievementIds + FindDef（名称/描述/分类/目标数）、
// IsUnlocked、GetProgress、GetUnlockedCount。全部 16 个成就都
// 列出（含未解锁，不藏条目）：按分类分组（战斗/生存/营地/探索，
// 未知分类排在已知分类之后），组内先已解锁、再按目标数与名称
// 稳定排序（定义表是 TMap，GetAllAchievementIds 顺序不保证）。
// 累计型（TargetCount>1）显示「进度 x/y」，一次性只显示状态；
// 已解锁锈橙标记+暖色行底，未解锁整行灰显（末世灰黄低饱和）。
// 顶部汇总「已解锁 x/16」（总数按定义表动态统计，不写死）。
//
// 事件驱动、无 Tick、无轮询（手机省电口径）：绑
// OnAchievementUnlocked / OnAchievementProgressChanged 刷新，
// 但面板收起（Collapsed）时只记进度快照不重建列表（采集/击杀
// 高频进度事件在关面板时零重建开销），HUD 每次打开调
// RefreshAll 覆盖（含读档 ImportState 不广播的情况）。
// 进度快照缓存的原因：委托参数里的 Current 是进度变化瞬间的
// 值，缓存后与 GetProgress 取大显示防回退。碎片进度读档首开
// 显 0 的问题已在组件侧修（计数落盘+读档校准，见
// ULDAchievementComponent::SyncFragmentProgressFromStory），
// RefreshAll 打开时还会先调一次校准兜底，快照只作双保险。
// 伙伴犬「长夜有伴」同理：读档恢复已收服犬不广播 OnAdopted、
// 本成就上线前已收服的存档无此 Id，RefreshAll 校准时按犬当前
// IsAdopted 静默补解锁（SyncCompanionDogAdopted，口径见成就
// 组件头文件），首开面板即显已解锁、不弹 Toast。犬弱引用
// 缓存后只查状态，不在每次刷新时扫全图（见 CachedDog）。
// NativeDestruct 解绑。
//
// 两种用法同其他面板：①纯 C++ CreateWidget 后挂 HUD Canvas，
// NativeConstruct 代码拼控件；②WBP 子类绑同名子控件换贴图字体
// （成就行仍由 C++ 生成进 AchievementScroll）。
// ⚠️ 未编译验证（本机无 UE 环境）。
UCLASS(Blueprintable)
class LASTDAWN_API ULDAchievementListWidget : public UUserWidget
{
	GENERATED_BODY()
public:
	UPROPERTY(BlueprintAssignable, Category = "LastDawn|UI")
	FLDOnAchievementListClosed OnClosed;

	// 绑定玩家并接其成就组件委托；HUD 创建面板与 BindToPlayer 时调用。
	// 重复绑定同一玩家无副作用（AddUniqueDynamic）；换玩家清进度快照。
	UFUNCTION(BlueprintCallable, Category = "LastDawn|UI")
	void BindToPlayer(ALDPlayerCharacter* InPlayer);

	// 按成就组件当前状态重建分组列表与顶部汇总。HUD 每次打开时调用。
	UFUNCTION(BlueprintCallable, Category = "LastDawn|UI")
	void RefreshAll();

protected:
	virtual void NativeConstruct() override;
	virtual void NativeDestruct() override;

	// WBP 可选绑定（同名，缺任一则整面板走 C++ 兜底生成，
	// 与任务面板 all-or-nothing 口径一致）。
	UPROPERTY(meta = (BindWidgetOptional)) TObjectPtr<UBorder> PanelBorder;
	UPROPERTY(meta = (BindWidgetOptional)) TObjectPtr<UTextBlock> SummaryText;
	UPROPERTY(meta = (BindWidgetOptional)) TObjectPtr<UButton> BtnClose;
	UPROPERTY(meta = (BindWidgetOptional)) TObjectPtr<UScrollBox> AchievementScroll;

private:
	void BuildFallbackIfNeeded();
	void ResolveComponents();
	void UnbindDelegates();
	void PlayClick();

	UFUNCTION() void HandleCloseClicked();
	UFUNCTION() void HandleAchievementUnlocked(FName AchievementId, FText Title, FText Description);
	UFUNCTION() void HandleAchievementProgressChanged(FName AchievementId, int32 Current, int32 Target);

	TWeakObjectPtr<ALDPlayerCharacter> Player;
	// 伙伴犬弱引用缓存：首次 RefreshAll 扫到后缓存，后续刷新
	// 只查 IsAdopted 做补解锁校准，不重复 GetAllActorsOfClass
	// 扫全图（面板开着时高频进度事件也会触发 RefreshAll）；
	// 犬被销毁/切关卡后弱引用失效，下次刷新自动重扫。
	TWeakObjectPtr<ALDCompanionDog> CachedDog;
	TWeakObjectPtr<ULDAchievementComponent> Achievement;
	// 进度委托快照（AchievementId -> 最近一次 Current）：显示时
	// 与 GetProgress 取大防回退、钳到 TargetCount。换玩家清空。
	TMap<FName, int32> ProgressSnapshot;
};

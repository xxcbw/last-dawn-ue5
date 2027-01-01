#pragma once
#include "CoreMinimal.h"
#include "Blueprint/UserWidget.h"
#include "LDRadioLogWidget.generated.h"

class UBorder;
class UButton;
class UScrollBox;
class UTextBlock;
class ALDPlayerCharacter;

DECLARE_DYNAMIC_MULTICAST_DELEGATE(FLDOnRadioLogClosed);

// 营地电台面板（C++ UMG，无 WBP 依赖，写法仿 ULDBackpackWidget）：
// 收纳盒「聊天」条目开关。此前该条目只广播 OnDrawerEntryClicked、
// 无任何监听方，点击等于死按钮。本作是单机版、没有联机聊天后端，
// 本面板绝不假装能发消息：如实定位为「营地电台日志」，底部小字
// 注明「联机聊天未接入，此处为营地电台日志」，无输入框、无发送钮。
// HUD 内懒创建复用、居中 1400×880（与背包/制作面板同规格，不压
// 右下战斗区、不压中间正下方物品栏），六面板互斥由 HUD 管。
// 打开不暂停游戏（根 SelfHitTestInvisible，空白触摸穿透到摇杆/
// 视角；战斗按钮常驻不动）。
//
// 日志行全部按真实游戏状态生成，不编造剧情进展：
// - 当前章节：ULDStoryComponent::GetCurrentChapter + 章节标题
//   （FindChapter 查 CH1~CH6 定义，查不到只显示第几章）；
// - 曙光天数与「曙光一日」阶段：ULDQuestComponent::GetDawnDay；
// - 已清剿区域数：剧情计数器 zones_cleared（0~7）；
// - 5 名 NPC 委托链当前环：GetNpcChainCurrentQuest
//   （NPC_SHEN/TANG/CHUI/LIN/MAN，显示名查 FindNpcChain 定义、
//   回退 Docs/Story.md §4 定稿名；当前环任务标题查任务定义，
//   链完成如实写已完成）；
// - 夜袭存活：GetDawnDay().bNightRaidSurvived。
// 打开时刷新即可：无 Tick、无定时器、无委托常驻监听
// （手机省电口径；状态变化下次打开自然反映）。
//
// 追加日志行（2027-01-01 集成批）：AppendLogEntry 存入
// 外部事件日志（如无线电求救 OnRadioLogEntry 转接），
// RefreshAll 在现生成行之后按追加顺序显示，面板未构造/
// 未打开时先存着、打开刷新即显示。追加行只存内存不进
// 存档（事件日志口径），上限 30 行滚动淘汰最旧，防长局
// 无限累积。现生成口径不变，追加行不冒充状态行。
//
// 两种用法同其他面板：①纯 C++ CreateWidget 后挂 HUD Canvas，
// NativeConstruct 代码拼控件；②WBP 子类绑同名子控件换贴图字体
// （日志行仍由 C++ 生成进 LogScroll）。
// ⚠️ 未编译验证（本机无 UE 环境）。
UCLASS(Blueprintable)
class LASTDAWN_API ULDRadioLogWidget : public UUserWidget
{
	GENERATED_BODY()
public:
	UPROPERTY(BlueprintAssignable, Category = "LastDawn|UI")
	FLDOnRadioLogClosed OnClosed;

	// 绑定玩家（日志数据来源）；HUD 创建面板与 BindToPlayer 时调用。
	UFUNCTION(BlueprintCallable, Category = "LastDawn|UI")
	void BindToPlayer(ALDPlayerCharacter* InPlayer);

	// 按当前游戏状态重建日志行。HUD 每次打开时调用。
	UFUNCTION(BlueprintCallable, Category = "LastDawn|UI")
	void RefreshAll();

	// 追加一条外部事件日志行（求救信号/获救/中断等无线电
	// 行）：存入追加清单并立即 RefreshAll（面板已构造时
	// 打开中也能看到新行；未构造时 RefreshAll 空转、行
	// 先存着，构造/打开时显示）。空文本忽略；超过上限
	// 淘汰最旧行。不进存档。
	UFUNCTION(BlueprintCallable, Category = "LastDawn|UI")
	void AppendLogEntry(const FText& LogLine);

protected:
	virtual void NativeConstruct() override;

	// WBP 可选绑定（同名，缺任一则整面板走 C++ 兜底生成，
	// 与背包面板 all-or-nothing 口径一致）。
	UPROPERTY(meta = (BindWidgetOptional)) TObjectPtr<UBorder> PanelBorder;
	UPROPERTY(meta = (BindWidgetOptional)) TObjectPtr<UScrollBox> LogScroll;
	UPROPERTY(meta = (BindWidgetOptional)) TObjectPtr<UTextBlock> FooterText;
	UPROPERTY(meta = (BindWidgetOptional)) TObjectPtr<UButton> BtnClose;

private:
	void BuildFallbackIfNeeded();
	void PlayError();
	void PlayClick();

	UFUNCTION() void HandleCloseClicked();

	TWeakObjectPtr<ALDPlayerCharacter> Player;
	// 外部追加日志行（见 AppendLogEntry；RefreshAll 现生成
	// 行之后显示，不进存档，上限滚动淘汰）
	TArray<FText> AppendedLogEntries;
	static constexpr int32 MaxAppendedLogEntries = 30;
};

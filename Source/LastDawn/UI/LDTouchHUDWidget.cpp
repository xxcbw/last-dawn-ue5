#include "UI/LDTouchHUDWidget.h"
#include "Audio/LDAudioManager.h"
#include "Styling/SlateColor.h"
#include "Styling/SlateTypes.h" // FSlateFontInfo（感染阶段标签字号）
#include "UI/LDSurvivalBarWidget.h"
#include "UI/LDHotbarWidget.h"
#include "UI/LDTouchButtonWidget.h"
#include "UI/LDSideDrawerWidget.h"
#include "UI/LDMinimapWidget.h"
#include "UI/LDQuestTrackerWidget.h"
#include "UI/LDVirtualJoystickWidget.h"
#include "UI/LDLookAreaWidget.h"
#include "UI/LDSettingsWidget.h"
#include "UI/LDCraftBuildWidget.h"
#include "UI/LDBackpackWidget.h"
#include "UI/LDQuestLogWidget.h"
#include "UI/LDWorldMapWidget.h"
#include "UI/LDRadioLogWidget.h"
#include "UI/LDAchievementListWidget.h"
#include "UI/LDCampProsperityWidget.h"
#include "UI/LDCodexWidget.h"
#include "UI/LDSkillWidget.h"
#include "UI/LDWeatherForecastWidget.h"
#include "UI/LDFastTravelWidget.h"
#include "Components/Button.h" // 收纳盒成就条目文案补丁（GetContent）
#include "UI/LDGameFlowWidget.h"
#include "UI/LDSleepFadeWidget.h"
#include "World/LDBedroll.h"
#include "UI/LDTutorialHintWidget.h"
#include "UI/LDToastWidget.h"
#include "UI/LDBossHealthWidget.h"
#include "UI/LDCompassWidget.h"
#include "UI/LDScopeWidget.h"
#include "Combat/LDBossCharacter.h"
#include "UI/LDStorageChestWidget.h"
#include "UI/LDDogSaddlebagWidget.h"
#include "UI/LDTradeWidget.h"
#include "Systems/LDAchievementComponent.h"
#include "Systems/LDCodexComponent.h"
#include "Systems/LDStealthComponent.h" // 蹲伏钮 OnCrouchChanged
#include "World/LDBloodMoonManager.h"
#include "Systems/LDWetnessComponent.h" // 雨天湿身小字/消息 Toast
#include "Systems/LDLightAttractionComponent.h" // 夜间光源暴露消息 Toast
#include "Systems/LDAcidRainComponent.h" // 酸雨小字/消息 Toast
#include "Systems/LDColdSnapComponent.h" // 寒潮小字/消息 Toast
#include "Systems/LDWindFieldComponent.h" // 风场小字（GetWindFieldSummary）
#include "Systems/LDSeasonComponent.h" // 四季天数行短标/消息 Toast/电台日志
#include "Systems/LDAmmoCoatingComponent.h" // 涂层小字
#include "Systems/LDWeatherForecastComponent.h" // 预报头条/Toast/电台日志
#include "World/LDRootCellar.h" // 地窖面板入口
#include "Systems/LDMapExplorationComponent.h" // 地图迷雾探索里程碑 Toast/电台日志+小地图标记过滤
#include "World/LDDistressSignal.h" // 求救消息 Toast/电台日志转接
#include "Combat/LDNightRaidManager.h" // 夜袭战报委托/文本格式化
#include "Components/Border.h" // 夜袭战报面板底板
#include "World/LDFastTravelSign.h"
#include "World/LDSpawnDirector.h"
#include "LDQualitySettings.h"
#include "World/LDStorageChest.h"
#include "World/LDWanderingTrader.h"
#include "World/LDFishingSpot.h"
#include "World/LDTripwireAlarm.h"
#include "World/LDDeathCache.h" // 遗物包静态事件 Toast
#include "World/LDSnareTrap.h" // 捕兽陷阱触发 Toast
#include "World/LDWatchtower.h" // 瞭望塔警报 Toast/驻守面板
#include "NPC/LDCampNpcCharacter.h" // 驻守面板存活 NPC 列表/驻守职责
#include "Systems/LDCampPopulationComponent.h" // 核心五人序（驻守列表排序）
#include "Components/ScrollBox.h" // 驻守面板 NPC 滚动列表
#include "Components/ScrollBoxSlot.h"
#include "Components/VerticalBox.h" // 驻守面板程序化拼装
#include "Components/VerticalBoxSlot.h"
#include "Components/HorizontalBox.h"
#include "Components/HorizontalBoxSlot.h"
#include "Components/SizeBox.h"
#include "World/LDClimbable.h" // 攀爬体力耗尽 Toast 补绑
#include "World/LDMotorcycle.h"
#include "World/LDGenerator.h" // 发电机油量/负载条委托（OnFuelChanged/OnPowerChanged/OnNoisePulse）
#include "World/LDScarecrow.h" // 稻草人状态小字委托（OnAttractedCountChanged/OnBrokenChanged）+ GetHUDInfo 数据口
#include "Systems/LDInfectionComponent.h"
#include "Systems/LDMealBuffComponent.h"
#include "Systems/LDCampProsperityComponent.h"
#include "LDPlayerCharacter.h"
#include "LDSurvivalComponent.h"
#include "Systems/LDInventoryComponent.h"
#include "Systems/LDFoodSpoilageComponent.h" // 快捷栏腐败标色档位查询/委托
#include "Systems/LDItemTypes.h"
#include "Systems/LDQuestComponent.h" // 夜袭存活奖励委托
#include "Combat/LDCombatComponent.h" // 投掷钮/照明弹钮/切枪钮（CycleWeapon/OnWeaponEquipped）
#include "Combat/LDWeaponBase.h" // 当前武器耐久委托（OnDurabilityChanged/OnBroken）
#include "Combat/LDCombatData.h" // ULDWeaponData（MaxDurability/钝刃阈值/武器名）
#include "Systems/LDWeaponModComponent.h" // 修理成功委托（OnWeaponRepaired）
#include "Combat/LDDamageReceiverComponent.h" // 快速旅行真战斗守卫受击记时
#include "LDInfectedAIController.h" // 真战斗守卫：感染者 Chase/Attack 锁定态
#include "LDInfectedCharacter.h"    // 真战斗守卫：扫活感染者
#include "LDDayNightCycle.h"
#include "Blueprint/WidgetTree.h"
#include "Blueprint/WidgetLayoutLibrary.h"
#include "Components/CanvasPanel.h"
#include "Components/CanvasPanelSlot.h"
#include "Components/TextBlock.h"
#include "TimerManager.h"
#include "Kismet/GameplayStatics.h" // GetActorOfClass（血月/刷怪导演查找）
#include "Engine/World.h"
#include "EngineUtils.h" // TActorIterator（扫关卡内钓点）

namespace
{
	// 钓鱼 Toast 停留秒数（含淡出段）：咬钩提示覆盖 1.5 秒
	// 咬钩窗口并留余量，渔获/脱钩结果多看一会儿；新事件到达
	// 立即覆盖，不等播完（单槽覆盖口径见 LDToastWidget.h）。
	// 快速旅行真战斗守卫数值（骨架值待真机调）：最近受击/出手
	// 窗口 5 秒（脱战喘息，太长会让打完怪站牌前干等）；锁定
	// 扫描半径 35m（覆盖昼视距 22m/夜视距 32m+追击滞回，路牌
	// 内置近敌代理只到 20m，守卫补 20~35m 正在追来的一段）；
	// 结果缓存 0.25 秒（面板逐行预检同帧连调只扫一次）。
	constexpr double FastTravelCombatWindowSeconds = 5.0;
	constexpr float FastTravelGuardScanRadius = 3500.f;
	constexpr double FastTravelGuardCacheSeconds = 0.25;
	constexpr float FishingPromptToastSeconds = 2.5f;
	constexpr float FishingBiteToastSeconds = 2.2f;
	constexpr float FishingCaughtToastSeconds = 3.0f;
	// Bite/Caught 与其 Prompt 同一调用栈先后广播，标记只认
	// 极小时间差内的同钓点 Prompt，过期不误伤后续提示。
	constexpr double FishingPromptPairWindowSeconds = 0.05;
	// 绊索警报 Toast 停留秒数（含淡出段）：营地防御警报要留
	// 足够时间瞥清位置名，比钓鱼结果提示长；单槽覆盖，新警报
	// 到达立即取代旧的（绊索自身 25 秒冷却防刷屏）。
	constexpr float TripwireToastSeconds = 4.0f;
	// 瞭望塔警报 Toast 停留秒数：与绊索同档（位置名+威胁数
	// 要瞥清）；重播节流在塔内 30 秒，HUD 不再叠加节流。
	constexpr float WatchtowerToastSeconds = 4.0f;
	// 流式补绑扫描间隔（绊索+钓点共用，见头文件类注释）：
	// 快扫 2 秒覆盖构造/BindToPlayer 后流式加载的集中生成期，
	// 连续 10 次（约 20 秒）无新增绑定降到慢扫 4 秒常驻兜底，
	// 扫到新增立即回快扫。单次扫描为两类 Actor 的类过滤迭代
	// + 弱指针去重，实例个位数，0.25~0.5Hz 开销可忽略。
	constexpr float StreamingRebindFastSeconds = 2.0f;
	constexpr float StreamingRebindSlowSeconds = 4.0f;
	constexpr int32 StreamingRebindIdleScansToSlowDown = 10;
	// 感染条显示下限（<= 此值隐藏）：组件定时器衰减广播有
	// BroadcastMinDelta=0.25 节流，衰减尾段从最后一次广播值
	// （<0.25+一拍步长）落到 0 可能不再广播；下限取 0.3
	// 保证尾段最后一次刷新即隐藏，不会卡一条「无症状 1」的
	// 空条。真实感染事件增量（命中 +4 起）远在此之上。
	constexpr float InfectionShowThreshold = 0.3f;
	// 辐射条显示下限（同感染口径）：辐射区衰减广播节流
	// BroadcastMinDelta=0.25，尾段落 0 可能不再广播；下限
	// 0.3 保证尾段最后一次刷新即隐藏，不卡空条。进区 Toast
	// 不受此限，刚进区即提示。
	constexpr float RadiationShowThreshold = 0.3f;
	// 进辐射区 Toast 节流（秒）：区边界反复进出不刷屏。
	constexpr double RadiationToastCooldownSeconds = 10.0;
	// 餐食增益 Toast 停留秒数（含淡出段）：吃下生效是备餐
	// 决策的确认反馈，留足瞥清「餐食·增益 时长」的时间，
	// 与渔获结果提示同档；到期轻提示更短，不抢注意力。
	// 两者均为 Normal 风格排队显示，不覆盖警报类提示。
	constexpr float MealBuffStartedToastSeconds = 3.0f;
	constexpr float MealBuffExpiredToastSeconds = 2.0f;
	// 增益条剩余时间刷新间隔：与增益组件自身 1Hz 结算同频，
	// 显示秒数与组件倒计时对齐；仅增益生效期间运行。
	constexpr float MealBuffRefreshIntervalSeconds = 1.0f;
	// 繁荣度角标低频兜底：首拍绑定后 2.5 秒对齐组件首次
	// 静默复算（BeginPlay 后 2 秒、不广播），之后 10 秒一拍
	// 兜底读档静默校准；只读缓存等级脏比较，无扫描。
	constexpr float ProsperityBadgeFirstRefreshDelaySeconds = 2.5f;
	constexpr float ProsperityBadgeRefreshIntervalSeconds = 10.0f;
	// 风场小字刷新：跟随风场组件 5 秒节拍（组件 5s 一拍
	// 注入倍率，摘要文案只随季节/寒潮/风机台数变，5 秒
	// 读一次足够）；首拍绑定后 2.5 秒，对齐组件 BeginPlay
	// 后 2.3 秒首扫落定的风机台数（绑定即刷那一次台数
	// 可能还是首扫前的 0）。只读摘要脏比较，无扫描。
	constexpr float WindFieldFirstRefreshDelaySeconds = 2.5f;
	constexpr float WindFieldRefreshIntervalSeconds = 5.0f;
	// 武器耐久条低耐久标色线：与钝刃阈值取大者判定（钝刃
	// 阈值配得更低的武器也在 20% 先变橙提醒修理）；损坏
	// 档干血红（比低耐久锈橙更深一档，与生命条干血红同
	// 色系，见 LDUIColors::SurvivalColor Health）。
	constexpr float WeaponDurabilityLowFraction = 0.20f;
	const FLinearColor WeaponDurabilityBrokenColor(0.620f, 0.160f, 0.120f, 0.95f);
	// 发电机条：低油标色线 20%（油箱 100 点=2.5 桶，20 点
	// 约半桶，够一夜守夜前提醒补油；与武器耐久低线同档）；
	// 没油干血红同武器损坏色；停机灰显色（条填充压暗、标签
	// 灰黄，低油/没油标签标色优先不被灰显盖掉）。
	constexpr float GeneratorLowFuelFraction = 0.20f;
	const FLinearColor GeneratorStoppedBarColor(0.340f, 0.330f, 0.290f, 0.85f);
	const FLinearColor GeneratorStoppedTextColor(0.550f, 0.520f, 0.450f, 1.0f);
	// 营地预置台标记（关卡脚本 Gen_Camp_01，见
	// Docs/PowerSystem.md）：HUD 显示台优先认它。
	const FName CampGeneratorId(TEXT("Gen_Camp_01"));
	// 稻草人撕烂 Toast 停留秒数（含淡出段）：营地防御失效
	// 要留足时间瞥清位置名+修理提示，同绊索警报 4 秒档；
	// 修好恢复 Toast 更短，不抢注意力。
	constexpr float ScarecrowBrokenToastSeconds = 4.0f;
	constexpr float ScarecrowRepairedToastSeconds = 2.5f;
	// 稻草人小字状态色（与小地图标记同色系）：被撕扯锈红、
	// 已撕烂锈橙（待修理提醒，不与撕扯中同档）、生效纸黄
	// （同风场小字）、全停用灰显。
	const FLinearColor ScarecrowTearingTextColor(0.850f, 0.360f, 0.220f, 1.0f);
	const FLinearColor ScarecrowBrokenTextColor(0.800f, 0.520f, 0.240f, 1.0f);
	const FLinearColor ScarecrowDisabledTextColor(0.550f, 0.540f, 0.480f, 1.0f);

	// 感染阶段 -> 填充色（配色基准在 LDUIColors，中/重度
	// 警示变色；不闪烁不弹窗）。
	FLinearColor InfectionStageColor(ELDInfectionStage Stage)
	{
		switch (Stage)
		{
		case ELDInfectionStage::Mild:     return LDUIColors::InfectionMild;
		case ELDInfectionStage::Moderate: return LDUIColors::InfectionModerate;
		case ELDInfectionStage::Severe:   return LDUIColors::InfectionSevere;
		case ELDInfectionStage::None:
		default:                          return LDUIColors::InfectionNone;
		}
	}

	// 辐射阶段 -> 填充色（配色基准在 LDUIColors，黄绿->锈橙
	// ->干血红，与感染暗紫灰区分；安全档弱化）。
	FLinearColor RadiationStageColor(ELDRadiationStage Stage)
	{
		switch (Stage)
		{
		case ELDRadiationStage::Mild:     return LDUIColors::RadiationMild;
		case ELDRadiationStage::Moderate: return LDUIColors::RadiationModerate;
		case ELDRadiationStage::Severe:   return LDUIColors::RadiationSevere;
		case ELDRadiationStage::Safe:
		default:                          return LDUIColors::RadiationMild;
		}
	}

	template <typename T>
	T* CreateHUDChild(UUserWidget* Owner)
	{
		// CreateWidget 无 UObject* 重载（5.5 只有 World/PC/GameInstance/
		// LocalPlayer），保留具体类型走对应重载
		return Owner->GetOwningPlayer()
			? CreateWidget<T>(Owner->GetOwningPlayer())
			: CreateWidget<T>(Owner->GetWorld());
	}

	// 瞭望塔驻守面板程序化拼装小件（口径同 ULDFastTravelWidget
	// 的 MakeText/MakeButton/WrapSize：纸黄字、按钮三态底色、
	// 行高 104 手指口径；本面板无独立控件类，故小件放 HUD 内）
	UTextBlock* MakeWatchtowerPanelText(UWidgetTree* Tree,
		const FString& Text, const FLinearColor& Color, float FontSize,
		ETextJustify::Type Justify = ETextJustify::Left)
	{
		UTextBlock* Label = Tree->ConstructWidget<UTextBlock>(
			UTextBlock::StaticClass());
		Label->SetText(FText::FromString(Text));
		Label->SetJustification(Justify);
		Label->SetColorAndOpacity(FSlateColor(Color));
		FSlateFontInfo Font = Label->Font;
		Font.Size = FontSize;
		Label->SetFont(Font);
		Label->SetAutoWrapText(true);
		Label->SetVisibility(ESlateVisibility::HitTestInvisible);
		return Label;
	}

	UButton* MakeWatchtowerPanelButton(UWidgetTree* Tree,
		const FName& Name, const FString& Text, float FontSize = 36.f)
	{
		UButton* Btn = Tree->ConstructWidget<UButton>(
			UButton::StaticClass(), Name);
		Btn->SetBackgroundColor(LDUIColors::ButtonNormal);
		Btn->SetContent(MakeWatchtowerPanelText(Tree, Text,
			LDUIColors::PaperText, FontSize, ETextJustify::Center));
		return Btn;
	}

	USizeBox* WrapWatchtowerPanelSize(UWidgetTree* Tree, UWidget* Inner,
		float Width, float Height)
	{
		USizeBox* Box = Tree->ConstructWidget<USizeBox>(
			USizeBox::StaticClass());
		if (Width > 0.f) Box->SetWidthOverride(Width);
		if (Height > 0.f) Box->SetHeightOverride(Height);
		Box->SetContent(Inner);
		return Box;
	}

	// NPC 显示名：DisplayName 优先，空则 NpcId（蓝图未填名时
	// 列表仍可辨认，不显空白行）
	FString WatchtowerNpcDisplayName(const ALDCampNpcCharacter* Npc)
	{
		if (!Npc) return TEXT("？？？");
		if (!Npc->DisplayName.IsEmpty())
		{
			return Npc->DisplayName.ToString();
		}
		return Npc->NpcId.ToString();
	}
}

void ULDTouchHUDWidget::NativeConstruct()
{
	Super::NativeConstruct();
	EnsureChildren();
	// BindToPlayer 若在构造前已调用，当时 QuestTracker 尚不存在；
	// 此处按已绑玩家补绑（正常顺序下重复绑同组件只刷一次，无副作用）。
	if (QuestTracker && Player.IsValid())
	{
		QuestTracker->BindToQuestComponent(Player->Quest);
	}
	if (TutorialHint && Player.IsValid())
	{
		// 同上：BindToPlayer 在构造前调用时引导条尚不存在，补绑
		// （引导内会话判定只做一次，重复绑不重启）。
		TutorialHint->BindToPlayer(Player.Get());
	}
	WireDelegates();
	// 钓鱼反馈接线：绑关卡内已存在的钓点（BindToPlayer 再扫
	// 一次；流式加载后生成的由补绑定时器周期补绑，见头文件
	// 类注释，Refresh 内顺带启动定时器）。
	RefreshFishingSpotBindings();
	// 绊索警报接线同口径：绑关卡内已存在的绊索（BindToPlayer
	// 再扫一次；建造动态 Spawn 的靠集成方显式 Refresh 立即
	// 补绑，流式后生成的预置绊索靠补绑定时器兜底）。
	RefreshTripwireAlarmBindings();
	// 瞭望塔警报 Toast 同口径：绑已存在的塔（自建塔靠建造
	// 系统生成后显式 Refresh 立即补绑，流式预置塔靠补绑
	// 定时器兜底）。
	RefreshWatchtowerBindings();
	// 捕兽陷阱触发 Toast 同口径 + 遗物包静态事件绑定（静态
	// 委托绑一次，NativeDestruct 解绑防销毁后回调）。
	RefreshSnareTrapBindings();
	BindDeathCacheEvents();
	// 攀爬体力耗尽 Toast 同口径：绑已存在的攀爬物
	// （BindToPlayer 再扫，流式后生成的靠补绑定时器）。
	RefreshClimbableBindings();
	// Boss 血条同口径：构造时扫一次已存在的活 Boss，流式后
	// 生成/池复用的靠补绑定时器兜底（Refresh 内确保时器在跑）。
	RefreshBossHealthBinding();
	// 辐射条/摩托驾驶钮同口径：构造时扫一次已存在的辐射区与
	// 摩托车绑委托（BindToPlayer 再扫，流式后生成的靠补绑
	// 定时器兜底；Refresh 内顺带确保时器在跑）。
	RefreshRadiationZoneBindings();
	RefreshMotorcycleBindings();
	// 发电机油量/负载条同口径：构造时扫一次已存在的发电机
	// 绑委托并定显示台（BindToPlayer 再扫，流式/自建后生成
	// 的靠补绑时器兜底；Refresh 内顺带确保时器在跑）。
	RefreshGeneratorBindings();
	// 稻草人状态小字同口径：构造时扫一次已存在的稻草人绑
	// 引住数/破损翻转委托（BindToPlayer 再扫，流式/自建后
	// 生成的靠补绑时器兜底；Refresh 内顺带确保时器在跑）。
	RefreshScarecrowBindings();
	// 路牌解锁 Toast 预绑 + 血月委托绑定同口径：构造时扫一次
	// 已在册路牌/血月管理器（BindToPlayer 再扫，流式后生成的
	// 靠补绑定时器兜底；Refresh 内顺带确保时器在跑）。
	RefreshFastTravelSignBindings();
	RefreshBloodMoonBinding();
	// 夜袭战报同口径：构造时扫一次已存在的夜袭管理器绑
	// OnReportReady（BindToPlayer 再扫，流式后生成的靠补
	// 绑定时器兜底；Refresh 内顺带确保时器在跑，晚绑定时
	// 读 bHasLastReport 补显上一夜一次）。
	RefreshNightRaidReportBinding();
	// 无线电求救同口径：构造时扫一次已存在的求救 Actor 绑
	// 消息 Toast/电台日志（BindToPlayer 再扫，流式后生成的
	// 靠补绑定时器兜底；Refresh 内顺带确保时器在跑）。
	RefreshDistressBindingInternal();
	// BindToPlayer 若在构造前已调用，当时 Hotbar 尚不存在、快捷栏
	// 数据没喂进去；此处按已绑玩家补绑背包委托并回刷（委托
	// AddUnique 防重复，正常顺序下只是多刷一次，脏比较兜底）。
	if (Player.IsValid())
	{
		BindInventoryComponent(Player->InventoryComp
			? Player->InventoryComp
			: Player->FindComponentByClass<ULDInventoryComponent>());
		// 感染条同口径补绑补刷（构造前绑定时 InfectionBar
		// 尚不存在，委托已绑但没刷上）。
		BindInfectionComponent(Player->Infection
			? Player->Infection
			: Player->FindComponentByClass<ULDInfectionComponent>());
		// 成就 Toast 同口径补绑（构造前绑定时委托已绑、此处去重）
		BindAchievementComponent(Player->Achievement
			? Player->Achievement
			: Player->FindComponentByClass<ULDAchievementComponent>());
		// 餐食增益条同口径补绑补刷（构造前绑定时 MealBuffText
		// 尚不存在，委托已绑但没刷上）。
		BindMealBuffComponent(Player->MealBuff
			? Player->MealBuff
			: Player->FindComponentByClass<ULDMealBuffComponent>());
		// 伤势小字同口径补绑补刷（构造前绑定时 WoundText
		// 尚不存在，委托已绑但没刷上）。
		BindWoundComponent(Player->Wound
			? Player->Wound
			: Player->FindComponentByClass<ULDWoundComponent>());
		// 雨天湿身小字同口径补绑补刷（构造前绑定时
		// WetnessText 尚不存在，委托已绑但没刷上）。
		BindWetnessComponent(Player->Wetness
			? Player->Wetness
			: Player->FindComponentByClass<ULDWetnessComponent>());
		// 光源暴露 Toast 同口径补绑（构造前绑定时委托已绑、此处去重）
		BindLightAttractionComponent(Player->LightAttraction
			? Player->LightAttraction
			: Player->FindComponentByClass<ULDLightAttractionComponent>());
		// 酸雨小字同口径补绑补刷
		BindAcidRainComponent(Player->AcidRain
			? Player->AcidRain
			: Player->FindComponentByClass<ULDAcidRainComponent>());
		// 寒潮小字同口径补绑补刷
		BindColdSnapComponent(Player->ColdSnap
			? Player->ColdSnap
			: Player->FindComponentByClass<ULDColdSnapComponent>());
		// 四季同口径补绑（构造前绑定时委托已绑、此处去重；
		// 天数行短标随 BindSeasonComponent 失效缓存重绘）
		BindSeasonComponent(Player->Season
			? Player->Season
			: Player->FindComponentByClass<ULDSeasonComponent>());
		// 涂层/预报小字同口径补绑补刷
		BindAmmoCoatingComponent(Player->AmmoCoating
			? Player->AmmoCoating
			: Player->FindComponentByClass<ULDAmmoCoatingComponent>());
		BindWeatherForecastComponent(Player->WeatherForecast
			? Player->WeatherForecast
			: Player->FindComponentByClass<ULDWeatherForecastComponent>());
		// 风场小字同口径补绑补刷（构造前绑定时 WindFieldText
		// 尚不存在、定时器已启动，此处补刷文案；GetWindField
		// 为空时 FindComponentByClass 兜蓝图后挂的组件）。
		BindWindFieldComponent(Player->GetWindField()
			? Player->GetWindField()
			: Player->FindComponentByClass<ULDWindFieldComponent>());
		// 地图探索同口径补绑（里程碑委托+小地图标记过滤；
		// 构造前绑定时 Minimap 尚不存在、此处补转绑）
		BindMapExplorationComponent(Player->MapExploration
			? Player->MapExploration
			: Player->FindComponentByClass<ULDMapExplorationComponent>());
		// 繁荣度角标同口径补绑补刷（构造前绑定时角标尚不
		// 存在，委托已绑但没刷上）。
		BindCampProsperityComponent(Player->CampProsperity
			? Player->CampProsperity
			: Player->FindComponentByClass<ULDCampProsperityComponent>());
		// 夜袭奖励 Toast 同口径补绑（构造前绑定时委托已绑、
		// 此处去重）。
		BindQuestRewardComponent(Player->Quest
			? Player->Quest
			: Player->FindComponentByClass<ULDQuestComponent>());
		// 图鉴解锁 Toast 同口径补绑（构造前绑定时委托已绑、此处去重）
		BindCodexComponent(Player->Codex
			? Player->Codex
			: Player->FindComponentByClass<ULDCodexComponent>());
		// 切枪钮同口径补绑补刷（构造前绑定时 BtnSwitchWeapon
		// 尚不存在，委托已绑但钮面没刷上当前武器名）。
		BindCombatComponent(Player->Combat
			? Player->Combat
			: Player->FindComponentByClass<ULDCombatComponent>());
		// 修理成功 Toast 同口径补绑（构造前绑定时委托已绑、
		// 此处去重；耐久条随 BindCombatComponent 内换绑补刷）
		BindWeaponModComponent(Player->WeaponMods
			? Player->WeaponMods
			: Player->FindComponentByClass<ULDWeaponModComponent>());
	}
	// 未绑玩家/无感染组件时感染条保持隐藏（EnsureChildren 已
	// 先藏，此处再按当前绑定状态强制对齐一次，防子控件构造
	// 顺序把空条顶回可见）。
	RefreshInfectionBarInternal(true);
	// 辐射条同口径强制对齐（无区/辐射近 0 保持隐藏）。
	RefreshRadiationBarInternal(true);
	// 驾驶钮按当前骑乘状态对齐（构造前已上车也不漏显）。
	SyncDrivingButtons();
	// 餐食增益条同口径强制对齐（无增益保持隐藏、1Hz 刷新表停）。
	RefreshMealBuffBarInternal(true);
	// 伤势小字同口径强制对齐（无伤势保持隐藏）。
	RefreshWoundBarInternal(true);
	// 雨天湿身小字同口径强制对齐（干爽保持隐藏）。
	RefreshWetnessHintInternal(true);
	// 酸雨小字同口径强制对齐（无酸雨保持隐藏）。
	RefreshAcidRainHintInternal(true);
	// 寒潮小字同口径强制对齐（无寒潮保持隐藏）。
	RefreshColdSnapHintInternal(true);
	// 涂层/预报小字同口径强制对齐（无涂层/无预报隐藏）。
	RefreshCoatingHintInternal(true);
	RefreshForecastHintInternal(true);
	// 繁荣度角标同口径强制对齐（无组件保持隐藏）。
	RefreshCampProsperityBadgeInternal(true);
	// 武器耐久条同口径强制对齐（无武器/不损坏保持隐藏）。
	RefreshWeaponDurabilityBar(true);
	// 发电机条同口径强制对齐（无台保持隐藏、停机灰显）。
	RefreshGeneratorBarsInternal(true);
	// 风场小字同口径强制对齐（未挂组件保持隐藏）。
	RefreshWindFieldTextInternal(true);
	// 稻草人小字同口径强制对齐（无稻草人保持隐藏）。
	RefreshScarecrowTextInternal(true);
	ApplyLayout(LDUILayout::SpecForAspect(CachedAspect > 0.f ? CachedAspect : LDUILayout::DesignAspect));
	PollDirtyState(true);
	// 游戏流程层：启动先主菜单并暂停世界（存档已由 GameMode BeginPlay
	// 异步读入，继续游戏即解除暂停；刚确认新游戏重开关卡时流程层内部
	// 消费一次性标记直接进游戏）。创建失败则不暂停、直接进游戏，
	// 不把玩家锁在无界面的暂停里。
	EnsureGameFlowPanel();
	if (GameFlowPanel)
	{
		GameFlowPanel->ShowMainMenu(/*bIsStartup=*/true);
	}
	// 主菜单已显示：立即挂起引导条，不等下一次 10Hz 轮询
	// （PollDirtyState 在流程层创建前跑过一次，当时误判未打开）。
	if (TutorialHint)
	{
		TutorialHint->SetSuspended(IsGameFlowOpen());
	}
	if (Toast)
	{
		// WBP 预绑的 Toast 同口径：主菜单期不露提示条。
		Toast->SetSuspended(IsGameFlowOpen());
	}
	if (Compass)
	{
		Compass->SetSuspended(IsGameFlowOpen());
	}
	if (ScopeOverlay)
	{
		// WBP 预绑的瞄准镜层同口径：绑委托/玩家并挂起，
		// 主菜单期不露镜面（C++ 懒创建路径在首次开镜时走
		// EnsureScopeOverlay 同一入口）。
		EnsureScopeOverlay();
		ScopeOverlay->SetSuspended(IsGameFlowOpen());
	}
	// 图鉴播报挂起对账：收纳盒展开状态按控件真值重对齐
	// （HUD 重入树时 HandleDrawerToggled 不会重播旧状态），
	// 主菜单已打开则立即持一次挂起，不等下一次脏轮询。
	bDrawerExpanded = Drawer && Drawer->IsOpen();
	SyncCodexAnnouncementSuspension();
}

void ULDTouchHUDWidget::NativeDestruct()
{
	// HUD 销毁（切关卡等）前收睡眠黑幕：补发全黑结算，清床铺
	// 挂起状态，防演出回调指向已销毁 HUD 后防重复标记卡死。
	HideSleepFadeImmediately();
	if (UWorld* World = GetWorld())
	{
		World->GetTimerManager().ClearTimer(AttackRepeatTimer);
		// 流式补绑定时器只在 HUD 存活期跑，销毁即清表。
		World->GetTimerManager().ClearTimer(StreamingRebindTimer);
		// 餐食增益剩余时间刷新表同理，销毁即清。
		World->GetTimerManager().ClearTimer(MealBuffRefreshTimer);
		// 繁荣度角标低频兜底表同理，销毁即清。
		World->GetTimerManager().ClearTimer(ProsperityBadgeRefreshTimer);
		// 夜袭战报自动收起表同理，销毁即清。
		World->GetTimerManager().ClearTimer(NightRaidReportHideTimer);
		// 风场小字 5 秒刷新表同理，销毁即清。
		World->GetTimerManager().ClearTimer(WindFieldRefreshTimer);
	}
	StreamingRebindIntervalSeconds = 0.f;
	StreamingRebindIdleScans = 0;
	if (ULDSurvivalComponent* Survival = BoundDeathSurvival.Get())
	{
		Survival->OnDeath.RemoveDynamic(this, &ULDTouchHUDWidget::HandlePlayerDeath);
	}
	BoundDeathSurvival.Reset();
	UnbindInventoryComponent(); // 快捷栏委托解绑，防销毁后事件回调
	UnbindInfectionComponent(); // 感染委托解绑，防销毁后事件回调
	UnbindFishingSpots(); // 钓鱼委托解绑，防销毁后事件回调
	UnbindTripwireAlarms(); // 绊索警报委托解绑，防销毁后事件回调
	UnbindWatchtowers(); // 瞭望塔警报委托解绑，防销毁后误弹 Toast
	UnbindSnareTraps(); // 捕兽陷阱委托解绑，防销毁后误弹 Toast
	UnbindDeathCacheEvents(); // 遗物包静态事件解绑
	UnbindClimbables(); // 攀爬体力委托解绑，防销毁后误弹 Toast
	UnbindAchievementComponent(); // 成就解锁委托解绑，防销毁后误弹 Toast
	UnbindMealBuffComponent(); // 餐食增益委托解绑，防销毁后事件回调/误弹 Toast
	UnbindWoundComponent(); // 伤势委托解绑，防销毁后事件回调/误弹 Toast
	UnbindWetnessComponent(); // 湿身委托解绑，防销毁后误弹 Toast
	UnbindLightAttractionComponent(); // 光源暴露委托解绑，防销毁后误弹 Toast
	UnbindAcidRainComponent(); // 酸雨委托解绑，防销毁后误弹 Toast
	UnbindColdSnapComponent(); // 寒潮委托解绑，防销毁后误弹 Toast
	UnbindSeasonComponent(); // 四季委托解绑，防销毁后误弹 Toast/写电台日志
	UnbindMapExplorationComponent(); // 地图探索委托解绑，防销毁后误弹 Toast/写电台日志
	UnbindDistress(); // 求救委托解绑，防销毁后误弹 Toast/写电台日志
	UnbindNightRaidReport(); // 夜袭战报委托解绑，防销毁后误显面板
	UnbindCampProsperityComponent(); // 繁荣度委托解绑，防销毁后事件回调
	UnbindQuestRewardComponent(); // 夜袭奖励委托解绑，防销毁后误弹 Toast
	UnbindRadiationZones(); // 辐射委托解绑，防销毁后事件回调/误弹 Toast
	UnbindMotorcycles(); // 摩托委托解绑，防销毁后事件回调
	UnbindCodexComponent(); // 图鉴解锁委托解绑，防销毁后误弹 Toast
	UnbindStealthComponent(); // 蹲伏委托解绑，防销毁后误刷钮面
	UnbindClimbPlayer(); // 攀爬委托解绑，防销毁后误刷钮面
	UnbindCombatComponent(); // 切枪委托解绑，防销毁后误刷钮面
	UnbindWeaponDurability(); // 武器耐久委托解绑，防销毁后误刷耐久条
	UnbindWeaponModComponent(); // 修理成功委托解绑，防销毁后误弹 Toast
	UnbindGenerators(); // 发电机委托解绑，防销毁后误刷油量/负载条
	UnbindWindFieldComponent(); // 风场小字解绑停表，防销毁后误刷文案
	UnbindScarecrows(); // 稻草人委托解绑，防销毁后误弹 Toast/刷小字
	UnbindBloodMoon(); // 血月委托解绑，防销毁后发奖/误弹 Toast
	UnbindFastTravelSigns(); // 路牌委托解绑，防销毁后开面板/误弹 Toast
	if (ULDDamageReceiverComponent* Receiver =
		BoundDamageReceiverForTravelGuard.Get())
	{
		Receiver->OnDamaged.RemoveDynamic(
			this, &ULDTouchHUDWidget::HandlePlayerDamagedForTravelGuard);
	}
	BoundDamageReceiverForTravelGuard.Reset();
	if (StorageChestPanel)
	{
		StorageChestPanel->CloseChestSession(); // HUD 销毁合盖解绑
	}
	bStorageChestOpen = false;
	if (DogSaddlebagPanel)
	{
		DogSaddlebagPanel->CloseSession(); // HUD 销毁解绑犬委托
	}
	bDogSaddlebagOpen = false;
	if (TradePanel)
	{
		TradePanel->CloseTradeSession(); // HUD 销毁解绑游商委托
	}
	bTradeOpen = false;
	if (FastTravelPanel)
	{
		FastTravelPanel->CloseSession(); // HUD 销毁清出发路牌会话
	}
	bFastTravelOpen = false;
	bWatchtowerGarrisonOpen = false; // 驻守面板会话清（委托已解绑）
	WatchtowerGarrisonTower.Reset();
	bCodexOpen = false;
	bSkillOpen = false;
	// HUD 销毁时清掉持续状态，防疾跑/瞄准卡死。
	if (ALDPlayerCharacter* P = Player.Get())
	{
		P->SetSprinting(false);
		P->StopJumping();
	}
	// HUD 销毁时清驾驶输入，防油门残留让车无人驾驶窜出去。
	if (ALDMotorcycle* Motorcycle = MountedMotorcycle.Get())
	{
		Motorcycle->SetDriveInput(0.f, 0.f, 0.f);
	}
	MountedMotorcycle.Reset();
	NearbyRepairableMotorcycle.Reset();
	SetAiming(false);
	Super::NativeDestruct();
}

void ULDTouchHUDWidget::EnsureChildren()
{
	if (!HUDCanvas && WidgetTree)
	{
		HUDCanvas = Cast<UCanvasPanel>(WidgetTree->RootWidget);
		if (!HUDCanvas && !WidgetTree->RootWidget)
		{
			HUDCanvas = WidgetTree->ConstructWidget<UCanvasPanel>(
				UCanvasPanel::StaticClass(), TEXT("HUDCanvas"));
			WidgetTree->RootWidget = HUDCanvas;
		}
	}

	auto Ensure = [this](auto& ChildPtr, auto Creator)
	{
		if (!ChildPtr)
		{
			ChildPtr = Creator();
		}
		if (ChildPtr && HUDCanvas && !ChildPtr->Slot)
		{
			HUDCanvas->AddChildToCanvas(ChildPtr.Get());
		}
	};

	Ensure(LookArea, [this] { return CreateHUDChild<ULDLookAreaWidget>(this); });
	Ensure(Joystick, [this] { return CreateHUDChild<ULDVirtualJoystickWidget>(this); });
	Ensure(HealthBar, [this] { return CreateHUDChild<ULDSurvivalBarWidget>(this); });
	Ensure(FoodBar, [this] { return CreateHUDChild<ULDSurvivalBarWidget>(this); });
	Ensure(WaterBar, [this] { return CreateHUDChild<ULDSurvivalBarWidget>(this); });
	Ensure(StaminaBar, [this] { return CreateHUDChild<ULDSurvivalBarWidget>(this); });
	Ensure(TemperatureBar, [this] { return CreateHUDChild<ULDSurvivalBarWidget>(this); });
	Ensure(InfectionBar, [this] { return CreateHUDChild<ULDSurvivalBarWidget>(this); });
	Ensure(RadiationBar, [this] { return CreateHUDChild<ULDSurvivalBarWidget>(this); });
	Ensure(Minimap, [this] { return CreateHUDChild<ULDMinimapWidget>(this); });
	Ensure(QuestTracker, [this] { return CreateHUDChild<ULDQuestTrackerWidget>(this); });
	Ensure(TutorialHint, [this] { return CreateHUDChild<ULDTutorialHintWidget>(this); });
	Ensure(Compass, [this] { return CreateHUDChild<ULDCompassWidget>(this); });
	Ensure(Hotbar, [this] { return CreateHUDChild<ULDHotbarWidget>(this); });
	// 收纳盒手动建：成就条目须在 Drawer 入树构造（BuildEntries）
	// 之前插进其 Entries，故不用通用 Ensure（它建完立刻入树）。
	if (!Drawer)
	{
		Drawer = CreateHUDChild<ULDSideDrawerWidget>(this);
	}
	EnsureAchievementDrawerEntry(); // 插条目（已含则跳过）
	EnsureCodexDrawerEntry(); // 图鉴条目同口径注入回退（默认已含则跳过）
	EnsureSkillDrawerEntry(); // 技能条目同口径注入回退（默认已含则跳过）
	EnsureForecastDrawerEntry(); // 预报条目同口径注入回退（默认已含则跳过）
	if (Drawer && HUDCanvas && !Drawer->Slot)
	{
		HUDCanvas->AddChildToCanvas(Drawer.Get());
	}
	FixAchievementDrawerEntryLabel(); // 条目已构造则补文案，未构造等展开时补
	FixCodexDrawerEntryLabel(); // 图鉴文案同口径补（EntryLabel 已有文案则无动作）
	FixSkillDrawerEntryLabel(); // 技能文案同口径补（EntryLabel 已有文案则无动作）
	FixForecastDrawerEntryLabel(); // 预报文案同口径补（EntryLabel 已有文案则无动作）
	Ensure(BtnAttack, [this] { return CreateHUDChild<ULDTouchButtonWidget>(this); });
	Ensure(BtnAim, [this] { return CreateHUDChild<ULDTouchButtonWidget>(this); });
	Ensure(BtnJump, [this] { return CreateHUDChild<ULDTouchButtonWidget>(this); });
	Ensure(BtnSprint, [this] { return CreateHUDChild<ULDTouchButtonWidget>(this); });
	Ensure(BtnInteract, [this] { return CreateHUDChild<ULDTouchButtonWidget>(this); });
	Ensure(BtnFlashlight, [this] { return CreateHUDChild<ULDTouchButtonWidget>(this); });
	Ensure(BtnThrowMolotov, [this] { return CreateHUDChild<ULDTouchButtonWidget>(this); });
	Ensure(BtnThrowPipeBomb, [this] { return CreateHUDChild<ULDTouchButtonWidget>(this); });
	Ensure(BtnLaunchFlare, [this] { return CreateHUDChild<ULDTouchButtonWidget>(this); });
	Ensure(BtnThrowNoiseDecoy, [this] { return CreateHUDChild<ULDTouchButtonWidget>(this); });
	Ensure(BtnCrouch, [this] { return CreateHUDChild<ULDTouchButtonWidget>(this); });
	Ensure(BtnClimb, [this] { return CreateHUDChild<ULDTouchButtonWidget>(this); });
	Ensure(BtnSwitchWeapon, [this] { return CreateHUDChild<ULDTouchButtonWidget>(this); });
	Ensure(BtnThrottle, [this] { return CreateHUDChild<ULDTouchButtonWidget>(this); });
	Ensure(BtnBrake, [this] { return CreateHUDChild<ULDTouchButtonWidget>(this); });
	Ensure(BtnDismount, [this] { return CreateHUDChild<ULDTouchButtonWidget>(this); });
	Ensure(BtnRefuel, [this] { return CreateHUDChild<ULDTouchButtonWidget>(this); });
	Ensure(BtnRepair, [this] { return CreateHUDChild<ULDTouchButtonWidget>(this); });
	Ensure(MotorcycleFuelBar, [this] { return CreateHUDChild<ULDSurvivalBarWidget>(this); });
	Ensure(MotorcycleHealthBar, [this] { return CreateHUDChild<ULDSurvivalBarWidget>(this); });
	Ensure(WeaponDurabilityBar, [this] { return CreateHUDChild<ULDSurvivalBarWidget>(this); });
	Ensure(GeneratorFuelBar, [this] { return CreateHUDChild<ULDSurvivalBarWidget>(this); });
	Ensure(GeneratorLoadBar, [this] { return CreateHUDChild<ULDSurvivalBarWidget>(this); });

	if (HealthBar)  HealthBar->Stat = ELDSurvivalStat::Health;
	if (FoodBar)    FoodBar->Stat = ELDSurvivalStat::Food;
	if (WaterBar)   WaterBar->Stat = ELDSurvivalStat::Water;
	if (StaminaBar) StaminaBar->Stat = ELDSurvivalStat::Stamina;
	if (TemperatureBar) TemperatureBar->Stat = ELDSurvivalStat::BodyTemperature;
	if (InfectionBar)
	{
		InfectionBar->Stat = ELDSurvivalStat::Infection;
		// 感染为 0 默认隐藏保清爽；首次 RefreshInfectionBarInternal
		// 按组件真值决定显隐（生存条构造尊重已设 Collapsed，
		// 不会被顶回可见）。
		InfectionBar->SetVisibility(ESlateVisibility::Collapsed);
	}
	if (RadiationBar)
	{
		RadiationBar->Stat = ELDSurvivalStat::Radiation;
		// 辐射为 0 默认隐藏保清爽；首次 RefreshRadiationBarInternal
		// 按辐射区真值决定显隐（同感染条口径）。
		RadiationBar->SetVisibility(ESlateVisibility::Collapsed);
	}

	if (BtnAttack)     BtnAttack->SetActionAndLabel(ELDCombatAction::Attack, FText::FromString(TEXT("攻击")));
	if (BtnAim)        BtnAim->SetActionAndLabel(ELDCombatAction::Aim, FText::FromString(TEXT("瞄准")));
	if (BtnJump)       BtnJump->SetActionAndLabel(ELDCombatAction::Jump, FText::FromString(TEXT("跳跃")));
	if (BtnSprint)     BtnSprint->SetActionAndLabel(ELDCombatAction::Sprint, FText::FromString(TEXT("疾跑")));
	if (BtnInteract)   BtnInteract->SetActionAndLabel(ELDCombatAction::Interact, FText::FromString(TEXT("交互")));
	if (BtnFlashlight) BtnFlashlight->SetActionAndLabel(ELDCombatAction::Flashlight, FText::FromString(TEXT("手电")));
	// 投掷钮标签先给 ×0 版，绑定/背包事件/轮询对账时按真实
	// 计数改「燃烧瓶×N」「手雷×N」并置灰（RefreshThrowableButtons）
	if (BtnThrowMolotov) BtnThrowMolotov->SetActionAndLabel(ELDCombatAction::ThrowMolotov, FText::FromString(TEXT("燃烧瓶×0")));
	if (BtnThrowPipeBomb) BtnThrowPipeBomb->SetActionAndLabel(ELDCombatAction::ThrowPipeBomb, FText::FromString(TEXT("手雷×0")));
	// 照明弹钮标签先给 ×0 版，绑定/背包事件/轮询对账时按
	// 真实计数改「照明弹×N」并置灰（RefreshFlareButton）
	if (BtnLaunchFlare) BtnLaunchFlare->SetActionAndLabel(ELDCombatAction::LaunchFlare, FText::FromString(TEXT("照明弹×0")));
	// 锈铃罐钮标签先给 ×0 版，绑定/背包事件/轮询对账时按
	// 真实计数改「锈铃罐×N」并置灰（RefreshNoiseDecoyButton）
	if (BtnThrowNoiseDecoy) BtnThrowNoiseDecoy->SetActionAndLabel(ELDCombatAction::ThrowNoiseDecoy, FText::FromString(TEXT("锈铃罐×0")));
	// 蹲伏钮标签先给站立版，绑定/事件/轮询对账时按真值
	// 改「蹲伏中」；点按走单独绑定的 HandleCrouchButtonPressed
	// 不经通用分发（见头文件类注释蹲伏钮段）。
	if (BtnCrouch) BtnCrouch->SetActionAndLabel(ELDCombatAction::Crouch, FText::FromString(TEXT("蹲伏")));
	// 攀爬钮标签先给无候选版，绑定/事件/轮询对账时按真值
	// 改高亮/「脱离」；点按走单独绑定的 HandleClimbButtonPressed
	if (BtnClimb) BtnClimb->SetActionAndLabel(ELDCombatAction::Climb, FText::FromString(TEXT("攀爬")));
	// 切枪钮标签先给空手版，绑定/切枪事件/轮询对账时按
	// 武器栏真值改「切枪/当前武器名」；点按走单独绑定的
	// HandleSwitchWeaponButtonPressed 不经通用分发，Action
	// 暂填 Interact 占位（见头文件类注释切枪钮段）。
	if (BtnSwitchWeapon) BtnSwitchWeapon->SetActionAndLabel(ELDCombatAction::SwitchWeapon, FText::FromString(TEXT("切枪\n空手")));
	if (BtnThrottle)   BtnThrottle->SetActionAndLabel(ELDCombatAction::Throttle, FText::FromString(TEXT("油门")));
	if (BtnBrake)      BtnBrake->SetActionAndLabel(ELDCombatAction::Brake, FText::FromString(TEXT("刹车")));
	if (BtnDismount)   BtnDismount->SetActionAndLabel(ELDCombatAction::Dismount, FText::FromString(TEXT("下车")));
	if (BtnRefuel)     BtnRefuel->SetActionAndLabel(ELDCombatAction::Refuel, FText::FromString(TEXT("加油")));
	// 维修钮标签先给无造价版，近车对账时按真实造价改
	// 「维修×N」（CachedMotorcycleRepairCost 脏比较防重写）
	if (BtnRepair)     BtnRepair->SetActionAndLabel(ELDCombatAction::Repair, FText::FromString(TEXT("维修")));
	// 驾驶四钮默认隐藏，仅骑乘时 SyncDrivingButtons 显示；
	// 维修钮默认隐藏，仅步行近受损车时轮询对账显示。
	if (BtnThrottle) BtnThrottle->SetVisibility(ESlateVisibility::Collapsed);
	if (BtnBrake)    BtnBrake->SetVisibility(ESlateVisibility::Collapsed);
	if (BtnDismount) BtnDismount->SetVisibility(ESlateVisibility::Collapsed);
	if (BtnRefuel)   BtnRefuel->SetVisibility(ESlateVisibility::Collapsed);
	if (BtnRepair)   BtnRepair->SetVisibility(ESlateVisibility::Collapsed);
	// 油量/耐久小条：Stat 决定基准色（橄榄黄/锈铁褐），
	// 低值阈值先给车默认值、每刷按车参数对齐；数值由叠条
	// 标签显示，条内 ValueText 关掉防 WBP 双份数字。
	// 默认隐藏，仅骑乘时 SyncDrivingButtons 显示。
	if (MotorcycleFuelBar)
	{
		MotorcycleFuelBar->Stat = ELDSurvivalStat::MotorcycleFuel;
		MotorcycleFuelBar->LowThresholdRatio = 0.15f;
		MotorcycleFuelBar->bShowValueText = false;
		MotorcycleFuelBar->SetVisibility(ESlateVisibility::Collapsed);
	}
	if (MotorcycleHealthBar)
	{
		MotorcycleHealthBar->Stat = ELDSurvivalStat::MotorcycleHealth;
		MotorcycleHealthBar->LowThresholdRatio = 0.35f;
		MotorcycleHealthBar->bShowValueText = false;
		MotorcycleHealthBar->SetVisibility(ESlateVisibility::Collapsed);
	}
	// 武器耐久条：复用生存条锈铁褐基准色（MotorcycleHealth
	// 同色系，不新增 Stat 枚举），低耐久/损坏由刷新时
	// SetFillColorOverride 覆盖；数值由叠条标签显示，条内
	// ValueText 关掉防双份数字。默认隐藏，首次 Refresh 按
	// 当前武器真值决定显隐（同感染条口径）。
	if (WeaponDurabilityBar)
	{
		WeaponDurabilityBar->Stat = ELDSurvivalStat::MotorcycleHealth;
		WeaponDurabilityBar->LowThresholdRatio = WeaponDurabilityLowFraction;
		WeaponDurabilityBar->bShowValueText = false;
		WeaponDurabilityBar->SetVisibility(ESlateVisibility::Collapsed);
	}
	// 发电机油量条：复用摩托油量橄榄黄基准色（同为汽油，
	// 不新增 Stat 枚举），低油阈值 20% 由条内判色换锈橙；
	// 停机灰显/没油干血红由刷新时 SetFillColorOverride
	// 覆盖。数值由叠条标签显示，条内 ValueText 关掉防双份
	// 数字。默认隐藏，首次 Refresh 按显示台真值决定显隐。
	if (GeneratorFuelBar)
	{
		GeneratorFuelBar->Stat = ELDSurvivalStat::MotorcycleFuel;
		GeneratorFuelBar->LowThresholdRatio = GeneratorLowFuelFraction;
		GeneratorFuelBar->bShowValueText = false;
		GeneratorFuelBar->SetVisibility(ESlateVisibility::Collapsed);
	}
	// 发电机负载条：复用锈铁褐基准色（同武器耐久条口径）；
	// 负载高不是「低值危险」，LowThresholdRatio 给 -1 关掉
	// 条内低值判色，超载锈橙/停机灰显全由刷新时覆盖色
	// 决定。默认隐藏同油量条。
	if (GeneratorLoadBar)
	{
		GeneratorLoadBar->Stat = ELDSurvivalStat::MotorcycleHealth;
		GeneratorLoadBar->LowThresholdRatio = -1.f;
		GeneratorLoadBar->bShowValueText = false;
		GeneratorLoadBar->SetVisibility(ESlateVisibility::Collapsed);
	}

	if (!DayText && WidgetTree && HUDCanvas)
	{
		DayText = WidgetTree->ConstructWidget<UTextBlock>(UTextBlock::StaticClass(), TEXT("DayText"));
		DayText->SetJustification(ETextJustify::Center);
		DayText->SetColorAndOpacity(FSlateColor(LDUIColors::PaperText));
		DayText->SetVisibility(ESlateVisibility::HitTestInvisible);
		HUDCanvas->AddChildToCanvas(DayText);
	}
	if (!InfectionStageText && WidgetTree && HUDCanvas)
	{
		// 感染阶段标签（叠在感染条上左对齐）：纯展示不吃触摸，
		// 默认隐藏与感染条同显隐；字号压到条高 22 内可读。
		InfectionStageText = WidgetTree->ConstructWidget<UTextBlock>(
			UTextBlock::StaticClass(), TEXT("InfectionStageText"));
		InfectionStageText->SetJustification(ETextJustify::Left);
		InfectionStageText->SetColorAndOpacity(FSlateColor(LDUIColors::PaperText));
		FSlateFontInfo Font = InfectionStageText->Font;
		Font.Size = 20.f;
		InfectionStageText->SetFont(Font);
		InfectionStageText->SetVisibility(ESlateVisibility::Collapsed);
		HUDCanvas->AddChildToCanvas(InfectionStageText);
	}
	if (!RadiationStageText && WidgetTree && HUDCanvas)
	{
		// 辐射阶段标签（叠在辐射条上左对齐）：纯展示不吃触摸，
		// 默认隐藏与辐射条同显隐（仿感染阶段标签）。
		RadiationStageText = WidgetTree->ConstructWidget<UTextBlock>(
			UTextBlock::StaticClass(), TEXT("RadiationStageText"));
		RadiationStageText->SetJustification(ETextJustify::Left);
		RadiationStageText->SetColorAndOpacity(FSlateColor(LDUIColors::PaperText));
		FSlateFontInfo Font = RadiationStageText->Font;
		Font.Size = 20.f;
		RadiationStageText->SetFont(Font);
		RadiationStageText->SetVisibility(ESlateVisibility::Collapsed);
		HUDCanvas->AddChildToCanvas(RadiationStageText);
	}
	if (!MealBuffText && WidgetTree && HUDCanvas)
	{
		// 餐食增益小条（生存簇正下方一行）：纯展示不吃触摸，
		// 默认隐藏，无增益时保主界面清爽；字号与感染阶段标签
		// 同档，纸黄字不抢生存条注意力。
		MealBuffText = WidgetTree->ConstructWidget<UTextBlock>(
			UTextBlock::StaticClass(), TEXT("MealBuffText"));
		MealBuffText->SetJustification(ETextJustify::Left);
		MealBuffText->SetColorAndOpacity(FSlateColor(LDUIColors::PaperText));
		FSlateFontInfo Font = MealBuffText->Font;
		Font.Size = 20.f;
		MealBuffText->SetFont(Font);
		MealBuffText->SetVisibility(ESlateVisibility::Collapsed);
		HUDCanvas->AddChildToCanvas(MealBuffText);
	}
	if (!WoundText && WidgetTree && HUDCanvas)
	{
		// 伤势小字（餐食增益小条正下方一行）：纯展示不吃触摸，
		// 默认隐藏，无伤势时保主界面清爽；字号同餐食条，颜色
		// 按伤势严重度在刷新时切换（干血红/病黄/锈橙）。
		WoundText = WidgetTree->ConstructWidget<UTextBlock>(
			UTextBlock::StaticClass(), TEXT("WoundText"));
		WoundText->SetJustification(ETextJustify::Left);
		WoundText->SetColorAndOpacity(FSlateColor(LDUIColors::RustAccent));
		FSlateFontInfo Font = WoundText->Font;
		Font.Size = 20.f;
		WoundText->SetFont(Font);
		WoundText->SetVisibility(ESlateVisibility::Collapsed);
		HUDCanvas->AddChildToCanvas(WoundText);
	}
	if (!WetnessText && WidgetTree && HUDCanvas)
	{
		// 雨天湿身小字（伤势小字正下方一行）：纯展示不吃
		// 触摸，默认隐藏，干爽时保主界面清爽；字号同伤势
		// 小字，灰黄字（湿衣服提示不抢生存条注意力）。
		WetnessText = WidgetTree->ConstructWidget<UTextBlock>(
			UTextBlock::StaticClass(), TEXT("WetnessText"));
		WetnessText->SetJustification(ETextJustify::Left);
		WetnessText->SetColorAndOpacity(FSlateColor(LDUIColors::AshYellow));
		FSlateFontInfo Font = WetnessText->Font;
		Font.Size = 20.f;
		WetnessText->SetFont(Font);
		WetnessText->SetVisibility(ESlateVisibility::Collapsed);
		HUDCanvas->AddChildToCanvas(WetnessText);
	}
	if (!AcidRainText && WidgetTree && HUDCanvas)
	{
		// 酸雨小字（湿身小字正下方一行）：纯展示不吃触摸，
		// 默认隐藏，无酸雨保主界面清爽；字号同湿身小字，
		// 病黄字（腐蚀警告须一眼看见，但不弹窗不挡战斗钮）。
		AcidRainText = WidgetTree->ConstructWidget<UTextBlock>(
			UTextBlock::StaticClass(), TEXT("AcidRainText"));
		AcidRainText->SetJustification(ETextJustify::Left);
		AcidRainText->SetColorAndOpacity(FSlateColor(LDUIColors::RustAccent));
		FSlateFontInfo Font = AcidRainText->Font;
		Font.Size = 20.f;
		AcidRainText->SetFont(Font);
		AcidRainText->SetVisibility(ESlateVisibility::Collapsed);
		HUDCanvas->AddChildToCanvas(AcidRainText);
	}
	if (!ColdSnapText && WidgetTree && HUDCanvas)
	{
		// 寒潮小字（酸雨小字正下方一行）：纯展示不吃触摸，
		// 默认隐藏，无寒潮保主界面清爽；字号同酸雨小字，
		// 冷灰蓝字（与寒潮雾色同系、压饱和不做鲜艳冰蓝，
		// 不弹窗不挡战斗钮/物品栏）。
		ColdSnapText = WidgetTree->ConstructWidget<UTextBlock>(
			UTextBlock::StaticClass(), TEXT("ColdSnapText"));
		ColdSnapText->SetJustification(ETextJustify::Left);
		ColdSnapText->SetColorAndOpacity(FSlateColor(
			FLinearColor(0.55f, 0.65f, 0.75f, 1.f)));
		FSlateFontInfo Font = ColdSnapText->Font;
		Font.Size = 20.f;
		ColdSnapText->SetFont(Font);
		ColdSnapText->SetVisibility(ESlateVisibility::Collapsed);
		HUDCanvas->AddChildToCanvas(ColdSnapText);
	}
	if (!CoatingText && WidgetTree && HUDCanvas)
	{
		// 武器涂层小字（寒潮小字正下方一行）：纯展示不吃
		// 触摸，默认隐藏，当前槽无涂层保主界面清爽；字号
		// 同寒潮小字，颜色按涂层种类在刷新时切换。
		CoatingText = WidgetTree->ConstructWidget<UTextBlock>(
			UTextBlock::StaticClass(), TEXT("CoatingText"));
		CoatingText->SetJustification(ETextJustify::Left);
		CoatingText->SetColorAndOpacity(FSlateColor(LDUIColors::AshYellow));
		FSlateFontInfo Font = CoatingText->Font;
		Font.Size = 20.f;
		CoatingText->SetFont(Font);
		CoatingText->SetVisibility(ESlateVisibility::Collapsed);
		HUDCanvas->AddChildToCanvas(CoatingText);
	}
	if (!WindFieldText && WidgetTree && HUDCanvas)
	{
		// 风场小字（发电机负载条正下方一行）：纯展示不吃
		// 触摸，默认隐藏，未挂风场组件保主界面清爽；字号
		// 同寒潮/涂层小字，纸黄字+深色投影，末世灰黄背景
		// 上可读（不加底板、不新增大面板）。
		WindFieldText = WidgetTree->ConstructWidget<UTextBlock>(
			UTextBlock::StaticClass(), TEXT("WindFieldText"));
		WindFieldText->SetJustification(ETextJustify::Left);
		WindFieldText->SetColorAndOpacity(FSlateColor(LDUIColors::PaperText));
		WindFieldText->SetShadowOffset(FVector2D(1.f, 1.f));
		WindFieldText->SetShadowColorAndOpacity(
			FLinearColor(0.f, 0.f, 0.f, 0.65f));
		FSlateFontInfo Font = WindFieldText->Font;
		Font.Size = 20.f;
		WindFieldText->SetFont(Font);
		WindFieldText->SetVisibility(ESlateVisibility::Collapsed);
		HUDCanvas->AddChildToCanvas(WindFieldText);
	}
	if (!ScarecrowText && WidgetTree && HUDCanvas)
	{
		// 稻草人状态小字（风场小字正下方一行）：纯展示不吃
		// 触摸，默认隐藏，无稻草人保主界面清爽；字号同风场
		// 小字，纸黄字+深色投影，状态色由刷新按汇总档位切
		// （撕扯锈红/撕烂锈橙/停用灰显）。
		ScarecrowText = WidgetTree->ConstructWidget<UTextBlock>(
			UTextBlock::StaticClass(), TEXT("ScarecrowText"));
		ScarecrowText->SetJustification(ETextJustify::Left);
		ScarecrowText->SetColorAndOpacity(FSlateColor(LDUIColors::PaperText));
		ScarecrowText->SetShadowOffset(FVector2D(1.f, 1.f));
		ScarecrowText->SetShadowColorAndOpacity(
			FLinearColor(0.f, 0.f, 0.f, 0.65f));
		FSlateFontInfo Font = ScarecrowText->Font;
		Font.Size = 20.f;
		ScarecrowText->SetFont(Font);
		ScarecrowText->SetVisibility(ESlateVisibility::Collapsed);
		HUDCanvas->AddChildToCanvas(ScarecrowText);
	}
	if (!ForecastText && WidgetTree && HUDCanvas)
	{
		// 天气预报头条小字（天数行正下方一行）：居中纯展示
		// 不吃触摸，纸黄字不抢天数行；无预报文本时隐藏。
		ForecastText = WidgetTree->ConstructWidget<UTextBlock>(
			UTextBlock::StaticClass(), TEXT("ForecastText"));
		ForecastText->SetJustification(ETextJustify::Center);
		ForecastText->SetColorAndOpacity(FSlateColor(LDUIColors::PaperText));
		FSlateFontInfo Font = ForecastText->Font;
		Font.Size = 20.f;
		ForecastText->SetFont(Font);
		ForecastText->SetVisibility(ESlateVisibility::Collapsed);
		HUDCanvas->AddChildToCanvas(ForecastText);
	}
	if (!NightRaidReportPanel && WidgetTree && HUDCanvas)
	{
		// 夜袭战报面板（顶中 Boss 血条正下方固定槽）：半透明
		// 炭黑褐底板 + 居中多行纸黄字，与 Toast 同配色；
		// 整板 HitTestInvisible 不吃触摸（非模态，显示期间
		// 视角滑动/战斗钮/物品栏照常可用），默认隐藏，战报
		// 就绪时显示约 7 秒自动收（见 ShowNightRaidReportText）。
		NightRaidReportPanel = WidgetTree->ConstructWidget<UBorder>(
			UBorder::StaticClass(), TEXT("NightRaidReportPanel"));
		NightRaidReportPanel->SetBrushColor(LDUIColors::PanelDarkStrong);
		NightRaidReportPanel->SetPadding(FMargin(36.f, 20.f));
		NightRaidReportPanel->SetHorizontalAlignment(HAlign_Center);
		NightRaidReportPanel->SetVerticalAlignment(VAlign_Center);
		NightRaidReportPanel->SetVisibility(ESlateVisibility::Collapsed);
		HUDCanvas->AddChildToCanvas(NightRaidReportPanel);

		NightRaidReportText = WidgetTree->ConstructWidget<UTextBlock>(
			UTextBlock::StaticClass(), TEXT("NightRaidReportText"));
		NightRaidReportText->SetJustification(ETextJustify::Center);
		NightRaidReportText->SetColorAndOpacity(
			FSlateColor(LDUIColors::PaperText));
		FSlateFontInfo Font = NightRaidReportText->Font;
		Font.Size = 30.f;
		NightRaidReportText->SetFont(Font);
		NightRaidReportText->SetVisibility(
			ESlateVisibility::HitTestInvisible);
		NightRaidReportPanel->SetContent(NightRaidReportText);
	}
	if (!CampProsperityBadgeText && WidgetTree && HUDCanvas)
	{
		// 营地繁荣度角标（任务追踪正下方一行，右对齐贴右缘）：
		// 纯展示不吃触摸，默认隐藏，首次 Refresh 按组件真值
		// 决定显隐；灰黄字与繁荣度面板等级汇总同色，不抢
		// 小地图/任务追踪注意力。
		CampProsperityBadgeText = WidgetTree->ConstructWidget<UTextBlock>(
			UTextBlock::StaticClass(), TEXT("CampProsperityBadgeText"));
		CampProsperityBadgeText->SetJustification(ETextJustify::Right);
		CampProsperityBadgeText->SetColorAndOpacity(FSlateColor(LDUIColors::AshYellow));
		FSlateFontInfo Font = CampProsperityBadgeText->Font;
		Font.Size = 26.f;
		CampProsperityBadgeText->SetFont(Font);
		CampProsperityBadgeText->SetVisibility(ESlateVisibility::Collapsed);
		HUDCanvas->AddChildToCanvas(CampProsperityBadgeText);
	}
	if (!MotorcycleFuelText && WidgetTree && HUDCanvas)
	{
		// 油量标签（叠在油量条上左对齐）：纯展示不吃触摸，
		// 默认隐藏与油量条同显隐；字号压到条高 26 内可读。
		MotorcycleFuelText = WidgetTree->ConstructWidget<UTextBlock>(
			UTextBlock::StaticClass(), TEXT("MotorcycleFuelText"));
		MotorcycleFuelText->SetJustification(ETextJustify::Left);
		MotorcycleFuelText->SetColorAndOpacity(FSlateColor(LDUIColors::PaperText));
		FSlateFontInfo Font = MotorcycleFuelText->Font;
		Font.Size = 20.f;
		MotorcycleFuelText->SetFont(Font);
		MotorcycleFuelText->SetVisibility(ESlateVisibility::Collapsed);
		HUDCanvas->AddChildToCanvas(MotorcycleFuelText);
	}
	if (!MotorcycleHealthText && WidgetTree && HUDCanvas)
	{
		// 耐久标签（叠在耐久条上，口径同油量标签）
		MotorcycleHealthText = WidgetTree->ConstructWidget<UTextBlock>(
			UTextBlock::StaticClass(), TEXT("MotorcycleHealthText"));
		MotorcycleHealthText->SetJustification(ETextJustify::Left);
		MotorcycleHealthText->SetColorAndOpacity(FSlateColor(LDUIColors::PaperText));
		FSlateFontInfo Font = MotorcycleHealthText->Font;
		Font.Size = 20.f;
		MotorcycleHealthText->SetFont(Font);
		MotorcycleHealthText->SetVisibility(ESlateVisibility::Collapsed);
		HUDCanvas->AddChildToCanvas(MotorcycleHealthText);
	}
	if (!WeaponDurabilityText && WidgetTree && HUDCanvas)
	{
		// 武器耐久标签（叠在耐久条上左对齐）：纯展示不吃
		// 触摸，默认隐藏与耐久条同显隐；字号压到条高 26
		// 内可读（同摩托标签口径）。
		WeaponDurabilityText = WidgetTree->ConstructWidget<UTextBlock>(
			UTextBlock::StaticClass(), TEXT("WeaponDurabilityText"));
		WeaponDurabilityText->SetJustification(ETextJustify::Left);
		WeaponDurabilityText->SetColorAndOpacity(FSlateColor(LDUIColors::PaperText));
		FSlateFontInfo Font = WeaponDurabilityText->Font;
		Font.Size = 20.f;
		WeaponDurabilityText->SetFont(Font);
		WeaponDurabilityText->SetVisibility(ESlateVisibility::Collapsed);
		HUDCanvas->AddChildToCanvas(WeaponDurabilityText);
	}
	if (!GeneratorFuelText && WidgetTree && HUDCanvas)
	{
		// 发电机油量标签（叠在油量条上左对齐）：纯展示不吃
		// 触摸，默认隐藏与油量条同显隐；字号压到条高 22
		// 内可读（同感染阶段标签口径）。
		GeneratorFuelText = WidgetTree->ConstructWidget<UTextBlock>(
			UTextBlock::StaticClass(), TEXT("GeneratorFuelText"));
		GeneratorFuelText->SetJustification(ETextJustify::Left);
		GeneratorFuelText->SetColorAndOpacity(FSlateColor(LDUIColors::PaperText));
		FSlateFontInfo Font = GeneratorFuelText->Font;
		Font.Size = 20.f;
		GeneratorFuelText->SetFont(Font);
		GeneratorFuelText->SetVisibility(ESlateVisibility::Collapsed);
		HUDCanvas->AddChildToCanvas(GeneratorFuelText);
	}
	if (!GeneratorLoadText && WidgetTree && HUDCanvas)
	{
		// 发电机负载标签（叠在负载条上，口径同油量标签）
		GeneratorLoadText = WidgetTree->ConstructWidget<UTextBlock>(
			UTextBlock::StaticClass(), TEXT("GeneratorLoadText"));
		GeneratorLoadText->SetJustification(ETextJustify::Left);
		GeneratorLoadText->SetColorAndOpacity(FSlateColor(LDUIColors::PaperText));
		FSlateFontInfo Font = GeneratorLoadText->Font;
		Font.Size = 20.f;
		GeneratorLoadText->SetFont(Font);
		GeneratorLoadText->SetVisibility(ESlateVisibility::Collapsed);
		HUDCanvas->AddChildToCanvas(GeneratorLoadText);
	}
	if (!Crosshair && WidgetTree && HUDCanvas)
	{
		UTextBlock* Dot = WidgetTree->ConstructWidget<UTextBlock>(UTextBlock::StaticClass(), TEXT("Crosshair"));
		Dot->SetText(FText::FromString(TEXT("+")));
		Dot->SetJustification(ETextJustify::Center);
		Dot->SetColorAndOpacity(FSlateColor(LDUIColors::PaperText));
		Dot->SetVisibility(ESlateVisibility::Collapsed);
		HUDCanvas->AddChildToCanvas(Dot);
		Crosshair = Dot;
	}
	SyncCrosshairVisibility(); // 镜内不叠普通准星（统一口径）
	if (LookArea)
	{
		LookArea->LookSensitivity = LookSensitivity;
	}
}

void ULDTouchHUDWidget::WireDelegates()
{
	ULDTouchButtonWidget* Buttons[] = { BtnAttack, BtnAim, BtnJump, BtnSprint, BtnInteract, BtnFlashlight, BtnThrowMolotov, BtnThrowPipeBomb, BtnLaunchFlare, BtnThrowNoiseDecoy, BtnThrottle, BtnBrake, BtnDismount, BtnRefuel, BtnRepair };
	for (ULDTouchButtonWidget* Btn : Buttons)
	{
		if (!Btn) continue;
		Btn->OnButtonPressed.AddUniqueDynamic(this, &ULDTouchHUDWidget::HandleButtonPressed);
		Btn->OnButtonReleased.AddUniqueDynamic(this, &ULDTouchHUDWidget::HandleButtonReleased);
		Btn->OnButtonLongPress.AddUniqueDynamic(this, &ULDTouchHUDWidget::HandleButtonLongPress);
	}
	// 蹲伏钮单独绑定（不进上面通用分发数组，防其暂填的
	// Interact Action 误触发交互；松开/长按无动作不绑）。
	if (BtnCrouch)
	{
		BtnCrouch->OnButtonPressed.AddUniqueDynamic(this, &ULDTouchHUDWidget::HandleCrouchButtonPressed);
	}
	// 攀爬钮单独绑定（同蹲伏钮口径，不进通用分发数组）
	if (BtnClimb)
	{
		BtnClimb->OnButtonPressed.AddUniqueDynamic(this, &ULDTouchHUDWidget::HandleClimbButtonPressed);
	}
	// 切枪钮单独绑定（同蹲伏钮口径，不进通用分发数组，
	// 防其暂填的 Interact Action 误触发交互）
	if (BtnSwitchWeapon)
	{
		BtnSwitchWeapon->OnButtonPressed.AddUniqueDynamic(this, &ULDTouchHUDWidget::HandleSwitchWeaponButtonPressed);
	}
	if (Joystick)
	{
		Joystick->OnJoystickMoved.AddUniqueDynamic(this, &ULDTouchHUDWidget::HandleJoystickMoved);
		Joystick->OnJoystickReleased.AddUniqueDynamic(this, &ULDTouchHUDWidget::HandleJoystickReleased);
	}
	if (LookArea)
	{
		LookArea->OnLookDelta.AddUniqueDynamic(this, &ULDTouchHUDWidget::HandleLookDelta);
	}
	if (Hotbar)
	{
		Hotbar->OnSelectionChanged.AddUniqueDynamic(this, &ULDTouchHUDWidget::HandleHotbarSelection);
		Hotbar->OnSwapRequested.AddUniqueDynamic(this, &ULDTouchHUDWidget::HandleHotbarSwap);
	}
	if (Drawer)
	{
		Drawer->OnEntryClicked.AddUniqueDynamic(this, &ULDTouchHUDWidget::HandleDrawerEntry);
		Drawer->OnDrawerToggled.AddUniqueDynamic(this, &ULDTouchHUDWidget::HandleDrawerToggled);
	}
	if (SettingsPanel)
	{
		// WBP 预绑的设置面板：默认收起，关闭按钮回调收起。
		SettingsPanel->OnClosed.AddUniqueDynamic(this, &ULDTouchHUDWidget::HandleSettingsClosed);
		SettingsPanel->OnReplayTutorialRequested.AddUniqueDynamic(this, &ULDTouchHUDWidget::HandleReplayTutorialRequested);
		SettingsPanel->SetVisibility(ESlateVisibility::Collapsed);
		bSettingsOpen = false;
	}
	if (CraftBuildPanel)
	{
		// WBP 预绑的制作/建造面板：默认收起，关闭按钮回调收起。
		CraftBuildPanel->OnClosed.AddUniqueDynamic(this, &ULDTouchHUDWidget::HandleCraftBuildClosed);
		CraftBuildPanel->SetVisibility(ESlateVisibility::Collapsed);
		bCraftBuildOpen = false;
	}
	if (BackpackPanel)
	{
		// WBP 预绑的背包面板：默认收起，关闭按钮回调收起。
		BackpackPanel->OnClosed.AddUniqueDynamic(this, &ULDTouchHUDWidget::HandleBackpackClosed);
		BackpackPanel->OnDogSaddlebagRequested.AddUniqueDynamic(this, &ULDTouchHUDWidget::HandleDogSaddlebagRequested);
		BackpackPanel->SetVisibility(ESlateVisibility::Collapsed);
		bBackpackOpen = false;
	}
	if (QuestLogPanel)
	{
		// WBP 预绑的任务面板：默认收起，关闭按钮回调收起。
		QuestLogPanel->OnClosed.AddUniqueDynamic(this, &ULDTouchHUDWidget::HandleQuestLogClosed);
		QuestLogPanel->SetVisibility(ESlateVisibility::Collapsed);
		bQuestLogOpen = false;
	}
	if (WorldMapPanel)
	{
		// WBP 预绑的大地图面板：默认收起，关闭按钮回调收起（停定时器）。
		WorldMapPanel->OnClosed.AddUniqueDynamic(this, &ULDTouchHUDWidget::HandleWorldMapClosed);
		WorldMapPanel->SetVisibility(ESlateVisibility::Collapsed);
		bWorldMapOpen = false;
	}
	if (RadioLogPanel)
	{
		// WBP 预绑的营地电台面板：默认收起，关闭按钮回调收起。
		RadioLogPanel->OnClosed.AddUniqueDynamic(this, &ULDTouchHUDWidget::HandleRadioLogClosed);
		RadioLogPanel->SetVisibility(ESlateVisibility::Collapsed);
		bRadioLogOpen = false;
	}
	if (AchievementListPanel)
	{
		// WBP 预绑的成就列表面板：默认收起，关闭按钮回调收起。
		AchievementListPanel->OnClosed.AddUniqueDynamic(this, &ULDTouchHUDWidget::HandleAchievementListClosed);
		AchievementListPanel->SetVisibility(ESlateVisibility::Collapsed);
		bAchievementListOpen = false;
	}
	if (CampProsperityPanel)
	{
		// WBP 预绑的营地繁荣度面板：默认收起，关闭按钮回调收起。
		CampProsperityPanel->OnClosed.AddUniqueDynamic(this, &ULDTouchHUDWidget::HandleCampProsperityClosed);
		CampProsperityPanel->SetVisibility(ESlateVisibility::Collapsed);
		bCampProsperityOpen = false;
	}
	if (TradePanel)
	{
		// WBP 预绑的交易面板：默认收起，关闭钮/游商离场回调收起
		// （懒创建路径在 EnsureTradePanel 同样绑，AddUnique 去重）。
		TradePanel->OnClosed.AddUniqueDynamic(this, &ULDTouchHUDWidget::HandleTradeClosed);
		TradePanel->SetVisibility(ESlateVisibility::Collapsed);
		bTradeOpen = false;
	}
	if (CodexPanel)
	{
		// WBP 预绑的图鉴面板：默认收起，关闭按钮回调收起。
		CodexPanel->OnClosed.AddUniqueDynamic(this, &ULDTouchHUDWidget::HandleCodexClosed);
		CodexPanel->SetVisibility(ESlateVisibility::Collapsed);
		bCodexOpen = false;
	}
	if (SkillPanel)
	{
		// WBP 预绑的技能熟练度面板：默认收起，关闭按钮回调收起。
		SkillPanel->OnClosed.AddUniqueDynamic(this, &ULDTouchHUDWidget::HandleSkillClosed);
		SkillPanel->SetVisibility(ESlateVisibility::Collapsed);
		bSkillOpen = false;
	}
	if (WeatherForecastPanel)
	{
		// WBP 预绑的天气预报全文面板：默认收起，关闭按钮回调收起。
		WeatherForecastPanel->OnClosed.AddUniqueDynamic(this, &ULDTouchHUDWidget::HandleWeatherForecastClosed);
		WeatherForecastPanel->SetVisibility(ESlateVisibility::Collapsed);
		bWeatherForecastOpen = false;
	}
	if (FastTravelPanel)
	{
		// WBP 预绑的旅行面板：默认收起，关闭钮/旅行成功回调收起，
		// 点选失败回调转 Toast（懒创建路径同样绑，AddUnique 去重）。
		FastTravelPanel->OnClosed.AddUniqueDynamic(this, &ULDTouchHUDWidget::HandleFastTravelClosed);
		FastTravelPanel->OnTravelFailed.AddUniqueDynamic(this, &ULDTouchHUDWidget::HandleFastTravelFailed);
		FastTravelPanel->SetVisibility(ESlateVisibility::Collapsed);
		bFastTravelOpen = false;
	}
}

void ULDTouchHUDWidget::PlaceOnCanvas(UWidget* Widget, const FAnchors& Anchors,
	FVector2D Alignment, FVector2D Position, FVector2D Size, int32 ZOrder)
{
	if (!Widget) return;
	// 只校正 CanvasPanel 里的子控件；WBP 放别的容器时设计器布局优先。
	if (UCanvasPanelSlot* Slot = Cast<UCanvasPanelSlot>(Widget->Slot.Get()))
	{
		Slot->SetAnchors(Anchors);
		Slot->SetAlignment(Alignment);
		Slot->SetPosition(Position);
		Slot->SetSize(Size);
		Slot->SetZOrder(ZOrder);
	}
}

void ULDTouchHUDWidget::ApplyLayout(const FLDUILayoutSpec& Spec)
{
	const float L = SafeAreaInsets.Left;
	const float T = SafeAreaInsets.Top;
	const float R = SafeAreaInsets.Right;
	const float B = SafeAreaInsets.Bottom;

	// 右半屏视角区：锚 (0.5,0)-(1,1) 全拉伸，Z 最低，按钮永远先吃触摸。
	if (LookArea)
	{
		if (UCanvasPanelSlot* Slot = Cast<UCanvasPanelSlot>(LookArea->Slot.Get()))
		{
			Slot->SetAnchors(FAnchors(0.5f, 0.f, 1.f, 1.f));
			Slot->SetOffsets(FMargin(0.f));
			Slot->SetZOrder(FLDUILayoutSpec::ZLookArea);
		}
	}

	// 左下摇杆区
	PlaceOnCanvas(Joystick.Get(), FAnchors(0.f, 1.f, 0.f, 1.f), FVector2D(0.f, 1.f),
		FVector2D(L, -B), Spec.JoystickZoneSize, FLDUILayoutSpec::ZJoystick);
	if (Joystick)
	{
		Joystick->MaxRadius = Spec.JoystickBaseDiameter * 0.5f;
	}

	// 左上生存条簇：生命粗条 + 饱食/水分/体力/体温/感染细条，
	// 间距 6（感染条在簇底，下缘约 SafeTop+170=198，左中收纳
	// 盒上缘约 218 仍留间隙；感染为 0 时整条 Collapsed 槽位
	// 保留、其余条不跳动；不挤右下战斗按钮、不动底中物品栏）
	const float BarW = Spec.SurvivalSize.X;
	float Y = T;
	PlaceOnCanvas(HealthBar.Get(), FAnchors(0.f, 0.f, 0.f, 0.f), FVector2D(0.f, 0.f),
		FVector2D(L, Y), FVector2D(BarW, Spec.SurvivalHealthBarHeight), FLDUILayoutSpec::ZInfo);
	Y += Spec.SurvivalHealthBarHeight + 6.f;
	PlaceOnCanvas(FoodBar.Get(), FAnchors(0.f, 0.f, 0.f, 0.f), FVector2D(0.f, 0.f),
		FVector2D(L, Y), FVector2D(BarW, Spec.SurvivalBarHeight), FLDUILayoutSpec::ZInfo);
	Y += Spec.SurvivalBarHeight + 6.f;
	PlaceOnCanvas(WaterBar.Get(), FAnchors(0.f, 0.f, 0.f, 0.f), FVector2D(0.f, 0.f),
		FVector2D(L, Y), FVector2D(BarW, Spec.SurvivalBarHeight), FLDUILayoutSpec::ZInfo);
	Y += Spec.SurvivalBarHeight + 6.f;
	PlaceOnCanvas(StaminaBar.Get(), FAnchors(0.f, 0.f, 0.f, 0.f), FVector2D(0.f, 0.f),
		FVector2D(L, Y), FVector2D(BarW, Spec.SurvivalBarHeight), FLDUILayoutSpec::ZInfo);
	Y += Spec.SurvivalBarHeight + 6.f;
	PlaceOnCanvas(TemperatureBar.Get(), FAnchors(0.f, 0.f, 0.f, 0.f), FVector2D(0.f, 0.f),
		FVector2D(L, Y), FVector2D(BarW, Spec.SurvivalBarHeight), FLDUILayoutSpec::ZInfo);
	Y += Spec.SurvivalBarHeight + 6.f;
	PlaceOnCanvas(InfectionBar.Get(), FAnchors(0.f, 0.f, 0.f, 0.f), FVector2D(0.f, 0.f),
		FVector2D(L, Y), FVector2D(BarW, Spec.SurvivalBarHeight), FLDUILayoutSpec::ZInfo);
	// 阶段标签叠在感染条上（左内缩 10，Z 高一层；纯展示
	// HitTestInvisible，与感染条同显隐，见 RefreshInfectionBarInternal）
	PlaceOnCanvas(InfectionStageText.Get(), FAnchors(0.f, 0.f, 0.f, 0.f), FVector2D(0.f, 0.f),
		FVector2D(L + 10.f, Y), FVector2D(BarW - 20.f, Spec.SurvivalBarHeight),
		FLDUILayoutSpec::ZInfo + 1);
	// 辐射条：感染条正下方条件槽（标准档 y 204~226），阶段
	// 标签叠在条上同感染口径；为 0 时 Collapsed、槽位固定，
	// 其余元素不跳动。辐射显示时下缘与左中收纳盒上缘约 218
	// 短暂纵向重叠，收纳盒展开面板 Z 序更高盖住下段属瞬时
	// 遮挡（关盒恢复），条 HitTestInvisible 永不挡触摸。
	Y += Spec.SurvivalBarHeight + 6.f;
	PlaceOnCanvas(RadiationBar.Get(), FAnchors(0.f, 0.f, 0.f, 0.f), FVector2D(0.f, 0.f),
		FVector2D(L, Y), FVector2D(BarW, Spec.SurvivalBarHeight), FLDUILayoutSpec::ZInfo);
	PlaceOnCanvas(RadiationStageText.Get(), FAnchors(0.f, 0.f, 0.f, 0.f), FVector2D(0.f, 0.f),
		FVector2D(L + 10.f, Y), FVector2D(BarW - 20.f, Spec.SurvivalBarHeight),
		FLDUILayoutSpec::ZInfo + 1);
	// 餐食增益小条：辐射条槽位正下方一行（标准档 y 232~260，
	// 辐射条集成后顺延一槽），左缘避开收纳盒标签竖条
	// （L~L+DrawerTabWidth），宽与生存簇同宽向右展开（三增益
	// 并列一行放得下，右缘 608 不碰顶中引导条/Toast）；槽位
	// 固定，无增益 Collapsed 不引起其余元素跳动。收纳盒展开
	// 时面板（ZDrawer）盖住小条左段属可接受的瞬时遮挡，关盒
	// 即恢复；小条 HitTestInvisible 永不挡触摸，更不挤右下
	// 战斗按钮与底中物品栏。
	PlaceOnCanvas(MealBuffText.Get(), FAnchors(0.f, 0.f, 0.f, 0.f), FVector2D(0.f, 0.f),
		FVector2D(L + Spec.DrawerTabWidth + 8.f, Y + Spec.SurvivalBarHeight + 6.f),
		FVector2D(BarW, 28.f), FLDUILayoutSpec::ZInfo + 1);
	// 伤势小字：餐食增益小条正下方一行（槽位固定，无伤势
	// Collapsed 不引起跳动；左缘同餐食条避开收纳盒标签竖条，
	// HitTestInvisible 永不挡触摸，不挤右下战斗按钮与底中
	// 物品栏，收纳盒展开盖住左段属瞬时遮挡同餐食条口径）。
	PlaceOnCanvas(WoundText.Get(), FAnchors(0.f, 0.f, 0.f, 0.f), FVector2D(0.f, 0.f),
		FVector2D(L + Spec.DrawerTabWidth + 8.f, Y + Spec.SurvivalBarHeight + 40.f),
		FVector2D(BarW, 28.f), FLDUILayoutSpec::ZInfo + 1);
	// 雨天湿身小字：伤势小字正下方一行（槽位固定，干爽
	// Collapsed 不引起跳动；左缘同伤势小字避开收纳盒标签
	// 竖条，HitTestInvisible 永不挡触摸，不挤右下战斗
	// 按钮与底中物品栏，收纳盒展开盖住左段属瞬时遮挡同
	// 餐食条口径）。文案较长，宽放宽到生存簇 1.6 倍向右
	// 展开（右缘不碰顶中引导条/Toast 槽）。
	PlaceOnCanvas(WetnessText.Get(), FAnchors(0.f, 0.f, 0.f, 0.f), FVector2D(0.f, 0.f),
		FVector2D(L + Spec.DrawerTabWidth + 8.f, Y + Spec.SurvivalBarHeight + 74.f),
		FVector2D(BarW * 1.6f, 28.f), FLDUILayoutSpec::ZInfo + 1);
	// 酸雨小字：湿身小字正下方一行（槽位固定，无酸雨
	// Collapsed 不引起跳动；左缘/宽同湿身小字，HitTestInvisible
	// 永不挡触摸，不挤右下战斗按钮与底中物品栏）。
	PlaceOnCanvas(AcidRainText.Get(), FAnchors(0.f, 0.f, 0.f, 0.f), FVector2D(0.f, 0.f),
		FVector2D(L + Spec.DrawerTabWidth + 8.f, Y + Spec.SurvivalBarHeight + 108.f),
		FVector2D(BarW * 1.6f, 28.f), FLDUILayoutSpec::ZInfo + 1);
	// 寒潮小字：酸雨小字正下方一行（槽位固定，无寒潮
	// Collapsed 不引起跳动；左缘/宽同酸雨小字，HitTestInvisible
	// 永不挡触摸，不挤右下战斗按钮与底中物品栏）。发电机条
	// 顺延一槽（+142 -> +176，见下），左下摇杆区上缘约 y612
	// 仍留足间隙。
	PlaceOnCanvas(ColdSnapText.Get(), FAnchors(0.f, 0.f, 0.f, 0.f), FVector2D(0.f, 0.f),
		FVector2D(L + Spec.DrawerTabWidth + 8.f, Y + Spec.SurvivalBarHeight + 142.f),
		FVector2D(BarW * 1.6f, 28.f), FLDUILayoutSpec::ZInfo + 1);
	// 涂层小字：寒潮小字正下方一行（槽位固定，无涂层
	// Collapsed 不引起跳动；左缘/宽同寒潮小字，HitTestInvisible
	// 永不挡触摸，不挤右下战斗按钮与底中物品栏）。发电机条
	// 顺延一槽（+176 -> +210，见下）。
	PlaceOnCanvas(CoatingText.Get(), FAnchors(0.f, 0.f, 0.f, 0.f), FVector2D(0.f, 0.f),
		FVector2D(L + Spec.DrawerTabWidth + 8.f, Y + Spec.SurvivalBarHeight + 176.f),
		FVector2D(BarW * 1.6f, 28.f), FLDUILayoutSpec::ZInfo + 1);
	// 发电机油量/负载条：湿身小字正下方固定两槽（油量在
	// 上、负载在下，条高同生存细条 22、间距 6；左缘同餐食/
	// 伤势/湿身小字避开收纳盒标签竖条，宽同生存簇 BarW）。
	// 标准档：x148~608、油量 y368~390、负载 y396~418——
	// 上方寒潮小字下缘 y362 留 6 间隙，下方左下摇杆区上缘
	// 约 y612、底中物品栏顶缘约 y1116、右下战斗常驻 x2096
	// 以右均纵横不压；紧凑档同公式 x148~528、y 同标准档
	// （条高不变）。收纳盒展开面板（ZDrawer）盖住左段属
	// 瞬时遮挡同餐食条口径，关盒恢复；条与标签
	// HitTestInvisible 永不挡触摸。槽位固定，无台整组
	// Collapsed 不引起其余元素跳动。
	const float GeneratorBarX = L + Spec.DrawerTabWidth + 8.f;
	const float GeneratorFuelY = Y + Spec.SurvivalBarHeight + 210.f; // 涂层小字占 +176 槽后顺延
	const float GeneratorLoadY = GeneratorFuelY + Spec.SurvivalBarHeight + 6.f;
	PlaceOnCanvas(GeneratorFuelBar.Get(), FAnchors(0.f, 0.f, 0.f, 0.f), FVector2D(0.f, 0.f),
		FVector2D(GeneratorBarX, GeneratorFuelY),
		FVector2D(BarW, Spec.SurvivalBarHeight), FLDUILayoutSpec::ZInfo);
	PlaceOnCanvas(GeneratorFuelText.Get(), FAnchors(0.f, 0.f, 0.f, 0.f), FVector2D(0.f, 0.f),
		FVector2D(GeneratorBarX + 10.f, GeneratorFuelY),
		FVector2D(BarW - 20.f, Spec.SurvivalBarHeight), FLDUILayoutSpec::ZInfo + 1);
	PlaceOnCanvas(GeneratorLoadBar.Get(), FAnchors(0.f, 0.f, 0.f, 0.f), FVector2D(0.f, 0.f),
		FVector2D(GeneratorBarX, GeneratorLoadY),
		FVector2D(BarW, Spec.SurvivalBarHeight), FLDUILayoutSpec::ZInfo);
	PlaceOnCanvas(GeneratorLoadText.Get(), FAnchors(0.f, 0.f, 0.f, 0.f), FVector2D(0.f, 0.f),
		FVector2D(GeneratorBarX + 10.f, GeneratorLoadY),
		FVector2D(BarW - 20.f, Spec.SurvivalBarHeight), FLDUILayoutSpec::ZInfo + 1);
	// 风场小字：发电机负载条正下方一行（电力区紧邻，槽位
	// 固定，未挂组件 Collapsed 不引起跳动；左缘同发电机条
	// 避开收纳盒标签竖条、横屏安全区内）。摘要文案较长
	// （季节+寒潮+台数），宽放宽到生存簇 1.9 倍向右展开
	// （标准档 x148~1022、y 约 498~526，紧凑档 x148~870；
	// 下方左下摇杆区上缘约 y612、右下战斗常驻 x2096 以右、
	// 底中物品栏顶缘约 y1116 均不压）。HitTestInvisible
	// 永不挡触摸，收纳盒展开盖住左段属瞬时遮挡同餐食条
	// 口径，关盒恢复。
	PlaceOnCanvas(WindFieldText.Get(), FAnchors(0.f, 0.f, 0.f, 0.f), FVector2D(0.f, 0.f),
		FVector2D(GeneratorBarX, GeneratorLoadY + Spec.SurvivalBarHeight + 6.f),
		FVector2D(BarW * 1.9f, 28.f), FLDUILayoutSpec::ZInfo + 1);
	// 稻草人状态小字：风场小字正下方一行（槽位固定，无稻
	// 草人 Collapsed 不引起跳动；左缘/宽同风场小字，标准
	// 档 y 约 532~560，下方左下摇杆区上缘约 y612、右下
	// 战斗常驻 x2096 以右、底中物品栏顶缘约 y1116 均不
	// 压）。HitTestInvisible 永不挡触摸，收纳盒展开盖住
	// 左段属瞬时遮挡同餐食条口径，关盒恢复。
	PlaceOnCanvas(ScarecrowText.Get(), FAnchors(0.f, 0.f, 0.f, 0.f), FVector2D(0.f, 0.f),
		FVector2D(GeneratorBarX,
			GeneratorLoadY + Spec.SurvivalBarHeight + 6.f + 34.f),
		FVector2D(BarW * 1.9f, 28.f), FLDUILayoutSpec::ZInfo + 1);
	// 夜袭战报面板：顶中 Boss 血条槽正下方固定槽（上缘约
	// 384、下缘约 656 标准档，880×272 装下 7 行战报）；
	// 非模态 HitTestInvisible 不吃触摸，远离底中物品栏与
	// 右下战斗常驻区（上缘约 y792），显示约 7 秒自动收，
	// 槽位固定不随 Toast/Boss 血条显隐跳动。Z 高于 Toast
	// 槽同层信息、低于物品栏/战斗钮。
	PlaceOnCanvas(NightRaidReportPanel.Get(),
		FAnchors(0.5f, 0.f, 0.5f, 0.f), FVector2D(0.5f, 0.f),
		FVector2D(0.f, SafeAreaInsets.Top + ULDCompassWidget::CompassHeight
			+ ULDCompassWidget::GapBelowCompass + Spec.DayTextSize.Y + 30.f /*预报小字槽*/
			+ ULDTutorialHintWidget::GapBelowDayText
			+ ULDTutorialHintWidget::HintHeight
			+ ULDToastWidget::GapBelowTutorialHint
			+ ULDToastWidget::ToastHeight
			+ ULDBossHealthWidget::GapBelowToast
			+ ULDBossHealthWidget::BossBarHeight + 12.f),
		FVector2D(880.f, 272.f), FLDUILayoutSpec::ZInfo + 3);

	// 顶部指南针条：顶中最上槽（900x44），天数/引导/Toast/
	// Boss 血条整体下移 CompassHeight+GapBelowCompass=48；
	// HitTestInvisible 不挡触摸、不压战斗钮/物品栏。
	PlaceOnCanvas(Compass.Get(), FAnchors(0.5f, 0.f, 0.5f, 0.f), FVector2D(0.5f, 0.f),
		FVector2D(0.f, T),
		FVector2D(ULDCompassWidget::CompassWidth, ULDCompassWidget::CompassHeight),
		FLDUILayoutSpec::ZInfo);

	// 顶中天数/时段（指南针正下方）
	PlaceOnCanvas(DayText.Get(), FAnchors(0.5f, 0.f, 0.5f, 0.f), FVector2D(0.5f, 0.f),
		FVector2D(0.f, T + ULDCompassWidget::CompassHeight
			+ ULDCompassWidget::GapBelowCompass),
		Spec.DayTextSize, FLDUILayoutSpec::ZInfo);

	// 天气预报头条小字：天数行正下方固定槽（高 28+2 间隙，
	// 下方引导条/Toast/Boss 血条/夜袭战报各顺延 30；居中
	// HitTestInvisible，不压战斗钮/物品栏）。
	PlaceOnCanvas(ForecastText.Get(), FAnchors(0.5f, 0.f, 0.5f, 0.f), FVector2D(0.5f, 0.f),
		FVector2D(0.f, T + ULDCompassWidget::CompassHeight
			+ ULDCompassWidget::GapBelowCompass + Spec.DayTextSize.Y + 2.f),
		FVector2D(Spec.DayTextSize.X * 1.6f, 28.f), FLDUILayoutSpec::ZInfo);

	// 新手引导小条：顶中天数文本正下方（1080x84，下缘约
	// SafeTop+44+12+84=168），不压生存条/小地图/任务追踪/
	// 收纳盒/物品栏/战斗簇；根 SelfHitTestInvisible 仅「跳过」
	// 钮可点。完成/跳过/已完成读档时整条 Collapsed 不占屏。
	PlaceOnCanvas(TutorialHint.Get(), FAnchors(0.5f, 0.f, 0.5f, 0.f), FVector2D(0.5f, 0.f),
		FVector2D(0.f, T + ULDCompassWidget::CompassHeight
			+ ULDCompassWidget::GapBelowCompass + Spec.DayTextSize.Y + 30.f /*预报小字槽*/
			+ ULDTutorialHintWidget::GapBelowDayText),
		FVector2D(ULDTutorialHintWidget::HintWidth, ULDTutorialHintWidget::HintHeight),
		FLDUILayoutSpec::ZInfo + 2);

	// Toast 轻提示：引导条正下方（960×76，下缘约 256），不压
	// 生存条/小地图/任务追踪/收纳盒/底中物品栏/右下战斗簇；
	// 懒创建前 Toast 为空，PlaceToast 内判空。Z 高于引导条、
	// 低于物品栏/战斗钮（本身 HitTestInvisible 不吃触摸）。
	PlaceToast(Spec);
	// Boss 血条：Toast 正下方固定槽，懒创建前为空、Place 内判空。
	PlaceBossHealthBar(Spec);

	// 右上小地图
	PlaceOnCanvas(Minimap.Get(), FAnchors(1.f, 0.f, 1.f, 0.f), FVector2D(1.f, 0.f),
		FVector2D(-R, T), Spec.MinimapSize, FLDUILayoutSpec::ZInfo);

	// 任务追踪：小地图正下方（右缘对齐），下缘远在右下战斗簇
	// 上缘之上，不压战斗按钮/底中物品栏；纯展示 HitTestInvisible，
	// 无任务时控件自身 Collapsed 不占屏。
	PlaceOnCanvas(QuestTracker.Get(), FAnchors(1.f, 0.f, 1.f, 0.f), FVector2D(1.f, 0.f),
		FVector2D(-R, T + Spec.MinimapSize.Y + Spec.QuestTrackerGapBelowMinimap),
		Spec.QuestTrackerSize, FLDUILayoutSpec::ZInfo);

	// 营地繁荣度角标：任务追踪正下方固定槽（右缘对齐小
	// 地图/任务追踪，380×36）。标准档 y504~540、x2336~
	// 2716：不压小地图/任务追踪（下缘 492）、顶中天数/
	// 引导/Toast/Boss 血条、右下战斗常驻（上缘约 y792）、
	// 底中物品栏、骑乘油量条（右缘约 x2068）；紧凑档同
	// 公式 y428~464，同样避开。槽位固定，任务追踪显隐
	// 不引起角标跳动；HitTestInvisible 纯展示，不吃右
	// 半屏视角滑动触摸（打开面板走收纳盒「营地」）。
	PlaceOnCanvas(CampProsperityBadgeText.Get(), FAnchors(1.f, 0.f, 1.f, 0.f),
		FVector2D(1.f, 0.f),
		FVector2D(-R, T + Spec.MinimapSize.Y + Spec.QuestTrackerGapBelowMinimap
			+ Spec.QuestTrackerSize.Y + 12.f),
		FVector2D(380.f, 36.f), FLDUILayoutSpec::ZInfo);

	// 左中收纳盒（生存条与摇杆之间，不遮战斗/视角区）
	PlaceOnCanvas(Drawer.Get(), FAnchors(0.f, 0.42f, 0.f, 0.42f), FVector2D(0.f, 0.5f),
		FVector2D(L, 0.f), Spec.DrawerSize, FLDUILayoutSpec::ZDrawer);

	// 设置面板居中（1100×760）：打开时盖中心画面，右缘不进右下战斗区
	// （标准档右缘 1936 < 次级钮左缘 2096），战斗按钮全程常驻可点；
	// Z 高于收纳盒，面板打开时收纳盒标签在其下。
	if (SettingsPanel)
	{
		PlaceOnCanvas(SettingsPanel.Get(), FAnchors(0.5f, 0.5f, 0.5f, 0.5f), FVector2D(0.5f, 0.5f),
			FVector2D::ZeroVector, FVector2D(1100.f, 760.f), FLDUILayoutSpec::ZDrawer + 10);
	}

	// 制作/建造面板居中（1400×880）：右缘 2086 < 次级钮左缘 2096，
	// 下缘 1080 < 物品栏顶 1116，战斗按钮与物品栏全程常驻可点；
	// 放置模式下面板收起、只剩其底部放置条（根 SelfHitTestInvisible
	// 空白穿透，摇杆/视角不受影响）。与设置面板同 Z、互斥开关。
	if (CraftBuildPanel)
	{
		PlaceOnCanvas(CraftBuildPanel.Get(), FAnchors(0.5f, 0.5f, 0.5f, 0.5f), FVector2D(0.5f, 0.5f),
			FVector2D::ZeroVector, FVector2D(1400.f, 880.f), FLDUILayoutSpec::ZDrawer + 10);
	}

	// 背包面板与制作面板同规格居中（1400×880）、同 Z、互斥开关，
	// 不压右下战斗区与中间正下方物品栏。
	if (BackpackPanel)
	{
		PlaceOnCanvas(BackpackPanel.Get(), FAnchors(0.5f, 0.5f, 0.5f, 0.5f), FVector2D(0.5f, 0.5f),
			FVector2D::ZeroVector, FVector2D(1400.f, 880.f), FLDUILayoutSpec::ZDrawer + 10);
	}

	// 任务/大地图/营地电台面板与背包同规格居中（1400×880）、同 Z、
	// 十一面板互斥，不压右下战斗区与中间正下方物品栏。
	if (QuestLogPanel)
	{
		PlaceOnCanvas(QuestLogPanel.Get(), FAnchors(0.5f, 0.5f, 0.5f, 0.5f), FVector2D(0.5f, 0.5f),
			FVector2D::ZeroVector, FVector2D(1400.f, 880.f), FLDUILayoutSpec::ZDrawer + 10);
	}
	if (WorldMapPanel)
	{
		PlaceOnCanvas(WorldMapPanel.Get(), FAnchors(0.5f, 0.5f, 0.5f, 0.5f), FVector2D(0.5f, 0.5f),
			FVector2D::ZeroVector, FVector2D(1400.f, 880.f), FLDUILayoutSpec::ZDrawer + 10);
	}
	if (RadioLogPanel)
	{
		PlaceOnCanvas(RadioLogPanel.Get(), FAnchors(0.5f, 0.5f, 0.5f, 0.5f), FVector2D(0.5f, 0.5f),
			FVector2D::ZeroVector, FVector2D(1400.f, 880.f), FLDUILayoutSpec::ZDrawer + 10);
	}
	// 成就列表面板与任务面板同规格居中（1400×880）、同 Z、互斥
	// 开关，右缘不进右下战斗区、下缘不压中间正下方物品栏。
	if (AchievementListPanel)
	{
		PlaceOnCanvas(AchievementListPanel.Get(), FAnchors(0.5f, 0.5f, 0.5f, 0.5f), FVector2D(0.5f, 0.5f),
			FVector2D::ZeroVector, FVector2D(1400.f, 880.f), FLDUILayoutSpec::ZDrawer + 10);
	}
	// 营地繁荣度面板与成就面板同规格居中（1400×880）、同 Z、互斥
	// 开关，右缘不进右下战斗区、下缘不压中间正下方物品栏。
	if (CampProsperityPanel)
	{
		PlaceOnCanvas(CampProsperityPanel.Get(), FAnchors(0.5f, 0.5f, 0.5f, 0.5f), FVector2D(0.5f, 0.5f),
			FVector2D::ZeroVector, FVector2D(1400.f, 880.f), FLDUILayoutSpec::ZDrawer + 10);
	}
	// 交易面板与背包/储物同规格居中（1400×880）、同 Z、互斥
	// 开关（WBP 预绑时在此校正落位，懒创建时 EnsureTradePanel
	// 同公式落位），不压右下战斗区与中间正下方物品栏。
	if (TradePanel)
	{
		PlaceOnCanvas(TradePanel.Get(), FAnchors(0.5f, 0.5f, 0.5f, 0.5f), FVector2D(0.5f, 0.5f),
			FVector2D::ZeroVector, FVector2D(1400.f, 880.f), FLDUILayoutSpec::ZDrawer + 10);
	}
	// 图鉴/快速旅行面板与成就面板同规格居中（1400×880）、同 Z、
	// 互斥开关，右缘不进右下战斗区、下缘不压中间正下方物品栏。
	if (CodexPanel)
	{
		PlaceOnCanvas(CodexPanel.Get(), FAnchors(0.5f, 0.5f, 0.5f, 0.5f), FVector2D(0.5f, 0.5f),
			FVector2D::ZeroVector, FVector2D(1400.f, 880.f), FLDUILayoutSpec::ZDrawer + 10);
	}
	// 技能熟练度面板与图鉴面板同规格居中（1400×880）、同 Z、互斥
	// 开关，右缘不进右下战斗区、下缘不压中间正下方物品栏。
	if (SkillPanel)
	{
		PlaceOnCanvas(SkillPanel.Get(), FAnchors(0.5f, 0.5f, 0.5f, 0.5f), FVector2D(0.5f, 0.5f),
			FVector2D::ZeroVector, FVector2D(1400.f, 880.f), FLDUILayoutSpec::ZDrawer + 10);
	}
	// 天气预报全文面板同规格居中（1400×880）、同 Z、互斥开关，
	// 右缘不进右下战斗区、下缘不压中间正下方物品栏。
	if (WeatherForecastPanel)
	{
		PlaceOnCanvas(WeatherForecastPanel.Get(), FAnchors(0.5f, 0.5f, 0.5f, 0.5f), FVector2D(0.5f, 0.5f),
			FVector2D::ZeroVector, FVector2D(1400.f, 880.f), FLDUILayoutSpec::ZDrawer + 10);
	}
	if (FastTravelPanel)
	{
		PlaceOnCanvas(FastTravelPanel.Get(), FAnchors(0.5f, 0.5f, 0.5f, 0.5f), FVector2D(0.5f, 0.5f),
			FVector2D::ZeroVector, FVector2D(1400.f, 880.f), FLDUILayoutSpec::ZDrawer + 10);
	}
	// 瞭望塔驻守面板与快速旅行同规格居中（1400×880）、同 Z、
	// 互斥开关，右缘不进右下战斗区、下缘不压中间正下方
	// 物品栏，战斗按钮常驻不被遮挡（懒创建时 Ensure 同公式）
	if (WatchtowerGarrisonPanel)
	{
		PlaceOnCanvas(WatchtowerGarrisonPanel.Get(), FAnchors(0.5f, 0.5f, 0.5f, 0.5f), FVector2D(0.5f, 0.5f),
			FVector2D::ZeroVector, FVector2D(1400.f, 880.f), FLDUILayoutSpec::ZDrawer + 10);
	}

	// 游戏流程层全屏锚点（主菜单/暂停/死亡覆盖层）：Z 高于设置/制作
	// 面板与收纳盒，打开时下层一律点不到；关闭时整层 Collapsed，
	// 战斗按钮/物品栏常驻不受影响。
	if (GameFlowPanel)
	{
		if (UCanvasPanelSlot* Slot = Cast<UCanvasPanelSlot>(GameFlowPanel->Slot.Get()))
		{
			Slot->SetAnchors(FAnchors(0.f, 0.f, 1.f, 1.f));
			Slot->SetOffsets(FMargin(0.f));
			Slot->SetZOrder(FLDUILayoutSpec::ZDrawer + 20);
		}
	}

	// 物品栏：屏幕中间正下方
	PlaceOnCanvas(Hotbar.Get(), FAnchors(0.5f, 1.f, 0.5f, 1.f), FVector2D(0.5f, 1.f),
		FVector2D(0.f, -(B + Spec.HotbarBottomOffset)),
		FVector2D(Spec.HotbarWidth(), Spec.HotbarSlotSize), FLDUILayoutSpec::ZHotbar);
	if (Hotbar)
	{
		Hotbar->ApplySlotSize(Spec.HotbarSlotSize, Spec.HotbarSlotGap);
	}

	// 准星正中
	PlaceOnCanvas(Crosshair.Get(), FAnchors(0.5f, 0.5f, 0.5f, 0.5f), FVector2D(0.5f, 0.5f),
		FVector2D::ZeroVector, FVector2D(Spec.CrosshairSize, Spec.CrosshairSize),
		FLDUILayoutSpec::ZCrosshair);

	// 瞄准镜覆盖层全屏（懒创建前为空，Place 内判空）：Z 在
	// 摇杆之上、生存条/指南针/物品栏/战斗钮之下，遮罩只挡
	// 视线不盖控件、HitTestInvisible 不吃触摸。
	PlaceScopeOverlay();

	// 战斗簇（右下常驻）：攻击大钮贴角，跳跃在其左，疾跑在其上，
	// 瞄准在左上对角；采集/手电次级列再往左，不进收纳盒。
	const float E = Spec.CombatEdgeInset;
	const float G = Spec.CombatGap;
	const float Atk = Spec.AttackSize;
	const float Btn = Spec.CombatButtonSize;
	const float Sec = Spec.SecondaryButtonSize;
	const float SecX = Spec.SecondaryColumnInset();
	PlaceOnCanvas(BtnAttack.Get(), FAnchors(1.f, 1.f, 1.f, 1.f), FVector2D(1.f, 1.f),
		FVector2D(-(R + E), -(B + E)), FVector2D(Atk, Atk), FLDUILayoutSpec::ZCombat);
	PlaceOnCanvas(BtnJump.Get(), FAnchors(1.f, 1.f, 1.f, 1.f), FVector2D(1.f, 1.f),
		FVector2D(-(R + E + Atk + G), -(B + E)), FVector2D(Btn, Btn), FLDUILayoutSpec::ZCombat);
	PlaceOnCanvas(BtnSprint.Get(), FAnchors(1.f, 1.f, 1.f, 1.f), FVector2D(1.f, 1.f),
		FVector2D(-(R + E), -(B + E + Atk + G)), FVector2D(Btn, Btn), FLDUILayoutSpec::ZCombat);
	PlaceOnCanvas(BtnAim.Get(), FAnchors(1.f, 1.f, 1.f, 1.f), FVector2D(1.f, 1.f),
		FVector2D(-(R + E + Atk + G), -(B + E + Atk + G)), FVector2D(Btn, Btn), FLDUILayoutSpec::ZCombat);
	// 切枪钮：瞄准钮正上方一格（与瞄准/跳跃同列同尺寸，
	// 右拇指上滑一格即达），常驻战斗区、不进收纳盒。标准档
	// （2772×1280）：x2256~2424、y596~764——左邻次级钮列
	// 右缘 x2228 留 28 间隙，右邻疾跑钮 x2524 不重叠，上方
	// 繁荣度角标下缘约 y540、任务追踪下缘约 y492 均不压，
	// 底中物品栏右缘约 x1878 且顶缘约 y1116 纵横都不压。
	// 紧凑档（2276 宽）同公式：x1828~1972、y696~840，
	// 次级钮列右缘 x1808 留 20 间隙，任务追踪下缘约 y416、
	// 角标下缘约 y464 不压，物品栏右缘约 x1543 不压。
	PlaceOnCanvas(BtnSwitchWeapon.Get(), FAnchors(1.f, 1.f, 1.f, 1.f), FVector2D(1.f, 1.f),
		FVector2D(-(R + E + Atk + G), -(B + E + Atk + G + Btn + G)), FVector2D(Btn, Btn), FLDUILayoutSpec::ZCombat);
	// 锈铃罐钮：战斗簇疾跑钮正上方一格（与切枪同行同
	// 尺寸、右缘对齐攻击/疾跑列），常驻战斗区、不进
	// 收纳盒。次级钮列已排满到攀爬（顶钮 y136 起）、
	// 再往上加一格出屏，故不挤次级列、落战斗簇右上
	// 空格。标准档（2772×1280）：x2524~2692、y596~764
	// ——左邻切枪钮右缘 x2424 留 100 间隙，上方武器
	// 耐久条下缘 y586 留 10 间隙（条 HitTestInvisible
	// 不吃触摸），繁荣度角标下缘约 y540、任务追踪下缘
	// 约 y492 均不压，底中物品栏右缘约 x1878 不压。
	// 紧凑档（2276 宽）同公式：x2052~2196、y696~840，
	// 武器耐久条下缘 y686 留 10 间隙、角标下缘约 y464
	// 不压，物品栏右缘约 x1543 不压。骑乘时钮仍常驻
	// （与投掷钮同口径，点按由入口查骑乘拒绝）。
	PlaceOnCanvas(BtnThrowNoiseDecoy.Get(), FAnchors(1.f, 1.f, 1.f, 1.f), FVector2D(1.f, 1.f),
		FVector2D(-(R + E), -(B + E + Atk + G + Btn + G)), FVector2D(Btn, Btn), FLDUILayoutSpec::ZCombat);
	// 武器耐久条：切枪钮正上方一格空槽（条高 26、与切枪
	// 钮留 10 间隙，右缘对齐小地图/繁荣度角标向左展开
	// 380 宽）。标准档（2772x1280）：x2336~2716、
	// y560~586——上方繁荣度角标下缘约 y540 留 20 间隙，
	// 下方切枪钮上缘 y596、疾跑钮上缘约 y764 均不压，
	// 左邻次级钮列右缘 x2228、骑乘油量条右缘约 x2068
	// 均不重叠，底中物品栏右缘约 x1878/顶缘约 y1116
	// 纵横都不压。紧凑档（2276 宽）同公式：x1840~2220、
	// y660~686，角标下缘约 y464、切枪钮上缘 y696、次级
	// 钮列右缘 x1808 均不压。条与标签 HitTestInvisible
	// 纯展示，不吃右半屏视角滑动、永不挡战斗钮触摸。
	const float WeaponBarWidth = 380.f;
	const float WeaponBarHeight = 26.f;
	const float SwitchWeaponTopFromBottom = B + E + Atk + G + Btn + G + Btn;
	const float WeaponBarBottomFromBottom = SwitchWeaponTopFromBottom + 10.f;
	PlaceOnCanvas(WeaponDurabilityBar.Get(), FAnchors(1.f, 1.f, 1.f, 1.f), FVector2D(1.f, 1.f),
		FVector2D(-R, -WeaponBarBottomFromBottom),
		FVector2D(WeaponBarWidth, WeaponBarHeight), FLDUILayoutSpec::ZInfo);
	// 标签叠条：同右缘、宽少 8 左内缩（同摩托标签口径）
	PlaceOnCanvas(WeaponDurabilityText.Get(), FAnchors(1.f, 1.f, 1.f, 1.f), FVector2D(1.f, 1.f),
		FVector2D(-R, -WeaponBarBottomFromBottom),
		FVector2D(WeaponBarWidth - 8.f, WeaponBarHeight), FLDUILayoutSpec::ZInfo + 1);
	PlaceOnCanvas(BtnInteract.Get(), FAnchors(1.f, 1.f, 1.f, 1.f), FVector2D(1.f, 1.f),
		FVector2D(-(R + SecX), -(B + E)), FVector2D(Sec, Sec), FLDUILayoutSpec::ZCombat);
	PlaceOnCanvas(BtnFlashlight.Get(), FAnchors(1.f, 1.f, 1.f, 1.f), FVector2D(1.f, 1.f),
		FVector2D(-(R + SecX), -(B + E + Sec + G)), FVector2D(Sec, Sec), FLDUILayoutSpec::ZCombat);
	// 投掷两钮：次级钮列手电上方两格（燃烧瓶紧挨手电、手雷
	// 再上一格），与交互/手电同列同尺寸、常驻不进收纳盒，
	// 无需缩小次级钮或改间距。标准档（2772×1280）：列
	// x2096~2228（底中物品栏右缘约 x1878，横向不压），
	// 燃烧瓶 y776~908、手雷 y616~748（繁荣度角标下缘约
	// y540、任务追踪下缘约 y492，纵向不压）；左邻驾驶钮列
	// x1936~2068 同行并排、互不重叠（骑乘时投掷钮仍常驻，
	// 与攻击等战斗钮同口径）。紧凑档（2276 宽）同公式：
	// 列 x1692~1808（物品栏右缘约 x1543 不压）、燃烧瓶
	// y840~956、手雷 y704~820（角标下缘约 y464 不压）。
	PlaceOnCanvas(BtnThrowMolotov.Get(), FAnchors(1.f, 1.f, 1.f, 1.f), FVector2D(1.f, 1.f),
		FVector2D(-(R + SecX), -(B + E + (Sec + G) * 2.f)), FVector2D(Sec, Sec), FLDUILayoutSpec::ZCombat);
	PlaceOnCanvas(BtnThrowPipeBomb.Get(), FAnchors(1.f, 1.f, 1.f, 1.f), FVector2D(1.f, 1.f),
		FVector2D(-(R + SecX), -(B + E + (Sec + G) * 3.f)), FVector2D(Sec, Sec), FLDUILayoutSpec::ZCombat);
	// 照明弹钮：次级钮列手雷上方一格（蹲伏/攀爬各上移
	// 一格），与交互/手电/投掷同列同尺寸、常驻不进收纳
	// 盒。标准档（2772x1280）：列 x2096~2228（物品栏右缘
	// 约 x1878 不压），照明弹 y456~588（任务追踪
	// x2196~2716/y344~492 与钮左上角有约 32x36 重叠，
	// 追踪 HitTestInvisible 纯展示、钮 ZCombat 在其上，
	// 触摸不被吃，同原蹲伏钮可接受遮挡口径）。紧凑档同
	// 公式：列 x1692~1808、照明弹 y568~684（追踪下缘约
	// y416 不压）。
	PlaceOnCanvas(BtnLaunchFlare.Get(), FAnchors(1.f, 1.f, 1.f, 1.f), FVector2D(1.f, 1.f),
		FVector2D(-(R + SecX), -(B + E + (Sec + G) * 4.f)), FVector2D(Sec, Sec), FLDUILayoutSpec::ZCombat);
	// 蹲伏钮：次级钮列照明弹上方一格（照明弹插入后上移
	// 一格），同列同尺寸、常驻不进收纳盒。标准档：蹲伏
	// y296~428（任务追踪与钮右下角有约 32x84 重叠，同
	// 照明弹钮可接受遮挡口径；小地图 x2416 以右不重叠）。
	// 紧凑档同公式：蹲伏 y432~548（追踪下缘约 y416 不压）。
	// 左邻驾驶钮列顶钮加油 y616~748 与蹲伏不同行段并排
	// 不重叠，骑乘时蹲伏钮仍常驻（与投掷钮同口径，骑乘
	// 中点按切换的姿态在下车后生效与否待真机验，见
	// Docs/StealthSystem.md）。
	PlaceOnCanvas(BtnCrouch.Get(), FAnchors(1.f, 1.f, 1.f, 1.f), FVector2D(1.f, 1.f),
		FVector2D(-(R + SecX), -(B + E + (Sec + G) * 5.f)), FVector2D(Sec, Sec), FLDUILayoutSpec::ZCombat);
	// 攀爬钮：次级钮列蹲伏上方一格（照明弹插入后上移
	// 一格），同列同尺寸、常驻不进收纳盒。标准档：攀爬
	// y136~268（任务追踪 y344 起不压、小地图 x2416 以右
	// 不重叠，整列最高钮仍在屏内）。紧凑档同公式：攀爬
	// y296~412（追踪下缘约 y416 不压）。骑乘时攀爬钮仍
	// 常驻置灰（骑乘中点按忽略，同蹲伏钮口径）。
	PlaceOnCanvas(BtnClimb.Get(), FAnchors(1.f, 1.f, 1.f, 1.f), FVector2D(1.f, 1.f),
		FVector2D(-(R + SecX), -(B + E + (Sec + G) * 6.f)), FVector2D(Sec, Sec), FLDUILayoutSpec::ZCombat);
	// 骑乘驾驶四钮：次级钮列左侧一列（油门最下、刹车其上、
	// 下车再上、加油最上），仅骑乘显示；与战斗钮同属常驻
	// 主界面、不进收纳盒，左缘不压底中物品栏（见
	// LDUILayout.h 估算；四钮纵高约 4 个次级钮，横屏放得下）。
	const float DriveX = SecX + Sec + G;
	PlaceOnCanvas(BtnThrottle.Get(), FAnchors(1.f, 1.f, 1.f, 1.f), FVector2D(1.f, 1.f),
		FVector2D(-(R + DriveX), -(B + E)), FVector2D(Sec, Sec), FLDUILayoutSpec::ZCombat);
	PlaceOnCanvas(BtnBrake.Get(), FAnchors(1.f, 1.f, 1.f, 1.f), FVector2D(1.f, 1.f),
		FVector2D(-(R + DriveX), -(B + E + Sec + G)), FVector2D(Sec, Sec), FLDUILayoutSpec::ZCombat);
	PlaceOnCanvas(BtnDismount.Get(), FAnchors(1.f, 1.f, 1.f, 1.f), FVector2D(1.f, 1.f),
		FVector2D(-(R + DriveX), -(B + E + (Sec + G) * 2.f)), FVector2D(Sec, Sec), FLDUILayoutSpec::ZCombat);
	PlaceOnCanvas(BtnRefuel.Get(), FAnchors(1.f, 1.f, 1.f, 1.f), FVector2D(1.f, 1.f),
		FVector2D(-(R + DriveX), -(B + E + (Sec + G) * 3.f)), FVector2D(Sec, Sec), FLDUILayoutSpec::ZCombat);
	// 维修钮与油门钮同槽：步行近受损车时显、骑乘时油门显，
	// 两者互斥永不同屏（SyncDrivingButtons/轮询对账维护），
	// 不新增占屏列、不进收纳盒。
	PlaceOnCanvas(BtnRepair.Get(), FAnchors(1.f, 1.f, 1.f, 1.f), FVector2D(1.f, 1.f),
		FVector2D(-(R + DriveX), -(B + E)), FVector2D(Sec, Sec), FLDUILayoutSpec::ZCombat);
	// 油量/耐久小条：驾驶钮列正上方两条（耐久在下、油量在
	// 上），右缘对齐钮列右缘向左展开 300 宽、条高 26。
	// 标准档钮列顶缘距底约 664，两条距底约 680~740、左缘
	// x 约 1768：不压右下战斗钮（在钮列上方）、不压底中
	// 物品栏（顶缘距底约 172，纵向远离）、不压右上任务
	// 追踪（其下缘距底约 788 且 x 在 2296 以右）；紧凑档
	// 同公式左缘 x 约 1372、距底约 592~652，同样避开。
	// HitTestInvisible 纯展示，不吃触摸不挡视角滑动。
	const float MotoBarWidth = 300.f;
	const float MotoBarHeight = 26.f;
	const float MotoBarGap = 8.f;
	const float DriveColumnTopFromBottom = B + E + (Sec + G) * 3.f + Sec;
	const float HealthBarBottomFromBottom =
		DriveColumnTopFromBottom + 16.f;
	const float FuelBarBottomFromBottom =
		HealthBarBottomFromBottom + MotoBarHeight + MotoBarGap;
	PlaceOnCanvas(MotorcycleHealthBar.Get(), FAnchors(1.f, 1.f, 1.f, 1.f), FVector2D(1.f, 1.f),
		FVector2D(-(R + DriveX), -HealthBarBottomFromBottom),
		FVector2D(MotoBarWidth, MotoBarHeight), FLDUILayoutSpec::ZCombat);
	PlaceOnCanvas(MotorcycleFuelBar.Get(), FAnchors(1.f, 1.f, 1.f, 1.f), FVector2D(1.f, 1.f),
		FVector2D(-(R + DriveX), -FuelBarBottomFromBottom),
		FVector2D(MotoBarWidth, MotoBarHeight), FLDUILayoutSpec::ZCombat);
	// 标签叠条：同右缘、宽少 8 左内缩，文字不贴条左缘
	PlaceOnCanvas(MotorcycleHealthText.Get(), FAnchors(1.f, 1.f, 1.f, 1.f), FVector2D(1.f, 1.f),
		FVector2D(-(R + DriveX), -HealthBarBottomFromBottom),
		FVector2D(MotoBarWidth - 8.f, MotoBarHeight), FLDUILayoutSpec::ZCombat);
	PlaceOnCanvas(MotorcycleFuelText.Get(), FAnchors(1.f, 1.f, 1.f, 1.f), FVector2D(1.f, 1.f),
		FVector2D(-(R + DriveX), -FuelBarBottomFromBottom),
		FVector2D(MotoBarWidth - 8.f, MotoBarHeight), FLDUILayoutSpec::ZCombat);
}

void ULDTouchHUDWidget::NativeTick(const FGeometry& MyGeometry, float InDeltaTime)
{
	Super::NativeTick(MyGeometry, InDeltaTime);

	// 骑乘驾驶：每帧读油门/刹车按住状态 + 摇杆横轴转向喂
	// SetDriveInput（车侧平滑/钳制；松开即 0，防残留油门）。
	// 骑乘时摇杆不再喂角色 TouchMove（角色移动已禁用，横轴
	// 专作转向，避免两路输入打架）；未骑乘保持原摇杆逻辑。
	if (ALDMotorcycle* Motorcycle = MountedMotorcycle.Get())
	{
		// 流程层（主菜单/暂停/死亡）打开时强制零输入：UIOnly
		// 期间松开事件进不了驾驶钮，防恢复游戏后油门卡死。
		const bool bFlowOpen = IsGameFlowOpen();
		const float Throttle = (!bFlowOpen && BtnThrottle && BtnThrottle->IsHeld()) ? 1.f : 0.f;
		const float Brake = (!bFlowOpen && BtnBrake && BtnBrake->IsHeld()) ? 1.f : 0.f;
		const float Steer = (!bFlowOpen && bJoystickActive) ? JoystickVector.X : 0.f;
		Motorcycle->SetDriveInput(Throttle, Steer, Brake);
	}
	else if (bJoystickActive)
	{
		// AddMovementInput 必须逐帧喂：摇杆激活期转发，
		// 其余时间零成本返回。
		if (ALDPlayerCharacter* P = Player.Get())
		{
			P->TouchMove(JoystickVector.Y, JoystickVector.X);
		}
	}

	PollAccumulator += InDeltaTime;
	if (PollAccumulator >= 0.1f)
	{
		PollAccumulator = 0.f;

		// 宽高比变化（旋转/分屏/不同机型）才重排布局，脏检查。
		const FVector2D Viewport = UWidgetLayoutLibrary::GetViewportSize(this);
		if (Viewport.Y > 0.f)
		{
			const float Aspect = Viewport.X / Viewport.Y;
			if (FMath::Abs(Aspect - CachedAspect) > 0.02f)
			{
				CachedAspect = Aspect;
				ApplyLayout(LDUILayout::SpecForAspect(Aspect));
			}
		}
		PollDirtyState(false);
	}
}

void ULDTouchHUDWidget::PollDirtyState(bool bForce)
{
	// 图鉴播报挂起兜底对账：流程层内部关闭（主菜单继续/
	// 暂停恢复/死亡重生）不广播关闭委托，借既有 10Hz 脏
	// 轮询在此收尾 End；面板/收纳盒开关已事件驱动即时
	// 对账，此处状态没变零开销（只读 bool 组合），无新增
	// Tick。挂起解除后组件排 0.8 秒合并播报，不在恢复
	// 同帧弹 Toast。
	SyncCodexAnnouncementSuspension();
	// 引导挂起跟随流程层（主菜单/暂停/死亡打开即隐藏提示条）；
	// SetSuspended 内脏比较，状态没变零开销，不新增 Tick。
	if (TutorialHint)
	{
		TutorialHint->SetSuspended(IsGameFlowOpen());
	}
	if (Toast)
	{
		// Toast 同口径挂起（懒创建后才存在；SetSuspended 内
		// 脏比较，状态没变零开销）。
		Toast->SetSuspended(IsGameFlowOpen());
	}
	if (BossHealthBar)
	{
		// Boss 血条同口径挂起（主菜单/暂停/死亡不露）。
		BossHealthBar->SetSuspended(IsGameFlowOpen());
	}
	if (Compass)
	{
		// 指南针同口径挂起（主菜单/暂停/死亡不露）。
		Compass->SetSuspended(IsGameFlowOpen());
	}
	if (ScopeOverlay)
	{
		// 瞄准镜同口径挂起：流程层打开立即收镜恢复 FOV
		// （SetSuspended 内脏比较，状态没变零开销）。
		ScopeOverlay->SetSuspended(IsGameFlowOpen());
	}
	ALDPlayerCharacter* P = Player.Get();
	if (P && P->Survival)
	{
		ULDSurvivalComponent* S = P->Survival;
		// SetValue 内部脏比较：数值没变不重绘（生存组件 0.25s tick，
		// 这里 10Hz 轮询只是读 float 比较，UI 预算 ~0.5ms 内）。
		if (HealthBar)  HealthBar->SetValue(S->Health, S->MaxHealth, bForce);
		if (FoodBar)    FoodBar->SetValue(S->Food, S->MaxFood, bForce);
		if (WaterBar)   WaterBar->SetValue(S->Water, S->MaxWater, bForce);
		if (StaminaBar) StaminaBar->SetValue(S->Stamina, S->MaxStamina, bForce);
		if (TemperatureBar) TemperatureBar->SetValue(S->BodyTemperature, S->MaxBodyTemperature, bForce);
	}
	if (P && Minimap)
	{
		Minimap->SetPlayerPose(P->GetActorLocation(),
			P->GetControlRotation().Yaw);
	}
	if (DayText)
	{
		if (ALDDayNightCycle* DN = DayNight.Get())
		{
			const int32 MinuteOfDay = FMath::FloorToInt(DN->TimeOfDay * 60.f);
			const int32 Key = DN->DayCount * 1440 + MinuteOfDay;
			if (bForce || Key != CachedDayMinute)
			{
				CachedDayMinute = Key;
				static const FNumberFormattingOptions MinuteFormat =
					FNumberFormattingOptions().SetMinimumIntegralDigits(2);
				// 四季短标拼天数行尾（如「第 3 天 09:30 · 秋
				// 3/7」），不新增常驻行；短标只随 DayCount 变，
				// 随本行分钟脏比较刷新足够（换绑时 BindSeason-
				// Component 失效 CachedDayMinute 强制重绘）。
				// 未绑四季组件时与接线前文案逐字一致。
				if (ULDSeasonComponent* Season = BoundSeason.Get())
				{
					DayText->SetText(FText::Format(
						NSLOCTEXT("LastDawnUI", "DayTimeSeason",
							"第 {0} 天 {1}:{2} · {3}"),
						FText::AsNumber(DN->DayCount),
						FText::AsNumber(MinuteOfDay / 60),
						FText::AsNumber(MinuteOfDay % 60, &MinuteFormat),
						Season->GetSeasonShortText()));
				}
				else
				{
					DayText->SetText(FText::Format(
						NSLOCTEXT("LastDawnUI", "DayTime", "第 {0} 天 {1}:{2}"),
						FText::AsNumber(DN->DayCount),
						FText::AsNumber(MinuteOfDay / 60),
						FText::AsNumber(MinuteOfDay % 60, &MinuteFormat)));
				}
			}
		}
	}
	// 摩托对账（既有 10Hz 脏轮询内，不新增 Tick/定时器）：
	// 骑乘关系与车侧真值对齐（死亡下车/车销毁/漏广播后
	// 驾驶钮+油量条不残留），步行近受损车显隐维修钮；
	// 骑乘期顺带刷油量/耐久条（条内脏比较，显示整数没变
	// 不重绘；未骑乘只遍历已绑摩托个位数判近车）。
	UpdateMotorcycleProximityUI();
	if (MountedMotorcycle.IsValid())
	{
		RefreshMotorcycleBars(bForce);
	}
	// 投掷钮对账（既有 10Hz 脏轮询内，不新增 Tick/定时器）：
	// 计数以背包事件为主、此处兜底，冷却到期无事件靠这里
	// 解除置灰/冷却罩；计数与冷却态没变时内部脏比较零重绘。
	RefreshThrowableButtons(bForce);
	// 照明弹钮对账（同投掷钮口径：计数以背包事件为主，
	// 冷却/在场上限到期无事件靠这里解除置灰/冷却罩）。
	RefreshFlareButton(bForce);
	// 锈铃罐钮对账（同照明弹钮口径）。
	RefreshNoiseDecoyButton(bForce);
	// 蹲伏钮对账（既有 10Hz 脏轮询内，不新增 Tick/定时器）：
	// 状态变化以潜行组件委托为主、此处兜底漏绑/换 Pawn，
	// 状态没变内部脏比较零重绘。
	RefreshCrouchButton(bForce);
	// 攀爬钮对账（既有 10Hz 脏轮询内，不新增 Tick/定时器）：
	// 候选/攀爬状态以主角委托为主、此处兜底，状态没变
	// 内部脏比较零重绘。
	RefreshClimbButton(bForce);
	// 雨天湿身小字对账（既有 10Hz 脏轮询内，不新增
	// Tick/定时器）：读组件 GetStatusHintText，空文本隐藏、
	// 文案没变内部脏比较零重绘。湿身状态 1Hz 结算，10Hz
	// 轮询只是读一遍已算好的文案。
	RefreshWetnessHintInternal(bForce);
	// 酸雨小字对账（同湿身口径，既有 10Hz 脏轮询内）
	RefreshAcidRainHintInternal(bForce);
	// 寒潮小字对账（同酸雨口径，既有 10Hz 脏轮询内）
	RefreshColdSnapHintInternal(bForce);
	// 切枪钮对账（同上）：当前武器变化以战斗组件
	// OnWeaponEquipped 为主、此处兜底非当前槽卸下等
	// 不广播的把数变化，状态没变内部脏比较零重绘。
	RefreshSwitchWeaponButton(bForce);
}

void ULDTouchHUDWidget::BindToPlayer(ALDPlayerCharacter* InPlayer)
{
	// 换玩家时储物箱/交易面板绑的是旧玩家背包/旧箱子/旧游商：
	// 先关面板合盖/解绑，防旧会话串到新 Pawn（同玩家重复
	// BindToPlayer 不关）。
	if (Player.Get() != InPlayer && bStorageChestOpen)
	{
		SetStorageChestOpen(false);
	}
	if (Player.Get() != InPlayer && bDogSaddlebagOpen)
	{
		SetDogSaddlebagOpen(false); // 鞍袋面板绑旧玩家/旧犬，先关防串话
	}
	if (Player.Get() != InPlayer && bTradeOpen)
	{
		SetTradeOpen(false);
	}
	if (Player.Get() != InPlayer && bFastTravelOpen)
	{
		SetFastTravelOpen(false); // 旅行面板绑旧玩家/旧路牌，先关防串话
	}
	if (Player.Get() != InPlayer)
	{
		// 真战斗守卫记时清零：旧 Pawn 的受击/出手不串到新 Pawn
		LastPlayerAttackTimeForTravelGuard = -1000.0;
		LastPlayerDamagedTimeForTravelGuard = -1000.0;
		LastTravelGuardCheckTime = -1000.0;
	}
	Player = InPlayer;
	if (QuestTracker)
	{
		// 任务追踪绑主角 Quest 组件（事件驱动，绑定即刷一次，
		// 默认档打开就能看到当前任务目标）。
		QuestTracker->BindToQuestComponent(InPlayer ? InPlayer->Quest : nullptr);
	}
	if (CraftBuildPanel)
	{
		CraftBuildPanel->BindToPlayer(InPlayer);
	}
	if (BackpackPanel)
	{
		BackpackPanel->BindToPlayer(InPlayer);
	}
	if (QuestLogPanel)
	{
		QuestLogPanel->BindToPlayer(InPlayer);
	}
	if (WorldMapPanel)
	{
		WorldMapPanel->BindToPlayer(InPlayer);
	}
	if (RadioLogPanel)
	{
		RadioLogPanel->BindToPlayer(InPlayer);
	}
	if (AchievementListPanel)
	{
		AchievementListPanel->BindToPlayer(InPlayer);
	}
	if (CampProsperityPanel)
	{
		CampProsperityPanel->BindToPlayer(InPlayer);
	}
	if (StorageChestPanel)
	{
		StorageChestPanel->BindToPlayer(InPlayer);
	}
	if (DogSaddlebagPanel)
	{
		DogSaddlebagPanel->BindToPlayer(InPlayer);
	}
	if (TradePanel)
	{
		TradePanel->BindToPlayer(InPlayer);
	}
	if (CodexPanel)
	{
		CodexPanel->BindToPlayer(InPlayer);
	}
	if (SkillPanel)
	{
		SkillPanel->BindToPlayer(InPlayer);
	}
	if (WeatherForecastPanel)
	{
		WeatherForecastPanel->BindToPlayer(InPlayer);
	}
	if (FastTravelPanel)
	{
		FastTravelPanel->BindToPlayer(InPlayer);
	}
	if (TutorialHint)
	{
		// 新手引导判定（首次开/已完成读档隐藏/新游戏重跑）在
		// 引导控件内，HUD 只转发玩家。
		TutorialHint->BindToPlayer(InPlayer);
	}
	// 钓鱼钓点再扫一次：补 NativeConstruct 后流式加载进来的
	// 钓点（已绑去重跳过；再往后生成的靠补绑定时器周期补绑，
	// Refresh 内顺带确保定时器已启动）。
	RefreshFishingSpotBindings();
	// 绊索同口径再扫一次（建造动态 Spawn 的自建绊索靠集成方
	// 显式 Refresh 立即补绑，流式预置绊索靠补绑定时器兜底）。
	RefreshTripwireAlarmBindings();
	RefreshWatchtowerBindings();
	RefreshSnareTrapBindings();
	BindDeathCacheEvents();
	// 攀爬物同口径再扫一次（流式预置攀爬物靠补绑定时器）。
	RefreshClimbableBindings();
	// 辐射区/摩托同口径再扫一次，并按新玩家骑乘状态对齐
	// 驾驶钮（换玩家时旧骑乘关系不串到新 Pawn）。
	RefreshRadiationZoneBindings();
	RefreshMotorcycleBindings();
	// 发电机同口径再扫一次（显示台与玩家无关，换玩家不换
	// 台；再扫只补流式新台并对齐条真值）。
	RefreshGeneratorBindings();
	// 稻草人同口径再扫一次（与玩家无关，换玩家不换汇总；
	// 再扫只补流式新座并对齐小字真值）。
	RefreshScarecrowBindings();
	// 路牌/血月同口径再扫一次（构造后流式生成的实例补绑，
	// 再往后生成的靠补绑定时器周期补绑）。
	RefreshFastTravelSignBindings();
	RefreshBloodMoonBinding();
	RefreshNightRaidReportBinding();
	RefreshDistressBindingInternal(); // 求救同口径再扫（换 Pawn 补接奖励/围困怪回调）
	SyncDrivingButtons();
	// 死亡界面接线：绑当前玩家生存组件 OnDeath（与 GameMode 的延迟
	// 重生绑同一委托；本 HUD 显示死亡界面即暂停，冻结其重生计时器）。
	// 换绑先解旧，防旧 Pawn 死亡误开界面；重复绑同一组件不重复加。
	ULDSurvivalComponent* NewSurvival = InPlayer ? InPlayer->Survival : nullptr;
	if (BoundDeathSurvival.Get() != NewSurvival)
	{
		if (ULDSurvivalComponent* Old = BoundDeathSurvival.Get())
		{
			Old->OnDeath.RemoveDynamic(this, &ULDTouchHUDWidget::HandlePlayerDeath);
		}
		if (NewSurvival)
		{
			NewSurvival->OnDeath.AddUniqueDynamic(this, &ULDTouchHUDWidget::HandlePlayerDeath);
		}
		BoundDeathSurvival = NewSurvival;
	}
	// 快速旅行真战斗守卫受击记时：绑玩家受击组件 OnDamaged
	//（换绑先解旧；普攻直扣抓不到，靠守卫锁定判定覆盖，见
	// HandleFastTravelGuard 注释）。
	ULDDamageReceiverComponent* NewReceiver = InPlayer
		? (InPlayer->DamageReceiver
			? InPlayer->DamageReceiver
			: InPlayer->FindComponentByClass<ULDDamageReceiverComponent>())
		: nullptr;
	if (BoundDamageReceiverForTravelGuard.Get() != NewReceiver)
	{
		if (ULDDamageReceiverComponent* Old =
			BoundDamageReceiverForTravelGuard.Get())
		{
			Old->OnDamaged.RemoveDynamic(
				this, &ULDTouchHUDWidget::HandlePlayerDamagedForTravelGuard);
		}
		if (NewReceiver)
		{
			NewReceiver->OnDamaged.AddUniqueDynamic(
				this, &ULDTouchHUDWidget::HandlePlayerDamagedForTravelGuard);
		}
		BoundDamageReceiverForTravelGuard = NewReceiver;
	}
	// 快捷栏接线：绑主角背包组件（事件驱动回刷物品栏数据/选中框）。
	// BindToPlayer 早于构造时 Hotbar 还不存在，委托先绑上、
	// NativeConstruct 补刷；换玩家先解旧委托防旧 Pawn 事件误刷。
	BindInventoryComponent(InPlayer
		? (InPlayer->InventoryComp
			? InPlayer->InventoryComp
			: InPlayer->FindComponentByClass<ULDInventoryComponent>())
		: nullptr);
	// 感染条接线：绑主角感染组件（事件驱动刷新，绑定即刷一次
	// 显隐/阶段色；主角未挂组件时整条保持隐藏）。
	BindInfectionComponent(InPlayer
		? (InPlayer->Infection
			? InPlayer->Infection
			: InPlayer->FindComponentByClass<ULDInfectionComponent>())
		: nullptr);
	// 成就 Toast 接线：绑主角成就组件解锁委托（事件驱动，解锁
	// 那一刻才走既有 Toast 通道；主角未挂组件时不绑、不弹）。
	BindAchievementComponent(InPlayer
		? (InPlayer->Achievement
			? InPlayer->Achievement
			: InPlayer->FindComponentByClass<ULDAchievementComponent>())
		: nullptr);
	// 餐食增益接线：绑主角增益组件（吃下弹 Toast、增益条事件
	// 驱动刷新、绑定即刷一次显隐；主角未挂组件时整条保持隐藏）。
	BindMealBuffComponent(InPlayer
		? (InPlayer->MealBuff
			? InPlayer->MealBuff
			: InPlayer->FindComponentByClass<ULDMealBuffComponent>())
		: nullptr);
	// 伤势接线：绑主角伤势组件（状态变化 Toast + 小字事件
	// 驱动刷新，绑定即刷一次；未挂组件时整条保持隐藏）。
	BindWoundComponent(InPlayer
		? (InPlayer->Wound
			? InPlayer->Wound
			: InPlayer->FindComponentByClass<ULDWoundComponent>())
		: nullptr);
	// 雨天湿身接线：绑主角湿身组件（消息 Toast + 小字借
	// PollDirtyState 轮询刷新，绑定即刷一次；未挂组件时
	// 整条保持隐藏）。
	BindWetnessComponent(InPlayer
		? (InPlayer->Wetness
			? InPlayer->Wetness
			: InPlayer->FindComponentByClass<ULDWetnessComponent>())
		: nullptr);
	// 夜间光源吸引接线：绑主角光源组件（首次暴露消息
	// Toast，组件侧冷却节流；未挂组件时无提示、玩法倍率
	// 侧 AI 查不到组件按 1.0，与未接线前一致）。
	BindLightAttractionComponent(InPlayer
		? (InPlayer->LightAttraction
			? InPlayer->LightAttraction
			: InPlayer->FindComponentByClass<ULDLightAttractionComponent>())
		: nullptr);
	// 酸雨接线：绑主角酸雨组件（消息 Toast + 小字借
	// PollDirtyState 轮询刷新，绑定即刷一次；未挂组件时
	// 整条保持隐藏）。
	BindAcidRainComponent(InPlayer
		? (InPlayer->AcidRain
			? InPlayer->AcidRain
			: InPlayer->FindComponentByClass<ULDAcidRainComponent>())
		: nullptr);
	// 寒潮接线：绑主角寒潮组件（消息 Toast + 小字借
	// PollDirtyState 轮询刷新，绑定即刷一次；未挂组件时
	// 整条保持隐藏）。
	BindColdSnapComponent(InPlayer
		? (InPlayer->ColdSnap
			? InPlayer->ColdSnap
			: InPlayer->FindComponentByClass<ULDColdSnapComponent>())
		: nullptr);
	// 四季接线：绑主角四季组件（换季/预告 Toast + 换季电台
	// 日志；季节短标拼天数行随 PollDirtyState 刷新，绑定即
	// 失效天数缓存重绘；未挂组件时天数行保持原样）。
	BindSeasonComponent(InPlayer
		? (InPlayer->Season
			? InPlayer->Season
			: InPlayer->FindComponentByClass<ULDSeasonComponent>())
		: nullptr);
	// 涂层接线：绑主角涂层组件（事件驱动刷小字，绑定即刷
	// 一次；未挂组件时整条保持隐藏）。
	BindAmmoCoatingComponent(InPlayer
		? (InPlayer->AmmoCoating
			? InPlayer->AmmoCoating
			: InPlayer->FindComponentByClass<ULDAmmoCoatingComponent>())
		: nullptr);
	// 预报接线：绑主角预报组件（头条小字+边界 Toast+黎明
	// 电台日志，绑定即刷头条；未挂组件时整条保持隐藏）。
	BindWeatherForecastComponent(InPlayer
		? (InPlayer->WeatherForecast
			? InPlayer->WeatherForecast
			: InPlayer->FindComponentByClass<ULDWeatherForecastComponent>())
		: nullptr);
	// 风场小字接线：绑主角风场组件（无委托，绑定即刷
	// 一次并启动 5 秒定时器跟随风场节拍；GetWindField
	// 为空时 FindComponentByClass 兜蓝图后挂的组件；
	// 主角未挂组件时整条保持隐藏、定时器不启动）。
	BindWindFieldComponent(InPlayer
		? (InPlayer->GetWindField()
			? InPlayer->GetWindField()
			: InPlayer->FindComponentByClass<ULDWindFieldComponent>())
		: nullptr);
	// 地图探索接线：里程碑 Toast/电台日志 + 小地图标记过滤
	//（未挂组件时小地图回旧行为不滤标记）。
	BindMapExplorationComponent(InPlayer
		? (InPlayer->MapExploration
			? InPlayer->MapExploration
			: InPlayer->FindComponentByClass<ULDMapExplorationComponent>())
		: nullptr);
	// 繁荣度角标接线：绑主角繁荣度组件等级变化委托（事件
	// 驱动刷新角标，绑定即刷一次；主角未挂组件时整条隐藏）。
	BindCampProsperityComponent(InPlayer
		? (InPlayer->CampProsperity
			? InPlayer->CampProsperity
			: InPlayer->FindComponentByClass<ULDCampProsperityComponent>())
		: nullptr);
	// 夜袭奖励接线：绑主角任务组件（黎明结算弹 Toast 报
	// 实际发放与繁荣度倍率）。
	BindQuestRewardComponent(InPlayer
		? (InPlayer->Quest
			? InPlayer->Quest
			: InPlayer->FindComponentByClass<ULDQuestComponent>())
		: nullptr);
	// 图鉴解锁 Toast 接线：绑主角图鉴组件解锁委托（事件驱动，
	// 解锁那一刻才走既有 Toast 通道；主角未挂组件时不绑、不弹）。
	BindCodexComponent(InPlayer
		? (InPlayer->Codex
			? InPlayer->Codex
			: InPlayer->FindComponentByClass<ULDCodexComponent>())
		: nullptr);
	// 蹲伏钮接线：绑主角潜行组件状态委托（绑定即刷钮面，
	// 覆盖换 Pawn 时新玩家已在蹲伏/站立的真值）。
	BindStealthComponent(InPlayer
		? (InPlayer->Stealth
			? InPlayer->Stealth
			: InPlayer->FindComponentByClass<ULDStealthComponent>())
		: nullptr);
	// 攀爬钮接线：绑主角攀爬状态委托（绑定即刷钮面）
	BindClimbPlayer(InPlayer);
	// 切枪钮接线：绑主角战斗组件当前武器委托（绑定即刷
	// 钮面，覆盖换 Pawn 时新玩家已手持武器的真值）。
	BindCombatComponent(InPlayer
		? (InPlayer->Combat
			? InPlayer->Combat
			: InPlayer->FindComponentByClass<ULDCombatComponent>())
		: nullptr);
	// 修理成功 Toast 接线：绑主角改装组件 OnWeaponRepaired
	// （事件驱动，修理成功那一刻走既有 Toast 通道；失败
	// 原因在改装面板状态行、不弹；未挂组件时不绑、不弹）。
	BindWeaponModComponent(InPlayer
		? (InPlayer->WeaponMods
			? InPlayer->WeaponMods
			: InPlayer->FindComponentByClass<ULDWeaponModComponent>())
		: nullptr);
	if (ScopeOverlay)
	{
		// 瞄准镜层已懒创建时跟随换玩家（内部解旧绑新并按
		// 当前开镜状态复查）；未创建时等首次开镜再建再绑。
		ScopeOverlay->BindToPlayer(InPlayer);
		ScopeOverlay->SetAiming(bAiming && !MountedMotorcycle.IsValid());
		SyncCrosshairVisibility();
	}
	PollDirtyState(true);
}

void ULDTouchHUDWidget::RefreshQuestTracker()
{
	if (QuestTracker)
	{
		QuestTracker->Refresh();
	}
}

void ULDTouchHUDWidget::EnsureToast()
{
	if (Toast) return;
	// 懒创建、复用同一实例：首次 ShowToast/钓鱼反馈才建，
	// 不钓鱼的会话零成本（仿设置面板懒创建口径）。
	Toast = CreateHUDChild<ULDToastWidget>(this);
	if (!Toast) return;
	if (HUDCanvas && !Toast->Slot)
	{
		HUDCanvas->AddChildToCanvas(Toast.Get());
	}
	// 懒创建发生在 ApplyLayout 之后，立即按当前规格落位；
	// 流程层正打开时先挂起，不在主菜单/暂停上露提示条。
	PlaceToast(LDUILayout::SpecForAspect(
		CachedAspect > 0.f ? CachedAspect : LDUILayout::DesignAspect));
	Toast->SetSuspended(IsGameFlowOpen());
}

void ULDTouchHUDWidget::PlaceToast(const FLDUILayoutSpec& Spec)
{
	// 上方中部、引导条正下方：下缘约 SafeTop+44+12+84+12+76
	// =256（标准档），远离底中物品栏与右下战斗常驻区；引导条
	// Collapsed 时位置不变，提示不跳动。
	PlaceOnCanvas(Toast.Get(), FAnchors(0.5f, 0.f, 0.5f, 0.f),
		FVector2D(0.5f, 0.f),
		FVector2D(0.f, SafeAreaInsets.Top + ULDCompassWidget::CompassHeight
			+ ULDCompassWidget::GapBelowCompass + Spec.DayTextSize.Y + 30.f /*预报小字槽*/
			+ ULDTutorialHintWidget::GapBelowDayText
			+ ULDTutorialHintWidget::HintHeight
			+ ULDToastWidget::GapBelowTutorialHint),
		FVector2D(ULDToastWidget::ToastWidth, ULDToastWidget::ToastHeight),
		FLDUILayoutSpec::ZInfo + 3);
}


void ULDTouchHUDWidget::EnsureBossHealthBar()
{
	if (BossHealthBar) return;
	// 懒创建、复用同一实例：首次扫描到活 Boss 才建，
	// 无 Boss 会话零成本（仿 Toast）。
	BossHealthBar = CreateHUDChild<ULDBossHealthWidget>(this);
	if (!BossHealthBar) return;
	if (HUDCanvas && !BossHealthBar->Slot)
	{
		HUDCanvas->AddChildToCanvas(BossHealthBar.Get());
	}
	PlaceBossHealthBar(LDUILayout::SpecForAspect(
		CachedAspect > 0.f ? CachedAspect : LDUILayout::DesignAspect));
	BossHealthBar->SetSuspended(IsGameFlowOpen());
}

void ULDTouchHUDWidget::PlaceBossHealthBar(const FLDUILayoutSpec& Spec)
{
	// Toast 正下方固定槽（上缘约 268、下缘约 372 标准档），
	// 引导/Toast 显隐不跳动；不碰左上生存簇、右上小地图/
	// 任务追踪、底中物品栏、右下战斗常驻。HitTestInvisible。
	PlaceOnCanvas(BossHealthBar.Get(), FAnchors(0.5f, 0.f, 0.5f, 0.f),
		FVector2D(0.5f, 0.f),
		FVector2D(0.f, SafeAreaInsets.Top + ULDCompassWidget::CompassHeight
			+ ULDCompassWidget::GapBelowCompass + Spec.DayTextSize.Y + 30.f /*预报小字槽*/
			+ ULDTutorialHintWidget::GapBelowDayText
			+ ULDTutorialHintWidget::HintHeight
			+ ULDToastWidget::GapBelowTutorialHint
			+ ULDToastWidget::ToastHeight
			+ ULDBossHealthWidget::GapBelowToast),
		FVector2D(ULDBossHealthWidget::BossBarWidth,
			ULDBossHealthWidget::BossBarHeight),
		FLDUILayoutSpec::ZInfo + 2);
}

void ULDTouchHUDWidget::RefreshBossHealthBinding()
{
	UWorld* World = GetWorld();
	if (!World || !World->IsGameWorld()) return;
	// 扫活 Boss（同屏至多一只口径，取第一只血量>0 的）。
	ALDBossCharacter* Found = nullptr;
	for (TActorIterator<ALDBossCharacter> It(World); It; ++It)
	{
		if (*It && (*It)->GetBossHealth() > 0.f) { Found = *It; break; }
	}
	if (!Found)
	{
		// 无活 Boss：死亡控件已自隐藏解绑；脱战/流式卸载时
		// 这里兜底隐藏，接战状态复位防下一只误判。
		bBossBarEngaged = false;
		if (BossHealthBar) BossHealthBar->HideBossBar();
		EnsureStreamingRebindTimer();
		return;
	}
	// 距离滞回：<=60m 接战显示、>80m 脱战隐藏、中间保持；
	// 玩家未绑时按接战处理（构造早期不漏显）。
	bool bEngaged = bBossBarEngaged;
	if (Player.IsValid())
	{
		const float Dist = FVector::Dist(
			Player->GetActorLocation(), Found->GetActorLocation());
		if (Dist <= 6000.f) bEngaged = true;
		else if (Dist > 8000.f) bEngaged = false;
	}
	else
	{
		bEngaged = true;
	}
	// 图鉴首领条目：扫描到活 Boss 时顺带绑 OnBossDefeated
	// （AddUnique 防重复；池复用同一只 Boss 跨夜再战不重复绑，
	// 解锁幂等）。绑定时机靠本扫描（构造/BindToPlayer/补绑
	// 时器 2~4 秒一扫），Boss 刷出后数秒内即绑上、远早于被
	// 击败；极端情况下刷出即被秒杀且未扫到会漏解锁，属已知
	// 缺口（感染者死亡处对 Boss 跳过图鉴防误解锁普通条目）。
	Found->OnBossDefeated.AddUniqueDynamic(this,
		&ULDTouchHUDWidget::HandleBossDefeatedForCodex);
	EnsureBossHealthBar();
	if (BossHealthBar)
	{
		if (BossHealthBar->GetBoundBoss() != Found)
		{
			// 新 Boss/池复用：绑定即显示，脱战态随即再隐藏
			// （保留绑定与缓存，重新接战 ShowBossBar 恢复）。
			BossHealthBar->BindToBoss(Found);
			if (!bEngaged) BossHealthBar->HideBossBar();
		}
		else if (bEngaged && !bBossBarEngaged)
		{
			BossHealthBar->ShowBossBar();
		}
		else if (!bEngaged && bBossBarEngaged)
		{
			BossHealthBar->HideBossBar();
		}
	}
	bBossBarEngaged = bEngaged;
	EnsureStreamingRebindTimer();
}

void ULDTouchHUDWidget::ShowToast(const FText& Message,
	float DurationSeconds, bool bUrgent)
{
	EnsureToast();
	if (Toast)
	{
		Toast->ShowToast(Message, DurationSeconds,
			bUrgent ? ELDToastStyle::Urgent : ELDToastStyle::Normal);
	}
}

void ULDTouchHUDWidget::RefreshFishingSpotBindings()
{
	UWorld* World = GetWorld();
	if (!World) return;
	// 先清理失效条目（钓点流式卸载后弱引用失效），防数组
	// 只增不减（与绊索 Refresh 同口径）；已绑钓点去重跳过。
	BoundFishingSpots.RemoveAll(
		[](const TWeakObjectPtr<ALDFishingSpot>& WeakSpot)
		{
			return !WeakSpot.IsValid();
		});
	for (TActorIterator<ALDFishingSpot> It(World); It; ++It)
	{
		ALDFishingSpot* Spot = *It;
		if (!Spot) continue;
		bool bAlreadyBound = false;
		for (const TWeakObjectPtr<ALDFishingSpot>& WeakSpot : BoundFishingSpots)
		{
			if (WeakSpot.Get() == Spot) { bAlreadyBound = true; break; }
		}
		if (bAlreadyBound) continue;
		Spot->OnFishingPrompt.AddUniqueDynamic(
			this, &ULDTouchHUDWidget::HandleFishingPrompt);
		Spot->OnFishingBite.AddUniqueDynamic(
			this, &ULDTouchHUDWidget::HandleFishingBite);
		Spot->OnFishingCaught.AddUniqueDynamic(
			this, &ULDTouchHUDWidget::HandleFishingCaught);
		BoundFishingSpots.Add(Spot);
	}
	// 流式加载后生成的钓点靠补绑定时器周期补绑（首次调用
	// 启动、已在跑不重复启动；定时器回调内调用本函数同理）。
	EnsureStreamingRebindTimer();
}

void ULDTouchHUDWidget::UnbindFishingSpots()
{
	for (const TWeakObjectPtr<ALDFishingSpot>& WeakSpot : BoundFishingSpots)
	{
		if (ALDFishingSpot* Spot = WeakSpot.Get())
		{
			Spot->OnFishingPrompt.RemoveDynamic(
				this, &ULDTouchHUDWidget::HandleFishingPrompt);
			Spot->OnFishingBite.RemoveDynamic(
				this, &ULDTouchHUDWidget::HandleFishingBite);
			Spot->OnFishingCaught.RemoveDynamic(
				this, &ULDTouchHUDWidget::HandleFishingCaught);
		}
	}
	BoundFishingSpots.Reset();
	PendingUrgentSpot.Reset();
	SuppressPromptSpot.Reset();
}

void ULDTouchHUDWidget::HandleFishingBite(ALDFishingSpot* Spot,
	AActor* /*Fisher*/)
{
	// 只登记紧急标记：文案由紧随其后的 OnFishingPrompt 广播
	// （「咬钩了！快按交互收竿」），不在这里另编一份。
	PendingUrgentSpot = Spot;
	PendingUrgentTime = GetWorld() ? GetWorld()->GetTimeSeconds() : -1.0;
}

void ULDTouchHUDWidget::HandleFishingCaught(ALDFishingSpot* Spot,
	AActor* /*Fisher*/, FLDFishingCatchResult Result)
{
	// 渔获文案带真实物品名×数量：物品名查物品表 DisplayName
	// （优先玩家背包的外部表、缺行回退内置表，与制作面板同
	// 口径），查不到才退回 ItemId 本身，不编造名称。
	FText ItemName = FText::FromName(Result.ItemId);
	const UDataTable* Table = nullptr;
	if (ALDPlayerCharacter* P = Player.Get())
	{
		if (ULDInventoryComponent* Inventory = P->InventoryComp
			? P->InventoryComp
			: P->FindComponentByClass<ULDInventoryComponent>())
		{
			Table = Inventory->ItemTable;
		}
	}
	if (const FLDItemDef* Def = LDItems::FindDef(Result.ItemId, Table))
	{
		if (!Def->DisplayName.IsEmpty())
		{
			ItemName = Def->DisplayName;
		}
	}
	const FText Prefix =
		Result.Tier == ELDFishingCatchTier::BigFish
			? NSLOCTEXT("LastDawnUI", "FishingCaughtBig", "大鱼上钩！")
			: Result.Tier == ELDFishingCatchTier::Junk
				? NSLOCTEXT("LastDawnUI", "FishingCaughtJunk", "捞上来了")
				: NSLOCTEXT("LastDawnUI", "FishingCaughtSmall", "钓到了");
	ShowToast(FText::Format(
		NSLOCTEXT("LastDawnUI", "FishingCaughtFormat", "{0} {1} ×{2}"),
		Prefix, ItemName, FText::AsNumber(Result.Count)),
		FishingCaughtToastSeconds, /*bUrgent=*/false);
	// 紧随其后的同钓点 Prompt 只有档位+数量、无物品名，
	// 抑制一次防它覆盖掉这条带物品名的渔获提示。
	SuppressPromptSpot = Spot;
	SuppressPromptTime = GetWorld() ? GetWorld()->GetTimeSeconds() : -1.0;
}

void ULDTouchHUDWidget::HandleFishingPrompt(ALDFishingSpot* Spot,
	FText Prompt)
{
	const double Now = GetWorld() ? GetWorld()->GetTimeSeconds() : -1.0;
	if (SuppressPromptSpot.Get() == Spot && Now >= 0.0
		&& Now - SuppressPromptTime < FishingPromptPairWindowSeconds)
	{
		SuppressPromptSpot.Reset();
		return; // 渔获已带物品名显示，这条 Prompt 不重复覆盖
	}
	const bool bUrgent = PendingUrgentSpot.Get() == Spot && Now >= 0.0
		&& Now - PendingUrgentTime < FishingPromptPairWindowSeconds;
	if (bUrgent)
	{
		PendingUrgentSpot.Reset();
	}
	ShowToast(Prompt,
		bUrgent ? FishingBiteToastSeconds : FishingPromptToastSeconds,
		bUrgent);
}

void ULDTouchHUDWidget::BindInfectionComponent(ULDInfectionComponent* InInfection)
{
	if (BoundInfection.Get() != InInfection)
	{
		UnbindInfectionComponent();
		if (InInfection)
		{
			InInfection->OnInfectionChanged.AddUniqueDynamic(
				this, &ULDTouchHUDWidget::HandleInfectionChanged);
			InInfection->OnStageChanged.AddUniqueDynamic(
				this, &ULDTouchHUDWidget::HandleInfectionStageChanged);
		}
		BoundInfection = InInfection;
	}
	// 绑定即刷一次：覆盖先读档（ImportState 广播时 HUD 还没绑）
	// 后绑 HUD 的顺序，感染条显隐/阶段色立即与真值对齐。
	RefreshInfectionBarInternal(true);
}

void ULDTouchHUDWidget::UnbindInfectionComponent()
{
	if (ULDInfectionComponent* Infection = BoundInfection.Get())
	{
		Infection->OnInfectionChanged.RemoveDynamic(
			this, &ULDTouchHUDWidget::HandleInfectionChanged);
		Infection->OnStageChanged.RemoveDynamic(
			this, &ULDTouchHUDWidget::HandleInfectionStageChanged);
	}
	BoundInfection.Reset();
}

void ULDTouchHUDWidget::RefreshInfectionBar()
{
	RefreshInfectionBarInternal(true);
}

void ULDTouchHUDWidget::RefreshInfectionBarInternal(bool bForce)
{
	if (!InfectionBar)
	{
		return; // 构造前绑定：NativeConstruct 补绑时再刷
	}
	ULDInfectionComponent* Infection = BoundInfection.Get();
	const float Value = Infection ? Infection->GetInfectionValue() : 0.f;
	// 感染为 0（或无组件）整条隐藏保主界面清爽；槽位在布局里
	// 固定保留，显隐不引起其余生存条跳动。
	const bool bShow = Infection && Value > InfectionShowThreshold;
	if (bForce || bShow != bInfectionBarShown)
	{
		bInfectionBarShown = bShow;
		InfectionBar->SetVisibility(bShow
			? ESlateVisibility::HitTestInvisible
			: ESlateVisibility::Collapsed);
		if (InfectionStageText)
		{
			InfectionStageText->SetVisibility(bShow
				? ESlateVisibility::HitTestInvisible
				: ESlateVisibility::Collapsed);
		}
		if (!bShow)
		{
			// 隐藏时清标签脏缓存，下次显示强制重写文案/颜色。
			CachedInfectionStage = -1;
			CachedInfectionDisplayValue = -1;
		}
	}
	if (!bShow)
	{
		return;
	}

	const ELDInfectionStage Stage = Infection->GetStage();
	// 阶段色覆盖在先、SetValue 在后：覆盖期间生存条低值判色
	// 不生效（感染低值不该染警示橙）；同色覆盖内有脏比较。
	InfectionBar->SetFillColorOverride(InfectionStageColor(Stage));
	InfectionBar->SetValue(Value, Infection->MaxInfection, bForce);

	// 阶段标签：阶段或显示整数变化才改文本（事件本身已节流，
	// 这里再挡一层无谓 SetText）。文案「感染 · 轻度感染 32」，
	// 阶段名走组件 GetStageDisplayName 不另编映射。
	const int32 DisplayValue = FMath::CeilToInt(FMath::Max(Value, 0.f));
	const int32 StageOrdinal = static_cast<int32>(Stage);
	if (InfectionStageText
		&& (bForce || StageOrdinal != CachedInfectionStage
			|| DisplayValue != CachedInfectionDisplayValue))
	{
		CachedInfectionStage = StageOrdinal;
		CachedInfectionDisplayValue = DisplayValue;
		InfectionStageText->SetText(FText::Format(
			NSLOCTEXT("LastDawnUI", "InfectionLabel", "感染 · {0} {1}"),
			Infection->GetStageDisplayName(),
			FText::AsNumber(DisplayValue)));
		// 中/重度标签转锈橙警示字，无症状/轻度保持纸黄
		// （不闪烁、不弹窗，静默口径）。
		const bool bWarn = Stage == ELDInfectionStage::Moderate
			|| Stage == ELDInfectionStage::Severe;
		InfectionStageText->SetColorAndOpacity(FSlateColor(
			bWarn ? LDUIColors::LowWarning : LDUIColors::PaperText));
	}
}

void ULDTouchHUDWidget::HandleInfectionChanged(float /*InfectionValue*/,
	ELDInfectionStage /*Stage*/)
{
	// 读组件当前真值刷新（参数是广播快照，MaxInfection 等
	// 配置变化不在参数里；条内脏比较兜底重复事件）。
	RefreshInfectionBarInternal(false);
}

void ULDTouchHUDWidget::HandleInfectionStageChanged(
	ELDInfectionStage /*OldStage*/, ELDInfectionStage /*NewStage*/)
{
	// 阶段跨越强制刷：换填充色 + 标签文案/警示色。静默口径
	// 不弹 Toast、不播音，变色本身即提示。
	RefreshInfectionBarInternal(true);
}


void ULDTouchHUDWidget::RefreshRadiationBar()
{
	RefreshRadiationZoneBindings();
	RefreshRadiationBarInternal(true);
}

int32 ULDTouchHUDWidget::RefreshRadiationZoneBindings()
{
	UWorld* World = GetWorld();
	if (!World) return 0;
	BoundRadiationZones.RemoveAll(
		[](const TWeakObjectPtr<ALDRadiationZone>& WeakZone)
		{
			return !WeakZone.IsValid();
		});
	int32 NewlyBound = 0;
	for (TActorIterator<ALDRadiationZone> It(World); It; ++It)
	{
		ALDRadiationZone* Zone = *It;
		if (!Zone) continue;
		bool bAlreadyBound = false;
		for (const TWeakObjectPtr<ALDRadiationZone>& WeakZone : BoundRadiationZones)
		{
			if (WeakZone.Get() == Zone) { bAlreadyBound = true; break; }
		}
		if (!bAlreadyBound)
		{
			// 进区提示绑全部区（任一区进区都要提示）。
			Zone->OnPlayerEnteredZone.AddUniqueDynamic(
				this, &ULDTouchHUDWidget::HandleRadiationZoneEntered);
			BoundRadiationZones.Add(Zone);
			++NewlyBound;
		}
		// 值/阶段委托只绑一个区：多区同步广播同一全局值，
		// 全绑会重复刷新（脏比较能挡但白跑）；当前值区被
		// 流式卸载后，此处改绑扫到的另一区并强制刷新。
		if (!BoundRadiationValueZone.IsValid())
		{
			Zone->OnRadiationChanged.AddUniqueDynamic(
				this, &ULDTouchHUDWidget::HandleRadiationChanged);
			Zone->OnRadiationStageChanged.AddUniqueDynamic(
				this, &ULDTouchHUDWidget::HandleRadiationStageChanged);
			BoundRadiationValueZone = Zone;
			RefreshRadiationBarInternal(true);
		}
	}
	EnsureStreamingRebindTimer();
	return NewlyBound;
}

void ULDTouchHUDWidget::UnbindRadiationZones()
{
	if (ALDRadiationZone* Zone = BoundRadiationValueZone.Get())
	{
		Zone->OnRadiationChanged.RemoveDynamic(
			this, &ULDTouchHUDWidget::HandleRadiationChanged);
		Zone->OnRadiationStageChanged.RemoveDynamic(
			this, &ULDTouchHUDWidget::HandleRadiationStageChanged);
	}
	BoundRadiationValueZone.Reset();
	for (const TWeakObjectPtr<ALDRadiationZone>& WeakZone : BoundRadiationZones)
	{
		if (ALDRadiationZone* Zone = WeakZone.Get())
		{
			Zone->OnPlayerEnteredZone.RemoveDynamic(
				this, &ULDTouchHUDWidget::HandleRadiationZoneEntered);
		}
	}
	BoundRadiationZones.Reset();
}

void ULDTouchHUDWidget::RefreshRadiationBarInternal(bool bForce)
{
	if (!RadiationBar)
	{
		return; // 构造前绑定：NativeConstruct 补绑时再刷
	}
	ALDRadiationZone* Zone = BoundRadiationValueZone.Get();
	const float Value = Zone ? Zone->GetRadiationValue() : 0.f;
	// 辐射近 0（或无区在册）整条隐藏保主界面清爽；槽位在
	// 布局里固定保留，显隐不引起其余元素跳动。尾段阈值
	// 口径见 RadiationShowThreshold 注释（同感染条）。
	const bool bShow = Zone && Value > RadiationShowThreshold;
	if (bForce || bShow != bRadiationBarShown)
	{
		bRadiationBarShown = bShow;
		RadiationBar->SetVisibility(bShow
			? ESlateVisibility::HitTestInvisible
			: ESlateVisibility::Collapsed);
		if (RadiationStageText)
		{
			RadiationStageText->SetVisibility(bShow
				? ESlateVisibility::HitTestInvisible
				: ESlateVisibility::Collapsed);
		}
		if (!bShow)
		{
			CachedRadiationStage = -1;
			CachedRadiationDisplayValue = -1;
		}
	}
	if (!bShow)
	{
		return;
	}
	const ELDRadiationStage Stage = Zone->GetStage();
	// 阶段色覆盖在先、SetValue 在后（同感染条：覆盖期间
	// 低值判色不生效，辐射低值不该染警示橙）。
	RadiationBar->SetFillColorOverride(RadiationStageColor(Stage));
	RadiationBar->SetValue(Value, Zone->MaxRadiation, bForce);
	const int32 DisplayValue = FMath::CeilToInt(FMath::Max(Value, 0.f));
	const int32 StageOrdinal = static_cast<int32>(Stage);
	if (RadiationStageText
		&& (bForce || StageOrdinal != CachedRadiationStage
			|| DisplayValue != CachedRadiationDisplayValue))
	{
		CachedRadiationStage = StageOrdinal;
		CachedRadiationDisplayValue = DisplayValue;
		RadiationStageText->SetText(FText::Format(
			NSLOCTEXT("LastDawnUI", "RadiationLabel", "辐射 · {0} {1}"),
			Zone->GetStageDisplayName(),
			FText::AsNumber(DisplayValue)));
		const bool bWarn = Stage == ELDRadiationStage::Moderate
			|| Stage == ELDRadiationStage::Severe;
		RadiationStageText->SetColorAndOpacity(FSlateColor(
			bWarn ? LDUIColors::LowWarning : LDUIColors::PaperText));
	}
}

void ULDTouchHUDWidget::HandleRadiationChanged(float /*RadiationValue*/,
	ELDRadiationStage /*Stage*/)
{
	RefreshRadiationBarInternal(false);
}

void ULDTouchHUDWidget::HandleRadiationStageChanged(
	ELDRadiationStage /*OldStage*/, ELDRadiationStage /*NewStage*/)
{
	RefreshRadiationBarInternal(true);
}

void ULDTouchHUDWidget::HandleRadiationZoneEntered(
	AActor* /*ZoneActor*/, int32 /*IntensityLevel*/)
{
	// 委托由区在玩家进区时广播（第一参为区 Actor、第二参为
	// 强度等级），广播本身即玩家进区事件，无需再判玩家。
	UWorld* World = GetWorld();
	const double Now = World ? World->GetTimeSeconds() : 0.0;
	if (LastRadiationToastTime >= 0.0
		&& Now - LastRadiationToastTime < RadiationToastCooldownSeconds)
	{
		return; // 边界进出节流，不刷屏
	}
	LastRadiationToastTime = Now;
	ShowToast(FText::FromString(TEXT("你进入了辐射污染区——辐射值正在累积，尽快离开或做好防护")),
		3.5f, /*bUrgent=*/true);
	RefreshRadiationBarInternal(true);
}

int32 ULDTouchHUDWidget::RefreshMotorcycleBindings()
{
	UWorld* World = GetWorld();
	if (!World) return 0;
	BoundMotorcycles.RemoveAll(
		[](const TWeakObjectPtr<ALDMotorcycle>& WeakMotorcycle)
		{
			return !WeakMotorcycle.IsValid();
		});
	int32 NewlyBound = 0;
	for (TActorIterator<ALDMotorcycle> It(World); It; ++It)
	{
		ALDMotorcycle* Motorcycle = *It;
		if (!Motorcycle) continue;
		bool bAlreadyBound = false;
		for (const TWeakObjectPtr<ALDMotorcycle>& WeakMotorcycle : BoundMotorcycles)
		{
			if (WeakMotorcycle.Get() == Motorcycle) { bAlreadyBound = true; break; }
		}
		if (!bAlreadyBound)
		{
			Motorcycle->OnMountedChanged.AddUniqueDynamic(
				this, &ULDTouchHUDWidget::HandleMotorcycleMountedChanged);
			Motorcycle->OnMotorcycleMessage.AddUniqueDynamic(
				this, &ULDTouchHUDWidget::HandleMotorcycleMessage);
			Motorcycle->OnFuelChanged.AddUniqueDynamic(
				this, &ULDTouchHUDWidget::HandleMotorcycleFuelChanged);
			Motorcycle->OnHealthChanged.AddUniqueDynamic(
				this, &ULDTouchHUDWidget::HandleMotorcycleHealthChanged);
			BoundMotorcycles.Add(Motorcycle);
			++NewlyBound;
		}
		// HUD 构造/换玩家时玩家已在车上：同步骑乘状态，
		// 不等下一次上车委托才显驾驶钮。
		if (Player.IsValid() && Motorcycle->GetRider() == Player.Get()
			&& MountedMotorcycle.Get() != Motorcycle)
		{
			MountedMotorcycle = Motorcycle;
			SyncDrivingButtons();
		}
	}
	EnsureStreamingRebindTimer();
	return NewlyBound;
}

void ULDTouchHUDWidget::UnbindMotorcycles()
{
	for (const TWeakObjectPtr<ALDMotorcycle>& WeakMotorcycle : BoundMotorcycles)
	{
		if (ALDMotorcycle* Motorcycle = WeakMotorcycle.Get())
		{
			Motorcycle->OnMountedChanged.RemoveDynamic(
				this, &ULDTouchHUDWidget::HandleMotorcycleMountedChanged);
			Motorcycle->OnMotorcycleMessage.RemoveDynamic(
				this, &ULDTouchHUDWidget::HandleMotorcycleMessage);
			Motorcycle->OnFuelChanged.RemoveDynamic(
				this, &ULDTouchHUDWidget::HandleMotorcycleFuelChanged);
			Motorcycle->OnHealthChanged.RemoveDynamic(
				this, &ULDTouchHUDWidget::HandleMotorcycleHealthChanged);
		}
	}
	BoundMotorcycles.Reset();
}

void ULDTouchHUDWidget::RefreshGeneratorBindings()
{
	RefreshGeneratorBindingsInternal();
}

void ULDTouchHUDWidget::RefreshGeneratorBars()
{
	RefreshGeneratorBarsInternal(true);
}

int32 ULDTouchHUDWidget::RefreshGeneratorBindingsInternal()
{
	UWorld* World = GetWorld();
	if (!World) return 0;
	BoundGenerators.RemoveAll(
		[](const TWeakObjectPtr<ALDGenerator>& WeakGenerator)
		{
			return !WeakGenerator.IsValid();
		});
	int32 NewlyBound = 0;
	bool bDisplayedNewlyBound = false;
	for (TActorIterator<ALDGenerator> It(World); It; ++It)
	{
		ALDGenerator* Generator = *It;
		if (!Generator) continue;
		bool bAlreadyBound = false;
		for (const TWeakObjectPtr<ALDGenerator>& WeakGenerator : BoundGenerators)
		{
			if (WeakGenerator.Get() == Generator) { bAlreadyBound = true; break; }
		}
		if (!bAlreadyBound)
		{
			Generator->OnFuelChanged.AddUniqueDynamic(
				this, &ULDTouchHUDWidget::HandleGeneratorFuelChanged);
			Generator->OnPowerChanged.AddUniqueDynamic(
				this, &ULDTouchHUDWidget::HandleGeneratorPowerChanged);
			Generator->OnNoisePulse.AddUniqueDynamic(
				this, &ULDTouchHUDWidget::HandleGeneratorNoisePulse);
			Generator->OnSupplyChanged.AddUniqueDynamic(
				this, &ULDTouchHUDWidget::HandleGeneratorSupplyChanged);
			BoundGenerators.Add(Generator);
			++NewlyBound;
		}
	}
	// 显示台选择（定版口径见类注释发电机段）：营地预置台
	// 优先（流式后生成也改显它）；无预置台时已选台仍活着
	// 就保持不变（稳定不跳台），已选台失效/从未选过才取
	// 首台发现的（BoundGenerators 顺序即发现顺序）。
	ALDGenerator* CampGenerator = nullptr;
	ALDGenerator* FirstGenerator = nullptr;
	for (const TWeakObjectPtr<ALDGenerator>& WeakGenerator : BoundGenerators)
	{
		ALDGenerator* Generator = WeakGenerator.Get();
		if (!Generator) continue;
		if (!FirstGenerator) FirstGenerator = Generator;
		if (Generator->GeneratorId == CampGeneratorId)
		{
			CampGenerator = Generator;
			break;
		}
	}
	ALDGenerator* Desired = CampGenerator ? CampGenerator
		: (DisplayedGenerator.IsValid() ? DisplayedGenerator.Get()
										 : FirstGenerator);
	const bool bSelectionChanged = DisplayedGenerator.Get() != Desired;
	if (bSelectionChanged)
	{
		DisplayedGenerator = Desired;
	}
	// 显示台是本轮新绑的（构造/BindToPlayer 首扫、流式补
	// 绑到预置台）也要刷真值：它的历史事件已错过，不能等
	// 下一次油量/开关机事件才显。靠新绑计数粗判即可——
	// 本轮有新台且显示台在册时强制刷一次，脏比较在
	// Refresh 内，重复刷零重绘。
	bDisplayedNewlyBound = NewlyBound > 0 && Desired != nullptr;
	if (bSelectionChanged || bDisplayedNewlyBound)
	{
		RefreshGeneratorBarsInternal(true);
	}
	EnsureStreamingRebindTimer();
	return NewlyBound;
}

void ULDTouchHUDWidget::UnbindGenerators()
{
	for (const TWeakObjectPtr<ALDGenerator>& WeakGenerator : BoundGenerators)
	{
		if (ALDGenerator* Generator = WeakGenerator.Get())
		{
			Generator->OnFuelChanged.RemoveDynamic(
				this, &ULDTouchHUDWidget::HandleGeneratorFuelChanged);
			Generator->OnPowerChanged.RemoveDynamic(
				this, &ULDTouchHUDWidget::HandleGeneratorPowerChanged);
			Generator->OnNoisePulse.RemoveDynamic(
				this, &ULDTouchHUDWidget::HandleGeneratorNoisePulse);
			Generator->OnSupplyChanged.RemoveDynamic(
				this, &ULDTouchHUDWidget::HandleGeneratorSupplyChanged);
		}
	}
	BoundGenerators.Reset();
	DisplayedGenerator.Reset();
}

void ULDTouchHUDWidget::BindWindFieldComponent(
	ULDWindFieldComponent* InWindField)
{
	if (BoundWindField.Get() != InWindField)
	{
		UnbindWindFieldComponent();
		BoundWindField = InWindField;
	}
	// 绑定即刷一次：覆盖先有风场状态后绑 HUD 的顺序，
	// 小字立即与摘要真值对齐（未挂组件此处即隐藏）。
	RefreshWindFieldTextInternal(true);
	// 5 秒定时器跟随风场节拍：绑了组件才跑（首拍 2.5
	// 秒对齐组件首扫台数，之后 5 秒一拍只读摘要脏比较，
	// 无扫描）；已在跑不重复启动，解绑/销毁清表。世界
	// 暂停时随之冻结，与风场组件同口径不偷跑。
	if (InWindField)
	{
		if (UWorld* World = GetWorld())
		{
			FTimerManager& Timers = World->GetTimerManager();
			if (!Timers.IsTimerActive(WindFieldRefreshTimer))
			{
				Timers.SetTimer(WindFieldRefreshTimer, this,
					&ULDTouchHUDWidget::HandleWindFieldRefreshTimer,
					WindFieldRefreshIntervalSeconds, /*bLoop=*/true,
					WindFieldFirstRefreshDelaySeconds);
			}
		}
	}
}

void ULDTouchHUDWidget::UnbindWindFieldComponent()
{
	// 组件无委托可解，只清弱引用并停表，回到零轮询
	// （换绑时 Bind 重新启动；显隐由随后的 Refresh 对齐）。
	BoundWindField.Reset();
	if (UWorld* World = GetWorld())
	{
		World->GetTimerManager().ClearTimer(WindFieldRefreshTimer);
	}
}

void ULDTouchHUDWidget::RefreshWindFieldText()
{
	RefreshWindFieldTextInternal(true);
}

void ULDTouchHUDWidget::RefreshWindFieldTextInternal(bool bForce)
{
	ULDWindFieldComponent* WindField = BoundWindField.Get();
	if (!WindField)
	{
		// 未挂组件（蓝图主角没挂）/组件已销毁：整条隐藏
		// 不崩，并停掉刷新表回到零轮询（Bind 换绑新组件
		// 时会重新启动）。构造前绑定时 WindFieldText 尚
		// 不存在，只停表不碰控件。
		if (UWorld* World = GetWorld())
		{
			World->GetTimerManager().ClearTimer(WindFieldRefreshTimer);
		}
		if (WindFieldText && (bForce || bWindFieldTextShown))
		{
			WindFieldText->SetVisibility(ESlateVisibility::Collapsed);
		}
		bWindFieldTextShown = false;
		CachedWindFieldText.Reset();
		return;
	}
	if (!WindFieldText)
	{
		return; // 构造前绑定：NativeConstruct 补绑时再刷
	}
	// 文案直用组件摘要（季节因子/寒潮/风机台数），HUD
	// 不另算倍率；脏比较，文案没变不重复 SetText。
	const FString Text = WindField->GetWindFieldSummary().ToString();
	if (bForce || !bWindFieldTextShown || Text != CachedWindFieldText)
	{
		WindFieldText->SetText(FText::FromString(Text));
		WindFieldText->SetVisibility(ESlateVisibility::HitTestInvisible);
		bWindFieldTextShown = true;
		CachedWindFieldText = Text;
	}
}

void ULDTouchHUDWidget::HandleWindFieldRefreshTimer()
{
	// 跟随风场 5 秒节拍对齐摘要（换季/寒潮起止/风机
	// 增减最迟一拍跟上）：文案脏比较兜底，没变不重绘；
	// 组件被解绑时表已清，不会走到。
	RefreshWindFieldTextInternal(false);
}

void ULDTouchHUDWidget::RefreshScarecrowBindings()
{
	RefreshScarecrowBindingsInternal();
}

int32 ULDTouchHUDWidget::RefreshScarecrowBindingsInternal()
{
	UWorld* World = GetWorld();
	if (!World) return 0;
	const int32 Before = BoundScarecrows.Num();
	BoundScarecrows.RemoveAll(
		[](const TWeakObjectPtr<ALDScarecrow>& WeakScarecrow)
		{
			return !WeakScarecrow.IsValid();
		});
	int32 NewlyBound = 0;
	for (TActorIterator<ALDScarecrow> It(World); It; ++It)
	{
		ALDScarecrow* Scarecrow = *It;
		if (!Scarecrow) continue;
		bool bAlreadyBound = false;
		for (const TWeakObjectPtr<ALDScarecrow>& WeakScarecrow : BoundScarecrows)
		{
			if (WeakScarecrow.Get() == Scarecrow) { bAlreadyBound = true; break; }
		}
		if (!bAlreadyBound)
		{
			Scarecrow->OnAttractedCountChanged.AddUniqueDynamic(
				this, &ULDTouchHUDWidget::HandleScarecrowAttractedChanged);
			Scarecrow->OnBrokenChanged.AddUniqueDynamic(
				this, &ULDTouchHUDWidget::HandleScarecrowBrokenChanged);
			BoundScarecrows.Add(Scarecrow);
			++NewlyBound;
		}
	}
	// 新绑座的历史状态已错过（构造首扫/流式补绑/自建），
	// 或有座被拆除失效：立即对齐汇总小字，不等下一次引住
	// 数/破损事件；脏比较在 Refresh 内，重复刷零重绘。
	// 无增减时本函数被流式补绑扫描周期调用，顺带低频对账
	// 撕扯数/耐久%（无专用委托，见类注释稻草人段）。
	RefreshScarecrowTextInternal(NewlyBound > 0
		|| BoundScarecrows.Num() != Before);
	EnsureStreamingRebindTimer();
	return NewlyBound;
}

void ULDTouchHUDWidget::UnbindScarecrows()
{
	for (const TWeakObjectPtr<ALDScarecrow>& WeakScarecrow : BoundScarecrows)
	{
		if (ALDScarecrow* Scarecrow = WeakScarecrow.Get())
		{
			Scarecrow->OnAttractedCountChanged.RemoveDynamic(
				this, &ULDTouchHUDWidget::HandleScarecrowAttractedChanged);
			Scarecrow->OnBrokenChanged.RemoveDynamic(
				this, &ULDTouchHUDWidget::HandleScarecrowBrokenChanged);
		}
	}
	BoundScarecrows.Reset();
}

void ULDTouchHUDWidget::RefreshScarecrowText()
{
	RefreshScarecrowTextInternal(true);
}

void ULDTouchHUDWidget::RefreshScarecrowTextInternal(bool bForce)
{
	if (!ScarecrowText)
	{
		return; // 构造前绑定：NativeConstruct 补刷
	}
	// 汇总全部已绑稻草人（失效条目跳过，清理在绑定扫描）：
	// 撕扯/撕烂优先报，生效报座数+引住数+最低耐久，全停用
	// 灰显。最低耐久只统计生效/撕扯座（撕烂座耐久已在线
	// 下、停用座不掉耐久，混进来会误导「快坏了」）。
	int32 Total = 0;
	int32 Functioning = 0;
	int32 Broken = 0;
	int32 Attracted = 0;
	int32 Tearing = 0;
	int32 LowestPercent = 100;
	for (const TWeakObjectPtr<ALDScarecrow>& WeakScarecrow : BoundScarecrows)
	{
		const ALDScarecrow* Scarecrow = WeakScarecrow.Get();
		if (!Scarecrow) continue;
		const FLDScarecrowHUDInfo Info = Scarecrow->GetHUDInfo();
		++Total;
		Attracted += Info.AttractedCount;
		Tearing += Info.TearingCount;
		switch (Info.State)
		{
		case ELDScarecrowHUDState::Functioning:
		case ELDScarecrowHUDState::Tearing:
			++Functioning;
			LowestPercent = FMath::Min(LowestPercent,
				Info.DurabilityPercent);
			break;
		case ELDScarecrowHUDState::Broken:
		case ELDScarecrowHUDState::Destroyed:
			++Broken;
			break;
		default:
			break; // Disabled 只计总数
		}
	}
	if (Total == 0)
	{
		// 无稻草人：整条隐藏保清爽，清脏缓存下次有座强制重写。
		if (bForce || bScarecrowTextShown)
		{
			ScarecrowText->SetVisibility(ESlateVisibility::Collapsed);
		}
		bScarecrowTextShown = false;
		CachedScarecrowText.Reset();
		CachedScarecrowColorState = -1;
		return;
	}
	// 状态色档：0 生效纸黄 / 1 撕扯锈红 / 2 撕烂锈橙 /
	// 3 全停用灰显（文案与色档一起脏比较）。
	FString Text;
	int32 ColorState = 0;
	if (Tearing > 0)
	{
		ColorState = 1;
		Text = FString::Printf(
			TEXT("稻草人 被撕扯中：引住 %d 只 · 撕扯 %d 只 · 最低耐久 %d%%"),
			Attracted, Tearing, LowestPercent);
		if (Broken > 0)
		{
			Text += FString::Printf(TEXT(" · 已撕烂 %d 座"), Broken);
		}
	}
	else if (Broken > 0)
	{
		ColorState = 2;
		Text = FString::Printf(
			TEXT("稻草人 已撕烂 %d 座 · 待修理（纤维 x4 + 布料 x1）"),
			Broken);
		if (Functioning > 0)
		{
			Text += FString::Printf(TEXT(" · 其余 %d 座生效中"),
				Functioning);
		}
	}
	else if (Functioning > 0)
	{
		Text = Attracted > 0
			? FString::Printf(
				TEXT("稻草人 生效中 %d 座 · 引住 %d 只 · 最低耐久 %d%%"),
				Functioning, Attracted, LowestPercent)
			: FString::Printf(
				TEXT("稻草人 生效中 %d 座 · 最低耐久 %d%%"),
				Functioning, LowestPercent);
	}
	else
	{
		ColorState = 3;
		Text = FString::Printf(TEXT("稻草人 已停用 %d 座"), Total);
	}
	if (bForce || !bScarecrowTextShown || Text != CachedScarecrowText
		|| ColorState != CachedScarecrowColorState)
	{
		ScarecrowText->SetText(FText::FromString(Text));
		ScarecrowText->SetColorAndOpacity(FSlateColor(
			ColorState == 1 ? ScarecrowTearingTextColor
			: ColorState == 2 ? ScarecrowBrokenTextColor
			: ColorState == 3 ? ScarecrowDisabledTextColor
			: LDUIColors::PaperText));
		ScarecrowText->SetVisibility(ESlateVisibility::HitTestInvisible);
		bScarecrowTextShown = true;
		CachedScarecrowText = Text;
		CachedScarecrowColorState = ColorState;
	}
}

void ULDTouchHUDWidget::HandleScarecrowAttractedChanged(
	ALDScarecrow* /*Scarecrow*/, int32 /*AttractedCount*/)
{
	// 引住数变化即时刷汇总（委托只在数量变化时广播，
	// 不是逐拍事件；文案脏比较兜底）。
	RefreshScarecrowTextInternal(false);
}

void ULDTouchHUDWidget::HandleScarecrowBrokenChanged(
	ALDScarecrow* Scarecrow, bool bBroken)
{
	RefreshScarecrowTextInternal(false);
	if (!Scarecrow)
	{
		return;
	}
	// 位置名读本体 LocationLabel（关卡预置填，如「营地
	// 西侧外围」；留空用通用文案，本类只拼提示不存状态）。
	const FString Where = Scarecrow->LocationLabel.IsEmpty()
		? FString() : Scarecrow->LocationLabel.ToString();
	if (bBroken)
	{
		ShowToast(FText::FromString(Where.IsEmpty()
			? FString(TEXT("稻草人被撕烂了 · 已失效，去修理（纤维 x4 + 布料 x1）"))
			: FString::Printf(
				TEXT("%s的稻草人被撕烂了 · 已失效，去修理（纤维 x4 + 布料 x1）"),
				*Where)),
			ScarecrowBrokenToastSeconds, /*bUrgent=*/true);
	}
	else
	{
		ShowToast(FText::FromString(Where.IsEmpty()
			? FString(TEXT("稻草人已修好 · 恢复引怪"))
			: FString::Printf(TEXT("%s的稻草人已修好 · 恢复引怪"),
				*Where)),
			ScarecrowRepairedToastSeconds, /*bUrgent=*/false);
	}
}

void ULDTouchHUDWidget::RefreshGeneratorBarsInternal(bool bForce)
{
	if (!GeneratorFuelBar || !GeneratorLoadBar
		|| !GeneratorFuelText || !GeneratorLoadText)
	{
		return; // 构造前绑定：NativeConstruct 补刷
	}
	ALDGenerator* Generator = DisplayedGenerator.Get();
	if (!Generator)
	{
		// 无发电机（未发现/显示台已拆除且无替补）：整组隐藏
		// 保清爽，清脏缓存下次有台强制重写。
		if (bForce || bGeneratorBarsShown)
		{
			GeneratorFuelBar->SetVisibility(ESlateVisibility::Collapsed);
			GeneratorLoadBar->SetVisibility(ESlateVisibility::Collapsed);
			GeneratorFuelText->SetVisibility(ESlateVisibility::Collapsed);
			GeneratorLoadText->SetVisibility(ESlateVisibility::Collapsed);
		}
		bGeneratorBarsShown = false;
		CachedGeneratorFuelDisplay = -1;
		CachedGeneratorFuelMaxDisplay = -1;
		CachedGeneratorLoadDisplay = -1;
		CachedGeneratorCapacityDisplay = -1;
		CachedGeneratorRequestedDisplay = -1;
		CachedGeneratorSupplySource = -1;
		return;
	}
	const bool bRunning = Generator->IsRunning();
	const float Fuel = FMath::Max(Generator->GetFuel(), 0.f);
	const float FuelMax = FMath::Max(Generator->MaxFuelUnits, 1.f);
	// 负载分母 = 总供电（运转容量 + 太阳能并网出力 + 蓄电
	// 池放电，v37/v38）；
	// 总供电为 0（停机且夜间/无太阳能）时回退容量作分母，
	// 显示与无太阳能时逐字一致。负载真值 = 已分配功率（发
	// 电机侧落账，停机只靠太阳能时照样有分配）；需求功率含
	// 被超载断电的设备，有供电时拿来判超载并明说（无供电
	// 时需求随设备注册变化无事件跟随，不显防旧数误导）。
	const float TotalSupply = Generator->GetTotalSupplyWatts();
	const float ExternalSupply = Generator->GetExternalSupplyWatts();
	const float Capacity = TotalSupply > 0.5f
		? TotalSupply : FMath::Max(Generator->CapacityWatts, 1.f);
	const float Allocated = FMath::Clamp(
		Generator->GetAllocatedWatts(), 0.f, Capacity);
	const float Requested = Generator->GetRequestedWatts();
	const bool bEmpty = Fuel <= 0.f;
	const bool bLowFuel = !bEmpty
		&& (Fuel / FuelMax) <= GeneratorLowFuelFraction;
	const bool bOverload = TotalSupply > 0.5f
		&& Requested > TotalSupply + 0.5f;
	// 停机外部供电构成（v38）：太阳能出力与蓄电池放电任一
	// >0 都算电网没全断（不灰显）；构成码供标签区分
	// 「太阳能供电/蓄电池供电/太阳能+蓄电池供电」，无蓄电
	// 池时构成只可能是 0/1、标签与 v37 逐字一致
	const float BatteryDischarge = Generator->GetBatteryDischargeWatts();
	const int32 SupplySource = (ExternalSupply > 0.5f ? 1 : 0)
		+ (BatteryDischarge > 0.5f ? 2 : 0);
	const bool bSolarOnly = !bRunning && SupplySource > 0;
	const int32 FuelDisplay = FMath::FloorToInt(Fuel);
	const int32 FuelMaxDisplay = FMath::FloorToInt(FuelMax);
	const int32 LoadDisplay = FMath::RoundToInt(Allocated);
	const int32 CapacityDisplay = FMath::RoundToInt(Capacity);
	const int32 RequestedDisplay = FMath::RoundToInt(Requested);
	if (!bForce && bGeneratorBarsShown
		&& bRunning == bCachedGeneratorRunning
		&& bLowFuel == bCachedGeneratorLowFuel
		&& bEmpty == bCachedGeneratorEmpty
		&& bOverload == bCachedGeneratorOverload
		&& bSolarOnly == bCachedGeneratorSolarOnly
		&& SupplySource == CachedGeneratorSupplySource
		&& FuelDisplay == CachedGeneratorFuelDisplay
		&& FuelMaxDisplay == CachedGeneratorFuelMaxDisplay
		&& LoadDisplay == CachedGeneratorLoadDisplay
		&& CapacityDisplay == CachedGeneratorCapacityDisplay
		&& (!bOverload
			|| RequestedDisplay == CachedGeneratorRequestedDisplay))
	{
		return; // 显示值没变：条/标签/标色零重绘
	}
	bGeneratorBarsShown = true;
	bCachedGeneratorRunning = bRunning;
	bCachedGeneratorLowFuel = bLowFuel;
	bCachedGeneratorEmpty = bEmpty;
	bCachedGeneratorOverload = bOverload;
	bCachedGeneratorSolarOnly = bSolarOnly;
	CachedGeneratorSupplySource = SupplySource;
	CachedGeneratorFuelDisplay = FuelDisplay;
	CachedGeneratorFuelMaxDisplay = FuelMaxDisplay;
	CachedGeneratorLoadDisplay = LoadDisplay;
	CachedGeneratorCapacityDisplay = CapacityDisplay;
	CachedGeneratorRequestedDisplay = RequestedDisplay;
	// 纯展示不吃触摸：显示态恒 HitTestInvisible（WBP 预绑
	// 控件若为 Visible 也在此收口，永不挡战斗钮/摇杆）。
	GeneratorFuelBar->SetVisibility(ESlateVisibility::HitTestInvisible);
	GeneratorLoadBar->SetVisibility(ESlateVisibility::HitTestInvisible);
	GeneratorFuelText->SetVisibility(ESlateVisibility::HitTestInvisible);
	GeneratorLoadText->SetVisibility(ESlateVisibility::HitTestInvisible);
	GeneratorFuelBar->SetValue(Fuel, FuelMax, bForce);
	GeneratorLoadBar->SetValue(Allocated, Capacity, bForce);
	// 标色优先级：没油干血红 > 低油锈橙 > 停机灰显 > 基准
	// 色（油量条基准橄榄黄由条内低值判色接管，覆盖色只在
	// 没油/停机时压上；低油运转中清覆盖走条内锈橙）。
	if (bEmpty)
	{
		GeneratorFuelBar->SetFillColorOverride(WeaponDurabilityBrokenColor);
		GeneratorFuelText->SetColorAndOpacity(
			FSlateColor(WeaponDurabilityBrokenColor));
	}
	else if (bLowFuel)
	{
		if (bRunning)
		{
			GeneratorFuelBar->ClearFillColorOverride();
		}
		else
		{
			GeneratorFuelBar->SetFillColorOverride(GeneratorStoppedBarColor);
		}
		GeneratorFuelText->SetColorAndOpacity(
			FSlateColor(LDUIColors::LowWarning));
	}
	else if (!bRunning)
	{
		GeneratorFuelBar->SetFillColorOverride(GeneratorStoppedBarColor);
		GeneratorFuelText->SetColorAndOpacity(
			FSlateColor(GeneratorStoppedTextColor));
	}
	else
	{
		GeneratorFuelBar->ClearFillColorOverride();
		GeneratorFuelText->SetColorAndOpacity(
			FSlateColor(LDUIColors::PaperText));
	}
	// 负载标色：超载锈橙 > 停机灰显（太阳能/蓄电池供电中不灰显）>
	// 基准锈铁褐。
	if (bOverload)
	{
		GeneratorLoadBar->SetFillColorOverride(LDUIColors::LowWarning);
		GeneratorLoadText->SetColorAndOpacity(
			FSlateColor(LDUIColors::LowWarning));
	}
	else if (!bRunning && !bSolarOnly)
	{
		GeneratorLoadBar->SetFillColorOverride(GeneratorStoppedBarColor);
		GeneratorLoadText->SetColorAndOpacity(
			FSlateColor(GeneratorStoppedTextColor));
	}
	else
	{
		GeneratorLoadBar->ClearFillColorOverride();
		GeneratorLoadText->SetColorAndOpacity(
			FSlateColor(LDUIColors::PaperText));
	}
	const FText GeneratorName = Generator->GeneratorId == CampGeneratorId
		? FText::FromString(TEXT("营地发电机"))
		: FText::FromString(TEXT("发电机"));
	if (bEmpty)
	{
		GeneratorFuelText->SetText(FText::Format(
			FText::FromString(TEXT("{0} 油量 {1}/{2} · 没油了")),
			GeneratorName, FText::AsNumber(FuelDisplay),
			FText::AsNumber(FuelMaxDisplay)));
	}
	else if (bLowFuel)
	{
		GeneratorFuelText->SetText(FText::Format(
			FText::FromString(TEXT("{0} 油量 {1}/{2} · 油量低")),
			GeneratorName, FText::AsNumber(FuelDisplay),
			FText::AsNumber(FuelMaxDisplay)));
	}
	else
	{
		GeneratorFuelText->SetText(FText::Format(
			FText::FromString(TEXT("{0} 油量 {1}/{2}")),
			GeneratorName, FText::AsNumber(FuelDisplay),
			FText::AsNumber(FuelMaxDisplay)));
	}
	if (bOverload)
	{
		GeneratorLoadText->SetText(FText::Format(
			FText::FromString(TEXT("负载 {0}/{1}W · 超载断电（需求 {2}W）")),
			FText::AsNumber(LoadDisplay), FText::AsNumber(CapacityDisplay),
			FText::AsNumber(RequestedDisplay)));
	}
	else if (bSolarOnly)
	{
		GeneratorLoadText->SetText(FText::Format(
			FText::FromString(SupplySource == 3
				? TEXT("负载 {0}/{1}W · 太阳能+蓄电池供电")
				: SupplySource == 2
				? TEXT("负载 {0}/{1}W · 蓄电池供电")
				: TEXT("负载 {0}/{1}W · 太阳能供电")),
			FText::AsNumber(LoadDisplay), FText::AsNumber(CapacityDisplay)));
	}
	else if (!bRunning)
	{
		GeneratorLoadText->SetText(FText::Format(
			FText::FromString(TEXT("负载 {0}/{1}W · 已停机")),
			FText::AsNumber(LoadDisplay), FText::AsNumber(CapacityDisplay)));
	}
	else
	{
		GeneratorLoadText->SetText(FText::Format(
			FText::FromString(TEXT("负载 {0}/{1}W")),
			FText::AsNumber(LoadDisplay), FText::AsNumber(CapacityDisplay)));
	}
}

void ULDTouchHUDWidget::HandleGeneratorFuelChanged(
	ALDGenerator* Generator, float /*Fuel01*/)
{
	// 只认显示台：其余台耗油/加油不抢显示（显示台口径见
	// 类注释）；读真值刷新，参数只作事件信号。
	if (Generator && Generator == DisplayedGenerator.Get())
	{
		RefreshGeneratorBarsInternal(false);
	}
}

void ULDTouchHUDWidget::HandleGeneratorPowerChanged(
	ALDGenerator* Generator, bool /*bRunning*/)
{
	if (Generator && Generator == DisplayedGenerator.Get())
	{
		// 开关机/油尽停机是状态翻转，强制刷灰显/标色与
		// 负载真值（开机瞬间分配已落账，见 SetRunning）。
		RefreshGeneratorBarsInternal(true);
	}
}

void ULDTouchHUDWidget::HandleGeneratorNoisePulse(
	ALDGenerator* Generator, FVector /*Location*/, float /*Radius*/)
{
	// 负载无专用委托：借运转期噪音脉冲（5 秒一拍）刷负载
	// 真值，设备注册/注销/超载变化最迟约 5 秒跟上；脏
	// 比较保证负载没变时零重绘。停机无脉冲、负载恒 0，
	// 不需要刷新。
	if (Generator && Generator == DisplayedGenerator.Get())
	{
		RefreshGeneratorBarsInternal(false);
	}
}

void ULDTouchHUDWidget::HandleGeneratorSupplyChanged(
	ALDGenerator* Generator, float /*TotalSupplyWatts*/)
{
	// 太阳能并网总供电整数瓦变化（v37）：只认显示台，读真值
	// 刷新负载条分母/超载/太阳能供电标签；停机只靠太阳能时
	// 无噪音脉冲，靠本事件跟上出力曲线，脏比较防零重绘。
	if (Generator && Generator == DisplayedGenerator.Get())
	{
		RefreshGeneratorBarsInternal(false);
	}
}

void ULDTouchHUDWidget::SyncDrivingButtons()
{
	// 骑乘关系失效（下车/死亡下车/换玩家/车销毁）即清驾驶
	// 输入并藏驾驶钮+油量/耐久条；仍在骑乘则显四钮+两条。
	// 战斗按钮常驻不变，驾驶钮不进收纳盒。
	ALDMotorcycle* Motorcycle = MountedMotorcycle.Get();
	const bool bRiding = Motorcycle && Player.IsValid()
		&& Motorcycle->GetRider() == Player.Get();
	if (!bRiding)
	{
		if (Motorcycle)
		{
			Motorcycle->SetDriveInput(0.f, 0.f, 0.f);
		}
		MountedMotorcycle.Reset();
		// 藏条时清标签脏缓存，下次上车强制重写文案/颜色
		CachedMotorcycleFuelDisplay = -1;
		CachedMotorcycleHealthDisplay = -1;
	}
	const ESlateVisibility Visibility = bRiding
		? ESlateVisibility::Visible
		: ESlateVisibility::Collapsed;
	if (BtnThrottle) BtnThrottle->SetVisibility(Visibility);
	if (BtnBrake)    BtnBrake->SetVisibility(Visibility);
	if (BtnDismount) BtnDismount->SetVisibility(Visibility);
	if (BtnRefuel)   BtnRefuel->SetVisibility(Visibility);
	// 油量/耐久条纯展示 HitTestInvisible，不吃触摸不挡视角
	const ESlateVisibility BarVisibility = bRiding
		? ESlateVisibility::HitTestInvisible
		: ESlateVisibility::Collapsed;
	if (MotorcycleFuelBar)    MotorcycleFuelBar->SetVisibility(BarVisibility);
	if (MotorcycleHealthBar)  MotorcycleHealthBar->SetVisibility(BarVisibility);
	if (MotorcycleFuelText)   MotorcycleFuelText->SetVisibility(BarVisibility);
	if (MotorcycleHealthText) MotorcycleHealthText->SetVisibility(BarVisibility);
	if (bRiding)
	{
		// 骑乘与维修互斥：上车当刻藏维修钮（不等轮询对账），
		// 油量/耐久条立即按车真值刷一次，不等 10Hz 轮询
		NearbyRepairableMotorcycle.Reset();
		CachedMotorcycleRepairCost = -1;
		if (BtnRepair) BtnRepair->SetVisibility(ESlateVisibility::Collapsed);
		RefreshMotorcycleBars(true);
	}
}

void ULDTouchHUDWidget::RefreshMotorcycleBars(bool bForce)
{
	ALDMotorcycle* Motorcycle = MountedMotorcycle.Get();
	if (!Motorcycle || !Player.IsValid()
		|| Motorcycle->GetRider() != Player.Get())
	{
		return; // 未骑乘不刷（显隐归 SyncDrivingButtons）
	}
	// 低值阈值每刷按车参数对齐：蓝图改 LowFuelThreshold/
	// SmokingHealthFraction 后条色判定跟车走，不硬编码。
	// 条 SetValue 内脏比较：油耗逐帧变也只在显示整数/低值
	// 跨界时重绘，10Hz 轮询读两个 float 零渲染增载。
	if (MotorcycleFuelBar)
	{
		MotorcycleFuelBar->LowThresholdRatio =
			FMath::Clamp(Motorcycle->LowFuelThreshold / 100.f, 0.f, 1.f);
		MotorcycleFuelBar->SetValue(Motorcycle->GetFuel(), 100.f, bForce);
	}
	if (MotorcycleHealthBar)
	{
		MotorcycleHealthBar->LowThresholdRatio =
			FMath::Clamp(Motorcycle->SmokingHealthFraction, 0.f, 1.f);
		MotorcycleHealthBar->SetValue(
			Motorcycle->GetHealth(), Motorcycle->MaxHealth, bForce);
	}
	// 标签「油量 N」「耐久 N」：显示整数或低值状态变化才
	// 改文本/颜色；低油/低耐久标签转锈橙警示字，与条填充
	// 变色同步，不闪烁不弹窗（低油 Toast 仍走车侧消息）。
	const int32 FuelDisplay = FMath::RoundToInt(Motorcycle->GetFuel());
	if (MotorcycleFuelText
		&& (bForce || FuelDisplay != CachedMotorcycleFuelDisplay))
	{
		CachedMotorcycleFuelDisplay = FuelDisplay;
		MotorcycleFuelText->SetText(FText::Format(
			NSLOCTEXT("LastDawnUI", "MotorcycleFuelLabel", "油量 {0}"),
			FText::AsNumber(FuelDisplay)));
		MotorcycleFuelText->SetColorAndOpacity(FSlateColor(
			Motorcycle->GetFuel() <= Motorcycle->LowFuelThreshold
				? LDUIColors::LowWarning : LDUIColors::PaperText));
	}
	const int32 HealthDisplay = FMath::RoundToInt(Motorcycle->GetHealth());
	if (MotorcycleHealthText
		&& (bForce || HealthDisplay != CachedMotorcycleHealthDisplay))
	{
		CachedMotorcycleHealthDisplay = HealthDisplay;
		MotorcycleHealthText->SetText(FText::Format(
			NSLOCTEXT("LastDawnUI", "MotorcycleHealthLabel", "耐久 {0}"),
			FText::AsNumber(HealthDisplay)));
		MotorcycleHealthText->SetColorAndOpacity(FSlateColor(
			Motorcycle->IsSmoking() || Motorcycle->IsWrecked()
				? LDUIColors::LowWarning : LDUIColors::PaperText));
	}
}

void ULDTouchHUDWidget::UpdateMotorcycleProximityUI()
{
	ALDPlayerCharacter* P = Player.Get();
	// 驾驶钮还露着但已无人骑乘（含骑乘车被销毁、弱指针
	// 已失效 Get() 为空的残留情形）也必须同步藏钮——只比
	// 指针相等会漏掉「车销毁」这一种，钮会一直残留
	const bool bDrivingUiShown = BtnThrottle
		&& BtnThrottle->GetVisibility() != ESlateVisibility::Collapsed;
	if (!P)
	{
		// 无玩家：骑乘/维修 UI 全清，不残留旧 Pawn 状态
		if (MountedMotorcycle.IsValid() || bDrivingUiShown)
		{
			SyncDrivingButtons();
		}
		NearbyRepairableMotorcycle.Reset();
		CachedMotorcycleRepairCost = -1;
		if (BtnRepair) BtnRepair->SetVisibility(ESlateVisibility::Collapsed);
		return;
	}
	// 骑乘对账：以车侧 GetRider 真值为准。漏掉上车广播
	// （HUD 后绑/流式生成）补显驾驶钮+油量条；漏掉下车
	// 广播（死亡下车时 HUD 未绑该车、车销毁）清残留钮。
	// 只遍历已绑摩托（个位数），10Hz 开销可忽略。
	ALDMotorcycle* RiddenMotorcycle = nullptr;
	ALDMotorcycle* BestRepairable = nullptr;
	float BestRepairableDistSq = 0.f;
	const bool bAlive = !P->Survival || P->Survival->IsAlive();
	for (const TWeakObjectPtr<ALDMotorcycle>& WeakMotorcycle : BoundMotorcycles)
	{
		ALDMotorcycle* Motorcycle = WeakMotorcycle.Get();
		if (!Motorcycle) continue;
		if (Motorcycle->GetRider() == P)
		{
			RiddenMotorcycle = Motorcycle;
			continue;
		}
		// 维修候选：无人骑乘、耐久受损（含报废）、距离内。
		// 距离口径与 TryRepairMotorcycle 的 InteractRange
		// 一致，钮亮起就一定点得成（材料另判、失败有 Toast）
		if (Motorcycle->GetRider() == nullptr
			&& Motorcycle->GetHealth() < Motorcycle->MaxHealth)
		{
			const float DistSq = FVector::DistSquared(
				P->GetActorLocation(), Motorcycle->GetActorLocation());
			const float RangeSq = P->InteractRange * P->InteractRange;
			if (DistSq <= RangeSq
				&& (!BestRepairable || DistSq < BestRepairableDistSq))
			{
				BestRepairable = Motorcycle;
				BestRepairableDistSq = DistSq;
			}
		}
	}
	if (RiddenMotorcycle != MountedMotorcycle.Get()
		|| (!RiddenMotorcycle && bDrivingUiShown))
	{
		MountedMotorcycle = RiddenMotorcycle;
		SyncDrivingButtons();
	}
	// 维修钮：骑乘中/死亡/流程层（主菜单/暂停/死亡）打开
	// 时一律藏（死亡界面下不露维修钮、暂停不隔层点修）；
	// 其余步行近受损车才显，标签带真实造价防误花废铁。
	const bool bShowRepair = BestRepairable && !RiddenMotorcycle
		&& bAlive && !IsGameFlowOpen();
	if (!bShowRepair)
	{
		NearbyRepairableMotorcycle.Reset();
		CachedMotorcycleRepairCost = -1;
		if (BtnRepair) BtnRepair->SetVisibility(ESlateVisibility::Collapsed);
		return;
	}
	NearbyRepairableMotorcycle = BestRepairable;
	if (BtnRepair)
	{
		BtnRepair->SetVisibility(ESlateVisibility::Visible);
		const int32 RepairCost = BestRepairable->GetRepairScrapCost();
		if (RepairCost != CachedMotorcycleRepairCost)
		{
			CachedMotorcycleRepairCost = RepairCost;
			BtnRepair->SetActionAndLabel(ELDCombatAction::Repair,
				FText::FromString(FString::Printf(
					TEXT("维修×%d"), RepairCost)));
		}
	}
}

void ULDTouchHUDWidget::HandleMotorcycleMountedChanged(
	ALDMotorcycle* Motorcycle, AActor* Rider, bool bMounted)
{
	if (bMounted && Rider == Player.Get())
	{
		MountedMotorcycle = Motorcycle;
		// 上车当刻收镜：开镜中上车时清 bAiming/镜面/FOV，
		// 防残留到骑乘相机（见 Docs/Motorcycle.md 集成点 5）。
		SetAiming(false);
	}
	else if (!bMounted && MountedMotorcycle.Get() == Motorcycle)
	{
		MountedMotorcycle.Reset();
	}
	SyncDrivingButtons();
}

void ULDTouchHUDWidget::HandleMotorcycleMessage(FText Message)
{
	// 车侧消息（没油/报废/低油量/速度过高不能下车等）转
	// 既有 Toast 通道，不弹窗打断驾驶。
	ShowToast(Message, 3.0f, /*bUrgent=*/false);
}

void ULDTouchHUDWidget::HandleMotorcycleFuelChanged(
	ALDMotorcycle* Motorcycle, float /*Fuel*/)
{
	// 加油/熄火/低油跨阈即刷油量条，不等 10Hz 轮询；
	// 非当前骑乘车的事件不刷（条只认骑乘车真值）
	if (Motorcycle && Motorcycle == MountedMotorcycle.Get())
	{
		RefreshMotorcycleBars(false);
	}
}

void ULDTouchHUDWidget::HandleMotorcycleHealthChanged(
	ALDMotorcycle* Motorcycle, float /*Health*/)
{
	if (!Motorcycle)
	{
		return;
	}
	if (Motorcycle == MountedMotorcycle.Get())
	{
		// 受击即刷耐久条（报废自动下车广播随后藏条）
		RefreshMotorcycleBars(false);
	}
	else
	{
		// 步行维修/受击后维修钮显隐与造价立即对账
		// （修满藏钮、造价变化改标签），不等轮询
		UpdateMotorcycleProximityUI();
	}
}

void ULDTouchHUDWidget::BindMealBuffComponent(ULDMealBuffComponent* InMealBuff)
{
	if (BoundMealBuff.Get() != InMealBuff)
	{
		UnbindMealBuffComponent();
		if (InMealBuff)
		{
			InMealBuff->OnMealBuffStarted.AddUniqueDynamic(
				this, &ULDTouchHUDWidget::HandleMealBuffStarted);
			InMealBuff->OnMealBuffExpired.AddUniqueDynamic(
				this, &ULDTouchHUDWidget::HandleMealBuffExpired);
			InMealBuff->OnMealBuffsChanged.AddUniqueDynamic(
				this, &ULDTouchHUDWidget::HandleMealBuffsChanged);
		}
		BoundMealBuff = InMealBuff;
	}
	// 绑定即刷一次：覆盖先吃下增益（广播时 HUD 还没绑）后绑
	// HUD 的顺序，增益条显隐/剩余时间立即与真值对齐。
	RefreshMealBuffBarInternal(true);
}

void ULDTouchHUDWidget::UnbindMealBuffComponent()
{
	if (ULDMealBuffComponent* MealBuff = BoundMealBuff.Get())
	{
		MealBuff->OnMealBuffStarted.RemoveDynamic(
			this, &ULDTouchHUDWidget::HandleMealBuffStarted);
		MealBuff->OnMealBuffExpired.RemoveDynamic(
			this, &ULDTouchHUDWidget::HandleMealBuffExpired);
		MealBuff->OnMealBuffsChanged.RemoveDynamic(
			this, &ULDTouchHUDWidget::HandleMealBuffsChanged);
	}
	BoundMealBuff.Reset();
}

void ULDTouchHUDWidget::BindWoundComponent(ULDWoundComponent* InWound)
{
	if (BoundWound.Get() != InWound)
	{
		UnbindWoundComponent();
		if (InWound)
		{
			InWound->OnBleedingChanged.AddUniqueDynamic(
				this, &ULDTouchHUDWidget::HandleBleedingChanged);
			InWound->OnFractureChanged.AddUniqueDynamic(
				this, &ULDTouchHUDWidget::HandleFractureChanged);
			InWound->OnFractureRecoveryProgress.AddUniqueDynamic(
				this, &ULDTouchHUDWidget::HandleFractureRecoveryProgress);
		}
		BoundWound = InWound;
	}
	RefreshWoundBarInternal(true);
}

void ULDTouchHUDWidget::UnbindWoundComponent()
{
	if (ULDWoundComponent* Wound = BoundWound.Get())
	{
		Wound->OnBleedingChanged.RemoveDynamic(
			this, &ULDTouchHUDWidget::HandleBleedingChanged);
		Wound->OnFractureChanged.RemoveDynamic(
			this, &ULDTouchHUDWidget::HandleFractureChanged);
		Wound->OnFractureRecoveryProgress.RemoveDynamic(
			this, &ULDTouchHUDWidget::HandleFractureRecoveryProgress);
	}
	BoundWound.Reset();
}

void ULDTouchHUDWidget::RefreshWoundBarInternal(bool bForce)
{
	if (!WoundText) return;
	ULDWoundComponent* Wound = BoundWound.Get();
	const bool bShow = Wound && Wound->HasAnyWound();
	if (!bShow)
	{
		if (bForce || bWoundBarShown)
		{
			WoundText->SetVisibility(ESlateVisibility::Collapsed);
			bWoundBarShown = false;
			CachedWoundText.Reset();
		}
		return;
	}
	const FString Text = Wound->GetWoundDisplayName().ToString();
	if (bForce || !bWoundBarShown || Text != CachedWoundText)
	{
		WoundText->SetText(FText::FromString(Text));
		// 着色取更严重者：重度出血干血红、骨折锈橙、轻度
		// 出血病黄（低饱和色表，不新造鲜艳色）。
		const FLinearColor Color =
			Wound->GetBleedingLevel() == ELDBleedingLevel::Heavy
				? LDUIColors::InfectionSevere
				: (Wound->HasFracture()
					? LDUIColors::RustAccent
					: LDUIColors::InfectionMild);
		WoundText->SetColorAndOpacity(FSlateColor(Color));
		WoundText->SetVisibility(ESlateVisibility::HitTestInvisible);
		bWoundBarShown = true;
		CachedWoundText = Text;
	}
}

void ULDTouchHUDWidget::HandleBleedingChanged(
	ELDBleedingLevel OldLevel, ELDBleedingLevel NewLevel)
{
	RefreshWoundBarInternal(false);
	// 读档导入/重生清状态不弹好转提示（恢复不是新疗效）；
	// Toast 通道自身有主菜单挂起守卫，不弹窗。
	if (BoundWound.IsValid() && BoundWound->IsRestoringState()) return;
	if (NewLevel == ELDBleedingLevel::Heavy && OldLevel != ELDBleedingLevel::Heavy)
	{
		ShowToast(FText::FromString(TEXT("重度出血，快用绷带止血")), 3.5f, false);
	}
	else if (NewLevel == ELDBleedingLevel::Light && OldLevel == ELDBleedingLevel::None)
	{
		ShowToast(FText::FromString(TEXT("你开始流血了，用绷带止血")), 3.5f, false);
	}
	else if (NewLevel == ELDBleedingLevel::Light && OldLevel == ELDBleedingLevel::Heavy)
	{
		ShowToast(FText::FromString(TEXT("血势缓下来了，还需再处理一次")), 3.0f, false);
	}
	else if (NewLevel == ELDBleedingLevel::None && OldLevel != ELDBleedingLevel::None)
	{
		ShowToast(FText::FromString(TEXT("血止住了")), 2.5f, false);
	}
}

void ULDTouchHUDWidget::HandleFractureChanged(
	ELDFractureState OldState, ELDFractureState NewState)
{
	RefreshWoundBarInternal(false);
	if (BoundWound.IsValid() && BoundWound->IsRestoringState()) return;
	if (NewState == ELDFractureState::Fractured)
	{
		ShowToast(FText::FromString(TEXT("骨折了，需要夹板固定")), 3.5f, false);
	}
	else if (NewState == ELDFractureState::Recovering)
	{
		ShowToast(FText::FromString(TEXT("骨折已固定，恢复中")), 3.0f, false);
	}
	else if (NewState == ELDFractureState::None && OldState != ELDFractureState::None)
	{
		ShowToast(FText::FromString(TEXT("骨折痊愈了")), 2.5f, false);
	}
}

void ULDTouchHUDWidget::HandleFractureRecoveryProgress(float /*Recovery01*/)
{
	// 恢复百分比随组件低频广播刷新小字（事件驱动无轮询）
	RefreshWoundBarInternal(false);
}

void ULDTouchHUDWidget::BindWetnessComponent(ULDWetnessComponent* InWetness)
{
	if (BoundWetness.Get() != InWetness)
	{
		UnbindWetnessComponent();
		if (InWetness)
		{
			InWetness->OnWetnessMessage.AddUniqueDynamic(
				this, &ULDTouchHUDWidget::HandleWetnessMessage);
		}
		BoundWetness = InWetness;
	}
	// 绑定即刷一次：覆盖先淋湿后绑 HUD 的顺序，小字显隐/
	// 文案立即与真值对齐（之后靠 PollDirtyState 低频轮询）。
	RefreshWetnessHintInternal(true);
}

void ULDTouchHUDWidget::UnbindWetnessComponent()
{
	if (ULDWetnessComponent* Wetness = BoundWetness.Get())
	{
		Wetness->OnWetnessMessage.RemoveDynamic(
			this, &ULDTouchHUDWidget::HandleWetnessMessage);
	}
	BoundWetness.Reset();
}

void ULDTouchHUDWidget::RefreshWetnessHintInternal(bool bForce)
{
	if (!WetnessText) return;
	ULDWetnessComponent* Wetness = BoundWetness.Get();
	// 干爽/无组件时组件返回空文本：整条隐藏保主界面清爽，
	// 不占屏、不挡战斗钮/物品栏（槽位固定不引起跳动）。
	const FString Text = Wetness
		? Wetness->GetStatusHintText().ToString() : FString();
	if (Text.IsEmpty())
	{
		if (bForce || bWetnessHintShown)
		{
			WetnessText->SetVisibility(ESlateVisibility::Collapsed);
			bWetnessHintShown = false;
			CachedWetnessHintText.Reset();
		}
		return;
	}
	if (bForce || !bWetnessHintShown || Text != CachedWetnessHintText)
	{
		WetnessText->SetText(FText::FromString(Text));
		WetnessText->SetVisibility(ESlateVisibility::HitTestInvisible);
		bWetnessHintShown = true;
		CachedWetnessHintText = Text;
	}
}

void ULDTouchHUDWidget::HandleWetnessMessage(FText Message)
{
	// 组件侧已节流（微湿/浑身湿透/干了三条，20 秒间隔）：
	// 转既有单槽 Toast Normal 风格，不弹窗；小字由
	// PollDirtyState 轮询同步，不在此重复刷。
	if (!Message.IsEmpty())
	{
		ShowToast(Message, 3.0f, /*bUrgent=*/false);
	}
}

void ULDTouchHUDWidget::BindLightAttractionComponent(ULDLightAttractionComponent* InLightAttraction)
{
	if (BoundLightAttraction.Get() != InLightAttraction)
	{
		UnbindLightAttractionComponent();
		if (InLightAttraction)
		{
			InLightAttraction->OnLightAttractionMessage.AddUniqueDynamic(
				this, &ULDTouchHUDWidget::HandleLightAttractionMessage);
		}
		BoundLightAttraction = InLightAttraction;
	}
}

void ULDTouchHUDWidget::UnbindLightAttractionComponent()
{
	if (ULDLightAttractionComponent* LightAttraction = BoundLightAttraction.Get())
	{
		LightAttraction->OnLightAttractionMessage.RemoveDynamic(
			this, &ULDTouchHUDWidget::HandleLightAttractionMessage);
	}
	BoundLightAttraction.Reset();
}

void ULDTouchHUDWidget::HandleLightAttractionMessage(FText Message)
{
	// 组件侧已节流（暴露上升沿 + 240s 冷却）：转既有单槽
	// Toast Normal 风格，不弹窗、不占常驻屏面。
	if (!Message.IsEmpty())
	{
		ShowToast(Message, 3.5f, /*bUrgent=*/false);
	}
}

void ULDTouchHUDWidget::BindAcidRainComponent(ULDAcidRainComponent* InAcidRain)
{
	if (BoundAcidRain.Get() != InAcidRain)
	{
		UnbindAcidRainComponent();
		if (InAcidRain)
		{
			InAcidRain->OnAcidRainMessage.AddUniqueDynamic(
				this, &ULDTouchHUDWidget::HandleAcidRainMessage);
		}
		BoundAcidRain = InAcidRain;
	}
	RefreshAcidRainHintInternal(true);
}

void ULDTouchHUDWidget::UnbindAcidRainComponent()
{
	if (ULDAcidRainComponent* AcidRain = BoundAcidRain.Get())
	{
		AcidRain->OnAcidRainMessage.RemoveDynamic(
			this, &ULDTouchHUDWidget::HandleAcidRainMessage);
	}
	BoundAcidRain.Reset();
}

void ULDTouchHUDWidget::RefreshAcidRainHintInternal(bool bForce)
{
	if (!AcidRainText) return;
	ULDAcidRainComponent* AcidRain = BoundAcidRain.Get();
	const FString Text = AcidRain
		? AcidRain->GetStatusHintText().ToString() : FString();
	if (Text.IsEmpty())
	{
		if (bForce || bAcidRainHintShown)
		{
			AcidRainText->SetVisibility(ESlateVisibility::Collapsed);
			bAcidRainHintShown = false;
			CachedAcidRainHintText.Reset();
		}
		return;
	}
	if (bForce || !bAcidRainHintShown || Text != CachedAcidRainHintText)
	{
		AcidRainText->SetText(FText::FromString(Text));
		AcidRainText->SetVisibility(ESlateVisibility::HitTestInvisible);
		bAcidRainHintShown = true;
		CachedAcidRainHintText = Text;
	}
}

void ULDTouchHUDWidget::HandleAcidRainMessage(FText Message)
{
	if (!Message.IsEmpty())
	{
		ShowToast(Message, 3.5f, /*bUrgent=*/false);
	}
	RefreshAcidRainHintInternal(false);
}

void ULDTouchHUDWidget::BindColdSnapComponent(ULDColdSnapComponent* InColdSnap)
{
	if (BoundColdSnap.Get() != InColdSnap)
	{
		UnbindColdSnapComponent();
		if (InColdSnap)
		{
			InColdSnap->OnColdSnapMessage.AddUniqueDynamic(
				this, &ULDTouchHUDWidget::HandleColdSnapMessage);
		}
		BoundColdSnap = InColdSnap;
	}
	RefreshColdSnapHintInternal(true);
}

void ULDTouchHUDWidget::UnbindColdSnapComponent()
{
	if (ULDColdSnapComponent* ColdSnap = BoundColdSnap.Get())
	{
		ColdSnap->OnColdSnapMessage.RemoveDynamic(
			this, &ULDTouchHUDWidget::HandleColdSnapMessage);
	}
	BoundColdSnap.Reset();
}

void ULDTouchHUDWidget::RefreshColdSnapHintInternal(bool bForce)
{
	if (!ColdSnapText) return;
	ULDColdSnapComponent* ColdSnap = BoundColdSnap.Get();
	const FString Text = ColdSnap
		? ColdSnap->GetStatusHintText().ToString() : FString();
	if (Text.IsEmpty())
	{
		if (bForce || bColdSnapHintShown)
		{
			ColdSnapText->SetVisibility(ESlateVisibility::Collapsed);
			bColdSnapHintShown = false;
			CachedColdSnapHintText.Reset();
		}
		return;
	}
	if (bForce || !bColdSnapHintShown || Text != CachedColdSnapHintText)
	{
		ColdSnapText->SetText(FText::FromString(Text));
		ColdSnapText->SetVisibility(ESlateVisibility::HitTestInvisible);
		bColdSnapHintShown = true;
		CachedColdSnapHintText = Text;
	}
}

void ULDTouchHUDWidget::HandleColdSnapMessage(FText Message)
{
	if (!Message.IsEmpty())
	{
		ShowToast(Message, 3.5f, /*bUrgent=*/false);
	}
	RefreshColdSnapHintInternal(false);
}

void ULDTouchHUDWidget::BindSeasonComponent(ULDSeasonComponent* InSeason)
{
	if (BoundSeason.Get() != InSeason)
	{
		UnbindSeasonComponent();
		if (InSeason)
		{
			InSeason->OnSeasonMessage.AddUniqueDynamic(
				this, &ULDTouchHUDWidget::HandleSeasonMessage);
			InSeason->OnSeasonRadioLog.AddUniqueDynamic(
				this, &ULDTouchHUDWidget::HandleSeasonRadioLog);
		}
		BoundSeason = InSeason;
		// 天数行短标随绑定变化：失效分钟脏缓存，下一拍
		// PollDirtyState 立即重绘带/不带短标的天数行
		CachedDayMinute = -1;
	}
}

void ULDTouchHUDWidget::UnbindSeasonComponent()
{
	if (ULDSeasonComponent* Season = BoundSeason.Get())
	{
		Season->OnSeasonMessage.RemoveDynamic(
			this, &ULDTouchHUDWidget::HandleSeasonMessage);
		Season->OnSeasonRadioLog.RemoveDynamic(
			this, &ULDTouchHUDWidget::HandleSeasonRadioLog);
	}
	BoundSeason.Reset();
}

void ULDTouchHUDWidget::HandleSeasonMessage(FText Message)
{
	// 换季/最后一天预告短句转既有单槽 Toast Normal（不
	// 弹窗，战斗按钮/物品栏不受影响；组件侧已节流且午夜
	// 更替延到黎明广播，夜里不刷屏）
	if (!Message.IsEmpty())
	{
		ShowToast(Message, 3.5f, /*bUrgent=*/false);
	}
	// 换季后天数行短标当季天数已变：失效脏缓存即时重绘
	CachedDayMinute = -1;
}

void ULDTouchHUDWidget::HandleSeasonRadioLog(FText LogLine)
{
	if (LogLine.IsEmpty()) return;
	// 转电台面板追加行（仿无线电求救 HandleDistressRadioLog
	// 口径）：面板未懒创建时先建隐藏实例存行，打开即显示；
	// 面板建不出时落日志，不假装已写入面板。
	EnsureRadioLogPanel();
	if (RadioLogPanel)
	{
		RadioLogPanel->AppendLogEntry(LogLine);
	}
	else
	{
		UE_LOG(LogTemp, Log, TEXT("[LastDawn][SeasonRadio] %s"),
			*LogLine.ToString());
	}
}

void ULDTouchHUDWidget::BindAmmoCoatingComponent(
	ULDAmmoCoatingComponent* InCoating)
{
	if (BoundAmmoCoating.Get() != InCoating)
	{
		UnbindAmmoCoatingComponent();
		if (InCoating)
		{
			InCoating->OnCoatingChanged.AddUniqueDynamic(
				this, &ULDTouchHUDWidget::HandleCoatingChanged);
			InCoating->OnCoatingExpired.AddUniqueDynamic(
				this, &ULDTouchHUDWidget::HandleCoatingExpired);
		}
		BoundAmmoCoating = InCoating;
	}
	RefreshCoatingHintInternal(true);
}

void ULDTouchHUDWidget::UnbindAmmoCoatingComponent()
{
	if (ULDAmmoCoatingComponent* Old = BoundAmmoCoating.Get())
	{
		Old->OnCoatingChanged.RemoveDynamic(
			this, &ULDTouchHUDWidget::HandleCoatingChanged);
		Old->OnCoatingExpired.RemoveDynamic(
			this, &ULDTouchHUDWidget::HandleCoatingExpired);
	}
	BoundAmmoCoating.Reset();
}

void ULDTouchHUDWidget::RefreshCoatingHintInternal(bool bForce)
{
	if (!CoatingText) return;
	// 当前槽涂层（0近战/1弓/2枪与战斗组件同序）；只显
	// 剩余次数不显秒数，避免为倒计时加常驻轮询（Docs
	// AmmoCoating §5 骨架口径）。
	FString Text;
	ELDAmmoCoatingKind Kind = ELDAmmoCoatingKind::None;
	if (ULDAmmoCoatingComponent* Coating = BoundAmmoCoating.Get())
	{
		const int32 Slot = (Player.Get() && Player->Combat)
			? Player->Combat->CurrentSlot : 0;
		const FLDAmmoCoatingState State = Coating->GetCoatingState(Slot);
		if (State.Kind != ELDAmmoCoatingKind::None
			&& State.RemainingCharges > 0)
		{
			Kind = State.Kind;
			Text = FString::Printf(TEXT("%s 剩 %d 击"),
				*ULDAmmoCoatingComponent::GetCoatingDisplayName(Kind).ToString(),
				State.RemainingCharges);
		}
	}
	const bool bShow = !Text.IsEmpty();
	if (!bForce && bShow == bCoatingHintShown
		&& Text == CachedCoatingHintText)
	{
		return;
	}
	bCoatingHintShown = bShow;
	CachedCoatingHintText = Text;
	if (bShow)
	{
		CoatingText->SetText(FText::FromString(Text));
		// 种类色：毒灰绿/燃烧锈橙/麻痹冷蓝（低饱和末世色）
		const FLinearColor KindColor =
			Kind == ELDAmmoCoatingKind::Venom
				? FLinearColor(0.45f, 0.62f, 0.38f)
			: Kind == ELDAmmoCoatingKind::Incendiary
				? LDUIColors::RustAccent
				: FLinearColor(0.45f, 0.58f, 0.72f);
		CoatingText->SetColorAndOpacity(FSlateColor(KindColor));
	}
	CoatingText->SetVisibility(bShow
		? ESlateVisibility::HitTestInvisible
		: ESlateVisibility::Collapsed);
}

void ULDTouchHUDWidget::HandleCoatingChanged(int32 /*WeaponSlot*/,
	ELDAmmoCoatingKind /*Kind*/, int32 /*RemainingCharges*/)
{
	RefreshCoatingHintInternal(true);
}

void ULDTouchHUDWidget::HandleCoatingExpired(int32 /*WeaponSlot*/,
	ELDAmmoCoatingKind /*Kind*/)
{
	RefreshCoatingHintInternal(true);
}

void ULDTouchHUDWidget::BindWeatherForecastComponent(
	ULDWeatherForecastComponent* InForecast)
{
	if (BoundWeatherForecast.Get() != InForecast)
	{
		UnbindWeatherForecastComponent();
		if (InForecast)
		{
			InForecast->OnForecastUpdated.AddUniqueDynamic(
				this, &ULDTouchHUDWidget::HandleForecastUpdated);
			InForecast->OnForecastMessage.AddUniqueDynamic(
				this, &ULDTouchHUDWidget::HandleForecastMessage);
			InForecast->OnForecastRadioLog.AddUniqueDynamic(
				this, &ULDTouchHUDWidget::HandleForecastRadioLog);
		}
		BoundWeatherForecast = InForecast;
	}
	RefreshForecastHintInternal(true);
}

void ULDTouchHUDWidget::UnbindWeatherForecastComponent()
{
	if (ULDWeatherForecastComponent* Old = BoundWeatherForecast.Get())
	{
		Old->OnForecastUpdated.RemoveDynamic(
			this, &ULDTouchHUDWidget::HandleForecastUpdated);
		Old->OnForecastMessage.RemoveDynamic(
			this, &ULDTouchHUDWidget::HandleForecastMessage);
		Old->OnForecastRadioLog.RemoveDynamic(
			this, &ULDTouchHUDWidget::HandleForecastRadioLog);
	}
	BoundWeatherForecast.Reset();
}

void ULDTouchHUDWidget::RefreshForecastHintInternal(bool bForce)
{
	if (!ForecastText) return;
	const FString Text = BoundWeatherForecast.Get()
		? BoundWeatherForecast->GetHeadlineText().ToString()
		: FString();
	const bool bShow = !Text.IsEmpty();
	if (!bForce && bShow == bForecastHintShown
		&& Text == CachedForecastHintText)
	{
		return;
	}
	bForecastHintShown = bShow;
	CachedForecastHintText = Text;
	if (bShow)
	{
		ForecastText->SetText(FText::FromString(Text));
	}
	ForecastText->SetVisibility(bShow
		? ESlateVisibility::HitTestInvisible
		: ESlateVisibility::Collapsed);
}

void ULDTouchHUDWidget::HandleForecastUpdated(FText /*HeadlineText*/,
	FText /*FullText*/)
{
	RefreshForecastHintInternal(true);
}

void ULDTouchHUDWidget::HandleForecastMessage(FText Message)
{
	if (!Message.IsEmpty())
	{
		ShowToast(Message, 3.5f, /*bUrgent=*/false); // Toast Normal
	}
}

void ULDTouchHUDWidget::HandleForecastRadioLog(FText LogLine)
{
	if (LogLine.IsEmpty()) return;
	// 过滤（Docs WeatherForecast §9.4）：全文只在黎明边界
	// 入电台日志，黄昏边界只走 Toast，防每日 2 条多行全文
	// 挤占 30 行日志上限。查不到昼夜时不丢行、照常入。
	if (const ALDDayNightCycle* DayNightActor = Cast<ALDDayNightCycle>(
		UGameplayStatics::GetActorOfClass(this, ALDDayNightCycle::StaticClass())))
	{
		const float MidHour = (DayNightActor->DawnHour + DayNightActor->DuskHour) * 0.5f;
		if (DayNightActor->TimeOfDay >= MidHour)
		{
			return; // 黄昏边界：不入电台
		}
	}
	EnsureRadioLogPanel();
	if (RadioLogPanel)
	{
		RadioLogPanel->AppendLogEntry(LogLine);
	}
	else
	{
		UE_LOG(LogTemp, Log, TEXT("[LastDawn][ForecastRadio] %s"),
			*LogLine.ToString());
	}
}

void ULDTouchHUDWidget::BindMapExplorationComponent(
	ULDMapExplorationComponent* InExploration)
{
	if (BoundMapExploration.Get() != InExploration)
	{
		UnbindMapExplorationComponent();
		if (InExploration)
		{
			InExploration->OnExplorationMessage.AddUniqueDynamic(
				this, &ULDTouchHUDWidget::HandleMapExplorationMessage);
			InExploration->OnExplorationRadioLog.AddUniqueDynamic(
				this, &ULDTouchHUDWidget::HandleMapExplorationRadioLog);
		}
		BoundMapExploration = InExploration;
	}
	// 小地图标记过滤同绑（构造前绑定时 Minimap 尚不存在，
	// NativeConstruct 补绑会再走到这里转绑；重复绑同组件
	// 在小地图侧幂等）。小地图不开迷雾遮罩，只滤标记。
	if (Minimap)
	{
		Minimap->BindExplorationComponent(InExploration);
	}
}

void ULDTouchHUDWidget::UnbindMapExplorationComponent()
{
	if (ULDMapExplorationComponent* Exploration = BoundMapExploration.Get())
	{
		Exploration->OnExplorationMessage.RemoveDynamic(
			this, &ULDTouchHUDWidget::HandleMapExplorationMessage);
		Exploration->OnExplorationRadioLog.RemoveDynamic(
			this, &ULDTouchHUDWidget::HandleMapExplorationRadioLog);
	}
	BoundMapExploration.Reset();
}

void ULDTouchHUDWidget::HandleMapExplorationMessage(FText Message)
{
	// 探索里程碑（25/50/75/100%）短句转既有单槽 Toast
	// Normal（不弹窗，战斗按钮/物品栏不受影响；组件侧每档
	// 只播一次、读档不重播）
	if (!Message.IsEmpty())
	{
		ShowToast(Message, 3.5f, /*bUrgent=*/false);
	}
}

void ULDTouchHUDWidget::HandleMapExplorationRadioLog(FText LogLine)
{
	if (LogLine.IsEmpty()) return;
	// 转电台面板追加行（仿 HandleSeasonRadioLog 口径）：面板
	// 未懒创建时先建隐藏实例存行，打开即显示；面板建不出时
	// 落日志，不假装已写入面板。
	EnsureRadioLogPanel();
	if (RadioLogPanel)
	{
		RadioLogPanel->AppendLogEntry(LogLine);
	}
	else
	{
		UE_LOG(LogTemp, Log, TEXT("[LastDawn][MapExplorationRadio] %s"),
			*LogLine.ToString());
	}
}

void ULDTouchHUDWidget::BindQuestRewardComponent(ULDQuestComponent* InQuest)
{
	if (BoundQuestReward.Get() != InQuest)
	{
		UnbindQuestRewardComponent();
		if (InQuest)
		{
			InQuest->OnNightRaidSurvivedReward.AddUniqueDynamic(
				this, &ULDTouchHUDWidget::HandleNightRaidSurvivedReward);
			InQuest->OnDailyCommissionsRefreshed.AddUniqueDynamic(
				this, &ULDTouchHUDWidget::HandleDailyCommissionsRefreshed);
		}
		BoundQuestReward = InQuest;
	}
}

void ULDTouchHUDWidget::UnbindQuestRewardComponent()
{
	if (ULDQuestComponent* Quest = BoundQuestReward.Get())
	{
		Quest->OnNightRaidSurvivedReward.RemoveDynamic(
			this, &ULDTouchHUDWidget::HandleNightRaidSurvivedReward);
		Quest->OnDailyCommissionsRefreshed.RemoveDynamic(
			this, &ULDTouchHUDWidget::HandleDailyCommissionsRefreshed);
	}
	BoundQuestReward.Reset();
}

void ULDTouchHUDWidget::HandleNightRaidSurvivedReward(int32 DayCount,
	float Multiplier, const TArray<FLDItemAmount>& Rewards)
{
	// 实际发放清单拼真实物品名（查不到定义回退 Id，不编名）。
	FString RewardText;
	for (const FLDItemAmount& Reward : Rewards)
	{
		if (Reward.Count <= 0)
		{
			continue;
		}
		FText ItemName = FText::FromName(Reward.ItemId);
		if (const FLDItemDef* Def = LDItems::FindDef(Reward.ItemId, nullptr))
		{
			if (!Def->DisplayName.IsEmpty())
			{
				ItemName = Def->DisplayName;
			}
		}
		if (!RewardText.IsEmpty())
		{
			RewardText += TEXT("、");
		}
		RewardText += FString::Printf(TEXT("%s ×%d"),
			*ItemName.ToString(), Reward.Count);
	}
	if (RewardText.IsEmpty())
	{
		return; // 无实际发放不弹空提示
	}
	// 倍率>1 才报（L1 倍率 1.0 报了反而像有加成）。
	const FString MultText = Multiplier > 1.001f
		? FString::Printf(TEXT("（营地繁荣度 ×%.2f）"), Multiplier)
		: FString();
	ShowToast(FText::FromString(FString::Printf(
		TEXT("熬过第 %d 夜：%s%s"), DayCount, *RewardText, *MultText)),
		4.0f, /*bUrgent=*/false);
}

void ULDTouchHUDWidget::HandleDailyCommissionsRefreshed(int32 /*DayCount*/)
{
	// Normal 风格（bUrgent=false）不弹窗；委托内容在任务面板
	// 「营地/每日委托」组接取，Toast 只报刷新不拼清单
	ShowToast(FText::FromString(TEXT("今日委托已刷新")), 3.0f,
		/*bUrgent=*/false);
}

void ULDTouchHUDWidget::RefreshMealBuffBar()
{
	RefreshMealBuffBarInternal(true);
}

void ULDTouchHUDWidget::RefreshMealBuffBarInternal(bool bForce)
{
	if (!MealBuffText)
	{
		return; // 构造前绑定：NativeConstruct 补绑时再刷
	}
	ULDMealBuffComponent* MealBuff = BoundMealBuff.Get();
	const TArray<FLDActiveMealBuff> ActiveBuffs = MealBuff
		? MealBuff->GetActiveBuffs() : TArray<FLDActiveMealBuff>();
	// 无增益（或无组件）整条隐藏保主界面清爽；槽位在布局里
	// 固定保留，显隐不引起生存条跳动。
	const bool bShow = !ActiveBuffs.IsEmpty();
	if (bForce || bShow != bMealBuffBarShown)
	{
		bMealBuffBarShown = bShow;
		MealBuffText->SetVisibility(bShow
			? ESlateVisibility::HitTestInvisible
			: ESlateVisibility::Collapsed);
		if (!bShow)
		{
			// 隐藏时清文案脏缓存，下次显示强制重写。
			CachedMealBuffText.Reset();
		}
	}
	if (!bShow)
	{
		// 无增益停刷新表，回到零轮询（手机架构口径）。
		if (UWorld* World = GetWorld())
		{
			World->GetTimerManager().ClearTimer(MealBuffRefreshTimer);
		}
		return;
	}

	// 一行并列全部生效增益「暖胃 2:41·饱腹 4:12·振奋 3:05」：
	// 增益名走组件 GetBuffDisplayName 不另编映射，剩余分:秒
	// 向上取整（组件 1Hz 结算整秒递减，显示与倒计时对齐）。
	static const FNumberFormattingOptions SecondFormat =
		FNumberFormattingOptions().SetMinimumIntegralDigits(2);
	FString Text;
	for (const FLDActiveMealBuff& Buff : ActiveBuffs)
	{
		if (!Text.IsEmpty())
		{
			Text += TEXT("·");
		}
		const int32 RemainingSeconds =
			FMath::Max(0, FMath::CeilToInt(Buff.RemainingSeconds));
		Text += FText::Format(
			NSLOCTEXT("LastDawnUI", "MealBuffEntry", "{0} {1}:{2}"),
			ULDMealBuffComponent::GetBuffDisplayName(Buff.Kind),
			FText::AsNumber(RemainingSeconds / 60),
			FText::AsNumber(RemainingSeconds % 60, &SecondFormat)).ToString();
	}
	if (bForce || Text != CachedMealBuffText)
	{
		CachedMealBuffText = Text;
		MealBuffText->SetText(FText::FromString(Text));
	}

	// 生效期间跑 1Hz 刷新表刷剩余时间（事件只在开始/到期/
	// 清空时来，秒数递减靠它）；已在跑不重复启动。世界暂停
	// 时定时器随之冻结，与组件倒计时同口径不偷跑。
	if (UWorld* World = GetWorld())
	{
		FTimerManager& Timers = World->GetTimerManager();
		if (!Timers.IsTimerActive(MealBuffRefreshTimer))
		{
			Timers.SetTimer(MealBuffRefreshTimer, this,
				&ULDTouchHUDWidget::HandleMealBuffRefreshTimer,
				MealBuffRefreshIntervalSeconds, /*bLoop=*/true);
		}
	}
}

void ULDTouchHUDWidget::HandleMealBuffRefreshTimer()
{
	// 只刷剩余秒数（文案脏比较兜底）；增益全部到期后组件
	// 广播 OnMealBuffsChanged 走隐藏+停表，本拍不自停。
	RefreshMealBuffBarInternal(false);
}

void ULDTouchHUDWidget::HandleMealBuffStarted(
	ELDMealBuffKind Kind, float DurationSeconds)
{
	// 吃下生效（或同种刷新到满时长）弹 Toast 确认备餐结果：
	// 「草药茶·暖胃 3 分钟」Normal 风格排队显示，不弹窗不
	// 闪烁；餐食名/增益名均走组件出名，HUD 不另编映射。
	// 时长整分钟按分钟报，非整分钟按秒报，不四舍五入误导。
	const FText MealName = ULDMealBuffComponent::GetMealDisplayName(Kind);
	const FText BuffName = ULDMealBuffComponent::GetBuffDisplayName(Kind);
	const bool bWholeMinutes = DurationSeconds >= 60.f
		&& FMath::IsNearlyEqual(FMath::Fmod(DurationSeconds, 60.f), 0.f);
	ShowToast(bWholeMinutes
		? FText::Format(
			NSLOCTEXT("LastDawnUI", "MealBuffStartedMinutes", "{0}·{1} {2} 分钟"),
			MealName, BuffName,
			FText::AsNumber(FMath::RoundToInt(DurationSeconds / 60.f)))
		: FText::Format(
			NSLOCTEXT("LastDawnUI", "MealBuffStartedSeconds", "{0}·{1} {2} 秒"),
			MealName, BuffName,
			FText::AsNumber(FMath::RoundToInt(DurationSeconds))),
		MealBuffStartedToastSeconds, /*bUrgent=*/false);
	// 增益条随即刷新（紧随其后的 OnMealBuffsChanged 还会再刷，
	// 脏比较兜底；此处先刷保证 Toast 与小条同帧出现）。
	RefreshMealBuffBarInternal(true);
}

void ULDTouchHUDWidget::HandleMealBuffExpired(ELDMealBuffKind Kind)
{
	// 到期选轻提示而非静默消失：增益是玩家主动备餐换来的
	// 限时状态，暖胃/饱腹在夜里或长途中断掉会影响下一步
	// 决策（补吃/回营地），一条短 Normal Toast 足够提醒；
	// 频率至多每几分钟一条且走排队通道，不抢警报。死亡清
	// 增益不广播到期（组件口径），不会在死亡界面上误弹。
	ShowToast(FText::Format(
		NSLOCTEXT("LastDawnUI", "MealBuffExpired", "{0} 增益结束"),
		ULDMealBuffComponent::GetBuffDisplayName(Kind)),
		MealBuffExpiredToastSeconds, /*bUrgent=*/false);
	RefreshMealBuffBarInternal(true);
}

void ULDTouchHUDWidget::HandleMealBuffsChanged()
{
	// 生效集合变化（开始/到期/死亡清空都发）强制刷：显隐、
	// 文案、1Hz 刷新表启停都在 RefreshMealBuffBarInternal 内。
	RefreshMealBuffBarInternal(true);
}

void ULDTouchHUDWidget::BindCampProsperityComponent(
	ULDCampProsperityComponent* InProsperity)
{
	if (BoundProsperity.Get() != InProsperity)
	{
		UnbindCampProsperityComponent();
		if (InProsperity)
		{
			InProsperity->OnProsperityLevelChanged.AddUniqueDynamic(
				this, &ULDTouchHUDWidget::HandleProsperityLevelChanged);
		}
		BoundProsperity = InProsperity;
	}
	// 绑定即刷一次：覆盖先升级（广播时 HUD 还没绑）后绑
	// HUD 的顺序，角标等级立即与真值对齐。
	RefreshCampProsperityBadgeInternal(true);
	// 低频兜底表：绑了组件才跑（首拍 2.5 秒对齐组件首次
	// 静默复算，之后 10 秒一拍兜底读档静默校准）；已在跑
	// 不重复启动，解绑/销毁清表。世界暂停时随之冻结，
	// 与组件复算同口径不偷跑。
	if (InProsperity)
	{
		if (UWorld* World = GetWorld())
		{
			FTimerManager& Timers = World->GetTimerManager();
			if (!Timers.IsTimerActive(ProsperityBadgeRefreshTimer))
			{
				Timers.SetTimer(ProsperityBadgeRefreshTimer, this,
					&ULDTouchHUDWidget::HandleProsperityBadgeRefreshTimer,
					ProsperityBadgeRefreshIntervalSeconds, /*bLoop=*/true,
					ProsperityBadgeFirstRefreshDelaySeconds);
			}
		}
	}
}

void ULDTouchHUDWidget::UnbindCampProsperityComponent()
{
	if (ULDCampProsperityComponent* Prosperity = BoundProsperity.Get())
	{
		Prosperity->OnProsperityLevelChanged.RemoveDynamic(
			this, &ULDTouchHUDWidget::HandleProsperityLevelChanged);
	}
	BoundProsperity.Reset();
	// 解绑即停兜底表，回到零轮询（换绑时 Bind 重新启动）。
	if (UWorld* World = GetWorld())
	{
		World->GetTimerManager().ClearTimer(ProsperityBadgeRefreshTimer);
	}
}

void ULDTouchHUDWidget::RefreshCampProsperityBadge()
{
	RefreshCampProsperityBadgeInternal(true);
}

void ULDTouchHUDWidget::RefreshCampProsperityBadgeInternal(bool bForce)
{
	if (!CampProsperityBadgeText)
	{
		return; // 构造前绑定：NativeConstruct 补绑时再刷
	}
	ULDCampProsperityComponent* Prosperity = BoundProsperity.Get();
	// 无组件整条隐藏保主界面清爽；槽位在布局里固定保留，
	// 显隐不引起任务追踪跳动。
	const bool bShow = Prosperity != nullptr;
	if (bForce || bShow != bProsperityBadgeShown)
	{
		bProsperityBadgeShown = bShow;
		CampProsperityBadgeText->SetVisibility(bShow
			? ESlateVisibility::HitTestInvisible
			: ESlateVisibility::Collapsed);
		if (!bShow)
		{
			// 隐藏时清等级脏缓存，下次显示强制重写。
			CachedProsperityBadgeLevel = -1;
		}
	}
	if (!bShow)
	{
		return;
	}
	// 「营地 Lv.N · 等级名」：等级名走组件 GetLevelName，
	// 与繁荣度面板同源不另编；同级评分涨跌不改文案。
	const int32 Level = Prosperity->GetCurrentLevel();
	if (bForce || Level != CachedProsperityBadgeLevel)
	{
		CachedProsperityBadgeLevel = Level;
		CampProsperityBadgeText->SetText(FText::Format(
			NSLOCTEXT("LastDawnUI", "CampProsperityBadge", "营地 Lv.{0} · {1}"),
			FText::AsNumber(Level),
			ULDCampProsperityComponent::GetLevelName(Level)));
	}
}

void ULDTouchHUDWidget::HandleProsperityLevelChanged(
	int32 OldLevel, int32 NewLevel)
{
	// 升/掉级都刷角标（等级脏比较兜底）；升级 Toast/奖励
	// 由集成层订阅 OnProsperityLevelUp 负责，此处不弹窗。
	RefreshCampProsperityBadgeInternal(true);
}

void ULDTouchHUDWidget::HandleProsperityBadgeRefreshTimer()
{
	// 只对齐静默变化（首次复算/读档校准不广播）：等级脏
	// 比较兜底，没变不重绘；组件被解绑时表已清，不会走到。
	RefreshCampProsperityBadgeInternal(false);
}

void ULDTouchHUDWidget::RefreshTripwireAlarmBindings()
{
	UWorld* World = GetWorld();
	if (!World) return;
	// 先清理失效条目（绊索被拆除/流式卸载后弱引用失效），
	// 防数组只增不减。
	BoundTripwireAlarms.RemoveAll(
		[](const TWeakObjectPtr<ALDTripwireAlarm>& WeakAlarm)
		{
			return !WeakAlarm.IsValid();
		});
	// 已绑绊索去重跳过。建造系统动态 Spawn 的自建绊索靠
	// 集成方建造完成后显式调本函数立即补绑；流式加载后
	// 生成的预置绊索靠补绑定时器周期补绑兜底（见类注释）。
	for (TActorIterator<ALDTripwireAlarm> It(World); It; ++It)
	{
		ALDTripwireAlarm* Alarm = *It;
		if (!Alarm) continue;
		bool bAlreadyBound = false;
		for (const TWeakObjectPtr<ALDTripwireAlarm>& WeakAlarm : BoundTripwireAlarms)
		{
			if (WeakAlarm.Get() == Alarm) { bAlreadyBound = true; break; }
		}
		if (bAlreadyBound) continue;
		Alarm->OnTripwireTriggered.AddUniqueDynamic(
			this, &ULDTouchHUDWidget::HandleTripwireTriggered);
		BoundTripwireAlarms.Add(Alarm);
	}
	// 同钓点：确保流式补绑定时器在跑（见 RefreshFishingSpotBindings）。
	EnsureStreamingRebindTimer();
}

void ULDTouchHUDWidget::EnsureStreamingRebindTimer()
{
	UWorld* World = GetWorld();
	// 只在游戏世界启动：编辑器预览/WBP 设计器不扫不绑；
	// 世界暂停（主菜单/暂停/死亡）时定时器随世界暂停，
	// 恢复后继续，暂停期不产生补绑也不弹 Toast。
	if (!World || !World->IsGameWorld()) return;
	if (World->GetTimerManager().IsTimerActive(StreamingRebindTimer))
	{
		return; // 已在跑（快/慢扫由回调自适应），不重置节拍
	}
	StreamingRebindIntervalSeconds = StreamingRebindFastSeconds;
	StreamingRebindIdleScans = 0;
	World->GetTimerManager().SetTimer(StreamingRebindTimer, this,
		&ULDTouchHUDWidget::HandleStreamingRebindTimer,
		StreamingRebindIntervalSeconds, /*bLoop=*/true);
}

void ULDTouchHUDWidget::HandleStreamingRebindTimer()
{
	UWorld* World = GetWorld();
	if (!World || !World->IsGameWorld()) return;
	// 扫描前有效绑定数（失效条目不计，Refresh 内会清理）；
	// 扫描后数组已清理，Num 即有效数。净增即本轮补绑到
	// 流式新生成的绊索/钓点（一卸一装净增为 0 时按无新增
	// 计，慢扫 4 秒仍兜底，不漏绑只是稍晚）。
	auto CountValid = [](const auto& BoundArray)
	{
		int32 Count = 0;
		for (const auto& WeakBound : BoundArray)
		{
			if (WeakBound.IsValid()) ++Count;
		}
		return Count;
	};
	const int32 BoundBefore = CountValid(BoundTripwireAlarms)
		+ CountValid(BoundWatchtowers)
		+ CountValid(BoundSnareTraps)
		+ CountValid(BoundClimbables)
		+ CountValid(BoundFishingSpots)
		+ CountValid(BoundRadiationZones)
		+ CountValid(BoundMotorcycles)
		+ CountValid(BoundGenerators)
		+ CountValid(BoundScarecrows)
		+ CountValid(BoundFastTravelSigns)
		+ (BoundBloodMoon.IsValid() ? 1 : 0)
		+ (BoundNightRaid.IsValid() ? 1 : 0)
		+ (BoundDistress.IsValid() ? 1 : 0);
	RefreshTripwireAlarmBindings();
	RefreshWatchtowerBindings();
	RefreshSnareTrapBindings();
	RefreshClimbableBindings();
	RefreshFishingSpotBindings();
	// 辐射区/摩托流式补绑同节拍（新绑计入快慢扫判定，
	// 流式新实例不被慢扫拖住）。
	RefreshRadiationZoneBindings();
	RefreshMotorcycleBindings();
	// 发电机流式补绑同节拍（新绑计入快慢扫判定；本扫描
	// 只补绑与维护显示台选择，不轮询油量/负载数值——数值
	// 刷新走委托事件，见类注释发电机段）。
	RefreshGeneratorBindingsInternal();
	// 稻草人流式补绑同节拍（新绑计入快慢扫判定；本扫描
	// 顺带低频对账状态小字的撕扯数/耐久%，引住数/破损
	// 翻转走委托即时刷新，见类注释稻草人段）。
	RefreshScarecrowBindingsInternal();
	// 路牌/血月流式补绑同节拍：路牌随子关卡流式生成后补绑
	// 解锁 Toast/开面板委托，血月管理器晚生成补绑三条委托。
	RefreshFastTravelSignBindings();
	RefreshBloodMoonBinding();
	// 夜袭战报流式补绑同节拍：管理器晚生成补绑战报委托
	// （晚绑定补显上一夜在 Refresh 内守卫防重弹）。
	RefreshNightRaidReportBinding();
	// 无线电求救流式补绑同节拍：求救 Actor 晚生成补绑
	// 消息 Toast/电台日志（并顺带补接主角围困怪回调+奖励
	// 委托，事件触发前接上不漏刷怪）。
	RefreshDistressBindingInternal();
	// Boss 血条扫描/脱战判定同节拍（2s 快扫/4s 慢扫），
	// 不计入新增绑定计数（Boss 出现不触发回快扫，无妨）。
	RefreshBossHealthBinding();
	const int32 BoundAfter = BoundTripwireAlarms.Num()
		+ BoundWatchtowers.Num()
		+ BoundSnareTraps.Num()
		+ BoundClimbables.Num()
		+ BoundFishingSpots.Num()
		+ BoundRadiationZones.Num()
		+ BoundMotorcycles.Num()
		+ BoundGenerators.Num()
		+ BoundScarecrows.Num()
		+ BoundFastTravelSigns.Num()
		+ (BoundBloodMoon.IsValid() ? 1 : 0)
		+ (BoundNightRaid.IsValid() ? 1 : 0)
		+ (BoundDistress.IsValid() ? 1 : 0);
	if (BoundAfter > BoundBefore)
	{
		// 刚有流式新实例进来，后续可能还有一批：回快扫。
		StreamingRebindIdleScans = 0;
		if (StreamingRebindIntervalSeconds != StreamingRebindFastSeconds)
		{
			StreamingRebindIntervalSeconds = StreamingRebindFastSeconds;
			World->GetTimerManager().SetTimer(StreamingRebindTimer, this,
				&ULDTouchHUDWidget::HandleStreamingRebindTimer,
				StreamingRebindIntervalSeconds, /*bLoop=*/true);
		}
		return;
	}
	// 连续无新增：绑定已齐全，降到慢扫常驻兜底（不停表，
	// 否则更晚的流式加载又无人补绑）；有新增时上分支回快扫。
	if (++StreamingRebindIdleScans >= StreamingRebindIdleScansToSlowDown
		&& StreamingRebindIntervalSeconds != StreamingRebindSlowSeconds)
	{
		StreamingRebindIntervalSeconds = StreamingRebindSlowSeconds;
		World->GetTimerManager().SetTimer(StreamingRebindTimer, this,
			&ULDTouchHUDWidget::HandleStreamingRebindTimer,
			StreamingRebindIntervalSeconds, /*bLoop=*/true);
	}
}

void ULDTouchHUDWidget::UnbindTripwireAlarms()
{
	for (const TWeakObjectPtr<ALDTripwireAlarm>& WeakAlarm : BoundTripwireAlarms)
	{
		if (ALDTripwireAlarm* Alarm = WeakAlarm.Get())
		{
			Alarm->OnTripwireTriggered.RemoveDynamic(
				this, &ULDTouchHUDWidget::HandleTripwireTriggered);
		}
	}
	BoundTripwireAlarms.Reset();
}

void ULDTouchHUDWidget::HandleTripwireTriggered(ALDTripwireAlarm* Alarm,
	AActor* /*TriggerActor*/)
{
	// 文案带布置位置名（LocationLabel，如「营地东侧」），
	// 留空用通用文案。不假定触发者是感染者：绊索的玩家/NPC
	// 触发开关打开时同样成立。警报声由绊索自身 AlarmSound
	// 负责，HUD 只上 Toast 紧急样式（锈橙警示字，不弹窗）。
	if (Alarm && !Alarm->LocationLabel.IsEmpty())
	{
		ShowToast(FText::Format(
			NSLOCTEXT("LastDawnUI", "TripwireAlarmAt", "绊索警报：{0}有动静！"),
			Alarm->LocationLabel),
			TripwireToastSeconds, /*bUrgent=*/true);
	}
	else
	{
		ShowToast(
			NSLOCTEXT("LastDawnUI", "TripwireAlarmGeneric", "绊索警报：营地附近有动静！"),
			TripwireToastSeconds, /*bUrgent=*/true);
	}
}

void ULDTouchHUDWidget::RefreshWatchtowerBindings()
{
	UWorld* World = GetWorld();
	if (!World) return;
	// 先清理失效条目（塔被拆除/流式卸载后弱引用失效），
	// 防数组只增不减（口径同 RefreshTripwireAlarmBindings）。
	BoundWatchtowers.RemoveAll(
		[](const TWeakObjectPtr<ALDWatchtower>& WeakTower)
		{
			return !WeakTower.IsValid();
		});
	// 已绑塔去重跳过。自建塔靠建造系统生成后显式调本函数
	// 立即补绑；流式加载后生成的预置塔靠补绑定时器兜底。
	for (TActorIterator<ALDWatchtower> It(World); It; ++It)
	{
		ALDWatchtower* Tower = *It;
		if (!Tower) continue;
		bool bAlreadyBound = false;
		for (const TWeakObjectPtr<ALDWatchtower>& WeakTower : BoundWatchtowers)
		{
			if (WeakTower.Get() == Tower) { bAlreadyBound = true; break; }
		}
		if (bAlreadyBound) continue;
		Tower->OnAlertRaised.AddUniqueDynamic(
			this, &ULDTouchHUDWidget::HandleWatchtowerAlertRaised);
		// 驻守生效翻转同批绑定（Toast Normal + 面板状态行刷新）
		Tower->OnGarrisonChanged.AddUniqueDynamic(
			this, &ULDTouchHUDWidget::HandleWatchtowerGarrisonChanged);
		BoundWatchtowers.Add(Tower);
	}
	// 塔侧指派与 NPC 职责对账（读档重绑补派/失效清职责）：
	// 本函数被流式补绑定时器 2~4 秒周期调用，对账随之低频
	// 运行，无新增定时器（见 Reconcile 注释）
	ReconcileWatchtowerGarrisonDuties();
	EnsureStreamingRebindTimer();
}

void ULDTouchHUDWidget::UnbindWatchtowers()
{
	for (const TWeakObjectPtr<ALDWatchtower>& WeakTower : BoundWatchtowers)
	{
		if (ALDWatchtower* Tower = WeakTower.Get())
		{
			Tower->OnAlertRaised.RemoveDynamic(
				this, &ULDTouchHUDWidget::HandleWatchtowerAlertRaised);
			Tower->OnGarrisonChanged.RemoveDynamic(
				this, &ULDTouchHUDWidget::HandleWatchtowerGarrisonChanged);
		}
	}
	BoundWatchtowers.Reset();
}

void ULDTouchHUDWidget::HandleWatchtowerAlertRaised(ALDWatchtower* Tower,
	AActor* /*NearestThreat*/, int32 ThreatCount, FVector /*ThreatLocation*/)
{
	// 边沿判定与 30 秒重播节流已在塔本体 ScanOnce 内完成
	// （无威胁->有威胁必发、威胁数增加立即重发、其余满
	// ReAlertCooldownSeconds 才重发），HUD 只显示不叠加节流。
	// 文案带布置位置名（LocationLabel，如「营地北侧」）与
	// 威胁数，留空用通用文案；警钟声由塔自身 AlarmSound
	// 负责。警报解除静默（不绑 OnAlertCleared），只靠小
	// 地图标记变色/撤威胁点，防夜袭 Toast 刷屏。
	const int32 Count = FMath::Max(ThreatCount, 1);
	if (Tower && !Tower->LocationLabel.IsEmpty())
	{
		ShowToast(FText::Format(
			NSLOCTEXT("LastDawnUI", "WatchtowerAlertAt",
				"瞭望塔警报：{0}有 {1} 只感染者接近！"),
			Tower->LocationLabel, FText::AsNumber(Count)),
			WatchtowerToastSeconds, /*bUrgent=*/true);
	}
	else
	{
		ShowToast(FText::Format(
			NSLOCTEXT("LastDawnUI", "WatchtowerAlertGeneric",
				"瞭望塔警报：营地附近有 {0} 只感染者接近！"),
			FText::AsNumber(Count)),
			WatchtowerToastSeconds, /*bUrgent=*/true);
	}
}

void ULDTouchHUDWidget::HandleWatchtowerGarrisonChanged(
	ALDWatchtower* Tower, ALDCampNpcCharacter* Npc, bool bGarrisoned)
{
	// 驻守生效翻转 Toast Normal（不弹窗、单槽覆盖）：生效报
	// 人名，失效报半径后果（必须驻守模式塔完全不警戒，文案
	// 分开说，不拿减半误导）。指派/撤下本身的确认 Toast 在
	// 面板点选处发，本处只报「走进/离开范围」的生效翻转，
	// 两者不重复（指派时人还在路上不触发本委托）。
	if (bGarrisoned && Npc)
	{
		ShowToast(FText::Format(
			NSLOCTEXT("LastDawnUI", "WatchtowerGarrisonArrived",
				"{0}已到瞭望塔驻守，警戒半径恢复"),
			FText::FromString(WatchtowerNpcDisplayName(Npc))));
	}
	else if (!bGarrisoned && Tower)
	{
		ShowToast(Tower->bRequireGarrison
			? NSLOCTEXT("LastDawnUI", "WatchtowerGarrisonLostRequired",
				"瞭望塔无人驻守，已停止警戒")
			: NSLOCTEXT("LastDawnUI", "WatchtowerGarrisonLostHalved",
				"瞭望塔无人驻守，警戒半径减半"));
	}
	// 面板正开着这座塔：状态行/行标记随生效翻转刷新
	if (bWatchtowerGarrisonOpen
		&& WatchtowerGarrisonTower.Get() == Tower)
	{
		RefreshWatchtowerGarrisonPanel();
	}
}

void ULDTouchHUDWidget::ReconcileWatchtowerGarrisonDuties()
{
	UWorld* World = GetWorld();
	if (!World || !World->IsGameWorld()) return;
	// 塔侧指派是真值（存档 GarrisonNpcId 对号重绑后也只落到
	// 塔侧），NPC 职责是执行侧：逐塔核对，缺职责/职责塔不符
	// 补派（读档后 NPC 自动回塔、蓝图/调试直调 AssignGarrison
	// 后 NPC 也会动身）；逐 NPC 核对，有职责但无塔指派他
	// （塔被拆除、指派被外部清、本人改派他塔后旧职责残留）
	// 清职责回作息。死亡 NPC 职责已在死亡时自清、塔侧指派
	// 由塔扫描清，本处跳过死者不重复处理。
	TArray<ALDWatchtower*> Towers;
	for (TActorIterator<ALDWatchtower> It(World); It; ++It)
	{
		if (*It) Towers.Add(*It);
	}
	for (ALDWatchtower* Tower : Towers)
	{
		ALDCampNpcCharacter* Assigned = Tower->GetAssignedGarrison();
		if (Assigned && Assigned->IsAlive()
			&& Assigned->GetGarrisonTower() != Tower)
		{
			Assigned->SetGarrisonDuty(Tower);
		}
	}
	for (TActorIterator<ALDCampNpcCharacter> It(World); It; ++It)
	{
		ALDCampNpcCharacter* Npc = *It;
		if (!Npc || !Npc->HasGarrisonDuty()) continue;
		bool bStillAssigned = false;
		for (ALDWatchtower* Tower : Towers)
		{
			if (Tower->GetAssignedGarrison() == Npc)
			{
				bStillAssigned = true;
				break;
			}
		}
		if (!bStillAssigned)
		{
			Npc->ClearGarrisonDuty();
		}
	}
}

void ULDTouchHUDWidget::EnsureWatchtowerGarrisonPanel()
{
	if (WatchtowerGarrisonPanel) return;
	if (!WidgetTree || !HUDCanvas) return;
	// 程序化拼装（无独立控件类）：底板 + 纵向内容（标题行/
	// 状态行/NPC 滚动列表/底栏三钮），规格与其它面板一致
	// 居中 1400×880（落位在 Open/ApplyLayout），右缘不进
	// 战斗区、下缘不压物品栏，战斗按钮常驻不被遮挡。
	WatchtowerGarrisonPanel = WidgetTree->ConstructWidget<UBorder>(
		UBorder::StaticClass(), TEXT("WatchtowerGarrisonPanel"));
	WatchtowerGarrisonPanel->SetBrushColor(LDUIColors::PanelDarkStrong);
	WatchtowerGarrisonPanel->SetPadding(FMargin(24.f));
	UVerticalBox* Content = WidgetTree->ConstructWidget<UVerticalBox>(
		UVerticalBox::StaticClass(), TEXT("WatchtowerGarrisonContent"));
	WatchtowerGarrisonPanel->SetContent(Content);
	HUDCanvas->AddChildToCanvas(WatchtowerGarrisonPanel.Get());

	auto AddContentRow = [Content](UWidget* Row, bool bFill, float TopPad)
	{
		if (UVerticalBoxSlot* S = Content->AddChildToVerticalBox(Row))
		{
			S->SetSize(FSlateChildSize(
				bFill ? ESlateSizeRule::Fill : ESlateSizeRule::Automatic));
			S->SetPadding(FMargin(0.f, TopPad, 0.f, 0.f));
		}
	};

	// 标题行：瞭望塔驻守 + 关闭钮（关闭也可走底栏，标题行
	// 关闭与其它面板一致，手指好找）
	UHorizontalBox* Header = WidgetTree->ConstructWidget<UHorizontalBox>(
		UHorizontalBox::StaticClass());
	WatchtowerGarrisonTitleText = MakeWatchtowerPanelText(WidgetTree,
		TEXT("瞭望塔驻守"), LDUIColors::PaperText, 44.f);
	if (UHorizontalBoxSlot* S = Header->AddChildToHorizontalBox(
			WatchtowerGarrisonTitleText.Get()))
	{
		S->SetSize(FSlateChildSize(ESlateSizeRule::Fill));
		S->SetVerticalAlignment(VAlign_Center);
	}
	BtnWatchtowerGarrisonClose = MakeWatchtowerPanelButton(WidgetTree,
		TEXT("BtnWatchtowerGarrisonClose"), TEXT("关闭"));
	BtnWatchtowerGarrisonClose->OnClicked.AddUniqueDynamic(this,
		&ULDTouchHUDWidget::HandleWatchtowerGarrisonCloseClicked);
	if (UHorizontalBoxSlot* S = Header->AddChildToHorizontalBox(
			WrapWatchtowerPanelSize(WidgetTree,
				BtnWatchtowerGarrisonClose.Get(), 220.f, 104.f)))
	{
		S->SetSize(FSlateChildSize(ESlateSizeRule::Automatic));
		S->SetPadding(FMargin(12.f, 0.f, 0.f, 0.f));
	}
	AddContentRow(Header, false, 0.f);

	// 状态行：警戒开关/有效半径/驻守人选与生效状态（刷新时填）
	WatchtowerGarrisonStatusText = MakeWatchtowerPanelText(WidgetTree,
		TEXT(""), LDUIColors::AshYellow, 34.f);
	AddContentRow(WatchtowerGarrisonStatusText.Get(), false, 12.f);

	// 存活 NPC 列表（滚动；行由 Refresh 重建，点行指派）
	WatchtowerGarrisonNpcScroll = WidgetTree->ConstructWidget<UScrollBox>(
		UScrollBox::StaticClass(), TEXT("WatchtowerGarrisonNpcScroll"));
	AddContentRow(WatchtowerGarrisonNpcScroll.Get(), true, 12.f);

	// 底栏：警戒启用/停用（原 Interact 切换移入面板）+
	// 撤下驻守，两钮均分
	UHorizontalBox* Footer = WidgetTree->ConstructWidget<UHorizontalBox>(
		UHorizontalBox::StaticClass());
	BtnWatchtowerToggleEnabled = MakeWatchtowerPanelButton(WidgetTree,
		TEXT("BtnWatchtowerToggleEnabled"), TEXT("停用警戒"));
	BtnWatchtowerToggleEnabled->OnClicked.AddUniqueDynamic(this,
		&ULDTouchHUDWidget::HandleWatchtowerToggleEnabledClicked);
	if (UHorizontalBoxSlot* S = Footer->AddChildToHorizontalBox(
			WrapWatchtowerPanelSize(WidgetTree,
				BtnWatchtowerToggleEnabled.Get(), 0.f, 104.f)))
	{
		S->SetSize(FSlateChildSize(ESlateSizeRule::Fill));
		S->SetPadding(FMargin(0.f, 0.f, 12.f, 0.f));
	}
	BtnWatchtowerUnassign = MakeWatchtowerPanelButton(WidgetTree,
		TEXT("BtnWatchtowerUnassign"), TEXT("撤下驻守"));
	BtnWatchtowerUnassign->OnClicked.AddUniqueDynamic(this,
		&ULDTouchHUDWidget::HandleWatchtowerUnassignClicked);
	if (UHorizontalBoxSlot* S = Footer->AddChildToHorizontalBox(
			WrapWatchtowerPanelSize(WidgetTree,
				BtnWatchtowerUnassign.Get(), 0.f, 104.f)))
	{
		S->SetSize(FSlateChildSize(ESlateSizeRule::Fill));
	}
	AddContentRow(Footer, false, 12.f);

	WatchtowerGarrisonPanel->SetVisibility(ESlateVisibility::Collapsed);
	PlaceOnCanvas(WatchtowerGarrisonPanel.Get(),
		FAnchors(0.5f, 0.5f, 0.5f, 0.5f), FVector2D(0.5f, 0.5f),
		FVector2D::ZeroVector, FVector2D(1400.f, 880.f),
		FLDUILayoutSpec::ZDrawer + 10);
}

bool ULDTouchHUDWidget::OpenWatchtowerGarrison(ALDWatchtower* Tower)
{
	if (!Tower) return false;
	// 同塔重复交互（面板已开）：只刷新不关了重开（同快速旅行）
	if (bWatchtowerGarrisonOpen
		&& WatchtowerGarrisonTower.Get() == Tower)
	{
		RefreshWatchtowerGarrisonPanel();
		SyncCodexAnnouncementSuspension();
		return true;
	}
	CloseAllPanels(); // 与十一面板及储物/交易/快速旅行互斥，不叠放
	EnsureWatchtowerGarrisonPanel();
	if (!WatchtowerGarrisonPanel)
	{
		// 面板没建出来：播错误音明确失败，调用方回退旧切换
		if (ULDAudioManager* Audio = ULDAudioManager::Get(this))
		{
			Audio->PlayUIError();
		}
		return false;
	}
	// 补绑本塔委托（自建塔刚生成、补绑定时器还没扫到时，
	// 生效 Toast/状态刷新不漏；AddUnique 去重）
	RefreshWatchtowerBindings();
	WatchtowerGarrisonTower = Tower;
	RefreshWatchtowerGarrisonPanel();
	WatchtowerGarrisonPanel->SetVisibility(
		ESlateVisibility::SelfHitTestInvisible);
	bWatchtowerGarrisonOpen = true;
	SyncCodexAnnouncementSuspension(); // 非图鉴面板打开，挂起图鉴播报
	return true;
}

void ULDTouchHUDWidget::SetWatchtowerGarrisonOpen(bool bOpen)
{
	if (bOpen)
	{
		// 无塔上下文的打开无意义（开面板必须经
		// OpenWatchtowerGarrison 传入塔）：播错误音明确失败
		if (ULDAudioManager* Audio = ULDAudioManager::Get(this))
		{
			Audio->PlayUIError();
		}
		return;
	}
	if (WatchtowerGarrisonPanel)
	{
		WatchtowerGarrisonPanel->SetVisibility(
			ESlateVisibility::Collapsed);
	}
	WatchtowerGarrisonTower.Reset();
	bWatchtowerGarrisonOpen = false;
	SyncCodexAnnouncementSuspension();
}

void ULDTouchHUDWidget::RefreshWatchtowerGarrisonPanel()
{
	if (!WatchtowerGarrisonPanel || !WatchtowerGarrisonNpcScroll
		|| !WidgetTree)
	{
		return;
	}
	ALDWatchtower* Tower = WatchtowerGarrisonTower.Get();
	if (!Tower)
	{
		// 当前塔已销毁（拆除/流式卸载）：收起面板不留空会话
		SetWatchtowerGarrisonOpen(false);
		return;
	}
	if (WatchtowerGarrisonTitleText)
	{
		WatchtowerGarrisonTitleText->SetText(FText::FromString(
			Tower->LocationLabel.IsEmpty()
				? TEXT("瞭望塔驻守")
				: FString::Printf(TEXT("瞭望塔驻守 · %s"),
					*Tower->LocationLabel.ToString())));
	}
	ALDCampNpcCharacter* Assigned = Tower->GetAssignedGarrison();
	if (WatchtowerGarrisonStatusText)
	{
		FString Status;
		if (Tower->IsBroken())
		{
			Status = TEXT("瞭望塔已损坏，修理后恢复警戒");
		}
		else if (!Tower->IsEnabled())
		{
			Status = TEXT("警戒已停用");
		}
		else
		{
			Status = FString::Printf(TEXT("警戒中 · 半径 %d 米"),
				FMath::RoundToInt(Tower->GetEffectiveAlertRadius() / 100.f));
		}
		if (Assigned)
		{
			Status += FString::Printf(TEXT(" · 驻守：%s%s"),
				*WatchtowerNpcDisplayName(Assigned),
				Tower->IsGarrisoned() ? TEXT("（已生效）")
					: TEXT("（前往塔基途中）"));
		}
		else
		{
			Status += Tower->bRequireGarrison
				? TEXT(" · 无人驻守（未警戒）")
				: TEXT(" · 无人驻守（半径减半）");
		}
		WatchtowerGarrisonStatusText->SetText(FText::FromString(Status));
	}
	if (BtnWatchtowerToggleEnabled)
	{
		if (UTextBlock* Label = Cast<UTextBlock>(
				BtnWatchtowerToggleEnabled->GetContent()))
		{
			Label->SetText(FText::FromString(Tower->IsBroken()
				? TEXT("已损坏")
				: (Tower->IsEnabled() ? TEXT("停用警戒")
					: TEXT("启用警戒"))));
		}
	}
	if (BtnWatchtowerUnassign)
	{
		// 无人驻守时撤下钮灰显但保持可点（点按给失败反馈，
		// 同投掷钮无物口径，不用禁用吞事件）
		BtnWatchtowerUnassign->SetBackgroundColor(Assigned
			? LDUIColors::ButtonNormal : LDUIColors::ButtonDisabled);
		BtnWatchtowerUnassign->SetRenderOpacity(Assigned ? 1.f : 0.55f);
	}

	// 存活 NPC 列表重建：核心五人序优先（登记簿核心序）、
	// 其余按 NpcId 序；已死/无 Id 不进列表（无 Id 无法进
	// 存档对号，指派了读档也恢复不了，不给假入口）
	WatchtowerGarrisonNpcScroll->ClearChildren();
	WatchtowerGarrisonRowButtons.Reset();
	WatchtowerGarrisonRowNpcs.Reset();
	TArray<ALDCampNpcCharacter*> AliveNpcs;
	if (UWorld* World = GetWorld())
	{
		for (TActorIterator<ALDCampNpcCharacter> It(World); It; ++It)
		{
			ALDCampNpcCharacter* Npc = *It;
			if (Npc && Npc->IsAlive() && !Npc->NpcId.IsNone())
			{
				AliveNpcs.Add(Npc);
			}
		}
	}
	const TArray<FName> CoreIds =
		ULDCampPopulationComponent::GetCoreNpcIds();
	AliveNpcs.Sort([&CoreIds](ALDCampNpcCharacter* A,
		ALDCampNpcCharacter* B)
	{
		const int32 IndexA = CoreIds.IndexOfByKey(A->NpcId);
		const int32 IndexB = CoreIds.IndexOfByKey(B->NpcId);
		if (IndexA != IndexB)
		{
			if (IndexA == INDEX_NONE) return false;
			if (IndexB == INDEX_NONE) return true;
			return IndexA < IndexB;
		}
		return A->NpcId.LexicalLess(B->NpcId);
	});
	if (AliveNpcs.IsEmpty())
	{
		WatchtowerGarrisonNpcScroll->AddChild(MakeWatchtowerPanelText(
			WidgetTree, TEXT("营地里没有可指派的同伴了。"),
			LDUIColors::MutedText, 34.f));
		return;
	}
	for (ALDCampNpcCharacter* Npc : AliveNpcs)
	{
		FString RowText = WatchtowerNpcDisplayName(Npc);
		if (Npc == Assigned)
		{
			RowText += Tower->IsGarrisoned()
				? TEXT(" · 正在驻守本塔")
				: TEXT(" · 已指派，前往塔基途中");
		}
		else if (ALDWatchtower* OtherTower = Npc->GetGarrisonTower())
		{
			RowText += OtherTower->LocationLabel.IsEmpty()
				? TEXT(" · 正在驻守另一座瞭望塔（点选改派）")
				: FString::Printf(
					TEXT(" · 正在驻守%s瞭望塔（点选改派）"),
					*OtherTower->LocationLabel.ToString());
		}
		else
		{
			RowText += TEXT(" · 点选指派驻守");
		}
		UButton* Row = MakeWatchtowerPanelButton(WidgetTree,
			FName(*FString::Printf(TEXT("BtnWatchtowerGarrisonNpc_%d"),
				WatchtowerGarrisonRowButtons.Num())), RowText);
		if (Npc == Assigned)
		{
			Row->SetBackgroundColor(LDUIColors::ButtonPressed);
		}
		Row->OnClicked.AddUniqueDynamic(this,
			&ULDTouchHUDWidget::HandleWatchtowerGarrisonRowClicked);
		WatchtowerGarrisonRowButtons.Add(Row);
		WatchtowerGarrisonRowNpcs.Add(Npc);
		if (UScrollBoxSlot* S = Cast<UScrollBoxSlot>(
				WatchtowerGarrisonNpcScroll->AddChild(
					WrapWatchtowerPanelSize(WidgetTree, Row, 0.f, 104.f))))
		{
			S->SetPadding(FMargin(0.f, 0.f, 0.f, 10.f));
		}
	}
}

void ULDTouchHUDWidget::HandleWatchtowerGarrisonRowClicked()
{
	// 找出当前被按下的行按钮（口径同快速旅行行）
	int32 ClickedIndex = INDEX_NONE;
	for (int32 i = 0; i < WatchtowerGarrisonRowButtons.Num()
		&& i < WatchtowerGarrisonRowNpcs.Num(); ++i)
	{
		if (WatchtowerGarrisonRowButtons[i]
			&& WatchtowerGarrisonRowButtons[i]->IsPressed())
		{
			ClickedIndex = i;
			break;
		}
	}
	ALDWatchtower* Tower = WatchtowerGarrisonTower.Get();
	if (ClickedIndex == INDEX_NONE || !Tower) return;
	ALDCampNpcCharacter* Npc =
		WatchtowerGarrisonRowNpcs[ClickedIndex].Get();
	if (!Npc || !Npc->IsAlive())
	{
		// 行已陈旧（NPC 刚死亡/销毁）：错误音 + 刷新列表对齐
		if (ULDAudioManager* Audio = ULDAudioManager::Get(this))
		{
			Audio->PlayUIError();
		}
		ShowToast(NSLOCTEXT("LastDawnUI", "WatchtowerGarrisonNpcGone",
			"这位同伴已经不在了"));
		RefreshWatchtowerGarrisonPanel();
		return;
	}
	if (Tower->GetAssignedGarrison() == Npc)
	{
		ShowToast(FText::Format(
			NSLOCTEXT("LastDawnUI", "WatchtowerGarrisonAlready",
				"{0}已经在守这座塔了"),
			FText::FromString(WatchtowerNpcDisplayName(Npc))));
		return;
	}
	// 同一 NPC 原守另一座塔：先撤旧塔指派（塔类不做全局占用
	// 登记，集成方负责，见 Docs/Watchtower.md 集成清单第 6 项）
	if (UWorld* World = GetWorld())
	{
		for (TActorIterator<ALDWatchtower> It(World); It; ++It)
		{
			ALDWatchtower* Other = *It;
			if (Other && Other != Tower
				&& Other->GetAssignedGarrison() == Npc)
			{
				Other->AssignGarrison(nullptr);
			}
		}
	}
	// 换人时旧驻守者职责一并清（新指派覆盖塔侧人选，旧人
	// 回作息；对账也会兜底，这里立即清不等下一拍）
	if (ALDCampNpcCharacter* Previous = Tower->GetAssignedGarrison())
	{
		if (Previous != Npc) Previous->ClearGarrisonDuty();
	}
	if (!Tower->AssignGarrison(Npc) || !Npc->SetGarrisonDuty(Tower))
	{
		if (ULDAudioManager* Audio = ULDAudioManager::Get(this))
		{
			Audio->PlayUIError();
		}
		ShowToast(NSLOCTEXT("LastDawnUI", "WatchtowerGarrisonAssignFailed",
			"指派失败，这位同伴现在守不了塔"));
		RefreshWatchtowerGarrisonPanel();
		return;
	}
	ShowToast(FText::Format(
		NSLOCTEXT("LastDawnUI", "WatchtowerGarrisonAssigned",
			"已指派{0}驻守瞭望塔"),
		FText::FromString(WatchtowerNpcDisplayName(Npc))));
	RefreshWatchtowerGarrisonPanel();
}

void ULDTouchHUDWidget::HandleWatchtowerUnassignClicked()
{
	ALDWatchtower* Tower = WatchtowerGarrisonTower.Get();
	if (!Tower) return;
	ALDCampNpcCharacter* Assigned = Tower->GetAssignedGarrison();
	if (!Assigned)
	{
		if (ULDAudioManager* Audio = ULDAudioManager::Get(this))
		{
			Audio->PlayUIError();
		}
		ShowToast(NSLOCTEXT("LastDawnUI", "WatchtowerGarrisonNone",
			"这座塔现在没人驻守"));
		return;
	}
	const FString Name = WatchtowerNpcDisplayName(Assigned);
	Tower->AssignGarrison(nullptr); // 塔侧清人选并标脏进存档
	Assigned->ClearGarrisonDuty();   // NPC 立即恢复日夜作息
	ShowToast(FText::Format(
		NSLOCTEXT("LastDawnUI", "WatchtowerGarrisonUnassigned",
			"已撤下{0}的驻守"),
		FText::FromString(Name)));
	RefreshWatchtowerGarrisonPanel();
}

void ULDTouchHUDWidget::HandleWatchtowerToggleEnabledClicked()
{
	ALDWatchtower* Tower = WatchtowerGarrisonTower.Get();
	if (!Tower) return;
	if (Tower->IsBroken())
	{
		if (ULDAudioManager* Audio = ULDAudioManager::Get(this))
		{
			Audio->PlayUIError();
		}
		ShowToast(NSLOCTEXT("LastDawnUI", "WatchtowerBrokenHint",
			"瞭望塔已损坏，修理后恢复警戒"));
		return;
	}
	// 原 Interact 切换功能移入面板：显式 SetEnabled（标脏进
	// 存档、停用先解除激活警报，塔侧口径不变）
	Tower->SetEnabled(!Tower->IsEnabled());
	ShowToast(Tower->GetInteractPrompt());
	RefreshWatchtowerGarrisonPanel();
}

void ULDTouchHUDWidget::HandleWatchtowerGarrisonCloseClicked()
{
	SetWatchtowerGarrisonOpen(false);
}

void ULDTouchHUDWidget::RefreshSnareTrapBindings()
{
	UWorld* World = GetWorld();
	if (!World) return;
	BoundSnareTraps.RemoveAll(
		[](const TWeakObjectPtr<ALDSnareTrap>& WeakTrap)
		{
			return !WeakTrap.IsValid();
		});
	for (TActorIterator<ALDSnareTrap> It(World); It; ++It)
	{
		ALDSnareTrap* Trap = *It;
		if (!Trap) continue;
		bool bAlreadyBound = false;
		for (const TWeakObjectPtr<ALDSnareTrap>& WeakTrap : BoundSnareTraps)
		{
			if (WeakTrap.Get() == Trap) { bAlreadyBound = true; break; }
		}
		if (bAlreadyBound) continue;
		Trap->OnTrapTriggered.AddUniqueDynamic(
			this, &ULDTouchHUDWidget::HandleSnareTrapTriggered);
		BoundSnareTraps.Add(Trap);
	}
	EnsureStreamingRebindTimer();
}

void ULDTouchHUDWidget::UnbindSnareTraps()
{
	for (const TWeakObjectPtr<ALDSnareTrap>& WeakTrap : BoundSnareTraps)
	{
		if (ALDSnareTrap* Trap = WeakTrap.Get())
		{
			Trap->OnTrapTriggered.RemoveDynamic(
				this, &ULDTouchHUDWidget::HandleSnareTrapTriggered);
		}
	}
	BoundSnareTraps.Reset();
}

void ULDTouchHUDWidget::HandleSnareTrapTriggered(ALDSnareTrap* /*Trap*/,
	AActor* /*TriggerActor*/, ELDSnareTriggerResult Result)
{
	// Normal 轻提示不弹窗（静默口径）；收获走交互提示。
	switch (Result)
	{
	case ELDSnareTriggerResult::PreyCaptured:
		ShowToast(NSLOCTEXT("LastDawnUI", "SnarePreyCaptured",
			"捕兽陷阱捕获了猎物，去收获吧"));
		break;
	case ELDSnareTriggerResult::PreyEscaped:
		ShowToast(NSLOCTEXT("LastDawnUI", "SnarePreyEscaped",
			"猎物挣脱了捕兽陷阱"));
		break;
	case ELDSnareTriggerResult::InfectedBound:
		ShowToast(NSLOCTEXT("LastDawnUI", "SnareInfectedBound",
			"感染者被捕兽陷阱束缚了"));
		break;
	}
}

void ULDTouchHUDWidget::BindDeathCacheEvents()
{
	if (bDeathCacheEventsBound) return;
	bDeathCacheEventsBound = true;
	ALDDeathCache::OnCacheSpawned().AddUObject(
		this, &ULDTouchHUDWidget::HandleDeathCacheSpawned);
	ALDDeathCache::OnCacheMergedIntoNew().AddUObject(
		this, &ULDTouchHUDWidget::HandleDeathCacheMerged);
	ALDDeathCache::OnCacheExpired().AddUObject(
		this, &ULDTouchHUDWidget::HandleDeathCacheExpired);
}

void ULDTouchHUDWidget::UnbindDeathCacheEvents()
{
	if (!bDeathCacheEventsBound) return;
	bDeathCacheEventsBound = false;
	ALDDeathCache::OnCacheSpawned().RemoveAll(this);
	ALDDeathCache::OnCacheMergedIntoNew().RemoveAll(this);
	ALDDeathCache::OnCacheExpired().RemoveAll(this);
}

void ULDTouchHUDWidget::HandleDeathCacheSpawned(ALDDeathCache* /*Cache*/)
{
	ShowToast(NSLOCTEXT("LastDawnUI", "DeathCacheSpawned",
		"你的遗物掉落在死亡地点，2 天内找回（看指南针/小地图标记）"));
}

void ULDTouchHUDWidget::HandleDeathCacheMerged(ALDDeathCache* /*Cache*/,
	int32 /*MergedKinds*/)
{
	ShowToast(NSLOCTEXT("LastDawnUI", "DeathCacheMerged",
		"旧遗物已并入新的遗物包"));
}

void ULDTouchHUDWidget::HandleDeathCacheExpired(ALDDeathCache* /*Cache*/,
	const TArray<FLDItemStack>& /*LostContents*/)
{
	ShowToast(NSLOCTEXT("LastDawnUI", "DeathCacheExpired",
		"遗物包已消失"));
}

void ULDTouchHUDWidget::RefreshClimbableBindings()
{
	UWorld* World = GetWorld();
	if (!World) return;
	// 先清理失效条目（攀爬物被拆除/流式卸载后弱引用失效），
	// 防数组只增不减（口径同 RefreshTripwireAlarmBindings）。
	BoundClimbables.RemoveAll(
		[](const TWeakObjectPtr<ALDClimbable>& WeakClimbable)
		{
			return !WeakClimbable.IsValid();
		});
	for (TActorIterator<ALDClimbable> It(World); It; ++It)
	{
		ALDClimbable* Climbable = *It;
		if (!Climbable) continue;
		bool bAlreadyBound = false;
		for (const TWeakObjectPtr<ALDClimbable>& WeakClimbable : BoundClimbables)
		{
			if (WeakClimbable.Get() == Climbable) { bAlreadyBound = true; break; }
		}
		if (bAlreadyBound) continue;
		Climbable->OnClimbStaminaExhausted.AddUniqueDynamic(
			this, &ULDTouchHUDWidget::HandleClimbStaminaExhausted);
		BoundClimbables.Add(Climbable);
	}
	// 同绊索：确保流式补绑定时器在跑，流式后生成的攀爬物
	// 周期补绑兜底。
	EnsureStreamingRebindTimer();
}

void ULDTouchHUDWidget::UnbindClimbables()
{
	for (const TWeakObjectPtr<ALDClimbable>& WeakClimbable : BoundClimbables)
	{
		if (ALDClimbable* Climbable = WeakClimbable.Get())
		{
			Climbable->OnClimbStaminaExhausted.RemoveDynamic(
				this, &ULDTouchHUDWidget::HandleClimbStaminaExhausted);
		}
	}
	BoundClimbables.Reset();
}

void ULDTouchHUDWidget::HandleClimbStaminaExhausted(
	ALDClimbable* /*Climbable*/, AActor* /*Climber*/)
{
	// 体力耗尽脱离前广播：只上普通 Toast 说明脱离原因，
	// 不调 StopClimbing（脱离由攀爬物广播后自身完成，
	// 回调内重入会打架）。不弹窗、不打断操作。
	ShowToast(FText::FromString(TEXT("体力耗尽，脱离攀爬")));
}

void ULDTouchHUDWidget::BindDayNight(ALDDayNightCycle* InDayNight)
{
	DayNight = InDayNight;
	CachedDayMinute = -1;
	PollDirtyState(true);
}

void ULDTouchHUDWidget::ApplySafeAreaInsets(FMargin InInsets)
{
	SafeAreaInsets = InInsets;
	ApplyLayout(LDUILayout::SpecForAspect(CachedAspect > 0.f ? CachedAspect : LDUILayout::DesignAspect));
}

void ULDTouchHUDWidget::SetHotbarSlots(const TArray<FLDHotbarSlotData>& InSlots)
{
	if (Hotbar)
	{
		Hotbar->SetSlots(InSlots);
	}
}

int32 ULDTouchHUDWidget::GetSelectedHotbarIndex() const
{
	// 背包是选中格的权威（键鼠 1-8/触屏点选都落 SelectHotbar）；
	// 未绑背包时回退快捷栏控件自身选中态。
	if (const ULDInventoryComponent* Inventory = BoundInventory.Get())
	{
		return Inventory->GetSelectedHotbar();
	}
	return Hotbar ? Hotbar->GetSelectedIndex() : 0;
}

void ULDTouchHUDWidget::BindInventoryComponent(ULDInventoryComponent* InInventory)
{
	if (BoundInventory.Get() != InInventory)
	{
		UnbindInventoryComponent();
		if (InInventory)
		{
			InInventory->OnInventoryChanged.AddUniqueDynamic(
				this, &ULDTouchHUDWidget::HandleInventoryChanged);
			InInventory->OnHotbarChanged.AddUniqueDynamic(
				this, &ULDTouchHUDWidget::HandleInventoryHotbarChanged);
		}
		BoundInventory = InInventory;
	}
	// 腐败标色接线：绑背包拥有者的食物腐败组件档位委托（与背包
	// 同绑同解；换 Pawn 时 UnbindInventoryComponent 已解旧）。
	// 同一背包重复绑定也走这里补绑（AddUnique 防重复），覆盖
	// 首次绑定时组件尚不存在的顺序。
	ULDFoodSpoilageComponent* NewSpoilage = nullptr;
	if (InInventory && InInventory->GetOwner())
	{
		NewSpoilage = InInventory->GetOwner()
			->FindComponentByClass<ULDFoodSpoilageComponent>();
	}
	if (BoundFoodSpoilage.Get() != NewSpoilage)
	{
		if (ULDFoodSpoilageComponent* Old = BoundFoodSpoilage.Get())
		{
			Old->OnFreshnessBandChanged.RemoveDynamic(
				this, &ULDTouchHUDWidget::HandleFreshnessBandChanged);
		}
		BoundFoodSpoilage = NewSpoilage;
	}
	if (NewSpoilage)
	{
		NewSpoilage->OnFreshnessBandChanged.AddUniqueDynamic(
			this, &ULDTouchHUDWidget::HandleFreshnessBandChanged);
	}
	// 绑定即刷一次：覆盖先读档/先装物品后绑 HUD 的顺序
	// （读档 ImportState 本身也广播，重复刷有逐格脏比较兜底）。
	RefreshHotbarFromInventory();
	// 投掷钮计数同口径绑定即刷（换玩家/解绑时计数归零置灰，
	// 不残留旧 Pawn 数量；构造前绑定时钮尚不存在、内部跳过，
	// NativeConstruct 的 PollDirtyState(true) 补刷）。
	RefreshThrowableButtons(true);
	// 照明弹钮计数同口径绑定即刷（换玩家/解绑归零置灰）。
	RefreshFlareButton(true);
	// 锈铃罐钮计数同口径绑定即刷。
	RefreshNoiseDecoyButton(true);
}

void ULDTouchHUDWidget::UnbindInventoryComponent()
{
	if (ULDInventoryComponent* Inventory = BoundInventory.Get())
	{
		Inventory->OnInventoryChanged.RemoveDynamic(
			this, &ULDTouchHUDWidget::HandleInventoryChanged);
		Inventory->OnHotbarChanged.RemoveDynamic(
			this, &ULDTouchHUDWidget::HandleInventoryHotbarChanged);
	}
	BoundInventory.Reset();
	if (ULDFoodSpoilageComponent* Spoilage = BoundFoodSpoilage.Get())
	{
		Spoilage->OnFreshnessBandChanged.RemoveDynamic(
			this, &ULDTouchHUDWidget::HandleFreshnessBandChanged);
	}
	BoundFoodSpoilage.Reset();
}

void ULDTouchHUDWidget::HandleFreshnessBandChanged(AActor* Container,
	int32 /*SlotIndex*/, FName /*ItemId*/,
	ELDFoodFreshnessBand /*OldBand*/, ELDFoodFreshnessBand /*NewBand*/)
{
	if (Container) return; // 储物箱档位变化不刷快捷栏
	RefreshHotbarFromInventory();
}

void ULDTouchHUDWidget::RefreshHotbarFromInventory()
{
	if (!Hotbar)
	{
		return; // 构造前绑定：NativeConstruct 补绑时再刷
	}
	ULDInventoryComponent* Inventory = BoundInventory.Get();
	if (!Inventory)
	{
		// 解绑/换玩家空档：清空格子+选中框回首格，防旧 Pawn 残留。
		Hotbar->SetSlots(TArray<FLDHotbarSlotData>());
		bSyncingHotbarSelection = true;
		Hotbar->SelectSlot(0);
		bSyncingHotbarSelection = false;
		return;
	}
	// 逐格喂数据：格数以快捷栏控件为准（默认 8，与背包
	// HotbarCount 同口径；越界格 GetHotbarStack 返回空格）。
	ULDFoodSpoilageComponent* Spoilage = BoundFoodSpoilage.Get();
	TArray<FLDHotbarSlotData> SlotData;
	SlotData.Reserve(Hotbar->SlotCount);
	for (int32 i = 0; i < Hotbar->SlotCount; ++i)
	{
		const FLDItemStack Stack = Inventory->GetHotbarStack(i);
		FLDHotbarSlotData Data;
		if (!Stack.IsEmpty())
		{
			Data.ItemId = Stack.ItemId;
			Data.Count = Stack.Count;
			const FLDItemDef* Def = LDItems::FindDef(Stack.ItemId, Inventory->ItemTable);
			Data.DisplayName = (Def && !Def->DisplayName.IsEmpty())
				? Def->DisplayName
				: FText::FromName(Stack.ItemId);
			// 图标资产未导入时 ResolveIcon 返回 nullptr，格子只显
			// 名称/数量（与背包格回退分类色块同口径，不假装有图）。
			Data.Icon = LDItems::ResolveIcon(Stack.ItemId, Inventory->ItemTable);
			// 食物腐败小字（口径同背包格标色）：按绑定背包格查
			// 新鲜度档位，不新鲜病黄、腐败锈橙；新鲜/非易腐/无
			// 新鲜度数据（未绑格、组件缺席）不标色，标签留空。
			const int32 BoundSlot = Inventory->GetHotbarBoundSlot(i);
			if (Spoilage && BoundSlot >= 0)
			{
				const ELDFoodFreshnessBand Band = Spoilage->GetSlotBand(BoundSlot);
				if (Band == ELDFoodFreshnessBand::Stale)
				{
					Data.FreshnessLabel = FText::FromString(TEXT("不新鲜"));
					Data.FreshnessColor = LDUIColors::InfectionMild;
				}
				else if (Band == ELDFoodFreshnessBand::Spoiled)
				{
					Data.FreshnessLabel = FText::FromString(TEXT("腐败"));
					Data.FreshnessColor = LDUIColors::RustAccent;
				}
			}
		}
		SlotData.Add(Data);
	}
	Hotbar->SetSlots(SlotData);
	// 选中框与背包选中格同步（键鼠 1-8 走 SelectHotbar 后靠这里
	// 跟随）；同步期间抑制点选逻辑，防 SelectSlot 广播回环。
	bSyncingHotbarSelection = true;
	Hotbar->SelectSlot(Inventory->GetSelectedHotbar());
	bSyncingHotbarSelection = false;
}

void ULDTouchHUDWidget::HandleInventoryChanged()
{
	RefreshHotbarFromInventory();
	// 投掷钮计数事件驱动刷新（制作/拾取/投掷扣物都走背包
	// 广播；计数没变时内部脏比较跳过，不重复 SetText）。
	RefreshThrowableButtons();
	// 照明弹钮计数同口径事件驱动刷新（制作/拾取/发射扣物）。
	RefreshFlareButton();
	// 锈铃罐钮计数同口径事件驱动刷新（制作/拾取/投掷扣物）。
	RefreshNoiseDecoyButton();
}

void ULDTouchHUDWidget::RefreshThrowableButtons(bool bForce)
{
	if (!BtnThrowMolotov && !BtnThrowPipeBomb)
	{
		return; // 构造前绑定：NativeConstruct 补刷
	}
	ALDPlayerCharacter* P = Player.Get();
	ULDCombatComponent* Combat = P
		? (P->Combat ? P->Combat
			: P->FindComponentByClass<ULDCombatComponent>())
		: nullptr;
	const int32 MolotovCount = Combat
		? Combat->GetThrowableCount(ELDThrowableKind::Molotov) : 0;
	const int32 PipeBombCount = Combat
		? Combat->GetThrowableCount(ELDThrowableKind::PipeBomb) : 0;
	const float CooldownRemaining = Combat
		? Combat->GetThrowCooldownRemaining() : 0.f;
	const bool bCooling = CooldownRemaining > 0.f;
	// 冷却罩比例每拍喂（钮内 1% 脏比较；WBP 无 CooldownBar
	// 时为空操作，C++ 兜底视觉靠下方置灰）。比例按战斗组件
	// 冷却总时长算，蓝图改 ThrowCooldownSeconds 即跟随。
	const float CooldownTotal = Combat ? Combat->ThrowCooldownSeconds : 0.f;
	const float CooldownRatio = (bCooling && CooldownTotal > 0.f)
		? FMath::Clamp(1.f - CooldownRemaining / CooldownTotal, 0.f, 1.f)
		: 1.f;
	if (BtnThrowMolotov) BtnThrowMolotov->SetCooldownRatio(CooldownRatio);
	if (BtnThrowPipeBomb) BtnThrowPipeBomb->SetCooldownRatio(CooldownRatio);
	if (!bForce && MolotovCount == CachedMolotovCount
		&& PipeBombCount == CachedPipeBombCount
		&& bCooling == bThrowableCooldownShown)
	{
		return; // 计数/冷却态没变：标签与置灰零重绘
	}
	CachedMolotovCount = MolotovCount;
	CachedPipeBombCount = PipeBombCount;
	bThrowableCooldownShown = bCooling;
	// 无物/冷却置灰不隐藏、钮保持可点（不用 SetButtonEnabled
	// (false)：禁用后点按无事件，给不了 PlayUIError 失败
	// 反馈；置灰靠 RenderOpacity，点按失败走 Toast 报原因）。
	if (BtnThrowMolotov)
	{
		BtnThrowMolotov->SetActionAndLabel(ELDCombatAction::ThrowMolotov,
			FText::Format(NSLOCTEXT("LastDawnUI", "ThrowMolotovCount", "燃烧瓶×{0}"),
				FText::AsNumber(MolotovCount)));
		BtnThrowMolotov->SetRenderOpacity(
			(MolotovCount > 0 && !bCooling) ? 1.f : 0.45f);
	}
	if (BtnThrowPipeBomb)
	{
		BtnThrowPipeBomb->SetActionAndLabel(ELDCombatAction::ThrowPipeBomb,
			FText::Format(NSLOCTEXT("LastDawnUI", "ThrowPipeBombCount", "手雷×{0}"),
				FText::AsNumber(PipeBombCount)));
		BtnThrowPipeBomb->SetRenderOpacity(
			(PipeBombCount > 0 && !bCooling) ? 1.f : 0.45f);
	}
}

void ULDTouchHUDWidget::TryThrowThrowableFromHUD(bool bPipeBomb)
{
	const ELDThrowableKind Kind = bPipeBomb
		? ELDThrowableKind::PipeBomb : ELDThrowableKind::Molotov;
	auto ShowFailure = [this](const TCHAR* Text)
	{
		// 失败反馈同加油/维修口径：PlayUIError + Toast 报原因，
		// 不假成功（钮面计数不变即未扣物）。
		if (ULDAudioManager* Audio = ULDAudioManager::Get(this))
		{
			Audio->PlayUIError();
		}
		ShowToast(FText::FromString(Text));
	};
	ALDPlayerCharacter* P = Player.Get();
	// 骑乘禁投掷（见 Docs/Motorcycle.md 集成点 5）：触屏投掷钮
	// 直调战斗组件、绕过主角键鼠投掷守卫，入口先查骑乘，拒绝
	// 只给节流反馈，不扣物、不起冷却（也不报无物/冷却误导）。
	if (P && P->IsRidingMotorcycle())
	{
		P->ShowRidingAttackBlockedFeedback();
		return;
	}
	// 滑索禁投掷（同骑乘口径）：滑行中双手抓吊带，拒绝只给
	// 节流反馈，不扣物、不起冷却
	if (P && P->IsZiplining())
	{
		P->ShowZiplineAttackBlockedFeedback();
		return;
	}
	ULDCombatComponent* Combat = P
		? (P->Combat ? P->Combat
			: P->FindComponentByClass<ULDCombatComponent>())
		: nullptr;
	if (!Combat)
	{
		ShowFailure(TEXT("现在无法投掷"));
		return;
	}
	// 先判无物再判冷却：两者皆成立时报无物（更可行动的原因）。
	// 判定与 TryThrowThrowable 内部守卫同源（计数/冷却都读
	// 战斗组件），此处只为分清失败文案，不另扣物。
	if (Combat->GetThrowableCount(Kind) <= 0)
	{
		ShowFailure(bPipeBomb
			? TEXT("没有土制手雷：去工作台制作")
			: TEXT("没有燃烧瓶：随身制作或搜刮"));
		RefreshThrowableButtons(true);
		return;
	}
	if (Combat->GetThrowCooldownRemaining() > 0.f)
	{
		ShowFailure(TEXT("投掷冷却中，稍等一下"));
		RefreshThrowableButtons(true);
		return;
	}
	if (!Combat->TryThrowThrowable(Kind))
	{
		// 计数/冷却已过仍失败只剩生成失败（战斗组件不扣物）。
		ShowFailure(TEXT("投掷失败，未消耗物品"));
	}
	// 成功扣物经 OnInventoryChanged 已刷计数；此处强制再刷
	// 一次对齐刚起的冷却置灰（扣物广播时冷却可能尚未登记）。
	RefreshThrowableButtons(true);
}

void ULDTouchHUDWidget::RefreshFlareButton(bool bForce)
{
	if (!BtnLaunchFlare)
	{
		return; // 构造前绑定：NativeConstruct 补刷
	}
	ALDPlayerCharacter* P = Player.Get();
	ULDCombatComponent* Combat = P
		? (P->Combat ? P->Combat
			: P->FindComponentByClass<ULDCombatComponent>())
		: nullptr;
	const int32 FlareCount = Combat ? Combat->GetFlareCount() : 0;
	const float CooldownRemaining = Combat
		? Combat->GetFlareCooldownRemaining() : 0.f;
	const bool bCooling = CooldownRemaining > 0.f;
	const bool bAtCap = Combat
		&& Combat->GetActiveFlareCount() >= FMath::Max(1, Combat->MaxActiveFlares);
	// 冷却罩比例每拍喂（口径同投掷钮，钮内脏比较）。
	const float CooldownTotal = Combat ? Combat->FlareCooldownSeconds : 0.f;
	const float CooldownRatio = (bCooling && CooldownTotal > 0.f)
		? FMath::Clamp(1.f - CooldownRemaining / CooldownTotal, 0.f, 1.f)
		: 1.f;
	BtnLaunchFlare->SetCooldownRatio(CooldownRatio);
	const bool bDimmed = FlareCount <= 0 || bCooling || bAtCap;
	if (!bForce && FlareCount == CachedFlareCount
		&& bDimmed == bFlareDimmedShown)
	{
		return; // 计数/置灰态没变：标签与置灰零重绘
	}
	CachedFlareCount = FlareCount;
	bFlareDimmedShown = bDimmed;
	// 无物/冷却/达上限置灰不隐藏、钮保持可点（同投掷钮
	// 口径：不用 SetButtonEnabled(false)，点按失败给
	// PlayUIError + Toast 原因）。
	BtnLaunchFlare->SetActionAndLabel(ELDCombatAction::LaunchFlare,
		FText::Format(NSLOCTEXT("LastDawnUI", "LaunchFlareCount", "照明弹×{0}"),
			FText::AsNumber(FlareCount)));
	BtnLaunchFlare->SetRenderOpacity(bDimmed ? 0.45f : 1.f);
}

void ULDTouchHUDWidget::TryLaunchFlareFromHUD()
{
	auto ShowFailure = [this](const TCHAR* Text)
	{
		// 失败反馈同投掷钮口径：PlayUIError + Toast 报原因，
		// 不假成功（钮面计数不变即未扣物）。
		if (ULDAudioManager* Audio = ULDAudioManager::Get(this))
		{
			Audio->PlayUIError();
		}
		ShowToast(FText::FromString(Text));
	};
	ALDPlayerCharacter* P = Player.Get();
	ULDCombatComponent* Combat = P
		? (P->Combat ? P->Combat
			: P->FindComponentByClass<ULDCombatComponent>())
		: nullptr;
	if (!Combat)
	{
		ShowFailure(TEXT("现在无法发射照明弹"));
		return;
	}
	// 先判无物、再判冷却、再判上限：报更可行动的原因。
	// 判定与 TryLaunchFlare 内部守卫同源，此处只分文案。
	if (Combat->GetFlareCount() <= 0)
	{
		ShowFailure(TEXT("没有照明弹：去工作台制作"));
		RefreshFlareButton(true);
		return;
	}
	if (Combat->GetFlareCooldownRemaining() > 0.f)
	{
		ShowFailure(TEXT("照明弹冷却中，稍等一下"));
		RefreshFlareButton(true);
		return;
	}
	if (Combat->GetActiveFlareCount() >= FMath::Max(1, Combat->MaxActiveFlares))
	{
		ShowFailure(TEXT("已有照明弹在燃烧，等它熄灭再发"));
		RefreshFlareButton(true);
		return;
	}
	if (!Combat->TryLaunchFlare())
	{
		// 计数/冷却/上限已过仍失败只剩生成/扣物失败
		// （战斗组件不扣物）。
		ShowFailure(TEXT("发射失败，未消耗照明弹"));
	}
	// 成功扣物经 OnInventoryChanged 已刷计数；此处强制再刷
	// 一次对齐刚起的冷却/上限置灰。
	RefreshFlareButton(true);
}

void ULDTouchHUDWidget::RefreshNoiseDecoyButton(bool bForce)
{
	if (!BtnThrowNoiseDecoy)
	{
		return; // 构造前绑定：NativeConstruct 补刷
	}
	ALDPlayerCharacter* P = Player.Get();
	ULDCombatComponent* Combat = P
		? (P->Combat ? P->Combat
			: P->FindComponentByClass<ULDCombatComponent>())
		: nullptr;
	const int32 DecoyCount = Combat ? Combat->GetNoiseDecoyCount() : 0;
	const float CooldownRemaining = Combat
		? Combat->GetNoiseDecoyCooldownRemaining() : 0.f;
	const bool bCooling = CooldownRemaining > 0.f;
	const bool bAtCap = Combat
		&& Combat->GetActiveNoiseDecoyCount() >= FMath::Max(1, Combat->MaxActiveNoiseDecoys);
	// 冷却罩比例每拍喂（口径同照明弹钮，钮内脏比较）。
	const float CooldownTotal = Combat ? Combat->NoiseDecoyCooldownSeconds : 0.f;
	const float CooldownRatio = (bCooling && CooldownTotal > 0.f)
		? FMath::Clamp(1.f - CooldownRemaining / CooldownTotal, 0.f, 1.f)
		: 1.f;
	BtnThrowNoiseDecoy->SetCooldownRatio(CooldownRatio);
	const bool bDimmed = DecoyCount <= 0 || bCooling || bAtCap;
	if (!bForce && DecoyCount == CachedNoiseDecoyCount
		&& bDimmed == bNoiseDecoyDimmedShown)
	{
		return; // 计数/置灰态没变：标签与置灰零重绘
	}
	CachedNoiseDecoyCount = DecoyCount;
	bNoiseDecoyDimmedShown = bDimmed;
	// 无物/冷却/达上限置灰不隐藏、钮保持可点（同照明弹钮
	// 口径：不用 SetButtonEnabled(false)，点按失败给
	// PlayUIError + Toast 原因）。
	BtnThrowNoiseDecoy->SetActionAndLabel(ELDCombatAction::ThrowNoiseDecoy,
		FText::Format(NSLOCTEXT("LastDawnUI", "ThrowNoiseDecoyCount", "锈铃罐×{0}"),
			FText::AsNumber(DecoyCount)));
	BtnThrowNoiseDecoy->SetRenderOpacity(bDimmed ? 0.45f : 1.f);
}

void ULDTouchHUDWidget::TryThrowNoiseDecoyFromHUD()
{
	auto ShowFailure = [this](const TCHAR* Text)
	{
		// 失败反馈同照明弹钮口径：PlayUIError + Toast 报
		// 原因，不假成功（钮面计数不变即未扣物）。
		if (ULDAudioManager* Audio = ULDAudioManager::Get(this))
		{
			Audio->PlayUIError();
		}
		ShowToast(FText::FromString(Text));
	};
	ALDPlayerCharacter* P = Player.Get();
	// 骑乘禁投（对齐投掷钮）：触屏钮直调战斗组件、绕过
	// 主角键鼠守卫，入口先查骑乘，拒绝只给节流反馈，
	// 不扣物、不起冷却（也不报无物/冷却误导）。
	if (P && P->IsRidingMotorcycle())
	{
		P->ShowRidingAttackBlockedFeedback();
		return;
	}
	// 滑索禁投掷（同骑乘口径）：滑行中双手抓吊带，拒绝只给
	// 节流反馈，不扣物、不起冷却
	if (P && P->IsZiplining())
	{
		P->ShowZiplineAttackBlockedFeedback();
		return;
	}
	ULDCombatComponent* Combat = P
		? (P->Combat ? P->Combat
			: P->FindComponentByClass<ULDCombatComponent>())
		: nullptr;
	if (!Combat)
	{
		ShowFailure(TEXT("现在无法投掷锈铃罐"));
		return;
	}
	// 先判无物、再判冷却、再判上限：报更可行动的原因。
	// 判定与 TryThrowNoiseDecoy 内部守卫同源，此处只分文案。
	if (Combat->GetNoiseDecoyCount() <= 0)
	{
		ShowFailure(TEXT("没有锈铃罐：随身制作（废铁+纤维）"));
		RefreshNoiseDecoyButton(true);
		return;
	}
	if (Combat->GetNoiseDecoyCooldownRemaining() > 0.f)
	{
		ShowFailure(TEXT("锈铃罐冷却中，稍等一下"));
		RefreshNoiseDecoyButton(true);
		return;
	}
	if (Combat->GetActiveNoiseDecoyCount() >= FMath::Max(1, Combat->MaxActiveNoiseDecoys))
	{
		ShowFailure(TEXT("已有锈铃罐在响，等它哑火再扔"));
		RefreshNoiseDecoyButton(true);
		return;
	}
	if (!Combat->TryThrowNoiseDecoy())
	{
		// 计数/冷却/上限已过仍失败只剩生成/扣物失败
		// （战斗组件不扣物）。
		ShowFailure(TEXT("投掷失败，未消耗锈铃罐"));
	}
	// 成功扣物经 OnInventoryChanged 已刷计数；此处强制再刷
	// 一次对齐刚起的冷却/上限置灰。
	RefreshNoiseDecoyButton(true);
}

void ULDTouchHUDWidget::HandleInventoryHotbarChanged(int32 /*SelectedIndex*/)
{
	// 参数是广播时的选中格；绑定交换（SwapHotbarBindings/BindHotbar）
	// 也走此委托且选中格不变，统一全量回刷读背包当前真值。
	RefreshHotbarFromInventory();
}

void ULDTouchHUDWidget::SetAiming(bool bInAiming)
{
	if (bAiming == bInAiming) return;
	bAiming = bInAiming;
	if (bAiming)
	{
		// 首次开镜才懒创建瞄准镜层（仿 Toast）；骑乘时不
		// 转发开镜（骑乘独立相机不归镜面管，普通准星照常）。
		EnsureScopeOverlay();
	}
	if (ScopeOverlay)
	{
		ScopeOverlay->SetAiming(bAiming && !MountedMotorcycle.IsValid());
	}
	SyncCrosshairVisibility();
	OnAimChanged.Broadcast(bAiming);
}

void ULDTouchHUDWidget::EnsureScopeOverlay()
{
	if (!ScopeOverlay)
	{
		ScopeOverlay = CreateHUDChild<ULDScopeWidget>(this);
		if (!ScopeOverlay) return;
		if (HUDCanvas && !ScopeOverlay->Slot)
		{
			HUDCanvas->AddChildToCanvas(ScopeOverlay.Get());
		}
	}
	// 预绑/懒创建共用：绑显隐回调（AddUnique 去重）+ 当前
	// 玩家 + 全屏落位 + 流程层挂起对齐。
	ScopeOverlay->OnScopeActiveChanged.AddUniqueDynamic(
		this, &ULDTouchHUDWidget::HandleScopeActiveChanged);
	ScopeOverlay->BindToPlayer(Player.Get());
	PlaceScopeOverlay();
	ScopeOverlay->SetSuspended(IsGameFlowOpen());
}

void ULDTouchHUDWidget::PlaceScopeOverlay()
{
	if (!ScopeOverlay) return;
	if (UCanvasPanelSlot* Slot = Cast<UCanvasPanelSlot>(ScopeOverlay->Slot.Get()))
	{
		Slot->SetAnchors(FAnchors(0.f, 0.f, 1.f, 1.f));
		Slot->SetOffsets(FMargin(0.f));
		// 遮罩在视角区/摇杆之上，生存条/指南针/Toast/Boss
		// 血条/底中物品栏/右下战斗常驻钮全部在其上可见可点。
		Slot->SetZOrder(FLDUILayoutSpec::ZJoystick + 1);
	}
}

void ULDTouchHUDWidget::SyncCrosshairVisibility()
{
	if (!Crosshair) return;
	ALDPlayerCharacter* P = Player.Get();
	const bool bAlive = P && P->Survival && P->Survival->IsAlive();
	const bool bScopeActive = ScopeOverlay && ScopeOverlay->IsScopeActive();
	Crosshair->SetVisibility((bAiming && bAlive && !bScopeActive)
		? ESlateVisibility::HitTestInvisible
		: ESlateVisibility::Collapsed);
}

void ULDTouchHUDWidget::HandleScopeActiveChanged(bool bScopeActive)
{
	// 进镜清疾跑：开镜期疾跑钮改作屏息（HandleButtonPressed
	// 拦截），先按住的疾跑不延续到镜内扣体力。
	if (bScopeActive)
	{
		if (ALDPlayerCharacter* P = Player.Get())
		{
			P->SetSprinting(false);
		}
	}
	SyncCrosshairVisibility();
}

void ULDTouchHUDWidget::RepeatAttack()
{
	if (BtnAttack && BtnAttack->IsHeld())
	{
		if (ALDPlayerCharacter* P = Player.Get())
		{
			P->Attack();
		}
	}
}

void ULDTouchHUDWidget::BindStealthComponent(ULDStealthComponent* InStealth)
{
	if (BoundStealth.Get() != InStealth)
	{
		UnbindStealthComponent();
		if (InStealth)
		{
			InStealth->OnCrouchChanged.AddUniqueDynamic(
				this, &ULDTouchHUDWidget::HandleCrouchChanged);
		}
		BoundStealth = InStealth;
	}
	RefreshCrouchButton(true);
}

void ULDTouchHUDWidget::UnbindStealthComponent()
{
	if (ULDStealthComponent* Old = BoundStealth.Get())
	{
		Old->OnCrouchChanged.RemoveDynamic(
			this, &ULDTouchHUDWidget::HandleCrouchChanged);
	}
	BoundStealth.Reset();
}

void ULDTouchHUDWidget::RefreshCrouchButton(bool bForce)
{
	if (!BtnCrouch)
	{
		return;
	}
	ALDPlayerCharacter* P = Player.Get();
	const bool bCrouching = P && P->IsCrouching();
	const int32 State = bCrouching ? 1 : 0;
	if (!bForce && State == CachedCrouchButtonState)
	{
		return;
	}
	CachedCrouchButtonState = State;
	// 单独绑定不经通用分发（见头文件类注释蹲伏钮段）；
	// 蹲伏中钮面提亮一档与站立区分，不闪烁不弹窗。
	BtnCrouch->SetActionAndLabel(ELDCombatAction::Crouch,
		FText::FromString(bCrouching ? TEXT("蹲伏中") : TEXT("蹲伏")));
	BtnCrouch->SetRenderOpacity(bCrouching ? 1.f : 0.85f);
}

void ULDTouchHUDWidget::HandleCrouchChanged(bool /*bCrouching*/)
{
	RefreshCrouchButton(true);
}

void ULDTouchHUDWidget::HandleCrouchButtonPressed(ELDCombatAction /*Action*/)
{
	ALDPlayerCharacter* P = Player.Get();
	if (!P || MountedMotorcycle.IsValid())
	{
		return; // 骑乘中忽略蹲伏钮（主角侧亦有 MOVE_None 守卫）
	}
	// 暂停/死亡时流程层全屏覆盖拦截触摸、面板打开不压
	// 战斗区，与其它战斗钮同显隐口径，此处不另设守卫。
	if (!P->ToggleCrouch())
	{
		// 站起被头顶遮挡/攀爬中蹲伏会失败：错误音 + Toast
		// 说明具体原因，钮面保持原状不假成功。
		if (ULDAudioManager* Audio = ULDAudioManager::Get(this))
		{
			Audio->PlayUIError();
		}
		ShowToast(FText::FromString(P->IsClimbing()
			? TEXT("攀爬中不能蹲伏") : TEXT("上方有遮挡，站不起来")));
	}
	RefreshCrouchButton(true);
}

void ULDTouchHUDWidget::BindClimbPlayer(ALDPlayerCharacter* InPlayer)
{
	if (BoundClimbPlayer.Get() != InPlayer)
	{
		UnbindClimbPlayer();
		if (InPlayer)
		{
			InPlayer->OnClimbStateChanged.AddUniqueDynamic(
				this, &ULDTouchHUDWidget::HandleClimbStateChanged);
		}
		BoundClimbPlayer = InPlayer;
	}
	RefreshClimbButton(true);
}

void ULDTouchHUDWidget::UnbindClimbPlayer()
{
	if (ALDPlayerCharacter* Old = BoundClimbPlayer.Get())
	{
		Old->OnClimbStateChanged.RemoveDynamic(
			this, &ULDTouchHUDWidget::HandleClimbStateChanged);
	}
	BoundClimbPlayer.Reset();
}

void ULDTouchHUDWidget::RefreshClimbButton(bool bForce)
{
	if (!BtnClimb)
	{
		return; // 构造前绑定：NativeConstruct 补刷
	}
	ALDPlayerCharacter* P = Player.Get();
	// 0 无可攀爬置灰不隐藏（同投掷钮无物口径，钮保持可点
	// 给失败反馈）；1 走近可攀爬高亮；2 攀爬中「脱离」
	const int32 State = (P && P->IsClimbing()) ? 2
		: (P && P->CanClimb()) ? 1 : 0;
	if (!bForce && State == CachedClimbButtonState)
	{
		return;
	}
	CachedClimbButtonState = State;
	BtnClimb->SetActionAndLabel(ELDCombatAction::Climb,
		FText::FromString(State == 2 ? TEXT("脱离") : TEXT("攀爬")));
	BtnClimb->SetRenderOpacity(State == 0 ? 0.45f : 1.f);
}

void ULDTouchHUDWidget::HandleClimbStateChanged(
	bool /*bClimbing*/, bool /*bCanClimb*/)
{
	RefreshClimbButton(true);
}

void ULDTouchHUDWidget::HandleClimbButtonPressed(ELDCombatAction /*Action*/)
{
	ALDPlayerCharacter* P = Player.Get();
	if (!P || MountedMotorcycle.IsValid())
	{
		return; // 骑乘中忽略攀爬钮（主角侧亦有 MOVE_None 守卫）
	}
	const bool bWasClimbing = P->IsClimbing();
	if (!P->TryToggleClimb())
	{
		if (ULDAudioManager* Audio = ULDAudioManager::Get(this))
		{
			Audio->PlayUIError();
		}
		ShowToast(FText::FromString(TEXT("附近没有可攀爬的梯子/墙面")));
	}
	else if (!bWasClimbing)
	{
		// 上梯成功提示操作（摇杆上下升降、顶部自动翻越、
		// 跳跃蹬离）；脱离成功不弹 Toast 防刷屏
		ShowToast(FText::FromString(
			TEXT("攀爬中：摇杆上下，顶部翻越，跳跃脱离")));
	}
	RefreshClimbButton(true);
}

void ULDTouchHUDWidget::BindCombatComponent(ULDCombatComponent* InCombat)
{
	if (BoundCombat.Get() != InCombat)
	{
		UnbindCombatComponent();
		if (InCombat)
		{
			InCombat->OnWeaponEquipped.AddUniqueDynamic(
				this, &ULDTouchHUDWidget::HandleWeaponEquipped);
			// 快速旅行真战斗守卫出手记时（与切枪同绑同解）
			InCombat->OnAttackPerformed.AddUniqueDynamic(
				this, &ULDTouchHUDWidget::HandlePlayerAttackPerformedForTravelGuard);
		}
		BoundCombat = InCombat;
	}
	// 当前武器耐久条同绑：换战斗组件/换玩家时按新当前
	// 武器换绑耐久委托并强制刷（同组件重复绑定也对齐
	// 一次，覆盖构造前绑定时条尚不存在的补刷）。
	BindCurrentWeaponDurability();
	RefreshSwitchWeaponButton(true);
}

void ULDTouchHUDWidget::UnbindCombatComponent()
{
	if (ULDCombatComponent* Old = BoundCombat.Get())
	{
		Old->OnWeaponEquipped.RemoveDynamic(
			this, &ULDTouchHUDWidget::HandleWeaponEquipped);
		Old->OnAttackPerformed.RemoveDynamic(
			this, &ULDTouchHUDWidget::HandlePlayerAttackPerformedForTravelGuard);
	}
	BoundCombat.Reset();
}

void ULDTouchHUDWidget::RefreshSwitchWeaponButton(bool bForce)
{
	if (!BtnSwitchWeapon)
	{
		return; // 构造前绑定：NativeConstruct 补刷
	}
	ALDPlayerCharacter* P = Player.Get();
	ULDCombatComponent* Combat = BoundCombat.Get();
	if (!Combat && P)
	{
		Combat = P->Combat ? P->Combat
			: P->FindComponentByClass<ULDCombatComponent>();
	}
	const int32 Slot = Combat ? Combat->CurrentSlot : -1;
	const int32 Count = Combat ? Combat->GetEquippedWeaponCount() : 0;
	const FText WeaponName = Combat
		? Combat->GetCurrentWeaponDisplayName()
		: FText::FromString(TEXT("空手"));
	const FString NameString = WeaponName.ToString();
	if (!bForce && Slot == CachedSwitchWeaponSlot
		&& Count == CachedSwitchWeaponCount
		&& NameString == CachedSwitchWeaponName)
	{
		return; // 槽位/把数/武器名没变：标签与置灰零重绘
	}
	CachedSwitchWeaponSlot = Slot;
	CachedSwitchWeaponCount = Count;
	CachedSwitchWeaponName = NameString;
	// 钮面两行「切枪 / 当前武器名」（无正式图标资产前以
	// 文字占位）；已装备 <2 把置灰不隐藏（同投掷钮无物
	// 口径：不用 SetButtonEnabled(false)，钮保持可点，
	// 点按失败给 PlayUIError + Toast 原因）。Action=SwitchWeapon，
	// 通用分发无此 case 不误触发交互，单独绑定处理。
	BtnSwitchWeapon->SetActionAndLabel(ELDCombatAction::SwitchWeapon,
		FText::Format(NSLOCTEXT("LastDawnUI", "SwitchWeaponLabel", "切枪\n{0}"),
			WeaponName));
	BtnSwitchWeapon->SetRenderOpacity(Count >= 2 ? 1.f : 0.45f);
}

void ULDTouchHUDWidget::HandleWeaponEquipped(ALDWeaponBase* /*Weapon*/)
{
	// 切枪射击收尾（HUD 侧）：长按攻击连打定时器清掉，
	// 按住攻击钮不把连打带给新武器（战斗组件 EquipSlot
	// 已清连发/按住状态；此处清的是 HUD 自己的连打表，
	// 键鼠 Tab/滚轮切枪同样经此回调覆盖）。开镜状态不
	// 强制关：瞄准指仍按住或点按切换模式下保持开镜，
	// 瞄准镜覆盖层自绑 OnWeaponEquipped 复查收镜/换
	// 倍率（ULDScopeWidget 切枪口径），普通准星随其
	// OnScopeActiveChanged 同步，不叠双准星。
	if (UWorld* World = GetWorld())
	{
		World->GetTimerManager().ClearTimer(AttackRepeatTimer);
	}
	// 耐久条换绑新当前武器并强制刷真值（旧武器委托解绑，
	// 其后续扣耐久不串到新武器条上）。
	BindCurrentWeaponDurability();
	RefreshSwitchWeaponButton(true);
	// 涂层小字随当前槽切换（每槽独立涂层，切枪即刷真值）
	RefreshCoatingHintInternal(true);
}

void ULDTouchHUDWidget::HandleSwitchWeaponButtonPressed(ELDCombatAction /*Action*/)
{
	auto ShowFailure = [this](const TCHAR* Text)
	{
		// 失败反馈同投掷钮口径：PlayUIError + Toast 报
		// 原因，不假成功（钮面武器名不变即未切换）。
		if (ULDAudioManager* Audio = ULDAudioManager::Get(this))
		{
			Audio->PlayUIError();
		}
		ShowToast(FText::FromString(Text));
	};
	ALDPlayerCharacter* P = Player.Get();
	ULDCombatComponent* Combat = BoundCombat.Get();
	if (!Combat && P)
	{
		Combat = P->Combat ? P->Combat
			: P->FindComponentByClass<ULDCombatComponent>();
	}
	if (!Combat)
	{
		ShowFailure(TEXT("现在无法切枪"));
		return;
	}
	// 先分清失败原因再切（判定与 CycleWeapon 内部守卫
	// 同源，此处只为文案）：无武器指路背包装备、只有
	// 一把且已手持报无可切换、拉弓中提示先松开攻击。
	// 只有一把但当前槽为空时不在此拦截，CycleWeapon
	// 会切到那一把手持。
	const int32 Count = Combat->GetEquippedWeaponCount();
	if (Count <= 0)
	{
		ShowFailure(TEXT("还没有武器：打开背包装备武器"));
		RefreshSwitchWeaponButton(true);
		return;
	}
	if (Count == 1 && Combat->GetCurrentWeapon())
	{
		ShowFailure(TEXT("只有一把武器，无可切换"));
		RefreshSwitchWeaponButton(true);
		return;
	}
	if (!Combat->CycleWeapon(1))
	{
		ShowFailure(TEXT("切枪失败"));
	}
	// 成功经 OnWeaponEquipped 已刷钮面+清连打表；此处
	// 强制再刷一次对齐把数（同投掷钮成功后口径）。
	RefreshSwitchWeaponButton(true);
}

void ULDTouchHUDWidget::BindCurrentWeaponDurability()
{
	ULDCombatComponent* Combat = BoundCombat.Get();
	if (!Combat && Player.IsValid())
	{
		Combat = Player->Combat ? Player->Combat
			: Player->FindComponentByClass<ULDCombatComponent>();
	}
	ALDWeaponBase* Current = Combat ? Combat->GetCurrentWeapon() : nullptr;
	if (BoundDurabilityWeapon.Get() != Current)
	{
		UnbindWeaponDurability(); // 先解旧武器，防其事件串刷新条
		if (Current)
		{
			Current->OnDurabilityChanged.AddUniqueDynamic(
				this, &ULDTouchHUDWidget::HandleWeaponDurabilityChanged);
			Current->OnBroken.AddUniqueDynamic(
				this, &ULDTouchHUDWidget::HandleWeaponBroken);
		}
		BoundDurabilityWeapon = Current;
	}
	// 绑定/切枪即强制刷真值：覆盖构造前绑定、读档恢复后
	// 装备等广播已错过的时序（条不存在时 Refresh 内返回，
	// NativeConstruct 经 BindCombatComponent 再补刷）。
	RefreshWeaponDurabilityBar(true);
}

void ULDTouchHUDWidget::UnbindWeaponDurability()
{
	if (ALDWeaponBase* Old = BoundDurabilityWeapon.Get())
	{
		Old->OnDurabilityChanged.RemoveDynamic(
			this, &ULDTouchHUDWidget::HandleWeaponDurabilityChanged);
		Old->OnBroken.RemoveDynamic(
			this, &ULDTouchHUDWidget::HandleWeaponBroken);
	}
	BoundDurabilityWeapon.Reset();
}

void ULDTouchHUDWidget::RefreshWeaponDurabilityBar(bool bForce)
{
	if (!WeaponDurabilityBar || !WeaponDurabilityText)
	{
		return; // 构造前绑定：NativeConstruct 补刷
	}
	ULDCombatComponent* Combat = BoundCombat.Get();
	if (!Combat && Player.IsValid())
	{
		Combat = Player->Combat ? Player->Combat
			: Player->FindComponentByClass<ULDCombatComponent>();
	}
	ALDWeaponBase* Weapon = Combat ? Combat->GetCurrentWeapon() : nullptr;
	const ULDWeaponData* Data = Weapon ? Weapon->Data : nullptr;
	if (!Weapon || !Data || Data->MaxDurability <= 0.f)
	{
		// 无武器/不损坏武器：整条隐藏保清爽（状态档 0）
		if (bForce || CachedWeaponDurabilityState != 0)
		{
			WeaponDurabilityBar->SetVisibility(ESlateVisibility::Collapsed);
			WeaponDurabilityText->SetVisibility(ESlateVisibility::Collapsed);
		}
		CachedWeaponDurabilityState = 0;
		CachedWeaponDurabilityPercent = -1;
		CachedWeaponDurabilityName.Reset();
		return;
	}
	const float Fraction = Weapon->GetDurabilityFraction();
	const int32 Percent = FMath::Clamp(
		FMath::RoundToInt(Fraction * 100.f), 0, 100);
	// 状态档：4 损坏 / 3 钝刃（与伤害打折判定同源：低于
	// 钝刃阈值）/ 2 低耐久（<=20% 先变橙提醒，钝刃阈值
	// 配得更低也覆盖）/ 1 正常
	const bool bBroken = Weapon->IsBroken();
	const bool bWorn = !bBroken && Data->WornThresholdFraction > 0.f
		&& Fraction < Data->WornThresholdFraction;
	const bool bLow = !bBroken && !bWorn
		&& Fraction <= FMath::Max(WeaponDurabilityLowFraction,
			Data->WornThresholdFraction);
	const int32 State = bBroken ? 4 : (bWorn ? 3 : (bLow ? 2 : 1));
	const FText WeaponName = !Data->DisplayName.IsEmpty()
		? Data->DisplayName
		: (Combat ? Combat->GetCurrentWeaponDisplayName()
			: FText::FromString(TEXT("武器")));
	const FString NameString = WeaponName.ToString();
	if (!bForce && State == CachedWeaponDurabilityState
		&& Percent == CachedWeaponDurabilityPercent
		&& NameString == CachedWeaponDurabilityName)
	{
		return; // 显示值没变：条/标签/标色零重绘
	}
	CachedWeaponDurabilityState = State;
	CachedWeaponDurabilityPercent = Percent;
	CachedWeaponDurabilityName = NameString;
	// 纯展示不吃触摸：显示态恒 HitTestInvisible（WBP 预绑
	// 控件若为 Visible 也在此收口，永不挡战斗钮/视角滑动）
	WeaponDurabilityBar->SetVisibility(ESlateVisibility::HitTestInvisible);
	WeaponDurabilityText->SetVisibility(ESlateVisibility::HitTestInvisible);
	WeaponDurabilityBar->SetValue(Weapon->Durability,
		Data->MaxDurability, bForce);
	if (bBroken)
	{
		WeaponDurabilityBar->SetFillColorOverride(WeaponDurabilityBrokenColor);
		WeaponDurabilityText->SetColorAndOpacity(
			FSlateColor(WeaponDurabilityBrokenColor));
		WeaponDurabilityText->SetText(FText::Format(
			FText::FromString(TEXT("{0} 已损坏 · 去工作台修理")), WeaponName));
	}
	else if (bWorn || bLow)
	{
		WeaponDurabilityBar->SetFillColorOverride(LDUIColors::LowWarning);
		WeaponDurabilityText->SetColorAndOpacity(
			FSlateColor(LDUIColors::LowWarning));
		WeaponDurabilityText->SetText(FText::Format(
			FText::FromString(bWorn
				? TEXT("{0} 耐久 {1}% · 钝刃")
				: TEXT("{0} 耐久 {1}% · 耐久低")),
			WeaponName, FText::AsNumber(Percent)));
	}
	else
	{
		WeaponDurabilityBar->ClearFillColorOverride(); // 回锈铁褐基准色
		WeaponDurabilityText->SetColorAndOpacity(
			FSlateColor(LDUIColors::PaperText));
		WeaponDurabilityText->SetText(FText::Format(
			FText::FromString(TEXT("{0} 耐久 {1}%")),
			WeaponName, FText::AsNumber(Percent)));
	}
}

void ULDTouchHUDWidget::HandleWeaponDurabilityChanged(
	float /*InDurability*/, float /*InMaxDurability*/)
{
	// 读当前武器真值刷新（不信任参数）：切枪后旧武器迟到
	// 广播在此脏比较吞掉，不把旧耐久刷到新武器条上。
	RefreshWeaponDurabilityBar(false);
}

void ULDTouchHUDWidget::HandleWeaponBroken()
{
	// 损坏瞬间强制刷红档+指路文案；不弹 Toast（静默口径，
	// 条常驻可见已足够，攻击钮按下无反应时玩家瞥条即懂）。
	RefreshWeaponDurabilityBar(true);
}

void ULDTouchHUDWidget::BindWeaponModComponent(ULDWeaponModComponent* InWeaponMods)
{
	if (BoundWeaponMods.Get() == InWeaponMods) return;
	UnbindWeaponModComponent();
	if (InWeaponMods)
	{
		InWeaponMods->OnWeaponRepaired.AddUniqueDynamic(
			this, &ULDTouchHUDWidget::HandleWeaponRepaired);
	}
	BoundWeaponMods = InWeaponMods;
}

void ULDTouchHUDWidget::UnbindWeaponModComponent()
{
	if (ULDWeaponModComponent* Old = BoundWeaponMods.Get())
	{
		Old->OnWeaponRepaired.RemoveDynamic(
			this, &ULDTouchHUDWidget::HandleWeaponRepaired);
	}
	BoundWeaponMods.Reset();
}

void ULDTouchHUDWidget::HandleWeaponRepaired(FName WeaponId, float RestoredDurability)
{
	// 修理对象恒为当前武器（Docs/WeaponRepair.md §1）：
	// 武器名优先当前武器 DisplayName，Id 对不上（非常规
	// 路径）退回通用名，不把英文 WeaponId 甩给玩家看。
	FText WeaponName = FText::FromString(TEXT("武器"));
	ULDCombatComponent* Combat = BoundCombat.Get();
	if (!Combat && Player.IsValid())
	{
		Combat = Player->Combat ? Player->Combat
			: Player->FindComponentByClass<ULDCombatComponent>();
	}
	if (ALDWeaponBase* Weapon = Combat ? Combat->GetCurrentWeapon() : nullptr)
	{
		if (Weapon->Data && Weapon->Data->WeaponId == WeaponId)
		{
			WeaponName = !Weapon->Data->DisplayName.IsEmpty()
				? Weapon->Data->DisplayName
				: Combat->GetCurrentWeaponDisplayName();
		}
	}
	// 成功才弹（本委托只在扣料回满后广播）；失败原因已在
	// 改装面板状态行直显，不重复弹失败 Toast。Normal 风格
	// 单槽覆盖、不弹窗（仿成就解锁口径）。
	ShowToast(FText::Format(
		FText::FromString(TEXT("已修理：{0} 耐久回满（+{1}）")),
		WeaponName,
		FText::AsNumber(FMath::Max(0, FMath::RoundToInt(RestoredDurability)))));
	RefreshWeaponDurabilityBar(true); // 修后条立即回满档（Repair 已广播，此处兜底对齐）
}

void ULDTouchHUDWidget::HandleButtonPressed(ELDCombatAction Action)
{
	ALDPlayerCharacter* P = Player.Get();
	switch (Action)
	{
	case ELDCombatAction::Attack:
		if (P) P->Attack();
		// 骑乘时 Attack() 被主角守卫拒绝，不推进引导攻击步。
		if (TutorialHint && !(P && (P->IsRidingMotorcycle() || P->IsZiplining())))
		{
			TutorialHint->NotifyAttackPressed();
		}
		break;
	case ELDCombatAction::Aim:
		// 骑乘禁开镜：拒绝并给节流反馈，不置 bAiming（准星/
		// 镜面不残留）；切换模式下已开镜时仍允许按下收镜。
		if (P && P->IsRidingMotorcycle()
			&& (bAimToggleMode ? !bAiming : true))
		{
			P->ShowRidingAttackBlockedFeedback();
			break;
		}
		// 滑索禁开镜（同骑乘口径）：拒绝并给节流反馈，
		// 不置 bAiming；切换模式下已开镜时仍允许收镜
		if (P && P->IsZiplining()
			&& (bAimToggleMode ? !bAiming : true))
		{
			P->ShowZiplineAttackBlockedFeedback();
			break;
		}
		SetAiming(bAimToggleMode ? !bAiming : true);
		break;
	case ELDCombatAction::Jump:
		if (P) P->Jump();
		break;
	case ELDCombatAction::Sprint:
		if (ScopeOverlay && ScopeOverlay->IsScopeActive())
		{
			// 开镜期疾跑钮改作屏息（钮仍常驻主界面，镜内
			// 标签明示）；不触发疾跑，松开清屏息见 Released。
			ScopeOverlay->SetBreathHoldHeld(true);
		}
		else if (P) P->SetSprinting(true);
		break;
	case ELDCombatAction::Interact:
		if (P) P->Interact();
		break;
	case ELDCombatAction::Flashlight:
		if (P) P->ToggleFlashlight();
		break;
	case ELDCombatAction::Dismount:
		// 下车键点按触发（显隐由 OnMountedChanged 同步）；
		// 速度过高时车侧拒绝并经 OnMotorcycleMessage 提示。
		if (ALDMotorcycle* Motorcycle = MountedMotorcycle.Get())
		{
			Motorcycle->TryDismount(P);
		}
		break;
	case ELDCombatAction::Refuel:
		// 加油钮点按：扣汽油桶逻辑在主角侧（满油/无桶不扣、
		// PlayUIError+Toast，成功 Toast 报油量与余桶）
		if (P) P->TryRefuelMotorcycle(MountedMotorcycle.Get());
		break;
	case ELDCombatAction::Repair:
		// 维修钮点按：扣废铁逻辑在主角侧（按耐久缺口计价、
		// 材料不足不修、PlayUIError+Toast 报需/有，成功
		// Toast 报耐久与消耗；报废车修回可用）。修后立即
		// 对账藏钮/改造价，不等 10Hz 轮询。
		if (P) P->TryRepairMotorcycle(NearbyRepairableMotorcycle.Get());
		UpdateMotorcycleProximityUI();
		break;
	case ELDCombatAction::ThrowMolotov:
		// 投掷钮点按：扣物/冷却/生成全在战斗组件，失败
		// PlayUIError+Toast（见 TryThrowThrowableFromHUD）。
		// 暂停/死亡时流程层全屏覆盖拦截触摸、面板打开不压
		// 战斗区，与其它战斗钮同显隐口径，此处不另设守卫。
		TryThrowThrowableFromHUD(false);
		break;
	case ELDCombatAction::ThrowPipeBomb:
		TryThrowThrowableFromHUD(true);
		break;
	case ELDCombatAction::LaunchFlare:
		// 照明弹钮点按：扣物/冷却/上限/生成全在战斗组件，
		// 失败 PlayUIError+Toast（见 TryLaunchFlareFromHUD）。
		TryLaunchFlareFromHUD();
		break;
	case ELDCombatAction::ThrowNoiseDecoy:
		// 锈铃罐钮点按：扣物/冷却/上限/生成全在战斗组件，
		// 骑乘禁投与失败 PlayUIError+Toast 见
		// TryThrowNoiseDecoyFromHUD。
		TryThrowNoiseDecoyFromHUD();
		break;
	case ELDCombatAction::Throttle:
	case ELDCombatAction::Brake:
		// 油门/刹车按下本身不设输入：NativeTick 逐帧读
		// IsHeld() 喂 SetDriveInput，松开自动归零。
		break;
	default:
		// Crouch/Climb/SwitchWeapon 走各自单独 handler，此处无动作。
		break;
	}
}

void ULDTouchHUDWidget::HandleButtonReleased(ELDCombatAction Action)
{
	ALDPlayerCharacter* P = Player.Get();
	switch (Action)
	{
	case ELDCombatAction::Attack:
		if (UWorld* World = GetWorld())
		{
			World->GetTimerManager().ClearTimer(AttackRepeatTimer);
		}
		// 松开转发战斗组件（切枪钮批补齐）：弓松开放箭、
		// 连发枪停火都靠 ReleaseAttack，此前触屏只清连打
		// 表、弓拉开后只能等体力耗尽自动放箭。切枪后松开
		// 攻击走新武器 StopFire（未蓄力为空操作），旧武器
		// 按住状态已在 EquipSlot 清掉，不误触发。
		if (P) P->ReleaseAttack();
		break;
	case ELDCombatAction::Aim:
		if (!bAimToggleMode) SetAiming(false);
		break;
	case ELDCombatAction::Jump:
		if (P) P->StopJumping();
		break;
	case ELDCombatAction::Sprint:
		if (ScopeOverlay)
		{
			ScopeOverlay->SetBreathHoldHeld(false);
		}
		if (P) P->SetSprinting(false);
		break;
	default:
		break;
	}
}

void ULDTouchHUDWidget::HandleButtonLongPress(ELDCombatAction Action)
{
	// 长按攻击=连打；其余动作长按暂无定义（武器系统可接蓄力等）。
	if (Action == ELDCombatAction::Attack && AttackRepeatInterval > 0.f)
	{
		if (UWorld* World = GetWorld())
		{
			World->GetTimerManager().SetTimer(AttackRepeatTimer, this,
				&ULDTouchHUDWidget::RepeatAttack, AttackRepeatInterval, true);
		}
	}
}

void ULDTouchHUDWidget::HandleJoystickMoved(FVector2D MoveVector)
{
	JoystickVector = MoveVector;
	bJoystickActive = true;
}

void ULDTouchHUDWidget::HandleJoystickReleased()
{
	JoystickVector = FVector2D::ZeroVector;
	bJoystickActive = false;
}

void ULDTouchHUDWidget::HandleLookDelta(float YawDelta, float PitchDelta)
{
	if (ALDPlayerCharacter* P = Player.Get())
	{
		P->TouchLook(YawDelta, PitchDelta);
	}
}

void ULDTouchHUDWidget::HandleHotbarSelection(int32 Index)
{
	if (bSyncingHotbarSelection)
	{
		return; // 程序同步选中框的回声，不是玩家点选，防回环
	}
	// 触屏点选落到背包选中格（与键鼠 1-8 同一 SelectHotbar）；
	// 它广播 OnHotbarChanged 同步回刷时选中框已在该格、且同步
	// 抑制开着，不会重复触发本逻辑。未绑背包时只广播兼容委托。
	if (ULDInventoryComponent* Inventory = BoundInventory.Get())
	{
		Inventory->SelectHotbar(Index);
	}
	OnHotbarSelectionChanged.Broadcast(Index);
	if (TutorialHint) TutorialHint->NotifyHotbarSelected();
}

void ULDTouchHUDWidget::HandleHotbarSwap(int32 FromIndex, int32 ToIndex)
{
	// 拖拽交换落到背包绑定交换；成功后 OnHotbarChanged 事件
	// 驱动回刷两格数据（选中格位置不变）。未绑背包/交换被拒
	// （越界/同格）时格子数据不变，只广播兼容委托。
	if (ULDInventoryComponent* Inventory = BoundInventory.Get())
	{
		Inventory->SwapHotbarBindings(FromIndex, ToIndex);
	}
	OnHotbarSwapRequested.Broadcast(FromIndex, ToIndex);
}

void ULDTouchHUDWidget::HandleDrawerEntry(ELDDrawerEntry Entry)
{
	// 收纳盒全部条目在 HUD 内直接开关对应面板，不再外抛：
	// 「地图/聊天/任务」此前只广播 OnDrawerEntryClicked 且无监听方
	// （死按钮），现分别开关大地图/营地电台/任务面板，与设置/
	// 制作/背包口径一致。OnDrawerEntryClicked 委托保留兼容既有
	// 绑定，但当前无条目走它。战斗按钮不进收纳盒，不受影响。
	switch (Entry)
	{
	case ELDDrawerEntry::Pause:      ShowPauseMenu();   return;
	case ELDDrawerEntry::Settings:   ToggleSettings();  return;
	case ELDDrawerEntry::CraftBuild: ToggleCraftBuild(); return;
	case ELDDrawerEntry::Backpack:   ToggleBackpack();  return;
	case ELDDrawerEntry::Quests:     ToggleQuestLog();  return;
	case ELDDrawerEntry::Map:        ToggleWorldMap();  return;
	case ELDDrawerEntry::Chat:       ToggleRadioLog();  return;
	case ELDDrawerEntry::Achievements: ToggleAchievementList(); return;
	case ELDDrawerEntry::Camp:       ToggleCampProsperity(); return;
	case ELDDrawerEntry::Codex:      ToggleCodex(); return;
	case ELDDrawerEntry::Skills:     ToggleSkill(); return;
	case ELDDrawerEntry::Forecast:   ToggleWeatherForecast(); return;
	}
}

void ULDTouchHUDWidget::EnsureSettingsPanel()
{
	if (SettingsPanel) return;
	// 懒创建、复用同一实例：首次点「设置」才建，之后只切显隐。
	SettingsPanel = CreateHUDChild<ULDSettingsWidget>(this);
	if (!SettingsPanel) return;
	if (HUDCanvas && !SettingsPanel->Slot)
	{
		HUDCanvas->AddChildToCanvas(SettingsPanel.Get());
	}
	SettingsPanel->OnClosed.AddUniqueDynamic(this, &ULDTouchHUDWidget::HandleSettingsClosed);
	SettingsPanel->OnReplayTutorialRequested.AddUniqueDynamic(this, &ULDTouchHUDWidget::HandleReplayTutorialRequested);
	SettingsPanel->SetVisibility(ESlateVisibility::Collapsed);
	// 懒创建发生在 ApplyLayout 之后，立即按居中规格落位。
	PlaceOnCanvas(SettingsPanel.Get(), FAnchors(0.5f, 0.5f, 0.5f, 0.5f), FVector2D(0.5f, 0.5f),
		FVector2D::ZeroVector, FVector2D(1100.f, 760.f), FLDUILayoutSpec::ZDrawer + 10);
}

void ULDTouchHUDWidget::ToggleSettings()
{
	SetSettingsOpen(!bSettingsOpen);
}

void ULDTouchHUDWidget::SetSettingsOpen(bool bOpen)
{
	if (bOpen)
	{
		CloseAllPanels(); // 十一面板互斥，不叠放
		EnsureSettingsPanel();
		if (!SettingsPanel)
		{
			// 玩家点了「设置」但面板没建出来：此前静默无反应，
			// 播错误音明确这次打开失败（收纳盒的点击音已播，
			// 错误音是其后的失败反馈，不叠成功音）。
			if (ULDAudioManager* Audio = ULDAudioManager::Get(this))
			{
				Audio->PlayUIError();
			}
			return;
		}
		// 每次打开刷新当前档高亮（切档/开机选档可能已变）。
		SettingsPanel->RefreshTierHighlight();
		SettingsPanel->SetVisibility(ESlateVisibility::Visible);
		bSettingsOpen = true;
	}
	else
	{
		if (SettingsPanel)
		{
			SettingsPanel->SetVisibility(ESlateVisibility::Collapsed);
		}
		bSettingsOpen = false;
	}
	// 图鉴播报挂起对账：非图鉴面板打开持挂起、全关恢复
	// （图鉴面板本身不挂起，见 Sync 实现注释）。
	SyncCodexAnnouncementSuspension();
}

void ULDTouchHUDWidget::HandleSettingsClosed()
{
	SetSettingsOpen(false);
}

void ULDTouchHUDWidget::HandleReplayTutorialRequested()
{
	// 设置面板「重看新手引导」：引导条由本 HUD 持有，在此转发
	// RestartTutorial()（清持久化标记、补绑背包/战斗、从第一步
	// 重跑）。面板随后由设置面板广播 OnClosed 关闭，引导条露出；
	// 挂起状态由既有轮询按流程层开关同步，不新增 Tick。
	if (TutorialHint)
	{
		TutorialHint->RestartTutorial();
	}
	else if (ULDAudioManager* Audio = ULDAudioManager::Get(this))
	{
		Audio->PlayUIError(); // 引导条不存在：明确失败，不静默
	}
}

void ULDTouchHUDWidget::EnsureCraftBuildPanel()
{
	if (CraftBuildPanel) return;
	// 懒创建、复用同一实例：首次点「制作/建造」才建，之后只切显隐。
	CraftBuildPanel = CreateHUDChild<ULDCraftBuildWidget>(this);
	if (!CraftBuildPanel) return;
	if (HUDCanvas && !CraftBuildPanel->Slot)
	{
		HUDCanvas->AddChildToCanvas(CraftBuildPanel.Get());
	}
	CraftBuildPanel->OnClosed.AddUniqueDynamic(this, &ULDTouchHUDWidget::HandleCraftBuildClosed);
	CraftBuildPanel->BindToPlayer(Player.Get());
	CraftBuildPanel->SetVisibility(ESlateVisibility::Collapsed);
	// 懒创建发生在 ApplyLayout 之后，立即按居中规格落位。
	PlaceOnCanvas(CraftBuildPanel.Get(), FAnchors(0.5f, 0.5f, 0.5f, 0.5f), FVector2D(0.5f, 0.5f),
		FVector2D::ZeroVector, FVector2D(1400.f, 880.f), FLDUILayoutSpec::ZDrawer + 10);
}

void ULDTouchHUDWidget::ToggleCraftBuild()
{
	SetCraftBuildOpen(!bCraftBuildOpen);
}

void ULDTouchHUDWidget::SetCraftBuildOpen(bool bOpen)
{
	if (bOpen)
	{
		CloseAllPanels(); // 十一面板互斥，不叠放
		EnsureCraftBuildPanel();
		if (!CraftBuildPanel)
		{
			// 玩家点了条目但面板没建出来：播错误音明确打开失败
			// （收纳盒点击音已播，错误音是其后的失败反馈）。
			if (ULDAudioManager* Audio = ULDAudioManager::Get(this))
			{
				Audio->PlayUIError();
			}
			return;
		}
		// 每次打开按当前玩家组件刷新（背包/队列/工作台状态可能已变）；
		// 根 SelfHitTestInvisible：面板外空白触摸穿透到摇杆/视角区，
		// 放置模式下只剩底部放置条吃触摸。
		CraftBuildPanel->BindToPlayer(Player.Get());
		CraftBuildPanel->RefreshAll();
		CraftBuildPanel->SetVisibility(ESlateVisibility::SelfHitTestInvisible);
		bCraftBuildOpen = true;
	}
	else
	{
		if (CraftBuildPanel)
		{
			// 放置模式中关闭：先取消放置清定时器/放置条，再收起整面板。
			CraftBuildPanel->CancelPlacement();
			CraftBuildPanel->SetVisibility(ESlateVisibility::Collapsed);
		}
		bCraftBuildOpen = false;
	}
	// 图鉴播报挂起对账：非图鉴面板打开持挂起、全关恢复
	// （图鉴面板本身不挂起，见 Sync 实现注释）。
	SyncCodexAnnouncementSuspension();
}

void ULDTouchHUDWidget::HandleCraftBuildClosed()
{
	SetCraftBuildOpen(false);
}

void ULDTouchHUDWidget::EnsureBackpackPanel()
{
	if (BackpackPanel) return;
	// 懒创建、复用同一实例：首次点「背包」才建，之后只切显隐。
	BackpackPanel = CreateHUDChild<ULDBackpackWidget>(this);
	if (!BackpackPanel) return;
	if (HUDCanvas && !BackpackPanel->Slot)
	{
		HUDCanvas->AddChildToCanvas(BackpackPanel.Get());
	}
	BackpackPanel->OnClosed.AddUniqueDynamic(this, &ULDTouchHUDWidget::HandleBackpackClosed);
	BackpackPanel->OnDogSaddlebagRequested.AddUniqueDynamic(this, &ULDTouchHUDWidget::HandleDogSaddlebagRequested);
	BackpackPanel->BindToPlayer(Player.Get());
	BackpackPanel->SetVisibility(ESlateVisibility::Collapsed);
	PlaceOnCanvas(BackpackPanel.Get(), FAnchors(0.5f, 0.5f, 0.5f, 0.5f), FVector2D(0.5f, 0.5f),
		FVector2D::ZeroVector, FVector2D(1400.f, 880.f), FLDUILayoutSpec::ZDrawer + 10);
}

void ULDTouchHUDWidget::ToggleBackpack()
{
	SetBackpackOpen(!bBackpackOpen);
}

void ULDTouchHUDWidget::SetBackpackOpen(bool bOpen)
{
	if (bOpen)
	{
		CloseAllPanels(); // 十一面板互斥，不叠放
		EnsureBackpackPanel();
		if (!BackpackPanel)
		{
			// 玩家点了「背包」但面板没建出来：播错误音明确打开失败。
			if (ULDAudioManager* Audio = ULDAudioManager::Get(this))
			{
				Audio->PlayUIError();
			}
			return;
		}
		BackpackPanel->BindToPlayer(Player.Get());
		BackpackPanel->RefreshAll();
		BackpackPanel->SetVisibility(ESlateVisibility::SelfHitTestInvisible);
		bBackpackOpen = true;
	}
	else
	{
		if (BackpackPanel)
		{
			// 内嵌改装面板/拆分选择器一并收起：只切背包 Collapsed
			// 不重置其打开状态，下次打开背包会直接落在改装面板上
			// （CloseAllPanels/暂停/死亡关背包同走此路）。
			BackpackPanel->NotifyClosed();
			BackpackPanel->SetVisibility(ESlateVisibility::Collapsed);
		}
		bBackpackOpen = false;
	}
	// 图鉴播报挂起对账：非图鉴面板打开持挂起、全关恢复
	// （图鉴面板本身不挂起，见 Sync 实现注释）。
	SyncCodexAnnouncementSuspension();
}

void ULDTouchHUDWidget::HandleBackpackClosed()
{
	SetBackpackOpen(false);
}

void ULDTouchHUDWidget::CloseAllPanels()
{
	// 全部面板全关（各 SetXOpen(false) 自带副作用：制作取消放置、
	// 大地图停 1Hz 位姿定时器、储物箱合盖解绑、交易解绑游商
	// 委托）。开任一面板前与流程层打开前（暂停/死亡）调，
	// 储物箱/交易随之自动关。
	SetSettingsOpen(false);
	SetCraftBuildOpen(false);
	SetBackpackOpen(false);
	SetQuestLogOpen(false);
	SetWorldMapOpen(false);
	SetRadioLogOpen(false);
	SetAchievementListOpen(false);
	SetCampProsperityOpen(false);
	SetCodexOpen(false);
	SetSkillOpen(false);
	SetWeatherForecastOpen(false);
	SetStorageChestOpen(false);
	SetDogSaddlebagOpen(false);
	SetTradeOpen(false);
	SetFastTravelOpen(false);
	SetWatchtowerGarrisonOpen(false);
	// 全关后图鉴播报挂起对账（各 SetXOpen(false) 末尾已
	// 逐个对账，此处兜底未来新增面板漏接；互斥切换时
	// 本次 End 与新面板打开末尾的 Begin 同调用栈完成，
	// End 排的 0.8 秒合并定时器被 Begin 清掉，不误播）。
	SyncCodexAnnouncementSuspension();
}

void ULDTouchHUDWidget::EnsureQuestLogPanel()
{
	if (QuestLogPanel) return;
	// 懒创建、复用同一实例：首次点「任务」才建，之后只切显隐。
	QuestLogPanel = CreateHUDChild<ULDQuestLogWidget>(this);
	if (!QuestLogPanel) return;
	if (HUDCanvas && !QuestLogPanel->Slot)
	{
		HUDCanvas->AddChildToCanvas(QuestLogPanel.Get());
	}
	QuestLogPanel->OnClosed.AddUniqueDynamic(this, &ULDTouchHUDWidget::HandleQuestLogClosed);
	QuestLogPanel->BindToPlayer(Player.Get());
	QuestLogPanel->SetVisibility(ESlateVisibility::Collapsed);
	PlaceOnCanvas(QuestLogPanel.Get(), FAnchors(0.5f, 0.5f, 0.5f, 0.5f), FVector2D(0.5f, 0.5f),
		FVector2D::ZeroVector, FVector2D(1400.f, 880.f), FLDUILayoutSpec::ZDrawer + 10);
}

void ULDTouchHUDWidget::ToggleQuestLog()
{
	SetQuestLogOpen(!bQuestLogOpen);
}

void ULDTouchHUDWidget::SetQuestLogOpen(bool bOpen)
{
	if (bOpen)
	{
		CloseAllPanels(); // 十一面板互斥，不叠放
		EnsureQuestLogPanel();
		if (!QuestLogPanel)
		{
			// 玩家点了「任务」但面板没建出来：播错误音明确打开失败。
			if (ULDAudioManager* Audio = ULDAudioManager::Get(this))
			{
				Audio->PlayUIError();
			}
			return;
		}
		QuestLogPanel->BindToPlayer(Player.Get());
		QuestLogPanel->RefreshAll();
		QuestLogPanel->SetVisibility(ESlateVisibility::SelfHitTestInvisible);
		bQuestLogOpen = true;
	}
	else
	{
		if (QuestLogPanel)
		{
			QuestLogPanel->SetVisibility(ESlateVisibility::Collapsed);
		}
		bQuestLogOpen = false;
	}
	// 图鉴播报挂起对账：非图鉴面板打开持挂起、全关恢复
	// （图鉴面板本身不挂起，见 Sync 实现注释）。
	SyncCodexAnnouncementSuspension();
}

void ULDTouchHUDWidget::HandleQuestLogClosed()
{
	SetQuestLogOpen(false);
}

void ULDTouchHUDWidget::EnsureWorldMapPanel()
{
	if (WorldMapPanel) return;
	// 懒创建、复用同一实例：首次点「地图」才建，之后只切显隐。
	WorldMapPanel = CreateHUDChild<ULDWorldMapWidget>(this);
	if (!WorldMapPanel) return;
	if (HUDCanvas && !WorldMapPanel->Slot)
	{
		HUDCanvas->AddChildToCanvas(WorldMapPanel.Get());
	}
	WorldMapPanel->OnClosed.AddUniqueDynamic(this, &ULDTouchHUDWidget::HandleWorldMapClosed);
	WorldMapPanel->BindToPlayer(Player.Get());
	WorldMapPanel->SetVisibility(ESlateVisibility::Collapsed);
	PlaceOnCanvas(WorldMapPanel.Get(), FAnchors(0.5f, 0.5f, 0.5f, 0.5f), FVector2D(0.5f, 0.5f),
		FVector2D::ZeroVector, FVector2D(1400.f, 880.f), FLDUILayoutSpec::ZDrawer + 10);
}

void ULDTouchHUDWidget::ToggleWorldMap()
{
	SetWorldMapOpen(!bWorldMapOpen);
}

void ULDTouchHUDWidget::SetWorldMapOpen(bool bOpen)
{
	if (bOpen)
	{
		CloseAllPanels(); // 十一面板互斥，不叠放
		EnsureWorldMapPanel();
		if (!WorldMapPanel)
		{
			// 玩家点了「地图」但面板没建出来：播错误音明确打开失败。
			if (ULDAudioManager* Audio = ULDAudioManager::Get(this))
			{
				Audio->PlayUIError();
			}
			return;
		}
		WorldMapPanel->BindToPlayer(Player.Get());
		// 先显形再 NotifyOpened：位姿定时器以可见性自检兜底，
		// 顺序反了首拍可能误判已收起而停表。
		WorldMapPanel->SetVisibility(ESlateVisibility::SelfHitTestInvisible);
		WorldMapPanel->NotifyOpened(); // 全量刷新 + 起 1Hz 位姿定时器
		bWorldMapOpen = true;
	}
	else
	{
		if (WorldMapPanel)
		{
			WorldMapPanel->NotifyClosed(); // 停 1Hz 位姿定时器
			WorldMapPanel->SetVisibility(ESlateVisibility::Collapsed);
		}
		bWorldMapOpen = false;
	}
	// 图鉴播报挂起对账：非图鉴面板打开持挂起、全关恢复
	// （图鉴面板本身不挂起，见 Sync 实现注释）。
	SyncCodexAnnouncementSuspension();
}

void ULDTouchHUDWidget::HandleWorldMapClosed()
{
	SetWorldMapOpen(false);
}

void ULDTouchHUDWidget::EnsureRadioLogPanel()
{
	if (RadioLogPanel) return;
	// 懒创建、复用同一实例：首次点「聊天」（或首条求救电台
	// 日志到达）才建，之后只切显隐。
	RadioLogPanel = CreateHUDChild<ULDRadioLogWidget>(this);
	if (!RadioLogPanel) return;
	if (HUDCanvas && !RadioLogPanel->Slot)
	{
		HUDCanvas->AddChildToCanvas(RadioLogPanel.Get());
	}
	RadioLogPanel->OnClosed.AddUniqueDynamic(this, &ULDTouchHUDWidget::HandleRadioLogClosed);
	RadioLogPanel->BindToPlayer(Player.Get());
	RadioLogPanel->SetVisibility(ESlateVisibility::Collapsed);
	PlaceOnCanvas(RadioLogPanel.Get(), FAnchors(0.5f, 0.5f, 0.5f, 0.5f), FVector2D(0.5f, 0.5f),
		FVector2D::ZeroVector, FVector2D(1400.f, 880.f), FLDUILayoutSpec::ZDrawer + 10);
}

void ULDTouchHUDWidget::ToggleRadioLog()
{
	SetRadioLogOpen(!bRadioLogOpen);
}

void ULDTouchHUDWidget::SetRadioLogOpen(bool bOpen)
{
	if (bOpen)
	{
		CloseAllPanels(); // 十一面板互斥，不叠放
		EnsureRadioLogPanel();
		if (!RadioLogPanel)
		{
			// 玩家点了「聊天」但面板没建出来：播错误音明确打开失败。
			if (ULDAudioManager* Audio = ULDAudioManager::Get(this))
			{
				Audio->PlayUIError();
			}
			return;
		}
		RadioLogPanel->BindToPlayer(Player.Get());
		RadioLogPanel->RefreshAll();
		RadioLogPanel->SetVisibility(ESlateVisibility::SelfHitTestInvisible);
		bRadioLogOpen = true;
	}
	else
	{
		if (RadioLogPanel)
		{
			RadioLogPanel->SetVisibility(ESlateVisibility::Collapsed);
		}
		bRadioLogOpen = false;
	}
	// 图鉴播报挂起对账：非图鉴面板打开持挂起、全关恢复
	// （图鉴面板本身不挂起，见 Sync 实现注释）。
	SyncCodexAnnouncementSuspension();
}

void ULDTouchHUDWidget::HandleRadioLogClosed()
{
	SetRadioLogOpen(false);
}

void ULDTouchHUDWidget::EnsureAchievementDrawerEntry()
{
	if (!Drawer || Drawer->Entries.Contains(ELDDrawerEntry::Achievements))
	{
		return;
	}
	// 条目按钮已生成（WBP 预绑 Drawer 先行构造）时绝不注入：
	// SideDrawer 按 Entries 序号回查点击，事后插入会让插入点
	// 之后的既有按钮全部错位映射。此路径下成就入口需设计器
	// 在 Entries 里加 Achievements（见头文件注释）。
	if (Drawer->GetWidgetFromName(TEXT("EntryButton_0")))
	{
		return;
	}
	// 插在「任务」之后（同属记录类入口）；无任务条目则插在
	// 「暂停」之前保暂停垫底，再无则追加。纯 C++ 路径下本函数
	// 在 Drawer 入树前调用，条目按钮随其构造生成；WBP 预绑且
	// 已构造的 Drawer 条目已生成，注入不生效（见头文件注释）。
	const int32 QuestsIndex = Drawer->Entries.Find(ELDDrawerEntry::Quests);
	const int32 PauseIndex = Drawer->Entries.Find(ELDDrawerEntry::Pause);
	if (QuestsIndex != INDEX_NONE)
	{
		Drawer->Entries.Insert(ELDDrawerEntry::Achievements, QuestsIndex + 1);
	}
	else if (PauseIndex != INDEX_NONE)
	{
		Drawer->Entries.Insert(ELDDrawerEntry::Achievements, PauseIndex);
	}
	else
	{
		Drawer->Entries.Add(ELDDrawerEntry::Achievements);
	}
}

void ULDTouchHUDWidget::FixAchievementDrawerEntryLabel()
{
	if (!Drawer)
	{
		return;
	}
	const int32 Index = Drawer->Entries.Find(ELDDrawerEntry::Achievements);
	if (Index == INDEX_NONE)
	{
		return;
	}
	// 条目按钮名与 ULDSideDrawerWidget::BuildEntries 的命名约定
	// 一致（EntryButton_<序号>）。EntryLabel 尚无 Achievements
	// case，生成文案为空，在此补「成就」；只补空文案按钮，
	// WBP 已构造时序号错位指向的既有条目文案非空、不误改。
	UButton* Btn = Cast<UButton>(Drawer->GetWidgetFromName(
		*FString::Printf(TEXT("EntryButton_%d"), Index)));
	UTextBlock* Label = Btn ? Cast<UTextBlock>(Btn->GetContent()) : nullptr;
	if (Label && Label->GetText().IsEmpty())
	{
		Label->SetText(FText::FromString(TEXT("成就")));
	}
}

void ULDTouchHUDWidget::HandleDrawerToggled(bool bOpen)
{
	// 条目按钮可能在 EnsureChildren 之后才构造完成（时序未验），
	// 每次展开时再补一次文案；已补好则空文案判据跳过，幂等。
	bDrawerExpanded = bOpen;
	if (bOpen)
	{
		FixAchievementDrawerEntryLabel();
		FixCodexDrawerEntryLabel();
		FixSkillDrawerEntryLabel();
		FixForecastDrawerEntryLabel();
	}
	// 收纳盒展开期间挂起图鉴播报、收起后对账恢复（点条目
	// 自动收起先广播本事件再开面板，面板开关末尾再对账，
	// 中间不误播：End 后组件排 0.8 秒、紧接着的 Begin
	// 同调用栈清掉该定时器）。
	SyncCodexAnnouncementSuspension();
}

void ULDTouchHUDWidget::EnsureAchievementListPanel()
{
	if (AchievementListPanel) return;
	// 懒创建、复用同一实例：首次点「成就」才建，之后只切显隐。
	AchievementListPanel = CreateHUDChild<ULDAchievementListWidget>(this);
	if (!AchievementListPanel) return;
	if (HUDCanvas && !AchievementListPanel->Slot)
	{
		HUDCanvas->AddChildToCanvas(AchievementListPanel.Get());
	}
	AchievementListPanel->OnClosed.AddUniqueDynamic(this, &ULDTouchHUDWidget::HandleAchievementListClosed);
	AchievementListPanel->BindToPlayer(Player.Get());
	AchievementListPanel->SetVisibility(ESlateVisibility::Collapsed);
	PlaceOnCanvas(AchievementListPanel.Get(), FAnchors(0.5f, 0.5f, 0.5f, 0.5f), FVector2D(0.5f, 0.5f),
		FVector2D::ZeroVector, FVector2D(1400.f, 880.f), FLDUILayoutSpec::ZDrawer + 10);
}

void ULDTouchHUDWidget::ToggleAchievementList()
{
	SetAchievementListOpen(!bAchievementListOpen);
}

void ULDTouchHUDWidget::SetAchievementListOpen(bool bOpen)
{
	if (bOpen)
	{
		CloseAllPanels(); // 十一面板互斥，不叠放
		EnsureAchievementListPanel();
		if (!AchievementListPanel)
		{
			// 玩家点了「成就」但面板没建出来：播错误音明确打开失败。
			if (ULDAudioManager* Audio = ULDAudioManager::Get(this))
			{
				Audio->PlayUIError();
			}
			return;
		}
		// 每次打开全量刷新：覆盖读档 ImportState 不广播、以及
		// 面板收起期间只记快照未重建的进度变化。
		AchievementListPanel->BindToPlayer(Player.Get());
		AchievementListPanel->RefreshAll();
		AchievementListPanel->SetVisibility(ESlateVisibility::SelfHitTestInvisible);
		bAchievementListOpen = true;
	}
	else
	{
		if (AchievementListPanel)
		{
			AchievementListPanel->SetVisibility(ESlateVisibility::Collapsed);
		}
		bAchievementListOpen = false;
	}
	// 图鉴播报挂起对账：非图鉴面板打开持挂起、全关恢复
	// （图鉴面板本身不挂起，见 Sync 实现注释）。
	SyncCodexAnnouncementSuspension();
}

void ULDTouchHUDWidget::HandleAchievementListClosed()
{
	SetAchievementListOpen(false);
}

void ULDTouchHUDWidget::EnsureCampProsperityPanel()
{
	if (CampProsperityPanel) return;
	// 懒创建、复用同一实例：首次点「营地」才建，之后只切显隐。
	CampProsperityPanel = CreateHUDChild<ULDCampProsperityWidget>(this);
	if (!CampProsperityPanel) return;
	if (HUDCanvas && !CampProsperityPanel->Slot)
	{
		HUDCanvas->AddChildToCanvas(CampProsperityPanel.Get());
	}
	CampProsperityPanel->OnClosed.AddUniqueDynamic(this, &ULDTouchHUDWidget::HandleCampProsperityClosed);
	CampProsperityPanel->BindToPlayer(Player.Get());
	CampProsperityPanel->SetVisibility(ESlateVisibility::Collapsed);
	PlaceOnCanvas(CampProsperityPanel.Get(), FAnchors(0.5f, 0.5f, 0.5f, 0.5f), FVector2D(0.5f, 0.5f),
		FVector2D::ZeroVector, FVector2D(1400.f, 880.f), FLDUILayoutSpec::ZDrawer + 10);
}

void ULDTouchHUDWidget::ToggleCampProsperity()
{
	SetCampProsperityOpen(!bCampProsperityOpen);
}

void ULDTouchHUDWidget::SetCampProsperityOpen(bool bOpen)
{
	if (bOpen)
	{
		CloseAllPanels(); // 十一面板互斥，不叠放
		EnsureCampProsperityPanel();
		if (!CampProsperityPanel)
		{
			// 玩家点了「营地」但面板没建出来：播错误音明确打开失败。
			if (ULDAudioManager* Audio = ULDAudioManager::Get(this))
			{
				Audio->PlayUIError();
			}
			return;
		}
		// 每次打开绑定+复算刷新：同级评分涨跌无委托、读档静默
		// 校准不广播，靠 RefreshAll 内含 RecalculateNow 对齐。
		// 根 SelfHitTestInvisible（同其他面板）：空白触摸穿透到
		// 摇杆/视角，面板内滚动与按钮可点，战斗按钮常驻不动。
		CampProsperityPanel->BindToPlayer(Player.Get());
		CampProsperityPanel->RefreshAll();
		CampProsperityPanel->SetVisibility(ESlateVisibility::SelfHitTestInvisible);
		bCampProsperityOpen = true;
	}
	else
	{
		if (CampProsperityPanel)
		{
			CampProsperityPanel->SetVisibility(ESlateVisibility::Collapsed);
		}
		bCampProsperityOpen = false;
	}
	// 图鉴播报挂起对账：非图鉴面板打开持挂起、全关恢复
	// （图鉴面板本身不挂起，见 Sync 实现注释）。
	SyncCodexAnnouncementSuspension();
}

void ULDTouchHUDWidget::HandleCampProsperityClosed()
{
	SetCampProsperityOpen(false);
}
void ULDTouchHUDWidget::EnsureCodexDrawerEntry()
{
	if (!Drawer || Drawer->Entries.Contains(ELDDrawerEntry::Codex))
	{
		return; // 默认 Entries 已含图鉴（纯 C++ 路径），无需注入
	}
	// 条目按钮已生成（WBP 预绑 Drawer 先行构造）时绝不注入，
	// 口径同成就注入：事后插入会让既有按钮错位映射，此路径
	// 需设计器在 Entries 里加 Codex。
	if (Drawer->GetWidgetFromName(TEXT("EntryButton_0")))
	{
		return;
	}
	// 插在「成就」之后（同属记录类入口）；无成就则插在「暂停」
	// 之前保暂停垫底，再无则追加。
	const int32 AchievementsIndex = Drawer->Entries.Find(ELDDrawerEntry::Achievements);
	const int32 PauseIndex = Drawer->Entries.Find(ELDDrawerEntry::Pause);
	if (AchievementsIndex != INDEX_NONE)
	{
		Drawer->Entries.Insert(ELDDrawerEntry::Codex, AchievementsIndex + 1);
	}
	else if (PauseIndex != INDEX_NONE)
	{
		Drawer->Entries.Insert(ELDDrawerEntry::Codex, PauseIndex);
	}
	else
	{
		Drawer->Entries.Add(ELDDrawerEntry::Codex);
	}
}

void ULDTouchHUDWidget::FixCodexDrawerEntryLabel()
{
	if (!Drawer)
	{
		return;
	}
	const int32 Index = Drawer->Entries.Find(ELDDrawerEntry::Codex);
	if (Index == INDEX_NONE)
	{
		return;
	}
	// EntryLabel 已有 Codex case，正常生成即有「图鉴」文案；
	// 此处只补空文案按钮（WBP 旧资产/注入时序兜底），口径同
	// 成就文案补丁，不误改既有条目。
	UButton* Btn = Cast<UButton>(Drawer->GetWidgetFromName(
		*FString::Printf(TEXT("EntryButton_%d"), Index)));
	UTextBlock* Label = Btn ? Cast<UTextBlock>(Btn->GetContent()) : nullptr;
	if (Label && Label->GetText().IsEmpty())
	{
		Label->SetText(FText::FromString(TEXT("图鉴")));
	}
}

void ULDTouchHUDWidget::EnsureCodexPanel()
{
	if (CodexPanel) return;
	// 懒创建、复用同一实例：首次点「图鉴」才建，之后只切显隐。
	CodexPanel = CreateHUDChild<ULDCodexWidget>(this);
	if (!CodexPanel) return;
	if (HUDCanvas && !CodexPanel->Slot)
	{
		HUDCanvas->AddChildToCanvas(CodexPanel.Get());
	}
	CodexPanel->OnClosed.AddUniqueDynamic(this, &ULDTouchHUDWidget::HandleCodexClosed);
	CodexPanel->BindToPlayer(Player.Get());
	CodexPanel->SetVisibility(ESlateVisibility::Collapsed);
	PlaceOnCanvas(CodexPanel.Get(), FAnchors(0.5f, 0.5f, 0.5f, 0.5f), FVector2D(0.5f, 0.5f),
		FVector2D::ZeroVector, FVector2D(1400.f, 880.f), FLDUILayoutSpec::ZDrawer + 10);
}

void ULDTouchHUDWidget::ToggleCodex()
{
	SetCodexOpen(!bCodexOpen);
}

void ULDTouchHUDWidget::SetCodexOpen(bool bOpen)
{
	if (bOpen)
	{
		CloseAllPanels(); // 十一面板互斥，不叠放
		EnsureCodexPanel();
		if (!CodexPanel)
		{
			// 玩家点了「图鉴」但面板没建出来：播错误音明确打开失败。
			if (ULDAudioManager* Audio = ULDAudioManager::Get(this))
			{
				Audio->PlayUIError();
			}
			return;
		}
		// 每次打开全量刷新：覆盖读档 ImportState 不广播、以及
		// 面板收起期间解锁未重建的条目变化。根
		// SelfHitTestInvisible：空白触摸穿透，战斗按钮常驻。
		CodexPanel->BindToPlayer(Player.Get());
		CodexPanel->RefreshAll();
		CodexPanel->SetVisibility(ESlateVisibility::SelfHitTestInvisible);
		bCodexOpen = true;
	}
	else
	{
		if (CodexPanel)
		{
			CodexPanel->SetVisibility(ESlateVisibility::Collapsed);
		}
		bCodexOpen = false;
	}
	// 图鉴播报挂起对账：非图鉴面板打开持挂起、全关恢复
	// （图鉴面板本身不挂起，见 Sync 实现注释）。
	SyncCodexAnnouncementSuspension();
}

void ULDTouchHUDWidget::HandleCodexClosed()
{
	SetCodexOpen(false);
}

void ULDTouchHUDWidget::EnsureSkillDrawerEntry()
{
	if (!Drawer || Drawer->Entries.Contains(ELDDrawerEntry::Skills))
	{
		return; // 默认 Entries 已含技能（纯 C++ 路径），无需注入
	}
	// 条目按钮已生成（WBP 预绑 Drawer 先行构造）时绝不注入，
	// 口径同成就/图鉴注入：事后插入会让既有按钮错位映射，此
	// 路径需设计器在 Entries 里加 Skills。
	if (Drawer->GetWidgetFromName(TEXT("EntryButton_0")))
	{
		return;
	}
	// 插在「图鉴」之后（同属记录/成长类入口）；无图鉴则插在
	// 「成就」之后，再无则「暂停」之前保暂停垫底，最后追加。
	const int32 CodexIndex = Drawer->Entries.Find(ELDDrawerEntry::Codex);
	const int32 AchievementsIndex = Drawer->Entries.Find(ELDDrawerEntry::Achievements);
	const int32 PauseIndex = Drawer->Entries.Find(ELDDrawerEntry::Pause);
	if (CodexIndex != INDEX_NONE)
	{
		Drawer->Entries.Insert(ELDDrawerEntry::Skills, CodexIndex + 1);
	}
	else if (AchievementsIndex != INDEX_NONE)
	{
		Drawer->Entries.Insert(ELDDrawerEntry::Skills, AchievementsIndex + 1);
	}
	else if (PauseIndex != INDEX_NONE)
	{
		Drawer->Entries.Insert(ELDDrawerEntry::Skills, PauseIndex);
	}
	else
	{
		Drawer->Entries.Add(ELDDrawerEntry::Skills);
	}
}

void ULDTouchHUDWidget::FixSkillDrawerEntryLabel()
{
	if (!Drawer)
	{
		return;
	}
	const int32 Index = Drawer->Entries.Find(ELDDrawerEntry::Skills);
	if (Index == INDEX_NONE)
	{
		return;
	}
	// EntryLabel 已有 Skills case，正常生成即有「技能」文案；
	// 此处只补空文案按钮（WBP 旧资产/注入时序兜底），口径同
	// 图鉴文案补丁，不误改既有条目。
	UButton* Btn = Cast<UButton>(Drawer->GetWidgetFromName(
		*FString::Printf(TEXT("EntryButton_%d"), Index)));
	UTextBlock* Label = Btn ? Cast<UTextBlock>(Btn->GetContent()) : nullptr;
	if (Label && Label->GetText().IsEmpty())
	{
		Label->SetText(FText::FromString(TEXT("技能")));
	}
}

void ULDTouchHUDWidget::EnsureSkillPanel()
{
	if (SkillPanel) return;
	// 懒创建、复用同一实例：首次点「技能」才建，之后只切显隐。
	SkillPanel = CreateHUDChild<ULDSkillWidget>(this);
	if (!SkillPanel) return;
	if (HUDCanvas && !SkillPanel->Slot)
	{
		HUDCanvas->AddChildToCanvas(SkillPanel.Get());
	}
	SkillPanel->OnClosed.AddUniqueDynamic(this, &ULDTouchHUDWidget::HandleSkillClosed);
	SkillPanel->BindToPlayer(Player.Get());
	SkillPanel->SetVisibility(ESlateVisibility::Collapsed);
	PlaceOnCanvas(SkillPanel.Get(), FAnchors(0.5f, 0.5f, 0.5f, 0.5f), FVector2D(0.5f, 0.5f),
		FVector2D::ZeroVector, FVector2D(1400.f, 880.f), FLDUILayoutSpec::ZDrawer + 10);
}

void ULDTouchHUDWidget::ToggleSkill()
{
	SetSkillOpen(!bSkillOpen);
}

void ULDTouchHUDWidget::SetSkillOpen(bool bOpen)
{
	if (bOpen)
	{
		CloseAllPanels(); // 十一面板互斥，不叠放
		EnsureSkillPanel();
		if (!SkillPanel)
		{
			// 玩家点了「技能」但面板没建出来：播错误音明确打开失败。
			if (ULDAudioManager* Audio = ULDAudioManager::Get(this))
			{
				Audio->PlayUIError();
			}
			return;
		}
		// 每次打开全量刷新：覆盖读档 ImportState 不广播、以及
		// 面板收起期间经验变化未重建。根 SelfHitTestInvisible：
		// 空白触摸穿透，战斗按钮常驻。
		SkillPanel->BindToPlayer(Player.Get());
		SkillPanel->RefreshAll();
		SkillPanel->SetVisibility(ESlateVisibility::SelfHitTestInvisible);
		bSkillOpen = true;
	}
	else
	{
		if (SkillPanel)
		{
			SkillPanel->SetVisibility(ESlateVisibility::Collapsed);
		}
		bSkillOpen = false;
	}
	// 图鉴播报挂起对账：非图鉴面板打开持挂起、全关恢复
	// （图鉴面板本身不挂起，见 Sync 实现注释）。
	SyncCodexAnnouncementSuspension();
}

void ULDTouchHUDWidget::HandleSkillClosed()
{
	SetSkillOpen(false);
}

void ULDTouchHUDWidget::EnsureForecastDrawerEntry()
{
	if (!Drawer || Drawer->Entries.Contains(ELDDrawerEntry::Forecast))
	{
		return; // 默认 Entries 已含预报（纯 C++ 路径），无需注入
	}
	// 条目按钮已生成（WBP 预绑 Drawer 先行构造）时绝不注入，
	// 口径同成就/图鉴/技能注入：事后插入会让既有按钮错位映射，
	// 此路径需设计器在 Entries 里加 Forecast。
	if (Drawer->GetWidgetFromName(TEXT("EntryButton_0")))
	{
		return;
	}
	// 插在「技能」之后（同属记录/查询类入口）；无技能则插在
	// 「图鉴」之后，再无则「暂停」之前保暂停垫底，最后追加。
	const int32 SkillsIndex = Drawer->Entries.Find(ELDDrawerEntry::Skills);
	const int32 CodexIndex = Drawer->Entries.Find(ELDDrawerEntry::Codex);
	const int32 PauseIndex = Drawer->Entries.Find(ELDDrawerEntry::Pause);
	if (SkillsIndex != INDEX_NONE)
	{
		Drawer->Entries.Insert(ELDDrawerEntry::Forecast, SkillsIndex + 1);
	}
	else if (CodexIndex != INDEX_NONE)
	{
		Drawer->Entries.Insert(ELDDrawerEntry::Forecast, CodexIndex + 1);
	}
	else if (PauseIndex != INDEX_NONE)
	{
		Drawer->Entries.Insert(ELDDrawerEntry::Forecast, PauseIndex);
	}
	else
	{
		Drawer->Entries.Add(ELDDrawerEntry::Forecast);
	}
}

void ULDTouchHUDWidget::FixForecastDrawerEntryLabel()
{
	if (!Drawer)
	{
		return;
	}
	const int32 Index = Drawer->Entries.Find(ELDDrawerEntry::Forecast);
	if (Index == INDEX_NONE)
	{
		return;
	}
	// EntryLabel 已有 Forecast case，正常生成即有「预报」文案；
	// 此处只补空文案按钮（WBP 旧资产/注入时序兜底），口径同
	// 技能文案补丁，不误改既有条目。
	UButton* Btn = Cast<UButton>(Drawer->GetWidgetFromName(
		*FString::Printf(TEXT("EntryButton_%d"), Index)));
	UTextBlock* Label = Btn ? Cast<UTextBlock>(Btn->GetContent()) : nullptr;
	if (Label && Label->GetText().IsEmpty())
	{
		Label->SetText(FText::FromString(TEXT("预报")));
	}
}

void ULDTouchHUDWidget::EnsureWeatherForecastPanel()
{
	if (WeatherForecastPanel) return;
	// 懒创建、复用同一实例：首次点「预报」才建，之后只切显隐。
	WeatherForecastPanel = CreateHUDChild<ULDWeatherForecastWidget>(this);
	if (!WeatherForecastPanel) return;
	if (HUDCanvas && !WeatherForecastPanel->Slot)
	{
		HUDCanvas->AddChildToCanvas(WeatherForecastPanel.Get());
	}
	WeatherForecastPanel->OnClosed.AddUniqueDynamic(this, &ULDTouchHUDWidget::HandleWeatherForecastClosed);
	WeatherForecastPanel->BindToPlayer(Player.Get());
	WeatherForecastPanel->SetVisibility(ESlateVisibility::Collapsed);
	PlaceOnCanvas(WeatherForecastPanel.Get(), FAnchors(0.5f, 0.5f, 0.5f, 0.5f), FVector2D(0.5f, 0.5f),
		FVector2D::ZeroVector, FVector2D(1400.f, 880.f), FLDUILayoutSpec::ZDrawer + 10);
}

void ULDTouchHUDWidget::ToggleWeatherForecast()
{
	SetWeatherForecastOpen(!bWeatherForecastOpen);
}

void ULDTouchHUDWidget::SetWeatherForecastOpen(bool bOpen)
{
	if (bOpen)
	{
		CloseAllPanels(); // 十一面板互斥，不叠放
		EnsureWeatherForecastPanel();
		if (!WeatherForecastPanel)
		{
			// 玩家点了「预报」但面板没建出来：播错误音明确打开失败。
			if (ULDAudioManager* Audio = ULDAudioManager::Get(this))
			{
				Audio->PlayUIError();
			}
			return;
		}
		// 每次打开先静默重算一次（覆盖睡眠/读档跳时后 60s
		// 安全网未到、缓存仍是旧天数；不允许播报，不弹 Toast），
		// 再全量刷新。根 SelfHitTestInvisible：空白触摸穿透，
		// 战斗按钮常驻、物品栏不受影响。
		if (ULDWeatherForecastComponent* Forecast = BoundWeatherForecast.Get())
		{
			Forecast->RefreshForecast(/*bAllowBroadcast=*/false);
		}
		WeatherForecastPanel->BindToPlayer(Player.Get());
		WeatherForecastPanel->RefreshAll();
		WeatherForecastPanel->SetVisibility(ESlateVisibility::SelfHitTestInvisible);
		bWeatherForecastOpen = true;
	}
	else
	{
		if (WeatherForecastPanel)
		{
			WeatherForecastPanel->SetVisibility(ESlateVisibility::Collapsed);
		}
		bWeatherForecastOpen = false;
	}
	// 图鉴播报挂起对账：非图鉴面板打开持挂起、全关恢复
	// （图鉴面板本身不挂起，见 Sync 实现注释）。
	SyncCodexAnnouncementSuspension();
}

void ULDTouchHUDWidget::HandleWeatherForecastClosed()
{
	SetWeatherForecastOpen(false);
}

void ULDTouchHUDWidget::EnsureFastTravelPanel()
{
	if (FastTravelPanel) return;
	// 懒创建、复用同一实例：首次交互路牌才建，之后只切显隐/换牌。
	FastTravelPanel = CreateHUDChild<ULDFastTravelWidget>(this);
	if (!FastTravelPanel) return;
	if (HUDCanvas && !FastTravelPanel->Slot)
	{
		HUDCanvas->AddChildToCanvas(FastTravelPanel.Get());
	}
	FastTravelPanel->OnClosed.AddUniqueDynamic(this, &ULDTouchHUDWidget::HandleFastTravelClosed);
	FastTravelPanel->OnTravelFailed.AddUniqueDynamic(this, &ULDTouchHUDWidget::HandleFastTravelFailed);
	FastTravelPanel->BindToPlayer(Player.Get());
	FastTravelPanel->SetVisibility(ESlateVisibility::Collapsed);
	PlaceOnCanvas(FastTravelPanel.Get(), FAnchors(0.5f, 0.5f, 0.5f, 0.5f), FVector2D(0.5f, 0.5f),
		FVector2D::ZeroVector, FVector2D(1400.f, 880.f), FLDUILayoutSpec::ZDrawer + 10);
}

bool ULDTouchHUDWidget::OpenFastTravel(ALDFastTravelSign* Sign)
{
	if (!Sign) return false;
	// 同牌重复交互（面板已开）：只刷新不关了重开
	if (bFastTravelOpen && FastTravelPanel && FastTravelPanel->IsBoundTo(Sign))
	{
		FastTravelPanel->RefreshAll();
		SyncCodexAnnouncementSuspension();
		return true;
	}
	CloseAllPanels(); // 与十一面板及储物/交易互斥，不叠放
	EnsureFastTravelPanel();
	if (!FastTravelPanel)
	{
		// 面板没建出来：播错误音明确打开失败，不假装已开面板
		if (ULDAudioManager* Audio = ULDAudioManager::Get(this))
		{
			Audio->PlayUIError();
		}
		return false;
	}
	FastTravelPanel->BindToPlayer(Player.Get());
	FastTravelPanel->SetSign(Sign);
	FastTravelPanel->SetVisibility(ESlateVisibility::SelfHitTestInvisible);
	bFastTravelOpen = true;
	SyncCodexAnnouncementSuspension(); // 非图鉴面板打开，挂起图鉴播报
	return true;
}

void ULDTouchHUDWidget::SetFastTravelOpen(bool bOpen)
{
	if (bOpen)
	{
		// 无路牌上下文的打开无意义（开面板必须经 OpenFastTravel
		// 传入出发牌）：播错误音明确失败，不开空面板
		if (ULDAudioManager* Audio = ULDAudioManager::Get(this))
		{
			Audio->PlayUIError();
		}
		return;
	}
	if (FastTravelPanel)
	{
		FastTravelPanel->CloseSession(); // 清出发路牌，防旧牌残留误传
		FastTravelPanel->SetVisibility(ESlateVisibility::Collapsed);
	}
	bFastTravelOpen = false;
	// 图鉴播报挂起对账：非图鉴面板打开持挂起、全关恢复
	// （图鉴面板本身不挂起，见 Sync 实现注释）。
	SyncCodexAnnouncementSuspension();
}

void ULDTouchHUDWidget::HandleFastTravelClosed()
{
	SetFastTravelOpen(false);
}

void ULDTouchHUDWidget::HandleFastTravelFailed(FText Reason)
{
	// 点选失败原因转 Toast（错误音面板已播）。路牌侧
	// OnTravelMessage 同文案在此之前已到一遍，单槽覆盖同文案
	// 不双显；本回调保证面板侧失败路径必有提示。
	if (!Reason.IsEmpty())
	{
		ShowToast(Reason);
	}
}


void ULDTouchHUDWidget::EnsureStorageChestPanel()
{
	if (StorageChestPanel) return;
	// 懒创建、复用同一实例：首次开箱才建，之后只切显隐/换箱。
	StorageChestPanel = CreateHUDChild<ULDStorageChestWidget>(this);
	if (!StorageChestPanel) return;
	if (HUDCanvas && !StorageChestPanel->Slot)
	{
		HUDCanvas->AddChildToCanvas(StorageChestPanel.Get());
	}
	StorageChestPanel->OnClosed.AddUniqueDynamic(this, &ULDTouchHUDWidget::HandleStorageChestClosed);
	StorageChestPanel->BindToPlayer(Player.Get());
	StorageChestPanel->SetVisibility(ESlateVisibility::Collapsed);
	PlaceOnCanvas(StorageChestPanel.Get(), FAnchors(0.5f, 0.5f, 0.5f, 0.5f), FVector2D(0.5f, 0.5f),
		FVector2D::ZeroVector, FVector2D(1400.f, 880.f), FLDUILayoutSpec::ZDrawer + 10);
}

bool ULDTouchHUDWidget::OpenStorageChest(ALDStorageChest* Chest)
{
	if (!Chest) return false;
	// 同箱重复交互（面板已开）：只刷新不合盖重开，盖保持开着
	if (bStorageChestOpen && StorageChestPanel && StorageChestPanel->IsBoundTo(Chest))
	{
		StorageChestPanel->RefreshAll();
		SyncCodexAnnouncementSuspension();
		return true;
	}
	CloseAllPanels(); // 与背包/设置/制作等面板互斥，不叠放
	EnsureStorageChestPanel();
	if (!StorageChestPanel)
	{
		// 面板没建出来：播错误音明确打开失败，调用方（主角）
		// 收到 false 后合盖，不留假开箱状态
		if (ULDAudioManager* Audio = ULDAudioManager::Get(this))
		{
			Audio->PlayUIError();
		}
		return false;
	}
	StorageChestPanel->BindToPlayer(Player.Get());
	StorageChestPanel->SetChest(Chest);
	StorageChestPanel->SetVisibility(ESlateVisibility::SelfHitTestInvisible);
	bStorageChestOpen = true;
	SyncCodexAnnouncementSuspension(); // 非图鉴面板打开，挂起图鉴播报
	return true;
}

bool ULDTouchHUDWidget::OpenRootCellar(ALDRootCellar* Cellar)
{
	if (!Cellar) return false;
	// 同窖重复交互（面板已开）：只刷新不合盖重开，盖保持开着
	if (bStorageChestOpen && StorageChestPanel
		&& StorageChestPanel->IsBoundToCellar(Cellar))
	{
		StorageChestPanel->RefreshAll();
		SyncCodexAnnouncementSuspension();
		return true;
	}
	CloseAllPanels(); // 与背包/设置/制作等面板互斥，不叠放
	EnsureStorageChestPanel();
	if (!StorageChestPanel)
	{
		if (ULDAudioManager* Audio = ULDAudioManager::Get(this))
		{
			Audio->PlayUIError();
		}
		return false;
	}
	StorageChestPanel->BindToPlayer(Player.Get());
	StorageChestPanel->SetCellar(Cellar);
	StorageChestPanel->SetVisibility(ESlateVisibility::SelfHitTestInvisible);
	bStorageChestOpen = true;
	SyncCodexAnnouncementSuspension();
	return true;
}

void ULDTouchHUDWidget::SetStorageChestOpen(bool bOpen)
{
	if (bOpen)
	{
		// 无箱子上下文的打开无意义（开箱必须经 OpenStorageChest
		// 传入箱子）：播错误音明确失败，不开空面板
		if (ULDAudioManager* Audio = ULDAudioManager::Get(this))
		{
			Audio->PlayUIError();
		}
		return;
	}
	if (StorageChestPanel)
	{
		StorageChestPanel->CloseChestSession(); // 合盖+解绑箱子委托
		StorageChestPanel->SetVisibility(ESlateVisibility::Collapsed);
	}
	bStorageChestOpen = false;
	// 图鉴播报挂起对账：非图鉴面板打开持挂起、全关恢复
	// （图鉴面板本身不挂起，见 Sync 实现注释）。
	SyncCodexAnnouncementSuspension();
}

void ULDTouchHUDWidget::HandleStorageChestClosed()
{
	SetStorageChestOpen(false);
}

void ULDTouchHUDWidget::EnsureDogSaddlebagPanel()
{
	if (DogSaddlebagPanel) return;
	// 懒创建、复用同一实例：首次打开鞍袋才建，之后只切显隐/换犬。
	DogSaddlebagPanel = CreateHUDChild<ULDDogSaddlebagWidget>(this);
	if (!DogSaddlebagPanel) return;
	if (HUDCanvas && !DogSaddlebagPanel->Slot)
	{
		HUDCanvas->AddChildToCanvas(DogSaddlebagPanel.Get());
	}
	DogSaddlebagPanel->OnClosed.AddUniqueDynamic(this, &ULDTouchHUDWidget::HandleDogSaddlebagClosed);
	DogSaddlebagPanel->OnAccessLost.AddUniqueDynamic(this, &ULDTouchHUDWidget::HandleDogSaddlebagAccessLost);
	DogSaddlebagPanel->BindToPlayer(Player.Get());
	DogSaddlebagPanel->SetVisibility(ESlateVisibility::Collapsed);
	PlaceOnCanvas(DogSaddlebagPanel.Get(), FAnchors(0.5f, 0.5f, 0.5f, 0.5f), FVector2D(0.5f, 0.5f),
		FVector2D::ZeroVector, FVector2D(1400.f, 880.f), FLDUILayoutSpec::ZDrawer + 10);
}

bool ULDTouchHUDWidget::OpenDogSaddlebag()
{
	// 先分因判定再关其他面板：不可用时背包保持打开，玩家
	// 看完 Toast 还能继续用背包（不为一次失败关掉当前面板）。
	ALDCompanionDog* Dog = nullptr;
	FString Reason;
	const ELDDogSaddlebagAccess Access =
		ULDDogSaddlebagWidget::CheckAccess(Player.Get(), Dog, Reason);
	if (Access != ELDDogSaddlebagAccess::Ok
		&& Access != ELDDogSaddlebagAccess::WithdrawOnly)
	{
		if (ULDAudioManager* Audio = ULDAudioManager::Get(this))
		{
			Audio->PlayUIError();
		}
		ShowToast(FText::FromString(Reason));
		return false;
	}
	// 同犬重复打开（面板已开）：只刷新不重开
	if (bDogSaddlebagOpen && DogSaddlebagPanel
		&& DogSaddlebagPanel->IsBoundTo(Dog))
	{
		DogSaddlebagPanel->RefreshAll();
		SyncCodexAnnouncementSuspension();
		return true;
	}
	CloseAllPanels(); // 与背包/设置/制作等面板互斥，不叠放
	EnsureDogSaddlebagPanel();
	if (!DogSaddlebagPanel)
	{
		// 面板没建出来：播错误音明确打开失败，不留假开状态
		if (ULDAudioManager* Audio = ULDAudioManager::Get(this))
		{
			Audio->PlayUIError();
		}
		return false;
	}
	DogSaddlebagPanel->BindToPlayer(Player.Get());
	DogSaddlebagPanel->SetDog(Dog);
	DogSaddlebagPanel->SetVisibility(ESlateVisibility::SelfHitTestInvisible);
	bDogSaddlebagOpen = true;
	SyncCodexAnnouncementSuspension(); // 非图鉴面板打开，挂起图鉴播报
	return true;
}

void ULDTouchHUDWidget::SetDogSaddlebagOpen(bool bOpen)
{
	if (bOpen)
	{
		// 打开必须经 OpenDogSaddlebag 做可用性判定：无上下文
		// 直开无意义，播错误音明确失败，不开空面板（同储物箱）
		if (ULDAudioManager* Audio = ULDAudioManager::Get(this))
		{
			Audio->PlayUIError();
		}
		return;
	}
	if (DogSaddlebagPanel)
	{
		DogSaddlebagPanel->CloseSession(); // 解绑犬侧委托
		DogSaddlebagPanel->SetVisibility(ESlateVisibility::Collapsed);
	}
	bDogSaddlebagOpen = false;
	// 图鉴播报挂起对账：非图鉴面板打开持挂起、全关恢复
	SyncCodexAnnouncementSuspension();
}

void ULDTouchHUDWidget::HandleDogSaddlebagClosed()
{
	SetDogSaddlebagOpen(false);
}

void ULDTouchHUDWidget::HandleDogSaddlebagAccessLost(FText Reason)
{
	// 打开期间犬倒地/超距：先关面板再 Toast 分因（单槽覆盖，
	// 不弹窗；关面板不广播 OnClosed，无回路）
	SetDogSaddlebagOpen(false);
	ShowToast(Reason);
}

void ULDTouchHUDWidget::HandleDogSaddlebagRequested()
{
	OpenDogSaddlebag();
}

void ULDTouchHUDWidget::EnsureTradePanel()
{
	if (TradePanel) return;
	// 懒创建、复用同一实例：首次交易才建，之后只切显隐/换游商。
	TradePanel = CreateHUDChild<ULDTradeWidget>(this);
	if (!TradePanel) return;
	if (HUDCanvas && !TradePanel->Slot)
	{
		HUDCanvas->AddChildToCanvas(TradePanel.Get());
	}
	// OnClosed 覆盖关闭钮与游商入夜离场（面板自绑
	// OnPresenceChanged，离场广播 OnClosed，见 LDTradeWidget）：
	// HUD 收到即收起并 CloseTradeSession 解绑，不留空面板。
	TradePanel->OnClosed.AddUniqueDynamic(this, &ULDTouchHUDWidget::HandleTradeClosed);
	TradePanel->BindToPlayer(Player.Get());
	TradePanel->SetVisibility(ESlateVisibility::Collapsed);
	PlaceOnCanvas(TradePanel.Get(), FAnchors(0.5f, 0.5f, 0.5f, 0.5f), FVector2D(0.5f, 0.5f),
		FVector2D::ZeroVector, FVector2D(1400.f, 880.f), FLDUILayoutSpec::ZDrawer + 10);
}

bool ULDTouchHUDWidget::OpenTrade(ALDWanderingTrader* Trader)
{
	if (!Trader) return false;
	// 同游商重复交互（面板已开）：只刷新不关了重开
	if (bTradeOpen && TradePanel && TradePanel->IsBoundTo(Trader))
	{
		TradePanel->RefreshAll();
		SyncCodexAnnouncementSuspension();
		return true;
	}
	CloseAllPanels(); // 与背包/设置/制作/储物箱等面板互斥，不叠放
	EnsureTradePanel();
	if (!TradePanel)
	{
		// 面板没建出来：播错误音明确打开失败，调用方（主角）
		// 收到 false 后同样播错误音，不假装已开面板
		if (ULDAudioManager* Audio = ULDAudioManager::Get(this))
		{
			Audio->PlayUIError();
		}
		return false;
	}
	TradePanel->BindToPlayer(Player.Get());
	TradePanel->SetTrader(Trader);
	TradePanel->SetVisibility(ESlateVisibility::SelfHitTestInvisible);
	bTradeOpen = true;
	SyncCodexAnnouncementSuspension(); // 非图鉴面板打开，挂起图鉴播报
	return true;
}

void ULDTouchHUDWidget::SetTradeOpen(bool bOpen)
{
	if (bOpen)
	{
		// 无游商上下文的打开无意义（交易必须经 OpenTrade 传入
		// 游商）：播错误音明确失败，不开空面板
		if (ULDAudioManager* Audio = ULDAudioManager::Get(this))
		{
			Audio->PlayUIError();
		}
		return;
	}
	if (TradePanel)
	{
		TradePanel->CloseTradeSession(); // 解绑游商库存/到场委托
		TradePanel->SetVisibility(ESlateVisibility::Collapsed);
	}
	bTradeOpen = false;
	// 图鉴播报挂起对账：非图鉴面板打开持挂起、全关恢复
	// （图鉴面板本身不挂起，见 Sync 实现注释）。
	SyncCodexAnnouncementSuspension();
}

void ULDTouchHUDWidget::HandleTradeClosed()
{
	SetTradeOpen(false);
}

void ULDTouchHUDWidget::BindAchievementComponent(ULDAchievementComponent* InAchievement)
{
	if (BoundAchievement.Get() == InAchievement) return;
	UnbindAchievementComponent();
	if (InAchievement)
	{
		InAchievement->OnAchievementUnlocked.AddUniqueDynamic(
			this, &ULDTouchHUDWidget::HandleAchievementUnlocked);
	}
	BoundAchievement = InAchievement;
}

void ULDTouchHUDWidget::UnbindAchievementComponent()
{
	if (ULDAchievementComponent* Old = BoundAchievement.Get())
	{
		Old->OnAchievementUnlocked.RemoveDynamic(
			this, &ULDTouchHUDWidget::HandleAchievementUnlocked);
	}
	BoundAchievement.Reset();
}

void ULDTouchHUDWidget::HandleAchievementUnlocked(FName /*AchievementId*/,
	FText Title, FText /*Description*/)
{
	// 静默口径：只走既有单槽 Toast、Normal 风格（bUrgent=false），
	// 不弹窗不闪烁；与钓鱼提示互覆盖可接受（成就低频）。
	ShowToast(FText::Format(
		FText::FromString(TEXT("成就解锁：{0}")), Title));
}
void ULDTouchHUDWidget::BindCodexComponent(ULDCodexComponent* InCodex)
{
	if (BoundCodex.Get() == InCodex)
	{
		// 同组件重复绑（构造/BindToPlayer 各扫一次）：委托
		// 已绑不重绑，只补一次挂起对账（面板先于绑定打开
		// 时此前无组件可挂，绑定当刻补 Begin）。
		SyncCodexAnnouncementSuspension();
		return;
	}
	// 换绑先解旧：Unbind 内对旧组件配对 End 挂起，旧
	// Pawn/上一局的挂起计数不泄漏到新组件。
	UnbindCodexComponent();
	if (InCodex)
	{
		InCodex->OnEntryUnlocked.AddUniqueDynamic(
			this, &ULDTouchHUDWidget::HandleCodexEntryUnlocked);
	}
	BoundCodex = InCodex;
	// 先按当前面板/收纳盒/流程层状态对账挂起，再补播：
	// 主菜单/面板打开期间绑定时 Flush 为挂起中无操作，
	// 待播解锁延到全部关闭后合并播出，不在菜单上弹。
	SyncCodexAnnouncementSuspension();
	// HUD 就绪当刻补播早期解锁（开局营地等绑委托前解锁的条目）；
	// 挂起中为无操作，读档/面板挂起解除后自行合并播报
	if (InCodex) InCodex->FlushPendingAnnouncements();
}

void ULDTouchHUDWidget::UnbindCodexComponent()
{
	// 配对 End：HUD 销毁/换绑/新游戏时释放本 HUD 持有的
	// 那一次挂起，组件计数不残留（读档等其它挂起方的
	// 计数不受影响）；组件已先销毁则弱指针失效、只清
	// 标记。End 后待播解锁由组件排 0.8 秒合并播报，
	// 新 HUD 绑定时 Flush 可当刻播出，不丢不重。
	if (bCodexSuspensionHeld)
	{
		if (ULDCodexComponent* Held = CodexSuspensionComponent.Get())
		{
			Held->EndUnlockAnnouncementSuspension();
		}
		bCodexSuspensionHeld = false;
		CodexSuspensionComponent.Reset();
	}
	if (ULDCodexComponent* Old = BoundCodex.Get())
	{
		Old->OnEntryUnlocked.RemoveDynamic(
			this, &ULDTouchHUDWidget::HandleCodexEntryUnlocked);
	}
	BoundCodex.Reset();
}

void ULDTouchHUDWidget::SyncCodexAnnouncementSuspension()
{
	// 期望挂起 = 任一非图鉴面板打开 / 收纳盒展开 / 流程
	// 层（主菜单/暂停/死亡）打开。图鉴面板本身不计：
	// 面板内解锁刷新与 Toast 不延迟；收纳盒与图鉴面板
	// 同开（WBP 关掉点条目自动收起时）也不计收纳盒，
	// 以图鉴面板打开不挂起为准。暂停/死亡时世界定时器
	// 本就冻结、组件播报定时器不会在界面上触发，仍持
	// 挂起是为恢复同帧不立即播：End 后组件排 0.8 秒
	// 合并延迟，恢复游戏后稍晚合并播出。
	const bool bDesired =
		bSettingsOpen || bCraftBuildOpen || bBackpackOpen
		|| bQuestLogOpen || bWorldMapOpen || bRadioLogOpen
		|| bAchievementListOpen || bCampProsperityOpen
		|| bSkillOpen || bWeatherForecastOpen || bFastTravelOpen || bStorageChestOpen || bDogSaddlebagOpen
		|| bTradeOpen || bWatchtowerGarrisonOpen
		|| (bDrawerExpanded && !bCodexOpen)
		|| IsGameFlowOpen();
	// 持有组件已销毁（换 Pawn/切关卡顺序异常）：清标记，
	// 下面按期望对当前已绑组件重新 Begin，不向已销毁
	// 对象调 End、也不永久误以为还持有。
	if (bCodexSuspensionHeld && !CodexSuspensionComponent.IsValid())
	{
		bCodexSuspensionHeld = false;
		CodexSuspensionComponent.Reset();
	}
	if (bDesired && !bCodexSuspensionHeld)
	{
		// 尚未绑到图鉴组件（BindToPlayer 前先开面板）：
		// 不标记持有，绑定时 BindCodexComponent 再对账
		// 补 Begin，计数配对不虚增。
		if (ULDCodexComponent* Codex = BoundCodex.Get())
		{
			Codex->BeginUnlockAnnouncementSuspension();
			CodexSuspensionComponent = Codex;
			bCodexSuspensionHeld = true;
		}
	}
	else if (!bDesired && bCodexSuspensionHeld)
	{
		// 全部关闭后配对 End 恰好一次：组件计数归零时
		// 自行排 0.8 秒合并播报（与读档挂起叠加时等读档
		// End 后才播），HUD 不再调 Flush 防重复播。
		if (ULDCodexComponent* Held = CodexSuspensionComponent.Get())
		{
			Held->EndUnlockAnnouncementSuspension();
		}
		bCodexSuspensionHeld = false;
		CodexSuspensionComponent.Reset();
	}
	// 期望与持有一致时无操作：互斥切换/重复开关/10Hz
	// 兜底轮询都不重复 Begin、不漏 End。
}

void ULDTouchHUDWidget::HandleCodexEntryUnlocked(FName /*EntryId*/,
	ELDCodexCategory /*Category*/, FText Title, FText /*Description*/)
{
	// 静默口径：只走既有单槽 Toast、Normal 风格（bUrgent=false），
	// 不弹窗不闪烁；与成就/钓鱼提示互覆盖可接受（图鉴低频）。
	ShowToast(FText::Format(
		FText::FromString(TEXT("图鉴解锁：{0}")), Title));
}

void ULDTouchHUDWidget::HandleBossDefeatedForCodex()
{
	// 首领级感染者图鉴条目（绑定在血条扫描处，见
	// RefreshBossHealthBinding）。解锁幂等，池复用 Boss 多次
	// 被击败不重复广播。
	if (ALDPlayerCharacter* P = Player.Get())
	{
		if (ULDCodexComponent* Codex = P->Codex
			? P->Codex : P->FindComponentByClass<ULDCodexComponent>())
		{
			Codex->UnlockBySource(ELDCodexCategory::Infected, TEXT("Boss"));
		}
	}
}

int32 ULDTouchHUDWidget::RefreshBloodMoonBinding()
{
	UWorld* World = GetWorld();
	if (!World || !World->IsGameWorld()) return 0;
	// 全图只认一个管理器（GameMode 开机自动生成或关卡预置；
	// 误摆两个时只绑查到的第一个，存档收集同口径）。
	ALDBloodMoonManager* Found = Cast<ALDBloodMoonManager>(
		UGameplayStatics::GetActorOfClass(World, ALDBloodMoonManager::StaticClass()));
	int32 NewlyBound = 0;
	if (BoundBloodMoon.Get() != Found)
	{
		UnbindBloodMoon();
		if (Found)
		{
			Found->OnBloodMoonWarning.AddUniqueDynamic(
				this, &ULDTouchHUDWidget::HandleBloodMoonWarning);
			Found->OnBloodMoonStarted.AddUniqueDynamic(
				this, &ULDTouchHUDWidget::HandleBloodMoonStarted);
			Found->OnBloodMoonSurvived.AddUniqueDynamic(
				this, &ULDTouchHUDWidget::HandleBloodMoonSurvived);
			NewlyBound = 1;
		}
		BoundBloodMoon = Found;
	}
	EnsureStreamingRebindTimer();
	return NewlyBound;
}

void ULDTouchHUDWidget::UnbindBloodMoon()
{
	if (ALDBloodMoonManager* Old = BoundBloodMoon.Get())
	{
		Old->OnBloodMoonWarning.RemoveDynamic(
			this, &ULDTouchHUDWidget::HandleBloodMoonWarning);
		Old->OnBloodMoonStarted.RemoveDynamic(
			this, &ULDTouchHUDWidget::HandleBloodMoonStarted);
		Old->OnBloodMoonSurvived.RemoveDynamic(
			this, &ULDTouchHUDWidget::HandleBloodMoonSurvived);
	}
	BoundBloodMoon.Reset();
}

void ULDTouchHUDWidget::RefreshDistressBinding()
{
	RefreshDistressBindingInternal();
}

int32 ULDTouchHUDWidget::RefreshDistressBindingInternal()
{
	UWorld* World = GetWorld();
	if (!World || !World->IsGameWorld()) return 0;
	// 全图只认一个求救 Actor（关卡预置一个、运行时单例守卫
	// 停用误摆的第二个；只绑查到的第一个，同血月口径）。
	ALDDistressSignal* Found = Cast<ALDDistressSignal>(
		UGameplayStatics::GetActorOfClass(World, ALDDistressSignal::StaticClass()));
	int32 NewlyBound = 0;
	if (BoundDistress.Get() != Found)
	{
		UnbindDistress();
		if (Found)
		{
			Found->OnDistressMessage.AddUniqueDynamic(
				this, &ULDTouchHUDWidget::HandleDistressMessage);
			Found->OnRadioLogEntry.AddUniqueDynamic(
				this, &ULDTouchHUDWidget::HandleDistressRadioLog);
			NewlyBound = 1;
		}
		BoundDistress = Found;
	}
	// 顺带让当前主角补接围困怪回调+奖励委托（幂等）：HUD
	// 流式补绑扫描是求救 Actor 晚加载/换 Pawn 后最可靠的
	// 补接节拍，事件触发前接上围困怪回调不漏刷怪。主角
	// BeginPlay 与 Interact 分支另有两路补接（见主角侧）。
	if (Found && Player.IsValid())
	{
		Player->BindDistressSignalDelegates(Found);
	}
	EnsureStreamingRebindTimer();
	return NewlyBound;
}

void ULDTouchHUDWidget::UnbindDistress()
{
	if (ALDDistressSignal* Old = BoundDistress.Get())
	{
		Old->OnDistressMessage.RemoveDynamic(
			this, &ULDTouchHUDWidget::HandleDistressMessage);
		Old->OnRadioLogEntry.RemoveDynamic(
			this, &ULDTouchHUDWidget::HandleDistressRadioLog);
	}
	BoundDistress.Reset();
}

void ULDTouchHUDWidget::HandleDistressMessage(
	ALDDistressSignal* /*Event*/, FText Message)
{
	// 收到信号/救援成功/失败短句转既有单槽 Toast Normal
	// （不弹窗，战斗按钮/物品栏不受影响；文案事件侧已拼好）
	if (!Message.IsEmpty())
	{
		ShowToast(Message, 3.5f, /*bUrgent=*/false);
	}
}

void ULDTouchHUDWidget::HandleDistressRadioLog(
	ALDDistressSignal* /*Event*/, FText LogLine)
{
	if (LogLine.IsEmpty()) return;
	// 转电台面板追加行：面板未懒创建时先建隐藏实例存行
	// （AppendLogEntry 存清单、打开 RefreshAll 即显示，
	// 不等玩家先点开「聊天」才开始记日志）；面板建不出
	// 时落日志，不假装已写入面板。
	EnsureRadioLogPanel();
	if (RadioLogPanel)
	{
		RadioLogPanel->AppendLogEntry(LogLine);
	}
	else
	{
		UE_LOG(LogTemp, Log, TEXT("[LastDawn][DistressRadio] %s"),
			*LogLine.ToString());
	}
}

void ULDTouchHUDWidget::AppendRadioLogEntry(const FText& LogLine)
{
	// 外部事件电台日志统一入口（口径同 HandleDistressRadioLog）：
	// 面板未懒创建时先建隐藏实例存行，打开即显示；面板建不
	// 出时落日志，不假装已写入面板
	if (LogLine.IsEmpty()) return;
	EnsureRadioLogPanel();
	if (RadioLogPanel)
	{
		RadioLogPanel->AppendLogEntry(LogLine);
	}
	else
	{
		UE_LOG(LogTemp, Log, TEXT("[LastDawn][RadioLog] %s"),
			*LogLine.ToString());
	}
}

int32 ULDTouchHUDWidget::RefreshNightRaidReportBinding()
{
	UWorld* World = GetWorld();
	if (!World || !World->IsGameWorld()) return 0;
	// 全图只认一个夜袭管理器（与昼夜 SyncNightRaid 同口径；
	// 误摆两个时只绑查到的第一个）。
	ALDNightRaidManager* Found = Cast<ALDNightRaidManager>(
		UGameplayStatics::GetActorOfClass(World, ALDNightRaidManager::StaticClass()));
	int32 NewlyBound = 0;
	if (BoundNightRaid.Get() != Found)
	{
		UnbindNightRaidReport();
		if (Found)
		{
			Found->OnReportReady.AddUniqueDynamic(
				this, &ULDTouchHUDWidget::HandleNightRaidReport);
			NewlyBound = 1;
		}
		BoundNightRaid = Found;
	}
	// 晚绑定补显：HUD 在本夜结算后才创建/绑上时，读最近
	// 一夜战报补显一次。放在换绑判定之外每次 Refresh 都查：
	// BindToPlayer 早于构造时面板尚不存在，此时不标记已显、
	// 等 NativeConstruct/补绑定扫描面板就绪后再补（同一夜
	// 只补显一次，LastShownNightRaidReportDay 守卫防重弹；
	// 实时广播路径同步记天数，见 HandleNightRaidReport）。
	// 战报不进存档，跨局 bHasLastReport 为 false 不误补显。
	if (Found && Found->bHasLastReport
		&& Found->LastReport.DayCount != LastShownNightRaidReportDay
		&& NightRaidReportPanel && NightRaidReportText)
	{
		LastShownNightRaidReportDay = Found->LastReport.DayCount;
		ShowNightRaidReportText(Found->GetLastReportText());
	}
	EnsureStreamingRebindTimer();
	return NewlyBound;
}

void ULDTouchHUDWidget::UnbindNightRaidReport()
{
	if (ALDNightRaidManager* Old = BoundNightRaid.Get())
	{
		Old->OnReportReady.RemoveDynamic(
			this, &ULDTouchHUDWidget::HandleNightRaidReport);
	}
	BoundNightRaid.Reset();
}

void ULDTouchHUDWidget::HandleNightRaidReport(const FLDNightRaidReport& Report)
{
	// 只显示、绝不发奖：普通夜袭存活奖由昼夜->任务组件
	// 发放、血月存活奖由 OnBloodMoonSurvived 监听方发放，
	// 战报回调再发就是双重结算（见 Docs/NightRaidReport.md）。
	// 奖励 Toast 走既有通道与战报面板并列显示。
	LastShownNightRaidReportDay = Report.DayCount;
	ShowNightRaidReportText(ALDNightRaidManager::FormatReportText(Report));
}

void ULDTouchHUDWidget::ShowNightRaidReportText(const FText& ReportText)
{
	if (ReportText.IsEmpty()) return;
	if (!NightRaidReportPanel || !NightRaidReportText)
	{
		// WBP 未绑面板/构造前：退回既有 Toast 通道显示全文，
		// 不静默吞掉战报（多行在单行小条里可能截断，属
		// WBP 漏绑的降级，C++ 补建路径走下方正常面板）。
		ShowToast(ReportText, 7.0f, /*bUrgent=*/false);
		return;
	}
	NightRaidReportText->SetText(ReportText);
	// 非模态：整板 HitTestInvisible 不吃触摸，显示期间
	// 视角滑动/战斗按钮/物品栏照常可用；停留约 7 秒后
	// 定时器自动收起（新战报到达重置计时，不叠加面板）。
	NightRaidReportPanel->SetVisibility(ESlateVisibility::HitTestInvisible);
	if (UWorld* World = GetWorld())
	{
		World->GetTimerManager().SetTimer(NightRaidReportHideTimer,
			this, &ULDTouchHUDWidget::HideNightRaidReport,
			7.0f, /*bLoop=*/false);
	}
}

void ULDTouchHUDWidget::HideNightRaidReport()
{
	if (NightRaidReportPanel)
	{
		NightRaidReportPanel->SetVisibility(ESlateVisibility::Collapsed);
	}
}

void ULDTouchHUDWidget::HandleBloodMoonWarning(
	ALDBloodMoonManager* Manager, int32 /*BloodMoonDay*/)
{
	// 预警只走既有单槽 Toast（文案含血月天数，管理器统一拼），
	// 不弹窗、不闪烁；给玩家一整天备战。
	if (Manager)
	{
		ShowToast(Manager->GetWarningMessageText(), 5.f);
	}
}

void ULDTouchHUDWidget::HandleBloodMoonStarted(
	ALDBloodMoonManager* Manager, int32 /*BloodMoonDay*/)
{
	if (!Manager) return;
	ShowToast(FText::FromString(TEXT("血月升起：今夜尸潮加压，守住营地。")),
		4.f, /*bUrgent=*/true);
	// 刷怪加压：只抬同屏上限（TriggerSurge 超时自动恢复），
	// 不乘夜袭波次预算、不改刷怪倍率——血月夜与每 7 天夜袭
	// Boss 同夜叠加（LDNightRaidManager 第 7/14… 天最后一波
	// 带 Boss），再叠预算会双重加压、均衡档同屏与发烫都失控；
	// 上限抬高只是让环境怪与夜袭怪能同时在场，波次总量不变。
	// 名额按画质档缩放：流畅档减半（保帧不烫），均衡/极致
	// 用管理器建议值 GetCapBonus（默认 +6，均衡夜上限 20->26
	// 仅血月夜）。热降级静默口径不变，本处不读温度、不弹窗。
	int32 ExtraCap = Manager->GetCapBonus();
	if (ULDQualitySettings::GetCurrentTier() == ELDQualityTier::Smooth)
	{
		ExtraCap /= 2;
	}
	if (ExtraCap <= 0) return;
	ALDSpawnDirector* Director = Cast<ALDSpawnDirector>(
		UGameplayStatics::GetActorOfClass(this, ALDSpawnDirector::StaticClass()));
	if (!Director) return;
	// 持续时长 = 血月夜剩余真实秒数（昼夜 DayLengthSeconds
	// 折算；读档落血月夜中途补发 Started 时按剩余算，不整夜
	// 误抬到次日白天）。昼夜系统缺失时按整夜 11 游戏小时兜底。
	float RemainingGameHours = 11.f;
	float DayLengthSeconds = 1200.f;
	if (ALDDayNightCycle* DayNightActor = Cast<ALDDayNightCycle>(
		UGameplayStatics::GetActorOfClass(this, ALDDayNightCycle::StaticClass())))
	{
		DayLengthSeconds = FMath::Max(60.f, DayNightActor->DayLengthSeconds);
		const float TimeOfDay = DayNightActor->TimeOfDay;
		if (TimeOfDay >= ALDDayNightCycle::DuskHour)
		{
			RemainingGameHours = (24.f - TimeOfDay) + ALDDayNightCycle::DawnHour;
		}
		else if (TimeOfDay < ALDDayNightCycle::DawnHour)
		{
			RemainingGameHours = ALDDayNightCycle::DawnHour - TimeOfDay;
		}
	}
	const float DurationSeconds = FMath::Max(60.f,
		RemainingGameHours / 24.f * DayLengthSeconds);
	Director->TriggerSurge(ExtraCap, DurationSeconds);
}

void ULDTouchHUDWidget::HandleBloodMoonSurvived(
	ALDBloodMoonManager* Manager, int32 BloodMoonDay)
{
	// 黎明存活结算发奖（管理器保证一轮只广播一次、存档锚点
	// 防读档重复领）：废铁/旧世币随轮次递增并封顶，骨架值
	// 待真机手玩调。第 1 轮废铁 10/旧世币 5，每轮 +5/+3，
	// 封顶废铁 30/旧世币 20（再往后靠精英概率加压，奖励
	// 不无限涨防经济崩）。GrantItems 满包进溢出暂存不吞物；
	// Toast 报实际发放数。图鉴/成就暂无血月现成入口，不编造
	// 条目硬接（后续批次加条目时在此并列）。
	ALDPlayerCharacter* P = Player.Get();
	if (!Manager || !P || !P->InventoryComp) return;
	const int32 CycleDays = FMath::Max(1, Manager->CycleDays);
	const int32 CycleIndex = FMath::Max(1, BloodMoonDay / CycleDays);
	const int32 ScrapReward = FMath::Min(10 + (CycleIndex - 1) * 5, 30);
	const int32 CoinReward = FMath::Min(5 + (CycleIndex - 1) * 3, 20);
	P->InventoryComp->GrantItems({
		FLDItemAmount(LDItems::ScrapItemId(), ScrapReward),
		FLDItemAmount(LDItems::OldCoinItemId(), CoinReward) });
	ShowToast(FText::FromString(FString::Printf(
		TEXT("熬过血月（第 %d 轮）：废铁 +%d，旧世币 +%d。"),
		CycleIndex, ScrapReward, CoinReward)), 5.f);
}

void ULDTouchHUDWidget::RefreshFastTravelSignBindings()
{
	RefreshFastTravelSignBindingsInternal();
}

int32 ULDTouchHUDWidget::RefreshFastTravelSignBindingsInternal()
{
	UWorld* World = GetWorld();
	if (!World || !World->IsGameWorld()) return 0;
	// 先清理失效条目（路牌流式卸载后弱引用失效），防数组只增
	// 不减；已绑路牌去重跳过。预绑全部在册路牌：走近解锁的
	// 消息发生在交互之前，不预绑就收不到解锁 Toast。
	BoundFastTravelSigns.RemoveAll(
		[](const TWeakObjectPtr<ALDFastTravelSign>& WeakSign)
		{
			return !WeakSign.IsValid();
		});
	int32 NewlyBound = 0;
	for (ALDFastTravelSign* Sign : ALDFastTravelSign::GetAllSigns())
	{
		if (!Sign) continue;
		// 真战斗守卫注入（单播委托）：未绑/绑到已销毁对象/绑的
		// 就是本 HUD 时（重）绑本守卫；蓝图子类 Class Defaults
		// 预绑了别的守卫则尊重它、不覆盖（代价：真战斗守卫不
		// 生效，须在蓝图守卫里合并判定，见路牌头文件注释）。
		if (!Sign->TravelGuard.IsBound()
			|| Sign->TravelGuard.GetUObject() == nullptr
			|| Sign->TravelGuard.GetUObject() == this)
		{
			Sign->TravelGuard.BindDynamic(
				this, &ULDTouchHUDWidget::HandleFastTravelGuard);
		}
		bool bAlreadyBound = false;
		for (const TWeakObjectPtr<ALDFastTravelSign>& WeakSign : BoundFastTravelSigns)
		{
			if (WeakSign.Get() == Sign) { bAlreadyBound = true; break; }
		}
		if (bAlreadyBound) continue;
		Sign->OnTravelMenuRequested.AddUniqueDynamic(
			this, &ULDTouchHUDWidget::HandleFastTravelMenuRequested);
		Sign->OnTravelMessage.AddUniqueDynamic(
			this, &ULDTouchHUDWidget::HandleFastTravelMessage);
		BoundFastTravelSigns.Add(Sign);
		++NewlyBound;
	}
	EnsureStreamingRebindTimer();
	return NewlyBound;
}

void ULDTouchHUDWidget::UnbindFastTravelSigns()
{
	for (const TWeakObjectPtr<ALDFastTravelSign>& WeakSign : BoundFastTravelSigns)
	{
		if (ALDFastTravelSign* Sign = WeakSign.Get())
		{
			Sign->OnTravelMenuRequested.RemoveDynamic(
				this, &ULDTouchHUDWidget::HandleFastTravelMenuRequested);
			Sign->OnTravelMessage.RemoveDynamic(
				this, &ULDTouchHUDWidget::HandleFastTravelMessage);
			// 真战斗守卫只解自己绑的（蓝图预绑的守卫不动）
			if (Sign->TravelGuard.GetUObject() == this)
			{
				Sign->TravelGuard.Unbind();
			}
		}
	}
	BoundFastTravelSigns.Reset();
}

void ULDTouchHUDWidget::HandleFastTravelMenuRequested(ALDFastTravelSign* Sign)
{
	// 路牌交互广播开面板（面板互斥/懒创建在 OpenFastTravel）；
	// 打开失败已播错误音，不再叠 Toast。
	OpenFastTravel(Sign);
}

void ULDTouchHUDWidget::HandleFastTravelMessage(FText Message)
{
	// 解锁/赶到/拒绝原因中文短句转既有单槽 Toast Normal 风格，
	// 不弹窗。解锁只走这一条（路牌 Unlock 广播 OnSignUnlocked
	// 后紧接着发本消息，不再单独绑 OnSignUnlocked 弹第二遍）。
	ShowToast(Message);
}

void ULDTouchHUDWidget::HandlePlayerAttackPerformedForTravelGuard(
	ALDWeaponBase* /*Weapon*/)
{
	if (UWorld* World = GetWorld())
	{
		LastPlayerAttackTimeForTravelGuard = World->GetTimeSeconds();
	}
}

void ULDTouchHUDWidget::HandlePlayerDamagedForTravelGuard(
	float /*FinalDamage*/, const FLDDamageInfo& /*Info*/)
{
	if (UWorld* World = GetWorld())
	{
		LastPlayerDamagedTimeForTravelGuard = World->GetTimeSeconds();
	}
}

bool ULDTouchHUDWidget::HandleFastTravelGuard(AActor* Traveler,
	ALDFastTravelSign* /*TargetSign*/)
{
	// 真战斗守卫（注入说明见头文件）：返回 true 放行。判定只
	// 在面板逐行预检/点选那一刻跑，0.25s 缓存防同帧连调重复
	// 全图扫；无世界/无旅行者不拦（路牌内置判定已先校验，
	// 守卫缺席不该把旅行全堵死）。
	UWorld* World = GetWorld();
	if (!World || !Traveler)
	{
		return true;
	}
	// 骑乘防御（面板层已三处把关，此处覆盖非面板直调
	// TravelToSign 的调用方）：骑乘中禁传、先下车再传，
	// 车停出发牌旁不丢。判定在 0.25s 缓存之前，上下车
	// 即时生效不吃旧缓存；拒绝短句同口径写回全部路牌
	if (MountedMotorcycle.IsValid())
	{
		for (const TWeakObjectPtr<ALDFastTravelSign>& WeakSign
			: BoundFastTravelSigns)
		{
			if (ALDFastTravelSign* Sign = WeakSign.Get())
			{
				Sign->GuardBlockMessage = FText::FromString(
					TEXT("骑乘中不能赶路，先下车再走。摩托车会停在这块路牌旁，不会丢。"));
			}
		}
		return false;
	}
	const double Now = World->GetTimeSeconds();
	FString BlockReason;
	bool bAllowed = true;
	if (Now >= LastTravelGuardCheckTime
		&& Now - LastTravelGuardCheckTime < FastTravelGuardCacheSeconds)
	{
		bAllowed = bLastTravelGuardAllowed;
		BlockReason = LastTravelGuardBlockReason;
	}
	else
	{
		if (Now - LastPlayerDamagedTimeForTravelGuard
			< FastTravelCombatWindowSeconds)
		{
			bAllowed = false;
			BlockReason = TEXT("刚挨了打，战斗还没结束，先脱离再赶路。");
		}
		else if (Now - LastPlayerAttackTimeForTravelGuard
			< FastTravelCombatWindowSeconds)
		{
			bAllowed = false;
			BlockReason = TEXT("刚出手，战斗还没结束，先脱离再赶路。");
		}
		else
		{
			// 锁定判定：35m 内有活感染者 AI 在 Chase/Attack
			//（正盯着玩家追/打；Patrol 路过不算，20m 内路过
			// 已被路牌近敌代理拦下）。Boss 是感染者子类同扫。
			TArray<AActor*> Infected;
			UGameplayStatics::GetAllActorsOfClass(
				this, ALDInfectedCharacter::StaticClass(), Infected);
			for (AActor* Actor : Infected)
			{
				const ALDInfectedCharacter* Enemy =
					Cast<ALDInfectedCharacter>(Actor);
				if (!Enemy || !Enemy->Survival
					|| !Enemy->Survival->IsAlive())
				{
					continue;
				}
				if (FVector::Dist2D(Enemy->GetActorLocation(),
					Traveler->GetActorLocation())
					> FastTravelGuardScanRadius)
				{
					continue;
				}
				const ALDInfectedAIController* AI =
					Cast<ALDInfectedAIController>(Enemy->GetController());
				if (AI && AI->State != ELDInfectedState::Patrol)
				{
					bAllowed = false;
					BlockReason =
						TEXT("有感染者正盯着你追，先甩掉它再赶路。");
					break;
				}
			}
		}
		LastTravelGuardCheckTime = Now;
		bLastTravelGuardAllowed = bAllowed;
		LastTravelGuardBlockReason = BlockReason;
	}
	if (!bAllowed)
	{
		// 拒绝短句写回全部已绑路牌：守卫委托只给目标牌、不给
		// 出发牌，而 GuardBlockMessage 读的是出发牌——八块牌
		// 同守卫同文案，逐块写回保证出发牌读到本原因。
		for (const TWeakObjectPtr<ALDFastTravelSign>& WeakSign
			: BoundFastTravelSigns)
		{
			if (ALDFastTravelSign* Sign = WeakSign.Get())
			{
				Sign->GuardBlockMessage =
					FText::FromString(BlockReason);
			}
		}
	}
	return bAllowed;
}


void ULDTouchHUDWidget::EnsureGameFlowPanel()
{
	if (!GameFlowPanel)
	{
		GameFlowPanel = CreateHUDChild<ULDGameFlowWidget>(this);
		if (!GameFlowPanel) return;
		if (HUDCanvas && !GameFlowPanel->Slot)
		{
			HUDCanvas->AddChildToCanvas(GameFlowPanel.Get());
		}
	}
	// 全屏覆盖层规格：WBP 预绑的也校正为全屏锚点 + 最高 Z
	// （与 ApplyLayout 同口径，宽高比变化时 ApplyLayout 再校正）。
	if (UCanvasPanelSlot* Slot = Cast<UCanvasPanelSlot>(GameFlowPanel->Slot.Get()))
	{
		Slot->SetAnchors(FAnchors(0.f, 0.f, 1.f, 1.f));
		Slot->SetOffsets(FMargin(0.f));
		Slot->SetZOrder(FLDUILayoutSpec::ZDrawer + 20);
	}
}

void ULDTouchHUDWidget::ClearHeldInputState()
{
	if (ALDPlayerCharacter* P = Player.Get())
	{
		P->SetSprinting(false);
		P->StopJumping();
	}
	// 流程层打开前清按住攻击状态（连发停）：UIOnly 期间
	// 松开事件进不了攻击钮，不清则恢复游戏后连发可能
	// 卡死。走 CancelAttackHeld 不调 StopFire，拉弓中
	// 打开暂停不会误放箭（弓拉弓状态本身无取消接口，
	// 恢复后仍拉着，见战斗组件 IsCurrentWeaponCharging）。
	if (ULDCombatComponent* Combat = BoundCombat.Get())
	{
		Combat->CancelAttackHeld();
	}
	if (UWorld* World = GetWorld())
	{
		World->GetTimerManager().ClearTimer(AttackRepeatTimer);
	}
	// 流程层打开（暂停/死亡）前清驾驶输入：UIOnly 期间手指
	// 松开事件进不了驾驶钮，不清则恢复游戏后油门可能卡死。
	if (ALDMotorcycle* Motorcycle = MountedMotorcycle.Get())
	{
		Motorcycle->SetDriveInput(0.f, 0.f, 0.f);
	}
	SetAiming(false);
}

void ULDTouchHUDWidget::ShowPauseMenu()
{
	// 暂停层打开前先关全部十一面板，不叠放（战斗按钮常驻不变，
	// 只是暂停期间流程层在上、输入切 UIOnly 点不到下层）。
	// 睡眠黑屏播放中先立即收幕（补发全黑结算），不残留在
	// 暂停界面之上、也不让世界定时器冻结把黑幕停在半透明。
	HideSleepFadeImmediately();
	ClearHeldInputState();
	CloseAllPanels();
	EnsureGameFlowPanel();
	if (!GameFlowPanel)
	{
		// 玩家点了「暂停」但流程层没建出来：播错误音明确失败，
		// 且不暂停世界，游戏照常进行（不把玩家锁死）。
		if (ULDAudioManager* Audio = ULDAudioManager::Get(this))
		{
			Audio->PlayUIError();
		}
		return;
	}
	GameFlowPanel->ShowPause();
	// 暂停界面打开持图鉴播报挂起（CloseAllPanels 已关
	// 面板并对账 End，此处按流程层打开重新 Begin；恢复
	// 游戏无关闭委托，靠 PollDirtyState 兜底 End）。
	SyncCodexAnnouncementSuspension();
}

bool ULDTouchHUDWidget::IsGameFlowOpen() const
{
	return GameFlowPanel && GameFlowPanel->IsFlowOpen();
}

bool ULDTouchHUDWidget::IsTutorialActive() const
{
	return TutorialHint && TutorialHint->IsTutorialActive();
}

void ULDTouchHUDWidget::HandlePlayerDeath()
{
	// 死亡界面打开前先收睡眠黑幕（补发全黑回调，床铺侧复查
	// 存活放弃结算），不残留在死亡界面之上。
	HideSleepFadeImmediately();
	ClearHeldInputState();
	CloseAllPanels();
	EnsureGameFlowPanel();
	if (!GameFlowPanel)
	{
		// 流程层建不出来就不暂停：GameMode 延迟重生计时器照常触发，
		// 自动营地重生兜底保留，不软锁在尸体状态。
		return;
	}
	// 真实死因：生存组件记录了最近一次扣血来源（感染者种类/Boss/
	// 毒液/饥饿/口渴/武器等），致命一击落账后才广播 OnDeath，
	// 此处读到的就是这一击的死因；来源不明时文本如实写未知。
	// 生存组件指针失效时传空，流程层显示未知死因兜底。
	GameFlowPanel->ShowDeath(BoundDeathSurvival.IsValid()
		? BoundDeathSurvival->GetDeathCauseText() : FText::GetEmpty());
	// 死亡界面打开持图鉴播报挂起（同暂停口径；重生关闭
	// 流程层无委托，靠 PollDirtyState 兜底 End 后合并播）。
	SyncCodexAnnouncementSuspension();
}

void ULDTouchHUDWidget::EnsureSleepFadeWidget()
{
	if (!SleepFadeWidget)
	{
		SleepFadeWidget = CreateHUDChild<ULDSleepFadeWidget>(this);
	}
	if (SleepFadeWidget)
	{
		SleepFadeWidget->OnFadeBlackReached.AddUniqueDynamic(
			this, &ULDTouchHUDWidget::HandleSleepFadeBlackReached);
		SleepFadeWidget->OnFadeFinished.AddUniqueDynamic(
			this, &ULDTouchHUDWidget::HandleSleepFadeFinished);
	}
}

bool ULDTouchHUDWidget::RequestSleepFade(ALDBedroll* Bedroll, AActor* /*Interactor*/)
{
	if (!Bedroll || IsGameFlowOpen())
	{
		return false; // 流程层打开（暂停/死亡/主菜单）不起播，床铺直接结算兜底
	}
	EnsureSleepFadeWidget();
	if (!SleepFadeWidget || SleepFadeWidget->IsPlaying())
	{
		return false; // 控件建不出/已在播放防重入，床铺直接结算兜底
	}
	// 先登记挂起床铺再起播：全黑回调据此执行结算。黑幕不进
	// HUDCanvas，直接 AddToViewport ZOrder 40 高于战斗区与
	// 收纳盒（控件播完自移除，下次起播重新入视口）。
	PendingSleepBedroll = Bedroll;
	if (!SleepFadeWidget->IsInViewport())
	{
		SleepFadeWidget->AddToViewport(40);
	}
	if (!SleepFadeWidget->PlaySleepFade())
	{
		PendingSleepBedroll.Reset();
		SleepFadeWidget->RemoveFromParent();
		return false;
	}
	return true;
}

void ULDTouchHUDWidget::HandleSleepFadeBlackReached()
{
	// 全黑时刻执行挂起的睡眠结算（SkipToDawn 跳变在黑幕下
	// 完成，玩家看不见）；床铺侧无挂起时忽略，防重复结算。
	if (ALDBedroll* Bedroll = PendingSleepBedroll.Get())
	{
		Bedroll->OnSleepFadeBlackReached();
	}
}

void ULDTouchHUDWidget::HandleSleepFadeFinished()
{
	PendingSleepBedroll.Reset();
}

void ULDTouchHUDWidget::HideSleepFadeImmediately()
{
	if (SleepFadeWidget && SleepFadeWidget->IsPlaying())
	{
		// 补发全黑（结算）+结束委托后自移除，不残留流程层上
		SleepFadeWidget->HideImmediately();
	}
	PendingSleepBedroll.Reset();
}

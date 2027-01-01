#pragma once
#include "CoreMinimal.h"
#include "Blueprint/UserWidget.h"
#include "UI/LDUICommon.h"
#include "UI/LDUILayout.h"
#include "TimerManager.h"
#include "World/LDFishingSpot.h" // FLDFishingCatchResult（钓鱼委托签名）
#include "Systems/LDInfectionComponent.h" // ELDInfectionStage（感染委托签名）
#include "Systems/LDMealBuffComponent.h" // ELDMealBuffKind（餐食增益委托签名）
#include "Systems/LDAmmoCoatingComponent.h" // ELDAmmoCoatingKind（涂层委托签名）
#include "Systems/LDWoundComponent.h" // ELDBleedingLevel/ELDFractureState（伤势委托签名）
#include "Systems/LDFoodSpoilageComponent.h" // ELDFoodFreshnessBand（快捷栏腐败标色委托签名）
#include "Systems/LDItemTypes.h" // FLDItemAmount（夜袭奖励委托签名）
#include "World/LDTripwireAlarm.h" // ALDTripwireAlarm（绊索委托签名/LocationLabel）
#include "World/LDSnareTrap.h" // ALDSnareTrap/ELDSnareTriggerResult（触发 Toast）
#include "World/LDWatchtower.h" // ALDWatchtower（警报委托签名/LocationLabel）

class ALDDeathCache; // 遗物包静态事件参数（只用指针，完整定义在 cpp）
#include "World/LDClimbable.h" // ALDClimbable（攀爬体力耗尽委托签名）
#include "World/LDRadiationZone.h" // ELDRadiationStage/ALDRadiationZone（辐射委托签名）
#include "Systems/LDCodexComponent.h" // ELDCodexCategory（图鉴解锁委托签名）
#include "Combat/LDCombatTypes.h" // FLDDamageInfo（快速旅行守卫受击委托签名）
#include "LDTouchHUDWidget.generated.h"

class UCanvasPanel;
class UTextBlock;
class UWidget;
class ULDSurvivalBarWidget;
class ULDHotbarWidget;
class ULDTouchButtonWidget;
class ULDSideDrawerWidget;
class ULDMinimapWidget;
class ULDQuestTrackerWidget;
class ULDVirtualJoystickWidget;
class ULDLookAreaWidget;
class ULDSettingsWidget;
class ULDCraftBuildWidget;
class ULDBackpackWidget;
class ULDQuestLogWidget;
class ULDWorldMapWidget;
class ULDRadioLogWidget;
class ULDAchievementListWidget;
class ULDCodexWidget;
class ULDSkillWidget;
class ULDWeatherForecastWidget;
class ULDFastTravelWidget;
class ULDCampProsperityWidget;
class ULDGameFlowWidget;
class ULDSleepFadeWidget;
class ALDBedroll;
class ULDTutorialHintWidget;
class ULDToastWidget;
class ULDBossHealthWidget;
class ULDCompassWidget;
class ULDScopeWidget;
class ULDStorageChestWidget;
class ALDStorageChest;
class ULDDogSaddlebagWidget;
class ULDTradeWidget;
class ALDWanderingTrader;
class ULDAchievementComponent;
class ULDStealthComponent;
class ULDCodexComponent;
class ALDBloodMoonManager;
class ALDFastTravelSign;
class ULDCampProsperityComponent;
class ULDQuestComponent;
class ULDCombatComponent;
class ULDWeaponModComponent;
class ALDWeaponBase;
class ULDDamageReceiverComponent; // 快速旅行真战斗守卫受击记时
class ULDSurvivalComponent;
class ULDInventoryComponent;
class ULDFoodSpoilageComponent;
class ALDPlayerCharacter;
class ALDDayNightCycle;
class ALDMotorcycle;
class ALDGenerator;
class ALDScarecrow;
class ULDWetnessComponent;
class ULDLightAttractionComponent;
class ULDAcidRainComponent;
class ULDColdSnapComponent;
class ULDWindFieldComponent;
class ULDSeasonComponent;
class ULDAmmoCoatingComponent;
class ULDWeatherForecastComponent;
class ALDRootCellar;
class ULDMapExplorationComponent;
class ALDDistressSignal;
class ALDNightRaidManager;
struct FLDNightRaidReport; // 夜袭战报委托参数（完整定义在 cpp include）
class UBorder;
class UButton;
class UScrollBox;
class ALDCampNpcCharacter;

DECLARE_DYNAMIC_MULTICAST_DELEGATE_OneParam(FLDOnAimChanged, bool, bAiming);
DECLARE_DYNAMIC_MULTICAST_DELEGATE_OneParam(FLDOnHUDHotbarSelection, int32, SelectedIndex);
DECLARE_DYNAMIC_MULTICAST_DELEGATE_TwoParams(FLDOnHUDHotbarSwap, int32, FromIndex, int32, ToIndex);
DECLARE_DYNAMIC_MULTICAST_DELEGATE_OneParam(FLDOnHUDDrawerEntry, ELDDrawerEntry, Entry);

// 触屏 HUD 主控件基类。硬规格（用户定版，见 LDUILayout.h 锚点总览）：
// - 战斗按钮（攻击/瞄准/跳跃/疾跑/切枪 + 次级采集/手电 + 投掷两钮）右下常驻，绝不进收纳盒；
// - 物品栏屏幕中间正下方 8 格；收纳盒左中只放非战斗功能；
// - 左摇杆 + 右半屏视角滑动；生存条左上脏刷新；小地图右上；
// - 任务追踪小地图正下方（ULDQuestTrackerWidget，事件驱动无 Tick，
//   BindToPlayer 转发主角 Quest 组件；无任务隐藏不占屏）；
// - 安全区内缩 + 横屏全屏（安卓沉浸式已在 DefaultEngine.ini 配）；
// - 主界面清爽：半透明低饱和末世配色，中心画面全让出。
//
// 两种用法：
// ①纯 C++：CreateWidget<ULDTouchHUDWidget> 后 AddToViewport，
//   NativeConstruct 自动按布局规格拼全部子控件（无贴图兜底视觉）；
// ②WBP 子类：设计器里放同名子控件换脏污纸质/金属贴图，
//   放在 CanvasPanel(HUDCanvas) 里则 C++ 仍按规格校正锚点/尺寸，
//   放在别的容器里则设计器布局优先、C++ 不动位置。
//
// 收纳盒点「设置」在 HUD 内开关画质三档面板（ULDSettingsWidget，懒创建
// 复用，居中 1100×760，不压右下战斗区；关闭后战斗按钮常驻不变），
// 点「制作/建造」同理开关 ULDCraftBuildWidget（居中 1400×880，右缘 2086
// 不进战斗区、下缘不压物品栏；放置模式只留底部放置条，摇杆/视角/战斗
// 全程可用）。点「背包」同理开关 ULDBackpackWidget（居中 1400×880），
// 点「任务」开关 ULDQuestLogWidget（任务分组/曙光一日，数据来自玩家
// Quest 组件）、点「地图」开关 ULDWorldMapWidget（内嵌放大版小地图+
// 八区名单，打开期间 1Hz 更新玩家位姿、关闭停表）、点「聊天」开关
// ULDRadioLogWidget（单机无联机聊天后端，如实为营地电台日志，
// 不假装能发消息）、点「成就」开关 ULDAchievementListWidget
// （成就分组列表/进度/解锁状态，数据来自玩家成就组件只读
// 接口）、点「营地」开关 ULDCampProsperityWidget（繁荣度等级/
// 评分构成/当前增益，数据来自玩家繁荣度组件只读接口，打开
// RefreshAll 内含复算）。十一面板互斥（开任一关其余，
// CloseAllPanels；储物箱/交易另行一并关，见下）。
// 收纳盒全部条目已在 HUD 内处理；OnDrawerEntryClicked 委托保留
// 兼容既有绑定，但当前无条目再走它广播。
//
// 储物箱面板（ULDStorageChestWidget）不进收纳盒：主角 Interact
// 命中箱子经 OpenStorageChest 懒创建打开（箱格+背包格两栏、
// 点格整格互转），与十一面板互斥（CloseAllPanels 一并关它并
// 合盖），暂停/死亡走 CloseAllPanels 自动关。伙伴犬鞍袋逐格
// 面板（ULDDogSaddlebagWidget）不进收纳盒：背包犬装备条
// 「打开鞍袋」经 OnDogSaddlebagRequested 转发 OpenDogSaddlebag
// 懒创建打开（鞍袋格+背包格两栏、点格整格互转、满包/满袋
// 部分转余量留源格），打开前分因判定（无犬/未收服/倒地/未装
// 鞍袋/损坏取空/犬不在身边 Toast 说明不开空面板，损坏有滞留
// 物仅取出打开），与十一面板及储物/交易互斥（CloseAllPanels
// 一并关并解绑犬委托），暂停/死亡自动关；打开期间犬倒地经
// 面板 OnAccessLost 关面板+Toast。游商交易面板
// （ULDTradeWidget）同理不进收纳盒：主角 Interact 命中游商经
// OpenTrade 懒创建打开（左买右卖、旧世币结算），与十一面板及
// 储物箱互斥（CloseAllPanels 一并关它并调 CloseTradeSession
// 解绑），暂停/死亡自动关；游商入夜离场由面板自绑
// OnPresenceChanged 广播 OnClosed，HUD 收起并解绑（见
// HandleTradeClosed），不留对着空气交易的面板。成就解锁 Toast：
// BindToPlayer 绑主角成就组件 OnAchievementUnlocked，回调走
// 既有 ShowToast「成就解锁：{标题}」Normal 风格（不弹窗、
// 不闪烁，与钓鱼反馈同单槽通道）。点「图鉴」开关
// ULDCodexWidget（四分类收集日志，数据来自玩家图鉴组件只读
// 接口）；图鉴解锁 Toast 同口径绑 OnEntryUnlocked 转
// 「图鉴解锁：{标题}」。图鉴播报挂起：任一非图鉴面板打开/
// 收纳盒展开/流程层（主菜单/暂停/死亡）打开期间 HUD 持
// 一次 BeginUnlockAnnouncementSuspension 压住解锁 Toast，
// 全部关闭后配对 End 由组件 0.8 秒合并播出；图鉴面板本身
// 打开不挂起（面板内刷新与 Toast 不延迟）。对账收敛于
// SyncCodexAnnouncementSuspension（期望状态式幂等，HUD
// 只持 0/1 次与读档挂起叠加），各面板开关末尾一行调用，
// 流程层内部关闭（继续/重生/恢复）无委托、借既有 10Hz
// 脏轮询兜底对账，无新增 Tick；换绑/销毁配对 End 防泄漏。点「技能」开关 ULDSkillWidget（五项
// 熟练度等级/经验进度条/当前增益实数，数据来自玩家技能组件
// 只读接口，增益文案直用组件 GetBenefitSummaryText 与升级
// Toast 同口径）。点「预报」开关 ULDWeatherForecastWidget
// （天气预报全文：五事件今日状态/明日风险区间/气象站精度
// 提示，数据来自玩家预报组件只读接口，打开前静默重算一次；
// 头条小字/边界 Toast/电台日志既有接线不变）。快速旅行面板（ULDFastTravelWidget）
// 不进收纳盒：主角 Interact 命中路牌经 OpenFastTravel 懒创建
// 打开（目的地列表/未解锁遮名/费用距离/不可传灰显原因），
// 与十一面板及储物/交易互斥（CloseAllPanels 一并关），暂停/
// 死亡自动关；路牌解锁/旅行消息预绑 GetAllSigns 转 Toast
// （走近解锁发生在交互之前，须预绑才收得到；流式后生成的
// 路牌由补绑定时器周期补绑，口径同绊索）。瞭望塔驻守面板
// 不进收纳盒：主角 Interact 命中塔经 OpenWatchtowerGarrison
// 懒创建打开（程序化拼装在本 HUD 内、无独立控件类，居中
// 1400×880 同其它面板规格，右缘不进战斗区、下缘不压物品栏，
// 战斗按钮常驻不被遮挡），与十一面板及储物/交易/快速旅行互斥
// （CloseAllPanels 一并关），暂停/死亡自动关。面板内：塔状态行
// （警戒开关/有效半径/驻守人选与生效状态）、存活 NPC 列表
// （点行指派：塔 AssignGarrison + NPC SetGarrisonDuty 真走向
// 塔基驻守，同一 NPC 原守的另一座塔先撤下）、撤下驻守钮、
// 警戒启用/停用钮（原 Interact 切换功能移入面板，HUD 未就绪
// 时主角分支回退旧切换行为）。指派/撤下/驻守生效走既有单槽
// ShowToast Normal（不弹窗；生效 Toast 绑塔 OnGarrisonChanged，
// 与警报委托同批绑定/解绑）。读档恢复：塔 ImportState 按
// GarrisonNpcId 对号重绑只记人选、不通知 NPC，本 HUD 借既有
// 流式补绑定时器（2~4 秒）对账塔侧指派与 NPC 职责，缺职责
// 补派、塔侧已撤/人已死清职责，读档后数秒内 NPC 自动回塔；
// 无新增 Tick/定时器。血月接线：扫描
// 绑定关卡 ALDBloodMoonManager（GameMode 开机自动生成），
// 预警转 Toast、开始时按画质档缩放调 SpawnDirector
// TriggerSurge 抬同屏上限（只抬上限不加夜袭预算，防与 7 天
// Boss 夜袭双重加压）、黎明存活发废铁/旧世币奖励并 Toast
// 报实际发放；全部静默走 Toast，不弹窗。
//
// 游戏流程层（ULDGameFlowWidget，主菜单/暂停/死亡）由本 HUD 持有：
// 构造完成先显示主菜单并暂停世界，收纳盒「暂停」条目打开暂停态，
// BindToPlayer 绑生存组件 OnDeath 打开死亡态（暂停冻结 GameMode 延迟
// 重生计时器，细节见 LDGameFlowWidget.h）。流程层全屏锚点、Z 高于
// 设置/制作面板与收纳盒；打开时先关全部十一面板不叠放。流程层创建
// 失败时不暂停，GameMode 自动重生等既有兜底原样保留。
//
// 新手引导（ULDTutorialHintWidget）由本 HUD 创建：上方中部小条
// （天数文本正下方），BindToPlayer 转发玩家，物品栏点选/攻击钮
// 按下转发推进事件，流程层打开时经 10Hz 脏轮询挂起隐藏。
// 引导自身 2Hz 定时器仅未完成期间运行，完成/跳过即停并持久化。
//
// Toast 轻提示（ULDToastWidget）由本 HUD 懒创建：上方中部、
// 引导条正下方，单槽覆盖式、定时器淡出、HitTestInvisible 不
// 吃触摸，不压底中物品栏与右下战斗常驻区。首个使用者是钓鱼
// 反馈：关卡内 ALDFishingSpot 的 OnFishingPrompt 文案通道
// （抛竿/咬钩/脱钩，脱钩三种成因靠它区分）+ OnFishingBite
// 标记咬钩紧急样式 + OnFishingCaught 拼渔获物品名×数量
// （Prompt 的渔获文案只有档位与数量、无物品名，故渔获单独
// 接并抑制紧随其后的那条 Prompt，防覆盖掉物品名）。钓点绑定
// 在 NativeConstruct 与 BindToPlayer 各扫一次关卡内已存在的
// 钓点（AddUnique 去重）；流式加载（World Partition/子关卡）
// 后生成的钓点由流式补绑定时器周期补绑（见绊索段同机制），
// 集成方也可调 RefreshFishingSpotBindings() 立即补绑。
//
// 物品栏数据（屏幕中间正下方快捷栏）：BindToPlayer 绑主角
// InventoryComp 的 OnInventoryChanged/OnHotbarChanged 事件驱动
// 回刷（逐格 GetHotbarStack + LDItems::ResolveIcon 填图标，
// 资产未导入图标为空、格子只显名称/数量）；触屏点选调
// Inventory.SelectHotbar、拖拽交换调 SwapHotbarBindings，
// 键鼠 1-8 同走 SelectHotbar 后选中框经 OnHotbarChanged 跟随。
// 程序同步选中框时以 bSyncingHotbarSelection 抑制点选逻辑防回环。
//
// 感染条（左上生存簇最底一条，体温条正下方）：BindToPlayer
// 绑主角 ULDInfectionComponent 的 OnInfectionChanged/
// OnStageChanged 事件驱动刷新（组件自身低频节流广播，HUD
// 不进 10Hz 轮询、无常驻 Tick）；感染为 0 整条+阶段标签
// Collapsed 保主界面清爽，>0 显示并按阶段着色（无症状暗紫灰
// 弱化/轻度病黄/中度锈橙/重度干血红），标签叠在条上显示
// 「感染 · 阶段名 数值」（阶段名走 GetStageDisplayName）。
// 静默口径：阶段跨越只变色，不弹 Toast、不播音。簇底约
// y=198，左中收纳盒上缘约 218，不挤战斗按钮与底中物品栏；
// 槽位固定，显隐不引起其余生存条跳动。换绑/销毁解绑防悬空；
// BindToPlayer 早于构造时委托先绑、NativeConstruct 补绑补刷
// （仿快捷栏口径）。主角未挂感染组件时整条保持隐藏。
//
// 餐食增益条（左上生存簇正下方一行小字，感染条槽位之下、
// 避开左中收纳盒标签竖条）：BindToPlayer 绑主角
// ULDMealBuffComponent 的 OnMealBuffStarted（吃下生效弹
// Toast「草药茶·暖胃 3 分钟」Normal 风格）/OnMealBuffExpired
// （到期轻提示，见 HandleMealBuffExpired 注释）/
// OnMealBuffsChanged（增益条事件驱动刷新）三条既有委托，
// 不轮询组件。生效增益一行并列显示「暖胃 2:41·饱腹 4:12」
// （剩余分:秒）；剩余时间靠仅增益生效期间运行的 1Hz 定时器
// 刷新（与组件自身 1Hz 结算同频，文案脏比较，无增益即停表
// 并整条 Collapsed 保清爽，槽位固定不引起生存条跳动）。
// HitTestInvisible 不吃触摸，不挡战斗按钮与底中物品栏；
// 收纳盒展开时其面板（Z 更高）会盖住小条左段，关盒即恢复，
// 不为此挪位。换绑/销毁解绑防悬空；BindToPlayer 早于构造时
// 委托先绑、NativeConstruct 补绑补刷（仿感染条口径）。
// 主角未挂餐食增益组件时整条保持隐藏、不弹 Toast。
//
// 营地繁荣度角标（右上任务追踪正下方一行小字，右缘与小
// 地图/任务追踪对齐）：BindToPlayer 绑主角
// ULDCampProsperityComponent 的 OnProsperityLevelChanged
// （升/掉级都发）事件驱动刷新，显示「营地 Lv.N · 等级名」
// （等级名走组件 GetLevelName，与繁荣度面板同源不另编；
// 同级评分涨跌不改角标文案、无需评分委托）。无 Tick：
// 事件为主，另加低频定时器兜底静默变化（组件首次复算
// 在 BeginPlay 后 2 秒且静默不广播、读档 ImportState
// 静默校准同理，纯事件会让角标停在旧等级；首拍绑定后
// 2.5 秒对齐首次静默复算，之后 10 秒一拍只读缓存等级
// 脏比较、无扫描，等级没变零重绘；解绑/销毁清表）。
// 绑定即刷一次覆盖先升级后绑 HUD 的顺序。纯展示
// HitTestInvisible 不吃触摸（二选一取
// 不挡触摸：角标落在右半屏视角滑动区，做成可点必然截走
// 该处滑动起手，且打开面板已有收纳盒「营地」入口，不为
// 点击牺牲不挡触摸）。标准档约 y504~540、x2336~2716：
// 不压小地图/任务追踪（其下缘 492）、顶中天数/引导/
// Toast/Boss 血条、右下战斗常驻（上缘约 y792）、底中
// 物品栏与骑乘油量条（右缘约 x2068）；紧凑档同公式
// y428~464，同样避开。槽位固定，任务追踪显隐不引起
// 角标跳动。换绑/销毁解绑防悬空；BindToPlayer 早于构造
// 时委托先绑、NativeConstruct 补绑补刷（仿餐食增益条
// 口径）。主角未挂繁荣度组件时整条保持隐藏。
//
// 绊索警报 Toast：关卡内 ALDTripwireAlarm 的
// OnTripwireTriggered 绑到 Toast 紧急样式（文案带
// LocationLabel 位置名，留空用通用文案；触发者不假定是
// 感染者，玩家/NPC 触发开关打开时文案同样成立）。绑定扫描
// 与钓鱼同口径：NativeConstruct 与 BindToPlayer 各扫一次
// 已存在的绊索（AddUnique 去重）；建造系统动态 Spawn 的
// 自建绊索靠建造完成后调 RefreshTripwireAlarmBindings()
// 立即补绑，流式加载（World Partition/子关卡）后生成的
// 预置绊索/钓点无人通知 HUD，靠流式补绑定时器兜底：HUD
// 存活期 2 秒一扫补绑未绑实例（弱指针集合去重、失效条目
// 顺带清理），连续 10 次无新增降到 4 秒一扫，有新增回
// 2 秒；NativeDestruct 清表，无 Tick、不高频轮询（单次
// 扫描只是两类 Actor 的类过滤迭代，实例个位数）。世界
// 暂停时定时器随之暂停，暂停/死亡不弹 Toast 仍靠 Toast
// SetSuspended 既有守卫，本机制只补绑不改守卫。警报声由绊索
// 自身 AlarmSound 负责，HUD 不另播。单槽 Toast 后到覆盖
// 先到，多道绊索连环触发只显最新一条（绊索自身 25 秒
// 冷却防刷屏）。
//
// 摩托油量/耐久条 + 维修钮：骑乘时驾驶四钮列正上方显示
// 油量/耐久两条小条（右缘对齐钮列向左展开 300 宽，不压
// 右下战斗钮、不压底中物品栏，HitTestInvisible 不吃触摸），
// 标签叠条上显「油量 N」「耐久 N」；下车即隐藏。刷新不
// 新增 Tick/定时器：骑乘期借既有 10Hz 脏轮询读车数值
// （条内脏比较，油耗逐帧变化也只在显示整数变化时重绘），
// 加油/受击/维修走 OnFuelChanged/OnHealthChanged 事件即刷；
// 低油（<=车 LowFuelThreshold）/低耐久（<=冒烟阈值）条与
// 标签变锈橙，不弹窗不闪烁。步行近受损摩托（无人骑乘、
// 距离内）时油门钮槽改显「维修×N」钮（N=车
// GetRepairScrapCost，与实际扣除同公式；与驾驶钮互斥、
// 同属常驻主界面不进收纳盒），点按走主角
// TryRepairMotorcycle 扣废铁；报废车按 Interact 亦可修。
// 骑乘状态每轮 10Hz 轮询与车侧真值对账（漏广播/车销毁/
// 死亡下车后驾驶钮与油量条不残留、漏显能补显），单次只
// 遍历已绑摩托（个位数）。
//
// 投掷钮（BtnThrowMolotov/BtnThrowPipeBomb，2027-01-01 集成批）：
// 次级钮列手电上方两格常驻（燃烧瓶在下、手雷在上，落位坐标
// 见 ApplyLayout 注释），绝不进收纳盒、不压底中物品栏。钮面
// 「燃烧瓶×N」「手雷×N」计数走战斗组件 GetThrowableCount，
// 绑背包 OnInventoryChanged 事件刷新（HandleInventoryChanged
// 内同刷快捷栏），冷却罩/置灰借既有 10Hz PollDirtyState 脏
// 轮询对账（无新增 Tick/定时器，WBP 有 CooldownBar 才显罩、
// C++ 兜底靠置灰）。无物/冷却中置灰但不隐藏、钮保持可点：
// 不用 SetButtonEnabled(false)（禁用后点按无事件、给不了
// 失败反馈），置灰靠 RenderOpacity，点按失败走 PlayUIError
// + Toast 报原因（无物/冷却/生成失败）。暂停/死亡/面板打开
// 与其它战斗钮同口径：钮本身不显隐，流程层全屏覆盖拦截、
// 面板居中不压战斗区。点按调 ULDCombatComponent::
// TryThrowThrowable，扣物/冷却/生成全在战斗组件，HUD 不扣物。
//
// 照明弹钮（BtnLaunchFlare，2027-01-01 集成批）：次级钮列
// 手雷上方、蹲伏下方一格常驻（蹲伏/攀爬各上移一格，落位
// 坐标见 ApplyLayout 注释），绝不进收纳盒、不压底中物品
// 栏。钮面「照明弹×N」计数走战斗组件 GetFlareCount，绑
// 背包 OnInventoryChanged 刷新，冷却罩/置灰借既有 10Hz
// PollDirtyState 对账（无新增 Tick/定时器）。无物/冷却中/
// 在场已达 2 枚上限置灰不隐藏、钮保持可点，点按失败走
// PlayUIError + Toast 报原因。点按调战斗组件
// TryLaunchFlare，扣物/冷却/上限/生成全在战斗组件。
//
// 锈铃罐钮（BtnThrowNoiseDecoy，2027-01-01 集成批）：
// 战斗簇疾跑钮正上方一格常驻（与疾跑/切枪同行同尺寸，
// 次级钮列已排满到攀爬、再往上出屏，故落战斗簇右上
// 空格，落位坐标见 ApplyLayout 注释），绝不进收纳盒、
// 不压底中物品栏。钮面「锈铃罐×N」计数走战斗组件
// GetNoiseDecoyCount，绑背包 OnInventoryChanged 刷新，
// 冷却罩/置灰借既有 10Hz PollDirtyState 对账（无新增
// Tick/定时器）。无物/冷却中/在场已达 2 罐上限置灰不
// 隐藏、钮保持可点，点按失败走 PlayUIError + Toast
// 报原因；骑乘禁投对齐投掷钮（入口先查骑乘给节流
// 反馈，不扣物不起冷却）。点按调战斗组件
// TryThrowNoiseDecoy，扣物/冷却/上限/生成全在战斗组件。
//
// 蹲伏钮（BtnCrouch，2027-01-01 潜行批）：次级钮列照明弹上方
// 一格常驻（落位坐标见 ApplyLayout 注释），绝不进收纳盒、
// 不压底中物品栏。点按切换蹲伏（主角 ToggleCrouch），钮面
// 「蹲伏」/「蹲伏中」+ 透明度区分状态，绑潜行组件
// OnCrouchChanged 事件刷新并借既有 10Hz PollDirtyState 脏
// 对账兜底（无新增 Tick/定时器）；站起被头顶遮挡挡下时
// PlayUIError + Toast「上方有遮挡，站不起来」，不假成功。
// 注：本钮不走通用 HandleButtonPressed 分发，单独绑
// HandleCrouchButtonPressed 并忽略其 Action 参数（钮面
// Action 为 ELDCombatAction::Crouch，集成批尾部追加）。
//
// 攀爬钮（BtnClimb，2027-01-01 攀爬批）：次级钮列蹲伏上方
// （照明弹钮插入后整体上移一格，见 ApplyLayout 坐标）。
// 一格常驻（落位坐标见 ApplyLayout 注释），绝不进收纳盒、
// 不压底中物品栏。走近梯子/可攀爬墙面（主角候选登记）
// 高亮「攀爬」，攀爬中变「脱离」，无可攀爬物置灰不隐藏
// （同投掷钮无物口径，钮保持可点给失败反馈）。绑主角
// OnClimbStateChanged 事件刷新并借既有 10Hz PollDirtyState
// 脏对账兜底（无新增 Tick/定时器）；单独绑
// HandleClimbButtonPressed 不走通用分发（同蹲伏钮口径）。
//
// 切枪钮（BtnSwitchWeapon，2027-01-01 切枪钮批）：战斗簇
// 瞄准钮正上方一格常驻（与瞄准/跳跃同列同尺寸，落位坐标
// 见 ApplyLayout 注释），绝不进收纳盒、不压底中物品栏与
// 次级钮列。钮面两行「切枪 / 当前武器名」（武器名走战斗
// 组件 GetCurrentWeaponDisplayName，无正式图标资产前以
// 文字占位，WBP 可在 IconImage 换图标）；点按调战斗组件
// CycleWeapon(+1) 在武器栏已装备武器间循环（近战/弓/枪
// 跳空格）。无武器/只有一把置灰不隐藏（同投掷钮无物口径，
// 钮保持可点给失败反馈：PlayUIError + Toast 报原因），
// 拉弓中点按同样明确拒绝（弓无取消拉弓接口，见战斗组件
// IsCurrentWeaponCharging）。绑战斗组件 OnWeaponEquipped
// 事件刷新钮面（键鼠 Tab/滚轮切枪、背包装备武器都经此
// 广播跟随），并借既有 10Hz PollDirtyState 脏对账兜底
// 非当前槽卸下等不广播的变化（无新增 Tick/定时器）；
// 单独绑 HandleSwitchWeaponButtonPressed 不走通用分发
// （ELDCombatAction 尚无切枪枚举，钮面 Action 暂填
// Interact 占位、处理函数忽略其参数，同蹲伏/攀爬钮口径；
// LDUICommon 尾部追加 SwitchWeapon 后可改走通用分发）。
// 切枪射击收尾：EquipSlot 清连发/按住攻击状态，HUD 在
// OnWeaponEquipped 回调里清长按攻击连打定时器，开镜状态
// 不强制关（瞄准指仍按住/点按切换模式保持），瞄准镜覆盖
// 层经同一委托复查收镜/换倍率（ULDScopeWidget 切枪口径）。
//
// 武器耐久条（WeaponDurabilityBar/Text，2027-01-01 武器
// 修理集成批，Docs/WeaponRepair.md §5）：切枪钮正上方
// 一格空槽（落位坐标见 ApplyLayout 注释），右缘对齐
// 繁荣度角标，不挡战斗按钮、不压底中物品栏，条与标签
// 均 HitTestInvisible 纯展示。复用 ULDSurvivalBarWidget
// （锈铁褐基准色）+ 叠条标签「武器名 耐久 N%」；低耐久
// （<=20% 或已钝刃）锈橙标色+「耐久低/钝刃」文案，损坏
// 干血红+「已损坏 · 去工作台修理」。无武器/不损坏武器
// （MaxDurability<=0）整条 Collapsed。事件驱动无 Tick：
// 绑当前武器 OnDurabilityChanged（武器侧整数百分比/状态
// 档变化才广播，连发不逐发刷 UI）+ OnBroken，切枪经
// OnWeaponEquipped 换绑新武器并强制刷真值；不进
// PollDirtyState 轮询。修理成功 Toast 同批：绑主角改装
// 组件 OnWeaponRepaired 走既有单槽 ShowToast Normal
// 「已修理：武器名 耐久回满（+N）」，失败原因已在改装
// 面板状态行、不重复弹失败 Toast。两者均在 BindToPlayer/
// NativeConstruct 自绑（仿成就 Toast 口径），主角侧零接线。
//
// 发电机油量/负载条（GeneratorFuelBar/LoadBar + 叠条标签，
// 2027-01-01 电力表现批，Docs/PowerSystem.md）：左上状态区
// 湿身小字正下方固定两槽（油量在上、负载在下，左缘同餐食/
// 伤势/湿身小字避开收纳盒标签竖条），HitTestInvisible 纯
// 展示，不挡战斗按钮与底中物品栏；收纳盒展开盖住左段属
// 瞬时遮挡同餐食条口径。显示哪台定版：营地预置台
// （GeneratorId=Gen_Camp_01）优先——HUD 是营地状态面、预置
// 台是营地电力核心；无预置台时显示首台发现的发电机并保持
// 稳定（不随玩家移动切换，免轮询算最近台、也免多台运转
// 时油量事件轮流抢显示），其余台的油量/负载看走近时的
// 交互提示。预置台流式后生成时补绑扫描自动改显预置台；
// 显示台被拆除/流式卸载后补绑扫描改显下一台，无台整组
// Collapsed。停机不隐藏：两条灰显+负载标签「已停机」
// （营地核心设施状态常驻可见，低油/没油标色不被灰显盖掉，
// 见 RefreshGeneratorBarsInternal）。事件驱动无 Tick/不进
// 10Hz 轮询：绑全部已发现发电机的 OnFuelChanged（整数油量
// 变化/加油）/OnPowerChanged（开关机/油尽停机）刷显示台；
// 负载无专用委托（RegisterConsumer/ReallocatePower 不广播），
// 借运转期既有 OnNoisePulse（5 秒一拍、仅运转中广播）刷
// 负载真值，负载变化最迟约 5 秒跟上，不新增定时器轮询。
// 低油（<=20%）油量条+标签锈橙+「油量低」，没油干血红+
// 「没油了」；超载（需求>容量且运转中）负载条+标签锈橙+
// 「超载断电（需求 NW）」明说有设备被断电。绑定扫描复用
// 流式补绑时器（构造/BindToPlayer 各扫一次、自建台靠补绑
// 或显式 RefreshGeneratorBindings 立即补绑），AddUnique
// 防重复、NativeDestruct 全解绑。
//
// 风场小字（WindFieldText，2027-01-01 风场 HUD 批，
// Docs/WindField.md）：左上状态区发电机负载条正下方固定
// 一槽（标准档约 y498~526、x148 起宽约 874，左下摇杆区
// 上缘约 y612 留间隙；左缘同餐食/伤势小字避开收纳盒标签
// 竖条，收纳盒展开盖住左段属瞬时遮挡同餐食条口径）。
// 文案直用主角风场组件 GetWindFieldSummary()（季节因子/
// 寒潮/风机台数，HUD 不另算倍率），字号 20 同其它小字、
// 纸黄字+深色投影保末世灰黄背景可读，HitTestInvisible
// 纯展示，不挡战斗按钮/底中物品栏/摇杆视角区，不进收纳
// 盒、不新增大面板。刷新跟随风场 5 秒节拍：绑定即刷一
// 次，之后独立 5 秒定时器一拍读摘要脏比较（首拍 2.5 秒
// 对齐组件 BeginPlay 后 2.3 秒首扫的风机台数），不进
// 10Hz PollDirtyState、更不每帧刷文本；解绑/销毁清表。
// 主角未挂风场组件（蓝图主角没挂）整条 Collapsed 隐藏、
// 定时器不启动，不崩；组件中途销毁下一拍自动隐藏停表。
//
// 稻草人状态小字（ScarecrowText，2027-01-01 HUD 角标批，
// Docs/Scarecrow.md §8）：左上状态区风场小字正下方固定一
// 槽（标准档约 y532~560、x148 起宽同风场小字，下方左下
// 摇杆区上缘约 y612 留间隙），字号 20、HitTestInvisible
// 纯展示，不挡战斗按钮/底中物品栏/摇杆视角区，不进收纳
// 盒。汇总全部已绑稻草人（数据口 GetHUDInfo）：被撕扯中
// 锈红「被撕扯中：引住 N 只 · 撕扯 M 只 · 最低耐久 P%」、
// 有撕烂失效锈橙「已撕烂 X 座 · 待修理」、生效中纸黄
// 「生效中 X 座（引住 N 只）· 最低耐久 P%」、全停用灰显
// 「已停用 X 座」；无稻草人整条 Collapsed 保清爽。单座
// 精确位置/状态看小地图十字假人标记（ULDMinimapWidget），
// 小字只报汇总不逐座列。事件+低频驱动无 Tick/无新定时
// 器：绑每座 OnAttractedCountChanged（引住数变化）/
// OnBrokenChanged（撕烂翻转即 Toast 位置名+修理提示、
// 修好 Toast 恢复引怪）即时刷新，撕扯数/耐久% 无专用
// 委托，借既有流式补绑扫描（2 秒快扫/4 秒慢扫）顺带
// 对账刷新——撕扯开始与耐久掉档最迟一扫跟上。绑定扫描
// 同发电机口径（构造/BindToPlayer 各扫一次、流式/自建
// 靠补绑或显式 RefreshScarecrowBindings 立即补绑、
// AddUnique 防重复、NativeDestruct 全解绑）。
//
// 刷新模型：生存/小地图/天数 10Hz 脏轮询（数值没变不重绘）；
// NativeTick 只做两件事——摇杆激活期逐帧转发 TouchMove（AddMovementInput
// 必须逐帧喂）、累积轮询计时。无每帧 Invalidate。
// 开镜由 ULDScopeWidget 消费（装倍率瞄具进镜面+FOV 换算，
// 无瞄具保持普通准星）；OnAimChanged 照常广播给其它系统。
// ⚠️ 未编译验证（本机无 UE 环境）。
UCLASS(Blueprintable)
class LASTDAWN_API ULDTouchHUDWidget : public UUserWidget
{
	GENERATED_BODY()
public:
	// 安全区内缩（设计单位，L/T/R/B）。默认左右 56 覆盖挖孔侧；
	// 运行时拿到安卓 WindowInsets 真值后 ApplySafeAreaInsets 覆盖。
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "LastDawn|UI")
	FMargin SafeAreaInsets = FMargin(56.f, 28.f, 56.f, 28.f);

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "LastDawn|UI")
	float LookSensitivity = 0.045f;

	// 瞄准：false=按住瞄准（默认，手游射击习惯）；true=点按切换。
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "LastDawn|UI")
	bool bAimToggleMode = false;

	// 长按攻击连打间隔（秒）；0=不连打。近战挥击节奏占位，武器系统定版后调。
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "LastDawn|UI")
	float AttackRepeatInterval = 0.35f;

	UPROPERTY(BlueprintAssignable, Category = "LastDawn|UI")
	FLDOnAimChanged OnAimChanged;

	UPROPERTY(BlueprintAssignable, Category = "LastDawn|UI")
	FLDOnHUDHotbarSelection OnHotbarSelectionChanged;

	UPROPERTY(BlueprintAssignable, Category = "LastDawn|UI")
	FLDOnHUDHotbarSwap OnHotbarSwapRequested;

	UPROPERTY(BlueprintAssignable, Category = "LastDawn|UI")
	FLDOnHUDDrawerEntry OnDrawerEntryClicked;

	UFUNCTION(BlueprintCallable, Category = "LastDawn|UI")
	void BindToPlayer(ALDPlayerCharacter* InPlayer);

	UFUNCTION(BlueprintCallable, Category = "LastDawn|UI")
	void BindDayNight(ALDDayNightCycle* InDayNight);

	// 任务追踪显式刷新：任务变化走委托自动刷，仅读档 ImportState
	// （不广播）发生在 BindToPlayer 之后时由游戏侧调一次。
	UFUNCTION(BlueprintCallable, Category = "LastDawn|UI")
	void RefreshQuestTracker();

	// 显示一条 Toast 轻提示（上方中部小条，单槽覆盖、自动淡出、
	// 不吃触摸；首次调用才懒创建控件）。DurationSeconds<=0 用
	// 控件默认时长；bUrgent=true 为锈橙警示字（限时反应提示）。
	UFUNCTION(BlueprintCallable, Category = "LastDawn|UI")
	void ShowToast(const FText& Message, float DurationSeconds = 0.f,
		bool bUrgent = false);

	// 追加一行电台日志（外部事件用，2027-01-01 尸潮迁徙批）：
	// 面板未懒创建时先建隐藏实例存行（打开 RefreshAll 即
	// 显示，口径同 HandleDistressRadioLog），面板建不出时
	// 落日志不假装已写入。供主角侧事件委托转接调用，避免
	// 各事件都在 HUD 内重复一套绑定/补绑扫描。
	UFUNCTION(BlueprintCallable, Category = "LastDawn|UI")
	void AppendRadioLogEntry(const FText& LogLine);

	// 扫描关卡内 ALDFishingSpot 并绑定钓鱼反馈委托（已绑的
	// 去重跳过，失效条目顺带清理）。NativeConstruct/
	// BindToPlayer 已各调一次，流式后生成的钓点由补绑定时器
	// 周期补绑；集成方也可显式调本函数立即补绑。
	UFUNCTION(BlueprintCallable, Category = "LastDawn|UI")
	void RefreshFishingSpotBindings();

	// 扫描关卡内 ALDTripwireAlarm 并绑定警报 Toast 委托
	// （已绑的去重跳过，失效条目顺带清理）。NativeConstruct/
	// BindToPlayer 已各调一次；建造系统动态 Spawn 自建绊索后
	// 由集成方调本函数立即补绑，流式后生成的预置绊索由
	// 补绑定时器周期补绑兜底。
	UFUNCTION(BlueprintCallable, Category = "LastDawn|UI")
	void RefreshTripwireAlarmBindings();

	// 扫描关卡内 ALDWatchtower 并绑定警报 Toast 委托（口径同
	// 绊索：NativeConstruct/BindToPlayer 各扫一次，建造动态
	// Spawn 自建塔后由建造系统调本函数立即补绑，流式后生成
	// 的预置塔由补绑定时器周期补绑兜底）。警报边沿与 30 秒
	// 重播节流在塔本体 ScanOnce 内判定，HUD 只负责显示；
	// OnAlertCleared 静默不弹（只撤小地图标记，防刷屏）。
	UFUNCTION(BlueprintCallable, Category = "LastDawn|UI")
	void RefreshWatchtowerBindings();

	// 扫描关卡内 ALDSnareTrap 并绑定触发 Toast 委托（口径同
	// 绊索：NativeConstruct/BindToPlayer 各扫一次，流式/自建
	// 后生成的靠补绑定时器兜底）。
	UFUNCTION(BlueprintCallable, Category = "LastDawn|UI")
	void RefreshSnareTrapBindings();

	// 扫描关卡内 ALDClimbable 并绑定体力耗尽 Toast 委托
	// （已绑去重、失效清理）。NativeConstruct/BindToPlayer
	// 已各调一次，流式后生成的攀爬物由补绑定时器周期补绑；
	// 集成方也可显式调本函数立即补绑。
	UFUNCTION(BlueprintCallable, Category = "LastDawn|UI")
	void RefreshClimbableBindings();

	// 感染条显式强制刷新（读已绑感染组件当前值/阶段）。
	// 常规数据流已由 BindToPlayer 绑委托自动刷新，读档
	// ImportState/重生 ResetForRespawn 本身也广播；本接口
	// 保留给集成方在组件数值被外部直改等非常规路径后兜底。
	UFUNCTION(BlueprintCallable, Category = "LastDawn|UI")
	void RefreshInfectionBar();

	// 辐射条显式强制刷新（先补扫辐射区绑定再读当前值/阶段）。
	// 常规数据流由辐射区委托事件驱动（见类注释辐射条接线），
	// 本接口保留给集成方非常规路径后兜底（仿 RefreshInfectionBar）。
	UFUNCTION(BlueprintCallable, Category = "LastDawn|UI")
	void RefreshRadiationBar();

	// 餐食增益条显式强制刷新（读已绑增益组件当前生效集合）。
	// 常规数据流已由 BindToPlayer 绑委托自动刷新，本接口
	// 保留给集成方在非常规路径后兜底（仿 RefreshInfectionBar）。
	UFUNCTION(BlueprintCallable, Category = "LastDawn|UI")
	void RefreshMealBuffBar();

	// 繁荣度角标显式强制刷新（读已绑繁荣度组件当前等级）。
	// 常规数据流已由 BindToPlayer 绑等级变化委托自动刷新，
	// 本接口保留给集成方在读档静默校准等非常规路径后兜底
	// （仿 RefreshMealBuffBar）。
	UFUNCTION(BlueprintCallable, Category = "LastDawn|UI")
	void RefreshCampProsperityBadge();

	// 扫描关卡内 ALDGenerator 并绑定油量/开关机/噪音脉冲
	// 委托（已绑去重，失效清理；显示台口径见类注释发电机
	// 段）。NativeConstruct/BindToPlayer 已各调一次，流式
	// 后生成的靠补绑定时器兜底；建造系统动态 Spawn 自建
	// 发电机后集成方也可调本函数立即补绑（不调也能靠补绑
	// 时器在数秒内补上）。
	UFUNCTION(BlueprintCallable, Category = "LastDawn|UI")
	void RefreshGeneratorBindings();

	// 发电机油量/负载条显式强制刷新（读显示台当前真值）。
	// 常规数据流已由委托事件驱动自动刷新；读档 ImportState
	// 不广播 OnFuelChanged/OnPowerChanged（发电机存档口径），
	// 读档发生在 HUD 绑定之后时集成方调一次对齐（运转中
	// 恢复的另有噪音脉冲约 5 秒内自愈，停机恢复靠本接口
	// 或下一次加油/开关机事件）。
	UFUNCTION(BlueprintCallable, Category = "LastDawn|UI")
	void RefreshGeneratorBars();

	// 风场小字显式强制刷新（读已绑风场组件
	// GetWindFieldSummary 当前文案）。常规数据流已由
	// BindToPlayer 绑定即刷 + 5 秒定时器跟随风场节拍
	// 自动刷新，本接口保留给集成方非常规路径后兜底
	// （仿 RefreshGeneratorBars）；未挂组件时整条隐藏。
	UFUNCTION(BlueprintCallable, Category = "LastDawn|UI")
	void RefreshWindFieldText();

	// 扫描关卡内 ALDScarecrow 并绑定引住数/破损翻转委托
	// （已绑去重，失效清理；汇总口径见类注释稻草人段）。
	// NativeConstruct/BindToPlayer 已各调一次，流式后生成
	// 的靠补绑定时器兜底；建造系统动态 Spawn 自建稻草人
	// 后集成方也可调本函数立即补绑（不调也能靠补绑时器
	// 在数秒内补上）。
	UFUNCTION(BlueprintCallable, Category = "LastDawn|UI")
	void RefreshScarecrowBindings();

	// 稻草人状态小字显式强制刷新（读全部已绑稻草人
	// GetHUDInfo 汇总）。常规数据流已由委托事件+流式补绑
	// 扫描低频对账自动刷新，本接口保留给集成方非常规
	// 路径后兜底（仿 RefreshWindFieldText）；无稻草人整
	// 条隐藏。
	UFUNCTION(BlueprintCallable, Category = "LastDawn|UI")
	void RefreshScarecrowText();

	UFUNCTION(BlueprintCallable, Category = "LastDawn|UI")
	void ApplySafeAreaInsets(FMargin InInsets);

	// 手动回刷快捷栏（逐格脏比较在 ULDHotbarWidget 内）。常规
	// 数据流已由 BindToPlayer 绑背包委托自动回刷（见类注释），
	// 本接口保留兼容外部/WBP 手动喂数据，下一次背包事件会覆盖。
	UFUNCTION(BlueprintCallable, Category = "LastDawn|UI")
	void SetHotbarSlots(const TArray<FLDHotbarSlotData>& InSlots);

	UFUNCTION(BlueprintPure, Category = "LastDawn|UI")
	bool IsAiming() const { return bAiming; }

	UFUNCTION(BlueprintPure, Category = "LastDawn|UI")
	int32 GetSelectedHotbarIndex() const;

	// 设置面板开关（收纳盒「设置」条目走这里；也可由游戏侧直接调）。
	UFUNCTION(BlueprintCallable, Category = "LastDawn|UI")
	void ToggleSettings();

	UFUNCTION(BlueprintCallable, Category = "LastDawn|UI")
	void SetSettingsOpen(bool bOpen);

	UFUNCTION(BlueprintPure, Category = "LastDawn|UI")
	bool IsSettingsOpen() const { return bSettingsOpen; }

	// 制作/建造面板开关（收纳盒「制作/建造」条目走这里；放置模式中
	// 关闭会先取消放置）。打开时按当前玩家组件刷新配方/构件列表。
	UFUNCTION(BlueprintCallable, Category = "LastDawn|UI")
	void ToggleCraftBuild();

	UFUNCTION(BlueprintCallable, Category = "LastDawn|UI")
	void SetCraftBuildOpen(bool bOpen);

	UFUNCTION(BlueprintPure, Category = "LastDawn|UI")
	bool IsCraftBuildOpen() const { return bCraftBuildOpen; }

	// 背包面板开关（收纳盒「背包」条目走这里；与设置/制作面板互斥）。
	UFUNCTION(BlueprintCallable, Category = "LastDawn|UI")
	void ToggleBackpack();

	UFUNCTION(BlueprintCallable, Category = "LastDawn|UI")
	void SetBackpackOpen(bool bOpen);

	UFUNCTION(BlueprintPure, Category = "LastDawn|UI")
	bool IsBackpackOpen() const { return bBackpackOpen; }

	// 任务面板开关（收纳盒「任务」条目走这里；十一面板互斥）。
	UFUNCTION(BlueprintCallable, Category = "LastDawn|UI")
	void ToggleQuestLog();

	UFUNCTION(BlueprintCallable, Category = "LastDawn|UI")
	void SetQuestLogOpen(bool bOpen);

	UFUNCTION(BlueprintPure, Category = "LastDawn|UI")
	bool IsQuestLogOpen() const { return bQuestLogOpen; }

	// 大地图面板开关（收纳盒「地图」条目走这里；十一面板互斥；
	// 关闭时停面板内 1Hz 位姿定时器）。
	UFUNCTION(BlueprintCallable, Category = "LastDawn|UI")
	void ToggleWorldMap();

	UFUNCTION(BlueprintCallable, Category = "LastDawn|UI")
	void SetWorldMapOpen(bool bOpen);

	UFUNCTION(BlueprintPure, Category = "LastDawn|UI")
	bool IsWorldMapOpen() const { return bWorldMapOpen; }

	// 营地电台面板开关（收纳盒「聊天」条目走这里；单机无联机
	// 聊天后端，面板为电台日志；十一面板互斥）。
	UFUNCTION(BlueprintCallable, Category = "LastDawn|UI")
	void ToggleRadioLog();

	UFUNCTION(BlueprintCallable, Category = "LastDawn|UI")
	void SetRadioLogOpen(bool bOpen);

	UFUNCTION(BlueprintPure, Category = "LastDawn|UI")
	bool IsRadioLogOpen() const { return bRadioLogOpen; }

	// 成就列表面板开关（收纳盒「成就」条目走这里；十一面板互斥；
	// 打开时按成就组件当前状态全量刷新，覆盖读档不广播）。
	UFUNCTION(BlueprintCallable, Category = "LastDawn|UI")
	void ToggleAchievementList();

	UFUNCTION(BlueprintCallable, Category = "LastDawn|UI")
	void SetAchievementListOpen(bool bOpen);

	UFUNCTION(BlueprintPure, Category = "LastDawn|UI")
	bool IsAchievementListOpen() const { return bAchievementListOpen; }

	// 营地繁荣度面板开关（收纳盒「营地」条目走这里；十一面板互斥；
	// 打开时 BindToPlayer + RefreshAll 复算刷新，覆盖同级评分
	// 涨跌无委托与读档静默校准）。
	UFUNCTION(BlueprintCallable, Category = "LastDawn|UI")
	void ToggleCampProsperity();

	UFUNCTION(BlueprintCallable, Category = "LastDawn|UI")
	void SetCampProsperityOpen(bool bOpen);

	UFUNCTION(BlueprintPure, Category = "LastDawn|UI")
	bool IsCampProsperityOpen() const { return bCampProsperityOpen; }

	// 图鉴面板开关（收纳盒「图鉴」条目走这里；十一面板互斥；
	// 打开时 BindToPlayer + RefreshAll，覆盖读档不广播）。
	UFUNCTION(BlueprintCallable, Category = "LastDawn|UI")
	void ToggleCodex();

	UFUNCTION(BlueprintCallable, Category = "LastDawn|UI")
	void SetCodexOpen(bool bOpen);

	UFUNCTION(BlueprintPure, Category = "LastDawn|UI")
	bool IsCodexOpen() const { return bCodexOpen; }

	// 技能熟练度面板开关（收纳盒「技能」条目走这里；十一面板互斥；
	// 打开时 BindToPlayer + RefreshAll，覆盖读档不广播）。
	UFUNCTION(BlueprintCallable, Category = "LastDawn|UI")
	void ToggleSkill();

	UFUNCTION(BlueprintCallable, Category = "LastDawn|UI")
	void SetSkillOpen(bool bOpen);

	UFUNCTION(BlueprintPure, Category = "LastDawn|UI")
	bool IsSkillOpen() const { return bSkillOpen; }

	// 天气预报全文面板开关（收纳盒「预报」条目走这里；十一面板
	// 互斥；打开时 BindToPlayer + 静默重算 + RefreshAll）。
	UFUNCTION(BlueprintCallable, Category = "LastDawn|UI")
	void ToggleWeatherForecast();

	UFUNCTION(BlueprintCallable, Category = "LastDawn|UI")
	void SetWeatherForecastOpen(bool bOpen);

	UFUNCTION(BlueprintPure, Category = "LastDawn|UI")
	bool IsWeatherForecastOpen() const { return bWeatherForecastOpen; }

	// 打开快速旅行面板（主角 Interact 命中路牌时调用）：懒创建
	// 复用、居中 1400×880，与十一面板及储物/交易互斥。成功返回
	// true；面板建不出返回 false 并播错误音。关面板走
	// SetFastTravelOpen(false)（清出发路牌会话）；面板关闭钮/
	// 旅行成功经 OnClosed 同走此路。
	UFUNCTION(BlueprintCallable, Category = "LastDawn|UI")
	bool OpenFastTravel(ALDFastTravelSign* Sign);

	UFUNCTION(BlueprintCallable, Category = "LastDawn|UI")
	void SetFastTravelOpen(bool bOpen);

	UFUNCTION(BlueprintPure, Category = "LastDawn|UI")
	bool IsFastTravelOpen() const { return bFastTravelOpen; }

	// 扫描在册路牌并绑定解锁消息/开面板委托（已绑去重，失效
	// 清理）。NativeConstruct/BindToPlayer 已各调一次，流式后
	// 生成的路牌由补绑定时器周期补绑；主角 Interact 路牌分支
	// 也先调本函数保证当前牌已绑再转发交互。
	UFUNCTION(BlueprintCallable, Category = "LastDawn|UI")
	void RefreshFastTravelSignBindings();

	// 扫描关卡无线电求救 Actor 并绑定消息 Toast/电台日志
	// 委托（已绑去重，换 Actor 先解旧）。NativeConstruct/
	// BindToPlayer 已各调一次，流式后生成的由补绑定时器
	// 周期补绑；主角 Interact 求救分支也先调本函数保证
	// 当前 Actor 已绑再转发交互（口径同路牌）。
	UFUNCTION(BlueprintCallable, Category = "LastDawn|UI")
	void RefreshDistressBinding();

	// 打开储物箱面板（主角 Interact 命中箱子时调用）：懒创建
	// 复用、居中 1400×880，与十一面板互斥。成功返回 true；面板
	// 建不出返回 false 并播错误音，调用方负责合盖。关面板走
	// SetStorageChestOpen(false)（合盖+解绑）。
	UFUNCTION(BlueprintCallable, Category = "LastDawn|UI")
	bool OpenStorageChest(ALDStorageChest* Chest);

	// 打开地窖面板（主角 Interact 命中地窖时调用）：复用
	// 储物面板地窖模式（SetCellar），懒创建/互斥/合盖口径
	// 同 OpenStorageChest。成功返回 true；面板建不出返回
	// false 并播错误音，调用方负责合窖盖。
	UFUNCTION(BlueprintCallable, Category = "LastDawn|UI")
	bool OpenRootCellar(ALDRootCellar* Cellar);

	UFUNCTION(BlueprintCallable, Category = "LastDawn|UI")
	void SetStorageChestOpen(bool bOpen);

	UFUNCTION(BlueprintPure, Category = "LastDawn|UI")
	bool IsStorageChestOpen() const { return bStorageChestOpen; }

	// 打开伙伴犬鞍袋逐格面板（背包犬装备条「打开鞍袋」经
	// OnDogSaddlebagRequested 转发到这里）：先经面板
	// CheckAccess 分因判定（无犬/未收服/倒地/未装鞍袋/损坏
	// 取空/犬不在身边），不可用播错误音+Toast 说明、不开空
	// 面板返回 false；可用懒创建复用、居中 1400×880，与十
	// 面板及储物/交易/快速旅行互斥（CloseAllPanels 一并关，
	// 暂停/死亡自动关）。鞍袋损坏有滞留物时以仅取出模式
	// 打开。关面板走 SetDogSaddlebagOpen(false)（解绑犬
	// 委托）；打开期间犬倒地/点格时超距经面板 OnAccessLost
	// 同走此路并 Toast 分因。
	UFUNCTION(BlueprintCallable, Category = "LastDawn|UI")
	bool OpenDogSaddlebag();

	UFUNCTION(BlueprintCallable, Category = "LastDawn|UI")
	void SetDogSaddlebagOpen(bool bOpen);

	UFUNCTION(BlueprintPure, Category = "LastDawn|UI")
	bool IsDogSaddlebagOpen() const { return bDogSaddlebagOpen; }

	// 打开游商交易面板（主角 Interact 命中游商时调用）：懒创建
	// 复用、居中 1400×880，与十一面板及储物箱互斥。成功返回
	// true；面板建不出返回 false 并播错误音。关面板走
	// SetTradeOpen(false)（调 CloseTradeSession 解绑游商委托）；
	// 面板关闭钮/游商入夜离场经 OnClosed 同走此路。
	UFUNCTION(BlueprintCallable, Category = "LastDawn|UI")
	bool OpenTrade(ALDWanderingTrader* Trader);

	UFUNCTION(BlueprintCallable, Category = "LastDawn|UI")
	void SetTradeOpen(bool bOpen);

	UFUNCTION(BlueprintPure, Category = "LastDawn|UI")
	bool IsTradeOpen() const { return bTradeOpen; }

	// 打开瞭望塔驻守面板（主角 Interact 命中塔时调用）：懒创建
	// 复用、居中 1400×880，与十一面板及储物/交易/快速旅行互斥。
	// 面板内点存活 NPC 行指派驻守、撤下驻守、切换警戒开关
	// （见类注释瞭望塔驻守面板段）。成功返回 true；面板建不出
	// 返回 false 并播错误音，调用方回退塔 Interact 旧切换行为。
	// 关面板走 SetWatchtowerGarrisonOpen(false)（清当前塔会话）。
	UFUNCTION(BlueprintCallable, Category = "LastDawn|UI")
	bool OpenWatchtowerGarrison(ALDWatchtower* Tower);

	UFUNCTION(BlueprintCallable, Category = "LastDawn|UI")
	void SetWatchtowerGarrisonOpen(bool bOpen);

	UFUNCTION(BlueprintPure, Category = "LastDawn|UI")
	bool IsWatchtowerGarrisonOpen() const { return bWatchtowerGarrisonOpen; }

	// 打开暂停态（收纳盒「暂停」条目走这里；先关全部十一面板）。
	// 流程层创建失败时播错误音且不暂停，游戏照常进行。
	UFUNCTION(BlueprintCallable, Category = "LastDawn|UI")
	void ShowPauseMenu();

	UFUNCTION(BlueprintPure, Category = "LastDawn|UI")
	bool IsGameFlowOpen() const;

	// 睡眠黑屏演出（主角床铺分支转发）：懒创建
	// ULDSleepFadeWidget 并 AddToViewport(ZOrder 40，高于战斗
	// 区/收纳盒、低于流程层口径见控件头文件)起播；全黑时回调
	// Bedroll->OnSleepFadeBlackReached 执行睡眠结算。起播成功
	// 返回 true；控件建不出/已在播放/暂停死亡界面中返回
	// false，床铺直接结算兜底。暂停/死亡界面打开时先
	// HideImmediately 收黑幕（补发全黑结算，不残留流程层上）。
	UFUNCTION(BlueprintCallable, Category = "LastDawn|UI")
	bool RequestSleepFade(ALDBedroll* Bedroll, AActor* Interactor);

	// 新手引导是否进行中（验收/调试用；完成/跳过/已完成读档为 false）。
	UFUNCTION(BlueprintPure, Category = "LastDawn|UI")
	bool IsTutorialActive() const;

protected:
	virtual void NativeConstruct() override;
	virtual void NativeDestruct() override;
	virtual void NativeTick(const FGeometry& MyGeometry, float InDeltaTime) override;

	// WBP 可选绑定（同名）。不绑的由 C++ 按规格补建。
	UPROPERTY(meta = (BindWidgetOptional)) TObjectPtr<UCanvasPanel> HUDCanvas;
	UPROPERTY(meta = (BindWidgetOptional)) TObjectPtr<ULDLookAreaWidget> LookArea;
	UPROPERTY(meta = (BindWidgetOptional)) TObjectPtr<ULDVirtualJoystickWidget> Joystick;
	UPROPERTY(meta = (BindWidgetOptional)) TObjectPtr<ULDSurvivalBarWidget> HealthBar;
	UPROPERTY(meta = (BindWidgetOptional)) TObjectPtr<ULDSurvivalBarWidget> FoodBar;
	UPROPERTY(meta = (BindWidgetOptional)) TObjectPtr<ULDSurvivalBarWidget> WaterBar;
	UPROPERTY(meta = (BindWidgetOptional)) TObjectPtr<ULDSurvivalBarWidget> StaminaBar;
	UPROPERTY(meta = (BindWidgetOptional)) TObjectPtr<ULDSurvivalBarWidget> TemperatureBar;
	// 感染条（生存簇最底一条）+ 叠在条上的阶段标签：WBP 可选
	// 绑定；不绑则 C++ 补建。感染为 0 时两者 Collapsed。
	UPROPERTY(meta = (BindWidgetOptional)) TObjectPtr<ULDSurvivalBarWidget> InfectionBar;
	UPROPERTY(meta = (BindWidgetOptional)) TObjectPtr<UTextBlock> InfectionStageText;
	// 辐射条（感染条正下方条件槽）+ 阶段标签：WBP 可选绑定；
	// 不绑则 C++ 补建。辐射为 0 时两者 Collapsed（见
	// RefreshRadiationBarInternal 尾段阈值口径）。
	UPROPERTY(meta = (BindWidgetOptional)) TObjectPtr<ULDSurvivalBarWidget> RadiationBar;
	UPROPERTY(meta = (BindWidgetOptional)) TObjectPtr<UTextBlock> RadiationStageText;
	// 餐食增益小条（生存簇正下方一行）：WBP 可选绑定；不绑则
	// C++ 补建。无增益生效时 Collapsed。
	UPROPERTY(meta = (BindWidgetOptional)) TObjectPtr<UTextBlock> MealBuffText;
	// 伤势小字（餐食增益小条正下方一行）：WBP 可选绑定；不绑
	// 则 C++ 补建。无伤势 Collapsed，HitTestInvisible。
	UPROPERTY(meta = (BindWidgetOptional)) TObjectPtr<UTextBlock> WoundText;
	// 雨天湿身小字（伤势小字正下方一行）：WBP 可选绑定；不绑
	// 则 C++ 补建。干爽（GetStatusHintText 为空）Collapsed，
	// HitTestInvisible 纯展示，不挡战斗钮/物品栏。
	UPROPERTY(meta = (BindWidgetOptional)) TObjectPtr<UTextBlock> WetnessText;
	// 酸雨小字（湿身小字正下方一行）：WBP 可选绑定；不绑
	// 则 C++ 补建。无酸雨（GetStatusHintText 为空）Collapsed，
	// HitTestInvisible 纯展示，不挡战斗钮/物品栏、不进收纳盒。
	UPROPERTY(meta = (BindWidgetOptional)) TObjectPtr<UTextBlock> AcidRainText;
	// 寒潮小字（酸雨小字正下方一行）：WBP 可选绑定；不绑
	// 则 C++ 补建。无寒潮（GetStatusHintText 为空）Collapsed，
	// HitTestInvisible 纯展示，不挡战斗钮/物品栏、不进收纳盒。
	UPROPERTY(meta = (BindWidgetOptional)) TObjectPtr<UTextBlock> ColdSnapText;
	// 武器涂层小字（寒潮小字正下方一行）：WBP 可选绑定；
	// 不绑则 C++ 补建。当前武器槽无涂层 Collapsed，
	// HitTestInvisible 纯展示，不挡战斗钮/物品栏。
	UPROPERTY(meta = (BindWidgetOptional)) TObjectPtr<UTextBlock> CoatingText;
	// 天气预报头条小字（顶中天数行正下方一行，引导条顺延
	// 一槽）：WBP 可选绑定；不绑则 C++ 补建。居中纯展示
	// HitTestInvisible，不挡战斗钮/物品栏。
	UPROPERTY(meta = (BindWidgetOptional)) TObjectPtr<UTextBlock> ForecastText;
	// 夜袭战报面板（顶中 Boss 血条正下方固定槽）：半透明
	// 底板 + 多行文本，WBP 可选绑定（绑了底板须自带文本
	// 子控件并命名 NightRaidReportText）；不绑则 C++ 补建。
	// 非模态 HitTestInvisible 不吃触摸、显示约 7 秒自动收，
	// 不挡战斗按钮与底中物品栏（见 Docs/NightRaidReport.md）。
	UPROPERTY(meta = (BindWidgetOptional)) TObjectPtr<UBorder> NightRaidReportPanel;
	UPROPERTY(meta = (BindWidgetOptional)) TObjectPtr<UTextBlock> NightRaidReportText;
	// 营地繁荣度角标（任务追踪正下方一行）：WBP 可选绑定；
	// 不绑则 C++ 补建。纯展示 HitTestInvisible，无繁荣度
	// 组件时 Collapsed。
	UPROPERTY(meta = (BindWidgetOptional)) TObjectPtr<UTextBlock> CampProsperityBadgeText;
	UPROPERTY(meta = (BindWidgetOptional)) TObjectPtr<UTextBlock> DayText;
	UPROPERTY(meta = (BindWidgetOptional)) TObjectPtr<ULDMinimapWidget> Minimap;
	UPROPERTY(meta = (BindWidgetOptional)) TObjectPtr<ULDQuestTrackerWidget> QuestTracker;
	UPROPERTY(meta = (BindWidgetOptional)) TObjectPtr<ULDHotbarWidget> Hotbar;
	UPROPERTY(meta = (BindWidgetOptional)) TObjectPtr<ULDSideDrawerWidget> Drawer;
	// 设置面板：WBP 可选绑定；不绑则首次点「设置」时 C++ 懒创建并复用。
	UPROPERTY(meta = (BindWidgetOptional)) TObjectPtr<ULDSettingsWidget> SettingsPanel;
	// 制作/建造面板：WBP 可选绑定；不绑则首次点条目时 C++ 懒创建并复用。
	UPROPERTY(meta = (BindWidgetOptional)) TObjectPtr<ULDCraftBuildWidget> CraftBuildPanel;
	// 背包面板：WBP 可选绑定；不绑则首次点「背包」时 C++ 懒创建并复用。
	UPROPERTY(meta = (BindWidgetOptional)) TObjectPtr<ULDBackpackWidget> BackpackPanel;
	// 任务面板：WBP 可选绑定；不绑则首次点「任务」时 C++ 懒创建并复用。
	UPROPERTY(meta = (BindWidgetOptional)) TObjectPtr<ULDQuestLogWidget> QuestLogPanel;
	// 大地图面板：WBP 可选绑定；不绑则首次点「地图」时 C++ 懒创建并复用。
	UPROPERTY(meta = (BindWidgetOptional)) TObjectPtr<ULDWorldMapWidget> WorldMapPanel;
	// 营地电台面板：WBP 可选绑定；不绑则首次点「聊天」时 C++ 懒创建并复用。
	UPROPERTY(meta = (BindWidgetOptional)) TObjectPtr<ULDRadioLogWidget> RadioLogPanel;
	// 成就列表面板：WBP 可选绑定；不绑则首次点「成就」时 C++ 懒创建并复用。
	UPROPERTY(meta = (BindWidgetOptional)) TObjectPtr<ULDAchievementListWidget> AchievementListPanel;
	// 营地繁荣度面板：WBP 可选绑定；不绑则首次点「营地」时 C++ 懒创建并复用。
	UPROPERTY(meta = (BindWidgetOptional)) TObjectPtr<ULDCampProsperityWidget> CampProsperityPanel;
	// 图鉴面板：WBP 可选绑定；不绑则首次点「图鉴」时 C++ 懒创建并复用。
	UPROPERTY(meta = (BindWidgetOptional)) TObjectPtr<ULDCodexWidget> CodexPanel;
	// 技能熟练度面板：WBP 可选绑定；不绑则首次点「技能」时 C++ 懒创建并复用。
	UPROPERTY(meta = (BindWidgetOptional)) TObjectPtr<ULDSkillWidget> SkillPanel;
	// 天气预报全文面板：WBP 可选绑定；不绑则首次点「预报」时 C++ 懒创建并复用。
	UPROPERTY(meta = (BindWidgetOptional)) TObjectPtr<ULDWeatherForecastWidget> WeatherForecastPanel;
	// 快速旅行面板：WBP 可选绑定；不绑则首次交互路牌时 C++ 懒创建并复用。
	UPROPERTY(meta = (BindWidgetOptional)) TObjectPtr<ULDFastTravelWidget> FastTravelPanel;
	// 储物箱面板：WBP 可选绑定；不绑则首次开箱时 C++ 懒创建并复用。
	UPROPERTY(meta = (BindWidgetOptional)) TObjectPtr<ULDStorageChestWidget> StorageChestPanel;
	// 鞍袋逐格面板：WBP 可选绑定；不绑则首次打开鞍袋时 C++ 懒创建并复用。
	UPROPERTY(meta = (BindWidgetOptional)) TObjectPtr<ULDDogSaddlebagWidget> DogSaddlebagPanel;
	// 游商交易面板：WBP 可选绑定；不绑则首次交易时 C++ 懒创建并复用。
	UPROPERTY(meta = (BindWidgetOptional)) TObjectPtr<ULDTradeWidget> TradePanel;
	// 瞭望塔驻守面板：无独立控件类，首次交互塔时 C++ 程序化
	// 拼装（底板+标题/状态行+NPC 滚动列表+底栏三钮）并复用；
	// 不走 WBP 绑定（子控件全由 EnsureWatchtowerGarrisonPanel
	// 生成，WBP 换皮需求出现时再拆独立控件类）。
	UPROPERTY() TObjectPtr<UBorder> WatchtowerGarrisonPanel;
	UPROPERTY() TObjectPtr<UTextBlock> WatchtowerGarrisonTitleText;
	UPROPERTY() TObjectPtr<UTextBlock> WatchtowerGarrisonStatusText;
	UPROPERTY() TObjectPtr<UScrollBox> WatchtowerGarrisonNpcScroll;
	UPROPERTY() TObjectPtr<UButton> BtnWatchtowerToggleEnabled;
	UPROPERTY() TObjectPtr<UButton> BtnWatchtowerUnassign;
	UPROPERTY() TObjectPtr<UButton> BtnWatchtowerGarrisonClose;
	// 游戏流程层（主菜单/暂停/死亡）：WBP 可选绑定；不绑则 HUD 构造时
	// C++ 创建并复用（启动即要显示主菜单，不能等首次点击才懒创建）。
	UPROPERTY(meta = (BindWidgetOptional)) TObjectPtr<ULDGameFlowWidget> GameFlowPanel;
	// 睡眠黑屏控件：WBP 可选绑定；不绑则首次 RequestSleepFade
	// 时 C++ 懒创建并复用（AddToViewport ZOrder 40，不进
	// HUDCanvas，播完自移除、下次起播重新入视口）。
	UPROPERTY(meta = (BindWidgetOptional)) TObjectPtr<ULDSleepFadeWidget> SleepFadeWidget;
	// 新手引导提示条：WBP 可选绑定；不绑则 C++ 创建（上方中部）。
	UPROPERTY(meta = (BindWidgetOptional)) TObjectPtr<ULDTutorialHintWidget> TutorialHint;
	// Toast 轻提示条：WBP 可选绑定；不绑则首次 ShowToast 时
	// C++ 懒创建并复用（上方中部、引导条正下方）。
	UPROPERTY(meta = (BindWidgetOptional)) TObjectPtr<ULDToastWidget> Toast;
	// Boss 血条：WBP 可选绑定；不绑则首次扫描到活 Boss 时
	// C++ 懒创建并复用（Toast 正下方固定槽，不挡战斗/物品栏）。
	UPROPERTY(meta = (BindWidgetOptional)) TObjectPtr<ULDBossHealthWidget> BossHealthBar;
	// 顶部指南针条：WBP 可选绑定；不绑则 C++ 常驻创建（顶中
	// 最上槽，方位+篝火/未清剿据点标记，HitTestInvisible）。
	UPROPERTY(meta = (BindWidgetOptional)) TObjectPtr<ULDCompassWidget> Compass;
	// 瞄准镜开镜覆盖层：WBP 可选绑定；不绑则首次按瞄准钮时
	// C++ 懒创建并复用（全屏 HitTestInvisible，Z 在摇杆之上、
	// 物品栏/战斗钮之下，见 ULDScopeWidget 类注释）。
	UPROPERTY(meta = (BindWidgetOptional)) TObjectPtr<ULDScopeWidget> ScopeOverlay;
	UPROPERTY(meta = (BindWidgetOptional)) TObjectPtr<UWidget> Crosshair;
	UPROPERTY(meta = (BindWidgetOptional)) TObjectPtr<ULDTouchButtonWidget> BtnAttack;
	UPROPERTY(meta = (BindWidgetOptional)) TObjectPtr<ULDTouchButtonWidget> BtnAim;
	UPROPERTY(meta = (BindWidgetOptional)) TObjectPtr<ULDTouchButtonWidget> BtnJump;
	UPROPERTY(meta = (BindWidgetOptional)) TObjectPtr<ULDTouchButtonWidget> BtnSprint;
	UPROPERTY(meta = (BindWidgetOptional)) TObjectPtr<ULDTouchButtonWidget> BtnInteract;
	UPROPERTY(meta = (BindWidgetOptional)) TObjectPtr<ULDTouchButtonWidget> BtnFlashlight;
	// 投掷两钮（燃烧瓶/土制手雷）：WBP 可选绑定，不绑则 C++
	// 补建；常驻次级钮列手电上方两格，钮面带计数、无物置灰
	// 不隐藏（见类注释投掷钮段）。
	UPROPERTY(meta = (BindWidgetOptional)) TObjectPtr<ULDTouchButtonWidget> BtnThrowMolotov;
	UPROPERTY(meta = (BindWidgetOptional)) TObjectPtr<ULDTouchButtonWidget> BtnThrowPipeBomb;
	// 照明弹钮：WBP 可选绑定，不绑则 C++ 补建；常驻次级钮
	// 列手雷上方一格，钮面带计数、无物/冷却/达上限置灰
	// 不隐藏（见类注释照明弹钮段）。
	UPROPERTY(meta = (BindWidgetOptional)) TObjectPtr<ULDTouchButtonWidget> BtnLaunchFlare;
	// 锈铃罐钮：WBP 可选绑定，不绑则 C++ 补建；常驻战斗簇
	// 疾跑钮正上方一格，钮面带计数、无物/冷却/达上限置灰
	// 不隐藏（见类注释锈铃罐钮段）。
	UPROPERTY(meta = (BindWidgetOptional)) TObjectPtr<ULDTouchButtonWidget> BtnThrowNoiseDecoy;
	// 蹲伏切换钮：WBP 可选绑定，不绑则 C++ 补建；常驻次级
	// 钮列照明弹上方一格，点按切换蹲伏（见类注释蹲伏钮段）。
	UPROPERTY(meta = (BindWidgetOptional)) TObjectPtr<ULDTouchButtonWidget> BtnCrouch;
	// 攀爬上梯/脱离钮：WBP 可选绑定，不绑则 C++ 补建；常驻
	// 次级钮列蹲伏上方一格（见类注释攀爬钮段）。
	UPROPERTY(meta = (BindWidgetOptional)) TObjectPtr<ULDTouchButtonWidget> BtnClimb;
	// 切枪钮：WBP 可选绑定，不绑则 C++ 补建；常驻战斗簇
	// 瞄准钮正上方一格，钮面显示当前武器名（见类注释切枪钮段）。
	UPROPERTY(meta = (BindWidgetOptional)) TObjectPtr<ULDTouchButtonWidget> BtnSwitchWeapon;
	// 骑乘驾驶四钮（油门/刹车/下车/加油）：WBP 可选绑定，不绑
	// 则 C++ 补建；默认 Collapsed，仅骑乘摩托时显示。位于次级
	// 钮列左侧一列，与战斗钮同属常驻主界面、绝不进收纳盒
	// （硬规格）。加油钮点按扣汽油桶（主角 TryRefuelMotorcycle）。
	UPROPERTY(meta = (BindWidgetOptional)) TObjectPtr<ULDTouchButtonWidget> BtnThrottle;
	UPROPERTY(meta = (BindWidgetOptional)) TObjectPtr<ULDTouchButtonWidget> BtnBrake;
	UPROPERTY(meta = (BindWidgetOptional)) TObjectPtr<ULDTouchButtonWidget> BtnDismount;
	UPROPERTY(meta = (BindWidgetOptional)) TObjectPtr<ULDTouchButtonWidget> BtnRefuel;
	// 维修钮：WBP 可选绑定，不绑则 C++ 补建；默认 Collapsed，
	// 仅步行近受损摩托时显示（占油门钮槽、与驾驶四钮互斥），
	// 标签带真实造价「维修×N」（废铁数）。点按走主角
	// TryRepairMotorcycle，材料不足错误音+Toast 不假成功。
	UPROPERTY(meta = (BindWidgetOptional)) TObjectPtr<ULDTouchButtonWidget> BtnRepair;
	// 摩托油量/耐久小条 + 叠条标签：WBP 可选绑定，不绑则
	// C++ 补建；默认 Collapsed，仅骑乘时显示（驾驶钮列正
	// 上方），下车隐藏。低油/低耐久变锈橙，不弹窗。
	UPROPERTY(meta = (BindWidgetOptional)) TObjectPtr<ULDSurvivalBarWidget> MotorcycleFuelBar;
	UPROPERTY(meta = (BindWidgetOptional)) TObjectPtr<ULDSurvivalBarWidget> MotorcycleHealthBar;
	UPROPERTY(meta = (BindWidgetOptional)) TObjectPtr<UTextBlock> MotorcycleFuelText;
	UPROPERTY(meta = (BindWidgetOptional)) TObjectPtr<UTextBlock> MotorcycleHealthText;
	// 当前武器耐久条 + 叠条标签：WBP 可选绑定，不绑则 C++
	// 补建；默认 Collapsed，有可损坏的当前武器才显示
	// （切枪钮正上方空槽，HitTestInvisible，见类注释）。
	UPROPERTY(meta = (BindWidgetOptional)) TObjectPtr<ULDSurvivalBarWidget> WeaponDurabilityBar;
	UPROPERTY(meta = (BindWidgetOptional)) TObjectPtr<UTextBlock> WeaponDurabilityText;
	// 发电机油量/负载条 + 叠条标签：WBP 可选绑定，不绑则
	// C++ 补建；默认 Collapsed，无发电机时整组隐藏、停机
	// 灰显（湿身小字正下方固定槽，HitTestInvisible，见
	// 类注释发电机段）。
	UPROPERTY(meta = (BindWidgetOptional)) TObjectPtr<ULDSurvivalBarWidget> GeneratorFuelBar;
	UPROPERTY(meta = (BindWidgetOptional)) TObjectPtr<ULDSurvivalBarWidget> GeneratorLoadBar;
	UPROPERTY(meta = (BindWidgetOptional)) TObjectPtr<UTextBlock> GeneratorFuelText;
	UPROPERTY(meta = (BindWidgetOptional)) TObjectPtr<UTextBlock> GeneratorLoadText;
	// 风场小字（发电机负载条正下方一行）：WBP 可选绑定，
	// 不绑则 C++ 补建；默认 Collapsed，未挂风场组件整条
	// 隐藏（HitTestInvisible，见类注释风场小字段）。
	UPROPERTY(meta = (BindWidgetOptional)) TObjectPtr<UTextBlock> WindFieldText;
	// 稻草人状态小字（风场小字正下方一行）：WBP 可选绑定，
	// 不绑则 C++ 补建；默认 Collapsed，无稻草人整条隐藏
	// （HitTestInvisible，见类注释稻草人段）。
	UPROPERTY(meta = (BindWidgetOptional)) TObjectPtr<UTextBlock> ScarecrowText;

private:
	void EnsureChildren();
	void WireDelegates();
	void ApplyLayout(const FLDUILayoutSpec& Spec);
	void PlaceOnCanvas(UWidget* Widget, const FAnchors& Anchors, FVector2D Alignment,
		FVector2D Position, FVector2D Size, int32 ZOrder);
	void PollDirtyState(bool bForce);
	void EnsureSettingsPanel();
	void EnsureCraftBuildPanel();
	void EnsureBackpackPanel();
	void EnsureQuestLogPanel();
	void EnsureWorldMapPanel();
	void EnsureRadioLogPanel();
	void EnsureAchievementListPanel();
	void EnsureCampProsperityPanel();
	void EnsureCodexPanel();
	void EnsureSkillPanel();
	void EnsureWeatherForecastPanel();
	void EnsureFastTravelPanel();
	void EnsureStorageChestPanel();
	void EnsureDogSaddlebagPanel();
	void EnsureTradePanel();
	// 瞭望塔驻守面板懒创建（程序化拼装，见成员注释）与内容
	// 刷新（塔状态行 + 存活 NPC 行重建；打开/指派/撤下/开关
	// 切换/驻守生效变化时调，事件驱动无轮询）。
	void EnsureWatchtowerGarrisonPanel();
	void RefreshWatchtowerGarrisonPanel();
	// 塔侧指派与 NPC 职责对账（借流式补绑定时器 2~4 秒一拍，
	// 无新增定时器）：塔已指派但 NPC 无职责/职责塔不符时补派
	// （读档 GarrisonNpcId 对号重绑后 NPC 自动回塔靠这条）；
	// NPC 有职责但无任何塔指派他（塔被拆除/指派被清）时清
	// 职责回作息。只扫塔与 NPC 两类个位数 Actor。
	void ReconcileWatchtowerGarrisonDuties();
	// 面板互斥统一入口：关全部面板（制作面板关闭含取消放置，
	// 大地图关闭含停 1Hz 位姿定时器，储物箱关闭含合盖解绑，
	// 交易面板关闭含 CloseTradeSession 解绑游商委托）。
	// 开任一面板/流程层打开（暂停/死亡）前调，储物箱/交易随之自动关。
	void CloseAllPanels();
	void EnsureGameFlowPanel();
	// 睡眠黑屏懒创建（首次 RequestSleepFade 时建，仿 Toast
	// 懒创建口径）；创建时绑全黑/结束委托（AddUnique 去重）。
	void EnsureSleepFadeWidget();
	// 暂停/死亡界面打开前收黑幕：播放中 HideImmediately
	// （补发全黑结算+结束委托后自移除），未播放无操作。
	void HideSleepFadeImmediately();
	// Toast 懒创建（首次 ShowToast/钓鱼反馈时才建，仿设置面板
	// 懒创建口径）；创建后立即按当前布局规格落位。
	void EnsureToast();
	// Toast 落位（ApplyLayout 与懒创建共用同一公式，防两处漂移）。
	void PlaceToast(const FLDUILayoutSpec& Spec);
	// Boss 血条懒创建/落位/扫描绑定（仿 Toast；扫描复用流式
	// 补绑时器，脱战距离滞回在 Refresh 内判定，不新增 Tick）。
	void EnsureBossHealthBar();
	void PlaceBossHealthBar(const FLDUILayoutSpec& Spec);
	void RefreshBossHealthBinding();
	// 解绑全部已绑钓点的钓鱼委托（NativeDestruct 用）。
	void UnbindFishingSpots();
	// 解绑全部已绑绊索的警报委托（NativeDestruct 用）。
	void UnbindTripwireAlarms();
	void UnbindWatchtowers();
	void UnbindSnareTraps();
	// 解绑全部已绑攀爬物的体力耗尽委托（NativeDestruct 用）。
	void UnbindClimbables();
	// 流式补绑：首次 Refresh*Bindings 时启动低频定时器（仅
	// 游戏世界、HUD 存活期；已在跑不重复启动），周期补绑
	// 流式加载后生成的预置绊索/钓点，NativeDestruct 清表。
	void EnsureStreamingRebindTimer();
	// 补绑定时器回调：扫一遍绊索+钓点补绑未绑实例；有新增
	// 回 2 秒快扫，连续无新增降到 4 秒慢扫（见类注释）。
	void HandleStreamingRebindTimer();
	// 感染条接线：绑/解主角感染组件委托（换绑先解旧、AddUnique
	// 防重复；BindToPlayer 早于构造时委托先绑上，NativeConstruct
	// 补绑补刷，仿快捷栏口径）。
	void BindInfectionComponent(ULDInfectionComponent* InInfection);
	void UnbindInfectionComponent();
	// 成就 Toast 接线：绑/解主角成就组件解锁委托（换绑先解旧、
	// AddUnique 防重复；BindToPlayer 早于构造时委托先绑上，
	// Toast 懒创建不依赖构造完成）。
	void BindAchievementComponent(ULDAchievementComponent* InAchievement);
	void UnbindAchievementComponent();
	// 图鉴 Toast 接线：绑/解主角图鉴组件解锁委托（口径同成就）。
	void BindCodexComponent(ULDCodexComponent* InCodex);
	void UnbindCodexComponent();
	// 图鉴解锁播报挂起对账（期望状态式，幂等）：任一非图鉴
	// 面板（设置/制作建造/背包/任务/地图/电台/成就/营地/
	// 技能/快速旅行/储物箱/交易/瞭望塔驻守）打开、收纳盒展开（图鉴
	// 面板打开时不计，见 cpp）或流程层（主菜单/暂停/死亡）
	// 打开时，HUD 对已绑图鉴组件持恰好一次
	// BeginUnlockAnnouncementSuspension；全部关闭后配对
	// End 一次，待播解锁由组件 End 后 0.8 秒合并播出。
	// 图鉴面板本身打开不挂起。HUD 只持 0/1 次，与读档挂起
	// 计数叠加互不吃掉对方的 End。调用点：各 SetXOpen/
	// OpenX 末尾、CloseAllPanels、收纳盒展开/收起、流程层
	// 打开、Bind/UnbindCodexComponent，并借既有 10Hz
	// PollDirtyState 兜底流程层内部关闭（继续/重生/恢复
	// 无关闭委托）；无新增 Tick。换绑/销毁走
	// UnbindCodexComponent 配对 End，不泄漏到下一局。
	void SyncCodexAnnouncementSuspension();
	// 血月接线：扫描绑定关卡血月管理器三条委托（预警/开始/
	// 存活；换管理器先解旧，AddUnique 防重复）。返回本次是否
	// 新绑到管理器（流式补绑快慢扫判定用）。NativeConstruct/
	// BindToPlayer 各扫一次，流式/晚生成靠补绑定时器兜底。
	int32 RefreshBloodMoonBinding();
	void UnbindBloodMoon();
	// 路牌接线：预绑在册路牌消息/开面板委托（解锁 Toast 在
	// 交互前发生，必须预绑；去重+失效清理，返回新绑数）。
	int32 RefreshFastTravelSignBindingsInternal();
	void UnbindFastTravelSigns();
	// 按已绑感染组件当前值/阶段刷新感染条+阶段标签（事件驱动，
	// 无 Tick；无组件或感染为 0 时整条隐藏，防旧 Pawn 残留）。
	void RefreshInfectionBarInternal(bool bForce);
	// 辐射条/摩托接线（集成批）：扫描绑定全图辐射区与摩托车
	// （去重、失效清理，返回本次新绑数供流式补绑快慢扫判定）。
	// 辐射值/阶段委托只绑一个区（多区同步广播防重复刷新），
	// 进区提示绑全部区；摩托绑全部的骑乘/消息委托。流式后
	// 生成的实例由补绑定时器周期补绑，NativeDestruct 解绑。
	int32 RefreshRadiationZoneBindings();
	int32 RefreshMotorcycleBindings();
	void UnbindRadiationZones();
	void UnbindMotorcycles();
	// 按已绑辐射区当前值/阶段刷新辐射条+标签（事件驱动；
	// 无区或辐射近 0 时整条隐藏，防旧状态残留）。
	void RefreshRadiationBarInternal(bool bForce);
	// 骑乘状态同步：按当前骑乘摩托显隐驾驶四钮+油量/耐久
	// 条并清驾驶输入（下车/换玩家/车销毁时调用，防油门
	// 残留喂给下一台车）；骑乘时顺带藏维修钮并强制刷条。
	void SyncDrivingButtons();
	// 按当前骑乘摩托真值刷新油量/耐久条+标签（条内脏比较；
	// 低油/低耐久阈值每刷按车参数对齐，蓝图改参即生效）。
	// 骑乘期 10Hz 轮询与加油/受击/维修事件共用此入口。
	void RefreshMotorcycleBars(bool bForce);
	// 10Hz 轮询对账：骑乘关系与车侧真值对齐（漏广播补显/
	// 残留清掉，含死亡下车、车销毁），并按步行近车状态
	// 显隐维修钮+更新造价标签。只遍历已绑摩托（个位数）。
	void UpdateMotorcycleProximityUI();
	// 餐食增益接线：绑/解主角增益组件三条委托（换绑先解旧、
	// AddUnique 防重复；BindToPlayer 早于构造时委托先绑上，
	// NativeConstruct 补绑补刷，仿感染条口径）。
	void BindMealBuffComponent(ULDMealBuffComponent* InMealBuff);
	void UnbindMealBuffComponent();
	// 伤势接线：绑/解主角伤势组件三条委托（出血/骨折变化
	// Toast Normal 轻提示 + 小字刷新，恢复进度刷百分比；
	// 事件驱动无 Tick，仿餐食增益条口径）。
	void BindWoundComponent(ULDWoundComponent* InWound);
	void UnbindWoundComponent();
	void RefreshWoundBarInternal(bool bForce);
	// 雨天湿身接线：绑/解主角湿身组件 OnWetnessMessage 转
	// 既有 Toast Normal（文案组件侧已节流）；小字不绑委托，
	// 借既有 10Hz PollDirtyState 低频轮询读 GetStatusHintText
	// 脏比较刷新（空文本隐藏），无新增 Tick/定时器。
	void BindWetnessComponent(ULDWetnessComponent* InWetness);
	void UnbindWetnessComponent();
	// 夜间光源吸引接线：绑/解主角光源组件
	// OnLightAttractionMessage 转既有 Toast Normal（首次
	// 暴露提示，组件侧冷却节流）；无小字行、不轮询，
	// 不占屏不挡战斗钮/物品栏。
	void BindLightAttractionComponent(ULDLightAttractionComponent* InLightAttraction);
	void UnbindLightAttractionComponent();
	void RefreshWetnessHintInternal(bool bForce);
	// 酸雨接线：绑/解主角酸雨组件 OnAcidRainMessage 转既有
	// Toast Normal（将至/开始/腐蚀警告/雨停，组件侧节流）；
	// 小字借既有 10Hz PollDirtyState 轮询读 GetStatusHintText
	// 脏比较刷新（空文本隐藏），无新增 Tick/定时器，口径同湿身。
	void BindAcidRainComponent(ULDAcidRainComponent* InAcidRain);
	void UnbindAcidRainComponent();
	void RefreshAcidRainHintInternal(bool bForce);
	// 寒潮接线：绑/解主角寒潮组件 OnColdSnapMessage 转既有
	// Toast Normal（将至/到了/挨冻警告/过去了，组件侧节流）；
	// 小字借既有 10Hz PollDirtyState 轮询读 GetStatusHintText
	// 脏比较刷新（空文本隐藏），无新增 Tick/定时器，口径同酸雨。
	void BindColdSnapComponent(ULDColdSnapComponent* InColdSnap);
	void UnbindColdSnapComponent();
	void RefreshColdSnapHintInternal(bool bForce);
	// 四季接线：绑/解主角四季组件 OnSeasonMessage 转既有
	// Toast Normal（换季/最后一天预告，组件侧节流+黎明
	// 广播）、OnSeasonRadioLog 转电台面板 AppendLogEntry
	// （仿无线电求救懒创建暂存口径）；季节小字不新增常驻
	// 行，GetSeasonShortText() 拼到既有天数行尾随其分钟
	// 脏比较刷新（换绑时失效天数缓存强制重绘），无新增
	// Tick/定时器，战斗按钮常驻不动。
	void BindSeasonComponent(ULDSeasonComponent* InSeason);
	void UnbindSeasonComponent();
	// 武器涂层接线：绑/解主角涂层组件 OnCoatingChanged/
	// OnCoatingExpired 事件驱动刷小字（只显当前槽次数，
	// 切枪经 HandleWeaponEquipped 补刷；无涂层隐藏，
	// 不弹窗、无轮询）。
	void BindAmmoCoatingComponent(ULDAmmoCoatingComponent* InCoating);
	void UnbindAmmoCoatingComponent();
	void RefreshCoatingHintInternal(bool bForce);
	// 天气预报接线：绑/解主角预报组件 OnForecastUpdated
	// 刷头条小字、OnForecastMessage 转 Toast Normal、
	// OnForecastRadioLog 转电台日志（只黎明边界入电台、
	// 黄昏只 Toast，防 30 行日志被每日 2 条全文挤占）。
	void BindWeatherForecastComponent(ULDWeatherForecastComponent* InForecast);
	void UnbindWeatherForecastComponent();
	void RefreshForecastHintInternal(bool bForce);
	// 地图迷雾探索接线：绑/解主角探索组件里程碑委托
	//（OnExplorationMessage 转 Toast Normal 不弹窗、
	// OnExplorationRadioLog 转电台面板 AppendLogEntry，仿
	// 四季口径），并把组件转绑给右上小地图做标记过滤（小
	// 地图不开迷雾遮罩，迷雾只在大地图）；无新增 Tick/定时
	// 器，战斗按钮/物品栏不动。
	void BindMapExplorationComponent(ULDMapExplorationComponent* InExploration);
	void UnbindMapExplorationComponent();
	// 无线电求救接线：扫描绑定关卡求救 Actor 的
	// OnDistressMessage（转 Toast Normal）与 OnRadioLogEntry
	// （转电台面板 AppendLogEntry），并顺带让主角补接围困
	// 怪回调+奖励委托（BindDistressSignalDelegates，换
	// Pawn/流式晚加载不漏）。返回本次是否新绑（流式补绑
	// 快慢扫判定用，仿 RefreshBloodMoonBinding）。
	int32 RefreshDistressBindingInternal();
	void UnbindDistress();
	// 夜袭战报接线：扫描绑定关卡夜袭管理器 OnReportReady
	// 显示多行战报面板约 7 秒（只统计不发奖——存活奖走既有
	// 昼夜->任务/血月两条线，本回调绝不发奖，见
	// Docs/NightRaidReport.md）。换管理器先解旧，AddUnique
	// 防重复；NativeConstruct/BindToPlayer 各扫一次，流式/
	// 晚生成靠补绑定时器兜底。返回本次是否新绑（补绑定快
	// 慢扫判定用，仿 RefreshBloodMoonBinding）。
	int32 RefreshNightRaidReportBinding();
	void UnbindNightRaidReport();
	// 显示战报文本并起自动收起定时器（空文本不显示）；
	// 晚绑定补显上一夜也走这里，同一夜只补显一次。
	void ShowNightRaidReportText(const FText& ReportText);
	void HideNightRaidReport();
	// 夜袭奖励接线：绑/解主角任务组件夜袭存活奖励委托
	// （黎明结算弹 Toast，仿餐食增益口径）。
	void BindQuestRewardComponent(ULDQuestComponent* InQuest);
	void UnbindQuestRewardComponent();
	// 按已绑增益组件生效集合刷新增益小条（事件驱动 + 生效期
	// 间 1Hz 定时器刷剩余时间；无组件或无增益时整条隐藏并
	// 停表，防旧 Pawn 残留）。
	void RefreshMealBuffBarInternal(bool bForce);
	// 增益剩余时间 1Hz 刷新拍（仅有增益生效时定时器在跑，
	// 无增益即停，零常驻轮询；与组件自身 1Hz 结算同频）。
	void HandleMealBuffRefreshTimer();
	// 繁荣度角标接线：绑/解主角繁荣度组件等级变化委托
	// （换绑先解旧、AddUnique 防重复；BindToPlayer 早于构造
	// 时委托先绑上，NativeConstruct 补绑补刷，仿餐食增益条
	// 口径）。
	void BindCampProsperityComponent(ULDCampProsperityComponent* InProsperity);
	void UnbindCampProsperityComponent();
	// 按已绑繁荣度组件当前等级刷新角标（事件驱动 + 低频
	// 定时器兜底静默变化，无 Tick；无组件时整条隐藏，
	// 防旧 Pawn 残留）。
	void RefreshCampProsperityBadgeInternal(bool bForce);
	// 角标低频兜底拍（首拍绑定后 2.5 秒、之后 10 秒一拍，
	// 只读缓存等级脏比较；见类注释繁荣度角标段）。
	void HandleProsperityBadgeRefreshTimer();
	// 流程层打开（暂停/死亡）前清持续输入状态：UIOnly 期间手指松开
	// 事件进不了战斗钮，不清则恢复游戏后疾跑/瞄准可能卡死。
	void ClearHeldInputState();
	void SetAiming(bool bInAiming);
	// 瞄准镜覆盖层懒创建/落位（仿 Toast；首次开镜才建）。
	// 落位全屏锚点，ApplyLayout 与懒创建共用 PlaceScopeOverlay。
	void EnsureScopeOverlay();
	void PlaceScopeOverlay();
	// 普通准星显隐统一口径：开镜且未进镜面且存活才显示
	// （镜内十字分划取代普通准星，不叠双准星）。
	void SyncCrosshairVisibility();
	// 镜面显隐变化回调：同步普通准星，进镜时清疾跑（开镜期
	// 疾跑钮改作屏息，见 HandleButtonPressed）。
	UFUNCTION() void HandleScopeActiveChanged(bool bScopeActive);
	// 快捷栏接线：绑/解主角背包委托（换绑先解旧、AddUnique 防
	// 重复；BindToPlayer 早于构造时委托先绑上，NativeConstruct
	// 补绑补刷，仿 QuestTracker 补绑口径）。同绑同解背包拥有者
	// 的食物腐败组件档位委托（快捷栏腐败小字标色）。
	void BindInventoryComponent(ULDInventoryComponent* InInventory);
	void UnbindInventoryComponent();
	// 按背包当前状态回刷快捷栏数据+选中框（事件驱动，无 Tick；
	// 无背包时清空格子防旧 Pawn 物品残留）。逐格按绑定背包格
	// 查新鲜度档位填腐败小字（口径同背包格，无数据不标色）。
	void RefreshHotbarFromInventory();
	// 投掷钮计数/置灰/冷却罩刷新（事件驱动为主：背包
	// OnInventoryChanged 与绑定即刷；冷却到期无事件，借
	// PollDirtyState 10Hz 脏轮询对账，计数/冷却态没变零重绘，
	// 冷却罩比例走钮自身脏比较）。bForce 跳过脏比较全刷。
	void RefreshThrowableButtons(bool bForce = false);
	// 投掷钮点按：调战斗组件 TryThrowThrowable，失败
	// PlayUIError + Toast 报原因（无物/冷却中/生成失败），
	// 成功只刷钮面计数与冷却置灰、不弹 Toast。
	void TryThrowThrowableFromHUD(bool bPipeBomb);
	// 照明弹钮计数/置灰/冷却罩刷新（口径同投掷钮：背包事件
	// 为主、PollDirtyState 10Hz 对账冷却/上限到期）。
	void RefreshFlareButton(bool bForce = false);
	// 照明弹钮点按：调战斗组件 TryLaunchFlare，失败
	// PlayUIError + Toast 报原因（无物/冷却/达上限/生成
	// 失败），成功只刷钮面计数与冷却置灰、不弹 Toast。
	void TryLaunchFlareFromHUD();
	// 锈铃罐钮计数/置灰/冷却罩刷新（口径同照明弹钮：背包
	// 事件为主、PollDirtyState 10Hz 对账冷却/上限到期）。
	void RefreshNoiseDecoyButton(bool bForce = false);
	// 锈铃罐钮点按：骑乘禁投先行（同投掷钮），调战斗组件
	// TryThrowNoiseDecoy，失败 PlayUIError + Toast 报原因
	// （无物/冷却/达上限/生成失败），成功只刷钮面计数与
	// 冷却置灰、不弹 Toast。
	void TryThrowNoiseDecoyFromHUD();
	// 蹲伏钮接线：绑/解主角潜行组件 OnCrouchChanged（换绑
	// 先解旧、AddUnique 防重复；BindToPlayer 早于构造时
	// 委托先绑上，NativeConstruct 经 PollDirtyState(true)
	// 补刷钮面，仿感染条口径）。
	void BindStealthComponent(ULDStealthComponent* InStealth);
	void UnbindStealthComponent();
	// 按当前蹲伏真值刷钮面标签/透明度（脏比较：状态没变
	// 零重绘；无玩家/无潜行组件按站立显示）。事件驱动为
	// 主，PollDirtyState 10Hz 对账兜底漏绑/换 Pawn。
	void RefreshCrouchButton(bool bForce = false);
	// 攀爬钮接线：绑/解主角 OnClimbStateChanged（换绑先解
	// 旧、AddUnique 防重复；口径同 BindStealthComponent）。
	void BindClimbPlayer(ALDPlayerCharacter* InPlayer);
	void UnbindClimbPlayer();
	// 按攀爬真值刷钮面（0 无可攀爬置灰/1 可攀爬高亮/
	// 2 攀爬中「脱离」；脏比较状态没变零重绘）。事件为主，
	// PollDirtyState 10Hz 对账兜底候选登记漏绑/换 Pawn。
	void RefreshClimbButton(bool bForce = false);
	// 切枪钮接线：绑/解主角战斗组件 OnWeaponEquipped（换绑
	// 先解旧、AddUnique 防重复；BindToPlayer 早于构造时委托
	// 先绑上，NativeConstruct 补绑补刷，仿蹲伏钮口径）。
	void BindCombatComponent(ULDCombatComponent* InCombat);
	void UnbindCombatComponent();
	// 按武器栏真值刷切枪钮面（「切枪/当前武器名」两行；
	// 已装备 <2 把置灰不隐藏；脏比较：槽位/把数/武器名
	// 没变零重绘）。事件驱动为主，PollDirtyState 10Hz
	// 对账兜底非当前槽卸下等不广播变化，无新增 Tick。
	void RefreshSwitchWeaponButton(bool bForce = false);
	// 武器耐久条接线：按当前武器换绑 OnDurabilityChanged/
	// OnBroken（换绑先解旧、AddUnique 防重复；BindToPlayer
	// 早于构造时委托先绑上，NativeConstruct 经
	// BindCombatComponent 补绑补刷，仿切枪钮口径）。
	// BindCombatComponent/HandleWeaponEquipped 调用。
	void BindCurrentWeaponDurability();
	void UnbindWeaponDurability();
	// 按当前武器真值刷耐久条+标签（脏比较：武器/整数百分
	// 比/状态档/武器名没变零重绘；无武器或不损坏武器整条
	// 隐藏）。事件驱动为主，无 Tick/轮询。
	void RefreshWeaponDurabilityBar(bool bForce = false);
	// 修理成功 Toast 接线：绑/解主角改装组件
	// OnWeaponRepaired（口径同成就 Toast；失败不弹，原因
	// 已在改装面板状态行）。
	void BindWeaponModComponent(ULDWeaponModComponent* InWeaponMods);
	void UnbindWeaponModComponent();
	// 发电机接线：扫描绑定全部已发现发电机三条委托（去重、
	// 失效清理，返回本次新绑数供流式补绑快慢扫判定，仿
	// RefreshMotorcycleBindings）；显示台选择与刷新口径见
	// 类注释发电机段。NativeDestruct 全解绑防销毁后回调。
	int32 RefreshGeneratorBindingsInternal();
	void UnbindGenerators();
	// 按显示台真值刷油量/负载条+标签（脏比较：显示台/运转/
	// 油量整数/负载整数/需求整数/低油/没油/超载任一变化才
	// 重绘；无台整组隐藏，停机灰显，事件驱动无轮询）。
	void RefreshGeneratorBarsInternal(bool bForce);
	// 风场接线：绑/解主角风场组件（组件无委托，绑定即刷
	// 一次并启动 5 秒定时器跟随风场节拍读
	// GetWindFieldSummary 脏比较；未挂组件整条隐藏且不
	// 启动定时器，解绑/销毁清表，见类注释风场小字段）。
	void BindWindFieldComponent(ULDWindFieldComponent* InWindField);
	void UnbindWindFieldComponent();
	void RefreshWindFieldTextInternal(bool bForce);
	void HandleWindFieldRefreshTimer();
	// 稻草人接线：扫描绑定全部稻草人两条委托（去重、失效
	// 清理，返回本次新绑数供流式补绑快慢扫判定，仿
	// RefreshGeneratorBindingsInternal）；汇总小字口径见类
	// 注释稻草人段。NativeDestruct 全解绑防销毁后回调。
	int32 RefreshScarecrowBindingsInternal();
	void UnbindScarecrows();
	// 按全部已绑稻草人真值汇总刷状态小字（脏比较：文案+
	// 状态色档没变零重绘；无稻草人整条隐藏）。事件驱动+
	// 流式补绑扫描低频对账，无 Tick/新定时器。
	void RefreshScarecrowTextInternal(bool bForce);
	// 引住数变化（只在数量变化时广播）-> 刷汇总小字。
	UFUNCTION() void HandleScarecrowAttractedChanged(
		ALDScarecrow* Scarecrow, int32 AttractedCount);
	// 破损翻转：撕烂 -> 锈橙 Toast 报位置名+修理提示；
	// 修回 -> Normal Toast 恢复引怪；两者都刷汇总小字。
	UFUNCTION() void HandleScarecrowBrokenChanged(
		ALDScarecrow* Scarecrow, bool bBroken);
	void RepeatAttack();

	UFUNCTION() void HandleButtonPressed(ELDCombatAction Action);
	UFUNCTION() void HandleButtonReleased(ELDCombatAction Action);
	UFUNCTION() void HandleButtonLongPress(ELDCombatAction Action);
	// 蹲伏钮点按（单独绑定不走通用分发，Action 参数忽略，
	// 见类注释蹲伏钮段）：切换蹲伏，站起被挡 PlayUIError
	// + Toast 说明；成功只刷钮面、不弹 Toast。
	UFUNCTION() void HandleCrouchButtonPressed(ELDCombatAction Action);
	// 蹲伏状态变化（触屏钮/键鼠 Ctrl、C/死亡读档重置都经
	// 组件广播到这里）-> 刷钮面。
	UFUNCTION() void HandleCrouchChanged(bool bCrouching);
	// 攀爬钮点按（单独绑定不走通用分发，Action 参数忽略）：
	// 上梯/脱离走主角 TryToggleClimb，无可攀爬物 PlayUIError
	// + Toast，上梯成功 Toast 提示摇杆上下/跳跃脱离。
	UFUNCTION() void HandleClimbButtonPressed(ELDCombatAction Action);
	// 攀爬状态变化（上梯/脱离/候选登记）-> 刷钮面
	UFUNCTION() void HandleClimbStateChanged(bool bClimbing, bool bCanClimb);
	// 切枪钮点按（单独绑定不走通用分发，Action 参数忽略，
	// 见类注释切枪钮段）：CycleWeapon(+1) 循环切换，失败
	// PlayUIError + Toast 报原因（无武器/只有一把/拉弓中）。
	UFUNCTION() void HandleSwitchWeaponButtonPressed(ELDCombatAction Action);
	// 当前武器变化（切枪钮/键鼠 Tab·滚轮/背包装备都经战斗
	// 组件广播到这里）-> 清长按攻击连打定时器（按住攻击
	// 不带给新武器）+ 刷切枪钮面。开镜状态不强制关，
	// 瞄准镜覆盖层自绑同一委托收镜/换倍率。
	UFUNCTION() void HandleWeaponEquipped(ALDWeaponBase* Weapon);
	// 当前武器耐久变化（整数百分比/状态档变化才广播）-> 刷
	// 耐久条；读当前武器真值，旧武器迟到广播脏比较即吞。
	UFUNCTION() void HandleWeaponDurabilityChanged(float InDurability, float InMaxDurability);
	// 当前武器损坏 -> 强制刷耐久条红档（不弹 Toast，条上
	// 文案已指路工作台修理，静默口径）。
	UFUNCTION() void HandleWeaponBroken();
	// 修理成功 -> 既有 Toast Normal「已修理：武器名 耐久
	// 回满（+N）」+ 强制刷耐久条；失败不经此委托、不弹。
	UFUNCTION() void HandleWeaponRepaired(FName WeaponId, float RestoredDurability);
	// 发电机事件（只认显示台，其余台事件直接吞掉不抢显示；
	// 读显示台真值刷新，不信任参数防迟到广播串台）：
	// 油量整数变化/加油、开关机/油尽停机、运转期噪音脉冲
	// （借它约 5 秒一拍刷负载真值）、太阳能并网总供电变化
	// （v37，停机只靠太阳能时靠它跟上出力曲线）。
	UFUNCTION() void HandleGeneratorFuelChanged(ALDGenerator* Generator, float Fuel01);
	UFUNCTION() void HandleGeneratorPowerChanged(ALDGenerator* Generator, bool bRunning);
	UFUNCTION() void HandleGeneratorNoisePulse(ALDGenerator* Generator, FVector Location, float Radius);
	UFUNCTION() void HandleGeneratorSupplyChanged(ALDGenerator* Generator, float TotalSupplyWatts);
	UFUNCTION() void HandleJoystickMoved(FVector2D MoveVector);
	UFUNCTION() void HandleJoystickReleased();
	UFUNCTION() void HandleLookDelta(float YawDelta, float PitchDelta);
	UFUNCTION() void HandleHotbarSelection(int32 Index);
	UFUNCTION() void HandleHotbarSwap(int32 FromIndex, int32 ToIndex);
	UFUNCTION() void HandleDrawerEntry(ELDDrawerEntry Entry);
	UFUNCTION() void HandleSettingsClosed();
	// 设置面板「重看新手引导」转发：调引导条 RestartTutorial()
	// （清持久化从第一步重跑）；面板关闭由设置面板随后广播
	// OnClosed 走 HandleSettingsClosed，本处理不重复关。
	UFUNCTION() void HandleReplayTutorialRequested();
	UFUNCTION() void HandleCraftBuildClosed();
	UFUNCTION() void HandleBackpackClosed();
	UFUNCTION() void HandleQuestLogClosed();
	UFUNCTION() void HandleWorldMapClosed();
	UFUNCTION() void HandleRadioLogClosed();
	UFUNCTION() void HandleAchievementListClosed();
	UFUNCTION() void HandleCampProsperityClosed();
	UFUNCTION() void HandleCodexClosed();
	UFUNCTION() void HandleSkillClosed();
	UFUNCTION() void HandleWeatherForecastClosed();
	UFUNCTION() void HandleFastTravelClosed();
	// 旅行面板点选失败：转 Toast 报原因（错误音面板已播；
	// 路牌侧 OnTravelMessage 同文案先到一遍，单槽覆盖不双显）。
	UFUNCTION() void HandleFastTravelFailed(FText Reason);
	// 收纳盒「成就」条目注入（条目定义在 ULDSideDrawerWidget 的
	// Entries/EntryLabel，本线只改 HUD）：EnsureChildren 在 Drawer
	// 入树前把 ELDDrawerEntry::Achievements 插进其公开 Entries
	// （纯 C++ 路径条目按钮随之生成），再按按钮名补「成就」文案
	// （EntryLabel 尚无此枚举 case、默认空文案；只补空文案按钮，
	// 不误改既有条目）。WBP 预绑 Drawer 若已先行构造、条目已
	// 生成，注入不生效，需设计器在 Entries 里加 Achievements
	// 并给 SideDrawer 的 EntryLabel 补 case（集成方可选清理：
	// 两处补上后本注入与文案补丁可删，HandleDrawerEntry 不变）。
	void EnsureAchievementDrawerEntry();
	void FixAchievementDrawerEntryLabel();
	// 收纳盒「图鉴」条目注入回退（口径同成就注入）：默认
	// Entries 已含 Codex、EntryLabel 已有「图鉴」文案，纯 C++
	// 路径无需注入；WBP 预绑 Drawer 的 Entries 若缺 Codex 且
	// 条目按钮尚未生成，在此插到「成就」之后（无成就则「暂停」
	// 之前）；按钮已生成则不注入防错位，需设计器补 Entries。
	void EnsureCodexDrawerEntry();
	void FixCodexDrawerEntryLabel();
	// 收纳盒「技能」条目注入回退（口径同图鉴注入）：默认
	// Entries 已含 Skills、EntryLabel 已有「技能」文案，纯 C++
	// 路径无需注入；WBP 预绑 Drawer 的 Entries 若缺 Skills 且
	// 条目按钮尚未生成，在此插到「图鉴」之后（无图鉴则「成就」
	// 之后、再无则「暂停」之前）；按钮已生成则不注入防错位，
	// 需设计器补 Entries。
	void EnsureSkillDrawerEntry();
	void FixSkillDrawerEntryLabel();
	// 收纳盒「预报」条目注入回退（口径同技能注入）：默认
	// Entries 已含 Forecast、EntryLabel 已有「预报」文案，纯
	// C++ 路径无需注入；WBP 预绑 Drawer 的 Entries 若缺
	// Forecast 且条目按钮尚未生成，在此插到「技能」之后（无
	// 技能则「图鉴」之后、再无则「暂停」之前）；按钮已生成
	// 则不注入防错位，需设计器补 Entries。
	void EnsureForecastDrawerEntry();
	void FixForecastDrawerEntryLabel();
	// 收纳盒展开时再补一次文案：覆盖条目按钮在 EnsureChildren
	// 之后才构造完成的时序（事件驱动，无轮询）。
	UFUNCTION() void HandleDrawerToggled(bool bOpen);
	UFUNCTION() void HandleStorageChestClosed();
	// 鞍袋面板关闭（关闭钮 OnClosed）-> 收起并解绑犬委托
	UFUNCTION() void HandleDogSaddlebagClosed();
	// 鞍袋可用性丢失（打开期间犬倒地/点格超距）-> 收起+Toast 分因
	UFUNCTION() void HandleDogSaddlebagAccessLost(FText Reason);
	// 背包犬装备条「打开鞍袋」请求 -> OpenDogSaddlebag
	UFUNCTION() void HandleDogSaddlebagRequested();
	// 交易面板关闭（关闭钮/游商入夜离场 OnClosed）-> 收起并解绑
	UFUNCTION() void HandleTradeClosed();
	// 成就解锁 -> 既有 Toast Normal 风格「成就解锁：{标题}」
	UFUNCTION() void HandleAchievementUnlocked(FName AchievementId, FText Title, FText Description);
	// 图鉴解锁 -> 既有 Toast Normal 风格「图鉴解锁：{标题}」
	UFUNCTION() void HandleCodexEntryUnlocked(FName EntryId, ELDCodexCategory Category,
		FText Title, FText Description);
	// Boss 击败 -> 图鉴首领条目（绑在血条扫描处，见 cpp）
	UFUNCTION() void HandleBossDefeatedForCodex();
	// 血月事件：预警 Toast（文案走管理器 GetWarningMessageText）；
	// 开始时 TriggerSurge 抬同屏上限（画质档缩放，见 cpp 注释
	// 防与夜袭 Boss 双重加压）；黎明存活发奖+Toast 报实际发放。
	UFUNCTION() void HandleBloodMoonWarning(ALDBloodMoonManager* Manager, int32 BloodMoonDay);
	UFUNCTION() void HandleBloodMoonStarted(ALDBloodMoonManager* Manager, int32 BloodMoonDay);
	UFUNCTION() void HandleBloodMoonSurvived(ALDBloodMoonManager* Manager, int32 BloodMoonDay);
	// 路牌事件：交互请求开旅行面板；中文短句（解锁/赶到/拒绝）
	// 转既有单槽 Toast Normal 风格，不弹窗。
	UFUNCTION() void HandleFastTravelMenuRequested(ALDFastTravelSign* Sign);
	UFUNCTION() void HandleFastTravelMessage(FText Message);
	// 快速旅行真战斗守卫（注入每块路牌 TravelGuard，见
	// RefreshFastTravelSignBindingsInternal）：路牌内置夜间/
	// 夜袭/20m 近敌代理之外再判真战斗——35m 内有活感染者
	// AI 处于 Chase/Attack 锁定玩家、或最近 5 秒玩家受击
	// （受击组件 OnDamaged）/出手（战斗组件 OnAttackPerformed）
	// 任一成立即禁传，拒绝短句按命中项写回各路牌
	// GuardBlockMessage。事件记时+判定那一刻扫描，无 Tick/
	// 无轮询；面板逐行预检同帧多次调用走 0.25s 结果缓存，
	// 不重复全图扫。注：感染者普攻直扣生存组件不经受击
	// 组件，受击记时抓不到普攻——但普攻者必在 Attack 态且
	// 贴身，锁定判定+近敌代理双覆盖，不漏。
	UFUNCTION() bool HandleFastTravelGuard(AActor* Traveler,
		ALDFastTravelSign* TargetSign);
	UFUNCTION() void HandlePlayerAttackPerformedForTravelGuard(
		ALDWeaponBase* Weapon);
	UFUNCTION() void HandlePlayerDamagedForTravelGuard(float FinalDamage,
		const FLDDamageInfo& Info);
	UFUNCTION() void HandlePlayerDeath();
	// 睡眠黑屏全黑/结束回调：全黑执行挂起床铺结算，结束清
	// 挂起引用（控件已自隐藏自移除）。
	UFUNCTION() void HandleSleepFadeBlackReached();
	UFUNCTION() void HandleSleepFadeFinished();
	// 挂起结算的床铺（弱引用；全黑/结束时清）
	TWeakObjectPtr<ALDBedroll> PendingSleepBedroll;
	// 钓鱼反馈：Prompt 文案直接上 Toast；Bite 只登记紧急标记
	// 给紧随其后的 Prompt（同一调用栈内先后广播）；Caught 拼
	// 物品名×数量上 Toast 并抑制紧随其后的 Prompt。
	UFUNCTION() void HandleFishingPrompt(ALDFishingSpot* Spot, FText Prompt);
	UFUNCTION() void HandleFishingBite(ALDFishingSpot* Spot, AActor* Fisher);
	UFUNCTION() void HandleFishingCaught(ALDFishingSpot* Spot, AActor* Fisher,
		FLDFishingCatchResult Result);
	UFUNCTION() void HandleInventoryChanged();
	UFUNCTION() void HandleInventoryHotbarChanged(int32 SelectedIndex);
	// 食物新鲜度档位跨越（仅背包 Container==nullptr 时刷快捷栏
	// 腐败小字；储物箱档位变化与快捷栏无关不刷）。事件驱动，
	// 无 Tick 轮询；静默口径不弹 Toast。
	UFUNCTION() void HandleFreshnessBandChanged(AActor* Container,
		int32 SlotIndex, FName ItemId,
		ELDFoodFreshnessBand OldBand, ELDFoodFreshnessBand NewBand);
	// 感染事件：值变化普通刷新（条内脏比较兜底），阶段跨越
	// 强制刷新换色/换标签；均不弹 Toast（静默口径）。
	UFUNCTION() void HandleInfectionChanged(float InfectionValue, ELDInfectionStage Stage);
	UFUNCTION() void HandleInfectionStageChanged(ELDInfectionStage OldStage, ELDInfectionStage NewStage);
	// 辐射事件：值/阶段变化刷新辐射条；进区弹 Toast 提示
	// （10 秒节流防边界进出刷屏）；均不打断战斗操作。
	UFUNCTION() void HandleRadiationChanged(float RadiationValue, ELDRadiationStage Stage);
	UFUNCTION() void HandleRadiationStageChanged(ELDRadiationStage OldStage, ELDRadiationStage NewStage);
	UFUNCTION() void HandleRadiationZoneEntered(ALDRadiationZone* Zone, AActor* PlayerActor);
	// 摩托事件：骑乘变化同步驾驶钮显隐；车侧消息（没油/报废/
	// 低油量等）转 Toast。
	UFUNCTION() void HandleMotorcycleMountedChanged(ALDMotorcycle* Motorcycle, AActor* Rider, bool bMounted);
	UFUNCTION() void HandleMotorcycleMessage(FText Message);
	// 油量/耐久事件（加油/熄火/低油跨阈/受击/维修）：骑乘
	// 中即刷小条；步行维修后刷维修钮显隐（修满即藏钮）。
	UFUNCTION() void HandleMotorcycleFuelChanged(ALDMotorcycle* Motorcycle, float Fuel);
	UFUNCTION() void HandleMotorcycleHealthChanged(ALDMotorcycle* Motorcycle, float Health);
	// 餐食增益事件：开始/刷新弹 Toast「餐食名·增益名 时长」
	// Normal 风格；到期轻提示「增益名 增益结束」（理由见
	// cpp）；集合变化刷新增益小条显隐/文案。
	UFUNCTION() void HandleMealBuffStarted(ELDMealBuffKind Kind, float DurationSeconds);
	UFUNCTION() void HandleMealBuffExpired(ELDMealBuffKind Kind);
	UFUNCTION() void HandleMealBuffsChanged();
	// 伤势事件：状态变化 Toast Normal（开始出血/血止住/
	// 骨折/已固定/痊愈），读档导入与重生清状态的好转提示
	// 抑制（组件 IsRestoringState）；小字随事件刷新。
	UFUNCTION() void HandleBleedingChanged(ELDBleedingLevel OldLevel, ELDBleedingLevel NewLevel);
	UFUNCTION() void HandleFractureChanged(ELDFractureState OldState, ELDFractureState NewState);
	UFUNCTION() void HandleFractureRecoveryProgress(float Recovery01);
	// 雨天湿身事件：组件节流后的短句（微湿/浑身湿透/干了）
	// 转既有单槽 Toast Normal 风格，不弹窗。
	UFUNCTION() void HandleWetnessMessage(FText Message);
	// 光源暴露事件：组件节流后的短句转既有单槽 Toast Normal，不弹窗。
	UFUNCTION() void HandleLightAttractionMessage(FText Message);
	// 酸雨事件：组件短句转既有单槽 Toast Normal，不弹窗。
	UFUNCTION() void HandleAcidRainMessage(FText Message);
	// 寒潮事件：组件短句转既有单槽 Toast Normal，不弹窗。
	UFUNCTION() void HandleColdSnapMessage(FText Message);
	// 四季事件：换季/预告短句转既有单槽 Toast Normal，不
	// 弹窗；换季电台日志行转电台面板 AppendLogEntry（面板
	// 懒创建先存行、打开即显示，仿 HandleDistressRadioLog）。
	UFUNCTION() void HandleSeasonMessage(FText Message);
	UFUNCTION() void HandleSeasonRadioLog(FText LogLine);
	// 涂层事件：变化/到期只刷小字（涂覆成功 Toast 已由
	// 背包/快捷栏使用入口报，不在此重复弹）。
	UFUNCTION() void HandleCoatingChanged(int32 WeaponSlot,
		ELDAmmoCoatingKind Kind, int32 RemainingCharges);
	UFUNCTION() void HandleCoatingExpired(int32 WeaponSlot,
		ELDAmmoCoatingKind Kind);
	// 预报事件：头条更新刷小字；边界播报转 Toast Normal；
	// 全文入电台日志（黎明过滤见 BindWeatherForecastComponent）。
	UFUNCTION() void HandleForecastUpdated(FText HeadlineText, FText FullText);
	UFUNCTION() void HandleForecastMessage(FText Message);
	UFUNCTION() void HandleForecastRadioLog(FText LogLine);
	// 地图探索里程碑（25/50/75/100%）：消息转 Toast Normal
	//（不弹窗），日志行转电台面板 AppendLogEntry（面板懒
	// 创建先存行、打开即显示，仿 HandleSeasonRadioLog）。
	UFUNCTION() void HandleMapExplorationMessage(FText Message);
	UFUNCTION() void HandleMapExplorationRadioLog(FText LogLine);
	// 无线电求救事件：消息转既有单槽 Toast Normal（不弹窗）；
	// 无线电日志行转电台面板 AppendLogEntry（面板懒创建
	// 先存行、打开即显示，见 HandleDistressRadioLog）。
	UFUNCTION() void HandleDistressMessage(ALDDistressSignal* Event, FText Message);
	UFUNCTION() void HandleDistressRadioLog(ALDDistressSignal* Event, FText LogLine);
	// 夜袭战报就绪：多行文本上战报面板约 7 秒非模态显示。
	// 只显示、绝不发奖（奖励 Toast 走既有
	// HandleNightRaidSurvivedReward/血月委托并列显示）。
	UFUNCTION() void HandleNightRaidReport(const FLDNightRaidReport& Report);
	// 夜袭存活奖励（黎明结算）：Toast 报实际发放清单与
	// 繁荣度倍率（倍率>1 才带 ×N，L1 不报倍率防误导）。
	UFUNCTION() void HandleNightRaidSurvivedReward(int32 DayCount,
		float Multiplier, const TArray<FLDItemAmount>& Rewards);
	// 每日委托刷新（黎明）：Toast「今日委托已刷新」Normal 不弹窗，
	// 与夜袭奖励共用任务组件绑定口（BindQuestRewardComponent）
	UFUNCTION() void HandleDailyCommissionsRefreshed(int32 DayCount);
	// 繁荣度等级变化（升/掉级）：刷新角标等级文案；升级
	// Toast/奖励由集成层订阅 OnProsperityLevelUp 负责，
	// HUD 角标不弹窗（静默口径）。
	UFUNCTION() void HandleProsperityLevelChanged(int32 OldLevel, int32 NewLevel);
	// 绊索警报：拼位置名上 Toast 紧急样式（见类注释）。
	UFUNCTION() void HandleTripwireTriggered(ALDTripwireAlarm* Alarm, AActor* TriggerActor);
	// 瞭望塔警报：拼位置名+威胁数上 Toast 紧急样式（边沿/
	// 节流已在塔内，见 RefreshWatchtowerBindings 注释）。
	UFUNCTION() void HandleWatchtowerAlertRaised(ALDWatchtower* Tower,
		AActor* NearestThreat, int32 ThreatCount, FVector ThreatLocation);
	// 瞭望塔驻守生效翻转 -> Toast Normal（「{名}已到塔驻守，
	// 警戒半径恢复」/「瞭望塔无人驻守，警戒半径减半」；必须
	// 驻守模式文案另说未警戒）。与警报委托同批绑定/解绑；
	// 面板正开着这座塔时顺带刷新状态行。
	UFUNCTION() void HandleWatchtowerGarrisonChanged(ALDWatchtower* Tower,
		ALDCampNpcCharacter* Npc, bool bGarrisoned);
	// 驻守面板 NPC 行点选（下标回查 WatchtowerGarrisonRowNpcs，
	// 口径同快速旅行行）：指派该 NPC 守当前塔。
	UFUNCTION() void HandleWatchtowerGarrisonRowClicked();
	// 驻守面板底栏三钮：警戒启用/停用、撤下驻守、关闭。
	UFUNCTION() void HandleWatchtowerToggleEnabledClicked();
	UFUNCTION() void HandleWatchtowerUnassignClicked();
	UFUNCTION() void HandleWatchtowerGarrisonCloseClicked();
	// 捕兽陷阱触发：三结果文案上 Toast Normal（不弹窗）。
	UFUNCTION() void HandleSnareTrapTriggered(ALDSnareTrap* Trap,
		AActor* TriggerActor, ELDSnareTriggerResult Result);
	// 遗物包静态事件 Toast（Normal 不弹窗）：生成/合并/过期。
	// 原生多播委托回调不走 UFUNCTION 反射，普通成员函数即可。
	void HandleDeathCacheSpawned(ALDDeathCache* Cache);
	void HandleDeathCacheMerged(ALDDeathCache* Cache, int32 MergedKinds);
	void HandleDeathCacheExpired(ALDDeathCache* Cache,
		const TArray<FLDItemStack>& LostContents);
	void BindDeathCacheEvents();
	void UnbindDeathCacheEvents();
	bool bDeathCacheEventsBound = false;
	// 攀爬体力耗尽（脱离前广播）：只上 Toast，不调
	// StopClimbing（脱离由攀爬物/主角自身完成，回调内
	// 重入脱离会与广播后流程打架）。
	UFUNCTION() void HandleClimbStaminaExhausted(ALDClimbable* Climbable, AActor* Climber);

	TWeakObjectPtr<ALDPlayerCharacter> Player;
	// 已绑死亡委托的生存组件（换绑/销毁时解绑，防旧 Pawn 死亡误开界面）
	TWeakObjectPtr<ULDSurvivalComponent> BoundDeathSurvival;
	// 已绑快捷栏委托的背包组件（换绑/销毁时解绑，防旧 Pawn 事件误刷）
	TWeakObjectPtr<ULDInventoryComponent> BoundInventory;
	// 已绑新鲜度档位委托的腐败组件（随背包同绑同解，快捷栏标色用）
	TWeakObjectPtr<ULDFoodSpoilageComponent> BoundFoodSpoilage;
	// 已绑感染委托的感染组件（换绑/销毁时解绑，防旧 Pawn 事件误刷）
	TWeakObjectPtr<ULDInfectionComponent> BoundInfection;
	// 已绑解锁委托的成就组件（换绑/销毁时解绑，防旧 Pawn 事件误弹）
	TWeakObjectPtr<ULDAchievementComponent> BoundAchievement;
	// 已绑解锁委托的图鉴组件（换绑/销毁时解绑，防旧 Pawn 事件误弹）
	TWeakObjectPtr<ULDCodexComponent> BoundCodex;
	// 图鉴播报挂起持有状态（SyncCodexAnnouncementSuspension
	// 维护）：bCodexSuspensionHeld 为 true 时 HUD 已对
	// CodexSuspensionComponent 调过恰好一次 Begin、尚未
	// End；换绑/销毁时据此对旧组件配对 End。组件先销毁
	// 时弱指针失效，Sync 清标记不向已销毁对象调 End。
	bool bCodexSuspensionHeld = false;
	TWeakObjectPtr<ULDCodexComponent> CodexSuspensionComponent;
	// 收纳盒展开状态（HandleDrawerToggled 事件维护，
	// NativeConstruct 按 Drawer->IsOpen() 重对齐，防 HUD
	// 重入树时旧状态残留）；图鉴播报挂起判定用。
	bool bDrawerExpanded = false;
	// 已绑蹲伏委托的潜行组件（换绑/销毁时解绑，防旧 Pawn 误刷）
	TWeakObjectPtr<ULDStealthComponent> BoundStealth;
	// 蹲伏钮面脏缓存（-1=未刷过，0=站立，1=蹲伏中）
	int32 CachedCrouchButtonState = -1;
	// 已绑攀爬委托的主角（换绑/销毁时解绑，防旧 Pawn 误刷）
	TWeakObjectPtr<ALDPlayerCharacter> BoundClimbPlayer;
	// 攀爬钮面脏缓存（-1=未刷过，0=无可攀爬，1=可攀爬，2=攀爬中）
	int32 CachedClimbButtonState = -1;
	// 已绑切枪委托的战斗组件（换绑/销毁时解绑，防旧 Pawn 误刷）
	TWeakObjectPtr<ULDCombatComponent> BoundCombat;
	// 切枪钮面脏缓存（槽位/已装备把数 -1=未刷过；武器名
	// 字符串比较，三者没变不重复 SetText/置灰）
	int32 CachedSwitchWeaponSlot = -1;
	int32 CachedSwitchWeaponCount = -1;
	FString CachedSwitchWeaponName;
	// 已绑耐久委托的当前武器（换绑/销毁时解绑，防旧武器
	// 事件误刷）+ 耐久条脏缓存（状态档 -1=未刷过，
	// 0=隐藏/1=正常/2=低耐久/3=钝刃/4=损坏；百分比/武器名
	// 同比，没变不重复 SetValue/SetText/换色）。
	TWeakObjectPtr<ALDWeaponBase> BoundDurabilityWeapon;
	int32 CachedWeaponDurabilityState = -1;
	int32 CachedWeaponDurabilityPercent = -1;
	FString CachedWeaponDurabilityName;
	// 已绑修理成功委托的改装组件（换绑/销毁时解绑，防旧
	// Pawn 事件误弹 Toast）
	TWeakObjectPtr<ULDWeaponModComponent> BoundWeaponMods;
	// 已绑三条委托的发电机（全部，去重+销毁解绑；弱引用，
	// 先销毁则条目失效，Refresh 时清理、解绑时跳过）+
	// 当前显示台（营地预置台优先、无预置首台发现并保持
	// 稳定，见类注释发电机段）。
	TArray<TWeakObjectPtr<ALDGenerator>> BoundGenerators;
	TWeakObjectPtr<ALDGenerator> DisplayedGenerator;
	// 发电机条脏缓存（状态没变零重绘；-1=未刷过/已隐藏，
	// 显示台指针单独比，换台必刷）。
	bool bGeneratorBarsShown = false;
	bool bCachedGeneratorRunning = false;
	bool bCachedGeneratorLowFuel = false;
	bool bCachedGeneratorEmpty = false;
	bool bCachedGeneratorOverload = false;
	bool bCachedGeneratorSolarOnly = false; // 停机只靠外部供电（太阳能 v37/蓄电池放电 v38，负载标签/标色）
	int32 CachedGeneratorSupplySource = -1; // 停机供电构成（0 无/1 太阳能/2 蓄电池/3 两者，v38 标签区分）
	int32 CachedGeneratorFuelDisplay = -1;
	int32 CachedGeneratorFuelMaxDisplay = -1;
	int32 CachedGeneratorLoadDisplay = -1;
	int32 CachedGeneratorCapacityDisplay = -1;
	int32 CachedGeneratorRequestedDisplay = -1;
	// 已绑风场组件（换绑/销毁时解绑停表，防旧 Pawn 文案
	// 残留）+ 小字显隐/文案脏缓存（文案没变不重复 SetText）
	// + 5 秒刷新定时器（绑了组件才跑，解绑/销毁即清；
	// 首拍 2.5 秒对齐组件首扫台数，之后 5 秒跟随风场节拍）。
	TWeakObjectPtr<ULDWindFieldComponent> BoundWindField;
	bool bWindFieldTextShown = false;
	FString CachedWindFieldText;
	FTimerHandle WindFieldRefreshTimer;
	// 已绑两条委托的稻草人（全部在册，去重+销毁解绑；弱
	// 引用，口径同 BoundGenerators）+ 状态小字显隐/文案/
	// 状态色档脏缓存（-1=未刷过/已隐藏）。
	TArray<TWeakObjectPtr<ALDScarecrow>> BoundScarecrows;
	bool bScarecrowTextShown = false;
	FString CachedScarecrowText;
	int32 CachedScarecrowColorState = -1;
	// 已绑三条委托的血月管理器（全图一个；换绑/销毁时解绑）
	TWeakObjectPtr<ALDBloodMoonManager> BoundBloodMoon;
	// 已绑消息/开面板委托的路牌（全部在册牌，去重+销毁解绑）
	TArray<TWeakObjectPtr<ALDFastTravelSign>> BoundFastTravelSigns;
	// 真战斗守卫记时（世界秒，负大值=从未发生）：出手绑战斗
	// 组件 OnAttackPerformed（BindCombatComponent 同绑同解），
	// 受击绑玩家受击组件 OnDamaged（BindToPlayer 换绑、销毁
	// 解绑）。换玩家时清零防旧 Pawn 战斗串到新 Pawn。
	double LastPlayerAttackTimeForTravelGuard = -1000.0;
	double LastPlayerDamagedTimeForTravelGuard = -1000.0;
	TWeakObjectPtr<ULDDamageReceiverComponent> BoundDamageReceiverForTravelGuard;
	// 守卫判定结果缓存（面板逐行预检同帧连调不重复扫全图）
	double LastTravelGuardCheckTime = -1000.0;
	bool bLastTravelGuardAllowed = true;
	FString LastTravelGuardBlockReason;
	// 感染条显隐/阶段标签脏缓存（-1=未刷过，强制刷一次）
	bool bInfectionBarShown = false;
	int32 CachedInfectionStage = -1;
	int32 CachedInfectionDisplayValue = -1;
	// 已绑值/阶段委托的辐射区（只绑一个，多区同步广播防重复
	// 刷新；该区流式卸载后补绑扫描改绑另一区）。
	TWeakObjectPtr<ALDRadiationZone> BoundRadiationValueZone;
	// 已绑进区提示委托的辐射区（全部区，去重+销毁解绑）。
	TArray<TWeakObjectPtr<ALDRadiationZone>> BoundRadiationZones;
	// 辐射条显隐/标签脏缓存（-1=未刷过，强制刷一次）
	bool bRadiationBarShown = false;
	int32 CachedRadiationStage = -1;
	int32 CachedRadiationDisplayValue = -1;
	// 进区 Toast 节流时刻（世界秒，-1=未弹过）
	double LastRadiationToastTime = -1.0;
	// 已绑骑乘/消息委托的摩托车（全部，去重+销毁解绑）。
	TArray<TWeakObjectPtr<ALDMotorcycle>> BoundMotorcycles;
	// 当前骑乘摩托（骑手为本 HUD 玩家时非空；驾驶钮显隐与
	// NativeTick 喂 SetDriveInput 的对象）。
	TWeakObjectPtr<ALDMotorcycle> MountedMotorcycle;
	// 步行近旁可维修摩托（维修钮点按对象；轮询对账维护，
	// 离开/修满/有人骑乘/死亡/流程层打开即清空藏钮）。
	TWeakObjectPtr<ALDMotorcycle> NearbyRepairableMotorcycle;
	// 油量/耐久标签与维修钮造价脏缓存（-1=未刷/已隐藏，
	// 显示整数没变不重复 SetText）。
	int32 CachedMotorcycleFuelDisplay = -1;
	int32 CachedMotorcycleHealthDisplay = -1;
	int32 CachedMotorcycleRepairCost = -1;
	// 投掷钮计数/冷却脏缓存（-1=未刷过，计数或冷却态没变
	// 不重复 SetText/置灰；冷却罩比例另走钮自身脏比较）。
	int32 CachedMolotovCount = -1;
	int32 CachedPipeBombCount = -1;
	bool bThrowableCooldownShown = false;
	// 照明弹钮计数/置灰脏缓存（口径同投掷钮；置灰态含
	// 无物/冷却/达上限三因，任一变化才重绘）。
	int32 CachedFlareCount = -1;
	bool bFlareDimmedShown = false;
	// 锈铃罐钮计数/置灰脏缓存（口径同照明弹钮）。
	int32 CachedNoiseDecoyCount = -1;
	bool bNoiseDecoyDimmedShown = false;
	// 已绑增益委托的餐食增益组件（换绑/销毁时解绑，防旧 Pawn 事件误刷/误弹）
	TWeakObjectPtr<ULDMealBuffComponent> BoundMealBuff;
	// 已绑伤势委托的伤势组件 + 小字显隐/文案脏缓存
	TWeakObjectPtr<ULDWoundComponent> BoundWound;
	bool bWoundBarShown = false;
	FString CachedWoundText;
	// 已绑消息委托的湿身组件 + 小字显隐/文案脏缓存
	TWeakObjectPtr<ULDWetnessComponent> BoundWetness;
	// 已绑消息委托的光源吸引组件（无小字缓存，见 BindLightAttractionComponent）
	TWeakObjectPtr<ULDLightAttractionComponent> BoundLightAttraction;
	bool bWetnessHintShown = false;
	FString CachedWetnessHintText;
	// 已绑消息委托的酸雨组件 + 小字显隐/文案脏缓存
	TWeakObjectPtr<ULDAcidRainComponent> BoundAcidRain;
	bool bAcidRainHintShown = false;
	FString CachedAcidRainHintText;
	// 已绑消息委托的寒潮组件 + 小字显隐/文案脏缓存
	TWeakObjectPtr<ULDColdSnapComponent> BoundColdSnap;
	bool bColdSnapHintShown = false;
	FString CachedColdSnapHintText;
	// 已绑消息/电台日志委托的四季组件（小字拼天数行，
	// 无独立显隐/文案缓存，见 BindSeasonComponent）
	TWeakObjectPtr<ULDSeasonComponent> BoundSeason;
	// 已绑涂层委托的涂层组件 + 小字显隐/文案脏缓存
	TWeakObjectPtr<ULDAmmoCoatingComponent> BoundAmmoCoating;
	bool bCoatingHintShown = false;
	FString CachedCoatingHintText;
	// 已绑预报委托的预报组件 + 头条显隐/文案脏缓存
	TWeakObjectPtr<ULDWeatherForecastComponent> BoundWeatherForecast;
	bool bForecastHintShown = false;
	FString CachedForecastHintText;
	// 已绑里程碑消息/日志委托的地图探索组件（小地图标记
	// 过滤同绑此组件，见 BindMapExplorationComponent）
	TWeakObjectPtr<ULDMapExplorationComponent> BoundMapExploration;
	// 已绑消息/日志委托的求救 Actor（全图一个；换绑/销毁时解绑）
	TWeakObjectPtr<ALDDistressSignal> BoundDistress;
	// 已绑战报委托的夜袭管理器（全图一个；换绑/销毁时解绑）
	// + 已补显过的战报所属天数（-1=未补显；晚绑定读
	// bHasLastReport 补显上一夜时防每次重绑/补绑定扫描
	// 重弹同一夜，实时广播不走此守卫）。
	TWeakObjectPtr<ALDNightRaidManager> BoundNightRaid;
	int32 LastShownNightRaidReportDay = -1;
	// 战报面板自动收起定时器（仅显示期间运行，销毁即清）
	FTimerHandle NightRaidReportHideTimer;
	// 已绑夜袭奖励委托的任务组件（换绑/销毁时解绑）
	TWeakObjectPtr<ULDQuestComponent> BoundQuestReward;
	// 餐食增益条显隐/文案脏缓存（文案没变不重复 SetText）
	bool bMealBuffBarShown = false;
	FString CachedMealBuffText;
	// 增益剩余时间刷新定时器（仅增益生效期间 1Hz 运行，
	// 无增益/销毁即清，见 RefreshMealBuffBarInternal）
	FTimerHandle MealBuffRefreshTimer;
	// 已绑等级委托的繁荣度组件（换绑/销毁时解绑，防旧 Pawn 事件误刷）
	TWeakObjectPtr<ULDCampProsperityComponent> BoundProsperity;
	// 繁荣度角标显隐/等级脏缓存（-1=未刷/已隐藏，等级没变
	// 不重复 SetText）
	bool bProsperityBadgeShown = false;
	int32 CachedProsperityBadgeLevel = -1;
	// 角标低频兜底定时器（绑了繁荣度组件才跑，解绑/销毁
	// 即清；首拍 2.5 秒对齐组件首次静默复算，之后 10 秒）
	FTimerHandle ProsperityBadgeRefreshTimer;
	// 已绑警报委托的绊索（去重 + 销毁时解绑；弱引用，绊索先
	// 销毁则条目失效，Refresh 时清理、解绑时跳过）。
	TArray<TWeakObjectPtr<ALDTripwireAlarm>> BoundTripwireAlarms;
	TArray<TWeakObjectPtr<ALDWatchtower>> BoundWatchtowers;
	// 驻守面板当前塔（弱引用；关面板清，塔销毁后面板刷新
	// 自动收起）+ NPC 行按钮与行 NPC 弱引用（下标一一对应，
	// 刷新时重建；行 NPC 死亡/销毁后点选按失效处理并刷新）
	TWeakObjectPtr<ALDWatchtower> WatchtowerGarrisonTower;
	UPROPERTY() TArray<TObjectPtr<UButton>> WatchtowerGarrisonRowButtons;
	TArray<TWeakObjectPtr<ALDCampNpcCharacter>> WatchtowerGarrisonRowNpcs;
	TArray<TWeakObjectPtr<ALDSnareTrap>> BoundSnareTraps;
	// 已绑体力耗尽委托的攀爬物（去重 + 销毁时解绑；弱引用，
	// 口径同 BoundTripwireAlarms）。
	TArray<TWeakObjectPtr<ALDClimbable>> BoundClimbables;
	// Boss 血条接战状态（距离滞回：<=60m 显示、>80m 隐藏，
	// 中间带保持现状防边界闪烁；扫描时更新）。
	bool bBossBarEngaged = false;
	// 流式补绑定时器（绊索+钓点共用一表，见类注释）：当前
	// 扫描间隔（0=未启动）与连续无新增扫描次数（降频判定）。
	FTimerHandle StreamingRebindTimer;
	float StreamingRebindIntervalSeconds = 0.f;
	int32 StreamingRebindIdleScans = 0;
	TWeakObjectPtr<ALDDayNightCycle> DayNight;
	// 已绑钓鱼委托的钓点（去重 + 销毁时解绑；弱引用，钓点先
	// 销毁则条目失效、解绑时跳过）。
	TArray<TWeakObjectPtr<ALDFishingSpot>> BoundFishingSpots;
	// 咬钩紧急标记：OnFishingBite 与其 Prompt 在同一调用栈内
	// 先后广播，Prompt 到达时同钓点且时间差极小才按紧急样式
	// 显示并消费标记（过期标记不误伤后续普通提示）。
	TWeakObjectPtr<ALDFishingSpot> PendingUrgentSpot;
	double PendingUrgentTime = -1.0;
	// 渔获抑制标记：OnFishingCaught 已拼物品名上 Toast，紧随
	// 其后的同钓点 Prompt（只有档位+数量）抑制一次，防覆盖。
	TWeakObjectPtr<ALDFishingSpot> SuppressPromptSpot;
	double SuppressPromptTime = -1.0;

	FVector2D JoystickVector = FVector2D::ZeroVector; // X右 Y前
	bool bJoystickActive = false;
	bool bAiming = false;
	bool bSettingsOpen = false;
	bool bCraftBuildOpen = false;
	bool bBackpackOpen = false;
	bool bQuestLogOpen = false;
	bool bWorldMapOpen = false;
	bool bRadioLogOpen = false;
	bool bAchievementListOpen = false;
	bool bCampProsperityOpen = false;
	bool bCodexOpen = false;
	bool bSkillOpen = false;
	bool bWeatherForecastOpen = false;
	bool bFastTravelOpen = false;
	bool bStorageChestOpen = false;
	bool bDogSaddlebagOpen = false;
	bool bTradeOpen = false;
	bool bWatchtowerGarrisonOpen = false;
	float PollAccumulator = 0.f;
	float CachedAspect = 0.f;
	int32 CachedDayMinute = -1;
	FTimerHandle AttackRepeatTimer;
	// 程序把背包选中格同步到快捷栏选中框期间为 true：SelectSlot
	// 广播的 OnSelectionChanged 是同步回声而非玩家点选，
	// HandleHotbarSelection 见此直接返回，防 SelectHotbar 回环。
	bool bSyncingHotbarSelection = false;
};

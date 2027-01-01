# UI 线：UMG 触屏 HUD（C++ 基类 + 布局规格）

> ⚠️ **未编译验证**：本机无 UE 环境（无显卡、编不了 UE），代码按 UE 5.5 API 写。
> 第一次在装有 UE5 的电脑上打开时需编译并修可能的报错；真机触摸手感、
> 多点触控组合、安全区真值均待 REDMI K90 Max 实测，不宣称已可用。
> 公众 v58 / 网页开发版不动，本目录只服务 UE5 安卓工程。

美术方向（用户 2026-12-31「要有末世感」，见 `Docs/ArtDirection.md`）：
灰黄/锈橙低饱和、脏污纸质/金属质感边框、避免鲜艳网游色；
可读性与不挡屏优先。配色基准在 `LDUICommon.h` 的 `LDUIColors`
（炭黑褐半透明面板、锈边、纸黄字、锈橙点缀；生存条干血红/旧粮黄/
灰青水/苔藓绿/冷灰蓝体温/暗紫灰感染，全部压饱和）。`LDHUD.cpp` Canvas 占位条的亮蓝/亮绿
已被此配色取代。正式脏污贴图在 WBP 里换 Brush，C++ 兜底色与之同调。

## 文件清单

| 文件 | 内容 |
|---|---|
| `LDUICommon.h` | 战斗动作/收纳盒条目/生存项枚举、快捷栏数据、末世配色 |
| `LDUILayout.h` | 布局规格常量：标准档/紧凑档、安全区、Z 序、宽高比切换 |
| `LDTouchHUDWidget.h/.cpp` | HUD 主控件：组装子控件、锚点布局、脏轮询、战斗接线；感染条事件接线（绑主角感染组件、为 0 隐藏、阶段变色）、钓鱼/绊索警报 Toast 接线（扫描绑定 + `RefreshFishingSpotBindings`/`RefreshTripwireAlarmBindings` 补绑） |
| `LDSurvivalBarWidget.h/.cpp` | 单条生存条（生命/饱食/水分/体力/体温/感染），脏刷新（变化才重绘）、低值锈橙警示；感染条走 `SetFillColorOverride` 阶段着色覆盖 |
| `LDToastWidget.h/.cpp` | Toast 轻提示条：上方中部单槽覆盖、定时器淡出、`HitTestInvisible` 不吃触摸；钓鱼反馈与绊索警报共用，HUD 懒创建 |
| `LDTouchButtonWidget.h/.cpp` | 战斗按钮：按下/松开/长按、冷却脏刷新、多点触控 |
| `LDHotbarWidget.h/.cpp` | 物品快捷栏（8 格）：点选、切格、拖拽换位转发、逐格脏刷 |
| `LDHotbarSlotWidget.h/.cpp` | 单格：图标/数量/选中框、DragDrop + 长按拖拽接口 |
| `LDSideDrawerWidget.h/.cpp` | 侧边收纳盒：只放非战斗功能，收起只剩侧边标签 |
| `LDBackpackWidget.h/.cpp` | 背包面板：格子网格显示全部物品（分类色块上方叠 `LDItems::ResolveIcon` 物品图标、未导入回退色块，+中文名+数量）、点选详情（分类/品质/描述/负重/效果）、按格使用 `UseItemInSlot`/装备到快捷栏（目标格点选+`BindHotbar`/`SelectHotbar`）/丢弃（`DiscardFromSlot`，主角监听 `OnItemDiscarded` 生成地面掉落）/拆分任意数量（选择器 -/+ 步进+滑杆、默认一半、确认/取消，调 `SplitStack(格,数量)`）、负重行，事件驱动无 Tick、不暂停游戏；收纳盒「背包」条目已在 HUD 内开关（懒创建 1400×880 居中、十一面板互斥） |
| `LDQuestLogWidget.h/.cpp` | 任务面板：主线/NPC 委托/营地/每日委托分组（标题/状态/目标计数/上交成本/奖励摘要，非 NPC 链委托行带接取/交付按钮，Locked 主线只露下一章剪影、Locked 委托不显示）、顶部曙光一日阶段进度；数据来自玩家 `ULDQuestComponent`，绑任务/曙光一日委托事件刷新，无 Tick；收纳盒「任务」条目已在 HUD 内开关（懒创建 1400×880 居中、十一面板互斥） |
| `LDWorldMapWidget.h/.cpp` | 大地图面板：内嵌 `ULDMinimapWidget` 放大显示（复用篝火/七区据点/玩家箭头真实标记）+ 右侧八区名单与清剿状态（实读 `ALDZoneStronghold`，查不到显示「未探明」）+ 图例；打开全量刷新、打开期间 1Hz 定时器更新玩家位姿、关闭停表，无 Tick；收纳盒「地图」条目已在 HUD 内开关（同上规格） |
| `LDRadioLogWidget.h/.cpp` | 营地电台面板：收纳盒「聊天」条目打开；单机无联机聊天后端，如实为电台日志（底部注明「联机聊天未接入，此处为营地电台日志」，无输入框/发送钮），日志行按真实状态生成（当前章节/曙光天数与阶段/已清剿区域数/5 名 NPC 委托链当前环/夜袭存活），打开时刷新、无 Tick；已在 HUD 内开关（同上规格） |
| `LDAchievementListWidget.h/.cpp` | 成就列表面板：收纳盒「成就」条目开关（懒创建 1400×880 居中、十一面板互斥），打开全量刷新 |
| `LDCampProsperityWidget.h/.cpp` | 营地繁荣度面板：等级/评分构成/当前增益，收纳盒「营地」条目开关（懒创建 1400×880 居中、十一面板互斥、打开 RefreshAll 复算），事件驱动无 Tick |
| `LDSkillWidget.h/.cpp` | 技能熟练度面板：五项技能（采集/战斗/建造/钓鱼/烹饪）各一行等级+经验进度条+当前增益实数（文案直用组件 `GetBenefitSummaryText`），收纳盒「技能」条目开关（懒创建 1400×880 居中、十一面板互斥、打开 RefreshAll），绑 `OnSkillXPChanged`/`OnSkillLevelUp` 事件刷新、收起零重建，无 Tick |
| `LDWeatherForecastWidget.h/.cpp` | 天气预报全文面板：五事件（酸雨/寒潮/血月/尸潮/求救）各一行今日状态+明日风险区间（只露区间不露概率原值）+气象站精度提示，数据来自玩家 `ULDWeatherForecastComponent` 只读接口，收纳盒「预报」条目开关（懒创建 1400×880 居中、十一面板互斥、打开静默重算后 RefreshAll），绑 `OnForecastUpdated` 事件刷新、收起零重建，无 Tick |
| `LDWeaponModWidget.h/.cpp` | 武器改装面板：背包标题行「改装」钮内嵌打开（不经 HUD），关背包经 `NotifyClosed` 一并收起 |
| `LDCraftBuildWidget.h/.cpp` | 制作/建造面板：双页签配方/构件列表（材料拥有/需要、CanCraft 原因行内显示）、制作队列行、建造放置模式（底部放置条+CanPlace 状态，失败 PlayUIError）；无 ghost 预览（组件无此 API） |
| `LDSettingsWidget.h/.cpp` | 设置面板：画质三档按钮（流畅/均衡默认/极致），点选调 `ApplyTierAndPersist` 持久化，当前档锈橙高亮；文字如实分清默认档与极致档数值 |
| `LDMinimapWidget.h/.cpp` | 小地图占位：锈边圆框/玩家箭头/罗盘，世界→UV 映射 |
| `LDQuestTrackerWidget.h/.cpp` | 任务追踪 HUD：小地图正下方按主线>委托>每日显示当前任务名+未完成目标进度 x/y，无进行中任务时曙光一日作每日层显示（阶段目标+进度+阶段 n/4）；完成/曙光一日结算短暂提示 3 秒后切下一个；事件驱动无 Tick，无任务且曙光一日未开启/已结算时隐藏 |
| `LDTutorialHintWidget.h/.cpp` | 新手引导提示条：上方中部小条分步提示（移动→视角→采集→物品栏→攻击→回篝火），事件+2Hz 检查推进，条内「跳过」钮，完成/跳过持久化 GameUserSettings.ini，新游戏无存档重跑、读档不重弹 |
| `LDEndingChoiceWidget.h/.cpp` | 终局抉择面板（摧毁/封印/撤离三选一写 `mother_choice`，不剧透判定门槛）+ 结局结算页（标题+收束文案+「继续」）；`ShowEndingResult` 先播字幕过场、播完切结算页，过场起不来直接结算兜底 |
| `LDEndingCutsceneWidget.h/.cpp` | 结局过场字幕序列（轻量版）：全屏黑幕逐行字幕淡入，按结局 A/B/C 及 B 封印/带伤/撤离变体选文案（Story.md §3.3 定稿，未写演出的变体只用标注的克制过渡句）；右下触屏「跳过」+任意键跳过；无 Tick、仅播放期 20Hz 定时器、播完自移除只广播 `OnCutsceneFinished` 接结算页；暂停/死亡界面中不起播。完整 3D 过场未做 |
| `LDVirtualJoystickWidget.h/.cpp` | 左摇杆浮动原点、死区、多点触控锁定 |
| `LDLookAreaWidget.h/.cpp` | 右半屏透明视角滑动区，Z 序最低不抢按钮 |
| `README.md` | 本文件：布局规格表 + 集成点 |

## 硬规格落实方式

- **战斗按钮常驻**：攻击/瞄准/跳跃/疾跑（+次级采集/手电）锚右下，
  HUD 代码无任何隐藏战斗钮的入口（只有整 HUD 显隐）；收纳盒条目是
  `ELDDrawerEntry` 枚举，里面根本没有战斗项，API 层面塞不进去。
- **物品栏中间正下方**：锚 `(0.5,1)`、align `(0.5,1)`，8 格横排居中。
- **收纳盒只放非战斗**：地图/聊天/制作/建造/任务/背包/设置；放左中（左上生存条与
  左下摇杆之间），右拇指全程管战斗+视角、左拇指开菜单互不打架；
  收起时面板 `Collapsed`、只剩 84 宽标签，根控件 `SelfHitTestInvisible`
  空白处触摸穿透到摇杆；展开不遮右下战斗区与右半屏视角区，盒内真 Button 可点。
- **生存条脏刷新**：HUD 10Hz 轮询读 `ULDSurvivalComponent` 五值
  （生命/饱食/水分/体力/体温），
  `SetValue` 内部比较（比例变化 <0.1% 且整数不变直接返回），
  不每帧 `SetPercent`/改文本/`Invalidate`；低值 ≤25% 只在跨界时换色，
  不闪烁不弹窗（静默口径）。小地图/天数同理脏刷。
  `NativeTick` 只做摇杆激活期逐帧转发 `TouchMove`（`AddMovementInput`
  必须逐帧喂）+ 轮询计时，摇杆不动时近零成本。
- **感染条事件驱动**：生存簇最底一条（体温条正下方，簇底 y≈198，
  收纳盒上缘 218 仍留间隙；不挤右下战斗按钮与底中物品栏，槽位
  固定显隐不跳动）。`BindToPlayer` 绑主角 `ULDInfectionComponent`
  的 `OnInfectionChanged`/`OnStageChanged` 刷新，不进 10Hz 轮询、
  无常驻 Tick；绑定即刷一次，换绑/销毁解绑。感染 ≤0.3 整条+
  阶段标签 `Collapsed` 保清爽（0.3 下限盖住组件衰减广播节流
  尾段，防卡空条）；>0.3 显示，填充按阶段着色（无症状暗紫灰
  弱化/轻度病黄/中度锈橙/重度干血红，经生存条
  `SetFillColorOverride`，低值判色不误染），标签叠条上显示
  「感染 · 阶段名 数值」（阶段名走 `GetStageDisplayName()`，
  中/重度标签转锈橙字）。静默口径：阶段跨越只变色，不弹
  Toast、不播音。主角未挂感染组件时整条保持隐藏。
- **Toast 轻提示（钓鱼 + 绊索警报）**：`ULDToastWidget` 上方中部
  单槽覆盖、自动淡出、`HitTestInvisible` 不吃触摸，HUD 懒创建；
  流程层（主菜单/暂停/死亡）打开时挂起隐藏。钓鱼：钓点
  `OnFishingPrompt` 文案 + `OnFishingBite` 紧急样式 +
  `OnFishingCaught` 拼物品名×数量。绊索警报：`ALDTripwireAlarm`
  的 `OnTripwireTriggered` 上紧急样式 4 秒，文案带 `LocationLabel`
  位置名（留空用通用文案，不假定触发者是感染者），警报声由
  绊索自身 `AlarmSound` 负责。两者绑定扫描同口径：
  `NativeConstruct` 与 `BindToPlayer` 各扫一次关卡内已存在的
  钓点/绊索（去重），流式后生成/建造动态 Spawn 的靠集成方调
  `RefreshFishingSpotBindings()` / `RefreshTripwireAlarmBindings()`
  补绑，不做常驻轮询扫描。单槽后到覆盖先到。
- **左摇杆 + 右半屏视角**：摇杆浮动原点、死区 0.12、按 PointerIndex 锁指；
  视角区锚右半屏、透明、Z 序最低，落按钮上的手指归按钮，
  按住瞄准 + 另一指滑视角、疾跑 + 摇杆推满可同时进行。
- **安全区 + 横屏全屏**：所有贴边元素带安全区内缩（默认左右 56、上下 28
  设计单位，横屏左右翻转对称取大，覆盖挖孔侧）；安卓横屏全屏沉浸式
  已在 `Config/DefaultEngine.ini` 配好。拿到 WindowInsets 真值后
  `ApplySafeAreaInsets()` 覆盖（集成点 7）。
- **清爽不挡屏**：面板半透明低饱和，生存条/小地图/天数/准星
  `HitTestInvisible` 纯展示，中心画面全让出。
- **任务追踪常驻可见**：`ULDQuestTrackerWidget` 在小地图正下方
  按主线>委托>每日显示当前任务名 + 第一个未完成目标描述与进度
  x/y，默认均衡档打开即见；无进行中任务时「曙光一日」作每日层
  显示（只读 `GetDawnDay()` 快照：【每日】曙光一日（第 N 天）+
  当前阶段目标进度 x/y + 阶段 n/4，四阶段顺序只显示当前一个）。
  纯事件驱动（绑 `ULDQuestComponent` 的
  `OnQuestUpdated`/`OnQuestCompleted`/`OnDawnDayPhaseChanged`/
  `OnDawnDaySettled`，无 Tick、无轮询），任务完成与曙光一日
  结算都先提示 3 秒再切下一个，无进行中任务且曙光一日未开启/
  已结算时整控件 `Collapsed` 不占屏，`HitTestInvisible` 不挡
  视角/战斗。已知限制：曙光一日阶段内进度增量组件不广播，
  x/y 在下一次任务更新/阶段切换/显式刷新时更新，不逐次实时。
  读档 `ImportState` 不广播：绑定时刷一次，绑定后读档由游戏侧
  调 HUD `RefreshQuestTracker()`。
- **新手引导**：`ULDTutorialHintWidget` 上方中部小条（天数文本
  正下方，1080×84），根 `SelfHitTestInvisible` 仅条内「跳过」钮
  可点、不新增常驻按钮、不占收纳盒；不压战斗簇/物品栏/生存条/
  小地图/任务追踪。六步：左摇杆移动（累计 600cm）→右半屏滑
  视角（累计转角 60°）→交互采集入包（背包 `OnItemAdded` 事件）
  →点选物品栏另一格（HUD 转发+背包 `OnHotbarChanged`）→攻击钮
  挥击（战斗组件 `OnAttackPerformed`：持械转播武器开火、空手
  广播 Weapon=nullptr，键鼠/手柄/触屏均可推进；HUD 转发为兜底）
  →回营地篝火旁（距篝火 `WarmRadius` 内）。移动/视角/
  回篝火无事件，用 2Hz 定时器检查，仅引导未完成期间运行，
  无 Tick 常驻；每步最短停留 1.2 秒防闪步。主菜单/暂停/死亡
  流程层打开时 HUD 轮询挂起隐藏，恢复同一步继续。完成/跳过
  写 GameUserSettings.ini `[LastDawn] TutorialCompleted`（与画质
  档同机制）；有存档读档不重弹，新游戏删自动槽+0 号槽后无
  存档判定为新开局、清标记重跑。`RestartTutorial()` 已接设置
  面板「重看新手引导」按钮（与关闭钮同排，设置面板广播请求、
  HUD 转发并关面板，清标记从第一步重跑）。
- **设置面板（画质三档）**：收纳盒点「设置」在 HUD 内开关
  `ULDSettingsWidget`（懒创建复用，居中 1100×760，右缘不进右下战斗区，
  战斗按钮全程常驻；关闭后恢复）。三档按钮点选调
  `ULDQualitySettings::ApplyTierAndPersist`（应用 + 写 GameUserSettings，
  重启保留），当前档锈橙高亮 + 「当前档位」标注。面板文字如实分清：
  流畅动态约 1386×640~1600×720/阴影 1024；**均衡（默认）动态约
  1920×864~2218×1024、近景贴图 2K、阴影 2048、目标 60 帧不烫**；
  极致原生 2772×1280、主角/武器 4K、阴影 4096、Lumen 实验、接受掉帧
  发烫。热降级静默、锁帧提示默认关，面板只说明不给弹窗开关。无 Tick。
- **结局字幕过场（轻量版）**：判定后先全屏黑幕逐行字幕（每行淡入
  0.8 秒+停留 2.2 秒，约 9~15 秒），右下安全区内「跳过」触屏按钮
  +任意键可跳过，播完/跳过接原结算页；黑幕不透明挡下层 HUD 防
  误触战斗按钮。无常驻 Tick/轮询，仅播放期 20Hz 定时器步进淡入，
  播完自移除不常驻。暂停/死亡界面（`SetGamePaused(true)`）中不
  起播、直接结算兜底；播放中暂停/死亡字幕冻结，但跳过仍放行
  防黑幕盖住死亡界面软锁。文案只取 Story.md
  §3.3 定稿（变体过渡句已标注），完整 3D 过场（镜头/角色/回标题）
  未做。未编译/未真机验。

## 布局锚点与尺寸规格表

设计分辨率 **2772×1280**（REDMI K90 Max 横屏）。下表尺寸为 UMG 设计单位，
DPI 按「短边 1280 时倍率 1.0」配置后与物理像素 1:1（集成点 8）；
动态分辨率降渲染像素不影响 UMG 布局。坐标为标准档、安全区
L56/T28/R56/B28 时的实际落点（x/y 为左上角）。

| 元素 | 锚点 | Align | 尺寸 | 落点 (x,y) | Z |
|---|---|---|---|---|---|
| 右半屏视角区 | (0.5,0)–(1,1) 拉伸 | — | 1386×1280 | (1386,0) | 0 |
| 左摇杆触摸区 | (0,1) | (0,1) | 560×640 | (56,612) | 1 |
| 摇杆底盘/头 | 区内浮动 | — | Ø340 / Ø144 | 落指处 | — |
| 生命条 | (0,0) | (0,0) | 460×30 | (56,28) | 5 |
| 饱食/水分/体力/体温条 | (0,0) | (0,0) | 460×22 ×4，间距 6 | y=64/92/120/148 | 5 |
| 感染条+阶段标签 | (0,0) | (0,0) | 460×22，标签叠条上 | (56,176)，簇底 198；感染 ≤0.3 时 Collapsed | 5/6 |
| Toast 轻提示 | (0.5,0) | (0.5,0) | 960×76 | (906,180)，引导条正下方；懒创建 | 8 |
| 天数/时段 | (0.5,0) | (0.5,0) | 420×44 | (1176,28) | 5 |
| 新手引导小条 | (0.5,0) | (0.5,0) | 1080×84 | (846,84)，天数正下方；完成/跳过后 Collapsed | 7 |
| 小地图 | (1,0) | (1,0) | 300×300 | (2416,28) | 5 |
| 任务追踪 | (1,0) | (1,0) | 520×148（紧凑档 440×132） | (2196,344)，小地图正下方；无任务 Collapsed | 5 |
| 收纳盒（含标签） | (0,0.42) | (0,0.5) | 384×640，标签宽 84，条目高约97×6 | (56,218) | 30 |
| 制作/建造面板（打开时） | (0.5,0.5) | (0.5,0.5) | 1400×880 | (686,200)，右缘 2086 不进战斗区、下缘 1080 不压物品栏 | 40 |
| 设置面板（打开时） | (0.5,0.5) | (0.5,0.5) | 1100×760 | (836,260)，右缘 1936 不进战斗区 | 40 |
| 物品栏 8 格 | (0.5,1) | (0.5,1) | 格 116、间隙 8，总 984×116 | (894,1116) | 10 |
| 准星 | (0.5,0.5) | (0.5,0.5) | 48×48 | (1362,616) | 15 |
| 攻击 | (1,1) | (1,1) | 240×240 | (2452,988) | 20 |
| 跳跃 | (1,1) | (1,1) | 168×168 | (2256,1060) | 20 |
| 疾跑 | (1,1) | (1,1) | 168×168 | (2524,792) | 20 |
| 瞄准 | (1,1) | (1,1) | 168×168 | (2256,792) | 20 |
| 采集（次级） | (1,1) | (1,1) | 132×132 | (2096,1096) | 20 |
| 手电（次级） | (1,1) | (1,1) | 132×132 | (2096,936) | 20 |

间隙校验（标准档）：物品栏右缘 1878 ↔ 采集左缘 2096（218 空档）；
生存簇底（含感染条）198 ↔ 收纳盒顶 218（20 空档，感染条隐藏时
簇底视觉 170）；收纳盒右缘 440 ↔ 物品栏左缘 894；小地图底 328 ↔ 疾跑顶 792；
任务追踪底 492 ↔ 疾跑/瞄准顶 792（300 空档），左缘 2196 与天数
右缘 1596 不重叠；
战斗簇钮间隙 28。触摸目标：攻击 240、战斗钮 168、次级 132、
格子 116、收纳盒条目高 104（设计单位；按 2772px≈160mm 估算
168≈9.7mm、116≈6.7mm，真机手感定版时再调）。

### 不同宽高比

| 宽高比 | 档位 | 策略 |
|---|---|---|
| 20:9 (2.22)、19.5:9 (2.167，目标机)、21:9 (2.33) | 标准档 | 锚边元素贴边、物品栏居中，多出宽度全给中心画面与视角区，不拉伸控件 |
| 16:9 (1.78)、平板 4:3/3:2 | 紧凑档（aspect<1.90 自动切） | 格子 96/间隙 6（栏宽 810）、攻击 204、战斗钮 144、次级 116、小地图 240、生存条宽 380、摇杆区 480×560；锚点不变，防物品栏与战斗簇相撞 |
| 竖屏 | 不支持 | 工程已锁横屏（`Orientation=Landscape`），HUD 不做竖屏布局 |

HUD 在 10Hz 轮询里脏检查视口宽高比，变化 >0.02 才重排（旋转/分屏/换机型）。

## 集成点（需改现有文件处，本线未动，留给集成时做）

1. **模块依赖**：`LastDawn.Build.cs` 已含 `UMG/Slate/SlateCore`，无需改。
   UI 头文件互相以 `UI/xxx.h` 引用、引用现有代码以裸文件名
   （`LDPlayerCharacter.h` 等），靠模块目录在 include 路径上；
   若编译报找不到，把 `Source/LastDawn` 加入 `PrivateIncludePaths`。
2. **挂 HUD**（已接好）：`ALDHUD::BeginPlay` 创建 UMG 触屏 HUD——
   `TouchHUDClass` 指定了 `WBP_TouchHUD` 就用蓝图版，未设置时默认用
   C++ 类 `ULDTouchHUDWidget`（自带兜底布局，无蓝图的 Development APK
   首启即有摇杆/战斗按钮/物品栏）；Canvas 占位仅在 UMG 创建失败时兜底。
   已自动 `BindToPlayer` / `BindDayNight`（找到昼夜 Actor 时）。
   输入模式设 `FInputModeGameAndUI`（不锁鼠标、隐藏光标），
   保证 UMG 吃触摸的同时角色输入不断。Enhanced Input 迁移后
   触屏仍走 `TouchMove/TouchLook/SetSprinting` 同套接口，不用改 UI。
3. **生存数值**：现靠 10Hz 脏轮询（组件无变化委托，只有 `OnDeath`）。
   可选优化：给 `ULDSurvivalComponent` 加 `OnSurvivalChanged` 委托后
   改事件驱动，删轮询；不加也能用，轮询只是读 float 比较。
   感染条已事件驱动（绑感染组件委托，不进轮询），无需集成方动作；
   主角已挂 `ULDInfectionComponent`（`Infection`），HUD 自动绑定。
4. **瞄准**：玩家类无瞄准接口，HUD 广播 `OnAimChanged(bool)`，
   武器/相机系统接：FOV 收窄、肩部偏移、散布减小；准星显隐 HUD 已做。
   默认按住瞄准，`bAimToggleMode=true` 改点按切换。
5. **物品栏数据**：已接线——HUD `BindToPlayer` 绑主角
   `ULDInventoryComponent` 的 `OnInventoryChanged`/`OnHotbarChanged`，
   事件驱动逐格 `GetHotbarStack` + `LDItems::ResolveIcon` 回刷
   快捷栏（屏幕中间正下方）；触屏点选调 `SelectHotbar`（与键鼠
   1-8 同路，选中框经委托跟随，程序同步抑制防回环）、拖拽交换调
   `SwapHotbarBindings`。`SetHotbarSlots`/`OnHotbarSelectionChanged`/
   `OnHotbarSwapRequested` 保留兼容手动喂数据/外部监听。
6. **收纳盒条目**：全部条目已在 HUD 内开关对应面板（地图/聊天（营地
   电台日志）/制作建造/任务/成就/图鉴/技能/预报/营地/背包/设置/暂停，十一面板互斥
   `CloseAllPanels`），不再外抛；`OnDrawerEntryClicked(ELDDrawerEntry)`
   委托保留兼容既有绑定，当前无条目走它广播。
7. **安全区真值**：安卓端经 JNI 读 `WindowInsets`（挖孔/手势条）换算成
   设计单位后调 `ApplySafeAreaInsets(FMargin)`；或 WBP 里用 UMG
   `SafeZone` 包住 `HUDCanvas`。默认对称内缩已能用，真值是精修。
8. **DPI 缩放**（编辑器里配，待验证）：Project Settings → User Interface →
   DPI Scaling Rule 选 Scale to Fit，缩放曲线以短边 1280→1.0 为基准点，
   使设计单位与上表一致；`DefaultEngine.ini` 已开 `bAllowHighDPIInGameMode`。
9. **WBP 视觉**（`Content/UI/`，素材线/美术）：建 `WBP_TouchHUD`
   父类 `ULDTouchHUDWidget`，根放 `CanvasPanel` 命名 `HUDCanvas`，
   子控件同名即自动绑定：`LookArea/Joystick/HealthBar/FoodBar/WaterBar/
   StaminaBar/TemperatureBar/InfectionBar/InfectionStageText/DayText/
   Minimap/Hotbar/Drawer/SettingsPanel/Crosshair/
   BtnAttack/BtnAim/BtnJump/BtnSprint/BtnInteract/BtnFlashlight`；
   设置面板也可单独建 WBP（父类 `ULDSettingsWidget`，绑定名
   `PanelBorder/ContentBox/BtnSmooth/BtnBalanced/BtnExtreme/BtnClose`）。
   放在 Canvas 里 C++ 会按
   规格表校正锚点/尺寸，设计器只管换脏污纸质/锈蚀金属边框贴图、图标、
   字体（纸黄字、窄体）。各子控件的内部绑定名见各自头文件注释
   （如按钮 `TouchButton/LabelText/IconImage/CooldownBar`）。
   不建 WBP 也能跑：纯 C++ 兜底视觉（半透明炭黑+纸黄字）先验布局手感。
10. **小地图正式版**：烘焙地图贴图绑 `MapImage` + 图标层（手机省电推荐），
    `MapCenter/MapExtent` 按真实关卡范围改；SceneCapture2D 俯视渲染
    默认档禁用（功耗），只可作极致档实验。箭头位置与地图偏移二选一
    （现占位是箭头按 UV 落点）。
11. **摇杆底盘浮动视觉**：C++ 兜底底盘固定停靠；WBP 版把 `BaseImage`
    锚左下 align(0.5,0.5)，蓝图里按落指原点移底盘、`KnobImage` 跟随偏移
    （偏移量已由 C++ 以 RenderTranslation 给到 KnobImage）。
12. **绊索/钓点补绑**：关卡预置的绊索警报与钓点 HUD 自动扫描绑定；
    建造系统动态 Spawn 自建绊索、流式子关卡加载后，集成方调 HUD
    `RefreshTripwireAlarmBindings()`（钓点同理
    `RefreshFishingSpotBindings()`）补绑，否则后生成的绊索触发
    不上 Toast（警报声仍由绊索自身播）。绊索关卡摆放时填
    `LocationLabel` 位置名，Toast 文案才带方位。

## 待真机/编辑器验证清单

- [ ] UE5.5 首次编译报错（重点：`BindWidgetOptional` 绑定名、
  `Invalidate(EInvalidateWidgetReason::Paint)`、`FReply::CaptureMouse`
  对触摸指针的捕获、DragDrop 在纯触摸下是否起拖——不起拖则走
  `RequestDragFromLongPress` 长按拖拽路径）
- [ ] 真实触摸多点组合：摇杆推满+疾跑、按住瞄准+滑视角、攻击连打中转视角
  （桌面鼠标探针会假过，必须真机，沿项目既有教训）
- [ ] 挖孔侧左右翻转时安全区是否遮按钮；手势条是否吃掉物品栏点选
- [ ] DPI 曲线配完后 2772×1280 落点与规格表是否一致；16:9 紧凑档无相撞
- [ ] 灵敏度（`LookSensitivity=0.045`）、摇杆死区/半径、按钮尺寸手感
- [ ] 长时间游玩 UI 功耗：脏刷新下无每帧重绘，配合发烫专项一起测
- [ ] 感染条：被感染者命中后条出现/阶段变色/标签数值、用药与衰减
  回落、归零隐藏、读档带感染值进游戏即显示（默认均衡档可见）
- [ ] 绊索警报：感染者踩索 Toast 紧急样式带位置名、自建绊索
  （集成方补绑后）同样上 Toast、冷却内不重复刷

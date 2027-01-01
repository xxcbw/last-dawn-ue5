# 睡眠/床铺休息系统

状态：代码已落盘，**未编译、未 PIE/真机验证**（本机无 UE 环境）。
默认均衡档打开就能用，不挂极致档；公众 v58 冻结版与网页版不受影响。

## 组成

- `Source/LastDawn/World/LDBedroll.h/.cpp` — 可交互床铺 Actor
  `ALDBedroll`：程序化低模三件（床垫+枕头+毯子，引擎 Cube
  拉伸+灰黄低饱和染色，非白兜底；蓝图/关卡指定正式网格后以
  其为准）。床垫 QueryOnly 碰撞只供交互射线命中，不挡移动。
- `ALDDayNightCycle::SkipToDawn()` — 睡眠专用跳时公开接口。
- `ULDSurvivalComponent::RestoreStaminaFull()` — 体力回满。
- 成就「长夜好眠」（`ACH_FirstSleep`，成就总数现 16）：首次成功
  睡到黎明解锁，走既有 Toast 通道。
- `Source/LastDawn/UI/LDSleepFadeWidget.h/.cpp` — 睡眠黑屏
  淡入淡出演出控件 `ULDSleepFadeWidget`（纯演出、无睡眠
  规则；已接线，见下「黑屏演出」）。
- 交互接线：`ALDPlayerCharacter::Interact` 射线分支命中床铺后
  绑 `OnSleepMessage` 转 HUD Toast + `OnSleepFadeRequested`
  转发 TouchHUD 播放黑屏，再调 `Bedroll->Interact`（只判定，
  全黑再结算；无监听/起播失败直接结算兜底）。
- 关卡摆放：`create_main_level.py` 在篝火东北侧（420,420）摆
  营地床铺 `LD_Bedroll_Camp`（探真类/占位标记口径同工作台；
  **脚本未在编辑器实跑**，待构建机编译后实跑）；
  `ld_generate_camp01.py` FORCE_REBUILD 保留名单已含本类。

## 规则数值表（骨架值，待真机手玩调）

| 项 | 值 | 说明 |
|---|---|---|
| 可睡时段 | 夜晚（19:00–06:00，`IsNight`） | 白天交互提示「天亮了，晚上再睡」，不跳时 |
| 交互半径 | 350cm | 与工作台同值 |
| 危险半径 | 1800cm（18m） | 内有活感染者不能睡，Toast 说明 |
| 夜袭 | 进行中不能睡 | `ALDNightRaidManager::bRaidActive` |
| 每夜次数 | 1 次 | 按醒来日 DayCount 记 `LastSleptDay`，全图多床共享 |
| 跳时落点 | 次日/当日 06:00（DawnHour） | 傍晚入睡 DayCount+1，午夜后入睡当日 |
| 生命恢复 | +25% 上限（钳上限） | Toast 报实际恢复量 |
| 体力 | 回满 | |
| 体温 | 回中性（50） | |
| 饱食代价 | -12（钳 0，不致死） | Toast 报实际消耗 |
| 水分代价 | -15（钳 0，不致死） | 同上 |

注意：自动夜袭开启且关卡放有夜袭管理器时，整夜夜袭进行中，
睡眠会被夜袭规则拦下——这是既定规则（先守营地）；无夜袭的
夜晚（关自动夜袭/无管理器/夜袭已结束）才能睡。真机手玩后
若觉得整夜不能睡太苛刻，再议夜袭波次间隙可睡口径。

## 跳时与黎明结算口径

睡眠不直接改 `TimeOfDay`（那会被昼夜 Tick 识别为外部跳变，
走「不清算」分支，曙光一日/采集再生/夜袭存活会被跳过）。
`SkipToDawn()` 与自然黎明边沿同序结算：退夜袭 →
`HandleDawnDayAdvance`（曙光一日）→ 夜袭存活结算 → 采集
节点黎明再生，并同步边沿/跳变识别锚点，下一 Tick 不重走
黎明边沿、不误判外部跳变。标准档自然昼夜行为不变。

## 黑屏演出（LDSleepFadeWidget）

`ULDSleepFadeWidget`：黑幕淡入约 0.8s → 全黑停留约 1.6s
显示克制文案「长夜过去了……」（不编剧情）→ 淡出约 1.2s
→ 广播 `OnFadeFinished` 并自移除，总计约 3.6s。淡入完成
全黑那一刻广播 `OnFadeBlackReached`（无参数），供主线在
全黑时执行 `SkipToDawn` 结算、玩家看不见时间跳变。点击/
触摸任意处或任意键跳过（加速到淡出，淡出中再点直接
结束）；跳过/`HideImmediately()` 提前收尾时先补发未发的
`OnFadeBlackReached` 再广播 `OnFadeFinished`，`PlaySleepFade()`
返回 true 后两委托各恰好广播一次，结算不因跳过演出丢失。
重复触发防重入（播放中返回 false）；起播时暂停/死亡界面
中返回 false、调用方直接结算兜底；播放中打开暂停/死亡
界面须调 `HideImmediately()` 立即收黑幕，不残留在流程层
之上。播放期全屏黑幕拦截触摸防误触战斗按钮，淡出完成
立即移除不再拦截；纯色块+文本、无贴图、无 Tick，仅播放
期 20Hz 定时器步进透明度。

接线现状（已集成）：`ALDBedroll::Interact` 只做判定，判定
通过后经 `OnSleepFadeRequested`（单播带返回值）请求主角
转发 TouchHUD 懒创建控件起播（`AddToViewport` ZOrder 40
高于战斗区）；全黑时 HUD 回调
`Bedroll->OnSleepFadeBlackReached()` 执行原结算
（`SkipToDawn`+恢复+成就+`MarkDirty`+`OnSlept`+消息），
玩家看不见时间跳变。无监听/`PlaySleepFade()` 返回 false
时床铺直接结算兜底，行为不回退。演出期间全图防重复交互
（再 Interact 拒绝并 Toast）；暂停/死亡界面打开时 HUD 先
`HideImmediately()` 收幕（补发全黑结算，床铺侧复查存活、
死亡则放弃结算）；HUD 销毁前同样收幕防挂起卡死。

## 存档 v19

`ULDSaveGameEx.SleepData.LastSleptDay` 落盘（经
`ALDBedroll::ExportSharedState/ImportSharedState` 全图共享口，
同辐射值口径）。旧档（<19）无此字段，读档整段跳过恢复、
默认 0，不清当前会话已睡记录。版本表与
`Tools/Audit/audit_save_symmetry.py` S3 守卫已同步到 v19。

## 手机架构口径

- 不开 Tick、无定时器；危险检查（全图感染者扫描）只在按下
  交互那一刻做一次。交互提示 `GetInteractPrompt` 不做扫描。
- 三件低模占位网格无阴影投射，默认均衡档零常驻负载。
- Toast 走既有单槽通道，不弹窗（锁帧/降级提示口径不变）。

## 未验项

- 未编译（UE5.5 API 按现有同类代码口径写，首次编译可能报错）。
- 关卡脚本床铺摆放未在编辑器实跑；占位网格染色/比例未实看。
- 睡眠数值（恢复/代价/危险半径）未真机手玩调；整夜夜袭
  不能睡的体验待真机确认。
- 跳时后太阳光/天空光由昼夜 Tick 下一拍（0.5s）刷新；
  黑屏演出已与 `LDBedroll`/主角/TouchHUD 接线（全黑再
  结算），但未编译/真机验证前不算已生效（黑幕时序、触摸
  跳过、暂停/死亡收幕都须真机实看）。

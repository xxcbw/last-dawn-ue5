# 快速旅行路牌系统

状态：已集成（2027-01-01 集成批），**仍未编译、未 PIE/真机验证**（本机无 UE 环境）。
默认均衡档打开就能用，不挂极致档；公众 v58 冻结版与网页版不受影响。
集成落点：主角 Interact 射线分支+近距兜底、TouchHUD 旅行面板
`UI/LDFastTravelWidget`（懒创建、与十面板及储物/交易互斥）、
路牌解锁 Toast 预绑+流式补绑、存档升 v22（`FastTravelData`，
旧档 <v22 跳过，新游戏清静态集合防串档）、摆放脚本并入装配
第 16 步（总 17 步，切回 L_Main 摆八牌含营地牌 FT_CAMP，
可直传回营；LD_Camp01 营地牌由 create_main_level 补摆、
校验恰好 1 个）。
2027-01-01 续批补齐三项（仍未编译/未真机验）：①伙伴犬随传
（已收服+跟随态落到玩家落点旁安全候选位；待命不传、倒地
不传，理由见下）；②TravelGuard 真战斗守卫已由 HUD 注入
（35m 内感染者 Chase/Attack 锁定、最近 5 秒受击/出手禁传，
分因文案）；③小地图/大地图已加已解锁路牌赭黄标记（未解锁
不显示，大地图复用小地图标记缓存）。本批不升存档版本（路牌字段 v22、
犬位置 v13 均为既有字段）。
2027-01-01 再续批清骑乘待办（仍未编译/未真机验）：④骑乘
摩托时禁止快速旅行、须先下车再传（面板层三处把关，口径
与理由见下「骑乘口径」）。不升存档版本。

## 组成

- `Source/LastDawn/World/LDFastTravelSign.h/.cpp` — 路牌 Actor
  `ALDFastTravelSign`：走近解锁、交互广播开面板、静态注册表、
  旅行判定/扣费/传送、存档 Export/Import、占位外观（木杆+横板+
  指示牌，引擎 Cube 拉伸+灰黄低饱和染色，非白膜；未解锁横板
  灰褐、已解锁暖赭黄）。无 Tick、无定时器，重叠事件驱动。
- `Tools/Level/place_fast_travel_signs.py` — 八牌路牌幂等摆放
  脚本（独立文件，不改 `create_main_level.py`；真类未编译时摆
  TargetPoint 占位标记，编译后重跑自动替换）。
- 面板二选一结论：**走 HUD 集成层，不自带 Widget**。旅行选择
  面板须与背包/地图/储物/交易等既有面板互斥、懒创建归
  `ULDTouchHUDWidget` 所有（`CloseAllPanels` 一并关），自带
  控件会绕开互斥与暂停/死亡关面板口径。路牌只广播
  `OnTravelMenuRequested(Sign)` 并提供目的地数据与判定/旅行
  接口，面板照 `ULDWorldMapWidget` 的 C++ UMG 写法做即可。

## 规则数值表（骨架值，待真机手玩调）

| 项 | 值 | 说明 |
|---|---|---|
| 解锁半径 | 600cm | 玩家走进重叠球自动解锁（只认主角）；交互兜底 |
| 交互半径 | 350cm | 与床铺同值；判定容忍 +150cm（面板开着时被击退） |
| 费用 | 5 + 每 50m 加 1 旧世币 | 两牌直线距离向上取整；七区牌间约 6~9 币 |
| 货币 | 旧世币 `LDItems::OldCoinItemId()` | 背包 `RemoveItem` 原子扣除，不足不扣 |
| 夜间 | 禁传 | `ALDDayNightCycle::IsNight`（19:00–06:00，与床铺同口径；昼夜系统缺失保守拒绝） |
| 夜袭 | 禁传 | `ALDNightRaidManager::bRaidActive` |
| 战斗 | 禁传 | 两层：①近敌代理出发点 2000cm 内有活感染者（同床铺危险半径）；②HUD 注入 `TravelGuard` 真战斗判定：3500cm 内有活感染者 AI 处 Chase/Attack 锁定玩家，或最近 5s 玩家受击/出手（事件记时，判定那刻扫描+0.25s 缓存，无常驻 Tick） |
| 骑乘 | 禁传 | 骑乘摩托时面板全行灰显+提示先下车（见下骑乘口径）；点选复查拦截转 Toast |
| 落点 | 目标牌前 220cm、抬高 120cm | 面朝目标牌/区内；清移动速度；传送失败退币 |
| 目的地 | 仅已解锁路牌 | 未解锁行面板遮名显「？？？」 |

战斗判定说明：`ULDCombatComponent` /
`ULDDamageReceiverComponent` 无「是否战斗中」接口，HUD 侧用
事件记时补齐——出手绑战斗组件 `OnAttackPerformed`、受击绑
玩家受击组件 `OnDamaged`（感染者普攻直扣生存组件抓不到，
但普攻者必在 Attack 态贴身，锁定判定+近敌代理双覆盖）；
锁定判定读感染者 AI 的 `ELDInfectedState`（Chase/Attack，
Boss 为感染者子类同扫）。守卫在
`ULDTouchHUDWidget::RefreshFastTravelSignBindingsInternal`
注入每块在册路牌（单播委托：蓝图子类 Class Defaults 预绑
别的守卫时 HUD 不覆盖、真战斗守卫失效，须在蓝图守卫里合
并判定）；拒绝分因短句（刚挨打/刚出手/被盯着追）写回各牌
`GuardBlockMessage`。剧情锁定/终局防守战未纳入守卫；骑乘
不走守卫、由面板层把关（见下骑乘口径；守卫侧再加一层
防御的集成点见集成清单第 4 条）。

骑乘口径（2027-01-01 定版）：**骑乘中禁止快速旅行，先下车
再传**。核实到的现状：骑乘中按交互主角侧直接下车并 return，
正常路径开不了旅行面板；但面板开着不暂停游戏，玩家可在
面板开着时走两步按交互上车（车停路牌 500cm 判定圈内时），
此时目的地行仍是打开时的亮状态，点选会把 Attach 在车上、
移动禁用/碰撞关/相机在车上的玩家交给路牌 `TravelToSign`
传送——扣币后 `SetActorLocationAndRotation` 挪的是附着中
的 Actor，传不走且状态全错位，这是本批要堵的真路径。
二选一理由：自动下车再传等于替玩家把车弃在出发地（资产
丢失观感）；带车一起传须另做车落点清障、相机切换、伙伴犬
候选位避让，越面板层且未验风险大。禁传时车就停在出发
路牌旁，位置明确、存档按 MotorcycleId 落盘，传回来取车，
不丢车。实现全在 `UI/LDFastTravelWidget`（不改主角/路牌/
存档）：①`RefreshAll` 查一次骑乘态（扫全图摩托个位数查
`GetRider` 真值，口径同主角死亡下车的一次性全图查），骑乘
中列表顶部提示行「你正骑着摩托车，先下车再赶路。摩托车
会停在这块路牌旁，不会丢；下车后列表会自动恢复。」+ 全行
灰显行内短句「骑乘中不能赶路，先下车再走。」，且不再逐行
调 `CanTravelTo`（免守卫副作用空跑，下车刷新后其它禁传
原因照常显）；②绑该车 `OnMountedChanged` 事件，面板开着
上下车自动 `RefreshAll`（广播时车侧骑手已更新；面板已关
Sign 已清则不动作）；③点选时复查骑乘，陈旧亮行点选拦截、
播错误音、经既有 `OnTravelFailed` 转 Toast 报长句原因并
刷新成灰显。事件驱动、无新增 Tick/轮询，战斗按钮与底中
物品栏不动，默认均衡档打开就能见。

伙伴犬随传（`ALDCompanionDog::TeleportForFastTravel`，路牌
传送玩家成功后调用）：已收服+跟随模式落到玩家落点旁候选
位（右/左 180cm→右后/左后→正后 300cm，逐个探地+胶囊缩圈
重叠清障防卡墙，口径同摩托车下车落点候选，全卡用首选兜
底），助攻中随传清目标回跟随，成功短句带「伙伴犬也跟上
来了」。待命模式不传（守营地是玩家明确指令）。倒地不传
（二选一结论）：快速旅行是沿路赶路，倒地犬走不了这段路；
留在原地等喂食/90s 自动复起，复起后跟随 >40m 传送兜底自
己追上，不会丢；成功短句明说「伙伴犬倒地，没能跟上」。
摩托车不随传：步行传送时车留在停放处；骑乘中禁传、须先
下车（见上骑乘口径），下车后车停在出发路牌旁，传回来
取车，不丢车。

地图标记：`ULDMinimapWidget` 标记缓存（既有 ≤2Hz 节流）加
已解锁路牌赭黄路牌形标记（横板+立杆，数据走路牌注册表
`GetAllSigns`+`IsUnlocked`，未解锁不入缓存不画、不剧透）；
大地图内嵌小地图控件同享标记，图例已补一行。不新增 Tick/
定时器，默认均衡档打开就能看。

## 八牌路牌表（坐标来源）

区中心抄自 `Tools/EditorScripts/create_main_level.py` 的
`STRONGHOLD_PLACEMENTS`（真实摆放值；该脚本 import 即执行
`main()` 不能 import 复用，摆放脚本内抄表，改据点坐标须两处
同步）。路牌摆区中心朝营地（原点篝火）偏移 1600cm 的区口
（据点盒半长 1500，约在盒缘外），yaw 朝营地、Z=0 贴骨架地面。
下表为脚本算出的实际落点（cm）：

| SignId | ZoneId | 显示名 | 区中心 | 路牌落点 | yaw |
|---|---|---|---|---|---|
| FT_RUIN | ZONE_RUIN | 沉陷街区路牌 | (6500,-4500) | (5184,-3589,0) | 145.3° |
| FT_FOREST | ZONE_FOREST | 灰杉林路牌 | (-6000,5200) | (-4791,4152,0) | -40.9° |
| FT_RIVER | ZONE_RIVER | 浊水河滩路牌 | (-5200,-6200) | (-4172,-4974,0) | 50.0° |
| FT_FACTORY | ZONE_FACTORY | 熔炉工业区路牌 | (4500,7800) | (3700,6414,0) | -120.0° |
| FT_HOSPITAL | ZONE_HOSPITAL | 静默医院路牌 | (8200,-800) | (6608,-645,0) | 174.4° |
| FT_STATION | ZONE_STATION | 终点车站路牌 | (-8200,800) | (-6608,645,0) | -5.6° |
| FT_CORE | ZONE_CORE | 尘幕之心路牌 | (8200,8200) | (7069,7069,0) | -135.0° |
| FT_CAMP | ZONE_CAMP | 晨光营地路牌 | 篝火原点 (0,0) | (-650,-350,0) | 28.3° |

⚠️ 偏移点未经地形/建筑核对：正式地形/建筑落位后须在编辑器逐牌
确认不埋墙、不悬空、不挡主路；手工挪过的位置重跑脚本不会被
挪回。营地牌不走偏移公式：由营地常量推导显式选点篝火西南侧
(-650,-350,0)（距篝火约 738cm 不挡本体、偏离出生通道 350cm、
距出生点约 695cm 不自动解锁、进营途中自然解锁，落点约
(-456,-246)），待编辑器核对不埋墙/不挡南门；同坐标亦由
`create_main_level.py` 补摆进 LD_Camp01（同 label/tag，
L_Main 内幂等不重复），校验对营地牌恰好 1 个 FAIL 把关。
营地牌解锁后玩家可从任意已解锁区牌直传回营，夜袭/夜间/
战斗禁传对回营同样生效。

## 接口速查

```cpp
// 路牌身份（关卡里填）：SignId（唯一，存档对号）/ DisplayName / ZoneId
Sign->Interact(Player);                 // 解锁兜底 + 广播 OnTravelMenuRequested(Sign)
Sign->GetInteractPrompt();              // 准星提示文案
Sign->IsUnlocked();  Sign->Unlock();    // 幂等；首次解锁广播 OnSignUnlocked + OnTravelMessage
Sign->GetTravelDestinations(Player);    // 面板列表（距离升序，含未解锁行遮名）
Sign->CanTravelTo(Player, TargetId, BlockReason, ReasonText);  // 面板灰显预检
Sign->TravelToSign(Player, TargetId, ReasonText);              // 判定+扣币+传送
ALDFastTravelSign::TravelTo(Player, FromId, TargetId, ReasonText); // 静态版
ALDFastTravelSign::FindSign(Id);  ::GetAllSigns();  ::IsSignUnlocked(Id);
ALDFastTravelSign::ExportUnlockedState();  ::ImportUnlockedState(Data);
ALDFastTravelSign::ResetUnlockedState();   // 新游戏清残留
// 委托：OnSignUnlocked / OnTravelMenuRequested / OnTravelMessage /
//       OnTravelCompleted（出发牌上广播）/ TravelGuard（注入守卫）
```

注册表为静态 `TMap<FName, TWeakObjectPtr<...>>`，BeginPlay 注册、
EndPlay 注销、查询清失效项；SignId 重复先到者占册、后到者警告
不覆盖。已解锁集合全图共享静态量（同床铺共享睡眠记录口径）。

## 集成清单（2027-01-01 集成批已接，落点见文首状态；以下为原清单留档）

1. **玩家交互分支**（`ALDPlayerCharacter::Interact`，照床铺分支
   写法）：射线命中 `ALDFastTravelSign` 时先绑委托再调
   `Sign->Interact(this)` 并 return（不回落采集牌后采集物）；
   `OnTravelMenuRequested` 转 HUD 开旅行面板，
   `OnTravelMessage` 转既有 Toast（Normal，不弹窗）。
   近距兜底候选同样加路牌（命中盒 Pawn 通道 Block 已备好，
   与篝火同口径）。注意：重叠解锁发生在交互之前，解锁 Toast
   要收到须在玩家/HUD BeginPlay 时遍历
   `ALDFastTravelSign::GetAllSigns()` 预绑 `OnSignUnlocked`/
   `OnTravelMessage`（AddUnique 防重复），或只在交互时补报
   已解锁计数——二选一，勿双弹。
2. **旅行面板**（TouchHUD 懒创建、进 `CloseAllPanels` 互斥，
   照 `ULDWorldMapWidget` C++ UMG 写法）：打开时
   `Sign->GetTravelDestinations(Player)` 填列表（未解锁遮名、
   本牌灰显、费用/距离显示），每行 `CanTravelTo` 预检灰显+
   原因，点选调 `TravelToSign`，失败 Toast `ReasonText`，
   成功关面板（传送已完成；要黑屏演出绑 `OnTravelCompleted`
   或点选前先播淡入、回调里再调 TravelToSign，注意判定在
   演出后会重跑、余额/夜间状态以那一刻为准）。
3. **存档字段**（升存档版本，口径同 v19 SleepData）：
   `ULDSaveGameEx` 加 `FLDFastTravelSaveData FastTravelData;`；
   存档时 `Save->FastTravelData =
   ALDFastTravelSign::ExportUnlockedState();`（照
   `LDSaveSubsystem.cpp` 里 SleepData 那行）；读档时仅
   `LoadedSaveVersion >= 新版本` 调 `ImportUnlockedState`，
   旧档整段跳过保持默认空。**新游戏开局必须** Import 空数据
   或 `ResetUnlockedState()`，静态集合跨 PIE/关卡常驻，不清
   会串档。解锁时本类已调 `ULDSaveSubsystem::MarkDirty`。
4. **守卫注入**（2027-01-01 已接）：真·战斗状态由 HUD 注入
   每块牌 `TravelGuard`（见上战斗判定说明）；剧情锁定若要加
   须与 HUD 守卫合并判定（单播只能绑一个）。骑乘禁传已在
   面板层落地（见上骑乘口径），不依赖守卫；可选防御集成点
   （主线接、非必须）：HUD `HandleFastTravelGuard` 内加一句
   `MountedMotorcycle.IsValid()` 判定并写回拒绝短句，覆盖
   非面板路径直调 `TravelToSign` 的调用方，与面板把关同
   文案「骑乘中不能赶路，先下车再走。」即可。
5. **关卡摆放**：编译 C++ 后在编辑器打开 L_Main 跑
   `Tools/Level/place_fast_travel_signs.py`（幂等，可重复跑）；
   若要并入一键生成，把该脚本的表与 `_place_*` 函数照
   `create_main_level.py` 既有 `_place_scavenge_points` 等
   写法迁入 `place_story_actors`，并给校验脚本加期望值。
6. **大地图标记**（2027-01-01 已接）：`ULDMinimapWidget` 标记
   缓存加已解锁路牌赭黄标记（未解锁不显示），与篝火/据点
   同一 ≤2Hz 刷新节奏，大地图内嵌同享，不新增 Tick。

## 验证状态

未编译（本机无 UE 环境、无显卡）：C++ 按现有 World 类约定
（中文注释、移动端无常驻 Tick、占位染色、委托 Toast 通道）
编写，摆放脚本仅做过 Python 语法检查与坐标手算，未在编辑器
实跑。待构建机：编译 → 跑摆放脚本 → PIE 走近解锁/交互开面板
（集成后）/付费互传/夜间夜袭战斗禁传 → Development APK 真机
验触摸交互与落点不卡。2027-01-01 续批三项同样未编译未验：
犬随传落点不卡墙、守卫三因禁传与文案、地图标记显隐。
骑乘禁传批同样未编译未验，待 PIE/真机核：面板开着上车后
点亮行被拦截+Toast、骑乘态打开/刷新全行灰显+提示行、面板
开着下车列表自动恢复可传、步行传送车留出发牌旁可传回
取车。

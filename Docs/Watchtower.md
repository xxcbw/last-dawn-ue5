# 瞭望塔警戒（营地防御预警）

对标《明日之后》营地瞭望/警戒玩法，只借玩法不抄素材。可建造
木质瞭望塔持续警戒一圈半径：存活感染者进入即广播警报事件供
HUD Toast / 小地图标记 / NPC 警戒，威胁清零广播解除。与绊索
警报分工：绊索是贴地一线的边沿触发（踩中才响、造价低），
瞭望塔是面状持续警戒（半径内几只、最近在哪持续可查，造价高、
占一格建造位）。

> ⚠️ 全部代码未编译验证（本机无 UE5 环境、无显卡），数值均为
> 骨架值，待装有 UE5.5 的电脑首次编译 + REDMI 真机手玩调。
> 不要把本文当已验证结论。
> 🔧 集成状态（2027-01-01）：建造表行（包装件
> `ALDWatchtowerBuildPiece` 生成真塔，同畜牧围栏模式）、ghost
> 实形、主角 Interact 分发（射线+近距兜底）、HUD Toast 绑定
> （`RefreshWatchtowerBindings`，边沿/30s 节流在塔内）、小地图/
> 大地图标记（塔形+威胁点）、拆除（`CanDemolishPiece` 通用路径）
> 已接通。警钟音效资产已于同日铃声/警钟批落盘接线（自制
> 程序化三声，Catalog 槽 `WatchtowerAlarmBell`，见清单第 8
> 项）。存档段已并入 v28（清单第 7 项）；NPC 驻守指派 UI
> 入口已接通（Interact 开驻守面板：存活 NPC 列表点选指派/
> 撤下/警戒开关，NPC 经作息驻守职责真走向塔基停留，读档
> 重绑后 HUD 低频对账补派职责自动回塔，见清单第 6 项）。
> 仍待：关卡预置塔。

## 文件

| 文件 | 内容 |
|---|---|
| `Source/LastDawn/World/LDWatchtower.h` | 瞭望塔本体声明（警戒/驻守/存档结构/委托） |
| `Source/LastDawn/World/LDWatchtower.cpp` | 本体实现（1Hz 扫描/边沿广播/占位拼装） |
| `Source/LastDawn/World/LDWatchtowerBuildPiece.h/.cpp` | 建造包装件（生成真塔/耐久镜像/拆除连带销毁） |
| `Docs/Watchtower.md` | 本文 |

## 玩法与数值（骨架值）

- 继承 `ALDBuildPiece`（同绊索警报接线口径），耐久即
  `Health/MaxHealth`，构造上限 **400**（`BuildMaxHealth`；
  目标大、夜袭优先被打，比自动弩塔 220 厚、低于地基 500）。
- 建造造价 `BuildCosts()`：**木板 Plank x14 + 木材 Wood x10 +
  纤维 Fiber x4 + 废铁 Scrap x2**（木板铺平台/栏杆/斜顶、
  木材做四腿斜撑、纤维绑扎、废铁做警钟与旗杆箍）。营地级
  设施，不该随手量产。
- 警戒半径乘算口径：

  ```
  有效半径 = BaseAlertRadius(6000cm=60m)
           × 夜晚系数 NightRadiusScale(0.65)
           × 无人系数 UngarrisonedRadiusScale(0.5)
  ```

  | 情形 | 有效半径 |
  |---|---|
  | 白天 + 有人驻守 | 60m |
  | 白天 + 无人 | 30m |
  | 夜晚 + 有人驻守 | 39m |
  | 夜晚 + 无人 | 19.5m |

  夜晚判定读 `ALDDayNightCycle::IsNight()`（DawnHour=6 /
  DuskHour=19，同探照灯口径）；关卡无昼夜系统时按白天算
  （`bAssumeNightWhenNoDayNight=false`，宁可多报不可漏报）。
- **驻守二选一（已定版）**：默认 `bRequireGarrison=false`
  走「**无人减半**」——无人也能警戒但半径减半，指派 NPC
  且其走进驻守范围后恢复全半径。理由：单人开局 NPC 稀缺，
  塔建起来就该有用，派人是增益不是门槛。关卡/蓝图可开
  `bRequireGarrison=true` 切「**必须驻守**」：无人时完全
  不扫描不警戒（`GetEffectiveAlertRadius()` 返回 0），适合
  后期把人力当硬资源的玩法。两模式共用指派/生效判定与
  存档结构，切换不改数据。
- 驻守生效判定：`AssignGarrison(Npc)` 只记人选，NPC 存活
  且水平距塔基 ≤ `GarrisonRange`（900cm）才算生效并广播
  `OnGarrisonChanged(true)`；离开范围/死亡广播 `false`
  （死亡同时清指派）。指派后 NPC 还在路上时半径仍按无人
  算——集成方负责让 NPC 走过来并停留（见集成清单第 6 项）。
- 警报广播节流：无威胁→有威胁边沿必发 `OnAlertRaised`；
  持续期间威胁数增加立即重发，未增加则满
  `ReAlertCooldownSeconds`（30s）才重发，防逐只刷屏又不
  让错过第一声的玩家一直无提醒。威胁清零、塔被停用/损坏、
  必须驻守模式下驻守失效 → 广播 `OnAlertCleared`。
- 玩家交互：`Interact` 切换警戒启用/停用（提示文案含当前
  半径/驻守/警报状态）；损坏时 `Interact` 返回 false，修理
  走建造系统通用路径 + `SyncDurability` 同步，修回 >0 后
  下一拍自动恢复扫描。
- 占位视觉：四腿+脚垫+四面斜撑+平台+栏杆（+X 面留梯子
  入口）+中柱+单坡斜顶+警钟+信号旗+灯笼+木箱/木桶/绳圈，
  引擎 Cube/Cylinder 染色拼装，灰黄低饱和（旧木/深木/木板/
  锈铁/麻纤维），**非白膜**。状态一眼可辨：信号旗平静苔绿
  灰 / 警报锈红 / 停用损坏死灰；灯笼白天暗赭 / 夜晚有人
  暖琥珀 / 夜晚无人暗琥珀 / 警报锈橙。灯笼纯染色不挂真
  光源（真光源已有篝火/探照灯，均衡档不再加一盏）。
  全部部件不投阴影、无碰撞；`HitBox` 只做 Visibility
  阻挡供 Interact 命中，不挡 Pawn（占位期玩家可从塔下
  穿过，正式网格到位后由网格碰撞接管——骨架期宁可穿腿
  不可整塔实心堵路）。

## 手机性能口径

- **无每帧 Tick**（`PrimaryActorTick.bCanEverTick=false`）。
- **1Hz 扫描**：定时器间隔 `ScanIntervalSeconds` 代码钳制
  下限 1.0s（最高 1Hz）；多塔相位随 BeginPlay 时刻天然错开。
- 每拍 `GetAllActorsOfClass(ALDInfectedCharacter)`（同自动
  弩塔口径，候选数以刷怪上限计），先查
  `Survival->IsAlive()`（尸体/池内待命体不警报），距离一律
  `DistSquared2D` **平方裁剪、无开方**。
- 塔停用/损坏/必须驻守且无人时整拍跳过感染者扫描，只做
  驻守校验；昼夜系统缺席时隔 10 拍才重试查找，不每拍全图
  扫不存在的 Actor；读档挂起的驻守指派解析只在挂起期间
  扫 NPC，解析完即停。
- 状态色材质只在警报/昼夜/驻守/开关/损坏元组翻转时写，
  1Hz 扫描不重复刷色。默认均衡档（约 1920×864~2218×1024
  动态、阴影 2048、目标 60 帧不烫）下单塔开销可忽略；
  极致档亦无额外阴影/光源开销（本塔不投影、不挂光源）。

## 接口签名（集成方照此接）

```cpp
// 委托（BlueprintAssignable）
FOnLDWatchtowerAlertRaised   OnAlertRaised;    // (Tower, NearestThreat, ThreatCount, ThreatLocation)
FOnLDWatchtowerAlertCleared  OnAlertCleared;   // (Tower)
FOnLDWatchtowerGarrisonChanged OnGarrisonChanged; // (Tower, Npc, bGarrisoned)

// 建造静态口
static FName BuildPieceId();                    // "Watchtower"
static TArray<FLDItemAmount> BuildCosts();      // Plank14/Wood10/Fiber4/Scrap2
static constexpr float BuildMaxHealth = 400.f;
static const TArray<FLDPreviewPartLayout>& GetPlaceholderPartLayouts();

// 交互/驻守/状态
bool Interact(AActor* Interactor);
FText GetInteractPrompt() const;
bool AssignGarrison(ALDCampNpcCharacter* Npc);  // nullptr=撤下；死人拒绝
ALDCampNpcCharacter* GetAssignedGarrison() const;
bool IsGarrisoned() const;                      // 已指派+存活+在范围内
float GetEffectiveAlertRadius() const;          // 必须驻守且无人返回 0
bool IsAlertActive() const;
int32 GetThreatCount() const;
FVector GetNearestThreatLocation() const;
bool IsEnabled() const;  bool IsBroken() const;  bool IsNightNow() const;
void SetEnabled(bool bNewEnabled);
void ForceScan();                               // 立即扫一拍+重启定时器（池复用口）
void SyncDurability(float NewDurability, float DurabilityCeiling = 0.f);
void ResetWatchtowerState();                    // 对象池回收（停扫描、不广播）

// 存档（纯数据，父级接 FLDWorldSaveData）
FLDWatchtowerSaveData ExportState() const;      // {WatchtowerId, bEnabled, GarrisonNpcId}
void ImportState(const FLDWatchtowerSaveData& Data);
```

## 父级集成清单

1. **建造菜单**（`Systems/LDBuildingComponent.cpp`
   `DefaultDefs()`，照 TripwireAlarm 行口径）：

   ```cpp
   Add(TEXT("Watchtower"), TEXT("瞭望塔"), ELDBuildSnapType::Prop,
       ALDWatchtower::BuildCosts(), ALDWatchtower::BuildMaxHealth);
   if (FLDBuildPieceDef* TowerDef = M.Find(FName(TEXT("Watchtower"))))
   {
       TowerDef->PieceClass = TSoftClassPtr<ALDBuildPiece>(
           FSoftObjectPath(TEXT("/Script/LastDawn.LDWatchtower")));
   }
   ```

   建造 UI 列表读构件表自动出现「瞭望塔」，无需改 UI。
   另：`SyncDefenseToStory()` 防御件判定现注释「瞭望台尚无
   构件定义」——加行后把 `P.PieceId == TEXT("Watchtower")`
   纳入 `DefensiveCount`（与 SpikeTrap/TripwireAlarm 同列）。
2. **ghost 预览实形**（`ApplyGhostMesh`，照畜牧围栏分支）：
   `GhostPieceId == ALDWatchtower::BuildPieceId()` 时
   `SetPreviewParts(ALDWatchtower::GetPlaceholderPartLayouts(),
   GhostMaterial.Get())`，失败落占位盒。部件表与本体共用，
   预览=实物形状；警钟/旗杆在 ghost 里方盒近似圆柱。
   注意布局表 40+ 件，ghost 池首次扩容到该件数后复用，
   10Hz 预览只移 Actor 不新建组件（基类池口径）。
3. **主角 Interact 分发**：射线/近距兜底命中 `ALDWatchtower`
   时调 `Interact(Player)`，提示文案取 `GetInteractPrompt()`
   （同绊索警报分支位置）。自建塔耐久镜像照探照灯
   `BindSearchlight` 口径：建造记录 Health 变化时调
   `SyncDurability(Health, MaxHealth)`。
4. **HUD Toast**（`UI/LDTouchHUDWidget`，照
   `RefreshTripwireAlarmBindings` / `HandleTripwireTriggered`
   口径新增 `RefreshWatchtowerBindings`）：绑每座塔
   `OnAlertRaised` → `ShowToast(文案, 0.f, /*bUrgent=*/true)`，
   文案带 `LocationLabel`（空则通用）+ `ThreatCount`，如
   「瞭望塔警报：营地北侧有 3 只感染者接近」；建造完成
   自建塔后补调绑定刷新（同绊索口径）。`OnAlertCleared`
   可选发一条普通 Toast「瞭望塔警报解除」或静默（建议
   静默，只撤标记，防夜袭 Toast 刷屏）。
5. **小地图标记**（`UI/LDMinimapWidget`）：`EMarkerKind`
   尾部追加 `Watchtower` 与 `WatchtowerThreat` 两类；
   `RefreshMarkersIfDue()` 的 ≤2Hz 节流遍历里加
   `TActorIterator<ALDWatchtower>`：塔本体画小塔形标记
   （警报中锈红、平静苔绿灰、停用/损坏死灰，读
   `IsAlertActive()/IsEnabled()/IsBroken()`），警报中再在
   `GetNearestThreatLocation()` 画锈红威胁点（可带
   `GetThreatCount()` 角标，线描数字成本高时只画点）。
   不新增定时器、不进 NativePaint 遍历（守现有口径）。
6. **NPC 驻守指派入口（已接通）**：主角 Interact 命中塔经
   HUD `OpenWatchtowerGarrison` 打开驻守面板（程序化拼装
   在 `LDTouchHUDWidget` 内，居中 1400×880、与其它面板
   互斥、不进收纳盒、战斗钮不被遮挡；原 Interact 警戒
   切换移入面板底栏，HUD 未就绪回退旧切换）。面板点存活
   NPC 行指派：先撤该 NPC 原守的另一座塔（本类不做全局
   占用登记，集成方负责——已在面板实现），再
   `AssignGarrison(Npc)` + `Npc->SetGarrisonDuty(Tower)`，
   NPC 经作息驻守职责（`GarrisonDuty/GarrisonHold` 状态）
   真走向塔基驻守位（塔基朝营地中心偏移 260cm）并停留
   面朝外；驻守优先于日夜作息（夜里不回篝火、夜袭未受击
   不离塔），本人受击退篝火、警戒结束自动回塔，对话暂停
   后继续。撤下走 `AssignGarrison(nullptr)` +
   `ClearGarrisonDuty()` 立即恢复作息；死亡塔侧扫描清
   指派、NPC 侧自清职责。`OnGarrisonChanged` 已绑 Toast
   Normal（生效「{名}已到瞭望塔驻守」/失效按必须驻守与否
   分文案）。读档恢复：`ImportState` 按 `GarrisonNpcId`
   对号重绑只记人选，HUD 借流式补绑定时器（2~4 秒）
   `ReconcileWatchtowerGarrisonDuties` 对账补派/清职责，
   NPC 读档后数秒内自动回塔，无新增 Tick/定时器。
7. **存档**：`FLDWorldSaveData` 尾部追加
   `TArray<FLDWatchtowerSaveData> Watchtowers` + 版本号
   +1，旧档整段跳过不重置活塔（照 Searchlights v21
   口径）；存档时全图收集 `ExportState()`，读档在建造
   组件重生自建件之后按 `WatchtowerId` 对号
   `ImportState()`。耐久走建造记录镜像不进本结构；
   警报激活状态不存档，读档首拍扫描重判。
8. **警钟音效** ✅ 已接：自制程序化三声警钟落盘
   `Content/Audio/SFX/SC_WatchtowerAlarmBell.ogg`（4.6s，
   `Tools/generate_bell_sfx.py` 生成、授权见
   `Content/Audio/LICENSES/SC_BellSFX_SelfMade.txt`），
   Catalog 槽 `WatchtowerAlarmBell`（Catalog 现 26 槽）预
   加载；构造默认填 `AlarmSound`，`RaiseAlert` 边沿/威胁
   增加/30s 重播节流内经管理器 `PlayWatchtowerAlarmBell`
   定位警钟本体播（新增 Alarm 类别：90m 可闻、每塔节流键
   4s 防威胁递增刷钟、并发 2、优先级 3、切后台静默）。
   蓝图改 `AlarmSound` 路径走通用入口同类别，清空则只广播
   委托；集成方不要再在 `OnAlertRaised` 里重复播。
9. **关卡预置**（可选）：营地北侧预置一座
   `WatchtowerId=Watchtower_Camp_01`、`LocationLabel=
   「营地北侧」`，开局即演示警戒；自建塔 Id 按落点派生，
   无需填。

## 验收要点（首次编译 + 真机）

- 白天无人建塔，感染者走进 30m 内 ≤1s 弹紧急 Toast、
  信号旗变锈红；走出半径后 Toast 不再重发、旗恢复苔绿。
- 指派 NPC 驻守：NPC 走进塔基 9m 内 Toast/提示半径变
  60m；NPC 走开后半径回 30m（提示文案同步）。
- 入夜（19:00）后半径按 39m/19.5m 缩减，灯笼转暖琥珀；
  黎明恢复。
- 夜袭一群感染者涌入：Toast 只在首只进入、数量增加、
  或间隔 30s 时出现，不逐只刷屏；警钟同塔 4s 内不重敲，
  玩家在营地外 60~90m 应能听见渐弱钟声（待真机试听）。
- 塔被打到耐久 0：警报立即解除、旗变死灰；修理后恢复。
- 存档/读档：开关状态与驻守指派恢复，警报状态首拍重判，
  旧档（无 Watchtowers 段）不重置活塔。
- 性能：多塔（≥4 座）同场夜袭，真机帧率/发烫无可感变化
  （1Hz 平方裁剪扫描，默认均衡档）。

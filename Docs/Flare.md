# 照明弹系统（Flare）

2027-01-01 照明弹线交付。代码：`Source/LastDawn/Combat/LDFlare.h/.cpp`
（`ALDFlare` Actor 本体）。**未编译、未真机验**（本机无 UE5），
数值全是骨架值待真机回校。2027-01-01 集成批已接通物品/配方/
战斗组件/HUD 常驻钮/T 键/发射+开伞程序化音效/图标（见本文
「集成状态」）；燃烧循环音已于同日燃烧音批接通（见第 5 节），
熄灭音已于同日集成批接通（Catalog 当时 22 槽、现 26 槽，见第 5 节）。

## 玩法定位

- **夜间照明 + 引怪 diversion，不是武器**：抛物线打上天、开伞
  缓降，单盏暖橙点光照亮一片区域约 45 秒；燃烧期间周期性把
  附近巡逻态感染者引向弹下地面点。**零伤害**——不走任何伤害
  结算、不击退、不硬直（与燃烧瓶/手雷的定位严格区分）。
- 用法取舍：打在营地外/街口把一波巡逻怪聚到光下再绕开或集火；
  打在自己头顶等于给自己打光 + 把怪引到脚边。追击/攻击态
  感染者不被吸引打断（同手雷噪音/发电机噪音口径），照明弹
  救不了已被贴脸追击的局面。
- **白天可用但效果减弱**：光强 ×0.35、射程 ×0.6、吸引半径
  40m → 15m。白天主要是小范围引怪标记，夜里才是照明主力。
- 落地/落屋顶后续烧到寿命结束；熄灭后最后一拍吸引自然过期，
  感染者在弹下停留数秒再回巡逻（脱身窗口）。

## 数值表（骨架值，`FLDFlareConfig`）

| 项 | 值 | 备注 |
|---|---|---|
| 建议初速 | 2600 cm/s | 调用方传速钳 [300, 5000]，传 ≤0 用此值 |
| 上升 | 全量重力抛物线；垂直速度 ≤150 cm/s 或上升满 3s 开伞 | 约 60° 仰角顶点高约 26m、上升约 2.3s |
| 缓降 | 下降 110 cm/s（1.1m/s）；水平前冲指数衰减 1.6/s；摆动漂移 ±70 cm/s、周期 3.2s、本体倾斜 ±7° | 26m 顶点约飘 23s 落地，余寿地面续烧 |
| 燃烧寿命 | 45s（自发射起算） | 点火渐亮 0.25s；最后 3s 光强衰减并停引怪 |
| 光源 | 单盏暖橙点光 (255,140,55)，夜间基准光强 12000 cd、射程 4500cm（45m），闪烁 ±8% | 篝火 1500 / 探照灯聚光 8000 同口径，待真机截图校 |
| 白天缩放 | 光强 ×0.35、射程 ×0.6 | 昼夜翻转时平滑过渡不跳变 |
| 引怪 | 夜间半径 4000cm / 白天 1500cm（XY）；每 3s 一拍、单次吸引 4s；只引巡逻态 | 走现成 `ALDInfectedAIController::AttractToLocation(FVector, float)`，目标为弹下地面点 |
| 步进 | 上升段 30Hz 定时器、开伞后 10Hz；无常驻 Tick | 池中零 Tick 零定时器 |

## 画质三档口径（分清默认档与极致档）

- **流畅档**（约 1600×720 保帧）：无阴影，光强 ×0.6、射程 ×0.75。
- **均衡档（默认）**（约 1920×864~2218×1024 动态、阴影 2048、
  目标 60 帧不烫）：**无阴影**，光强/射程全量。默认档新增负载
  = 1 盏无阴影点光 + 4 个无碰撞基础形件 + 10Hz 定时器。
- **极致档**（手动，原生 2772×1280）：光强/射程全量；**仅当
  热降级步数为 0** 且 `bAllowShadowOnExtreme=true` 时点光才
  投影（点光立方体阴影贵，接受掉帧发烫的手动档才开）。
- 热降级（`ULDQualitySettings::GetThermalStep()` > 0）：静默关
  阴影，光强每步 ×(1−0.15·步数)、下限 ×0.55，不弹窗。画质
  查询走现成 `ULDQualitySettings::GetCurrentTier()/GetThermalStep()`
  （与 `LDCampfire`/`LDSearchlight` 的 `ApplyQualityToLight`
  同口径）；降级只缩表现，不动寿命/引怪半径。

## 实现口径（手机优先）

- 轨迹：手动积分 + 线段扫掠（只扫 `ECC_Visibility`，不被
  感染者身体挡停；发射者本人忽略），不用物理模拟。撞地面/
  屋顶落地续烧（伞面塌下、弹体躺倒）；撞天花板停其下开伞；
  撞墙消朝墙速度贴墙缓降。
- 无常驻 Tick：`PrimaryActorTick.bCanEverTick=false`，全程
  定时器（上升约 2s 用 30Hz 防高速跳步，开伞后 10Hz 物理
  步进 + 闪烁 + 摆动同一拍；引怪 3s 一拍遍历一次感染者，
  同手雷噪音口径不常驻扫描）。
- 对象池：适配现成 `ALDObjectPool`（Acquire/Release 按类
  分桶，同 `ALDThrowable` 用法）；无池兜底直接 Spawn/Destroy。
- 视觉：基础形拼装 + 末世灰黄染色占位（非白膜）——锈铁弹体 +
  暖橙发光芯 + 灰黄伞面（压扁锥）+ 深色伞绳，全部 NoCollision、
  CastShadow=false。蓝图子类可换正式网格。
- 昼夜：读现成 `ALDDayNightCycle::IsNight()`（弱引用缓存，
  不每拍全场扫描）；关卡无昼夜系统时按夜间处理
  （`bAssumeNightWhenNoDayNight`，同探照灯口径）。

## 集成状态（2027-01-01 集成批）

### 1. 发射接口（已就绪，调用方二选一）

```cpp
// 静态口（基类外观即可时）：起点 + 方向 + 初速，返回 nullptr 表示未发射（不扣物）
ALDFlare* ALDFlare::LaunchFlare(UObject* WorldContextObject,
    const FVector& StartLocation, const FVector& Direction,
    float InitialSpeed, AActor* InLauncher, ALDObjectPool* InPool);

// 实例口（要蓝图子类外观时）：调用方先 Acquire/Spawn 子类，再调
void ALDFlare::BeginLaunch(const FVector& Direction, float InitialSpeed,
    AActor* InLauncher, ALDObjectPool* InPool);
```

查询：`IsBurning()` / `IsDescending()` / `GetRemainingSeconds()`；
强制回收：`ExtinguishNow()`。事件委托（音效/演出绑这里）：
`OnFlareLaunched` / `OnFlareDeployed`（开伞）/ `OnFlareExtinguished`。

### 2. 物品登记（✅ 已登记）

- ItemId：`Flare`（`ALDFlare::ItemId()` 为唯一口径），显示名
  「照明弹」，类别 Misc（同投掷物：不走快捷栏直接使用，防
  `UseItemInSlot` 误扣）、堆叠 10、负重 0.3kg。
- 已登记进 `Systems/LDItemTypes.cpp` 默认表；与畜牧 Egg/
  SheepMilk 同批，物品与图标 52 → 55 件，生成器/导入清单/
  装配期望/各文档计数已同步；图标 `T_Icon_Flare` 已生成
  （暗红弹筒斜置 + 黄铜底座 + 星芒，256×256 RGBA 透明底），
  未导入资产前 UI 走色块回退。
- **不升存档版本**：消耗品随背包格存档，在场照明弹瞬态不入档。

### 3. 配方（✅ 已登记）

| 产物 | 材料 | 制作 |
|---|---|---|
| 照明弹 ×2 | 废铁 Scrap ×1 + 纤维 Fiber ×1 + 12号霰弹 Ammo_12g ×1 | 8s，绑工作台 |

- 工程无火药/镁粉材料，用「拆霰弹取火药」代替（同土制手雷
  口径）；将来加火药类材料只改配方一行。材料 Id 均为现有
  物品表真实 Id。游商常售/搜刮掉落可另加（可选）。

### 4. 战斗组件 + HUD（✅ 已接通）

- `ULDCombatComponent::TryLaunchFlare()` 照 `TryThrowThrowable`
  口径：冷却 1.5s（独立）→ 背包计数 → 在场上限 2 枚（弱引用
  列表计数，熄灭/回收自动不占名额）→ 生成 → **生成成功才
  扣物**（扣失败回收不进冷却）→ 绑音效委托 → `BeginLaunch`。
- 发射方向：相机前向仰角抬至至少 55°（已抬更高保留玩家
  仰角），起点身前上方，初速 2600。
- HUD：次级钮列手雷上方一格常驻「照明弹×N」（蹲伏/攀爬各
  上移一格），计数绑背包 `OnInventoryChanged` + 10Hz 对账
  冷却/上限；无物/冷却/达上限置灰不隐藏且保持可点，失败
  `PlayUIError` + Toast。键鼠 **T 键**（Enhanced Input）：
  F 已占手电、Q 已占使用快捷栏物品，G/H 预留投掷物建议
  键位，故不用 F/Q。
- 对象池注入：与投射物/投掷物共用同一 `ALDObjectPool` 实例
  （`ULDCombatComponent::ObjectPool` 已有字段）；未赋值也能
  发射（直 Spawn 兜底），但失去复用。

### 5. 音效（✅ 发射/开伞/燃烧循环/熄灭已接）

- Catalog 新增两槽（后加熄灭/水声三槽、铃声/警钟三槽，现 26 槽）：`FlareLaunch`/`FlareDeploy`，
  快捷入口 `PlayFlareLaunch`/`PlayFlareDeploy`（Combat 类别、
  独立节流键、音量 0.9/0.8），战斗组件在 `BeginLaunch` 前
  绑 `OnFlareLaunched`/`OnFlareDeployed` 委托播放。
- 资产程序化自制（`Tools/generate_flare_sfx.py` 可复现重跑，
  参数/授权见 `Content/Audio/LICENSES/SC_FlareSFX_SelfMade.txt`），
  不借用投掷物音效。导入清单/装配期望/预检计数已同步。
- 燃烧循环（✅ 本批已接）：资产 `Content/Audio/Ambient/SC_FlareBurnLoop.ogg`
  （镁光嘶嘶+噼啪爆点，5.00s 无缝循环、44100Hz 单声道、RMS
  约 -19.3 dB、峰值 -6.0 dB、57185 字节；`generate_flare_sfx.py
  burnloop` 可复现。放 Ambient/ 是因导入表外兜底对 Ambient/
  默认开 Looping、压缩 40，同 MolotovBurnLoop 口径）。播放由
  `ALDFlare` 自带 `UAudioComponent`（挂 Root 随弹体走）负责，
  不经 Catalog：开伞（或上升段直接落地）时登记起播、熄灭回池
  0.8s 淡出、销毁立即停；距离衰减 10m 内满/45m 处零（平方
  衰减），同时最多最近 2 枚出声（静态登记表排名，其余停播
  省声道），每枚音高随机 0.96~1.04，寿命最后 3s 随光强包络
  衰减；音量在既有 10Hz StepTick 内平滑更新（无 Tick/新
  定时器），乘 `ULDAudioManager::GetGroupVolume` 主×环境组
  倍率（只读）。基准音量 0.6、衰减距离在 `FLDFlareConfig`
  Audio 段可调。资产未导入时静默；资产若没开 Looping，StepTick
  看门狗播完重播（小间隔兜底）。
- 熄灭声（✅ 集成批已接）：`SC_FlareExtinguish.ogg`（1.50s 自制）
  Catalog 槽 `FlareExtinguish`，战斗组件与发射/开伞同处绑
  `OnFlareExtinguished` -> `PlayFlareExtinguish`（Combat、
  音量 0.7、40m 裁剪）；燃烧循环淡出与熄灭声叠播交叉淡变。
- 可选后续（需主线改共享文件，本批未动）：若要统一声道预算，
  在 `LDAudioManager` Catalog 加 `FlareBurnLoop` 槽位
  （`/Game/Audio/Ambient/SC_FlareBurnLoop`）+ `RegisterFlareBurnLoop/
  UnregisterFlareBurnLoop`（仿 RegisterBurnLoop，组件须 Attach
  到弹体而非定点 Spawn），并在 `import_audio_assets.py` CATALOG
  表加 `("Ambient/SC_FlareBurnLoop.ogg", True, 40)` 显式登记
  （当前靠表外兜底已能导入为循环）；届时 LDFlare 改调登记
  接口、删自带组件逻辑。

## 未验证项

- 未编译（本机无 UE5）：UHT/链接、静态发射口蓝图 WorldContext
  元数据、委托签名均待首次编译确认。
- 未真机验：光强 12000/射程 45m 是否过曝或太暗（默认均衡档
  与极致档分别截图）、缓降摆动观感、10Hz 步进是否可见跳步、
  引怪半径与夜袭强度平衡、点光在默认档对帧率/发烫的影响。
- 燃烧循环音未试听（本机无 UE）：嘶声听感/噼啪密度、基准
  音量 0.6 与 10m/45m 衰减在高空开伞点是否合适、与开伞
  一次性嘶声的衔接、两枚同烧的相位感，均待 PIE+真机验收；
  接缝无缝已用解码样本核对（首尾跳变小于平均相邻差分）。
- 数值全为骨架值，以真机实测回校为准，不拿静态审计冒充可玩。

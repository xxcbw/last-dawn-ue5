# 噪音诱饵「锈铃罐」NoiseDecoy

> 状态：**已集成**（2027-01-01 集成批）：物品「锈铃罐」已登记默认表、
> 随身配方废铁 2 + 纤维 1 出 2、战斗组件 `TryThrowNoiseDecoy`
> （生成成功才扣物、冷却 2 秒、在场上限 2 罐）、HUD 常驻钮
> （战斗簇疾跑钮正上方，不进收纳盒，计数/无物置灰）与键鼠 V 键
> 同一入口、骑乘禁投对齐投掷物，图标 `T_Icon_NoiseDecoy` 已生成
> 并登记 generate/import 清单。接线细节见 §5（原集成点逐项落地）。
> 未编译验证（本机无 UE5），数值均为骨架值待真机回校。

## 1. 玩法定位

铁皮罐里塞旧闹钟机芯+碎玻璃，拧上发条扔出去：落地哐啷一声后持续
叮铃作响 12 秒，把 32m 内巡逻态感染者引到罐子跟前聚堆，玩家趁机
绕路、搜刮或脱身。纯引怪工具：**零伤害、不击退、不硬直、不传送仇恨**。

与既有引怪手段的区别（不重复造轮子，三者定位错开）：

| 手段 | 触发 | 半径 | 持续 | 定位 |
|---|---|---|---|---|
| 土制手雷噪音 `ALDThrowable::AttractInfectedByNoise` | 爆炸瞬间一拍 | 35m | 吸引 6 秒 | 清一波但招来一波 |
| 照明弹 `ALDFlare::AttractPulse` | 燃烧期每 3 秒一拍（光引怪） | 夜 40m / 白天 15m | 约 45 秒 | 夜间照明为主、引怪为辅，白天打折 |
| **锈铃罐（本类）** | 落地后每 1.5 秒一拍（声引怪） | 32m（落地首拍 40m） | 12 秒 | 昼夜同效的持续声源，后到/新刷出的巡逻怪也会被下一拍勾走 |

典型打法：蹲伏（`ULDStealthComponent` 缩小视距）摸到怪群侧翼 →
把罐子扔到怪群另一侧 → 怪聚到罐边围观 → 玩家从空出来的路线走。
发条最后 2.5 秒铃声变疏变弱（脉冲间隔拉长至 1.8 倍、音量衰减），
是给玩家的「快哑了」提示；哑火后最后一拍吸引自然过期，怪再停留
约 2.5 秒才散回巡逻。

## 2. 引怪机制（复用现成接口，不新造 AI）

每拍 `RingPulse(RadiusScale)` 遍历 `ALDInfectedCharacter`，对半径内
（XY 平面 `Dist2D`）且控制器 `State == ELDInfectedState::Patrol` 的
感染者调现成接口：

```cpp
AI->AttractToLocation(Center, Config.AttractDurationPerPulseSeconds);
```

口径与手雷噪音/发电机噪音/照明弹完全一致：

- **追击/攻击态不打断**：`ALDInfectedAIController::Tick` 里玩家感知
  分支优先于吸引分支，贴脸追击者不会被铃声拐走。玩家须先拉开到
  脱战距离（昼视距 2200 / 夜视距 3200，另有 1.2 倍追击滞回，配合
  蹲伏感知倍率）再扔罐子才成立——这是刻意的玩法边界。
- 感染者走到罐子 150cm 外停步围观（控制器既有 `>150` 判定），
  **不会攻击/摧毁罐子**（AI 只认玩家为攻击目标），罐子靠发条
  走完自行哑火。将来若要做「怪砸罐子」需改 AI，本批不做。
- 池中隐藏的感染者跳过；感知仍是纯距离球、无视线判定，隔墙
  同样听得见（与既有 AI 同模型，不在本批改平衡模型）。
- 夜里视距 3200 与铃声半径 3200 同界：夜扔罐子前先确认自己不在
  怪视距里，否则怪先追人、不理罐子。

## 3. 数值（`FLDNoiseDecoyConfig`，蓝图子类可改）

| 字段 | 默认 | 说明 |
|---|---|---|
| `ThrowSpeed` | 1350 cm/s | 比燃烧瓶 1500 略慢（铁罐沉），平视上抛约飞 10~15m |
| `GravityScale` | 1.0 | 全量重力真抛物线 |
| `MaxFlightSeconds` | 4 s | 飞行超时在当前位置落地开响兜底 |
| `RingDurationSeconds` | 12 s | 持续发声总时长 |
| `WindDownSeconds` | 2.5 s | 发条渐弱段（脉冲变疏、抖动/音量衰减） |
| `NoiseRadius` | 3200 cm | 铃声吸引半径，昼夜同效 |
| `LandingClatterRadiusMultiplier` | 1.25 | 落地首拍半径倍率（40m），之后回常态 |
| `PulseIntervalSeconds` | 1.5 s | 引怪脉冲间隔（渐弱段拉长至 1.8 倍） |
| `AttractDurationPerPulseSeconds` | 2.5 s | 单拍吸引时长，须大于脉冲间隔 |
| `ThrowCooldownSeconds` | 2 s | **建议值**，本类不强制，父级入口读 |
| `MaxActiveDecoys` | 2 罐 | **建议值**，本类不强制，父级入口读 |
| `RingLoopVolume` | 0.7 | 铃声循环基准音量（再乘距离衰减与主×音效组） |
| `RingLoopFullVolumeDistance` / `RingLoopMaxAudibleDistance` | 800 / 4000 cm | 满音量 / 停播距离（40m 略超吸引半径，半径外也听得见） |

## 4. 手机性能口径

- **无 Tick**：`PrimaryActorTick.bCanEverTick=false`，全程定时器步进
  （飞行 30Hz 抛物线+线段扫掠，落地 10Hz 抖动/声波环/音量/脉冲
  计时），池中零 Tick 零定时器。对象池 `Acquire` 的
  `SetActorTickEnabled(true)` 点不亮它（同 `ALDFlare`）。
- 引怪遍历只在脉冲瞬间（1.5 秒一次），复用成员数组
  `ScratchInfected`（容量保留，脉冲路径不反复分配）；无动态分配
  热路径（10Hz 拍内只有算术与组件属性写入）。
- 表现件 6 个基础形（罐身/盖/双铃/发条钥匙/声波环）全部
  `NoCollision`、`CastShadow=false`、**无光源**（铃声罐不发光）；
  声波环流畅档/热降级直接不画（读 `ULDQualitySettings`，静默
  降级不弹窗，只缩表现不动半径/时长）。默认均衡档（约
  1920×864~2218×1024 动态、阴影 2048、目标 60 帧不烫）新增
  负载 = 6 件 + 10Hz 定时器 + 每 1.5 秒一次遍历；极致档
  （原生 2772×1280）同均衡，不为罐子加件/开阴影。
- 对象池适配现成 `ALDObjectPool`（Acquire/Release 按类分桶）；
  无池兜底直接 Spawn/Destroy。哑火/`SilenceNow`/EndPlay 均注销
  铃声登记，不留幽灵声。
- 铃声循环同时最多 2 罐出声（最近两罐，登记表排名在 10Hz 拍内
  算，同照明弹燃烧循环口径）；超距/排名外停播省声道。
- 存档：不进存档、不升存档版本。消耗品随背包格存档，在场罐子
  为瞬态（读档后消失，同照明弹/投掷物）。

## 5. 集成点（2027-01-01 集成批已逐项落地，以下为落地口径）

### 5.1 物品登记（`Systems/LDItemTypes.cpp` 默认表）

`ItemId` 唯一口径 `ALDNoiseDecoy::ItemId()` = `"NoiseDecoy"`，与
投掷物/照明弹同为 Misc（不走快捷栏直接使用，投掷走战斗组件扣物）：

```cpp
M.Add(TEXT("NoiseDecoy"), MakeDef(TEXT("NoiseDecoy"), TEXT("锈铃罐"), ELDItemCategory::Misc, 10, 0.4f));
```

图标 `T_Icon_NoiseDecoy` 走 `generate_item_icons.py` 补齐并同步三处
清单（同 Molotov/PipeBomb/Flare 集成批口径）；未导入资产时走
`ResolveIcon` 色块回退，不阻塞功能集成。

### 5.2 配方（`Systems/LDCraftingComponent.cpp` 默认表）

建议：废铁缠罐+纤维绑铃，随身可做、一次 2 罐——便宜的战术消耗品
才有人愿意扔，材料与护甲/建造抢废铁形成取舍（材料 Id 均已核实
在默认物品表：`Scrap`/`Fiber`）：

```cpp
Add(TEXT("NoiseDecoy"), TEXT("锈铃罐"), FLDItemAmount(TEXT("NoiseDecoy"), 2),
    { FLDItemAmount(TEXT("Scrap"), 2), FLDItemAmount(TEXT("Fiber"), 1) }, 6.f);
```

### 5.3 主角如何投掷（`Combat/LDCombatComponent` 新增入口）

照 `TryThrowThrowable`/`TryLaunchFlare` 口径新增
`TryThrowNoiseDecoy()`，并配套 `GetNoiseDecoyCount()` /
`GetNoiseDecoyCooldownRemaining()` / `GetActiveNoiseDecoyCount()`
供 HUD。关键顺序：**生成成功才扣物，扣物失败回收罐子不白扔**
（所以走 Acquire+`BeginThrow` 两段式，不要用静态 `ThrowDecoy`
一把梭——静态口在扣物前就已出手，扣物失败只能 `SilenceNow`
回收且已播出手声）：

```cpp
// 头文件新增（照 Flare 段落式）：
//   float NoiseDecoyCooldownSeconds = 2.f;          // 或读 Config 建议值
//   int32 MaxActiveNoiseDecoys = 2;
//   TSubclassOf<ALDNoiseDecoy> NoiseDecoyClass;     // 蓝图子类可换外观
//   float LastNoiseDecoyTime = -100.f;
//   TArray<TWeakObjectPtr<ALDNoiseDecoy>> ActiveNoiseDecoys;

bool ULDCombatComponent::TryThrowNoiseDecoy()
{
    AActor* OwnerActor = GetOwner();
    if (!OwnerActor || !GetWorld()) return false;
    if (GetNoiseDecoyCooldownRemaining() > 0.f) return false;

    ULDInventoryComponent* Inventory =
        OwnerActor->FindComponentByClass<ULDInventoryComponent>();
    if (!Inventory || Inventory->CountItem(ALDNoiseDecoy::ItemId()) <= 0) return false;

    // 在场上限：先清失效/已哑火弱引用再计数（IsActive 含飞行段，
    // 飞行中的罐子也占名额，防连扔三罐在空中）
    ActiveNoiseDecoys.RemoveAll([](const TWeakObjectPtr<ALDNoiseDecoy>& Weak) {
        const ALDNoiseDecoy* D = Weak.Get();
        return !D || !D->IsActive();
    });
    if (GetActiveNoiseDecoyCount() >= FMath::Max(1, MaxActiveNoiseDecoys)) return false;

    // 瞄准：相机前向不走瞄准辅助 + 上抛角（复用 ThrowUpAngleDegrees
    // 同一抬角逻辑，照 TryThrowThrowable 段落抄）
    FVector Direction = /* 相机前向，抬 ThrowUpAngleDegrees */;
    const FVector SpawnLocation = /* 身前上方，同投掷物 */;
    const FVector Velocity = Direction * FLDNoiseDecoyConfig().ThrowSpeed;

    TSubclassOf<ALDNoiseDecoy> SpawnClass = NoiseDecoyClass
        ? NoiseDecoyClass : TSubclassOf<ALDNoiseDecoy>(ALDNoiseDecoy::StaticClass());
    ALDNoiseDecoy* Decoy = ObjectPool
        ? Cast<ALDNoiseDecoy>(ObjectPool->Acquire(SpawnClass,
              FTransform(FRotator::ZeroRotator, SpawnLocation)))
        : GetWorld()->SpawnActor<ALDNoiseDecoy>(SpawnClass,
              FTransform(FRotator::ZeroRotator, SpawnLocation));
    if (!Decoy) return false; // 生成失败不扣物

    if (!Inventory->RemoveItem(ALDNoiseDecoy::ItemId(), 1))
    {
        if (ObjectPool) ObjectPool->Release(Decoy);
        else Decoy->Destroy();
        return false; // 扣物失败回收，不进冷却
    }

    ActiveNoiseDecoys.Add(Decoy);
    LastNoiseDecoyTime = GetWorld()->GetTimeSeconds();
    Decoy->BeginThrow(Velocity, OwnerActor, ObjectPool);
    return true;
}
```

键鼠绑定建议 `V`（已核 `LDPlayerCharacter.cpp` 现占用键无 V；
G/H 投掷物、T 照明弹），走主角输入线与触屏钮同一入口；手柄无
空闲肩键（同投掷物口径）暂不绑。

### 5.4 HUD 按钮（`UI/LDTouchHUDWidget`，照照明弹钮）

- 战斗区常驻（右下战斗簇疾跑钮正上方一格、与切枪钮同行，
  **不进侧边收纳盒**，战斗按钮常驻口径；次级钮列已排满到
  攀爬、再往上出屏，故落战斗簇右上空格）：点按调
  `TryThrowNoiseDecoy()`，骑乘禁投对齐投掷钮。
- 钮面显示背包计数 `GetNoiseDecoyCount()`，绑 `OnInventoryChanged`
  刷新不轮询（照 `RefreshFlareButton`）；无物/冷却中/在场达上限
  置灰但不隐藏，冷却罩读 `GetNoiseDecoyCooldownRemaining()`。
- 失败反馈照 `TryLaunchFlareFromHUD` 判定顺序分文案（无物/冷却/
  已达上限），Toast 不弹窗打扰。
- 可选增强：绑 `OnDecoyLanded`/`OnRingPulse` 在罐子落点闪一个
  铃铛标记（`GetLastPulseAttractedCount()` 显示本拍引到几只），
  `OnDecoySilenced` 撤标记。注意委托在池复用时仍挂在同一罐子
  上，绑一次用 `AddUniqueDynamic` 防重复（同照明弹口径）。

### 5.5 音频资产（约定路径，缺失静默、不阻塞集成）

| 资产 | 约定路径 | 说明 |
|---|---|---|
| 铃声循环 | `/Game/Audio/Ambient/SC_NoiseDecoyRingLoop` | ✅ 已落盘：自制程序化 3.0s 无缝循环（双铃 11 击/秒+碎玻璃+齿轮底噪，RMS -18dBFS），Ambient/ 导入开 Looping；Catalog 槽 `NoiseDecoyRingLoop` 预加载，罐子自带组件播（最近 2 罐/热降级 1 罐/切后台暂停），生成脚本 `Tools/generate_bell_sfx.py`、授权登记 `Content/Audio/LICENSES/SC_BellSFX_SelfMade.txt` |
| 落地哐啷 | `/Game/Audio/SFX/SC_NoiseDecoyClatter` | ✅ 已落盘：自制程序化 0.85s 铁罐哐啷+弹跳+碎玻璃，Catalog 槽 `NoiseDecoyClatter`，经 `PlayNoiseDecoyClatter`（Generic 30m、节流键 `LD_NoiseDecoyClatter`、音量 0.9） |
| 出手破空 | 复用 `ULDAudioManager::PlayThrowWhoosh` | 已接线，无需新资产 |

Catalog 槽位已开（`NoiseDecoyRingLoop`，Catalog 现 26 槽）供
预加载与统一登记，播放仍由本类自带组件管（发条渐弱包络与
10Hz 音量平滑在本类内，迁管理器 Register 接口收益不大，
同照明弹燃烧循环口径）；资产经管理器 `ResolveSoundAsync`
异步取，不再 LoadSynchronous。选循环而非每拍触发一次性声：
单声道持续解码更省电且音量连续跟随距离/渐弱。

## 6. 关键接口签名

```cpp
static FName ALDNoiseDecoy::ItemId();  // "NoiseDecoy"

static ALDNoiseDecoy* ALDNoiseDecoy::ThrowDecoy(
    UObject* WorldContextObject, const FVector& StartLocation,
    const FVector& Velocity, AActor* InThrower = nullptr,
    ALDObjectPool* InPool = nullptr);   // 零初速/生成失败返回 nullptr

void ALDNoiseDecoy::BeginThrow(const FVector& Velocity,
    AActor* InThrower, ALDObjectPool* InPool);
void ALDNoiseDecoy::BeginRingingInPlace(AActor* InOwner,
    ALDObjectPool* InPool);             // 原地开响（预置/放下/陷阱联动）
void ALDNoiseDecoy::SilenceNow();       // 提前哑火回收（已引怪不撤销）

bool  ALDNoiseDecoy::IsActive() const;  // 飞行或发声（上限计数）
bool  ALDNoiseDecoy::IsRinging() const; // 已落地发声
float ALDNoiseDecoy::GetRemainingRingSeconds() const;
int32 ALDNoiseDecoy::GetLastPulseAttractedCount() const;

// 委托：OnDecoyThrown / OnDecoyLanded / OnDecoySilenced
//       (FOnLDNoiseDecoyEvent, 参数 Decoy)
//       OnRingPulse (FOnLDNoiseDecoyPulse, 参数 Decoy + 本拍引到数)
// 原地开响也广播 OnDecoyLanded（语义为「开始发声」）。
```

## 7. 未验证项（真机/首次编译时核）

- 未编译验证：本机无 UE5，头文件引用（`World/LDNoiseDecoy.h` 路径
  口径同 `Combat/LDThrowable.h`）、委托、软引用资产路径均待首次
  云构建/本地 UE 编译确认。
- 数值骨架待真机回校：12 秒/32m 是否够怪走拢又不钉死一片、初速
  1350 落点距离、冷却 2 秒/上限 2 罐、铃声音量与衰减距离。
- 声波环件随 Actor 侧躺倾斜（环面斜贴地面非严格水平），真机看
  效果决定是否改世界对齐。
- 落地姿势固定侧躺 Pitch 82，斜坡/屋顶落点可能悬空或半埋
  （落点只抬高 11cm，未做地面法线对齐，同投掷物焦痕口径）。
- 铃声循环/哐啷资产已程序化自制落盘并接 Catalog（§5.5），
  但未在 UE 编辑器导入/试听（本机无 UE）：铃声穿透环境声的
  音量、循环接缝听感、热降级只出声 1 罐与切后台暂停/恢复，
  待首次 PIE + 真机验收，不要声称已在真机听到。
- 感染者围观不砸罐子是既有 AI 边界（§2），若真机手玩觉得怪
  聚堆后太呆，再议 AI 侧加「攻击噪音源」分支，不在本类硬凑。

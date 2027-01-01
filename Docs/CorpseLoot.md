# 感染者尸体搜刮（2027-01-01）

实现全部在 `Source/LastDawn/LDInfectedCharacter.h/.cpp`，无新类、无 Tick
（窗口超时一次性定时器）、不进存档（尸体是临时状态，读档不恢复感染者
个体，与既有口径一致）。⚠️ 本机无 UE，未编译验证。

## 玩法口径

- 死亡即开窗：生存组件 `OnDeath` 时按种类掷一份尸体战利品，
  `CorpseLootWindowSeconds=45` 秒内可搜刮。与受击组件死亡地面掉落
  （`SpawnLoot`）并存，尸体数值刻意更小（地面掉落是击杀奖励，搜刮是
  走近尸体的额外收益）。NPC/环境击杀的尸体同样可搜。
- 即时搜刮、不读条：触屏战斗流无读条 UI/打断规则，窗口本身限时；
  走近（`CorpseLootInteractRange=300cm`）按交互一次拿走装得下的部分。
- 搜刮一次不可重复：全部拿走后关窗，`Interact` 恒 false、提示
  「尸体已被搜刮」。满包时剩余留在尸体里、可腾包后再交互拿剩余
  （不算重复搜刮，满包不吞物）；不走 `GrantItems` 溢出暂存。
- 超时自动清理：45 秒到时剩余物资消失、提示「尸体已腐烂，无法搜刮」；
  本类不自行回池/隐藏（防与对象池双重 Release），回收归刷怪方。
- 全掷空不开窗（提示「尸体上没什么可搜刮的」），回收方无需延长停留。
  保底：全掷空时 60% 给纤维 1–2。
- 死亡时胶囊切 QueryOnly 只挡 Visibility：Interact 射线仍命中、玩家
  可走过尸体；移动禁用、精英发光眼熄灭。新一条命（健康重置/池复用
  重置/存活挨打兜底）恢复 Pawn 碰撞配置与 Walking 并清全部尸体状态。

## 战利品表（概率 / 数量，难度产量倍率同地面掉落）

| 种类 | 条目 |
|---|---|
| 普通 | 纤维 55% 1–2、废铁 35% 1–2、旧世币 25% 1–2、绷带 12% 1 |
| 疾跑者 | 纤维 50% 1–3、食料 30% 1、9mm 弹 20% 2–5、旧世币 30% 1–3 |
| 坦克 | 废铁 80% 2–5、骨头 50% 1–2、12 号霰弹 30% 2–4、绷带 25% 1、旧世币 40% 2–4 |
| 喷吐者 | 草药 60% 1–3、抗感染血清 15% 1、纤维 40% 1–2 |
| 夜行者 | 旧世币 55% 2–5、5.56 弹 30% 3–6、草药 35% 1–2、绷带 20% 1 |
| Boss | 废铁 100% 6–10、旧世币 100% 5–10、5.56 弹 80% 8–15、抗感染血清 60% 1、绷带 80% 2–3 |

精英加成（已有 `bIsElite` 标记）：每条概率 +20 个百分点（封顶 100%）、
数量向上取整 ×1.5；不另加保底条目（精英地面掉落已有废铁/旧世币两条）。

## 集成待办（✅ 2027-01-01 集成批已接通：主角 Interact 死亡感染者分支 + HandleCorpseLootRequested、夜袭/刷怪导演超时与距离回收查 IsCorpseLootable 推迟；HUD 准星提示未接——既有 HUD 无交互提示标签机制，低成本接入不成立，靠交互失败 Toast 报状态，待真机看手感再定）

### 1. 回收方与 45 秒窗口对齐（必须，否则窗口形同虚设）

现状：夜袭 `ALDNightRaidManager::CorpseLingerSeconds=4` 秒、刷怪导演
`ALDSpawnDirector::CorpseLingerSeconds=20` 秒就回池，尸体先消失。
二选一：

- 简单版：两处 `CorpseLingerSeconds` 改 45。波次/据点清剿计数死亡时
  已扣除（夜袭 `AliveCount`、据点存活重数），延长停留不软锁推进，
  只占池名额（刷怪导演 Active 名额、夜袭池容量）。
- 精细版（推荐）：回收判定前查尸体是否还可搜刮，还可搜则推迟到窗口
  结束；已搜空/掷空的尸体按原 4/20 秒回收，池名额占用最小：

```cpp
// 夜袭 CheckAliveAndCorpses / 导演 PruneAndRecycle 回收分支前
if (ALDInfectedCharacter* Infected = Cast<ALDInfectedCharacter>(Actor))
{
    if (Infected->IsCorpseLootable())
    {
        continue; // 窗口内且还有物资：推迟回收（下拍再查）
    }
}
```

注意导演还有距离回收分支（`DespawnDistance`）：远处尸体会在窗口内被
距离回收。玩家已远离时无所谓；想保留「回去还能搜」就在距离分支前
同样加上面守卫（窗口最长 45 秒，不会长期占名额）。
夜袭 `EndRaid` 全量回池不变（天亮退潮尸体一并清，属预期）。

### 2. 主角 Interact 分支（`LDPlayerCharacter.cpp` 射线循环内）

放在 NPC 分支之后、采集物兜底之前。存活感染者不处理、继续看其后
对象（口径同 NPC 尸体 `continue`）；死亡感染者命中即处理、不回落
采集其后采集物：

```cpp
if (ALDInfectedCharacter* Infected = Cast<ALDInfectedCharacter>(HitActor))
{
    if (Infected->Survival && Infected->Survival->IsAlive()) continue;
    Infected->OnCorpseLootRequested.AddUniqueDynamic(
        this, &ALDPlayerCharacter::HandleCorpseLootRequested);
    if (!Infected->Interact(this))
    {
        ShowMotorcycleActionFeedback(
            Infected->GetCorpseLootPrompt().ToString(), true);
    }
    return;
}
```

头文件加声明（与 `HandleScavengeRequested` 并列）：

```cpp
UFUNCTION() void HandleCorpseLootRequested(ALDInfectedCharacter* Corpse, AActor* Interactor);
```

处理函数照抄 `HandleScavengeRequested`，只换三处：`Point`→`Corpse`、
`GetRemainingLoot()`→`GetRemainingCorpseLoot()`、
`ConsumeLoot`→`ConsumeCorpseLoot`，文案「搜刮尸体：…」/满包
「背包已满，尸体上的物资原样保留，腾出空间再来」。逐项
`CapacityFor`→`AddItem`→按实际入包数 `ConsumeCorpseLoot`，
满包剩余留尸体不吞。`LDPlayerCharacter.cpp` 已 include
`LDInfectedCharacter.h`，无需加 include。

近距兜底（球形重叠）暂不含尸体：尸体胶囊对 Pawn 通道 Ignore，
重叠扫不到，只能射线命中。若真机触屏瞄尸体费劲，再把尸体胶囊
Pawn 通道改 Overlap 并把尸体加进近距兜底候选（改
`BeginCorpseLootWindow` 一行 + 主角兜底分支）。

### 3. HUD 提示（可选）

交互提示刷新处对射线命中的死亡感染者显示 `GetCorpseLootPrompt()`
（「搜刮感染者尸体」/精英/Boss 变体）；或绑 `OnCorpseLootChanged`
刷新标记。无提示也能搜，只是玩家不知道尸体可搜——建议至少接提示。

## 未验项

未编译（本机无 UE5.5）；死亡动画与胶囊 QueryOnly 的视觉对齐、45 秒
窗口与夜袭池容量在真机同屏上限下的名额占用、触屏射线瞄尸体手感，
均待首次云构建后 REDMI 实测。数值骨架值待手玩调。

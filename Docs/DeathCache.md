# 玩家死亡遗物包系统（DeathCache）

2027-01-01 遗物包线交付。代码：`Source/LastDawn/World/LDDeathCache.h/.cpp`
（`ALDDeathCache` Actor 本体 + `FLDDeathCacheSaveData` 存档结构 +
`FLDDeathCacheMarker` 标记结构）。**未编译、未真机验**（本机无 UE5），
数值全是骨架值待真机手玩调。**✅ 集成批已接通**（2027-01-01）：
死亡生成（主角 OnDeath 抽空背包全部格子+溢出暂存、快捷栏绑定
同步清理，已穿护甲/手持武器不掉）、Interact 射线+近距兜底分支、
指南针方向点/小地图 DeathCache 标记（节流查询）、HUD 三静态
事件 Toast（Normal）、存档升 v26（WorldData.DeathCache 单字段，
旧档 <26 整段跳过不重置活包，新游戏清会话包）。下文「集成接线
步骤」为实际落点记录。

## 玩法定位

- 玩家死亡时背包物品掉在死亡点成**遗物包**，营地重生后跑回去
  一键回收；超时未回收整包消失。对标《明日之后》死亡掉落找回，
  只借玩法不抄素材。
- **同时只保留最新 1 个**：新包生成时旧包内容**合并进新包**
  （普通堆叠按 `MaxStack` 压缩、带耐久件逐件保留），旧包 Actor
  移除并广播合并事件。选合并而非销毁旧包，是防「连死两次东西
  全没」的吞物感；代价是整包按新包寿命重新计时（单机生存向
  宽容）。若以后想改硬核口径（旧包直接过期消失），改
  `RegisterAsActiveCache` 一处即可，事件口已留好。
- 满包/超重回收时装不下的剩余**留在包内不吞物**（与地面掉落物、
  储物箱同硬口径），腾出负重再跑一趟即可；包寿命照常倒数。
- 掉什么/留什么（任务物品是否掉、装备是否掉、是否按比例掉）
  是死亡结算规则，归集成方；本类只管装包、回收、过期、标记。

## 数值表（骨架值）

| 项 | 值 | 备注 |
|---|---|---|
| 存在时限 `LifetimeSeconds` | 2400 秒 | = 2 个游戏日（`DayLengthSeconds` 默认 1200 秒/日）；想要更紧配 1800 |
| 交互距离 `InteractRange` | 350 cm | 与主角 `InteractRange`、储物箱对齐 |
| 视觉裁剪 `CullDistanceCm` | 6000 cm（60 m） | 超出不绘制，找包靠指南针/小地图标记 |
| 包体占位 | 压扁球约 90×70×55 cm + 翻盖 + 绑带 + 160 cm 标记杆小旗 | 基础形拼装，灰黄低饱和 + 暗橙旗（暖色锚点），非白膜 |
| 碰撞 | HitBox 只挡 Visibility | 不挡 Pawn 不挡路、不挡战斗射线（不是掩体） |
| 阴影 | 全关 | 默认均衡档阴影预算不占 |
| 常驻负载 | 无 Tick + 1 个过期单发定时器 + 5 个基础形件 | 同时最多 1 个在场 |

画质三档口径：本系统三档无差别（无阴影、无光源、无逐帧动画），
流畅档（约 1600×720）/均衡档默认（约 1920×864~2218×1024 动态、
阴影 2048、目标 60 帧不烫）/极致档（原生 2772×1280）都只是
5 个低模基础形件，60 m 外裁剪；热降级无关项未加（无可降项）。

## 关键 API

```cpp
// 生成（死亡结算调用）：空清单返回 nullptr 不生成空包
static ALDDeathCache* ALDDeathCache::SpawnDeathCache(
    UObject* WorldContext, const FVector& Location,
    const TArray<FLDItemStack>& Items, ALDObjectPool* InPool = nullptr);

// 唯一遗物包登记口
static ALDDeathCache* ALDDeathCache::GetActiveCache();
static bool ALDDeathCache::HasActiveCache();

// 标记查询（指南针/小地图节流调用，无包返回 false）
static bool ALDDeathCache::GetActiveMarkerInfo(
    const FVector& FromLocation, FLDDeathCacheMarker& OutMarker);
// OutMarker: bValid / Location / DistanceCm / RemainingSeconds /
//            ItemKindCount / TotalItemCount / Label（「遗物包 · 12 件」）

// 交互/回收
bool Interact(AActor* Interactor);              // 距离内一键回收进交互者背包
FLDDeathCacheRecoverResult RecoverAll(ULDInventoryComponent* Inventory);
FText GetInteractPrompt() const;                // 「回收遗物包（12 件 · 还剩 38 分钟）」
static FText FormatRemainingTime(float Seconds);

// 存档（未集成，见下）
FLDDeathCacheSaveData ExportState() const;
bool ImportState(const FLDDeathCacheSaveData& Data, ALDObjectPool* InPool = nullptr);
```

内容类型复用现有 `FLDItemStack`（`Systems/LDItemTypes.h`：
`ItemId` + `Count` + 单件 `Durability`，`Durability<0` 无耐久概念、
`>=0` 带耐久单件恒 1 件）。回收时普通堆叠走背包 `AddItem`
（返回剩余数、部分入包），带耐久件走 `AddItemWithDurability`
（整件进或整件留、耐久原样保留）。

事件委托：

| 事件 | 类型 | 时机 |
|---|---|---|
| `ALDDeathCache::OnCacheSpawned()` | 静态原生多播 `(ALDDeathCache*)` | 装包登记成功（HUD 出「遗物已掉落在死亡地点」Toast） |
| `ALDDeathCache::OnCacheMergedIntoNew()` | 静态原生多播 `(ALDDeathCache*, int32 合并种类数)` | 旧包内容合并进新包 |
| `ALDDeathCache::OnCacheExpired()` | 静态原生多播 `(ALDDeathCache*, const TArray<FLDItemStack>& 丢失内容)` | 超时消失（HUD 出「遗物包已消失」） |
| `OnDeathCacheRecovered` | 实例动态多播 `(Cache, 回收件数, 剩余种类数)` | 每次回收有件进包（部分/全部都发） |
| `OnDeathCacheExpired` | 实例动态多播 `(Cache, 丢失内容)` | 超时消失（与静态版同发） |

注意：全部回收/过期后 Actor 随即回池或销毁，监听方不要缓存
指针；结果走 `RecoverAll` 返回值拷贝。

装包规整口径（`InitializeCache` 内做，集成方传原始背包格子即可）：
去空格；带耐久件 `Count` 钳 1、多出件数转普通堆叠（防耐久复制）；
耐久恰为 0 的已损坏件丢弃并打 Warning 日志（背包拒绝入包、留包
永远回收不了）；普通堆叠按物品表 `MaxStack` 压缩；未知物品
（物品表无定义）原样保留、回收时背包拒绝留包，不在装包阶段吞掉。

## 集成接线步骤（✅ 已按此接通）

1. **死亡时生成**：在主角/GameMode 死亡结算处（生存组件
   `OnDeath` 链、重生传送之前）收集要掉落的背包格子
   （`ULDInventoryComponent::GetSlots()` 过滤空格，按掉落规则
   决定任务物品/装备去留），调
   `ALDDeathCache::SpawnDeathCache(this, DeathLocation, Items, Pool)`
   放在死亡点，随后清空背包对应格子。生成返回 `nullptr` =
   无可掉物品，正常重生即可。对象池传现有 `ALDObjectPool`
   （无池传 `nullptr` 走直接 Spawn/Destroy）。
2. **回收**：主角 `Interact()` 射线分支在储物箱分支旁加
   `Cast<ALDDeathCache>` 分支调 `Cache->Interact(this)` 并 return
   不回落采集；返回 `false` 时（满包一件装不下）给「背包已满」
   反馈。HUD 交互提示用 `GetInteractPrompt()`。若交互系统走
   距离判定而非射线，距离内直接调 `RecoverAll(Inventory)` 亦可。
3. **标记**：指南针/小地图在既有节流刷新里调
   `GetActiveMarkerInfo(PlayerLocation, Marker)`，`bValid` 时画
   标记（`Label` + 距离米数 `DistanceCm/100` + 可选剩余时长
   `FormatRemainingTime(RemainingSeconds)`）。小地图标记种类
   需在 `LDMinimapWidget` 的 `EMarkerKind` 加 `DeathCache` 一项
   （本批未动 UI）。HUD 初始化时绑三个静态事件出 Toast：
   生成「你的遗物掉落在死亡地点，2 天内找回」、合并「旧遗物
   已并入新的遗物包」、过期「遗物包已消失」。
4. **存档升版**（✅ 已升 `CurrentSaveVersion = 26`）：
   - `FLDWorldSaveData` 加单个字段
     `UPROPERTY() FLDDeathCacheSaveData DeathCache;`
     （同时只保留 1 个，不用数组；include `World/LDDeathCache.h`）。
   - 存档收集：`ALDDeathCache::GetActiveCache()` 非空则
     `ExportState()` 写入，无包写默认（`bHasCache=false`）。
   - 读档恢复：`DeathCache.bHasCache` 为真时 Spawn 一个
     `ALDDeathCache` 后 `ImportState(DeathCache, Pool)`，
     返回 `false` 则销毁该 Actor。恢复时机在玩家 Pawn 就绪后
     即可，无顺序依赖。
   - 迁移注释：v25→v26 旧档无此字段反序列化为默认
     `bHasCache=false`，不生成遗物包，行为与现在一致。
   - 结构自身版本 `StructVersion`（当前 1）与全局存档版本分开：
     将来本结构加字段只升它，`ImportState` 已做 `<=0` 按 v1 读、
     `>1` 降级读已知字段并 Warning。
   - 寿命口径：存「剩余秒数」，离线/切后台不扣遗物包寿命
     （手机切后台被杀常态，扣离线时长等于惩罚玩家）。
   - 小注：`ImportState` 内部走 `InitializeCache` 会 `MarkDirty`
     合并一次自动存（无副作用）；若集成方要求读档零标脏，
     可在读档完成后清脏，或给 `InitializeCache` 加参数——本批
     按储物箱「接入前 MarkDirty 无副作用」口径保留。

## 真机待验项

- [ ] 首次编译通过（UHT 委托/结构体反射、`SetCullDistance` 等
      API 以 UE5 实际头文件为准，本机无 UE 未验）。
- [ ] 死亡生成位置：死在坡面/水边/建筑内时包体是否悬空或埋地
      （本批按死亡点原样放、包体底部略埋；是否要贴地 Trace
      由集成后真机截图定）。
- [ ] 占位视觉横屏截图：包体/翻盖/绑带/杆旗比例与灰黄染色在
      默认均衡档是否可辨认、非白膜；60 m 裁剪是否够用。
- [ ] Interact 射线命中 HitBox 的手感（触摸交互钮触发距离
      350 cm 是否顺手，须真实触摸验，不能只靠桌面探针）。
- [ ] 满包部分回收→腾负重再回收、带耐久护甲回收耐久不重置、
      连死两次合并、过期 Toast、读档恢复剩余时长——集成后
      逐条真机流程验。
- [ ] 2400 秒寿命与跑尸距离是否匹配（地图尺度下 2 个游戏日
      是否过宽/过紧），骨架值待手玩回校。

# 酸雨事件系统（LDAcidRainComponent）

2027-01-01 新增。只挂主角的玩家组件：低频天气事件，露天淋酸雨腐蚀
护甲耐久、宽限期后缓慢扣皮肤血，避雨（屋檐/室内）全停；酸雨期间及
雨停后一段时间内露天雨水/收集雨水变酸不可直接饮用。
**未编译验证**（本机无 UE 环境），数值均为骨架值待真机手玩回校。
**已集成**（2027-01-01 集成批）：主角构造挂载、HUD 小字（湿身小字
下方一行，`GetStatusHintText` 空文本隐藏）+ `OnAcidRainMessage` 转
Toast、天气系统触发调度（白天自然转入普通雨时 20% 掷酸雨、每游戏日
至多一场、提前 45s 预告、时长 240s 且保证入夜前结束、血月日不触发，
`ForceWeather` 手动切雨不掷）、雨水收集器取水查 `IsRainWaterSafe`
（酸雨期浑水仍可取但 Toast 明示须净水器过滤或篝火烧开去酸、不可直饮）。
**视觉/音效已接**（2027-01-01 酸雨视觉/音效批）：雾染黄绿灰+雨丝
染色强制显示（`LDWeatherVisuals` 自查主角酸雨状态，见下「视觉与
音效」）、酸雨环境循环音顶替普通雨层（`LDAudioManager`
`SetAcidRainAmbient`，GameMode 1s 节拍同步）。未接：地面腐蚀
水洼反光、环境光染色（理由见下）。

## 实查结论（新增前既有实现）

| 系统 | 既有口径 | 本组件如何复用 |
|---|---|---|
| `Systems/LDEquipmentComponent` | 三槽护甲 Head/Body/Legs；`DamageArmorSlot(Slot, Amount)` 环境损耗入口，耗尽自动卸下广播 `OnArmorBroken`；`FindArmorDef` 查单件 `RadiationProtection`（防辐射服 HazmatSuit=0.65，其余 0） | 腐蚀直接走 `DamageArmorSlot` 不另记账；密封防护借 `RadiationProtection` 折算皮肤/自身腐蚀 |
| `LDSurvivalComponent` | 生命 0~100；扣血唯一入口 `ApplyDamageFromSource(Amount, bAudibleHurt, Source, Detail)`，来源枚举 `ELDDamageSource` 含 `Environment` | 皮肤腐蚀走 `Environment` + 明细「酸雨腐蚀」、`bAudibleHurt=false`（持续掉血不播受伤音/震屏，同感染/伤势 DoT） |
| `Systems/LDWetnessComponent` | 湿身值 `Wetness01` 0~1 只读查询；避雨判定为头顶 +220~+1500cm、`ECC_WorldStatic` 射线（同 `LDWeatherVisuals`），但其 `IsShelteredFromRain` 缓存只在下雨/湿身拍更新 | 只读 `GetWetness01()` 做湿身联动，不改湿身组件；避雨同参数自查射线（酸雨未必伴随普通雨，不读湿身缓存防陈旧），另留 `SetSheltered` 注入 |
| `World/LDWeatherSystem` | 天气状态机 Clear/Rain/Fog/DustStorm，雨持续 180~420s | 不改、不监听；酸雨是独立事件，由集成方调 `StartAcidRain` 触发，可与普通雨叠加 |
| `World/LDRainCollector` | 下雨蓄浑水 `DirtyWater`（本就不可直饮，须篝火烧开/净水器），取水经主角 `HandleRainCollectRequested` | 只提供 `IsRainWaterSafe()` 查询供取水/饮用处拦截，不改收集器与物品表 |

## 接口清单

事件入口（集成方调用，组件不自发触发）：

- `StartAcidRain(DurationSeconds)`：开始一场酸雨，`<=0` 用默认 240s，
  钳上限 900s。已在下时只延长剩余时长到 `max(剩余, 传入)` 并返回
  `false`（不重复广播、不重置暴露宽限）；新开始返回 `true`。
- `StopAcidRain()`：提前停雨，广播结束委托（`bEndedNaturally=false`）；
  没在下返回 `false` 无动作。
- `NotifyAcidRainApproaching(LeadSeconds)`：酸雨将至预告，只广播
  Toast 文案不改状态，建议触发前 30~60s 调，给玩家回营时间。

查询（HUD/收集器读，零成本）：

- `IsAcidRaining()` / `GetAcidRainRemainingSeconds()` /
  `GetAcidRainElapsedSeconds()`
- `IsExposedToAcidRain()`（酸雨中且未避雨）/ `IsSheltered()` /
  `GetExposureSeconds()` / `IsTakingSkinDamage()`（已过宽限正在扣血）
- `IsRainWaterSafe()`：酸雨中与雨停后 120s 内为 `false`（变酸），
  其余 `true`；`GetRainWaterUnsafeSecondsRemaining()` 给恢复倒计时。
- `GetStatusHintText()`：HUD 小字整句，无酸雨返回空文本（HUD 据此
  隐藏）：「酸雨 · 露天腐蚀中，找屋檐避雨」/「酸雨 · 皮肤腐蚀中，
  立刻找屋檐」/「酸雨 · 避雨中，别出去」。

避雨注入（可选）：`SetSheltered(bool)` 覆盖头顶射线结果直到
`ClearShelteredOverride()`；酸雨中注入立即刷新暴露状态并广播翻转。
集成方若有建筑体积等更准室内判定才用，默认不注入走射线。

委托（`BlueprintAssignable`）：

- `OnAcidRainStarted(DurationSeconds)`：视觉/音效/HUD 开始表现。
- `OnAcidRainEnded(ActualDurationSeconds, bEndedNaturally)`：雨停
  收尾（自然下完 `true`，被 `StopAcidRain` 提前停 `false`）。
- `OnExposureChanged(bExposed)`：露天/避雨翻转，开始与结束时也补发。
- `OnAcidRainMessage(Message)`：Toast 文案（将至/开始/腐蚀警告/
  雨停，每场腐蚀警告至多一次），集成层转既有
  `ULDToastWidget::ShowToast`（Normal，不弹窗）。

## 数值表

全部为 `EditAnywhere` 属性（`Systems/LDAcidRainComponent.h`），
真机回校改默认值或蓝图实例覆写。

| 参数 | 默认 | 推导 |
|---|---|---|
| 默认时长 `DefaultDurationSeconds` | 240s | 普通雨 180~420s 取中段偏短，低频事件不拖 |
| 时长上限 `MaxDurationSeconds` | 900s | 防误传超长把玩家锁屋里 |
| 护甲腐蚀 `ArmorCorrosionPerSec` | 0.04 点/s/件 | 2.4 点/分钟；240s 全程露天头部约蚀 9.6 点（护甲耐久量级 60~100），心疼不毁装 |
| 槽位系数 头/身/腿 | 1.0 / 0.75 / 0.5 | 雨从头顶落，头部全额 |
| 皮肤扣血 `SkinDamagePerSec` | 0.08 点/s | 4.8 点/分钟；满血硬扛整场约掉 18 点（扣宽限），疼到必须避雨、不秒杀 |
| 暴露宽限 `ExposureGraceSeconds` | 15s | 先 Toast 警告只蚀护甲，给找屋檐的反应时间 |
| 避雨暴露衰减 `ExposureDecayMultiplier` | ×2 | 躲 1s 抵露天 2s，短暂探头不吃满宽限 |
| 护甲皮肤减免上限 `ArmorSkinProtectionMax` | 0.75 | 按已装备槽数/3 线性：单件约减 25%、三件减 75%（皮肤扣血降到 0.02/s） |
| 密封折算 | 皮肤 ×(1−最高 `RadiationProtection`)；单件腐蚀 ×(1−0.5×该件值) | 防辐射服（0.65）皮肤腐蚀再打 35 折、自身少蚀约 32%，但不免蚀 |
| 湿身联动 `WetnessDamageBonusMax` | 湿透 +50% | 皮肤扣血 ×(1+0.5×`Wetness01`)，酸液附着湿衣服 |
| 雨水变酸冲刷期 `RainWaterUnsafeAfterSeconds` | 雨停后 120s | 径流冲刷完 `IsRainWaterSafe` 自动恢复 |

结算顺序（1Hz 一拍）：判避雨 → 露天则暴露计时累积、逐槽腐蚀护甲
→ 暴露超 15s 才扣皮肤血。避雨拍腐蚀与扣血全停、暴露计时 ×2 衰减。
死亡不结算（暴露清零），酸雨本身继续倒计时。

## 视觉与音效（2027-01-01 酸雨视觉/音效批）

### 视觉（World/LDWeatherVisuals，雾唯一写入方不变）

驱动：`ALDWeatherVisuals` 在既有 2s SlowPoll 里发现主角
`ULDAcidRainComponent` 并读 `IsAcidRaining()`（30Hz 更新运行中
顺带复查，雨停即时收尾），不新增定时器/Tick、不绑委托（主角
重生换组件自动重找）。强度 `AcidRainTint01` 向目标 0/1 指数
趋近（tau 5s，`AcidRainTransitionTauSeconds`）平滑淡入淡出，
结束自动恢复天气色/普通雨色；`GetAcidRainTint01()` 可读当前值。

| 表现 | 数值（EditAnywhere 可调） | 说明 |
|---|---|---|
| 雾色 | `AcidRainFogColor` (0.38,0.42,0.26) 黄绿灰，满强度混合比 `AcidRainFogBlend` 0.75 | 灰黄尘霾基调上偏绿，不做鲜艳毒绿；留 25% 天气色分辨雨/雾/沙尘。与血月染红同口径经本类唯一写雾：酸雨先混、血月后混（调度互斥白天/血月夜，万一同现血月色优先） |
| 雾量 | 密度地板 `AcidRainFogDensity` 0.014（普通雨 0.011），最大不透明度/起始距离按强度向恶劣天气值 0.97/600cm 靠拢（只升不降） | 天气已转晴而酸雨未停时雾不塌回尘霾基线 |
| 雨丝 | 复用既有雨丝 ISM 粒子（均衡档 320，预算走 `BudgetFor`），颜色普通雨 (0.62,0.70,0.78) → `AcidRainColor` (0.66,0.72,0.38) 黄绿，不透明度 0.34 → `AcidRainOpacity` 0.42，按有效强度混合写 MID | 酸雨期间强制显示雨丝（普通天气转晴/雾也不停，沙尘暴粒子让位）；避雨隐藏口径不变（进屋不下雨） |

档位/热降级缩放（静默、不弹窗）：染雾/染色有效强度流畅档 ×0.6、
均衡档 ×1、极致档 ×1.15（钳 1，手动档才成立）；热降级步数
1/2/3 再乘 0.85/0.7/0.55。粒子数另有既有缩放（流畅减半、极致
×1.6、热降级 ×0.75/0.5/0.3）。默认均衡档口径不变（约
1920×864~2218×1024 动态、近景 2K、阴影 2048、目标 60 帧不烫）：
新增负载仅雾参数混合 + 雨丝 MID 参数写入（变化超 0.01 才写），
无新粒子系统/光源/材质。

未做：地面腐蚀水洼反光（需地面高度与水面材质配合、收益低，
待地形/水洼系统立项再接）；环境光（SkyLight/DirectionalLight）
颜色不染——血月管理器是光色写入方，避免双写，雾色+雨丝已够
辨识。切后台隐藏粒子停更新、回前台对齐酸雨状态（既有口径）。

### 音效（Audio/LDAudioManager 酸雨层）

资产：`Content/Audio/Ambient/SC_AcidRainLoop.ogg`，自制程序化
（`Tools/generate_acid_rain_sfx.py` 可复现，参数/授权见
`Content/Audio/LICENSES/SC_AcidRainLoop_SelfMade.txt`）：8.00s
无缝循环、44100Hz 单声道、约 86.6KB、RMS -19dBFS、峰值
-5.8dBFS。构成：带通雨幕底（约 350~3600Hz+阵风调幅）+ 约 900
个雨滴敲击 + 腐蚀滋滋层（高频带通约 4800~10500Hz 低电平持续
+ 约 260 个微爆点，与普通雨的区分层）+ 约 26 个稀疏滴落。
Catalog 新增槽 `AcidRainLoop`（现 26 槽 = 环境循环 9 + SFX 14
+ UI 3），导入开 Looping 质量 40；`import_audio_assets.py`
CATALOG、`run_all_setup.py` EXPECTED_AUDIO（26 件）、
`preflight_project.py` EXPECTED_AUDIO_OGG（25 件 .ogg）已同步，
预加载目录已含本槽。

播放：`ULDAudioManager::SetAcidRainAmbient(bool)`，GameMode
既有 1s 节拍（`SyncAudioAmbient`）读主角酸雨状态、变化才调。
开始 2s 淡入（`AmbientFadeSeconds`）并顶替普通雨/沙尘天气层
（不双层叠雨声、循环声道数不变），结束淡出、天气层按当前天气
恢复；基准音量 0.85（普通雨 0.8，补偿滋滋层被掩蔽）归环境
音量组；2D 播放不做距离裁剪（同普通雨层：酸雨是全图事件、
避雨室内也听见闷雨声）；切后台暂停/回前台恢复同天气层，
资产未载完/缺失静默（载完回调补启）。

## 手机架构

无 Tick、无常驻定时器：非酸雨期间零负载（无心跳，雨水安全查询按
世界时间惰性推导）；酸雨进行中才跑 1Hz 定时器（1 次避雨射线 +
三槽耐久 + 一次扣血），雨停即停表。视觉/音效复用既有天气粒子/
雾与音频循环声道（见上），默认均衡档（约 1920×864~2218×1024
动态、60 帧不烫）新增负载可忽略，档位/热降级缩放见上。战斗
按钮/HUD 布局不碰；横屏全屏口径不受影响。

## 存档

不进存档、不升存档版本：酸雨是分钟级事件态，同湿身/餐食增益口径，
读档/重生当无酸雨、雨水安全随之恢复；护甲耐久与生命走既有存档
照常落盘，腐蚀结果不丢。若将来要「读档后酸雨续下」，需在存档类
加剩余时长字段并升版本，由主线统一排期，本组件不擅自升版。

## 集成点（2027-01-01 集成批已接，口径记录）

1. **挂载**：`ALDPlayerCharacter` 构造函数
   `CreateDefaultSubobject<ULDAcidRainComponent>(TEXT("AcidRain"))`
   （仿 Wetness 挂法），头文件加成员指针 + include。组件靠
   `FindComponentByClass` 懒找同体生存/装备/湿身组件，挂上即可，
   不需要额外接线。
2. **触发时机建议**：低频事件，建议挂在昼夜/天气侧的事件调度上，
   例如每游戏日小概率（如 15%~25%）、或连续下雨后小概率转酸雨、
   或剧情节点定点触发；触发前 30~60s 先调
   `NotifyAcidRainApproaching(Lead)` 预告，再调
   `StartAcidRain(180~300)`。避免与血月/夜袭同晚叠加（双重逼屋
   体验差），调度侧互斥。本组件不读昼夜/天气状态，触发策略全在
   集成方。
3. **HUD**：绑 `OnAcidRainMessage` 转 `ShowToast`（Normal）；
   小字区轮询 `GetStatusHintText()`（空文本隐藏）或绑
   `OnExposureChanged` 事件刷新；剩余时长可读
   `GetAcidRainRemainingSeconds()`。不要把酸雨提示塞进收纳盒，
   小字常驻即可，战斗按钮不受影响。
4. **视觉/音效**：已接（见上「视觉与音效」），不绑委托——视觉
   由 `LDWeatherVisuals` 自查主角组件状态、音效由 GameMode 1s
   节拍同步 `SetAcidRainAmbient`。`OnAcidRainStarted/Ended`
   委托仍保留给成就统计等未来订阅方。
5. **雨水拦截**：雨水收集器取水（主角 `HandleRainCollectRequested`）
   与任何「直接喝雨水/露天水源」入口先查
   `AcidRain->IsRainWaterSafe()`，不安全时 Toast 提示「雨水带酸，
   不能直接喝」并拦截或改为只能入包待净化（口径由主线定）；
   浑水 `DirtyWater` 本就不可直饮，本查询管酸雨这一层。净水器/
   篝火烧开是否能去酸由主线定，建议能（给玩家出路）。
6. **避雨判定（可选）**：默认头顶射线已够；若将来有建筑室内体积
   判定，进出体积时调 `SetSheltered/ClearShelteredOverride` 注入。

## 未接 / 未验

- 挂载/触发调度/HUD 小字+Toast/取水拦截/视觉/音效已接（见
  文首与「视觉与音效」）；未接：地面腐蚀水洼反光、环境光染色、
  避雨判定仍走默认头顶射线。
- 未编译验证（本机无 UE 环境）；API 按 UE5.5 既有组件同款写法。
- 未真机验：自建屋顶是否被 `ECC_WorldStatic` 射线检出、桥下/树冠
  误判体感、数值（腐蚀/扣血/宽限）手玩回校、酸雨与普通雨叠加时
  湿身联动强度；酸雨雾色/雨丝黄绿辨识度与淡入淡出体感、酸雨
  音效与普通雨/风声的电平平衡与滋滋层刺耳程度（待导入 UE 后
  PIE/真机试听回校）。

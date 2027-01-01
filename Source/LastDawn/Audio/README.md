# 音频系统（Audio 线）

`LDAudioManager.h/.cpp` — `ULDAudioManager : UGameInstanceSubsystem`。
选子系统而非 Actor：跨关卡存活、免关卡摆放、切后台静音与音量持久化是
进程级状态；3D 定位靠坐标参数，不需要 Actor 载体。与
`Systems/LDSaveSubsystem` 同口径，`ULDAudioManager::Get(this)` 取实例。

> ⚠️ 未编译验证（本机无 UE/无显卡），API 按 UE5.5 写。无音频资产时
> 全部接口静默不崩。Build.cs 无需改动：所用类型（USoundBase/
> UAudioComponent/UAssetManager/StreamableManager）都在已链接的
> Engine 模块内。

## 资产约定路径（导入即生效，零接线）

构造函数预填软引用，素材按此名放进 `Content/Audio/` 对应目录即可；
换资产调 `SetCatalog(FLDAudioCatalog)` 整体替换。

| 资产 | 路径 | 类型 | 备注 |
|---|---|---|---|
| 白天风声 | `/Game/Audio/Ambient/SC_WindDay` | 循环 2D | 须开 Loop |
| 夜风虫鸣 | `/Game/Audio/Ambient/SC_WindNight` | 循环 2D | 须开 Loop |
| 雨声 | `/Game/Audio/Ambient/SC_Rain` | 循环 2D | 须开 Loop |
| 酸雨声 | `/Game/Audio/Ambient/SC_AcidRainLoop` | 循环 2D | 须开 Loop，单声道 8.0s 无缝；自制程序化雨声+腐蚀滋滋，酸雨期间顶替天气层 |
| 沙尘呼啸 | `/Game/Audio/Ambient/SC_DustStorm` | 循环 2D | 须开 Loop |
| 篝火噼啪 | `/Game/Audio/Ambient/SC_Campfire` | 循环 3D | 须开 Loop，单声道 |
| 发电机运转 | `/Game/Audio/Ambient/SC_GeneratorLoop` | 循环 3D | 须开 Loop，单声道；CC0 引擎实录加工（见 AssetManifest 9.1） |
| 火焰区持续燃烧 | `/Game/Audio/Ambient/SC_MolotovBurnLoop` | 循环 3D | 须开 Loop，单声道 22050Hz 4.0s；自制程序化 OGG，放 Ambient/ 是为导入表外兜底默认开 Looping（SFX/ 默认关） |
| 战斗命中 | `/Game/Audio/SFX/SC_CombatHit` | 一次性 3D | 单声道 |
| 采集 | `/Game/Audio/SFX/SC_Gather` | 一次性 3D | 单声道 |
| 玩家受伤 | `/Game/Audio/SFX/SC_PlayerHurt` | 一次性 2D | |
| 盖革咔哒 | `/Game/Audio/SFX/SC_GeigerClick` | 一次性 2D | 自制程序化 WAV，辐射区内 1/2/4 声每秒 |
| 投掷破空 | `/Game/Audio/SFX/SC_ThrowWhoosh` | 一次性 3D | 自制程序化 OGG，单声道，燃烧瓶/手雷共用 |
| 燃烧瓶碎瓶起火 | `/Game/Audio/SFX/SC_MolotovBreak` | 一次性 3D | 自制程序化 OGG，单声道，含约 1s 火床尾 |
| 土制手雷爆炸 | `/Game/Audio/SFX/SC_PipeBombExplosion` | 一次性 3D | 自制程序化 OGG，单声道，Explosion 类别 70m 可闻 |
| 照明弹发射/开伞 | `/Game/Audio/SFX/SC_FlareLaunch` / `SC_FlareDeploy` | 一次性 3D | 自制程序化 OGG，单声道 |
| 照明弹燃烧循环 | `/Game/Audio/Ambient/SC_FlareBurnLoop` | 循环 3D | 非 Catalog 槽：ALDFlare 自带组件播（见 Docs/Flare.md），须开 Loop |
| 照明弹熄灭 | `/Game/Audio/SFX/SC_FlareExtinguish` | 一次性 3D | 自制程序化 OGG 1.5s，嘶嘶衰减+余烬噼啪，调用点待集成接线 |
| 入水/出水水花 | `/Game/Audio/SFX/SC_WaterSplash` | 一次性 3D | 自制程序化 OGG 0.8s，Water 类别 20m 裁剪，调用点待集成接线 |
| 涉水划水 | `/Game/Audio/SFX/SC_WaterWade` | 一次性 3D | 自制程序化 OGG 0.6s 峰值 -6dBFS，连播不刺耳，调用点待集成接线 |
| 锈铃罐铃声循环 | `/Game/Audio/Ambient/SC_NoiseDecoyRingLoop` | 循环 3D | 须开 Loop，单声道 3.0s 无缝；自制程序化，ALDNoiseDecoy 自带组件播（最近 2 罐/热降级 1 罐），Catalog 槽供预加载，归音效组 |
| 锈铃罐落地哐啷 | `/Game/Audio/SFX/SC_NoiseDecoyClatter` | 一次性 3D | 自制程序化 OGG 0.85s |
| 瞭望塔警钟 | `/Game/Audio/SFX/SC_WatchtowerAlarmBell` | 一次性 3D | 自制程序化 OGG 4.6s 三声，Alarm 类别 90m 可闻、每塔 4s 节流 |
| 稻草人撕扯 | `/Game/Audio/SFX/SC_ScarecrowTearing` | 一次性 3D | 自制程序化 OGG 0.75s 峰值 -6dBFS，连播不刺耳；Scarecrow 类别 40m 裁剪、全局节流键 0.9s，单座 2.5s 节流连播（见下「稻草人三件资产」） |
| 稻草人撕烂 | `/Game/Audio/SFX/SC_ScarecrowTornDown` | 一次性 3D | 自制程序化 OGG 1.5s 峰值 -3dBFS；破损翻转时播，与撕烂 Toast 同事件 |
| 稻草人修好 | `/Game/Audio/SFX/SC_ScarecrowRepaired` | 一次性 3D | 自制程序化 OGG 0.85s 峰值 -6dBFS；修回破损线以上时播，位置声作确认反馈 |
| UI 点击/确认/错误 | `/Game/Audio/UI/SC_UIClick` 等 | 一次性 2D | |

导入规格（手机预算）：

- 循环与 3D 一次性用单声道（空间化需要，立体声 3D 会被引擎降混）；
  环境 2D 循环可用立体声。采样率 22050~44100Hz，压缩 Vorbis
  质量 0.4~0.6（UI/受伤可 0.7），循环点做无缝交叉淡变处理。
- 一次性资产不要自带 Attenuation：距离衰减由管理器算倍率
  （`bManualDistanceFalloff`，默认开），双衰减会过头。
- 授权只用 CC0/MIT/Apache 明确授权：Kenney Audio、freesound 逐个核
  CC0，每个文件在 `Content/Audio/` 记来源链接+许可（与根 README
  素材规则一致）；或程序化自制并在 `Content/Audio/LICENSES/` 记
  生成参数（盖革咔哒、投掷三件先例）。

### 稻草人三件资产（2027-01-01 稻草人音效批，资产已落盘）

槽位与接线已落（Catalog 现 30 槽 = 环境循环 10 + SFX 17 + UI 3，
三件资产已于 2027-01-01 程序化自制落盘、30 槽均有落盘文件，
生成脚本 `Tools/generate_scarecrow_sfx.py`、授权记录
`Content/Audio/LICENSES/SC_ScarecrowSFX_SelfMade.txt`），资产按上表约定名放进
`Content/Audio/SFX/` 即自动生效、零改代码；**未配资产时三声全部
静默跳过**（软引用异步加载失败记失败集，不崩、不刷日志、不反复
重试，同既有口径）。落盘后导入脚本表外扫描会自动导入 SFX/ 新件
（不循环、压缩质量 50），或在 `Tools/EditorScripts/
import_audio_assets.py` 的 CATALOG 表补三行显式登记；
`run_all_setup`/`preflight` 的音频计数在落盘时再同步（本批不改，
避免计数指向不存在的文件）。

| 资产 | 内容建议 | 时长 | 格式 |
|---|---|---|---|
| `SC_ScarecrowTearing` | 稻草/干草窸窣 + 布料撕扯短促一声（连播型，首尾干净不带长尾，音高随机 0.92~1.08 后仍自然） | 0.6~0.9s | 单声道 OGG/WAV，22050~44100Hz，峰值约 -6dBFS（连播不刺耳），不循环、无 Attenuation |
| `SC_ScarecrowTornDown` | 布料大撕裂 + 稻草散落 + 木架吱呀/倒塌闷响收尾 | 1.2~1.8s | 单声道 OGG/WAV，22050~44100Hz，峰值约 -3dBFS，不循环、无 Attenuation |
| `SC_ScarecrowRepaired` | 麻绳勒紧吱呀 + 布料拍实/稻草塞实短声（确认感，不做电子提示音） | 0.5~0.9s | 单声道 OGG/WAV，22050~44100Hz，峰值约 -6dBFS，不循环、无 Attenuation |

建议来源（只用 CC0/MIT/Apache 明确授权，逐个核许可并在
`Content/Audio/LICENSES/` 记来源链接+许可）：

- freesound.org 勾 CC0 许可过滤后检索：`straw rustling`、
  `dry grass rustle`、`cloth tearing`、`fabric rip`、
  `rope tightening creak`、`wooden sticks snap`、
  `hay bale rustle`；撕扯件优先找可剪成 0.6~0.9s 的单次撕扯，
  撕烂件可用布料撕裂+木头断裂两段拼接。
- 或 Kenney Audio（CC0）里找布料/木质敲击类加工；或按既有先例
  程序化自制（噪声窸窣+撕裂包络，参数记 LICENSES/），
  授权最干净。

## 接口速览

- 环境：`StartAmbient(bNight)` / `StopAmbient()` /
  `SetAmbientNight(bool)`（昼夜交叉淡变）/
  `SetWeatherAmbient(ELDAudioWeather)`（雨/沙尘层叠加，雾无层）/
  `SetAcidRainAmbient(bool)`（酸雨层顶替天气层，见第 13 条）/
  `SetWindIntensity(0~1)`。
- 篝火：`RegisterCampfireLoop(Actor)` / `UnregisterCampfireLoop(Actor)`，
  18m 内淡入、22m 外淡出（迟滞），同时最多最近 2 堆，距离衰减。
- 发电机：`RegisterGeneratorLoop(Actor, Load01)` /
  `UnregisterGeneratorLoop(Actor)` / `SetGeneratorLoopLoad(Actor, Load01)`，
  28m 内淡入、32m 外淡出（迟滞，略超 25m 噪音半径），同时最多最近
  2 台；音量随距离衰减×负载 0.85~1.2、音高随负载 0.92~1.08，
  归环境音量组，切后台暂停/回前台恢复同篝火口径。
- 火焰区：`RegisterBurnLoop(Actor)` / `UnregisterBurnLoop(Actor)`，
  20m 内淡入、24m 外淡出（迟滞，覆盖 12~18m 投掷距离全程可闻），
  同时最多最近 2 处；5m 内满音量、基准 0.75×距离衰减，每处登记
  随机音高 0.94~1.06 防同循环叠播，淡入/淡出 0.5s，归环境音量组，
  切后台暂停/回前台恢复同发电机口径。
- 一次性：`PlayCombatHit(位置)` / `PlayGather(位置)` /
  `PlayPlayerHurt()` / `PlayGeigerClick(强度1~3)` /
  `PlayThrowWhoosh(位置)` / `PlayMolotovBreak(位置)` /
  `PlayPipeBombExplosion(位置)` /
  `PlayFlareLaunch|Deploy|Extinguish(位置)` /
  `PlayWaterSplash(位置, bDeep, VolumeScale)` /
  `PlayWaterWade(位置, bDeep)` /
  `PlayNoiseDecoyClatter(位置)` /
  `PlayWatchtowerAlarmBell(位置, 塔Id节流键)` /
  `PlayScarecrowTearing(位置, 撕扯数)` /
  `PlayScarecrowTornDown|Repaired(位置, 稻草人Id节流键)` /
  `PlayUIClick|Confirm|Error()`；
  通用 `PlayOneShotAtLocation/2D(软引用, 类别, 节流键, 音量, 音高)`。
- 音量：`SetGroupVolume(Master|Ambient|SFX, 0~1, bPersist)` /
  `GetGroupVolume` / `SaveVolumes()` / `ResetVolumesToDefault()`。
  持久化到 GameUserSettings.ini `[LastDawn]` 节
  （AudioMasterVolume/AudioAmbientVolume/AudioSFXVolume），
  与画质档同文件；滑杆拖动传 `bPersist=false`、松手调 `SaveVolumes`。
- 预加载：`PreloadCatalogAsync()` 关卡开始调一次，首声不延迟。

## 手机预算（默认值）

- 不开 Tick；0.5s 看门狗仅在环境开着或有篝火/发电机/火焰区登记时运行。
- 一次性并发总上限 12（战斗 6/采集 3/受伤 2/UI 2/通用 4/盖革 1/爆炸 2/水声 2/警钟 2/稻草人 2）；
  满了丢新声，受伤/UI/爆炸/警钟可抢占最旧低优先级声道（水声优先级 1 同战斗、先丢；稻草人优先级 2，可抢占战斗/水声、被受伤/UI/爆炸/警钟抢占）。循环最多 8（风+天气/酸雨层+篝火×2+发电机×2+火焰区×2，酸雨层顶替天气层不另占，火焰区只在燃烧约 6s 内占声道；照明弹燃烧循环与锈铃罐铃声循环由各自 Actor 自带组件播、不占此预算，同时最多 2 枚/2 罐出声由其 10Hz 步进管，铃声热降级时降为 1 罐）。
- 同类节流：战斗 80ms/采集 150ms/受伤 350ms/UI 50ms/盖革 50ms/爆炸 150ms/水声 200ms/警钟 4s 每塔/稻草人 0.9s（撕扯全局键、撕烂/修好每座键，另单座撕扯 2.5s 节流在稻草人本体）。
- 距离裁剪：战斗 40m/采集 25m/通用 30m/爆炸 70m/水声 20m/警钟 90m/稻草人 40m 外不播、不占声道不解码。
- 软引用全异步加载（绝不 LoadSynchronous 卡帧）；未载完的一次性
  排队 0.5s 内补播、超时丢弃；确认不存在的资产记入失败集不再重试。
- 切后台：停一次性、暂停循环；回前台恢复。静默不弹窗。

## 接线状态（音频接线批已完成）

1. ✅ GameMode：BeginPlay `PreloadCatalogAsync()` + `StartAmbient(当前昼夜)`，
   之后 1s 低频轮询（不开 Tick、不改昼夜/天气类）跟随变化调
   `SetAmbientNight` / `SetWeatherAmbient`（ELDWeather→ELDAudioWeather
   显式 switch 映射）；读档恢复时刻/天气后下一拍自动纠正。EndPlay
   不停环境（子系统跨关卡存活口径）。
2. ✅ `ALDCampfire`：点燃 `RegisterCampfireLoop`，熄灭/陷落/EndPlay
   `UnregisterCampfireLoop`。
3. ✅ 武器音效迁移：`Combat/LDWeaponBase` 开火/换弹/空仓三处原直调
   `PlaySoundAtLocation + LoadSynchronous` 已改走
   `PlayOneShotAtLocation(武器数据软引用, Combat 类别, 独立节流键)`，
   并发/节流/距离裁剪/切后台静音统一生效。注意武器声不在预加载
   目录内，资产首次触发未载完时排队 0.5s 内补播、超时丢弃。
4. ✅ 设置界面三条音量滑杆（主/环境/音效，触屏可拖）：拖动
   `SetGroupVolume(bPersist=false)` 即时生效，松手/关面板
   `SaveVolumes` 写盘；打开面板经 `RefreshTierHighlight` 顺带刷新。
   WBP 布局须同名绑 `SliderMasterVolume/SliderAmbientVolume/
   SliderSFXVolume` 三条，缺任一整块走 C++ 兜底（与档位按钮同口径）。

5. ✅ 快捷入口调用点（本批）：全部经 `ULDAudioManager::Get(this)`
   判空后调用，无资产静默、不开新 Tick、无同步加载。
   - 战斗命中 `PlayCombatHit`：唯一权威落点
     `Combat/LDDamageReceiverComponent::ApplyDamageInfo` 受击节流窗内
     （近战/远程/投射物/Boss/种类技能全汇到此结算，一处覆盖、不双播）；
     定位用 `Info.HitLocation`、未填时退回目标位置。目标是玩家时不播
     （玩家挨打走 `PlayPlayerHurt`）；DoT 跳伤不播（新增
     `FLDDamageInfo::bIsDotTick`，`DotTick` 内部置位）；完全抗性/已死
     上方已返回不误播。唯一不汇到受击组件的玩家攻击路径——空手扇形
     兜底 `LDPlayerCharacter::Attack`——单独接一次，多目标只播一声。
     武器打中「无受击组件的旧目标」的直扣兜底分支已接
     （`ULDDamageReceiverComponent::ApplyDamageWithoutReceiver`，
     近战/远程/投射物/溅射/种类技能/Boss 技能共用，口径同上：
     目标是玩家不播命中声、DoT 跳伤不播；同时带伤害来源扣血供
     死亡死因追溯）。
   - 采集 `PlayGather`：`LDGatherable::Harvest` 真正入包
     （`Gathered>0`，与任务事件同口径）时播、定位节点处；只进溢出
     暂存/未知物品不播，补发入包不补播。
   - 玩家受伤 `PlayPlayerHurt`：`LDSurvivalComponent::ApplyDamage`
     真实扣血后播、只认玩家角色本体（感染者/NPC 同函数不误播）。
     新增参数 `bAudibleHurt`（默认 true）：饥饿/口渴衰减 tick 与
     DoT 跳伤传 false 静默扣血，避免持续掉血反复播；节流仍由
     管理器负责（350ms）。
   - UI 点击 `PlayUIClick`：按钮基类 `UI/LDTouchButtonWidget`
     按下沿（全部常驻战斗按钮统一、长按/松开不播）、
     `UI/LDSideDrawerWidget` 开关与条目、`UI/LDHotbarSlotWidget`
     格子点选（拖拽交换不播）、`UI/LDSettingsWidget` 关闭按钮。
   - UI 确认 `PlayUIConfirm`：`UI/LDSettingsWidget::SelectTier`
     （只由三个档位按钮触发）、`UI/LDEndingChoiceWidget::Choose`、
     `UI/LDAntibodyChoiceWidget::Choose`（均在不可逆守卫之后、
     只播一次）。
   - UI 错误 `PlayUIError`：已接 7 处真实失败——快捷栏空格点选/
     空格长按拖拽/无效拖放落点（`UI/LDHotbarSlotWidget` 三处）、
     设置点已选当前档（`UI/LDSettingsWidget`）、终局抉择重复点击
     （`UI/LDEndingChoiceWidget`）、抗体抉择重复点击
     （`UI/LDAntibodyChoiceWidget`）、设置面板创建失败
     （`UI/LDTouchHUDWidget`）；制作/建造面板
     （`UI/LDCraftBuildWidget`，收纳盒入口）点击失败处已接：
     配方材料不足/不在工作台/队列满、取消空队列、构件材料不足/
     达上限、确认放置失败。`CanCraft/CanPlace` 查询本身不播音，
     只在玩家点击失败处接，不接进系统层。

6. ✅ 盖革咔哒：GameMode `BindRadiationZones` 全绑辐射区
   `OnGeigerTick` -> `PlayGeigerClick(强度)`（同拍多区广播靠
   `LD_Geiger` 50ms 节流去重）；频率由辐射区低频定时器定
   （强度 1/2/3 = 间隔 1.0/0.5/0.25s = 1/2/4 声每秒），音量
   0.55/0.75/0.95，离区停表即停、切后台管理器静音。资产为
   自制程序化 WAV（未找到明确 CC0 专用咔哒，见
   `Content/Audio/LICENSES/SC_GeigerClick_SelfMade.txt`），
   当时 Catalog 12 槽（发电机槽加入后 13 槽、投掷三槽加入后 16 槽、燃烧循环加入后 17 槽、照明弹两槽加入后 19 槽、熄灭/水声三槽加入后 22 槽、铃声/警钟三槽加入后 26 槽、寒潮风声加入后 27 槽、稻草人三槽加入后现 30 槽，见第 12/14/15 条）。

7. ✅ 发电机运转音（本批）：`ALDGenerator` 开机（含读档恢复运转）
   `RegisterGeneratorLoop(负载占比)`、停机/没油（`SetRunning(false)`
   同路径）/EndPlay 注销；功率重分配后 `SetGeneratorLoopLoad`
   同步负载。资产 `SC_GeneratorLoop.ogg` 为 CC0 汽车引擎怠速实录
   加工（降调/低通/无缝交叉淡变，来源见
   `Content/Audio/LICENSES/OpenGameArt_CC0_Sources.txt` 第 6 条），
   非发电机实录、循环 3.8s，可同名替换。当时 Catalog 13 槽
   （环境循环 6 + SFX 4 + UI 3）13/13 全有落盘文件（投掷三槽
   加入后 16 槽、燃烧循环加入后 17 槽、照明弹两槽加入后 19 槽、熄灭/水声三槽加入后 22 槽、铃声/警钟三槽加入后 26 槽、寒潮风声加入后 27 槽、稻草人三槽加入后现 30 槽，见第 12/14/15 条）。

8. ✅ 投掷物音效（本批）：Catalog 新增 3 槽（当时 16 槽 = 环境
   循环 6 + SFX 7 + UI 3，16/16 全有落盘文件）——
   `ThrowWhoosh`/`MolotovBreak`/`PipeBombExplosion`，均为
   程序化自制 OGG（参数/种子见
   `Content/Audio/LICENSES/SC_ThrowableSFX_SelfMade.txt`）。
   接线在 `ALDThrowable` 真实事件点：`Launch` 出手破空
   （Combat 类别、独立节流键、音量 0.4）、`IgniteBurnZone`
   碎瓶起火（Combat、音量 0.95）、`Explode` 爆炸（新增
   `ELDOneShotKind::Explosion` 尾部追加：70m 裁剪、并发 2、
   节流 150ms、优先级 3 可抢占——噪音引怪半径 35m，爆炸声
   须在战斗声 40m 外仍可闻）。三声均 3D 定位、走管理器
   并发/节流/距离衰减/切后台静音，无资产静默；预加载目录
   已含三槽。持续燃烧循环当时未单开，现已单开（见第 9 条）。
   导入脚本 CATALOG 表现已含三件（集成批补入）。

9. ✅ 持续燃烧循环（本批）：Catalog 新增 1 槽（当时 17 槽 =
   环境循环 7 + SFX 7 + UI 3，17/17 全有落盘文件）——
   `MolotovBurnLoop`（`/Game/Audio/Ambient/SC_MolotovBurnLoop`，
   程序化自制 OGG：22050Hz 单声道 4.0s 无缝短循环、约 22.5KB，
   参数/种子见 `Content/Audio/LICENSES/SC_MolotovBurnLoop_SelfMade.txt`；
   低采样率+短循环，均衡档解码负载不涨）。接线在火焰区真实
   生命周期：`ALDThrowable::IgniteBurnZone` 登记、
   `BurnTick` 熄火/`FinishToPool` 回池/`EndPlay` 注销
   （`Launch` 另有池复用兜底注销），仿发电机口径——0.5s
   看门狗驱动、最近 2 处、20m 起/24m 停迟滞、距离衰减、
   每处随机音高 0.94~1.06、淡入/淡出 0.5s、切后台暂停/
   回前台恢复、归环境音量组，事件驱动无常驻 Tick、不升存档。
   碎瓶资产尾部约 1s 火床与循环淡入重叠衔接。导入脚本
   CATALOG 表已含本件（开 Looping、压缩质量 40），
   run_all_setup EXPECTED_AUDIO、preflight
   EXPECTED_AUDIO_OGG 与各文档计数当时已同步（19 件/18 件
   .ogg；本批新增三件后计数待集成同步，见第 11 条）。

10. ✅ 照明弹音效（2027-01-01 集成批）：Catalog 新增 2 槽
   （当时 19 槽 = 环境循环 7 + SFX 9 + UI 3，19/19 全有落盘
   文件）——`FlareLaunch`/`FlareDeploy`，程序化自制 OGG
   （`Tools/generate_flare_sfx.py` 可复现，参数见
   `Content/Audio/LICENSES/SC_FlareSFX_SelfMade.txt`；不借用
   投掷物音效）。接线：战斗组件 `TryLaunchFlare` 在
   `BeginLaunch` 前绑 `OnFlareLaunched`/`OnFlareDeployed`
   委托 -> `PlayFlareLaunch`（Combat、音量 0.9）/
   `PlayFlareDeploy`（Combat、音量 0.8，开伞点高空距离
   衰减补偿）。燃烧循环已接：`SC_FlareBurnLoop`（5.0s 无缝
   循环）由 `ALDFlare` 自带 `UAudioComponent` 播（开伞后至
   熄灭淡出、同时最多 2 枚、10m 满/45m 停、基准音量 0.6，
   不占管理器 Catalog 槽与循环预算，见 Docs/Flare.md）。
   熄灭音当时待补，本批补齐（见第 11 条）。导入 CATALOG、
   run_all_setup EXPECTED_AUDIO（当时 19 件）、preflight
   EXPECTED_AUDIO_OGG（当时 18 件 .ogg）与各文档计数当时
   已同步（本批新增三件后待集成再同步）。

11. 🟡 熄灭/涉水音效（2027-01-01 本批，资产+槽位+接口已落、
   调用点待集成接线）：Catalog 新增 3 槽（当时 22 槽 = 环境
   循环 7 + SFX 12 + UI 3，22/22 全有落盘文件；另
   `SC_FlareBurnLoop` 为非 Catalog 循环资产）——
   `FlareExtinguish`/`WaterSplash`/`WaterWade`，程序化自制
   OGG（`Tools/generate_water_flare_sfx.py` 可复现，参数见
   `Content/Audio/LICENSES/SC_WaterFlareSFX_SelfMade.txt`；
   全部低通压 3.5kHz 以下、爆点柔化，手机喇叭友好）。
   新增 `ELDOneShotKind::Water`（枚举尾部追加：节流 200ms、
   并发 2、优先级 1、20m 裁剪、±6% 随机音高）；熄灭声走
   Combat 类别（40m、音量 0.7）。快捷入口
   `PlayFlareExtinguish`/`PlayWaterSplash`/`PlayWaterWade`
   已含距离裁剪/并发/节流/切后台静音（沿用一次性机制），
   预加载目录已含三槽。✅ 集成批已接通：战斗组件绑
   `OnFlareExtinguished` -> `PlayFlareExtinguish`；主角只绑
   一个水域实例、自记状态位区分入水/移动拍 ->
   `PlayWaterSplash`/`PlayWaterWade`；导入 CATALOG 表加三件
   （不循环、质量 50，现 23 件含非 Catalog 燃烧循环）、
   run_all_setup EXPECTED_AUDIO 22 件、preflight
   EXPECTED_AUDIO_OGG 21 件与各文档计数已同步。

12. ✅ 锈铃罐铃声/落地哐啷 + 瞭望塔警钟（2027-01-01 本批）：
   Catalog 新增 3 槽（当时 26 槽 = 环境循环 9 + SFX 14 + UI 3，
   25/25 全有落盘文件；另 `SC_FlareBurnLoop` 为非 Catalog
   循环资产，导入表共 26 件）——`NoiseDecoyRingLoop` /
   `NoiseDecoyClatter` / `WatchtowerAlarmBell`，程序化自制
   OGG（`Tools/generate_bell_sfx.py` 可复现，参数见
   `Content/Audio/LICENSES/SC_BellSFX_SelfMade.txt`）。
   铃声选 3s 无缝循环而非每 1.5s 脉冲触发：单声道持续解码
   更省电，`ALDNoiseDecoy` 自带组件在既有 10Hz 拍内管最近
   2 罐/8m 满音量/40m 停播/发条渐弱/主×音效组，热降级步数
   >0 静默降为 1 罐，切后台委托暂停/回前台恢复；资产经新增
   `ResolveSoundAsync` 异步取（预加载命中即用，不再
   LoadSynchronous），另新增 `IsSuspended()` 供自带组件系统
   读后台态。落地哐啷走 `PlayNoiseDecoyClatter`（Generic
   30m、音量 0.9）。警钟新增 `ELDOneShotKind::Alarm`（枚举
   尾部追加：90m 裁剪、每塔节流键 4s、并发 2、优先级 3、
   ±2% 音高微扰），`ALDWatchtower::RaiseAlert` 边沿/重播
   节流内调 `PlayWatchtowerAlarmBell(警钟位置, WatchtowerId)`
   （威胁数逐秒递增只刷 Toast 不刷钟），构造默认填
   `AlarmSound`、蓝图可换/可清空。导入 CATALOG 表加三件
   （铃声循环开 Looping 质量 40、哐啷/警钟不循环质量 50）、
   run_all_setup EXPECTED_AUDIO 25 件、preflight
   EXPECTED_AUDIO_OGG 24 件与各文档计数已同步。音效不增加
   渲染负载，默认均衡档口径不变。

13. ✅ 酸雨环境循环（2027-01-01 酸雨视觉/音效批）：Catalog 新增
   1 槽（当时 26 槽 = 环境循环 9 + SFX 14 + UI 3，26/26 全有落盘
   文件；另 `SC_FlareBurnLoop` 非 Catalog，导入表共 27 件）——
   `AcidRainLoop` 程序化自制 OGG（`Tools/generate_acid_rain_sfx.py`
   可复现，8.0s 无缝雨声+腐蚀滋滋+滴落，参数见
   `Content/Audio/LICENSES/SC_AcidRainLoop_SelfMade.txt`）。
   `SetAcidRainAmbient(bool)` 驱动：开始 2s 淡入并顶替普通雨/
   沙尘天气层（不双层叠雨声、声道数不变）、结束淡出恢复天气
   层，基准音量 0.85 归环境组，2D 不做距离裁剪（同普通雨层），
   切后台暂停/回前台恢复，预加载目录已含本槽。驱动方 GameMode
   既有 1s 节拍同步主角酸雨状态、变化才调；视觉（雾染黄绿/
   雨丝染色）由 `LDWeatherVisuals` 自查同一组件，见
   `Docs/AcidRain.md`。导入 CATALOG 表加一件（循环开 Looping
   质量 40）、run_all_setup EXPECTED_AUDIO 26 件、preflight
   EXPECTED_AUDIO_OGG 25 件已同步。

14. ✅ 寒潮专属风声（2027-01-01 四季/居民存档/寒潮风声批）：
   Catalog 新增 1 槽（当时 27 槽 = 环境循环 10 + SFX 14 + UI 3，
   当时 27/27 全有落盘文件；另 `SC_FlareBurnLoop` 非 Catalog，导入表
   共 28 件）——`ColdSnapWindLoop` 程序化自制 OGG
   （`Tools/generate_cold_snap_sfx.py` 可复现，10.0s 无缝循环、
   低频轰鸣+呼啸哨音+深阵风，与普通风声可区分，参数见
   `Content/Audio/LICENSES/SC_ColdSnapWindLoop_SelfMade.txt`）。
   `SetColdSnapAmbient(bool)` 驱动：寒潮进行中在同一 WindLoop
   声道交叉淡变顶替普通昼/夜风声（不双叠、不另占声道），结束
   切回；驱动方为寒潮组件开场/结束边沿，预告期不开。导入表、
   run_all_setup EXPECTED_AUDIO 27 件、preflight
   EXPECTED_AUDIO_OGG 26 件已同步。详见 `Docs/ColdSnap.md`。

15. 🟡 稻草人音效（2027-01-01 稻草人音效批，槽位+接线+资产
   已落、待导入试听）：Catalog 新增 3 槽（现 30 槽 = 环境循环 10 +
   SFX 17 + UI 3，30/30 有落盘文件；另 `SC_FlareBurnLoop` 非
   Catalog，导入表仍 28 件）——`ScarecrowTearing` /
   `ScarecrowTornDown` / `ScarecrowRepaired`，约定路径与资产
   清单见上「稻草人三件资产」。新增
   `ELDOneShotKind::Scarecrow`（枚举尾部追加：40m 裁剪同战斗
   声、节流 0.9s、并发 2、优先级 2）。接线在 `ALDScarecrow`
   真实事件点：1Hz 扫描撕扯数>0 时单座 2.5s 节流播撕扯声
   （一次性连播不建循环组件、音高随机 0.92~1.08、音量随撕扯
   数 0.55~0.79，管理器全局节流键再防多座合唱）；破损翻转
   播撕烂/修好声（与 Toast 同事件，读档/生成初始同步翻转
   未武装不播）。预加载目录已含三槽；资产落盘后导入计数
   再同步。详见 `Docs/Scarecrow.md` §9。

仍待：稻草人三件资产已落盘、待导入试听（见第 15 条）；
资产导入 UE 后试听验收（见未验证）；
`PlayUIError` 制作/建造点击失败处已接（见上）；
熄灭/水声调用点接线与导入计数同步已完成（见第 11 条）；
铃声/警钟资产与接线已落（见第 12 条），待导入试听。

## 未验证

- 未编译（无 UE 环境）；SpawnSound2D 跨关卡持久、FadeIn/FadeOut 与
  SetVolumeMultiplier 的相互作用、StreamableManager 异步回调时序，
  均待首次编译+PIE 验证。
- 资产未导入 UE，实际听感/音量平衡/循环无缝性未验；数值均为骨架值待真机调。
- 切后台静音覆盖经本管理器播放的声音（武器声与快捷入口均已接，
  见上）；`PlayUIError` 已有真实失败调用点（快捷栏/设置/抉择/制作建造面板）。
- 本批新增 `ApplyDamage(Amount, bAudibleHurt=true)` 默认参数与
  `FLDDamageInfo::bIsDotTick` 字段：C++ 调用方兼容，蓝图节点默认
  值呈现待首次编译/UHT 确认。

# 《最后曙光 LAST DAWN》UE5 安卓打包手册

目标：拿到一台装 UE5 的 Windows 电脑（或云构建机，见第 8 节）的人，
照本文能一键出包。工程现状（2027-01-01）：UE 5.5 骨架、Vulkan、arm64-only、
横屏全屏沉浸式、包名 `com.lastdawn.game`、MinSDK 26 / TargetSDK 35；
**代码尚未在任何 UE 环境编译验证过，本文所有命令均未实跑出过 APK**，
第一次打包大概率要先修编译/配置报错。公众 v58（抖音冻结版）与本文无关，不要动。

## 当前状态（2027-01-01）

- 工程文件数：**1205 个文件（不含 __pycache__）、约 140 MB**（头文件 133 个、cpp 127 个）（2027-01-01 狙击/伤势/食物腐败集成批统计，后续批次增减以实际清点为准）。
- 存档版本 v29（`CurrentSaveVersion=29`，兼容旧档）：v29 新增搜刮刷新点数组+伙伴犬装备（旧档 <v29 整段跳过），v28 游商声望+瞭望塔，v27 伤势
  `WoundData`+食物新鲜度 `BackpackFreshnessData`/`ChestFreshnessData`
  （旧档 <v27 整段跳过），v17 电力
  发电机/电网围栏、武器改装四槽、营地繁荣度落盘（旧档 <v17
  整段跳过），v18 技能熟练度五项+自动弩塔耐久/弹仓，v19
  睡眠记录，v20 搜刮点剩余物资/冷却，v21 探照灯耐久，
  v22 图鉴已解锁条目+血月锚点+路牌解锁集合，v23 每日委托
  刷新锚点 `QuestData.DailyCommissionDay`，v24 畜牧围栏
  `WorldData.LivestockPens` 按 PenId 对号，v25 携带动物
  `WorldData.CarriedAnimalSpecies` 单物种枚举，v26 死亡遗物包
  `WorldData.DeathCache` 单字段+捕兽陷阱 `WorldData.SnareTraps`，v27 伤势+食物新鲜度
  按 TrapId 对号（各版本旧档整段跳过/保留会话锚点、不重置活
  状态）；空投事件不进
  存档、不升版本。版本口径见
  `Source/LastDawn/Systems/LDSaveGameEx.h`，系统清单与未验项见
  `Docs/PowerSystem.md`、`Docs/WeaponMods.md`、`Docs/CampProsperity.md`。
- **未编译、无 APK/AAB**：生成工程的机器无显卡、编不了 UE5，本文命令从未实跑出过包；
  工程进度 ≠ 能装的安装包，第一次打包大概率先修编译/配置报错。
- 装配 17 步顺序（`Tools/EditorScripts/run_all_setup.py`，前置 C++ 编译成功）：
  ①导入 CC0 素材 → ②导入音频 → ③导入物品图标 87 件 →
  ④网格 LOD/HLOD/碰撞装配 → ⑤动画蓝图 ABP → ⑥角色蓝图 →
  ⑦NPC 蓝图 → ⑧建造构件蓝图 → ⑨掉落物蓝图 → ⑩末世化母材质 →
  ⑪ghost 半透明材质 → ⑫天气粒子母材质 → ⑬专用水面材质 →
  ⑭主关卡 L_Main → ⑮营地 LD_Camp01 生成+剧情补摆 →
  ⑯快速旅行路牌摆放（L_Main 八牌）→ ⑰校验。
- 构建机照做清单：`Check-Environment.ps1` 修掉全部 `[MISS]`（退出码 0）→
  编译 C++ → 17 步装配（顺序见上条，NPC 蓝图在主关卡之前）→ PIE 冒烟 → 校验无失败 →
  `Build-DevAPK.bat` 打 Development APK（产物以磁盘真实 .apk 为准）→
  `adb install -r` 装 REDMI 真机实测帧率/发烫（默认均衡档为准）。
  逐步清单+验收标准（默认均衡档可见末世感、战斗按钮常驻、物品栏中间正下方、
  横屏全屏）见 `Docs/BuildHandoff.md`。

一键入口在 `Tools/Packaging/`：

| 想干什么 | 双击/运行 |
|---|---|
| 出真机测试包（Development APK） | `Tools/Packaging/Build-DevAPK.bat` |
| 出上架包（Shipping AAB） | `Tools/Packaging/Build-ShippingAAB.bat`（需先配签名，第 4 节） |
| 查这台机器缺什么 | `powershell -ExecutionPolicy Bypass -File Tools\Packaging\Check-Environment.ps1` |
| 生成正式签名 keystore | `Tools/Packaging/Make-Keystore.bat`（交互式，密码你自己设） |
| PSO 缓存展开 | `Tools/Packaging/Collect-PSO.ps1`（第 6 节） |

产物统一落到工程根 `Packaged/Android/<时间戳>-<配置>/`，脚本结束会打印
实际找到的 .apk/.aab 路径和大小；找不到产物脚本会报错退出，不会假报成功。

---

## 1. 机器配置要求（先对表，省得装一半卡住）

| 项 | 最低能跑 | 舒服 | 说明 |
|---|---|---|---|
| 系统 | Windows 10 64 位较新版 | Windows 11 | UE 5.5 要 Win11 SDK 10.0.22621（装 VS 时勾） |
| CPU | 6 核 12 线程 | 8 核 16 线程+ | C++ 编译、Cook、着色器编译全吃 CPU 核数 |
| 内存 | 32GB | 64GB | 16GB 能开编辑器但 Cook/烘焙会换页卡死，不建议 |
| 硬盘 | SSD 空闲 150GB | NVMe 空闲 300GB | 引擎本体约 40–70GB（含 Android 平台/符号取舍），DDC+Cook+产物再吃几十 GB；机械盘不要用 |
| 显卡 | 无独显也能打安卓包 | 8GB+ 显存独显 | **安卓打包本身不吃独显**（交叉编译+Cook 是 CPU 活）；但编辑器视口、光照烘焙（GPU Lightmass）、看场景必须有像样显卡。纯打包机可无卡，开发机不行 |
| 网络 | 能下几十 GB | — | 引擎+工具链首次下载量大，云机注意带宽/流量计费 |

软件版本（UE 5.5 对应，**以 Turnkey 实际装的为准，不要手装错版本**）：

- Unreal Engine **5.5**（Epic Games Launcher 安装，勾 Android 平台支持）
- Visual Studio **2022 17.10+**，工作负载「使用 C++ 的游戏开发」，
  MSVC 14.38+、Windows 11 SDK 10.0.22621、.NET 8
- JDK **17**、Android Studio Koala 线、SDK 平台 **android-34**
  （编译最低）+ **android-35**（与 `TargetSDKVersion=35` 对齐，
  UE/Gradle 按 TargetSDK 找平台，缺了可能打包失败）、
  build-tools **34.0.0**（注意：35.x 有已知 aidl 问题，别升）、NDK **r25b** 线
  ——这一整套让 Turnkey 装（第 2 节），不要自己拼；Turnkey 只装
  android-34 时用 sdkmanager 补装 `platforms;android-35`。
- 上架前复核：Google Play 的 targetSdk 要求逐年抬高（本工程现 TargetSDK 35），
  国内安卓商店要求各异，投稿时按目标商店当期规则改 `TargetSDKVersion` 并重测；
  另留意 16KB 内存页兼容（新机型/Play 要求，NDK 版本与 .so 对齐需在出包后核查，
  本骨架未验证）。

## 2. 工具链安装（Turnkey，一次性）

1. 装 Epic Games Launcher → 安装 UE 5.5，安装选项里勾 **Android** 目标平台
   （没勾的话 Launcher 里 UE 5.5 → 选项 → 补勾 Android）。
2. 装 Visual Studio 2022（上表工作负载+组件）。
3. 二选一装安卓工具链（本质都是 Turnkey）：
   - **编辑器内**：打开 `LastDawn.uproject`（首次会编译 C++ 模块，选「是」）→
     Project Settings → Platforms → Android → 按提示用 Turnkey 安装
     SDK/NDK/JDK 并接受 SDK 许可；
   - **命令行**：运行 `<引擎目录>\Engine\Extras\Android\SetupAndroid.bat`，
     它会装匹配版本的 JDK/SDK/NDK 并写好 `JAVA_HOME` / `ANDROID_HOME` / `NDKROOT`
     环境变量。装完**重开终端**再跑脚本。
4. 跑 `Check-Environment.ps1`，逐项把 `[MISS]` 修掉（它查引擎/VS/JDK/SDK/NDK/
   磁盘/内存/配置/手机连接，只读、不打印密码）。
5. 手机：REDMI K90 Max 开开发者选项+USB 调试，连上后在手机上点「允许」，
   `adb devices` 能看到设备即通。

> 常见坑：机器上装了多个 JDK（尤其 JDK 21/25）时 Gradle 会炸——以
> `JAVA_HOME` 指向 Turnkey 装的 JDK 17 为准；多个 UE 版本共存时用环境变量
> `UE_ROOT` 或脚本参数 `-EngineRoot` 指明 5.5，别让脚本猜。

## 3. 一键打包（两条命令）

脚本本体 `Tools/Packaging/Build-Android.ps1`，等价的裸命令是：

```bat
:: Development APK（真机测试）
"<引擎>\Engine\Build\BatchFiles\RunUAT.bat" BuildCookRun ^
  -project="<工程>\LastDawn.uproject" -noP4 -platform=Android ^
  -cookflavor=ASTC -clientconfig=Development ^
  -build -cook -stage -pak -package -archive ^
  -archivedirectory="<工程>\Packaged\Android\dev" -unattended -utf8output

:: Shipping AAB（上架；多一个 -distribution，且需正式签名）
"<引擎>\Engine\Build\BatchFiles\RunUAT.bat" BuildCookRun ^
  -project="<工程>\LastDawn.uproject" -noP4 -platform=Android ^
  -cookflavor=ASTC -clientconfig=Shipping ^
  -build -cook -stage -pak -package -archive ^
  -archivedirectory="<工程>\Packaged\Android\shipping" ^
  -distribution -unattended -utf8output
```

关键参数：`-cookflavor=ASTC` 只出 ASTC 贴图（目标机型支持，避免
ETC2/DXT 多格式包体翻倍）；`-pak` 把内容打进 .pak（后续 PAD 分包的前提）；
`-distribution` 是上架语义（等价编辑器 Packaging 的 For Distribution）。

为什么同一份配置既出 APK 又出 AAB：`Config/DefaultEngine.ini` 已设
`bEnableBundle=True` + `bEnableUniversalAPK=True`——打包产出 .aab 的同时
附带一个可直接 `adb install -r` 的 Universal APK。Dev 包装这个 APK 测真机，
Shipping 交 .aab 上架。脚本参数：`-Install`（Dev 包打完直接装连着的手机）、
`-CleanCook`（大改资产/配置后全量重 Cook，慢）、`-IterativeCook`（仅 Dev
快速迭代，Shipping 禁用）、`-EngineRoot <路径>`、`-AllowDebugSigning`
（仅冒烟测流水线，产物不可上架）。

装机与验收（认真实触摸，不认探针）：

```bat
adb install -r <产物.apk>
adb shell monkey -p com.lastdawn.game -c android.intent.category.LAUNCHER 1
```

装上后在真机上用手指走一遍：横屏全屏、战斗按钮常驻、物品栏中间正下方、
均衡档帧率与发烫（默认档数值见 README 三档表，极致档是手动档别混报）。

每次上架上传前：`StoreVersion`（DefaultEngine.ini）必须比上一个上传包大，
`VersionDisplayName` 同步改；改完重打，不要改包内文件冒充新版。

## 4. 签名（keystore）

Dev APK 用调试签名即可，什么都不用配。**Shipping AAB 必须用自己的正式
keystore 签**，否则商店拒收；且一旦用某个 key 上架，后续更新必须同 key，
丢了就永远更新不了同一个应用条目。

生成（在打包机上、由保管人本人操作；本仓库不含真密钥和任何密码）：

```bat
Tools\Packaging\Make-Keystore.bat
:: 等价裸命令（keytool 来自 Turnkey 装的 JDK 17）：
keytool -genkeypair -v -keystore Build\Android\lastdawn-release.keystore ^
  -alias lastdawn -keyalg RSA -keysize 2048 -validity 10000
```

配置位置：编辑器 Project Settings → Platforms → Android →
Distribution Signing，填 Key Store = `lastdawn-release.keystore`（只写文件名，
UE 在工程 `Build/Android/` 下找）、Key Alias = `lastdawn`、两个密码填生成时
设的（Key Password 与 keystore 密码相同时可留空）。UE 会把这些写进
`Config/DefaultEngine.ini` 的 Android 段（`KeyStore=` / `KeyAlias=` /
`KeyStorePassword=` / `KeyPassword=`，**密码是明文**）。

保管红线：

- `.keystore` 文件 + 密码：密码管理器存一份、工程外离线备份一份。
- 填了密码的 `DefaultEngine.ini` 和 `.keystore` **不进任何共享/公开仓库**；
  建议 .gitignore：`Build/Android/*.keystore`、`Packaged/`、`Saved/`、
  `Intermediate/`、`Binaries/`、`DerivedDataCache/`（模板见
  `Tools/Packaging/signing.example.ini`）。
- 云构建机上签名：keystore 用完即删、不要留在云盘/快照里；能本地签就本地签
  （云机出未签名/调试包，本地重签流程需另行验证，不要默认可行）。
- `Build-Android.ps1 -Configuration Shipping` 在 `KeyStore=` 为空时直接停下
  并给出指引，防止把调试签名的包误当上架包；`-AllowDebugSigning` 只是
  冒烟测流水线的逃生口，产物不可上架。

## 5. 首包精简与分包（Play Asset Delivery）

现状是**单包阶段**：`bPackageDataInsideApk=True`，内容全进 APK/AAB。
骨架没素材时这样最省事；素材进来、包体涨到几百 MB 后按下面切分包，
不要等超了商店上限才改。分工原则与 `Docs/MobileArchitecture.md` 第 6 节一致：
首包 = 引擎 + 营地 + 主角 + 基础 UI/音频，能直接进游戏；荒野区块、
高清贴图（尤其极致档 4K）走分包。

Google Play 路线（PAD，Play Asset Delivery）：

| 包 | 交付方式 | 放什么 | 上限（Play 规则，以当期文档为准） |
|---|---|---|---|
| base | 随装 | 引擎 .so、启动/主菜单、着色器 | base 模块约 200MB |
| install-time | 随装自动 | 营地关卡、主角、核心玩法资产 | 合计约 1GB |
| fast-follow | 装完自动后台下 | 荒野首批区块、常用音频 | 单包 512MB |
| on-demand | 游戏内按需下 | 远区区块、极致档 4K 贴图、可选内容 | 单包 512MB；全部资产包合计约 2GB、最多 50 个 |

Chunk ID 分配规划（切分包时照此打 Primary Asset Label，当前未启用）：

| Chunk | 内容 | 交付方式 |
|---|---|---|
| 0 | 引擎启动、主菜单、营地关卡、主角、核心玩法资产、基础 UI/音频 | install-time（随装） |
| 1 | 荒野首批区块、常用音频 | fast-follow（装完自动下） |
| 2 | 远区区块、极致档 4K 贴图（主角/武器）、可选内容 | on-demand（游戏内按需下） |

开关组合红线：`bGenerateChunks`（DefaultGame.ini）与
`bPackageDataInsideApk`（DefaultEngine.ini）必须一起翻——
单包 = False+True，分包 = True+False；False+False 会打出缺数据的包
（`Build-Android.ps1` 预检直接拦下），True+True 是生成了 chunk 但
数据仍在包内、PAD 没生效（脚本警告，`Check-Environment.ps1` 同步查）。

UE 侧配置步骤（切分包时一次性做，做完必须真机验下载流程）：

1. 插件：启用 **Google PAD** 插件（Edit → Plugins → Google Play Asset
   Delivery），重启编辑器。
2. Project Settings → Packaging：开 **Generate Chunks**；用 Primary Asset
   Labels / Asset Manager 把资产分到 chunk（chunk 0 = install-time 核心，
   其后 chunk 按 fast-follow / on-demand 规划；具体 chunk→交付方式的映射
   以 UE 5.5 官方 Google PAD 文档为准，骨架阶段不要凭记忆写死）。
3. Project Settings → Platforms → Android：**关** Package game data inside
   .apk（即 `bPackageDataInsideApk=False`）——只改这一项不开 PAD/chunk
   会打出缺数据的包，所以三步必须一起做、一起验。
4. 打 Shipping AAB 后本地验分包：用 bundletool 的 `--local-testing`
   模拟 Play 交付装到真机（`bundletool build-apks --bundle=<.aab>
   --output=<.apks> --local-testing` 后 `bundletool install-apks`），
   断网/弱网/中途杀进程各测一遍下载续传与进度 UI，再上传 Play 内测轨。

非 Play 渠道（国内安卓商店/官网直发）：PAD 用不了，走自有 CDN 分块——
同样的 chunk/.pak 切分，游戏内下载器拉 manifest + .pak 并挂载
（Mobile Patch Utility / Chunk Installer 路线）。这条要写下载/校验/续传/
挂载代码，骨架里还没有，排期时单列，不要以为改个配置就行。
十几 G 的体量最终靠分包+CDN，不靠把首包做大。

## 6. PSO 预缓存与 ASTC 核对清单

PSO（Pipeline State Object）不预热，首次进战斗会现编译卡顿。工程已预置
双轨：组件级 Precaching `r.PSOPrecaching=1` +
`r.PSOPrecache.ProxyCreationWhenPSOReady=1`（DefaultEngine.ini
[/Script/Engine.RendererSettings]，UE5.5 默认开、显式写死）、Bundled
文件缓存 `r.ShaderPipelineCache.Enabled=1`（[SystemSettings]）和
`NeedsShaderStableKeys=true`（[DevOptions.Shaders]，Cook 时生成稳定键
.shk）；另开材质着色器代码共享（DefaultGame.ini
`bShareMaterialShaderCode`/`bSharedMaterialNativeLibraries`，待首次
编辑器打开确认）。双轨是否重复编译、要不要改纯 Precaching 或开
`r.ShaderPipelineCache.ExcludePrecachePSO=1`（只录不可预缓存的 PSO，
需配合 `r.PSOPrecache.Validation=2` 录制），待首次真机包 A/B 后定，
不要在没数据时先砍一轨。完整收集闭环：

1. 打 Dev APK（`Build-DevAPK.bat`），装真机。
2. 开录制跑一遍主要关卡/战斗/特效（覆盖越全越好）：启动参数加 `-logPSO`，
   或临时在配置里开 `r.ShaderPipelineCache.LogPSO=1` +
   `r.ShaderPipelineCache.SaveBoundPSOLog=1`。**录制开关不要进正式包。**
3. 把手机上的 `Saved/CollectedPSOs/*.rec.upipelinecache` 拉回电脑
   （`adb pull`，具体路径随 UE 版本在应用数据目录下，找不到就全盘搜
   CollectedPSOs）。
4. `Tools\Packaging\Collect-PSO.ps1 -RecordingsDir <录制目录>`：它把录制
   文件与同一次 Cook 的稳定键（`Saved/Cooked/Android_ASTC/LastDawn/
   Metadata/PipelineCaches/*.shk`）展开成
   `Build/Android/PipelineCaches/LastDawn_<着色器格式>.stablepc.csv`。
   文件名里的着色器格式后缀必须与 .shk 文件名一致（Vulkan 移动端一般是
   `SF_VULKAN_ES31_ANDROID`，以你 Cook 实际产出的文件名为准，脚本有
   `-ShaderFormat` 参数可改），对不上会被静默忽略。
5. 重新打包，缓存随包发布；真机冷启动进战斗验证不再首帧卡顿。
   材质/着色器大改后重走一遍；缓存过期只会被忽略，不会崩。

ASTC 核对（每次大改贴图后过一遍）：

- [ ] 打包命令带 `-cookflavor=ASTC`（脚本已固定），产物目录名含 Android_ASTC。
- [ ] 贴图组（Texture Group）压缩设置走 ASTC 路线，没有资产被单独设成
      ETC2/DXT/未压缩（Uncompressed 会爆包体和显存）。
- [ ] 尺寸分档：近景 2K、主角/武器 4K 只进极致档资源（分包 on-demand），
      默认均衡档实际跑的贴图别拿 4K 冒充。
- [ ] 法线/遮罩等特殊贴图压缩格式正确（法线别被当普通颜色图压糊）。
- [ ] 包体与纹理池对账：纹理池 768MB（DefaultEngine.ini `r.Streaming.PoolSize`），
      真机看流式贴图有没有长期糊/反复加载。

## 7. 打包前核对清单（每次出包过一遍）

- [ ] `Check-Environment.ps1` 无 `[MISS]`（Shipping 还要 keystore 就位）。
- [ ] 关卡/素材已进工程且能在编辑器 PIE 跑（骨架阶段先建最小关卡验证，
      见 README 第 4 步；没关卡打出的包装上也进不了游戏）。
- [ ] 默认地图资产真实存在：DefaultEngine.ini 预置 GameDefaultMap=
      /Game/Maps/L_Main（run_all_setup 第 14 步生成）；改以 LD_Camp01
      为正式关卡时 EditorStartupMap/GameDefaultMap 两行一起改并重 Cook。
      无 MapsToCook 时 Cook 只带默认地图及其引用，默认图缺失/指错
      打出的包启动即空图。
- [ ] 素材导入确认后把 Content 下 OpenSource/、_ThirdParty/ 源文件
      挪到工程外再打包（AssetManifest 第 8 节），防源文件虚胖/误 Cook。
- [ ] `StoreVersion` 已递增（仅上架包）、`VersionDisplayName` 已更新。
- [ ] 默认档数值没被改飘：均衡档动态分辨率/阴影 2048/纹理池 768MB
      （低档开机 512MB、极致参考 1024MB，见 DefaultDeviceProfiles.ini），
      锁帧与热降级提示默认关（DefaultGame.ini / LDSettings）。
- [ ] 分包开关组合合法：单包 False+True / 分包 True+False（第 5 节），
      脚本预检会拦 False+False，但别等它拦。
- [ ] Swappy 帧节奏（`a.UseSwappyForFramePacing=1`）真机帧时间无
      Present 尖峰；有尖峰改 0 并记录机型/驱动。
- [ ] PSO 缓存是最近一次材质改动后收集的（第 6 节）。
- [ ] 产物路径、大小、版本号记录在案；真机实装+真实触摸验收后再对外报。

## 8. 云构建机方案（国内可用选项对比）

前提判断：**安卓打包可无独显**（编译/Cook/着色器编译吃 CPU+内存+SSD），
但**开发（编辑器视口、烘焙、看场景）需要显卡**。所以分两种买法：
「纯打包机」买大内存多核 CPU 即可；「开发+打包一体机」要带像样独显的
渲染型/图形工作站。UE 首次环境搭建（下引擎几十 GB + 装 VS/工具链 +
首次编译 Cook）估算 4–8 小时量级，之后单次打包随素材量从几十分钟到
数小时——按量计费时这笔时间就是钱，先想清楚再开机。

> 价格说明：以下为 2026-12-31 用公开网页检索到的**估算区间，未在任何
> 云厂商控制台核价**。GPU 云机价格活动波动极大、第三方汇总互相矛盾
> （同一机型能差数倍），下单前必须在官网控制台按地域/镜像/磁盘/带宽
> 重新核价。磁盘（建议 300–500GB SSD）和公网带宽/流量通常另计，
> Windows 镜像可能另收费，关机不释放仍计费（磁盘必计）。

| 方案 | 配置（对 UE 的适配） | 成本估算（未核价） | 适合 | 主要坑 |
|---|---|---|---|---|
| A. 腾讯云 GPU 渲染型 GN7vw（Windows） | 16 核 / 64GB / T4 16GB，预装图形驱动 | 第三方汇总活动价约 ¥998/月、年付约 ¥11,975；按量/竞价口径混乱，估算 ¥2–9/小时 | 开发+打包一体，配置最均衡 | T4 是推理/渲染卡，编辑器视口够用但别指望极致档 Lumen 预览；核价+查库存（部分地域售罄） |
| B. 腾讯云 GPU 计算型 GN7（Windows） | 8 核 / 32GB / T4 16GB | 活动价约 ¥798/月；按量阶梯价有 ¥8.68/小时起的公开口径，也有低得多的活动口径 | 预算优先的打包+轻开发 | 32GB 内存是下限，Cook 大场景可能吃紧；计算型驱动偏 CUDA，图形显示需确认 GRID 驱动/授权 |
| C. 阿里云 EGS gn7i（A10） | 8 核 32GB 起 / A10 24GB（更高档 32 核 188GB） | 按量约 ¥9.5–10.2/小时，包月活动价约 ¥3,200/月起 | 算力强、打包快 | 贵；同样要确认 Windows 镜像与图形驱动；低档 gn6i（T4/4 核/15GB，约 ¥3.55/小时）内存太小，**不适合 UE**，别贪便宜 |
| D. 阿里云无影云电脑图形工作站 | 8 核 32GB/8GB 显存 ~ 16 核 32–64GB/8–16GB 显存（RTX 5880 线） | 公开活动口径约 ¥459–1,115/月（规格/时长包口径不一） | 桌面体验最好，像用一台远程 PC 开发 | 下单前逐项确认：管理员权限、能否装 VS+UE+SDK、数据盘能否扩到 300GB+、文件如何导出、时长包超额计费 |
| E. 纯 CPU 云服务器（Windows，无独显） | 16 核+ / 64GB / 500GB SSD（自选规格） | 未检索到可信统一价，**未核实**，按各厂商通用计算型控制台核价 | 只跑命令行打包/CI，编辑器在本地或不用 | 无显卡：编辑器视口基本不可用、GPU 烘焙不行；适合「代码和资产已就绪、只差出包」阶段 |
| F. 云游戏电脑（顺网/海马/网易云游戏等） | RTX 4060–4090 级，约 ¥0.44–6/小时（公开口径） | 便宜 | 玩游戏 | **不适合开发打包**：通常不能自由装软件/无管理员权限/数据不持久/文件导出受限。Shadow 类服务国内无正式可用渠道（支付/延迟/合规），不列入 |

结论（按当前阶段）：

1. **先借/用一台本地 Windows 电脑**把首次编译+最小关卡+首包跑通——
   骨架代码未编译验证，首次排错要在能随时看编辑器报错的机器上做，
   云机按小时烧钱排错最亏。
2. 必须上云时，首选 **A（腾讯云 GN7vw 16 核 64GB）或 D（无影图形工作站
   16 核 32GB+）** 这类「开发+打包一体」；只差出包时选 E 纯 CPU 大内存机。
   C 算力过剩且贵，F 直接排除。
3. 计费策略：环境搭建+首次全量 Cook 用按量/竞价（竞价有被回收风险，
   重要进度随时存快照/同步回本地）；进入高频出包期再比包月。
   **用完立刻释放或关机并确认计费状态**，磁盘和带宽是隐形账单。
4. 云机操作步骤：选地域（离你近）→ Windows 镜像 → 磁盘拉到 300–500GB SSD
   → 开机后先装显卡驱动（渲染型一般预装）→ 按第 1–2 节装 UE 5.5/VS/Turnkey
   → 同步工程（网盘/对象存储/git，**不要把 keystore 传上云机常驻**）
   → `Check-Environment.ps1` 全绿 → `Build-DevAPK.bat` → 产物下载回本地
   装真机验收 → 给云机打快照/镜像保存环境（下次免重装）→ 释放或关机。
   引擎下载几十 GB，云机带宽选高一点或用厂商内网镜像源，省的时间就是钱。

参考（检索到的公开页面，价格以官网控制台为准）：
腾讯云 GPU 产品页 https://www.tencentcloud.com/zh/products/gpu ；
阿里云 EGS 计费汇总 https://developer.aliyun.com/article/1774119 ；
无影企业版规格价目 https://developer.aliyun.com/article/1804659 ；
云电脑平台价格汇总 https://www.ouyuanquan.com/24600.html 。

## 9. 常见失败与定位

| 现象 | 先查什么 |
|---|---|
| 脚本报找不到引擎 | 装 UE 5.5 并勾 Android；或设 `UE_ROOT` / 传 `-EngineRoot` |
| 首次打开工程编译报错 | 骨架代码未编译验证过，属预期内：看 VS 报错逐个修（API 按 5.5 写），修完再打包 |
| Gradle/JDK 报错 | `JAVA_HOME` 是否指向 Turnkey 的 JDK 17；build-tools 是否误升 35.x |
| `No BuildPlatform found for Android` | 引擎没装 Android 平台文件，Launcher 补勾 |
| Cook 中途爆盘/爆内存 | 磁盘预留 200GB+、内存 32GB+；关掉占内存的程序；云机升规格 |
| Shipping 脚本停下要 keystore | 按第 4 节配签名；只测流水线用 `-AllowDebugSigning`（不可上架） |
| APK 装上黑屏/闪退 | 先看 `adb logcat` 首个致命错误；确认关卡已设为默认地图、GameMode 正确、数据在包内（单包阶段 `bPackageDataInsideApk=True`） |
| 包能装但进战斗卡顿 | PSO 缓存没收集/过期/文件名后缀对不上（第 6 节） |
| 上传商店被拒（版本/签名/targetSdk） | StoreVersion 递增、同 keystore、按当期商店规则改 TargetSDK 后重打重测 |

UAT 完整日志在 `%AppData%\Unreal Engine\AutomationTool\Logs`，
定位时找**第一个** `Error:`，后面的多半是连锁反应。

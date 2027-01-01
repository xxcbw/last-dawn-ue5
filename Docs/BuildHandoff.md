# 《最后曙光 LAST DAWN》构建机交接清单（Build Handoff）

给拿到工程的构建机操作者：照本页从上到下做，每步打勾，不要跳步。
细节手册：`Docs/Packaging.md`（打包）、`Docs/IntegrationChecklist.md`（装配）、
`Docs/MobileArchitecture.md`（手机架构口径）。

## 0. 当前状态（2027-01-01，如实标注）

- 工程：UE 5.5 安卓安装包版，mobile-first（Mobile Forward Renderer + Vulkan、
  arm64-only、ASTC、动态分辨率、烘焙光照为主；Nanite 全档关闭、Lumen 只放极致档实验）。
- 工程文件数：1205 个文件（不含 __pycache__）、约 140 MB（头文件 133 个、cpp 127 个）（2027-01-01 狙击/伤势/食物腐败集成批统计，后续批次会增减，
  以拿到手时实际清点为准）。
- 存档版本 v31（`CurrentSaveVersion=31`，兼容旧档）：v31 新增伙伴犬鞍袋食物新鲜度（`CompanionDogGear.StorageFreshness` 平行数组，旧档 <v31 整段剥离新鲜度、鞍袋物品照常恢复不重置），v30 新增建筑构件升级档位（`BuildingData.Pieces[i].UpgradeTier` 木质/石质/加固，旧档 <v30 档位整段归木质、建筑照常恢复不重置），v29 搜刮刷新点数组+伙伴犬装备（旧档 <v29 整段跳过），v28 游商声望+瞭望塔，v27 新增伤势
  （`WoundData` 出血/骨折/恢复进度）+ 食物新鲜度（`BackpackFreshnessData`
  背包平行数组、`ChestFreshnessData` 储物箱按 ChestId，旧档 <v27 整段
  跳过不清活状态），v12 新增储物箱
  内容（`WorldData.StorageChests` 按 ChestId 对号）+ 成就
  （`AchievementData` 已解锁+累计进度）落盘，v13 新增伙伴犬
  状态（`WorldData.CompanionDog` 收服/血量/饥饿/模式/倒地/
  位置，全图一只；旧档 <v13 跳过犬恢复、不重置已收服犬），
  v14 新增游商当日库存（`WorldData.WanderingTrader` 剩余量+
  刷新日，旧档 <v14 跳过、黎明刷新正常生成，同日读档不刷货），
  v15 新增净水器（`WorldData.WaterPurifiers` 按 PurifierId 对号，
  旧档 <v15 跳过），v16 新增辐射值+摩托车
  （`WorldData.RadiationData` 全局辐射值静态共享口收集/恢复、
  `WorldData.Motorcycles` 按 MotorcycleId 对号，旧档 <v16
  整段跳过、不清活辐射不重置车），v17 新增电力+武器改装+
  营地繁荣度（`WorldData.Generators`/`ElectricFences` 按 Id
  对号、`WeaponModData` 四槽方案、`ProsperityData` 历史最高+
  已领，旧档 <v17 整段跳过、不重置活状态；恢复顺序发电机→
  围栏→改装→繁荣度最后），v18 新增技能熟练度+自动弩塔
  （`SkillData` 五项技能累计经验、`WorldData.AutoTurrets`
  按 TurretId 对号恢复耐久/弹仓，旧档 <v18 整段跳过），
  v19 新增睡眠记录（`SleepData.LastSleptDay`，旧档 <v19
  跳过、不清当前会话已睡记录），v20 新增搜刮点
  （`WorldData.ScavengePoints` 按 PointId 对号恢复剩余物资/
  冷却，旧档 <v20 整段跳过、搜刮点保持初始满物资），
  v21 新增探照灯（`WorldData.Searchlights` 按 SearchlightId
  对号恢复耐久，旧档 <v21 整段跳过、不重置活灯），
  v22 新增图鉴+血月+快速旅行（`CodexData` 已解锁条目、
  `BloodMoonData` 预警/存活锚点、`FastTravelData` 路牌解锁
  集合，旧档 <v22 整段跳过、不重置活状态；新游戏清路牌
  静态集合防串档），v23 新增每日委托刷新锚点
  （`QuestData.DailyCommissionDay`，定义按天种子重生成不落盘，
  旧档 <v23 保留会话锚点不覆盖，见 Docs/DailyCommissions.md），
  v24 新增畜牧围栏（`WorldData.LivestockPens` 按 PenId 对号
  恢复物种/数量/饱腹/产出，旧档 <v24 整段跳过、不重置活围栏，
  见 Docs/LivestockPen.md），v25 新增携带动物
  （`WorldData.CarriedAnimalSpecies` 单物种枚举，旧档 <v25
  整段跳过、不重置当前携带，读档不刷野生实体，新游戏清携带），
  v26 新增死亡遗物包+捕兽陷阱（`WorldData.DeathCache` 单字段
  存唯一遗物包/剩余秒数离线不扣、`WorldData.SnareTraps` 按
  TrapId 对号，旧档 <v26 整段跳过、不重置活包/活陷阱，新游戏
  清会话遗物包）；空投事件不进存档、不升版本。版本口径与迁移见
  `Source/LastDawn/Systems/LDSaveGameEx.h/.cpp`。
- **代码未在任何 UE 环境编译验证过，没有 APK/AAB 产物。** 生成工程的机器
  无显卡、编不了 UE5；第一次编译大概率要修 API/配置报错，属预期内，
  修完把报错与改法回传，不要把「工程包」当「安装包」汇报。
- 公众 v58（抖音投稿冻结版）与本工程无关，不要动、不要混包。
- 包名 `com.lastdawn.game`，MinSDK 26 / TargetSDK 35，横屏全屏。
- 目标机 REDMI K90 Max（天玑 9500，屏幕 2772×1280）。

## 0.5 第一步：工程预检（拿到工程先跑，装工具链之前就能跑）

- [ ] 纯标准库 Python 3，不需要 UE，先确认拿到的工程完整自洽：

```bat
python Tools\Packaging\preflight_project.py
```

  它查工程本身（`.uproject` 插件/目标平台、Config 关键键与默认地图三处
  一致性、Source 计数与静态审计、Content 音频/图标/授权、装配 17 步脚本、
  签名是否仍是 example 模板），逐项 PASS/WARN/FAIL，有 FAIL 退出码非 0、
  先修 FAIL。WARN 分三类：【待装配生成】是 `.uasset` 蓝图/`.umap` 地图等
  要在编辑器跑第 3 节 17 步才生成的资产，仓库里本来就没有、不是丢文件；
  【待现场处理】是 keystore、图标安装等现场做的事；【注意】逐项确认。
  机器环境（引擎/VS/JDK/SDK/NDK）不在它范围，仍按第 1 节跑
  `Check-Environment.ps1`，两者互补。装配完成后可用 `--strict` 要求全绿
  才打包。预检全绿不等于能编译/能打包/真机能玩，那三步仍以第 2/5/6 节为准。

## 1. 机器与工具链（一次性）

- [ ] Windows 10 64 位较新版 / Windows 11；SSD 空闲 ≥150 GB（舒服 300 GB）；
      内存 ≥32 GB（64 GB 舒服）；安卓打包本身不吃独显，编辑器/烘焙要像样显卡。
- [ ] Epic Games Launcher 安装 **Unreal Engine 5.5**，安装选项勾 Android 平台支持。
- [ ] **Visual Studio 2022 17.10+**，工作负载「使用 C++ 的游戏开发」，
      MSVC 14.38+、Windows 11 SDK 10.0.22621、.NET 8。
- [ ] 安卓工具链让 **Turnkey** 装，不要手拼版本：编辑器内
      Project Settings → Platforms → Android 按提示装，或命令行跑
      `<引擎目录>\Engine\Extras\Android\SetupAndroid.bat`，接受 SDK 许可。
      预期版本：JDK 17、SDK 平台 android-34 + android-35（后者与
      `TargetSDKVersion=35` 对齐，Turnkey 没装就 sdkmanager 补装
      `platforms;android-35`）、build-tools 34.0.0（别升 35.x）、NDK r25b 线。
      装完重开终端（`JAVA_HOME` / `ANDROID_HOME` / `NDKROOT` 生效）。
- [ ] 多个 UE/JDK 共存时设环境变量 `UE_ROOT` 指向 5.5 引擎目录，
      或给脚本传 `-EngineRoot`；脚本路径全部走变量/相对定位，不写死个人路径。
- [ ] 跑环境自检并修掉全部 `[MISS]`（`[WARN]` 为 Dev APK 非必需项：
      正式 keystore、独显、已连接手机）：

```bat
powershell -ExecutionPolicy Bypass -File Tools\Packaging\Check-Environment.ps1
```

  退出码 0 = 无 `[MISS]`；非 0 先按输出自上而下修，不要硬打。

## 2. 编译 C++（第一道关）

- [ ] 双击 `LastDawn.uproject`，提示缺模块选「是」编译；或右键
      Generate Visual Studio project files 后用 VS 编译 Development Editor。
- [ ] 编译报错逐个修（API 按 5.5 写但从未编译过）；只改到能编译，
      不要顺手改玩法数值/架构口径，改动清单回传。
- [ ] 编辑器能打开、Python Editor Script Plugin 已启用（工程已预置）。

## 3. 一键装配 17 步（run_all_setup.py，顺序不可换）

前置：C++ 编译成功。先保存当前关卡（第 14/15/16/17 步会切换关卡）。
编辑器内执行：

```python
exec(open(r"<工程路径>/Tools/EditorScripts/run_all_setup.py", encoding="utf-8").read())
```

| 步 | 脚本 | 做什么 |
|---|---|---|
| 1 | `import_cc0_assets.py` | 导入 CC0 网格/贴图（蓝图步的地基） |
| 2 | `import_audio_assets.py` | 导入音频 Catalog 25 件（另燃烧循环非 Catalog）（软引用约定路径，导入即生效） |
| 3 | `import_item_icons.py` | 导入自制物品图标 87 件（`Content/UI/Icons` PNG → `/Game/UI/Icons/T_Icon_<ItemId>`，背包/快捷栏经 `ResolveIcon` 取图；任一 PNG 缺失整批中止） |
| 4 | `setup_mesh_lods.py` | 导入网格 LOD/HLOD/碰撞装配（小/中/大/建筑 2~4 级、Nanite 关、简单碰撞；首次建议先 LIMIT=10 小批抽查） |
| 5 | `setup_animation_blueprints.py` | 主角/感染者 ABP 壳（角色蓝图要引用，须先于第 6 步） |
| 6 | `setup_character_blueprints.py` | `BP_PlayerSurvivor` / `BP_Infected_*` |
| 7 | `create_npc_blueprints.py` | `BP_NPC_*` 五名 NPC（依赖第 1 步幸存者网格） |
| 8 | `create_building_blueprints.py` | `BP_Build_*` 七件建造构件正式模型蓝图（PieceClass 由 C++ 按约定路径自动接线，见 Docs/BuildingBlueprints.md） |
| 9 | `create_lootdrop_blueprint.py` | `BP_LootDrop` 掉落物蓝图（C++ 基类自带分类网格，蓝图覆写软引用供美术调整，见 Docs/LootDropBlueprints.md） |
| 10 | `create_wasteland_material.py` | 末世化母材质 `M_Wasteland_Master` + 五实例（混凝土/锈金属/枯木/地面土/载具锈漆；只建材质，不自动换网格材质槽） |
| 11 | `create_ghost_material.py` | 建造 ghost 半透明父材质+合法/非法实例（C++ 软引用，缺失回退实色） |
| 12 | `create_weather_material.py` | 天气粒子母材质 `M_Weather_Particle` + 程序化软边贴图 `T_LD_WeatherSoftDot`（LDWeatherVisuals 默认父材质，见 `Docs/WeatherMaterial.md`） |
| 13 | `create_water_material.py` | 专用水面材质 `M_LD_WaterSurface`（Translucent/Unlit/双面+Fresnel 微光，参数与 LDWaterVolume 代码同名，见 `Docs/WaterSystem.md`） |
| 14 | `create_main_level.py` | 建/补 `L_Main` 骨架与剧情据点摆放（GameDefaultMap 指向此图） |
| 15 | `ld_generate_camp01.py` + `create_main_level.py` | 营地 `LD_Camp01` 不存在才生成，再幂等补剧情/据点摆放 |
| 16 | `../Level/place_fast_travel_signs.py` | 切回 `L_Main` 摆八牌快速旅行路牌 FT_CAMP+FT_RUIN…FT_CORE（坐标偏移点，正式地形落位后逐牌确认不埋墙/不悬空/不挡主路；真类未编译时摆占位，编译后重跑替换） |
| 17 | 校验 | ABP 校验 + 预期资产存在性复查（含音频 Catalog 25 件与图标 87 件）+ `ld_validate_camp01.py` 营地校验 |

- [ ] 17 步汇总无失败（失败即停，看停在哪步与各脚本日志前缀；
      幂等可重跑，重跑会重置蓝图默认值，手改事件图/状态机不动）。
- [ ] 第 1 步 glTF 无产出时，先确认 Interchange 插件启用状态再排查。
- [ ] 手动收尾（汇总会逐项列）：AnimBP 状态机接线、WeaponSocket 挂点、
      感染者组件/Data 填充、音频试听、烘焙光照、NavMesh Build Paths、
      导入网格材质槽逐件换末世母材质实例、GameMode/刷怪引用切到蓝图类。
      `GameDefaultMap` 现指 `L_Main`；`LD_Camp01` 生成了也不会自动进包，
      正式关卡切换前不要改默认地图指向未校验的图。

## 4. PIE 冒烟（打包前）

- [ ] PIE 能进 `L_Main`、主角能动、HUD 出现（摇杆/战斗按钮/物品栏）。
- [ ] Output Log 无持续刷屏的 Error；有就先修再打包，别把问题带进包里猜。

## 5. 打 Development APK

- [ ] 双击 `Tools\Packaging\Build-DevAPK.bat`（本体 `Build-Android.ps1`，
      RunUAT BuildCookRun：ASTC / arm64 / Vulkan；首次含 C++ 编译+全量 Cook，慢属正常）。
      等价裸命令见 `Docs/Packaging.md` 第 3 节。
- [ ] 产物在工程根 `Packaged\Android\<时间戳>-Development\`；
      脚本结束打印实际找到的 .apk 路径与大小，找不到会报错退出——
      **以磁盘上真实 .apk 为准，没有产物不算打包成功。**
- [ ] 签名：Dev APK 用 debug key 即可，不需要正式 keystore。
      Shipping AAB 才需要：`Tools\Packaging\Make-Keystore.bat` 交互生成
      自己的 keystore（仓库无真密钥无密码），按 `Tools/Packaging/signing.example.ini`
      与 `Docs/Packaging.md` 第 4 节填 Distribution Signing；
      `.keystore` 与填了密码的 `Config/DefaultEngine.ini` 不进任何共享仓库，
      云构建机上用完即删、不要留在快照里。

## 6. 装 REDMI 真机实测（验收以此为准）

- [ ] REDMI K90 Max 开开发者选项+USB 调试，`adb devices` 可见后
      `adb install -r <the .apk>`（或打包时加 `-Install`）。
- [ ] 真实触摸验收（桌面鼠标探针不算）：

### 验收标准（默认均衡档打开即应成立）

- [ ] **横屏全屏**：进游戏直接全屏横屏，不用手动点全屏、无黑边错位。
- [ ] **默认均衡档可见末世感**：不切极致档、打开就是灰黄低饱和、尘霾废墟、
      锈车枯树裂地、篝火暖光对冷灰外界；不是鲜艳网游色，也不是白膜/空场景。
      默认均衡档实际数值：动态约 1920×864~2218×1024、近景 2K、阴影 2048、
      目标 60 帧不烫。极致档（手动）原生 2772×1280、主角/武器 4K、阴影 4096、
      Lumen 实验，接受掉帧发烫——汇报分清两档，不拿极致规格冒充默认体验。
- [ ] **战斗按钮主界面常驻**：攻击/技能等战斗按钮一直在主界面，
      不进侧边收纳盒；收纳盒只放地图/聊天/设置等非战斗功能且盒内可点不遮挡。
- [ ] **物品栏屏幕中间正下方**：《我的世界》式物品栏居中贴底，
      真实触摸能点选/切换，不被摇杆或战斗按钮挡住。
- [ ] 主角是与感染者明显区分的正常人类；移动/疾跑/跳跃/攻击/采集可操作。
- [ ] **帧率与发烫**：默认均衡档连续游玩记录帧率与机身发烫情况
      （时长、场景、是否掉帧）；锁帧/保帧/热降级提示默认关、静默降级，
      不应弹窗打扰。是否不烫只认真机实测，不凭探针宣称。
- [ ] 黑屏/闪退先看 `adb logcat` 首个致命错误，再查默认地图/GameMode/包内数据
      （见 `Docs/Packaging.md` 第 9 节对照表）。

## 7. 回传清单（做完发回）

- [ ] `Check-Environment.ps1` 输出（全绿截图/文本）。
- [ ] 首次编译报错与改法清单（改了哪些文件、为什么）。
- [ ] 17 步装配汇总（停/过哪步、手动收尾还剩什么）。
- [ ] APK 真实路径、大小、打包耗时；装机截图/录屏（默认均衡档画面、
      HUD 布局、横屏全屏）。
- [ ] 真机帧率/发烫记录与 logcat 首个致命错误（如有）。
- [ ] 未验项明说未验：没装机不说能玩、没测温不说不烫、没出包不说已打包。

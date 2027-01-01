# 集成清单（2026-12-31 六线并行后）

工程现状：1147 文件、约 139MB（2027-01-01 投掷物/涉水/背包整理集成批清点，不含 __pycache__；文件数随并行批漂移）。代码未编译验证，
本机无 UE 环境；以下顺序在装有 UE5.5 的电脑上执行。

## 文档索引
- `Docs/MobileArchitecture.md` 手机架构；`Docs/ArtDirection.md` 末世感美术；
  `Docs/Story.md` 背景故事；`Docs/AssetManifest.md` 素材清单与许可；
  `Docs/LevelGuide.md` 关卡生成；`Docs/Packaging.md` 打包与云构建；
  `Docs/InfectedBlueprints.md` 感染者蓝图 DamageReceiver 防重复
  （C++ 构造已挂，蓝图不要再手动加，含编辑器检查步骤）；
  `Docs/NpcBlueprints.md` NPC 蓝图装配。

## 集成顺序
1. 打开工程编译 C++（含 Combat/UI/Systems/World/NPC/Audio 子目录，2027-01-01 集成批共 112 头 + 106 cpp），
   按报错逐个修；各子目录 README 有集成点与已知风险。
2. ✅ 代码已接（2026-12-31 集成批）：主角构造挂齐 Combat/DamageReceiver/
   Inventory/Crafting/Building/Quest/Story；Attack 有武器转发战斗组件、
   空手扇形兜底，补 Attack Released + Reload(R) 绑定。
3. ✅ 代码已接：ALDHUD BeginPlay 创建 TouchHUDClass 控件并 BindToPlayer/
   BindDayNight；蓝图未设时 Canvas 占位兜底，设了自动停占位。
4. 导入素材：Content/Characters/OpenSource 幸存者作主角/NPC，
   Content/Infected/OpenSource 僵尸作感染者；按 AssetManifest 第 4 节设置
   ASTC/LOD/碰撞，材质压饱和走末世色调。
5. 跑 Tools/EditorScripts/ld_generate_camp01.py 生成营地关卡，
   ld_validate_camp01.py 校验；烘焙光照、Build Paths 生成 NavMesh。
6. ✅ 代码已接：昼夜边沿自动 StartRaid(DayCount)/EndRaid()（bAutoNightRaid
   可关）；GameMode 存读优先 LDSaveSubsystem 异步接口，旧同步路径兜底。
7. ✅ 代码已接（2026-12-31 16:39 批）：Enhanced Input 迁移完成——Build.cs 链接
   EnhancedInput、DefaultInput.ini 切 EnhancedPlayerInput/EnhancedInputComponent、
   主角运行时建 IA/IMC（WASD+鼠标+手柄、跳/疾跑/攻击/换弹/交互/手电/Q 用物品/
   数字键 1-8 选物品栏），旧轴映射已删防双份触发；触屏 HUD 接口不变。
8. ✅ 代码已接（2026-12-31 热降级批）：LDThermalMonitor 真接安卓 Thermal
   JNI（此前恒返回 0 且从未被生成，降级是死代码）；GameMode 开机按
   DefaultGame.ini 应用默认档并自动生成热监控；LDQualitySettings 改为
   基线+热叠加（分辨率->阴影/雾->粒子/视距，Step=0 精确恢复，极致档
   过热临时开动态分辨率保命）；DeviceProfiles 同步动态分辨率开关。
   未编译验证，首次编译重点看 Android JNI 头文件与 GetGameActivityThis。
9. Tools/Packaging/Check-Environment.ps1 自检 → Build-DevAPK.bat 出包 →
   装 REDMI 真测帧率/发烫/触摸；Shipping 走 Build-ShippingAAB.bat。
10. ✅ 静态审计批（2026-12-31）：新增 Tools/Audit/audit_compile_risks.py
    （可重复跑，查 #pragma once、generated.h 位置、cpp 首 include、
    模块依赖、缺引擎头、重复类名、插件/Build.cs 一致性）；首跑
    0 ERROR / 39 WARN，补齐缺失 include 后 0 / 0（当时 52 头 + 46 cpp；2026-12-31 晚复跑 62 头 + 56 cpp 仍 0/0）。
    仍未真编译，首次编译重点：LDThermalMonitor 的 Android JNI 头与
    GetGameActivityThis（UE5.2/5.4 有同款用法先例，5.5 无确证）、
    UHT 语义与 API 签名、链接符号。

11. ✅ 剧情定稿对齐批（2026-12-31）：Systems 默认表已落定稿口径——
    章节 CH1~CH6、NPC NPC_SHEN/TANG/CHUI/LIN/MAN、碎片 FRAG_01~40、
    结局 ENDING_A/B/C、Story.md §3.2 变量计数器；DataTable 行名须用
    此口径。✅ Reach 调用方已接（2026-12-31 Reach 批）：
    `World/LDReachTrigger` 八区各一、以 ZONE_ 区域 Id 调
    `ULDQuestComponent::NotifyReached`（无 Tick、只认主角、同一次
    停留只报一次、离区重置、区内接任务靠任务更新复查），
    `create_main_level.py` 幂等摆放 8 个（坐标对齐营地篝火/七区
    据点中心、占位标记自动替换），`ld_validate_camp01.py` 校验
    八区齐全唯一 + bRepeatable=false。未编译、未在编辑器/PIE 实跑；
    `ld_generate_camp01.py` 的重建保留名单 `PRESERVE_STORY_CLASSES`
    已含 LDReachTrigger 真类（2026-12-31 20:02 批补齐，另有 label
    前缀与占位 tag 两路保留），FORCE_REBUILD 不会删掉八区触发器；
    重建后仍建议重跑 create_main_level.py 幂等核对/补齐、再跑校验。
    待集成：终局抉择 UI 写 mother_choice（1 LEAVE/2 SEAL/
    3 DESTROY）并按 §3.3 做 OR/降级判定后调 AchieveEnding；建造补写
    camp_defense_level、NPC 存活写 camp_population、清剿写
    zones_cleared；CH4 抗体抉择 UI 写 antibody_sample。
12. ✅ 安卓生命周期批（2026-12-31）：切后台自动存档（5 秒节流、走
    异步子系统）、回前台静默；手动选画质档持久化到用户设置 ini，
    开机优先已保存档、无记录用默认均衡档；死亡 2.5 秒营地重生闭环
    （清速度/感染者仇恨/落盘）+ 读档尸体兜底。注意：设置 UI 须调
    ApplyTierAndPersist 才落盘；后台异步写若真机丢档改同步写。
13. ✅ 重生点坐标批（2026-12-31）：`ALDGameMode.CampRespawnLocation`
    默认值已设为营地 PlayerStart 坐标 (-1250, 0, 130)（南门内侧面朝
    篝火，Z 在胶囊半高 96 之上不埋地），与两个生成脚本的
    `PLAYER_START_LOCATION` 常量及校验脚本期望值四处同口径，不再需要
    关卡里手工设坐标。兜底：该值被设为 ZeroVector 时运行时找带
    `LD_PlayerStart` tag 的 PlayerStart，找不到退回原点上方 130cm。
    编辑器需确认的一步：World Settings 只存 GameMode 类引用、无
    per-level 实例，生成脚本只能当场对齐 CDO 并回读（原生类 CDO 改动
    不存关卡）；若要重生点偏离默认值，须做蓝图子类在 Class Defaults
    改 `CampRespawnLocation`（或设 ZeroVector 跟随 PlayerStart）并把
    World Settings GameMode 指向该子类。校验脚本已加 PlayerStart
    tag/坐标一致性检查。未在编辑器实跑、未编译。
14. ✅ CC0 素材一键导入脚本（2026-12-31）：
    Tools/EditorScripts/import_cc0_assets.py 覆盖 514 个网格
    （骨骼 62/静态 452），幂等跳过已导入、贴图上限默认 2K
    （ALLOW_4K_EXTREME 时主角/武器 4K）、LOD/碰撞批量设置，
    用法见 AssetManifest.md 第 8 节。未在编辑器实跑；Python 插件
    已在 .uproject 预置启用，首次建议 LIMIT=5 试导。
15. ✅ 构建机一键装配脚本（2026-12-31）：新增
    Tools/EditorScripts/setup_animation_blueprints.py（主角/感染者
    ABP 壳绑骨骼、探 Idle/Walk/Run/Attack/Hit/Death 序列、打印
    状态机手动接线清单，含 Speed/IsAttacking/IsDead 变量与过渡
    条件；附 validate_animation_blueprints 只读校验）、
    setup_character_blueprints.py（BP_PlayerSurvivor 父类
    LDPlayerCharacter 用 Shaun 网格、BP_Infected_Basic/Chubby/
    Arm/Ribcage 父类 LDInfectedCharacter 用 Zombie_* 网格，写
    网格/anim_class/胶囊尺寸/感染者数值，探测式只加种类组件
    （受击组件 C++ 构造已挂、蓝图不要重复加，脚本只读检测重复
    并列手动清单，见 Docs/InfectedBlueprints.md），
    检测 WeaponSocket 挂点并列手部骨名）、run_all_setup.py
    （总入口 17 步，顺序：import_cc0_assets → import_audio_assets →
    import_item_icons → setup_mesh_lods → setup_animation_blueprints →
    setup_character_blueprints →
    create_npc_blueprints → create_building_blueprints →
    create_lootdrop_blueprint → create_wasteland_material →
    create_ghost_material → create_weather_material →
    create_water_material → create_main_level → 营地关卡
    （LD_Camp01 不存在才 ld_generate_camp01 生成、已存在跳过，
    随后补剧情/据点摆放）→ 快速旅行路牌摆放
    （place_fast_travel_signs，切回 L_Main 摆七区路牌）→ 校验，
    失败即停+日志汇总，各步可关）。
    构建机装配顺序即 run_all_setup.py 17 步（前置：C++ 编译成功、
    启用 Python 插件、先保存当前关卡）。
    仍须手工（脚本如实标注、不假装完成）：①AnimBP 状态机接线
    （Python 无 AnimGraph 接口，5 个主角/感染者 ABP + 4 个 NPC
    ABP 照脚本清单手动搭）；②WeaponSocket 挂点在主角骨骼右手骨
    手动建并微调；③感染者种类组件若自动加失败手动加（受击组件
    C++ 已挂不要手动加，旧蓝图多余的按 InfectedBlueprints.md
    手动删），种类 Data/SpitProjectileClass 手动填、掉落物类填
    在原生 DamageReceiver 的 Details；④烘焙光照、Build Paths
    生成 NavMesh；⑤导入网格材质槽逐件换末世母材质实例（母材质+五实例
    第 10 步自动建，换槽手动）；⑥GameMode Pawn/刷怪引用
    切到 BP_PlayerSurvivor/BP_Infected_*（现关卡摆 C++ 真类无
    网格）；⑦逐蓝图核对朝向/脚底/胶囊、PIE 实测。
    三脚本均未在编辑器实跑，只过 py_compile 与无 unreal 干跑。

16. ✅ 首次编译/打包就绪核查批（2026-12-31 晚）：①Check-Environment.ps1
    查错 Vulkan 键名（bEnableVulkan→bSupportsVulkan，此前恒 [MISS]），
    补查 Vulkan 默认/横屏/无 x86_64；②.uproject 预置启用
    PythonScriptPlugin + EditorScriptingUtilities（编辑器专用，
    run_all_setup 前置，不进安卓包），Docs 同步；③DefaultEngine.ini
    补 GameMapsSettings：EditorStartupMap/GameDefaultMap=L_Main、
    GlobalDefaultGameMode=LDGameMode——此前无默认地图且无 MapsToCook，
    Cook 可能不含游戏关卡；改以 LD_Camp01 为正式关卡须两行一起改
    并重 Cook（见 LevelGuide 第 3 节第 6 步）；④Config 两处
    ECVF_SetByGameSetting 过期注释已按 C++ 现行 ECVF_SetByCode 修正。
    核查确认无误：Build.cs 依赖（EnhancedInput/UMG/Slate/AIModule/
    NavigationSystem/GameplayTasks + 安卓 Launch）与实际 include 对齐、
    Target.cs 双目标、Config 三档/横屏/Vulkan/arm64 口径、
    run_all_setup 脚本齐全（其后已扩为八步，见第 15 条）且后置资产路径与子脚本产物一致、
    Packaging 脚本引用路径齐全。仍须编辑器确认：默认地图资产生成后
    Cook 是否含图、TargetSDK 35 与编译 SDK 34 的 Gradle 组合、
    AndroidFileServer 在 Shipping 包的权限（Play 可能报前台服务
    权限，上架前评估禁用）、沉浸式全屏与 DefaultTouchInterface
    的 ini 键名（Config 已标注待确认）。
17. ✅ UI 错误音 + 感染者防重复批（2026-12-31 晚）：`PlayUIError`
    目录软引用 `/Game/Audio/UI/SC_UIError.SC_UIError` 与预加载
    此前已在，现接真实失败分支——快捷栏空格点选/空格长按拖拽/
    无效拖放落点、设置点已选当前档、终局/抗体抉择重复点击、
    设置面板创建失败；制作/建造 UI 已于同日晚落地
    （UI/LDCraftBuildWidget，收纳盒入口），其点击失败处已接
    PlayUIError，CanCraft/CanPlace 查询本身不播音。
    感染者 `DamageReceiver` 已由 C++ 构造挂好，蓝图子类不要
    再手动加同类组件（重复会导致 FindComponentByClass 取向
    不定、双倍扣血/双份掉落）；`ALDInfectedCharacter::BeginPlay`
    已加守卫销毁多余组件并打 Error 日志，编辑器检查步骤见
    `Docs/InfectedBlueprints.md`；装配脚本/Combat README 的旧
    口径已同步为「C++ 已挂、蓝图不要再加」。未编译、未在编辑器/
    PIE 实跑。

18. ✅ 首次编译前全工程静态深查批（2026-12-31 晚）：65 头 + 59 cpp
    全量复查——include 路径/UCLASS·USTRUCT·UENUM·UINTERFACE 与
    GENERATED_BODY、动态多播委托参数类型（均为 BlueprintType 枚举/
    结构体或内置类型）、BlueprintAssignable/Callable 暴露类型、
    AddDynamic/AddUniqueDynamic 全部回调均有 UFUNCTION()、无
    BlueprintCallable 重载、BlueprintNativeEvent 均有
    _Implementation、104 处 override 签名逐项核对；
    audit_compile_risks.py 复跑 0 ERROR / 0 WARN。Config 三档与
    LDQualitySettings.cpp GetBaseline 逐项程序化对齐（流畅
    50%~58%≈1386×640~1600×720/阴影 1024；均衡默认
    69%~80%≈1920×864~2218×1024/近景 2K/阴影 2048/60 帧；
    极致原生 2772×1280/4K/阴影 4096/Lumen 实验、动态分辨率关），
    Mobile Forward（r.Mobile.ShadingPath=0）+Vulkan 默认+arm64-only
    +ASTC（-cookflavor）口径一致。run_all_setup.py 八步顺序与子脚本
    入口约定（自动运行/LD_SUPPRESS_AUTORUN/main 返回 dict/
    validate_animation_blueprints）、LEVEL_PATH 精确替换恰好一处、
    后置资产路径、导入源目录与音频 Catalog 11 件源文件均真实存在；
    全部编辑器脚本 py_compile 通过、无 UE 干跑只打印计划。本批小修：
    MobileArchitecture.md 三处口径（ASTC 靠 cookflavor 非纹理组选、
    Nanite 全档关非极致实验、DeviceProfile 自动分档 Low=流畅
    Mid/High=均衡封顶极致永不自动）、Packaging.md 八步顺序简称。
    首次编译最可能爆的点排序（静态无法证伪，逐项在构建机核）：
    ①LDThermalMonitor 安卓 JNI 头/签名（仅安卓目标暴露，编辑器
    编过不代表安卓编过）；②UHT 语义（多类同头、接口
    MinimalAPI、BindWidgetOptional TObjectPtr、委托 const 引用
    结构体参数）；③Enhanced Input 运行时建 IA/IMC 的触发器/修饰符
    API 与 BindAction 重载匹配；④UMG NativeOn* 签名与 Slate 绘制
    API；⑤编辑器 Python API（Interchange glTF 导入、AnimBlueprint
    工厂、SubobjectDataSubsystem）与资产实际产出路径；
    ⑥ini 键名待编辑器回写确认项（沉浸式全屏、
    DefaultTouchInterface、ProjectID）。仍未真编译、无 APK。

19. ✅ 收纳盒三死按钮接真面板批（2026-12-31 晚）：「地图/聊天/任务」
    此前只广播 `OnDrawerEntryClicked`、无监听方，点击无反应；现新增
    `UI/LDQuestLogWidget`（主线/NPC 委托/营地委托分组、目标计数、
    奖励摘要、顶部曙光一日，绑任务委托事件刷新）、
    `UI/LDWorldMapWidget`（内嵌放大版小地图复用真实标记、八区名单
    实读据点清剿状态、查不到显示「未探明」、打开期间 1Hz 位姿
    定时器关闭停表）、`UI/LDRadioLogWidget`（「聊天」条目打开；
    单机无联机聊天后端，如实为营地电台日志并底部注明，日志行按
    章节/曙光天数/清剿数/NPC 委托链/夜袭存活真实状态生成）。
    HUD 六面板互斥（`CloseAllPanels`，含暂停/死亡流程层打开时
    全关）、懒创建 1400×880 居中、创建失败播 `PlayUIError`；
    `OnDrawerEntryClicked` 保留兼容但无条目再走它。纯 C++ UMG、
    无 Tick、战斗按钮常驻与物品栏布局不动。未编译、未 PIE/
    真机验证（滚动列表手感、地图标记放大效果、1Hz 位姿跟随
    待构建机/真机核）。

20. ✅ 睡眠/床铺休息批（2027-01-01）：新增 `World/LDBedroll`
    可交互床铺（程序化低模床垫+枕头+毯子、灰黄染色、无 Tick）；
    仅夜晚可睡，夜袭进行中/18m 内有活感染者/今晚已睡拒绝并
    Toast 说明，白天提示不跳时；睡后经新增
    `ALDDayNightCycle::SkipToDawn` 跳黎明并走自然黎明同序
    结算（曙光一日/夜袭存活/采集再生，不绕过）；恢复体力回满+
    生命+25%+体温中性，代价饱食-12/水分-15 钳 0；成就
    「长夜好眠」首次睡眠解锁（当时成就总数 15，现 16）；存档升 v19
    （SleepData.LastSleptDay，旧档 <19 跳过恢复默认 0，审计
    脚本 S3 同步）；主角 Interact 射线分支接床铺+Toast；
    create_main_level.py 篝火东北（420,420）摆营地床铺
    LD_Bedroll_Camp（探真类/占位标记同工作台口径，脚本未在
    编辑器实跑）、ld_generate_camp01.py 保留名单含本类。
    规则数值与未验项见 Docs/SleepSystem.md。未编译、未 PIE/
    真机验证；自动夜袭整夜进行中不能睡的体验待真机确认。

## 还差什么才能真机测试
- 一台装 UE5.5+VS2022 的电脑（或云构建机，见 Packaging.md 对比）完成首次编译。
- 模型导入与蓝图装配已有 run_all_setup.py 一键串起（第 15 条），
  但未在编辑器实跑；动画状态机接线、WeaponSocket 挂点微调、
  感染者种类组件/Data 填充（受击组件 C++ 已挂）、烘焙光照、
  NavMesh 仍须手工（清单见
  第 15 条）。
- 签名 keystore（Make-Keystore.bat 现场生成，不进仓库）。
- 真机验证：60 帧与温度、触屏手感、安全区、极致档实际渲染。

# 《最后曙光 LAST DAWN》关卡指南：LD_Camp01 一键生成 / 烘焙 / 手机档位

关卡线交付：UE Python 编辑器脚本一键生成最小可玩关卡 `LD_Camp01`
（晨光营地 + 沉陷街区外围），打开工程跑脚本即有场景，不用手摆。

> ⚠️ 如实标注：脚本在本机（无 UE、无显卡）编写，**未在 UE 编辑器里实跑验证**。
> API 按 UE 5.5 Python 文档写，拿不准的属性名全部 try/except 兜底，
> 失败打 `[LD-Level][WARN]` 不中断。本地只做了语法检查 + stub 掉 `unreal`
> 模块的逻辑跑通（生成 432 个 Actor、校验 53 PASS / 1 WARN）。
> 第一次在装有 UE5 的电脑上跑，请对照 Output Log 逐条核对 WARN。

相关文档：美术定调 `Docs/ArtDirection.md`、背景故事与环境叙事
`Docs/Story.md`（§5 碎片清单）、手机架构 `Docs/MobileArchitecture.md`。

## 1. 文件清单

| 文件 | 作用 |
|---|---|
| `Tools/EditorScripts/ld_generate_camp01.py` | 一键生成关卡（新建/重建、摆景、灯光、玩法 Actor、保存） |
| `Tools/EditorScripts/ld_validate_camp01.py` | 校验关键 Actor 是否齐全，打印 PASS/WARN/FAIL 报告（只读） |
| `Docs/LevelGuide.md` | 本指南 |

脚本运行时自动创建的资产（不用手建）：

- `/Game/Maps/LD_Camp01` —— 关卡本体
- `/Game/Environment/Materials/Placeholder/M_LD_*` —— 33 个占位材质
  （低饱和灰黄/灰绿 + 锈橙色板，已存在则复用不覆盖）

## 2. 生成的关卡里有什么

坐标约定：UE 单位 cm，+X 北、+Y 东，篝火在原点，大门朝南（-X），
破损公路从大门向南延伸，倒塌高架横跨公路。地面 400m×400m。

```
                    北 (+X)
        废墟02(-75,55)        电台塔地标(152,124)      废墟03(92,72)
   枯树/岩石/枯草散布（ISMC）        废墟01(65,-45)★涂鸦墙
              ┌─ 晨光营地 34m×34m ─┐
   废墟04     │ 木屋★电台  篝火  房车★信件 │      废车/广告牌
   (-62,-82)  │ 帐篷×3 瞭望塔 围墙 南门  │
              └──────┬───────────────┘
                  破损公路（裂地/积水/电线杆列，★断线火花）
              ★旧广告牌(-65,10)   倒塌高架(-90,0)   废墟05(24,-112)
                    南 (-X)        （括号内为米，★=剧情/氛围埋点）
```

- **晨光营地**：篝火（石圈/柴堆/余烬自发光 + 暖光点光源）、帐篷×3、
  木屋（门窗洞/锈铁皮顶/烟囱/门廊）、房车、瞭望塔、木桩围墙+半开锈铁门、
  油桶/木箱/水箱。营地=暖光安全锚点，与外界冷灰强对比。
- **末世场景件**：废墟建筑×5（残墙/楼板断口/倒塌斜板/破窗暗片）、
  倒塌高架（中段塌落压路）、废弃车辆×6（含翻倒/桥面/桥下）、
  破损广告牌×2、远处电台塔地标（红色信标）、沿路电线杆列+断杆坠线。
- **散布（全部 ISMC 实例化，不逐个 Actor）**：枯树干 230（约六成无叶枯树
  + 稀疏灰绿树冠 101 + 枯枝 387）、岩石 130、枯草 520、灌木 90、
  裂地裂缝 116、积水反光片 19、瓦砾 330、围墙木桩 54。
  散布避开营地、公路走廊、高架与废墟中心，固定随机种子布局可复现。
- **光照氛围**：低角度惨白太阳（Movable，昼夜驱动，长阴影）、SkyLight、
  SkyAtmosphere（加大米氏散射=尘霾灰蒙天空）、指数高度雾（灰黄尘霾+
  体积雾）、全局后处理体积（低饱和/冷灰阴影/暗角/胶片颗粒）、
  篝火暖光、木屋油灯、断线电火花冷白点光（均不投阴影）。
- **玩法 Actor**：PlayerStart（南门内侧面朝篝火，坐标 (-1250, 0, 130)cm、
  Tag `LD_PlayerStart`；死亡重生点 `ALDGameMode.CampRespawnLocation`
  默认值与此同坐标，口径见下）、感染者
  `ALDInfectedCharacter`×9（Tag `LD_InfectedSpawn`，带占位体+眼睛微光）、
  采集节点 `ALDGatherable`×15（Wood×4/Stone×3/Scrap×4/Herb×4，
  网格开 BlockAll 碰撞对齐 `Interact()` 的 Visibility 射线）、
  昼夜循环 `ALDDayNightCycle`（Sun/Sky 引用已接，一天 1200 秒）、
  NavMeshBoundsVolume（覆盖约 260m 可玩区）、World Settings
  GameMode 覆盖为 `ALDGameMode`。
- **出生/重生点口径**：PlayerStart 坐标 (-1250, 0, 130)cm（Z 在主角
  胶囊半高 96cm 之上，落地小坠不埋地）与 C++
  `ALDGameMode.CampRespawnLocation` 默认值一致，四处同步维护：
  `ld_generate_camp01.py` 与 `create_main_level.py` 的
  `PLAYER_START_LOCATION`、校验脚本期望值、C++ 默认值；校验脚本会查
  PlayerStart 的 `LD_PlayerStart` tag 与坐标一致性。兜底：
  `CampRespawnLocation` 被设为 ZeroVector 时运行时找带
  `LD_PlayerStart` tag 的 PlayerStart 作重生点，找不到退回原点
  （篝火）上方 130cm。编辑器需确认的一步：World Settings 只存
  GameMode 类引用、没有 per-level 实例，生成脚本经
  `unreal.get_default_object()` 当场对齐 CDO 并回读，但原生类 CDO
  改动不存关卡；要让重生点偏离默认值（或设 ZeroVector 跟随
  PlayerStart），须做 `ALDGameMode` 蓝图子类、在 Class Defaults 改
  `CampRespawnLocation` 并把 World Settings GameMode 指向该子类。
  默认值非零时只挪 PlayerStart 不会改变重生点。
- **剧情碎片埋点**：电台/信件/涂鸦墙/广告牌各 1 处 + 电台塔标记，
  见第 7 节与 `Story.md` §5 的对应表。
- **氛围占位标记**（TargetPoint + Tag，Niagara/音频后续认领）：
  篝火烟/火星、废墟与高架尘埃、公路风吹碎屑、乌鸦群（另有 5 只
  静止乌鸦剪影占位）、断线火花。

Actor 总数约 432（StaticMeshActor 373），占位阶段预算内；
真实素材阶段靠合批/HLOD/实例化压 DrawCall，见第 9 节。

## 3. 在 UE 编辑器里运行脚本

前置：工程 C++ 已编译成功（`ALDGameMode` 等类存在），否则生成脚本里
感染者/采集/昼夜会类加载失败、只留标记（校验脚本会 FAIL 提示）。

1. **确认 Python 插件**：`LastDawn.uproject` 已预置启用
   **Python Editor Script Plugin**（PythonScriptPlugin）与
   **Editor Scripting Utilities**（编辑器专用、不进安卓包），
   正常无需手动勾；菜单里没有 Python 入口时再到 Edit → Plugins
   核对并重启编辑器。（菜单名为英文版；中文版对应「编辑→插件」。）
2. **保存当前关卡**：生成脚本会新建/切换关卡，未保存的改动会丢。
3. **运行生成脚本**，任选一种方式（路径换成你机器上的工程绝对路径，
   用正斜杠）：
   - Tools → Execute Python Script…，选
     `Tools/EditorScripts/ld_generate_camp01.py`；
   - 或打开 Output Log（Window → Developer Tools → Output Log），
     底部输入框左侧下拉切到 **Python**，粘贴：
     `exec(open(r"<工程路径>/Tools/EditorScripts/ld_generate_camp01.py", encoding="utf-8").read())`
   - 或在 Output Log 的 Cmd 模式输入：
     `py "<工程路径>/Tools/EditorScripts/ld_generate_camp01.py"`
4. 看 Output Log 里 `[LD-Level]` 日志：生成完成会报警告条数并自动保存关卡。
   若报「关卡已存在」中止：这是防重复生成。要原地重建，把脚本顶部
   `FORCE_REBUILD = False` 改 `True` 再跑——它只清标签 `LD_` 前缀的
   生成 Actor，手动摆的东西保留。
5. **运行校验脚本** `ld_validate_camp01.py`（同上方式），搜
   `[LD-Validate]` 看汇总。预期：无 FAIL；RecastNavMesh 一项可能 WARN
   （见第 5 节），属已知待手动确认项。
6. **设默认地图**：`Config/DefaultEngine.ini` 现预置
   EditorStartupMap/GameDefaultMap 指向 run_all_setup 生成的
   `/Game/Maps/L_Main`（保证首次打包 Cook 含游戏关卡），
   GlobalDefaultGameMode 兜底 LDGameMode。若以本关卡 LD_Camp01
   为正式关卡，把 ini 里两行一起改指 `/Game/Maps/LD_Camp01`
   （或 Project Settings → Maps & Modes 改，效果同）并重 Cook；
   不要只改 Editor Startup Map 就打包，否则 APK 仍进 L_Main。
7. **PIE 实测清单**：出生在营地南门内、面朝篝火；死亡后约 2.5 秒在
   同一出生点重生（不埋地、不在篝火原点）；能走出南门沿公路到
   高架；对采集节点（树/石/废铁/草药）按 Interact 有资源入账；
   靠近废墟感染者会追击（先确认 NavMesh 已生成，见第 5 节）；
   等昼夜推进或临时把 `ALDDayNightCycle.DayLengthSeconds` 调小，
   确认太阳角度/强度与天空光随时间变化、夜晚篝火成为主光源。

## 4. 末世感美术规格（脚本已落参数，调参看这里）

定调见 `Docs/ArtDirection.md`：低饱和灰黄/灰绿 + 锈蚀橙点缀，
天空灰蒙尘霾，昼夜都压抑，避免鲜艳网游色。

- **色板**：占位材质 `M_LD_*` 全部按此生成（干地灰绿、灰黄土、锈橙、
  褪色军绿帐篷布、病态灰绿感染者等）。真实贴图到位后同名替换材质
  或重定向，污渍/磨损走 Roughness 变化+贴花复用（省包体）。
- **后处理**（`LD_PostProcess_Apocalypse`，Unbound 全局）：
  饱和度 0.70、对比 1.06、阴影饱和 0.55~0.62 且增益偏青灰（冷灰阴影）、
  高光增益微暖灰黄、白平衡 6100K、暗角 0.38、胶片颗粒 0.16
  （阴影区 0.22）、自动曝光偏置 -0.25 且亮度钳制 0.35~1.6。
  **手机档位**：流畅档关颗粒/暗角、均衡档轻开（现值）、极致档全开——
  实现方式二选一：Device Profile 里加 `sg.PostProcessQuality`
  （流畅 0/均衡 2/极致 3，注意现有 `DefaultDeviceProfiles.ini`
  未设此项，需配置线补），或运行时按档位改后处理体积参数。
  汇报画质时分清默认档与极致档实际数值，不拿极致冒充默认。
- **白天光影**：太阳低角度（编辑器初始俯角 -27°）惨白微暖
  （RGB 242,236,224）、强度 2.6、长阴影；动态阴影距离 90m
  只保营地+近景。昼夜运行时角度由 `ALDDayNightCycle` 公式驱动
  （6 点日出、18 点日落），脚本尝试把开局时间设 8.2 点让晨光更低；
  该属性 C++ 里是 BlueprintReadOnly，设置可能失败（WARN），
  开局即 9.5 点也属晨光。要全天更低的太阳需改 C++ 公式（代码线）。
- **夜晚光影**：篝火暖光（255,146,64，半径 15m）+ 木屋油灯 +
  主角手电（C++ 已有）+ 月光（昼夜循环夜间太阳强度下限 0.05、
  天空光 0.15）。恐怖感但战斗可读性不牺牲：
  感染者占位体带**眼睛微光**（自发光小球），真实模型规格为
  眼睛微光 + Fresnel 边缘轮廓光材质（冷灰蓝、强度克制），
  靠轮廓/体型区分种类不靠鲜艳颜色；雾色与敌人灰绿拉开明度差。
- **雾与天空**：指数高度雾密度 0.0042、灰黄内散射色、体积雾开
  （流畅档 Device Profile 已设 `r.VolumetricFog=0`）；
  SkyAtmosphere 米氏散射加大做尘霾。地标（电台塔/高架/废墟）
  在雾中只剩剪影是预期效果，别为看清远景把雾调没。
- **积水反光**：占位用高金属度低粗糙度材质映天空光（手机无 SSR）；
  真实版换带法线扰动的积水材质 + 反射捕获，夜晚应映篝火/月光。

### 氛围占位与手机预算（素材未到，先占位+规格）

| 氛围 | 占位（脚本已放） | 真实版规格（预算内） |
|---|---|---|
| 篝火烟/火星 | `LD_FX_CampfireSmoke/Embers` 标记 | Niagara 小发射器，火星 ≤60 粒、烟 ≤40 粒，30m 外停更 |
| 尘埃 | `LD_FX_Dust_Ruin01/Overpass` 标记 | 区域尘埃粒子盒，单区 ≤200 粒，距离裁剪 60m |
| 风吹碎屑 | `LD_FX_WindDebris_Road` 标记 | 公路走廊贴地碎屑，≤120 粒，贴地滚动不飞高 |
| 乌鸦 | 5 只静止剪影 + `LD_FX_CrowFlock_Ruins` 标记 | 群飞 Niagara/骨骼鸟 ≤12 只，远景剪影、惊飞触发 |
| 电线火花 | `LD_SparkLight` 点光 + `LD_FX_Spark_PowerLine` 标记 | 闪烁蓝图节流：0.08~0.2s 随机脉冲、40m 外禁用光源与粒子；火花粒子 ≤30 |
| 体积雾 | 高度雾体积雾已开 | 均衡/极致开、流畅关（cvar 已配）；不全屏体积光 |

### 音效规格清单（只留规格，不做音频）

持续风声（营地/荒野两层，夜晚压低）、远处感染者嘶吼（随机方位、
夜晚更频）、金属吱呀（高架/广告牌/电线杆，风速联动）、篝火噼啪
（近距衰减）、电台杂音（剧情电台交互时）、乌鸦叫（惊飞时）、
断线火花滋滋声（与闪烁同步、近距）、积水脚步/泥地脚步区分。
夜晚环境音整体压低、突出近处动静（脚步/嘶吼方向可读）。

## 5. NavMesh 确认（感染者 AI 前提）

Python 放置的 NavMeshBoundsVolume 可能不自动生成 RecastNavMesh，
校验脚本会 WARN。处理：编辑器里 **Build → Build Paths**，
或删掉体积手动重放一个 NavMeshBoundsVolume；按 **P** 键看绿色
导航面是否覆盖营地、公路、废墟与高架下。围墙/建筑/树干有碰撞
会正常在导航面上挖洞，南门与废墟南墙洞口应保持连通。
后续上流式分区时，Project Settings → Navigation Mesh →
Runtime Generation 按需选 Dynamic（流式区块进出时增量生成，
手机 CPU 预算内）或 Static（全烘焙、包体换性能），二选一实测。

## 6. 烘焙光照（重要：先开静态光照）

⚠️ 当前 `Config/DefaultEngine.ini` 里是 `r.AllowStaticLighting=False`
（全动态光），**此状态下 Lightmass 烘焙不可用**。架构定的是
「烘焙 GI 为主 + 动态太阳为辅」（`MobileArchitecture.md`），
所以烘焙前需先由配置线/手动把该项改 `True` 并重启编辑器
（会触发材质重编译；关卡脚本不改工程配置）。改完后：

1. 确认各 Actor 移动性（脚本已设）：地面/建筑/散布 = Static，
   太阳 = Movable（昼夜驱动，不参与烘焙直射），天空光 = Stationary，
   篝火/油灯/火花 = Movable 不投阴影。
2. World Settings → Lightmass：Static Lighting Level Scale 1.0、
   Indirect Lighting Bounces 2、Quality 1.0、Smoothness 0.85
   （脚本已尝试自动设，失败则手动填，手机档别拉高）。
3. Build → Build Lighting Only，先 Preview 档看效果，
   出包前 Production 档。烘焙结果随关卡保存，注意包体增量。
4. 光照贴图分辨率：脚本给地面 256、营地坪/公路/废墟墙/高架/广告牌
   128，其余默认。占位几何体 UV 粗糙，烘焙只验证流程与大关系；
   真实模型到位后按近景 2K 贴图规格重设 Lightmap UV 与分辨率，
   移动端光照贴图压缩格式在打包设置里确认。
5. 已知取舍：太阳 Movable 意味着烘焙 GI 与太阳角度不完全匹配
   （黄昏/夜晚 GI 偏亮靠天空光强度下调+后处理压），这是手机
   昼夜循环的常规妥协；极致档实验 Lumen 时仍守低饱和色调。

## 7. 剧情碎片埋点与 Story.md 对应

`Docs/Story.md` §5：共 40 件碎片（`FRAG_01`~`FRAG_40`），
电台录音 10 / 遗留信件 12 / 墙面涂鸦 10 / 旧广告牌 8。
本关卡（营地+沉陷街区外围，教学收集区）先埋四类各 1 处占位，
Tag 是稳定认领 ID，剧情系统/收集系统按 Tag 接管，
正式编号（FRAG_xx）由故事线在文本稿里定后回填到 Actor 标签。

| 埋点 Actor | Tag | 位置 | 对应 Story.md §5.1 |
|---|---|---|---|
| `LD_Story_Radio_Camp` | `LD_Story_Radio` | 木屋桌上（带天线/发光表盘） | 电台录音「营地电台（开局 1）」，小满电台线 |
| `LD_Story_Letter_RV` | `LD_Story_Letter` | 房车门边木箱上 | 遗留信件（营地侧明面拾取；正式位置可挪至旧水塔宿舍） |
| `LD_Story_Graffiti_Ruin01` | `LD_Story_Graffiti` | 废墟01 南墙外侧 | 墙面涂鸦「沉陷街区」类（褪色红/白漆条占位，文字靠贴图） |
| `LD_Story_Billboard_Road` | `LD_Story_Billboard` | 公路边大广告牌 | 旧广告牌「营地外公路/沉陷街区主路口」，如「欢迎回家」 |
| `LD_RadioTower_Beacon`+标记 | `LD_Story_RadioTower` | 远处电台塔 | 远景锚点，后续信号塔碎片方向指示 |

埋点规矩（Story.md §5.1，真实版落实）：碎片本体锈蚀橙微光描边/
反光贴花提示、不做鲜艳光柱，夜晚隐藏描边防误导玩家出营；
拾取触发主角低语或 NPC 电台点评。占位阶段只有本体+标记，
描边材质与交互组件待剧情系统接入时按 Tag 批量挂。

## 8. 手机档位视距 / 流式分区设置

现有 Device Profiles（`Config/DefaultDeviceProfiles.ini`）三档
`sg.ViewDistanceQuality` = 流畅 1 / 均衡 2 / 极致 3，配合脚本的
实例剔除距离（ISMC Instance End Cull Distance）一起决定远景开销：

| 散布 | 剔除距离 | 说明 |
|---|---|---|
| 树干 / 树冠 / 枯枝 | 190m / 170m / 130m | 地标剪影靠建筑/电台塔，不靠远树 |
| 岩石 / 灌木 / 瓦砾 | 150m / 110m / 130m | |
| 枯草 / 裂地 / 积水 | 70m / 120m / 140m | 近景细节先砍 |
| 围墙木桩 / 篝火石圈 | 220m / 60m | 营地常驻 |
| 太阳动态阴影 | 90m | 远景靠烘焙/AO 压暗 |

- **当前形态**：单关卡常驻（400m 地面、约 260m 可玩区），
  先验证玩法与真机帧率/发烫。纹理流式池 768MB 已在
  `DefaultEngine.ini`（`r.Streaming.PoolSize=768`）。
- **扩图时二选一**（别照搬 PC 参数，按手机内存预算裁）：
  1. **Level Streaming 子关卡**：营地常驻关卡 + 荒野按区域
     （对应 Story.md 八大区域解锁顺序）拆子关卡，
     用 Streaming Volume / 距离触发加载卸载；HLOD 给建筑地标。
  2. **World Partition**：World Settings → World Partition 勾选
     Enable（转换一次性、不可逆，转换前备份关卡），
     Runtime Grid 格子建议 64m、Loading Range 约 128m 起步实测，
     HLOD Layer 给废墟/高架/电台塔做远景合并体；
     Data Layer 可把剧情碎片/夜袭刷怪点分层开关。
- **HLOD/LOD**：建筑与地标 HLOD，植被/道具三级 LOD，
  远景低模；Nanite 只作英雄资产实验、默认关（Device Profile 已配）。
- 验收认真机：默认均衡档 60 帧不烫为准，锁帧/降级提示默认关、
  静默降级（分辨率→阴影→粒子→视距），还烫先砍默认负载。

## 9. 占位替换点（真实素材到位后）

| 占位 | 替换方式 |
|---|---|
| `M_LD_*` 纯色材质 | 同名换 2K 贴图材质（ASTC），或材质重定向 |
| 基础几何体建筑/车辆/帐篷 | 按文件夹（`LD/Camp/*`、`LD/Ruins`）整组换模型，保留标签/Tag |
| ISMC 散布（锥体树/球体石） | 换枯树/岩石/草模型，实例变换可复用，补 LOD 与风摆 |
| 感染者圆柱占位体+眼睛微光 | 换骨骼模型+动画，眼睛微光/轮廓光规格保留（第 4 节） |
| 采集节点几何体 | 换树/石堆/废铁/草药模型，碰撞与资源字段不变 |
| 乌鸦剪影/氛围标记 | Niagara 粒子与群飞逻辑按 Tag 挂载（预算表第 4 节） |
| 剧情碎片本体 | 换电台/信件/涂鸦贴图/广告牌画面 + 交互组件（第 7 节） |
| 平面地面 | Landscape 地形或地形网格 + 材质混合（裂地/积水转贴花） |

## 10. 常见问题

| 现象 | 处理 |
|---|---|
| 生成日志报类加载失败（LDInfectedCharacter 等） | 先编译 C++ 工程再重跑；`FORCE_REBUILD=True` 原地重建 |
| 关卡已存在中止 | 防重复设计；重建改脚本顶部 `FORCE_REBUILD=True` |
| 校验 WARN：无 RecastNavMesh | Build → Build Paths 或手动重放体积，按 P 确认（第 5 节） |
| Build Lighting 灰掉/无烘焙 | `r.AllowStaticLighting` 还是 False，先改配置重启（第 6 节） |
| 场景过亮/过艳 | 先查后处理体积是否在、曝光钳制；别先动太阳强度 |
| 夜晚看不见敌人 | 查眼睛微光组件是否还在；真实模型按轮廓光规格做 |
| PIE 出生点不对 | 查 PlayerStart 是否只有一个、GameMode 是否 LDGameMode |
| 死亡重生点与出生点不一致 | 跑校验脚本看 PlayerStart 坐标项；四处口径同步（第 2 节重生点口径），或蓝图子类把 `CampRespawnLocation` 设 ZeroVector 跟随带 `LD_PlayerStart` tag 的 PlayerStart |
| 材质灰格 | 占位材质生成失败，看 `[LD-Level][WARN]`；删 `M_LD_*` 重跑生成 |
| 菜单里没有 Execute Python Script | Python 插件未启用/未重启（第 3 节第 1 步） |

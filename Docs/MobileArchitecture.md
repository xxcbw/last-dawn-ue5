# 《最后曙光 LAST DAWN》UE5 手机优先架构（mobile-first）

目标机：REDMI K90 Max（天玑9500，屏幕 2772×1280）。本工程按手机架构设计，
不是 PC 版移植后砍画质。默认均衡档以真机 60 帧不烫为准；
锁帧/降级提示默认关，热降级静默。

## 1. 渲染
- Mobile Forward Renderer + Vulkan 为默认路径，arm64-only（DefaultEngine.ini 已设）。
- ASTC 贴图压缩（靠打包命令 `-cookflavor=ASTC`，无 ini 开关、不要臆造贴图格式键，见 Docs/Packaging.md 第 3/6 节；近景 2K、主角/武器 4K 只进极致档包）。
- 动态分辨率：均衡档 1920×864 ~ 2218×1024 之间浮动保帧（LDQualitySettings）。
- PSO 预缓存双轨：组件级 Precaching（`r.PSOPrecaching=1` +
  `r.PSOPrecache.ProxyCreationWhenPSOReady=1`，DefaultEngine.ini
  RendererSettings 段，UE5.5 默认开、显式写死）+ Bundled PSO 文件
  缓存（`r.ShaderPipelineCache.Enabled=1` + 稳定键，录制收集流程见
  Docs/Packaging.md 第 6 节）。双开待首次真机包 A/B 后定是否只留一轨。
- Swappy 帧节奏显式开（`a.UseSwappyForFramePacing=1`）：动态分辨率
  保帧依赖稳定呈现节奏；个别机型有 Present 尖峰报告，待 REDMI
  真机 A/B 确认，键名待首次编辑器打开确认。
- 烘焙光照为主、动态太阳光为辅（昼夜循环只动太阳，GI 烘焙）。
- Lumen 只放极致档实验开关（C++ 切极致档时置 r.DynamicGlobalIlluminationMethod=1），默认/流畅/均衡烘焙光。Nanite 当前全档关：DefaultEngine.ini 已设 r.Nanite.ProjectEnabled=False，资产不构建 Nanite 数据，极致档运行时 r.Nanite 仍为 0；英雄资产实验须先在编辑器改回 True 并重新 Cook，运行时开救不回来。

## 2. 世界
- 关卡流式加载：营地为常驻关卡，荒野按区块 Level Streaming 加载/卸载；
  World Partition 若启用必须按手机内存预算裁剪格子大小与加载半径，不照搬 PC 参数。
- HLOD/LOD 分级：建筑与地标做 HLOD，植被/道具三级 LOD，远景低模。
  导入网格资产侧已由 `Tools/EditorScripts/setup_mesh_lods.py`
  （`run_all_setup.py` 第 4 步，导入后、蓝图/关卡前）系统化，见下
  「网格 LOD/HLOD/碰撞装配」；HLOD Layer 与裁剪距离仍须关卡侧落地。
- 实例化：植被、栅栏、建筑构件用 Instanced Static Mesh / Foliage 刷，
  不逐个放 Actor。
- 对象池：感染者、子弹、掉落物走 LDObjectPool 复用，不频繁 Spawn/Destroy。
- 刷怪调度（World/LDSpawnDirector）：不开 Tick、0.5s 定时器；感染者只在玩家
  35~55m 环带存在、>90m 回收，营地 25m 安全区不刷怪；同屏上限流畅 8/12、
  均衡（默认）12/20、极致 16/28（白天/夜晚），每拍最多补 2 只防尖峰卡顿。
- 天气（World/LDWeatherSystem）：30s 定时器状态机，只产出玩法倍率与事件，
  雾效/粒子密度随画质档与热降级缩放，默认档不堆粒子。

### 网格 LOD/HLOD/碰撞装配（setup_mesh_lods.py，未在编辑器实跑）

遍历四个导入根（Characters/Infected/Weapons/Environment 的
`Imported/`）下 StaticMesh，按尺寸/面数/类别/名称分档写显式 LOD
链（脱离 LodGroup 自动生成、关 auto compute LOD distances），
Nanite 资产侧明确关（全档默认关，见第 1 节），已有简单碰撞保留、
没有才自动加盒体/凸包且 TraceFlag 走简单碰撞，贴图组/压缩/2K
上限顺带系统化（ASTC 靠打包 `-cookflavor=ASTC`，资产侧无枚举）。
幂等靠 metadata managed 标记 + 规格哈希：重跑不重生成，managed
后读回漂移（疑似手调）跳过不覆盖；导入根缺失/无网格/核心 LOD
API 缺失整批报错不假成功。

分档按**默认均衡档**（动态 1920×864~2218×1024、近景 2K、阴影
2048、60 帧不烫）设计，ScreenSize 为占屏高比例（864px 高时
0.12≈104px、0.35≈302px、0.45≈389px）：

| 档 | 对象 | LOD 级数/减面 | ScreenSize | 建议裁剪 | 光照贴图 | 碰撞 |
|---|---|---|---|---|---|---|
| small 小件 | 武器/配件/碎件 | 2 级 100%/45% | 1.0/0.12 | 35m | 64 | 盒体 |
| medium 中件 | 道具/家具/枯树 | 3 级 100%/55%/28% | 1.0/0.35/0.12 | 70m | 128 | 凸包 2 hull/24 顶点 |
| large 大件 | 载具/集装箱/水塔 | 3 级 100%/50%/22% | 1.0/0.30/0.10 | 120m | 256 | 凸包 4 hull/32 顶点 |
| building 建筑 | 建筑/街道/地标 | 4 级 100%/60%/35%/18% | 1.0/0.45/0.22/0.08 | 180m（地面街道不裁、地标 250m） | 256 | 盒体 |

- **极致档**（手动，原生 2772×1280、主角/武器 4K、阴影 4096、
  Lumen 实验）与均衡档共用同一条资产 LOD 链，不另建变体：同一
  ScreenSize 比例在 1280px 高下对应更大像素尺寸，近景保真自然
  更高；接受掉帧发烫。流畅档靠运行时视距/LOD 偏置，不改资产链。
  已有贴图上限 >2K 的脚本保留不钳制并列清单，逐件确认是极致档
  4K 意图还是误设。
- 裁剪距离/阴影/HLOD 是组件与关卡级：脚本把建议值写资产
  metadata（`LD_CullDistanceCm`/`LD_ShadowCastRecommend`/
  `LD_HLODCandidate`，large/building 为 HLOD 候选），摆件时写到
  组件/Instanced 的 `instance_end_cull_distance`（小件
  CastShadow 建议关、中件以上开，动态阴影守 90m 口径），正式
  关卡建 HLOD Layer 合并远景街区——这几步脚本不冒充已生效。
- 小/中件关网格距离场生成省 Cook/内存（默认烘焙光照不用），
  大件/建筑保留给极致档 Lumen 实验；LOD0 半精度 UV、光照贴图
  UV（中件以上）走 BuildSettings，属性名待首次编辑器运行核对。

## 3. CPU（60 帧 = 16.6ms 预算）
| 项目 | 预算 | 手段 |
|---|---|---|
| 渲染提交 | ~5ms | 合批、实例化、遮挡剔除、动态分辨率 |
| 游戏逻辑 Tick | ~3ms | Tick 分级：生存 0.25s、AI 0.2s、昼夜 0.5s（代码已设） |
| AI | ~2ms | 距离裁剪：远处降频/休眠，感知节流（LDInfectedAIController） |
| 动画 | ~2.5ms | 动画 LOD：远处降骨骼更新率、关 IK |
| 物理 | ~2ms | 简单碰撞、休眠刚体、射线节流 |
| UI | ~0.5ms | UMG 只在数值变化时刷新，不每帧重绘 |
| 余量 | ~1.6ms | 热降级先吃余量，再静默降分辨率 |

## 4. 输入与 UI
- Enhanced Input 触屏双摇杆（左移动、右视角）+ 战斗按钮主界面常驻（右下），
  禁止塞进收纳盒；收纳盒只放地图/聊天/设置/任务等非战斗功能。
- 物品栏屏幕中间正下方；安全区适配（刘海/挖孔），横屏全屏沉浸式。
- UMG 数值变化才刷新（绑定委托/脏标记），不每帧 Invalidate。

## 5. 温度与功耗
- 安卓 Thermal API 已接（LDThermalMonitor，`#if PLATFORM_ANDROID` JNI）：
  `PowerManager.getCurrentThermalStatus()`（API 29+）+
  `getThermalHeadroom(10)`（API 30+，预测 10 秒后热余量，提前一档降级），
  两者取高映射到 0-3 级。PowerManager/类/方法 ID 只解析一次并缓存全局
  引用，之后 5 秒轮询一次（TickInterval=5，禁止每帧 JNI）；每次 JNI
  调用后 ExceptionCheck/ExceptionClear。API 26-28 无 Thermal API，
  返回 0 级（Nominal）不报错，靠默认均衡档负载控温；非安卓恒 0 级。
- 静默降级顺序：动态分辨率下限 → 阴影分辨率/体积雾 → 分辨率上限 +
  粒子/视距/植被（ULDQualitySettings::ApplyThermalStepDown 叠加在当前
  画质档基线之上，切档不丢热降级，Step=0 精确回基线），全程不弹
  锁帧/降级提示（LDSettings 默认关），只写 logcat（LogLDThermal）。
- 滞回防抖：变热立即降级（可跨级）；变凉需连续 2 次轮询（约 10 秒）
  都更低才回升一级，逐级恢复（3→2→1→0，约 30 秒回满），不跳档。
- 默认均衡档以真机不烫为准；还烫先砍默认负载，不堆新细节。

### 热状态分级表（均衡档为例：基线动态 69%~80%≈1920×864~2218×1024、阴影 2048）
| 级 | 触发（任一） | 静默动作（叠加在当前档基线） |
|---|---|---|
| 0 正常 | THERMAL_STATUS_NONE(0) 且 headroom<0.70 | 纯基线：均衡 69%~80%、阴影 2048、体积雾关（只极致档开）、粒子/视距/植被 sg=2 |
| 1 微热 | LIGHT(1) 或 headroom≥0.70 | 动态分辨率下限 -8 个百分点（均衡 69%→61%≈1691×781，下限保底 40%）；极致档临时开动态分辨率、下限 85% |
| 2 热 | MODERATE(2) 或 headroom≥0.85 | 含 1 级动作 + 阴影分辨率减半（均衡 2048→1024，保底 512）+ 关体积雾 |
| 3 过热 | SEVERE(3)/CRITICAL(4)/EMERGENCY(5)/SHUTDOWN(6) 或 headroom≥1.0 | 含 2 级动作 + 分辨率上限压到原下限（均衡 80%→69%≈1913×883，极致 100%→85%）、下限再 -8 点，粒子/视距/植被 sg 各降一档（均衡 2→1） |

流畅/极致档同表按各自基线换算（流畅基线 50%~58%、阴影 1024；
极致基线原生 2772×1280、阴影 4096，热降级不改玩家手动档位选择，
凉下来自动回原生）。代码未编译验证：首次 UE5.5 编译重点核
Android JNI 头（Android/AndroidApplication.h、Android/AndroidJNI.h）
与 FAndroidApplication::GetJavaEnv/GetGameActivityThis 签名；
真机验收看 logcat LogLDThermal 与 LDThermalMonitor 的
LastRawThermalStatus/LastThermalHeadroom/bThermalApiAvailable。

## 6. 包体与内存
- 首包精简（引擎+营地+主角），荒野区块/高清贴图走分包下载
  （Play Asset Delivery 或自有 CDN 分块），贴图流式加载。当前仍是
  单包阶段（`bGenerateChunks=False` + `bPackageDataInsideApk=True`）；
  Chunk ID 规划与切换三件套见 Docs/Packaging.md 第 5 节，错误开关
  组合由打包脚本预检拦截。材质着色器代码共享已开
  （`bShareMaterialShaderCode`/`bSharedMaterialNativeLibraries`，
  DefaultGame.ini，待首次编辑器打开确认）压包体。
- 内存预算（12GB 机型，留系统余量，游戏进程目标 ≤ 2.5GB）：
  纹理池按开机 GPU 分档 512MB（低/流畅）/768MB（均衡默认）/
  1024MB（极致参考，手动切档不改池）、网格/动画 600MB、音频
  150MB、关卡流式常驻 ≤ 800MB、其余留余量。

## 7. 设备分档
- Device Profiles 按 GPU 分低/中/高自动选开机基线：Low=流畅、
  Mid/High=均衡（High 是均衡封顶、不是极致，旗舰机自动选 High 也
  必须默认均衡不烫）；极致永不自动选。用户可在设置里手动改三档；
  极致档（原生 2772×1280、4K 贴图、阴影 4096、Lumen 实验）只手动
  开启，接受掉帧发烫。运行时切档走 LDQualitySettings，不切
  DeviceProfile（Android_Smooth/Android_Extreme 只是命名参考 profile）。

## 画质三档实际数值
| 档位 | 渲染分辨率 | 贴图 | 阴影 | 光照 | 目标 |
|---|---|---|---|---|---|
| 流畅 | 约 1600×720 | 近景 1K~2K | 1024 | 烘焙 | 60 帧优先 |
| 均衡（默认） | 动态 1920×864~2218×1024 | 近景 2K | 2048 | 烘焙 GI+动态太阳、体积雾关（极致档开） | 60 帧不烫 |
| 极致（手动） | 原生 2772×1280 | 主角/武器 4K | 4096 | Lumen 实验性（Vulkan） | 接受掉帧发烫 |

## 8. 待首次编辑器打开确认（未编译/未打包，以下均未实证）
- 沉浸式全屏（Enable FullScreen Immersive）的实际 ini 键名——原疑似
  臆造键已删，须在 Project Settings > Platforms > Android 勾选后回写。
- ProjectID（32 位 GUID，已截正）与 `+MapsToCook` 行格式编辑器是否认。
- `a.UseSwappyForFramePacing=1` 键名与真机 A/B 帧时间（见第 1 节）。
- `bShareMaterialShaderCode`/`bSharedMaterialNativeLibraries` 两键与
  Packaging 设置页勾选状态一致。
- PSO 双轨（Precaching + Bundled 文件缓存）真机 A/B：是否重复编译、
  是否改纯 Precaching 或开 `r.ShaderPipelineCache.ExcludePrecachePSO`。
- 纹理池运行时改大小是否需重启（现手动切档不改池，见第 6 节）。
- Google PAD 插件启用与 chunk→交付方式映射（切分包时，见
  Docs/Packaging.md 第 5 节）。
- `setup_mesh_lods.py` 的 UE5.5 Python API 名（EditorStaticMeshLibrary/
  StaticMeshEditorSubsystem 的 LOD 减面/ScreenSize/碰撞/Nanite 方法、
  EditorAssetLibrary metadata tag、BuildSettings 与距离场属性名）：
  脚本逐项 try/except + 读回核对、核心 API 缺失整批中止，首次运行
  对照 `[LD-MeshLOD]` 日志核对可用项与失败清单，并抽查建筑/废车/
  武器 LOD 预览与简单碰撞；452 件静态网格首次重建 LOD 耗时未实测。
- 抗锯齿/阴影质量/后处理等 sg.* 档位目前不在 C++ 基线内（只设
  Texture/ViewDistance/Effects/Foliage 四项），引擎默认值是否符合
  三档预期，首次 PIE/真机看画面后再决定是否补进基线。

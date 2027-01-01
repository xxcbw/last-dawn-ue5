# 天气粒子材质（雨丝 / 尘线）

> 状态：编辑器脚本已落盘，**未在 UE 编辑器实跑**（本机无 UE，只过
> `py_compile` 与无 unreal 干跑）。首次在编辑器跑完须按脚本末尾手动
> 清单核对材质图与 PIE 雨/尘效果；本文数值均为设计口径，不是实测。

## 产物与路径

由 `Tools/EditorScripts/create_weather_material.py` 幂等创建/复用
（已存在不覆盖手改，核心 API 缺失或连线失败整批中止并回滚本次
新建资产，不假成功）：

| 资产 | 路径 | 说明 |
|---|---|---|
| 天气粒子母材质 | `/Game/VFX/Materials/M_Weather_Particle` | Translucent / Unlit / 双面 |
| 程序化软边贴图 | `/Game/VFX/Materials/T_LD_WeatherSoftDot` | 脚本内生成 128×128 TGA 导入（白 RGB + 径向平滑 alpha），作贴图参数默认值；不下载外部素材 |

## 与 LDWeatherVisuals 的对接

`Source/LastDawn/World/LDWeatherVisuals.cpp` 的
`EnsureParticleAssets` 用父材质建雨/尘两个 MID 并写参数。集成批
已把默认父材质从建造 ghost 的 `M_LD_GhostPreview`（无贴图参数，
Kenney CC0 贴图雨 `trace_01`、尘 `smoke_05` 不生效）改指本材质；
本材质参数名与代码逐字对齐，切换不需要改任何参数代码：

| 参数 | 类型 | 代码写入 | 材质内接法 |
|---|---|---|---|
| `GhostColor` | Vector | 雨 `(0.62,0.70,0.78)` / 尘 `(0.58,0.48,0.33)` | 基础色（沿用 ghost 的参数名，故不叫 BaseColor） |
| `Opacity` | Scalar | 雨 `0.34` / 尘 `0.20` | × 贴图 alpha → Opacity |
| `ParticleTexture` | Texture2D | 雨 `trace_01` / 尘 `smoke_05`（软引用） | RGB 乘颜色、A 乘不透明度 |
| `Tint` | Vector | 代码不写，默认纯白 `(1,1,1)` | 美术整体罩色微调 |

- 代码同时对 `BaseColorTexture` / `DiffuseTexture` 写同一张贴图，
  本材质只建 `ParticleTexture` 一个参数槽（雨/尘共用，各自 MID
  填各自贴图）；另两个名字无同名参数，MID 写入无副作用。
- 代码没有 Fade / 距离淡出参数，本材质不建：粒子盒半径 18m
  跟随玩家，距离淡出收益小；近相机穿帮靠软边 alpha 缓解，
  真机若明显再单独立项。
- **贴图缺失回退**：`ParticleTexture` 的默认贴图就是程序化软边
  图。Kenney 贴图未导入/未打包时代码不写参数，MID 自动用默认
  软边图——软边色块，不报错、不棋盘格；Kenney 贴图就位后代码
  写入即覆盖。脚本生成/导入默认贴图失败时整批中止，不建默认
  贴图缺失的母材质。

材质图：`Emissive = GhostColor × Tint × ParticleTexture.RGB`
（同一结果另接 BaseColor 兜底非 Unlit 情况），
`Opacity = Opacity 参数 × ParticleTexture.A`。折射、深度淡出
不接（手机上贵且无必要）；`AllowFog` 保持开，尘暴中粒子与雾
不脱节；不写深度（Translucent 默认，另尝试关
`AllowCustomDepthWrites`）。

## 集成状态（已接通）

1. `LDWeatherVisuals.h` 的 `ParticleParentMaterial` 默认软引用
   已改指 `/Game/VFX/Materials/M_Weather_Particle.M_Weather_Particle`；
   ghost 材质本身不动，建造预览还在用。
2. `run_all_setup.py` 已串入 `create_weather_material.py` 为
   第 12 步（ghost 材质之后、水面材质之前，总 17 步），后置条件
   查母材质+软边贴图、第 17 步校验复查。本脚本不依赖关卡，
   Kenney 贴图在不在都能跑。
3. 打包确认 `M_Weather_Particle` + `T_LD_WeatherSoftDot` 进包
   （软引用已改指、应被收集；缺失时把 `/Game/VFX/Materials` 加进
   Additional Asset Directories to Cook）。

## 均衡档开销口径

默认均衡档（约 1920×864~2218×1024 动态、近景 2K、阴影 2048、
目标 60 帧不烫）下：材质本身一次贴图采样 + 两次乘法、Unlit
不吃光照不接收阴影、组件侧关 CastShadow，无阴影开销；主要
成本是半透明 overdraw，粒子数由 C++ 封顶（均衡档雨 320 /
尘 200，流畅档减半、极致档 ×1.6、热降级静默乘 0.75/0.5/0.3），
双面只增加小屏幕占比实例的片元。以上为设计估算，**帧率与
发烫须真机（REDMI）雨/沙尘暴场景复测**，未验前不宣称不烫。

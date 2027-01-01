# 涉水系统（河滩/河道水域）

状态：代码已落盘，**未编译、未 PIE/真机验证**（本机无 UE 环境）。
默认均衡档打开就能用（无 Tick；水面网格默认档可见、开销见
「水面网格」节，不挂极致档）；公众 v58 冻结版与网页版不受
影响。涉水/湿身是瞬时状态，**不进存档、不升存档版本**。

## 组成

- `Source/LastDawn/World/LDWaterVolume.h/.cpp` — 水域 Actor
  `ALDWaterVolume`：盒体触发（`TriggerBox`，QueryOnly 的
  Trigger 配置，同 `ALDReachTrigger`）+ 可见水面网格
  （`WaterSurfaceMesh` 基础水面 + `WaterSurfaceSheenMesh`
  微光层，见「水面网格」节），无 Tick。只认主角 + 感染者；
  NPC/伙伴犬/动物/摩托进盒不触发。
- 主角接线（最小一处）：`ALDPlayerCharacter::SetWadingSpeedMultiplier`
  注入点 + Tick 的 `MaxWalkSpeed` 合成处与感染重度倍率、
  疾跑速度连乘（`LDPlayerCharacter.h` 注入点注释、
  `.cpp` Tick 合成处）。水域不直接写主角 `MaxWalkSpeed`。
- 体力/体温接现有接口：`ULDSurvivalComponent::DrainStamina` /
  `AddBodyTemperature`（负值降温），不新增生存字段。
- 湿身加速干接现有篝火接口：`ALDCampfire::GetWarmth01(玩家位置)>0`
  （点燃取暖半径内）干燥 ×4；篝火列表湿身开始时查一次缓存、
  之后约 4s 刷新一次，不每拍全图扫描。
- 专用水面母材质脚本：`Tools/EditorScripts/create_water_material.py`
  幂等建 `/Game/Environment/Materials/M_LD_WaterSurface`
  （Translucent/Unlit/双面 + Fresnel 掠射微光，参数
  `GhostColor`/`Opacity` 与代码同名、另有代码不写的
  `SheenStrength`；代码写的 `Color` 别名故意不建，理由见
  脚本头）。**脚本已落盘、未在编辑器实跑，资产尚未生成**；
  已串入 `run_all_setup.py` 第 13 步（总 17 步，见
  「水面网格」节）；资产生成前运行时仍走回退链②。
- 关卡摆放：`create_main_level.py` 的 `WATER_VOLUME_PLACEMENTS`
  幂等摆 2 片（探真类/占位标记口径同钓点，**脚本未在编辑器
  实跑**）；`ld_validate_camp01.py` 的 `_check_water_volumes`
  校验；`ld_generate_camp01.py` FORCE_REBUILD 保留名单已含
  本类/label 前缀。

## 规则数值表（骨架值，待真机手玩调）

水深 = 盒顶（水面线）− 脚下（胶囊底）；>70cm 深水、2~70cm
浅水、≤2cm 不算涉水（跳跃离水即恢复移速）。

| 项 | 浅水 | 深水 | 说明 |
|---|---|---|---|
| 玩家移速倍率 | 0.75 | 0.5 | 与感染/疾跑连乘；出水恢复 1.0 |
| 移动额外体力 | 4/s | 10/s | 站立不耗；体力恢复恒 12/s，深水行走约抵消恢复、深水疾跑明显掉 |
| 降温 | 0.06/s | 0.12/s | 站立也降；参照夜降 0.03/s、淋雨 0.04/s，深水一分钟约 −7 点体温 |
| 感染者移速 | ×0.6（不分深浅） | ×0.6 | 不溺水/不扣血/不降体温：半尸体只被河水拖慢，玩家可借河道甩追击、不能引怪下水无伤清怪；Boss 同口径 |

出水湿身：离开全部水域后湿身 60s，期间降温 0.03/s（湿衣服
贴身）；点燃篝火取暖半径内干燥 ×4（约 15s 干透），篝火升温
仍走篝火既有 `ApplyCampfireWarmth` 不重复。湿身中再入水
取消湿身、出水重新计时。分档复查/结算 0.25s 一拍定时器，
只在有占用者或驱动湿身时运行，无人涉水零轮询。

多水域：玩家分档/湿身与感染者减速是共享状态（同辐射区
口径），浅/深两盒边界相接时按最深档结算、只扣一份体力/
体温，感染者跨盒不叠乘 0.6×0.6；水域流式卸载时占用者
正常注销恢复速度，湿身由卸载水域驱动时直接取消。

## 水面网格（2027-01-01 水面批）

每片水域自带可见水面，不依赖场景线另摆网格：

- 几何：引擎 Plane（`/Engine/BasicShapes/Plane`，100×100cm
  面朝 +Z，构造期 `ConstructorHelpers` 取，同辐射区占位
  口径）按盒 XY 半尺寸缩放、相对 Z=+盒半高，顶面与盒顶/
  水面线严格对齐（浅滩 Z=35、深水 Z=85，两带相接处形成
  台阶、深浅边界可见）。微光层同 Plane、内缩 2%、高
  2cm、半透明排序在基础水面之后。`OnConstruction` 与
  `BeginPlay` 同步变换；运行时改 `BoxExtent` 字段须手动
  同步触发盒与水面（既有口径）。
- 深浅可区分：摆放属性 `SurfaceDepthClass`
  （`ELDWaterSurfaceClass::Shallow/Deep`，摆放表写、校验
  脚本拦错位）决定颜色/不透明度——浅滩灰绿
  Linear(0.11,0.15,0.10) 不透明度 0.55（透出河床），
  深水暗灰绿 Linear(0.045,0.075,0.055) 不透明度 0.78
  （近实色）；微光层亮灰绿 Linear(0.20,0.26,0.20)
  不透明度 0.15。灰绿低饱和浊水色，不做鲜艳蓝。数值均
  EditAnywhere（`Water|Surface` 分类），改色与本文同步。
- 不挡玩法：两片均 NoCollision、不产生重叠、不投阴影、
  不作遮挡体，不挡移动与触摸；构造时默认隐藏，
  `BeginPlay` 材质解析成功才显示，编辑器里靠盒线框摆位
  （不放默认材质白平面）。
- 材质回退链（同 ghost/天气软引用口径，只解析一次）：
  ① 专用半透明父材质软引用
  `/Game/Environment/Materials/M_LD_WaterSurface`
  （**生成脚本已落盘、资产待编辑器装配生成**，见下）；
  ② ghost 半透明
  父材质 `M_LD_GhostPreview`（`create_ghost_material.py`
  已生成，Translucent/Unlit，参数 `GhostColor`/`Opacity`
  与代码写入一致）；③ 引擎 `BasicShapeMaterial` 实色
  染色（灰绿不透明、关微光层，不是白膜）；④ 全失败
  隐藏水面、只留触发盒，涉水玩法不受影响、不崩。
  ⚠️ 借 ghost 父材质的已知局限：Unlit 平色、无太阳
  高光/波纹动画、单面（相机钻到水面以下看不见水面）。
  专用水面材质：`create_water_material.py` 已落盘（仿
  `create_weather_material.py` 严口径：幂等复用不覆盖
  手改、核心 API 缺失整批中止不建资产、搭建失败回滚），
  建 `M_LD_WaterSurface`——Translucent、Unlit、**双面**
  （修单面局限），参数名保持 `GhostColor`/`Opacity`
  （代码零改动接上；代码写的 `Color` 别名故意不建，
  同值双写相乘会平方变暗，写入无副作用），另加代码
  不写的 `SheenStrength` 控制 Fresnel 掠射增亮
  （Emissive = GhostColor × (1 + Fresnel × SheenStrength)，
  正对约 +2%、掠射最高 +55%，色相不变）。不用
  DefaultLit 低粗糙度：深浅三组颜色按 Unlit 平色调、
  深浅可读是玩法信息，DefaultLit 颜色随光照漂移且
  半透明逐像素光照涨均衡档片元成本；波纹动画
  （UV 平移/法线扰动）本批不做，Plane 按盒缩放 UV
  尺度漂移、要做须走世界坐标，先真机看平色+Fresnel。
  **脚本未在编辑器实跑、资产尚未生成**（本机无 UE，
  只过 py_compile/干跑/桩测试），已串入
  `run_all_setup.py` 第 13 步（第 12 步天气材质后、
  第 14 步主关卡前，总 17 步），后置条件查本资产一个、
  第 17 步校验复查同加。资产生成前②仍为实际生效路径
  （前提是装配已跑 ghost 材质脚本且资产进包，
  否则落③实色）；生效证据是 PIE 水面双面可见且
  日志无「半透明水面材质未加载」警告。
- 默认均衡档实际开销：每片水域 2 个 draw call、4 个
  三角形、无贴图、无阴影、无 Tick；唯一成本是半透明
  片元混合，按水面占屏面积计（近距离低视角占屏大时
  最贵，仍只是两层无贴图混合）。极致档与均衡档水面
  规格相同（不另加效果）；流畅档关微光层（1 draw call）。
- 画质/热降级（静默、无弹窗，2s 巡检读
  `ULDQualitySettings::GetCurrentTier/GetThermalStep`
  与玩家距离，同天气视觉口径）：流畅档或热步数≥1 关
  微光层；热步数≥2 水面剔除距离 120m→60m（远处先
  消失）；基础水面近距离永不关（深浅可读性是玩法
  信息）。距离剔除带 10% 滞回防闪烁；无玩家 Pawn 时
  保持可见。`bShowWaterSurface=false` 可整片关水面
  （巡检表不启动，校验脚本对河湾两片报 FAIL 防误关）。

## 关卡坐标（依据现有河区/钓点）

浊水河滩据点 `ZONE_RIVER` 中心 (−5200,−6200)，钓点
`Fishing_River_01/02` 在 (−5800,−8000)/(−4600,−8000) 水岸
一线。水域接钓点往南（−Y）两条相接带，X 同为 −6700..−3700
罩住两钓点正前方：

| WaterId | 中心 | 盒半尺寸 | 水面 Z（盒顶） | 站地面水深 |
|---|---|---|---|---|
| `Water_River_Shallow` | (−5200,−8450,−25) | (1500,350,60) | 35 | 35cm 浅水，Y −8800..−8100 |
| `Water_River_Deep` | (−5200,−9150,−5) | (1500,350,90) | 85 | 85cm 深水，Y −9500..−8800 |

浅滩北界 Y=−8100 距钓点站位留 100cm，垂钓不涉水。label=
`LD_WaterVolume_<WaterId>`、tag 含 `LD_WaterVolume` 与 label，
文件夹 `LD/Zones/River`。重跑脚本按表重写 `water_id`/
`box_extent`/`surface_depth_class` 校正漂移（盒半高决定
水面线、分档决定水面深浅色），不挪位置、不动调参。水面
网格由 C++ 贴盒顶 Z=35/85 自带呈现（见「水面网格」节）；
正式河湾场景落盘、河床下挖后按新河床高重算盒中心 Z
（水深=盒顶−脚下口径不变），WaterId/label/tag 不变。
盒不要旋转（旋转后顶面不水平、水深口径失效），缩放可用。

## 委托接口（涉水音效已接，见下）

- `OnPlayerWadingChanged(Player, OldDepth, NewDepth, DepthCm)`
  — 分档变化；玩家所在全部水域同步广播，HUD 只绑一个实例。
- `OnPlayerWetChanged(Player, bWet, RemainingSeconds)` — 湿身
  开始/干透，由最后离开的水域广播；实时剩余秒数调静态
  `ALDWaterVolume::GetPlayerWetRemainingSeconds`。
- `OnWaterSplash(Player, Depth, bEntering)` — 水花声接口：
  入水/出水广播，涉水移动中按 0.45s 节流广播。✅ 集成批已接：
  主角只绑一个水域实例，自记状态位区分入水拍/移动拍（同为
  bEntering=true），调 `PlayWaterSplash`/`PlayWaterWade`
  （Catalog 现 26 槽，Water 类别 20m 裁剪）；本类不播声音。
- 静态查询 `GetPlayerWadingDepth(Player)` 供 HUD 初始化。

## 未验证项

- 未编译：首次在 UE5.5 构建机编译确认 API/链接（静态审计
  `audit_compile_risks.py` 0 ERROR/0 WARN 不能替代真编译）。
- 脚本未在编辑器实跑：占位标记替换、`box_extent` 经
  `set_editor_property` 是否触发 `OnConstruction` 同步碰撞盒
  （校验脚本查的是 `box_extent` 属性值；若碰撞盒未同步，
  运行时水面线以碰撞盒为准，须在编辑器里核对盒线框或改
  脚本直写组件），待首次装配实跑确认。
- 未 PIE/真机：浅/深切档手感、体力/体温速率、湿身时长、
  感染者跨河追击表现、跳跃离水恢复、死亡/重生/读档站在
  水里补查，均待真机手玩回校数值。
- 水面网格代码已落（见「水面网格」节）但未 PIE/真机看过：
  浅/深色差与不透明度、微光层层次、两带台阶接缝、借
  ghost Unlit 材质的平色观感、半透明排序（水花/天气
  粒子/角色腿部穿水面）、距离剔除与热降级关微光层，
  均待首次装配后 PIE/真机截图验收；专用水面材质
  `M_LD_WaterSurface` 生成脚本已落盘但未在编辑器实跑、
  资产未生成（已串入装配第 13 步，见「水面网格」节），
  双面/Fresnel 观感待首次装配后 PIE 核对；水花粒子
  仍未做（`OnWaterSplash` 只有委托接口）。
- 摩托涉水、伙伴犬/动物游泳、NPC 涉水未设计（进盒不触发）。

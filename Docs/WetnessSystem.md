# 雨天湿身系统（LDWetnessComponent）

2027-01-01 新增。只挂主角的玩家组件：下雨露天逐渐湿身、湿身加速体温流失、
室内/篝火旁加速变干，与既有涉水湿身统一口径不双重叠加。
**未编译验证**（本机无 UE 环境），数值均为骨架值待真机手玩回校。

## 实查结论（新增前既有实现）

| 系统 | 既有口径 | 本组件如何复用 |
|---|---|---|
| `World/LDWeatherSystem` | 天气状态机，30s 定时器，雨持续 180~420s，`OnWeatherChanged` 委托 | 只读监听委托 + 轮询 `CurrentWeather` 兜底，不改该文件 |
| `LDSurvivalComponent` | 体温 0~100/中性 50；下雨恒降温 0.04/s（**不分室内外**）；夜降 0.03/s；`AddBodyTemperature` 入口 | 湿身降温经 `AddBodyTemperature` 补差额；避雨时抵消其无差别淋雨降温（可关开关） |
| `World/LDWaterVolume` | 涉水出水湿身 60s、湿身降温 0.03/s、篝火旁干燥 ×4（约 15s）；静态查询 `GetPlayerWadingDepth` / `GetPlayerWetRemainingSeconds` | 涉水并入同一湿身值；降温记账防叠加；自然变干 60s、篝火 15s 与之对齐 |
| `World/LDCampfire` | 本身不烘干；`GetWarmth01(位置)>0` = 点燃取暖半径内 | 烘干判定复用，与涉水湿身同口径 |
| `World/LDWeatherVisuals` | 室内判定为私有头顶射线（+220~+1500cm、`ECC_WorldStatic`、2s 一次） | 同参数自查，不依赖视觉 Actor 是否存在 |

## 数值表

湿身值 `Wetness01` 连续 0~1，分档带滞回（升 0.25/0.60/0.95，降 0.18/0.52/0.88）：
干爽 → 微湿 → 湿透 → 浑身湿透。

| 场景 | 速率 | 湿透耗时/干透耗时 |
|---|---|---|
| 露天淋雨打湿 | +1/75 /s | 约 75s 湿透 |
| 涉水打湿 | 趋近目标 0.25/s（浅水目标 0.7、深水 1.0） | 约 4s 到顶 |
| 自然变干（无雨露天） | −1/60 /s | 约 60s 干透（同涉水湿身） |
| 避雨变干（室内/棚下） | −1/40 /s | 约 40s 干透 |
| 篝火烘干（点燃取暖半径内） | −4/60 /s | 约 15s 干透（同涉水湿身 ×4） |
| 雨中篝火旁 | 打湿与烘干相减，净 −0.053/s | 约 19s 干透 |

室内与篝火干燥取较快者、不叠乘。全部速率均为 `EditAnywhere` 属性
（`Systems/LDWetnessComponent.h`），真机回校改默认值或蓝图实例覆写。

## 降温统一口径（不双重叠加）

湿身降温目标值 = `Wetness01 × 0.03/s`（与涉水湿身 `WetCoolingPerSec` 同值）。
组件每拍只补「目标值 − 其它系统已施加的同类降温」：

- 涉水中（水域降温 0.06/0.12/s）或出水湿身计时中（0.03/s）：补 0；
- 露天淋雨（生存组件已施加 0.04/s ≥ 目标上限）：补 0；
- 雨停后 / 避雨时衣服还湿：全额按目标值降温（湿衣服持续失温）；
- 避雨时生存组件仍施加淋雨 0.04/s：组件先抵消它再按目标值降温，
  净效果只剩湿衣服失温。开关 `bOffsetSurvivalRainCoolingWhenSheltered`，
  主线将来把生存组件改成避雨感知后关掉防双重抵消。

镜像值 `AssumedSurvivalRainCoolingPerSec`（0.04）/
`AssumedWadingWetCoolingPerSec`（0.03）须与生存/水域默认值一致，
改那边同步改这里。已知既有叠加（非本组件引入、未擅自改）：露天淋雨时
涉水出水湿身，生存 0.04 + 水域 0.03 = 0.07/s，本组件补 0 不再加重；
主线若要封顶需改生存或水域文件。

体温量级参考：夜里淋雨湿透 = 夜降 0.03 + 淋雨 0.04 = 0.07/s；
雨停后湿透露天约 60s 变干、平均湿身降温约 0.015/s，共失温约 0.9 点；
篝火中心升温 0.30/s、边缘约 0.075/s，均压过湿身降温，烤火净回暖。

## 手机架构

无 Tick。下雨/湿身/涉水时 1Hz 定时器结算，干爽晴天降为 2s 心跳
（只查天气引用与涉水静态状态）；避雨射线 1 次/活跃拍，篝火列表
4s 缓存刷新。无粒子/材质/光源，默认均衡档（约 1920×864~2218×1024
动态、60 帧不烫）新增负载可忽略，热降级无需处理。

## 存档

**不进存档、不升存档版本。** 湿身是分钟级瞬时状态，与涉水湿身、
餐食增益同口径：读档当干身；死亡时组件自动清零，主线重生流程
也可显式调 `ClearWetness()`。

## 集成步骤（✅ 2027-01-01 集成批已接通：主角挂载、HUD 小字借 10Hz PollDirtyState 轮询、OnWetnessMessage 转 Toast Normal；未改存档，版本保持 v27）

1. 主角挂载（`LDPlayerCharacter.h/.cpp`，仿 MealBuff）：
   头文件加 `#include "Systems/LDWetnessComponent.h"` 与
   `UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category="Systems") ULDWetnessComponent* Wetness;`
   构造加 `Wetness = CreateDefaultSubobject<ULDWetnessComponent>(TEXT("Wetness"));`
2. HUD 小字提示（`UI/LDTouchHUDWidget` 既有低频脏轮询里）：
   读 `Wetness->GetStatusHintText()`，空文本隐藏小字，非空显示
   （如「衣服湿透 · 体温流失加快，找篝火烤干」「避雨中 · 衣服渐干」
   「篝火烘烤中 · 衣服快速变干」）。战斗按钮/物品栏布局不动。
3. Toast：绑 `OnWetnessMessage` 转既有 `ULDToastWidget::ShowToast(Message)`
   （Normal，不弹窗；文案已节流 20s：微湿/浑身湿透/干了三条）。
4. 可选：绑 `OnWetnessLevelChanged` 做图标显隐/着色；
   `GetWetness01()` / `GetEstimatedDrySecondsRemaining()` 做进度条/倒计时。
5. 可选清理：主线若把 `ULDSurvivalComponent` 淋雨降温改成避雨感知，
   同时关 `bOffsetSurvivalRainCoolingWhenSheltered`。

## 未验项

- 未编译（本机无 UE5）：include 与 UE5.5 API 已自查，待构建机首次编译确认。
- 玩家自建屋顶/墙体碰撞是否 `ECC_WorldStatic`、避雨射线能否检出，待真机确认
  （检不出则自建房内仍按露天打湿，需建筑线确认碰撞通道）。
- 树冠/桥下会被判避雨（与天气视觉同口径），手感是否可接受待真机。
- 75s 湿透 / 40s 室内干透等数值待真机手玩回校；HUD 小字与 Toast 呈现待集成后真机看。

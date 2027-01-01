# 照明弹熄灭 + 涉水音效（✅ 资产/槽位/调用点已接通）

2027-01-01 音效批补齐两个明确标注待补的口子：照明弹熄灭音
（`Docs/Flare.md` / `LDFlare.h` 标注「熄灭音待补」，燃烧循环此前
已接）、涉水水花声（`LDWaterVolume.h` 委托注释预留「集成层绑它调
ULDAudioManager 未来的水花槽」）。音频线生成资产、Catalog 槽位、播放接口；**✅ 集成批已按本文
接线点接通调用点**（战斗组件绑熄灭委托、主角只绑一个水域实例
自记状态位、导入/装配/预检计数同步 22 槽/21 ogg）。

## 资产（程序化自制，无版权问题）

`Tools/generate_water_flare_sfx.py` 实跑生成（确定性种子、44100 Hz
单声道、libvorbis -q:a 5，与现有 SFX 一致；全部声源低通压约
3.5 kHz 以下、爆点柔化，避开 4 kHz 以上尖锐高频，手机喇叭友好；
参数与授权口径见 `Content/Audio/LICENSES/SC_WaterFlareSFX_SelfMade.txt`，
听感不满意可同名替换 CC0 真录音、代码零改动）：

| 资产 | 时长 | 大小 | 内容 | 峰值 |
|---|---|---|---|---|
| `Content/Audio/SFX/SC_FlareExtinguish.ogg` | 1.50 s | 20406 B | 镁光嘶嘶衰减（sputter 断续）+ 余烬噼啪 | -3 dBFS 归一（实测约 -2.7 dB） |
| `Content/Audio/SFX/SC_WaterSplash.ogg` | 0.80 s | 12472 B | 入水扑通 + 水花团 + 水滴回落 | -3 dBFS 归一（实测约 -3.2 dB） |
| `Content/Audio/SFX/SC_WaterWade.ogg` | 0.60 s | 9762 B | 划水涌动短声，sin² 包络首尾归零 | -6 dBFS 归一（实测约 -5.8 dB，连播低电平） |

## Catalog 槽位与接口（已落，`Source/LastDawn/Audio/LDAudioManager.h/.cpp`）

Catalog 当时 22 槽（环境循环 7 + SFX 12 + UI 3；后加铃声/警钟三槽现 26 槽），本批尾部追加
3 槽（SFX 组内、UI 组前，不改旧槽）：`FlareExtinguish` /
`WaterSplash` / `WaterWade`，约定路径 `/Game/Audio/SFX/SC_<同名>`，
已进 `PreloadCatalogAsync` 预加载目录。新增
`ELDOneShotKind::Water`（枚举尾部追加，旧值不变）：节流 200 ms /
并发上限 2 / 抢占优先级 1（同战斗，声道满先丢水声）/ 距离裁剪
20 m（`WaterMaxAudibleDistance`，编辑器可调）/ ±6% 随机音高。
三声均走现有一次性机制：距离裁剪+平方衰减、并发总上限 12、
同类节流、切后台停一次性静音、资产未导入/未载完静默或排队
0.5 s 补播。无不支持项。

| 接口 | 类别/节流键 | 音量（代码侧倍率） | 裁剪距离 |
|---|---|---|---|
| `PlayFlareExtinguish(FVector)` | Combat / `LD_FlareExtinguish` | 0.7 | 40 m（Combat 口径） |
| `PlayWaterSplash(FVector, bDeep=false, VolumeScale=1)` | Water / `LD_WaterSplash` | 浅 0.6 / 深 0.85，再乘 VolumeScale（钳 0~1） | 20 m |
| `PlayWaterWade(FVector, bDeep=false)` | Water / `LD_WaterWade` | 浅 0.35 / 深 0.5（深水音高 0.92） | 20 m |

## 集成接线点（✅ 已按此接通）

### 1. 照明弹熄灭

- 绑 `ALDFlare::OnFlareExtinguished`（`FOnLDFlareEvent`，参数为
  照明弹本体），与发射/开伞同处绑：战斗组件 `TryLaunchFlare` 在
  `BeginLaunch` 前三委托一起绑最顺（池复用时注意解绑/防重复绑，
  与现有两委托同口径）。
- 回调里调
  `ULDAudioManager::Get(this)->PlayFlareExtinguish(Flare->GetActorLocation())`
  （判空后调，同现有快捷入口口径）。广播发生在 `FinishToPool`
  置 Idle 后、隐藏/回池前，位置仍是熄灭点，有效。
- 正常寿命到、落地续烧烧完、`ExtinguishNow()` 提前熄灭都走
  `FinishToPool` 同一广播，一处覆盖；`EndPlay`（切关卡/销毁）
  不广播、不播声，正确（防幽灵声）。
- 与燃烧循环衔接：循环在广播前已开始 0.8 s 淡出，熄灭声开头
  即满强度嘶声、1.5 s 衰减到稀疏余烬，两者叠播即交叉淡变，
  集成层不要再手动停循环或加延迟。

### 2. 涉水水花/划水

- 绑 `ALDWaterVolume::OnWaterSplash`（参数 `Player, Depth,
  bEntering`）。注意广播口径：入水拍与涉水移动节流拍（默认
  `SplashIntervalSeconds=0.45` s 一拍）**同为 `bEntering=true`**，
  委托本身分不出入水还是移动水花，集成层须自记一枚状态位区分：

  ```cpp
  // 集成层成员：bool bWasInWater = false;
  void OnWaterSplash(AActor* Player, ELDWadingDepth Depth, bool bEntering)
  {
      ULDAudioManager* Audio = ULDAudioManager::Get(this);
      if (!Audio || !Player) return;
      const bool bDeep = (Depth == ELDWadingDepth::Deep);
      const FVector Loc = Player->GetActorLocation();
      if (!bEntering)
      {
          // 出水：复用入水声、音量打折（出水水花小于入水）
          Audio->PlayWaterSplash(Loc, bDeep, 0.7f);
          bWasInWater = false;
      }
      else if (!bWasInWater)
      {
          Audio->PlayWaterSplash(Loc, bDeep); // 入水
          bWasInWater = true;
      }
      else
      {
          Audio->PlayWaterWade(Loc, bDeep);   // 涉水移动划水
      }
  }
  ```

- 绑定实例数：涉水状态是全局共享量，`OnPlayerWadingChanged`
  注释明说只绑一个水域实例、全绑收重复广播；`OnWaterSplash`
  同理只绑一个实例（或绑全部但靠节流键去重——Water 节流
  200 ms、两键独立，能拦同拍重复，但状态位会被重复拍打乱，
  不推荐）。关卡无水域/水域流式卸载时状态位残留的兜底：
  出水拍必广播（`bEntering=false`）会清位；水域卸载走
  EndPlay 的出水路径同样广播，集成时 PIE 验证一遍。
- 定位用玩家 Actor 位置即可（听者即玩家，距离衰减约满音量；
  20 m 裁剪只防异常远播）。深浅分档直接用委托 `Depth`，
  不用再查水深。
- 跳跃出水再落水会重新入水广播 -> 再播一声入水水花，符合
  「浅滩跳跃赶路」玩法预期，不用特殊处理。
- 感染者涉水不广播（水域类口径），无怪用水声，不用管。

### 3. 导入与计数同步（✅ 集成批已同步）

- `Tools/EditorScripts/import_audio_assets.py` CATALOG 表加三件：
  `("SFX/SC_FlareExtinguish.ogg", False, 50)`、
  `("SFX/SC_WaterSplash.ogg", False, 50)`、
  `("SFX/SC_WaterWade.ogg", False, 50)`（一次性不循环、压缩
  质量 50，同照明弹两件口径）。
- `Tools/EditorScripts/run_all_setup.py` EXPECTED_AUDIO 19 -> 22 件；
  `Tools/Packaging/preflight_project.py` EXPECTED_AUDIO_OGG
  18 -> 21 件；`Docs/Flare.md` / `Docs/WaterSystem.md` /
  AssetManifest 等文档的音频计数与「待补」标注同步。
- 不升存档版本（纯音频，无状态入档）。

## 未验证

- 未编译（本机无 UE/无显卡）：新枚举值、新槽位与三接口按现有
  一次性机制同构写法，待首次编译确认。
- 资产未导入 UE：实际听感、音量平衡（熄灭 0.7 / 水花浅 0.6
  深 0.85 / 划水浅 0.35 深 0.5 均为骨架值）、涉水连播是否
  刺耳/机械、手机喇叭表现，须 PIE + 真机（REDMI）试听回校；
  均衡档默认负载只多三件短一次性声、并发上限不变，不影响
  发烫口径（真机温度仍以实测为准）。
- `OnWaterSplash` 只绑一个实例的去重口径、状态位在水域卸载/
  读档站水里等边界下的清位，待集成 PIE 验证。

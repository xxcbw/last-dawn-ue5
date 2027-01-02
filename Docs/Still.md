# 蒸馏器（ALDStill）

> 状态：**已全接通（2027-01-02 蒸馏器批）**：建造表 Still 行
> （木板6+废铁6+陶罐1/耐久220+ghost 实形+非空拒拆+修理/设血
> RefreshPauseState）、主角分发（破损修理 > 取酒满包不吞剩余
> 退仓 > 投料发酵酿+木炭原子扣失败全退 > 状态 Toast）、存档
> 升 **v51** Stills 按 StillId 对号（旧档 <51 整段跳过；v50 已
> 被并行信号塔线占用，故顺延 v51）、关卡预置 Still_Camp_01
> (380,1450) yaw-90（发酵桶东侧酿酒角）+重建保留+校验 FAIL、
> 炉火吸引 0.16 接入光源扫描列取 max、新物品 Spirits 烈酒
> 登记+图标真生成、计数同步物品/图标 109→110 件（109 为并行
> 迷彩套装批落盘后的实查值）。未编译验证（本机无 UE 环境），
> 数值均为骨架值待真机手玩调。

## 实查依据（既有通道）

- 设施模式照染坊 `World/LDDyeVat.h/.cpp`（建造造价静态表
  `BuildCosts()`/`SuggestedMaxHealth`、ghost 实形
  `GetPlaceholderPartLayouts()`、单批+排队料仓+成品仓预留
  防溢、耐久 ≤30% 破损暂停、非空拒拆
  `CanDemolish()`/`GetDemolishBlockReason()`、Interact 委托
  分发、存档结构 `FLD*SaveData` + `ExportSave()/ApplySave()`、
  5 秒定时器无 Tick、占位拼装染色非白膜）与陶器坊
  `World/LDPottery.h/.cpp`（酸雨自查主角
  `ULDAcidRainComponent::IsAcidRaining`、炉火 emissive+
  无阴影点光源+烟件距离裁剪、光源吸引
  `GetLightAttractionBonusAt` 距离衰减）。
- 物品 Id 实查 `Systems/LDItemTypes.cpp`：`FermentedBrew`
  发酵酿、`Charcoal` 木炭、`Plank` 木板、`Scrap` 废铁、
  `ClayPot` 陶罐（陶器坊成品）均存在，造价陶罐 1 按原案
  落地、不编造 Id。
- 饮用增益照发酵酿壮行口径走既有餐食通道
  `ULDMealBuffComponent`，新增种类 `Fiery`「烈酒暖身」
  （枚举尾追加，不重排既有种类）。

## 定位与配方

发酵桶的下游精馏：浊酿蒸成烈酒，给发酵酿除直接饮用外的
加工出口，木炭作炉火燃料（与陶器坊烧窑同燃料口径）。

| 批次 | 投入 | 产出 | 蒸馏时长 |
|---|---|---|---|
| 蒸馏批 | 发酵酿 FermentedBrew ×2 + 木炭 Charcoal ×1 | 烈酒 Spirits ×1 | 420 秒 |

- 单器一批 + 排队料仓 `QueueCapacity` 4 批（不含在蒸本批），
  按投料顺序自动续蒸，投料不必等上一批蒸完。
- 成品仓 `ReadyCapacity` 8 件。投料预留校验：现有成品 +
  在蒸产出 + 排队产出 + 新批产出 > 8 拒绝投料
  （`CanLoadBatch` 中文原因），满仓不吞料、不溢出。
- 异常下（蓝图改小容量等）蒸成时仓内装不下：本批成品暂留
  器内（`IsWaitingForReadySpace()`），取酒腾仓后自动入仓
  续蒸，不吞成品；满包取酒传容量 0 不扣成品、剩余留器。
- 天气：**普通雨不停**（有顶盖冷凝管、炉火在灶膛内，不套
  陶器坊雨天半速）；**酸雨暂停**（自查主角酸雨组件，进度
  保留不吞料，雨停自动继续；酸雨中投料先入排队、取酒照常）。
- 破损（耐久 ≤30%）：不能投料、在蒸暂停（进度保留不吞料）、
  排队不开蒸；修理回线以上自动恢复。取酒破损时照常。
- 炉火吸引：蒸馏中（含酸雨/破损暂停，炉火未熄）原始加成
  `AttractionBonus` 0.16、满额半径 200cm/外半径 750cm 线性
  衰减；已接入 `ULDLightAttractionComponent` 扫描列
  （`ComputeStillBonus`，与篝火/烛光/窑火/烟火/玻璃工坊/
  榨油坊气味/陶器坊各列取 max 不叠加，再加手电、1.75 封顶，
  暴露来源新增 `Still`/`FlashlightAndStill`+Toast）。点光源
  单盏暖光 500/半径 600cm、`CastShadows` 恒 false 全档无
  阴影，远于 6000cm 裁剪隐藏。
- 手机架构：无 Tick；仅器内有本批/排队时跑 5 秒一拍定时器
  （首拍错峰），空器/蒸成待入仓停表零轮询，暂停期间跑表
  现查恢复。战斗按钮常驻、物品栏布局不动，反馈 Toast
  Normal 不弹窗。默认均衡档新增负载：蒸馏时一盏无阴影点
  光源 + 0.2Hz 定时器。

## 建造与耐久

- 造价 `ALDStill::BuildCosts()`：木板 Plank ×6 + 废铁
  Scrap ×6 + 陶罐 ClayPot ×1（木架/冷却桶、废铁蒸馏锅与
  冷凝管、陶罐作接酒罐）。
- 耐久 `SuggestedMaxHealth` 220（木铁件，高于染坊 200、
  低于石砌陶器坊 280）。
- ghost 实形 `GetPlaceholderPartLayouts()`：石基座 + 灶膛 +
  两层蒸馏锅 + 锅盖 + 斜置冷凝管 + 冷却桶/桶箍 + 出酒嘴 +
  支架双柱 + 炭料箱；灶口炉火光、烟件、成品酒瓶堆为状态件
  （空器不显，预览与实放一致）。
- 拆除守卫接建造组件 `CanDemolishPiece`：在蒸/排队/成品仓
  非空拒拆，原因走 `GetDemolishBlockReason()` 分因文案。

## 新物品 Spirits（烈酒）

物品表尾追加（`LDItemTypes.cpp`，不重排、不因物品行升存档
版本）：Consumable/堆叠 10/0.5kg/Uncommon/快捷栏可用，即时
回复饱食 10+水分 20（低于发酵酿 15/35，烈酒不解渴）。

- 饮用增益 `ELDMealBuffKind::Fiery`「烈酒暖身」：体力恢复
  ×1.8（`SpiritsStaminaMultiplier`）、300 秒
  （`SpiritsDurationSeconds`），并持续回暖体温（复用
  `WarmingPerSecond` 0.02/s、舒适上限封顶，同草药茶暖胃
  口径）；与振奋/壮行共存取 max 不叠乘
  （`GetStaminaRegenMultiplier` 烈酒优先）。增益不进存档，
  读档/重生消失（同餐食口径）。烹饪熟练度时长加成同既有
  通道自动生效。
- 腐败 0.1/游戏小时（`LDFoodSpoilageComponent` 登记，烈酒
  耐储、慢于发酵酿 0.3）。
- 图标 `T_Icon_Spirits` 已由 `Tools/generate_item_icons.py`
  DRAWERS 真生成 256×256 PNG 到 `Content/UI/Icons/`（本线
  只生成这一张，未重跑全表）。
- 计数同步 109→110 件：`generate_item_icons.py` DRAWERS、
  `import_item_icons.py` CATALOG、`run_all_setup.py`
  EXPECTED_ICONS 三处清单 + README/AssetManifest 现行计数
  （preflight EXPECTED_ICONS 解析 run_all_setup、无硬编码
  计数，自动跟随）。历史批次的 107/109 记述不改。

## 主角 Interact 分发

`ALDPlayerCharacter::Interact()` 射线命中分支绑
`OnStillInteractRequested` 后调 `Still->Interact(this)`；
`HandleStillInteractRequested` 优先级：

1. 破损（`IsBroken()`）→ `Building->RepairActorPiece(Still,
   "Still")`，成功后 `RefreshPauseState()`；
2. 有成品 → 查 `CapacityFor(SpiritsItemId)` 后
   `TakeReady(容量)`，`AddItem` 入包、剩余经 `AddReady`
   退回成品仓，满包 Toast 不吞；
3. 投料 → `CanLoadBatch` 预检后 `ConsumeItems` 原子扣
   发酵酿+木炭，`LoadBatch` 返回 false 全额退回；
4. 其余 Toast `GetStatusText()`。

## 关卡预置

- `create_main_level.py`：`STILL_PLACEMENTS` 预置
  `Still_Camp_01` (380,1450) yaw-90（发酵桶 (0,1450) 东侧
  酿酒角，距发酵桶 380cm、房车 (560,940) 约 540cm，避开
  既有预置件），`_place_stills()` 走 `_place_id_facility`
  managed tag 幂等摆放（label `LD_Still_<Id>`），主流程在
  染坊之后调用。
- `ld_validate_camp01.py`：`EXPECTED["still_*"]` +
  `_check_stills` FAIL 项（真类+StillId 恰为预置值，缺失/只剩
  占位标记 FAIL）。
- `ld_generate_camp01.py`：重建保留名单加类名 `LDStill` 与
  label 前缀 `LD_Still_`。
- 三脚本 `py_compile` 已过；未在编辑器实跑，站位待 PIE 核对。

## 存档 v51

- `LDSystemSaveData.h`：include `World/LDStill.h`，
  `FLDWorldSaveData` 尾加 `TArray<FLDStillSaveData> Stills`。
- `LDSaveGameEx.h`：`CurrentSaveVersion` 50 → 51，版本注释
  加 v51 蒸馏器条（v50 为并行信号塔线，本批顺延）。
- `LDSaveSubsystem.cpp`：收集侧全图 `ALDStill` 按 StillId
  去重 `ExportSave()`（空器入档）；恢复侧仅当
  `LoadedSaveVersion >= 51` 且数组非空才按 StillId 对号
  `ApplySave()`，旧档整段跳过不重置，恢复在建造组件
  `ImportFromSave` 之后。
- `Tools/Audit/audit_save_symmetry.py`：S3 守卫表加
  `(51, "Stills", "蒸馏器")` 逐字段核对。

## 未验项

- 未编译（本机无 UE 环境）：新枚举种类、五参委托、存档结构
  等 UHT/编译语义待首次云构建确认。
- 关卡脚本未在编辑器实跑，预置站位/HitBox 防穿/ghost 实形
  待 PIE/真机截图确认。
- 真机未验：蒸馏时长、造价、增益数值均为骨架值；图标只验
  PNG 落盘与尺寸，游戏内 UI 显示待导入资产后验。
- 移动端三档实际数值不变：本批不改渲染档位，默认均衡档仅
  多一盏无阴影点光源（蒸馏+近距时）与 0.2Hz 定时器。

# 染坊（ALDDyeVat）

> 状态：**已全接通（2027-01-02 集成批）**：建造表 DyeVat 行
> （木板6+石头6+纤维4/耐久200+ghost 实形+非空拒拆+修理/设血
> RefreshPauseState）、主角分发（破损修理 > 取货两样满包不吞
> 剩余退仓 > 投料布料批优先/无布料丝绸批原子扣料失败全退 >
> 状态 Toast）、存档升 **v49** DyeVats 按 DyeVatId 对号（旧档
> <49 整段跳过）、关卡预置 DyeVat_Camp_01 (900,260) yaw180
> （蚕架北侧纺织区）+重建保留+校验 FAIL、迷彩隐蔽加成已接
> （见 §隐蔽加成）、计数同步物品 100→107 件。未编译验证
> （本机无 UE 环境），数值均为骨架值待真机手玩调。

## 实查依据（既有通道）

- 设施模式照陶器坊 `World/LDPottery.h/.cpp`（建造造价静态表
  `BuildCosts()`/`SuggestedMaxHealth`、ghost 实形
  `GetPlaceholderPartLayouts()`、耐久 ≤30% 破损暂停、非空拒拆
  `CanDemolish()`/`GetDemolishBlockReason()`、Interact 委托分发、
  存档结构 `FLD*SaveData` + `ExportSave()/ApplySave()`、5 秒定时器
  无 Tick、占位拼装染色非白膜）与石磨磨坊 `World/LDMill.h`
  （料斗排队 + 成品仓预留防溢）。
- 物品 Id 实查 `Systems/LDItemTypes.cpp`：`Cloth` 布料（Resource/
  堆叠 20/0.2kg）、`SilkCloth` 丝绸（Resource/20/0.15kg）、
  `Herb` 草药（Resource/50/0.1kg）、`Plank` 木板、`Stone` 石头、
  `Fiber` 纤维均存在。无专用染料物品，草药即草木染料。
- 护甲数值实查 `Systems/LDEquipmentComponent.cpp`
  `DefaultArmorDefs()`：布夹克 Body 防御 7/耐久 80，皮夹克
  Body 防御 10/耐久 120。
- 潜行实查 `Systems/LDStealthComponent.h`：只有姿态感知倍率
  `GetPerceptionMultiplier()`（蹲伏静止 0.35 / 蹲行 0.50 /
  站立静止 0.85 / 站立步行 1.00 / 疾跑 1.35），**无外部修正
  接口**（无 AddModifier 类入口），`FLDArmorDef` 也无隐蔽字段。
  隐蔽加成因此未接，见 §隐蔽加成待接。

## 定位与配方

织布机/蚕架的纺织下游：布料、丝绸浸草药染液染成迷彩色，
给草药除医疗外的纺织出口。

| 批次 | 投入 | 产出 | 染色时长 |
|---|---|---|---|
| 布料批 `ELDDyeKind::Cloth` | 布料 Cloth ×2 + 草药 Herb ×2 | 迷彩布 DyedCloth ×2 | 300 秒 |
| 丝绸批 `ELDDyeKind::Silk` | 丝绸 SilkCloth ×1 + 草药 Herb ×2 | 染色丝绸 DyedSilk ×1 | 360 秒 |

- 单缸一批 + 排队料仓 `QueueCapacity` 4 批（不含在染本批），
  按投料顺序自动续染，投料不必等上一批染完。
- 成品仓 `ReadyCapacity` 12 件两样成品共用。投料预留校验：
  现有成品 + 在染产出 + 排队产出 + 新批产出 > 12 拒绝投料
  （`CanLoadBatch` 中文原因），满仓不吞料、不溢出。
- 异常下（蓝图改小容量等）染成时仓内装不下：本批成品暂留
  缸内（`IsWaitingForReadySpace()`），取货腾仓后自动入仓
  续染，不吞成品；满包取货传容量 0 不扣成品、剩余留缸。
- 破损（耐久 ≤30%）：不能投料、在染暂停（进度保留不吞料）、
  排队不开染；修理回线以上自动恢复。取货破损时照常。
  天气不影响冷浸（雨天/酸雨照常，不套窑火口径）。
- 手机架构：无 Tick、无光源（染缸不发光、夜间不吸引感染者、
  不接光源吸引扫描）；仅缸内有本批/排队时跑 5 秒一拍定时器，
  空缸停表零轮询（只有成品待取、染成待入仓也停表）。

## 建造与耐久（静态表，待主线登记建造表）

- 造价 `ALDDyeVat::BuildCosts()`：木板 Plank ×6 + 石头
  Stone ×6 + 纤维 Fiber ×4（木箍染缸/晾布架、石基座、
  纤维滤布/绑绳；量级与织布机 8/4/4、陶器坊石 8+板 4 同档）。
- 耐久 `SuggestedMaxHealth` 200（木石件，高于织布机 180、
  低于石砌陶器坊 280）。
- ghost 实形 `GetPlaceholderPartLayouts()`：石基座 + 两层
  缸体 + 缸沿 + 晾布架双立柱/横杆 + 染料桶；缸内染液面、
  晾架迷彩布片为状态件（空缸不显，预览与实放一致）。

## 新物品与下游（已登记）

物品表尾追加（`LDItemTypes.cpp`，不重排、不升存档版本）：

| Id | 名称 | 类别/堆叠/重量 | 品质 |
|---|---|---|---|
| `DyedCloth` | 迷彩布 | Resource/20/0.2kg | Uncommon |
| `DyedSilk` | 染色丝绸 | Resource/20/0.15kg | Uncommon |
| `CamoJacket` | 迷彩外套 | Tool/1/0.9kg | Uncommon |

下游已接通一条（迷彩布 → 迷彩外套）：

- 配方 `CamoJacket`（`LDCraftingComponent::DefaultRecipes()`
  表尾）：迷彩布 ×2（正好一批布料批产出）+ 纤维 ×2，
  绑工作台 12 秒。
- 护甲表（`LDEquipmentComponent::DefaultArmorDefs()` 表尾）：
  Body 槽防御 8.5 / 耐久 100，介于布夹克 7/80 与皮夹克
  10/120 之间。已穿随现有装备存档按 ItemId+耐久落盘。
- 图标 `T_Icon_DyedCloth` / `T_Icon_DyedSilk` /
  `T_Icon_CamoJacket` 已由 `Tools/generate_item_icons.py`
  DRAWERS 真生成 256×256 PNG 到 `Content/UI/Icons/`
  （本线只生成这 3 张，未重跑全表）。

染色丝绸下游（高级衣物/游商高价）未接，待办，不假接。

迷彩布下游已扩成整套（2027-01-02 迷彩套装批）：新增迷彩帽
`CamoCap`（Head 防御 5.5，配方迷彩布×1+纤维×1 工作台 7 秒）
与迷彩裤 `CamoPants`（Legs 防御 6.5，配方迷彩布×2+纤维×1
工作台 10 秒），与迷彩外套凑整套，隐蔽三件连乘约 0.727
（钳下限 0.65），计数物品/图标 107→109 件、配方 75→77 条、
护甲 14→16 件，存档不升版。详见 `Docs/CamoSet.md`。

## 隐蔽加成（已接，集成批）

已按方案 1 接通：`ULDStealthComponent::
SetEquipmentPerceptionMultiplier(float)`（默认 1.0、钳制
0.5~1.0，`GetPerceptionMultiplier()` 返回姿态倍率 × 该值）。
接线点为主角既有 `OnEquipmentChanged` 处理
`HandleEquipmentChangedForVisual`（穿/卸/换装/损坏自动卸/
读档恢复/死亡卸装都经此事件，无 Tick 轮询）：Body 槽为
`CamoJacket` 写 0.85（发现距离再降 15%，与蹲伏连乘），
否则恢复 1.0。不进存档，读档恢复装备时事件重写。

迷彩套装批（2027-01-02）已扩为三件连乘：帽 ×0.93、外套
×0.85、裤 ×0.92，整套约 0.727、连乘钳下限 0.65，每次
装备变更整套重算、脱下即时恢复，口径见 `Docs/CamoSet.md`。

## 集成清单（已接通，集成批逐条落地；下为原清单存档）

### 1. 建造表 `Systems/LDBuildingComponent.cpp`
- 文件头 include `World/LDDyeVat.h`（照 LDPottery include 行）。
- `ULDBuildingComponent::DefaultDefs()` 加一行（照 Pottery 行）：
  `Add(TEXT("DyeVat"), TEXT("染坊"), ELDBuildSnapType::Prop,
  ALDDyeVat::BuildCosts(), ALDDyeVat::SuggestedMaxHealth);`
  并把该行 `PieceClass` 显式指
  `FSoftObjectPath(TEXT("/Script/LastDawn.LDDyeVat"))`。
- `CanDemolishPiece()` 加染坊分支：`Cast<ALDDyeVat>` 后查
  `CanDemolish()`，拒绝原因走 `GetDemolishBlockReason()`
  （照 Pottery 分支）。
- `SetPieceHealth()` 与 `RepairPiece()`（及
  `RepairActorPiece()` 路径如陶器坊有对应分支）加染坊分支：
  耐久变化后调 `RefreshPauseState()`（破损暂停/修回即时恢复）。
- `ApplyGhostMesh()` 加 `GhostPieceId == "DyeVat"` 分支，
  用 `ALDDyeVat::GetPlaceholderPartLayouts()` 拼 ghost 实形
  （照 Pottery 分支）。

### 2. 主角 Interact 分发 `LDPlayerCharacter.h/.cpp`
- 头文件前向声明 `class ALDDyeVat;` + 声明
  `UFUNCTION() void HandleDyeVatInteractRequested(ALDDyeVat* DyeVat, AActor* Interactor);`
  （照 `HandlePotteryInteractRequested`）。
- cpp include `World/LDDyeVat.h`；`ALDPlayerCharacter::Interact()`
  命中分支加染坊：`OnDyeVatInteractRequested.AddUniqueDynamic`
  后调 `DyeVat->Interact(this)`（照 Pottery 分支）。
- `HandleDyeVatInteractRequested` 分发优先级：
  1. 破损（`IsBroken()`）→ `Building->RepairActorPiece(DyeVat,
     FName(TEXT("DyeVat")))`，成功后 `RefreshPauseState()`；
  2. 有成品（`GetTotalReadyCount() > 0`）→ 迷彩布、染色丝绸
     各查 `InventoryComp->CapacityFor(DyedClothItemId /
     DyedSilkItemId)` 后 `TakeReady(Kind, Capacity, this)`，
     `AddItem` 入包、剩余经 `AddReady(Kind, Leftover)` 退回；
  3. 投料 → 先 `CanLoadBatch(Kind, Reason)` 拿中文原因；
     种类选择建议：背包布料够一批优先布料批，无布料但丝绸
     够时走丝绸批（单键下丝绸批在无布料可投时才轮到）；
     规格查 `GetBatchRecipe()`，`RemoveItem` 原子扣除主料+
     草药后 `LoadBatch(Kind, this)`，返回 false 全额退回；
  4. 其余情况 Toast `GetStatusText()`。
  反馈走 Toast Normal 不弹窗（同陶器坊）。

### 3. 存档升版（当前 `CurrentSaveVersion` 48，预计升 v49）
- `Systems/LDSystemSaveData.h`：include `World/LDDyeVat.h`，
  `FLDWorldSaveData` 加 `TArray<FLDDyeVatSaveData> DyeVats;`
  并注明 v49。
- `Systems/LDSaveGameEx.h`：`CurrentSaveVersion` 48 → 49，
  版本注释加 v49 染坊条（旧档 <49 整段跳过染坊恢复、
  不重置；DyedCloth/DyedSilk/CamoJacket 物品行追加表尾
  不另升版）。
- `Systems/LDSaveSubsystem.cpp`：include `World/LDDyeVat.h`；
  `CapturePlayerAndWorldState()` 全图 `ALDDyeVat` 按
  `DyeVatId` 去重 `ExportSave()`（空缸同样入档，照 Pottery
  收集段）；`ApplyPlayerAndWorldState()` 仅当
  `LoadedSaveVersion >= 49` 且数组非空才按 `DyeVatId`
  对号 `ApplySave()`，恢复在建造组件 `ImportFromSave`
  之后（照 Pottery 恢复段）。
- 跑 `Tools/Audit/audit_save_symmetry.py` 确认收集/恢复对称。

### 4. 关卡预置（可选，照陶器坊三件套）
- `Tools/EditorScripts/create_main_level.py`：加染坊预置表
  （类路径 `/Script/LastDawn.LDDyeVat`，建议
  `DyeVatId="DyeVat_Camp_01"`，摆织布机/蚕架附近纺织区，
  缸口 +X 朝营地中心，坐标主线定）。
- `Tools/EditorScripts/ld_generate_camp01.py`：类名/标签
  前缀清单加 `LDDyeVat` / `LD_DyeVat_`。
- `Tools/EditorScripts/ld_validate_camp01.py`：加染坊校验段
  （类名 + `DyeVatId` 恰为预置值）。
- 不预置也行：玩家自建件 `BeginPlay` 按落点派生
  `DyeVat_Built_<X>_<Y>`，建造表接通后即可建。

### 5. 计数/清单同步
- `Tools/EditorScripts/import_item_icons.py` 的 `CATALOG`
  加 `"DyedCloth", "DyedSilk", "CamoJacket"`（并同步文件头
  计数注释）；编辑器内跑导入刷新资产。
- `Tools/generate_item_icons.py` 文件头计数注释、
  README/Docs 中物品/配方/设施总数与本批新增对齐
  （本线未改任何计数）。
- 如有图鉴/成就条目涉及纺织链，主线决定是否加迷彩外套条目
  （本线未接）。

### 6. 隐蔽加成
- 见 §隐蔽加成待接，未接前不要在 UI/文案宣称迷彩外套降
  发现距离（物品描述只写「不扎眼」，未承诺数值）。

## 未验项

- 未编译（本机无 UE 环境）：`ELDDyeKind` 枚举数组进存档
  结构、五参委托、引用返回成品仓计数等 UHT/编译语义待
  首次云构建确认。
- 建造表/Interact/存档 v49/关卡预置已接（见文首状态），
  但未编译、未在编辑器实跑关卡脚本，实际可建可用待首次
  云构建与 PIE/真机验证。
- 真机未验：染色时长、造价、防御数值均为骨架值；占位
  拼装视觉、HitBox 防穿、ghost 实形待真机截图确认。
- 图标只验了 PNG 落盘与尺寸，游戏内 UI 显示待导入资产后验。

# 温室大棚（Greenhouse，v34）

种植线冬季延伸：建在菜园上，棚内作物加速生长、冬季/寒潮防冻。
只借《明日之后》式营地设施玩法，不抄素材。

## 玩法口径

- 建造：建造面板「温室大棚」（Prop 自由摆放），造价木板 x12 +
  废铁 x6 + 纤维 x8，耐久 260。建议建在营地菜园中心：覆盖半径
  420cm，菜园 6 块地（280cm 间距 3x2）全覆盖。
- 通风口（棚外控制柱单一交互键切换，锈橙柱）：
  - 关闭（默认）：棚内生长 x1.5、湿度蒸发 x0.7（保湿），冬季/
    寒潮冻害免疫、冬季减速不适用。
  - 打开：生长 x1.25、湿度蒸发 x1.0，不再防冻。夏季开棚更快，
    入冬/寒潮前记得关棚。
- 棚膜破损（耐久 <= 30%）：庇护整体失效，交互控制柱改为修理
  请求（自建座走建造修理造价、预置座同公式扣料；材料不足
  Toast + PlayUIError）。建造面板修理同样有效，修回 30% 以上
  庇护自动恢复。拆除恒可拆，棚内作物只失去庇护不被吞。
- 露天冻害（本批新增，`LDCropPlot::StepGrowth`）：冬季生长
  x0.35 并累计冻害，寒潮进行中生长再 x0.5、冻害累计 x4；
  累计满 1800 秒枯萎（成熟久置同样适用）。非冰冻期或防冻棚内
  冻害 x2 消退。受冻过半时地块提示文案警告。

## 接线

- `World/LDGreenhouse.h/.cpp`：建造构件本体（继承
  `ALDBuildPiece`），5 秒一拍（0.2Hz）复查覆盖地块/破损/气候，
  一块地没覆盖到停表零轮询；无常驻 Tick。经地块
  `SetGreenhouseShelter/ClearGreenhouseShelter` 登记庇护参数
  （生长倍率/湿度倍率/防冻标记）真进生长结算。
- 季节/寒潮现查玩家 Pawn 的 `ULDSeasonComponent` /
  `ULDColdSnapComponent`（同刷怪导演口径，不缓存组件指针）。
- 建造注册：`ULDBuildingComponent::DefaultDefs` 的 Greenhouse
  行（PieceClass 指 `/Script/LastDawn.LDGreenhouse`）；修理委托
  预置座 BeginPlay 扫描绑、自建座生成时绑；拆除在
  `CanDemolishPiece` 登记恒可拆。
- 主角 Interact 射线命中控制柱后调温室 `Interact`，反馈走既有
  单槽 Toast，失败走 PlayUIError；棚体无碰撞可走进棚内，交互
  盒只罩控制柱不截胡地块射线。

## 存档 v34

- `WorldData.Greenhouses`：每座一条 `FLDGreenhouseSaveData`
  （GreenhouseId + 通风口开关），收集/恢复在
  `ULDSaveSubsystem` 与发酵桶对称；位置/耐久走建造记录。
- 同版 `FLDCropPlotSaveData.FrostSeconds`：作物冻害累计落盘，
  旧档反序列化为 0。
- 旧档（v33 及以前）：Greenhouses 为空数组，恢复侧按读入版本
  <34 整段跳过，不拿默认关棚覆盖活温室通风口；之后写档开始
  捕获。`CurrentSaveVersion` 已升 34，版本表与迁移注释已登记。

## 未验项

- 未编译（本机无 UE 环境）：include/宏/委托仿发酵桶、探照灯、
  种植地块现有写法，首次云构建时以编译结果为准。
- 数值（造价/耐久/倍率/冻害线/覆盖半径）为骨架值，待真机
  手玩调；占位拼装视觉待真机截图微调（棚顶坡面/通风口盖板
  位置、控制柱辨识度）。
- 流式子关卡晚加载的地块在温室停表时不会被自动发现，交互/
  开关通风口时复查补上（已知口径）。
- ghost 预览仍是基类占位盒，未做实形预览（同发酵桶）。

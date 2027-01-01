# 奶酪下游配方 CheeseRecipes（奶酪炖肉）

> 状态：**已落地**（2027-01-01 奶酪下游配方批）：新餐食物品 `CheeseStew` 奶酪炖肉登记（物品表尾）+ 篝火配方（配方表尾）+ 复用既有餐食增益「饱腹」+ 腐败登记 + 图标真生成（默认表图标 87→88 件，三处功能清单同步）。**不升存档版本**（新 Id 旧档无此物、读档无碍；增益不进存档，沿既有口径），未改 `LDPlayerCharacter`/`LDBuildingComponent`/`LDSaveSubsystem`，无 Tick、无弹窗（增益 Toast/增益条走既有 HUD 通道）。
> ⚠️ **未编译、未真机验**：本机无 UE5 环境，代码未编译验证、未打包、未装机实测；数值均为骨架值，待首次云构建出包后真机手玩调。

## 玩法定位

奶酪 `Cheese`（奶酪压制架成品，见 `Docs/CheesePress.md`：2 份羊奶压 900 秒出 1 份、饱食 65、腐败 0.15/游戏小时慢腐储备粮）此前只有单吃一条出口。本批给它一条篝火深加工出口：**奶酪炖肉**——把储备粮化进炖肉，换更高的即时饱食 + 限时饱腹增益，代价是炖成餐食后腐败升到餐食档、不能再当储备粮久放。取舍点：奶酪留着慢慢吃（耐储），还是出远门前在篝火现炖现吃（顶饱+增益）。只借末世生存烹饪增益玩法，不抄素材。

## 配方与数值（与既有餐食对齐、不超模）

| 项 | 值 | 对照 |
|---|---|---|
| 配方 `CheeseStew` | Cheese ×1 + RawMeat ×1 + Wood ×1，绑 Campfire 站，15 秒 | 营地炖肉 HeartyStew：RawMeat ×2 + Herb ×1 + Wood ×1、篝火 15 秒——同站同时长；少吃 1 生肉+1 草药、多吃 1 奶酪（加工链 2 羊奶+900 秒） |
| 产物物品 | Consumable / 堆叠 10 / 0.7kg / 快捷栏可用 / Uncommon | 堆叠同三餐食口径（10）；重量=奶酪 0.3+生肉 0.4 |
| 即时回复 | 回血 10 / 饱食 85 / 水分 0 | 营地炖肉回血 10/饱食 80；奶酪单吃饱食已 65，只高 5，不靠数值碾压，贵在加工链与材料取舍 |
| 限时增益 | 复用「饱腹」Satiating：饱食/水分衰减 ×0.5、300 秒 | 与营地炖肉同种类同数值（`ULDMealBuffComponent`，`CheeseStewDurationSeconds=300`）；同种连吃只刷新到满时长、不叠乘，两道炖肉不能叠出双倍衰减减免 |
| 腐败 | 1.8/游戏小时 | 同营地炖肉/鱼汤餐食档（`LDFoodSpoilageComponent::DefaultTable` 已登记）；奶酪单吃 0.15 慢腐，炖成餐食现做现吃 |
| 图标 | `T_Icon_CheeseStew.png` 256×256 RGBA 真生成 | 铁锅+化开酪面（气泡孔+酪滴垂沿）+肉块，与营地炖肉棕褐汤面、奶酪楔形块区分；灰黄低饱和 |

增益时长仍吃烹饪熟练度加成（既有通道，吃下时一次算定），死亡清增益、读档不带增益，均沿既有口径，无新增状态。

## 落地清单（本批改动）

1. **物品** `Source/LastDawn/Systems/LDItemTypes.cpp`：表尾追加 `CheeseStew`（GlassJar 之后），不重排、不升存档版本。
2. **配方** `Source/LastDawn/Systems/LDCraftingComponent.cpp`：`DefaultRecipes()` 表尾追加 `CheeseStew`（SaltCuredFish 之后），绑 Campfire。
3. **增益** `Source/LastDawn/Systems/LDMealBuffComponent.h/.cpp`：新增 `CheeseStewDurationSeconds=300` 属性；`MealKindForItem` 映射 `CheeseStew → Satiating`。食用结算走既有 `ULDInventoryComponent::UseItemInSlot → NotifyItemConsumed`，零新增接线。附带小改：饱腹 Toast 来源名由「营地炖肉」改通称「炖肉」（该增益现两道来源菜，避免吃奶酪炖肉报营地炖肉）；增益条显示「饱腹」不变。
4. **腐败** `Source/LastDawn/Systems/LDFoodSpoilageComponent.cpp`：`DefaultTable` 加 `CheeseStew 1.8`（紧随 HeartyStew）。
5. **图标** `Tools/generate_item_icons.py`：新增 `draw_cheese_stew` + DRAWERS 条目，已实跑生成（`done: 88 icons`，PNG 清点 88 件）；功能清单三处同步 87→88：generate 的 DRAWERS、EditorScripts/import_item_icons.py 的 CATALOG、EditorScripts/run_all_setup.py 的 EXPECTED_ICONS（另 Packaging/preflight_project.py 步骤标签同步 88 件）。历史注释/其它 Docs 里的「87 件」字样未逐处改，待主线集成统一对齐（另一线也在加新物品图标，计数以集成时实际清点为准）。

## 未做 / 后续可选

- 奶酪烤饼等第二条奶酪配方未做（本批只落一条，先真机验数值再扩）。
- 任务/图鉴条目未接（首次炖奶酪炖肉成就等由主线按既有口径另批）。
- 游商收购价/搜刮掉落未登记（餐食现做现吃口径，与营地炖肉一致）。
- 真机验收待办：篝火旁配方可见可做、吃下 Toast「炖肉·饱腹 5 分钟」+增益条倒计时、与营地炖肉连吃只刷新不叠乘、背包图标显示、腐败档随时间变化。

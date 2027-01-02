# 最后曙光 LAST DAWN — 虚幻5 安卓安装包版（工程骨架）

用户 2026-12-31 选定：上虚幻5、做安卓安装包版。手机优先（mobile-first）架构，
不是 PC 版移植砍画质。公众 v58（抖音投稿冻结版）与网页开发版是独立轨道，
本工程不与其共享存档、不改动它们。

> ⚠️ 如实标注：本骨架在本机（无显卡、编不了 UE）生成，**代码未编译验证**。
> 结构与 API 按 UE 5.5 写，第一次在装有 UE5 的电脑上打开时需编译并修可能的报错。

## 当前状态（2027-01-01）

- 工程文件数：**1448 个文件（不含 __pycache__）、约 147 MB**（头文件 186 个、cpp 181 个）（2027-01-02 蒸馏器/迷彩套装/信号塔集成批统计，后续批次增减以实际清点为准；预检会核对该数字与实际清点偏差）。
- 2027-01-02 首次构建前深查修复批（未编译/未真机验）：修 Canvas 纯色块 DrawTile 误用、Slate MakeLines 点数组改 FVector2f、材质参数 getter 显式构造、两处 UFUNCTION 结构体完整类型、GetFont 改公开成员 Font、浮点 RandRange 改 FRandRange；动态分辨率 OperationMode 改 2 真开启+帧预算 15.5ms、sg.* 完整封顶表、均衡档关体积雾（只极致档开）、热降级 2 级降阴影/后处理并关 GI；对象池回收停 AI/移动/网格 Tick、AI 追击寻路节流、刷怪上限跟随当前档与热降级；Cook 闭包补齐字符串软引用目录（图标/音频/角色/感染者/材质/VFX/载具/武器/野生动物）；装配哨兵 JSON、CI 前置守卫/预检/镜像安卓探针/APK 内容校验。审计 186 头/181 源 0 ERROR/0 WARN，预检 PASS 69/WARN 13/FAIL 0（WARN 增量为新增 AlwaysCook 目录待装配生成）。
- 本批新增（未编译/未真机验）：蒸馏器全接通（建造 Still 木板6+废铁6+陶罐1耐久220+ghost 实形+非空拒拆；发酵酿2+木炭1蒸420秒出烈酒1、排队4批成品仓8满仓暂停不吞料、普通雨不停酸雨暂停、炉火吸引0.16取max；主角破损修理>取酒满包不吞>投料失败全退；物品 Spirits 烈酒登记+图标真生成计数109→110件、饮用烈酒暖身体力恢复x1.8/300秒并回暖体温；关卡预置 Still_Camp_01 (380,1450)+校验 FAIL+重建保留；存档升 v51 Stills 旧档<51整段跳过，见 Docs/Still.md）。此前：迷彩套装批（新增迷彩帽 CamoCap Head 防御5.5/耐久80、迷彩裤 CamoPants Legs 防御6.5/耐久88，与迷彩外套凑整套总防御20.5；配方工作台吃迷彩布 DyedCloth+纤维 帽1+1/7秒、裤2+1/10秒；隐蔽帽x0.93/外套x0.85/裤x0.92 连乘约0.727钳下限0.65 经装备变更事件重算无 Tick、脱下即时恢复，与蹲伏/光源连乘总钳制0.25~1.90不冲突；外观 Camo 前缀灰绿染色+帽檐/胸前贴片/双膝贴片专属件共23件、损坏音布面档，顺带修外套防御8.5曾误判废铁锈铁色/金属音；图标真生成2张计数物品/图标107→109件、配方75→77条、护甲14→16件，存档不升版仍v49，见 Docs/CamoSet.md）。此前：染坊集成批全接通（建造 DyeVat 木板6+石头6+纤维4耐久200+ghost+非空拒拆；主角破损修理>取货两样满包不吞>投料布料批优先/丝绸批原子扣失败全退；存档升 v49 DyeVats 旧档<49整段跳过；关卡预置 DyeVat_Camp_01 (900,260)+校验 FAIL+重建保留；迷彩外套隐蔽 x0.85 经装备变更事件接潜行修正口；桑叶/丝绸内衬皮甲3/染坊3 共7件计数同步物品 100→107 件、配方 71→75 条、游商库存 27→29 行、护甲 14 件，见 Docs/DyeVat.md、Docs/MulberryLeaf.md、Docs/SilkDownstream.md）。此前：烛台取料钮接线（面板 OnRetrieveFuelRequested 主角侧声明/绑定/回调三处，背包满不扣仓、AddItem 剩余退仓、Toast+反馈行双通道，见 Docs/CandleStand.md §5.8）；陶罐灌溉抽水核对已自洽（收集器浑水>储水罐净水留5>陶罐净水完好留1/破损抽干>净水器兜底，见 Docs/Irrigation.md）；蚕架 World/LDSilkwormRack 全接通（建造木板6+纤维6+木材4耐久160+ghost 12件实形+有蚕/有丝拒拆；4层纤维4/层900秒结茧产蚕丝2/层仓8、季节秋半速冬休眠、酸雨寒潮破损暂停；主角破损修理>取丝满包不吞>投饲料失败全退；物品 SilkThread/SilkCloth 登记+图标真生成 98→100 件三处清单对齐；工作台配方 SilkClothFromSilk 蚕丝4+布料1→丝绸1/20秒，默认配方 70→71 条；关卡预置 SilkwormRack_Camp_01 (900,-80) yaw180 空架+校验 FAIL+重建保留；存档升 v48 SilkwormRacks 按 RackId 对号旧档<48整段跳过，见 Docs/SilkwormRack.md）。此前：播种选种 UI（空地块多种种子弹面板点选、一种直种、无种 Toast、取消不扣种，见 Docs/WheatPlanting.md §8）；陶罐容器 World/LDClayPot 全接通（建造陶罐2+木板2耐久120+ghost 实形+非空拒拆；单批4份生肉/生鱼+盐360秒腌出肉干/鱼干省盐、储水8份、三态互斥、破损暂停腌制可抢救取货、满包不吞；关卡预置 ClayPot_Camp_01 陶器坊东侧空罐；存档升 v47 ClayPots 按 Id 对号旧档<47整段跳过，见 Docs/Pottery.md）；烛台加料面板（点燃未满/空仓交互开面板看蜡/油量逐份选加、满仓置灰不扣、没料 Toast、面板内点燃/熄灭，见 Docs/CandleStand.md §5.7）。此前：小麦种植线（作物定义表 FLDCropDef：通用种子 1200 秒/100% 返种逐值不变、小麦 WheatSeed 1500 秒产 Wheat×4/85% 返种不刷种；施肥/温室/灌溉/冻害走既有连乘通道；播种优先小麦种子、失败全退；游商常售买10卖4库存10+补给箱 35% 出 1~3；复用 v7 作物存档字段不升版，见 Docs/WheatPlanting.md）；烛台双燃料（蜂蜡/食用油共享仓 6 份、油 720 秒/份、烧完自动切换、空仓先加蜡无蜡加油、取回/拒拆对油同口径、烧油光强 380/半径 500cm/吸引 +0.12 仍远低于篝火；存档结构内加 OilPortions/CurrentFuelType 旧档默认按纯蜂蜡恢复，见 Docs/CandleStand.md）；陶器坊 World/LDPottery 全接通（建造石8木板4耐久280+ghost 实形+非空拒拆；黏土4+木炭1烧 480 秒出陶罐2、仓 12、雨半速酸雨破损暂停；黏土走 JunkPile 搜刮池 65% 出 2~4；下游陶罐炖肉 ClayPotStew 陶罐1生肉1草药1木1篝火 15 秒出营地炖肉；光源吸引加陶窑列 0.15 取 max；关卡预置 Pottery_Camp_01 (-850,750)+校验 FAIL+重建保留；存档升 v46 Potteries 按 Id 对号、旧档<46整段跳过，见 Docs/Pottery.md）。图标 95→98 件三处清单对齐。此前：石磨磨坊+榨油坊两系统全接通（建造表两行 Mill 石8木板4废铁2耐久220/OilPress 木板8废铁3石2耐久200+ghost 实形+非空拒拆分因文案；主角 Interact 射线两分支——磨坊破损修理>取面粉满包不吞>投小麦整批先扣差额退回、榨油坊破损修理>取食用油满包不吞>压榨中状态>投作物种子3失败全退；物品表尾加 Wheat/Flour/Bread/CookingOil/FriedFish 五件+腐败 Wheat0.1/Flour0.2/Bread0.8/FriedFish1.2（食用油不登记）+图标真生成 90→95 件三处清单对齐；游商小麦货行买8卖3库存12+补给箱采集小麦 55% 出 2~5；配方三条 Bread 面粉1净水1木1篝火10s/FriedFish 生鱼1食用油1木1篝火8s/MolotovOil 纤维2食用油2随身出2瓶；GameMode 1秒节拍只注入酸雨给磨坊（普通雨不注入）、榨油坊自查酸雨不注入；光源吸引加榨油坊油脂气味扫描列 0.06 与光源取 max 不叠加；关卡预置 Mill_Camp_01 (480,-1480) yaw90/OilPress_Camp_01 (-850,250) yaw-16+校验 FAIL+重建保留；存档升 v45 两数组 Mills/OilPresses 按 Id 对号、空件入档、旧档<45整段跳过不重置，见 Docs/Mill.md、Docs/OilPress.md）；稻草人三件音效计数同步（Catalog 27→30 槽，import_audio_assets CATALOG 31 件含非 Catalog 燃烧循环、run_all_setup EXPECTED_AUDIO 30 件、preflight EXPECTED_AUDIO_OGG 29 件）。此前：玻璃罐下游两条（罐装烤肉 CannedMeat 玻璃罐1+烤食1篝火20s/腌蛋罐头 PickledEgg 玻璃罐1+盐1+鸡蛋2工作台15s，两件腐败0.02/游戏小时密封档、吃完返还空玻璃罐x1满包暂存不吞，见 Docs/GlassJarUses.md）；奶酪炖肉 CheeseStew（奶酪1+生肉1+木1篝火15s、饱食85回血10、复用饱腹增益×0.5/300s、腐败1.8/游戏小时现做现吃，见 Docs/CheeseRecipes.md）；稻草人 HUD 角标（小地图十字假人形标记分色+三段耐久刻度、左上状态小字汇总生效/撕扯/撕烂待修、撕烂/修好 Toast 报位置，事件+低频无常驻 Tick、不挡战斗钮与物品栏，见 Docs/Scarecrow.md §8）。图标 87→90 件三处清单对齐，不升存档版（仍 v44）。此前：奶酪压制架/玻璃工坊/稻草人诱饵三系统全接通（建造表三行 CheesePress 木板6石4废铁2耐久160/Glassworks 石10废铁4耐久320/Scarecrow 木材6纤维8布料3耐久260+ghost 实形+奶酪架/工坊非空拒拆分因文案、稻草人无非空守卫通用拆除；主角 Interact 射线三分支+稻草人近距兜底——奶酪架破损修理>取奶酪满包不吞>投奶扣2羊奶失败退回、玻璃工坊破损修理>取罐满包不吞>开炉石头3+木炭1双料原子扣失败全退、稻草人完好切开关/破损扣 RepairCosts 纤维4+布料1修满镜像回建造记录；物品表尾加 Cheese 奶酪 Consumable堆叠20/0.3kg饱食65+腐败0.15/游戏小时与 GlassJar 玻璃罐 Resource堆叠20/0.4kg+图标真生成 87 件；GameMode 1秒节拍只注入酸雨给奶酪架（普通雨不注入）、玻璃工坊自查天气不注入；光源吸引加玻璃工坊炉火扫描列 0.18 取 max 不叠加；关卡预置 CheesePress_Camp_01/Glassworks_Camp_01/Scarecrow_Camp_01+校验 FAIL+重建保留；存档升 v44 三数组 CheesePresses/Glassworks/Scarecrows 按 Id 对号、空件入档、旧档<44整段跳过不重置，见 Docs/CheesePress.md、Docs/Glassworks.md、Docs/Scarecrow.md）。此前：捕鱼笼/制盐盘/储水罐三系统全接通（存档 v43 三数组 FishTraps/SaltPans/WaterTanks，见 Docs/FishTrap.md、Docs/SaltPan.md、Docs/WaterTank.md）。此前：净水器炭滤芯/风场倍率/织布机三线全接通（清上批两待办——净水器双滤芯：纤维 2 件/20 次/30 秒每份、木炭 2 件/40 次/20 秒每份，主角换芯优先木炭不足退纤维，滤芯筒色分种类、耗尽锈红优先，存档 FilterKind 字段默认 0=纤维旧档兼容不升版，见 Docs/CharcoalFilter.md；风场倍率 ULDWindFieldComponent 挂主角 5s 一拍注入全图风机：季节春1.10/夏0.90/秋1.00/冬1.20×高度0.95+Z/1000×0.10封顶1.30×寒潮进行中1.15，乘积钳0.5~1.6，不进存档读档现算，见 Docs/WindField.md；织布机建造表 Loom 行木板8+木材4+纤维4耐久180+ghost 实形+非空拒拆分因文案、主角 Interact 取布>投纤维满包不吞失败退回、4 织位 4 纤维织360秒出1布雨天不暂停破损暂停、物品表尾加 Cloth 布料 Resource堆叠20/0.2kg+图标真生成 84 件+绷带批量配方 BandageFromCloth 布1+草药1出绷带2、关卡预置 Loom_Camp_01 工作台东侧空机+校验 FAIL+重建保留、存档升 v42 Looms 按 Id 对号旧档<42整段跳过，见 Docs/Loom.md）。此前：风力发电机/土窑/熏肉架三系统全接通（建造表三行 WindTurbine 木板8废铁10纤维4耐久260/Kiln 石头12木材4耐久300/Smokehouse 石头6木板6废铁2耐久200+ghost 实形+拆除守卫查 CanDemolish 分因文案；主角 Interact 射线+近距兜底三分支——风机破损修理>开关机、土窑破损修理>取炭满包不吞入包剩余退回>开窑扣6木失败退回、熏肉架破损修理>取熏肉满包不吞>缺柴投柴按返回值扣木>挂肉先鱼后肉失败退回>备柴；物品表尾加 Charcoal 木炭 Resource堆叠50/0.3kg 与 SmokedMeat 熏肉 Consumable堆叠20/0.25kg饱食55+熏肉腐败 0.05/游戏小时+图标真生成 84 件；篝火优先扣木炭续 240 秒（木材 120 秒两倍、顶满不扣料）；光源吸引加土窑/熏肉架扫描列（多座取 max 不叠加、与篝火/烛光取 max 后加手电、1.75 封顶）；关卡预置 WindTurbine_Camp_01 西北角开局开启并网/Kiln_Camp_01 篝火西南空窑/Smokehouse_Camp_01 篝火西北空架无柴+校验 FAIL+重建保留；存档升 v41 三数组 WindTurbines/Kilns/Smokehouses 按 Id 对号、空件入档、旧档<41整段跳过不重置，见 Docs/WindTurbine.md、Docs/Kiln.md、Docs/Smokehouse.md；净水器炭滤芯未做、已在 Docs/Kiln.md 标待办）。此前：烛台/鞣皮架/皮革全接通+堆肥优先扣已接线（建造表两行 CandleStand 木板4纤维2耐久120/TanningRack 木板8纤维6耐久160+ghost 实形+有蜡/非空拒拆分因文案；主角 Interact 射线+近距兜底两分支——烛台破损修理>熄灭>点燃>无蜡加蜡按 AddFuel 返回值扣包、鞣皮架破损修理>取皮革满包不吞入包剩余退回>投兽皮差额退回；物品表尾加 Leather 皮革 Resource堆叠50/0.35kg+图标真生成 78 件，6 条配方 Hide 改 Leather（废铁胸甲2/护腿1、防辐射服3、弹鼓1、加固鞍袋3、犬废铁背心2，其余前期 Hide 配方保留）；光源吸引加烛光扫描列（多台取 max 不叠加、与篝火取 max 后加手电、1.75 封顶+黄昏黎明系数、ELDLightExposureSource 加 Candle/FlashlightAndCandle+Toast）；堆肥投料同种类先扣最快腐败 ConsumeOldestFirst 已接线；存档升 v40 两数组 CandleStands/TanningRacks 按 Id 对号、空台/空架入档、旧档<40整段跳过不重置，见 Docs/CandleStand.md、Docs/TanningRack.md、Docs/CompostBin.md）。此前：堆肥箱/灌溉塔/蜂箱三系统全接通（物品表尾加 Fertilizer 有机肥/Honey 蜂蜜饱食45回血5/Beeswax 蜂蜡+图标真生成 78 件+蜂蜜腐败 0.05/游戏小时；建造表三行 CompostBin 木板6纤维4耐久140/Irrigation 木板8废铁8纤维4耐久220/Beehive 木板6纤维4耐久140+ghost 实形+非空/有水/有蜂群拒拆分因文案；主角 Interact 射线+近距兜底三分支——堆肥投料优先序生鱼>生肉>蛋>熟食>熟鱼>食料>兽骨>纤维装不下跳选、取肥/收获满包不吞、灌溉开关/破损转修理、蜂箱收获容量回调+安家/被蛰 Toast；作物施肥 ApplyFertilizer 仅 Seed/Sprout 不可叠×1.5/1200s 缺水成熟不耗肥效+主角兜底施肥；关卡预置蜂箱一座 Beehive_Camp_01 已安家（开局秋季野蜂不安家）+校验 FAIL+重建保留；存档升 v39 三数组 CompostBins/Irrigations/Beehives 按 Id 对号、旧档<39整段跳过不重置、作物施肥两字段旧档默认 1/0；电力功率表补灌溉塔 20W/优先级50，见 Docs/CompostBin.md、Docs/Irrigation.md、Docs/Beehive.md）。此前：地窖保鲜储藏全接通（建造表木板10+废铁4+纤维6耐久300、24格四季保鲜×0.15~0.35破损失效、非空拒拆、修理恢复保鲜、Interact射线+近距兜底、储物面板地窖模式头行倍率+最快腐败估算、存档升v35空窖入档旧档<35整段跳过，见Docs/RootCellar.md）；弹药涂层全接通（毒/燃烧/麻痹三件物品+工作台配方+图标真生成71件、背包/快捷栏使用涂覆分因拒绝、近战/枪械/弓箭命中一次攻击只触发一次、HUD涂层小字只显次数、不进存档，见Docs/AmmoCoating.md）；天气预报电台全接通（主角挂组件、天数行下头条小字、黎明/黄昏Toast、全文只黎明入电台日志、酸雨pending与求救HasDistressOnDay真口补齐、不进存档，见Docs/WeatherForecast.md）。此前：四季系统全接通（每季7游戏日开局秋季、雾色底色与太阳光色温默认档可见、体温中性点平移冬季平衡38、野生动物/感染者补员倍率、换季Toast+电台日志+HUD天数行季节小字、冬季寒潮概率×2夏季×0.25、不进存档由天数推导，见 Docs/SeasonSystem.md）；救回居民进存档升 v32（读档重建居民人口不回落、防重复生成/串档/复活、旧档<32整段跳过不重置，见 Docs/CampResidents.md）；寒潮专属风声（程序化自制10s无缝循环真落盘、Catalog 第27槽同风声道顶替普通风声不双叠，见 Docs/ColdSnap.md）。此前：建筑构件升级阶梯（地基/墙/地板/屋顶逐级木质→石质→加固、耐久上限×1/×2.2/×4、石质耗 Stone/加固耗 Scrap 等真实物品原子扣料、保留耐久比例不白嫖、石质灰混凝土/加固深灰蓝金属程序化色调默认档可见+半血下锈红受损色、建造面板放置条第二行「升级」钮与修理/拆除同目标行、修理/拆除返还含累计升级投入、存档升 v30 档位随建造记录落盘旧档<30档位归木质建筑不重置，见 Docs/BuildingUpgrade.md）。此前：酸雨视觉+音效（雾染黄绿灰与血月同口径协调无双写、雨丝染色强制显示、流畅×0.6/均衡×1/极致×1.15+热降级静默缩放、程序化自制酸雨循环音真落盘 Catalog 26 槽、顶替普通雨层不双叠）；搜刮刷新点地图标记（补给箱形三档分色、可搜亮显冷却暗显、走近60m发现后才上图、发现状态搭存档v29结构v2不升全局版）；鞍袋逐格面板（背包犬装备条「打开鞍袋」入口、左右两栏逐格存取满包不吞、损坏仅取出、可用性分因Toast、HUD互斥；顺带修背包犬装备静态调用编译隐患）。此前：酸雨全接通（主角挂组件、HUD 小字+Toast、天气系统白天转雨 20% 掷酸雨/每日至多一场/提前 45s 预告/入夜前结束避血月夜、雨水收集器取水查 IsRainWaterSafe 明示须净水或烧开去酸）；搜刮刷新点全接通（Interact 射线+近距兜底、黎明 AdvanceAllToDay、关卡预置 6 点三档四型+校验 FAIL+重建保留）；伙伴犬装备全接通（6 件物品+配方+图标真生成 68 件、犬构造自带组件、项圈警戒半径倍率+提前示警、背心减伤接受击组件/感染者普攻直扣/空手直扣三路、背包犬装备条卸下+详情给犬装备/存入鞍袋+鞍袋取出）；存档合并升 v29（搜刮刷新点数组+犬装备三槽/鞍袋储物同版、旧档<29整段跳过）。此前：噪音诱饵「锈铃罐」全接通（物品/配方废铁2+纤维1出2/战斗投掷冷却2s上限2罐生成成功才扣物/HUD常驻钮不进收纳盒/V键/骑乘禁投/图标68件）；游商声望全接通（四档买价最高88折收购+10%、稀有/专属货按档解锁灰显、成交涨点日上限40、每日委托+15、7天衰减、面板声望行实付实收价）；瞭望塔全接通（建造表Plank14/Wood10/Fiber4/Scrap2耐久400、包装件生成真塔耐久镜像、ghost实形、HUD警报Toast、小地图/大地图塔形+威胁点、拆除统一路径、Interact切换警戒）；存档升 v28（游商声望+瞭望塔数组同版、旧档<28整段跳过）。此前：死亡遗物包（背包全部格子+溢出暂存掉死亡点、只保留最新 1 个旧包合并、2400 秒寿命、指南针/小地图标记、Toast、存档 v26）；捕兽陷阱可自建（Wood6+Fiber8+Scrap2、放饵 Fiber2/Food1、捕获/束缚、收获入包满包暂存、触发 Toast、存档 v26）；照明弹熄灭+涉水水花/划水音接通（Catalog 22 槽）。此前：畜牧围栏可自建（建造表「畜牧围栏」木板8+木材6+纤维4、非空拒拆、读档按落点派生 Id 恢复畜群）；野生鸡/山羊诱饵抓捕（纤维鸡2/羊4、成功率75%/55%、携带入栏，Interact 接通，携带状态进存档升 v25、旧档 <v25 跳过不重置）；建筑拆除交互层（长按0.8s/两段确认、返还半价至少1、满包暂存不吞、坍塌预演，组件已挂主角，面板长按入口待接）；照明弹燃烧循环音（自制5秒无缝OGG、开伞起播熄灭淡出、最近2枚出声、距离衰减）。
- **未编译、无 APK/AAB**：本机无显卡编不了 UE5，代码从未在 UE 环境编译验证；
  工程进度 ≠ 能装的安装包。拿到构建机后照 `Docs/BuildHandoff.md` 逐步做。
- 近期批次已落代码（均未编译/未真机验）：护甲三槽+外观、种植菜园、野生动物
  （Kenney Cube Pets CC0 网格+程序化走动动画）、钓鱼+Toast 反馈、雨水收集器、
  背包/制作建造面板、结局字幕过场、营地储物箱（24 格与背包互转、
  开箱面板、非空拒绝拆除）+ 成就系统（16 个含收服伙伴犬「长夜有伴」、繁荣度 4 级「繁荣庄园」、首次搜空空投「天降补给」，解锁走既有 Toast、读档静默补解锁；「天降补给」主角侧 `OnLootEmptied` 绑定待主线集成，绑定前不会解锁）、
  游商交易（白天摆摊卖货收材料换旧世币、夜里离开、交易面板
  HUD 已接通）、伙伴犬（营地受伤犬喂食收服、跟随/待命/战斗
  助攻、倒地不真死；Kenney Cube Pets CC0 狗模型 animal-dog.fbx
  已落盘接线、含 idle/walk/run 等动画名，导入后资产名待核对、
  未导入时回退占位盒）；存档升 v14 兼容旧档（储物箱+成就+
  伙伴犬+游商当日库存落盘，旧档不重置已收服犬、同日读档不刷货）。
  集成批（天气材质/摩托/辐射区三线接通）：天气粒子母材质
  `M_Weather_Particle` 已成 LDWeatherVisuals 默认父材质并串入
  装配第 12 步（总 17 步）；摩托车营地预置 1 台
  （Motorcycle_Camp_01）、主角 Interact 上下车、HUD 油门/刹车/
  下车驾驶钮常驻显隐；辐射区工厂示例 1 个（强度 2）、
  ELDDamageSource 新增 Radiation、GameMode 绑掉血、HUD 辐射条
  +进区 Toast、重生清零；存档升 v16（辐射值+摩托数组同一次
  升版，旧档整段跳过不覆盖活状态）。电力+武器改装+营地
  繁荣度集成批：发电机 100W/电网围栏 30W（建造构件表+主角
  Interact 加油分发+噪音引怪+营地预置 Gen_Camp_01 油 40 与
  南门围栏 2 段）、武器配件四槽 10 件（物品/配方/游商限量 1/
  图标补齐至 50 件（现 84 件，见下本批）/武器缓存修正注入）、繁荣度 1~5 级（升级
  Toast+奖励自动发放、营地回血/体力/游商折扣/作物概率增益
  已注入，夜袭倍率预留）；存档升 v17（Generators/
  ElectricFences/WeaponModData/ProsperityData，旧档 <v17 整段
  跳过）。后续批已落：背包内嵌改装 UI（标题行「改装」入口）、
  配件外观挂件、营地繁荣度面板（收纳盒「营地」条目、HUD 十面板
  互斥）、发电机运转音效（音频 Catalog 13 槽）、睡眠/床铺休息
  （World/LDBedroll 仅夜晚可睡、夜袭/附近感染者拦截、跳黎明走
  自然黎明结算、成就「长夜好眠」；存档升 v19 SleepData，
  见 Docs/SleepSystem.md）。本批：技能熟练度五项增益真注入
  （采集额外产量/战斗伤害/建造造价与耐久/钓鱼大鱼率/烹饪增益
  时长，1 级恒等）、自动弩塔射击曳光（4 格组件池、按画质档与
  热降级静默减弱）、搜刮点系统（废车/垃圾堆/补给箱/医疗柜
  四型、关卡预置 8 点、满包不吞物、冷却与黎明再生、汽油桶
  搜刮来源接通；技能熟练度/自动弩塔存档 v18、搜刮点存档升
  v20，旧档整段跳过）。本批集成：探照灯（15W/优先级 10
  照明最低档、建造构件表 Searchlight 行废铁 4+木板 2 耐久
  120、建造组件 BindSearchlight、主角 Interact 射线+近距
  兜底、关卡预置 Light_Camp_01 南门内侧朝门外、存档升 v21
  Searchlights 按 Id 对号旧档 <v21 跳过；预置总负载 115W
  超发电机 100W、探照灯默认超载断电先保防御）+ 睡眠黑屏
  （床铺判定/结算拆分、全黑再 SkipToDawn 结算、TouchHUD
  懒创建 ZOrder 40、暂停/死亡收幕、无演出直接结算兜底）。本批：自建电网围栏/自动弩塔
  修理委托与找发电机接线补绑（此前只有预置件绑、自建件修理
  不生效）、自建发电机噪音引怪补绑、删 BeginPlay 一段永不
  命中的死代码（含未声明变量、真编译会报错）；电击伤害类型
  `ELDDamageType::Electric` 尾部追加并接围栏（数值不变、死因
  文案修正）；顶部指南针条 `UI/LDCompassWidget`（方位滚动+
  篝火方向/距离+未清剿据点小点、10Hz 无常驻 Tick、顶中四处
  公式整体下移 48、暂停/死亡挂起）。本批集成（投掷物/涉水/
  背包整理三线）：投掷物燃烧瓶/土制手雷（`Combat/LDThrowable`
  抛物线飞行+火焰区持续烧伤/爆炸范围伤害与噪音引怪、自伤
  减半、对象池复用、物品表+配方登记；HUD 次级钮列手电上方
  两格常驻投掷钮「燃烧瓶×N」「手雷×N」带计数、无物/冷却
  置灰不隐藏、失败错误音+Toast，不进收纳盒不压底中物品栏；
  图标补 2 件至 52 件（现 84 件，见下本批）、物品表默认表图标全覆盖，
  见 Docs/Throwable.md）；涉水（`World/LDWaterVolume` 河滩
  浅/深两片水域、移速/体力/体温按水深结算、出水湿身 60s
  篝火旁加速干、感染者同被河水拖慢、无 Tick 不进存档，
  见 Docs/WaterSystem.md）；背包一键整理+分类筛选
  （`SortInventory` 合并堆叠按分类排序、快捷栏绑定跟随
  重映射、背包面板「整理」钮+六类筛选行、筛选只切显示
  不动数据）。三线均不升存档版本（当时仍 v23，现 v25）、未编译/未真机验。
  本批集成（水面材质/燃烧循环音/攀爬三线）：专用水面材质脚本
  `create_water_material.py` 生成 `M_LD_WaterSurface`
  （Translucent/Unlit/双面+Fresnel 微光，参数与
  `LDWaterVolume` 代码同名、回退链保留）串入装配第 13 步
  （总 17 步、其后顺延）；燃烧瓶火焰区持续燃烧循环音
  `SC_MolotovBurnLoop`（程序化自制 22.05kHz 单声道 4s 无缝
  循环、Catalog 当时 17 槽（现 22 槽，见下本批）、最近 2 处/20~24m 迟滞/后台静音）；
  攀爬系统 `World/LDClimbable`（梯子/可攀爬墙面、走近交互或
  常驻次级列攀爬钮上梯、摇杆升降、顶部翻越、受击/跳跃脱离、
  感染者不攀爬、关卡预置 3 处瞭望塔/废墟/高架+校验 FAIL、
  无常驻 Tick、见 Docs/ClimbSystem.md）。三线均不升存档
  （当时仍 v23）、未编译/未真机验。
  本批集成（攀爬体力 Toast/畜牧围栏/照明弹三线）：攀爬体力
  耗尽委托由 TouchHUD 流式补绑订阅转 Toast「体力耗尽，脱离
  攀爬」；畜牧围栏接通（Egg 鸡蛋/SheepMilk 羊奶登记、主角
  Interact 射线+近距兜底喂食扣 Fiber/收获入包满包不吞、关卡
  预置 Pen_Camp_01 鸡 3 只/Pen_Camp_02 羊 2 只于菜园东侧南
  墙边+校验 FAIL、存档升 v24 LivestockPens 按 PenId 对号
  旧档 <v24 跳过不重置；动物来源与自建围栏仍未做）；照明弹
  接通（Flare 物品+工作台配方废铁/纤维/霰弹各 1 出 2 枚、
  战斗组件 TryLaunchFlare 冷却 1.5s/在场上限 2 枚/仰角抬至
  55°/初速 2600/生成成功才扣物共用对象池、HUD 次级钮列
  手雷上方常驻「照明弹×N」蹲伏攀爬各上移一格不进收纳盒、
  键鼠 T 键（F 手电/Q 使用物品已占）、发射/开伞程序化自制
  音效两声接委托 Catalog 现 22 槽、燃烧循环/熄灭音已接）。
  物品与图标 52→55 件（Egg/SheepMilk/Flare 图标实跑生成，
  三处清单与装配/预检/文档计数同步）。未编译/未真机验。
  静态审计与预检
  最近一次记录见工程日志（审计 0 ERROR/0 WARN、预检无 FAIL），不等于编译通过。
- 装配 17 步顺序（`Tools/EditorScripts/run_all_setup.py`，前置 C++ 编译成功）：
  ①导入 CC0 素材 → ②导入音频 → ③导入物品图标 110 件 →
  ④网格 LOD/HLOD/碰撞装配 → ⑤动画蓝图 ABP → ⑥角色蓝图 →
  ⑦NPC 蓝图 → ⑧建造构件蓝图 → ⑨掉落物蓝图 → ⑩末世化母材质 →
  ⑪ghost 半透明材质 → ⑫天气粒子母材质 → ⑬专用水面材质 →
  ⑭主关卡 L_Main → ⑮营地 LD_Camp01 生成+剧情补摆 →
  ⑯快速旅行路牌摆放（L_Main 八牌）→ ⑰校验。
- 构建机照做清单：环境自检 `Tools/Packaging/Check-Environment.ps1` 全绿 →
  编译 C++ → 17 步装配（导入→蓝图→关卡→校验）→ PIE 冒烟 → 校验无失败 →
  `Tools/Packaging/Build-DevAPK.bat` 打 Development APK →
  `adb install -r` 装 REDMI 真机实测帧率/发烫（默认均衡档为准）。
  验收标准与回传清单见 `Docs/BuildHandoff.md`，打包细节见 `Docs/Packaging.md`。

## 目标机与画质三档
目标机 REDMI K90 Max（天玑9500，屏幕 2772×1280）。

| 档位 | 渲染分辨率 | 贴图 | 阴影 | 光照/特效 | 目标 |
|---|---|---|---|---|---|
| 流畅 | 约 1600×720 | 近景 1K~2K | 1024 | 烘焙光 | 60 帧优先 |
| **均衡（默认）** | **动态 1920×864~2218×1024** | **近景 2K** | **2048** | **烘焙 GI+动态太阳、体积雾关（极致档开）** | **60 帧不烫** |
| 极致（手动） | 原生 2772×1280 | 主角/武器 4K | 4096 | Lumen 实验性（Vulkan） | 接受掉帧发烫 |

- Nanite 全档关闭（项目设置与资产侧均关）；Lumen 只在极致档实验开关。
- 锁帧/降级提示默认关；热降级静默（分辨率→阴影→粒子→视距）。
- 汇报/验收时分清默认档与极致档实际数值，不拿极致规格冒充默认体验。
- 架构细节见 `Docs/MobileArchitecture.md`（渲染/世界流式/对象池/CPU 预算/
  触屏 UI/热降级/包体分包/内存预算/设备分档）。

## 工程里有什么
- `LastDawn.uproject` — UE 5.5+，安卓+Windows 目标
- `Config/` — 横屏全屏、Vulkan 优先、arm64、画质三档 Device Profiles、输入映射
- `Source/LastDawn/` — C++：
  - `LDGameMode` 出生/重生/存档入口
  - `LDPlayerCharacter` 主角（移动/跳跃/疾跑/手电/背包/采集/攻击，触屏接口同套）
  - `LDSurvivalComponent` 生命/饱食/水分/体力
  - `LDInfectedCharacter` + `LDInfectedAIController` 感染者巡逻/追击/攻击、夜袭感知
  - `LDDayNightCycle` 昼夜循环（烘焙 GI + 动态太阳）：入夜自动夜袭、
    黎明（6:00 夜->昼边沿）自动开「曙光一日」`StartDawnDay(DayCount)`
    并推进剧情计数器 `dawn_day`（只升不降、随存档落盘）；读档/调试
    改写时刻按落点只同步一次，落白天不误重启已开启/已结算当日、
    落夜里等真正黎明再开新一天，跳多天只推落点一天不连推
  - `LDGatherable` 采集节点（采空节点黎明全图再生、未采空不刷满，读档跳时
    不触发）、`LDBuildPiece` 网格建造、`LDSaveGame` 存档；夜袭存活结算
    `NotifyNightRaidSurvived` 由昼夜系统自然入夜武装、黎明结算（当夜死亡/
    读档落夜不计，防重复）
  - `LDHUD` 触屏 HUD（战斗按钮常驻、物品栏中间正下方、收纳盒只放非战斗；
    无 WBP 时默认用 C++ 触屏 HUD 类创建，首启即有摇杆/战斗按钮/物品栏，
    Canvas 占位仅创建失败兜底）；收纳盒「设置」打开 `UI/LDSettingsWidget`
    三档画质面板（点选调 `ApplyTierAndPersist` 持久化，面板如实标注
    默认均衡档与极致档数值）；收纳盒「任务/地图/聊天」已接真面板
    （`UI/LDQuestLogWidget` 任务分组+曙光一日、`UI/LDWorldMapWidget`
    放大版小地图+八区清剿状态、`UI/LDRadioLogWidget` 营地电台日志
    ——单机无联机聊天后端，如实标注不假装能发消息），与设置/制作/
    背包/成就/营地/图鉴/技能共十面板互斥、懒创建 1400×880 居中，未编译/未真机验证
  - `UI/LDGameFlowWidget` 游戏流程三态：启动主菜单（继续/新游戏二次
    确认防误删、当前画质档如实标注）、收纳盒「暂停」（继续/存档/回主
    菜单前自动存档）、死亡界面（营地重生/读档，显示即暂停冻结延迟
    重生计时）；纯 C++ UMG、无 Tick，输入模式 UIOnly/GameAndUI 切换。
    未编译、未 PIE/真机验证
  - `UI/LDQuestTrackerWidget` 任务追踪（右上小地图下方、HitTestInvisible
    不挡触摸、事件驱动无常驻 Tick）：主线>委托>每日，显示当前目标与
    进度 x/y，完成提示 3 秒后切下一个；无进行中任务时「曙光一日」作每日层兜底显示（当前阶段目标+进度、结算评分 3 秒提示；阶段内进度增量经 `OnDawnDayProgressChanged` 逐次实时刷新 x/y）。
    未编译、未真机验证
  - `UI/LDTutorialHintWidget` 新手引导：上方中部小条 6 步（移动→视角→
    采集→物品栏→攻击→回篝火），事件+引导期 2Hz 检查推进、不吃触摸
    （仅「跳过」小钮可点）、完成/跳过持久化到 GameUserSettings，
    新游戏重跑、读档不重弹；键鼠/手柄攻击经 `OnAttackPerformed` 广播推进（持械与空手均可）。未编译、真机未验
  - 网格 LOD/HLOD/碰撞装配 `Tools/EditorScripts/setup_mesh_lods.py`
    （装配第 4 步）：导入 StaticMesh 按小/中/大/建筑分档 2~4 级 LOD、
    Nanite 资产侧关、简单碰撞、贴图组/2K 上限系统化，managed 标记
    幂等不覆盖手调；裁剪/HLOD 建议值写 metadata 待关卡侧落地。
    未在编辑器实跑，API 名待首次运行核对
  - 末世后期/尘霾：`create_main_level.py` 幂等摆 Unbound
    PostProcessVolume（饱和 0.70、灰黄罩色、暗角 0.25、Bloom 0.30、
    颗粒关）+ ExponentialHeightFog 尘霾（密度 0.0040、灰黄雾色、
    体积雾仅极致档开、均衡/流畅档关），默认均衡档可见；带 managed tag 的
    重跑校正、无 tag 的手调/营地现值保留不覆盖。校验脚本缺失判
    FAIL、数值漂移判 WARN。未在编辑器实跑，属性名待首次运行核对
  - 安卓图标/启动图：`Content/UI/Branding/` 原创程序化生成 1024 主
    图标+自适应前景/背景+2772×1280 横屏启动图（「最后曙光 LAST
    DAWN」），`Tools/Packaging/Install-AndroidBranding.py` 幂等装到
    `Build/Android/res/` 各密度（--dry-run 可预检）；UE5.5 manifest
    图标指向/启动图文件名待构建机首次打包核对，真机桌面效果未验
  - 建造正式模型装配：`create_building_blueprints.py` 为 7 件构件建
    `BP_Build_*`（Kenney SurvivalKit/GraveyardKit CC0 网格，映射与
    PieceClass 手动接线见 `Docs/BuildingBlueprints.md`，接线前仍走
    占位盒兜底）；ghost 预览半透明父材质由 `create_ghost_material.py`
    生成、C++ 软引用加载（低饱和苔绿/锈红、Opacity 0.45），缺失回退实色
  - `Systems/LDStoryComponent` 终局：`UI/LDEndingChoiceWidget` 三选一写
    `mother_choice`，`ResolveFinaleEnding` 按 Story.md §3.3 顺序权威判定
    三结局（含降级/B 变体）；`camp_defense_level` 由建造组件放置/拆除/
    倒塌自动同步，`zones_cleared`/`camp_population` 写入接口已备
    （调用方见下 LDFinaleTrigger/LDZoneStronghold/LDCampPopulationComponent，关卡摆放与 NPC 本体未建）
  - 营地出生/死亡重生点统一 (-1250,0,130)（南门内侧面朝篝火）：
    `LDGameMode.CampRespawnLocation` 默认值与两关卡生成脚本 PlayerStart
    同坐标，设 ZeroVector 则跟随带 `LD_PlayerStart` tag 的 PlayerStart
  - `LDQualitySettings` 三档画质/静默热降级（运行时唯一入口，切档保留热步数、
    恢复精确回基线）、`LDThermalMonitor` 安卓热状态 JNI（getCurrentThermalStatus
    API29+ / getThermalHeadroom API30+，变热立即降、变凉 6 秒防抖恢复）；
    GameMode 开机应用默认均衡档并自动生成热监控
  - `LDObjectPool` 感染者/子弹/掉落物对象池
  - `World/LDSpawnDirector` 刷怪调度：不开 Tick、0.5s 定时器，感染者只在玩家
    35~55m 环带刷出、>90m 回收进池，营地 25m 安全区不刷怪；同屏上限按画质档
    （流畅 8/12、均衡默认 12/20、极致 16/28，白天/夜晚），夜袭可临时抬上限
  - `World/LDFinaleTrigger` CH6 终局触发：玩家进区弹终局抉择面板、监听
    选择后调 `ResolveFinaleEnding(bCampfireFell)` 并广播结局 Id 供蓝图演出；
    已达成结局/面板打开中不重弹，无 Tick。篝火陷落经 `World/LDCampfire`
    的 `SetCampfireFell` 喂入；`RequiredChapter` 默认 0 不设门槛（章节
    触发器已由关卡脚本摆放，但未在编辑器验证能真实推到 CH6 前保持 0
    防软锁，关卡摆放为门槛）
  - `World/LDZoneStronghold` 区域清剿据点：七区各放一个填 ZoneId，绑感染者
    死亡事件（无 Tick），全清调 `MarkZoneCleared` 写 `zones_cleared`；
    已清剿读档后抑制刷怪。SpawnDirector 运行时刷怪只注册进未封口的
    波次据点（关 bAutoSeal + Expected>0，达额封口截断补员），已封口的
    预置怪据点不注册环境怪防无限补员软锁；回收进池前 `UnregisterInfected`
    解注册（活怪解注册重开据点待补员，回收不算清剿、不误判清完）
  - `World/LDChapterTrigger`×5 / `World/LDAntibodyTrigger` 章节推进与 CH4
    冷库抗体抉择触发：`create_main_level.py` 幂等摆放（TargetChapter
    2~6 按 Story §3.1 章末点位、抗体点在静默医院冷库侧，RequiredChapter
    保持 0 防软锁），真类探不到先摆占位标记、编译后重跑自动替换；
    `ld_validate_camp01.py` 校验五章齐全唯一 + 抗体触发器×1，
    `ld_generate_camp01.py` 重建时保留剧情摆放不误删
  - `World/LDReachTrigger`×8 八区到达触发：任务 Reach 目标的调用方
    （此前 `ULDQuestComponent::NotifyReached` 无调用方、全部 Reach
    目标推进不了），玩家进区以 `LocationTag`（ZONE_CAMP/RUIN/FOREST/
    RIVER/FACTORY/HOSPITAL/STATION/CORE）上报；无 Tick、只认主角、
    同一次停留只报一次、离区重置（同区被多任务复用，不能只报一次
    锁死），区内接任务靠监听任务更新复查。`create_main_level.py`
    幂等摆放 8 个（坐标对齐营地篝火/七区据点中心、盒半长与据点
    Bounds 同为 1500/1500/500，真类探不到先摆占位标记、编译后重跑
    自动替换），`ld_validate_camp01.py` 校验八区齐全唯一 +
    `bRepeatable=false`。未编译、未在编辑器/PIE 实跑验证
  - `Systems/LDCampPopulationComponent` 营地人口登记：NPC 挂
    `ULDCampNpcComponent` 填核心五人 Id 自动注册/死亡重算，封口后才写
    `camp_population`（防未生成完写半数），死亡标记随存档落盘不复活
  - CH4 抗体抉择：`ELDAntibodyChoice` 编码计数器 `antibody_choice`
    （0 未选/1 带走样本/2 销毁原株），`UI/LDAntibodyChoiceWidget` 面板；
    `antibody_sample` 只升不降（先销毁后血样补齐仍可置 1，已补齐不被抹掉）
  - `World/LDWeatherSystem` 天气状态机：晴/雨/雾/沙尘暴，30s 定时器推进，
    产出生存/水分衰减、感染者感知、能见度倍率；雾效粒子由蓝图监听事件实现
  - `Audio/LDAudioManager` 音频子系统（GameInstanceSubsystem）：昼夜风声/
    雨/沙尘环境层、篝火近距循环（最近2堆）、战斗/采集/受伤/UI 一次性音效，
    全软引用异步加载、无资产静默；手机预算并发12/同类节流/距离裁剪/
    切后台静音，音量三组持久化。资产按 `Source/LastDawn/Audio/README.md`
    约定路径导入即生效；接线已完成：GameMode 预加载+StartAmbient 后
    1s 轮询昼夜/天气、篝火点燃/熄灭注册近距循环、设置面板三条音量
    滑杆、武器开火/换弹/空仓改走 PlayOneShotAtLocation、战斗命中
    （受击组件结算处+空手兜底）/采集（入包时）/玩家受伤（生存组件
    真实扣血、饥饿与 DoT 跳伤静默）/UI 点击与确认（触屏按钮基类/
    收纳盒/物品栏格子/设置档位/终局与抗体抉择）快捷入口已接；
    仍待：音频资产本身（导入即生效）与 UI 错误音（待制作/建造 UI
    有失败提示落点）
  - 存档 v32（兼容旧档，版本口径见 `Systems/LDSaveGameEx.h`；v28 游商声望+瞭望塔、v29 搜刮刷新点剩余/冷却+伙伴犬装备三槽/鞍袋储物、v30 建筑构件升级档位、v31 鞍袋食物新鲜度平行数组、v32 救回居民数组，旧档 <v28/<v29 分别整段跳过、<v30 档位归木质、<v31 鞍袋新鲜度整段剥离物品照常恢复、<v32 居民整段跳过不重置）：
    背包格子为唯一数据源（旧资源接口转发格子，采集资源不再
    读档丢失）、战斗槽/耐久/弹匣、昼夜时刻、篝火燃料与陷落、天气、
    体力/手电/体温、溢出暂存、护甲三槽、种植地块、背包单件耐久、
    雨水收集器、感染值、防御陷阱、储物箱全部格子（含单件耐久）、
    成就已解锁+累计进度、伙伴犬收服/血量/饥饿/模式/倒地/位置、
    游商当日库存剩余量、净水器队列/内仓/滤芯、辐射值、摩托车
    位置/Yaw/燃料/耐久、发电机燃料/运转、电网围栏耐久、武器
    改装四槽方案、繁荣度历史最高+已领奖励、技能熟练度五项
    累计经验、自动弩塔耐久/弹仓、睡眠记录、搜刮点剩余物资/
    冷却、探照灯耐久、图鉴已解锁条目、血月预警/存活锚点、
    快速旅行路牌解锁集合、每日委托刷新锚点、畜牧围栏物种/
    数量/饱腹/产出进度/已存产出、主角携带动物物种、死亡遗物包（单字段、剩余秒数离线不扣）、捕兽陷阱状态/耐久/诱饵/待收获产出、伤势出血/骨折/恢复进度、背包与储物箱食物新鲜度全部落盘（旧档 <v13
    跳过犬恢复、不重置已收服犬；<v14 跳过游商库存、由黎明刷新
    逻辑正常生成；<v15 跳过净水器；<v16 跳过辐射+摩托、不清活
    辐射不重置车；<v17 跳过电力+改装+繁荣度；<v18 跳过技能+
    弩塔；<v19 跳过睡眠记录；<v20 跳过搜刮点；<v21 跳过
    探照灯；<v22 跳过图鉴+血月+路牌；<v23 跳过每日委托
    刷新锚点；<v24 跳过畜牧围栏；<v25 跳过携带动物；<v26 跳过遗物包+捕兽陷阱；<v27 跳过伤势+食物新鲜度，均不重置活状态；
    空投事件不进存档）；恢复顺序
    确定化（生存→背包→剧情→
    制作→建造→任务→战斗/世界→广播）；切后台同步落盘防被杀丢档
  - 默认地图已配 `GameDefaultMap=/Game/Maps/L_Main`（Config/DefaultEngine.ini），
    防 Cook 不含关卡打空包；Python 编辑器插件已预置启用
- `Tools/EditorScripts/create_main_level.py` — 在 UE 编辑器里一键生成
  `/Game/Maps/L_Main` 骨架（地面/太阳/天空光/雾/PlayerStart/NavMesh/昼夜/
  刷怪/天气/对象池/采集节点占位，GameMode 设 LDGameMode），省去手工摆关卡；
  已存在关卡只补齐缺失的剧情/据点摆放（终局/七区据点/篝火/NPC 占位/
  章节触发器×5/抗体触发器/八区到达触发器×8）不重建骨架。未在编辑器
  实跑验证，首次运行
  看 Output Log
- `Content/` — 已落盘 CC0 素材（人物/感染者/NPC/建筑/载具/动物网格、音频 Catalog 30 槽、物品图标 110 件、品牌图），授权见 `Docs/AssetManifest.md`；.uasset/.umap 装配产物未生成（见下）
- `Docs/MobileArchitecture.md` — 手机优先架构文档

## 在装有 UE5 的电脑上打开与打包 APK/AAB
1. 装 Epic Games Launcher，安装 **Unreal Engine 5.5**（或更新 5.x），
   安装时勾选 Android 平台支持；装 Visual Studio 2022（C++ 游戏开发负载）或 Rider。
2. 双击 `LastDawn.uproject`，提示缺模块时选“是”编译；或右键
   Generate Visual Studio project files 后用 VS 编译 Development Editor。
3. 安卓工具链：编辑器里 Project Settings → Platforms → Android，
   用 **Turnkey** 自动安装该引擎版本匹配的 SDK/NDK/JDK（不要手装错版本），
   接受 SDK 许可。包名已设 `com.lastdawn.game`，横屏全屏、Vulkan、arm64 已配。
4. 先建最小关卡验证：跑 `Tools/EditorScripts/create_main_level.py` 一键生成
   L_Main（或手工在 Content/Maps 建 Level，放 PlayerStart、DirectionalLight、
   SkyLight、NavMeshBoundsVolume、地面，World Settings 里 GameMode 选 LDGameMode），
   PIE 能跑、主角能动，再谈素材。
5. 打包测试包：Platforms → Android → Package Project（Development），
   得到 APK，USB 连 REDMI 开开发者模式后 `adb install -r` 装机真测帧率/发烫。
6. 正式包：Shipping 配置打 AAB；签名 keystore 在 Project Settings → Android 里配
   （自己保管，不要提交进仓库）。首包精简+分包见架构文档第 6 节
   （Play Asset Delivery 或自有 CDN 分块）。
7. PSO 预缓存：打包前在 Project Settings → Packaging 开 PSO 缓存收集，
   跑一遍主要关卡收集后随包发布，防首次战斗编译卡顿。
8. 贴图压缩：纹理组选 ASTC；近景 2K、主角/武器 4K 只进极致档资源包。

## 还差哪些素材/装配产物
- 装配产物：.uasset 蓝图/.umap 关卡须在编辑器跑 17 步生成（仓库里没有，属预期）；
  生成后仍需正式地形/建筑/植被替换占位、NavMesh、光照烘焙
- 主角/感染者/NPC 的 CC0 网格已落盘，但 AnimBP 状态机接线、WeaponSocket、
  材质槽换末世母材质实例等手动收尾未做（见装配汇总手动清单）
- UMG 触屏 HUD 美术版（WBP_TouchHUD，C++ 默认 HUD 已可跑）、图标字体
- Niagara 粒子（篝火/尘土/打击）、完整 3D 过场（现为字幕过场轻量版）
- 签名 keystore（构建机现场生成）、应用商店素材（安卓图标/启动图已生成，待打包核对）

## 素材来源清单（只用明确授权，不抄《明日之后》素材/角色/地图/剧情）
| 类别 | 来源 | 许可 | 备注 |
|---|---|---|---|
| 人物/NPC | Quaternius、KayKit、Kenney | CC0 | 带骨骼动画的低模包，导入后换材质提精度 |
| 感染者 | Quaternius（怪物包）、OpenGameArt 逐个核 | CC0（逐个确认） | 与主角明显区分的形象 |
| 建筑/道具 | Kenney、KayKit、Quaternius | CC0 | 实例化构件，HLOD |
| 植被/地形材质 | Poly Haven、ambientCG | CC0 | 贴图可下 2K/4K，安卓转 ASTC |
| 载具 | Kenney（Car Kit）、Quaternius | CC0 | 废土改装靠材质/挂件 |
| 武器 | Kenney、Quaternius、OpenGameArt 逐个核 | CC0（逐个确认） | 主角/武器 4K 贴图只进极致档 |
| 音效 | Kenney Audio、freesound 逐个核 | CC0（逐个确认） | 记录每个文件来源 |
| 动画补充 | Mixamo | Adobe 条款（非 CC0） | 可商用但不可转售原始资产，单独记录 |

规则：每个素材入库时在 Content 对应目录记来源链接+许可截图；
只用 CC0/MIT/Apache 等明确授权，拿不准的不用。

## 未验证事项
- 代码未在本机编译（无 UE 环境），首次打开需编译修错；已过静态审计
  `Tools/Audit/audit_compile_risks.py`（0 ERROR / 0 WARN），但不等于编译通过。
- 关卡/蓝图 .umap/.uasset 未生成（装配 17 步产物），首次打开不能直接玩，须先编译+装配。
- 安卓 Thermal JNI 已写（API29+ 状态 + API30+ headroom，低版本自动跳过），
  但未编译、未真机验证；热降级实际温度效果以 REDMI 装机实测为准。
- 真机帧率/发烫、极致档 Lumen 在天玑9500 上的表现，均待装机实测。

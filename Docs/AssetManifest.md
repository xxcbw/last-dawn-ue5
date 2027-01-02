# 《最后曙光 LAST DAWN》UE5 安卓版 — 开源素材清单（Asset Manifest）

> 素材线交付，2026-12-31。公众 v58 不动；本清单素材只进 UE5 工程。
> **授权口径**：只收 CC0 / MIT / Apache 明确授权；CC-BY 必须标注署名（本批无 CC-BY 素材）；授权不清的不下、不混入。
> 不抄《明日之后》《燕云十六声》任何素材/角色/地图。
> **下载总量**：约 **144 MB**（限额 150 MB 内）；筛选保留后落盘约 **124 MB**（删了 OBJ/Blend/GLB 与 FBX 的重复格式、预览图、Unity 包等冗余）。
> **校验**：399 个 FBX 文件头均为 `Kaydara FBX Binary`；glTF/GLB 均可解析（面数/骨骼/动画为脚本实测）；HDR 头为 `#?RADIANCE`；PNG/JPG 头正常。未在 UE 编辑器内导入验证（本机无 UE），导入设置见第 4 节。

---

## 1. 美术方向：末世感（选材与调色基准）

- **色调**：低饱和灰黄 / 灰绿打底，锈蚀橙只作点缀（锈车、集装箱、篝火、警示牌）；天空灰蒙带尘霾；禁止鲜艳网游色。Kenney/Quaternius 低模原色偏鲜艳，**导入后必须统一压饱和**：材质实例里 BaseColor 乘灰黄调色（约 RGB 0.72,0.68,0.58）并降饱和 30%~45%，或后期 PostProcess 全局饱和 0.65~0.75 + 灰黄 LUT。母材质已由 `Tools/EditorScripts/create_wasteland_material.py` 落地（见第 4 节），导入网格换材质槽仍须逐件手动。
- **场景优先件**：废墟建筑、倒塌构件、废弃/装甲车辆、破损招牌（TownSign）、枯树（待补 Nature Kit，见第 6 节）、裂地街道（Street_Straight_Crack1/2）、积水（待补材质，见第 6 节）、血迹贴花（Blood_1~3）、垃圾袋/路障/集装箱/水塔。
- **材质**：锈迹（Rust009）、剥落油漆、裂纹混凝土、脏污布料、污渍磨损——本批先落 Rust009，其余 ambientCG 精确直链见第 6 节。主角衣物靠材质脏污层（噪声遮罩混灰黄+补丁色块）做破旧感；感染者皮肤灰败靠材质把肤色往灰绿压 + 粗糙度拉高。
- **氛围**：尘埃/烟雾/火花/枪口火/焦痕粒子贴图已收（Kenney Particle + Smoke）；乌鸦、倒塌高架、破损广告牌本批未找到明确 CC0 直链，列入第 6 节待补，不拿授权不清的凑数。

## 2. 人物模型（优先项，已真下载）

### 2.1 主角 / NPC 首选：Quaternius《Zombie Apocalypse Kit》幸存者（CC0）

- 来源：https://quaternius.com/packs/zombieapocalypsekit.html （页面标注 CC0；下载走作者公开的 Google Drive 文件夹 https://drive.google.com/drive/folders/1mWP6sCHun7OUMHQeDNZLrXTteXlzWg_t ）
- 许可：**CC0 1.0**（包内 `License.txt` 已随模型落盘；注：该 License.txt 标题行误写为作者另一包名，正文为 CC0 1.0 Universal，与官网页面标注一致）
- 本地：`Content/Characters/OpenSource/Quaternius_ZombieApocalypse/`（11 文件，33.03 MB）
- 内容：4 名正常人类幸存者（与感染者外观/步态明显区分）+ 2 只狗；每人 **43 骨骼、20 动画**：`Death, Duck, HitReact, Idle, Idle_Gun, Jump, Jump_Idle, Jump_Land, No, Punch, Run, Run_Gun, Run_Slash, Run_Stab, Slash, Stab, Walk, Walk_Gun, Wave, Yes`

| 模型 | 格式（已落盘） | 文件大小 | 面数（实测） | 用途建议 |
|---|---|---|---|---|
| Characters_Shaun | FBX + glTF(SingleWeapon) | FBX 5.38MB / glTF 2.01MB | 全武器版 27,713 tris；SingleWeapon 10,951 tris | **主角首选** |
| Characters_Lis | FBX + glTF(SingleWeapon) | FBX 5.32MB / glTF 1.89MB | 25,855 / 8,921 tris | NPC / 可选主角 |
| Characters_Matt | FBX + glTF(SingleWeapon) | FBX 5.31MB / glTF 1.79MB | 25,469 / 9,378 tris | NPC |
| Characters_Sam | FBX + glTF(SingleWeapon) | FBX 5.37MB / glTF 1.82MB | 28,105 / 10,292 tris | NPC |
| Characters_GermanShepherd | FBX | 3.28MB | 4,898 tris，50 骨骼，11 动画（Idle/Walk/Run/Attack/Death/Eating 等） | 营地犬 / 伙伴 |
| Characters_Pug | FBX | 2.47MB | 3,603 tris，36 骨骼，11 动画 | 营地宠物 |

- 末世感：幸存者服装本就是末日题材；导入后加脏污层+压饱和，衣物破旧带补丁靠材质噪声遮罩实现，不改模型。
- 移动端注意：全武器 FBX 含多把武器网格（25k~28k tris），**默认档建议用 SingleWeapon glTF（9k~11k tris）或在 FBX 导入后隐藏多余武器网格**；极致档再上全版。

### 2.2 感染者首选：Quaternius 同包 4 种僵尸（CC0）

- 来源/许可同 2.1。本地：`Content/Infected/OpenSource/Quaternius_ZombieApocalypse/`（10 文件，17.84 MB，含 `Zombie_Atlas.png` 贴图集）

| 模型 | 格式 | 文件大小 | 面数/骨骼/动画（实测） | 定位 |
|---|---|---|---|---|
| Zombie_Basic | FBX + glTF | 4.59MB / 1.70MB | 7,822 tris，50 骨骼，16 动画（Idle/Walk/Run/Run_Arms/Run_Attack/Punch/Crawl/Death/HitReact 等） | 普通感染者 |
| Zombie_Chubby | FBX + glTF | 4.60MB / 1.67MB | 6,174 tris，50 骨骼，16 动画（同上） | 胖型感染者 |
| Zombie_Arm | FBX + glTF | 3.58MB / 1.31MB | 5,670 tris，45 骨骼，14 动画（Idle/Walk/Run/Run_Attack/Punch/Death 等） | 异变臂感染者 |
| Zombie_Ribcage | FBX + glTF | 0.79MB / 0.44MB | 4,774 tris，12 骨骼，9 动画（Crawl/Idle/Walk/Run/Death 等） | 爬行感染者 |

- 满足「感染者至少 3 种外观」：Basic/Chubby/Arm/Ribcage 共 4 种，步态与幸存者明显不同（Run_Arms/Crawl）。
- 末世感：皮肤灰败靠材质压灰绿+高粗糙；夜袭时配合雾效与低照度。

### 2.3 NPC 补充：KayKit Adventurers（CC0）

- 来源：https://github.com/KayKit-Game-Assets/KayKit-Character-Pack-Adventures-1.0 （作者 Kay Lousberg 官方仓库；itch.io 页 https://kaylousberg.itch.io/kaykit-adventurers ）
- 许可：**CC0 1.0**（包内 `LICENSE.txt` 已落盘）
- 本地：`Content/Characters/OpenSource/KayKit_Adventurers/`（70 文件，11.01 MB）
- 内容：3 名角色 GLB（Barbarian 3.45MB/6,543 tris、Knight 3.49MB/6,952 tris、Rogue_Hooded 3.43MB/6,035 tris；均 **41 骨骼、76 动画**：Idle/Walking_A/B/C/Running_A/B、1H/2H 近战与远程攻击、Hit_A/B、Death_A/B、Jump、PickUp、Interact、Sit/Lie 等）+ 25 件配件 glTF（斧/剑/匕首/弩/盾/法杖/箭袋等，可挂骨骼）+ 贴图 PNG。
- 筛选说明：原包另有 Mage、Rogue 两名角色，为控制体积未保留，需要时从上址重新下载整包。
- 末世感：偏奇幻，**只作 NPC/营地守卫备选**，须换灰黄脏污材质、去鲜艳色；不作主角。

### 2.4 感染者补充：KayKit Skeletons（CC0）

- 来源：https://github.com/KayKit-Game-Assets/KayKit-Character-Pack-Skeletons-1.0
- 许可：**CC0 1.0**（`LICENSE.txt` 已落盘）
- 本地：`Content/Infected/OpenSource/KayKit_Skeletons/`（33 文件，14.18 MB）
- 内容：3 名骷髅 GLB（Skeleton_Warrior 4.64MB/5,934 tris、Skeleton_Minion 4.59MB/5,288 tris、Skeleton_Rogue 4.60MB/5,278 tris；均 **41 骨骼、95 动画**，含 Skeletons_Awaken_* 苏醒、Walking_D_Skeletons 骷髅步态、Death_C_Skeletons 散架等）+ 骷髅武器/盾配件 glTF + 贴图。
- 筛选说明：原包另有 Skeleton_Mage，未保留（同上可重下）。
- 末世感：作「干尸型」特殊感染者/地穴敌人；灰败骨色天然契合，压暗即可。

### 2.5 NPC 群众补充：Kenney Mini Characters / Blocky Characters（CC0）

- 来源：https://kenney.nl/assets/mini-characters 、https://kenney.nl/assets/blocky-characters
- 许可：**CC0**（各包 `License.txt` 已落盘）
- 本地：`Content/Characters/OpenSource/Kenney_MiniCharacters/`（45 文件，5.33 MB）、`Content/Characters/OpenSource/Kenney_BlockyCharacters/`（37 文件，2.24 MB）
- 内容：Mini 含 20 名角色 GLB（male/female 各多款 + soldier/worker/raider/zombie 等，686~947 tris，7 骨骼，**32 动画**：idle/walk/sprint/jump/crouch/sit/drive/die/pick-up/holding-*/emote 等）+ 武器/轮椅/助行道具 GLB + colormap.png；Blocky 含 18 名方块角色 GLB（72 tris，27 动画）+ 道具。
- 末世感：面数极低，适合远景营地群众/背景 NPC 大量实例化；原色鲜艳必须压饱和+灰黄罩色，否则破坏末世感。Blocky 风格与主角差异大，只作占位/远景。

## 3. 场景 / 道具 / 载具 / 武器 / 贴图 / 氛围（已真下载）

| 素材 | 来源 URL | 许可 | 本地路径 | 文件数/大小 | 末世感用途 |
|---|---|---|---|---|---|
| Quaternius 武器 10 件（Axe/Guitar/Knife/Pistol/Rifle/Shotgun/SMG/Spear/铁丝球棒/锯齿球棒）FBX | https://quaternius.com/packs/zombieapocalypsekit.html | CC0 | `Content/_ThirdParty/Quaternius_ZombieApocalypse/Weapons/FBX/` | 10 文件（包共 51 文件 3.54MB） | 末日改装武器，与幸存者动画（Slash/Stab/Idle_Gun）配套；加锈迹材质 |
| Quaternius 载具 6 辆（Pickup/Truck/Sports 及各自 Armored 装甲版）FBX | 同上 | CC0 | `Content/_ThirdParty/Quaternius_ZombieApocalypse/Vehicles/FBX/` | 6 文件 | 废弃/装甲车辆；倾斜摆放+锈贴图+碎玻璃材质做废车 |
| Quaternius 环境 34 件 FBX（裂街 Street_Straight_Crack1/2、街道/路口、集装箱红绿、水塔、路障、交通锥、红绿灯、街灯、TownSign 招牌、垃圾袋、油桶、血迹 Blood_1~3、破托盘、水泥砖、管道、沙发等） | 同上 | CC0 | `Content/_ThirdParty/Quaternius_ZombieApocalypse/Environment/FBX/` | 34 文件 + License.txt | 裂地、废墟街景、破损招牌、血迹贴花——末世感主力场景件 |
| Kenney Survival Kit（帐篷/篝火/床铺/箱子/工具等生存道具）FBX+贴图 | https://kenney.nl/assets/survival-kit | CC0 | `Content/_ThirdParty/Kenney_SurvivalKit/` | 82 文件，2.32MB | 晨光营地搭建件；压饱和后用 |
| Kenney Graveyard Kit（墓碑/枯树类/石墙/破损长椅/祭坛等）FBX+贴图 | https://kenney.nl/assets/graveyard-kit | CC0 | `Content/_ThirdParty/Kenney_GraveyardKit/` | 93 文件，6.04MB | 荒坟/废墟石构、枯败植被点缀，灰绿调 |
| Kenney Car Kit（轿车/SUV/警车/救护车/消防车/垃圾车/卡车/拖拉机 + debris 碎件：车门/轮胎/保险杠/碎片）FBX+贴图 | https://kenney.nl/assets/car-kit | CC0 | `Content/_ThirdParty/Kenney_CarKit/` | 52 文件，3.99MB | 废弃车辆群+道路碎件；锈蚀橙点缀靠材质 |
| Kenney Blaster Kit（40 件科幻枪械）FBX+贴图 | https://kenney.nl/assets/blaster-kit | CC0 | `Content/_ThirdParty/Kenney_BlasterKit/` | 42 文件，1.43MB | 仅作武器占位/改装底模，风格偏科幻，正式武器优先 Quaternius 那套 |
| Kenney City Kit Industrial（工业建筑）FBX+贴图 | https://kenney.nl/assets/city-kit-industrial | CC0 | `Content/_ThirdParty/Kenney_CityKitIndustrial/` | 39 文件，1.91MB | 工厂废墟街区；加裂纹混凝土/锈材质、破窗贴花 |
| Kenney City Kit Commercial（商业建筑）FBX+贴图 | https://kenney.nl/assets/city-kit-commercial | CC0 | `Content/_ThirdParty/Kenney_CityKitCommercial/` | 43 文件，2.02MB | 商铺废墟街区；招牌做破损广告牌底模 |
| Kenney Particle Pack 子集（透明底 PNG：dirt/fire/flame/muzzle/scorch/scratch/slash/smoke/spark/trace） | https://kenney.nl/assets/particle-pack | CC0 | `Content/_ThirdParty/Kenney_ParticlePack/` | 65 文件，3.45MB | Niagara 贴图：尘埃、火花、枪口火、焦痕、划痕、烟雾 |
| Kenney Smoke Particles 子集（Black smoke 25 帧 / White puff 25 帧 / Explosion 9 帧 PNG） | https://kenney.nl/assets/smoke-particles | CC0 | `Content/_ThirdParty/Kenney_SmokeParticles/` | 60 文件，3.79MB | 尘霾/浓烟/爆炸序列帧，灰蒙氛围主力 |
| ambientCG Rust009 锈迹 PBR 1K（Color/NormalDX/Roughness/AO/Displacement JPG） | https://ambientcg.com/a/Rust009 （直链 https://ambientcg.com/get?file=Rust009_1K-JPG.zip ） | CC0 | `Content/_ThirdParty/Textures_ambientCG/Rust009_1K/` | 5 文件，4.57MB | 锈蚀橙点缀核心材质：废车/集装箱/武器/铁皮 |
| Poly Haven Kloofendal Overcast Pure Sky HDRI 2K（2048×1024 .hdr） | https://polyhaven.com/a/kloofendal_overcast_puresky （文件 https://dl.polyhaven.org/file/ph-assets/HDRIs/hdr/2k/kloofendal_overcast_puresky_2k.hdr ） | CC0 | `Content/_ThirdParty/HDRI_PolyHaven/` | 1 文件，4.13MB | 灰蒙阴天天空+环境光，尘霾感底子；配合雾效 |

## 4. 导入 UE5 设置建议（安卓 / 手机架构）

- **骨骼模型（FBX）**：Import as Skeletal Mesh，开 Import Animations；Quaternius FBX 动画在同一文件内，导入后按动画名拆分 AnimSequence；主角/感染者各建独立 Skeleton（骨骼数不同，不要强行共用）；Root Motion 按需开（Walk/Run 建议关、用移动组件驱动，Death/Crawl 开）。
- **骨骼模型（glTF/GLB）**：UE5.5 原生 glTF 导入（Interchange）可直接导 Skeletal Mesh + 动画；KayKit/Kenney GLB 动画已内嵌，导入后检查骨骼命名与朝向（glTF 为 +Z 前向，UE 会自动转换，导入后核对角色面朝方向）。
- **静态模型（FBX）**：Import as Static Mesh；Kenney 模型单位偏小，导入时统一核对比例（建议以主角身高约 180cm 为基准批量缩放）；建筑/车辆开 Generate Lightmap UVs（烘焙 GI 用）。
- **贴图压缩**：安卓纹理组选 **ASTC**；近景贴图上限 2K、主角/武器 4K 只进极致档资源包；colormap/atlas 类小贴图保持原尺寸、关 sRGB 误设（BaseColor 开 sRGB，Normal/Roughness/AO 关 sRGB）；Normal 用 DX 版（Rust009 已只留 NormalDX）。
- **LOD**：已由 `Tools/EditorScripts/setup_mesh_lods.py`（`run_all_setup.py` 第 4 步）按尺寸/面数分档系统化（小件 2 级 100%/45%、中件 3 级 100%/55%/28%、大件 3 级 100%/50%/22%、建筑 4 级 100%/60%/35%/18%，ScreenSize 按默认均衡档，详见第 10 节与 MobileArchitecture.md）；HLOD 合并远景街区仍须关卡侧建 HLOD Layer；植被/路障/碎件用 Instanced Static Mesh / Foliage 刷，不逐个放 Actor；感染者远处降骨骼更新率（动画 LOD，骨骼网格不在该脚本范围）。
- **碰撞**：同脚本自动装配——已有简单碰撞保留，没有才按档加盒体（建筑/街道/小件）/凸包（载具/中大件），TraceFlag 走简单碰撞不用复杂网格；武器/道具组件侧默认无碰撞口径不变（资产简单碰撞只作拾取/射线兜底）；感染者用胶囊体（与 LDInfectedCharacter 一致）。
- **材质末世化**：所有低模材质建一个母材质：BaseColor × 灰黄罩色、饱和度参数（默认 0.6）、脏污噪声遮罩混 Rust009/灰土色、粗糙度下限 0.7；感染者实例肤色往灰绿压；废车实例叠锈迹遮罩。后期：饱和 0.65~0.75、灰黄 LUT、体积雾低密度尘霾。**已落地脚本**：`Tools/EditorScripts/create_wasteland_material.py`（`run_all_setup.py` 第 10 步）建母材质 `/Game/Environment/Materials/M_Wasteland_Master`（不透明/Default Lit 单层：平色/基础色贴图 Lerp × 灰黄 Tint → 压饱和（Saturation 默认 0.6）→ 脏污贴图 DirtTex 混入 → 尘土膜 DustStrength；粗糙度 Clamp 下限 0.7；法线贴图可选）+ 五个实例 `MI_Wasteland_Concrete/RustMetal/DeadWood/GroundDirt/VehiclePaint`（建筑混凝土/锈金属/枯木/地面土/载具锈漆）；锈金属与载具锈漆在 Rust009 已导入时自动挂 DirtTex/NormalTex。脚本只建材质资产、**不自动换导入网格的材质槽**（逐件换槽为手动项，角色/武器不要全刷）；实例默认平色显示，挂 BaseColorTex 后把 `UseBaseColorTexture` 改 1。幂等复用不覆盖手改，核心 API 缺失整批中止不假成功；本机无 UE，未在编辑器实跑。
- **HDRI**：作 SkyLight 环境光 + 天空盒参考；移动端烘焙为主，HDRI 强度压低避免洗白末世灰调。

## 5. 下载过程如实记录（失败/绕行）

- Kenney 官网旧式 zip 直链（`kenney.nl/media/pages/assets/...zip`）现会 302 跳回素材页，无法直下；改走官网页面自身的下载流程（页面 `data-download-id` → `https://kenney.nl/download-link/<id>` 返回带签名的官方下载 URL）成功下载，均为官方源。
- Kenney `animated-characters-1/2/3` 三个 slug 返回 404（该系列已下架/改名），未下到；人物需求已由 Quaternius + KayKit + Kenney Mini/Blocky 覆盖。
- Quaternius 官网包页本身无 zip 直链，下载走作者在包页/Patreon 公开的 Google Drive 文件夹，逐文件下载 FBX/glTF 子集（未下 Blend/OBJ 重复格式）。
- ambientCG 1K 材质包单个约 7.4~9.7MB，受 150MB 总量限制本批只下 Rust009，其余给精确直链（第 6 节）。
- OpenGameArt 本批未下载任何素材：其授权逐件不同（CC0/CC-BY/CC-BY-SA/GPL 混杂），未逐个核清前不混入；需要时按第 6 节方法逐件核。
- Mixamo 未下载：属 Adobe 条款（非 CC0），如要用须单独记录授权，不与 CC0 素材混放。

## 6. 未下到 / 待补清单（精确下载指引）

> 均为授权明确的 CC0 来源；下载后放对应目录，并在本清单补记。

| 缺口 | 页面 URL | 要下的包/文件 | 放哪个目录 | 末世感用途 |
|---|---|---|---|---|
| 枯树/植被/岩石 | https://kenney.nl/assets/nature-kit | Nature Kit 整包 zip（页面 Download → Continue without donating），只留 FBX+Textures | `Content/_ThirdParty/Kenney_NatureKit/` | 枯树、灌木、岩石；枯树挑无叶/秋色款压灰 |
| 住宅废墟 | https://kenney.nl/assets/city-kit-suburban | City Kit (Suburban) zip，只留 FBX+Textures | `Content/_ThirdParty/Kenney_CityKitSuburban/` | 郊区住宅废墟 |
| 道路系统 | https://kenney.nl/assets/city-kit-roads | City Kit (Roads) zip，只留 FBX+Textures | `Content/_ThirdParty/Kenney_CityKitRoads/` | 断路/高架底模（倒塌靠摆放+碎件） |
| 室内家具 | https://kenney.nl/assets/furniture-kit | Furniture Kit zip，只留 FBX+Textures | `Content/_ThirdParty/Kenney_FurnitureKit/` | 搜刮室内、营地内饰 |
| 模块建筑 | https://kenney.nl/assets/modular-buildings | Modular Buildings zip，只留 FBX+Textures | `Content/_ThirdParty/Kenney_ModularBuildings/` | 拼废墟楼体、破损广告牌架 |
| 复古街区 | https://kenney.nl/assets/retro-urban-kit | Retro Urban Kit zip，只留 FBX+Textures | `Content/_ThirdParty/Kenney_RetroUrbanKit/` | 老街废墟 |
| 剥落油漆材质 | https://ambientcg.com/a/PaintedMetal006 | 直链 https://ambientcg.com/get?file=PaintedMetal006_1K-JPG.zip （约 9.7MB） | `Content/_ThirdParty/Textures_ambientCG/PaintedMetal006_1K/` | 剥落油漆铁皮/车身 |
| 裂纹混凝土 | https://ambientcg.com/a/Concrete042C | 直链 https://ambientcg.com/get?file=Concrete042C_1K-JPG.zip （约 8.0MB） | `Content/_ThirdParty/Textures_ambientCG/Concrete042C_1K/` | 裂纹混凝土墙/地面 |
| 破损沥青 | https://ambientcg.com/a/Asphalt033 | 直链 https://ambientcg.com/get?file=Asphalt033_1K-JPG.zip （约 9.7MB） | `Content/_ThirdParty/Textures_ambientCG/Asphalt033_1K/` | 裂地街道、积水路面底（积水靠材质低粗糙+反射实现） |
| 脏土地面 | https://ambientcg.com/a/Ground111 | 直链 https://ambientcg.com/get?file=Ground111_1K-JPG.zip （约 9.8MB） | `Content/_ThirdParty/Textures_ambientCG/Ground111_1K/` | 荒野灰黄土地 |
| 更多感染者/怪物 | https://quaternius.com/packs/ultimatemonsters.html | Ultimate Monsters（CC0，官网 Drive 文件夹，挑 FBX/glTF） | `Content/Infected/OpenSource/Quaternius_UltimateMonsters/` | 特殊感染者扩充 |
| 通用人体底模 | https://quaternius.com/packs/universalbasecharacters.html | Universal Base Characters（CC0） | `Content/Characters/OpenSource/Quaternius_UniversalBase/` | NPC 换装底模 |
| 乌鸦/倒塌高架/破损广告牌成品模型 | 暂无核实到的 CC0 直链 | 建议：乌鸦用低模鸟+黑色材质自制或查 OpenGameArt 逐件核 CC0；高架用 City Kit Roads 桥段+Quaternius 碎件拼；广告牌用 City Commercial 建筑+TownSign+自制破损贴图 | — | 不拿授权不清的素材凑数 |

## 7. 覆盖度自检

- 主角（正常人类、与感染者明显区分）：✅ Shaun 等 4 名幸存者，20 动画齐全（idle/walk/run/attack 类 Slash/Stab/Punch/death）。
- 感染者 ≥3 种：✅ Quaternius 僵尸 4 种 + KayKit 骷髅 3 种 + Kenney zombie 1 种。
- NPC ≥2 种：✅ Lis/Matt/Sam + KayKit 3 名 + Kenney Mini 20 名群众。
- 建筑/植被/载具/武器/环境贴图：建筑✅（工业/商业/墓园/街道）、载具✅（Quaternius 6 + Kenney Car 50 件）、武器✅（Quaternius 10 + KayKit 配件）、环境贴图✅（Rust009 + HDRI）、植被⚠️（Graveyard 有枯败件，Nature Kit 待补）、氛围粒子✅（尘/烟/火花/枪口火/焦痕）。
- 还缺：枯树植被整包、住宅/道路/家具建筑包、剥漆/混凝土/沥青/脏土材质、乌鸦、倒塌高架成品、积水专用材质——精确清单见第 6 节。

---

## 8. 一键导入脚本（2026-12-31 追加）

`Tools/EditorScripts/import_cc0_assets.py`：在装 UE 5.5 的电脑上批量导入上文全部 CC0 素材，替代手工按第 4 节逐个点导入。**本机无 UE，脚本只通过语法验证与扫描干跑，未在编辑器实跑；不要据此声称已导入。**

- **用法**：Python Editor Script Plugin 已在 `.uproject` 预置启用（PythonScriptPlugin + EditorScriptingUtilities，编辑器专用、不进安卓包；首次打开若提示插件缺失再到 Edit > Plugins 核对）；Output Log 的 Python 输入框执行 `exec(open(r"<工程路径>/Tools/EditorScripts/import_cc0_assets.py", encoding="utf-8").read())`。首次建议先改脚本顶部 `DRY_RUN=True` 看计划，或 `LIMIT=5` 小批试导。
- **覆盖（2026-12-31 实测扫描）**：网格 514 个（FBX 399 / GLB 67 / glTF 48），其中骨骼类 62、静态类 452；Characters 101、Infected 24、Weapons 50、Environment 339。独立贴图（粒子 PNG 123 + Rust009 5 + HDRI 1 = 129）默认不导，脚本开关 `INCLUDE_STANDALONE_TEXTURES=True` 才导，避免 colormap/atlas 与网格导入重复。
- **目标路径**：`Characters/OpenSource` → `/Game/Characters/Imported/<包>/...`；`Infected/OpenSource` → `/Game/Infected/Imported/<包>/...`；Quaternius Weapons + Kenney BlasterKit → `/Game/Weapons/Imported/...`；Quaternius Environment/Vehicles 与 Kenney Car/City/Graveyard/Survival → `/Game/Environment/Imported/...`；独立贴图 → `/Game/VFX/Imported/...` 等。保留 FBX/glTF 子目录段防同名覆盖，路径段自动消毒（空格/连字符换下划线）。
- **幂等**：已存在默认跳过、不覆盖手改资产；重导改顶部 `FORCE_REIMPORT=True`。另有 `ONLY_CATEGORIES`、`EXCLUDE_SUBSTRINGS`、`POSTPROCESS_EXISTING` 等开关，见脚本顶部注释。
- **导入后批量设置**：贴图上限默认 2048（`ALLOW_4K_EXTREME=True` 时仅主角/武器类放宽 4096，极致档）；压缩走 ASTC 路线——UE 贴图无 TC_ASTC 枚举，资产侧设 `TC_DEFAULT`（Normal→`TC_NORMALMAP`、Roughness/AO→`TC_MASKS` 并关 sRGB），ASTC 本身靠打包 `-cookflavor=ASTC`（见 Packaging.md）；静态网格设 LodGroup 自动 LOD + 简单碰撞（`CTF_USE_SIMPLE_AS_COMPLEX`）；骨骼网格保守试 LodGroup。材质压饱和不自动改材质图，本脚本只计数提醒；母材质已由 `create_wasteland_material.py`（`run_all_setup.py` 第 10 步）按第 1/4 节规格建好（母材质+五实例），但导入网格换材质槽仍须逐件手动，换完压饱和才在画面上成立。
- **日志**：全程 `[LD-Import]` 前缀，结束输出导入/跳过/失败计数与失败清单；单个资产失败不中断全批，拿不准的 API 打 `[WARN]` 跳过该步，首次实跑对照 Output Log 核对。
- **导入确认后**：把 `Content/` 下 `OpenSource/`、`_ThirdParty/` 源文件整体挪到工程外（如 `<工程>/ArtSource/`）再打包，避免源文件让包体虚胖；挪走后脚本扫不到、不会重复导入。

---

## 9. 音频资产（2026-12-31 追加，CC0 音频线）

> 对应 `Source/LastDawn/Audio/LDAudioManager.cpp` 的 Catalog 25 个软引用槽位（环境循环 8 + SFX 14 + UI 3），**25/25 全覆盖**（盖革咔哒、投掷三件、燃烧瓶燃烧循环、照明弹三件、涉水两件与锈铃罐铃声/哐啷/瞭望塔警钟三件为自制程序化，见 9.1；另有非 Catalog 照明弹燃烧循环 1 件，导入表共 26 件）。
> 本批真下载约 **26.4 MB**（Kenney 官方 4 包 3.0 MB + OpenGameArt 逐件 23.4 MB），筛选加工后落盘 `Content/Audio/` 现共 **37 文件、约 1.71 MB**（25 个 .ogg——Catalog 24 件 + 非 Catalog 照明弹燃烧循环 1 件——+ 1 个自制 .wav（盖革）+ 10 个授权/来源文件 + 原有 .gitkeep；2027-01-01 铃声/警钟批按实盘复核）。
> 下载件全部为 **CC0**：Kenney 三包包内 `License.txt` 原件保留在 `Content/Audio/LICENSES/`；OpenGameArt 逐件在资产页核过 `License(s): CC0`（受伤声为 OGA-BY 3.0 / CC0 双授权，按 CC0 使用），来源汇总在 `Content/Audio/LICENSES/OpenGameArt_CC0_Sources.txt`；自制件生成参数同目录记。
> 未在 UE 编辑器内导入/试听验证（本机无 UE）；导入走 `Tools/EditorScripts/import_audio_assets.py`（见 9.3）。听感、循环接缝、音量平衡待首次 PIE + 真机验收。

### 9.1 槽位对照表（源文件 → 落盘文件）

落盘文件以 44.1kHz OGG Vorbis 为主（燃烧循环为 22.05kHz 单声道短循环，均衡档解码负载更低）；环境 2D 循环立体声、篝火/SFX/UI 单声道（3D 空间化与手机预算口径）；循环类做响度归一（约 -18~-21 LUFS），一次性做峰值归一（-3 dB）。

| Catalog 槽位（/Game/Audio/...） | 落盘文件 | 时长/声道 | 来源（CC0） | 加工说明 |
|---|---|---|---|---|
| Ambient/SC_WindDay | `Content/Audio/Ambient/SC_WindDay.ogg`（113KB） | 11.0s 立体声 | OpenGameArt「wind whoosh loop」SketchMan3 https://opengameart.org/content/wind-whoosh-loop | 源 5.96s 正放+倒放交叉淡变延至 11s 防短循环重复感 |
| Ambient/SC_WindNight | `Content/Audio/Ambient/SC_WindNight.ogg`（202KB） | 11.5s 立体声 | OpenGameArt「Crickets Ambient Noise - loopable」Wolfgang_ https://opengameart.org/content/crickets-ambient-noise-loopable ＋上行风声 | 虫鸣为主、低通风声垫底混音（夜风+虫鸣口径） |
| Ambient/SC_Rain | `Content/Audio/Ambient/SC_Rain.ogg`（637KB） | 45.0s 立体声 | OpenGameArt「Rain (loopable)」Ylmir https://opengameart.org/content/rain-loopable | 取包内最长一条 3.ogg |
| Ambient/SC_DustStorm | `Content/Audio/Ambient/SC_DustStorm.ogg`（121KB） | 16.9s 立体声 | 同 WindDay 风声源 | 降调（×0.72）+低通+正倒放延展做沙尘呼啸；**是加工风声、非沙尘暴实录**，有更好 CC0 实录可替换同名文件 |
| Ambient/SC_Campfire | `Content/Audio/Ambient/SC_Campfire.ogg`（295KB） | 29.3s 单声道 | OpenGameArt「Fireplace Sound loop」PagDev https://opengameart.org/content/fireplace-sound-loop | 立体声源降混单声道（3D 定位口径） |
| Ambient/SC_GeneratorLoop | `Content/Audio/Ambient/SC_GeneratorLoop.ogg`（41KB） | 3.8s 单声道 | OpenGameArt「Car Sound Effects Pack (Low Quality)」GGBotNet https://opengameart.org/content/car-sound-effects-pack-low-quality （页面 License(s): CC0，2027-01-01 核） | 取 `Car_Engine_Loop_2.ogg` 引擎怠速实录加工：降混单声道、降调×0.85、1.1kHz 低通、0.9s 尾接头交叉淡变无缝循环、响度约 -20 LUFS；**是汽车引擎实录加工、非发电机实录**，循环仅 3.8s，有更好 CC0 发电机录音可同名替换；运转接线见 Audio/README（最近 2 台、28m 起/32m 停、负载调音量/音高） |
| Ambient/SC_MolotovBurnLoop | `Content/Audio/Ambient/SC_MolotovBurnLoop.ogg`（22.5KB） | 4.0s 单声道 22.05kHz | **自制程序化生成**（参数/种子见 `Content/Audio/LICENSES/SC_MolotovBurnLoop_SelfMade.txt`） | 燃烧瓶火焰区持续燃烧循环：低通噪声火体+嘶声+crackle/pop，尾接头交叉淡变无缝；接线见 Audio/README（最近 2 处、20m 起/24m 停迟滞、淡入淡出 0.5s、后台静音） |
| SFX/SC_CombatHit | `Content/Audio/SFX/SC_CombatHit.ogg`（4.7KB） | 0.12s 单声道 | Kenney Impact Sounds https://kenney.nl/assets/impact-sounds | 取 `impactSoft_medium_000.ogg`（肉体命中闷响） |
| SFX/SC_Gather | `Content/Audio/SFX/SC_Gather.ogg`（6.4KB） | 0.24s 单声道 | Kenney RPG Audio https://kenney.nl/assets/rpg-audio | 取 `chop.ogg`（砍伐采集） |
| SFX/SC_PlayerHurt | `Content/Audio/SFX/SC_PlayerHurt.ogg`（8.5KB） | 0.43s 单声道 | OpenGameArt「Male Grunt/Yelling sounds」HaelDB https://opengameart.org/content/male-gruntyelling-sounds | 取 `3grunt3.wav` 男性闷哼、去首尾静音；主角为男性声线，换女性主角需另找 CC0 闷哼替换 |
| SFX/SC_GeigerClick | `Content/Audio/SFX/SC_GeigerClick.wav`（5.3KB） | 0.06s 单声道 | **自制程序化生成**（无第三方素材，参数/种子见 `Content/Audio/LICENSES/SC_GeigerClick_SelfMade.txt`） | 噪声脉冲+2.8kHz 阻尼共振、峰值 -3dB；2027-01-01 检索 OGA/Kenney 无明确 CC0 专用盖革咔哒（Kenney 通用点击与 UI 声重样）故自制，可同名替换 CC0 真录音 |
| SFX/SC_ThrowWhoosh | `Content/Audio/SFX/SC_ThrowWhoosh.ogg`（8.5KB） | 0.45s 单声道 | **自制程序化生成**（参数/种子见 `Content/Audio/LICENSES/SC_ThrowableSFX_SelfMade.txt`） | 带通扫频噪声破空、峰值 -3dB；投掷出手、代码音量 0.4 |
| SFX/SC_MolotovBreak | `Content/Audio/SFX/SC_MolotovBreak.ogg`（19.0KB） | 1.40s 单声道 | **自制程序化生成**（同上） | 阻尼正弦玻璃碎片+低通噪声起火呼啸+火星 crackle、峰值 -3dB；尾部火床约 1s 与持续燃烧循环 SC_MolotovBurnLoop 淡入衔接 |
| SFX/SC_PipeBombExplosion | `Content/Audio/SFX/SC_PipeBombExplosion.ogg`（21.2KB） | 1.80s 单声道 | **自制程序化生成**（同上） | 125→34Hz 次低频 thump+低通噪声爆炸主体+碎片 tick、峰值 -2dB；Explosion 类别 70m 可闻 |
| SFX/SC_FlareLaunch | `Content/Audio/SFX/SC_FlareLaunch.ogg`（13.4KB） | 0.90s 单声道 | **自制程序化生成**（`Tools/generate_flare_sfx.py`，参数见 `Content/Audio/LICENSES/SC_FlareSFX_SelfMade.txt`） | 发射砰（170→55Hz）+升空呼啸上扫、峰值 -3dB；Combat 类别、代码音量 0.9 |
| SFX/SC_FlareDeploy | `Content/Audio/SFX/SC_FlareDeploy.ogg`（16.6KB） | 1.20s 单声道 | **自制程序化生成**（同上） | 开伞噗+伞衣扑动+镁光嘶声渐入、峰值 -3dB；Combat 类别、代码音量 0.8；燃烧循环/熄灭音已接 |
| SFX/SC_FlareExtinguish | `Content/Audio/SFX/SC_FlareExtinguish.ogg`（20.4KB） | 1.50s 单声道 | **自制程序化生成**（`Tools/generate_water_flare_sfx.py`，参数见 `Content/Audio/LICENSES/SC_WaterFlareSFX_SelfMade.txt`） | 镁光嘶嘶衰减+余烬噼啪；Combat 类别、代码音量 0.7，战斗组件绑 OnFlareExtinguished 播放 |
| SFX/SC_WaterSplash | `Content/Audio/SFX/SC_WaterSplash.ogg`（12.5KB） | 0.80s 单声道 | **自制程序化生成**（同上） | 入水扑通+水花；Water 类别、浅 0.6/深 0.85，主角只绑一个水域实例播放 |
| SFX/SC_WaterWade | `Content/Audio/SFX/SC_WaterWade.ogg`（9.8KB） | 0.60s 单声道 | **自制程序化生成**（同上） | 涉水划水短声；Water 类别、浅 0.35/深 0.5 |
| Ambient/SC_NoiseDecoyRingLoop | `Content/Audio/Ambient/SC_NoiseDecoyRingLoop.ogg`（43.7KB） | 3.0s 单声道循环 | **自制程序化生成**（`Tools/generate_bell_sfx.py`，参数见 `Content/Audio/LICENSES/SC_BellSFX_SelfMade.txt`） | 锈铃罐双铃 11 击/秒+碎玻璃+齿轮底噪无缝循环、RMS -18dBFS；罐子自带组件播（最近 2 罐/热降级 1 罐/40m 停播），Catalog 槽供预加载 |
| SFX/SC_NoiseDecoyClatter | `Content/Audio/SFX/SC_NoiseDecoyClatter.ogg`（12.9KB） | 0.85s 单声道 | **自制程序化生成**（同上） | 铁罐落地哐啷+两次弹跳+碎玻璃、峰值 -3dB；Generic 类别、代码音量 0.9 |
| SFX/SC_WatchtowerAlarmBell | `Content/Audio/SFX/SC_WatchtowerAlarmBell.ogg`（20.6KB） | 4.6s 单声道 | **自制程序化生成**（同上） | 锈警钟三声非谐泛音列、峰值 -3dB；Alarm 类别 90m 可闻、每塔 4s 节流、代码音量 0.95 |
| UI/SC_UIClick | `Content/Audio/UI/SC_UIClick.ogg`（4.7KB） | 0.10s 单声道 | Kenney Interface Sounds https://kenney.nl/assets/interface-sounds | 取 `click_001.ogg` |
| UI/SC_UIConfirm | `Content/Audio/UI/SC_UIConfirm.ogg`（5.3KB） | 0.29s 单声道 | 同上 | 取 `confirmation_001.ogg` |
| UI/SC_UIError | `Content/Audio/UI/SC_UIError.ogg`（6.0KB） | 0.16s 单声道 | 同上 | 取 `error_001.ogg` |

### 9.2 下载过程如实记录

- Kenney 官网 4 包（Interface Sounds / Impact Sounds / RPG Audio / UI Audio）走官网页面 `data-download-id` → `https://kenney.nl/download-link/<id>` 官方签名链接下载成功；UI Audio 包最终未取用（Interface Sounds 已覆盖 UI 三槽），其 License 未落盘。
- Kenney 无环境循环包（风/雨/篝火），环境槽当时 5 个、改走 OpenGameArt 逐件核 CC0 后下载（现环境循环 8 槽，新增发电机循环为 OGA CC0 加工、燃烧瓶燃烧循环与锈铃罐铃声循环为自制）；另下过「Fire Crackling」AntumDeluge（CC0，2.87s 太短）未取用，篝火改用 29.3s 的 PagDev 版。
- Openverse API 查询返回 429 后停用该源，未再请求；freesound 未使用（逐件核 CC0 成本高，OGA 已覆盖）。
- 未覆盖槽位：**无**，Catalog 26 槽全有文件（盖革+投掷三槽+照明弹三槽+涉水两槽+铃声/哐啷/警钟三槽为自制，非下载；照明弹燃烧循环为非 Catalog 循环资产另计）。质量保留项：DustStorm 为加工风声非实录、WindDay/WindNight 循环约 11s 仍可能听出周期、PlayerHurt 为男性闷哼——均为可同名替换的占位级取舍，已在 9.1 标注。

### 9.3 导入说明

`Tools/EditorScripts/import_audio_assets.py`：在装 UE 5.5 的电脑上把 `Content/Audio/` 的 wav/ogg 批量导入为与 Catalog 路径一致的 SoundWave 资产（`/Game/Audio/Ambient/SC_WindDay` 等；Catalog 是 `TSoftObjectPtr<USoundBase>`，SoundWave 可直接解析，SC_ 只是约定前缀）。**本机无 UE，脚本只通过语法验证与无 unreal 干跑（当时计划 13 个、Catalog 缺失 0），未在编辑器实跑；不要据此声称已导入。**投掷三件、燃烧瓶燃烧循环、照明弹三件、涉水两件与铃声/哐啷/警钟三件已补进脚本 CATALOG 表定版（循环件 `Ambient/` 开 Looping、压缩质量 40），计划总数 26（Catalog 25 + 非 Catalog 照明弹燃烧循环 1）。

- **用法**：Output Log 的 Python 输入框执行 `exec(open(r"<工程路径>/Tools/EditorScripts/import_audio_assets.py", encoding="utf-8").read())`；首次建议先改脚本顶部 `DRY_RUN=True` 看计划。
- **幂等**：已存在默认跳过导入、不覆盖手改资产，但仍补后处理；重导改 `FORCE_REIMPORT=True`。表外新增 wav/ogg 按相对路径自动映射（`Ambient/` 下默认开 Looping），`LICENSES/` 不扫。
- **后处理**：环境循环 8 件（含发电机/燃烧瓶燃烧循环/锈铃罐铃声循环）+ 非 Catalog 照明弹燃烧循环开 `Looping`、一次性关；压缩质量环境 40 / 战斗·采集 50 / 受伤·UI·盖革 70（Vorbis，手机预算）；不设 Attenuation（距离衰减由 LDAudioManager 计算，双衰减过头）。
- **导入确认后**：把 `Content/Audio/` 下源 .ogg 与 `LICENSES/` 挪到工程外（如 `<工程>/ArtSource/Audio/`）再打包，避免包体虚胖；挪走后脚本扫不到、不会重复导入。

---

## 10. 网格 LOD/HLOD/碰撞装配脚本（2026-12-31 追加）

`Tools/EditorScripts/setup_mesh_lods.py`（`run_all_setup.py` 第 4 步，导入后、蓝图/关卡前）：遍历四个导入根（`/Game/Characters/Imported`、`/Game/Infected/Imported`、`/Game/Weapons/Imported`、`/Game/Environment/Imported`）下 StaticMesh，把第 8 节导入后处理只设 LodGroup 的粗放 LOD 升级为显式分档 LOD 链。**本机无 UE，脚本只通过 py_compile、无 unreal 干跑与假 unreal 桩测试（幂等/手调漂移跳过/空目录报错），未在编辑器实跑、未编译、无 APK；不要据此声称 LOD 已生成。**

- **分档（默认均衡档 1920×864~2218×1024 口径）**：small 小件/武器 2 级（减面 100%/45%，ScreenSize 1.0/0.12，建议裁剪 35m，光照贴图 64，盒体碰撞）；medium 中件 3 级（100%/55%/28%，1.0/0.35/0.12，70m，128，凸包 2 hull/24 顶点）；large 大件/载具 3 级（100%/50%/22%，1.0/0.30/0.10，120m，256，凸包 4 hull/32 顶点，HLOD 候选）；building 建筑/街道 4 级（100%/60%/35%/18%，1.0/0.45/0.22/0.08，180m、地面街道不裁剪/地标 250m，256，盒体，HLOD 候选）。极致档（原生 2772×1280、4K、阴影 4096、Lumen 实验）共用同一资产链、不另建变体，同一 ScreenSize 比例下保真更高，接受掉帧发烫。
- **Nanite/碰撞/贴图**：Nanite 资产侧明确关并读回（全档默认关，ini 层已关）；已有简单碰撞保留、没有才自动加盒/凸包，复杂碰撞关（`CTF_USE_SIMPLE_AS_COMPLEX`）；同根 Texture2D 系统化纹理组（Character/Weapon/World）、压缩（TC_DEFAULT/Normal→TC_NORMALMAP/粗糙度 AO→TC_MASKS 关 sRGB）、上限默认 2048（已有 >2K 保留列清单，4K 只极致档开关给主角/武器）；ASTC 靠打包 `-cookflavor=ASTC`，脚本打印核对清单。
- **幂等/手调保护**：metadata managed 标记 + 规格哈希，重跑不重生成；managed 后读回漂移、已有显式 LOD/Nanite 开/复杂碰撞/自定义 lod_group 等疑似手调跳过不覆盖并列清单（明确保护可加 metadata `LD_MeshLOD_HandTuned=1` 或脚本 `HAND_TUNED_PATHS`）；导入根缺失、全批无 StaticMesh、核心 LOD API 缺失整批 `ok=False` 报错。裁剪/阴影/HLOD 建议值写 metadata（`LD_CullDistanceCm` 等），关卡侧写组件/建 HLOD Layer 仍是手动项，脚本不冒充已在关卡生效。
- **用法**：Output Log 的 Python 输入框执行 `exec(open(r"<工程路径>/Tools/EditorScripts/setup_mesh_lods.py", encoding="utf-8").read())`；首次建议改脚本顶部 `LIMIT=10` 小批试跑并抽查建筑/废车/武器 LOD 预览与碰撞，再全量（452 件静态网格首次重建 LOD 可能耗时一阵）。

---

## 11. 自制物品图标（2026-12-31 追加，图标线）

背包/物品栏正式图标：**全部自制、无第三方素材、无授权问题**。由 `Tools/generate_item_icons.py`（系统 python3 + PIL，非 UE 编辑器 Python）本地程序化绘制：末世灰黄低饱和、深褐描边、简单可辨识剪影，不用鲜艳网游色；256×256、透明底 PNG，落盘 `Content/UI/Icons/T_Icon_<ItemId>.png`。ItemId 与 `Source/LastDawn/Systems/LDItemTypes.cpp` 内置默认表逐字一致（87 件；2026-12-31 补护甲 6 + CropSeed/RawMeat/Hide/Bone/Feather 共 11 件，2027-01-01 补 RawFish/CookedFish 钓鱼 2 件、AntiInfectionSerum/DisinfectantBandage 抗感染 2 件、HerbTea/HeartyStew/FishSoup 餐食 3 件、OldCoin 旧世币 1 件与 AntiRadPill/HazmatSuit 防辐射 2 件、GasCan 汽油桶 1 件、2027-01-01 v17 集成批补武器配件 10 件、2027-01-01 投掷物集成批补 Molotov/PipeBomb 2 件、畜牧/照明弹集成批补 Egg/SheepMilk/Flare 3 件、狙击线补 SniperRifle/Ammo_762 2 件、伤势集成批补 SimpleSplint 1 件、弓物品登记批补 WoodenBow 1 件、蛋奶烹饪批补 RoastedEgg 1 件、酸雨/搜刮刷新/犬装备集成批补 DogCollar/DogScoutCollar/DogSaddlebag/DogReinforcedSaddlebag/DogHideVest/DogScrapVest 犬装备 6 件、2027-01-01 发酵酿造批补 FermentedBrew 营地发酵酿 1 件、2027-01-01 涂层集成批补 VenomCoating/IncendiaryCoating/ParalyzingCoating 弹药涂层 3 件、2027-01-01 电子元件批补 ElectronicParts 电子元件 1 件、2027-01-01 晾晒架批补 DriedMeat/DriedFish 肉干/鱼干 2 件、2027-01-01 三系统集成批补 Fertilizer/Honey/Beeswax 有机肥/蜂蜜/蜂蜡 3 件、2027-01-01 烛台/鞣皮架集成批补 Leather 皮革 1 件、2027-01-01 皮革护甲批补 LeatherCap/LeatherJacket/LeatherPants 皮帽/皮夹克/皮裤 3 件、2027-01-01 风机/土窑/熏肉架集成批补 Charcoal/SmokedMeat 木炭/熏肉 2 件、2027-01-01 织布机集成批补 Cloth 布料 1 件、2027-01-01 捕鱼笼/制盐盘/储水罐集成批补 Salt 盐 1 件；此后多批续补，2027-01-02 蒸馏器批同步现行口径 **110 件**，含桑叶 MulberryLeaf、丝绸内衬皮甲 3 件、迷彩布/染色丝绸/迷彩外套 3 件、迷彩帽/迷彩裤 2 件、烈酒 Spirits 1 件，三处清单对齐）。

| ItemId | 中文名 | 文件 | 剪影 |
|---|---|---|---|
| Wood | 木材 | `Content/UI/Icons/T_Icon_Wood.png` | 双原木（年轮端面） |
| Stone | 石头 | `Content/UI/Icons/T_Icon_Stone.png` | 多面石块 |
| Scrap | 废铁 | `Content/UI/Icons/T_Icon_Scrap.png` | 锈齿轮 |
| Fiber | 纤维 | `Content/UI/Icons/T_Icon_Fiber.png` | 捆扎纤维束 |
| Herb | 草药 | `Content/UI/Icons/T_Icon_Herb.png` | 灰绿草药枝 |
| Plank | 木板 | `Content/UI/Icons/T_Icon_Plank.png` | 双木板（木纹+钉） |
| DirtyWater | 浑水 | `Content/UI/Icons/T_Icon_DirtyWater.png` | 土黄浑水瓶（沉淀） |
| Ammo_Arrow | 箭矢 | `Content/UI/Icons/T_Icon_Ammo_Arrow.png` | 斜置箭矢 |
| Ammo_9mm | 9mm子弹 | `Content/UI/Icons/T_Icon_Ammo_9mm.png` | 双短手枪弹 |
| Ammo_556 | 5.56子弹 | `Content/UI/Icons/T_Icon_Ammo_556.png` | 双长步枪弹 |
| Ammo_12g | 12号霰弹 | `Content/UI/Icons/T_Icon_Ammo_12g.png` | 双暗红霰弹壳 |
| Food | 食料 | `Content/UI/Icons/T_Icon_Food.png` | 锈罐头 |
| CookedFood | 烤食 | `Content/UI/Icons/T_Icon_CookedFood.png` | 带骨烤肉 |
| CleanWater | 净水 | `Content/UI/Icons/T_Icon_CleanWater.png` | 灰蓝净水瓶（水滴标） |
| Bandage | 绷带 | `Content/UI/Icons/T_Icon_Bandage.png` | 绷带卷（暗红十字） |
| StoneAxe | 石斧 | `Content/UI/Icons/T_Icon_StoneAxe.png` | 石刃斧（绑绳） |
| WoodenClub | 木棍 | `Content/UI/Icons/T_Icon_WoodenClub.png` | 木棍（缠绳握把） |
| Torch | 火把 | `Content/UI/Icons/T_Icon_Torch.png` | 火把（锈橙焰） |
| ClothCap | 布帽 | `Content/UI/Icons/T_Icon_ClothCap.png` | 布帽（帽檐+护耳片） |
| ClothJacket | 布夹克 | `Content/UI/Icons/T_Icon_ClothJacket.png` | 布夹克（门襟+口袋） |
| ClothPants | 布长裤 | `Content/UI/Icons/T_Icon_ClothPants.png` | 布长裤（兽皮补丁） |
| ScrapHelmet | 废铁头盔 | `Content/UI/Icons/T_Icon_ScrapHelmet.png` | 金属盔（眼缝+铆钉+锈斑） |
| ScrapChestplate | 废铁胸甲 | `Content/UI/Icons/T_Icon_ScrapChestplate.png` | 胸甲（兽皮肩带+加固条） |
| ScrapLeggings | 废铁护腿 | `Content/UI/Icons/T_Icon_ScrapLeggings.png` | 双腿甲（膝盖片+绑带） |
| LeatherCap | 皮帽 | `Content/UI/Icons/T_Icon_LeatherCap.png` | 皮帽（帽檐缝线+护耳片） |
| LeatherJacket | 皮夹克 | `Content/UI/Icons/T_Icon_LeatherJacket.png` | 皮夹克（加厚胸片+拉链门襟+缝线下摆） |
| LeatherPants | 皮裤 | `Content/UI/Icons/T_Icon_LeatherPants.png` | 皮裤（膝盖加固片+缝线） |
| CropSeed | 作物种子 | `Content/UI/Icons/T_Icon_CropSeed.png` | 种袋（露种+小芽） |
| RawMeat | 生肉 | `Content/UI/Icons/T_Icon_RawMeat.png` | 暗红肉块（脂肪纹，无骨） |
| Hide | 兽皮 | `Content/UI/Icons/T_Icon_Hide.png` | 展开兽皮（浅色内面） |
| Bone | 兽骨 | `Content/UI/Icons/T_Icon_Bone.png` | 斜置长骨 |
| Feather | 羽毛 | `Content/UI/Icons/T_Icon_Feather.png` | 羽毛（羽轴+羽纹） |
| RawFish | 生鱼 | `Content/UI/Icons/T_Icon_RawFish.png` | 灰青鱼身（鳞纹+水纹） |
| CookedFish | 烤鱼 | `Content/UI/Icons/T_Icon_CookedFish.png` | 焦黄烤鱼（烤痕+木签+火苗） |
| AntiInfectionSerum | 抗感染药剂 | `Content/UI/Icons/T_Icon_AntiInfectionSerum.png` | 灰绿药液小瓶（压盖+标签十字）+注射器 |
| DisinfectantBandage | 消毒绷带 | `Content/UI/Icons/T_Icon_DisinfectantBandage.png` | 密封纱布包（锯齿撕口+灰绿消毒带+十字+叶标） |
| HerbTea | 草药茶 | `Content/UI/Icons/T_Icon_HerbTea.png` | 掉瓷搪瓷杯（灰绿茶汤+草药叶+热气） |
| HeartyStew | 营地炖肉 | `Content/UI/Icons/T_Icon_HeartyStew.png` | 铁锅炖汤（肉块/土豆/香草+木勺+热气） |
| FishSoup | 鱼汤 | `Content/UI/Icons/T_Icon_FishSoup.png` | 浅口陶碗（奶灰汤面+整鱼浮面+热气） |
| OldCoin | 旧世币 | `Content/UI/Icons/T_Icon_OldCoin.png` | 叠放暗黄铜旧币（方孔+齿纹边+磨损锈斑） |
| AntiRadPill | 抗辐射片 | `Content/UI/Icons/T_Icon_AntiRadPill.png` | 铝塑泡罩板（2×3 圆药片+三叶标纸签） |
| HazmatSuit | 防辐射服 | `Content/UI/Icons/T_Icon_HazmatSuit.png` | 连体密封服（头罩面窗+三叶标胸贴） |
| GasCan | 汽油桶 | `Content/UI/Icons/T_Icon_GasCan.png` | 橄榄灰铁皮油桶（提手+桶盖+X 形加强筋+锈斑） |
| RedDotSight | 红点瞄具 | `Content/UI/Icons/T_Icon_RedDotSight.png` | 镜筒环+灰蓝镜片+暗红红点 |
| Scope4x | 4倍镜 | `Content/UI/Icons/T_Icon_Scope4x.png` | 长镜身+物镜/目镜+调节钮 |
| Suppressor | 消音器 | `Content/UI/Icons/T_Icon_Suppressor.png` | 节段筒身+出气口+锈斑 |
| Compensator | 制退器 | `Content/UI/Icons/T_Icon_Compensator.png` | 枪口件+上泄气槽 |
| ExtendedMag | 扩容弹匣 | `Content/UI/Icons/T_Icon_ExtendedMag.png` | 长弯弹匣+底盖 |
| QuickMag | 快速弹匣 | `Content/UI/Icons/T_Icon_QuickMag.png` | 短弹匣+拉环带 |
| DrumMag | 弹鼓 | `Content/UI/Icons/T_Icon_DrumMag.png` | 圆盘弹鼓+轴心铆钉 |
| VerticalGrip | 垂直握把 | `Content/UI/Icons/T_Icon_VerticalGrip.png` | 导轨座+握把身 |
| LaserSight | 激光指示器 | `Content/UI/Icons/T_Icon_LaserSight.png` | 盒身+发射口+暗红激光束 |
| GripWrap | 防滑缠带 | `Content/UI/Icons/T_Icon_GripWrap.png` | 斜缠纹握柄+带尾 |
| Molotov | 燃烧瓶 | `Content/UI/Icons/T_Icon_Molotov.png` | 脏琥珀绿瓶+灰布芯橙火苗 |
| PipeBomb | 土制手雷 | `Content/UI/Icons/T_Icon_PipeBomb.png` | 锈铁横管+深铁端盖+引线火星 |
| Egg | 鸡蛋 | `Content/UI/Icons/T_Icon_Egg.png` | 草窝上两枚米白蛋 |
| SheepMilk | 羊奶 | `Content/UI/Icons/T_Icon_SheepMilk.png` | 陶罐+奶白液面+木塞 |
| Flare | 照明弹 | `Content/UI/Icons/T_Icon_Flare.png` | 暗红弹筒斜置+黄铜底座+星芒 |
| WoodenBow | 木弓 | `Content/UI/Icons/T_Icon_WoodenBow.png` | 右凸弓身弧+直弦+横搭箭矢（纤维缠握） |
| RoastedEgg | 烤蛋 | `Content/UI/Icons/T_Icon_RoastedEgg.png` | 裂壳杯托蛋白+琥珀蛋黄（壳盖碎片+热气） |
| ElectronicParts | 电子元件 | `Content/UI/Icons/T_Icon_ElectronicParts.png` | 灰橄榄电路板（黄铜走线/焊点+中央芯片+电容） |

- **接线约定**：导入后资产 `/Game/UI/Icons/T_Icon_<ItemId>`；`FLDItemDef::Icon` 软引用内置默认表已按约定预填，外部 DataTable 行留空时 UI 侧 `LDItems::ResolveIcon(ItemId, Table)` 回退约定路径，资产未导入返回 nullptr 回退分类色块。背包格子图标（色块上方叠 UImage）与快捷栏 `FLDHotbarSlotData::Icon` 赋值统一走 `ResolveIcon`，已接线（HUD 绑背包委托事件驱动回刷、点选/拖拽落 `SelectHotbar`/`SwapHotbarBindings`）。
- **导入**：`Tools/EditorScripts/import_item_icons.py`（`run_all_setup.py` 第 3 步，音频导入后、蓝图前；也可单独跑）在装 UE 5.5 的电脑上批量导入为 Texture2D（sRGB、TEXTUREGROUP_UI、关 Mipmap、上限 256；ASTC 靠打包 `-cookflavor=ASTC`）。**幂等**：已存在默认跳过、只补后处理，重绘后 `FORCE_REIMPORT=True` 刷新；**任一 PNG 缺失整批报错中止**、不导入任何一件。用法：Output Log 的 Python 输入框执行 `exec(open(r"<工程路径>/Tools/EditorScripts/import_item_icons.py", encoding="utf-8").read())`，首次建议先改脚本顶部 `DRY_RUN=True` 看计划。
- **重绘**：改 `Tools/generate_item_icons.py` 画法后系统环境重跑覆盖 PNG，再以 `FORCE_REIMPORT=True` 重导；新增物品三处同步（`LDItemTypes.cpp`、生成器 `DRAWERS`、导入脚本 `CATALOG`）。
- **如实标注**：PNG 已在本机生成并校验（87 件、256×256 RGBA、透明底）；导入脚本只通过语法验证与无 unreal 干跑（计划 87 件、缺失整批报错已实测），**未在 UE 编辑器实跑、相关 C++ 未编译验证**，不要据此声称图标已进游戏。导入确认后 PNG 源文件可挪到工程外（如 `<工程>/ArtSource/UI/Icons/`）防包体虚胖，挪走后导入脚本会整批报缺失、不会重复导入。

---

## 12. 野生动物正式网格（2026-12-31 追加，狩猎线）

`Source/LastDawn/World/LDWildlifeAnimal` 五物种（野兔/野鸡/鹿/山羊/野猪）此前只有引擎 Cube 占位盒（物种毛色），Content 里无任何动物网格。本批真下载 **Kenney Cube Pets** 五物种骨骼网格落盘，C++ 按物种软引用加载、包围盒归一化缩放贴地，加载失败回退占位盒。

- **来源**：https://kenney.nl/assets/cube-pets （官网页标注 CC0 License、Animated；走官网下载流程 `data-download-id` → `https://kenney.nl/download-link/<id>` 官方签名链接，整包 zip 10,162,702 字节）
- **许可**：**CC0 1.0**（包内 `License.txt` 原件已落盘，标题 Cube Pets (3.0)、Creation date 21-12-2026，正文 Creative Commons Zero）
- **本地**：`Content/_ThirdParty/Kenney_CubePets/`（7 文件，2,829,470 字节 ≈ 2.70MB；只留五物种 FBX + 共用 `Textures/colormap.png` + License.txt，GLB/OBJ 重复格式与预览图未保留，需要时按上址重下整包）
- **校验**：5 个 FBX 文件头均为 `Kaydara FBX Binary`；FBX 内含动画名 `idle/walk/run/eat/jump/sleep/static`（strings 实测）；材质引用 `Textures\colormap.png` 已随包落盘。未在 UE 编辑器内导入验证（本机无 UE）。

| 物种（ELDWildlifeSpecies） | 落盘文件 | 大小 | 导入后资产（软引用约定） | 归一化目标身高 |
|---|---|---|---|---|
| Rabbit 野兔 | `Models/FBX format/animal-bunny.fbx` | 578,496 B | `/Game/Wildlife/Imported/Kenney_CubePets/Models/FBX_format/animal_bunny` | 40cm（PlaceholderSize.Z） |
| Chicken 野鸡 | `Models/FBX format/animal-chick.fbx` | 492,880 B | `.../animal_chick` | 50cm |
| Deer 鹿 | `Models/FBX format/animal-deer.fbx` | 589,424 B | `.../animal_deer` | 130cm |
| Goat 山羊 | `Models/FBX format/animal-goat.fbx` | 573,344 B | `.../animal_goat` | 105cm |
| Boar 野猪 | `Models/FBX format/animal-hog.fbx` | 584,272 B | `.../animal_hog` | 95cm |

- **接线**：`FLDWildlifeSpeciesProfile.SpeciesMesh`（TSoftObjectPtr<USkeletalMesh>）由 `DefaultProfileFor` 按上表预填；`ApplySpeciesMesh` 在 BeginPlay/SetSpecies/ResetForPool 时 LoadSynchronous（同物种池复用跳过重载），按导入包围盒 Z 高缩放至目标身高（`MeshTargetHeight` 可覆写，0=占位盒高）、脚底贴胶囊底、投阴影；资产未导入时打 Warning 并回退物种毛色占位盒。蓝图子类自带 Mesh 网格时不覆盖。导入走 `import_cc0_assets.py` 新增 `Kenney_CubePets` 规则（类别 Wildlife，骨骼分类已登记，干跑计划 5 件路径与 C++ 软引用逐字一致）；改导入目标路径必须同步改 C++ `SpeciesMeshRef`。
- **如实标注（风格与动画）**：Cube Pets 是方块萌系风格，与 Quaternius 幸存者/僵尸的低模写实感有差距，导入后须按第 1 节压饱和+灰黄罩色；它是当前能真下载到的唯一五物种齐全 CC0 骨骼动物包，先顶替占位盒。**动画已接线（单节点尝试+程序化兜底，2027-01-01）**：C++ 按速度选 idle/walk/run 槽位，以约定候选路径（网格同目录 `animal_<物种>_<状态>` 等，见 LDWildlifeAnimal.cpp ResolveAnimSequence 注释）尝试加载 AnimSequence 单节点播放，校验骨骼一致、载不到静默回退；FBX 内 idle/walk/run 动画导入后生成的资产名仍须在编辑器核对，核对前默认走程序化兜底（身体起伏/前倾/侧倾/呼吸/低头，距离门控视觉 Tick，远距零计算），不要声称真骨骼动画已在真机播出。
- **Quaternius 备选（本批未下到）**：Ultimate Animated Animal Pack（https://quaternius.com/packs/ultimateanimatedanimals.html ，官网页标注 CC0，含 Deer/Stag）与 Farm Animal Pack（https://quaternius.com/packs/farmanimal.html ，官网页标注 CC0，含 Pig/Sheep）风格更配本作，但两包下载走作者 Google Drive 文件夹，本批逐文件下载全部返回 Drive「Quota exceeded」（热门文件配额超限，换 uc/docs/usercontent 端点与 cookie 会话均同），未拿到文件、未混入任何镜像站副本。配额恢复后可重试：Ultimate 文件夹 `1uJ3N5HfB7jKTseJUNQr3N4YaN0UuEtHk`（Deer.fbx id `1whdcRdRvBlIjE_ALhQqMnmby9LMyVmYx`）、Farm 文件夹 `1is1ax2V0mIEDS7BbbzBV_x2Pabya1dVJ`（Pig.fbx id `1rdiu2AJFEbH4-n32jjOpnMKYorhpxR0G`、Sheep.fbx id `1SejVZugDFeAtIn16d_QhsvcJhBJEbKB5`）；下到后核包内 License.txt 为 CC0 再替换对应物种软引用（鹿=Deer、野猪=Pig 须材质压暗、山羊=Sheep 近似），兔/鸡 Quaternius 无对应物种、仍用 Kenney。注：Quaternius 2026-08 后部分新包改自有许可（QAL），逐包以官网页+包内 License 为准，本节两包官网页当前仍标注 CC0。
- **OpenGameArt**：本批未取用（逐件核 CC0 成本高且搜索未定位到五物种齐全的明确 CC0 骨骼包），不拿授权不清的凑数。

## 13. 伙伴犬正式网格（2027-01-01 追加，伙伴犬线）

`Source/LastDawn/World/LDCompanionDog` 此前只有黄褐毛色占位盒（身+头两盒），注释误记「Cube Pets 包内无狗模型」——实为第 12 节落盘时只抽了野生动物五物种、把狗丢在整包里。本批重新走官网下载流程取回整包并补入狗 FBX，C++ 软引用路径不变、导入后自动生效。

- **来源**：https://kenney.nl/assets/cube-pets （官网页标注 CC0 License、45 assets、Animated、Last update 3.0 December 21, 2026；走官网下载流程 `data-download-id` → `https://kenney.nl/download-link/<id>` 官方签名链接，整包 zip 10,162,702 字节，与第 12 节记录逐字一致；只抽狗 FBX，GLB/OBJ 重复格式与预览图未保留）
- **许可**：**CC0 1.0**（包内 `License.txt` 与已落盘原件 SHA-256 逐字一致 `8ac9758c…`，正文 Creative Commons Zero；来源记录另存 `Content/_ThirdParty/Kenney_CubePets/SOURCE-companion-dog.md`）
- **落盘**：`Content/_ThirdParty/Kenney_CubePets/Models/FBX format/animal-dog.fbx`（634,176 字节，SHA-256 `d48c13313bbdb6a40561a9baf8b8d08b964f62a6826f72fc0e589c5bf66f0021`）；材质引用 `Textures\colormap.png` 已随五物种落盘且与整包内同名文件 SHA-256 一致，无需重复落盘。Kenney_CubePets 目录现 9 文件。
- **校验**：文件头 `Kaydara FBX Binary`；FBX 内含动画名 idle/walk/run/eat/jump/sleep/static/lie-down/get-up/sniff/head-tilt 等（strings 实测）；未在 UE 编辑器内导入验证（本机无 UE）。
- **接线**：`ALDCompanionDog::DogMesh` 默认软引用 `/Game/Wildlife/Imported/Kenney_CubePets/Models/FBX_format/animal_dog`（与野生动物同目录同规则）；`ApplyDogMesh` 在 BeginPlay 时 LoadSynchronous，按导入包围盒 Z 高归一化至 `MeshTargetHeight` 70cm、脚底贴胶囊底、投阴影；资产未导入时打 Warning 并回退毛色占位盒。蓝图子类自带 Mesh 网格时不覆盖。导入走 `import_cc0_assets.py` 既有 `Kenney_CubePets` 规则（类别 Wildlife，`classify_skeletal` 的 animal- 前缀已覆盖 animal-dog，登记注释已补）；改导入目标路径必须同步改 C++ `DogMeshRef`。
- **动画（单节点尝试+程序化兜底，与野生动物同范式）**：C++ 按平滑速度选 idle/walk/run 槽位（Run 门槛约 460cm/s 带迟滞，播放速率随速度缩放防滑步），以约定候选路径（网格同目录 `animal_dog_<状态>` 等，见 LDCompanionDog.cpp ResolveAnimSequence 注释）尝试加载 AnimSequence 单节点播放，校验骨骼一致、载不到静默回退；真动画在播时程序化起伏淡出、Mesh Tick 只在有动画时开（蓝图 AnimBP 只受休眠/隐藏门控）；未收服/倒地侧卧停单节点。FBX 内动画导入后生成的资产名仍须在编辑器核对，核对前默认走程序化兜底，不要声称真骨骼动画已在真机播出。
- **如实标注（风格）**：与第 12 节同，Cube Pets 方块萌系与 Quaternius 低模写实感有差距，导入后须按第 1 节压饱和+灰黄罩色；它是当前能真下载到的明确 CC0 带骨骼动画狗模型，先顶替占位盒。备选核查（本批未取用）：Quaternius 哈士奇（CC0 但静态 GLB 无骨骼动画，且原包下载配额问题见第 12 节）；Sketchfab/itch.io 上多件 CC0 或免费狗模型或需登录下载、或许可为自定义免费条款（非 CC0/MIT/Apache）、或面数过高（7 万面级，不合手机均衡档），均未取用，不拿授权不清的凑数。

## 14. 摩托车正式网格（2027-01-01 追加，摩托网格线）

`Source/LastDawn/World/LDMotorcycle` 此前只有基础形拼装占位（非白膜），正式网格软引用约定路径 `/Game/Vehicles/Imported/Motorcycle/SM_Motorcycle` 待素材。本批先核工程内既有载具：Quaternius 载具 6 辆与 Kenney Car Kit 全为汽车/卡车，无摩托/机车网格，故从明确 CC0 来源真下载一辆低模摩托补齐。

- **来源**：「Cartoony Purple Motorcycle」by AliceCassie，Poly Pizza https://poly.pizza/m/j20srJUjpB （模型页标注 Public Domain (CC0)、OBJ/GLTF format；页内数据 `"Licence":"CC0 1.0"`；下载页内 GLB 直链 https://static.poly.pizza/3ff04d85-dfe6-487c-b01d-5ce92103cf30.glb ，原始下载 91,144 字节，SHA-256 `86219f3bd3c14d50f822def3ce080db11b3d0f45123db5f3b9ace4d7b44a8124`）
- **许可**：**CC0 1.0**（可商用、可改、无需署名；Poly Pizza 不随模型附带 License 文件，落盘目录内 `License.txt` 为本批依据模型页标注整理的说明、非下载原件，`SOURCE-motorcycle.md` 记全出处与修改）
- **落盘**：`Content/_ThirdParty/PolyPizza_Motorcycle/SM_Motorcycle.glb`（91,160 字节，SHA-256 `17f9f62fa0aa91a68a8213b48a38112bbfe2f09fd898e45418bbb7630de4dbfa`，另 License.txt + SOURCE-motorcycle.md，共 3 文件）
- **本批修改（CC0 允许）**：原模型紫色平色材质与末世灰黄调冲突，仅改 GLB JSON 段 3 个材质色/粗糙度并改名（DarkPurple→WastelandDark 深灰褐、LightPurple→WastelandOliveRust 橄榄锈、Yellow→HeadlightAmber 车灯琥珀），BIN 几何段与原始下载逐字节一致（SHA-256 前缀 `0676b7c13bc3d5ae` 两边相同）
- **规格（解析 GLB 实测）**：单网格 3 材质槽、约 1,500 三角面、无贴图（零贴图内存，默认均衡档不涨负载；`setup_mesh_lods.py` 扫描根不含 `/Game/Vehicles`，此面数不需 LOD）；glTF Y 上，包围盒宽 0.208m × 高 0.488m × 长 1.040m，车头朝 glTF -Z（前叉/车把/车灯在 -Z 端，侧面投影核对），原点近地面中心
- **接线**：`ALDMotorcycle::VehicleMesh` 默认软引用路径不变；`ResolveVisual` 在 BeginPlay LoadSynchronous 后按导入包围盒水平最大边归一化车长至 `VehicleMeshTargetLengthCm`（默认 205cm，缩放后车高约 96cm、座面约 80cm，与碰撞盒 190×110、SeatPoint 座高 90 量级对齐）、水平居中、底面贴地，朝向校正走 `VehicleMeshYawOffsetDegrees`（默认 0，预期导入后车头朝 Actor +X，不符在编辑器改 180/±90）；不投阴影、无碰撞（同占位口径，碰撞只认根盒）、无新增 Tick。资产未导入/加载失败打 Warning 并回退基础形占位拼装；蓝图子类自带 Mesh 网格时不覆盖不归一化。导入走 `import_cc0_assets.py` 新增 `PolyPizza_Motorcycle` 规则（类别 Vehicles，干跑计划落 `/Game/Vehicles/Imported/Motorcycle/SM_Motorcycle` 与 C++ 软引用逐字一致）；改导入目标路径必须同步改 C++ 软引用
- **如实标注**：低模卡通造型与 Quaternius 风格有差距，已靠改色压入末世调；备选核查未取用：Mint CC0 摩托多件约 1.9 万三角面带贴图（面数/包体远高于本件，不合均衡档优先口径）。未在 UE 编辑器导入验证（本机无 UE），导入后朝向、座高与骑姿贴合、真机帧率温度均待编辑器/真机核对，不要声称已在真机看到正式网格

---

## 15. 武器正式网格（2027-01-01 追加，武器模型批）

此前武器无正式网格接线：`ALDWeaponBase::InitWeapon` 只认 `ULDWeaponData::Mesh`（DataAsset 待编辑器建、工厂未填），为空即空网格不可见。工程内虽已有 Quaternius 武器 10 件 FBX（第 3 节）与 KayKit 斧/弩配件 glTF（第 2.3 节）落盘，但无代码按武器选网格；且缺弓、狙击枪、石斧（区别于铁斧）、素木棍。本批从明确 CC0 来源真下载 9 件补齐并接线（木棍当时为棒球棍代用品，2027-01-01 14:10 批已换素木棒，见下），状态为**已下载落盘+脚本登记，未在 UE 编辑器导入、未进游戏可见**（本机无 UE）。

| 落盘文件 | 武器 | 来源（作者） | 许可 | 大小 | 三角面 |
|---|---|---|---|---|---|
| `SM_StoneAxe.glb` | 石斧 | Axe Stone（Quaternius）https://poly.pizza/m/XnqO64KhYx | CC0 1.0 | 16,848 B | 236 |
| `SM_WoodenClub.glb` | 木棍 | Post（Quaternius，素木棒近顶缠绳；2027-01-01 14:10 批换源，替原棒球棍代用品）https://poly.pizza/m/jnuIFJsXZJ | CC0 1.0 | 24,828 B | 524 |
| `SM_WoodenBow.glb` | 弓 | Wooden Bow（Quaternius）https://poly.pizza/m/QnpqjLSKFU | CC0 1.0 | 39,108 B | 660 |
| `SM_Arrow.glb` | 箭（投射物） | Arrow（Quaternius）https://poly.pizza/m/Rt48KEPDGt | CC0 1.0 | 16,836 B | 224 |
| `SM_Crossbow.glb` | 弩 | Crossbow（CreativeTrio）https://poly.pizza/m/kHb0kA11oD | CC0 1.0 | 153,756 B | 1,617 |
| `SM_Pistol.glb` | 手枪 | Pistol（Quaternius）https://poly.pizza/m/J3i9KDQ3kt | CC0 1.0 | 53,776 B | 968 |
| `SM_AssaultRifle.glb` | 步枪 | Assault Rifle（Quaternius）https://poly.pizza/m/fpLucho45C | CC0 1.0 | 78,616 B | 1,388 |
| `SM_Shotgun.glb` | 霰弹枪 | Shotgun（Quaternius）https://poly.pizza/m/ZmPTnh7njL | CC0 1.0 | 55,352 B | 978 |
| `SM_SniperRifle.glb` | 狙击枪 | Sniper Rifle（Quaternius）https://poly.pizza/m/ASOMZIErq3 | CC0 1.0 | 76,652 B | 1,382 |

- **落盘**：`Content/_ThirdParty/PolyPizza_Weapons/`（9 件 GLB 共 515,772 B + `License.txt` + `SOURCE-weapons.md`，后者记每件 GLB 直链与出处；License 为本批依据模型页 CC0 标注整理的说明、非下载原件，GLB 未做任何修改）。每件模型页均标注 Public Domain (CC0)、页内数据 `"Licence":"CC0 1.0"`，2027-01-01 逐件核过；CC-BY 件（如 Poly by Google 弓箭）未取。
- **规格（解析 GLB 实测）**：单网格低模 224~1,617 tris/件（手机均衡档克制）；石斧/木棍/弩各带 1 张内嵌小贴图（Atlas/palette），其余平色无贴图；贴图上限沿用导入脚本默认 2048（武器 4K 只极致档开关、默认关）。节点带 x100 缩放、导入后实际尺寸不确定，运行时按导入包围盒最长边归一化到目标长度（石斧 55/木棍 75/弓 140/弩 70/手枪 22/步枪 95/霰弹 100/狙击 120 cm，同摩托归一化口径）；朝向预期长轴朝 Actor +X，须编辑器目视核对，不符在蓝图/目录校正。
- **接线**：新增 `Source/LastDawn/Combat/LDWeaponMeshCatalog.h/.cpp` 按 WeaponId 子串（Sniper/Shotgun/Crossbow/Axe/Club/Bow/Pistol/Rifle）→ 弹药类型 → 武器类型选网格；`ALDWeaponBase::InitWeapon` 最小钩子：`Data->Mesh` 手填优先，为空/加载失败走目录正式网格，再失败回退基础形占位盒（此前为空网格），不崩、不硬依赖。末世色沿用动物罩色 helper `LDAnimalWastelandTint::Apply`（灰黄罩色+压饱和，木质偏暖褐/枪械偏冷灰；母材质无参数时退化/未生效并打路径日志，材质槽换 `M_Wasteland_Master` 实例后自动生效）。导入走 `import_cc0_assets.py` 新增 `PolyPizza_Weapons` 规则（类别 Weapons，干跑计划 9 件落 `/Game/Weapons/Imported/PolyPizza_Weapons/SM_<名>` 与 C++ 软引用逐字一致；脚本计划总数 530、Weapons 59）。
- **没下到/说明**：素木棍已于 2027-01-01 14:10 批清掉待办——同名覆盖换为 Quaternius「Post」素木棒（CC0 逐页核过、524 tris、源长轴 Y、含缠绳原始包围盒约 0.4×3.0×0.4 m，归一化 75 cm 不变、目录规格数值未动），原棒球棍代用品已移除；淘汰记录见 SOURCE-weapons.md。Quaternius 铁丝/锯齿球棒 FBX（已落盘）可作升级款；箭已接线（2027-01-01 箭投射物批）：`LDWeaponMeshCatalog::ResolveArrowSpec()` 给 `ALDProjectile` 专用规格（路径同上导入约定、归一化 70cm、木质暖褐罩色），`Launch` 时按伤害类型 `Arrow` 挂箭网格、毒液/Boss 弹幕（`Spit`）恢复默认外观，池复用互换不残留；加载失败回退默认外观（构造空网格）不崩。注意目录 `Resolve()` 的 `ELDAmmoType::Arrow` 返回弓本体网格、与飞箭规格分开，勿混用。未在 UE 编辑器导入验证（本机无 UE），导入后朝向、握持点贴合、真机帧率温度均待编辑器/真机核对，不要声称已在真机看到正式武器网格。

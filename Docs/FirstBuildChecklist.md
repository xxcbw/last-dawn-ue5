# 《最后曙光 LAST DAWN》首次云构建清单（First Build Checklist）

> 2027-01-01 静态复查生成。复查范围：`.github/workflows/build-android.yml`、
> `Config/` 四份 ini、`LastDawn.uproject`、`Tools/Packaging/`、
> `Docs/BuildHandoff.md`（并对照 `Docs/GitHubActionsBuild.md`、`Docs/Packaging.md`、
> `Tools/EditorScripts/run_all_setup.py`）。
> 本机无显卡、编不了虚幻5，本清单只是静态核对，**不等于已打包、没有 APK**。
> 首次云构建大概率要看日志修错，属预期内，不要慌，也不要把失败当工程作废。

## 一、核对一致的（可以放心）

| 项 | 结论 | 依据 |
|---|---|---|
| UE 版本 | 一致：工程 5.5，云镜像 5.5.4 | `LastDawn.uproject` EngineAssociation=5.5；workflow 镜像 `ghcr.io/epicgames/unreal-engine:dev-slim-5.5.4`；BuildHandoff/Packaging 均写 UE 5.5 |
| arm64-only | 一致 | `Config/DefaultEngine.ini`：`bBuildForArm64=True`、`bBuildForX8664=False`；无 armv7 键（UE5.4+ 已移除） |
| Vulkan 默认 | 一致 | `bSupportsVulkan=True` + `bDetectVulkanByDefault=True` + `bBuildForES31=False`（不回退 GLES） |
| Mobile Forward | 一致 | `r.Mobile.ShadingPath=0`（0=Forward）；烘焙光照 `r.AllowStaticLighting=True`、Lumen 默认关 `r.DynamicGlobalIlluminationMethod=0`（极致档手动实验才开） |
| Nanite 关 | 一致（全档关） | `r.Nanite.ProjectEnabled=False` + `r.Nanite=0`；`DefaultDeviceProfiles.ini` 六个 profile（含极致档）均为 `r.Nanite=0` |
| ASTC | 一致 | workflow 与 `Tools/Packaging/Build-Android.ps1` 打包命令均带 `-cookflavor=ASTC` |
| 安卓工具链版本 | 一致 | workflow 容器内装 JDK17 / SDK34 / build-tools 34.0.0 / NDK r25b（25.1.8937393），与 Packaging.md 第 1 节、BuildHandoff 第 1 节口径相同（build-tools 不升 35.x） |
| 17 步装配顺序 | 一致 | `run_all_setup.py` 头注释、BuildHandoff 第 3 节表格、Packaging.md 当前状态一节，三处 1~17 步顺序相同（2027-01-01 水面材质脚本插为第 13 步、其后顺延，音频 Catalog 现 19 槽）；workflow 以 `UnrealEditor-Cmd -run=pythonscript` 跑同一入口，并以汇总「失败 0 步」为通过判据；`run_setup` 默认开、每次构建都要开（装配产物不回写仓库） |
| Secrets 名 | 一致 | workflow 只读 `GHCR_USERNAME` / `GHCR_TOKEN` 两个，GitHubActionsBuild.md 第 4 节同名同义；缺任一 workflow 直接报错停，不会静默跳过 |
| 默认地图三处一致 | 一致 | `GameDefaultMap`/`EditorStartupMap` 均指 `/Game/Maps/L_Main.L_Main`，`DefaultGame.ini` 有 `+MapsToCook=/Game/Maps/L_Main`；`GlobalDefaultGameMode=/Script/LastDawn.LDGameMode` |
| 画质三档口径 | 一致 | 默认均衡档约 1920×864~2218×1024 动态、阴影 2048、目标 60 帧不烫；极致档原生 2772×1280、阴影 4096、Lumen 实验、只手动进（DeviceProfiles 的 High=均衡封顶，不是极致，旗舰机自动选也不会默认极致） |
| 工程预检 | 本次实跑通过 | `python3 Tools/Packaging/preflight_project.py`：PASS 69 / WARN 13 / FAIL 0。WARN 均为【待装配生成】（.uasset/.umap 靠 15 步生成）/【待现场处理】（正式签名、安卓图标安装）/【注意】（两个素材包无 License 文件），无 FAIL |

## 二、待修清单（发现不一致，只记录、本次未改其他文件）

按影响排序；标「构建前建议修」的会影响首次构建或误导排错，其余是文档口径漂移，
可在首次构建排错时顺手同步，不要为改文档单独重推一轮分片。

1. **【已修·集成批，未实跑验证】TargetSDK 35 与 workflow 只装 android-34 平台**
   已修：workflow sdkmanager 补装 `platforms;android-35`（保留 android-34，
   build-tools 仍 34.0.0）；首次构建仍须看 Gradle 日志确认。原记录：
   `Config/DefaultEngine.ini` 写 `TargetSDKVersion=35`，但 workflow 容器内
   sdkmanager 只装 `platforms;android-34`（与 Packaging.md「SDK 34」口径一致）。
   UE/Gradle 若按 TargetSDK 找 android-35 平台会打包失败。未在 UE 环境验证，
   两种修法二选一：workflow 补装 `platforms;android-35`，或把 TargetSDK 降回 34
   （上架前再按商店要求抬）。首次构建若在 Gradle 阶段报 SDK 平台缺失，先查这条。
2. **【已修·集成批，未实跑验证】workflow 没跑安卓图标/启动图安装步**
   已修：workflow 容器内装配后、打包前跑 `Install-AndroidBranding.py`
   （缺 Pillow 先尝试 pip 安装）；**失败不挡构建**，只 WARN 标注并继续
   打包，日志落 `ci-logs/install-android-branding.log`，失败时首包可能
   仍是引擎默认图标。原记录：
   预检 WARN：`Build/Android/res` 还不存在，要跑
   `Tools/Packaging/Install-AndroidBranding.py`（需 Pillow）装各密度图标；
   workflow 容器脚本里没有这一步，BuildHandoff 的云构建路径也没提。
   不补的话首包大概率是引擎默认图标/启动图（不挡装机测试，但别误以为品牌图已生效）。
   修法：容器内装配后、打包前加一步跑该脚本，或把 `Build/Android/res` 产物提交进仓库。
3. **【已修·集成批】存档版本三处对不上**
   已修：BuildHandoff/Packaging/README 前后统一 v20 并补 v18~v20
   增量说明（代码 `CurrentSaveVersion=20`）。原记录：
   代码实际 `CurrentSaveVersion=20`（`Source/LastDawn/Systems/LDSaveGameEx.h`）；
   BuildHandoff.md 与 Packaging.md 仍写 v17，README 前段写到 v20、后段仍有 v17 段落。
   不影响构建，但回传/排错时报版本号以代码 v20 为准，三份文档待同步 v18~v20 增量说明。
4. **【已修·集成批】工程文件数对不上**
   已修：README/BuildHandoff/Packaging/IntegrationChecklist/
   GitHubActionsBuild 统一 1118 个文件（不含 `__pycache__`、
   头文件 112 + cpp 106，探照灯/睡眠黑屏集成批清点），存档
   口径同步 v21。原记录：实际清点 1110 个文件（不含
   `__pycache__`，本次实测；含 pycache 共 1114），README 写
   1110（对），BuildHandoff/Packaging/GitHubActionsBuild 写 1108（旧）。
   推送分片必须按实际文件重跑 `Tools/Packaging/make_github_shards.py`，
   不要按 1108 的旧清单推；本清单文件本身加入后文件数再 +1，重跑分片时一并计入。
5. **【已修·集成批】L_Main 生成步号写错两处**
   已修：`Config/DefaultEngine.ini` 与 `Docs/Packaging.md` 第 7 节
   均改第 13 步。原记录：
   实际是装配第 13 步 `create_main_level.py` 生成 L_Main（run_all_setup 与预检均如此）；
   `Config/DefaultEngine.ini` 注释写「第 6 步生成的」，`Docs/Packaging.md` 第 7 节写
   「第 11 步生成」。只影响看注释排错的人找错步，待改注释为第 13 步。
6. **【待首次构建验证】`LastDawn.uproject` TargetPlatforms 无 Linux**
   写的是 `["Android", "Windows"]`，workflow 却在 Linux 容器编
   `LastDawnEditor Linux Development`。Editor 目标按宿主机平台走、通常不受
   TargetPlatforms 限制，但本工程从未验证；若首次构建在工程生成/目标解析阶段
   报平台不支持，优先怀疑这条（给 TargetPlatforms 加 Linux 或查 UBT 报错原文）。
7. **【口径提醒，非错误】`DefaultGame.ini` BuildConfiguration=PPBC_Shipping**
   与 workflow 打 Development 包不冲突（UAT `-clientconfig=Development` 覆盖），
   但在编辑器里手动 Package 时默认会按 Shipping 口径走，别误把手动包当 Dev 包汇报。
8. **【小缺】`Tools/Packaging/README.md` 目录表漏两件**
   没列 `make_github_shards.py`（云构建分片）和 `Install-AndroidBranding.py`（图标安装），
   新接手的人看目录表会漏掉这两步，待补两行。

另外两个已知前提（不是不一致，构建前必须满足）：

- 仓库里目前**没有 `ci-assets/` 分片**（工程未推送状态），workflow 第一步还原素材
  会直接报错停。推送前重跑分片脚本、按其输出片数/sha256 推，不要用旧分片。
- 代码从未在 UE 环境编译过，Linux 容器打安卓包、`-nullrhi` 无头跑装配、
  镜像默认用户写权限均未实跑验证（GitHubActionsBuild.md 风险节已如实标注）。

## 三、你需要做的事（中文步骤，照着点就行）

> 英文页面不用自己看懂：每步写清点哪个英文按钮。令牌（PAT）只填进 GitHub 的
> Secrets 框，**不要发到聊天里、不要截图发出来**。卡在哪一步就把那一步的页面
> 截图发回来（遮住令牌），这边帮你看。

### 第 1 步：Epic 账号绑定 GitHub（拿下载虚幻镜像的资格，一次性）

1. 打开 https://www.epicgames.com/account ，注册或登录 Epic 账号
   （没有就点 Sign Up 用邮箱注册；已有 Fortnite/Epic 账号可直接用）。
2. 打开 https://www.unrealengine.com/en-US/ue-on-github ，用刚登录的 Epic 账号登录，
   在框里填你的 GitHub 用户名：`xxcbw`，然后接受协议（页面上勾选同意、点确认类按钮）。
3. Epic 会给你的 GitHub 发邀请：去邮箱或 GitHub 右上角通知（铃铛图标）里找
   EpicGames 的邀请，点开后点 **Accept invitation**（接受邀请）。
4. 验证绑定成功：打开 https://github.com/EpicGames/UnrealEngine ，
   能看到仓库内容（不是 404 报错页）= 绑定成功。打不开就等几分钟再刷新，
   还不行把页面截图发回来。

### 第 2 步：生成一个只读令牌（classic PAT，只勾一个权限）

1. 打开 https://github.com 并登录 `xxcbw` 号，点右上角头像 → **Settings**（设置）。
2. 左边菜单拉到最下面，点 **Developer settings**（开发者设置）。
3. 点 **Personal access tokens** → **Tokens (classic)**。
4. 点 **Generate new token** → 选 **Generate new token (classic)**。
5. Note（备注）随便填，如 `ue-ghcr-read`；Expiration（过期）选一个你记得住的
   （如 90 days；过期后要重做本步并更新第 3 步的 Secret）。
6. 权限列表里**只勾 `read:packages` 这一项**，其他全部不勾。
7. 拉到最下面点 **Generate token**，页面会显示一串令牌（`ghp_` 开头），
   **只显示这一次**，立刻复制，先粘到手机备忘录里暂存（下一步用完可删）。

### 第 3 步：把令牌填进仓库（两个 Secrets）

1. 打开仓库 https://github.com/xxcbw/last-dawn-ue5 （工程推送完成后仓库里才有文件；
   填 Secrets 不用等推送，现在就能填）。
2. 点仓库顶部的 **Settings** → 左边 **Secrets and variables** → **Actions**。
3. 点 **New repository secret**，Name 填 `GHCR_USERNAME`（一字不差），
   Secret 填 `xxcbw`，点 **Add secret**。
4. 再点一次 **New repository secret**，Name 填 `GHCR_TOKEN`，
   Secret 粘贴第 2 步复制的令牌，点 **Add secret**。
5. 填完列表里应有这两行名字。令牌填错/过期时构建会在「登录 GHCR」步报错，
   重做第 2 步生成新令牌、回来点 `GHCR_TOKEN` 那行的铅笔图标更新即可。

### 第 4 步：等工程推送完，再点构建（这步等这边通知）

1. 工程分 5 次推送、每次要你批准，推完这边会告诉你「可以点了」，
   在此之前不要点构建（仓库没文件/没分片，点了必失败）。
2. 收到通知后：仓库页点 **Actions** → 左边选 **Build Android Dev APK (UE5.5)** →
   右边 **Run workflow** → 保持 `run_setup` 勾选 → 点绿色 **Run workflow**。
3. 构建预计 1.5~4 小时（拉 35~40GB 镜像 + 编译 + 装配 + 打包），页面可以关，
   不用守着。跑完 GitHub 会发邮件。
4. **出包并下载确认后立刻把仓库转私有**（已定口径）：仓库 **Settings** →
   拉到最下面 **Danger Zone** → **Change visibility** → **Make private**，
   按页面提示输入仓库名确认。不长期公开、不加开源许可证。

## 四、构建后回传什么

不管成功失败，都把下面这些发回来（不会下载日志也没关系，先发第 1 项，这边能看）：

1. **构建结果截图**：Actions 里这次 run 的页面截图（能看到哪一步变红/全绿、
   页面上的 run 编号）。失败时点开变红的那一步，截它最后几十行日志。
2. **成功时**：run 页面底部 **Artifacts** 里的两个包——
   `lastdawn-android-dev-apk-...`（安装包）和 `lastdawn-android-dev-logs-...`（日志）。
   APK 先下载到手机安装试（允许未知来源安装），日志包发回来或留着备查；
   并回传：APK 文件大小、能不能装上、打开后横屏全屏不、默认画面什么样
   （截图）、战斗按钮在不在主界面、物品栏在不在屏幕中间正下方、
   玩几分钟烫不烫/卡不卡。没装机就明说没装，不要猜。
3. **失败时**：日志包 `lastdawn-android-dev-logs-...` 下载下来发回来
   （里面 `ci-logs/` 按阶段分了编译/装配/打包日志）；下不了就发第 1 项截图，
   这边按第一个报错定位、修完重推重跑。不要只说「失败了」。
4. **转私有确认**：出包下载确认后转完私有，回一句「已转私有」即可。

验收口径不变：默认均衡档（约 1920×864~2218×1024 动态、阴影 2048、目标 60 帧不烫）
打开就能看出的末世感为准；极致档（原生 2772×1280、阴影 4096、Lumen 实验）是手动档，
不拿极致规格冒充默认体验；是否不烫只认 REDMI 真机实测。

# 《最后曙光 LAST DAWN》GitHub Actions 免费构建说明

用 GitHub 的免费 runner + Epic 官方 UE5.5 Docker 镜像，在云端编译并打出
Development APK，不需要自己的电脑装虚幻5。workflow 文件：
`.github/workflows/build-android.yml`，手动触发。

**先说清性质：这是实验路线。** 本工程代码从未在任何 UE 环境编译验证过，
Linux 容器里打安卓包这条路也没人替本工程验证过。第一次跑大概率在
编译、装配或打包某一步报错——那是预期内的排错过程，看日志定位、修完重跑，
不是「点一下就出包」。构建机正道仍见 `Docs/BuildHandoff.md` / `Docs/Packaging.md`。

## 你要做的事（一次性准备，约 15 分钟）

### 1. Epic 账号绑定 GitHub（拿镜像拉取权限）

Epic 官方镜像 `ghcr.io/epicgames/unreal-engine:dev-slim-5.5.4` 不公开下载，
只有绑定过 Epic 账号的 GitHub 账号能拉：

1. 注册/登录 Epic Games 账号：https://www.epicgames.com/account
2. 打开 https://www.unrealengine.com/en-US/ue-on-github ，登录 Epic 账号，
   填你的 GitHub 用户名，接受 UE EULA。Epic 会邀请你的 GitHub 账号加入
   EpicGames 组织（邮件或 GitHub 通知里接受邀请）。
3. 确认能打开 https://github.com/EpicGames/UnrealEngine （能打开 = 绑定成功）。

### 2. 生成 classic PAT（只勾 read:packages）

1. GitHub 头像 → Settings → Developer settings →
   Personal access tokens → **Tokens (classic)** → Generate new token (classic)。
2. 备注随便写（如 `ue-ghcr-read`），过期时间按你习惯（过期后要重生成并更新 Secret）。
3. 权限**只勾 `read:packages`**，其他都不勾。
4. 生成后立刻复制令牌（只显示一次）。令牌只进下一步的 Secrets，
   不要发到聊天、不要写进任何文件提交。

### 3. 建公开仓库并推工程

仓库已建好：**`xxcbw/last-dawn-ue5`（公开、空仓库）**。必须是公开：
公开仓库的免费 runner 约 4 核 / 90GB 空闲磁盘，塞得下约 35–40GB 的
UE 镜像；私有仓库只有约 14GB 空闲，必爆盘。**出包后立刻转私有**
（用户已定口径）：APK 下载确认后，仓库页 Settings → General →
Danger Zone → Change visibility → Make private，不长期公开、
不加开源许可证。

推送不走本地 git（连接器快照推送，单次上限 2000 文件 / 16 MiB
UTF-8 文本、无二进制），分 5 次推，方案与清单见下文「推送方案」
一节。推之前确认仓库里没有 `.keystore`、没有填了真实密码的配置
（当前工程没有，Dev 包用 debug 签名，不需要正式 keystore）。

### 4. 在仓库里加两个 Secrets

仓库页 → Settings → Secrets and variables → Actions → New repository secret：

| Name | Value |
|---|---|
| `GHCR_USERNAME` | 你的 GitHub 用户名（就是绑了 Epic 的那个） |
| `GHCR_TOKEN` | 第 2 步生成的 classic PAT |

### 5. 手动跑构建

1. 仓库页 → **Actions** 标签 → 左侧选
   「Build Android Dev APK (UE5.5)」→ **Run workflow** →
   `run_setup` 保持勾选（每次构建都要跑 17 步装配，装配产物不回写仓库）→ Run。
2. 等待：拉镜像约 35–40GB + 编译 + 装配 + Cook 打包，首次预计
   1.5–4 小时量级（job 上限 358 分钟，GitHub 免费 job 硬上限 6 小时；
   拉镜像步上限 60 分钟、容器构建步上限 300 分钟，见下「风险」节的超时说明）。
   页面可以关掉，跑完 GitHub 会发邮件。
3. 成功后进这次 run 的页面，底部 **Artifacts** 有两个包：
   `lastdawn-android-dev-apk-<run_id>-<attempt>`（`.apk`）和
   `lastdawn-android-dev-logs-<run_id>-<attempt>`（`ci-logs/` 日志）。
   失败时通常只有 logs 包，先下它看日志。
   APK 传到 REDMI 上安装（允许未知来源安装），真机验收标准见
   `Docs/BuildHandoff.md` 第 6 节：横屏全屏、默认均衡档末世感、
   战斗按钮常驻、物品栏中间正下方、帧率与发烫。

## 推送方案（2027-01-01 盘点实测）

工程共 1118 文件约 138MB（不含 `__pycache__`，2027-01-01 集成批
清点；源码 112 头 + 106 cpp）。连接器 `push-files` 快照限制：单次最多
2000 文件、16 MiB UTF-8 文本、无二进制。盘点结果（同批按
`make_github_shards.py` 分类口径实测）：

| 类别 | 文件数 | 体积 | 推送方式 |
|---|---|---|---|
| UTF-8 文本（Source/Config/Docs/Tools 脚本/workflow/许可 txt 等，不含 .gltf） | 300 | 约 3.7 MiB | 1 次快照推完 |
| 二进制素材 + .gltf（Content/Characters、Infected、_ThirdParty、UI 图标/品牌图、Audio） | 799 | 130.79 MiB | tar.xz + base64 分片（片数以重跑脚本输出为准） |
| `__pycache__/*.pyc` | 不计入 | — | 不推（可再生缓存，.gitignore 已忽略；清点前先清） |

注意：下段压缩/分片数字是上一轮盘点（779 文件时）的实测记录，
二进制已增至 799 文件，**推送前必须重跑 `make_github_shards.py`
重新生成分片并以其输出的片数/sha256 为准**，旧分片不要直接推。

二进制实测压缩：tar 130.97 MiB → tar.gz 53.39 MiB → **tar.xz
37.01 MiB**；base64 后 49.35 MiB，按每片 14 MiB 切 **4 片**
（14+14+14+7.35 MiB，留足 16 MiB 上限余量）。加上文本 1 次，
**共 5 次 push、5 次审批**（校验文件 `assets.tar.xz.sha256`
随最后一片同推）。分片由 `Tools/Packaging/make_github_shards.py`
生成，workflow 第一步解码还原并做 sha256 校验，校验不过直接停。
本地已实测：脚本还原与 workflow 同款 bash 命令还原均得到 779 个
文件、逐个哈希与工程原件一致（CI 环境本身未实跑）。

为什么不用「CI 里按清单重下 CC0 素材」：`Docs/AssetManifest.md`
的来源链接不够支撑无人值守重下——

- **可直下**：KayKit 两个 GitHub 仓库、ambientCG Rust009 直链、
  Poly Haven HDRI 直链（合计约 34 MiB）。
- **不可靠/不可原样重下**：Quaternius 幸存者/僵尸/武器/载具/环境
  走作者 Google Drive 文件夹，已实测出现配额超限（见清单第 12 节）；
  Kenney 各包无稳定直链，要走官网页面签名下载流程且需按子集筛选
  文件；音频 19 件是混音/程序化自制/裁剪/降混加工过的成品，源链接重下也
  还原不了；UI 图标 87 件可由 `Tools/generate_item_icons.py`
  再生、品牌图无生成脚本。逐包重下还要在 CI 里复刻当初的筛选
  （删重复格式/预览图），失败点远多于分片还原，故选分片方案；
  重下只作分片丢失时的兜底线索。

注意：分片在公开仓库里等于二进制素材公开可见（base64 不是加密），
与「公开构建、出包后立刻转私有」的口径一致，暴露窗口为构建期间。
工程后续若改了二进制素材，须重跑分片脚本并重推 4 片（文本改动
只重推文本那次）；分片与工程不一致时 sha256 校验会拦下，
不会静默用旧素材构建——但校验只保证分片自洽，不保证分片是
最新版，重推前先确认生成时间。

## workflow 实际干了什么

0. 先建 `ci-logs/`/`artifacts/` 并校验 `run_setup` 输入、记录
   run_id/磁盘到 `ci-logs/host-info.txt`——保证后面任何一步失败，
   日志 artifact 里都有东西，而不是只剩网页 UI 日志；
1. 还原二进制素材：`ci-assets/` 分片 base64 解码 → sha256 校验 →
   解包回 `Content/`，随后删分片；
2. 清 runner 预装大件（Android SDK/dotnet/haskell/miniconda/Chrome 等）腾磁盘；
3. 用 Secrets 登录 GHCR，拉 `dev-slim-5.5.4` 镜像（失败自动重试一次，
   复用已下载层）；
4. 容器内装安卓工具链：JDK 17、SDK 平台 android-34 + android-35
   （后者与 `TargetSDKVersion=35` 对齐）、build-tools 34.0.0、
   NDK r25b（25.1.8937393），版本对齐 `Docs/Packaging.md` 第 1 节
   （build-tools 别升 35.x 是文档红线）；下载/解压/sdkmanager 任一失败
   立刻停（`set -e`），不带半成品工具链跑到 Gradle 才报错；
5. 编译 `LastDawnEditor` Linux Development 目标（装配脚本前置）；
6. `UnrealEditor-Cmd -run=pythonscript` 跑
   `Tools/EditorScripts/run_all_setup.py` 17 步装配，
   汇总不是「失败 0 步」就停并报错（编辑器退出码也会记录：
   汇总通过但退出码非零时警告后继续，防关机崩溃白丢一次构建）；
7. 打包前装安卓图标/启动图：容器内跑
   `Tools/Packaging/Install-AndroidBranding.py`（缺 Pillow 先尝试
   pip 安装）。**失败不挡构建**：只打 WARN 标注并继续打包，日志落
   `ci-logs/install-android-branding.log`；失败时本包可能仍是引擎
   默认图标/启动图，别误以为品牌图已生效；
8. `RunUAT.sh BuildCookRun -platform=Android -cookflavor=ASTC
   -clientconfig=Development -build -cook -stage -pak -package -archive`
   出 APK（`bEnableUniversalAPK=True`，产物含可直接装的 Universal APK）；
9. 无论成败都上传两个 artifact：先传日志包（`ci-logs/` +
   `Saved/Logs/*.log`），再传 APK 包（不压缩）。分开传是防 APK
   上传失败/超时时日志陪葬；名字带 run_id + run_attempt，
   同一 run 点 Re-run 不会因 artifact 同名被拒。

容器运行方式（2027-01-01 审查后定）：**不传 `--user`，用镜像默认用户**。
UE 编译/打包要往引擎目录写 `Engine/Intermediate`、`Engine/Saved`、
插件 Binaries 等，宿主机 runner 的 uid 对镜像内引擎目录大概率无写权限，
用 runner uid 跑会在编译一开始就权限失败；工程目录则在挂载前
`chmod -R a+rwX` 让容器用户能写，容器内 `umask 000` + 上传前宿主机
`chmod -R a+rX` 保证日志/APK 宿主机能读。`RUN_SETUP` 由容器步的
`env:` 直接从 inputs 传入（不经 `$GITHUB_ENV` 中转），宿主机与容器内
各校验一次只接受 `true`/`false`，传丢了立刻报错、不静默跳过装配。
容器全部输出在宿主机侧同步 `tee` 落盘 `ci-logs/ci-build.log`；
容器脚本退出时（trap）把 `Saved/Logs/` 抄进 `ci-logs/ue-saved-logs/`，
各阶段打 `df -h` 检查点，爆盘时能看出盘是在哪一步吃满的。

注意：装配生成的蓝图/关卡资产只存在于这一次 runner 里，不会回写仓库。
每次跑都要重跑装配（所以 `run_setup` 首次及每次都要开），
除非以后把装配产物提交回仓库。

## 风险与如实标注

- **未验证**：Linux 容器打 UE 安卓包、镜像内工具链下载、
  `UnrealEditor-Cmd` 无头跑装配脚本（用了 `-nullrhi`，材质/导入步
  若因此失败要改跑法）、镜像默认用户对引擎/工程目录的实际写权限
  ——全部没实跑过，第一次大概率要迭代修 workflow 或工程代码。
  workflow 本身只做过 YAML 解析 + 容器脚本 `bash -n` 语法检查，
  没有在 GitHub 上真跑过一次。
- **超时与日志不保证**：job 上限 358 分钟、各 step 上限（拉镜像 60 /
  容器构建 300 / 上传日志 10 / 上传 APK 30）之和大于 job 上限，
  这是故意的取舍（正常情况下拉镜像远用不满 60 分钟，容器步会被
  300 分钟 step 上限先掐、给上传留窗口）；但若拉镜像真耗满上限、
  或 job 被 358 分钟硬杀，`always()` 的上传步可能来不及跑完，
  日志 artifact 可能缺失或不完整——那种情况只能看 run 页面 UI 日志。
  取消 run（Cancel）同理。
- **公开仓库 = 代码可见**：任何人能看能下本工程源码与素材。
  素材为 CC0/自制、无密钥，泄密风险低，但玩法与故事文本等于公开，
  介意就别走这条路（私有仓库免费额度跑不动，见上）。
- **耗时与额度**：公开仓库 Actions 免费不限分钟，但单 job 6 小时硬上限；
  拉 40GB 镜像每次都要重来（runner 不缓存），所以每次构建都慢。
- **失败看日志**：run 页面展开失败步骤，或下载 logs artifact 里的
  `ci-logs/`：`host-info.txt`（run 信息/各阶段磁盘）、`ci-build.log`
  （容器全部输出）、`build-editor.log`（编译）、`run-all-setup.log`
  （装配，看「一键装配汇总」停在哪步）、`buildcookrun.log`（打包，
  找第一个 `Error:`）、`ue-saved-logs/`（UE 的 Saved/Logs 副本）、
  `host-diagnostics.txt`（结束时磁盘/文件清单）。
  把第一个报错发回来定位，不要只说「失败了」。
- **产物性质**：Development + debug 签名，只能自己装机测试，
  不能上架；上架 Shipping AAB 仍需正式 keystore 和构建机流程
  （`Docs/Packaging.md` 第 4 节），keystore 永远不要进公开仓库。
- 镜像标签 `dev-slim-5.5.4` 若拉取报 not found，说明 Epic 改了标签命名，
  去 https://github.com/orgs/EpicGames/packages 核对 5.5 线实际标签，
  改 workflow 顶部 `UE_IMAGE` 一行即可。

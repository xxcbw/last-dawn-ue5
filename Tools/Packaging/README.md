# Tools/Packaging — 一键打包入口

完整说明见 `Docs/Packaging.md`；构建机逐步清单+验收标准见 `Docs/BuildHandoff.md`。本目录脚本为纯 ASCII（中文 Windows 的
PowerShell 5.1 / cmd 会把无 BOM 的 UTF-8 脚本解码错乱），注释用英文。

| 文件 | 用途 |
|---|---|
| `Build-DevAPK.bat` | 双击出 Development APK（可 `adb install -r` 装真机测） |
| `Build-ShippingAAB.bat` | 双击出 Shipping AAB（上架包；无正式 keystore 会停下并给出指引） |
| `Build-Android.ps1` | 上面两个的本体（RunUAT BuildCookRun，ASTC/arm64/Vulkan）；参数 `-Install`、`-CleanCook`、`-EngineRoot`、`-AllowDebugSigning` |
| `preflight_project.py` | 构建机第一步先跑：纯标准库 Python 查工程本身（.uproject/Config/Source/Content/装配 17 步脚本/签名模板状态），PASS/WARN/FAIL 分级、有 FAIL 退出码非 0；WARN【待装配生成】指编辑器 17 步才生成的 .uasset/.umap，不是丢文件。机器环境仍查下面 Check-Environment.ps1 |
| `Check-Environment.ps1` | 只读自检：引擎版本/VS2022 负载+Win11 SDK/JDK/SDK/NDK 版本/磁盘/内存/配置/手机连接，逐项 OK/MISS/WARN；有 MISS 退出码非 0，WARN（正式 keystore/独显/手机）不挡 Dev APK |
| `Make-Keystore.bat` | 交互式生成**你自己的**正式签名 keystore（仓库里没有真密钥、没有密码） |
| `Collect-PSO.ps1` | 把真机录的 PSO 展开成随包发布的缓存（流程见 Packaging.md 第 6 节） |
| `signing.example.ini` | 签名配置模板与保管规则（不要往里填密码） |

产物在工程根 `Packaged/Android/<时间戳>-<配置>/`。首次打包含 C++ 编译 +
全量 Cook，慢是正常的；没在真机装过之前不要宣称「能玩/不烫」。

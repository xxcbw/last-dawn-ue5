# 伙伴犬模型来源记录（2027-01-01 补入）

- 文件：`Models/FBX format/animal-dog.fbx`（634,176 字节，
  SHA-256 `d48c13313bbdb6a40561a9baf8b8d08b964f62a6826f72fc0e589c5bf66f0021`）
- 来源：Kenney《Cube Pets》3.0 官方整包，https://kenney.nl/assets/cube-pets
  （官网页标注 CC0 License、45 assets、Animated；走官网下载流程
  `data-download-id` → `https://kenney.nl/download-link/<id>` 官方签名链接，
  整包 zip 10,162,702 字节，与 AssetManifest 第 12 节记录一致；
  只抽取狗 FBX 落盘，GLB/OBJ 重复格式与预览图未保留）
- 许可：**CC0 1.0**。包内 `License.txt` 原件已在本目录（与整包内原件
  SHA-256 逐字一致 `8ac9758cd453fceb41faddb7ef0db8edcafd39e1d59e055f132551e765568d94`），
  标题 Cube Pets (3.0)，正文 "License: (Creative Commons Zero, CC0) /
  You can use this content for personal, educational, and commercial purposes."
- 校验：文件头 `Kaydara FBX Binary`；FBX 内含动画名
  idle/walk/run/eat/jump/sleep/static/lie-down/get-up/sniff 等（strings 实测）；
  材质引用 `Textures\colormap.png` 已随野生动物五物种落盘（与整包内同名文件
  SHA-256 一致）。未在 UE 编辑器内导入验证（本机无 UE）。
- 用途：`ALDCompanionDog` 伙伴犬正式网格，软引用约定路径
  `/Game/Wildlife/Imported/Kenney_CubePets/Models/FBX_format/animal_dog`，
  导入走 `Tools/EditorScripts/import_cc0_assets.py` 既有 Kenney_CubePets 规则。
  详情见 `Docs/AssetManifest.md` 第 13 节。

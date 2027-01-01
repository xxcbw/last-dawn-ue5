# 摩托车正式网格来源记录（2027-01-01 新增，摩托网格线）

- 文件：`SM_Motorcycle.glb`（91,160 字节，
  SHA-256 `17f9f62fa0aa91a68a8213b48a38112bbfe2f09fd898e45418bbb7630de4dbfa`）
- 来源：「Cartoony Purple Motorcycle」by AliceCassie，Poly Pizza
  https://poly.pizza/m/j20srJUjpB
  （模型页标注 Public Domain (CC0)、OBJ/GLTF format、2022-03-27；
  页内数据 `"Licence":"CC0 1.0"`；下载文件为页内 GLB 直链
  https://static.poly.pizza/3ff04d85-dfe6-487c-b01d-5ce92103cf30.glb ，
  原始下载 91,144 字节，
  SHA-256 `86219f3bd3c14d50f822def3ce080db11b3d0f45123db5f3b9ace4d7b44a8124`）
- 许可：**CC0 1.0**（Public Domain，可商用、可改、无需署名；
  本记录保留出处仅为可追溯）。同目录 `License.txt` 为本批
  依据模型页标注整理的许可说明（Poly Pizza 不随模型附带
  License 文件，非下载原件）。
- 本批修改（CC0 允许，几何零改动）：原模型为紫色平色材质，
  与末世灰黄调冲突，故仅改 GLB JSON 段 3 个材质的
  baseColorFactor/roughnessFactor 并改名，BIN 几何段与
  原始下载逐字节一致（SHA-256 前缀 `0676b7c13bc3d5ae` 两边相同）：
  DarkPurple→WastelandDark（sRGB 52,47,42，轮/发动机/座椅）、
  LightPurple→WastelandOliveRust（sRGB 101,94,62，车身/油箱/挡泥）、
  Yellow→HeadlightAmber（sRGB 196,150,74，车灯）。
- 规格（解析 GLB 实测）：单网格 3 材质槽、约 1,500 三角面、
  无贴图（平色材质，零贴图内存）；glTF 坐标 Y 上，包围盒
  宽 0.208m × 高 0.488m × 长 1.040m，车头朝 glTF -Z
  （前叉/车把/车灯在 -Z 端，侧面投影核对），原点近地面中心
  （最低点 Y≈-0.008m）。未在 UE 编辑器内导入验证（本机无 UE），
  导入后朝向/座高贴合须在编辑器目视核对。
- 用途：`ALDMotorcycle` 正式网格，软引用约定路径
  `/Game/Vehicles/Imported/Motorcycle/SM_Motorcycle`，导入走
  `Tools/EditorScripts/import_cc0_assets.py` 的
  `PolyPizza_Motorcycle` 规则（类别 Vehicles）。运行时按
  包围盒归一化车长至约 205cm 并贴地，加载不到回退基础形
  占位拼装。详情见 `Docs/AssetManifest.md` 第 14 节。

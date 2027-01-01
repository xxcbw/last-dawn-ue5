# 武器正式网格来源记录（2027-01-01 新增，武器模型批）

全部为 Poly Pizza 模型页标注 Public Domain (CC0)、页内数据
`"Licence":"CC0 1.0"` 的真下载 GLB，未做任何修改（几何/材质
原样；末世罩色走运行时 LDAnimalWastelandTint，不改文件）。
同目录 `License.txt` 为本批依据模型页标注整理的许可说明
（Poly Pizza 不随模型附带 License 文件，非下载原件）。

| 落盘文件 | 模型（作者） | 模型页 | GLB 直链 | 字节 | 三角面 |
|---|---|---|---|---|---|
| SM_StoneAxe.glb | Axe Stone（Quaternius） | https://poly.pizza/m/XnqO64KhYx | https://static.poly.pizza/7287fa2f-db78-49bb-a857-b3b0c7eef4c0.glb | 16,848 | 236 |
| SM_WoodenClub.glb | Post（Quaternius，节点名 Environment_Dock_Pole） | https://poly.pizza/m/jnuIFJsXZJ | https://static.poly.pizza/49cda8ae-d734-4bc3-9a2f-7ddfa92fb824.glb | 24,828 | 524 |
| SM_WoodenBow.glb | Wooden Bow（Quaternius） | https://poly.pizza/m/QnpqjLSKFU | https://static.poly.pizza/e1abc1c7-47db-48c3-9c65-0879273e8bc8.glb | 39,108 | 660 |
| SM_Arrow.glb | Arrow（Quaternius） | https://poly.pizza/m/Rt48KEPDGt | https://static.poly.pizza/5af9e305-e42c-4f87-a033-28261fdaa3a4.glb | 16,836 | 224 |
| SM_Crossbow.glb | Crossbow（CreativeTrio） | https://poly.pizza/m/kHb0kA11oD | https://static.poly.pizza/7dfdb852-7bf5-484d-a41c-15af4a241970.glb | 153,756 | 1,617 |
| SM_Pistol.glb | Pistol（Quaternius） | https://poly.pizza/m/J3i9KDQ3kt | https://static.poly.pizza/f5a88c73-af97-49ca-8650-4bde579d2f80.glb | 53,776 | 968 |
| SM_AssaultRifle.glb | Assault Rifle（Quaternius） | https://poly.pizza/m/fpLucho45C | https://static.poly.pizza/db2d564c-63b2-4316-a89e-0f7d7a2416c9.glb | 78,616 | 1,388 |
| SM_Shotgun.glb | Shotgun（Quaternius） | https://poly.pizza/m/ZmPTnh7njL | https://static.poly.pizza/f71d6771-f512-4374-bd23-ba00b564db68.glb | 55,352 | 978 |
| SM_SniperRifle.glb | Sniper Rifle（Quaternius） | https://poly.pizza/m/ASOMZIErq3 | https://static.poly.pizza/f03e21b7-e3b7-49fd-b47d-d1908649fcee.glb | 76,652 | 1,382 |

- 许可：**CC0 1.0**（可商用、可改、无需署名；保留出处仅为可追溯）。
- 规格（解析 GLB 实测）：单网格、多材质槽平色为主；石斧/木棍/
  弩各带 1 张内嵌贴图（Atlas/palette 类小图），其余无贴图
  （零贴图内存）。节点带 x100 缩放，导入后实际尺寸不确定，
  运行时按导入包围盒归一化到目标长度（见
  `Source/LastDawn/Combat/LDWeaponMeshCatalog.cpp`），朝向须
  编辑器目视核对。
- 用途：`ALDWeaponBase` 正式网格，软引用约定路径
  `/Game/Weapons/Imported/PolyPizza_Weapons/SM_<名>`，导入走
  `Tools/EditorScripts/import_cc0_assets.py` 的
  `PolyPizza_Weapons` 规则（类别 Weapons）。加载不到回退
  占位盒。详情见 `Docs/AssetManifest.md` 第 15 节。
- 木棍说明：2027-01-01 14:10 批已换源——原 CreativeTrio 棒球棍
  代用品（https://poly.pizza/m/i2JCd3w8gh）同名覆盖为 Quaternius
  「Post」素木棒（长直木杆、近顶缠绳，合图标「缠绳握把」；模型页
  标注 Public Domain (CC0)、页内 `"Licence":"CC0 1.0"` 已核）。
  解析实测：单网格 524 tris、1 张内嵌 Atlas 贴图、节点 x100
  缩放、源长轴为 Y（原始包围盒约 0.4×3.0×0.4 m，含缠绳），
  运行时归一化 75 cm 后杆径约 10 cm 内；朝向/握持待编辑器目视。
  检索淘汰记录：Kenney「Twig」实为木块（直径>高）、AssetQuest
  树枝横向分叉过宽、Quaternius「Wood Log」短粗、Chris Lee
  「Stick」/MiniPoly「Branch」/Zsky「Staff」为 CC-BY 未取。
  工程内另有 Quaternius 铁丝/锯齿球棒 FBX 可作升级款。

# -*- coding: utf-8 -*-
"""
《最后曙光 LAST DAWN》UE5 安卓版 —— CC0 素材一键导入脚本
========================================================

用途：在装有 UE 5.5 的电脑上，把工程 Content/ 下已真下载的 CC0 素材
（Characters/OpenSource、Infected/OpenSource、_ThirdParty，清单见
Docs/AssetManifest.md）批量导入成 UE 资产，省掉手工逐个点 Import。
导入规格按 AssetManifest.md 第 4 节 + 手机架构口径（ASTC、近景 2K 上限、
主角/武器 4K 只极致档、LOD、简单碰撞、材质压饱和本脚本不自动改，
母材质由 create_wasteland_material.py 建、换材质槽手动）。

用法（编辑器内，推荐首次这样跑）：
  1. 先确认已启用 Python Editor Script Plugin（本工程 .uproject 已预置
     PythonScriptPlugin + EditorScriptingUtilities，首次打开工程时
     编辑器会提示启用/重启；若菜单里没有 Python，再到
     Edit > Plugins 搜 Python 手动启用后重启编辑器）。
  2. Window > Developer Tools > Output Log，底部切到 Python 输入框，执行：
         exec(open(r"<工程路径>/Tools/EditorScripts/import_cc0_assets.py",
                   encoding="utf-8").read())
     开关都在本文件顶部，改完保存再执行上面的 exec 即可。
  3. 首次建议先把 DRY_RUN 改 True 跑一遍看计划清单，或 LIMIT=5 小批试导，
     确认 Output Log 里 [LD-Import] 日志无异常后再全量跑。

用法（命令行无界面，C++ 编译与否不影响导入本身）：
    UnrealEditor-Cmd.exe LastDawn.uproject -run=pythonscript ^
        -script="Tools/EditorScripts/import_cc0_assets.py"

幂等：目标资产已存在默认跳过，不覆盖手改资产；确要重导把 FORCE_REIMPORT
改 True（会 replace_existing 覆盖同名资产，手改内容会丢，慎用）。

如实标注：本脚本在本机（无 UE、无显卡）编写，只通过了 python3 -m py_compile
语法验证和无 unreal 环境下的扫描/映射干跑，**未在 UE 编辑器实跑**。
拿不准的 unreal Python API 全部 try/except 包住：失败只打 [LD-Import][WARN]
并跳过该步，不中断全批；首次实跑请对照 Output Log 逐项核对汇总与失败清单。

注意（源文件位置）：CC0 源文件目前就放在 Content/ 子目录里。UE 会把
Content/ 下的 .fbx/.gltf 等非 .uasset 文件视为外部文件不打包，但它们会
让工程体积虚胖、且 Cook 时可能被扫到；导入确认无误后，建议把 OpenSource/
_ThirdParty 源文件整体挪到工程外（如 <工程>/ArtSource/）再打包。本脚本
扫描的是 Content/ 下的源文件，挪走后脚本自然扫不到，不会重复导入。
"""

import os
import re

try:
    import unreal
except ImportError:  # 本机无 UE 时允许干跑扫描计划（见 main）
    unreal = None

# ============================================================================
# 开关（在编辑器里改这里即可，不用动下面的逻辑）
# ============================================================================
FORCE_REIMPORT = False        # True=已存在也重新导入并覆盖（--force 概念）
DRY_RUN = False               # True=只扫描打印导入计划，不真正导入
LIMIT = 0                     # 0=不限；>0 只处理前 N 个（首次试导建议 5）
ONLY_CATEGORIES = []          # 空=全部；如 ["Characters"] / ["Infected","Weapons"]
EXCLUDE_SUBSTRINGS = []       # 源相对路径含任一子串则跳过，如 ["Kenney_BlockyCharacters"]
INCLUDE_STANDALONE_TEXTURES = False
#   False（默认）= 只导 FBX/glTF/GLB 网格，贴图由导入器随网格带入；
#   True = 额外导入 _ThirdParty 下独立贴图（粒子 PNG / Rust009 / HDRI）。
#   colormap/atlas 等被 glTF 引用的贴图不要开这个，会重复导入一份。
APPLY_POSTPROCESS = True      # 导入后批量设置贴图/LOD/碰撞
POSTPROCESS_EXISTING = False  # True=跳过的已存在资产也做后处理（会动已导入资产，
                              # 仅当首次导入后处理失败、想补跑时开；手改过的慎开）
IMPORT_MATERIALS = True       # FBX 导入材质（压饱和靠 create_wasteland_material.py 母材质+手动换槽）
IMPORT_TEXTURES = True        # FBX 导入贴图
SAVE_AFTER_IMPORT = True      # 每批导入/后处理后保存资产

# 贴图上限（AssetManifest 第 4 节）：默认近景 2K；主角/武器 4K 只极致档，
# 默认关——开 ALLOW_4K_EXTREME 后仅 HERO_NAME_HINTS 命中的主角与武器类
# 贴图上限放宽到 4096，其余仍 2048。汇报规格时分清默认档/极致档。
MAX_TEXTURE_SIZE_DEFAULT = 2048
MAX_TEXTURE_SIZE_EXTREME = 4096
ALLOW_4K_EXTREME = False
HERO_NAME_HINTS = ("shaun", "lis", "matt", "sam")  # Quaternius 幸存者

LOG_PREFIX = "[LD-Import] "
MESH_EXTS = (".fbx", ".gltf", ".glb")
TEXTURE_EXTS = (".png", ".jpg", ".jpeg", ".hdr")

# 源目录 -> 目标根目录映射（按最长前缀优先匹配；相对 Content/ 的路径）。
# 目标路径 = 目标根 + 源相对路径的剩余部分（逐段消毒：非 [A-Za-z0-9_] 换 _，
# 如 "FBX format" -> FBX_format、character-female-a -> character_female_a）。
# 保留 FBX/glTF 子目录段，避免同名 FBX 与 glTF（如 Zombie_Basic）互相覆盖。
SOURCE_RULES = [
    # (源前缀, 目标根, 类别)
    ("Characters/OpenSource", "/Game/Characters/Imported", "Characters"),
    ("Infected/OpenSource", "/Game/Infected/Imported", "Infected"),
    ("_ThirdParty/Quaternius_ZombieApocalypse/Weapons",
     "/Game/Weapons/Imported/Quaternius_ZombieApocalypse", "Weapons"),
    ("_ThirdParty/Quaternius_ZombieApocalypse/Vehicles",
     "/Game/Environment/Imported/Quaternius_ZombieApocalypse/Vehicles",
     "Environment"),
    ("_ThirdParty/Quaternius_ZombieApocalypse/Environment",
     "/Game/Environment/Imported/Quaternius_ZombieApocalypse/Environment",
     "Environment"),
    ("_ThirdParty/Kenney_BlasterKit",
     "/Game/Weapons/Imported/Kenney_BlasterKit", "Weapons"),
    ("_ThirdParty/Kenney_CarKit",
     "/Game/Environment/Imported/Kenney_CarKit", "Environment"),
    ("_ThirdParty/Kenney_CityKitCommercial",
     "/Game/Environment/Imported/Kenney_CityKitCommercial", "Environment"),
    ("_ThirdParty/Kenney_CityKitIndustrial",
     "/Game/Environment/Imported/Kenney_CityKitIndustrial", "Environment"),
    ("_ThirdParty/Kenney_GraveyardKit",
     "/Game/Environment/Imported/Kenney_GraveyardKit", "Environment"),
    ("_ThirdParty/Kenney_SurvivalKit",
     "/Game/Environment/Imported/Kenney_SurvivalKit", "Environment"),
    # 野生动物五物种（兔/鸡/鹿/山羊/野猪，AssetManifest 第 12 节）
    # + 伙伴犬 animal-dog（第 13 节，2027-01-01 补入）：
    # 目标路径与 LDWildlifeAnimal.cpp 的 SpeciesMeshRef、
    # LDCompanionDog.cpp 的 DogMeshRef 约定一致（animal_dog 落
    # /Game/Wildlife/Imported/Kenney_CubePets/Models/FBX_format/），
    # 改这里必须同步改 C++ 软引用，否则动物/伙伴犬回退占位盒。
    # classify_skeletal 的 animal- 前缀规则已覆盖 animal-dog。
    ("_ThirdParty/Kenney_CubePets",
     "/Game/Wildlife/Imported/Kenney_CubePets", "Wildlife"),
    # 摩托正式网格（AssetManifest 第 14 节）：SM_Motorcycle.glb
    # 落 /Game/Vehicles/Imported/Motorcycle/SM_Motorcycle，
    # 与 LDMotorcycle.cpp 的 VehicleMesh 软引用约定逐字一致；
    # 改这里必须同步改 C++ 软引用，否则摩托回退占位拼装。
    ("_ThirdParty/PolyPizza_Motorcycle",
     "/Game/Vehicles/Imported/Motorcycle", "Vehicles"),
    # 武器正式网格（AssetManifest 第 15 节）：SM_<名>.glb 落
    # /Game/Weapons/Imported/PolyPizza_Weapons/SM_<名>，
    # 与 LDWeaponMeshCatalog.cpp 的软引用约定逐字一致；
    # 改这里必须同步改 C++ 软引用，否则武器回退占位盒。
    ("_ThirdParty/PolyPizza_Weapons",
     "/Game/Weapons/Imported/PolyPizza_Weapons", "Weapons"),
    # 以下仅 INCLUDE_STANDALONE_TEXTURES=True 时生效
    ("_ThirdParty/Kenney_ParticlePack",
     "/Game/VFX/Imported/Kenney_ParticlePack", "VFX"),
    ("_ThirdParty/Kenney_SmokeParticles",
     "/Game/VFX/Imported/Kenney_SmokeParticles", "VFX"),
    ("_ThirdParty/Textures_ambientCG",
     "/Game/Environment/Imported/Textures_ambientCG", "Environment"),
    ("_ThirdParty/HDRI_PolyHaven",
     "/Game/Environment/Imported/HDRI_PolyHaven", "Environment"),
]
# 未命中上表的 _ThirdParty/<包名> 网格（如 AssetManifest 第 6 节待补的
# NatureKit 等新包）自动落 /Game/Environment/Imported/<包名>；
# 若新包是武器类，请在上表补一行规则再跑，不要靠兜底。


# ============================================================================
# 日志与属性小工具（拿不准的 API 一律 try/except + WARN 跳过）
# ============================================================================
_WARNED = set()


def log(msg):
    if unreal is not None:
        unreal.log(LOG_PREFIX + msg)
    else:
        print(LOG_PREFIX + msg)


def log_warn(msg):
    if unreal is not None:
        unreal.log_warning(LOG_PREFIX + "[WARN] " + msg)
    else:
        print(LOG_PREFIX + "[WARN] " + msg)


def warn_once(key, msg):
    """同类 API 失败只警告一次，避免 514 个资产刷屏。"""
    if key not in _WARNED:
        _WARNED.add(key)
        log_warn(msg + "（同类警告后续不再重复）")


def set_prop(obj, name, value, ctx=""):
    """set_editor_property 优先，回退直接赋值；失败 WARN 返回 False。"""
    try:
        obj.set_editor_property(name, value)
        return True
    except Exception:
        pass
    try:
        setattr(obj, name, value)
        return True
    except Exception as exc:
        warn_once("set:" + name,
                  "设置属性失败 %s.%s=%r %s: %s" % (ctx, name, value, "", exc))
        return False


def get_prop(obj, name, default=None):
    try:
        return obj.get_editor_property(name)
    except Exception:
        pass
    try:
        return getattr(obj, name)
    except Exception:
        return default


# ============================================================================
# 扫描与计划（纯文件系统逻辑，无 UE 也能干跑验证）
# ============================================================================
def sanitize(segment):
    return re.sub(r"[^A-Za-z0-9_]", "_", segment)


def classify_skeletal(rel_posix, stem):
    """按已知包结构判骨骼/静态。FBX 靠此设导入选项；glTF/GLB 由
    Interchange 按文件内蒙皮自动判，此分类主要用于日志与后处理。"""
    low = rel_posix.lower()
    stem_low = stem.lower()
    if "quaternius_zombieapocalypse" in low and (
            "characters/opensource" in low or "infected/opensource" in low):
        return True  # 幸存者/僵尸 FBX+glTF 均带骨骼动画
    if "/characters/gltf/" in low:
        return True  # KayKit 角色 GLB（Assets/gltf 下是静态配件）
    if ("kenney_minicharacters" in low or "kenney_blockycharacters" in low) \
            and stem_low.startswith("character-"):
        return True  # Kenney 角色 GLB；aid-/item-/weapon- 等是静态道具
    if "kenney_cubepets" in low and stem_low.startswith("animal-"):
        return True  # Cube Pets 动物 FBX 带骨骼+动画（idle/walk/run 等）
    return False


def match_rule(rel_posix):
    """返回 (目标根, 类别, 剩余相对路径)；无匹配返回 None。"""
    best = None
    for prefix, dest_root, category in SOURCE_RULES:
        if rel_posix == prefix or rel_posix.startswith(prefix + "/"):
            if best is None or len(prefix) > len(best[0]):
                best = (prefix, dest_root, category)
    if best is not None:
        prefix, dest_root, category = best
        return dest_root, category, rel_posix[len(prefix):].lstrip("/")
    # 兜底：_ThirdParty/<包名>/... 的网格
    parts = rel_posix.split("/")
    if len(parts) >= 3 and parts[0] == "_ThirdParty":
        return ("/Game/Environment/Imported/" + sanitize(parts[1]),
                "Environment", "/".join(parts[2:]))
    return None


def plan_imports(content_dir):
    """扫描 Content 生成导入计划列表（不碰 UE 资产系统）。"""
    plan = []
    seen_dest = {}
    for dirpath, dirnames, filenames in os.walk(content_dir):
        dirnames.sort()
        for filename in sorted(filenames):
            ext = os.path.splitext(filename)[1].lower()
            is_mesh = ext in MESH_EXTS
            is_tex = ext in TEXTURE_EXTS
            if not is_mesh and not (is_tex and INCLUDE_STANDALONE_TEXTURES):
                continue
            src_abs = os.path.join(dirpath, filename)
            rel = os.path.relpath(src_abs, content_dir).replace(os.sep, "/")
            if any(s in rel for s in EXCLUDE_SUBSTRINGS):
                continue
            matched = match_rule(rel)
            if matched is None:
                continue
            dest_root, category, rest = matched
            if ONLY_CATEGORIES and category not in ONLY_CATEGORIES:
                continue
            # 独立贴图只收粒子/Rust009/HDRI 三类，避免把 glTF/FBX 引用的
            # colormap/atlas 随网格导入之外再重复导入一份。
            if is_tex and not rel.startswith((
                    "_ThirdParty/Kenney_ParticlePack/",
                    "_ThirdParty/Kenney_SmokeParticles/",
                    "_ThirdParty/Textures_ambientCG/",
                    "_ThirdParty/HDRI_PolyHaven/")):
                continue
            rest_parts = rest.split("/") if rest else [filename]
            stem = os.path.splitext(rest_parts[-1])[0]
            dest_name = sanitize(stem)
            dest_dir = dest_root
            for seg in rest_parts[:-1]:
                dest_dir += "/" + sanitize(seg)
            dest_pkg = dest_dir + "/" + dest_name
            if dest_pkg in seen_dest:  # 理论上不该发生，防同名覆盖
                suffix = 2
                while "%s_%d" % (dest_pkg, suffix) in seen_dest:
                    suffix += 1
                log_warn("目标路径冲突 %s（源 %s 与 %s），改名加后缀 _%d"
                         % (dest_pkg, seen_dest[dest_pkg], rel, suffix))
                dest_name = "%s_%d" % (dest_name, suffix)
                dest_pkg = dest_dir + "/" + dest_name
            seen_dest[dest_pkg] = rel
            plan.append({
                "src_abs": src_abs,
                "rel": rel,
                "ext": ext,
                "category": category,
                "skeletal": classify_skeletal(rel, stem) if is_mesh else False,
                "is_texture": is_tex,
                "dest_dir": dest_dir,
                "dest_name": dest_name,
                "dest_pkg": dest_pkg,
            })
    plan.sort(key=lambda e: e["rel"])
    return plan


def find_content_dir():
    """定位工程 Content 目录：优先 UE Paths API，回退脚本相对路径。"""
    if unreal is not None:
        for getter in ("project_content_dir", "project_dir"):
            try:
                path = getattr(unreal.Paths, getter)()
                if path:
                    path = unreal.Paths.convert_relative_path_to_full(path)
                    if getter == "project_dir":
                        path = os.path.join(path, "Content")
                    if os.path.isdir(path):
                        return os.path.normpath(path)
            except Exception as exc:
                warn_once("paths:" + getter,
                          "unreal.Paths.%s() 失败: %s" % (getter, exc))
    # 回退：本脚本在 <工程>/Tools/EditorScripts/ 下
    here = os.path.dirname(os.path.abspath(__file__)) \
        if "__file__" in globals() else os.getcwd()
    candidate = os.path.normpath(os.path.join(here, "..", "..", "Content"))
    if os.path.isdir(candidate):
        return candidate
    return None


# ============================================================================
# 导入（UE 编辑器内）
# ============================================================================
def asset_exists(dest_pkg, dest_dir, dest_name):
    """幂等判断：目标包存在，或目标目录下已有同名前缀资产
    （glTF Interchange 可能生成子目录/改名，故多查一层）。"""
    lib = unreal.EditorAssetLibrary
    try:
        if lib.does_asset_exist(dest_pkg):
            return True
    except Exception as exc:
        warn_once("does_asset_exist", "does_asset_exist 失败: %s" % exc)
    try:
        for path in lib.list_assets(dest_dir, recursive=False,
                                    include_folder=False) or []:
            name = str(path).rsplit("/", 1)[-1].split(".")[0]
            if name == dest_name:
                return True
    except Exception as exc:
        warn_once("list_assets", "list_assets 失败: %s" % exc)
    return False


def build_fbx_options(entry):
    """FBX 导入选项：骨骼开动画/骨骼，静态关动画、开光照贴图 UV。
    属性名按 UE5.5 FbxImportUI 写，逐项 try，错一个不影响其余。"""
    try:
        options = unreal.FbxImportUI()
    except Exception as exc:
        log_warn("创建 FbxImportUI 失败，改用导入器默认选项: %s" % exc)
        return None
    set_prop(options, "import_mesh", True, "FbxImportUI")
    set_prop(options, "import_as_skeletal", entry["skeletal"], "FbxImportUI")
    set_prop(options, "import_animations", entry["skeletal"], "FbxImportUI")
    set_prop(options, "import_materials", IMPORT_MATERIALS, "FbxImportUI")
    set_prop(options, "import_textures", IMPORT_TEXTURES, "FbxImportUI")
    if entry["skeletal"]:
        data = get_prop(options, "skeletal_mesh_import_data")
        if data is not None:
            # 不共用骨骼：各角色独立 Skeleton（AssetManifest 第 4 节），
            # 故不设 skeleton 字段；Root Motion 按需在 AnimSequence 上手开。
            set_prop(data, "import_morph_targets", False,
                     "FbxSkeletalMeshImportData")
            set_prop(data, "update_skeleton_reference_pose", False,
                     "FbxSkeletalMeshImportData")
    else:
        data = get_prop(options, "static_mesh_import_data")
        if data is not None:
            set_prop(data, "combine_meshes", True,
                     "FbxStaticMeshImportData")
            # 建筑/车辆烘焙 GI 需要 Lightmap UV；属性拼写两路都试
            if not set_prop(data, "generate_lightmap_uvs", True,
                            "FbxStaticMeshImportData"):
                set_prop(data, "generate_lightmap_u_vs", True,
                         "FbxStaticMeshImportData")
    return options


def import_one(entry):
    """导入单个文件，返回导入产生的资产包路径列表（可能为空）。"""
    task = unreal.AssetImportTask()
    set_prop(task, "filename", entry["src_abs"], "AssetImportTask")
    set_prop(task, "destination_path", entry["dest_dir"], "AssetImportTask")
    set_prop(task, "destination_name", entry["dest_name"], "AssetImportTask")
    set_prop(task, "replace_existing", FORCE_REIMPORT, "AssetImportTask")
    set_prop(task, "automated", True, "AssetImportTask")
    set_prop(task, "save", SAVE_AFTER_IMPORT, "AssetImportTask")
    if entry["ext"] == ".fbx":
        options = build_fbx_options(entry)
        if options is not None:
            set_prop(task, "options", options, "AssetImportTask")
    # glTF/GLB 不设 options：走 UE5.5 Interchange 默认管线，蒙皮/动画
    # 按文件内容自动导入（未实跑验证，首次跑后抽查一个 KayKit 角色）。
    tools = unreal.AssetToolsHelpers.get_asset_tools()
    tools.import_asset_tasks([task])
    imported = get_prop(task, "imported_object_paths", []) or []
    return [str(p) for p in imported]


# ============================================================================
# 导入后批量设置：贴图 ASTC 路线 / LOD / 简单碰撞
# ============================================================================
def postprocess_texture(asset, pkg_path, category):
    name_low = pkg_path.lower()
    # --- 压缩：UE 贴图没有 TC_ASTC 枚举；安卓 ASTC 由打包
    # -cookflavor=ASTC 决定（Docs/Packaging.md 已固定），资产侧要保证
    # 不是 Uncompressed/BC7 等。TC_DEFAULT 在 ASTC cook 下即编 ASTC。
    # Normal/Roughness/AO 按文件名启发式设对压缩与 sRGB，拿不准的不动。
    comp = unreal.TextureCompressionSettings
    if "normal" in name_low:
        set_prop(asset, "compression_settings", comp.TC_NORMALMAP, pkg_path)
        set_prop(asset, "srgb", False, pkg_path)
    elif any(k in name_low for k in ("roughness", "ao", "_orm", "mask",
                                     "displacement")):
        set_prop(asset, "compression_settings", comp.TC_MASKS, pkg_path)
        set_prop(asset, "srgb", False, pkg_path)
    else:
        set_prop(asset, "compression_settings", comp.TC_DEFAULT, pkg_path)
    set_prop(asset, "compression_none", False, pkg_path)
    set_prop(asset, "never_stream", False, pkg_path)
    # --- 尺寸上限：默认 2K；极致档开关开时主角/武器放宽 4K
    max_size = MAX_TEXTURE_SIZE_DEFAULT
    if ALLOW_4K_EXTREME and (category == "Weapons"
                             or any(h in name_low for h in HERO_NAME_HINTS)):
        max_size = MAX_TEXTURE_SIZE_EXTREME
    set_prop(asset, "max_texture_size", max_size, pkg_path)
    # --- 纹理组（供 Device Profiles/流式预算分组）
    group_name = "TEXTUREGROUP_CHARACTER" if category in (
        "Characters", "Infected") else "TEXTUREGROUP_WORLD"
    try:
        set_prop(asset, "texture_group",
                 getattr(unreal.TextureGroup, group_name), pkg_path)
    except Exception as exc:
        warn_once("texture_group", "TextureGroup.%s 不可用: %s"
                  % (group_name, exc))


def postprocess_static_mesh(asset, pkg_path, category):
    # LOD：设 LodGroup 让引擎按组自动生成 LOD（建筑/载具 LargeProp，
    # 武器/小道具 SmallProp）；具体减面比例在 DefaultEngine.ini 的
    # StaticMeshLODSettings 里调，脚本不臆造逐级 API。
    lod_group = "SmallProp" if category == "Weapons" else "LargeProp"
    set_prop(asset, "lod_group", lod_group, pkg_path)
    # 碰撞：简单碰撞作复杂用（盒体/凸包），不用复杂网格碰撞省性能。
    # 导入器默认生成的简单碰撞形状是否够用需在编辑器抽查建筑/车辆；
    # 无简单碰撞的资产这里只改 TraceFlag，不自动凸包分解（API 未验证）。
    body_setup = get_prop(asset, "body_setup")
    if body_setup is not None:
        try:
            flag = unreal.CollisionTraceFlag.CTF_USE_SIMPLE_AS_COMPLEX
            set_prop(body_setup, "collision_trace_flag", flag, pkg_path)
        except Exception as exc:
            warn_once("collision_trace_flag",
                      "CollisionTraceFlag 不可用: %s" % exc)
    else:
        warn_once("body_setup", "读不到 StaticMesh.body_setup，碰撞未设置")


def postprocess_skeletal_mesh(asset, pkg_path, category):
    # 骨骼 LOD：保守只试 lod_group（属性不存在则 WARN 跳过）；
    # 逐级减面/骨骼 LOD 与动画更新率降频在编辑器 LOD Settings 里配，
    # 或后续批次用 SkeletalMeshEditorSubsystem（未验证，不在此臆造）。
    set_prop(asset, "lod_group", "Character", pkg_path)


def postprocess(imported_paths, category):
    """对本次导入产生的资产做批量设置，返回 (处理数, 材质数)。"""
    done = 0
    materials = 0
    for pkg_path in imported_paths:
        # imported_object_paths 形如 /Game/.../Name.Name，去掉对象名后缀
        clean = pkg_path.split(".")[0] if "." in pkg_path.rsplit("/", 1)[-1] \
            else pkg_path
        try:
            asset = unreal.EditorAssetLibrary.load_asset(clean)
        except Exception as exc:
            log_warn("后处理加载资产失败 %s: %s" % (clean, exc))
            continue
        if asset is None:
            continue
        cls_name = asset.get_class().get_name()
        try:
            if cls_name == "Texture2D":
                postprocess_texture(asset, clean, category)
            elif cls_name == "StaticMesh":
                postprocess_static_mesh(asset, clean, category)
            elif cls_name == "SkeletalMesh":
                postprocess_skeletal_mesh(asset, clean, category)
            elif cls_name in ("Material", "MaterialInstanceConstant"):
                materials += 1
                # 材质末世化（AssetManifest 第 1/4 节）：本脚本不自动
                # 改材质图，只计数提醒。母材质已由
                # create_wasteland_material.py（run_all_setup.py 第 9
                # 步）落地：BaseColor x 灰黄罩色 (0.72, 0.68, 0.58)、
                # Saturation 默认 0.6（压 30%~45%）、DirtTex 混
                # Rust009、DustStrength 尘土膜、粗糙度下限 0.7。
                # TODO(换槽)：导入网格材质槽逐件手动换成母材质实例
                # （MI_Wasteland_*），感染者实例肤色往灰绿压；换槽
                # 未自动做，换完压饱和才在画面上成立。
                continue
            else:
                continue  # Skeleton/AnimSequence 等不做设置
        except Exception as exc:
            log_warn("后处理失败 %s (%s): %s" % (clean, cls_name, exc))
            continue
        done += 1
        if SAVE_AFTER_IMPORT:
            try:
                unreal.EditorAssetLibrary.save_loaded_asset(asset)
            except Exception as exc:
                warn_once("save_loaded_asset",
                          "save_loaded_asset 失败: %s" % exc)
    return done, materials


# ============================================================================
# 主流程
# ============================================================================
def main():
    content_dir = find_content_dir()
    if content_dir is None:
        log_warn("找不到工程 Content 目录，中止。"
                 "请在 UE 编辑器内运行，或确认脚本位于 "
                 "Tools/EditorScripts/ 下。")
        return
    plan = plan_imports(content_dir)
    if LIMIT > 0:
        plan = plan[:LIMIT]

    by_category = {}
    skeletal_count = 0
    for entry in plan:
        by_category[entry["category"]] = \
            by_category.get(entry["category"], 0) + 1
        skeletal_count += 1 if entry["skeletal"] else 0
    log("扫描完成：Content=%s" % content_dir)
    log("计划导入 %d 个文件（骨骼 %d / 静态或贴图 %d），分类 %s"
        % (len(plan), skeletal_count, len(plan) - skeletal_count,
           by_category))
    log("开关：FORCE_REIMPORT=%s DRY_RUN=%s LIMIT=%s ONLY_CATEGORIES=%s "
        "独立贴图=%s 贴图上限默认=%d 极致4K=%s"
        % (FORCE_REIMPORT, DRY_RUN, LIMIT, ONLY_CATEGORIES or "全部",
           INCLUDE_STANDALONE_TEXTURES, MAX_TEXTURE_SIZE_DEFAULT,
           ALLOW_4K_EXTREME))

    if unreal is None:
        log("未检测到 unreal 模块（本机无 UE）：只打印计划，不导入。"
            "请到装 UE 5.5 的电脑在编辑器里运行。")
        for entry in plan:
            log("计划 %s -> %s [%s%s]" % (
                entry["rel"], entry["dest_pkg"], entry["category"],
                "/骨骼" if entry["skeletal"] else ""))
        log("汇总（干跑）：计划 %d，未导入 0（无 UE 环境）" % len(plan))
        return

    imported = skipped = failed = 0
    post_done = material_todo = 0
    failures = []
    for index, entry in enumerate(plan, 1):
        if index % 25 == 0 or index == len(plan):
            log("进度 %d/%d（已导入 %d，跳过 %d，失败 %d）"
                % (index, len(plan), imported, skipped, failed))
        exists = asset_exists(entry["dest_pkg"], entry["dest_dir"],
                              entry["dest_name"])
        if exists and not FORCE_REIMPORT:
            skipped += 1
            if APPLY_POSTPROCESS and POSTPROCESS_EXISTING:
                done, mats = postprocess([entry["dest_pkg"]],
                                         entry["category"])
                post_done += done
                material_todo += mats
            continue
        if DRY_RUN:
            log("计划 %s -> %s [%s%s]%s" % (
                entry["rel"], entry["dest_pkg"], entry["category"],
                "/骨骼" if entry["skeletal"] else "",
                "（已存在，正式跑将跳过）" if exists else ""))
            skipped += 1
            continue
        try:
            produced = import_one(entry)
        except Exception as exc:
            failed += 1
            failures.append("%s：导入异常 %s" % (entry["rel"], exc))
            log_warn("导入失败 %s: %s" % (entry["rel"], exc))
            continue
        if not produced:
            # 导入器没报错但也没产出资产，按失败记，方便人工核对
            failed += 1
            failures.append("%s：导入无产出资产（目标 %s）"
                            % (entry["rel"], entry["dest_pkg"]))
            log_warn("导入无产出 %s -> %s" % (entry["rel"], entry["dest_pkg"]))
            continue
        imported += 1
        if APPLY_POSTPROCESS:
            done, mats = postprocess(produced, entry["category"])
            post_done += done
            material_todo += mats

    log("=" * 60)
    log("汇总：计划 %d，导入 %d，跳过 %d（已存在/干跑），失败 %d"
        % (len(plan), imported, skipped, failed))
    log("后处理资产 %d 个；材质 %d 个待手工压饱和（见脚本 TODO，"
        "AssetManifest 第 1/4 节）" % (post_done, material_todo))
    if failures:
        log_warn("失败清单（%d 条）：" % len(failures))
        for line in failures:
            log_warn("  失败 " + line)
    else:
        log("失败清单：无")
    log("提醒：①抽查一个 KayKit 角色与一个 Quaternius 幸存者的骨骼/动画/"
        "朝向；②建筑/车辆简单碰撞是否够用；③贴图 ASTC 靠打包 "
        "-cookflavor=ASTC，资产侧已设 TC_DEFAULT/上限 %d；"
        "④确认无误后把 Content 下 OpenSource/_ThirdParty 源文件挪到"
        "工程外再打包，避免包体虚胖。" % MAX_TEXTURE_SIZE_DEFAULT)


if __name__ == "__main__" or unreal is not None:
    main()

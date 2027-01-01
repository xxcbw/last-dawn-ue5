#!/usr/bin/env python3
"""把工程二进制素材打包成 base64 分片，供 GitHub 连接器快照推送。

背景：连接器 push-files 单次上限 2000 文件 / 16 MiB UTF-8 文本、无二进制。
工程 Content/ 下二进制素材约 130 MiB 推不了。本脚本把「非 UTF-8 文本文件
+ .gltf 模型 JSON（引用 .bin，须与二进制同包）」打成 tar.xz，再 base64
切成 <=14 MiB 的文本分片；CI 里 workflow 解码还原（见
.github/workflows/build-android.yml 的「还原二进制素材」步骤与
Docs/GitHubActionsBuild.md 的推送方案一节）。

用法（在工程根目录或任意目录均可）：
    python3 Tools/Packaging/make_github_shards.py [--out <分片输出目录>]
    python3 Tools/Packaging/make_github_shards.py restore <分片目录> <还原目标目录>

默认输出到工程根 ci-assets/；主智能体推送时用 --out 指向工程外暂存目录，
避免分片污染工程。每个分片单独一次 push-files（单次 16 MiB 上限），
文本文件另一次。分片与素材同为公开内容，出包后仓库转私有（用户已定口径）。
"""
import argparse
import base64
import hashlib
import io
import lzma
import os
import sys
import tarfile

SHARD_BYTES = 14 * 1024 * 1024  # 单片上限，留足 16 MiB 快照上限余量
ARCHIVE_NAME = "assets.tar.xz"
PROJECT_ROOT = os.path.abspath(os.path.join(os.path.dirname(__file__), "..", ".."))


def is_utf8_text(path):
    try:
        with open(path, "rb") as fh:
            data = fh.read()
        data.decode("utf-8")
        return b"\x00" not in data
    except (OSError, UnicodeDecodeError):
        return False


def collect_archive_files(root):
    """返回需进二进制包的相对路径：非 UTF-8 文件 + .gltf，排除缓存/同步记录。"""
    result = []
    for dirpath, dirnames, filenames in os.walk(root):
        dirnames[:] = sorted(d for d in dirnames if d != "__pycache__")
        for name in sorted(filenames):
            if name.endswith(".muse-github-snapshot-sync.json") or \
                    ".muse-github-snapshot-sync.json.tmp-" in name:
                continue
            full = os.path.join(dirpath, name)
            rel = os.path.relpath(full, root)
            if rel.startswith("ci-assets" + os.sep):
                continue  # 分片本身不进包，防递归
            if not is_utf8_text(full) or name.lower().endswith(".gltf"):
                result.append(rel)
    return sorted(result)


def build_archive(root, rel_paths):
    """内存中生成 tar.xz（固定 mtime/属主，保证可复现校验）。"""
    tar_buf = io.BytesIO()
    with tarfile.open(fileobj=tar_buf, mode="w") as tar:
        for rel in rel_paths:
            full = os.path.join(root, rel)
            info = tar.gettarinfo(full, arcname=rel.replace(os.sep, "/"))
            info.mtime = 0
            info.uid = info.gid = 0
            info.uname = info.gname = ""
            with open(full, "rb") as fh:
                tar.addfile(info, fh)
    return lzma.compress(tar_buf.getvalue(), preset=9)


def make_shards(out_dir):
    rel_paths = collect_archive_files(PROJECT_ROOT)
    total = sum(os.path.getsize(os.path.join(PROJECT_ROOT, p)) for p in rel_paths)
    print(f"二进制包文件 {len(rel_paths)} 个，原始 {total / 1048576:.2f} MiB，压缩中…")
    archive = build_archive(PROJECT_ROOT, rel_paths)
    digest = hashlib.sha256(archive).hexdigest()
    encoded = base64.b64encode(archive)
    print(f"{ARCHIVE_NAME} {len(archive) / 1048576:.2f} MiB，"
          f"base64 {len(encoded) / 1048576:.2f} MiB，sha256 {digest}")
    os.makedirs(out_dir, exist_ok=True)
    for old in os.listdir(out_dir):
        if old.startswith(ARCHIVE_NAME + ".b64.part") or old == ARCHIVE_NAME + ".sha256":
            os.remove(os.path.join(out_dir, old))
    shards = [encoded[i:i + SHARD_BYTES] for i in range(0, len(encoded), SHARD_BYTES)]
    for idx, shard in enumerate(shards, 1):
        name = f"{ARCHIVE_NAME}.b64.part{idx:02d}"
        with open(os.path.join(out_dir, name), "wb") as fh:
            fh.write(shard)
        print(f"  {name}  {len(shard) / 1048576:.2f} MiB")
    with open(os.path.join(out_dir, ARCHIVE_NAME + ".sha256"), "w", encoding="utf-8") as fh:
        fh.write(f"{digest}  {ARCHIVE_NAME}\n")
    print(f"共 {len(shards)} 片 + 校验文件，输出到 {out_dir}")
    print("推送次数：文本文件 1 次 + 每片 1 次（校验文件随最后一片或文本那次）。")
    return 0


def restore(shard_dir, target_dir):
    parts = sorted(f for f in os.listdir(shard_dir)
                   if f.startswith(ARCHIVE_NAME + ".b64.part"))
    if not parts:
        print(f"ERROR: {shard_dir} 里没有分片", file=sys.stderr)
        return 1
    encoded = b"".join(open(os.path.join(shard_dir, p), "rb").read() for p in parts)
    archive = base64.b64decode(encoded)
    digest = hashlib.sha256(archive).hexdigest()
    expected = open(os.path.join(shard_dir, ARCHIVE_NAME + ".sha256"),
                    encoding="utf-8").read().split()[0]
    if digest != expected:
        print(f"ERROR: sha256 不符（实际 {digest}，期望 {expected}），分片缺失或损坏",
              file=sys.stderr)
        return 1
    os.makedirs(target_dir, exist_ok=True)
    with tarfile.open(fileobj=io.BytesIO(lzma.decompress(archive)), mode="r:") as tar:
        members = tar.getmembers()
        tar.extractall(target_dir, filter="data")
    print(f"还原 {len(members)} 个文件到 {target_dir}，sha256 校验通过")
    return 0


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("command", nargs="?", default="make",
                        choices=["make", "restore"])
    parser.add_argument("args", nargs="*")
    parser.add_argument("--out", default=os.path.join(PROJECT_ROOT, "ci-assets"),
                        help="分片输出目录（默认工程根 ci-assets/）")
    ns = parser.parse_args()
    if ns.command == "restore":
        if len(ns.args) != 2:
            parser.error("restore 需要 <分片目录> <还原目标目录>")
        return restore(ns.args[0], ns.args[1])
    return make_shards(os.path.abspath(ns.out))


if __name__ == "__main__":
    sys.exit(main())

#!/usr/bin/env python3
"""Sync the vendored MassData core source from one upstream commit."""

import argparse
import io
import json
import os
from pathlib import Path
import re
import subprocess
import tarfile
import urllib.request

ROOT = Path(__file__).resolve().parent.parent
DESTINATION = Path("src/third_party/csm_massdata")
UPSTREAM_DIRS = {"core/include/": "include/", "core/src/": "src/"}
REQUIRED = {
    "LICENSE": b"MIT License",
    "include/csm_massdata.h": b"#ifndef CSM_MASSDATA_H",
    "src/csm_massdata.c": b"",
}
README = "README.md"
README_TEMPLATE = """# csm_massdata

MassData 共享核心的 C 源码，编进 `csm_arguments` 动态库。

- 上游：[{repo}](https://github.com/{repo})，`{ref}` 分支，commit `{commit}`
- `include/`：上游 `core/include/`
- `src/`：上游 `core/src/`
- `LICENSE`：上游 MIT 许可

构建时 CMake 生成 `CSM_MASSDATA_API` 为空的私有头文件，`CSM_*` MassData 符号不从 `csm_arguments` 导出。
本目录由 `tools/update_massdata_source.py` 同步，不手工修改。
"""
VERSION_FILES = {
    Path("CMakeLists.txt"): r"(project\(csm_arguments VERSION \d+\.\d+\.)(\d+)",
    Path("include/csm_arguments/base.h"): r"(#define CSM_ARGUMENTS_VERSION_PATCH )(\d+)",
}


def fetch(url, token):
    headers = {"User-Agent": "csm-c-arguments-updater"}
    if token:
        headers["Authorization"] = "Bearer " + token
    with urllib.request.urlopen(urllib.request.Request(url, headers=headers), timeout=120) as response:
        return response.read()


def reference_bytes(reference, path):
    result = subprocess.run(
        ["git", "show", "%s:%s" % (reference, path.as_posix())],
        cwd=ROOT, capture_output=True, check=False,
    )
    return result.stdout if result.returncode == 0 else None


def reference_files(reference):
    result = subprocess.run(
        ["git", "ls-tree", "-r", "--name-only", reference, DESTINATION.as_posix() + "/"],
        cwd=ROOT, capture_output=True, text=True, check=True,
    )
    prefix = DESTINATION.as_posix() + "/"
    return {line[len(prefix):] for line in result.stdout.splitlines() if line.startswith(prefix)}


def upstream_files(archive):
    found = {}
    with tarfile.open(fileobj=io.BytesIO(archive), mode="r:gz") as tar:
        for member in tar:
            parts = member.name.split("/", 1)
            if len(parts) != 2 or not member.isfile():
                continue
            name = None
            if parts[1] == "LICENSE":
                name = "LICENSE"
            for upstream, local in UPSTREAM_DIRS.items():
                if parts[1].startswith(upstream):
                    name = local + parts[1][len(upstream):]
            if name:
                found[name] = tar.extractfile(member).read()
    for name, magic in REQUIRED.items():
        if name not in found or not found[name].startswith(magic):
            raise SystemExit("Missing or invalid upstream file: " + name)
    if not re.search(rb"#\s*define\s+CSM_MASSDATA_ABI_VERSION\s+2u?\b",
                     found["include/csm_massdata.h"]):
        raise SystemExit("Unsupported MassData ABI version")
    return found


def bump_patch_version():
    updates = {}
    for path, pattern in VERSION_FILES.items():
        text, count = re.subn(pattern, lambda m: m.group(1) + str(int(m.group(2)) + 1),
                              (ROOT / path).read_bytes().decode("utf-8"), count=1)
        if count != 1:
            raise SystemExit("Cannot bump version in " + path.as_posix())
        updates[path] = text
    for path, text in updates.items():
        (ROOT / path).write_bytes(text.encode("utf-8"))


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--repo", default="NEVSTOP-LAB/CSM-MassData-Parameter-Support")
    parser.add_argument("--ref", default="Dev_2026Q4")
    parser.add_argument("--reference", default="HEAD")
    parser.add_argument("--archive", type=Path)
    parser.add_argument("--commit", help="upstream commit recorded with --archive")
    parser.add_argument("--bump-version", action="store_true",
                        help="increment the csm_arguments patch version when the source changes")
    args = parser.parse_args()

    if args.archive:
        commit = args.commit or args.ref
        archive = args.archive.read_bytes()
    else:
        token = os.environ.get("GH_TOKEN", "")
        info = json.loads(fetch("https://api.github.com/repos/%s/commits/%s" %
                                (args.repo, args.ref), token))
        commit = info["sha"]
        archive = fetch("https://codeload.github.com/%s/tar.gz/%s" %
                        (args.repo, commit), token)

    found = upstream_files(archive)
    stale = sorted(name for name in reference_files(args.reference)
                   if name != README and name not in found)
    changed = bool(stale) or any(reference_bytes(args.reference, DESTINATION / name) != data
                                 for name, data in found.items())
    if changed:
        for name in stale:
            (ROOT / DESTINATION / name).unlink(missing_ok=True)
        for name, data in found.items():
            path = ROOT / DESTINATION / name
            path.parent.mkdir(parents=True, exist_ok=True)
            path.write_bytes(data)
        readme = README_TEMPLATE.format(repo=args.repo, ref=args.ref, commit=commit)
        (ROOT / DESTINATION / README).write_bytes(readme.encode("utf-8"))
        if args.bump_version:
            bump_patch_version()
    if os.environ.get("GITHUB_OUTPUT"):
        with open(os.environ["GITHUB_OUTPUT"], "a", encoding="utf-8") as output:
            output.write("changed=%s\ncommit=%s\n" % (str(changed).lower(), commit))
    print("MassData %s: %s" % (commit, "updated" if changed else "unchanged"))


if __name__ == "__main__":
    main()

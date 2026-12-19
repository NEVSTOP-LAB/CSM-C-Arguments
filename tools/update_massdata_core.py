#!/usr/bin/env python3
"""Update the vendored csm_massdata core from CSM-MassData-Parameter-Support.

Downloads the source tarball through codeload.github.com, copies
core/src/csm_massdata.c, core/include/csm_massdata.h and LICENSE into
src/third_party/csm_massdata, and records the source commit in README.md.

Usage:
    python tools/update_massdata_core.py [--ref Dev_2026Q4]
"""

import argparse
import io
import json
import os
import re
import sys
import tarfile
import urllib.request

REPO = "NEVSTOP-LAB/CSM-MassData-Parameter-Support"
DEFAULT_REF = "Dev_2026Q4"

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
TARGET_DIR = os.path.join(ROOT, "src", "third_party", "csm_massdata")


def fetch(url):
    request = urllib.request.Request(url, headers={"User-Agent": "csm-c-arguments-updater"})
    with urllib.request.urlopen(request, timeout=120) as response:
        return response.read()


def source_commit(repo, ref):
    try:
        data = json.loads(fetch("https://api.github.com/repos/%s/commits/%s" % (repo, ref)).decode("utf-8"))
        return data["sha"]
    except Exception as exc:  # pragma: no cover - network diagnostics only
        print("warning: cannot resolve commit for %s@%s: %s" % (repo, ref, exc), file=sys.stderr)
        return "unknown"


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--repo", default=REPO)
    parser.add_argument("--ref", default=DEFAULT_REF)
    args = parser.parse_args()

    archive = fetch("https://codeload.github.com/%s/tar.gz/%s" % (args.repo, args.ref))
    wanted = {
        "core/src/csm_massdata.c": "csm_massdata.c",
        "core/include/csm_massdata.h": "csm_massdata.h",
        "LICENSE": "LICENSE",
    }
    found = {}
    with tarfile.open(fileobj=io.BytesIO(archive), mode="r:gz") as tar:
        for member in tar.getmembers():
            if not member.isfile():
                continue
            parts = member.name.split("/", 1)
            if len(parts) != 2:
                continue
            relative = parts[1]
            if relative in wanted:
                handle = tar.extractfile(member)
                found[relative] = handle.read() if handle is not None else b""

    missing = sorted(set(wanted) - set(found))
    if missing:
        sys.exit("missing files in %s@%s: %s" % (args.repo, args.ref, ", ".join(missing)))

    os.makedirs(TARGET_DIR, exist_ok=True)
    for relative, name in wanted.items():
        path = os.path.join(TARGET_DIR, name)
        with open(path, "wb") as handle:
            handle.write(found[relative])
        print("updated %s" % os.path.relpath(path, ROOT).replace("\\", "/"))

    commit = source_commit(args.repo, args.ref)
    readme = os.path.join(TARGET_DIR, "README.md")
    text = (
        "# csm_massdata（vendored）\n\n"
        "MassData 共享核心的 C 源码，来自 `%s` 的 `%s` 分支（commit `%s`）：\n\n"
        "- `csm_massdata.c` / `csm_massdata.h`：`core/src/csm_massdata.c`、`core/include/csm_massdata.h`\n"
        "- `LICENSE`：上游 MIT 许可\n\n"
        "CSM-C-Arguments 的 MassData 接口直接链接这份核心，与 LabVIEW / C# / Python 共享同一份环形缓冲区与区域规则。\n"
        "更新时运行 `python tools/update_massdata_core.py` 重新拉取并同步本目录。\n"
    ) % (args.repo, args.ref, commit)
    with open(readme, "w", encoding="utf-8", newline="\n") as handle:
        handle.write(text)
    print("recorded commit %s" % commit)


if __name__ == "__main__":
    main()

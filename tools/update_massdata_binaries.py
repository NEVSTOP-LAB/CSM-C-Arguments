#!/usr/bin/env python3
"""Import the MassData headers and binaries from one upstream commit."""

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
UPSTREAM = "addons/MassData-Parameter/lib/"
FILES = {
    "LICENSE": b"MIT License",
    "include/csm_massdata.h": b"#ifndef CSM_MASSDATA_H",
    "win32/csm_massdata.x86.dll": b"MZ",
    "win32/csm_massdata.x86.lib": b"!<arch>\n",
    "win64/csm_massdata.x64.dll": b"MZ",
    "win64/csm_massdata.x64.lib": b"!<arch>\n",
    "linux64/libcsm_massdata.x64.so.1": b"\x7fELF",
    "linux-arm64/libcsm_massdata.arm64.so.1": b"\x7fELF",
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


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--repo", default="NEVSTOP-LAB/CSM-MassData-Parameter-Support")
    parser.add_argument("--ref", default="Dev_2026Q4")
    parser.add_argument("--reference", default="HEAD")
    parser.add_argument("--archive", type=Path)
    args = parser.parse_args()

    if args.archive:
        commit = args.ref
        archive = args.archive.read_bytes()
    else:
        token = os.environ.get("GH_TOKEN", "")
        info = json.loads(fetch("https://api.github.com/repos/%s/commits/%s" %
                                (args.repo, args.ref), token))
        commit = info["sha"]
        archive = fetch("https://codeload.github.com/%s/tar.gz/%s" %
                        (args.repo, commit), token)

    found = {}
    with tarfile.open(fileobj=io.BytesIO(archive), mode="r:gz") as tar:
        for member in tar:
            parts = member.name.split("/", 1)
            if len(parts) != 2 or not member.isfile():
                continue
            if parts[1] == "LICENSE":
                name = "LICENSE"
            elif parts[1].startswith(UPSTREAM):
                name = parts[1][len(UPSTREAM):]
            else:
                continue
            if name in FILES:
                found[name] = tar.extractfile(member).read()

    for name, magic in FILES.items():
        if name not in found or not found[name].startswith(magic):
            raise SystemExit("Missing or invalid upstream file: " + name)
    if not re.search(rb"#\s*define\s+CSM_MASSDATA_ABI_VERSION\s+2u?\b",
                     found["include/csm_massdata.h"]):
        raise SystemExit("Unsupported MassData ABI version")

    changed = any(reference_bytes(args.reference, DESTINATION / name) != data
                  for name, data in found.items())
    if changed:
        for name, data in found.items():
            path = ROOT / DESTINATION / name
            path.parent.mkdir(parents=True, exist_ok=True)
            path.write_bytes(data)
    if os.environ.get("GITHUB_OUTPUT"):
        with open(os.environ["GITHUB_OUTPUT"], "a", encoding="utf-8") as output:
            output.write("changed=%s\ncommit=%s\n" % (str(changed).lower(), commit))
    print("MassData %s: %s" % (commit, "updated" if changed else "unchanged"))


if __name__ == "__main__":
    main()
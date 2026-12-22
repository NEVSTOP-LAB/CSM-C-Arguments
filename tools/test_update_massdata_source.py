import io
import os
from pathlib import Path
import sys
import tarfile
import tempfile
import unittest
from unittest import mock

import update_massdata_source as updater

HEADER = b"#ifndef CSM_MASSDATA_H\n#define CSM_MASSDATA_ABI_VERSION 2u\n"


def archive_for(files):
    buffer = io.BytesIO()
    with tarfile.open(fileobj=buffer, mode="w:gz") as archive:
        for name, data in files.items():
            member = tarfile.TarInfo("upstream/" + name)
            member.size = len(data)
            archive.addfile(member, io.BytesIO(data))
    return buffer.getvalue()


class UpdateMassDataSourceTests(unittest.TestCase):
    def setUp(self):
        self.upstream = {
            "LICENSE": b"MIT License\n",
            "core/include/csm_massdata.h": HEADER,
            "core/src/csm_massdata.c": b"int x;\n",
            "core/src/csm_simulation.h": b"/* sim */\n",
            "core/CMakeLists.txt": b"project(csm_massdata C)\n",
        }
        self.local = {
            "LICENSE": b"MIT License\n",
            "include/csm_massdata.h": HEADER,
            "src/csm_massdata.c": b"int x;\n",
            "src/csm_simulation.h": b"/* sim */\n",
            "README.md": b"old\n",
        }
        temp = tempfile.TemporaryDirectory()
        self.addCleanup(temp.cleanup)
        self.root = Path(temp.name)
        (self.root / "include/csm_arguments").mkdir(parents=True)
        (self.root / "CMakeLists.txt").write_bytes(b"project(csm_arguments VERSION 0.2.2 LANGUAGES C)\r\n")
        (self.root / "include/csm_arguments/base.h").write_bytes(
            b"#define CSM_ARGUMENTS_VERSION_MINOR 2\n#define CSM_ARGUMENTS_VERSION_PATCH 2\n")

    def run_update(self, *extra, error=None):
        archive = self.root / "upstream.tar.gz"
        archive.write_bytes(archive_for(self.upstream))
        arguments = ["updater", "--archive", str(archive), "--commit", "abc123"] + list(extra)
        destination = self.root / updater.DESTINATION
        with mock.patch.object(sys, "argv", arguments), \
             mock.patch.dict(os.environ, {"GITHUB_OUTPUT": ""}), \
             mock.patch.object(updater, "ROOT", self.root), \
             mock.patch.object(updater, "reference_files", return_value=set(self.local)), \
             mock.patch.object(updater, "reference_bytes",
                               side_effect=lambda _ref, path: self.local.get(
                                   path.relative_to(updater.DESTINATION).as_posix())):
            if error:
                with self.assertRaisesRegex(SystemExit, error):
                    updater.main()
            else:
                updater.main()
        if not destination.exists():
            return {}
        return {path.relative_to(destination).as_posix(): path.read_bytes()
                for path in destination.rglob("*") if path.is_file()}

    def test_skips_unchanged_source(self):
        self.assertEqual(self.run_update(), {})

    def test_syncs_all_files_and_records_commit(self):
        self.upstream["core/src/csm_massdata.c"] = b"int y;\n"
        self.upstream["core/src/extra.h"] = b"/* new */\n"
        written = self.run_update()
        self.assertEqual(written["src/csm_massdata.c"], b"int y;\n")
        self.assertEqual(written["src/extra.h"], b"/* new */\n")
        self.assertEqual(written["include/csm_massdata.h"], HEADER)
        self.assertNotIn("CMakeLists.txt", written)
        self.assertIn(b"`abc123`", written["README.md"])

    def test_removes_files_missing_upstream(self):
        del self.upstream["core/src/csm_simulation.h"]
        stale = self.root / updater.DESTINATION / "src/csm_simulation.h"
        stale.parent.mkdir(parents=True)
        stale.write_bytes(b"/* sim */\n")
        written = self.run_update()
        self.assertNotIn("src/csm_simulation.h", written)
        self.assertIn("README.md", written)

    def test_rejects_missing_source_before_writing(self):
        del self.upstream["core/src/csm_massdata.c"]
        self.assertEqual(self.run_update(error="Missing or invalid"), {})

    def test_rejects_wrong_abi(self):
        self.upstream["core/include/csm_massdata.h"] = b"#ifndef CSM_MASSDATA_H\n#define CSM_MASSDATA_ABI_VERSION 3u\n"
        self.assertEqual(self.run_update(error="Unsupported MassData ABI"), {})

    def test_bumps_patch_version_only_when_changed(self):
        self.run_update("--bump-version")
        self.assertIn(b"VERSION 0.2.2 ", (self.root / "CMakeLists.txt").read_bytes())
        self.upstream["core/src/csm_massdata.c"] = b"int y;\n"
        self.run_update("--bump-version")
        self.assertEqual((self.root / "CMakeLists.txt").read_bytes(),
                         b"project(csm_arguments VERSION 0.2.3 LANGUAGES C)\r\n")
        self.assertEqual((self.root / "include/csm_arguments/base.h").read_bytes(),
                         b"#define CSM_ARGUMENTS_VERSION_MINOR 2\n#define CSM_ARGUMENTS_VERSION_PATCH 3\n")


if __name__ == "__main__":
    unittest.main()

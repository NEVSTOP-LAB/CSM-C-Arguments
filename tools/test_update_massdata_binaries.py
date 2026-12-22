import io
import os
from pathlib import Path
import sys
import tarfile
import unittest
from unittest import mock

import update_massdata_binaries as updater


def archive_for(files):
    buffer = io.BytesIO()
    with tarfile.open(fileobj=buffer, mode="w:gz") as archive:
        for name, data in files.items():
            path = "LICENSE" if name == "LICENSE" else updater.UPSTREAM + name
            member = tarfile.TarInfo("upstream/" + path)
            member.size = len(data)
            archive.addfile(member, io.BytesIO(data))
    return buffer.getvalue()


class UpdateMassDataTests(unittest.TestCase):
    def setUp(self):
        self.files = dict(updater.FILES)
        self.files["include/csm_massdata.h"] += b"\n#define CSM_MASSDATA_ABI_VERSION 2u\n"

    def run_update(self, files, reference, error=None):
        arguments = ["updater", "--archive", "upstream.tar.gz", "--ref", "test"]
        with mock.patch.object(sys, "argv", arguments), \
             mock.patch.dict(os.environ, {"GITHUB_OUTPUT": ""}), \
             mock.patch.object(Path, "read_bytes", return_value=archive_for(files)), \
             mock.patch.object(Path, "mkdir"), \
             mock.patch.object(Path, "write_bytes") as write, \
             mock.patch.object(updater, "reference_bytes", side_effect=reference):
            if error:
                with self.assertRaisesRegex(SystemExit, error):
                    updater.main()
                write.assert_not_called()
                return 0
            updater.main()
            return write.call_count

    def test_imports_all_files_when_any_changes(self):
        self.assertEqual(self.run_update(self.files, lambda *_: None), len(self.files))

    def test_skips_unchanged_files(self):
        def reference(_reference, path):
            return self.files[path.relative_to(updater.DESTINATION).as_posix()]

        self.assertEqual(self.run_update(self.files, reference), 0)

    def test_rejects_missing_file_before_writing(self):
        del self.files["win32/csm_massdata.x86.dll"]
        self.run_update(self.files, lambda *_: None, "Missing or invalid")

    def test_rejects_wrong_abi(self):
        self.files["include/csm_massdata.h"] = b"#ifndef CSM_MASSDATA_H\n#define CSM_MASSDATA_ABI_VERSION 3u"
        self.run_update(self.files, lambda *_: None, "Unsupported MassData ABI")

    def test_rejects_invalid_binary_before_writing(self):
        self.files["linux64/libcsm_massdata.x64.so.1"] = b"not an ELF"
        self.run_update(self.files, lambda *_: None, "Missing or invalid")


if __name__ == "__main__":
    unittest.main()
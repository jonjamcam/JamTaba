"""Source-only checks for the packaging gates. No Mac SDK or compiler needed."""
import tempfile
import unittest
from pathlib import Path
from unittest.mock import patch

import universal as u


class PackagingTests(unittest.TestCase):
    def setUp(self):
        tmp = tempfile.TemporaryDirectory()
        self.addCleanup(tmp.cleanup)
        self.root = Path(tmp.name)
        self.main = self.root / "MacOS/Plugin"
        self.lib = self.root / "Frameworks/QtCore"
        for path in (self.main, self.lib):
            path.parent.mkdir()
            path.write_bytes(bytes.fromhex("cffaedfe"))

    def test_qtcore_bundle(self):
        original = self.root / "source/QtCore.framework/Versions/5/QtCore"
        info = original.parent / "Resources/Info.plist"
        info.parent.mkdir(parents=True)
        info.write_bytes(u.plistlib.dumps({"CFBundleIdentifier": "org.qt-project.QtCore"}))
        base = self.root / "Frameworks"
        dest = u.library_destination(base, original)
        dest.write_bytes(b"test")
        self.assertEqual(u.library_destination(base, original), dest)
        self.assertEqual((base / "QtCore.framework/QtCore").resolve(), dest.resolve())
        self.assertEqual((base / "QtCore.framework/Resources/Info.plist").read_bytes(), info.read_bytes())

    def test_dependencies_ignore_id_and_system(self):
        with patch.object(u, "run", side_effect=[
                "file:\n @rpath/QtGui (compatibility version 5)\n /usr/lib/libc.dylib (compatibility version 1)\n @loader_path/QtCore (compatibility version 5)",
                "file:\n@rpath/QtGui"]):
            self.assertEqual(u.dependencies(self.main, "arm64"), ["@loader_path/QtCore"])

    def test_audit_both_slices(self):
        with patch.object(u, "run", return_value="arm64 x86_64"), patch.object(
                u, "dependencies", return_value=["@loader_path/../Frameworks/QtCore"]) as deps:
            u.audit(self.root, self.main)
            self.assertEqual({c.args[1] for c in deps.call_args_list}, u.CPUS)

    def test_thin_artifact_fails(self):
        with patch.object(u, "run", return_value="arm64"), self.assertRaises(RuntimeError):
            u.audit(self.root, self.main)

    def test_external_library_fails(self):
        with patch.object(u, "run", return_value="arm64 x86_64"), patch.object(
                u, "dependencies", return_value=["/opt/homebrew/lib/libogg.dylib"]), self.assertRaises(RuntimeError):
            u.audit(self.root, self.main)

    def test_different_trees_fail(self):
        with self.assertRaises(RuntimeError):
            u.merge(self.root, self.root / "missing", self.root / "result")

    def test_independent_products(self):
        for key, bundle in zip(("app", "au", "vst3"), u.PRODUCTS):
            self.assertEqual(u.selected(key), (bundle,))
        self.assertEqual(u.selected(None), u.PRODUCTS)
        with self.assertRaises(KeyError):
            u.selected("unknown")

    def test_deployment_metadata(self):
        for command in ("cmd LC_BUILD_VERSION\n minos 14.2", "cmd LC_VERSION_MIN_MACOSX\n cmdsize 16\n version 14.2"):
            with patch.object(u, "run", return_value=command):
                self.assertEqual(u.minimum(self.main, "arm64"), (14, 2))


if __name__ == "__main__":
    unittest.main()

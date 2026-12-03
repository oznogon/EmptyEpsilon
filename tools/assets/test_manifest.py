#!/usr/bin/env python3
"""Tests for tools/assets/manifest.py.

Run from the EmptyEpsilon directory:

    python3 -m unittest discover -s tools/assets -p 'test_*.py' -v
"""

import hashlib
import json
import os
import subprocess
import sys
import tempfile
import unittest
from pathlib import Path

import manifest

SCRIPT = Path(__file__).resolve().parent / "manifest.py"
SHIPPED_GROUPS = Path(__file__).resolve().parent / "groups.json"

LOCALE_EN = b"msgid \"Hello\"\nmsgstr \"Hello\"\n"
LOCALE_DE = b"msgid \"Hello\"\nmsgstr \"Hallo\"\n"
THEME = b"[theme]\nname=default\n"
FONT = b"not-really-a-font"
ICON = b"\x89PNG\r\n\x1a\nicon"
LOGO = b"\x89PNG\r\n\x1a\nlogo"
PACK = b"PACK\x00\x00\x00\x01"


def sha256(data):
    return hashlib.sha256(data).hexdigest()


class ManifestTestBase(unittest.TestCase):
    def setUp(self):
        self._tmp = tempfile.TemporaryDirectory(prefix="ee-assets-")
        self.tmp = Path(self._tmp.name)
        self.root = self.tmp / "EmptyEpsilon"
        self._write_fixture_tree(self.root)

    def tearDown(self):
        self._tmp.cleanup()

    def _write_fixture_tree(self, root):
        files = {
            "resources/locale/main.en_US.po": LOCALE_EN,
            "resources/locale/main.de.po": LOCALE_DE,
            # Backup and OS metadata must be ignored.
            "resources/locale/main.de.po~": b"old translation",
            "resources/gui/default.theme.txt": THEME,
            "resources/gui/fonts/Test.ttf": FONT,
            "resources/gui/icons/ship.png": ICON,
            "resources/gui/widget/slider.png": ICON,
            "resources/gui/.DS_Store": b"junk",
            "resources/.DS_Store": b"junk",
            "resources/logo.png": LOGO,
            "resources/images/radar.png": ICON,
            "resources/cursors/cursor.png": ICON,
            "resources/radar/blip.png": ICON,
            "resources/sfx/laser.wav": b"RIFF laser",
            "resources/audio/scenario/hello.ogg": b"OggS voice",
            "resources/music/title/theme.ogg": b"OggS music",
            "resources/mesh/ship/hull.obj": b"v 0 0 0\n",
            "resources/texture/beam.png": ICON,
            "resources/planets/gas.png": ICON,
            "resources/skybox/default/px.png": ICON,
            # Present in the tree but in no configured group on purpose.
            "resources/shaders/unused.glsl": b"// unused",
            "packs/Angryfly.pack": PACK,
            "packs/msgamedev-1.pack": PACK + b"2",
        }
        for rel_path, data in files.items():
            path = root / rel_path
            path.parent.mkdir(parents=True, exist_ok=True)
            path.write_bytes(data)

    def shipped_config(self):
        return manifest.load_group_config(SHIPPED_GROUPS)

    def build(self, config=None, base_url=None, warnings=None):
        if warnings is None:
            warnings = []
        if config is None:
            config = self.shipped_config()
        return manifest.build_manifest(
            self.root, config, base_url=base_url, warn=warnings.append
        ), warnings

    def write_config(self, groups, exclude=None):
        path = self.tmp / "groups-test.json"
        document = {"version": 1, "groups": groups}
        if exclude is not None:
            document["exclude"] = exclude
        path.write_text(json.dumps(document), encoding="utf-8")
        return manifest.load_group_config(path)

    def run_cli(self, *args, cwd=None):
        return subprocess.run(
            [sys.executable, str(SCRIPT)] + [str(arg) for arg in args],
            cwd=str(cwd or self.tmp),
            stdout=subprocess.PIPE,
            stderr=subprocess.PIPE,
            text=True,
        )

    @staticmethod
    def group_map(document):
        return {group["id"]: group for group in document["groups"]}

    @staticmethod
    def file_paths(group):
        return [entry["path"] for entry in group["files"]]


class ManifestContentTests(ManifestTestBase):
    def test_group_contents_and_paths(self):
        document, warnings = self.build()
        groups = self.group_map(document)

        self.assertEqual(
            sorted(groups),
            [
                "core",
                "gui",
                "mesh",
                "mode:angryfly",
                "mode:msgamedev-1",
                "music",
                "sfx",
                "skybox",
                "voice",
            ],
        )
        self.assertEqual(
            self.file_paths(groups["core"]),
            [
                "resources/gui/default.theme.txt",
                "resources/gui/fonts/Test.ttf",
                "resources/locale/main.de.po",
                "resources/locale/main.en_US.po",
                "resources/logo.png",
            ],
        )
        self.assertEqual(
            self.file_paths(groups["gui"]),
            [
                "resources/cursors/cursor.png",
                "resources/gui/icons/ship.png",
                "resources/gui/widget/slider.png",
                "resources/images/radar.png",
                "resources/radar/blip.png",
            ],
        )
        self.assertEqual(
            self.file_paths(groups["music"]), ["resources/music/title/theme.ogg"]
        )
        self.assertEqual(
            self.file_paths(groups["sfx"]), ["resources/sfx/laser.wav"]
        )
        self.assertEqual(
            self.file_paths(groups["voice"]), ["resources/audio/scenario/hello.ogg"]
        )
        self.assertEqual(
            self.file_paths(groups["mesh"]),
            [
                "resources/mesh/ship/hull.obj",
                "resources/planets/gas.png",
                "resources/texture/beam.png",
            ],
        )
        self.assertEqual(
            self.file_paths(groups["skybox"]),
            ["resources/skybox/default/px.png"],
        )
        self.assertEqual(
            self.file_paths(groups["mode:angryfly"]), ["packs/Angryfly.pack"]
        )
        self.assertEqual(
            self.file_paths(groups["mode:msgamedev-1"]),
            ["packs/msgamedev-1.pack"],
        )
        self.assertEqual(warnings, [])

    def test_excluded_and_ungrouped_files_are_absent(self):
        document, _ = self.build()
        all_paths = {
            entry["path"]
            for group in document["groups"]
            for entry in group["files"]
        }
        self.assertNotIn("resources/locale/main.de.po~", all_paths)
        self.assertNotIn("resources/gui/.DS_Store", all_paths)
        self.assertNotIn("resources/.DS_Store", all_paths)
        self.assertNotIn("resources/shaders/unused.glsl", all_paths)
        # Core owns fonts and theme files; gui must not duplicate them.
        gui_paths = set(self.file_paths(self.group_map(document)["gui"]))
        self.assertNotIn("resources/gui/fonts/Test.ttf", gui_paths)
        self.assertNotIn("resources/gui/default.theme.txt", gui_paths)

    def test_hashes_and_sizes_match_file_bytes(self):
        document, _ = self.build()
        entries = [
            entry
            for group in document["groups"]
            for entry in group["files"]
        ]
        self.assertTrue(entries)
        for entry in entries:
            data = (self.root / entry["path"]).read_bytes()
            self.assertEqual(entry["size"], len(data), entry["path"])
            self.assertEqual(entry["sha256"], sha256(data), entry["path"])

    def test_group_bytes_totals(self):
        document, _ = self.build()
        for group in document["groups"]:
            self.assertEqual(
                group["bytes"],
                sum(entry["size"] for entry in group["files"]),
                group["id"],
            )

    def test_files_and_groups_are_sorted(self):
        document, _ = self.build()
        ids = [group["id"] for group in document["groups"]]
        self.assertEqual(ids, sorted(ids))
        for group in document["groups"]:
            paths = self.file_paths(group)
            self.assertEqual(paths, sorted(paths), group["id"])

    def test_paths_are_posix_and_relative(self):
        document, _ = self.build()
        for group in document["groups"]:
            for entry in group["files"]:
                path = entry["path"]
                self.assertNotIn("\\", path)
                self.assertFalse(path.startswith("/"))
                self.assertNotIn("..", path.split("/"))

    def test_base_url_is_optional_and_normalized(self):
        document, _ = self.build()
        self.assertNotIn("base_url", document)

        document, _ = self.build(base_url="https://cdn.example/ee/assets/")
        self.assertEqual(document["base_url"], "https://cdn.example/ee/assets")


class ManifestOptionalInputTests(ManifestTestBase):
    def test_missing_optional_group_is_skipped_with_warning(self):
        config = self.write_config(
            {
                "core": {"required": True, "include": ["resources/locale"]},
                "music": {"required": False, "include": ["resources/does-not-exist"]},
            }
        )
        document, warnings = self.build(config)
        groups = self.group_map(document)
        self.assertEqual(sorted(groups), ["core"])
        self.assertTrue(
            any("group 'music'" in message for message in warnings), warnings
        )
        self.assertTrue(
            any("does not exist" in message for message in warnings), warnings
        )

    def test_optional_empty_directory_is_omitted_with_warning(self):
        (self.root / "resources/empty").mkdir(parents=True)
        config = self.write_config(
            {
                "core": {"required": True, "include": ["resources/locale"]},
                "skybox": {"required": False, "include": ["resources/empty"]},
            }
        )
        document, warnings = self.build(config)
        self.assertEqual(sorted(self.group_map(document)), ["core"])
        self.assertTrue(any("group 'skybox'" in message for message in warnings))

    def test_missing_required_group_fails(self):
        config = self.write_config(
            {"core": {"required": True, "include": ["resources/missing"]}}
        )
        with self.assertRaises(manifest.ManifestError):
            self.build(config)

    def test_required_group_with_no_files_fails(self):
        (self.root / "resources/empty").mkdir(parents=True)
        config = self.write_config(
            {"core": {"required": True, "include": ["resources/empty"]}}
        )
        with self.assertRaises(manifest.ManifestError):
            self.build(config)

    def test_missing_root_fails(self):
        with self.assertRaises(manifest.ManifestError):
            manifest.build_manifest(
                self.tmp / "nope", self.shipped_config(), warn=lambda _: None
            )


class ManifestConfigTests(ManifestTestBase):
    def test_duplicate_file_across_groups_fails(self):
        config = self.write_config(
            {
                "core": {"required": True, "include": ["resources/locale"]},
                "gui": {"required": True, "include": ["resources/locale"]},
            }
        )
        with self.assertRaises(manifest.ManifestError):
            self.build(config)

    def test_unknown_group_key_fails(self):
        path = self.tmp / "groups-unknown.json"
        path.write_text(
            json.dumps(
                {
                    "version": 1,
                    "groups": {
                        "core": {
                            "required": True,
                            "include": ["resources/locale"],
                            "includes": ["typo"],
                        }
                    },
                }
            ),
            encoding="utf-8",
        )
        with self.assertRaises(manifest.ManifestError):
            manifest.load_group_config(path)

    def test_parent_path_rejected(self):
        path = self.tmp / "groups-parent.json"
        path.write_text(
            json.dumps(
                {"version": 1, "groups": {"core": {"include": ["../outside"]}}}
            ),
            encoding="utf-8",
        )
        with self.assertRaises(manifest.ManifestError):
            manifest.load_group_config(path)

    def test_symlinks_are_not_followed(self):
        if not hasattr(os, "symlink"):
            self.skipTest("symlinks unsupported")
        outside = self.tmp / "outside"
        outside.mkdir()
        (outside / "secret.po").write_bytes(b"secret")
        (outside / "secret.txt").write_bytes(b"secret")
        try:
            (self.root / "resources/locale/link.po").symlink_to(
                outside / "secret.po"
            )
            (self.root / "resources/mesh/linkdir").symlink_to(outside)
        except OSError as error:
            self.skipTest("cannot create symlink: %s" % error)

        document, _ = self.build()
        all_paths = {
            entry["path"]
            for group in document["groups"]
            for entry in group["files"]
        }
        self.assertNotIn("resources/locale/link.po", all_paths)
        self.assertNotIn("resources/mesh/linkdir/secret.txt", all_paths)

    def test_shipped_config_is_valid_and_has_expected_groups(self):
        config = manifest.load_group_config(SHIPPED_GROUPS)
        ids = set(config["groups"])
        self.assertTrue({"core", "gui", "music", "mesh", "skybox"} <= ids)
        self.assertIn("mode:*", ids)
        self.assertEqual(config["groups"]["mode:*"]["expand"], "stem")


class ManifestCliTests(ManifestTestBase):
    def test_cli_writes_manifest(self):
        out = self.tmp / "out" / "manifest.json"
        result = self.run_cli(
            "--root", self.root, "--out", out, "--groups", SHIPPED_GROUPS
        )
        self.assertEqual(result.returncode, 0, result.stderr)
        self.assertTrue(out.is_file())
        document = manifest.load_manifest(out)
        self.assertEqual(document["version"], 1)
        self.assertEqual(sorted(self.group_map(document)), [
            "core",
            "gui",
            "mesh",
            "mode:angryfly",
            "mode:msgamedev-1",
            "music",
            "sfx",
            "skybox",
            "voice",
        ])

    def test_check_accepts_matching_manifest(self):
        out = self.tmp / "manifest.json"
        generated = self.run_cli(
            "--root", self.root, "--out", out, "--groups", SHIPPED_GROUPS
        )
        self.assertEqual(generated.returncode, 0, generated.stderr)

        checked = self.run_cli(
            "--root", self.root, "--out", out, "--groups", SHIPPED_GROUPS, "--check"
        )
        self.assertEqual(checked.returncode, 0, checked.stderr)
        self.assertIn("up to date", checked.stdout)

    def test_check_detects_modified_file(self):
        out = self.tmp / "manifest.json"
        generated = self.run_cli(
            "--root", self.root, "--out", out, "--groups", SHIPPED_GROUPS
        )
        self.assertEqual(generated.returncode, 0, generated.stderr)

        (self.root / "resources/logo.png").write_bytes(LOGO + b"changed")

        checked = self.run_cli(
            "--root", self.root, "--out", out, "--groups", SHIPPED_GROUPS, "--check"
        )
        self.assertEqual(checked.returncode, 1)
        self.assertIn("drift:", checked.stderr)
        self.assertIn("resources/logo.png", checked.stderr)

    def test_check_detects_added_and_removed_files(self):
        out = self.tmp / "manifest.json"
        generated = self.run_cli(
            "--root", self.root, "--out", out, "--groups", SHIPPED_GROUPS
        )
        self.assertEqual(generated.returncode, 0, generated.stderr)

        (self.root / "resources/music/title/new.ogg").write_bytes(b"new")
        (self.root / "resources/gui/icons/ship.png").unlink()

        checked = self.run_cli(
            "--root", self.root, "--out", out, "--groups", SHIPPED_GROUPS, "--check"
        )
        self.assertEqual(checked.returncode, 1)
        self.assertIn("resources/music/title/new.ogg", checked.stderr)
        self.assertIn("resources/gui/icons/ship.png", checked.stderr)

    def test_check_missing_manifest_fails(self):
        checked = self.run_cli(
            "--root",
            self.root,
            "--out",
            self.tmp / "absent.json",
            "--groups",
            SHIPPED_GROUPS,
            "--check",
        )
        self.assertEqual(checked.returncode, 2)
        self.assertIn("cannot read manifest", checked.stderr)

    def test_missing_required_input_via_cli_returns_two(self):
        config = self.tmp / "groups-required.json"
        config.write_text(
            json.dumps(
                {
                    "version": 1,
                    "groups": {
                        "core": {
                            "required": True,
                            "include": ["resources/missing"],
                        }
                    },
                }
            ),
            encoding="utf-8",
        )
        result = self.run_cli(
            "--root", self.root, "--out", self.tmp / "out.json", "--groups", config
        )
        self.assertEqual(result.returncode, 2)
        self.assertIn("required group", result.stderr)

    def test_check_compares_base_url_only_when_requested(self):
        out = self.tmp / "manifest.json"
        generated = self.run_cli(
            "--root",
            self.root,
            "--out",
            out,
            "--groups",
            SHIPPED_GROUPS,
            "--base-url",
            "https://cdn.example/ee/",
        )
        self.assertEqual(generated.returncode, 0, generated.stderr)
        document = manifest.load_manifest(out)
        self.assertEqual(document["base_url"], "https://cdn.example/ee")

        # No --base-url: base_url is intentionally ignored by --check.
        checked = self.run_cli(
            "--root", self.root, "--out", out, "--groups", SHIPPED_GROUPS, "--check"
        )
        self.assertEqual(checked.returncode, 0, checked.stderr)

        drifted = self.run_cli(
            "--root",
            self.root,
            "--out",
            out,
            "--groups",
            SHIPPED_GROUPS,
            "--base-url",
            "https://other.example/ee",
            "--check",
        )
        self.assertEqual(drifted.returncode, 1)
        self.assertIn("base_url", drifted.stderr)


class ManifestDeterminismTests(ManifestTestBase):
    def test_build_is_deterministic_in_process(self):
        first, _ = self.build()
        second, _ = self.build()
        self.assertEqual(manifest.manifest_bytes(first), manifest.manifest_bytes(second))

    def test_cli_output_is_byte_identical_across_runs(self):
        out_a = self.tmp / "a.json"
        out_b = self.tmp / "b.json"
        for out in (out_a, out_b):
            result = self.run_cli(
                "--root", self.root, "--out", out, "--groups", SHIPPED_GROUPS
            )
            self.assertEqual(result.returncode, 0, result.stderr)
        self.assertEqual(out_a.read_bytes(), out_b.read_bytes())

    def test_json_keys_are_sorted(self):
        document, _ = self.build()
        text = manifest.manifest_bytes(document).decode("utf-8")
        parsed = json.loads(text)
        # Re-serialize with the same canonical settings: identical means keys
        # were emitted in sorted order throughout.
        self.assertEqual(
            text,
            json.dumps(parsed, indent=2, sort_keys=True) + "\n",
        )


if __name__ == "__main__":
    unittest.main()

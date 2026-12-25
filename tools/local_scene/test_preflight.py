"""Synthetic reference checks. No production or private content."""
from __future__ import annotations

import hashlib
import json
import os
from pathlib import Path
import shutil
import stat
import subprocess
import sys
import tempfile
import unittest
from unittest import mock

import preflight


@unittest.skipUnless(preflight._flags_available(), "safe descriptor opens unavailable")
class PreflightTests(unittest.TestCase):
    def setUp(self) -> None:
        self.temp = tempfile.TemporaryDirectory()
        self.addCleanup(self.temp.cleanup)
        self.base = Path(self.temp.name).resolve()
        self.local = self.base / "local"
        self.local.mkdir(mode=0o700)
        self.root = self.base / "refs"
        self.root.mkdir()
        self.manifest = {
            "schema_version": 1, "enabled": True, "mode": "development",
            "provenance": {
                "asset_set_id": "fixture-set", "project_id": "fixture-project",
                "source_game_commit": "a" * 40, "source_state": "local-modified",
                "engine_commit": "b" * 40, "engine_version": None,
                "runtime_abi": "fixture-abi", "scene_format": "fixture-format",
            },
            "roots": {"fixture": str(self.root)},
            "assets": [],
            "references": {
                "source_scene": "one", "scene_payload": "two",
                "identity": "meta", "qualification_receipt": None,
            },
        }
        self.asset("one", "scene", "one.txt", b"synthetic scene\n")
        self.asset("two", "cooked-scene", "two.txt", b"synthetic payload\n")
        self.asset("meta", "identity", "meta.json", self.identity_bytes())
        self.save()

    def identity_bytes(self) -> bytes:
        return json.dumps({"schema_version": 1, "provenance": self.manifest["provenance"]}).encode()

    def asset(self, ident: str, kind: str, path: str, data: bytes) -> None:
        (self.root / path).write_bytes(data)
        self.manifest["assets"].append({
            "id": ident, "kind": kind, "root": "fixture", "path": path,
            "size_bytes": len(data), "sha256": hashlib.sha256(data).hexdigest(),
            "license_class": "internal-only",
        })

    def update(self, index: int, data: bytes) -> None:
        a = self.manifest["assets"][index]
        (self.root / a["path"]).write_bytes(data)
        a.update(size_bytes=len(data), sha256=hashlib.sha256(data).hexdigest())

    def save(self) -> None:
        (self.local / "manifest.json").write_text(json.dumps(self.manifest))

    def blocked(self, code: str, *, save: bool = True) -> dict:
        if save:
            self.save()
        result = preflight.check(self.local)
        self.assertEqual(result["status"], "BLOCKED")
        self.assertEqual(result["code"], code)
        self.assertFalse(result["playable"])
        return result

    def qualified(self) -> None:
        self.manifest["mode"] = "qualified"
        self.manifest["provenance"].update(engine_version="1.2.3-rc.1", source_state="clean")
        self.update(2, self.identity_bytes())
        self.manifest["references"]["qualification_receipt"] = "receipt"
        p = self.manifest["provenance"]
        self.asset("receipt", "qualification-receipt", "receipt.json",
                   json.dumps({
                       "schema_version": 1, "engine_commit": p["engine_commit"],
                       "engine_version": p["engine_version"],
                       "checks": {"native-macos": "passed", "native-windows": "passed",
                                  "renderer-asset-pipeline": "passed"},
                   }).encode())
        self.save()

    def test_success_development_only(self) -> None:
        self.assertEqual(preflight.check(self.local), {
            "status": "VERIFIED_LOCAL_METADATA_DEVELOPMENT", "assets_verified": 3,
            "playable": False, "native_abi_tested": False,
            "upstream_qualification_verified": False,
        })

    def test_success_qualified_receipt_only(self) -> None:
        self.qualified()
        self.assertEqual(preflight.check(self.local), {
            "status": "VERIFIED_LOCAL_METADATA_QUALIFIED_RECEIPT", "assets_verified": 4,
            "playable": False, "native_abi_tested": False,
            "upstream_qualification_verified": False,
        })

    def test_init_disabled_exclusive_and_private(self) -> None:
        fresh = self.base / "fresh"
        self.assertEqual(preflight.init(fresh)["status"], "CREATED_DISABLED_TEMPLATE")
        p = fresh / "manifest.json"
        first = p.read_bytes()
        self.assertEqual(stat.S_IMODE(p.stat().st_mode) & 0o077, 0)
        self.assertEqual(stat.S_IMODE(fresh.stat().st_mode) & 0o077, 0)
        self.assertEqual(preflight.check(fresh)["code"], "DISABLED")
        self.assertEqual(preflight.init(fresh)["code"], "MANIFEST_ALREADY_EXISTS")
        self.assertEqual(p.read_bytes(), first)

    def test_manifest_missing(self) -> None:
        (self.local / "manifest.json").unlink()
        self.blocked("MANIFEST_UNAVAILABLE_OR_UNSAFE", save=False)

    def test_disabled(self) -> None:
        self.manifest["enabled"] = False
        self.blocked("DISABLED")

    def test_duplicate_json_key(self) -> None:
        (self.local / "manifest.json").write_text('{"schema_version":1,"schema_version":1}')
        self.blocked("DUPLICATE_JSON_KEY", save=False)

    def test_malformed_json(self) -> None:
        (self.local / "manifest.json").write_bytes(b"{")
        self.blocked("INVALID_JSON", save=False)

    def test_invalid_json_numeric_constant(self) -> None:
        (self.local / "manifest.json").write_bytes(b'{"bad": NaN}')
        self.blocked("INVALID_JSON", save=False)

    def test_manifest_schema_bool(self) -> None:
        self.manifest["schema_version"] = True
        self.blocked("MANIFEST_SCHEMA")

    def test_expected_exact_source_commit(self) -> None:
        self.manifest["provenance"]["source_game_commit"] = "latest"
        self.blocked("INVALID_COMMIT")

    def test_zero_commit_rejected(self) -> None:
        self.manifest["provenance"]["engine_commit"] = "0" * 40
        self.blocked("INVALID_COMMIT")

    def test_development_cannot_claim_version(self) -> None:
        self.manifest["provenance"]["engine_version"] = "1.2.3"
        self.blocked("DEVELOPMENT_VERSION_NOT_NULL")

    def test_development_cannot_claim_qualification(self) -> None:
        self.manifest["references"]["qualification_receipt"] = "meta"
        self.blocked("DEVELOPMENT_QUALIFICATION_FORBIDDEN")

    def test_qualified_requires_clean_source(self) -> None:
        self.qualified()
        self.manifest["provenance"]["source_state"] = "local-modified"
        self.blocked("QUALIFIED_SOURCE_NOT_CLEAN")

    def test_qualified_requires_valid_semver(self) -> None:
        self.qualified()
        self.manifest["provenance"]["engine_version"] = "01.2.3"
        self.blocked("INVALID_ENGINE_VERSION")

    def test_semver_validates_actual_identifier_rules(self) -> None:
        for valid in ("0.0.0", "1.2.3-alpha.1", "1.2.3-x0.1+build.001",
                      "1.0.0-beta-1"):
            self.assertTrue(preflight._semver(valid))
        for invalid in ("v1.2.3", "1.2", "1.2.3-01", "1.2.3-",
                        "1.2.3+bad..value", "01.2.3"):
            self.assertFalse(preflight._semver(invalid))

    def test_qualified_requires_receipt(self) -> None:
        self.qualified()
        self.manifest["references"]["qualification_receipt"] = None
        self.blocked("REFERENCE_KIND_MISMATCH")

    def test_qualified_mismatched_receipt_fails_even_with_correct_digest(self) -> None:
        self.qualified()
        receipt = json.loads((self.root / "receipt.json").read_bytes())
        receipt["checks"]["native-macos"] = "pending"
        self.update(3, json.dumps(receipt).encode())
        self.blocked("QUALIFICATION_MISMATCH")

    def test_identity_mismatch_fails_even_with_correct_digest(self) -> None:
        receipt = json.loads(self.identity_bytes())
        receipt["provenance"]["runtime_abi"] = "different-abi"
        self.update(2, json.dumps(receipt).encode())
        self.blocked("IDENTITY_MISMATCH")

    def test_asset_missing(self) -> None:
        (self.root / "two.txt").unlink()
        result = self.blocked("ASSET_UNAVAILABLE_OR_UNSAFE")
        self.assertEqual(result["asset_index"], 1)
        self.assertEqual(result["assets_verified"], 1)

    def test_asset_wrong_size(self) -> None:
        (self.root / "one.txt").write_bytes(b"x")
        self.blocked("ASSET_SIZE_MISMATCH")

    def test_asset_wrong_hash_same_size(self) -> None:
        p = self.root / "one.txt"
        p.write_bytes(b"x" * p.stat().st_size)
        self.blocked("ASSET_DIGEST_MISMATCH")

    def test_bool_size_rejected(self) -> None:
        self.manifest["assets"][0]["size_bytes"] = True
        self.blocked("ASSET_SCHEMA")

    def test_unknown_license_requires_explicit_class(self) -> None:
        self.manifest["assets"][0]["license_class"] = "unknown"
        self.blocked("LICENSE_CLASS_REQUIRED")

    def test_reference_kind_mismatch(self) -> None:
        self.manifest["references"]["source_scene"] = "two"
        self.blocked("REFERENCE_KIND_MISMATCH")

    def test_duplicates_id(self) -> None:
        self.manifest["assets"][1]["id"] = "one"
        self.blocked("DUPLICATE_ASSET_ID")

    def test_duplicates_path(self) -> None:
        self.manifest["assets"][1]["path"] = "one.txt"
        self.blocked("DUPLICATE_ASSET_PATH")

    def test_root_missing(self) -> None:
        self.manifest["roots"]["fixture"] = str(self.base / "missing")
        self.blocked("ROOT_UNAVAILABLE_OR_UNSAFE")

    def test_root_is_not_filesystem_root(self) -> None:
        self.manifest["roots"]["fixture"] = "/"
        self.blocked("INVALID_PATH")

    def test_root_relative_rejected(self) -> None:
        self.manifest["roots"]["fixture"] = "refs"
        self.blocked("INVALID_PATH")

    def test_root_symlink_rejected(self) -> None:
        link = self.base / "link"
        link.symlink_to(self.root, target_is_directory=True)
        self.manifest["roots"]["fixture"] = str(link)
        self.blocked("ROOT_UNAVAILABLE_OR_UNSAFE")

    def test_traversal_and_absolute_file_rejected(self) -> None:
        for path in ("../one.txt", "/one.txt", "a//b", "a/./b", "a\\b"):
            self.manifest["assets"][0]["path"] = path
            self.blocked("INVALID_PATH")

    def test_leaf_symlink_outside_rejected(self) -> None:
        p = self.root / "one.txt"
        outside = self.base / "elsewhere"
        outside.write_bytes(p.read_bytes())
        p.unlink()
        p.symlink_to(outside)
        self.blocked("ASSET_UNAVAILABLE_OR_UNSAFE")

    def test_intermediate_symlink_rejected(self) -> None:
        outside = self.base / "outside"
        outside.mkdir()
        (outside / "one.txt").write_bytes((self.root / "one.txt").read_bytes())
        (self.root / "link").symlink_to(outside, target_is_directory=True)
        self.manifest["assets"][0]["path"] = "link/one.txt"
        self.blocked("ASSET_UNAVAILABLE_OR_UNSAFE")

    def test_hardlink_alias_rejected(self) -> None:
        p = self.root / "two.txt"
        p.unlink()
        os.link(self.root / "one.txt", p)
        self.manifest["assets"][1].update(size_bytes=self.manifest["assets"][0]["size_bytes"],
                                          sha256=self.manifest["assets"][0]["sha256"])
        self.blocked("DUPLICATE_FILE_IDENTITY")

    def test_fifo_does_not_block(self) -> None:
        p = self.root / "one.txt"
        p.unlink()
        os.mkfifo(p)
        self.blocked("NOT_REGULAR_FILE")

    def test_manifest_symlink_rejected(self) -> None:
        p = self.local / "manifest.json"
        outside = self.base / "outside.json"
        p.rename(outside)
        p.symlink_to(outside)
        self.blocked("MANIFEST_UNAVAILABLE_OR_UNSAFE", save=False)

    def test_local_directory_symlink_rejected(self) -> None:
        link = self.base / "symlink-local"
        link.symlink_to(self.local, target_is_directory=True)
        self.assertEqual(preflight.check(link)["code"], "MANIFEST_UNAVAILABLE_OR_UNSAFE")
        self.assertEqual(preflight.init(link)["code"], "LOCAL_DIRECTORY_UNAVAILABLE_OR_UNSAFE")

    def test_read_race_detected(self) -> None:
        p = self.root / "one.txt"
        real_read = os.read
        changed = False

        def read(fd: int, size: int) -> bytes:
            nonlocal changed
            data = real_read(fd, size)
            if os.fstat(fd).st_ino == p.stat().st_ino and data and not changed:
                changed = True
                with p.open("ab") as stream:
                    stream.write(b"!")
            return data

        with mock.patch.object(preflight.os, "read", side_effect=read):
            self.blocked("FILE_CHANGED")
        self.assertTrue(changed)

    def test_oversize_metadata_rejected(self) -> None:
        (self.local / "manifest.json").write_bytes(b" " * (preflight.MAX_MANIFEST + 1))
        self.blocked("METADATA_TOO_LARGE", save=False)

    def test_report_never_contains_local_details(self) -> None:
        self.manifest["assets"][0]["id"] = "do-not-print-asset"
        self.manifest["references"]["source_scene"] = "do-not-print-asset"
        (self.root / "one.txt").unlink()
        result = self.blocked("ASSET_UNAVAILABLE_OR_UNSAFE")
        raw = json.dumps(result)
        for marker in (str(self.base), "one.txt", "do-not-print-asset",
                       self.manifest["assets"][0]["sha256"]):
            self.assertNotIn(marker, raw)

    def test_oversize_identity_asset_rejected(self) -> None:
        self.update(2, b" " * (preflight.MAX_RECEIPT + 1))
        self.blocked("METADATA_TOO_LARGE")

    def test_read_only_check_preserves_file_bytes(self) -> None:
        files = [self.local / "manifest.json"] + sorted(self.root.iterdir())
        expected = {p: (p.read_bytes(), p.stat().st_mtime_ns) for p in files}
        self.assertEqual(preflight.check(self.local)["status"],
                         "VERIFIED_LOCAL_METADATA_DEVELOPMENT")
        self.assertEqual({p: (p.read_bytes(), p.stat().st_mtime_ns) for p in files}, expected)
        self.assertEqual(set(self.local.iterdir()), {self.local / "manifest.json"})

    def test_unsupported_platform_fails_closed(self) -> None:
        with mock.patch.object(preflight, "_flags_available", return_value=False):
            self.assertEqual(preflight.check(self.local)["code"], "UNSUPPORTED_SAFE_FILESYSTEM")
            self.assertEqual(preflight.init(self.local)["code"], "UNSUPPORTED_SAFE_FILESYSTEM")

    def test_cli_actual_entrypoint_and_ignore_rule(self) -> None:
        project = self.base / "test-repo"
        tool = project / "tools" / "local_scene"
        tool.mkdir(parents=True)
        here = Path(preflight.__file__).parent
        for filename in ("preflight.py", ".gitignore"):
            shutil.copyfile(here / filename, tool / filename)
        command = [sys.executable, "-B", str(tool / "preflight.py")]
        created = subprocess.run(command + ["init"], text=True, capture_output=True, check=True)
        self.assertEqual(json.loads(created.stdout)["status"], "CREATED_DISABLED_TEMPLATE")
        disabled = subprocess.run(command + ["check"], text=True, capture_output=True)
        self.assertEqual(disabled.returncode, 2)
        self.assertEqual(json.loads(disabled.stdout)["code"], "DISABLED")
        (tool / "local" / "manifest.json").write_text(json.dumps(self.manifest))
        result = subprocess.run(command + ["check"], text=True, capture_output=True, check=True)
        self.assertEqual(json.loads(result.stdout)["status"], "VERIFIED_LOCAL_METADATA_DEVELOPMENT")
        self.assertNotIn(str(self.base), result.stdout + result.stderr)
        invalid = subprocess.run(command + ["check", str(self.base / "secret")],
                                 text=True, capture_output=True)
        self.assertEqual(invalid.returncode, 2)
        self.assertEqual(json.loads(invalid.stdout)["code"], "INVALID_COMMAND")
        self.assertNotIn(str(self.base), invalid.stdout + invalid.stderr)
        if shutil.which("git"):
            subprocess.run(["git", "-C", str(project), "init", "-q"], check=True,
                           capture_output=True)
            ignored = subprocess.run(["git", "-C", str(project), "check-ignore", "-q",
                                      "tools/local_scene/local/manifest.json"])
            self.assertEqual(ignored.returncode, 0)


if __name__ == "__main__":
    unittest.main()

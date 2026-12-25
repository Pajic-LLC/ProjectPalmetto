"""Opt-in local reference verification. Does not import or run an engine."""
from __future__ import annotations

import argparse
import contextlib
import hashlib
import json
import os
from pathlib import Path
import re
import stat
from typing import Any, Iterator

LOCAL_DIR = Path(__file__).resolve().parent / "local"
MAX_MANIFEST = 1024 * 1024
MAX_RECEIPT = 64 * 1024
CHUNK = 1024 * 1024
TOKEN = re.compile(r"[A-Za-z0-9][A-Za-z0-9_.-]{0,127}\Z")
COMMIT = re.compile(r"[0-9a-f]{40}\Z")
DIGEST = re.compile(r"[0-9a-f]{64}\Z")
SEMVER = re.compile(
    r"(?:0|[1-9][0-9]*)\.(?:0|[1-9][0-9]*)\.(?:0|[1-9][0-9]*)"
    r"(?:-(?:0|[1-9][0-9]*|[0-9]*[A-Za-z-][0-9A-Za-z-]*)"
    r"(?:\.(?:0|[1-9][0-9]*|[0-9]*[A-Za-z-][0-9A-Za-z-]*))*)?"
    r"(?:\+[0-9A-Za-z-]+(?:\.[0-9A-Za-z-]+)*)?\Z"
)
KINDS = {"scene", "source-export", "cooked-scene", "resource",
         "identity", "qualification-receipt"}
LICENSES = {"internal-only", "redistribution-cleared"}
PROVENANCE_KEYS = {
    "asset_set_id", "project_id", "source_game_commit", "source_state",
    "engine_commit", "engine_version", "runtime_abi", "scene_format",
}


class Gate(Exception):
    """A deliberately redacted diagnostic."""

    def __init__(self, code: str) -> None:
        self.code = code


def _require(value: bool, code: str) -> None:
    if not value:
        raise Gate(code)


def _keys(value: Any, keys: set[str], code: str) -> None:
    _require(type(value) is dict and set(value) == keys, code)


def _token(value: Any) -> bool:
    return type(value) is str and TOKEN.fullmatch(value) is not None


def _commit(value: Any) -> bool:
    return (type(value) is str and COMMIT.fullmatch(value) is not None
            and any(ch != "0" for ch in value))


def _digest(value: Any) -> bool:
    return type(value) is str and DIGEST.fullmatch(value) is not None


def _semver(value: Any) -> bool:
    return type(value) is str and len(value) <= 128 and SEMVER.fullmatch(value) is not None


def _no_duplicate_keys(pairs: list[tuple[str, Any]]) -> dict[str, Any]:
    obj: dict[str, Any] = {}
    for key, value in pairs:
        _require(key not in obj, "DUPLICATE_JSON_KEY")
        obj[key] = value
    return obj


def _invalid_constant(_: str) -> None:
    raise Gate("INVALID_JSON")


def _json(raw: bytes) -> Any:
    try:
        return json.loads(raw.decode("utf-8"), object_pairs_hook=_no_duplicate_keys,
                          parse_constant=_invalid_constant)
    except (UnicodeError, ValueError, RecursionError):
        raise Gate("INVALID_JSON") from None


def _components(path: Any, *, absolute: bool) -> list[str]:
    _require(type(path) is str and 0 < len(path) <= 4096, "INVALID_PATH")
    _require(path.startswith("/") == absolute, "INVALID_PATH")
    _require(not any(ord(ch) < 32 or ord(ch) == 127 or ch == "\\" for ch in path),
             "INVALID_PATH")
    parts = path[1:].split("/") if absolute else path.split("/")
    # Reject root /, redundant separators, dot and parent traversal. No normalization.
    _require(all(part not in {"", ".", ".."} for part in parts), "INVALID_PATH")
    return parts


def _flags_available() -> bool:
    return (os.name == "posix"
            and all(hasattr(os, flag) for flag in ("O_DIRECTORY", "O_NOFOLLOW",
                                                   "O_NONBLOCK"))
            and os.open in os.supports_dir_fd and os.mkdir in os.supports_dir_fd)


def _dir_flags() -> int:
    return os.O_RDONLY | os.O_DIRECTORY | os.O_NOFOLLOW | getattr(os, "O_CLOEXEC", 0)


def _file_flags() -> int:
    return os.O_RDONLY | os.O_NOFOLLOW | os.O_NONBLOCK | getattr(os, "O_CLOEXEC", 0)


@contextlib.contextmanager
def _directory(path: str) -> Iterator[int]:
    """Traverse from / without following a symlink in any component."""
    parts = _components(path, absolute=True)
    fd = os.open("/", _dir_flags())
    try:
        for part in parts:
            child = os.open(part, _dir_flags(), dir_fd=fd)
            os.close(fd)
            fd = child
        yield fd
    finally:
        os.close(fd)


@contextlib.contextmanager
def _regular_file(root_fd: int, path: str) -> Iterator[int]:
    """Descriptor-relative read; never follow symlinks or open a blocking FIFO."""
    parts = _components(path, absolute=False)
    parent = os.dup(root_fd)
    leaf = None
    try:
        for part in parts[:-1]:
            child = os.open(part, _dir_flags(), dir_fd=parent)
            os.close(parent)
            parent = child
        leaf = os.open(parts[-1], _file_flags(), dir_fd=parent)
        _require(stat.S_ISREG(os.fstat(leaf).st_mode), "NOT_REGULAR_FILE")
        yield leaf
    finally:
        if leaf is not None:
            os.close(leaf)
        os.close(parent)


def _stamp(st: os.stat_result) -> tuple[int, int, int, int, int]:
    return (st.st_dev, st.st_ino, st.st_size, st.st_mtime_ns, st.st_ctime_ns)


def _bounded_read(fd: int, limit: int) -> bytes:
    before = os.fstat(fd)
    _require(0 <= before.st_size <= limit, "METADATA_TOO_LARGE")
    raw = bytearray()
    while len(raw) <= limit:
        part = os.read(fd, min(CHUNK, limit + 1 - len(raw)))
        if not part:
            break
        raw.extend(part)
    _require(len(raw) <= limit, "METADATA_TOO_LARGE")
    _require(len(raw) == before.st_size and _stamp(before) == _stamp(os.fstat(fd)),
             "FILE_CHANGED")
    return bytes(raw)


def _hash_asset(fd: int, expected: dict[str, Any]) -> tuple[tuple[int, int], bytes | None]:
    before = os.fstat(fd)
    length = expected["size_bytes"]
    _require(before.st_size == length, "ASSET_SIZE_MISMATCH")
    capture = expected["kind"] in {"identity", "qualification-receipt"}
    if capture:
        _require(length <= MAX_RECEIPT, "METADATA_TOO_LARGE")
    sha = hashlib.sha256()
    data = bytearray() if capture else None
    remaining = length
    while remaining:
        part = os.read(fd, min(CHUNK, remaining))
        _require(bool(part), "FILE_CHANGED")
        remaining -= len(part)
        sha.update(part)
        if data is not None:
            data.extend(part)
    _require(not os.read(fd, 1) and _stamp(before) == _stamp(os.fstat(fd)),
             "FILE_CHANGED")
    _require(sha.hexdigest() == expected["sha256"], "ASSET_DIGEST_MISMATCH")
    return (before.st_dev, before.st_ino), bytes(data) if data is not None else None


def _validate_manifest(m: Any) -> dict[str, Any]:
    _keys(m, {"schema_version", "enabled", "mode", "provenance", "roots", "assets",
              "references"}, "MANIFEST_SCHEMA")
    _require(type(m["schema_version"]) is int and m["schema_version"] == 1,
             "MANIFEST_SCHEMA")
    _require(type(m["enabled"]) is bool, "MANIFEST_SCHEMA")
    _require(m["enabled"], "DISABLED")
    mode = m["mode"]
    _require(type(mode) is str and mode in {"development", "qualified"}, "INVALID_MODE")
    p = m["provenance"]
    _keys(p, PROVENANCE_KEYS, "PROVENANCE_SCHEMA")
    _require(all(_token(p[key]) for key in ("asset_set_id", "project_id", "runtime_abi",
                                           "scene_format")), "PROVENANCE_SCHEMA")
    _require(_commit(p["engine_commit"]) and _commit(p["source_game_commit"]),
             "INVALID_COMMIT")
    _require(type(p["source_state"]) is str
             and p["source_state"] in {"clean", "local-modified"}, "PROVENANCE_SCHEMA")
    if mode == "development":
        _require(p["engine_version"] is None, "DEVELOPMENT_VERSION_NOT_NULL")
    else:
        _require(_semver(p["engine_version"]), "INVALID_ENGINE_VERSION")
        _require(p["source_state"] == "clean", "QUALIFIED_SOURCE_NOT_CLEAN")
    roots = m["roots"]
    _require(type(roots) is dict and 1 <= len(roots) <= 32, "ROOTS_SCHEMA")
    for key, path in roots.items():
        _require(_token(key), "ROOTS_SCHEMA")
        _components(path, absolute=True)
    _require(len(set(roots.values())) == len(roots), "DUPLICATE_ROOT")
    assets = m["assets"]
    _require(type(assets) is list and 3 <= len(assets) <= 256, "ASSETS_SCHEMA")
    by_id: dict[str, dict[str, Any]] = {}
    paths: set[tuple[str, str]] = set()
    for a in assets:
        _keys(a, {"id", "kind", "root", "path", "size_bytes", "sha256", "license_class"},
              "ASSET_SCHEMA")
        _require(_token(a["id"]) and _token(a["root"]) and a["root"] in roots,
                 "ASSET_SCHEMA")
        _require(type(a["kind"]) is str and a["kind"] in KINDS, "ASSET_SCHEMA")
        _require(type(a["license_class"]) is str and a["license_class"] in LICENSES,
                 "LICENSE_CLASS_REQUIRED")
        _components(a["path"], absolute=False)
        _require(type(a["size_bytes"]) is int and 0 <= a["size_bytes"] < 2**63
                 and _digest(a["sha256"]), "ASSET_SCHEMA")
        _require(a["id"] not in by_id, "DUPLICATE_ASSET_ID")
        path_key = (a["root"], a["path"])
        _require(path_key not in paths, "DUPLICATE_ASSET_PATH")
        by_id[a["id"]] = a
        paths.add(path_key)
    r = m["references"]
    _keys(r, {"source_scene", "scene_payload", "identity", "qualification_receipt"},
          "REFERENCES_SCHEMA")

    def reference(key: str, kinds: set[str]) -> None:
        ident = r[key]
        _require(_token(ident) and ident in by_id and by_id[ident]["kind"] in kinds,
                 "REFERENCE_KIND_MISMATCH")

    reference("source_scene", {"scene"})
    reference("scene_payload", {"source-export", "cooked-scene"})
    reference("identity", {"identity"})
    _require(sum(a["kind"] == "identity" for a in assets) == 1, "AMBIGUOUS_IDENTITY")
    receipts = sum(a["kind"] == "qualification-receipt" for a in assets)
    if mode == "development":
        _require(r["qualification_receipt"] is None and receipts == 0,
                 "DEVELOPMENT_QUALIFICATION_FORBIDDEN")
    else:
        reference("qualification_receipt", {"qualification-receipt"})
        _require(receipts == 1, "AMBIGUOUS_QUALIFICATION")
    return m


def _identity(raw: bytes, provenance: dict[str, Any]) -> None:
    obj = _json(raw)
    _keys(obj, {"schema_version", "provenance"}, "IDENTITY_SCHEMA")
    _require(type(obj["schema_version"]) is int and obj["schema_version"] == 1
             and obj["provenance"] == provenance, "IDENTITY_MISMATCH")


def _qualification(raw: bytes, provenance: dict[str, Any]) -> None:
    obj = _json(raw)
    _keys(obj, {"schema_version", "engine_commit", "engine_version", "checks"},
          "QUALIFICATION_SCHEMA")
    checks = {"native-macos": "passed", "native-windows": "passed",
              "renderer-asset-pipeline": "passed"}
    _require(type(obj["schema_version"]) is int and obj["schema_version"] == 1
             and obj["engine_commit"] == provenance["engine_commit"]
             and obj["engine_version"] == provenance["engine_version"]
             and obj["checks"] == checks, "QUALIFICATION_MISMATCH")


def _blocked(code: str, count: int = 0, index: int | None = None) -> dict[str, Any]:
    result: dict[str, Any] = {"status": "BLOCKED", "code": code,
                              "assets_verified": count, "playable": False}
    if index is not None:
        result["asset_index"] = index
    return result


def check(local_dir: Path = LOCAL_DIR) -> dict[str, Any]:
    """Return a redacted metadata result. Never copy, launch, or fetch anything."""
    count = 0
    index = None
    if not _flags_available():
        return _blocked("UNSUPPORTED_SAFE_FILESYSTEM")
    try:
        try:
            with _directory(os.fspath(local_dir)) as directory:
                with _regular_file(directory, "manifest.json") as manifest:
                    m = _validate_manifest(_json(_bounded_read(manifest, MAX_MANIFEST)))
        except OSError:
            raise Gate("MANIFEST_UNAVAILABLE_OR_UNSAFE") from None
        seen: set[tuple[int, int]] = set()
        metadata: dict[str, bytes] = {}
        with contextlib.ExitStack() as stack:
            try:
                roots = {key: stack.enter_context(_directory(path))
                         for key, path in m["roots"].items()}
            except OSError:
                raise Gate("ROOT_UNAVAILABLE_OR_UNSAFE") from None
            for index, asset in enumerate(m["assets"]):
                try:
                    with _regular_file(roots[asset["root"]], asset["path"]) as fd:
                        identity, data = _hash_asset(fd, asset)
                except OSError:
                    raise Gate("ASSET_UNAVAILABLE_OR_UNSAFE") from None
                _require(identity not in seen, "DUPLICATE_FILE_IDENTITY")
                seen.add(identity)
                if data is not None:
                    metadata[asset["id"]] = data
                count += 1
        index = None
        _identity(metadata[m["references"]["identity"]], m["provenance"])
        if m["mode"] == "qualified":
            _qualification(metadata[m["references"]["qualification_receipt"]],
                           m["provenance"])
            status = "VERIFIED_LOCAL_METADATA_QUALIFIED_RECEIPT"
        else:
            status = "VERIFIED_LOCAL_METADATA_DEVELOPMENT"
        return {"status": status, "assets_verified": count, "playable": False,
                "native_abi_tested": False, "upstream_qualification_verified": False}
    except Gate as exc:
        return _blocked(exc.code, count, index)
    except (OSError, ValueError, UnicodeError, RecursionError, OverflowError):
        return _blocked("UNAVAILABLE_OR_UNSAFE", count, index)


def template() -> dict[str, Any]:
    return {
        "schema_version": 1, "enabled": False, "mode": "development",
        "provenance": {key: None for key in sorted(PROVENANCE_KEYS)},
        "roots": {}, "assets": [],
        "references": {"source_scene": None, "scene_payload": None,
                       "identity": None, "qualification_receipt": None},
    }


def init(local_dir: Path = LOCAL_DIR) -> dict[str, Any]:
    """Create only a disabled local template; refuse every overwrite."""
    if not _flags_available():
        return _blocked("UNSUPPORTED_SAFE_FILESYSTEM")
    try:
        parent = os.fspath(local_dir.parent)
        name = local_dir.name
        _require(len(_components(name, absolute=False)) == 1, "INVALID_PATH")
        with _directory(parent) as root:
            try:
                os.mkdir(name, 0o700, dir_fd=root)
            except FileExistsError:
                pass
            dfd = os.open(name, _dir_flags(), dir_fd=root)
            try:
                try:
                    fd = os.open("manifest.json", os.O_WRONLY | os.O_CREAT |
                                 os.O_EXCL | os.O_NOFOLLOW, 0o600, dir_fd=dfd)
                except FileExistsError:
                    raise Gate("MANIFEST_ALREADY_EXISTS") from None
                with os.fdopen(fd, "w", encoding="utf-8") as stream:
                    json.dump(template(), stream, indent=2)
                    stream.write("\n")
                    stream.flush()
                    os.fsync(stream.fileno())
            finally:
                os.close(dfd)
        return {"status": "CREATED_DISABLED_TEMPLATE", "playable": False}
    except Gate as exc:
        return _blocked(exc.code)
    except (OSError, ValueError, UnicodeError):
        return _blocked("LOCAL_DIRECTORY_UNAVAILABLE_OR_UNSAFE")


class _RedactedArgumentParser(argparse.ArgumentParser):
    def error(self, message: str) -> None:
        # argparse's default would echo unknown arguments, potentially local paths.
        print(json.dumps(_blocked("INVALID_COMMAND"), sort_keys=True))
        raise SystemExit(2)


def main() -> int:
    parser = _RedactedArgumentParser(description="Verify opt-in local file references.")
    parser.add_argument("command", choices=("init", "check"))
    args = parser.parse_args()
    result = init() if args.command == "init" else check()
    print(json.dumps(result, sort_keys=True))
    return 2 if result["status"] == "BLOCKED" else 0


if __name__ == "__main__":
    raise SystemExit(main())

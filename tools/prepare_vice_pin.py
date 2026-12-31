#!/usr/bin/env python3
"""Prepare or verify the exact VICE checkout named by vice.lock.json."""
from __future__ import annotations

import argparse
import hashlib
import json
import subprocess
import sys
from pathlib import Path

ROOT = Path(__file__).resolve().parent.parent
LOCK_PATH = ROOT / "vice.lock.json"
ENGINE_URL = "https://github.com/Pajic-LLC/VICE.git"


def git_blob_sha(data: bytes) -> str:
    prefix = f"blob {len(data)}\0".encode("ascii")
    return hashlib.sha1(prefix + data, usedforsecurity=False).hexdigest()


def load_lock() -> dict:
    data = json.loads(LOCK_PATH.read_text(encoding="utf-8"))
    if data.get("version") != 1 or data.get("repository") != ENGINE_URL:
        raise SystemExit("vice.lock.json must pin the official VICE repository with schema version 1")
    revision = data.get("revision", "")
    if len(revision) != 40 or any(c not in "0123456789abcdef" for c in revision):
        raise SystemExit("vice.lock.json must name an exact 40-character SHA")
    if data.get("channel") not in {"main", "validated"}:
        raise SystemExit("vice.lock.json channel must be main while unreleased, or validated after ship")
    blob = data.get("module_api_blob", "")
    if len(blob) != 40 or any(c not in "0123456789abcdef" for c in blob):
        raise SystemExit("vice.lock.json must name the exact module_api.hpp Git blob")
    if not data.get("module_include"):
        raise SystemExit("vice.lock.json must name the runtime include directory")
    return data


def run(command: list[str], cwd: Path | None = None) -> str:
    result = subprocess.run(command, cwd=cwd, check=False, capture_output=True, text=True)
    if result.returncode:
        sys.stderr.write(result.stderr)
        raise SystemExit(result.returncode)
    return result.stdout.strip()


def verify_checkout(path: Path, lock: dict) -> Path:
    if not path.is_dir():
        raise SystemExit(f"VICE checkout not found: {path}")
    head = run(["git", "-C", str(path), "rev-parse", "HEAD"])
    if head != lock["revision"]:
        raise SystemExit(f"VICE checkout is {head}, expected pin {lock['revision']}")
    dirty = run(["git", "-C", str(path), "status", "--porcelain", "--untracked-files=all"])
    if dirty:
        raise SystemExit("VICE checkout must be clean")
    include = path / lock["module_include"]
    header = include / "vice" / "runtime" / "module_api.hpp"
    if not header.is_file():
        raise SystemExit(f"SDK header missing: {header}")
    blob = git_blob_sha(header.read_bytes())
    if blob != lock["module_api_blob"]:
        raise SystemExit(f"module_api.hpp blob {blob} does not match {lock['module_api_blob']}")
    return include


def prepare(dest: Path, lock: dict) -> Path:
    dest = dest.resolve()
    if dest.exists():
        return verify_checkout(dest, lock)
    dest.parent.mkdir(parents=True, exist_ok=True)
    run(["git", "clone", "--filter=blob:none", lock["repository"], str(dest)])
    run(["git", "-C", str(dest), "checkout", "--detach", lock["revision"]])
    return verify_checkout(dest, lock)


def main() -> int:
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--dest", type=Path, help="VICE checkout to create or verify")
    parser.add_argument("--include", type=Path, help="existing runtime include directory to verify")
    parser.add_argument("--print-include", action="store_true", help="print the verified include path")
    args = parser.parse_args()
    lock = load_lock()
    include: Path | None = None
    if args.dest:
        include = prepare(args.dest, lock)
    elif args.include:
        header = args.include.resolve() / "vice" / "runtime" / "module_api.hpp"
        if not header.is_file():
            raise SystemExit(f"SDK header missing: {header}")
        blob = git_blob_sha(header.read_bytes())
        if blob != lock["module_api_blob"]:
            raise SystemExit(
                f"module_api.hpp blob {blob} does not match pin blob {lock['module_api_blob']}"
            )
        include = args.include.resolve()
    else:
        print(lock["revision"])
        return 0
    if args.print_include or args.dest or args.include:
        print(include)
    return 0


if __name__ == "__main__":
    raise SystemExit(main())

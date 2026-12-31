#!/usr/bin/env python3
"""Prepare or verify the NON-RELEASE VICE development reference checkout."""
from __future__ import annotations

import argparse
import hashlib
import json
import subprocess
import sys
from pathlib import Path

ROOT = Path(__file__).resolve().parent.parent
REF_PATH = ROOT / "vice.dev-ref.json"


def git_blob_sha(data: bytes) -> str:
    prefix = f"blob {len(data)}\0".encode("ascii")
    return hashlib.sha1(prefix + data, usedforsecurity=False).hexdigest()


def load_ref() -> dict:
    data = json.loads(REF_PATH.read_text(encoding="utf-8"))
    if data.get("non_release") is not True or data.get("validated_lock") is not False:
        raise SystemExit("vice.dev-ref.json must stay a NON-RELEASE development reference")
    revision = data.get("revision", "")
    if len(revision) != 40 or any(c not in "0123456789abcdef" for c in revision):
        raise SystemExit("vice.dev-ref.json must name an exact 40-character SHA")
    if (ROOT / "vice.lock.json").exists():
        raise SystemExit("refusing to proceed while a stable vice.lock.json is present")
    return data


def run(command: list[str], cwd: Path | None = None) -> str:
    result = subprocess.run(command, cwd=cwd, check=False, capture_output=True, text=True)
    if result.returncode:
        sys.stderr.write(result.stderr)
        raise SystemExit(result.returncode)
    return result.stdout.strip()


def verify_checkout(path: Path, ref: dict) -> Path:
    if not path.is_dir():
        raise SystemExit(f"VICE checkout not found: {path}")
    head = run(["git", "-C", str(path), "rev-parse", "HEAD"])
    if head != ref["revision"]:
        raise SystemExit(
            f"VICE checkout is {head}, expected NON-RELEASE SHA {ref['revision']}"
        )
    dirty = run(["git", "-C", str(path), "status", "--porcelain", "--untracked-files=all"])
    if dirty:
        raise SystemExit("VICE checkout must be clean")
    include = path / ref["module_include"]
    header = include / "vice" / "runtime" / "module_api.hpp"
    if not header.is_file():
        raise SystemExit(f"SDK header missing: {header}")
    blob = git_blob_sha(header.read_bytes())
    if blob != ref["module_api_blob"]:
        raise SystemExit(
            f"module_api.hpp blob {blob} does not match {ref['module_api_blob']}"
        )
    return include


def prepare(dest: Path, ref: dict) -> Path:
    dest = dest.resolve()
    if dest.exists():
        return verify_checkout(dest, ref)
    dest.parent.mkdir(parents=True, exist_ok=True)
    run(["git", "clone", "--filter=blob:none", ref["repository"], str(dest)])
    run(["git", "-C", str(dest), "checkout", "--detach", ref["revision"]])
    return verify_checkout(dest, ref)


def main() -> int:
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--dest", type=Path, help="VICE checkout to create or verify")
    parser.add_argument("--include", type=Path, help="existing runtime include directory to verify")
    parser.add_argument("--print-include", action="store_true", help="print the verified include path")
    args = parser.parse_args()
    ref = load_ref()
    include: Path | None = None
    if args.dest:
        include = prepare(args.dest, ref)
    elif args.include:
        header = args.include.resolve() / "vice" / "runtime" / "module_api.hpp"
        if not header.is_file():
            raise SystemExit(f"SDK header missing: {header}")
        blob = git_blob_sha(header.read_bytes())
        if blob != ref["module_api_blob"]:
            raise SystemExit(
                f"module_api.hpp blob {blob} does not match NON-RELEASE blob {ref['module_api_blob']}"
            )
        include = args.include.resolve()
    else:
        print(ref["revision"])
        return 0
    if args.print_include or args.dest or args.include:
        print(include)
    return 0


if __name__ == "__main__":
    raise SystemExit(main())

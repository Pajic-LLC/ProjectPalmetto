"""Run only portable source/SDK fixtures on a POSIX cloud or local toolchain."""
from __future__ import annotations

import argparse
import hashlib
import os
from pathlib import Path
import shutil
import subprocess
import sys
import tempfile

# Immutable public SDK header receipts for source checks.
# A different header requires an explicit reviewed compatibility run.
LEGACY_HEADER_BLOB = "815a522967a0052dca062d886ad43bc7020f4411"
SHARED_GAMEPAD_HEADER_BLOB = "1c589a98d4ebd19a1415103492d3f1110cb14f78"
# Unreleased-game VICE main pin 46a0a1c1ba529603c9b12054165c8382a8feacaa.
MAIN_PIN_HEADER_BLOB = "82909460156733b946a611d1176c1ba5c510b32e"
SHARED_GAMEPAD_HEADER_BLOBS = {SHARED_GAMEPAD_HEADER_BLOB, MAIN_PIN_HEADER_BLOB}
EXPECTED_HEADER_BLOBS = {LEGACY_HEADER_BLOB, *SHARED_GAMEPAD_HEADER_BLOBS}
ROOT = Path(__file__).resolve().parent.parent
CPP_CASES = (
    (("tests/prototype_tests.cpp",), "c++20", False),
    (("tests/vice_bridge_tests.cpp",), "c++23", True),
    (("tests/context_controls_tests.cpp",), "c++20", False),
    (("tests/radio_controller_tests.cpp",), "c++20", True),
    (("tests/readability_hud_tests.cpp",), "c++20", False),
    (("tests/wardrobe_tests.cpp",), "c++20", False),
    (("game/game.cpp", "tests/module_entry_tests.cpp"), "c++23", True),
    (("tests/radio_port_tests.cpp",), "c++23", True),
    (("tests/latest_gameplay_tests.cpp",), "c++23", True),
)


def git_blob_sha(data: bytes) -> str:
    prefix = f"blob {len(data)}\0".encode("ascii")
    return hashlib.sha1(prefix + data, usedforsecurity=False).hexdigest()


def run(command: list[str], label: str) -> bool:
    print(f"== {label} ==", flush=True)
    try:
        return subprocess.run(command, cwd=ROOT, check=False).returncode == 0
    except OSError:
        print(f"{label}: tool unavailable; not tested", file=sys.stderr)
        return False


def check_gamepad_marker(binary: Path, expected: bool) -> bool:
    # The actual compiled exported symbol is what the native host probes; an
    # external provider must not also instantiate the host-owned device poller.
    nm = shutil.which("nm")
    if nm is None:
        print("native gamepad opt-in symbol verification tool unavailable", file=sys.stderr)
        return False
    result = subprocess.run([nm, "-g", str(binary)], capture_output=True, text=True, check=False)
    count = sum(line.split()[-1].lstrip("_") == "vice_enable_gamepad_v1"
                for line in result.stdout.splitlines() if line.split())
    if result.returncode or count != int(expected):
        print("native gamepad opt-in symbol mismatch", file=sys.stderr)
        return False
    return True


def main() -> int:
    parser = argparse.ArgumentParser(description="Run portable, source-only checks.")
    parser.add_argument("--vice-include", required=True, type=Path,
                        help="external exact VICE runtime SDK include directory")
    parser.add_argument("--compiler", default=os.environ.get("CXX", "c++"),
                        help="GCC/Clang-style compiler executable")
    args = parser.parse_args()
    if os.name != "posix":
        print("POSIX source-check runner only; other platform not tested.", file=sys.stderr)
        return 2
    compiler = shutil.which(args.compiler)
    if compiler is None:
        print("C++ compiler unavailable; not tested.", file=sys.stderr)
        return 2
    try:
        include = args.vice_include.resolve(strict=True)
        header = include / "vice" / "runtime" / "module_api.hpp"
        if not header.is_file() or header.stat().st_size > 2 * 1024 * 1024:
            raise OSError()
        blob = git_blob_sha(header.read_bytes())
    except OSError:
        print("Exact external SDK header unavailable; not tested.", file=sys.stderr)
        return 2
    if blob not in EXPECTED_HEADER_BLOBS:
        print("SDK header differs from this reviewed development fixture; not tested.",
              file=sys.stderr)
        return 2
    shared_gamepad = blob in SHARED_GAMEPAD_HEADER_BLOBS
    print("Exact SDK header matched for the current vice.lock.json pin.", flush=True)
    if not run([sys.executable, "-B", "-c",
                "import sys; sys.path.insert(0, 'tools/local_scene'); "
                "import preflight; sys.exit(0 if preflight._flags_available() else 2)"],
               "Safe local-reference test platform"):
        return 1
    if not run([sys.executable, "-B", "-m", "unittest", "discover",
                "-s", "tools/local_scene", "-p", "test_*.py"],
               "Local-reference synthetic tests"):
        return 1
    if not run([sys.executable, "-B", "-m", "unittest", "discover",
                "-s", "tools/prototype", "-p", "test_*.py"],
               "Original neutral staging synthetic tests"):
        return 1
    if not run([sys.executable, "-B", "-m", "unittest", "discover",
                "-s", "tools/native_smoke", "-p", "test_*.py"],
               "Native-smoke trace/custody synthetic tests (no native runner)"):
        return 1
    with tempfile.TemporaryDirectory(prefix="palmetto-source-fixtures-") as directory:
        for index, (sources, standard, needs_sdk) in enumerate(CPP_CASES):
            binary = Path(directory) / f"fixture-{index}"
            command = [compiler, f"-std={standard}", "-O2", "-DNDEBUG",
                       "-Wall", "-Wextra", "-Wpedantic", "-Werror", "-Igame"]
            if needs_sdk:
                command += ["-I", str(include)]
            if shared_gamepad and "tests/module_entry_tests.cpp" in sources:
                command += ["-DPALMETTO_TEST_SHARED_GAMEPAD"]
            command += [*sources, "-o", str(binary)]
            label = " + ".join(sources)
            if not run(command, f"Compile {label}"):
                return 1
            if not run([str(binary)], f"Run {label}"):
                return 1
            if shared_gamepad and "tests/module_entry_tests.cpp" in sources and not check_gamepad_marker(binary, True):
                return 1
        # Source closure of the ordinary generated stage, not the repo include
        # tree. This catches missing shared headers and accidental private
        # provider dependencies before any native build.
        normal_stage = Path(directory) / "ordinary-neutral"
        if not run([sys.executable,"-B","tools/prototype/stage_neutral.py","--out",str(normal_stage)],
                   "Stage ordinary neutral source closure"):
            return 1
        normal_object = Path(directory) / "ordinary-neutral.o"
        if not run([compiler,"-std=c++23","-O2","-DNDEBUG","-Wall","-Wextra","-Wpedantic","-Werror",
                    "-I"+str(normal_stage/"game"),"-I"+str(include),"-c",str(normal_stage/"game/game.cpp"),"-o",str(normal_object)],
                   "Compile actual ordinary staged game module without external provider"):
            return 1
        if shared_gamepad and not check_gamepad_marker(normal_object,True):
            return 1
        # Actual exported module entry bytes, separately bound only to the
        # explicit synthetic commerce catalogue. Do not alter normal bindings.
        stage = Path(directory) / "commerce-entry"
        stage.mkdir()
        shutil.copyfile(ROOT / "game/game.cpp", stage / "game.cpp")
        shutil.copyfile(ROOT / "tests/fixtures/commerce/scene_bindings.hpp", stage / "scene_bindings.hpp")
        commerce = Path(directory) / "commerce-module"
        command = [compiler, "-std=c++23", "-O2", "-DNDEBUG", "-Wall", "-Wextra",
                   "-Wpedantic", "-Werror", "-Igame", "-I", str(include),
                   "-Itests/fixtures/commerce", str(stage / "game.cpp"),
                   "tests/commerce_module_tests.cpp", "-o", str(commerce)]
        if not run(command, "Compile synthetic authored commerce entry"):
            return 1
        if not run([str(commerce)], "Run synthetic authored commerce entry"):
            return 1
        if shared_gamepad:
            if not check_gamepad_marker(commerce, False):
                return 1
            # The exact same exported module + synthetic authored roles, but
            # no external provider header in its include search. Its X route
            # must use the genuine optional HostApi callback instead.
            native_stage = Path(directory) / "shared-native-commerce-entry"
            native_stage.mkdir()
            shutil.copyfile(ROOT / "game/game.cpp", native_stage / "game.cpp")
            shutil.copyfile(ROOT / "tests/fixtures/commerce/scene_bindings.hpp", native_stage / "scene_bindings.hpp")
            native_commerce = Path(directory) / "shared-native-commerce"
            command = [compiler, "-std=c++23", "-O2", "-DNDEBUG", "-UNDEBUG", "-Wall", "-Wextra",
                       "-Wpedantic", "-Werror", "-DPALMETTO_TEST_SHARED_GAMEPAD", "-Igame", "-I", str(include),
                       str(native_stage / "game.cpp"), "tests/commerce_module_tests.cpp", "-o", str(native_commerce)]
            if not run(command, "Compile shared native authored commerce entry"):
                return 1
            if not run([str(native_commerce)], "Run shared native authored commerce entry"):
                return 1
            if not check_gamepad_marker(native_commerce, True):
                return 1
        # Replay exact exported entry with the exclusive synthetic radio
        # binding, then without any external input provider on the new SDK.
        radio_stage = Path(directory) / "radio-entry"
        radio_stage.mkdir()
        shutil.copyfile(ROOT / "game/game.cpp", radio_stage / "game.cpp")
        shutil.copyfile(ROOT / "tests/fixtures/radio/scene_bindings.hpp", radio_stage / "scene_bindings.hpp")
        for mode in ("external", "shared") if shared_gamepad else ("external",):
            radio = Path(directory) / ("radio-" + mode)
            command = [compiler, "-std=c++23", "-O2", "-DNDEBUG", "-Wall", "-Wextra", "-Wpedantic", "-Werror",
                       "-Igame", "-I", str(include)]
            command += ["-Itests/fixtures/radio"] if mode=="external" else ["-DPALMETTO_TEST_SHARED_GAMEPAD"]
            command += [str(radio_stage / "game.cpp"), "tests/radio_module_tests.cpp", "-o", str(radio)]
            if not run(command, "Compile synthetic radio entry "+mode) or not run([str(radio)], "Run synthetic radio entry "+mode):
                return 1
            if shared_gamepad and not check_gamepad_marker(radio, mode=="shared"):
                return 1
        # Standalone and joined virtual transaction/accessory checks keep assert enabled.
        for index, source in enumerate(("tests/red_roo_tests.cpp", "tests/red_roo_context_integration_tests.cpp", "tests/pinna_pods_tests.cpp")):
            binary = Path(directory) / f"game-assert-fixture-{index}"
            if not run([compiler, "-std=c++20", "-O2", "-DNDEBUG", "-UNDEBUG",
                        "-Wall", "-Wextra", "-Wpedantic", "-Werror", "-Igame",
                        source, "-o", str(binary)], "Compile " + source):
                return 1
            if not run([str(binary)], "Run " + source):
                return 1
    print("All portable source fixtures passed; no native engine/scene/audio run.")
    return 0


if __name__ == "__main__":
    raise SystemExit(main())

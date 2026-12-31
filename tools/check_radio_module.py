#!/usr/bin/env python3
"""Strictly replay the actual exported module with neutral radio host fixtures."""
import argparse
import hashlib
from pathlib import Path
import shutil
import subprocess
import tempfile

ROOT = Path(__file__).resolve().parent.parent
# Exact reviewed development SDK headers (not a validated engine channel).
EXPECTED_HEADERS = {
    "815a522967a0052dca062d886ad43bc7020f4411",
    "1c589a98d4ebd19a1415103492d3f1110cb14f78",
    # NON-RELEASE development reference ef624eb0e0989f669b2adb3b2ec5df6a986cec9c.
    "82909460156733b946a611d1176c1ba5c510b32e",
}
SHARED_GAMEPAD_HEADERS = {
    "1c589a98d4ebd19a1415103492d3f1110cb14f78",
    "82909460156733b946a611d1176c1ba5c510b32e",
}

def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--vice-include", type=Path, required=True)
    parser.add_argument("--compiler", default="c++")
    args=parser.parse_args()
    include=args.vice_include.resolve(strict=True)
    data=(include/"vice/runtime/module_api.hpp").read_bytes()
    blob=hashlib.sha1(f"blob {len(data)}\0".encode()+data,usedforsecurity=False).hexdigest()
    if blob not in EXPECTED_HEADERS:
        raise SystemExit("HOLD: exact reviewed development SDK header required")
    with tempfile.TemporaryDirectory(prefix="palmetto-radio-entry-") as tmp:
        stage=Path(tmp)
        fixtures=ROOT/"tests/fixtures/radio"
        shutil.copyfile(ROOT/"game/game.cpp",stage/"game.cpp")
        shutil.copyfile(fixtures/"scene_bindings.hpp",stage/"scene_bindings.hpp")
        flags=[args.compiler,"-std=c++23","-DNDEBUG","-O2","-Wall","-Wextra","-Wpedantic","-Werror","-I"+str(ROOT/"game"),"-I"+str(include)]
        for label,sources in [
            ("radio-controller",[ROOT/"tests/radio_controller_tests.cpp"]),
            ("radio-port",[ROOT/"tests/radio_port_tests.cpp"]),
            ("radio-entry",[stage/"game.cpp",ROOT/"tests/radio_module_tests.cpp"]),
        ]:
            exe=stage/label
            subprocess.run([*flags,"-I"+str(fixtures),*map(str,sources),"-o",str(exe)],check=True)
            subprocess.run([str(exe)],check=True)
        if blob in SHARED_GAMEPAD_HEADERS:
            # Same game entry, genuine optional shared callback, no external
            # provider in its include search.
            exe=stage/"radio-shared-entry"
            subprocess.run([*flags,"-DPALMETTO_TEST_SHARED_GAMEPAD",str(stage/"game.cpp"),str(ROOT/"tests/radio_module_tests.cpp"),"-o",str(exe)],check=True)
            subprocess.run([str(exe)],check=True)
    print("Exact SDK source replay complete. No audio, device, game scene or native rendering.")

if __name__=="__main__":
    main()

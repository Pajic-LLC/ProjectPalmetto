# Combined source-only checks

Use the reviewed, externally supplied VICE runtime SDK header; the runner
checks its exact public development Git blob before any build. It neither
downloads the engine nor writes a consumer engine lock. This is source
compatibility evidence, not engine qualification or a playable build.

```sh
python3 -B tools/run_source_checks.py --vice-include /path/to/VICE/engine/runtime/include
```

The runner uses Python standard-library tests for local reference validation
and standalone GCC/Clang-style C++20/C++23 executables for gameplay intent,
context controls, SDK bridge and radio. It uses a temporary directory for
binaries, strict warnings, Release-equivalent `-DNDEBUG` and always-active
test checks. No private manifest, file references, media, engine execution
or runtime package is needed. A different SDK header, missing compiler,
failed case or unsupported safe filesystem must not be reported as success.

Use only neutral synthetic fixtures in public source and test output. Keep
actual scene bindings and generated local data outside Git. The optional
CMake targets and native runtime must be verified on the appropriate
platform separately; source tests alone do not establish native compatibility,
asset or animation acceptance, input hardware behavior or actual playback.

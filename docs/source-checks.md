# Combined source-only checks

Use the reviewed, externally supplied VICE runtime SDK header; the runner
checks its exact public development Git blob before any build. It neither
downloads the engine nor writes a consumer engine lock. This is source
compatibility evidence, not engine qualification or a playable build.

The current NON-RELEASE development reference is VICE
`ef624eb0e0989f669b2adb3b2ec5df6a986cec9c` (`module_api.hpp` blob
`82909460156733b946a611d1176c1ba5c510b32e`). See
[vice-dev-ref-non-release.md](vice-dev-ref-non-release.md). That SHA is
not a stable lock.

```sh
python3 -B tools/run_source_checks.py --vice-include /path/to/VICE/engine/runtime/include
# NON-RELEASE helper for the exact development SHA:
# python3 -B tools/prepare_vice_dev_ref.py --dest /tmp/vice-ef624eb0 --print-include
```

The runner uses Python standard-library tests for local reference validation
and neutral staging/trace custody, plus standalone GCC/Clang-style C++20/C++23
executables for gameplay intent, contextual controls, SDK bridge, radio,
readability HUD semantics and exported module callbacks. The native-smoke
validator tests use synthetic traces only; they never invoke its actual
admitted native runner. It uses a temporary directory for
binaries, strict warnings, Release-equivalent `-DNDEBUG` and always-active
test checks. No private manifest, file references, media, engine execution
or runtime package is needed. Any observed neutral source cooker receipt is
separate from actual native simulation/rendering. A different SDK header, missing compiler,
failed case or unsupported safe filesystem must not be reported as success.

Use only neutral synthetic fixtures in public source and test output. Keep
actual scene bindings and generated local data outside Git. The optional
CMake targets and native runtime must be verified on the appropriate
platform separately; source tests alone do not establish native compatibility,
asset or animation acceptance, input hardware behavior or actual playback.

## Separate portable cooker witness

The original neutral project parser and world source cooker were exercised
outside the source-check runner using exact VICE source
`f3616bb661a711eb8ca3bde1a2bd798681acb03a` in the cloud. The original
neutral manifest SHA256 was
`77be63cbf604010a55f7fc504108b777b6f61468d569513c6c732555cb7fdd2e`.
The generated cooked world had 8 entities, 1 region, 1462 bytes, SHA256
`99423a36204796522cc1f43357e579a807e3f21b7de12b92f41cafc2d7b345ed`.
This is a recorded **portable source parser/cooker witness**, not a native
runtime, physical controller, rig, acoustic, visual or playable result.
Neither generated world nor binary is committed.

At source integration, VICE main
`e467eba70b9c6b61f103286e9384c00509ee956b` and the inspected separate
importer candidate `a3647af8be6b68df4a51f9900ea7fdd4cdff0569` had the
same exact public SDK blob as the source-check runner. The authoritative
schema-2 validated channel at the inspected main remained unpublished
(`engine_version`, revision and engine run all null). These are inspection
receipts, never a stable consumer pin. Native-smoke separately verifies
actual declared dependency identities and offline preprovisioned source
checkouts before native admission.

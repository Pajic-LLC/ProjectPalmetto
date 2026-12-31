# Temporary VICE development reference (NON-RELEASE)

This repository currently has **no** stable `vice.lock.json`. The VICE
validated release channel is still unpopulated (`engine_version`, revision
and engine run are null). Leon approved pointing Project Palmetto at one
exact VICE main commit as a clearly marked **NON-RELEASE** development
reference for a real-world performance test.

| Field | Value |
| --- | --- |
| Kind | Temporary development reference, **NON-RELEASE** |
| Repository | [Pajic-LLC/VICE](https://github.com/Pajic-LLC/VICE) |
| Full SHA | `ef624eb0e0989f669b2adb3b2ec5df6a986cec9c` |
| `module_api.hpp` Git blob | `82909460156733b946a611d1176c1ba5c510b32e` |
| Machine-readable record | [`vice.dev-ref.json`](../vice.dev-ref.json) |

This SHA is an immutable development checkout identity. It is not a
validated engine release, not a stable consumer lock, and not permission
to package or publish. Recheck the live
[validated engine channel](https://github.com/Pajic-LLC/VICE/blob/main/release/validated-engine.json)
before any later stable pin.

## Build the Palmetto bridge against this SHA

Use a clean VICE checkout of exactly
`ef624eb0e0989f669b2adb3b2ec5df6a986cec9c`. Do not follow a moving branch
name.

```sh
python3 -B tools/prepare_vice_dev_ref.py --dest /tmp/vice-ef624eb0
cmake -S . -B build-bridge -DBUILD_TESTING=ON \
  -DPALMETTO_VICE_MODULE_INCLUDE=/tmp/vice-ef624eb0/engine/runtime/include \
  -DPALMETTO_VERIFY_SHARED_GAMEPAD=ON
cmake --build build-bridge
ctest --test-dir build-bridge --output-on-failure
python3 -B tools/run_source_checks.py \
  --vice-include /tmp/vice-ef624eb0/engine/runtime/include
```

`tools/prepare_vice_dev_ref.py` clones or reuses a VICE tree, checks out
the exact SHA above, and prints the runtime include directory. It does
not write `vice.lock.json` and does not change VICE release pointers.

The optional C++23 bridge test compiles against that checkout's
`engine/runtime/include/vice/runtime/module_api.hpp`. Source checks also
accept the earlier reviewed development headers so older local trees
remain usable; those older blobs are not this development reference.

## Engine API notes for this SHA

Palmetto last compiled against the shared gamepad-v1 SDK blob
`1c589a98d4ebd19a1415103492d3f1110cb14f78`. Relative to that header, this
SHA keeps `Context::control_vehicle(id, throttle, steering, brake)` and
the gamepad-v1 snapshot layout (`GamepadSnapshot` remains 64 bytes; the
14 semantic button bits are unchanged).

Since that last tracked SDK, VICE main also landed:

- [#608](https://github.com/Pajic-LLC/VICE/pull/608): immediate progressive
  brake pedal response in the shared Handling and ServiceBrake paths.
  Game modules still send normalized brake through `control_vehicle`.
- [#609](https://github.com/Pajic-LLC/VICE/pull/609): engine vehicle
  brakes, bias, ABS, and authored `mass_kg`. The public module API is
  opt-in through `vice_enable_vehicle_brakes_v1`
  (`read_vehicle_brakes` / `set_vehicle_brakes`,
  `read_vehicle_mass` / `set_vehicle_mass`). Existing modules keep their
  ABI. Palmetto does not export that opt-in on this development
  reference; authored mass stays an engine/content concern until a
  reviewed game binding needs it.
- Later append-only module tails after gamepad-v1 (visual joints,
  presentation proxies, motors, puppets, clip contact, vehicle brakes).
  Palmetto continues to probe optional callbacks by `HostApi` size.

This note records source compatibility for the named SHA. It is not a
native cook, playable build, or performance result.

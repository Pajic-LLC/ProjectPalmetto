# Unreleased-game VICE main pin

Project Palmetto is unreleased. Unreleased Pajic games track the latest
[Pajic-LLC/VICE](https://github.com/Pajic-LLC/VICE) `main` by an exact
immutable SHA, and bump that pin promptly as `main` moves. Released games
use validated-release pinning instead.

| Field | Value |
| --- | --- |
| Channel | `main` |
| Repository | `https://github.com/Pajic-LLC/VICE.git` |
| Full SHA | `537fa25eb6ab1920bf62849bdc679295b930a70b` |
| `module_api.hpp` Git blob | `82909460156733b946a611d1176c1ba5c510b32e` |
| Lock | [`vice.lock.json`](../vice.lock.json) |

The lock names a commit, not a moving branch. Fetch VICE `main`, confirm
this SHA is still the tip, and advance the lock in a reviewed change when
`main` has moved. After Palmetto ships, replace this `main` pin with the
canonical validated release: semantic version, exact SHA, upstream CI run
and consumer evidence from
[validated-engine.json](https://github.com/Pajic-LLC/VICE/blob/main/release/validated-engine.json).

## Build the Palmetto bridge against this SHA

Use a clean VICE checkout of exactly
`537fa25eb6ab1920bf62849bdc679295b930a70b`.

```sh
python3 -B tools/prepare_vice_pin.py --dest /tmp/vice-537fa25e
cmake -S . -B build-bridge -DBUILD_TESTING=ON \
  -DPALMETTO_VICE_MODULE_INCLUDE=/tmp/vice-537fa25e/engine/runtime/include \
  -DPALMETTO_VERIFY_SHARED_GAMEPAD=ON
cmake --build build-bridge
ctest --test-dir build-bridge --output-on-failure
python3 -B tools/run_source_checks.py \
  --vice-include /tmp/vice-537fa25e/engine/runtime/include
```

`tools/prepare_vice_pin.py` clones or reuses a VICE tree, checks out the
exact SHA in `vice.lock.json`, and prints the runtime include directory.
It does not change VICE itself.

The optional C++23 bridge test compiles against that checkout's
`engine/runtime/include/vice/runtime/module_api.hpp`. Source checks also
accept the earlier reviewed headers so older local trees remain usable;
those older blobs are not the current pin.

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
  ABI. Palmetto does not export that opt-in on this pin; authored mass
  stays an engine/content concern until a reviewed game binding needs it.
- Later append-only module tails after gamepad-v1 (visual joints,
  presentation proxies, motors, puppets, clip contact, vehicle brakes).
  Palmetto continues to probe optional callbacks by `HostApi` size.
- [#626](https://github.com/Pajic-LLC/VICE/pull/626): skip unused
  volumetric clouds, fix night self-lit clouds/fog, and log effective
  SSR/SSGI/`frames.csv` flags. `module_api.hpp` is unchanged from the
  previous pin.
- [#627](https://github.com/Pajic-LLC/VICE/pull/627): environment time,
  sun, moon, and weather debug scrubber.
- [#628](https://github.com/Pajic-LLC/VICE/pull/628): authored environment
  weather presets, and clouds stay under panorama skies unless the
  effective weather has no visible coverage. `module_api.hpp` remains
  unchanged.

This note records source compatibility for the named SHA. It is not a
native cook, playable build, or performance result.

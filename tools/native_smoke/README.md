# Palmetto: actual neutral mechanics trace (development-only)
 
The trace harness is an independent acceptance path for the existing real game
module, **not a gameplay implementation or playable release**. No private
scene, character model, tracks, music, rig, navigation assets or other
content is included; only the original neutral generated fixture is admitted.
No use of this tool publishes a validated engine or game. The default behavior
does not build or launch anything. Do not run a heavy native build on a user's
computer unless the supervisor has fresh measured safe CPU/GPU/memory headroom,
no competing workload and an exclusive authorized window. Do not modify a
working game checkout to do this test.

## Source-only check
 
```sh
python3 -B -m unittest discover -s tools/native_smoke -p 'test_*.py'
```
 
The synthetic records in these tests exercise only the strict trace parser and
expectations; they are **never** native observations or acceptable native
receipts. They deliberately fail dropped/extra ticks, duplicate JSON, incorrect
clock, missing physical hop, focus, NPC recovery/movement, early charge,
duplicate NPC reaction, fake carrier/camera, and neutral-media drift.

## Real (headless) VICE entry points
 
This is not a mock HostApi. The native driver uses VICE's actual:
 
- `vice_world_cooker --input neutral.vworld --output neutral.vworldc`;
- `world::load_world_snapshot`, `World::restore` and `AuthoredSimulation::reset`;
- `runtime::load_game_module` on the actual compiled Palmetto game module;
- `GameModuleLifecycle::start/update/frame/stop` with real world, physics and
  presentation; exactly one fixed 120 Hz update per step, matching
  `run_native_game` ordering: world clock, module update, actual solver,
  presentation, frame, and actual first-person view resolution;
- observed physical actor height/velocity/support, NPC displacement/velocity,
  carrier attachment and accepted native movement/mount commands; actual
  game-module intent and reaction phase are recorded through the opt-in
  observation hook, only once per valid update.
 
A private fixture-only pad provider sets semantic Xbox snapshots before each
actual update; it is not a USB/Bluetooth or OS gamepad test. The provider and
observer are included solely in the separately generated neutral test module,
not ordinary production builds. Their exported symbols and exact one-sample /
one-observation-per-tick are checked; the module remains the actual game source.
No engine driving/camera/gameplay behavior is substituted. The driver refuses
other projects, unrecognized scene size/role identities, and any audio emitter.

Five independent freshly loaded scenes limit carryover and give one unambiguous
NPC. Fixed ticks (120 Hz):
 
| Scenario | Semantic input | Required actual witness |
| --- | --- | --- |
| Hop | A@40 | one accepted command, actual upward and falling displacement, later grounded |
| Box | LT from40, B@50 | visible focus, one punch accent and NPC stagger → flee → recover → normal, actual movement and stop |
| Quick kick | LT from40, A@50–51 then release | short charge, one accepted quick accent and actual NPC movement/recovery |
| Charged kick | LT from40, hold A@50–179 then release | capped charge, no repeated/pre-release accent, one accepted comic recoil, real flee/recover |
| Vehicle/camera | View@70/100/170/250; Y@130/280; radio hold@200–219 then release | real first-person view and third-person/camera pose on foot and carried, actual attach/detach, no unrelated reaction/hop |
 
The neutral source stage intentionally has **no radio program**: this path
checks absence remains absence and selector input does not invoke unrelated
actions. Positive native station playback, pause/continuous phase, approved
audio assets and actual audio output must be checked later in a separately
authorized non-sensitive fictional fixture. No music generation or retrieval.
The rendered chase/first-person view, actual input hardware, art/rig animation,
visual/gameplay polish and native packaged-player acceptance remain separate.
No native gameplay yet claimed just because this code compiles.

## Supervised actual local diagnostic (not a release receipt)
 
The native CMake harness links the real VICE platform Runtime and solver. Engine
currently supports Metal/macOS and D3D12/Windows, not Linux; the provided
guarded runner is macOS-only, and the standalone CMake entrypoint is available
for a separately supervised Windows session. Only an explicitly admitted clean
game/engine checkout at reviewed **full** SHAs is accepted. No floating engine
pin, stable lock, version publication or hosted CI is created. The provided
test source must be included in the exact clean game commit with the neutral
stage generator and optional test observer supported by that module. A user or
supervisor must independently check current memory, normal pressure, CPU/GPU
headroom and exclusive access before using `--exclusive-admitted`.

```sh
# Example shape, replace both full SHAs and the explicitly provisioned executable.
# Run from the exact reviewed game checkout, with a new private directory outside
# both source checkouts. Never run by default on the user's active computer.
python3 -B tools/native_smoke/run_native.py \
  --game-commit <full-reviewed-game-revision> \
  --engine-source /path/to/clean/VICE \
  --engine-commit <full-reviewed-engine-revision> \
  --cmake /path/to/provisioned/cmake \
  --deps-root /path/to/already-provisioned/_deps \
  --out /private/scratch/palmetto-neutral-new \
  --exclusive-admitted --budget-seconds 900
```
 
The runner itself rechecks normal pressure and >=62% free memory at admission
and checks the normal-pressure/50% ongoing floor during its own bounded
build/test commands; it does not replace the exclusive supervisor or claim GPU
headroom. It uses two build jobs, kills only its owned process group on a
resource/time stop and preserves diagnostics, never removes the project or
stops another app. Native build dependencies must be provisioned independently. The runner refuses
to fetch dependencies, using CMake disconnected mode and exact clean canonical
Git checkouts under `--deps-root` (`joltphysics-src`, `miniaudio-src`,
`stb-src`, `cgltf-src`). If a future reviewed VICE baseline changes dependencies,
update this fixed contract explicitly. Actual engine FetchContent declarations
are checked and hashed before/after the run. The VICE cgltf declaration
`bbeb5b0b070ddacddac6852fb72143eb68454937` is an annotated Git tag object,
not a checkout revision. The exact object type and peel to official cgltf
commit `360db1a95480fe102ae9c69b27c5d101167ff5ba` are checked; the actual
clean HEAD must match that commit. Both identities are recorded in the
receipt. There is no host gate bypass. It checks exact source commits/trees and original
stage + injected *test-only* source SHA-256 before/after, actual CMake/compile/
link/cook return codes, binary/module/cooker/world hashes, five observed trace
hashes and strict semantics. The run's original private artifacts and logs
remain beside unsigned `receipt.json`. It reports blocked if any required
step is unavailable or fails. Source compilation or a synthetic trace cannot
create `ACTUAL_LOCAL_NEUTRAL_MECHANICS_DIAGNOSTIC_PASS`; that label refers solely
to this actual headless test process, not rendering, hardware input, audio,
packaging, native independent attestation, hosted-green CI or a released engine.
Share only the sanitized diagnostic status with the owner; do not publish trace
or binary outputs.

## Exact initial source review
At initial review, VICE #492 candidate SDK Git blob
`815a522967a0052dca062d886ad43bc7020f4411` matched the verified baseline
header. The neutral driver passed strict GCC C++23 syntax checking against
the real engine headers; the game module including synthesized pad observation
hooks was compiled as a cloud source shared object and the four expected
symbols were verified. Neither operation linked/executed the native engine.
Any revised module or actual engine release requires re-verifying exact source
and compiling the hooks, not reusing a stale receipt.

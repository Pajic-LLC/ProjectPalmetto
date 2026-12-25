# Portable movement and interaction prototype

This is **game-specific intent code, not an engine or playable game**. No scene,
character asset, content package, audio, proprietary media, executable, gameplay
module entrypoint or stable engine lock is included. The selected internal scene
and authored content are separately controlled and must never be copied here.

## Reproduce the portable checks

With a C++20 compiler in this repository:

```sh
cmake -S . -B build -DBUILD_TESTING=ON
cmake --build build
ctest --test-dir build --output-on-failure
```

Without CMake, run the same test entrypoint directly:

```sh
mkdir -p build
c++ -std=c++20 -Wall -Wextra -Wpedantic -Werror -O2 -Igame \
  tests/prototype_tests.cpp -o build/prototype_tests
./build/prototype_tests
```

An optional C++23 bridge test compiles against an **externally supplied actual
VICE module SDK**. It does not fetch an engine, introduce a stable lock, execute
VICE, or prove native game compatibility:

```sh
cmake -S . -B build-bridge -DBUILD_TESTING=ON \
  -DPALMETTO_VICE_MODULE_INCLUDE=/path/to/verified/VICE/engine/runtime/include
cmake --build build-bridge
ctest --test-dir build-bridge --output-on-failure
# direct alternative
c++ -std=c++23 -Wall -Wextra -Wpedantic -Werror -O2 -Igame \
  -I/path/to/verified/VICE/engine/runtime/include \
  tests/vice_bridge_tests.cpp -o build/vice_bridge_tests
./build/vice_bridge_tests
```

The verified source discovery baseline for this development work is VICE main
`4733689e155f7c7a2ea3ee3f82adcefb8039e4fb`, module header Git blob
`815a522967a0052dca062d886ad43bc7020f4411`. The exact 68,673-byte header
was compiled against in a temporary cloud test directory not included here.
At discovery the canonical [validated engine channel](https://github.com/Pajic-LLC/VICE/blob/4733689e155f7c7a2ea3ee3f82adcefb8039e4fb/release/validated-engine.json)
was still null. The SHA is an immutable development reference, not a stable
consumer lock. Reconcile current validated release and consumer compatibility
before packaging, per [engine sync](https://github.com/Pajic-LLC/VICE/blob/4733689e155f7c7a2ea3ee3f82adcefb8039e4fb/docs/engine-sync.md).

Verified API source: [game module ABI](https://github.com/Pajic-LLC/VICE/blob/4733689e155f7c7a2ea3ee3f82adcefb8039e4fb/engine/runtime/include/vice/runtime/module_api.hpp),
[authored character controls](https://github.com/Pajic-LLC/VICE/blob/4733689e155f7c7a2ea3ee3f82adcefb8039e4fb/docs/architecture/authored-characters.md),
[carrier/camera semantics](https://github.com/Pajic-LLC/VICE/blob/4733689e155f7c7a2ea3ee3f82adcefb8039e4fb/docs/architecture/character-carriers.md),
[fixed gameplay clock](https://github.com/Pajic-LLC/VICE/blob/4733689e155f7c7a2ea3ee3f82adcefb8039e4fb/engine/runtime/include/vice/runtime/gameplay_clock.hpp).

The portable cases exercise intent bounds, deterministic replay, focus and input
edge handling, observation-gated hopping, air control, landing recovery, tail
brace, camera and mount transitions, candidate rig catalog ambiguity/continuity,
and a stylized melee interaction with synthetic NPC reactions. Bridge cases use
actual SDK types and callbacks with a synthetic host only. No native engine,
rig playback, physics contact, rendered camera, radio playback or gameplay was
executed. Identical replay means identical input/observation sequences on the
same implementation, not promised floating-point cross-platform bit identity.

## One real module update (next integration lane)

VICE owns time, world, collision, physical character support, transitions and
vehicle simulation. Do not implement a second physics clock, capsule solver,
world or vehicle/radio subsystem in this game. The game module has an external
binding record for the authorized local scene's actor, camera, selected vehicle,
seat/exit anchors, animation rig catalog and authored NPC identities. Require
stable real IDs and host reads; don't invent a generic actor or use sample
IDs from another game. The `vice_bridge.hpp` is an optional SDK-facing seam;
not an exported `Game` implementation. A real entrypoint must instantiate
`PrototypeSession` and call its `step` once in each verified 120 Hz gameplay
update, as implemented by VICE's existing authored fixed-step host. If an update
is not known to represent one fixed tick, stop and reconcile that engine entry
rather than silently duplicating or dropping ticks. The external camera-relative
input transform produces world XZ analog input; button events are consumed once
per tick using `InputLatch`, ignoring repeats. On gamepad disconnect/reconnect
require fresh neutral input; do not synthesize held controls.

1. Obtain `vice_bridge::observe(context, actor, selected_vehicle_available)`.
   It uses real `read_character` and `read_character_attachment`. Invalid or
   absent data yields no control. Actual vehicle attachments must also pass
   `read_vehicle`; other carriers remain untouched. Map VICE walkable support,
   actual/pending vertical motion and measured velocity, not position height.
2. `PrototypeSession::step(input, observation.game, npc_overlaps)` returns
   explicit movement, camera mode/anchor, mount intent, semantic animation cue,
   and a single optional cartoon NPC reaction. `desired` is world XZ m/s; positive
   `jump_speed` is a one-tick upward-speed **request**, never a physical result.
   The bridge sets Y velocity intent to zero and uses `control_character`; only
   the actual `not_grounded` return permits one movement-only retry, zero jump.
   An accepted pending jump or observed support/velocity transition controls
   takeoff, rise/fall and landing. The built-in controller checks actual support.
   Auto-hop repeats when movement intent is sustained, and recovery/buffer/brace
   timing are provisional game tuning. Tail brace decelerates/pivots the
   character intent on walkable ground; it is not a physical tail collider.
3. Bind an actual selected vehicle and its scene-authored local anchors/reach/
   exit limits to `vice_bridge::VehicleBinding`. Entry/exit use VICE's
   `attach_character` / `detach_character`; an unsuccessful result cannot switch
   control or camera ownership. Only the subsequent observed attachment can
   switch. `route_existing_vehicle_controls` admits the existing vehicle controller
   only for an actual observed vehicle attachment without neutral/exit request.
   Neutral/exit uses the same vehicle host brake command; existing game vehicle
   dynamics remain in their own reusable/approved lane. The module must own
   one input route: never also dispatch the old character driver. On focus loss,
   neutralize the last confirmed vehicle via the existing controller if a new
   host observation is unavailable; don't guess a target or bypass SDK checks.
4. Reuse the existing camera rig/occlusion solver through a proper approved
   engine/game integration, default third-person and optional first-person.
   `CameraFrame` must come from the current real rig and match mode/anchor.
   `apply_camera` uses `set_camera_pose` and optional `set_camera_lens`. The SDK
   also has an opt-in local-first-person render request; implement that only
   with actual compatible camera, actor, carrier, world tick and eye transform.
   A camera mode flag alone is not a functional first-person camera. Camera
   collision, actor occlusion, lens, head/seat anchors and scene appearance must
   be verified in the actual runtime. No hardcoded copied camera poses here.
5. Candidate asset animation profile requires the actual **cooked rig catalog**
   name→index/duration supplied by a local verified importer/inspection. Never substitute
   glTF/source list order or guess clip indices. Candidate labels `Idle`, `Hop`,
   `Hop_Fast`, `Lean_Back`, `Tail_Kick` are accepted only if each exists uniquely
   with distinct actual indices and finite positive inspected durations. A hop choice stays continuous through observed
   takeoff/ascent/descent/landing, and restarts for a new observed cycle; the
   profile does *not* claim a separate landing or seated clip. Missing mapping
   is unavailable; never pretend a visual is ready. `AnimationRouter` binds via
   the SDK's real `read_animation` / `control_animation`; it does not restart a
   completed one-shot cue every tick. Actual imported clips, durations, timing,
   loop seam, eye anchors, tail pose and physical alignment need native visual
   verification. Cartoon kick timeline is configurable so the actual authored
   clip/reaction marker can be aligned later using `timing_from_reviewed_clip`
   only with an explicitly inspected accent timestamp; missing markers reject.
   Default abstract ticks are not measured from the asset. No real injury/damage/force model is present.
6. For cartoon NPC tests, map actual scene identities to stable nonzero game-side
   NPC IDs and obtain overlap candidates from the real approved game query/scene
   bindings. Input is a bounded collection of already-observed overlap eligibility;
   this layer implements no hitboxes, NPC creation, physical damage, or pathfinding.
   On a supported tail-braced interaction, a single stylized accent can emit one
   comic reaction for a valid observed overlapping NPC; duplicate/conflicting
   candidates are handled deterministically. Each target's `NpcReaction` emits
   stagger, flee and recover cues; it does not injure anything or choose real
   navigation paths. An actual rig/navigation/controller adapter must consume
   those cues and render movement before in-game claims. No verified NPC or
   interaction geometry is included.
7. Radio remains the existing playback/tuner system. Optional
   `observe_existing_radio` only checks actual `read_audio_program` capability
   and program timing via the SDK. If not available, return unavailable; do not
   invent stations, sample tracks, or claim playback. The existing approved tuner
   remains responsible for user inputs, continuous playback and listener policy.
   Reuse source via canonical engine/shared lane or approved game adapter, never
   copy historical game code or music into this public repository. Actual radio
   program is bound in the authorized local scene only.

## Acceptance before a first playable

- Author/inspect a real rig and actual cooked name/index/duration receipt, actor
  capsule profile and animation/camera bindings. Validate in-place root motion
  and feet/ground alignment; match hop, recovery, brace and comic interaction to
  real rig timing. Obtain asset licensing/provenance separately.
- Stage the authorized local test scene outside public Git, using source-only
  adapters and explicit private content authority; verify available resource IDs
  and no unintended visibility/copying. Confirm current verified engine build and
  compatible consumer/runtime versions; no floating or unvalidated stable pin.
- Build the actual `Game` module and project/cook/package using VICE's existing
  external `VICE_GAME_SOURCE` / `VICE_GAME_MODULE_INCLUDE` module contract and
  the actual scene project manifest. A compile of this proposal is not that build.
- Exercise real support/collision, repeated hop/landing, brace and camera toggle;
  enter/exit (including blocked exits), focus/device loss, authored animation,
  synthetic then actual game NPC overlaps/reactions, vehicle controls and approved
  radio playback. Verify rendered scene completeness and frame times on target
  hardware, then package one private playtest; no live/public release yet.
- Upstream any reusable engine defect with a neutral VICE regression fixture;
  keep game tuning, scene assets, narrative or unreleased content game-owned.

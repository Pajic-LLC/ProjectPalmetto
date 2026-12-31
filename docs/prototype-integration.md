# Portable movement and interaction prototype

This is **game-specific intent code, not an engine or playable game**. No scene,
character asset, content package, audio, proprietary media, executable, or stable
engine lock is included. An actual source-only game module entry is provided below. The selected internal scene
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
VICE, or prove native game compatibility. The current NON-RELEASE development
reference for that SDK is VICE `ef624eb0e0989f669b2adb3b2ec5df6a986cec9c`
([vice-dev-ref-non-release.md](vice-dev-ref-non-release.md)):

```sh
cmake -S . -B build-bridge -DBUILD_TESTING=ON \
  -DPALMETTO_VICE_MODULE_INCLUDE=/path/to/VICE-ef624eb0e0989f669b2adb3b2ec5df6a986cec9c/engine/runtime/include \
  -DPALMETTO_VERIFY_SHARED_GAMEPAD=ON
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
not itself an exported `Game` implementation. The own module entry below instantiates
`ContextSession` and calls its `step` once in each verified 120 Hz gameplay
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
   profile does *not* invent a separate landing or seated clip. Optional real
   `Drive_Seated` is used only when present in the exact cooked catalog. Missing mapping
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

## Contextual control and charge follow-up

The game-owned `ContextSession` and `PadRouter` consume semantic device snapshots,
not invented SDK controller events. Xbox labels: **LT** hold focus nearby visible
eligible game NPC; **A** tap quick comic tail kick or hold/release charged kick
while focused, ordinary hop outside focus; **B** one quick cartoon boxing accent
and one buffered combo input; **Y** enter/exit vehicle, **View** change camera.
Focus release, target/LOS loss, attachment, pause and device/focus loss cancel
an unfinished charge/strike, without synthesizing a release. Holding after the
bounded charge cap never repeats a contact. In a vehicle the existing drive and
radio context owns the trigger/face buttons; D-pad-left opens radio selector,
B cancels it, X selects Off, wheel release commits. These are semantic mappings
for an actual native input adapter, not device verification. The SDK revision
has keyboard/mouse events but no gamepad event ABI. The existing supported
CRASHOUT native input poller offers semantic `south`, `cancel`, `north`, `view`,
`lt`, `rt`, `hold`, `off`, stick axes and disconnection state; use one reviewed
snapshot per game tick from the authorized external adapter, not another polling
path or a copied proprietary source. Actual hardware verification remains.

The charge fraction is a continuous 0..1 HUD/animation cue. Tap and charged
pacing are distinct provisional game-unit profiles and must be synchronized to
actual imported clip markers. Optional cooked `Tail_Kick_Tap`,
`Tail_Kick_Release` and `Box_Quick` mappings take precedence over the existing
candidate full clip names only if the actual external verified catalog includes
them. `Tail_Kick_Anticipate_Low` and `Tail_Kick_Anticipate_Full` may drive real
VICE `control_animation_mix` at rate zero with continuous charge fraction **only**
when both actual cooked static poses and matched duration have independent
visual/authoring verification. Otherwise the mix is unavailable, never a claim
of a real held lean. Tap/charged and quick boxing marker timestamps remain
external measured inputs; defaults are deliberately abstract synthetic timing.
NPCs receive a single game overlap event per accent: punch stagger, lighter kick
or stronger comic recoil (normalized game cue, no injury/physical damage model).
No actual rig, device, camera HUD render, contact or audio is verified here.

## Actual module entry and original neutral stage

The repository now includes its own `game/game.cpp` exported VICE `ModuleApi`
entrypoint and local-first-person opt-in marker, `palmetto::RuntimeModule`,
`SceneSpec` role resolution, and original neutral source generation. This is
**not yet a native build or playtest**. The previous standalone intent/bridge
checks remain independent. To compile the actual exported entry with the SDK
and exercise its synthetic host callbacks:

```sh
c++ -std=c++23 -DNDEBUG -Wall -Wextra -Wpedantic -Werror -O2 -Igame \
  -I/path/to/verified/VICE/engine/runtime/include \
  game/game.cpp tests/module_entry_tests.cpp -o build/module_entry_tests
./build/module_entry_tests
python3 -B -m unittest discover -s tools/prototype -p 'test_*.py'
python3 tools/prototype/stage_neutral.py --out build-neutral
```

The generator exclusively creates a new folder, copies only the original
explicitly named game source files, and produces a `.viceproj`, a neutral
`.vworld`, generated colored prism meshes, and a role receipt. No engine build,
private assets, imported rig, audio, actual media, world fragment or native
hardware is touched. A `neutral-scenery` material role here means generated
vertex colors, not a qualified material shader or texture pipeline. The role
IDs are new synthetic UUIDs bound consistently in the source and fixture;
no actual private scene IDs are in Git. The test module must see the actual
full-fidelity required authored player, explicit spawn marker, camera, terrain,
vehicle and NPC UUIDs and SDK components; invalid/missing/duplicate IDs or
malformed role snapshots refuse startup. No auto spawn, teleport or fallback
legacy module. A bound rig always requires the actual cooked name/index/duration
catalog and separately inspected marker timing. The neutral fixture has no rig
and reports no animation claim, no station catalog and no audio claim.

The exact actual VICE development workflow from source is `vice project validate
<manifest>` followed by `vice project build <manifest>`. With a separately
qualified engine CLI, after verifying the isolated stage, the next commands are:

```sh
/path/to/exact/vice project validate build-neutral/palmetto-neutral.viceproj
/path/to/exact/vice project build build-neutral/palmetto-neutral.viceproj
```

A source-only stage does not prove these commands pass. Native runtime/cook and
actual physics/render/inputs still require independent evidence; no native
build, cook, scene parse or gameplay result is claimed by these source tests.
Do not install/copy actual local rigs, music, private maps or existing game
modules into any public source folder. For a private playtest stage, a separate
owner-authorized scenery admission/export tool and explicit fresh `SceneSpec`
header must replace the neutral fixture before actual cook. Inspect exact
resource/collision/role/asset rights and runtime compatibility; no arbitrary
legacy `.vworldc` or paired executable reuse. Player spawn, role UUIDs and all
rig catalog/marker/input values must be drawn from independently verified local
staging receipts. Engine source remains canonical; no stable lock is added.

Actual VICE `runtime.cpp` at discovery only supplies 120 Hz fixed update when
authored physics is enabled. `RuntimeModule` refuses variable/nonfinite delta,
neutralizes known authored controls on input/attachment/scene loss and clears
charge, focus, combo and prior device state. It also uses a one-second wall-time
**input watchdog**, not a second simulation clock, to cancel held input across a
silent pause/stall at the next writable update. Short silent host pauses without
an event are not a verified capability of this SDK; focus loss, explicit
inactivity and non-fixed update cancellation are tested. The existing world
clock is read for the SDK local-first-person request. Camera route uses only
real authored positions/anchors and actual VICE raycast results for neutral
occlusion and focus LOS; private scene camera quality still needs a runtime
review. The neutral visible primitives are not the target character art or map.
HUD labels below are current debug-context cues, not a rendered final HUD.

Actual SDK keyboard parity: F hold focus, Space hop or tap/hold/release kick,
B comic box, E enter/exit, C view, Q sprint, W/A/S/D or arrows move, mouse look;
R next radio station and X Off only in a mounted configured radio context.
Actual Xbox provider field mapping was read from CRASHOUT main discovery
`1a1d0fbd09d26513251a49e3dfe002e4ecfb33f9`, `game/radio_pad.hpp` Git blob
`7ec1ba94bba3e5719e950addb23da88416e58d47`. The source-only stage can optionally
reference that exact existing authorized external header without copying it:

```sh
python3 tools/prototype/stage_neutral.py --out build-neutral-pad \
  --native-pad-header /authorized/external/game/radio_pad.hpp
```

The private generated header invokes its actual existing `poll()` once per
writable gameplay tick and maps `south`, `cancel`, `north`, `view`, `hold`,
`off`, trigger and stick fields. The original provider has Apple GameController
and Windows XInput implementations; this integration does not vendor either
platform implementation, issue OS inputs, or claim real hardware validation.
Absent/unreviewed provider means no pad sample; keyboard remains usable.
Disconnect/neutral-rearm, no repeated hold contacts and radio ownership are
synthetically tested. The optional reviewed radio controller source may be
present in the combined tree, but module binding only occurs if an explicit
new dedicated stopped, muted, unbound local catalog is supplied. A previously
bound program is read-only; no adopted/rebound receiver and no station content.

An optional **synthetic smoke harness only** may provide a local uncommitted
`game/palmetto/palmetto_smoke_observer.hpp`, define
`PALMETTO_SYNTHETIC_SMOKE_OBSERVER` and implement this exact `noexcept` function:

```cpp
inline void palmetto_observe_synthetic_tick(
    const palmetto::ContextIntent& intent,
    const palmetto::vice_bridge::MotionReceipt& actual_dispatch,
    const std::array<palmetto::NpcReactionPhase,8>& phases,
    bool npc_reaction_accepted) noexcept;
```

The source does not contain a trace writer or include any observer by default.
It passes an immutable intent plus actual SDK dispatch/reaction receipt only
once per confirmed fixed update, for an isolated neutral fixture, not private
scene tracing. Do not add the generated header or trace to Git.


## Real-scene admission and radio ownership correction

`SceneSpec::neutral_fixture=true` is legal only for the exact public neutral
UUID role fixture, no imported rig/inspected timing or media and an actual SDK
`no_animation` observation. Only that explicitly unrigged fixture may use the
synthetic default timing and comic overlap envelope. Actual private stages set
`neutral_fixture=false` and require independently reviewed rig geometry, actual
cooked catalog (including tap/release/quick-box and matched static anticipation
pose pair), actual initial animation index/name/duration readback, and reviewed
clip marker durations matching the configured rate-one tick timing. This source
cannot itself certify private authoring/visual evidence; the private intake
must supply it. Actual geometry/marker proof does not establish contact.

For real-stage contextual interactions, additionally require an explicit
`InteractionProfile` with reviewed game-only radius/vertical overlap envelope
and actual reviewed actor plus each authored NPC capsule height/radius. The
module verifies those against live SDK reads and rechecks during fixed updates;
profile drift or unavailable LOS/readback cancels contextual targeting rather
than allowing a generic bubble. No real-scene synthetic fallback. A real stage
may instead explicitly set `disable_interactions=true` and leave the profile
empty: this permits reviewed movement, camera and vehicle testing only, with
no focus target, boxing, charged kick or NPC reaction. That interim configuration
is not a complete requested playtest. Missing or conflicting configuration fails
closed on module start. Actual collision and native visual/contact acceptance
remain separate, even with a reviewed game overlap profile.

The module exposes `ContextIntent::strike_actions_available` and
`vehicle_entry_available` as current readiness data, not a visual HUD. Vehicle
entry candidate is distance-checked against actual current carrier seat anchor;
engine attachment still performs its own authoritative eligibility checks.

Radio module adapter preserves existing owned station/cabin state if an
attempted new target's metadata is temporarily unavailable. It never disables
and loses ownership while the old station may remain audible. A genuine
mutating/host failure triggers best-effort close/mute in the writable callback,
with explicit unconfirmed silence on failure. VICE's actual `on_stop` callback
is read-only; release local state without claiming or attempting host control
writes there. Writable focus/update/device-loss cancellation neutralizes known
actor/vehicle and owned radio. A real teardown must own scene lifecycle.
Malformed undersized Event and Frame records reject access. Optional exact
reviewed #3 radio source port regression is a separate synthetic test:

```sh
c++ -std=c++23 -DNDEBUG -Wall -Wextra -Wpedantic -Werror -O2 -Igame \
  -I/path/to/verified/VICE/engine/runtime/include \
  tests/radio_port_tests.cpp -o build/radio_port_tests
./build/radio_port_tests
```

It requires the actual reviewed `radio.hpp` in the combined source tree; there
is no fake controller fallback. Test audio program snapshots are synthetic only.

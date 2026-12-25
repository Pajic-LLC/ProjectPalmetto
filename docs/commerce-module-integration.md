# Optional game-owned commerce and wardrobe module integration

This source connects the reviewed wardrobe and virtual RED ROO game states to
the existing VICE module's writable fixed-update callback. The ordinary public
neutral scene and existing movement-only/private visual bindings keep
`SceneSpec::commerce.enabled=false`: no new roles, effects, money, clothing
or evidence callbacks in those scenes. No actual garment/earbud mesh, vending
asset, rig binding, native provider, public playable, or stable engine pin is
supplied here.

## Actual module inputs and ownership

- An explicit authored `CommerceSpec` must name a freshly admitted nonzero
  scene generation, reviewed role catalogue, each NPC's optional initial
  costume kit and exact individual garment proxy entities, and optional vendor
  and drop-surface entities. Both the explicit presentation evidence callback
  and read-only observer must be provided; an empty catalogue or actual
  movement-only stage refuses enablement. Start rejects missing/aliased, character, wrong
  active-region or invalid spatial roles. Static scene/actor spawn identities
  are scoped to that admission; this is not dynamic NPC spawning or persistence.
  A new activation (process/module-local discriminator, separate from the
  owner-authored generation) rejects stale presentation evidence even when a
  test reloads the scene. Never reuse a generation for a new owner-local world
  admission or replay old UI commands after reload.
- During each actual admitted 120 Hz update, the port owns one wardrobe frame
  and one virtual drink update ordinal. Focus/device/modal interruption
  cancels pending selection/costume cues; invalid simulation deltas do not
  invent elapsed boost time. No renderer callback changes game state.
- An accepted comic NPC reaction is passed **after** the existing
  `NpcReaction::apply` returns true. An optional drink effect changes only
  the existing normalized comic cue before that same authoritative acceptance.
  No duplicated combat state, physical damage, automatic cash reward or
  terrain/contact assumption. The stronger reaction only permits accessories
  to become logical ground records. A separate current costume-pose request
  must match the previous accepted actor/spawn/sequence, current presentation
  evidence, and actual SDK `read_animation` clip ID/name/duration/playing/time
  in the authored reviewed costume marker window. No shirt from recoil alone,
  a clip name alone, a guessed ID, a stale phase or a missing native pose.
- One `ContextUseEdge` routes X, for garment pickup, virtual vending purchase,
  or virtual drink. Keyboard X on foot is available; mounted X remains the
  existing radio-off action. Y / E retains vehicle priority. Focus, charging,
  hopping, modal/radio, device-loss and malformed context block interaction.
  Existing external pad mapping does not assert a real west/X field: the
  optional native provider must actually observe and explicitly report
  `use_x_available` and `use_x_held`. No physical controller claim.
- A current synchronous `CommerceEvidenceProvider` is a game-owned, reviewed
  **presentation** adapter, not a VICE ABI extension. It must produce actual
  currently observed scene/activation/frame evidence, exact item revisions and
  individual proxy identity, actual placed/visible presentation and exact
  costume cue receipt. It may read the supplied host snapshot, must not retain
  host pointers, mutate gameplay, manipulate the clock or fabricate evidence.
  The port independently reads each exact authored entity, active-region
  pose, in-reach distance and solid ray to it, and rejects conflicting duplicate
  item proofs. It rechecks spatial reach after dispatch before pickup/purchase.
  An absent provider blocks module enablement; a temporarily unavailable
  provider, missing proof or ambiguous/stale explicit target never spends or
  collects. A failed action is not redirected to a second subsystem.
- Explicit optional menu intents perform equip/unequip/drop by current
  wardrobe item revision, only in the free on-foot context and not while X is
  held. Drop additionally needs an actual approved authored surface role and
  current proof. These are typed logical actions; no new menu UI, ground
  transform or visible garment is implemented here.
- RED ROO uses its reviewed virtual-only transaction and expiry state; after
  one explicit drink, it modifies only the existing qualified movement
  request and normalized reaction cue before their ordinary SDK paths.
  Driving, camera, mount and support ownership remain unchanged. No real
  payment or external product.
- `CommerceSnapshot` is a synchronous read-only game/renderer/UI seam with
  scene/activation/current fixed tick, separate current presentation-proof
  readiness, item logical states, prior accepted
  costume requests (not proof), virtual transaction and action outcomes.
  Views/spans live only during the callback; no retention or mutation.
  Start publication comes after the normal radio startup succeeds, and stop
  publishes disabled state without mutating an engine host. State is not
  evidence of draw, placement or audio.

`PickupDomain::pinna` is reserved for the later Pinna Pods pair adapter.
This port never reinterprets a Pinna selection as clothing or a purchase.
Pinna must extend the same exact selected-item dispatch (one X grant), own
its pair identity and both ear roles, and use one shared controller
receiver route rather than a second listener/emitter. The actual Pinna
pair and radio-visual wiring are **not** installed or enabled by this
module change.

## Exact missing engine/presentation capabilities

The inspected public VICE module API has `read_entity`, `raycast_solid`,
`read_animation`, `read_rig_node`, spatial/camera/character controls,
`set_render_mesh_pose`, and generic component state. Spatial presence and a
ray are not rendering visibility. Setting a pose or material is not a
visibility/resource-instance swap. The module SDK exposes no demonstrated
spawn/despawn for gameplay-owned pickup proxies, actual mesh visibility
read/write, runtime skinned garment binding or safe distinct equipment/ear
attachment API. Generic component storage alone does not produce visible art.

A minimal reusable **upstream VICE** lane should add, with append-only
negotiated SDK records, ownership/phase checks, and real native tests:

1. Authored, bounded presentation-proxy pool acquisition/release (or generic
   scene-owned spawn/retire), with exact instance-generation IDs and actual
   created/retired/current-visibility readback. No duplicate proxy for one
   item or stale handles after a world reload.
2. Explicit render-instance set/read visibility, resource binding and local
   transform. Return actual accepted resource/slot/instance revision; preserve
   old assets and existing module ABI when capability unavailable. Ordinary
   cosmetic toggles must not mutate physical character/vehicle collision.
3. Reviewed distinct rig-node attachment/skin binding with readback of
   actual target rig, node identity, resource/instance revision and current
   visible state (left/right ear separate, head/eyes/torso separate). Reuse
   rigged garment mesh skinning and authored transform; never invent bone IDs
   or weights. Check first/third person, hop and mount.
4. Current authored animation-event/pose cursor and playback-instance
   identity (not a name-based shortcut) for costume dislodging/pose cues.
   A scene adapter then observes exact actual visual rig/marker and produces
   current evidence rather than self-asserting gameplay requests.
5. Keep actual contextual input routing game-owned; verify a real native
   west button provider and focus/mount/radio transitions with device tests.

Do not enable the actual private scene's commerce catalogue until its
assets/roles/visual proof provider, native VICE capability, actual receipt
path, and visual/gameplay acceptance are verified. Existing frozen private
visual stage is unchanged.

## Verification

The portable runner compiles normal production `game/game.cpp` and original
module tests with default-disabled commerce, then separately copies those
exact module-entry bytes next to a **test-only** authored scene binding and
compiled synthetic provider. This independently exercises actual exported
`vice_game_module_load` / start / update / input / stop against a mock VICE
HostApi using current role/pose/presentation receipts. Synthetic fixture is
not included by the ordinary stage generator.

Tests cover accepted outfit reaction and revision-bound acquire/equip/drop,
strong pose custody, missing/wrong/late/stale evidence, vendor transaction
and real movement intent, region/LOS and role collision, input/cancellation,
pinna exclusion, and explicit experimental pad capability. They do not
create real visual objects, play media, run a real world, sign/install a
build, or qualify a VICE release.

```sh
python3 -B tools/run_source_checks.py --vice-include /path/to/reviewed/vice/runtime/include
```

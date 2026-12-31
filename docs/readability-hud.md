# Minimal contextual HUD state (source only)

The discovery public VICE SDK
(`4733689e155f7c7a2ea3ee3f82adcefb8039e4fb`, module API blob
`815a522967a0052dca062d886ad43bc7020f4411`) is an immutable inspection
reference. The current unreleased-game pin is in `vice.lock.json`. Its `Frame` provides clear color and
optional offline-focus/blur state; no module game HUD text, quad, marker,
world-to-screen or overlay draw callback is exposed. The runtime's
`VICE_RUNTIME_HUD` / `window->set_debug_overlay` is host-owned performance
instrumentation, not a game HUD interface. In the existing public consumer
source, the game `on_frame` sets clear color; its native input wrapper
suppresses conflicting controls while a menu holds input. Do not use the
diagnostic overlay, logs, scene mesh edits or blur as fake gameplay HUD.

The standalone `game/palmetto/readability_hud.hpp` maps a fresh
`ContextIntent` plus verified presentation/input/vehicle/radio availability
to a bounded, typed HUD state. It stores no gameplay timer, never changes
focus or tuning, and has no text art, icon imports, real-world target data or
engine calls. No scene, actual device, rendering or image is included.

## Layout intent (pending actual renderer)

- Ordinary exploration: at most two small action chips, e.g. Hop and Focus,
  or Hop and Enter when the live vehicle candidate is verified.
- Held focus: one subtle target marker **only if** the current selected
  game identity can be projected and verified visible by a real renderer.
  No eligible target: no marker; offer release instead of impossible attacks.
- On focused target: two compact semantic actions, Tap/Hold Kick and Box,
  **only when actual current support, target validity and strike-controller
  cooldown readiness are established**. A visible focus target alone does not
  prove an action is available. Otherwise keep the marker and only a release
  hint. Charging: one continuous compact progress arc/bar sourced from actual charge
  fraction, one release-action chip and one release-focus cancel chip. No
  explanatory paragraphs, redundant center-screen prompts or duplicate
  target/meter elements. Full charge has an explicit visual state beyond color.
- During a locked strike: remove charge meter and fresh attack prompts;
  one release-focus cancel action at most.
- Mounted: no foot marker/meter; Exit and Radio Hold only when available.
  During an actual open radio picker: confirm/release, cancel and Off are the
  only contextual chips. A pending mount does not prematurely show the next
  context. Lost focus/input/unavailable mode hides stale content.

The prompts contain semantic action and gesture, never a hardcoded
device glyph. The approved native input binding resolver maps them to active
keyboard/controller controls (e.g. held focus, A tap/hold/release, B box,
vehicle interaction and radio picker) and hides chips if binding evidence is
unavailable. Render shapes and labels using an original consistent visual
system; ensure contrast, readable scale, safe areas and non-color status cues.

## Native integration required

1. Upstream a generic VICE HUD/presentation extension after engine
   reconciliation: a bounded, size-checked append-only module draw or
   presentation contract and renderer-owned post-scene compositor with DPI,
   safe-area, font/layout, screen-space shapes and accessibility support.
   Render callbacks are read-only; no retained game pointers/strings across
   ABI boundaries. Validate legacy hosts, resize and focus loss.
2. Use the actual local scene identity-to-entity binding and current camera to
   project the selected world anchor. A planar relative vector or NPC ID is
   **not** a screen position. Occluded, behind-camera, unbound or off-screen
   targets do not receive fabricated markers. Actual projection/occlusion
   evidence and a verified visibility policy are required.
3. Module update derives this from the latest authoritative context only;
   presentation uses the latest bounded state, never feeds UI state back into
   physics, attack, camera or audio ownership. Clear when the device, scene,
   actor, attachment or focus changes; real radio readiness/open state and
   verified eligible in-reach vehicle proximity supply options. An explicit
   authoritative strike-readiness option defaults false; the module must
   supply true from the settled/current target plus controller readiness,
   never infer it from focus visibility or a semantic hint alone.
4. Native visual acceptance after actual build: 1080p and resize/DPI,
   both cameras, target visibility loss, tap/hold/full/release charge,
   strike/cancel, vehicle enter/exit, radio menu, lost input/focus. Inspect
   clipping, readable contrast, no clutter and no stale/premature prompts.

Portable fixture build (source-only, neutral IDs and inputs):

```sh
c++ -std=c++20 -O2 -DNDEBUG -Wall -Wextra -Wpedantic -Werror -Igame \
  tests/readability_hud_tests.cpp -o /tmp/palmetto-readability-hud-tests
/tmp/palmetto-readability-hud-tests
```

This does **not** establish an actual drawn HUD, UI render performance,
projection API, native engine support or gameplay verification.

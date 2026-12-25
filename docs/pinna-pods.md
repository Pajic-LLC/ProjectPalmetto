# Pinna Pods: optional personal radio

Pinna Pods are an original fictional accessory, not a real device brand, protected logo or source of media. One earbud pair is one owned item; it has two distinct presentation slots, left and right, each supplied by actual reviewed rig bindings. Do not identify an ear socket or infer a model's fit by filename or material name.

## Acquisition and wearing

The game may register a unique pair only from an actual authoritative NPC wearing observation with both current reviewed ear bindings, current scene/wearer/spawn/frame and unique pair ID. A static NPC identity cannot register another pair in the same scene merely by changing its spawn ordinal. An accepted **game-owned comic reaction** can authorize a drop attempt, not create an object. Within 120 accepted gameplay updates, require actual current proof that both earbuds were removed and the exact pair is physically available on the ground. Missing, stale, different-wearer or incomplete proof does nothing. Pickup requires the exact current pair revision selected through the existing exclusive contextual X arbiter, a current visible/reachable item proxy in the same active region and still-free on-foot interaction. A garment selection is a different pickup domain; it cannot also acquire Pinna Pods. No second raw X binding, item inference, or automatic replacement of a previously owned pair.

Pickup stows the one owned pair. It does not activate, retune or equip anything. The game can explicitly open the existing radio selector on foot when the pair is owned, verified current player left/right bindings are both available, and the current context allows radio actions. Hover reads the existing station's live metadata only. Cancel changes nothing audible. Committing a station chooses personal listening and requests both exact ear visuals; this is a **visual intent**, not proof the actual mesh is fitted or drawn. Off (null station selection), including in the vehicle, removes both visual intents and clears personal listening preference but keeps the pair owned. Zero volume is not station Off.

## One program bank

Use the one already authorized radio::Controller and its existing continuous, listener-relative station programs. pinna::Listener references that controller; no new emitter/program, media, transport, cue reset, song copy, position or listener source is created. Do not run its receiver/selector logic in parallel with the stock cabin-only RadioPort path. Future integration replaces only that eligibility/command path.

The controller's route is none, cabin, or personal. The existing cabin-only methods remain compatible. While mounted, the car route has precedence and buds visually stow. When leaving the car, a pair whose personal listening was explicitly selected resumes that same selected station at its live clock, using the same output; if the pair was merely picked up and never chosen, leaving the car mutes without changing the tuned station. Moving from cabin to eligible personal (or back) with the same tuned station and gain does not even write a gain command. Selecting another station uses the original mute-then-enable transition exactly once, never transport restart. Opening/hovering a wheel does not equip or retune. A selector opened in one ownership mode cannot commit after context/device/focus changes.

Ineligible or unconfirmed current wearer/ear binding, other modal command owner or lost focus must never manufacture an input action. Missing ear binding or active-view loss hides personal visuals and mutes the personal receiver; valid context can resume an already chosen live station. Metadata read failure hides unconfirmed visuals; it is not proof of mute. Host errors and unavailable routes return the original controller's explicit statuses; a failed control cannot claim silence. Before scene replacement, the existing writable controller teardown owns muting its programs; the Listener refuses another scene or host, clearing only its own state without canceling someone else's current selector, rebinding or writing to stale context. Owned pair survives explicit scene generation change; ground/NPC observations and temporary listening preference do not. Fresh session requires a newer generation. No save/database changes are included.

## Evidence and next integration

The standalone pure C++ inventory tests use exact existing accepted game reaction, wardrobe actor references and common contextual-use arbiter. The existing radio controller tests now additionally exercise both receiver routes, one program bind per station, live synthetic song/phase, hover/cancel, select/Off, actual attachment transition, exact left/right intent, context loss, missing ownership/slot, stale host and write failure. All cue names and lengths are invented test values; no tracks or commercial media are fetched, reconstructed, bundled or generated. Optional dedicated portable CMake recipe:

```sh
cmake -S tests/pinna_pods -B /tmp/palmetto-pinna-build -DPALMETTO_VICE_MODULE_INCLUDE=/path/to/verified/vice/engine/runtime/include
cmake --build /tmp/palmetto-pinna-build
ctest --test-dir /tmp/palmetto-pinna-build --output-on-failure
```

The source lane does not bind controls in the actual app, place NPC accessories, fit an ear mesh, generate music, render a wheel or change the first playable/engine pin. The game module must connect genuine authored pair/drop/pickup observations and exclusive item domain, real player ear fit, existing D-pad/keyboard selector ownership and authorized local station catalog. Native visual, audio phase, physical pad, actor attachment/transition and rollback verification remain mandatory before declaring the feature playable.

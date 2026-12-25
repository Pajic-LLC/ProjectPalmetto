# Optional radio controller

The game-owned radio controller in `game/palmetto/radio.hpp` uses the actual
VICE runtime SDK's append-only audio program tail. It is not a second audio
engine, station clock, world loader or vehicle controller. It requires the
caller to supply an authorized catalog of dedicated, muted, **stopped and unbound** audio
output entities and ordered cue entities in an isolated scene, with local
metadata. No content or catalog data is shipped here.

- Validate the exact chosen VICE SDK and runtime release independently.
  The API was inspected and compiled against the public development SDK
  at `4733689e155f7c7a2ea3ee3f82adcefb8039e4fb` for this source-only change.
  That is an immutable test reference, not a stable pin or qualification.
- Construct with an owned catalog before callbacks. In a writable host phase
  call `start(host)` once on a fresh scene. It validates available audio
  and program callbacks then binds each station once using
  `bind_audio_program`, and opts each output into listener-relative playback.
  A legacy host, pre-existing receiver (including a muted but already playing
  output), audible unrelated cue, invalid catalog
  or failed binding is rejected. The SDK cannot read bound cue identities,
  so the controller never adopts or silently rebinds another receiver. VICE
  restores existing emitter time if its playing flag is set, even at zero
  gain; stopped outputs are required for the configured initial phase.
- Use `tune(host, index)` (nullopt means Off), `next(host)`,
  `set_cabin_active(host, bool)` and `set_volume(host, 0..1)` in writable
  callbacks. Cabin exit only mutes the tuned output. Switching/Off/volume
  never stop, reset, pitch-shift or rebind a program. VICE owns the live clock.
- A selector opens with `open_selector()`, highlights via `hover(index)`,
  and reads `preview(host)` from the authoritative station snapshot without
  retuning. `commit_selector(host)` tunes; `cancel_selector()` does not.
  `current(host)` and `observe(host, index)` read live cue indices and frame
  positions. Metadata comes from the caller's catalog; returned string views
  remain valid only while the controller exists. Unknown/inconsistent
  snapshots return no metadata instead of stale labels.
- `close(host)` best-effort mutes only owned programs on the same host in a
  writable phase. A host write failure enters faulted state; no further tune
  is attempted. The SDK has no unbind operation; a partially bound scene
  must be recreated before a new controller starts. A failed mute is not a
  guarantee of silence. The controller does not retain a host API pointer
  or invoke callbacks in its destructor. The caller owns scene lifecycle
  and actual cabin state, including scene teardown before changing host or
  scene. A reused HostApi context pointer alone is not a scene identity; native
  integration must enforce this lifecycle boundary.

## Portable synthetic check

With the exact SDK header available through an authorized local VICE source
tree (set the include root to that tree's `engine/runtime/include`):

```sh
c++ -std=c++20 -Wall -Wextra -Werror -I "$VICE_SDK_INCLUDE" \
  tests/radio_controller_tests.cpp -o /tmp/palmetto-radio-tests
/tmp/palmetto-radio-tests
```

These tests use fake HostApi callbacks and neutral metadata, a simulated
host sample clock, and **no audio files**. They verify call behavior and
state rather than actual playback. Native listener movement, audio, input,
UI, saved scene recovery, runtime integration, scene ownership and asset
rights still require separate verification. The private caller must not
install this alongside another receiver targeting the same emitters.

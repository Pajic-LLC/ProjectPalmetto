# Optional authored radio wheel and module observation

This adds a synchronous, game-owned presentation contract, not an audio engine,
not a native wheel renderer and not a music catalogue. Ordinary scenes remain
silent when no explicit station catalogue is authored.

- `SceneSpec::own_radio` still supplies exclusively owned, muted, stopped,
  unbound station outputs with ordered authored cue entities. Existing
  station ownership, listener-relative route and continuous transport guards
  remain intact. The populated scene cannot simultaneously adopt a legacy
  receiver with `existing_radio_probe`.
- `radio_wheel_slots` optionally maps fixed wheel positions to catalogue
  indices. Empty mapping means dense legacy order. A populated mapping must
  contain every catalogue station exactly once; empty segments remain empty. Explicit
  positions are 12 o'clock clockwise with nearest-centre hysteresis; dense
  legacy fixtures retain their existing selector orientation.
  Confirming an empty segment cancels, without selecting Off or the last hover.
- `radio_observer` receives a fresh `radio_display::Snapshot` after each
  update/cancellation. Titles, creators and phase are read from the **actual
  current** host program snapshot; malformed/unavailable reads omit the track.
  Catalogue label, selected station, receiver route, hover slot (including
  empty vs explicit Off), preview and current track are separate facts.
  Observer string views are valid only during its synchronous invocation.
  Copy into the actual UI model if retaining anything. This observer does not
  draw text, logos, wheel backgrounds or other graphics.
- Pad selector opening/hover does not retune. Confirm uses the existing
  receiver controller; mounted X selects Off when the selector is closed,
  or previews Off while open. Keyboard R/X behavior is unchanged.
  Cancellation and release clear the display as appropriate; the read-only
  VICE stop callback performs zero audio host writes.

## Native development admission

The ordinary adapter uses existing VICE cooked sound/program resources. Check
the exact selected VICE cook/import and scene resident audio memory constraints
before assigning a real catalogue. If exceeded, do not shorten tracks, compress
the wheel, omit stations, copy a prior receiver or load all media into memory.

For a separately reviewed owner-local long-file provider, set
`SceneSpec.local_radio = {factory, expected_stations, output_probe}` and author
no `own_radio` or `existing_radio_probe`. The probe is a **distinct**, stopped,
zero-gain, unbound VICE emitter with a real cooked sound resource (not a station
or old player receiver), positive duration and actual host `output_active`.
The host's actual native audio device starts only after a drawable; startup
checks probe ownership but defers provider factory/prepare until that output
is active. No host audio writes, no device creation or source reads in headless.
Loss of output/focus/device/cabin silences the local route without resetting
its broadcast clock. Probe drift, malformed admission, failed receiver write or
host loss closes the exclusive provider and prevents reactivation in that scene.
Read-only module stop disposes the privately owned queue, not a World emitter.
A close failure is explicitly reported as unconfirmed silence.

The factory must use explicit launcher/manifest authority and canonical
owner-approved local paths, never CWD/ancestor discovery, remote fallback or
public media. It must admit the **whole** reviewed catalogue (exact file/cue
identity, original order, format, metadata, sparse wheel position, true output
sample rate/phase), report real provider observations and own one bounded
file-backed receiver lifecycle. No partial station fallback or parallel cooked
station bank. `set_receiver` is refreshed each accepted update; muted/exit
must not reset the broadcast epoch. The existing sparse wheel, observer and
selector code works for both mutually exclusive routes. Any device-specific
provider remains separately staged and independently reviewed. Generic source
does not include a platform audio queue, file reader, catalogue, media or logo.
No public paths, media or private catalogue identifiers belong here.

Cooked-route authoring uses a real `vice-sound 1` descriptor/resource for each
cue, silent unbound cue entities, and distinct dedicated station outputs. A
first cue may also be its own output when explicitly authored. Outputs start
stopped, gain zero; VICE owns the running audio-frame clock. Runtime reads an
actual attached owned carrier before enabling cabin audio. VICE listener-relative
output ignores world-source distance and retains audio-clock continuity when
unselected, muted or visual simulation speed changes. No stale emitter custody.

Private native acceptance: exact source/SDK and authorized media receipt;
every intended station/slot and original track ordered and admitted; no fallback
to legacy module or prior receiver; enter actual vehicle, drive away from spawn,
switch first/third person, hover each populated and empty position without an
audible retune, confirm and check current cue, Off, exit and wait then enter
again with the advanced broadcast, lose focus/device, exit/stop, confirm
silence, no second receiver, and check actual visible metadata/logo wheel
separately from source state. Record only redacted counts/booleans, not private
song names or source paths.

Run portable tests with an exact reviewed development SDK header (no stable
engine pin):

```
python3 -B tools/check_radio_module.py --vice-include /path/to/vice/runtime/include
```

The exported module entry is copied unchanged into an isolated synthetic
binding directory for this test. Synthetic providers, labels and clocks exercise output authority, exclusive all-station admission, close and multi-cue
phase/readback, the actual game mount/drive/exit path and the selector state;
they are not evidence of hearing audio or native hardware/controller behavior.

# Qualified zoo physical interaction (development)

An optional package adapter for the reviewed original protagonist rig's
`Tail_Kick_Tap` only. It does not turn on new behavior for existing pedestrian
capsules, require assets in this repository, or replace an installed build.

A qualified module has to register and actually begin the intended target's
active VICE profile, then bind one `palmetto::qualified_tap::Port` to the source
and that target during startup. In its normal fixed update, obtain the actor's
actual character snapshot and the target's full-fidelity entity snapshot.
The adapter's `approach` checks the visible clip geometry against an actual
solid world ray to the selected actor. Feed its relative direction, preferred
gap and alignment into the game's strike planner. A ray is not a hit.

At animation onset play the original one-shot clip. Renew the port only for
the selected active tap; cancel for loss of focus, a mount, unavailability,
or no target. Actual interaction comes from VICE's one-step, target-scoped
Jolt contact. Game code neither supplies a force nor commands a fall. Do not
also send a scripted dummy reaction to this actor. Unmeasured hands, charged
kicks and other rigs are excluded pending their own geometry qualification.

The adapter was exercised from an ad-hoc-signed development module in an
isolated full zoo scene with the separate high-detail staff rig. The test used
SDK gamepad packets, not a physical controller. It is not a playtest release
or proof of end-to-end recovery from every resulting pose. The upstream
module ABI is a development dependency, not a revision of the stable channel.
Use `PALMETTO_VERIFY_QUALIFIED_TAP=ON` with the compatible external VICE SDK
for the portable contract checks.

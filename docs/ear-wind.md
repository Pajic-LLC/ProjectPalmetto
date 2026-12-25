# Visual-only secondary ear motion (source foundation)

When the authored vehicle/seat state says the character is actually attached
to an open-top car or a motorcycle, the game can feed observed model-local
relative air velocity to a fixed-step 120 Hz, bounded damped spring. Acceleration,
braking, crosswind and open/closed cabin transitions change the two independent
ear chains smoothly. Missing, stale, malformed or inactive input resets rather
than latching an old pose. Closed cabin/on foot have zero target. Flutter is a
small deterministic stylized visual component, not actual environmental wind.

This header owns game feel only and never writes physics, collision, root
motion, camera, input, assets or renderer. Named joints resolve exclusively from
the reviewed, ordered cooked rig metadata with per-joint local orthogonal axes
and bounded weights. No hard-coded character-specific joint index. Physical
nodes, ancestors of physical nodes, duplicate/overlapping/invalid chains and
unreviewed axes fail closed. Output is a complete bounded parent-local
quaternion delta list (`local_base.rotation * delta`). Future authoritative host
adapter must use the final presentation pose for Pinna Pods and other ear
attachments, not raw base animation; if absent, do not claim visual movement.

Actual VICE SDK presently has base node readback and whole-clip animation
blend, not a verified visual-only per-joint override. The separate generic VICE
source work must establish one ephemeral authoritative visual pose overlay used
by actual rendering/skin cache and matching readback, with explicit opt-in,
protected physical topology, and expiry on update/focus/unload/restore. The
ordinary scene, input and first playable candidate remain unchanged here.
No asset or native proof, no stable engine pin.

Focused portable source test:
```sh
c++ -std=c++23 -O2 -DNDEBUG -Wall -Wextra -Wpedantic -Werror -Igame \
  tests/ear_wind_tests.cpp -o ear-wind-test
./ear-wind-test
```

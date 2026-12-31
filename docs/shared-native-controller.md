# Shared VICE native controller subscriber

The ordinary exported Palmetto module opts in via
`vice_enable_gamepad_v1` and reads the actual optional VICE host snapshot
once per accepted writable gameplay update, before the existing PadRouter.
The reviewed source header is VICE #494's exact
`module_api.hpp` Git blob `1c589a98d4ebd19a1415103492d3f1110cb14f78`;
the former `815a522967a0052dca062d886ad43bc7020f4411` SDK still compiles.
The current NON-RELEASE development reference
`ef624eb0e0989f669b2adb3b2ec5df6a986cec9c` keeps the same gamepad-v1
snapshot layout; its `module_api.hpp` blob is
`82909460156733b946a611d1176c1ba5c510b32e`.
Missing old table extent, absent callback, unavailable host result,
unfocused/unarmed device, malformed values, repeated/ skipped sequence,
and missing or ambiguous button transitions fail closed. No input from frame,
event or stop callbacks and no second native provider. Existing explicit
neutral smoke/external provider selection remains exclusive when actually
staged; omit that local header for the normal shared native subscriber.

Existing game intent remains authoritative:

- Left stick: movement or vehicle steering (radial .15 deadzone).
- Right stick: camera or held radio selector hover. View: camera mode.
- On foot LT focus, B quick cartoon interaction, A hop without focus or
  existing focused tap/hold/release charge, RT sprint. Y enters/exits an
  eligible current vehicle. X is the existing single contextual use grant.
- Mounted RT throttle; LT brakes forward travel, requests signed reverse
  near standstill or reversing when RT is released. No new physics solver.
  D-pad left opens the existing held selector, right-stick hover only,
  release confirms existing selection and B cancels. X selects off inside
  selector or turns radio off when closed. The existing program bank is
  neither re-bound nor restarted. A complete unobserved selector hold has
  no legitimate hover interval and cannot tune.
- A press and release accumulated by the genuine host within one accepted
  snapshot is a real short tap when ordering is unambiguous. We do not invent
  a short tap between native provider polls. Input loss cancels, never releases
  a charge or commits a selection. Initial/reconnected devices and game-side missed snapshots require raw
  neutral rearm (before stick deadzone rescaling); keyboard controls remain the fallback. The explicitly staged legacy
  held-only provider keeps its previous input behavior.

New opt-in L3/R3 gesture stays separate and unavailable until original clip
mapping/pose blend and source qualification; this adapter does not assign
unknown stick-click actions. Actual physical controller, native gameplay /
visual radio UI, audio and authored scene acceptance remain separate from
the portable synthetic host tests.

Use `tools/run_source_checks.py` with either exact reviewed SDK above:
the new SDK runs extra actual exported module and shared-native commerce
tests. CMake option `PALMETTO_VERIFY_SHARED_GAMEPAD=ON` additionally enables
these actual new-header fixture compile targets. Never infer a validated
engine release or change stable game pins from this source test.

# RED ROO: fictional vending and a short comic boost

RED ROO is an original fictional in-world drink. It has no relationship to a real drink product or real transaction. Cash here is nonredeemable gameplay currency in integer cents, not a payment service or real purchase. A fresh session starts at 1,200 cents ($12 displayed in game). One can costs 300 cents; a successful purchase deducts exactly that and places one can in the single reserved consumable slot. Insufficient cash, an occupied slot, a missing/ambiguous/moved/unreachable vending role, unavailable character state or conflicting context causes no deduction or dispense. Only explicit trusted game reward events may credit that local wallet; duplicates and overflow are refused. No monetary value is assigned to other inventory items.

## Controls and ownership

The existing contextual X gesture is shared through **one** arbiter, not separate button pollers. When a grounded, eligible on-foot player is focused on an actual authored vending machine, the selected use target can be vending purchase. After acquiring a can, the explicit drink target can consume it on a subsequent eligible X. A held press cannot buy and drink, or collect wardrobe and buy. If multiple targets are available, the host must provide the explicit selected use target, otherwise do nothing. Vehicle Y and radio, focus, strike, wardrobe and other modes keep ownership. Losing focus/device or switching scene cancels the shared edge until a neutral release. The vending role/reach/region/visibility observations must come from actual authored gameplay state; this source does not register a machine or infer world coordinates.

The adapter maps the common `UseTarget::vending_purchase` to `red_roo::Grant::purchase`, `UseTarget::red_roo_drink` to `Grant::drink`, and all other actions to `Grant::none`. Only the common arbiter observes raw X and decides ownership. Advance `red_roo::Session::step` on all accepted simulation updates with the authoritative scene generation and strictly increasing 120 Hz update ordinal. Even if a routed action fails late, do not reroute the consumed edge.

## Tuning

- Drink once: immediately receive up to **20% more movement speed**, **12% greater hop launch speed** (roughly 25% greater ideal ballistic height, actual authored physics unverified), and **20% greater existing normalized comic reaction cue strength**, bounded at 1. Score on a genuinely accepted game reaction gains up to 25%. Preserve all existing ownership/grounding/jump/interaction gates; no new force, damage or hits.
- Active duration: 1,800 accepted simulation ticks (15 gameplay seconds). Last 240 ticks (2 seconds) taper linearly back to baseline. Duplicate/reordered update ordinals cannot extend or replay an action. Paused simulation does not advance the timer. An authoritative ordinal gap consumes the elapsed simulation ticks.
- Buy one reserve can while active, but cannot drink or consume it until the current boost ends. No stacking or duration renewal. HUD can show the snapshot's remaining fraction and rounded-up seconds without adding an input/presentation dependency.
- Keep cash and a held can across explicit scene generation change; clear transient boost and have the shared arbiter rearm on neutral. Fresh session reset is explicit, requires a strictly newer scene generation, and resets both; stale old-scene actions, award IDs and reaction receipts cannot replay. No disk/save or online checkout is implemented here.

Movement adjustment consumes the already qualified game `MovementIntent` once before the normal VICE character port. It preserves camera, mount, animation cue, owner, brace and other intent fields, does not create a jump and cannot boost a vehicle. The game must still qualify the resulting authored character, solver response and animation. `comic_reaction` only scales the original normalized fictional event's strength, preserving ID/sequence/style/combo and leaving eligibility untouched. The actual contextual kick combo is 0; only punch combos are 1–3 (the older soft-kick-only neutral helper remains compatible at combo 1). Award comic score only after the receiving game reaction actually accepts the event; duplicate/stale accepted sequence or invalid event earns nothing. Points do not convert to real money.

## Verification

```sh
cmake -S tests/red_roo -B /tmp/palmetto-red-roo-build
cmake --build /tmp/palmetto-red-roo-build
ctest --test-dir /tmp/palmetto-red-roo-build --output-on-failure
```

The pure C++ tests execute the deterministic transaction, existing locomotion/arcade reaction DTOs, fixed-clock progression, no stacking, no double debit, bounds, scene lifecycle and scoring. When the independently reviewed wardrobe/context headers are present, a second fixture exercises actual shared edge routing through both real game-side states. For a separate reviewed source checkout pass `-DPALMETTO_WARDROBE_INCLUDE=/path/to/reviewed/game` to the same CMake command. The core tests require no external SDK, assets, server, game app or controller. Neither source lane changes the native first-playtest artifact. Authoritative vending placement, HUD/prop art, cash award source, runtime adapter, save behavior and actual controller/native animation/simulation remain separate integration work.

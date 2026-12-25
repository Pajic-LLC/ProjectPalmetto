# Wardrobe acquisition (portable prototype)

This is an original, non-graphic costume system for the game's comic NPC
reactions. It owns wardrobe state only; no character meshes, brands, animation,
runtime geometry, native input mapping, render attachment, save file, or
published playable is supplied by this source lane.

## Play loop and state

- An **already accepted** light boxing reaction loosens sunglasses; an accepted
  soft comic kick loosens a bucket hat. Strong comic recoil loosens whichever
  two accessories remain. The shirt is not awarded merely for recoil: a
  separate authored, actually observed downed costume-pickup pose must occur
  during that same accepted recoil, with the same actor/spawn and sequence.
  Continuous current phase observations are required after the accepted frame;
  a skipped/missing fixed tick, recovery, changed event, or expiration disarms
  the cue. This is cosmetic comedy, not physical impact or injury simulation.
- The dropped item becomes a ground record with an exact revision, source
  actor and fixed-frame origin. An eventual world adapter must create and
  confirm a corresponding pickup with a reviewed transform. No position,
  collision, cue marker or visible item is invented here.
- Near an actual accessible pickup, use the contextual interaction to store it
  in the pouch (six wardrobe items in this provisional bounded fixture).
  Equipping from the pouch uses three independent slots: head (bucket hat),
  eyes (sunglasses), torso (Hawaiian shirt). Swapping returns the old item to
  the pouch atomically, even when the pouch was full before the swap. Unequip
  keeps the item if there is space; deliberate drop, from pouch or equipped,
  requires a valid drop-surface observation. Actual world confirmation is
  required again before reclaiming a re-dropped garment.
- Normal/stagger/flee/recover transitions do not restore lost clothes.
  Explicit actor retirement removes only still-worn items; already dropped
  and collected items persist in this scene. A new spawn instance must have an
  explicitly authored loadout and a newer identity. Retired item IDs are not
  recycled. Fixed capacities are eight distinct NPC IDs and 48 items for this
  small test scope; a full registry refuses an entire new loadout. Explicit
  new-scene reset invalidates old handles; no cross-scene save/restore is
  implemented.

## One contextual interaction

The proposed controller gesture is **X** (pickup/use), not actual bound input
yet. Existing Y / E enters or exits vehicles; A/Space, B, focus, and radio
remain unchanged. There is one shared `ContextUseEdge`, not an independent
edge detector for each interaction subsystem.

A host creates `UseContext` from the actual current active/on-foot/focused
input state, modal ownership, Y request, and available world/held-item
interactions. Pass this once per fixed update; the result is exactly one of
`none`, `pickup`, `vending_purchase`, or `red_roo_drink`. With multiple
eligible actions and no explicit valid selection, X does nothing. A stale
selected action never falls back to a different action. Holding X cannot
repeatedly collect, buy or consume; invalid context, device/focus loss,
lead-in modal, or Y resets the edge until released. Dispatch that one grant
only. Gear menu actions are separate explicit commands (no new pad binding
claimed).

For pickup, use a matching current-frame world observation and current item
revision. `nearest` chooses deterministically by actual supplied distance and
ID, rejects contradictory duplicate observations, and requires in-reach and
visible evidence; the game host owns that geometry. A full pouch changes
nothing. A failed action is never redirected to another X target.

## Actual module integration remains to do

- Call `Wardrobe::begin_frame` with an actual monotonic game-solver tick.
  On a real accepted `NpcReaction::apply` result, pass the same current
  `ReactionEvent` and phase, actor ID/spawn, scene ID and fixed-frame ID.
  No contact prediction or second strike controller. Supply actual current
  pose observations, including negative or recovery phase, for every pending
  costume cue each tick. The custodied cue expires at the existing 18-tick
  recoil horizon; a later reviewed animation/timing change must revalidate
  this integration.
- An eventual reviewed runtime adapter must map each ground record to at most
  one actual pickup entity, read back visibility/reach, use exact item
  revision, handle no-surface and failed-spawn cases visibly, and dispatch X
  with the same shared context arbiter. Do not re-create inventory or actor
  loadouts from rendering callbacks.
- Render from equipped slot + kind only. Use actually authorized rig assets
  and validated distinct attachment nodes / skinned garment mesh and an
  explicit renderer visibility/resource-binding API. Do not assume old head
  node IDs, fabricate skin weights, or draw clothes based on an input request
  that did not commit. Review first/third-person, hop, mount, and animation
  deformation before enabling in an actual game scene.
- The source is compatible with the exact existing portable arcade controls.
  No physical gamepad, native VICE runtime, garment visual, private scene,
  inventory UI, or stable engine release validation is claimed.

## Portable verification

```sh
c++ -std=c++20 -O2 -DNDEBUG -Wall -Wextra -Wpedantic -Werror -Igame \
  tests/wardrobe_tests.cpp -o wardrobe-tests
./wardrobe-tests
```

Fixtures use invented actors, slots, observations and already accepted cartoon
reaction receipts, including one actual source `NpcReaction::apply` path.
They cover cue lifetime, recovery, duplicated receipts, actor/scene identity,
pickup revision, all three worn slots, swaps and retained old clothing,
capacity, dropping/re-picking, and X/Y/context exclusivity. All results are
portable only.

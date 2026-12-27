# Near-sightline palette and safe owner overlay

Optional offline authoring and typed composition tools only. The approved scope is two previously empty near-sightline planting islands and seven existing high-quality plant groups. This is the smaller alternative to the distant-perimeter study; no existing geometry/actors/materials are modified. Parent source reference, layout and all original artwork remain private.

```sh
python3 author_near_gap.py PRIVATE_MANIFEST PRIVATE_LAYOUT PRIVATE_AUTHORED_WORLD FRESH_OUTPUT
cmake -S . -B build -DPALMETTO_VICE_SOURCE=/path/to/tested/VICE \
  -DPALMETTO_PRIVATE_BEFORE=/private/reference.vworldc \
  -DPALMETTO_PRIVATE_AFTER=/private/candidate.vworldc
cmake --build build
ctest --test-dir build --output-on-failure
build/near_gap_overlay BEFORE.vworldc AFTER.vworldc OWNER_STAGING_COPY.vworldc NEW_OUTPUT.vworldc
```

The authoring tool checks the exact private before-world digest, positions, sampled terrain and full route clearances, absence of existing entity centers in the approved planting footprints, and reused existing mesh/material bindings. The typed composition tool verifies canonical before/after edit scope, source binding preimages, absence of new/moved owner entities in the buffered reserve, and exact inverse preservation of unrelated owner data. It writes **only** a fresh output file (exclusive creation), never overwrites the live world.

For integration, stage the two cooked terrain meshes in a fresh diagnostic project clone; preserve all old game/engine assets, owner vehicle changes, modules and launcher. Run native same-camera scene comparison, check applicable road/NPC collision behavior and compare performance. No visual acceptance or playable release is claimed by this source tool. Do not package any original proprietary meshes, textures, or private reference/owner worlds in GitHub.

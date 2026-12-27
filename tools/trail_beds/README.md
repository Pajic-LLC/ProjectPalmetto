# Trail-bed ground-cover authoring

This optional offline tool fits curled leaves, forked twigs and embedded limestone fragments to the actual indexed height of the four authored trail beds. Each family is batched once and uses an existing material. No shader, texture, player, physics or vehicle input is changed.

Requires Python 3 and NumPy. Pass inputs from the private art kit explicitly, without modifying the kit. The output directory must not exist.

```sh
python3 author_trail_beds.py STAGE09_MANIFEST STAGE09_AUTHORED_WORLD STAGE07_MESH_ROOT NEW_OUTPUT
python3 -m unittest discover -s . -p 'test_*.py'
```

The source world is a staging reference only. Never install the generated whole world over a live game. Package the three new render-only entities and three mesh resources on an isolated integration copy after checking the original terrain IDs, material IDs and bed transforms; preserve every unrelated consumer edit. Reopen the native build and review ground contacts, silhouettes, cost and visibility at player height before shipping. The private input/output artwork, character models, textures and builds do not belong in this repository.

## Guarded native staging

Only use the three already-cooked detail meshes in a **separate diagnostic clone**. Before composing the candidate, prove the current cooked substrate bytes still match the four exact authoring bed meshes from the private kit.

```sh
python3 verify_substrate.py PRIVATE_OWNER_CONTENT PRIVATE_SUBSTRATE_REFERENCE
cmake -S . -B build -DPALMETTO_VICE_SOURCE=/path/to/tested/VICE \
  -DPALMETTO_PRIVATE_BEFORE=/private/stage09.vworldc \
  -DPALMETTO_PRIVATE_AFTER=/private/stage10.vworldc \
  -DPALMETTO_PRIVATE_NEAR=/private/independent-near-composed.vworldc
cmake --build build
ctest --test-dir build --output-on-failure
build/stage10_overlay STAGE09.vworldc STAGE10.vworldc OWNER_PRIVATE_STAGING_COPY.vworldc ABSENT_OUTPUT.vworldc
```

The typed guard refuses unexpected changes in any of the four bed render/collision transforms, references or surrounding owner placements. It validates the source delta, exact existing render material references, new mesh identities and three pure visual entities, and verifies that removing the added declarations and rows recovers every unrelated owner byte. An independent near-sightline edit may be present and is preserved. Any actual substrate-byte mismatch must be held for independent geometry re-verification; never silently bypass or regenerate onto the installed game. The original bundle, current launcher, vehicle work and private artwork are untouched.

# Outback Trail shade gateway (offline authoring)

One intentional visitor-space landmark situated on the actual authored route, not random geometry filler. Modeled chamfered timber, paired beams, steel brackets and hardware, stone plinths, individual slats, and the already-authored Outback Trail atlas region. Six existing material bindings, no new imagery, and six render meshes. The old map and private original assets are explicit inputs and remain untouched.

The generator is standalone aside from NumPy and the **private authored inputs**. It checks the Stage09 authored world digest, original route layout, exact atlas face source digest, positive clearances around both columns and the existing grade/bed placements. Its output must be a new directory.

```sh
python3 author_gateway.py PRIVATE_MANIFEST PRIVATE_LAYOUT PRIVATE_STAGE09_REFERENCE_WORLD PRIVATE_AUTHORING_WORLD PRIVATE_ASSET_ROOT FRESH_OUTPUT
python3 -m unittest discover -s . -p 'test_*.py'

cmake -S . -B build -DPALMETTO_VICE_SOURCE=/path/to/tested/VICE \
 -DPALMETTO_PRIVATE_BEFORE=/private/stage09.vworldc \
 -DPALMETTO_PRIVATE_AFTER=/private/gateway.vworldc \
 -DPALMETTO_PRIVATE_COMBINED=/private/independent-modal-art.vworldc
cmake --build build
ctest --test-dir build --output-on-failure

build/gateway_overlay BEFORE.vworldc AFTER.vworldc OWNER_DIAGNOSTIC_COPY.vworldc ABSENT_OUTPUT.vworldc
```

The typed guard accepts only the exact six visual mesh/material pairs and five measured static structural colliders at their approved transforms. It checks actual owner grade transforms and support occupancy, relevant moved/new owner geometry, and preserves the entire owner world by verifying a byte-exact inverse. The output must be a new file. Stage cooked meshes only in a fresh diagnostic project copy. An independent nearby landscape/coat/detail candidate can remain in the owner copy. No live world replacement, no private textures/meshes in GitHub, and no owner vehicle, audio or gameplay changes.

The source preview uses matched actual geometry and lighting. Native engine visibility, camera/movement clearance, collision behavior and performance need separate qualification before any playable adoption.

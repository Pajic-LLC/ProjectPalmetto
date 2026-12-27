# Optional coat detail authoring (private inputs only)

The original body atlas may have adequate roughness but lost tangent detail in the lower authored mip tail. This tool authors a small field of coherent coat clumps across the original sampled rest geometry of the hips/spine and tail. The low-frequency component should survive texture filtering, while the more finely correlated component breaks up broad highlights. It deliberately does **not** create a sheen term, camera rim light, color/roughness change, or broad AO bake.

Supply the private original asset root and an explicit preimage manifest containing all four file paths relative to that root and their SHA-256 values, under `mesh`, `rig`, `normal` and `normal_descriptor`, each as `{"path": "...", "sha256": "..."}`. Also provide the expected `geometry_counts` as the pair [vertices, triangles]. Source data must be a 2K square, linear RGB PPM mapped by known VICE texture descriptor; exact topology and per-vertex skin weights are required. The original source remains read-only.

```sh
python3 author_coat.py PRIVATE_ASSETS PRIVATE_PREIMAGE_JSON NEW_OUTPUT
python3 -m unittest discover -s . -p 'test_*.py'
```

Candidate output reuses the exact normal asset identity and descriptor, so recook in a **fresh isolated game copy**, qualify the source content digest and cooked mip chain, and replace the one normal asset there only. This does not alter the original art, game material, rig, texture budget, game build, or other maps. UV conflicts and non-target body parts are excluded; selected regions have inward boundary feathering and an added tangent tilt cap of 12°.

Do not merge or ship private geometry/textures through GitHub. Source-only before/after renders and native same-view A/B are distinct; a portable cook by itself does not prove visual acceptance. Leave the current playtest and owner work untouched until a new build is explicitly prepared.

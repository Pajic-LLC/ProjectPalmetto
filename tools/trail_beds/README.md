# Trail-bed ground-cover authoring

This optional offline tool fits curled leaves, forked twigs and embedded limestone fragments to the actual indexed height of the four authored trail beds. Each family is batched once and uses an existing material. No shader, texture, player, physics or vehicle input is changed.

Requires Python 3 and NumPy. Pass inputs from the private art kit explicitly, without modifying the kit. The output directory must not exist.

```sh
python3 author_trail_beds.py STAGE09_MANIFEST STAGE09_AUTHORED_WORLD STAGE07_MESH_ROOT NEW_OUTPUT
python3 -m unittest discover -s . -p 'test_*.py'
```

The source world is a staging reference only. Never install the generated whole world over a live game. Package the three new render-only entities and three mesh resources on an isolated integration copy after checking the original terrain IDs, material IDs and bed transforms; preserve every unrelated consumer edit. Reopen the native build and review ground contacts, silhouettes, cost and visibility at player height before shipping. The private input/output artwork, character models, textures and builds do not belong in this repository.

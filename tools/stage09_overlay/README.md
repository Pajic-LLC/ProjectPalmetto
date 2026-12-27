# Apply the Stage09 zoo art without replacing a playable world

This optional game-specific authoring tool is not part of the player. Stage09 changes two materials used by 379 existing foliage render bindings and adds one render-only trail-edge mesh. The two cooked authoring reference worlds and the art package stay private. No art, gameplay scene, audio, platform shader binaries or engine fork is included here.

Build against the **same tested VICE checkout used by the host**:

```sh
cmake -S tools/stage09_overlay -B build-stage09 -DPALMETTO_VICE_SOURCE=/path/to/VICE
cmake --build build-stage09 --config Release
ctest --test-dir build-stage09 -C Release --output-on-failure
```

1. Identify the exact previous and new art reference snapshots from the approved pack. Verify the pack's manifest hashes. Use a separate staging copy, not an active build or running save.
2. Cook/package the seven texture inputs, three PBR material descriptors (including the platform shader manifests), and the single mesh for the target host. The tool merges world bindings only; it cannot verify that texture and shader payloads are installed.
3. Run `stage09_overlay before-art.vworldc after-art.vworldc current-game.vworldc fresh-output.vworldc`. Put output in a new staging directory. Never replace the original.
4. The command reconstructs the complete authored changes and compares their canonical bytes with the approved new art world. It checks mesh/material preimages and IDs, preserves owner transforms and unrelated gameplay, and rejects conflicts or partial repeat applications. It retains older owner resource declarations because gameplay may reference them by stable ID. It inverses the result and compares the *entire* live input's canonical bytes, then decodes the newly written world.
5. Launch the **staged** zoo on the target engine and check the actual trail seam, foliage, unchanged path traversal, existing actors and vehicle spawns at fixed views. Review image and frame-time comparisons before promoting it. Cooker success is not visual approval.

The synthetic test needs no art files. It covers retained owner-only data, incompatible live mesh/material bindings, absent source entities, resource/entity ID collisions, unrelated authored transform/light changes, malformed scope and attempted double application. No stable VICE revision is implied by this tool.

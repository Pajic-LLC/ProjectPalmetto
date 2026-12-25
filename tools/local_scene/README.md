# Local reference preflight

This optional, standard-library Python tool checks a private local manifest and
the exact bytes of explicitly named existing files. It does not fetch, copy,
cook, load, publish or execute content. It is not a runtime adapter.

Run from the repository root on a POSIX filesystem supporting descriptor-
relative opens and no-follow flags (Linux/macOS). Other filesystems/platforms
fail closed; native macOS and Windows integration are not tested by this tool.

```sh
python3 tools/local_scene/preflight.py init
python3 tools/local_scene/preflight.py check
python3 -B -m unittest discover -s tools/local_scene -p 'test_*.py'
```

`init` exclusively creates a disabled template in the ignored directory
`tools/local_scene/local/`; it refuses to overwrite an existing manifest.
No real roots, file identities or engine revision are included. Configure and
enable it locally only when the owner has authorized the references. Do not
commit the manifest or any local receipts, file metadata, paths or payloads.
Never use `git add -f` on generated local data.

## Schema 1

The disabled template has no assets or pin. An enabled manifest requires:

- `schema_version: 1`, `enabled: true`, `mode: development` or `qualified`.
- `provenance`: `asset_set_id`, `project_id`, `source_game_commit`,
  `source_state` (clean or local-modified), `engine_commit`,
  `engine_version`, `runtime_abi`, `scene_format`. Commits are exact full
  nonzero lowercase SHA-1 strings; IDs/format tokens are 1–128 characters
  from letters, digits, underscores, periods and hyphens, beginning with a
  letter or digit. Development requires a null engine version; it is not
  a release. Qualified requires a SemVer string and clean source.
- `roots`: a mapping of logical IDs to explicitly authorized canonical
  absolute directory paths, not filesystem root. No symlinks, parent
  traversal, dot components or redundant separators.
- `assets`: explicit entries with `id`, `kind`, `root`, `path`,
  `size_bytes`, `sha256`, `license_class`. Paths are strict slash-
  separated relative regular files under a named root. Digests are lowercase
  full SHA256 strings, sizes are nonnegative byte counts. Kinds are scene,
  source-export, cooked-scene, resource, identity, qualification-receipt.
  Each license classification is explicitly internal-only or
  redistribution-cleared. A declared classification is not a license audit;
  no redistributed bytes are produced.
- `references`: `source_scene` names a scene entry, `scene_payload`
  names a distinct source-export or cooked-scene entry, `identity` names
  one identity entry, `qualification_receipt` is null for development
  or names one qualification-receipt entry for qualified mode.

The identity entry is bounded JSON with exactly `schema_version: 1` and
`provenance` equal to the manifest. The separate qualification receipt,
required only in qualified mode, is bounded JSON with exactly
`schema_version: 1`, matching `engine_commit` and `engine_version`,
and `checks` mapping `native-macos`, `native-windows` and
`renderer-asset-pipeline` to `passed`. The operator must derive these
local attestations from actual trusted evidence and verify the authoritative
engine release and consumer compatibility separately. Do not invent them
or interpret a local declaration as proof of qualification.

Every listed file is streamed through SHA256 and size-checked, including
identity and qualification receipts. Descriptor-relative no-follow traversal,
regular-file validation and file-change checks prevent unsafe ordinary path
substitution. This is a read-only point-in-time check, not a guarantee that a
subsequent runtime open will see the same bytes. Error results contain a code
and optional zero-based entry index, never local paths, IDs, digests or content.

A successful check prints `VERIFIED_LOCAL_METADATA_DEVELOPMENT` or
`VERIFIED_LOCAL_METADATA_QUALIFIED_RECEIPT`. **Both mean only local
metadata and file bytes matched.** No actual ABI, upstream qualification,
cooked format, rendering, asset rights or playable build is verified.
The result explicitly sets playable, native ABI and upstream qualification
verification false. A blocked check exits 2. Missing or mismatched inputs
must not trigger an automatic replacement, download, legacy fallback,
stable version pin or scene launch. The eventual real integration belongs
after authoritative engine qualification and native validation.

The tests use only synthetic data in disposable directories, not private
scene or asset files.

# Project Palmetto development

VICE is the canonical source of reusable engine code. Project Palmetto owns its game-specific code, content, tuning and acceptance checks. Do not vendor a separate engine or maintain silent engine patches here.

## Before changing code

- Inspect the current branch, remote, worktrees and uncommitted files. Preserve other work; never reset, clean or force-push to conceal drift.
- Fetch this repository and [Pajic-LLC/VICE](https://github.com/Pajic-LLC/VICE). Compare against current default branches. Use fast-forward only on a clean, non-diverged checkout; otherwise start an isolated worktree or reviewed branch.
- Read VICE's [engine synchronization procedure](https://github.com/Pajic-LLC/VICE/blob/main/docs/engine-sync.md) and [validated engine channel](https://github.com/Pajic-LLC/VICE/blob/main/release/validated-engine.json). Identify the newest genuinely validated engine release by its semantic version, exact full commit SHA, upstream CI run and applicable consumer evidence. A moving branch, a source version number, a tag or a locally successful build alone is not validation.
- At repository creation, VICE main was `4733689e155f7c7a2ea3ee3f82adcefb8039e4fb` and declared development version `0.1.0`. The validated channel's revision and engine run were null, with no published release/tag. This is a recorded discovery baseline, not a validated release or a stable pin. Recheck these facts each session.

## Share reusable fixes and pin deliberately

- When a game exposes a reusable renderer, runtime, shader, tooling or format defect, isolate the engine change from game assets and tuning, add a general regression test and upstream it to VICE through reviewed CI. Bring the exact tested engine fix back here; do not copy the engine.
- Do not create a stable `vice.lock.json` while the VICE validated release channel is unpopulated. Temporary development references, if needed later, must name an exact immutable SHA and be clearly marked non-release.
- The current temporary NON-RELEASE development reference is VICE `ef624eb0e0989f669b2adb3b2ec5df6a986cec9c`, recorded in `vice.dev-ref.json`. It is not a validated lock.
- Once the canonical validated release is populated, verify its semantic version and exact SHA, confirm current upstream and relevant consumer evidence, and use the VICE lock schema. Keep the last validated pin until its replacement passes this project's applicable build, cook/package, smoke and visual/performance acceptance checks. Register Project Palmetto in the canonical consumer registry when applicable.
- Verify that reusable changes have actually landed on VICE main and this repository's verified pin is current before calling the repositories synchronized. Report the exact engine SHA, tests, and any outstanding differences.
- Keep public repository contents appropriate for public disclosure. Never commit credentials, private work, unreleased assets or development-only generated output. Do not add CI workflows until there is an actual engine-backed project and meaningful checks to run.

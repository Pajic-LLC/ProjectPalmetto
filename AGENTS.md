# Project Palmetto development

VICE is the canonical source of reusable engine code. Project Palmetto owns its game-specific code, content, tuning and acceptance checks. Do not vendor a separate engine or maintain silent engine patches here.

## Before changing code

- Inspect the current branch, remote, worktrees and uncommitted files. Preserve other work; never reset, clean or force-push to conceal drift.
- Fetch this repository and [Pajic-LLC/VICE](https://github.com/Pajic-LLC/VICE). Compare against current default branches. Use fast-forward only on a clean, non-diverged checkout; otherwise start an isolated worktree or reviewed branch.
- Read VICE's [engine synchronization procedure](https://github.com/Pajic-LLC/VICE/blob/main/docs/engine-sync.md) and [validated engine channel](https://github.com/Pajic-LLC/VICE/blob/main/release/validated-engine.json). Recheck the current VICE `main` SHA and the validated channel each session.
- At repository creation, VICE main was `4733689e155f7c7a2ea3ee3f82adcefb8039e4fb` and declared development version `0.1.0`. The validated channel's revision and engine run were null, with no published release/tag. This is a recorded discovery baseline, not the current pin. Recheck these facts each session.

## Share reusable fixes and pin deliberately

- When a game exposes a reusable renderer, runtime, shader, tooling or format defect, isolate the engine change from game assets and tuning, add a general regression test and upstream it to VICE through reviewed CI. Bring the exact tested engine fix back here; do not copy the engine.
- While Project Palmetto is unreleased, track the latest VICE `main` by an exact immutable SHA in `vice.lock.json` (`channel`: `main`). Bump that pin promptly as `main` moves. A moving branch name, tag or untested tip is not a pin; record the full 40-character commit.
- The current unreleased-game pin is VICE `d33ac0be535b86ab8774172d21bb125f6a0e3e67`.
- Once Project Palmetto ships, switch to validated-release pinning: verify the canonical semantic version and exact SHA, confirm current upstream CI and relevant consumer evidence, and use the VICE lock schema. Keep the last validated pin until its replacement passes this project's applicable build, cook/package, smoke and visual/performance acceptance checks. Register Project Palmetto in the canonical consumer registry when applicable.
- Verify that reusable changes have actually landed on VICE main and this repository's verified pin is current before calling the repositories synchronized. Report the exact engine SHA, tests, and any outstanding differences.
- Keep public repository contents appropriate for public disclosure. Never commit credentials, private work, unreleased assets or development-only generated output. Do not add CI workflows until there is an actual engine-backed project and meaningful checks to run.

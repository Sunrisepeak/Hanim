# AGENTS.md — hanim

The rules of the whole system (layers, single owners, agent-native design, determinism, code style, tests, records) are the system's `AGENTS.md`, published in [meng-engine/.github](https://github.com/meng-engine/.github); they hold here in full. This file adds what holds in this repository only.

## What this repository is

- The one owner of general animation, layer 2: values, curves, channels, representations, orchestration, playback and recipes. Nobody else implements them; a gap found elsewhere is filled here.
- It depends on mlibs and, for drawing (`render-vector`, `hanim.visual`, `hanim.rhi`), on mrender; never on a UI framework, the specification or a game.
- Packages are `sunrisepeak.hanim.<name>`, modules `hanim.<name>` (D-292): the one stated exception to "the package is its primary module".

## Rules of this repository

- **Pure animation is a function of time.** Any time can be sought and gives the same bits on every compiler and on the Web; stateful parts (springs, soft bodies) step on an explicit clock and replay.
- **No fast-math, no floating-point contraction**, no libm transcendental in deterministic code (`mlibs.math`'s `det` functions instead).
- **One Engine per host**; interactive channels and seekable programs share one arbitration. A new effect or recipe is a value composed of the existing kinds, checked at preparation.
- **Animations are verified over their whole course**: ends, several middles, interruption and reversal, not two endpoints. A recipe's pictures in `docs/recipes.md` are drawn by its test.
- **Agents operate it without a GUI**: a new operation goes into the catalog (`hanim.ops.xdef.ts`) with the tasks that use it, refusals name their way out.
- **Dependencies stay opt-in**: the default product closure has no renderer, device or window; each feature's closure is held by the `features` probe.

## Checks

Run through the governor (90% of the machine at most): `hanim-devtools govern -- mcpp …`.

| What | Command |
|---|---|
| The repositories below, beside it (after a clone, and when its manifests take new commits) | `mcpp run hanim-devtools -p tools/devtools -- lower` |
| Lint (last line `lint: 0 problem(s)`) | `mcpp run hanim-devtools -p tools/devtools -- lint`; `lint --self-test` |
| The engine's tests | `hanim-devtools govern -- mcpp test -p sunrisepeak.hanim` |
| Core on the Web | `mcpp test -p sunrisepeak.hanim.core --target wasm32-emscripten --profile wasm-test` |
| Device kernels as CI runs them | `hanim-devtools gpu -- mcpp test -p sunrisepeak.hanim.rhi` |
| Every member | `hanim-devtools govern -- mcpp test --workspace --profile ci` |
| Consumers outside the tree | `hanim-devtools consumer hanim-features`, `hanim-play` |
| Surfaces, pages, CI | `hanim-devtools api -p <member> --check`; `docs --check`; `ci plan` (lanes in `.github/ci.lanes.xdef.json`) |

## Records

- [STATUS.md](STATUS.md): this repository's open tasks and reds, at most 200 lines, a row a task (≤ 600 characters, with its evidence).
- A commit is one checkpoint with its evidence in the body; its subject at most 100 characters. Work arrives on the `design` branch's pull request; it merges with a merge commit only at release quality, after mlibs and mrender. The repository is outside the organisation: its train upgrades are a manual step.
- Detail lives in [docs/](docs); the README stays within 100 lines.

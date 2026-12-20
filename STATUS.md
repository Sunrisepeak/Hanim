# STATUS — hanim

This repository's open tasks and reds, at most 200 lines; a row a task (at most 600 characters, with its evidence). Dated facts; what is done is in the commits. Started 2026-12-18 from the system's record of the same tasks.

## Tasks

| Task | State | Evidence and what is left |
|---|---|---|
| FE4 Lottie playback; a show's direction | Lottie done (ThorVG; ledger owed); the director steps 1–2 | Lottie 0.879 ms a frame, ThorVG 0.925 (2026-11-27). Director: `hanim::timeline::direct` — beats to states, camera, captions, markers; rules `direction@1`; the same text hash on GCC and Wasm. Next: the show measured by its consumers (Meng Studio's `design.show`) |
| The layout (D-327) | done | the core at the root (`hanim.core` and `hanim.timeline` into `sunrisepeak.hanim`: `default-features = false` is the core, `timeline` a feature; `control` into `agent`); `modules/`: `visual` (the bridge to mrender, with `hanim.render.vector`), `rhi`, `skeleton`; `apps/hanim`, the `hanim` command with the subjects `document` and `timeline` (`hanim-timeline` merged in); README 49 lines (2026-12-20) |
| AG10 H1–H3: hanim's documents in Meng Studio's generic editor (`meng.agent.design@1`) | H1, H2 done (2026-12-20) | `Documents` given a directory is a designed subject: nodes, typed properties written by `document.set`, structure by `insert`, `remove`, `move` (by node or file and pointer), time, preview, `at` by the raster's object ids; edits spliced at a pointer, a change and its inverse byte for byte (`design_test`: the suite's 12 cases pass, 18 cases). Next: H3, changes sent as addressed increments (with magent's K2) |
| A cold start's finding | owed | an agent's `fade_in` beside `move_to` on one object is refused with no way out: the refusal names no alternative (found by the cold-start evaluation, 2026-11-27) |
| Closure item 9, independent use | owed | the probes (`tools/consumers/`) build from paths; from published packages once the channel publishes them (closure page, 2026-11-18) |
| Turns between two drawings | open (foundation) | a matched morph interpolates along lines; an arc path between two drawings is owed (also omui's tree chevron) |
| Skeletons' later stages | open (part) | blend spaces, inertialised transitions, IK and motion matching: interfaces reserved in `hanim.skeleton` |
| The repository's place | to do at the switch | hanim is in `Sunrisepeak/hanim`, outside the organisation: its merges and train upgrades are a manual step; the 2024 tree is kept as the tag `legacy-2024` and replaced by a pull request |

## Reds

Kind: R regression, E environment, F flaky or time, T test expectation.

| # | Failure | Where; since | Kind | State |
|---|---|---|---|---|
| 2 | `hanim.render.vector.pcm` has no rule (a consumer's `hanim` feature) | Web build | E (mcpp) | the workaround left with its site on 2026-11-21; to see at the next Web build whether mcpp still needs it |

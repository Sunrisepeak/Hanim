# hanim's agent surface

The stage is a `Subject` of the agent kernel ([mlibs.agent](https://github.com/meng-engine/mlibs/blob/main/modules/base/agent)): `hanim::agent::Stage`, module `hanim.agent` — the feature `agent`, asked for like `control` (what a consumer of the engine alone links stays what it was); every operation is decided there first (openas). Its operations are hanim.control's catalog, [hanim.ops.xdef.ts](../modules/hanim/hanim.ops.xdef.ts) (the table and the listings in `src/control/` are `ops-gen`'s); how to use them, in order, is [hanim.ops.md](../modules/hanim/src/control/hanim.ops.md). The typed entrance for a native host is `hanim::control::Controller`, with the same catalog.

| | |
|---|---|
| Subject and addresses | `animation`, interface `hanim.animation@0.1`. A playback is `{"slot": …, "generation": …}` as `animation.play` and `animation.list` give it (the engine is this stage's); a program is the name its owner offered it under (`Stage::offer`) |
| State | The engine's time and every playback's place in its program — state, position, rate, progress; the hash covers those |
| Observation | `animation.list` (what plays, with the engine's time), `animation.inspect` (one playback: state, position, duration, rate, progress, tracks, segments), `animation.plan` and `animation.prepare` (a program's duration and markers) |
| Control | `animation.play` a program offered; `animation.pause`, `resume`, `reverse`, `rate`, `cancel` (held, or back to its first pose), `release` |
| Time | `animation.seek` (seconds from its start), `animation.seek-progress` (0 to 1): pure animation is a function of time, so a playback sought to a position is that position's pose — the same requests, the same bits. The engine's clock is its owner's (`Engine::advance`) |
| Budgets and tiers | A program is bounded by its `ProgramLimits`, the engine by its `EngineLimits` |
| Not here | **Preview** (a pose asked for without touching the playback: a branch), **causes** (which layers and blends a value came from: the plan's §3.4 lists it missing) and **source** (from a drawn part back to its animation): `capabilities` says so, and the contract suite reports them unsupported. **A program as a request's own data**: programs are C++ builders or the documents [hanim.studio](../tools/studio) reads; a stage offers them by name |

```sh
mcpp test -p sunrisepeak.hanim.studio     # stage_test: the agent contract's suite on a stage, then a program played by name, sought, paused, released
```

The subject's tests are [studio](../tools/studio)'s, which turns the feature on (as it does `control`): a feature is tested where it is on.

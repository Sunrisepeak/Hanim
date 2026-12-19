# hanim

`sunrisepeak.hanim` (`import hanim;`): objects, typed channels, recipes, effects, nested and time-mapped programs, the explicit-clock Engine and its interactive mode; rendering opt-in (feature `render-vector`). Stable. The repository's overview is its [README](../../README.md); in depth: [docs/engine.md](../../docs/engine.md).

## Agent surface

The stage is a subject `animation` of the agent kernel (feature `agent`): `animation.list`, `inspect`, `plan`, `prepare` to observe; `play`, `pause`, `resume`, `reverse`, `rate`, `cancel`, `release` to control; `seek` and `seek-progress` for time — a playback sought is that position's pose, the same bits. Catalog [hanim.ops.xdef.ts](hanim.ops.xdef.ts), tasks [hanim.ops.md](src/control/hanim.ops.md); the stage is tested where the feature is on, in [tools/studio](../../tools/studio). Preview, causes and source are said unsupported. The whole table: [docs/agent.md](../../docs/agent.md).

# hanim

A composable, agent-native animation engine: one set of capabilities for UI animation, video and game animation.

![A triangle morphing into a circle through its material, sampled as a pure function of time](media/triangle-circle-material.webp)

## Signature features

| Feature | Label | Evidence |
|---|---|---|
| **The same bits everywhere**: any time sought gives one answer on GCC, LLVM and Wasm | stable | [golden_test](tests/core/golden_test.cpp) |
| **One engine for UI, video and games**: seekable programs and interruptible channels share one arbitration | stable | [drive_test](tests/engine/drive_test.cpp) |
| **Morphs across representations**: properties, contours, display lists and glyphs, as a function of time | stable | [path_morph_test](modules/visual/tests/path_morph_test.cpp) |
| **Agent-native**: an agent plans, plays, seeks and reviews any frame without a GUI | preview | [stage_test](apps/hanim/tests/stage_test.cpp) |
| **Forty recipes**, each sampled through its course | stable | [docs/recipes.md](docs/recipes.md) |

## Start

```toml
[dependencies]
sunrisepeak.hanim = { git = "https://github.com/Sunrisepeak/hanim", rev = "…" }  # import hanim;
```

## Layout

| Directory | What it holds |
|---|---|
| [src](src) | The core, `sunrisepeak.hanim`: `core/` always; `object` to `engine` by default; `timeline`, `agent` by feature ([docs/engine.md](docs/engine.md)) |
| [modules](modules) | [visual](modules/visual), the bridge to mrender; [scene](modules/scene), the bridge to its 3D scenes; [math](modules/math), mathematical pictures; [rhi](modules/rhi), device kernels; [skeleton](modules/skeleton), skeletal animation |
| [apps](apps) | [hanim](apps/hanim), the command: animation documents and timelines, checked, edited and rendered headless |
| [tools](tools) | `hanim-devtools`, this repository's checks |

## Agent surface

The engine is the subject `animation` (feature `agent`): observe, play, seek and steer any playback; a sought playback is that position's pose. Catalog [hanim.ops.xdef.ts](hanim.ops.xdef.ts); the whole table: [docs/agent.md](docs/agent.md).

## Status

Stable: the core, the engine, the timeline, the morphs, the recipes. Preview: skeletons, GPU batches, the command ([docs/status.md](docs/status.md)).

### Known limitations

- **Turns between two drawings** (foundation): a matched morph moves points along lines; an arc path is owed.
- **Lottie's frame time** (foundation): 0.86× ThorVG's, from mrender's rasteriser; it is solved there.
- **Skeletons' later stages** (part): blend spaces, IK and motion matching are reserved interfaces.

## In the system

Layer 2, the one owner of general animation, on [mlibs](https://github.com/meng-engine/mlibs) and [mrender](https://github.com/meng-engine/mrender); used by omui, meng, gongfu and Meng Studio. Apache-2.0.

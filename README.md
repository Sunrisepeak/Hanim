# hanim

A composable, agent-native animation engine: one set of capabilities for UI animation, video and game animation.

![A triangle morphing into a circle through its material, sampled as a pure function of time](media/triangle-circle-material.webp)

[One Dot](https://github.com/meng-engine/mstudio/tree/main/examples/one-dot), a short film of a minute written as code in twelve documents. [The design](docs/design.md) and [every feature](docs/features.md).

## Signature features

| Feature | Label | Evidence |
|---|---|---|
| **The same bits everywhere**: any time sought gives one answer on GCC, LLVM and Wasm | stable | [golden_test](tests/core/golden_test.cpp) |
| **One engine for UI, video and games**: seekable programs and interruptible channels share one arbitration | stable | [drive_test](tests/engine/drive_test.cpp) |
| **Morphs across representations**: properties, contours, display lists and glyphs as functions of time, matched parts turning along arcs | stable | [path_morph_test](modules/visual/tests/path_morph_test.cpp), [turn_test](modules/visual/tests/visual/turn_test.cpp) |
| **Agent-native**: an agent plans, plays, seeks and reviews any frame without a GUI | preview | [stage_test](apps/hanim/tests/stage_test.cpp) |
| **State machines as functions of their inputs' timeline**: any instant sought again to the same bits | preview | [machine_test](tests/machine/machine_test.cpp), [machine.md](docs/machine.md) |
| **A page plays what the studio renders**: documents, Lottie files and machines on a canvas, to the pixel | preview | [player_test](apps/player/tests/player_test.cpp), [package_test](apps/player/tests/native/package_test.cpp) |

## Start

```toml
[dependencies]
sunrisepeak.hanim = { git = "https://github.com/Sunrisepeak/hanim", rev = "…" }  # import hanim;
```

## Layout

| Directory | What it holds |
|---|---|
| [src](src) | The core `sunrisepeak.hanim`: `core/` always; engine by default; `timeline`, `machine`, `agent` by feature ([engine](docs/engine.md)) |
| [modules](modules) | [visual](modules/visual) and [scene](modules/scene) (bridges to mrender), [document](modules/document), [math](modules/math), [rhi](modules/rhi), [skeleton](modules/skeleton) |
| [apps](apps) | [hanim](apps/hanim), the command for documents and timelines; [player](apps/player), the page's player as an npm package |
| [tools](tools) | `hanim-devtools`, this repository's checks |

## Agent surface
The engine is the subject `animation` (feature `agent`): observe, play, seek and steer any playback; a sought playback is that position's pose. Catalog [hanim.ops.xdef.ts](hanim.ops.xdef.ts); more in [agent.md](docs/agent.md).

## Status

Stable: the core, the engine, the timeline, the morphs, the recipes. Preview: skeletons, GPU batches, the command and state machines ([status](docs/status.md)).

### Known limitations

- **Lottie's effects** (part): bulge and transform effects are refused by name, and chained mattes are drawn as the specification says, where players differ.
- **3D breadth** (part): no cloth on a character, no captured faces; a page's player draws no 3D scene.
- **Runtimes** (specialised): C++ and WebAssembly; none for iOS, Flutter or a third party's engine.

## In the system
Layer 2, the one owner of general animation, on [mlibs](https://github.com/meng-engine/mlibs) and [mrender](https://github.com/meng-engine/mrender); used by omui, meng, gongfu and Meng Studio. Apache-2.0.

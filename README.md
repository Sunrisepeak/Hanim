# hanim

A composable, agent-native animation engine: one set of capabilities for UI animation, video and game animation.

![A triangle morphing into a circle through its material, sampled as a pure function of time](media/triangle-circle-material.webp)

## Signature features

| Feature | Label | Evidence |
|---|---|---|
| Bit-identical everywhere: any time can be sought and gives the same bits (GCC, LLVM, Wasm) | stable | [timeline_test](modules/core/tests/timeline_test.cpp), [golden_test](modules/core/tests/golden_test.cpp) |
| One engine for UI, video and games: seekable orchestration and interruptible interactive channels (velocity carried over) share one arbitration | stable | [drive_test](modules/hanim/tests/engine/drive_test.cpp), [recipes_test](modules/hanim/tests/program/recipes_test.cpp) |
| Morphs across representations — properties, contours, display-list fragments, glyphs — matched and drawn between as a pure function of time | stable | [path_morph_test](modules/visual/tests/path_morph_test.cpp), [travel_reentry_test](modules/visual/tests/travel_reentry_test.cpp) |
| Plans an agent inspects and controls: any intermediate frame reviewed without a GUI | preview | [stage_test](tools/studio/tests/stage_test.cpp) |
| Forty recipes, each sampled through its course | stable | [docs/recipes.md](docs/recipes.md) |

## Start

```toml
[dependencies]
sunrisepeak.hanim = { git = "https://github.com/Sunrisepeak/hanim", rev = "…" }  # the commit the train names; `import hanim;`
```

Two objects swap places, paused and sought halfway (they pass on either side), then to the end:

<!-- code: tests/program/recipes_test.cpp#swap -->
```cpp
// Two objects.
Engine engine = take(Engine::make());
const auto a = take(engine.create_object(square({100, 100}))), b = take(engine.create_object(square({300, 100})));
const auto played = take(engine.play(anim::swap(a, b, {200, 0})));
take(engine.pause(played));
const double length = take(engine.inspect(played)).duration.count();
take(engine.seek(played, seconds(length / 2)));
const double ya = take(engine.frame(played, 0)).geometry.parts[0].local.ty, yb = take(engine.frame(played, 1)).geometry.parts[0].local.ty;
expect((ya - 100) * (yb - 100) < 0) << std::format("they pass on either side: {} and {}", ya, yb);
take(engine.seek(played, seconds(length)));
expect(near(take(engine.frame(played, 0)).geometry.parts[0].local.tx, 300) && near(take(engine.frame(played, 1)).geometry.parts[0].local.tx, 100)) << "and exchange places";
```

## Agent surface

The stage is a subject `animation` of the agent kernel (feature `agent`): `animation.list`, `inspect`, `plan`, `prepare` to observe; `play`, `pause`, `resume`, `reverse`, `rate`, `cancel`, `release` to control; `seek` and `seek-progress` for time — a playback sought is that position's pose, the same bits. Catalog [hanim.ops.xdef.ts](modules/hanim/hanim.ops.xdef.ts), tasks [hanim.ops.md](modules/hanim/src/control/hanim.ops.md); the stage is tested where the feature is on, in [studio](tools/studio). Preview, causes and source are said unsupported. The whole table: [docs/agent.md](docs/agent.md).

## Packages

| Package | Label | What it is |
|---|---|---|
| `sunrisepeak.hanim` (`import hanim;`) | stable | Objects, typed channels, recipes, effects, nested and time-mapped programs, the explicit-clock Engine and its interactive mode; rendering opt-in (`render-vector`) |
| [hanim.core](modules/core) | stable | Deterministic time, values, curves, springs, paths, contour morphs, timelines; std and mlibs only |
| [hanim.timeline](modules/timeline) | stable | The timeline every editor shares: tracks of clips in exact time, keyed properties, edits with exact inverses; its tool `timeline/tool` |
| [hanim.visual](modules/visual) | stable | The visual representation: matter from display lists, two drawings matched and drawn between |
| [hanim.rhi](modules/rhi) | preview | Shape morphs sampled in batches on an `mlibs.rhi` device, one Slang kernel |
| [hanim.skeleton](modules/skeleton) | preview | Skeletal animation as channels: clips compressed by ACL, blending, root motion, skins; glTF's skins; its suite |
| [hanim.studio](tools/studio) | preview | The command `hanim`: animation documents checked, sampled and rendered headless |
| [hanim.devtools](tools) | stable | `hanim-devtools`: this repository's checks |

Packages are `sunrisepeak.hanim.<name>`; modules are `hanim.<name>` (D-292). In depth: [docs/engine.md](docs/engine.md).

## Status

Stable: values, curves, channels, programs, the engine, the visual representation, the timeline, the recipes. Preview: skeletons, GPU batch evaluation, the studio. Labels with evidence: [docs/status.md](docs/status.md).

### Known limitations

- **Turns between two drawings** (foundation): a matched morph interpolates points along lines, so a shape drawn at two angles shrinks through the middle rather than turning; an arc path between the two is owed.
- **Lottie's frame time** (foundation): a Lottie file draws the same picture as ThorVG (0.002 % off), but ThorVG's frame time is 0.86× hanim's; the gap is mrender's rasteriser (about 63 % of the frame), so it is solved there.
- **Skeletons' later stages** (part): blend spaces, inertialised transitions, IK and motion matching are interfaces reserved in `hanim.skeleton`, not implemented.

## In the system

Layer 2: the one owner of general animation. Depends on [mlibs](https://github.com/meng-engine/mlibs) and, for drawing, [mrender](https://github.com/meng-engine/mrender); no UI, specification or game. Used by [omui](https://github.com/meng-engine/omui), [meng](https://github.com/meng-engine/meng) (media), [gongfu](https://github.com/meng-engine/gongfu) and [Meng Studio](https://github.com/meng-engine/mstudio). The system is meng.

## Licence

Apache-2.0 (`LICENSE`).

# Design

## Problem

UI motion, video and games each tend to own an animation system, with its own notion of time, interruption and
reproducibility, and none of them can be driven or reviewed by an agent. hanim is one engine for all three: a moment
of an animation is a value computed from time, and the same operations reach it in every host.

## Model

```
time, values, curves, paths, contour morphs, cameras     hanim.core      pure functions of t
          |
objects -> library / effect -> program -> Engine -> Frame                 one Engine per host
                                  ^                  |
documents (animation, timeline, machine, rig) --------+-> visual, scene bridges -> mrender
agent (hanim.control, hanim.agent) ----------------------> the same Engine
```

## Contracts and where they live

| Contract | Holds | Owner |
|---|---|---|
| Time | Exact rates and flicks, virtual, interactive and render clocks | `hanim.core` |
| Value | Lanes of a type, premultiplied OKLab colours, rotations and placements on their curved spaces | `hanim.core` |
| Program | An immutable expression prepared into schedules; arbitrary-time sampling with caller storage | [engine.md](engine.md), [program contract](../src/program/CONTRACT.md) |
| Handles | Slot and 64-bit generation; a stale handle is refused | [objects.md](objects.md) |
| Playback | One binding per object; atomic advance; typed controls | [engine.md](engine.md) |
| Errors | `std::expected` with stable codes and the way out | every module |
| Documents | Data read whole or refused whole, each problem at its place | [documents.md](documents.md), [timeline.md](timeline.md), [machine.md](machine.md), [rig.md](rig.md) |
| Agent subject | Operations decided by openas, observation, seek as time | [agent.md](agent.md) |

## Decisions

- **Pure animation is a function of time.** Any instant can be sought in any order with the same bits, so a video
  renders frames independently, a game rewinds and a test reproduces. Not taken: animators stepped frame by frame.
  Stateful parts (springs, soft bodies, state machines) step on an explicit clock and replay.
- **One Engine per host.** Seekable programs and interruptible driven channels share one arbitration of an object.
  Not taken: a UI animation system beside a timeline system.
- **The same bits on every platform.** Elementary functions are fdlibm transcriptions and the build turns off
  floating-point contraction and fast-math; tests pin hashes of sampled curves.
- **The core knows no renderer.** Drawing is a bridge: [visual](visual.md) for mrender's plane, `hanim.scene` for its
  3D scenes. Not taken: a renderer in the engine, which every consumer would link.
- **Morphs by correspondence.** Two ends are matched (ids, features, glyphs) and drawn between; what only one end has
  fades. Not taken: a crossfade standing in for a morph; an unsupported case is refused.
- **Recipes are values.** A recipe is a `Program` built from the ordinary channels, so it composes, is inspected and
  is refused at preparation like any program. Not taken: special sampling paths per effect.
- **Features are chosen at build time.** `timeline`, `machine` and `agent` are off by default, so a consumer of the
  engine alone links nothing of documents or agents. Third-party code (ACL, glTF) stays in packages of their own.
- **Code is the source of an animation.** Documents are data, and a project's modules may export one that the same
  operations change at the place the value is written.

## Bounds

- The default closure has no UI, specification, renderer, device or window.
- Preparation is bounded by `ProgramLimits`, live playback by `EngineLimits`; warm sampling allocates nothing.
- 3D morph targets are carried, not drawn; curves along `MotionPath` are approximated by 32 chord samples per cubic.
- Runtimes are C++ and WebAssembly; there is none for iOS, Flutter or a third party's engine.

The features are listed in [features.md](features.md), the packages' labels and limits in [status.md](status.md).

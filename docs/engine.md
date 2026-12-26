# The engine

hanim's one Engine: how an animation is authored, prepared, played and controlled. The root package
`sunrisepeak.hanim` holds it by feature; the core is described in [core.md](core.md).

## Modules and features

| Module | Feature | What it holds |
|---|---|---|
| `hanim.core` ([src/core](../src/core)) | always | Time, values, curves, springs, paths, contour morphs, cues and cameras on std and mlibs alone |
| `hanim.object` ([src/object](../src/object)) | `object` | Object and part identities, immutable captures of 2D parts ([objects.md](objects.md)) |
| `hanim.effect` ([src/effect](../src/effect)) | `effect` | Ordered effect parameter plans ([motion.md](motion.md)) |
| `hanim.library` ([src/library](../src/library)) | `library` | Prepared plans between snapshots: morphs, property timelines |
| `hanim.program` ([src/program](../src/program)) | `program` | Nested compositions compiled into per-object schedules |
| `hanim.engine` ([src/engine](../src/engine)) | `engine` (default) | Explicit-clock playback, controls, driven channels, bodies |
| `hanim.timeline` ([src/timeline](../src/timeline)) | `timeline` | The timeline documents ([timeline.md](timeline.md)) |
| `hanim.machine` ([src/machine](../src/machine)) | `machine`, `machine-kernel` | State machines ([machine.md](machine.md)) |
| `hanim.control`, `hanim.agent` ([src/agent](../src/agent)) | `agent` | Operations and the stage as an agent's subject ([agent.md](agent.md)) |

A feature implies the ones it needs: `engine` brings `program`, `library`, `object` and `effect`; `agent` brings
`engine`, the agent kernel and openas. The default closure has no UI, renderer, device or window. Recording frames
into mrender's display list is the bridge's ([visual.md](visual.md)). Features are selected at build time; disabled
sources are not compiled.

```toml
[dependencies]
sunrisepeak.hanim = { git = "https://github.com/Sunrisepeak/hanim", rev = "…" }  # the engine
# sunrisepeak.hanim = { …, default-features = false }                        # the core alone
# sunrisepeak.hanim = { …, features = ["timeline", "machine", "agent"] }    # and more
```

## Authoring

A leaf builder and a composition produce one immutable `Program`; there is no second authoring tree or player.

```cpp
import std;
import hanim;
using namespace std::chrono_literals;

// source and target are ObjectRefs owned by the engine; snapshots work too.
auto animation = hanim::anim::morph(source, target)
    .duration(600ms)
    .easing(hanim::ease::in_out_cubic)
    .with_effect(hanim::fx::blur(0, 2));
auto played = engine.play(animation);                 // check the expected
auto prepared = engine.prepare(animation);            // or prepare once, play many times
```

- `sequence`, `parallel` and `stagger` compose leaves and Programs. A later stage of a sequence starts at the
  previous one's actual end unless `.source(ProgramSource::snapshot)` asks for a reset.
- `composite(program).with_effect(...)` applies an image effect once to the composed output of a subtree; its
  parameters and child frames are published together (`program_frame`).
- `ObjectRef` inputs are captured at prepare; explicit `Snapshot` inputs stay frozen. Prepared plans own their
  geometry after the source is destroyed. Business objects are never written.
- Invalid topologies, inputs, limits and conflicting writes are typed failures (`ProgramFailure`, an
  `mlibs::error::Error` naming the offending node). A custom recipe reports a construction failure by
  `invalid_program(...)`.

## Preparation and budgets

Preparation is the cold step: it resolves references, checks conflicts and allocates. Sampling allocates nothing and
may be asked in any order; sampling 1.5, 0.25, 2 and 0 gives what forward playback gives.

- `ProgramLimits` bound retained preparations (nodes, depth, segments, route segments); `EngineLimits` bound live
  playbacks' mutable parts, cubics and effect parameters. Neither is a memory limit.
- Independent translation, rotation, scale and fill channels of one object may overlap, each with its own timing.
  Overlapping writes to one channel, or a whole-object morph beside them, are refused (`scope-conflict` when the
  image scopes differ).
- `nodes()` keeps the author's tree; `segments()` and `channels()` expose what it compiled to. The contract
  (boundaries, gaps, versions, failure atomicity) is [src/program/CONTRACT.md](../src/program/CONTRACT.md).

## Playback

- A source object has one binding. A second `play` reports `binding_conflict`; `retarget` replaces it continuously,
  `release` ends it.
- `advance(elapsed)` is a deterministic batch boundary: all poses are prepared before any is published. Frame spans
  and plan pointers borrow the engine until its next mutation; `plan(handle)` returns an owned immutable lease.
- `pause`, `resume`, `seek`, `reverse` and `rate` keep the playback; `cancel(hold)` stops at the current pose and
  `cancel(restore)` returns every track to its first pose. Neither undoes model state.
- `retarget` captures the current pose and starts a new forward segment at the prior rate's magnitude. It replaces
  a single object's plan; multi-track and scoped programs report `unsupported_operation`.
- `inspect` gives a playback's state, position, rate, progress and segment counts; `frame(ref, index)` one track's
  frame, `ambiguous_frame` when there are several.
- The engine's `drive(key, channel)` is the interactive mode: springs, tweens and glides on channels the host
  drives, on the engine's time, keeping position and velocity across a retarget, sharing its arbitration with
  playbacks ([drive_test](../tests/engine/drive_test.cpp)).
- Bodies and constraints step on the engine's clock through `mlibs.dynamics`
  ([body_test](../tests/engine/body_test.cpp), [constraint_test](../tests/engine/constraint_test.cpp)).

One owning thread, or external synchronization. Failed operations leave the published frame as it was. The trace and
log category is `hanim.engine`. The full contract: [src/engine/CONTRACT.md](../src/engine/CONTRACT.md).

## Domain limits

The contour and effect samplers clamp eased overshoot to [0, 1]; springs and soft bodies are the channels' and the
bodies', not this sampler's. Open contours, arbitrary application channels, pixel and rig domains and additive
blending are not covered by the property channels. Consumers outside the tree check each feature's closure and the
public authoring surface ([tools](../tools), [hanim-features](../tools/consumers/features)).

# Motion

Property recipes, timing, paths and effects. All of them lower at authoring time to the channel pipeline and are
sampled by the one engine ([engine.md](engine.md)). Every recipe of the library, drawn through its course, is in
[recipes.md](recipes.md).

## Property recipes

`move_to`, `move_by`, `rotate_to`, `rotate_by`, `scale_to`, `scale_by` and `fill_to` take a live `ObjectRef` or a
frozen `Snapshot`, with the same duration, easing and effects as `morph`. `anim::to` sets several at once:

```cpp
auto change = hanim::anim::to(card, {.position = hanim::Vec2{120, 40}, .rotation = std::numbers::pi,
                                     .scale = hanim::Vec2{1.2, 1.2}});
auto selected = hanim::anim::to(card, hanim::PropertySet{
    {.position = hanim::Vec2{120, 40}, .part = "body"},
    {.fill = hanim::Rgba{0, 0, 1, 1}, .part = "icon"}});
```

A `PropertySet` changes several parts atomically with shared timing. Positions are local to the parent, rotations
and scales about the part's local origin; rotations are radians and may exceed a turn. `rotate_by` adds to the
actual angle, `scale_by` multiplies the actual scale. Writing one part's channel twice, absolute and relative forms
included, is `property-conflict`. Without `part` the root is selected.

## Waits, repetition

`wait(duration)` is a pure interval: it draws nothing and takes no object. `delay(d, child)` is
`sequence(wait(d), child)`. `repeat(count, child)` is serial composition of the child `count` times (zero is
`invalid-repeat`): three `move_by` of 8 end 24 away. A scope inside `repeat` restarts its effects each iteration; a
scope outside spans the whole.

## Paths

`move_through(object, waypoints)` takes `{at, offset, easing, path}` rows, times strictly increasing from an implicit
start at zero, offsets from the starting pose. It lowers to relative translations; repeated offsets hold.

`follow_path(object, MotionPath)` moves a part by `path(u) - path(0)` along the shared distance lookup, claiming
position only. `MotionPath` estimates arc length with 32 chord samples per cubic, so a linear ease is only
approximately constant speed. `TranslationRoute` owns an immutable copy that several animations share.
`ProgramLimits` and `EngineLimits` bound route segments; a zero disables routes. Empty, non-finite or disconnected
paths are refused.

## Effects

Effects are ordered parameter plans (`hanim.effect`), independent of any renderer.

- **Image effects** run first to last: `blur(from, to)` (radius), `tone` (colour and amount), `opacity(from, to)`
  (0 to 1, scaling a composed group once, so overlapping parts fade together), `pixelate` (size and amount, in
  logical or device units with an origin). Opacity changes presentation, not visibility, layout or hit testing.
- **Process effects** modify the motion itself: `vertex_path(PointPath)` moves matched control points,
  `translation_path(PointPath)` each part's translation. `PointPath` stores two cubic control offsets in the frame of
  the endpoint chord; `bend(f)` displaces the midpoint by `f` chord lengths. Repeated paths on one target add.
- Parameters are data until bound: unknown ids and out-of-range values are refused by the backend adapter, never
  dropped. Limits per plan are 64 effects and 1,024 parameters by default.

Sampling is stateless and allocation-free, errors leave the output untouched, and endpoints are exact. The full
contract is [src/effect/CONTRACT.md](../src/effect/CONTRACT.md).

## Recipe factories

A recipe is an ordinary `Program` factory: it lowers to relative property writes, group opacity, the stroke's trim or
the squash channel, with no hidden state or clock. `RecipeOptions` gives `duration`, `easing` (each recipe's own
when unset) and a `part`; infinite distances, zero factors and non-positive periods are refused at preparation as
typed errors. A custom recipe reports its own construction failure with `invalid_program(ProgramFailure)`.
